// wit/src/gitproto.w -- git smart protocol 的 pkt-line 报文解析
//
// pkt-line 格式：每一行 = "XXXX" (4 位十六进制长度，含自身 4 字节) + 数据
//   例： "001e# service=git-upload-pack\n"  → 长度 0x1e=30
//   "0000" =  flush 包（分隔符）
// 只做最小解析：从 info/refs 响应里提取每个 ref 的 SHA1 + 名字。

import http;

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