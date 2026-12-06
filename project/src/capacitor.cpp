#include "capacitor.h"

using namespace std;

//在通用规格后追加电容精度和额定电压
string capacitor::format_details() const {
    return part::format_details()
        + "Tolerance: " + tolerance + '\n'
        + "Voltage Rated: " + voltage_rated + '\n';
}
