#include "except_runtime.h"
#include <stdio.h>
#include <stdlib.h>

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

int   w_get_code(void)    { return g_except_code; }
void* w_get_value(void)   { return g_except_value; }
const char* w_get_file(void) { return g_except_file; }
int   w_get_line(void)    { return g_except_line; }