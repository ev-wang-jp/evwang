// wsql/src/lexer.w -- SQL 词法分析器
//
// 将 SQL 文本切分为 token 流。

import std.str;

// token 类型
w64 TT_EOF = 0;
w64 TT_WORD = 1;
w64 TT_STRING = 2;
w64 TT_NUMBER = 3;
w64 TT_LPAREN = 4;
w64 TT_RPAREN = 5;
w64 TT_COMMA = 6;
w64 TT_SEMI = 7;
w64 TT_EQ = 8;
w64 TT_STAR = 9;
w64 TT_DOT = 10;

// token 结构
// type (w64) + text (wstring)

w64 is_alpha(w8 c) {
    if ((c >= 65 && c <= 90) || (c >= 97 && c <= 122) || c == 95) { return 1; }
    return 0;
}

w64 is_digit(w8 c) {
    if (c >= 48 && c <= 57) { return 1; }
    return 0;
}

w64 is_space(w8 c) {
    if (c == 32 || c == 9 || c == 10 || c == 13) { return 1; }
    return 0;
}

// 跳过空格
w64 skip_ws(w8* src, w64 pos) {
    while (src[pos] != 0 && is_space(src[pos]) == 1) { pos = pos + 1; }
    return pos;
}

// 读取一个 token，返回类型；*out 指向 token 文本（静态缓冲）
w64 lex_next(w8* src, w64* pos_p, w8* out) {
    w64 pos = skip_ws(src, *pos_p);
    w8 c = src[pos];

    if (c == 0) { *pos_p = pos; return TT_EOF; }

    if (c == '(') { *pos_p = pos + 1; out[0] = '('; out[1] = 0; return TT_LPAREN; }
    if (c == ')') { *pos_p = pos + 1; out[0] = ')'; out[1] = 0; return TT_RPAREN; }
    if (c == ',') { *pos_p = pos + 1; out[0] = ','; out[1] = 0; return TT_COMMA; }
    if (c == ';') { *pos_p = pos + 1; out[0] = ';'; out[1] = 0; return TT_SEMI; }
    if (c == '=') { *pos_p = pos + 1; out[0] = '='; out[1] = 0; return TT_EQ; }
    if (c == '*') { *pos_p = pos + 1; out[0] = '*'; out[1] = 0; return TT_STAR; }
    if (c == '.') { *pos_p = pos + 1; out[0] = '.'; out[1] = 0; return TT_DOT; }

    if (c == '\'' || c == '"') {
        w8 quote = c;
        pos = pos + 1;
        w64 i = 0;
        while (src[pos] != 0 && src[pos] != quote) {
            out[i] = src[pos];
            i = i + 1;
            pos = pos + 1;
        }
        out[i] = 0;
        if (src[pos] == quote) { pos = pos + 1; }
        *pos_p = pos;
        return TT_STRING;
    }

    if (is_digit(c) == 1) {
        w64 i = 0;
        while (src[pos] != 0 && (is_digit(src[pos]) == 1 || src[pos] == '.')) {
            out[i] = src[pos];
            i = i + 1;
            pos = pos + 1;
        }
        out[i] = 0;
        *pos_p = pos;
        return TT_NUMBER;
    }

    if (is_alpha(c) == 1) {
        w64 i = 0;
        while (src[pos] != 0 && (is_alpha(src[pos]) == 1 || is_digit(src[pos]) == 1)) {
            out[i] = src[pos];
            i = i + 1;
            pos = pos + 1;
        }
        out[i] = 0;
        *pos_p = pos;
        return TT_WORD;
    }

    pos = pos + 1;
    *pos_p = pos;
    return TT_WORD;
}

// 判断 token 是否等于关键字（不区分大小写）
w64 tok_eq(w8* a, w8* b) {
    w64 i = 0;
    while (a[i] != 0 || b[i] != 0) {
        w8 ca = a[i];
        w8 cb = b[i];
        if (ca >= 65 && ca <= 90) { ca = ca + 32; }
        if (cb >= 65 && cb <= 90) { cb = cb + 32; }
        if (ca != cb) { return 0; }
        i = i + 1;
    }
    return 1;
}