// wit/src/branch.w -- 分支管理
//
// 分支 = .wit/refs/heads/<name> 文件，内容为该分支最新提交的 SHA1。
// HEAD 文件记录当前所在分支："ref: refs/heads/<name>"

import std.fs;
import repo;
import commit;

w8 _br_scratch[260];

w32 _br_cpy(wstring src, wstring dst) {
    w32 i = 0;
    while (src[i] != 0) { dst[i] = src[i]; i = i + 1; }
    dst[i] = 0;
    return i;
}

// 列出所有分支（遍历 .wit/refs/heads/，当前分支前加 *）
w64 branch_list() {
    if (rp_require() == 0) { return 1; }
    w8 cur[128];
    wstring cur_name = "master";
    if (rp_head_branch(cur) == 1) { cur_name = cur + 11; }

    w32 h = dir_open(".wit/refs/heads/");
    if (h == 0) {
        w8 line[160];
        w32 t = _br_cpy("* ", line);
        _br_cpy(cur_name, line + t);
        println(line);
        return 0;
    }
    w8 name[260];
    w8 line[160];
    while (1) {
        w32 r = dir_next(h, name, 260);
        if (r == 0) { break; }
        w32 same = 1;
        w32 i = 0;
        while (name[i] != 0 || cur_name[i] != 0) {
            if (name[i] != cur_name[i]) { same = 0; }
            i = i + 1;
        }
        if (same == 1) { line[0] = 42; line[1] = 32; }
        else { line[0] = 32; line[1] = 32; }
        line[2] = 0;
        _br_cpy(name, line + 2);
        println(line);
    }
    dir_close(h);
    return 0;
}

// 创建新分支
w64 branch_create(wstring name) {
    if (rp_require() == 0) { return 1; }
    if (name == 0 || name[0] == 0) {
        println("wit: usage: wit branch <name>");
        return 1;
    }
    w8 sha[41];
    if (rp_resolve("HEAD", sha) == 0) {
        println("wit: cannot create branch until first commit");
        return 1;
    }
    w8 path[256];
    _br_cpy(".wit/refs/heads/", path);
    w32 i = 0;
    while (name[i] != 0) {
        path[17 + i] = name[i];
        i = i + 1;
    }
    path[17 + i] = 0;

    w32 n = _br_cpy(sha, _br_scratch);
    _br_scratch[n] = 10;
    _br_scratch[n + 1] = 0;
    file_write_all(path, _br_scratch, n + 1);

    w8 line[160];
    w32 t = _br_cpy("created branch: ", line);
    _br_cpy(name, line + t);
    println(line);
    return 0;
}

// 切换分支：移动 HEAD 后自动还原工作区到该分支的 tree
w64 cmd_checkout(wstring name) {
    if (rp_require() == 0) { return 1; }
    if (name == 0 || name[0] == 0) {
        println("wit: usage: wit checkout <branch>");
        return 1;
    }
    w8 sha[41];
    if (rp_resolve(name, sha) == 0) {
        w8 line[160];
        w32 t = _br_cpy("wit: invalid reference: ", line);
        _br_cpy(name, line + t);
        println(line);
        return 1;
    }

    w32 n = _br_cpy("ref: refs/heads/", _br_scratch);
    w32 i = 0;
    while (name[i] != 0) {
        _br_scratch[n] = name[i];
        n = n + 1;
        i = i + 1;
    }
    _br_scratch[n] = 10;
    _br_scratch[n + 1] = 0;
    file_write_all(".wit/HEAD", _br_scratch, n + 1);

    w8 line[160];
    w32 t = _br_cpy("switched to branch: ", line);
    _br_cpy(name, line + t);
    println(line);
    cmd_restore();
    return 0;
}

w64 cmd_branch(wstring args) {
    if (args == 0 || args[0] == 0) {
        return branch_list();
    }
    return branch_create(args);
}