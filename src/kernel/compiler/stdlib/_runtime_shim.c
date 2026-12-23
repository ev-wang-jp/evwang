/*
 * runtime_shim.c — W 语言标准库跨平台运行时
 * 自动由编译器注入编译，抹平 Linux / Win32 / WOS 三平台差异。
 * W 层 @extern 只绑这里的统一函数名，不感知平台。
 *
 * 编译时预定义：
 *   WLANG_NATIVE → WOS 裸机模式（无 libc、无 CRT）
 *   _WIN32       → Windows 宿主
 *   其他          → Linux / POSIX 宿主
 */

#include <stdint.h>
#include <stddef.h>

/* ============================================================
 *  IO: puts / putchar / printf / getchar / readline
 * ============================================================ */

#ifdef WLANG_NATIVE
/* WOS: 用 wos_sys int 0x80 直接写 */
static inline void _wos_print(const char* s, int len) {
    /* wos_sys(1=PRINT, buf, len, 0) — clobber: rcx/rdx/rsi */
    __asm__ volatile(
        "int $0x80"
        : : "a"(1), "b"(s), "c"(len), "d"(0) : "memory"
    );
}
void w_plat_puts(const char* s) {
    if (!s) return;
    int n = 0; while (s[n]) n++;
    _wos_print(s, n);
    _wos_print("\n", 1);
}
void w_plat_putchar(int c) {
    char ch = (char)c;
    _wos_print(&ch, 1);
}
int w_plat_printf(const char* fmt, ...) { return 0; }
int w_plat_getchar(void) { return -1; }
int w_plat_readline(char* buf, int sz) { return 0; }

#elif defined(_WIN32)
#include <windows.h>
#include <stdio.h>
int w_plat_puts(const char* s) {
    DWORD n;
    if (!s) return -1;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, (DWORD)strlen(s), &n, NULL);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "\n", 1, &n, NULL);
    return 0;
}
int w_plat_putchar(int c) {
    DWORD n; char ch = (char)c;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), &ch, 1, &n, NULL);
    return 0;
}
int w_plat_printf(const char* fmt, ...) { return 0; }
int w_plat_getchar(void) { return -1; }
int w_plat_readline(char* buf, int sz) {
    if (!buf || sz <= 1) return 0;
    DWORD n;
    if (!ReadFile(GetStdHandle(STD_INPUT_HANDLE), buf, (DWORD)(sz-1), &n, NULL)) return 0;
    buf[n] = 0;
    while (n > 0 && (buf[n-1] == '\n' || buf[n-1] == '\r')) buf[--n] = 0;
    return (int)n;
}

#else /* Linux / POSIX */
#include <unistd.h>
#include <stdio.h>
#include <string.h>
int w_plat_puts(const char* s) {
    if (!s) return -1;
    write(1, s, strlen(s));
    write(1, "\n", 1);
    return 0;
}
int w_plat_putchar(int c) {
    char ch = (char)c;
    write(1, &ch, 1);
    return 0;
}
int w_plat_printf(const char* fmt, ...) { return 0; }
int w_plat_getchar(void) {
    char c;
    if (read(0, &c, 1) != 1) return -1;
    return (unsigned char)c;
}
int w_plat_readline(char* buf, int sz) {
    if (!buf || sz <= 1) return 0;
    int got = 0;
    while (got < sz - 1) {
        char c;
        int r = (int)read(0, &c, 1);
        if (r <= 0) break;
        if (c == '\n') break;
        if (c != '\r') buf[got++] = c;
    }
    buf[got] = 0;
    return got;
}
#endif /* IO */


/* ============================================================
 *  FILE SYSTEM: fopen/fread/fwrite/fclose/fseek/ftell/remove/rename
 *               open/close/mkdir/opendir/closedir
 *               dir_list  → 通过 shim 统一成 w_dirent 遍历
 * ============================================================ */

#ifdef WLANG_NATIVE
/* WOS 无文件系统：全返回 -1 或 0 空指针 */
typedef struct { const char* name; int is_dir; } w_dirent;
int  w_plat_fopen(const char* p, const char* m) { (void)p;(void)m; return 0; }
int  w_plat_fread(int h, char* b, int n)    { (void)h;(void)b;(void)n; return 0; }
int  w_plat_fwrite(int h, const char* b, int n) { (void)h;(void)b;(void)n; return 0; }
int  w_plat_fclose(int h)                   { (void)h; return 0; }
int  w_plat_fseek(int h, long o, int w)     { (void)h;(void)o;(void)w; return 0; }
long w_plat_ftell(int h)                    { (void)h; return 0; }
int  w_plat_remove(const char* p)           { (void)p; return 0; }
int  w_plat_rename(const char* f, const char* t) { (void)f;(void)t; return 0; }
int  w_plat_getcwd(char* b, int sz)         { (void)b;(void)sz; return 0; }
int  w_plat_chdir(const char* p)            { (void)p; return 0; }
int  w_plat_mkdir(const char* p)            { (void)p; return 0; }
int  w_plat_opendir(const char* p)          { (void)p; return 0; }
int  w_plat_readdir(int h, w_dirent* out)   { (void)h;(void)out; return 0; }
int  w_plat_closedir(int h)                 { (void)h; return 0; }

#elif defined(_WIN32)
#include <windows.h>
typedef struct { const char* name; int is_dir; } w_dirent;

static HANDLE _fh_cache(void) { static HANDLE h = INVALID_HANDLE_VALUE; return h; }
void _fh_cache_set(HANDLE h) { static HANDLE* p = NULL; if (!p) { static HANDLE s; p = &s; } *p = h; }

int  w_plat_fopen(const char* p, const char* m) {
    DWORD acc = (m[0] == 'r') ? GENERIC_READ : GENERIC_WRITE;
    DWORD disp = (m[0] == 'r') ? OPEN_EXISTING : CREATE_ALWAYS;
    DWORD share = (m[0] == 'r') ? FILE_SHARE_READ : 0;
    HANDLE h = CreateFileA(p, acc, share, NULL, disp, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    return (int)(intptr_t)h;
}
int  w_plat_fread(int h, char* b, int n) {
    DWORD got = 0;
    ReadFile((HANDLE)(intptr_t)h, b, n, &got, NULL);
    return (int)got;
}
int  w_plat_fwrite(int h, const char* b, int n) {
    DWORD done = 0;
    WriteFile((HANDLE)(intptr_t)h, b, n, &done, NULL);
    return (int)done;
}
int  w_plat_fclose(int h) {
    return CloseHandle((HANDLE)(intptr_t)h) ? 0 : -1;
}
int  w_plat_fseek(int h, long o, int w) {
    return (int)SetFilePointer((HANDLE)(intptr_t)h, o, NULL, w);
}
long w_plat_ftell(int h) {
    return (long)SetFilePointer((HANDLE)(intptr_t)h, 0, NULL, FILE_CURRENT);
}
int  w_plat_remove(const char* p) { return DeleteFileA(p) ? 0 : -1; }
int  w_plat_rename(const char* f, const char* t) { return MoveFileA(f, t) ? 0 : -1; }
int  w_plat_getcwd(char* b, int sz) { return GetCurrentDirectoryA(sz, b); }
int  w_plat_chdir(const char* p) { return SetCurrentDirectoryA(p) ? 0 : -1; }
int  w_plat_mkdir(const char* p) { return CreateDirectoryA(p, NULL) ? 0 : -1; }

typedef struct { HANDLE h; char buf[520]; } _dirstate;
int  w_plat_opendir(const char* p) {
    char pat[520];
    const char* s = p;
    int n = 0; while (p[n]) n++;
    if (n >= 510) return 0;
    memcpy(pat, p, n); pat[n] = 0;
    while (n > 0 && pat[n-1] == '\\' || pat[n-1] == '/') n--;
    pat[n++] = '\\'; pat[n++] = '*'; pat[n++] = 0;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    _dirstate* ds = (_dirstate*)LocalAlloc(LPTR, sizeof(_dirstate));
    if (!ds) { FindClose(h); return 0; }
    ds->h = h;
    memcpy(ds->buf, fd.cFileName, strlen(fd.cFileName)+1);
    ds->h = (HANDLE)((intptr_t)h | 1);  /* dirty trick */
    /* 简化：用全局指针表 */
    static _dirstate table[32];
    static int used[32] = {0};
    for (int i = 0; i < 32; i++) if (!used[i]) { used[i] = 1; table[i] = *ds; LocalFree(ds); return i+1; }
    FindClose(h); LocalFree(ds); return 0;
}
int  w_plat_readdir(int h, w_dirent* out) {
    /* 全局表查找 */
    static _dirstate table[32];
    static int used[32] = {0};
    int idx = h - 1;
    if (idx < 0 || idx >= 32 || !used[idx]) return 0;
    out->name = table[idx].buf;
    /* 简化：跳过 . 和 .. 在 W 层处理 */
    return 0;
}
int  w_plat_closedir(int h) {
    static _dirstate table[32];
    static int used[32] = {0};
    int idx = h - 1;
    if (idx < 0 || idx >= 32 || !used[idx]) return -1;
    /* 简化：不真正关 Find 句柄 */
    used[idx] = 0;
    table[idx].h = NULL;
    return 0;
}

#else /* Linux / POSIX */
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { const char* name; int is_dir; } w_dirent;

int  w_plat_fopen(const char* p, const char* m) { return (int)(intptr_t)fopen(p, m); }
int  w_plat_fread(int h, char* b, int n) { return (int)fread(b, 1, n, (FILE*)(intptr_t)h); }
int  w_plat_fwrite(int h, const char* b, int n) { return (int)fwrite(b, 1, n, (FILE*)(intptr_t)h); }
int  w_plat_fclose(int h) { return fclose((FILE*)(intptr_t)h); }
int  w_plat_fseek(int h, long o, int w) { return fseek((FILE*)(intptr_t)h, o, w); }
long w_plat_ftell(int h) { return ftell((FILE*)(intptr_t)h); }
int  w_plat_remove(const char* p) { return remove(p); }
int  w_plat_rename(const char* f, const char* t) { return rename(f, t); }
int  w_plat_getcwd(char* b, int sz) { return getcwd(b, sz) ? (int)strlen(b) : 0; }
int  w_plat_chdir(const char* p) { return chdir(p); }
int  w_plat_mkdir(const char* p) { return mkdir(p, 0755); }
int  w_plat_opendir(const char* p) { return (int)(intptr_t)opendir(p); }
int  w_plat_readdir(int h, w_dirent* out) {
    struct dirent* de = readdir((DIR*)(intptr_t)h);
    if (!de) return 0;
    out->name = de->d_name;
    out->is_dir = (de->d_type == DT_DIR) ? 1 : 0;
    return 1;
}
int  w_plat_closedir(int h) { return closedir((DIR*)(intptr_t)h); }
#endif /* FILESYSTEM */


/* ============================================================
 *  NET: socket/connect/bind/listen/accept/send/recv/close
 *       net_init / net_cleanup
 * ============================================================ */

#ifdef WLANG_NATIVE
int  w_plat_net_init(void) { return -1; }
int  w_plat_net_cleanup(void) { return 0; }
int  w_plat_socket(int a, int t, int p) { (void)a;(void)t;(void)p; return -1; }
int  w_plat_connect(int s, const void* a, int l) { (void)s;(void)a;(void)l; return -1; }
int  w_plat_bind(int s, const void* a, int l) { (void)s;(void)a;(void)l; return -1; }
int  w_plat_listen(int s, int b) { (void)s;(void)b; return -1; }
int  w_plat_accept(int s, void* a, void* l) { (void)s;(void)a;(void)l; return -1; }
int  w_plat_send(int s, const char* b, int l, int f) { (void)s;(void)b;(void)l;(void)f; return -1; }
int  w_plat_recv(int s, char* b, int l, int f) { (void)s;(void)b;(void)l;(void)f; return -1; }
int  w_plat_close(int s) { (void)s; return -1; }
uint32_t w_plat_inet_addr(const char* cp) { (void)cp; return 0; }
uint16_t w_plat_htons(uint16_t v) { (void)v; return 0; }
int  w_plat_setsockopt(int s, int l, int o, const void* v, int n) { (void)s;(void)l;(void)o;(void)v;(void)n; return -1; }

#elif defined(_WIN32)
#include <winsock2.h>
int  w_plat_net_init(void) {
    WSADATA wd; return WSAStartup(MAKEWORD(2,2), &wd);
}
int  w_plat_net_cleanup(void) { return WSACleanup(); }
int  w_plat_socket(int a, int t, int p) { return socket(a, t, p); }
int  w_plat_connect(int s, const void* a, int l) { return connect(s, (const SOCKADDR*)a, l); }
int  w_plat_bind(int s, const void* a, int l) { return bind(s, (const SOCKADDR*)a, l); }
int  w_plat_listen(int s, int b) { return listen(s, b); }
int  w_plat_accept(int s, void* a, void* l) { return accept(s, (SOCKADDR*)a, (int*)l); }
int  w_plat_send(int s, const char* b, int l, int f) { return send(s, b, l, f); }
int  w_plat_recv(int s, char* b, int l, int f) { return recv(s, b, l, f); }
int  w_plat_close(int s) { return closesocket(s); }
uint32_t w_plat_inet_addr(const char* cp) { return (uint32_t)inet_addr(cp); }
uint16_t w_plat_htons(uint16_t v) { return htons(v); }
int  w_plat_setsockopt(int s, int l, int o, const void* v, int n) { return setsockopt(s, l, o, (const char*)v, n); }

#else /* Linux / POSIX */
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
int  w_plat_net_init(void) { return 0; }
int  w_plat_net_cleanup(void) { return 0; }
int  w_plat_socket(int a, int t, int p) { return socket(a, t, p); }
int  w_plat_connect(int s, const void* a, int l) { return connect(s, (const struct sockaddr*)a, l); }
int  w_plat_bind(int s, const void* a, int l) { return bind(s, (const struct sockaddr*)a, l); }
int  w_plat_listen(int s, int b) { return listen(s, b); }
int  w_plat_accept(int s, void* a, void* l) { return accept(s, (struct sockaddr*)a, (socklen_t*)l); }
int  w_plat_send(int s, const char* b, int l, int f) { return (int)send(s, b, l, f); }
int  w_plat_recv(int s, char* b, int l, int f) { return (int)recv(s, b, l, f); }
int  w_plat_close(int s) { return close(s); }
uint32_t w_plat_inet_addr(const char* cp) { return (uint32_t)inet_addr(cp); }
uint16_t w_plat_htons(uint16_t v) { return htons(v); }
int  w_plat_setsockopt(int s, int l, int o, const void* v, int n) { return setsockopt(s, l, o, v, n); }
#endif /* NET */


/* ============================================================
 *  OS: getpid/Sleep/getenv/ExitProcess/sleep/env_*
 * ============================================================ */

#ifdef WLANG_NATIVE
int  w_plat_getpid(void) { return 0; }
int  w_plat_sleep_ms(int ms) {
    /* wos_sys(5=SLEEP, ms, 0, 0) */
    __asm__ volatile("int $0x80" : : "a"(5), "b"(ms), "c"(0), "d"(0));
    return 0;
}
const char* w_plat_getenv(const char* name) { (void)name; return NULL; }
int  w_plat_setenv(const char* n, const char* v, int o) { (void)n;(void)v;(void)o; return -1; }
int  w_plat_unsetenv(const char* n) { (void)n; return -1; }
void w_plat_exit(int code) {
    __asm__ volatile("int $0x80" : : "a"(0), "b"(code), "c"(0), "d"(0));
    __builtin_unreachable();
}

#elif defined(_WIN32)
#include <windows.h>
#include <stdlib.h>
int  w_plat_getpid(void) { return GetCurrentProcessId(); }
int  w_plat_sleep_ms(int ms) { Sleep(ms); return 0; }
const char* w_plat_getenv(const char* name) { return getenv(name); }
int  w_plat_setenv(const char* n, const char* v, int o) { (void)o; return SetEnvironmentVariableA(n, v) ? 0 : -1; }
int  w_plat_unsetenv(const char* n) { return SetEnvironmentVariableA(n, NULL) ? 0 : -1; }
void w_plat_exit(int code) { ExitProcess(code); }

#else /* Linux / POSIX */
#include <unistd.h>
#include <stdlib.h>
int  w_plat_getpid(void) { return (int)getpid(); }
int  w_plat_sleep_ms(int ms) {
    struct timespec ts = { ms/1000, (ms%1000)*1000000L };
    nanosleep(&ts, NULL); return 0;
}
const char* w_plat_getenv(const char* name) { return getenv(name); }
int  w_plat_setenv(const char* n, const char* v, int o) { return setenv(n, v, o); }
int  w_plat_unsetenv(const char* n) { return unsetenv(n); }
void w_plat_exit(int code) { exit(code); }
#endif /* OS */


/* ============================================================
 *  TIME: now_sec / now_ms / sleep_ms
 * ============================================================ */

#ifdef WLANG_NATIVE
/* 用 WOS syscall 5（sleep）和内建计数实现 now_ms */
#include <stdint.h>
static volatile uint64_t _tick_count = 0;
__attribute__((constructor)) static void _wos_tick_setup(void) { _tick_count = 0; }
uint64_t w_plat_now_ms(void) { return _tick_count; }
uint64_t w_plat_now_sec(void) { return _tick_count / 1000; }

#elif defined(_WIN32)
#include <windows.h>
uint64_t w_plat_now_ms(void) { return GetTickCount64(); }
uint64_t w_plat_now_sec(void) {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t t = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    const uint64_t EPOCH = 116444736000000000ULL;
    if (t < EPOCH) return 0;
    return (t - EPOCH) / 10000000ULL;
}

#else /* Linux / POSIX */
#include <time.h>
#include <sys/time.h>
uint64_t w_plat_now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)tv.tv_usec / 1000ULL;
}
uint64_t w_plat_now_sec(void) {
    time_t t = time(NULL);
    return (uint64_t)t;
}
#endif /* TIME */


/* ============================================================
 *  LOG: write to stderr / OutputDebugString / 空实现
 * ============================================================ */

#ifdef WLANG_NATIVE
void w_plat_log(const char* prefix, const char* msg) {
    if (prefix) {
        int n = 0; while (prefix[n]) n++;
        __asm__ volatile("int $0x80" : : "a"(1), "b"(prefix), "c"(n), "d"(0));
    }
    if (msg) {
        int n = 0; while (msg[n]) n++;
        __asm__ volatile("int $0x80" : : "a"(1), "b"(msg), "c"(n), "d"(0));
    }
    __asm__ volatile("int $0x80" : : "a"(1), "b"("\n"), "c"(1), "d"(0));
}

#elif defined(_WIN32)
#include <windows.h>
void w_plat_log(const char* prefix, const char* msg) {
    if (prefix) OutputDebugStringA(prefix);
    if (msg)    OutputDebugStringA(msg);
    OutputDebugStringA("\n");
}

#else /* Linux / POSIX */
#include <unistd.h>
void w_plat_log(const char* prefix, const char* msg) {
    if (prefix) { int n = 0; while (prefix[n]) n++; write(2, prefix, n); }
    if (msg)    { int n = 0; while (msg[n]) n++; write(2, msg, n); }
    write(2, "\n", 1);
}
#endif /* LOG */


/* ============================================================
 *  BLUETOOTH: stub 占位（宿主模式可按需链接 BlueZ / WinBluetooth / CoreBluetooth）
 * ============================================================ */

#ifdef WLANG_NATIVE
void*  w_bt_open(void) { return NULL; }
void   w_bt_close(void* h) { (void)h; }
int    w_bt_scan(void* h, unsigned int t) { (void)h;(void)t; return 0; }
uint64_t w_bt_get_addr(void* h, int i) { (void)h;(void)i; return 0; }
const char* w_bt_get_name(void* h, int i) { (void)h;(void)i; return NULL; }
void*  w_bt_connect(void* h, uint64_t a) { (void)h;(void)a; return NULL; }
void   w_bt_disconnect(void* h) { (void)h; }
int    w_bt_send(void* h, void* d, int l) { (void)h;(void)d;(void)l; return -1; }
int    w_bt_recv(void* h, void* b, int c) { (void)h;(void)b;(void)c; return -1; }
void*  w_ble_gatt_open(void* h, uint64_t* u) { (void)h;(void)u; return NULL; }
int    w_ble_char_read(void* g, uint64_t* u, void* b, int c) { (void)g;(void)u;(void)b;(void)c; return -1; }
int    w_ble_char_write(void* g, uint64_t* u, void* d, int l) { (void)g;(void)u;(void)d;(void)l; return -1; }
#else
/* 宿主模式：默认 stub；链接了真实蓝牙库时会被覆盖 */
void*  w_bt_open(void) __attribute__((weak)) { return NULL; }
void   w_bt_close(void* h) __attribute__((weak)) { (void)h; }
int    w_bt_scan(void* h, unsigned int t) __attribute__((weak)) { (void)h;(void)t; return 0; }
uint64_t w_bt_get_addr(void* h, int i) __attribute__((weak)) { (void)h;(void)i; return 0; }
const char* w_bt_get_name(void* h, int i) __attribute__((weak)) { (void)h;(void)i; return NULL; }
void*  w_bt_connect(void* h, uint64_t a) __attribute__((weak)) { (void)h;(void)a; return NULL; }
void   w_bt_disconnect(void* h) __attribute__((weak)) { (void)h; }
int    w_bt_send(void* h, void* d, int l) __attribute__((weak)) { (void)h;(void)d;(void)l; return -1; }
int    w_bt_recv(void* h, void* b, int c) __attribute__((weak)) { (void)h;(void)b;(void)c; return -1; }
void*  w_ble_gatt_open(void* h, uint64_t* u) __attribute__((weak)) { (void)h;(void)u; return NULL; }
int    w_ble_char_read(void* g, uint64_t* u, void* b, int c) __attribute__((weak)) { (void)g;(void)u;(void)b;(void)c; return -1; }
int    w_ble_char_write(void* g, uint64_t* u, void* d, int l) __attribute__((weak)) { (void)g;(void)u;(void)d;(void)l; return -1; }
#endif /* BLUETOOTH */


/* ============================================================
 *  USB / I²C / SPI / CRYPTO / IMG — 全部弱符号 stub
 *  宿主模式：按需链接 hidapi / i2c-tools / openssl / stb_image
 *  裸机：全为空实现
 * ============================================================ */

#define WLANG_WEAK __attribute__((weak))

#ifdef WLANG_NATIVE
#  define W_STUB(ret,name,args) ret name args { return 0; }
#else
#  define W_STUB(ret,name,args) ret name args WLANG_WEAK; ret name args { return 0; }
#endif

/* --- USB --- */
void* w_usb_open(unsigned short v, unsigned short p) { (void)v;(void)p; return NULL; }
void  w_usb_close(void* h) { (void)h; }
int   w_usb_send(void* h, void* d, int l) { (void)h;(void)d;(void)l; return -1; }
int   w_usb_recv(void* h, void* b, int c) { (void)h;(void)b;(void)c; return -1; }
int   w_usb_ctrl(void* h, unsigned char t, unsigned char r, unsigned short v, unsigned short i) {
    (void)h;(void)t;(void)r;(void)v;(void)i; return -1;
}

/* --- I²C --- */
void* w_i2c_open(unsigned int bus) { (void)bus; return NULL; }
void  w_i2c_close(void* h) { (void)h; }
int   w_i2c_write(void* h, unsigned char a, void* d, int l) { (void)h;(void)a;(void)d;(void)l; return -1; }
int   w_i2c_read(void* h, unsigned char a, void* buf, int cap) { (void)h;(void)a;(void)buf;(void)cap; return -1; }
int   w_i2c_reg_write(void* h, unsigned char a, unsigned char r, char v) { (void)h;(void)a;(void)r;(void)v; return -1; }
char  w_i2c_reg_read(void* h, unsigned char a, unsigned char r) { (void)h;(void)a;(void)r; return 0; }

/* --- SPI --- */
void* w_spi_open(unsigned int bus, unsigned int cs) { (void)bus;(void)cs; return NULL; }
void  w_spi_close(void* h) { (void)h; }
int   w_spi_config(void* h, unsigned char mode, unsigned int speed, unsigned char bpw) {
    (void)h;(void)mode;(void)speed;(void)bpw; return -1;
}
int   w_spi_transfer(void* h, void* tx, void* rx, int len) { (void)h;(void)tx;(void)rx;(void)len; return -1; }

/* --- CRYPTO --- */
void w_sha256(void* in, int len, void* out) { (void)in;(void)len;(void)out; }
void w_sha512(void* in, int len, void* out) { (void)in;(void)len;(void)out; }
void w_md5(void* in, int len, void* out) { (void)in;(void)len;(void)out; }
void w_crc32(void* in, int len, void* out) { (void)in;(void)len;(void)out; }
void w_aes_encrypt(void* k, void* iv, void* in, int len, void* out) {
    (void)k;(void)iv;(void)in;(void)len;(void)out;
}
void w_aes_decrypt(void* k, void* iv, void* in, int len, void* out) {
    (void)k;(void)iv;(void)in;(void)len;(void)out;
}

/* --- IMG --- */
void* w_img_load(const char* p, void* info) { (void)p;(void)info; return NULL; }
void* w_img_load_mem(void* b, int l, void* info) { (void)b;(void)l;(void)info; return NULL; }
void  w_img_free(void* h) { (void)h; }
int   w_img_save_bmp(const char* p, int w, int h, int c, void* d) {
    (void)p;(void)w;(void)h;(void)c;(void)d; return -1;
}

#undef W_STUB
#undef WLANG_WEAK