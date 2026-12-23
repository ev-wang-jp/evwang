// ============================================================
// [EXECUTIVE] Network Manager 网络协议栈
// 8. netwalk：网络栈（eth/arp/ip/icmp/udp/socket）
// ============================================================
w64 ETH_P_IP = 0x0800;
w64 ETH_P_ARP = 0x0806;
w64 ETH_HLEN = 14;
w64 ARP_HLEN = 28;
w64 IP_HLEN = 20;
w64 ICMP_HLEN = 8;
w64 UDP_HLEN = 8;
w64 IP_PROTO_ICMP = 1;
w64 IP_PROTO_TCP = 6;
w64 IP_PROTO_UDP = 17;

w64 host_ip0 = 10;
w64 host_ip1 = 0;
w64 host_ip2 = 2;
w64 host_ip3 = 15;
w8 host_mac0 = 0x52;
w8 host_mac1 = 0x54;
w8 host_mac2 = 0x00;
w8 host_mac3 = 0x12;
w8 host_mac4 = 0x34;
w8 host_mac5 = 0x56;

w8 net_rxbuf[1600];
w64 net_rxlen = 0;
w8 net_txbuf[1600];
w64 net_txlen = 0;

w64 MAX_SOCK = 256;
w64 SOCK_BUF_SIZE = 2048;
w64 sk_used[256];
w64 sk_type[256];
w64 sk_proto[256];
w64 sk_local_port[256];
w64 sk_state[256];
w64 sk_len[256];
w8  sock_buf[256 * 2048];

w64 rxb_u8(w64 off) {
    return net_rxbuf[off];
}

w64 rxb_u16(w64 off) {
    w64 b0 = net_rxbuf[off];
    w64 b1 = net_rxbuf[off + 1];
    return (b0 << 8) | b1;
}

w64 rxb_u32(w64 off) {
    w64 b0 = net_rxbuf[off];
    w64 b1 = net_rxbuf[off + 1];
    w64 b2 = net_rxbuf[off + 2];
    w64 b3 = net_rxbuf[off + 3];
    return (b0 << 24) | (b1 << 16) | (b2 << 8) | b3;
}

w64 rxb_2(w64 base, w64 off) {
    return rxb_u16(base + off);
}

w64 rxb_4(w64 base, w64 off) {
    return rxb_u32(base + off);
}

void txb_set8(w64 off, w64 v) {
    net_txbuf[off] = v & 0xFF;
}

void txb_set16(w64 off, w64 v) {
    net_txbuf[off] = (v >> 8) & 0xFF;
    net_txbuf[off + 1] = v & 0xFF;
}

void txb_set32(w64 off, w64 v) {
    net_txbuf[off] = (v >> 24) & 0xFF;
    net_txbuf[off + 1] = (v >> 16) & 0xFF;
    net_txbuf[off + 2] = (v >> 8) & 0xFF;
    net_txbuf[off + 3] = v & 0xFF;
}

w64 net_checksum(w64 base, w64 len, w64 which) {
    w64 sum = 0;
    w64 i = 0;
    if (which == 1) {
        while (i + 1 < len) {
            sum = sum + ((net_rxbuf[base + i] << 8) | net_rxbuf[base + i + 1]);
            i = i + 2;
        }
        if (i < len) {
            sum = sum + net_rxbuf[base + i];
        }
    } else {
        while (i + 1 < len) {
            sum = sum + ((net_txbuf[base + i] << 8) | net_txbuf[base + i + 1]);
            i = i + 2;
        }
        if (i < len) {
            sum = sum + net_txbuf[base + i];
        }
    }
    while (sum > 0xFFFF) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return (~sum) & 0xFFFF;
}

w64 host_ip_pack() {
    return (host_ip0 << 24) | (host_ip1 << 16) | (host_ip2 << 8) | host_ip3;
}

w64 socket(w64 type, w64 proto) {
    w64 fd = wp_alloc();
    if (fd == 0xFFFFFFFFFFFFFFFF) {
        return 0xFFFFFFFFFFFFFFFF;
    }
    // socket 数组固定为 MAX_SOCK：池分配下标超出则归还并报错，避免越界写。
    if (fd >= MAX_SOCK) {
        wp_free(fd);
        return 0xFFFFFFFFFFFFFFFF;
    }
    sk_used[fd] = 1;
    sk_type[fd] = type;
    sk_proto[fd] = proto;
    sk_state[fd] = 1;
    sk_local_port[fd] = 0;
    sk_len[fd] = 0;
    return fd;
}

w64 sock_bind(w64 fd, w64 port) {
    if (fd >= MAX_SOCK) {
        return 6;
    }
    if (sk_used[fd] == 0) {
        return 2;
    }
    w64 i = 0;
    while (i < MAX_SOCK) {
        if (sk_used[i] == 1 && i != fd && sk_local_port[i] == port) {
            return 3;
        }
        i = i + 1;
    }
    sk_local_port[fd] = port;
    sk_state[fd] = 2;
    return 0;
}

w64 sock_lookup(w64 port) {
    w64 fd = 0;
    while (fd < MAX_SOCK) {
        if (sk_used[fd] == 1 && sk_local_port[fd] == port) {
            return fd;
        }
        fd = fd + 1;
    }
    return 0xFFFFFFFFFFFFFFFF;
}

void sock_putc(w64 fd, w64 off, w8 v) {
    if (fd >= MAX_SOCK) { return; }
    if (off >= SOCK_BUF_SIZE) { return; }
    sock_buf[fd * SOCK_BUF_SIZE + off] = v;
}

w8 sock_getc(w64 fd, w64 off) {
    if (fd >= MAX_SOCK) { return 0; }
    if (off >= SOCK_BUF_SIZE) { return 0; }
    return sock_buf[fd * SOCK_BUF_SIZE + off];
}

void sock_setlen(w64 fd, w64 n) {
    if (fd >= MAX_SOCK) { return; }
    sk_len[fd] = n;
}

w64 sock_getlen(w64 fd) {
    if (fd >= MAX_SOCK) { return 0; }
    return sk_len[fd];
}

void eth_fix_tx() {
    w64 i = 0;
    while (i < 6) {
        net_txbuf[i] = net_rxbuf[6 + i];
        i = i + 1;
    }
    net_txbuf[6] = host_mac0;
    net_txbuf[7] = host_mac1;
    net_txbuf[8] = host_mac2;
    net_txbuf[9] = host_mac3;
    net_txbuf[10] = host_mac4;
    net_txbuf[11] = host_mac5;
    txb_set16(12, ETH_P_IP);
}

void arp_reply(w64 eth) {
    txb_set16(14, 1);
    txb_set16(16, 0x0800);
    txb_set8(18, 6);
    txb_set8(19, 4);
    txb_set16(20, 2);
    net_txbuf[22] = host_mac0;
    net_txbuf[23] = host_mac1;
    net_txbuf[24] = host_mac2;
    net_txbuf[25] = host_mac3;
    net_txbuf[26] = host_mac4;
    net_txbuf[27] = host_mac5;
    txb_set32(28, host_ip_pack());
    w64 m = 0;
    while (m < 6) {
        net_txbuf[32 + m] = net_rxbuf[eth + 6 + m];
        m = m + 1;
    }
    txb_set32(38, rxb_4(eth, 24));
    m = 0;
    while (m < 6) {
        net_txbuf[m] = net_rxbuf[eth + 6 + m];
        m = m + 1;
    }
    net_txbuf[6] = host_mac0;
    net_txbuf[7] = host_mac1;
    net_txbuf[8] = host_mac2;
    net_txbuf[9] = host_mac3;
    net_txbuf[10] = host_mac4;
    net_txbuf[11] = host_mac5;
    txb_set16(12, ETH_P_ARP);
    net_txlen = ETH_HLEN + ARP_HLEN;
}

void arp_handle(w64 eth) {
    w64 op = rxb_2(eth, 6);
    if (op == 1) {
        arp_reply(eth);
    }
}

void icmp_echo_reply(w64 ip, w64 total) {
    // total 为 IP 总长字段（不可信）：以实际收到的字节数 net_rxlen 为上限，
    // 防止 net_rxbuf[ip+i] 越界读；同时保证 total>=IP_HLEN 避免校验和长度下溢。
    if (total > 1600) { total = 1600; }
    w64 avail = net_rxlen - ip;
    if (total > avail) { total = avail; }
    if (total < IP_HLEN) { total = IP_HLEN; }
    w64 i = 0;
    while (i < total) {
        net_txbuf[i] = net_rxbuf[ip + i];
        i = i + 1;
    }
    w64 icmp = IP_HLEN;
    net_txbuf[icmp] = 0;
    net_txbuf[icmp + 1] = 0;
    txb_set16(icmp + 2, 0);
    w64 cs = net_checksum(icmp, total - IP_HLEN, 2);
    txb_set16(icmp + 2, cs);
    w64 sipsrc = rxb_4(ip, 12);
    w64 sipdst = rxb_4(ip, 16);
    txb_set32(12, sipdst);
    txb_set32(16, sipsrc);
    txb_set16(10, 0);
    cs = net_checksum(0, IP_HLEN, 2);
    txb_set16(10, cs);
    net_txlen = total;
    eth_fix_tx();
}

void icmp_handle(w64 ip, w64 total) {
    w64 dst = rxb_4(ip, 16);
    if (dst == host_ip_pack()) {
        w64 icmp = ip + IP_HLEN;
        w64 type = net_rxbuf[icmp];
        if (type == 8) {
            icmp_echo_reply(ip, total);
        }
    }
}

w64 udp_handle(w64 ip, w64 total) {
    w64 udp = ip + IP_HLEN;
    w64 dstport = rxb_2(udp, 2);
    w64 fd = sock_lookup(dstport);
    if (fd == 0xFFFFFFFFFFFFFFFF) {
        return 0;
    }
    w64 len = rxb_2(udp, 4);
    w64 dlen = 0;
    if (len > UDP_HLEN) { dlen = len - UDP_HLEN; }
    w64 dataoff = udp + UDP_HLEN;
    // 以实际收到的字节数为上限，防止 net_rxbuf[dataoff+w] 越界读（远端可控）。
    w64 avail = 0;
    if (net_rxlen > dataoff) { avail = net_rxlen - dataoff; }
    if (dlen > avail) { dlen = avail; }
    if (dlen > SOCK_BUF_SIZE) {
        dlen = SOCK_BUF_SIZE;
    }
    w64 w = 0;
    while (w < dlen) {
        sock_putc(fd, w, net_rxbuf[dataoff + w]);
        w = w + 1;
    }
    sock_setlen(fd, dlen);
    return dlen;
}

// UDP 发送封装：无 ARP 缓存时目标 MAC 采用广播（简化实现）。
// 与接收路径 udp_handle 对称，补齐 UDP 主动发送能力。
w64 udp_sendto(w64 fd, w64 dst_ip, w64 dst_port, w64 buf, w64 len) {
    if (fd >= MAX_SOCK) { return 6; }
    if (sk_used[fd] == 0) { return 7; }
    if (len > 1024) { len = 1024; }
    w64 total = ETH_HLEN + IP_HLEN + UDP_HLEN + len;
    if (total > 1600) { total = 1600; }
    eth_make_hdr(0xFFFFFFFFFFFF);
    w64 src_ip = net_local_ip;
    txb_set8(ETH_HLEN + 0, 0x45);
    txb_set8(ETH_HLEN + 1, 0);
    txb_set16(ETH_HLEN + 2, IP_HLEN + UDP_HLEN + len);
    txb_set16(ETH_HLEN + 4, 0);
    txb_set16(ETH_HLEN + 6, 0x4000);
    txb_set8(ETH_HLEN + 8, 64);
    txb_set8(ETH_HLEN + 9, IP_PROTO_UDP);
    txb_set16(ETH_HLEN + 10, 0);
    txb_set32(ETH_HLEN + 12, src_ip);
    txb_set32(ETH_HLEN + 16, dst_ip);
    w32 ip_csum = ip_cksum();
    txb_set16(ETH_HLEN + 10, ip_csum);
    w64 udph = ETH_HLEN + IP_HLEN;
    txb_set16(udph + 0, sk_local_port[fd]);
    txb_set16(udph + 2, dst_port);
    txb_set16(udph + 4, UDP_HLEN + len);
    txb_set16(udph + 6, 0);
    w64 j = 0;
    while (j < len) {
        net_txbuf[udph + UDP_HLEN + j] = mem8(buf + j);
        j = j + 1;
    }
    net_txlen = total;
    return len;
}

void ip_handle(w64 ip) {
    w64 proto = net_rxbuf[ip + 9];
    w64 total = rxb_2(ip, 2);
    if (total > 1600) {
        total = 1600;
    }
    if (proto == IP_PROTO_ICMP) {
        icmp_handle(ip, total);
    } else if (proto == IP_PROTO_UDP) {
        udp_handle(ip, total);
    } else if (proto == IP_PROTO_TCP) {
        tcp_handle(ip);
    }
}

void net_init() {
    w64 i = 0;
    while (i < MAX_SOCK) {
        sk_used[i] = 0;
        i = i + 1;
    }
    net_rxlen = 0;
    net_txlen = 0;
}

w64 net_rx_poll() {
    if (net_rxlen < ETH_HLEN) {
        return 0;
    }
    w64 type = rxb_2(0, 12);
    if (type == ETH_P_IP) {
        ip_handle(ETH_HLEN);
    } else if (type == ETH_P_ARP) {
        arp_handle(ETH_HLEN);
    }
    return net_txlen;
}

w64 net_want_send() {
    return net_txlen;
}

w64 net_tx_take(w64 dstbase) {
    w64 n = net_txlen;
    w64 i = 0;
    while (i < n) {
        mem8(dstbase + i, net_txbuf[i]);
        i = i + 1;
    }
    net_txlen = 0;
    return n;
}

// ============================================================
// [EXECUTIVE] Network Manager TCP 传输层
// 8.4 tcp：TCP 协议栈（简化版，支持 LISTEN/SYN/ESTABLISHED 数据传输/FIN）。
//     TCP 头：20 bytes 基础 + options。
//     状态机：LISTEN → SYN_RCVD → ESTABLISHED → FIN_WAIT_1 → FIN_WAIT_2 → TIME_WAIT → CLOSED
//             → CLOSE_WAIT → LAST_ACK → CLOSED
//     socket() API: SOCK_STREAM(2) / bind / listen / accept / connect / send / recv / close
//     与 UDP 共用 sk_array，TCP socket 标记 sk_proto=IP_PROTO_TCP 走 TCP 分支。
//     TCP 头偏移：src(0-1) dst(2-3) seq(4-7) ack(8-11) flags(12) win(14-15) sum(16-17) urg(18-19)
// ============================================================
w64 TCP_HLEN = 20;
w64 TCP_FLAG_FIN = 1;
w64 TCP_FLAG_SYN = 2;
w64 TCP_FLAG_RST = 4;
w64 TCP_FLAG_PSH = 8;
w64 TCP_FLAG_ACK = 16;
w64 TCP_FLAG_URG = 32;

w64 TCP_STATE_CLOSED = 0;
w64 TCP_STATE_LISTEN = 1;
w64 TCP_STATE_SYN_SENT = 2;
w64 TCP_STATE_SYN_RCVD = 3;
w64 TCP_STATE_ESTABLISHED = 4;
w64 TCP_STATE_FIN_WAIT_1 = 5;
w64 TCP_STATE_FIN_WAIT_2 = 6;
w64 TCP_STATE_CLOSE_WAIT = 7;
w64 TCP_STATE_LAST_ACK = 8;

w64 tcp_state[MAX_SOCK];
w32 tcp_seq_local[MAX_SOCK];
w32 tcp_seq_peer[MAX_SOCK];
w32 tcp_ack_peer[MAX_SOCK];
w64 tcp_in_len[MAX_SOCK];
w8  tcp_in_buf[MAX_SOCK][4096];
w64 tcp_out_len[MAX_SOCK];
w8  tcp_out_buf[MAX_SOCK][2048];

// TCP 重传定时器状态（协作式：由 tcp_retx_timer 在时钟中断里周期检查）。
// 对带 SYN/FIN/数据的未确认包做超时重传，超过上限则复位连接。
w64 TCP_RETX_TIMEOUT = 100;   // 100 tick ≈ 1s（PIT 100Hz）
w64 TCP_RETX_MAX = 4;         // 最多重传 4 次后放弃
w64 tcp_retx_pending[256];
w64 tcp_retx_tick[256];
w64 tcp_retx_count[256];
w32 tcp_retx_seq[256];
w32 tcp_retx_ack[256];
w64 tcp_retx_flags[256];
w64 tcp_retx_dlen[256];
w8  tcp_retx_data[32][1024];

// TCP 远端状态：远端端口 / 远端 IP / 远端 MAC（低 48 位打包）。
w64 sk_rport[256];
w64 sk_raddr[256];
w64 sk_rhaddr[256];
w64 net_local_ip = 0;

// 构造以太网头到 net_txbuf：dst MAC = dst_mac 低 48 位，src MAC = 本机，ethertype = IP。
void eth_make_hdr(w64 dst_mac) {
    w64 i = 0;
    while (i < 6) {
        net_txbuf[i] = (dst_mac >> (8 * (5 - i))) & 0xFF;
        i = i + 1;
    }
    net_txbuf[6] = host_mac0;
    net_txbuf[7] = host_mac1;
    net_txbuf[8] = host_mac2;
    net_txbuf[9] = host_mac3;
    net_txbuf[10] = host_mac4;
    net_txbuf[11] = host_mac5;
    txb_set16(12, ETH_P_IP);
}

// IP 头校验和：对 net_txbuf 中 ETH_HLEN 起 20 字节求和取反。
w64 ip_cksum() {
    return net_checksum(ETH_HLEN, IP_HLEN, 2);
}

// TCP 校验和（含伪头）：对 net_txbuf 中 tcph 起 len 字节 + 伪头求和。
w32 tcp_cksum_tx(w64 tcph, w64 len, w64 pseudo_src, w64 pseudo_dst) {
    w64 sum = 0;
    w64 i = 0;
    while (i + 1 < len) {
        sum = sum + ((net_txbuf[tcph + i] << 8) | net_txbuf[tcph + i + 1]);
        i = i + 2;
    }
    if (i < len) { sum = sum + (net_txbuf[tcph + i] << 8); }
    sum = sum + (pseudo_src >> 16);
    sum = sum + (pseudo_src & 0xFFFF);
    sum = sum + (pseudo_dst >> 16);
    sum = sum + (pseudo_dst & 0xFFFF);
    sum = sum + IP_PROTO_TCP;
    sum = sum + len;
    while (sum > 0xFFFF) { sum = (sum & 0xFFFF) + (sum >> 16); }
    return (~sum) & 0xFFFF;
}

// TCP 初始化入口（kstart 调用）：清状态 + 记录本机 IP。
void tcp_init() {
    tcp_init_all();
    net_local_ip = host_ip_pack();
}

void tcp_init_all() {
    w64 i = 0;
    while (i < MAX_SOCK) {
        tcp_state[i] = TCP_STATE_CLOSED;
        tcp_seq_local[i] = 0;
        tcp_seq_peer[i] = 0;
        tcp_ack_peer[i] = 0;
        tcp_in_len[i] = 0;
        tcp_out_len[i] = 0;
        tcp_retx_pending[i] = 0;
        tcp_retx_tick[i] = 0;
        tcp_retx_count[i] = 0;
        tcp_retx_seq[i] = 0;
        tcp_retx_ack[i] = 0;
        tcp_retx_flags[i] = 0;
        tcp_retx_dlen[i] = 0;
        i = i + 1;
    }
}

void tcp_send_pkt(w64 sk, w32 seq, w32 ack, w8 flags, w64 data, w64 dlen) {
    w64 src_port = sk_local_port[sk];
    w64 dst_port = sk_rport[sk];
    if (dst_port == 0) { return; }
    w64 total = ETH_HLEN + IP_HLEN + TCP_HLEN + dlen;
    if (total > 1600) { total = 1600; }
    eth_make_hdr(sk_rhaddr[sk]);
    w64 src_ip = net_local_ip;
    w64 dst_ip = sk_raddr[sk];
    txb_set8(ETH_HLEN + 0, 0x45);
    txb_set8(ETH_HLEN + 1, 0);
    txb_set16(ETH_HLEN + 2, IP_HLEN + TCP_HLEN + dlen);
    txb_set16(ETH_HLEN + 4, 0);
    txb_set16(ETH_HLEN + 6, 0x4000);
    txb_set8(ETH_HLEN + 8, 64);
    txb_set8(ETH_HLEN + 9, IP_PROTO_TCP);
    txb_set16(ETH_HLEN + 10, 0);
    txb_set32(ETH_HLEN + 12, src_ip);
    txb_set32(ETH_HLEN + 16, dst_ip);
    w32 ip_csum = ip_cksum();
    txb_set16(ETH_HLEN + 10, ip_csum);
    w64 tcph = ETH_HLEN + IP_HLEN;
    txb_set16(tcph + 0, src_port);
    txb_set16(tcph + 2, dst_port);
    txb_set32(tcph + 4, seq);
    txb_set32(tcph + 8, ack);
    txb_set8(tcph + 12, (TCP_HLEN / 4) << 4);
    txb_set8(tcph + 13, flags);
    txb_set16(tcph + 14, 4096);
    txb_set16(tcph + 16, 0);
    txb_set16(tcph + 18, 0);
    if (dlen > 0) {
        w64 j = 0;
        while (j < dlen) {
            net_txbuf[tcph + TCP_HLEN + j] = mem8(data + j);
            j = j + 1;
        }
    }
    w32 tc = tcp_cksum_tx(tcph, TCP_HLEN + dlen, src_ip, dst_ip);
    txb_set16(tcph + 16, tc);
    net_txlen = total;
    // 记录需要对方 ACK 的包（SYN / FIN / 数据段），供超时重传。
    if ((flags & TCP_FLAG_SYN) != 0 || (flags & TCP_FLAG_FIN) != 0 || dlen > 0) {
        tcp_retx_pending[sk] = 1;
        tcp_retx_tick[sk] = tick_count;
        tcp_retx_count[sk] = 0;
        tcp_retx_seq[sk] = seq;
        tcp_retx_ack[sk] = ack;
        tcp_retx_flags[sk] = flags;
        tcp_retx_dlen[sk] = dlen;
        if (dlen > 0 && dlen <= 1024 && sk < 32) {
            w64 rj = 0;
            while (rj < dlen) {
                tcp_retx_data[sk][rj] = mem8(data + rj);
                rj = rj + 1;
            }
        }
    }
}

w64 tcp_new_seq() {
    static w32 seed = 0x12345678;
    seed = seed + 0x1234;
    return seed;
}

void tcp_handle(w64 ip) {
    if (ip + 40 > net_rxlen) { return; }
    w64 tcph = ip + IP_HLEN;
    w64 src_port = rxb_2(tcph, 0);
    w64 dst_port = rxb_2(tcph, 2);
    w32 seq = rxb_4(tcph, 4);
    w32 ack = rxb_4(tcph, 8);
    w8 flags = net_rxbuf[tcph + 13];
    w8 data_off = net_rxbuf[tcph + 12] >> 4;
    w64 hlen = data_off * 4;
    w64 total = rxb_2(ip, 2);
    // IP 总长字段不可信：以实际收到字节数 net_rxlen 为上限，防止后续
    // net_rxbuf[tcph+hlen+j] 越界读（远端可控）。
    w64 ip_avail = net_rxlen - ip;
    if (total > ip_avail) { total = ip_avail; }
    w64 dlen = total - IP_HLEN - hlen;
    if (dlen < 0) { dlen = 0; }
    w32 src_ip = rxb_4(ip, 12);
    w32 dst_ip = rxb_4(ip, 16);

    w64 sk = 0xFFFFFFFFFFFFFFFF;
    w64 i = 0;
    while (i < MAX_SOCK) {
        if (sk_used[i] != 0 && sk_proto[i] == IP_PROTO_TCP) {
            if (sk_local_port[i] == dst_port) { sk = i; break; }
            if (sk_rport[i] == dst_port && sk_local_port[i] == src_port && sk_raddr[i] == src_ip) { sk = i; break; }
        }
        i = i + 1;
    }
    if (sk == 0xFFFFFFFFFFFFFFFF) {
        tcp_send_rst(src_port, dst_port, seq, ack);
        return;
    }
    // 收到 ACK 即认为最后发送的未确认包已被确认，停止重传。
    if ((flags & TCP_FLAG_ACK) != 0) {
        tcp_retx_pending[sk] = 0;
    }
    w32 inc_seq = seq;
    if ((flags & TCP_FLAG_SYN) != 0) { inc_seq = inc_seq + 1; }
    if ((flags & TCP_FLAG_FIN) != 0) { inc_seq = inc_seq + 1; }

    if (tcp_state[sk] == TCP_STATE_LISTEN) {
        if ((flags & TCP_FLAG_SYN) != 0 && (flags & TCP_FLAG_ACK) == 0) {
            tcp_state[sk] = TCP_STATE_SYN_RCVD;
            tcp_seq_peer[sk] = inc_seq;
            tcp_seq_local[sk] = tcp_new_seq();
            tcp_ack_peer[sk] = seq + 1;
            sk_rport[sk] = src_port;
            sk_raddr[sk] = src_ip;
            sk_rhaddr[sk] = 0;
            w64 m = 0;
            while (m < 6) { sk_rhaddr[sk] = (sk_rhaddr[sk] << 8) | net_rxbuf[6 + m]; m = m + 1; }
            tcp_send_pkt(sk, tcp_seq_local[sk], seq + 1, TCP_FLAG_SYN | TCP_FLAG_ACK, 0, 0);
            tcp_seq_local[sk] = tcp_seq_local[sk] + 1;
        } else {
            tcp_send_rst(src_port, dst_port, seq, ack);
        }
    } else if (tcp_state[sk] == TCP_STATE_SYN_RCVD) {
        if ((flags & TCP_FLAG_ACK) != 0) {
            tcp_state[sk] = TCP_STATE_ESTABLISHED;
            tcp_seq_peer[sk] = inc_seq;
        } else if ((flags & TCP_FLAG_RST) != 0) {
            tcp_state[sk] = TCP_STATE_CLOSED;
        } else {
            tcp_send_pkt(sk, tcp_seq_local[sk], tcp_seq_peer[sk], TCP_FLAG_SYN | TCP_FLAG_ACK, 0, 0);
        }
    } else if (tcp_state[sk] == TCP_STATE_SYN_SENT) {
        if ((flags & TCP_FLAG_SYN) != 0 && (flags & TCP_FLAG_ACK) != 0) {
            tcp_state[sk] = TCP_STATE_ESTABLISHED;
            tcp_seq_peer[sk] = inc_seq;
            tcp_ack_peer[sk] = seq + 1;
            tcp_send_pkt(sk, tcp_seq_local[sk] + 1, seq + 1, TCP_FLAG_ACK, 0, 0);
        } else if ((flags & TCP_FLAG_SYN) != 0) {
            tcp_state[sk] = TCP_STATE_SYN_RCVD;
            tcp_seq_peer[sk] = inc_seq;
            tcp_ack_peer[sk] = seq + 1;
        }
    } else if (tcp_state[sk] == TCP_STATE_ESTABLISHED || tcp_state[sk] == TCP_STATE_CLOSE_WAIT) {
        if ((flags & TCP_FLAG_ACK) != 0) {
            tcp_seq_peer[sk] = ack;
        }
        if (dlen > 0 && tcp_in_len[sk] < 4096) {
            w64 j = 0;
            while (j < dlen && tcp_in_len[sk] + j < 4096) {
                tcp_in_buf[sk][tcp_in_len[sk] + j] = net_rxbuf[tcph + hlen + j];
                j = j + 1;
            }
            tcp_in_len[sk] = tcp_in_len[sk] + j;
            tcp_seq_local[sk] = tcp_seq_local[sk] + j;
            tcp_send_pkt(sk, tcp_seq_local[sk], inc_seq, TCP_FLAG_ACK, 0, 0);
        } else if ((flags & TCP_FLAG_FIN) != 0) {
            tcp_state[sk] = (tcp_state[sk] == TCP_STATE_CLOSE_WAIT) ? TCP_STATE_LAST_ACK : TCP_STATE_CLOSE_WAIT;
            tcp_seq_peer[sk] = inc_seq;
            tcp_send_pkt(sk, tcp_seq_local[sk], inc_seq, TCP_FLAG_ACK, 0, 0);
        } else if ((flags & TCP_FLAG_ACK) != 0) {
            tcp_send_pkt(sk, tcp_seq_local[sk], inc_seq, TCP_FLAG_ACK, 0, 0);
        }
    } else if (tcp_state[sk] == TCP_STATE_FIN_WAIT_1) {
        if ((flags & TCP_FLAG_ACK) != 0) {
            tcp_seq_peer[sk] = ack;
            tcp_state[sk] = TCP_STATE_FIN_WAIT_2;
        }
    } else if (tcp_state[sk] == TCP_STATE_FIN_WAIT_2) {
        if ((flags & TCP_FLAG_FIN) != 0) {
            tcp_send_pkt(sk, tcp_seq_local[sk], inc_seq, TCP_FLAG_ACK, 0, 0);
            tcp_state[sk] = TCP_STATE_CLOSED;
            tcp_state[sk] = TCP_STATE_CLOSED;
        }
    } else if (tcp_state[sk] == TCP_STATE_LAST_ACK) {
        if ((flags & TCP_FLAG_ACK) != 0) {
            tcp_state[sk] = TCP_STATE_CLOSED;
            sk_used[sk] = 0;
        }
    }
}

void tcp_send_rst(w64 src_port, w64 dst_port, w32 seq, w32 ack) {
    eth_make_hdr(sk_rhaddr[0]);
    w64 src_ip = net_local_ip;
    txb_set8(ETH_HLEN + 0, 0x45);
    txb_set8(ETH_HLEN + 1, 0);
    txb_set16(ETH_HLEN + 2, IP_HLEN + TCP_HLEN);
    txb_set16(ETH_HLEN + 4, 0);
    txb_set16(ETH_HLEN + 6, 0x4000);
    txb_set8(ETH_HLEN + 8, 64);
    txb_set8(ETH_HLEN + 9, IP_PROTO_TCP);
    txb_set16(ETH_HLEN + 10, 0);
    txb_set32(ETH_HLEN + 12, src_ip);
    txb_set32(ETH_HLEN + 16, 0);
    w32 ip_csum = ip_cksum();
    txb_set16(ETH_HLEN + 10, ip_csum);
    w64 tcph = ETH_HLEN + IP_HLEN;
    txb_set16(tcph + 0, dst_port);
    txb_set16(tcph + 2, src_port);
    txb_set32(tcph + 4, seq);
    txb_set32(tcph + 8, ack);
    txb_set8(tcph + 12, (TCP_HLEN / 4) << 4);
    txb_set8(tcph + 13, TCP_FLAG_RST | TCP_FLAG_ACK);
    txb_set16(tcph + 14, 0);
    txb_set16(tcph + 16, 0);
    txb_set16(tcph + 18, 0);
    w32 tc = tcp_cksum_tx(tcph, TCP_HLEN, src_ip, 0);
    txb_set16(tcph + 16, tc);
    net_txlen = ETH_HLEN + IP_HLEN + TCP_HLEN;
}

w64 tcp_connect(w64 sk, w64 dst_ip, w64 port) {
    if (sk >= MAX_SOCK) { return 6; }
    sk_rport[sk] = port;
    sk_raddr[sk] = dst_ip;
    tcp_seq_local[sk] = tcp_new_seq();
    tcp_state[sk] = TCP_STATE_SYN_SENT;
    tcp_send_pkt(sk, tcp_seq_local[sk], 0, TCP_FLAG_SYN, 0, 0);
    tcp_seq_local[sk] = tcp_seq_local[sk] + 1;
    while (1) {
        if (tcp_state[sk] == TCP_STATE_ESTABLISHED) { return 0; }
        if (tcp_state[sk] == TCP_STATE_CLOSED) { return 1; }
        do_yield_check();
        cpu_pause();
    }
}

w64 tcp_listen(w64 sk, w64 port) {
    if (sk >= MAX_SOCK) { return 6; }
    sk_local_port[sk] = port;
    tcp_state[sk] = TCP_STATE_LISTEN;
    tcp_seq_local[sk] = tcp_new_seq();
    return 0;
}

w64 tcp_accept(w64 sk) {
    if (sk >= MAX_SOCK) { return 6; }
    while (1) {
        if (tcp_state[sk] == TCP_STATE_ESTABLISHED) { return 0; }
        if (tcp_state[sk] == TCP_STATE_CLOSED) { return 1; }
        do_yield_check();
        cpu_pause();
    }
}

w64 tcp_send(w64 sk, w64 buf, w64 len) {
    if (sk >= MAX_SOCK) { return 6; }
    if (tcp_state[sk] != TCP_STATE_ESTABLISHED) { return 7; }
    if (len > 1024) { len = 1024; }
    w64 i = 0;
    while (i < len) {
        tcp_out_buf[sk][tcp_out_len[sk] + i] = mem8(buf + i);
        i = i + 1;
    }
    tcp_out_len[sk] = tcp_out_len[sk] + len;
    w64 to_send = tcp_out_len[sk];
    w64 chunk = to_send > 1024 ? 1024 : to_send;
    if (tcp_out_len[sk] > 0) {
        tcp_send_pkt(sk, tcp_seq_local[sk], tcp_seq_peer[sk], TCP_FLAG_PSH | TCP_FLAG_ACK,
                     &tcp_out_buf[sk][0], chunk);
        tcp_seq_local[sk] = tcp_seq_local[sk] + chunk;
        tcp_out_len[sk] = 0;
    }
    return len;
}

w64 tcp_recv(w64 sk, w64 buf, w64 maxlen) {
    if (sk >= MAX_SOCK) { return 6; }
    if (tcp_state[sk] != TCP_STATE_ESTABLISHED && tcp_state[sk] != TCP_STATE_CLOSE_WAIT) { return 7; }
    if (tcp_in_len[sk] == 0) { return 0; }
    w64 take = tcp_in_len[sk] > maxlen ? maxlen : tcp_in_len[sk];
    w64 i = 0;
    while (i < take) {
        mem8(buf + i, tcp_in_buf[sk][i]);
        i = i + 1;
    }
    w64 j = take;
    while (j < tcp_in_len[sk]) {
        tcp_in_buf[sk][j - take] = tcp_in_buf[sk][j];
        j = j + 1;
    }
    tcp_in_len[sk] = tcp_in_len[sk] - take;
    return take;
}

w64 tcp_close(w64 sk) {
    if (sk >= MAX_SOCK) { return 6; }
    if (tcp_state[sk] == TCP_STATE_ESTABLISHED) {
        tcp_send_pkt(sk, tcp_seq_local[sk], tcp_seq_peer[sk], TCP_FLAG_FIN | TCP_FLAG_ACK, 0, 0);
        tcp_seq_local[sk] = tcp_seq_local[sk] + 1;
        tcp_state[sk] = TCP_STATE_FIN_WAIT_1;
    } else if (tcp_state[sk] == TCP_STATE_CLOSE_WAIT) {
        tcp_send_pkt(sk, tcp_seq_local[sk], tcp_seq_peer[sk], TCP_FLAG_FIN | TCP_FLAG_ACK, 0, 0);
        tcp_seq_local[sk] = tcp_seq_local[sk] + 1;
        tcp_state[sk] = TCP_STATE_LAST_ACK;
    } else {
        tcp_state[sk] = TCP_STATE_CLOSED;
        sk_used[sk] = 0;
        tcp_retx_pending[sk] = 0;
    }
    return 0;
}

// TCP 重传定时器：由时钟中断周期调用，扫描未确认包并超时重传。
// 超时未获 ACK 则重发最近一个 SYN/FIN/数据包；超过上限复位连接。
void tcp_retx_timer() {
    w64 i = 0;
    while (i < MAX_SOCK) {
        if (tcp_retx_pending[i] == 1 && sk_used[i] != 0) {
            if (tick_count - tcp_retx_tick[i] >= TCP_RETX_TIMEOUT) {
                tcp_retx_count[i] = tcp_retx_count[i] + 1;
                if (tcp_retx_count[i] > TCP_RETX_MAX) {
                    tcp_state[i] = TCP_STATE_CLOSED;
                    tcp_retx_pending[i] = 0;
                    sk_used[i] = 0;
                    serial_puts("[tcp] retx give up sk=");
                    serial_hex(i); serial_crlf();
                } else {
                    tcp_retx_tick[i] = tick_count;
                    if (tcp_retx_dlen[i] > 0 && i < 32) {
                        tcp_send_pkt(i, tcp_retx_seq[i], tcp_retx_ack[i],
                                     tcp_retx_flags[i], &tcp_retx_data[i][0], tcp_retx_dlen[i]);
                    } else {
                        tcp_send_pkt(i, tcp_retx_seq[i], tcp_retx_ack[i],
                                     tcp_retx_flags[i], 0, 0);
                    }
                }
            }
        }
        i = i + 1;
    }
}

// ============================================================
// [EXECUTIVE] Network Manager 代理（正向 / 反向）
// 9. proxy：内核级 TCP 转发器，由主循环 proxy_poll 非阻塞驱动。
//   正向代理 PROXY_FORWARD(1)：客户端先发言，代理缓存首段数据后向后端建连并透传。
//   反向代理 PROXY_REVERSE(2)：客户端连入即向后端建连，双向透明转发。
//   目标由配置指定（内核无 DNS / HTTP 解析），wnet 经 SYS_PROXY_* 创建/停止/查询。
// ============================================================
w64 PROXY_FORWARD = 1;
w64 PROXY_REVERSE = 2;

w64 MAX_PROXY = 8;
w64 px_used[8];
w64 px_type[8];
w64 px_listen_port[8];
w64 px_listen_sk[8];
w64 px_target_ip[8];
w64 px_target_port[8];
w64 px_backend_sk[8];
w64 px_state[8];
w64 px_pend_len[8];
w8  px_pend[8][1024];

w64 PROXY_ST_LISTENING = 1;
w64 PROXY_ST_FORWARD_WAIT = 2;
w64 PROXY_ST_BACKEND_CONNECTING = 3;
w64 PROXY_ST_RELAYING = 4;

// 非阻塞发起 TCP 连接：发 SYN 进入 SYN_SENT，由 tcp_handle 在收包时推进。
w64 tcp_connect_begin(w64 sk, w64 dst_ip, w64 port) {
    sk_rport[sk] = port;
    sk_raddr[sk] = dst_ip;
    tcp_seq_local[sk] = tcp_new_seq();
    tcp_state[sk] = TCP_STATE_SYN_SENT;
    tcp_send_pkt(sk, tcp_seq_local[sk], 0, TCP_FLAG_SYN, 0, 0);
    tcp_seq_local[sk] = tcp_seq_local[sk] + 1;
    return 0;
}

// 复位代理连接：释放后端 socket，监听 socket 复用并重新 LISTEN。
void proxy_reset(w64 id) {
    w64 lsk = px_listen_sk[id];
    w64 bsk = px_backend_sk[id];
    tcp_state[lsk] = TCP_STATE_CLOSED;
    tcp_retx_pending[lsk] = 0;
    tcp_in_len[lsk] = 0;
    tcp_out_len[lsk] = 0;
    sk_rport[lsk] = 0;
    sk_raddr[lsk] = 0;
    if (bsk != 0xFFFFFFFFFFFFFFFF) {
        tcp_state[bsk] = TCP_STATE_CLOSED;
        tcp_retx_pending[bsk] = 0;
        sk_used[bsk] = 0;
    }
    px_backend_sk[id] = 0xFFFFFFFFFFFFFFFF;
    px_pend_len[id] = 0;
    sk_used[lsk] = 1;
    sk_proto[lsk] = IP_PROTO_TCP;
    sk_local_port[lsk] = 0;
    tcp_listen(lsk, px_listen_port[id]);
    px_state[id] = PROXY_ST_LISTENING;
}

w64 proxy_start(w64 type, w64 listen_port, w64 target_ip, w64 target_port) {
    w64 id = 0;
    w64 sk = 0;
    while (id < MAX_PROXY) {
        if (px_used[id] == 0) { break; }
        id = id + 1;
    }
    if (id >= MAX_PROXY) { return 0xFFFFFFFFFFFFFFFF; }
    sk = socket(2, IP_PROTO_TCP);
    if (sk == 0xFFFFFFFFFFFFFFFF) { return 0xFFFFFFFFFFFFFFFF; }
    px_used[id] = 1;
    px_type[id] = type;
    px_listen_port[id] = listen_port;
    px_listen_sk[id] = sk;
    px_target_ip[id] = target_ip;
    px_target_port[id] = target_port;
    px_backend_sk[id] = 0xFFFFFFFFFFFFFFFF;
    px_pend_len[id] = 0;
    px_state[id] = PROXY_ST_LISTENING;
    tcp_listen(sk, listen_port);
    return id;
}

w64 proxy_stop(w64 id) {
    w64 lsk = 0;
    w64 bsk = 0;
    if (id >= MAX_PROXY || px_used[id] == 0) { return 1; }
    lsk = px_listen_sk[id];
    bsk = px_backend_sk[id];
    tcp_state[lsk] = TCP_STATE_CLOSED;
    tcp_retx_pending[lsk] = 0;
    sk_used[lsk] = 0;
    if (bsk != 0xFFFFFFFFFFFFFFFF) {
        tcp_state[bsk] = TCP_STATE_CLOSED;
        tcp_retx_pending[bsk] = 0;
        sk_used[bsk] = 0;
    }
    px_used[id] = 0;
    px_state[id] = 0;
    return 0;
}

w64 proxy_stat(w64 id) {
    if (id >= MAX_PROXY || px_used[id] == 0) { return 0; }
    return px_state[id];
}

// 双向转发客户端↔后端，任一端关闭则复位重听。
void proxy_relay(w64 id) {
    w64 lsk = px_listen_sk[id];
    w64 bsk = px_backend_sk[id];
    w8 buf[1024];
    w64 n = 0;
    if (tcp_state[lsk] == TCP_STATE_CLOSED || tcp_state[bsk] == TCP_STATE_CLOSED ||
        tcp_state[lsk] == TCP_STATE_CLOSE_WAIT || tcp_state[bsk] == TCP_STATE_CLOSE_WAIT) {
        proxy_reset(id);
    } else {
        n = tcp_recv(lsk, &buf[0], 1024);
        if (n > 0 && n < 1024) { tcp_send(bsk, &buf[0], n); }
        n = tcp_recv(bsk, &buf[0], 1024);
        if (n > 0 && n < 1024) { tcp_send(lsk, &buf[0], n); }
    }
}

// 代理驱动：主循环非阻塞轮询，推进每个代理的连接/转发状态机。
void proxy_poll() {
    w64 id = 0;
    w64 lsk = 0;
    w64 bsk = 0;
    w64 n = 0;
    while (id < MAX_PROXY) {
        if (px_used[id] == 0) { id = id + 1; continue; }
        lsk = px_listen_sk[id];
        bsk = px_backend_sk[id];
        if (px_state[id] == PROXY_ST_LISTENING) {
            if (tcp_state[lsk] == TCP_STATE_ESTABLISHED) {
                if (px_type[id] == PROXY_FORWARD) {
                    px_pend_len[id] = 0;
                    px_state[id] = PROXY_ST_FORWARD_WAIT;
                } else {
                    bsk = socket(2, IP_PROTO_TCP);
                    px_backend_sk[id] = bsk;
                    tcp_connect_begin(bsk, px_target_ip[id], px_target_port[id]);
                    px_state[id] = PROXY_ST_BACKEND_CONNECTING;
                }
            } else if (tcp_state[lsk] == TCP_STATE_CLOSED) {
                proxy_reset(id);
            }
        } else if (px_state[id] == PROXY_ST_FORWARD_WAIT) {
            n = tcp_recv(lsk, &px_pend[id][0], 1024);
            if (n > 0) {
                px_pend_len[id] = n;
                bsk = socket(2, IP_PROTO_TCP);
                px_backend_sk[id] = bsk;
                tcp_connect_begin(bsk, px_target_ip[id], px_target_port[id]);
                px_state[id] = PROXY_ST_BACKEND_CONNECTING;
            } else if (tcp_state[lsk] == TCP_STATE_CLOSED) {
                proxy_reset(id);
            }
        } else if (px_state[id] == PROXY_ST_BACKEND_CONNECTING) {
            if (tcp_state[bsk] == TCP_STATE_ESTABLISHED) {
                if (px_pend_len[id] > 0) {
                    tcp_send(bsk, &px_pend[id][0], px_pend_len[id]);
                    px_pend_len[id] = 0;
                }
                px_state[id] = PROXY_ST_RELAYING;
            } else if (tcp_state[bsk] == TCP_STATE_CLOSED) {
                proxy_reset(id);
            }
        } else if (px_state[id] == PROXY_ST_RELAYING) {
            proxy_relay(id);
        }
        id = id + 1;
    }
}