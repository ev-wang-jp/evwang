// ============================================================
// [HAL] IRP (I/O Request Packet) 驱动统一通信机制
// 参考 Windows IRP：执行体(IO/File/Net Manager)构造 IRP，由
// irp_dispatch() 按设备对象表路由到对应硬件驱动，避免上层
// 以 if(dev==...) 硬编码分支直接调用驱动函数。
// 所有硬件驱动通过 irp_dev_register() 在固定 ID 上登记设备对象。
// ============================================================

// ---- IRP 主功能码（对齐 Windows IRP_MJ_* 语义）----
w64 IRP_MJ_READ  = 3;   // 读请求
w64 IRP_MJ_WRITE = 4;   // 写请求

// ---- 设备类型 ----
w64 DEV_TYPE_IDE  = 1;  // IDE/ATA PIO
w64 DEV_TYPE_AHCI = 2;  // AHCI SATA

// ---- 设备对象表（平行数组，索引即设备 ID）----
// dev 0 保留给 RAM 盘（软件块设备，由执行体直接处理，不走 IRP）
w64 dev_type[32];       // 设备类型（0=未注册）
w64 dev_capacity[32];   // 容量（1024 字节块数 = 2 扇区）
w64 dev_aux[32];        // 附加参数（AHCI 端口号等）

// ---- IRP 包（同步单包；将来可扩为槽池以支持异步）----
w64 irp_major;   // 主功能码
w64 irp_dev;     // 目标设备 ID
w64 irp_lba;     // 逻辑块号（1024 字节块）
w64 irp_buf;     // 数据缓冲区绝对地址
w64 irp_status;  // 完成状态码

// 注册设备：在固定 ID 上登记设备对象，返回该 ID
w64 irp_dev_register(w64 id, w64 type, w64 capacity, w64 aux) {
    dev_type[id] = type;
    dev_capacity[id] = capacity;
    dev_aux[id] = aux;
    return id;
}

// IRP 分发：按设备类型路由到硬件驱动，返回状态码
w64 irp_dispatch() {
    w64 ty = dev_type[irp_dev];
    w64 st = 8;  // 默认：无此设备
    if (ty == DEV_TYPE_IDE) {
        if (irp_major == IRP_MJ_READ) {
            st = ide_read_sector(irp_lba * 2, irp_buf);
            if (st == 0) { st = ide_read_sector(irp_lba * 2 + 1, irp_buf + 512); }
        } else if (irp_major == IRP_MJ_WRITE) {
            st = ide_write_sector(irp_lba * 2, irp_buf);
            if (st == 0) { st = ide_write_sector(irp_lba * 2 + 1, irp_buf + 512); }
        }
    } else if (ty == DEV_TYPE_AHCI) {
        if (irp_major == IRP_MJ_READ) {
            st = ahci_read_sector(dev_aux[irp_dev], irp_lba * 2, irp_buf);
            if (st == 0) { st = ahci_read_sector(dev_aux[irp_dev], irp_lba * 2 + 1, irp_buf + 512); }
        } else if (irp_major == IRP_MJ_WRITE) {
            st = ahci_write_sector(dev_aux[irp_dev], irp_lba * 2, irp_buf);
            if (st == 0) { st = ahci_write_sector(dev_aux[irp_dev], irp_lba * 2 + 1, irp_buf + 512); }
        }
    }
    irp_status = st;
    return st;
}