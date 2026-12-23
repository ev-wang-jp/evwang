// src/kernel/os/user/wlog.w -- WOS 用户态日志服务进程（后台常驻服务）
//
// 进程分类：服务进程（PROC_SERVICE）。
// 编译（由构建脚本产出 WOSA 映像，开机由 init 根进程拉起）：
//     wlang wlog.w -app -o wlog.wosa
//
// 职责：统一日志汇聚。各进程经 IPC 消息队列 WLOG_MQ(4) 发送日志，
//   本服务统一格式化后输出到串口，并维护最近 N 条日志的环形缓冲，
//   供其他进程经 "dump" 命令查询，实现日志的集中管理与回溯。
//   命令：
//     "log <level> <msg>"   追加一条日志（level: debug|info|warn|error）
//     "dump"                回写最近 LOG_MAX 条日志
//     "clear"               清空日志缓冲
import std.wos;

w64 LOG_MAX = 32;
w8  log_buf[32 * 128];
w64 log_count = 0;
w64 log_next = 0;

w8 lg_cmd[128];
w8 lg_line[128];
w8 lg_resp[4096];

// ---- 字符串辅助 ----
w64 g_strlen(wstring s) {
    w64 n = 0;
    while (s[n] != 0) { n = n + 1; }
    return n;
}

w64 g_streq(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    if (a[i] != b[i]) { return 0; }
    return 1;
}

w64 g_prefix(wstring line, wstring s) {
    w64 i = 0;
    while (s[i] != 0) {
        if (line[i] != s[i]) { return 0; }
        i = i + 1;
    }
    return 1;
}

// 追加一条日志到环形缓冲（[level] msg 形式），并回显到串口。
wvoid g_log(wstring level, wstring msg) {
    w64 n = 0;
    lg_line[n] = '[';
    n = n + 1;
    w64 i = 0;
    while (level[i] != 0 && n < 126) { lg_line[n] = level[i]; n = n + 1; i = i + 1; }
    if (n < 127) { lg_line[n] = ']'; n = n + 1; }
    if (n < 127) { lg_line[n] = ' '; n = n + 1; }
    i = 0;
    while (msg[i] != 0 && n < 126) { lg_line[n] = msg[i]; n = n + 1; i = i + 1; }
    lg_line[n] = 0;

    // 回显串口（统一日志出口）。
    wos_println(lg_line);

    // 写入环形缓冲（slot = log_next）。
    w64 slot = log_next;
    i = 0;
    while (lg_line[i] != 0 && i < 127) {
        log_buf[slot * 128 + i] = lg_line[i];
        i = i + 1;
    }
    log_buf[slot * 128 + i] = 0;
    log_next = log_next + 1;
    if (log_next >= LOG_MAX) { log_next = 0; }
    if (log_count < LOG_MAX) { log_count = log_count + 1; }
}

// 把环形缓冲按时间顺序序列化到 lg_resp，返回长度。
w64 g_dump() {
    w64 n = 0;
    w64 k = 0;
    // 最旧一条位于 log_next - log_count（mod LOG_MAX）。
    w64 start = log_next - log_count;
    if (start < 0) { start = start + LOG_MAX; }
    while (k < log_count) {
        w64 slot = (start + k) % LOG_MAX;
        w64 i = 0;
        while (log_buf[slot * 128 + i] != 0 && n < 4095) {
            lg_resp[n] = log_buf[slot * 128 + i];
            n = n + 1;
            i = i + 1;
        }
        if (n < 4095) { lg_resp[n] = 13; n = n + 1; }
        if (n < 4095) { lg_resp[n] = 10; n = n + 1; }
        k = k + 1;
    }
    lg_resp[n] = 0;
    return n;
}

// 解析 level 单词到 dst（最多 cap-1 字节，末尾补 \0），返回其后下标。
w64 g_parse_word(wstring s, w64 i, wstring dst, w64 cap) {
    w64 n = 0;
    while (s[i] != 0 && s[i] != ' ' && n + 1 < cap) {
        dst[n] = s[i];
        n = n + 1;
        i = i + 1;
    }
    dst[n] = 0;
    return i;
}

wvoid g_handle(wstring cmd) {
    if (g_streq(cmd, "dump") == 1) {
        w64 n = g_dump();
        if (n == 0) { wos_mq_send(WLOG_RESP_MQ, "(empty)"); }
        else { wos_mq_send(WLOG_RESP_MQ, lg_resp); }
    } else if (g_streq(cmd, "clear") == 1) {
        log_count = 0;
        log_next = 0;
    } else if (g_prefix(cmd, "log ") == 1) {
        w8 level[16];
        w64 i = g_parse_word(cmd, 4, level, 16);
        if (cmd[i] == ' ') { i = i + 1; }
        w8 msg[128];
        w64 m = 0;
        while (cmd[i] != 0 && m < 127) { msg[m] = cmd[i]; m = m + 1; i = i + 1; }
        msg[m] = 0;
        g_log(level, msg);
    }
}

@export w32 main() {
    wos_println("[wlog] booting log service...");
    // 认领系统约定的日志服务队列：命令队列 4。
    wos_mq_open();

    g_log("info", "wlog service started");

    while (1) {
        wos_yield();
        while (wos_mq_count(WLOG_MQ) > 0) {
            w64 n = wos_mq_recv(WLOG_MQ, lg_cmd, 128);
            if (n > 0) { g_handle(lg_cmd); }
        }
    }
    return 0;
}