// wdb/src/mem.w -- 目标进程内存查看与修改
//
// 对标 CDB 内存命令：
//   db <addr> [len]   字节 dump（hex + ASCII）
//   dw <addr> [len]   word  dump（16 位）
//   dd <addr> [len]   dword dump（32 位）
//   dq <addr> [len]   qword dump（64 位）
//   da <addr>         ASCII 字符串 dump
//   eb <addr> <val>   写字节
//   ew <addr> <val>   写字
//   ed <addr> <val>   写 dword
//   eq <addr> <val>   写 qword

import std.io;
import std.str;
import debugger;

// ---- 工具 ----
w64 hex_nib(w64 n) {
    if (n < 10) { return '0' + n; }
    return 'a' + (n - 10);
}

w64 print_hb(w8 b) {
    print(hex_nib((b >> 4) & 0xF));
    print(hex_nib(b & 0xF));
    return 0;
}

// ---- 读取 ----
// 读 1 字节
w8 mem_rb(w64 addr) {
    return dbg_read_byte(addr);
}

// 读 2 字节小端
w64 mem_rw(w64 addr) {
    w64 lo = dbg_read_byte(addr);
    w64 hi = dbg_read_byte(addr + 1);
    return lo | (hi << 8);
}

// 读 4 字节小端
w64 mem_rd(w64 addr) {
    w64 b0 = dbg_read_byte(addr);
    w64 b1 = dbg_read_byte(addr + 1);
    w64 b2 = dbg_read_byte(addr + 2);
    w64 b3 = dbg_read_byte(addr + 3);
    return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
}

// 读 8 字节小端
w64 mem_rq(w64 addr) {
    w64 got = 0;
    dbg_read_bytes(addr, &got, 8);
    return got;
}

// ---- db: 字节 dump ----
w64 mem_read(w64 addr, w64 bytes) {
    w64 offset = 0;
    while (offset < bytes) {
        w8 row[16];
        w64 got = dbg_read_bytes(addr + offset, &row, 16);
        if (got == 0) {
            print("0x");
            print(addr + offset);
            println("  <unable to read memory>");
            offset = offset + 16;
            continue;
        }

        print("0x");
        print(addr + offset);
        print("  ");

        w64 i = 0;
        while (i < 16 && i < got) {
            print_hb(row[i]);
            print(" ");
            if (i == 7) { print(" "); }
            i = i + 1;
        }
        while (i < 16) {
            print("   ");
            if (i == 7) { print(" "); }
            i = i + 1;
        }

        print("  |");
        i = 0;
        while (i < 16 && i < got) {
            w8 c = row[i];
            if (c >= 0x20 && c <= 0x7E) { print(c); }
            else { print('.'); }
            i = i + 1;
        }
        println("|");

        offset = offset + 16;
    }
    return 0;
}

// ---- dw: word dump（每行 8 个 word）----
w64 mem_dump_words(w64 addr, w64 count) {
    w64 i = 0;
    while (i < count) {
        if (i % 8 == 0) {
            if (i != 0) { println(""); }
            print("0x");
            print(addr + i * 2);
            print("  ");
        }
        w64 v = mem_rw(addr + i * 2);
        print_hb((v >> 8) & 0xFF);
        print_hb(v & 0xFF);
        print(" ");
        i = i + 1;
    }
    println("");
    return 0;
}

// ---- dd: dword dump（每行 4 个 dword）----
w64 mem_dump_dwords(w64 addr, w64 count) {
    w64 i = 0;
    while (i < count) {
        if (i % 4 == 0) {
            if (i != 0) { println(""); }
            print("0x");
            print(addr + i * 4);
            print("  ");
        }
        w64 v = mem_rd(addr + i * 4);
        w64 shift = 24;
        while (shift >= 0) {
            print_hb((v >> shift) & 0xFF);
            shift = shift - 8;
        }
        print(" ");
        i = i + 1;
    }
    println("");
    return 0;
}

// ---- dq: qword dump（每行 2 个 qword）----
w64 mem_dump_qwords(w64 addr, w64 count) {
    w64 i = 0;
    while (i < count) {
        if (i % 2 == 0) {
            if (i != 0) { println(""); }
            print("0x");
            print(addr + i * 8);
            print("  ");
        }
        w64 v = mem_rq(addr + i * 8);
        w64 shift = 56;
        while (shift >= 0) {
            print_hb((v >> shift) & 0xFF);
            shift = shift - 8;
        }
        print(" ");
        i = i + 1;
    }
    println("");
    return 0;
}

// ---- da: ASCII 字符串 dump（读到 \0 或 256 字节）----
w64 mem_dump_ascii(w64 addr) {
    w64 i = 0;
    print("0x");
    print(addr);
    print("  ");
    while (i < 256) {
        w8 c = dbg_read_byte(addr + i);
        if (c == 0) { break; }
        if (c >= 0x20 && c <= 0x7E) { print(c); }
        else { print('.'); }
        i = i + 1;
    }
    println("");
    return 0;
}

// ---- du: Unicode (UTF-16LE) 字符串 dump（对标 CDB 的 du 命令）----
w64 mem_dump_unicode(w64 addr) {
    w64 i = 0;
    print("0x");
    print(addr);
    print("  ");
    while (i < 256) {
        w64 lo = dbg_read_byte(addr + i * 2);
        w64 hi = dbg_read_byte(addr + i * 2 + 1);
        w64 ch = lo | (hi << 8);
        if (ch == 0) { break; }
        // 仅打印可打印 ASCII 范围的宽字符，其余用 .
        if (ch >= 0x20 && ch <= 0x7E) { print(ch); }
        else { print('.'); }
        i = i + 1;
    }
    println("");
    return 0;
}

// ---- 写入 ----
// 写 1 字节
w64 mem_write(w64 addr, w8 val) {
    return dbg_write_byte(addr, val);
}

// 写 2 字节小端
w64 mem_write_word(w64 addr, w64 val) {
    dbg_write_byte(addr, val & 0xFF);
    dbg_write_byte(addr + 1, (val >> 8) & 0xFF);
    return 0;
}

// 写 4 字节小端
w64 mem_write_dword(w64 addr, w64 val) {
    dbg_write_byte(addr, val & 0xFF);
    dbg_write_byte(addr + 1, (val >> 8) & 0xFF);
    dbg_write_byte(addr + 2, (val >> 16) & 0xFF);
    dbg_write_byte(addr + 3, (val >> 24) & 0xFF);
    return 0;
}

// 写 8 字节小端
w64 mem_write_qword(w64 addr, w64 val) {
    dbg_write_byte(addr, val & 0xFF);
    dbg_write_byte(addr + 1, (val >> 8) & 0xFF);
    dbg_write_byte(addr + 2, (val >> 16) & 0xFF);
    dbg_write_byte(addr + 3, (val >> 24) & 0xFF);
    dbg_write_byte(addr + 4, (val >> 32) & 0xFF);
    dbg_write_byte(addr + 5, (val >> 40) & 0xFF);
    dbg_write_byte(addr + 6, (val >> 48) & 0xFF);
    dbg_write_byte(addr + 7, (val >> 56) & 0xFF);
    return 0;
}