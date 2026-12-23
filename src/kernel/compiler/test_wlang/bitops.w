w32 hook() {
    return 7;
}

w32 main() {
    w32 a = 6;
    if ((a & 3) != 2) { println("FAIL and"); return 0; }
    if ((a | 1) != 7) { println("FAIL or"); return 0; }
    if ((a ^ 5) != 3) { println("FAIL xor"); return 0; }
    if ((1 << 4) != 16) { println("FAIL shl"); return 0; }
    if ((16 >> 2) != 4) { println("FAIL shr"); return 0; }
    println("bitops OK");

    // mem 定宽读写：改写字符串字面量所在内存（同段 RWX）
    wptr s = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    mem8(s + 1, 65);   // H A L O
    mem8(s + 3, 89);   // H A L Y
    if (mem8(s + 1) == 65 && mem8(s + 3) == 89) println(s);
    else println("FAIL mem8");

    mem16(s + 0, 13108);     // 0x3334 = "34"; H A → 4 3 => "43LO"
    if (mem16(s + 0) == 13108) println("mem16 OK");
    else println("FAIL mem16");

    mem64(s + 0, 0x4142434445464748);
    if (mem64(s + 0) == 0x4142434445464748) println("mem64 OK");
    else println("FAIL mem64");

    mem32(s + 0, 0x51525354);
    if (mem32(s + 0) == 0x51525354) println("mem32 OK");
    else println("FAIL mem32");

    // &函数名 取地址（非零）
    wptr fp = &hook;
    if (fp != 0) println("funcaddr OK");
    else println("FAIL funcaddr");

    return 0;
}