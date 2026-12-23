// ============================================================
// [KERNEL] Kernel Support 内核全局环境与输出原语
// 11. 全局环境：栈 / 输出 / 时钟
// ============================================================
w8 boot_stack[16384];

w64 tick_count = 0;

void kputs(wstring s) {
    serial_puts(s);
    vga_puts(s);
}

void kput_hex(w64 v) {
    serial_hex(v);
    serial_puts("h");
    wstring HEX = "0123456789ABCDEF";
    w64 i = 0;
    while (i < 16) {
        w64 nib = (v >> ((15 - i) * 4)) & 0xF;
        vga_putchar(HEX[nib]);
        i = i + 1;
    }
    vga_putchar('h');
}

void kput_dec(w64 v) {
    if (v == 0) {
        serial_putc('0');
        vga_putchar('0');
        return;
    }
    w64 d[24];
    w64 n = 0;
    while (v > 0) {
        d[n] = v % 10;
        v = v / 10;
        n = n + 1;
    }
    while (n > 0) {
        n = n - 1;
        serial_putc(48 + d[n]);
        vga_putchar(48 + d[n]);
    }
}

w8 cmdline[128];

w64 str_eq1(wstring line, wstring s) {
    w64 i = 0;
    while (s[i] != 0) {
        if (line[i] != s[i]) {
            return 0;
        }
        i = i + 1;
    }
    return 1;
}