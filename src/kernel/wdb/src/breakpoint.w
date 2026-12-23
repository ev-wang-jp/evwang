// wdb/src/breakpoint.w -- INT3 软件断点管理
//
// 在目标地址写入 0xCC (INT3)，执行命中后由 run 循环恢复原字节、
// 单步越过、再重新写入。断点表记录原字节以便恢复。

import std.io;
import debugger;

// 最大断点数
w64 BP_MAX = 64;

// 断点表
w64 bp_addr[BP_MAX];     // 断点地址
w8  bp_orig[BP_MAX];     // 原指令字节
w64 bp_enabled[BP_MAX];  // 是否启用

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

// 在 addr 处设断点，返回索引；无空位返回 -1。
w64 bp_set(w64 addr) {
    w64 i = 0;
    while (i < BP_MAX) {
        if (bp_addr[i] == 0) {
            bp_addr[i] = addr;
            bp_orig[i] = dbg_read_byte(addr);
            dbg_write_byte(addr, 0xCC);
            bp_enabled[i] = 1;
            return i;
        }
        i = i + 1;
    }
    return -1;
}

// 清除指定索引的断点，恢复原字节。
w64 bp_clear(w64 idx) {
    if (idx >= BP_MAX) { return -1; }
    if (bp_addr[idx] == 0) { return -1; }
    dbg_write_byte(bp_addr[idx], bp_orig[idx]);
    bp_addr[idx] = 0;
    bp_enabled[idx] = 0;
    return 0;
}

// 禁用指定索引的断点（恢复原字节，但保留记录）。
w64 bp_disable(w64 idx) {
    if (idx >= BP_MAX) { return -1; }
    if (bp_addr[idx] == 0) { return -1; }
    if (bp_enabled[idx] == 0) { return 0; }
    dbg_write_byte(bp_addr[idx], bp_orig[idx]);
    bp_enabled[idx] = 0;
    return 0;
}

// 启用指定索引的断点（重新写入 INT3）。
w64 bp_enable(w64 idx) {
    if (idx >= BP_MAX) { return -1; }
    if (bp_addr[idx] == 0) { return -1; }
    if (bp_enabled[idx] == 1) { return 0; }
    dbg_write_byte(bp_addr[idx], 0xCC);
    bp_enabled[idx] = 1;
    return 0;
}

// 清除所有断点（bc *）。
w64 bp_clear_all() {
    w64 i = 0;
    w64 n = 0;
    while (i < BP_MAX) {
        if (bp_addr[i] != 0) {
            dbg_write_byte(bp_addr[i], bp_orig[i]);
            bp_addr[i] = 0;
            bp_enabled[i] = 0;
            n = n + 1;
        }
        i = i + 1;
    }
    print("wdb: cleared ");
    print(n);
    println(" breakpoints");
    return n;
}

// 临时恢复断点处原字节（命中后、单步越空前调用）。
w64 bp_restore_byte(w64 idx) {
    if (idx >= BP_MAX) { return -1; }
    if (bp_addr[idx] == 0) { return -1; }
    dbg_write_byte(bp_addr[idx], bp_orig[idx]);
    return 0;
}

// 临时重新写入 INT3（单步越过之后调用）。
w64 bp_reinsert(w64 idx) {
    if (idx >= BP_MAX) { return -1; }
    if (bp_addr[idx] == 0) { return -1; }
    dbg_write_byte(bp_addr[idx], 0xCC);
    return 0;
}

// 列出所有断点。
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

// 检查 RIP 是否命中断点，返回命中的索引；未命中返回 -1。
w64 bp_check_hit(w64 pc) {
    w64 i = 0;
    while (i < BP_MAX) {
        if (bp_enabled[i] == 1 && bp_addr[i] == pc) {
            return i;
        }
        i = i + 1;
    }
    return -1;
}