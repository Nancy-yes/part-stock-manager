#include "stock_manage.h"
#include "resistor.h"
#include "capacitor.h"
#include <algorithm>
#include <cctype>
#include <climits>
#include <ctime>
#include <regex>
#include <stdexcept>

using namespace std;

//按规格值识别类型并保存物料
string stock_manage::add_part(const part& info, const string& tolerance,
                              const string& power_watts, const string& voltage_rated) {
    if (info.name.find_first_not_of(" \t\r\n") == string::npos ||
        info.stock_quantity <= 0 || info.min_stock < 0) {
        throw invalid_argument("Name and positive initial quantity are required");
    }
    if (next_id == INT_MAX) {
        throw overflow_error("Part ID limit reached");
    }
    string unit_value = info.value;  //用于判断单位的规格值
    unit_value.erase(remove_if(unit_value.begin(), unit_value.end(),
        [](unsigned char character) { return isspace(character); }), unit_value.end());
    const regex capacitor_rule(R"([ \t]*[0-9]+(\.[0-9]+)?[ \t]*(pF|nF|uF|mF|F)[ \t]*)");  //电容规格规则
    const bool is_capacitor = regex_match(info.value, capacitor_rule);  //是否符合电容规格
    unique_ptr<part> item;  //待建档的元器件
    if (is_capacitor ||
        (unit_value.size() >= 2 && unit_value.compare(unit_value.size() - 2, 2, "Ω") == 0) ||
        (unit_value.size() >= 3 && unit_value.compare(unit_value.size() - 3, 3, "Ohm") == 0)) {
        if (is_capacitor) {
            unique_ptr<capacitor> new_capacitor(new capacitor);  //电容对象
            new_capacitor->tolerance = tolerance;
            new_capacitor->voltage_rated = voltage_rated;
            item = move(new_capacitor);
        } else {
            unique_ptr<resistor> new_resistor(new resistor);  //电阻对象
            new_resistor->tolerance = tolerance;
            new_resistor->power_watts = power_watts;
            item = move(new_resistor);
        }
    } else {
        item.reset(new part);
    }
    static_cast<part&>(*item) = info;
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

//提供只读的操作记录
const vector<stock_record>& stock_manage::get_records() const {
    return records;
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
