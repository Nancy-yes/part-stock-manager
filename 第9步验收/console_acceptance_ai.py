#----------ai_begin----------
# AI 编写控制台端到端验收，所有写入均在临时目录
import argparse
import csv
import shutil
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "project" / "data"
INVERTER = ROOT / "测试用bom" / "BOM_单相逆变器模块_单相逆变器_2026-12-06.csv"
HALF_BRIDGE = ROOT / "测试用bom" / "BOM_27寒训半桥板_半桥板_2026-12-06.csv"


def run_menu(exe, cwd, inputs, *expected, code=0):
    result = subprocess.run(
        [exe], cwd=cwd, input=("\n".join(map(str, inputs)) + "\n").encode("utf-8"),
        capture_output=True, timeout=20,
    )
    output = result.stdout.decode("utf-8")
    assert result.returncode == code, (result.returncode, output, result.stderr)
    for message in expected:
        assert message in output, (message, output)
    return output


def read_rows(path, encoding="utf-8-sig", delimiter=","):
    with path.open(encoding=encoding, newline="") as file:
        return list(csv.DictReader(file, delimiter=delimiter))


def snapshot(cwd):
    data = cwd / "data"
    return (read_rows(data / "parts.csv"), read_rows(data / "records.csv"))


def prepare(cwd, sample=False):
    data = cwd / "data"
    data.mkdir(parents=True)
    for name in ("parts.csv", "records.csv"):
        if sample:
            shutil.copyfile(DATA / name, data / name)
        else:
            header = (DATA / name).read_bytes().splitlines()[0]
            (data / name).write_bytes(header + b"\r\n")


def test_inverter(exe, cwd):
    prepare(cwd, sample=True)
    before_parts, before_records = snapshot(cwd)
    code = "STAGE9-R"
    add = [1, "验收电阻", 5, "电阻：贴片", "10 kΩ", "验收别名",
           "R0603", "", "", code, "A1", "B1", 8, "1%", "0.25 W", "y"]
    run_menu(exe, cwd, [*add, 0], "建档成功：P-19", "数据已保存")
    for field, keyword in enumerate((code, "验收电阻", "10 kΩ", "R0603", "验收别名"), start=1):
        run_menu(exe, cwd, [6, field, keyword, 0], "库存编号：P-19", "Name: 验收电阻")
    run_menu(exe, cwd, [2, "P-19", 2, "y", 3, "P-19", 1, "y", 7,
                        11, "P-19", 3, 9, "A2", "y", 0, 9, 10, 0],
             "入库成功，库存：7", "出库成功，库存：6", "下限：8  缺 2 件",
             "物料资料已修改", "数据已保存")
    edited_parts, edited_records = snapshot(cwd)
    resistor = edited_parts[-1]
    assert resistor["part_id"] == "P-19" and resistor["type"] == "resistor"
    assert resistor["shelf_number"] == "A2" and resistor["tolerance"] == "1%"
    assert resistor["power_watts"] == "0.25 W"
    assert edited_records[:len(before_records)] == before_records
    assert [(r["quantity"], r["direction"], r["source"]) for r in edited_records[len(before_records):]] == [
        ("5", "in", "manual"), ("2", "in", "manual"), ("1", "out", "manual")
    ]

    sample = read_rows(INVERTER, "utf-16", "\t")
    quantities = {item["Supplier Part"]: int(item["Quantity"]) for item in sample}
    assert len(quantities) == 18 and sum(quantities.values()) == 66
    bom = f'"{INVERTER}"'
    run_menu(exe, cwd, [4, bom, "y", 0], "BOM 入库成功，共 18 项物料，合计 66 件")
    inbound_parts, inbound_records = snapshot(cwd)
    assert len(inbound_records) - len(edited_records) == 18
    for before, after in zip(before_parts, inbound_parts):
        assert int(after["stock_quantity"]) == int(before["stock_quantity"]) + quantities[before["supplier_part"]]
    run_menu(exe, cwd, [5, bom, 1, "y", 0], "BOM 出库成功，共 18 项物料，合计 66 件")
    published_parts, published_records = snapshot(cwd)
    assert published_parts == edited_parts
    for direction, new_records in (("in", inbound_records[len(edited_records):]),
                                   ("out", published_records[len(inbound_records):])):
        assert len(new_records) == 18
        assert sum(int(row["quantity"]) for row in new_records) == 66
        assert all(row["source"] == "BOM" and row["direction"] == direction for row in new_records)
    run_menu(exe, cwd, [11, "P-19", 4, 0, 0], "Shelf Number: A2", "Power (Watts): 0.25 W")
    print("PASS 逆变器 18 项 / 66 件，五字段查询、低库存、单项和批量流水、存档重启")


def test_half_bridge(exe, cwd):
    prepare(cwd)
    original_rows = read_rows(HALF_BRIDGE, "utf-16", "\t")
    assert len(original_rows) == 26 and sum(int(item["Quantity"]) for item in original_rows) == 60
    create = [choice for _ in original_rows for choice in (3, "", "")]
    run_menu(exe, cwd, [4, HALF_BRIDGE, *create, "y", 0], "BOM 入库成功，共 26 项物料，合计 60 件")
    parts, records = snapshot(cwd)
    assert len(parts) == len(records) == 26
    for source, saved in zip(original_rows, parts):
        assert saved["name"] == source["Name"]
        assert saved["stock_quantity"] == source["Quantity"]
        assert saved["supplier_part"] == source["Supplier Part"]
    assert list(parts[0]) == list(read_rows(DATA / "parts.csv")[0])
    no_supplier = next(row["part_id"] for row in parts if not row["supplier_part"])
    capacitor = next(row for row in parts if row["supplier_part"] == "C85866")
    assert capacitor["type"] == "capacitor" and capacitor["voltage_rated"]
    run_menu(exe, cwd, [6, 1, "C85866", 0], f"Voltage Rated: {capacitor['voltage_rated']}")
    run_menu(exe, cwd, [5, HALF_BRIDGE, 1, 1, no_supplier, "y", 0],
             "BOM 出库成功，共 26 项物料，合计 60 件")
    parts, records = snapshot(cwd)
    assert all(row["stock_quantity"] == "0" for row in parts)
    assert sum(int(row["quantity"]) for row in records if row["direction"] == "out") == 60
    print("PASS 半桥板 26 项 / 60 件，中文路径、空料号手工匹配、电容规格保存与恢复")


def test_boundaries(exe, cwd):
    prepare(cwd)
    add = [1, "边界件", 9, "", "", "", "", "", "", "EDGE-9", "", "", "", "y"]
    run_menu(exe, cwd, [*add, 0], "建档成功：P-1")
    unchanged = snapshot(cwd)
    bom = cwd / "边界 BOM.csv"
    bom.write_text("Quantity\tSupplier Part\tName\tValue\n"
                   '2\tEDGE-9\t"行\t一"\t\n'
                   "3\tEDGE-9\t行二\t\n"
                   "1\tUNKNOWN\t待匹配\t\n", encoding="utf-8")
    output = run_menu(exe, cwd, [5, bom, 2, 2, 0, 0], "本次出库量：10", "缺 1 件", "已取消")
    assert "确认？" not in output and snapshot(cwd) == unchanged
    run_menu(exe, cwd, [5, bom, 2, 2, 1, 1, "n", 0], "预计库存：4", "已取消")
    assert snapshot(cwd) == unchanged
    empty = cwd / "空 BOM.csv"
    empty.write_text("Name\tQuantity\n", encoding="utf-8")
    invalid = cwd / "非法 BOM.csv"
    invalid.write_text("Name\tQuantity\n边界件\t2147483648\n", encoding="utf-8")
    missing_column = cwd / "缺列 BOM.csv"
    missing_column.write_text("Name\tValue\n边界件\tR\n", encoding="utf-8")
    run_menu(exe, cwd, ["x", 4, empty, 4, invalid, 4, missing_column,
                        2, "P-404", "P-1", "2.5", 2147483647, "/cancel", 0],
             "请输入 0 至 11 的整数", "BOM 没有物料明细", "positive integer within the int range",
             "missing required column(s): Quantity", "未找到编号 P-404", "入库后的库存超出整数上限")
    assert snapshot(cwd) == unchanged
    run_menu(exe, cwd, [5, bom, 2, 2, 1, 1, "y", 0], "BOM 出库成功，共 1 项物料，合计 5 件")
    assert snapshot(cwd)[0][0]["stock_quantity"] == "4"
    print("PASS 多行需求合计、缺 1 件、改板数、跳过与取消、非法数量及 BOM 字段边界")


def test_load_failure(exe, cwd):
    prepare(cwd)
    archive = cwd / "data" / "parts.csv"
    damaged = b"invalid header\r\n"
    archive.write_bytes(damaged)
    run_menu(exe, cwd, [0], "加载存档失败", "Unexpected CSV header", code=1)
    assert archive.read_bytes() == damaged
    archive.unlink()
    run_menu(exe, cwd, [0], "加载存档失败", "Cannot open archive", code=1)
    assert not archive.exists()
    print("PASS 坏档和缺档拒绝启动，保留原文件")


def main():
    parser = argparse.ArgumentParser(description="Run the console acceptance suite against temporary archives")
    parser.add_argument("exe", nargs="?", type=Path, default=ROOT / "project/build/part_stock_manager.exe")
    args = parser.parse_args()
    exe = args.exe.resolve()
    original = {path: path.read_bytes() for path in DATA.glob("*.csv")}
    try:
        with TemporaryDirectory(prefix="stock-console-acceptance-") as temp:
            workspace = Path(temp)
            test_inverter(exe, workspace / "逆变器")
            test_half_bridge(exe, workspace / "半桥板")
            test_boundaries(exe, workspace / "边界")
            test_load_failure(exe, workspace / "坏档")
    finally:
        assert all(path.read_bytes() == content for path, content in original.items())
    print("控制台验收通过，正式 CSV 未改动")


if __name__ == "__main__":
    main()
#----------ai_end----------
