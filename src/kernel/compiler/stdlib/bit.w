// std/bit.w — 标准库：位与字节操作
// 纯 W 实现，跨平台，零平台依赖。

// 统计二进制中 1 的个数
w32 popcnt(uw32 v) {
    w32 c = 0;
    while (v != 0) {
        v = v & (v - 1);
        c = c + 1;
    }
    return c;
}

// 前导零个数：v=0 时返回 32
w32 clz(uw32 v) {
    w32 c = 0;
    w32 b = 31;
    while (b >= 0) {
        if ((v & (uw32(1) << b)) != 0) return c;
        c = c + 1;
        b = b - 1;
    }
    return 32;
}

// 尾部零个数：v=0 时返回 32
w32 ctz(uw32 v) {
    w32 c = 0;
    if (v == 0) return 32;
    while ((v & 1) == 0) {
        v = v >> 1;
        c = c + 1;
    }
    return c;
}

// 循环左移 n 位（n & 31）
uw32 rotl(uw32 v, w32 n) {
    n = n & 31;
    if (n == 0) return v;
    return (v << n) | (v >> (32 - n));
}

// 循环右移 n 位（n & 31）
uw32 rotr(uw32 v, w32 n) {
    n = n & 31;
    if (n == 0) return v;
    return (v >> n) | (v << (32 - n));
}

// 置位第 i 位
uw32 bit_set(uw32 v, w32 i) {
    return v | (uw32(1) << i);
}

// 清第 i 位
uw32 bit_clr(uw32 v, w32 i) {
    return v & ~(uw32(1) << i);
}

// 测试第 i 位：置位返回 1，否则 0
w32 bit_test(uw32 v, w32 i) {
    if ((v & (uw32(1) << i)) != 0) return 1;
    return 0;
}

// 对 64 位值置位第 i 位
uw64 bs64(uw64 v, w32 i) {
    return v | (uw64(1) << i);
}