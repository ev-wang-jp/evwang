// selfhost/parser.w — 自举 v2：顶层 + 函数 + 语句 + 表达式 全解析
// 无动态内存：AST 用"索引节点池"（全局平行数组）+ 链表；不引运行时。
// 内嵌一份 lexer（自包含可独立编译验证）。

@extern w32 printf(wstring fmt, ...);
@extern w32 puts(wstring s);
@extern wptr fopen(wstring path, wstring mode);
@extern w32 fwrite(wstring buf, w32 size, w32 count, wptr fp);
@extern w32 fread(wstring buf, w32 size, w32 count, wptr fp);
@extern w32 fclose(wptr fp);

wvoid dbg(wstring s) {
    wptr f = fopen("_dbg.log", "ab");
    if (f == 0) return;
    w32 n = 0;
    while (s[n] != 0) { n = n + 1; }
    fwrite(s, 1, n, f);
    fclose(f);
}

// ================= 全局静态池（token） =================
uw8 srcbuf[1048576];
uw8 strpool[1048576];
uw8 asmbuf[256];
w32 tokkind[1048576];
w64 tokival[1048576];
w32 tokline[1048576];
w32 tokStart[1048576];
w32 tokLen[1048576];

w32 ppos;
w32 lexline;
w32 tkCount;
w32 strpoollen;
w32 srcLen;

// ================= AST 节点池 =================
w32 nodeCount;
w32 nkind[1048576];
w32 nline[1048576];
w32 nA[1048576];
w32 nB[1048576];
w32 nC[1048576];
w32 nStart[1048576];
w32 nLen[1048576];
w64 nVal[1048576];
w32 nStr[1048576];
w32 nNext[1048576];
w32 nType[1048576];
w32 nLast[1048576];

// 表达式 kind：1 Int 2 Str 3 Var 4 Bin 5 Unary 6 Call 7 Assign 8 Cast 9 Index 10 Member 11 MethodCall
// 语句 kind：100 ExprStmt 101 LetStmt 102 ReturnStmt 103 IfStmt 104 WhileStmt 105 ForStmt
//            106 Block 107 BreakStmt 108 ContinueStmt 109 PrintStmt
// 顶层：110 Function 120 Param
// 类型编码：1 uw8 2 uw16 3 uw32 4 uw64 5 w8 6 w16 7 w32 8 w64 9 wstring 10 wptr 11 obj 12 wvoid

w32 funcsHead;
w32 globlsHead;
w32 externsHead;

// ================= 原生后端：符号表 & 补丁表（变量/跳转/函数调用） =================
w32 symc;            // 当前函数作用域内变量个数
w32 symName1[8192];  // 变量名起点/长度
w32 symNameL[8192];
w32 symOff[8192];    // rbp-相对偏移（字节，累计）
w32 symW[8192];      // 下标访问的元素宽度（字节）
w32 symArr[8192];    // 1=数组（裸引用取地址） 0=标量/指针（取值为值）
w32 symSize[8192];   // 每个符号占用的总字节数（数组=元素数*宽度，向上取整到 8）
w32 symStride[8192]; // 数组外层下标步长（字节）；局部仅一维，=元素宽度
w32 symCur;          // 当前符号累计占用字节（栈帧内从 0 起算）
w32 callPos[16384];  // 函数调用 rel32 回填点
w32 callTgt[16384];  // 目标函数节点
w32 callCnt;
w32 funPos[8192];    // &fn lea rel32 回填点
w32 funTgt[8192];    // 目标函数节点
w32 funCnt;
w32 jmpPos[16384];   // 跳转 rel32 回填点
w32 jmpTgt[16384];   // 目标 label id
w32 jmpCnt;
w32 loopBrk[256];    // break 目标标签栈（循环退出点 label id）
w32 loopCont[256];   // continue 目标标签栈（循环顶部 label id）
w32 loopDepth;       // 当前循环嵌套深度
w32 gLabel;          // label 计数器（全局递增，避免跨函数 id 冲突）
w32 labPos[16384];   // label 地址（clen）
w32 fnAddr[65536];   // 函数节点 -> 代码偏移
w32 bputsAddr;       // 内建打印函数代码地址
w32 strFix[16384];   // 字符串 lea 回填点（disp 字段位置）
w32 strOff[16384];   // 字符串在 strpool 的偏移
w32 strLen[16384];   // 字符串字节长度
w32 strAddr[16384];  // 字符串在代码中的地址
w32 strCnt;          // 字符串字面量计数
w32 globAddr[1048576];  // 全局变量节点 -> 存储地址（按节点 id 索引，须与节点池同尺寸）
w32 globStride[1048576];// 全局数组外层下标步长（字节）；标量=元素宽度（按节点 id 索引）
w32 globFixPos[16384];// 全局变量 RIP-rel 回填点（disp 字段位置）
w32 globFixG[16384]; // 对应全局节点
w32 globFixCnt;      // 全局地址回填数

// ---- ISR / 默认 IDT / 上下文切换 / 内核入口 ----
w32 isrFn[256];      // isr() 记录：中断函数节点
w32 isrVec[256];     // 向量号
w32 isrCnt;
w32 idtAddr;         // 默认 IDT 基址（RVA）
w32 idtFixPos[512];  // 引用默认 IDT 的 lea disp 回填点
w32 idtFixCnt;
w32 swFixPos[256];   // swap_ctx 恢复点 lea disp 回填点
w32 swFixTgt[256];   // swap_ctx 恢复点地址（jmp rax 之后）
w32 swFixCnt;
w32 kernelEnt;       // @noReturn 内核入口函数节点（0 表示普通程序）
w32 bootStackAddr;   // boot_stack 全局起始地址
w32 gNoRet;          // 解析期：下一个函数带 @noReturn
w32 gIntr;           // 解析期：下一个函数带 @interrupt
w32 gIntrErr;        // 解析期：下一个函数带 @interrupt_err（异常有错误码）
w32 gCurIntr;        // 代码生成期：0=普通 1=中断 2=带错误码异常
w32 usrIatPos;       // 用户态 IAT call 位置
w32 kEntPos;         // 内核入口 call 位置
w32 kStkPos;         // 内核 lea rsp 位置
w32 kStkTop;         // 内核调用栈顶
w32 flatBase;        // flat 映像代码段起始偏移（含引导区，默认 0x1000）
w32 wosaMode;        // -app：生成 WOS 自包含应用映像（WOSA 单文件，无外部依赖）

// ---- obj/@packed 布局表（平板成员数组，每 obj 指向一段基址）----
w32 objNameS[128]; w32 objNameL[128]; w32 objMC[128]; w32 objBase[128]; w32 objCnt;
w32 objMemS[8192]; w32 objMemL[8192]; w32 objMemSz[8192]; w32 objMemTop;

// ================= 代码生成：C 文本输出缓冲 =================
uw8 cbuf[16777216];
w32 clen;
uw8 pathbuf[512];
w32 pathlen;
w32 cLineImported;  // 预留：暂未用

// ================= import 文本合并 & CLI（-o / -platform） =================
uw8 mergebuf[1048576];     // 模块拼接区（模块… + main）
w32 mergelen;
uw8 namebuf[2048];         // 模块名字符池（去重/排队均用此）
w32 nameLen;
w32 qNameS[64];            // 待合并模块名（namebuf 偏移/长度）
w32 qNameL[64];
w32 qHead;
w32 qTail;
uw8 relbuf[256];           // 模块名 → 相对路径（去 std. 前缀、'.'→'/'）
w32 rellen;
uw8 exebuf[512];           // 可执行文件全路径（stdlib 相对查找 fallback）
w32 exelen;
w32 exeDir;                // exebuf 目录部分长度（不含尾分隔符）
uw8 outbuf[512];           // -o 输出路径
w32 outlen;
uw8 platbuf[64];           // -platform 平台名
w32 platlen;

// ================= 原生后端：字节发射原语 =================
// 输出缓冲 cbuf 在此复用为字节流（fclose 后重写）。len64/imm 均用小端。
wvoid pbin(w32 b) { if (clen < 16777216) { cbuf[clen] = b; clen = clen + 1; } }
wvoid p16(w32 v) { pbin(v & 255); pbin((v >> 8) & 255); }
w32 p32bro(w64 v, w32 bw) {   // 取 v 的第 bw/8 字节（0=低位），无符号逻辑右移提取
    return w32((v >> bw) & 255);
}
wvoid p64(w64 v) {
    w32 i = 0;
    while (i < 8) { pbin(p32bro(v, i * 8)); i = i + 1; }
}

wvoid cput(w8 c) {
    cbuf[clen] = c; clen = clen + 1;
}
// 追加字符串字面量（终止 NUL 推后统一加）
w32 cstrLen(wstring s) { w32 i = 0; while (1) { if (s[i] == 0) return i; i = i + 1; } }
wvoid cputS(wstring s) {
    w32 i = 0;
    while (1) { uw8 c = s[i]; if (c == 0) break; cbuf[clen] = c; clen = clen + 1; i = i + 1; }
}
// 从 srcbuf[start..start+len) 追加原文（用于变量/函数名）
wvoid cputSpan(w32 start, w32 len) {
    w32 i = 0;
    while (i < len) { cbuf[clen] = srcbuf[start + i]; clen = clen + 1; i = i + 1; }
}
// 十进制定点整数
wvoid cputNum(w64 v) {
    if (v == 0) { cbuf[clen] = 48; clen = clen + 1; return; }
    w64 t = v; w32 tmp[24]; w32 n = 0;
    while (t > 0) { tmp[n] = t % 10; t = t / 10; n = n + 1; }
    while (n > 0) { n = n - 1; cbuf[clen] = 48 + tmp[n]; clen = clen + 1; }
}
// 从 strpool 追加转义后的 C 字符串字面量（已含引号外的转义）
wvoid cputStrLit(w32 off, w32 len) {
    cput(34); // "
    w32 i = 0;
    while (i < len) {
        uw8 c = strpool[off + i];
        if (c == 92)      { cputS("\\\\"); }
        else if (c == 34) { cputS("\\\""); }
        else if (c == 10) { cputS("\\n"); }
        else if (c == 9)  { cputS("\\t"); }
        else if (c == 13) { cputS("\\r"); }
        else cput(c);
        i = i + 1;
    }
    cput(34);
}

w32 newNode(w32 k, w32 line) {
    w32 i = nodeCount + 1;   // 索引从 1 开始，保留 0 作为链表空哨兵
    nkind[i] = k; nline[i] = line;
    nA[i] = 0; nB[i] = 0; nC[i] = 0;
    nStart[i] = 0; nLen[i] = 0; nVal[i] = 0; nStr[i] = 0;
    nNext[i] = 0; nType[i] = 0; nLast[i] = 0;
    nodeCount = nodeCount + 1;
    return i;
}

// ================= 内嵌 lexer =================
uw8 lpeekChar() { if (ppos >= 1048576) return 0; return srcbuf[ppos]; }
uw8 lpeekAt(w32 off) { if (ppos + off >= 1048576) return 0; return srcbuf[ppos + off]; }
uw8 ladvance() { uw8 c = srcbuf[ppos]; if (c == 10) lexline = lexline + 1; ppos = ppos + 1; return c; }
w32 lisNum(uw8 c) { if (c >= 48 && c <= 57) return 1; return 0; }
w32 lisLet(uw8 c) {
    if (c >= 97 && c <= 122) return 1;
    if (c >= 65 && c <= 90) return 1;
    if (c == 95) return 1;
    return 0;
}
w32 lisIdent(uw8 c) {
    if (c >= 97 && c <= 122) return 1;
    if (c >= 65 && c <= 90) return 1;
    if (c >= 48 && c <= 57) return 1;
    if (c == 95) return 1;
    return 0;
}
w32 kwEq(w32 s, wstring kw) {
    w32 i = 0;
    while (1) { uw8 b = kw[i]; if (b == 0) break;
        if (srcbuf[s + i] != b) return 0; i = i + 1; }
    if (lisIdent(srcbuf[s + i])) return 0;
    return 1;
}
wvoid emitTk(w32 k, w32 s, w32 l, w64 iv) {
    tokkind[tkCount] = k; tokival[tkCount] = iv; tokline[tkCount] = lexline;
    tokStart[tkCount] = s; tokLen[tkCount] = l; tkCount = tkCount + 1;
}
wvoid lskip() {
    while (1) {
        uw8 c = lpeekChar();
        if (c == 32 || c == 9 || c == 13 || c == 10) ladvance();
        else if (c == 47 && lpeekAt(1) == 47) {
            while (1) { uw8 d = lpeekChar(); if (d == 0 || d == 10) break; ladvance(); }
        } else if (c == 47 && lpeekAt(1) == 42) {
            ladvance(); ladvance();
            while (1) {
                uw8 a = lpeekChar(); uw8 b = lpeekAt(1);
                if (a == 0) break;
                if (a == 42 && b == 47) { ladvance(); ladvance(); break; }
                ladvance();
            }
        } else break;
    }
}
wvoid llexNum() {
    w64 val = 0; w32 base = 10; w32 s = ppos;
    if (lpeekChar() == 48 && (lpeekAt(1) == 120 || lpeekAt(1) == 88)) { base = 16; ladvance(); ladvance(); }
    else if (lpeekChar() == 48 && (lpeekAt(1) == 98 || lpeekAt(1) == 66)) { base = 2; ladvance(); ladvance(); }
    while (1) {
        uw8 c = lpeekChar();
        if (base == 16 && c >= 97 && c <= 102) { val = val * 16 + (c - 87); ladvance(); continue; }
        if (base == 16 && c >= 65 && c <= 70) { val = val * 16 + (c - 55); ladvance(); continue; }
        if (base == 2 && (c == 48 || c == 49)) { val = val * 2 + (c - 48); ladvance(); continue; }
        if (c >= 48 && c <= 57) { val = val * base + (c - 48); ladvance(); continue; }
        break;
    }
    emitTk(2, s, ppos - s, val);
}
wvoid llexIdent() {
    w32 s = ppos;
    while (1) { uw8 c = lpeekChar(); if (lisIdent(c)) ladvance(); else break; }
    w32 wl = ppos - s; w32 k = 1;
    if (kwEq(s, "import")) k = 4; else if (kwEq(s, "if")) k = 6;
    else if (kwEq(s, "else")) k = 7; else if (kwEq(s, "while")) k = 8;
    else if (kwEq(s, "for")) k = 9; else if (kwEq(s, "return")) k = 10;
    else if (kwEq(s, "break")) k = 11; else if (kwEq(s, "continue")) k = 12;
    else if (kwEq(s, "struct")) k = 13; else if (kwEq(s, "obj")) k = 14;
    else if (kwEq(s, "out")) k = 17; else if (kwEq(s, "fn")) k = 5;
    emitTk(k, s, wl, 0);
}
wvoid llexString() {
    ladvance(); w32 off = strpoollen;
    while (1) {
        uw8 c = lpeekChar(); if (c == 0) break; ladvance();
        if (c == 34) break;
        if (c == 92) {
            uw8 e = lpeekChar(); ladvance();
            if (e == 110) strpool[strpoollen] = 10;
            else if (e == 116) strpool[strpoollen] = 9;
            else if (e == 114) strpool[strpoollen] = 13;
            else if (e == 92) strpool[strpoollen] = 92;
            else if (e == 34) strpool[strpoollen] = 34;
            else strpool[strpoollen] = e;
            strpoollen = strpoollen + 1;
        } else { strpool[strpoollen] = c; strpoollen = strpoollen + 1; }
    }
    tokkind[tkCount] = 3; tokival[tkCount] = off; tokline[tkCount] = lexline;
    tokStart[tkCount] = off; tokLen[tkCount] = strpoollen - off; tkCount = tkCount + 1;
}
wvoid llexChar() {
    // 单引号字符字面量 'x' / '\n'：求值为字节，token 52，值存 tokival
    ladvance();                       // 消费 '
    w32 val = 0;
    if (lpeekChar() == 92) {          // 反斜杠转义
        ladvance();
        uw8 e = lpeekChar();
        if (e == 110) val = 10;       // \n
        else if (e == 116) val = 9;   // \t
        else if (e == 114) val = 13;  // \r
        else if (e == 48) val = 0;    // \0
        else if (e == 92) val = 92;   // \\
        else if (e == 39) val = 39;   // \'
        else if (e == 34) val = 34;   // \"
        else val = e;
        ladvance();
    } else {
        val = lpeekChar();
        ladvance();
    }
    if (lpeekChar() == 39) ladvance();  // 消费 '
    emitTk(52, 0, 0, val);
}
wvoid llexAt() {
    w32 s = ppos; ladvance();
    while (1) { uw8 c = lpeekChar(); if (lisLet(c) || lisNum(c)) ladvance(); else break; }
    w32 wl = ppos - s; w32 k = 47;
    if (kwEq(s, "@export")) k = 15; else if (kwEq(s, "@extern")) k = 16;
    else if (kwEq(s, "@volatile")) k = 60; else if (kwEq(s, "@const")) k = 61;
    else if (kwEq(s, "@packed")) k = 62; else if (kwEq(s, "@noReturn")) k = 63;
    else if (kwEq(s, "@of")) k = 64; else if (kwEq(s, "@interrupt")) k = 65;
    else if (kwEq(s, "@interrupt_err")) k = 66;
    emitTk(k, s, wl, 0);
}
wvoid ltokenize() {
    ppos = 0; lexline = 1; tkCount = 0;
    while (1) {
        lskip();
        uw8 c = lpeekChar();
        if (c == 0) break;
        if (lisNum(c)) { llexNum(); continue; }
        if (c == 34) { llexString(); continue; }
        if (c == 39) { llexChar(); continue; }
        if (lisLet(c)) { llexIdent(); continue; }
        if (c == 64) { llexAt(); continue; }
        ladvance();
        w32 s = ppos - 1; w32 k = 48;
        if (c == 40) k = 18; else if (c == 41) k = 19;
        else if (c == 123) k = 20; else if (c == 125) k = 21;
        else if (c == 91) k = 22; else if (c == 93) k = 23;
        else if (c == 44) k = 24; else if (c == 59) k = 25;
        else if (c == 58) k = 26; else if (c == 46) k = 28;
        else if (c == 43) k = 31; else if (c == 42) k = 30;
        else if (c == 47) k = 34; else if (c == 37) k = 35;
        else if (c == 45) { if (lpeekChar() == 62) { ladvance(); k = 27; } else k = 32; }
        else if (c == 61) { if (lpeekChar() == 61) { ladvance(); k = 37; } else k = 36; }
        else if (c == 33) { if (lpeekChar() == 61) { ladvance(); k = 38; } else k = 45; }
        else if (c == 60) { if (lpeekChar() == 60) { ladvance(); k = 46; }
                            else if (lpeekChar() == 61) { ladvance(); k = 41; } else k = 39; }
        else if (c == 62) { if (lpeekChar() == 62) { ladvance(); k = 49; }   // >> (shr)
                            else if (lpeekChar() == 61) { ladvance(); k = 42; } else k = 40; }
        else if (c == 94) k = 50;                  // ^ xor（未与《|》相邻时）
        else if (c == 126) k = 51;                 // ~ bitnot
        else if (c == 63) k = 53;                  // ? 三目运算符
        else if (c == 38) { if (lpeekChar() == 38) { ladvance(); k = 43; } else k = 29; }
        else if (c == 124) { if (lpeekChar() == 124) { ladvance(); k = 44; } else k = 48; }
        emitTk(k, s, ppos - s, 0);
    }
    emitTk(0, 0, 0, 0);
}
wvoid fillSrc(wstring s) {
    w32 i = 0;
    while (1) { uw8 c = s[i]; if (c == 0) break; srcbuf[srcLen] = c; srcLen = srcLen + 1; i = i + 1; }
}

// ================= parser 基础 =================
w32 tpos;
w32 atTok(w32 k) { return (tokkind[tpos] == k); }
w32 curKind() { return tokkind[tpos]; }
w32 peekKind(w32 off) {
    if (tpos + off >= 1048576) return 0;
    return tokkind[tpos + off];
}
wvoid consumeTok() { if (tokkind[tpos] != 0) tpos = tpos + 1; }
w64 curVal() { return tokival[tpos]; }
w32 curStart() { return tokStart[tpos]; }
w32 curLen() { return tokLen[tpos]; }

// 类型名比较：src[s..s+l) 恰好等于 kw
w32 typeEq(w32 s, w32 l, wstring kw) {
    w32 i = 0;
    while (1) { uw8 b = kw[i]; if (b == 0) break;
        if (i >= l) return 0; if (srcbuf[s + i] != b) return 0; i = i + 1; }
    if (i != l) return 0;
    return 1;
}
// 判断当前 token 是否为内置类型名（不消费）
w32 isTypeAt() {
    if (tokkind[tpos] != 1) return 0;
    w32 s = curStart(); w32 l = curLen();
    if (typeEq(s, l, "uw8") || typeEq(s, l, "uw16") || typeEq(s, l, "uw32") || typeEq(s, l, "uw64")) return 1;
    if (typeEq(s, l, "w8") || typeEq(s, l, "w16") || typeEq(s, l, "w32") || typeEq(s, l, "w64")) return 1;
    if (typeEq(s, l, "wstring") || typeEq(s, l, "wptr") || typeEq(s, l, "wvoid")) return 1;
    return 0;
}
// 解析类型；返回编码，非类型返回 12
w32 parseType() {
    if (tokkind[tpos] != 1) return 12;
    w32 s = curStart(); w32 l = curLen();
    w32 enc = 12;
    if (typeEq(s, l, "uw8")) enc = 1; else if (typeEq(s, l, "uw16")) enc = 2;
    else if (typeEq(s, l, "uw32")) enc = 3; else if (typeEq(s, l, "uw64")) enc = 4;
    else if (typeEq(s, l, "w8")) enc = 5; else if (typeEq(s, l, "w16")) enc = 6;
    else if (typeEq(s, l, "w32")) enc = 7; else if (typeEq(s, l, "w64")) enc = 8;
    else if (typeEq(s, l, "wstring")) enc = 9; else if (typeEq(s, l, "wptr")) enc = 10;
    else if (typeEq(s, l, "wvoid")) enc = 12;
    if (enc != 12) consumeTok();
    else if (typeEq(s, l, "wvoid")) consumeTok();
    return enc;
}

// ================= 表达式 =================
w32 parseExpr();
w32 parseAssign();
w32 parseOr();
w32 parseLAnd();
w32 parseBitOr();
w32 parseBitXor();
w32 parseBitAnd();
w32 parseEquality();
w32 parseRelational();
w32 parseShift();
w32 parseAdditive();
w32 parseMultiplicative();
w32 parseUnary();
w32 parsePostfix();
w32 parsePrimary();
w32 parseArgs();
w32 parseStatement();
w32 parseBlock();
w32 parseVarDecl();
w32 parseTernary();
w32 parseInitList();

w32 findObj(w32 s, w32 ln);
w32 objSize(w32 id);
w32 objFieldOf(w32 id, w32 fs, w32 fl);
w32 typeW(w32 enc);
wvoid parseObjBlock();
w32 constEval(w32 e);
w32 globFind(w32 s, w32 ln);
w32 globWidth(w32 g);

w32 parseExpr() { return parseAssign(); }

w32 parseAssign() {
    w32 left = parseTernary();
    if (atTok(36)) {
        consumeTok();
        w32 right = parseAssign();
        w32 e = newNode(7, nline[left]);
        nA[e] = left; nB[e] = right; nType[e] = nType[right];
        return e;
    }
    return left;
}
w32 parseTernary() {
    w32 c = parseOr();
    if (atTok(53)) {
        consumeTok();
        w32 t = parseAssign();
        if (atTok(26)) consumeTok();   // :
        w32 f = parseTernary();
        w32 e = newNode(13, nline[c]);
        nA[e] = c; nB[e] = t; nC[e] = f; nType[e] = nType[t];
        return e;
    }
    return c;
}
w32 parseOr() {
    w32 left = parseLAnd();
    while (atTok(44)) { consumeTok(); w32 r = parseLAnd();
        w32 e = newNode(4, nline[left]); nA[e] = left; nB[e] = r; nC[e] = 44; left = e; }
    return left;
}
w32 parseLAnd() {
    w32 left = parseBitOr();
    while (atTok(43)) { consumeTok(); w32 r = parseBitOr();
        w32 e = newNode(4, nline[left]); nA[e] = left; nB[e] = r; nC[e] = 43; left = e; }
    return left;
}
w32 parseBitOr() {
    w32 left = parseBitXor();
    while (atTok(48)) { consumeTok(); w32 r = parseBitXor();
        w32 e = newNode(4, nline[left]); nA[e] = left; nB[e] = r; nC[e] = 48; left = e; }
    return left;
}
w32 parseBitXor() {
    w32 left = parseBitAnd();
    while (atTok(50)) { consumeTok(); w32 r = parseBitAnd();
        w32 e = newNode(4, nline[left]); nA[e] = left; nB[e] = r; nC[e] = 50; left = e; }
    return left;
}
w32 parseBitAnd() {
    w32 left = parseEquality();
    while (atTok(29)) { consumeTok(); w32 r = parseEquality();
        w32 e = newNode(4, nline[left]); nA[e] = left; nB[e] = r; nC[e] = 29; left = e; }
    return left;
}
w32 parseEquality() {
    w32 left = parseRelational();
    while (atTok(37) || atTok(38)) { w32 op = curKind(); consumeTok();
        w32 r = parseRelational(); w32 e = newNode(4, nline[left]);
        nA[e] = left; nB[e] = r; nC[e] = op; left = e; }
    return left;
}
w32 parseRelational() {
    w32 left = parseShift();
    while (atTok(39) || atTok(40) || atTok(41) || atTok(42)) { w32 op = curKind(); consumeTok();
        w32 r = parseShift(); w32 e = newNode(4, nline[left]);
        nA[e] = left; nB[e] = r; nC[e] = op; left = e; }
    return left;
}
w32 parseShift() {
    w32 left = parseAdditive();
    while (atTok(46) || atTok(49)) { w32 op = curKind(); consumeTok();
        w32 r = parseAdditive(); w32 e = newNode(4, nline[left]);
        nA[e] = left; nB[e] = r; nC[e] = op; left = e; }
    return left;
}
w32 parseAdditive() {
    w32 left = parseMultiplicative();
    while (atTok(31) || atTok(32)) { w32 op = curKind(); consumeTok();
        w32 r = parseMultiplicative(); w32 e = newNode(4, nline[left]);
        nA[e] = left; nB[e] = r; nC[e] = op; left = e; }
    return left;
}
w32 parseMultiplicative() {
    w32 left = parseUnary();
    while (atTok(30) || atTok(34) || atTok(35)) { w32 op = curKind(); consumeTok();
        w32 r = parseUnary(); w32 e = newNode(4, nline[left]);
        nA[e] = left; nB[e] = r; nC[e] = op; left = e; }
    return left;
}
w32 parseUnary() {
    if (atTok(32) || atTok(45) || atTok(51)) {
        w32 op = curKind(); consumeTok();
        w32 operand = parseUnary();
        w32 e = newNode(5, nline[operand]); nA[e] = operand; nC[e] = op;
        return e;
    }
    if (atTok(29)) {                 // & expr => 取地址
        consumeTok();
        w32 operand = parseUnary();
        w32 e = newNode(12, nline[operand]); nA[e] = operand;
        return e;
    }
    return parsePostfix();
}
w32 parseArgs() {
    // 已消费 '('；解析到 ')'。返回参数链表头（用 nNext 串联）
    w32 head = 0; w32 tail = 0;
    if (atTok(19)) { consumeTok(); return 0; }
    while (1) {
        w32 a = parseExpr();
        nNext[a] = 0;
        if (head == 0) head = a; else nNext[tail] = a;
        tail = a;
        if (atTok(24)) { consumeTok(); continue; }
        break;
    }
    if (atTok(19)) consumeTok();
    return head;
}
w32 parsePostfix() {
    w32 e = parsePrimary();
    while (1) {
        if (atTok(22)) {                     // [ index ]
            consumeTok();
            w32 idx = parseExpr();
            if (atTok(23)) consumeTok();
            w32 ne = newNode(9, nline[e]); nA[ne] = e; nB[ne] = idx;
            e = ne;
        } else if (atTok(18)) {              // call / method
            if (nkind[e] == 3) {             // Var -> Call
                consumeTok();
                w32 args = parseArgs();
                w32 ne = newNode(6, nline[e]);
                nStart[ne] = nStart[e]; nLen[ne] = nLen[e];
                nB[ne] = args;
                e = ne;
            } else if (nkind[e] == 10) {     // Member -> MethodCall
                consumeTok();
                w32 args = parseArgs();
                w32 ne = newNode(11, nline[e]);
                nA[ne] = nA[e]; nStart[ne] = nStart[e]; nLen[ne] = nLen[e];
                nB[ne] = args;
                e = ne;
            } else break;
        } else if (atTok(28)) {              // . member
            consumeTok();
            w32 ne = newNode(10, nline[e]);
            nA[ne] = e;
            nStart[ne] = curStart(); nLen[ne] = curLen();
            if (tokkind[tpos] == 1) consumeTok();
            e = ne;
        } else break;
    }
    return e;
}
w32 parsePrimary() {
    w32 t = curKind();
    if (t == 64) {                   // @of(T, field) -> 编译期常数值
        consumeTok();
        if (atTok(18)) consumeTok();
        w32 ts = curStart(); w32 tl = curLen();
        if (tokkind[tpos] == 1) consumeTok();
        if (atTok(24)) consumeTok();
        w32 fs = curStart(); w32 fl = curLen();
        if (tokkind[tpos] == 1) consumeTok();
        if (atTok(19)) consumeTok();
        w32 id = findObj(ts, tl);
        w32 off = 0;
        if (id != 2147483647) off = objFieldOf(id, fs, fl);
        w32 e = newNode(1, tokline[tpos]); nVal[e] = off; nType[e] = 7;
        return e;
    }
    if (t == 2) {
        w32 e = newNode(1, tokline[tpos]); nVal[e] = curVal();
        nType[e] = 7;                       // 默认 w32
        consumeTok(); return e;
    }
    if (t == 52) {                          // 字符字面量 'x'
        w32 e = newNode(1, tokline[tpos]); nVal[e] = curVal();
        nType[e] = 1;                       // uw8
        consumeTok(); return e;
    }
    if (t == 3) {
        w32 e = newNode(2, tokline[tpos]);
        nStr[e] = curStart(); nLen[e] = curLen(); nType[e] = 9;
        consumeTok(); return e;
    }
    if (t == 1 && peekKind(1) == 18 && typeEq(curStart(), curLen(), "sizeof")) {
        // sizeof(T)：编译期求 obj 大小
        consumeTok(); if (atTok(18)) consumeTok();
        w32 ts = curStart(); w32 tl = curLen();
        if (tokkind[tpos] == 1) consumeTok();
        if (atTok(19)) consumeTok();
        w32 id = findObj(ts, tl);
        w32 sz = 0;
        if (id != 2147483647) sz = objSize(id);
        w32 e = newNode(1, tokline[tpos]); nVal[e] = sz; nType[e] = 7;
        return e;
    }
    if (t == 1) {
        w32 s = curStart(); w32 l = curLen();
        if (peekKind(1) == 18) {        // cast: type(...)
            w32 enc = 12;
            if (typeEq(s, l, "uw8")) enc = 1; else if (typeEq(s, l, "uw32")) enc = 3;
            else if (typeEq(s, l, "uw64")) enc = 4; else if (typeEq(s, l, "w32")) enc = 7;
            else if (typeEq(s, l, "w64")) enc = 8; else if (typeEq(s, l, "wstring")) enc = 9;
            else if (typeEq(s, l, "wptr")) enc = 10;
            if (enc != 12) {
                consumeTok();
                if (atTok(18)) consumeTok();
                w32 src = parseExpr();
                if (atTok(19)) consumeTok();
                w32 e = newNode(8, tokline[tpos]); nA[e] = src; nType[e] = enc;
                return e;
            }
        }
        w32 e = newNode(3, tokline[tpos]);
        nStart[e] = s; nLen[e] = l;
        consumeTok(); return e;
    }
    if (t == 18) { consumeTok(); w32 e = parseExpr(); if (atTok(19)) consumeTok(); return e; }
    return newNode(0, tokline[tpos]);
}

// ================= 语句 =================
w32 parseStatement() {
    w32 t = curKind();
    if (t == 1 && peekKind(1) == 1 && (peekKind(2) == 36 || peekKind(2) == 22 || peekKind(2) == 25)) {
        return parseVarDecl();      // C 风格变量声明
    }
    if (t == 20) return parseBlock();
    if (t == 6) {                    // if
        consumeTok(); w32 s = newNode(103, tokline[tpos]);
        if (atTok(18)) consumeTok();
        nA[s] = parseExpr(); if (atTok(19)) consumeTok();
        nB[s] = parseStatement();
        if (atTok(7)) { consumeTok(); nC[s] = parseStatement(); }
        return s;
    }
    if (t == 8) {                    // while
        consumeTok(); w32 s = newNode(104, tokline[tpos]);
        if (atTok(18)) consumeTok();
        nA[s] = parseExpr(); if (atTok(19)) consumeTok();
        nB[s] = parseStatement();
        return s;
    }
    if (t == 10) {                   // return
        consumeTok(); w32 s = newNode(102, tokline[tpos]);
        if (!atTok(25)) nA[s] = parseExpr();
        if (atTok(25)) consumeTok();
        return s;
    }
    if (t == 11) { consumeTok(); if (atTok(25)) consumeTok(); return newNode(107, tokline[tpos]); }
    if (t == 12) { consumeTok(); if (atTok(25)) consumeTok(); return newNode(108, tokline[tpos]); }
    if (t == 17) {                   // out << ...
        consumeTok(); w32 s = newNode(109, tokline[tpos]);
        w32 head = 0; w32 tail = 0; w32 cnt = 0;
        while (atTok(46)) {
            consumeTok();
            w32 it = parseExpr();
            nNext[it] = 0;
            if (head == 0) head = it; else nNext[tail] = it;
            tail = it; cnt = cnt + 1;
        }
        if (atTok(25)) consumeTok();
        nB[s] = head; nC[s] = cnt;
        return s;
    }
    // 表达式语句
    w32 s = newNode(100, tokline[tpos]);
    nA[s] = parseExpr();
    if (atTok(25)) consumeTok();
    return s;
}
w32 parseBlock() {
    w32 b = newNode(106, tokline[tpos]);
    if (atTok(20)) consumeTok();
    w32 head = 0; w32 tail = 0;
    while (!atTok(21) && curKind() != 0) {
        w32 before = tpos;
        w32 st = parseStatement();
        if (tpos == before) {
            printf("STUCK k=%d line=%d\n", tokkind[tpos], tokline[tpos]);
            consumeTok();
        }
        nNext[st] = 0;
        if (head == 0) head = st; else nNext[tail] = st;
        tail = st;
    }
    if (atTok(21)) consumeTok();
    nA[b] = head;
    return b;
}
w32 parseVarDecl() {
    w32 e = newNode(101, tokline[tpos]);
    nType[e] = parseType();
    nStart[e] = curStart(); nLen[e] = curLen();
    if (tokkind[tpos] == 1) consumeTok();
    if (atTok(22)) {
        consumeTok();
        if (tokkind[tpos] == 2) { nVal[e] = curVal(); consumeTok(); }
        if (atTok(23)) consumeTok();
        nC[e] = 1;                       // 数组
    }
    if (atTok(36)) {
        consumeTok();
        if (atTok(20)) {
            // 局部数组初始化列表 { c1, c2, ... }：元素数写入 nVal，列表节点写入 nA
            w32 il = parseInitList();
            if (nC[e] == 1 && nVal[e] == 0) nVal[e] = nB[il];
            nA[e] = il;
        } else {
            nA[e] = parseExpr();
        }
    }
    if (atTok(25)) consumeTok();
    return e;
}

// 解析 { e1, e2, ... } 初始化列表：返回 kind 15 节点（nA=表达式链表头，nB=元素数）
w32 parseInitList() {
    w32 e = newNode(15, tokline[tpos]);
    consumeTok();                        // {
    w32 head = 0; w32 tail = 0; w32 cnt = 0;
    while (!atTok(21) && curKind() != 0) {
        w32 it = parseExpr();
        nNext[it] = 0;
        if (head == 0) head = it; else nNext[tail] = it;
        tail = it; cnt = cnt + 1;
        if (atTok(24)) consumeTok();     // ,
    }
    if (atTok(21)) consumeTok();         // }
    nA[e] = head; nB[e] = cnt;
    return e;
}

// ================= 顶层 / 函数 =================
w32 parseFnC(w32 retType, w32 isExp);

w32 parseModuleBody() {
    while (tokkind[tpos] != 0) {
        if (atTok(4)) {                  // import ... ;
            while (tokkind[tpos] != 25 && tokkind[tpos] != 0) consumeTok();
            if (atTok(25)) consumeTok();
            continue;
        }
        if (atTok(16)) {                 // @extern <ret> <name>(params) ;
            consumeTok();                // 吃掉 @extern
            w32 er = parseType();
            w32 e = newNode(130, tokline[tpos]);
            nType[e] = er;
            if (tokkind[tpos] == 1) { nStart[e] = curStart(); nLen[e] = curLen(); consumeTok(); }
            if (atTok(18)) consumeTok();
            w32 ph = 0; w32 pt = 0;
            while (!atTok(19) && tokkind[tpos] != 0) {
                w32 p = newNode(120, tokline[tpos]);
                nC[p] = 0;
                if (atTok(28)) {          // '.' → 变参 "..."
                    while (atTok(28)) consumeTok();
                    nC[p] = 1;
                } else {
                    nType[p] = parseType();
                    if (tokkind[tpos] == 1) consumeTok();
                }
                nNext[p] = 0;
                if (ph == 0) ph = p; else nNext[pt] = p; pt = p;
                if (atTok(24)) { consumeTok(); continue; }
                if (!atTok(19) && tokkind[tpos] != 0) {
                    printf("EXTSTUCK k=%d line=%d\n", tokkind[tpos], tokline[tpos]);
                    consumeTok();
                }
            }
            if (atTok(19)) consumeTok();
            nLast[e] = ph;
            if (atTok(25)) consumeTok();
            nNext[e] = externsHead; externsHead = e;
            continue;
        }
        w32 isExp = 0;
        if (atTok(62)) { consumeTok(); if (atTok(14)) { parseObjBlock(); continue; } continue; }
        if (atTok(60) || atTok(61)) { consumeTok(); continue; }
        if (atTok(63)) { gNoRet = 1; consumeTok(); continue; }
        if (atTok(65)) { gIntr = 1; consumeTok(); continue; }
        if (atTok(66)) { gIntrErr = 1; consumeTok(); continue; }
        if (atTok(15)) { isExp = 1; consumeTok(); }
        if (atTok(14)) {                 // obj ...（bare 未 @packed 也按 packed 收集）
            parseObjBlock(); continue;
        }
        w32 rt = parseType();
        if (tokkind[tpos] == 1 && peekKind(1) == 18) {
            w32 f = parseFnC(rt, isExp);
            if (gNoRet) { kernelEnt = f; gNoRet = 0; }
            if (gIntr) { nB[f] = 1; gIntr = 0; }
            if (gIntrErr) { nB[f] = 2; gIntrErr = 0; }
            nNext[f] = funcsHead; funcsHead = f;
            continue;
        }
        if (rt != 12) {                     // void 不可能成为全局变量，跳过残留 token
            w32 g = newNode(101, tokline[tpos]);   // 顶层全局 var/数组
            nType[g] = rt;
            nStart[g] = curStart(); nLen[g] = curLen();
            if (tokkind[tpos] == 1) consumeTok();
            globStride[g] = globWidth(g);          // 标量默认步长=元素宽度
            if (atTok(22)) {
                w32 total = 1;
                w32 stride = 1;
                w32 first = 1;
                while (atTok(22)) {
                    consumeTok();                       // [
                    w32 dim = constEval(parseExpr());
                    if (first != 0) first = 0; else stride = stride * dim;
                    total = total * dim;
                    if (atTok(23)) consumeTok();        // ]
                }
                nVal[g] = total; nC[g] = 1;
                globStride[g] = stride * globWidth(g);// 第一维下标步长（字节）= 后续维度元素数 * 元素宽度
            }
            if (atTok(36)) { consumeTok(); nA[g] = parseExpr(); }
            if (atTok(25)) consumeTok();
            nNext[g] = globlsHead; globlsHead = g;
            continue;
        }
        if (tokkind[tpos] != 0) consumeTok();
    }
    return 0;
}

// 编译期常量求值：用于全局数组维度 / 常量表达式
w32 constEval(w32 e) {
    w32 k = nkind[e];
    if (k == 1) return nVal[e];                        // 整数字面量
    if (k == 4) {                                      // 二元运算
        w32 op = nC[e];
        w32 a = constEval(nA[e]);
        w32 b = constEval(nB[e]);
        if (op == 31) return a + b;                    // +
        if (op == 32) return a - b;                    // -
        if (op == 30) return a * b;                    // *
        if (op == 34) return a / b;                    // /
        if (op == 35) return a % b;                    // %
        if (op == 46) return a << b;                   // <<
        if (op == 49) return a >> b;                   // >>
        if (op == 29) return a & b;                    // &
        if (op == 48) return a | b;                    // |
        if (op == 50) return a ^ b;                    // ^
        return a;
    }
    if (k == 5) {                                      // 一元运算
        w32 op = nC[e];
        w32 a = constEval(nA[e]);
        if (op == 32) return -a;                       // -
        if (op == 51) return ~a;                       // ~
        if (op == 45) { if (a != 0) return 0; return 1; } // !
        return a;
    }
    if (k == 3) {                                      // 标识符 → 全局常量
        w32 g = globFind(nStart[e], nLen[e]);
        if (g != 0 && nA[g] != 0) return constEval(nA[g]);
        return 0;
    }
    return 0;
}
w32 parseFnC(w32 retType, w32 isExp) {
    w32 f = newNode(110, tokline[tpos]);
    nType[f] = retType; nStart[f] = curStart(); nLen[f] = curLen(); nC[f] = isExp;
    if (tokkind[tpos] == 1) consumeTok();
    if (atTok(18)) consumeTok();
    w32 ph = 0; w32 pt = 0;
    if (!atTok(19)) {                    // C 风格参数 type name（可选 name[] 数组参数）
        while (1) {
            w32 p = newNode(120, tokline[tpos]);
            nType[p] = parseType();
            nStart[p] = curStart(); nLen[p] = curLen();
            if (tokkind[tpos] == 1) consumeTok();
            if (atTok(22)) {             // name[] 数组参数（指针语义）
                consumeTok();            // [
                if (tokkind[tpos] == 2) consumeTok();
                if (atTok(23)) consumeTok();  // ]
                nB[p] = 1;
            }
            nNext[p] = 0;
            if (ph == 0) ph = p; else nNext[pt] = p; pt = p;
            if (atTok(24)) { consumeTok(); continue; }
            break;
        }
    }
    if (atTok(19)) consumeTok();
    nLast[f] = ph;
    if (atTok(25)) { nA[f] = 0; consumeTok(); return f; }   // 前向声明（仅原型，无函数体）
    nA[f] = parseBlock();
    return f;
}

// ================= 代码生成：AST → C 文本 =================
// 类型编码 → C 类型名
wvoid ctype(w32 enc) {
    if (enc == 1) cputS("uint8_t");
    else if (enc == 2) cputS("uint16_t");
    else if (enc == 3) cputS("uint32_t");
    else if (enc == 4) cputS("uint64_t");
    else if (enc == 5) cputS("int8_t");
    else if (enc == 6) cputS("int16_t");
    else if (enc == 7) cputS("int32_t");
    else if (enc == 8) cputS("int64_t");
    else if (enc == 9) cputS("char*");
    else if (enc == 10) cputS("void*");
    else if (enc == 12) cputS("void");
    else cputS("void");
}
// 二元运算符编号 → C 运算符
wvoid cop(w32 op) {
    if (op == 31) cputS("+");
    else if (op == 32) cputS("-");
    else if (op == 30) cputS("*");
    else if (op == 34) cputS("/");
    else if (op == 35) cputS("%");
    else if (op == 46) cputS("<<");
    else if (op == 49) cputS(">>");
    else if (op == 29) cputS("&");
    else if (op == 48) cputS("|");
    else if (op == 50) cputS("^");
    else if (op == 37) cputS("==");
    else if (op == 38) cputS("!=");
    else if (op == 39) cputS("<");
    else if (op == 40) cputS(">");
    else if (op == 41) cputS("<=");
    else if (op == 42) cputS(">=");
    else if (op == 43) cputS("&&");
    else if (op == 44) cputS("||");
    else cputS("?");
}
// 判断 name(start,len) 是否为本模块 w 函数（非 extern、非 main）
w32 isWFn(w32 s, w32 len) {
    w32 f = funcsHead;
    while (f != 0) {
        w32 fl = nLen[f];
        if (fl == len) {
            w32 match = 1; w32 i = 0;
            while (i < len) { if (srcbuf[nStart[f]+i] != srcbuf[s+i]) { match = 0; break; } i = i + 1; }
            if (match) return 1;
        }
        f = nNext[f];
    }
    return 0;
}
// name(start,len) 是否为标准头已声明的 CRT 函数（避免重复 extern 导致 C 重定义）
w32 crtSkip(w32 s, w32 len) {
    if (kwEq(s, "printf")) return 1;
    if (kwEq(s, "puts")) return 1;
    if (kwEq(s, "malloc")) return 1;
    if (kwEq(s, "free")) return 1;
    if (kwEq(s, "exit")) return 1;
    if (kwEq(s, "memset")) return 1;
    if (kwEq(s, "strlen")) return 1;
    if (kwEq(s, "strcmp")) return 1;
    if (kwEq(s, "memcpy")) return 1;
    if (kwEq(s, "sprintf")) return 1;
    if (kwEq(s, "snprintf")) return 1;
    if (kwEq(s, "fopen")) return 1;
    if (kwEq(s, "fread")) return 1;
    if (kwEq(s, "fwrite")) return 1;
    if (kwEq(s, "fclose")) return 1;
    if (kwEq(s, "putchar")) return 1;
    if (kwEq(s, "getchar")) return 1;
    if (kwEq(s, "fseek")) return 1;
    if (kwEq(s, "ftell")) return 1;
    if (kwEq(s, "remove")) return 1;
    if (kwEq(s, "rename")) return 1;
    if (kwEq(s, "getenv")) return 1;
    if (kwEq(s, "setenv")) return 1;
    if (kwEq(s, "unsetenv")) return 1;
    return 0;
}
// 输出带前缀的函数名（非 main 加 w_），name 在 srcbuf
wvoid cffn(w32 s, w32 len) {
    if (len == 4 && srcbuf[s]==109 && srcbuf[s+1]==97 && srcbuf[s+2]==105 && srcbuf[s+3]==110) {
        cputSpan(s, len);
    } else {
        cputS("w_"); cputSpan(s, len);
    }
}

w32 curCFn;  // 当前生成中的函数（未用）
w32 gFirst;  // 参数列表首项标记（全局，避免递归污染局部）

wvoid ge(w32 e);
wvoid gs(w32 s);

// 表达式生成：写 C 文本到 cbuf
wvoid ge(w32 e) {
    if (e == 0) { cputS("0"); return; }
    w32 k = nkind[e];
    if (k == 1) { cputNum(nVal[e]); return; }
    if (k == 2) { cputStrLit(nStr[e], nLen[e]); return; }
    if (k == 3) {
        if (nLen[e] > 0) cputSpan(nStart[e], nLen[e]);
        else cputS("0");
        return;
    }
    if (k == 4) {
        cputS("(("); ge(nA[e]); cputS(") "); cop(nC[e]); cputS(" ("); ge(nB[e]); cputS("))");
        return;
    }
    if (k == 5) {
        if (nC[e] == 32) { cputS("(-("); ge(nA[e]); cputS("))"); }
        else if (nC[e] == 51) { cputS("(~("); ge(nA[e]); cputS("))"); }
        else { cputS("(!("); ge(nA[e]); cputS("))"); }
        return;
    }
    if (k == 8) {
        if (nA[e] != 0) { cputS("(("); ctype(nType[e]); cputS(")("); ge(nA[e]); cputS("))"); }
        else cputS("0");
        return;
    }
    if (k == 7) {
        // 赋值
        cputS("(("); ge(nA[e]); cputS(") = ("); ge(nB[e]); cputS("))");
        return;
    }
    if (k == 9) {
        cputS("("); ge(nA[e]); cputS(")[("); ge(nB[e]); cputS(")]");
        return;
    }
    if (k == 6) {
        // 函数调用：callee 名在 nStart/nLen，参数链表头在 nB
        // mem8/16/32/64 内建：mem*(addr) 读、mem*(addr,val) 写 → C 指针直访
        w32 mw2 = isMem(nStart[e], nLen[e]);
        if (mw2 != 0) {
            cputS("(*((volatile ");
            if (mw2 == 8) cputS("uint8_t");
            else if (mw2 == 16) cputS("uint16_t");
            else if (mw2 == 32) cputS("uint32_t");
            else cputS("uint64_t");
            cputS("*)(");
            w32 ma = nB[e];
            ge(ma);
            cputS(")");
            if (nNext[ma] != 0) {
                cputS(" = (");
                ge(nNext[ma]);
                cputS(")");
            }
            cputS("))");
            return;
        }
        if (isWFn(nStart[e], nLen[e])) cffn(nStart[e], nLen[e]);
        else cputSpan(nStart[e], nLen[e]);
        cputS("(");
        w32 a = nB[e];
        gFirst = 1;
        while (a != 0) {
            if (gFirst == 0) { cbuf[clen] = 44; clen = clen + 1; }
            ge(a);
            gFirst = 0;
            a = nNext[a];
        }
        cputS(")");
        return;
    }
    if (k == 10) {
        // 成员访问
        ge(nA[e]); cputS("."); cputSpan(nStart[e], nLen[e]);
        return;
    }
    if (k == 11) {
        // 方法调用：简化按 对象.方法(args)，自举本体不用 obj
        ge(nA[e]); cputS("."); cputSpan(nStart[e], nLen[e]); cputS("(");
        w32 a = nB[e]; gFirst = 1;
        while (a != 0) {
            if (gFirst == 0) { cput(44); }
            ge(a);
            gFirst = 0;
            a = nNext[a];
        }
        cputS(")");
        return;
    }
    cputS("0");
}

// 语句生成
wvoid gs(w32 s) {
    if (s == 0) return;
    w32 k = nkind[s];
    if (k == 106) {                       // Block
        cputS("{\n");
        w32 st = nA[s];
        while (st != 0) { gs(st); st = nNext[st]; }
        cputS("}\n");
        return;
    }
    if (k == 100) { ge(nA[s]); cputS(";\n"); return; }   // ExprStmt
    if (k == 101) {                       // var decl
        ctype(nType[s]); cputS(" ");
        if (nLen[s] > 0) cputSpan(nStart[s], nLen[s]);
        if (nC[s] == 1) { cputS("["); cputNum(nVal[s]); cputS("]"); }
        if (nA[s] != 0) { cputS(" = "); ge(nA[s]); }
        cputS(";\n");
        return;
    }
    if (k == 102) {                       // return
        cputS("    return");
        if (nA[s] != 0) { cputS(" "); ge(nA[s]); }
        cputS(";\n");
        return;
    }
    if (k == 103) {                       // if
        cputS("    if ("); ge(nA[s]); cputS(") ");
        gs(nB[s]);
        if (nC[s] != 0) { cputS("    else "); gs(nC[s]); }
        return;
    }
    if (k == 104) {                       // while
        cputS("    while ("); ge(nA[s]); cputS(") ");
        gs(nB[s]);
        return;
    }
    if (k == 107) { cputS("    break;\n"); return; }
    if (k == 108) { cputS("    continue;\n"); return; }
    if (k == 109) {                       // out << ...
        w32 it = nB[s];
        while (it != 0) {
            if (nkind[it] == 2) {         // 字符串项 → puts
                cputS("    puts("); ge(it); cputS(");\n");
            } else {
                cputS("    printf(\"%lld\\n\", (long long)("); ge(it); cputS("));\n");
            }
            it = nNext[it];
        }
        return;
    }
}

// ================= 裸机原生后端（Linux x86-64 无头 ELF，零 C 依赖） =================
// 定长随机写辅助（写入已分配的 cbuf 区）
wvoid st16(w32 o, w32 v) { cbuf[o] = v % 256; cbuf[o+1] = (v / 256) % 256; }
wvoid st32(w32 o, w32 v) {
    cbuf[o] = v % 256; cbuf[o+1] = (v / 256) % 256;
    cbuf[o+2] = (v / 65536) % 256; cbuf[o+3] = (v / 16777216) % 256;
}
wvoid st64(w32 o, w64 v) {
    w32 i = 0;
    while (i < 8) { cbuf[o+i] = p32bro(v, i * 8); i = i + 1; }
}
wvoid p32(w32 v) { pbin(v & 255); pbin((v >> 8) & 255); pbin((v >> 16) & 255); pbin((v >> 24) & 255); }
// 编码 mov rax, imm64 : 48 B8 imm64
wvoid emovRAXimm(w64 v) { pbin(0x48); pbin(0xB8); p64(v); }
// 编码 call rel32 : E8 rel32（占位，返回 rel 字段偏移用于回填）
w32 ecall() { pbin(0xE8); p32(0); return clen - 4; }

// 生成裸机 ELF。目前最小子集：w32 main(){ return <整数>; }
wvoid genNative() {
    clen = 0;
    // 头区占位 120 字节：ELF64 header(64) + 1 个 program header(56)
    w32 i = 0;
    while (i < 120) { pbin(0); i = i + 1; }
    w32 hdr = 120;
    w64 baseVA = 0x400000;
    w64 entryVA = baseVA + hdr;

    // ---- 生成 _start ----
    // call main
    w32 callPos = ecall();                 // call main（rel 稍后回填）
    // mov rdi, rax   48 89 C7
    pbin(0x48); pbin(0x89); pbin(0xC7);
    // mov rax, 60    48 C7 C0 3C 00 00 00（sys_exit）
    pbin(0x48); pbin(0xC7); pbin(0xC0); pbin(0x3C); pbin(0); pbin(0); pbin(0);
    // syscall        0F 05
    pbin(0x0F); pbin(0x05);

    // ---- 定位 main —— 只支持 return 整数字面量 ----
    w32 mf = 0; w32 f = funcsHead;
    while (f != 0) {
        if (nLen[f] == 4 && srcbuf[nStart[f]]==109 && srcbuf[nStart[f]+1]==97 &&
            srcbuf[nStart[f]+2]==105 && srcbuf[nStart[f]+3]==110) { mf = f; }
        f = nNext[f];
    }
    if (mf == 0) { cputS("err:no main"); return; }
    w32 mb = nA[mf];               // Block
    w32 didReturn = 0;
    w32 mainBody = clen;           // main 函数体代码起始偏移
    // main 函数体（最小子集）：只支持 return 整数字面量
    if (mb != 0) {
        w32 st = nA[mb];           // Block 下首语句
        while (st != 0) {
            if (nkind[st] == 102 && nA[st] != 0 && nkind[nA[st]] == 1) {
                emovRAXimm(nVal[nA[st]]);
                didReturn = 1;
            }
            st = nNext[st];
        }
    }
    if (didReturn == 0) emovRAXimm(0);
    pbin(0xC3);   // ret

    // ---- 回填 call main rel32：main 代码起始偏移 mainBody ----
    w64 rel = (baseVA + mainBody) - (baseVA + callPos) - 5;
    st32(callPos, rel);

    // ---- 写 ELF64 header (0..63) ----
    cbuf[0]=0x7F; cbuf[1]=0x45; cbuf[2]=0x4C; cbuf[3]=0x46;   // \x7fELF
    cbuf[4]=2;  // EI_CLASS 64
    cbuf[5]=1;  // little endian
    cbuf[6]=1;  // version
    cbuf[7]=0;  // OSABI SysV
    st16(16, 2);                       // e_type ET_EXEC
    st16(18, 62);                      // e_machine EM_X86_64
    st32(20, 1);                       // e_version
    st64(24, entryVA);                 // e_entry
    st64(32, 64);                      // e_phoff
    st16(48, 64);                      // e_ehsize
    st16(50, 56);                      // e_phentsize
    st16(52, 1);                       // e_phnum

    // ---- 写 program header (64..119) ----
    w32 p = 64;
    st32(p, 1);       // p_type PT_LOAD
    st32(p+4, 7);     // p_flags R|W|X
    st64(p+8, 0);     // p_offset
    st64(p+16, baseVA);   // p_vaddr
    st64(p+24, baseVA);   // p_paddr
    st64(p+32, clen);     // p_filesz
    st64(p+40, clen);     // p_memsz
    st64(p+48, 0x200000); // p_align
}

wvoid putNr(w32 off, w32 len) {  // 把 srcbuf[off,len) 拷到 cbuf[off*1] 同址
    w32 i = 0; while (i < len) { cbuf[off + i] = srcbuf[off + i]; i = i + 1; }
}
wvoid cputSx(wstring s, w32 off) {  // 把 C 字符串 s 拷到 cbuf[off]
    w32 i = 0; while (1) { uw8 c = s[i]; if (c == 0) break; cbuf[off+i] = c; i = i + 1; }
    cbuf[off+i] = 0;
}

// ================= 裸机原生后端（Windows x86-64 PE，零 C 依赖） =================
// 单 section 布局：.text 段(RVA=0x1000)存代码，.idata 表也并入（可读写执行段）。
// 入口调 main -> rcx=返回值 -> call [IAT] NtTerminateProcess
// 栈机规约：表达式结果在 RAX；二元运算先压左、右算完弹左到 RDX（RDX=左，RAX=右）。

wvoid nBinop(w32 x);
wvoid nge(w32 e);
wvoid ngs(w32 s);
w32 newLbl();
wvoid labSet(w32 id);
wvoid jcc(w32 op, w32 id);
w32 countLcl(w32 s);
w32 elemWOfType(w32 ty);
w32 symIdx(w32 s, w32 ln);
w32 symFind(w32 s, w32 ln);
w32 symAdd(w32 s, w32 ln, w32 ty, w32 arr, w32 cnt);
w32 varSize(w32 ty, w32 arr, w32 cnt);
w32 lclBytes(w32 s);
w32 globFind(w32 s, w32 ln);
w32 globWidth(w32 g);
w32 nameElemW(w32 s, w32 ln);
w32 nodeElemW(w32 a);
wvoid nBaseAddr(w32 s, w32 ln);
wvoid nIdxAddr(w32 e);
w32 fnNodeIfName(w32 s, w32 ln);
w32 findMain();
wvoid nGenFn(w32 f);
wvoid stNegDisp(w32 pos, w32 m);
wvoid stRel(w32 pos, w32 mag, w32 neg);
wvoid rel32(w32 pos, w32 trg, w32 pc);
w32 isPrintn(w32 s, w32 ln);
w32 isMem(w32 s, w32 ln);
w32 isIO(w32 s, w32 ln);
w32 isAsm(w32 s, w32 ln);
// 名字比较：(nStart,nLen) 与固定串 str 是否相同
w32 isName(w32 s, w32 ln, wstring str) {
    w32 m = 1; w32 k = 0;
    while (str[k] != 0) { if (k >= ln || srcbuf[s+k] != str[k]) { m = 0; break; } k = k + 1; }
    if (str[k] == 0 && k != ln) m = 0;
    return m;
}
wvoid emitAsmBytes(w32 so, w32 ln);
wvoid emitIO(w32 io);
wvoid ldMemRCX(w32 mw);
wvoid stMemRCX(w32 mw);
wvoid nEmitAll();

// ---- 基本指令发射 ----
wvoid pushRAX(){ pbin(0x50); }                            // push rax
wvoid popRDX(){ pbin(0x5A); }                             // pop rdx
wvoid mRaxRdx(){ pbin(0x48); pbin(0x89); pbin(0xD0); }    // rax=rdx
wvoid mRdxRax(){ pbin(0x48); pbin(0x89); pbin(0xC2); }    // rdx=rax
wvoid mRaxCx(){ pbin(0x48); pbin(0x89); pbin(0xC8); }     // rax=rcx   (48 89 C8: mov rax,rcx)
wvoid mRcxRax(){ pbin(0x48); pbin(0x89); pbin(0xC1); }    // rcx=rax   (48 89 C1: mov rcx,rax)
wvoid m8Rax(){ pbin(0x49); pbin(0x89); pbin(0xC0); }      // r8=rax
wvoid m9Rax(){ pbin(0x49); pbin(0x89); pbin(0xC1); }      // r9=rax
wvoid xorRAX(){ pbin(0x48); pbin(0x31); pbin(0xC0); }     // xor rax,rax
wvoid testRAX(){ pbin(0x48); pbin(0x85); pbin(0xC0); }    // test rax,rax
// 写 disp32 = (2^32 - m) 小端（m 为正偏移幅度，产生 rbp-处的负偏移）。逐字节进位，规避负数/大常量运算。
wvoid pdisp(w32 m) {
    w32 b0 = 256 - (m % 256); if (b0 == 256) b0 = 0;
    w32 c1 = 0; if (m % 256 != 0) c1 = (m / 256) + 1; else c1 = m / 256;
    pbin(b0);
    w32 b1 = 256 - (c1 % 256); if (b1 == 256) b1 = 0;
    w32 c2 = 0; if (c1 % 256 != 0) c2 = (c1 / 256) + 1; else c2 = c1 / 256;
    pbin(b1);
    w32 b2 = 256 - (c2 % 256); if (b2 == 256) b2 = 0;
    w32 c3 = 0; if (c2 % 256 != 0) c3 = (c2 / 256) + 1; else c3 = c2 / 256;
    pbin(b2);
    pbin((256 - (c3 % 256)) % 256);
}
// mov rax,[rbp-m]
wvoid lRaxM(w32 m){ pbin(0x48); pbin(0x8B); pbin(0x85); pdisp(m); }
// mov [rbp-m],rax
wvoid sM_Rax(w32 m){ pbin(0x48); pbin(0x89); pbin(0x85); pdisp(m); }
// 定宽存储 [rbp-m] = rax 低 w 字节
wvoid sM_RaxW(w32 m, w32 w) {
    if (w == 1) { pbin(0x88); pbin(0x85); pdisp(m); }                 // mov [rbp-m],al
    else if (w == 2) { pbin(0x66); pbin(0x89); pbin(0x85); pdisp(m); } // mov [rbp-m],ax
    else if (w == 4) { pbin(0x89); pbin(0x85); pdisp(m); }            // mov [rbp-m],eax
    else { pbin(0x48); pbin(0x89); pbin(0x85); pdisp(m); }            // mov [rbp-m],rax
}
// 定宽乘法 rax *= imm32（用于数组下标步长）
wvoid mulRAXimm(w32 v) {
    if (v == 1) return;
    if (v == 2) { pbin(0x48); pbin(0xC1); pbin(0xE0); pbin(1); return; }      // shl rax,1
    if (v == 4) { pbin(0x48); pbin(0xC1); pbin(0xE0); pbin(2); return; }      // shl rax,2
    if (v == 8) { pbin(0x48); pbin(0xC1); pbin(0xE0); pbin(3); return; }      // shl rax,3
    pbin(0x48); pbin(0x69); pbin(0xC0); p32(v);                               // imul rax,rax,imm32
}
// 入参存栈：rcx/rdx/r8/r9 -> [rbp-m]
wvoid sM_Rcx(w32 m){ pbin(0x48); pbin(0x89); pbin(0x8D); pdisp(m); }
wvoid sM_Rdx(w32 m){ pbin(0x48); pbin(0x89); pbin(0x95); pdisp(m); }
wvoid sM_R8(w32 m){ pbin(0x4C); pbin(0x89); pbin(0x85); pdisp(m); }
wvoid sM_R9(w32 m){ pbin(0x4C); pbin(0x89); pbin(0x8D); pdisp(m); }
// 函数返回：mov rsp,rbp; pop rbp; ret
wvoid nyEpi(){ pbin(0x48); pbin(0x89); pbin(0xEC); pbin(0x5D); pbin(0xC3); }
// 中断处理返回：mov rsp,rbp; pop rbp; 恢复全部 caller-saved 寄存器; iretq
wvoid nyEpiIntr(){
    pbin(0x48); pbin(0x89); pbin(0xEC);   // mov rsp,rbp
    pbin(0x5D);                            // pop rbp
    pbin(0x41); pbin(0x5B);                // pop r11
    pbin(0x41); pbin(0x5A);                // pop r10
    pbin(0x41); pbin(0x59);                // pop r9
    pbin(0x41); pbin(0x58);                // pop r8
    pbin(0x5F);                            // pop rdi
    pbin(0x5E);                            // pop rsi
    pbin(0x5A);                            // pop rdx
    pbin(0x59);                            // pop rcx
    pbin(0x58);                            // pop rax
    pbin(0x48); pbin(0xCF);                // iretq
}
// 带错误码异常返回：与 nyEpiIntr 相同，但 iretq 前 add rsp,8 跳过错误码。
wvoid nyEpiIntrErr(){
    pbin(0x48); pbin(0x89); pbin(0xEC);   // mov rsp,rbp
    pbin(0x5D);                            // pop rbp
    pbin(0x41); pbin(0x5B);                // pop r11
    pbin(0x41); pbin(0x5A);                // pop r10
    pbin(0x41); pbin(0x59);                // pop r9
    pbin(0x41); pbin(0x58);                // pop r8
    pbin(0x5F);                            // pop rdi
    pbin(0x5E);                            // pop rsi
    pbin(0x5A);                            // pop rdx
    pbin(0x59);                            // pop rcx
    pbin(0x58);                            // pop rax
    pbin(0x48); pbin(0x83); pbin(0xC4); pbin(0x08);   // add rsp,8（跳过错误码）
    pbin(0x48); pbin(0xCF);                // iretq
}
// 中断处理序言：保存全部 caller-saved 寄存器（对称于 nyEpiIntr）
wvoid nyProIntr(){
    pbin(0x50);                            // push rax
    pbin(0x51);                            // push rcx
    pbin(0x52);                            // push rdx
    pbin(0x56);                            // push rsi
    pbin(0x57);                            // push rdi
    pbin(0x41); pbin(0x50);                // push r8
    pbin(0x41); pbin(0x51);                // push r9
    pbin(0x41); pbin(0x52);                // push r10
    pbin(0x41); pbin(0x53);                // push r11
}

// ---- 二元运算（RDX=左，RAX=右）----
wvoid nBinop(w32 x) {
    if (x == 30) { pbin(0x48); pbin(0x0F); pbin(0xAF); pbin(0xC2); }   // imul rax,rdx
    else if (x == 31) { pbin(0x48); pbin(0x01); pbin(0xD0); }          // add rax,rdx
    else if (x == 32) {                                               // 左-右
        pbin(0x48); pbin(0xF7); pbin(0xD8);                          // neg rax
        pbin(0x48); pbin(0x01); pbin(0xD0);                          // add rax,rdx
    }
    else if (x == 34 || x == 35) {                                    // 左/右
        pbin(0x48); pbin(0x89); pbin(0xC1);                          // rcx=rax(右)
        pbin(0x48); pbin(0x89); pbin(0xD0);                          // rax=左
        pbin(0x48); pbin(0x99);                                      // cqo
        pbin(0x48); pbin(0xF7); pbin(0xF9);                          // idiv rcx
        if (x == 35) { pbin(0x48); pbin(0x89); pbin(0xD0); }         // rax=rdx(余数)
    }
    else if (x == 29) { pbin(0x48); pbin(0x21); pbin(0xD0); }          // and rax,rdx
    else if (x == 48) { pbin(0x48); pbin(0x09); pbin(0xD0); }          // or  rax,rdx
    else if (x == 50) { pbin(0x48); pbin(0x31); pbin(0xD0); }          // xor rax,rdx
    else if (x == 46 || x == 49) {                                    // << 或 >>
        pbin(0x48); pbin(0x89); pbin(0xC1); pbin(0x48); pbin(0x89); pbin(0xD0); // rcx=右; rax=左
        if (x == 46) { pbin(0x48); pbin(0xD3); pbin(0xE0); }          // shl rax,cl
        else { pbin(0x48); pbin(0xD3); pbin(0xE8); }                  // shr rax,cl
    }
    else if (x == 43 || x == 44) {                                    // && 或 ||
        w32 L0 = newLbl(); w32 L1 = newLbl();
        // rdx=左, rax=右；结果 1/0
        if (x == 43) {                                            // &&
            pbin(0x48); pbin(0x85); pbin(0xD2); pbin(0x0F); pbin(0x84); // test rdx; je L0
            { w32 p=clen; p32(0); jmpPos[jmpCnt]=p; jmpTgt[jmpCnt]=L0; jmpCnt=jmpCnt+1; }
            pbin(0x48); pbin(0x85); pbin(0xC0); pbin(0x0F); pbin(0x84); // test rax; je L0
            { w32 p=clen; p32(0); jmpPos[jmpCnt]=p; jmpTgt[jmpCnt]=L0; jmpCnt=jmpCnt+1; }
        } else {                                                  // ||
            pbin(0x48); pbin(0x85); pbin(0xD2); pbin(0x0F); pbin(0x85); // test rdx; jne L1
            { w32 p=clen; p32(0); jmpPos[jmpCnt]=p; jmpTgt[jmpCnt]=L1; jmpCnt=jmpCnt+1; }
            pbin(0x48); pbin(0x85); pbin(0xC0); pbin(0x0F); pbin(0x84); // test rax; je L0
            { w32 p=clen; p32(0); jmpPos[jmpCnt]=p; jmpTgt[jmpCnt]=L0; jmpCnt=jmpCnt+1; }
        }
        pbin(0x48); pbin(0xC7); pbin(0xC0); p32(1);              // mov rax,1
        pbin(0xE9); { w32 r=clen; p32(0); jmpPos[jmpCnt]=r; jmpTgt[jmpCnt]=L1; jmpCnt=jmpCnt+1; } // jmp L1
        labSet(L0); pbin(0x48); pbin(0x31); pbin(0xC0);          // 假: xor rax,rax
        labSet(L1);
    }
    else if (x >= 37 && x <= 42) {                                    // 比较
        pbin(0x48); pbin(0x39); pbin(0xC2);                          // cmp rdx,rax (左-右)
        if (x == 37) { pbin(0x0F); pbin(0x94); pbin(0xC0); }         // sete
        else if (x == 38) { pbin(0x0F); pbin(0x95); pbin(0xC0); }    // setne
        else if (x == 39) { pbin(0x0F); pbin(0x92); pbin(0xC0); }    // setb(<)
        else if (x == 40) { pbin(0x0F); pbin(0x97); pbin(0xC0); }    // seta(>)
        else if (x == 41) { pbin(0x0F); pbin(0x96); pbin(0xC0); }    // setbe(<=)
        else { pbin(0x0F); pbin(0x93); pbin(0xC0); }                  // setae(>=)
        pbin(0x0F); pbin(0xB6); pbin(0xC0);                          // movzx eax,al
    }
    else { xorRAX(); }
}

// ---- 数组/地址辅助（原生后端）----
// 名字（全局/局部）下标访问的元素宽度（字节）
w32 nameElemW(w32 s, w32 ln) {
    w32 g = globFind(s, ln);
    if (g != 0) {
        if (nType[g] == 9) return 1;      // wstring -> char
        return globWidth(g);
    }
    w32 i = symIdx(s, ln);
    if (i < symc) return symW[i];
    return 8;
}
// 名字（全局/局部）的“基地址”加载到 rax：数组 -> lea 地址；标量/指针 -> mov 值
wvoid nBaseAddr(w32 s, w32 ln) {
    w32 g = globFind(s, ln);
    if (g != 0) {
        if (nC[g] == 1) {
            pbin(0x48); pbin(0x8D); pbin(0x05);   // lea rax,[rip+disp]
            globFixPos[globFixCnt] = clen; p32(0); globFixG[globFixCnt] = g; globFixCnt = globFixCnt + 1;
        } else if (globWidth(g) >= 4) {
            pbin(0x48); pbin(0x8B); pbin(0x05);   // mov rax,[rip+disp]
            globFixPos[globFixCnt] = clen; p32(0); globFixG[globFixCnt] = g; globFixCnt = globFixCnt + 1;
        } else {
            pbin(0x48); pbin(0x0F); pbin(0xB6); pbin(0x05); // movzx rax,byte[rip+disp]
            globFixPos[globFixCnt] = clen; p32(0); globFixG[globFixCnt] = g; globFixCnt = globFixCnt + 1;
        }
    } else {
        w32 i = symIdx(s, ln);
        if (i < symc && symArr[i] == 1) {
            pbin(0x48); pbin(0x8D); pbin(0x85); pdisp(symOff[i]);   // lea rax,[rbp-d]
        } else {
            lRaxM(symFind(s, ln));                                // mov rax,[rbp-d]
        }
    }
}
// 节点 e 的“叶子元素”字节宽度：数组节点取元素宽度；标量/指针取类型宽度
w32 nodeLeafW(w32 e) {
    if (e == 0) return 8;
    w32 k = nkind[e];
    if (k == 3) {
        w32 g = globFind(nStart[e], nLen[e]);
        if (g != 0) return globWidth(g);
        w32 i = symIdx(nStart[e], nLen[e]);
        if (i < symc) return symW[i];
        return 8;
    }
    if (k == 9 || k == 7) return nodeLeafW(nA[e]);
    return 8;
}
// 节点 e 作为外层数组时，第一维下标的字节步长
w32 nodeStride(w32 e) {
    if (e == 0) return 8;
    w32 k = nkind[e];
    if (k == 3) {
        w32 g = globFind(nStart[e], nLen[e]);
        if (g != 0) return globStride[g];
        w32 i = symIdx(nStart[e], nLen[e]);
        if (i < symc) return symStride[i];
        return 8;
    }
    if (k == 9) return nodeLeafW(e);
    if (k == 7) return nodeLeafW(e);
    return nodeLeafW(e);
}
// 数组下标节点 e 的地址计算：rax = base + index*stride
// 若 arr 本身也是下标节点（多维），先递归求出其地址，再加 index*stride
wvoid nIdxAddr(w32 e) {
    w32 arr = nA[e];
    w32 idx = nB[e];
    w32 st = nodeStride(arr);
    if (nkind[arr] == 9) {
        nIdxAddr(arr);                     // rax = &(外层下标结果)
    } else {
        nBaseAddr(nStart[arr], nLen[arr]); // rax = base
    }
    pushRAX();                             // 保存 base
    nge(idx);                              // rax = index
    mulRAXimm(st);                         // rax = index*stride
    popRDX();                              // rdx = base
    pbin(0x48); pbin(0x01); pbin(0xD0);    // add rax,rdx
}

// ---- 表达式 -> RAX ----
wvoid nge(w32 e) {
    if (e == 0) { xorRAX(); return; }
    w32 k = nkind[e];
    if (k == 1) { emovRAXimm(nVal[e]); }
    else if (k == 2) {
        // 字符串字面量 -> RAX = 指向 strpool 拷贝的地址（lea rax,[rip+disp]）
        pbin(0x48); pbin(0x8D); pbin(0x05);   // lea rax,[rip+disp]
        strFix[strCnt] = clen; p32(0);
        strOff[strCnt] = nStr[e]; strLen[strCnt] = nLen[e];
        strCnt = strCnt + 1;
    }
    else if (k == 3) {
        w32 g = globFind(nStart[e], nLen[e]);
        if (g != 0 && nC[g] == 1) {
            nBaseAddr(nStart[e], nLen[e]);              // 全局数组裸引用 -> 地址
        } else if (g != 0 && globWidth(g) >= 4) {
            pbin(0x48); pbin(0x8B); pbin(0x05);          // mov rax,[rip+disp]
            globFixPos[globFixCnt] = clen; p32(0); globFixG[globFixCnt] = g; globFixCnt = globFixCnt + 1;
        } else if (g != 0) { pbin(0x48); pbin(0x0F); pbin(0xB6); pbin(0x05);  // movzx rax,byte[rip+disp]
            globFixPos[globFixCnt] = clen; p32(0); globFixG[globFixCnt] = g; globFixCnt = globFixCnt + 1;
        } else {
            w32 i = symIdx(nStart[e], nLen[e]);
            if (i < symc && symArr[i] == 1) nBaseAddr(nStart[e], nLen[e]);
            else { w32 d = symFind(nStart[e], nLen[e]); lRaxM(d); }
        }
    }
    else if (k == 4) { nge(nA[e]); pushRAX(); nge(nB[e]); popRDX(); nBinop(nC[e]); }
    else if (k == 5) {
        nge(nA[e]);
        if (nC[e] == 32) { pbin(0x48); pbin(0xF7); pbin(0xD8); }   // neg rax
        else if (nC[e] == 51) { pbin(0x48); pbin(0xF7); pbin(0xD0); } // not rax
        else { testRAX(); pbin(0x0F); pbin(0x94); pbin(0xC0); pbin(0x0F); pbin(0xB6); pbin(0xC0); } // !a
    }
    else if (k == 12) {
        // &expr：取地址到 rax；&arr[i] 直接计算下标地址
        w32 op = nA[e];
        if (op != 0 && nkind[op] == 9) {
            nIdxAddr(op);
        } else {
            w32 fnn = fnNodeIfName(nStart[op], nLen[op]);
            w32 g = globFind(nStart[op], nLen[op]);
            if (fnn != 0) {
                pbin(0x48); pbin(0x8D); pbin(0x05);   // lea rax,[rip+disp] 取函数地址
                funPos[funCnt] = clen; p32(0); funTgt[funCnt] = fnn; funCnt = funCnt + 1;
            } else if (g != 0) {
                pbin(0x48); pbin(0x8D); pbin(0x05);   // lea rax,[rip+disp] 取全局地址
                globFixPos[globFixCnt] = clen; p32(0); globFixG[globFixCnt] = g; globFixCnt = globFixCnt + 1;
            } else {
                w32 d = symFind(nStart[op], nLen[op]);
                pbin(0x48); pbin(0x8D); pbin(0x85); pdisp(d);  // lea rax,[rbp-d]
            }
        }
    }
    else if (k == 7) {
        if (nA[e] != 0 && nkind[nA[e]] == 9) {
            // arr[i] = value：先算值保存，再算地址，最后 [addr]=value
            w32 aw = nodeLeafW(nA[e]);
            nge(nB[e]);            // value -> rax
            pushRAX();             // 保存 value
            nIdxAddr(nA[e]);       // rax = &arr[i]
            mRcxRax();             // rcx = addr
            popRDX();              // rdx = value
            stMemRCX(aw * 8);      // [rcx] = value
        } else {
            nge(nB[e]);
            w32 g = globFind(nStart[nA[e]], nLen[nA[e]]);
            if (g != 0) { pbin(0x48); pbin(0x89); pbin(0x05);   // mov [rip+disp],rax
                globFixPos[globFixCnt] = clen; p32(0); globFixG[globFixCnt] = g; globFixCnt = globFixCnt + 1;
            } else { w32 d = symFind(nStart[nA[e]], nLen[nA[e]]); sM_Rax(d); }
        }
    }
    else if (k == 8) { nge(nA[e]); }
    else if (k == 9) {
        // arr[i] 读：rax = *(base + i*elemW)
        w32 aw = nodeLeafW(nA[e]);
        nIdxAddr(e);               // rax = &arr[i]
        mRcxRax();                 // rcx = addr
        ldMemRCX(aw * 8);          // rax = [rcx]
    }
    else if (k == 6) {
        w32 tn = fnNodeIfName(nStart[e], nLen[e]);
        w32 pr = isPrintn(nStart[e], nLen[e]);
        w32 mw = isMem(nStart[e], nLen[e]);
        w32 io = isIO(nStart[e], nLen[e]);
        w32 a0 = nB[e];
        w32 as = isAsm(nStart[e], nLen[e]);
        if (as != 0) {
            // asm("...")：内联汇编，发射 string 字面量字节
            if (a0 != 0 && nkind[a0] == 2) emitAsmBytes(nStr[a0], nLen[a0]);
            else emitAsmBytes(0, 0);
        } else if (isName(nStart[e], nLen[e], "wos_sys")) {
            // wos_sys(nr, a0, a1, a2)：设寄存器并触发 int 0x80，结果返 rax。
            // rax=nr, rcx=a0, rdx=a1, rsi=a2。求值会破坏 rcx/rdx，故用栈逐项保护。
            w32 a1n = 0; if (a0 != 0) a1n = nNext[a0];
            w32 a2n = 0; if (a1n != 0) a2n = nNext[a1n];
            w32 a3n = 0; if (a2n != 0) a3n = nNext[a2n];
            if (a0 != 0) { nge(a0); } else xorRAX();   // nr -> rax
            pbin(0x50);                                // push rax
            if (a1n != 0) { nge(a1n); } else xorRAX(); // a0 -> rax
            mRcxRax();                                 // rcx = a0
            pbin(0x51);                                // push rcx
            if (a2n != 0) { nge(a2n); } else xorRAX(); // a1 -> rax
            mRdxRax();                                 // rdx = a1
            pbin(0x52);                                // push rdx
            if (a3n != 0) { nge(a3n); } else xorRAX(); // a2 -> rax
            pbin(0x48); pbin(0x89); pbin(0xC6);        // mov rsi,rax
            pbin(0x5A);                                // pop rdx
            pbin(0x59);                                // pop rcx
            pbin(0x58);                                // pop rax
            pbin(0xCD); pbin(0x80);                    // int 0x80
        } else if (mw != 0) {
            // mem8/16/32/64：mem*(addr) 读；mem*(addr,val) 写
            if (nNext[nB[e]] != 0) {
                nge(nNext[nB[e]]);                    // val -> rax
                pushRAX();                             // 保存 val，防止求值 addr 破坏 rcx/rdx
                nge(nB[e]);                            // addr -> rax
                mRcxRax();                             // rcx = addr
                popRDX();                              // rdx = val
                stMemRCX(mw);                          // [rcx] = val
            } else {
                nge(nB[e]); mRcxRax(); ldMemRCX(mw);   // addr -> rcx; rax = [rcx]
            }
        } else if (io != 0) {
            // I/O 端口：inb/inw/inl(port) 读（结果 rax）；outb/outw/outl(port,val) 写
            if (a0 != 0 && nNext[a0] != 0) {
                nge(nNext[a0]);                       // out：val -> rax
                pushRAX();                             // 保存 val，防止求值 port 破坏 rdx
                nge(a0);                               // port -> rax
                mRdxRax();                             // rdx = port
                pbin(0x58);                            // pop rax (val)
                emitIO(io);
            } else {
                nge(a0); mRdxRax();                    // port -> rdx
                emitIO(io);
            }
        } else if (pr != 0) {
            // 内建打印：bputs(s:rcx, nl:rdx)。参数0=字符串，pr==2 追加换行。
            w32 a = nB[e];
            if (a != 0) { nge(a); mRcxRax(); } else xorRAX();
            if (pr == 2) { pbin(0x48); pbin(0xC7); pbin(0xC2); p32(1); } // mov rdx,1
            else { pbin(0x48); pbin(0x31); pbin(0xD2); }                // xor rdx,rdx
            pbin(0x48); pbin(0x83); pbin(0xEC); pbin(0x20);            // sub rsp,0x20
            pbin(0xE8); w32 bp = clen; p32(0);                         // call bputs
            rel32(bp, bputsAddr, bp + 4);
            pbin(0x48); pbin(0x83); pbin(0xC4); pbin(0x20);            // add rsp,0x20
        } else if (isName(nStart[e], nLen[e], "lidt")) {
            // lidt()：把 [limit,base] 伪描述符压栈后装载默认 IDT（RIP-rel，位置无关）
            pbin(0x48); pbin(0x8D); pbin(0x05); idtFixPos[idtFixCnt] = clen; p32(0); idtFixCnt = idtFixCnt + 1;
            pbin(0x48); pbin(0x83); pbin(0xEC); pbin(0x0A);   // sub rsp,10
            pbin(0x66); pbin(0xC7); pbin(0x04); pbin(0x24); pbin(0xFF); pbin(0x0F); // mov word [rsp],0xFFF
            pbin(0x48); pbin(0x89); pbin(0x44); pbin(0x24); pbin(0x02); // mov [rsp+2],rax
            pbin(0x0F); pbin(0x01); pbin(0x1C); pbin(0x24);   // lidt [rsp]
            pbin(0x48); pbin(0x83); pbin(0xC4); pbin(0x0A);   // add rsp,10
        } else if (isName(nStart[e], nLen[e], "lgdt")) {
            // lgdt(addr)：加载 [addr] 处 10 字节伪描述符（limit:2 + base:8）
            nge(a0);                          // addr -> rax
            pbin(0x0F); pbin(0x01); pbin(0x10);   // lgdt [rax]
        } else if (isName(nStart[e], nLen[e], "isr")) {
            // isr(fn, vector)：填默认 IDT 第 vector 项为中断门（fn 地址+0x08 selector+0x8E）
            w32 f = 0; if (a0 != 0) f = fnNodeIfName(nStart[a0], nLen[a0]);
            w32 v = 0; if (a0 != 0 && nNext[a0] != 0 && nkind[nNext[a0]] == 1) v = nVal[nNext[a0]];
            pbin(0x48); pbin(0x8D); pbin(0x05); funPos[funCnt] = clen; p32(0); funTgt[funCnt] = f; funCnt = funCnt + 1;
            pbin(0x48); pbin(0xC7); pbin(0xC1); p32(v * 16);   // mov rcx, vec*16
            pbin(0x48); pbin(0x8D); pbin(0x15); idtFixPos[idtFixCnt] = clen; p32(0); idtFixCnt = idtFixCnt + 1;
            pbin(0x48); pbin(0x01); pbin(0xD1);              // add rcx,rdx
            pbin(0x66); pbin(0x89); pbin(0x01);              // mov [rcx],ax  (off lo)
            pbin(0x66); pbin(0xC7); pbin(0x41); pbin(0x02); pbin(0x08); pbin(0x00); // mov word [rcx+2],0x08
            pbin(0x66); pbin(0xC7); pbin(0x41); pbin(0x04); pbin(0x00); pbin(0x8E); // mov word [rcx+4],0x8E00 (IST=0 + attr 0x8E)
            pbin(0x48); pbin(0xC1); pbin(0xE8); pbin(0x10);  // shr rax,16
            pbin(0x66); pbin(0x89); pbin(0x41); pbin(0x06);  // mov [rcx+6],ax (off mid)
            pbin(0x48); pbin(0xC1); pbin(0xE8); pbin(0x10);  // shr rax,16
            pbin(0x89); pbin(0x41); pbin(0x08);              // mov [rcx+8],eax (off hi)
        } else if (isName(nStart[e], nLen[e], "swap_ctx")) {
            // swap_ctx(old,new)：把当前现场保存到 *old，再从 *new 恢复并切换。
            // Context 固定布局：r15 r14 r13 r12 rbx rbp rsi rdi rip rsp（各 8 字节，共 80）
            // rip 存“恢复点”地址（jmp rax 之后的下一条指令），rsp 存切换瞬间的栈指针。
            nge(a0);                   // old -> rax
            pbin(0x50);                // push rax (old)
            if (nNext[a0] != 0) nge(nNext[a0]); else xorRAX();
            pbin(0x59);                // pop rcx  (rcx=old)
            mRdxRax();                 // rdx=new
            // ---- 保存当前现场到 [rcx] ----
            pbin(0x4C); pbin(0x89); pbin(0x39);              // mov [rcx+0],r15
            pbin(0x4C); pbin(0x89); pbin(0x71); pbin(0x08);  // mov [rcx+8],r14
            pbin(0x4C); pbin(0x89); pbin(0x69); pbin(0x10);  // mov [rcx+16],r13
            pbin(0x4C); pbin(0x89); pbin(0x61); pbin(0x18);  // mov [rcx+24],r12
            pbin(0x48); pbin(0x89); pbin(0x59); pbin(0x20);  // mov [rcx+32],rbx
            pbin(0x48); pbin(0x89); pbin(0x69); pbin(0x28);  // mov [rcx+40],rbp
            pbin(0x48); pbin(0x89); pbin(0x71); pbin(0x30);  // mov [rcx+48],rsi
            pbin(0x48); pbin(0x89); pbin(0x79); pbin(0x38);  // mov [rcx+56],rdi
            pbin(0x48); pbin(0x8D); pbin(0x05);              // lea rax,[rip+disp32] 恢复点
            swFixPos[swFixCnt] = clen; p32(0);
            pbin(0x48); pbin(0x89); pbin(0x41); pbin(0x40);  // mov [rcx+64],rax  (rip)
            pbin(0x48); pbin(0x89); pbin(0x61); pbin(0x48);  // mov [rcx+72],rsp  (rsp)
            // ---- 从 [rdx] 装载目标现场 ----
            pbin(0x4C); pbin(0x8B); pbin(0x3A);              // mov r15,[rdx+0]
            pbin(0x4C); pbin(0x8B); pbin(0x72); pbin(0x08);  // mov r14,[rdx+8]
            pbin(0x4C); pbin(0x8B); pbin(0x6A); pbin(0x10);  // mov r13,[rdx+16]
            pbin(0x4C); pbin(0x8B); pbin(0x62); pbin(0x18);  // mov r12,[rdx+24]
            pbin(0x48); pbin(0x8B); pbin(0x5A); pbin(0x20);  // mov rbx,[rdx+32]
            pbin(0x48); pbin(0x8B); pbin(0x6A); pbin(0x28);  // mov rbp,[rdx+40]
            pbin(0x48); pbin(0x8B); pbin(0x72); pbin(0x30);  // mov rsi,[rdx+48]
            pbin(0x48); pbin(0x8B); pbin(0x7A); pbin(0x38);  // mov rdi,[rdx+56]
            pbin(0x48); pbin(0x8B); pbin(0x62); pbin(0x48);  // mov rsp,[rdx+72]
            pbin(0x48); pbin(0x8B); pbin(0x42); pbin(0x40);  // mov rax,[rdx+64]
            pbin(0xFF); pbin(0xE0);                          // jmp rax
            swFixTgt[swFixCnt] = clen; swFixCnt = swFixCnt + 1;
        } else if (isName(nStart[e], nLen[e], "load_cr3")) {
            // load_cr3(addr)：mov rax,addr; mov cr3,rax（切换页表根目录）
            nge(a0);
            pbin(0x0F); pbin(0x22); pbin(0xD8);              // mov cr3,rax
        } else if (isName(nStart[e], nLen[e], "read_cr2")) {
            // read_cr2()：mov rax,cr2（返回最近一次页错误的线性地址）
            pbin(0x0F); pbin(0x20); pbin(0xD0);              // mov rax,cr2
        } else if (isName(nStart[e], nLen[e], "read_cr3")) {
            // read_cr3()：mov rax,cr3（返回当前页表根目录）
            pbin(0x0F); pbin(0x20); pbin(0xD8);              // mov rax,cr3
        } else if (isName(nStart[e], nLen[e], "invlpg")) {
            // invlpg(addr)：mov rax,addr; invlpg [rax]（刷新单页 TLB 条目）
            nge(a0);
            pbin(0x0F); pbin(0x01); pbin(0x38);              // invlpg [rax]
        } else if (isName(nStart[e], nLen[e], "isr3")) {
            // isr3(fn, vector)：填默认 IDT 第 vector 项为 DPL=3 中断门（用户态可 int 触发）
            w32 f = 0; if (a0 != 0) f = fnNodeIfName(nStart[a0], nLen[a0]);
            w32 v = 0; if (a0 != 0 && nNext[a0] != 0 && nkind[nNext[a0]] == 1) v = nVal[nNext[a0]];
            pbin(0x48); pbin(0x8D); pbin(0x05); funPos[funCnt] = clen; p32(0); funTgt[funCnt] = f; funCnt = funCnt + 1;
            pbin(0x48); pbin(0xC7); pbin(0xC1); p32(v * 16);   // mov rcx, vec*16
            pbin(0x48); pbin(0x8D); pbin(0x15); idtFixPos[idtFixCnt] = clen; p32(0); idtFixCnt = idtFixCnt + 1;
            pbin(0x48); pbin(0x01); pbin(0xD1);              // add rcx,rdx
            pbin(0x66); pbin(0x89); pbin(0x01);              // mov [rcx],ax  (off lo)
            pbin(0x66); pbin(0xC7); pbin(0x41); pbin(0x02); pbin(0x08); pbin(0x00); // mov word [rcx+2],0x08
            pbin(0x66); pbin(0xC7); pbin(0x41); pbin(0x04); pbin(0x00); pbin(0xEE); // mov word [rcx+4],0xEE00 (IST=0 + attr 0xEE DPL=3)
            pbin(0x48); pbin(0xC1); pbin(0xE8); pbin(0x10);  // shr rax,16
            pbin(0x66); pbin(0x89); pbin(0x41); pbin(0x06);  // mov [rcx+6],ax (off mid)
            pbin(0x48); pbin(0xC1); pbin(0xE8); pbin(0x10);  // shr rax,16
            pbin(0x89); pbin(0x41); pbin(0x08);              // mov [rcx+8],eax (off hi)
        } else if (isName(nStart[e], nLen[e], "ltr")) {
            // ltr(sel)：加载任务寄存器（TSS 段选择子）
            nge(a0);                            // sel -> rax
            pbin(0x66); pbin(0x89); pbin(0xC3); // mov bx, ax
            pbin(0x0F); pbin(0x00); pbin(0xDB); // ltr bx
        } else if (isName(nStart[e], nLen[e], "enter_user")) {
            // enter_user(rip, rsp)：构造 iretq 栈帧并切换到 ring3。
            // GDT 布局：0x08 内核代码, 0x10 内核数据, 0x18 用户代码(DPL3), 0x20 用户数据(DPL3)。
            // 故用户 CS=0x18|3=0x1B，用户 SS=0x20|3=0x23。
            nge(a0);                            // rip -> rax
            mRcxRax();                          // rcx = rip
            if (nNext[a0] != 0) { nge(nNext[a0]); } else xorRAX();
            mRdxRax();                          // rdx = rsp
            pbin(0x6A); pbin(0x23);             // push 0x23 (user SS, RPL3)
            pbin(0x52);                         // push rdx (user RSP)
            pbin(0x9C);                         // pushfq (RFLAGS, IF 已开启)
            pbin(0x6A); pbin(0x1B);             // push 0x1B (user CS, RPL3)
            pbin(0x51);                         // push rcx (user RIP)
            pbin(0x48); pbin(0xCF);             // iretq
        } else if (isName(nStart[e], nLen[e], "iretq_from")) {
            // iretq_from(frame_base)：rsp = frame_base，恢复 caller-saved 寄存器并 iretq。
            // 与 @interrupt 的 nyEpiIntr 对称，供进程切换装载目标现场。
            nge(a0);                            // frame_base -> rax
            pbin(0x48); pbin(0x89); pbin(0xC4); // mov rsp, rax
            pbin(0x5D);                         // pop rbp
            pbin(0x41); pbin(0x5B);             // pop r11
            pbin(0x41); pbin(0x5A);             // pop r10
            pbin(0x41); pbin(0x59);             // pop r9
            pbin(0x41); pbin(0x58);             // pop r8
            pbin(0x5F);                         // pop rdi
            pbin(0x5E);                         // pop rsi
            pbin(0x5A);                         // pop rdx
            pbin(0x59);                         // pop rcx
            pbin(0x58);                         // pop rax
            pbin(0x48); pbin(0xCF);             // iretq
        } else if (isName(nStart[e], nLen[e], "saved_reg")) {
            // saved_reg(n)：读 @interrupt 栈帧中“已保存的第 n 个 caller-saved 寄存器”。
            // nyProIntr 的 push 顺序：rax,rcx,rdx,rsi,rdi,r8,r9,r10,r11；其后 push rbp。
            // 故 rbp 之上依次为：
            //   [rbp+8]=r11 [rbp+16]=r10 [rbp+24]=r9 [rbp+32]=r8 [rbp+40]=rdi
            //   [rbp+48]=rsi [rbp+56]=rdx [rbp+64]=rcx [rbp+72]=rax
            // n=0..8 依次对应 rax,rcx,rdx,rsi,rdi,r8,r9,r10,r11（off=72-8n）。
            // CPU 在权限级切换时压入的返回帧位于更上方：
            //   [rbp+80]=rip [rbp+88]=cs [rbp+96]=rflags [rbp+104]=rsp [rbp+112]=ss
            // n=9..13 依次对应 rip,cs,rflags,rsp,ss（off=8n+8），供信号投递采集上下文。
            w32 v = 0; if (a0 != 0 && nkind[a0] == 1) v = nVal[a0];
            w32 off = 0;
            if (v <= 8) { off = 72 - v * 8; }
            else { off = 8 * v + 8; }
            pbin(0x48); pbin(0x8B); pbin(0x45); pbin(off & 0xFF);   // mov rax,[rbp+off]
        } else if (isName(nStart[e], nLen[e], "iretq_ret")) {
            // iretq_ret(v)：把 v 写回 @interrupt 栈帧里“已保存的 rax”槽（[rbp+72]），
            // 使随后 nyEpiIntr 恢复 rax 后 iretq，作为系统调用的返回值。
            nge(a0);
            pbin(0x48); pbin(0x89); pbin(0x45); pbin(0x48);          // mov [rbp+72],rax
        } else if (tn != 0) {
            w32 a = nB[e]; w32 ai = 0;
            while (a != 0) {
                nge(a);
                pushRAX();                                  // 压栈保护实参值，避免后续求值破坏 rcx/rdx
                a = nNext[a]; ai = ai + 1;
            }
            if (ai >= 4) { pbin(0x41); pbin(0x59); }        // pop r9
            if (ai >= 3) { pbin(0x41); pbin(0x58); }        // pop r8
            if (ai >= 2) popRDX();                          // pop rdx
            if (ai >= 1) { pbin(0x59); }                    // pop rcx
            pbin(0x48); pbin(0x83); pbin(0xEC); pbin(0x20);   // sub rsp,0x20
            pbin(0xE8); callPos[callCnt] = clen; p32(0); callTgt[callCnt] = tn; callCnt = callCnt + 1;
            pbin(0x48); pbin(0x83); pbin(0xC4); pbin(0x20);   // add rsp,0x20
        } else { xorRAX(); }
    }
    else if (k == 13) {
        // 三目运算符 cond ? t : f
        w32 L0 = newLbl(); w32 L1 = newLbl();
        nge(nA[e]);                    // rax = cond
        testRAX();
        pbin(0x0F); pbin(0x84); { w32 p=clen; p32(0); jmpPos[jmpCnt]=p; jmpTgt[jmpCnt]=L0; jmpCnt=jmpCnt+1; } // je L0
        nge(nB[e]);                    // rax = t
        pbin(0xE9); { w32 p=clen; p32(0); jmpPos[jmpCnt]=p; jmpTgt[jmpCnt]=L1; jmpCnt=jmpCnt+1; } // jmp L1
        labSet(L0);
        nge(nC[e]);                    // rax = f
        labSet(L1);
    }
    else { xorRAX(); }
}

// ---- 语句 ----
wvoid ngs(w32 s) {
    if (s == 0) return;
    w32 k = nkind[s];
    if (k == 106) {                       // Block
        w32 st = nA[s];
        while (st != 0) { ngs(st); st = nNext[st]; }
    }
    else if (k == 100) { nge(nA[s]); }    // ExprStmt
    else if (k == 101) {                  // var decl
        w32 cnt = 1;
        if (nC[s] == 1 && nVal[s] > 1) cnt = nVal[s];
        w32 d = symAdd(nStart[s], nLen[s], nType[s], nC[s], cnt);
        if (nA[s] != 0) {
            if (nkind[nA[s]] == 15) {
                // 局部数组初始化列表：逐元素写入 [rbp - (d - i*w)]
                w32 w = elemWOfType(nType[s]);
                w32 it = nA[nA[s]]; w32 k = 0;
                while (it != 0) {
                    nge(it);
                    sM_RaxW(d - k * w, w);
                    it = nNext[it]; k = k + 1;
                }
            } else {
                nge(nA[s]); sM_Rax(d);
            }
        }
    }
    else if (k == 102) { nge(nA[s]); if (gCurIntr == 2) nyEpiIntrErr(); else if (gCurIntr != 0) nyEpiIntr(); else nyEpi(); }   // return
    else if (k == 103) {                  // if
        nge(nA[s]); testRAX();
        w32 lel = newLbl(); w32 lend = newLbl();
        jcc(1, lel);                      // je else
        ngs(nB[s]); jcc(0, lend);
        labSet(lel);
        if (nC[s] != 0) ngs(nC[s]);
        labSet(lend);
    }
    else if (k == 104) {                  // while
        w32 l1 = newLbl(); w32 l2 = newLbl();
        loopBrk[loopDepth] = l2;
        loopCont[loopDepth] = l1;
        loopDepth = loopDepth + 1;
        labSet(l1);
        nge(nA[s]); testRAX(); jcc(1, l2);
        ngs(nB[s]); jcc(0, l1);
        labSet(l2);
        loopDepth = loopDepth - 1;
    }
    else if (k == 107) {                  // break
        if (loopDepth > 0) jcc(0, loopBrk[loopDepth - 1]);
    }
    else if (k == 108) {                  // continue
        if (loopDepth > 0) jcc(0, loopCont[loopDepth - 1]);
    }
}

// ---- label 管理 ----
w32 newLbl() { gLabel = gLabel + 1; return gLabel; }
wvoid labSet(w32 id) { labPos[id] = clen; }
wvoid jcc(w32 op, w32 id) {
    if (op == 0) { pbin(0xE9); }                          // jmp rel32
    else { pbin(0x0F); if (op == 1) pbin(0x84); else pbin(0x85); } // je/jne rel32
    jmpPos[jmpCnt] = clen; p32(0); jmpTgt[jmpCnt] = id; jmpCnt = jmpCnt + 1;
}

// ---- 局部变量/入参 计数 ----
w32 countLcl(w32 s) {
    if (s == 0) return 0;
    w32 k = nkind[s];
    if (k == 101) return 1;
    if (k == 102) { if (nA[s] != 0) return countLcl(nA[s]); return 0; }
    if (k == 103) { w32 c = countLcl(nB[s]); if (nC[s] != 0) c = c + countLcl(nC[s]); return c; }
    if (k == 104) return countLcl(nB[s]);
    if (k == 106) { w32 t = nA[s]; w32 c = 0; while (t != 0) { c = c + countLcl(t); t = nNext[t]; } return c; }
    return 0;
}
// 递归统计语句树中所有局部变量声明的字节占用（含数组）
w32 lclBytes(w32 s) {
    if (s == 0) return 0;
    w32 k = nkind[s];
    if (k == 101) {
        w32 cnt = 1;
        if (nC[s] == 1 && nVal[s] > 1) cnt = nVal[s];
        return varSize(nType[s], nC[s], cnt);
    }
    if (k == 102) { if (nA[s] != 0) return lclBytes(nA[s]); return 0; }
    if (k == 103) { w32 c = lclBytes(nB[s]); if (nC[s] != 0) c = c + lclBytes(nC[s]); return c; }
    if (k == 104) return lclBytes(nB[s]);
    if (k == 106) { w32 t = nA[s]; w32 c = 0; while (t != 0) { c = c + lclBytes(t); t = nNext[t]; } return c; }
    return 0;
}

// 类型编码 -> 下标元素宽度（字节）；wstring 视为 char（1 字节）
w32 elemWOfType(w32 ty) {
    if (ty == 1 || ty == 5 || ty == 9) return 1;
    if (ty == 2 || ty == 6) return 2;
    if (ty == 3 || ty == 7) return 4;
    return 8;
}
// ---- 符号表（当前函数作用域）----
w32 symIdx(w32 s, w32 ln) {
    w32 i = 0;
    while (i < symc) {
        if (symNameL[i] == ln) {
            w32 m = 1; w32 j = 0;
            while (j < ln) { if (srcbuf[symName1[i]+j] != srcbuf[s+j]) { m = 0; break; } j = j + 1; }
            if (m) return i;
        }
        i = i + 1;
    }
    return symc;
}
w32 symFind(w32 s, w32 ln) {
    w32 i = symIdx(s, ln);
    if (i < symc) return symOff[i];
    return 0;
}
// 单个符号的栈占用字节：标量 8；数组=元素数*宽度，向上取整到 8
w32 varSize(w32 ty, w32 arr, w32 cnt) {
    w32 w = elemWOfType(ty);
    w32 sz = w;
    if (arr == 1 && cnt > 1) sz = cnt * w;
    if (sz < 8) sz = 8;
    w32 a = sz % 8; if (a != 0) sz = sz - a + 8;
    return sz;
}
w32 symAdd(w32 s, w32 ln, w32 ty, w32 arr, w32 cnt) {
    symName1[symc] = s; symNameL[symc] = ln;
    w32 w = elemWOfType(ty);
    w32 sz = varSize(ty, arr, cnt);
    symSize[symc] = sz;
    symOff[symc] = symCur + sz;
    symW[symc] = w;
    symStride[symc] = w;
    symArr[symc] = arr;
    symCur = symCur + sz;
    symc = symc + 1;
    return symOff[symc - 1];
}
w32 fnNodeIfName(w32 s, w32 ln) {
    w32 f = funcsHead;
    while (f != 0) {
        if (nLen[f] == ln) {
            w32 m = 1; w32 i = 0;
            while (i < ln) { if (srcbuf[nStart[f]+i] != srcbuf[s+i]) { m = 0; break; } i = i + 1; }
            if (m) return f;
        }
        f = nNext[f];
    }
    return 0;
}
// 模块级全局查找：返回全局节点，未命中返回 0
w32 globFind(w32 s, w32 ln) {
    w32 g = globlsHead;
    while (g != 0) {
        if (nLen[g] == ln) {
            w32 m = 1; w32 i = 0;
            while (i < ln) { if (srcbuf[nStart[g]+i] != srcbuf[s+i]) { m = 0; break; } i = i + 1; }
            if (m) return g;
        }
        g = nNext[g];
    }
    return 0;
}
// 全局变量宽度（字节）：w8/uw8=1 w16/uw16=2 w32/uw32=4 其余 8
w32 globWidth(w32 g) {
    w32 t = nType[g];
    if (t == 1 || t == 5) return 1;
    if (t == 2 || t == 6) return 2;
    if (t == 3 || t == 7) return 4;
    return 8;
}
// 类型编码 -> 宽度（字节）
w32 typeW(w32 enc) {
    if (enc == 1 || enc == 5) return 1;
    if (enc == 2 || enc == 6) return 2;
    if (enc == 3 || enc == 7) return 4;
    if (enc == 4 || enc == 8 || enc == 9 || enc == 10) return 8;
    return 8;
}
// 查找 obj：按类型名返回 obj id，未命中返回 -1（用大值表示）
w32 findObj(w32 s, w32 ln) {
    w32 i = 0;
    while (i < objCnt) {
        if (objNameL[i] == ln) {
            w32 m = 1; w32 k = 0;
            while (k < ln) { if (srcbuf[objNameS[i]+k] != srcbuf[s+k]) { m = 0; break; } k = k + 1; }
            if (m) return i;
        }
        i = i + 1;
    }
    return 2147483647;   // 未命中大数
}
// obj 成员数内偏移（packed：紧贴）
w32 objFieldOf(w32 id, w32 fs, w32 fl) {
    w32 acc = 0; w32 j = 0;
    while (j < objMC[id]) {
        w32 mi = objBase[id] + j;
        if (objMemL[mi] == fl) {
            w32 m = 1; w32 k = 0;
            while (k < fl) { if (srcbuf[objMemS[mi]+k] != srcbuf[fs+k]) { m = 0; break; } k = k + 1; }
            if (m) return acc;
        }
        acc = acc + objMemSz[mi];
        j = j + 1;
    }
    return 2147483647;
}
// obj 总大小（packed 无对齐）
w32 objSize(w32 id) {
    w32 acc = 0; w32 j = 0;
    while (j < objMC[id]) { acc = acc + objMemSz[objBase[id] + j]; j = j + 1; }
    return acc;
}
// 解析 @packed obj Name { type f1; type f2; ... }
wvoid parseObjBlock() {
    if (atTok(14)) consumeTok();            // obj
    w32 id = objCnt;
    objNameS[id] = curStart(); objNameL[id] = curLen();
    objMC[id] = 0; objBase[id] = objMemTop; objCnt = objCnt + 1;
    if (tokkind[tpos] == 1) consumeTok();    // 名字
    if (atTok(20)) consumeTok();             // {
    while (!atTok(21) && tokkind[tpos] != 0) {
        w32 et = parseType();
        if (et != 12) {
            w32 mi = objBase[id] + objMC[id];
            objMemSz[mi] = typeW(et); objMC[id] = objMC[id] + 1;
            if (tokkind[tpos] == 1) { objMemS[mi] = curStart(); objMemL[mi] = curLen(); consumeTok(); }
            if (objMemTop < 8191) objMemTop = objMemTop + 1;
        } else { while (tokkind[tpos] != 25 && tokkind[tpos] != 0 && tokkind[tpos] != 21) consumeTok(); }
        if (atTok(25)) consumeTok();
    }
    if (atTok(21)) consumeTok();
}
w32 findMain() {
    w32 f = funcsHead;
    while (f != 0) {
        if (nLen[f] == 4 && srcbuf[nStart[f]]==109 && srcbuf[nStart[f]+1]==97 &&
            srcbuf[nStart[f]+2]==105 && srcbuf[nStart[f]+3]==110) return f;
        f = nNext[f];
    }
    return 0;
}

// ---- 生成单个函数 ----
wvoid nGenFn(w32 f) {
    gCurIntr = nB[f];
    // 第一遍：登记入参并按实际字节统计栈帧大小（参数 + 局部变量，含数组）
    symc = 0; symCur = 0;
    w32 p = nLast[f]; w32 ai = 0;
    while (p != 0) { symAdd(nStart[p], nLen[p], nType[p], 0, 1); p = nNext[p]; ai = ai + 1; }
    w32 npar = ai;
    w32 fr = symCur + lclBytes(nA[f]);
    if ((fr % 16) != 0) { fr = fr - (fr % 16) + 16; }
    if (fr < 8) fr = 8;
    // 第二遍：重新登记入参（保证偏移一致，局部变量从当前 symCur 继续）
    symc = 0; symCur = 0; p = nLast[f]; ai = 0;
    while (p != 0) { symAdd(nStart[p], nLen[p], nType[p], 0, 1); p = nNext[p]; ai = ai + 1; }
    // 序言
    if (gCurIntr != 0) nyProIntr();      // 中断处理：先保存 caller-saved 寄存器
    pbin(0x55);                          // push rbp
    pbin(0x48); pbin(0x89); pbin(0xE5);  // mov rbp,rsp
    pbin(0x48); pbin(0x81); pbin(0xEC); p32(fr);   // sub rsp,fr
    // 保存入参
    ai = 0; p = nLast[f];
    while (p != 0) {
        if (ai == 0) sM_Rcx(symOff[ai]);
        else if (ai == 1) sM_Rdx(symOff[ai]);
        else if (ai == 2) sM_R8(symOff[ai]);
        else if (ai == 3) sM_R9(symOff[ai]);
        p = nNext[p]; ai = ai + 1;
    }
    ngs(nA[f]);
    if (gCurIntr == 2) nyEpiIntrErr();   // 带错误码异常兜底返回
    else if (gCurIntr != 0) nyEpiIntr(); // 中断处理兜底返回
    else nyEpi();                        // 普通函数兜底返回
}

wvoid stNegDisp(w32 pos, w32 m) {
    w32 b0 = 256 - (m % 256); if (b0 == 256) b0 = 0;
    w32 c1 = 0; if (m % 256 != 0) c1 = (m / 256) + 1; else c1 = m / 256;
    cbuf[pos] = b0;
    w32 b1 = 256 - (c1 % 256); if (b1 == 256) b1 = 0;
    w32 c2 = 0; if (c1 % 256 != 0) c2 = (c1 / 256) + 1; else c2 = c1 / 256;
    cbuf[pos+1] = b1;
    w32 b2 = 256 - (c2 % 256); if (b2 == 256) b2 = 0;
    w32 c3 = 0; if (c2 % 256 != 0) c3 = (c2 / 256) + 1; else c3 = c2 / 256;
    cbuf[pos+2] = b2;
    cbuf[pos+3] = (256 - (c3 % 256)) % 256;
}
wvoid stRel(w32 pos, w32 mag, w32 neg) {
    if (neg == 0) {
        cbuf[pos] = mag % 256;
        cbuf[pos+1] = (mag / 256) % 256;
        cbuf[pos+2] = (mag / 65536) % 256;
        cbuf[pos+3] = (mag / 16777216) % 256;
    } else { stNegDisp(pos, mag); }
}
wvoid rel32(w32 pos, w32 trg, w32 pc) {
    if (trg >= pc) stRel(pos, trg - pc, 0);
    else stRel(pos, pc - trg, 1);
}

// 名字匹配：srcbuf[s..s+ln) 是否等于给定字节串（长度必须先 lenOf 相等）
w32 nmEq(w32 s, w32 ln, uw8 b0, uw8 b1, uw8 b2, uw8 b3, uw8 b4, uw8 b5, uw8 b6) {
    if (ln == 1 && s >= 0 && s >= 0) { }
    if (s == 0) return 0;
    if (ln == 0) return 0;
    return 0;
}

// 判断名字是否内建打印（puts/print/printf/println）
w32 isPrintn(w32 s, w32 ln) {
    if (s == 0 || ln == 0) return 0;
    // "puts"    = 112 117 116 115
    if (ln == 4 && srcbuf[s]==112 && srcbuf[s+1]==117 && srcbuf[s+2]==116 && srcbuf[s+3]==115) return 2;
    // "print"   = 112 114 105 110 116
    if (ln == 5 && srcbuf[s]==112 && srcbuf[s+1]==114 && srcbuf[s+2]==105 && srcbuf[s+3]==110 && srcbuf[s+4]==116) return 1;
    // "printf"  = 112 114 105 110 116 102
    if (ln == 6 && srcbuf[s]==112 && srcbuf[s+1]==114 && srcbuf[s+2]==105 && srcbuf[s+3]==110 && srcbuf[s+4]==116 && srcbuf[s+5]==102) return 1;
    // "println" = 112 114 105 110 116 108 110
    if (ln == 7 && srcbuf[s]==112 && srcbuf[s+1]==114 && srcbuf[s+2]==105 && srcbuf[s+3]==110 && srcbuf[s+4]==116 && srcbuf[s+5]==108 && srcbuf[s+6]==110) return 2;
    return 0;
}
// mem8/16/32/64 定宽内存访问识别：返回宽度(8/16/32/64)，非 mem* 返回 0
w32 isMem(w32 s, w32 ln) {
    if (s == 0 || ln < 4) return 0;
    if (!(ln>=4 && ln<=5)) return 0;
    if (srcbuf[s]==109 && srcbuf[s+1]==101 && srcbuf[s+2]==109) {
        if (ln==4) { if (srcbuf[s+3]==56) return 8; }              // mem8
        else if (ln==5) { if (srcbuf[s+3]==49) return 16;          // mem16
                          if (srcbuf[s+3]==51) return 32;          // mem32
                          if (srcbuf[s+3]==54) return 64; }        // mem64
    }
    return 0;
}
// asm 识别：name=="asm" 返回 1
w32 isAsm(w32 s, w32 ln) {
    if (s == 0 || ln != 3) return 0;
    return (srcbuf[s]==97 && srcbuf[s+1]==115 && srcbuf[s+2]==109);
}
// 逐字符把字母/数字小写保留，丢弃其余；用于规范化 mnemonic 比较
wvoid normAsm(w32 so, w32 ln, w32 dst, w32 dstMax) {
    w32 di = 0; w32 j = 0;
    while (j < ln && di < dstMax) {
        uw8 c = strpool[so + j];
        if (c >= 65 && c <= 90) { c = c + 32; }
        if (c >= 97 && c <= 122 || c >= 48 && c <= 57) { asmbuf[di] = c; di = di + 1; }
        j = j + 1;
    }
    asmbuf[di] = 0;
}
// 按规范化串精确匹配发射字节；命中返回 1
w32 asmMatch(wstring key, w32 klen, w32 a, w32 b, w32 c, w32 d) {
    w32 i = 0; w32 ok = 1;
    while (i < klen) { uw8 kk = key[i]; if (asmbuf[i] != kk) { ok = 0; break; } i = i + 1; }
    if (!ok) return 0;
    if (asmbuf[klen] != 0) return 0;
    if (a != 255) pbin(a); if (b != 255) pbin(b);
    if (c != 255) pbin(c); if (d != 255) pbin(d);
    return 1;
}
// 发射 asm("...") 字符串字面量的字节；小型 mnemonic 表
wvoid emitAsmBytes(w32 so, w32 ln) {
    normAsm(so, ln, 0, 128);            // 规范化到 asmbuf
    if (asmMatch("cli", 3, 0xFA, 255, 255, 255)) return;
    if (asmMatch("sti", 3, 0xFB, 255, 255, 255)) return;
    if (asmMatch("hlt", 3, 0xF4, 255, 255, 255)) return;
    if (asmMatch("int3", 4, 0xCC, 255, 255, 255)) return;
    if (asmMatch("nop", 3, 0x90, 255, 255, 255)) return;
    if (asmMatch("pushf", 5, 0x9C, 255, 255, 255)) return;
    if (asmMatch("popf", 4, 0x9D, 255, 255, 255)) return;
    if (asmMatch("pause", 5, 0xF3, 0x90, 255, 255)) return;
    if (asmMatch("lidtrax", 8, 0x0F, 0x01, 0x18, 255)) return;   // lidt [rax]
    if (asmMatch("lgdtrax", 8, 0x0F, 0x01, 0x10, 255)) return;   // lgdt [rax]
    if (asmMatch("lidtrbx", 8, 0x0F, 0x01, 0x1B, 255)) return;   // lidt [rbx]
    if (asmMatch("lgdtrbx", 8, 0x0F, 0x01, 0x13, 255)) return;   // lgdt [rbx]
    if (asmMatch("iretq", 5, 0x48, 0xCF, 255, 255)) return;      // iretq
    if (asmMatch("int80", 5, 0xCD, 0x80, 255, 255)) return;      // int 0x80
    if (asmMatch("swapgs", 6, 0x0F, 0x01, 0xF8, 255)) return;    // swapgs
    if (asmMatch("sysretq", 7, 0x48, 0x0F, 0x07, 255)) return;   // sysretq
    if (asmMatch("rdmsr", 5, 0x0F, 0x32, 255, 255)) return;      // rdmsr
    if (asmMatch("wrmsr", 5, 0x0F, 0x30, 255, 255)) return;      // wrmsr
    pbin(0xCC);                             // 未知 mnemonic → int3 占位
}
// I/O 端口识别：inb=1 inw=2 inl=3 outb=4 outw=5 outl=6，非端口函数返回 0
w32 isIO(w32 s, w32 ln) {
    if (s == 0 || ln < 3 || ln > 4) return 0;
    w8 b0 = srcbuf[s];
    if (b0 == 105 && srcbuf[s+1] == 110) {        // i n ...
        if (ln == 3) {
            if (srcbuf[s+2]==98) return 1;        // inb
            if (srcbuf[s+2]==119) return 2;       // inw
            if (srcbuf[s+2]==108) return 3;       // inl
        }
    } else if (b0 == 111 && srcbuf[s+1] == 117 && srcbuf[s+2] == 116) { // o u t ...
        if (ln == 4) {
            if (srcbuf[s+3]==98) return 4;        // outb
            if (srcbuf[s+3]==119) return 5;       // outw
            if (srcbuf[s+3]==108) return 6;       // outl
        }
    }
    return 0;
}
// I/O 端口发射：in*（1 参：端口；结果 rdx->rax）；out*（2 参：端口, 数据）
wvoid emitIO(w32 io) {
    // 已在 k==6 中：rdx=端口，rax=数据（out）；或 rax=端口(in)已移到 rdx
    if (io == 1) { pbin(0xEC); }                // in al,dx   (结果 rax=al)
    else if (io == 2) { pbin(0x66); pbin(0xED); }  // in ax,dx
    else if (io == 3) { pbin(0xED); }           // in eax,dx
    else if (io == 4) { pbin(0xEE); }           // out dx,al (rax 低 8 位)
    else if (io == 5) { pbin(0x66); pbin(0xEF); } // out dx,ax
    else if (io == 6) { pbin(0xEF); }           // out dx,eax
}
// 定宽加载到 rax：[rcx]
wvoid ldMemRCX(w32 mw) {
    if (mw==8)  { pbin(0x48); pbin(0x0F); pbin(0xB6); pbin(0x01); } // movzx rax,byte[rcx]
    if (mw==16) { pbin(0x48); pbin(0x0F); pbin(0xB7); pbin(0x01); } // movzx rax,word[rcx]
    if (mw==32) { pbin(0x8B);  pbin(0x01); }                        // mov eax,[rcx]
    if (mw==64) { pbin(0x48); pbin(0x8B); pbin(0x01); }             // mov rax,[rcx]
}
// 定宽存储：[rcx]=rdx 低 mw 位
wvoid stMemRCX(w32 mw) {
    if (mw==8)  { pbin(0x88); pbin(0x11); }                         // mov [rcx],dl
    if (mw==16) { pbin(0x66); pbin(0x89); pbin(0x11); }             // mov [rcx],dx
    if (mw==32) { pbin(0x89); pbin(0x11); }                         // mov [rcx],edx
    if (mw==64) { pbin(0x48); pbin(0x89); pbin(0x11); }             // mov [rcx],rdx
}

// ---- 内建打印函数机器码：bputs(s:rcx, nl:rdx)，输出 s 到 stdout，nl!=0 追加换行 ----
// WOSA 版：应用运行于内核用户态（ring3），经 int 0x80 SYS_PRINT 输出，无 IAT/无外部库。
wvoid emitBputsWOS() {
    pbin(0x55); pbin(0x48); pbin(0x89); pbin(0xE5);        // push rbp; mov rbp,rsp
    pbin(0x48); pbin(0x83); pbin(0xEC); pbin(0x30);        // sub rsp,0x30
    pbin(0x48); pbin(0x89); pbin(0x4D); pbin(0xF8);        // mov [rbp-8],rcx (s)
    pbin(0x48); pbin(0x89); pbin(0x55); pbin(0xE8);        // mov [rbp-24],rdx (nl)
    // 求字符串长度 -> [rbp-16]
    pbin(0x57); pbin(0x56);                                 // push rdi; push rsi
    pbin(0x48); pbin(0x89); pbin(0xCE);                     // mov rsi,rcx
    pbin(0x48); pbin(0x31); pbin(0xFF);                     // xor rdi,rdi
    w32 lp = clen;
    pbin(0x80); pbin(0x3E); pbin(0x00);                     // cmp byte[rsi],0
    pbin(0x74); w32 jz = clen; pbin(0);                     // je R
    pbin(0x48); pbin(0xFF); pbin(0xC6);                     // inc rsi
    pbin(0x48); pbin(0xFF); pbin(0xC7);                     // inc rdi
    pbin(0xEB); w32 jb = clen; pbin(0);                     // jmp LP
    w32 RR = clen;
    cbuf[jz] = (RR - (jz + 1));
    cbuf[jb] = (256 - (((jb + 1) - lp) % 256)) % 256;
    pbin(0x48); pbin(0x89); pbin(0x7D); pbin(0xF0);        // mov [rbp-16],rdi(len)
    pbin(0x5E); pbin(0x5F);                                 // pop rsi; pop rdi
    // SYS_PRINT：rax=1, rcx=s, rdx=len ；int 0x80
    pbin(0x48); pbin(0xC7); pbin(0xC0); p32(1);            // mov rax,1
    pbin(0x48); pbin(0x8B); pbin(0x4D); pbin(0xF8);        // mov rcx,[rbp-8]
    pbin(0x48); pbin(0x8B); pbin(0x55); pbin(0xF0);        // mov rdx,[rbp-16]
    pbin(0xCD); pbin(0x80);                                // int 0x80
    // 若 nl!=0 追加换行
    pbin(0x48); pbin(0x8B); pbin(0x55); pbin(0xE8);        // mov rdx,[rbp-24] (nl)
    pbin(0x48); pbin(0x85); pbin(0xD2);                    // test rdx,rdx
    pbin(0x74); w32 jd = clen; pbin(0);                    // je DD
    pbin(0x48); pbin(0xC7); pbin(0xC0); p32(1);            // mov rax,1
    pbin(0x48); pbin(0x8D); pbin(0x0D); w32 nld = clen; p32(0); // lea rcx,[rip+nl]
    pbin(0xBA); p32(1);                                     // mov edx,1
    pbin(0xCD); pbin(0x80);                                // int 0x80
    w32 DD = clen; cbuf[jd] = (DD - (jd + 1));
    pbin(0x48); pbin(0x89); pbin(0xEC);                    // mov rsp,rbp
    pbin(0x5D); pbin(0xC3);                                // pop rbp; ret
    w32 nladdr = clen; pbin(0x0A);                         // '\n' 数据
    st32(nld, nladdr - (nld + 4));
}

// Windows 用户态版 bputs：调用 IAT（GetStdHandle/WriteFile）。仅 -platform win32 使用。
wvoid emitBputs() {
    pbin(0x55); pbin(0x48); pbin(0x89); pbin(0xE5);        // push rbp; mov rbp,rsp
    pbin(0x48); pbin(0x83); pbin(0xEC); pbin(0x40);        // sub rsp,0x40
    pbin(0x48); pbin(0x89); pbin(0x4D); pbin(0xF8);        // mov [rbp-8],rcx (s)
    pbin(0x48); pbin(0x89); pbin(0x55); pbin(0xE8);        // mov [rbp-24],rdx (nl 存栈,防被 WriteFile 覆盖)
    pbin(0x57); pbin(0x56);                                 // push rdi; push rsi
    pbin(0x48); pbin(0x89); pbin(0xCE);                     // mov rsi,rcx
    pbin(0x31); pbin(0xFF);                                 // xor edi,edi
    w32 lp = clen;
    pbin(0x80); pbin(0x3E); pbin(0x00);                     // cmp byte[rsi],0
    pbin(0x74); w32 jz = clen; pbin(0);                     // je R
    pbin(0x48); pbin(0xFF); pbin(0xC6);                     // inc rsi
    pbin(0x48); pbin(0xFF); pbin(0xC7);                     // inc rdi
    pbin(0xEB); w32 jb = clen; pbin(0);                     // jmp LP
    w32 RR = clen;
    cbuf[jz] = (RR - (jz + 1));
    cbuf[jb] = (256 - (((jb + 1) - lp) % 256)) % 256;       // 回跳的相对负 8 位
    pbin(0x48); pbin(0x89); pbin(0x7D); pbin(0xF0);        // mov [rbp-16],rdi (len)
    pbin(0x5E); pbin(0x5F);                                 // pop rsi; pop rdi
    // GetStdHandle(-11)
    pbin(0x48); pbin(0x83); pbin(0xEC); pbin(0x20);        // sub rsp,0x20
    pbin(0x48); pbin(0xC7); pbin(0xC1);                    // mov rcx,0xFFFFFFFFFFFFFFF5
    pbin(0xF5); pbin(0xFF); pbin(0xFF); pbin(0xFF);
    pbin(0xFF); pbin(0x15); w32 t1 = clen; p32(0);         // call [IAT GS]  (0x2040)
    st32(t1, 0x2040 - (t1 + 4));
    pbin(0x48); pbin(0x83); pbin(0xC4); pbin(0x20);        // add rsp,0x20
    pbin(0x48); pbin(0x89); pbin(0x45); pbin(0xE0);        // mov [rbp-32],rax (handle)
    // WriteFile(rcx=handle, rdx=s, r8=len, r9=&wr, [rsp+0x20]=0)
    pbin(0x48); pbin(0x8B); pbin(0x4D); pbin(0xE0);        // mov rcx,[rbp-32]
    pbin(0x48); pbin(0x8B); pbin(0x55); pbin(0xF8);        // mov rdx,[rbp-8]
    pbin(0x4C); pbin(0x8B); pbin(0x45); pbin(0xF0);        // mov r8,[rbp-16]
    pbin(0x4C); pbin(0x8D); pbin(0x4D); pbin(0xD8);        // lea r9,[rbp-40] &wr
    pbin(0x48); pbin(0x83); pbin(0xEC); pbin(0x20);        // sub rsp,0x20
    pbin(0x48); pbin(0xC7); pbin(0x44); pbin(0x24); pbin(0x20); // mov qword [rsp+0x20],0
    pbin(0); pbin(0); pbin(0); pbin(0);
    pbin(0xFF); pbin(0x15); w32 t2 = clen; p32(0);         // call [IAT WF] (0x2048)
    st32(t2, 0x2048 - (t2 + 4));
    pbin(0x48); pbin(0x83); pbin(0xC4); pbin(0x20);        // add rsp,0x20
    // 若 nl!=0 追加换行
    pbin(0x48); pbin(0x8B); pbin(0x55); pbin(0xE8);        // mov rdx,[rbp-24] (nl)
    pbin(0x48); pbin(0x85); pbin(0xD2);                    // test rdx,rdx
    pbin(0x74); w32 jd = clen; pbin(0);                    // je DONE
    pbin(0x48); pbin(0x8B); pbin(0x4D); pbin(0xE0);        // mov rcx,[rbp-32]
    pbin(0x48); pbin(0x8D); pbin(0x15); w32 nld = clen; p32(0); // lea rdx,[rip+'\n']
    pbin(0x41); pbin(0xB8); pbin(0x01); pbin(0); pbin(0); pbin(0); // mov r8d,1
    pbin(0x4C); pbin(0x8D); pbin(0x4D); pbin(0xD8);        // lea r9,[rbp-40]
    pbin(0x48); pbin(0x83); pbin(0xEC); pbin(0x20);        // sub rsp,0x20
    pbin(0x48); pbin(0xC7); pbin(0x44); pbin(0x24); pbin(0x20);
    pbin(0); pbin(0); pbin(0); pbin(0);
    pbin(0xFF); pbin(0x15); w32 t3 = clen; p32(0);         // call [IAT WF]
    st32(t3, 0x2048 - (t3 + 4));
    pbin(0x48); pbin(0x83); pbin(0xC4); pbin(0x20);        // add rsp,0x20
    w32 DD = clen; cbuf[jd] = (DD - (jd + 1));             // 回填 je DONE -> 跳过 \n 块,落到 epilogue
    pbin(0x48); pbin(0x89); pbin(0xEC);                    // mov rsp,rbp (epilogue)
    pbin(0x5D);                                            // pop rbp
    pbin(0xC3);                                            // ret
    w32 nladdr = clen; pbin(0x0A);                         // '\n' 数据,置于代码之后,永不执行
    st32(nld, nladdr - (nld + 4));                         // 回填 lea rdx
}

// ---- 发射全部代码（entry stub + 所有函数 + 回填）----
wvoid nEmitAll() {
    callCnt = 0; jmpCnt = 0; gLabel = 0; strCnt = 0; funCnt = 0; globFixCnt = 0; idtFixCnt = 0; swFixCnt = 0;

    clen = flatBase;
    w32 cp = 0;
    if (kernelEnt != 0) {
        // ---- @noReturn 裸内核入口 _start（固定 VMA，非 PIE）----
        pbin(0x48); pbin(0x8D); pbin(0x25); w32 stp = clen; p32(0);   // lea rsp,[rip+stack]
        pbin(0xE8); w32 kcp = clen; p32(0);                            // call entry
        pbin(0xFA);                                                    // cli
        pbin(0xF4);                                                    // hlt
        kStkPos = stp;
        kEntPos = kcp;
    } else if (wosaMode != 0) {
        // ---- WOS 应用入口 _start：call main; 退出走 int 0x80 (SYS_EXIT) ----
        pbin(0xE8); cp = clen; p32(0);               // call main
        pbin(0x48); pbin(0x89); pbin(0xC2);          // mov rdx,rax   (exit code)
        pbin(0x48); pbin(0xC7); pbin(0xC0);          // mov rax,0     (SYS_EXIT)
        pbin(0x00); pbin(0x00); pbin(0x00); pbin(0x00);
        pbin(0xCD); pbin(0x80);                      // int 0x80
        usrIatPos = 0;
    } else {
        // ---- 用户态入口 _start ----
        pbin(0xE8); cp = clen; p32(0);               // call main
        pbin(0x48); pbin(0x89); pbin(0xC2);          // mov rdx,rax
        pbin(0x48); pbin(0xC7); pbin(0xC1);          // mov rcx,-1 (imm32 全 FF)
        pbin(0xFF); pbin(0xFF); pbin(0xFF); pbin(0xFF);
        pbin(0xFF); pbin(0x15); w32 ip = clen; p32(0); // call [IAT] NtTerminateProcess
        usrIatPos = ip;
    }
    // 内建打印函数
    bputsAddr = clen;
    if (wosaMode != 0) emitBputsWOS(); else emitBputs();

    // 发射所有函数（含 main）
    w32 f = funcsHead;
    while (f != 0) { fnAddr[f] = clen; nGenFn(f); f = nNext[f]; }
    // 回填入口 stub 的跳转目标
    if (kernelEnt != 0) { rel32(kEntPos, fnAddr[kernelEnt], kEntPos + 4); }
    else { w32 mf = findMain(); if (mf != 0) rel32(cp, fnAddr[mf], cp + 4); }

    // 回填函数调用
    w32 i = 0;
    while (i < callCnt) { rel32(callPos[i], fnAddr[callTgt[i]], callPos[i] + 4); i = i + 1; }

    // 回填 &fn 地址
    i = 0;
    while (i < funCnt) { rel32(funPos[i], fnAddr[funTgt[i]], funPos[i] + 4); i = i + 1; }

    // 回填 swap_ctx 恢复点 lea disp
    i = 0;
    while (i < swFixCnt) { rel32(swFixPos[i], swFixTgt[i], swFixPos[i] + 4); i = i + 1; }

    // 回填跳转
    i = 0;
    while (i < jmpCnt) { rel32(jmpPos[i], labPos[jmpTgt[i]], jmpPos[i] + 4); i = i + 1; }



    // 追加字符串字面量，并回填 lea 位移
    w32 si = 0;
    while (si < strCnt) {
        strAddr[si] = clen;

        w32 j = 0;

        while (j < strLen[si]) { pbin(strpool[strOff[si] + j]); j = j + 1; }
        pbin(0);   // 终止 NUL
        si = si + 1;
    }
    si = 0;
    while (si < strCnt) { rel32(strFix[si], strAddr[si], strFix[si] + 4); si = si + 1; }
    // 分配全局变量存储（scalar 有数值初值则写初值；数组/无初值保持 0），并回填 RIP-rel
    {
        w32 g = globlsHead;
        while (g != 0) {
            w32 w = globWidth(g);
            w32 cnt = 1;
            if (nC[g] == 1) cnt = nVal[g];
            w32 sz = w * cnt;
            globAddr[g] = clen;
            if (cnt == 1 && nA[g] != 0 && nkind[nA[g]] == 1) {
                w64 val = nVal[nA[g]];
                w32 kk = 0;
                while (kk < w) { pbin(p32bro(val, kk * 8)); kk = kk + 1; }
                w32 pad = 0;
                while (pad < (8 - w)) { pbin(0); pad = pad + 1; }
            } else {
                w32 fill = 0;
                while (fill < sz) { pbin(0); fill = fill + 1; }
            }
            g = nNext[g];
        }
        w32 gi = 0;
        while (gi < globFixCnt) { rel32(globFixPos[gi], globAddr[globFixG[gi]], globFixPos[gi] + 4); gi = gi + 1; }
    }
    // 内核：分配引导栈（16KB）并回填 lea rsp
    // 栈向下增长（push 递减 RSP），因此栈顶必须位于 16KB 栈空间之上：
    //   栈空间 = [clen, clen+0x4000)，栈顶 = clen+0x4000。
    // 否则首个 push 即覆盖紧邻数据段末尾的全局变量（如 COM1），导致串口/内核状态被破坏。
    if (kernelEnt != 0) {
        kStkTop = clen + 0x4000; clen = kStkTop;
        rel32(kStkPos, kStkTop, kStkPos + 4);
    }
    // 默认 IDT：用到 lidt/isr 时分配 256*16 零存储，并回填引用的 lea disp
    if (idtFixCnt > 0) {
        idtAddr = clen;
        w32 zz = 0;
        while (zz < 4096) { pbin(0); zz = zz + 1; }
        w32 ii = 0;
        while (ii < idtFixCnt) { rel32(idtFixPos[ii], idtAddr, idtFixPos[ii] + 4); ii = ii + 1; }
    }
    // IAT disp（仅用户态）
    if (usrIatPos != 0) st32(usrIatPos, (0x2030 - (usrIatPos + 4)));
}

wvoid genFlat() {
    // 固定 VMA 非 PIE 裸机 flat 映像：无 PE 头/无导入表，直接写代码+字符串+全局(+内核栈+IDT)。
    // 产物为 Multiboot v1 可引导映像（GRUB 识别）。引导区布局：
    //   [0x0000,0x00FC) Multiboot v1 头（52 字节）
    //   [0x0100,0x0120) 引导 GDTR+GDT（含 64 位代码段，供过渡桩使用）
    //   [0x0200,0x0240) 32 位保护模式 -> 长模式过渡桩（cli/lgdt/PAE/LME/CR3/PG/远跳）
    //   [0x1000,0x1010) PML4  [0x2000,0x2010) PDPT  [0x3000,0x3400) PD（前 64MB）
    //   [0x4000,...)    nEmitAll() 发射的 _start 64 位桩 + 代码 + 数据 + 栈 + IDT
    // GRUB 以 32 位保护模式（分页关闭）进入 entry_addr，过渡桩把 CPU 抬到长模式。
    w32 i = 0;
    while (i < 0x4000) { pbin(0); i = i + 1; }   // 清零引导区
    flatBase = 0x4000;
    // ---- Multiboot v1 头 @0x0000 ----
    st32(0x00, 0x1BADB002);      // magic
    st32(0x04, 0x00010003);      // flags: PAGE_ALIGN|MEMORY_INFO|AOUT_KLUDGE
    st32(0x08, 0xE4514FFB);      // checksum = -(magic+flags)（补码）
    st32(0x0C, 0x100000);        // header_addr（文件首字节 -> 物理 0x100000）
    st32(0x10, 0x100000);        // load_addr
    st32(0x1C, 0x100200);        // entry_addr = 32->64 过渡桩（文件偏移 0x200，GRUB 以 32 位保护模式进入）
    // load_end_addr(0x14) / bss_end_addr(0x18) 在 nEmitAll 后按实际映像长度回填
    // ---- 引导 GDTR @0x0100 / GDT @0x010A ----
    st16(0x100, 23);             // GDTR.limit = 3*8-1
    st64(0x102, 0x10010A);       // GDTR.base = GDT 物理地址
    st64(0x10A, 0);              // GDT[0] null 描述符
    st64(0x112, 0x00AF9A0000000000);  // GDT[1] 64 位代码段（L=1）
    st64(0x11A, 0x00CF92000000FFFF);  // GDT[2] 32 位数据段（base=0, limit=4G）
    // ---- 32->64 过渡桩 @0x0200 ----
    cbuf[0x200] = 0xFA;                                     // cli
    cbuf[0x201] = 0x0F; cbuf[0x202] = 0x01; cbuf[0x203] = 0x15;
    st32(0x204, 0x100100);                                  // lgdt [0x100100]
    cbuf[0x208] = 0x0F; cbuf[0x209] = 0x20; cbuf[0x20A] = 0xE0;  // mov eax,cr4
    cbuf[0x20B] = 0x83; cbuf[0x20C] = 0xC8; cbuf[0x20D] = 0x20;  // or  eax,0x20 (PAE)
    cbuf[0x20E] = 0x0F; cbuf[0x20F] = 0x22; cbuf[0x210] = 0xE0;  // mov cr4,eax
    cbuf[0x211] = 0xB9; st32(0x212, 0xC0000080);                 // mov ecx,0xC0000080 (EFER)
    cbuf[0x216] = 0x0F; cbuf[0x217] = 0x32;                     // rdmsr
    cbuf[0x218] = 0x0D; st32(0x219, 0x100);                     // or  eax,0x100 (LME)
    cbuf[0x21D] = 0x0F; cbuf[0x21E] = 0x30;                     // wrmsr
    cbuf[0x21F] = 0xB8; st32(0x220, 0x101000);                  // mov eax,PML4
    cbuf[0x224] = 0x0F; cbuf[0x225] = 0x22; cbuf[0x226] = 0xD8;  // mov cr3,eax
    cbuf[0x227] = 0x0F; cbuf[0x228] = 0x20; cbuf[0x229] = 0xC0;  // mov eax,cr0
    cbuf[0x22A] = 0x0D; st32(0x22B, 0x80000000);                // or  eax,0x80000000 (PG)
    cbuf[0x22F] = 0x0F; cbuf[0x230] = 0x22; cbuf[0x231] = 0xC0;  // mov cr0,eax
    cbuf[0x232] = 0xEA; st32(0x233, 0x104000); st16(0x237, 0x0008); // jmp 0x08:0x104000（进长模式 64 位桩）
    // ---- 启动页表：PML4@0x1000 / PDPT@0x2000 / PD@0x3000（恒等映射前 64MB）----
    st64(0x1000, 0x102003);                        // PML4[0] -> PDPT（P|RW|US）
    st64(0x2000, 0x103003);                        // PDPT[0] -> PD（P|RW|US）
    i = 0;
    while (i < 32) { st64(0x3000 + i * 8, (i << 21) | 0x83); i = i + 1; }  // 32 个 2MB 大页
    // 发射代码 + 数据 + 栈 + IDT
    clen = flatBase;
    nEmitAll();
    printf("DIAG2 callCnt=%u jmpCnt=%u strCnt=%u funCnt=%u globFixCnt=%u idtFixCnt=%u swFixCnt=%u\n",
           callCnt, jmpCnt, strCnt, funCnt, globFixCnt, idtFixCnt, swFixCnt);
    // Multiboot a.out kludge：load/bss 结束地址 = 物理 0x100000 + 映像长度
    st32(0x14, 0x100000 + clen);
    st32(0x18, 0x100000 + clen);
}

wvoid genWOSApp() {
    // WOS 自包含应用映像：无任何外部依赖（无 DLL/SO、无 IAT），
    // 由内核 appexec 直接载入到用户 1GB 虚拟区运行，系统调用走 int 0x80。
    // 布局：
    //   [0x00,0x20) WOSA 头（magic/version/入口偏移/大小/加载目标 VA）
    //   [0x80,...)  nEmitAll() 发射 _start stub + 代码 + 字符串 + 全局变量
    // 全部 RIP 相对寻址，映像可在 APP_BASE 任意整体搬移。
    w32 i = 0;
    while (i < 0x80) { pbin(0); i = i + 1; }   // 清零头部区
    flatBase = 0x80;
    nEmitAll();

    // ---- WOSA 头 ----
    cbuf[0x00] = 87;   // 'W'
    cbuf[0x01] = 79;   // 'O'
    cbuf[0x02] = 83;   // 'S'
    cbuf[0x03] = 65;   // 'A'
    st32(0x04, 1);              // version = 1
    st32(0x08, 0x80);           // entry offset（_start stub，call main 后 int 0x80 exit）
    st32(0x0C, 0);              // 保留
    st32(0x10, clen);           // 映像大小
    st32(0x14, 0);              // 保留
    st32(0x18, 0x40000000);     // 加载目标虚拟地址低位 = APP_BASE
    st32(0x1C, 0);              // 加载目标虚拟地址高位
}

wvoid genNativePE() {
    w32 i = 0;
    while (i < 0x4000) { pbin(0); i = i + 1; }   // 清零整个映像区
    clen = 0x1000;
    flatBase = 0x1000;                           // nEmitAll 从 0x1000 起发射（段内 code 区）
    nEmitAll();

    // ---- .idata 布局 (RVA=file=0x2000) ----
    // desc0 ntT.dl: OriginalFirstThunk=INT@0x2080, Name="ntdll.dll"@0x2060, FirstThunk=IAT@0x2030
    // desc1 kernel32: OriginalFirstThunk=INT@0x2090, Name="kernel32.dll"@0x2070, FirstThunk=IAT@0x2040
    clen = 0x2000;
    st32(0x2000, 0x2080);   // desc0 OriginalFirstThunk -> INT_ntdll
    st32(0x2008, 0);        // desc0 ForwarderChain
    st32(0x200C, 0x2060);   // desc0 Name RVA "ntdll.dll"
    st32(0x2010, 0x2030);   // desc0 FirstThunk -> IAT_ntdll (NtTerminateProcess)
    st32(0x2014, 0x2090);   // desc1 OriginalFirstThunk -> INT_kernel32 (+0x00)
    st32(0x2020, 0x2070);   // desc1 Name RVA "kernel32.dll" (+0x0C)
    st32(0x2024, 0x2040);   // desc1 FirstThunk -> IAT_kernel32 (+0x10)
    st64(0x2028, 0);        // null descriptor 结尾 (0x2028)
    // IAT_ntdll @0x2030: [hintVA, 0]  (0x2030=函数地址, 0x2038=terminator)
    st64(0x2030, 0x20C0);
    st64(0x2038, 0);
    // IAT_kernel32 @0x2040: [GetStdHandle@0x20E0, WriteFile@0x2100, 0]
    st64(0x2040, 0x20E0);
    st64(0x2048, 0x2100);
    st64(0x2050, 0);
    // Name strings
    cbuf[0x2060]=110; cbuf[0x2061]=116; cbuf[0x2062]=100; cbuf[0x2063]=108;   // "ntdll"
    cbuf[0x2064]=108; cbuf[0x2065]=46; cbuf[0x2066]=100; cbuf[0x2067]=108;    // ".dll"
    cbuf[0x2068]=108; cbuf[0x2069]=0;
    cbuf[0x2070]=107; cbuf[0x2071]=101; cbuf[0x2072]=114; cbuf[0x2073]=110;   // "kern"
    cbuf[0x2074]=101; cbuf[0x2075]=108; cbuf[0x2076]=51; cbuf[0x2077]=50;     // "el32"
    cbuf[0x2078]=46; cbuf[0x2079]=100; cbuf[0x207A]=108; cbuf[0x207B]=108;   // ".dll"
    cbuf[0x207C]=0;
    // INT_ntdll @0x2080: [hintVA NtTerminateProcess, 0]
    st64(0x2080, 0x20C0);
    st64(0x2088, 0);
    // INT_kernel32 @0x2090: [GetStdHandle, WriteFile, 0]
    st64(0x2090, 0x20E0);
    st64(0x2098, 0x2100);
    st64(0x20A0, 0);
    // hint/name NtTerminateProcess @0x20C0
    st16(0x20C0, 0);      // hint 空
    cbuf[0x20C2]=78;  cbuf[0x20C3]=116; cbuf[0x20C4]=84; cbuf[0x20C5]=101;
    cbuf[0x20C6]=114; cbuf[0x20C7]=109; cbuf[0x20C8]=105; cbuf[0x20C9]=110;
    cbuf[0x20CA]=97;  cbuf[0x20CB]=116; cbuf[0x20CC]=101; cbuf[0x20CD]=80;
    cbuf[0x20CE]=114; cbuf[0x20CF]=111; cbuf[0x20D0]=99; cbuf[0x20D1]=101;
    cbuf[0x20D2]=115; cbuf[0x20D3]=115; cbuf[0x20D4]=0;
    // hint/name GetStdHandle @0x20E0
    st16(0x20E0, 0);      // hint 空
    cbuf[0x20E2]=71;  cbuf[0x20E3]=101; cbuf[0x20E4]=116; cbuf[0x20E5]=83;
    cbuf[0x20E6]=116; cbuf[0x20E7]=100; cbuf[0x20E8]=72; cbuf[0x20E9]=97;
    cbuf[0x20EA]=110; cbuf[0x20EB]=100; cbuf[0x20EC]=108; cbuf[0x20ED]=101;
    cbuf[0x20EE]=0;
    // hint/name WriteFile @0x2100
    st16(0x2100, 0);      // hint 空
    cbuf[0x2102]=87;  cbuf[0x2103]=114; cbuf[0x2104]=105; cbuf[0x2105]=116;
    cbuf[0x2106]=101; cbuf[0x2107]=70; cbuf[0x2108]=105; cbuf[0x2109]=108;
    cbuf[0x210A]=101; cbuf[0x210B]=0;
    // 头部
    st16(0, 0x5A4D); st32(0x3C, 0x40);     // DOS
    cbuf[0x40]=0x50; cbuf[0x41]=0x45; cbuf[0x42]=0; cbuf[0x43]=0;
    st16(0x44, 0x8664);       // machine x64
    st16(0x46, 1);            // sections=1
    st32(0x48, 0);            // TimeDateStamp
    st32(0x4C, 0);            // PointerToSymbolTable = 0
    st32(0x50, 0);            // NumberOfSymbols = 0
    st16(0x54, 0xF0);         // SizeOfOptionalHeader = 240
    st16(0x56, 0x22);         // characteristics: EXEC|LARGE_ADDRESS
    // Optional header (0x58)  PE32+ IMAGE_OPTIONAL_HEADER64，字段相对 0x58
    st16(0x58, 0x20B);            // +0x00 Magic PE32+
    cbuf[0x5A]=0; cbuf[0x5B]=0;   // +0x02 linker version
    st32(0x5C, 0x200);            // +0x04 SizeOfCode
    st32(0x60, 0x30);             // +0x08 SizeOfInitializedData
    st32(0x64, 0);                // +0x0C SizeOfUninitializedData
    st32(0x68, 0x1000);           // +0x10 AddressOfEntryPoint
    st32(0x6C, 0x1000);           // +0x14 BaseOfCode
    st64(0x70, 0x140000000);      // +0x18 ImageBase
    st32(0x78, 0x1000);           // +0x20 SectionAlignment
    st32(0x7C, 0x200);            // +0x24 FileAlignment
    st16(0x80, 6); st16(0x82, 0); // +0x28 OS
    st16(0x84, 0); st16(0x86, 0); // +0x2C image
    st16(0x88, 4); st16(0x8A, 0); // +0x30 subsystem
    st32(0x8C, 0);                // +0x34 Win32Version
    st32(0x90, 0x3000);           // +0x38 SizeOfImage
    st32(0x94, 0x200);            // +0x3C SizeOfHeaders
    st32(0x98, 0);                // +0x40 CheckSum
    st16(0x9C, 3);                // +0x44 Subsystem = CONSOLE
    st16(0x9E, 0x0100);           // +0x46 DllCharacteristics: NX
    st64(0xA0, 0x100000);         // +0x48 SizeOfStackReserve
    st64(0xA8, 0x1000);           // +0x50 SizeOfStackCommit
    st64(0xB0, 0x100000);         // +0x58 SizeOfHeapReserve
    st64(0xB8, 0x1000);           // +0x60 SizeOfHeapCommit
    st32(0xC0, 0);                // +0x68 LoaderFlags
    st32(0xC4, 16);               // +0x6C NumberOfRvaAndSizes
    // DataDirectory[16], +0x70
    st32(0xC8, 0); st32(0xCC, 0); // [0] export = empty
    st32(0xD0, 0x2000); st32(0xD4, 0x38); // [1] import
    // Section table at 0x58+0xF0 = 0x148
    cbuf[0x148]=0x2E; cbuf[0x149]=0x74; cbuf[0x14A]=0x65; cbuf[0x14B]=0x78;
    cbuf[0x14C]=0x74; cbuf[0x14D]=0; cbuf[0x14E]=0; cbuf[0x14F]=0;
    st32(0x150, 0x2000);      // VirtualSize
    st32(0x154, 0x1000);      // VirtualAddress
    st32(0x158, 0x2000);      // SizeOfRawData
    st32(0x15C, 0x1000);      // PointerToRawData
    // Characteristics = 0xE0000020（EXEC|READ|WRITE|INITIALIZED），逐字写避免字面量过大
    cbuf[0x16C]=0x20; cbuf[0x16D]=0x00; cbuf[0x16E]=0x00; cbuf[0x16F]=0xE0;
    clen = 0x3000;
}

// 判断函数节点 f 是否为带 (w32 argc, wptr argv) 的 main：生成标准 C 入口 int main(int argc, char** argv)
w32 isMainArgv(w32 f) {
    if (nLen[f] != 4) return 0;
    if (!(srcbuf[nStart[f]]==109 && srcbuf[nStart[f]+1]==97 && srcbuf[nStart[f]+2]==105 && srcbuf[nStart[f]+3]==110)) return 0;
    w32 p1 = nLast[f];
    if (p1 == 0) return 0;
    w32 p2 = nNext[p1];
    if (p2 == 0) return 0;
    if (nNext[p2] != 0) return 0;
    if (nType[p1] != 7) return 0;    // w32 argc
    if (nType[p2] != 10) return 0;   // wptr argv
    return 1;
}

wvoid genModule() {
    cputS("/* auto-generated by wlang compiler (C backend) */\n");
    cputS("#include <stdint.h>\n#include <stdio.h>\n#include <string.h>\n#include <stdlib.h>\n\n");
    // 顶层全局变量先于所有函数声明（C 需先声明后使用）
    w32 g = globlsHead;
    while (g != 0) {
        cputS("static "); ctype(nType[g]); cputS(" ");
        cputSpan(nStart[g], nLen[g]);
        if (nC[g] == 1) { cputS("["); cputNum(nVal[g]); cputS("] = {0};"); }
        else if (nA[g] != 0) { cputS(" = "); ge(nA[g]); cputS(";"); }
        else cputS(" = 0;");
        cputS("\n");
        g = nNext[g];
    }
    cputS("\n");
    // @extern 函数声明 → C 的 extern 原型（必须声明，否则 C 隐式 int 调用导致指针截断）
    {
        w32 ee = externsHead;
        while (ee != 0) {
            if (!crtSkip(nStart[ee], nLen[ee])) {
            cputS("extern "); ctype(nType[ee]); cputS(" "); cputSpan(nStart[ee], nLen[ee]); cputS("(");
            w32 p = nLast[ee]; w32 pf2 = 0; w32 vf = 0;
            while (p != 0) {
                if (vf) break;
                if (pf2) { cput(44); cput(32); }
                if (nC[p] == 1) { cputS("..."); vf = 1; }
                else ctype(nType[p]);
                pf2 = 1;
                p = nNext[p];
            }
            cputS(");\n");
            }
            ee = nNext[ee];
        }
        cputS("\n");
    }
    // 所有函数前向声明（C 需先声明后使用；语言层面不支持源码前向声明，但生成 C 仍需原型）
    {
        w32 ff = funcsHead;
        while (ff != 0) {
            if (isMainArgv(ff)) {
                w32 mp1 = nLast[ff];
                w32 mp2 = nNext[mp1];
                cputS("int main(int ");
                cputSpan(nStart[mp1], nLen[mp1]);
                cputS(", char** ");
                cputSpan(nStart[mp2], nLen[mp2]);
                cputS(");\n");
            } else {
            ctype(nType[ff]); cputS(" ");
            cffn(nStart[ff], nLen[ff]);
            cputS("(");
            w32 p = nLast[ff]; w32 pf2 = 1;
            while (p != 0) {
                if (pf2 == 0) { cput(44); cput(32); }
                ctype(nType[p]); cput(32); cputSpan(nStart[p], nLen[p]);
                if (nB[p] == 1) cputS("[]");
                pf2 = 0; p = nNext[p];
            }
            cputS(");\n");
            }
            ff = nNext[ff];
        }
        cputS("\n");
    }
    // 函数体
    w32 f = funcsHead;
    while (f != 0) {
        if (isMainArgv(f)) {
            w32 mp1 = nLast[f];
            w32 mp2 = nNext[mp1];
            cputS("int main(int ");
            cputSpan(nStart[mp1], nLen[mp1]);
            cputS(", char** ");
            cputSpan(nStart[mp2], nLen[mp2]);
            cputS(") ");
            if (nA[f] == 0) cputS(";");
            else gs(nA[f]);
            cputS("\n");
        } else {
        ctype(nType[f]); cputS(" ");
        cffn(nStart[f], nLen[f]);
        cputS("(");
        w32 p = nLast[f]; w32 pf = 1;
        while (p != 0) {
            if (pf == 0) { cput(44); cput(32); }
            ctype(nType[p]); cput(32); cputSpan(nStart[p], nLen[p]);
            if (nB[p] == 1) cputS("[]");
            pf = 0; p = nNext[p];
        }
        cputS(") ");
        if (nA[f] == 0) cputS(";");
        else gs(nA[f]);
        cputS("\n");
        }
        f = nNext[f];
    }
    cput(0);
}

// ================= import 合并：文本级内联（模块 + main → 单一源码） =================
// 与种子编译器 collectModule 规则对齐：stdlib/<platform>/<rel>.w → stdlib/<rel>.w → <rel>.w
// 找不到时再沿可执行文件目录向上 1~3 级尝试，平台目录优先级高于通用目录。
w32 bEq(wstring t, w32 s, w32 l, wstring kw) {
    w32 i = 0;
    while (1) {
        uw8 b = kw[i]; if (b == 0) break;
        if (i >= l) return 0;
        if (t[s + i] != b) return 0;
        i = i + 1;
    }
    if (i != l) return 0;
    return 1;
}
// 比较两个 null 结尾字符串（用于 argv 参数匹配）
w32 bEqS(wstring a, wstring b) {
    w32 i = 0;
    while (1) {
        uw8 ca = a[i];
        uw8 cb = b[i];
        if (ca == 0) { if (cb == 0) return 1; return 0; }
        if (ca != cb) return 0;
        i = i + 1;
    }
}
w32 isIS(w8 c) {
    if (c >= 97 && c <= 122) return 1;
    if (c >= 65 && c <= 90) return 1;
    return 0;
}
w32 isIC(w8 c) {
    if (isIS(c)) return 1;
    if (c >= 48 && c <= 57) return 1;
    if (c == 95 || c == 46) return 1;
    return 0;
}
// namebuf 中两段名字是否相同
w32 sameN(w32 a, w32 al, w32 b, w32 bl) {
    if (al != bl) return 0;
    w32 i = 0;
    while (i < al) {
        if (namebuf[a + i] != namebuf[b + i]) return 0;
        i = i + 1;
    }
    return 1;
}
// 捕获一个 import 模块名（t 是指向任意源缓冲的 wstring）并入队；去重后返回 1
w32 enqueueN(wstring t, w32 s, w32 l) {
    if (qTail >= 64) return 0;
    w32 off = nameLen;
    w32 i = 0;
    while (i < l) { namebuf[nameLen] = t[s + i]; nameLen = nameLen + 1; i = i + 1; }
    w32 qi = 0;
    while (qi < qTail) {
        if (sameN(qNameS[qi], qNameL[qi], off, l)) { nameLen = off; return 0; }
        qi = qi + 1;
    }
    qNameS[qTail] = off; qNameL[qTail] = l; qTail = qTail + 1;
    return 1;
}
// 在 text[base..base+len) 搜索 import 语句（跳过 // 注释与 "..." 字符串）
wvoid findImports(wstring t, w32 base, w32 len) {
    w32 i = base;
    w32 end = base + len;
    while (i < end) {
        uw8 c = t[i];
        if (c == 0) break;
        if (c == 47 && i + 1 < end && t[i + 1] == 47) {
            while (i < end && t[i] != 10) i = i + 1;
            continue;
        }
        if (c == 47 && i + 1 < end && t[i + 1] == 42) {
            i = i + 2;
            while (i + 1 < end && !(t[i] == 42 && t[i + 1] == 47)) i = i + 1;
            i = i + 2;
            continue;
        }
        if (c == 34) {
            i = i + 1;
            while (i < end && t[i] != 34) {
                if (t[i] == 92 && i + 1 < end) i = i + 1;
                i = i + 1;
            }
            i = i + 1;
            continue;
        }
        if (isIS(c)) {
            w32 j = i;
            while (j < end && isIC(t[j])) j = j + 1;
            if (j - i == 6 && bEq(t, i, 6, "import")) {
                w32 k = j;
                while (k < end && (t[k] == 32 || t[k] == 9)) k = k + 1;
                w32 m = k;
                while (k < end && isIC(t[k])) k = k + 1;
                if (k > m) enqueueN(t, m, k - m);
                i = k;
                continue;
            }
            i = j;
            continue;
        }
        i = i + 1;
    }
}
// 模块名 → 相对路径（去 std. 前缀、'.'→'/'），存 relbuf
wvoid buildRel(w32 s, w32 l) {
    w32 k = s; w32 n = l;
    if (n >= 4 && namebuf[k] == 115 && namebuf[k + 1] == 116 &&
        namebuf[k + 2] == 100 && namebuf[k + 3] == 46) {
        k = k + 4; n = n - 4;
    }
    rellen = 0;
    w32 i = 0;
    while (i < n) {
        uw8 c = namebuf[k + i];
        if (c == 46) c = 47;
        relbuf[rellen] = c; rellen = rellen + 1; i = i + 1;
    }
}
wvoid apS(wstring s) { w32 i = 0; while (s[i] != 0) { pathbuf[pathlen] = s[i]; pathlen = pathlen + 1; i = i + 1; } }
wvoid apR() { w32 i = 0; while (i < rellen) { pathbuf[pathlen] = relbuf[i]; pathlen = pathlen + 1; i = i + 1; } }
wvoid apB(wstring b, w32 l) { w32 i = 0; while (i < l) { pathbuf[pathlen] = b[i]; pathlen = pathlen + 1; i = i + 1; } }
wvoid apC(w8 c) { pathbuf[pathlen] = c; pathlen = pathlen + 1; }
// 尝试打开 pathbuf 当前路径，读取模块并入队其内部 import；成功返回 1
w32 tryReadMod() {
    wptr f = fopen(pathbuf, "rb");
    if (f == 0) return 0;
    if (mergelen >= 1000000) { fclose(f); return 0; }
    w32 n = fread(mergebuf + mergelen, 1, 1048575 - mergelen, f);
    fclose(f);
    mergelen = mergelen + n;
    mergebuf[mergelen] = 0;
    findImports(mergebuf, mergelen - n, n);
    return 1;
}
// 合并一个模块（含平台目录查找与 exe 目录逐级回退）
w32 mergeOne(w32 s, w32 l) {
    buildRel(s, l);
    // A/B/C：CWD 直查 stdlib/<plat> → stdlib → rel
    pathlen = 0; apS("stdlib/");
    if (platlen > 0) { apB(platbuf, platlen); apC(47); }
    apR(); apS(".w"); pathbuf[pathlen] = 0;
    if (tryReadMod()) return 1;
    pathlen = 0; apS("stdlib/"); apR(); apS(".w"); pathbuf[pathlen] = 0;
    if (tryReadMod()) return 1;
    pathlen = 0; apR(); apS(".w"); pathbuf[pathlen] = 0;
    if (tryReadMod()) return 1;
    // D：可执行文件目录向上逐级回退（1~3 级）
    w32 base = exeDir; w32 lvl = 0;
    while (1) {
        if (base > 0) {
            pathlen = 0; apB(exebuf, base); apS("/stdlib/");
            if (platlen > 0) { apB(platbuf, platlen); apC(47); }
            apR(); apS(".w"); pathbuf[pathlen] = 0;
            if (tryReadMod()) return 1;
            pathlen = 0; apB(exebuf, base); apS("/stdlib/"); apR(); apS(".w"); pathbuf[pathlen] = 0;
            if (tryReadMod()) return 1;
            pathlen = 0; apB(exebuf, base); apC(47); apR(); apS(".w"); pathbuf[pathlen] = 0;
            if (tryReadMod()) return 1;
        }
        lvl = lvl + 1;
        if (lvl >= 3) break;
        while (base > 0 && exebuf[base - 1] != 92 && exebuf[base - 1] != 47) base = base - 1;
        if (base > 0) base = base - 1;
    }
    return 0;
}
// 整体合并：srcbuf(main) 扫描 import → 依次拼接模块 → 追尾 main → 拷回 srcbuf
w32 mergeAll() {
    qHead = 0; qTail = 0; nameLen = 0; mergelen = 0; rellen = 0;
    findImports(srcbuf, 0, srcLen);
    while (qHead < qTail) {
        if (mergeOne(qNameS[qHead], qNameL[qHead]) == 0) {
            printf("import: cannot find module [%u]\n", qHead);
            return 0;
        }
        qHead = qHead + 1;
    }
    w32 i = 0;
    while (i < srcLen && mergelen < 1048575) { mergebuf[mergelen] = srcbuf[i]; mergelen = mergelen + 1; i = i + 1; }
    i = 0;
    while (i < mergelen) { srcbuf[i] = mergebuf[i]; i = i + 1; }
    srcLen = mergelen;
    srcbuf[srcLen] = 0;
    return 1;
}
// 输出路径选择：-o 优先，否则默认文件名
wvoid setOut(wstring defn) {
    if (outlen > 0) {
        w32 i = 0;
        while (i < outlen) { pathbuf[i] = outbuf[i]; i = i + 1; }
        pathlen = outlen;
    } else {
        pathlen = 0;
        w32 i = 0;
        while (defn[i] != 0) { pathbuf[pathlen] = defn[i]; pathlen = pathlen + 1; i = i + 1; }
    }
    pathbuf[pathlen] = 0;
}
@export w32 main(w32 argc, wptr argv) {
    srcLen = 0; nodeCount = 0; tpos = 0; pathlen = 0;
    funcsHead = 0; globlsHead = 0; externsHead = 0; clen = 0; gFirst = 0; objCnt = 0; objMemTop = 0;
    w32 native = 0;
    w32 inputSet = 0;
    exelen = 0; outlen = 0; platlen = 0; exeDir = 0;

    // argv[0] = 可执行文件全路径（stdlib fallback 基准）
    w64 argvBase = w64(argv);
    wstring a0 = wstring(mem64(argvBase));
    while (a0[exelen] != 0 && exelen < 511) { exebuf[exelen] = a0[exelen]; exelen = exelen + 1; }
    exebuf[exelen] = 0;

    // 识别：<input.w> / -native / -o <out> / -platform <name>
    dbg("A\n");
    w32 a = 1;
    while (a < argc) {
        wstring arg = wstring(mem64(argvBase + a * 8));
        dbg("B\n");
        if (bEqS(arg, "-native")) { native = 1; }
        else if (bEqS(arg, "-o")) {
            if (a + 1 < argc) {
                a = a + 1;
                wstring oa = wstring(mem64(argvBase + a * 8));
                outlen = 0;
                while (oa[outlen] != 0 && outlen < 511) { outbuf[outlen] = oa[outlen]; outlen = outlen + 1; }
                outbuf[outlen] = 0;
            }
        }
        else if (bEqS(arg, "-platform")) {
            if (a + 1 < argc) {
                a = a + 1;
                wstring pa = wstring(mem64(argvBase + a * 8));
                platlen = 0;
                while (pa[platlen] != 0 && platlen < 63) { platbuf[platlen] = pa[platlen]; platlen = platlen + 1; }
                platbuf[platlen] = 0;
            }
        }
        else if (bEqS(arg, "-app")) { wosaMode = 1; native = 1; }
        else if (inputSet == 0) {
            pathlen = 0;
            while (arg[pathlen] != 0 && pathlen < 511) { pathbuf[pathlen] = arg[pathlen]; pathlen = pathlen + 1; }
            pathbuf[pathlen] = 0;
            inputSet = 1;
        }
        a = a + 1;
    }

    if (inputSet == 0) {
        printf("usage: wlang <input.w> [-native] [-app] [-o <output>] [-platform win32|linux|native]\n");
        return 1;
    }

    wptr f = fopen(pathbuf, "rb");
    if (f == 0) { printf("cannot open\n"); return 1; }
    w32 total = fread(srcbuf, 1, 1048575, f);
    fclose(f);
    srcLen = total;
    srcbuf[srcLen] = 0;
    dbg("C\n");

    // exe 目录（stdlib fallback 基准）
    {
        w32 i4 = exelen - 1;
        while (i4 >= 0) {
            if (exebuf[i4] == 47 || exebuf[i4] == 92) { exeDir = i4; break; }
            if (i4 == 0) break;
            i4 = i4 - 1;
        }
    }

    // import 文本合并（模块先于 main 拼接，解析为单一源码）
    if (mergeAll() == 0) return 1;
    dbg("D\n");

    ltokenize();
    dbg("E\n");
    parseModuleBody();
    dbg("F\n");
    printf("DIAG nodeCount=%u tkCount=%u srcLen=%u\n", nodeCount, tkCount, srcLen);

    clen = 0;
    if (native == 0) {
        // C 后端：生成 out.c（自举引导路径）
        genModule();

        setOut("out.c");
        wptr fo = fopen(pathbuf, "wb");
        if (fo != 0) {
            w32 written = 0;
            while (written < clen) {
                w32 chunk = clen - written;
                if (chunk > 65536) chunk = 65536;
                w32 w = fwrite(cbuf + written, 1, chunk, fo);
                if (w == 0) break;
                written = written + w;
            }
            fclose(fo);
        }
        printf("generated out.c (%u bytes)\n", clen);
    } else {
        // 裸机后端：WOS 应用映像 / 内核 flat 映像（kernel）/ Windows PE（本机可执行）
        if (wosaMode != 0) {
            genWOSApp();
            setOut("out.wosa");
            wptr fo = fopen(pathbuf, "wb");
            if (fo != 0) {
                w32 written = 0;
                while (written < clen) {
                    w32 chunk = clen - written;
                    if (chunk > 65536) chunk = 65536;
                    w32 w = fwrite(cbuf + written, 1, chunk, fo);
                    if (w == 0) break;
                    written = written + w;
                }
                fclose(fo);
            }
            printf("generated WOS app out.wosa (%u bytes)\n", clen);
        } else if (kernelEnt != 0) {
            genFlat();
            setOut("out.bin");
            wptr fo = fopen(pathbuf, "wb");
            if (fo != 0) {
                w32 written = 0;
                while (written < clen) {
                    w32 chunk = clen - written;
                    if (chunk > 65536) chunk = 65536;
                    w32 w = fwrite(cbuf + written, 1, chunk, fo);
                    if (w == 0) break;
                    written = written + w;
                }
                fclose(fo);
            }
            printf("generated bare-metal flat kernel out.bin (%u bytes) @fixed VMA 0x100000\n", clen);
        } else {
            genNativePE();
            setOut("out.exe");
            wptr fo = fopen(pathbuf, "wb");
            if (fo != 0) {
                w32 written = 0;
                while (written < clen) {
                    w32 chunk = clen - written;
                    if (chunk > 65536) chunk = 65536;
                    w32 w = fwrite(cbuf + written, 1, chunk, fo);
                    if (w == 0) break;
                    written = written + w;
                }
                fclose(fo);
            }
            printf("generated bare-metal PE out.exe (%u bytes)\n", clen);
        }
    }
    return 0;
}