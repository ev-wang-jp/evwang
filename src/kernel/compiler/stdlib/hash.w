// std/hash.w — 标准库：摘要与编码
// 纯 w 实现，跨平台，零平台依赖，无动态内存（全部静态全局缓冲）。
// 提供 SHA-256 / HMAC-SHA256 / Base64 / 十六进制编码。
// 注意：模块间可能重名的工具函数统一加前缀 _，避免合并后符号冲突。

// ===== SHA-256 内部状态（全局静态分配）=====
uw8 _hbuf[64];     // 分块缓冲
w32 _hbpos;        // 缓冲内已填字节数
uw64 _hbits;       // 已处理字节总数
uw32 _H[8];        // 哈希状态
uw32 _K[64];       // 轮常量
w32 _Kok;          // 常量是否已填充

// 逻辑右移包装（无符号，右移不变量）
uw32 _shr(uw32 v, w32 n) { return v >> n; }

// 旋转右移（无依赖实现，与 bit.w rotr 等价，但模块自包含）
uw32 _ror(uw32 v, w32 n) {
    n = n & 31;
    if (n == 0) return v;
    return (v >> n) | (v << (32 - n));
}

// 填充 SHA-256 轮常量（仅首次执行）
wvoid _Kinit() {
    w32 i = 0;
    if (_Kok != 0) return;
    _K[0]  = 0x428a2f98; _K[1] = 0x71374491; _K[2] = 0xb5c0fbcf; _K[3] = 0xe9b5dba5;
    _K[4]  = 0x3956c25b; _K[5] = 0x59f111f1; _K[6] = 0x923f82a4; _K[7] = 0xab1c5ed5;
    _K[8]  = 0xd807aa98; _K[9] = 0x12835b01; _K[10] = 0x243185be; _K[11] = 0x550c7dc3;
    _K[12] = 0x72be5d74; _K[13] = 0x80deb1fe; _K[14] = 0x9bdc06a7; _K[15] = 0xc19bf174;
    _K[16] = 0xe49b69c1; _K[17] = 0xefbe4786; _K[18] = 0x0fc19dc6; _K[19] = 0x240ca1cc;
    _K[20] = 0x2de92c6f; _K[21] = 0x4a7484aa; _K[22] = 0x5cb0a9dc; _K[23] = 0x76f988da;
    _K[24] = 0x983e5152; _K[25] = 0xa831c66d; _K[26] = 0xb00327c8; _K[27] = 0xbf597fc7;
    _K[28] = 0xc6e00bf3; _K[29] = 0xd5a79147; _K[30] = 0x06ca6351; _K[31] = 0x14292967;
    _K[32] = 0x27b70a85; _K[33] = 0x2e1b2138; _K[34] = 0x4d2c6dfc; _K[35] = 0x53380d13;
    _K[36] = 0x650a7354; _K[37] = 0x766a0abb; _K[38] = 0x81c2c92e; _K[39] = 0x92722c85;
    _K[40] = 0xa2bfe8a1; _K[41] = 0xa81a664b; _K[42] = 0xc24b8b70; _K[43] = 0xc76c51a3;
    _K[44] = 0xd192e819; _K[45] = 0xd6990624; _K[46] = 0xf40e3585; _K[47] = 0x106aa070;
    _K[48] = 0x19a4c116; _K[49] = 0x1e376c08; _K[50] = 0x2748774c; _K[51] = 0x34b0bcb5;
    _K[52] = 0x391c0cb3; _K[53] = 0x4ed8aa4a; _K[54] = 0x5b9cca4f; _K[55] = 0x682e6ff3;
    _K[56] = 0x748f82ee; _K[57] = 0x78a5636f; _K[58] = 0x84c87814; _K[59] = 0x8cc70208;
    _K[60] = 0x90befffa; _K[61] = 0xa4506ceb; _K[62] = 0xbef9a3f7; _K[63] = 0xc67178f2;
    _Kok = 1;
}

// 压缩 _hbuf[64] 一整个块（512 位）到 _H
wvoid _Hcompress() {
    uw32 w[64];
    w32 t = 0;
    w32 i = 0;
    while (i < 16) {
        w[i] = (uw32(_hbuf[i * 4]) << 24) | (uw32(_hbuf[i * 4 + 1]) << 16)
             | (uw32(_hbuf[i * 4 + 2]) << 8) | (uw32(_hbuf[i * 4 + 3]) & 0xff);
        i = i + 1;
    }
    t = 16;
    while (t < 64) {
        uw32 s0 = _ror(w[t - 15], 7) ^ _ror(w[t - 15], 18) ^ _shr(w[t - 15], 3);
        uw32 s1 = _ror(w[t - 2], 17) ^ _ror(w[t - 2], 19) ^ _shr(w[t - 2], 10);
        w[t] = w[t - 16] + s0 + w[t - 7] + s1;
        t = t + 1;
    }
    uw32 a = _H[0]; uw32 b = _H[1]; uw32 c = _H[2]; uw32 d = _H[3];
    uw32 e = _H[4]; uw32 f = _H[5]; uw32 g = _H[6]; uw32 h = _H[7];
    t = 0;
    while (t < 64) {
        uw32 S1 = _ror(e, 6) ^ _ror(e, 11) ^ _ror(e, 25);
        uw32 ch = (e & f) ^ ((~e) & g);
        uw32 t1 = h + S1 + ch + _K[t] + w[t];
        uw32 S0 = _ror(a, 2) ^ _ror(a, 13) ^ _ror(a, 22);
        uw32 maj = (a & b) ^ (a & c) ^ (b & c);
        uw32 t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
        t = t + 1;
    }
    _H[0] = _H[0] + a; _H[1] = _H[1] + b; _H[2] = _H[2] + c; _H[3] = _H[3] + d;
    _H[4] = _H[4] + e; _H[5] = _H[5] + f; _H[6] = _H[6] + g; _H[7] = _H[7] + h;
}

// 重置哈希状态并准备轮常量
wvoid _Hinit() {
    _H[0] = 0x6a09e667; _H[1] = 0xbb67ae85; _H[2] = 0x3c6ef372; _H[3] = 0xa54ff53a;
    _H[4] = 0x510e527f; _H[5] = 0x9b05688c; _H[6] = 0x1f83d9ab; _H[7] = 0x5be0cd19;
    _hbpos = 0;
    _hbits = 0;
    if (_Kok == 0) _Kinit();
}

// 从 d 地址喂入 len 字节，满一整个块即压缩
wvoid _Hfeed(wptr d, w32 len) {
    w32 i = 0;
    while (i < len) {
        _hbuf[_hbpos] = mem8(uw64(d) + i);
        _hbpos = _hbpos + 1;
        if (_hbpos == 64) { _Hcompress(); _hbpos = 0; }
        i = i + 1;
    }
    _hbits = _hbits + uw64(len);
}

// 收尾（padding + 位长）并输出 32 字节摘要到 dst
wvoid _Hfinal(uw8 dst[]) {
    uw64 bitlen = _hbits * 8;
    _hbuf[_hbpos] = 0x80;
    _hbpos = _hbpos + 1;
    // 若剩余不足 8 字节放位长，则先把本块补满并压缩
    if (_hbpos > 56) {
        while (_hbpos < 64) { _hbuf[_hbpos] = 0; _hbpos = _hbpos + 1; }
        _Hcompress();
        _hbpos = 0;
    }
    // 补 0 到位置 56，随后 8 字节大端位长
    while (_hbpos < 56) { _hbuf[_hbpos] = 0; _hbpos = _hbpos + 1; }
    w32 k = 0;
    while (k < 8) {
        w32 sh = 56 - k * 8;
        _hbuf[56 + k] = uw8((bitlen >> sh) & 0xff);
        k = k + 1;
    }
    _Hcompress();
    w32 i = 0;
    while (i < 8) {
        uw32 vv = _H[i];
        dst[i * 4]     = uw8(_shr(vv, 24) & 0xff);
        dst[i * 4 + 1] = uw8(_shr(vv, 16) & 0xff);
        dst[i * 4 + 2] = uw8(_shr(vv, 8) & 0xff);
        dst[i * 4 + 3] = uw8(vv & 0xff);
        i = i + 1;
    }
}

// ===== 公共 API =====

// SHA-256：摘要 32 字节写进 dst[32]
wvoid sha256(wstring data, w32 len, uw8 dst[]) {
    _Hinit();
    _Hfeed(wptr(data), len);
    _Hfinal(dst);
}

// HMAC-SHA256：key 与 msg 两段拼接，输出 32 字节
wvoid hmac_sha256(wstring key, w32 keyLen, wstring msg, w32 msgLen, uw8 dst[]) {
    uw8 kp[64];
    uw8 ip[64];
    uw8 op[64];
    uw8 md[32];
    w32 i = 0;
    if (_Kok == 0) _Kinit();
    while (i < 64) { kp[i] = 0; i = i + 1; }
    if (keyLen > 64) {
        sha256(key, keyLen, md);
        i = 0;
        while (i < 32) { kp[i] = md[i]; i = i + 1; }
    } else {
        i = 0;
        while (i < keyLen) { kp[i] = key[i]; i = i + 1; }
    }
    i = 0;
    while (i < 64) {
        ip[i] = uw8(kp[i] ^ 0x36);
        op[i] = uw8(kp[i] ^ 0x5c);
        i = i + 1;
    }
    // 内层 SHA256(ipad || msg)
    _Hinit();
    _Hfeed(wptr(ip), 64);
    _Hfeed(wptr(msg), msgLen);
    _Hfinal(md);
    // 外层 SHA256(opad || 内层摘要)
    _Hinit();
    _Hfeed(wptr(op), 64);
    _Hfeed(wptr(md), 32);
    _Hfinal(dst);
}

// ===== Base64 =====

// Base64 编码（无换行），返回写入字符数（不含 \0）；缓冲区不足返回 -1
w32 base64_encode(wstring data, w32 len, wstring dst, w32 dstSize) {
    wstring t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    w32 i = 0;
    w32 o = 0;
    while (i < len) {
        uw8 a = data[i];
        uw8 b = 0;
        uw8 c = 0;
        if (i + 1 < len) b = data[i + 1];
        if (i + 2 < len) c = data[i + 2];
        if (o + 4 >= dstSize) return -1;
        dst[o]     = t[uw32(a) >> 2];
        dst[o + 1] = t[((uw32(a) & 3) << 4) | (uw32(b) >> 4)];
        if (i + 1 < len)
            dst[o + 2] = t[((uw32(b) & 15) << 2) | (uw32(c) >> 6)];
        else
            dst[o + 2] = 61;   // '='
        if (i + 2 < len)
            dst[o + 3] = t[uw32(c) & 63];
        else
            dst[o + 3] = 61;   // '='
        o = o + 4;
        i = i + 3;
    }
    dst[o] = 0;
    return o;
}

// Base64 解码，返回实际字节数；非法输入或缓冲区不足返回 -1
w32 base64_decode(wstring b64, wstring dst, w32 dstSize) {
    w32 i = 0;
    w32 o = 0;
    while (b64[i] != 0) {
        w32 v0 = _b64v(b64[i]);
        w32 v1 = _b64v(b64[i + 1]);
        w32 v2 = _b64v(b64[i + 2]);
        w32 v3 = _b64v(b64[i + 3]);
        if (b64[i + 2] == 61) v2 = 0;
        if (b64[i + 3] == 61) v3 = 0;
        if (v0 < 0 || v1 < 0 || v2 < 0 || v3 < 0) return -1;
        if (o + 3 > dstSize) return -1;
        dst[o]     = (v0 << 2) | (v1 >> 4);
        dst[o + 1] = ((v1 & 15) << 4) | (v2 >> 2);
        dst[o + 2] = ((v2 & 3) << 6) | v3;
        if (b64[i + 2] == 61 && b64[i + 3] == 61) o = o + 1;
        else if (b64[i + 3] == 61) o = o + 2;
        else o = o + 3;
        i = i + 4;
        if (b64[i - 1] == 61) break;
    }
    dst[o] = 0;
    return o;
}

// Base64 字符 → 6bit 值（'=' 也允许，由调用方处理）；非法返回 -1
w32 _b64v(w32 c) {
    if (c == 0) return -1;
    if (c >= 65 && c <= 90) return c - 65;
    if (c >= 97 && c <= 122) return c - 97 + 26;
    if (c >= 48 && c <= 57) return c - 48 + 52;
    if (c == 43) return 62;   // '+'
    if (c == 47) return 63;   // '/'
    if (c == 61) return 0;    // '='
    return -1;
}

// ===== 十六进制编码 =====

// 单个字节 → 两位小写十六进制并追加到 dst；返回 2
w32 hex_buf(uw8 v, wstring dst) {
    wstring t = "0123456789abcdef";
    dst[0] = t[uw32(v) >> 4];
    dst[1] = t[uw32(v) & 15];
    return 2;
}

// 十六进制编码（小写），返回写入字符数（不含 \0）；缓冲区不足返回 -1
w32 hex_encode(uw8 data[], w32 len, wstring dst, w32 dstSize) {
    w32 i = 0;
    w32 o = 0;
    while (i < len) {
        if (o + 2 >= dstSize) return -1;
        o = o + hex_buf(data[i], dst + o);
        i = i + 1;
    }
    dst[o] = 0;
    return o;
}