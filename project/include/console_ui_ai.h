//----------ai_begin----------
// AI 编写控制台菜单入口
#ifndef CONSOLE_UI_AI_H
#define CONSOLE_UI_AI_H

#include <iosfwd>

class stock_manage;
class data_file;

int run_console_ui(stock_manage& inventory, const data_file& archive,
                   std::istream& input, std::ostream& output);

#endif
//----------ai_end----------
