#----------ai_begin----------
# AI 使用 MinGW-w64 独立构建 Windows 图形程序
param(
    [string]$Compiler = 'C:\APP\mingw64\bin\g++.exe',
    [string]$OutputPath = (Join-Path $PSScriptRoot 'build/part_stock_manager_gui.exe')
)

$ErrorActionPreference = 'Stop'
$compilerPath = (Get-Command $Compiler -CommandType Application).Source
$windres = Join-Path (Split-Path -Parent $compilerPath) 'windres.exe'
$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputPath)
$include = Join-Path $PSScriptRoot 'include'
$source = Join-Path $PSScriptRoot 'src'
$gui = Join-Path $source 'gui'
$resource = Join-Path ([IO.Path]::GetTempPath()) ('stock-gui-' + [guid]::NewGuid() + '.o')
$common = @('part.cpp', 'resistor.cpp', 'capacitor.cpp', 'stock_manage.cpp',
            'stock_batch.cpp', 'bom_reader_ai.cpp', 'data_file.cpp')
$commonSources = $common | ForEach-Object { Join-Path $source $_ }
$guiSources = Get-ChildItem -LiteralPath $gui -Filter '*.cpp' -File | Select-Object -ExpandProperty FullName

New-Item -ItemType Directory -Path (Split-Path -Parent $outputPath) -Force | Out-Null
try {
    Push-Location -LiteralPath $gui
    try {
        & $windres -i 'stock_gui_ai.rc' -o $resource -O coff
        if ($LASTEXITCODE -ne 0) { throw 'Failed to compile the Windows manifest resource' }
    } finally {
        Pop-Location
    }
    & $compilerPath -std=c++17 -g -Wall -Wextra -Wpedantic -static -municode -mwindows -I $include $commonSources $guiSources $resource -o $outputPath -lcomctl32 -lcomdlg32 -lgdi32
    if ($LASTEXITCODE -ne 0) { throw 'Failed to build the graphical application' }
    Write-Output $outputPath
} finally {
    if (Test-Path -LiteralPath $resource) {
        Remove-Item -LiteralPath $resource
    }
}
#----------ai_end----------
