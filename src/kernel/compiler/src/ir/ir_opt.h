#pragma once
#include "ir.h"

namespace wlang {

// ============================================================
// 基于 SSA IR 的优化 pass
// ============================================================

// 死指令消除：删除无副作用且结果未被使用的指令
void eliminateDeadInstructions(IRModule& mod);

// 常量折叠：在 IR 层面折叠常量运算
void foldConstantsSSA(IRModule& mod);

// 局部值编号：基本块内 CSE
void localValueNumbering(IRModule& mod);

// 运行所有 IR 优化 pass
void runIRPasses(IRModule& mod);

} // namespace wlang