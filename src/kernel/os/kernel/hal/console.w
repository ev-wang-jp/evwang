// ============================================================
// [EXECUTIVE] Console Manager
// 8.5 vga：VGA 文本控制台（80x25，0xB8000 物理=虚拟）。
//     属性 0x0F = 黑底白字。光标用 0x3D4/0x3D5 CRTC 端口设置。
// ============================================================
w64 VGA_BASE = 0xB8000;
w64 VGA_COLS = 80;
w64 VGA_ROWS = 25;
w8  VGA_ATTR = 0x0F;
w64 vga_x = 0;
w64 vga_y = 0;

void vga_set_cursor() {
    w64 pos = vga_y * VGA_COLS + vga_x;
    outb(0x3D4, 14);
    outb(0x3D5, (pos >> 8) & 0xFF);
    outb(0x3D4, 15);
    outb(0x3D5, pos & 0xFF);
}

void vga_clear() {
    w64 off = 0;
    w64 total = VGA_COLS * VGA_ROWS * 2;
    while (off < total) {
        mem8(VGA_BASE + off, 0);
        mem8(VGA_BASE + off + 1, VGA_ATTR);
        off = off + 2;
    }
    vga_x = 0;
    vga_y = 0;
    vga_set_cursor();
}

void vga_scroll() {
    w64 i = 0;
    while (i < VGA_ROWS - 1) {
        w64 dst = i * VGA_COLS * 2;
        w64 src = (i + 1) * VGA_COLS * 2;
        w64 j = 0;
        while (j < VGA_COLS * 2) {
            mem8(VGA_BASE + dst + j, mem8(VGA_BASE + src + j));
            j = j + 1;
        }
        i = i + 1;
    }
    w64 last = (VGA_ROWS - 1) * VGA_COLS * 2;
    w64 k = 0;
    while (k < VGA_COLS * 2) {
        mem8(VGA_BASE + last + k, 0);
        mem8(VGA_BASE + last + k + 1, VGA_ATTR);
        k = k + 2;
    }
}

void vga_putchar(w8 c) {
    w64 off = (vga_y * VGA_COLS + vga_x) * 2;
    if (c == 10) {
        vga_x = 0;
        vga_y = vga_y + 1;
        if (vga_y >= VGA_ROWS) {
            vga_scroll();
            vga_y = VGA_ROWS - 1;
        }
        vga_set_cursor();
        return;
    }
    if (c == 13) {
        vga_x = 0;
        vga_set_cursor();
        return;
    }
    if (c == 9) {
        vga_x = vga_x + 4 - (vga_x & 3);
        if (vga_x >= VGA_COLS) {
            vga_x = 0;
            vga_y = vga_y + 1;
            if (vga_y >= VGA_ROWS) { vga_scroll(); vga_y = VGA_ROWS - 1; }
        }
        vga_set_cursor();
        return;
    }
    mem8(VGA_BASE + off, c);
    mem8(VGA_BASE + off + 1, VGA_ATTR);
    vga_x = vga_x + 1;
    if (vga_x >= VGA_COLS) {
        vga_x = 0;
        vga_y = vga_y + 1;
        if (vga_y >= VGA_ROWS) {
            vga_scroll();
            vga_y = VGA_ROWS - 1;
        }
    }
    vga_set_cursor();
}

void vga_puts(wstring s) {
    w64 i = 0;
    while (s[i] != 0) {
        vga_putchar(s[i]);
        i = i + 1;
    }
}

void vga_init() {
    vga_clear();
}