#pragma once
#include "../frontend/ast.h"

namespace wlang {

// 删除死存储：变量被赋值后、被覆盖前从未被读取
void eliminateDeadStores(Module& m);

} // namespace wlang