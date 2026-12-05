#include "capacitor.h"
#include "part.h"
#include "resistor.h"

#include <iostream>
#include <string>
#include <type_traits>

int main() {
    using namespace std;

    //ai_begin
    static_assert(has_virtual_destructor_v<part>,
                  "part must have a virtual destructor");

    int failures = 0;

    const part empty_part;
    if (empty_part.stock_quantity != 0 || empty_part.min_stock != 0) {
        cout << "[FAIL] Default stock quantity or minimum stock\n";
        ++failures;
    }

    part connector;
    connector.part_id = "P-001";
    connector.name = "Pin header";
    connector.lcsc_part_name = "2.54mm pin header";
    connector.footprint = "THT-1x04";
    connector.value = "1x4";
    connector.manufacturer_part = "PH-1X04";
    connector.manufacturer = "Example Manufacturer";
    connector.supplier_part = "SUP-P001";
    connector.stock_quantity = 20;
    connector.shelf_number = "S1";
    connector.box_number = "B2";
    connector.min_stock = 5;
    const string connector_details = connector.format_details();
    const string expected_connector =
        "Part ID: P-001\n"
        "Name: Pin header\n"
        "LCSC Part Name: 2.54mm pin header\n"
        "Footprint: THT-1x04\n"
        "Value: 1x4\n"
        "Manufacturer Part: PH-1X04\n"
        "Manufacturer: Example Manufacturer\n"
        "Supplier Part: SUP-P001\n"
        "Stock Quantity: 20\n"
        "Shelf Number: S1\n"
        "Box Number: B2\n"
        "Minimum Stock: 5\n";
    if (connector_details != expected_connector) {
        cout << "[FAIL] Connector details\n";
        ++failures;
    }
    cout << connector_details << '\n';

    // 用 part 指针调用派生类的虚函数
    resistor sample_resistor;
    sample_resistor.part_id = "R-001";
    sample_resistor.name = "Resistor";
    sample_resistor.value = "10 kΩ";
    sample_resistor.tolerance = "1%";
    sample_resistor.power_watts = "0.25 W";
    const part* resistor_ptr = &sample_resistor;
    const string resistor_details = resistor_ptr->format_details();
    const string expected_resistor = sample_resistor.part::format_details()
        + "Tolerance: 1%\nPower (Watts): 0.25 W\n";
    if (resistor_details != expected_resistor) {
        cout << "[FAIL] Resistor details\n";
        ++failures;
    }
    cout << resistor_details << '\n';

    capacitor sample_capacitor;
    sample_capacitor.part_id = "C-001";
    sample_capacitor.name = "Capacitor";
    sample_capacitor.value = "100 nF";
    sample_capacitor.tolerance = "10%";
    sample_capacitor.voltage_rated = "50 V";
    const part* capacitor_ptr = &sample_capacitor;
    const string capacitor_details = capacitor_ptr->format_details();
    const string expected_capacitor = sample_capacitor.part::format_details()
        + "Tolerance: 10%\nVoltage Rated: 50 V\n";
    if (capacitor_details != expected_capacitor) {
        cout << "[FAIL] Capacitor details\n";
        ++failures;
    }
    cout << capacitor_details << '\n';

    cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
    //ai_end
}
