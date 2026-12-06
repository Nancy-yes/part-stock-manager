//----------ai_begin----------
// AI 编写 BOM 文件读取接口
#ifndef BOM_READER_AI_H
#define BOM_READER_AI_H

#include "bom_row_ai.h"

#include <string>
#include <vector>

// 传入 UTF-8 文件路径，读取并校验嘉立创 BOM
std::vector<bom_row> read_bom(const std::string& path);

#endif
//----------ai_end----------
