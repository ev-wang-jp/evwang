// ============================================================
// [HAL] Storage AHCI SATA 控制器
// 9.3 ahci_sata：AHCI SATA 控制器（PCI class 0x0106）。
//     HAL API: hal_ahci_read_sector
//     比 IDE 更快、支持 LBA48 (2TB+)、原生命令队列 NCQ。
//     简化版：PIO/DMA 模式下用原生 AHCI FIS 读/写扇区。
//     PCI scan: bus=0, dev 0-31, class code = 0x0106xx。
//     HBA CAP: offset 0x000 (bits 29=64bit DMA, 24=NCQ, 20=SATA III, 13-16=ports)
//     Port N base = 0x80 + N * 0x80。
//     每个 port 需分配: Command List (4KB), FIS (256B), PRDT (每 command slot 16B entries)
// ============================================================
w64 ahci_found = 0;
w64 ahci_mmio_base = 0;
w64 ahci_port_count = 0;
w64 ahci_port_present[32];
w64 ahci_port_base[32];
w64 ahci_port_cmd[32];
w64 ahci_port_fis[32];
w64 ahci_port_prdt[32];
w64 ahci_sector_count[32];
w64 ahci_port_enabled = 0;

// AHCI 专用 DMA 内存池：32 端口 × 8KB 步长 + 8KB 对齐余量。
// 独立于 mmu 页表池 pg_pool，避免命令表/FIS/IDENTIFY 缓冲覆盖内核活动页表，
// 且保证 32 端口全部分配时也不会越界。
w8 ahci_dma_pool[32 * 0x2000 + 0x2000];

w64 ahci_hba_read(w64 off) { return mem32(ahci_mmio_base + off); }
void ahci_hba_write(w64 off, w32 v) { mem32(ahci_mmio_base + off, v); }

w64 ahci_port_read(w64 port, w64 off) { return mem32(ahci_port_base[port] + off); }
void ahci_port_write(w64 port, w64 off, w32 v) { mem32(ahci_port_base[port] + off, v); }

w64 ahci_find_pci() {
    w64 bus = 0;
    w64 dev = 0;
    while (dev < 32) {
        w64 hdr = pci_cfg_read32(bus, dev, 0, 0);
        w64 cc = pci_cfg_read32(bus, dev, 0, 0x09);
        w64 cc_full = pci_cfg_read32(bus, dev, 0, 0x08);
        w8 c0 = cc & 0xFF;
        w8 c1 = (cc >> 8) & 0xFF;
        if (c0 == 0x01 && c1 == 0x06) {
            w64 bar5 = pci_cfg_read32(bus, dev, 0, 0x24);
            ahci_mmio_base = bar5 & 0xFFFFFFF0;
            pci_cfg_write32(bus, dev, 0, 0x04, 0x05);
            ahci_found = 1;
            serial_puts("[ahci] found, BAR5=");
            serial_hex(ahci_mmio_base); serial_crlf();
            return 1;
        }
        dev = dev + 1;
    }
    return 0;
}

void ahci_port_alloc(w64 port) {
    if (port >= 32) { return; }
    w64 region = align4k(&ahci_dma_pool[port * 0x2000]);
    w64 cmd_list = region;
    w64 cmd_table = region + 0x400;
    w64 fis_base = region + 0x800;
    ahci_port_cmd[port] = cmd_list;
    ahci_port_fis[port] = fis_base;
    ahci_port_prdt[port] = cmd_table;
    w64 i = 0;
    while (i < 4096) { mem8(region + i, 0); i = i + 1; }
    ahci_port_write(port, 0x00, cmd_list & 0xFFFFFFFF);
    ahci_port_write(port, 0x04, (cmd_list >> 32) & 0xFFFFFFFF);
    ahci_port_write(port, 0x08, fis_base & 0xFFFFFFFF);
    ahci_port_write(port, 0x0C, (fis_base >> 32) & 0xFFFFFFFF);
    serial_puts("[ahci] port "); serial_hex(port);
    serial_puts(" cmd="); serial_hex(cmd_list);
    serial_puts(" fis="); serial_hex(fis_base); serial_crlf();
}

w64 ahci_port_reset(w64 port) {
    ahci_port_write(port, 0x18, 0x00000000);
    ahci_port_write(port, 0x2C, 0x00000402);
    w64 t = 0;
    while (t < 50000) {
        w32 ssts = ahci_port_read(port, 0x28);
        w32 st = ssts & 0x0F;
        if (st == 0x02 || st == 0x03) { break; }
        t = t + 1;
    }
    ahci_port_write(port, 0x2C, 0x00000702);
    ahci_port_write(port, 0x18, 0x00000005);
    return 0;
}

w64 ahci_identify(w64 port) {
    w64 ident_buf = align4k(&ahci_dma_pool[32 * 0x2000]);
    w64 slot = 0;
    w64 ctba = ahci_port_prdt[port] + slot * 128;
    w64 prdt_base = ctba + 64;
    mem64(prdt_base + 0x00, ident_buf);
    mem64(prdt_base + 0x08, 0);
    mem32(prdt_base + 0x10, 0 + 255 * 1024);
    mem8(ctba + 0x00, 0xA1);
    mem8(ctba + 0x01, 0x05);
    mem16(ctba + 0x04, 0x0001);
    mem8(ctba + 0x0E, 0x00);
    mem64(ctba + 0x10, 0);
    mem32(ctba + 0x18, 0);
    mem32(ctba + 0x1C, 0);
    w64 cmd_slot = ahci_port_cmd[port] + slot * 32;
    w32 cfl = 0x15;
    w32 a = 0;
    w32 w = 1;
    w32 p = 0;
    w32 r = 0;
    w32 b = 0;
    w32 c = 1;
    w32 header = (cfl & 0x1F) | (a << 5) | (w << 6) | (p << 7) | (r << 8) | (b << 9) | (c << 10);
    mem32(cmd_slot + 0x00, header);
    mem16(cmd_slot + 0x02, 1);
    mem64(cmd_slot + 0x08, ctba);
    ahci_port_write(port, 0x24, 0xFFFFFFFF);
    ahci_port_write(port, 0x10, 0xFFFFFFFF);
    ahci_port_write(port, 0x38, 0x00000001);
    w64 t = 0;
    while (t < 5000000) {
        w32 ci = ahci_port_read(port, 0x38);
        if (ci == 0) { break; }
        w32 tfd = ahci_port_read(port, 0x20);
        if ((tfd & 0x00000080) == 0 && (tfd & 0x00000001) == 0) { break; }
        t = t + 1;
    }
    ahci_port_write(port, 0x10, 0xFFFFFFFF);
    w64 ident = ident_buf;
    w32 max_lba = mem32(ident + 100);
    w32 max_lba_hi = mem32(ident + 104);
    ahci_sector_count[port] = max_lba | (w64(max_lba_hi) << 32);
    serial_puts("[ahci] port "); serial_hex(port);
    serial_puts(" sectors="); serial_hex(ahci_sector_count[port]); serial_crlf();
    return 0;
}

w64 ahci_read_sector(w64 port, w64 lba, w64 dst) {
    if (port >= 32 || ahci_port_present[port] == 0) { return 7; }
    w64 slot = 0;
    w64 ctba = ahci_port_prdt[port] + slot * 128;
    w64 prdt_base = ctba + 64;
    mem64(prdt_base + 0x00, dst);
    mem64(prdt_base + 0x08, 0);
    mem32(prdt_base + 0x10, 0 + 512);
    mem8(ctba + 0x00, 0x25);
    mem8(ctba + 0x01, 0x05);
    mem16(ctba + 0x04, 0x0001);
    mem8(ctba + 0x0E, 0x40);
    mem32(ctba + 0x20, lba & 0xFFFFFFFF);
    mem32(ctba + 0x24, (lba >> 32) & 0xFFFFFFFF);
    mem32(ctba + 0x28, 1);
    mem32(ctba + 0x2C, 0);
    w64 cmd_slot = ahci_port_cmd[port] + slot * 32;
    w32 header = 0x15 | (0 << 5) | (0 << 6) | (0 << 7) | (0 << 8) | (0 << 9) | (1 << 10);
    mem32(cmd_slot + 0x00, header);
    mem16(cmd_slot + 0x02, 1);
    mem64(cmd_slot + 0x08, ctba);
    ahci_port_write(port, 0x24, 0xFFFFFFFF);
    ahci_port_write(port, 0x10, 0xFFFFFFFF);
    ahci_port_write(port, 0x38, 0x00000001);
    w64 t = 0;
    while (t < 5000000) {
        w32 ci = ahci_port_read(port, 0x38);
        if (ci == 0) { break; }
        w32 tfd = ahci_port_read(port, 0x20);
        if ((tfd & 0x00000080) == 0 && (tfd & 0x00000001) == 0) { break; }
        t = t + 1;
    }
    ahci_port_write(port, 0x10, 0xFFFFFFFF);
    return 0;
}

// AHCI 写扇区：与读对称，ATA 命令 0x35 (WRITE DMA EXT)，命令头 W 位(bit6)=1
// 表示数据方向为内存 -> 设备。
w64 ahci_write_sector(w64 port, w64 lba, w64 src) {
    if (port >= 32 || ahci_port_present[port] == 0) { return 7; }
    w64 slot = 0;
    w64 ctba = ahci_port_prdt[port] + slot * 128;
    w64 prdt_base = ctba + 64;
    mem64(prdt_base + 0x00, src);
    mem64(prdt_base + 0x08, 0);
    mem32(prdt_base + 0x10, 0 + 512);
    mem8(ctba + 0x00, 0x35);
    mem8(ctba + 0x01, 0x05);
    mem16(ctba + 0x04, 0x0001);
    mem8(ctba + 0x0E, 0x40);
    mem32(ctba + 0x20, lba & 0xFFFFFFFF);
    mem32(ctba + 0x24, (lba >> 32) & 0xFFFFFFFF);
    mem32(ctba + 0x28, 1);
    mem32(ctba + 0x2C, 0);
    w64 cmd_slot = ahci_port_cmd[port] + slot * 32;
    w32 header = 0x15 | (0 << 5) | (1 << 6) | (0 << 7) | (0 << 8) | (0 << 9) | (1 << 10);
    mem32(cmd_slot + 0x00, header);
    mem16(cmd_slot + 0x02, 1);
    mem64(cmd_slot + 0x08, ctba);
    ahci_port_write(port, 0x24, 0xFFFFFFFF);
    ahci_port_write(port, 0x10, 0xFFFFFFFF);
    ahci_port_write(port, 0x38, 0x00000001);
    w64 t = 0;
    while (t < 5000000) {
        w32 ci = ahci_port_read(port, 0x38);
        if (ci == 0) { break; }
        w32 tfd = ahci_port_read(port, 0x20);
        if ((tfd & 0x00000080) == 0 && (tfd & 0x00000001) == 0) { break; }
        t = t + 1;
    }
    ahci_port_write(port, 0x10, 0xFFFFFFFF);
    return 0;
}

void ahci_init() {
    if (ahci_find_pci() == 0) {
        serial_puts("[ahci] not found\n");
        return;
    }
    w32 ghc = ahci_hba_read(0x04);
    ahci_hba_write(0x04, ghc | (1 << 31));
    ahci_hba_write(0x08, 0xFFFFFFFF);
    w32 pis = ahci_hba_read(0x0C);
    w64 p = 0;
    while (p < 32) {
        ahci_port_base[p] = ahci_mmio_base + 0x80 + p * 0x80;
        if ((pis >> p) & 1) {
            w32 ssts = mem32(ahci_port_base[p] + 0x28);
            w32 st = ssts & 0x0F;
            if (st == 0x01 || st == 0x02 || st == 0x03) {
                ahci_port_present[p] = 1;
                serial_puts("[ahci] port "); serial_hex(p);
                serial_puts(" present, SSTS="); serial_hex(st); serial_crlf();
                ahci_port_reset(p);
                ahci_port_alloc(p);
                ahci_identify(p);
                irp_dev_register(2 + p, DEV_TYPE_AHCI, ahci_sector_count[p] / 2, p);
            }
        }
        p = p + 1;
    }
    ahci_port_enabled = 1;
}