/*
 * gc_runtime.h — W 语言内存安全 + GC runtime
 *
 * W 堆内存模型：
 *   gc new T       → gc_alloc(sizeof(T))           返回托管指针
 *   gc pin p       → 标记 p 为 root，不被回收
 *   gc unpin p     → 取消 pin
 *   gc collect     → 手动触发 GC
 *
 * 安全模式（-safe 编译参数或 gc 代码块）：
 *   1. 所有数组下标访问自动插入 bounds_check
 *   2. 所有指针解引用自动插入 null_check
 *   3. mem32/mem64 等裸内存操作走带安全检查的 shim
 */
#ifndef W_GC_RUNTIME_H
#define W_GC_RUNTIME_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 块头：每个 gc 分配的块前面有 16 字节元数据 */
typedef struct _w_gc_block {
    uint8_t  marked;        /* GC 标记位（0=白，1=灰，2=黑） */
    uint8_t  type_tag;      /* 0=普通 1=root-pin 2=栈分配 */
    uint16_t align;         /* 对齐（目前恒 8） */
    uint32_t size;          /* 用户可用大小（字节） */
    struct _w_gc_block* next; /* 链表 */
} w_gc_block;

#define W_GC_HEADER_SIZE 16

/* ---------- GC 核心 ---------- */

void  w_gc_init(void);                              /* 启动时调用一次 */
void* w_gc_alloc(size_t size);                      /* gc new T：返回托管指针 */
void  w_gc_free(void* p);                           /* 强制释放 */
void  w_gc_collect(void);                           /* 手动触发一次完整 GC */
void  w_gc_pin(void* p);                            /* 标记为 root，不被回收 */
void  w_gc_unpin(void* p);                          /* 取消 pin */
void  w_gc_enable_auto(void);                       /* 自动 GC（每 4KB 触发一次） */
void  w_gc_scan_roots(void);                        /* 扫描 roots：栈 + 全局变量 */
void  w_gc_scan_stack_manual(uint8_t* base, size_t len); /* 保守式扫给定内存区 */
void  w_gc_register_root(void* p);                  /* 额外注册一个 root */
void  w_gc_unregister_root(void* p);

/* ---------- 安全检查 ---------- */

void  w_bounds_check(size_t arr_len, size_t index, const char* file, int line);
void  w_null_check(const void* p, const char* file, int line);

/* ---------- 安全 mem* 替代 ---------- */

uint8_t  w_mem8_read_safe(void* addr);
uint16_t w_mem16_read_safe(void* addr);
uint32_t w_mem32_read_safe(void* addr);
uint64_t w_mem64_read_safe(void* addr);
void     w_mem8_write_safe(void* addr, uint8_t v);
void     w_mem16_write_safe(void* addr, uint16_t v);
void     w_mem32_write_safe(void* addr, uint32_t v);
void     w_mem64_write_safe(void* addr, uint64_t v);

/* ---------- 运行时统计（调试用） ---------- */

size_t w_gc_used_bytes(void);        /* 当前托管堆已用字节 */
size_t w_gc_total_blocks(void);      /* 当前块总数 */
size_t w_gc_pin_count(void);         /* pin 中的块数 */
void   w_gc_dump(FILE* f);           /* 打印堆状态到文件 */

#ifdef __cplusplus
}
#endif

#endif /* W_GC_RUNTIME_H */