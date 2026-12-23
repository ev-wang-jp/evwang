// std/str.w — 标准库：字符串处理
// 纯 w 实现，跨平台，零平台依赖。
// 约定：字符串为 字节串 + 结尾 \0；不申请内存，
// 修改类函数写入调用方提供的缓冲区；索引访问按字节（u8 语义）。

// 长度（不含结尾 \0）；str 为 wptr（NULL）时返回 0
w32 strlen(wstring s) {
    w32 i = 0;
    if (s == 0) return 0;
    while (s[i] != 0) i = i + 1;
    return i;
}

// 比较：0 = 相等 / -1 = a<b / 1 = a>b
w32 strcmp(wstring a, wstring b) {
    w32 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] < b[i]) return -1;
        if (a[i] > b[i]) return 1;
        i = i + 1;
    }
    if (a[i] == b[i]) return 0;
    if (a[i] < b[i]) return -1;
    return 1;
}

// 限长比较：最多 n 个字节（按 u8 无符号比较）
w32 strncmp(wstring a, wstring b, w32 n) {
    w32 i = 0;
    while (i < n) {
        if (a[i] != b[i]) break;
        if (a[i] == 0) return 0;
        i = i + 1;
    }
    if (i >= n) return 0;
    if (a[i] < b[i]) return -1;
    return 1;
}

// 拷贝 src → dst（含结尾 \0）
wvoid strcpy(wstring dst, wstring src) {
    w32 i = 0;
    while (src[i] != 0) {
        dst[i] = src[i];
        i = i + 1;
    }
    dst[i] = 0;
}

// 限长拷贝：最多 size 字节；src 短则剩余补 \0
wvoid strncpy(wstring dst, wstring src, w32 size) {
    w32 i = 0;
    while (i < size) {
        dst[i] = src[i];
        i = i + 1;
    }
}

// 拼接 src → dst 末尾
wvoid strcat(wstring dst, wstring src) {
    w32 i = 0;
    while (dst[i] != 0) i = i + 1;
    w32 j = 0;
    while (src[j] != 0) {
        dst[i] = src[j];
        i = i + 1;
        j = j + 1;
    }
    dst[i] = 0;
}

// 在 s 中找字符 c：找到返回其地址（含 c==0 找结尾），否则返回 0
wptr strchr(wstring s, w32 c) {
    w32 i = 0;
    while (1) {
        if (s[i] == c) return wptr(s + i);
        if (s[i] == 0) return 0;
        i = i + 1;
    }
}

// 在 hay 中找子串 needle：找到返回首地址，否则返回 0
wstring strstr(wstring hay, wstring needle) {
    w32 i = 0;
    if (needle[0] == 0) return hay;
    while (hay[i] != 0) {
        w32 j = 0;
        while (1) {
            if (needle[j] == 0) return hay + i;
            if (hay[i + j] == 0) break;
            if (hay[i + j] != needle[j]) break;
            j = j + 1;
        }
        i = i + 1;
    }
    return 0;
}

// 取子串：从 start 拷贝最多 len 字节到 dst；返回实际拷贝长度
w32 substr(wstring s, w32 start, w32 len, wstring dst) {
    w32 i = 0;
    while (i < len) {
        if (s[start + i] == 0) break;
        dst[i] = s[start + i];
        i = i + 1;
    }
    dst[i] = 0;
    return i;
}

// 找子串首次出现位置；找不到返回 -1
w32 indexOf(wstring s, wstring sub) {
    w32 i = 0;
    if (sub[0] == 0) return 0;
    while (s[i] != 0) {
        w32 j = 0;
        while (1) {
            if (sub[j] == 0) return i;
            if (s[i + j] == 0) break;
            if (s[i + j] != sub[j]) break;
            j = j + 1;
        }
        i = i + 1;
    }
    return -1;
}

// s 是否以 prefix 开头：是返回 1，否返回 0
w32 startsWith(wstring s, wstring prefix) {
    w32 i = 0;
    while (prefix[i] != 0) {
        if (s[i] != prefix[i]) return 0;
        i = i + 1;
    }
    return 1;
}

// s 是否以 suffix 结尾：是返回 1，否返回 0
w32 endsWith(wstring s, wstring suffix) {
    w32 ls = 0;
    w32 lf = 0;
    while (s[ls] != 0) ls = ls + 1;
    while (suffix[lf] != 0) lf = lf + 1;
    if (lf > ls) return 0;
    w32 i = 0;
    while (i < lf) {
        if (s[ls - lf + i] != suffix[i]) return 0;
        i = i + 1;
    }
    return 1;
}

// 转大写：s → dst；返回长度
w32 toUpper(wstring s, wstring dst) {
    w32 i = 0;
    while (s[i] != 0) {
        if (s[i] >= 97 && s[i] <= 122) dst[i] = s[i] - 32;
        else dst[i] = s[i];
        i = i + 1;
    }
    dst[i] = 0;
    return i;
}

// 转小写：s → dst；返回长度
w32 toLower(wstring s, wstring dst) {
    w32 i = 0;
    while (s[i] != 0) {
        if (s[i] >= 65 && s[i] <= 90) dst[i] = s[i] + 32;
        else dst[i] = s[i];
        i = i + 1;
    }
    dst[i] = 0;
    return i;
}

// 去首尾空白（空格 32、\t 9、\n 10、\r 13）：s → dst；返回长度
w32 trim(wstring s, wstring dst) {
    w32 st = 0;
    w32 en = 0;
    while (s[en] != 0) en = en + 1;
    while (st < en) {
        if (s[st] != 32 && s[st] != 9 && s[st] != 10 && s[st] != 13) break;
        st = st + 1;
    }
    while (en > st) {
        if (s[en - 1] != 32 && s[en - 1] != 9 && s[en - 1] != 10 && s[en - 1] != 13) break;
        en = en - 1;
    }
    w32 i = 0;
    while (st < en) {
        dst[i] = s[st];
        i = i + 1;
        st = st + 1;
    }
    dst[i] = 0;
    return i;
}

// 分割：s 中所有等于 sep 的字节被置 \0，
// parts[0..n-1] 指向各分段起始地址；返回分段数（最多 maxParts）
w32 split(wstring s, w32 sep, wstring parts[], w32 maxParts) {
    w32 n = 0;
    w32 start = 0;
    w32 i = 0;
    while (1) {
        if (s[i] == sep || s[i] == 0) {
            if (n < maxParts) {
                parts[n] = s + start;
                n = n + 1;
            }
            if (s[i] == 0) break;
            s[i] = 0;
            start = i + 1;
        }
        i = i + 1;
    }
    return n;
}

// 拼接 parts[0..n-1]，段间以 sep 相连，写入 dst；返回长度
w32 join(wstring parts[], w32 n, wstring sep, wstring dst) {
    w32 o = 0;
    w32 i = 0;
    while (i < n) {
        if (i > 0) {
            w32 j = 0;
            while (sep[j] != 0) {
                dst[o] = sep[j];
                o = o + 1;
                j = j + 1;
            }
        }
        w32 j = 0;
        while (parts[i][j] != 0) {
            dst[o] = parts[i][j];
            o = o + 1;
            j = j + 1;
        }
        i = i + 1;
    }
    dst[o] = 0;
    return o;
}

// 十进制解析：非法或空返回 0
w32 parseInt(wstring s) {
    w32 i = 0;
    w32 neg = 0;
    w32 v = 0;
    if (s[i] == 45) {            // '-'
        neg = 1;
        i = i + 1;
    }
    if (s[i] == 0) return 0;
    while (s[i] != 0) {
        if (s[i] < 48 || s[i] > 57) return 0;
        v = v * 10 + (s[i] - 48);
        i = i + 1;
    }
    if (neg) return -v;
    return v;
}

// 十进制解析（64 位）：非法或空返回 0
w64 parseInt64(wstring s) {
    w32 i = 0;
    w32 neg = 0;
    w64 v = 0;
    if (s[i] == 45) {
        neg = 1;
        i = i + 1;
    }
    if (s[i] == 0) return 0;
    while (s[i] != 0) {
        if (s[i] < 48 || s[i] > 57) return 0;
        v = v * 10 + (s[i] - 48);
        i = i + 1;
    }
    if (neg) return -v;
    return v;
}

// 十六进制解析："0x.."、"0X.." 或裸 "ff" 均可；非法或空返回 0
w32 parseHex(wstring s) {
    w32 i = 0;
    uw32 v = 0;
    if (s[i] == 48 && (s[i + 1] == 120 || s[i + 1] == 88)) i = i + 2;
    if (s[i] == 0) return 0;
    while (s[i] != 0) {
        uw32 d = 16;
        if (s[i] >= 48 && s[i] <= 57) d = s[i] - 48;
        else if (s[i] >= 65 && s[i] <= 70) d = s[i] - 55;
        else if (s[i] >= 97 && s[i] <= 102) d = s[i] - 87;
        if (d >= 16) return 0;
        v = v * 16 + d;
        i = i + 1;
    }
    return v;
}

// 整数转十进制字符串，写入 dst；返回长度
w32 itoa(w32 v, wstring dst) {
    w32 neg = 0;
    w64 x = v;
    w32 buf[24];
    w32 n = 0;
    w32 i = 0;
    if (x < 0) {
        neg = 1;
        x = -x;
    }
    if (x == 0) {
        buf[n] = 0;
        n = n + 1;
    }
    while (x != 0) {
        buf[n] = x % 10;
        n = n + 1;
        x = x / 10;
    }
    if (neg) {
        dst[i] = 45;             // '-'
        i = i + 1;
    }
    while (n > 0) {
        n = n - 1;
        dst[i] = buf[n] + 48;
        i = i + 1;
    }
    dst[i] = 0;
    return i;
}

// 整数转十六进制字符串（定宽 digits 位），写入 dst；返回长度
w32 itohex(uw64 v, w32 digits, wstring dst) {
    w32 i = 0;
    while (i < digits) {
        uw32 sh = (digits - 1 - i) * 4;
        uw32 d = (v >> sh) & 15;
        if (d < 10) dst[i] = d + 48;
        else dst[i] = d - 10 + 65;
        i = i + 1;
    }
    dst[i] = 0;
    return i;
}

// 原地反转字符串
wvoid reverse(wstring s) {
    w32 len = 0;
    while (s[len] != 0) len = len + 1;
    w32 i = 0;
    w32 j = len - 1;
    while (i < j) {
        w8 t = s[i];
        s[i] = s[j];
        s[j] = t;
        i = i + 1;
        j = j - 1;
    }
}