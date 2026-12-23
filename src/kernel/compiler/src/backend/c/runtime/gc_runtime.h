#ifndef W_GC_RUNTIME_H
#define W_GC_RUNTIME_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

typedef struct _w_gc_block {
    uint8_t  marked;
    uint8_t  type_tag;
    uint16_t align;
    uint32_t size;
    struct _w_gc_block* next;
} w_gc_block;

#define W_GC_HEADER_SIZE 16

void   w_gc_init(void);
void*  w_gc_alloc(size_t size);
void   w_gc_free(void* p);
void   w_gc_pin(void* p);
void   w_gc_unpin(void* p);
void   w_gc_register_root(void* p);
void   w_gc_unregister_root(void* p);
void   w_gc_collect(void);
void   w_gc_enable_auto(void);
size_t w_gc_used_bytes(void);
size_t w_gc_total_blocks(void);
size_t w_gc_pin_count(void);
void   w_gc_dump(FILE* f);
void   w_bounds_check(size_t arr_len, size_t index, const char* file, int line);
void   w_null_check(const void* p, const char* file, int line);

#endif