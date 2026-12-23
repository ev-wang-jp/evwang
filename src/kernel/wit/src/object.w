// wit/src/object.w -- 对象模型
//
// wit 使用内容寻址存储（content-addressed storage），与 git 相同：
//   - 每个对象由其内容的 SHA1 哈希唯一标识
//   - 对象类型：blob / tree / commit / tag
//
// 对象存储格式（磁盘）：
//   "<type> <size>\0<content>"
//   存入 .wit/objects/<sha1[0:2]>/<sha1[2:40]>
//
// 为什么先不压缩：zlib 运行时尚未提供，对象裸存；
// git 互操作（解压读取）留给 zlib 落地后补齐，哈希算法本身与 git 一致。

import std.fs;
import sha1;

// 对象类型
w64 OBJ_BLOB = 0;
w64 OBJ_TREE = 1;
w64 OBJ_COMMIT = 2;
w64 OBJ_TAG = 3;

// 模块内全局（_ob_ 前缀防多模块合并冲突）
w8 _ob_bin[20];        // SHA1 二进制结果
w8 _ob_hdr[64];        // 对象头 "type size\0"
w8 _ob_scratch[260];   // 可变路径缓冲（mkdir_r 会原地改写输入）
w8 _ob_raw[66000];     // 明文对象 = header + content（压缩前拼这里）
w8 _ob_zbuf[66000];    // zlib 压缩流（落盘写这里）
w8 _ob_dec[65536];     // 解压目标（读盘后还原明文 raw）

wstring obj_type_name(w64 type) {
    if (type == OBJ_BLOB) { return "blob"; }
    if (type == OBJ_TREE) { return "tree"; }
    if (type == OBJ_COMMIT) { return "commit"; }
    if (type == OBJ_TAG) { return "tag"; }
    return "unknown";
}

w32 _ob_len(wstring s) {
    w32 i = 0;
    while (s[i] != 0) { i = i + 1; }
    return i;
}

w32 _ob_cpy(wstring src, wstring dst) {
    w32 i = 0;
    while (src[i] != 0) { dst[i] = src[i]; i = i + 1; }
    dst[i] = 0;
    return i;
}

// 无符号十进制转 ascii，返回位数
w32 _ob_u32toa(w32 v, wstring buf) {
    w8 tmp[16];
    w32 n = 0;
    if (v == 0) { tmp[0] = '0'; n = 1; }
    while (v > 0) {
        tmp[n] = uw8(v % 10) + 48;
        v = v / 10;
        n = n + 1;
    }
    w32 i = 0;
    while (i < n) {
        buf[i] = tmp[n - 1 - i];
        i = i + 1;
    }
    buf[n] = 0;
    return n;
}

// 计算对象的 SHA1：header "type size\0" + content → 40 位 hex
w64 ob_hash(w64 type, wstring content, w32 len, wstring sha_out) {
    wstring tname = obj_type_name(type);
    w32 pos = 0;
    w32 j = 0;
    while (tname[j] != 0) {
        _ob_hdr[pos] = tname[j];
        pos = pos + 1;
        j = j + 1;
    }
    _ob_hdr[pos] = ' ';
    pos = pos + 1;
    w8 num[16];
    w32 nn = _ob_u32toa(len, num);
    j = 0;
    while (j < nn) {
        _ob_hdr[pos] = num[j];
        pos = pos + 1;
        j = j + 1;
    }
    _ob_hdr[pos] = 0;
    pos = pos + 1;

    _s1_init();
    sha1_feed(wptr(_ob_hdr), pos);
    sha1_feed(wptr(content), len);
    sha1_final(_ob_bin);
    bin_to_hex(_ob_bin, sha_out);
    return 0;
}

// 拼对象文件路径：.wit/objects/xx/xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
w32 ob_path(wstring sha40, wstring out) {
    w32 pos = _ob_cpy(".wit/objects/", out);
    out[pos] = sha40[0];
    out[pos + 1] = sha40[1];
    out[pos + 2] = '/';
    w32 j = 2;
    while (j < 40) {
        out[pos + 3 + j - 2] = sha40[j];
        j = j + 1;
    }
    out[pos + 3 + 38] = 0;
    return 0;
}

// 写入对象库，sha40_out 带回 40 位哈希；返回 0 成功
// 落盘格式：zlib(stored block) 流，与 git 对象格式一致
w64 ob_write(w64 type, wstring content, w32 len, wstring sha40_out) {
    ob_hash(type, content, len, sha40_out);

    // 拼明文 raw = header + content（哈希基于此，不变）
    w32 hlen = _ob_len(_ob_hdr);
    w32 i = 0;
    while (i < hlen) { _ob_raw[i] = _ob_hdr[i]; i = i + 1; }
    w32 j = 0;
    while (j < len) { _ob_raw[hlen + j] = content[j]; j = j + 1; }
    w32 rawlen = hlen + len;

    // 压缩成合法 zlib 流
    w32 zlen = w_zlib_compress(_ob_raw, rawlen, _ob_zbuf, 66000);
    if (zlen <= 0) { return -1; }

    // 对象子目录 .wit/objects/xx —— 必须拷进可变缓冲再 mkdir_r
    _ob_cpy(".wit/objects/", _ob_scratch);
    _ob_scratch[11] = sha40_out[0];
    _ob_scratch[12] = sha40_out[1];
    _ob_scratch[13] = 0;
    mkdir_r(_ob_scratch);

    w8 path[256];
    ob_path(sha40_out, path);

    w32 h = file_open_write(path);
    if (h == 0) { return -1; }
    file_write(h, _ob_zbuf, zlen);
    file_close(h);
    return 0;
}

// ob_read 结果：content 在 buf 中的起始偏移
w32 ob_content_off = 0;

// 读取对象文件到 buf，返回 content 长度（<0 失败）；
// content 起始位置存在全局 ob_content_off，调用方用 buf + ob_content_off 取
// 落盘是 zlib 流，这里先解压还原明文 raw
w32 ob_read(wstring sha40, wstring buf, w32 bufsize) {
    w8 path[256];
    ob_path(sha40, path);
    // 读 zlib 流到 buf（暂存压缩数据）
    w32 zgot = file_read_all(path, buf, bufsize);
    if (zgot <= 0) { return -1; }
    // 解压到 _ob_dec
    w32 rawlen = w_zlib_decompress(buf, zgot, _ob_dec, 65536);
    if (rawlen <= 0) { return -1; }
    // 拷回 buf（保持调用方契约：明文 raw 在 buf）
    w32 k = 0;
    while (k < rawlen) { buf[k] = _ob_dec[k]; k = k + 1; }
    // 找 \0 分隔符，定位 content
    k = 0;
    while (k < rawlen) {
        if (buf[k] == 0) {
            ob_content_off = k + 1;
            return rawlen - (k + 1);
        }
        k = k + 1;
    }
    return -1;
}