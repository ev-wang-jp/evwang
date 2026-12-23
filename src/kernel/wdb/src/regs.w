// wdb/src/regs.w -- 目标线程寄存器读写（平台无关标准快照）
//
// 18 个 w64 标准快照，shim 负责翻译 CONTEXT / user_regs_struct。
// 支持按名读写单个寄存器（r rax / r rax=1234）。

import std.io;
import debugger;

// ---- 标准寄存器快照槽位 ----
w64 REG_RAX = 0;
w64 REG_RBX = 1;
w64 REG_RCX = 2;
w64 REG_RDX = 3;
w64 REG_RSI = 4;
w64 REG_RDI = 5;
w64 REG_RBP = 6;
w64 REG_RSP = 7;
w64 REG_R8  = 8;
w64 REG_R9  = 9;
w64 REG_R10 = 10;
w64 REG_R11 = 11;
w64 REG_R12 = 12;
w64 REG_R13 = 13;
w64 REG_R14 = 14;
w64 REG_R15 = 15;
w64 REG_RIP = 16;
w64 REG_RFLAGS = 17;

w64 REG_SNAPSHOT_SIZE = 144;
w64 RFLAGS_TF = 0x100;

w64 ctx_buf[18];

// ---- 内部：从 CONTEXT 刷新 ----
w64 ctx_read_reg(w64 reg_idx) {
    if (reg_idx < 0 || reg_idx > REG_RFLAGS) { return 0; }
    return ctx_buf[reg_idx];
}

w64 ctx_write_reg(w64 reg_idx, w64 val) {
    if (reg_idx < 0 || reg_idx > REG_RFLAGS) { return -1; }
    ctx_buf[reg_idx] = val;
    return 0;
}

w64 regs_update() {
    dbg_get_context(dbg_thread_handle(), &ctx_buf, REG_SNAPSHOT_SIZE);
    return 0;
}

// ---- 寄存器名 → 索引 ----
w64 reg_index(wstring name) {
    if (name[0] == 0) { return -1; }
    if (name[0] == 'r' && name[1] == 'a' && name[2] == 'x' && name[3] == 0) { return REG_RAX; }
    if (name[0] == 'r' && name[1] == 'b' && name[2] == 'x' && name[3] == 0) { return REG_RBX; }
    if (name[0] == 'r' && name[1] == 'c' && name[2] == 'x' && name[3] == 0) { return REG_RCX; }
    if (name[0] == 'r' && name[1] == 'd' && name[2] == 'x' && name[3] == 0) { return REG_RDX; }
    if (name[0] == 'r' && name[1] == 's' && name[2] == 'i' && name[3] == 0) { return REG_RSI; }
    if (name[0] == 'r' && name[1] == 'd' && name[2] == 'i' && name[3] == 0) { return REG_RDI; }
    if (name[0] == 'r' && name[1] == 'b' && name[2] == 'p' && name[3] == 0) { return REG_RBP; }
    if (name[0] == 'r' && name[1] == 's' && name[2] == 'p' && name[3] == 0) { return REG_RSP; }
    if (name[0] == 'r' && name[1] == 'i' && name[2] == 'p' && name[3] == 0) { return REG_RIP; }
    if (name[0] == 'r' && name[1] == '8' && name[2] == 0) { return REG_R8; }
    if (name[0] == 'r' && name[1] == '9' && name[2] == 0) { return REG_R9; }
    if (name[0] == 'r' && name[1] == '1' && name[2] == '0' && name[3] == 0) { return REG_R10; }
    if (name[0] == 'r' && name[1] == '1' && name[2] == '1' && name[3] == 0) { return REG_R11; }
    if (name[0] == 'r' && name[1] == '1' && name[2] == '2' && name[3] == 0) { return REG_R12; }
    if (name[0] == 'r' && name[1] == '1' && name[2] == '3' && name[3] == 0) { return REG_R13; }
    if (name[0] == 'r' && name[1] == '1' && name[2] == '4' && name[3] == 0) { return REG_R14; }
    if (name[0] == 'r' && name[1] == '1' && name[2] == '5' && name[3] == 0) { return REG_R15; }
    if (name[0] == 'e' && name[1] == 'f' && name[2] == 'l' && name[3] == 'a' && name[4] == 'g' && name[5] == 's' && name[6] == 0) { return REG_RFLAGS; }
    return -1;
}

// ---- 打印单个寄存器 ----
w64 print_reg_val(w64 idx) {
    if (idx == REG_RAX) { print("rax"); }
    else if (idx == REG_RBX) { print("rbx"); }
    else if (idx == REG_RCX) { print("rcx"); }
    else if (idx == REG_RDX) { print("rdx"); }
    else if (idx == REG_RSI) { print("rsi"); }
    else if (idx == REG_RDI) { print("rdi"); }
    else if (idx == REG_RBP) { print("rbp"); }
    else if (idx == REG_RSP) { print("rsp"); }
    else if (idx == REG_R8) { print("r8 "); }
    else if (idx == REG_R9) { print("r9 "); }
    else if (idx == REG_R10) { print("r10"); }
    else if (idx == REG_R11) { print("r11"); }
    else if (idx == REG_R12) { print("r12"); }
    else if (idx == REG_R13) { print("r13"); }
    else if (idx == REG_R14) { print("r14"); }
    else if (idx == REG_R15) { print("r15"); }
    else if (idx == REG_RIP) { print("rip"); }
    else if (idx == REG_RFLAGS) { print("eflags"); }
    print("=0x");
    print(ctx_read_reg(idx));
    return 0;
}

// ---- 全 dump（对标 CDB 的 r 命令）----
w64 regs_dump() {
    regs_update();
    println("");
    print_reg_val(REG_RAX); print("  ");
    print_reg_val(REG_RBX); print("  ");
    print_reg_val(REG_RCX); print("  ");
    print_reg_val(REG_RDX); println("");
    print_reg_val(REG_RSI); print("  ");
    print_reg_val(REG_RDI); print("  ");
    print_reg_val(REG_RBP); print("  ");
    print_reg_val(REG_RSP); println("");
    print_reg_val(REG_R8); print("  ");
    print_reg_val(REG_R9); print("  ");
    print_reg_val(REG_R10); print("  ");
    print_reg_val(REG_R11); println("");
    print_reg_val(REG_R12); print("  ");
    print_reg_val(REG_R13); print("  ");
    print_reg_val(REG_R14); print("  ");
    print_reg_val(REG_R15); println("");
    print_reg_val(REG_RIP); print("  ");
    print_reg_val(REG_RFLAGS); println("");
    return 0;
}

// ---- 取当前 RIP ----
w64 regs_rip() {
    return ctx_read_reg(REG_RIP);
}

// ---- 设置 RIP 并写回 ----
w64 regs_set_rip(w64 val) {
    ctx_write_reg(REG_RIP, val);
    dbg_set_context(dbg_thread_handle(), &ctx_buf, REG_SNAPSHOT_SIZE);
    return 0;
}

// ---- 置单步标志 ----
w64 regs_set_trap() {
    ctx_write_reg(REG_RFLAGS, ctx_read_reg(REG_RFLAGS) | RFLAGS_TF);
    dbg_set_context(dbg_thread_handle(), &ctx_buf, REG_SNAPSHOT_SIZE);
    return 0;
}

// ---- 清单步标志 ----
w64 regs_clear_trap() {
    ctx_write_reg(REG_RFLAGS, ctx_read_reg(REG_RFLAGS) & ~RFLAGS_TF);
    dbg_set_context(dbg_thread_handle(), &ctx_buf, REG_SNAPSHOT_SIZE);
    return 0;
}

// ---- 修改任意寄存器并写回 ----
w64 regs_set(w64 reg_idx, w64 val) {
    ctx_write_reg(reg_idx, val);
    dbg_set_context(dbg_thread_handle(), &ctx_buf, REG_SNAPSHOT_SIZE);
    return 0;
}