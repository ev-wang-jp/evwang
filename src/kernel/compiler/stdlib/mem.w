// std/mem.w — 标准库：内存操作
// 纯 W 实现，跨平台，零平台依赖。
// 约定：所有操作按字节进行；不申请内存，写调用方提供的缓冲区。
// 实现基于 mem8/16/32/64 内建（C 后端映射为 volatile 指针访问）。

// 逐字节填充：dst[0..n-1] = v
wvoid mem_fill(wptr dst, w32 v, w32 n) {
    wstring d = wstring(dst);
    w32 i = 0;
    while (i < n) {
        d[i] = v;
        i = i + 1;
    }
}

// 逐字节拷贝：dst[i] = src[i]（i = 0..n-1）
wvoid mem_cpy(wptr dst, wptr src, w32 n) {
    wstring d = wstring(dst);
    wstring s = wstring(src);
    w32 i = 0;
    while (i < n) {
        d[i] = s[i];
        i = i + 1;
    }
}

// 逐字节比较（按无符号字节比较）
// 返回 0 = 相等 / -1 = a<b / 1 = a>b
w32 mem_cmp(wptr a, wptr b, w32 n) {
    wstring x = wstring(a);
    wstring y = wstring(b);
    w32 i = 0;
    while (i < n) {
        if (uw8(x[i]) != uw8(y[i])) {
            if (uw8(x[i]) < uw8(y[i])) return -1;
            return 1;
        }
        i = i + 1;
    }
    return 0;
}

// 原地交换 16 位（两个字节互调）
wvoid swap16(wptr p) {
    wstring b = wstring(p);
    w8 t = b[0];
    b[0] = b[1];
    b[1] = t;
}

// 原地交换 32 位（按字节倒序，即大小端翻转）
wvoid swap32(wptr p) {
    wstring b = wstring(p);
    w8 t0 = b[0];
    w8 t1 = b[1];
    b[0] = b[3];
    b[1] = b[2];
    b[2] = t1;
    b[3] = t0;
}

// 原地交换 64 位（按字节倒序，即大小端翻转）
wvoid swap64(wptr p) {
    wstring b = wstring(p);
    w8 t0 = b[0];
    w8 t1 = b[1];
    w8 t2 = b[2];
    w8 t3 = b[3];
    b[0] = b[7];
    b[1] = b[6];
    b[2] = b[5];
    b[3] = b[4];
    b[4] = t3;
    b[5] = t2;
    b[6] = t1;
    b[7] = t0;
}

// 从 p 强类型读取 32 位值（mem32 内建）
uw32 load32(wptr p) {
    return mem32(p);
}

// 向 p 强类型写入 32 位值（mem32 内建）；返回 p
wptr store32(wptr p, uw32 v) {
    mem32(p, v);
    return p;
}