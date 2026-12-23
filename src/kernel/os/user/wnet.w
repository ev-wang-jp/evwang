// src/kernel/os/user/wnet.w -- WOS 用户态网络服务进程（无 GUI 服务进程）
//
// 进程分类：服务进程（对应执行体 PROC_SERVICE）。
// 编译（由构建脚本产出 WOSA 映像，开机由进程管理器 app_launch 启动）：
//     wlang wnet.w -app -o wnet.wosa
//
// 功能（继承原内核态 nginx 服务，但下沉为用户态服务进程）：
//   1) HTTP 静态服务：监听 TCP 80，静态路由表 path -> content；
//      由本进程调用 socket 系统调用完成，内核网络模块只提供完整 socket 原语。
//   2) IPC 控制接口：监听消息队列 WNET_MQ(0)，用户进程经 SYS_MQ_* 与之通信：
//       "add <path> <content>"                 注册静态路由
//       "status"                                查询状态（回写响应队列 WNET_RESP_MQ(1)）
//       "proxy <type> <lport> <ip> <tport>"     创建正向/反向代理
//       "proxystop <id>"                         停止代理
//       "proxystat <id>"                         查询代理状态（回写响应队列）
//       "proxylist"                              列出全部代理（回写响应队列）
//   其他前台/服务进程直接与 wnet 通信即可控制端口、数据、代理。
import std.wos;

// ---- 网络常量（与内核 exec/net.w 对齐） ----
w64 IP_PROTO_TCP = 6;
w64 SOCK_STREAM = 2;

// ---- 静态路由表 ----
w64 WN_MAX_ROUTES = 8;
w64 WN_PATH_SZ = 64;
w64 WN_BODY_SZ = 256;

w8  wn_path[8 * 64];
w8  wn_body[8 * 256];
w64 wn_route_count = 0;
w64 wn_total_conns = 0;
w64 wn_active_conns = 0;
w64 wn_listen_port = 80;

// ---- hosts 静态表（域名 -> 打包 IPv4 十进制），DNS 由 wnet 统一管理 ----
w64 WN_HOSTS_MAX = 8;
w64 WN_HOST_SZ = 32;
w8  wn_hosts_name[8 * 32];
w64 wn_hosts_ip[8];
w64 wn_hosts_count = 0;

// ---- 工作缓冲 ----
w8 wn_http_req[1024];
w8 wn_http_resp[2048];
w8 wn_http_path[64];
w8 wn_tmp[24];
w8 wn_cmd[128];
w8 wn_content[256];
w8 wn_status_buf[128];

// ---- 代理控制（内核网络管理器 SYS_PROXY_*，wnet 对外暴露统一入口） ----
w64 wn_proxy_ids[8];
w64 wn_proxy_count = 0;
w64 wn_parsed = 0;

// ============================================================
// 字符串辅助（用户态无内核 kstr_eq/e2_len，自行实现）
// ============================================================
w64 wn_strlen(wstring s) {
    w64 n = 0;
    while (s[n] != 0) { n = n + 1; }
    return n;
}

w64 wn_streq(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    if (a[i] != b[i]) { return 0; }
    return 1;
}

w64 wn_prefix(wstring line, wstring s) {
    w64 i = 0;
    while (s[i] != 0) {
        if (line[i] != s[i]) { return 0; }
        i = i + 1;
    }
    return 1;
}

w64 wn_append(wstring dst, w64 n, wstring s, w64 cap) {
    w64 i = 0;
    while (s[i] != 0 && n + 1 < cap) {
        dst[n] = s[i];
        n = n + 1;
        i = i + 1;
    }
    return n;
}

w64 wn_append_dec(wstring dst, w64 n, w64 v, w64 cap) {
    w64 k = 0;
    if (v == 0) {
        if (n + 1 < cap) { dst[n] = '0'; n = n + 1; }
        return n;
    }
    while (v > 0) {
        wn_tmp[k] = 48 + (v % 10);
        k = k + 1;
        v = v / 10;
    }
    while (k > 0 && n + 1 < cap) {
        k = k - 1;
        dst[n] = wn_tmp[k];
        n = n + 1;
    }
    return n;
}

// 跳过空格，返回下一个非空格下标
w64 wn_skip_space(wstring s, w64 i) {
    while (s[i] == ' ') { i = i + 1; }
    return i;
}

// 从 s[i] 解析十进制到全局 wn_parsed，返回下一个非数字下标
w64 wn_parse_dec(wstring s, w64 i) {
    wn_parsed = 0;
    while (s[i] >= '0' && s[i] <= '9') {
        wn_parsed = wn_parsed * 10 + (s[i] - '0');
        i = i + 1;
    }
    return i;
}

// ============================================================
// 静态路由表管理
// ============================================================
w64 wn_route_add(wstring path, wstring content) {
    w64 pl = wn_strlen(path);
    w64 cl = wn_strlen(content);
    if (pl == 0 || pl >= WN_PATH_SZ) { return 1; }
    if (cl >= WN_BODY_SZ) { cl = WN_BODY_SZ - 1; }
    w64 i = 0;
    while (i < wn_route_count) {
        if (wn_streq(wn_path + i * WN_PATH_SZ, path) == 1) {
            w64 j = 0;
            while (j < cl) { wn_body[i * WN_BODY_SZ + j] = content[j]; j = j + 1; }
            wn_body[i * WN_BODY_SZ + j] = 0;
            return 0;
        }
        i = i + 1;
    }
    if (wn_route_count >= WN_MAX_ROUTES) { return 1; }
    w64 r = wn_route_count;
    i = 0;
    while (i <= pl) { wn_path[r * WN_PATH_SZ + i] = path[i]; i = i + 1; }
    i = 0;
    while (i < cl) { wn_body[r * WN_BODY_SZ + i] = content[i]; i = i + 1; }
    wn_body[r * WN_BODY_SZ + i] = 0;
    wn_route_count = wn_route_count + 1;
    return 0;
}

w64 wn_route_find(wstring path) {
    w64 i = 0;
    while (i < wn_route_count) {
        if (wn_streq(wn_path + i * WN_PATH_SZ, path) == 1) { return i; }
        i = i + 1;
    }
    return 0xFFFFFFFFFFFFFFFF;
}

// ============================================================
// hosts 表（域名解析，DNS 由 wnet 统一管理）
// ============================================================
w64 wn_host_add(wstring name, w64 ip) {
    w64 nl = wn_strlen(name);
    if (nl == 0 || nl >= WN_HOST_SZ) { return 1; }
    w64 i = 0;
    while (i < wn_hosts_count) {
        if (wn_streq(wn_hosts_name + i * WN_HOST_SZ, name) == 1) {
            wn_hosts_ip[i] = ip;
            return 0;
        }
        i = i + 1;
    }
    if (wn_hosts_count >= WN_HOSTS_MAX) { return 1; }
    w64 r = wn_hosts_count;
    i = 0;
    while (i <= nl) { wn_hosts_name[r * WN_HOST_SZ + i] = name[i]; i = i + 1; }
    wn_hosts_ip[r] = ip;
    wn_hosts_count = wn_hosts_count + 1;
    return 0;
}

// 按域名查 hosts 表，命中返回打包 IPv4 十进制，否则返回 0xFFFFFFFFFFFFFFFF。
w64 wn_host_find(wstring name) {
    w64 i = 0;
    while (i < wn_hosts_count) {
        if (wn_streq(wn_hosts_name + i * WN_HOST_SZ, name) == 1) { return wn_hosts_ip[i]; }
        i = i + 1;
    }
    return 0xFFFFFFFFFFFFFFFF;
}

// 打包 IPv4 -> "a.b.c.d" 点分十进制
w64 wn_ip_to_str(w64 ip, wstring dst, w64 cap) {
    w64 a = (ip >> 24) & 255;
    w64 b = (ip >> 16) & 255;
    w64 c = (ip >> 8) & 255;
    w64 d = ip & 255;
    w64 n = 0;
    n = wn_append_dec(dst, n, a, cap);
    if (n + 1 < cap) { dst[n] = '.'; n = n + 1; }
    n = wn_append_dec(dst, n, b, cap);
    if (n + 1 < cap) { dst[n] = '.'; n = n + 1; }
    n = wn_append_dec(dst, n, c, cap);
    if (n + 1 < cap) { dst[n] = '.'; n = n + 1; }
    n = wn_append_dec(dst, n, d, cap);
    return n;
}

// ============================================================
// HTTP 服务（继承原 nginx 语义）
// ============================================================
w64 wn_parse_path(wstring req, wstring dst, w64 cap) {
    if (wn_prefix(req, "GET ") != 1) { return 0; }
    w64 i = 4;
    w64 n = 0;
    while (req[i] != 0 && req[i] != ' ' && req[i] != 13 && req[i] != 10 && n + 1 < cap) {
        dst[n] = req[i];
        n = n + 1;
        i = i + 1;
    }
    dst[n] = 0;
    return n;
}

w64 wn_make_response(wstring path, wstring resp, w64 cap) {
    w64 idx = wn_route_find(path);
    w64 n = 0;
    n = wn_append(resp, n, "HTTP/1.1 200 OK\r\n", cap);
    n = wn_append(resp, n, "Content-Type: text/plain\r\n", cap);
    n = wn_append(resp, n, "Content-Length: ", cap);
    if (idx == 0xFFFFFFFFFFFFFFFF) {
        n = wn_append_dec(resp, n, wn_strlen("404 not found"), cap);
        n = wn_append(resp, n, "\r\nConnection: close\r\n\r\n", cap);
        n = wn_append(resp, n, "404 not found", cap);
    } else {
        n = wn_append_dec(resp, n, wn_strlen(wn_body + idx * WN_BODY_SZ), cap);
        n = wn_append(resp, n, "\r\nConnection: close\r\n\r\n", cap);
        n = wn_append(resp, n, wn_body + idx * WN_BODY_SZ, cap);
    }
    return n;
}

// ============================================================
// IPC 命令处理
// ============================================================
wvoid wn_status_text(wstring dst, w64 cap) {
    w64 n = 0;
    n = wn_append(dst, n, "wnet/1.0 WOS network service", cap);
    n = wn_append(dst, n, " listen=", cap);
    n = wn_append_dec(dst, n, wn_listen_port, cap);
    n = wn_append(dst, n, " routes=", cap);
    n = wn_append_dec(dst, n, wn_route_count, cap);
    n = wn_append(dst, n, " conns=", cap);
    n = wn_append_dec(dst, n, wn_total_conns, cap);
    n = wn_append(dst, n, " active=", cap);
    n = wn_append_dec(dst, n, wn_active_conns, cap);
    n = wn_append(dst, n, " proxies=", cap);
    n = wn_append_dec(dst, n, wn_proxy_count, cap);
    n = wn_append(dst, n, " hosts=", cap);
    n = wn_append_dec(dst, n, wn_hosts_count, cap);
    if (n + 1 < cap) { dst[n] = 0; }
}

wvoid wn_handle_cmd(wstring cmd) {
    if (wn_streq(cmd, "status") == 1) {
        wn_status_text(wn_status_buf, 128);
        wos_mq_send(WNET_RESP_MQ, wn_status_buf);
    } else if (wn_prefix(cmd, "resolve ") == 1) {
        // "resolve <name>"：查 hosts 表，回写点分十进制 IP；未命中回写 "(nxdomain)"
        w64 i = 8;
        w64 p = 0;
        while (cmd[i] != 0 && cmd[i] != ' ' && p < 63) {
            wn_http_path[p] = cmd[i];
            p = p + 1;
            i = i + 1;
        }
        wn_http_path[p] = 0;
        w64 ip = wn_host_find(wn_http_path);
        if (ip == 0xFFFFFFFFFFFFFFFF) {
            wos_mq_send(WNET_RESP_MQ, "(nxdomain)");
        } else {
            w64 n = wn_ip_to_str(ip, wn_status_buf, 128);
            if (n + 1 < 128) { wn_status_buf[n] = 0; }
            wos_mq_send(WNET_RESP_MQ, wn_status_buf);
        }
    } else if (wn_prefix(cmd, "hosts ") == 1) {
        // "hosts <name> <packed_ip>"：注册/更新 hosts 静态解析
        w64 i = 6;
        w64 p = 0;
        while (cmd[i] != 0 && cmd[i] != ' ' && p < 63) {
            wn_http_path[p] = cmd[i];
            p = p + 1;
            i = i + 1;
        }
        wn_http_path[p] = 0;
        i = wn_skip_space(cmd, i);
        i = wn_parse_dec(cmd, i);
        w64 ip = wn_parsed;
        wn_host_add(wn_http_path, ip);
    } else if (wn_prefix(cmd, "add ") == 1) {
        // 解析 "add <path> <content>"
        w64 i = 4;
        w64 p = 0;
        while (cmd[i] != 0 && cmd[i] != ' ' && p < 63) {
            wn_http_path[p] = cmd[i];
            p = p + 1;
            i = i + 1;
        }
        wn_http_path[p] = 0;
        if (cmd[i] == ' ') { i = i + 1; }
        w64 c = 0;
        while (cmd[i] != 0 && c < 255) {
            wn_content[c] = cmd[i];
            c = c + 1;
            i = i + 1;
        }
        wn_content[c] = 0;
        wn_route_add(wn_http_path, wn_content);
    } else if (wn_prefix(cmd, "proxy ") == 1) {
        // "proxy <type> <listen_port> <target_ip> <target_port>"
        // type：1=正向 / 2=反向；target_ip 为打包 32 位十进制（如 10.0.2.15 -> 167838735）
        w64 i = wn_skip_space(cmd, 6);
        i = wn_parse_dec(cmd, i);
        w64 ptype = wn_parsed;
        i = wn_skip_space(cmd, i);
        i = wn_parse_dec(cmd, i);
        w64 plport = wn_parsed;
        i = wn_skip_space(cmd, i);
        i = wn_parse_dec(cmd, i);
        w64 pip = wn_parsed;
        i = wn_skip_space(cmd, i);
        i = wn_parse_dec(cmd, i);
        w64 ptport = wn_parsed;
        w64 pid = wos_proxy_start(ptype, plport, pip, ptport);
        if (pid != 0xFFFFFFFFFFFFFFFF && wn_proxy_count < 8) {
            wn_proxy_ids[wn_proxy_count] = pid;
            wn_proxy_count = wn_proxy_count + 1;
        }
    } else if (wn_prefix(cmd, "proxystop ") == 1) {
        w64 i = wn_parse_dec(cmd, 10);
        w64 pid = wn_parsed;
        wos_proxy_stop(pid);
    } else if (wn_prefix(cmd, "proxystat ") == 1) {
        w64 i = wn_parse_dec(cmd, 10);
        w64 pid = wn_parsed;
        w64 st = wos_proxy_stat(pid);
        w64 n = 0;
        n = wn_append(wn_status_buf, n, "proxy ", 128);
        n = wn_append_dec(wn_status_buf, n, pid, 128);
        n = wn_append(wn_status_buf, n, " state=", 128);
        n = wn_append_dec(wn_status_buf, n, st, 128);
        if (n + 1 < 128) { wn_status_buf[n] = 0; }
        wos_mq_send(WNET_RESP_MQ, wn_status_buf);
    } else if (wn_streq(cmd, "proxylist") == 1) {
        // 列出 wnet 启动的全部代理 id 与状态
        w64 n = 0;
        w64 k = 0;
        n = wn_append(wn_status_buf, n, "proxies:", 128);
        while (k < wn_proxy_count) {
            n = wn_append(wn_status_buf, n, " ", 128);
            n = wn_append_dec(wn_status_buf, n, wn_proxy_ids[k], 128);
            n = wn_append(wn_status_buf, n, ":", 128);
            n = wn_append_dec(wn_status_buf, n, wos_proxy_stat(wn_proxy_ids[k]), 128);
            k = k + 1;
        }
        if (n + 1 < 128) { wn_status_buf[n] = 0; }
        wos_mq_send(WNET_RESP_MQ, wn_status_buf);
    }
}

// ============================================================
// 服务主循环
// ============================================================
@export w32 main() {
    wos_println("[wnet] booting network service...");

    // 认领系统约定的 wnet 服务队列：命令队列 0、响应队列 1。
    wos_mq_open();
    wos_mq_open();

    // 创建 TCP 监听 socket（HTTP 服务，端口 80）。
    w64 sk = wos_socket(SOCK_STREAM, IP_PROTO_TCP);
    if (sk == 0xFFFFFFFFFFFFFFFF) {
        wos_println("[wnet] socket alloc fail");
        return 1;
    }
    wos_bind(sk, wn_listen_port);
    wos_listen(sk, wn_listen_port);

    // 预置路由。
    wn_route_add("/", "WOS wnet service - hello");
    wn_route_add("/status", "wnet is running");

    // 预置 hosts（DNS 由 wnet 统一管理）。
    wn_host_add("localhost", (127 << 24) | (0 << 16) | (0 << 8) | 1);
    wn_host_add("gw.wos", (10 << 24) | (0 << 16) | (2 << 8) | 2);

    wos_println("[wnet] listening on port 80 (mq=0)");

    while (1) {
        wos_yield();

        // 1) 处理 IPC 命令：用户进程经队列 0 控制 wnet。
        while (wos_mq_count(WNET_MQ) > 0) {
            w64 cn = wos_mq_recv(WNET_MQ, wn_cmd, 128);
            if (cn > 0) { wn_handle_cmd(wn_cmd); }
        }

        // 2) 处理 HTTP 连接。
        w64 r = wos_accept(sk);
        if (r != 0) {
            wos_listen(sk, wn_listen_port);
            continue;
        }
        wn_total_conns = wn_total_conns + 1;
        wn_active_conns = wn_active_conns + 1;

        w64 reqlen = 0;
        w64 waited = 0;
        while (reqlen == 0 && waited < 500000) {
            // 留 1 字节给末尾 \0：wn_http_req 仅 1024 字节，recv 最多写入 1023 字节。
            reqlen = wos_recv(sk, wn_http_req, 1023);
            if (reqlen == 0) {
                wos_yield();
                waited = waited + 1;
            }
        }
        wn_http_req[reqlen] = 0;

        wn_parse_path(wn_http_req, wn_http_path, 64);
        w64 resplen = wn_make_response(wn_http_path, wn_http_resp, 2048);
        wos_send(sk, wn_http_resp, resplen);

        w64 flush = 0;
        while (flush < 20000) {
            wos_yield();
            flush = flush + 1;
        }
        wos_listen(sk, wn_listen_port);
        wn_active_conns = wn_active_conns - 1;
    }
    return 0;
}