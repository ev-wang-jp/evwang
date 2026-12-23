// ============================================================
// [EXECUTIVE] IO Manager 块设备管理层（上层唯一访问存储入口）
//     执行体 IO 管理模块，包含两部分：
//       1) 块设备层 + RAM 磁盘（真实磁盘经 HAL 层 IRP 路由，见 hal/irp.w）
//       2) 驱动间通信格式 WOS-DM v1（内核加载驱动后驱动↔驱动点对点消息）
// ============================================================

// ============================================================
// [EXECUTIVE] IO Manager — 驱动间通信格式（自定义 WOS-DM v1）
//     内核加载驱动后，驱动↔驱动之间的通信统一走本消息格式，
//     由 dm_dispatch() 按目标驱动 ID 路由。
//     注意与 hal/irp.w 区分：hal/irp.w 是块设备 IO 请求路由（IO 管理器
//     →磁盘驱动），本格式是驱动↔驱动的点对点消息载体。
//     字段布局（全局寄存器组，同步单消息；将来可扩为槽池支持异步）：
//       dm_magic  0x574F444D ('W','O','D','M')  消息魔数（校验包合法性）
//       dm_ver    1                              格式版本
//       dm_type   0=请求 1=响应 2=通知            消息类型
//       dm_src    源驱动 ID
//       dm_dst    目标驱动 ID
//       dm_cmd    驱动自定义命令号
//       dm_arg0   参数 0
//       dm_arg1   参数 1
//       dm_buf    数据缓冲区绝对地址
//       dm_len    数据长度
//       dm_status 完成状态码
// ============================================================

w64 DM_MAGIC = 0x574F444D;   // 'W','O','D','M'
w64 DM_VER = 1;

// ---- 消息类型 ----
w64 DM_TYPE_REQ    = 0;   // 请求
w64 DM_TYPE_RSP    = 1;   // 响应
w64 DM_TYPE_NOTIFY = 2;   // 通知

// ---- 状态码 ----
w64 DM_OK          = 0;
w64 DM_ERR_NODRV   = 8;   // 目标驱动未注册
w64 DM_ERR_BADPKT  = 9;   // 非法消息（魔数/版本不符）

// ---- 驱动对象表（平行数组，索引即驱动 ID）----
w64 DM_MAX_DRV = 32;
w64 dm_drv_used[32];   // 驱动 ID 是否已注册（0=未注册）
w64 dm_drv_type[32];   // 驱动类型（驱动自定义）

// ---- 消息寄存器组（同步单消息）----
w64 dm_magic;
w64 dm_ver;
w64 dm_type;
w64 dm_src;
w64 dm_dst;
w64 dm_cmd;
w64 dm_arg0;
w64 dm_arg1;
w64 dm_buf;
w64 dm_len;
w64 dm_status;

// 注册驱动：在固定 ID 上登记驱动对象，返回该 ID；失败返回 -1
w64 dm_drv_register(w64 id, w64 type) {
    if (id >= DM_MAX_DRV) {
        return 0xFFFFFFFFFFFFFFFF;
    }
    dm_drv_used[id] = 1;
    dm_drv_type[id] = type;
    return id;
}

// 构造一条驱动消息：填入格式头 + 类型 + 源/目标 + 命令号，其余清零
void dm_begin(w64 type, w64 src, w64 dst, w64 cmd) {
    dm_magic = DM_MAGIC;
    dm_ver = DM_VER;
    dm_type = type;
    dm_src = src;
    dm_dst = dst;
    dm_cmd = cmd;
    dm_arg0 = 0;
    dm_arg1 = 0;
    dm_buf = 0;
    dm_len = 0;
    dm_status = DM_OK;
}

// 消息分发：校验格式头 + 目标驱动是否注册，返回状态码。
// 驱动加载器落地后，此处按 dm_dst 分派到对应驱动的命令处理函数。
w64 dm_dispatch() {
    if (dm_magic != DM_MAGIC || dm_ver != DM_VER) {
        dm_status = DM_ERR_BADPKT;
        return dm_status;
    }
    if (dm_dst >= DM_MAX_DRV || dm_drv_used[dm_dst] == 0) {
        dm_status = DM_ERR_NODRV;
        return dm_status;
    }
    dm_status = DM_OK;
    return dm_status;
}

// ============================================================
// [EXECUTIVE] IO Manager 块设备层 + RAM 磁盘
//     真实磁盘经由 HAL 层 IRP 路由到硬件驱动（见 hal/irp.w）。
// ============================================================
w64 BLK_SZ = 1024;
w64 CB_NBUF = 64;
w64 CB_TOTAL = 65536;
w8  cb_data[65536];

w64 RD_DEV = 0;
w64 RD_SECTORS = 4096;
w8  rd_disk[4194304];

w64 blk_capacity(w64 dev) {
    if (dev == RD_DEV) {
        return RD_SECTORS;
    }
    return dev_capacity[dev];
}

w64 blk_read(w64 dev, w64 blk, w64 base) {
    if (dev == RD_DEV) {
        if (blk >= RD_SECTORS) {
            return 7;
        }
        w64 src = blk * BLK_SZ;
        w64 i = 0;
        while (i < BLK_SZ) {
            cb_data[base + i] = rd_disk[src + i];
            i = i + 1;
        }
        return 0;
    }
    irp_major = IRP_MJ_READ;
    irp_dev = dev;
    irp_lba = blk;
    irp_buf = &cb_data[base];
    return irp_dispatch();
}

w64 blk_write(w64 dev, w64 blk, w64 base) {
    if (dev == RD_DEV) {
        if (blk >= RD_SECTORS) {
            return 7;
        }
        w64 dst = blk * BLK_SZ;
        w64 i = 0;
        while (i < BLK_SZ) {
            rd_disk[dst + i] = cb_data[base + i];
            i = i + 1;
        }
        return 0;
    }
    irp_major = IRP_MJ_WRITE;
    irp_dev = dev;
    irp_lba = blk;
    irp_buf = &cb_data[base];
    return irp_dispatch();
}

void cb_zero_all() {
    w64 i = 0;
    while (i < CB_TOTAL) {
        cb_data[i] = 0;
        i = i + 1;
    }
}

w8 cb_raw_byte(w64 base, w64 off) {
    return cb_data[base + off];
}

void cb_raw_set(w64 base, w64 off, w8 v) {
    cb_data[base + off] = v;
}

// ============================================================
// [EXECUTIVE] IO Manager 块缓冲缓存层
//     (dev,blk) -> 槽；读写 cb_data[slot*1024]
// ============================================================
w64 cb_dev[64];
w64 cb_blk[64];
w64 cb_dirty[64];
w64 cb_age[64];
w64 cb_age_clock = 0;

void cc_init() {
    w64 i = 0;
    while (i < 64) {
        cb_dev[i] = 0xFFFFFFFFFFFFFFFF;
        cb_blk[i] = 0xFFFFFFFFFFFFFFFF;
        cb_dirty[i] = 0;
        cb_age[i] = 0;
        i = i + 1;
    }
}

w64 cc_lookup(w64 dev, w64 blk) {
    w64 i = 0;
    while (i < 64) {
        if (cb_dev[i] == dev && cb_blk[i] == blk) {
            return i;
        }
        i = i + 1;
    }
    return 0xFFFFFFFFFFFFFFFF;
}

w64 cc_pick_victim() {
    w64 old = 0;
    w64 i = 0;
    while (i < 64) {
        if (cb_age[i] > cb_age[old]) {
            old = i;
        }
        i = i + 1;
    }
    if (cb_dirty[old] == 1) {
        blk_write(cb_dev[old], cb_blk[old], old * 1024);
        cb_dirty[old] = 0;
    }
    return old;
}

w64 bc_get(w64 dev, w64 blk) {
    w64 hit = cc_lookup(dev, blk);
    if (hit != 0xFFFFFFFFFFFFFFFF) {
        cb_age[hit] = 0;
        return hit;
    }
    w64 v = cc_pick_victim();
    cb_dev[v] = dev;
    cb_blk[v] = blk;
    w64 r = blk_read(dev, blk, v * 1024);
    if (r != 0) {
        cb_dev[v] = 0xFFFFFFFFFFFFFFFF;
        cb_blk[v] = 0xFFFFFFFFFFFFFFFF;
        return 0xFFFFFFFFFFFFFFFF;
    }
    cb_age[v] = 0;
    return v;
}

void bc_mark_dirty(w64 slot) {
    if (slot >= CB_NBUF) { return; }
    cb_dirty[slot] = 1;
}

void bc_flush(w64 slot) {
    if (slot >= CB_NBUF) { return; }
    if (cb_dirty[slot] == 1) {
        blk_write(cb_dev[slot], cb_blk[slot], slot * 1024);
        cb_dirty[slot] = 0;
    }
}

void cc_tick() {
    w64 i = 0;
    while (i < 64) {
        cb_age[i] = cb_age[i] + 1;
        i = i + 1;
    }
}

w8 bcb_byte(w64 slot, w64 off) {
    // 底层原语二层防护：slot 必须落在 [0, CB_NBUF) 内，否则拒绝。
    // 防止 bc_get() 失败返回 0xFFFFFFFFFFFFFFFF 时 slot*1024 回绕触发越界读。
    if (slot >= CB_NBUF) { return 0; }
    return cb_data[slot * 1024 + off];
}

void bcb_set_byte(w64 slot, w64 off, w8 v) {
    if (slot >= CB_NBUF) { return; }
    cb_data[slot * 1024 + off] = v;
}

w32 bcb_16(w64 slot, w64 off) {
    if (slot >= CB_NBUF) { return 0; }
    w32 b0 = cb_data[slot * 1024 + off];
    w32 b1 = cb_data[slot * 1024 + off + 1];
    return b0 | (b1 << 8);
}

w32 bcb_32(w64 slot, w64 off) {
    if (slot >= CB_NBUF) { return 0; }
    w32 b0 = cb_data[slot * 1024 + off];
    w32 b1 = cb_data[slot * 1024 + off + 1];
    w32 b2 = cb_data[slot * 1024 + off + 2];
    w32 b3 = cb_data[slot * 1024 + off + 3];
    return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
}

void bcb_set16(w64 slot, w64 off, w32 v) {
    if (slot >= CB_NBUF) { return; }
    cb_data[slot * 1024 + off] = v & 0xFF;
    cb_data[slot * 1024 + off + 1] = (v >> 8) & 0xFF;
}

void bcb_set32(w64 slot, w64 off, w32 v) {
    if (slot >= CB_NBUF) { return; }
    cb_data[slot * 1024 + off] = v & 0xFF;
    cb_data[slot * 1024 + off + 1] = (v >> 8) & 0xFF;
    cb_data[slot * 1024 + off + 2] = (v >> 16) & 0xFF;
    cb_data[slot * 1024 + off + 3] = (v >> 24) & 0xFF;
}