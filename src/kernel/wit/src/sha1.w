// wit/src/sha1.w -- SHA-1 纯 W 实现
//
// 为什么自己实现：stdlib/hash.w 只提供 SHA-256，而 wit 的对象标识
// 必须与 git 兼容（git 用 SHA-1），所以这里按 FIPS 180-4 手写一份。
// 架构仿 std/hash.w：init/feed/final 增量式，无动态内存，
// 全部状态用 _s1_ 前缀的全局静态变量，避免多模块合并后符号冲突。

uw8 _s1_buf[64];
w32 _s1_pos;
uw64 _s1_bits;
uw32 _s1_H[5];

// 循环左移（SHA-1 专用，与 bit.w rotr 无关，模块自包含）
uw32 _s1_rotl(uw32 v, w32 n) {
    n = n & 31;
    if (n == 0) { return v; }
    return (v << n) | (v >> (32 - n));
}

wvoid _s1_init() {
    _s1_H[0] = 0x67452301;
    _s1_H[1] = 0xefcdab89;
    _s1_H[2] = 0x98badcfe;
    _s1_H[3] = 0x10325476;
    _s1_H[4] = 0xc3d2e1f0;
    _s1_pos = 0;
    _s1_bits = 0;
}

// 压缩 64 字节一整块到 _s1_H
wvoid _s1_compress() {
    uw32 w[80];
    w32 i = 0;
    while (i < 16) {
        w[i] = (uw32(_s1_buf[i * 4]) << 24) | (uw32(_s1_buf[i * 4 + 1]) << 16)
             | (uw32(_s1_buf[i * 4 + 2]) << 8) | (uw32(_s1_buf[i * 4 + 3]) & 0xff);
        i = i + 1;
    }
    i = 16;
    while (i < 80) {
        uw32 t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
        w[i] = _s1_rotl(t, 1);
        i = i + 1;
    }
    uw32 a = _s1_H[0];
    uw32 b = _s1_H[1];
    uw32 c = _s1_H[2];
    uw32 d = _s1_H[3];
    uw32 e = _s1_H[4];
    i = 0;
    while (i < 80) {
        uw32 f = 0;
        uw32 k = 0;
        if (i < 20) {
            f = (b & c) | ((~b) & d);
            k = 0x5a827999;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ed9eba1;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8f1bbcdc;
        } else {
            f = b ^ c ^ d;
            k = 0xca62c1d6;
        }
        uw32 t = _s1_rotl(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = _s1_rotl(b, 30);
        b = a;
        a = t;
        i = i + 1;
    }
    _s1_H[0] = _s1_H[0] + a;
    _s1_H[1] = _s1_H[1] + b;
    _s1_H[2] = _s1_H[2] + c;
    _s1_H[3] = _s1_H[3] + d;
    _s1_H[4] = _s1_H[4] + e;
}

// 喂入 len 字节，凑满 64 字节块即压缩
wvoid sha1_feed(wptr p, w32 len) {
    w32 i = 0;
    while (i < len) {
        _s1_buf[_s1_pos] = mem8(uw64(p) + i);
        _s1_pos = _s1_pos + 1;
        if (_s1_pos == 64) {
            _s1_compress();
            _s1_pos = 0;
        }
        i = i + 1;
    }
    _s1_bits = _s1_bits + uw64(len);
}

// 收尾（0x80 填充 + 8 字节大端位长），输出 20 字节摘要
wvoid sha1_final(uw8 out[]) {
    uw64 bitlen = _s1_bits * 8;
    _s1_buf[_s1_pos] = 0x80;
    _s1_pos = _s1_pos + 1;
    if (_s1_pos > 56) {
        while (_s1_pos < 64) {
            _s1_buf[_s1_pos] = 0;
            _s1_pos = _s1_pos + 1;
        }
        _s1_compress();
        _s1_pos = 0;
    }
    while (_s1_pos < 56) {
        _s1_buf[_s1_pos] = 0;
        _s1_pos = _s1_pos + 1;
    }
    w32 k = 0;
    while (k < 8) {
        w32 sh = 56 - k * 8;
        _s1_buf[56 + k] = uw8((bitlen >> sh) & 0xff);
        k = k + 1;
    }
    _s1_compress();
    w32 i = 0;
    while (i < 5) {
        uw32 vv = _s1_H[i];
        out[i * 4]     = uw8((vv >> 24) & 0xff);
        out[i * 4 + 1] = uw8((vv >> 16) & 0xff);
        out[i * 4 + 2] = uw8((vv >> 8) & 0xff);
        out[i * 4 + 3] = uw8(vv & 0xff);
        i = i + 1;
    }
}

// 一次性哈希：data 的 len 字节 → out[20]
wvoid sha1(wstring data, w32 len, uw8 out[]) {
    _s1_init();
    sha1_feed(wptr(data), len);
    sha1_final(out);
}

// hex 字符 → 半字节值（小写 a-f）
w32 hex_nib(w8 c) {
    if (c >= 48 && c <= 57) { return w32(c - 48); }
    if (c >= 97 && c <= 102) { return w32(c - 87); }
    return 0;
}

// 20 字节二进制 → 40 位小写 hex + 结束符
wvoid bin_to_hex(uw8 in[20], wstring out) {
    wstring h = "0123456789abcdef";
    w32 i = 0;
    while (i < 20) {
        out[i * 2] = h[(in[i] >> 4) & 0xf];
        out[i * 2 + 1] = h[in[i] & 0xf];
        i = i + 1;
    }
    out[40] = 0;
}

// 40 位 hex → 20 字节二进制
wvoid hex_to_bin(wstring hex, uw8 out[20]) {
    w32 i = 0;
    while (i < 20) {
        w8 hi = hex[i * 2];
        w8 lo = hex[i * 2 + 1];
        out[i] = uw8((hex_nib(hi) << 4) | hex_nib(lo));
        i = i + 1;
    }
}