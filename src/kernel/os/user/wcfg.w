// src/kernel/os/user/wcfg.w -- WOS 用户态配置服务进程（后台常驻服务）
//
// 进程分类：服务进程（PROC_SERVICE）。
// 编译（由构建脚本产出 WOSA 映像，开机由 init 根进程拉起）：
//     wlang wcfg.w -app -o wcfg.wosa
//
// 职责：统一管理内核 DB/CFG 原语，对外经 IPC 消息队列提供配置服务。
//   命令队列 WCFG_MQ(2)，响应队列 WCFG_RESP_MQ(3)。
//   支持命令：
//     "get <key>"                    读取配置项（回写 value；不存在回写 "(none)"）
//     "set <key> <value>"            写入配置项（回写 "ok" / "err:<code>"）
//     "db-create <name> <coldef>"    建表（回写 "ok" / "err:<code>"）
//     "db-insert <name> <row>"       插行（回写 "ok" / "err:<code>"）
//     "db-select <name>"             整表 CSV 导出（回写表内容）
//     "db-delete <name>"             删表（回写 "ok" / "err:<code>"）
import std.wos;

w8 cfg_cmd[128];
w8 cfg_kv[128];
w8 cfg_resp[1024];

// ---- 字符串辅助 ----
w64 c_strlen(wstring s) {
    w64 n = 0;
    while (s[n] != 0) { n = n + 1; }
    return n;
}

w64 c_streq(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    if (a[i] != b[i]) { return 0; }
    return 1;
}

w64 c_prefix(wstring line, wstring s) {
    w64 i = 0;
    while (s[i] != 0) {
        if (line[i] != s[i]) { return 0; }
        i = i + 1;
    }
    return 1;
}

// 追加字符串到 buf，返回新长度
w64 c_app(wstring dst, w64 n, wstring s, w64 cap) {
    w64 i = 0;
    while (s[i] != 0 && n + 1 < cap) {
        dst[n] = s[i];
        n = n + 1;
        i = i + 1;
    }
    return n;
}

// 追加十进制数
w64 c_app_dec(wstring dst, w64 n, w64 v, w64 cap) {
    w8 t[24];
    w64 k = 0;
    if (v == 0) {
        if (n + 1 < cap) { dst[n] = '0'; n = n + 1; }
        return n;
    }
    while (v > 0) {
        t[k] = 48 + (v % 10);
        k = k + 1;
        v = v / 10;
    }
    while (k > 0 && n + 1 < cap) {
        k = k - 1;
        dst[n] = t[k];
        n = n + 1;
    }
    return n;
}

// 从 s[i] 起解析一个以空格/结尾分隔的词到 cfg_kv，返回词结束下标
w64 c_parse_word(wstring s, w64 i) {
    w64 n = 0;
    while (s[i] != 0 && s[i] != ' ' && n < 127) {
        cfg_kv[n] = s[i];
        n = n + 1;
        i = i + 1;
    }
    cfg_kv[n] = 0;
    return i;
}

wvoid c_reply(wstring s) {
    wos_mq_send(WCFG_RESP_MQ, s);
}

wvoid c_reply_err(w64 code) {
    w64 n = c_app(cfg_resp, 0, "err:", 1024);
    n = c_app_dec(cfg_resp, n, code, 1024);
    if (n + 1 < 1024) { cfg_resp[n] = 0; }
    c_reply(cfg_resp);
}

// ---- 命令处理 ----
wvoid c_handle(wstring cmd) {
    if (c_prefix(cmd, "get ") == 1) {
        w64 i = c_parse_word(cmd, 4);
        w64 n = wos_cfg_get(cfg_kv, cfg_resp, 256);
        if (n == 0) {
            c_reply("(none)");
        } else {
            c_reply(cfg_resp);
        }
    } else if (c_prefix(cmd, "set ") == 1) {
        w64 i = c_parse_word(cmd, 4);
        // 保存 key，再解析 value
        w8 key[64];
        w64 k = 0;
        while (cfg_kv[k] != 0 && k < 63) { key[k] = cfg_kv[k]; k = k + 1; }
        key[k] = 0;
        if (cmd[i] == ' ') { i = i + 1; }
        w8 val[128];
        w64 v = 0;
        while (cmd[i] != 0 && v < 127) {
            val[v] = cmd[i];
            v = v + 1;
            i = i + 1;
        }
        val[v] = 0;
        w64 r = wos_cfg_set(key, val);
        if (r == 0) { c_reply("ok"); } else { c_reply_err(r); }
    } else if (c_prefix(cmd, "db-create ") == 1) {
        w64 i = c_parse_word(cmd, 10);
        w8 name[32];
        w64 k = 0;
        while (cfg_kv[k] != 0 && k < 31) { name[k] = cfg_kv[k]; k = k + 1; }
        name[k] = 0;
        if (cmd[i] == ' ') { i = i + 1; }
        w8 col[128];
        w64 v = 0;
        while (cmd[i] != 0 && v < 127) {
            col[v] = cmd[i];
            v = v + 1;
            i = i + 1;
        }
        col[v] = 0;
        w64 r = wos_db_create(name, col);
        if (r == 0) { c_reply("ok"); } else { c_reply_err(r); }
    } else if (c_prefix(cmd, "db-insert ") == 1) {
        w64 i = c_parse_word(cmd, 10);
        w8 name[32];
        w64 k = 0;
        while (cfg_kv[k] != 0 && k < 31) { name[k] = cfg_kv[k]; k = k + 1; }
        name[k] = 0;
        if (cmd[i] == ' ') { i = i + 1; }
        w8 row[256];
        w64 v = 0;
        while (cmd[i] != 0 && v < 255) {
            row[v] = cmd[i];
            v = v + 1;
            i = i + 1;
        }
        row[v] = 0;
        w64 r = wos_db_insert(name, row);
        if (r == 0) { c_reply("ok"); } else { c_reply_err(r); }
    } else if (c_prefix(cmd, "db-select ") == 1) {
        w64 i = c_parse_word(cmd, 10);
        w64 n = wos_db_select(cfg_kv, cfg_resp, 1024);
        if (n == 0) {
            c_reply("(no such table)");
        } else {
            c_reply(cfg_resp);
        }
    } else if (c_prefix(cmd, "db-delete ") == 1) {
        w64 i = c_parse_word(cmd, 10);
        w64 r = wos_db_delete(cfg_kv);
        if (r == 0) { c_reply("ok"); } else { c_reply_err(r); }
    } else {
        c_reply("usage: get <k> | set <k> <v> | db-create <n> <c> | db-insert <n> <r> | db-select <n> | db-delete <n>");
    }
}

@export w32 main() {
    wos_println("[wcfg] booting config service...");
    // 认领系统约定的配置服务队列：命令队列 2、响应队列 3。
    wos_mq_open();
    wos_mq_open();

    while (1) {
        wos_yield();
        while (wos_mq_count(WCFG_MQ) > 0) {
            w64 n = wos_mq_recv(WCFG_MQ, cfg_cmd, 128);
            if (n > 0) { c_handle(cfg_cmd); }
        }
    }
    return 0;
}