// std/serial.w — 标准库：串口（仅 WOS 裸机 / 内核态生效）
// 通过语言内建 inb/outb 直读 UART 寄存器。
// 宿主模式 import 时：inb/outb 被编译器 stub 为空函数，串口操作静默失效。

// COM1 基址
w64 _s_base = 0x3F8;

// 内建：读/写 I/O 端口（编译器识别为 x86 inb/outb 指令，宿主模式下 stub）
w8  inb(w64 port);
wvoid outb(w64 port, w8 val);

// 初始化 COM1：115200 8N1，FIFO 使能并清空
wvoid serial_init() {
    outb(_s_base + 1, 0);          // 关中断
    outb(_s_base + 3, 0x80);       // DLAB=1
    outb(_s_base + 0, 0x01);       // 分频低（115200）
    outb(_s_base + 1, 0x00);       // 分频高
    outb(_s_base + 3, 0x03);       // 8N1，DLAB=0
    outb(_s_base + 2, 0xC7);       // FIFO 使能、清收发 FIFO
    outb(_s_base + 4, 0x0B);       // IRQ 使能，RTS/DSR
}

// 输出单个字符（忙等发送缓冲空）
wvoid serial_putc(w32 c) {
    while ((inb(_s_base + 5) & 0x20) == 0) { }
    outb(_s_base, w8(c));
}

// 输出以 \0 结尾的字符串
wvoid serial_puts(wstring s) {
    w32 i = 0;
    while (s[i] != 0) {
        serial_putc(s[i]);
        i = i + 1;
    }
}

// 定宽十六进制打印（digits 位，最多 16 位）
wvoid serial_hex(uw64 v, w32 digits) {
    wstring HEX = "0123456789ABCDEF";
    if (digits <= 0) return;
    if (digits > 16) digits = 16;
    w32 sh = (digits - 1) * 4;
    while (sh >= 0) {
        uw64 d = (v >> sh) & 0xF;
        serial_putc(HEX[d]);
        sh = sh - 4;
    }
}

// 非阻塞读：有数据返回 0..255，无数据返回 -1
w32 serial_readc() {
    if ((inb(_s_base + 5) & 1) == 0) return -1;
    return inb(_s_base);
}