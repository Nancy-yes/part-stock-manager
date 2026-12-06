#ifndef BOM_READER_H
#define BOM_READER_H

#include "bom_row.h"

#include <string>
#include <vector>

// 传入 UTF-8 文件路径，读取并校验嘉立创 BOM
std::vector<bom_row> read_bom(const std::string& path);

#endif
