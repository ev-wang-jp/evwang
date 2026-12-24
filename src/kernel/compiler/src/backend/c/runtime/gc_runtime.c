#include "gc_runtime.h"
#include <stdlib.h>
#include <string.h>

static w_gc_block*  g_heap_head = NULL;
static size_t       g_used_bytes = 0;
static size_t       g_next_auto_gc = 4096;
static size_t       g_allocated_since_gc = 0;
static int          g_auto_enabled = 0;
#define W_GC_MAX_EXTRA_ROOTS 256
static void*        g_extra_roots[W_GC_MAX_EXTRA_ROOTS];
static int          g_extra_root_count = 0;
static int          g_inited = 0;

void w_gc_init(void) {
    if (g_inited) return;
    g_inited = 1;
    g_heap_head = NULL;
    g_used_bytes = 0;
    g_next_auto_gc = 4096;
    g_allocated_since_gc = 0;
    g_auto_enabled = 0;
    g_extra_root_count = 0;
}

void w_gc_enable_auto(void) { g_auto_enabled = 1; }

static w_gc_block* _block_from_ptr(void* p) {
    if (!p) return NULL;
    uint8_t* u = (uint8_t*)p;
    return (w_gc_block*)(u - W_GC_HEADER_SIZE);
}

void* w_gc_alloc(size_t size) {
    if (!g_inited) w_gc_init();
    g_allocated_since_gc += size + W_GC_HEADER_SIZE;
    if (g_auto_enabled && g_allocated_since_gc >= g_next_auto_gc) {
        w_gc_collect();
        g_next_auto_gc = g_used_bytes + 4096;
    }
    w_gc_block* b = (w_gc_block*)malloc(W_GC_HEADER_SIZE + size);
    if (!b) {
        w_gc_collect();
        b = (w_gc_block*)malloc(W_GC_HEADER_SIZE + size);
        if (!b) return NULL;
    }
    memset(b, 0, W_GC_HEADER_SIZE + size);
    b->size = (uint32_t)size;
    b->marked = 0;
    b->type_tag = 0;
    b->align = 8;
    b->next = g_heap_head;
    g_heap_head = b;
    g_used_bytes += size;
    return (void*)((uint8_t*)b + W_GC_HEADER_SIZE);
}

void w_gc_free(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (!b) return;
    w_gc_block** pp = &g_heap_head;
    while (*pp) {
        if (*pp == b) { *pp = b->next; break; }
        pp = &(*pp)->next;
    }
    g_used_bytes -= b->size;
    free(b);
}

void w_gc_pin(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (b) b->type_tag |= 1;
}

void w_gc_unpin(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (b) b->type_tag &= ~1;
}

void w_gc_register_root(void* p) {
    if (g_extra_root_count < W_GC_MAX_EXTRA_ROOTS)
        g_extra_roots[g_extra_root_count++] = p;
}

void w_gc_unregister_root(void* p) {
    for (int i = 0; i < g_extra_root_count; i++) {
        if (g_extra_roots[i] == p) {
            g_extra_roots[i] = g_extra_roots[--g_extra_root_count];
            return;
        }
    }
}

static uint8_t* _get_stack_base(void) {
#if defined(__GNUC__) || defined(__clang__)
    return (uint8_t*)__builtin_frame_address(0);
#elif defined(_MSC_VER)
    return (uint8_t*)_AddressOfReturnAddress();
#else
    return NULL;
#endif
}

static void w_gc_scan_stack_manual(uint8_t* base, size_t len) {
    size_t off = 0;
#ifdef _MSC_VER
    __try {
#endif
    for (; off + sizeof(void*) <= len; off += sizeof(void*)) {
        void** pp = (void**)(base + off);
        void* p = *pp;
        if (!p) continue;
        for (w_gc_block* b = g_heap_head; b; b = b->next) {
            uint8_t* us = (uint8_t*)b + W_GC_HEADER_SIZE;
            uint8_t* ue = us + b->size;
            if ((uint8_t*)p >= us && (uint8_t*)p < ue) {
                b->marked = 2;
                break;
            }
        }
    }
#ifdef _MSC_VER
    } __except(1) {
    }
#endif
}

static void w_gc_scan_roots(void) {
    uint8_t* base = _get_stack_base();
    if (base) w_gc_scan_stack_manual(base, 64 * 1024);
    for (int i = 0; i < g_extra_root_count; i++) {
        w_gc_block* b = _block_from_ptr(g_extra_roots[i]);
        if (b) b->marked = 2;
    }
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        if (b->type_tag & 1) b->marked = 2;
    }
}

static void _mark_children(w_gc_block* b) {
    if (!b) return;
    uint8_t* us = (uint8_t*)b + W_GC_HEADER_SIZE;
    uint8_t* ue = us + b->size;
    for (uint8_t* p = us; p + sizeof(void*) <= ue; p += sizeof(void*)) {
        void* child = *(void**)p;
        if (!child) continue;
        for (w_gc_block* cb = g_heap_head; cb; cb = cb->next) {
            uint8_t* cs = (uint8_t*)cb + W_GC_HEADER_SIZE;
            uint8_t* ce = cs + cb->size;
            if ((uint8_t*)child >= cs && (uint8_t*)child < ce) {
                if (cb->marked < 2) { cb->marked = 2; _mark_children(cb); }
                break;
            }
        }
    }
}

void w_gc_collect(void) {
    if (!g_inited || !g_heap_head) return;
    for (w_gc_block* b = g_heap_head; b; b = b->next) b->marked = 0;
    w_gc_scan_roots();
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        if (b->marked) _mark_children(b);
    }
    w_gc_block* prev = NULL;
    w_gc_block* b = g_heap_head;
    while (b) {
        if (!b->marked && !(b->type_tag & 1)) {
            w_gc_block* dead = b;
            if (prev) prev->next = b->next;
            else g_heap_head = b->next;
            w_gc_block* next = b->next;
            g_used_bytes -= dead->size;
            free(dead);
            b = next;
        } else {
            prev = b;
            b = b->next;
        }
    }
    g_allocated_since_gc = 0;
}

size_t w_gc_used_bytes(void) { return g_used_bytes; }

size_t w_gc_total_blocks(void) {
    size_t n = 0;
    for (w_gc_block* b = g_heap_head; b; b = b->next) n++;
    return n;
}

size_t w_gc_pin_count(void) {
    size_t n = 0;
    for (w_gc_block* b = g_heap_head; b; b = b->next)
        if (b->type_tag & 1) n++;
    return n;
}

void w_gc_dump(FILE* f) {
    fprintf(f, "=== W GC heap dump ===\n");
    fprintf(f, "total blocks: %zu used: %zu bytes pinned: %zu\n",
            w_gc_total_blocks(), g_used_bytes, w_gc_pin_count());
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        fprintf(f, "  block %p  user=%zuB  marked=%d  pinned=%d\n",
                (void*)b, b->size, b->marked, (b->type_tag & 1) ? 1 : 0);
    }
}

void w_bounds_check(size_t arr_len, size_t index, const char* file, int line) {
    if (index >= arr_len) {
        fprintf(stderr, "W runtime: bounds check failed: index=%zu len=%zu at %s:%d\n",
                index, arr_len, file ? file : "?", line);
        abort();
    }
}

void w_null_check(const void* p, const char* file, int line) {
    if (!p) {
        fprintf(stderr, "W runtime: null pointer dereference at %s:%d\n",
                file ? file : "?", line);
        abort();
    }
}