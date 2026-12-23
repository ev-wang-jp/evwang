#pragma once
#include "../frontend/ast.h"

namespace wlang {

// 常数折叠优化 pass：在 AST 上执行简单的编译期常数计算
// 例如：2 + 3 -> 5, 4 * 10 -> 40
void foldConstants(Module& m);

} // namespace wlang