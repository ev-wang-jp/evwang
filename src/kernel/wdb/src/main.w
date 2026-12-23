// wdb/src/main.w -- W Debugger 主入口
//
// 用法：
//   wdb <program.exe>          启动调试
//   wdb -attach <pid>          附加到运行中进程
//
// 命令循环：读取输入、分派到各子模块执行

import std.io;
import std.str;
import std.os;

// ---- 调试上下文 ----
w64 g_pid = 0;           // 目标进程 PID
w64 g_loaded = 0;        // 是否已加载映像
w64 g_entry = 0;         // 入口点地址
w64 g_image_base = 0;    // 映像基址
w64 g_bp_count = 0;      // 断点计数

// ---- 前向声明 ----
w64 bp_set(w64 addr);
w64 bp_clear(w64 idx);
w64 bp_list();
w64 disasm(w64 addr, w64 count);
w64 regs_dump();
w64 mem_read(w64 addr, w64 bytes);
w64 run();
w64 step();
w64 cont();
w64 quit();

// ---- 命令解析 ----
w64 parse_hex(wstring s) {
    w64 v = 0;
    w64 i = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { i = 2; }
    while (s[i] != 0) {
        w64 c = s[i];
        if (c >= '0' && c <= '9') { v = v * 16 + (c - '0'); }
        else if (c >= 'a' && c <= 'f') { v = v * 16 + (c - 'a' + 10); }
        else if (c >= 'A' && c <= 'F') { v = v * 16 + (c - 'A' + 10); }
        else { break; }
        i = i + 1;
    }
    return v;
}

w64 cmd_bp(wstring args) {
    // bp 0x401000
    w64 addr = parse_hex(args);
    w64 idx = bp_set(addr);
    println("breakpoint set: index=");
    print(idx);
    print(" addr=0x");
    println(addr);
    return 0;
}

w64 cmd_bd(wstring args) {
    // bd <index>
    w64 idx = parse_hex(args);
    bp_clear(idx);
    println("breakpoint cleared: ");
    println(idx);
    return 0;
}

w64 cmd_bl() {
    // bl — 列出所有断点
    bp_list();
    return 0;
}

w64 cmd_disasm(wstring args) {
    // u <addr> [count]
    w64 addr = parse_hex(args);
    disasm(addr, 10);
    return 0;
}

w64 cmd_regs() {
    // r — 显示寄存器
    regs_dump();
    return 0;
}

w64 cmd_mem(wstring args) {
    // db <addr> [len]
    w64 addr = parse_hex(args);
    mem_read(addr, 64);
    return 0;
}

w64 cmd_run() {
    // g — 运行到断点
    run();
    return 0;
}

w64 cmd_step() {
    // t — 单步
    step();
    return 0;
}

w64 cmd_cont() {
    // gu — 继续执行
    cont();
    return 0;
}

// ---- 命令分派 ----
w64 str_eq(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    return (a[i] == 0 && b[i] == 0) ? 1 : 0;
}

w64 dispatch(wstring line) {
    if (str_eq(line, "r") == 1) { cmd_regs(); return 0; }
    if (str_eq(line, "bl") == 1) { cmd_bl(); return 0; }
    if (str_eq(line, "g") == 1) { cmd_run(); return 0; }
    if (str_eq(line, "t") == 1) { cmd_step(); return 0; }
    if (str_eq(line, "gu") == 1) { cmd_cont(); return 0; }
    if (str_eq(line, "q") == 1) { quit(); return 1; }

    // 带参数的命令：bp/bd/u/db
    // 简化处理：首字符匹配
    if (line[0] == 'b' && line[1] == 'p') { cmd_bp(line + 3); return 0; }
    if (line[0] == 'b' && line[1] == 'd') { cmd_bd(line + 3); return 0; }
    if (line[0] == 'u') { cmd_disasm(line + 2); return 0; }
    if (line[0] == 'd' && line[1] == 'b') { cmd_mem(line + 3); return 0; }

    println("unknown command: ");
    println(line);
    return 0;
}

w64 print_prompt() {
    print("wdb> ");
    return 0;
}

w32 main() {
    println("wdb -- W Language Debugger");
    println("(c) 2026 WOS Project");
    println("");
    println("Commands:");
    println("  bp <addr>     set breakpoint");
    println("  bd <index>    clear breakpoint");
    println("  bl            list breakpoints");
    println("  u <addr>      disassemble");
    println("  r             dump registers");
    println("  db <addr>     dump memory");
    println("  g             run");
    println("  t             step");
    println("  gu            continue");
    println("  q             quit");
    println("");

    w64 should_quit = 0;
    while (should_quit == 0) {
        print_prompt();
        wstring line = read_line();
        if (line == 0) { break; }
        should_quit = dispatch(line);
    }

    return 0;
}