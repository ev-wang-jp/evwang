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

