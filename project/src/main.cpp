#include "bom_reader.h"
#include "capacitor.h"
#include "part.h"
#include "resistor.h"
#include "stock_manage.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>

using namespace std;

int main() {
    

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

    // 第 2 步：手工建档、单项出入库和操作记录
    stock_manage inventory;
    part manual_part;
    manual_part.name = "Connector";
    manual_part.stock_quantity = 10;
    const string manual_id = inventory.add_part(manual_part);
    const part* manual_item = inventory.find_part(manual_id);
    if (manual_item == nullptr || manual_item->name != "Connector" ||
        manual_item->stock_quantity != 10 || !manual_item->value.empty()) {
        cout << "[FAIL] Create part with name and initial quantity\n";
        ++failures;
    }

    inventory.stock_in(manual_id, 5);
    inventory.stock_out(manual_id, 3);
    if (manual_item == nullptr || manual_item->stock_quantity != 12) {
        cout << "[FAIL] Stock quantity after inbound and outbound\n";
        ++failures;
    }

    const auto& records = inventory.get_records();
    if (records.size() != 3) {
        cout << "[FAIL] Expected three operation records\n";
        ++failures;
    } else {
        const int quantities[] = {10, 5, 3};
        const string directions[] = {"in", "in", "out"};
        for (size_t i = 0; i < records.size(); ++i) {
            const stock_record& record = records[i];
            if (record.operation_time.empty() || record.part_id != manual_id ||
                record.name != "Connector" || record.quantity != quantities[i] ||
                record.direction != directions[i] || record.source != "manual") {
                cout << "[FAIL] Incorrect operation record " << i + 1 << '\n';
                ++failures;
            }
        }
    }

    const size_t records_before_rejection = records.size();
    try {
        inventory.stock_out(manual_id, 13);
        cout << "[FAIL] Outbound above available stock was accepted\n";
        ++failures;
    } catch (const invalid_argument&) {
        // 超库存出库应被拒绝
    }
    try {
        inventory.stock_in(manual_id, 0);
        cout << "[FAIL] Zero inbound quantity was accepted\n";
        ++failures;
    } catch (const invalid_argument&) {
        // 零数量入库应被拒绝
    }
    if (manual_item == nullptr || manual_item->stock_quantity != 12 ||
        records.size() != records_before_rejection) {
        cout << "[FAIL] Rejected operations changed stock or records\n";
        ++failures;
    }

    manual_part.value = "10 kΩ";
    const string resistor_id = inventory.add_part(manual_part, "1%", "0.25 W");
    const auto* stored_resistor = dynamic_cast<const resistor*>(inventory.find_part(resistor_id));
    if (stored_resistor == nullptr || stored_resistor->value != "10 kΩ" ||
        stored_resistor->tolerance != "1%" || stored_resistor->power_watts != "0.25 W") {
        cout << "[FAIL] Resistor type or specifications\n";
        ++failures;
    }

    manual_part.value = "100 nF";
    const string capacitor_id = inventory.add_part(manual_part, "10%", "", "50 V");
    const auto* stored_capacitor = dynamic_cast<const capacitor*>(inventory.find_part(capacitor_id));
    if (stored_capacitor == nullptr || stored_capacitor->value != "100 nF" ||
        stored_capacitor->tolerance != "10%" || stored_capacitor->voltage_rated != "50 V") {
        cout << "[FAIL] Capacitor type or specifications\n";
        ++failures;
    }

    manual_part.name = "Switch";
    manual_part.value = "ON/OFF";
    const string switch_id = inventory.add_part(manual_part);
    const part* switch_item = inventory.find_part(switch_id);
    if (switch_item == nullptr || dynamic_cast<const capacitor*>(switch_item) != nullptr ||
        dynamic_cast<const resistor*>(switch_item) != nullptr) {
        cout << "[FAIL] ON/OFF switch should be stored as an ordinary part\n";
        ++failures;
    }

    const size_t records_before_emptying = records.size();
    try {
        inventory.stock_out(manual_id, 12);
        if (manual_item == nullptr || manual_item->stock_quantity != 0 ||
            records.size() != records_before_emptying + 1 ||
            records.back().part_id != manual_id || records.back().quantity != 12 ||
            records.back().direction != "out") {
            cout << "[FAIL] Emptying stock did not update inventory and records\n";
            ++failures;
        }
    } catch (const invalid_argument& error) {
        cout << "[FAIL] Outbound equal to available stock was rejected: "
             << error.what() << '\n';
        ++failures;
    }

    for (const stock_record& record : records) {
        cout << record.operation_time << ' ' << record.part_id << ' '
             << record.name << ' ' << record.quantity << ' '
             << record.direction << ' ' << record.source << '\n';
    }

    // 第 3 步：读取真实的嘉立创 BOM 样例
    try {
        const size_t records_before_bom = records.size();
        const int stock_before_bom = manual_item == nullptr ? 0 : manual_item->stock_quantity;
        const string sample = u8"测试用bom/BOM_单相逆变器模块_单相逆变器_2026-11-23.csv";
        vector<bom_row> rows;
        try {
            rows = read_bom(sample);
        } catch (const system_error& error) {
            if (error.code() != errc::no_such_file_or_directory) {
                throw;
            }
            rows = read_bom("../" + sample);
        }
        long long total_quantity = 0;
        bool found_capacitor = false;
        for (const bom_row& row : rows) {
            total_quantity += row.quantity;
            if (row.supplier_part == "C83055") {
                found_capacitor = row.value == "100nF" && row.tolerance == u8"±10%" &&
                                  row.voltage_rated == "50V" && row.power_watts.empty();
            }
        }
        if (rows.size() != 18 || total_quantity != 66 || !found_capacitor) {
            cout << "[FAIL] BOM sample rows, total quantity or capacitor details\n";
            ++failures;
        } else {
            cout << "[PASS] BOM sample: " << rows.size() << " rows, "
                 << total_quantity << " parts\n";
        }
        if (records.size() != records_before_bom ||
            (manual_item != nullptr && manual_item->stock_quantity != stock_before_bom)) {
            cout << "[FAIL] BOM reading changed stock or records\n";
            ++failures;
        }
    } catch (const exception& error) {
        cout << "[FAIL] BOM sample: " << error.what() << '\n';
        ++failures;
    }

    cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
    //ai_end
}
