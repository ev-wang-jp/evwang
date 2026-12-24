// ============================================================
// [EXECUTIVE] File System Manager 文件系统抽象
// 5. fsdefs：错误码/常量 + super_block/inode/dentry/file 平行数组 + inode 哈希
// ============================================================
w64 ERR_NONE = 0;
w64 ERR_NOENT = 1;
w64 ERR_IO = 2;
w64 ERR_EXIST = 3;
w64 ERR_NOMEM = 4;
w64 ERR_ACCES = 5;
w64 ERR_INVAL = 6;
w64 ERR_NOSPC = 7;
w64 ERR_NODEV = 8;

w64 FST_NONE = 0;
w64 FST_EXT2 = 1;
w64 FST_TMPFS = 2;
w64 FST_PROC = 3;

w64 IFT_UNDEF = 0;
w64 IFT_DIR = 1;
w64 IFT_REG = 2;
w64 IFT_SYMLNK = 3;
w64 IFT_CHRDEV = 4;

w64 WF_RDONLY = 1;
w64 WF_WRONLY = 2;
w64 WF_RDWR = 3;
w64 WF_CREAT = 64;
w64 WF_EXCL = 128;

w64 sb_root_inode[1024];
w64 sb_type[1024];
w64 sb_dev[1024];
w64 sb_magic[1024];
w64 sb_inode_head[1024];
w64 sb_block_size[1024];

w64 in_sb[4096];
w64 in_ino[4096];
w64 in_type[4096];
w64 in_mode[4096];
w64 in_nlink[4096];
w64 in_size[4096];
w64 in_blocks[4096];
w64 in_ref[4096];
w64 in_version[4096];
w64 in_hash_next[4096];
w64 in_hash_head[2048];

w64 de_sb[4096];
w64 de_parent[4096];
w64 de_inode[4096];
w64 de_namehash[4096];
w64 de_child_head[4096];
w64 de_sib_next[4096];
w64 de_sib_prev[4096];

w64 MAX_FD = 1024;
w64 f_dentry[1024];
w64 f_inode[1024];
w64 f_pos[1024];
w64 f_flags[1024];
w64 f_fs_type[1024];

w64 fs_tab_size = 8;
w64 fs_tab_type[8];
w64 fs_tab_name[8];
w64 fs_ntype = 0;

w64 fs_register(w64 type, w64 namehash) {
    if (fs_ntype >= fs_tab_size) {
        return ERR_NOMEM;
    }
    fs_tab_type[fs_ntype] = type;
    fs_tab_name[fs_ntype] = namehash;
    fs_ntype = fs_ntype + 1;
    return ERR_NONE;
}

w64 vhash(wstring s) {
    w64 h = 5381;
    w64 i = 0;
    while (s[i] != 0) {
        h = h * 33;
        h = h + s[i];
        i = i + 1;
    }
    return h;
}

w64 fi_alloc_inode() {
    return wp_alloc();
}

void fi_free_inode(w64 inode) {
    wp_free(inode);
}

void ihash_init() {
    w64 i = 0;
    while (i < 2048) {
        in_hash_head[i] = 0xFFFFFFFFFFFFFFFF;
        i = i + 1;
    }
}

w64 ihash_slot(w64 sb, w64 ino) {
    w64 h = sb * 2654435761;
    h = h + ino * 40503;
    return h % 2048;
}

w64 fi_find_inode(w64 sb, w64 ino) {
    w64 h = sb_inode_head[sb];
    w64 n = wl_first(h);
    while (n != h) {
        if (in_ino[n] == ino) {
            return n;
        }
        n = wl_next_of(n);
    }
    return 0xFFFFFFFFFFFFFFFF;
}

w64 fi_iget(w64 sb, w64 ino) {
    w64 hit = fi_find_inode(sb, ino);
    if (hit != 0xFFFFFFFFFFFFFFFF) {
        in_ref[hit] = in_ref[hit] + 1;
        return hit;
    }
    w64 inode = fi_alloc_inode();
    if (inode == 0xFFFFFFFFFFFFFFFF) {
        return 0xFFFFFFFFFFFFFFFF;
    }
    // inode 平行数组固定为 4096：池分配下标超出则归还并报错，避免越界写。
    if (inode >= 4096) {
        fi_free_inode(inode);
        return 0xFFFFFFFFFFFFFFFF;
    }
    in_sb[inode] = sb;
    in_ino[inode] = ino;
    in_type[inode] = IFT_UNDEF;
    in_ref[inode] = 1;
    wl_add_tail(sb_inode_head[sb], inode);
    return inode;
}

void fi_iput(w64 inode) {
    if (in_ref[inode] > 0) {
        in_ref[inode] = in_ref[inode] - 1;
    }
    if (in_ref[inode] == 0) {
        fi_free_inode(inode);
    }
}

void de_init_child(w64 dentry) {
    wl_head(de_child_head[dentry]);
}

// ============================================================
// [EXECUTIVE] File System Manager
// 6. ext2：类 ext2 磁盘文件系统（块大小 1024B，单块组子集）
// ============================================================
w64 E2_MAGIC = 0xEF53;
w64 E2_BSIZE = 1024;
w64 E2_INODE_SIZE = 128;
w64 E2_INODES_PER_BLK = 8;

w64 SF_IFDIR = 0x4000;
w64 SF_IFREG = 0x8000;
w64 SF_IFLNK = 0xA000;

w64 SBLOCK = 1;
w64 E2_IPG = 512;
w64 E2_GD_BLOCK = 2;
w64 E2_GBMP_BLOCK = 3;
w64 E2_IBMP_BLOCK = 4;
w64 E2_ITABLE_BLOCK = 5;
w64 E2_ITABLE_BLOCKS = 64;
w64 E2_DATA_START = 69;
w64 E2_ROOT_INO = 2;

w64 e2_bpg[1024];
w64 e2_ipg[1024];
w64 e2_gd[1024];
w64 e2_gbmp[1024];
w64 e2_ibmp[1024];
w64 e2_itable[1024];
w64 e2_ngroups[1024];
w64 e2_total[1024];

w64 e2_block[4096 * 12];
w64 e2_indirect[4096];
w64 E2_INDIRECT_OFF = 88;
w64 E2_PTRS_PER_BLK = 256;

// 多块组布局（1024B 块）：
//   每组 1 块块位图（8192 位 = 8192 块）+ 1 块 inode 位图 + 64 块 inode 表
//   组 g 的元数据块号：gbmp = 3 + g*66, ibmp = 4 + g*66, itable = 5 + g*66
//   4MB RAM disk（4096 块 < 8192）只有 1 组；磁盘 >8MB 时自动多组。
w64 E2_BPG = 8192;
w64 E2_GMETA = 66;

w64 e2_gbmp_of(w64 blk) {
    w64 g = blk / E2_BPG;
    return E2_GBMP_BLOCK + g * E2_GMETA;
}

w64 e2_ibmp_of(w64 ino) {
    w64 g = (ino - 1) / E2_IPG;
    return E2_IBMP_BLOCK + g * E2_GMETA;
}

w64 e2_mkfs(w64 dev) {
    // 按设备实际容量格式化，而非硬编码 RD_SECTORS：
    // 真实磁盘（IDE/AHCI）容量可能远大于 RAM disk，超级块字段必须反映
    // 真实总块数，否则 e2_mount 读出的 bpg 与实际磁盘不符。
    w64 total = blk_capacity(dev);
    if (total <= E2_DATA_START + E2_ITABLE_BLOCKS) {
        kputs("[fs] mkfs: dev too small\n");
        return ERR_INVAL;
    }
    w64 blkfree = total - E2_DATA_START - E2_ITABLE_BLOCKS;
    // 计算总块组数，所有组的元数据块（gbmp+ibmp+itable）都需在块位图中标记已用
    w64 ng = total / E2_BPG;
    if (total % E2_BPG != 0) {
        ng = ng + 1;
    }
    w64 meta_end = 68 + (ng - 1) * E2_GMETA;
    w64 s0 = bc_get(dev, SBLOCK);
    cc_tick();
    w64 i = 0;
    w64 j = 0;
    while (i < 1024) {
        bcb_set_byte(s0, i, 0);
        i = i + 1;
    }
    bcb_set32(s0, 0, E2_IPG);
    bcb_set32(s0, 4, total);
    bcb_set32(s0, 16, E2_IPG - 2);
    bcb_set32(s0, 20, E2_DATA_START);
    bcb_set32(s0, 24, 0);
    bcb_set32(s0, 32, total);
    bcb_set32(s0, 40, E2_IPG);
    bcb_set16(s0, 56, E2_MAGIC);
    bcb_set16(s0, 88, E2_INODE_SIZE);
    bc_mark_dirty(s0);
    bc_flush(s0);

    w64 g0 = bc_get(dev, E2_GD_BLOCK);
    cc_tick();
    i = 0;
    while (i < 1024) {
        bcb_set_byte(g0, i, 0);
        i = i + 1;
    }
    bcb_set32(g0, 0, E2_GBMP_BLOCK);
    bcb_set32(g0, 4, E2_IBMP_BLOCK);
    bcb_set32(g0, 8, E2_ITABLE_BLOCK);
    bcb_set16(g0, 12, blkfree);
    bcb_set16(g0, 14, E2_IPG - 2);
    bcb_set16(g0, 16, 1);
    bc_mark_dirty(g0);
    bc_flush(g0);

    w64 bm = bc_get(dev, E2_GBMP_BLOCK);
    cc_tick();
    i = 0;
    while (i < 1024) {
        bcb_set_byte(bm, i, 0);
        i = i + 1;
    }
    i = 0;
    while (i <= meta_end) {
        bcb_set_byte(bm, i / 8, bcb_byte(bm, i / 8) | (1 << (i % 8)));
        i = i + 1;
    }
    bc_mark_dirty(bm);
    bc_flush(bm);

    w64 im = bc_get(dev, E2_IBMP_BLOCK);
    cc_tick();
    i = 0;
    while (i < 1024) {
        bcb_set_byte(im, i, 0);
        i = i + 1;
    }
    bcb_set_byte(im, 0, 0x06);
    bc_mark_dirty(im);
    bc_flush(im);

    j = 0;
    while (j < E2_ITABLE_BLOCKS) {
        w64 tb = bc_get(dev, E2_ITABLE_BLOCK + j);
        cc_tick();
        i = 0;
        while (i < 1024) {
            bcb_set_byte(tb, i, 0);
            i = i + 1;
        }
        bc_mark_dirty(tb);
        bc_flush(tb);
        j = j + 1;
    }

    // 多组初始化：为组1..ng-1 建 gbmp/ibmp/itable 元数据块（清零）
    w64 g = 1;
    while (g < ng) {
        w64 gb = E2_GBMP_BLOCK + g * E2_GMETA;
        w64 ib = E2_IBMP_BLOCK + g * E2_GMETA;
        w64 it = E2_ITABLE_BLOCK + g * E2_GMETA;
        w64 bm2 = bc_get(dev, gb);
        cc_tick();
        i = 0;
        while (i < 1024) {
            bcb_set_byte(bm2, i, 0);
            i = i + 1;
        }
        bc_mark_dirty(bm2);
        bc_flush(bm2);
        w64 im2 = bc_get(dev, ib);
        cc_tick();
        i = 0;
        while (i < 1024) {
            bcb_set_byte(im2, i, 0);
            i = i + 1;
        }
        bc_mark_dirty(im2);
        bc_flush(im2);
        j = 0;
        while (j < E2_ITABLE_BLOCKS) {
            w64 tb2 = bc_get(dev, it + j);
            cc_tick();
            i = 0;
            while (i < 1024) {
                bcb_set_byte(tb2, i, 0);
                i = i + 1;
            }
            bc_mark_dirty(tb2);
            bc_flush(tb2);
            j = j + 1;
        }
        g = g + 1;
    }

    w64 rba = E2_ROOT_INO / E2_INODES_PER_BLK;
    w64 rbn = E2_ROOT_INO - 1 - rba * E2_INODES_PER_BLK;
    w64 rt = bc_get(dev, E2_ITABLE_BLOCK + rba);
    cc_tick();
    w64 off = rbn * E2_INODE_SIZE;
    bcb_set16(rt, off + 0, SF_IFDIR);
    bcb_set32(rt, off + 4, 1024);
    bcb_set16(rt, off + 26, 2);
    bcb_set32(rt, off + 28, 1);
    bcb_set32(rt, off + 40, E2_DATA_START);
    bcb_set32(rt, off + 40 + 4 * 0, E2_DATA_START);
    bc_mark_dirty(rt);
    bc_flush(rt);

    w64 dir = bc_get(dev, E2_DATA_START);
    cc_tick();
    i = 0;
    while (i < 1024) {
        bcb_set_byte(dir, i, 0);
        i = i + 1;
    }
    bcb_set32(dir, 0, E2_ROOT_INO);
    bcb_set32(dir, 4, 12);
    bcb_set_byte(dir, 8, 1);
    bcb_set_byte(dir, 9, 2);
    bcb_set_byte(dir, 10, 46);
    bcb_set32(dir, 12, E2_ROOT_INO);
    bcb_set32(dir, 16, 1024 - 12);
    bcb_set_byte(dir, 20, 2);
    bcb_set_byte(dir, 21, 2);
    bcb_set_byte(dir, 22, 46);
    bcb_set_byte(dir, 23, 46);
    bc_mark_dirty(dir);
    bc_flush(dir);
    return 0;
}

w64 e2_mount(w64 sb, w64 dev) {
    w64 s0 = bc_get(dev, SBLOCK);
    if (s0 == 0xFFFFFFFFFFFFFFFF) {
        kputs("[fs] e2_mount: bc_get fail\n");
        return ERR_IO;
    }
    if (bcb_16(s0, 56) != E2_MAGIC) {
        kputs("[fs] e2_mount: magic=");
        kput_hex(bcb_16(s0, 56));
        kputs(" slot=");
        kput_dec(s0);
        kputs(" cb_blk=");
        kput_dec(cb_blk[s0]);
        kputs(" disk=");
        kput_hex(rd_disk[SBLOCK * 1024 + 56] | (rd_disk[SBLOCK * 1024 + 57] << 8));
        kputs("\n");
        return ERR_INVAL;
    }
    sb_magic[sb] = E2_MAGIC;
    sb_dev[sb] = dev;
    sb_block_size[sb] = 1024;
    sb_type[sb] = FST_EXT2;
    w32 bpg = bcb_32(s0, 32);
    w32 ipg = bcb_32(s0, 40);
    // 磁盘超级块字段不可信：每块组 inode 数 ipg 必须落在 [1, E2_IPG]，
    // 否则后续 e2_iget 的 ino 范围判定与 inode 表定位（除以 E2_INODES_PER_BLK）
    // 可能被伪造字段突破，导致越界访问。
    if (ipg == 0 || ipg > E2_IPG) {
        kputs("[fs] e2_mount: ipg=");
        kput_dec(ipg);
        kputs("\n");
        return ERR_INVAL;
    }
    e2_bpg[sb] = E2_BPG;
    e2_ipg[sb] = ipg;
    e2_gd[sb] = E2_GD_BLOCK;
    e2_gbmp[sb] = E2_GBMP_BLOCK;
    e2_ibmp[sb] = E2_IBMP_BLOCK;
    e2_itable[sb] = E2_ITABLE_BLOCK;
    // 按总块数算块组数：total_blocks / 8192，向上取整。
    w32 total_blocks = bcb_32(s0, 32);
    w64 ng = total_blocks / E2_BPG;
    if (total_blocks % E2_BPG != 0) {
        ng = ng + 1;
    }
    e2_ngroups[sb] = ng;
    e2_total[sb] = total_blocks;
    return 0;
}

w64 e2_iget(w64 sb, w64 ino) {
    // 磁盘 inode 号边界校验：合法范围 [1, ngroups*ipg]，越界（伪造目录项 rec_inode）
    // 直接拒绝，防止 e2_unlink 按 rec_inode/8 定位 inode 位图时越界写。
    w64 max_ino = e2_ngroups[sb] * e2_ipg[sb];
    if (ino < 1 || ino > max_ino) {
        return 0xFFFFFFFFFFFFFFFF;
    }
    w64 prev = fi_find_inode(sb, ino);
    if (prev != 0xFFFFFFFFFFFFFFFF) {
        return prev;
    }
    w64 inode = fi_iget(sb, ino);
    if (inode == 0xFFFFFFFFFFFFFFFF) {
        return 0xFFFFFFFFFFFFFFFF;
    }
    w64 g = (ino - 1) / e2_ipg[sb];
    w64 base = (ino - 1) % e2_ipg[sb];
    w64 tblock = base / E2_INODES_PER_BLK;
    w64 tslot = base % E2_INODES_PER_BLK;
    w64 tb = bc_get(sb_dev[sb], e2_itable[sb] + g * (e2_ipg[sb] / E2_INODES_PER_BLK) + tblock);
    cc_tick();
    w64 off = tslot * E2_INODE_SIZE;
    w32 mode = bcb_16(tb, off + 0);
    if (mode & SF_IFDIR) {
        in_type[inode] = IFT_DIR;
    } else if (mode & SF_IFREG) {
        in_type[inode] = IFT_REG;
    } else if (mode & SF_IFLNK) {
        in_type[inode] = IFT_SYMLNK;
    } else {
        in_type[inode] = IFT_UNDEF;
    }
    in_mode[inode] = mode;
    in_size[inode] = bcb_32(tb, off + 4);
    in_nlink[inode] = bcb_16(tb, off + 26);
    in_blocks[inode] = bcb_32(tb, off + 28);
    w64 k = 0;
    while (k < 12) {
        w64 blk = bcb_32(tb, off + 40 + k * 4);
        // 数据块指针必须是 [E2_DATA_START, e2_total[sb]) 内的合法块号，否则清零，
        // 防止伪造块指针在 e2_read/e2_write/e2_free_block 中触发越界访问。
        if (blk < E2_DATA_START || blk >= e2_total[sb]) {
            blk = 0;
        }
        e2_block[inode * 12 + k] = blk;
        k = k + 1;
    }
    w64 ind = bcb_32(tb, off + E2_INDIRECT_OFF);
    if (ind < E2_DATA_START || ind >= e2_total[sb]) {
        ind = 0;
    }
    e2_indirect[inode] = ind;
    return inode;
}

w64 e2_bmap(w64 sb, w64 inode, w64 lblock) {
    if (lblock < 12) {
        return e2_block[inode * 12 + lblock];
    }
    w64 idx = lblock - 12;
    if (idx >= E2_PTRS_PER_BLK) {
        return 0;
    }
    if (e2_indirect[inode] == 0) {
        return 0;
    }
    w64 slot = bc_get(sb_dev[sb], e2_indirect[inode]);
    cc_tick();
    w64 blk = bcb_32(slot, idx * 4);
    if (blk < E2_DATA_START || blk >= e2_total[sb]) {
        return 0;
    }
    return blk;
}

w64 e2_len(wstring s) {
    w64 n = 0;
    while (s[n] != 0) {
        n = n + 1;
    }
    return n;
}

w64 e2_rd_ino = 0;
w64 e2_rd_nlen = 0;
w8  e2_rd_name[64];

w64 e2_readdir_ino(w64 sb, w64 dirino, w64 kth) {
    w64 ino = e2_iget(sb, dirino);
    if (ino == 0xFFFFFFFFFFFFFFFF) {
        return 0;
    }
    w64 total = in_size[ino];
    w64 lblock = 0;
    w64 off = 0;
    w64 seen = 0;
    while (off < total) {
        w64 phys = e2_bmap(sb, ino, lblock);
        if (phys == 0) {
            break;
        }
        w64 slot = bc_get(sb_dev[sb], phys);
        cc_tick();
        w64 n = 0;
        while (n < 1024) {
            w32 rec_inode = bcb_32(slot, n);
            w32 rec_len = bcb_16(slot, n + 4);
            w32 name_len = bcb_byte(slot, n + 8);
            if (rec_inode == 0 || rec_len == 0) {
                break;
            }
            // 目录项长度字段来自磁盘，不可信：rec_len 至少为 12 且不得越过块尾，
            // name_len 不得超过 rec_len - 12，防止后续 bcb_byte(slot, n + 12 + m) 越界。
            if (rec_len < 12 || rec_len > 1024 - n) {
                break;
            }
            if (name_len > rec_len - 12) {
                name_len = rec_len - 12;
            }
            if (seen == kth) {
                e2_rd_ino = rec_inode;
                e2_rd_nlen = name_len;
                w64 m = 0;
                while (m < name_len && m < 63) {
                    e2_rd_name[m] = bcb_byte(slot, n + 12 + m);
                    m = m + 1;
                }
                e2_rd_name[m] = 0;
                return 1;
            }
            seen = seen + 1;
            n = n + rec_len;
        }
        off = off + E2_BSIZE;
        lblock = lblock + 1;
    }
    return 0;
}

w64 e2_find_off(w64 sb, w64 dirino, wstring path, w64 start, w64 len) {
    w64 ino = e2_iget(sb, dirino);
    if (ino == 0xFFFFFFFFFFFFFFFF) {
        return 0;
    }
    w64 total = in_size[ino];
    w64 lblock = 0;
    w64 off = 0;
    while (off < total) {
        w64 phys = e2_bmap(sb, ino, lblock);
        if (phys == 0) {
            break;
        }
        w64 slot = bc_get(sb_dev[sb], phys);
        cc_tick();
        w64 n = 0;
        while (n < 1024) {
            w32 rec_inode = bcb_32(slot, n);
            w32 rec_len = bcb_16(slot, n + 4);
            w32 name_len = bcb_byte(slot, n + 8);
            if (rec_inode == 0 || rec_len == 0) {
                break;
            }
            // 目录项长度字段来自磁盘，不可信：rec_len 至少为 12 且不得越过块尾，
            // name_len 不得超过 rec_len - 12，防止后续 bcb_byte(slot, n + 12 + m) 越界。
            if (rec_len < 12 || rec_len > 1024 - n) {
                break;
            }
            if (name_len > rec_len - 12) {
                name_len = rec_len - 12;
            }
            w32 m = 0;
            w64 matches = 1;
            if (name_len != len) {
                matches = 0;
            }
            while (m < name_len && m < len) {
                if (bcb_byte(slot, n + 12 + m) != path[start + m]) {
                    matches = 0;
                }
                m = m + 1;
            }
            if (matches == 1) {
                return rec_inode;
            }
            n = n + rec_len;
        }
        off = off + E2_BSIZE;
        lblock = lblock + 1;
    }
    return 0;
}

w64 e2_read(w64 f, w64 bufbase, w64 count) {
    w64 inode = f_inode[f];
    w64 fsize = in_size[inode];
    w64 pos = f_pos[f];
    w64 written = 0;
    while (written < count && pos < fsize) {
        w64 lblock = pos / E2_BSIZE;
        w64 inoff = pos % E2_BSIZE;
        w64 phys = e2_bmap(in_sb[inode], inode, lblock);
        if (phys == 0) {
            break;
        }
        w64 slot = bc_get(sb_dev[in_sb[inode]], phys);
        cc_tick();
        w64 n = inoff;
        while (n < E2_BSIZE && written < count && pos < fsize) {
            cb_data[bufbase + written] = bcb_byte(slot, n);
            n = n + 1;
            written = written + 1;
            pos = pos + 1;
        }
        f_pos[f] = pos;
    }
    return written;
}

w64 e2_alloc_block(w64 sb) {
    w64 dev = sb_dev[sb];
    w64 total = blk_capacity(dev);
    // 多组扫描：每组查自己的块位图，位图按组内偏移索引。
    // 4MB 磁盘只有 1 组（g=0），local = blk，与原全局索引等价。
    w64 g = 0;
    while (g * E2_BPG < total) {
        w64 bm = bc_get(dev, e2_gbmp_of(g * E2_BPG));
        cc_tick();
        w64 blk = g * E2_BPG;
        if (g == 0) {
            blk = E2_DATA_START;  // 组0跳过超级块/GD/位图/itable
        }
        w64 end = (g + 1) * E2_BPG;
        if (end > total) {
            end = total;
        }
        while (blk < end) {
            w64 local = blk - g * E2_BPG;
            w64 byte = local / 8;
            w64 bit = local % 8;
            if ((bcb_byte(bm, byte) & (1 << bit)) == 0) {
                bcb_set_byte(bm, byte, bcb_byte(bm, byte) | (1 << bit));
                bc_mark_dirty(bm);
                bc_flush(bm);
                return blk;
            }
            blk = blk + 1;
        }
        g = g + 1;
    }
    return 0;
}

void e2_free_block(w64 sb, w64 blk) {
    // 块号必须落在数据区，否则直接拒绝，防止伪造块号越界写块位图。
    w64 total = blk_capacity(sb_dev[sb]);
    if (blk < E2_DATA_START || blk >= total) {
        return;
    }
    // 按块号算所属块组，清对应组位图的组内偏移位。
    w64 g = blk / E2_BPG;
    w64 bm = bc_get(sb_dev[sb], e2_gbmp_of(blk));
    cc_tick();
    w64 local = blk - g * E2_BPG;
    w64 byte = local / 8;
    w64 bit = local % 8;
    bcb_set_byte(bm, byte, bcb_byte(bm, byte) & ~(1 << bit));
    bc_mark_dirty(bm);
    bc_flush(bm);
}

w64 e2_alloc_inode(w64 sb) {
    w64 dev = sb_dev[sb];
    w64 total = blk_capacity(dev);
    // 多组扫描：每组查自己的 inode 位图，位图按组内偏移索引。
    w64 ngroups = total / E2_BPG;
    if (total % E2_BPG != 0) {
        ngroups = ngroups + 1;
    }
    w64 g = 0;
    while (g < ngroups) {
        w64 im = bc_get(dev, e2_ibmp_of(g * E2_IPG + 1));
        cc_tick();
        // 组0跳过 ino 1(unused) 和 2(root)；其他组从组首 ino 开始。
        w64 start = g * E2_IPG + 1;
        if (g == 0) {
            start = 3;
        }
        w64 end = (g + 1) * E2_IPG + 1;
        w64 i = start;
        while (i < end) {
            w64 local = (i - 1) - g * E2_IPG;
            w64 byte = local / 8;
            w64 bit = local % 8;
            if ((bcb_byte(im, byte) & (1 << bit)) == 0) {
                bcb_set_byte(im, byte, bcb_byte(im, byte) | (1 << bit));
                bc_mark_dirty(im);
                bc_flush(im);
                return i;
            }
            i = i + 1;
        }
        g = g + 1;
    }
    return 0;
}

w64 e2_write_inode(w64 sb, w64 ino, w64 inode) {
    w64 g = (ino - 1) / e2_ipg[sb];
    w64 base = (ino - 1) % e2_ipg[sb];
    w64 tblock = base / E2_INODES_PER_BLK;
    w64 tslot = base % E2_INODES_PER_BLK;
    w64 tb = bc_get(sb_dev[sb], e2_itable[sb] + g * (e2_ipg[sb] / E2_INODES_PER_BLK) + tblock);
    cc_tick();
    w64 off = tslot * E2_INODE_SIZE;
    w64 mode = 0;
    if (in_type[inode] == IFT_DIR) {
        mode = SF_IFDIR;
    } else if (in_type[inode] == IFT_REG) {
        mode = SF_IFREG;
    } else if (in_type[inode] == IFT_SYMLNK) {
        mode = SF_IFLNK;
    }
    mode = mode | 0x1A4;
    bcb_set16(tb, off + 0, mode);
    bcb_set32(tb, off + 4, in_size[inode]);
    bcb_set16(tb, off + 26, in_nlink[inode]);
    bcb_set32(tb, off + 28, in_blocks[inode]);
    w64 k = 0;
    while (k < 12) {
        bcb_set32(tb, off + 40 + k * 4, e2_block[inode * 12 + k]);
        k = k + 1;
    }
    bcb_set32(tb, off + E2_INDIRECT_OFF, e2_indirect[inode]);
    bc_mark_dirty(tb);
    bc_flush(tb);
    return 0;
}

w64 e2_add_entry(w64 sb, w64 dirino, wstring name, w64 type) {
    w64 dinode = e2_iget(sb, dirino);
    if (dinode == 0xFFFFFFFFFFFFFFFF) {
        return 0;
    }
    w64 len = e2_len(name);
    if (len > 256) {
        return 0;
    }
    w64 ino = e2_alloc_inode(sb);
    if (ino == 0) {
        return 0;
    }
    w64 inode = e2_iget(sb, ino);
    in_type[inode] = type;
    in_nlink[inode] = 1;
    in_size[inode] = 0;
    in_blocks[inode] = 0;
    if (type == IFT_DIR) {
        in_mode[inode] = 0x4000;
        in_nlink[inode] = 2;
    }
    w64 blk = e2_alloc_block(sb);
    if (blk == 0) {
        return 0;
    }
    w64 slot = bc_get(sb_dev[sb], blk);
    cc_tick();
    w64 z = 0;
    while (z < 1024) {
        bcb_set_byte(slot, z, 0);
        z = z + 1;
    }
    bcb_set32(slot, 0, ino);
    bcb_set16(slot, 4, 1024);
    bcb_set_byte(slot, 8, len);
    bcb_set_byte(slot, 9, type);
    w64 m = 0;
    while (m < len) {
        bcb_set_byte(slot, 12 + m, name[m]);
        m = m + 1;
    }
    bc_mark_dirty(slot);
    bc_flush(slot);
    w64 si = 0;
    while (si < 12) {
        if (e2_block[dinode * 12 + si] == 0) {
            e2_block[dinode * 12 + si] = blk;
            break;
        }
        si = si + 1;
    }
    in_size[dinode] = in_size[dinode] + 1024;
    in_blocks[dinode] = in_blocks[dinode] + 1;
    in_nlink[dinode] = in_nlink[dinode] + 1;
    e2_write_inode(sb, dirino, dinode);
    e2_write_inode(sb, ino, inode);
    return inode;
}

w64 e2_write(w64 f, w64 bufbase, w64 count) {
    w64 inode = f_inode[f];
    w64 sb = in_sb[inode];
    w64 pos = f_pos[f];
    w64 written = 0;
    while (written < count) {
        w64 lblock = pos / E2_BSIZE;
        w64 inoff = pos % E2_BSIZE;
        if (lblock >= 12 + E2_PTRS_PER_BLK) {
            f_pos[f] = pos;
            return written;
        }
        w64 phys = e2_bmap(sb, inode, lblock);
        if (phys == 0) {
            if (lblock < 12) {
                phys = e2_alloc_block(sb);
                if (phys == 0) {
                    break;
                }
                w64 zb = bc_get(sb_dev[sb], phys);
                cc_tick();
                w64 zz = 0;
                while (zz < 1024) {
                    bcb_set_byte(zb, zz, 0);
                    zz = zz + 1;
                }
                bc_mark_dirty(zb);
                bc_flush(zb);
                e2_block[inode * 12 + lblock] = phys;
            } else {
                w64 idx = lblock - 12;
                if (e2_indirect[inode] == 0) {
                    w64 ib = e2_alloc_block(sb);
                    if (ib == 0) {
                        break;
                    }
                    w64 islot = bc_get(sb_dev[sb], ib);
                    cc_tick();
                    w64 iz = 0;
                    while (iz < 1024) {
                        bcb_set_byte(islot, iz, 0);
                        iz = iz + 1;
                    }
                    bc_mark_dirty(islot);
                    bc_flush(islot);
                    e2_indirect[inode] = ib;
                }
                w64 islot = bc_get(sb_dev[sb], e2_indirect[inode]);
                cc_tick();
                phys = bcb_32(islot, idx * 4);
                if (phys == 0) {
                    phys = e2_alloc_block(sb);
                    if (phys == 0) {
                        break;
                    }
                    w64 zb = bc_get(sb_dev[sb], phys);
                    cc_tick();
                    w64 zz = 0;
                    while (zz < 1024) {
                        bcb_set_byte(zb, zz, 0);
                        zz = zz + 1;
                    }
                    bc_mark_dirty(zb);
                    bc_flush(zb);
                    bcb_set32(islot, idx * 4, phys);
                    bc_mark_dirty(islot);
                    bc_flush(islot);
                }
            }
        }
        w64 slot = bc_get(sb_dev[sb], phys);
        cc_tick();
        bcb_set_byte(slot, inoff, cb_data[bufbase + written]);
        bc_mark_dirty(slot);
        if (pos >= in_size[inode]) {
            in_size[inode] = in_size[inode] + 1;
        }
        written = written + 1;
        pos = pos + 1;
        f_pos[f] = pos;
    }
    w64 used = 0;
    w64 c = 0;
    while (c < 12) {
        if (e2_block[inode * 12 + c] != 0) {
            used = used + 1;
        }
        c = c + 1;
    }
    if (e2_indirect[inode] != 0) {
        used = used + 1;
        w64 islot2 = bc_get(sb_dev[sb], e2_indirect[inode]);
        cc_tick();
        w64 d = 0;
        while (d < E2_PTRS_PER_BLK) {
            if (bcb_32(islot2, d * 4) != 0) {
                used = used + 1;
            }
            d = d + 1;
        }
    }
    in_blocks[inode] = used;
    e2_write_inode(sb, in_ino[inode], inode);
    return written;
}

// ============================================================
// [EXECUTIVE] File System Manager ext2 删除 / 硬链接
//     删除目录项：释放目录数据块并压缩父目录块数组；目标 inode 引用
//     计数减一，归零后回收其数据块与 inode 位图。
//     硬链接：把已存在 inode 挂到指定目录下（供 rename 复用）。
// ============================================================
w64 e2_unlink(w64 sb, w64 dirino, wstring name) {
    w64 dinode = e2_iget(sb, dirino);
    if (dinode == 0xFFFFFFFFFFFFFFFF) {
        return ERR_NOENT;
    }
    w64 len = e2_len(name);
    w64 total = in_size[dinode];
    w64 lblock = 0;
    w64 off = 0;
    while (off < total) {
        w64 phys = e2_bmap(sb, dinode, lblock);
        if (phys == 0) {
            break;
        }
        w64 slot = bc_get(sb_dev[sb], phys);
        cc_tick();
        w64 n = 0;
        while (n < 1024) {
            w32 rec_inode = bcb_32(slot, n);
            w32 rec_len = bcb_16(slot, n + 4);
            w32 name_len = bcb_byte(slot, n + 8);
            if (rec_inode == 0 || rec_len == 0) {
                break;
            }
            // 目录项长度字段来自磁盘，不可信：rec_len 至少为 12 且不得越过块尾，
            // name_len 不得超过 rec_len - 12，防止后续 bcb_byte(slot, n + 12 + m) 越界。
            if (rec_len < 12 || rec_len > 1024 - n) {
                break;
            }
            if (name_len > rec_len - 12) {
                name_len = rec_len - 12;
            }
            w64 m = 0;
            w64 matches = 1;
            if (name_len != len) {
                matches = 0;
            }
            while (m < name_len && m < len) {
                if (bcb_byte(slot, n + 12 + m) != name[m]) {
                    matches = 0;
                }
                m = m + 1;
            }
            if (matches == 1) {
                e2_free_block(sb, phys);
                w64 k = lblock;
                while (k < 11) {
                    e2_block[dinode * 12 + k] = e2_block[dinode * 12 + k + 1];
                    k = k + 1;
                }
                e2_block[dinode * 12 + 11] = 0;
                in_size[dinode] = in_size[dinode] - 1024;
                if (in_blocks[dinode] > 0) {
                    in_blocks[dinode] = in_blocks[dinode] - 1;
                }
                if (in_nlink[dinode] > 0) {
                    in_nlink[dinode] = in_nlink[dinode] - 1;
                }
                e2_write_inode(sb, dirino, dinode);
                w64 target = e2_iget(sb, rec_inode);
                if (target != 0xFFFFFFFFFFFFFFFF) {
                    if (in_nlink[target] > 0) {
                        in_nlink[target] = in_nlink[target] - 1;
                    }
                    if (in_nlink[target] == 0) {
                        w64 b = 0;
                        while (b < 12) {
                            if (e2_block[target * 12 + b] != 0) {
                                e2_free_block(sb, e2_block[target * 12 + b]);
                                e2_block[target * 12 + b] = 0;
                            }
                            b = b + 1;
                        }
                        if (e2_indirect[target] != 0) {
                            w64 islot = bc_get(sb_dev[sb], e2_indirect[target]);
                            cc_tick();
                            w64 d = 0;
                            while (d < E2_PTRS_PER_BLK) {
                                w64 blk = bcb_32(islot, d * 4);
                                if (blk != 0) {
                                    e2_free_block(sb, blk);
                                }
                                d = d + 1;
                            }
                            e2_free_block(sb, e2_indirect[target]);
                            e2_indirect[target] = 0;
                        }
                        in_size[target] = 0;
                        in_blocks[target] = 0;
                        // 清 inode 位图：按 rec_inode 算所属块组，清组内偏移位。
                        w64 ig = (rec_inode - 1) / e2_ipg[sb];
                        w64 im = bc_get(sb_dev[sb], e2_ibmp_of(rec_inode));
                        cc_tick();
                        w64 local = (rec_inode - 1) - ig * e2_ipg[sb];
                        w64 byte = local / 8;
                        w64 bit = local % 8;
                        bcb_set_byte(im, byte, bcb_byte(im, byte) & ~(1 << bit));
                        bc_mark_dirty(im);
                        bc_flush(im);
                    }
                    e2_write_inode(sb, rec_inode, target);
                }
                return ERR_NONE;
            }
            n = n + rec_len;
        }
        off = off + E2_BSIZE;
        lblock = lblock + 1;
    }
    return ERR_NOENT;
}

w64 e2_link(w64 sb, w64 dirino, wstring name, w64 target_ino) {
    w64 dinode = e2_iget(sb, dirino);
    if (dinode == 0xFFFFFFFFFFFFFFFF) {
        return ERR_NOENT;
    }
    w64 target = e2_iget(sb, target_ino);
    if (target == 0xFFFFFFFFFFFFFFFF) {
        return ERR_NOENT;
    }
    w64 len = e2_len(name);
    if (len > 256) {
        return ERR_INVAL;
    }
    w64 blk = e2_alloc_block(sb);
    if (blk == 0) {
        return ERR_NOSPC;
    }
    w64 slot = bc_get(sb_dev[sb], blk);
    cc_tick();
    w64 z = 0;
    while (z < 1024) {
        bcb_set_byte(slot, z, 0);
        z = z + 1;
    }
    bcb_set32(slot, 0, target_ino);
    bcb_set16(slot, 4, 1024);
    bcb_set_byte(slot, 8, len);
    bcb_set_byte(slot, 9, in_type[target]);
    w64 m = 0;
    while (m < len) {
        bcb_set_byte(slot, 12 + m, name[m]);
        m = m + 1;
    }
    bc_mark_dirty(slot);
    bc_flush(slot);
    w64 si = 0;
    while (si < 12) {
        if (e2_block[dinode * 12 + si] == 0) {
            e2_block[dinode * 12 + si] = blk;
            break;
        }
        si = si + 1;
    }
    if (si == 12) {
        e2_free_block(sb, blk);
        return ERR_NOSPC;
    }
    in_size[dinode] = in_size[dinode] + 1024;
    in_blocks[dinode] = in_blocks[dinode] + 1;
    in_nlink[dinode] = in_nlink[dinode] + 1;
    in_nlink[target] = in_nlink[target] + 1;
    e2_write_inode(sb, dirino, dinode);
    e2_write_inode(sb, target_ino, target);
    return ERR_NONE;
}

// ============================================================
// [EXECUTIVE] File System Manager VFS 入口
// 7. vfs：虚拟文件系统入口（挂载根 / 打开 / 读 / 写 / 关）
// ============================================================
w64 vfs_root_sb = 0xFFFFFFFFFFFFFFFF;
w64 vfs_parent_sb = 0xFFFFFFFFFFFFFFFF;

w64 vfs_mount_root(w64 dev) {
    w64 sb = wp_alloc();
    if (sb == 0xFFFFFFFFFFFFFFFF) {
        kputs("[fs] mount: wp_alloc NOMEM\n");
        return ERR_NOMEM;
    }
    // 超级块平行数组固定为 1024：池分配下标超出则归还并报错，避免越界写。
    if (sb >= 1024) {
        wp_free(sb);
        kputs("[fs] mount: sb>=1024\n");
        return ERR_NOMEM;
    }
    sb_inode_head[sb] = wl_alloc();
    if (sb_inode_head[sb] == WL_NIL) {
        kputs("[fs] mount: wl_alloc NIL\n");
        return ERR_NOMEM;
    }
    wl_head(sb_inode_head[sb]);
    w64 r = e2_mount(sb, dev);
    if (r != ERR_NONE) {
        kputs("[fs] mount: e2_mount err=");
        kput_dec(r);
        kputs("\n");
        return r;
    }
    w64 ri = e2_iget(sb, E2_ROOT_INO);
    if (ri == 0xFFFFFFFFFFFFFFFF) {
        kputs("[fs] mount: e2_iget fail\n");
        return ERR_IO;
    }
    sb_root_inode[sb] = ri;
    vfs_root_sb = sb;
    return ERR_NONE;
}

// ============================================================
// [EXECUTIVE] 多挂载点表
//     VFS 根（vfs_root_sb）始终是 RAM disk；真实磁盘（IDE/AHCI）
//     通过 vfs_mount 登记到 mtab 表，后续按 dev 查 sb 访问。
//     路径前缀 /dev/hdN 在 resolve 阶段查表切换 sb（见 vfs_open）。
// ============================================================
w64 VFS_MTAB_MAX = 8;
w64 vfs_mtab_dev[8];
w64 vfs_mtab_sb[8];
w64 vfs_mtab_n = 0;

w64 vfs_mount(w64 dev) {
    if (vfs_mtab_n >= VFS_MTAB_MAX) {
        return ERR_NOMEM;
    }
    w64 i = 0;
    while (i < vfs_mtab_n) {
        if (vfs_mtab_dev[i] == dev) {
            return ERR_NONE;  // 幂等
        }
        i = i + 1;
    }
    w64 sb = wp_alloc();
    if (sb == 0xFFFFFFFFFFFFFFFF) {
        return ERR_NOMEM;
    }
    if (sb >= 1024) {
        wp_free(sb);
        return ERR_NOMEM;
    }
    sb_inode_head[sb] = wl_alloc();
    if (sb_inode_head[sb] == WL_NIL) {
        return ERR_NOMEM;
    }
    wl_head(sb_inode_head[sb]);
    w64 r = e2_mount(sb, dev);
    if (r != ERR_NONE) {
        return r;
    }
    w64 ri = e2_iget(sb, E2_ROOT_INO);
    if (ri == 0xFFFFFFFFFFFFFFFF) {
        return ERR_IO;
    }
    sb_root_inode[sb] = ri;
    vfs_mtab_dev[vfs_mtab_n] = dev;
    vfs_mtab_sb[vfs_mtab_n] = sb;
    vfs_mtab_n = vfs_mtab_n + 1;
    return ERR_NONE;
}

w64 vfs_mtab_lookup(w64 dev) {
    w64 i = 0;
    while (i < vfs_mtab_n) {
        if (vfs_mtab_dev[i] == dev) {
            return vfs_mtab_sb[i];
        }
        i = i + 1;
    }
    return 0xFFFFFFFFFFFFFFFF;
}

void vfs_init() {
    wp_alloc();
    w64 i = 0;
    while (i < 1024) {
        sb_root_inode[i] = 0xFFFFFFFFFFFFFFFF;
        i = i + 1;
    }
    ihash_init();
    fs_register(FST_EXT2, vhash("ext2"));
    fs_register(FST_TMPFS, vhash("tmpfs"));
    fs_register(FST_PROC, vhash("proc"));
}

w64 vfs_open(wstring path, w64 flags) {
    if (path[0] != '/') {
        return ERR_INVAL;
    }
    if (vfs_root_sb == 0xFFFFFFFFFFFFFFFF) {
        return ERR_NODEV;
    }
    w64 sb = vfs_root_sb;
    w64 cur = sb_root_inode[sb];
    w64 pos = 0;
    while (path[pos] == '/') {
        pos = pos + 1;
    }
    // 识别 /dev/hdN 前缀：第一分量 "dev"，第二分量 "hdN"，
    // 查 mtab 切换到真实磁盘 sb 与根 inode；未命中则回退到根目录 resolve。
    if (path[pos] == 'd' && path[pos+1] == 'e' && path[pos+2] == 'v' &&
        (path[pos+3] == '/' || path[pos+3] == 0)) {
        w64 save = pos;
        pos = pos + 3;
        while (path[pos] == '/') {
            pos = pos + 1;
        }
        if (path[pos] == 'h' && path[pos+1] == 'd') {
            w64 k = pos + 2;
            w64 devn = 0;
            while (path[k] >= '0' && path[k] <= '9') {
                devn = devn * 10 + (path[k] - '0');
                k = k + 1;
            }
            w64 alt = vfs_mtab_lookup(devn);
            if (alt != 0xFFFFFFFFFFFFFFFF) {
                sb = alt;
                cur = sb_root_inode[sb];
                pos = k;
                while (path[pos] == '/') {
                    pos = pos + 1;
                }
            } else {
                pos = save;
            }
        } else {
            pos = save;
        }
    }
    while (path[pos] != 0) {
        w64 st = pos;
        while (path[pos] != 0 && path[pos] != '/') {
            pos = pos + 1;
        }
        w64 ln = pos - st;
        w64 nextino = e2_find_off(sb, in_ino[cur], path, st, ln);
        if (nextino == 0) {
            return ERR_NOENT;
        }
        while (path[pos] == '/') {
            pos = pos + 1;
        }
        cur = e2_iget(sb, nextino);
        if (cur == 0xFFFFFFFFFFFFFFFF) {
            return ERR_IO;
        }
    }
    w64 f = wp_alloc();
    if (f == 0xFFFFFFFFFFFFFFFF) {
        return ERR_NOMEM;
    }
    // 文件描述符数组固定为 MAX_FD：超出范围归还池并报错，避免越界写。
    if (f >= MAX_FD) {
        wp_free(f);
        return ERR_NOMEM;
    }
    f_dentry[f] = 0xFFFFFFFFFFFFFFFF;
    f_inode[f] = cur;
    f_pos[f] = 0;
    f_flags[f] = flags;
    f_fs_type[f] = sb_type[sb];
    in_ref[cur] = in_ref[cur] + 1;
    return f;
}

w64 vfs_read(w64 f, w64 bufbase, w64 count) {
    if (f >= MAX_FD) { return ERR_INVAL; }
    if (sb_type[vfs_root_sb] == FST_EXT2) {
        return e2_read(f, bufbase, count);
    }
    return ERR_INVAL;
}

w64 vfs_write(w64 f, w64 bufbase, w64 count) {
    if (f >= MAX_FD) { return ERR_INVAL; }
    if (sb_type[vfs_root_sb] == FST_EXT2) {
        return e2_write(f, bufbase, count);
    }
    return ERR_INVAL;
}

w64 vfs_create_at_root(wstring name, w64 type) {
    if (vfs_root_sb == 0xFFFFFFFFFFFFFFFF) {
        return ERR_NODEV;
    }
    w64 n = e2_add_entry(vfs_root_sb, E2_ROOT_INO, name, type);
    if (n == 0) {
        return ERR_IO;
    }
    return ERR_NONE;
}

w64 vfs_lseek(w64 f, w64 off, w64 whence) {
    if (f >= MAX_FD) { return ERR_INVAL; }
    if (whence == 0) {
        f_pos[f] = off;
    }
    return f_pos[f];
}

w64 vfs_close(w64 f) {
    if (f >= MAX_FD) { return ERR_INVAL; }
    if (f_inode[f] != 0xFFFFFFFFFFFFFFFF &&
        f_inode[f] != 0xFFFFFFFFFFFFFFFE) {
        fi_iput(f_inode[f]);
    }
    wp_free(f);
    return ERR_NONE;
}

// ============================================================
// [EXECUTIVE] File System Manager VFS 目录 / 元数据操作补全
//     多级目录 create / unlink、readdir、stat / fstat、truncate、rename。
//     路径解析：定位父目录 inode 与最后一个名字分量。
// ============================================================
w64 vfs_parent_ino = 0xFFFFFFFFFFFFFFFF;
w64 vfs_name_off = 0;
w64 vfs_name_len = 0;

w64 vfs_resolve_parent(wstring path) {
    if (path[0] != '/') {
        return ERR_INVAL;
    }
    if (vfs_root_sb == 0xFFFFFFFFFFFFFFFF) {
        return ERR_NODEV;
    }
    w64 sb = vfs_root_sb;
    w64 cur = sb_root_inode[sb];
    w64 pos = 0;
    while (path[pos] == '/') {
        pos = pos + 1;
    }
    // 识别 /dev/hdN 前缀：与 vfs_open 一致，查 mtab 切换 sb
    if (path[pos] == 'd' && path[pos+1] == 'e' && path[pos+2] == 'v' &&
        (path[pos+3] == '/' || path[pos+3] == 0)) {
        w64 save = pos;
        pos = pos + 3;
        while (path[pos] == '/') {
            pos = pos + 1;
        }
        if (path[pos] == 'h' && path[pos+1] == 'd') {
            w64 k = pos + 2;
            w64 devn = 0;
            while (path[k] >= '0' && path[k] <= '9') {
                devn = devn * 10 + (path[k] - '0');
                k = k + 1;
            }
            w64 alt = vfs_mtab_lookup(devn);
            if (alt != 0xFFFFFFFFFFFFFFFF) {
                sb = alt;
                cur = sb_root_inode[sb];
                pos = k;
                while (path[pos] == '/') {
                    pos = pos + 1;
                }
            } else {
                pos = save;
            }
        } else {
            pos = save;
        }
    }
    w64 i = pos;
    w64 last = 0xFFFFFFFFFFFFFFFF;
    while (path[i] != 0) {
        if (path[i] == '/') {
            last = i;
        }
        i = i + 1;
    }
    if (last == 0xFFFFFFFFFFFFFFFF) {
        return ERR_INVAL;
    }
    vfs_name_off = last + 1;
    vfs_name_len = i - (last + 1);
    while (pos < last) {
        w64 st = pos;
        while (pos < last && path[pos] != '/') {
            pos = pos + 1;
        }
        w64 ln = pos - st;
        w64 nextino = e2_find_off(sb, in_ino[cur], path, st, ln);
        if (nextino == 0) {
            return ERR_NOENT;
        }
        while (path[pos] == '/') {
            pos = pos + 1;
        }
        cur = e2_iget(sb, nextino);
        if (cur == 0xFFFFFFFFFFFFFFFF) {
            return ERR_IO;
        }
    }
    vfs_parent_sb = sb;
    vfs_parent_ino = cur;
    return ERR_NONE;
}

w8 vfs_name_buf[32];

w64 vfs_name_copy(wstring path) {
    w64 i = 0;
    while (i < vfs_name_len && i < 31) {
        vfs_name_buf[i] = path[vfs_name_off + i];
        i = i + 1;
    }
    vfs_name_buf[i] = 0;
    return i;
}

w64 vfs_create(wstring path, w64 type) {
    w64 r = vfs_resolve_parent(path);
    if (r != ERR_NONE) {
        return r;
    }
    vfs_name_copy(path);
    if (vfs_name_len == 0) {
        return ERR_INVAL;
    }
    w64 n = e2_add_entry(vfs_parent_sb, in_ino[vfs_parent_ino], vfs_name_buf, type);
    if (n == 0) {
        return ERR_IO;
    }
    return ERR_NONE;
}

w64 vfs_unlink(wstring path) {
    w64 r = vfs_resolve_parent(path);
    if (r != ERR_NONE) {
        return r;
    }
    vfs_name_copy(path);
    if (vfs_name_len == 0) {
        return ERR_INVAL;
    }
    return e2_unlink(vfs_parent_sb, in_ino[vfs_parent_ino], vfs_name_buf);
}

w64 vfs_readdir(w64 dirf, w64 kth, wstring namebuf, w64 cap) {
    if (dirf >= MAX_FD) { return 0; }
    w64 has = e2_readdir_ino(in_sb[f_inode[dirf]], in_ino[f_inode[dirf]], kth);
    if (has == 0) {
        return 0;
    }
    w64 i = 0;
    while (i < e2_rd_nlen && i + 1 < cap) {
        namebuf[i] = e2_rd_name[i];
        i = i + 1;
    }
    if (cap > 0) {
        namebuf[i] = 0;
    }
    return e2_rd_ino;
}

w64 vfs_stat_size = 0;
w64 vfs_stat_type = 0;

w64 vfs_fstat(w64 f) {
    if (f >= MAX_FD) { return ERR_INVAL; }
    vfs_stat_size = in_size[f_inode[f]];
    vfs_stat_type = in_type[f_inode[f]];
    return ERR_NONE;
}

w64 vfs_stat(wstring path) {
    w64 f = vfs_open(path, WF_RDONLY);
    if (f >= 0xFFFFFFFFFFFFFF00) {
        return ERR_NOENT;
    }
    vfs_stat_size = in_size[f_inode[f]];
    vfs_stat_type = in_type[f_inode[f]];
    vfs_close(f);
    return ERR_NONE;
}

w64 vfs_truncate(w64 f, w64 newsize) {
    if (f >= MAX_FD) { return ERR_INVAL; }
    w64 inode = f_inode[f];
    w64 sb = in_sb[inode];
    w64 maxblocks = 12 + E2_PTRS_PER_BLK;
    if (newsize > maxblocks * 1024) {
        newsize = maxblocks * 1024;
    }
    w64 newblocks = (newsize + 1023) / 1024;
    if (newblocks > maxblocks) {
        newblocks = maxblocks;
    }
    w64 k = newblocks;
    while (k < 12) {
        if (e2_block[inode * 12 + k] != 0) {
            e2_free_block(sb, e2_block[inode * 12 + k]);
            e2_block[inode * 12 + k] = 0;
        }
        k = k + 1;
    }
    if (newblocks <= 12) {
        if (e2_indirect[inode] != 0) {
            w64 islot = bc_get(sb_dev[sb], e2_indirect[inode]);
            cc_tick();
            w64 d = 0;
            while (d < E2_PTRS_PER_BLK) {
                w64 blk = bcb_32(islot, d * 4);
                if (blk != 0) {
                    e2_free_block(sb, blk);
                }
                d = d + 1;
            }
            e2_free_block(sb, e2_indirect[inode]);
            e2_indirect[inode] = 0;
        }
    } else {
        if (e2_indirect[inode] != 0) {
            w64 islot = bc_get(sb_dev[sb], e2_indirect[inode]);
            cc_tick();
            w64 idx = newblocks - 12;
            w64 d = idx;
            while (d < E2_PTRS_PER_BLK) {
                w64 blk = bcb_32(islot, d * 4);
                if (blk != 0) {
                    e2_free_block(sb, blk);
                    bcb_set32(islot, d * 4, 0);
                }
                d = d + 1;
            }
            bc_mark_dirty(islot);
            bc_flush(islot);
        }
    }
    in_size[inode] = newsize;
    in_blocks[inode] = newblocks;
    e2_write_inode(sb, in_ino[inode], inode);
    return ERR_NONE;
}

w64 vfs_rename(wstring oldpath, wstring newpath) {
    w64 f = vfs_open(oldpath, WF_RDONLY);
    if (f >= 0xFFFFFFFFFFFFFF00) {
        return ERR_NOENT;
    }
    w64 target_ino = in_ino[f_inode[f]];
    vfs_close(f);
    w64 r = vfs_resolve_parent(newpath);
    if (r != ERR_NONE) {
        return r;
    }
    vfs_name_copy(newpath);
    if (vfs_name_len == 0) {
        return ERR_INVAL;
    }
    r = e2_link(vfs_parent_sb, in_ino[vfs_parent_ino], vfs_name_buf, target_ino);
    if (r != ERR_NONE) {
        return r;
    }
    return vfs_unlink(oldpath);
}