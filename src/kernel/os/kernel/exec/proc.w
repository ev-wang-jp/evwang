// ============================================================
// [EXECUTIVE] Process Manager 进程/线程管理
//     执行体进程/线程管理模块：由执行体规定进程/线程如何实现 ——
//       1) 任务生命周期与命令分派（task_create / task_entry_launch / CMD_*）
//       2) WOSA 自包含应用加载（appexec_init / app_run / app_launch）
//       3) 任务函数（demo / fs 自检 / net 自检）
//     进程分类（task_create 的 ptype 参数规定）：
//       前端进程 = GUI（PROC_FRONT_GUI，预留）/ 无 GUI（PROC_FRONT_TUI）
//       服务进程 = PROC_SERVICE；shell 属于无 GUI 前端进程，
//       已下沉到用户态 src/kernel/os/user/shell.w，不再作为内核任务。
//     调度机制（时间片/就绪队列/上下文切换）在内核原语 kernel/sched.w；
//     本模块只调用 sched 原语 API，不实现调度。
// ============================================================

// ---- 任务入口命令号：task_create 用 cmd 参数填 task_entry[tid]。 ----
w64 CMD_APP = 4;

w64 task_entry[64];

// ---- 进程分类（执行体规定进程/线程如何实现） ----
// 进程分为「前端进程」与「服务进程」；前端再分为 GUI / 无 GUI。
// 当前先实现无 GUI 前端（shell 即此类）；GUI 前端预留，后续补齐。
w64 PROC_FRONT_TUI = 0;   // 前端 · 无 GUI（终端界面）
w64 PROC_FRONT_GUI = 1;   // 前端 · GUI（预留，暂不实现）
w64 PROC_SERVICE = 2;     // 服务进程（后台常驻服务）

w64 task_proc_type[64];

// 统一任务入口：所有新任务首帧 rip 都指到这里；按命令号分派到真正的任务函数。
void task_entry_launch() {
    w64 cmd = task_entry[current_tid];
    if (cmd == CMD_APP) {
        task_run_app();
    }
    task_exit(0);
}

// 退出桩地址（编译器内联 &task_exit_stub，交 mem64 用，非用户函数实参）。
w64 exit_stub_addr() {
    return &task_exit_stub;
}

// 统一入口地址（编译器内联 &task_entry_launch，交 mem64 用，非用户函数实参）。
w64 entry_launch_addr() {
    return &task_entry_launch;
}

// 任务退出桩：永不返回，直接切走。
void task_exit_stub() {
    task_exit(0);
}

// ==== 任务首帧 / 栈装配（全部用 mem64/mem32 内建写固定布局） ====
void task_setup_frame(w64 tid, w64 stack, w64 size) {
    w64 c = ctx_pool_of(tid);
    mem64(stack + size - 8, exit_stub_addr());
    w64 i = 0;
    while (i < 80) {
        mem64(c + i, 0);
        i = i + 8;
    }
    mem64(c + 8 * 8, entry_launch_addr());
    mem64(c + 9 * 8, stack + size - 8);
}

// 创建任务：cmd=命令号(CMD_*)，ptype=进程分类(PROC_FRONT_TUI/PROC_FRONT_GUI/PROC_SERVICE)。
// 返回 tid；失败返回 NIL_TID。
w64 task_create(w64 stack, w64 size, w64 cmd, w64 ptype) {
    w64 tid = wp_alloc();
    while (tid == IDLE_TID) {
        tid = wp_alloc();
    }
    if (tid == NIL_TID || tid >= MAX_TASKS) {
        return NIL_TID;
    }
    task_state[tid] = TS_READY;
    task_prio[tid] = 8;
    task_timeslice[tid] = SCH_DEF_TIMESLICE;
    task_parent[tid] = current_tid;
    task_entry[tid] = cmd;
    task_proc_type[tid] = ptype;
    task_kstack[tid] = stack;
    task_kstack_sz[tid] = size;
    task_cr3[tid] = 0;

    task_setup_frame(tid, stack, size);

    wl_head(tid);
    wl_add_tail(rq_ready, tid);
    return tid;
}

// ============================================================
// [EXECUTIVE] 进程生命周期补全：wait / waitpid / kill / 僵尸回收
//     协作式调度下父进程通过等待子进程退出码回收僵尸任务槽。
//     task_waitpid 等待指定子进程；task_wait 等待任意子进程。
//     task_kill 终止目标（运行中目标通过 task_exit 自杀）。
// ============================================================
w64 task_last_exited_tid = NIL_TID;

w64 task_waitpid(w64 tid) {
    while (1) {
        if (tid >= MAX_TASKS || tid == IDLE_TID) {
            return ERR_INVAL;
        }
        if (task_state[tid] == TS_DEAD) {
            return ERR_NOENT;
        }
        if (task_state[tid] == TS_ZOMBIE) {
            task_state[tid] = TS_DEAD;
            task_last_exited_tid = tid;
            w64 code = task_exit_code[tid];
            task_exit_code[tid] = 0;
            wp_free(tid);
            return code;
        }
        sched_yield();
    }
}

w64 task_wait() {
    while (1) {
        w64 i = 0;
        while (i < MAX_TASKS) {
            if (task_state[i] == TS_ZOMBIE && task_parent[i] == current_tid) {
                task_state[i] = TS_DEAD;
                task_last_exited_tid = i;
                w64 code = task_exit_code[i];
                task_exit_code[i] = 0;
                wp_free(i);
                return code;
            }
            i = i + 1;
        }
        sched_yield();
    }
}

// 发送信号：把 sig 置入目标任务的待投递位图（sig_pending），
// 目标在下次返回用户态前由内核投递（见 sched.w sig_try_deliver）。
// SIGKILL(9) 语义与 POSIX 一致：不可捕获/忽略，直接强杀。
w64 task_signal(w64 tid, w64 sig) {
    if (tid >= MAX_TASKS || tid == IDLE_TID) {
        return ERR_INVAL;
    }
    if (sig >= SIG_MAX) {
        return ERR_INVAL;
    }
    if (task_state[tid] == TS_DEAD) {
        return ERR_NOENT;
    }
    if (sig == 9) {
        // SIGKILL：强杀（运行中目标下一轮自杀，见 task_exit）。
        if (tid == current_tid) {
            task_exit(9);
            return ERR_NONE;
        }
        if (task_state[tid] == TS_READY) {
            wl_del(tid);
        }
        task_state[tid] = TS_ZOMBIE;
        task_exit_code[tid] = 9;
        timer_active[tid] = 0;
        return ERR_NONE;
    }
    sig_pending[tid] = sig_pending[tid] | (1 << sig);
    if (task_state[tid] == TS_SLEEP) {
        sched_wakeup(tid);
    }
    return ERR_NONE;
}

// 注册当前任务的信号处理函数：0=SIG_DFL（默认）1=SIG_IGN（忽略）
// 其他值=用户态处理函数地址（handler(sig)，返回前须调用 w_sigreturn）。
w64 task_signal_register(w64 sig, w64 handler) {
    if (sig >= SIG_MAX) {
        return ERR_INVAL;
    }
    sig_handler[current_tid] = handler;
    return ERR_NONE;
}

// ============================================================
// [EXECUTIVE] WOSA 自包含应用加载（进程/线程管理的一部分）
//     格式: ['W','O','S','A', version, entry_off, size, base_va] + flat code。
//     用户地址空间: APP_BASE=0x40000000 (代码), APP_STACK=0x40200000 (栈)。
// ============================================================
w64 WOSA_MAGIC0 = 87;
w64 WOSA_MAGIC1 = 79;
w64 WOSA_MAGIC2 = 83;
w64 WOSA_MAGIC3 = 65;

w64 APP_BASE = 0x40000000;
w64 APP_STACK = 0x40200000;

// 用户应用物理内存池基址（紧跟 COW 池之后，位于 96MB 处）。
// 每个应用槽位 4MB（2MB 代码 + 2MB 栈），8 个槽位覆盖 96MB-128MB。
w64 APP_MEM_POOL_BASE = 0x6000000;
w64 app_base_phys = 0;

w64 cur_app_base = 0;
w64 cur_app_pml4 = 0;
w64 app_pml4 = 0;

w8 hello_wosa[256];
w64 hello_len = 0;

void app_st32(w64 off, w64 v) {
    hello_wosa[off + 0] = v % 256;
    hello_wosa[off + 1] = (v >> 8) % 256;
    hello_wosa[off + 2] = (v >> 16) % 256;
    hello_wosa[off + 3] = (v >> 24) % 256;
}

void appexec_init() {
    w64 i = 0;
    while (i < 256) { hello_wosa[i] = 0; i = i + 1; }
    hello_wosa[0] = 87; hello_wosa[1] = 79; hello_wosa[2] = 83; hello_wosa[3] = 65;
    app_st32(4, 1);
    app_st32(8, 0x80);
    app_st32(0x18, 0x40000000);
    hello_wosa[0x80] = 0x48; hello_wosa[0x81] = 0xC7; hello_wosa[0x82] = 0xC0;
    hello_wosa[0x83] = 1;
    hello_wosa[0x87] = 0x48; hello_wosa[0x88] = 0x8D; hello_wosa[0x89] = 0x0D;
    hello_wosa[0x8A] = 14;
    hello_wosa[0x8E] = 0x48; hello_wosa[0x8F] = 0xC7; hello_wosa[0x90] = 0xC2;
    hello_wosa[0x91] = 17;
    hello_wosa[0x95] = 0xCD; hello_wosa[0x96] = 0x80;
    hello_wosa[0x97] = 0x48; hello_wosa[0x98] = 0x31; hello_wosa[0x99] = 0xC0;
    hello_wosa[0x9A] = 0xCD; hello_wosa[0x9B] = 0x80;
    wstring MSG = "Hello from WOS!\r\n";
    i = 0;
    while (MSG[i] != 0) {
        hello_wosa[0x9C + i] = MSG[i];
        i = i + 1;
    }
    hello_wosa[0x9C + i] = 0;
    hello_len = 0x9C + i + 1;
    app_st32(0x10, hello_len);
}

void app_run(wstring name, w64 slot) {
    w64 n = app_load_file_from_fs(name);
    if (n < 24) {
        kputs("[app] load fail\n");
        return;
    }
    if (cb_data[0] != 87 || cb_data[1] != 79 || cb_data[2] != 83 || cb_data[3] != 65) {
        kputs("[app] bad magic\n");
        return;
    }
    w64 entry_off = 0;
    entry_off = cb_data[8];
    entry_off = entry_off | (cb_data[9] << 8);
    entry_off = entry_off | (cb_data[10] << 16);
    entry_off = entry_off | (cb_data[11] << 24);
    w64 img_size = 0;
    img_size = cb_data[16];
    img_size = img_size | (cb_data[17] << 8);
    img_size = img_size | (cb_data[18] << 16);
    img_size = img_size | (cb_data[19] << 24);
    if (img_size > n) { img_size = n; }
    if (entry_off == 0 || entry_off >= img_size) {
        kputs("[app] bad entry\n");
        return;
    }

    app_pml4 = mmu_new_pt();
    if (app_pml4 == 0) {
        kputs("[app] no page-table slot\n");
        return;
    }

    // 每个应用使用独立物理内存槽位，避免多个用户进程共享同一 4MB 物理页
    // 导致后加载的应用覆盖先前应用的内存映像。
    app_base_phys = APP_MEM_POOL_BASE + slot * 0x400000;
    w64 i = 0;
    while (i < img_size) {
        mem8(app_base_phys + i, cb_data[i]);
        i = i + 1;
    }

    mmu_map_user(app_pml4, APP_BASE, app_base_phys);
    mmu_map_user(app_pml4, APP_STACK, app_base_phys + 0x200000);

    cur_app_base = APP_BASE;
    cur_app_pml4 = app_pml4;

    // 记录本任务的地址空间，供后续上下文切换恢复 CR3。
    task_cr3[current_tid] = app_pml4;
    mmu_switch(app_pml4);
    enter_user(APP_BASE + entry_off, APP_STACK + 0x200000);
}

w64 app_load_file_from_fs(wstring name) {
    if (vfs_root_sb == 0xFFFFFFFFFFFFFFFF) {
        w64 i = 0;
        while (i < hello_len) {
            cb_data[i] = hello_wosa[i];
            i = i + 1;
        }
        return hello_len;
    }
    w8 path[32];
    w64 p = 0;
    while (p < 32) { path[p] = 0; p = p + 1; }
    if (name[0] == '/') {
        p = 0;
        while (name[p] != 0 && p < 31) { path[p] = name[p]; p = p + 1; }
    } else {
        path[0] = '/';
        w64 s = 0;
        while (name[s] != 0 && s < 24) {
            path[1 + s] = name[s];
            s = s + 1;
        }
        path[1 + s] = '.'; path[2 + s] = 'w'; path[3 + s] = 'o';
        path[4 + s] = 's'; path[5 + s] = 'a'; path[6 + s] = 0;
    }
    w64 f = vfs_open(path, WF_RDONLY);
    if (f >= 0xFFFFFFFFFFFFFF00) {
        w64 i = 0;
        while (i < hello_len) {
            cb_data[i] = hello_wosa[i];
            i = i + 1;
        }
        return hello_len;
    }
    w64 size = in_size[f_inode[f]];
    if (size > 64000) { size = 64000; }
    w64 n = vfs_read(f, 0, size);
    vfs_close(f);
    return n;
}

// 每个用户态应用任务独立的应用名缓冲与内核栈：
// 避免多个用户进程共享同一内核栈导致系统调用栈帧互相覆盖（Triple Fault）。
w8 app_to_run[8][32];
w8 app_to_run_stack[8][8192];
w64 app_slot_used[8];
w64 task_app_slot[64];

w64 app_alloc_slot() {
    w64 i = 0;
    while (i < 8) {
        if (app_slot_used[i] == 0) {
            app_slot_used[i] = 1;
            return i;
        }
        i = i + 1;
    }
    return 8;
}

void task_run_app() {
    w64 slot = task_app_slot[current_tid];
    app_run(&app_to_run[slot][0], slot);
    app_slot_used[slot] = 0;
    task_exit(0);
}

// 启动一个用户态 WOSA 应用：ptype 指定进程分类
//   （PROC_FRONT_TUI 前端 / PROC_SERVICE 服务进程）。
w64 app_launch(wstring name, w64 ptype) {
    w64 slot = app_alloc_slot();
    if (slot >= 8) { return NIL_TID; }
    w64 i = 0;
    while (1) {
        app_to_run[slot][i] = name[i];
        if (name[i] == 0) { break; }
        i = i + 1;
        if (i >= 31) { app_to_run[slot][31] = 0; break; }
    }
    w64 tid = task_create(&app_to_run_stack[slot][0], 8192, CMD_APP, ptype);
    if (tid == NIL_TID) { app_slot_used[slot] = 0; return NIL_TID; }
    task_app_slot[tid] = slot;
    return tid;
}

// ============================================================
// [EXECUTIVE] 任务函数（自检 / demo / 服务）
//     shell 已下沉到用户态（src/kernel/os/user/shell.w），不再作为内核任务。
// ============================================================
// 开机初始化文件系统：mkfs + mount RAM 盘 + 种子写入 WOSA。
// 挂载后把 wosar 内嵌的 hex 解码写入磁盘，之后所有应用加载纯走文件系统。
void seed_one_app(wstring name) {
    w64 n = wosar_find(name, cb_data, 64000);
    if (n < 24) {
        return;
    }
    w8 path[32];
    w64 p = 0;
    while (p < 32) { path[p] = 0; p = p + 1; }
    path[0] = '/';
    w64 s = 0;
    while (name[s] != 0 && s < 24) {
        path[1 + s] = name[s];
        s = s + 1;
    }
    path[1 + s] = '.'; path[2 + s] = 'w'; path[3 + s] = 'o';
    path[4 + s] = 's'; path[5 + s] = 'a'; path[6 + s] = 0;
    vfs_create(path, IFT_REG);
    w64 f = vfs_open(path, WF_WRONLY);
    if (f >= 0xFFFFFFFFFFFFFF00) {
        return;
    }
    vfs_write(f, 0, n);
    vfs_close(f);
    kputs("[fs] seeded ");
    kputs(path);
    kputs("\n");
}

void seed_apps_to_disk() {
    seed_one_app("init");
    seed_one_app("wnet");
    seed_one_app("shell");
    seed_one_app("wcfg");
    seed_one_app("wlog");
}

void boot_fs_init() {
    if (vfs_root_sb != 0xFFFFFFFFFFFFFFFF) {
        return;  // 已挂载，幂等跳过
    }
    kputs("[fs] mkfs on RAM disk...\n");
    cc_init();
    cb_zero_all();
    w64 err = e2_mkfs(RD_DEV);
    if (err != ERR_NONE) {
        kputs("[fs] mkfs fail\n");
        return;
    }
    vfs_init();
    err = vfs_mount_root(RD_DEV);
    if (err != ERR_NONE) {
        kputs("[fs] mount fail\n");
        return;
    }
    kputs("[fs] RAM disk mounted\n");
    seed_apps_to_disk();
    // 探测真实块设备（IDE dev1 / AHCI dev2+）：存在则 mkfs + vfs_mount 登记到 mtab。
    // 真实磁盘与 RAM disk 是独立 sb，路径前缀 /dev/hdN 后续由 vfs resolve 切换。
    w64 d = 1;
    while (d < 8) {
        w64 cap = blk_capacity(d);
        if (cap > E2_DATA_START + E2_ITABLE_BLOCKS) {
            kputs("[fs] found disk dev=");
            kput_dec(d);
            kputs(" cap=");
            kput_dec(cap);
            kputs("\n");
            w64 merr = e2_mkfs(d);
            if (merr == ERR_NONE) {
                w64 r = vfs_mount(d);
                if (r == ERR_NONE) {
                    kputs("[fs] disk dev=");
                    kput_dec(d);
                    kputs(" mounted\n");
                } else {
                    kputs("[fs] disk mount fail r=");
                    kput_dec(r);
                    kputs("\n");
                }
            } else {
                kputs("[fs] disk mkfs fail r=");
                kput_dec(merr);
                kputs("\n");
            }
        }
        d = d + 1;
    }
}

// ============================================================
// [EXECUTIVE] 网络服务说明
//     wnet 网络服务进程（HTTP 静态服务等）已下沉到用户态
//     src/kernel/os/user/wnet.w，作为 PROC_SERVICE 服务进程由 app_launch 启动。
//     用户进程通过 IPC 消息队列（SYS_MQ_*）与 wnet 通信，
//     注册路由 / 查询状态，实现原 nginx 的全部功能。
//     HTTP 服务本身由 wnet 用户态进程调用 socket 系统调用完成，
//     内核网络模块（exec/net.w）只提供完整 socket 原语，不再承载 HTTP 应用逻辑。
// ============================================================