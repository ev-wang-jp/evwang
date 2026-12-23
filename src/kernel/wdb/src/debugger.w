// wdb/src/debugger.w -- 跨平台调试后端抽象层
//
// 本层定义 wdb 的平台无关标准抽象：标准事件码、标准异常码、标准寄存器快照。
// W 层（main/breakpoint/mem/regs/disasm）只依赖本层，完全不感知目标平台。
//
// 平台差异下沉到两个 C shim 文件（由构建脚本按平台选择链接）：
//   debug_shim_win.c   → Win32 Debug API（CreateProcess/WaitForDebugEvent/
//                        ReadProcessMemory/GetThreadContext）
//   debug_shim_linux.c → Linux ptrace（fork+execve+PTRACE_TRACEME/waitpid/
//                        PTRACE_PEEKDATA/PTRACE_GETREGS）
// shim 负责把各平台原生格式翻译成下方定义的标准码 / 标准快照布局。

import std.io;

// ---- 全局调试会话状态（平台无关，hproc/hthread 为不透明句柄）----
w64 g_hProcess = 0;        // 目标进程句柄（Win=HANDLE, Linux=pid）
w64 g_hThread = 0;         // 当前事件线程句柄（Win=HANDLE, Linux=lwp）
w64 g_dwProcessId = 0;     // 目标进程 PID
w64 g_dwThreadId = 0;      // 当前事件线程 ID（Win=TID, Linux=lwp）
w64 g_target_running = 0;  // 目标是否已启动并在运行

// ---- wdb 标准事件码（shim 把 Win32 DEBUG_EVENT / Linux waitpid 翻译成这些）----
w64 DBK_EVENT_EXCEPTION = 1;
w64 DBK_EVENT_CREATE_THREAD = 2;
w64 DBK_EVENT_CREATE_PROCESS = 3;
w64 DBK_EVENT_EXIT_THREAD = 4;
w64 DBK_EVENT_EXIT_PROCESS = 5;
w64 DBK_EVENT_LOAD_MODULE = 6;    // Win=LoadDll, Linux=加载镜像/库
w64 DBK_EVENT_UNLOAD_MODULE = 7;  // Win=UnloadDll, Linux=卸载库
w64 DBK_EVENT_OUTPUT_STRING = 8;  // Win=OutputDebugString, Linux=write 到调试端口

// ---- wdb 标准异常码（shim 把 Win32 EXCEPTION_* / Linux signal 翻译成这些）----
w64 EXC_BREAKPOINT = 1;          // SIGTRAP / EXCEPTION_BREAKPOINT
w64 EXC_SINGLE_STEP = 2;          // SIGTRAP(step) / EXCEPTION_SINGLE_STEP
w64 EXC_ACCESS_VIOLATION = 3;    // SIGSEGV / EXCEPTION_ACCESS_VIOLATION
w64 EXC_ILLEGAL_INSTRUCTION = 4;   // SIGILL / EXCEPTION_ILLEGAL_INSTRUCTION
w64 EXC_STACK_OVERFLOW = 5;        // SIGSEGV(stack) / EXCEPTION_STACK_OVERFLOW
w64 EXC_ARITHMETIC = 6;            // SIGFPE / EXCEPTION_INT_DIVIDE_BY_ZERO

// ---- wdb 标准续行状态（shim 翻译成 Win32 ContinueDebugEvent / Linux PTRACE_CONT）----
w64 DBK_CONTINUE = 0;             // 继续执行
w64 DBK_STEP = 1;                  // 单步执行一步
w64 DBK_KILL = 2;                  // 终止目标

// ---- @extern: 跨平台调试后端 API（由 debug_shim_<os>.c 实现）----
// 创建调试目标进程。成功返回非 0。
//   app: 目标可执行路径；cmdline: 命令行（可为 0）
//   out_*: 输出 pid / tid / hproc / hthread（不透明句柄）
@extern w32 dbg_create_process(wstring app, wstring cmdline,
                               w64 out_pid, w64 out_tid,
                               w64 out_hproc, w64 out_hthread);
// 等待一个调试事件（阻塞）。返回非 0 表示收到事件，0 表示目标已退出。
//   out_event_code: 标准事件码（DBK_EVENT_*）
//   out_exc_code:   标准异常码（EXC_*，仅 EXCEPTION 事件有效）
//   out_exc_addr:   异常发生地址
//   out_pid/out_tid/out_hthread: 事件所属进程/线程
@extern w32 dbg_wait_event(w64 out_event_code,
                           w64 out_exc_code,
                           w64 out_exc_addr,
                           w64 out_pid, w64 out_tid,
                           w64 out_hthread);
// 以指定状态（DBK_CONTINUE/DBK_STEP/DBK_KILL）继续上一个调试事件
@extern w32 dbg_continue(w64 pid, w64 tid, w64 status);
// 读写目标进程内存（Win=RPM/WPM, Linux=PTRACE_PEEKDATA/POKEDATA）
@extern w32 dbg_read_mem(w64 hproc, w64 addr, w64 buf, w64 size, w64 out_read);
@extern w32 dbg_write_mem(w64 hproc, w64 addr, w64 buf, w64 size, w64 out_written);
// 读写标准寄存器快照（见 regs.w 的标准布局，18 个 w64 = 144 字节）
@extern w32 dbg_get_context(w64 hthread, w64 buf, w64 size);
@extern w32 dbg_set_context(w64 hthread, w64 buf, w64 size);
// 终止目标进程 / 关闭不透明句柄
@extern w32 dbg_terminate(w64 hproc, w64 exitcode);
@extern w32 dbg_close_handle(w64 h);

// ---- 高层封装 ----

// 启动调试目标。成功返回 0，失败返回 -1。
w64 dbg_start(wstring target_path) {
    w64 pid = 0;
    w64 tid = 0;
    w64 hproc = 0;
    w64 hthread = 0;
    w32 r = dbg_create_process(target_path, 0, &pid, &tid, &hproc, &hthread);
    if (r == 0) {
        println("wdb: failed to launch target process");
        return -1;
    }
    g_hProcess = hproc;
    g_dwProcessId = pid;
    g_target_running = 1;
    print("wdb: target launched, pid=");
    println(pid);
    return 0;
}

// 读取目标进程一个字节。失败返回 0。
w8 dbg_read_byte(w64 addr) {
    w8 buf = 0;
    w64 got = 0;
    dbg_read_mem(g_hProcess, addr, &buf, 1, &got);
    return buf;
}

// 写入目标进程一个字节。返回非 0 表示成功。
w64 dbg_write_byte(w64 addr, w8 b) {
    w64 put = 0;
    w8 buf = b;
    return dbg_write_mem(g_hProcess, addr, &buf, 1, &put);
}

// 读取目标内存块到 buf。返回实际读取字节数。
w64 dbg_read_bytes(w64 addr, w64 buf, w64 size) {
    w64 got = 0;
    dbg_read_mem(g_hProcess, addr, buf, size, &got);
    return got;
}

// 写入 buf 到目标内存。返回非 0 表示成功。
w64 dbg_write_bytes(w64 addr, w64 buf, w64 size) {
    w64 put = 0;
    return dbg_write_mem(g_hProcess, addr, buf, size, &put);
}

// 等待一个调试事件（阻塞）。
// 返回标准事件码；EXCEPTION 事件时填充 out_exc_code / out_exc_addr。
// 返回 0 表示目标已退出或等待失败。
w64 dbg_poll(w64 out_exc_code, w64 out_exc_addr) {
    w64 ev_code = 0;
    w64 exc_code = 0;
    w64 exc_addr = 0;
    w64 pid = 0;
    w64 tid = 0;
    w64 hthread = 0;
    w32 r = dbg_wait_event(&ev_code, &exc_code, &exc_addr,
                           &pid, &tid, &hthread);
    if (r == 0) { return 0; }
    g_hThread = hthread;
    g_dwThreadId = tid;
    g_dwProcessId = pid;
    *out_exc_code = exc_code;
    *out_exc_addr = exc_addr;
    return ev_code;
}

// 以指定状态（DBK_CONTINUE/DBK_STEP/DBK_KILL）继续上一个调试事件。
w64 dbg_resume(w64 status) {
    return dbg_continue(g_dwProcessId, g_dwThreadId, status);
}

// 终止目标进程并清理句柄。
w64 dbg_stop() {
    if (g_hProcess != 0) {
        dbg_terminate(g_hProcess, 0);
        dbg_close_handle(g_hProcess);
        g_hProcess = 0;
    }
    if (g_hThread != 0) {
        dbg_close_handle(g_hThread);
        g_hThread = 0;
    }
    g_target_running = 0;
    return 0;
}

// 取目标进程不透明句柄（供其他模块查询）。
w64 dbg_proc_handle() {
    return g_hProcess;
}

// 取当前事件线程不透明句柄。
w64 dbg_thread_handle() {
    return g_hThread;
}