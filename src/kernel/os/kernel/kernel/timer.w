// ============================================================
// [KERNEL] Timer Queue 定时器队列原语
//     提供基于时钟 tick 的睡眠/定时唤醒，替换原有忙等 sleep。
//     timer_sleep_* 把当前任务标记为休眠并登记唤醒 deadline，然后挂起；
//     timer_tick() 由 kstart.w 的 timer_irq() 在每个时钟中断里调用，
//     到期的休眠任务被唤醒（置 READY + 入就绪队列），实际切换仍由协作式
//     sched_schedule 在 sched_yield/idle 中完成，保持三层/协作式约束不变。
//     依赖 kernel.support 的 tick_count，kernel.sched 的 current_tid/
//     task_state/TS_SLEEP/sched_sleep/sched_wakeup。
// ============================================================

w64 timer_wake_tick[64];
w64 timer_active[64];

void timer_init() {
    w64 i = 0;
    while (i < 64) {
        timer_active[i] = 0;
        timer_wake_tick[i] = 0;
        i = i + 1;
    }
}

void timer_sleep_ticks(w64 ticks) {
    if (ticks == 0) {
        ticks = 1;
    }
    asm("cli");
    timer_wake_tick[current_tid] = tick_count + ticks;
    timer_active[current_tid] = 1;
    asm("sti");
    sched_sleep(current_tid);
}

void timer_sleep_ms(w64 ms) {
    // PIT 100Hz => 每 tick 10ms
    timer_sleep_ticks(ms / 10 + 1);
}

void timer_tick() {
    w64 i = 0;
    while (i < 64) {
        if (timer_active[i] == 1) {
            if (tick_count >= timer_wake_tick[i]) {
                timer_active[i] = 0;
                if (task_state[i] == TS_SLEEP) {
                    sched_wakeup(i);
                }
            }
        }
        i = i + 1;
    }
}