//----------ai_begin----------
//AI 实现原生控件样式、Unicode 文件选择和字段校验表单
#include "gui/gui_support_ai.h"

#include <commdlg.h>
#include <algorithm>
#include <charconv>
#include <cwchar>
#include <stdexcept>
#include <utility>

namespace stock_gui {

//将 UTF-8 文本转换为界面上的宽字符文本
std::wstring wide(std::string_view value) {
    if (value.empty()) {
        return {};
    }
    int size = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (size == 0) {
        return L"无法显示此文本";
    }
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), size);
    return result;
}

//将宽字符转换为库存模块所需的 UTF-8
std::string utf8(std::wstring_view value) {
    if (value.empty()) {
        return {};
    }
    int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                   static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size == 0) {
        throw std::invalid_argument("Invalid Unicode text");
    }
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
                        result.data(), size, nullptr, nullptr);
    return result;
}

//去除查询条件和数字输入的首尾空白
std::wstring trimmed(std::wstring_view value) {
    constexpr std::wstring_view spaces = L" \r\n\t\v\f　";
    auto first = value.find_first_not_of(spaces);
    if (first == std::wstring_view::npos) {
        return {};
    }
    return std::wstring(value.substr(first, value.find_last_not_of(spaces) - first + 1));
}

//读取控件中完整的文本
std::wstring field_text(HWND control) {
    std::wstring result(GetWindowTextLengthW(control) + 1, L'\0');
    result.resize(GetWindowTextW(control, result.data(), static_cast<int>(result.size())));
    return result;
}

//使多行内容可以在表格的一行内浏览
std::wstring one_line(std::wstring_view value) {
    std::wstring result(value);
    for (auto& character : result) {
        if (character == L'\n' || character == L'\r' || character == L'\t') {
            character = L' ';
        }
    }
    return result;
}

//完整解析库存数量或装配板数并拒绝溢出
bool parse_number(std::wstring_view text, int minimum, int& result) {
    const auto value = utf8(trimmed(text));
    if (value.empty()) {
        return false;
    }
    const auto* first = value.data() + (value.front() == '+' ? 1 : 0);
    const auto* last = value.data() + value.size();
    if (first == last || (value.front() == '+' && *first == '-')) {
        return false;
    }
    const auto parsed = std::from_chars(first, last, result);
    return parsed.ec == std::errc{} && parsed.ptr == last && result >= minimum;
}

//按系统 DPI 创建字体和共用画刷
ui_style::ui_style() {
    HDC screen = GetDC(nullptr);
    dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) {
        ReleaseDC(nullptr, screen);
    }
    const auto make_font = [this](int size, int weight) {
        return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    };
    font = make_font(14, FW_NORMAL);
    heading = make_font(27, FW_SEMIBOLD);
    strong = make_font(14, FW_SEMIBOLD);
    canvas_brush = CreateSolidBrush(canvas);
    sidebar_brush = CreateSolidBrush(sidebar);
    paper_brush = CreateSolidBrush(paper);
}

//释放界面使用的 GDI 资源
ui_style::~ui_style() {
    DeleteObject(font);
    DeleteObject(heading);
    DeleteObject(strong);
    DeleteObject(canvas_brush);
    DeleteObject(sidebar_brush);
    DeleteObject(paper_brush);
}

//将布局尺寸转换为系统像素
int ui_style::px(int value) const {
    return MulDiv(value, dpi, 96);
}

//创建并统一设置控件字体
HWND ui_style::control(HWND parent, const wchar_t* type, const wchar_t* text,
                       DWORD styles, int id, DWORD ex_style) const {
    HWND child = CreateWindowExW(ex_style, type, text, WS_CHILD | styles, 0, 0, 0, 0, parent,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                  GetModuleHandleW(nullptr), nullptr);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    return child;
}

//在当前缩放下布置一个控件
void ui_style::place(HWND control, int x, int y, int width, int height) const {
    MoveWindow(control, px(x), px(y), px(std::max(0, width)), px(std::max(0, height)), TRUE);
}

//绘制可聚焦的圆角按钮
void ui_style::draw_button(const DRAWITEMSTRUCT& item, bool primary, bool active) const {
    const bool enabled = !(item.itemState & ODS_DISABLED);
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const auto bounds = item.rcItem;
    const COLORREF base = active || (enabled && pressed) ? accent_light : paper;
    const COLORREF fill = !enabled ? canvas : (primary && !pressed ? accent : base);
    const COLORREF foreground = !enabled ? RGB(105, 122, 118) : (fill == accent ? paper : ink);
    const auto pen = CreatePen(PS_SOLID, 1, enabled && primary ? fill : outline);
    const auto brush = CreateSolidBrush(fill);
    const auto old_pen = SelectObject(item.hDC, pen);
    const auto old_brush = SelectObject(item.hDC, brush);
    RoundRect(item.hDC, bounds.left, bounds.top, bounds.right, bounds.bottom, px(9), px(9));
    SelectObject(item.hDC, old_brush);
    SelectObject(item.hDC, old_pen);
    DeleteObject(brush);
    DeleteObject(pen);
    auto text = field_text(item.hwndItem);
    RECT text_rect = bounds;
    const auto old_font = SelectObject(item.hDC, strong);
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, foreground);
    DrawTextW(item.hDC, text.c_str(), -1, &text_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (item.itemState & ODS_FOCUS) {
        InflateRect(&text_rect, -px(4), -px(4));
        DrawFocusRect(item.hDC, &text_rect);
    }
    SelectObject(item.hDC, old_font);
}

//绘制纯色区域
void ui_style::background(HDC dc, RECT rect, COLORREF color) const {
    const auto brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

//创建带原生滚动条和整行选择的表格
HWND create_table(HWND parent, const ui_style& style, int id, bool single_selection) {
    const HWND table = style.control(parent, WC_LISTVIEWW, L"",
                                     WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS |
                                         (single_selection ? LVS_SINGLESEL : 0), id,
                                     WS_EX_CLIENTEDGE);
    ListView_SetExtendedListViewStyle(table, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);
    ListView_SetBkColor(table, paper);
    ListView_SetTextBkColor(table, paper);
    ListView_SetTextColor(table, ink);
    return table;
}

//建立列表的列标题和数值对齐方式
void set_columns(HWND table, const std::vector<table_column>& columns) {
    SendMessageW(table, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(table);
    for (int remaining = Header_GetItemCount(ListView_GetHeader(table)); remaining > 0; --remaining) {
        ListView_DeleteColumn(table, remaining - 1);
    }
    for (std::size_t index = 0; index < columns.size(); ++index) {
        const auto& source = columns[index];
        LVCOLUMNW column{};
        column.mask = LVCF_TEXT | LVCF_FMT | LVCF_WIDTH;
        column.pszText = const_cast<wchar_t*>(source.label);
        column.fmt = source.numeric ? LVCFMT_RIGHT : LVCFMT_LEFT;
        column.cx = source.width;
        ListView_InsertColumn(table, static_cast<int>(index), &column);
    }
    SendMessageW(table, WM_SETREDRAW, TRUE, 0);
}

//列宽不足时保留横向滚动，窗口放大时扩展文字列
void resize_columns(HWND table, const ui_style& style,
                    const std::vector<table_column>& columns) {
    if (columns.empty()) {
        return;
    }
    RECT rect{};
    GetClientRect(table, &rect);
    int required = 0, stretch = 0;
    for (const auto& column : columns) {
        required += style.px(column.width);
        stretch += column.stretch ? 1 : 0;
    }
    const int extra = stretch == 0 ? 0 : std::max(0L, rect.right - required - style.px(2)) / stretch;
    for (std::size_t index = 0; index < columns.size(); ++index) {
        const auto& column = columns[index];
        ListView_SetColumnWidth(table, static_cast<int>(index), style.px(column.width) +
                                (column.stretch ? extra : 0));
    }
}

//重绘可见行并在刷新后恢复选中项
void set_rows(HWND table, const std::vector<table_row>& rows, int selected) {
    SendMessageW(table, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(table);
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const auto& line = rows[index].cells;
        LVITEMW item{};
        auto name = one_line(line.front());
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(index);
        item.pszText = name.data();
        const int inserted = ListView_InsertItem(table, &item);
        for (std::size_t col = 1; inserted >= 0 && col < line.size(); ++col) {
            auto text = one_line(line[col]);
            ListView_SetItemText(table, inserted, static_cast<int>(col), text.data());
        }
    }
    if (selected >= 0 && static_cast<std::size_t>(selected) < rows.size()) {
        ListView_SetItemState(table, selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(table, selected, FALSE);
    }
    SendMessageW(table, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(table, nullptr, TRUE);
}

//返回选中行，没有选中时返回负数
int selected_row(HWND table) {
    return ListView_GetNextItem(table, -1, LVNI_SELECTED);
}

//为表格状态列着色并在悬停时提供完整行内容
LRESULT table_notification(const NMHDR& notice, const std::vector<table_row>& rows,
                           const std::vector<table_column>& columns, int status_column) {
    if (notice.code == NM_CUSTOMDRAW) {
        auto& drawing = *reinterpret_cast<NMLVCUSTOMDRAW*>(const_cast<NMHDR*>(&notice));
        const auto index = drawing.nmcd.dwItemSpec;
        switch (drawing.nmcd.dwDrawStage) {
        case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
        case CDDS_ITEMPREPAINT: return CDRF_NOTIFYSUBITEMDRAW;
        case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
            if (index < rows.size() && !(ListView_GetItemState(notice.hwndFrom, static_cast<int>(index),
                                                             LVIS_SELECTED) & LVIS_SELECTED)) {
                drawing.clrTextBk = index % 2 == 0 ? paper : RGB(246, 249, 247);
                drawing.clrText = drawing.iSubItem == status_column ? rows[index].color : ink;
            }
            return CDRF_NEWFONT;
        }
    } else if (notice.code == LVN_GETINFOTIPW) {
        auto& tip = *reinterpret_cast<NMLVGETINFOTIPW*>(const_cast<NMHDR*>(&notice));
        if (tip.iItem >= 0 && static_cast<std::size_t>(tip.iItem) < rows.size() && tip.cchTextMax > 0) {
            std::wstring content;
            const auto& cells = rows[tip.iItem].cells;
            for (std::size_t col = 0; col < cells.size() && col < columns.size(); ++col) {
                if (!cells[col].empty()) {
                    if (!content.empty()) {
                        content += L"\r\n";
                    }
                    content += std::wstring(columns[col].label) + L"  " + cells[col];
                }
            }
            const auto used = std::min(content.size(), static_cast<std::size_t>(tip.cchTextMax - 1));
            std::wmemcpy(tip.pszText, content.data(), used);
            tip.pszText[used] = L'\0';
        }
    }
    return CDRF_DODEFAULT;
}

namespace {

struct dialog_state {
    const ui_style& style;
    const std::wstring& description;
    const std::vector<form_field>& fields;
    form_values& values;
    const form_validator& validate;
    const form_changed& on_change;
    bool two_columns = false;
    bool text_only = false;
    bool initialized = false;
    bool accepted = false;
    std::vector<HWND> labels;
    std::vector<HWND> inputs;
    HWND error = nullptr;
};

//把控件输入交给校验函数，将错误显示在对应字段旁
void accept_form(HWND window, dialog_state& state) {
    try {
        form_values values;
        for (std::size_t index = 0; index < state.inputs.size(); ++index) {
            auto input = state.inputs[index];
            if (state.fields[index].choices.empty()) {
                values.push_back(field_text(input));
            } else {
                values.push_back(std::to_wstring(SendMessageW(input, CB_GETCURSEL, 0, 0)));
            }
        }
        const auto problem = state.validate ? state.validate(values) : form_error{};
        if (!problem.text.empty()) {
            if (problem.field >= 0 && static_cast<std::size_t>(problem.field) < state.inputs.size()) {
                const auto label = state.labels[problem.field];
                RECT position{};
                GetWindowRect(label, &position);
                POINT point{position.left, position.top};
                ScreenToClient(window, &point);
                const int offset = state.style.px(130);
                MoveWindow(state.error, point.x + offset, point.y, state.style.px(195), state.style.px(22), TRUE);
                SetFocus(state.inputs[problem.field]);
            } else {
                state.style.place(state.error, 22, 8, 390, 22);
            }
            SetWindowTextW(state.error, problem.text.c_str());
            ShowWindow(state.error, SW_SHOW);
            return;
        }
        state.values = std::move(values);
        state.accepted = true;
        DestroyWindow(window);
    } catch (const std::exception& error) {
        MessageBoxW(window, wide(error.what()).c_str(), L"无法读取输入", MB_ICONERROR);
    }
}

//创建文本详情或单列和双列表单
void create_dialog(HWND window, dialog_state& state) {
    const auto& style = state.style;
    const int width = state.text_only ? 640 : (state.two_columns ? 728 : 444);
    if (state.text_only) {
        const auto text = style.control(window, L"EDIT", state.description.c_str(),
                                        WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE |
                                        ES_AUTOVSCROLL | ES_READONLY, 0, WS_EX_CLIENTEDGE);
        style.place(text, 20, 18, width - 40, 388);
    } else {
        HWND hint = style.control(window, L"STATIC", state.description.c_str(), WS_VISIBLE);
        style.place(hint, 22, 14, width - 44, 43);
        const int column_width = state.two_columns ? 336 : 400;
        for (std::size_t index = 0; index < state.fields.size(); ++index) {
            const auto& field = state.fields[index];
            const auto line = static_cast<int>(index);
            const int x = 22 + (state.two_columns ? line % 2 * (column_width + 12) : 0);
            const int y = 60 + (state.two_columns ? line / 2 : line) * 58;
            const auto label = style.control(window, L"STATIC", field.label.c_str(), WS_VISIBLE);
            state.labels.push_back(label);
            style.place(label, x, y, column_width, 20);
            const bool combo = !field.choices.empty();
            const auto input = style.control(window, combo ? L"COMBOBOX" : L"EDIT",
                                              combo ? L"" : field.value.c_str(),
                                              WS_VISIBLE | WS_TABSTOP | (combo ? CBS_DROPDOWNLIST | WS_VSCROLL
                                                                             : ES_AUTOHSCROLL),
                                              200 + line, combo ? 0 : WS_EX_CLIENTEDGE);
            if (combo) {
                for (const auto& item : field.choices) {
                    SendMessageW(input, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
                }
                int selection = 0;
                if (!parse_number(field.value, 0, selection)) {
                    selection = 0;
                }
                SendMessageW(input, CB_SETCURSEL, selection, 0);
            }
            state.inputs.push_back(input);
            style.place(input, x, y + 22, column_width, combo ? 222 : 28);
        }
        state.error = style.control(window, L"STATIC", L"", 0, 910);
    }
    RECT bounds{};
    GetClientRect(window, &bounds);
    const int height = MulDiv(bounds.bottom, 96, style.px(96));
    const auto ok = style.control(window, L"BUTTON", state.text_only ? L"关闭" : L"确定",
                                  WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, IDOK);
    style.place(ok, width - 110, height - 48, 90, 32);
    if (!state.text_only) {
        const auto cancel = style.control(window, L"BUTTON", L"取消", WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, IDCANCEL);
        style.place(cancel, width - 206, height - 48, 86, 32);
    }
    state.initialized = true;
    if (state.on_change) {
        state.on_change(window, state.labels, state.inputs);
    }
    SetFocus(state.inputs.empty() ? ok : state.inputs.front());
}

//处理表单消息和键盘确认
LRESULT CALLBACK dialog_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* state = reinterpret_cast<dialog_state*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<dialog_state*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) {
        return DefWindowProcW(window, message, wparam, lparam);
    }
    switch (message) {
    case WM_CREATE:
        create_dialog(window, *state);
        return 0;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDOK) {
            accept_form(window, *state);
        } else if (LOWORD(wparam) == IDCANCEL) {
            DestroyWindow(window);
        } else if (state->initialized && (HIWORD(wparam) == EN_CHANGE || HIWORD(wparam) == CBN_SELCHANGE)) {
            ShowWindow(state->error, SW_HIDE);
            if (state->on_change) {
                state->on_change(window, state->labels, state->inputs);
            }
        }
        return 0;
    case WM_DRAWITEM:
        state->style.draw_button(*reinterpret_cast<const DRAWITEMSTRUCT*>(lparam), wparam == IDOK);
        return TRUE;
    case WM_CTLCOLORSTATIC: {
        const HDC dc = reinterpret_cast<HDC>(wparam);
        SetTextColor(dc, reinterpret_cast<HWND>(lparam) == state->error ? danger : ink);
        SetBkColor(dc, canvas);
        return reinterpret_cast<LRESULT>(state->style.canvas_brush);
    }
    case DM_GETDEFID:
        return MAKELONG(IDOK, DC_HASDEFID);
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

//在主窗口内居中打开模态窗口并继续处理重绘
void modal(HWND owner, const wchar_t* title, dialog_state& state) {
    const auto instance = GetModuleHandleW(nullptr);
    constexpr auto class_name = L"stock_manager_form_ai";
    WNDCLASSW definition{};
    definition.hInstance = instance;
    definition.lpfnWndProc = dialog_proc;
    definition.lpszClassName = class_name;
    definition.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    definition.hbrBackground = state.style.canvas_brush;
    RegisterClassW(&definition);
    const int rows = static_cast<int>(state.two_columns ? (state.fields.size() + 1) / 2
                                                       : state.fields.size());
    const int width = state.text_only ? 640 : (state.two_columns ? 728 : 444);
    const int height = state.text_only ? 462 : 117 + rows * 58;
    RECT area{0, 0, state.style.px(width), state.style.px(height)};
    constexpr DWORD flags = WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_CLIPCHILDREN;
    constexpr DWORD extended = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
    AdjustWindowRectEx(&area, flags, FALSE, extended);
    const int outer_w = area.right - area.left;
    const int outer_h = area.bottom - area.top;
    RECT anchor{};
    GetWindowRect(owner, &anchor);
    MONITORINFO monitor{sizeof(MONITORINFO), {}, {}, 0};
    if (!GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor)) {
        monitor.rcWork = anchor;
    }
    const auto& work = monitor.rcWork;
    const int x = std::max(work.left, std::min((anchor.left + anchor.right - outer_w) / 2,
                                               work.right - outer_w));
    const int y = std::max(work.top, std::min((anchor.top + anchor.bottom - outer_h) / 2,
                                              work.bottom - outer_h));
    EnableWindow(owner, FALSE);
    const HWND window = CreateWindowExW(extended, class_name, title, flags, x, y, outer_w, outer_h,
                                        owner, nullptr, instance, &state);
    if (window) {
        ShowWindow(window, SW_SHOW);
        MSG message{};
        while (IsWindow(window)) {
            const int result = GetMessageW(&message, nullptr, 0, 0);
            if (result <= 0) {
                DestroyWindow(window);
                if (result == 0) {
                    PostQuitMessage(static_cast<int>(message.wParam));
                }
                break;
            }
            if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE) {
                DestroyWindow(window);
            } else if (message.message == WM_KEYDOWN && message.wParam == VK_RETURN) {
                wchar_t name[32]{};
                GetClassNameW(GetFocus(), name, 32);
                if (std::wcscmp(name, L"Edit") == 0 && !state.text_only) {
                    SendMessageW(window, WM_COMMAND, IDOK, 0);
                } else if (!IsDialogMessageW(window, &message)) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            } else if (!IsDialogMessageW(window, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
    }
    EnableWindow(owner, TRUE);
    SetActiveWindow(owner);
    if (!window) {
        throw std::runtime_error("Cannot open the input dialog");
    }
}

} //namespace

//打开可编辑表单，并在用户确认时返回输入
bool edit_form(HWND owner, const ui_style& style, const wchar_t* title,
               const std::wstring& description, const std::vector<form_field>& fields,
               form_values& values, const form_validator& validate, bool two_columns,
               const form_changed& on_change) {
    dialog_state state{style, description, fields, values, validate, on_change,
                       two_columns, false, false, false, {}, {}, nullptr};
    modal(owner, title, state);
    return state.accepted;
}

//打开支持滚动和复制的详情窗口
void show_text(HWND owner, const ui_style& style, const wchar_t* title, const std::wstring& text) {
    std::wstring lines;
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == L'\n' && (index == 0 || text[index - 1] != L'\r')) {
            lines += L'\r';
        }
        lines += text[index];
    }
    const std::vector<form_field> fields;
    form_values unused;
    const form_validator validate;
    const form_changed changed;
    dialog_state state{style, lines, fields, unused, validate, changed, false, true,
                       false, false, {}, {}, nullptr};
    modal(owner, title, state);
}

//显示使用明确操作名称的确认框
int ask(HWND owner, const wchar_t* title, const std::wstring& message,
        const std::vector<std::wstring>& buttons, bool error) {
    std::vector<TASKDIALOG_BUTTON> choices;
    for (std::size_t index = 0; index < buttons.size(); ++index) {
        choices.push_back({1000 + static_cast<int>(index), buttons[index].c_str()});
    }
    TASKDIALOGCONFIG config{};
    config.cbSize = sizeof(config);
    config.hwndParent = owner;
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    config.pszWindowTitle = L"元器件库管理系统";
    config.pszMainIcon = error ? TD_ERROR_ICON : nullptr;
    config.pszMainInstruction = title;
    config.pszContent = message.c_str();
    config.cButtons = static_cast<UINT>(choices.size());
    config.pButtons = choices.data();
    config.nDefaultButton = choices.back().nButtonID;
    int chosen = IDCANCEL;
    if (FAILED(TaskDialogIndirect(&config, &chosen, nullptr, nullptr))) {
        const DWORD flags = buttons.size() == 1 ? MB_OK : (buttons.size() == 2 ? MB_YESNO : MB_YESNOCANCEL);
        const int result = MessageBoxW(owner, message.c_str(), title, flags | (error ? MB_ICONERROR : MB_ICONINFORMATION));
        return result == IDYES || result == IDOK ? 0 : (result == IDNO && buttons.size() == 3 ? 1 : -1);
    }
    return chosen >= 1000 ? chosen - 1000 : -1;
}

//从文件选择框获取 Unicode 文件路径
std::wstring choose_bom_file(HWND owner) {
    std::wstring selection(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"BOM 文件 (*.csv;*.tsv;*.txt)\0*.csv;*.tsv;*.txt\0所有文件 (*.*)\0*.*\0";
    dialog.lpstrFile = selection.data();
    dialog.nMaxFile = static_cast<DWORD>(selection.size());
    dialog.lpstrTitle = L"选择嘉立创 BOM";
    dialog.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&dialog)) {
        selection.resize(std::wcslen(selection.c_str()));
        return selection;
    }
    if (CommDlgExtendedError()) {
        throw std::runtime_error("Cannot open the BOM file picker");
    }
    return {};
}

} //namespace stock_gui
//----------ai_end----------
