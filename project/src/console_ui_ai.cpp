//----------ai_begin----------
// AI 实现控制台菜单、库存操作预览和 CSV 存档交互
#include "console_ui_ai.h"

#include "bom_reader_ai.h"
#include "capacitor.h"
#include "data_file.h"
#include "resistor.h"
#include "stock_manage.h"

#include <algorithm>
#include <charconv>
#include <exception>
#include <istream>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string_view>

namespace {

constexpr int max_quantity = std::numeric_limits<int>::max();

struct cancelled {};
struct input_ended {};

std::string_view trim(std::string_view value) {
    constexpr std::string_view whitespace = " \t\r\n\f\v";
    const auto first = value.find_first_not_of(whitespace);
    if (first == std::string_view::npos) {
        return {};
    }
    return value.substr(first, value.find_last_not_of(whitespace) - first + 1);
}

std::string display_name(std::string_view name) {
    std::string result;
    for (char character : name) {
        switch (character) {
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default: result += character; break;
        }
    }
    return result;
}

class console_ui {
public:
    console_ui(stock_manage& inventory, const data_file& archive,
               std::istream& input, std::ostream& output)
        : inventory(inventory), archive(archive), input(input), output(output) {}

    int run() {
        try {
            archive.load_data(inventory);
        } catch (const std::exception& error) {
            output << "加载存档失败：" << error.what() << '\n';
            return 1;
        }

        for (;;) {
            show_menu();
            try {
                switch (read_number("请选择：", 0, 11)) {
                case 0:
                    if (dirty) {
                        save();
                    }
                    return 0;
                case 1: add_part(); break;
                case 2: change_stock(choose_part(), false); break;
                case 3: change_stock(choose_part(), true); break;
                case 4: process_bom(false); break;
                case 5: process_bom(true); break;
                case 6: search_parts(); break;
                case 7: show_low_stock(); break;
                case 8: set_min_stock(choose_part()); break;
                case 9: inventory.show_records(output); break;
                case 10: save(); break;
                case 11: browse_inventory(); break;
                }
            } catch (const cancelled&) {
                output << "已取消\n";
            } catch (const input_ended&) {
                if (dirty) {
                    output << "\n输入已结束，仍有未保存的修改\n";
                    return 1;
                }
                return 0;
            } catch (const std::exception& error) {
                output << "操作失败：" << error.what() << '\n';
            }
        }
    }

private:
    stock_manage& inventory;
    const data_file& archive;
    std::istream& input;
    std::ostream& output;
    bool dirty = false;

    void show_menu() const {
        output << "\n================================================\n"
                  "             元器件库存管理系统\n"
                  "================================================\n"
                  "1. 手工建档       2. 单项入库       3. 单项出库\n"
                  "4. BOM 批量入库   5. BOM 批量出库   6. 查询物料\n"
                  "7. 查看低库存     8. 设置库存下限   9. 查看出入库记录\n"
                  "10. 保存数据      0. 保存并退出\n"
                  "11. 查看全部库存\n"
                  "------------------------------------------------\n"
               << "数据状态：" << (dirty ? "有未保存的修改" : "已保存") << '\n'
               << "操作中输入 /cancel 可返回主菜单\n";
    }

    std::string read_line(std::string_view prompt) {
        output << prompt << std::flush;
        std::string value;
        if (!std::getline(input, value)) {
            throw input_ended{};
        }
        if (!value.empty() && value.back() == '\r') {
            value.pop_back();
        }
        output << '\n';
        if (trim(value) == "/cancel") {
            throw cancelled{};
        }
        return value;
    }

    std::string read_required(std::string_view prompt, bool keep_whitespace = false) {
        for (;;) {
            const std::string line = read_line(prompt);
            const auto value = trim(line);
            if (!value.empty()) {
                return keep_whitespace ? line : std::string(value);
            }
            output << "请输入非空内容\n";
        }
    }

    int read_number(std::string_view prompt, int minimum, int maximum,
                    bool allow_empty_zero = false) {
        for (;;) {
            const std::string line = read_line(prompt);
            auto value = trim(line);
            if (value.empty() && allow_empty_zero) {
                return 0;
            }
            if (!value.empty() && value.front() == '+') {
                value.remove_prefix(1);
                if (!value.empty() && value.front() == '-') {
                    value = {};
                }
            }
            if (!value.empty()) {
                int number = 0;
                const auto end = value.data() + value.size();
                const auto parsed = std::from_chars(value.data(), end, number);
                if (parsed.ec == std::errc{} && parsed.ptr == end &&
                    number >= minimum && number <= maximum) {
                    return number;
                }
            }
            output << "请输入 " << minimum << " 至 " << maximum << " 的整数\n";
        }
    }

    void confirm() {
        for (;;) {
            const std::string line = read_line("确认？[y/N] ");
            const auto answer = trim(line);
            if (answer == "y" || answer == "Y") {
                return;
            }
            if (answer.empty() || answer == "n" || answer == "N") {
                throw cancelled{};
            }
            output << "请输入 y 或 n\n";
        }
    }

    const part& choose_part() {
        for (;;) {
            const std::string id = read_required("请输入库存编号（P-编号）：");
            if (const part* found = inventory.find_part(id)) {
                output << "物料：" << found->part_id << "  " << display_name(found->name)
                       << "  当前库存：" << found->stock_quantity << '\n';
                return *found;
            }
            output << "未找到编号 " << id << "，请重新输入\n";
        }
    }

    void add_part() {
        part info;
        info.name = read_required("物料名称：", true);
        info.stock_quantity = read_number("初始数量：", 1, max_quantity);
        info.category = read_line("分类（可空）：");
        info.value = read_line("规格值（可空）：");
        info.lcsc_part_name = read_line("立创元件名（可空）：");
        info.footprint = read_line("封装（可空）：");
        info.manufacturer = read_line("制造商（可空）：");
        info.manufacturer_part = read_line("制造商料号（可空）：");
        info.supplier_part = read_line("供应商料号（可空）：");
        info.shelf_number = read_line("货架号（可空）：");
        info.box_number = read_line("盒号（可空）：");
        info.min_stock = read_number("库存下限（回车为 0）：", 0, max_quantity, true);

        std::string tolerance;
        std::string power;
        std::string voltage;
        const auto category = stock_manage::classify_category(info.category);
        if (category == stock_manage::part_kind::resistor) {
            tolerance = read_line("公差（可空）：");
            power = read_line("额定功率（可空）：");
        } else if (category == stock_manage::part_kind::capacitor) {
            tolerance = read_line("公差（可空）：");
            voltage = read_line("额定电压（可空）：");
        }

        output << "建档预览：" << display_name(info.name)
               << "  初始库存：" << info.stock_quantity << '\n';
        confirm();
        const std::string id = inventory.add_part(info, tolerance, power, voltage);
        dirty = true;
        output << "建档成功：" << id << "  初始库存：" << info.stock_quantity << '\n';
    }

    void change_stock(const part& item, bool outbound) {
        const int before = item.stock_quantity;
        const auto* action = outbound ? "出库" : "入库";
        int quantity;
        for (;;) {
            quantity = read_number(outbound ? "出库数量：" : "入库数量：", 1, max_quantity);
            if (outbound && quantity > before) {
                output << "库存不足，缺 " << quantity - before << " 件\n";
            } else if (!outbound && quantity > max_quantity - before) {
                output << "入库后的库存超出整数上限，请重新输入\n";
            } else {
                break;
            }
        }
        const int after = outbound ? before - quantity : before + quantity;
        output << action << "预览：" << before << " -> " << after << '\n';
        confirm();
        if (outbound) {
            inventory.stock_out(item.part_id, quantity);
        } else {
            inventory.stock_in(item.part_id, quantity);
        }
        dirty = true;
        output << action << "成功，库存：" << after << '\n';
    }

    void browse_inventory() {
        const auto parts = inventory.get_parts();
        if (parts.empty()) {
            output << "当前库存为空\n";
            return;
        }
        output << "全部库存（" << parts.size() << " 项物料）\n";
        for (const part* item : parts) {
            output << item->part_id << "  " << display_name(item->name)
                   << "  规格值：" << display_name(item->value)
                   << "  当前库存：" << item->stock_quantity << '\n';
        }
        const std::string id = choose_part().part_id;
        manage_part(id);
    }

    void manage_part(const std::string& id) {
        for (;;) {
            const part& item = *inventory.find_part(id);
            output << "\n" << item.part_id << "  " << display_name(item.name)
                   << "  当前库存：" << item.stock_quantity << '\n'
                   << "1. 入库  2. 出库  3. 修改资料  4. 查看详情  5. 设置库存下限\n"
                   << "0. 返回主菜单\n";
            switch (read_number("请选择物料操作：", 0, 5)) {
            case 0: return;
            case 1: change_stock(item, false); break;
            case 2: change_stock(item, true); break;
            case 3: edit_part(item); break;
            case 4: output << item.format_details() << '\n'; break;
            case 5: set_min_stock(item); break;
            }
        }
    }

    void edit_part(const part& item) {
        using kind = stock_manage::part_kind;
        part draft = item;
        kind current_kind = kind::ordinary;
        std::string tolerance;
        std::string power;
        std::string voltage;
        if (const auto* resistor_item = dynamic_cast<const resistor*>(&item)) {
            current_kind = kind::resistor;
            tolerance = resistor_item->tolerance;
            power = resistor_item->power_watts;
        } else if (const auto* capacitor_item = dynamic_cast<const capacitor*>(&item)) {
            current_kind = kind::capacitor;
            tolerance = capacitor_item->tolerance;
            voltage = capacitor_item->voltage_rated;
        }

        struct edit_field {
            const char* label;
            std::string& value;
        };
        edit_field fields[] = {
            {"名称", draft.name}, {"分类", draft.category}, {"规格值", draft.value},
            {"立创元件名", draft.lcsc_part_name}, {"封装", draft.footprint},
            {"制造商", draft.manufacturer}, {"制造商料号", draft.manufacturer_part},
            {"供应商料号", draft.supplier_part}, {"货架号", draft.shelf_number},
            {"盒号", draft.box_number}, {"公差", tolerance},
            {current_kind == kind::resistor ? "额定功率" : "额定电压",
             current_kind == kind::resistor ? power : voltage}
        };
        const int field_count = current_kind == kind::ordinary ? 10 : 12;
        for (int index = 0; index < field_count; ++index) {
            output << index + 1 << ". " << fields[index].label << "  当前值："
                   << display_name(fields[index].value) << '\n';
        }
        output << "0. 返回物料菜单\n";
        const int choice = read_number("请选择要修改的字段：", 0, field_count);
        if (choice == 0) {
            return;
        }

        auto& field = fields[choice - 1];
        const std::string previous = field.value;
        field.value = choice == 1
            ? read_required("新名称：", true)
            : read_line("新值（回车清空）：");
        if (field.value == previous) {
            output << "物料资料未变化\n";
            return;
        }
        if (choice == 2) {
            const auto new_kind = stock_manage::classify_category(draft.category);
            if (new_kind != current_kind) {
                output << "修改分类将切换物料类型，并替换原类型的专用规格\n";
                if (new_kind != kind::ordinary) {
                    tolerance = read_line("新类型的公差（可空）：");
                }
                if (new_kind == kind::resistor) {
                    power = read_line("额定功率（可空）：");
                } else if (new_kind == kind::capacitor) {
                    voltage = read_line("额定电压（可空）：");
                }
            }
        }
        output << field.label << "：" << display_name(previous)
               << " -> " << display_name(field.value) << '\n';
        confirm();
        inventory.update_part(draft, tolerance, power, voltage);
        dirty = true;
        output << "物料资料已修改\n";
    }

    void show_bom_row(const stock_plan_item& item, std::size_t index) const {
        output << index + 1 << ". " << display_name(item.row.name)
               << "  供应商料号：" << display_name(item.row.supplier_part)
               << "  BOM 数量：" << item.row.quantity << '\n';
    }

    void choose_bom_target(stock_plan& plan, std::size_t index) {
        auto& item = plan.items[index];
        show_bom_row(item, index);
        const auto& supplier = item.row.supplier_part;
        if (!supplier.empty()) {
            for (const part* candidate : inventory.search_part(1, supplier)) {
                output << "候选：" << candidate->part_id << "  "
                       << display_name(candidate->name) << '\n';
            }
        }

        for (;;) {
            output << "1. 指定已有编号  2. 跳过本行  0. 取消整批\n";
            if (!plan.is_outbound) {
                output << "3. 新建物料\n";
            }
            switch (read_number("请选择此行的处理方式：", 0, plan.is_outbound ? 2 : 3)) {
            case 0:
                throw cancelled{};
            case 1:
                item.target_id = choose_part().part_id;
                item.create_new = false;
                item.skip = false;
                return;
            case 2:
                item.skip = true;
                item.create_new = false;
                item.target_id.clear();
                return;
            case 3: {
                const bool duplicate = !supplier.empty() &&
                    std::any_of(plan.items.begin(), plan.items.end(),
                                [&](const stock_plan_item& other) {
                        return &other != &item && other.create_new && !other.skip &&
                               other.row.supplier_part == supplier;
                    });
                if (duplicate) {
                    output << "同一供应商料号已有一行选择新建，请调整此行的处理方式\n";
                    break;
                }
                item.shelf_number = read_line("货架号（可空）：");
                item.box_number = read_line("盒号（可空）：");
                item.target_id.clear();
                item.create_new = true;
                item.skip = false;
                return;
            }
            }
        }
    }

    void show_skipped_rows(const stock_plan& plan) const {
        bool heading_shown = false;
        for (std::size_t index = 0; index < plan.items.size(); ++index) {
            if (plan.items[index].skip) {
                if (!heading_shown) {
                    output << "已跳过的 BOM 明细：\n";
                    heading_shown = true;
                }
                show_bom_row(plan.items[index], index);
            }
        }
    }

    void revise_outbound(stock_plan& plan) {
        output << "当前出库计划需要调整\n"
                  "1. 修改板数  2. 重新匹配或跳过指定行  0. 取消整批\n";
        const int choice = read_number("请选择：", 0, 2);
        if (choice == 0) {
            throw cancelled{};
        }
        if (choice == 1) {
            plan.board_count = read_number("装配板数：", 1, max_quantity);
            return;
        }
        for (std::size_t index = 0; index < plan.items.size(); ++index) {
            show_bom_row(plan.items[index], index);
        }
        const auto index = read_number("请输入 BOM 明细序号：",
                                       1, static_cast<int>(plan.items.size()));
        choose_bom_target(plan, static_cast<std::size_t>(index - 1));
    }

    void process_bom(bool outbound) {
        const auto* action = outbound ? "出库" : "入库";
        std::string path = read_required("BOM 文件路径：");
        if (path.size() >= 2 && path.front() == '"' && path.back() == '"') {
            path = path.substr(1, path.size() - 2);
        }
        const auto rows = read_bom(path);
        if (rows.empty()) {
            output << "BOM 没有物料明细\n";
            return;
        }
        stock_plan plan = outbound
            ? inventory.make_outbound_plan(rows, read_number("装配板数：", 1, max_quantity))
            : inventory.make_stock_plan(rows);
        for (std::size_t index = 0; index < plan.items.size(); ++index) {
            if (plan.items[index].target_id.empty()) {
                choose_bom_target(plan, index);
            }
        }

        for (;;) {
            show_skipped_rows(plan);
            std::vector<stock_preview> previews;
            if (outbound) {
                try {
                    previews = inventory - plan;
                } catch (const std::invalid_argument& error) {
                    output << "无法生成出库预览：" << error.what() << '\n';
                    revise_outbound(plan);
                    continue;
                } catch (const std::overflow_error& error) {
                    output << "无法生成出库预览：" << error.what() << '\n';
                    revise_outbound(plan);
                    continue;
                }
            } else {
                previews = inventory + plan;
            }
            if (previews.empty()) {
                output << "没有需要处理的 BOM 明细\n";
                return;
            }

            output << "BOM " << action << "预览";
            if (outbound) {
                output << "（装配 " << plan.board_count << " 块板）";
            }
            output << '\n';
            bool has_shortage = false;
            long long total = 0;
            for (const auto& preview : previews) {
                const auto* target = inventory.find_part(preview.item.target_id);
                output << (target ? target->part_id : "新建") << "  "
                       << display_name(target ? target->name : preview.item.row.name)
                       << "  原库存：" << preview.before_quantity
                       << "  本次" << action << "量：" << preview.quantity;
                if (preview.shortage_quantity > 0) {
                    output << "  预计库存：不足，缺 " << preview.shortage_quantity << " 件\n";
                    has_shortage = true;
                } else {
                    output << "  预计库存：" << preview.after_quantity << '\n';
                }
                total += preview.quantity;
            }
            if (has_shortage) {
                revise_outbound(plan);
                continue;
            }

            confirm();
            inventory.confirm_stock_plan(plan);
            dirty = true;
            output << "BOM " << action << "成功，共 " << previews.size()
                   << " 项物料，合计 " << total << " 件\n";
            return;
        }
    }

    void search_parts() {
        output << "1. 供应商料号（精确）  2. 名称  3. 规格值  4. 封装  5. 立创元件名\n";
        const int field = read_number("请选择查询字段：", 1, 5);
        const std::string keyword = read_required("请输入关键词：");
        const auto results = inventory.search_part(field, keyword);
        if (results.empty()) {
            output << "未找到符合条件的物料\n";
        }
        for (const part* result : results) {
            output << "库存编号：" << result->part_id << '\n'
                   << result->format_details() << '\n';
        }
    }

    void show_low_stock() const {
        const auto results = inventory.find_low_stock();
        if (results.empty()) {
            output << "暂无低库存物料\n";
        }
        for (const part* item : results) {
            output << item->part_id << "  " << display_name(item->name)
                   << "  当前库存：" << item->stock_quantity << "  下限：" << item->min_stock
                   << "  缺 " << item->min_stock - item->stock_quantity << " 件\n";
        }
    }

    void set_min_stock(const part& item) {
        output << "当前下限：" << item.min_stock << '\n';
        const int minimum = read_number("新下限：", 0, max_quantity);
        if (minimum == item.min_stock) {
            output << "库存下限未变化\n";
            return;
        }
        confirm();
        inventory.set_min_stock(item.part_id, minimum);
        dirty = true;
        output << "库存下限已设为 " << minimum << '\n';
    }

    void save() {
        archive.save_data(inventory);
        dirty = false;
        output << "数据已保存\n";
    }
};

} // namespace

int run_console_ui(stock_manage& inventory, const data_file& archive,
                   std::istream& input, std::ostream& output) {
    return console_ui(inventory, archive, input, output).run();
}
//----------ai_end----------
