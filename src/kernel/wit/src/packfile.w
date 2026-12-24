// wit/src/packfile.w -- packfile 解析
//
// packfile 格式（git 原生）：
//   头 "PACK"(4) + version(4,BE) + object-count(4,BE)
//   对象序列：每个 = variable-length 头 + raw-deflate 内容
//   尾：20 字节 SHA1 校验和
//
// 对象头：首字节 MSB=续位, 3bit type, 4bit size低；续位=1 则续读
//   type: 1=commit 2=tree 3=blob 4=tag 6=offset-delta 7=ref-delta
// 解压后是裸 content（无 "type size\0" 头），由 ob_write 补回再落盘。
//
// 已知限制：delta 对象(6/7) 暂不解码，返回 -2 告知调用方。

import object;

w8 _pk_content[65536];
w8 _pk_sha[41];

// 解析 packfile 并落盘所有基础对象。返回写入数，<0 失败。
w32 pk_extract(wstring packdata, w32 packlen) {
    if (packlen < 12) { return -1; }
    if (packdata[0] != 'P') { return -1; }
    if (packdata[1] != 'A') { return -1; }
    if (packdata[2] != 'C') { return -1; }
    if (packdata[3] != 'K') { return -1; }

    w32 count = (packdata[8] << 24) | (packdata[9] << 16) | (packdata[10] << 8) | packdata[11];

    w32 pos = 12;
    w32 written = 0;
    w32 i = 0;
    while (i < count) {
        if (pos >= packlen - 20) { break; }

        w32 b = packdata[pos];
        w32 objtype = (b >> 4) & 7;
        w32 size = b & 0x0F;
        w32 shift = 4;
        pos = pos + 1;
        while ((b & 0x80) != 0) {
            if (pos >= packlen) { return -1; }
            b = packdata[pos];
            size = size | ((b & 0x7F) << shift);
            shift = shift + 7;
            pos = pos + 1;
        }

        w64 wtype = 0;
        if (objtype == 1) { wtype = 2; }
        if (objtype == 2) { wtype = 1; }
        if (objtype == 3) { wtype = 0; }
        if (objtype == 4) { wtype = 3; }
        if (objtype >= 6) { return -2; }

        w32 rawlen = w_inflate_raw(packdata + pos, packlen - pos, _pk_content, 65536);
        if (rawlen < 0) { return -3; }
        w32 consumed = w_inflate_consumed_get();
        pos = pos + consumed;

        w64 rc = ob_write(wtype, _pk_content, rawlen, _pk_sha);
        if (rc != 0) { return -4; }
        written = written + 1;
        i = i + 1;
    }
    return written;
}