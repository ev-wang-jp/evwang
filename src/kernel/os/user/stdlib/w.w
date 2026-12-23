// std/w.w — 系统调用门（Syscall Gate，概念等价 Windows ntdll）
//
// 用户层与内核之间的唯一入口：统一暴露所有内核系统调用。
// 用户代码不直接 int 0x80，而是经本门的 w_* 薄封装进入内核。
//
//   用户进程 ──► wos.w（高层库，等价 Win32 / kernel32）
//                     │
//                     ▼
//               w.w（系统调用门）
//                     │  int 0x80
//                     ▼
//               内核 kstart.w 分发 SYS_*
//
// 只在 WOS 内核用户态（-platform native + -app）生效；
// 宿主模式下 wos_sys 内建被编译器降级为空 stub。

// ---- 系统调用号（与内核 kstart.w SYS_* 严格一致）----
w64 SYS_EXIT = 0;
w64 SYS_PRINT = 1;
w64 SYS_READ = 2;
w64 SYS_CFG_GET = 3;
w64 SYS_CFG_SET = 4;
w64 SYS_SLEEP = 5;
w64 SYS_DB_CREATE = 6;
w64 SYS_DB_INSERT = 7;
w64 SYS_DB_SELECT = 8;
w64 SYS_DB_DELETE = 9;
w64 SYS_OPEN = 12;
w64 SYS_CLOSE = 13;
w64 SYS_FREAD = 14;
w64 SYS_FWRITE = 15;
w64 SYS_LSEEK = 16;
w64 SYS_CREATE = 17;
w64 SYS_UNLINK = 18;
w64 SYS_READDIR = 19;
w64 SYS_FSTAT = 20;
w64 SYS_STAT = 21;
w64 SYS_STAT_TYPE = 22;
w64 SYS_TRUNCATE = 23;
w64 SYS_RENAME = 24;
// ---- 网络 ----
w64 SYS_SOCKET = 25;
w64 SYS_BIND = 26;
w64 SYS_LISTEN = 27;
w64 SYS_ACCEPT = 28;
w64 SYS_CONNECT = 29;
w64 SYS_SEND = 30;
w64 SYS_RECV = 31;
w64 SYS_SCLOSE = 32;
// ---- 进程 / 内存 ----
w64 SYS_SPAWN = 33;
w64 SYS_WAIT = 34;
w64 SYS_WAITPID = 35;
w64 SYS_KILL = 36;
w64 SYS_YIELD = 37;
w64 SYS_GETPID = 38;
// ---- IPC 消息队列 ----
w64 SYS_MQ_OPEN = 39;
w64 SYS_MQ_SEND = 40;
w64 SYS_MQ_RECV = 41;
w64 SYS_MQ_COUNT = 42;
// ---- 代理（正向 / 反向）----
w64 SYS_PROXY_START = 43;
w64 SYS_PROXY_STOP = 44;
w64 SYS_PROXY_STAT = 45;
// ---- 信号（POSIX 子集）----
w64 SYS_SIGNAL = 46;
w64 SYS_SIGRETURN = 47;
// ---- GUI window system (48..57, routed to exec.gui_dispatch) ----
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

// ---- 信号常量（与内核 sched.w / proc.w 对齐）----
w64 SIG_DFL = 0;    // 默认动作（SIGKILL/终止等）
w64 SIG_IGN = 1;    // 忽略
w64 SIGHUP = 1;     // 终端挂起
w64 SIGINT = 2;     // 中断
w64 SIGQUIT = 3;    // 退出
w64 SIGKILL = 9;    // 强杀（不可捕获/忽略）
w64 SIGUSR1 = 10;   // 用户自定义 1
w64 SIGUSR2 = 12;   // 用户自定义 2
w64 SIGTERM = 15;   // 终止

// 编译器内建：wos_sys(nr, a0, a1, a2) -> 设寄存器 + int 0x80，结果返 rax。
// 宿主模式下编译器自动降级为空 stub。
w64 wos_sys(w64 op, w64 arg1, w64 arg2, w64 arg3);

// ---- 系统调用门统一入口 ----
w64 w_syscall(w64 op, w64 a0, w64 a1, w64 a2) {
    return wos_sys(op, a0, a1, a2);
}

// ============================================================
// w_* 薄封装：每个内核系统调用对应一个门函数
// ============================================================
wvoid w_exit() { w_syscall(SYS_EXIT, 0, 0, 0); }
wvoid w_print(wstring s, w64 len) { w_syscall(SYS_PRINT, w64(s), len, 0); }
w64 w_read(w8 buf[256], w64 max) { return w_syscall(SYS_READ, w64(buf), max, 0); }
w64 w_cfg_get(wstring k, w8 b[256], w64 cap) { return w_syscall(SYS_CFG_GET, w64(k), w64(b), cap); }
w64 w_cfg_set(wstring k, wstring v) { return w_syscall(SYS_CFG_SET, w64(k), w64(v), 0); }
wvoid w_sleep(w64 ms) { w_syscall(SYS_SLEEP, ms, 0, 0); }
w64 w_db_create(wstring n, wstring c) { return w_syscall(SYS_DB_CREATE, w64(n), w64(c), 0); }
w64 w_db_insert(wstring n, wstring r) { return w_syscall(SYS_DB_INSERT, w64(n), w64(r), 0); }
w64 w_db_select(wstring n, w8 b[1024], w64 cap) { return w_syscall(SYS_DB_SELECT, w64(n), w64(b), cap); }
w64 w_db_delete(wstring n) { return w_syscall(SYS_DB_DELETE, w64(n), 0, 0); }
w64 w_open(wstring p, w64 f) { return w_syscall(SYS_OPEN, w64(p), f, 0); }
w64 w_close(w64 fd) { return w_syscall(SYS_CLOSE, fd, 0, 0); }
w64 w_fread(w64 fd, w8 b[4096], w64 c) { return w_syscall(SYS_FREAD, fd, w64(b), c); }
w64 w_fwrite(w64 fd, wstring b, w64 c) { return w_syscall(SYS_FWRITE, fd, w64(b), c); }
w64 w_lseek(w64 fd, w64 off, w64 w) { return w_syscall(SYS_LSEEK, fd, off, w); }
w64 w_create(wstring p, w64 t) { return w_syscall(SYS_CREATE, w64(p), t, 0); }
w64 w_unlink(wstring p) { return w_syscall(SYS_UNLINK, w64(p), 0, 0); }
w64 w_readdir(w64 fd, w64 kth, w8 b[64]) { return w_syscall(SYS_READDIR, fd, kth, w64(b)); }
w64 w_fstat(w64 fd) { return w_syscall(SYS_FSTAT, fd, 0, 0); }
w64 w_stat(wstring p) { return w_syscall(SYS_STAT, w64(p), 0, 0); }
w64 w_stat_type() { return w_syscall(SYS_STAT_TYPE, 0, 0, 0); }
w64 w_truncate(w64 fd, w64 n) { return w_syscall(SYS_TRUNCATE, fd, n, 0); }
w64 w_rename(wstring o, wstring n) { return w_syscall(SYS_RENAME, w64(o), w64(n), 0); }
w64 w_socket(w64 t, w64 p) { return w_syscall(SYS_SOCKET, t, p, 0); }
w64 w_bind(w64 fd, w64 port) { return w_syscall(SYS_BIND, fd, port, 0); }
w64 w_listen(w64 fd, w64 port) { return w_syscall(SYS_LISTEN, fd, port, 0); }
w64 w_accept(w64 fd) { return w_syscall(SYS_ACCEPT, fd, 0, 0); }
w64 w_connect(w64 fd, w64 ip, w64 port) { return w_syscall(SYS_CONNECT, fd, ip, port); }
w64 w_send(w64 fd, wstring b, w64 l) { return w_syscall(SYS_SEND, fd, w64(b), l); }
w64 w_recv(w64 fd, w8 b[2048], w64 m) { return w_syscall(SYS_RECV, fd, w64(b), m); }
w64 w_sclose(w64 fd) { return w_syscall(SYS_SCLOSE, fd, 0, 0); }
// 进程分类（与内核 exec/proc.w 对齐）
w64 PROC_FRONT_TUI = 0;   // 前端 · 无 GUI
w64 PROC_SERVICE = 2;     // 服务进程（后台常驻）

// 拉起进程：默认前端无 GUI；w_spawn_svc 拉起服务进程。
w64 w_spawn(wstring a) { return w_syscall(SYS_SPAWN, w64(a), PROC_FRONT_TUI, 0); }
w64 w_spawn_svc(wstring a) { return w_syscall(SYS_SPAWN, w64(a), PROC_SERVICE, 0); }
w64 w_wait() { return w_syscall(SYS_WAIT, 0, 0, 0); }
w64 w_waitpid(w64 t) { return w_syscall(SYS_WAITPID, t, 0, 0); }
w64 w_kill(w64 t, w64 sig) { return w_syscall(SYS_KILL, t, sig, 0); }
w64 w_signal(w64 sig, w64 handler) { return w_syscall(SYS_SIGNAL, sig, handler, 0); }
wvoid w_sigreturn() { w_syscall(SYS_SIGRETURN, 0, 0, 0); }
wvoid w_yield() { w_syscall(SYS_YIELD, 0, 0, 0); }
w64 w_getpid() { return w_syscall(SYS_GETPID, 0, 0, 0); }
w64 w_mq_open() { return w_syscall(SYS_MQ_OPEN, 0, 0, 0); }
w64 w_mq_send(w64 q, wstring m) { return w_syscall(SYS_MQ_SEND, q, w64(m), 0); }
w64 w_mq_recv(w64 q, w8 b[128], w64 cap) { return w_syscall(SYS_MQ_RECV, q, w64(b), cap); }
w64 w_mq_count(w64 q) { return w_syscall(SYS_MQ_COUNT, q, 0, 0); }
// 代理：target_ip 与 target_port 打包进 a2（(ip<<16)|port），由内核解包。
w64 w_proxy_start(w64 type, w64 listen_port, w64 target_ip, w64 target_port) {
    return w_syscall(SYS_PROXY_START, type, listen_port, (target_ip << 16) | target_port);
}
w64 w_proxy_stop(w64 id) { return w_syscall(SYS_PROXY_STOP, id, 0, 0); }
w64 w_proxy_stat(w64 id) { return w_syscall(SYS_PROXY_STAT, id, 0, 0); }
// ---- GUI window system ----
w64 w_gui_info(w64 which) { return w_syscall(SYS_GUI_INFO, which, 0, 0); }
w64 w_gui_win_create(w64 x, w64 y, w64 w, w64 h, wstring title) {
    return w_syscall(SYS_GUI_WIN_CREATE, (x & 0xFFFF) | ((y & 0xFFFF) << 16), (w & 0xFFFF) | ((h & 0xFFFF) << 16), w64(title));
}
w64 w_gui_win_destroy(w64 slot) { return w_syscall(SYS_GUI_WIN_DESTROY, slot, 0, 0); }
w64 w_gui_win_move(w64 slot, w64 x, w64 y) { return w_syscall(SYS_GUI_WIN_MOVE, slot, (x & 0xFFFF) | ((y & 0xFFFF) << 16), 0); }
w64 w_gui_win_resize(w64 slot, w64 w, w64 h) { return w_syscall(SYS_GUI_WIN_RESIZE, slot, (w & 0xFFFF) | ((h & 0xFFFF) << 16), 0); }
w64 w_gui_win_raise(w64 slot) { return w_syscall(SYS_GUI_WIN_RAISE, slot, 0, 0); }
w64 w_gui_win_set_title(w64 slot, wstring title) { return w_syscall(SYS_GUI_WIN_SETTITLE, slot, w64(title), 0); }
w64 w_gui_draw(w64 slot, w64 op, w8 buf[160]) { return w_syscall(SYS_GUI_DRAW, slot, op, w64(buf)); }
w64 w_gui_poll() { return w_syscall(SYS_GUI_POLL, 0, 0, 0); }
w64 w_gui_ev_pop() { return w_syscall(SYS_GUI_EVPOP, 0, 0, 0); }