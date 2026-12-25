// wdb/src/main.w -- W Debugger 主入口
//
// 用法：
//   wdb <program.exe>          启动调试
//   wdb -attach <pid>          附加到运行中进程（待 shim 支持）
//
// 命令（对标 CDB）：
//   bp <expr>        设断点（支持符号名/寄存器/hex）
//   bd <idx>         禁用断点
//   bc <idx>         清除断点
//   bl               列断点
//   u <expr> [n]     反汇编 n 条（默认 10）
//   r                dump 全部寄存器
//   r <reg>          读单个寄存器
//   r <reg>=<val>    写寄存器
//   db/dw/dd/dq <expr> [len]   dump 内存
//   da <expr>                   dump ASCII 字符串
//   eb/ew/ed/eq <expr> <val>    写内存
//   g                运行到下个断点
//   g <expr>         运行到指定地址
//   t                单步（step into）
//   p                单步越过（step over，跳过 call）
//   gu               步出当前函数（step out）
//   k                调用栈回溯
//   x <pat>          查找符号
//   lm               列出模块/符号数
//   sym <name> <addr>  手动注册符号
//   q                退出
//   <空回车>          重复上一条命令

import std.io;
import std.str;
import std.os;
import debugger;
import breakpoint;
import mem;
import regs;
import disasm;
import symbol;
import expr;
import stack;
import flags;

// ---- 前向声明 ----
w64 dispatch(wstring line);
w64 run();
w64 run_to(w64 target_addr);
w64 step();
w64 step_over();
w64 step_out();
w64 quit();

// ---- 上一条命令（空回车重复）----
w8 last_line[256];
w64 has_last = 0;

// ---- 目标可执行路径（启动时记录，供 .reload 重新加载符号用）----
w8 g_target_exe[512];
w64 g_has_target = 0;

// ---- 工具：取第 n 个空格分隔的参数 ----
// line 已被 split 处理过，parts 指向各 token。
wstring parts_buf[16];

// ---- 命令实现 ----

// bp <expr>
w64 cmd_bp(wstring arg) {
    if (arg[0] == 0) { println("usage: bp <expr>"); return -1; }

    // 纯十进制数字（无 0x / 字母）视为源码行号，查行号表
    w64 is_line = 1;
    w64 k = 0;
    while (arg[k] != 0) {
        if (arg[k] == 'x' || arg[k] == 'X') { is_line = 0; break; }
        if (arg[k] < '0' || arg[k] > '9') { is_line = 0; break; }
        k = k + 1;
    }

    w64 addr = 0;
    if (is_line == 1) {
        w32 srcline = parseInt(arg);
        addr = line_to_va(srcline);
        if (addr == -1) {
            print("wdb: no code at source line ");
            println(arg);
            return -1;
        }
        print("wdb: breakpoint at source line ");
        print(srcline);
        print(" -> 0x");
        println(addr);
    } else {
        addr = eval_expr(arg);
        if (addr == -1) { println("wdb: cannot resolve expression"); return -1; }
    }

    w64 idx = bp_set(addr);
    if (idx < 0) { println("wdb: breakpoint table full"); return -1; }
    print("wdb: breakpoint ");
    print(idx);
    print(" set at 0x");
    println(addr);
    return 0;
}

// bd <idx>  禁用
w64 cmd_bd(wstring arg) {
    w64 idx = parse_number(arg);
    w64 r = bp_disable(idx);
    if (r < 0) { println("wdb: invalid breakpoint index"); return -1; }
    print("wdb: breakpoint ");
    print(idx);
    println(" disabled");
    return 0;
}

// bc <idx>  清除（同 CDB 的 bc）
w64 cmd_bc(wstring arg) {
    w64 idx = parse_number(arg);
    w64 r = bp_clear(idx);
    if (r < 0) { println("wdb: invalid breakpoint index"); return -1; }
    print("wdb: breakpoint ");
    print(idx);
    println(" cleared");
    return 0;
}

// bl
w64 cmd_bl() {
    bp_list();
    return 0;
}

// u <expr> [n]
w64 cmd_u(wstring arg1, wstring arg2) {
    if (arg1[0] == 0) {
        // 无参数：从当前 RIP 反汇编
        regs_update();
        w64 rip = ctx_read_reg(REG_RIP);
        disasm(rip, 10);
        return 0;
    }
    w64 addr = eval_expr(arg1);
    if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    w64 count = 10;
    if (arg2[0] != 0) { count = parse_number(arg2); }
    if (count <= 0) { count = 10; }
    disasm(addr, count);
    return 0;
}

// r [reg] [reg=val]
w64 cmd_r(wstring arg) {
    if (arg[0] == 0) {
        regs_dump();
        return 0;
    }
    // 查找 '=' 分隔读写
    w64 i = 0;
    w64 eq_pos = -1;
    while (arg[i] != 0) {
        if (arg[i] == '=') { eq_pos = i; break; }
        i = i + 1;
    }
    if (eq_pos == -1) {
        // 读单个寄存器
        w64 ri = reg_index(arg);
        if (ri < 0) { println("wdb: unknown register"); return -1; }
        regs_update();
        print_reg_val(ri);
        println("");
        return 0;
    }
    // 写寄存器：arg = "reg=val"
    w8 name_buf[32];
    w64 j = 0;
    while (j < eq_pos) {
        name_buf[j] = arg[j];
        j = j + 1;
    }
    name_buf[j] = 0;
    w64 ri = reg_index(name_buf);
    if (ri < 0) { println("wdb: unknown register"); return -1; }
    wstring val_str = arg + eq_pos + 1;
    w64 val = eval_expr(val_str);
    if (val == -1) { println("wdb: cannot parse value"); return -1; }
    regs_update();
    regs_set(ri, val);
    print_reg_val(ri);
    println("");
    return 0;
}

// db/dw/dd/dq <expr> [len]
w64 cmd_db(wstring arg1, wstring arg2, w64 width) {
    if (arg1[0] == 0) { println("usage: db <expr> [len]"); return -1; }
    w64 addr = eval_expr(arg1);
    if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    w64 len = 64;
    if (arg2[0] != 0) {
        // 支持 L 前缀
        w64 off = 0;
        if (arg2[0] == 'L' || arg2[0] == 'l') { off = 1; }
        len = parse_number(arg2 + off);
        if (len <= 0) { len = 64; }
    }
    if (width == 1) { mem_read(addr, len); }
    else if (width == 2) { mem_dump_words(addr, len / 2); }
    else if (width == 4) { mem_dump_dwords(addr, len / 4); }
    else if (width == 8) { mem_dump_qwords(addr, len / 8); }
    return 0;
}

// da <expr>
w64 cmd_da(wstring arg) {
    if (arg[0] == 0) { println("usage: da <expr>"); return -1; }
    w64 addr = eval_expr(arg);
    if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    mem_dump_ascii(addr);
    return 0;
}

// eb/ew/ed/eq <expr> <val>
w64 cmd_eb(wstring arg1, wstring arg2, w64 width) {
    if (arg1[0] == 0 || arg2[0] == 0) { println("usage: eb <expr> <val>"); return -1; }
    w64 addr = eval_expr(arg1);
    if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    w64 val = eval_expr(arg2);
    if (val == -1) { println("wdb: cannot parse value"); return -1; }
    if (width == 1) { mem_write(addr, val & 0xFF); }
    else if (width == 2) { mem_write_word(addr, val); }
    else if (width == 4) { mem_write_dword(addr, val); }
    else if (width == 8) { mem_write_qword(addr, val); }
    print("wdb: wrote 0x");
    print(val);
    print(" to 0x");
    println(addr);
    return 0;
}

// g [expr]
w64 cmd_g(wstring arg) {
    if (arg[0] == 0) {
        run();
        return 0;
    }
    w64 addr = eval_expr(arg);
    if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    run_to(addr);
    return 0;
}

// t
w64 cmd_t() {
    step();
    return 0;
}

// p
w64 cmd_p() {
    step_over();
    return 0;
}

// gu
w64 cmd_gu() {
    step_out();
    return 0;
}

// k
w64 cmd_k() {
    stack_walk(20);
    return 0;
}

// x <pat>
w64 cmd_x(wstring arg) {
    if (arg[0] == 0) { arg = "*"; }
    sym_list(arg);
    return 0;
}

// lm
w64 cmd_lm() {
    print("wdb: ");
    print(sym_total());
    println(" symbols loaded");
    sym_list("*");
    return 0;
}

// sym <name> <addr>
w64 cmd_sym(wstring arg1, wstring arg2) {
    if (arg1[0] == 0 || arg2[0] == 0) { println("usage: sym <name> <addr>"); return -1; }
    w64 addr = parse_number(arg2);
    w64 idx = sym_add(arg1, addr);
    if (idx < 0) { println("wdb: symbol table full"); return -1; }
    print("wdb: symbol ");
    print(arg1);
    print(" = 0x");
    println(addr);
    return 0;
}

// ---- 新增 CDB 命令实现 ----

// ? <expr>  求值并打印表达式结果
w64 cmd_question(wstring arg) {
    if (arg[0] == 0) { println("usage: ? <expr>"); return -1; }
    w64 v = eval_expr(arg);
    if (v == -1) { println("wdb: cannot evaluate expression"); return -1; }
    print("Evaluate expression: ");
    println(arg);
    print(" = 0x");
    print(v);
    print(" (");
    print(v);
    println(")");
    return 0;
}

// du <expr>  Unicode (UTF-16LE) 字符串 dump
w64 cmd_du(wstring arg) {
    if (arg[0] == 0) { println("usage: du <expr>"); return -1; }
    w64 addr = eval_expr(arg);
    if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    mem_dump_unicode(addr);
    return 0;
}

// ub <expr> [n]  反汇编地址之前的指令
w64 cmd_ub(wstring arg1, wstring arg2) {
    w64 addr = 0;
    if (arg1[0] == 0) {
        regs_update();
        addr = ctx_read_reg(REG_RIP);
    } else {
        addr = eval_expr(arg1);
        if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    }
    w64 count = 5;
    if (arg2[0] != 0) { count = parse_number(arg2); }
    disasm_backward(addr, count);
    return 0;
}

// uf <expr>  反汇编整个函数
w64 cmd_uf(wstring arg) {
    w64 addr = 0;
    if (arg[0] == 0) {
        regs_update();
        addr = ctx_read_reg(REG_RIP);
    } else {
        addr = eval_expr(arg);
        if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    }
    disasm_function(addr, 200);
    return 0;
}

// kb / kp / kv  栈回溯变体
w64 cmd_kb() { stack_walk_mode(20, 1); return 0; }
w64 cmd_kp() { stack_walk_mode(20, 2); return 0; }
w64 cmd_kv() { stack_walk_mode(20, 3); return 0; }

// rfl  显示标志位
w64 cmd_rfl() { flags_dump(); return 0; }

// be <idx>  启用断点
w64 cmd_be(wstring arg) {
    w64 idx = parse_number(arg);
    w64 r = bp_enable(idx);
    if (r < 0) { println("wdb: invalid breakpoint index"); return -1; }
    print("wdb: breakpoint ");
    print(idx);
    println(" enabled");
    return 0;
}

// bc *  清除所有断点
w64 cmd_bc_all() {
    bp_clear_all();
    return 0;
}

// bm <pattern>  按符号模式设断点（遍历符号表，对每个匹配符号设断点）
w64 cmd_bm(wstring pattern) {
    if (pattern[0] == 0) { println("usage: bm <pattern>"); return -1; }
    w64 i = 0;
    w64 n = 0;
    while (i < sym_count) {
        if (sym_match(sym_names[i], pattern) == 1) {
            w64 addr = sym_addrs[i];
            w64 idx = bp_set(addr);
            if (idx >= 0) {
                print("wdb: bp ");
                print(idx);
                print(" at ");
                print(sym_names[i]);
                print(" = 0x");
                println(addr);
                n = n + 1;
            }
        }
        i = i + 1;
    }
    if (n == 0) { println("wdb: no symbols matched pattern"); }
    return 0;
}

// gc  条件继续（简化为普通 continue）
w64 cmd_gc() {
    println("wdb: continuing (gc)");
    run();
    return 0;
}

// .echo <text>  回显文本
w64 cmd_echo(wstring arg) {
    println(arg);
    return 0;
}

// .cls  清屏
w64 cmd_cls() {
    print("\x1b[2J\x1b[H");
    return 0;
}

// .reload  重新加载目标的 .sym / .line 符号表
w64 cmd_reload() {
    if (g_has_target == 0) {
        println("wdb: no target loaded (usage: wdb <program.exe>)");
        return -1;
    }
    sym_clear();
    line_count = 0;

    w8 sym_path[512];
    w8 line_path[512];
    strcpy(sym_path, g_target_exe);
    strcat(sym_path, ".sym");
    strcpy(line_path, g_target_exe);
    strcat(line_path, ".line");

    w64 nsym = sym_load_sym_file(sym_path);
    w64 nline = sym_load_line_file(line_path);

    print("wdb: reload complete: ");
    print(nsym);
    print(" symbols, ");
    print(nline);
    println(" line records");
    return 0;
}

// ~  列线程（框架）
w64 cmd_threads() {
    println("wdb: thread list (shim-dependent, framework only)");
    print("wdb: current tid = ");
    println(g_dwThreadId);
    return 0;
}

// |  列进程（框架）
w64 cmd_procs() {
    println("wdb: process list (single-target debugger)");
    print("wdb: current pid = ");
    println(g_dwProcessId);
    return 0;
}

// !dr  调试寄存器（框架：硬件断点依赖 shim 的 GetThreadContext/SetThreadContext）
w64 cmd_dr() {
    println("wdb: debug registers (hardware breakpoints, shim-dependent)");
    println("wdb: DR0-DR3 / DR6 / DR7 require platform-specific context access");
    return 0;
}

// qd  分离并退出（框架：简化为普通退出）
w64 cmd_qd() {
    println("wdb: detaching and quitting (framework)");
    dbg_stop();
    return 1;
}

// eb/ew/ed/eq 多值写入：从 arg1 开始的所有后续 token 都作为值依次写入。
// width: 1=byte, 2=word, 4=dword, 8=qword。ntok 是 token 总数。
w64 cmd_eb_multi(wstring addr_str, w64 width, w64 ntok) {
    if (addr_str[0] == 0) {
        println("usage: e<b/w/d/q> <addr> <val> [<val>...]");
        return -1;
    }
    w64 addr = eval_expr(addr_str);
    if (addr == -1) { println("wdb: cannot resolve address"); return -1; }
    if (ntok < 3) { println("wdb: no value specified"); return -1; }

    w64 i = 2;
    while (i < ntok) {
        w64 val = parse_number(parts_buf[i]);
        if (width == 1) { mem_write(addr, val); }
        else if (width == 2) { mem_write_word(addr, val); }
        else if (width == 4) { mem_write_dword(addr, val); }
        else { mem_write_qword(addr, val); }
        addr = addr + width;
        i = i + 1;
    }
    return 0;
}

// ---- 运行控制 ----

// 等待一次调试事件
w64 wait_once(w64 out_ev_code, w64 out_exc_code, w64 out_exc_addr) {
    w64 exc_code = 0;
    w64 exc_addr = 0;
    w64 ev = dbg_poll(&exc_code, &exc_addr);
    *out_ev_code = ev;
    *out_exc_code = exc_code;
    *out_exc_addr = exc_addr;
    return ev;
}

// 处理断点命中：恢复原字节、回退 RIP、单步越过、重插 INT3，然后停住。
w64 handle_bp_hit(w64 bp_idx, w64 bp_addr_val) {
    // RIP 当前指向 INT3 之后，回退到断点地址
    regs_set_rip(bp_addr_val);
    // 恢复原字节，让原指令可执行
    bp_restore_byte(bp_idx);
    // 置单步标志
    regs_set_trap();
    // 继续执行（将执行原指令，然后触发 SINGLE_STEP）
    dbg_resume(DBK_CONTINUE);

    // 等待单步事件
    w64 ev = 0;
    w64 exc = 0;
    w64 addr_v = 0;
    while (1) {
        ev = wait_once(&ev, &exc, &addr_v);
        if (ev == 0 || ev == DBK_EVENT_EXIT_PROCESS) {
            println("wdb: target exited during single-step");
            return 0;
        }
        if (ev == DBK_EVENT_EXCEPTION && exc == EXC_SINGLE_STEP) {
            // 单步完成，重新写入 INT3
            bp_reinsert(bp_idx);
            // 关键：不 resume，停住报告命中
            break;
        }
        // 其他异常：直接继续
        dbg_resume(DBK_CONTINUE);
    }

    // 停住，报告命中
    print("wdb: breakpoint ");
    print(bp_idx);
    print(" hit at 0x");
    println(bp_addr_val);
    regs_dump();
    return 0;
}

// 处理异常事件（非断点）
w64 handle_exception(w64 exc, w64 addr_v) {
    print("wdb: exception ");
    print(exc);
    print(" at 0x");
    println(addr_v);
    regs_dump();
    return 0;
}

// g — 运行到下一个断点或异常。停在断点/异常处返回。
w64 run() {
    w64 ev = 0;
    w64 exc = 0;
    w64 addr_v = 0;

    while (1) {
        ev = wait_once(&ev, &exc, &addr_v);
        if (ev == 0) {
            println("wdb: target exited");
            return 0;
        }

        if (ev == DBK_EVENT_EXIT_PROCESS) {
            println("wdb: target process exited");
            return 0;
        }

        if (ev == DBK_EVENT_EXCEPTION) {
            if (exc == EXC_BREAKPOINT) {
                // INT3 命中后 RIP 指向 INT3 之后
                w64 rip = regs_rip() - 1;
                w64 hit = bp_check_hit(rip);
                if (hit >= 0) {
                    handle_bp_hit(hit, rip);
                    return 0;
                }
                // 系统初始断点（首次启动），直接继续
                println("wdb: initial system breakpoint");
                dbg_resume(DBK_CONTINUE);
                continue;
            }

            if (exc == EXC_SINGLE_STEP) {
                // 单步完成（非我们的断点流程），停住
                println("wdb: single step");
                regs_dump();
                return 0;
            }

            // 其他异常
            handle_exception(exc, addr_v);
            return 0;
        }

        // 其他事件（加载模块等）直接继续
        dbg_resume(DBK_CONTINUE);
    }
    return 0;
}

// g <addr> — 运行到指定地址（临时断点），命中后清除。
w64 run_to(w64 target_addr) {
    // 在目标地址设临时断点
    w64 idx = bp_set(target_addr);
    if (idx < 0) {
        println("wdb: cannot set temporary breakpoint");
        return -1;
    }
    print("wdb: running to 0x");
    println(target_addr);
    run();
    // 清除临时断点
    bp_clear(idx);
    return 0;
}

// t — 单步一条指令，停住（不自动继续）。
w64 step() {
    regs_set_trap();
    dbg_resume(DBK_CONTINUE);

    w64 ev = 0;
    w64 exc = 0;
    w64 addr_v = 0;
    while (1) {
        ev = wait_once(&ev, &exc, &addr_v);
        if (ev == 0 || ev == DBK_EVENT_EXIT_PROCESS) {
            println("wdb: target exited");
            return 0;
        }
        if (ev == DBK_EVENT_EXCEPTION && exc == EXC_SINGLE_STEP) {
            // 关键：单步完停住，不 resume
            regs_dump();
            return 0;
        }
        if (ev == DBK_EVENT_EXCEPTION && exc == EXC_BREAKPOINT) {
            // 命中断点
            w64 rip = regs_rip() - 1;
            w64 hit = bp_check_hit(rip);
            if (hit >= 0) {
                handle_bp_hit(hit, rip);
                return 0;
            }
            dbg_resume(DBK_CONTINUE);
            continue;
        }
        if (ev == DBK_EVENT_EXCEPTION) {
            handle_exception(exc, addr_v);
            return 0;
        }
        dbg_resume(DBK_CONTINUE);
    }
    return 0;
}

// p — 单步越过（step over）：如果当前是 call，在返回地址设临时断点并 continue；否则普通单步。
w64 step_over() {
    regs_update();
    w64 rip = ctx_read_reg(REG_RIP);
    w8 op = dbg_read_byte(rip);

    // 跳过 REX 前缀
    w64 pc = rip;
    if (op >= 0x40 && op <= 0x4F) {
        pc = pc + 1;
        op = dbg_read_byte(pc);
    }

    // call rel32 (0xE8)：在 rip+5 设临时断点
    if (op == 0xE8) {
        w64 ret_addr = pc + 5;
        w64 idx = bp_set(ret_addr);
        if (idx < 0) {
            // 设不了就退化为单步
            step();
            return 0;
        }
        print("wdb: step over call, running to 0x");
        println(ret_addr);
        run();
        bp_clear(idx);
        return 0;
    }

    // 其他指令：普通单步
    step();
    return 0;
}

// gu — 步出当前函数：在 [rbp+8] 返回地址设临时断点并 continue。
w64 step_out() {
    regs_update();
    w64 rbp = ctx_read_reg(REG_RBP);
    if (rbp == 0) {
        println("wdb: no frame pointer");
        return -1;
    }
    w64 ret_addr = 0;
    dbg_read_bytes(rbp + 8, &ret_addr, 8);
    if (ret_addr == 0) {
        println("wdb: cannot read return address");
        return -1;
    }
    w64 idx = bp_set(ret_addr);
    if (idx < 0) {
        println("wdb: cannot set step-out breakpoint");
        return -1;
    }
    print("wdb: stepping out to 0x");
    println(ret_addr);
    run();
    bp_clear(idx);
    return 0;
}

// q — 退出
w64 quit() {
    println("wdb: quitting");
    dbg_stop();
    return 0;
}

// ---- 命令分派 ----
w64 print_prompt() {
    print("wdb> ");
    return 0;
}

// 把 line 按空格分割到 parts_buf，返回 token 数。
w64 tokenize(wstring line) {
    w64 n = 0;
    w64 i = 0;
    w64 start = 0;
    while (n < 15) {
        // 跳过空格
        while (line[i] == ' ') { i = i + 1; }
        if (line[i] == 0) { break; }
        start = i;
        while (line[i] != 0 && line[i] != ' ') { i = i + 1; }
        if (line[i] == ' ') {
            line[i] = 0;
            i = i + 1;
        }
        parts_buf[n] = line + start;
        n = n + 1;
    }
    return n;
}

w64 dispatch(wstring line) {
    // 处理 ; 命令分隔符：拆分多条命令依次执行
    w64 k = 0;
    while (line[k] != 0) {
        if (line[k] == ';') {
            line[k] = 0;
            w64 r = dispatch(line);
            line[k] = ';';
            if (r != 0) { return r; }
            return dispatch(&line[k + 1]);
        }
        k = k + 1;
    }

    w64 ntok = tokenize(line);
    if (ntok == 0) {
        // 空行：重复上一条
        if (has_last == 1) {
            println("(repeat last command)");
            return dispatch(last_line);
        }
        return 0;
    }

    wstring cmd = parts_buf[0];
    wstring arg1 = "";
    wstring arg2 = "";
    if (ntok >= 2) { arg1 = parts_buf[1]; }
    if (ntok >= 3) { arg2 = parts_buf[2]; }

    // 记忆上一条（排除 q）
    if (!(cmd[0] == 'q' && cmd[1] == 0)) {
        w64 j = 0;
        while (line[j] != 0) {
            last_line[j] = line[j];
            j = j + 1;
        }
        last_line[j] = 0;
        has_last = 1;
    }

    // ---- 命令分派（长命令优先，避免被短前缀截断）----

    // 断点命令族
    if (cmd[0] == 'b' && cmd[1] == 'p' && cmd[2] == 0) { return cmd_bp(arg1); }
    if (cmd[0] == 'b' && cmd[1] == 'd' && cmd[2] == 0) { return cmd_bd(arg1); }
    if (cmd[0] == 'b' && cmd[1] == 'c' && cmd[2] == 0) {
        if (arg1[0] == '*') { return cmd_bc_all(); }
        return cmd_bc(arg1);
    }
    if (cmd[0] == 'b' && cmd[1] == 'e' && cmd[2] == 0) { return cmd_be(arg1); }
    if (cmd[0] == 'b' && cmd[1] == 'm' && cmd[2] == 0) { return cmd_bm(arg1); }
    if (cmd[0] == 'b' && cmd[1] == 'l' && cmd[2] == 0) { return cmd_bl(); }

    // 反汇编命令族（ub/uf 优先于 u）
    if (cmd[0] == 'u' && cmd[1] == 'b' && cmd[2] == 0) { return cmd_ub(arg1, arg2); }
    if (cmd[0] == 'u' && cmd[1] == 'f' && cmd[2] == 0) { return cmd_uf(arg1); }
    if (cmd[0] == 'u' && cmd[1] == 0) { return cmd_u(arg1, arg2); }

    // 寄存器命令族（rfl 优先于 r）
    if (cmd[0] == 'r' && cmd[1] == 'f' && cmd[2] == 'l' && cmd[3] == 0) { return cmd_rfl(); }
    if (cmd[0] == 'r' && cmd[1] == 0) { return cmd_r(arg1); }

    // 内存查看命令族
    if (cmd[0] == 'd' && cmd[1] == 'b' && cmd[2] == 0) { return cmd_db(arg1, arg2, 1); }
    if (cmd[0] == 'd' && cmd[1] == 'w' && cmd[2] == 0) { return cmd_db(arg1, arg2, 2); }
    if (cmd[0] == 'd' && cmd[1] == 'd' && cmd[2] == 0) { return cmd_db(arg1, arg2, 4); }
    if (cmd[0] == 'd' && cmd[1] == 'q' && cmd[2] == 0) { return cmd_db(arg1, arg2, 8); }
    if (cmd[0] == 'd' && cmd[1] == 'a' && cmd[2] == 0) { return cmd_da(arg1); }
    if (cmd[0] == 'd' && cmd[1] == 'u' && cmd[2] == 0) { return cmd_du(arg1); }

    // 内存写入命令族（多值写入）
    if (cmd[0] == 'e' && cmd[1] == 'b' && cmd[2] == 0) { return cmd_eb_multi(arg1, 1, ntok); }
    if (cmd[0] == 'e' && cmd[1] == 'w' && cmd[2] == 0) { return cmd_eb_multi(arg1, 2, ntok); }
    if (cmd[0] == 'e' && cmd[1] == 'd' && cmd[2] == 0) { return cmd_eb_multi(arg1, 4, ntok); }
    if (cmd[0] == 'e' && cmd[1] == 'q' && cmd[2] == 0) { return cmd_eb_multi(arg1, 8, ntok); }

    // 运行控制命令族（gc/gu 优先于 g）
    if (cmd[0] == 'g' && cmd[1] == 'c' && cmd[2] == 0) { return cmd_gc(); }
    if (cmd[0] == 'g' && cmd[1] == 'u' && cmd[2] == 0) { return cmd_gu(); }
    if (cmd[0] == 'g' && cmd[1] == 0) { return cmd_g(arg1); }
    if (cmd[0] == 't' && cmd[1] == 0) { return cmd_t(); }
    if (cmd[0] == 'p' && cmd[1] == 0) { return cmd_p(); }

    // 栈回溯命令族（kb/kp/kv 优先于 k）
    if (cmd[0] == 'k' && cmd[1] == 'b' && cmd[2] == 0) { return cmd_kb(); }
    if (cmd[0] == 'k' && cmd[1] == 'p' && cmd[2] == 0) { return cmd_kp(); }
    if (cmd[0] == 'k' && cmd[1] == 'v' && cmd[2] == 0) { return cmd_kv(); }
    if (cmd[0] == 'k' && cmd[1] == 0) { return cmd_k(); }

    // 符号命令
    if (cmd[0] == 'x' && cmd[1] == 0) { return cmd_x(arg1); }
    if (cmd[0] == 'l' && cmd[1] == 'm' && cmd[2] == 0) { return cmd_lm(); }
    if (cmd[0] == 's' && cmd[1] == 'y' && cmd[2] == 'm' && cmd[3] == 0) { return cmd_sym(arg1, arg2); }

    // 表达式求值
    if (cmd[0] == '?' && cmd[1] == 0) { return cmd_question(arg1); }

    // 退出（qd 优先于 q）
    if (cmd[0] == 'q' && cmd[1] == 'd' && cmd[2] == 0) { return cmd_qd(); }
    if (cmd[0] == 'q' && cmd[1] == 0) { quit(); return 1; }

    // 元命令（.echo / .cls / .reload）
    if (cmd[0] == '.' && cmd[1] == 'e' && cmd[2] == 'c' && cmd[3] == 'h' && cmd[4] == 'o' && cmd[5] == 0) {
        return cmd_echo(arg1);
    }
    if (cmd[0] == '.' && cmd[1] == 'c' && cmd[2] == 'l' && cmd[3] == 's' && cmd[4] == 0) {
        return cmd_cls();
    }
    if (cmd[0] == '.' && cmd[1] == 'r' && cmd[2] == 'e' && cmd[3] == 'l'
        && cmd[4] == 'o' && cmd[5] == 'a' && cmd[6] == 'd' && cmd[7] == 0) {
        return cmd_reload();
    }

    // 特殊字符命令
    if (cmd[0] == '~' && cmd[1] == 0) { return cmd_threads(); }
    if (cmd[0] == '|' && cmd[1] == 0) { return cmd_procs(); }
    if (cmd[0] == '!' && cmd[1] == 'd' && cmd[2] == 'r' && cmd[3] == 0) { return cmd_dr(); }

    println("unknown command: ");
    println(cmd);
    return 0;
}

// ---- 入口 ----
w32 main() {
    println("wdb -- W Language Debugger");
    println("(c) 2026 WOS Project");
    println("");

    if (argc() > 1) {
        wstring target = argv(1);
        print("wdb: launching target: ");
        println(target);
        dbg_start(target);

        // 记录目标路径，供 .reload 重新加载
        strcpy(g_target_exe, target);
        g_has_target = 1;

        // 自动加载编译器 -g 产出的 .sym / .line（与 target 同路径，后缀拼接）
        w8 sym_path[512];
        w8 line_path[512];
        strcpy(sym_path, target);
        strcat(sym_path, ".sym");
        strcpy(line_path, target);
        strcat(line_path, ".line");

        w64 nsym = sym_load_sym_file(sym_path);
        print("wdb: loaded ");
        print(nsym);
        println(" function symbols");

        w64 nline = sym_load_line_file(line_path);
        print("wdb: loaded ");
        print(nline);
        println(" line records");
    } else {
        println("wdb: no target specified.");
        println("usage: wdb <program.exe>");
        println("");
    }

    println("Commands (CDB-style):");
    println("  bp <expr>       set breakpoint   e.g. bp main+0x20 / bp 0x401000");
    println("  bd <idx>        disable breakpoint");
    println("  bc <idx>        clear breakpoint   (bc * = clear all)");
    println("  be <idx>        enable breakpoint");
    println("  bm <pat>        set bp on all symbols matching pattern  e.g. bm main*");
    println("  bl              list breakpoints");
    println("  u <expr> [n]    disassemble (default: rip, 10 insns)");
    println("  ub <expr> [n]   disassemble before address");
    println("  uf <expr>       disassemble whole function");
    println("  r               dump all registers");
    println("  r <reg>         read register    e.g. r rax");
    println("  r <reg>=<val>   write register   e.g. r rax=0x1000");
    println("  rfl             dump EFLAGS (CF/PF/ZF/SF/OF...)");
    println("  db/dw/dd/dq <expr> [len]  dump memory (byte/word/dword/qword)");
    println("  da <expr>       dump ASCII string");
    println("  du <expr>       dump Unicode (UTF-16LE) string");
    println("  eb/ew/ed/eq <expr> <val> [<val>...]  write memory (multi-value)");
    println("  g               run to next breakpoint");
    println("  g <expr>        run to address");
    println("  gc              continue");
    println("  t               step into");
    println("  p               step over (skip call)");
    println("  gu              step out (to return addr)");
    println("  k               stack trace");
    println("  kb              stack trace with 3 stack args");
    println("  kp              stack trace with register args (rcx/rdx/r8/r9)");
    println("  kv              stack trace with frame pointers");
    println("  ? <expr>        evaluate expression");
    println("  x <pat>         list symbols   e.g. x main*");
    println("  lm              list modules/symbols");
    println("  sym <name> <addr>  register symbol manually");
    println("  .echo <text>    echo text");
    println("  .cls            clear screen");
    println("  .reload         reload symbols");
    println("  ~               list threads (framework)");
    println("  |               list processes (framework)");
    println("  !dr             debug registers (framework)");
    println("  q               quit");
    println("  qd              detach & quit (framework)");
    println("  ;               command separator (run multiple commands)");
    println("  <enter>         repeat last command");
    println("");

    wstring line = "";
    w64 should_quit = 0;
    while (should_quit == 0) {
        print_prompt();
        w64 n = read_line(&line, 256);
        if (n == 0) { break; }
        should_quit = dispatch(line);
    }

    quit();
    return 0;
}