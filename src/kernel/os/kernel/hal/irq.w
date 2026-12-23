// ============================================================
// [HAL] IRQ Default Handlers 中断请求默认路由（IRQ2..IRQ15）
//     IRQ0(PIT) / IRQ1(PS/2) 已分别在 kstart.w 与 ps2.w 挂载。
//     其余 IRQ（串口/IDE/AHCI/e1000 当前均为轮询模式）统一挂默认处理：
//     仅做 EOI 应答后返回，避免设备偶发中断因 IDT 空项而 #GP 崩溃。
//     从设备 RTC(IRQ8)、IDE(IRQ14/15) 等中断可在此逐项替换为真实处理。
//     依赖语言内建 isr，依赖 hal.intr 的 pic_eoi。
// ============================================================

void irq_eoi_slave() {
    outb(0xA0, 0x20);   // 从片 EOI
    pic_eoi();          // 主片 EOI
}

@interrupt void irq_default_master() { pic_eoi(); }
@interrupt void irq_default_slave()  { irq_eoi_slave(); }

void irq_init() {
    // 主片 IRQ2..IRQ7 -> 向量 0x22..0x27
    isr(irq_default_master, 0x22);
    isr(irq_default_master, 0x23);
    isr(irq_default_master, 0x24);
    isr(irq_default_master, 0x25);
    isr(irq_default_master, 0x26);
    isr(irq_default_master, 0x27);
    // 从片 IRQ8..IRQ15 -> 向量 0x28..0x2F
    isr(irq_default_slave, 0x28);
    isr(irq_default_slave, 0x29);
    isr(irq_default_slave, 0x2A);
    isr(irq_default_slave, 0x2B);
    isr(irq_default_slave, 0x2C);
    isr(irq_default_slave, 0x2D);
    isr(irq_default_slave, 0x2E);
    isr(irq_default_slave, 0x2F);
    serial_puts("[irq] default IRQ handlers installed\n");
}