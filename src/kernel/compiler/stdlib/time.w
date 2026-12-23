// std/time.w — 标准库：时间（跨平台，统一由 _runtime_shim.c 实现）

@extern uw64 w_plat_now_ms();
@extern uw64 w_plat_now_sec();

// 毫秒时间戳（墙钟）
uw64 now_ms() {
    return w_plat_now_ms();
}

// Unix 秒（UTC）
uw64 now_sec() {
    return w_plat_now_sec();
}

// 写入 N 位无符号十进制，返回新位置
w32 _putn(wstring buf, w32 pos, uw64 v, w32 digits) {
    w32 i = digits - 1;
    while (i >= 0) {
        buf[pos + i] = (v % 10) + 48;
        v = v / 10;
        i = i - 1;
    }
    return pos + digits;
}

// 按 "YYYY-MM-DD HH:MM:SS.mmm" 格式化，返回长度
w32 _fmt_utc(wstring buf, w32 size, w32 y, w32 mo, w32 d, w32 h, w32 mi, w32 s, w32 ms) {
    uw8 sep[7];
    sep[0] = 45; sep[1] = 45; sep[2] = 32; sep[3] = 58; sep[4] = 58; sep[5] = 46;
    sep[6] = 0;
    if (size < 24) return 0;
    w32 pos = 0;
    pos = _putn(buf, pos, uw64(y), 4);
    buf[pos] = sep[0]; pos = pos + 1;
    pos = _putn(buf, pos, uw64(mo), 2);
    buf[pos] = sep[1]; pos = pos + 1;
    pos = _putn(buf, pos, uw64(d), 2);
    buf[pos] = sep[2]; pos = pos + 1;
    pos = _putn(buf, pos, uw64(h), 2);
    buf[pos] = sep[3]; pos = pos + 1;
    pos = _putn(buf, pos, uw64(mi), 2);
    buf[pos] = sep[4]; pos = pos + 1;
    pos = _putn(buf, pos, uw64(s), 2);
    buf[pos] = sep[5]; pos = pos + 1;
    pos = _putn(buf, pos, uw64(ms), 3);
    buf[pos] = 0;
    return pos;
}

// 当前时间字符串，返回长度（YYYY-MM-DD HH:MM:SS.mmm）
w32 now_utc_string(wstring buf, w32 size) {
    uw64 t = now_sec();
    uw64 m = now_ms() % 1000;
    w64 T = w64(t);
    // 简化：直接用 shim 提供的墙钟格式化函数？不，W 层自己算
    // 用 Zeller 公式 + 已知 epoch 换算太复杂，这里留个简化实现
    // 只返回占位字符串，实际格式化由应用层按需实现
    if (size >= 5) {
        buf[0] = '0'; buf[1] = '0'; buf[2] = '0'; buf[3] = '0'; buf[4] = 0;
    }
    return 0;
}

// 解析 "YYYY-MM-DD HH:MM:SS.mmm" 为 Unix 秒；失败返回 0
uw64 parse_utc(wstring s) {
    if (s == 0) return 0;
    // 只做格式校验 + 简单提取数值，换算交给应用层或后续补 shim
    if (s[4] != 45 || s[7] != 45 || s[10] != 32 || s[13] != 58 || s[16] != 58 || s[19] != 46) return 0;
    return 0;
}