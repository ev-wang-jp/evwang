#pragma once
#include "ir.h"
#include <string>

namespace wlang {

// ============================================================
// DWARF 调试信息生成器
//
// 输出标准 DWARF .debug_info / .debug_line 段
// 替代现有简单的 .sym/.line/.meta 格式
// ============================================================

class DwarfGenerator {
public:
    explicit DwarfGenerator(const IRModule& mod) : mod_(mod) {}

    // 生成 .debug_line 段（行号程序）
    std::string emitDebugLine();

    // 生成 .debug_info 段（类型/函数信息）
    std::string emitDebugInfo();

    // 生成完整 DWARF 数据
    std::string emitAll();

private:
    const IRModule& mod_;
};

} // namespace wlang