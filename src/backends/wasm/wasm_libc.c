#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Freestanding minimal libc + math for Ignite UI wasm32 (-nostdlib).
 * Zero Emscripten overhead; static 8 MiB arena allocator (Clay allocates once).
 */

#define WASM_HEAP_SIZE (8u * 1024u * 1024u)
static uint8_t g_wasm_heap[WASM_HEAP_SIZE] __attribute__((aligned(16)));
static size_t  g_wasm_heap_off = 0u;

typedef struct wasm_blk {
    size_t           size;
    struct wasm_blk *next_free;
} wasm_blk_t;

static wasm_blk_t *g_wasm_free_list = NULL;

void *malloc(size_t n) {
    if (n == 0u) n = 16u;
    size_t aligned = (n + 15u) & ~(size_t)15u;
    wasm_blk_t **pp = &g_wasm_free_list;
    while (*pp) {
        wasm_blk_t *blk = *pp;
        if (blk->size >= aligned) {
            *pp = blk->next_free;
            blk->next_free = NULL;
            return (void *)(blk + 1);
        }
        pp = &blk->next_free;
    }
    size_t hdr = (sizeof(wasm_blk_t) + 15u) & ~(size_t)15u;
    if (g_wasm_heap_off + hdr + aligned > WASM_HEAP_SIZE) return NULL;
    wasm_blk_t *blk = (wasm_blk_t *)&g_wasm_heap[g_wasm_heap_off];
    g_wasm_heap_off += hdr + aligned;
    blk->size = aligned;
    blk->next_free = NULL;
    return (void *)(blk + 1);
}

void *calloc(size_t nmemb, size_t size) {
    size_t tot = nmemb * size;
    void *p = malloc(tot);
    if (p) memset(p, 0, tot);
    return p;
}

void free(void *ptr) {
    if (!ptr) return;
    wasm_blk_t *blk = ((wasm_blk_t *)ptr) - 1;
    blk->next_free = g_wasm_free_list;
    g_wasm_free_list = blk;
}

void *realloc(void *ptr, size_t n) {
    if (!ptr) return malloc(n);
    if (n == 0u) { free(ptr); return NULL; }
    wasm_blk_t *old_blk = ((wasm_blk_t *)ptr) - 1;
    if (old_blk->size >= n) return ptr;
    void *p = malloc(n);
    if (p) {
        size_t copy_n = old_blk->size < n ? old_blk->size : n;
        memcpy(p, ptr, copy_n);
        free(ptr);
    }
    return p;
}

int abs(int x) { return x < 0 ? -x : x; }

char *getenv(const char *name) { (void)name; return NULL; }

void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        for (size_t i = 0; i < n; i++) d[i] = s[i];
    } else if (d > s) {
        for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
    }
    return dst;
}

void *memset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) d[i] = (uint8_t)c;
    return dst;
}

void *memchr(const void *s, int c, size_t n) {
    const uint8_t *p = (const uint8_t *)s;
    for (size_t i = 0; i < n; i++) {
        if (p[i] == (uint8_t)c) return (void *)(p + i);
    }
    return NULL;
}

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    }
    return 0;
}

size_t strlen(const char *s) {
    if (!s) return 0u;
    size_t n = 0u;
    while (s[n]) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i] || !a[i]) return (int)(unsigned char)a[i] - (int)(unsigned char)b[i];
    }
    return 0;
}

char *strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return c == 0 ? (char *)s : NULL;
}

char *strstr(const char *hay, const char *needle) {
    if (!*needle) return (char *)hay;
    size_t nl = strlen(needle);
    for (; *hay; hay++) {
        if (*hay == *needle && strncmp(hay, needle, nl) == 0) return (char *)hay;
    }
    return NULL;
}

int atoi(const char *s) {
    if (!s) return 0;
    while (isspace((unsigned char)*s)) s++;
    int sign = 1;
    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') s++;
    int v = 0;
    while (isdigit((unsigned char)*s)) { v = v * 10 + (*s - '0'); s++; }
    return v * sign;
}

unsigned long strtoul(const char *s, char **endptr, int base) {
    const char *p = s;
    while (isspace((unsigned char)*p)) p++;
    if (base == 16 && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    if (base == 0) {
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
        else base = 10;
    }
    unsigned long v = 0;
    const char *start = p;
    while (*p) {
        int d = -1;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'f') d = 10 + (*p - 'a');
        else if (*p >= 'A' && *p <= 'F') d = 10 + (*p - 'A');
        if (d < 0 || d >= base) break;
        v = v * (unsigned long)base + (unsigned long)d;
        p++;
    }
    if (endptr) *endptr = (char *)(p == start ? s : p);
    return v;
}

void qsort(void *base, size_t nmemb, size_t size, int (*cmp)(const void *, const void *)) {
    uint8_t *arr = (uint8_t *)base;
    uint8_t tmp[256];
    if (size > sizeof(tmp) || nmemb < 2u) return;
    /* Insertion sort (tiny, deterministic, used only on small palette/audit arrays) */
    for (size_t i = 1; i < nmemb; i++) {
        memcpy(tmp, arr + i * size, size);
        size_t j = i;
        while (j > 0 && cmp(arr + (j - 1u) * size, tmp) > 0) {
            memcpy(arr + j * size, arr + (j - 1u) * size, size);
            j--;
        }
        memcpy(arr + j * size, tmp, size);
    }
}

/* ==================== Math Functions (Imported from JS Math / Inline) ==================== */

extern float  iui_wasm_sinf(float x);
extern float  iui_wasm_cosf(float x);
extern float  iui_wasm_atan2f(float y, float x);
extern float  iui_wasm_expf(float x);
extern float  iui_wasm_powf(float x, float y);

float roundf(float x) { return x >= 0.0f ? floorf(x + 0.5f) : ceilf(x - 0.5f); }
float fmodf(float x, float y) { return y == 0.0f ? 0.0f : x - y * (float)(int)(x / y); }
float sinf(float x) { return iui_wasm_sinf(x); }
float cosf(float x) { return iui_wasm_cosf(x); }
float atan2f(float y, float x) { return iui_wasm_atan2f(y, x); }
float expf(float x) { return iui_wasm_expf(x); }
float powf(float x, float y) { return iui_wasm_powf(x, y); }
double floor(double x) { return __builtin_floor(x); }
double fabs(double x) { return __builtin_fabs(x); }

/* ==================== Compact vsnprintf / snprintf / FILE Buffer ==================== */

struct iui_wasm_file {
    char  *buf;
    size_t cap;
    size_t len;
};

static struct iui_wasm_file g_stdout_file = { NULL, 0, 0 };
static struct iui_wasm_file g_stderr_file = { NULL, 0, 0 };
FILE *stdout = &g_stdout_file;
FILE *stderr = &g_stderr_file;

void iui_wasm_file_bind(FILE *fp, char *buf, size_t cap) {
    if (!fp) return;
    fp->buf = buf;
    fp->cap = cap;
    fp->len = 0u;
    if (buf && cap > 0u) buf[0] = '\0';
}

size_t iui_wasm_file_len(const FILE *fp) {
    return fp ? fp->len : 0u;
}

static void emit_ch(char *buf, size_t cap, size_t *pos, char c) {
    if (buf && cap > 0u && *pos + 1u < cap) buf[*pos] = c;
    (*pos)++;
}

static void emit_str_n(char *buf, size_t cap, size_t *pos, const char *s,
                       int width, int prec, bool zero_pad, bool left_align) {
    if (!s) s = "(null)";
    size_t sl = strlen(s);
    if (prec >= 0 && (size_t)prec < sl) sl = (size_t)prec;
    int pad = width - (int)sl;
    if (!left_align) {
        while (pad-- > 0) emit_ch(buf, cap, pos, zero_pad ? '0' : ' ');
    }
    for (size_t i = 0; i < sl; i++) emit_ch(buf, cap, pos, s[i]);
    if (left_align) {
        while (pad-- > 0) emit_ch(buf, cap, pos, ' ');
    }
}

static void emit_uint(char *buf, size_t cap, size_t *pos, unsigned long long v, int base,
                      bool upper, int width, bool zero_pad, bool neg) {
    char tmp[32];
    int n = 0;
    const char *digs = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (v == 0u) tmp[n++] = '0';
    else { while (v > 0u && n < 31) { tmp[n++] = digs[v % (unsigned)base]; v /= (unsigned)base; } }
    int total = n + (neg ? 1 : 0);
    if (neg && zero_pad) emit_ch(buf, cap, pos, '-');
    while (total < width) { emit_ch(buf, cap, pos, zero_pad ? '0' : ' '); total++; }
    if (neg && !zero_pad) emit_ch(buf, cap, pos, '-');
    while (n > 0) emit_ch(buf, cap, pos, tmp[--n]);
}

static void emit_double(char *buf, size_t cap, size_t *pos, double v, int width, int prec, bool zero_pad) {
    if (prec < 0) prec = 2;
    if (prec > 6) prec = 6;
    bool neg = false;
    if (v < 0.0) { neg = true; v = -v; }
    double mult = 1.0;
    for (int i = 0; i < prec; i++) mult *= 10.0;
    unsigned long long scaled = (unsigned long long)(v * mult + 0.5);
    unsigned long long ipart = (unsigned long long)(scaled / (unsigned long long)mult);
    unsigned long long fpart = (unsigned long long)(scaled % (unsigned long long)mult);

    char num[64];
    size_t np = 0u;
    emit_uint(num, sizeof(num), &np, ipart, 10, false, 0, false, neg);
    if (prec > 0) {
        emit_ch(num, sizeof(num), &np, '.');
        emit_uint(num, sizeof(num), &np, fpart, 10, false, prec, true, false);
    }
    if (np >= sizeof(num)) np = sizeof(num) - 1u;
    num[np] = '\0';
    emit_str_n(buf, cap, pos, num, width, -1, zero_pad, false);
}

int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    size_t pos = 0u;
    for (const char *p = fmt; p && *p; p++) {
        if (*p != '%') { emit_ch(buf, cap, &pos, *p); continue; }
        p++;
        if (*p == '%') { emit_ch(buf, cap, &pos, '%'); continue; }
        bool zero_pad = false;
        bool left_align = false;
        while (*p == '-' || *p == '0' || *p == '+' || *p == ' ') {
            if (*p == '-') left_align = true;
            else if (*p == '0') zero_pad = true;
            p++;
        }
        if (left_align) zero_pad = false;
        int width = 0;
        while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
        int prec = -1;
        if (*p == '.') {
            p++;
            prec = 0;
            if (*p == '*') { prec = va_arg(ap, int); p++; }
            else { while (*p >= '0' && *p <= '9') { prec = prec * 10 + (*p - '0'); p++; } }
        }
        int is_long = 0;
        if (*p == 'z') { p++; }
        while (*p == 'l') { is_long++; p++; }
        switch (*p) {
            case 's': {
                const char *s = va_arg(ap, const char *);
                emit_str_n(buf, cap, &pos, s, width, prec, false, left_align);
                break;
            }
            case 'c': {
                char ch = (char)va_arg(ap, int);
                emit_ch(buf, cap, &pos, ch);
                break;
            }
            case 'd': case 'i': {
                long long v = (is_long >= 2) ? va_arg(ap, long long)
                            : (is_long == 1) ? (long long)va_arg(ap, long)
                            : (long long)va_arg(ap, int);
                bool neg = v < 0;
                unsigned long long uv = neg ? (unsigned long long)(-v) : (unsigned long long)v;
                emit_uint(buf, cap, &pos, uv, 10, false, width, zero_pad, neg);
                break;
            }
            case 'u': case 'x': case 'X': {
                unsigned long long uv = (is_long >= 2) ? va_arg(ap, unsigned long long)
                                      : (is_long == 1) ? (unsigned long long)va_arg(ap, unsigned long)
                                      : (unsigned long long)va_arg(ap, unsigned int);
                int base = (*p == 'u') ? 10 : 16;
                emit_uint(buf, cap, &pos, uv, base, *p == 'X', width, zero_pad, false);
                break;
            }
            case 'f': case 'g': {
                double d = va_arg(ap, double);
                emit_double(buf, cap, &pos, d, width, prec, zero_pad);
                break;
            }
            default:
                emit_ch(buf, cap, &pos, *p);
                break;
        }
    }
    if (buf && cap > 0u) buf[pos < cap ? pos : cap - 1u] = '\0';
    return (int)pos;
}

int snprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
    return n;
}

int fputs(const char *s, FILE *fp) {
    if (!fp || !fp->buf || !s) return 0;
    while (*s && fp->len + 1u < fp->cap) fp->buf[fp->len++] = *s++;
    if (fp->cap > 0u) fp->buf[fp->len] = '\0';
    return 0;
}

int fputc(int c, FILE *fp) {
    if (!fp || !fp->buf) return c;
    if (fp->len + 1u < fp->cap) {
        fp->buf[fp->len++] = (char)c;
        fp->buf[fp->len] = '\0';
    }
    return c;
}

int fprintf(FILE *fp, const char *fmt, ...) {
    if (!fp || !fp->buf || fp->len + 1u >= fp->cap) return 0;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(fp->buf + fp->len, fp->cap - fp->len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        fp->len += (size_t)n;
        if (fp->len >= fp->cap) fp->len = fp->cap - 1u;
    }
    return n;
}

int sscanf(const char *str, const char *fmt, ...) {
    (void)str; (void)fmt;
    return 0;
}
