#pragma once
#include "../frontend/ast.h"

namespace wlang {

// AST 级函数内联：对函数体仅为单条 return 语句的小函数，
// 在调用点直接展开为表达式，消除 call/ret 开销。
void inlineFunctions(Module& m);

} // namespace wlang