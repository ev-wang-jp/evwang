#pragma once
#include "../frontend/ast.h"

namespace wlang {

// 循环不变量代码外提：将循环体内不依赖循环变量的表达式
// 提升到循环之前，避免重复计算。
void loopInvariantCodeMotion(Module& m);

} // namespace wlang