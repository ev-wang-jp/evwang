// wdb/src/mem.w -- 内存查看
//
// 通过 ReadProcessMemory / WriteProcessMemory 读写目标进程地址空间。

import std.io;

w64 hex_char(w64 nibble) {
    if (nibble < 10) { return '0' + nibble; }
    return 'a' + (nibble - 10);
}

w64 print_hex_byte(w8 b) {
    print(hex_char((b >> 4) & 0xF));
    print(hex_char(b & 0xF));
    return 0;
}

// 以十六进制 + ASCII 形式 dump 内存
// 格式：每 16 字节一行
//   00000000`00401000  55 48 89 e5 48 83 ec 20  89 7d ec 89 75 e8 8b 45  |UH.H. ...}.u..E|
w64 mem_read(w64 addr, w64 bytes) {
    w64 offset = 0;
    while (offset < bytes) {
        // 打印地址
        print("0x");
        print(addr + offset);
        print("  ");

        // 打印 16 字节 hex
        w64 i = 0;
        w8 ascii[16];
        while (i < 16 && (offset + i) < bytes) {
            // TODO: ReadProcessMemory 读取实际字节
            w8 b = 0; // mem_read_byte(addr + offset + i)
            print_hex_byte(b);
            print(" ");
            if (i == 7) { print(" "); }
            ascii[i] = b;
            i = i + 1;
        }

        // 补齐空格
        while (i < 16) {
            print("   ");
            if (i == 7) { print(" "); }
            i = i + 1;
        }

        // 打印 ASCII
        print(" |");
        i = 0;
        while (i < 16 && (offset + i) < bytes) {
            w8 c = ascii[i];
            if (c >= 0x20 && c <= 0x7E) { print(c); }
            else { print('.'); }
            i = i + 1;
        }
        println("|");

        offset = offset + 16;
    }
    return 0;
}

// 写内存
w64 mem_write(w64 addr, w8 val) {
    // TODO: WriteProcessMemory
    return 0;
}