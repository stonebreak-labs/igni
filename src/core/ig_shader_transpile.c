/*
 * src/core/ig_shader_transpile.c — Pure ISO C11 GLSL 450 Fragment Shader Transpiler
 *
 * Shared between `libigni_core` (live IG_SHADER_PLAYGROUND in native & freestanding WASM)
 * and `tools/igni_shader.c` (`igni shader check` / `igni shader compile`).
 *
 * Zero OS, POSIX, file I/O, Vulkan, or Wayland headers.
 */
#include "ig_shader_transpile.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Freestanding-Safe Pure C11 Helpers ==================== */

static int sht_isxdigit(int c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static int sht_isprint(int c) {
    return c >= 0x20 && c <= 0x7e;
}

static uint64_t sht_parse_u64_n(const char *s, size_t len) {
    if (!s || len == 0u) return 0u;
    size_t i = 0u;
    while (i < len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
    uint64_t base = 10u;
    if (i + 1u < len && s[i] == '0' && (s[i + 1u] == 'x' || s[i + 1u] == 'X')) {
        base = 16u;
        i += 2u;
    }
    uint64_t v = 0u;
    while (i < len) {
        char c = s[i];
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = 10 + (c - 'a');
        else if (c >= 'A' && c <= 'F') d = 10 + (c - 'A');
        if (d < 0 || (uint64_t)d >= base) break;
        if (v <= (UINT64_MAX - (uint64_t)d) / base) {
            v = v * base + (uint64_t)d;
        } else {
            v = UINT64_MAX;
        }
        i++;
    }
    return v;
}

static int64_t sht_parse_i64_n(const char *s, size_t len) {
    if (!s || len == 0u) return 0;
    size_t i = 0u;
    while (i < len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
    bool neg = false;
    if (i < len && s[i] == '-') { neg = true; i++; }
    else if (i < len && s[i] == '+') { i++; }
    uint64_t uv = sht_parse_u64_n(s + i, len - i);
    if (neg) {
        if (uv >= (uint64_t)INT64_MAX + 1u) return (-INT64_MAX - 1);
        return -(int64_t)uv;
    }
    if (uv > (uint64_t)INT64_MAX) return INT64_MAX;
    return (int64_t)uv;
}

static double sht_strtod(const char *s, char **endptr) {
    const char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    bool neg = false;
    if (*p == '-') { neg = true; p++; }
    else if (*p == '+') { p++; }
    double val = 0.0;
    const char *start = p;
    while (*p >= '0' && *p <= '9') {
        val = val * 10.0 + (double)(*p - '0');
        p++;
    }
    if (*p == '.') {
        p++;
        double frac = 0.1;
        while (*p >= '0' && *p <= '9') {
            val += (double)(*p - '0') * frac;
            frac *= 0.1;
            p++;
        }
    }
    if (p != start && (*p == 'e' || *p == 'E')) {
        const char *ep = p + 1;
        bool eneg = false;
        if (*ep == '-') { eneg = true; ep++; }
        else if (*ep == '+') { ep++; }
        if (*ep >= '0' && *ep <= '9') {
            int expv = 0;
            while (*ep >= '0' && *ep <= '9') {
                if (expv < 300) expv = expv * 10 + (*ep - '0');
                ep++;
            }
            double mul = 1.0;
            double b = eneg ? 0.1 : 10.0;
            while (expv > 0) {
                if (expv & 1) mul *= b;
                b *= b;
                expv >>= 1;
            }
            val *= mul;
            p = ep;
        }
    }
    if (endptr) *endptr = (char *)(p == start ? s : p);
    return neg ? -val : val;
}

/* ==================== Dynamic String Builder ==================== */

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
    bool   oom;
} sht_sb_t;

static void sht_sb_init(sht_sb_t *sb, size_t cap) {
    if (cap < 256u) cap = 256u;
    sb->data = (char *)malloc(cap);
    sb->len  = 0u;
    sb->cap  = sb->data ? cap : 0u;
    sb->oom  = (sb->data == NULL);
    if (sb->data) sb->data[0] = '\0';
}

static void sht_sb_reserve(sht_sb_t *sb, size_t extra) {
    if (sb->oom) return;
    if (extra > ((size_t)-1) - sb->len - 1u) { sb->oom = true; return; }
    size_t need = sb->len + extra + 1u;
    if (need <= sb->cap) return;
    size_t ncap = sb->cap ? sb->cap : 256u;
    while (ncap < need) {
        if (ncap > ((size_t)-1) / 2u) { ncap = need; break; }
        ncap *= 2u;
    }
    char *nd = (char *)realloc(sb->data, ncap);
    if (!nd) { sb->oom = true; return; }
    sb->data = nd;
    sb->cap  = ncap;
}

static void sht_sb_putc(sht_sb_t *sb, char c) {
    sht_sb_reserve(sb, 1u);
    if (sb->len + 1u < sb->cap) {
        sb->data[sb->len++] = c;
        sb->data[sb->len]   = '\0';
    }
}

static void sht_sb_putn(sht_sb_t *sb, const char *s, size_t n) {
    if (!s || n == 0u) return;
    sht_sb_reserve(sb, n);
    if (sb->len + n < sb->cap) {
        memcpy(sb->data + sb->len, s, n);
        sb->len += n;
        sb->data[sb->len] = '\0';
    }
}

static void sht_sb_puts(sht_sb_t *sb, const char *s) {
    if (s) sht_sb_putn(sb, s, strlen(s));
}

static void sht_sb_printf(sht_sb_t *sb, const char *fmt, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) sht_sb_putn(sb, tmp, (size_t)((n < (int)sizeof(tmp)) ? n : (int)sizeof(tmp) - 1));
}

/* ==================== Arena Allocator (Zero Leaks on Parse/Check) ==================== */

typedef struct sht_arena_blk_s {
    struct sht_arena_blk_s *next;
    size_t                 used;
    size_t                 cap;
    uint8_t                data[];
} sht_arena_blk_t;

typedef struct {
    sht_arena_blk_t *head;
    bool             oom;
} sht_arena_t;

static void sht_arena_init(sht_arena_t *a) {
    a->head = NULL;
    a->oom  = false;
}

static void sht_arena_free(sht_arena_t *a) {
    sht_arena_blk_t *cur = a->head;
    while (cur) {
        sht_arena_blk_t *nx = cur->next;
        free(cur);
        cur = nx;
    }
    a->head = NULL;
    a->oom  = false;
}

static void *sht_arena_alloc(sht_arena_t *a, size_t sz) {
    if (!a || a->oom) return NULL;
    if (sz > ((size_t)-1) - 7u) { a->oom = true; return NULL; }
    sz = (sz + 7u) & ~7u;
    if (!a->head || sz > a->head->cap - a->head->used) {
        size_t cap = (sz > 32768u) ? (sz + 4096u) : 65536u;
        if (cap < sz || cap > ((size_t)-1) - sizeof(sht_arena_blk_t)) {
            a->oom = true;
            return NULL;
        }
        sht_arena_blk_t *blk = (sht_arena_blk_t *)malloc(sizeof(sht_arena_blk_t) + cap);
        if (!blk) { a->oom = true; return NULL; }
        blk->next = a->head;
        blk->used = 0u;
        blk->cap  = cap;
        a->head   = blk;
    }
    void *p = a->head->data + a->head->used;
    a->head->used += sz;
    memset(p, 0, sz);
    return p;
}

static char *sht_arena_strndup(sht_arena_t *a, const char *s, size_t n) {
    if (!a || a->oom || n == ((size_t)-1)) {
        if (a) a->oom = true;
        return NULL;
    }
    char *p = (char *)sht_arena_alloc(a, n + 1u);
    if (!p) return NULL;
    if (n > 0u) memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

/* ==================== Diagnostics ==================== */

typedef struct {
    const char *file;
    int         line;
    int         col;
    bool        is_warn;
    char        code[16];
    char        message[256];
    char        hint[256];
} sht_diag_t;

typedef struct {
    sht_diag_t *items;
    size_t     count;
    size_t     cap;
    size_t     errors;
    size_t     warnings;
} sht_diags_t;

static void sht_diags_init(sht_diags_t *d) {
    memset(d, 0, sizeof(*d));
}

static void sht_diags_free(sht_diags_t *d) {
    free(d->items);
    memset(d, 0, sizeof(*d));
}

static void sht_diag_add(sht_diags_t *d, const char *file, int line, int col,
                     bool is_warn, const char *code,
                     const char *msg, const char *hint) {
    if (d->count >= 128u) return;
    if (d->count >= d->cap) {
        size_t ncap = d->cap ? d->cap * 2u : 16u;
        sht_diag_t *ni = (sht_diag_t *)realloc(d->items, ncap * sizeof(sht_diag_t));
        if (!ni) return;
        d->items = ni;
        d->cap   = ncap;
    }
    sht_diag_t *it = &d->items[d->count++];
    memset(it, 0, sizeof(*it));
    it->file    = file ? file : "<input>";
    it->line    = line > 0 ? line : 1;
    it->col     = col > 0 ? col : 1;
    it->is_warn = is_warn;
    snprintf(it->code, sizeof(it->code), "%s", code ? code : "SH000");
    snprintf(it->message, sizeof(it->message), "%s", msg ? msg : "shader error");
    snprintf(it->hint, sizeof(it->hint), "%s", hint ? hint : "");
    if (is_warn) d->warnings++;
    else         d->errors++;
}


/* ==================== Type System ==================== */

typedef enum {
    SHT_TY_ERR = 0,
    SHT_TY_VOID,
    SHT_TY_BOOL,
    SHT_TY_INT,
    SHT_TY_UINT,
    SHT_TY_FLOAT,
    SHT_TY_VEC2,
    SHT_TY_VEC3,
    SHT_TY_VEC4,
    SHT_TY_IVEC2,
    SHT_TY_IVEC3,
    SHT_TY_IVEC4,
    SHT_TY_UVEC2,
    SHT_TY_UVEC3,
    SHT_TY_UVEC4,
    SHT_TY_BVEC2,
    SHT_TY_BVEC3,
    SHT_TY_BVEC4,
    SHT_TY_MAT2,
    SHT_TY_MAT3,
    SHT_TY_MAT4,
    SHT_TY_SAMPLER2D
} sht_type_t;

static bool sht_ty_is_scalar(sht_type_t t) {
    return t == SHT_TY_BOOL || t == SHT_TY_INT || t == SHT_TY_UINT || t == SHT_TY_FLOAT;
}
static bool sht_ty_is_vec(sht_type_t t) {
    return t >= SHT_TY_VEC2 && t <= SHT_TY_BVEC4;
}
static bool sht_ty_is_mat(sht_type_t t) {
    return t == SHT_TY_MAT2 || t == SHT_TY_MAT3 || t == SHT_TY_MAT4;
}
static int sht_ty_vec_dim(sht_type_t t) {
    switch (t) {
        case SHT_TY_BOOL: case SHT_TY_INT: case SHT_TY_UINT: case SHT_TY_FLOAT: return 1;
        case SHT_TY_VEC2: case SHT_TY_IVEC2: case SHT_TY_UVEC2: case SHT_TY_BVEC2: return 2;
        case SHT_TY_VEC3: case SHT_TY_IVEC3: case SHT_TY_UVEC3: case SHT_TY_BVEC3: return 3;
        case SHT_TY_VEC4: case SHT_TY_IVEC4: case SHT_TY_UVEC4: case SHT_TY_BVEC4: return 4;
        default: return 0;
    }
}
static int sht_ty_mat_dim(sht_type_t t) {
    if (t == SHT_TY_MAT2) return 2;
    if (t == SHT_TY_MAT3) return 3;
    if (t == SHT_TY_MAT4) return 4;
    return 0;
}
static sht_type_t sht_ty_elem(sht_type_t t) {
    switch (t) {
        case SHT_TY_FLOAT: case SHT_TY_VEC2: case SHT_TY_VEC3: case SHT_TY_VEC4:
        case SHT_TY_MAT2:  case SHT_TY_MAT3: case SHT_TY_MAT4: return SHT_TY_FLOAT;
        case SHT_TY_INT:   case SHT_TY_IVEC2: case SHT_TY_IVEC3: case SHT_TY_IVEC4: return SHT_TY_INT;
        case SHT_TY_UINT:  case SHT_TY_UVEC2: case SHT_TY_UVEC3: case SHT_TY_UVEC4: return SHT_TY_UINT;
        case SHT_TY_BOOL:  case SHT_TY_BVEC2: case SHT_TY_BVEC3: case SHT_TY_BVEC4: return SHT_TY_BOOL;
        default: return SHT_TY_ERR;
    }
}
static sht_type_t sht_ty_make_vec(sht_type_t elem, int dim) {
    if (dim == 1) return elem;
    if (elem == SHT_TY_FLOAT) return (dim == 2) ? SHT_TY_VEC2 : (dim == 3) ? SHT_TY_VEC3 : (dim == 4) ? SHT_TY_VEC4 : SHT_TY_ERR;
    if (elem == SHT_TY_INT)   return (dim == 2) ? SHT_TY_IVEC2 : (dim == 3) ? SHT_TY_IVEC3 : (dim == 4) ? SHT_TY_IVEC4 : SHT_TY_ERR;
    if (elem == SHT_TY_UINT)  return (dim == 2) ? SHT_TY_UVEC2 : (dim == 3) ? SHT_TY_UVEC3 : (dim == 4) ? SHT_TY_UVEC4 : SHT_TY_ERR;
    if (elem == SHT_TY_BOOL)  return (dim == 2) ? SHT_TY_BVEC2 : (dim == 3) ? SHT_TY_BVEC3 : (dim == 4) ? SHT_TY_BVEC4 : SHT_TY_ERR;
    return SHT_TY_ERR;
}
static const char *const k_sht_glsl_types[22] = {
    "<error>", "void", "bool", "int", "uint", "float",
    "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4",
    "uvec2", "uvec3", "uvec4", "bvec2", "bvec3", "bvec4",
    "mat2", "mat3", "mat4", "sampler2D"
};
static const char *const k_sht_wgsl_types[22] = {
    "f32", "", "bool", "i32", "u32", "f32",
    "vec2<f32>", "vec3<f32>", "vec4<f32>", "vec2<i32>", "vec3<i32>", "vec4<i32>",
    "vec2<u32>", "vec3<u32>", "vec4<u32>", "vec2<bool>", "vec3<bool>", "vec4<bool>",
    "mat2x2<f32>", "mat3x3<f32>", "mat4x4<f32>", "texture_2d<f32>"
};
static const char *sht_ty_glsl_name(sht_type_t t) {
    return ((unsigned)t < 22u) ? k_sht_glsl_types[(unsigned)t] : "<error>";
}
static const char *sht_ty_wgsl_name(sht_type_t t) {
    return ((unsigned)t < 22u) ? k_sht_wgsl_types[(unsigned)t] : "f32";
}

static sht_type_t sht_parse_type_name(const char *s, size_t n) {
    for (unsigned i = 1u; i < 21u; i++) {
        const char *tn = k_sht_glsl_types[i];
        if (strlen(tn) == n && memcmp(s, tn, n) == 0) return (sht_type_t)i;
    }
    return SHT_TY_ERR;
}

/* ==================== Lexer ==================== */

typedef enum {
    SHT_TK_EOF = 0,
    SHT_TK_IDENT,
    SHT_TK_INT_LIT,
    SHT_TK_UINT_LIT,
    SHT_TK_FLOAT_LIT,
    /* Punctuators / Operators */
    SHT_TK_LPAREN, SHT_TK_RPAREN, SHT_TK_LBRACE, SHT_TK_RBRACE, SHT_TK_LBRACK, SHT_TK_RBRACK,
    SHT_TK_SEMI, SHT_TK_COMMA, SHT_TK_DOT, SHT_TK_QUEST, SHT_TK_COLON,
    SHT_TK_PLUS, SHT_TK_MINUS, SHT_TK_STAR, SHT_TK_SLASH, SHT_TK_PERCENT,
    SHT_TK_AMP, SHT_TK_PIPE, SHT_TK_CARET, SHT_TK_TILDE, SHT_TK_BANG,
    SHT_TK_LT, SHT_TK_GT, SHT_TK_EQ,
    SHT_TK_LE, SHT_TK_GE, SHT_TK_EQEQ, SHT_TK_NEQ,
    SHT_TK_ANDAND, SHT_TK_OROR,
    SHT_TK_SHL, SHT_TK_SHR,
    SHT_TK_PLUSPLUS, SHT_TK_MINUSMINUS,
    SHT_TK_PLUSEQ, SHT_TK_MINUSEQ, SHT_TK_STAREQ, SHT_TK_SLASHEQ, SHT_TK_PERCENTEQ,
    SHT_TK_AMPEQ, SHT_TK_PIPEEQ, SHT_TK_CARETEQ
} sht_tk_kind_t;

typedef struct {
    sht_tk_kind_t kind;
    const char  *text;
    size_t       len;
    int          line;
    int          col;
} sht_tok_t;

typedef struct {
    sht_tok_t   *toks;
    size_t      count;
    size_t      cap;
    const char *file;
    bool        saw_version;
    int         version_num;
    bool        version_es;
    bool        oom;
} sht_lex_t;

static void sht_lex_push(sht_lex_t *lx, sht_tk_kind_t k, const char *txt, size_t len, int line, int col) {
    if (lx->oom) return;
    if (lx->count >= lx->cap) {
        size_t ncap = lx->cap ? lx->cap * 2u : 256u;
        if (ncap < lx->cap || ncap > ((size_t)-1) / sizeof(sht_tok_t)) {
            lx->oom = true;
            return;
        }
        sht_tok_t *nt = (sht_tok_t *)realloc(lx->toks, ncap * sizeof(sht_tok_t));
        if (!nt) { lx->oom = true; return; }
        lx->toks = nt;
        lx->cap  = ncap;
    }
    lx->toks[lx->count++] = (sht_tok_t){ k, txt, len, line, col };
}

static bool sht_is_unsupported_keyword(const char *s, size_t n, const char **hint_out) {
    static const struct { const char *kw; const char *hint; } k_bad[] = {
        { "sampler1D",    "Only `layout(set = 0, binding = 1) uniform sampler2D u_image;` and `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` are supported in IG_SHADER_CANVAS." },
        { "sampler3D",    "Only `layout(set = 0, binding = 1) uniform sampler2D u_image;` and `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` are supported in IG_SHADER_CANVAS." },
        { "samplerCube",  "Only `layout(set = 0, binding = 1) uniform sampler2D u_image;` and `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` are supported in IG_SHADER_CANVAS." },
        { "isampler2D",   "Only `layout(set = 0, binding = 1) uniform sampler2D u_image;` and `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` are supported in IG_SHADER_CANVAS." },
        { "usampler2D",   "Only `layout(set = 0, binding = 1) uniform sampler2D u_image;` and `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` are supported in IG_SHADER_CANVAS." },
        { "image2D",      "Storage images/compute shaders are not supported in IG_SHADER_CANVAS fragment shaders." },
        { "buffer",       "Storage buffers (SSBO) are not supported; pass custom data via u_params[0..23]." },
        { "shared",       "Compute shared memory is not supported in IG_SHADER_CANVAS fragment shaders." },
        { "atomic_uint",  "Atomics are not supported in IG_SHADER_CANVAS fragment shaders." },
        { "double",       "WebGPU WGSL & WebGL2 do not support 64-bit float (`double`); use `float`." },
        { "dvec2",        "WebGPU WGSL & WebGL2 do not support `dvec2`; use `vec2`." },
        { "dvec3",        "WebGPU WGSL & WebGL2 do not support `dvec3`; use `vec3`." },
        { "dvec4",        "WebGPU WGSL & WebGL2 do not support `dvec4`; use `vec4`." },
        { "dmat2",        "WebGPU WGSL & WebGL2 do not support `dmat2`; use `mat2`." },
        { "dmat3",        "WebGPU WGSL & WebGL2 do not support `dmat3`; use `mat3`." },
        { "dmat4",        "WebGPU WGSL & WebGL2 do not support `dmat4`; use `mat4`." },
        { "switch",       "Use `if / else if / else` chains for clean cross-backend portability." },
        { "subroutine",   "Subroutines are not supported in SPIR-V/WGSL/WebGL2." },
        { "gl_FragCoord", "Use `v_screen_px` (window physical px), `v_local_px` (canvas px), or `v_uv` ([0..1])." },
        { "gl_FragColor", "Declare `layout(location = 0) out vec4 out_color;` and assign to `out_color`." },
    };
    for (size_t i = 0u; i < sizeof(k_bad) / sizeof(k_bad[0]); i++) {
        if (strlen(k_bad[i].kw) == n && memcmp(s, k_bad[i].kw, n) == 0) {
            if (hint_out) *hint_out = k_bad[i].hint;
            return true;
        }
    }
    return false;
}

static bool sht_lex_source(sht_lex_t *lx, const char *file, const char *src, size_t len, sht_diags_t *diags) {
    memset(lx, 0, sizeof(*lx));
    lx->file = file;
    size_t i = 0u;
    int line = 1, col = 1;

    while (i < len) {
        char c = src[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            i++; col++; continue;
        }
        if (c == '\n') {
            i++; line++; col = 1; continue;
        }
        /* Line comment */
        if (c == '/' && i + 1u < len && src[i + 1u] == '/') {
            i += 2u; col += 2;
            while (i < len && src[i] != '\n') { i++; col++; }
            continue;
        }
        /* Block comment */
        if (c == '/' && i + 1u < len && src[i + 1u] == '*') {
            int cl = line, cc = col;
            i += 2u; col += 2;
            bool closed = false;
            while (i + 1u < len) {
                if (src[i] == '*' && src[i + 1u] == '/') {
                    i += 2u; col += 2; closed = true; break;
                }
                if (src[i] == '\n') { i++; line++; col = 1; }
                else { i++; col++; }
            }
            if (!closed) {
                sht_diag_add(diags, file, cl, cc, false, "SH004",
                         "unterminated block comment", "Close the comment with `*/`.");
                return false;
            }
            continue;
        }
        /* Preprocessor directive */
        if (c == '#') {
            int dl = line, dc = col;
            size_t start = i;
            while (i < len && src[i] != '\n') { i++; col++; }
            const char *p = src + start + 1u;
            const char *end = src + i;
            while (p < end && (*p == ' ' || *p == '\t')) p++;
            const char *w0 = p;
            while (p < end && isalpha((unsigned char)*p)) p++;
            size_t wlen = (size_t)(p - w0);
            if (wlen == 7u && memcmp(w0, "version", 7u) == 0) {
                while (p < end && (*p == ' ' || *p == '\t')) p++;
                int ver = 0;
                while (p < end && isdigit((unsigned char)*p)) {
                    if (ver < 100000) ver = ver * 10 + (*p - '0');
                    p++;
                }
                while (p < end && (*p == ' ' || *p == '\t')) p++;
                bool is_es = (p + 2 <= end && p[0] == 'e' && p[1] == 's');
                lx->saw_version = true;
                lx->version_num = ver;
                lx->version_es  = is_es;
                if (ver != 450 || is_es) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "expected `#version 450` (found `#version %d%s`)",
                             ver, is_es ? " es" : "");
                    sht_diag_add(diags, file, dl, dc, false, "SH001", msg,
                             "Canonical Igni shaders are authored in Vulkan GLSL 450 (`#version 450`) and transpiled automatically to WGSL + WebGL2 ES 3.00.");
                }
            } else if (wlen == 6u && memcmp(w0, "define", 6u) == 0) {
                sht_diag_add(diags, file, dl, dc, false, "SH002",
                         "`#define` preprocessor macros are not part of the portable Igni shader subset",
                         "Use typed `const float/int/vecN NAME = ...;` declarations instead for WebGPU WGSL portability.");
            } else {
                char dname[32];
                size_t cn = (wlen < sizeof(dname) - 1u) ? wlen : sizeof(dname) - 1u;
                memcpy(dname, w0, cn); dname[cn] = '\0';
                char msg[160];
                snprintf(msg, sizeof(msg), "unsupported preprocessor directive `#%s`", dname);
                sht_diag_add(diags, file, dl, dc, false, "SH002", msg,
                         "Only `#version 450` is supported in portable Igni fragment shaders.");
            }
            continue;
        }
        /* Identifier / Keyword */
        if (isalpha((unsigned char)c) || c == '_') {
            int tl = line, tc = col;
            size_t start = i;
            while (i < len && (isalnum((unsigned char)src[i]) || src[i] == '_')) { i++; col++; }
            const char *bad_hint = NULL;
            if (sht_is_unsupported_keyword(src + start, i - start, &bad_hint)) {
                char kw[64];
                size_t kn = (i - start < sizeof(kw) - 1u) ? (i - start) : sizeof(kw) - 1u;
                memcpy(kw, src + start, kn); kw[kn] = '\0';
                char msg[160];
                snprintf(msg, sizeof(msg), "non-portable GLSL construct `%s`", kw);
                sht_diag_add(diags, file, tl, tc, false, "SH002", msg, bad_hint);
            }
            sht_lex_push(lx, SHT_TK_IDENT, src + start, i - start, tl, tc);
            continue;
        }
        /* Number literal */
        if (isdigit((unsigned char)c) || (c == '.' && i + 1u < len && isdigit((unsigned char)src[i + 1u]))) {
            int tl = line, tc = col;
            size_t start = i;
            bool is_float = false;
            bool is_uint  = false;
            if (c == '0' && i + 1u < len && (src[i + 1u] == 'x' || src[i + 1u] == 'X')) {
                i += 2u; col += 2;
                while (i < len && sht_isxdigit((unsigned char)src[i])) { i++; col++; }
                if (i < len && (src[i] == 'u' || src[i] == 'U')) { is_uint = true; i++; col++; }
            } else {
                while (i < len && isdigit((unsigned char)src[i])) { i++; col++; }
                if (i < len && src[i] == '.') {
                    is_float = true; i++; col++;
                    while (i < len && isdigit((unsigned char)src[i])) { i++; col++; }
                }
                if (i < len && (src[i] == 'e' || src[i] == 'E')) {
                    is_float = true; i++; col++;
                    if (i < len && (src[i] == '+' || src[i] == '-')) { i++; col++; }
                    while (i < len && isdigit((unsigned char)src[i])) { i++; col++; }
                }
                if (is_float && i < len && (src[i] == 'f' || src[i] == 'F')) { i++; col++; }
                else if (!is_float && i < len && (src[i] == 'u' || src[i] == 'U')) { is_uint = true; i++; col++; }
            }
            sht_lex_push(lx, is_float ? SHT_TK_FLOAT_LIT : (is_uint ? SHT_TK_UINT_LIT : SHT_TK_INT_LIT),
                     src + start, i - start, tl, tc);
            continue;
        }
        /* 2-char operators */
        int tl = line, tc = col;
        char n1 = (i + 1u < len) ? src[i + 1u] : '\0';
        sht_tk_kind_t k2 = SHT_TK_EOF;
        if      (c == '<' && n1 == '=') k2 = SHT_TK_LE;
        else if (c == '>' && n1 == '=') k2 = SHT_TK_GE;
        else if (c == '=' && n1 == '=') k2 = SHT_TK_EQEQ;
        else if (c == '!' && n1 == '=') k2 = SHT_TK_NEQ;
        else if (c == '&' && n1 == '&') k2 = SHT_TK_ANDAND;
        else if (c == '|' && n1 == '|') k2 = SHT_TK_OROR;
        else if (c == '<' && n1 == '<') k2 = SHT_TK_SHL;
        else if (c == '>' && n1 == '>') k2 = SHT_TK_SHR;
        else if (c == '+' && n1 == '+') k2 = SHT_TK_PLUSPLUS;
        else if (c == '-' && n1 == '-') k2 = SHT_TK_MINUSMINUS;
        else if (c == '+' && n1 == '=') k2 = SHT_TK_PLUSEQ;
        else if (c == '-' && n1 == '=') k2 = SHT_TK_MINUSEQ;
        else if (c == '*' && n1 == '=') k2 = SHT_TK_STAREQ;
        else if (c == '/' && n1 == '=') k2 = SHT_TK_SLASHEQ;
        else if (c == '%' && n1 == '=') k2 = SHT_TK_PERCENTEQ;
        else if (c == '&' && n1 == '=') k2 = SHT_TK_AMPEQ;
        else if (c == '|' && n1 == '=') k2 = SHT_TK_PIPEEQ;
        else if (c == '^' && n1 == '=') k2 = SHT_TK_CARETEQ;
        if (k2 != SHT_TK_EOF) {
            sht_lex_push(lx, k2, src + i, 2u, tl, tc);
            i += 2u; col += 2; continue;
        }
        /* 1-char punctuators */
        sht_tk_kind_t k1 = SHT_TK_EOF;
        switch (c) {
            case '(': k1 = SHT_TK_LPAREN; break;
            case ')': k1 = SHT_TK_RPAREN; break;
            case '{': k1 = SHT_TK_LBRACE; break;
            case '}': k1 = SHT_TK_RBRACE; break;
            case '[': k1 = SHT_TK_LBRACK; break;
            case ']': k1 = SHT_TK_RBRACK; break;
            case ';': k1 = SHT_TK_SEMI; break;
            case ',': k1 = SHT_TK_COMMA; break;
            case '.': k1 = SHT_TK_DOT; break;
            case '?': k1 = SHT_TK_QUEST; break;
            case ':': k1 = SHT_TK_COLON; break;
            case '+': k1 = SHT_TK_PLUS; break;
            case '-': k1 = SHT_TK_MINUS; break;
            case '*': k1 = SHT_TK_STAR; break;
            case '/': k1 = SHT_TK_SLASH; break;
            case '%': k1 = SHT_TK_PERCENT; break;
            case '&': k1 = SHT_TK_AMP; break;
            case '|': k1 = SHT_TK_PIPE; break;
            case '^': k1 = SHT_TK_CARET; break;
            case '~': k1 = SHT_TK_TILDE; break;
            case '!': k1 = SHT_TK_BANG; break;
            case '<': k1 = SHT_TK_LT; break;
            case '>': k1 = SHT_TK_GT; break;
            case '=': k1 = SHT_TK_EQ; break;
            default: {
                char msg[96];
                snprintf(msg, sizeof(msg), "unexpected character '%c' (0x%02x)",
                         sht_isprint((unsigned char)c) ? c : '?', (unsigned char)c);
                sht_diag_add(diags, file, tl, tc, false, "SH004", msg, "Remove the invalid character.");
                i++; col++;
                continue;
            }
        }
        sht_lex_push(lx, k1, src + i, 1u, tl, tc);
        i++; col++;
    }
    sht_lex_push(lx, SHT_TK_EOF, "", 0u, line, col);
    if (lx->oom) {
        sht_diag_add(diags, file, 1, 1, false, "SH000",
                 "out of memory while lexing shader",
                 "Reduce shader source size or free memory.");
        return false;
    }
    if (!lx->saw_version) {
        sht_diag_add(diags, file, 1, 1, false, "SH001",
                 "missing `#version 450` directive at top of shader",
                 "Add `#version 450` on line 1.");
    }
    return diags->errors == 0u;
}

/* ==================== AST Nodes ==================== */

typedef struct sht_expr_s sht_expr_t;
typedef struct sht_stmt_s sht_stmt_t;
typedef struct sht_decl_s sht_decl_t;

typedef enum {
    SHT_EX_INT,
    SHT_EX_UINT,
    SHT_EX_FLOAT,
    SHT_EX_BOOL,
    SHT_EX_IDENT,
    SHT_EX_UNARY,
    SHT_EX_POSTFIX,
    SHT_EX_BINARY,
    SHT_EX_ASSIGN,
    SHT_EX_TERNARY,
    SHT_EX_CALL,
    SHT_EX_INDEX,
    SHT_EX_MEMBER
} sht_ex_kind_t;

struct sht_expr_s {
    sht_ex_kind_t kind;
    sht_type_t    type;
    bool         is_uniform;
    int          line;
    int          col;
    union {
        struct { const char *text; long val; } lit_i;
        struct { const char *text; unsigned long val; } lit_u;
        struct { const char *text; } lit_f;
        struct { bool val; } lit_b;
        struct { const char *name; int ubo_slot; bool is_varying; bool is_out; bool is_param_ref; } ident;
        struct { sht_tk_kind_t op; sht_expr_t *operand; } unary;
        struct { sht_tk_kind_t op; sht_expr_t *lhs; sht_expr_t *rhs; } binary;
        struct { sht_expr_t *cond; sht_expr_t *t_br; sht_expr_t *f_br; } tern;
        struct { const char *name; sht_type_t ctor_type; bool is_user_fn; sht_expr_t **args; size_t argc; } call;
        struct { sht_expr_t *base; sht_expr_t *index; } idx;
        struct { sht_expr_t *base; const char *field; } mem;
    } u;
};

struct sht_decl_s {
    const char *name;
    sht_type_t   type;
    bool        is_const;
    bool        mutated;
    bool        is_uniform;
    int         line;
    int         col;
    sht_expr_t  *init;
    sht_decl_t  *next;
};

typedef enum {
    SHT_ST_BLOCK,
    SHT_ST_DECL,
    SHT_ST_IF,
    SHT_ST_FOR,
    SHT_ST_WHILE,
    SHT_ST_RETURN,
    SHT_ST_DISCARD,
    SHT_ST_BREAK,
    SHT_ST_CONTINUE,
    SHT_ST_EXPR,
    SHT_ST_EMPTY
} sht_st_kind_t;

struct sht_stmt_s {
    sht_st_kind_t kind;
    int          line;
    int          col;
    sht_stmt_t   *next;
    union {
        struct { sht_stmt_t *first; } block;
        struct { sht_decl_t *first; } decl;
        struct { sht_expr_t *cond; sht_stmt_t *then_s; sht_stmt_t *else_s; } if_s;
        struct { sht_stmt_t *init; sht_expr_t *cond; sht_expr_t *post; sht_stmt_t *body; } for_s;
        struct { sht_expr_t *cond; sht_stmt_t *body; } while_s;
        struct { sht_expr_t *expr; } ret;
        struct { sht_expr_t *expr; } expr_s;
    } u;
};

typedef struct {
    const char *name;
    sht_type_t   type;
    bool        is_const;
    bool        mutated;
    int         line;
    int         col;
} sht_param_t;

typedef struct sht_func_s {
    const char      *name;
    sht_type_t        ret_type;
    sht_param_t      *params;
    size_t           param_count;
    sht_stmt_t       *body;
    int              line;
    int              col;
    struct sht_func_s *next;
} sht_func_t;

typedef struct {
    bool        has_ubo;
    bool        has_image;
    bool        has_image_b;
    bool        has_v_uv;
    bool        has_v_local_px;
    bool        has_v_screen_px;
    bool        has_out_color;
    const char *out_name;
    sht_decl_t  *globals;
    sht_func_t  *funcs;
    sht_func_t  *main_fn;
    /* Usage flags computed during semantic check */
    bool        uses_v_uv;
    bool        uses_v_local_px;
    bool        uses_v_screen_px;
    bool        uses_mod[5]; /* [1]=f32, [2]=vec2, [3]=vec3, [4]=vec4 */
    int         out_write_count;
    bool        out_read;
    bool        out_has_partial_write;
    bool        main_has_return;
    bool        out_only_final_assign;
} sht_prog_t;

/* ==================== Parser ==================== */

#define SHT_MAX_RECURSION 128

typedef struct {
    const sht_lex_t *lx;
    size_t          pos;
    sht_arena_t     *arena;
    sht_diags_t     *diags;
    int             depth;
    bool            depth_exceeded;
} sht_parser_t;

static bool sht_parser_diags_full(const sht_parser_t *p) {
    return p->diags && p->diags->count >= 128u;
}

static bool sht_parser_oom(const sht_parser_t *p) {
    return !p || !p->arena || p->arena->oom;
}

static bool sht_parser_enter(sht_parser_t *p, int line, int col) {
    if (p->depth >= SHT_MAX_RECURSION) {
        if (!p->depth_exceeded) {
            p->depth_exceeded = true;
            sht_diag_add(p->diags, p->lx->file, line, col, false, "SH004",
                     "maximum nesting/recursion depth (128) exceeded",
                     "Simplify deeply nested expressions or blocks.");
        }
        return false;
    }
    p->depth++;
    return true;
}

static void sht_parser_leave(sht_parser_t *p) {
    if (p->depth > 0) p->depth--;
}

static const sht_tok_t *sht_pk(const sht_parser_t *p, size_t off) {
    static const sht_tok_t k_eof = { SHT_TK_EOF, "", 0u, 1, 1 };
    if (!p || !p->lx || !p->lx->toks || p->lx->count == 0u) return &k_eof;
    size_t i = p->pos + off;
    if (i < p->pos || i >= p->lx->count) return &p->lx->toks[p->lx->count - 1u];
    return &p->lx->toks[i];
}

static const sht_tok_t *sht_adv(sht_parser_t *p) {
    const sht_tok_t *t = sht_pk(p, 0u);
    if (t->kind != SHT_TK_EOF) p->pos++;
    return t;
}

static bool sht_tok_is_kw(const sht_tok_t *t, const char *kw) {
    return t->kind == SHT_TK_IDENT && strlen(kw) == t->len && memcmp(t->text, kw, t->len) == 0;
}

static bool sht_match(sht_parser_t *p, sht_tk_kind_t k) {
    if (sht_pk(p, 0u)->kind == k) { sht_adv(p); return true; }
    return false;
}

static bool sht_expect(sht_parser_t *p, sht_tk_kind_t k, const char *what) {
    if (sht_pk(p, 0u)->kind == k) { sht_adv(p); return true; }
    const sht_tok_t *t = sht_pk(p, 0u);
    char msg[160];
    snprintf(msg, sizeof(msg), "expected %s before '%.*s'",
             what, (int)(t->len > 32u ? 32u : t->len), t->len ? t->text : "EOF");
    sht_diag_add(p->diags, p->lx->file, t->line, t->col, false, "SH004", msg,
             "Check syntax near this token.");
    return false;
}

static sht_expr_t *sht_parse_expr(sht_parser_t *p);
static sht_stmt_t *sht_parse_stmt(sht_parser_t *p);
static sht_stmt_t *sht_parse_block(sht_parser_t *p);

static sht_expr_t *sht_new_expr(sht_parser_t *p, sht_ex_kind_t k, int line, int col) {
    sht_expr_t *e = (sht_expr_t *)sht_arena_alloc(p->arena, sizeof(sht_expr_t));
    if (!e) return NULL;
    e->kind = k;
    e->line = line;
    e->col  = col;
    return e;
}

static sht_stmt_t *sht_new_stmt(sht_parser_t *p, sht_st_kind_t k, int line, int col) {
    sht_stmt_t *s = (sht_stmt_t *)sht_arena_alloc(p->arena, sizeof(sht_stmt_t));
    if (!s) return NULL;
    s->kind = k;
    s->line = line;
    s->col  = col;
    return s;
}

static sht_expr_t *sht_parse_primary(sht_parser_t *p) {
    const sht_tok_t *t = sht_pk(p, 0u);
    if (sht_parser_oom(p)) return NULL;
    if (!sht_parser_enter(p, t->line, t->col)) {
        sht_expr_t *dummy = sht_new_expr(p, SHT_EX_FLOAT, t->line, t->col);
        if (dummy) {
            dummy->u.lit_f.text = "0.0";
            dummy->type = SHT_TY_FLOAT;
        }
        return dummy;
    }
    if (t->kind == SHT_TK_LPAREN) {
        sht_adv(p);
        sht_expr_t *e = sht_parse_expr(p);
        sht_expect(p, SHT_TK_RPAREN, "')'");
        sht_parser_leave(p);
        return e;
    }
    if (t->kind == SHT_TK_FLOAT_LIT) {
        sht_adv(p);
        sht_expr_t *e = sht_new_expr(p, SHT_EX_FLOAT, t->line, t->col);
        if (!e) { sht_parser_leave(p); return NULL; }
        size_t flen = t->len;
        if (flen > 0u && (t->text[flen - 1u] == 'f' || t->text[flen - 1u] == 'F')) flen--;
        e->u.lit_f.text = sht_arena_strndup(p->arena, t->text, flen);
        if (!e->u.lit_f.text) { sht_parser_leave(p); return NULL; }
        e->type = SHT_TY_FLOAT;
        sht_parser_leave(p);
        return e;
    }
    if (t->kind == SHT_TK_INT_LIT) {
        sht_adv(p);
        sht_expr_t *e = sht_new_expr(p, SHT_EX_INT, t->line, t->col);
        if (!e) { sht_parser_leave(p); return NULL; }
        e->u.lit_i.text = sht_arena_strndup(p->arena, t->text, t->len);
        if (!e->u.lit_i.text) { sht_parser_leave(p); return NULL; }
        int64_t iv = sht_parse_i64_n(t->text, t->len);
        if (iv > (int64_t)0x7fffffffL) iv = (int64_t)0x7fffffffL;
        if (iv < -(int64_t)0x7fffffffL) iv = -(int64_t)0x7fffffffL;
        e->u.lit_i.val  = (long)iv;
        e->type = SHT_TY_INT;
        sht_parser_leave(p);
        return e;
    }
    if (t->kind == SHT_TK_UINT_LIT) {
        sht_adv(p);
        sht_expr_t *e = sht_new_expr(p, SHT_EX_UINT, t->line, t->col);
        if (!e) { sht_parser_leave(p); return NULL; }
        e->u.lit_u.text = sht_arena_strndup(p->arena, t->text, t->len);
        if (!e->u.lit_u.text) { sht_parser_leave(p); return NULL; }
        uint64_t uv = sht_parse_u64_n(t->text, t->len);
        if (uv > (uint64_t)0xffffffffUL) uv = (uint64_t)0xffffffffUL;
        e->u.lit_u.val  = (unsigned long)uv;
        e->type = SHT_TY_UINT;
        sht_parser_leave(p);
        return e;
    }
    if (sht_tok_is_kw(t, "true") || sht_tok_is_kw(t, "false")) {
        sht_adv(p);
        sht_expr_t *e = sht_new_expr(p, SHT_EX_BOOL, t->line, t->col);
        if (!e) { sht_parser_leave(p); return NULL; }
        e->u.lit_b.val = (t->text[0] == 't');
        e->type = SHT_TY_BOOL;
        sht_parser_leave(p);
        return e;
    }
    if (t->kind == SHT_TK_IDENT) {
        sht_adv(p);
        /* Function or type constructor call */
        if (sht_pk(p, 0u)->kind == SHT_TK_LPAREN) {
            sht_adv(p);
            sht_expr_t *args_tmp[64];
            size_t argc = 0u;
            bool too_many_reported = false;
            if (sht_pk(p, 0u)->kind != SHT_TK_RPAREN && sht_pk(p, 0u)->kind != SHT_TK_EOF) {
                for (;;) {
                    if (sht_parser_diags_full(p) || p->depth_exceeded || sht_parser_oom(p)) break;
                    size_t arg_start = p->pos;
                    sht_expr_t *arg = sht_parse_expr(p);
                    if (!arg) break;
                    if (argc < 64u) {
                        args_tmp[argc++] = arg;
                    } else if (!too_many_reported) {
                        too_many_reported = true;
                        sht_diag_add(p->diags, p->lx->file, arg->line, arg->col, false, "SH004",
                                 "too many function call arguments (maximum 64)",
                                 "Pass fewer than 64 arguments to a call or constructor.");
                    }
                    if (!sht_match(p, SHT_TK_COMMA)) break;
                    if (p->pos == arg_start) { sht_adv(p); break; }
                }
            }
            sht_expect(p, SHT_TK_RPAREN, "')'");
            sht_expr_t *e = sht_new_expr(p, SHT_EX_CALL, t->line, t->col);
            if (!e) { sht_parser_leave(p); return NULL; }
            e->u.call.name      = sht_arena_strndup(p->arena, t->text, t->len);
            if (!e->u.call.name) { sht_parser_leave(p); return NULL; }
            e->u.call.ctor_type = sht_parse_type_name(t->text, t->len);
            e->u.call.argc      = argc;
            if (argc > 0u) {
                e->u.call.args = (sht_expr_t **)sht_arena_alloc(p->arena, argc * sizeof(sht_expr_t *));
                if (!e->u.call.args) { e->u.call.argc = 0u; sht_parser_leave(p); return NULL; }
                memcpy(e->u.call.args, args_tmp, argc * sizeof(sht_expr_t *));
            }
            sht_parser_leave(p);
            return e;
        }
        sht_expr_t *e = sht_new_expr(p, SHT_EX_IDENT, t->line, t->col);
        if (!e) { sht_parser_leave(p); return NULL; }
        e->u.ident.name     = sht_arena_strndup(p->arena, t->text, t->len);
        if (!e->u.ident.name) { sht_parser_leave(p); return NULL; }
        e->u.ident.ubo_slot = -1;
        sht_parser_leave(p);
        return e;
    }
    char msg[160];
    snprintf(msg, sizeof(msg), "unexpected token '%.*s' in expression",
             (int)(t->len > 32u ? 32u : t->len), t->len ? t->text : "EOF");
    sht_diag_add(p->diags, p->lx->file, t->line, t->col, false, "SH004", msg,
             "Expected a literal, identifier, or parenthesized expression.");
    if (t->kind != SHT_TK_EOF && t->kind != SHT_TK_SEMI && t->kind != SHT_TK_RBRACE && t->kind != SHT_TK_RPAREN) sht_adv(p);
    sht_parser_leave(p);
    sht_expr_t *dummy = sht_new_expr(p, SHT_EX_FLOAT, t->line, t->col);
    if (dummy) {
        dummy->u.lit_f.text = "0.0";
        dummy->type = SHT_TY_FLOAT;
    }
    return dummy;
}

static sht_expr_t *sht_parse_postfix(sht_parser_t *p) {
    sht_expr_t *e = sht_parse_primary(p);
    if (!e || sht_parser_oom(p)) return e;
    for (;;) {
        if (sht_parser_oom(p) || p->depth_exceeded) break;
        const sht_tok_t *t = sht_pk(p, 0u);
        if (t->kind == SHT_TK_LBRACK) {
            sht_adv(p);
            sht_expr_t *ix = sht_parse_expr(p);
            sht_expect(p, SHT_TK_RBRACK, "']'");
            sht_expr_t *n = sht_new_expr(p, SHT_EX_INDEX, t->line, t->col);
            if (!n) return NULL;
            n->u.idx.base  = e;
            n->u.idx.index = ix;
            e = n;
        } else if (t->kind == SHT_TK_DOT) {
            sht_adv(p);
            const sht_tok_t *f = sht_pk(p, 0u);
            if (f->kind != SHT_TK_IDENT) {
                sht_diag_add(p->diags, p->lx->file, f->line, f->col, false, "SH004",
                         "expected swizzle or field name after '.'", "Example: `v.xy`, `c.rgb`.");
                break;
            }
            sht_adv(p);
            sht_expr_t *n = sht_new_expr(p, SHT_EX_MEMBER, t->line, t->col);
            if (!n) return NULL;
            n->u.mem.base  = e;
            n->u.mem.field = sht_arena_strndup(p->arena, f->text, f->len);
            if (!n->u.mem.field) return NULL;
            e = n;
        } else if (t->kind == SHT_TK_PLUSPLUS || t->kind == SHT_TK_MINUSMINUS) {
            sht_adv(p);
            sht_expr_t *n = sht_new_expr(p, SHT_EX_POSTFIX, t->line, t->col);
            if (!n) return NULL;
            n->u.unary.op      = t->kind;
            n->u.unary.operand = e;
            e = n;
        } else {
            break;
        }
    }
    return e;
}

static sht_expr_t *sht_parse_unary(sht_parser_t *p) {
    if (sht_parser_oom(p)) return NULL;
    const sht_tok_t *t = sht_pk(p, 0u);
    if (t->kind == SHT_TK_PLUS || t->kind == SHT_TK_MINUS || t->kind == SHT_TK_BANG ||
        t->kind == SHT_TK_TILDE || t->kind == SHT_TK_PLUSPLUS || t->kind == SHT_TK_MINUSMINUS) {
        if (!sht_parser_enter(p, t->line, t->col)) {
            sht_expr_t *dummy = sht_new_expr(p, SHT_EX_FLOAT, t->line, t->col);
            if (dummy) {
                dummy->u.lit_f.text = "0.0";
                dummy->type = SHT_TY_FLOAT;
            }
            return dummy;
        }
        sht_adv(p);
        sht_expr_t *op = sht_parse_unary(p);
        sht_expr_t *n = sht_new_expr(p, SHT_EX_UNARY, t->line, t->col);
        sht_parser_leave(p);
        if (!n) return NULL;
        n->u.unary.op      = t->kind;
        n->u.unary.operand = op;
        return n;
    }
    return sht_parse_postfix(p);
}

static int sht_bin_prec(sht_tk_kind_t k) {
    switch (k) {
        case SHT_TK_STAR: case SHT_TK_SLASH: case SHT_TK_PERCENT: return 10;
        case SHT_TK_PLUS: case SHT_TK_MINUS:                  return 9;
        case SHT_TK_SHL:  case SHT_TK_SHR:                    return 8;
        case SHT_TK_LT:   case SHT_TK_LE: case SHT_TK_GT: case SHT_TK_GE: return 7;
        case SHT_TK_EQEQ: case SHT_TK_NEQ:                    return 6;
        case SHT_TK_AMP:                                  return 5;
        case SHT_TK_CARET:                                return 4;
        case SHT_TK_PIPE:                                 return 3;
        case SHT_TK_ANDAND:                               return 2;
        case SHT_TK_OROR:                                 return 1;
        default:                                      return 0;
    }
}

static sht_expr_t *sht_parse_bin(sht_parser_t *p, int min_prec) {
    sht_expr_t *lhs = sht_parse_unary(p);
    if (!lhs || sht_parser_oom(p)) return lhs;
    for (;;) {
        if (sht_parser_oom(p) || p->depth_exceeded) break;
        const sht_tok_t *t = sht_pk(p, 0u);
        int prec = sht_bin_prec(t->kind);
        if (prec < min_prec) break;
        sht_adv(p);
        sht_expr_t *rhs = sht_parse_bin(p, prec + 1);
        sht_expr_t *n = sht_new_expr(p, SHT_EX_BINARY, t->line, t->col);
        if (!n) return NULL;
        n->u.binary.op  = t->kind;
        n->u.binary.lhs = lhs;
        n->u.binary.rhs = rhs;
        lhs = n;
    }
    return lhs;
}

static sht_expr_t *sht_parse_ternary(sht_parser_t *p) {
    if (sht_parser_oom(p)) return NULL;
    sht_expr_t *cond = sht_parse_bin(p, 1);
    if (cond && !sht_parser_oom(p) && !p->depth_exceeded && sht_pk(p, 0u)->kind == SHT_TK_QUEST) {
        const sht_tok_t *qt = sht_adv(p);
        if (!sht_parser_enter(p, qt->line, qt->col)) {
            return cond;
        }
        sht_expr_t *tb = sht_parse_expr(p);
        if (!p->depth_exceeded && !sht_parser_oom(p)) {
            sht_expect(p, SHT_TK_COLON, "':'");
        }
        sht_expr_t *fb = (!p->depth_exceeded && !sht_parser_oom(p)) ? sht_parse_ternary(p) : NULL;
        sht_expr_t *n = sht_new_expr(p, SHT_EX_TERNARY, qt->line, qt->col);
        sht_parser_leave(p);
        if (!n) return NULL;
        n->u.tern.cond = cond;
        n->u.tern.t_br = tb;
        n->u.tern.f_br = fb;
        return n;
    }
    return cond;
}

static bool sht_is_assign_op(sht_tk_kind_t k) {
    return k == SHT_TK_EQ || k == SHT_TK_PLUSEQ || k == SHT_TK_MINUSEQ || k == SHT_TK_STAREQ ||
           k == SHT_TK_SLASHEQ || k == SHT_TK_PERCENTEQ || k == SHT_TK_AMPEQ || k == SHT_TK_PIPEEQ || k == SHT_TK_CARETEQ;
}

static sht_expr_t *sht_parse_expr(sht_parser_t *p) {
    const sht_tok_t *t = sht_pk(p, 0u);
    if (sht_parser_oom(p)) return NULL;
    if (!sht_parser_enter(p, t->line, t->col)) {
        sht_expr_t *dummy = sht_new_expr(p, SHT_EX_FLOAT, t->line, t->col);
        if (dummy) {
            dummy->u.lit_f.text = "0.0";
            dummy->type = SHT_TY_FLOAT;
        }
        return dummy;
    }
    sht_expr_t *lhs = sht_parse_ternary(p);
    if (lhs && !sht_parser_oom(p) && !p->depth_exceeded && sht_is_assign_op(sht_pk(p, 0u)->kind)) {
        const sht_tok_t *op = sht_adv(p);
        sht_expr_t *rhs = sht_parse_expr(p);
        sht_expr_t *n = sht_new_expr(p, SHT_EX_ASSIGN, op->line, op->col);
        sht_parser_leave(p);
        if (!n) return NULL;
        n->u.binary.op  = op->kind;
        n->u.binary.lhs = lhs;
        n->u.binary.rhs = rhs;
        return n;
    }
    sht_parser_leave(p);
    return lhs;
}

static bool sht_looks_like_var_decl(const sht_parser_t *p) {
    size_t off = 0u;
    if (sht_tok_is_kw(sht_pk(p, off), "const")) off++;
    const sht_tok_t *ty = sht_pk(p, off);
    if (ty->kind != SHT_TK_IDENT) return false;
    sht_type_t dt = sht_parse_type_name(ty->text, ty->len);
    if (dt == SHT_TY_ERR || dt == SHT_TY_VOID) return false;
    return sht_pk(p, off + 1u)->kind == SHT_TK_IDENT;
}

static sht_decl_t *sht_parse_decl_list(sht_parser_t *p, bool consume_semi) {
    bool is_const = false;
    if (sht_tok_is_kw(sht_pk(p, 0u), "const")) { is_const = true; sht_adv(p); }
    const sht_tok_t *ty_t = sht_adv(p);
    sht_type_t ty = sht_parse_type_name(ty_t->text, ty_t->len);
    sht_decl_t *head = NULL, *tail = NULL;
    for (;;) {
        if (sht_parser_oom(p) || p->depth_exceeded) break;
        const sht_tok_t *nm = sht_pk(p, 0u);
        if (nm->kind != SHT_TK_IDENT) {
            sht_diag_add(p->diags, p->lx->file, nm->line, nm->col, false, "SH004",
                     "expected variable name in declaration", "");
            break;
        }
        sht_adv(p);
        sht_decl_t *d = (sht_decl_t *)sht_arena_alloc(p->arena, sizeof(sht_decl_t));
        if (!d) break;
        d->name     = sht_arena_strndup(p->arena, nm->text, nm->len);
        if (!d->name) break;
        d->type     = ty;
        d->is_const = is_const;
        d->line     = nm->line;
        d->col      = nm->col;
        if (sht_match(p, SHT_TK_EQ)) {
            d->init = sht_parse_expr(p);
        } else if (is_const) {
            char msg[160];
            snprintf(msg, sizeof(msg), "`const` declaration `%s` must have an initializer", d->name);
            sht_diag_add(p->diags, p->lx->file, d->line, d->col, false, "SH004", msg,
                         "Initialize every `const` variable at declaration (e.g. `const float k = 1.0;`).");
        }
        if (!head) head = tail = d;
        else { tail->next = d; tail = d; }
        if (!sht_match(p, SHT_TK_COMMA)) break;
    }
    if (consume_semi && !sht_parser_oom(p) && !p->depth_exceeded) sht_expect(p, SHT_TK_SEMI, "';'");
    return head;
}

static sht_stmt_t *sht_parse_block(sht_parser_t *p) {
    const sht_tok_t *lb = sht_pk(p, 0u);
    if (sht_parser_oom(p)) return NULL;
    if (!sht_parser_enter(p, lb->line, lb->col)) {
        return sht_new_stmt(p, SHT_ST_BLOCK, lb->line, lb->col);
    }
    sht_expect(p, SHT_TK_LBRACE, "'{'");
    sht_stmt_t *b = sht_new_stmt(p, SHT_ST_BLOCK, lb->line, lb->col);
    if (!b) { sht_parser_leave(p); return NULL; }
    sht_stmt_t *head = NULL, *tail = NULL;
    while (sht_pk(p, 0u)->kind != SHT_TK_RBRACE && sht_pk(p, 0u)->kind != SHT_TK_EOF) {
        if (sht_parser_diags_full(p) || p->depth_exceeded || sht_parser_oom(p)) break;
        size_t start_pos = p->pos;
        sht_stmt_t *s = sht_parse_stmt(p);
        if (p->pos == start_pos) {
            sht_adv(p);
        }
        if (!s) break;
        if (!head) head = tail = s;
        else { tail->next = s; tail = s; }
    }
    if (!sht_parser_diags_full(p) && !p->depth_exceeded && !sht_parser_oom(p)) {
        sht_expect(p, SHT_TK_RBRACE, "'}'");
    }
    b->u.block.first = head;
    sht_parser_leave(p);
    return b;
}

static sht_stmt_t *sht_parse_stmt(sht_parser_t *p) {
    const sht_tok_t *t = sht_pk(p, 0u);
    if (sht_parser_oom(p)) return NULL;
    if (t->kind == SHT_TK_LBRACE) return sht_parse_block(p);
    if (!sht_parser_enter(p, t->line, t->col)) {
        return sht_new_stmt(p, SHT_ST_EMPTY, t->line, t->col);
    }
    if (t->kind == SHT_TK_SEMI) { sht_adv(p); sht_parser_leave(p); return sht_new_stmt(p, SHT_ST_EMPTY, t->line, t->col); }
    if (sht_tok_is_kw(t, "if")) {
        sht_adv(p);
        sht_expect(p, SHT_TK_LPAREN, "'('");
        sht_expr_t *cond = sht_parse_expr(p);
        sht_expect(p, SHT_TK_RPAREN, "')'");
        sht_stmt_t *ts = sht_parse_stmt(p);
        sht_stmt_t *es = NULL;
        if (sht_tok_is_kw(sht_pk(p, 0u), "else")) { sht_adv(p); es = sht_parse_stmt(p); }
        sht_stmt_t *s = sht_new_stmt(p, SHT_ST_IF, t->line, t->col);
        sht_parser_leave(p);
        if (!s) return NULL;
        s->u.if_s.cond = cond; s->u.if_s.then_s = ts; s->u.if_s.else_s = es;
        return s;
    }
    if (sht_tok_is_kw(t, "for")) {
        sht_adv(p);
        sht_expect(p, SHT_TK_LPAREN, "'('");
        sht_stmt_t *init = NULL;
        if (sht_pk(p, 0u)->kind != SHT_TK_SEMI) {
            if (sht_looks_like_var_decl(p)) {
                init = sht_new_stmt(p, SHT_ST_DECL, sht_pk(p, 0u)->line, sht_pk(p, 0u)->col);
                if (init) init->u.decl.first = sht_parse_decl_list(p, true);
            } else {
                init = sht_new_stmt(p, SHT_ST_EXPR, sht_pk(p, 0u)->line, sht_pk(p, 0u)->col);
                if (init) init->u.expr_s.expr = sht_parse_expr(p);
                sht_expect(p, SHT_TK_SEMI, "';'");
            }
        } else {
            sht_adv(p);
        }
        sht_expr_t *cond = (sht_pk(p, 0u)->kind != SHT_TK_SEMI) ? sht_parse_expr(p) : NULL;
        sht_expect(p, SHT_TK_SEMI, "';'");
        sht_expr_t *post = (sht_pk(p, 0u)->kind != SHT_TK_RPAREN) ? sht_parse_expr(p) : NULL;
        sht_expect(p, SHT_TK_RPAREN, "')'");
        sht_stmt_t *body = sht_parse_stmt(p);
        sht_stmt_t *s = sht_new_stmt(p, SHT_ST_FOR, t->line, t->col);
        sht_parser_leave(p);
        if (!s) return NULL;
        s->u.for_s.init = init; s->u.for_s.cond = cond; s->u.for_s.post = post; s->u.for_s.body = body;
        return s;
    }
    if (sht_tok_is_kw(t, "while")) {
        sht_adv(p);
        sht_expect(p, SHT_TK_LPAREN, "'('");
        sht_expr_t *cond = sht_parse_expr(p);
        sht_expect(p, SHT_TK_RPAREN, "')'");
        sht_stmt_t *body = sht_parse_stmt(p);
        sht_stmt_t *s = sht_new_stmt(p, SHT_ST_WHILE, t->line, t->col);
        sht_parser_leave(p);
        if (!s) return NULL;
        s->u.while_s.cond = cond; s->u.while_s.body = body;
        return s;
    }
    if (sht_tok_is_kw(t, "return")) {
        sht_adv(p);
        sht_expr_t *e = (sht_pk(p, 0u)->kind != SHT_TK_SEMI) ? sht_parse_expr(p) : NULL;
        sht_expect(p, SHT_TK_SEMI, "';'");
        sht_stmt_t *s = sht_new_stmt(p, SHT_ST_RETURN, t->line, t->col);
        sht_parser_leave(p);
        if (!s) return NULL;
        s->u.ret.expr = e;
        return s;
    }
    if (sht_tok_is_kw(t, "discard")) {
        sht_adv(p); sht_expect(p, SHT_TK_SEMI, "';'");
        sht_parser_leave(p);
        return sht_new_stmt(p, SHT_ST_DISCARD, t->line, t->col);
    }
    if (sht_tok_is_kw(t, "break")) {
        sht_adv(p); sht_expect(p, SHT_TK_SEMI, "';'");
        sht_parser_leave(p);
        return sht_new_stmt(p, SHT_ST_BREAK, t->line, t->col);
    }
    if (sht_tok_is_kw(t, "continue")) {
        sht_adv(p); sht_expect(p, SHT_TK_SEMI, "';'");
        sht_parser_leave(p);
        return sht_new_stmt(p, SHT_ST_CONTINUE, t->line, t->col);
    }
    if (sht_looks_like_var_decl(p)) {
        sht_stmt_t *s = sht_new_stmt(p, SHT_ST_DECL, t->line, t->col);
        if (!s) { sht_parser_leave(p); return NULL; }
        s->u.decl.first = sht_parse_decl_list(p, true);
        sht_parser_leave(p);
        return s;
    }
    sht_expr_t *e = sht_parse_expr(p);
    if (!p->depth_exceeded && !sht_parser_oom(p)) {
        sht_expect(p, SHT_TK_SEMI, "';'");
    }
    sht_stmt_t *s = sht_new_stmt(p, SHT_ST_EXPR, t->line, t->col);
    sht_parser_leave(p);
    if (!s) return NULL;
    s->u.expr_s.expr = e;
    return s;
}

static bool sht_parse_layout_decl(sht_parser_t *p, sht_prog_t *prog) {
    const sht_tok_t *lt = sht_adv(p); /* 'layout' */
    sht_expect(p, SHT_TK_LPAREN, "'('");
    bool has_std140 = false;
    int set_val = -1, bind_val = -1, loc_val = -1;
    while (sht_pk(p, 0u)->kind != SHT_TK_RPAREN && sht_pk(p, 0u)->kind != SHT_TK_EOF) {
        const sht_tok_t *k = sht_pk(p, 0u);
        if (sht_tok_is_kw(k, "std140")) { has_std140 = true; sht_adv(p); }
        else if (sht_tok_is_kw(k, "set")) {
            sht_adv(p); sht_expect(p, SHT_TK_EQ, "'='");
            if (sht_pk(p, 0u)->kind == SHT_TK_INT_LIT) {
                const sht_tok_t *nt = sht_adv(p);
                int64_t v = sht_parse_i64_n(nt->text, nt->len);
                set_val = (v >= 0 && v <= 0x7fffffff) ? (int)v : -1;
            }
        } else if (sht_tok_is_kw(k, "binding")) {
            sht_adv(p); sht_expect(p, SHT_TK_EQ, "'='");
            if (sht_pk(p, 0u)->kind == SHT_TK_INT_LIT) {
                const sht_tok_t *nt = sht_adv(p);
                int64_t v = sht_parse_i64_n(nt->text, nt->len);
                bind_val = (v >= 0 && v <= 0x7fffffff) ? (int)v : -1;
            }
        } else if (sht_tok_is_kw(k, "location")) {
            sht_adv(p); sht_expect(p, SHT_TK_EQ, "'='");
            if (sht_pk(p, 0u)->kind == SHT_TK_INT_LIT) {
                const sht_tok_t *nt = sht_adv(p);
                int64_t v = sht_parse_i64_n(nt->text, nt->len);
                loc_val = (v >= 0 && v <= 0x7fffffff) ? (int)v : -1;
            }
        } else {
            char msg[160];
            snprintf(msg, sizeof(msg), "unsupported layout qualifier '%.*s'",
                     (int)(k->len > 32u ? 32u : k->len), k->text);
            sht_diag_add(p->diags, p->lx->file, k->line, k->col, false, "SH002", msg,
                     "IG_SHADER_CANVAS supports `layout(std140, set = 0, binding = 0)` for the UBO and `layout(location = 0..2)` for stage I/O.");
            sht_adv(p);
            if (sht_match(p, SHT_TK_EQ) && sht_pk(p, 0u)->kind != SHT_TK_COMMA && sht_pk(p, 0u)->kind != SHT_TK_RPAREN) sht_adv(p);
        }
        if (!sht_match(p, SHT_TK_COMMA)) break;
    }
    sht_expect(p, SHT_TK_RPAREN, "')'");

    if (sht_tok_is_kw(sht_pk(p, 0u), "uniform")) {
        sht_adv(p);
        if (sht_tok_is_kw(sht_pk(p, 0u), "sampler2D")) {
            sht_adv(p);
            const sht_tok_t *nm = sht_adv(p);
            sht_expect(p, SHT_TK_SEMI, "';'");
            if (!has_std140 && set_val == 0 && bind_val == 1 && sht_tok_is_kw(nm, "u_image")) {
                if (prog->has_image) {
                    sht_diag_add(p->diags, p->lx->file, lt->line, lt->col, false, "SH003",
                             "duplicate `u_image` sampler declaration",
                             "Declare `layout(set = 0, binding = 1) uniform sampler2D u_image;` at most once.");
                }
                prog->has_image = true;
            } else if (!has_std140 && set_val == 0 && bind_val == 2 && sht_tok_is_kw(nm, "u_image_b")) {
                if (prog->has_image_b) {
                    sht_diag_add(p->diags, p->lx->file, lt->line, lt->col, false, "SH003",
                             "duplicate `u_image_b` sampler declaration",
                             "Declare `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` at most once.");
                }
                prog->has_image_b = true;
            } else {
                sht_diag_add(p->diags, p->lx->file, lt->line, lt->col, false, "SH003",
                         "image sampler must be `layout(set = 0, binding = 1) uniform sampler2D u_image;` or `layout(set = 0, binding = 2) uniform sampler2D u_image_b;`",
                         "Bind textures with `ig_shader_canvas_set_image()` (`u_image`) and `ig_shader_canvas_set_image_b()` (`u_image_b`).");
            }
            return true;
        }
        if (!has_std140 || set_val != 0 || bind_val != 0) {
            sht_diag_add(p->diags, p->lx->file, lt->line, lt->col, false, "SH003",
                     "uniform block must use `layout(std140, set = 0, binding = 0)`",
                     "Use Igni's standard 512-byte UBO contract (run `igni shader init` to see the exact template).");
        }
        if (sht_pk(p, 0u)->kind == SHT_TK_IDENT) sht_adv(p); /* IgShaderUbo */
        sht_expect(p, SHT_TK_LBRACE, "'{'");
        static const char *const k_ubo_fields[9] = {
            "u_rect_px", "u_clip_rect", "u_clip_radii", "u_radii",
            "u_time_dpi", "u_flags", "u_theme_bg", "u_theme_accent", "u_params"
        };
        int fidx = 0;
        while (sht_pk(p, 0u)->kind != SHT_TK_RBRACE && sht_pk(p, 0u)->kind != SHT_TK_EOF) {
            const sht_tok_t *ft = sht_pk(p, 0u);
            if (!sht_tok_is_kw(ft, "vec4")) {
                sht_diag_add(p->diags, p->lx->file, ft->line, ft->col, false, "SH003",
                         "all IgShaderUbo fields must be `vec4` (std140 512-byte ABI)",
                         "Use `vec4 u_rect_px; ... vec4 u_params[24];`.");
            }
            sht_adv(p);
            const sht_tok_t *fn = sht_pk(p, 0u);
            if (fn->kind == SHT_TK_IDENT) {
                if (fidx < 9 && !sht_tok_is_kw(fn, k_ubo_fields[fidx])) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "expected UBO field `%s` at slot %d (found `%.*s`)",
                             k_ubo_fields[fidx], fidx, (int)(fn->len > 32u ? 32u : fn->len), fn->text);
                    sht_diag_add(p->diags, p->lx->file, fn->line, fn->col, false, "SH003", msg,
                             "Do not reorder or rename the 9 IgShaderUbo members; pass custom floats in `u_params[0..23]`.");
                }
                sht_adv(p);
            }
            if (sht_match(p, SHT_TK_LBRACK)) {
                const sht_tok_t *cnt = sht_pk(p, 0u);
                if (cnt->kind != SHT_TK_INT_LIT || sht_parse_i64_n(cnt->text, cnt->len) != 24) {
                    sht_diag_add(p->diags, p->lx->file, cnt->line, cnt->col, false, "SH003",
                             "`u_params` array length must be 24 (96 custom floats)",
                             "Declare `vec4 u_params[24];`.");
                }
                if (sht_pk(p, 0u)->kind != SHT_TK_RBRACK) sht_adv(p);
                sht_expect(p, SHT_TK_RBRACK, "']'");
            }
            sht_expect(p, SHT_TK_SEMI, "';'");
            fidx++;
        }
        sht_expect(p, SHT_TK_RBRACE, "'}'");
        if (sht_pk(p, 0u)->kind == SHT_TK_IDENT) {
            const sht_tok_t *inst = sht_adv(p);
            sht_diag_add(p->diags, p->lx->file, inst->line, inst->col, false, "SH003",
                     "unnamed uniform block required (remove instance name after `}`)",
                     "End the UBO with `};` and reference fields directly (`u_rect_px`, `u_params[0]`).");
        }
        sht_expect(p, SHT_TK_SEMI, "';'");
        if (fidx != 9) {
            sht_diag_add(p->diags, p->lx->file, lt->line, lt->col, false, "SH003",
                     "IgShaderUbo must contain all 9 standard fields (`u_rect_px`..`u_params[24]`)",
                     "Run `igni shader init` to see the exact 512-byte IgShaderUbo declaration.");
        }
        prog->has_ubo = true;
        return true;
    }

    if (sht_tok_is_kw(sht_pk(p, 0u), "in")) {
        sht_adv(p);
        const sht_tok_t *ty = sht_adv(p);
        const sht_tok_t *nm = sht_adv(p);
        sht_expect(p, SHT_TK_SEMI, "';'");
        if (!sht_tok_is_kw(ty, "vec2")) {
            sht_diag_add(p->diags, p->lx->file, ty->line, ty->col, false, "SH003",
                     "stage inputs must have type `vec2`", "Use `vec2 v_uv`, `vec2 v_local_px`, `vec2 v_screen_px`.");
        }
        if (loc_val == 0 && sht_tok_is_kw(nm, "v_uv"))             prog->has_v_uv = true;
        else if (loc_val == 1 && sht_tok_is_kw(nm, "v_local_px"))  prog->has_v_local_px = true;
        else if (loc_val == 2 && sht_tok_is_kw(nm, "v_screen_px")) prog->has_v_screen_px = true;
        else {
            char msg[160];
            snprintf(msg, sizeof(msg), "invalid stage input `location = %d` name `%.*s`",
                     loc_val, (int)(nm->len > 32u ? 32u : nm->len), nm->text);
            sht_diag_add(p->diags, p->lx->file, nm->line, nm->col, false, "SH003", msg,
                     "Valid inputs: location 0 = `v_uv`, location 1 = `v_local_px`, location 2 = `v_screen_px`.");
        }
        return true;
    }

    if (sht_tok_is_kw(sht_pk(p, 0u), "out")) {
        sht_adv(p);
        const sht_tok_t *ty = sht_adv(p);
        const sht_tok_t *nm = sht_adv(p);
        sht_expect(p, SHT_TK_SEMI, "';'");
        if (loc_val != 0 || !sht_tok_is_kw(ty, "vec4") || nm->kind != SHT_TK_IDENT) {
            sht_diag_add(p->diags, p->lx->file, ty->line, ty->col, false, "SH003",
                     "fragment output must be `layout(location = 0) out vec4 <name>;`",
                     "Example: `layout(location = 0) out vec4 out_color;`.");
        } else {
            prog->has_out_color = true;
            prog->out_name      = sht_arena_strndup(p->arena, nm->text, nm->len);
        }
        return true;
    }

    sht_diag_add(p->diags, p->lx->file, sht_pk(p, 0u)->line, sht_pk(p, 0u)->col, false, "SH003",
             "expected `uniform`, `in`, or `out` after `layout(...)`", "");
    return false;
}

static bool sht_parse_program(sht_parser_t *p, sht_prog_t *prog) {
    memset(prog, 0, sizeof(*prog));
    sht_decl_t *g_tail = NULL;
    sht_func_t *f_tail = NULL;

    while (sht_pk(p, 0u)->kind != SHT_TK_EOF) {
        if (sht_parser_diags_full(p) || p->depth_exceeded || sht_parser_oom(p)) break;
        size_t top_start = p->pos;
        const sht_tok_t *t = sht_pk(p, 0u);
        if (sht_tok_is_kw(t, "layout")) {
            sht_parse_layout_decl(p, prog);
            if (p->pos == top_start) sht_adv(p);
            continue;
        }
        if (sht_tok_is_kw(t, "precision")) {
            /* Tolerate `precision highp float;` if someone writes it */
            while (sht_pk(p, 0u)->kind != SHT_TK_SEMI && sht_pk(p, 0u)->kind != SHT_TK_EOF) sht_adv(p);
            sht_match(p, SHT_TK_SEMI);
            continue;
        }
        if (sht_tok_is_kw(t, "const")) {
            sht_decl_t *dl = sht_parse_decl_list(p, true);
            if (dl) {
                if (!prog->globals) prog->globals = dl;
                else g_tail->next = dl;
                g_tail = dl;
                while (g_tail->next) g_tail = g_tail->next;
            }
            if (p->pos == top_start) sht_adv(p);
            continue;
        }
        if (sht_tok_is_kw(t, "uniform") || sht_tok_is_kw(t, "in") || sht_tok_is_kw(t, "out")) {
            sht_diag_add(p->diags, p->lx->file, t->line, t->col, false, "SH003",
                     "bare `uniform`/`in`/`out` without `layout(...)` is not allowed in Vulkan GLSL 450",
                     "Use explicit `layout(std140, set = 0, binding = 0)` / `layout(location = N)`.");
            while (sht_pk(p, 0u)->kind != SHT_TK_SEMI && sht_pk(p, 0u)->kind != SHT_TK_EOF) sht_adv(p);
            sht_match(p, SHT_TK_SEMI);
            continue;
        }
        /* Function definition */
        sht_type_t rt = sht_parse_type_name(t->text, t->len);
        if (t->kind == SHT_TK_IDENT && rt != SHT_TY_ERR && sht_pk(p, 1u)->kind == SHT_TK_IDENT && sht_pk(p, 2u)->kind == SHT_TK_LPAREN) {
            sht_adv(p);
            const sht_tok_t *fn_nm = sht_adv(p);
            sht_adv(p); /* '(' */
            sht_param_t ptmp[32];
            size_t pc = 0u;
            bool too_many_params = false;
            if (sht_pk(p, 0u)->kind != SHT_TK_RPAREN && sht_pk(p, 0u)->kind != SHT_TK_EOF) {
                for (;;) {
                    if (sht_parser_diags_full(p) || p->depth_exceeded || sht_parser_oom(p)) break;
                    bool param_const = false;
                    for (;;) {
                        const sht_tok_t *q = sht_pk(p, 0u);
                        if (sht_tok_is_kw(q, "const")) { param_const = true; sht_adv(p); }
                        else if (sht_tok_is_kw(q, "in")) { sht_adv(p); }
                        else if (sht_tok_is_kw(q, "out") || sht_tok_is_kw(q, "inout")) {
                            const sht_tok_t *qt = sht_adv(p);
                            sht_diag_add(p->diags, p->lx->file, qt->line, qt->col, false, "SH002",
                                     "`out`/`inout` function parameters are not part of the portable Igni shader subset",
                                     "Return a `float`/`vec2`/`vec3`/`vec4` value from the helper function instead.");
                        } else {
                            break;
                        }
                    }
                    const sht_tok_t *pt = sht_pk(p, 0u);
                    sht_type_t pty = sht_parse_type_name(pt->text, pt->len);
                    if (pty == SHT_TY_ERR || pty == SHT_TY_VOID) {
                        if (pty == SHT_TY_VOID && pc == 0u && sht_pk(p, 1u)->kind == SHT_TK_RPAREN) { sht_adv(p); break; }
                        sht_diag_add(p->diags, p->lx->file, pt->line, pt->col, false, "SH004",
                                 "expected parameter type", "");
                        while (sht_pk(p, 0u)->kind != SHT_TK_RPAREN && sht_pk(p, 0u)->kind != SHT_TK_LBRACE &&
                               sht_pk(p, 0u)->kind != SHT_TK_SEMI && sht_pk(p, 0u)->kind != SHT_TK_EOF) sht_adv(p);
                        break;
                    }
                    sht_adv(p);
                    const sht_tok_t *pn = sht_pk(p, 0u);
                    if (pn->kind != SHT_TK_IDENT) {
                        sht_diag_add(p->diags, p->lx->file, pn->line, pn->col, false, "SH004",
                                 "expected parameter name", "");
                        while (sht_pk(p, 0u)->kind != SHT_TK_RPAREN && sht_pk(p, 0u)->kind != SHT_TK_LBRACE &&
                               sht_pk(p, 0u)->kind != SHT_TK_SEMI && sht_pk(p, 0u)->kind != SHT_TK_EOF) sht_adv(p);
                        break;
                    }
                    sht_adv(p);
                    if (pc < 32u) {
                        ptmp[pc].name     = sht_arena_strndup(p->arena, pn->text, pn->len);
                        if (!ptmp[pc].name) break;
                        ptmp[pc].type     = pty;
                        ptmp[pc].is_const = param_const;
                        ptmp[pc].mutated  = false;
                        ptmp[pc].line     = pn->line;
                        ptmp[pc].col      = pn->col;
                        pc++;
                    } else if (!too_many_params) {
                        too_many_params = true;
                        sht_diag_add(p->diags, p->lx->file, pn->line, pn->col, false, "SH004",
                                 "too many function parameters (maximum 32)",
                                 "Pass fewer than 32 parameters to a helper function.");
                    }
                    if (!sht_match(p, SHT_TK_COMMA)) break;
                }
            }
            if (sht_parser_oom(p)) break;
            sht_expect(p, SHT_TK_RPAREN, "')'");
            sht_func_t *fn = (sht_func_t *)sht_arena_alloc(p->arena, sizeof(sht_func_t));
            if (!fn) break;
            fn->name        = sht_arena_strndup(p->arena, fn_nm->text, fn_nm->len);
            if (!fn->name) break;
            fn->ret_type    = rt;
            fn->param_count = pc;
            fn->line        = fn_nm->line;
            fn->col         = fn_nm->col;
            if (pc > 0u) {
                fn->params = (sht_param_t *)sht_arena_alloc(p->arena, pc * sizeof(sht_param_t));
                if (!fn->params) break;
                memcpy(fn->params, ptmp, pc * sizeof(sht_param_t));
            }
            if (sht_match(p, SHT_TK_SEMI)) continue; /* forward declaration */
            fn->body = sht_parse_block(p);
            if (strcmp(fn->name, "main") == 0) {
                if (rt != SHT_TY_VOID || pc != 0u) {
                    sht_diag_add(p->diags, p->lx->file, fn->line, fn->col, false, "SH010",
                             "`main` must have signature `void main()`", "");
                }
                prog->main_fn = fn;
            }
            if (!prog->funcs) prog->funcs = f_tail = fn;
            else { f_tail->next = fn; f_tail = fn; }
            if (p->pos == top_start) sht_adv(p);
            continue;
        }
        char msg[160];
        snprintf(msg, sizeof(msg), "unexpected top-level token '%.*s'",
                 (int)(t->len > 32u ? 32u : t->len), t->text);
        sht_diag_add(p->diags, p->lx->file, t->line, t->col, false, "SH004", msg,
                 "Top-level items must be `layout(...)` declarations, `const` globals, or helper functions.");
        sht_adv(p);
    }

    if (sht_parser_oom(p)) {
        sht_diag_add(p->diags, p->lx->file, 1, 1, false, "SH000",
                 "out of memory while parsing shader",
                 "Reduce shader complexity or free memory.");
        return false;
    }

    if (!prog->has_ubo) {
        sht_diag_add(p->diags, p->lx->file, 1, 1, false, "SH003",
                 "missing `layout(std140, set = 0, binding = 0) uniform IgShaderUbo { ... };`",
                 "Run `igni shader init <file.frag>` to scaffold the exact Igni UBO header.");
    }
    if (!prog->has_out_color) {
        sht_diag_add(p->diags, p->lx->file, 1, 1, false, "SH003",
                 "missing `layout(location = 0) out vec4 out_color;`",
                 "Declare `layout(location = 0) out vec4 out_color;` at top level.");
    }
    if (!prog->main_fn) {
        sht_diag_add(p->diags, p->lx->file, 1, 1, false, "SH010",
                 "missing `void main()` fragment entrypoint",
                 "Define `void main() { ... out_color = vec4(...); }`.");
    }
    return p->diags->errors == 0u;
}

/* ==================== Semantic / Type / Mutability / Uniformity Checker ==================== */

typedef struct {
    const char *name;
    sht_type_t   type;
    bool        is_const;
    bool        is_ubo;
    int         ubo_slot;   /* 0..7 for standard vec4s, 8 for u_params[] */
    bool        is_varying;
    bool        is_out;
    bool        is_uniform;
    sht_param_t *param_ptr;
    sht_decl_t  *decl_ptr;
} sht_sym_t;

typedef struct {
    sht_sym_t    syms[512];
    size_t      count;
    size_t      scope_marks[64];
    size_t      depth;
    size_t      overflow_depth;
    sht_prog_t  *prog;
    sht_func_t  *cur_fn;
    const char *file;
    sht_diags_t *diags;
    int         non_uniform_branch_depth;
    int         rec_depth;
    bool        depth_exceeded;
} sht_sema_t;

static void sht_sema_push_scope(sht_sema_t *s) {
    if (s->depth < 64u) s->scope_marks[s->depth++] = s->count;
    else s->overflow_depth++;
}
static void sht_sema_pop_scope(sht_sema_t *s) {
    if (s->overflow_depth > 0u) s->overflow_depth--;
    else if (s->depth > 0u) s->count = s->scope_marks[--s->depth];
}
static bool sht_sema_enter(sht_sema_t *s, int line, int col) {
    if (s->rec_depth >= SHT_MAX_RECURSION) {
        if (!s->depth_exceeded) {
            s->depth_exceeded = true;
            sht_diag_add(s->diags, s->file, line, col, false, "SH004",
                     "maximum semantic recursion depth (128) exceeded",
                     "Simplify deeply nested expressions or blocks.");
        }
        return false;
    }
    s->rec_depth++;
    return true;
}
static void sht_sema_leave(sht_sema_t *s) {
    if (s->rec_depth > 0) s->rec_depth--;
}
static void sht_sema_add(sht_sema_t *s, sht_sym_t sym) {
    if (s->count < 512u) s->syms[s->count++] = sym;
}
static sht_sym_t *sht_sema_find(sht_sema_t *s, const char *name) {
    for (size_t i = s->count; i > 0u; i--) {
        if (strcmp(s->syms[i - 1u].name, name) == 0) return &s->syms[i - 1u];
    }
    return NULL;
}

/* Tiny Levenshtein distance for "did you mean?" hints */
static int sht_edit_dist(const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b);
    if (la > 48u || lb > 48u) return 99;
    int dp[50][50];
    for (size_t i = 0u; i <= la; i++) dp[i][0] = (int)i;
    for (size_t j = 0u; j <= lb; j++) dp[0][j] = (int)j;
    for (size_t i = 1u; i <= la; i++) {
        for (size_t j = 1u; j <= lb; j++) {
            int cost = (tolower((unsigned char)a[i - 1u]) == tolower((unsigned char)b[j - 1u])) ? 0 : 1;
            int d1 = dp[i - 1u][j] + 1;
            int d2 = dp[i][j - 1u] + 1;
            int d3 = dp[i - 1u][j - 1u] + cost;
            int m  = d1 < d2 ? d1 : d2;
            dp[i][j] = m < d3 ? m : d3;
        }
    }
    return dp[la][lb];
}

static void sht_suggest_ident_hint(const sht_sema_t *s, const char *name, char *out, size_t cap) {
    if (strcmp(name, "u_res") == 0 || strcmp(name, "iResolution") == 0 || strcmp(name, "u_resolution") == 0) {
        snprintf(out, cap, "Igni exposes canvas physical size as `u_rect_px.zw` (and DPI scale as `u_time_dpi.z`).");
        return;
    }
    if (strcmp(name, "u_time") == 0 || strcmp(name, "iTime") == 0) {
        snprintf(out, cap, "Igni exposes elapsed time as `u_time_dpi.x` (or pass custom phase in `u_params[0].x`).");
        return;
    }
    if (strcmp(name, "frag_color") == 0 || strcmp(name, "out_color") == 0) {
        if (s->prog->out_name) {
            snprintf(out, cap, "Did you mean `%s` (declared at `layout(location = 0) out vec4`)?", s->prog->out_name);
            return;
        }
    }
    const char *best = NULL;
    int best_d = 3;
    for (size_t i = s->count; i > 0u; i--) {
        int d = sht_edit_dist(name, s->syms[i - 1u].name);
        if (d < best_d) { best_d = d; best = s->syms[i - 1u].name; }
    }
    if (best) {
        snprintf(out, cap, "Did you mean `%s`?", best);
    } else {
        snprintf(out, cap, "Declare `%s` before use, or check Igni UBO fields (`u_rect_px`, `u_time_dpi`, `u_params[0..23]`).", name);
    }
}

static sht_type_t sht_check_expr(sht_sema_t *s, sht_expr_t *e, bool allow_stmt_incdec);

static void sht_mark_lvalue_mutated(sht_sema_t *s, sht_expr_t *e) {
    while (e && (e->kind == SHT_EX_MEMBER || e->kind == SHT_EX_INDEX)) {
        e = (e->kind == SHT_EX_MEMBER) ? e->u.mem.base : e->u.idx.base;
    }
    if (!e || e->kind != SHT_EX_IDENT) return;
    sht_sym_t *sym = sht_sema_find(s, e->u.ident.name);
    if (!sym) return;
    if (sym->is_const || sym->is_ubo || sym->is_varying) {
        char msg[160];
        snprintf(msg, sizeof(msg), "cannot assign to read-only identifier `%s`", sym->name);
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
        return;
    }
    if (sym->param_ptr) sym->param_ptr->mutated = true;
    if (sym->decl_ptr)  sym->decl_ptr->mutated  = true;
    if (sym->is_out)    s->prog->out_write_count++;
    if (s->non_uniform_branch_depth > 0) sym->is_uniform = false;
}

static int sht_swizzle_set(char c) {
    if (c == 'x' || c == 'y' || c == 'z' || c == 'w') return 1;
    if (c == 'r' || c == 'g' || c == 'b' || c == 'a') return 2;
    if (c == 's' || c == 't' || c == 'p' || c == 'q') return 3;
    return 0;
}
static int sht_swizzle_idx(char c) {
    if (c == 'x' || c == 'r' || c == 's') return 0;
    if (c == 'y' || c == 'g' || c == 't') return 1;
    if (c == 'z' || c == 'b' || c == 'p') return 2;
    if (c == 'w' || c == 'a' || c == 'q') return 3;
    return -1;
}

static bool sht_eval_const_float(const sht_expr_t *e, double *out, int depth) {
    if (!e || depth > 32) return false;
    if (e->kind == SHT_EX_FLOAT && e->u.lit_f.text) {
        *out = sht_strtod(e->u.lit_f.text, NULL);
        return true;
    }
    if (e->kind == SHT_EX_UNARY && (e->u.unary.op == SHT_TK_PLUS || e->u.unary.op == SHT_TK_MINUS)) {
        double v = 0.0;
        if (!sht_eval_const_float(e->u.unary.operand, &v, depth + 1)) return false;
        *out = (e->u.unary.op == SHT_TK_MINUS) ? -v : v;
        return true;
    }
    if (e->kind == SHT_EX_BINARY) {
        double a = 0.0, b = 0.0;
        if (!sht_eval_const_float(e->u.binary.lhs, &a, depth + 1) ||
            !sht_eval_const_float(e->u.binary.rhs, &b, depth + 1)) return false;
        if (e->u.binary.op == SHT_TK_PLUS)  { *out = a + b; return true; }
        if (e->u.binary.op == SHT_TK_MINUS) { *out = a - b; return true; }
        if (e->u.binary.op == SHT_TK_STAR)  { *out = a * b; return true; }
        if (e->u.binary.op == SHT_TK_SLASH && b != 0.0) { *out = a / b; return true; }
    }
    return false;
}

static bool sht_lvalue_targets_out(const sht_expr_t *e) {
    while (e && (e->kind == SHT_EX_MEMBER || e->kind == SHT_EX_INDEX)) {
        e = (e->kind == SHT_EX_MEMBER) ? e->u.mem.base : e->u.idx.base;
    }
    return e && e->kind == SHT_EX_IDENT && e->u.ident.is_out;
}

static sht_type_t sht_check_builtin_call(sht_sema_t *s, sht_expr_t *e) {
    const char *fn = e->u.call.name;
    size_t argc    = e->u.call.argc;
    sht_type_t a0 = (argc >= 1u) ? e->u.call.args[0]->type : SHT_TY_ERR;
    sht_type_t a1 = (argc >= 2u) ? e->u.call.args[1]->type : SHT_TY_ERR;
    sht_type_t a2 = (argc >= 3u) ? e->u.call.args[2]->type : SHT_TY_ERR;

    /* 1-arg float/vecN -> same type */
    static const char *const k_1f[] = {
        "sin","cos","tan","asin","acos","sinh","cosh","tanh",
        "exp","exp2","log","log2","sqrt","inversesqrt","abs","sign",
        "floor","ceil","round","trunc","fract","radians","degrees",
        "normalize","dFdx","dFdy","fwidth"
    };
    for (size_t i = 0u; i < sizeof(k_1f) / sizeof(k_1f[0]); i++) {
        if (strcmp(fn, k_1f[i]) == 0) {
            if (argc != 1u) {
                char msg[128];
                snprintf(msg, sizeof(msg), "built-in `%s` expects 1 argument (got %zu)", fn, argc);
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
                return SHT_TY_ERR;
            }
            if ((strcmp(fn, "dFdx") == 0 || strcmp(fn, "dFdy") == 0 || strcmp(fn, "fwidth") == 0) &&
                s->non_uniform_branch_depth > 0) {
                char msg[160];
                snprintf(msg, sizeof(msg), "`%s()` called inside non-uniform control flow (forbidden by WebGPU WGSL)", fn);
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH007", msg,
                         "Hoist `fwidth`/`dFdx`/`dFdy` calls above non-uniform `if`/`for` branches.");
            }
            if (strcmp(fn, "abs") == 0 || strcmp(fn, "sign") == 0) {
                if (sht_ty_elem(a0) == SHT_TY_INT || sht_ty_elem(a0) == SHT_TY_FLOAT) return a0;
            } else if (sht_ty_elem(a0) == SHT_TY_FLOAT && !sht_ty_is_mat(a0)) {
                return a0;
            }
            char msg[160];
            snprintf(msg, sizeof(msg), "invalid argument type `%s` for `%s()`", sht_ty_glsl_name(a0), fn);
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "Pass a `float` or `vecN` value.");
            return SHT_TY_ERR;
        }
    }

    if (strcmp(fn, "atan") == 0) {
        if (argc == 1u && sht_ty_elem(a0) == SHT_TY_FLOAT && !sht_ty_is_mat(a0)) return a0;
        if (argc == 2u) {
            if (a0 == a1 && sht_ty_elem(a0) == SHT_TY_FLOAT && !sht_ty_is_mat(a0)) return a0;
            char msg[160];
            snprintf(msg, sizeof(msg), "invalid mixed argument types in `atan(%s, %s)`",
                     sht_ty_glsl_name(a0), sht_ty_glsl_name(a1));
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                     "GLSL/WGSL `atan(y, x)` requires matching `float` or `vecN` types for both arguments.");
            return SHT_TY_ERR;
        }
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008",
                 "`atan` expects `(x)` or `(y, x)` of float/vecN type", "");
        return SHT_TY_ERR;
    }

    if (strcmp(fn, "length") == 0) {
        if (argc == 1u && sht_ty_elem(a0) == SHT_TY_FLOAT && !sht_ty_is_mat(a0)) return SHT_TY_FLOAT;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`length` expects 1 float/vecN argument", "");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "dot") == 0 || strcmp(fn, "distance") == 0) {
        if (argc == 2u && a0 == a1 && sht_ty_elem(a0) == SHT_TY_FLOAT && !sht_ty_is_mat(a0)) return SHT_TY_FLOAT;
        char msg[128];
        snprintf(msg, sizeof(msg), "`%s` expects 2 matching float/vecN arguments", fn);
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "cross") == 0) {
        if (argc == 2u && a0 == SHT_TY_VEC3 && a1 == SHT_TY_VEC3) return SHT_TY_VEC3;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`cross` expects two `vec3` arguments", "");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "reflect") == 0) {
        if (argc == 2u && a0 == a1 && sht_ty_elem(a0) == SHT_TY_FLOAT && !sht_ty_is_mat(a0)) return a0;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`reflect` expects two matching float/vecN arguments", "");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "refract") == 0) {
        if (argc == 3u && a0 == a1 && a2 == SHT_TY_FLOAT && sht_ty_elem(a0) == SHT_TY_FLOAT) return a0;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`refract` expects `(vecN, vecN, float)`", "");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "pow") == 0) {
        if (argc != 2u) {
            char msg[128];
            snprintf(msg, sizeof(msg), "built-in `pow` expects 2 arguments (got %zu)", argc);
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
            return SHT_TY_ERR;
        }
        if (a0 == a1 && sht_ty_elem(a0) == SHT_TY_FLOAT && !sht_ty_is_mat(a0)) return a0;
        char msg[160];
        snprintf(msg, sizeof(msg), "invalid mixed argument types in `pow(%s, %s)`",
                 sht_ty_glsl_name(a0), sht_ty_glsl_name(a1));
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                 "GLSL/WGSL `pow(x, y)` requires identical `float` or `vecN` types (e.g. `pow(v, vec2(2.0))`).");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "step") == 0) {
        if (argc != 2u) {
            char msg[128];
            snprintf(msg, sizeof(msg), "built-in `step` expects 2 arguments (got %zu)", argc);
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
            return SHT_TY_ERR;
        }
        if (sht_ty_elem(a0) == SHT_TY_FLOAT && sht_ty_elem(a1) == SHT_TY_FLOAT &&
            !sht_ty_is_mat(a0) && !sht_ty_is_mat(a1) && (a0 == a1 || a0 == SHT_TY_FLOAT)) {
            return a1;
        }
        char msg[160];
        snprintf(msg, sizeof(msg), "invalid argument types in `step(%s, %s)`",
                 sht_ty_glsl_name(a0), sht_ty_glsl_name(a1));
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                 "GLSL `step(edge, x)` accepts `(genType, genType)` or `(float, vecN)` — never `(vecN, float)`.");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "min") == 0 || strcmp(fn, "max") == 0 || strcmp(fn, "mod") == 0) {
        if (argc != 2u) {
            char msg[128];
            snprintf(msg, sizeof(msg), "built-in `%s` expects 2 arguments (got %zu)", fn, argc);
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
            return SHT_TY_ERR;
        }
        sht_type_t e0 = sht_ty_elem(a0), e1 = sht_ty_elem(a1);
        bool mod_bad = (strcmp(fn, "mod") == 0 && e0 != SHT_TY_FLOAT);
        if (e0 != e1 || e0 == SHT_TY_ERR || e0 == SHT_TY_BOOL || mod_bad || sht_ty_is_mat(a0) || sht_ty_is_mat(a1)) {
            char msg[160];
            snprintf(msg, sizeof(msg), "type mismatch in `%s(%s, %s)`", fn, sht_ty_glsl_name(a0), sht_ty_glsl_name(a1));
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                     "Match element types explicitly (e.g. `0.0` instead of `0` for `float`/`vecN`).");
            return SHT_TY_ERR;
        }
        int d0 = sht_ty_vec_dim(a0), d1 = sht_ty_vec_dim(a1);
        if (d0 != d1 && d0 != 1 && d1 != 1) {
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                     "incompatible vector dimensions in binary built-in", "");
            return SHT_TY_ERR;
        }
        if (d0 == 1 && d1 > 1) {
            char msg[160];
            snprintf(msg, sizeof(msg), "invalid mixed argument order in `%s(%s, %s)`",
                     fn, sht_ty_glsl_name(a0), sht_ty_glsl_name(a1));
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                     "GLSL expects `(vecN, vecN)` or `(vecN, scalar)` — splat the first argument explicitly.");
            return SHT_TY_ERR;
        }
        sht_type_t res = (d0 >= d1) ? a0 : a1;
        if (strcmp(fn, "mod") == 0) {
            int dm = sht_ty_vec_dim(res);
            if (dm >= 1 && dm <= 4) s->prog->uses_mod[dm] = true;
        }
        return res;
    }
    if (strcmp(fn, "clamp") == 0) {
        if (argc != 3u) {
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`clamp` expects 3 arguments", "");
            return SHT_TY_ERR;
        }
        sht_type_t el = sht_ty_elem(a0);
        if (el == SHT_TY_ERR || sht_ty_elem(a1) != el || sht_ty_elem(a2) != el ||
            (a1 != a0 && !sht_ty_is_scalar(a1)) || (a2 != a0 && !sht_ty_is_scalar(a2))) {
            char msg[160];
            snprintf(msg, sizeof(msg), "type mismatch in `clamp(%s, %s, %s)`",
                     sht_ty_glsl_name(a0), sht_ty_glsl_name(a1), sht_ty_glsl_name(a2));
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                     "Use matching float/int types (e.g. `clamp(x, 0.0, 1.0)`).");
            return SHT_TY_ERR;
        }
        return a0;
    }
    if (strcmp(fn, "mix") == 0) {
        if (argc != 3u) {
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`mix` expects 3 arguments", "");
            return SHT_TY_ERR;
        }
        if (a0 == a1 && sht_ty_elem(a0) == SHT_TY_FLOAT && !sht_ty_is_mat(a0) && (a2 == a0 || a2 == SHT_TY_FLOAT)) {
            return a0;
        }
        char msg[160];
        snprintf(msg, sizeof(msg), "type mismatch in `mix(%s, %s, %s)`",
                 sht_ty_glsl_name(a0), sht_ty_glsl_name(a1), sht_ty_glsl_name(a2));
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                 "First two args must match (`float` or `vecN`), third arg `float` or matching `vecN`.");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "smoothstep") == 0) {
        if (argc != 3u) {
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`smoothstep` expects 3 arguments", "");
            return SHT_TY_ERR;
        }
        if (sht_ty_elem(a0) == SHT_TY_FLOAT && sht_ty_elem(a1) == SHT_TY_FLOAT && sht_ty_elem(a2) == SHT_TY_FLOAT &&
            !sht_ty_is_mat(a2) && (a0 == a2 || a0 == SHT_TY_FLOAT) && (a1 == a2 || a1 == SHT_TY_FLOAT)) {
            double c0 = 0.0, c1 = 0.0;
            if (sht_eval_const_float(e->u.call.args[0], &c0, 0) &&
                sht_eval_const_float(e->u.call.args[1], &c1, 0) && c0 >= c1) {
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                         "inverted or degenerate `smoothstep(edge0, edge1, x)` with `edge0 >= edge1` (undefined in GLSL/WGSL)",
                         "Use `1.0 - smoothstep(lo, hi, x)` with `lo < hi` instead.");
            }
            return a2;
        }
        char msg[160];
        snprintf(msg, sizeof(msg), "type mismatch in `smoothstep(%s, %s, %s)`",
                 sht_ty_glsl_name(a0), sht_ty_glsl_name(a1), sht_ty_glsl_name(a2));
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                 "Use float literals (`0.0`, `1.0`) for `smoothstep` edges.");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "determinant") == 0) {
        if (argc == 1u && sht_ty_is_mat(a0)) return SHT_TY_FLOAT;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`determinant` expects a matrix", "");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "transpose") == 0) {
        if (argc == 1u && sht_ty_is_mat(a0)) return a0;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`transpose` expects a matrix", "");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "all") == 0 || strcmp(fn, "any") == 0) {
        if (argc == 1u && sht_ty_elem(a0) == SHT_TY_BOOL && sht_ty_is_vec(a0)) return SHT_TY_BOOL;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`all`/`any` expects a `bvecN`", "");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "texture") == 0) {
        if (!s->prog->has_image && !s->prog->has_image_b) {
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH002",
                     "`texture(u_image, uv)` requires `layout(set = 0, binding = 1) uniform sampler2D u_image;` (or `binding = 2` `u_image_b`)",
                     "Declare `layout(set = 0, binding = 1) uniform sampler2D u_image;` or `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` at top level.");
            return SHT_TY_ERR;
        }
        if (argc == 2u && a0 == SHT_TY_SAMPLER2D && a1 == SHT_TY_VEC2 &&
            e->u.call.args[0]->kind == SHT_EX_IDENT) {
            return SHT_TY_VEC4;
        }
        if (argc == 2u && a0 == SHT_TY_ERR) return SHT_TY_ERR;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008",
                 "`texture` expects `(u_image|u_image_b, vec2)`",
                 "Sample bound canvas images via `texture(u_image, v_uv)` or `texture(u_image_b, v_uv)`.");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "textureLod") == 0) {
        if (!s->prog->has_image && !s->prog->has_image_b) {
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH002",
                     "`textureLod(u_image, uv, lod)` requires `layout(set = 0, binding = 1) uniform sampler2D u_image;` (or `binding = 2` `u_image_b`)",
                     "Declare `layout(set = 0, binding = 1) uniform sampler2D u_image;` or `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` at top level.");
            return SHT_TY_ERR;
        }
        if (argc == 3u && a0 == SHT_TY_SAMPLER2D && a1 == SHT_TY_VEC2 && a2 == SHT_TY_FLOAT &&
            e->u.call.args[0]->kind == SHT_EX_IDENT) {
            return SHT_TY_VEC4;
        }
        if (argc == 3u && a0 == SHT_TY_ERR) return SHT_TY_ERR;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008",
                 "`textureLod` expects `(u_image|u_image_b, vec2, float)`",
                 "Sample a mip level via `textureLod(u_image, v_uv, lod)` or `textureLod(u_image_b, v_uv, lod)`.");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "textureSize") == 0) {
        if (!s->prog->has_image && !s->prog->has_image_b) {
            sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH002",
                     "`textureSize(u_image, lod)` requires `layout(set = 0, binding = 1) uniform sampler2D u_image;` (or `binding = 2` `u_image_b`)",
                     "Declare `u_image` or `u_image_b` at top level before calling `textureSize()`.");
            return SHT_TY_ERR;
        }
        if (argc == 2u && a0 == SHT_TY_SAMPLER2D && a1 == SHT_TY_INT &&
            e->u.call.args[0]->kind == SHT_EX_IDENT) {
            return SHT_TY_IVEC2;
        }
        if (argc == 2u && a0 == SHT_TY_ERR) return SHT_TY_ERR;
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008",
                 "`textureSize` expects `(u_image|u_image_b, int)`",
                 "Query texture dimensions via `textureSize(u_image, 0)` or `textureSize(u_image_b, 0)`.");
        return SHT_TY_ERR;
    }
    if (strcmp(fn, "texture2D") == 0 || strcmp(fn, "texelFetch") == 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "texture sampling `%s()` is not supported in IG_SHADER_CANVAS", fn);
        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH002", msg,
                 "Use `texture()`, `textureLod()`, or `textureSize()` with `u_image` / `u_image_b`.");
        return SHT_TY_ERR;
    }

    char msg[160];
    snprintf(msg, sizeof(msg), "undeclared function `%s`", fn);
    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg,
             "Define helper functions above their call site, or check spelling of built-in GLSL math functions.");
    return SHT_TY_ERR;
}

static sht_type_t sht_check_expr(sht_sema_t *s, sht_expr_t *e, bool allow_stmt_sidefx) {
    if (!e) return SHT_TY_ERR;
    if (!sht_sema_enter(s, e->line, e->col)) { e->type = SHT_TY_ERR; return SHT_TY_ERR; }
    sht_type_t ret_ty = SHT_TY_ERR;
    switch (e->kind) {
        case SHT_EX_INT:   e->type = SHT_TY_INT;   e->is_uniform = true; ret_ty = SHT_TY_INT; break;
        case SHT_EX_UINT:  e->type = SHT_TY_UINT;  e->is_uniform = true; ret_ty = SHT_TY_UINT; break;
        case SHT_EX_FLOAT: e->type = SHT_TY_FLOAT; e->is_uniform = true; ret_ty = SHT_TY_FLOAT; break;
        case SHT_EX_BOOL:  e->type = SHT_TY_BOOL;  e->is_uniform = true; ret_ty = SHT_TY_BOOL; break;

        case SHT_EX_IDENT: {
            sht_sym_t *sym = sht_sema_find(s, e->u.ident.name);
            if (!sym) {
                char msg[160], hint[256];
                snprintf(msg, sizeof(msg), "undeclared identifier `%s`", e->u.ident.name);
                sht_suggest_ident_hint(s, e->u.ident.name, hint, sizeof(hint));
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH005", msg, hint);
                e->type = SHT_TY_ERR;
                ret_ty = SHT_TY_ERR;
                break;
            }
            e->u.ident.ubo_slot   = sym->is_ubo ? sym->ubo_slot : -1;
            e->u.ident.is_varying = sym->is_varying;
            e->u.ident.is_out     = sym->is_out;
            e->is_uniform         = sym->is_uniform;
            e->type               = sym->type;
            if (sym->is_varying) {
                if (strcmp(sym->name, "v_uv") == 0)             s->prog->uses_v_uv = true;
                else if (strcmp(sym->name, "v_local_px") == 0)  s->prog->uses_v_local_px = true;
                else if (strcmp(sym->name, "v_screen_px") == 0) s->prog->uses_v_screen_px = true;
            }
            if (sym->is_out) s->prog->out_read = true;
            ret_ty = sym->type;
            break;
        }

        case SHT_EX_UNARY:
        case SHT_EX_POSTFIX: {
            sht_tk_kind_t op = e->u.unary.op;
            if ((op == SHT_TK_PLUSPLUS || op == SHT_TK_MINUSMINUS) && !allow_stmt_sidefx) {
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                         "`++`/`--` inside a larger expression is not valid in WebGPU WGSL",
                         "Use `i++`/`++i` only as a standalone statement or `for` loop update, or write `i + 1`.");
            }
            sht_type_t ot = sht_check_expr(s, e->u.unary.operand, false);
            e->is_uniform = e->u.unary.operand->is_uniform;
            if (op == SHT_TK_PLUSPLUS || op == SHT_TK_MINUSMINUS) {
                sht_mark_lvalue_mutated(s, e->u.unary.operand);
                if (ot != SHT_TY_INT && ot != SHT_TY_UINT && ot != SHT_TY_ERR) {
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "`++`/`--` requires an `int` or `uint` operand in WGSL", "");
                }
            }
            if (op == SHT_TK_BANG) {
                if (ot != SHT_TY_BOOL && ot != SHT_TY_ERR) {
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "logical `!` requires a `bool` operand", "");
                }
                e->type = SHT_TY_BOOL;
                ret_ty = SHT_TY_BOOL;
                break;
            }
            e->type = ot;
            ret_ty = ot;
            break;
        }

        case SHT_EX_BINARY: {
            sht_type_t lt = sht_check_expr(s, e->u.binary.lhs, false);
            sht_type_t rt = sht_check_expr(s, e->u.binary.rhs, false);
            e->is_uniform = e->u.binary.lhs->is_uniform && e->u.binary.rhs->is_uniform;
            if (lt == SHT_TY_ERR || rt == SHT_TY_ERR) { e->type = SHT_TY_ERR; ret_ty = SHT_TY_ERR; break; }
            sht_tk_kind_t op = e->u.binary.op;

            if (op == SHT_TK_ANDAND || op == SHT_TK_OROR) {
                if (lt != SHT_TY_BOOL || rt != SHT_TY_BOOL) {
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "logical `&&`/`||` requires `bool` operands", "");
                }
                e->type = SHT_TY_BOOL;
                ret_ty = SHT_TY_BOOL;
                break;
            }
            if (op == SHT_TK_LT || op == SHT_TK_LE || op == SHT_TK_GT || op == SHT_TK_GE) {
                if (!sht_ty_is_scalar(lt) || lt != rt || lt == SHT_TY_BOOL) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "cannot compare `%s` and `%s`", sht_ty_glsl_name(lt), sht_ty_glsl_name(rt));
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                             "Use matching scalar types (e.g. `0.0` instead of `0` when comparing with `float`).");
                }
                e->type = SHT_TY_BOOL;
                ret_ty = SHT_TY_BOOL;
                break;
            }
            if (op == SHT_TK_EQEQ || op == SHT_TK_NEQ) {
                if (lt != rt) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "type mismatch in `==`/`!=` between `%s` and `%s`",
                             sht_ty_glsl_name(lt), sht_ty_glsl_name(rt));
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                             "Compare identical types explicitly.");
                } else if (sht_ty_is_mat(lt)) {
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                             "matrix equality `==`/`!=` is not supported in WebGPU WGSL",
                             "Compare matrix columns explicitly (e.g. `m[0] == n[0] && m[1] == n[1]`).");
                }
                e->type = SHT_TY_BOOL;
                ret_ty = SHT_TY_BOOL;
                break;
            }
            if (op == SHT_TK_SHL || op == SHT_TK_SHR || op == SHT_TK_AMP || op == SHT_TK_PIPE || op == SHT_TK_CARET || op == SHT_TK_PERCENT) {
                if ((sht_ty_elem(lt) != SHT_TY_INT && sht_ty_elem(lt) != SHT_TY_UINT) ||
                    (op != SHT_TK_SHL && op != SHT_TK_SHR && sht_ty_elem(lt) != sht_ty_elem(rt)) ||
                    ((op == SHT_TK_SHL || op == SHT_TK_SHR) && sht_ty_elem(rt) != SHT_TY_INT && sht_ty_elem(rt) != SHT_TY_UINT)) {
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "integer bitwise/modulo operator requires matching `int`/`uint` operands",
                             "For floating-point remainder use `mod(x, y)`.");
                    e->type = SHT_TY_ERR;
                    ret_ty = SHT_TY_ERR;
                    break;
                }
                int dl = sht_ty_vec_dim(lt), dr = sht_ty_vec_dim(rt);
                if (dl != dr && dl != 1 && dr != 1) {
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "vector dimension mismatch in bitwise/shift/modulo operator", "");
                    e->type = SHT_TY_ERR;
                    ret_ty = SHT_TY_ERR;
                    break;
                }
                e->type = (dl >= dr) ? lt : rt;
                ret_ty = e->type;
                break;
            }
            /* Matrix multiplication */
            if (op == SHT_TK_STAR && (sht_ty_is_mat(lt) || sht_ty_is_mat(rt))) {
                if (sht_ty_is_mat(lt) && sht_ty_is_vec(rt) && sht_ty_elem(rt) == SHT_TY_FLOAT && sht_ty_mat_dim(lt) == sht_ty_vec_dim(rt)) {
                    e->type = rt; ret_ty = rt; break;
                }
                if (sht_ty_is_vec(lt) && sht_ty_elem(lt) == SHT_TY_FLOAT && sht_ty_is_mat(rt) && sht_ty_vec_dim(lt) == sht_ty_mat_dim(rt)) {
                    e->type = lt; ret_ty = lt; break;
                }
                if (sht_ty_is_mat(lt) && lt == rt) { e->type = lt; ret_ty = lt; break; }
                if (sht_ty_is_mat(lt) && rt == SHT_TY_FLOAT) { e->type = lt; ret_ty = lt; break; }
                if (lt == SHT_TY_FLOAT && sht_ty_is_mat(rt)) { e->type = rt; ret_ty = rt; break; }
                char msg[160];
                snprintf(msg, sizeof(msg), "invalid matrix multiply `%s * %s`", sht_ty_glsl_name(lt), sht_ty_glsl_name(rt));
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
                e->type = SHT_TY_ERR; ret_ty = SHT_TY_ERR; break;
            }
            /* Arithmetic +, -, *, / */
            sht_type_t el = sht_ty_elem(lt), er = sht_ty_elem(rt);
            if (el != er || el == SHT_TY_BOOL || el == SHT_TY_ERR || sht_ty_is_mat(lt) || sht_ty_is_mat(rt)) {
                char msg[160];
                snprintf(msg, sizeof(msg), "implicit conversion / type mismatch between `%s` and `%s`",
                         sht_ty_glsl_name(lt), sht_ty_glsl_name(rt));
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                         "WebGPU WGSL forbids implicit `int` -> `float` conversion; write `1.0` or `float(x)` explicitly.");
                e->type = SHT_TY_ERR;
                ret_ty = SHT_TY_ERR;
                break;
            }
            int dl = sht_ty_vec_dim(lt), dr = sht_ty_vec_dim(rt);
            if (dl != dr && dl != 1 && dr != 1) {
                char msg[160];
                snprintf(msg, sizeof(msg), "vector dimension mismatch between `%s` and `%s`",
                         sht_ty_glsl_name(lt), sht_ty_glsl_name(rt));
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
                e->type = SHT_TY_ERR;
                ret_ty = SHT_TY_ERR;
                break;
            }
            e->type = (dl >= dr) ? lt : rt;
            ret_ty = e->type;
            break;
        }

        case SHT_EX_ASSIGN: {
            if (!allow_stmt_sidefx) {
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                         "chained or sub-expression assignment is not valid in WebGPU WGSL",
                         "Split chained assignments like `a = b = 1.0;` into separate statements: `b = 1.0; a = b;`.");
            }
            /* Track out_read carefully: LHS of `=` is a write, not a read */
            bool saved_out_read = s->prog->out_read;
            sht_type_t lt = sht_check_expr(s, e->u.binary.lhs, false);
            bool direct_out_eq = (e->u.binary.op == SHT_TK_EQ &&
                                  e->u.binary.lhs->kind == SHT_EX_IDENT &&
                                  e->u.binary.lhs->u.ident.is_out);
            if (direct_out_eq) {
                s->prog->out_read = saved_out_read;
            } else if (sht_lvalue_targets_out(e->u.binary.lhs)) {
                s->prog->out_has_partial_write = true;
            }
            /* Validate no duplicate components in lvalue swizzle (e.g. `c.xx = ...`) */
            if (e->u.binary.lhs->kind == SHT_EX_MEMBER && e->u.binary.lhs->u.mem.field) {
                const char *fl = e->u.binary.lhs->u.mem.field;
                unsigned mask = 0u;
                for (size_t k = 0u; fl[k]; k++) {
                    int ix = sht_swizzle_idx(fl[k]);
                    if (ix >= 0) {
                        if (mask & (1u << (unsigned)ix)) {
                            sht_diag_add(s->diags, s->file, e->u.binary.lhs->line, e->u.binary.lhs->col, false, "SH006",
                                     "duplicate component in lvalue swizzle assignment",
                                     "Each component in a swizzle target (e.g. `.xy`, `.rgb`) must appear at most once.");
                            break;
                        }
                        mask |= (1u << (unsigned)ix);
                    }
                }
            }
            sht_type_t rt = sht_check_expr(s, e->u.binary.rhs, false);
            sht_mark_lvalue_mutated(s, e->u.binary.lhs);
            e->is_uniform = e->u.binary.lhs->is_uniform && e->u.binary.rhs->is_uniform;
            if (lt == SHT_TY_ERR || rt == SHT_TY_ERR) { e->type = lt; ret_ty = lt; break; }
            if (e->u.binary.op == SHT_TK_EQ) {
                if (lt != rt) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "cannot assign `%s` to `%s`", sht_ty_glsl_name(rt), sht_ty_glsl_name(lt));
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                             "Match types explicitly (e.g. `1.0` or `float(x)`).");
                }
            } else {
                sht_type_t el = sht_ty_elem(lt), er = sht_ty_elem(rt);
                if (el != er || (!sht_ty_is_scalar(rt) && lt != rt)) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "invalid compound assignment `%s` with `%s`",
                             sht_ty_glsl_name(lt), sht_ty_glsl_name(rt));
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
                }
            }
            e->type = lt;
            ret_ty = lt;
            break;
        }

        case SHT_EX_TERNARY: {
            sht_type_t ct = sht_check_expr(s, e->u.tern.cond, false);
            sht_type_t tt = sht_check_expr(s, e->u.tern.t_br, false);
            sht_type_t ft = sht_check_expr(s, e->u.tern.f_br, false);
            e->is_uniform = e->u.tern.cond->is_uniform && e->u.tern.t_br->is_uniform && e->u.tern.f_br->is_uniform;
            if (ct != SHT_TY_BOOL && ct != SHT_TY_ERR) {
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                         "ternary condition must be `bool`", "");
            }
            if (tt != SHT_TY_ERR && ft != SHT_TY_ERR && tt != ft) {
                char msg[160];
                snprintf(msg, sizeof(msg), "ternary branches have mismatched types `%s` and `%s`",
                         sht_ty_glsl_name(tt), sht_ty_glsl_name(ft));
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                         "WGSL `select()` requires identical types on both branches.");
            }
            if (sht_ty_is_mat(tt)) {
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                         "ternary `?:` on matrix types is not supported by WGSL `select()`",
                         "Use an `if / else` statement instead.");
            }
            e->type = (tt != SHT_TY_ERR) ? tt : ft;
            ret_ty = e->type;
            break;
        }

        case SHT_EX_INDEX: {
            sht_type_t bt = sht_check_expr(s, e->u.idx.base, false);
            sht_type_t it = sht_check_expr(s, e->u.idx.index, false);
            e->is_uniform = e->u.idx.base->is_uniform && e->u.idx.index->is_uniform;
            if (it != SHT_TY_INT && it != SHT_TY_UINT && it != SHT_TY_ERR) {
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                         "array/vector subscript index must be `int` or `uint`", "");
            }
            if (e->u.idx.base->kind == SHT_EX_IDENT && e->u.idx.base->u.ident.ubo_slot == 8) {
                /* u_params[i] -> vec4 */
                if (e->u.idx.index->kind == SHT_EX_INT) {
                    long iv = e->u.idx.index->u.lit_i.val;
                    if (iv < 0 || iv >= 24) {
                        char msg[128];
                        snprintf(msg, sizeof(msg), "`u_params[%ld]` is out of bounds (valid range: 0..23)", iv);
                        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH009", msg,
                                 "Igni's UBO provides 24 custom vec4 slots (`u_params[0..23]` = 96 floats).");
                    }
                } else if (e->u.idx.index->kind == SHT_EX_UINT) {
                    unsigned long uv = e->u.idx.index->u.lit_u.val;
                    if (uv >= 24UL) {
                        char msg[128];
                        snprintf(msg, sizeof(msg), "`u_params[%luu]` is out of bounds (valid range: 0..23)", uv);
                        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH009", msg,
                                 "Igni's UBO provides 24 custom vec4 slots (`u_params[0..23]` = 96 floats).");
                    }
                } else if (e->u.idx.index->kind == SHT_EX_UNARY &&
                           e->u.idx.index->u.unary.op == SHT_TK_MINUS &&
                           e->u.idx.index->u.unary.operand &&
                           e->u.idx.index->u.unary.operand->kind == SHT_EX_INT) {
                    long iv = -e->u.idx.index->u.unary.operand->u.lit_i.val;
                    if (iv < 0 || iv >= 24) {
                        char msg[128];
                        snprintf(msg, sizeof(msg), "`u_params[%ld]` is out of bounds (valid range: 0..23)", iv);
                        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH009", msg,
                                 "Igni's UBO provides 24 custom vec4 slots (`u_params[0..23]` = 96 floats).");
                    }
                }
                e->type = SHT_TY_VEC4;
                ret_ty = SHT_TY_VEC4;
                break;
            }
            if (sht_ty_is_vec(bt)) { e->type = sht_ty_elem(bt); ret_ty = e->type; break; }
            if (sht_ty_is_mat(bt)) { e->type = sht_ty_make_vec(SHT_TY_FLOAT, sht_ty_mat_dim(bt)); ret_ty = e->type; break; }
            e->type = SHT_TY_ERR;
            ret_ty = SHT_TY_ERR;
            break;
        }

        case SHT_EX_MEMBER: {
            sht_type_t bt = sht_check_expr(s, e->u.mem.base, false);
            e->is_uniform = e->u.mem.base->is_uniform;
            if (bt == SHT_TY_ERR) { e->type = SHT_TY_ERR; ret_ty = SHT_TY_ERR; break; }
            if (!sht_ty_is_vec(bt)) {
                char msg[160];
                snprintf(msg, sizeof(msg), "cannot swizzle non-vector type `%s` with `.%s`",
                         sht_ty_glsl_name(bt), e->u.mem.field);
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
                e->type = SHT_TY_ERR; ret_ty = SHT_TY_ERR; break;
            }
            int bdim = sht_ty_vec_dim(bt);
            size_t flen = strlen(e->u.mem.field);
            if (flen == 0u || flen > 4u) {
                sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                         "vector swizzle must have 1..4 components", "");
                e->type = SHT_TY_ERR; ret_ty = SHT_TY_ERR; break;
            }
            int set0 = sht_swizzle_set(e->u.mem.field[0]);
            for (size_t k = 0u; k < flen; k++) {
                int st = sht_swizzle_set(e->u.mem.field[k]);
                int ix = sht_swizzle_idx(e->u.mem.field[k]);
                if (st == 0 || st != set0 || ix < 0 || ix >= bdim) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "invalid swizzle `.%s` on `%s`", e->u.mem.field, sht_ty_glsl_name(bt));
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                             "Do not mix xyzw/rgba/stpq sets or exceed vector length.");
                    e->type = SHT_TY_ERR; ret_ty = SHT_TY_ERR;
                    sht_sema_leave(s);
                    return SHT_TY_ERR;
                }
            }
            e->type = sht_ty_make_vec(sht_ty_elem(bt), (int)flen);
            ret_ty = e->type;
            break;
        }

        case SHT_EX_CALL: {
            bool all_uni = true;
            for (size_t k = 0u; k < e->u.call.argc; k++) {
                sht_check_expr(s, e->u.call.args[k], false);
                if (!e->u.call.args[k]->is_uniform) all_uni = false;
            }
            e->is_uniform = all_uni;
            /* Type constructor / cast */
            if (e->u.call.ctor_type != SHT_TY_ERR && e->u.call.ctor_type != SHT_TY_VOID) {
                sht_type_t ct = e->u.call.ctor_type;
                if (e->u.call.argc == 0u) {
                    sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008",
                             "type constructor requires at least 1 argument", "");
                } else {
                    for (size_t k = 0u; k < e->u.call.argc; k++) {
                        sht_type_t at = e->u.call.args[k]->type;
                        if (at == SHT_TY_VOID) {
                            sht_diag_add(s->diags, s->file, e->u.call.args[k]->line, e->u.call.args[k]->col,
                                     false, "SH006", "cannot pass `void` expression to constructor", "");
                        } else if ((sht_ty_is_scalar(ct) || sht_ty_is_vec(ct)) && sht_ty_is_mat(at)) {
                            sht_diag_add(s->diags, s->file, e->u.call.args[k]->line, e->u.call.args[k]->col,
                                     false, "SH006", "cannot construct scalar/vector from a matrix type", "");
                        }
                    }
                }
                e->type = ct;
                ret_ty = ct;
                break;
            }
            /* User-defined function */
            bool found_fn = false;
            for (sht_func_t *fn = s->prog->funcs; fn; fn = fn->next) {
                if (strcmp(fn->name, e->u.call.name) == 0) {
                    found_fn = true;
                    e->u.call.is_user_fn = true;
                    if (fn == s->cur_fn) {
                        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                                 "recursion is forbidden in GPU shaders (SPIR-V/WGSL/WebGL2)", "");
                    }
                    if (e->u.call.argc != fn->param_count) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "function `%s` expects %zu arguments (got %zu)",
                                 fn->name, fn->param_count, e->u.call.argc);
                        sht_diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
                    } else {
                        for (size_t k = 0u; k < fn->param_count; k++) {
                            sht_type_t at = e->u.call.args[k]->type;
                            if (at != SHT_TY_ERR && at != fn->params[k].type) {
                                char msg[160];
                                snprintf(msg, sizeof(msg), "argument %zu of `%s`: expected `%s`, got `%s`",
                                         k + 1u, fn->name, sht_ty_glsl_name(fn->params[k].type), sht_ty_glsl_name(at));
                                sht_diag_add(s->diags, s->file, e->u.call.args[k]->line, e->u.call.args[k]->col,
                                         false, "SH006", msg, "Cast explicitly (e.g. `float(x)` or `1.0`).");
                            }
                        }
                    }
                    e->type = fn->ret_type;
                    ret_ty = fn->ret_type;
                    break;
                }
            }
            if (!found_fn) {
                e->type = sht_check_builtin_call(s, e);
                ret_ty = e->type;
            }
            break;
        }
    }
    sht_sema_leave(s);
    return ret_ty;
}

static void sht_check_stmt(sht_sema_t *s, sht_stmt_t *st) {
    if (!st) return;
    if (!sht_sema_enter(s, st->line, st->col)) return;
    switch (st->kind) {
        case SHT_ST_EMPTY:
        case SHT_ST_BREAK:
        case SHT_ST_CONTINUE:
        case SHT_ST_DISCARD:
            break;
        case SHT_ST_BLOCK:
            sht_sema_push_scope(s);
            for (sht_stmt_t *c = st->u.block.first; c; c = c->next) sht_check_stmt(s, c);
            sht_sema_pop_scope(s);
            break;
        case SHT_ST_DECL:
            for (sht_decl_t *d = st->u.decl.first; d; d = d->next) {
                bool uni = (s->non_uniform_branch_depth == 0);
                if (d->init) {
                    sht_type_t it = sht_check_expr(s, d->init, false);
                    if (it != SHT_TY_ERR && it != d->type) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "cannot initialize `%s %s` with `%s`",
                                 sht_ty_glsl_name(d->type), d->name, sht_ty_glsl_name(it));
                        sht_diag_add(s->diags, s->file, d->line, d->col, false, "SH006", msg,
                                 "Use explicit float literals (`0.0`, `1.0`) or `float(...)` casts.");
                    }
                    uni = uni && d->init->is_uniform;
                } else {
                    if (d->is_const) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "`const` declaration `%s` must have an initializer", d->name);
                        sht_diag_add(s->diags, s->file, d->line, d->col, false, "SH004", msg,
                                     "Initialize every `const` variable at declaration (e.g. `const float k = 1.0;`).");
                    }
                    d->mutated = true; /* uninitialized decl must be `var` in WGSL */
                }
                d->is_uniform = uni;
                sht_sema_add(s, (sht_sym_t){
                    .name = d->name, .type = d->type, .is_const = d->is_const,
                    .is_uniform = uni, .decl_ptr = d
                });
            }
            break;
        case SHT_ST_EXPR:
            sht_check_expr(s, st->u.expr_s.expr, true);
            break;
        case SHT_ST_IF: {
            sht_type_t ct = sht_check_expr(s, st->u.if_s.cond, false);
            if (ct != SHT_TY_BOOL && ct != SHT_TY_ERR) {
                sht_diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                         "`if` condition must be `bool`", "");
            }
            bool non_uni = !st->u.if_s.cond->is_uniform;
            if (non_uni) s->non_uniform_branch_depth++;
            sht_check_stmt(s, st->u.if_s.then_s);
            if (st->u.if_s.else_s) sht_check_stmt(s, st->u.if_s.else_s);
            if (non_uni) s->non_uniform_branch_depth--;
            break;
        }
        case SHT_ST_FOR: {
            sht_sema_push_scope(s);
            if (st->u.for_s.init) sht_check_stmt(s, st->u.for_s.init);
            bool non_uni = false;
            if (st->u.for_s.cond) {
                sht_type_t ct = sht_check_expr(s, st->u.for_s.cond, false);
                if (ct != SHT_TY_BOOL && ct != SHT_TY_ERR) {
                    sht_diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                             "`for` condition must be `bool`", "");
                }
                non_uni = !st->u.for_s.cond->is_uniform;
            }
            if (st->u.for_s.post) sht_check_expr(s, st->u.for_s.post, true);
            if (non_uni) s->non_uniform_branch_depth++;
            sht_check_stmt(s, st->u.for_s.body);
            if (non_uni) s->non_uniform_branch_depth--;
            sht_sema_pop_scope(s);
            break;
        }
        case SHT_ST_WHILE: {
            sht_type_t ct = sht_check_expr(s, st->u.while_s.cond, false);
            if (ct != SHT_TY_BOOL && ct != SHT_TY_ERR) {
                sht_diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                         "`while` condition must be `bool`", "");
            }
            bool non_uni = !st->u.while_s.cond->is_uniform;
            if (non_uni) s->non_uniform_branch_depth++;
            sht_check_stmt(s, st->u.while_s.body);
            if (non_uni) s->non_uniform_branch_depth--;
            break;
        }
        case SHT_ST_RETURN: {
            if (s->cur_fn == s->prog->main_fn) s->prog->main_has_return = true;
            if (s->cur_fn->ret_type == SHT_TY_VOID) {
                if (st->u.ret.expr) {
                    sht_diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                             "`void` function cannot return a value", "");
                }
            } else {
                if (!st->u.ret.expr) {
                    sht_diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                             "non-void function must return a value", "");
                } else {
                    sht_type_t rt = sht_check_expr(s, st->u.ret.expr, false);
                    if (rt != SHT_TY_ERR && rt != s->cur_fn->ret_type) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "return type `%s` does not match function return type `%s`",
                                 sht_ty_glsl_name(rt), sht_ty_glsl_name(s->cur_fn->ret_type));
                        sht_diag_add(s->diags, s->file, st->line, st->col, false, "SH006", msg, "");
                    }
                }
            }
            break;
        }
    }
    sht_sema_leave(s);
}

static bool sht_sema_check(sht_prog_t *prog, const char *file, sht_diags_t *diags) {
    sht_sema_t s;
    memset(&s, 0, sizeof(s));
    s.prog  = prog;
    s.file  = file;
    s.diags = diags;

    static const char *const k_ubo_names[9] = {
        "u_rect_px", "u_clip_rect", "u_clip_radii", "u_radii",
        "u_time_dpi", "u_flags", "u_theme_bg", "u_theme_accent", "u_params"
    };
    if (prog->has_ubo) {
        for (int i = 0; i < 9; i++) {
            sht_sema_add(&s, (sht_sym_t){
                .name = k_ubo_names[i], .type = SHT_TY_VEC4, .is_ubo = true,
                .ubo_slot = i, .is_uniform = true
            });
        }
    }
    if (prog->has_image) {
        sht_sema_add(&s, (sht_sym_t){
            .name = "u_image", .type = SHT_TY_SAMPLER2D, .is_uniform = true
        });
    }
    if (prog->has_image_b) {
        sht_sema_add(&s, (sht_sym_t){
            .name = "u_image_b", .type = SHT_TY_SAMPLER2D, .is_uniform = true
        });
    }
    if (prog->has_v_uv)        sht_sema_add(&s, (sht_sym_t){ .name = "v_uv",        .type = SHT_TY_VEC2, .is_varying = true });
    if (prog->has_v_local_px)  sht_sema_add(&s, (sht_sym_t){ .name = "v_local_px",  .type = SHT_TY_VEC2, .is_varying = true });
    if (prog->has_v_screen_px) sht_sema_add(&s, (sht_sym_t){ .name = "v_screen_px", .type = SHT_TY_VEC2, .is_varying = true });
    if (prog->has_out_color && prog->out_name) {
        sht_sema_add(&s, (sht_sym_t){ .name = prog->out_name, .type = SHT_TY_VEC4, .is_out = true });
    }

    for (sht_decl_t *g = prog->globals; g; g = g->next) {
        if (g->init) {
            sht_type_t it = sht_check_expr(&s, g->init, false);
            if (it != SHT_TY_ERR && it != g->type) {
                char msg[160];
                snprintf(msg, sizeof(msg), "global `const %s %s` initialized with `%s`",
                         sht_ty_glsl_name(g->type), g->name, sht_ty_glsl_name(it));
                sht_diag_add(diags, file, g->line, g->col, false, "SH006", msg, "");
            }
        } else {
            char msg[160];
            snprintf(msg, sizeof(msg), "global `const %s %s` must have an initializer",
                     sht_ty_glsl_name(g->type), g->name);
            sht_diag_add(diags, file, g->line, g->col, false, "SH004", msg,
                         "Initialize every global `const` at declaration (e.g. `const float k = 1.0;`).");
        }
        g->is_uniform = true;
        sht_sema_add(&s, (sht_sym_t){
            .name = g->name, .type = g->type, .is_const = true, .is_uniform = true, .decl_ptr = g
        });
    }

    for (sht_func_t *fn = prog->funcs; fn; fn = fn->next) {
        s.cur_fn = fn;
        s.non_uniform_branch_depth = 0;
        sht_sema_push_scope(&s);
        for (size_t k = 0u; k < fn->param_count; k++) {
            sht_sema_add(&s, (sht_sym_t){
                .name = fn->params[k].name, .type = fn->params[k].type,
                .is_const = fn->params[k].is_const,
                .is_uniform = false, .param_ptr = &fn->params[k]
            });
        }
        if (fn->body) {
            for (sht_stmt_t *st = fn->body->u.block.first; st; st = st->next) {
                sht_check_stmt(&s, st);
            }
        }
        sht_sema_pop_scope(&s);
    }

    /* Check if main() writes out_color ONLY as its final top-level statement (no early return or partial writes) */
    if (prog->main_fn && prog->main_fn->body && prog->out_write_count == 1 &&
        !prog->out_read && !prog->out_has_partial_write && !prog->main_has_return) {
        sht_stmt_t *last = prog->main_fn->body->u.block.first;
        while (last && last->next) last = last->next;
        if (last && last->kind == SHT_ST_EXPR && last->u.expr_s.expr &&
            last->u.expr_s.expr->kind == SHT_EX_ASSIGN &&
            last->u.expr_s.expr->u.binary.op == SHT_TK_EQ &&
            last->u.expr_s.expr->u.binary.lhs->kind == SHT_EX_IDENT &&
            last->u.expr_s.expr->u.binary.lhs->u.ident.is_out) {
            prog->out_only_final_assign = true;
        }
    }

    return diags->errors == 0u;
}

/* ==================== Minified Token-Safe Emitters ==================== */

static const char *sht_op_str(sht_tk_kind_t op) {
    switch (op) {
        case SHT_TK_PLUS: return "+";   case SHT_TK_MINUS: return "-";
        case SHT_TK_STAR: return "*";   case SHT_TK_SLASH: return "/";
        case SHT_TK_PERCENT: return "%"; case SHT_TK_AMP: return "&";
        case SHT_TK_PIPE: return "|"; /* ig-lint-ok: GLSL/WGSL bitwise OR operator token */
        case SHT_TK_CARET: return "^";
        case SHT_TK_TILDE: return "~";  case SHT_TK_BANG: return "!";
        case SHT_TK_LT: return "<";     case SHT_TK_GT: return ">";
        case SHT_TK_LE: return "<=";    case SHT_TK_GE: return ">=";
        case SHT_TK_EQ: return "=";     case SHT_TK_EQEQ: return "==";
        case SHT_TK_NEQ: return "!=";   case SHT_TK_ANDAND: return "&&";
        case SHT_TK_OROR: return "||";  case SHT_TK_SHL: return "<<";
        case SHT_TK_SHR: return ">>";   case SHT_TK_PLUSPLUS: return "++";
        case SHT_TK_MINUSMINUS: return "--";
        case SHT_TK_PLUSEQ: return "+="; case SHT_TK_MINUSEQ: return "-=";
        case SHT_TK_STAREQ: return "*="; case SHT_TK_SLASHEQ: return "/=";
        case SHT_TK_PERCENTEQ: return "%=";
        case SHT_TK_AMPEQ: return "&="; case SHT_TK_PIPEEQ: return "|=";
        case SHT_TK_CARETEQ: return "^=";
        default: return "";
    }
}

/* ---------- 1. Minified WebGPU WGSL Emitter ---------- */

typedef struct {
    sht_sb_t         *sb;
    const sht_prog_t *prog;
    bool             in_main;
    int              depth;
    uint32_t         tmp_id;
} sht_wgsl_em_t;

static void sht_wgsl_expr(sht_wgsl_em_t *em, const sht_expr_t *e, int parent_prec);
static void sht_wgsl_stmt(sht_wgsl_em_t *em, const sht_stmt_t *st);

static bool sht_is_wgsl_reserved_kw(const char *s) {
    if (!s || !s[0]) return false;
    static const char k_kw[] =
        "alias\0array\0atomic\0bitcast\0bool\0break\0case\0const\0const_assert\0"
        "continue\0continuing\0default\0diagnostic\0discard\0else\0enable\0f16\0"
        "f32\0fallthrough\0false\0fn\0for\0function\0i32\0if\0let\0loop\0"
        "mat2x2\0mat2x3\0mat2x4\0mat3x2\0mat3x3\0mat3x4\0mat4x2\0mat4x3\0mat4x4\0"
        "override\0private\0ptr\0read\0read_write\0ref\0requires\0return\0select\0"
        "storage\0struct\0switch\0true\0type\0u32\0uniform\0var\0vec2\0vec3\0"
        "vec4\0while\0workgroup\0write\0"
        "abstract\0active\0alignas\0alignof\0as\0asm\0asm_fragment\0async\0attribute\0"
        "auto\0await\0become\0cast\0catch\0class\0co_await\0co_return\0co_yield\0"
        "coherent\0column_major\0common\0compile\0compile_fragment\0concept\0const_cast\0"
        "consteval\0constexpr\0constinit\0crate\0debugger\0decltype\0delete\0demote\0"
        "demote_to_helper\0do\0dynamic_cast\0enum\0explicit\0export\0extends\0extern\0"
        "external\0filter\0final\0finally\0friend\0from\0fxgroup\0get\0goto\0groupshared\0"
        "highp\0impl\0implements\0import\0inline\0instanceof\0interface\0layout\0lowp\0"
        "macro\0macro_rules\0match\0mediump\0meta\0mod\0module\0move\0mut\0mutable\0"
        "namespace\0new\0nil\0noexcept\0noinline\0nointerpolation\0non_coherent\0"
        "noncoherent\0noperspective\0null\0nullptr\0of\0operator\0package\0packoffset\0"
        "partition\0pass\0patch\0pixelfragment\0precise\0precision\0premerge\0priv\0"
        "protected\0pub\0public\0readonly\0register\0reinterpret_cast\0require\0resource\0"
        "restrict\0self\0set\0shared\0sizeof\0smooth\0snorm\0static\0static_assert\0"
        "static_cast\0std\0subroutine\0super\0target\0template\0this\0thread_local\0"
        "throw\0trait\0try\0typedef\0typeid\0typename\0typeof\0union\0unless\0unorm\0"
        "unsafe\0unsized\0use\0using\0varying\0virtual\0volatile\0wgsl\0where\0with\0"
        "writeonly\0yield\0ubo\0fs_main\0";
    for (const char *p = k_kw; *p; p += strlen(p) + 1u) {
        if (strcmp(s, p) == 0) return true;
    }
    return false;
}

static void sht_wgsl_emit_ident(sht_sb_t *sb, const char *name) {
    if (!name) return;
    if (sht_is_wgsl_reserved_kw(name)) sht_sb_puts(sb, "_ig_");
    sht_sb_puts(sb, name);
}

static bool sht_is_logical_op(sht_tk_kind_t op) {
    return op == SHT_TK_ANDAND || op == SHT_TK_OROR;
}
static bool sht_is_bitwise_op(sht_tk_kind_t op) {
    return op == SHT_TK_AMP || op == SHT_TK_PIPE || op == SHT_TK_CARET || op == SHT_TK_SHL || op == SHT_TK_SHR;
}
static bool sht_is_rel_op(sht_tk_kind_t op) {
    return op == SHT_TK_LT || op == SHT_TK_LE || op == SHT_TK_GT || op == SHT_TK_GE ||
           op == SHT_TK_EQEQ || op == SHT_TK_NEQ;
}

static bool sht_wgsl_child_needs_parens(sht_tk_kind_t parent_op, const sht_expr_t *child, bool is_rhs) {
    if (!child || child->kind != SHT_EX_BINARY) return false;
    sht_tk_kind_t cop = child->u.binary.op;
    /* Vector == / != lowers to all(...)/any(...), which is already a call */
    if ((cop == SHT_TK_EQEQ || cop == SHT_TK_NEQ) && sht_ty_is_vec(child->u.binary.lhs->type)) return false;
    int pp = sht_bin_prec(parent_op);
    int cp = sht_bin_prec(cop);
    if (cp < pp) return true;
    if (is_rhs && cp == pp) return true;
    if (sht_is_logical_op(parent_op) && sht_is_logical_op(cop) && cop != parent_op) return true;
    if ((sht_is_bitwise_op(parent_op) || sht_is_bitwise_op(cop)) &&
        (cop != parent_op || parent_op == SHT_TK_SHL || parent_op == SHT_TK_SHR ||
         cop == SHT_TK_SHL || cop == SHT_TK_SHR)) return true;
    if (sht_is_rel_op(parent_op) && sht_is_rel_op(cop)) return true;
    return false;
}

static sht_tk_kind_t sht_compound_to_binop(sht_tk_kind_t op) {
    switch (op) {
        case SHT_TK_PLUSEQ:    return SHT_TK_PLUS;
        case SHT_TK_MINUSEQ:   return SHT_TK_MINUS;
        case SHT_TK_STAREQ:    return SHT_TK_STAR;
        case SHT_TK_SLASHEQ:   return SHT_TK_SLASH;
        case SHT_TK_PERCENTEQ: return SHT_TK_PERCENT;
        case SHT_TK_AMPEQ:     return SHT_TK_AMP;
        case SHT_TK_PIPEEQ:    return SHT_TK_PIPE;
        case SHT_TK_CARETEQ:   return SHT_TK_CARET;
        default:           return SHT_TK_EOF;
    }
}

static void sht_wgsl_emit_splat(sht_wgsl_em_t *em, const sht_expr_t *e, sht_type_t target_ty) {
    if (e->type != target_ty && sht_ty_is_vec(target_ty) && sht_ty_is_scalar(e->type)) {
        sht_sb_puts(em->sb, sht_ty_wgsl_name(target_ty));
        sht_sb_putc(em->sb, '(');
        if (sht_ty_elem(e->type) != sht_ty_elem(target_ty) && e->type != SHT_TY_ERR) {
            sht_sb_puts(em->sb, sht_ty_wgsl_name(sht_ty_elem(target_ty)));
            sht_sb_putc(em->sb, '(');
            sht_wgsl_expr(em, e, 0);
            sht_sb_putc(em->sb, ')');
        } else {
            sht_wgsl_expr(em, e, 0);
        }
        sht_sb_putc(em->sb, ')');
    } else if (e->type != target_ty && e->type != SHT_TY_ERR && sht_ty_vec_dim(e->type) == sht_ty_vec_dim(target_ty)) {
        sht_sb_puts(em->sb, sht_ty_wgsl_name(target_ty));
        sht_sb_putc(em->sb, '(');
        sht_wgsl_expr(em, e, 0);
        sht_sb_putc(em->sb, ')');
    } else {
        sht_wgsl_expr(em, e, 0);
    }
}

static void sht_wgsl_emit_cast_elem(sht_wgsl_em_t *em, const sht_expr_t *e, sht_type_t target_elem) {
    if (e->type != SHT_TY_ERR && !sht_ty_is_mat(e->type) && sht_ty_elem(e->type) != target_elem) {
        sht_type_t cast_ty = sht_ty_make_vec(target_elem, sht_ty_vec_dim(e->type));
        sht_sb_puts(em->sb, sht_ty_wgsl_name(cast_ty));
        sht_sb_putc(em->sb, '(');
        sht_wgsl_expr(em, e, 0);
        sht_sb_putc(em->sb, ')');
    } else {
        sht_wgsl_expr(em, e, 0);
    }
}

static void sht_wgsl_expr(sht_wgsl_em_t *em, const sht_expr_t *e, int parent_prec) {
    if (!e || em->depth >= SHT_MAX_RECURSION) return;
    em->depth++;
    switch (e->kind) {
        case SHT_EX_INT:   sht_sb_puts(em->sb, e->u.lit_i.text); break;
        case SHT_EX_UINT: {
            size_t ulen = strlen(e->u.lit_u.text);
            if (ulen > 0u && e->u.lit_u.text[ulen - 1u] == 'U') {
                sht_sb_putn(em->sb, e->u.lit_u.text, ulen - 1u);
                sht_sb_putc(em->sb, 'u');
            } else {
                sht_sb_puts(em->sb, e->u.lit_u.text);
            }
            break;
        }
        case SHT_EX_FLOAT: sht_sb_puts(em->sb, e->u.lit_f.text); break;
        case SHT_EX_BOOL:  sht_sb_puts(em->sb, e->u.lit_b.val ? "true" : "false"); break;
        case SHT_EX_IDENT:
            if (e->u.ident.ubo_slot >= 0) {
                sht_sb_puts(em->sb, "ubo.");
                sht_sb_puts(em->sb, e->u.ident.name);
            } else if (e->u.ident.is_varying) {
                sht_sb_puts(em->sb, e->u.ident.name);
            } else {
                sht_wgsl_emit_ident(em->sb, e->u.ident.name);
            }
            break;
        case SHT_EX_UNARY: {
            sht_tk_kind_t op = e->u.unary.op;
            if (op == SHT_TK_PLUS) { sht_wgsl_expr(em, e->u.unary.operand, parent_prec); break; }
            if (op == SHT_TK_PLUSPLUS || op == SHT_TK_MINUSMINUS) {
                /* WGSL only supports postfix `i++` / `i--` statements */
                sht_wgsl_expr(em, e->u.unary.operand, 12);
                sht_sb_puts(em->sb, sht_op_str(op));
                break;
            }
            if (op == SHT_TK_MINUS && em->sb->len > 0u && em->sb->data[em->sb->len - 1u] == '-') sht_sb_putc(em->sb, ' ');
            sht_sb_puts(em->sb, sht_op_str(op));
            sht_wgsl_expr(em, e->u.unary.operand, 11);
            break;
        }
        case SHT_EX_POSTFIX:
            sht_wgsl_expr(em, e->u.unary.operand, 12);
            sht_sb_puts(em->sb, sht_op_str(e->u.unary.op));
            break;
        case SHT_EX_INDEX:
            sht_wgsl_expr(em, e->u.idx.base, 12);
            sht_sb_putc(em->sb, '[');
            sht_wgsl_expr(em, e->u.idx.index, 0);
            sht_sb_putc(em->sb, ']');
            break;
        case SHT_EX_MEMBER:
            sht_wgsl_expr(em, e->u.mem.base, 12);
            sht_sb_putc(em->sb, '.');
            sht_sb_puts(em->sb, e->u.mem.field);
            break;
        case SHT_EX_BINARY: {
            sht_tk_kind_t op = e->u.binary.op;
            const sht_expr_t *L = e->u.binary.lhs;
            const sht_expr_t *R = e->u.binary.rhs;
            /* Vector == / != lowers to all((L)==(R)) / any((L)!=(R)) in WGSL */
            if ((op == SHT_TK_EQEQ || op == SHT_TK_NEQ) && sht_ty_is_vec(L->type)) {
                sht_sb_puts(em->sb, (op == SHT_TK_EQEQ) ? "all((" : "any((");
                sht_wgsl_expr(em, L, 0);
                sht_sb_puts(em->sb, (op == SHT_TK_EQEQ) ? ")==(" : ")!=(");
                sht_wgsl_expr(em, R, 0);
                sht_sb_puts(em->sb, "))");
                break;
            }
            int prec = sht_bin_prec(op);
            bool need_p = (parent_prec > 0 && prec <= parent_prec);
            bool splat_l = false, splat_r = false;
            sht_type_t splat_ty = SHT_TY_ERR;
            /* WGSL forbids vec op scalar / scalar op vec for +, -, scalar/vec, bitwise & modulo */
            if (op == SHT_TK_PLUS || op == SHT_TK_MINUS || op == SHT_TK_PERCENT ||
                op == SHT_TK_AMP || op == SHT_TK_PIPE || op == SHT_TK_CARET) {
                if (sht_ty_is_vec(L->type) && sht_ty_is_scalar(R->type))      { splat_r = true; splat_ty = L->type; }
                else if (sht_ty_is_scalar(L->type) && sht_ty_is_vec(R->type)) { splat_l = true; splat_ty = R->type; }
            } else if (op == SHT_TK_SLASH) {
                if (sht_ty_is_scalar(L->type) && sht_ty_is_vec(R->type))      { splat_l = true; splat_ty = R->type; }
            }
            if (need_p) sht_sb_putc(em->sb, '(');
            if (splat_l) {
                sht_wgsl_emit_splat(em, L, splat_ty);
            } else {
                bool lp = sht_wgsl_child_needs_parens(op, L, false);
                if (lp) sht_sb_putc(em->sb, '(');
                sht_wgsl_expr(em, L, 0);
                if (lp) sht_sb_putc(em->sb, ')');
            }
            sht_sb_puts(em->sb, sht_op_str(op));
            if (op == SHT_TK_SHL || op == SHT_TK_SHR) {
                /* WGSL shift count MUST be u32 (scalar LHS) or vecN<u32> (vector LHS) */
                if (sht_ty_is_vec(L->type)) {
                    sht_type_t uty = sht_ty_make_vec(SHT_TY_UINT, sht_ty_vec_dim(L->type));
                    sht_wgsl_emit_splat(em, R, uty);
                } else if (R->kind == SHT_EX_INT) {
                    sht_sb_puts(em->sb, R->u.lit_i.text);
                    sht_sb_putc(em->sb, 'u');
                } else if (R->type == SHT_TY_UINT) {
                    bool rp = sht_wgsl_child_needs_parens(op, R, true);
                    if (rp) sht_sb_putc(em->sb, '(');
                    sht_wgsl_expr(em, R, 0);
                    if (rp) sht_sb_putc(em->sb, ')');
                } else {
                    sht_sb_puts(em->sb, "u32(");
                    sht_wgsl_expr(em, R, 0);
                    sht_sb_putc(em->sb, ')');
                }
            } else if (splat_r) {
                sht_wgsl_emit_splat(em, R, splat_ty);
            } else {
                bool rp = sht_wgsl_child_needs_parens(op, R, true);
                if (rp) sht_sb_putc(em->sb, '(');
                sht_wgsl_expr(em, R, 0);
                if (rp) sht_sb_putc(em->sb, ')');
            }
            if (need_p) sht_sb_putc(em->sb, ')');
            break;
        }
        case SHT_EX_ASSIGN: {
            sht_tk_kind_t op = e->u.binary.op;
            const sht_expr_t *L = e->u.binary.lhs;
            const sht_expr_t *R = e->u.binary.rhs;
            sht_wgsl_expr(em, L, 0);
            sht_sb_puts(em->sb, sht_op_str(op));
            if ((op == SHT_TK_PLUSEQ || op == SHT_TK_MINUSEQ || op == SHT_TK_PERCENTEQ ||
                 op == SHT_TK_AMPEQ || op == SHT_TK_PIPEEQ || op == SHT_TK_CARETEQ) &&
                sht_ty_is_vec(L->type) && sht_ty_is_scalar(R->type)) {
                sht_wgsl_emit_splat(em, R, L->type);
            } else {
                sht_wgsl_expr(em, R, 0);
            }
            break;
        }
        case SHT_EX_TERNARY:
            sht_sb_puts(em->sb, "select(");
            sht_wgsl_expr(em, e->u.tern.f_br, 0);
            sht_sb_putc(em->sb, ',');
            sht_wgsl_expr(em, e->u.tern.t_br, 0);
            sht_sb_putc(em->sb, ',');
            sht_wgsl_expr(em, e->u.tern.cond, 0);
            sht_sb_putc(em->sb, ')');
            break;
        case SHT_EX_CALL: {
            const char *fn = e->u.call.name;
            size_t argc    = e->u.call.argc;
            if (e->u.call.ctor_type != SHT_TY_ERR) {
                sht_type_t ct = e->u.call.ctor_type;
                /* Single-scalar diagonal matrix constructor: mat2(s) -> mat2x2<f32>(s,0.0,0.0,s) */
                if (sht_ty_is_mat(ct) && argc == 1u && sht_ty_is_scalar(e->u.call.args[0]->type)) {
                    int mdim = sht_ty_mat_dim(ct);
                    sht_sb_puts(em->sb, sht_ty_wgsl_name(ct));
                    sht_sb_putc(em->sb, '(');
                    for (int r = 0; r < mdim; r++) {
                        for (int c = 0; c < mdim; c++) {
                            if (r > 0 || c > 0) sht_sb_putc(em->sb, ',');
                            if (r == c) sht_wgsl_emit_cast_elem(em, e->u.call.args[0], SHT_TY_FLOAT);
                            else        sht_sb_puts(em->sb, "0.0");
                        }
                    }
                    sht_sb_putc(em->sb, ')');
                    break;
                }
                sht_sb_puts(em->sb, sht_ty_wgsl_name(ct));
                sht_sb_putc(em->sb, '(');
                sht_type_t target_el = sht_ty_elem(ct);
                for (size_t k = 0u; k < argc; k++) {
                    if (k > 0u) sht_sb_putc(em->sb, ',');
                    const sht_expr_t *arg = e->u.call.args[k];
                    bool is_same_dim_vec_conv = (argc == 1u && sht_ty_is_vec(ct) &&
                                                 sht_ty_vec_dim(arg->type) == sht_ty_vec_dim(ct));
                    if ((sht_ty_is_vec(ct) || sht_ty_is_mat(ct)) && !is_same_dim_vec_conv) {
                        sht_wgsl_emit_cast_elem(em, arg, target_el);
                    } else {
                        sht_wgsl_expr(em, arg, 0);
                    }
                }
                sht_sb_putc(em->sb, ')');
                break;
            }
            if (e->u.call.is_user_fn) {
                sht_wgsl_emit_ident(em->sb, fn);
                sht_sb_putc(em->sb, '(');
                for (size_t k = 0u; k < argc; k++) {
                    if (k > 0u) sht_sb_putc(em->sb, ',');
                    sht_wgsl_expr(em, e->u.call.args[k], 0);
                }
                sht_sb_putc(em->sb, ')');
                break;
            }
            /* Mapped built-ins */
            if (strcmp(fn, "texture") == 0 && argc == 2u) {
                bool is_b = (e->u.call.args[0]->kind == SHT_EX_IDENT &&
                             e->u.call.args[0]->u.ident.name != NULL &&
                             strcmp(e->u.call.args[0]->u.ident.name, "u_image_b") == 0);
                sht_sb_puts(em->sb, is_b ? "textureSampleLevel(u_image_b,u_image_b_samp,"
                                         : "textureSampleLevel(u_image,u_image_samp,");
                sht_wgsl_expr(em, e->u.call.args[1], 0);
                sht_sb_puts(em->sb, ",0.0)");
                break;
            }
            if (strcmp(fn, "textureLod") == 0 && argc == 3u) {
                bool is_b = (e->u.call.args[0]->kind == SHT_EX_IDENT &&
                             e->u.call.args[0]->u.ident.name != NULL &&
                             strcmp(e->u.call.args[0]->u.ident.name, "u_image_b") == 0);
                sht_sb_puts(em->sb, is_b ? "textureSampleLevel(u_image_b,u_image_b_samp,"
                                         : "textureSampleLevel(u_image,u_image_samp,");
                sht_wgsl_expr(em, e->u.call.args[1], 0);
                sht_sb_putc(em->sb, ',');
                sht_wgsl_expr(em, e->u.call.args[2], 0);
                sht_sb_putc(em->sb, ')');
                break;
            }
            if (strcmp(fn, "textureSize") == 0 && argc == 2u) {
                bool is_b = (e->u.call.args[0]->kind == SHT_EX_IDENT &&
                             e->u.call.args[0]->u.ident.name != NULL &&
                             strcmp(e->u.call.args[0]->u.ident.name, "u_image_b") == 0);
                sht_sb_puts(em->sb, is_b ? "vec2<i32>(textureDimensions(u_image_b,"
                                         : "vec2<i32>(textureDimensions(u_image,");
                sht_wgsl_expr(em, e->u.call.args[1], 0);
                sht_sb_puts(em->sb, "))");
                break;
            }
            if (strcmp(fn, "mod") == 0 && argc == 2u) {
                int dm = sht_ty_vec_dim(e->type);
                if (dm == 1)      sht_sb_puts(em->sb, "_m1(");
                else if (dm == 2) sht_sb_puts(em->sb, "_m2(");
                else if (dm == 3) sht_sb_puts(em->sb, "_m3(");
                else              sht_sb_puts(em->sb, "_m4(");
                sht_wgsl_emit_splat(em, e->u.call.args[0], e->type);
                sht_sb_putc(em->sb, ',');
                sht_wgsl_emit_splat(em, e->u.call.args[1], e->type);
                sht_sb_putc(em->sb, ')');
                break;
            }
            const char *wfn = fn;
            if (strcmp(fn, "atan") == 0 && argc == 2u)    wfn = "atan2";
            else if (strcmp(fn, "inversesqrt") == 0)      wfn = "inverseSqrt";
            else if (strcmp(fn, "dFdx") == 0)             wfn = "dpdx";
            else if (strcmp(fn, "dFdy") == 0)             wfn = "dpdy";

            bool uniform_args = (strcmp(fn, "min") == 0 || strcmp(fn, "max") == 0 ||
                                 strcmp(fn, "clamp") == 0 || strcmp(fn, "step") == 0 ||
                                 strcmp(fn, "smoothstep") == 0 || strcmp(fn, "pow") == 0 ||
                                 (strcmp(fn, "atan") == 0 && argc == 2u));

            sht_sb_puts(em->sb, wfn);
            sht_sb_putc(em->sb, '(');
            for (size_t k = 0u; k < argc; k++) {
                if (k > 0u) sht_sb_putc(em->sb, ',');
                if (uniform_args && sht_ty_is_vec(e->type)) {
                    sht_wgsl_emit_splat(em, e->u.call.args[k], e->type);
                } else {
                    sht_wgsl_expr(em, e->u.call.args[k], 0);
                }
            }
            sht_sb_putc(em->sb, ')');
            break;
        }
    }
    em->depth--;
}

static bool sht_wgsl_try_emit_swizzle_assign(sht_wgsl_em_t *em, const sht_expr_t *e) {
    if (!e || e->kind != SHT_EX_ASSIGN) return false;
    const sht_expr_t *L = e->u.binary.lhs;
    const sht_expr_t *R = e->u.binary.rhs;
    if (!L || L->kind != SHT_EX_MEMBER || !L->u.mem.field) return false;
    size_t flen = strlen(L->u.mem.field);
    if (flen < 2u) return false;

    const sht_expr_t *base = L->u.mem.base;
    int bdim = sht_ty_vec_dim(base->type);
    if (bdim < 2 || bdim > 4) return false;

    int map[4] = { -1, -1, -1, -1 }; /* base component index -> index inside temp [0..flen-1] */
    for (size_t j = 0u; j < flen; j++) {
        int ix = sht_swizzle_idx(L->u.mem.field[j]);
        if (ix < 0 || ix >= bdim) return false;
        map[ix] = (int)j;
    }

    static const char k_xyzw[4] = { 'x', 'y', 'z', 'w' };
    uint32_t tid = em->tmp_id++;
    char tname[24];
    snprintf(tname, sizeof(tname), "_s%u", tid);

    /* let _sN = <rhs or (L <op> rhs)>; */
    sht_sb_puts(em->sb, "let ");
    sht_sb_puts(em->sb, tname);
    sht_sb_putc(em->sb, '=');
    sht_tk_kind_t op = e->u.binary.op;
    if (op == SHT_TK_EQ) {
        sht_wgsl_expr(em, R, 0);
    } else {
        sht_tk_kind_t bop = sht_compound_to_binop(op);
        sht_wgsl_expr(em, L, 0);
        sht_sb_puts(em->sb, sht_op_str(bop));
        if ((bop == SHT_TK_PLUS || bop == SHT_TK_MINUS || bop == SHT_TK_PERCENT ||
             bop == SHT_TK_AMP || bop == SHT_TK_PIPE || bop == SHT_TK_CARET) &&
            sht_ty_is_vec(L->type) && sht_ty_is_scalar(R->type)) {
            sht_wgsl_emit_splat(em, R, L->type);
        } else {
            sht_sb_putc(em->sb, '(');
            sht_wgsl_expr(em, R, 0);
            sht_sb_putc(em->sb, ')');
        }
    }
    sht_sb_putc(em->sb, ';');

    /* base = vecN<T>(...); */
    sht_wgsl_expr(em, base, 0);
    sht_sb_putc(em->sb, '=');
    sht_sb_puts(em->sb, sht_ty_wgsl_name(base->type));
    sht_sb_putc(em->sb, '(');
    for (int c = 0; c < bdim; c++) {
        if (c > 0) sht_sb_putc(em->sb, ',');
        if (map[c] >= 0) {
            sht_sb_puts(em->sb, tname);
            sht_sb_putc(em->sb, '.');
            sht_sb_putc(em->sb, k_xyzw[map[c]]);
        } else {
            sht_wgsl_expr(em, base, 12);
            sht_sb_putc(em->sb, '.');
            sht_sb_putc(em->sb, k_xyzw[c]);
        }
    }
    sht_sb_puts(em->sb, ");");
    return true;
}

static void sht_wgsl_stmt_as_block(sht_wgsl_em_t *em, const sht_stmt_t *st) {
    if (!st) { sht_sb_puts(em->sb, "{}"); return; }
    if (st->kind == SHT_ST_BLOCK) { sht_wgsl_stmt(em, st); return; }
    sht_sb_putc(em->sb, '{');
    sht_wgsl_stmt(em, st);
    sht_sb_putc(em->sb, '}');
}

static void sht_wgsl_decl_stmt(sht_wgsl_em_t *em, const sht_decl_t *first, bool trailing_semi) {
    for (const sht_decl_t *d = first; d; d = d->next) {
        if (d->mutated || !d->init) {
            sht_sb_puts(em->sb, "var ");
            sht_wgsl_emit_ident(em->sb, d->name);
            sht_sb_putc(em->sb, ':');
            sht_sb_puts(em->sb, sht_ty_wgsl_name(d->type));
            if (d->init) { sht_sb_putc(em->sb, '='); sht_wgsl_expr(em, d->init, 0); }
        } else {
            sht_sb_puts(em->sb, "let ");
            sht_wgsl_emit_ident(em->sb, d->name);
            sht_sb_putc(em->sb, '=');
            sht_wgsl_expr(em, d->init, 0);
        }
        if (d->next || trailing_semi) sht_sb_putc(em->sb, ';');
    }
}

static void sht_wgsl_stmt(sht_wgsl_em_t *em, const sht_stmt_t *st) {
    if (!st || em->depth >= SHT_MAX_RECURSION) return;
    em->depth++;
    switch (st->kind) {
        case SHT_ST_EMPTY: break;
        case SHT_ST_BLOCK:
            sht_sb_putc(em->sb, '{');
            for (const sht_stmt_t *c = st->u.block.first; c; c = c->next) sht_wgsl_stmt(em, c);
            sht_sb_putc(em->sb, '}');
            break;
        case SHT_ST_DECL:
            sht_wgsl_decl_stmt(em, st->u.decl.first, true);
            break;
        case SHT_ST_EXPR:
            if (em->in_main && em->prog->out_only_final_assign &&
                st->u.expr_s.expr && st->u.expr_s.expr->kind == SHT_EX_ASSIGN &&
                st->u.expr_s.expr->u.binary.lhs->kind == SHT_EX_IDENT &&
                st->u.expr_s.expr->u.binary.lhs->u.ident.is_out) {
                sht_sb_puts(em->sb, "return ");
                sht_wgsl_expr(em, st->u.expr_s.expr->u.binary.rhs, 0);
                sht_sb_putc(em->sb, ';');
                break;
            }
            if (sht_wgsl_try_emit_swizzle_assign(em, st->u.expr_s.expr)) break;
            sht_wgsl_expr(em, st->u.expr_s.expr, 0);
            sht_sb_putc(em->sb, ';');
            break;
        case SHT_ST_IF:
            sht_sb_puts(em->sb, "if(");
            sht_wgsl_expr(em, st->u.if_s.cond, 0);
            sht_sb_putc(em->sb, ')');
            sht_wgsl_stmt_as_block(em, st->u.if_s.then_s);
            if (st->u.if_s.else_s) {
                sht_sb_puts(em->sb, "else");
                if (st->u.if_s.else_s->kind == SHT_ST_IF) {
                    sht_sb_putc(em->sb, ' ');
                    sht_wgsl_stmt(em, st->u.if_s.else_s);
                } else {
                    sht_wgsl_stmt_as_block(em, st->u.if_s.else_s);
                }
            }
            break;
        case SHT_ST_FOR: {
            bool multi_decl = (st->u.for_s.init && st->u.for_s.init->kind == SHT_ST_DECL &&
                               st->u.for_s.init->u.decl.first && st->u.for_s.init->u.decl.first->next != NULL);
            if (multi_decl) {
                sht_sb_putc(em->sb, '{');
                sht_wgsl_decl_stmt(em, st->u.for_s.init->u.decl.first, true);
                sht_sb_puts(em->sb, "for(;");
            } else {
                sht_sb_puts(em->sb, "for(");
                if (st->u.for_s.init) {
                    if (st->u.for_s.init->kind == SHT_ST_DECL) sht_wgsl_decl_stmt(em, st->u.for_s.init->u.decl.first, false);
                    else if (st->u.for_s.init->kind == SHT_ST_EXPR) sht_wgsl_expr(em, st->u.for_s.init->u.expr_s.expr, 0);
                }
                sht_sb_putc(em->sb, ';');
            }
            if (st->u.for_s.cond) sht_wgsl_expr(em, st->u.for_s.cond, 0);
            sht_sb_putc(em->sb, ';');
            if (st->u.for_s.post) sht_wgsl_expr(em, st->u.for_s.post, 0);
            sht_sb_putc(em->sb, ')');
            sht_wgsl_stmt_as_block(em, st->u.for_s.body);
            if (multi_decl) sht_sb_putc(em->sb, '}');
            break;
        }
        case SHT_ST_WHILE:
            sht_sb_puts(em->sb, "while(");
            sht_wgsl_expr(em, st->u.while_s.cond, 0);
            sht_sb_putc(em->sb, ')');
            sht_wgsl_stmt_as_block(em, st->u.while_s.body);
            break;
        case SHT_ST_RETURN:
            if (em->in_main) {
                sht_sb_puts(em->sb, "return ");
                if (em->prog->out_name) sht_wgsl_emit_ident(em->sb, em->prog->out_name);
                else sht_sb_puts(em->sb, "vec4<f32>(0.0)");
                sht_sb_putc(em->sb, ';');
            } else if (st->u.ret.expr) {
                sht_sb_puts(em->sb, "return ");
                sht_wgsl_expr(em, st->u.ret.expr, 0);
                sht_sb_putc(em->sb, ';');
            } else {
                sht_sb_puts(em->sb, "return;");
            }
            break;
        case SHT_ST_DISCARD:  sht_sb_puts(em->sb, "discard;"); break;
        case SHT_ST_BREAK:    sht_sb_puts(em->sb, "break;"); break;
        case SHT_ST_CONTINUE: sht_sb_puts(em->sb, "continue;"); break;
    }
    em->depth--;
}

static void sht_emit_wgsl(const sht_prog_t *prog, sht_sb_t *out) {
    sht_sb_init(out, 4096u);
    sht_wgsl_em_t em = { .sb = out, .prog = prog, .in_main = false, .depth = 0, .tmp_id = 0u };

    if (prog->has_image) {
        sht_sb_puts(out, "@group(0) @binding(2) var u_image:texture_2d<f32>;"
                         "@group(0) @binding(3) var u_image_samp:sampler;");
    }
    if (prog->has_image_b) {
        sht_sb_puts(out, "@group(0) @binding(4) var u_image_b:texture_2d<f32>;"
                         "@group(0) @binding(5) var u_image_b_samp:sampler;");
    }
    if (prog->uses_mod[1]) sht_sb_puts(out, "fn _m1(a:f32,b:f32)->f32{return a-b*floor(a/b);}");
    if (prog->uses_mod[2]) sht_sb_puts(out, "fn _m2(a:vec2<f32>,b:vec2<f32>)->vec2<f32>{return a-b*floor(a/b);}");
    if (prog->uses_mod[3]) sht_sb_puts(out, "fn _m3(a:vec3<f32>,b:vec3<f32>)->vec3<f32>{return a-b*floor(a/b);}");
    if (prog->uses_mod[4]) sht_sb_puts(out, "fn _m4(a:vec4<f32>,b:vec4<f32>)->vec4<f32>{return a-b*floor(a/b);}");

    for (const sht_decl_t *g = prog->globals; g; g = g->next) {
        sht_sb_puts(out, "const ");
        sht_wgsl_emit_ident(out, g->name);
        sht_sb_putc(out, ':');
        sht_sb_puts(out, sht_ty_wgsl_name(g->type));
        sht_sb_putc(out, '=');
        sht_wgsl_expr(&em, g->init, 0);
        sht_sb_putc(out, ';');
    }

    for (const sht_func_t *fn = prog->funcs; fn; fn = fn->next) {
        if (fn == prog->main_fn) {
            em.in_main = true;
            sht_sb_puts(out, "@fragment fn fs_main(_i:IgShaderOut)->@location(0) vec4<f32>{");
            if (prog->uses_v_uv)        sht_sb_puts(out, "let v_uv=_i.v_uv;");
            if (prog->uses_v_local_px)  sht_sb_puts(out, "let v_local_px=_i.v_local_px;");
            if (prog->uses_v_screen_px) sht_sb_puts(out, "let v_screen_px=_i.v_screen_px;");
            if (!prog->out_only_final_assign && prog->out_name) {
                sht_sb_puts(out, "var ");
                sht_wgsl_emit_ident(out, prog->out_name);
                sht_sb_puts(out, ":vec4<f32>=vec4<f32>(0.0);");
            }
            if (fn->body) {
                for (const sht_stmt_t *st = fn->body->u.block.first; st; st = st->next) {
                    sht_wgsl_stmt(&em, st);
                }
            }
            if (!prog->out_only_final_assign) {
                sht_sb_puts(out, "return ");
                if (prog->out_name) sht_wgsl_emit_ident(out, prog->out_name);
                else sht_sb_puts(out, "vec4<f32>(0.0)");
                sht_sb_putc(out, ';');
            }
            sht_sb_putc(out, '}');
            em.in_main = false;
        } else {
            sht_sb_puts(out, "fn ");
            sht_wgsl_emit_ident(out, fn->name);
            sht_sb_putc(out, '(');
            for (size_t k = 0u; k < fn->param_count; k++) {
                if (k > 0u) sht_sb_putc(out, ',');
                if (fn->params[k].mutated) {
                    sht_sb_puts(out, "_p_");
                    sht_sb_puts(out, fn->params[k].name);
                } else {
                    sht_wgsl_emit_ident(out, fn->params[k].name);
                }
                sht_sb_putc(out, ':');
                sht_sb_puts(out, sht_ty_wgsl_name(fn->params[k].type));
            }
            sht_sb_putc(out, ')');
            if (fn->ret_type != SHT_TY_VOID) {
                sht_sb_puts(out, "->");
                sht_sb_puts(out, sht_ty_wgsl_name(fn->ret_type));
            }
            sht_sb_putc(out, '{');
            for (size_t k = 0u; k < fn->param_count; k++) {
                if (fn->params[k].mutated) {
                    sht_sb_puts(out, "var ");
                    sht_wgsl_emit_ident(out, fn->params[k].name);
                    sht_sb_puts(out, "=_p_");
                    sht_sb_puts(out, fn->params[k].name);
                    sht_sb_putc(out, ';');
                }
            }
            if (fn->body) {
                for (const sht_stmt_t *st = fn->body->u.block.first; st; st = st->next) {
                    sht_wgsl_stmt(&em, st);
                }
            }
            sht_sb_putc(out, '}');
        }
    }
}

/* ---------- 2. Minified WebGL2 GLSL ES 3.00 Emitter ---------- */

typedef struct {
    sht_sb_t         *sb;
    const sht_prog_t *prog;
    bool             in_main;
    bool             use_local_out;
    int              depth;
} sht_gl2_em_t;

static void sht_gl2_expr(sht_gl2_em_t *em, const sht_expr_t *e, int parent_prec);
static void sht_gl2_stmt(sht_gl2_em_t *em, const sht_stmt_t *st);

static void sht_gl2_expr(sht_gl2_em_t *em, const sht_expr_t *e, int parent_prec) {
    if (!e || em->depth >= SHT_MAX_RECURSION) return;
    em->depth++;
    switch (e->kind) {
        case SHT_EX_INT:   sht_sb_puts(em->sb, e->u.lit_i.text); break;
        case SHT_EX_UINT: {
            size_t ulen = strlen(e->u.lit_u.text);
            if (ulen > 0u && e->u.lit_u.text[ulen - 1u] == 'U') {
                sht_sb_putn(em->sb, e->u.lit_u.text, ulen - 1u);
                sht_sb_putc(em->sb, 'u');
            } else {
                sht_sb_puts(em->sb, e->u.lit_u.text);
            }
            break;
        }
        case SHT_EX_FLOAT: sht_sb_puts(em->sb, e->u.lit_f.text); break;
        case SHT_EX_BOOL:  sht_sb_puts(em->sb, e->u.lit_b.val ? "true" : "false"); break;
        case SHT_EX_IDENT:
            if (e->u.ident.ubo_slot >= 0 && e->u.ident.ubo_slot < 8) {
                sht_sb_printf(em->sb, "u_ubo[%d]", e->u.ident.ubo_slot);
            } else if (em->in_main && em->use_local_out && e->u.ident.is_out) {
                sht_sb_puts(em->sb, "_ig_c");
            } else {
                sht_sb_puts(em->sb, e->u.ident.name);
            }
            break;
        case SHT_EX_UNARY: {
            sht_tk_kind_t op = e->u.unary.op;
            if (op == SHT_TK_PLUS) { sht_gl2_expr(em, e->u.unary.operand, parent_prec); break; }
            if (op == SHT_TK_MINUS && em->sb->len > 0u && em->sb->data[em->sb->len - 1u] == '-') sht_sb_putc(em->sb, ' ');
            sht_sb_puts(em->sb, sht_op_str(op));
            sht_gl2_expr(em, e->u.unary.operand, 11);
            break;
        }
        case SHT_EX_POSTFIX:
            sht_gl2_expr(em, e->u.unary.operand, 12);
            sht_sb_puts(em->sb, sht_op_str(e->u.unary.op));
            break;
        case SHT_EX_INDEX:
            if (e->u.idx.base->kind == SHT_EX_IDENT && e->u.idx.base->u.ident.ubo_slot == 8) {
                if (e->u.idx.index->kind == SHT_EX_INT) {
                    sht_sb_printf(em->sb, "u_ubo[%ld]", 8L + e->u.idx.index->u.lit_i.val);
                } else if (e->u.idx.index->kind == SHT_EX_UINT) {
                    sht_sb_printf(em->sb, "u_ubo[%lu]", 8UL + e->u.idx.index->u.lit_u.val);
                } else if (e->u.idx.index->type == SHT_TY_UINT) {
                    sht_sb_puts(em->sb, "u_ubo[8+int(");
                    sht_gl2_expr(em, e->u.idx.index, 0);
                    sht_sb_puts(em->sb, ")]");
                } else {
                    sht_sb_puts(em->sb, "u_ubo[8+(");
                    sht_gl2_expr(em, e->u.idx.index, 0);
                    sht_sb_puts(em->sb, ")]");
                }
            } else {
                sht_gl2_expr(em, e->u.idx.base, 12);
                sht_sb_putc(em->sb, '[');
                sht_gl2_expr(em, e->u.idx.index, 0);
                sht_sb_putc(em->sb, ']');
            }
            break;
        case SHT_EX_MEMBER:
            sht_gl2_expr(em, e->u.mem.base, 12);
            sht_sb_putc(em->sb, '.');
            sht_sb_puts(em->sb, e->u.mem.field);
            break;
        case SHT_EX_BINARY: {
            int prec = sht_bin_prec(e->u.binary.op);
            bool need_p = (prec <= parent_prec);
            if (need_p) sht_sb_putc(em->sb, '(');
            sht_gl2_expr(em, e->u.binary.lhs, (e->u.binary.lhs->kind == SHT_EX_TERNARY) ? prec : (prec - 1));
            sht_sb_puts(em->sb, sht_op_str(e->u.binary.op));
            sht_gl2_expr(em, e->u.binary.rhs, prec);
            if (need_p) sht_sb_putc(em->sb, ')');
            break;
        }
        case SHT_EX_ASSIGN:
            if (!em->use_local_out && e->u.binary.op == SHT_TK_EQ &&
                e->u.binary.lhs->kind == SHT_EX_IDENT && e->u.binary.lhs->u.ident.is_out) {
                sht_sb_puts(em->sb, e->u.binary.lhs->u.ident.name);
                sht_sb_puts(em->sb, "=_ig_out(");
                sht_gl2_expr(em, e->u.binary.rhs, 0);
                sht_sb_putc(em->sb, ')');
            } else {
                sht_gl2_expr(em, e->u.binary.lhs, 0);
                sht_sb_puts(em->sb, sht_op_str(e->u.binary.op));
                sht_gl2_expr(em, e->u.binary.rhs, 0);
            }
            break;
        case SHT_EX_TERNARY: {
            bool need_p = (parent_prec > 0);
            if (need_p) sht_sb_putc(em->sb, '(');
            sht_gl2_expr(em, e->u.tern.cond, 1);
            sht_sb_putc(em->sb, '?');
            sht_gl2_expr(em, e->u.tern.t_br, 0);
            sht_sb_putc(em->sb, ':');
            sht_gl2_expr(em, e->u.tern.f_br, 1);
            if (need_p) sht_sb_putc(em->sb, ')');
            break;
        }
        case SHT_EX_CALL:
            sht_sb_puts(em->sb, e->u.call.name);
            sht_sb_putc(em->sb, '(');
            for (size_t k = 0u; k < e->u.call.argc; k++) {
                if (k > 0u) sht_sb_putc(em->sb, ',');
                sht_gl2_expr(em, e->u.call.args[k], 0);
            }
            sht_sb_putc(em->sb, ')');
            break;
    }
    em->depth--;
}

static void sht_gl2_decl_list(sht_gl2_em_t *em, const sht_decl_t *first, bool trailing_semi) {
    if (!first) return;
    if (first->is_const) sht_sb_puts(em->sb, "const ");
    sht_sb_puts(em->sb, sht_ty_glsl_name(first->type));
    sht_sb_putc(em->sb, ' ');
    for (const sht_decl_t *d = first; d; d = d->next) {
        if (d != first) sht_sb_putc(em->sb, ',');
        sht_sb_puts(em->sb, d->name);
        if (d->init) { sht_sb_putc(em->sb, '='); sht_gl2_expr(em, d->init, 0); }
    }
    if (trailing_semi) sht_sb_putc(em->sb, ';');
}

static void sht_gl2_stmt(sht_gl2_em_t *em, const sht_stmt_t *st) {
    if (!st || em->depth >= SHT_MAX_RECURSION) return;
    em->depth++;
    switch (st->kind) {
        case SHT_ST_EMPTY: sht_sb_putc(em->sb, ';'); break;
        case SHT_ST_BLOCK:
            sht_sb_putc(em->sb, '{');
            for (const sht_stmt_t *c = st->u.block.first; c; c = c->next) sht_gl2_stmt(em, c);
            sht_sb_putc(em->sb, '}');
            break;
        case SHT_ST_DECL:
            sht_gl2_decl_list(em, st->u.decl.first, true);
            break;
        case SHT_ST_EXPR:
            sht_gl2_expr(em, st->u.expr_s.expr, 0);
            sht_sb_putc(em->sb, ';');
            break;
        case SHT_ST_IF:
            sht_sb_puts(em->sb, "if(");
            sht_gl2_expr(em, st->u.if_s.cond, 0);
            sht_sb_putc(em->sb, ')');
            if (st->u.if_s.else_s && st->u.if_s.then_s->kind == SHT_ST_IF) {
                sht_sb_putc(em->sb, '{'); sht_gl2_stmt(em, st->u.if_s.then_s); sht_sb_putc(em->sb, '}');
            } else {
                sht_gl2_stmt(em, st->u.if_s.then_s);
            }
            if (st->u.if_s.else_s) {
                sht_sb_puts(em->sb, "else");
                if (st->u.if_s.else_s->kind != SHT_ST_BLOCK) sht_sb_putc(em->sb, ' ');
                sht_gl2_stmt(em, st->u.if_s.else_s);
            }
            break;
        case SHT_ST_FOR:
            sht_sb_puts(em->sb, "for(");
            if (st->u.for_s.init) {
                if (st->u.for_s.init->kind == SHT_ST_DECL) sht_gl2_decl_list(em, st->u.for_s.init->u.decl.first, false);
                else if (st->u.for_s.init->kind == SHT_ST_EXPR) sht_gl2_expr(em, st->u.for_s.init->u.expr_s.expr, 0);
            }
            sht_sb_putc(em->sb, ';');
            if (st->u.for_s.cond) sht_gl2_expr(em, st->u.for_s.cond, 0);
            sht_sb_putc(em->sb, ';');
            if (st->u.for_s.post) sht_gl2_expr(em, st->u.for_s.post, 0);
            sht_sb_putc(em->sb, ')');
            sht_gl2_stmt(em, st->u.for_s.body);
            break;
        case SHT_ST_WHILE:
            sht_sb_puts(em->sb, "while(");
            sht_gl2_expr(em, st->u.while_s.cond, 0);
            sht_sb_putc(em->sb, ')');
            sht_gl2_stmt(em, st->u.while_s.body);
            break;
        case SHT_ST_RETURN:
            if (em->in_main && em->use_local_out) {
                sht_sb_putc(em->sb, '{');
                sht_sb_puts(em->sb, em->prog->out_name ? em->prog->out_name : "out_color");
                sht_sb_puts(em->sb, "=_ig_out(_ig_c);return;}");
            } else if (st->u.ret.expr) {
                sht_sb_puts(em->sb, "return ");
                sht_gl2_expr(em, st->u.ret.expr, 0);
                sht_sb_putc(em->sb, ';');
            } else {
                sht_sb_puts(em->sb, "return;");
            }
            break;
        case SHT_ST_DISCARD:  sht_sb_puts(em->sb, "discard;"); break;
        case SHT_ST_BREAK:    sht_sb_puts(em->sb, "break;"); break;
        case SHT_ST_CONTINUE: sht_sb_puts(em->sb, "continue;"); break;
    }
    em->depth--;
}

static void sht_emit_webgl2(const sht_prog_t *prog, sht_sb_t *out) {
    sht_sb_init(out, 4096u);
    bool use_local = (prog->out_has_partial_write || prog->out_read);
    sht_gl2_em_t em = { .sb = out, .prog = prog, .in_main = false, .use_local_out = use_local, .depth = 0 };

    sht_sb_puts(out, "#version 300 es\nprecision highp float;precision highp int;"
                 "uniform vec4 u_ubo[32];uniform int u_linear_rt;");
    if (prog->has_image) sht_sb_puts(out, "uniform sampler2D u_image;");
    if (prog->has_image_b) sht_sb_puts(out, "uniform sampler2D u_image_b;");
    sht_sb_puts(out, "in vec2 v_uv;in vec2 v_local_px;in vec2 v_screen_px;out vec4 ");
    sht_sb_puts(out, prog->out_name ? prog->out_name : "out_color");
    sht_sb_puts(out, ";vec4 _ig_out(vec4 c){if(u_linear_rt!=0)return c;float a=c.a;"
                 "if(a<=1e-4)return vec4(0.,0.,0.,a);vec3 s=clamp(c.rgb/a,0.,1.);"
                 "vec3 r=mix(s*12.92,1.055*pow(max(s,vec3(1e-6)),vec3(1./2.4))-.055,step(vec3(.0031308),s));"
                 "return vec4(r*a,a);}");

    for (const sht_decl_t *g = prog->globals; g; g = g->next) {
        sht_sb_puts(out, "const ");
        sht_sb_puts(out, sht_ty_glsl_name(g->type));
        sht_sb_putc(out, ' ');
        sht_sb_puts(out, g->name);
        sht_sb_putc(out, '=');
        sht_gl2_expr(&em, g->init, 0);
        sht_sb_putc(out, ';');
    }

    for (const sht_func_t *fn = prog->funcs; fn; fn = fn->next) {
        sht_sb_puts(out, sht_ty_glsl_name(fn->ret_type));
        sht_sb_putc(out, ' ');
        sht_sb_puts(out, fn->name);
        sht_sb_putc(out, '(');
        for (size_t k = 0u; k < fn->param_count; k++) {
            if (k > 0u) sht_sb_putc(out, ',');
            if (fn->params[k].is_const) sht_sb_puts(out, "const ");
            sht_sb_puts(out, sht_ty_glsl_name(fn->params[k].type));
            sht_sb_putc(out, ' ');
            sht_sb_puts(out, fn->params[k].name);
        }
        sht_sb_putc(out, ')');
        if (fn == prog->main_fn && use_local) {
            em.in_main = true;
            sht_sb_puts(out, "{vec4 _ig_c=vec4(0.);");
            if (fn->body) {
                for (const sht_stmt_t *st = fn->body->u.block.first; st; st = st->next) {
                    sht_gl2_stmt(&em, st);
                }
            }
            sht_sb_puts(out, prog->out_name ? prog->out_name : "out_color");
            sht_sb_puts(out, "=_ig_out(_ig_c);}");
            em.in_main = false;
        } else {
            sht_gl2_stmt(&em, fn->body);
        }
    }
}

/* ==================== Public Pure ISO C11 Entry Points ==================== */

#if !defined(IGNI_SHADER_STANDALONE) && !defined(IGNI_SHADER_TRANSPILE_ONLY)
extern uint32_t g_ig_runtime_glsl_registered;
#endif

bool ig_shader_transpile_glsl(const char *src, size_t src_len,
                              const char *filename,
                              bool emit_backends,
                              ig_shader_transpile_result_t *out) {
#if !defined(IGNI_SHADER_STANDALONE) && !defined(IGNI_SHADER_TRANSPILE_ONLY)
    g_ig_runtime_glsl_registered = 1u;
#endif
#if defined(IG_NO_CTL) && !defined(__wasm__) && !defined(IGNI_SHADER_STANDALONE) && !defined(IGNI_SHADER_TRANSPILE_ONLY)
    emit_backends = false;
#endif
    if (!out) return false;
    memset(out, 0, sizeof(*out));

    const char *fname = (filename && filename[0]) ? filename : "<shader>";
    sht_diags_t diags;
    sht_diags_init(&diags);

    if (!src) {
        sht_diag_add(&diags, fname, 1, 1, false, "SH000", "null shader source",
                     "Provide a valid GLSL 450 fragment shader source string.");
    } else {
        sht_lex_t lx;
        sht_arena_t arena;
        sht_arena_init(&arena);
        sht_prog_t prog;
        memset(&prog, 0, sizeof(prog));

        sht_lex_source(&lx, fname, src, src_len, &diags);
        if (diags.errors == 0u && !lx.oom) {
            sht_parser_t parser = { .lx = &lx, .pos = 0u, .arena = &arena, .diags = &diags };
            sht_parse_program(&parser, &prog);
            if (diags.errors == 0u && !arena.oom) {
                sht_sema_check(&prog, fname, &diags);
            }
        }

        if (diags.errors == 0u && !lx.oom && !arena.oom) {
            if (emit_backends) {
                sht_sb_t wgsl_sb, gl2_sb;
                sht_emit_wgsl(&prog, &wgsl_sb);
                sht_emit_webgl2(&prog, &gl2_sb);
                if (wgsl_sb.oom || gl2_sb.oom) {
                    free(wgsl_sb.data);
                    free(gl2_sb.data);
                    sht_diag_add(&diags, fname, 1, 1, false, "SH000",
                                 "out of memory while emitting shader code",
                                 "Reduce shader complexity or free memory.");
                } else {
                    out->ok         = true;
                    out->wgsl       = wgsl_sb.data;
                    out->wgsl_len   = wgsl_sb.len;
                    out->webgl2     = gl2_sb.data;
                    out->webgl2_len = gl2_sb.len;
                }
            } else {
                out->ok = true;
            }
        }

        free(lx.toks);
        sht_arena_free(&arena);
    }

    out->error_count   = (uint32_t)diags.errors;
    out->warning_count = (uint32_t)diags.warnings;
    if (diags.count > 0u) {
        out->diags = (ig_shader_diag_t *)malloc(diags.count * sizeof(ig_shader_diag_t));
        if (out->diags) {
            out->diag_count = (uint32_t)diags.count;
            for (size_t i = 0u; i < diags.count; i++) {
                const sht_diag_t *src_d = &diags.items[i];
                ig_shader_diag_t *dst_d = &out->diags[i];
                memset(dst_d, 0, sizeof(*dst_d));
                dst_d->line       = (uint32_t)(src_d->line > 0 ? src_d->line : 1);
                dst_d->col        = (uint32_t)(src_d->col > 0 ? src_d->col : 1);
                dst_d->is_warning = src_d->is_warn;
                memcpy(dst_d->code, src_d->code, sizeof(dst_d->code));
                memcpy(dst_d->message, src_d->message, sizeof(dst_d->message));
                memcpy(dst_d->hint, src_d->hint, sizeof(dst_d->hint));
            }
        }
    }
    sht_diags_free(&diags);
    return out->ok;
}

void ig_shader_transpile_result_free(ig_shader_transpile_result_t *res) {
    if (!res) return;
    free(res->wgsl);
    free(res->webgl2);
    free(res->diags);
    memset(res, 0, sizeof(*res));
}

#if !defined(IGNI_SHADER_STANDALONE) && !defined(IGNI_SHADER_TRANSPILE_ONLY)
ig_shader_t ig_shader_register_glsl(ig_ctx_t *ctx, const ig_shader_desc_t *desc,
                                    char *err_buf, size_t err_cap) {
    if (err_buf && err_cap > 0u) err_buf[0] = '\0';
    if (!ctx || !desc) {
        if (err_buf && err_cap > 0u) {
            snprintf(err_buf, err_cap, "Invalid shader context or descriptor");
        }
        return IG_SHADER_NULL;
    }
#if defined(IG_NO_CTL) && !defined(__wasm__)
    return ig_shader_register(ctx, desc);
#else

    bool has_spv = (desc->spirv_words != NULL && desc->spirv_word_count > 0u) ||
                   (desc->spv_deflate != NULL && desc->spv_deflate_size > 0u);
    bool has_web = (desc->wgsl_src != NULL) ||
                   (desc->wgsl_deflate != NULL && desc->wgsl_deflate_size > 0u) ||
                   (desc->glsl_es300_src != NULL) ||
                   (desc->webgl2_deflate != NULL && desc->webgl2_deflate_size > 0u);

#if defined(__wasm__)
    (void)has_spv;
    bool needs_transpile = (!has_web && desc->glsl450_src != NULL);
#else
    bool needs_transpile = (!has_spv && !has_web && desc->glsl450_src != NULL);
#endif

    /* Deduplicate by name before transpiling so route remounts never re-transpile. */
    if (needs_transpile && desc->name && desc->name[0] != '\0') {
        ig_shader_t existing = ig_shader_find(ctx, desc->name);
        if (!ig_shader_is_null(existing)) {
            const ig_shader_desc_t *ed = ig_shader_get_desc(ctx, existing);
            if (ed) {
                bool glsl_matches = (ed->glsl450_src != NULL &&
                                     strcmp(ed->glsl450_src, desc->glsl450_src) == 0);
                bool existing_has_web = (ed->wgsl_src != NULL && ed->wgsl_src[0] != '\0') &&
                                        (ed->glsl_es300_src != NULL && ed->glsl_es300_src[0] != '\0');
#if defined(__wasm__)
                bool existing_ready = existing_has_web;
#else
                bool existing_has_spv = (ed->spirv_words != NULL && ed->spirv_word_count > 0u);
                bool existing_ready   = existing_has_spv || existing_has_web;
#endif
                if (glsl_matches && existing_ready) {
                    return existing;
                }
            }
        }
    }

    if (!needs_transpile) {
        return ig_shader_register(ctx, desc);
    }

    ig_shader_transpile_result_t tres;
    memset(&tres, 0, sizeof(tres));
    const char *fname = (desc->name && desc->name[0]) ? desc->name : "<shader>";
    bool ok = ig_shader_transpile_glsl(desc->glsl450_src, strlen(desc->glsl450_src),
                                       fname, true, &tres);
    if (!ok || tres.error_count > 0u || !tres.wgsl || !tres.webgl2) {
        if (err_buf && err_cap > 0u) {
            const ig_shader_diag_t *first_err = NULL;
            for (uint32_t i = 0u; i < tres.diag_count; i++) {
                if (!tres.diags[i].is_warning) {
                    first_err = &tres.diags[i];
                    break;
                }
            }
            if (!first_err && tres.diag_count > 0u) first_err = &tres.diags[0];
            if (first_err) {
                snprintf(err_buf, err_cap, "%s (%u:%u): %s",
                         first_err->code[0] ? first_err->code : "SH000",
                         (unsigned)first_err->line, (unsigned)first_err->col,
                         first_err->message);
            } else {
                snprintf(err_buf, err_cap, "GLSL 450 transpilation failed");
            }
        }
        ig_shader_transpile_result_free(&tres);
        return IG_SHADER_NULL;
    }

    ig_shader_desc_t tmp    = *desc;
    tmp.wgsl_src            = tres.wgsl;
    tmp.wgsl_deflate        = NULL;
    tmp.wgsl_deflate_size   = 0u;
    tmp.wgsl_raw_size       = 0u;
    tmp.glsl_es300_src      = tres.webgl2;
    tmp.webgl2_deflate      = NULL;
    tmp.webgl2_deflate_size = 0u;
    tmp.webgl2_raw_size     = 0u;

    ig_shader_t sh = ig_shader_register(ctx, &tmp);
    ig_shader_transpile_result_free(&tres);
    if (ig_shader_is_null(sh) && err_buf && err_cap > 0u) {
        snprintf(err_buf, err_cap, "Failed to register transpiled shader");
    }
    return sh;
#endif
}
#endif /* !IGNI_SHADER_STANDALONE && !IGNI_SHADER_TRANSPILE_ONLY */
