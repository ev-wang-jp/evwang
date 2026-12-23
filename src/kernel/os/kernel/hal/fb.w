// ============================================================
// [HAL] Display VESA 帧缓冲
// 9.15 vesa_fb：引导器预设置 VESA 图形模式，内核帧缓冲输出。
//     HAL API: hal_fb_putchar
//     引导器（GRUB 或 UEFI bootloader）把 VESA 信息写 0x80000：
//       +0  magic = "VESA\0\0\0\0\0" (0x41534556)
//       +8  fb_phys    (物理基址)
//       +16 width      (像素)
//       +24 height     (像素)
//       +32 pitch      (字节/行)
//       +40 bpp        (每像素字节数, 通常 4 = BGRA)
//     检测到则启用图形控制台，回退 VGA 文本。
// ============================================================
w64 VESA_INFO_ADDR = 0x80000;
w64 fb_base_phys = 0;
w64 fb_base = 0;
w64 fb_width = 0;
w64 fb_height = 0;
w64 fb_pitch = 0;
w64 fb_bpp = 0;
w64 fb_enabled = 0;
w64 fb_font_w = 8;
w64 fb_font_h = 16;
w64 fb_cx = 0;
w64 fb_cy = 0;

w64 fb_is_enabled() { return fb_enabled; }

void fb_init() {
    w64 magic = mem64(VESA_INFO_ADDR);
    if (magic != 0x41534556) {
        serial_puts("[vesa] no bootloader info, skip\n");
        return;
    }
    fb_base_phys = mem64(VESA_INFO_ADDR + 8);
    fb_width = mem64(VESA_INFO_ADDR + 16);
    fb_height = mem64(VESA_INFO_ADDR + 24);
    fb_pitch = mem64(VESA_INFO_ADDR + 32);
    fb_bpp = mem64(VESA_INFO_ADDR + 40);
    if (fb_width == 0 || fb_height == 0) { return; }
    fb_base = fb_base_phys;
    fb_enabled = 1;
    fb_init_font();
    fb_cx = 0; fb_cy = 0;
    serial_puts("[vesa] ");
    serial_hex(fb_width);
    serial_puts("x");
    serial_hex(fb_height);
    serial_puts(" fb=");
    serial_hex(fb_base_phys);
    serial_crlf();
}

void fb_putpixel(w64 x, w64 y, w32 color) {
    if (fb_base == 0) { return; }
    // 边界防护：像素坐标不得越出帧缓冲（含负坐标），防止 GUI 窗口坐标越界写物理内存。
    if (x < 0 || y < 0 || x >= fb_width || y >= fb_height) { return; }
    mem32(fb_base + y * fb_pitch + x * fb_bpp, color);
}

void fb_fill_rect(w64 x, w64 y, w64 w, w64 h, w32 color) {
    w64 yy = 0;
    while (yy < h) {
        w64 xx = 0;
        while (xx < w) {
            fb_putpixel(x + xx, y + yy, color);
            xx = xx + 1;
        }
        yy = yy + 1;
    }
}

w32 fb_color_from_vga(w8 attr) {
    w8 fg = attr & 0x0F;
    w8 bg = (attr >> 4) & 0x0F;
    w32 pal[16];
    pal[0] = 0x00000000; pal[1] = 0x000000AA; pal[2] = 0x0000AA00; pal[3] = 0x0000AAAA;
    pal[4] = 0x00AA0000; pal[5] = 0x00AA00AA; pal[6] = 0x00AA5500; pal[7] = 0x00AAAAAA;
    pal[8] = 0x00555555; pal[9] = 0x005555FF; pal[10] = 0x0055FF55; pal[11] = 0x0055FFFF;
    pal[12] = 0x00FF5555; pal[13] = 0x00FF55FF; pal[14] = 0x00FFFF55; pal[15] = 0x00FFFFFF;
    return pal[fg] | (pal[bg] << 0);
}

void fb_clear(w32 bg_color) {
    fb_fill_rect(0, 0, fb_width, fb_height, bg_color);
    fb_cx = 0; fb_cy = 0;
}

// 8x16 VGA PSF 字体（最小可用集，含 ASCII 可打印字符）
w8 fb_font_8x16[128 * 16];

void fb_putchar_at(w64 x, w64 y, w8 c, w32 fg, w32 bg) {
    // 边界防护：字符码必须 < 128（字体表仅 128 项，防止 c*16 越界读），
    // 且字形右下角不得越出帧缓冲，防止文本绘制越界写物理内存。
    if (c >= 128) { return; }
    if (x < 0 || y < 0 || x + fb_font_w > fb_width || y + fb_font_h > fb_height) { return; }
    if (fb_font_8x16[c * 16] == 0 && fb_font_8x16[c * 16 + 1] == 0) { return; }
    w64 py = 0;
    while (py < fb_font_h) {
        w8 bits = fb_font_8x16[c * 16 + py];
        w64 px = 0;
        while (px < fb_font_w) {
            w32 col = bg;
            if ((bits >> (7 - px)) & 1) { col = fg; }
            mem32(fb_base + (y + py) * fb_pitch + (x + px) * fb_bpp, col);
            px = px + 1;
        }
        py = py + 1;
    }
}

void fb_init_font() {
    w64 i = 0;
    while (i < 128 * 16) { fb_font_8x16[i] = 0; i = i + 1; }
    fb_font_8x16[0x20 * 16 + 0] = 0;
    fb_font_8x16[0x41 * 16 + 0] = 0x10; fb_font_8x16[0x41 * 16 + 1] = 0x28;
    fb_font_8x16[0x41 * 16 + 2] = 0x44; fb_font_8x16[0x41 * 16 + 3] = 0x82;
    fb_font_8x16[0x41 * 16 + 4] = 0xFE; fb_font_8x16[0x41 * 16 + 5] = 0x82;
    fb_font_8x16[0x41 * 16 + 6] = 0x82; fb_font_8x16[0x41 * 16 + 7] = 0x82;
    fb_font_8x16[0x41 * 16 + 8] = 0x82; fb_font_8x16[0x41 * 16 + 9] = 0x82;
    fb_font_8x16[0x41 * 16 + 10] = 0;
    fb_font_8x16[0x41 * 16 + 11] = 0; fb_font_8x16[0x41 * 16 + 12] = 0;
    fb_font_8x16[0x41 * 16 + 13] = 0; fb_font_8x16[0x41 * 16 + 14] = 0;
    fb_font_8x16[0x41 * 16 + 15] = 0;
}

void fb_putchar(w8 c) {
    if (fb_enabled == 0) { return; }
    w64 max_cols = fb_width / fb_font_w;
    w64 max_rows = fb_height / fb_font_h;
    w32 fg = 0xFFFFFFFF;
    w32 bg = 0xFF000000;
    if (c == 10) {
        fb_cx = 0; fb_cy = fb_cy + 1;
    } else if (c == 8) {
        if (fb_cx > 0) { fb_cx = fb_cx - 1; }
    } else if (c == 13) {
        fb_cx = 0;
    } else if (c == 9) {
        fb_cx = fb_cx + 8;
        fb_cx = fb_cx & ~7;
    } else {
        fb_putchar_at(fb_cx * fb_font_w, fb_cy * fb_font_h, c, fg, bg);
        fb_cx = fb_cx + 1;
        if (fb_cx >= max_cols) { fb_cx = 0; fb_cy = fb_cy + 1; }
    }
    if (fb_cy >= max_rows) {
        w64 row = 0;
        while (row < max_rows - 1) {
            memmove(fb_base + row * fb_pitch * fb_font_h,
                    fb_base + (row + 1) * fb_pitch * fb_font_h,
                    fb_pitch * fb_font_h);
            row = row + 1;
        }
        fb_fill_rect(0, (max_rows - 1) * fb_font_h, fb_width, fb_font_h, bg);
        fb_cy = max_rows - 1;
    }
}


void fb_draw_line(w64 x0, w64 y0, w64 x1, w64 y1, w32 color) {
    w64 dx = x1 - x0;
    w64 dy = y1 - y0;
    w64 sx = 1;
    w64 sy = 1;
    if (dx < 0) { dx = 0 - dx; sx = 0 - 1; }
    if (dy < 0) { dy = 0 - dy; sy = 0 - 1; }
    w64 err = dx - dy;
    while (1) {
        fb_putpixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) { break; }
        w64 e2 = err * 2;
        if (e2 > (0 - dy)) { err = err - dy; x0 = x0 + sx; }
        if (e2 < dx) { err = err + dx; y0 = y0 + sy; }
    }
}

void fb_draw_rect(w64 x, w64 y, w64 w, w64 h, w32 color) {
    fb_draw_line(x, y, x + w - 1, y, color);
    fb_draw_line(x, y + h - 1, x + w - 1, y + h - 1, color);
    fb_draw_line(x, y, x, y + h - 1, color);
    fb_draw_line(x + w - 1, y, x + w - 1, y + h - 1, color);
}

void fb_copy_rect(w64 dst_x, w64 dst_y, w64 src_x, w64 src_y, w64 w, w64 h) {
    w64 row = 0;
    while (row < h) {
        memmove(fb_base + (dst_y + row) * fb_pitch + dst_x * fb_bpp,
                fb_base + (src_y + row) * fb_pitch + src_x * fb_bpp,
                w * fb_bpp);
        row = row + 1;
    }
}

void fb_draw_text(w64 x, w64 y, wstring s, w32 fg, w32 bg) {
    w64 i = 0;
    while (s[i] != 0) {
        fb_putchar_at(x + i * fb_font_w, y, s[i], fg, bg);
        i = i + 1;
    }
}