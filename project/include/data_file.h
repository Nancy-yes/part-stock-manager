#ifndef DATA_FILE_H
#define DATA_FILE_H

#include <string>

class stock_manage;

//保存和恢复库存及出入库记录
class data_file {
public:
    //设置库存文件和记录文件的路径
    data_file(const std::string& parts_path, const std::string& records_path);

    //----------ai_begin----------
    //确定控制台与图形版启动时共用的存档路径
    static data_file for_application();
    //----------ai_end----------

    //成组保存全部库存属性、实际物料类型和历史记录，失败时报错
    void save_data(const stock_manage& inventory) const;

    //校验完整数据后统一恢复库存，保持原编号且不新增操作记录
    //编号唯一，名称非空，库存和下限非负，操作数量为正
    //恢复后继续使用未占用的编号，加载失败保留当前数据
    void load_data(stock_manage& inventory) const;

private:
    std::string parts_path;  //库存文件路径
    std::string records_path;  //记录文件路径
};

#endif
