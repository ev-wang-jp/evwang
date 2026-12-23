// std/fs.w — 标准库：文件系统（跨平台，统一由 _runtime_shim.c 实现）

@extern w32 w_plat_fopen(wstring path, wstring mode);
@extern w32 w_plat_fread(w32 h, wstring buf, w32 n);
@extern w32 w_plat_fwrite(w32 h, wstring buf, w32 n);
@extern w32 w_plat_fclose(w32 h);
@extern w32 w_plat_fseek(w32 h, w64 off, w32 whence);
@extern w64 w_plat_ftell(w32 h);
@extern w32 w_plat_remove(wstring path);
@extern w32 w_plat_rename(wstring from, wstring to);
@extern w32 w_plat_getcwd(wstring buf, w32 sz);
@extern w32 w_plat_chdir(wstring path);
@extern w32 w_plat_mkdir(wstring path);
@extern w32 w_plat_opendir(wstring path);
@extern w32 w_plat_readdir(w32 h, wstring namebuf, w32 namesz);
@extern w32 w_plat_closedir(w32 h);
@extern w32 w_zlib_compress(wstring src, w32 srclen, wstring dst, w32 dstcap);
@extern w32 w_zlib_decompress(wstring src, w32 srclen, wstring dst, w32 dstcap);

// 目录遍历状态（shim 返回的 handle 是平台相关的，W 层只管 opaque）
w32 _DIR = 0;

// 打开文件（读），成功返回 handle，失败 0
w32 file_open(wstring path) {
    if (path == 0) return 0;
    return w_plat_fopen(path, "rb");
}

// 打开文件（写，截断）
w32 file_open_write(wstring path) {
    if (path == 0) return 0;
    return w_plat_fopen(path, "wb");
}

// 打开文件（追加）
w32 file_open_append(wstring path) {
    if (path == 0) return 0;
    return w_plat_fopen(path, "ab");
}

// 读文件，返回实际字节数（0=EOF，-1=错误）
w32 file_read(w32 h, wstring buf, w32 n) {
    if (h == 0) return -1;
    return w_plat_fread(h, buf, n);
}

// 写文件，返回实际写入字节数
w32 file_write(w32 h, wstring buf, w32 n) {
    if (h == 0) return -1;
    return w_plat_fwrite(h, buf, n);
}

// 关闭文件，成功 0 失败 -1
w32 file_close(w32 h) {
    if (h == 0) return -1;
    return w_plat_fclose(h);
}

// 文件是否存在（1/0）
w32 file_exists(wstring path) {
    if (path == 0) return 0;
    w32 h = file_open(path);
    if (h == 0) return 0;
    file_close(h);
    return 1;
}

// 是否目录（1/0），不存在返回 0
// 用 opendir 探测：能打开成目录则为真
w32 is_dir(wstring path) {
    if (path == 0) return 0;
    w32 h = w_plat_opendir(path);
    if (h == 0) return 0;
    w_plat_closedir(h);
    return 1;
}

// 删除文件，成功 0 失败 -1
w32 file_delete(wstring path) {
    if (path == 0) return -1;
    return w_plat_remove(path);
}

// 重命名/移动，成功 0 失败 -1
w32 file_rename(wstring from, wstring to) {
    if (from == 0 || to == 0) return -1;
    return w_plat_rename(from, to);
}

// 创建目录，成功 0 失败 -1
w32 mkdir1(wstring path) {
    if (path == 0) return -1;
    return w_plat_mkdir(path);
}

// 逐级创建目录
w32 mkdir_r(wstring path) {
    if (path == 0) return -1;
    w32 i = 0;
    while (path[i] != 0) {
        i = i + 1;
        if (path[i] == 0) break;
        if (path[i] == 47 || path[i] == 92) {
            path[i] = 0;
            if (is_dir(path) == 0) {
                w_plat_mkdir(path);
            }
            path[i] = 47;
        }
    }
    if (is_dir(path) == 0) {
        return w_plat_mkdir(path);
    }
    return 0;
}

// 当前工作目录写入 buf，成功返回字符数
w32 cwd(wstring buf, w32 size) {
    if (size == 0) return 0;
    return w_plat_getcwd(buf, size);
}

// 切换目录，成功 0 失败 -1
w32 chdir(wstring path) {
    if (path == 0) return -1;
    return w_plat_chdir(path);
}

// 读取整个文件到调用方缓冲（>0 字节数，0 空/失败，-2 超空间）
w32 file_read_all(wstring path, wstring buf, w32 size) {
    if (path == 0 || size == 0) return 0;
    w32 h = file_open(path);
    if (h == 0) return 0;
    w32 got = file_read(h, buf, size - 1);
    file_close(h);
    if (got < 0) got = 0;
    buf[got] = 0;
    return got;
}

// 写整个 buf 到文件（覆盖）
w32 file_write_all(wstring path, wstring buf, w32 size) {
    if (path == 0) return -1;
    w32 h = file_open_write(path);
    if (h == 0) return -1;
    w32 done = file_write(h, buf, size);
    file_close(h);
    return done;
}

// 打开目录，成功返回 handle，失败 0
w32 dir_open(wstring path) {
    if (path == 0) return 0;
    return w_plat_opendir(path);
}

// 读下一个条目名到 namebuf（自带结束符），返回值：
//   0 = 没有更多了
//   1 = 条目是普通文件
//   3 = 条目是目录（bit0=有条目, bit1=目录）
w32 dir_next(w32 h, wstring namebuf, w32 namesz) {
    if (h == 0) return 0;
    return w_plat_readdir(h, namebuf, namesz);
}

// 关闭目录
w32 dir_close(w32 h) {
    if (h == 0) return 0;
    return w_plat_closedir(h);
}