#pragma once
#include "../frontend/ast.h"

namespace wlang {

// 泛型单态化：对所有调用点，若 callee 是泛型函数（typeParams 非空），
// 则按实参具体类型克隆一份函数体，重命名为 name@type@type...，
// 并把调用点 callee 指向克隆体。非泛型函数不受影响。
void monomorphize(Module& m);

} // namespace wlang