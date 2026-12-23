#pragma once
#include "../frontend/ast.h"

namespace wlang {

// 删除无副作用的表达式语句（纯计算但结果未被使用）
// 以及未被调用的非导出函数
void eliminateDeadCode(Module& m);

} // namespace wlang