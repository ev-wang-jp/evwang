// ============================================================
// [KERNEL] Kernel Memory Primitives 内核内存原语
//     1. pmm：物理页框分配器（4KB 页，位图 + 向上分配），替代 bump 分配，
//        支持 pmm_alloc / pmm_free 往返复用。
//     2. kmalloc/kfree：内核堆分配器（首次适配 + 空闲链表，16 字节对齐）。
//     低 4GB 恒等映射，故静态数组地址即为可用物理地址。
//     不依赖执行体 mem.w，独立于 COW 页池。
// ============================================================

// ---------- 1. 物理页框分配器 ----------
// 2MB 池 + 4KB 对齐余量 => 512 个 4KB 页，位图 512bit = 64 字节
w8 pmm_pool[2097152 + 4096];
w8 pmm_bitmap[64];
w64 pmm_base = 0;
w64 pmm_total = 512;

void pmm_init() {
    w64 i = 0;
    while (i < 64) {
        pmm_bitmap[i] = 0;
        i = i + 1;
    }
    pmm_base = (pmm_pool + 0xFFF) & 0xFFFFFFFFFFFFF000;
}

w64 pmm_alloc() {
    w64 i = 0;
    while (i < pmm_total) {
        w64 byte = i >> 3;
        w64 bit = i & 7;
        if ((pmm_bitmap[byte] & (1 << bit)) == 0) {
            pmm_bitmap[byte] = pmm_bitmap[byte] | (1 << bit);
            return pmm_base + i * 4096;
        }
        i = i + 1;
    }
    return 0;
}

void pmm_free(w64 pa) {
    w64 i = (pa - pmm_base) / 4096;
    if (i >= pmm_total) {
        return;
    }
    w64 byte = i >> 3;
    w64 bit = i & 7;
    pmm_bitmap[byte] = pmm_bitmap[byte] & (0xFF - (1 << bit));
}

// ---------- 2. 内核堆分配器（首次适配）----------
// 块头：offset 0 = 块大小（含头），offset 8 = 下一空闲块指针
w8 heap[262144];
w64 heap_head = 0;

void kmem_init() {
    mem64(heap, 262144);   // 整块空闲
    mem64(heap + 8, 0);    // 无下一块
    heap_head = heap;
}

w64 kmalloc(w64 size) {
    w64 need = (size + 16 + 15) & 0xFFFFFFFFFFFFFFF0;
    w64 prev = 0;
    w64 cur = heap_head;
    while (cur != 0) {
        w64 bsz = mem64(cur);
        if (bsz >= need) {
            if (bsz >= need + 32) {
                w64 nxt = cur + need;
                mem64(nxt, bsz - need);
                mem64(nxt + 8, mem64(cur + 8));
                mem64(cur, need);
            }
            if (prev == 0) {
                heap_head = mem64(cur + 8);
            } else {
                mem64(prev + 8, mem64(cur + 8));
            }
            return cur + 16;
        }
        prev = cur;
        cur = mem64(cur + 8);
    }
    return 0;
}

void kfree(w64 p) {
    if (p == 0) {
        return;
    }
    w64 blk = p - 16;
    mem64(blk + 8, heap_head);
    heap_head = blk;
}