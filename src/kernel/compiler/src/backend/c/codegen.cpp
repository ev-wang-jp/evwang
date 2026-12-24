#include "codegen.h"
#include "../../frontend/ast.h"
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <functional>
#include <set>
#include <unordered_map>
#include <algorithm>

namespace wlang {

// 泛型单态化产生的 mangled 名含 '@'（如 identity@w32），非合法 C 标识符，
// 净化为下划线连接形式（identity_w32），保证函数定义与调用点一致。
static std::string cFnName(const std::string& name) {
    std::string out = name;
    for (char& c : out) if (c == '@') c = '_';
    // 内置函数映射
    if (out == "println") return "puts";
    if (out == "print") return "fputs";
    return out;
}

static const char* kRuntimeEmbedded = R"(
/* === begin embedded runtime === */
#ifdef _MSC_VER
#define __thread __declspec(thread)
#endif
/* gc_runtime.h */
#ifndef W_GC_RUNTIME_H
#define W_GC_RUNTIME_H
#include <stdint.h>
#include <stddef.h>
typedef struct _w_gc_block {
    uint8_t  marked;
    uint8_t  type_tag;
    uint16_t align;
    uint32_t size;
    struct _w_gc_block* next;
} w_gc_block;
#define W_GC_HEADER_SIZE 16
void  w_gc_init(void);
void* w_gc_alloc(size_t size);
void  w_gc_free(void* p);
void  w_gc_pin(void* p);
void  w_gc_unpin(void* p);
void  w_gc_register_root(void* p);
void  w_gc_unregister_root(void* p);
void  w_gc_collect(void);
void  w_gc_enable_auto(void);
size_t w_gc_used_bytes(void);
size_t w_gc_total_blocks(void);
size_t w_gc_pin_count(void);
void  w_gc_dump(FILE* f);
void  w_bounds_check(size_t arr_len, size_t index, const char* file, int line);
void  w_null_check(const void* p, const char* file, int line);
#endif

/* except_runtime.h */
#ifndef W_EXCEPT_RUNTIME_H
#define W_EXCEPT_RUNTIME_H
#include <stdint.h>
#include <stddef.h>
typedef struct w_except_buf {
    jmp_buf      jb;
    int          code;
    void*        value;
    const char*  file;
    int          line;
    struct w_except_buf* prev;
} w_except_buf;
#define w_try_enter(buf) (w_except_push((buf)), setjmp((buf)->jb))
void w_try_exit(void);
void w_throw(int code, void* value, const char* file, int line);
void w_except_push(w_except_buf* buf);
void w_except_pop(void);
int  w_get_code(void);
void*w_get_value(void);
const char* w_get_file(void);
int  w_get_line(void);
#endif

/* coro_runtime.h */
#ifndef W_CORO_RUNTIME_H
#define W_CORO_RUNTIME_H
#include <stdint.h>
#include <stddef.h>
struct w_coro;
typedef struct w_chan {
    void*  buf;
    int    elem_size;
    int    cap, head, tail, count;
    struct w_coro* senders;
    struct w_coro* receivers;
    int    closed;
} w_chan;
void w_scheduler_init(void);
void w_scheduler_run(void);
void w_go(void (*fn)(void*), void* arg, size_t arg_size);
void w_yield(void);
void w_sleep_ms(int ms);
w_chan* w_chan_make(int elem_size, int cap);
void    w_chan_send(w_chan* ch, void* data);
int     w_chan_recv(w_chan* ch, void* data);
void    w_chan_close(w_chan* ch);
void    w_mutex_init(void* m);
void    w_mutex_lock(void* m);
void    w_mutex_unlock(void* m);
void    w_wg_add(void* wg, int n);
void    w_wg_wait(void* wg);
#endif

/* gc_runtime.c 鈥?implementation */
static w_gc_block*  g_heap_head = NULL;
static size_t       g_used_bytes = 0;
static size_t       g_next_auto_gc = 4096;
static size_t       g_allocated_since_gc = 0;
static int          g_auto_enabled = 0;
#define W_GC_MAX_EXTRA_ROOTS 256
static void*        g_extra_roots[W_GC_MAX_EXTRA_ROOTS];
static int          g_extra_root_count = 0;
static int          g_inited = 0;

void w_gc_init(void) {
    if (g_inited) return;
    g_inited = 1;
    g_heap_head = NULL;
    g_used_bytes = 0;
    g_next_auto_gc = 4096;
    g_allocated_since_gc = 0;
    g_auto_enabled = 0;
    g_extra_root_count = 0;
}
void w_gc_enable_auto(void) { g_auto_enabled = 1; }

static w_gc_block* _block_from_ptr(void* p) {
    if (!p) return NULL;
    uint8_t* u = (uint8_t*)p;
    return (w_gc_block*)(u - W_GC_HEADER_SIZE);
}

void* w_gc_alloc(size_t size) {
    if (!g_inited) w_gc_init();
    g_allocated_since_gc += size + W_GC_HEADER_SIZE;
    if (g_auto_enabled && g_allocated_since_gc >= g_next_auto_gc) {
        w_gc_collect();
        g_next_auto_gc = g_used_bytes + 4096;
    }
    w_gc_block* b = (w_gc_block*)malloc(W_GC_HEADER_SIZE + size);
    if (!b) {
        w_gc_collect();
        b = (w_gc_block*)malloc(W_GC_HEADER_SIZE + size);
        if (!b) return NULL;
    }
    memset(b, 0, W_GC_HEADER_SIZE + size);
    b->size = (uint32_t)size;
    b->marked = 0;
    b->type_tag = 0;
    b->align = 8;
    b->next = g_heap_head;
    g_heap_head = b;
    g_used_bytes += size;
    return (void*)((uint8_t*)b + W_GC_HEADER_SIZE);
}

void w_gc_free(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (!b) return;
    w_gc_block** pp = &g_heap_head;
    while (*pp) {
        if (*pp == b) { *pp = b->next; break; }
        pp = &(*pp)->next;
    }
    g_used_bytes -= b->size;
    free(b);
}

void w_gc_pin(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (b) b->type_tag |= 1;
}
void w_gc_unpin(void* p) {
    w_gc_block* b = _block_from_ptr(p);
    if (b) b->type_tag &= ~1;
}

void w_gc_register_root(void* p) {
    if (g_extra_root_count < W_GC_MAX_EXTRA_ROOTS)
        g_extra_roots[g_extra_root_count++] = p;
}
void w_gc_unregister_root(void* p) {
    for (int i = 0; i < g_extra_root_count; i++) {
        if (g_extra_roots[i] == p) {
            g_extra_roots[i] = g_extra_roots[--g_extra_root_count];
            return;
        }
    }
}

static uint8_t* _get_stack_base(void) {
#if defined(__GNUC__) || defined(__clang__)
    return (uint8_t*)__builtin_frame_address(0);
#elif defined(_MSC_VER)
    return (uint8_t*)_AddressOfReturnAddress();
#else
    return NULL;
#endif
}

static void w_gc_scan_stack_manual(uint8_t* base, size_t len) {
    size_t off = 0;
#ifdef _MSC_VER
    __try {
#endif
    for (; off + sizeof(void*) <= len; off += sizeof(void*)) {
        void** pp = (void**)(base + off);
        void* p = *pp;
        if (!p) continue;
        for (w_gc_block* b = g_heap_head; b; b = b->next) {
            uint8_t* us = (uint8_t*)b + W_GC_HEADER_SIZE;
            uint8_t* ue = us + b->size;
            if ((uint8_t*)p >= us && (uint8_t*)p < ue) {
                b->marked = 2;
                break;
            }
        }
    }
#ifdef _MSC_VER
    } __except(1) {
    }
#endif
}

static void w_gc_scan_roots(void) {
    uint8_t* base = _get_stack_base();
    if (base) w_gc_scan_stack_manual(base, 64 * 1024);
    for (int i = 0; i < g_extra_root_count; i++) {
        w_gc_block* b = _block_from_ptr(g_extra_roots[i]);
        if (b) b->marked = 2;
    }
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        if (b->type_tag & 1) b->marked = 2;
    }
}

static void _mark_children(w_gc_block* b) {
    if (!b) return;
    uint8_t* us = (uint8_t*)b + W_GC_HEADER_SIZE;
    uint8_t* ue = us + b->size;
    for (uint8_t* p = us; p + sizeof(void*) <= ue; p += sizeof(void*)) {
        void* child = *(void**)p;
        if (!child) continue;
        for (w_gc_block* cb = g_heap_head; cb; cb = cb->next) {
            uint8_t* cs = (uint8_t*)cb + W_GC_HEADER_SIZE;
            uint8_t* ce = cs + cb->size;
            if ((uint8_t*)child >= cs && (uint8_t*)child < ce) {
                if (cb->marked < 2) { cb->marked = 2; _mark_children(cb); }
                break;
            }
        }
    }
}

void w_gc_collect(void) {
    if (!g_inited || !g_heap_head) return;
    for (w_gc_block* b = g_heap_head; b; b = b->next) b->marked = 0;
    w_gc_scan_roots();
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        if (b->marked) _mark_children(b);
    }
    w_gc_block* prev = NULL;
    w_gc_block* b = g_heap_head;
    while (b) {
        if (!b->marked && !(b->type_tag & 1)) {
            w_gc_block* dead = b;
            if (prev) prev->next = b->next;
            else g_heap_head = b->next;
            w_gc_block* next = b->next;
            g_used_bytes -= dead->size;
            free(dead);
            b = next;
        } else {
            prev = b;
            b = b->next;
        }
    }
    g_allocated_since_gc = 0;
}

size_t w_gc_used_bytes(void) { return g_used_bytes; }
size_t w_gc_total_blocks(void) {
    size_t n = 0;
    for (w_gc_block* b = g_heap_head; b; b = b->next) n++;
    return n;
}
size_t w_gc_pin_count(void) {
    size_t n = 0;
    for (w_gc_block* b = g_heap_head; b; b = b->next)
        if (b->type_tag & 1) n++;
    return n;
}
void w_gc_dump(FILE* f) {
    fprintf(f, "=== W GC heap dump ===\n");
    fprintf(f, "total blocks: %zu used: %zu bytes pinned: %zu\n",
            w_gc_total_blocks(), g_used_bytes, w_gc_pin_count());
    for (w_gc_block* b = g_heap_head; b; b = b->next) {
        fprintf(f, "  block %p  user=%zuB  marked=%d  pinned=%d\n",
                (void*)b, b->size, b->marked, (b->type_tag & 1) ? 1 : 0);
    }
}

void w_bounds_check(size_t arr_len, size_t index, const char* file, int line) {
    if (index >= arr_len) {
        fprintf(stderr, "W runtime: bounds check failed: index=%zu len=%zu at %s:%d\n",
                index, arr_len, file ? file : "?", line);
        abort();
    }
}
void w_null_check(const void* p, const char* file, int line) {
    if (!p) {
        fprintf(stderr, "W runtime: null pointer dereference at %s:%d\n",
                file ? file : "?", line);
        abort();
    }
}

/* except_runtime.c 鈥?implementation */
#include <setjmp.h>
static __thread w_except_buf* g_except_top = NULL;
static __thread int           g_except_code = 0;
static __thread void*         g_except_value = NULL;
static __thread const char*   g_except_file = NULL;
static __thread int           g_except_line = 0;

void w_except_push(w_except_buf* buf) {
    buf->prev = g_except_top;
    g_except_top = buf;
}
void w_except_pop(void) {
    if (g_except_top) g_except_top = g_except_top->prev;
}
void w_try_exit(void) {
    w_except_pop();
}
void w_throw(int code, void* value, const char* file, int line) {
    g_except_code = code;
    g_except_value = value;
    g_except_file = file;
    g_except_line = line;
    if (g_except_top) longjmp(g_except_top->jb, code);
    fprintf(stderr, "W runtime: uncaught throw code=%d at %s:%d\n",
            code, file ? file : "?", line);
    abort();
}
int  w_get_code(void)  { return g_except_code; }
void*w_get_value(void) { return g_except_value; }
const char* w_get_file(void) { return g_except_file; }
int  w_get_line(void)  { return g_except_line; }

/* coro_runtime.c 鈥?minimal stub implementation */
#include <stdlib.h>
#include <string.h>
typedef struct w_go_entry {
    void (*fn)(void*);
    void* arg;
    size_t arg_size;
    struct w_go_entry* next;
} w_go_entry;
static w_go_entry* g_go_queue = NULL;

void w_scheduler_init(void) { g_go_queue = NULL; }
void w_scheduler_run(void) {
    while (g_go_queue) {
        w_go_entry* e = g_go_queue;
        g_go_queue = e->next;
        void* arg = NULL;
        if (e->arg_size > 0) {
            arg = malloc(e->arg_size);
            if (arg) memcpy(arg, e->arg, e->arg_size);
        }
        free(e->arg);
        e->fn(arg);
        if (arg) free(arg);
        free(e);
    }
}
void w_go(void (*fn)(void*), void* arg, size_t arg_size) {
    w_go_entry* e = (w_go_entry*)malloc(sizeof(w_go_entry));
    e->fn = fn;
    e->arg_size = arg_size;
    e->arg = arg_size > 0 ? malloc(arg_size) : NULL;
    if (arg_size > 0 && e->arg) memcpy(e->arg, arg, arg_size);
    e->next = g_go_queue;
    g_go_queue = e;
    void* a = e->arg;
    e->fn(a);
    free(e->arg);
    free(e);
}
void w_yield(void) { }
void w_sleep_ms(int ms) { (void)ms; }

w_chan* w_chan_make(int elem_size, int cap) {
    w_chan* c = (w_chan*)calloc(1, sizeof(w_chan));
    c->elem_size = elem_size;
    c->cap = cap;
    c->buf = cap > 0 ? calloc(cap, elem_size) : NULL;
    return c;
}
void w_chan_send(w_chan* ch, void* data) {
    if (!ch || ch->closed) return;
    if (ch->cap > 0 && ch->buf) {
        uint8_t* base = (uint8_t*)ch->buf;
        memcpy(base + ch->tail * ch->elem_size, data, ch->elem_size);
        ch->tail = (ch->tail + 1) % ch->cap;
        ch->count++;
    }
}
int w_chan_recv(w_chan* ch, void* data) {
    if (!ch || ch->count <= 0) return 0;
    uint8_t* base = (uint8_t*)ch->buf;
    memcpy(data, base + ch->head * ch->elem_size, ch->elem_size);
    ch->head = (ch->head + 1) % ch->cap;
    ch->count--;
    return 1;
}
void w_chan_close(w_chan* ch) { if (ch) ch->closed = 1; }

void w_mutex_init(void* m) { (void)m; }
void w_mutex_lock(void* m) { (void)m; }
void w_mutex_unlock(void* m) { (void)m; }

/* === end embedded runtime === */
)";



static std::string escCStr(const std::string& s) {
    std::string r;
    r.reserve(s.size() + 4);
    for (char c : s) {
        switch (c) {
            case '\\': r += "\\\\"; break;
            case '"':  r += "\\\""; break;
            case '\n': r += "\\n";  break;
            case '\t': r += "\\t";  break;
            case '\r': r += "\\r";  break;
            case '\0': r += "\\0";  break;
            default:   r += c;
        }
    }
    return r;
}

static const char* cOp(Tok t) {
    switch (t) {
        case Tok::Plus:   return "+";
        case Tok::Minus:  return "-";
        case Tok::Star:   return "*";
        case Tok::Slash:  return "/";
        case Tok::Percent:return "%";
        case Tok::EqEq:   return "==";
        case Tok::NotEq:  return "!=";
        case Tok::Lt:     return "<";
        case Tok::Gt:     return ">";
        case Tok::Le:     return "<=";
        case Tok::Ge:     return ">=";
        case Tok::And:    return "&&";
        case Tok::Or:     return "||";
        case Tok::Amp:    return "&";
        case Tok::BitOr:  return "|";
        case Tok::BitXor: return "^";
        case Tok::Shl:    return "<<";
        case Tok::Shr:    return ">>";
        default: return "?";
    }
}

static bool isCRTName(const std::string& n) {
    static const char* names[] = {
        "puts","printf","sprintf","fprintf","snprintf",
        "scanf","sscanf","fscanf","gets","fgets","getchar","putchar",
        "malloc","free","calloc","realloc","strlen","strcpy","strcat",
        "strcmp","strncmp","strdup","memcpy","memset","memmove",
        "fopen","fread","fwrite","fclose",
        "putchar","getchar","fseek","ftell","remove","rename",
        "getenv","setenv","unsetenv",
    };
    for (auto s : names) if (n == s) return true;
    return false;
}static const char* externLib(const std::string& n) {
    struct M { const char* name; const char* lib; };
    static const M m[] = {
        {"MessageBoxA","user32.lib"},{"FindWindowA","user32.lib"},
        {"GetWindowTextA","user32.lib"},{"SetWindowTextA","user32.lib"},
        {"ShowWindow","user32.lib"},{"DestroyWindow","user32.lib"},
        {"WSAStartup","ws2_32.lib"},{"WSACleanup","ws2_32.lib"},
        {"WSAGetLastError","ws2_32.lib"},
        {"socket","ws2_32.lib"},{"closesocket","ws2_32.lib"},
        {"shutdown","ws2_32.lib"},{"bind","ws2_32.lib"},
        {"connect","ws2_32.lib"},{"listen","ws2_32.lib"},
        {"accept","ws2_32.lib"},{"send","ws2_32.lib"},{"recv","ws2_32.lib"},
        {"inet_addr","ws2_32.lib"},{"inet_ntoa","ws2_32.lib"},
        {"gethostbyname","ws2_32.lib"},{"setsockopt","ws2_32.lib"},
        {"select","ws2_32.lib"},{"getaddrinfo","ws2_32.lib"},
        {"htons","ws2_32.lib"},{"htonl","ws2_32.lib"},
        {"CommandLineToArgvA","shell32.lib"},
        {"wdb_open","wdb.lib"},{"wdb_close","wdb.lib"},
        {"wdb_exec","wdb.lib"},{"wdb_query","wdb.lib"},
        {"wdb_cols","wdb.lib"},{"wdb_rows","wdb.lib"},
        {"wdb_colname","wdb.lib"},{"wdb_cell","wdb.lib"},
        {"wdb_last_insert_id","wdb.lib"},{"wdb_changes","wdb.lib"},
        {"wdb_is_open","wdb.lib"},{"wdb_has_table","wdb.lib"},
        {"wdb_table_exists","wdb.lib"},{"wdb_persist","wdb.lib"},
        {"wdb_persist_all","wdb.lib"},{"wdb_err","wdb.lib"},
        {"wdb_cell_ptr","wdb.lib"},{"wdb_colname_ptr","wdb.lib"},
    };
    for (auto& x : m) if (n == x.name) return x.lib;
    return nullptr;
}

static std::string cType(const Type& t);

static std::string cExpr(Expr* e, const std::vector<std::unordered_map<std::string, LocalInfo>>& scopes);

static int c_localOff = 0;
static int c_maxFrameOff = 0;
static Module* c_module = nullptr;
static bool c_safeMode = false;
static std::set<std::string> c_globalVarSet;
static std::unordered_map<std::string, long long> c_constValues;

static int cFieldOffset(const std::string& objName, const std::string& fieldName) {
    if (!c_module) return 0;
    for (auto& obj : c_module->objs) {
        if (obj.name == objName) {
            int off = 0;
            for (auto& f : obj.fields) {
                if (f.name == fieldName) return off;
                off += f.type.size();
            }
        }
    }
    return 0;
}

static int cStructSize(const std::string& objName) {
    if (!c_module) return 8;
    for (auto& obj : c_module->objs) {
        if (obj.name == objName) {
            int sz = 0;
            for (auto& f : obj.fields) sz += f.type.size();
            return sz < 8 ? 8 : sz;
        }
    }
    return 8;
}

static Type cFieldType(const std::string& objName, const std::string& fieldName) {
    if (c_module) {
        for (auto& obj : c_module->objs) {
            if (obj.name == objName) {
                for (auto& f : obj.fields) {
                    if (f.name == fieldName) return f.type;
                }
            }
        }
    }
    return Type{TypeKind::W64};
}



static std::string cMemExpr(const std::string& name,
                            const std::vector<std::unordered_map<std::string, LocalInfo>>& scopes) {
    for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
        auto f = it->find(name);
        if (f != it->end()) {
            const LocalInfo& li = f->second;
            char buf[64];
            sprintf(buf, "%d", li.offset);
            if (li.isArray) {
                return "(__frame + " + std::string(buf) + ")";
            }
            return "*(int64_t*)(__frame + " + std::string(buf) + ")";
        }
    }
    if (c_globalVarSet.count(name)) return name;
    return "w_undefined_ref(\"" + name + "\")";
}

static std::string cExpr(Expr* e, const std::vector<std::unordered_map<std::string, LocalInfo>>& scopes) {
    if (!e) return "0";
    switch (e->kind) {
        case ExprKind::IntLit:
            return std::to_string(e->ival);
        case ExprKind::StrLit:
            return std::string("(char[]){\"") + escCStr(e->str) + "\"}";
        case ExprKind::Var:
            return cMemExpr(e->name, scopes);
        case ExprKind::Bin: {
            std::string l = cExpr(e->lhs.get(), scopes);
            std::string r = cExpr(e->rhs.get(), scopes);
            std::string op = cOp(e->op);
            return "(" + l + " " + op + " " + r + ")";
        }
        case ExprKind::Unary: {
            if (e->unop == Tok::Minus) return "(-" + cExpr(e->operand.get(), scopes) + ")";
            if (e->unop == Tok::Not)   return "(!" + cExpr(e->operand.get(), scopes) + ")";
            if (e->unop == Tok::BitNot) return "(~" + cExpr(e->operand.get(), scopes) + ")";
            if (e->unop == Tok::Amp) {
                if (e->operand && e->operand->kind == ExprKind::Var) {
                    const LocalInfo* li = nullptr;
                    for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
                        auto f = it->find(e->operand->name);
                        if (f != it->end()) { li = &f->second; break; }
                    }
                    if (li) {
                        char buf[64]; sprintf(buf, "%d", li->offset);
                        return "((int64_t)(__frame + " + std::string(buf) + "))";
                    }
                }
                return "0";
            }
            if (e->unop == Tok::Star) {
                return "(*(int64_t*)(" + cExpr(e->operand.get(), scopes) + "))";
            }
            return cExpr(e->operand.get(), scopes);
        }
        case ExprKind::Assign: {
            std::string lhs;
            if (e->target && e->target->kind == ExprKind::Var) {
                lhs = cMemExpr(e->target->name, scopes);
            } else if (e->target) {
                lhs = cExpr(e->target.get(), scopes);
            } else {
                lhs = "0";
            }
            return lhs + " = " + cExpr(e->rhs.get(), scopes);
        }
        case ExprKind::Cast: {
            std::string st = cExpr(e->castSrc.get(), scopes);
            return "(" + cType(e->castType) + ")(" + st + ")";
        }
        case ExprKind::Call: {
            if (e->callee == "mem8" || e->callee == "mem16" ||
                e->callee == "mem32" || e->callee == "mem64") {
                std::string w;
                if (e->callee == "mem8")  w = "uint8_t";
                else if (e->callee == "mem16") w = "uint16_t";
                else if (e->callee == "mem32") w = "uint32_t";
                else                        w = "uint64_t";
                std::string addr = cExpr(e->args[0].get(), scopes);
                if (e->args.size() >= 2) {
                    std::string val = cExpr(e->args[1].get(), scopes);
                    return "(*(volatile " + w + "*)(" + addr + ") = (" + val + "))";
                }
                return "(*(volatile " + w + "*)(" + addr + "))";
            }
            std::string args;
            for (size_t i = 0; i < e->args.size(); i++) {
                if (i) args += ", ";
                args += cExpr(e->args[i].get(), scopes);
            }
            return cFnName(e->callee) + "(" + args + ")";
        }

        case ExprKind::GcNew: {
            int allocSize = e->allocType.size();
            if (e->allocType.kind == TypeKind::Obj) {
                allocSize = cStructSize(e->allocType.objName);
            }
            return "w_gc_alloc(" + std::to_string(allocSize) + ")";
        }

        case ExprKind::StackNew:
            return "alloca(" + std::to_string(e->allocType.size()) + ")";

        case ExprKind::ChanMake: {
            std::string es = e->chanElemType.empty() ? "sizeof(int)" : "sizeof(int)";
            std::string cap = e->chanCap ? cExpr(e->chanCap.get(), scopes) : "0";
            return "w_chan_make(" + es + ", " + cap + ")";
        }

        case ExprKind::ChanRecv: {
            std::string ch = cExpr(e->recvChan.get(), scopes);
            return "w_chan_recv(" + ch + ", &(int){0})";
        }

        case ExprKind::GoCall: {
            std::string fn = e->goCallee;
            std::string args;
            if (!e->goArgs.empty()) {
                args = cExpr(e->goArgs[0].get(), scopes);
                return "w_go((void(*)(void*))" + fn + ", &(int64_t){" + args + "}, sizeof(int64_t))";
            }
            return "w_go((void(*)(void*))" + fn + ", NULL, 0)";
        }
        case ExprKind::ArrayInit: {
            std::string out = "{";
            for (size_t i = 0; i < e->args.size(); i++) {
                if (i) out += ", ";
                out += cExpr(e->args[i].get(), scopes);
            }
            out += "}";
            return out;
        }

        case ExprKind::Index: {
            std::string base = cExpr(e->base.get(), scopes);
            std::string idx = cExpr(e->index.get(), scopes);
            bool isStackArray = false;
            bool isArgv = false;
            if (e->base && e->base->kind == ExprKind::Var) {
                for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
                    auto f = it->find(e->base->name);
                    if (f != it->end() && f->second.isArray) {
                        isStackArray = true;
                        break;
                    }
                }
                if (e->base->name == "argv") isArgv = true;
            }
            int elemSize = isStackArray ? 8 : (isArgv ? 8 : e->type.size());
            return "(*(int64_t*)((char*)" + base + " + (long)" + idx + " * " + std::to_string(elemSize) + "))";
        }

        case ExprKind::Star: {
            std::string operand = cExpr(e->operand.get(), scopes);
            if (c_safeMode) {
                return "(w_null_check((void*)" + operand + ", __FILE__, __LINE__), *(int64_t*)" + operand + ")";
            }
            return "(*(int64_t*)" + operand + ")";
        }

        case ExprKind::Ternary: {
            std::string cond = cExpr(e->ternCond.get(), scopes);
            std::string thenE = cExpr(e->ternThen.get(), scopes);
            std::string elseE = cExpr(e->ternElse.get(), scopes);
            return "(" + cond + " ? " + thenE + " : " + elseE + ")";
        }

        case ExprKind::Member: {
            std::string obj = cExpr(e->object.get(), scopes);
            std::string objName = e->object->type.objName;
            int off = cFieldOffset(objName, e->member);
            Type ft = cFieldType(objName, e->member);
            return "(*(" + cType(ft) + "*)((char*)" + obj + " + " + std::to_string(off) + "))";
        }

        case ExprKind::MethodCall: {
            std::string obj = cExpr(e->object.get(), scopes);
            std::string args = obj;
            for (size_t i = 0; i < e->args.size(); i++) {
                args += ", " + cExpr(e->args[i].get(), scopes);
            }
            return e->member + "(" + args + ")";
        }

        default: return "0";
    }
}

static std::string cType(const Type& t) {
    return t.cname();
}

static std::string cStmt(Stmt* s, std::vector<std::unordered_map<std::string, LocalInfo>>& scopes);

static void cGenBody(FnDecl& fn, std::ostringstream& o);

static int c_allocLocal() { return 0; }

static std::string cMemOff(const std::string& name,
                           const std::vector<std::unordered_map<std::string, LocalInfo>>& scopes) {
    for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
        auto f = it->find(name);
        if (f != it->end()) {
            const LocalInfo& li = f->second;
            char buf[64];
            sprintf(buf, "%d", li.offset);
            if (li.isArray) {
                return "(__frame + " + std::string(buf) + ")";
            }
            return "*(int64_t*)(__frame + " + std::string(buf) + ")";
        }
    }
    if (c_globalVarSet.count(name)) return name;
    return "0";
}

static std::string cStmt(Stmt* s, std::vector<std::unordered_map<std::string, LocalInfo>>& scopes) {
    if (!s) return "";
    std::string out;
    switch (s->kind) {
        case StmtKind::Block: {
            scopes.emplace_back();
            for (auto& st : s->body) out += cStmt(st.get(), scopes);
            scopes.pop_back();
            break;
        }
        case StmtKind::ExprStmt:
            if (s->expr) out += cExpr(s->expr.get(), scopes) + ";\n";
            break;
        case StmtKind::LetStmt: {
            LocalInfo info;
            int totalElems = 1;
            for (size_t i = 0; i < s->arraySizes.size(); i++) {
                int sz = s->arraySizes[i];
                if (sz == 0 && !s->arraySizeNames[i].empty()) {
                    if (s->arraySizeNames[i] == "__infer__") {
                        // 从初始化列表推断大小
                        if (s->init && s->init->kind == ExprKind::ArrayInit) {
                            sz = (int)s->init->args.size();
                        } else {
                            sz = 1;
                        }
                    } else if (c_constValues.count(s->arraySizeNames[i])) {
                        sz = (int)c_constValues[s->arraySizeNames[i]];
                    }
                }
                totalElems *= sz;
            }
            info.isArray = (totalElems > 1);
            info.elemCount = totalElems;
            info.type = s->letType;
            info.offset = c_localOff * 8;
            info.arrayDims = s->arraySizes;
            c_localOff += (info.isArray ? info.elemCount : 1);
            if (c_localOff > c_maxFrameOff) c_maxFrameOff = c_localOff;
            scopes.back()[s->letName] = info;
            if (info.isArray) {
                if (s->init && s->init->kind == ExprKind::ArrayInit) {
                    // 用初始化列表填充数组
                    for (size_t i = 0; i < s->init->args.size(); i++) {
                        char buf[64];
                        sprintf(buf, "%lld", (long long)(info.offset + (int)i * 8));
                        out += "    *(__frame + " + std::string(buf) + ") = " + cExpr(s->init->args[i].get(), scopes) + ";\n";
                    }
                } else {
                    char buf[64];
                    sprintf(buf, "%d", info.offset);
                    out += "    memset((char*)(__frame + " + std::string(buf) + "), 0, " + std::to_string(info.elemCount * 8) + ");\n";
                }
            } else if (s->init) {
                out += "    " + cMemOff(s->letName, scopes) + " = " + cExpr(s->init.get(), scopes) + ";\n";
            } else {
                out += "    " + cMemOff(s->letName, scopes) + " = 0;\n";
            }
            break;
        }
        case StmtKind::ReturnStmt: {
            if (s->retExpr) out += "return (" + cExpr(s->retExpr.get(), scopes) + ");\n";
            else out += "return 0;\n";
            break;
        }
        case StmtKind::IfStmt: {
            out += "if (" + cExpr(s->cond.get(), scopes) + ") {\n";
            out += cStmt(s->thenBranch.get(), scopes);
            out += "} else {\n";
            if (s->elseBranch) out += cStmt(s->elseBranch.get(), scopes);
            out += "}\n";
            break;
        }
        case StmtKind::WhileStmt: {
            out += "while (" + cExpr(s->loopCond.get(), scopes) + ") {\n";
            scopes.emplace_back();
            out += cStmt(s->loopBody.get(), scopes);
            scopes.pop_back();
            out += "}\n";
            break;
        }
        case StmtKind::ForStmt: {
            scopes.emplace_back();
            if (s->forInit) out += cStmt(s->forInit.get(), scopes);
            out += "while (" + (s->loopCond ? cExpr(s->loopCond.get(), scopes) : "1") + ") {\n";
            out += cStmt(s->loopBody.get(), scopes);
            if (s->forUpdate) out += cExpr(s->forUpdate.get(), scopes) + ";\n";
            out += "}\n";
            scopes.pop_back();
            break;
        }
        case StmtKind::BreakStmt: out += "break;\n"; break;
        case StmtKind::ContinueStmt: out += "continue;\n"; break;
        case StmtKind::PrintStmt: {
            for (auto& item : s->printItems) {
                if (item->kind == ExprKind::StrLit) {
                    out += "puts(\"" + escCStr(item->str) + "\");\n";
                } else {
                    out += "printf(\"%lld\\n\", (long long)(" + cExpr(item.get(), scopes) + "));\n";
                }
            }
            break;
        }

        case StmtKind::ThrowStmt: {
            std::string code = s->throwCode ? cExpr(s->throwCode.get(), scopes) : "0";
            std::string val = s->throwValue ? cExpr(s->throwValue.get(), scopes) : "NULL";
            out += "w_throw(" + code + ", " + val + ", NULL, " + std::to_string(s->line) + ");\n";
            break;
        }

        case StmtKind::TryStmt: {
            std::string buf = "w_except_buf trybuf_" + std::to_string(s->line);
            out += "{\n";
            out += "    " + buf + ";\n";
            out += "    if (w_try_enter(&" + buf + ") == 0) {\n";
            out += cStmt(s->tryBody.get(), scopes);
            out += "    } else {\n";
            if (!s->catchBodies.empty()) {
                out += "        switch (w_get_code()) {\n";
                for (size_t i = 0; i < s->catchBodies.size(); i++) {
                    std::string cond = "default:";
                    if (i < s->catchCodeFilter.size() && s->catchCodeFilter[i]) {
                        cond = "case " + cExpr(s->catchCodeFilter[i].get(), scopes) + ":";
                    }
                    out += "        " + cond + " {\n";
                    out += cStmt(s->catchBodies[i].get(), scopes);
                    out += "            break;\n";
                    out += "        }\n";
                }
                out += "        }\n";
            }
            out += "    }\n";
            if (s->finallyBody) {
                out += "    {\n";
                out += cStmt(s->finallyBody.get(), scopes);
                out += "    }\n";
            }
            out += "    w_try_exit();\n";
            out += "}\n";
            break;
        }

        case StmtKind::ChanSendStmt: {
            std::string ch = s->sendChan ? cExpr(s->sendChan.get(), scopes) : "NULL";
            std::string val = s->sendValue ? cExpr(s->sendValue.get(), scopes) : "0";
            out += "w_chan_send(" + ch + ", &(int64_t){" + val + "});\n";
            break;
        }

        case StmtKind::GoStmt: {
            std::string fn = s->goCallee;
            if (!s->goArgs.empty()) {
                std::string arg = cExpr(s->goArgs[0].get(), scopes);
                out += "w_go((void(*)(void*))" + fn + ", &(int64_t){" + arg + "}, sizeof(int64_t));\n";
            } else {
                out += "w_go((void(*)(void*))" + fn + ", NULL, 0);\n";
            }
            break;
        }

        case StmtKind::GcStmt: {
            switch (s->gcSub) {
                case Stmt::Collect: out += "w_gc_collect();\n"; break;
                case Stmt::Pin:
                    if (s->gcExpr) out += "w_gc_pin(" + cExpr(s->gcExpr.get(), scopes) + ");\n";
                    break;
                case Stmt::Unpin:
                    if (s->gcExpr) out += "w_gc_unpin(" + cExpr(s->gcExpr.get(), scopes) + ");\n";
                    break;
            }
            break;
        }

        case StmtKind::UnsafeStmt: {
            if (s->unsafeBody) {
                for (auto& st : s->unsafeBody->body) out += cStmt(st.get(), scopes);
            }
            break;
        }

        case StmtKind::MutexStmt:
        case StmtKind::WgStmt:
            out += "/* mutex/wg stmt */;\n";
            break;

        case StmtKind::AtomicStmt: {
            std::string p = s->atomicPtr ? cExpr(s->atomicPtr.get(), scopes) : "NULL";
            if (s->atomicSub == Stmt::FetchAdd) {
                std::string d = s->atomicDelta ? cExpr(s->atomicDelta.get(), scopes) : "0";
                out += "__sync_fetch_and_add((int64_t*)" + p + ", " + d + ");\n";
            } else if (s->atomicSub == Stmt::Load) {
                out += "(void)(*(int64_t*)" + p + ");\n";
            } else if (s->atomicSub == Stmt::Store) {
                std::string v = s->atomicDelta ? cExpr(s->atomicDelta.get(), scopes) : "0";
                out += "*(int64_t*)" + p + " = " + v + ";\n";
            }
            break;
        }

        case StmtKind::YieldStmt:
            out += "sched_yield();\n";
            break;

        case StmtKind::SleepStmt: {
            std::string ms = s->sleepMs ? cExpr(s->sleepMs.get(), scopes) : "0";
            out += "usleep((useconds_t)(" + ms + ") * 1000);\n";
            break;
        }

        default: break;
    }
    return out;
}

std::string genC(Module& m, std::string& err, bool safeMode) {
    c_module = &m;
    c_safeMode = safeMode;
    c_maxFrameOff = 0;
    std::ostringstream o;
    o << "/* auto-generated by wlang compiler (C backend) */\n";
    o << "#include <stdint.h>\n#include <stdio.h>\n#include <string.h>\n#include <stdlib.h>\n#include <setjmp.h>\n#include <inttypes.h>\n\n";
    o << kRuntimeEmbedded;

    std::set<std::string> libs;
    for (auto& fn : m.funcs) {
        if (!fn.isExtern) continue;
        const char* lb = externLib(fn.name);
        if (lb) libs.insert(lb);
    }
    for (auto& lb : libs) o << "#pragma comment(lib, \"" << lb << "\")\n";
    if (!libs.empty()) o << "\n";

    for (auto& fn : m.funcs) {
        if (!fn.isExtern) continue;
        if (isCRTName(fn.name)) continue;
        o << "extern " << cType(fn.retType) << " " << fn.name << "(";
        for (size_t i = 0; i < fn.params.size(); i++) {
            if (i) o << ", ";
            o << cType(fn.params[i].type) << " " << fn.params[i].name;
        }
        if (fn.variadic) { if (!fn.params.empty()) o << ", "; o << "..."; }
        o << ");\n";
    }
    o << "\n";

    // 生成全局变量
    c_globalVarSet.clear();
    c_constValues.clear();
    // 第一遍：收集全局常量值（用于解析数组大小中的标识符）
    for (auto& g : m.globalInit) {
        if (g->kind != StmtKind::LetStmt) continue;
        if (g->init && g->init->kind == ExprKind::IntLit) {
            c_constValues[g->letName] = g->init->ival;
        }
    }
    for (auto& g : m.globalInit) {
        if (g->kind != StmtKind::LetStmt) continue;
        c_globalVarSet.insert(g->letName);
        if (!g->arraySizes.empty()) {
            // 全局数组（大小可为标识符，需解析）
            o << "static " << cType(g->letType) << " " << g->letName;
            for (size_t i = 0; i < g->arraySizes.size(); i++) {
                if (!g->arraySizeNames[i].empty() && c_constValues.count(g->arraySizeNames[i])) {
                    o << "[" << c_constValues[g->arraySizeNames[i]] << "]";
                } else {
                    o << "[" << g->arraySizes[i] << "]";
                }
            }
            o << ";\n";
        } else if (g->init) {
            o << "static " << cType(g->letType) << " " << g->letName << " = " << cExpr(g->init.get(), {}) << ";\n";
        } else {
            o << "static " << cType(g->letType) << " " << g->letName << ";\n";
        }
    }
    if (!m.globalInit.empty()) o << "\n";

    int globalFrame = 4096;
    for (auto& fn : m.funcs) {
        if (fn.isExtern) continue;
        // 泛型抽象模板函数（typeParams 非空）的形参是抽象类型 T，
        // 其函数体在 monomorphize 后已被具体化版本取代且无人调用，跳过其 C 输出，
        // 避免生成引用未定义类型 T 的非法 C 代码。
        if (!fn.typeParams.empty()) continue;
        std::string cname = cFnName(fn.name);
        bool isMainEntry = (fn.name == "main");
        if (isMainEntry) cname = "w_entry";
        o << "static " << cType(fn.retType) << " " << cname << "(int64_t* __frame";
        if (isMainEntry) o << ", int argc, char** argv";
        for (size_t i = 0; i < fn.params.size(); i++) {
            std::string ptype = cType(fn.params[i].type);
            // argv 特殊处理：W 中 wstring argv 实为 char**（字符串数组）
            if (fn.params[i].name == "argv" && fn.params[i].type.kind == TypeKind::Str) ptype = "char**";
            o << ", " << ptype << " " << fn.params[i].name;
        }
        o << ") {\n";
        std::vector<std::unordered_map<std::string, LocalInfo>> scopes;
        scopes.emplace_back();
        int frameOff = 0;
        for (size_t i = 0; i < fn.params.size(); i++) {
            LocalInfo info; info.offset = -(++frameOff) * 8; info.isParam = true;
            scopes.back()[fn.params[i].name] = info;
        }
        c_localOff = 0;
        if (fn.body) {
            for (auto& st : fn.body->body) o << "    " << cStmt(st.get(), scopes);
        }
        o << "}\n\n";
    }

    bool hasMain = false;
    for (auto& fn : m.funcs) {
        if (fn.name == "main" && !fn.isExtern) { hasMain = true; break; }
    }
    if (hasMain) {
        int frameSize = c_maxFrameOff + 64;
        if (frameSize < 256) frameSize = 256;
        o << "int main(int argc, char** argv) {\n";
        o << "    int64_t __frame[" << frameSize << "];\n";
        o << "    memset(__frame, 0, sizeof(__frame));\n";
        o << "    return (int)(w_entry(__frame, argc, argv));\n";
        o << "}\n";
    }

    err.clear();
    return o.str();
}

} // namespace wlang