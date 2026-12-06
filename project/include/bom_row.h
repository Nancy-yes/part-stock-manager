#ifndef BOM_ROW_H
#define BOM_ROW_H

#include <string>

//ai_begin
// 保存嘉立创 BOM 的一行物料明细
struct bom_row {
    std::string name;
    std::string lcsc_part_name;
    int quantity = 0;
    std::string footprint;
    std::string value;
    std::string manufacturer_part;
    std::string manufacturer;
    std::string supplier_part;
    std::string tolerance;
    std::string voltage_rated;
    std::string power_watts;
};
//ai_end

#endif
