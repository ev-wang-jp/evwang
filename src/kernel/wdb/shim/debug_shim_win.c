/* debug_shim_win.c -- wdb 平台后端（Win32 Debug API）
 *
 * 实现 debugger.w 声明的 9 个 @extern 函数。
 * 把 Win32 原生调试格式翻译成 wdb 标准抽象：
 *   DEBUG_EVENT   -> DBK_EVENT_*
 *   EXCEPTION_*   -> EXC_*
 *   CONTEXT       -> 18 槽 w64 标准快照（RAX..RFLAGS）
 */

#include <windows.h>
#include <stdint.h>
#include <stdio.h>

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

static uint32_t map_dbg_event(DWORD code)
{
    switch (code) {
    case EXCEPTION_DEBUG_EVENT:        return DBK_EVENT_EXCEPTION;
    case CREATE_THREAD_DEBUG_EVENT:    return DBK_EVENT_CREATE_THREAD;
    case CREATE_PROCESS_DEBUG_EVENT:   return DBK_EVENT_CREATE_PROCESS;
    case EXIT_THREAD_DEBUG_EVENT:     return DBK_EVENT_EXIT_THREAD;
    case EXIT_PROCESS_DEBUG_EVENT:     return DBK_EVENT_EXIT_PROCESS;
    case LOAD_DLL_DEBUG_EVENT:         return DBK_EVENT_LOAD_MODULE;
    case UNLOAD_DLL_DEBUG_EVENT:       return DBK_EVENT_UNLOAD_MODULE;
    case OUTPUT_DEBUG_STRING_EVENT:     return DBK_EVENT_OUTPUT_STRING;
    default:                           return 0;
    }
}

static uint32_t map_exception(DWORD code)
{
    switch (code) {
    case EXCEPTION_BREAKPOINT:           return EXC_BREAKPOINT;
    case EXCEPTION_SINGLE_STEP:           return EXC_SINGLE_STEP;
    case EXCEPTION_ACCESS_VIOLATION:     return EXC_ACCESS_VIOLATION;
    case EXCEPTION_ILLEGAL_INSTRUCTION:  return EXC_ILLEGAL_INSTRUCTION;
    case EXCEPTION_STACK_OVERFLOW:       return EXC_STACK_OVERFLOW;
    case EXCEPTION_INT_DIVIDE_BY_ZERO:   return EXC_ARITHMETIC;
    default:                             return 0;
    }
}

static void context_to_snapshot(const CONTEXT *c, uint64_t *buf)
{
    buf[SLOT_RAX]    = c->Rax;
    buf[SLOT_RBX]    = c->Rbx;
    buf[SLOT_RCX]    = c->Rcx;
    buf[SLOT_RDX]    = c->Rdx;
    buf[SLOT_RSI]    = c->Rsi;
    buf[SLOT_RDI]    = c->Rdi;
    buf[SLOT_RBP]    = c->Rbp;
    buf[SLOT_RSP]    = c->Rsp;
    buf[SLOT_R8]     = c->R8;
    buf[SLOT_R9]     = c->R9;
    buf[SLOT_R10]    = c->R10;
    buf[SLOT_R11]    = c->R11;
    buf[SLOT_R12]    = c->R12;
    buf[SLOT_R13]    = c->R13;
    buf[SLOT_R14]    = c->R14;
    buf[SLOT_R15]    = c->R15;
    buf[SLOT_RIP]    = c->Rip;
    buf[SLOT_RFLAGS] = c->EFlags;
}

static void snapshot_to_context(const uint64_t *buf, CONTEXT *c)
{
    c->Rax    = buf[SLOT_RAX];
    c->Rbx    = buf[SLOT_RBX];
    c->Rcx    = buf[SLOT_RCX];
    c->Rdx    = buf[SLOT_RDX];
    c->Rsi    = buf[SLOT_RSI];
    c->Rdi    = buf[SLOT_RDI];
    c->Rbp    = buf[SLOT_RBP];
    c->Rsp    = buf[SLOT_RSP];
    c->R8     = buf[SLOT_R8];
    c->R9     = buf[SLOT_R9];
    c->R10    = buf[SLOT_R10];
    c->R11    = buf[SLOT_R11];
    c->R12    = buf[SLOT_R12];
    c->R13    = buf[SLOT_R13];
    c->R14    = buf[SLOT_R14];
    c->R15    = buf[SLOT_R15];
    c->Rip    = buf[SLOT_RIP];
    c->EFlags = buf[SLOT_RFLAGS];
}

uint32_t dbg_create_process(const char *app, const char *cmdline,
                            uint64_t *out_pid, uint64_t *out_tid,
                            uint64_t *out_hproc, uint64_t *out_hthread)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    char buf[4096];
    if (cmdline != NULL && cmdline[0] != 0) {
        snprintf(buf, sizeof(buf), "%s %s", app, cmdline);
    } else {
        snprintf(buf, sizeof(buf), "%s", app);
    }

    BOOL ok = CreateProcessA(app, buf, NULL, NULL, FALSE,
                             DEBUG_ONLY_THIS_PROCESS | DEBUG_PROCESS,
                             NULL, NULL, &si, &pi);
    if (!ok) {
        return 0;
    }

    *out_pid     = (uint64_t)pi.dwProcessId;
    *out_tid     = (uint64_t)pi.dwThreadId;
    *out_hproc   = (uint64_t)pi.hProcess;
    *out_hthread = (uint64_t)pi.hThread;
    return 1;
}

uint32_t dbg_wait_event(uint64_t *out_event_code,
                        uint64_t *out_exc_code,
                        uint64_t *out_exc_addr,
                        uint64_t *out_pid, uint64_t *out_tid,
                        uint64_t *out_hthread)
{
    DEBUG_EVENT ev;
    if (!WaitForDebugEvent(&ev, INFINITE)) {
        return 0;
    }

    *out_pid     = (uint64_t)ev.dwProcessId;
    *out_tid     = (uint64_t)ev.dwThreadId;
    *out_hthread = (uint64_t)ev.dwThreadId;

    uint32_t code = map_dbg_event(ev.dwDebugEventCode);
    *out_event_code = code;

    *out_exc_code = 0;
    *out_exc_addr = 0;

    if (code == DBK_EVENT_EXCEPTION) {
        *out_exc_code = map_exception(ev.u.Exception.ExceptionRecord.ExceptionCode);
        *out_exc_addr = (uint64_t)ev.u.Exception.ExceptionRecord.ExceptionAddress;
    }

    return 1;
}

uint32_t dbg_continue(uint64_t pid, uint64_t tid, uint64_t status)
{
    DWORD cont;
    switch (status) {
    case DBK_KILL: cont = DBG_TERMINATE_PROCESS; break;
    case DBK_CONTINUE:
    case DBK_STEP:
    default:       cont = DBG_CONTINUE; break;
    }
    return ContinueDebugEvent((DWORD)pid, (DWORD)tid, cont) ? 1 : 0;
}

uint32_t dbg_read_mem(uint64_t hproc, uint64_t addr,
                      void *buf, uint64_t size, uint64_t *out_read)
{
    SIZE_T got = 0;
    BOOL ok = ReadProcessMemory((HANDLE)hproc, (LPCVOID)addr,
                                buf, (SIZE_T)size, &got);
    *out_read = (uint64_t)got;
    return ok ? 1 : 0;
}

uint32_t dbg_write_mem(uint64_t hproc, uint64_t addr,
                       const void *buf, uint64_t size, uint64_t *out_written)
{
    SIZE_T put = 0;
    BOOL ok = WriteProcessMemory((HANDLE)hproc, (LPVOID)addr,
                                 buf, (SIZE_T)size, &put);
    *out_written = (uint64_t)put;
    return ok ? 1 : 0;
}

uint32_t dbg_get_context(uint64_t hthread, uint64_t *buf, uint64_t size)
{
    HANDLE ht = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT,
                           FALSE, (DWORD)hthread);
    if (ht == NULL) {
        return 0;
    }

    CONTEXT c;
    ZeroMemory(&c, sizeof(c));
    c.ContextFlags = CONTEXT_FULL;
    if (!GetThreadContext(ht, &c)) {
        CloseHandle(ht);
        return 0;
    }

    context_to_snapshot(&c, buf);
    CloseHandle(ht);
    return 1;
}

uint32_t dbg_set_context(uint64_t hthread, const uint64_t *buf, uint64_t size)
{
    HANDLE ht = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT,
                           FALSE, (DWORD)hthread);
    if (ht == NULL) {
        return 0;
    }

    CONTEXT c;
    ZeroMemory(&c, sizeof(c));
    c.ContextFlags = CONTEXT_FULL;
    if (!GetThreadContext(ht, &c)) {
        CloseHandle(ht);
        return 0;
    }

    snapshot_to_context(buf, &c);

    BOOL ok = SetThreadContext(ht, &c);
    CloseHandle(ht);
    return ok ? 1 : 0;
}

uint32_t dbg_terminate(uint64_t hproc, uint64_t exitcode)
{
    return TerminateProcess((HANDLE)hproc, (UINT)exitcode) ? 1 : 0;
}

uint32_t dbg_close_handle(uint64_t h)
{
    if (h == 0) return 1;
    return CloseHandle((HANDLE)h) ? 1 : 0;
}
