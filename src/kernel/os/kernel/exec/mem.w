// ============================================================
// [EXECUTIVE] Memory Manager 内存管理器（四级页表 + 恒等映射 + 用户态页表）
// 9.5 mmu：内核恒等映射 + 用户进程页表（x86-64 四级页表）。
//     结构：PML4 -> PDPT -> PD（2MB 大页），共 6 页，恒等映射低 4GB。
//     用户进程页表：PML4+PDPT+PD(内核复刻 U/S=0)+PD(用户 U/S=1)，共 4 页。
//     依赖语言内建 load_cr3 / read_cr3。
// ============================================================
w8 pg_pool[28672];

w64 align4k(w64 a) {
    return (a + 0xFFF) & 0xFFFFFFFFFFFFF000;
}

w64 align2m(w64 a) {
    return (a + 0x1FFFFF) & 0xFFFFFFFFFFE00000;
}

void mmu_zero_page(w64 p) {
    w64 i = 0;
    while (i < 4096) {
        mem8(p + i, 0);
        i = i + 1;
    }
}

w64 kernel_pml4 = 0;

w64 mmu_setup() {
    w64 pml4 = align4k(&pg_pool);
    w64 pdpt = pml4 + 0x1000;
    mmu_zero_page(pml4);
    mmu_zero_page(pdpt);
    mem64(pml4 + 0, pdpt | 0x03);
    w64 k = 0;
    while (k < 4) {
        w64 pd = pml4 + 0x2000 + k * 0x1000;
        mmu_zero_page(pd);
        mem64(pdpt + k * 8, pd | 0x03);
        w64 i = 0;
        while (i < 512) {
            mem64(pd + i * 8, (k * 0x40000000 + i * 0x200000) | 0x83);
            i = i + 1;
        }
        k = k + 1;
    }
    kernel_pml4 = pml4;
    load_cr3(pml4);
    return read_cr3();
}

void mmu_switch(w64 pml4) {
    load_cr3(pml4);
}

void mmu_restore() {
    load_cr3(kernel_pml4);
}

// 每个用户态进程独立页表池（8 槽位），避免多个用户进程共享同一 PML4
// 互相覆盖（后启动的进程会清零并重建页表，破坏先前进程的地址空间）。
w8 upg_pool[8][20480];
w64 upg_used[8];

w64 mmu_pt_alloc() {
    w64 i = 0;
    while (i < 8) {
        if (upg_used[i] == 0) {
            upg_used[i] = 1;
            return align4k(&upg_pool[i][0]);
        }
        i = i + 1;
    }
    return 0;
}

void mmu_pt_free(w64 pml4) {
    w64 i = 0;
    while (i < 8) {
        if (align4k(&upg_pool[i][0]) == pml4) {
            upg_used[i] = 0;
            return;
        }
        i = i + 1;
    }
}

w64 mmu_new_pt() {
    w64 pml4 = mmu_pt_alloc();
    if (pml4 == 0) { return 0; }
    w64 pdpt = pml4 + 0x1000;
    w64 pdk  = pml4 + 0x2000;
    w64 pdu  = pml4 + 0x3000;
    mmu_zero_page(pml4);
    mmu_zero_page(pdpt);
    mmu_zero_page(pdk);
    mmu_zero_page(pdu);
    mem64(pml4 + 0, pdpt | 0x07);
    mem64(pdpt + 0, pdk | 0x03);
    mem64(pdpt + 8, pdu | 0x07);
    w64 i = 0;
    while (i < 512) {
        mem64(pdk + i * 8, (i << 21) | 0x83);
        i = i + 1;
    }
    return pml4;
}

w64 mmu_map_user(w64 pml4, w64 va, w64 pa) {
    w64 pdpt = mem64(pml4 + 0) & 0xFFFFFFFFFFFFF000;
    w64 pdu  = mem64(pdpt + 8) & 0xFFFFFFFFFFFFF000;
    w64 idx  = (va >> 21) & 0x1FF;
    mem64(pdu + idx * 8, (pa & 0xFFFFFFFFFFE00000) | 0x87);
    return 0;
}

// ============================================================
// [EXECUTIVE] Memory Manager Copy-On-Write 写时复制
// 9.6 fork_cow：Copy-On-Write 多进程支持。
//     核心：物理页引用计数表 page_ref[]（每 4KB 页一个计数）。
//     fork() = 子进程页表 = 父进程页表副本，所有 writable 页改 read-only + refcnt+1。
//     Page Fault #PF 处理：present=1 && writable=0 => 分配新物理页、复制、更新 PTE。
//     物理页池上限 64MB = 16384 页，page_ref 数组记录每个 4KB 页被多少进程共享。
//     物理页池固定在 32MB 处（0x2000000），避开内核映像静态数据区
//     （内核映像自 1MB 加载，含 pmm_pool 2MB / heap 256KB 等静态数组）。
// ============================================================
w64 COW_PAGES_MAX = 16384;
w64 cow_page_pool_base = 0x2000000;
w64 cow_page_ref[16384];
w64 cow_page_used[16384];
w64 cow_pages_free = 16384;
w64 cow_ptables[64];
w64 cow_ptable_count = 0;
w64 cow_task_map[64];

w64 page_ref_of(w64 phys) {
    w64 idx = (phys - cow_page_pool_base) >> 12;
    if (idx >= COW_PAGES_MAX) { return 0; }
    return cow_page_ref[idx];
}

void page_ref_set(w64 phys, w64 v) {
    w64 idx = (phys - cow_page_pool_base) >> 12;
    if (idx >= COW_PAGES_MAX) { return; }
    cow_page_ref[idx] = v;
    cow_page_used[idx] = 1;
}

w64 cow_alloc_page() {
    w64 i = 0;
    while (i < COW_PAGES_MAX) {
        if (cow_page_used[i] == 0) {
            cow_page_used[i] = 1;
            cow_page_ref[i] = 1;
            w64 p = cow_page_pool_base + i * 4096;
            w64 j = 0;
            while (j < 4096) { mem8(p + j, 0); j = j + 1; }
            cow_pages_free = cow_pages_free - 1;
            return p;
        }
        i = i + 1;
    }
    return 0;
}

void cow_free_page(w64 phys) {
    w64 idx = (phys - cow_page_pool_base) >> 12;
    if (idx >= COW_PAGES_MAX) { return; }
    cow_page_ref[idx] = cow_page_ref[idx] - 1;
    if (cow_page_ref[idx] == 0) {
        cow_page_used[idx] = 0;
        cow_pages_free = cow_pages_free + 1;
    }
}

void cow_page_dup(w64 phys) {
    w64 idx = (phys - cow_page_pool_base) >> 12;
    if (idx >= COW_PAGES_MAX) { return; }
    cow_page_ref[idx] = cow_page_ref[idx] + 1;
}

w64 mmu_pmap_lookup(w64 pml4, w64 va) {
    w64 pml4_idx = (va >> 39) & 0x1FF;
    w64 pdpt_idx = (va >> 30) & 0x1FF;
    w64 pd_idx   = (va >> 21) & 0x1FF;
    w64 pt_idx   = (va >> 12) & 0x1FF;
    w64 pml4e = mem64(pml4 + pml4_idx * 8);
    if ((pml4e & 1) == 0) { return 0; }
    w64 pdpt_base = pml4e & 0xFFFFFFFFFFFFF000;
    w64 pdpte = mem64(pdpt_base + pdpt_idx * 8);
    if ((pdpte & 1) == 0) { return 0; }
    w64 pd_base = pdpte & 0xFFFFFFFFFFFFF000;
    w64 pde = mem64(pd_base + pd_idx * 8);
    if ((pde & 1) == 0) { return 0; }
    if ((pde & 0x80) != 0) { return pde; }
    w64 pt_base = pde & 0xFFFFFFFFFFFFF000;
    w64 pte = mem64(pt_base + pt_idx * 8);
    return pte;
}

w64 cow_split_2m_page(w64 pml4, w64 va_2m) {
    w64 pml4_idx = (va_2m >> 39) & 0x1FF;
    w64 pdpt_idx = (va_2m >> 30) & 0x1FF;
    w64 pd_idx   = (va_2m >> 21) & 0x1FF;
    w64 pml4e = mem64(pml4 + pml4_idx * 8);
    w64 pdpt_base = pml4e & 0xFFFFFFFFFFFFF000;
    w64 pdpte = mem64(pdpt_base + pdpt_idx * 8);
    w64 pd_base = pdpte & 0xFFFFFFFFFFFFF000;
    w64 pde_addr = pd_base + pd_idx * 8;
    w64 old_pde = mem64(pde_addr);
    if ((old_pde & 0x80) == 0) { return 0; }
    w64 old_pa_2m = old_pde & 0xFFFFFFFFFFE00000;
    w64 pt = cow_alloc_page();
    if (pt == 0) { return 0; }
    w64 i = 0;
    while (i < 512) {
        w64 pa = old_pa_2m + i * 4096;
        mem64(pt + i * 8, pa | (old_pde & 0x8000000000000FFF & ~0x80));
        i = i + 1;
    }
    mem64(pde_addr, pt | (old_pde & 0x8000000000000FFF & ~0x80));
    return 1;
}

w64 mmu_pmap_set(w64 pml4, w64 va, w64 new_pte) {
    w64 pml4_idx = (va >> 39) & 0x1FF;
    w64 pdpt_idx = (va >> 30) & 0x1FF;
    w64 pd_idx   = (va >> 21) & 0x1FF;
    w64 pt_idx   = (va >> 12) & 0x1FF;
    w64 pml4e = mem64(pml4 + pml4_idx * 8);
    w64 pdpt_base = pml4e & 0xFFFFFFFFFFFFF000;
    w64 pdpte = mem64(pdpt_base + pdpt_idx * 8);
    w64 pd_base = pdpte & 0xFFFFFFFFFFFFF000;
    w64 pde_addr = pd_base + pd_idx * 8;
    w64 pde = mem64(pde_addr);
    if ((pde & 0x80) != 0) { cow_split_2m_page(pml4, va); }
    pml4e = mem64(pml4 + pml4_idx * 8);
    pdpt_base = pml4e & 0xFFFFFFFFFFFFF000;
    pdpte = mem64(pdpt_base + pdpt_idx * 8);
    pd_base = pdpte & 0xFFFFFFFFFFFFF000;
    pde_addr = pd_base + pd_idx * 8;
    pde = mem64(pde_addr);
    w64 pt_base = pde & 0xFFFFFFFFFFFFF000;
    mem64(pt_base + pt_idx * 8, new_pte);
    return 0;
}

w64 fork(w64 parent_pml4) {
    w64 child_pml4 = mmu_new_pt();
    cow_pages_free = cow_pages_free;
    w64 pdpt_c = mem64(child_pml4 + 0) & 0xFFFFFFFFFFFFF000;
    w64 pdk_c = mem64(pdpt_c + 0) & 0xFFFFFFFFFFFFF000;
    w64 pdu_c = mem64(pdpt_c + 8) & 0xFFFFFFFFFFFFF000;
    w64 pdpt_p = mem64(parent_pml4 + 0) & 0xFFFFFFFFFFFFF000;
    w64 pdk_p = mem64(pdpt_p + 0) & 0xFFFFFFFFFFFFF000;
    w64 pdu_p = mem64(pdpt_p + 8) & 0xFFFFFFFFFFFFF000;
    w64 di = 0;
    while (di < 2) {
        w64 pd_p = (di == 0) ? pdk_p : pdu_p;
        w64 pd_c = (di == 0) ? pdk_c : pdu_c;
        w64 pi = 0;
        while (pi < 512) {
            w64 pde_p = mem64(pd_p + pi * 8);
            if ((pde_p & 1) == 0) { continue; }
            mem64(pd_c + pi * 8, pde_p);
            w64 uflag = pde_p & 0x04;
            if ((pde_p & 0x80) != 0) {
                if (uflag != 0) {
                    w64 pa_2m = pde_p & 0xFFFFFFFFFFE00000;
                    w64 attr = pde_p & 0xFFF;
                    if ((attr & 0x02) != 0) {
                        attr = attr & ~0x02;
                    }
                    w64 new_pde = (pa_2m & 0xFFFFFFFFFFE00000) | attr;
                    mem64(pd_c + pi * 8, new_pde);
                    w64 si = 0;
                    while (si < 512) {
                        cow_page_dup(pa_2m + si * 4096);
                        si = si + 1;
                    }
                }
            } else {
                w64 pt_p = pde_p & 0xFFFFFFFFFFFFF000;
                w64 pt_c = cow_alloc_page();
                if (pt_c == 0) { break; }
                mem64(pd_c + pi * 8, pt_c | (pde_p & 0xFFF));
                w64 ti = 0;
                while (ti < 512) {
                    w64 pte = mem64(pt_p + ti * 8);
                    mem64(pt_c + ti * 8, pte);
                    if ((pte & 0x01) != 0 && (pte & 0x04) != 0) {
                        cow_page_dup(pte & 0xFFFFFFFFFFFFF000);
                    }
                    ti = ti + 1;
                }
            }
            pi = pi + 1;
        }
        di = di + 1;
    }
    w64 tid = 0;
    while (tid < 64) {
        if (cow_task_map[tid] == 0) { cow_task_map[tid] = child_pml4; break; }
        tid = tid + 1;
    }
    return tid;
}

@interrupt_err void pf_handler() {
    w64 cr2 = read_cr2();
    w64 pml4 = read_cr3();
    w64 pte_raw = mmu_pmap_lookup(pml4, cr2);
    w64 cr3_val = read_cr3();
    (void)cr3_val;
    if ((pte_raw & 0x01) == 0) {
        w64 rip = saved_reg(10);
        w64 err = saved_reg(9);
        kputs("[pf] not-present at ");
        kput_hex(cr2);
        kputs(" rip=");
        kput_hex(rip);
        kputs(" err=");
        kput_hex(err);
        kputs("\n");
        // 非法访问用户未映射页：杀当前进程而非整机 hlt。
        // 中断上下文做 context switch 不安全，只标记 zombie，
        // 由时钟中断 timer_irq 统一回收并调度下一个任务。
        task_exit_zombie(13);
    }
    if ((pte_raw & 0x02) != 0) { return; }
    if ((pte_raw & 0x80) != 0) {
        cow_split_2m_page(pml4, cr2 & 0xFFFFFFFFFFE00000);
        pte_raw = mmu_pmap_lookup(pml4, cr2);
    }
    w64 old_pa = pte_raw & 0xFFFFFFFFFFFFF000;
    w64 ref = page_ref_of(old_pa);
    if (ref > 1) {
        w64 new_pa = cow_alloc_page();
        if (new_pa == 0) {
            kputs("[pf] OOM at ");
            kput_hex(cr2); kputs("\n");
            // COW 页池耗尽：杀当前进程释放其页表与物理页，而非整机 hlt。
            // 中断上下文只标记 zombie，由时钟中断统一回收调度。
            task_exit_zombie(12);
        }
        w64 j = 0;
        while (j < 4096) {
            mem8(new_pa + j, mem8(old_pa + j));
            j = j + 1;
        }
        w64 new_pte = new_pa | (pte_raw & 0xFFF) | 0x02;
        mmu_pmap_set(pml4, cr2, new_pte);
        // 当前进程放弃旧共享页，引用计数减一（写时复制完成）。
        cow_free_page(old_pa);
        invlpg(cr2);
    } else {
        w64 new_pte = old_pa | (pte_raw & 0xFFF) | 0x02;
        mmu_pmap_set(pml4, cr2, new_pte);
        invlpg(cr2);
    }
}

// ============================================================
// [EXECUTIVE] Memory Manager 页表回收 / 取消映射补全
//     mmu_unmap_user：解除单个用户虚拟地址映射并刷新 TLB。
//     mmu_free_pt：回收进程用户页表，释放所有 COW 物理页引用后清零。
//     进程退出时调用 mmu_free_pt 归还其 COW 页，避免共享页泄漏。
// ============================================================
void mmu_unmap_user(w64 pml4, w64 va) {
    w64 pdpt = mem64(pml4 + 0) & 0xFFFFFFFFFFFFF000;
    if ((mem64(pdpt + 8) & 1) == 0) { return; }
    w64 pdu = mem64(pdpt + 8) & 0xFFFFFFFFFFFFF000;
    w64 idx = (va >> 21) & 0x1FF;
    w64 pde = mem64(pdu + idx * 8);
    if ((pde & 1) == 0) { return; }
    if ((pde & 0x80) != 0) {
        mem64(pdu + idx * 8, 0);
    } else {
        w64 pt = pde & 0xFFFFFFFFFFFFF000;
        w64 pti = (va >> 12) & 0x1FF;
        mem64(pt + pti * 8, 0);
    }
    invlpg(va);
}

void mmu_free_pt(w64 pml4) {
    w64 pdpt = mem64(pml4 + 0) & 0xFFFFFFFFFFFFF000;
    if ((mem64(pdpt + 8) & 1) == 0) { return; }
    w64 pdu = mem64(pdpt + 8) & 0xFFFFFFFFFFFFF000;
    w64 i = 0;
    while (i < 512) {
        w64 pde = mem64(pdu + i * 8);
        if ((pde & 1) == 0) { i = i + 1; continue; }
        if ((pde & 0x80) != 0) {
            w64 pa = pde & 0xFFFFFFFFFFE00000;
            w64 s = 0;
            while (s < 512) {
                cow_free_page(pa + s * 4096);
                s = s + 1;
            }
        } else {
            w64 pt = pde & 0xFFFFFFFFFFFFF000;
            w64 t = 0;
            while (t < 512) {
                w64 pte = mem64(pt + t * 8);
                if ((pte & 1) != 0) {
                    cow_free_page(pte & 0xFFFFFFFFFFFFF000);
                }
                t = t + 1;
            }
            // 回收 4KB 页表本身：若来自 COW 池则释放，否则 cow_free_page 内部安全忽略。
            cow_free_page(pt);
        }
        mem64(pdu + i * 8, 0);
        i = i + 1;
    }
    mem64(pdpt + 8, 0);
    mmu_zero_page(pml4);
    mmu_zero_page(pdpt);
    mmu_pt_free(pml4);
}

void cow_init() {
    w64 i = 0;
    while (i < COW_PAGES_MAX) {
        cow_page_ref[i] = 0;
        cow_page_used[i] = 0;
        i = i + 1;
    }
    cow_pages_free = COW_PAGES_MAX;
    i = 0;
    while (i < 64) { cow_task_map[i] = 0; i = i + 1; }
    serial_puts("[cow] init, pool=");
    serial_hex(cow_page_pool_base); serial_puts(" pages=");
    serial_hex(cow_pages_free); serial_crlf();
    isr(pf_handler, 0x0E);
}