// wit/src/traverse.w -- 工作区递归扫描
//
// 从当前目录递归收集所有被跟踪的文件（相对路径），
// 跳过 .wit/ 以及 . / .. 。这是 add . / status / checkout 的基础。
//
// 实现：W 语言栈深度不可控，故用显式目录栈做迭代遍历，避免递归爆栈。
// 路径全部存入全局 arena（无动态分配），文件名指针并行数组。

import std.fs;

w8 _tr_arena[65536];       // 路径存储区
w32 _tr_arena_used = 0;
wstring _tr_files[256];    // 每个元素指向 arena 内的一条相对路径
w32 _tr_count = 0;
wstring _tr_stack[16];      // 待扫描目录栈（每个元素指向 arena）
w32 _tr_sp = 0;
w8 _tr_path[520];           // 路径拼装缓冲
w8 _tr_ignore[4096];        // .witignore 文件内容

// 把 s 拷入 arena，返回指向其内部的指针
wstring _tr_store(wstring s) {
    w32 start = _tr_arena_used;
    w32 i = 0;
    while (s[i] != 0) {
        _tr_arena[_tr_arena_used] = s[i];
        _tr_arena_used = _tr_arena_used + 1;
        i = i + 1;
    }
    _tr_arena[_tr_arena_used] = 0;
    _tr_arena_used = _tr_arena_used + 1;
    return _tr_arena + start;
}

// 跳过 "." ".." ".wit"
w32 _tr_skip(wstring name) {
    if (name[0] == '.' && name[1] == 0) { return 1; }
    if (name[0] == '.' && name[1] == '.' && name[2] == 0) { return 1; }
    if (name[0] == '.' && name[1] == 'w' && name[2] == 'i' && name[3] == 't' && name[4] == 0) { return 1; }
    return 0;
}

// 读 .witignore 到全局缓冲（不存在则清空）
wvoid _tr_load_ignore() {
    w32 got = file_read_all(".witignore", _tr_ignore, 4096);
    if (got <= 0) { _tr_ignore[0] = 0; }
}

// 路径是否被 .witignore 命中（子串匹配，跳过空行与 # 注释）
w32 _tr_ignored(wstring path) {
    w32 p = 0;
    while (_tr_ignore[p] != 0) {
        if (_tr_ignore[p] == 10 || _tr_ignore[p] == 13) { p = p + 1; continue; }
        if (_tr_ignore[p] == 35) {
            while (_tr_ignore[p] != 0 && _tr_ignore[p] != 10) { p = p + 1; }
            continue;
        }
        w32 start = p;
        while (_tr_ignore[p] != 0 && _tr_ignore[p] != 10 && _tr_ignore[p] != 13) { p = p + 1; }
        w32 end = p;
        w32 i = 0;
        while (path[i] != 0) {
            w32 j = start;
            w32 match = 1;
            w32 k = 0;
            while (j < end) {
                if (path[i + k] != _tr_ignore[j]) { match = 0; }
                j = j + 1;
                k = k + 1;
            }
            if (match == 1) { return 1; }
            i = i + 1;
        }
    }
    return 0;
}

// 从工作区根递归收集文件，返回文件数
w32 tr_collect() {
    _tr_count = 0;
    _tr_arena_used = 0;
    _tr_sp = 0;
    _tr_load_ignore();
    _tr_stack[_tr_sp] = _tr_store(".");
    _tr_sp = _tr_sp + 1;

    while (_tr_sp > 0) {
        _tr_sp = _tr_sp - 1;
        wstring dir = _tr_stack[_tr_sp];

        w32 base_len = 0;
        while (dir[base_len] != 0) { base_len = base_len + 1; }
        w32 is_root = 0;
        if (base_len == 1 && dir[0] == '.') { is_root = 1; }

        w32 h = dir_open(dir);
        if (h == 0) { continue; }

        w8 name[260];
        while (1) {
            w32 r = dir_next(h, name, 260);
            if (r == 0) { break; }
            if (_tr_skip(name) == 1) { continue; }

            w32 ci = 0;
            if (is_root == 0) {
                w32 k = 0;
                while (k < base_len) {
                    _tr_path[ci] = dir[k];
                    ci = ci + 1;
                    k = k + 1;
                }
                _tr_path[ci] = '/';
                ci = ci + 1;
            }
            w32 k2 = 0;
            while (name[k2] != 0) {
                _tr_path[ci] = name[k2];
                ci = ci + 1;
                k2 = k2 + 1;
            }
            _tr_path[ci] = 0;

            if (_tr_ignored(_tr_path) == 1) { continue; }

            if ((r & 2) != 0) {
                if (_tr_sp < 16) {
                    _tr_stack[_tr_sp] = _tr_store(_tr_path);
                    _tr_sp = _tr_sp + 1;
                }
            } else {
                if (_tr_count < 256) {
                    _tr_files[_tr_count] = _tr_store(_tr_path);
                    _tr_count = _tr_count + 1;
                }
            }
        }
        dir_close(h);
    }
    return _tr_count;
}