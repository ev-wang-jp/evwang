// wdb/src/stack.w -- 调用栈回溯
//
// 对标 CDB 的栈命令族：
//   k   简洁回溯（返回地址符号化）
//   kb  带前 3 个栈参数
//   kp  带函数名 + 寄存器参数（x64: rcx/rdx/r8/r9）
//   kv  带帧指针 (rbp) 和返回地址
//
// 基于 RBP 帧链（适用于有帧指针的函数）：
//   [rbp]    = 上一层 rbp
//   [rbp+8]  = 返回地址

import std.io;
import debugger;
import regs;
import symbol;

// 从目标进程读 8 字节小端
w64 stack_read_q(w64 addr) {
    w64 got = 0;
    dbg_read_bytes(addr, &got, 8);
    return got;
}

// 对返回地址 addr 做符号化：找最接近 addr 且 <= addr 的符号，
// 命中则打印 "name+0xoff"；否则打印 "0xaddr"。
w64 stack_print_addr(w64 addr) {
    w64 i = 0;
    w64 best_idx = -1;
    w64 best_addr = 0;
    while (i < sym_count) {
        w64 sa = sym_addrs[i];
        if (sa <= addr) {
            if (best_idx == -1 || sa > best_addr) {
                best_idx = i;
                best_addr = sa;
            }
        }
        i = i + 1;
    }
    if (best_idx >= 0) {
        print(sym_names[best_idx]);
        w64 off = addr - best_addr;
        if (off != 0) {
            print("+0x");
            print(off);
        }
    } else {
        print("0x");
        print(addr);
    }
    return 0;
}

// 打印一个栈帧（mode: 0=k, 1=kb, 2=kp, 3=kv）
w64 stack_print_frame(w64 level, w64 rip, w64 rbp, w64 mode) {
    print("#");
    print(level);
    print("  ");

    // kv 模式：先打印 rbp
    if (mode == 3) {
        print("rbp=0x");
        print(rbp);
        print("  ");
    }

    stack_print_addr(rip);
    println("");

    // kb 模式：打印栈上前 3 个值
    if (mode == 1) {
        w64 rsp = stack_read_q(rbp + 0x10);
        print("           [rsp]    =0x");
        println(stack_read_q(rbp + 0x10));
        print("           [rsp+8]  =0x");
        println(stack_read_q(rbp + 0x18));
        print("           [rsp+10] =0x");
        println(stack_read_q(rbp + 0x20));
    }

    // kp 模式：打印寄存器参数（x64 Windows 调用约定）
    if (mode == 2) {
        print("           rcx=0x");
        print(ctx_read_reg(REG_RCX));
        print("  rdx=0x");
        print(ctx_read_reg(REG_RDX));
        print("  r8=0x");
        print(ctx_read_reg(REG_R8));
        print("  r9=0x");
        println(ctx_read_reg(REG_R9));
    }
    return 0;
}

// 栈回溯主入口。mode: 0=k, 1=kb, 2=kp, 3=kv。
w64 stack_walk_mode(w64 count, w64 mode) {
    regs_update();
    w64 rbp = ctx_read_reg(REG_RBP);
    w64 rip = ctx_read_reg(REG_RIP);
    w64 i = 0;

    println("");
    stack_print_frame(0, rip, rbp, mode);

    while (i < count) {
        if (rbp == 0) { break; }
        w64 ret = stack_read_q(rbp + 8);
        if (ret == 0) { break; }
        w64 next_rbp = stack_read_q(rbp);

        stack_print_frame(i + 1, ret, rbp, mode);

        rbp = next_rbp;
        if (rbp == 0) { break; }
        i = i + 1;
    }
    if (i == 0 && rbp == 0) { println("(no stack frames)"); }
    return 0;
}

// 简洁回溯（k）
w64 stack_walk(w64 count) {
    return stack_walk_mode(count, 0);
}