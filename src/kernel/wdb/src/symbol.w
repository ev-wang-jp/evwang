// wdb/src/symbol.w -- 符号表
//
// 运行时符号注册表：符号名 -> 地址。
// 目前支持手动注册（用户 `sym <name> <addr>`）和编译产物注入。
// 后续接入 PE/ELF 符号解析后，启动时自动填充。

import std.io;
import std.str;
import std.fs;

// 最大符号数
w64 SYM_MAX = 1024;

// 符号名缓冲（每条 48 字节）
w8  sym_names[SYM_MAX][48];
w64 sym_addrs[SYM_MAX];
w64 sym_count = 0;

// 行号表（编译器 -g 产出的 .line 文件）：源行号 -> VA。
// 每条对应一条源码行生成的第一条机器指令地址。
w64 LINE_MAX = 4096;
w32 line_src[LINE_MAX];
w64 line_va[LINE_MAX];
w64 line_count = 0;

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

// ---- 编译器产物（.sym / .line）自动加载 ----

// 64 位 hex 解析（支持 0x 前缀），供符号地址使用（32 位 parseHex 放不下 0x140000000）。
w64 sym_hex64(wstring s) {
    w64 i = 0;
    w64 v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { i = 2; }
    while (s[i] != 0) {
        w64 d = 16;
        if (s[i] >= '0' && s[i] <= '9') { d = s[i] - '0'; }
        else if (s[i] >= 'a' && s[i] <= 'f') { d = s[i] - 'a' + 10; }
        else if (s[i] >= 'A' && s[i] <= 'F') { d = s[i] - 'A' + 10; }
        else { break; }
        v = v * 16 + d;
        i = i + 1;
    }
    return v;
}

// 加载编译器产出的 .sym 文件（格式：每行 "<name> 0x<VA>"）。
// 成功返回加载的符号数；文件不存在或失败返回 0。
w64 sym_load_sym_file(wstring path) {
    w8 buf[65536];
    w32 got = file_read_all(path, buf, 65536);
    if (got <= 0) { return 0; }

    w64 loaded = 0;
    w64 i = 0;
    while (buf[i] != 0) {
        // 跳过空白行与换行
        while (buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\r' || buf[i] == '\t') {
            i = i + 1;
            if (buf[i] == 0) { break; }
        }
        if (buf[i] == 0) { break; }

        // 取一行（到换行止）
        w64 line_start = i;
        while (buf[i] != 0 && buf[i] != '\n' && buf[i] != '\r') {
            i = i + 1;
        }
        w8 saved = buf[i];
        buf[i] = 0;
        wstring line = buf + line_start;

        // 找第一个空格：前半是符号名，后半是地址
        w64 sp = 0;
        while (line[sp] != 0 && line[sp] != ' ') { sp = sp + 1; }
        line[sp] = 0;
        wstring name = line;
        wstring addrstr = line + sp + 1;
        while (addrstr[0] == ' ') { addrstr = addrstr + 1; }

        w64 addr = sym_hex64(addrstr);
        if (name[0] != 0 && addr != 0) {
            w64 idx = sym_add(name, addr);
            if (idx >= 0) { loaded = loaded + 1; }
        }

        buf[i] = saved;
        if (buf[i] != 0) { i = i + 1; }
    }
    return loaded;
}

// 加载编译器产出的 .line 文件（格式：每行 "<fnLabel> <srcLine> 0x<startVA>..0x<endVA>"）。
// 只记录 (srcLine, startVA)，用于源码级断点。返回加载条数。
w64 sym_load_line_file(wstring path) {
    w8 buf[65536];
    w32 got = file_read_all(path, buf, 65536);
    if (got <= 0) { return 0; }

    w64 loaded = 0;
    w64 i = 0;
    while (buf[i] != 0) {
        while (buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\r' || buf[i] == '\t') {
            i = i + 1;
            if (buf[i] == 0) { break; }
        }
        if (buf[i] == 0) { break; }

        w64 line_start = i;
        while (buf[i] != 0 && buf[i] != '\n' && buf[i] != '\r') {
            i = i + 1;
        }
        w8 saved = buf[i];
        buf[i] = 0;
        wstring line = buf + line_start;

        // 按空格切三段：fnLabel / srcLine / range
        w64 p1 = 0;
        while (line[p1] != 0 && line[p1] != ' ') { p1 = p1 + 1; }
        line[p1] = 0;
        w64 p2 = p1 + 1;
        while (line[p2] == ' ') { p2 = p2 + 1; }
        w64 p2end = p2;
        while (line[p2end] != 0 && line[p2end] != ' ') { p2end = p2end + 1; }
        line[p2end] = 0;
        w64 p3 = p2end + 1;
        while (line[p3] == ' ') { p3 = p3 + 1; }

        w32 srcline = parseInt(line + p2);
        // range 形如 "0xSTART..0xEND"，取 .. 之前的部分作 startVA
        w64 va = sym_hex64(line + p3);

        if (loaded < LINE_MAX && srcline > 0) {
            line_src[loaded] = srcline;
            line_va[loaded] = va;
            loaded = loaded + 1;
            line_count = line_count + 1;
        }

        buf[i] = saved;
        if (buf[i] != 0) { i = i + 1; }
    }
    return loaded;
}

// 按源行号查 VA（取第一条匹配记录）；未找到返回 -1。
w64 line_to_va(w32 srcline) {
    w64 i = 0;
    while (i < line_count) {
        if (line_src[i] == srcline) { return line_va[i]; }
        i = i + 1;
    }
    return -1;
}

// 行号表条目数
w64 line_total() {
    return line_count;
}