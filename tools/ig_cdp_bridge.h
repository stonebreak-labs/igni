/*
 * tools/ig_cdp_bridge.h — Pure ISO C11 Static HTTP/1.1 Server, RFC 6455 WebSocket Client,
 *                          JSON Cursor Utilities & Safe Browser Process Launcher (CDP / BiDi)
 *
 * Zero external libraries (no libcurl, no OpenSSL, no libwebsockets, no Node/Python).
 * Compiles cleanly under strict -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes
 * on gcc, clang, and static musl-gcc (bin/musl/igni).
 *
 * Platform socket & process-spawn primitives are isolated in clearly marked POSIX sections
 * for future macOS/Windows portability.
 */
#ifndef IG_CDP_BRIDGE_H
#define IG_CDP_BRIDGE_H

#include "igni_cmds.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifdef __linux__
#include <sys/prctl.h>
#endif

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#ifndef SOCK_CLOEXEC
#define SOCK_CLOEXEC 0
#endif

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define CDP_WS_MAX_MSG_BYTES (64u * 1024u * 1024u)

/* Global interrupt flag & async-signal-safe active browser process-group registry */
#define CDP_MAX_ACTIVE_PROCS 8

static volatile sig_atomic_t g_cdp_interrupted = 0;
static volatile sig_atomic_t g_cdp_active_pids[CDP_MAX_ACTIVE_PROCS];
static char                  g_cdp_active_dirs[CDP_MAX_ACTIVE_PROCS][256];
static pthread_mutex_t       g_cdp_reg_mu = PTHREAD_MUTEX_INITIALIZER;

static inline void cdp_sig_handler(int sig) {
    (void)sig;
    g_cdp_interrupted = 1;
    for (int i = 0; i < CDP_MAX_ACTIVE_PROCS; i++) {
        pid_t p = (pid_t)g_cdp_active_pids[i];
        if (p > 0) {
            (void)kill(-p, SIGKILL);
            (void)kill(p, SIGKILL);
        }
    }
}

static inline void ig_cdp_install_sig_handlers(void) {
    g_cdp_interrupted = 0;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = cdp_sig_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* Do NOT set SA_RESTART so poll() wakes promptly on SIGINT/SIGTERM */
    (void)sigaction(SIGINT, &sa, NULL);
    (void)sigaction(SIGTERM, &sa, NULL);
}

static inline int cdp_reg_add(pid_t pid, const char *profile_dir) {
    int slot = -1;
    pthread_mutex_lock(&g_cdp_reg_mu);
    for (int i = 0; i < CDP_MAX_ACTIVE_PROCS; i++) {
        if (g_cdp_active_pids[i] == 0 && g_cdp_active_dirs[i][0] == '\0') {
            g_cdp_active_pids[i] = (sig_atomic_t)pid;
            if (profile_dir && profile_dir[0]) {
                snprintf(g_cdp_active_dirs[i], sizeof(g_cdp_active_dirs[i]), "%.255s", profile_dir);
            }
            slot = i;
            break;
        }
    }
    pthread_mutex_unlock(&g_cdp_reg_mu);
    return slot;
}

static inline void cdp_reg_clear(int slot) {
    if (slot < 0 || slot >= CDP_MAX_ACTIVE_PROCS) return;
    pthread_mutex_lock(&g_cdp_reg_mu);
    g_cdp_active_pids[slot] = 0;
    g_cdp_active_dirs[slot][0] = '\0';
    pthread_mutex_unlock(&g_cdp_reg_mu);
}

static inline int cdp_socket_cloexec(int domain, int type, int proto) {
    int fd = socket(domain, type | SOCK_CLOEXEC, proto);
    if (fd < 0 && SOCK_CLOEXEC != 0 && errno == EINVAL) {
        fd = socket(domain, type, proto);
    }
    if (fd >= 0) (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
    return fd;
}

/* ==================== 1. Monotonic Time & Dynamic String Buffer ==================== */

static inline double cdp_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} cdp_buf_t;

static inline void cdp_buf_init(cdp_buf_t *b) {
    b->data = NULL;
    b->len  = 0u;
    b->cap  = 0u;
}

static inline void cdp_buf_free(cdp_buf_t *b) {
    free(b->data);
    b->data = NULL;
    b->len  = 0u;
    b->cap  = 0u;
}

static inline bool cdp_buf_reserve(cdp_buf_t *b, size_t need) {
    if (need > SIZE_MAX - 1u || b->len > SIZE_MAX - 1u - need) return false;
    size_t total = b->len + need + 1u;
    if (total <= b->cap) return true;
    size_t ncap = b->cap ? b->cap : 256u;
    while (ncap < total) {
        if (ncap > SIZE_MAX / 2u) { ncap = total; break; }
        ncap *= 2u;
    }
    char *nd = (char *)realloc(b->data, ncap);
    if (!nd) return false;
    b->data = nd;
    b->cap  = ncap;
    return true;
}

static inline bool cdp_buf_append(cdp_buf_t *b, const char *s, size_t n) {
    if (!cdp_buf_reserve(b, n)) return false;
    if (n > 0u) memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return true;
}

static inline bool cdp_buf_append_cstr(cdp_buf_t *b, const char *s) {
    return cdp_buf_append(b, s, strlen(s));
}

static inline bool cdp_buf_append_char(cdp_buf_t *b, char c) {
    return cdp_buf_append(b, &c, 1u);
}

static inline bool cdp_buf_append_json_str(cdp_buf_t *b, const char *s) {
    if (!cdp_buf_append_char(b, '"')) return false;
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p == '"' || *p == '\\') {
                if (!cdp_buf_append_char(b, '\\') || !cdp_buf_append_char(b, (char)*p)) return false;
            } else if (*p == '\n') {
                if (!cdp_buf_append(b, "\\n", 2u)) return false;
            } else if (*p == '\r') {
                if (!cdp_buf_append(b, "\\r", 2u)) return false;
            } else if (*p == '\t') {
                if (!cdp_buf_append(b, "\\t", 2u)) return false;
            } else if (*p < 0x20u) {
                char esc[8];
                snprintf(esc, sizeof(esc), "\\u%04x", (unsigned)*p);
                if (!cdp_buf_append(b, esc, 6u)) return false;
            } else {
                if (!cdp_buf_append_char(b, (char)*p)) return false;
            }
        }
    }
    return cdp_buf_append_char(b, '"');
}

/* ==================== 2. RFC 3174 SHA-1 & Base64 ==================== */

static inline uint32_t cdp_rotl32(uint32_t x, int n) {
    return (x << n) | (x >> (32 - n));
}

static inline void cdp_sha1(const uint8_t *msg, size_t len, uint8_t out[20]) {
    uint32_t h0 = 0x67452301u;
    uint32_t h1 = 0xEFCDAB89u;
    uint32_t h2 = 0x98BADCFEu;
    uint32_t h3 = 0x10325476u;
    uint32_t h4 = 0xC3D2E1F0u;

    uint64_t bit_len = (uint64_t)len * 8u;
    size_t padded_len = ((len + 9u + 63u) / 64u) * 64u;
    uint8_t *buf = (uint8_t *)calloc(1u, padded_len);
    if (!buf) {
        memset(out, 0, 20u);
        return;
    }
    if (len > 0u) memcpy(buf, msg, len);
    buf[len] = 0x80u;
    for (int i = 0; i < 8; i++) {
        buf[padded_len - 1u - (size_t)i] = (uint8_t)((bit_len >> (i * 8)) & 0xFFu);
    }

    for (size_t off = 0u; off < padded_len; off += 64u) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {
            const uint8_t *p = buf + off + (size_t)i * 4u;
            w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                   ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
        }
        for (int i = 16; i < 80; i++) {
            w[i] = cdp_rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20)      { f = (b & c) | ((~b) & d); k = 0x5A827999u; }
            else if (i < 40) { f = b ^ c ^ d;            k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
            else             { f = b ^ c ^ d;            k = 0xCA62C1D6u; }
            uint32_t temp = cdp_rotl32(a, 5) + f + e + k + w[i];
            e = d; d = c; c = cdp_rotl32(b, 30); b = a; a = temp;
        }
        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }
    free(buf);

    uint32_t hs[5] = { h0, h1, h2, h3, h4 };
    for (int i = 0; i < 5; i++) {
        out[i * 4 + 0] = (uint8_t)(hs[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(hs[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(hs[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(hs[i] & 0xFFu);
    }
}

static inline size_t cdp_b64_encode(const uint8_t *in, size_t len, char *out, size_t out_cap) {
    static const char k_tab[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t need = ((len + 2u) / 3u) * 4u;
    if (!out || out_cap < need + 1u) return 0u;
    size_t op = 0u;
    for (size_t i = 0u; i < len; i += 3u) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1u < len) v |= (uint32_t)in[i + 1u] << 8;
        if (i + 2u < len) v |= (uint32_t)in[i + 2u];
        out[op++] = k_tab[(v >> 18) & 0x3Fu];
        out[op++] = k_tab[(v >> 12) & 0x3Fu];
        out[op++] = (i + 1u < len) ? k_tab[(v >> 6) & 0x3Fu] : '=';
        out[op++] = (i + 2u < len) ? k_tab[v & 0x3Fu]        : '=';
    }
    out[op] = '\0';
    return op;
}

static inline int cdp_b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return (int)(c - 'A');
    if (c >= 'a' && c <= 'z') return (int)(c - 'a' + 26);
    if (c >= '0' && c <= '9') return (int)(c - '0' + 52);
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static inline bool cdp_b64_decode(const char *in, size_t len, uint8_t **out_buf, size_t *out_len) {
    if (!in || !out_buf || !out_len) return false;
    *out_buf = NULL;
    *out_len = 0u;
    size_t cap = (len / 4u) * 3u + 4u;
    uint8_t *dst = (uint8_t *)malloc(cap);
    if (!dst) return false;

    uint32_t acc = 0u;
    int bits = 0;
    size_t op = 0u;
    bool seen_pad = false;
    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isspace(c)) continue;
        if (c == '=') {
            seen_pad = true;
            continue;
        }
        if (seen_pad) { free(dst); return false; }
        int v = cdp_b64_val(c);
        if (v < 0) { free(dst); return false; }
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (op >= cap) {
                if (cap > SIZE_MAX / 2u) { free(dst); return false; }
                cap *= 2u;
                uint8_t *nd = (uint8_t *)realloc(dst, cap);
                if (!nd) { free(dst); return false; }
                dst = nd;
            }
            dst[op++] = (uint8_t)((acc >> bits) & 0xFFu);
        }
    }
    *out_buf = dst;
    *out_len = op;
    return true;
}

/* ==================== 3. Lightweight Pure-C11 JSON Cursor Helpers ==================== */

static inline const char *cdp_jws(const char *p) {
    while (p && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    return p;
}

static inline int cdp_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static inline bool cdp_utf8_push(cdp_buf_t *b, uint32_t cp) {
    if (cp < 0x80u) {
        return cdp_buf_append_char(b, (char)cp);
    } else if (cp < 0x800u) {
        char u[2] = { (char)(0xC0u | (cp >> 6)), (char)(0x80u | (cp & 0x3Fu)) };
        return cdp_buf_append(b, u, 2u);
    } else if (cp < 0x10000u) {
        char u[3] = {
            (char)(0xE0u | (cp >> 12)),
            (char)(0x80u | ((cp >> 6) & 0x3Fu)),
            (char)(0x80u | (cp & 0x3Fu))
        };
        return cdp_buf_append(b, u, 3u);
    } else if (cp <= 0x10FFFFu) {
        char u[4] = {
            (char)(0xF0u | (cp >> 18)),
            (char)(0x80u | ((cp >> 12) & 0x3Fu)),
            (char)(0x80u | ((cp >> 6) & 0x3Fu)),
            (char)(0x80u | (cp & 0x3Fu))
        };
        return cdp_buf_append(b, u, 4u);
    }
    return true;
}

static inline const char *cdp_j_skip_str(const char *p) {
    if (!p || *p != '"') return NULL;
    p++;
    while (*p) {
        if (*p == '\\') {
            p++;
            if (!*p) return NULL;
            p++;
        } else if (*p == '"') {
            return p + 1;
        } else {
            p++;
        }
    }
    return NULL;
}

static inline const char *cdp_j_skip_val_depth(const char *p, int depth) {
    if (depth > 96 || !p) return NULL;
    p = cdp_jws(p);
    if (!*p) return NULL;
    if (*p == '"') return cdp_j_skip_str(p);
    if (*p == '{') {
        p = cdp_jws(p + 1);
        if (*p == '}') return p + 1;
        for (;;) {
            p = cdp_j_skip_str(p);
            if (!p) return NULL;
            p = cdp_jws(p);
            if (*p != ':') return NULL;
            p = cdp_j_skip_val_depth(p + 1, depth + 1);
            if (!p) return NULL;
            p = cdp_jws(p);
            if (*p == '}') return p + 1;
            if (*p != ',') return NULL;
            p = cdp_jws(p + 1);
        }
    }
    if (*p == '[') {
        p = cdp_jws(p + 1);
        if (*p == ']') return p + 1;
        for (;;) {
            p = cdp_j_skip_val_depth(p, depth + 1);
            if (!p) return NULL;
            p = cdp_jws(p);
            if (*p == ']') return p + 1;
            if (*p != ',') return NULL;
            p = cdp_jws(p + 1);
        }
    }
    if (strncmp(p, "true", 4u) == 0)  return p + 4;
    if (strncmp(p, "false", 5u) == 0) return p + 5;
    if (strncmp(p, "null", 4u) == 0)  return p + 4;
    if (*p == '-' || isdigit((unsigned char)*p)) {
        if (*p == '-') p++;
        while (isdigit((unsigned char)*p)) p++;
        if (*p == '.') { p++; while (isdigit((unsigned char)*p)) p++; }
        if (*p == 'e' || *p == 'E') {
            p++;
            if (*p == '+' || *p == '-') p++;
            while (isdigit((unsigned char)*p)) p++;
        }
        return p;
    }
    return NULL;
}

static inline const char *cdp_j_skip_val(const char *p) {
    return cdp_j_skip_val_depth(p, 0);
}

static inline bool cdp_j_read_str_alloc(const char *p, char **out_s, size_t *out_len, const char **end_out) {
    if (out_s) *out_s = NULL;
    if (out_len) *out_len = 0u;
    p = cdp_jws(p);
    if (!p || *p != '"') return false;
    p++;
    cdp_buf_t b;
    cdp_buf_init(&b);
    if (!cdp_buf_reserve(&b, 64u)) return false;

    while (*p && *p != '"') {
        if (*p == '\\') {
            p++;
            if (!*p) { cdp_buf_free(&b); return false; }
            bool app_ok = true;
            switch (*p) {
                case '"':  app_ok = cdp_buf_append_char(&b, '"');  p++; break;
                case '\\': app_ok = cdp_buf_append_char(&b, '\\'); p++; break;
                case '/':  app_ok = cdp_buf_append_char(&b, '/');  p++; break;
                case 'b':  app_ok = cdp_buf_append_char(&b, '\b'); p++; break;
                case 'f':  app_ok = cdp_buf_append_char(&b, '\f'); p++; break;
                case 'n':  app_ok = cdp_buf_append_char(&b, '\n'); p++; break;
                case 'r':  app_ok = cdp_buf_append_char(&b, '\r'); p++; break;
                case 't':  app_ok = cdp_buf_append_char(&b, '\t'); p++; break;
                case 'u': {
                    p++;
                    uint32_t u = 0u;
                    for (int i = 0; i < 4; i++) {
                        int hv = *p ? cdp_hex_val(*p) : -1;
                        if (hv < 0) { cdp_buf_free(&b); return false; }
                        u = (u << 4) | (uint32_t)hv;
                        p++;
                    }
                    if (u >= 0xD800u && u <= 0xDBFFu && p[0] == '\\' && p[1] == 'u') {
                        uint32_t lo = 0u;
                        bool ok_lo = true;
                        for (int i = 0; i < 4; i++) {
                            int hv = p[2 + i] ? cdp_hex_val(p[2 + i]) : -1;
                            if (hv < 0) { ok_lo = false; break; }
                            lo = (lo << 4) | (uint32_t)hv;
                        }
                        if (ok_lo && lo >= 0xDC00u && lo <= 0xDFFFu) {
                            u = 0x10000u + (((u - 0xD800u) << 10) | (lo - 0xDC00u));
                            p += 6;
                        }
                    }
                    app_ok = cdp_utf8_push(&b, u);
                    break;
                }
                default:
                    app_ok = cdp_buf_append_char(&b, *p);
                    p++;
                    break;
            }
            if (!app_ok) { cdp_buf_free(&b); return false; }
        } else {
            const char *run = p;
            while (*p && *p != '"' && *p != '\\') p++;
            if (!cdp_buf_append(&b, run, (size_t)(p - run))) { cdp_buf_free(&b); return false; }
        }
    }
    if (*p != '"') { cdp_buf_free(&b); return false; }
    if (!b.data) {
        b.data = (char *)calloc(1u, 1u);
        if (!b.data) return false;
    }
    if (out_s) *out_s = b.data;
    else cdp_buf_free(&b);
    if (out_len) *out_len = b.len;
    if (end_out) *end_out = p + 1;
    return true;
}

static inline bool cdp_j_read_str(const char *p, char *out, size_t cap, const char **end_out) {
    char *tmp = NULL;
    size_t len = 0u;
    if (!cdp_j_read_str_alloc(p, &tmp, &len, end_out)) return false;
    if (out && cap > 0u) {
        size_t cp = len < cap - 1u ? len : cap - 1u;
        memcpy(out, tmp, cp);
        out[cp] = '\0';
    }
    free(tmp);
    return true;
}

static inline bool cdp_j_read_double(const char *p, double *out, const char **end_out) {
    p = cdp_jws(p);
    if (!p || (*p != '-' && !isdigit((unsigned char)*p))) return false;
    char *e = NULL;
    double v = ig_tool_strtod(p, &e);
    if (!e || e == p) return false;
    if (out) *out = v;
    if (end_out) *end_out = e;
    return true;
}

static inline bool cdp_j_read_i64(const char *p, int64_t *out, const char **end_out) {
    p = cdp_jws(p);
    if (!p || (*p != '-' && !isdigit((unsigned char)*p))) return false;
    char *e = NULL;
    long long v = strtoll(p, &e, 10);
    if (!e || e == p) return false;
    if (out) *out = (int64_t)v;
    if (end_out) *end_out = e;
    return true;
}

static inline bool cdp_j_read_bool(const char *p, bool *out, const char **end_out) {
    p = cdp_jws(p);
    if (!p) return false;
    if (strncmp(p, "true", 4u) == 0) {
        if (out) *out = true;
        if (end_out) *end_out = p + 4;
        return true;
    }
    if (strncmp(p, "false", 5u) == 0) {
        if (out) *out = false;
        if (end_out) *end_out = p + 5;
        return true;
    }
    return false;
}

/* Find direct member `key` in JSON object starting at `obj` ('{'). Returns pointer to value or NULL. */
static inline const char *cdp_j_obj_find(const char *obj, const char *key) {
    const char *p = cdp_jws(obj);
    if (!p || *p != '{') return NULL;
    p = cdp_jws(p + 1);
    if (*p == '}') return NULL;
    for (;;) {
        char kbuf[128];
        const char *after_k = NULL;
        if (!cdp_j_read_str(p, kbuf, sizeof(kbuf), &after_k)) return NULL;
        p = cdp_jws(after_k);
        if (*p != ':') return NULL;
        const char *val = cdp_jws(p + 1);
        if (strcmp(kbuf, key) == 0) return val;
        const char *after_v = cdp_j_skip_val(val);
        if (!after_v) return NULL;
        p = cdp_jws(after_v);
        if (*p == '}') return NULL;
        if (*p != ',') return NULL;
        p = cdp_jws(p + 1);
    }
}

/* ==================== 4. Ephemeral 127.0.0.1:0 Static HTTP/1.1 Server ==================== */

#define CDP_HTTP_MAX_LOG 1024

typedef struct {
    char   path[256];
    int    status;
    size_t bytes;
} ig_http_log_entry_t;

typedef struct {
    int                 listen_fd;
    int                 stop_pipe[2];
    uint16_t            port;
    char                root_real[PATH_MAX];
    size_t              root_len;
    pthread_t           thread;
    bool                running;
    pthread_mutex_t     log_mu;
    bool                log_mu_init;
    ig_http_log_entry_t log[CDP_HTTP_MAX_LOG];
    int                 log_count;
    int                 log_total;
    int                 error_count;
} ig_http_srv_t;

static inline bool cdp_http_path_is_chunk_wasm(const char *path) {
    if (!path || !path[0]) return false;
    size_t len = strlen(path);
    if (len < 6u || strcmp(path + len - 5u, ".wasm") != 0) return false;
    return (strstr(path, "/chunks/") != NULL) || (strncmp(path, "chunks/", 7u) == 0);
}

static inline void cdp_http_log_add(ig_http_srv_t *srv, const char *path, int status, size_t bytes) {
    if (!srv || !srv->log_mu_init) return;
    pthread_mutex_lock(&srv->log_mu);
    if (srv->log_count < CDP_HTTP_MAX_LOG) {
        ig_http_log_entry_t *e = &srv->log[srv->log_count++];
        snprintf(e->path, sizeof(e->path), "%.255s", (path && path[0]) ? path : "/");
        e->status = status;
        e->bytes  = bytes;
    }
    srv->log_total++;
    if (status >= 400) srv->error_count++;
    pthread_mutex_unlock(&srv->log_mu);
}

static inline int ig_http_srv_log_count(ig_http_srv_t *srv) {
    if (!srv || !srv->log_mu_init) return 0;
    pthread_mutex_lock(&srv->log_mu);
    int c = srv->log_count;
    pthread_mutex_unlock(&srv->log_mu);
    return c;
}

static inline int ig_http_srv_error_count(ig_http_srv_t *srv) {
    if (!srv || !srv->log_mu_init) return 0;
    pthread_mutex_lock(&srv->log_mu);
    int c = srv->error_count;
    pthread_mutex_unlock(&srv->log_mu);
    return c;
}

static inline void ig_http_srv_count_chunk_hits(ig_http_srv_t *srv, int from_idx,
                                                int *out_ok_200, int *out_err) {
    int ok_c = 0, err_c = 0;
    if (srv && srv->log_mu_init) {
        pthread_mutex_lock(&srv->log_mu);
        int start = from_idx > 0 ? from_idx : 0;
        for (int i = start; i < srv->log_count; i++) {
            if (!cdp_http_path_is_chunk_wasm(srv->log[i].path)) continue;
            if (srv->log[i].status >= 200 && srv->log[i].status < 300) ok_c++;
            else if (srv->log[i].status >= 400) err_c++;
        }
        pthread_mutex_unlock(&srv->log_mu);
    }
    if (out_ok_200) *out_ok_200 = ok_c;
    if (out_err)    *out_err    = err_c;
}

static inline int ig_http_srv_copy_unique_chunks(ig_http_srv_t *srv, char out[][96], int max_out) {
    int n = 0;
    if (!srv || !srv->log_mu_init || !out || max_out <= 0) return 0;
    pthread_mutex_lock(&srv->log_mu);
    for (int i = 0; i < srv->log_count && n < max_out; i++) {
        if (srv->log[i].status < 200 || srv->log[i].status >= 300) continue;
        if (!cdp_http_path_is_chunk_wasm(srv->log[i].path)) continue;
        const char *base = strrchr(srv->log[i].path, '/');
        base = base ? (base + 1) : srv->log[i].path;
        bool dup = false;
        for (int j = 0; j < n; j++) {
            if (strcmp(out[j], base) == 0) { dup = true; break; }
        }
        if (!dup) {
            snprintf(out[n++], 96u, "%.95s", base);
        }
    }
    pthread_mutex_unlock(&srv->log_mu);
    return n;
}

static inline bool ig_http_srv_first_error(ig_http_srv_t *srv, int from_idx, char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    if (!srv || !srv->log_mu_init) return false;
    bool found = false;
    pthread_mutex_lock(&srv->log_mu);
    int start = from_idx > 0 ? from_idx : 0;
    for (int i = start; i < srv->log_count; i++) {
        if (srv->log[i].status >= 400) {
            if (out && cap > 0u) {
                snprintf(out, cap, "HTTP %d %.190s", srv->log[i].status, srv->log[i].path);
            }
            found = true;
            break;
        }
    }
    pthread_mutex_unlock(&srv->log_mu);
    return found;
}

static inline const char *cdp_mime_for_path(const char *path) {
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (strcmp(dot, ".html") == 0 || strcmp(dot, ".htm") == 0) return "text/html; charset=utf-8";
    if (strcmp(dot, ".js") == 0   || strcmp(dot, ".mjs") == 0) return "text/javascript; charset=utf-8";
    if (strcmp(dot, ".wasm") == 0) return "application/wasm";
    if (strcmp(dot, ".wgsl") == 0 || strcmp(dot, ".vert") == 0 || strcmp(dot, ".frag") == 0) return "text/plain; charset=utf-8";
    if (strcmp(dot, ".css") == 0)  return "text/css; charset=utf-8";
    if (strcmp(dot, ".png") == 0)  return "image/png";
    if (strcmp(dot, ".svg") == 0)  return "image/svg+xml";
    if (strcmp(dot, ".json") == 0) return "application/json; charset=utf-8";
    return "application/octet-stream";
}

static inline bool cdp_send_all_stop(int fd, int stop_fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0u;
    double deadline = cdp_now_ms() + 1500.0;
    while (sent < len) {
        if (g_cdp_interrupted) return false;
        ssize_t n = send(fd, p + sent, len - sent, MSG_NOSIGNAL);
        if (n > 0) {
            sent += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            double rem = deadline - cdp_now_ms();
            if (rem <= 0.0) return false;
            struct pollfd pfds[2] = {
                { fd,      POLLOUT, 0 },
                { stop_fd, POLLIN,  0 }
            };
            int nfds = (stop_fd >= 0) ? 2 : 1;
            int pr = poll(pfds, (nfds_t)nfds, (int)rem + 1);
            if (pr <= 0) {
                if (pr < 0 && errno == EINTR) continue;
                return false;
            }
            if (nfds == 2 && (pfds[1].revents & (POLLIN | POLLHUP | POLLERR))) return false;
            if (pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) return false;
            continue;
        }
        return false;
    }
    return true;
}

static inline void cdp_url_decode(const char *src, size_t slen, char *dst, size_t cap) {
    size_t op = 0u;
    for (size_t i = 0u; i < slen && op + 1u < cap; i++) {
        if (src[i] == '%' && i + 2u < slen) {
            int hi = cdp_hex_val(src[i + 1u]);
            int lo = cdp_hex_val(src[i + 2u]);
            if (hi >= 0 && lo >= 0) {
                char ch = (char)((hi << 4) | lo);
                if (ch != '\0') dst[op++] = ch;
                i += 2u;
                continue;
            }
        }
        dst[op++] = src[i];
    }
    dst[op] = '\0';
}

static inline void cdp_http_handle_client(ig_http_srv_t *srv, int cfd) {
    (void)fcntl(cfd, F_SETFL, O_NONBLOCK);
    int stop_fd = srv->stop_pipe[0];

    char req[4096];
    size_t rlen = 0u;
    bool got_end = false;
    double deadline = cdp_now_ms() + 1000.0;

    while (rlen + 1u < sizeof(req)) {
        if (g_cdp_interrupted) return;
        double rem = deadline - cdp_now_ms();
        if (rem <= 0.0) return;
        struct pollfd pfds[2] = {
            { cfd,     POLLIN, 0 },
            { stop_fd, POLLIN, 0 }
        };
        int pr = poll(pfds, (stop_fd >= 0) ? 2u : 1u, (int)rem + 1);
        if (pr < 0) {
            if (errno == EINTR) continue;
            return;
        }
        if (pr == 0) return;
        if (stop_fd >= 0 && (pfds[1].revents & (POLLIN | POLLHUP | POLLERR))) return;
        if (pfds[0].revents & (POLLERR | POLLNVAL)) return;

        ssize_t n = recv(cfd, req + rlen, sizeof(req) - 1u - rlen, 0);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
            return;
        }
        if (n == 0) break;
        /* Reject embedded NUL bytes immediately (prevents header-smuggling & poll stalls) */
        if (memchr(req + rlen, '\0', (size_t)n) != NULL) {
            const char *m400 = "HTTP/1.1 400 Bad Request\r\nCache-Control: no-store\r\nContent-Length: 11\r\nConnection: close\r\n\r\nBad request";
            (void)cdp_send_all_stop(cfd, stop_fd, m400, strlen(m400));
            cdp_http_log_add(srv, "<nul-byte>", 400, 0u);
            return;
        }
        rlen += (size_t)n;
        req[rlen] = '\0';
        if (strstr(req, "\r\n\r\n") != NULL || strstr(req, "\n\n") != NULL) {
            got_end = true;
            break;
        }
    }
    if (!got_end && rlen + 1u >= sizeof(req)) {
        const char *m431 = "HTTP/1.1 431 Request Header Fields Too Large\r\nCache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        (void)cdp_send_all_stop(cfd, stop_fd, m431, strlen(m431));
        cdp_http_log_add(srv, "<headers-too-large>", 431, 0u);
        return;
    }
    if (rlen < 5u) return;

    bool is_head = (strncmp(req, "HEAD ", 5u) == 0);
    bool is_get  = (strncmp(req, "GET ", 4u) == 0);
    if (!is_get && !is_head) {
        const char *m405 = "HTTP/1.1 405 Method Not Allowed\r\nCache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        (void)cdp_send_all_stop(cfd, stop_fd, m405, strlen(m405));
        cdp_http_log_add(srv, "<method-not-allowed>", 405, 0u);
        return;
    }

    const char *p = req + (is_head ? 5u : 4u);
    const char *eol = strpbrk(p, "\r\n");
    size_t line_rem = eol ? (size_t)(eol - p) : strlen(p);
    const char *sp = (const char *)memchr(p, ' ', line_rem);
    if (!sp) {
        const char *m400 = "HTTP/1.1 400 Bad Request\r\nCache-Control: no-store\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        (void)cdp_send_all_stop(cfd, stop_fd, m400, strlen(m400));
        cdp_http_log_add(srv, "<bad-request-line>", 400, 0u);
        return;
    }
    const char *q = (const char *)memchr(p, '?', (size_t)(sp - p));
    size_t raw_len = (size_t)((q ? q : sp) - p);

    char decoded[PATH_MAX];
    cdp_url_decode(p, raw_len, decoded, sizeof(decoded));
    const char *rel = decoded;
    while (*rel == '/') rel++;
    if (!*rel) rel = "index.html";

    char cand[PATH_MAX];
    int cn = (srv->root_len == 1u && srv->root_real[0] == '/')
             ? snprintf(cand, sizeof(cand), "/%s", rel)
             : snprintf(cand, sizeof(cand), "%s/%s", srv->root_real, rel);
    if (cn <= 0 || (size_t)cn >= sizeof(cand)) {
        const char *m404 = "HTTP/1.1 404 Not Found\r\nCache-Control: no-store\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot found";
        (void)cdp_send_all_stop(cfd, stop_fd, m404, strlen(m404));
        cdp_http_log_add(srv, decoded, 404, 0u);
        return;
    }

    char resolved[PATH_MAX];
    if (!realpath(cand, resolved)) {
        const char *m404 = "HTTP/1.1 404 Not Found\r\nCache-Control: no-store\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot found";
        (void)cdp_send_all_stop(cfd, stop_fd, m404, strlen(m404));
        cdp_http_log_add(srv, decoded, 404, 0u);
        return;
    }

    /* Strict path-traversal guard (including root_real == "/") */
    bool in_root = (srv->root_len == 1u && srv->root_real[0] == '/')
                   ? (resolved[0] == '/')
                   : ((strncmp(resolved, srv->root_real, srv->root_len) == 0) &&
                      (resolved[srv->root_len] == '/' || resolved[srv->root_len] == '\0'));
    struct stat st;
    if (!in_root || stat(resolved, &st) != 0 || !S_ISREG(st.st_mode)) {
        const char *m404 = "HTTP/1.1 404 Not Found\r\nCache-Control: no-store\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot found";
        (void)cdp_send_all_stop(cfd, stop_fd, m404, strlen(m404));
        cdp_http_log_add(srv, decoded, 404, 0u);
        return;
    }

    int ffd = open(resolved, O_RDONLY | O_CLOEXEC);
    if (ffd >= 0) (void)fcntl(ffd, F_SETFD, FD_CLOEXEC);
    FILE *fp = (ffd >= 0) ? fdopen(ffd, "rb") : NULL;
    if (!fp) {
        if (ffd >= 0) close(ffd);
        const char *m404 = "HTTP/1.1 404 Not Found\r\nCache-Control: no-store\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot found";
        (void)cdp_send_all_stop(cfd, stop_fd, m404, strlen(m404));
        cdp_http_log_add(srv, decoded, 404, 0u);
        return;
    }

    char hdr[512];
    int hn = snprintf(hdr, sizeof(hdr),
                      "HTTP/1.1 200 OK\r\n"
                      "Content-Type: %s\r\n"
                      "Content-Length: %lld\r\n"
                      "Cache-Control: no-store, no-cache, must-revalidate\r\n"
                      "Pragma: no-cache\r\n"
                      "Connection: close\r\n\r\n",
                      cdp_mime_for_path(resolved), (long long)st.st_size);
    if (hn > 0 && (size_t)hn < sizeof(hdr) &&
        cdp_send_all_stop(cfd, stop_fd, hdr, (size_t)hn) && !is_head) {
        uint8_t chunk[16384];
        for (;;) {
            size_t rd = fread(chunk, 1u, sizeof(chunk), fp);
            if (rd == 0u) break;
            if (!cdp_send_all_stop(cfd, stop_fd, chunk, rd)) break;
        }
    }
    cdp_http_log_add(srv, decoded, 200, (size_t)st.st_size);
    fclose(fp);
}

static void *cdp_http_thread_main(void *arg) {
    ig_http_srv_t *srv = (ig_http_srv_t *)arg;
    for (;;) {
        if (g_cdp_interrupted) break;
        struct pollfd pfds[2];
        pfds[0].fd      = srv->listen_fd;
        pfds[0].events  = POLLIN;
        pfds[0].revents = 0;
        pfds[1].fd      = srv->stop_pipe[0];
        pfds[1].events  = POLLIN;
        pfds[1].revents = 0;

        int pr = poll(pfds, 2, -1);
        if (pr < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (pfds[1].revents & (POLLIN | POLLHUP | POLLERR)) break;
        if (pfds[0].revents & POLLIN) {
            int cfd = accept(srv->listen_fd, NULL, NULL);
            if (cfd >= 0) {
                (void)fcntl(cfd, F_SETFD, FD_CLOEXEC);
                cdp_http_handle_client(srv, cfd);
                close(cfd);
            }
        }
    }
    return NULL;
}

static inline bool ig_http_srv_start(ig_http_srv_t *srv, const char *site_dir) {
    memset(srv, 0, sizeof(*srv));
    srv->listen_fd    = -1;
    srv->stop_pipe[0] = -1;
    srv->stop_pipe[1] = -1;

    if (!site_dir || !realpath(site_dir, srv->root_real)) return false;
    struct stat st;
    if (stat(srv->root_real, &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    srv->root_len = strlen(srv->root_real);
    while (srv->root_len > 1u && srv->root_real[srv->root_len - 1u] == '/') {
        srv->root_real[--srv->root_len] = '\0';
    }

    if (pipe(srv->stop_pipe) != 0) {
        srv->stop_pipe[0] = srv->stop_pipe[1] = -1;
        return false;
    }
    (void)fcntl(srv->stop_pipe[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(srv->stop_pipe[1], F_SETFD, FD_CLOEXEC);
    (void)fcntl(srv->stop_pipe[0], F_SETFL, O_NONBLOCK);
    (void)fcntl(srv->stop_pipe[1], F_SETFL, O_NONBLOCK);

    int lfd = cdp_socket_cloexec(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) {
        close(srv->stop_pipe[0]); close(srv->stop_pipe[1]);
        srv->stop_pipe[0] = srv->stop_pipe[1] = -1;
        return false;
    }
    int one = 1;
    (void)setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family      = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port        = 0;
    if (bind(lfd, (struct sockaddr *)&sin, sizeof(sin)) != 0 || listen(lfd, 64) != 0) {
        close(lfd);
        close(srv->stop_pipe[0]); close(srv->stop_pipe[1]);
        srv->stop_pipe[0] = srv->stop_pipe[1] = -1;
        return false;
    }

    socklen_t slen = sizeof(sin);
    if (getsockname(lfd, (struct sockaddr *)&sin, &slen) != 0) {
        close(lfd);
        close(srv->stop_pipe[0]); close(srv->stop_pipe[1]);
        srv->stop_pipe[0] = srv->stop_pipe[1] = -1;
        return false;
    }
    srv->listen_fd = lfd;
    srv->port      = ntohs(sin.sin_port);
    if (pthread_mutex_init(&srv->log_mu, NULL) != 0) {
        close(lfd);
        close(srv->stop_pipe[0]); close(srv->stop_pipe[1]);
        srv->stop_pipe[0] = srv->stop_pipe[1] = -1;
        srv->listen_fd = -1;
        return false;
    }
    srv->log_mu_init = true;

    if (pthread_create(&srv->thread, NULL, cdp_http_thread_main, srv) != 0) {
        pthread_mutex_destroy(&srv->log_mu);
        srv->log_mu_init = false;
        close(lfd);
        close(srv->stop_pipe[0]); close(srv->stop_pipe[1]);
        srv->stop_pipe[0] = srv->stop_pipe[1] = -1;
        srv->listen_fd = -1;
        return false;
    }
    srv->running = true;
    return true;
}

static inline void ig_http_srv_stop(ig_http_srv_t *srv) {
    if (!srv) return;
    if (srv->running) {
        char b = 1;
        ssize_t wr = write(srv->stop_pipe[1], &b, 1u);
        (void)wr;
        (void)pthread_join(srv->thread, NULL);
        srv->running = false;
    }
    if (srv->listen_fd >= 0)    { close(srv->listen_fd);    srv->listen_fd = -1; }
    if (srv->stop_pipe[0] >= 0) { close(srv->stop_pipe[0]); srv->stop_pipe[0] = -1; }
    if (srv->stop_pipe[1] >= 0) { close(srv->stop_pipe[1]); srv->stop_pipe[1] = -1; }
    if (srv->log_mu_init)       { pthread_mutex_destroy(&srv->log_mu); srv->log_mu_init = false; }
}

/* ==================== 5. RFC 6455 Masked WebSocket Client (AF_INET Loopback) ==================== */

typedef struct {
    int      fd;
    uint8_t *rx;
    size_t   rx_len;
    size_t   rx_cap;
    uint64_t rng;
} ig_ws_t;

static inline uint32_t cdp_ws_next_mask(ig_ws_t *ws) {
    uint64_t x = ws->rng;
    if (x == 0u) x = 0x9E3779B97F4A7C15ull;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    ws->rng = x;
    return (uint32_t)((x * 0x2545F4914F6CDD1Dull) >> 32);
}

static inline bool cdp_ws_rx_ensure(ig_ws_t *ws, size_t need, double deadline_ms) {
    const size_t max_rx = CDP_WS_MAX_MSG_BYTES + 16384u;
    if (need > max_rx) return false;
    while (ws->rx_len < need) {
        if (g_cdp_interrupted) return false;
        double rem = deadline_ms - cdp_now_ms();
        if (rem <= 0.0) return false;
        struct pollfd pfd = { ws->fd, POLLIN, 0 };
        int pr = poll(&pfd, 1, (int)rem + 1);
        if (pr < 0) {
            if (errno == EINTR && !g_cdp_interrupted) continue;
            return false;
        }
        if (pr == 0) return false;
        if (pfd.revents & (POLLERR | POLLNVAL)) return false;

        if (ws->rx_cap < need || ws->rx_cap - ws->rx_len < 4096u) {
            size_t want = (need > ws->rx_len + 8192u) ? need : (ws->rx_len + 8192u);
            if (want > max_rx) want = max_rx;
            if (want > ws->rx_cap) {
                size_t ncap = ws->rx_cap ? ws->rx_cap : 16384u;
                while (ncap < want) {
                    if (ncap > max_rx / 2u) { ncap = max_rx; break; }
                    ncap *= 2u;
                }
                uint8_t *nrx = (uint8_t *)realloc(ws->rx, ncap);
                if (!nrx) return false;
                ws->rx = nrx;
                ws->rx_cap = ncap;
            }
        }
        ssize_t n = recv(ws->fd, ws->rx + ws->rx_len, ws->rx_cap - ws->rx_len, 0);
        if (n < 0) {
            if (errno == EINTR && !g_cdp_interrupted) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) continue;
            return false;
        }
        if (n == 0) return false;
        ws->rx_len += (size_t)n;
    }
    return true;
}

static inline void cdp_ws_rx_consume(ig_ws_t *ws, size_t n) {
    if (n >= ws->rx_len) {
        ws->rx_len = 0u;
    } else if (n > 0u) {
        memmove(ws->rx, ws->rx + n, ws->rx_len - n);
        ws->rx_len -= n;
    }
}

static inline bool cdp_ws_send_frame(ig_ws_t *ws, uint8_t opcode, const uint8_t *payload, size_t len) {
    if (ws->fd < 0) return false;
    uint8_t hdr[14];
    size_t hlen = 0u;
    hdr[hlen++] = (uint8_t)(0x80u | (opcode & 0x0Fu));
    if (len <= 125u) {
        hdr[hlen++] = (uint8_t)(0x80u | len);
    } else if (len <= 65535u) {
        hdr[hlen++] = 0x80u | 126u;
        hdr[hlen++] = (uint8_t)(len >> 8);
        hdr[hlen++] = (uint8_t)(len & 0xFFu);
    } else {
        hdr[hlen++] = 0x80u | 127u;
        uint64_t l64 = (uint64_t)len;
        for (int i = 7; i >= 0; i--) {
            hdr[hlen++] = (uint8_t)((l64 >> (i * 8)) & 0xFFu);
        }
    }
    uint32_t m = cdp_ws_next_mask(ws);
    uint8_t mask[4] = {
        (uint8_t)(m & 0xFFu), (uint8_t)((m >> 8) & 0xFFu),
        (uint8_t)((m >> 16) & 0xFFu), (uint8_t)((m >> 24) & 0xFFu)
    };
    memcpy(hdr + hlen, mask, 4u);
    hlen += 4u;

    uint8_t *frame = (uint8_t *)malloc(hlen + len);
    if (!frame) return false;
    memcpy(frame, hdr, hlen);
    for (size_t i = 0u; i < len; i++) {
        frame[hlen + i] = payload[i] ^ mask[i & 3u];
    }

    size_t sent = 0u;
    size_t total = hlen + len;
    double deadline = cdp_now_ms() + 5000.0;
    while (sent < total) {
        ssize_t n = send(ws->fd, frame + sent, total - sent, MSG_NOSIGNAL);
        if (n > 0) {
            sent += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            double rem = deadline - cdp_now_ms();
            if (rem <= 0.0) { free(frame); return false; }
            struct pollfd pfd = { ws->fd, POLLOUT, 0 };
            if (poll(&pfd, 1, (int)rem + 1) <= 0) { free(frame); return false; }
            continue;
        }
        free(frame);
        return false;
    }
    free(frame);
    return true;
}

static inline bool ig_ws_send_text(ig_ws_t *ws, const char *text, size_t len) {
    return cdp_ws_send_frame(ws, 0x01u, (const uint8_t *)text, len);
}

static inline bool ig_ws_connect(ig_ws_t *ws, uint16_t port, const char *path, int timeout_ms) {
    memset(ws, 0, sizeof(*ws));
    ws->fd = -1;
    ws->rng = (uint64_t)(uintptr_t)ws ^ ((uint64_t)getpid() << 32) ^ (uint64_t)(cdp_now_ms() * 1000.0);

    uint8_t nonce[16];
    for (int i = 0; i < 4; i++) {
        uint32_t r = cdp_ws_next_mask(ws);
        memcpy(nonce + i * 4, &r, 4u);
    }
    char key_b64[32];
    (void)cdp_b64_encode(nonce, sizeof(nonce), key_b64, sizeof(key_b64));

    char key_guid[96];
    snprintf(key_guid, sizeof(key_guid), "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key_b64);
    uint8_t sha[20];
    cdp_sha1((const uint8_t *)key_guid, strlen(key_guid), sha);
    char expected_accept[32];
    (void)cdp_b64_encode(sha, sizeof(sha), expected_accept, sizeof(expected_accept));

    /* Validate upgrade request fits inside req[] BEFORE connecting (prevents OOB read on long paths) */
    char req[1024];
    int rn = snprintf(req, sizeof(req),
                      "GET %s HTTP/1.1\r\n"
                      "Host: 127.0.0.1:%u\r\n"
                      "Upgrade: websocket\r\n"
                      "Connection: Upgrade\r\n"
                      "Sec-WebSocket-Key: %s\r\n"
                      "Sec-WebSocket-Version: 13\r\n\r\n",
                      (path && path[0]) ? path : "/", (unsigned)port, key_b64);
    if (rn <= 0 || (size_t)rn >= sizeof(req)) {
        return false;
    }

    int fd = cdp_socket_cloexec(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    (void)fcntl(fd, F_SETFL, O_NONBLOCK);

    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family      = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port        = htons(port);

    double deadline = cdp_now_ms() + (double)timeout_ms;
    int rc = connect(fd, (struct sockaddr *)&sin, sizeof(sin));
    if (rc < 0 && errno != EINPROGRESS) {
        close(fd);
        return false;
    }
    if (rc < 0) {
        for (;;) {
            if (g_cdp_interrupted) { close(fd); return false; }
            double rem = deadline - cdp_now_ms();
            if (rem <= 0.0) { close(fd); return false; }
            struct pollfd pfd = { fd, POLLOUT, 0 };
            int pr = poll(&pfd, 1, (int)rem + 1);
            if (pr < 0) {
                if (errno == EINTR && !g_cdp_interrupted) continue;
                close(fd);
                return false;
            }
            if (pr == 0) { close(fd); return false; }
            break;
        }
        int so_err = 0;
        socklen_t slen = sizeof(so_err);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &slen) != 0 || so_err != 0) {
            close(fd);
            return false;
        }
    }

    ws->fd = fd;
    size_t sent = 0u;
    while (sent < (size_t)rn) {
        if (g_cdp_interrupted) { close(fd); ws->fd = -1; return false; }
        ssize_t n = send(fd, req + sent, (size_t)rn - sent, MSG_NOSIGNAL);
        if (n > 0) { sent += (size_t)n; continue; }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            double rem = deadline - cdp_now_ms();
            struct pollfd pfd = { fd, POLLOUT, 0 };
            int pr = (rem > 0.0) ? poll(&pfd, 1, (int)rem + 1) : 0;
            if (pr < 0 && errno == EINTR && !g_cdp_interrupted) continue;
            if (pr <= 0) {
                close(fd); ws->fd = -1; return false;
            }
            continue;
        }
        close(fd); ws->fd = -1; return false;
    }

    /* Read HTTP upgrade response headers into ws->rx (preserving any pipelined WS frames!) */
    size_t hdr_end = 0u;
    for (;;) {
        for (size_t i = 0u; i + 4u <= ws->rx_len; i++) {
            if (memcmp(ws->rx + i, "\r\n\r\n", 4u) == 0) {
                hdr_end = i + 4u;
                break;
            }
        }
        if (hdr_end > 0u) break;
        if (ws->rx_len > 16384u || !cdp_ws_rx_ensure(ws, ws->rx_len + 1u, deadline)) {
            close(fd); free(ws->rx); ws->rx = NULL; ws->rx_len = ws->rx_cap = 0u; ws->fd = -1;
            return false;
        }
    }

    char *hdr = (char *)malloc(hdr_end + 1u);
    if (!hdr) {
        close(fd); free(ws->rx); ws->rx = NULL; ws->rx_len = ws->rx_cap = 0u; ws->fd = -1;
        return false;
    }
    memcpy(hdr, ws->rx, hdr_end);
    hdr[hdr_end] = '\0';
    cdp_ws_rx_consume(ws, hdr_end);

    bool ok101 = (strstr(hdr, " 101 ") != NULL) && (strstr(hdr, expected_accept) != NULL);
    free(hdr);
    if (!ok101) {
        close(fd); free(ws->rx); ws->rx = NULL; ws->rx_len = ws->rx_cap = 0u; ws->fd = -1;
        return false;
    }
    return true;
}

static inline bool ig_ws_recv_text(ig_ws_t *ws, char **out_msg, size_t *out_len, int timeout_ms) {
    if (out_msg) *out_msg = NULL;
    if (out_len) *out_len = 0u;
    if (ws->fd < 0) return false;

    double deadline = cdp_now_ms() + (double)timeout_ms;
    cdp_buf_t msg;
    cdp_buf_init(&msg);
    bool in_frag = false;

    for (;;) {
        if (!cdp_ws_rx_ensure(ws, 2u, deadline)) {
            cdp_buf_free(&msg);
            return false;
        }
        uint8_t b0 = ws->rx[0];
        uint8_t b1 = ws->rx[1];
        bool fin    = (b0 & 0x80u) != 0u;
        uint8_t op  = (uint8_t)(b0 & 0x0Fu);
        bool masked = (b1 & 0x80u) != 0u;
        uint64_t plen = (uint64_t)(b1 & 0x7Fu);
        size_t hlen = 2u;

        if (plen == 126u) {
            if (!cdp_ws_rx_ensure(ws, 4u, deadline)) { cdp_buf_free(&msg); return false; }
            plen = ((uint64_t)ws->rx[2] << 8) | (uint64_t)ws->rx[3];
            hlen = 4u;
        } else if (plen == 127u) {
            if (!cdp_ws_rx_ensure(ws, 10u, deadline)) { cdp_buf_free(&msg); return false; }
            plen = 0u;
            for (int i = 0; i < 8; i++) plen = (plen << 8) | (uint64_t)ws->rx[2 + i];
            hlen = 10u;
        }
        /* RFC 6455 §5.5: control frames (op >= 8) MUST NOT be fragmented and payload <= 125 */
        if (op >= 0x08u && (!fin || plen > 125u)) {
            cdp_buf_free(&msg);
            return false;
        }
        if (plen > (uint64_t)CDP_WS_MAX_MSG_BYTES) { cdp_buf_free(&msg); return false; }
        size_t mask_off = hlen;
        if (masked) hlen += 4u;

        size_t total_frame = hlen + (size_t)plen;
        if (!cdp_ws_rx_ensure(ws, total_frame, deadline)) { cdp_buf_free(&msg); return false; }

        uint8_t mask[4] = { 0, 0, 0, 0 };
        if (masked) memcpy(mask, ws->rx + mask_off, 4u);
        uint8_t *payload = ws->rx + hlen;
        if (masked) {
            for (size_t i = 0u; i < (size_t)plen; i++) payload[i] ^= mask[i & 3u];
        }

        if (op == 0x09u) {
            /* Ping -> reply Pong with same payload */
            (void)cdp_ws_send_frame(ws, 0x0Au, payload, (size_t)plen);
            cdp_ws_rx_consume(ws, total_frame);
            continue;
        }
        if (op == 0x0Au) {
            /* Pong -> ignore */
            cdp_ws_rx_consume(ws, total_frame);
            continue;
        }
        if (op == 0x08u) {
            /* Close */
            cdp_ws_rx_consume(ws, total_frame);
            cdp_buf_free(&msg);
            return false;
        }

        if (op == 0x01u || op == 0x02u) {
            /* RFC 6455 §5.4: reject new data frame while a fragmented message is in flight */
            if (in_frag) {
                cdp_ws_rx_consume(ws, total_frame);
                cdp_buf_free(&msg);
                return false;
            }
        } else if (op == 0x00u) {
            /* Continuation frame without an open fragmented message */
            if (!in_frag) {
                cdp_ws_rx_consume(ws, total_frame);
                cdp_buf_free(&msg);
                return false;
            }
        } else {
            /* Unknown/reserved opcode */
            cdp_ws_rx_consume(ws, total_frame);
            cdp_buf_free(&msg);
            return false;
        }

        /* Enforce total reassembled message cap against multi-fragment OOM DoS */
        if ((size_t)plen > CDP_WS_MAX_MSG_BYTES - msg.len) {
            cdp_ws_rx_consume(ws, total_frame);
            cdp_buf_free(&msg);
            return false;
        }
        if (!cdp_buf_append(&msg, (const char *)payload, (size_t)plen)) {
            cdp_ws_rx_consume(ws, total_frame);
            cdp_buf_free(&msg);
            return false;
        }
        cdp_ws_rx_consume(ws, total_frame);
        if (fin) {
            if (!msg.data) {
                msg.data = (char *)calloc(1u, 1u);
            }
            if (out_msg) *out_msg = msg.data;
            else cdp_buf_free(&msg);
            if (out_len) *out_len = msg.len;
            return true;
        }
        in_frag = true;
    }
}

static inline void ig_ws_close(ig_ws_t *ws) {
    if (!ws) return;
    if (ws->fd >= 0) {
        (void)cdp_ws_send_frame(ws, 0x08u, NULL, 0u);
        close(ws->fd);
        ws->fd = -1;
    }
    free(ws->rx);
    ws->rx     = NULL;
    ws->rx_len = 0u;
    ws->rx_cap = 0u;
}

/* Parse ws://127.0.0.1:<port><path> into port + path */
static inline bool cdp_parse_ws_url(const char *url, uint16_t *out_port, char *out_path, size_t path_cap) {
    if (!url || strncmp(url, "ws://", 5u) != 0) return false;
    const char *host = url + 5;
    const char *colon = strchr(host, ':');
    if (!colon) return false;
    char *after_port = NULL;
    long p = strtol(colon + 1, &after_port, 10);
    if (!after_port || p <= 0 || p > 65535) return false;
    *out_port = (uint16_t)p;
    const char *slash = (*after_port == '/') ? after_port : "/";
    snprintf(out_path, path_cap, "%s", slash);
    return true;
}

/* ==================== 6. Safe Browser Process Launcher (POSIX) ==================== */

typedef struct {
    pid_t pid;
    int   stderr_fd;
    int   reg_slot;
    char  profile_dir[256];
    bool  alive;
} ig_browser_proc_t;

static inline bool cdp_find_exe_in_path(const char *exe, char *out, size_t cap) {
    if (!exe || !exe[0]) return false;
    if (strchr(exe, '/')) {
        if (access(exe, X_OK) == 0) {
            snprintf(out, cap, "%s", exe);
            return true;
        }
        return false;
    }
    const char *path = getenv("PATH");
    if (!path) path = "/usr/local/bin:/usr/bin:/bin";
    const char *p = path;
    while (*p) {
        const char *col = strchr(p, ':');
        size_t dlen = col ? (size_t)(col - p) : strlen(p);
        char cand[512];
        if (dlen == 0u) snprintf(cand, sizeof(cand), "./%s", exe);
        else {
            if (dlen > 400u) dlen = 400u;
            snprintf(cand, sizeof(cand), "%.*s/%s", (int)dlen, p, exe);
        }
        if (access(cand, X_OK) == 0) {
            snprintf(out, cap, "%.*s", (int)(cap > 0u ? cap - 1u : 0u), cand);
            return true;
        }
        if (!col) break;
        p = col + 1;
    }
    return false;
}

static inline bool ig_cdp_find_chromium(char *out, size_t cap) {
    /* Prefer direct ELF binary when present so PR_SET_PDEATHSIG tracks the real browser PID */
    static const char *const k_cands[] = {
        "/usr/lib/chromium/chromium",
        "/usr/lib/chromium-browser/chromium-browser",
        "chromium",
        "google-chrome",
        "chromium-browser"
    };
    for (size_t i = 0u; i < sizeof(k_cands) / sizeof(k_cands[0]); i++) {
        if (cdp_find_exe_in_path(k_cands[i], out, cap)) return true;
    }
    return false;
}

static inline bool ig_cdp_find_gecko(char *out, size_t cap) {
    static const char *const k_cands[] = {
        "zen-browser",
        "/usr/bin/zen-browser",
        "firefox",
        "/usr/bin/firefox"
    };
    for (size_t i = 0u; i < sizeof(k_cands) / sizeof(k_cands[0]); i++) {
        if (cdp_find_exe_in_path(k_cands[i], out, cap)) return true;
    }
    return false;
}

static inline bool ig_cdp_pick_free_port(uint16_t *out_port) {
    int fd = cdp_socket_cloexec(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    int one = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family      = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sin.sin_port        = 0;
    if (bind(fd, (struct sockaddr *)&sin, sizeof(sin)) != 0) {
        close(fd);
        return false;
    }
    socklen_t slen = sizeof(sin);
    if (getsockname(fd, (struct sockaddr *)&sin, &slen) != 0) {
        close(fd);
        return false;
    }
    *out_port = ntohs(sin.sin_port);
    close(fd);
    return true;
}

static inline void cdp_rm_rf_depth(const char *path, int depth) {
    if (!path || !path[0] || depth > 24) return;
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {
        unlink(path);
        return;
    }
    DIR *d = opendir(path);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char sub[PATH_MAX];
            int n = snprintf(sub, sizeof(sub), "%s/%s", path, ent->d_name);
            if (n > 0 && (size_t)n < sizeof(sub)) cdp_rm_rf_depth(sub, depth + 1);
        }
        closedir(d);
    }
    rmdir(path);
}

static inline void ig_cdp_rm_rf(const char *path) {
    cdp_rm_rf_depth(path, 0);
}

static inline bool ig_cdp_mktemp_dir(const char *prefix, char *out, size_t cap) {
    snprintf(out, cap, "/tmp/%s_XXXXXX", prefix);
    return mkdtemp(out) != NULL;
}

static inline void ig_browser_drain_stderr(ig_browser_proc_t *bp) {
    if (!bp || bp->stderr_fd < 0) return;
    char tmp[1024];
    for (;;) {
        ssize_t n = read(bp->stderr_fd, tmp, sizeof(tmp));
        if (n <= 0) break;
    }
}

/*
 * Launch a headless browser process and wait (event-driven via poll() on stderr)
 * until `ready_marker` appears. MUST be stopped via ig_browser_stop() on the SAME thread
 * so Linux PR_SET_PDEATHSIG tracks the spawning thread cleanly.
 */
static inline bool ig_browser_launch(ig_browser_proc_t *bp,
                                      char *const argv[],
                                      const char *profile_dir,
                                      const char *ready_marker,
                                      int timeout_ms,
                                      char *out_ready_line,
                                      size_t out_line_cap,
                                      char *err_buf,
                                      size_t err_cap) {
    memset(bp, 0, sizeof(*bp));
    bp->pid       = -1;
    bp->stderr_fd = -1;
    bp->reg_slot  = -1;
    if (profile_dir) snprintf(bp->profile_dir, sizeof(bp->profile_dir), "%s", profile_dir);
    if (out_ready_line && out_line_cap > 0u) out_ready_line[0] = '\0';
    if (err_buf && err_cap > 0u) err_buf[0] = '\0';

    int pfd[2];
    if (pipe(pfd) != 0) {
        if (err_buf) snprintf(err_buf, err_cap, "pipe failed: %s", strerror(errno));
        if (bp->profile_dir[0]) { ig_cdp_rm_rf(bp->profile_dir); bp->profile_dir[0] = '\0'; }
        return false;
    }
    (void)fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[0], F_SETFL, O_NONBLOCK);

    pid_t parent_pid = getpid();
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        if (err_buf) snprintf(err_buf, err_cap, "fork failed: %s", strerror(errno));
        if (bp->profile_dir[0]) { ig_cdp_rm_rf(bp->profile_dir); bp->profile_dir[0] = '\0'; }
        return false;
    }
    if (pid == 0) {
        (void)setpgid(0, 0);
#ifdef __linux__
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent_pid) _exit(1);
#endif
        int devnull_in  = open("/dev/null", O_RDONLY);
        int devnull_out = open("/dev/null", O_WRONLY);
        if (devnull_in >= 0)  { (void)dup2(devnull_in, STDIN_FILENO);  close(devnull_in); }
        if (devnull_out >= 0) { (void)dup2(devnull_out, STDOUT_FILENO); close(devnull_out); }
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }

    close(pfd[1]);
    bp->pid       = pid;
    bp->stderr_fd = pfd[0];
    bp->alive     = true;
    bp->reg_slot  = cdp_reg_add(pid, bp->profile_dir);

    cdp_buf_t sbuf;
    cdp_buf_init(&sbuf);
    double deadline = cdp_now_ms() + (double)timeout_ms;
    bool found = false;

    while (!found && !g_cdp_interrupted) {
        double rem = deadline - cdp_now_ms();
        if (rem <= 0.0) break;
        struct pollfd pfd_in = { bp->stderr_fd, POLLIN, 0 };
        int pr = poll(&pfd_in, 1, (int)rem + 1);
        if (pr < 0) {
            if (errno == EINTR && !g_cdp_interrupted) continue;
            break;
        }
        if (pr == 0) break;

        if (pfd_in.revents & POLLIN) {
            char tmp[2048];
            for (;;) {
                ssize_t n = read(bp->stderr_fd, tmp, sizeof(tmp));
                if (n <= 0) break;
                if (sbuf.len < 65536u) (void)cdp_buf_append(&sbuf, tmp, (size_t)n);
            }
            if (sbuf.data) {
                const char *hit = strstr(sbuf.data, ready_marker);
                if (hit) {
                    const char *ls = hit;
                    while (ls > sbuf.data && ls[-1] != '\n' && ls[-1] != '\r') ls--;
                    const char *le = hit;
                    while (*le && *le != '\n' && *le != '\r') le++;
                    if (out_ready_line && out_line_cap > 0u) {
                        size_t ll = (size_t)(le - ls);
                        if (ll >= out_line_cap) ll = out_line_cap - 1u;
                        memcpy(out_ready_line, ls, ll);
                        out_ready_line[ll] = '\0';
                    }
                    found = true;
                    break;
                }
            }
        }
        if (pfd_in.revents & (POLLHUP | POLLERR)) {
            break;
        }
    }

    if (!found) {
        if (err_buf && err_cap > 0u) {
            const char *tail = "";
            if (sbuf.data && sbuf.len > 0u) {
                tail = (sbuf.len > 220u) ? (sbuf.data + sbuf.len - 220u) : sbuf.data;
            }
            snprintf(err_buf, err_cap, "browser startup timeout/exit waiting for '%s': %s", ready_marker, tail);
        }
        cdp_buf_free(&sbuf);
        /* Clean up failed process on this same thread */
        kill(-bp->pid, SIGKILL);
        kill(bp->pid, SIGKILL);
        while (waitpid(bp->pid, NULL, 0) < 0) {
            if (errno != EINTR) break;
        }
        close(bp->stderr_fd);
        bp->pid = -1;
        bp->stderr_fd = -1;
        bp->alive = false;
        cdp_reg_clear(bp->reg_slot);
        bp->reg_slot = -1;
        if (bp->profile_dir[0]) {
            ig_cdp_rm_rf(bp->profile_dir);
            bp->profile_dir[0] = '\0';
        }
        return false;
    }

    cdp_buf_free(&sbuf);
    return true;
}

static inline void ig_browser_stop(ig_browser_proc_t *bp) {
    if (!bp) return;
    if (bp->alive && bp->pid > 0) {
        kill(-bp->pid, SIGKILL);
        kill(bp->pid, SIGKILL);
        int st = 0;
        while (waitpid(bp->pid, &st, 0) < 0) {
            if (errno != EINTR) break;
        }
        bp->pid   = -1;
        bp->alive = false;
    }
    if (bp->stderr_fd >= 0) {
        close(bp->stderr_fd);
        bp->stderr_fd = -1;
    }
    cdp_reg_clear(bp->reg_slot);
    bp->reg_slot = -1;
    if (bp->profile_dir[0]) {
        ig_cdp_rm_rf(bp->profile_dir);
        bp->profile_dir[0] = '\0';
    }
}

static inline void ig_cdp_cleanup_registered(void) {
    pthread_mutex_lock(&g_cdp_reg_mu);
    for (int i = 0; i < CDP_MAX_ACTIVE_PROCS; i++) {
        pid_t p = (pid_t)g_cdp_active_pids[i];
        if (p > 0) {
            (void)kill(-p, SIGKILL);
            (void)kill(p, SIGKILL);
            g_cdp_active_pids[i] = 0;
        }
        if (g_cdp_active_dirs[i][0]) {
            ig_cdp_rm_rf(g_cdp_active_dirs[i]);
            g_cdp_active_dirs[i][0] = '\0';
        }
    }
    pthread_mutex_unlock(&g_cdp_reg_mu);
}

#endif /* IG_CDP_BRIDGE_H */
