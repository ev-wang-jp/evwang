// ============================================================
// [HAL] Input PS/2 鼠标驱动
// 9.2 ps2mouse：真实 PS/2 鼠标（IRQ12，标准 3 字节数据包）。
//     HAL API: hal_mouse_irq_register / hal_mouse_get_x / hal_mouse_get_y
//              hal_mouse_get_btn / hal_mouse_has_event / hal_mouse_clear_event
//     中断驱动：IRQ12 触发时读 0x60，解析 3 字节移动/按键包，
//     维护屏幕绝对坐标（受帧缓冲边界裁剪）与按键位掩码。
//     供执行体窗口管理器 (exec.gui) 读取光标位置与点击事件。
//     与 ps2.w 同模式：控制器 0x64/数据 0x60，IRQ12 -> 向量 0x2C。
// ============================================================
w64 MOUSE_CTRL_PORT = 0x64;
w64 MOUSE_DATA_PORT = 0x60;
w64 mouse_x = 0;
w64 mouse_y = 0;
w64 mouse_btn = 0;      // bit0 左键, bit1 右键, bit2 中键
w64 mouse_changed = 0;  // 1=有新事件待上层消费
w64 mouse_init_done = 0;
w64 mouse_cycle = 0;    // 3 字节数据包接收进度（0/1/2）
w8  mouse_bytes[3];

void mouse_wait_out() {
    w64 t = 0;
    while (t < 100000) {
        if ((inb(MOUSE_CTRL_PORT) & 1) != 0) { return; }
        t = t + 1;
    }
}

void mouse_wait_in() {
    w64 t = 0;
    while (t < 100000) {
        if ((inb(MOUSE_CTRL_PORT) & 2) == 0) { return; }
        t = t + 1;
    }
}

// 应用一个完整数据包：更新按键掩码与绝对坐标。
void mouse_apply(w8 flags, w8 dx, w8 dy) {
    mouse_btn = flags & 0x07;
    // 符号扩展：PS/2 位移为 8 位二进制补码（>=128 即为负值）。
    w64 mdx = dx;
    if (mdx >= 128) { mdx = mdx - 256; }
    w64 mdy = dy;
    if (mdy >= 128) { mdy = mdy - 256; }
    mdy = 0 - mdy;   // PS/2 正向为屏幕上移，反转为屏幕坐标（下移为正）
    w64 nx = mouse_x + mdx;
    w64 ny = mouse_y + mdy;
    if (nx < 0) { nx = 0; }
    if (ny < 0) { ny = 0; }
    if (fb_width > 0 && nx >= fb_width) { nx = fb_width - 1; }
    if (fb_height > 0 && ny >= fb_height) { ny = fb_height - 1; }
    mouse_x = nx;
    mouse_y = ny;
    mouse_changed = 1;
}

@interrupt void mouse_irq_handler() {
    // bit0=输出缓冲有数据, bit5=来自辅助设备（鼠标）。
    w8 status = inb(MOUSE_CTRL_PORT);
    if ((status & 0x01) != 0 && (status & 0x20) != 0) {
        w8 data = inb(MOUSE_DATA_PORT);
        if (mouse_cycle == 0) {
            // 首字节 bit3 恒为 1，用于对齐数据包边界。
            if ((data & 0x08) != 0) {
                mouse_bytes[0] = data;
                mouse_cycle = 1;
            }
        } else if (mouse_cycle == 1) {
            mouse_bytes[1] = data;
            mouse_cycle = 2;
        } else {
            mouse_bytes[2] = data;
            mouse_cycle = 0;
            mouse_apply(mouse_bytes[0], mouse_bytes[1], mouse_bytes[2]);
        }
    }
    outb(0xA0, 0x20);   // 从片 EOI（IRQ12）
    pic_eoi();          // 主片 EOI
}

void mouse_init() {
    if (mouse_init_done != 0) { return; }
    // 使能辅助设备（PS/2 鼠标）。
    outb(MOUSE_CTRL_PORT, 0xA8);
    mouse_wait_in();
    // 读配置字节，置位 IRQ1(bit0) 与 IRQ12(bit1) 中断使能。
    outb(MOUSE_CTRL_PORT, 0x20);
    mouse_wait_out();
    w8 cfg = inb(MOUSE_DATA_PORT);
    outb(MOUSE_CTRL_PORT, 0x60);
    mouse_wait_in();
    outb(MOUSE_DATA_PORT, cfg | 0x03);
    mouse_wait_in();
    // 向鼠标发送 0xF4（使能数据上报）。
    outb(MOUSE_CTRL_PORT, 0xD4);
    mouse_wait_in();
    outb(MOUSE_DATA_PORT, 0xF4);
    mouse_wait_in();
    // 打开从片 IRQ12（bit4 清 0）。
    outb(0xA1, inb(0xA1) & 0xEF);
    isr(mouse_irq_handler, 0x2C);
    mouse_init_done = 1;
    serial_puts("[mouse] IRQ12 installed\n");
}

w64 mouse_get_x() { return mouse_x; }
w64 mouse_get_y() { return mouse_y; }
w64 mouse_get_btn() { return mouse_btn; }
w64 mouse_has_event() { return mouse_changed; }
void mouse_clear_event() { mouse_changed = 0; }
