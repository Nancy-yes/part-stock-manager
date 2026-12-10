#include "stock_manage.h"
#include "resistor.h"
#include "capacitor.h"
#include <climits>
#include <ctime>
#include <stdexcept>

using namespace std;

//----------ai_begin----------
// AI 复用分类和物料构造逻辑供建档与资料修改使用
stock_manage::part_kind stock_manage::classify_category(string_view category) {
    auto separator = category.find(':');
    if (separator == string_view::npos) {
        separator = category.find(u8"：");
    }
    category = category.substr(0, separator);
    const auto first = category.find_first_not_of(" \t\r\n");
    if (first != string_view::npos) {
        category = category.substr(first, category.find_last_not_of(" \t\r\n") - first + 1);
        if (category == u8"电阻") {
            return part_kind::resistor;
        }
        if (category == u8"电容") {
            return part_kind::capacitor;
        }
    }
    return part_kind::ordinary;
}

namespace {

unique_ptr<part> make_part(const part& info, stock_manage::part_kind kind, const string& tolerance,
                           const string& power_watts, const string& voltage_rated) {
    if (kind == stock_manage::part_kind::resistor) {
        auto item = make_unique<resistor>();
        static_cast<part&>(*item) = info;
        item->tolerance = tolerance;
        item->power_watts = power_watts;
        return item;
    }
    if (kind == stock_manage::part_kind::capacitor) {
        auto item = make_unique<capacitor>();
        static_cast<part&>(*item) = info;
        item->tolerance = tolerance;
        item->voltage_rated = voltage_rated;
        return item;
    }
    return make_unique<part>(info);
}

} // namespace
//----------ai_end----------

//按分类识别类型并保存物料
string stock_manage::add_part(const part& info, const string& tolerance,
                              const string& power_watts, const string& voltage_rated) {
    if (info.name.find_first_not_of(" \t\r\n") == string::npos ||
        info.stock_quantity <= 0 || info.min_stock < 0) {
        throw invalid_argument("Name and positive initial quantity are required");
    }
    if (next_id == INT_MAX) {
        throw overflow_error("Part ID limit reached");
    }
    auto item = make_part(info, classify_category(info.category), tolerance, power_watts, voltage_rated);
    item->part_id = "P-" + to_string(next_id);
    const string assigned_id = item->part_id;  //分配的库存编号
    stock_record record = make_record(*item, item->stock_quantity, "in");  //初始入库记录
    parts.reserve(parts.size() + 1);
    records.push_back(record);
    parts.push_back(move(item));
    ++next_id;
    return assigned_id;
}

//检查数量后增加库存并登记记录
void stock_manage::stock_in(const string& part_id, int quantity) {
    for (const auto& item : parts) {  //当前物料
        if (item->part_id == part_id) {
            if (quantity <= 0 || quantity > INT_MAX - item->stock_quantity) {
                throw invalid_argument("Invalid inbound quantity");
            }
            records.push_back(make_record(*item, quantity, "in"));
            item->stock_quantity += quantity;
            return;
        }
    }
    throw invalid_argument("Part ID not found");
}

//检查可用库存后扣减并登记记录
void stock_manage::stock_out(const string& part_id, int quantity) {
    for (const auto& item : parts) {  //当前物料
        if (item->part_id == part_id) {
            if (quantity <= 0 || quantity > item->stock_quantity) {
                throw invalid_argument("Invalid quantity or insufficient stock");
            }
            records.push_back(make_record(*item, quantity, "out"));
            item->stock_quantity -= quantity;
            return;
        }
    }
    throw invalid_argument("Part ID not found");
}

//按内部编号查找物料
const part* stock_manage::find_part(const string& part_id) const {
    for (const auto& item : parts) {  //当前物料
        if (item->part_id == part_id) {
            return item.get();
        }
    }
    return nullptr;
}

//----------ai_begin----------
// AI 增加全库存读取及保留库存数量和历史记录的资料更新
vector<const part*> stock_manage::get_parts() const {
    vector<const part*> result;
    result.reserve(parts.size());
    for (const auto& item : parts) {
        result.push_back(item.get());
    }
    return result;
}

void stock_manage::update_part(const part& info, const string& tolerance,
                              const string& power_watts, const string& voltage_rated) {
    if (info.name.find_first_not_of(" \t\r\n") == string::npos) {
        throw invalid_argument("Part name is required");
    }
    for (auto& item : parts) {
        if (item->part_id != info.part_id) {
            continue;
        }
        part_kind kind = classify_category(info.category);
        if (item->category == info.category) {
            kind = part_kind::ordinary;
            if (dynamic_cast<const resistor*>(item.get())) {
                kind = part_kind::resistor;
            } else if (dynamic_cast<const capacitor*>(item.get())) {
                kind = part_kind::capacitor;
            }
        }
        auto updated = make_part(info, kind, tolerance, power_watts, voltage_rated);
        updated->stock_quantity = item->stock_quantity;
        updated->min_stock = item->min_stock;
        item = move(updated);
        return;
    }
    throw invalid_argument("Part ID not found");
}
//----------ai_end----------

//按编号修改物料的库存下限
void stock_manage::set_min_stock(const string& part_id, int min_stock) {
    if (min_stock < 0) {
        throw invalid_argument("Minimum stock cannot be negative");
    }
    for (const auto& item : parts) {  //当前物料
        if (item->part_id == part_id) {
            item->min_stock = min_stock;
            return;
        }
    }
    throw invalid_argument("Part ID not found");
}

//筛选当前库存量严格小于下限的物料
vector<const part*> stock_manage::find_low_stock() const {
    vector<const part*> result;  //低库存物料
    for (const auto& item : parts) {  //当前物料
        if (item->stock_quantity < item->min_stock) {
            result.push_back(item.get());
        }
    }
    return result;
}

//提供只读的操作记录
const vector<stock_record>& stock_manage::get_records() const {
    return records;
}

//按登记顺序显示时间、物料、数量、操作类型和来源
void stock_manage::show_records(ostream& output) const {
    const vector<stock_record>& history = get_records();  //操作记录
    if (history.empty()) {
        output << u8"暂无出入库记录\n";
        return;
    }
    output << u8"时间\t物料编号\t名称\t数量\t操作类型\t来源\n";
    for (const stock_record& record : history) {  //当前记录
        string direction_text = record.direction;  //操作类型文字
        string source_text = record.source;  //来源文字
        if (record.direction == "in") {
            direction_text = u8"入库";
        } else if (record.direction == "out") {
            direction_text = u8"出库";
        }
        if (record.source == "manual") {
            source_text = u8"手工";
        }
        output << record.operation_time << '\t'
               << record.part_id << '\t';
        //----------ai_begin----------
        // 显示时转义物料名称中的 Tab 和换行，防止记录错列或错行
        for (char character : record.name) {
            switch (character) {
            case '\t':
                output << "\\t";
                break;
            case '\r':
                output << "\\r";
                break;
            case '\n':
                output << "\\n";
                break;
            default:
                output << character;
            }
        }
        //----------ai_end----------
        output << '\t' << record.quantity << '\t'
               << direction_text << '\t'
               << source_text << '\n';
    }
}

//料号精确匹配，其余字段包含匹配
vector<const part*> stock_manage::search_part(int field, const string& keyword) const {
    if (field < 1 || field > 5) {
        throw invalid_argument("Invalid search field");
    }
    if (keyword.find_first_not_of(" \t\r\n") == string::npos) {
        throw invalid_argument("Search keyword cannot be empty");
    }
    vector<const part*> result;  //查询结果
    for (const auto& item : parts) {  //当前物料
        string field_value;  //待查询字段
        switch (field) {
        case 1:
            field_value = item->supplier_part;
            break;
        case 2:
            field_value = item->name;
            break;
        case 3:
            field_value = item->value;
            break;
        case 4:
            field_value = item->footprint;
            break;
        case 5:
            field_value = item->lcsc_part_name;
            break;
        }
        bool matched = false;  //是否命中
        if (field == 1) {
            matched = field_value == keyword;
        } else {
            matched = field_value.find(keyword) != string::npos;
        }
        if (matched) {
            result.push_back(item.get());
        }
    }
    return result;
}

//生成包含本地时间的手工操作记录
stock_record stock_manage::make_record(const part& item, int quantity,
                                       const string& direction) const {
    time_t now = time(nullptr);  //当前时间
    const tm* local_time = localtime(&now);  //本地时间
    char time_text[20] = {};  //格式化时间
    if (local_time == nullptr ||
        strftime(time_text, sizeof(time_text), "%Y-%m-%d %H:%M:%S", local_time) == 0) {
        throw runtime_error("Cannot format operation time");
    }
    stock_record record;  //操作记录
    record.operation_time = time_text;
    record.part_id = item.part_id;
    record.name = item.name;
    record.quantity = quantity;
    record.direction = direction;
    record.source = "manual";
    return record;
}
