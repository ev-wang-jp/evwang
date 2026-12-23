// std/wos_gui.w — 标准库：GUI 窗口系统用户态高层封装
// 所有调用统一经系统调用门 std/w.w，本库只提供更友好的高层 API 与
// 绘制命令缓冲打包。桌面版有效；服务器版（GUI_ENABLED=0）下 gui_on() 返回 0，
// 除 SYS_GUI_INFO 外其余调用返回 ERR_INVAL(=6)。
import std.w;

// ---- 事件类型（与内核 exec/gui.w 对齐）----
w64 GUI_EV_CLICK  = 1;
w64 GUI_EV_MOVE   = 2;
w64 GUI_EV_RESIZE = 3;
w64 GUI_EV_CLOSE  = 4;
w64 GUI_EV_KEY    = 5;

// ---- 绘制操作码（SYS_GUI_DRAW a1）----
w64 GUI_OP_FILL = 0;
w64 GUI_OP_RECT = 1;
w64 GUI_OP_LINE = 2;
w64 GUI_OP_TEXT = 3;

// ---- 窗口数上限（与内核 GUI_MAX_WIN 对齐）----
w64 GUI_MAX_WIN = 32;

// ---- 屏幕信息 / 可用性 ----
w64 gui_screen_w() { return w_gui_info(0); }
w64 gui_screen_h() { return w_gui_info(1); }
w64 gui_available() { return w_gui_info(2); }

// ---- 窗口管理 ----
w64 gui_win_create(w64 x, w64 y, w64 w, w64 h, wstring title) {
    return w_gui_win_create(x, y, w, h, title);
}
w64 gui_win_destroy(w64 slot) { return w_gui_win_destroy(slot); }
w64 gui_win_move(w64 slot, w64 x, w64 y) { return w_gui_win_move(slot, x, y); }
w64 gui_win_resize(w64 slot, w64 w, w64 h) { return w_gui_win_resize(slot, w, h); }
w64 gui_win_raise(w64 slot) { return w_gui_win_raise(slot); }
w64 gui_win_set_title(w64 slot, wstring title) { return w_gui_win_set_title(slot, title); }

// ---- 绘制命令缓冲打包（小端 u32）----
wvoid gui_pack32(w8 buf[160], w64 off, w64 v) {
    buf[off]     = w8(v & 0xFF);
    buf[off + 1] = w8((v >> 8) & 0xFF);
    buf[off + 2] = w8((v >> 16) & 0xFF);
    buf[off + 3] = w8((v >> 24) & 0xFF);
}

// ---- 便捷绘制（填充 / 边框 / 直线 / 文本）----
w64 gui_fill(w64 slot, w64 x, w64 y, w64 w, w64 h, w64 color) {
    w8 buf[160];
    gui_pack32(buf, 0, x);
    gui_pack32(buf, 4, y);
    gui_pack32(buf, 8, w);
    gui_pack32(buf, 12, h);
    gui_pack32(buf, 16, color);
    return w_gui_draw(slot, GUI_OP_FILL, buf);
}

w64 gui_rect(w64 slot, w64 x, w64 y, w64 w, w64 h, w64 color) {
    w8 buf[160];
    gui_pack32(buf, 0, x);
    gui_pack32(buf, 4, y);
    gui_pack32(buf, 8, w);
    gui_pack32(buf, 12, h);
    gui_pack32(buf, 16, color);
    return w_gui_draw(slot, GUI_OP_RECT, buf);
}

w64 gui_line(w64 slot, w64 x0, w64 y0, w64 x1, w64 y1, w64 color) {
    w8 buf[160];
    gui_pack32(buf, 0, x0);
    gui_pack32(buf, 4, y0);
    gui_pack32(buf, 8, x1);
    gui_pack32(buf, 12, y1);
    gui_pack32(buf, 16, color);
    return w_gui_draw(slot, GUI_OP_LINE, buf);
}

w64 gui_text(w64 slot, w64 x, w64 y, w64 color, wstring s) {
    w8 buf[160];
    gui_pack32(buf, 0, x);
    gui_pack32(buf, 4, y);
    gui_pack32(buf, 8, color);
    w64 i = 0;
    while (s[i] != 0 && i < 127) {
        buf[12 + i] = s[i];
        i = i + 1;
    }
    buf[12 + i] = 0;
    return w_gui_draw(slot, GUI_OP_TEXT, buf);
}

// ---- 事件队列 ----
w64 gui_ev_has() { return w_gui_poll(); }
w64 gui_ev_pop() { return w_gui_ev_pop(); }

// ---- 事件解包（与内核 gui_ev_pack 对齐）----
// ev = type | (slot<<8) | (x<<16) | (y<<32) | (extra<<48)
w64 gui_ev_type(w64 ev) { return ev & 0xFF; }
w64 gui_ev_slot(w64 ev) { return (ev >> 8) & 0xFF; }
w64 gui_ev_x(w64 ev) { return (ev >> 16) & 0xFFFF; }
w64 gui_ev_y(w64 ev) { return (ev >> 32) & 0xFFFF; }
w64 gui_ev_btn(w64 ev) { return (ev >> 48) & 0xFFFF; }