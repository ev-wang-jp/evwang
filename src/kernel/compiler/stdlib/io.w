// std/io.w — 标准库：输入输出（跨平台，统一由 _runtime_shim.c 实现）

@extern w32 w_plat_puts(wstring s);
@extern w32 w_plat_putchar(w32 c);
@extern w32 w_plat_printf(wstring fmt, ...);
@extern w32 w_plat_getchar();
@extern w32 w_plat_readline(wstring buf, w32 sz);

// 输出一行（自带换行）
wvoid puts(wstring s) {
    w_plat_puts(s);
}

// 输出单个字符
wvoid putchar(w32 c) {
    w_plat_putchar(c);
}

// 格式化输出（直接透传 shim）
w32 printf(wstring fmt, ...) {
    return w_plat_printf(fmt);
}

// 读一个字符（EOF=-1）
w32 getchar() {
    return w_plat_getchar();
}

// 读一行到 buf（不含换行，返回实际长度）
w32 read_line(wstring buf, w32 size) {
    return w_plat_readline(buf, size);
}

// 输出字符串（不带换行）
wvoid write_str(wstring s) {
    w32 i = 0;
    while (s[i] != 0) {
        putchar(s[i]);
        i = i + 1;
    }
}