// 位运算符端到端验证（C 后端，CRT 输出）
w32 main() {
    w32 a = 6; // 0b110
    if ((a & 3) != 2) { puts("FAIL and"); return 0; }
    if ((a | 1) != 7) { puts("FAIL or"); return 0; }
    if ((a ^ 5) != 3) { puts("FAIL xor"); return 0; }
    if (~a != -7) { puts("FAIL not"); return 0; }
    if ((1 << 4) != 16) { puts("FAIL shl"); return 0; }
    if ((16 >> 2) != 4) { puts("FAIL shr"); return 0; }
    if (~0 != -1) { puts("FAIL not0"); return 0; }
    if ((5 | (3 & 1)) != 5) { puts("FAIL prec"); return 0; }
    if ((1 | 2 ^ 3 & 1) != 3) { puts("FAIL prec2"); return 0; }
    puts("bitops C OK");
    return 0;
}