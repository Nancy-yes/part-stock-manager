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
    if (plan.is_outbound) {
        throw invalid_argument("Use minus for an outbound plan");
    }
    vector<stock_preview> result;  //预览结果
    for (const stock_plan_item& entry : plan.items) {  //当前计划项
        if (entry.skip) {
            continue;
        }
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
    vector<stock_preview> previews;  //本次预览
    if (plan.is_outbound) {
        previews = *this - plan;
        for (const stock_preview& preview : previews) {  //当前预览项
            if (preview.shortage_quantity > 0) {
                throw invalid_argument("Insufficient stock: " + preview.item.target_id);
            }
        }
    } else {
        previews = *this + plan;
    }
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
        if (plan.is_outbound) {
            pending.stock_out(preview.item.target_id, preview.quantity);
        } else if (preview.item.create_new) {
            const bom_row& row = preview.item.row;  //新物料资料
            part info;  //通用元器件资料
            info.name = row.name;
            info.lcsc_part_name = row.lcsc_part_name;
            info.footprint = row.footprint;
            info.value = row.value;
            info.category = row.category;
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

//按板数生成出库计划，未匹配项留待手动选择
stock_plan stock_manage::make_outbound_plan(const vector<bom_row>& rows, int board_count) const {
    if (board_count <= 0) {
        throw invalid_argument("Board count must be positive");
    }
    stock_plan plan = make_stock_plan(rows);  //出库计划
    plan.is_outbound = true;
    plan.board_count = board_count;
    return plan;
}

//合计同一物料的需求并计算库存缺口
vector<stock_preview> stock_manage::operator-(const stock_plan& plan) const {
    if (!plan.is_outbound || plan.board_count <= 0) {
        throw invalid_argument("Invalid outbound plan");
    }
    vector<stock_preview> result;  //出库预览
    for (const stock_plan_item& entry : plan.items) {  //当前明细
        if (entry.skip) {
            continue;
        }
        if (entry.create_new) {
            throw invalid_argument("Outbound requires an existing part");
        }
        if (entry.row.quantity <= 0 || entry.row.quantity > INT_MAX / plan.board_count) {
            throw invalid_argument("Invalid or excessive BOM quantity");
        }
        const part* target = find_part(entry.target_id);  //目标库存
        if (target == nullptr) {
            throw invalid_argument("Choose a part or skip the unmatched row");
        }
        const int required_quantity = entry.row.quantity * plan.board_count;  //需求数量
        bool merged = false;  //是否合并到已有预览
        for (stock_preview& previous : result) {  //已有预览项
            if (previous.item.target_id == entry.target_id) {
                if (required_quantity > INT_MAX - previous.quantity) {
                    throw overflow_error("Total demand exceeds int range");
                }
                previous.quantity += required_quantity;
                merged = true;
                break;
            }
        }
        if (!merged) {
            stock_preview preview;  //新增预览项
            preview.item = entry;
            preview.before_quantity = target->stock_quantity;
            preview.quantity = required_quantity;
            result.push_back(preview);
        }
    }
    for (stock_preview& preview : result) {  //当前预览项
        preview.after_quantity = preview.before_quantity - preview.quantity;
        if (preview.after_quantity < 0) {
            preview.shortage_quantity = -preview.after_quantity;
        }
    }
    return result;
}
