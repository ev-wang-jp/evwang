// ============================================================
// [HAL] Core Services HAL 核心原语（串口 + GDT/IDT + PIC/PIT + 中断开关）
// 9. bootx64：机器层（串口/GDT/PIC/PIT/中断开关）
//     HAL API: hal_serial_putc/serial_getc/pic_init/pic_eoi/pit_init
//              hal_pic_enable_irq/hal_pic_disable_irq/hal_cpu_hlt/hal_cpu_pause
// ============================================================
w64 COM1 = 0x3F8;

void cpu_hlt() {
    asm("hlt");
}

void cpu_pause() {
    asm("nop");
}

void serial_init() {
    outb(COM1 + 1, 0);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x01);
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}

void serial_putc(w8 c) {
    w64 i = 0;
    while (i < 1000) {
        w64 lsr = inb(COM1 + 5);
        if ((lsr & 0x20) != 0) { break; }
        i = i + 1;
    }
    outb(COM1, c);
}

void serial_puts(wstring s) {
    w64 i = 0;
    while (s[i] != 0) {
        serial_putc(s[i]);
        i = i + 1;
    }
}

void serial_hex(w64 v) {
    wstring HEX = "0123456789ABCDEF";
    w64 i = 0;
    while (i < 16) {
        w64 nib = (v >> ((15 - i) * 4)) & 0xF;
        serial_putc(HEX[nib]);
        i = i + 1;
    }
}

w64 serial_data_ready() {
    return inb(COM1 + 5) & 1;
}

w8 serial_getc() {
    while (serial_data_ready() == 0) {
        cpu_pause();
    }
    return inb(COM1);
}