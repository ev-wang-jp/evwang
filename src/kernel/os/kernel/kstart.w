// src/kernel/os/kernel/kstart.w -- WOS x86-64 3-layer kernel (main entry, imports hal/kernel/exec).
// 编译: wlang.exe src/kernel/kstart.w -native -> out.bin (VMA 0x100000 裸 flat 映像)
//
// ┌──────────────────────────────────────────────────────────────────────┐
// │ EXECUTIVE 执行体（上层 · 六个管理模块，仅暴露 API）                 │
// │   ┌─────────┐  ┌─────────┐  ┌──────────┐  ┌────────┐  ┌──────────┐ │
// │   │ Process │  │  File   │  │ Network  │  │ Memory │  │    IO    │ │
// │   │ Manager │  │ System  │  │ Manager  │  │Manager │  │ Manager  │ │
// │   │ (proc.w)│  │ (fs.w)  │  │ (net.w)  │  │(mem.w) │  │ (io.w)   │ │
// │   └────┬────┘  └────┬────┘  └────┬─────┘  └───┬────┘  └────┬─────┘ │
// │   ┌──────────┐                                                      │
// │   │  Config  │                                                      │
// │   │  Manager │                                                      │
// │   │(config.w)│                                                      │
// │   └────┬─────┘                                                      │
// │        │  Network Manager 提供完整 socket 栈（TCP/UDP/ICMP/ARP/IP）│
// │        │  能力对齐 Linux/Windows 网络接口；驱动间通信走 IO Manager │
// │        │  （自定义 WOS-DM 格式）；wnet 是用户态服务进程，          │
// │        │  经 IPC 消息队列与用户进程通信，实现 HTTP 等网络服务      │
// │        └──────────────────────────────▶ 调用内核原语 API            │
// │  Syscall int 0x80 分发入口由总文件 kstart.w 规定                     │
// └────────────────────────────────┼─────────────────────────────────────┘
//                                  │
// ┌────────────────────────────────┼─────────────────────────────────────┐
// │ KERNEL 内核（中层 · 纯原语工具层）                                   │
// │   ┌─────────────┐  ┌──────────────────────────┐  ┌──────────────┐   │
// │   │ Object Pool │  │ Kernel Support           │  │  Scheduler   │   │
// │   │  / wlist    │  │ (全局输出 / 时钟)         │  │  (调度原语)  │   │
// │   └──────┬──────┘  └────────────┬─────────────┘  └──────┬───────┘   │
// │          └──────────────────────┴────────────────────────┘           │
// └────────────────────────────────┼─────────────────────────────────────┘
//                                  │
// ┌────────────────────────────────┼─────────────────────────────────────┐
// │ HAL 硬件适配层（底层 · 适配硬件）                                    │
// │   ┌──────────┐ ┌───────────┐ ┌──────────┐ ┌────────┐ ┌─────────┐  │
// │   │ serial   │ │ PCI/e1000 │ │ AHCI/IDE │ │ ACPI   │ │  PS/2   │  │
// │   │ COM1     │ │ Ethernet  │ │ Storage  │ │ LAPIC  │ │ Keyboard│  │
// │   └──────────┘ └───────────┘ └──────────┘ └────────┘ └─────────┘  │
// │   ┌──────────┐ ┌───────────┐ ┌──────────┐ ┌──────────────────────┐ │
// │   │ GDT/IDT  │ │ PIC/PIT   │ │ VESA FB  │ │ W 内建: inb/outb/   │ │
// │   │ load_gdt │ │ pic_init  │ │ 0x80000  │ │         mem32/load_cr3│ │
// │   └──────────┘ └───────────┘ └──────────┘ └──────────────────────┘ │
// └──────────────────────────────────────────────────────────────────────┘
//
// 层间规则：
//   Executive ──▶ Kernel 原语 ──▶ HAL     (严格单向，底层不可反向调用)
//
// HAL API（所有 HAL 驱动必须通过以下原语暴露给上层）：
//   hal_serial_putc(char)            — 串口输出
//   hal_serial_getc(char*)           — 串口输入
//   hal_ide_read_sector(lba, buf)   — IDE PIO 读扇区
//   hal_ide_write_sector(lba, buf)  — IDE PIO 写扇区
//   hal_ahci_read_sector(port,lba,b) — AHCI 读扇区
//   hal_kbd_irq_register()          — 注册 IRQ1 键盘处理
//   hal_kbd_getc(char*)             — 非阻塞取键盘字符
//   hal_fb_putchar(x,y,ch)          — 帧缓冲输出字符
//   hal_pci_cfg_read32(bdf, reg)    — PCI 配置空间读
//   hal_e1000_send(pkt,len)         — e1000 发包
//   hal_e1000_poll()                — e1000 收包轮询
//   hal_acpi_madt_get(cpu_count*)   — ACPI MADT 取 CPU 数
//   hal_lapic_init_cpu()            — BSP/AP LAPIC 初始化
//   hal_ioapic_redirect(irq, lapic) — IOAPIC 重定向 IRQ
//   hal_smp_start_aps()             — SIPI 启动从核
//   hal_pic_enable_irq(n)           — 打开 PIC IRQ 线
//   hal_pic_disable_irq(n)          — 关闭 PIC IRQ 线
//   hal_pic_eoi(n)                  — 发 PIC EOI
//   hal_pit_init(freq)              — PIT 时钟初始化
//   hal_cpu_hlt()                   — 硬件 halt
//   hal_cpu_pause()                 — 硬件 pause


// ---- module imports (layer1 HAL -> layer2 kernel -> layer3 exec) ----
import hal.serial;
import hal.intr;
import hal.console;
import hal.ps2;
import hal.mouse;
import hal.fb;
import hal.irp;
import hal.ide;
import hal.pci;
import hal.e1000;
import hal.ahci;
import hal.smp;
import hal.exc;
import hal.irq;
import kernel.pool;
import kernel.support;
import kernel.sched;
import kernel.sync;
import kernel.timer;
import kernel.kmem;
import kernel.str;
import kernel.ipc;
import exec.io;
import exec.fs;
import exec.net;
import exec.proc;
import exec.config;
import exec.mem;
import exec.wosar;
import exec.gui_cfg;
import exec.gui;

// ============================================================
// [EXECUTIVE] Syscall 系统调用分发入口（由总文件 kstart.w 规定）
//   用户态经 int 0x80 调用，SYS_* 分发表，参数 rdi/rsi/rdx，返回 rax。
//   分发入口由总文件统一规定，具体各管理 API 由执行体/内核原语实现。
// ============================================================
w64 SYS_EXIT = 0;
w64 SYS_PRINT = 1;
w64 SYS_READ = 2;
w64 SYS_CFG_GET = 3;
w64 SYS_CFG_SET = 4;
w64 SYS_SLEEP = 5;
w64 SYS_DB_CREATE = 6;
w64 SYS_DB_INSERT = 7;
w64 SYS_DB_SELECT = 8;
w64 SYS_DB_DELETE = 9;
// ---- 文件系统 / 目录 / 元数据 ----
w64 SYS_OPEN = 12;
w64 SYS_CLOSE = 13;
w64 SYS_FREAD = 14;
w64 SYS_FWRITE = 15;
w64 SYS_LSEEK = 16;
w64 SYS_CREATE = 17;
w64 SYS_UNLINK = 18;
w64 SYS_READDIR = 19;
w64 SYS_FSTAT = 20;
w64 SYS_STAT = 21;
w64 SYS_STAT_TYPE = 22;
w64 SYS_TRUNCATE = 23;
w64 SYS_RENAME = 24;
// ---- 网络 ----
w64 SYS_SOCKET = 25;
w64 SYS_BIND = 26;
w64 SYS_LISTEN = 27;
w64 SYS_ACCEPT = 28;
w64 SYS_CONNECT = 29;
w64 SYS_SEND = 30;
w64 SYS_RECV = 31;
w64 SYS_SCLOSE = 32;
// ---- 进程 / 内存 ----
w64 SYS_SPAWN = 33;
w64 SYS_WAIT = 34;
w64 SYS_WAITPID = 35;
w64 SYS_KILL = 36;
w64 SYS_YIELD = 37;
w64 SYS_GETPID = 38;
// ---- IPC 消息队列（用户进程间 / 用户进程↔服务进程通信）----
w64 SYS_MQ_OPEN = 39;
w64 SYS_MQ_SEND = 40;
w64 SYS_MQ_RECV = 41;
w64 SYS_MQ_COUNT = 42;
// ---- 代理（正向 / 反向，网络管理器，wnet 控制接口）----
w64 SYS_PROXY_START = 43;
w64 SYS_PROXY_STOP = 44;
w64 SYS_PROXY_STAT = 45;
// ---- 信号（POSIX 子集：kill/signal/sigreturn）----
w64 SYS_SIGNAL = 46;
w64 SYS_SIGRETURN = 47;

w8 sys_path1[64];
w8 sys_path2[128];

w64 user_va_ok(w64 va) {
    if (va >= APP_BASE && va < APP_BASE + 0x200000) { return 1; }
    if (va >= APP_STACK && va < APP_STACK + 0x200000) { return 1; }
    return 0;
}

w8 user_buf_get(w64 va) {
    if (user_va_ok(va) == 0) { return 0; }
    return mem8(va);
}

void user_buf_set(w64 va, w8 v) {
    if (user_va_ok(va) == 0) { return; }
    mem8(va, v);
}

w64 user_str_len(w64 va, w64 max) {
    w64 n = 0;
    while (n < max) {
        if (user_va_ok(va + n) == 0) { return n; }
        if (mem8(va + n) == 0) { return n; }
        n = n + 1;
    }
    return n;
}

@interrupt void wos_sys_isr() {
    w64 nr = saved_reg(0);
    w64 a0 = saved_reg(1);
    w64 a1 = saved_reg(2);
    w64 a2 = saved_reg(3);
    w64 ret = 0;

    if (nr == SYS_EXIT) {
        mmu_restore();
        task_cr3[current_tid] = 0;
        task_state[current_tid] = TS_ZOMBIE;
        w64 next = sched_pick();
        if (next != NIL_TID) {
            context_to(next);
        }
    } else if (nr == SYS_PRINT) {
        // 限制单次打印长度，避免用户以超大长度占满 CPU 造成忙等 DoS。
        w64 pr_max = a1;
        if (pr_max > 65536) { pr_max = 65536; }
        w64 n = 0;
        while (n < pr_max) {
            w8 c = user_buf_get(a0 + n);
            if (c == 0) { break; }
            serial_putc(c);
            vga_putchar(c);
            n = n + 1;
        }
    } else if (nr == SYS_READ) {
        w64 i = 0;
        while (1) {
            w8 c = 0;
            w64 got = 0;
            if (kbd_head != kbd_tail) {
                c = kbd_dequeue();
                got = 1;
            } else if (serial_data_ready() != 0) {
                c = serial_getc();
                got = 1;
            }
            if (got != 0) {
                if (a1 == 0) { break; }
                user_buf_set(a0 + i, c);
                vga_putchar(c);
                if (c == 13 || c == 10) { break; }
                if (i >= a1 - 1) { break; }
                i = i + 1;
            }
            // 协作式等待：轮询键盘/串口时让出 CPU，避免忙等独占调度器。
            do_yield_check();
            cpu_pause();
        }
        ret = i;
    } else if (nr == SYS_CFG_SET) {
        cfg_user_str(a0, cfg_scratch_key, 64);
        cfg_user_str(a1, cfg_scratch_val, 128);
        ret = kcfg_set(cfg_scratch_key, cfg_scratch_val);
    } else if (nr == SYS_CFG_GET) {
        cfg_user_str(a0, cfg_scratch_key, 64);
        w64 cg_idx = kcfg_find(cfg_scratch_key);
        if (cg_idx == 0xFFFFFFFFFFFFFFFF) {
            ret = ERR_NOENT;
        } else {
            w64 cg_vl = e2_len(cfg_val_pool + cg_idx * 128);
            w64 cg_n = 0;
            while (cg_n < cg_vl && cg_n + 1 < a2) {
                user_buf_set(a1 + cg_n, cfg_val_pool[cg_idx * 128 + cg_n]);
                cg_n = cg_n + 1;
            }
            if (a2 > 0) { user_buf_set(a1 + cg_n, 0); }
            ret = cg_n;
        }
    } else if (nr == SYS_SLEEP) {
        timer_sleep_ms(a0);
    } else if (nr == SYS_DB_CREATE) {
        cfg_user_str(a0, cfg_scratch_key, 64);
        cfg_user_str(a1, cfg_scratch_val, 128);
        ret = db_create(cfg_scratch_key, cfg_scratch_val);
    } else if (nr == SYS_DB_INSERT) {
        cfg_user_str(a0, cfg_scratch_key, 64);
        cfg_user_str(a1, cfg_scratch_val, 128);
        ret = db_insert(cfg_scratch_key, cfg_scratch_val);
    } else if (nr == SYS_DB_SELECT) {
        cfg_user_str(a0, cfg_scratch_key, 64);
        w64 n = db_select(cfg_scratch_key);
        w64 i = 0;
        while (i < n && i + 1 < a2) {
            user_buf_set(a1 + i, db_scratch_out[i]);
            i = i + 1;
        }
        if (a2 > 0) { user_buf_set(a1 + i, 0); }
        ret = i;
    } else if (nr == SYS_DB_DELETE) {
        cfg_user_str(a0, cfg_scratch_key, 64);
        ret = db_delete(cfg_scratch_key);
    } else if (nr == SYS_OPEN) {
        cfg_user_str(a0, sys_path1, 64);
        ret = vfs_open(sys_path1, a1);
    } else if (nr == SYS_CLOSE) {
        if (a0 >= MAX_FD) { ret = ERR_INVAL; } else { ret = vfs_close(a0); }
    } else if (nr == SYS_FREAD) {
        if (a0 >= MAX_FD) {
            ret = ERR_INVAL;
        } else {
            w64 fr_cnt = a2;
            if (fr_cnt > 4096) { fr_cnt = 4096; }
            w64 fr_rd = vfs_read(a0, 0, fr_cnt);
            w64 fr_i = 0;
            while (fr_i < fr_rd) {
                user_buf_set(a1 + fr_i, cb_data[fr_i]);
                fr_i = fr_i + 1;
            }
            ret = fr_rd;
        }
    } else if (nr == SYS_FWRITE) {
        if (a0 >= MAX_FD) {
            ret = ERR_INVAL;
        } else {
            w64 fw_cnt = a2;
            if (fw_cnt > 4096) { fw_cnt = 4096; }
            w64 fw_i = 0;
            while (fw_i < fw_cnt) {
                cb_data[fw_i] = user_buf_get(a1 + fw_i);
                fw_i = fw_i + 1;
            }
            ret = vfs_write(a0, 0, fw_cnt);
        }
    } else if (nr == SYS_LSEEK) {
        if (a0 >= MAX_FD) { ret = ERR_INVAL; } else { ret = vfs_lseek(a0, a1, a2); }
    } else if (nr == SYS_CREATE) {
        cfg_user_str(a0, sys_path1, 64);
        ret = vfs_create(sys_path1, a1);
    } else if (nr == SYS_UNLINK) {
        cfg_user_str(a0, sys_path1, 64);
        ret = vfs_unlink(sys_path1);
    } else if (nr == SYS_READDIR) {
        if (a0 >= MAX_FD) {
            ret = 0;
        } else {
            w64 rd_ino = vfs_readdir(a0, a1, sys_path1, 64);
            if (rd_ino == 0) {
                ret = 0;
            } else {
                w64 rd_i = 0;
                while (sys_path1[rd_i] != 0 && rd_i < 63) {
                    user_buf_set(a2 + rd_i, sys_path1[rd_i]);
                    rd_i = rd_i + 1;
                }
                user_buf_set(a2 + rd_i, 0);
                ret = rd_ino;
            }
        }
    } else if (nr == SYS_FSTAT) {
        if (a0 >= MAX_FD) { ret = ERR_INVAL; } else {
            vfs_fstat(a0);
            ret = vfs_stat_size;
        }
    } else if (nr == SYS_STAT) {
        cfg_user_str(a0, sys_path1, 64);
        vfs_stat(sys_path1);
        ret = vfs_stat_size;
    } else if (nr == SYS_STAT_TYPE) {
        ret = vfs_stat_type;
    } else if (nr == SYS_TRUNCATE) {
        if (a0 >= MAX_FD) { ret = ERR_INVAL; } else { ret = vfs_truncate(a0, a1); }
    } else if (nr == SYS_RENAME) {
        cfg_user_str(a0, sys_path1, 64);
        cfg_user_str(a1, sys_path2, 128);
        ret = vfs_rename(sys_path1, sys_path2);
    } else if (nr == SYS_SOCKET) {
        ret = socket(a0, a1);
    } else if (nr == SYS_BIND) {
        if (a0 >= MAX_SOCK) { ret = ERR_INVAL; } else { ret = sock_bind(a0, a1); }
    } else if (nr == SYS_LISTEN) {
        if (a0 >= MAX_SOCK) { ret = ERR_INVAL; } else { ret = tcp_listen(a0, a1); }
    } else if (nr == SYS_ACCEPT) {
        if (a0 >= MAX_SOCK) { ret = ERR_INVAL; } else { ret = tcp_accept(a0); }
    } else if (nr == SYS_CONNECT) {
        if (a0 >= MAX_SOCK) {
            ret = ERR_INVAL;
        } else if (sk_proto[a0] == IP_PROTO_UDP) {
            sk_rport[a0] = a2;
            sk_raddr[a0] = a1;
            ret = 0;
        } else {
            ret = tcp_connect(a0, a1, a2);
        }
    } else if (nr == SYS_SEND) {
        if (a0 >= MAX_SOCK) {
            ret = ERR_INVAL;
        } else {
            w64 sd_cnt = a2;
            if (sd_cnt > 1024) { sd_cnt = 1024; }
            w64 sd_i = 0;
            while (sd_i < sd_cnt) {
                cb_data[sd_i] = user_buf_get(a1 + sd_i);
                sd_i = sd_i + 1;
            }
            if (sk_proto[a0] == IP_PROTO_UDP) {
                ret = udp_sendto(a0, sk_raddr[a0], sk_rport[a0], &cb_data[0], sd_cnt);
            } else {
                ret = tcp_send(a0, &cb_data[0], sd_cnt);
            }
        }
    } else if (nr == SYS_RECV) {
        if (a0 >= MAX_SOCK) {
            ret = ERR_INVAL;
        } else {
            w64 rc_mx = a2;
            if (rc_mx > 2048) { rc_mx = 2048; }
            w64 rc_n = 0;
            if (sk_proto[a0] == IP_PROTO_UDP) {
                rc_n = sock_getlen(a0);
                if (rc_n > rc_mx) { rc_n = rc_mx; }
                w64 ru_i = 0;
                while (ru_i < rc_n) {
                    cb_data[ru_i] = sock_getc(a0, ru_i);
                    ru_i = ru_i + 1;
                }
                sock_setlen(a0, 0);
            } else {
                rc_n = tcp_recv(a0, &cb_data[0], rc_mx);
            }
            w64 rc_i = 0;
            while (rc_i < rc_n) {
                user_buf_set(a1 + rc_i, cb_data[rc_i]);
                rc_i = rc_i + 1;
            }
            ret = rc_n;
        }
    } else if (nr == SYS_SCLOSE) {
        if (a0 >= MAX_SOCK) { ret = ERR_INVAL; } else { ret = tcp_close(a0); }
    } else if (nr == SYS_SPAWN) {
        cfg_user_str(a0, sys_path1, 64);
        // a1 = 进程分类（0=前端无 GUI，2=服务进程），非法值回落为前端。
        w64 sp_type = PROC_FRONT_TUI;
        if (a1 == PROC_SERVICE) { sp_type = PROC_SERVICE; }
        ret = app_launch(sys_path1, sp_type);
    } else if (nr == SYS_WAIT) {
        ret = task_wait();
    } else if (nr == SYS_WAITPID) {
        ret = task_waitpid(a0);
    } else if (nr == SYS_KILL) {
        // kill(tid, sig)：向目标发送信号（SIGKILL=9 强杀）。
        ret = task_signal(a0, a1);
    } else if (nr == SYS_SIGNAL) {
        // signal(sig, handler)：为当前任务注册信号处理函数。
        // handler 只能是 SIG_DFL(0)/SIG_IGN(1)，或落在用户代码/栈区间内的地址。
        if (a1 != 0 && a1 != 1 && user_va_ok(a1) == 0) {
            ret = ERR_INVAL;
        } else {
            ret = task_signal_register(a0, a1);
        }
    } else if (nr == SYS_SIGRETURN) {
        // sigreturn()：信号处理函数返回，恢复被中断的用户态上下文。
        // 注意：sig_do_return 直接 iretq_from 恢复现场，不会回到此处。
        sig_do_return();
        ret = 0;
    } else if (nr == SYS_YIELD) {
        sched_yield();
        ret = 0;
    } else if (nr == SYS_GETPID) {
        ret = current_tid;
    } else if (nr == SYS_MQ_OPEN) {
        ret = mq_open();
    } else if (nr == SYS_MQ_SEND) {
        cfg_user_str(a1, cfg_scratch_val, 128);
        ret = mq_send(a0, cfg_scratch_val);
    } else if (nr == SYS_MQ_RECV) {
        if (mq_recv(a0, cfg_scratch_val) == 0) {
            ret = 0;
        } else {
            w64 mq_i = 0;
            while (cfg_scratch_val[mq_i] != 0 && mq_i + 1 < a2) {
                user_buf_set(a1 + mq_i, cfg_scratch_val[mq_i]);
                mq_i = mq_i + 1;
            }
            if (a2 > 0) { user_buf_set(a1 + mq_i, 0); }
            ret = mq_i;
        }
    } else if (nr == SYS_MQ_COUNT) {
        ret = mq_count_of(a0);
    } else if (nr == SYS_PROXY_START) {
        // a0=type a1=listen_port a2=((target_ip<<16)|target_port)
        w64 px_tp = a2 & 0xFFFF;
        w64 px_tip = (a2 >> 16) & 0xFFFFFFFF;
        ret = proxy_start(a0, a1, px_tip, px_tp);
    } else if (nr == SYS_PROXY_STOP) {
        ret = proxy_stop(a0);
    } else if (nr == SYS_PROXY_STAT) {
        ret = proxy_stat(a0);
    } else if (nr >= SYS_GUI_INFO && nr <= SYS_GUI_EVPOP) {
        ret = gui_dispatch(nr, a0, a1, a2);
    } else {
        ret = ERR_INVAL;
    }

    // 先把返回值写回中断帧的 rax 槽，使信号处理函数返回（sigreturn）
    // 后能恢复出正确的系统调用返回值；随后采集当前上下文并投递待处理信号。
    iretq_ret(ret);
    sig_deliv_regs[0] = saved_reg(0);   // rax（已为返回值）
    sig_deliv_regs[1] = saved_reg(1);   // rcx
    sig_deliv_regs[2] = saved_reg(2);   // rdx
    sig_deliv_regs[3] = saved_reg(3);   // rsi
    sig_deliv_regs[4] = saved_reg(4);   // rdi
    sig_deliv_regs[5] = saved_reg(5);   // r8
    sig_deliv_regs[6] = saved_reg(6);   // r9
    sig_deliv_regs[7] = saved_reg(7);   // r10
    sig_deliv_regs[8] = saved_reg(8);   // r11
    sig_deliv_regs[9] = saved_reg(9);   // rip
    sig_deliv_regs[10] = saved_reg(10); // cs
    sig_deliv_regs[11] = saved_reg(11); // rflags
    sig_deliv_regs[12] = saved_reg(12); // rsp
    sig_deliv_regs[13] = saved_reg(13); // ss
    sig_try_deliver();
}

void syscall_init() {
    isr3(wos_sys_isr, 0x80);
    load_gdt();
    load_tss();
    init_idt();
}

// ============================================================
// [KERNEL] Clock + Main Entry 时钟与主入口（串联三层）
// 13. 时钟与主入口
// ============================================================
@interrupt void timer_irq() {
    tick_count = tick_count + 1;
    timer_tick();
    sched_tick();
    tcp_retx_timer();
    // 中断上下文统一回收：如果有任务在 #PF 里被标记为 zombie（resched_pending=1），
    // 此时安全地做 context switch，切换到下一个就绪任务。
    if (resched_pending != 0) {
        resched_pending = 0;
        sched_schedule();
    }
    pic_eoi();
}

void setup_clock() {
    isr(timer_irq, 0x20);
    init_idt();
    pic_init();
    pit_init(100);
}

@noReturn @export void kmain() {
    serial_init();
    mmu_setup();
    vga_init();
    kputs("\n== WOS boot ==\n");
    pmm_init();
    kmem_init();
    timer_init();
    mq_init();
    ide_init();
    ahci_init();
    kbd_init();
    mouse_init();
    fb_init();
    gui_init();
    load_gdt();
    setup_clock();
    exc_init();
    irq_init();
    acpi_init();
    lapic_init();
    ioapic_init();
    tcp_init();
    cow_init();
    syscall_init();
    sched_init();
    appexec_init();
    e1000_init();
    enable_irq();
    smp_start_aps();

    kputs("[km] all subsystems online\n");

    // 开机初始化文件系统（用户态 shell 需从 /shell.wosa 加载）。
    boot_fs_init();

    // ---- 系统根进程（PID 1，PROC_SERVICE） ----
    // init：系统启动的第一个用户态进程，负责拉起其他进程（wnet 网络服务、
    // shell 前端等），并回收退出的子进程僵尸，保持系统常驻。
    // 内核只启动 init，其余前台/服务进程统一由 init 经 SYS_SPAWN 拉起。
    // 构建时需将 init.w 以 -app 编译为 init.wosa 部署进根目录。
    // 系统根进程（PID 1）：init 负责拉起 wnet/wcfg/wlog/shell 等进程并回收僵尸。
    app_launch("init", PROC_SERVICE);

    w64 loop = 0;
    while (1) {
        loop = loop + 1;
        cpu_pause();
        if (sched_idle_has_work() == 1) {
            sched_schedule();
        }
        if (net_want_send() == 1) {
            e1000_send_pkt(&net_txbuf, net_txlen);
            net_txlen = 0;
        }
        e1000_net_poll();
        proxy_poll();
        gui_pump();
    }
}