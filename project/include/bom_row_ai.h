//----------ai_begin----------
// AI 编写 BOM 明细结构，Category 字段由用户补充
#ifndef BOM_ROW_AI_H
#define BOM_ROW_AI_H

#include <string>

// 保存嘉立创 BOM 的一行物料明细
struct bom_row {
    std::string name;
    std::string lcsc_part_name;
    int quantity = 0;
    std::string footprint;
    std::string value;
    std::string category;  //元器件分类
    std::string manufacturer_part;
    std::string manufacturer;
    std::string supplier_part;
    std::string tolerance;
    std::string voltage_rated;
    std::string power_watts;
};

#endif
//----------ai_end----------
