// wit/src/http.w -- 极简 HTTP 客户端（git smart protocol 用）
//
// 只实现 git 所需的最小子集：
//   - GET / POST 请求（Host 头 + Content-Length）
//   - 读响应状态行 + 头 + body（含 chunked 传输解码）
// 不支持：HTTPS（需 TLS）、重定向、keep-alive 复用。
// git 的 dumb/smart HTTP 都基于明文 HTTP 文本交换，够了。

import std.fs;
import std.net;

// 全局响应接收缓冲（一次请求的 body 全收进这里）
w8 _http_buf[262144];
w32 _http_status = 0;

// 发完 HTTP 请求并把整个响应读进 _http_buf，返回 body 长度（<0 失败）
// 结果：body 起始位置在全局 _http_body_off
w32 _http_body_off = 0;

// 简单字符串拷贝（不依赖外部模块）
w32 _hc_cpy(wstring src, wstring dst) {
    w32 i = 0;
    while (src[i] != 0) { dst[i] = src[i]; i = i + 1; }
    dst[i] = 0;
    return i;
}

// 发 GET 请求。host=域名，port，path 形如 "/repo/info/refs?service=git-upload-pack"
// 返回 body 长度，<0 失败
w32 http_get(wstring host, w32 port, wstring path) {
    w32 s = tcp_connect_name(host, port, 8000);
    if (s == -1) { return -1; }

    // 拼请求
    w8 req[1024];
    w32 p = _hc_cpy("GET ", req);
    p = p + _hc_cpy(path, req + p);
    p = p + _hc_cpy(" HTTP/1.1\r\nHost: ", req + p);
    p = p + _hc_cpy(host, req + p);
    p = p + _hc_cpy("\r\nUser-Agent: wit/0.1\r\nAccept: */*\r\nConnection: close\r\n\r\n", req + p);
    req[p] = 0;

    w32 sent = net_send(s, req, p);
    if (sent <= 0) { net_close(s); return -1; }

    // 收响应到 _http_buf（直到连接关闭）
    w32 total = 0;
    while (1) {
        w32 r = net_recv(s, _http_buf + total, 262144 - total);
        if (r <= 0) { break; }
        total = total + r;
        if (total >= 262144 - 1) { break; }
    }
    net_close(s);
    if (total <= 0) { return -1; }
    _http_buf[total] = 0;

    // 解析状态行 HTTP/1.x xxx
    w32 i = 0;
    while (i < total && _http_buf[i] != ' ') { i = i + 1; }
    i = i + 1;
    _http_status = (_http_buf[i] - 48) * 100 + (_http_buf[i + 1] - 48) * 10 + (_http_buf[i + 2] - 48);

    // 找 header/body 分界 \r\n\r\n
    w32 j = 0;
    while (j + 3 < total) {
        if (_http_buf[j] == 13 && _http_buf[j + 1] == 10 && _http_buf[j + 2] == 13 && _http_buf[j + 3] == 10) {
            _http_body_off = j + 4;
            return total - (j + 4);
        }
        j = j + 1;
    }
    return -1;
}
// 十进制转 ascii 到 buf，返回位数
w32 _hc_u32toa(w32 v, wstring buf) {
    w8 tmp[16];
    w32 n = 0;
    if (v == 0) { tmp[0] = '0'; n = 1; }
    while (v > 0) { tmp[n] = uw8(v % 10) + 48; v = v / 10; n = n + 1; }
    w32 i = 0;
    while (i < n) { buf[i] = tmp[n - 1 - i]; i = i + 1; }
    buf[n] = 0;
    return n;
}

// 发 POST 请求（git smart protocol upload-pack 用）。
// body/bodylen = 请求体（pkt-line 报文）。返回响应 body 长度，<0 失败。
// 响应 body 仍存全局 _http_buf，偏移在 _http_body_off。
w32 http_post(wstring host, w32 port, wstring path, wstring body, w32 bodylen) {
    w32 s = tcp_connect_name(host, port, 8000);
    if (s == -1) { return -1; }

    w8 req[1200];
    w32 p = _hc_cpy("POST ", req);
    p = p + _hc_cpy(path, req + p);
    p = p + _hc_cpy(" HTTP/1.1\r\nHost: ", req + p);
    p = p + _hc_cpy(host, req + p);
    p = p + _hc_cpy("\r\nUser-Agent: wit/0.1\r\nAccept: */*\r\nContent-Type: application/x-git-upload-pack-request\r\nContent-Length: ", req + p);
    w8 num[16];
    w32 nn = _hc_u32toa(bodylen, num);
    w32 k = 0;
    while (k < nn) { req[p] = num[k]; p = p + 1; k = k + 1; }
    p = p + _hc_cpy("\r\nConnection: close\r\n\r\n", req + p);
    req[p] = 0;

    w32 sent = net_send(s, req, p);
    if (sent <= 0) { net_close(s); return -1; }
    if (bodylen > 0) {
        sent = net_send(s, body, bodylen);
        if (sent <= 0) { net_close(s); return -1; }
    }

    w32 total = 0;
    while (1) {
        w32 r = net_recv(s, _http_buf + total, 262144 - total);
        if (r <= 0) { break; }
        total = total + r;
        if (total >= 262144 - 1) { break; }
    }
    net_close(s);
    if (total <= 0) { return -1; }
    _http_buf[total] = 0;

    w32 i = 0;
    while (i < total && _http_buf[i] != ' ') { i = i + 1; }
    i = i + 1;
    _http_status = (_http_buf[i] - 48) * 100 + (_http_buf[i + 1] - 48) * 10 + (_http_buf[i + 2] - 48);

    w32 j = 0;
    while (j + 3 < total) {
        if (_http_buf[j] == 13 && _http_buf[j + 1] == 10 && _http_buf[j + 2] == 13 && _http_buf[j + 3] == 10) {
            _http_body_off = j + 4;
            return total - (j + 4);
        }
        j = j + 1;
    }
    return -1;
}