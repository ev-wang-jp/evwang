// wit/src/repo.w -- 仓库结构
//
// wit 仓库布局（对标 .git/，但更扁平）：
//
//   .wit/
//   ├── HEAD              当前分支引用（"ref: refs/heads/<name>"）
//   ├── objects/          内容寻址对象库
//   │   └── <2-char>/     SHA1 前两位作目录，对象裸存（zlib 待补）
//   ├── refs/
//   │   ├── heads/        分支指针（文件内容 = 40 位 SHA1）
//   │   └── tags/         标签
//   ├── index             暂存区（wit 自定义文本格式）
//   └── config            仓库配置
//
// 为什么不向上遍历父目录：cwd 已确定是仓库根，先按 cwd 定位；
// 向上查找留给后续版本。

import std.fs;

w8 _rp_scratch[260];   // 可变路径缓冲（mkdir_r 会原地改写输入）

w32 _rp_len(wstring s) {
    w32 i = 0;
    while (s[i] != 0) { i = i + 1; }
    return i;
}

w32 _rp_cpy(wstring src, wstring dst) {
    w32 i = 0;
    while (src[i] != 0) { dst[i] = src[i]; i = i + 1; }
    dst[i] = 0;
    return i;
}

w32 _rp_cat(wstring src, wstring dst) {
    w32 n = _rp_len(dst);
    w32 i = 0;
    while (src[i] != 0) { dst[n + i] = src[i]; i = i + 1; }
    dst[n + i] = 0;
    return n + i;
}

w64 _rp_eq(wstring a, wstring b) {
    w32 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    return (a[i] == 0 && b[i] == 0) ? 1 : 0;
}

// 在可变缓冲上调用 mkdir_r（字面量可能在只读区，不能直接传）
wvoid _rp_mkdir(wstring lit) {
    _rp_cpy(lit, _rp_scratch);
    mkdir_r(_rp_scratch);
}

// 检查是否在 wit 仓库内
w64 rp_locate() {
    if (file_exists(".wit/HEAD") == 1) { return 1; }
    return 0;
}

// 命令入口前置校验，失败已打印错误
w64 rp_require() {
    if (rp_locate() == 1) { return 1; }
    println("wit: not a wit repository (or any of the parent directories): .wit");
    return 0;
}

// 初始化新仓库
w64 cmd_init() {
    if (rp_locate() == 1) {
        println("wit: repository already initialized");
        return 0;
    }
    _rp_mkdir(".wit");
    _rp_mkdir(".wit/objects");
    _rp_mkdir(".wit/refs");
    _rp_mkdir(".wit/refs/heads");
    _rp_mkdir(".wit/refs/tags");

    _rp_cpy("ref: refs/heads/master\n", _rp_scratch);
    file_write_all(".wit/HEAD", _rp_scratch, 24);
    _rp_cpy("[user]\nname = W Developer\nemail = dev@wos.dev\n", _rp_scratch);
    file_write_all(".wit/config", _rp_scratch, 45);
    file_write_all(".wit/index", "", 0);

    println("Initialized empty wit repository in .wit/");
    return 0;
}

// 读 HEAD，剥掉 "ref: " 前缀和换行，out 得到 "refs/heads/<name>"
w64 rp_head_branch(wstring out) {
    w8 buf[256];
    w32 got = file_read_all(".wit/HEAD", buf, 256);
    if (got <= 0) { return 0; }
    w32 i = 0;
    // 跳过 "ref:"
    while (buf[i] != 0 && buf[i] != ' ') { i = i + 1; }
    while (buf[i] == ' ') { i = i + 1; }
    w32 j = 0;
    while (buf[i] != 0 && buf[i] != 10 && buf[i] != 13) {
        out[j] = buf[i];
        i = i + 1;
        j = j + 1;
    }
    out[j] = 0;
    if (j == 0) { return 0; }
    return 1;
}

w64 _rp_is_hex40(wstring s) {
    w32 i = 0;
    while (i < 40) {
        w8 c = s[i];
        w64 digit = (c >= 48 && c <= 57) ? 1 : 0;
        w64 letter = (c >= 97 && c <= 102) ? 1 : 0;
        if (digit == 0 && letter == 0) { return 0; }
        i = i + 1;
    }
    if (s[40] != 0) { return 0; }
    return 1;
}

// 解析名字到 40 位 SHA1：HEAD / refs/* / 分支名 / 40hex 本身
w64 rp_resolve(wstring name, wstring sha_out) {
    if (_rp_eq(name, "HEAD") == 1) {
        w8 br[128];
        if (rp_head_branch(br) == 0) { return 0; }
        return rp_resolve(br, sha_out);
    }
    if (_rp_is_hex40(name) == 1) {
        _rp_cpy(name, sha_out);
        return 1;
    }
    w8 path[256];
    if (name[0] == 'r' && name[1] == 'e' && name[2] == 'f' && name[3] == 's') {
        _rp_cpy(".wit/", path);
        _rp_cat(name, path);
    } else {
        _rp_cpy(".wit/refs/heads/", path);
        _rp_cat(name, path);
    }
    w8 buf[64];
    w32 got = file_read_all(path, buf, 64);
    if (got <= 0) { return 0; }
    w32 i = 0;
    w32 j = 0;
    while (buf[i] != 0 && buf[i] != 10 && buf[i] != 13) {
        sha_out[j] = buf[i];
        i = i + 1;
        j = j + 1;
    }
    sha_out[j] = 0;
    if (j < 40) { return 0; }
    return 1;
}

// 写分支指针：refpath 形如 "refs/heads/master"
w64 rp_update_ref(wstring refpath, wstring sha40) {
    w8 path[256];
    _rp_cpy(".wit/", path);
    _rp_cat(refpath, path);
    w32 n = _rp_cpy(sha40, _rp_scratch);
    _rp_scratch[n] = 10;
    _rp_scratch[n + 1] = 0;
    file_write_all(path, _rp_scratch, n + 1);
    return 0;
}