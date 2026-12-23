import std.str;
import std.mem;
import std.bit;
import std.math;

// 全部 M1 通用层模块端到端验证（str.w / mem.w / bit.w / math.w）
w32 main() {
    // ---- str ----
    if (strlen("hello") != 5) { puts("FAIL strlen"); return 0; }
    if (strcmp("abc", "abd") >= 0) { puts("FAIL strcmp"); return 0; }
    if (strcmp("abc", "abc") != 0) { puts("FAIL strcmp2"); return 0; }
    wstring s2 = "0123456789";
    if (strncmp(s2, "0123", 4) != 0) { puts("FAIL strncmp"); return 0; }
    wstring buf = "000000000000000000000000";
    strcpy(buf, "abc");
    if (strlen(buf) != 3) { puts("FAIL strcpy"); return 0; }
    strncpy(buf, "12", 4);
    if (buf[2] != 0 || buf[3] != 0) { puts("FAIL strncpy pad"); return 0; }
    strcat(buf, "88");
    if (strcmp(buf, "1288") != 0) { puts("FAIL strcat"); return 0; }
    if (strchr(buf, 50) != buf + 1) { puts("FAIL strchr"); return 0; }
    wstring r1 = strstr("abcxabc", "xab");
    if (r1 == 0 || strncmp(r1, "xabc", 4) != 0) { puts("FAIL strstr"); return 0; }
    // 非字面量地址比较经指针相等验证
    wstring hay = "needle in haystack";
    wstring n = strstr(hay, "hay");
    if (n == 0) { puts("FAIL strstr2"); return 0; }
    if (strncmp(n, "hay", 3) != 0) { puts("FAIL strstr3"); return 0; }
    wstring dst = "                                ";
    w32 len = substr("hello", 1, 3, dst);
    if (len != 3 || strncmp(dst, "ell", 3) != 0) { puts("FAIL substr"); return 0; }
    if (indexOf("abcdef", "cd") != 2) { puts("FAIL indexOf"); return 0; }
    if (!startsWith("hello", "hel")) { puts("FAIL startsWith"); return 0; }
    if (!endsWith("hello", "lo")) { puts("FAIL endsWith"); return 0; }
    wstring upper = "                                ";
    if (toUpper("aBc9", upper) != 4 || strncmp(upper, "ABC9", 4) != 0) { puts("FAIL toUpper"); return 0; }
    wstring lower = "                                ";
    if (toLower("AbC8", lower) != 4 || strncmp(lower, "abc8", 4) != 0) { puts("FAIL toLower"); return 0; }
    wstring trimmed = "                                ";
    if (trim("  ab  ", trimmed) != 2 || strncmp(trimmed, "ab", 2) != 0) { puts("FAIL trim"); return 0; }
    if (parseInt("123") != 123) { puts("FAIL parseInt"); return 0; }
    if (parseInt("-7") != -7) { puts("FAIL parseInt-"); return 0; }
    if (parseInt("x") != 0) { puts("FAIL parseInt bad"); return 0; }
    if (parseInt64("9999999999") != 9999999999) { puts("FAIL parseInt64"); return 0; }
    if (parseHex("ff") != 255) { puts("FAIL parseHex"); return 0; }
    if (parseHex("0x10") != 16) { puts("FAIL parseHex0x"); return 0; }
    wstring dec = "                    ";
    if (itoa(321, dec) != 3 || strncmp(dec, "321", 3) != 0) { puts("FAIL itoa"); return 0; }
    wstring hex = "                    ";
    if (itohex(255, 4, hex) != 4 || strncmp(hex, "00FF", 4) != 0) { puts("FAIL itohex"); return 0; }
    wstring rev = "abcd";
    reverse(rev);
    if (strcmp(rev, "dcba") != 0) { puts("FAIL reverse"); return 0; }
    puts("str OK");

    // ---- mem ----
    wstring m1 = "abcdefghijklmnop";
    wstring m2 = "abcdefghijklmnop";
    if (mem_cmp(m1, m2, 16) != 0) { puts("FAIL mem_cmp eq"); return 0; }
    m2[4] = 90; // 'Z'
    w32 r4 = mem_cmp(m1, m2, 16);
    if (r4 != 1) { puts("FAIL mem_cmp lt"); return 0; }
    w32 r5 = mem_cmp(m2, m1, 16);
    if (r5 != -1) { puts("FAIL mem_cmp gt"); return 0; }
    mem_cpy(m2, m1, 16);
    if (mem_cmp(m1, m2, 16) != 0) { puts("FAIL mem_cpy"); return 0; }
    mem_fill(m2, 65, 3);
    if (m2[0] != 65 || m2[2] != 65 || m2[3] != 100) { puts("FAIL mem_fill"); return 0; }
    swap16(m1);
    if (m1[0] != 98 || m1[1] != 97) { puts("FAIL swap16"); return 0; }
    swap16(m1); // 还原
    swap32(m1);
    if (m1[0] != 100 || m1[3] != 97) { puts("FAIL swap32"); return 0; }
    wstring memd = "ABCD"; // 4 字节
    if (load32(memd) != 0x44434241) { puts("FAIL load32"); return 0; }
    store32(memd, 0x31323334);
    if (memd[0] != 49 + 3 || memd[3] != 49) { puts("FAIL store32"); return 0; }
    puts("mem OK");

    // ---- bit ----
    if (popcnt(0xFF) != 8) { puts("FAIL popcnt"); return 0; }
    if (popcnt(0) != 0) { puts("FAIL popcnt0"); return 0; }
    if (clz(0x80000000) != 0) { puts("FAIL clz"); return 0; }
    if (clz(0) != 32) { puts("FAIL clz0"); return 0; }
    if (clz(1) != 31) { puts("FAIL clz1"); return 0; }
    if (ctz(0x80) != 7) { puts("FAIL ctz"); return 0; }
    if (ctz(0) != 32) { puts("FAIL ctz0"); return 0; }
    if (rotl(1, 1) != 2) { puts("FAIL rotl"); return 0; }
    if (rotl(1, 32) != 1) { puts("FAIL rotl32"); return 0; }
    if (rotr(4, 1) != 2) { puts("FAIL rotr"); return 0; }
    if (bit_set(0, 3) != 8) { puts("FAIL bit_set"); return 0; }
    if (bit_clr(0xFF, 0) != 0xFE) { puts("FAIL bit_clr"); return 0; }
    if (!bit_test(0x10, 4)) { puts("FAIL bit_test"); return 0; }
    if (bit_test(0x10, 3)) { puts("FAIL bit_test0"); return 0; }
    if (bs64(0, 33) != 8589934592) { puts("FAIL bs64"); return 0; }
    puts("bit OK");

    // ---- math ----
    if (abs(-5) != 5) { puts("FAIL abs"); return 0; }
    if (max(3, 7) != 7) { puts("FAIL max"); return 0; }
    if (min(3, 7) != 3) { puts("FAIL min"); return 0; }
    if (pow(2, 10) != 1024) { puts("FAIL pow"); return 0; }
    if (fact(5) != 120) { puts("FAIL fact"); return 0; }
    if (gcd(48, 36) != 12) { puts("FAIL gcd"); return 0; }
    if (clamp(5, 0, 3) != 3) { puts("FAIL clamp"); return 0; }
    if (clamp(-1, 0, 3) != 0) { puts("FAIL clamp2"); return 0; }
    if (lcm(4, 6) != 12) { puts("FAIL lcm"); return 0; }
    if (!iseven(4) || iseven(7)) { puts("FAIL iseven"); return 0; }
    if (!isodd(7) || isodd(4)) { puts("FAIL isodd"); return 0; }
    if (!isprime(17) || isprime(15) || isprime(1)) { puts("FAIL isprime"); return 0; }
    if (ipow(2, 10) != 1024) { puts("FAIL ipow"); return 0; }
    if (ipow(3, 0) != 1) { puts("FAIL ipow0"); return 0; }
    if (sqrti(100) != 10) { puts("FAIL sqrti"); return 0; }
    if (sqrti(99) != 9) { puts("FAIL sqrti2"); return 0; }
    if (min64(9999999999, 5) != 5) { puts("FAIL min64"); return 0; }
    if (max64(9999999999, 5) != 9999999999) { puts("FAIL max64"); return 0; }
    puts("math OK");

    puts("stdlib_all OK");
    return 0;
}