#ifndef CAPACITOR_H
#define CAPACITOR_H

#include "part.h"

#include <string>

//电容类，在元器件通用资料上增加精度和额定电压
class capacitor : public part {
public:
    std::string tolerance;  //容值精度
    std::string voltage_rated;  //额定电压

    //返回通用规格及电容特有规格
    std::string format_details() const override;
};

#endif
