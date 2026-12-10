#include "bom_reader_ai.h"
#include "capacitor.h"
//----------ai_begin----------
// AI 为控制台入口引入菜单接口和 Windows 编码支持
#include "console_ui_ai.h"
#include <streambuf>
#include <string_view>
#ifdef _WIN32
#include <windows.h>
#endif
//----------ai_end----------
#include "data_file.h"
#include "part.h"
#include "resistor.h"
#include "stock_manage.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>

using namespace std;

static int run_self_tests() {
    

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
    connector.category = u8"连接器:排针";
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
        u8"Category: 连接器:排针\n"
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
    manual_part.category = u8"电阻:贴片电阻";
    const string resistor_id = inventory.add_part(manual_part, "1%", "0.25 W");
    const auto* stored_resistor = dynamic_cast<const resistor*>(inventory.find_part(resistor_id));
    if (stored_resistor == nullptr || stored_resistor->value != "10 kΩ" ||
        stored_resistor->category != manual_part.category ||
        stored_resistor->tolerance != "1%" || stored_resistor->power_watts != "0.25 W") {
        cout << "[FAIL] Resistor type or specifications\n";
        ++failures;
    }

    manual_part.value = "100 nF";
    manual_part.category = u8"电容:贴片电容(MLCC)";
    const string capacitor_id = inventory.add_part(manual_part, "10%", "", "50 V");
    const auto* stored_capacitor = dynamic_cast<const capacitor*>(inventory.find_part(capacitor_id));
    if (stored_capacitor == nullptr || stored_capacitor->value != "100 nF" ||
        stored_capacitor->category != manual_part.category ||
        stored_capacitor->tolerance != "10%" || stored_capacitor->voltage_rated != "50 V") {
        cout << "[FAIL] Capacitor type or specifications\n";
        ++failures;
    }

    manual_part.name = "Switch";
    manual_part.value = "ON/OFF";
    manual_part.category.clear();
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
        const string sample = u8"测试用bom/BOM_单相逆变器模块_单相逆变器_2026-12-06.csv";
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
                                  row.category == u8"电容:贴片电容(MLCC)" &&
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
        new_part.category = u8"电容:贴片电容(MLCC)";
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
            created->category != new_part.category ||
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

    // 第 5 步：BOM 批量出库验收
    try {
        const int outbound_failures_before = failures;
        stock_manage outbound_inventory;
        part limited_part;
        limited_part.name = "Connector";
        limited_part.supplier_part = "OUT-01";
        limited_part.stock_quantity = 9;
        const string limited_id = outbound_inventory.add_part(limited_part);
        part available_part;
        available_part.name = "Socket";
        available_part.supplier_part = "OUT-02";
        available_part.stock_quantity = 4;
        const string available_id = outbound_inventory.add_part(available_part);
        const size_t records_before_outbound = outbound_inventory.get_records().size();

        // 同一物料每块板用 2 件和 3 件，两块板合计需要 10 件
        bom_row first;
        first.name = limited_part.name;
        first.supplier_part = limited_part.supplier_part;
        first.quantity = 2;
        bom_row second = first;
        second.quantity = 3;
        bom_row available;
        available.name = available_part.name;
        available.supplier_part = available_part.supplier_part;
        available.quantity = 1;
        const auto short_plan = outbound_inventory.make_outbound_plan({available, first, second}, 2);
        try {
            const auto preview = outbound_inventory - short_plan;
            if (preview.size() != 2 || preview[0].item.target_id != available_id ||
                preview[0].quantity != 2 || preview[0].after_quantity != 2 ||
                preview[1].item.target_id != limited_id || preview[1].before_quantity != 9 ||
                preview[1].quantity != 10 || preview[1].shortage_quantity != 1) {
                cout << "[FAIL] Batch outbound: expected 10 required, 9 in stock, 1 short\n";
                ++failures;
            }
        } catch (const exception& error) {
            cout << "[FAIL] Batch outbound: shortage preview did not return the missing quantity: "
                 << error.what() << '\n';
            ++failures;
        }

        try {
            outbound_inventory.confirm_stock_plan(short_plan);
            cout << "[FAIL] Batch outbound: confirmed a plan with insufficient stock\n";
            ++failures;
        } catch (const invalid_argument&) {
            // 即使先遇到库存充足的物料，整批也不能部分扣减
        }
        if (outbound_inventory.find_part(limited_id)->stock_quantity != 9 ||
            outbound_inventory.find_part(available_id)->stock_quantity != 4 ||
            outbound_inventory.get_records().size() != records_before_outbound) {
            cout << "[FAIL] Batch outbound: rejected confirmation changed stock or records\n";
            ++failures;
        }

        bom_row unmatched = second;
        unmatched.supplier_part.clear();
        bom_row skipped = unmatched;
        skipped.name = "Skip this part";
        skipped.quantity = 100;
        auto manual_plan = outbound_inventory.make_outbound_plan({unmatched, skipped}, 3);
        if (!manual_plan.items.at(0).target_id.empty() ||
            !manual_plan.items.at(1).target_id.empty()) {
            cout << "[FAIL] Batch outbound: unmatched rows should await selection\n";
            ++failures;
        }
        manual_plan.items[0].target_id = limited_id;
        manual_plan.items[1].skip = true;
        {
            const auto preview = outbound_inventory - manual_plan;
            if (preview.size() != 1 || preview[0].item.target_id != limited_id ||
                preview[0].quantity != 9 || preview[0].after_quantity != 0 ||
                preview[0].shortage_quantity != 0) {
                cout << "[FAIL] Batch outbound: manual match or skip preview\n";
                ++failures;
            }
        }  // 丢弃预览以模拟取消，确认前不扣减库存
        if (outbound_inventory.find_part(limited_id)->stock_quantity != 9 ||
            outbound_inventory.get_records().size() != records_before_outbound) {
            cout << "[FAIL] Batch outbound: preview changed stock or records\n";
            ++failures;
        }

        outbound_inventory.confirm_stock_plan(manual_plan);
        const auto& outbound_records = outbound_inventory.get_records();
        if (outbound_inventory.find_part(limited_id)->stock_quantity != 0 ||
            outbound_inventory.find_part(available_id)->stock_quantity != 4 ||
            outbound_records.size() != records_before_outbound + 1 ||
            outbound_records.back().part_id != limited_id || outbound_records.back().quantity != 9 ||
            outbound_records.back().direction != "out" || outbound_records.back().source != "BOM") {
            cout << "[FAIL] Batch outbound: confirmed stock or BOM record is incorrect\n";
            ++failures;
        } else {
            cout << "[PASS] Batch outbound: manual match, skip and confirmed BOM record\n";
        }

        try {
            outbound_inventory.make_outbound_plan({first}, 0);
            cout << "[FAIL] Batch outbound: accepted zero boards\n";
            ++failures;
        } catch (const invalid_argument&) {
            // 装配板数必须为正整数
        }
        if (failures == outbound_failures_before) {
            cout << "[PASS] Batch outbound acceptance\n";
        }
    } catch (const exception& error) {
        cout << "[FAIL] Batch outbound: " << error.what() << '\n';
        ++failures;
    }

    // 第 7 步：用独立临时文件验证 CSV 存档往返
    const string archive_prefix = "stock-test-" +
        to_string(chrono::steady_clock::now().time_since_epoch().count()) + "-" +
        to_string(random_device{}());
    const string test_parts = archive_prefix + "-parts.csv";
    const string test_records = archive_prefix + "-records.csv";
    try {
        stock_manage saved;
        part quoted = connector;
        quoted.name = u8"接线端子,\"测试\"\r\n第二行";
        const string plain_id = saved.add_part(quoted);
        part resistor_info = sample_resistor;
        resistor_info.category = u8"电阻:贴片电阻";
        resistor_info.stock_quantity = 5;
        const string resistor_id_saved = saved.add_part(resistor_info, "1%", "0.25 W");
        part capacitor_info = sample_capacitor;
        capacitor_info.category = u8"电容:贴片电容(MLCC)";
        capacitor_info.stock_quantity = 2;
        capacitor_info.supplier_part = "ARCHIVE-C1";
        capacitor_info.min_stock = 3;
        const string capacitor_id_saved = saved.add_part(capacitor_info, "10%", "50 V");
        bom_row withdrawal;
        withdrawal.name = capacitor_info.name;
        withdrawal.supplier_part = capacitor_info.supplier_part;
        withdrawal.quantity = 2;
        saved.confirm_stock_plan(saved.make_outbound_plan({withdrawal}, 1));

        const data_file archive(test_parts, test_records);
        archive.save_data(saved);
        archive.save_data(saved);
        stock_manage restored;
        restored.add_part(quoted);
        archive.load_data(restored);
        for (const auto& id : {plain_id, resistor_id_saved, capacitor_id_saved}) {
            const auto* item = restored.find_part(id);
            if (item == nullptr || item->format_details() != saved.find_part(id)->format_details()) {
                throw runtime_error("Restored part attributes differ: " + id);
            }
        }
        if (dynamic_cast<const resistor*>(restored.find_part(resistor_id_saved)) == nullptr ||
            dynamic_cast<const capacitor*>(restored.find_part(capacitor_id_saved)) == nullptr ||
            restored.find_part(capacitor_id_saved)->stock_quantity != 0) {
            throw runtime_error("Restored part type or zero stock is incorrect");
        }
        const auto& expected = saved.get_records();
        const auto& actual = restored.get_records();
        if (actual.size() != expected.size()) throw runtime_error("Restored record count differs");
        for (size_t i = 0; i < actual.size(); ++i) {
            const auto& a = actual[i];
            const auto& b = expected[i];
            if (a.operation_time != b.operation_time || a.part_id != b.part_id || a.name != b.name ||
                a.quantity != b.quantity || a.direction != b.direction || a.source != b.source) {
                throw runtime_error("Restored operation record differs");
            }
        }
        if (restored.add_part(quoted) != "P-4") throw runtime_error("Next part ID was not restored");

        // 损坏第二份文件，加载失败后原来的库存和记录都应保留
        {
            ofstream broken(test_records, ios::binary | ios::trunc);
            broken << "invalid header\n";
            if (!broken) throw runtime_error("Cannot write invalid archive fixture");
        }
        bool rejected = false;
        try {
            archive.load_data(restored);
        } catch (const runtime_error&) {
            rejected = true;
        }
        if (!rejected || restored.find_part("P-4") == nullptr || actual.size() != expected.size() + 1) {
            throw runtime_error("Invalid archive changed inventory or records");
        }
        cout << "[PASS] CSV archive: types, attributes, records, next ID and failed load\n";
    } catch (const exception& error) {
        cout << "[FAIL] CSV archive: " << error.what() << '\n';
        ++failures;
    }
    remove(test_parts.c_str());
    remove(test_records.c_str());

    cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
    //----------ai_end----------
}

//----------ai_begin----------
// AI 读取 Windows 控制台的 Unicode 输入并在退出时恢复终端编码
#ifdef _WIN32
namespace {

class windows_console_encoding {
public:
    windows_console_encoding() {
        if (input_code_page != 0) {
            SetConsoleCP(CP_UTF8);
        }
        if (output_code_page != 0) {
            SetConsoleOutputCP(CP_UTF8);
        }
    }

    ~windows_console_encoding() {
        cout.flush();
        cerr.flush();
        if (input_code_page != 0) {
            SetConsoleCP(input_code_page);
        }
        if (output_code_page != 0) {
            SetConsoleOutputCP(output_code_page);
        }
    }

private:
    const UINT input_code_page = GetConsoleCP();
    const UINT output_code_page = GetConsoleOutputCP();
};

class windows_console_input : public streambuf {
public:
    explicit windows_console_input(HANDLE console) : console(console) {}

private:
    HANDLE console;
    wchar_t pending_surrogate = 0;
    string utf8;

    int_type underflow() override {
        if (gptr() != egptr()) {
            return traits_type::to_int_type(*gptr());
        }

        constexpr DWORD input_capacity = 32768;
        wchar_t wide[input_capacity];
        do {
            const DWORD offset = pending_surrogate == 0 ? 0 : 1;
            wide[0] = pending_surrogate;
            DWORD count = 0;
            if (!ReadConsoleW(console, wide + offset, input_capacity - offset, &count, nullptr) ||
                count == 0 || wide[0] == L'\x1a') {
                return traits_type::eof();
            }
            count += offset;
            pending_surrogate = 0;
            if (wide[count - 1] >= 0xd800 && wide[count - 1] <= 0xdbff) {
                pending_surrogate = wide[--count];
            }
            if (count != 0) {
                utf8.resize(count * 3);
                const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, count, utf8.data(),
                                                      static_cast<int>(utf8.size()), nullptr, nullptr);
                if (bytes == 0) {
                    return traits_type::eof();
                }
                setg(utf8.data(), utf8.data(), utf8.data() + bytes);
                return traits_type::to_int_type(*gptr());
            }
        } while (pending_surrogate != 0);
        return traits_type::eof();
    }
};

} // namespace
#endif

// AI 接入正式菜单和原有验收模式
int main(int argc, char* argv[]) {
#ifdef _WIN32
    const windows_console_encoding encoding;
#endif
    if (argc == 2 && string_view(argv[1]) == "--self-test") {
        return run_self_tests();
    }
    if (argc != 1) {
        cerr << "用法：part_stock_manager [--self-test]\n";
        return 1;
    }

    stock_manage inventory;
    const data_file archive("data/parts.csv", "data/records.csv");
#ifdef _WIN32
    const HANDLE console = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(console, &mode)) {
        windows_console_input buffer(console);
        istream input(&buffer);
        return run_console_ui(inventory, archive, input, cout);
    }
#endif
    return run_console_ui(inventory, archive, cin, cout);
}
//----------ai_end----------
