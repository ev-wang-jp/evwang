/*
 * except_runtime.h — W 语言异常 runtime
 *
 * 语法映射：
 *   try { ... } catch [name] e: ErrorCode { ... } finally { ... }
 *     → w_try_enter() 返回 0=正常进入 try 体，非 0=被 throw 捕获（返回码=异常码）
 *       try 体最后调 w_try_exit()，catch 块从 w_get_code()/w_get_value() 取值
 *
 *   throw ErrorCode            → w_throw(code, NULL, file, line)
 *   throw ErrorCode(value)     → w_throw(code, &value, file, line)
 *
 * Native（WOS 裸机）模式：用 trap 指令 + 中断处理函数
 */
#ifndef W_EXCEPT_RUNTIME_H
#define W_EXCEPT_RUNTIME_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct w_except_buf {
    jmp_buf      jb;           /* setjmp/longjmp 状态 */
    int          code;         /* 异常码（用户自定义或预定义） */
    void*        value;        /* 附带值（可选） */
    const char*  file;
    int          line;
    struct w_except_buf* prev; /* 异常栈链 */
} w_except_buf;

/* ---------- try/throw ---------- */

/* 编译器生成的 try 入口：返回 0=正常进入，非 0=异常码（被 throw 捕获） */
/* 内部用 setjmp 保存状态 + 压栈链 */
#define w_try_enter(buf) (w_except_push((buf)), setjmp((buf)->jb))

/* try 块正常退出时必须调 */
void w_try_exit(void);

/* 抛异常：code=非 0，value=可选附加值，file/line 由编译器插入 */
void w_throw(int code, void* value, const char* file, int line);

/* 取当前捕获到的异常值（catch 块内用） */
int      w_get_code(void);
void*    w_get_value(void);
const char* w_get_file(void);
int      w_get_line(void);

/* 栈链管理（编译器生成的 try 块 push，return/正常退出后自动 pop） */
void w_except_push(w_except_buf* buf);
void w_except_pop(void);

/* 预定义异常码（0 表示正常） */
#define W_EXCEPT_OK           0
#define W_EXCEPT_NULL_PTR     1
#define W_EXCEPT_BOUNDS       2
#define W_EXCEPT_DIV_BY_ZERO  3
#define W_EXCEPT_OUT_OF_MEM   4
#define W_EXCEPT_IO           5
#define W_EXCEPT_UNKNOWN      9999

#ifdef __cplusplus
}
#endif

#endif /* W_EXCEPT_RUNTIME_H */