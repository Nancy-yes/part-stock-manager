//----------ai_begin----------
//AI 实现库存、低库存和操作记录页面及选中物料的业务操作
#include "gui/stock_window_ai.h"

#include "capacitor.h"
#include "resistor.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace stock_gui {
namespace {

constexpr int no_limit = std::numeric_limits<int>::max();
using kind = stock_manage::part_kind;

const std::vector<table_column> inventory_columns{
    {L"编号", 67}, {L"名称", 110, true}, {L"分类", 92, true}, {L"规格值", 69, true},
    {L"封装", 74, true}, {L"库存", 61, false, true}, {L"库位", 66},
    {L"下限", 62, false, true}, {L"状态", 78}
};
const std::vector<table_column> low_columns{
    {L"编号", 78}, {L"名称", 165, true}, {L"规格值", 115, true},
    {L"库存", 87, false, true}, {L"下限", 87, false, true},
    {L"差值", 86, false, true}, {L"状态", 86}
};
const std::vector<table_column> records_columns{
    {L"时间", 161}, {L"物料编号", 89}, {L"物料名称", 188, true},
    {L"数量", 79, false, true}, {L"方向", 78}, {L"来源", 84}
};

struct material_draft {
    part item;
    std::string tolerance;
    std::string power;
    std::string voltage;
};

//读取现有物料的实际类型与专用规格
kind material_kind(const part& item) {
    if (dynamic_cast<const resistor*>(&item)) {
        return kind::resistor;
    }
    if (dynamic_cast<const capacitor*>(&item)) {
        return kind::capacitor;
    }
    return kind::ordinary;
}

//搭建建档和资料编辑共用表单
bool material_form(HWND owner, const ui_style& style, const part* existing, material_draft& result) {
    const part empty;
    const part& item = existing ? *existing : empty;
    const auto old_kind = material_kind(item);
    std::wstring tolerance, rating;
    if (const auto* r = dynamic_cast<const resistor*>(&item)) {
        tolerance = wide(r->tolerance);
        rating = wide(r->power_watts);
    } else if (const auto* c = dynamic_cast<const capacitor*>(&item)) {
        tolerance = wide(c->tolerance);
        rating = wide(c->voltage_rated);
    }
    const auto classify = [&](const std::wstring& category) {
        return existing && category == wide(item.category) ? old_kind
                                                            : stock_manage::classify_category(utf8(category));
    };
    std::vector<form_field> fields{
        {L"名称（必填）", wide(item.name), {}}, {L"分类", wide(item.category), {}},
        {L"规格值", wide(item.value), {}}, {L"封装", wide(item.footprint), {}},
        {L"供应商料号", wide(item.supplier_part), {}}, {L"立创元件名", wide(item.lcsc_part_name), {}},
        {L"制造商", wide(item.manufacturer), {}}, {L"制造商料号", wide(item.manufacturer_part), {}},
        {L"货架", wide(item.shelf_number), {}}, {L"盒号", wide(item.box_number), {}},
        {L"公差", tolerance, {}}, {L"额定规格", rating, {}}
    };
    if (!existing) {
        fields.push_back({L"初始库存（必填）", L"1", {}});
        fields.push_back({L"库存下限", L"0", {}});
    }
    form_values values;
    const auto validate = [existing](const form_values& inputs) -> form_error {
        if (trimmed(inputs[0]).empty()) {
            return {0, L"请输入物料名称"};
        }
        int number = 0;
        if (!existing && !parse_number(inputs[12], 1, number)) {
            return {12, L"请输入正整数"};
        }
        if (!existing && !parse_number(inputs[13], 0, number)) {
            return {13, L"请输入非负整数"};
        }
        return {};
    };
    auto visible_kind = old_kind;
    const auto update_fields = [&](HWND, const std::vector<HWND>& labels, const std::vector<HWND>& inputs) {
        auto current = visible_kind;
        try {
            current = classify(field_text(inputs[1]));
        } catch (const std::invalid_argument&) {
            return;
        }
        if (current != visible_kind) {
            visible_kind = current;
            SetWindowTextW(inputs[10], current == old_kind ? tolerance.c_str() : L"");
            SetWindowTextW(inputs[11], current == old_kind ? rating.c_str() : L"");
        }
        for (int index : {10, 11}) {
            ShowWindow(labels[index], current != kind::ordinary ? SW_SHOWNA : SW_HIDE);
            ShowWindow(inputs[index], current != kind::ordinary ? SW_SHOWNA : SW_HIDE);
        }
        SetWindowTextW(labels[11], current == kind::resistor ? L"额定功率" : L"额定电压");
    };
    const auto heading = existing ? L"修改物料资料" : L"手工建档";
    const auto hint = existing ? wide(item.part_id) + L"　" + wide(item.name)
                               : L"填写名称和初始库存。分类可填“电阻”“电容”或具体子分类。";
    if (!edit_form(owner, style, heading, hint, fields, values, validate, true, update_fields)) {
        return false;
    }
    if (existing && std::equal(values.begin(), values.end(), fields.begin(),
                               [](const auto& value, const auto& field) { return value == field.value; })) {
        return false;
    }
    result.item = item;
    auto& draft = result.item;
    draft.name = utf8(values[0]);
    draft.category = utf8(values[1]);
    draft.value = utf8(values[2]);
    draft.footprint = utf8(values[3]);
    draft.supplier_part = utf8(values[4]);
    draft.lcsc_part_name = utf8(values[5]);
    draft.manufacturer = utf8(values[6]);
    draft.manufacturer_part = utf8(values[7]);
    draft.shelf_number = utf8(values[8]);
    draft.box_number = utf8(values[9]);
    const auto final_kind = classify(values[1]);
    if (final_kind != kind::ordinary) {
        result.tolerance = utf8(values[10]);
    }
    if (final_kind == kind::resistor) {
        result.power = utf8(values[11]);
    } else if (final_kind == kind::capacitor) {
        result.voltage = utf8(values[11]);
    }
    if (!existing) {
        parse_number(values[12], 1, draft.stock_quantity);
        parse_number(values[13], 0, draft.min_stock);
    }
    return true;
}

//组合货架和盒号供紧凑表格显示
std::wstring location(const part& item) {
    if (item.shelf_number.empty()) {
        return wide(item.box_number);
    }
    if (item.box_number.empty()) {
        return wide(item.shelf_number);
    }
    return wide(item.shelf_number) + L" / " + wide(item.box_number);
}

//组织选中物料的操作确认标题
std::wstring part_heading(const part& item) {
    return wide(item.part_id) + L"　" + wide(item.name);
}

} //namespace

//显示当前页面的数据并保留同一物料的选择
void stock_window::refresh_table() {
    const auto* previous = selected_part();
    const auto previous_id = previous ? previous->part_id : std::string{};
    const auto& desired = current == inventory_page ? inventory_columns
                       : (current == low_page ? low_columns : records_columns);
    view_rows.clear();
    part_ids.clear();
    const auto keyword = current == inventory_page ? trimmed(field_text(query)) : std::wstring{};
    std::wstring hint;
    int selected = -1;
    if (!ready) {
        hint = L"存档未加载";
    } else if (current == records_page) {
        for (const auto& record : model.get_records()) {
            view_rows.push_back({{wide(record.operation_time), wide(record.part_id), wide(record.name),
                                  std::to_wstring(record.quantity), record.direction == "in" ? L"入库" : L"出库",
                                  record.source == "manual" ? L"手工" : L"BOM"}});
        }
        hint = view_rows.empty() ? L"暂无操作记录" : std::to_wstring(view_rows.size()) + L" 条记录";
    } else {
        const auto parts = current == low_page ? model.find_low_stock()
                         : (keyword.empty() ? model.get_parts()
                                            : model.search_part(static_cast<int>(SendMessageW(filter, CB_GETCURSEL, 0, 0)) + 1,
                                                                utf8(keyword)));
        for (const auto* item : parts) {
            if (item->part_id == previous_id) {
                selected = static_cast<int>(view_rows.size());
            }
            part_ids.push_back(item->part_id);
            const bool low = item->stock_quantity < item->min_stock;
            if (current == low_page) {
                view_rows.push_back({{wide(item->part_id), wide(item->name), wide(item->value),
                                      std::to_wstring(item->stock_quantity), std::to_wstring(item->min_stock),
                                      std::to_wstring(item->min_stock - item->stock_quantity), L"低库存"}, warning});
            } else {
                view_rows.push_back({{wide(item->part_id), wide(item->name), wide(item->category),
                                      wide(item->value), wide(item->footprint), std::to_wstring(item->stock_quantity),
                                      location(*item), std::to_wstring(item->min_stock), low ? L"低库存" : L"正常"},
                                     low ? warning : accent});
            }
        }
        if (view_rows.empty()) {
            hint = current == low_page ? L"暂无低库存物料" : (keyword.empty() ? L"库存为空" : L"未找到符合条件的物料");
        } else {
            hint = std::to_wstring(view_rows.size()) + (current == low_page ? L" 项低库存物料" : L" 项物料");
        }
    }
    changing = true;
    if (rendered != current) {
        columns = desired;
        set_columns(table, columns);
        rendered = current;
    }
    SetWindowTextW(summary, hint.c_str());
    set_rows(table, view_rows, selected);
    resize_columns(table, style, columns);
    changing = false;
    refresh_actions();
}

//按稳定编号获取当前选中的物料
const part* stock_window::selected_part() const {
    const int index = selected_row(table);
    return index < 0 || static_cast<std::size_t>(index) >= part_ids.size()
        ? nullptr : model.find_part(part_ids[index]);
}

//没有选中物料时停用有关按钮
void stock_window::refresh_actions() {
    const bool selected = ready && selected_part();
    for (auto control : {stock_in, stock_out, minimum, detail, edit}) {
        EnableWindow(control, selected);
    }
    for (auto control : {add, filter, query}) {
        EnableWindow(control, ready);
    }
}

//收集建档资料，确认初始库存后创建物料
void stock_window::create_part() {
    material_draft draft;
    if (!material_form(window, style, nullptr, draft)) {
        return;
    }
    const auto summary = wide(draft.item.name) + L"\n初始入库 " +
                         std::to_wstring(draft.item.stock_quantity) + L" 件";
    if (ask(window, L"确认建档", summary, {L"建档并入库", L"返回"}) != 0) {
        return;
    }
    const auto id = model.add_part(draft.item, draft.tolerance, draft.power, draft.voltage);
    changed();
    show_feedback(L"已建档  " + wide(id) + L"  " + wide(draft.item.name));
}

//显示物料的完整资料和派生类规格
void stock_window::show_part() {
    if (const auto* item = selected_part()) {
        const auto type = material_kind(*item);
        const auto suffix = type == kind::resistor ? L"电阻" : (type == kind::capacitor ? L"电容" : L"普通物料");
        auto text = L"物料类型  " + std::wstring(suffix) + L"\n\n" + wide(item->format_details());
        const std::pair<std::wstring, std::wstring> labels[] = {
            {L"Part ID: ", L"编号  "}, {L"Name: ", L"名称  "},
            {L"LCSC Part Name: ", L"立创元件名  "}, {L"Footprint: ", L"封装  "},
            {L"Value: ", L"规格值  "}, {L"Category: ", L"分类  "},
            {L"Manufacturer Part: ", L"制造商料号  "}, {L"Manufacturer: ", L"制造商  "},
            {L"Supplier Part: ", L"供应商料号  "}, {L"Stock Quantity: ", L"库存  "},
            {L"Shelf Number: ", L"货架  "}, {L"Box Number: ", L"盒号  "},
            {L"Minimum Stock: ", L"下限  "}, {L"Tolerance: ", L"公差  "},
            {L"Power (Watts): ", L"额定功率  "}, {L"Voltage Rated: ", L"额定电压  "}
        };
        for (const auto& label : labels) {
            const auto offset = text.find(L"\n" + label.first);
            if (offset != std::wstring::npos) {
                text.replace(offset + 1, label.first.size(), label.second);
            }
        }
        show_text(window, style, L"物料详情", text);
    }
}

//修改物料资料，库存数量和流水由业务层保留
void stock_window::modify_part() {
    const auto* item = selected_part();
    material_draft draft;
    if (!item || !material_form(window, style, item, draft)) {
        return;
    }
    auto summary = part_heading(*item) + L"\n新名称  " + wide(draft.item.name);
    if (item->category != draft.item.category) {
        summary += L"\n新分类  " + wide(draft.item.category);
        if (stock_manage::classify_category(draft.item.category) != material_kind(*item)) {
            summary += L"\n分类变更会按新类型保存专用规格。";
        }
    }
    if (ask(window, L"确认修改资料", summary, {L"保存资料修改", L"返回"}) != 0) {
        return;
    }
    model.update_part(draft.item, draft.tolerance, draft.power, draft.voltage);
    changed();
    show_feedback(L"已修改物料资料");
}

//校验出入库数量并确认操作摘要
void stock_window::change_stock(bool outbound) {
    const auto* item = selected_part();
    if (!item) {
        return;
    }
    const int before = item->stock_quantity;
    const auto action = outbound ? L"出库" : L"入库";
    if (outbound && before == 0) {
        show_feedback(L"当前库存为 0，无法出库", true);
        return;
    }
    if (!outbound && before == no_limit) {
        show_feedback(L"当前库存已达到数量上限", true);
        return;
    }
    int quantity = 0;
    const auto validate = [&](const form_values& values) -> form_error {
        if (!parse_number(values[0], 1, quantity)) {
            return {0, L"请输入正整数"};
        }
        if (outbound && quantity > before) {
            return {0, L"库存不足，缺 " + std::to_wstring(quantity - before) + L" 件"};
        }
        if (!outbound && quantity > no_limit - before) {
            return {0, L"入库将超出库存上限"};
        }
        return {};
    };
    form_values values;
    if (!edit_form(window, style, action, part_heading(*item) + L"\n当前库存  " + std::to_wstring(before),
                   {{L"操作数量", L"1", {}}}, values, validate)) {
        return;
    }
    const int after = outbound ? before - quantity : before + quantity;
    const auto summary = part_heading(*item) + L"\n" + action + L" " + std::to_wstring(quantity) +
                         L" 件\n库存  " + std::to_wstring(before) + L" → " + std::to_wstring(after);
    if (ask(window, (std::wstring(L"确认") + action).c_str(), summary, {L"确认执行", L"返回"}) != 0) {
        return;
    }
    if (outbound) {
        model.stock_out(item->part_id, quantity);
    } else {
        model.stock_in(item->part_id, quantity);
    }
    changed();
    show_feedback(std::wstring(L"已") + action + L"，当前库存 " + std::to_wstring(after));
}

//设置低库存阈值，允许将下限设为零
void stock_window::change_minimum() {
    const auto* item = selected_part();
    if (!item) {
        return;
    }
    int count = 0;
    form_values values;
    const auto check = [&](const form_values& input) -> form_error {
        return parse_number(input[0], 0, count) ? form_error{} : form_error{0, L"请输入非负整数"};
    };
    if (!edit_form(window, style, L"设置库存下限", part_heading(*item),
                   {{L"库存下限", std::to_wstring(item->min_stock), {}}}, values, check) ||
        count == item->min_stock) {
        return;
    }
    const auto summary = part_heading(*item) + L"\n库存下限  " +
                         std::to_wstring(item->min_stock) + L" → " + std::to_wstring(count);
    if (ask(window, L"确认库存下限", summary, {L"确认修改", L"返回"}) != 0) {
        return;
    }
    model.set_min_stock(item->part_id, count);
    changed();
    show_feedback(L"库存下限已设为 " + std::to_wstring(count));
}

} //namespace stock_gui
//----------ai_end----------
