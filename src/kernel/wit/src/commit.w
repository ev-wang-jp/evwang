// wit/src/commit.w -- 提交对象
//
// commit 对象格式（文本，与 git 兼容）：
//   tree <sha1>
//   parent <sha1>        （根提交无此行）
//   author <name> <email> <timestamp> +0000
//   committer <name> <email> <timestamp> +0000
//
//   <message>
//
// tree 对象格式（二进制，与 git 兼容）：
//   每条目 "<mode-ascii> <name>\0<20字节二进制SHA1>"

import std.fs;
import std.time;
import repo;
import object;
import index;
import sha1;
import traverse;

w8 cm_blob[65536];     // tree / commit 组装缓冲
w8 cm_tree[65536];      // HEAD tree 读取缓冲（diff 用）

// HEAD tree 解析结果（并行数组 + arena）
w8 _cm_tp_arena[8192];
w8 _cm_tp_sha_arena[2624];
wstring _cm_tp_paths[64];
wstring _cm_tp_shas[64];
w32 _cm_tp_count = 0;

w32 _cm_cpy(wstring src, wstring dst) {
    w32 i = 0;
    while (src[i] != 0) { dst[i] = src[i]; i = i + 1; }
    dst[i] = 0;
    return i;
}

// 把字节串追加到 cm_blob，返回新长度
w32 _cm_put(w32 n, wstring s) {
    w32 i = 0;
    while (s[i] != 0) {
        cm_blob[n] = s[i];
        n = n + 1;
        i = i + 1;
    }
    return n;
}

// uw64 十进制追加到 cm_blob
w32 _cm_putnum(w32 n, uw64 v) {
    w8 tmp[24];
    w32 k = 0;
    if (v == 0) {
        tmp[0] = '0';
        k = 1;
    }
    while (v > 0) {
        tmp[k] = uw8(v % 10) + 48;
        v = v / 10;
        k = k + 1;
    }
    w32 i = 0;
    while (i < k) {
        cm_blob[n] = tmp[k - 1 - i];
        n = n + 1;
        i = i + 1;
    }
    return n;
}

// 从 index 构建 tree 对象，tree_sha_out 带回哈希
w64 cm_build_tree(wstring tree_sha_out) {
    index_load();
    w32 n = 0;
    w32 i = 0;
    while (i < entry_count) {
        n = _cm_put(n, "100644 ");
        w32 j = 0;
        while (idx_paths[i][j] != 0) {
            cm_blob[n] = idx_paths[i][j];
            n = n + 1;
            j = j + 1;
        }
        cm_blob[n] = 0;
        n = n + 1;
        // index 存的是 hex，tree 要 20 字节二进制
        uw8 bin[20];
        hex_to_bin(idx_shas[i], bin);
        w32 b = 0;
        while (b < 20) {
            cm_blob[n] = bin[b];
            n = n + 1;
            b = b + 1;
        }
        i = i + 1;
    }
    ob_write(OBJ_TREE, cm_blob, n, tree_sha_out);
    return 1;
}

// 在 commit 文本里找 "<key> " 行，把其后 40 位 hex 拷到 out
w32 _cm_scan_field(wstring content, wstring key, wstring out) {
    w32 klen = 0;
    while (key[klen] != 0) { klen = klen + 1; }
    w32 i = 0;
    while (content[i] != 0) {
        w32 match = 1;
        w32 k = 0;
        while (k < klen) {
            if (content[i + k] != key[k]) { match = 0; }
            k = k + 1;
        }
        if (match == 1) {
            w32 q = i + klen;
            w32 j = 0;
            while (j < 40) {
                out[j] = content[q + j];
                j = j + 1;
            }
            out[40] = 0;
            return 1;
        }
        // 跳到下一行
        while (content[i] != 10 && content[i] != 0) { i = i + 1; }
        if (content[i] == 10) { i = i + 1; }
    }
    return 0;
}

// 执行提交
w64 cm_commit(wstring msg) {
    if (rp_require() == 0) { return 1; }
    if (msg == 0 || msg[0] == 0) {
        println("wit: commit message required (wit commit -m \"msg\")");
        return 1;
    }

    w8 tree[41];
    cm_build_tree(tree);

    w8 parent[41];
    w64 has_parent = rp_resolve("HEAD", parent);

    uw64 ts = now_sec();

    w32 n = 0;
    n = _cm_put(n, "tree ");
    n = _cm_put(n, tree);
    n = _cm_put(n, "\n");
    if (has_parent == 1) {
        n = _cm_put(n, "parent ");
        n = _cm_put(n, parent);
        n = _cm_put(n, "\n");
    }
    n = _cm_put(n, "author W Developer <dev@wos.dev> ");
    n = _cm_putnum(n, ts);
    n = _cm_put(n, " +0000\n");
    n = _cm_put(n, "committer W Developer <dev@wos.dev> ");
    n = _cm_putnum(n, ts);
    n = _cm_put(n, " +0000\n\n");
    n = _cm_put(n, msg);
    n = _cm_put(n, "\n");

    w8 csha[41];
    ob_write(OBJ_COMMIT, cm_blob, n, csha);

    w8 br[128];
    if (rp_head_branch(br) == 0) {
        _cm_cpy("refs/heads/master", br);
    }
    rp_update_ref(br, csha);

    w8 line[128];
    w32 t = _cm_cpy("[", line);
    w32 k = 0;
    while (k < 8) {
        line[t] = csha[k];
        t = t + 1;
        k = k + 1;
    }
    line[t] = ']';
    t = t + 1;
    line[t] = ' ';
    t = t + 1;
    t = t + _cm_cpy(msg, line + t);
    line[t] = 0;
    println(line);
    return 0;
}

// 查看提交历史
w64 cmd_log() {
    if (rp_require() == 0) { return 1; }

    w8 sha[41];
    if (rp_resolve("HEAD", sha) == 0) {
        println("wit: your current branch does not have any commits yet");
        return 0;
    }

    w32 guard = 0;
    while (guard < 100) {
        w32 len = ob_read(sha, cm_blob, 65536);
        if (len < 0) { break; }
        wstring content = cm_blob + ob_content_off;

        w8 line[128];
        w32 t = _cm_cpy("commit ", line);
        t = t + _cm_cpy(sha, line + t);
        line[t] = 0;
        println(line);

        // author 行（找 "author " 开头的行整行打印）
        w32 i = 0;
        w32 on_author = 0;
        while (content[i] != 0) {
            if (content[i] == 'a' && content[i + 1] == 'u' && content[i + 2] == 't') {
                on_author = 1;
                i = i + 7;
                break;
            }
            while (content[i] != 10 && content[i] != 0) { i = i + 1; }
            if (content[i] == 10) { i = i + 1; }
        }
        if (on_author == 1) {
            w32 t2 = _cm_cpy("Author: ", line);
            w32 j = 0;
            while (content[i] != 0 && content[i] != 10 && content[i] != 13 && t2 < 110) {
                line[t2] = content[i];
                i = i + 1;
                t2 = t2 + 1;
                j = j + 1;
            }
            line[t2] = 0;
            println(line);
        }

        // 消息：找 "\n\n" 后的第一行
        w32 blank = 0;
        i = 0;
        while (content[i] != 0 && content[i + 1] != 0) {
            if (content[i] == 10 && content[i + 1] == 10) {
                blank = i + 2;
                break;
            }
            i = i + 1;
        }
        if (blank > 0) {
            t = _cm_cpy("    ", line);
            w32 j = blank;
            while (content[j] != 0 && content[j] != 10 && content[j] != 13 && t < 110) {
                line[t] = content[j];
                t = t + 1;
                j = j + 1;
            }
            line[t] = 0;
            println(line);
        }
        println("");

        w8 par[41];
        if (_cm_scan_field(content, "parent ", par) == 0) { break; }
        _cm_cpy(par, sha);
        guard = guard + 1;
    }
    return 0;
}

// 解析 HEAD 的 tree 到并行数组
w32 _cm_load_head_tree() {
    w8 sha[41];
    if (rp_resolve("HEAD", sha) == 0) { return 0; }
    w32 clen = ob_read(sha, cm_blob, 65536);
    if (clen < 0) { return 0; }
    w8 tsha[41];
    if (_cm_scan_field(cm_blob + ob_content_off, "tree ", tsha) == 0) { return 0; }
    w32 tlen = ob_read(tsha, cm_tree, 65536);
    if (tlen < 0) { return 0; }

    _cm_tp_count = 0;
    w32 i = 0;
    while (i < 64) {
        _cm_tp_paths[i] = _cm_tp_arena + i * 128;
        _cm_tp_shas[i] = _cm_tp_sha_arena + i * 41;
        i = i + 1;
    }

    w32 p = ob_content_off;
    w32 end = ob_content_off + tlen;
    while (p < end && _cm_tp_count < 64) {
        // 跳过 mode 数字和空格
        while (cm_tree[p] != ' ') { p = p + 1; }
        p = p + 1;
        // 名字直到 \0
        w32 j = 0;
        while (cm_tree[p] != 0) {
            _cm_tp_paths[_cm_tp_count][j] = cm_tree[p];
            p = p + 1;
            j = j + 1;
        }
        _cm_tp_paths[_cm_tp_count][j] = 0;
        p = p + 1;
        // 20 字节二进制 sha → hex
        w32 b = 0;
        wstring h = "0123456789abcdef";
        while (b < 20) {
            _cm_tp_shas[_cm_tp_count][b * 2] = h[(cm_tree[p] >> 4) & 0xf];
            _cm_tp_shas[_cm_tp_count][b * 2 + 1] = h[cm_tree[p] & 0xf];
            p = p + 1;
            b = b + 1;
        }
        _cm_tp_shas[_cm_tp_count][40] = 0;
        _cm_tp_count = _cm_tp_count + 1;
    }
    return 1;
}

w64 _cm_tp_find(wstring path) {
    w32 i = 0;
    while (i < _cm_tp_count) {
        w32 a = 0;
        w32 same = 1;
        while (path[a] != 0 || _cm_tp_paths[i][a] != 0) {
            if (path[a] != _cm_tp_paths[i][a]) { same = 0; }
            a = a + 1;
        }
        if (same == 1) { return i; }
        i = i + 1;
    }
    return -1;
}

w64 _cm_cmphex(wstring a, wstring b) {
    w32 i = 0;
    while (i < 40) {
        if (a[i] != b[i]) { return 1; }
        i = i + 1;
    }
    return 0;
}

// 查看差异：index vs HEAD tree
w64 cmd_diff() {
    if (rp_require() == 0) { return 1; }
    if (_cm_load_head_tree() == 0) {
        println("No commits yet -- nothing to diff.");
        return 0;
    }
    index_load();
    w8 line[256];
    w32 i = 0;
    w64 printed = 0;
    while (i < entry_count) {
        w32 slot = _cm_tp_find(idx_paths[i]);
        if (slot < 0) {
            w32 t = _cm_cpy("new file:   ", line);
            _cm_cpy(idx_paths[i], line + t);
            println(line);
            printed = 1;
        } else if (_cm_cmphex(idx_shas[i], _cm_tp_shas[slot]) != 0) {
            w32 t = _cm_cpy("modified:   ", line);
            _cm_cpy(idx_paths[i], line + t);
            println(line);
            printed = 1;
        }
        i = i + 1;
    }
    if (printed == 0) {
        println("no differences");
    }
    return 0;
}

// ===================== 完整版 status =====================
// 三段式输出（模拟 git status）：
//   staged    = index vs HEAD tree
//   unstaged  = 工作区 vs index
//   untracked = 工作区有、index 没有

w64 cmd_status() {
    if (rp_require() == 0) { return 1; }

    w8 br[128];
    w8 line[256];
    w32 t = _cm_cpy("On branch ", line);
    if (rp_head_branch(br) == 0) {
        t = t + _cm_cpy("master", line + t);
    } else {
        t = t + _cm_cpy(br + 11, line + t);
    }
    line[t] = 0;
    println(line);
    println("");

    index_load();
    w64 has_head = _cm_load_head_tree();

    w64 has_staged = 0;
    w64 has_unstaged = 0;
    w64 has_untracked = 0;

    // ---- staged 区（index vs HEAD tree）----
    w32 i = 0;
    while (i < entry_count) {
        w32 slot = _cm_tp_find(idx_paths[i]);
        if (slot < 0) {
            w32 tt = _cm_cpy("        new file:   ", line);
            _cm_cpy(idx_paths[i], line + tt);
            line[tt + 128] = 0;
            println(line);
            has_staged = 1;
        } else if (has_head == 1 && _cm_cmphex(idx_shas[i], _cm_tp_shas[slot]) != 0) {
            w32 tt = _cm_cpy("        modified:   ", line);
            _cm_cpy(idx_paths[i], line + tt);
            line[tt + 128] = 0;
            println(line);
            has_staged = 1;
        }
        i = i + 1;
    }
    // deleted: HEAD 有但 index 没有（仅在有 HEAD 时）
    if (has_head == 1) {
        w32 j = 0;
        while (j < _cm_tp_count) {
            if (idx_find(_cm_tp_paths[j]) < 0) {
                w32 tt = _cm_cpy("        deleted:    ", line);
                _cm_cpy(_cm_tp_paths[j], line + tt);
                line[tt + 128] = 0;
                println(line);
                has_staged = 1;
            }
            j = j + 1;
        }
    }
    if (has_staged == 1) {
        println("\nChanges to be committed:");
    }

    // ---- unstaged + untracked（工作区 vs index）----
    w32 nfiles = tr_collect();
    w32 k = 0;
    while (k < nfiles) {
        wstring f = _tr_files[k];
        w32 sslot = idx_find(f);
        if (sslot < 0) {
            w32 tt = _cm_cpy("        ", line);
            _cm_cpy(f, line + tt);
            line[tt + 128] = 0;
            println(line);
            has_untracked = 1;
        } else {
            w32 len = file_read_all(f, cm_blob, 65536);
            if (len > 0) {
                w8 sha[41];
                ob_hash(OBJ_BLOB, cm_blob, len, sha);
                if (_cm_cmphex(sha, idx_shas[sslot]) != 0) {
                    w32 tt = _cm_cpy("        modified:   ", line);
                    _cm_cpy(f, line + tt);
                    line[tt + 128] = 0;
                    println(line);
                    has_unstaged = 1;
                }
            }
        }
        k = k + 1;
    }

    // ---- 汇总 ----
    if (has_staged == 0 && has_unstaged == 0 && has_untracked == 0) {
        println("nothing to commit, working tree clean");
    }
    return 0;
}

// ===================== checkout 还原工作区 =====================
// 从 HEAD 的 tree 把每个 blob 写回磁盘文件
w64 cmd_restore() {
    if (rp_require() == 0) { return 1; }
    if (_cm_load_head_tree() == 0) {
        println("wit: no commits yet -- nothing to restore");
        return 1;
    }
    w32 i = 0;
    w32 restored = 0;
    while (i < _cm_tp_count) {
        w32 clen = ob_read(_cm_tp_shas[i], cm_blob, 65536);
        if (clen > 0) {
            file_write_all(_cm_tp_paths[i], cm_blob + ob_content_off, clen);
            restored = restored + 1;
        }
        i = i + 1;
    }
    w8 line[128];
    w32 t = _cm_cpy("restored ", line);
    w8 tmp[12];
    w32 k2 = 0;
    w32 v = restored;
    if (v == 0) { tmp[0] = '0'; k2 = 1; }
    while (v > 0) {
        tmp[k2] = uw8(v % 10) + 48;
        v = v / 10;
        k2 = k2 + 1;
    }
    while (k2 > 0) {
        k2 = k2 - 1;
        line[t] = tmp[k2];
        t = t + 1;
    }
    line[t] = 0;
    println(line);
    return 0;
}

// ===================== reset =====================
// wit reset → 清空暂存区（unstage all）
w64 cmd_reset() {
    if (rp_require() == 0) { return 1; }
    index_load();
    entry_count = 0;
    index_save();
    println("Unstaged all changes");
    return 0;
}