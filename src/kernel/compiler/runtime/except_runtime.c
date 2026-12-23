/*
 * except_runtime.c — W 语言异常 runtime 实现
 *
 * 基于 setjmp/longjmp 的单线程异常栈。
 * 多线程/goroutine 模式下每个线程/协程独立维护自己的异常栈链。
 */

#include "except_runtime.h"
#include <setjmp.h>
#include <stdlib.h>
#include <stdio.h>

/* 每个线程一个异常栈顶（TLS 模拟） */
static __thread w_except_buf* g_except_top = NULL;
static __thread int g_current_code = W_EXCEPT_OK;
static __thread void* g_current_value = NULL;
static __thread const char* g_current_file = NULL;
static __thread int g_current_line = 0;

void w_except_push(w_except_buf* buf) {
    buf->prev = g_except_top;
    g_except_top = buf;
}

void w_except_pop(void) {
    if (g_except_top) g_except_top = g_except_top->prev;
}

void w_try_exit(void) {
    /* try 块正常走完，pop 自己的 buf */
    if (g_except_top) g_except_top = g_except_top->prev;
}

void w_throw(int code, void* value, const char* file, int line) {
    if (!g_except_top) {
        fprintf(stderr, "W runtime: uncaught exception code=%d at %s:%d — abort\n",
                code, file ? file : "?", line);
        abort();
    }
    g_current_code = code;
    g_current_value = value;
    g_current_file = file;
    g_current_line = line;

    w_except_buf* top = g_except_top;
    g_except_top = top->prev;  /* 从栈摘除 */
    longjmp(top->jb, code);
}

int w_get_code(void)       { return g_current_code; }
void* w_get_value(void)    { return g_current_value; }
const char* w_get_file(void){ return g_current_file; }
int w_get_line(void)       { return g_current_line; }