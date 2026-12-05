#ifndef RESISTOR_H
#define RESISTOR_H

#include "part.h"

#include <string>

//电阻类，在元器件通用资料上增加精度和额定功率
class resistor : public part {
public:
    std::string tolerance;  //阻值精度
    std::string power_watts;  //额定功率

    //返回通用规格及电阻特有规格
    std::string format_details() const override;
};

#endif
