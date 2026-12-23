// ============================================================
// [EXECUTIVE] GUI Window Manager (window manager / compositor)
//   Executive-layer window system core: single-root window tree (Z-order)
//   + full recompose redraw + mouse hit-testing + async event queue.
//   Immediate-mode drawing: app content goes straight to the framebuffer
//   client area (clipped). Structural changes trigger full recompose.
//   Build switch: gui_cfg.w defines GUI_ENABLED (server build = 0).
// ============================================================

// ---- constants ----
w64 GUI_MAX_WIN = 32;
w64 GUI_TITLE_H = 20;
w64 GUI_BORDER = 2;
w64 GUI_TITLE_MAX = 16;

// ---- colors (0x00RRGGBB) ----
w32 GUI_COL_DESK      = 0x00203040;
w32 GUI_COL_WINBG     = 0x00E8E8E8;
w32 GUI_COL_TITLE     = 0x00305070;
w32 GUI_COL_TITLE_ACT = 0x002060A0;
w32 GUI_COL_BORDER    = 0x00404040;
w32 GUI_COL_TXT       = 0x00FFFFFF;
w32 GUI_COL_TXT_DIM   = 0x00C0C0C0;

// ---- event types (must match user-side wos_gui.w) ----
w64 GUI_EV_CLICK  = 1;
w64 GUI_EV_MOVE   = 2;
w64 GUI_EV_RESIZE = 3;
w64 GUI_EV_CLOSE  = 4;
w64 GUI_EV_KEY    = 5;

// ---- draw opcodes (SYS_GUI_DRAW a1) ----
w64 GUI_OP_FILL = 0;
w64 GUI_OP_RECT = 1;
w64 GUI_OP_LINE = 2;
w64 GUI_OP_TEXT = 3;

// ---- GUI syscall numbers (48..57; kstart.w routes this range here) ----
w64 SYS_GUI_INFO = 48;
w64 SYS_GUI_WIN_CREATE = 49;
w64 SYS_GUI_WIN_DESTROY = 50;
w64 SYS_GUI_WIN_MOVE = 51;
w64 SYS_GUI_WIN_RESIZE = 52;
w64 SYS_GUI_WIN_RAISE = 53;
w64 SYS_GUI_WIN_SETTITLE = 54;
w64 SYS_GUI_DRAW = 55;
w64 SYS_GUI_POLL = 56;
w64 SYS_GUI_EVPOP = 57;

// ---- window slots (parallel arrays; W has no struct) ----
w64 gw_used[32];
w64 gw_x[32];
w64 gw_y[32];
w64 gw_w[32];
w64 gw_h[32];
w64 gw_owner[32];
w64 gw_tlen[32];
w8  gw_title[512];

// ---- Z-order (gw_z[0] bottom ... gw_z[gw_zcnt-1] top) ----
w64 gw_z[32];
w64 gw_zcnt = 0;
w64 gw_active = 0;
w64 gw_drag = 0;
w64 gw_drag_dx = 0;
w64 gw_drag_dy = 0;

// ---- event queue (ring) ----
w64 gui_ev[256];
w64 gui_ev_head = 0;
w64 gui_ev_tail = 0;
w64 gui_ev_cnt = 0;

// ---- previous mouse state (edge detect) ----
w64 gui_prev_btn = 0;
w64 gui_prev_x = 0;
w64 gui_prev_y = 0;

w64 gui_ready = 0;

// ---- availability ----
w64 gui_on() {
    if (GUI_ENABLED == 0) { return 0; }
    if (fb_enabled == 0) { return 0; }
    return 1;
}

// client-area geometry (relative to window top-left)
w64 gui_cx(w64 s) { return gw_x[s] + GUI_BORDER; }
w64 gui_cy(w64 s) { return gw_y[s] + GUI_TITLE_H; }
w64 gui_cw(w64 s) { return gw_w[s] - GUI_BORDER * 2; }
w64 gui_ch(w64 s) { return gw_h[s] - GUI_TITLE_H - GUI_BORDER; }

// Z-order index of slot, or -1
w64 gui_zpos(w64 s) {
    w64 i = 0;
    while (i < gw_zcnt) {
        if (gw_z[i] == s) { return i; }
        i = i + 1;
    }
    return 0 - 1;
}

void gui_zremove(w64 s) {
    w64 p = gui_zpos(s);
    if (p < 0) { return; }
    w64 i = p;
    while (i + 1 < gw_zcnt) {
        gw_z[i] = gw_z[i + 1];
        i = i + 1;
    }
    gw_zcnt = gw_zcnt - 1;
}

void gui_ztop(w64 s) {
    gui_zremove(s);
    gw_z[gw_zcnt] = s;
    gw_zcnt = gw_zcnt + 1;
    gw_active = s;
}

// hit-test: topmost slot containing (x,y), or -1
w64 gui_hit(w64 x, w64 y) {
    w64 i = gw_zcnt - 1;
    while (i >= 0) {
        w64 s = gw_z[i];
        if (x >= gw_x[s] && x < gw_x[s] + gw_w[s] &&
            y >= gw_y[s] && y < gw_y[s] + gw_h[s]) {
            return s;
        }
        i = i - 1;
    }
    return 0 - 1;
}

// pixel in client area
w64 gui_pp(w64 s, w64 ax, w64 ay) {
    if (ax >= gui_cx(s) && ax < gui_cx(s) + gui_cw(s) &&
        ay >= gui_cy(s) && ay < gui_cy(s) + gui_ch(s)) {
        return 1;
    }
    return 0;
}

// read user-side u32 little-endian with range check
w64 gui_rd32(w64 va) {
    if (user_va_ok(va) == 0) { return 0; }
    if (user_va_ok(va + 3) == 0) { return 0; }
    return mem32(va);
}

// ---- decorations ----
void gui_decor(w64 s) {
    w32 tcol = GUI_COL_TITLE;
    if (s == gw_active) { tcol = GUI_COL_TITLE_ACT; }
    fb_draw_rect(gw_x[s], gw_y[s], gw_w[s], gw_h[s], GUI_COL_BORDER);
    fb_fill_rect(gw_x[s] + GUI_BORDER, gw_y[s] + GUI_BORDER,
                 gw_w[s] - GUI_BORDER * 2, GUI_TITLE_H - GUI_BORDER, tcol);
    w64 ty = gw_y[s] + (GUI_TITLE_H - fb_font_h) / 2;
    w64 tx = gw_x[s] + GUI_BORDER + 4;
    w64 i = 0;
    while (i < gw_tlen[s]) {
        fb_putchar_at(tx + i * fb_font_w, ty, gw_title[s * 16 + i], GUI_COL_TXT, tcol);
        i = i + 1;
    }
}

// full recompose
void gui_compose() {
    fb_fill_rect(0, 0, fb_width, fb_height, GUI_COL_DESK);
    w64 i = 0;
    while (i < gw_zcnt) {
        w64 s = gw_z[i];
        gui_decor(s);
        fb_fill_rect(gui_cx(s), gui_cy(s), gui_cw(s), gui_ch(s), GUI_COL_WINBG);
        i = i + 1;
    }
}

// ---- content drawing (client-relative, clipped) ----
w64 gui_fill(w64 s, w64 x, w64 y, w64 w, w64 h, w32 col) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    w64 ax = gui_cx(s) + x;
    w64 ay = gui_cy(s) + y;
    w64 ax1 = ax + w;
    w64 ay1 = ay + h;
    w64 cxx = gui_cx(s);
    w64 cyy = gui_cy(s);
    w64 cx1 = cxx + gui_cw(s);
    w64 cy1 = cyy + gui_ch(s);
    if (ax < cxx) { ax = cxx; }
    if (ay < cyy) { ay = cyy; }
    if (ax1 > cx1) { ax1 = cx1; }
    if (ay1 > cy1) { ay1 = cy1; }
    if (ax1 > ax && ay1 > ay) {
        fb_fill_rect(ax, ay, ax1 - ax, ay1 - ay, col);
    }
    return ERR_NONE;
}

w64 gui_line(w64 s, w64 x0, w64 y0, w64 x1, w64 y1, w32 col) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    w64 ax0 = gui_cx(s) + x0;
    w64 ay0 = gui_cy(s) + y0;
    w64 ax1 = gui_cx(s) + x1;
    w64 ay1 = gui_cy(s) + y1;
    w64 dx = ax1 - ax0;
    w64 dy = ay1 - ay0;
    w64 sx = 1;
    w64 sy = 1;
    if (dx < 0) { dx = 0 - dx; sx = 0 - 1; }
    if (dy < 0) { dy = 0 - dy; sy = 0 - 1; }
    w64 err = dx - dy;
    while (1) {
        if (gui_pp(s, ax0, ay0) != 0) { fb_putpixel(ax0, ay0, col); }
        if (ax0 == ax1 && ay0 == ay1) { break; }
        w64 e2 = err * 2;
        if (e2 > (0 - dy)) { err = err - dy; ax0 = ax0 + sx; }
        if (e2 < dx) { err = err + dx; ay0 = ay0 + sy; }
    }
    return ERR_NONE;
}

w64 gui_rect(w64 s, w64 x, w64 y, w64 w, w64 h, w32 col) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    if (w < 1 || h < 1) { return ERR_NONE; }
    gui_line(s, x, y, x + w - 1, y, col);
    gui_line(s, x, y + h - 1, x + w - 1, y + h - 1, col);
    gui_line(s, x, y, x, y + h - 1, col);
    gui_line(s, x + w - 1, y, x + w - 1, y + h - 1, col);
    return ERR_NONE;
}

w64 gui_text(w64 s, w64 x, w64 y, wstring t, w32 col) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    w64 i = 0;
    while (t[i] != 0) {
        w64 ax = gui_cx(s) + x + i * fb_font_w;
        w64 ay = gui_cy(s) + y;
        if (ax >= gui_cx(s) && ax + fb_font_w <= gui_cx(s) + gui_cw(s) &&
            ay >= gui_cy(s) && ay + fb_font_h <= gui_cy(s) + gui_ch(s)) {
            fb_putchar_at(ax, ay, t[i], col, GUI_COL_WINBG);
        }
        i = i + 1;
    }
    return ERR_NONE;
}

// ---- window lifecycle ----
w64 gui_win_create(w64 x, w64 y, w64 w, w64 h, wstring title, w64 pid) {
    if (gui_on() == 0) { return ERR_INVAL; }
    w64 s = 0;
    while (s < GUI_MAX_WIN) {
        if (gw_used[s] == 0) { break; }
        s = s + 1;
    }
    if (s >= GUI_MAX_WIN) { return ERR_INVAL; }
    if (w < 48) { w = 48; }
    if (h < 32) { h = 32; }
    if (w > fb_width) { w = fb_width; }
    if (h > fb_height) { h = fb_height; }
    if (x < 0) { x = 0; }
    if (y < 0) { y = 0; }
    if (x + w > fb_width) { x = fb_width - w; }
    if (y + h > fb_height) { y = fb_height - h; }
    gw_used[s] = 1;
    gw_x[s] = x;
    gw_y[s] = y;
    gw_w[s] = w;
    gw_h[s] = h;
    gw_owner[s] = pid;
    w64 i = 0;
    while (i < GUI_TITLE_MAX - 1 && title[i] != 0) {
        gw_title[s * 16 + i] = title[i];
        i = i + 1;
    }
    gw_title[s * 16 + i] = 0;
    gw_tlen[s] = i;
    gui_ztop(s);
    gui_compose();
    return s;
}

w64 gui_win_destroy(w64 s) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    gui_zremove(s);
    gw_used[s] = 0;
    if (gw_active == s) {
        if (gw_zcnt > 0) { gw_active = gw_z[gw_zcnt - 1]; }
        else { gw_active = 0 - 1; }
    }
    if (gw_drag == s) { gw_drag = 0 - 1; }
    gui_compose();
    return ERR_NONE;
}

w64 gui_win_move(w64 s, w64 x, w64 y) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    // 边界防护：坐标钳位到帧缓冲内，防止后续 gui_compose 越界写帧缓冲。
    if (x < 0) { x = 0; }
    if (y < 0) { y = 0; }
    if (x + gw_w[s] > fb_width) { x = fb_width - gw_w[s]; }
    if (y + gw_h[s] > fb_height) { y = fb_height - gw_h[s]; }
    gw_x[s] = x;
    gw_y[s] = y;
    gui_compose();
    return ERR_NONE;
}

w64 gui_win_resize(w64 s, w64 w, w64 h) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    if (w < 48) { w = 48; }
    if (h < 32) { h = 32; }
    if (w > fb_width) { w = fb_width; }
    if (h > fb_height) { h = fb_height; }
    gw_w[s] = w;
    gw_h[s] = h;
    // 边界防护：放大后重新钳位窗口左上角，防止 x+w / y+h 越出帧缓冲。
    if (gw_x[s] < 0) { gw_x[s] = 0; }
    if (gw_y[s] < 0) { gw_y[s] = 0; }
    if (gw_x[s] + w > fb_width) { gw_x[s] = fb_width - w; }
    if (gw_y[s] + h > fb_height) { gw_y[s] = fb_height - h; }
    gui_compose();
    return ERR_NONE;
}

w64 gui_win_raise(w64 s) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    gui_ztop(s);
    gui_compose();
    return ERR_NONE;
}

w64 gui_win_set_title(w64 s, wstring title) {
    if (s < 0 || s >= GUI_MAX_WIN || gw_used[s] == 0) { return ERR_INVAL; }
    w64 i = 0;
    while (i < GUI_TITLE_MAX - 1 && title[i] != 0) {
        gw_title[s * 16 + i] = title[i];
        i = i + 1;
    }
    gw_title[s * 16 + i] = 0;
    gw_tlen[s] = i;
    gui_decor(s);
    return ERR_NONE;
}

// ---- event queue (ring) ----
w64 gui_ev_pack(w64 type, w64 slot, w64 x, w64 y, w64 extra) {
    return type | (slot << 8) | (x << 16) | (y << 32) | (extra << 48);
}

void gui_ev_push(w64 ev) {
    if (gui_ev_cnt >= 256) { return; }
    gui_ev[gui_ev_tail] = ev;
    gui_ev_tail = gui_ev_tail + 1;
    if (gui_ev_tail >= 256) { gui_ev_tail = 0; }
    gui_ev_cnt = gui_ev_cnt + 1;
}

w64 gui_ev_pop() {
    if (gui_ev_cnt == 0) { return 0; }
    w64 ev = gui_ev[gui_ev_head];
    gui_ev_head = gui_ev_head + 1;
    if (gui_ev_head >= 256) { gui_ev_head = 0; }
    gui_ev_cnt = gui_ev_cnt - 1;
    return ev;
}

w64 gui_ev_has() {
    if (gui_ev_cnt > 0) { return 1; }
    return 0;
}

// ---- mouse pump (called from kmain idle loop) ----
void gui_pump() {
    if (gui_ready == 0) { return; }
    if (mouse_has_event() == 0) { return; }
    w64 mx = mouse_get_x();
    w64 my = mouse_get_y();
    w64 mb = mouse_get_btn();
    mouse_clear_event();

    w64 pressed = 0;
    w64 released = 0;
    if ((mb & 1) != 0 && (gui_prev_btn & 1) == 0) { pressed = 1; }
    if ((mb & 1) == 0 && (gui_prev_btn & 1) != 0) { released = 1; }

    if (pressed != 0) {
        w64 s = gui_hit(mx, my);
        if (s >= 0) {
            if (my < gw_y[s] + GUI_TITLE_H) {
                gw_drag = s;
                gw_drag_dx = mx - gw_x[s];
                gw_drag_dy = my - gw_y[s];
                gui_win_raise(s);
            } else {
                gui_win_raise(s);
                gui_ev_push(gui_ev_pack(GUI_EV_CLICK, s,
                                         mx - gui_cx(s), my - gui_cy(s), mb & 0x07));
            }
        }
    } else if (gw_drag >= 0 && (mx != gui_prev_x || my != gui_prev_y)) {
        w64 nx = mx - gw_drag_dx;
        w64 ny = my - gw_drag_dy;
        if (nx < 0) { nx = 0; }
        if (ny < 0) { ny = 0; }
        if (nx + gw_w[gw_drag] > fb_width) { nx = fb_width - gw_w[gw_drag]; }
        if (ny + gw_h[gw_drag] > fb_height) { ny = fb_height - gw_h[gw_drag]; }
        gw_x[gw_drag] = nx;
        gw_y[gw_drag] = ny;
        gui_compose();
    }

    if (released != 0 && gw_drag >= 0) {
        gui_ev_push(gui_ev_pack(GUI_EV_MOVE, gw_drag, gw_x[gw_drag], gw_y[gw_drag], 0));
        gw_drag = 0 - 1;
    }

    gui_prev_btn = mb;
    gui_prev_x = mx;
    gui_prev_y = my;
}

// ---- init ----
void gui_init() {
    if (GUI_ENABLED == 0) {
        serial_puts("[gui] disabled by build switch\n");
        return;
    }
    if (fb_enabled == 0) {
        serial_puts("[gui] framebuffer unavailable, GUI disabled\n");
        return;
    }
    w64 i = 0;
    while (i < GUI_MAX_WIN) {
        gw_used[i] = 0;
        gw_x[i] = 0;
        gw_y[i] = 0;
        gw_w[i] = 0;
        gw_h[i] = 0;
        gw_owner[i] = 0;
        gw_tlen[i] = 0;
        i = i + 1;
    }
    gw_zcnt = 0;
    gw_active = 0 - 1;
    gw_drag = 0 - 1;
    gui_ev_head = 0;
    gui_ev_tail = 0;
    gui_ev_cnt = 0;
    gui_prev_btn = 0;
    gui_prev_x = 0;
    gui_prev_y = 0;
    gui_ready = 1;
    fb_fill_rect(0, 0, fb_width, fb_height, GUI_COL_DESK);
    serial_puts("[gui] window manager online (");
    serial_hex(fb_width);
    serial_puts("x");
    serial_hex(fb_height);
    serial_puts(")\n");
}

// ---- draw syscall helper ----
w64 gui_draw_sys(w64 slot, w64 op, w64 p) {
    if (op == GUI_OP_FILL) {
        w64 fill_x = gui_rd32(p);
        w64 fill_y = gui_rd32(p + 4);
        w64 fill_w = gui_rd32(p + 8);
        w64 fill_h = gui_rd32(p + 12);
        w32 fill_c = gui_rd32(p + 16);
        return gui_fill(slot, fill_x, fill_y, fill_w, fill_h, fill_c);
    }
    if (op == GUI_OP_RECT) {
        w64 rect_x = gui_rd32(p);
        w64 rect_y = gui_rd32(p + 4);
        w64 rect_w = gui_rd32(p + 8);
        w64 rect_h = gui_rd32(p + 12);
        w32 rect_c = gui_rd32(p + 16);
        return gui_rect(slot, rect_x, rect_y, rect_w, rect_h, rect_c);
    }
    if (op == GUI_OP_LINE) {
        w64 ln_x0 = gui_rd32(p);
        w64 ln_y0 = gui_rd32(p + 4);
        w64 ln_x1 = gui_rd32(p + 8);
        w64 ln_y1 = gui_rd32(p + 12);
        w32 ln_c = gui_rd32(p + 16);
        return gui_line(slot, ln_x0, ln_y0, ln_x1, ln_y1, ln_c);
    }
    if (op == GUI_OP_TEXT) {
        w64 txt_x = gui_rd32(p);
        w64 txt_y = gui_rd32(p + 4);
        w32 txt_c = gui_rd32(p + 8);
        cfg_user_str(p + 12, cfg_scratch_val, 128);
        return gui_text(slot, txt_x, txt_y, cfg_scratch_val, txt_c);
    }
    return ERR_INVAL;
}

// ---- syscall dispatch (called from kstart.w wos_sys_isr) ----
w64 gui_dispatch(w64 nr, w64 a0, w64 a1, w64 a2) {
    if (nr == SYS_GUI_INFO) {
        if (a0 == 0) { return fb_width; }
        if (a0 == 1) { return fb_height; }
        if (a0 == 2) { return gui_on(); }
        return ERR_INVAL;
    }
    if (gui_on() == 0) { return ERR_INVAL; }
    if (nr == SYS_GUI_WIN_CREATE) {
        cfg_user_str(a2, cfg_scratch_val, 128);
        w64 wc_x = a0 & 0xFFFF;
        w64 wc_y = (a0 >> 16) & 0xFFFF;
        w64 wc_w = a1 & 0xFFFF;
        w64 wc_h = (a1 >> 16) & 0xFFFF;
        return gui_win_create(wc_x, wc_y, wc_w, wc_h, cfg_scratch_val, current_tid);
    }
    if (nr == SYS_GUI_WIN_DESTROY) {
        return gui_win_destroy(a0);
    }
    if (nr == SYS_GUI_WIN_MOVE) {
        w64 wm_x = a1 & 0xFFFF;
        w64 wm_y = (a1 >> 16) & 0xFFFF;
        return gui_win_move(a0, wm_x, wm_y);
    }
    if (nr == SYS_GUI_WIN_RESIZE) {
        w64 wr_w = a1 & 0xFFFF;
        w64 wr_h = (a1 >> 16) & 0xFFFF;
        return gui_win_resize(a0, wr_w, wr_h);
    }
    if (nr == SYS_GUI_WIN_RAISE) {
        return gui_win_raise(a0);
    }
    if (nr == SYS_GUI_WIN_SETTITLE) {
        cfg_user_str(a1, cfg_scratch_val, 128);
        return gui_win_set_title(a0, cfg_scratch_val);
    }
    if (nr == SYS_GUI_DRAW) {
        return gui_draw_sys(a0, a1, a2);
    }
    if (nr == SYS_GUI_POLL) {
        return gui_ev_has();
    }
    if (nr == SYS_GUI_EVPOP) {
        return gui_ev_pop();
    }
    return ERR_INVAL;
}