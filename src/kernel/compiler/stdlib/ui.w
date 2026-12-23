// std/ui.w — 标准库：GUI（跨平台占位）
// 非 Win32 下所有函数返回 0（空实现）。
// 跨平台桌面 GUI 后续用 webview 或 WOS 窗口系统重构。

// 当前阶段：空实现，保证 import 不报错、编译通过。

// 显示消息框
w32 msgbox(wstring text, wstring caption) {
    return 0;
}

// 错误消息框
w32 msgbox_error(wstring text, wstring caption) {
    return 0;
}

// 显示窗口
w32 show_window(wptr hWnd, w32 cmdShow) {
    (void)hWnd; (void)cmdShow;
    return 0;
}

// 修改标题
w32 set_title(wptr hWnd, wstring text) {
    (void)hWnd; (void)text;
    return 0;
}

// 读取标题
w32 get_title(wptr hWnd, wstring buf, w32 maxCount) {
    (void)hWnd; (void)buf; (void)maxCount;
    return 0;
}

// 销毁窗口
w32 destroy_window(wptr hWnd) {
    (void)hWnd;
    return 0;
}