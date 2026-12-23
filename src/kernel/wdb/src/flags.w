// wdb/src/flags.w -- EFLAGS 标志位解析与打印
//
// 对标 CDB 的 rfl 命令：把 RFLAGS 按位展开成可读标志名。
// CF PF AF ZF SF TF IF DF OF 等。

import std.io;
import debugger;
import regs;

// 打印 RFLAGS 各标志位（对标 CDB 的 rfl）。
w64 flags_dump() {
    regs_update();
    w64 f = ctx_read_reg(REG_RFLAGS);

    print("eflags=0x");
    println(f);
    print("  ");

    // CF bit 0
    if ((f & 0x001) != 0) { print("CF "); }
    // PF bit 2
    if ((f & 0x004) != 0) { print("PF "); }
    // AF bit 4
    if ((f & 0x010) != 0) { print("AF "); }
    // ZF bit 6
    if ((f & 0x040) != 0) { print("ZF "); }
    // SF bit 7
    if ((f & 0x080) != 0) { print("SF "); }
    // TF bit 8
    if ((f & 0x100) != 0) { print("TF "); }
    // IF bit 9
    if ((f & 0x200) != 0) { print("IF "); }
    // DF bit 10
    if ((f & 0x400) != 0) { print("DF "); }
    // OF bit 11
    if ((f & 0x800) != 0) { print("OF "); }

    println("");
    return 0;
}

// 设置单个标志位（用于 rfl 修改场景，简化实现：直接整体写回）。
w64 flags_set(w64 new_flags) {
    regs_update();
    regs_set(REG_RFLAGS, new_flags);
    return 0;
}