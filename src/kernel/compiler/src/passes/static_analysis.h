#pragma once
#include "../frontend/ast.h"

namespace wlang {

// 静态分析：检测未使用的局部变量、不可达代码等，输出警告。
void staticAnalysis(Module& m);

} // namespace wlang