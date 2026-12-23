// std/os.w — 标准库：操作系统接口（跨平台，统一由 _runtime_shim.c 实现）

@extern w32         w_plat_getpid();
@extern w32         w_plat_sleep_ms(w32 ms);
@extern wstring     w_plat_getenv(wstring name);
@extern w32         w_plat_setenv(wstring name, wstring value, w32 overwrite);
@extern w32         w_plat_unsetenv(wstring name);
@extern wvoid       w_plat_exit(w32 code);

// 返回当前进程/任务 ID
w32 pid() {
    return w_plat_getpid();
}

// 挂起当前线程/任务 N 毫秒
wvoid sleep(w32 ms) {
    w_plat_sleep_ms(ms);
}

// 以指定退出码结束进程/任务
w32 exit_code(w32 code) {
    w_plat_exit(code);
    return 0;
}

// 挂起当前线程 N 毫秒（别名 sleep）
wvoid sleep_ms(w32 ms) {
    sleep(ms);
}

// 标准输出句柄号（宿主=1，WOS=shim 内部使用）
w32 stdout_handle() {
    return 1;
}

// 读环境变量到 buf，返回字符数；不存在返回 -1
w32 env_get(wstring name, wstring buf, w32 size) {
    if (size == 0) return -1;
    wstring v = w_plat_getenv(name);
    if (v == 0) return -1;
    w32 i = 0;
    while (v[i] != 0 && i < size - 1) { buf[i] = v[i]; i = i + 1; }
    buf[i] = 0;
    return i;
}

// 设置环境变量，成功 0 失败 -1
w32 env_set(wstring name, wstring value) {
    w32 r = w_plat_setenv(name, value, 1);
    if (r != 0) return -1;
    return 0;
}

// 删除环境变量，成功 0 失败 -1
w32 env_unset(wstring name) {
    w32 r = w_plat_unsetenv(name);
    if (r != 0) return -1;
    return 0;
}

// 命令行参数（编译器注入到全局 _argc/_argv，WOS 下返回占位）
extern w32 _argc;
extern wstring _argv[16];

wstring argv0() {
    if (_argc > 0 && _argv[0] != 0) return _argv[0];
    return "wlang";
}

w32 argc() {
    return _argc;
}

wstring argv(w32 i) {
    if (i < 0 || i >= _argc || i >= 16) return 0;
    return _argv[i];
}