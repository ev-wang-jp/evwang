#ifndef W_EXCEPT_RUNTIME_H
#define W_EXCEPT_RUNTIME_H
#include <stdint.h>
#include <stddef.h>
#include <setjmp.h>

typedef struct w_except_buf {
    jmp_buf      jb;
    int          code;
    void*        value;
    const char*  file;
    int          line;
    struct w_except_buf* prev;
} w_except_buf;

#define w_try_enter(buf) (w_except_push((buf)), setjmp((buf)->jb))

void  w_try_exit(void);
void  w_throw(int code, void* value, const char* file, int line);
void  w_except_push(w_except_buf* buf);
void  w_except_pop(void);
int   w_get_code(void);
void* w_get_value(void);
const char* w_get_file(void);
int   w_get_line(void);

#endif