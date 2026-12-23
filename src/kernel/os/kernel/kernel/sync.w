// ============================================================
// [KERNEL] Synchronization Primitives 同步原语
//     自旋锁 + 原子操作 + 信号量 + 互斥量 + 等待队列。
//     协作式抢占模型下，上下文切换只发生在 sched_yield / idle 中，
//     因此「检查-置位」不会被其它任务抢断，普通标志自旋锁即为正确；
//     原子操作用 cli/sti 短暂屏蔽中断保证不可分（中断仅减时间片，不切上下文）。
//     等待类原语（sem_wait / mutex_lock / wq_wait）在无法获取时主动
//     sched_yield / sched_sleep，把 CPU 让给其它任务，避免忙等。
//     依赖 kernel.sched 的 current_tid / sched_yield / sched_sleep / sched_wakeup，
//     以及 kernel.pool 的 wl_* 链表。
// ============================================================

// ---------- 自旋锁（标志位，协作式下正确）----------
w64 SPIN_UNLOCKED = 0;
w64 SPIN_LOCKED = 1;

void spin_lock(w64 lk) {
    while (1) {
        if (mem8(lk) == 0) {
            mem8(lk, 1);
            return;
        }
        cpu_pause();
    }
}

void spin_unlock(w64 lk) {
    mem8(lk, 0);
}

w64 spin_trylock(w64 lk) {
    if (mem8(lk) == 0) {
        mem8(lk, 1);
        return 1;
    }
    return 0;
}

// ---------- 原子操作（cli/sti 保护）----------
w64 atomic_add(w64 p, w64 v) {
    asm("cli");
    w64 r = mem64(p) + v;
    mem64(p, r);
    asm("sti");
    return r;
}

w64 atomic_sub(w64 p, w64 v) {
    asm("cli");
    w64 r = mem64(p) - v;
    mem64(p, r);
    asm("sti");
    return r;
}

w64 atomic_inc(w64 p) {
    return atomic_add(p, 1);
}

w64 atomic_dec(w64 p) {
    return atomic_sub(p, 1);
}

w64 atomic_read(w64 p) {
    return mem64(p);
}

void atomic_set(w64 p, w64 v) {
    asm("cli");
    mem64(p, v);
    asm("sti");
}

// ---------- 信号量（计数 + 主动让出）----------
w64 sem_val[64];
w64 sem_cap = 64;

w64 sem_init(w64 s, w64 v) {
    if (s >= sem_cap) {
        return 0;
    }
    sem_val[s] = v;
    return 1;
}

void sem_post(w64 s) {
    if (s < 0 || s >= sem_cap) { return; }
    asm("cli");
    sem_val[s] = sem_val[s] + 1;
    asm("sti");
}

void sem_wait(w64 s) {
    if (s < 0 || s >= sem_cap) { return; }
    while (1) {
        asm("cli");
        if (sem_val[s] > 0) {
            sem_val[s] = sem_val[s] - 1;
            asm("sti");
            return;
        }
        asm("sti");
        sched_yield();
    }
}

// ---------- 互斥量（所有者，值 = 持有者 tid+1）----------
w64 mutex_owner[64];
w64 mutex_cap = 64;

void mutex_lock(w64 m) {
    if (m < 0 || m >= mutex_cap) { return; }
    while (1) {
        asm("cli");
        if (mutex_owner[m] == 0) {
            mutex_owner[m] = current_tid + 1;
            asm("sti");
            return;
        }
        asm("sti");
        sched_yield();
    }
}

void mutex_unlock(w64 m) {
    if (m < 0 || m >= mutex_cap) { return; }
    mutex_owner[m] = 0;
}

w64 mutex_trylock(w64 m) {
    if (m < 0 || m >= mutex_cap) { return 0; }
    asm("cli");
    if (mutex_owner[m] == 0) {
        mutex_owner[m] = current_tid + 1;
        asm("sti");
        return 1;
    }
    asm("sti");
    return 0;
}

// ---------- 等待队列（基于 wlist + sched_sleep/wakeup）----------
w64 wq_head[64];
w64 wq_cap = 64;

void wq_init(w64 q) {
    if (q < 0 || q >= wq_cap) { return; }
    wq_head[q] = wl_alloc();
    wl_head(wq_head[q]);
}

void wq_wait(w64 q) {
    if (q < 0 || q >= wq_cap) { return; }
    asm("cli");
    wl_add_tail(wq_head[q], current_tid);
    asm("sti");
    sched_sleep(current_tid);
}

void wq_wake_one(w64 q) {
    if (q < 0 || q >= wq_cap) { return; }
    asm("cli");
    if (wl_empty(wq_head[q]) == 0) {
        w64 t = wl_first(wq_head[q]);
        wl_del(t);
        sched_wakeup(t);
    }
    asm("sti");
}

void wq_wake_all(w64 q) {
    if (q < 0 || q >= wq_cap) { return; }
    asm("cli");
    while (wl_empty(wq_head[q]) == 0) {
        w64 t = wl_first(wq_head[q]);
        wl_del(t);
        sched_wakeup(t);
    }
    asm("sti");
}