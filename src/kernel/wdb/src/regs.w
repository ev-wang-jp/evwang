// wdb/src/regs.w -- 寄存器查看
//
// 通过 Windows Debug API (WaitForDebugEvent / GetThreadContext)
// 读取和修改目标线程的寄存器状态。

import std.io;

// Win64 上下文寄存器索引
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
w64 REG_EFLAGS = 17;

// 寄存器名表
w64 reg_values[18];

w64 regs_update() {
    // TODO: 调用 GetThreadContext 填充 reg_values[]
    return 0;
}

w64 print_reg(wstring name, w64 val) {
    print(name);
    print("=0x");
    print(val);
    print("  ");
    return 0;
}

w64 regs_dump() {
    regs_update();
    println("");
    print_reg("rax", reg_values[REG_RAX]);
    print_reg("rbx", reg_values[REG_RBX]);
    print_reg("rcx", reg_values[REG_RCX]);
    print_reg("rdx", reg_values[REG_RDX]);
    println("");
    print_reg("rsi", reg_values[REG_RSI]);
    print_reg("rdi", reg_values[REG_RDI]);
    print_reg("rbp", reg_values[REG_RBP]);
    print_reg("rsp", reg_values[REG_RSP]);
    println("");
    print_reg("r8 ", reg_values[REG_R8]);
    print_reg("r9 ", reg_values[REG_R9]);
    print_reg("r10", reg_values[REG_R10]);
    print_reg("r11", reg_values[REG_R11]);
    println("");
    print_reg("r12", reg_values[REG_R12]);
    print_reg("r13", reg_values[REG_R13]);
    print_reg("r14", reg_values[REG_R14]);
    print_reg("r15", reg_values[REG_R15]);
    println("");
    print_reg("rip", reg_values[REG_RIP]);
    print_reg("eflags", reg_values[REG_EFLAGS]);
    println("");
    return 0;
}

// 修改寄存器
w64 regs_set(w64 reg_idx, w64 val) {
    if (reg_idx >= 18) { return -1; }
    reg_values[reg_idx] = val;
    // TODO: 调用 SetThreadContext 写回
    return 0;
}