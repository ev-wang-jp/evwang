// wit/src/gitproto.w -- git smart protocol 的 pkt-line 报文解析
//
// pkt-line 格式：每一行 = "XXXX" (4 位十六进制长度，含自身 4 字节) + 数据
//   例： "001e# service=git-upload-pack\n"  → 长度 0x1e=30
//   "0000" =  flush 包（分隔符）
// 只做最小解析：从 info/refs 响应里提取每个 ref 的 SHA1 + 名字。

import http;
import packfile;

// 解析十六进制字符为 0-15
w32 _gp_hd(w8 c) {
    if (c >= 48 && c <= 57) { return c - 48; }
    if (c >= 97 && c <= 102) { return c - 87; }
    if (c >= 65 && c <= 70) { return c - 55; }
    return 0;
}

// 读 4 位 hex 长度（pkt-line 头）
w32 _gp_len(wstring p) {
    return _gp_hd(p[0]) * 4096 + _gp_hd(p[1]) * 256 + _gp_hd(p[2]) * 16 + _gp_hd(p[3]);
}

// 提取出的 ref 存进持久并行数组（W 无二维数组，用扁平 arena）
w32 _gp_ref_count = 0;
w8 _gp_sha_store[64][41];
w8 _gp_name_store[64][200];

// 解析 info/refs 响应体：
//   body 形如:
//     001f# service=git-upload-pack\n   (capability 行)
//     0000                               (flush)
//     0039<40hex-sha> <ref-name>\0<capabilities>\n
//     003c<40hex-sha> <ref-name>...\n
//     0000
// 返回 ref 条数
w32 gitproto_parse_refs(wstring body, w32 bodylen) {
    _gp_ref_count = 0;
    w32 pos = 0;
    // 跳过 service 声明行 + flush
    w32 first = _gp_len(body);
    pos = first;
    if (pos + 4 <= bodylen && body[pos] == '0' && body[pos + 1] == '0' && body[pos + 2] == '0' && body[pos + 3] == '0') {
        pos = pos + 4;
    }
    while (pos + 4 <= bodylen && _gp_ref_count < 64) {
        w32 ln = _gp_len(body + pos);
        if (ln == 0) { break; }
        wstring line = body + pos + 4;
        // 前 40 字符 SHA1
        w32 k = 0;
        while (k < 40) {
            _gp_sha_store[_gp_ref_count][k] = line[k];
            k = k + 1;
        }
        _gp_sha_store[_gp_ref_count][40] = 0;
        // 空格后 ref 名（到 \0 / \n / 空格）
        w32 rp = 41;
        w32 ni = 0;
        while (line[rp] != 0 && line[rp] != 10 && line[rp] != 32 && ni < 199) {
            _gp_name_store[_gp_ref_count][ni] = line[rp];
            rp = rp + 1;
            ni = ni + 1;
        }
        _gp_name_store[_gp_ref_count][ni] = 0;
        _gp_ref_count = _gp_ref_count + 1;
        pos = pos + ln;
    }
    return _gp_ref_count;
}

// ===== clone 命令 =====

w8 _gp_host[200];
w8 _gp_path[300];

// 解析 "http://host/path" 或 "https://host/path"。返回 0 成功
w64 _gp_parse_url(wstring url) {
    w32 i = 0;
    if (url[0] == 'h' && url[1] == 't' && url[2] == 't' && url[3] == 'p') {
        i = 4;
        if (url[i] == 's') { i = i + 1; }
        i = i + 3;
    }
    w32 hi = 0;
    while (url[i] != 0 && url[i] != '/' && hi < 199) {
        _gp_host[hi] = url[i];
        hi = hi + 1; i = i + 1;
    }
    _gp_host[hi] = 0;
    w32 pi = 0;
    if (url[i] == '/') {
        while (url[i] != 0 && pi < 299) {
            _gp_path[pi] = url[i];
            pi = pi + 1; i = i + 1;
        }
    }
    _gp_path[pi] = 0;
    if (hi == 0) { return -1; }
    return 0;
}

// 写 4 位 hex pkt-line 长度头
w32 _gp_putlen(w32 n, wstring buf) {
    w8 hex[16];
    _hc_cpy("0123456789abcdef", hex);
    buf[0] = hex[(n >> 12) & 15];
    buf[1] = hex[(n >> 8) & 15];
    buf[2] = hex[(n >> 4) & 15];
    buf[3] = hex[n & 15];
    return 4;
}

// wit clone <http-url>：拉取对象库（明文 HTTP，HTTPS 需 TLS 暂不支持）
w64 cmd_clone(w32 argc, wstring argv) {
    if (argc < 3) {
        println("usage: wit clone <http-url>");
        return 1;
    }
    if (_gp_parse_url(argv[2]) != 0) {
        println("wit: bad url");
        return 1;
    }

    w8 refsurl[500];
    w32 ri = _hc_cpy(_gp_path, refsurl);
    refsurl[ri] = '/'; ri = ri + 1;
    ri = ri + _hc_cpy("info/refs?service=git-upload-pack", refsurl + ri);
    refsurl[ri] = 0;

    w32 blen = http_get(_gp_host, 80, refsurl);
    if (blen <= 0) { println("wit: info/refs failed"); return 1; }
    if (_http_status != 200) { println("wit: http error"); return 1; }

    w32 nref = gitproto_parse_refs(_http_buf + _http_body_off, blen);
    if (nref <= 0) { println("wit: no refs"); return 1; }

    w8 sha41[41];
    w32 k = 0;
    while (k < 40) { sha41[k] = _gp_sha_store[0][k]; k = k + 1; }
    sha41[40] = 0;

    w8 body[600];
    w32 bp = 0;
    _gp_putlen(69, body + bp); bp = bp + 4;
    bp = bp + _hc_cpy("want ", body + bp);
    k = 0; while (k < 40) { body[bp] = sha41[k]; bp = bp + 1; k = k + 1; }
    bp = bp + _hc_cpy(" multi_ack_detailed\n", body + bp);
    body[bp] = '0'; body[bp+1] = '0'; body[bp+2] = '0'; body[bp+3] = '0'; bp = bp + 4;
    _gp_putlen(9, body + bp); bp = bp + 4;
    body[bp] = 'd'; body[bp+1] = 'o'; body[bp+2] = 'n'; body[bp+3] = 'e'; body[bp+4] = 10; bp = bp + 5;

    w8 postpath[500];
    w32 pi = _hc_cpy(_gp_path, postpath);
    postpath[pi] = '/'; pi = pi + 1;
    pi = pi + _hc_cpy("git-upload-pack", postpath + pi);
    postpath[pi] = 0;

    w32 rlen = http_post(_gp_host, 80, postpath, body, bp);
    if (rlen <= 0) { println("wit: upload-pack failed"); return 1; }

    wstring bstart = _http_buf + _http_body_off;
    w32 packoff = 0;
    w32 bi = 0;
    while (bi + 3 < rlen) {
        if (bstart[bi] == 'P' && bstart[bi+1] == 'A' && bstart[bi+2] == 'C' && bstart[bi+3] == 'K') {
            packoff = bi;
            bi = rlen;
        }
        bi = bi + 1;
    }
    if (packoff == 0 && bstart[0] != 'P') { println("wit: no pack in response"); return 1; }

    w32 nw = pk_extract(bstart + packoff, rlen - packoff);
    if (nw < 0) { println("wit: pack extract failed"); return 1; }

    println("wit: clone ok, objects fetched");
    return 0;
}
