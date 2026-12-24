#pragma once
#include "../../frontend/ast.h"
#include <string>

namespace wlang {

std::string genC(Module& m, std::string& err, bool safeMode);

} // namespace wlang