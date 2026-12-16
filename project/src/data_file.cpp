#include "data_file.h"
#include "capacitor.h"
#include "resistor.h"
#include "stock_manage.h"

#include <cerrno>
#include <charconv>
#include <climits>
#include <cstdio>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <codecvt>
#include <locale>
#include <windows.h>
#else
#include <filesystem>
#endif

using namespace std;

//设置两个存档文件的路径
data_file::data_file(const string& parts_path, const string& records_path) {
    this->parts_path = parts_path;
    this->records_path = records_path;
}

//----------ai_begin----------
// AI 实现 CSV 编解码、两文件保存回滚和校验后恢复库存
namespace {

using csv_row = vector<string>;
const csv_row part_header = {
    "type", "part_id", "name", "lcsc_part_name", "footprint", "value", "category",
    "manufacturer_part", "manufacturer", "supplier_part", "stock_quantity",
    "shelf_number", "box_number", "min_stock", "tolerance", "power_watts", "voltage_rated"
};
const csv_row record_header = {"operation_time", "part_id", "name", "quantity", "direction", "source"};
mutex archive_mutex;

bool blank(string_view text) {
    return text.find_first_not_of(" \t\r\n") == string_view::npos;
}

int integer(string_view text, int minimum, const char* field) {
    int value = 0;
    if (!text.empty()) {
        const char* end = text.data() + text.size();
        const auto result = from_chars(text.data(), end, value);
        if (result.ec == errc{} && result.ptr == end && value >= minimum) {
            return value;
        }
    }
    throw runtime_error(string("Invalid ") + field);
}

#ifdef _WIN32
using native_path = wstring;

native_path absolute_path(const string& path) {
    wstring_convert<codecvt_utf8_utf16<wchar_t>> converter;
    const auto wide = converter.from_bytes(path);
    const DWORD size = GetFullPathNameW(wide.c_str(), 0, nullptr, nullptr);
    if (size == 0) throw system_error(GetLastError(), system_category(), "Resolve archive path");
    wstring resolved(size, L'\0');
    const DWORD length = GetFullPathNameW(wide.c_str(), size, &resolved[0], nullptr);
    if (length == 0 || length >= size) throw runtime_error("Cannot resolve archive path");
    resolved.resize(length);
    return resolved;
}

bool same_path(const native_path& first, const native_path& second) {
    return CompareStringW(LOCALE_INVARIANT, NORM_IGNORECASE, first.c_str(), -1,
                          second.c_str(), -1) == CSTR_EQUAL;
}

//识别从可执行文件所在 build 目录直接启动的情况
bool uses_parent_archive() {
    if (GetFileAttributesW(L"data") != INVALID_FILE_ATTRIBUTES) {
        return false;
    }
    const DWORD error = GetLastError();
    if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {
        return false;
    }

    constexpr DWORD path_capacity = 32768;
    wstring module(path_capacity, L'\0');
    const DWORD module_length = GetModuleFileNameW(nullptr, module.data(), path_capacity);
    if (module_length == 0 || module_length >= path_capacity) {
        return false;
    }
    module.resize(module_length);
    const auto filename = module.find_last_of(L"\\/");
    if (filename == wstring::npos) {
        return false;
    }
    module.resize(filename);
    const auto parent = module.find_last_of(L"\\/");
    if (parent == wstring::npos || !same_path(module.substr(parent + 1), L"build")) {
        return false;
    }

    wstring working(path_capacity, L'\0');
    const DWORD working_length = GetCurrentDirectoryW(path_capacity, working.data());
    if (working_length == 0 || working_length >= path_capacity) {
        return false;
    }
    working.resize(working_length);
    return same_path(module, working);
}

bool file_exists(const native_path& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return false;
        throw system_error(error, system_category(), "Inspect archive file");
    }
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) throw runtime_error("Archive path is a directory");
    return true;
}

FILE* open_file(const native_path& path, bool writing) {
    return _wfopen(path.c_str(), writing ? L"wb" : L"rb");
}

bool move_file(const native_path& from, const native_path& to) {
    return MoveFileW(from.c_str(), to.c_str()) != 0;
}

bool delete_file(const native_path& path) {
    if (DeleteFileW(path.c_str())) return true;
    const DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}
#else
using native_path = filesystem::path;

native_path absolute_path(const string& path) {
    return filesystem::absolute(filesystem::u8path(path)).lexically_normal();
}

bool same_path(const native_path& first, const native_path& second) {
    return first == second;
}

bool file_exists(const native_path& path) {
    if (!filesystem::exists(path)) return false;
    if (!filesystem::is_regular_file(path)) throw runtime_error("Archive path is not a regular file");
    return true;
}

FILE* open_file(const native_path& path, bool writing) {
    return fopen(path.c_str(), writing ? "wb" : "rb");
}

bool move_file(const native_path& from, const native_path& to) {
    return rename(from.c_str(), to.c_str()) == 0;
}

bool delete_file(const native_path& path) {
    return remove(path.c_str()) == 0 || errno == ENOENT;
}
#endif

using file_handle = unique_ptr<FILE, decltype(&fclose)>;

string read_text(const native_path& path, const string& label) {
    file_handle file(open_file(path, false), &fclose);
    if (!file) throw runtime_error("Cannot open archive: " + label);
    string text;
    char buffer[4096];
    while (const size_t count = fread(buffer, 1, sizeof(buffer), file.get())) {
        text.append(buffer, count);
    }
    if (ferror(file.get())) throw runtime_error("Cannot read archive: " + label);
    return text;
}

void write_text(const native_path& path, const string& text, const string& label) {
    file_handle file(open_file(path, true), &fclose);
    if (!file) throw runtime_error("Cannot create temporary archive: " + label);
    if (fwrite(text.data(), 1, text.size(), file.get()) != text.size() || fflush(file.get()) != 0) {
        throw runtime_error("Cannot write archive: " + label);
    }
    if (fclose(file.release()) != 0) throw runtime_error("Cannot close archive: " + label);
}

void append_row(string& text, const csv_row& cells) {
    for (size_t i = 0; i < cells.size(); ++i) {
        if (i != 0) text += ',';
        const string& value = cells[i];
        if (value.find_first_of(",\"\r\n") == string::npos) {
            text += value;
        } else {
            text += '"';
            for (char character : value) {
                if (character == '"') text += '"';
                text += character;
            }
            text += '"';
        }
    }
    text += "\r\n";
}

csv_row read_row(string_view text, size_t& position) {
    csv_row cells;
    while (true) {
        string value;
        if (position < text.size() && text[position] == '"') {
            ++position;
            bool closed = false;
            while (position < text.size()) {
                const char character = text[position++];
                if (character == '"') {
                    if (position == text.size() || text[position] != '"') {
                        closed = true;
                        break;
                    }
                    ++position;
                }
                value += character;
            }
            if (!closed) throw runtime_error("Unclosed quoted CSV field");
        } else {
            const size_t start = position;
            while (position < text.size() && string_view(",\r\n").find(text[position]) == string_view::npos) {
                if (text[position] == '"') throw runtime_error("Unexpected quote in CSV field");
                ++position;
            }
            value = string(text.substr(start, position - start));
        }
        cells.push_back(move(value));
        if (position == text.size()) return cells;
        const char separator = text[position++];
        if (separator == ',') continue;
        if (separator == '\r' && position < text.size() && text[position] == '\n') ++position;
        if (separator == '\r' || separator == '\n') return cells;
        throw runtime_error("Unexpected text after a closing CSV quote");
    }
}

template <typename ProcessRow>
void read_table(const native_path& path, const string& label, const csv_row& header, ProcessRow process) {
    const string text = read_text(path, label);
    size_t position = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    size_t row_number = 1;
    try {
        if (read_row(text, position) != header) throw runtime_error("Unexpected CSV header");
        while (position < text.size()) {
            ++row_number;
            const auto fields = read_row(text, position);
            if (fields.size() != header.size()) throw runtime_error("Incorrect CSV column count");
            process(fields);
        }
    } catch (const runtime_error& error) {
        throw runtime_error(label + " row " + to_string(row_number) + ": " + error.what());
    }
}

struct archive_file {
    native_path path;
    native_path temporary;
    native_path backup;
    bool backed_up = false;
    bool installed = false;
};

archive_file archive_at(const string& label) {
    if (blank(label)) throw invalid_argument("Archive path cannot be empty");
    return {absolute_path(label), absolute_path(label + ".tmp"), absolute_path(label + ".bak")};
}

void check_paths(const archive_file& parts, const archive_file& records) {
    for (const auto* first : {&parts.path, &parts.temporary, &parts.backup}) {
        for (const auto* second : {&records.path, &records.temporary, &records.backup}) {
            if (same_path(*first, *second)) throw invalid_argument("Archive paths overlap");
        }
    }
}

void check_no_pending_save(const archive_file& parts, const archive_file& records) {
    for (const auto* file : {&parts, &records}) {
        if (file_exists(file->temporary) || file_exists(file->backup)) {
            throw runtime_error("Archive temporary or backup file already exists");
        }
    }
}

void install_archive(archive_file& file, const string& label) {
    if (file_exists(file.path)) {
        if (!move_file(file.path, file.backup)) throw runtime_error("Cannot back up archive: " + label);
        file.backed_up = true;
    }
    if (!move_file(file.temporary, file.path)) throw runtime_error("Cannot install archive: " + label);
    file.installed = true;
}

bool roll_back(archive_file& file) {
    const bool removed = !file.installed || delete_file(file.path);
    const bool restored = !file.backed_up || (removed && move_file(file.backup, file.path));
    const bool cleaned = delete_file(file.temporary);
    return removed && restored && cleaned;
}

}  // namespace

//双击 build 下的程序时读取项目存档，其他启动方式沿用工作目录存档
data_file data_file::for_application() {
#ifdef _WIN32
    if (uses_parent_archive()) {
        return data_file("../data/parts.csv", "../data/records.csv");
    }
#endif
    return data_file("data/parts.csv", "data/records.csv");
}

void data_file::save_data(const stock_manage& inventory) const {
    const lock_guard<mutex> lock(archive_mutex);
    auto parts_file = archive_at(parts_path);
    auto records_file = archive_at(records_path);
    check_paths(parts_file, records_file);
    check_no_pending_save(parts_file, records_file);

    string parts_text = "\xEF\xBB\xBF";
    append_row(parts_text, part_header);
    for (const auto& item : inventory.parts) {
        const auto* r = dynamic_cast<const resistor*>(item.get());
        const auto* c = dynamic_cast<const capacitor*>(item.get());
        append_row(parts_text, {
            r ? "resistor" : (c ? "capacitor" : "part"), item->part_id, item->name,
            item->lcsc_part_name, item->footprint, item->value, item->category,
            item->manufacturer_part, item->manufacturer, item->supplier_part,
            to_string(item->stock_quantity), item->shelf_number, item->box_number,
            to_string(item->min_stock), r ? r->tolerance : (c ? c->tolerance : ""),
            r ? r->power_watts : "", c ? c->voltage_rated : ""
        });
    }
    string records_text = "\xEF\xBB\xBF";
    append_row(records_text, record_header);
    for (const auto& record : inventory.records) {
        append_row(records_text, {record.operation_time, record.part_id, record.name,
                                   to_string(record.quantity), record.direction, record.source});
    }

    try {
        write_text(parts_file.temporary, parts_text, parts_path);
        write_text(records_file.temporary, records_text, records_path);
        install_archive(parts_file, parts_path);
        install_archive(records_file, records_path);
    } catch (const exception& error) {
        const bool records_restored = roll_back(records_file);
        const bool parts_restored = roll_back(parts_file);
        if (!records_restored || !parts_restored) {
            throw runtime_error(string(error.what()) + "; archive rollback failed, inspect backup files");
        }
        throw;
    }
    const bool parts_cleaned = !parts_file.backed_up || delete_file(parts_file.backup);
    const bool records_cleaned = !records_file.backed_up || delete_file(records_file.backup);
    if (!parts_cleaned || !records_cleaned) throw runtime_error("Archive saved, but backup cleanup failed");
}

void data_file::load_data(stock_manage& inventory) const {
    const lock_guard<mutex> lock(archive_mutex);
    const auto parts_file = archive_at(parts_path);
    const auto records_file = archive_at(records_path);
    check_paths(parts_file, records_file);
    check_no_pending_save(parts_file, records_file);
    stock_manage restored;
    unordered_set<string> ids;
    int largest_id = 0;

    read_table(parts_file.path, parts_path, part_header, [&](const csv_row& fields) {
        if (blank(fields[1]) || blank(fields[2])) throw runtime_error("Part ID and name are required");
        if (!ids.insert(fields[1]).second) throw runtime_error("Duplicate part ID: " + fields[1]);

        unique_ptr<part> item;
        if (fields[0] == "resistor") {
            auto typed = make_unique<resistor>();
            typed->tolerance = fields[14];
            typed->power_watts = fields[15];
            item = move(typed);
        } else if (fields[0] == "capacitor") {
            auto typed = make_unique<capacitor>();
            typed->tolerance = fields[14];
            typed->voltage_rated = fields[16];
            item = move(typed);
        } else if (fields[0] == "part") {
            item = make_unique<part>();
        } else {
            throw runtime_error("Unknown part type: " + fields[0]);
        }
        item->part_id = fields[1];
        item->name = fields[2];
        item->lcsc_part_name = fields[3];
        item->footprint = fields[4];
        item->value = fields[5];
        item->category = fields[6];
        item->manufacturer_part = fields[7];
        item->manufacturer = fields[8];
        item->supplier_part = fields[9];
        item->stock_quantity = integer(fields[10], 0, "stock_quantity");
        item->shelf_number = fields[11];
        item->box_number = fields[12];
        item->min_stock = integer(fields[13], 0, "min_stock");

        const string& id = item->part_id;
        if (id.size() > 2 && id.compare(0, 2, "P-") == 0) {
            int number = 0;
            const char* end = id.data() + id.size();
            const auto result = from_chars(id.data() + 2, end, number);
            if (result.ec == errc{} && result.ptr == end && number > largest_id &&
                id == "P-" + to_string(number)) {
                largest_id = number;
            }
        }
        restored.parts.push_back(move(item));
    });

    read_table(records_file.path, records_path, record_header, [&](const csv_row& fields) {
        if (blank(fields[0]) || blank(fields[1]) || blank(fields[2])) {
            throw runtime_error("Operation time, part ID and name are required");
        }
        if ((fields[4] != "in" && fields[4] != "out") ||
            (fields[5] != "manual" && fields[5] != "BOM")) {
            throw runtime_error("Invalid operation direction or source");
        }
        restored.records.push_back({fields[0], fields[1], fields[2],
                                    integer(fields[3], 1, "quantity"), fields[4], fields[5]});
    });

    inventory.parts.swap(restored.parts);
    inventory.records.swap(restored.records);
    inventory.next_id = largest_id == INT_MAX ? INT_MAX : largest_id + 1;
}
//----------ai_end----------
