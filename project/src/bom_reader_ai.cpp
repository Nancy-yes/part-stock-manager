//----------ai_begin----------
// AI 实现 BOM 解码、分列和校验，Category 映射由用户补充
#include "bom_reader_ai.h"

#include <cerrno>
#include <charconv>
#include <codecvt>
#include <cstdio>
#include <locale>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace {

std::runtime_error line_error(std::size_t line, const std::string& message) {
    return std::runtime_error("BOM line " + std::to_string(line) + ": " + message);
}

std::string_view trim(std::string_view text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string read_text(const std::string& path) {
#ifdef _WIN32
    // MinGW 下使用宽字符路径打开含中文文件名的样例
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> path_converter;
    const std::wstring wide_path = path_converter.from_bytes(path);
    std::FILE* input = _wfopen(wide_path.c_str(), L"rb");
#else
    std::FILE* input = std::fopen(path.c_str(), "rb");
#endif
    const std::unique_ptr<std::FILE, decltype(&std::fclose)> file(input, &std::fclose);
    if (!file) {
        throw std::system_error(errno, std::generic_category(), "Cannot open BOM file: " + path);
    }

    std::string bytes;
    char buffer[4096];
    while (const std::size_t count = std::fread(buffer, 1, sizeof(buffer), file.get())) {
        bytes.append(buffer, count);
    }
    if (std::ferror(file.get())) {
        throw std::runtime_error("Cannot read BOM file: " + path);
    }
    std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t> converter;

    // 先将样例的 UTF-16 LE 文本转成 UTF-8，再按字符分列
    if (bytes.compare(0, 2, "\xFF\xFE") == 0) {
        if (bytes.size() % 2 != 0) {
            throw std::runtime_error("Invalid UTF-16 LE BOM file encoding");
        }
        std::u16string text;
        text.reserve((bytes.size() - 2) / 2);
        for (std::size_t i = 2; i < bytes.size(); i += 2) {
            const auto low = static_cast<unsigned char>(bytes[i]);
            const auto high = static_cast<unsigned char>(bytes[i + 1]);
            text += static_cast<char16_t>(low | (high << 8));
        }
        try {
            std::string utf8 = converter.to_bytes(text);
            if (converter.converted() == text.size()) {
                return utf8;
            }
        } catch (const std::range_error&) {
            // 将转换失败统一报告为编码无效
        }
        throw std::runtime_error("Invalid UTF-16 LE BOM file encoding");
    }

    if (bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        bytes.erase(0, 3);
    }
    try {
        converter.from_bytes(bytes);
        if (converter.converted() == bytes.size() && bytes.find('\0') == std::string::npos) {
            return bytes;
        }
    } catch (const std::range_error&) {
        // 将转换失败统一报告为编码无效
    }
    throw std::runtime_error("Unsupported or invalid BOM file encoding; use UTF-16 LE or UTF-8");
}

bool is_line_break(char character) {
    return character == '\n' || character == '\r';
}

std::string read_field(std::string_view text, std::size_t& offset, std::size_t& line) {
    if (offset == text.size() || text[offset] != '"') {
        const std::size_t start = offset;
        const std::size_t end = text.find_first_of("\t\r\n", start);
        offset = end == std::string_view::npos ? text.size() : end;
        return std::string(text.substr(start, offset - start));
    }

    // 引号内的 Tab 和换行属于字段，两个连续的引号表示一个引号
    const std::size_t start_line = line;
    ++offset;
    std::string field;
    while (offset < text.size()) {
        const char character = text[offset++];
        if (character == '"') {
            if (offset < text.size() && text[offset] == '"') {
                field += '"';
                ++offset;
                continue;
            }
            if (offset < text.size() && text[offset] != '\t' && !is_line_break(text[offset])) {
                throw line_error(start_line, "unexpected text after a closing quote");
            }
            return field;
        }
        if (character == '\n' ||
            (character == '\r' && (offset == text.size() || text[offset] != '\n'))) {
            ++line;
        }
        field += character;
    }
    throw line_error(start_line, "unclosed quoted field");
}

std::vector<std::string> read_cells(std::string_view text, std::size_t& offset,
                                   std::size_t& line) {
    std::vector<std::string> cells;
    while (true) {
        cells.push_back(read_field(text, offset, line));
        if (offset == text.size() || text[offset] != '\t') {
            break;
        }
        ++offset;
    }
    if (offset < text.size()) {
        if (text[offset++] == '\r' && offset < text.size() && text[offset] == '\n') {
            ++offset;
        }
        ++line;
    }
    return cells;
}

int read_quantity(std::string_view field, std::size_t line) {
    const std::string_view value = trim(field);
    if (value.empty()) {
        throw line_error(line, "Quantity is required");
    }

    int quantity = 0;
    const char* end = value.data() + value.size();
    const auto result = std::from_chars(value.data(), end, quantity);
    if (result.ec != std::errc{} || result.ptr != end || quantity <= 0) {
        throw line_error(line, "Quantity must be a positive integer within the int range");
    }
    return quantity;
}

}  // namespace

std::vector<bom_row> read_bom(const std::string& path) {
    const std::string text = read_text(path);
    std::size_t offset = 0;
    std::size_t line = 1;
    const auto headers = read_cells(text, offset, line);
    std::unordered_map<std::string, std::size_t> columns;
    for (std::size_t i = 0; i < headers.size(); ++i) {
        const std::string name(trim(headers[i]));
        if (!name.empty() && !columns.emplace(name, i).second) {
            throw line_error(1, "duplicate column: " + name);
        }
    }
    if (columns.count("Name") == 0 || columns.count("Quantity") == 0) {
        std::string missing = columns.count("Name") == 0 ? "Name" : "";
        if (columns.count("Quantity") == 0) {
            if (!missing.empty()) {
                missing += ", ";
            }
            missing += "Quantity";
        }
        throw line_error(1, "missing required column(s): " + missing);
    }

    std::vector<bom_row> rows;
    while (offset < text.size()) {
        const std::size_t row_line = line;
        const bool blank_line = is_line_break(text[offset]);
        const auto cells = read_cells(text, offset, line);
        if (blank_line) {
            continue;
        }
        if (cells.size() != headers.size()) {
            throw line_error(row_line, "column count does not match the header");
        }

        const auto field = [&columns, &cells](const char* name) -> std::string {
            const auto column = columns.find(name);
            return column == columns.end() ? std::string{} : cells[column->second];
        };
        bom_row row;
        row.name = field("Name");
        if (trim(row.name).empty()) {
            throw line_error(row_line, "Name is required");
        }
        row.quantity = read_quantity(field("Quantity"), row_line);
        row.lcsc_part_name = field("LCSC Part Name");
        row.footprint = field("Footprint");
        row.value = field("Value");
        row.category = field("Category");
        row.manufacturer_part = field("Manufacturer Part");
        row.manufacturer = field("Manufacturer");
        row.supplier_part = field("Supplier Part");
        row.tolerance = field("Tolerance");
        row.voltage_rated = field("Voltage Rated");
        row.power_watts = field("Power(Watts)");
        rows.push_back(std::move(row));
    }
    return rows;
}
//----------ai_end----------
