// ============================================================
// [HAL] Network Adapter PCI 枚举 + e1000/e1000e 千兆网卡
// 9.2 pcie1000：PCI 枚举 + Intel e1000/e1000e 驱动（VMware 默认）。
//     HAL API: hal_pci_cfg_read32 / hal_e1000_send / hal_e1000_poll
//     PCI 配置空间通过 0xCF8/0xCFC 端口访问。
//     e1000e 设备 ID 0x10D3（bus=0,dev=2）；旧 e1000 82540EM ID 0x100E。
//     BAR0 = MMIO 基址（物理=虚拟，低 4GB 恒等映射覆盖）。
//     RX/TX 各 8 个 16 字节 legacy 描述符，静态缓冲。
// ============================================================
w64 PCI_CFG_ADDR = 0xCF8;
w64 PCI_CFG_DATA = 0xCFC;

w64 pci_cfg_read(w64 bus, w64 dev, w64 fnum, w64 off) {
    w64 addr = 0x80000000 | (bus << 16) | (dev << 11) | (fnum << 8) | (off & 0xFC);
    outl(PCI_CFG_ADDR, addr);
    w64 v = inl(PCI_CFG_DATA);
    if ((off & 2) == 2) { v = (v >> 16) & 0xFFFF; } else { v = v & 0xFFFF; }
    return v;
}

w64 pci_cfg_read32(w64 bus, w64 dev, w64 fnum, w64 off) {
    w64 addr = 0x80000000 | (bus << 16) | (dev << 11) | (fnum << 8) | (off & 0xFC);
    outl(PCI_CFG_ADDR, addr);
    return inl(PCI_CFG_DATA);
}

w64 pci_cfg_write32(w64 bus, w64 dev, w64 fnum, w64 off, w64 val) {
    w64 addr = 0x80000000 | (bus << 16) | (dev << 11) | (fnum << 8) | (off & 0xFC);
    outl(PCI_CFG_ADDR, addr);
    outl(PCI_CFG_DATA, val);
    return 0;
}

