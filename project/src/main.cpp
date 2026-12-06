#include "bom_reader_ai.h"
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
    

    //----------ai_begin----------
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

    // 第 4 步：BOM 批量入库验收
    try {
        stock_manage batch_inventory;
        part initial_part;
        initial_part.name = "Connector";
        initial_part.supplier_part = "C100";
        initial_part.stock_quantity = 10;
        const string target_id = batch_inventory.add_part(initial_part);

        // 同一料号的两行应自动匹配到同一物料并合计
        bom_row first;
        first.name = initial_part.name;
        first.supplier_part = initial_part.supplier_part;
        first.quantity = 2;
        bom_row second = first;
        second.quantity = 3;
        const stock_plan automatic_plan = batch_inventory.make_stock_plan({first, second});
        if (automatic_plan.items.size() != 2 ||
            automatic_plan.items[0].target_id != target_id ||
            automatic_plan.items[1].target_id != target_id) {
            cout << "[FAIL] Batch inbound: automatic supplier match\n";
            ++failures;
        }
        {
            const auto preview = batch_inventory + automatic_plan;
            if (preview.size() != 1 || preview[0].before_quantity != 10 ||
                preview[0].quantity != 5 || preview[0].after_quantity != 15) {
                cout << "[FAIL] Batch inbound: expected 10 + (2 + 3) = 15";
                if (preview.size() == 1) {
                    cout << ", got " << preview[0].after_quantity;
                }
                cout << '\n';
                ++failures;
            }
        }  // 丢弃预览，不确认入库
        const part* target = batch_inventory.find_part(target_id);
        if (target == nullptr || target->stock_quantity != 10 ||
            batch_inventory.get_records().size() != 1) {
            cout << "[FAIL] Batch inbound: preview changed stock or records\n";
            ++failures;
        }

        batch_inventory.confirm_stock_plan(automatic_plan);
        target = batch_inventory.find_part(target_id);
        const auto& confirmed = batch_inventory.get_records();
        if (target == nullptr || target->stock_quantity != 15 || confirmed.size() != 2 ||
            confirmed.back().part_id != target_id || confirmed.back().quantity != 5 ||
            confirmed.back().direction != "in" || confirmed.back().source != "BOM") {
            cout << "[FAIL] Batch inbound: confirmed total or BOM record is incorrect\n";
            ++failures;
        }

        // 无料号或有多个匹配目标时，等待人工选择
        stock_manage manual_batch;
        const string merge_id = manual_batch.add_part(initial_part);
        manual_batch.add_part(initial_part);
        bom_row manual_merge = first;
        manual_merge.supplier_part.clear();
        bom_row new_part = second;
        new_part.name = "Capacitor";
        new_part.value = "100 nF";
        new_part.tolerance = "10%";
        new_part.voltage_rated = "50 V";
        stock_plan manual_plan = manual_batch.make_stock_plan({manual_merge, new_part});
        if (manual_plan.items.size() != 2 || !manual_plan.items[0].target_id.empty() ||
            !manual_plan.items[1].target_id.empty()) {
            cout << "[FAIL] Batch inbound: unresolved rows should await manual selection\n";
            ++failures;
        }
        manual_plan.items.at(0).target_id = merge_id;
        try {
            manual_batch.confirm_stock_plan(manual_plan);
            cout << "[FAIL] Batch inbound: confirmed a plan with an unresolved row\n";
            ++failures;
        } catch (const invalid_argument&) {
            // 有一行未选择时，整批确认应失败
        }

        manual_plan.items.at(1).create_new = true;
        manual_plan.items.at(1).shelf_number = "S1";
        manual_plan.items.at(1).box_number = "B2";
        const auto manual_preview = manual_batch + manual_plan;
        const part* merged = manual_batch.find_part(merge_id);
        if (manual_preview.size() != 2 || manual_preview[0].after_quantity != 12 ||
            manual_preview[1].before_quantity != 0 || manual_preview[1].after_quantity != 3 ||
            merged == nullptr || merged->stock_quantity != 10 ||
            manual_batch.get_records().size() != 2) {
            cout << "[FAIL] Batch inbound: manual preview or rejected confirmation changed state\n";
            ++failures;
        }

        manual_batch.confirm_stock_plan(manual_plan);
        merged = manual_batch.find_part(merge_id);
        const auto& manual_records = manual_batch.get_records();
        const auto* created = manual_records.empty() ? nullptr : dynamic_cast<const capacitor*>(
            manual_batch.find_part(manual_records.back().part_id));
        if (merged == nullptr || merged->stock_quantity != 12 || manual_records.size() != 4 ||
            manual_records[2].part_id != merge_id || manual_records[2].quantity != 2 ||
            manual_records[2].source != "BOM" || manual_records.back().quantity != 3 ||
            manual_records.back().source != "BOM" || created == nullptr ||
            created->stock_quantity != 3 || created->value != "100 nF" ||
            created->tolerance != "10%" || created->voltage_rated != "50 V" ||
            created->shelf_number != "S1" || created->box_number != "B2") {
            cout << "[FAIL] Batch inbound: manual merge, new part or BOM records\n";
            ++failures;
        } else {
            cout << "[PASS] Batch inbound: manual merge and new part\n";
        }
    } catch (const exception& error) {
        cout << "[FAIL] Batch inbound: " << error.what() << '\n';
        ++failures;
    }

    cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
    //----------ai_end----------
}
