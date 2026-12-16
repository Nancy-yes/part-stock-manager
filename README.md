# 元器件库管理系统

C++17 控制台程序，支持元器件建档、嘉立创 BOM 批量出入库、查询、低库存提醒和 CSV 存档。

## 运行 Windows 图形界面

图形版使用 Win32 Unicode API 和 Windows 公共控件，由 MinGW-w64 的 `g++` 和 `windres` 构建。运行时使用 Windows 系统组件。源文件位于 `project/src/gui/`，头文件位于 `project/include/gui/`。

在 VS Code 的「运行和调试」下拉菜单选择 **运行元器件库图形界面**，再按 **F5**。也可以从仓库根目录执行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File project/build_gui_ai.ps1
Set-Location project
.\build\part_stock_manager_gui.exe
```

其他 MinGW-w64 安装位置可通过脚本的 `-Compiler` 参数指定，VS Code 调试器路径可在 `.vscode/launch.json` 调整。Windows 上也可以双击 `project/build/` 中的任一程序，两者都会读取同级项目中的 `project/data/`。编辑同一份存档时，请使用一个版本。

库存页输入关键词即可过滤，双击物料可查看并复制完整资料。BOM 页先选出入库方向，再选择文件；匹配完明细后生成预览。遇到缺料可调整板数或处理指定行，重新生成预览后再确认。

批量入库时，可以点击「全选」，或按住 Ctrl/Shift 选择部分行，再点击「批量新建」。已有合并目标的行会先提示确认是否改为新建。处理完成后点击「生成预览」，再确认执行入库。

## 构建并运行

在 VS Code 中打开仓库根目录。默认构建任务使用 `C:\APP\mingw64\bin\g++.exe`，可在 `.vscode/tasks.json` 中按本机安装位置调整。按 **F5** 构建并启动菜单。

也可在仓库根目录打开 PowerShell，用已加入 PATH 的 MinGW g++ 构建。

```powershell
New-Item -ItemType Directory -Path project/build -Force | Out-Null
$sources = Get-ChildItem -LiteralPath project/src -Filter '*.cpp' -File |
    Select-Object -ExpandProperty FullName
g++ -std=c++17 -Wall -Wextra -Wpedantic -static -I project/include $sources -o project/build/part_stock_manager.exe
if ($LASTEXITCODE -ne 0) { throw '构建失败' }
Set-Location project
.\build\part_stock_manager.exe
```

程序优先读取当前工作目录的 `data/parts.csv` 和 `data/records.csv`。双击 `build/` 内的程序时，若 `build/` 下没有 `data/`，则读取上一级的 `data/`。选 `10` 保存，选 `0` 保存并退出。操作中可输入 `/cancel` 返回主菜单。

## 用存档副本演示

以下命令从仓库根目录运行，将正式存档复制到唯一的临时目录。

```powershell
$exe = (Resolve-Path -LiteralPath project/build/part_stock_manager.exe).Path
$bom = (Resolve-Path -LiteralPath '测试用bom/BOM_单相逆变器模块_单相逆变器_2026-12-06.csv').Path
$demo = Join-Path ([IO.Path]::GetTempPath()) ('part-stock-demo-' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $demo | Out-Null
Copy-Item -LiteralPath project/data -Destination $demo -Recurse
$bom
Push-Location $demo
try { & $exe } finally { Pop-Location }
```

1. 选 `1`，建档「演示电阻」，初始数量填 `5`，分类填 `电阻：贴片`，供应商料号填 `DEMO-R`，库存下限填 `8`。其他可选字段按回车跳过，输入 `y` 确认，并记下程序分配的库存编号。
2. 选 `11` 查看全部库存，输入该编号并选 `1` 入库 `2` 件，再选 `2` 出库 `1` 件。两次均输入 `y` 确认。返回主菜单后选 `6 → 1` 查询 `DEMO-R`，应显示库存 **6**。选 `7` 应显示低于下限 **2** 件。
3. 选 `4`，粘贴上面显示的逆变器 BOM 路径。初始样例存档可按料号匹配全部 **18** 项，预览总增量 **66** 件，输入 `y` 确认。再选 `5` 导入同一文件，装配板数填 `1`，确认后出库 **66** 件。
4. 选 `9` 查看手工和 BOM 出入库记录，再选 `0` 保存退出。使用同一个 `$demo` 和 `$exe` 重启后，查询 `DEMO-R`，核对库存 **6** 和已保存的记录。

## 运行验收

在仓库根目录运行下面的命令。第一条运行原有自测。第二条需要 Python 3.8 或更高版本，仅依赖标准库，自动在临时目录演练控制台菜单并核对存档和流水。

```powershell
.\project\build\part_stock_manager.exe --self-test
python '.\第9步验收\console_acceptance_ai.py'
```

验收结果、接口约定和 CSV 列说明见[第 9 步验收与交接](第9步验收/控制台验收与交接.md)。
