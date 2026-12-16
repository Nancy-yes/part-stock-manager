//----------ai_begin----------
//AI 定义库存图形窗口以及 BOM 草稿和预览状态
#ifndef STOCK_WINDOW_AI_H
#define STOCK_WINDOW_AI_H

#include "gui/gui_support_ai.h"
#include "data_file.h"
#include "stock_manage.h"

namespace stock_gui {

//管理窗口和页面状态，库存变更交由现有业务接口处理
class stock_window {
public:
    int run(HINSTANCE instance, int show);

private:
    enum page { inventory_page, bom_page, low_page, records_page };
    enum control_id {
        nav_inventory = 100, nav_bom, nav_low, nav_records,
        save_button, search_field, search_query, add_button, in_button, out_button,
        minimum_button, detail_button, edit_button, list_control,
        bom_mode, bom_file, bom_boards, bom_list, bom_match, bom_row_detail,
        bom_preview, bom_apply, bom_cancel, preview_list, bom_select_all, bom_create_selected
    };

    ui_style style;  //界面样式与缩放
    HWND window = nullptr;  //主窗口句柄
    HWND navigation[4]{};  //左侧菜单
    HWND title = nullptr, status = nullptr, save = nullptr;  //顶部标题和存档状态
    HWND summary = nullptr, feedback = nullptr;  //列表反馈和操作反馈
    HWND filter = nullptr, query = nullptr;  //查询条件
    HWND add = nullptr, stock_in = nullptr, stock_out = nullptr;  //库存操作按钮
    HWND minimum = nullptr, detail = nullptr, edit = nullptr;  //物料资料操作按钮
    HWND table = nullptr;  //库存和流水共用的列表
    HWND mode = nullptr, file = nullptr, file_path = nullptr;  //BOM 导入控件
    HWND board_label = nullptr, boards = nullptr, board_error = nullptr;  //板数输入及错误
    HWND source_caption = nullptr, bom_table = nullptr;  //BOM 明细列表
    HWND match = nullptr, row_detail = nullptr, preview = nullptr;  //草稿操作
    HWND select_all = nullptr, create_selected = nullptr;  //批量入库操作
    HWND preview_caption = nullptr, preview_table = nullptr;  //预览结果列表
    HWND apply = nullptr, cancel = nullptr;  //执行和取消
    page current = inventory_page;  //当前导航页
    page rendered = bom_page;  //共用列表当前使用的页面列
    bool ready = false, dirty = false;  //加载和保存状态
    bool changing = false;  //批量更新控件时忽略联动消息
    bool status_error = false, feedback_error = false;  //提示颜色状态
    stock_manage model;  //库存和流水
    const data_file archive{"data/parts.csv", "data/records.csv"};  //与控制台共用的存档格式
    std::vector<table_column> columns;  //当前列表的列定义
    std::vector<table_row> view_rows;  //当前列表的显示数据
    std::vector<std::string> part_ids;  //列表行对应的稳定物料 ID
    const std::vector<table_column> bom_columns{
        {L"行", 48, false, true}, {L"物料名称", 180, true}, {L"供应商料号", 106},
        {L"单板用量", 88, false, true}, {L"处理方式", 140, true}
    };  //BOM 明细列
    const std::vector<table_column> preview_columns{
        {L"编号", 76}, {L"物料名称", 164, true}, {L"原库存", 78, false, true},
        {L"操作数量", 88, false, true}, {L"预计库存", 88, false, true},
        {L"缺口", 68, false, true}, {L"状态", 84}
    };  //库存变化预览列
    std::wstring bom_path;  //当前导入文件
    std::vector<bom_row> bom_rows;  //原始 BOM 用于切换方向时重新匹配
    stock_plan plan;  //待确认计划
    std::vector<stock_preview> previews;  //已计算的预览
    std::vector<table_row> bom_display, preview_display;  //BOM 两个列表的显示数据
    bool preview_valid = false, shortage = false;  //预览状态

    //处理消息、窗口布局和页面切换
    static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT dispatch(UINT message, WPARAM wparam, LPARAM lparam);
    void create_controls();
    void layout();
    void navigate(page next);
    void command(int id, int event);
    LRESULT notify(const NMHDR& notice);
    void show_feedback(const std::wstring& message, bool error = false);
    void refresh_status();
    void load_archive();
    bool save_archive();
    void close_window();
    void changed();

    //显示库存、低库存和操作记录并办理单项业务
    void refresh_table();
    void refresh_actions();
    const part* selected_part() const;
    void create_part();
    void show_part();
    void modify_part();
    void change_stock(bool outbound);
    void change_minimum();

    //安排 BOM 明细、预览与确认
    void import_bom();
    void change_mode();
    void refresh_bom(int selected = -1);
    void refresh_bom_actions();
    void invalidate_preview();
    void toggle_bom_selection();
    void create_selected_bom_rows();
    void match_bom_row();
    void show_bom_row();
    void preview_bom();
    void execute_bom();
    void clear_bom();
};

} //namespace stock_gui
#endif
//----------ai_end----------
