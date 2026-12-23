// 测试 >> 运算符与右移
w32 main() {
    uw32 a = 0x80000000;
    uw32 b = a >> 0;
    uw32 c = a >> 1;
    uw32 d = a >> 31;
    uw32 e = 1 << 4;
    if ((16 >> 2) != 4) { puts("FAIL shr"); return 0; }
    if ((64 >> 1) != 32) { puts("FAIL shr2"); return 0; }
    if (a >> 31 != 1) { puts("FAIL shr31"); return 0; }
    puts("shifts OK");
    printf("b=0x%x c=0x%x d=%u e=%u\n", b, c, d, e);
    return 0;
}