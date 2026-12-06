#include "stock_manage.h"
#include "resistor.h"
#include "capacitor.h"
#include <climits>
#include <stdexcept>

using namespace std;

//唯一料号匹配时自动指定目标，其余明细由调用者填写选择
stock_plan stock_manage::make_stock_plan(const vector<bom_row>& rows) const {
    stock_plan plan;  //入库计划
    for (const bom_row& row : rows) {  //当前明细
        stock_plan_item entry;  //计划项
        entry.row = row;
        int matches = 0;  //匹配数量
        if (!row.supplier_part.empty()) {
            for (const auto& item : parts) {  //当前库存物料
                if (item->supplier_part == row.supplier_part) {
                    entry.target_id = item->part_id;
                    ++matches;
                }
            }
        }
        if (matches != 1) {
            entry.target_id.clear();
        }
        plan.items.push_back(entry);
    }
    return plan;
}

//检查选择并计算各目标的预计库存
vector<stock_preview> stock_manage::operator+(const stock_plan& plan) const {
    vector<stock_preview> result;  //预览结果
    for (const stock_plan_item& entry : plan.items) {  //当前计划项
        if (entry.row.name.find_first_not_of(" \t\r\n") == string::npos ||
            entry.row.quantity <= 0) {
            throw invalid_argument("Invalid BOM name or quantity");
        }
        stock_preview preview;  //当前库存变化
        preview.item = entry;
        preview.quantity = entry.row.quantity;
        if (entry.create_new) {
            if (!entry.target_id.empty()) {
                throw invalid_argument("New part cannot have a merge target");
            }
        } else {
            const part* target = find_part(entry.target_id);  //目标物料
            if (target == nullptr) {
                throw invalid_argument("Choose an existing part or create a new part");
            }
            preview.before_quantity = target->stock_quantity;
        }
        if (preview.quantity > INT_MAX - preview.before_quantity) {
            throw overflow_error("Inbound stock exceeds int range");
        }
        preview.after_quantity = preview.before_quantity + preview.quantity;
        bool merged = false;  //是否已合并
        for (stock_preview& previous : result) {  //已有预览项
            if (!entry.create_new && previous.item.target_id == entry.target_id) {
                //----------ai_begin----------
                // 补上批量入库的累计溢出检查，并改为累加同一物料的数量
                if (preview.quantity > INT_MAX - previous.after_quantity) {
                    throw overflow_error("Inbound stock exceeds int range");
                }
                previous.quantity += preview.quantity;
                previous.after_quantity += preview.quantity;
                //----------ai_end----------
                merged = true;
                break;
            }
        }
        if (!merged) {
            result.push_back(preview);
        }
    }
    return result;
}

//在临时库存中完成整批操作，再统一替换原库存
void stock_manage::confirm_stock_plan(const stock_plan& plan) {
    const vector<stock_preview> previews = *this + plan;  //本次预览
    stock_manage pending;  //待提交库存
    pending.next_id = next_id;
    pending.records = records;
    for (const auto& item : parts) {  //原库存物料
        const resistor* resistor_item = dynamic_cast<const resistor*>(item.get());  //电阻对象
        const capacitor* capacitor_item = dynamic_cast<const capacitor*>(item.get());  //电容对象
        if (resistor_item != nullptr) {
            pending.parts.push_back(unique_ptr<part>(new resistor(*resistor_item)));
        } else if (capacitor_item != nullptr) {
            pending.parts.push_back(unique_ptr<part>(new capacitor(*capacitor_item)));
        } else {
            pending.parts.push_back(unique_ptr<part>(new part(*item)));
        }
    }
    for (const stock_preview& preview : previews) {  //当前预览项
        if (preview.item.create_new) {
            const bom_row& row = preview.item.row;  //新物料资料
            part info;  //通用元器件资料
            info.name = row.name;
            info.lcsc_part_name = row.lcsc_part_name;
            info.footprint = row.footprint;
            info.value = row.value;
            info.manufacturer_part = row.manufacturer_part;
            info.manufacturer = row.manufacturer;
            info.supplier_part = row.supplier_part;
            info.stock_quantity = preview.quantity;
            info.shelf_number = preview.item.shelf_number;
            info.box_number = preview.item.box_number;
            pending.add_part(info, row.tolerance, row.power_watts, row.voltage_rated);
        } else {
            pending.stock_in(preview.item.target_id, preview.quantity);
        }
        pending.records.back().source = "BOM";
    }
    parts.swap(pending.parts);
    records.swap(pending.records);
    next_id = pending.next_id;
}
