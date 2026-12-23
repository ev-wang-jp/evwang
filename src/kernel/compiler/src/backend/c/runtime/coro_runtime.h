#ifndef W_CORO_RUNTIME_H
#define W_CORO_RUNTIME_H
#include <stdint.h>
#include <stddef.h>

struct w_coro;

typedef struct w_chan {
    void*  buf;
    int    elem_size;
    int    cap, head, tail, count;
    struct w_coro* senders;
    struct w_coro* receivers;
    int    closed;
} w_chan;

void     w_scheduler_init(void);
void     w_scheduler_run(void);
void     w_go(void (*fn)(void*), void* arg, size_t arg_size);
void     w_yield(void);
void     w_sleep_ms(int ms);
w_chan*  w_chan_make(int elem_size, int cap);
void     w_chan_send(w_chan* ch, void* data);
int      w_chan_recv(w_chan* ch, void* data);
void     w_chan_close(w_chan* ch);
void     w_mutex_init(void* m);
void     w_mutex_lock(void* m);
void     w_mutex_unlock(void* m);
void     w_wg_add(void* wg, int n);
void     w_wg_wait(void* wg);

#endif