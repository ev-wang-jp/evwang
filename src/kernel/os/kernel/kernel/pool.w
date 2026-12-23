// ============================================================
// [KERNEL] Kernel Primitives 内核原语工具层
// ============================================================
// 1. wpool：通用整型下标分配器（Linux 对象池，纯整型下标+平行数组）
// ============================================================
w64 WP_NONE = 0xFFFFFFFFFFFFFFFF;
w64 wp_max = 32768;
w64 wp_taken[32768];
w64 wp_freelist[32768];
w64 wp_count = 0;

w64 wp_alloc() {
    w64 i = 0;
    while (i < wp_max) {
        if (wp_taken[i] == 0) {
            wp_taken[i] = 1;
            wp_count = wp_count + 1;
            return i;
        }
        i = i + 1;
    }
    return WP_NONE;
}

void wp_free(w64 i) {
    if (i >= wp_max) { return; }
    if (wp_taken[i] == 0) { return; }
    wp_taken[i] = 0;
    wp_count = wp_count - 1;
}

w64 wp_inuse(w64 i) {
    if (i >= wp_max) {
        return 0;
    }
    if (wp_taken[i] == 1) {
        return 1;
    }
    return 0;
}

w64 wp_get_count() {
    return wp_count;
}

// ============================================================
// [KERNEL] Kernel Primitives 内核原语工具层
// 2. wlist：Linux 风格环形双向链表（整型下标实现）
// ============================================================
w64 WL_NIL = 0xFFFFFFFFFFFFFFFF;
w64 WL_MISS = 0xFFFFFFFFFFFFFFF0;
w64 wl_cap = 16384;
w64 wl_next[16384];
w64 wl_prev[16384];
w64 wl_used[16384];
w64 wl_count = 0;
w64 wl_lock = 0;

w64 wl_alloc() {
    w64 i = 0;
    while (i < wl_cap) {
        if (wl_used[i] == 0) {
            wl_used[i] = 1;
            wl_next[i] = i;
            wl_prev[i] = i;
            wl_count = wl_count + 1;
            return i;
        }
        i = i + 1;
    }
    return WL_NIL;
}

void wl_free(w64 i) {
    if (i == WL_NIL) {
        return;
    }
    wl_next[i] = i;
    wl_prev[i] = i;
    wl_used[i] = 0;
    wl_count = wl_count - 1;
}

void wl_head(w64 h) {
    wl_next[h] = h;
    wl_prev[h] = h;
}

w64 wl_empty(w64 h) {
    if (wl_next[h] == h) {
        return 1;
    }
    return 0;
}

void wl_add_head(w64 h, w64 n) {
    w64 fst = wl_next[h];
    wl_next[n] = fst;
    wl_prev[n] = h;
    wl_next[h] = n;
    wl_prev[fst] = n;
}

void wl_add_tail(w64 h, w64 n) {
    w64 lst = wl_prev[h];
    wl_next[n] = h;
    wl_prev[n] = lst;
    wl_next[lst] = n;
    wl_prev[h] = n;
}

void wl_del(w64 n) {
    w64 a = wl_prev[n];
    w64 b = wl_next[n];
    wl_next[a] = b;
    wl_prev[b] = a;
    wl_next[n] = n;
    wl_prev[n] = n;
}

w64 wl_first(w64 h) {
    w64 n = wl_next[h];
    if (n == WL_NIL) {
        return h;
    }
    return n;
}

w64 wl_next_of(w64 n) {
    return wl_next[n];
}

w64 wl_prev_of(w64 n) {
    return wl_prev[n];
}