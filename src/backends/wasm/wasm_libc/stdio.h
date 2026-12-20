#ifndef _WASM_LIBC_STDIO_H
#define _WASM_LIBC_STDIO_H
#include <stdarg.h>
#include <stddef.h>
typedef struct iui_wasm_file FILE;
extern FILE *stdout;
extern FILE *stderr;
int snprintf(char *buf, size_t cap, const char *fmt, ...);
int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int fprintf(FILE *fp, const char *fmt, ...);
int fputs(const char *s, FILE *fp);
int fputc(int c, FILE *fp);
int sscanf(const char *str, const char *fmt, ...);
#endif
