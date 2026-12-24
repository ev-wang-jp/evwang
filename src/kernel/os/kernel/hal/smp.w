// ============================================================
// [HAL] SMP / APIC 多核启动与中断管理
// 9.16 smp：ACPI MADT 枚举 + LAPIC 初始化 + CPU 拓扑收集 + APIC 驱动。
//     HAL API: hal_acpi_madt_get / hal_lapic_init_cpu / hal_ioapic_redirect / hal_smp_start_aps
//     ACPI RSD PTR: 扫描 0xE0000-0xFFFFF，每 16 字节，signature "RSD PTR "。
//     MADT signature = "APIC"，local APIC address 在 offset 0x2C-0x2F。
//     LAPIC MMIO 默认 0xFEE00000（Intel 规范），但必须以 MADT 为准。
//     IOAPIC 地址在 MADT IO APIC entry（type=1），VMware 上一般 0xFEC00000。
//     简化版：只做 ACPI 扫描 + LAPIC 启用 + CPU 数收集，真正 AP 启动需汇编 trampoline。
// ============================================================
w64 smp_cpu_count = 1;
w64 smp_bsp_id = 0;
w64 smp_cpu_ids[64];
w64 smp_lapic_base = 0xFEE00000;
w64 smp_ioapic_base = 0;
w64 smp_ioapic_found = 0;
w64 smp_apic_ready = 0;

w64 acpi_rsdp_find() {
    w64 i = 0xE0000;
    while (i < 0x100000) {
        if (mem32(i + 0) == 0x20445352 && mem32(i + 4) == 0x20525450) {
            w8 cksum = 0;
            w64 j = 0;
            while (j < 20) { cksum = cksum + mem8(i + j); j = j + 1; }
            if (cksum == 0) { return i; }
        }
        i = i + 16;
    }
    return 0;
}

w64 acpi_checksum(w64 base, w64 len) {
    w8 c = 0;
    w64 i = 0;
    while (i < len) { c = c + mem8(base + i); i = i + 1; }
    return c == 0;
}

w64 acpi_find_table(w64 root, w64 sig) {
    w64 oem_rev = mem32(root + 0x08);
    w64 rsdt_addr;
    if (oem_rev >= 2) {
        rsdt_addr = mem64(root + 24);
    } else {
        rsdt_addr = mem32(root + 16);
    }
    w64 tlen = mem32(rsdt_addr + 4);
    w64 count = (tlen - 36) / 8;
    w64 i = 0;
    while (i < count) {
        w64 taddr;
        if (oem_rev >= 2) {
            taddr = mem64(rsdt_addr + 36 + i * 8);
        } else {
            taddr = mem32(rsdt_addr + 36 + i * 8);
        }
        if (taddr == 0) { i = i + 1; continue; }
        if (mem32(taddr) == sig) {
            if (acpi_checksum(taddr, mem32(taddr + 4))) { return taddr; }
        }
        i = i + 1;
    }
    return 0;
}

void smp_parse_madt(w64 madt) {
    w64 lapic_addr = mem32(madt + 0x2C);
    w64 flags = mem32(madt + 0x30);
    smp_lapic_base = lapic_addr & 0xFFFFFFFFFFE00000;
    smp_cpu_count = 0;
    w64 offset = 0x34;
    w64 total = mem32(madt + 4);
    while (offset < total) {
        w8 entry_type = mem8(madt + offset);
        w8 entry_len = mem8(madt + offset + 1);
        if (entry_len == 0) { break; }
        if (entry_type == 0) {
            w8 apic_id = mem8(madt + offset + 3);
            w32 eflags = mem32(madt + offset + 4);
            if ((eflags & 1) != 0) {
                if (smp_cpu_count < 64) {
                    smp_cpu_ids[smp_cpu_count] = apic_id;
                    smp_cpu_count = smp_cpu_count + 1;
                }
            }
        } else if (entry_type == 1) {
            w64 ioapic_addr = mem32(madt + offset + 4);
            smp_ioapic_base = ioapic_addr;
            smp_ioapic_found = 1;
        }
        offset = offset + entry_len;
    }
    serial_puts("[smp] LAPIC="); serial_hex(smp_lapic_base);
    serial_puts(" CPUs="); serial_hex(smp_cpu_count);
    serial_puts(" IOAPIC="); serial_hex(smp_ioapic_base); serial_crlf();
}

w8 lapic_readb(w64 off) { return mem8(smp_lapic_base + off); }
w16 lapic_readw(w64 off) { return mem16(smp_lapic_base + off); }
w32 lapic_readl(w64 off) { return mem32(smp_lapic_base + off); }
void lapic_writel(w64 off, w32 v) { mem32(smp_lapic_base + off, v); }

w64 lapic_get_id() { return (lapic_readl(0x20) >> 24) & 0xFF; }

void lapic_init_bsp() {
    w32 svr = lapic_readl(0xF0);
    lapic_writel(0xF0, svr | 0x100);
    lapic_writel(0xB0, 0);
    lapic_writel(0xD0, 0xFFFFFFFF);
    lapic_writel(0xE0, 0xFFFFFFFF);
    smp_apic_ready = 1;
    serial_puts("[smp] BSP LAPIC ID="); serial_hex(lapic_get_id()); serial_crlf();
}

void ioapic_init() {
    if (smp_ioapic_found == 0) { return; }
    w64 base = smp_ioapic_base;
    serial_puts("[ioapic] base="); serial_hex(base); serial_crlf();
    w64 i = 0;
    while (i < 16) {
        mem32(base + 0, 1);
        mem32(base + 0, i);
        mem32(base + 0, 0);
        mem32(base + 10, 0x00010000 | i);
        mem32(base + 0, 1);
        mem32(base + 0, i + 1);
        mem32(base + 10, 0x00010000 | (i + 1));
        i = i + 2;
    }
}

// ---- LAPIC IPI 发送（用于 SMP 从核唤醒） ----
// ICR 寄存器布局（64 位，拆成两个 32 位寄存器访问）：
//   offset 0x30 (ICR_LOW): vector(0-7) | delivery_mode(8-10) | dest_mode(11) |
//                         level(14) | trigger(15) | shorthand(16-17)
//   offset 0x34 (ICR_HIGH): dest_id(24-31)
// delivery_mode: 000=Fixed, 001=Lowest, 010=SMI, 100=NMI, 101=INIT, 110=STARTUP(SIPI)
void lapic_ipi_wait() {
    while ((lapic_readl(0x30) & 0x1000) != 0) { }
}

void lapic_send_ipi(w8 dest_apic_id, w8 vector, w32 delivery_mode) {
    lapic_ipi_wait();
    // 高 32 位：目标 APIC ID
    lapic_writel(0x34, (w32)dest_apic_id << 24);
    // 低 32 位：vector + delivery_mode + level=1(assert) + trigger=edge
    w32 low = (w32)(vector & 0xFF) | (delivery_mode << 8) | (1 << 14);
    lapic_writel(0x30, low);
    lapic_ipi_wait();
}

// 唤醒从核 AP 的标准序列：INIT -> 1ms delay -> SIPI -> 200us delay -> SIPI
// trampoline 物理地址 = 0x1000（低 1MB 以下，16 位 real-mode 可寻址）
w64 smp_trampoline_phys = 0x1000;

// AP 栈空间：最多 8 个从核，每个 4KB
w8 ap_stacks[32768];

// ---- SMP trampoline 机器码 ----
// 布局（物理地址 0x1000）：
//   +0x00  16-bit real mode 代码（cli → 切 protected mode）
//   +0x20  32-bit protected mode 代码（PAE → CR3 → EFER.LME → PG）
//   +0x40  64-bit long mode 代码（设栈 → call ap_entry_64 → hlt loop）
//   +0x60  临时 GDT（NULL + 32-bit code + data + 64-bit code）
//   +0x80  GDT 描述符（limit=31, base=0x1060）
//   +0x8A  bridge_cr3   (8B, 运行时填充 = kernel_pml4)
//   +0x92  bridge_stack (8B, 运行时填充 = AP 栈顶)
//   +0x9A  bridge_entry (8B, 运行时填充 = &ap_entry_64)

void smp_trampoline_build() {
    w64 t = smp_trampoline_phys;

    // ---- 16-bit real mode（CS=0x0100, IP=0, 物理地址=0x1000）----
    mem8(t + 0x00, 0xFA);                       // cli
    mem8(t + 0x01, 0x31); mem8(t + 0x02, 0xC0); // xor ax, ax
    mem8(t + 0x03, 0x8E); mem8(t + 0x04, 0xD8); // mov ds, ax
    mem8(t + 0x05, 0x8E); mem8(t + 0x06, 0xC0); // mov es, ax
    mem8(t + 0x07, 0x8E); mem8(t + 0x08, 0xD0); // mov ss, ax
    mem8(t + 0x09, 0xBC);                        // mov sp, 0x7000
    mem8(t + 0x0A, 0x00); mem8(t + 0x0B, 0x70);
    mem8(t + 0x0C, 0x0F); mem8(t + 0x0D, 0x01); // lgdt [0x1080]
    mem8(t + 0x0E, 0x16);
    mem8(t + 0x0F, 0x80); mem8(t + 0x10, 0x10);
    mem8(t + 0x11, 0x0F); mem8(t + 0x12, 0x20); // mov eax, cr0
    mem8(t + 0x13, 0xC0);
    mem8(t + 0x14, 0x83); mem8(t + 0x15, 0xC8); // or al, 1
    mem8(t + 0x16, 0x01);
    mem8(t + 0x17, 0x0F); mem8(t + 0x18, 0x22); // mov cr0, eax
    mem8(t + 0x19, 0xC0);
    mem8(t + 0x1A, 0xEA);                        // jmp 0x08:0x0020
    mem8(t + 0x1B, 0x20); mem8(t + 0x1C, 0x00);
    mem8(t + 0x1D, 0x08); mem8(t + 0x1E, 0x00);

    // ---- 32-bit protected mode（selector 0x08 = 32-bit code）----
    w64 p = t + 0x20;
    mem8(p + 0x00, 0x66); mem8(p + 0x01, 0xB8); // mov ax, 0x10
    mem8(p + 0x02, 0x10); mem8(p + 0x03, 0x00);
    mem8(p + 0x04, 0x8E); mem8(p + 0x05, 0xD8); // mov ds, ax
    mem8(p + 0x06, 0x8E); mem8(p + 0x07, 0xC0); // mov es, ax
    mem8(p + 0x08, 0x8E); mem8(p + 0x09, 0xD0); // mov ss, ax
    mem8(p + 0x0A, 0x8E); mem8(p + 0x0B, 0xE0); // mov fs, ax
    mem8(p + 0x0C, 0x8E); mem8(p + 0x0D, 0xE8); // mov gs, ax
    mem8(p + 0x0E, 0x0F); mem8(p + 0x0F, 0x20); // mov eax, cr4
    mem8(p + 0x10, 0xE0);
    mem8(p + 0x11, 0x0D);                        // or eax, 0x20 (PAE)
    mem8(p + 0x12, 0x20); mem8(p + 0x13, 0x00);
    mem8(p + 0x14, 0x00); mem8(p + 0x15, 0x00);
    mem8(p + 0x16, 0x0F); mem8(p + 0x17, 0x22); // mov cr4, eax
    mem8(p + 0x18, 0xE0);
    mem8(p + 0x19, 0xA1);                        // mov eax, [0x108A] (bridge_cr3)
    mem8(p + 0x1A, 0x8A); mem8(p + 0x1B, 0x10);
    mem8(p + 0x1C, 0x00); mem8(p + 0x1D, 0x00);
    mem8(p + 0x1E, 0x0F); mem8(p + 0x1F, 0x22); // mov cr3, eax
    mem8(p + 0x20, 0xD8);
    mem8(p + 0x21, 0xB9);                        // mov ecx, 0xC0000080
    mem8(p + 0x22, 0x80); mem8(p + 0x23, 0x00);
    mem8(p + 0x24, 0x00); mem8(p + 0x25, 0xC0);
    mem8(p + 0x26, 0x0F); mem8(p + 0x27, 0x32); // rdmsr
    mem8(p + 0x28, 0x0D);                        // or eax, 0x100 (EFER.LME)
    mem8(p + 0x29, 0x00); mem8(p + 0x2A, 0x01);
    mem8(p + 0x2B, 0x00); mem8(p + 0x2C, 0x00);
    mem8(p + 0x2D, 0x0F); mem8(p + 0x2E, 0x30); // wrmsr
    mem8(p + 0x2F, 0x0F); mem8(p + 0x30, 0x20); // mov eax, cr0
    mem8(p + 0x31, 0xC0);
    mem8(p + 0x32, 0x0D);                        // or eax, 0x80000000 (PG)
    mem8(p + 0x33, 0x00); mem8(p + 0x34, 0x00);
    mem8(p + 0x35, 0x00); mem8(p + 0x36, 0x80);
    mem8(p + 0x37, 0x0F); mem8(p + 0x38, 0x22); // mov cr0, eax
    mem8(p + 0x39, 0xC0);
    mem8(p + 0x3A, 0xEA);                        // jmp 0x18:0x00000040
    mem8(p + 0x3B, 0x40); mem8(p + 0x3C, 0x00);
    mem8(p + 0x3D, 0x00); mem8(p + 0x3E, 0x00);
    mem8(p + 0x3F, 0x18); mem8(p + 0x40, 0x00);

    // ---- 64-bit long mode（selector 0x18 = 64-bit code）----
    w64 l = t + 0x40;
    mem8(l + 0x00, 0x48); mem8(l + 0x01, 0xA1); // mov rax, [0x1092] (bridge_stack)
    mem8(l + 0x02, 0x92); mem8(l + 0x03, 0x10);
    mem8(l + 0x04, 0x00); mem8(l + 0x05, 0x00);
    mem8(l + 0x06, 0x48); mem8(l + 0x07, 0x89); // mov rsp, rax
    mem8(l + 0x08, 0xC4);
    mem8(l + 0x09, 0x48); mem8(l + 0x0A, 0xA1); // mov rax, [0x109A] (bridge_entry)
    mem8(l + 0x0B, 0x9A); mem8(l + 0x0C, 0x10);
    mem8(l + 0x0D, 0x00); mem8(l + 0x0E, 0x00);
    mem8(l + 0x0F, 0xFF); mem8(l + 0x10, 0xD0); // call rax
    mem8(l + 0x11, 0xFA);                        // cli
    mem8(l + 0x12, 0xF4);                        // hlt
    mem8(l + 0x13, 0xEB); mem8(l + 0x14, 0xFE); // jmp -2 (hlt loop)

    // ---- 临时 GDT（0x1060）----
    w64 g = t + 0x60;
    mem64(g + 0x00, 0);                          // NULL
    mem64(g + 0x08, 0x00CF9A0000FFFF);           // 32-bit code (D=1,G=1)
    mem64(g + 0x10, 0x00CF920000FFFF);           // data
    mem64(g + 0x18, 0x00AF9A0000FFFF);           // 64-bit code (L=1,G=1)

    // ---- GDT 描述符（0x1080）----
    mem16(t + 0x80, 31);                         // limit = 4*8-1
    mem32(t + 0x82, (w32)(t + 0x60));            // base = 0x1060

    // ---- bridge 数据清零（运行时填充）----
    mem64(t + 0x8A, 0);                          // bridge_cr3
    mem64(t + 0x92, 0);                          // bridge_stack
    mem64(t + 0x9A, 0);                          // bridge_entry
}

// AP 进入 64-bit 后的入口（trampoline call 到这里）
void ap_entry_64() {
    w32 svr = lapic_readl(0xF0);
    lapic_writel(0xF0, svr | 0x100);
    serial_puts("[smp] AP online, LAPIC ID=");
    serial_hex(lapic_get_id());
    serial_crlf();
    while (1) { asm("hlt"); }
}

void smp_start_one_ap(w8 apic_id, w64 ap_idx) {
    serial_puts("[smp] waking AP id="); serial_hex(apic_id); serial_crlf();

    // 填充 bridge 数据（每个 AP 用独立栈）
    w64 t = smp_trampoline_phys;
    mem64(t + 0x8A, kernel_pml4);
    mem64(t + 0x92, (w64)(&ap_stacks[ap_idx * 4096 + 4096]));
    mem64(t + 0x9A, (w64)&ap_entry_64);

    // 1. INIT IPI（delivery_mode=101 = 0x5）
    lapic_send_ipi(apic_id, 0, 0x5);
    w64 d = 0; while (d < 100000) { d = d + 1; }
    // 2. SIPI #1（delivery_mode=110 = 0x6）
    w8 vector = (w8)(smp_trampoline_phys / 4096);
    lapic_send_ipi(apic_id, vector, 0x6);
    d = 0; while (d < 20000) { d = d + 1; }
    // 3. SIPI #2
    lapic_send_ipi(apic_id, vector, 0x6);
    d = 0; while (d < 20000) { d = d + 1; }
}

void smp_start_aps() {
    if (smp_cpu_count <= 1) {
        serial_puts("[smp] only BSP, no APs to start\n");
        return;
    }
    serial_puts("[smp] building trampoline at "); serial_hex(smp_trampoline_phys); serial_crlf();
    smp_trampoline_build();
    serial_puts("[smp] starting "); serial_hex(smp_cpu_count - 1);
    serial_puts(" APs...\n");
    w64 i = 1;
    while (i < smp_cpu_count) {
        smp_start_one_ap((w8)smp_cpu_ids[i], i - 1);
        i = i + 1;
    }
    serial_puts("[smp] AP wake sequence done\n");
}

void smp_init() {
    w64 rsdp = acpi_rsdp_find();
    if (rsdp == 0) {
        serial_puts("[smp] RSD PTR not found, assume 1 CPU\n");
        smp_cpu_count = 1;
        return;
    }
    serial_puts("[smp] RSDP="); serial_hex(rsdp); serial_crlf();
    w64 madt = acpi_find_table(rsdp, 0x43495041);
    if (madt == 0) {
        serial_puts("[smp] MADT not found\n");
        smp_cpu_count = 1;
        return;
    }
    serial_puts("[smp] MADT="); serial_hex(madt); serial_crlf();
    smp_parse_madt(madt);
    lapic_init_bsp();
    ioapic_init();
    smp_bsp_id = lapic_get_id();
}