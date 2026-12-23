// src/kernel/os/user/init.w -- WOS 系统启动的第一个用户态进程（PID 1）
//
// 进程分类：服务进程（PROC_SERVICE，作为系统根进程常驻）。
// 编译（由构建脚本产出 WOSA 映像，开机由进程管理器 app_launch 启动）：
//     wlang init.w -app -o init.wosa
//
// 职责：作为用户态根进程，负责拉起其他进程（网络服务 wnet、前端 shell 等），
//       并回收退出的子进程僵尸，保持系统常驻。
//       其他前台/服务进程统一由 init 拉起，不再由内核直接启动。
import std.wos;

// ---- 输出辅助（用户态无内核 sh_puts，自行实现） ----
wvoid init_puts(wstring s) {
    w64 n = 0;
    while (s[n] != 0) { n = n + 1; }
    wos_priw_len(s, n);
}

// 十进制数输出（非负整数）
wvoid init_dec(w64 v) {
    w8 t[24];
    w64 k = 0;
    if (v == 0) {
        t[0] = '0';
        wos_priw_len(t, 1);
        return;
    }
    while (v > 0) {
        t[k] = 48 + (v % 10);
        k = k + 1;
        v = v / 10;
    }
    w64 i = 0;
    while (i < k / 2) {
        w8 c = t[i];
        t[i] = t[k - 1 - i];
        t[k - 1 - i] = c;
        i = i + 1;
    }
    wos_priw_len(t, k);
}

@export w32 main() {
    wos_println("[init] init(pid1) booting...");

    // 拉起网络服务进程（后台常驻，DNS 归 wnet 管理）。
    w64 wnet_tid = wos_spawn_svc("wnet");
    init_puts("[init] spawn wnet tid=");
    init_dec(wnet_tid);
    wos_println("");

    // 拉起配置服务进程（后台常驻，统一管理 DB/CFG）。
    w64 wcfg_tid = wos_spawn_svc("wcfg");
    init_puts("[init] spawn wcfg tid=");
    init_dec(wcfg_tid);
    wos_println("");

    // 拉起日志服务进程（后台常驻，统一日志汇聚）。
    w64 wlog_tid = wos_spawn_svc("wlog");
    init_puts("[init] spawn wlog tid=");
    init_dec(wlog_tid);
    wos_println("");

    // 拉起前端 shell。
    w64 shell_tid = wos_spawn("shell");
    init_puts("[init] spawn shell tid=");
    init_dec(shell_tid);
    wos_println("");

    wos_println("[init] all services launched; reaping children");

    // 根进程常驻：循环回收退出的子进程僵尸。
    while (1) {
        w64 code = wos_wait();
        init_puts("[init] child exited code=");
        init_dec(code);
        wos_println("");
    }
    return 0;
}