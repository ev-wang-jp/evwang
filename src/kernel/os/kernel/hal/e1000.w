w64 e1000_mmio = 0;
w8  e1000_rxbuf[8 * 2048];
w8  e1000_txbuf[8 * 2048];
w8  e1000_rdesc[8 * 16];
w8  e1000_tdesc[8 * 16];
w64 e1000_rx_head = 0;
w64 e1000_rx_tail = 0;
w64 e1000_tx_head = 0;
w64 e1000_tx_tail = 0;
w64 e1000_found = 0;

w64 e1000_read32(w64 off) {
    return mem32(e1000_mmio + off);
}

void e1000_write32(w64 off, w64 val) {
    mem32(e1000_mmio + off, val);
}

void e1000_write_mac() {
    w64 mac_lo = (host_mac5 << 24) | (host_mac4 << 16) | (host_mac3 << 8) | host_mac2;
    w64 mac_hi = (host_mac1 << 8) | host_mac0 | 0x80000000;
    e1000_write32(0x5400, mac_lo);
    e1000_write32(0x5404, mac_hi);
    e1000_write32(0x5408, 0);
    e1000_write32(0x540C, 0);
    e1000_write32(0x5410, 0);
    e1000_write32(0x5414, 0);
}

void e1000_init_rx() {
    w64 i = 0;
    while (i < 8) {
        w64 desc = &e1000_rdesc[i * 16];
        w64 buf  = &e1000_rxbuf[i * 2048];
        mem32(desc + 0, buf & 0xFFFFFFFF);
        mem32(desc + 4, (buf >> 32) & 0xFFFFFFFF);
        mem32(desc + 8, 0);
        mem32(desc + 12, 0);
        i = i + 1;
    }
    e1000_write32(0x2800, &e1000_rdesc);
    e1000_write32(0x2804, 0);
    e1000_write32(0x2808, 8 * 16);
    e1000_write32(0x2810, 0);
    e1000_write32(0x2818, 7);
    e1000_rx_head = 0;
    e1000_rx_tail = 0;
    e1000_write32(0x100, 0x04040003);
}

void e1000_init_tx() {
    w64 i = 0;
    while (i < 8) {
        w64 desc = &e1000_tdesc[i * 16];
        mem32(desc + 0, 0);
        mem32(desc + 4, 0);
        mem32(desc + 8, 0);
        mem32(desc + 12, 0);
        i = i + 1;
    }
    e1000_write32(0x3800, &e1000_tdesc);
    e1000_write32(0x3804, 0);
    e1000_write32(0x3808, 8 * 16);
    e1000_write32(0x3810, 0);
    e1000_write32(0x3818, 0);
    e1000_tx_head = 0;
    e1000_tx_tail = 0;
    e1000_write32(0x400, 0x010400FA);
}

w64 e1000_probe() {
    w64 bus = 0;
    w64 dev = 0;
    while (dev < 32) {
        w64 vendor = pci_cfg_read32(bus, dev, 0, 0);
        if (vendor == 0xFFFFFFFF) {
            dev = dev + 1;
            continue;
        }
        w64 vv = vendor & 0xFFFF;
        w64 dd = (vendor >> 16) & 0xFFFF;
        if (vv == 0x8086 && (dd == 0x10D3 || dd == 0x100E)) {
            w64 bar0_lo = pci_cfg_read32(bus, dev, 0, 0x10);
            w64 bar0_hi = pci_cfg_read32(bus, dev, 0, 0x14);
            e1000_mmio = bar0_lo & 0xFFFFFFF0;
            pci_cfg_write32(bus, dev, 0, 0x04, 0x05);
            return 1;
        }
        dev = dev + 1;
    }
    return 0;
}

w64 e1000_init() {
    if (e1000_probe() == 0) {
        serial_puts("[e1000] not found\n");
        return 0;
    }
    serial_puts("[e1000] found, BAR0=");
    serial_hex(e1000_mmio);
    serial_crlf();

    w64 ctrl = e1000_read32(0x000);
    e1000_write32(0x000, ctrl | 0x043F);
    e1000_write32(0x0D0, 0);
    e1000_write32(0x0D4, 0xFFFFFFFF);

    w64 m = 0;
    while (m < 32) {
        e1000_write32(0x5200 + m * 4, 0);
        m = m + 1;
    }
    e1000_write_mac();
    e1000_write32(0x5418, 0x00C0);

    e1000_init_rx();
    e1000_init_tx();

    w64 status = e1000_read32(0x008);
    serial_puts("[e1000] STATUS=");
    serial_hex(status);
    serial_crlf();

    e1000_found = 1;
    return 1;
}

void e1000_net_poll() {
    if (e1000_found == 0) { return; }
    w64 i = 0;
    while (i < 8) {
        w64 slot = e1000_rx_head & 7;
        w64 desc = &e1000_rdesc[slot * 16];
        w64 status = mem32(desc + 12);
        if ((status & 0x03) != 0x01) { break; }
        w64 len = (status >> 16) & 0xFFFF;
        if (len > 1600) { len = 1600; }
        w64 buf = &e1000_rxbuf[slot * 2048];
        w64 k = 0;
        while (k < len) {
            net_rxbuf[k] = mem8(buf + k);
            k = k + 1;
        }
        net_rxlen = len;
        e1000_rx_head = e1000_rx_head + 1;
        mem32(desc + 12, 0);
        e1000_write32(0x2818, e1000_rx_head & 7);
        e1000_write32(0x2810, e1000_rx_head & 7);
        if (net_rxlen >= ETH_HLEN) {
            w64 type = rxb_2(0, 12);
            if (type == ETH_P_IP) { ip_handle(ETH_HLEN); }
            else if (type == ETH_P_ARP) { arp_handle(ETH_HLEN); }
        }
        i = i + 1;
    }
}

w64 e1000_send_pkt(w64 base, w64 len) {
    if (e1000_found == 0) { return 0; }
    w64 slot = e1000_tx_tail & 7;
    w64 desc = &e1000_tdesc[slot * 16];
    w64 buf  = &e1000_txbuf[slot * 2048];
    if (len > 2048) { len = 2048; }
    w64 k = 0;
    while (k < len) {
        mem8(buf + k, mem8(base + k));
        k = k + 1;
    }
    mem32(desc + 0, buf & 0xFFFFFFFF);
    mem32(desc + 4, (buf >> 32) & 0xFFFFFFFF);
    mem32(desc + 8, 0x38000000 | len);
    mem32(desc + 12, 0);
    e1000_tx_tail = e1000_tx_tail + 1;
    e1000_write32(0x3818, e1000_tx_tail & 7);
    return len;
}

