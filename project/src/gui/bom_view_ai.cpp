//----------ai_begin----------
//AI 实现 BOM 文件导入、逐行匹配、库存预览与整批确认
#include "gui/stock_window_ai.h"

#include "bom_reader_ai.h"

#include <algorithm>
#include <numeric>
#include <unordered_map>
#include <utility>

namespace stock_gui {
namespace {

//生成用于表格和确认框的数量摘要
std::wstring amount_summary(const std::vector<stock_preview>& previews) {
    const auto total = std::accumulate(previews.begin(), previews.end(), 0LL,
                                       [](long long sum, const stock_preview& item) { return sum + item.quantity; });
    return std::to_wstring(previews.size()) + L" 项物料，合计 " + std::to_wstring(total) + L" 件";
}

//识别尚未处理的 BOM 明细行
bool unresolved(const stock_plan_item& item) {
    return !item.skip && !item.create_new && item.target_id.empty();
}

} //namespace

//从文件选择框导入并按当前方向生成草稿
void stock_window::import_bom() {
    const auto path = choose_bom_file(window);
    if (path.empty()) {
        return;
    }
    try {
        auto rows = read_bom(utf8(path));
        if (rows.empty()) {
            show_feedback(L"BOM 没有物料明细", true);
            return;
        }
        const bool outbound = SendMessageW(mode, CB_GETCURSEL, 0, 0) == 1;
        auto next_plan = outbound ? model.make_outbound_plan(rows, 1) : model.make_stock_plan(rows);
        bom_rows = std::move(rows);
        plan = std::move(next_plan);
        bom_path = path;
        SetWindowTextW(file_path, bom_path.c_str());
        invalidate_preview();
        refresh_bom();
        show_feedback(L"已导入 " + std::to_wstring(bom_rows.size()) + L" 行 BOM");
    } catch (const std::exception& error) {
        const auto message = L"导入失败：" + wide(error.what());
        show_feedback(message, true);
        ask(window, L"无法导入 BOM", message, {L"知道了"}, true);
    }
}

//切换处理方向，已有明细按新方向重新匹配
void stock_window::change_mode() {
    const bool outbound = SendMessageW(mode, CB_GETCURSEL, 0, 0) == 1;
    if (!bom_rows.empty()) {
        if (ask(window, L"切换出入库方向", L"切换会按新方向重新匹配当前 BOM，并清除这次的手工选择。",
                {L"切换方向", L"返回"}) != 0) {
            SendMessageW(mode, CB_SETCURSEL, plan.is_outbound ? 1 : 0, 0);
            return;
        }
        plan = outbound ? model.make_outbound_plan(bom_rows, 1) : model.make_stock_plan(bom_rows);
    }
    const auto list_style = GetWindowLongPtrW(bom_table, GWL_STYLE);
    SetWindowLongPtrW(bom_table, GWL_STYLE,
                      outbound ? list_style | LVS_SINGLESEL : list_style & ~LVS_SINGLESEL);
    invalidate_preview();
    refresh_bom();
    layout();
}

//列出匹配状态及预览中的每项库存变化
void stock_window::refresh_bom(int selected) {
    const auto pending = std::count_if(plan.items.begin(), plan.items.end(), unresolved);
    auto caption = std::wstring(L"BOM 明细");
    if (plan.items.empty()) {
        caption += L"  ·  请选择 BOM 文件";
    } else {
        caption += L"  ·  " + std::to_wstring(plan.items.size()) + L" 行";
        if (pending > 0) {
            caption += L"  ·  " + std::to_wstring(pending) + L" 行待处理";
        }
    }
    SetWindowTextW(source_caption, caption.c_str());
    bom_display.clear();
    for (std::size_t index = 0; index < plan.items.size(); ++index) {
        const auto& item = plan.items[index];
        std::wstring action;
        auto color = accent;
        if (item.skip) {
            action = L"已跳过";
            color = muted;
        } else if (item.create_new) {
            action = L"新建物料";
        } else if (unresolved(item)) {
            action = L"待处理";
            color = warning;
        } else {
            action = (plan.is_outbound ? L"从 " : L"合并至 ") + wide(item.target_id);
        }
        bom_display.push_back({{std::to_wstring(index + 1), wide(item.row.name),
                                wide(item.row.supplier_part), std::to_wstring(item.row.quantity),
                                action}, color});
    }
    changing = true;
    set_rows(bom_table, bom_display, selected);
    changing = false;
    refresh_bom_actions();
}

//根据草稿完整性和缺料结果更新操作权限
void stock_window::refresh_bom_actions() {
    const auto selected = ListView_GetSelectedCount(bom_table);
    const bool inbound = SendMessageW(mode, CB_GETCURSEL, 0, 0) == 0;
    const bool all_selected = selected > 0 && selected == plan.items.size();
    SetWindowTextW(select_all, all_selected ? L"取消全选" : L"全选");
    EnableWindow(select_all, ready && inbound && !plan.items.empty());
    EnableWindow(create_selected, ready && inbound && selected > 0);
    EnableWindow(match, ready && selected == 1);
    EnableWindow(row_detail, ready && selected == 1);
    EnableWindow(preview, ready && !plan.items.empty());
    EnableWindow(cancel, ready && !plan.items.empty());
    EnableWindow(apply, ready && preview_valid && !previews.empty() && !shortage);
}

//一次选中或取消选择所有入库明细
void stock_window::toggle_bom_selection() {
    if (plan.is_outbound || plan.items.empty()) {
        return;
    }
    const bool all_selected = ListView_GetSelectedCount(bom_table) == plan.items.size();
    changing = true;
    ListView_SetItemState(bom_table, -1, all_selected ? 0 : LVIS_SELECTED, LVIS_SELECTED);
    changing = false;
    refresh_bom_actions();
}

//把选中行统一设为新建，原库存等到整批确认才更新
void stock_window::create_selected_bom_rows() {
    if (plan.is_outbound) {
        return;
    }
    std::vector<int> selected;
    for (int row = selected_row(bom_table); row >= 0; row = ListView_GetNextItem(bom_table, row, LVNI_SELECTED)) {
        selected.push_back(row);
    }
    if (selected.empty()) {
        return;
    }

    auto draft = plan.items;
    int existing_targets = 0;
    for (int index : selected) {
        auto& item = draft[index];
        if (!item.target_id.empty()) {
            ++existing_targets;
        }
        item.target_id.clear();
        item.create_new = true;
        item.skip = false;
    }
    std::unordered_map<std::string, std::size_t> first_row;
    for (std::size_t index = 0; index < draft.size(); ++index) {
        const auto& item = draft[index];
        if (!item.create_new || item.skip || item.row.supplier_part.empty()) {
            continue;
        }
        const auto result = first_row.emplace(item.row.supplier_part, index);
        if (!result.second) {
            show_feedback(L"第 " + std::to_wstring(result.first->second + 1) + L" 和第 " +
                          std::to_wstring(index + 1) + L" 行料号重复，请分别处理后再批量新建", true);
            return;
        }
    }
    if (existing_targets > 0 &&
        ask(window, L"改为新建物料", L"选中的 " + std::to_wstring(selected.size()) +
            L" 行将设置为新建，其中 " + std::to_wstring(existing_targets) +
            L" 行已有合并目标。最终确认入库时，这些行也会创建独立的库存物料。",
            {L"改为新建", L"保留原匹配"}) != 0) {
        return;
    }
    plan.items = std::move(draft);
    invalidate_preview();
    refresh_bom(selected.front());
    changing = true;
    for (int index : selected) {
        ListView_SetItemState(bom_table, index, LVIS_SELECTED, LVIS_SELECTED);
    }
    changing = false;
    refresh_bom_actions();
    show_feedback(L"已将 " + std::to_wstring(selected.size()) + L" 行设为新建物料，可以生成预览");
}

//清除板数、匹配或库存变动前的预览
void stock_window::invalidate_preview() {
    preview_valid = false;
    shortage = false;
    previews.clear();
    preview_display.clear();
    set_rows(preview_table, preview_display);
    SetWindowTextW(preview_caption, L"库存预览  ·  尚未生成");
    refresh_bom_actions();
}

//为选中行指定已有物料、新建或跳过
void stock_window::match_bom_row() {
    const int selected = selected_row(bom_table);
    if (ListView_GetSelectedCount(bom_table) != 1 ||
        selected < 0 || static_cast<std::size_t>(selected) >= plan.items.size()) {
        return;
    }
    auto& item = plan.items[selected];
    const auto candidates = trimmed(wide(item.row.supplier_part)).empty()
        ? std::vector<const part*>{} : model.search_part(1, item.row.supplier_part);
    const auto all = model.get_parts();
    std::vector<const part*> targets = candidates;
    for (const auto* entry : all) {
        if (std::find(candidates.begin(), candidates.end(), entry) == candidates.end()) {
            targets.push_back(entry);
        }
    }
    std::vector<std::wstring> target_choices;
    int initial_target = 0;
    for (std::size_t index = 0; index < targets.size(); ++index) {
        const auto* entry = targets[index];
        target_choices.push_back(wide(entry->part_id) + L"  " + one_line(wide(entry->name)) +
                                 L"  库存 " + std::to_wstring(entry->stock_quantity));
        if (entry->part_id == item.target_id) {
            initial_target = static_cast<int>(index);
        }
    }
    if (target_choices.empty()) {
        target_choices.push_back(L"暂无可匹配的物料");
    }
    std::vector<std::wstring> ways{plan.is_outbound ? L"指定已有物料" : L"合并到已有物料", L"跳过本行"};
    if (!plan.is_outbound) {
        ways.push_back(L"新建物料");
    }
    const int initial_method = item.skip ? 1 : (item.create_new || (!plan.is_outbound && targets.empty()) ? 2 : 0);
    std::vector<form_field> fields{
        {L"处理方式", std::to_wstring(initial_method), ways},
        {L"目标物料", std::to_wstring(initial_target), target_choices}
    };
    if (!plan.is_outbound) {
        fields.push_back({L"新物料货架", wide(item.shelf_number), {}});
        fields.push_back({L"新物料盒号", wide(item.box_number), {}});
    }
    const auto enable_fields = [](HWND, const std::vector<HWND>& labels, const std::vector<HWND>& controls) {
        const auto choice = SendMessageW(controls[0], CB_GETCURSEL, 0, 0);
        for (std::size_t index = 1; index < controls.size(); ++index) {
            const bool enable = index == 1 ? choice == 0 : choice == 2;
            EnableWindow(controls[index], enable);
            EnableWindow(labels[index], enable);
        }
    };
    int method = 0, target = 0;
    const auto validate = [&](const form_values& values) -> form_error {
        parse_number(values[0], 0, method);
        if (method == 0 &&
            (!parse_number(values[1], 0, target) || static_cast<std::size_t>(target) >= targets.size())) {
            return {1, L"请选择有效物料"};
        }
        if (method == 2 && !item.row.supplier_part.empty()) {
            const bool duplicate = std::any_of(plan.items.begin(), plan.items.end(),
                                               [&item](const stock_plan_item& other) {
                return &other != &item && !other.skip && other.create_new &&
                       other.row.supplier_part == item.row.supplier_part;
            });
            if (duplicate) {
                return {0, L"该料号已有一行选择新建"};
            }
        }
        return {};
    };
    form_values values;
    const auto hint = L"第 " + std::to_wstring(selected + 1) + L" 行  " + one_line(wide(item.row.name)) +
                      L"\n供应商料号  " + wide(item.row.supplier_part);
    if (!edit_form(window, style, L"处理 BOM 明细", hint, fields, values, validate, false, enable_fields)) {
        return;
    }
    item.skip = method == 1;
    item.create_new = method == 2;
    item.target_id = method == 0 ? targets[target]->part_id : std::string{};
    item.shelf_number = method == 2 ? utf8(values[2]) : std::string{};
    item.box_number = method == 2 ? utf8(values[3]) : std::string{};
    invalidate_preview();
    refresh_bom(selected);
    show_feedback(L"已更新该行处理方式");
}

//查看有长名称、封装或规格的 BOM 明细
void stock_window::show_bom_row() {
    const int selected = selected_row(bom_table);
    if (ListView_GetSelectedCount(bom_table) != 1 ||
        selected < 0 || static_cast<std::size_t>(selected) >= plan.items.size()) {
        return;
    }
    const auto& row = plan.items[selected].row;
    const auto text = L"名称  " + wide(row.name) + L"\n分类  " + wide(row.category) +
                      L"\n立创元件名  " + wide(row.lcsc_part_name) +
                      L"\n规格值  " + wide(row.value) + L"\n封装  " + wide(row.footprint) +
                      L"\n供应商料号  " + wide(row.supplier_part) +
                      L"\n制造商  " + wide(row.manufacturer) +
                      L"\n制造商料号  " + wide(row.manufacturer_part) +
                      L"\n单板数量  " + std::to_wstring(row.quantity) +
                      L"\n公差  " + wide(row.tolerance) +
                      L"\n额定功率  " + wide(row.power_watts) +
                      L"\n额定电压  " + wide(row.voltage_rated);
    show_text(window, style, L"BOM 明细详情", text);
}

//调用库存模块计算预览，完整显示每个目标的缺口
void stock_window::preview_bom() {
    invalidate_preview();
    if (plan.items.empty()) {
        return;
    }
    if (plan.is_outbound) {
        if (!parse_number(field_text(boards), 1, plan.board_count)) {
            SetWindowTextW(board_error, L"请输入正整数板数");
            SetFocus(boards);
            return;
        }
        SetWindowTextW(board_error, L"");
    }
    const auto pending = std::find_if(plan.items.begin(), plan.items.end(), unresolved);
    if (pending != plan.items.end()) {
        const auto index = static_cast<int>(pending - plan.items.begin());
        refresh_bom(index);
        show_feedback(L"第 " + std::to_wstring(index + 1) + L" 行尚未处理，请先选择匹配方式", true);
        SetFocus(match);
        return;
    }
    previews = plan.is_outbound ? model - plan : model + plan;
    if (previews.empty()) {
        SetWindowTextW(preview_caption, L"库存预览  ·  没有待执行项");
        show_feedback(L"所有 BOM 明细均已跳过");
        return;
    }
    int shortages = 0;
    for (const auto& item : previews) {
        const auto* target = model.find_part(item.item.target_id);
        const bool missing = item.shortage_quantity > 0;
        shortages += missing ? 1 : 0;
        preview_display.push_back({{target ? wide(target->part_id) : L"新建",
                                    wide(target ? target->name : item.item.row.name),
                                    std::to_wstring(item.before_quantity), std::to_wstring(item.quantity),
                                    std::to_wstring(item.after_quantity), std::to_wstring(item.shortage_quantity),
                                    missing ? L"缺料" : L"可执行"}, missing ? danger : accent});
    }
    preview_valid = true;
    shortage = shortages > 0;
    auto caption = L"库存预览  ·  " + amount_summary(previews);
    if (shortage) {
        caption += L"  ·  " + std::to_wstring(shortages) + L" 项缺料";
    }
    SetWindowTextW(preview_caption, caption.c_str());
    set_rows(preview_table, preview_display);
    refresh_bom_actions();
    if (shortage) {
        show_feedback(L"存在缺料，请调整板数或明细匹配后重新预览", true);
    } else {
        show_feedback(L"预览就绪");
    }
}

//经用户确认后一次性提交计划
void stock_window::execute_bom() {
    if (!preview_valid || shortage || previews.empty()) {
        return;
    }
    const auto direction = plan.is_outbound ? L"批量出库" : L"批量入库";
    auto summary = std::wstring(direction) + L"  " + amount_summary(previews);
    if (plan.is_outbound) {
        summary += L"\n装配 " + std::to_wstring(plan.board_count) + L" 块板";
    }
    const auto skipped = std::count_if(plan.items.begin(), plan.items.end(),
                                       [](const stock_plan_item& item) { return item.skip; });
    if (skipped > 0) {
        summary += L"\n跳过 " + std::to_wstring(skipped) + L" 行";
    }
    if (ask(window, L"确认 BOM 操作", summary, {L"确认执行", L"返回预览"}) != 0) {
        return;
    }
    const auto result = L"已完成" + summary.substr(0, summary.find(L'\n'));
    model.confirm_stock_plan(plan);
    clear_bom();
    changed();
    show_feedback(result);
}

//丢弃界面草稿和预览
void stock_window::clear_bom() {
    bom_rows.clear();
    plan = stock_plan{};
    bom_path.clear();
    SetWindowTextW(file_path, L"");
    SetWindowTextW(board_error, L"");
    invalidate_preview();
    refresh_bom();
}

} //namespace stock_gui
//----------ai_end----------
