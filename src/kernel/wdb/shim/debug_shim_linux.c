/* debug_shim_linux.c -- wdb 平台后端（Linux ptrace）
 *
 * 实现 debugger.w 声明的 9 个 @extern 函数。
 * 把 Linux ptrace 原生格式翻译成 wdb 标准抽象：
 *   waitpid signal -> DBK_EVENT_* / EXC_*
 *   user_regs_struct -> 18 槽 w64 标准快照（RAX..RFLAGS）
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <signal.h>
#include <errno.h>

#define DBK_EVENT_EXCEPTION        1
#define DBK_EVENT_CREATE_THREAD    2
#define DBK_EVENT_CREATE_PROCESS   3
#define DBK_EVENT_EXIT_THREAD      4
#define DBK_EVENT_EXIT_PROCESS     5
#define DBK_EVENT_LOAD_MODULE      6
#define DBK_EVENT_UNLOAD_MODULE    7
#define DBK_EVENT_OUTPUT_STRING    8

#define EXC_BREAKPOINT             1
#define EXC_SINGLE_STEP            2
#define EXC_ACCESS_VIOLATION       3
#define EXC_ILLEGAL_INSTRUCTION    4
#define EXC_STACK_OVERFLOW         5
#define EXC_ARITHMETIC             6

#define DBK_CONTINUE               0
#define DBK_STEP                   1
#define DBK_KILL                   2

#define SLOT_RAX     0
#define SLOT_RBX     1
#define SLOT_RCX     2
#define SLOT_RDX     3
#define SLOT_RSI     4
#define SLOT_RDI     5
#define SLOT_RBP     6
#define SLOT_RSP     7
#define SLOT_R8      8
#define SLOT_R9      9
#define SLOT_R10     10
#define SLOT_R11     11
#define SLOT_R12     12
#define SLOT_R13     13
#define SLOT_R14     14
#define SLOT_R15     15
#define SLOT_RIP     16
#define SLOT_RFLAGS  17

/* 记录上次 continue 的模式，用于区分 SIGTRAP 是断点还是单步 */
static int g_last_was_step = 0;
static pid_t g_child_pid = 0;

/* signal -> 标准异常码 */
static uint32_t map_signal(int sig)
{
    switch (sig) {
    case SIGTRAP:
        return g_last_was_step ? EXC_SINGLE_STEP : EXC_BREAKPOINT;
    case SIGSEGV:
        /* 简化：栈溢出与普通访存违例都归为 EXC_ACCESS_VIOLATION */
        return EXC_ACCESS_VIOLATION;
    case SIGILL:
        return EXC_ILLEGAL_INSTRUCTION;
    case SIGFPE:
        return EXC_ARITHMETIC;
    default:
        return 0;
    }
}

/* user_regs_struct -> 18 槽标准快照 */
static void regs_to_snapshot(const struct user_regs_struct *r, uint64_t *buf)
{
    buf[SLOT_RAX]    = r->rax;
    buf[SLOT_RBX]    = r->rbx;
    buf[SLOT_RCX]    = r->rcx;
    buf[SLOT_RDX]    = r->rdx;
    buf[SLOT_RSI]    = r->rsi;
    buf[SLOT_RDI]    = r->rdi;
    buf[SLOT_RBP]    = r->rbp;
    buf[SLOT_RSP]    = r->rsp;
    buf[SLOT_R8]     = r->r8;
    buf[SLOT_R9]     = r->r9;
    buf[SLOT_R10]    = r->r10;
    buf[SLOT_R11]    = r->r11;
    buf[SLOT_R12]    = r->r12;
    buf[SLOT_R13]    = r->r13;
    buf[SLOT_R14]    = r->r14;
    buf[SLOT_R15]    = r->r15;
    buf[SLOT_RIP]    = r->rip;
    buf[SLOT_RFLAGS] = r->eflags;
}

/* 18 槽标准快照 -> user_regs_struct */
static void snapshot_to_regs(const uint64_t *buf, struct user_regs_struct *r)
{
    r->rax    = buf[SLOT_RAX];
    r->rbx    = buf[SLOT_RBX];
    r->rcx    = buf[SLOT_RCX];
    r->rdx    = buf[SLOT_RDX];
    r->rsi    = buf[SLOT_RSI];
    r->rdi    = buf[SLOT_RDI];
    r->rbp    = buf[SLOT_RBP];
    r->rsp    = buf[SLOT_RSP];
    r->r8     = buf[SLOT_R8];
    r->r9     = buf[SLOT_R9];
    r->r10    = buf[SLOT_R10];
    r->r11    = buf[SLOT_R11];
    r->r12    = buf[SLOT_R12];
    r->r13    = buf[SLOT_R13];
    r->r14    = buf[SLOT_R14];
    r->r15    = buf[SLOT_R15];
    r->rip    = buf[SLOT_RIP];
    r->eflags = buf[SLOT_RFLAGS];
}

uint32_t dbg_create_process(const char *app, const char *cmdline,
                            uint64_t *out_pid, uint64_t *out_tid,
                            uint64_t *out_hproc, uint64_t *out_hthread)
{
    pid_t pid = fork();
    if (pid < 0) {
        return 0;
    }

    if (pid == 0) {
        /* 子进程：请求被父进程追踪 */
        ptrace(PTRACE_TRACEME, 0, NULL, NULL);
        /* 执行目标 */
        char *args[256];
        int i = 0;
        args[i++] = (char *)app;
        if (cmdline != NULL && cmdline[0] != 0) {
            char tmp[4096];
            snprintf(tmp, sizeof(tmp), "%s", cmdline);
            char *p = tmp;
            char *tok;
            while ((tok = strtok_r(p, " ", &p)) != NULL && i < 255) {
                args[i++] = tok;
            }
        }
        args[i] = NULL;
        execve(app, args, environ);
        /* execve 失败 */
        _exit(127);
    }

    /* 父进程：等待子进程首次 SIGTRAP（execve 后自动发出） */
    int status = 0;
    waitpid(pid, &status, 0);

    g_child_pid = pid;
    g_last_was_step = 0;

    *out_pid     = (uint64_t)pid;
    *out_tid     = (uint64_t)pid;
    *out_hproc   = (uint64_t)pid;
    *out_hthread = (uint64_t)pid;
    return 1;
}

uint32_t dbg_wait_event(uint64_t *out_event_code,
                        uint64_t *out_exc_code,
                        uint64_t *out_exc_addr,
                        uint64_t *out_pid, uint64_t *out_tid,
                        uint64_t *out_hthread)
{
    int status = 0;
    pid_t pid = waitpid(g_child_pid, &status, 0);
    if (pid < 0) {
        return 0;
    }

    *out_pid     = (uint64_t)pid;
    *out_tid     = (uint64_t)pid;
    *out_hthread = (uint64_t)pid;

    if (WIFEXITED(status) || WIFSIGNALED(status)) {
        *out_event_code = DBK_EVENT_EXIT_PROCESS;
        *out_exc_code = 0;
        *out_exc_addr = 0;
        return 1;
    }

    if (WIFSTOPPED(status)) {
        int sig = WSTOPSIG(status);
        *out_event_code = DBK_EVENT_EXCEPTION;
        *out_exc_code = map_signal(sig);

        /* 取 RIP 作为异常地址 */
        struct user_regs_struct r;
        if (ptrace(PTRACE_GETREGS, pid, NULL, &r) == 0) {
            *out_exc_addr = (uint64_t)r.rip;
        } else {
            *out_exc_addr = 0;
        }
        return 1;
    }

    return 0;
}

uint32_t dbg_continue(uint64_t pid, uint64_t tid, uint64_t status)
{
    pid_t p = (pid_t)pid;
    switch (status) {
    case DBK_CONTINUE:
        g_last_was_step = 0;
        return ptrace(PTRACE_CONT, p, NULL, NULL) == 0 ? 1 : 0;
    case DBK_STEP:
        g_last_was_step = 1;
        return ptrace(PTRACE_SINGLESTEP, p, NULL, NULL) == 0 ? 1 : 0;
    case DBK_KILL:
        kill(p, SIGKILL);
        return 1;
    default:
        g_last_was_step = 0;
        return ptrace(PTRACE_CONT, p, NULL, NULL) == 0 ? 1 : 0;
    }
}

uint32_t dbg_read_mem(uint64_t hproc, uint64_t addr,
                      void *buf, uint64_t size, uint64_t *out_read)
{
    pid_t pid = (pid_t)hproc;
    uint64_t off = 0;
    /* PEEKDATA 一次读一个 word（8 字节），逐块拷贝 */
    while (off < size) {
        errno = 0;
        long word = ptrace(PTRACE_PEEKDATA, pid,
                           (void *)(addr + off), NULL);
        if (errno != 0) {
            break;
        }
        uint64_t chunk = size - off;
        if (chunk > sizeof(long)) chunk = sizeof(long);
        memcpy((char *)buf + off, &word, chunk);
        off += chunk;
    }
    *out_read = off;
    return off > 0 ? 1 : 0;
}

uint32_t dbg_write_mem(uint64_t hproc, uint64_t addr,
                       const void *buf, uint64_t size, uint64_t *out_written)
{
    pid_t pid = (pid_t)hproc;
    uint64_t off = 0;
    while (off < size) {
        uint64_t chunk = size - off;
        if (chunk > sizeof(long)) chunk = sizeof(long);
        long word = 0;
        memcpy(&word, (const char *)buf + off, chunk);
        if (ptrace(PTRACE_POKEDATA, pid,
                   (void *)(addr + off), (void *)word) != 0) {
            break;
        }
        off += chunk;
    }
    *out_written = off;
    return off > 0 ? 1 : 0;
}

uint32_t dbg_get_context(uint64_t hthread, uint64_t *buf, uint64_t size)
{
    pid_t pid = (pid_t)hthread;
    struct user_regs_struct r;
    if (ptrace(PTRACE_GETREGS, pid, NULL, &r) != 0) {
        return 0;
    }
    regs_to_snapshot(&r, buf);
    return 1;
}

uint32_t dbg_set_context(uint64_t hthread, const uint64_t *buf, uint64_t size)
{
    pid_t pid = (pid_t)hthread;
    struct user_regs_struct r;
    if (ptrace(PTRACE_GETREGS, pid, NULL, &r) != 0) {
        return 0;
    }
    snapshot_to_regs(buf, &r);
    if (ptrace(PTRACE_SETREGS, pid, NULL, &r) != 0) {
        return 0;
    }
    return 1;
}

uint32_t dbg_terminate(uint64_t hproc, uint64_t exitcode)
{
    pid_t pid = (pid_t)hproc;
    kill(pid, SIGKILL);
    /* 回收僵尸 */
    int status;
    waitpid(pid, &status, 0);
    g_child_pid = 0;
    return 1;
}

uint32_t dbg_close_handle(uint64_t h)
{
    /* Linux 下 h 就是 pid，无句柄需关闭 */
    (void)h;
    return 1;
}
