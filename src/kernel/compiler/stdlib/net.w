// std/net.w — 标准库：网络（跨平台，统一由 _runtime_shim.c 实现）

@extern w32  w_plat_net_init();
@extern w32  w_plat_net_cleanup();
@extern w32  w_plat_socket(w32 af, w32 type, w32 proto);
@extern w32  w_plat_connect(w32 s, wptr name, w32 len);
@extern w32  w_plat_bind(w32 s, wptr name, w32 len);
@extern w32  w_plat_listen(w32 s, w32 backlog);
@extern w32  w_plat_accept(w32 s, wptr addr, wptr len);
@extern w32  w_plat_send(w32 s, wstring buf, w32 len, w32 flags);
@extern w32  w_plat_recv(w32 s, wstring buf, w32 len, w32 flags);
@extern w32  w_plat_close(w32 s);
@extern uw32 w_plat_inet_addr(wstring cp);
@extern uw16 w_plat_htons(w16 v);
@extern w32  w_plat_setsockopt(w32 s, w32 lev, w32 opt, wptr val, w32 len);
@extern w32  w_plat_resolve_host(wstring host, wstring buf, w32 sz);

// sockaddr_in 构造缓冲（16 字节）
uw8 _sa[16];

// 初始化网络栈；成功 0，失败 -1
w32 net_init() {
    return w_plat_net_init();
}

// 清理网络栈
w32 net_cleanup() {
    return w_plat_net_cleanup();
}

// 创建 TCP socket；成功 handle，失败 -1
w32 tcp_socket() {
    w32 s = w_plat_socket(2, 1, 6);    // AF_INET=2, SOCK_STREAM=1, IPPROTO_TCP=6
    if (s < 0) return -1;
    return s;
}

// 填 sockaddr_in（IPv4 数点地址），成功 0，失败 -1
w32 _fill_sa(wstring host, w32 port) {
    if (host == 0) return -1;
    uw32 addr = w_plat_inet_addr(host);
    if (addr == 0xFFFFFFFF) return -1;
    mem16(&_sa[0], 2);                  // AF_INET
    mem16(&_sa[2], uw16(w_plat_htons(w16(port))));
    mem32(&_sa[4], w32(addr));
    mem32(&_sa[8], 0);
    return 0;
}

// 连接 TCP；成功 socket，失败 -1
w32 tcp_connect(wstring host, w32 port, w32 timeout_ms) {
    w32 s = tcp_socket();
    if (s == -1) return -1;
    if (_fill_sa(host, port) != 0) { w_plat_close(s); return -1; }
    w32 r = w_plat_connect(s, &_sa[0], 16);
    if (r < 0) { w_plat_close(s); return -1; }
    if (timeout_ms > 0) {
        w32 tv = timeout_ms;
        w_plat_setsockopt(s, 0xFFFF, 0x1006, &tv, 4);  // SO_RCVTIMEO
        w_plat_setsockopt(s, 0xFFFF, 0x1005, &tv, 4);  // SO_SNDTIMEO
    }
    return s;
}

// 监听端口；成功监听 socket，失败 -1
w32 tcp_listen(w32 port) {
    w32 s = tcp_socket();
    if (s == -1) return -1;
    mem16(&_sa[0], 2);
    mem16(&_sa[2], uw16(w_plat_htons(w16(port))));
    mem32(&_sa[4], 0);
    mem32(&_sa[8], 0);
    if (w_plat_bind(s, &_sa[0], 16) < 0) { w_plat_close(s); return -1; }
    if (w_plat_listen(s, 16) < 0) { w_plat_close(s); return -1; }
    return s;
}

// 接受连接；成功新 socket，失败 -1
w32 tcp_accept(w32 lsock) {
    if (lsock == -1) return -1;
    return w_plat_accept(lsock, 0, 0);
}

// 发送；成功字节数，失败 -1
w32 net_send(w32 s, wstring buf, w32 len) {
    if (s == -1) return -1;
    return w_plat_send(s, buf, len, 0);
}

// 接收；成功字节数，0=关闭，-1 失败
w32 net_recv(w32 s, wstring buf, w32 len) {
    if (s == -1) return -1;
    return w_plat_recv(s, buf, len, 0);
}

// 关闭 socket，成功 0
w32 net_close(w32 s) {
    if (s == -1) return 0;
    w_plat_close(s);
    return 0;
}

w8 _name_ip[64];

// 按域名/IP 连 TCP：先 DNS 解析 host，再建连。成功 socket，失败 -1
w32 tcp_connect_name(wstring host, w32 port, w32 timeout_ms) {
    w32 r = w_plat_resolve_host(host, _name_ip, 64);
    if (r != 0) { return -1; }
    return tcp_connect(_name_ip, port, timeout_ms);
}