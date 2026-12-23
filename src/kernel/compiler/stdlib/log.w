// std/log.w — 标准库：日志（跨平台，统一由 _runtime_shim.c 实现）

@extern wvoid w_plat_log(wstring prefix, wstring msg);

// 输出一条调试信息（不含换行）
wvoid debug(wstring msg) {
    w_plat_log("[debug] ", msg);
}

// 输出 info 日志
wvoid info(wstring msg) {
    w_plat_log("[info] ", msg);
}

// 输出 warn 日志
wvoid warn(wstring msg) {
    w_plat_log("[warn] ", msg);
}

// 输出 error 日志
wvoid error(wstring msg) {
    w_plat_log("[error] ", msg);
}

// 不带前缀的原始输出（仍会换行）
wvoid raw_log(wstring msg) {
    w_plat_log(0, msg);
}