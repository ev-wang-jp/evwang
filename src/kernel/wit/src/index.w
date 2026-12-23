// wit/src/index.w -- 暂存区
//
// index 是 wit 自定义文本格式（git 二进制 index 暂未实现），
// 每行一条："100644 <40位SHA1> <路径>\n"
//
// 内存中用并行数组 + arena 存储（W 无结构/二维数组，参照骨架惯例）。

import std.fs;
import repo;
import object;
import traverse;

w64 IDX_MAX = 512;
w64 entry_count = 0;

// arena：512 条 × 128 字节路径
w8 idx_arena[65536];
// arena：512 条 × 41 字节 sha
w8 idx_sha_arena[20992];
wstring idx_paths[512];
wstring idx_shas[512];

w8 idx_file[65536];    // index 文件内容
w8 idx_blob[65536];    // 暂存文件读取缓冲
w8 idx_save_buf[65536]; // index 序列化缓冲（全局，避免 64KB 栈分配）

w32 _idx_cpy(wstring src, wstring dst) {
    w32 i = 0;
    while (src[i] != 0) { dst[i] = src[i]; i = i + 1; }
    dst[i] = 0;
    return i;
}

w64 _idx_eq(wstring a, wstring b) {
    w32 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    return (a[i] == 0 && b[i] == 0) ? 1 : 0;
}

w32 _idx_line(wstring buf, w32 pos) {
    while (buf[pos] != 0 && buf[pos] != 10 && buf[pos] != 13) {
        pos = pos + 1;
    }
    return pos;
}

// 加载 index 文件到内存并行数组
w64 index_load() {
    entry_count = 0;
    w32 i = 0;
    while (i < 512) {
        idx_paths[i] = idx_arena + i * 128;
        idx_shas[i] = idx_sha_arena + i * 41;
        i = i + 1;
    }
    w32 got = file_read_all(".wit/index", idx_file, 65536);
    if (got <= 0) { return 0; }

    w32 p = 0;
    while (p < got && entry_count < 512) {
        // 跳过 mode（"100644 "）
        w32 sp = p;
        while (idx_file[sp] != 0 && idx_file[sp] != ' ') { sp = sp + 1; }
        sp = sp + 1;
        // 40 位 sha
        w32 k = 0;
        while (k < 40) {
            idx_shas[entry_count][k] = idx_file[sp + k];
            k = k + 1;
        }
        idx_shas[entry_count][40] = 0;
        w32 q = sp + 40;
        while (idx_file[q] == ' ') { q = q + 1; }
        // 路径
        k = 0;
        while (idx_file[q] != 0 && idx_file[q] != 10 && idx_file[q] != 13) {
            idx_paths[entry_count][k] = idx_file[q];
            q = q + 1;
            k = k + 1;
        }
        idx_paths[entry_count][k] = 0;
        entry_count = entry_count + 1;
        p = _idx_line(idx_file, q);
        if (idx_file[p] == 10) { p = p + 1; }
    }
    return 0;
}

// 把单行 "100644 <sha> <path>\n" 追加到 buf，返回新长度
w32 _idx_emit(wstring buf, w32 n, w32 slot) {
    wstring m = "100644 ";
    w32 i = 0;
    while (m[i] != 0) { buf[n] = m[i]; n = n + 1; i = i + 1; }
    i = 0;
    while (idx_shas[slot][i] != 0) { buf[n] = idx_shas[slot][i]; n = n + 1; i = i + 1; }
    buf[n] = ' ';
    n = n + 1;
    i = 0;
    while (idx_paths[slot][i] != 0) { buf[n] = idx_paths[slot][i]; n = n + 1; i = i + 1; }
    buf[n] = 10;
    n = n + 1;
    return n;
}

// 保存内存 index 到文件
w64 index_save() {
    w32 n = 0;
    w32 i = 0;
    while (i < entry_count) {
        n = _idx_emit(idx_save_buf, n, i);
        i = i + 1;
    }
    file_write_all(".wit/index", idx_save_buf, n);
    return 0;
}

w32 idx_find(wstring path) {
    w32 i = 0;
    while (i < entry_count) {
        if (_idx_eq(path, idx_paths[i]) == 1) { return i; }
        i = i + 1;
    }
    return -1;
}

// 把单个文件 stage 进 index（读文件→写 blob→更新 index 行）
// 调用前须已 index_load()。成功 0。
w64 _idx_stage_file(wstring filepath) {
    w32 len = file_read_all(filepath, idx_blob, 65536);
    if (len <= 0) { return 1; }
    w8 sha[41];
    ob_write(OBJ_BLOB, idx_blob, len, sha);
    w32 slot = idx_find(filepath);
    if (slot < 0) {
        if (entry_count >= 512) { return 1; }
        slot = entry_count;
        entry_count = entry_count + 1;
    }
    _idx_cpy(sha, idx_shas[slot]);
    _idx_cpy(filepath, idx_paths[slot]);
    return 0;
}

// 添加文件到暂存区
//   wit add <file>   暂存单个文件
//   wit add .        递归暂存整个工作区（跳过 .wit/）
w64 cmd_add(wstring filepath) {
    if (rp_require() == 0) { return 1; }
    if (filepath == 0 || filepath[0] == 0) {
        println("wit: usage: wit add <file> | wit add .");
        return 1;
    }

    index_load();

    // add . → 递归全量暂存
    if (filepath[0] == '.' && filepath[1] == 0) {
        w32 n = tr_collect();
        w32 i = 0;
        while (i < n) {
            _idx_stage_file(_tr_files[i]);
            i = i + 1;
        }
        index_save();
        w8 line[128];
        w32 t = _idx_cpy("staged ", line);
        // n → 十进制（手撸，stdlib 的 itoa 是 w32 有符号，这里 n 是 w32 正数）
        w8 tmp[12];
        w32 k = 0;
        w32 v = n;
        if (v == 0) { tmp[0] = '0'; k = 1; }
        while (v > 0) {
            tmp[k] = uw8(v % 10) + 48;
            v = v / 10;
            k = k + 1;
        }
        while (k > 0) {
            k = k - 1;
            line[t] = tmp[k];
            t = t + 1;
        }
        line[t] = 0;
        println(line);
        return 0;
    }

    // 单文件
    if (_idx_stage_file(filepath) != 0) {
        println("wit: cannot read file");
        return 1;
    }
    index_save();

    w8 line[256];
    w32 t = _idx_cpy("staged '", line);
    t = t + _idx_cpy(filepath, line + t);
    line[t] = 39;
    line[t + 1] = 0;
    println(line);
    return 0;
}

// wit rm <file>：从暂存区删除该条目并删除工作区文件
w64 cmd_rm(wstring filepath) {
    if (rp_require() == 0) { return 1; }
    if (filepath == 0 || filepath[0] == 0) {
        println("wit: usage: wit rm <file>");
        return 1;
    }
    index_load();
    w32 slot = idx_find(filepath);
    if (slot < 0) {
        println("wit: path did not match any staged file");
        return 1;
    }
    w32 last = entry_count - 1;
    if (slot != last) {
        _idx_cpy(idx_paths[last], idx_paths[slot]);
        _idx_cpy(idx_shas[last], idx_shas[slot]);
    }
    entry_count = entry_count - 1;
    index_save();
    file_delete(filepath);

    w8 line[256];
    w32 t = _idx_cpy("removed '", line);
    t = t + _idx_cpy(filepath, line + t);
    line[t] = 39;
    line[t + 1] = 0;
    println(line);
    return 0;
}