//----------ai_begin----------
//AI 实现图形程序入口、页面布局与存档生命周期
#include "gui/stock_window_ai.h"

#include <algorithm>
#include <exception>

namespace stock_gui {

//创建顶层窗口并运行原生消息循环
int stock_window::run(HINSTANCE instance, int show) {
    WNDCLASSEXW definition{};
    definition.cbSize = sizeof(definition);
    definition.hInstance = instance;
    definition.lpfnWndProc = window_proc;
    definition.lpszClassName = L"part_stock_manager_gui_ai";
    definition.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    definition.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    definition.hbrBackground = style.canvas_brush;
    if (!RegisterClassExW(&definition)) {
        return 1;
    }
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int width = std::min(style.px(1210), static_cast<int>(work.right - work.left));
    const int height = std::min(style.px(770), static_cast<int>(work.bottom - work.top));
    const HWND root = CreateWindowExW(WS_EX_CONTROLPARENT, definition.lpszClassName,
                                     L"元器件库管理系统", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                     work.left + (work.right - work.left - width) / 2,
                                     work.top + (work.bottom - work.top - height) / 2, width, height,
                                     nullptr, nullptr, instance, this);
    if (!root) {
        return 1;
    }
    ShowWindow(root, show);
    UpdateWindow(root);
    MSG message{};
    int result = 0;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        if (message.message == WM_KEYDOWN && message.wParam == 'S' && GetKeyState(VK_CONTROL) < 0) {
            SendMessageW(root, WM_COMMAND, save_button, 0);
        } else if (!IsDialogMessageW(root, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return result < 0 ? 1 : static_cast<int>(message.wParam);
}

//把窗口消息交给对应的图形窗口对象
LRESULT CALLBACK stock_window::window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<stock_window*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
        self->window = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<stock_window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) {
        return DefWindowProcW(hwnd, message, wparam, lparam);
    }
    try {
        return self->dispatch(message, wparam, lparam);
    } catch (const std::exception& error) {
        if (message == WM_CREATE) {
            MessageBoxW(hwnd, wide(error.what()).c_str(), L"无法启动图形界面", MB_ICONERROR);
            return -1;
        }
        self->show_feedback(L"操作失败：" + wide(error.what()), true);
        return 0;
    }
}

//处理窗口、控件和表格通知
LRESULT stock_window::dispatch(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CREATE:
        create_controls();
        load_archive();
        return 0;
    case WM_SIZE:
        if (wparam != SIZE_MINIMIZED && title) {
            layout();
        }
        return 0;
    case WM_GETMINMAXINFO: {
        auto& bounds = *reinterpret_cast<MINMAXINFO*>(lparam);
        MONITORINFO monitor{sizeof(MONITORINFO), {}, {}, 0};
        if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
            bounds.ptMinTrackSize.x = std::min(static_cast<LONG>(style.px(1000)),
                                              monitor.rcWork.right - monitor.rcWork.left);
            bounds.ptMinTrackSize.y = std::min(static_cast<LONG>(style.px(650)),
                                              monitor.rcWork.bottom - monitor.rcWork.top);
        }
        return 0;
    }
    case WM_ERASEBKGND: {
        RECT bounds{};
        GetClientRect(window, &bounds);
        HDC dc = reinterpret_cast<HDC>(wparam);
        FillRect(dc, &bounds, style.canvas_brush);
        bounds.right = style.px(179);
        FillRect(dc, &bounds, style.sidebar_brush);
        return 1;
    }
    case WM_CTLCOLORSTATIC: {
        const auto label = reinterpret_cast<HWND>(lparam);
        const auto dc = reinterpret_cast<HDC>(wparam);
        const bool problem = (label == status && status_error) ||
                             (label == feedback && feedback_error) || label == board_error;
        SetTextColor(dc, problem ? danger : (label == title ? ink : muted));
        SetBkColor(dc, canvas);
        return reinterpret_cast<LRESULT>(style.canvas_brush);
    }
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(lparam);
        const bool nav = wparam >= nav_inventory && wparam <= nav_records;
        if (nav) {
            FillRect(item.hDC, &item.rcItem, style.sidebar_brush);
        } else {
            FillRect(item.hDC, &item.rcItem, style.canvas_brush);
        }
        style.draw_button(item, wparam == save_button || wparam == add_button || wparam == bom_apply,
                          nav && wparam == static_cast<unsigned>(nav_inventory + current));
        return TRUE;
    }
    case WM_COMMAND:
        if (!changing) {
            command(LOWORD(wparam), HIWORD(wparam));
        }
        return 0;
    case WM_NOTIFY:
        return changing ? 0 : notify(*reinterpret_cast<const NMHDR*>(lparam));
    case WM_CLOSE:
        close_window();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

//创建导航、两个 BOM 表格以及共用标准列表
void stock_window::create_controls() {
    const auto button = [&](const wchar_t* label, int id) {
        return style.control(window, L"BUTTON", label, WS_TABSTOP | BS_OWNERDRAW, id);
    };
    const auto label = [&](const wchar_t* text, bool ellipsis = false) {
        return style.control(window, L"STATIC", text, ellipsis ? SS_ENDELLIPSIS : 0);
    };
    const auto combo = [&](int id, const std::vector<const wchar_t*>& choices) {
        const auto result = style.control(window, L"COMBOBOX", L"",
                                          WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, id);
        for (const auto* choice : choices) {
            SendMessageW(result, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice));
        }
        SendMessageW(result, CB_SETCURSEL, 0, 0);
        return result;
    };
    const wchar_t* pages[] = {L"库存", L"BOM 出入库", L"低库存", L"操作记录"};
    for (int index = 0; index < 4; ++index) {
        navigation[index] = button(pages[index], nav_inventory + index);
    }
    title = label(L"库存");
    SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(style.heading), FALSE);
    status = label(L"正在读取存档", true);
    save = button(L"保存", save_button);
    summary = label(L"", true);
    feedback = label(L"", true);
    filter = combo(search_field, {L"供应商料号", L"名称", L"规格值", L"封装", L"立创元件名"});
    query = style.control(window, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, search_query, WS_EX_CLIENTEDGE);
    SendMessageW(query, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"输入关键词"));
    add = button(L"手工建档", add_button);
    stock_in = button(L"入库", in_button);
    stock_out = button(L"出库", out_button);
    minimum = button(L"库存下限", minimum_button);
    detail = button(L"查看详情", detail_button);
    edit = button(L"修改资料", edit_button);
    table = create_table(window, style, list_control);

    mode = combo(bom_mode, {L"批量入库", L"批量出库"});
    file = button(L"选择 BOM…", bom_file);
    file_path = style.control(window, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | ES_READONLY,
                              0, WS_EX_CLIENTEDGE);
    SendMessageW(file_path, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"尚未选择文件"));
    board_label = label(L"装配板数");
    boards = style.control(window, L"EDIT", L"1", WS_TABSTOP | ES_AUTOHSCROLL,
                           bom_boards, WS_EX_CLIENTEDGE);
    board_error = label(L"", true);
    source_caption = label(L"BOM 明细", true);
    bom_table = create_table(window, style, bom_list, false);
    match = button(L"处理选中行", bom_match);
    row_detail = button(L"明细详情", bom_row_detail);
    select_all = button(L"全选", bom_select_all);
    create_selected = button(L"批量新建", bom_create_selected);
    preview = button(L"生成预览", bom_preview);
    preview_caption = label(L"库存预览", true);
    preview_table = create_table(window, style, preview_list);
    apply = button(L"确认执行", bom_apply);
    cancel = button(L"取消整批", bom_cancel);
    set_columns(bom_table, bom_columns);
    set_columns(preview_table, preview_columns);
}

//随窗口缩放调整主体和列表，保留按钮最小空间
void stock_window::layout() {
    RECT bounds{};
    GetClientRect(window, &bounds);
    const int scale = style.px(96);
    const int width = MulDiv(bounds.right, 96, scale);
    const int height = MulDiv(bounds.bottom, 96, scale);
    constexpr int x = 203;
    const int area = width - x - 24;
    const auto put = [this](HWND control, int left, int top, int w, int h, bool visible = true) {
        style.place(control, left, top, w, h);
        ShowWindow(control, visible ? SW_SHOWNA : SW_HIDE);
    };
    for (int index = 0; index < 4; ++index) {
        put(navigation[index], 14, 28 + index * 48, 151, 37);
    }
    put(title, x, 20, area - 260, 40);
    put(status, x + area - 250, 31, 140, 23);
    put(save, x + area - 104, 22, 104, 36);
    put(feedback, x, height - 27, area, 21);
    const bool stock = current == inventory_page;
    const bool low = current == low_page;
    const bool bom = current == bom_page;
    const bool outbound = bom && SendMessageW(mode, CB_GETCURSEL, 0, 0) == 1;
    put(filter, x, 72, 118, 192, stock);
    const int search_width = std::max(110, area - 648);
    put(query, x + 124, 72, search_width, 29, stock);
    put(add, x + area - 505, 69, 91, 34, stock);
    put(stock_in, x + area - (low ? 172 : 406), 69, 66, 34, stock || low);
    put(stock_out, x + area - 334, 69, 66, 34, stock);
    put(minimum, x + area - (low ? 100 : 262), 69, 86, 34, stock || low);
    put(detail, x + area - 170, 69, 82, 34, stock);
    put(edit, x + area - 82, 69, 82, 34, stock);
    put(summary, x, stock || low ? 113 : 75, area, 23, !bom);
    const int table_y = stock || low ? 139 : 101;
    put(table, x, table_y, area, height - table_y - 35, !bom);
    if (!bom) {
        resize_columns(table, style, columns);
    }

    put(mode, x, 72, 116, 150, bom);
    put(file, x + 126, 69, 112, 34, bom);
    put(file_path, x + 249, 72, area - 249 - (outbound ? 166 : 0), 29, bom);
    put(board_label, x + area - 152, 76, 66, 22, outbound);
    put(boards, x + area - 82, 72, 82, 29, outbound);
    put(board_error, x + area - 255, 104, 255, 21, outbound);
    put(source_caption, x, 119, area - (outbound ? 236 : 416), 22, bom);
    put(select_all, x + area - 392, 112, 86, 31, bom && !outbound);
    put(create_selected, x + area - 299, 112, 81, 31, bom && !outbound);
    put(match, x + area - 212, 112, 108, 31, bom);
    put(row_detail, x + area - 96, 112, 96, 31, bom);
    const int list_height = (height - 260) / 2;
    put(bom_table, x, 151, area, list_height, bom);
    const int lower_y = 160 + list_height;
    put(preview_caption, x, lower_y + 6, area - 115, 23, bom);
    put(preview, x + area - 104, lower_y, 104, 31, bom);
    put(preview_table, x, lower_y + 38, area, height - lower_y - 116, bom);
    put(cancel, x + area - 220, height - 71, 104, 34, bom);
    put(apply, x + area - 108, height - 71, 108, 34, bom);
    if (bom) {
        resize_columns(bom_table, style, bom_columns);
        resize_columns(preview_table, style, preview_columns);
    }
    InvalidateRect(window, nullptr, TRUE);
}

//切换导航并刷新当前列表
void stock_window::navigate(page next) {
    current = next;
    const wchar_t* names[] = {L"库存", L"BOM 出入库", L"低库存", L"操作记录"};
    SetWindowTextW(title, names[current]);
    show_feedback(L"");
    if (current == bom_page) {
        refresh_bom(selected_row(bom_table));
    } else {
        refresh_table();
    }
    layout();
    for (auto button : navigation) {
        InvalidateRect(button, nullptr, TRUE);
    }
}

//分发按钮、查询和板数变化
void stock_window::command(int id, int event) {
    if (id >= nav_inventory && id <= nav_records && event == BN_CLICKED) {
        navigate(static_cast<page>(id - nav_inventory));
        return;
    }
    if (id == save_button && event == BN_CLICKED) {
        if (ready) {
            save_archive();
        } else {
            load_archive();
        }
        return;
    }
    if (!ready) {
        return;
    }
    if ((id == search_field && event == CBN_SELCHANGE) || (id == search_query && event == EN_CHANGE)) {
        refresh_table();
    } else if (id == bom_mode && event == CBN_SELCHANGE) {
        change_mode();
    } else if (id == bom_boards && event == EN_CHANGE) {
        invalidate_preview();
        int count = 0;
        const bool valid = parse_number(field_text(boards), 1, count);
        SetWindowTextW(board_error, valid ? L"" : L"请输入正整数板数");
    } else if (event == BN_CLICKED) {
        switch (id) {
        case add_button: create_part(); break;
        case in_button: change_stock(false); break;
        case out_button: change_stock(true); break;
        case minimum_button: change_minimum(); break;
        case detail_button: show_part(); break;
        case edit_button: modify_part(); break;
        case bom_file: import_bom(); break;
        case bom_select_all: toggle_bom_selection(); break;
        case bom_create_selected: create_selected_bom_rows(); break;
        case bom_match: match_bom_row(); break;
        case bom_row_detail: show_bom_row(); break;
        case bom_preview: preview_bom(); break;
        case bom_apply: execute_bom(); break;
        case bom_cancel: clear_bom(); show_feedback(L"已取消整批操作"); break;
        }
    }
}

//处理列表选中、双击、颜色和长文本提示
LRESULT stock_window::notify(const NMHDR& notice) {
    if (notice.hwndFrom == table) {
        if (notice.code == LVN_ITEMCHANGED) {
            refresh_actions();
        } else if (notice.code == NM_DBLCLK) {
            if (current == records_page) {
                const auto selected = selected_row(table);
                if (selected >= 0) {
                    std::wstring content;
                    for (std::size_t col = 0; col < columns.size(); ++col) {
                        content += std::wstring(columns[col].label) + L"  " + view_rows[selected].cells[col] + L"\n";
                    }
                    show_text(window, style, L"操作记录详情", content);
                }
            } else {
                show_part();
            }
        }
        return table_notification(notice, view_rows, columns,
                                  current == inventory_page || current == low_page
                                      ? static_cast<int>(columns.size()) - 1 : -1);
    }
    if (notice.hwndFrom == bom_table) {
        if (notice.code == LVN_ITEMCHANGED) {
            refresh_bom_actions();
        } else if (notice.code == NM_DBLCLK) {
            match_bom_row();
        }
        return table_notification(notice, bom_display, bom_columns, 4);
    }
    if (notice.hwndFrom == preview_table) {
        return table_notification(notice, preview_display, preview_columns, 6);
    }
    return 0;
}

//保持保存状态独立于页面操作反馈
void stock_window::show_feedback(const std::wstring& message, bool error) {
    feedback_error = error;
    SetWindowTextW(feedback, message.c_str());
    InvalidateRect(feedback, nullptr, TRUE);
}

//更新保存入口和顶部数据状态
void stock_window::refresh_status() {
    status_error = !ready || dirty;
    SetWindowTextW(status, !ready ? L"加载失败" : (dirty ? L"有未保存的修改" : L"已保存"));
    SetWindowTextW(save, ready ? L"保存" : L"重试加载");
    InvalidateRect(status, nullptr, TRUE);
    InvalidateRect(save, nullptr, TRUE);
}

//从两份存档一起加载数据
void stock_window::load_archive() {
    std::wstring problem;
    try {
        archive.load_data(model);
        ready = true;
        dirty = false;
    } catch (const std::exception& error) {
        ready = false;
        problem = L"加载存档失败：" + wide(error.what());
    }
    refresh_status();
    navigate(inventory_page);
    for (auto button : navigation) {
        EnableWindow(button, ready);
    }
    if (!ready) {
        show_feedback(problem, true);
        ask(window, L"加载存档失败", problem +
            L"\n请检查启动目录及 data 文件夹中的两份 CSV，再点击“重试加载”。", {L"知道了"}, true);
    }
}

//成功后清除未保存标记，失败时保留内存内容
bool stock_window::save_archive() {
    try {
        archive.save_data(model);
    } catch (const std::exception& error) {
        const auto text = L"保存失败：" + wide(error.what());
        show_feedback(text, true);
        ask(window, L"保存失败", text + L"\n当前内存中的修改仍然存在。", {L"知道了"}, true);
        return false;
    }
    dirty = false;
    refresh_status();
    show_feedback(L"已保存库存和操作记录");
    return true;
}

//退出前处理未保存修改和保存失败后的选择
void stock_window::close_window() {
    if (dirty) {
        int decision = ask(window, L"有未保存的修改", L"退出前是否保存库存和操作记录？",
                           {L"保存并退出", L"放弃修改", L"返回"});
        for (;;) {
            if (decision == 1) {
                break;
            }
            if (decision != 0) {
                return;
            }
            if (save_archive()) {
                break;
            }
            decision = ask(window, L"保存未完成", L"可重试保存、放弃本次修改或返回程序。",
                           {L"重试保存", L"放弃并退出", L"返回程序"}, true);
        }
    }
    DestroyWindow(window);
}

//记录成功的改动并使旧 BOM 预览失效
void stock_window::changed() {
    dirty = true;
    refresh_status();
    invalidate_preview();
    if (current != bom_page) {
        refresh_table();
    }
}

} //namespace stock_gui

//使用 Windows 公共控件启动独立图形程序
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    if (!InitCommonControlsEx(&controls)) {
        return 1;
    }
    stock_gui::stock_window window;
    return window.run(instance, show);
}
//----------ai_end----------
