// ============================================================
// [KERNEL] Scheduler 调度器原语（协作式抢占）
//     调度机制属于内核原语层：只负责时间片、就绪队列、上下文切换。
//     进程/任务生命周期（task_create / 命令分派）在执行体 proc/sched 层。
//     Context 固定 ABI：r15 r14 r13 r12 rbx rbp rsi rdi rip rsp（10 项 uw64）。
//     协作式抢占：中断侧只减时间片；切换在任务上下文(sched_yield/idle)执行。
// ============================================================
w64 TS_READY = 0;
w64 TS_RUNNING = 1;
w64 TS_SLEEP = 2;
w64 TS_ZOMBIE = 3;
w64 TS_DEAD = 4;

w64 SCH_DEF_TIMESLICE = 3;
w64 MAX_TASKS = 64;
w64 NIL_TID = 0xFFFFFFFFFFFFFFFF;
w64 IDLE_TID = 63;

w64 ctx_r15[64];
w64 ctx_r14[64];
w64 ctx_r13[64];
w64 ctx_r12[64];
w64 ctx_rbx[64];
w64 ctx_rbp[64];
w64 ctx_rsi[64];
w64 ctx_rdi[64];
w64 ctx_rip[64];
w64 ctx_rsp[64];

w64 task_state[64];
w64 task_prio[64];
w64 task_timeslice[64];
w64 task_parent[64];
w64 task_kstack[64];
w64 task_kstack_sz[64];
w64 task_exit_code[64];
w64 task_cr3[64];

w64 rq_ready = 0;
w64 current_tid = IDLE_TID;
w64 resched_pending = 0;

w8 ctx_pool[5120];

w64 ctx_pool_of(w64 tid) {
    return ctx_pool + tid * 80;
}

void sched_init() {
    w64 i = 0;
    while (i < MAX_TASKS) {
        task_state[i] = TS_DEAD;
        i = i + 1;
    }
    rq_ready = MAX_TASKS;
    wl_head(rq_ready);
    task_state[IDLE_TID] = TS_RUNNING;
    task_prio[IDLE_TID] = 0;
    task_timeslice[IDLE_TID] = SCH_DEF_TIMESLICE;
    task_parent[IDLE_TID] = IDLE_TID;
    task_kstack[IDLE_TID] = 0;
    task_kstack_sz[IDLE_TID] = 0;
    wl_head(IDLE_TID);
    current_tid = IDLE_TID;
}

w64 sched_idle_has_work() {
    if (wl_empty(rq_ready)) {
        return 0;
    }
    return 1;
}

void ctx_switch(w64 old_ctx, w64 new_ctx) {
    swap_ctx(old_ctx, new_ctx);
}

w64 sched_pick() {
    // 公平轮转：从就绪队列取队首（FIFO），同优先级任务轮流获得 CPU。
    // 旧实现按较小 tid 优先，导致小 tid（init/wnet）饿死大 tid（wcfg/wlog/shell），
    // shell 永远得不到调度，交互提示符无法显示。
    if (wl_empty(rq_ready)) {
        return NIL_TID;
    }
    w64 best = wl_first(rq_ready);
    wl_del(best);
    return best;
}

void context_to(w64 next) {
    w64 prev = current_tid;
    current_tid = next;
    task_state[next] = TS_RUNNING;
    if (prev != NIL_TID && prev != IDLE_TID && task_state[prev] == TS_RUNNING) {
        task_state[prev] = TS_READY;
        wl_add_tail(rq_ready, prev);
    }
    // 切换到目标任务时同步 TSS.RSP0 到其独立内核栈顶：
    // 保证该任务下次从 ring3 进入 ring0 时不再复用共享内核栈。
    if (next != IDLE_TID && task_kstack[next] != 0) {
        tss_set_rsp0(task_kstack[next] + task_kstack_sz[next]);
    }
    // 恢复目标任务的地址空间：用户任务用其独立页表，内核/空闲任务用内核页表。
    w64 tcr3 = task_cr3[next];
    if (tcr3 == 0) { tcr3 = kernel_pml4; }
    load_cr3(tcr3);
    ctx_switch(ctx_pool_of(prev), ctx_pool_of(next));
}

void sched_schedule() {
    w64 next = sched_pick();
    if (next == NIL_TID) {
        if (current_tid != IDLE_TID) {
            context_to(IDLE_TID);
        }
        return;
    }
    context_to(next);
}

void sched_tick() {
    if (current_tid == NIL_TID || current_tid == IDLE_TID) {
        return;
    }
    if (task_timeslice[current_tid] > 0) {
        task_timeslice[current_tid] = task_timeslice[current_tid] - 1;
    }
}

w64 sched_timeslice_expired() {
    if (current_tid == NIL_TID || current_tid == IDLE_TID) {
        return 0;
    }
    if (task_timeslice[current_tid] == 0) {
        task_timeslice[current_tid] = SCH_DEF_TIMESLICE;
        return 1;
    }
    return 0;
}

void sched_yield() {
    sched_schedule();
}

void do_yield_check() {
    if (sched_timeslice_expired() == 1) {
        sched_yield();
    }
}

void task_exit(w64 code) {
    task_exit_code[current_tid] = code;
    task_state[current_tid] = TS_ZOMBIE;
    sched_schedule();
    asm("cli");
    asm("hlt");
}

void task_exit_zombie(w64 code) {
    task_exit_code[current_tid] = code;
    task_state[current_tid] = TS_ZOMBIE;
    resched_pending = 1;
}

void sched_sleep(w64 who) {
    task_state[who] = TS_SLEEP;
    if (who == current_tid) {
        sched_schedule();
    }
}

void sched_wakeup(w64 who) {
    if (task_state[who] == TS_SLEEP) {
        task_state[who] = TS_READY;
        wl_add_tail(rq_ready, who);
    }
}

// ============================================================
// [KERNEL] Signal 信号原语（POSIX 语义子集）
//     信号在任务返回用户态前投递（系统调用返回 / 中断返回前）。
//     每个任务一张待投递位图 sig_pending 与一个处理函数指针 sig_handler：
//       sig_handler = 0 表示 SIG_DFL（默认动作：终止）
//       sig_handler = 1 表示 SIG_IGN（忽略）
//       其他值     = 用户地址空间的处理函数（handler(sig)）
//     handler 执行完毕后必须调用 w_sigreturn()（SYS_SIGRETURN），
//     内核据保存的 sig_saved_* 恢复被中断的用户态上下文。
//     sig_deliv_regs 由 wos_sys_isr 内联读取中断帧后填充（saved_reg 原语
//     只能在 @interrupt 函数体内使用，故上下文采集留在 kstart.w）。
// ============================================================
w64 SIG_MAX = 32;

w64 sig_pending[64];       // 待投递位图（bit n = 信号 n）
w64 sig_handler[64];       // 0=SIG_DFL 1=SIG_IGN 其他=用户态处理函数地址
w64 sig_saved_rip[64];     // 被中断的用户态上下文（供 sigreturn 恢复）
w64 sig_saved_cs[64];
w64 sig_saved_rflags[64];
w64 sig_saved_rsp[64];
w64 sig_saved_ss[64];
w64 sig_saved_regs[576];   // 64 任务 × 9 寄存器（rax,rcx,rdx,rsi,rdi,r8,r9,r10,r11）

w64 sig_frame[15];         // iretq_from 帧（rbp,r11,r10,r9,r8,rdi,rsi,rdx,rcx,rax,rip,cs,rflags,rsp,ss）
w64 sig_deliv_regs[14];    // 0..8=寄存器, 9=rip,10=cs,11=rflags,12=rsp,13=ss

// 在返回用户态前检查并投递当前任务的待处理信号。
// 投递成功则经 iretq_from 直接进入用户态 handler（不返回）；
// 无信号或已忽略则返回，调用方照常 iretq_ret。
void sig_try_deliver() {
    w64 tid = current_tid;
    if (tid == IDLE_TID) { return; }
    if (sig_pending[tid] == 0) { return; }

    // 取最低位待投递信号
    w64 sig = 0;
    while (sig < SIG_MAX) {
        if ((sig_pending[tid] >> sig) & 1) { break; }
        sig = sig + 1;
    }
    if (sig >= SIG_MAX) {
        sig_pending[tid] = 0;
        return;
    }
    sig_pending[tid] = sig_pending[tid] - (1 << sig);

    w64 h = sig_handler[tid];
    if (h == 0) {
        // SIG_DFL：默认动作（终止进程）
        task_exit(9);
        return;
    }
    if (h == 1) {
        // SIG_IGN：忽略
        return;
    }

    // 保存被中断的用户态上下文，供 handler 结束后 sigreturn 恢复。
    sig_saved_rip[tid] = sig_deliv_regs[9];
    sig_saved_cs[tid] = sig_deliv_regs[10];
    sig_saved_rflags[tid] = sig_deliv_regs[11];
    sig_saved_rsp[tid] = sig_deliv_regs[12];
    sig_saved_ss[tid] = sig_deliv_regs[13];
    w64 b = tid * 9;
    sig_saved_regs[b + 0] = sig_deliv_regs[0];
    sig_saved_regs[b + 1] = sig_deliv_regs[1];
    sig_saved_regs[b + 2] = sig_deliv_regs[2];
    sig_saved_regs[b + 3] = sig_deliv_regs[3];
    sig_saved_regs[b + 4] = sig_deliv_regs[4];
    sig_saved_regs[b + 5] = sig_deliv_regs[5];
    sig_saved_regs[b + 6] = sig_deliv_regs[6];
    sig_saved_regs[b + 7] = sig_deliv_regs[7];
    sig_saved_regs[b + 8] = sig_deliv_regs[8];

    // 构造 handler 首帧（iretq_from 布局与 @interrupt 尾声对称）。
    sig_frame[0] = 0;                     // rbp
    sig_frame[1] = 0;                     // r11
    sig_frame[2] = 0;                     // r10
    sig_frame[3] = 0;                     // r9
    sig_frame[4] = 0;                     // r8
    sig_frame[5] = 0;                     // rdi
    sig_frame[6] = 0;                     // rsi
    sig_frame[7] = 0;                     // rdx
    sig_frame[8] = sig;                   // rcx = sig（handler 参数 0）
    sig_frame[9] = 0;                     // rax
    sig_frame[10] = h;                    // RIP = handler
    sig_frame[11] = 0x1B;                 // CS = 用户代码段（DPL3）
    sig_frame[12] = sig_saved_rflags[tid];// RFLAGS
    sig_frame[13] = sig_saved_rsp[tid];   // RSP = 原用户栈
    sig_frame[14] = 0x23;                 // SS = 用户数据段（DPL3）
    iretq_from(sig_frame);
}

// 信号处理函数返回：恢复被中断的用户态上下文（供 SYS_SIGRETURN 调用）。
void sig_do_return() {
    w64 tid = current_tid;
    w64 b = tid * 9;
    sig_frame[0] = 0;
    sig_frame[1] = sig_saved_regs[b + 8];  // r11
    sig_frame[2] = sig_saved_regs[b + 7];  // r10
    sig_frame[3] = sig_saved_regs[b + 6];  // r9
    sig_frame[4] = sig_saved_regs[b + 5];  // r8
    sig_frame[5] = sig_saved_regs[b + 4];  // rdi
    sig_frame[6] = sig_saved_regs[b + 3];  // rsi
    sig_frame[7] = sig_saved_regs[b + 2];  // rdx
    sig_frame[8] = sig_saved_regs[b + 1];  // rcx
    sig_frame[9] = sig_saved_regs[b + 0];  // rax
    sig_frame[10] = sig_saved_rip[tid];
    sig_frame[11] = sig_saved_cs[tid];
    sig_frame[12] = sig_saved_rflags[tid];
    sig_frame[13] = sig_saved_rsp[tid];
    sig_frame[14] = sig_saved_ss[tid];
    iretq_from(sig_frame);
}