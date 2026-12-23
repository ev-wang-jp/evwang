// ============================================================
// [HAL] Storage 存储驱动层
// 3.5 ide_ata：真实 IDE/ATA 磁盘（PIO 模式，LBA28，primary channel 0x1F0）。
//     HAL API: hal_ide_read_sector / hal_ide_write_sector
//     支持 LBA48 大磁盘（>= 256GB）。
//     块设备层 dev=1 = IDE primary master（替换 RAM 盘 dev=0）。
//     blkio 优先尝试 IDE，失败回退 RAM 盘。
// ============================================================
w64 IDE_PRIMARY_BASE = 0x1F0;
w64 IDE_CTRL_BASE = 0x3F6;
w64 IDE_CMD_READ = 0x20;
w64 IDE_CMD_WRITE = 0x30;
w64 IDE_CMD_IDENT = 0xEC;
w64 IDE_CMD_FLUSH = 0xE7;

w64 ide_lba48 = 0;
w64 ide_total_sectors = 0;
w64 ide_found = 0;

w8 ide_wait_ready() {
    w64 t = 0;
    while (t < 400000) {
        w8 s = inb(IDE_PRIMARY_BASE + 7);
        if ((s & 0x80) == 0) {
            if ((s & 0x08) != 0) { return s; }
            t = t + 1;
        }
        t = t + 1;
    }
    return 0;
}

w8 ide_wait_drq() {
    w64 t = 0;
    while (t < 400000) {
        w8 s = inb(IDE_PRIMARY_BASE + 7);
        if ((s & 0x08) != 0) { return s; }
        if ((s & 0x01) != 0) { return 0; }
        t = t + 1;
    }
    return 0;
}

void ide_select(w64 drive) {
    outb(IDE_PRIMARY_BASE + 6, 0xE0 | ((drive & 1) << 4));
}

w64 ide_probe() {
    ide_select(0);
    outb(IDE_PRIMARY_BASE + 2, 0);
    outb(IDE_PRIMARY_BASE + 3, 0);
    outb(IDE_PRIMARY_BASE + 4, 0);
    outb(IDE_PRIMARY_BASE + 5, 0);
    outb(IDE_PRIMARY_BASE + 7, IDE_CMD_IDENT);
    w64 t = 0;
    while (t < 400000) {
        w8 s = inb(IDE_PRIMARY_BASE + 7);
        if ((s & 0x80) == 0) {
            if ((s & 0x08) != 0) { break; }
        }
        t = t + 1;
    }
    if (t >= 400000) { return 0; }
    w64 i = 0;
    w16 id_buf[256];
    while (i < 256) {
        id_buf[i] = inw(IDE_PRIMARY_BASE);
        i = i + 1;
    }
    if (id_buf[0] == 0 || id_buf[0] == 0xFFFF) { return 0; }
    if (id_buf[49] & 0x0400) {
        ide_lba48 = 1;
        ide_total_sectors = id_buf[100] | (id_buf[101] << 16) | (id_buf[102] << 32) | (id_buf[103] << 48);
    } else {
        ide_lba48 = 0;
        ide_total_sectors = id_buf[61] | (id_buf[62] << 16);
    }
    ide_found = 1;
    serial_puts("[ide] found, sectors=");
    serial_hex(ide_total_sectors);
    serial_puts(" LBA48=");
    serial_putc(ide_lba48 ? '1' : '0');
    serial_crlf();
    return 1;
}

w64 ide_read_sector(w64 lba, w64 dst) {
    ide_select(0);
    w64 count = 1;
    if (ide_lba48) {
        outb(IDE_PRIMARY_BASE + 2, 0);
        outb(IDE_PRIMARY_BASE + 3, (lba >> 24) & 0xFF);
        outb(IDE_PRIMARY_BASE + 4, (lba >> 32) & 0xFF);
        outb(IDE_PRIMARY_BASE + 5, (lba >> 40) & 0xFF);
        outb(IDE_PRIMARY_BASE + 2, count & 0xFF);
        outb(IDE_PRIMARY_BASE + 3, lba & 0xFF);
        outb(IDE_PRIMARY_BASE + 4, (lba >> 8) & 0xFF);
        outb(IDE_PRIMARY_BASE + 5, (lba >> 16) & 0xFF);
        outb(IDE_PRIMARY_BASE + 6, 0x40);
    } else {
        outb(IDE_PRIMARY_BASE + 2, count & 0xFF);
        outb(IDE_PRIMARY_BASE + 3, lba & 0xFF);
        outb(IDE_PRIMARY_BASE + 4, (lba >> 8) & 0xFF);
        outb(IDE_PRIMARY_BASE + 5, (lba >> 16) & 0xFF);
        outb(IDE_PRIMARY_BASE + 6, 0xE0 | ((lba >> 24) << 4));
    }
    outb(IDE_PRIMARY_BASE + 7, IDE_CMD_READ);
    if (ide_wait_drq() == 0) { return 7; }
    w64 i = 0;
    while (i < 256) {
        w16 w = inw(IDE_PRIMARY_BASE);
        mem16(dst + i * 2, w);
        i = i + 1;
    }
    ide_wait_ready();
    return 0;
}

w64 ide_write_sector(w64 lba, w64 src) {
    ide_select(0);
    if (ide_lba48) {
        outb(IDE_PRIMARY_BASE + 2, 0);
        outb(IDE_PRIMARY_BASE + 3, (lba >> 24) & 0xFF);
        outb(IDE_PRIMARY_BASE + 4, (lba >> 32) & 0xFF);
        outb(IDE_PRIMARY_BASE + 5, (lba >> 40) & 0xFF);
        outb(IDE_PRIMARY_BASE + 2, 1);
        outb(IDE_PRIMARY_BASE + 3, lba & 0xFF);
        outb(IDE_PRIMARY_BASE + 4, (lba >> 8) & 0xFF);
        outb(IDE_PRIMARY_BASE + 5, (lba >> 16) & 0xFF);
        outb(IDE_PRIMARY_BASE + 6, 0x40);
    } else {
        outb(IDE_PRIMARY_BASE + 2, 1);
        outb(IDE_PRIMARY_BASE + 3, lba & 0xFF);
        outb(IDE_PRIMARY_BASE + 4, (lba >> 8) & 0xFF);
        outb(IDE_PRIMARY_BASE + 5, (lba >> 16) & 0xFF);
        outb(IDE_PRIMARY_BASE + 6, 0xE0 | ((lba >> 24) << 4));
    }
    outb(IDE_PRIMARY_BASE + 7, IDE_CMD_WRITE);
    if (ide_wait_drq() == 0) { return 7; }
    w64 i = 0;
    while (i < 256) {
        w16 w = mem16(src + i * 2);
        outw(IDE_PRIMARY_BASE, w);
        i = i + 1;
    }
    ide_wait_ready();
    return 0;
}

// 初始化并注册 IDE 设备（固定 ID=1，RAM 盘保留 ID=0）
void ide_init() {
    if (ide_probe() != 0) {
        irp_dev_register(1, DEV_TYPE_IDE, ide_total_sectors / 2, 0);
        serial_puts("[ide] registered as dev 1\n");
    }
}