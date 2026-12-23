// ============================================================
// [KERNEL] String & Memory Primitives 字符串/内存工具原语
//     为内核原语层与执行体提供统一的字符串与内存操作，
//     避免各管理器各自重复实现。函数名加 k 前缀避免与语言内建冲突。
// ============================================================

w64 kstrlen(wstring s) {
    w64 n = 0;
    while (s[n] != 0) {
        n = n + 1;
    }
    return n;
}

w64 kstrcmp(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) {
            return 1;
        }
        i = i + 1;
    }
    if (a[i] != b[i]) {
        return 1;
    }
    return 0;
}

void kstrcpy(wstring dst, wstring src) {
    w64 i = 0;
    while (src[i] != 0) {
        dst[i] = src[i];
        i = i + 1;
    }
    dst[i] = 0;
}

void kstrcat(wstring dst, wstring src) {
    w64 n = kstrlen(dst);
    w64 i = 0;
    while (src[i] != 0) {
        dst[n + i] = src[i];
        i = i + 1;
    }
    dst[n + i] = 0;
}

void kmemset(w64 p, w8 v, w64 n) {
    w64 i = 0;
    while (i < n) {
        mem8(p + i, v);
        i = i + 1;
    }
}

void kmemzero(w64 p, w64 n) {
    kmemset(p, 0, n);
}

void kmemcpy(w64 d, w64 s, w64 n) {
    w64 i = 0;
    while (i < n) {
        mem8(d + i, mem8(s + i));
        i = i + 1;
    }
}