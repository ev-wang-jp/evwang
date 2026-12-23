#pragma once
#include "../frontend/ast.h"

namespace wlang {

// 公共子表达式消除（CSE）pass
// 在每个基本块内追踪已计算的纯表达式（Bin/Index），
// 如果同一表达式再次出现且操作数未被修改，则复用之前的结果。
void eliminateCommonSubexpressions(Module& m);

} // namespace wlang