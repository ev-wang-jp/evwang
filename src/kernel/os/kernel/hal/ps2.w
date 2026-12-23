// ============================================================
// [HAL] Input PS/2 键盘驱动
// 9.1 ps2kbd：真实 PS/2 键盘（IRQ1，扫描码集合1）。
//     HAL API: hal_kbd_irq_register / hal_kbd_getc
//     中断驱动：IRQ1 触发时读 0x60，翻译为 ASCII 放环形缓冲。
//     shell 的 kbd_getc() 阻塞取字符。
// ============================================================
w64 KBD_CTRL_PORT = 0x64;
w64 KBD_DATA_PORT = 0x60;
w64 KBD_BUFFER_SIZE = 256;
w8 kbd_buf[256];
w64 kbd_head = 0;
w64 kbd_tail = 0;
w64 kbd_init_done = 0;
w64 kbd_shift = 0;
w64 kbd_ctrl = 0;
w64 kbd_alt = 0;

void kbd_wait_out() {
    w64 t = 0;
    while (t < 100000) {
        if ((inb(KBD_CTRL_PORT) & 1) != 0) { return; }
        t = t + 1;
    }
}

void kbd_wait_in() {
    w64 t = 0;
    while (t < 100000) {
        if ((inb(KBD_CTRL_PORT) & 2) == 0) { return; }
        t = t + 1;
    }
}

w8 kbd_translate_one(w8 sc) {
    w8 caps = 0;
    w8 s = 0;
    if (kbd_shift != 0 || caps != 0) { s = 1; }
    if (sc == 0x1C) return 13;
    if (sc == 0x0E) return 8;
    if (sc == 0x39) return 32;
    if (sc == 0x01) return 27;
    if (sc == 0x0F) return 9;
    if (sc >= 0x02 && sc <= 0x0B) {
        w8 digits[] = {'1','2','3','4','5','6','7','8','9','0'};
        w8 shifted[] = {'!','@','#','$','%','^','&','*','(',')'};
        return s ? shifted[sc - 0x02] : digits[sc - 0x02];
    }
    if (sc == 0x0C) { return s ? '_' : '-'; }
    if (sc == 0x0D) { return s ? '+' : '='; }
    if (sc >= 0x1E && sc <= 0x26) {
        w8 letters[] = {'a','s','d','f','g','h','j','k','l'};
        w8 c = letters[sc - 0x1E];
        return s ? (c - 32) : c;
    }
    if (sc == 0x10) { return s ? 'Q' : 'q'; }
    if (sc == 0x11) { return s ? 'W' : 'w'; }
    if (sc == 0x12) { return s ? 'E' : 'e'; }
    if (sc == 0x13) { return s ? 'R' : 'r'; }
    if (sc == 0x14) { return s ? 'T' : 't'; }
    if (sc == 0x15) { return s ? 'Y' : 'y'; }
    if (sc == 0x16) { return s ? 'U' : 'u'; }
    if (sc == 0x17) { return s ? 'I' : 'i'; }
    if (sc == 0x18) { return s ? 'O' : 'o'; }
    if (sc == 0x19) { return s ? 'P' : 'p'; }
    if (sc == 0x1A) { return s ? '{' : '['; }
    if (sc == 0x1B) { return s ? '}' : ']'; }
    if (sc == 0x2C) { return s ? 'Z' : 'z'; }
    if (sc == 0x2D) { return s ? 'X' : 'x'; }
    if (sc == 0x2E) { return s ? 'C' : 'c'; }
    if (sc == 0x2F) { return s ? 'V' : 'v'; }
    if (sc == 0x30) { return s ? 'B' : 'b'; }
    if (sc == 0x31) { return s ? 'N' : 'n'; }
    if (sc == 0x32) { return s ? 'M' : 'm'; }
    if (sc == 0x33) { return s ? '<' : ','; }
    if (sc == 0x34) { return s ? '>' : '.'; }
    if (sc == 0x35) { return s ? '?' : '/'; }
    if (sc == 0x27) { return s ? ':' : ';'; }
    if (sc == 0x28) { return s ? '"' : 39; }
    if (sc == 0x2B) { return s ? '|' : 92; }
    if (sc == 0x29) { return s ? '~' : '`'; }
    return 0;
}

void kbd_enqueue(w8 c) {
    kbd_buf[kbd_head] = c;
    kbd_head = (kbd_head + 1) % KBD_BUFFER_SIZE;
}

w8 kbd_dequeue() {
    if (kbd_head == kbd_tail) { return 0; }
    w8 c = kbd_buf[kbd_tail];
    kbd_tail = (kbd_tail + 1) % KBD_BUFFER_SIZE;
    return c;
}

@interrupt void kbd_irq_handler() {
    w8 sc = inb(KBD_DATA_PORT);
    if ((sc & 0x80) != 0) {
        w8 brk = sc & 0x7F;
        if (brk == 0x2A || brk == 0x36) { kbd_shift = 0; }
        if (brk == 0x1D) { kbd_ctrl = 0; }
        if (brk == 0x38) { kbd_alt = 0; }
        return;
    }
    if (sc == 0x2A || sc == 0x36) { kbd_shift = 1; return; }
    if (sc == 0x1D) { kbd_ctrl = 1; return; }
    if (sc == 0x38) { kbd_alt = 1; return; }
    if (sc == 0x54) { kbd_alt = 1; return; }
    w8 c = kbd_translate_one(sc);
    if (c != 0) { kbd_enqueue(c); }
}

void kbd_init() {
    outb(KBD_CTRL_PORT, 0xAD);
    kbd_wait_in();
    outb(KBD_CTRL_PORT, 0xA8);
    kbd_wait_in();
    outb(KBD_CTRL_PORT, 0x20);
    kbd_wait_out();
    w8 status = inb(KBD_DATA_PORT);
    outb(KBD_CTRL_PORT, 0x60);
    kbd_wait_in();
    outb(KBD_DATA_PORT, status | 0x01);
    kbd_wait_in();
    outb(0x21, (inb(0x21) & 0xFD));
    isr(kbd_irq_handler, 0x21);
    kbd_init_done = 1;
    serial_puts("[kbd] IRQ1 installed\n");
}

w8 kbd_getc_block() {
    while (1) {
        if (kbd_head != kbd_tail) {
            return kbd_dequeue();
        }
        if (serial_data_ready() != 0) {
            return serial_getc();
        }
        cpu_pause();
    }
}

