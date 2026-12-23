#include "coro_runtime.h"
#include <stdlib.h>
#include <string.h>

typedef struct w_go_entry {
    void (*fn)(void*);
    void* arg;
    size_t arg_size;
    struct w_go_entry* next;
} w_go_entry;

static w_go_entry* g_go_queue = NULL;

void w_scheduler_init(void) { g_go_queue = NULL; }

void w_scheduler_run(void) {
    while (g_go_queue) {
        w_go_entry* e = g_go_queue;
        g_go_queue = e->next;
        void* arg = NULL;
        if (e->arg_size > 0) {
            arg = malloc(e->arg_size);
            if (arg) memcpy(arg, e->arg, e->arg_size);
        }
        free(e->arg);
        e->fn(arg);
        if (arg) free(arg);
        free(e);
    }
}

void w_go(void (*fn)(void*), void* arg, size_t arg_size) {
    w_go_entry* e = (w_go_entry*)malloc(sizeof(w_go_entry));
    e->fn = fn;
    e->arg_size = arg_size;
    e->arg = arg_size > 0 ? malloc(arg_size) : NULL;
    if (arg_size > 0 && e->arg) memcpy(e->arg, arg, arg_size);
    e->next = g_go_queue;
    g_go_queue = e;
    void* a = e->arg;
    e->fn(a);
    free(e->arg);
    free(e);
}

void w_yield(void) {}
void w_sleep_ms(int ms) { (void)ms; }

w_chan* w_chan_make(int elem_size, int cap) {
    w_chan* c = (w_chan*)calloc(1, sizeof(w_chan));
    c->elem_size = elem_size;
    c->cap = cap;
    c->buf = cap > 0 ? calloc(cap, elem_size) : NULL;
    return c;
}

void w_chan_send(w_chan* ch, void* data) {
    if (!ch || ch->closed) return;
    if (ch->cap > 0 && ch->buf) {
        uint8_t* base = (uint8_t*)ch->buf;
        memcpy(base + ch->tail * ch->elem_size, data, ch->elem_size);
        ch->tail = (ch->tail + 1) % ch->cap;
        ch->count++;
    }
}

int w_chan_recv(w_chan* ch, void* data) {
    if (!ch || ch->count <= 0) return 0;
    uint8_t* base = (uint8_t*)ch->buf;
    memcpy(data, base + ch->head * ch->elem_size, ch->elem_size);
    ch->head = (ch->head + 1) % ch->cap;
    ch->count--;
    return 1;
}

void w_chan_close(w_chan* ch) { if (ch) ch->closed = 1; }

void w_mutex_init(void* m) { (void)m; }
void w_mutex_lock(void* m) { (void)m; }
void w_mutex_unlock(void* m) { (void)m; }

void w_wg_add(void* wg, int n) { (void)wg; (void)n; }
void w_wg_wait(void* wg) { (void)wg; }