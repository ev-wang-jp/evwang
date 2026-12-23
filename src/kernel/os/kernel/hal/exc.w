// ============================================================
// [HAL] Exception Handlers 异常处理（x86-64 全部 CPU 异常）
//     覆盖向量 0x00..0x15（#PF 0x0E 由执行体 mem.w 的 COW 处理，此处不重复注册）。
//     任何未预期的异常都会进入 exc_panic：打印异常名/向量/CR2 后停机，
//     避免 CPU 因 IDT 项为空而 #GP / 三重故障静默重启。
//     依赖语言内建 read_cr2 / isr / asm(hlt/cli)。
// ============================================================

void exc_panic(w64 vec, wstring name) {
    asm("cli");
    kputs("\n[EXC] PANIC: ");
    kputs(name);
    kputs(" (vec=0x");
    kput_hex(vec);
    kputs(") cr2=0x");
    kput_hex(read_cr2());
    kputs("\n[EXC] system halted.\n");
    while (1) {
        asm("hlt");
    }
}

// ---- 故障类（fault，可恢复；本内核统一停机）----
@interrupt void exc_divide()      { exc_panic(0x00, "#DE divide error"); }
@interrupt void exc_debug()       { exc_panic(0x01, "#DB debug"); }
@interrupt void exc_nmi()         { exc_panic(0x02, "NMI non-maskable interrupt"); }
@interrupt void exc_breakpoint()  { exc_panic(0x03, "#BP breakpoint"); }
@interrupt void exc_overflow()    { exc_panic(0x04, "#OF overflow"); }
@interrupt void exc_bound()       { exc_panic(0x05, "#BR bound range exceeded"); }
@interrupt void exc_invopcode()   { exc_panic(0x06, "#UD invalid opcode"); }
@interrupt void exc_nodev()       { exc_panic(0x07, "#NM device not available"); }
@interrupt_err void exc_doublefault() { exc_panic(0x08, "#DF double fault"); }
@interrupt void exc_cso()         { exc_panic(0x09, "coprocessor segment overrun"); }
@interrupt_err void exc_invtss()      { exc_panic(0x0A, "#TS invalid TSS"); }
@interrupt_err void exc_noseg()       { exc_panic(0x0B, "#NP segment not present"); }
@interrupt_err void exc_ssfault()     { exc_panic(0x0C, "#SS stack segment fault"); }
@interrupt_err void exc_gpfault() {
    // #GP 带错误码，CPU 在压入 RFLAGS/CS/RIP 后再压错误码（共 4 qword），
    // 故栈帧比无错误码中断整体下移 8 字节：
    //   [rbp+80]=err [rbp+88]=rip [rbp+96]=cs [rbp+104]=rflags
    w64 err = saved_reg(9);
    w64 rip = saved_reg(10);
    w64 cs  = saved_reg(11);
    w64 rfl = saved_reg(12);
    asm("cli");
    kputs("\n[EXC] PANIC: #GP general protection fault\n");
    kputs("[EXC] err=0x"); kput_hex(err);
    kputs(" rip=0x"); kput_hex(rip);
    kputs(" cs=0x"); kput_hex(cs);
    kputs(" rfl=0x"); kput_hex(rfl);
    kputs("\n[EXC] system halted.\n");
    while (1) { asm("hlt"); }
}

// ---- 处理器扩展异常 ----
@interrupt void exc_x87()         { exc_panic(0x10, "#MF x87 FPU error"); }
@interrupt_err void exc_align()       { exc_panic(0x11, "#AC alignment check"); }
@interrupt void exc_machinecheck(){ exc_panic(0x12, "#MC machine check"); }
@interrupt void exc_simd()        { exc_panic(0x13, "#XM SIMD FP exception"); }
@interrupt void exc_virt()        { exc_panic(0x14, "#VE virtualization exception"); }
@interrupt_err void exc_control()     { exc_panic(0x15, "#CP control protection"); }

void exc_init() {
    isr(exc_divide, 0x00);
    isr(exc_debug, 0x01);
    isr(exc_nmi, 0x02);
    isr(exc_breakpoint, 0x03);
    isr(exc_overflow, 0x04);
    isr(exc_bound, 0x05);
    isr(exc_invopcode, 0x06);
    isr(exc_nodev, 0x07);
    isr(exc_doublefault, 0x08);
    isr(exc_cso, 0x09);
    isr(exc_invtss, 0x0A);
    isr(exc_noseg, 0x0B);
    isr(exc_ssfault, 0x0C);
    isr(exc_gpfault, 0x0D);
    isr(exc_x87, 0x10);
    isr(exc_align, 0x11);
    isr(exc_machinecheck, 0x12);
    isr(exc_simd, 0x13);
    isr(exc_virt, 0x14);
    isr(exc_control, 0x15);
    serial_puts("[exc] all x86 exceptions installed\n");
}