void serial_crlf() {
    serial_putc(13);
    serial_putc(10);
}

w8 gdt_bytes[56];
w8 gdt_desc[10];
w8 gdt_ready = 0;

w8 tss_bytes[104];
w8 kintr_stack[8192];

void fill_tss_desc() {
    w64 base = &tss_bytes;
    mem16(gdt_bytes + 40, 103);
    mem8(gdt_bytes + 42, base & 0xFF);
    mem8(gdt_bytes + 43, (base >> 8) & 0xFF);
    mem8(gdt_bytes + 44, (base >> 16) & 0xFF);
    mem8(gdt_bytes + 45, 0x89);
    mem8(gdt_bytes + 46, 0x00);
    mem8(gdt_bytes + 47, (base >> 24) & 0xFF);
    mem32(gdt_bytes + 48, base >> 32);
    mem32(gdt_bytes + 52, 0);
}

void load_gdt() {
    mem64(gdt_bytes + 0, 0);
    mem64(gdt_bytes + 8, 0x00AF9A0000000000);
    mem64(gdt_bytes + 16, 0x00CF92000000FFFF);
    mem64(gdt_bytes + 24, 0x00AFFA0000000000);
    mem64(gdt_bytes + 32, 0x00CFF2000000FFFF);
    fill_tss_desc();
    mem16(gdt_desc + 0, 55);
    mem64(gdt_desc + 2, &gdt_bytes);
    lgdt(&gdt_desc);
    gdt_ready = 1;
}

void load_tss() {
    mem64(tss_bytes + 4, &kintr_stack + 8192);
    mem16(tss_bytes + 102, 104);
    ltr(0x28);
}

// 更新 TSS.RSP0：上下文切换时指向目标任务独立内核栈顶，
// 避免多个用户进程从 ring3 进入 ring0 时复用同一内核栈互相覆盖。
void tss_set_rsp0(w64 sp) {
    mem64(tss_bytes + 4, sp);
}

void init_idt() {
    lidt();
}

void pic_init() {
    outb(0x20, 0x11);
    outb(0x21, 0x20);
    outb(0x21, 0x04);
    outb(0x21, 0x01);
    outb(0xA0, 0x11);
    outb(0xA1, 0x28);
    outb(0xA1, 0x02);
    outb(0xA1, 0x01);
    outb(0x21, 0xFE);
    outb(0xA1, 0xFF);
}

void pic_eoi() {
    outb(0x20, 0x20);
}

void pit_init(w64 hz) {
    w64 divisor = 1193182 / hz;
    outb(0x43, 0x36);
    outb(0x40, divisor & 0xFF);
    outb(0x40, (divisor >> 8) & 0xFF);
}

void enable_irq() {
    asm("sti");
}

void disable_irq() {
    asm("cli");
}