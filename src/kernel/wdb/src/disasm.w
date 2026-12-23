// wdb/src/disasm.w -- 反汇编器
//
// 简化版 x86_64 反汇编：逐字节读取，识别常见指令前缀和操作码。
// 完整反汇编需要操作码表（后续迭代实现）。

import std.io;

// 字节转 hex 字符
w64 hex_char(w64 nibble) {
    if (nibble < 10) { return '0' + nibble; }
    return 'a' + (nibble - 10);
}

w64 print_byte_hex(w8 b) {
    print(hex_char((b >> 4) & 0xF));
    print(hex_char(b & 0xF));
    return 0;
}

// 打印单条指令的原始字节
w64 print_raw_bytes(w64 addr, w64 len) {
    w64 i = 0;
    while (i < len) {
        // TODO: 从目标进程内存读取字节
        w8 b = 0; // mem_read_byte(addr + i)
        print_byte_hex(b);
        print(" ");
        i = i + 1;
    }
    return 0;
}

// 识别常见操作码并输出助记符
w64 disasm_one(w64 addr) {
    // TODO: 读取指令首字节
    w8 opcode = 0; // mem_read_byte(addr)

    print("0x");
    print(addr);
    print("  ");

    if (opcode == 0xCC) { println("int3"); return 1; }
    if (opcode == 0xC3) { println("ret"); return 1; }
    if (opcode == 0xC9) { println("leave"); return 1; }
    if (opcode == 0x90) { println("nop"); return 1; }
    if (opcode == 0x55) { println("push rbp"); return 1; }
    if (opcode == 0x5D) { println("pop rbp"); return 1; }

    // 0xE8 = call rel32
    if (opcode == 0xE8) {
        println("call <rel32>");
        return 5;
    }

    // 0xE9 = jmp rel32
    if (opcode == 0xE9) {
        println("jmp <rel32>");
        return 5;
    }

    // 0xEB = jmp rel8
    if (opcode == 0xEB) {
        println("jmp <rel8>");
        return 2;
    }

    // 0x8B = mov r64, r/m64
    if (opcode == 0x8B) {
        println("mov r64, r/m64");
        return 3;
    }

    // 0x89 = mov r/m64, r64
    if (opcode == 0x89) {
        println("mov r/m64, r64");
        return 3;
    }

    // 0x48/0x49 = REX.W 前缀
    if (opcode == 0x48 || opcode == 0x49) {
        print("REX.W ");
        // TODO: 递归反汇编下一字节
        return 1;
    }

    print("db 0x");
    print_byte_hex(opcode);
    println("  ; unknown");
    return 1;
}

// 反汇编 count 条指令
w64 disasm(w64 addr, w64 count) {
    w64 i = 0;
    w64 pc = addr;
    while (i < count) {
        w64 adv = disasm_one(pc);
        pc = pc + adv;
        i = i + 1;
    }
    return 0;
}