#include "resistor.h"

using namespace std;

//在通用规格后追加电阻精度和额定功率
string resistor::format_details() const {
    return part::format_details()
        + "Tolerance: " + tolerance + '\n'
        + "Power (Watts): " + power_watts + '\n';
}
