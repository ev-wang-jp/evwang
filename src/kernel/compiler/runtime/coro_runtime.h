/*
 * coro_runtime.h — W 语言并发 runtime
 *
 * 语法映射：
 *   go fn(arg1, arg2)           → w_go(fn_ptr, packed_arg_ptr, arg_size)
 *   chan<wstring> ch = chan(10) → w_chan_make(sizeof(wstring), 10)
 *   ch <- msg                   → w_chan_send(ch, &msg)
 *   msg = <-ch                  → w_chan_recv(ch, &msg)
 *   select { case x = <-ch1: ... case ch2 <- y: ... case after(ms): ... }
 *   mutex m;                    → w_mutex_init(&m)
 *   m.lock() / m.unlock()       → w_mutex_lock(&m) / w_mutex_unlock(&m)
 *   wg.add(3); wg.wait();       → w_wg_add(&wg, 3); w_wg_wait(&wg)
 *
 * 底层实现：ucontext 协程 + 单线程调度器（M=1:N，一个 OS 线程跑所有 goroutine）。
 * 后续可升级为多 OS 线程 work-stealing。
 */
#ifndef W_CORO_RUNTIME_H
#define W_CORO_RUNTIME_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------- goroutine ---------- */

typedef struct w_coro {
    ucontext_t  ctx;
    void*       stack;       /* 4KB 栈 */
    int         state;       /* 0=ready 1=running 2=blocked 3=done */
    struct w_coro* next;
    int         id;
    void*       arg;         /* 入口参数（packed） */
    void (*entry)(void*);    /* 入口函数 */
} w_coro;

/* 调度器 */
void w_scheduler_init(void);                /* 启动时调用 */
void w_scheduler_run(void);                 /* 主调度循环（阻塞直到所有协程 done） */
void w_go(void (*fn)(void*), void* arg, size_t arg_size);  /* 启动 goroutine */
void w_yield(void);                         /* 让出 CPU */
void w_sleep_ms(int ms);                    /* 睡眠（让出） */

/* ---------- channel ---------- */

typedef struct w_chan {
    void*  buf;              /* 环形缓冲 */
    int    elem_size;
    int    cap;
    int    head, tail;
    int    count;
    w_coro* senders;         /* 等 send 的协程队列（简化：链表） */
    w_coro* receivers;       /* 等 recv 的协程队列 */
    int    closed;
} w_chan;

w_chan* w_chan_make(int elem_size, int cap);
void    w_chan_send(w_chan* ch, void* data);      /* 阻塞直到可发送 */
int     w_chan_recv(w_chan* ch, void* data);     /* 阻塞直到有数据，0=关闭 */
void    w_chan_close(w_chan* ch);

/* ---------- mutex ---------- */

typedef struct w_mutex {
    int     locked;
    w_coro* owner;
    w_coro* waiters;
} w_mutex;

void w_mutex_init(w_mutex* m);
void w_mutex_lock(w_mutex* m);
void w_mutex_unlock(w_mutex* m);

/* ---------- WaitGroup ---------- */

typedef struct w_wg {
    int    count;
    w_coro* waiters;
} w_wg;

void w_wg_init(w_wg* w);
void w_wg_add(w_wg* w, int delta);
void w_wg_wait(w_wg* w);
void w_wg_done(w_wg* w);

/* ---------- 原子 ---------- */

typedef volatile int32_t w_atomic_i32;

int32_t w_atomic_load(w_atomic_i32* a);
void    w_atomic_store(w_atomic_i32* a, int32_t v);
int32_t w_atomic_cas(w_atomic_i32* a, int32_t expected, int32_t new_val);
int32_t w_atomic_fetch_add(w_atomic_i32* a, int32_t delta);

#ifdef __cplusplus
}
#endif

#endif /* W_CORO_RUNTIME_H */