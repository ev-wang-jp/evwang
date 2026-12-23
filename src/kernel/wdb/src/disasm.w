// wdb/src/disasm.w -- x86_64 反汇编器
//
// 支持前缀（REX/0x66）、ModRM 解码、call/jmp rel32 目标地址计算。
// 覆盖主流函数序言、调用、返回、算术、mov、lea 指令。

import std.io;
import std.str;
import debugger;

// ---- 工具：打印十六进制字节 ----
w64 hex_nibble(w64 n) {
    if (n < 10) { return '0' + n; }
    return 'a' + (n - 10);
}

w64 print_hbyte(w8 b) {
    print(hex_nibble((b >> 4) & 0xF));
    print(hex_nibble(b & 0xF));
    return 0;
}

// ---- 读 1/2/4 字节小端 ----
w64 read8(w64 addr) {
    return dbg_read_byte(addr);
}

w64 read16(w64 addr) {
    w64 lo = dbg_read_byte(addr);
    w64 hi = dbg_read_byte(addr + 1);
    return lo | (hi << 8);
}

w64 read32(w64 addr) {
    w64 b0 = dbg_read_byte(addr);
    w64 b1 = dbg_read_byte(addr + 1);
    w64 b2 = dbg_read_byte(addr + 2);
    w64 b3 = dbg_read_byte(addr + 3);
    return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
}

// ---- 寄存器名打印（reg_idx 0-15，由 reg_field + REX 扩展算出）----
w64 print_reg_name(w64 ri) {
    if (ri == 0) { print("rax"); return 0; }
    if (ri == 1) { print("rcx"); return 0; }
    if (ri == 2) { print("rdx"); return 0; }
    if (ri == 3) { print("rbx"); return 0; }
    if (ri == 4) { print("rsp"); return 0; }
    if (ri == 5) { print("rbp"); return 0; }
    if (ri == 6) { print("rsi"); return 0; }
    if (ri == 7) { print("rdi"); return 0; }
    if (ri == 8) { print("r8"); return 0; }
    if (ri == 9) { print("r9"); return 0; }
    if (ri == 10) { print("r10"); return 0; }
    if (ri == 11) { print("r11"); return 0; }
    if (ri == 12) { print("r12"); return 0; }
    if (ri == 13) { print("r13"); return 0; }
    if (ri == 14) { print("r14"); return 0; }
    if (ri == 15) { print("r15"); return 0; }
    print("?");
    return 0;
}

// ---- 解码 ModRM，打印操作数，返回额外字节数（ModRM+SIB+disp）----
// addr: ModRM 字节所在地址
// rex: REX 前缀（0 表示无）
// reg_ri: 指令里 reg 字段对应的寄存器索引（已含 REX.R 扩展）
// is_store: 1 = r/m 是目的（mov r/m, r），0 = r 是目的（mov r, r/m）
w64 decode_modrm(w64 addr, w64 rex, w64 reg_ri, w64 is_store) {
    w8 modrm = dbg_read_byte(addr);
    w64 mod = (modrm >> 6) & 3;
    w64 reg = (modrm >> 3) & 7;
    w64 rm = modrm & 7;
    w64 extra = 1;   // ModRM 本身占 1 字节

    // rm 索引（含 REX.B 扩展）
    w64 rm_ri = rm;
    if ((rex & 1) == 1) { rm_ri = rm + 8; }

    // reg 索引（含 REX.R 扩展，由调用方传入 reg_ri）
    // 但如果调用方没传，这里用 reg + (rex>>2)*8
    if (reg_ri == -1) {
        reg_ri = reg;
        if ((rex & 4) == 4) { reg_ri = reg + 8; }
    }

    // 决定操作数顺序
    if (is_store == 1) {
        // 目的是 r/m，源是 reg
        // 打印 [r/m], reg
    } else {
        // 目的是 reg，源是 r/m
    }

    // 解析 r/m 操作数
    if (mod == 3) {
        // 寄存器直接
        if (is_store == 1) {
            print_reg_name(rm_ri);
            print(", ");
            print_reg_name(reg_ri);
        } else {
            print_reg_name(reg_ri);
            print(", ");
            print_reg_name(rm_ri);
        }
    } else if (mod == 0 && rm == 5) {
        // [rip + disp32]
        w64 disp = read32(addr + 1);
        // 符号扩展 32->64
        if (disp & 0x80000000) { disp = disp | 0xFFFFFFFF00000000; }
        w64 eff = (addr + 1 + 4) + disp;   // rip = 指令下一字节地址
        extra = 5;  // ModRM + disp32
        if (is_store == 1) {
            print("[rip+0x"); print(disp); print("]");
            print(" -> "); print("0x"); print(eff);
            print(", ");
            print_reg_name(reg_ri);
        } else {
            print_reg_name(reg_ri);
            print(", [rip+0x"); print(disp); print("]");
            print(" = "); print("0x"); print(eff);
        }
    } else if (rm == 4) {
        // SIB 字节存在（简化处理）
        w8 sib = dbg_read_byte(addr + 1);
        extra = 2;
        w64 base = sib & 7;
        if ((rex & 1) == 1) { base = base + 8; }
        print("[");
        print_reg_name(base);
        // disp
        if (mod == 0) {
            // mod=0 base=5 时是 [disp32]
            w64 disp = read32(addr + 2);
            extra = 6;
            print("+0x"); print(disp);
        } else if (mod == 1) {
            w8 disp = dbg_read_byte(addr + 2);
            extra = 3;
            if (disp >= 0x80) { disp = disp | 0xFFFFFFFFFFFFFF00; }
            print("+0x"); print(disp);
        } else {
            w64 disp = read32(addr + 2);
            extra = 6;
            print("+0x"); print(disp);
        }
        print("]");
        if (is_store == 0) {
            print(", ");
        } else {
            print(", ");
            print_reg_name(reg_ri);
        }
    } else {
        // [base + disp]
        print("[");
        print_reg_name(rm_ri);
        if (mod == 1) {
            w8 disp = dbg_read_byte(addr + 1);
            extra = 2;
            if (disp >= 0x80) { disp = disp | 0xFFFFFFFFFFFFFF00; }
            if (disp != 0) {
                print("+0x"); print(disp);
            }
        } else if (mod == 2) {
            w64 disp = read32(addr + 1);
            extra = 5;
            print("+0x"); print(disp);
        }
        print("]");
        if (is_store == 0) {
            // 目的是 reg
            print(", ");
        } else {
            print(", ");
            print_reg_name(reg_ri);
        }
    }

    return extra;
}

// ---- 反汇编单条指令，返回指令长度 ----
w64 disasm_one(w64 addr) {
    w64 pc = addr;
    w8 b0 = dbg_read_byte(pc);

    // 打印地址
    print("0x");
    print(pc);
    print("  ");

    w64 rex = 0;

    // 跳过 0x66 操作数前缀（简化：直接当前缀）
    if (b0 == 0x66) {
        print_hbyte(b0); print(" ");
        pc = pc + 1;
        b0 = dbg_read_byte(pc);
    }

    // REX 前缀 0x40-0x4F
    if (b0 >= 0x40 && b0 <= 0x4F) {
        rex = b0;
        print_hbyte(b0); print(" ");
        pc = pc + 1;
        b0 = dbg_read_byte(pc);
    }

    // 打印操作码字节
    print_hbyte(b0);
    print("  ");

    w64 rex_w = (rex >> 3) & 1;

    // ---- 无 ModRM 指令 ----
    if (b0 == 0xCC) { println("int3"); return (pc - addr) + 1; }
    if (b0 == 0xC3) { println("ret"); return (pc - addr) + 1; }
    if (b0 == 0xC9) { println("leave"); return (pc - addr) + 1; }
    if (b0 == 0x90) { println("nop"); return (pc - addr) + 1; }
    if (b0 == 0xC3) { println("ret"); return (pc - addr) + 1; }

    // ret imm16
    if (b0 == 0xC2) {
        w64 imm = read16(pc + 1);
        print("ret 0x"); println(imm);
        return (pc - addr) + 3;
    }

    // push r64 (0x50+r)
    if (b0 >= 0x50 && b0 <= 0x57) {
        w64 ri = b0 - 0x50;
        if ((rex & 1) == 1) { ri = ri + 8; }
        print("push "); print_reg_name(ri); println("");
        return (pc - addr) + 1;
    }
    // pop r64 (0x58+r)
    if (b0 >= 0x58 && b0 <= 0x5F) {
        w64 ri = b0 - 0x58;
        if ((rex & 1) == 1) { ri = ri + 8; }
        print("pop "); print_reg_name(ri); println("");
        return (pc - addr) + 1;
    }

    // call rel32 (0xE8)
    if (b0 == 0xE8) {
        w64 rel = read32(pc + 1);
        if (rel & 0x80000000) { rel = rel | 0xFFFFFFFF00000000; }
        w64 tgt = pc + 5 + rel;
        print("call 0x"); println(tgt);
        return (pc - addr) + 5;
    }

    // jmp rel32 (0xE9)
    if (b0 == 0xE9) {
        w64 rel = read32(pc + 1);
        if (rel & 0x80000000) { rel = rel | 0xFFFFFFFF00000000; }
        w64 tgt = pc + 5 + rel;
        print("jmp 0x"); println(tgt);
        return (pc - addr) + 5;
    }

    // jmp rel8 (0xEB)
    if (b0 == 0xEB) {
        w64 rel = dbg_read_byte(pc + 1);
        if (rel & 0x80) { rel = rel | 0xFFFFFFFFFFFFFF00; }
        w64 tgt = pc + 2 + rel;
        print("jmp 0x"); println(tgt);
        return (pc - addr) + 2;
    }

    // 条件跳转 rel8 (0x70-0x7F)
    if (b0 >= 0x70 && b0 <= 0x7F) {
        w64 rel = dbg_read_byte(pc + 1);
        if (rel & 0x80) { rel = rel | 0xFFFFFFFFFFFFFF00; }
        w64 tgt = pc + 2 + rel;
        w64 cc = b0 - 0x70;
        print("j");
        if (cc == 0) { print("o"); }
        if (cc == 1) { print("no"); }
        if (cc == 2) { print("b"); }
        if (cc == 3) { print("ae"); }
        if (cc == 4) { print("e"); }
        if (cc == 5) { print("ne"); }
        if (cc == 6) { print("be"); }
        if (cc == 7) { print("a"); }
        if (cc == 8) { print("s"); }
        if (cc == 9) { print("ns"); }
        if (cc == 10) { print("l"); }
        if (cc == 11) { print("ge"); }
        if (cc == 12) { print("le"); }
        if (cc == 13) { print("g"); }
        print(" 0x"); println(tgt);
        return (pc - addr) + 2;
    }

    // ---- 带 ModRM 的指令 ----
    // mov r, r/m (0x8B)：目的是 reg，源是 r/m
    if (b0 == 0x8B) {
        print("mov ");
        w64 extra = decode_modrm(pc + 1, rex, -1, 0);
        println("");
        return (pc - addr) + 1 + extra;
    }

    // mov r/m, r (0x89)：目的是 r/m，源是 reg
    if (b0 == 0x89) {
        print("mov ");
        w64 extra = decode_modrm(pc + 1, rex, -1, 1);
        println("");
        return (pc - addr) + 1 + extra;
    }

    // lea r, m (0x8D)
    if (b0 == 0x8D) {
        print("lea ");
        w64 extra = decode_modrm(pc + 1, rex, -1, 0);
        println("");
        return (pc - addr) + 1 + extra;
    }

    // add r/m, r (0x01)
    if (b0 == 0x01) {
        print("add ");
        w64 extra = decode_modrm(pc + 1, rex, -1, 1);
        println("");
        return (pc - addr) + 1 + extra;
    }

    // sub r/m, r (0x29)
    if (b0 == 0x29) {
        print("sub ");
        w64 extra = decode_modrm(pc + 1, rex, -1, 1);
        println("");
        return (pc - addr) + 1 + extra;
    }

    // xor r/m, r (0x31)
    if (b0 == 0x31) {
        print("xor ");
        w64 extra = decode_modrm(pc + 1, rex, -1, 1);
        println("");
        return (pc - addr) + 1 + extra;
    }

    // cmp r/m, r (0x39)
    if (b0 == 0x39) {
        print("cmp ");
        w64 extra = decode_modrm(pc + 1, rex, -1, 1);
        println("");
        return (pc - addr) + 1 + extra;
    }

    // test r/m, r (0x85)
    if (b0 == 0x85) {
        print("test ");
        w64 extra = decode_modrm(pc + 1, rex, -1, 1);
        println("");
        return (pc - addr) + 1 + extra;
    }

    // arith r/m, imm8 (0x83)
    if (b0 == 0x83) {
        w8 modrm = dbg_read_byte(pc + 1);
        w64 sub = (modrm >> 3) & 7;
        w64 extra = 1;
        w8 imm = dbg_read_byte(pc + 2);
        extra = 2;
        // mod=1 时 disp8
        w64 mod = (modrm >> 6) & 3;
        if (mod == 1) { extra = 3; }
        else if (mod == 2) { extra = 6; }
        if (mod == 0 && (modrm & 7) == 5) { extra = 6; }

        if (sub == 0) { print("add "); }
        else if (sub == 1) { print("or "); }
        else if (sub == 2) { print("adc "); }
        else if (sub == 3) { print("sbb "); }
        else if (sub == 4) { print("and "); }
        else if (sub == 5) { print("sub "); }
        else if (sub == 6) { print("xor "); }
        else { print("cmp "); }

        // 打印 r/m 操作数（简化）
        w64 rm = modrm & 7;
        w64 rm_ri = rm;
        if ((rex & 1) == 1) { rm_ri = rm + 8; }
        if (mod == 3) {
            print_reg_name(rm_ri);
        } else {
            print("[");
            print_reg_name(rm_ri);
            print("]");
        }
        print(", 0x");
        println(imm);
        return (pc - addr) + 1 + extra;
    }

    // FF /2 = call r/m, /4 = jmp r/m, /0 inc, /1 dec
    if (b0 == 0xFF) {
        w8 modrm = dbg_read_byte(pc + 1);
        w64 sub = (modrm >> 3) & 7;
        w64 extra = 1;
        w64 mod = (modrm >> 6) & 3;
        w64 rm = modrm & 7;
        if (mod == 1) { extra = 2; }
        else if (mod == 2) { extra = 5; }
        if (mod == 0 && rm == 5) { extra = 5; }

        if (sub == 2) { print("call "); }
        else if (sub == 4) { print("jmp "); }
        else if (sub == 0) { print("inc "); }
        else if (sub == 1) { print("dec "); }
        else { print("ff/"); print(sub); print(" "); }

        w64 rm_ri = rm;
        if ((rex & 1) == 1) { rm_ri = rm + 8; }
        if (mod == 3) {
            print_reg_name(rm_ri);
        } else if (mod == 0 && rm == 5) {
            w64 disp = read32(pc + 2);
            if (disp & 0x80000000) { disp = disp | 0xFFFFFFFF00000000; }
            w64 eff = (pc + 2 + 4) + disp;
            print("[rip+0x"); print(disp); print("] = 0x"); print(eff);
        } else {
            print("[");
            print_reg_name(rm_ri);
            if (mod == 1) {
                w8 d8 = dbg_read_byte(pc + 2);
                if (d8 >= 0x80) { d8 = d8 | 0xFFFFFFFFFFFFFF00; }
                print("+0x"); print(d8);
            } else if (mod == 2) {
                w64 d32 = read32(pc + 2);
                print("+0x"); print(d32);
            }
            print("]");
        }
        println("");
        return (pc - addr) + 1 + extra;
    }

    // 未知指令
    print("db 0x");
    print_hbyte(b0);
    println("  ; ???");
    return (pc - addr) + 1;
}

// 从 addr 反汇编 count 条指令。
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

// ---- ub: 反汇编 addr 之前的 count 条指令 ----
// x86 变长指令，无法精确倒推。简化策略：从 addr 往前扫 64 字节，
// 尝试不同起始偏移，找到能连续反汇编到 addr 的那个对齐点。
w64 disasm_backward(w64 addr, w64 count) {
    w64 window = 64;
    w64 start = addr - window;
    w64 best_off = 0;

    // 尝试每个起始偏移，看从该点反汇编能否恰好落在 addr
    w64 off = 0;
    while (off < window) {
        w64 pc = start + off;
        w64 sum = 0;
        w64 steps = 0;
        // 最多尝试反汇编 20 条
        while (steps < 20) {
            w64 adv = disasm_one_len(pc);
            if (adv == 0) { break; }
            sum = sum + adv;
            pc = pc + adv;
            if (start + off + sum == addr) {
                best_off = off;
                break;
            }
            if (start + off + sum > addr) { break; }
            steps = steps + 1;
        }
        if (start + off + sum == addr) { break; }
        off = off + 1;
    }

    // 从 best_off 处开始反汇编 count 条
    println("(disassembling backward, alignment approximate)");
    disasm(start + best_off, count + 1);
    return 0;
}

// 仅计算单条指令长度（不打印），供 ub 扫描对齐用。
w64 disasm_one_len(w64 addr) {
    w64 pc = addr;
    w8 b0 = dbg_read_byte(pc);

    // 前缀
    if (b0 == 0x66) { pc = pc + 1; b0 = dbg_read_byte(pc); }
    if (b0 >= 0x40 && b0 <= 0x4F) { pc = pc + 1; b0 = dbg_read_byte(pc); }

    // 无操作数指令
    if (b0 == 0xCC) { return (pc - addr) + 1; }
    if (b0 == 0xC3) { return (pc - addr) + 1; }
    if (b0 == 0xC9) { return (pc - addr) + 1; }
    if (b0 == 0x90) { return (pc - addr) + 1; }
    if (b0 == 0xC2) { return (pc - addr) + 3; }

    // push/pop r
    if (b0 >= 0x50 && b0 <= 0x57) { return (pc - addr) + 1; }
    if (b0 >= 0x58 && b0 <= 0x5F) { return (pc - addr) + 1; }

    // call/jmp rel32
    if (b0 == 0xE8 || b0 == 0xE9) { return (pc - addr) + 5; }
    // jmp rel8
    if (b0 == 0xEB) { return (pc - addr) + 2; }
    // 条件跳转 rel8
    if (b0 >= 0x70 && b0 <= 0x7F) { return (pc - addr) + 2; }

    // ModRM 指令：0x8B/0x89/0x8D/0x01/0x29/0x31/0x39/0x85
    if (b0 == 0x8B || b0 == 0x89 || b0 == 0x8D || b0 == 0x01
        || b0 == 0x29 || b0 == 0x31 || b0 == 0x39 || b0 == 0x85) {
        return (pc - addr) + modrm_len(pc + 1);
    }

    // 0x83 / 0xFF
    if (b0 == 0x83) { return (pc - addr) + 3; }
    if (b0 == 0xFF) { return (pc - addr) + modrm_len(pc + 1); }

    // 默认 1 字节
    return (pc - addr) + 1;
}

// 计算 ModRM 占用总长度（ModRM + SIB + disp）
w64 modrm_len(w64 addr) {
    w8 modrm = dbg_read_byte(addr);
    w64 mod = (modrm >> 6) & 3;
    w64 rm = modrm & 7;
    w64 extra = 1;

    if (mod == 3) { return extra; }
    if (mod == 0 && rm == 5) { return extra + 4; }  // [rip+disp32]
    if (rm == 4) {
        // SIB
        extra = extra + 1;
        if (mod == 1) { return extra + 1; }
        if (mod == 2) { return extra + 4; }
        return extra + 4;
    }
    if (mod == 1) { return extra + 1; }  // disp8
    if (mod == 2) { return extra + 4; }  // disp32
    return extra;
}

// ---- uf: 反汇编从 addr 开始的整个函数 ----
// 连续反汇编，直到遇到 ret（0xC3/0xC2）或超过 max_insns 条。
w64 disasm_function(w64 addr, w64 max_insns) {
    w64 pc = addr;
    w64 count = 0;
    while (count < max_insns) {
        w8 b0 = dbg_read_byte(pc);
        // 跳过前缀
        if (b0 == 0x66 || (b0 >= 0x40 && b0 <= 0x4F)) {
            pc = pc + 1;
            b0 = dbg_read_byte(pc);
        }
        w64 adv = disasm_one(pc);
        count = count + 1;
        // ret / ret imm16 结束
        if (b0 == 0xC3 || b0 == 0xC2) { break; }
        pc = pc + adv;
    }
    return 0;
}