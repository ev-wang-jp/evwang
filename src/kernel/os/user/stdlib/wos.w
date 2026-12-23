// std/wos.w — 标准库：WOS 用户态高层封装（等价 Win32 / kernel32）
// 所有系统调用统一经系统调用门 std/w.w（等价 Windows ntdll）暴露，
// 本库不再直接 int 0x80，只提供更友好的高层封装与缓冲管理。
// 只在 WOS 内核用户态（-platform native + -app）生效；宿主模式返回占位值。
import std.w;

// ---- 服务进程 IPC 约定 ----
// wnet 监听命令队列 WNET_MQ(0)，响应队列 WNET_RESP_MQ(1)。
// wcfg 监听命令队列 WCFG_MQ(2)，响应队列 WCFG_RESP_MQ(3)。
// wlog 监听命令队列 WLOG_MQ(4)，响应队列 WLOG_RESP_MQ(5)。
w64 WNET_MQ = 0;
w64 WNET_RESP_MQ = 1;
w64 WCFG_MQ = 2;
w64 WCFG_RESP_MQ = 3;
w64 WLOG_MQ = 4;
w64 WLOG_RESP_MQ = 5;

// 输出字符串（按长度）
wvoid wos_priw_len(wstring s, w64 len) {
    w_print(s, len);
}

// 输出以 \0 结尾的字符串（带换行）
wvoid wos_println(wstring s) {
    w64 n = 0;
    while (s[n] != 0) { n = n + 1; }
    w_print(s, n);
    w_print("\n", 1);
}

// 读一行到缓冲（最多 max-1 字节，返回实际长度，去回车/换行）
w64 wos_readline(w8 buf[256], w64 max) {
    w64 i = 0;
    while (1) {
        if (i >= max - 1) break;
        w_read(buf + i, 1);
        if (buf[i] == 13 || buf[i] == 10) break;
        i = i + 1;
    }
    buf[i] = 0;
    return i;
}

// 读配置到用户缓冲（返回长度；0 表示配置不存在）
w64 wos_cfg_get(wstring key, w8 buf[256], w64 cap) {
    return w_cfg_get(key, buf, cap);
}

// 写配置（返回 0 表示成功）
w64 wos_cfg_set(wstring key, wstring value) {
    return w_cfg_set(key, value);
}

// 忙等休眠（毫秒，约数）
wvoid wos_sleep(w64 ms) {
    w_sleep(ms);
}

// 创建数据库表（name=表名，coldef="col1,col2,..."；返回 0 成功）
w64 wos_db_create(wstring name, wstring coldef) {
    return w_db_create(name, coldef);
}

// 插入一行 CSV 文本（返回 0 成功）
w64 wos_db_insert(wstring name, wstring row) {
    return w_db_insert(name, row);
}

// 查询整张表（返回写入 buf 的字节数；0 表示表不存在）
w64 wos_db_select(wstring name, w8 buf[1024], w64 cap) {
    return w_db_select(name, buf, cap);
}

// 删除表（返回 0 成功）
w64 wos_db_delete(wstring name) {
    return w_db_delete(name);
}

// ============================================================
// IPC 消息队列（用户进程间 / 用户进程↔服务进程通信）
// ============================================================
// 打开一个消息队列，返回队列 ID（失败返回 -1）
w64 wos_mq_open() {
    return w_mq_open();
}

// 发送一条消息到队列 q（返回 1 成功 / 0 失败）
w64 wos_mq_send(w64 q, wstring msg) {
    return w_mq_send(q, msg);
}

// 从队列 q 收一条消息到 buf（返回写入字节数；0 表示无消息）
w64 wos_mq_recv(w64 q, w8 buf[128], w64 cap) {
    return w_mq_recv(q, buf, cap);
}

// 查询队列 q 当前待收消息数
w64 wos_mq_count(w64 q) {
    return w_mq_count(q);
}

// ============================================================
// wnet 网络服务进程客户端（经 IPC 消息队列与 wnet 通信）
// ============================================================
// 给 wnet 添加静态路由（path -> content；返回 1 表示已投递）
w64 wos_wnet_route_add(wstring path, wstring content) {
    w8 msg[128];
    w64 i = 0;
    w64 j = 0;
    msg[0] = 'a'; msg[1] = 'd'; msg[2] = 'd'; msg[3] = ' ';
    i = 4;
    while (path[j] != 0 && i < 126) {
        msg[i] = path[j];
        i = i + 1;
        j = j + 1;
    }
    if (i < 126) { msg[i] = ' '; i = i + 1; }
    j = 0;
    while (content[j] != 0 && i < 126) {
        msg[i] = content[j];
        i = i + 1;
        j = j + 1;
    }
    msg[i] = 0;
    return wos_mq_send(WNET_MQ, msg);
}

// 查询 wnet 状态：发 status 命令，读响应队列（返回写入 buf 的字节数）
w64 wos_wnet_status(w8 buf[256], w64 cap) {
    wos_mq_send(WNET_MQ, "status");
    // 协作式等待 wnet 处理并回写响应队列
    w64 waited = 0;
    while (waited < 100000) {
        if (wos_mq_count(WNET_RESP_MQ) > 0) { break; }
        wos_yield();
        waited = waited + 1;
    }
    return wos_mq_recv(WNET_RESP_MQ, buf, cap);
}

// 解析 wnet 返回的主机名（域名 -> IP 地址字符串），"resolve <name>" 命令。
// 返回写入 buf 的字节数；0 表示未解析到。
w64 wos_wnet_resolve(wstring name, w8 buf[256], w64 cap) {
    w8 msg[128];
    w64 i = 0;
    w64 j = 0;
    msg[0] = 'r'; msg[1] = 'e'; msg[2] = 's'; msg[3] = 'o';
    msg[4] = 'l'; msg[5] = 'v'; msg[6] = 'e'; msg[7] = ' ';
    i = 8;
    while (name[j] != 0 && i < 126) {
        msg[i] = name[j];
        i = i + 1;
        j = j + 1;
    }
    msg[i] = 0;
    wos_mq_send(WNET_MQ, msg);
    w64 waited = 0;
    while (waited < 100000) {
        if (wos_mq_count(WNET_RESP_MQ) > 0) { break; }
        wos_yield();
        waited = waited + 1;
    }
    return wos_mq_recv(WNET_RESP_MQ, buf, cap);
}

// ============================================================
// wcfg 配置服务客户端（经 IPC 与配置服务进程 wcfg 通信）
// ============================================================
// 通用请求：发命令到 WCFG_MQ，等待响应队列回写（返回写入 buf 的字节数）。
w64 wos_wcfg_req(wstring cmd, w8 buf[512], w64 cap) {
    wos_mq_send(WCFG_MQ, cmd);
    w64 waited = 0;
    while (waited < 100000) {
        if (wos_mq_count(WCFG_RESP_MQ) > 0) { break; }
        wos_yield();
        waited = waited + 1;
    }
    return wos_mq_recv(WCFG_RESP_MQ, buf, cap);
}

// 经配置服务读配置项（返回写入 buf 的字节数；"(none)" 表示不存在）
w64 wos_wcfg_get(wstring key, w8 buf[256], w64 cap) {
    w8 cmd[128];
    w64 i = 0;
    w64 j = 0;
    cmd[0] = 'g'; cmd[1] = 'e'; cmd[2] = 't'; cmd[3] = ' ';
    i = 4;
    while (key[j] != 0 && i < 126) {
        cmd[i] = key[j];
        i = i + 1;
        j = j + 1;
    }
    cmd[i] = 0;
    return wos_wcfg_req(cmd, buf, cap);
}

// 经配置服务写配置项（返回 0 表示成功）
w64 wos_wcfg_set(wstring key, wstring value) {
    w8 cmd[128];
    w64 i = 0;
    w64 j = 0;
    cmd[0] = 's'; cmd[1] = 'e'; cmd[2] = 't'; cmd[3] = ' ';
    i = 4;
    while (key[j] != 0 && i < 126) {
        cmd[i] = key[j];
        i = i + 1;
        j = j + 1;
    }
    if (i < 126) { cmd[i] = ' '; i = i + 1; }
    j = 0;
    while (value[j] != 0 && i < 126) {
        cmd[i] = value[j];
        i = i + 1;
        j = j + 1;
    }
    cmd[i] = 0;
    w8 resp[16];
    w64 n = wos_wcfg_req(cmd, resp, 16);
    if (n == 2 && resp[0] == 'o' && resp[1] == 'k') { return 0; }
    return 1;
}

// ============================================================
// wlog 日志服务客户端（经 IPC 与日志服务进程 wlog 通信）
// ============================================================
// 发送一条日志到日志服务（level：debug/info/warn/error）
w64 wos_log(wstring level, wstring msg) {
    w8 cmd[128];
    w64 i = 0;
    w64 j = 0;
    cmd[0] = 'l'; cmd[1] = 'o'; cmd[2] = 'g'; cmd[3] = ' ';
    i = 4;
    while (level[j] != 0 && i < 126) {
        cmd[i] = level[j];
        i = i + 1;
        j = j + 1;
    }
    if (i < 126) { cmd[i] = ' '; i = i + 1; }
    j = 0;
    while (msg[j] != 0 && i < 126) {
        cmd[i] = msg[j];
        i = i + 1;
        j = j + 1;
    }
    cmd[i] = 0;
    return wos_mq_send(WLOG_MQ, cmd);
}

// 结束应用（不返回）
wvoid wos_exit() {
    w_exit();
}

// ============================================================
// 文件系统 / 目录 / 元数据
// ============================================================
// 打开文件（flags：WF_RDONLY=0 / WF_RDWR=2；返回 fd，负数错误）
w64 wos_open(wstring path, w64 flags) {
    return w_open(path, flags);
}

w64 wos_close(w64 fd) {
    return w_close(fd);
}

// 读文件到用户缓冲（返回读到的字节数）
w64 wos_fread(w64 fd, w8 buf[4096], w64 count) {
    return w_fread(fd, buf, count);
}

// 写用户缓冲到文件（返回写入字节数）
w64 wos_fwrite(w64 fd, wstring buf, w64 count) {
    return w_fwrite(fd, buf, count);
}

// 移动文件偏移（whence：0=绝对）
w64 wos_lseek(w64 fd, w64 off, w64 whence) {
    return w_lseek(fd, off, whence);
}

// 创建文件/目录（type：IFT_REG / IFT_DIR；返回 0 成功）
w64 wos_create(wstring path, w64 type) {
    return w_create(path, type);
}

w64 wos_unlink(wstring path) {
    return w_unlink(path);
}

// 读目录项（返回 inode，0 表示结束；名字写入 buf）
w64 wos_readdir(w64 fd, w64 kth, w8 buf[64]) {
    return w_readdir(fd, kth, buf);
}

// 取文件大小（stat 返回 size；stat_type 返回类型）
w64 wos_fstat(w64 fd) {
    return w_fstat(fd);
}

w64 wos_stat(wstring path) {
    return w_stat(path);
}

w64 wos_stat_type() {
    return w_stat_type();
}

w64 wos_truncate(w64 fd, w64 newsize) {
    return w_truncate(fd, newsize);
}

w64 wos_rename(wstring oldpath, wstring newpath) {
    return w_rename(oldpath, newpath);
}

// ============================================================
// 网络
// ============================================================
// type：SOCK_STREAM=2 / SOCK_DGRAM=1；proto：IP_PROTO_TCP=6 / IP_PROTO_UDP=17
w64 wos_socket(w64 type, w64 proto) {
    return w_socket(type, proto);
}

w64 wos_bind(w64 fd, w64 port) {
    return w_bind(fd, port);
}

w64 wos_listen(w64 fd, w64 port) {
    return w_listen(fd, port);
}

w64 wos_accept(w64 fd) {
    return w_accept(fd);
}

// ip 为打包 32 位（如 (10<<24)|(0<<16)|(2<<8)|15）
w64 wos_connect(w64 fd, w64 ip, w64 port) {
    return w_connect(fd, ip, port);
}

w64 wos_send(w64 fd, wstring buf, w64 len) {
    return w_send(fd, buf, len);
}

w64 wos_recv(w64 fd, w8 buf[2048], w64 max) {
    return w_recv(fd, buf, max);
}

w64 wos_sclose(w64 fd) {
    return w_sclose(fd);
}

// ============================================================
// 代理（正向 / 反向，内核网络管理器经 SYS_PROXY_* 实现，wnet 控制）
// ============================================================
// type：WOS_PROXY_FORWARD=1 / WOS_PROXY_REVERSE=2
w64 WOS_PROXY_FORWARD = 1;
w64 WOS_PROXY_REVERSE = 2;

// 创建代理：监听 listen_port，转发到 target_ip:target_port（返回代理 id，失败 -1）
w64 wos_proxy_start(w64 type, w64 listen_port, w64 target_ip, w64 target_port) {
    return w_proxy_start(type, listen_port, target_ip, target_port);
}

// 停止代理（返回 0 成功）
w64 wos_proxy_stop(w64 id) {
    return w_proxy_stop(id);
}

// 查询代理状态（0 不存在；1 监听中 / 2 等首包 / 3 连后端 / 4 转发中）
w64 wos_proxy_stat(w64 id) {
    return w_proxy_stat(id);
}

// ============================================================
// 进程 / 内存
// ============================================================
w64 wos_spawn(wstring app) {
    return w_spawn(app);
}

// 拉起服务进程（后台常驻，如 wnet），返回子进程 tid
w64 wos_spawn_svc(wstring app) {
    return w_spawn_svc(app);
}

w64 wos_wait() {
    return w_wait();
}

w64 wos_waitpid(w64 tid) {
    return w_waitpid(tid);
}

// 向目标进程发送信号（sig：SIGTERM/SIGKILL/... 见 std/w.w）
w64 wos_kill(w64 tid, w64 sig) {
    return w_kill(tid, sig);
}

// 为当前进程注册信号处理函数（handler=0 默认 / 1 忽略 / 其他=函数地址）
w64 wos_signal(w64 sig, w64 handler) {
    return w_signal(sig, handler);
}

// 信号处理函数返回：恢复被中断的用户态上下文（必须在 handler 末尾调用）
wvoid wos_sigreturn() {
    w_sigreturn();
}

wvoid wos_yield() {
    w_yield();
}

w64 wos_getpid() {
    return w_getpid();
}