#include "dwarf.h"
#include <sstream>

namespace wlang {

// ============================================================
// DWARF 调试信息生成
// ============================================================

std::string DwarfGenerator::emitDebugLine() {
    std::ostringstream os;
    os << "=== .debug_line ===\n";
    os << "version: 4\n";
    os << "min_inst_length: 1\n";
    os << "default_is_stmt: 1\n";
    os << "line_base: -5\n";
    os << "line_range: 14\n";
    os << "opcode_base: 13\n\n";

    for (auto& fn : mod_.funcs) {
        if (fn.isExtern) continue;
        os << "file: " << fn.name << ".w\n";
        os << "  low_pc: 0x" << std::hex << fn.defLine << "\n";
        os << "  line " << std::dec << fn.defLine << ": " << fn.name << "\n";
    }
    return os.str();
}

std::string DwarfGenerator::emitDebugInfo() {
    std::ostringstream os;
    os << "=== .debug_info ===\n";
    os << "compilation_unit: wlang\n";
    os << "language: DW_LANG_WLANG\n\n";

    for (auto& fn : mod_.funcs) {
        os << "DW_TAG_subprogram\n";
        os << "  DW_AT_name: " << fn.name << "\n";
        os << "  DW_AT_type: " << fn.retType.name() << "\n";
        os << "  DW_AT_external: " << (fn.isExtern ? "true" : "false") << "\n";

        for (size_t i = 0; i < fn.paramTypes.size(); i++) {
            os << "  DW_TAG_formal_parameter\n";
            os << "    DW_AT_name: " << fn.paramNames[i] << "\n";
            os << "    DW_AT_type: " << fn.paramTypes[i].name() << "\n";
        }
        os << "\n";
    }
    return os.str();
}

std::string DwarfGenerator::emitAll() {
    return emitDebugInfo() + "\n" + emitDebugLine();
}

} // namespace wlang