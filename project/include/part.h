#ifndef PART_H
#define PART_H

#include <string>

//元器件基类，保存普通元器件以及电阻和电容的通用资料
class part {
public:
    std::string part_id;  //库存编号
    std::string name;  //元器件名称
    std::string lcsc_part_name;  //立创元件名
    std::string footprint;  //封装
    std::string value;  //规格值
    std::string category;  //元器件分类
    std::string manufacturer_part;  //制造商料号
    std::string manufacturer;  //制造商
    std::string supplier_part;  //供应商料号
    int stock_quantity = 0;  //当前库存量
    std::string shelf_number;  //货架号
    std::string box_number;  //盒号
    int min_stock = 0;  //库存下限

    //通过 part 指针删除派生类对象时也会调用派生类的析构函数
    virtual ~part() = default;
    //返回元器件的通用规格说明
    virtual std::string format_details() const;
};

#endif
