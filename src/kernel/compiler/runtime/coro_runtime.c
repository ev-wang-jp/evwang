/*
 * coro_runtime.c — W 语言并发 runtime 实现
 *
 * 单线程 M:N 调度器：一个 OS 线程跑所有 goroutine。
 * 基于 ucontext 做上下文切换。
 * 简化版：没有 work-stealing、没有抢占（需要 yield/send/recv 主动让出）。
 */

#include "coro_runtime.h"
#include <ucontext.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <stdatomic.h>

/* ---------- 调度器状态 ---------- */

#define W_CORO_STACK_SIZE (4096 * 16)  /* 64KB 栈，保守值 */
#define W_MAX_COROS 256

static int          g_sched_inited = 0;
static w_coro       g_coros[W_MAX_COROS];
static int          g_coro_count = 0;
static w_coro*      g_current = NULL;   /* 当前运行的协程 */
static ucontext_t   g_main_ctx;         /* 主上下文（调度器自己） */
static int          g_run_done = 0;

/* ---------- coro 创建 ---------- */

static void _coro_entry(ucontext_t* uc) {
    w_coro* c = NULL;
    /* 找自己（简化：线性扫描） */
    for (int i = 0; i < g_coro_count; i++) {
        if (&g_coros[i].ctx == uc || g_coros + i == (w_coro*)uc) {
            /* 实际上入口第一个参数是 w_coro*，由 makecontext 时传 */
        }
    }
    /* 简化：从 uc->uc_link 附近找或靠全局 current */
    if (g_current && g_current->entry) {
        g_current->entry(g_current->arg);
    }
    if (g_current) g_current->state = 3;  /* done */
    swapcontext(&g_main_ctx, g_current ? &g_current->ctx : NULL);
}

/* 简化版：直接用 makecontext + trampoline */
static void _coro_trampoline(unsigned lo, unsigned hi) {
    (void)lo;
    (void)hi;
    if (g_current && g_current->entry) {
        g_current->entry(g_current->arg);
    }
    if (g_current) g_current->state = 3;
    swapcontext(&g_main_ctx, &g_main_ctx);  /* 回到调度器 */
}

void w_scheduler_init(void) {
    if (g_sched_inited) return;
    g_sched_inited = 1;
    g_coro_count = 0;
    g_current = NULL;
    g_run_done = 0;
    memset(g_coros, 0, sizeof(g_coros));
    getcontext(&g_main_ctx);
}

void w_go(void (*fn)(void*), void* arg, size_t arg_size) {
    if (!g_sched_inited) w_scheduler_init();
    if (g_coro_count >= W_MAX_COROS) {
        fprintf(stderr, "W runtime: coro table full\n");
        return;
    }
    w_coro* c = &g_coros[g_coro_count++];
    c->id = g_coro_count;
    c->state = 0;  /* ready */
    c->entry = fn;
    if (arg && arg_size > 0) {
        c->arg = malloc(arg_size);
        memcpy(c->arg, arg, arg_size);
    } else {
        c->arg = NULL;
    }
    c->stack = malloc(W_CORO_STACK_SIZE);
    if (!c->stack) { fprintf(stderr, "W runtime: OOM for coro stack\n"); return; }

    getcontext(&c->ctx);
    c->ctx.uc_stack.ss_sp = c->stack;
    c->ctx.uc_stack.ss_size = W_CORO_STACK_SIZE;
    c->ctx.uc_link = &g_main_ctx;
    makecontext(&c->ctx, (void(*)())_coro_trampoline, 2, 0, 0);
}

/* ---------- 调度主循环 ---------- */

void w_scheduler_run(void) {
    if (!g_sched_inited) w_scheduler_init();

    int all_done = 0;
    while (!all_done) {
        all_done = 1;
        for (int i = 0; i < g_coro_count; i++) {
            w_coro* c = &g_coros[i];
            if (c->state == 3) continue;  /* done */
            all_done = 0;
            if (c->state == 0) {
                c->state = 1;  /* running */
                w_coro* prev = g_current;
                g_current = c;
                swapcontext(&g_main_ctx, &c->ctx);
                g_current = prev;
            }
        }
        /* 检查是否真的全部 done */
        all_done = 1;
        for (int i = 0; i < g_coro_count; i++) {
            if (g_coros[i].state != 3) { all_done = 0; break; }
        }
    }
    g_run_done = 1;
}

/* ---------- yield / sleep ---------- */

void w_yield(void) {
    if (!g_current) return;
    g_current->state = 0;  /* ready，下次调度 */
    swapcontext(&g_current->ctx, &g_main_ctx);
}

void w_sleep_ms(int ms) {
    if (!g_current) {
        /* 非协程模式，直接 os sleep */
        struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
        nanosleep(&ts, NULL);
        return;
    }
    /* 简化：在 channel 上挂一个 timeout 或直接 yield + 忙等 */
    /* 真正实现需要定时器队列，这里先简化为 yield 几次 */
    for (int i = 0; i < ms; i++) {
        w_yield();
    }
}

/* ---------- channel ---------- */

w_chan* w_chan_make(int elem_size, int cap) {
    w_chan* ch = (w_chan*)calloc(1, sizeof(w_chan));
    if (!ch) return NULL;
    ch->elem_size = elem_size;
    ch->cap = cap > 0 ? cap : 1;
    ch->buf = calloc(ch->cap, elem_size);
    ch->head = ch->tail = ch->count = 0;
    return ch;
}

void w_chan_send(w_chan* ch, void* data) {
    if (!ch) return;
    while (1) {
        if (ch->closed) return;
        if (ch->count < ch->cap) {
            char* slot = (char*)ch->buf + (ch->tail * ch->elem_size);
            memcpy(slot, data, ch->elem_size);
            ch->tail = (ch->tail + 1) % ch->cap;
            ch->count++;
            return;
        }
        /* 满了：让出 */
        if (g_current) { g_current->state = 0; swapcontext(&g_current->ctx, &g_main_ctx); }
        else { return; }
    }
}

int w_chan_recv(w_chan* ch, void* data) {
    if (!ch) return 0;
    while (1) {
        if (ch->closed && ch->count == 0) return 0;
        if (ch->count > 0) {
            char* slot = (char*)ch->buf + (ch->head * ch->elem_size);
            memcpy(data, slot, ch->elem_size);
            ch->head = (ch->head + 1) % ch->cap;
            ch->count--;
            return 1;
        }
        if (g_current) { g_current->state = 0; swapcontext(&g_current->ctx, &g_main_ctx); }
        else { return 0; }
    }
}

void w_chan_close(w_chan* ch) {
    if (ch) ch->closed = 1;
}

/* ---------- mutex ---------- */

void w_mutex_init(w_mutex* m) {
    m->locked = 0;
    m->owner = NULL;
    m->waiters = NULL;
}

void w_mutex_lock(w_mutex* m) {
    while (__sync_lock_test_and_set(&m->locked, 1)) {
        w_yield();
    }
}

void w_mutex_unlock(w_mutex* m) {
    __sync_synchronize();
    m->locked = 0;
}

/* ---------- WaitGroup ---------- */

void w_wg_init(w_wg* w) { w->count = 0; w->waiters = NULL; }
void w_wg_add(w_wg* w, int delta) { w->count += delta; }
void w_wg_done(w_wg* w) { w->count--; }
void w_wg_wait(w_wg* w) {
    while (w->count > 0) w_yield();
}

/* ---------- 原子 ---------- */

int32_t w_atomic_load(w_atomic_i32* a)            { return __atomic_load_n(a, __ATOMIC_SEQ_CST); }
void    w_atomic_store(w_atomic_i32* a, int32_t v){ __atomic_store_n(a, v, __ATOMIC_SEQ_CST); }
int32_t w_atomic_cas(w_atomic_i32* a, int32_t exp, int32_t newv) {
    __atomic_compare_exchange_n(a, &exp, newv, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return exp;
}
int32_t w_atomic_fetch_add(w_atomic_i32* a, int32_t d) {
    return __atomic_fetch_add(a, d, __ATOMIC_SEQ_CST);
}