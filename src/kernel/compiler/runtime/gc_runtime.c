/*
 * gc_runtime.c — W 语言内存安全 + GC runtime 实现
 *
 * 保守式标记-清除 GC：
 *   1. roots：所有 pin 的块 + 扫描当前线程栈 + 全局变量区里看起来像指针的值
 *   2. mark：从 roots 出发递归标记所有可达块
 *   3. sweep：链表遍历，未标记的块 free
 *
 * 设计取舍：保守式（不精确），可能多保留一些内存，但实现极快、无需编译器提供 frame descriptor。
 * 后续可升级为精确式。
 */

#include "gc_runtime.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ---------- 全局状态 ---------- */

static w_gc_block*  g_heap_head     = NULL;    /* 堆链表头 */
static size_t       g_used_bytes    = 0;       /* 当前已用字节 */
static size_t       g_next_auto_gc  = 0;       /* 下次自动 GC 阈值（累计分配量） */
static size_t       g_allocated_since_gc = 0;  /* 上次 GC 以来分配量 */
static int          g_auto_enabled  = 0;       /* 自动 GC 是否开启 */

/* 额外注册的 root 指针（用户代码显式 pin 外的全局） */
#define W_GC_MAX_EXTRA_ROOTS 256
static void*        g_extra_roots[W_GC_MAX_EXTRA_ROOTS];
static int          g_extra_root_count = 0;

static int          g_inited = 0;

/* ---------- init ---------- */

void w_gc_init(void) {
    if (g_inited) return;
    g_inited = 1;
    g_heap_head = NULL;
    g_used_bytes = 0;
    g_next_auto_gc = 4096;   /* 第一次在分配 4KB 后触发 */
    g_allocated_since_gc = 0;
    g_auto_enabled = 0;
    g_extra_root_count = 0;
}

void w_gc_enable_auto(void) {
    g_auto_enabled = 1;
}

/* ---------- alloc / free ---------- */

void* w_gc_alloc(size_t size) {
    if (!g_inited) w_gc_init();

    /* 自动 GC 检查 */
    g_allocated_since_gc += size + W_GC_HEADER_SIZE;
    if (g_auto_enabled && g_allocated_since_gc >= g_next_auto_gc) {
        w_gc_collect();
        g_next_auto_gc = g_used_bytes + 4096;
    }

    w_gc_block* b = (w_gc_block*)malloc(W_GC_HEADER_SIZE + size);
    if (!b) {
        /* OOM：强制 GC 后重试 */
        w_gc_collect();
        b = (w_gc_block*)malloc(W_GC_HEADER_SIZE + size);
        if (!b) return NULL;
    }
    memset(b, 0, W_GC_HEADER_SIZE + size);
    b->size = (uint32_t)size;
    b->type_tag = 0;
    b->marked = 0;
    b->align = 8;
    b->next = g_heap_head;
    g_heap_head = b;
    g_used_bytes += size;

    return (void*)((uint8_t*)b + W_GC_HEADER_SIZE);
}

/* 从用户指针反查表头 */
static w_gc_block* _block_from_ptr(void* p) {
    if (!p) return NULL;
    uint8_t* u = (uint8_t*)p;
    w_gc_block* b = (w_gc_block*)(u - W_GC_HEADER_SIZE);
    return b;
}

void w_gc_free(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (!b) return;
    /* 从链表摘除 */
    w_gc_block** pp = &g_heap_head;
    while (*pp) {
        if (*pp == b) {
            *pp = b->next;
            break;
        }
        pp = &(*pp)->next;
    }
    g_used_bytes -= b->size;
    free(b);
}

/* ---------- pin / unpin ---------- */

void w_gc_pin(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (b) b->type_tag |= 1;  /* bit0 = pinned */
}

void w_gc_unpin(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (b) b->type_tag &= ~1;
}

/* ---------- 额外 roots 注册 ---------- */

void w_gc_register_root(void* p) {
    if (g_extra_root_count < W_GC_MAX_EXTRA_ROOTS) {
        g_extra_roots[g_extra_root_count++] = p;
    }
}

void w_gc_unregister_root(void* p) {
    for (int i = 0; i < g_extra_root_count; i++) {
        if (g_extra_roots[i] == p) {
            g_extra_roots[i] = g_extra_roots[--g_extra_root_count];
            return;
        }
    }
}

/* ---------- 栈扫描 ---------- */

/* 获取当前栈帧的起始地址——用内建 trick */
static uint8_t* _get_stack_base(void) {
    /* GCC/Clang 内建：当前帧的 rbp/ebp */
#if defined(__GNUC__) || defined(__clang__)
    return (uint8_t*)__builtin_frame_address(0);
#elif defined(_MSC_VER)
    return (uint8_t*)_AddressOfReturnAddress();
#else
    return NULL;
#endif
}

void w_gc_scan_roots(void) {
    /* 1. 扫栈 */
    uint8_t* base = _get_stack_base();
    if (base) {
        /* 栈向下增长，向上扫直到遇到页边界（简化：扫 1MB 足够） */
        w_gc_scan_stack_manual(base, 1024 * 1024);
    }

    /* 2. 扫额外注册的 roots */
    for (int i = 0; i < g_extra_root_count; i++) {
        w_gc_block* b = _block_from_ptr(g_extra_roots[i]);
        if (b) b->marked = 2;  /* 标黑 */
    }

    /* 3. pin 的块也是 root */
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        if (b->type_tag & 1) b->marked = 2;
    }
}

void w_gc_scan_stack_manual(uint8_t* base, size_t len) {
    /* 保守式：扫这段内存里所有 8 字节对齐的字，值看起来像堆地址就标红 */
    for (size_t off = 0; off + sizeof(void*) <= len; off += sizeof(void*)) {
        void** pp = (void**)(base + off);
        void* p = *pp;
        if (!p) continue;
        /* 快速检查：p 落在堆链表某个块的范围内 */
        for (w_gc_block* b = g_heap_head; b; b = b->next) {
            uint8_t* user_start = (uint8_t*)b + W_GC_HEADER_SIZE;
            uint8_t* user_end = user_start + b->size;
            if ((uint8_t*)p >= user_start && (uint8_t*)p < user_end) {
                b->marked = 2;  /* 标黑 */
                break;
            }
        }
    }
}

/* ---------- 递归标记 ---------- */

static void _mark_children(w_gc_block* b) {
    /* 简化：保守式——把这个块的内容里所有看起来像指针的值也标红 */
    if (!b) return;
    uint8_t* user_start = (uint8_t*)b + W_GC_HEADER_SIZE;
    uint8_t* user_end = user_start + b->size;
    for (uint8_t* p = user_start; p + sizeof(void*) <= user_end; p += sizeof(void*)) {
        void** pp = (void**)p;
        void* child = *pp;
        if (!child) continue;
        for (w_gc_block* cb = g_heap_head; cb; cb = cb->next) {
            uint8_t* cs = (uint8_t*)cb + W_GC_HEADER_SIZE;
            uint8_t* ce = cs + cb->size;
            if ((uint8_t*)child >= cs && (uint8_t*)child < ce) {
                if (cb->marked < 2) {
                    cb->marked = 2;
                    _mark_children(cb);
                }
                break;
            }
        }
    }
}

/* ---------- GC 主循环 ---------- */

void w_gc_collect(void) {
    if (!g_inited || !g_heap_head) return;

    /* 1. 全量清标记 */
    for (w_gc_block* b = g_heap_head; b; b = b->next) b->marked = 0;

    /* 2. 扫 roots 标根 */
    w_gc_scan_roots();

    /* 3. 递归标记所有 reachable */
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        if (b->marked) _mark_children(b);
    }

    /* 4. sweep：未标记的 free */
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

/* ---------- 统计 ---------- */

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
    fprintf(f, "total blocks: %zu, used: %zu bytes, pinned: %zu\n",
            w_gc_total_blocks(), g_used_bytes, w_gc_pin_count());
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        fprintf(f, "  block %p  user=%zuB  marked=%d  pinned=%d\n",
                (void*)b, b->size, b->marked, (b->type_tag & 1) ? 1 : 0);
    }
}

/* ---------- 安全检查 ---------- */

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

/* ---------- 安全 mem* ---------- */

uint8_t  w_mem8_read_safe(void* addr)  { w_null_check(addr, NULL, 0); return *(volatile uint8_t*)addr; }
uint16_t w_mem16_read_safe(void* addr) { w_null_check(addr, NULL, 0); return *(volatile uint16_t*)addr; }
uint32_t w_mem32_read_safe(void* addr) { w_null_check(addr, NULL, 0); return *(volatile uint32_t*)addr; }
uint64_t w_mem64_read_safe(void* addr) { w_null_check(addr, NULL, 0); return *(volatile uint64_t*)addr; }
void w_mem8_write_safe(void* addr, uint8_t v)   { w_null_check(addr, NULL, 0); *(volatile uint8_t*)addr = v; }
void w_mem16_write_safe(void* addr, uint16_t v) { w_null_check(addr, NULL, 0); *(volatile uint16_t*)addr = v; }
void w_mem32_write_safe(void* addr, uint32_t v) { w_null_check(addr, NULL, 0); *(volatile uint32_t*)addr = v; }
void w_mem64_write_safe(void* addr, uint64_t v) { w_null_check(addr, NULL, 0); *(volatile uint64_t*)addr = v; }