#ifndef STOCK_PLAN_H
#define STOCK_PLAN_H

#include "bom_row_ai.h"
#include <string>
#include <vector>

//一项待处理的 BOM 入库明细
class stock_plan_item {
public:
    bom_row row;  //BOM资料
    std::string target_id;  //合并目标编号
    bool create_new = false;  //是否新建物料
    bool skip = false;  //是否跳过明细
    std::string shelf_number;  //货架号
    std::string box_number;  //盒号
};

//确认前的入库计划
class stock_plan {
public:
    bool is_outbound = false;  //是否为出库计划
    int board_count = 1;  //装配板数
    std::vector<stock_plan_item> items;  //计划明细
};

//一项库存变化预览
class stock_preview {
public:
    stock_plan_item item;  //计划资料
    int before_quantity = 0;  //原库存
    int quantity = 0;  //入库数量
    int after_quantity = 0;  //预计库存
    int shortage_quantity = 0;  //缺料数量
};

#endif
