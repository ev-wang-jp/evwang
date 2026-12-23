// src/kernel/os/user/shell.w -- WOS 用户态 Shell（无 GUI 前端进程）
//
// 进程分类：前端进程 · 无 GUI（对应执行体 PROC_FRONT_TUI）。
// 编译（由构建脚本产出 WOSA 映像，开机由进程管理器 app_launch 启动）：
//     wlang shell.w -app -o shell.wosa
//
// 说明：shell 不再作为内核态任务常驻，而是编译为 WOSA 应用映像，
//       作为系统的第一个无 GUI 前端进程被加载到用户地址空间运行，
//       所有能力都通过 std.wos 封装的 int 0x80 系统调用获取。
import std.wos;

// ext2 inode 类型（与执行体文件系统管理器 fs.w 保持一致）
w64 IFT_DIR = 1;
w64 IFT_REG = 2;

// 错误码约定（与执行体 fs.w 保持一致）
w64 ERR_NOENT = 1;

// ---- 字符串辅助（用户态无内核 kstr_eq，自行实现） ----
w64 sh_strlen(wstring s) {
    w64 n = 0;
    while (s[n] != 0) { n = n + 1; }
    return n;
}

// 全等比较
w64 sh_streq(wstring a, wstring b) {
    w64 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) { return 0; }
        i = i + 1;
    }
    if (a[i] != b[i]) { return 0; }
    return 1;
}

// 前缀匹配（命令分派用）
w64 sh_prefix(wstring line, wstring s) {
    w64 i = 0;
    while (s[i] != 0) {
        if (line[i] != s[i]) { return 0; }
        i = i + 1;
    }
    return 1;
}

// 十进制数转字符串（非负整数）
w64 sh_atoi(wstring s) {
    w64 v = 0;
    w64 i = 0;
    while (s[i] != 0 && s[i] >= '0' && s[i] <= '9') {
        v = v * 10 + (s[i] - 48);
        i = i + 1;
    }
    return v;
}

// 输出十进制数
wvoid sh_dec(w64 v) {
    w8 t[24];
    w64 k = 0;
    if (v == 0) {
        t[0] = '0'; t[1] = 0;
        wos_priw_len(t, 1);
        return;
    }
    while (v > 0) {
        t[k] = 48 + (v % 10);
        k = k + 1;
        v = v / 10;
    }
    w64 i = 0;
    while (i < k / 2) {
        w8 c = t[i];
        t[i] = t[k - 1 - i];
        t[k - 1 - i] = c;
        i = i + 1;
    }
    t[k] = 0;
    wos_priw_len(t, k);
}

// 输出字符串（不带换行）
wvoid sh_puts(wstring s) {
    wos_priw_len(s, sh_strlen(s));
}

// ---- 命令实现 ----
wvoid cmd_ls() {
    w64 fd = wos_open("/", 0);
    if (fd >= 0xFFFFFFFFFFFFFF00) {
        sh_puts("ls: no fs\n");
        return;
    }
    w64 k = 0;
    w64 found = 0;
    while (1) {
        w8 name[64];
        w64 ino = wos_readdir(fd, k, name);
        if (ino == 0) { break; }
        sh_puts("  ");
        sh_puts(name);
        sh_puts("\n");
        k = k + 1;
        found = 1;
    }
    if (found == 0) {
        sh_puts("  (empty)\n");
    }
    wos_close(fd);
}

wvoid cmd_cat(wstring path) {
    w64 fd = wos_open(path, 0);
    if (fd >= 0xFFFFFFFFFFFFFF00) {
        sh_puts("cat: open fail\n");
        return;
    }
    while (1) {
        w8 buf[1024];
        w64 n = wos_fread(fd, buf, 1024);
        if (n == 0) { break; }
        wos_priw_len(buf, n);
    }
    sh_puts("\n");
    wos_close(fd);
}

wvoid cmd_echo(wstring args) {
    sh_puts(args);
    sh_puts("\n");
}

wvoid cmd_create(wstring path, w64 type) {
    w64 r = wos_create(path, type);
    if (r == 0) { sh_puts("ok\n"); }
    else { sh_puts("create fail\n"); }
}

wvoid cmd_rm(wstring path) {
    w64 r = wos_unlink(path);
    if (r == 0) { sh_puts("ok\n"); }
    else { sh_puts("rm fail\n"); }
}

wvoid cmd_cfg_set(wstring args) {
    w8 key[64];
    w8 val[128];
    w64 i = 0;
    while (args[i] != 0 && args[i] != ' ' && i < 63) {
        key[i] = args[i];
        i = i + 1;
    }
    key[i] = 0;
    if (args[i] == 0) {
        sh_puts("usage: cfg-set <key> <value>\n");
        return;
    }
    w64 j = 0;
    while (args[i + 1 + j] != 0 && j < 127) {
        val[j] = args[i + 1 + j];
        j = j + 1;
    }
    val[j] = 0;
    if (wos_cfg_set(key, val) == 0) { sh_puts("ok\n"); }
    else { sh_puts("cfg-set fail\n"); }
}

wvoid cmd_cfg_get(wstring key) {
    w8 buf[256];
    w64 n = wos_cfg_get(key, buf, 256);
    if (n == ERR_NOENT) {
        sh_puts("(none)\n");
        return;
    }
    sh_puts(buf);
    sh_puts("\n");
}

wvoid cmd_spawn(wstring app) {
    w64 tid = wos_spawn(app);
    if (tid == 0xFFFFFFFFFFFFFFFF) {
        sh_puts("spawn fail\n");
        return;
    }
    sh_puts("spawned tid=");
    sh_dec(tid);
    sh_puts("\n");
}

wvoid cmd_sleep(wstring args) {
    w64 ms = sh_atoi(args);
    wos_sleep(ms);
    sh_puts("ok\n");
}

// 与 wnet 网络服务进程通信（经 IPC 消息队列）
wvoid cmd_net(wstring args) {
    if (sh_streq(args, "status")) {
        w8 buf[256];
        w64 n = wos_wnet_status(buf, 256);
        if (n > 0) {
            sh_puts(buf);
            sh_puts("\n");
        } else {
            sh_puts("wnet: no response\n");
        }
        return;
    }
    if (sh_prefix(args, "add ")) {
        w8 path[64];
        w8 content[256];
        w64 i = 4;
        w64 p = 0;
        while (args[i] != 0 && args[i] != ' ' && p < 63) {
            path[p] = args[i];
            p = p + 1;
            i = i + 1;
        }
        path[p] = 0;
        if (args[i] == ' ') { i = i + 1; }
        w64 c = 0;
        while (args[i] != 0 && c < 255) {
            content[c] = args[i];
            c = c + 1;
            i = i + 1;
        }
        content[c] = 0;
        if (wos_wnet_route_add(path, content) == 1) {
            sh_puts("route queued\n");
        } else {
            sh_puts("route add fail\n");
        }
        return;
    }
    sh_puts("usage: net status | net add <path> <content>\n");
}

wvoid sh_exec(wstring line) {
    if (sh_streq(line, "help")) {
        sh_puts("commands: help | ls | cat <p> | echo <t> | touch <p> | mkdir <p> | rm <p> | cfg-set <k> <v> | cfg-get <k> | spawn <app> | sleep <ms> | net status | net add <p> <c> | exit\n");
    } else if (sh_streq(line, "ls")) {
        cmd_ls();
    } else if (sh_prefix(line, "cat ")) {
        cmd_cat(line + 4);
    } else if (sh_prefix(line, "echo ")) {
        cmd_echo(line + 5);
    } else if (sh_prefix(line, "touch ")) {
        cmd_create(line + 6, IFT_REG);
    } else if (sh_prefix(line, "mkdir ")) {
        cmd_create(line + 6, IFT_DIR);
    } else if (sh_prefix(line, "rm ")) {
        cmd_rm(line + 3);
    } else if (sh_prefix(line, "cfg-set ")) {
        cmd_cfg_set(line + 8);
    } else if (sh_prefix(line, "cfg-get ")) {
        cmd_cfg_get(line + 8);
    } else if (sh_prefix(line, "spawn ")) {
        cmd_spawn(line + 6);
    } else if (sh_prefix(line, "sleep ")) {
        cmd_sleep(line + 6);
    } else if (sh_prefix(line, "net ")) {
        cmd_net(line + 4);
    } else if (sh_streq(line, "exit")) {
        sh_puts("bye\n");
        wos_exit();
    } else if (line[0] == 0) {
    } else {
        sh_puts("unknown command (try 'help')\n");
    }
}

// ---- 入口：系统首个无 GUI 前端进程 ----
@export w32 main() {
    sh_puts("WOS v0.2 userland shell\n");
    sh_puts("type 'help' for commands\n");
    while (1) {
        sh_puts("wos> ");
        w8 line[128];
        w64 n = wos_readline(line, 128);
        if (n == 0 && line[0] == 0) {
            wos_yield();
            continue;
        }
        sh_exec(line);
        wos_yield();
    }
    return 0;
}