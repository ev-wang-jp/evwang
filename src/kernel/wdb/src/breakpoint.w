// wdb/src/breakpoint.w -- 断点管理
//
// 软件断点实现：在目标地址写入 INT3 (0xCC)，
// 执行命中后恢复原字节，单步越过，再重新写入。

import std.io;

// 最大断点数
w64 BP_MAX = 64;

// 断点表
w64 bp_addr[BP_MAX];      // 断点地址
w8  bp_orig[BP_MAX];      // 原指令字节
w64 bp_enabled[BP_MAX];    // 是否启用

w64 bp_init() {
    w64 i = 0;
    while (i < BP_MAX) {
        bp_addr[i] = 0;
        bp_orig[i] = 0;
        bp_enabled[i] = 0;
        i = i + 1;
    }
    return 0;
}

// 在 addr 处设断点，返回索引
w64 bp_set(w64 addr) {
    w64 i = 0;
    while (i < BP_MAX) {
        if (bp_addr[i] == 0) {
            bp_addr[i] = addr;
            // TODO: 读取目标地址原字节到 bp_orig[i]
            // TODO: 写入 0xCC (INT3)
            bp_enabled[i] = 1;
            return i;
        }
        i = i + 1;
    }
    return -1; // 无空位
}

// 清除指定索引的断点
w64 bp_clear(w64 idx) {
    if (idx >= BP_MAX) { return -1; }
    if (bp_addr[idx] == 0) { return -1; }
    // TODO: 恢复原字节 bp_orig[idx]
    bp_addr[idx] = 0;
    bp_enabled[idx] = 0;
    return 0;
}

// 列出所有断点
w64 bp_list() {
    w64 i = 0;
    w64 count = 0;
    println("    Index  Address    State");
    while (i < BP_MAX) {
        if (bp_addr[i] != 0) {
            print("    ");
            print(i);
            print("       0x");
            print(bp_addr[i]);
            if (bp_enabled[i] == 1) { println("     enabled"); }
            else { println("     disabled"); }
            count = count + 1;
        }
        i = i + 1;
    }
    if (count == 0) { println("    (no breakpoints)"); }
    return count;
}

// 检查 EIP/RIP 是否命中断点，返回命中的索引
w64 bp_check_hit(w64 pc) {
    w64 i = 0;
    while (i < BP_MAX) {
        if (bp_addr[i] == pc && bp_enabled[i] == 1) {
            return i;
        }
        i = i + 1;
    }
    return -1;
}