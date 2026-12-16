//----------ai_begin----------
//AI 定义 Windows 界面的控件、窗口和表单辅助接口
#ifndef GUI_SUPPORT_AI_H
#define GUI_SUPPORT_AI_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <commctrl.h>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace stock_gui {

inline constexpr COLORREF canvas = RGB(246, 248, 247);
inline constexpr COLORREF paper = RGB(255, 255, 255);
inline constexpr COLORREF sidebar = RGB(236, 241, 239);
inline constexpr COLORREF ink = RGB(28, 43, 41);
inline constexpr COLORREF muted = RGB(73, 94, 90);
inline constexpr COLORREF accent = RGB(40, 99, 90);
inline constexpr COLORREF accent_light = RGB(216, 235, 229);
inline constexpr COLORREF outline = RGB(198, 211, 207);
inline constexpr COLORREF warning = RGB(128, 77, 27);
inline constexpr COLORREF danger = RGB(154, 53, 53);

//转换库存模块使用的 UTF-8 与 Windows 使用的 UTF-16
std::wstring wide(std::string_view value);
std::string utf8(std::wstring_view value);
std::wstring trimmed(std::wstring_view value);
std::wstring field_text(HWND control);
std::wstring one_line(std::wstring_view value);
bool parse_number(std::wstring_view text, int minimum, int& result);

//集中管理界面的字号、颜色与缩放
class ui_style {
public:
    ui_style();
    ~ui_style();
    ui_style(const ui_style&) = delete;
    ui_style& operator=(const ui_style&) = delete;
    int px(int value) const;
    HWND control(HWND parent, const wchar_t* type, const wchar_t* text,
                 DWORD style, int id = 0, DWORD ex_style = 0) const;
    void place(HWND control, int x, int y, int w, int h) const;
    void draw_button(const DRAWITEMSTRUCT& item, bool primary, bool active = false) const;
    void background(HDC dc, RECT rect, COLORREF color) const;
    HFONT font = nullptr;  //正文和输入框字号
    HFONT heading = nullptr;  //页面标题字号
    HFONT strong = nullptr;  //按钮和小标题字号
    HBRUSH canvas_brush = nullptr;  //窗口底色
    HBRUSH sidebar_brush = nullptr;  //导航底色
    HBRUSH paper_brush = nullptr;  //文本输入底色

private:
    int dpi = 96;  //系统缩放基准
};

struct table_column {
    const wchar_t* label;  //列名
    int width;  //列的基础宽度或扩展权重
    bool stretch = false;  //是否接收额外空间
    bool numeric = false;  //是否右对齐
};

struct table_row {
    std::vector<std::wstring> cells;  //显示内容
    COLORREF color = ink;  //状态列颜色
};

//设置列表布局、长文本提示和状态颜色
HWND create_table(HWND parent, const ui_style& style, int id, bool single_selection = true);
void set_columns(HWND table, const std::vector<table_column>& columns);
void resize_columns(HWND table, const ui_style& style,
                    const std::vector<table_column>& columns);
void set_rows(HWND table, const std::vector<table_row>& rows, int selected = -1);
int selected_row(HWND table);
LRESULT table_notification(const NMHDR& notice, const std::vector<table_row>& rows,
                           const std::vector<table_column>& columns, int status_column);

struct form_field {
    std::wstring label;  //表单字段名
    std::wstring value;  //初始文本或默认选项下标
    std::vector<std::wstring> choices;  //下拉框选项
};

struct form_error {
    int field = -1;  //需要提示的字段下标
    std::wstring text;  //字段错误说明
};

using form_values = std::vector<std::wstring>;
using form_validator = std::function<form_error(const form_values&)>;
using form_changed = std::function<void(HWND, const std::vector<HWND>&,
                                        const std::vector<HWND>&)>;

//显示带字段校验的输入窗口
bool edit_form(HWND owner, const ui_style& style, const wchar_t* title,
               const std::wstring& description, const std::vector<form_field>& fields,
               form_values& values, const form_validator& validate, bool two_columns = false,
               const form_changed& on_change = {});
void show_text(HWND owner, const ui_style& style, const wchar_t* title, const std::wstring& text);
int ask(HWND owner, const wchar_t* title, const std::wstring& message,
        const std::vector<std::wstring>& buttons, bool error = false);
std::wstring choose_bom_file(HWND owner);

} //namespace stock_gui
#endif
//----------ai_end----------
