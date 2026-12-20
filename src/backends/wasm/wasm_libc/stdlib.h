#ifndef _WASM_LIBC_STDLIB_H
#define _WASM_LIBC_STDLIB_H
#include <stddef.h>
void         *malloc(size_t n);
void         *calloc(size_t nmemb, size_t size);
void         *realloc(void *ptr, size_t n);
void          free(void *ptr);
int           abs(int x);
int           atoi(const char *s);
unsigned long strtoul(const char *s, char **endptr, int base);
char         *getenv(const char *name);
void          qsort(void *base, size_t nmemb, size_t size, int (*cmp)(const void *, const void *));
#endif
