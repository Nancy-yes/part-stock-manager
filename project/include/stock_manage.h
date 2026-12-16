#ifndef STOCK_MANAGE_H
#define STOCK_MANAGE_H

#include "part.h"
#include "stock_plan.h"
#include <memory>
#include <ostream>
#include <string_view>
#include <vector>

//一次出入库操作的记录
class stock_record {
public:
    std::string operation_time;  //操作时间
    std::string part_id;  //库存编号
    std::string name;  //物料名称
    int quantity = 0;  //操作数量
    std::string direction;  //入库或出库
    std::string source;  //操作来源
};

//管理内存中的元器件库存和操作记录
class stock_manage {
    friend class data_file;
public:
    //按供应商料号生成计划，未匹配或多重匹配时留待选择
    stock_plan make_stock_plan(const std::vector<bom_row>& rows) const;
    //按装配板数生成出库计划
    stock_plan make_outbound_plan(const std::vector<bom_row>& rows, int board_count) const;
    //计算批量出库需求和缺料数量
    std::vector<stock_preview> operator-(const stock_plan& plan) const;
    //计算批量入库预览
    std::vector<stock_preview> operator+(const stock_plan& plan) const;
    //校验整批计划后更新库存并登记 BOM 记录
    void confirm_stock_plan(const stock_plan& plan);
    //按分类建档并登记初始入库，返回库存编号
    std::string add_part(const part& info, const std::string& tolerance = "",
                         const std::string& power_watts = "",
                         const std::string& voltage_rated = "");
    //为已有物料增加库存
    void stock_in(const std::string& part_id, int quantity);
    //为已有物料扣减库存
    void stock_out(const std::string& part_id, int quantity);
    //返回指定物料，编号不存在时返回空指针
    const part* find_part(const std::string& part_id) const;
    //----------ai_begin----------
    // AI 增加库存列表和按编号修改物料资料的接口
    enum class part_kind { ordinary, resistor, capacitor };
    static part_kind classify_category(std::string_view category);
    std::vector<const part*> get_parts() const;
    void update_part(const part& info, const std::string& tolerance,
                     const std::string& power_watts, const std::string& voltage_rated);
    //----------ai_end----------
    //按字段查询物料，1料号、2名称、3规格值、4封装、5立创元件名
    std::vector<const part*> search_part(int field, const std::string& keyword) const;
    //按库存编号设置非负的库存下限
    void set_min_stock(const std::string& part_id, int min_stock);
    //返回库存量低于下限的全部物料
    std::vector<const part*> find_low_stock() const;
    //返回操作记录供查看
    const std::vector<stock_record>& get_records() const;
    //显示全部出入库记录
    void show_records(std::ostream& output) const;

private:
    std::vector<std::unique_ptr<part>> parts;  //库存物料集合
    std::vector<stock_record> records;  //出入库记录集合
    int next_id = 1;  //下一个库存编号

    //生成一条手工操作记录
    stock_record make_record(const part& item, int quantity,
                             const std::string& direction) const;
};

#endif
