// wdb/src/expr.w -- 表达式求值器
//
// 支持 CDB 风格的表达式语法：
//   0x401000          十六进制地址
//   401000            十进制
//   main              符号名（查符号表）
//   main+0x20         符号 + 偏移
//   main-0x10         符号 - 偏移
//   rsp               寄存器当前值
//   rsp+0x20          寄存器 + 偏移
//   *0x401000         解引用：读取地址处 8 字节
//
// 求值失败时返回 -1。

import std.io;
import std.str;
import debugger;
import regs;
import symbol;

// 判断字符是否为十六进制数字
w64 is_hex_digit(w64 c) {
    if (c >= '0' && c <= '9') { return 1; }
    if (c >= 'a' && c <= 'f') { return 1; }
    if (c >= 'A' && c <= 'F') { return 1; }
    return 0;
}

// 判断字符是否为字母或下划线（符号名起始）
w64 is_name_start(w64 c) {
    if (c >= 'a' && c <= 'z') { return 1; }
    if (c >= 'A' && c <= 'Z') { return 1; }
    if (c == '_') { return 1; }
    return 0;
}

// 判断字符是否为符号名组成部分
w64 is_name_char(w64 c) {
    if (is_name_start(c) == 1) { return 1; }
    if (c >= '0' && c <= '9') { return 1; }
    return 0;
}

// 解析寄存器名，返回 REG_* 索引；不是寄存器返回 -1。
w64 expr_reg_index(wstring s) {
    if (s[0] == 0) { return -1; }
    // 单字符比较表（寄存器名短，逐个比）
    if (s[0] == 'r' && s[1] == 'a' && s[2] == 'x' && s[3] == 0) { return REG_RAX; }
    if (s[0] == 'r' && s[1] == 'b' && s[2] == 'x' && s[3] == 0) { return REG_RBX; }
    if (s[0] == 'r' && s[1] == 'c' && s[2] == 'x' && s[3] == 0) { return REG_RCX; }
    if (s[0] == 'r' && s[1] == 'd' && s[2] == 'x' && s[3] == 0) { return REG_RDX; }
    if (s[0] == 'r' && s[1] == 's' && s[2] == 'i' && s[3] == 0) { return REG_RSI; }
    if (s[0] == 'r' && s[1] == 'd' && s[2] == 'i' && s[3] == 0) { return REG_RDI; }
    if (s[0] == 'r' && s[1] == 'b' && s[2] == 'p' && s[3] == 0) { return REG_RBP; }
    if (s[0] == 'r' && s[1] == 's' && s[2] == 'p' && s[3] == 0) { return REG_RSP; }
    if (s[0] == 'r' && s[1] == 'i' && s[2] == 'p' && s[3] == 0) { return REG_RIP; }
    // r8-r15
    if (s[0] == 'r' && s[1] == '8' && s[2] == 0) { return REG_R8; }
    if (s[0] == 'r' && s[1] == '9' && s[2] == 0) { return REG_R9; }
    if (s[0] == 'r' && s[1] == '1' && s[2] == '0' && s[3] == 0) { return REG_R10; }
    if (s[0] == 'r' && s[1] == '1' && s[2] == '1' && s[3] == 0) { return REG_R11; }
    if (s[0] == 'r' && s[1] == '1' && s[2] == '2' && s[3] == 0) { return REG_R12; }
    if (s[0] == 'r' && s[1] == '1' && s[2] == '3' && s[3] == 0) { return REG_R13; }
    if (s[0] == 'r' && s[1] == '1' && s[2] == '4' && s[3] == 0) { return REG_R14; }
    if (s[0] == 'r' && s[1] == '1' && s[2] == '5' && s[3] == 0) { return REG_R15; }
    return -1;
}

// 解析一个纯数字（hex 或 dec），返回值。
w64 parse_number(wstring s) {
    w64 i = 0;
    w64 v = 0;
    // 0x 前缀
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        i = 2;
        while (s[i] != 0) {
            w64 c = s[i];
            w64 d = 16;
            if (c >= '0' && c <= '9') { d = c - '0'; }
            else if (c >= 'a' && c <= 'f') { d = c - 'a' + 10; }
            else if (c >= 'A' && c <= 'F') { d = c - 'A' + 10; }
            if (d >= 16) { break; }
            v = v * 16 + d;
            i = i + 1;
        }
        return v;
    }
    // 纯十进制
    while (s[i] != 0) {
        w64 c = s[i];
        if (c < '0' || c > '9') { break; }
        v = v * 10 + (c - '0');
        i = i + 1;
    }
    return v;
}

// 读取 8 字节（小端）从目标进程 addr 处。
w64 read_qword(w64 addr) {
    w64 got = 0;
    dbg_read_bytes(addr, &got, 8);
    return got;
}

// 求值表达式 s，返回值；失败返回 -1。
w64 eval_expr(wstring s) {
    // 去首尾空格
    wstring t = s;

    // 解引用前缀 '*'
    w64 deref = 0;
    w64 idx = 0;
    if (t[0] == '*') {
        deref = 1;
        idx = 1;
    }

    // 找第一个 + 或 - 的位置（分隔基址和偏移）
    w64 base_end = idx;
    w64 op = 0;       // 0=无, 1=+, 2=-
    w64 off_start = 0;
    w64 i = idx;
    while (t[i] != 0) {
        if (t[i] == '+' || t[i] == '-') {
            base_end = i;
            off_start = i + 1;
            if (t[i] == '+') { op = 1; } else { op = 2; }
            break;
        }
        i = i + 1;
    }
    if (t[i] == 0) { base_end = i; }

    // 提取基址部分 [idx, base_end)
    w64 base_len = base_end - idx;
    wstring base_buf = "        ";
    w64 k = 0;
    while (k < base_len) {
        base_buf[k] = t[idx + k];
        k = k + 1;
    }
    base_buf[k] = 0;

    // 求基址
    w64 base = 0;

    // 是寄存器？
    w64 regi = expr_reg_index(base_buf);
    if (regi >= 0) {
        base = ctx_read_reg(regi);
    } else {
        // 是纯数字？
        if (is_hex_digit(base_buf[0]) == 1 || base_buf[0] == '0') {
            base = parse_number(base_buf);
        } else {
            // 查符号表
            base = sym_lookup(base_buf);
            if (base == -1) { return -1; }
        }
    }

    // 加偏移
    if (op != 0) {
        wstring off_buf = "        ";
        w64 j = 0;
        while (t[off_start + j] != 0) {
            off_buf[j] = t[off_start + j];
            j = j + 1;
        }
        off_buf[j] = 0;
        w64 off = parse_number(off_buf);
        if (op == 1) { base = base + off; }
        else { base = base - off; }
    }

    // 解引用
    if (deref == 1) {
        base = read_qword(base);
    }

    return base;
}