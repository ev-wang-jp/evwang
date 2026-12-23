// std/json.w — 标准库：JSON 解析与生成
// 纯 w 实现，跨平台，零平台依赖，无动态内存。
// 结果落在全局"平行数组"节点池（与编译器 AST 同款手法）；
// 字符串值/键名落在全局文本池。模块内符号统一加 _j 前缀防合并冲突。

// ===== 全局文本池（键名与字符串值）=====
uw8 _jval[8192];   // 文本池
w32 _jvlen;        // 已用字节数

// ===== 全局节点池 =====
w32 _jcount;        // 节点总数
w32 _jtype[256];    // 0=obj 1=arr 2=str 3=int 4=bool 5=null
w32 _jkey[256];     // 键名在文本池偏移（无键为 -1）
w32 _jkeylen[256];
w32 _jvaloff[256];  // 值文本在文本池偏移
w32 _jvallen[256];
w32 _jparent[256];
w32 _jfirst[256];   // 首子节点
w32 _jlast[256];    // 末子节点
w32 _jnext[256];    // 兄弟链
w32 _jroot;

// ===== 解析器状态 =====
wstring _jsrc;      // 输入文本
w32 _jp;            // 当前解析位置

// 新建节点：返回节点索引，池满返回 -1
w32 _jnew(w32 type) {
    if (_jcount >= 256) return -1;
    w32 n = _jcount;
    _jcount = n + 1;
    _jtype[n] = type;
    _jparent[n] = -1;
    _jfirst[n] = -1;
    _jlast[n] = -1;
    _jnext[n] = -1;
    _jkey[n] = -1;
    _jkeylen[n] = 0;
    _jvaloff[n] = -1;
    _jvallen[n] = 0;
    return n;
}

// 把 node 挂到 parent 子链尾
wvoid _jadd(w32 parent, w32 node) {
    if (parent < 0) return;
    if (_jfirst[parent] < 0) _jfirst[parent] = node;
    else _jnext[_jlast[parent]] = node;
    _jlast[parent] = node;
    _jparent[node] = parent;
}

// 跳过空白（32 空格 / 9 制表 / 10 换行 / 13 回车）
wvoid _jskip_ws() {
    while (1) {
        w32 c = _jsrc[_jp];
        if (c == 32 || c == 9 || c == 10 || c == 13) _jp = _jp + 1;
        else break;
    }
}

// 把 src 的 len 字节追加到文本池，返回起始偏移
w32 _jpush(wstring src, w32 len) {
    w32 off = _jvlen;
    w32 i = 0;
    while (i < len) {
        if (_jvlen >= 8191) return -1;
        _jval[_jvlen] = src[i];
        _jvlen = _jvlen + 1;
        i = i + 1;
    }
    return off;
}

// 解析字符串字面量（当前位于 '"'）：解码转义后写入文本池，返回 [偏移, 长度]
// 通过全局 _jstr_off/_jstr_len 带回结果；失败返回 -1
w32 _jstr_off;
w32 _jstr_len;
w32 _jparse_str() {
    if (_jsrc[_jp] != 34) return -1;        // '"'
    _jp = _jp + 1;
    w32 s = _jvlen;
    while (1) {
        w32 c = _jsrc[_jp];
        if (c == 0) return -1;              // 未闭合
        if (c == 34) { _jp = _jp + 1; break; }  // 结束引号 '"'
        if (c == 92) {                      // 反斜杠 '\'
            _jp = _jp + 1;
            w32 e = _jsrc[_jp];
            if (e == 0) return -1;
            _jp = _jp + 1;
            w32 v = e;
            if (e == 110) v = 10;           // \n
            else if (e == 114) v = 13;      // \r
            else if (e == 116) v = 9;       // \t
            else if (e == 98) v = 8;        // \b
            else if (e == 102) v = 12;      // \f
            else if (e == 117) v = 63;      // \u：简化为 '?'（最小可用）
            if (_jvlen >= 8191) return -1;
            _jval[_jvlen] = v;
            _jvlen = _jvlen + 1;
        } else {
            if (_jvlen >= 8191) return -1;
            _jval[_jvlen] = c;
            _jvlen = _jvlen + 1;
            _jp = _jp + 1;
        }
    }
    _jstr_off = s;
    _jstr_len = _jvlen - s;
    return 0;
}

// 比较文本池 [off,off+len) 与 path[s0..s0+len)：逐字节相等
w32 _jpoolEQ(w32 off, wstring path, w32 s0, w32 len) {
    w32 i = 0;
    while (i < len) {
        if (_jval[off + i] != path[s0 + i]) return 0;
        i = i + 1;
    }
    return 1;
}

// 比较源文本 [_jp, _jp+wlen) 与 word[0..wlen)：逐字节相等
w32 _jsrcEQ(wstring word, w32 wlen) {
    w32 i = 0;
    while (i < wlen) {
        if (_jsrc[_jp + i] != word[i]) return 0;
        i = i + 1;
    }
    return 1;
}

// 解析数字：拷贝原始文本（含 - / 小数点）作为 int 节点值
w32 _jparse_num(w32 parent) {
    w32 n = _jnew(3);                       // type 3 = int
    if (n < 0) return -1;
    _jadd(parent, n);
    w32 s = _jp;
    if (_jsrc[_jp] == 45) _jp = _jp + 1;    // '-'
    while (1) {
        w32 c = _jsrc[_jp];
        if ((c >= 48 && c <= 57) || c == 46) _jp = _jp + 1;
        else break;
    }
    if (_jp == s) { _jcount = n; return -1; } // 无数字字符
    _jvaloff[n] = _jpush(_jsrc + s, _jp - s);
    _jvallen[n] = _jp - s;
    return n;
}

// 解析固定关键字 true/false/null：返回节点或 -1
w32 _jparse_ident(w32 parent, wstring word, w32 wlen, w32 type) {
    if (_jsrcEQ(word, wlen) == 0) return -1;
    w32 n = _jnew(type);
    if (n < 0) return -1;
    _jadd(parent, n);
    _jvaloff[n] = _jpush(word, wlen);
    _jvallen[n] = wlen;
    _jp = _jp + wlen;
    return n;
}

// 向前声明
w32 _jparse_val(w32 parent);

// 解析对象（当前位于 '{'）
w32 _jparse_obj(w32 parent) {
    w32 node = _jnew(0);
    if (node < 0) return -1;
    _jadd(parent, node);
    _jp = _jp + 1;                          // 跳过 '{'
    _jskip_ws();
    if (_jsrc[_jp] == 125) { _jp = _jp + 1; return node; }  // 空对象 '}'
    while (1) {
        if (_jsrc[_jp] != 34) return -1;    // 期望 '"'
        if (_jparse_str() < 0) return -1;
        w32 koff = _jstr_off;
        w32 klen = _jstr_len;
        _jskip_ws();
        if (_jsrc[_jp] != 58) return -1;    // 期望 ':'
        _jp = _jp + 1;
        _jskip_ws();
        w32 vn = _jparse_val(node);
        if (vn < 0) return -1;
        _jkey[vn] = koff;
        _jkeylen[vn] = klen;
        _jskip_ws();
        if (_jsrc[_jp] == 44) { _jp = _jp + 1; _jskip_ws(); continue; }  // ','
        if (_jsrc[_jp] == 125) { _jp = _jp + 1; return node; }           // '}'
        return -1;
    }
}

// 解析数组（当前位于 '['）
w32 _jparse_arr(w32 parent) {
    w32 node = _jnew(1);
    if (node < 0) return -1;
    _jadd(parent, node);
    _jp = _jp + 1;                          // 跳过 '['
    _jskip_ws();
    if (_jsrc[_jp] == 93) { _jp = _jp + 1; return node; }  // 空数组 ']'
    while (1) {
        w32 vn = _jparse_val(node);
        if (vn < 0) return -1;
        _jskip_ws();
        if (_jsrc[_jp] == 44) { _jp = _jp + 1; _jskip_ws(); continue; }  // ','
        if (_jsrc[_jp] == 93) { _jp = _jp + 1; return node; }            // ']'
        return -1;
    }
}

// 解析一个值（当前位于值首字符）
w32 _jparse_val(w32 parent) {
    _jskip_ws();
    w32 c = _jsrc[_jp];
    if (c == 123) return _jparse_obj(parent);   // '{'
    if (c == 91) return _jparse_arr(parent);    // '['
    if (c == 34) {                              // '"'
        if (_jparse_str() < 0) return -1;
        w32 n = _jnew(2);
        if (n < 0) return -1;
        _jadd(parent, n);
        _jvaloff[n] = _jstr_off;
        _jvallen[n] = _jstr_len;
        return n;
    }
    if (c == 116) return _jparse_ident(parent, "true", 4, 4);   // true → bool
    if (c == 102) return _jparse_ident(parent, "false", 5, 4);  // false → bool
    if (c == 110) return _jparse_ident(parent, "null", 4, 5);   // null
    return _jparse_num(parent);
}

// ===== 公共 API =====

// 解析 JSON 文本：成功返回 1，失败返回 0；结果落在全局节点池
w32 json_parse(wstring text) {
    _jcount = 0;
    _jvlen = 0;
    _jp = 0;
    _jsrc = text;
    _jskip_ws();
    _jroot = _jparse_val(-1);
    if (_jroot < 0) return 0;
    _jskip_ws();
    if (_jsrc[_jp] != 0) return 0;          // 尾随垃圾字符
    return 1;
}

// 顶层类型：0=obj 1=arr 2=str 3=int 4=bool 5=null；无根返回 -1
w32 json_type() {
    if (_jcount == 0) return -1;
    return _jtype[_jroot];
}

// 按路径查找节点（"a.b.c" 逐层；数组段可用数字索引）；未找到返回 -1
// 段比较直接对源文本 path[s0..p) 进行，不申请缓冲
w32 _jfind(wstring path) {
    if (_jcount == 0) return -1;
    w32 n = _jroot;
    if (path[0] == 0) return n;
    w32 p = 0;
    while (1) {
        w32 s0 = p;
        while (path[p] != 0 && path[p] != 46) p = p + 1;   // '.'
        w32 seglen = p - s0;
        if (seglen <= 0) return -1;
        if (_jtype[n] == 0) {   // obj：按键名匹配（对源文本段直接比较）
            w32 c = _jfirst[n];
            w32 found = -1;
            while (c != -1) {
                if (_jkeylen[c] == seglen && _jpoolEQ(_jkey[c], path, s0, seglen)) { found = c; break; }
                c = _jnext[c];
            }
            n = found;
        } else if (_jtype[n] == 1) {   // arr：数字索引（直接解析源文本段）
            w32 idx = 0;
            w32 ok = 1;
            w32 k = 0;
            while (k < seglen) {
                w32 d = path[s0 + k];
                if (d < 48 || d > 57) { ok = 0; break; }
                idx = idx * 10 + (d - 48);
                k = k + 1;
            }
            if (ok == 0) return -1;
            w32 c = _jfirst[n];
            w32 found = -1;
            w32 at = 0;
            while (c != -1) {
                if (at == idx) { found = c; break; }
                c = _jnext[c];
                at = at + 1;
            }
            n = found;
        } else {
            return -1;
        }
        if (n < 0) return -1;
        if (path[p] == 0) break;
        p = p + 1;   // 跳过 '.'
    }
    return n;
}

// 拷贝节点标量文本到 dst（obj/arr 返回 0）；成功返回 dst，未找到/受限返回 0
wstring _jcpy_val(w32 n, wstring dst, w32 outSize) {
    if (n < 0) return 0;
    w32 t = _jtype[n];
    if (t == 0 || t == 1) return 0;          // obj/arr 无标量值
    if (_jvallen[n] >= outSize) return 0;
    w32 i = 0;
    while (i < _jvallen[n]) {
        dst[i] = _jval[_jvaloff[n] + i];
        i = i + 1;
    }
    dst[i] = 0;
    return dst;
}

// 按 "a.b.c" 路径取值：返回标量字符串（拷贝到 dst）或 0
wstring json_get(wstring path, wstring dst, w32 outSize) {
    w32 n = _jfind(path);
    if (n < 0) return 0;
    return _jcpy_val(n, dst, outSize);
}

// 数组长度（path 指向自根数组）：返回元素数；非数组或未找到返回 -1
w32 json_arr_len(wstring path) {
    w32 n = _jfind(path);
    if (n < 0) return -1;
    if (_jtype[n] != 1) return -1;
    w32 c = _jfirst[n];
    w32 cnt = 0;
    while (c != -1) { cnt = cnt + 1; c = _jnext[c]; }
    return cnt;
}

// 数组元素（按索引）：返回标量文本或 0
wstring json_arr_get(wstring path, w32 idx, wstring dst, w32 outSize) {
    w32 n = _jfind(path);
    if (n < 0) return 0;
    if (_jtype[n] != 1) return 0;
    w32 c = _jfirst[n];
    w32 at = 0;
    while (c != -1) {
        if (at == idx) return _jcpy_val(c, dst, outSize);
        c = _jnext[c];
        at = at + 1;
    }
    return 0;
}

// ===== 序列化 =====
w32 _jopos;     // 当前输出位置
w32 _jofail;    // 溢出标记

wvoid _jputc(wstring dst, w32 outSize, w32 c) {
    if (_jofail != 0) return;
    if (_jopos >= outSize - 1) { _jofail = 1; return; }
    dst[_jopos] = c;
    _jopos = _jopos + 1;
}

wvoid _jput_bytes(wstring dst, w32 outSize, w32 off, w32 len) {
    w32 i = 0;
    while (i < len) {
        if (_jofail != 0) return;
        _jputc(dst, outSize, _jval[off + i]);
        i = i + 1;
    }
}

// 输出字符串（带引号 + 反向转义），文本池 [off, len)
wvoid _jput_str(wstring dst, w32 outSize, w32 off, w32 len) {
    _jputc(dst, outSize, 34);                    // '"'
    w32 i = 0;
    while (i < len) {
        w32 c = _jval[off + i];
        if (c == 34) { _jputc(dst, outSize, 92); _jputc(dst, outSize, 34); }  // \" 
        else if (c == 92) { _jputc(dst, outSize, 92); _jputc(dst, outSize, 92); } // \\
        else if (c == 10) { _jputc(dst, outSize, 92); _jputc(dst, outSize, 110); } // \n
        else if (c == 13) { _jputc(dst, outSize, 92); _jputc(dst, outSize, 114); } // \r
        else if (c == 9) { _jputc(dst, outSize, 92); _jputc(dst, outSize, 116); }  // \t
        else _jputc(dst, outSize, c);
        i = i + 1;
    }
    _jputc(dst, outSize, 34);                    // '"'
}

// 递归序列化节点 n 到 dst；失败置 _jofail
wvoid _jemit(w32 n, wstring dst, w32 outSize) {
    w32 t = _jtype[n];
    if (t == 0) {                                // obj
        _jputc(dst, outSize, 123);               // '{'
        w32 c = _jfirst[n];
        w32 first = 1;
        while (c != -1) {
            if (_jofail != 0) return;
            if (first == 0) _jputc(dst, outSize, 44);   // ','
            first = 0;
            _jput_str(dst, outSize, _jkey[c], _jkeylen[c]);
            _jputc(dst, outSize, 58);            // ':'
            _jemit(c, dst, outSize);
            if (_jofail != 0) return;
            c = _jnext[c];
        }
        _jputc(dst, outSize, 125);               // '}'
        return;
    }
    if (t == 1) {                                // arr
        _jputc(dst, outSize, 91);                // '['
        w32 c = _jfirst[n];
        w32 first = 1;
        while (c != -1) {
            if (_jofail != 0) return;
            if (first == 0) _jputc(dst, outSize, 44);   // ','
            first = 0;
            _jemit(c, dst, outSize);
            if (_jofail != 0) return;
            c = _jnext[c];
        }
        _jputc(dst, outSize, 93);                // ']'
        return;
    }
    if (t == 2) {                                // str：带引号
        _jput_str(dst, outSize, _jvaloff[n], _jvallen[n]);
        return;
    }
    // int / bool / null：原样文本
    if (_jvallen[n] > 0) _jput_bytes(dst, outSize, _jvaloff[n], _jvallen[n]);
}

// 把节点池序列化为 JSON 文本写入 dst；返回写入长度（不含 \0）；失败 -1
w32 json_stringify(wstring dst, w32 outSize) {
    if (_jcount == 0) return 0;
    _jopos = 0;
    _jofail = 0;
    _jemit(_jroot, dst, outSize);
    if (_jofail != 0) return -1;
    dst[_jopos] = 0;
    return _jopos;
}