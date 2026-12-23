// wdb/src/symbol.w -- 符号表
//
// 运行时符号注册表：符号名 -> 地址。
// 目前支持手动注册（用户 `sym <name> <addr>`）和编译产物注入。
// 后续接入 PE/ELF 符号解析后，启动时自动填充。

import std.io;
import std.str;

// 最大符号数
w64 SYM_MAX = 256;

// 符号名缓冲（每条 48 字节）
w8  sym_names[SYM_MAX][48];
w64 sym_addrs[SYM_MAX];
w64 sym_count = 0;

// 清空符号表
w64 sym_clear() {
    sym_count = 0;
    return 0;
}

// 注册符号，返回索引；表满返回 -1。
w64 sym_add(wstring name, w64 addr) {
    if (sym_count >= SYM_MAX) { return -1; }
    // 同名则更新地址
    w64 i = 0;
    while (i < sym_count) {
        if (strcmp(name, sym_names[i]) == 0) {
            sym_addrs[i] = addr;
            return i;
        }
        i = i + 1;
    }
    // 新增
    w64 j = 0;
    while (name[j] != 0 && j < 47) {
        sym_names[sym_count][j] = name[j];
        j = j + 1;
    }
    sym_names[sym_count][j] = 0;
    sym_addrs[sym_count] = addr;
    sym_count = sym_count + 1;
    return sym_count - 1;
}

// 按名查找，返回地址；未找到返回 -1。
w64 sym_lookup(wstring name) {
    w64 i = 0;
    while (i < sym_count) {
        if (strcmp(name, sym_names[i]) == 0) {
            return sym_addrs[i];
        }
        i = i + 1;
    }
    return -1;
}

// 名字是否以 prefix 开头（支持通配符 * 在末尾）
w64 sym_match(wstring name, wstring pattern) {
    w64 i = 0;
    while (pattern[i] != 0) {
        // 末尾通配符：匹配任意剩余
        if (pattern[i] == '*') { return 1; }
        if (name[i] != pattern[i]) { return 0; }
        i = i + 1;
    }
    // pattern 结束，name 也必须结束（精确匹配）
    if (name[i] == 0) { return 1; }
    return 0;
}

// 列出所有匹配 pattern 的符号（pattern 可带末尾 *）。
w64 sym_list(wstring pattern) {
    w64 count = 0;
    w64 i = 0;
    while (i < sym_count) {
        if (sym_match(sym_names[i], pattern) == 1) {
            print("0x");
            print(sym_addrs[i]);
            print("  ");
            println(sym_names[i]);
            count = count + 1;
        }
        i = i + 1;
    }
    if (count == 0) { println("(no matches)"); }
    return count;
}

// 返回符号总数
w64 sym_total() {
    return sym_count;
}