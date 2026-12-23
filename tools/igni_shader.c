/*
 * tools/igni_shader.c — Pure-C11 Single-Source Fragment Shader Linter,
 *                       Transpiler (GLSL 450 -> WGSL + WebGL2 ES 3.00 + SPIR-V),
 *                       Minifier, and RFC 1951 DEFLATE C11 Header Packer.
 *
 * Subcommands:
 *   igni shader init <out.frag>
 *   igni shader check [--json] <files...>
 *   igni shader compile [--json] <in.frag> --out <out.h> --prefix <NAME> [--no-spv] [--no-deflate]
 *
 * Zero external shader transpilers (no tint, no naga, no spirv-cross, no Python).
 * Direct fork/exec of `glslc -Os` for Vulkan SPIR-V (zero /bin/sh).
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"
#include "ig_deflate.h"
#include "ig_minipng.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* ==================== Dynamic String Builder ==================== */

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} sh_sb_t;

static void sb_init(sh_sb_t *sb, size_t cap) {
    if (cap < 256u) cap = 256u;
    sb->data = (char *)malloc(cap);
    sb->len  = 0u;
    sb->cap  = sb->data ? cap : 0u;
    if (sb->data) sb->data[0] = '\0';
}

static void sb_free(sh_sb_t *sb) {
    free(sb->data);
    sb->data = NULL;
    sb->len  = 0u;
    sb->cap  = 0u;
}

static void sb_reserve(sh_sb_t *sb, size_t extra) {
    if (sb->len + extra + 1u <= sb->cap) return;
    size_t ncap = sb->cap ? sb->cap : 256u;
    while (ncap < sb->len + extra + 1u) ncap *= 2u;
    char *nd = (char *)realloc(sb->data, ncap);
    if (!nd) return;
    sb->data = nd;
    sb->cap  = ncap;
}

static void sb_putc(sh_sb_t *sb, char c) {
    sb_reserve(sb, 1u);
    if (sb->len + 1u < sb->cap) {
        sb->data[sb->len++] = c;
        sb->data[sb->len]   = '\0';
    }
}

static void sb_putn(sh_sb_t *sb, const char *s, size_t n) {
    if (!s || n == 0u) return;
    sb_reserve(sb, n);
    if (sb->len + n < sb->cap) {
        memcpy(sb->data + sb->len, s, n);
        sb->len += n;
        sb->data[sb->len] = '\0';
    }
}

static void sb_puts(sh_sb_t *sb, const char *s) {
    if (s) sb_putn(sb, s, strlen(s));
}

static void sb_printf(sh_sb_t *sb, const char *fmt, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) sb_putn(sb, tmp, (size_t)((n < (int)sizeof(tmp)) ? n : (int)sizeof(tmp) - 1));
}

/* ==================== Arena Allocator (Zero Leaks on Parse/Check) ==================== */

typedef struct sh_arena_blk_s {
    struct sh_arena_blk_s *next;
    size_t                 used;
    size_t                 cap;
    uint8_t                data[];
} sh_arena_blk_t;

typedef struct {
    sh_arena_blk_t *head;
} sh_arena_t;

static void arena_init(sh_arena_t *a) { a->head = NULL; }

static void arena_free(sh_arena_t *a) {
    sh_arena_blk_t *cur = a->head;
    while (cur) {
        sh_arena_blk_t *nx = cur->next;
        free(cur);
        cur = nx;
    }
    a->head = NULL;
}

static void *arena_alloc(sh_arena_t *a, size_t sz) {
    sz = (sz + 7u) & ~7u;
    if (!a->head || a->head->used + sz > a->head->cap) {
        size_t cap = (sz > 32768u) ? (sz + 4096u) : 65536u;
        sh_arena_blk_t *blk = (sh_arena_blk_t *)malloc(sizeof(sh_arena_blk_t) + cap);
        if (!blk) return NULL;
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

static char *arena_strndup(sh_arena_t *a, const char *s, size_t n) {
    char *p = (char *)arena_alloc(a, n + 1u);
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
} sh_diag_t;

typedef struct {
    sh_diag_t *items;
    size_t     count;
    size_t     cap;
    size_t     errors;
    size_t     warnings;
} sh_diags_t;

static void diags_init(sh_diags_t *d) {
    memset(d, 0, sizeof(*d));
}

static void diags_free(sh_diags_t *d) {
    free(d->items);
    memset(d, 0, sizeof(*d));
}

static void diag_add(sh_diags_t *d, const char *file, int line, int col,
                     bool is_warn, const char *code,
                     const char *msg, const char *hint) {
    if (d->count >= 128u) return;
    if (d->count >= d->cap) {
        size_t ncap = d->cap ? d->cap * 2u : 16u;
        sh_diag_t *ni = (sh_diag_t *)realloc(d->items, ncap * sizeof(sh_diag_t));
        if (!ni) return;
        d->items = ni;
        d->cap   = ncap;
    }
    sh_diag_t *it = &d->items[d->count++];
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

static void json_escape_fputs(FILE *fp, const char *s) {
    fputc('"', fp);
    if (s) {
        for (const char *p = s; *p; p++) {
            unsigned char c = (unsigned char)*p;
            if (c == '"')       fputs("\\\"", fp);
            else if (c == '\\') fputs("\\\\", fp);
            else if (c == '\n') fputs("\\n", fp);
            else if (c == '\r') fputs("\\r", fp);
            else if (c == '\t') fputs("\\t", fp);
            else if (c < 0x20u) fprintf(fp, "\\u%04x", (unsigned)c);
            else                fputc((int)c, fp);
        }
    }
    fputc('"', fp);
}

static void diags_print_human(const sh_diags_t *d, FILE *fp) {
    for (size_t i = 0u; i < d->count; i++) {
        const sh_diag_t *it = &d->items[i];
        fprintf(fp, "%s:%d:%d: %s [%s]: %s\n",
                it->file, it->line, it->col,
                it->is_warn ? "warning" : "error",
                it->code, it->message);
        if (it->hint[0]) {
            fprintf(fp, "  hint: %s\n", it->hint);
        }
    }
}

static void diags_print_json_array(const sh_diags_t *d, FILE *fp) {
    fputc('[', fp);
    for (size_t i = 0u; i < d->count; i++) {
        const sh_diag_t *it = &d->items[i];
        if (i > 0u) fputc(',', fp);
        fputs("{\"file\":", fp);
        json_escape_fputs(fp, it->file);
        fprintf(fp, ",\"line\":%d,\"col\":%d,\"severity\":", it->line, it->col);
        json_escape_fputs(fp, it->is_warn ? "warning" : "error");
        fputs(",\"code\":", fp);
        json_escape_fputs(fp, it->code);
        fputs(",\"message\":", fp);
        json_escape_fputs(fp, it->message);
        fputs(",\"hint\":", fp);
        json_escape_fputs(fp, it->hint);
        fputc('}', fp);
    }
    fputc(']', fp);
}

/* ==================== Type System ==================== */

typedef enum {
    TY_ERR = 0,
    TY_VOID,
    TY_BOOL,
    TY_INT,
    TY_UINT,
    TY_FLOAT,
    TY_VEC2,
    TY_VEC3,
    TY_VEC4,
    TY_IVEC2,
    TY_IVEC3,
    TY_IVEC4,
    TY_UVEC2,
    TY_UVEC3,
    TY_UVEC4,
    TY_BVEC2,
    TY_BVEC3,
    TY_BVEC4,
    TY_MAT2,
    TY_MAT3,
    TY_MAT4
} sh_type_t;

static bool ty_is_scalar(sh_type_t t) {
    return t == TY_BOOL || t == TY_INT || t == TY_UINT || t == TY_FLOAT;
}
static bool ty_is_vec(sh_type_t t) {
    return t >= TY_VEC2 && t <= TY_BVEC4;
}
static bool ty_is_mat(sh_type_t t) {
    return t == TY_MAT2 || t == TY_MAT3 || t == TY_MAT4;
}
static int ty_vec_dim(sh_type_t t) {
    switch (t) {
        case TY_BOOL: case TY_INT: case TY_UINT: case TY_FLOAT: return 1;
        case TY_VEC2: case TY_IVEC2: case TY_UVEC2: case TY_BVEC2: return 2;
        case TY_VEC3: case TY_IVEC3: case TY_UVEC3: case TY_BVEC3: return 3;
        case TY_VEC4: case TY_IVEC4: case TY_UVEC4: case TY_BVEC4: return 4;
        default: return 0;
    }
}
static int ty_mat_dim(sh_type_t t) {
    if (t == TY_MAT2) return 2;
    if (t == TY_MAT3) return 3;
    if (t == TY_MAT4) return 4;
    return 0;
}
static sh_type_t ty_elem(sh_type_t t) {
    switch (t) {
        case TY_FLOAT: case TY_VEC2: case TY_VEC3: case TY_VEC4:
        case TY_MAT2:  case TY_MAT3: case TY_MAT4: return TY_FLOAT;
        case TY_INT:   case TY_IVEC2: case TY_IVEC3: case TY_IVEC4: return TY_INT;
        case TY_UINT:  case TY_UVEC2: case TY_UVEC3: case TY_UVEC4: return TY_UINT;
        case TY_BOOL:  case TY_BVEC2: case TY_BVEC3: case TY_BVEC4: return TY_BOOL;
        default: return TY_ERR;
    }
}
static sh_type_t ty_make_vec(sh_type_t elem, int dim) {
    if (dim == 1) return elem;
    if (elem == TY_FLOAT) return (dim == 2) ? TY_VEC2 : (dim == 3) ? TY_VEC3 : (dim == 4) ? TY_VEC4 : TY_ERR;
    if (elem == TY_INT)   return (dim == 2) ? TY_IVEC2 : (dim == 3) ? TY_IVEC3 : (dim == 4) ? TY_IVEC4 : TY_ERR;
    if (elem == TY_UINT)  return (dim == 2) ? TY_UVEC2 : (dim == 3) ? TY_UVEC3 : (dim == 4) ? TY_UVEC4 : TY_ERR;
    if (elem == TY_BOOL)  return (dim == 2) ? TY_BVEC2 : (dim == 3) ? TY_BVEC3 : (dim == 4) ? TY_BVEC4 : TY_ERR;
    return TY_ERR;
}
static const char *ty_glsl_name(sh_type_t t) {
    switch (t) {
        case TY_VOID:  return "void";
        case TY_BOOL:  return "bool";
        case TY_INT:   return "int";
        case TY_UINT:  return "uint";
        case TY_FLOAT: return "float";
        case TY_VEC2:  return "vec2";
        case TY_VEC3:  return "vec3";
        case TY_VEC4:  return "vec4";
        case TY_IVEC2: return "ivec2";
        case TY_IVEC3: return "ivec3";
        case TY_IVEC4: return "ivec4";
        case TY_UVEC2: return "uvec2";
        case TY_UVEC3: return "uvec3";
        case TY_UVEC4: return "uvec4";
        case TY_BVEC2: return "bvec2";
        case TY_BVEC3: return "bvec3";
        case TY_BVEC4: return "bvec4";
        case TY_MAT2:  return "mat2";
        case TY_MAT3:  return "mat3";
        case TY_MAT4:  return "mat4";
        default:       return "<error>";
    }
}
static const char *ty_wgsl_name(sh_type_t t) {
    switch (t) {
        case TY_VOID:  return "";
        case TY_BOOL:  return "bool";
        case TY_INT:   return "i32";
        case TY_UINT:  return "u32";
        case TY_FLOAT: return "f32";
        case TY_VEC2:  return "vec2<f32>";
        case TY_VEC3:  return "vec3<f32>";
        case TY_VEC4:  return "vec4<f32>";
        case TY_IVEC2: return "vec2<i32>";
        case TY_IVEC3: return "vec3<i32>";
        case TY_IVEC4: return "vec4<i32>";
        case TY_UVEC2: return "vec2<u32>";
        case TY_UVEC3: return "vec3<u32>";
        case TY_UVEC4: return "vec4<u32>";
        case TY_BVEC2: return "vec2<bool>";
        case TY_BVEC3: return "vec3<bool>";
        case TY_BVEC4: return "vec4<bool>";
        case TY_MAT2:  return "mat2x2<f32>";
        case TY_MAT3:  return "mat3x3<f32>";
        case TY_MAT4:  return "mat4x4<f32>";
        default:       return "f32";
    }
}

static sh_type_t parse_type_name(const char *s, size_t n) {
    if (n == 4 && memcmp(s, "void", 4) == 0)  return TY_VOID;
    if (n == 4 && memcmp(s, "bool", 4) == 0)  return TY_BOOL;
    if (n == 3 && memcmp(s, "int", 3) == 0)   return TY_INT;
    if (n == 4 && memcmp(s, "uint", 4) == 0)  return TY_UINT;
    if (n == 5 && memcmp(s, "float", 5) == 0) return TY_FLOAT;
    if (n == 4 && memcmp(s, "vec2", 4) == 0)  return TY_VEC2;
    if (n == 4 && memcmp(s, "vec3", 4) == 0)  return TY_VEC3;
    if (n == 4 && memcmp(s, "vec4", 4) == 0)  return TY_VEC4;
    if (n == 5 && memcmp(s, "ivec2", 5) == 0) return TY_IVEC2;
    if (n == 5 && memcmp(s, "ivec3", 5) == 0) return TY_IVEC3;
    if (n == 5 && memcmp(s, "ivec4", 5) == 0) return TY_IVEC4;
    if (n == 5 && memcmp(s, "uvec2", 5) == 0) return TY_UVEC2;
    if (n == 5 && memcmp(s, "uvec3", 5) == 0) return TY_UVEC3;
    if (n == 5 && memcmp(s, "uvec4", 5) == 0) return TY_UVEC4;
    if (n == 5 && memcmp(s, "bvec2", 5) == 0) return TY_BVEC2;
    if (n == 5 && memcmp(s, "bvec3", 5) == 0) return TY_BVEC3;
    if (n == 5 && memcmp(s, "bvec4", 5) == 0) return TY_BVEC4;
    if (n == 4 && memcmp(s, "mat2", 4) == 0)  return TY_MAT2;
    if (n == 4 && memcmp(s, "mat3", 4) == 0)  return TY_MAT3;
    if (n == 4 && memcmp(s, "mat4", 4) == 0)  return TY_MAT4;
    return TY_ERR;
}

/* ==================== Lexer ==================== */

typedef enum {
    TK_EOF = 0,
    TK_IDENT,
    TK_INT_LIT,
    TK_UINT_LIT,
    TK_FLOAT_LIT,
    /* Punctuators / Operators */
    TK_LPAREN, TK_RPAREN, TK_LBRACE, TK_RBRACE, TK_LBRACK, TK_RBRACK,
    TK_SEMI, TK_COMMA, TK_DOT, TK_QUEST, TK_COLON,
    TK_PLUS, TK_MINUS, TK_STAR, TK_SLASH, TK_PERCENT,
    TK_AMP, TK_PIPE, TK_CARET, TK_TILDE, TK_BANG,
    TK_LT, TK_GT, TK_EQ,
    TK_LE, TK_GE, TK_EQEQ, TK_NEQ,
    TK_ANDAND, TK_OROR,
    TK_SHL, TK_SHR,
    TK_PLUSPLUS, TK_MINUSMINUS,
    TK_PLUSEQ, TK_MINUSEQ, TK_STAREQ, TK_SLASHEQ, TK_PERCENTEQ,
    TK_AMPEQ, TK_PIPEEQ, TK_CARETEQ
} sh_tk_kind_t;

typedef struct {
    sh_tk_kind_t kind;
    const char  *text;
    size_t       len;
    int          line;
    int          col;
} sh_tok_t;

typedef struct {
    sh_tok_t   *toks;
    size_t      count;
    size_t      cap;
    const char *file;
    bool        saw_version;
    int         version_num;
    bool        version_es;
} sh_lex_t;

static void lex_push(sh_lex_t *lx, sh_tk_kind_t k, const char *txt, size_t len, int line, int col) {
    if (lx->count >= lx->cap) {
        size_t ncap = lx->cap ? lx->cap * 2u : 256u;
        sh_tok_t *nt = (sh_tok_t *)realloc(lx->toks, ncap * sizeof(sh_tok_t));
        if (!nt) return;
        lx->toks = nt;
        lx->cap  = ncap;
    }
    lx->toks[lx->count++] = (sh_tok_t){ k, txt, len, line, col };
}

static bool is_unsupported_keyword(const char *s, size_t n, const char **hint_out) {
    static const struct { const char *kw; const char *hint; } k_bad[] = {
        { "sampler1D",    "IG_SHADER_CANVAS uses pure procedural math + 512B UBO (samplers are not bound)." },
        { "sampler2D",    "IG_SHADER_CANVAS uses pure procedural math + 512B UBO (samplers are not bound)." },
        { "sampler3D",    "IG_SHADER_CANVAS uses pure procedural math + 512B UBO (samplers are not bound)." },
        { "samplerCube",  "IG_SHADER_CANVAS uses pure procedural math + 512B UBO (samplers are not bound)." },
        { "isampler2D",   "IG_SHADER_CANVAS uses pure procedural math + 512B UBO (samplers are not bound)." },
        { "usampler2D",   "IG_SHADER_CANVAS uses pure procedural math + 512B UBO (samplers are not bound)." },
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

static bool lex_source(sh_lex_t *lx, const char *file, const char *src, size_t len, sh_diags_t *diags) {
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
                diag_add(diags, file, cl, cc, false, "SH004",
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
                    diag_add(diags, file, dl, dc, false, "SH001", msg,
                             "Canonical Igni shaders are authored in Vulkan GLSL 450 (`#version 450`) and transpiled automatically to WGSL + WebGL2 ES 3.00.");
                }
            } else if (wlen == 6u && memcmp(w0, "define", 6u) == 0) {
                diag_add(diags, file, dl, dc, false, "SH002",
                         "`#define` preprocessor macros are not part of the portable Igni shader subset",
                         "Use typed `const float/int/vecN NAME = ...;` declarations instead for WebGPU WGSL portability.");
            } else {
                char dname[32];
                size_t cn = (wlen < sizeof(dname) - 1u) ? wlen : sizeof(dname) - 1u;
                memcpy(dname, w0, cn); dname[cn] = '\0';
                char msg[160];
                snprintf(msg, sizeof(msg), "unsupported preprocessor directive `#%s`", dname);
                diag_add(diags, file, dl, dc, false, "SH002", msg,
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
            if (is_unsupported_keyword(src + start, i - start, &bad_hint)) {
                char kw[64];
                size_t kn = (i - start < sizeof(kw) - 1u) ? (i - start) : sizeof(kw) - 1u;
                memcpy(kw, src + start, kn); kw[kn] = '\0';
                char msg[160];
                snprintf(msg, sizeof(msg), "non-portable GLSL construct `%s`", kw);
                diag_add(diags, file, tl, tc, false, "SH002", msg, bad_hint);
            }
            lex_push(lx, TK_IDENT, src + start, i - start, tl, tc);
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
                while (i < len && isxdigit((unsigned char)src[i])) { i++; col++; }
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
            lex_push(lx, is_float ? TK_FLOAT_LIT : (is_uint ? TK_UINT_LIT : TK_INT_LIT),
                     src + start, i - start, tl, tc);
            continue;
        }
        /* 2-char operators */
        int tl = line, tc = col;
        char n1 = (i + 1u < len) ? src[i + 1u] : '\0';
        sh_tk_kind_t k2 = TK_EOF;
        if      (c == '<' && n1 == '=') k2 = TK_LE;
        else if (c == '>' && n1 == '=') k2 = TK_GE;
        else if (c == '=' && n1 == '=') k2 = TK_EQEQ;
        else if (c == '!' && n1 == '=') k2 = TK_NEQ;
        else if (c == '&' && n1 == '&') k2 = TK_ANDAND;
        else if (c == '|' && n1 == '|') k2 = TK_OROR;
        else if (c == '<' && n1 == '<') k2 = TK_SHL;
        else if (c == '>' && n1 == '>') k2 = TK_SHR;
        else if (c == '+' && n1 == '+') k2 = TK_PLUSPLUS;
        else if (c == '-' && n1 == '-') k2 = TK_MINUSMINUS;
        else if (c == '+' && n1 == '=') k2 = TK_PLUSEQ;
        else if (c == '-' && n1 == '=') k2 = TK_MINUSEQ;
        else if (c == '*' && n1 == '=') k2 = TK_STAREQ;
        else if (c == '/' && n1 == '=') k2 = TK_SLASHEQ;
        else if (c == '%' && n1 == '=') k2 = TK_PERCENTEQ;
        else if (c == '&' && n1 == '=') k2 = TK_AMPEQ;
        else if (c == '|' && n1 == '=') k2 = TK_PIPEEQ;
        else if (c == '^' && n1 == '=') k2 = TK_CARETEQ;
        if (k2 != TK_EOF) {
            lex_push(lx, k2, src + i, 2u, tl, tc);
            i += 2u; col += 2; continue;
        }
        /* 1-char punctuators */
        sh_tk_kind_t k1 = TK_EOF;
        switch (c) {
            case '(': k1 = TK_LPAREN; break;
            case ')': k1 = TK_RPAREN; break;
            case '{': k1 = TK_LBRACE; break;
            case '}': k1 = TK_RBRACE; break;
            case '[': k1 = TK_LBRACK; break;
            case ']': k1 = TK_RBRACK; break;
            case ';': k1 = TK_SEMI; break;
            case ',': k1 = TK_COMMA; break;
            case '.': k1 = TK_DOT; break;
            case '?': k1 = TK_QUEST; break;
            case ':': k1 = TK_COLON; break;
            case '+': k1 = TK_PLUS; break;
            case '-': k1 = TK_MINUS; break;
            case '*': k1 = TK_STAR; break;
            case '/': k1 = TK_SLASH; break;
            case '%': k1 = TK_PERCENT; break;
            case '&': k1 = TK_AMP; break;
            case '|': k1 = TK_PIPE; break;
            case '^': k1 = TK_CARET; break;
            case '~': k1 = TK_TILDE; break;
            case '!': k1 = TK_BANG; break;
            case '<': k1 = TK_LT; break;
            case '>': k1 = TK_GT; break;
            case '=': k1 = TK_EQ; break;
            default: {
                char msg[96];
                snprintf(msg, sizeof(msg), "unexpected character '%c' (0x%02x)",
                         isprint((unsigned char)c) ? c : '?', (unsigned char)c);
                diag_add(diags, file, tl, tc, false, "SH004", msg, "Remove the invalid character.");
                i++; col++;
                continue;
            }
        }
        lex_push(lx, k1, src + i, 1u, tl, tc);
        i++; col++;
    }
    lex_push(lx, TK_EOF, "", 0u, line, col);
    if (!lx->saw_version) {
        diag_add(diags, file, 1, 1, false, "SH001",
                 "missing `#version 450` directive at top of shader",
                 "Add `#version 450` on line 1.");
    }
    return diags->errors == 0u;
}

/* ==================== AST Nodes ==================== */

typedef struct sh_expr_s sh_expr_t;
typedef struct sh_stmt_s sh_stmt_t;
typedef struct sh_decl_s sh_decl_t;

typedef enum {
    EX_INT,
    EX_UINT,
    EX_FLOAT,
    EX_BOOL,
    EX_IDENT,
    EX_UNARY,
    EX_POSTFIX,
    EX_BINARY,
    EX_ASSIGN,
    EX_TERNARY,
    EX_CALL,
    EX_INDEX,
    EX_MEMBER
} sh_ex_kind_t;

struct sh_expr_s {
    sh_ex_kind_t kind;
    sh_type_t    type;
    bool         is_uniform;
    int          line;
    int          col;
    union {
        struct { const char *text; long val; } lit_i;
        struct { const char *text; unsigned long val; } lit_u;
        struct { const char *text; } lit_f;
        struct { bool val; } lit_b;
        struct { const char *name; int ubo_slot; bool is_varying; bool is_out; bool is_param_ref; } ident;
        struct { sh_tk_kind_t op; sh_expr_t *operand; } unary;
        struct { sh_tk_kind_t op; sh_expr_t *lhs; sh_expr_t *rhs; } binary;
        struct { sh_expr_t *cond; sh_expr_t *t_br; sh_expr_t *f_br; } tern;
        struct { const char *name; sh_type_t ctor_type; bool is_user_fn; sh_expr_t **args; size_t argc; } call;
        struct { sh_expr_t *base; sh_expr_t *index; } idx;
        struct { sh_expr_t *base; const char *field; } mem;
    } u;
};

struct sh_decl_s {
    const char *name;
    sh_type_t   type;
    bool        is_const;
    bool        mutated;
    bool        is_uniform;
    int         line;
    int         col;
    sh_expr_t  *init;
    sh_decl_t  *next;
};

typedef enum {
    ST_BLOCK,
    ST_DECL,
    ST_IF,
    ST_FOR,
    ST_WHILE,
    ST_RETURN,
    ST_DISCARD,
    ST_BREAK,
    ST_CONTINUE,
    ST_EXPR,
    ST_EMPTY
} sh_st_kind_t;

struct sh_stmt_s {
    sh_st_kind_t kind;
    int          line;
    int          col;
    sh_stmt_t   *next;
    union {
        struct { sh_stmt_t *first; } block;
        struct { sh_decl_t *first; } decl;
        struct { sh_expr_t *cond; sh_stmt_t *then_s; sh_stmt_t *else_s; } if_s;
        struct { sh_stmt_t *init; sh_expr_t *cond; sh_expr_t *post; sh_stmt_t *body; } for_s;
        struct { sh_expr_t *cond; sh_stmt_t *body; } while_s;
        struct { sh_expr_t *expr; } ret;
        struct { sh_expr_t *expr; } expr_s;
    } u;
};

typedef struct {
    const char *name;
    sh_type_t   type;
    bool        is_const;
    bool        mutated;
    int         line;
    int         col;
} sh_param_t;

typedef struct sh_func_s {
    const char      *name;
    sh_type_t        ret_type;
    sh_param_t      *params;
    size_t           param_count;
    sh_stmt_t       *body;
    int              line;
    int              col;
    struct sh_func_s *next;
} sh_func_t;

typedef struct {
    bool        has_ubo;
    bool        has_v_uv;
    bool        has_v_local_px;
    bool        has_v_screen_px;
    bool        has_out_color;
    const char *out_name;
    sh_decl_t  *globals;
    sh_func_t  *funcs;
    sh_func_t  *main_fn;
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
} sh_prog_t;

/* ==================== Parser ==================== */

#define SH_MAX_RECURSION 128

typedef struct {
    const sh_lex_t *lx;
    size_t          pos;
    sh_arena_t     *arena;
    sh_diags_t     *diags;
    int             depth;
    bool            depth_exceeded;
} sh_parser_t;

static bool parser_diags_full(const sh_parser_t *p) {
    return p->diags && p->diags->count >= 128u;
}

static bool parser_enter(sh_parser_t *p, int line, int col) {
    if (p->depth >= SH_MAX_RECURSION) {
        if (!p->depth_exceeded) {
            p->depth_exceeded = true;
            diag_add(p->diags, p->lx->file, line, col, false, "SH004",
                     "maximum nesting/recursion depth (128) exceeded",
                     "Simplify deeply nested expressions or blocks.");
        }
        return false;
    }
    p->depth++;
    return true;
}

static void parser_leave(sh_parser_t *p) {
    if (p->depth > 0) p->depth--;
}

static const sh_tok_t *pk(const sh_parser_t *p, size_t off) {
    size_t i = p->pos + off;
    if (i >= p->lx->count) return &p->lx->toks[p->lx->count - 1u];
    return &p->lx->toks[i];
}

static const sh_tok_t *adv(sh_parser_t *p) {
    const sh_tok_t *t = pk(p, 0u);
    if (t->kind != TK_EOF) p->pos++;
    return t;
}

static bool tok_is_kw(const sh_tok_t *t, const char *kw) {
    return t->kind == TK_IDENT && strlen(kw) == t->len && memcmp(t->text, kw, t->len) == 0;
}

static bool match(sh_parser_t *p, sh_tk_kind_t k) {
    if (pk(p, 0u)->kind == k) { adv(p); return true; }
    return false;
}

static bool expect(sh_parser_t *p, sh_tk_kind_t k, const char *what) {
    if (pk(p, 0u)->kind == k) { adv(p); return true; }
    const sh_tok_t *t = pk(p, 0u);
    char msg[160];
    snprintf(msg, sizeof(msg), "expected %s before '%.*s'",
             what, (int)(t->len > 32u ? 32u : t->len), t->len ? t->text : "EOF");
    diag_add(p->diags, p->lx->file, t->line, t->col, false, "SH004", msg,
             "Check syntax near this token.");
    return false;
}

static sh_expr_t *parse_expr(sh_parser_t *p);
static sh_stmt_t *parse_stmt(sh_parser_t *p);
static sh_stmt_t *parse_block(sh_parser_t *p);

static sh_expr_t *new_expr(sh_parser_t *p, sh_ex_kind_t k, int line, int col) {
    sh_expr_t *e = (sh_expr_t *)arena_alloc(p->arena, sizeof(sh_expr_t));
    e->kind = k;
    e->line = line;
    e->col  = col;
    return e;
}

static sh_stmt_t *new_stmt(sh_parser_t *p, sh_st_kind_t k, int line, int col) {
    sh_stmt_t *s = (sh_stmt_t *)arena_alloc(p->arena, sizeof(sh_stmt_t));
    s->kind = k;
    s->line = line;
    s->col  = col;
    return s;
}

static sh_expr_t *parse_primary(sh_parser_t *p) {
    const sh_tok_t *t = pk(p, 0u);
    if (!parser_enter(p, t->line, t->col)) {
        sh_expr_t *dummy = new_expr(p, EX_FLOAT, t->line, t->col);
        dummy->u.lit_f.text = "0.0";
        dummy->type = TY_FLOAT;
        return dummy;
    }
    if (t->kind == TK_LPAREN) {
        adv(p);
        sh_expr_t *e = parse_expr(p);
        expect(p, TK_RPAREN, "')'");
        parser_leave(p);
        return e;
    }
    if (t->kind == TK_FLOAT_LIT) {
        adv(p);
        sh_expr_t *e = new_expr(p, EX_FLOAT, t->line, t->col);
        size_t flen = t->len;
        if (flen > 0u && (t->text[flen - 1u] == 'f' || t->text[flen - 1u] == 'F')) flen--;
        e->u.lit_f.text = arena_strndup(p->arena, t->text, flen);
        e->type = TY_FLOAT;
        parser_leave(p);
        return e;
    }
    if (t->kind == TK_INT_LIT) {
        adv(p);
        sh_expr_t *e = new_expr(p, EX_INT, t->line, t->col);
        e->u.lit_i.text = arena_strndup(p->arena, t->text, t->len);
        e->u.lit_i.val  = strtol(e->u.lit_i.text, NULL, 0);
        e->type = TY_INT;
        parser_leave(p);
        return e;
    }
    if (t->kind == TK_UINT_LIT) {
        adv(p);
        sh_expr_t *e = new_expr(p, EX_UINT, t->line, t->col);
        e->u.lit_u.text = arena_strndup(p->arena, t->text, t->len);
        e->u.lit_u.val  = strtoul(e->u.lit_u.text, NULL, 0);
        e->type = TY_UINT;
        parser_leave(p);
        return e;
    }
    if (tok_is_kw(t, "true") || tok_is_kw(t, "false")) {
        adv(p);
        sh_expr_t *e = new_expr(p, EX_BOOL, t->line, t->col);
        e->u.lit_b.val = (t->text[0] == 't');
        e->type = TY_BOOL;
        parser_leave(p);
        return e;
    }
    if (t->kind == TK_IDENT) {
        adv(p);
        /* Function or type constructor call */
        if (pk(p, 0u)->kind == TK_LPAREN) {
            adv(p);
            sh_expr_t *args_tmp[64];
            size_t argc = 0u;
            bool too_many_reported = false;
            if (pk(p, 0u)->kind != TK_RPAREN && pk(p, 0u)->kind != TK_EOF) {
                for (;;) {
                    if (parser_diags_full(p) || p->depth_exceeded) break;
                    size_t arg_start = p->pos;
                    sh_expr_t *arg = parse_expr(p);
                    if (argc < 64u) {
                        args_tmp[argc++] = arg;
                    } else if (!too_many_reported) {
                        too_many_reported = true;
                        diag_add(p->diags, p->lx->file, arg->line, arg->col, false, "SH004",
                                 "too many function call arguments (maximum 64)",
                                 "Pass fewer than 64 arguments to a call or constructor.");
                    }
                    if (!match(p, TK_COMMA)) break;
                    if (p->pos == arg_start) { adv(p); break; }
                }
            }
            expect(p, TK_RPAREN, "')'");
            sh_expr_t *e = new_expr(p, EX_CALL, t->line, t->col);
            e->u.call.name      = arena_strndup(p->arena, t->text, t->len);
            e->u.call.ctor_type = parse_type_name(t->text, t->len);
            e->u.call.argc      = argc;
            if (argc > 0u) {
                e->u.call.args = (sh_expr_t **)arena_alloc(p->arena, argc * sizeof(sh_expr_t *));
                memcpy(e->u.call.args, args_tmp, argc * sizeof(sh_expr_t *));
            }
            parser_leave(p);
            return e;
        }
        sh_expr_t *e = new_expr(p, EX_IDENT, t->line, t->col);
        e->u.ident.name     = arena_strndup(p->arena, t->text, t->len);
        e->u.ident.ubo_slot = -1;
        parser_leave(p);
        return e;
    }
    char msg[160];
    snprintf(msg, sizeof(msg), "unexpected token '%.*s' in expression",
             (int)(t->len > 32u ? 32u : t->len), t->len ? t->text : "EOF");
    diag_add(p->diags, p->lx->file, t->line, t->col, false, "SH004", msg,
             "Expected a literal, identifier, or parenthesized expression.");
    if (t->kind != TK_EOF && t->kind != TK_SEMI && t->kind != TK_RBRACE && t->kind != TK_RPAREN) adv(p);
    parser_leave(p);
    sh_expr_t *dummy = new_expr(p, EX_FLOAT, t->line, t->col);
    dummy->u.lit_f.text = "0.0";
    dummy->type = TY_FLOAT;
    return dummy;
}

static sh_expr_t *parse_postfix(sh_parser_t *p) {
    sh_expr_t *e = parse_primary(p);
    for (;;) {
        const sh_tok_t *t = pk(p, 0u);
        if (t->kind == TK_LBRACK) {
            adv(p);
            sh_expr_t *ix = parse_expr(p);
            expect(p, TK_RBRACK, "']'");
            sh_expr_t *n = new_expr(p, EX_INDEX, t->line, t->col);
            n->u.idx.base  = e;
            n->u.idx.index = ix;
            e = n;
        } else if (t->kind == TK_DOT) {
            adv(p);
            const sh_tok_t *f = pk(p, 0u);
            if (f->kind != TK_IDENT) {
                diag_add(p->diags, p->lx->file, f->line, f->col, false, "SH004",
                         "expected swizzle or field name after '.'", "Example: `v.xy`, `c.rgb`.");
                break;
            }
            adv(p);
            sh_expr_t *n = new_expr(p, EX_MEMBER, t->line, t->col);
            n->u.mem.base  = e;
            n->u.mem.field = arena_strndup(p->arena, f->text, f->len);
            e = n;
        } else if (t->kind == TK_PLUSPLUS || t->kind == TK_MINUSMINUS) {
            adv(p);
            sh_expr_t *n = new_expr(p, EX_POSTFIX, t->line, t->col);
            n->u.unary.op      = t->kind;
            n->u.unary.operand = e;
            e = n;
        } else {
            break;
        }
    }
    return e;
}

static sh_expr_t *parse_unary(sh_parser_t *p) {
    const sh_tok_t *t = pk(p, 0u);
    if (t->kind == TK_PLUS || t->kind == TK_MINUS || t->kind == TK_BANG ||
        t->kind == TK_TILDE || t->kind == TK_PLUSPLUS || t->kind == TK_MINUSMINUS) {
        if (!parser_enter(p, t->line, t->col)) {
            sh_expr_t *dummy = new_expr(p, EX_FLOAT, t->line, t->col);
            dummy->u.lit_f.text = "0.0";
            dummy->type = TY_FLOAT;
            return dummy;
        }
        adv(p);
        sh_expr_t *op = parse_unary(p);
        sh_expr_t *n = new_expr(p, EX_UNARY, t->line, t->col);
        n->u.unary.op      = t->kind;
        n->u.unary.operand = op;
        parser_leave(p);
        return n;
    }
    return parse_postfix(p);
}

static int bin_prec(sh_tk_kind_t k) {
    switch (k) {
        case TK_STAR: case TK_SLASH: case TK_PERCENT: return 10;
        case TK_PLUS: case TK_MINUS:                  return 9;
        case TK_SHL:  case TK_SHR:                    return 8;
        case TK_LT:   case TK_LE: case TK_GT: case TK_GE: return 7;
        case TK_EQEQ: case TK_NEQ:                    return 6;
        case TK_AMP:                                  return 5;
        case TK_CARET:                                return 4;
        case TK_PIPE:                                 return 3;
        case TK_ANDAND:                               return 2;
        case TK_OROR:                                 return 1;
        default:                                      return 0;
    }
}

static sh_expr_t *parse_bin(sh_parser_t *p, int min_prec) {
    sh_expr_t *lhs = parse_unary(p);
    for (;;) {
        const sh_tok_t *t = pk(p, 0u);
        int prec = bin_prec(t->kind);
        if (prec < min_prec) break;
        adv(p);
        sh_expr_t *rhs = parse_bin(p, prec + 1);
        sh_expr_t *n = new_expr(p, EX_BINARY, t->line, t->col);
        n->u.binary.op  = t->kind;
        n->u.binary.lhs = lhs;
        n->u.binary.rhs = rhs;
        lhs = n;
    }
    return lhs;
}

static sh_expr_t *parse_ternary(sh_parser_t *p) {
    sh_expr_t *cond = parse_bin(p, 1);
    if (pk(p, 0u)->kind == TK_QUEST) {
        const sh_tok_t *qt = adv(p);
        sh_expr_t *tb = parse_expr(p);
        expect(p, TK_COLON, "':'");
        sh_expr_t *fb = parse_ternary(p);
        sh_expr_t *n = new_expr(p, EX_TERNARY, qt->line, qt->col);
        n->u.tern.cond = cond;
        n->u.tern.t_br = tb;
        n->u.tern.f_br = fb;
        return n;
    }
    return cond;
}

static bool is_assign_op(sh_tk_kind_t k) {
    return k == TK_EQ || k == TK_PLUSEQ || k == TK_MINUSEQ || k == TK_STAREQ ||
           k == TK_SLASHEQ || k == TK_PERCENTEQ || k == TK_AMPEQ || k == TK_PIPEEQ || k == TK_CARETEQ;
}

static sh_expr_t *parse_expr(sh_parser_t *p) {
    const sh_tok_t *t = pk(p, 0u);
    if (!parser_enter(p, t->line, t->col)) {
        sh_expr_t *dummy = new_expr(p, EX_FLOAT, t->line, t->col);
        dummy->u.lit_f.text = "0.0";
        dummy->type = TY_FLOAT;
        return dummy;
    }
    sh_expr_t *lhs = parse_ternary(p);
    if (is_assign_op(pk(p, 0u)->kind)) {
        const sh_tok_t *op = adv(p);
        sh_expr_t *rhs = parse_expr(p);
        sh_expr_t *n = new_expr(p, EX_ASSIGN, op->line, op->col);
        n->u.binary.op  = op->kind;
        n->u.binary.lhs = lhs;
        n->u.binary.rhs = rhs;
        parser_leave(p);
        return n;
    }
    parser_leave(p);
    return lhs;
}

static bool looks_like_var_decl(const sh_parser_t *p) {
    size_t off = 0u;
    if (tok_is_kw(pk(p, off), "const")) off++;
    const sh_tok_t *ty = pk(p, off);
    if (ty->kind != TK_IDENT) return false;
    sh_type_t dt = parse_type_name(ty->text, ty->len);
    if (dt == TY_ERR || dt == TY_VOID) return false;
    return pk(p, off + 1u)->kind == TK_IDENT;
}

static sh_decl_t *parse_decl_list(sh_parser_t *p, bool consume_semi) {
    bool is_const = false;
    if (tok_is_kw(pk(p, 0u), "const")) { is_const = true; adv(p); }
    const sh_tok_t *ty_t = adv(p);
    sh_type_t ty = parse_type_name(ty_t->text, ty_t->len);
    sh_decl_t *head = NULL, *tail = NULL;
    for (;;) {
        const sh_tok_t *nm = pk(p, 0u);
        if (nm->kind != TK_IDENT) {
            diag_add(p->diags, p->lx->file, nm->line, nm->col, false, "SH004",
                     "expected variable name in declaration", "");
            break;
        }
        adv(p);
        sh_decl_t *d = (sh_decl_t *)arena_alloc(p->arena, sizeof(sh_decl_t));
        d->name     = arena_strndup(p->arena, nm->text, nm->len);
        d->type     = ty;
        d->is_const = is_const;
        d->line     = nm->line;
        d->col      = nm->col;
        if (match(p, TK_EQ)) {
            d->init = parse_expr(p);
        }
        if (!head) head = tail = d;
        else { tail->next = d; tail = d; }
        if (!match(p, TK_COMMA)) break;
    }
    if (consume_semi) expect(p, TK_SEMI, "';'");
    return head;
}

static sh_stmt_t *parse_block(sh_parser_t *p) {
    const sh_tok_t *lb = pk(p, 0u);
    if (!parser_enter(p, lb->line, lb->col)) {
        return new_stmt(p, ST_BLOCK, lb->line, lb->col);
    }
    expect(p, TK_LBRACE, "'{'");
    sh_stmt_t *b = new_stmt(p, ST_BLOCK, lb->line, lb->col);
    sh_stmt_t *head = NULL, *tail = NULL;
    while (pk(p, 0u)->kind != TK_RBRACE && pk(p, 0u)->kind != TK_EOF) {
        if (parser_diags_full(p) || p->depth_exceeded) break;
        size_t start_pos = p->pos;
        sh_stmt_t *s = parse_stmt(p);
        if (p->pos == start_pos) {
            adv(p);
        }
        if (!head) head = tail = s;
        else { tail->next = s; tail = s; }
    }
    if (!parser_diags_full(p) && !p->depth_exceeded) {
        expect(p, TK_RBRACE, "'}'");
    }
    b->u.block.first = head;
    parser_leave(p);
    return b;
}

static sh_stmt_t *parse_stmt(sh_parser_t *p) {
    const sh_tok_t *t = pk(p, 0u);
    if (t->kind == TK_LBRACE) return parse_block(p);
    if (!parser_enter(p, t->line, t->col)) {
        return new_stmt(p, ST_EMPTY, t->line, t->col);
    }
    if (t->kind == TK_SEMI) { adv(p); parser_leave(p); return new_stmt(p, ST_EMPTY, t->line, t->col); }
    if (tok_is_kw(t, "if")) {
        adv(p);
        expect(p, TK_LPAREN, "'('");
        sh_expr_t *cond = parse_expr(p);
        expect(p, TK_RPAREN, "')'");
        sh_stmt_t *ts = parse_stmt(p);
        sh_stmt_t *es = NULL;
        if (tok_is_kw(pk(p, 0u), "else")) { adv(p); es = parse_stmt(p); }
        sh_stmt_t *s = new_stmt(p, ST_IF, t->line, t->col);
        s->u.if_s.cond = cond; s->u.if_s.then_s = ts; s->u.if_s.else_s = es;
        parser_leave(p);
        return s;
    }
    if (tok_is_kw(t, "for")) {
        adv(p);
        expect(p, TK_LPAREN, "'('");
        sh_stmt_t *init = NULL;
        if (pk(p, 0u)->kind != TK_SEMI) {
            if (looks_like_var_decl(p)) {
                init = new_stmt(p, ST_DECL, pk(p, 0u)->line, pk(p, 0u)->col);
                init->u.decl.first = parse_decl_list(p, true);
            } else {
                init = new_stmt(p, ST_EXPR, pk(p, 0u)->line, pk(p, 0u)->col);
                init->u.expr_s.expr = parse_expr(p);
                expect(p, TK_SEMI, "';'");
            }
        } else {
            adv(p);
        }
        sh_expr_t *cond = (pk(p, 0u)->kind != TK_SEMI) ? parse_expr(p) : NULL;
        expect(p, TK_SEMI, "';'");
        sh_expr_t *post = (pk(p, 0u)->kind != TK_RPAREN) ? parse_expr(p) : NULL;
        expect(p, TK_RPAREN, "')'");
        sh_stmt_t *body = parse_stmt(p);
        sh_stmt_t *s = new_stmt(p, ST_FOR, t->line, t->col);
        s->u.for_s.init = init; s->u.for_s.cond = cond; s->u.for_s.post = post; s->u.for_s.body = body;
        parser_leave(p);
        return s;
    }
    if (tok_is_kw(t, "while")) {
        adv(p);
        expect(p, TK_LPAREN, "'('");
        sh_expr_t *cond = parse_expr(p);
        expect(p, TK_RPAREN, "')'");
        sh_stmt_t *body = parse_stmt(p);
        sh_stmt_t *s = new_stmt(p, ST_WHILE, t->line, t->col);
        s->u.while_s.cond = cond; s->u.while_s.body = body;
        parser_leave(p);
        return s;
    }
    if (tok_is_kw(t, "return")) {
        adv(p);
        sh_expr_t *e = (pk(p, 0u)->kind != TK_SEMI) ? parse_expr(p) : NULL;
        expect(p, TK_SEMI, "';'");
        sh_stmt_t *s = new_stmt(p, ST_RETURN, t->line, t->col);
        s->u.ret.expr = e;
        parser_leave(p);
        return s;
    }
    if (tok_is_kw(t, "discard")) {
        adv(p); expect(p, TK_SEMI, "';'");
        parser_leave(p);
        return new_stmt(p, ST_DISCARD, t->line, t->col);
    }
    if (tok_is_kw(t, "break")) {
        adv(p); expect(p, TK_SEMI, "';'");
        parser_leave(p);
        return new_stmt(p, ST_BREAK, t->line, t->col);
    }
    if (tok_is_kw(t, "continue")) {
        adv(p); expect(p, TK_SEMI, "';'");
        parser_leave(p);
        return new_stmt(p, ST_CONTINUE, t->line, t->col);
    }
    if (looks_like_var_decl(p)) {
        sh_stmt_t *s = new_stmt(p, ST_DECL, t->line, t->col);
        s->u.decl.first = parse_decl_list(p, true);
        parser_leave(p);
        return s;
    }
    sh_expr_t *e = parse_expr(p);
    expect(p, TK_SEMI, "';'");
    sh_stmt_t *s = new_stmt(p, ST_EXPR, t->line, t->col);
    s->u.expr_s.expr = e;
    parser_leave(p);
    return s;
}

static bool parse_layout_decl(sh_parser_t *p, sh_prog_t *prog) {
    const sh_tok_t *lt = adv(p); /* 'layout' */
    expect(p, TK_LPAREN, "'('");
    bool has_std140 = false;
    int set_val = -1, bind_val = -1, loc_val = -1;
    while (pk(p, 0u)->kind != TK_RPAREN && pk(p, 0u)->kind != TK_EOF) {
        const sh_tok_t *k = pk(p, 0u);
        if (tok_is_kw(k, "std140")) { has_std140 = true; adv(p); }
        else if (tok_is_kw(k, "set")) {
            adv(p); expect(p, TK_EQ, "'='");
            if (pk(p, 0u)->kind == TK_INT_LIT) { set_val = (int)strtol(adv(p)->text, NULL, 0); }
        } else if (tok_is_kw(k, "binding")) {
            adv(p); expect(p, TK_EQ, "'='");
            if (pk(p, 0u)->kind == TK_INT_LIT) { bind_val = (int)strtol(adv(p)->text, NULL, 0); }
        } else if (tok_is_kw(k, "location")) {
            adv(p); expect(p, TK_EQ, "'='");
            if (pk(p, 0u)->kind == TK_INT_LIT) { loc_val = (int)strtol(adv(p)->text, NULL, 0); }
        } else {
            char msg[160];
            snprintf(msg, sizeof(msg), "unsupported layout qualifier '%.*s'",
                     (int)(k->len > 32u ? 32u : k->len), k->text);
            diag_add(p->diags, p->lx->file, k->line, k->col, false, "SH002", msg,
                     "IG_SHADER_CANVAS supports `layout(std140, set = 0, binding = 0)` for the UBO and `layout(location = 0..2)` for stage I/O.");
            adv(p);
            if (match(p, TK_EQ) && pk(p, 0u)->kind != TK_COMMA && pk(p, 0u)->kind != TK_RPAREN) adv(p);
        }
        if (!match(p, TK_COMMA)) break;
    }
    expect(p, TK_RPAREN, "')'");

    if (tok_is_kw(pk(p, 0u), "uniform")) {
        adv(p);
        if (!has_std140 || set_val != 0 || bind_val != 0) {
            diag_add(p->diags, p->lx->file, lt->line, lt->col, false, "SH003",
                     "uniform block must use `layout(std140, set = 0, binding = 0)`",
                     "Use Igni's standard 512-byte UBO contract (`run igni shader init` to see the exact template).");
        }
        if (pk(p, 0u)->kind == TK_IDENT) adv(p); /* IgShaderUbo */
        expect(p, TK_LBRACE, "'{'");
        static const char *const k_ubo_fields[9] = {
            "u_rect_px", "u_clip_rect", "u_clip_radii", "u_radii",
            "u_time_dpi", "u_flags", "u_theme_bg", "u_theme_accent", "u_params"
        };
        int fidx = 0;
        while (pk(p, 0u)->kind != TK_RBRACE && pk(p, 0u)->kind != TK_EOF) {
            const sh_tok_t *ft = pk(p, 0u);
            if (!tok_is_kw(ft, "vec4")) {
                diag_add(p->diags, p->lx->file, ft->line, ft->col, false, "SH003",
                         "all IgShaderUbo fields must be `vec4` (std140 512-byte ABI)",
                         "Use `vec4 u_rect_px; ... vec4 u_params[24];`.");
            }
            adv(p);
            const sh_tok_t *fn = pk(p, 0u);
            if (fn->kind == TK_IDENT) {
                if (fidx < 9 && !tok_is_kw(fn, k_ubo_fields[fidx])) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "expected UBO field `%s` at slot %d (found `%.*s`)",
                             k_ubo_fields[fidx], fidx, (int)(fn->len > 32u ? 32u : fn->len), fn->text);
                    diag_add(p->diags, p->lx->file, fn->line, fn->col, false, "SH003", msg,
                             "Do not reorder or rename the 9 IgShaderUbo members; pass custom floats in `u_params[0..23]`.");
                }
                adv(p);
            }
            if (match(p, TK_LBRACK)) {
                const sh_tok_t *cnt = pk(p, 0u);
                if (cnt->kind != TK_INT_LIT || strtol(cnt->text, NULL, 0) != 24) {
                    diag_add(p->diags, p->lx->file, cnt->line, cnt->col, false, "SH003",
                             "`u_params` array length must be 24 (96 custom floats)",
                             "Declare `vec4 u_params[24];`.");
                }
                if (pk(p, 0u)->kind != TK_RBRACK) adv(p);
                expect(p, TK_RBRACK, "']'");
            }
            expect(p, TK_SEMI, "';'");
            fidx++;
        }
        expect(p, TK_RBRACE, "'}'");
        if (pk(p, 0u)->kind == TK_IDENT) {
            const sh_tok_t *inst = adv(p);
            diag_add(p->diags, p->lx->file, inst->line, inst->col, false, "SH003",
                     "unnamed uniform block required (remove instance name after `}`)",
                     "End the UBO with `};` and reference fields directly (`u_rect_px`, `u_params[0]`).");
        }
        expect(p, TK_SEMI, "';'");
        if (fidx != 9) {
            diag_add(p->diags, p->lx->file, lt->line, lt->col, false, "SH003",
                     "IgShaderUbo must contain all 9 standard fields (`u_rect_px`..`u_params[24]`)",
                     "Run `igni shader init` to see the exact 512-byte IgShaderUbo declaration.");
        }
        prog->has_ubo = true;
        return true;
    }

    if (tok_is_kw(pk(p, 0u), "in")) {
        adv(p);
        const sh_tok_t *ty = adv(p);
        const sh_tok_t *nm = adv(p);
        expect(p, TK_SEMI, "';'");
        if (!tok_is_kw(ty, "vec2")) {
            diag_add(p->diags, p->lx->file, ty->line, ty->col, false, "SH003",
                     "stage inputs must have type `vec2`", "Use `vec2 v_uv`, `vec2 v_local_px`, `vec2 v_screen_px`.");
        }
        if (loc_val == 0 && tok_is_kw(nm, "v_uv"))             prog->has_v_uv = true;
        else if (loc_val == 1 && tok_is_kw(nm, "v_local_px"))  prog->has_v_local_px = true;
        else if (loc_val == 2 && tok_is_kw(nm, "v_screen_px")) prog->has_v_screen_px = true;
        else {
            char msg[160];
            snprintf(msg, sizeof(msg), "invalid stage input `location = %d` name `%.*s`",
                     loc_val, (int)(nm->len > 32u ? 32u : nm->len), nm->text);
            diag_add(p->diags, p->lx->file, nm->line, nm->col, false, "SH003", msg,
                     "Valid inputs: location 0 = `v_uv`, location 1 = `v_local_px`, location 2 = `v_screen_px`.");
        }
        return true;
    }

    if (tok_is_kw(pk(p, 0u), "out")) {
        adv(p);
        const sh_tok_t *ty = adv(p);
        const sh_tok_t *nm = adv(p);
        expect(p, TK_SEMI, "';'");
        if (loc_val != 0 || !tok_is_kw(ty, "vec4") || nm->kind != TK_IDENT) {
            diag_add(p->diags, p->lx->file, ty->line, ty->col, false, "SH003",
                     "fragment output must be `layout(location = 0) out vec4 <name>;`",
                     "Example: `layout(location = 0) out vec4 out_color;`.");
        } else {
            prog->has_out_color = true;
            prog->out_name      = arena_strndup(p->arena, nm->text, nm->len);
        }
        return true;
    }

    diag_add(p->diags, p->lx->file, pk(p, 0u)->line, pk(p, 0u)->col, false, "SH003",
             "expected `uniform`, `in`, or `out` after `layout(...)`", "");
    return false;
}

static bool parse_program(sh_parser_t *p, sh_prog_t *prog) {
    memset(prog, 0, sizeof(*prog));
    sh_decl_t *g_tail = NULL;
    sh_func_t *f_tail = NULL;

    while (pk(p, 0u)->kind != TK_EOF) {
        if (parser_diags_full(p) || p->depth_exceeded) break;
        size_t top_start = p->pos;
        const sh_tok_t *t = pk(p, 0u);
        if (tok_is_kw(t, "layout")) {
            parse_layout_decl(p, prog);
            if (p->pos == top_start) adv(p);
            continue;
        }
        if (tok_is_kw(t, "precision")) {
            /* Tolerate `precision highp float;` if someone writes it */
            while (pk(p, 0u)->kind != TK_SEMI && pk(p, 0u)->kind != TK_EOF) adv(p);
            match(p, TK_SEMI);
            continue;
        }
        if (tok_is_kw(t, "const")) {
            sh_decl_t *dl = parse_decl_list(p, true);
            if (dl) {
                if (!prog->globals) prog->globals = dl;
                else g_tail->next = dl;
                g_tail = dl;
                while (g_tail->next) g_tail = g_tail->next;
            }
            if (p->pos == top_start) adv(p);
            continue;
        }
        if (tok_is_kw(t, "uniform") || tok_is_kw(t, "in") || tok_is_kw(t, "out")) {
            diag_add(p->diags, p->lx->file, t->line, t->col, false, "SH003",
                     "bare `uniform`/`in`/`out` without `layout(...)` is not allowed in Vulkan GLSL 450",
                     "Use explicit `layout(std140, set = 0, binding = 0)` / `layout(location = N)`.");
            while (pk(p, 0u)->kind != TK_SEMI && pk(p, 0u)->kind != TK_EOF) adv(p);
            match(p, TK_SEMI);
            continue;
        }
        /* Function definition */
        sh_type_t rt = parse_type_name(t->text, t->len);
        if (t->kind == TK_IDENT && rt != TY_ERR && pk(p, 1u)->kind == TK_IDENT && pk(p, 2u)->kind == TK_LPAREN) {
            adv(p);
            const sh_tok_t *fn_nm = adv(p);
            adv(p); /* '(' */
            sh_param_t ptmp[32];
            size_t pc = 0u;
            bool too_many_params = false;
            if (pk(p, 0u)->kind != TK_RPAREN && pk(p, 0u)->kind != TK_EOF) {
                for (;;) {
                    if (parser_diags_full(p) || p->depth_exceeded) break;
                    bool param_const = false;
                    for (;;) {
                        const sh_tok_t *q = pk(p, 0u);
                        if (tok_is_kw(q, "const")) { param_const = true; adv(p); }
                        else if (tok_is_kw(q, "in")) { adv(p); }
                        else if (tok_is_kw(q, "out") || tok_is_kw(q, "inout")) {
                            const sh_tok_t *qt = adv(p);
                            diag_add(p->diags, p->lx->file, qt->line, qt->col, false, "SH002",
                                     "`out`/`inout` function parameters are not part of the portable Igni shader subset",
                                     "Return a `float`/`vec2`/`vec3`/`vec4` value from the helper function instead.");
                        } else {
                            break;
                        }
                    }
                    const sh_tok_t *pt = pk(p, 0u);
                    sh_type_t pty = parse_type_name(pt->text, pt->len);
                    if (pty == TY_ERR || pty == TY_VOID) {
                        if (pty == TY_VOID && pc == 0u && pk(p, 1u)->kind == TK_RPAREN) { adv(p); break; }
                        diag_add(p->diags, p->lx->file, pt->line, pt->col, false, "SH004",
                                 "expected parameter type", "");
                        while (pk(p, 0u)->kind != TK_RPAREN && pk(p, 0u)->kind != TK_LBRACE &&
                               pk(p, 0u)->kind != TK_SEMI && pk(p, 0u)->kind != TK_EOF) adv(p);
                        break;
                    }
                    adv(p);
                    const sh_tok_t *pn = pk(p, 0u);
                    if (pn->kind != TK_IDENT) {
                        diag_add(p->diags, p->lx->file, pn->line, pn->col, false, "SH004",
                                 "expected parameter name", "");
                        while (pk(p, 0u)->kind != TK_RPAREN && pk(p, 0u)->kind != TK_LBRACE &&
                               pk(p, 0u)->kind != TK_SEMI && pk(p, 0u)->kind != TK_EOF) adv(p);
                        break;
                    }
                    adv(p);
                    if (pc < 32u) {
                        ptmp[pc].name     = arena_strndup(p->arena, pn->text, pn->len);
                        ptmp[pc].type     = pty;
                        ptmp[pc].is_const = param_const;
                        ptmp[pc].mutated  = false;
                        ptmp[pc].line     = pn->line;
                        ptmp[pc].col      = pn->col;
                        pc++;
                    } else if (!too_many_params) {
                        too_many_params = true;
                        diag_add(p->diags, p->lx->file, pn->line, pn->col, false, "SH004",
                                 "too many function parameters (maximum 32)",
                                 "Pass fewer than 32 parameters to a helper function.");
                    }
                    if (!match(p, TK_COMMA)) break;
                }
            }
            expect(p, TK_RPAREN, "')'");
            sh_func_t *fn = (sh_func_t *)arena_alloc(p->arena, sizeof(sh_func_t));
            fn->name        = arena_strndup(p->arena, fn_nm->text, fn_nm->len);
            fn->ret_type    = rt;
            fn->param_count = pc;
            fn->line        = fn_nm->line;
            fn->col         = fn_nm->col;
            if (pc > 0u) {
                fn->params = (sh_param_t *)arena_alloc(p->arena, pc * sizeof(sh_param_t));
                memcpy(fn->params, ptmp, pc * sizeof(sh_param_t));
            }
            if (match(p, TK_SEMI)) continue; /* forward declaration */
            fn->body = parse_block(p);
            if (strcmp(fn->name, "main") == 0) {
                if (rt != TY_VOID || pc != 0u) {
                    diag_add(p->diags, p->lx->file, fn->line, fn->col, false, "SH010",
                             "`main` must have signature `void main()`", "");
                }
                prog->main_fn = fn;
            }
            if (!prog->funcs) prog->funcs = f_tail = fn;
            else { f_tail->next = fn; f_tail = fn; }
            if (p->pos == top_start) adv(p);
            continue;
        }
        char msg[160];
        snprintf(msg, sizeof(msg), "unexpected top-level token '%.*s'",
                 (int)(t->len > 32u ? 32u : t->len), t->text);
        diag_add(p->diags, p->lx->file, t->line, t->col, false, "SH004", msg,
                 "Top-level items must be `layout(...)` declarations, `const` globals, or helper functions.");
        adv(p);
    }

    if (!prog->has_ubo) {
        diag_add(p->diags, p->lx->file, 1, 1, false, "SH003",
                 "missing `layout(std140, set = 0, binding = 0) uniform IgShaderUbo { ... };`",
                 "Run `igni shader init <file.frag>` to scaffold the exact Igni UBO header.");
    }
    if (!prog->has_out_color) {
        diag_add(p->diags, p->lx->file, 1, 1, false, "SH003",
                 "missing `layout(location = 0) out vec4 out_color;`",
                 "Declare `layout(location = 0) out vec4 out_color;` at top level.");
    }
    if (!prog->main_fn) {
        diag_add(p->diags, p->lx->file, 1, 1, false, "SH010",
                 "missing `void main()` fragment entrypoint",
                 "Define `void main() { ... out_color = vec4(...); }`.");
    }
    return p->diags->errors == 0u;
}

/* ==================== Semantic / Type / Mutability / Uniformity Checker ==================== */

typedef struct {
    const char *name;
    sh_type_t   type;
    bool        is_const;
    bool        is_ubo;
    int         ubo_slot;   /* 0..7 for standard vec4s, 8 for u_params[] */
    bool        is_varying;
    bool        is_out;
    bool        is_uniform;
    sh_param_t *param_ptr;
    sh_decl_t  *decl_ptr;
} sh_sym_t;

typedef struct {
    sh_sym_t    syms[512];
    size_t      count;
    size_t      scope_marks[64];
    size_t      depth;
    size_t      overflow_depth;
    sh_prog_t  *prog;
    sh_func_t  *cur_fn;
    const char *file;
    sh_diags_t *diags;
    int         non_uniform_branch_depth;
    int         rec_depth;
    bool        depth_exceeded;
} sh_sema_t;

static void sema_push_scope(sh_sema_t *s) {
    if (s->depth < 64u) s->scope_marks[s->depth++] = s->count;
    else s->overflow_depth++;
}
static void sema_pop_scope(sh_sema_t *s) {
    if (s->overflow_depth > 0u) s->overflow_depth--;
    else if (s->depth > 0u) s->count = s->scope_marks[--s->depth];
}
static bool sema_enter(sh_sema_t *s, int line, int col) {
    if (s->rec_depth >= SH_MAX_RECURSION) {
        if (!s->depth_exceeded) {
            s->depth_exceeded = true;
            diag_add(s->diags, s->file, line, col, false, "SH004",
                     "maximum semantic recursion depth (128) exceeded",
                     "Simplify deeply nested expressions or blocks.");
        }
        return false;
    }
    s->rec_depth++;
    return true;
}
static void sema_leave(sh_sema_t *s) {
    if (s->rec_depth > 0) s->rec_depth--;
}
static void sema_add(sh_sema_t *s, sh_sym_t sym) {
    if (s->count < 512u) s->syms[s->count++] = sym;
}
static sh_sym_t *sema_find(sh_sema_t *s, const char *name) {
    for (size_t i = s->count; i > 0u; i--) {
        if (strcmp(s->syms[i - 1u].name, name) == 0) return &s->syms[i - 1u];
    }
    return NULL;
}

/* Tiny Levenshtein distance for "did you mean?" hints */
static int edit_dist(const char *a, const char *b) {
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

static void suggest_ident_hint(const sh_sema_t *s, const char *name, char *out, size_t cap) {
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
        int d = edit_dist(name, s->syms[i - 1u].name);
        if (d < best_d) { best_d = d; best = s->syms[i - 1u].name; }
    }
    if (best) {
        snprintf(out, cap, "Did you mean `%s`?", best);
    } else {
        snprintf(out, cap, "Declare `%s` before use, or check Igni UBO fields (`u_rect_px`, `u_time_dpi`, `u_params[0..23]`).", name);
    }
}

static sh_type_t check_expr(sh_sema_t *s, sh_expr_t *e, bool allow_stmt_incdec);

static void mark_lvalue_mutated(sh_sema_t *s, sh_expr_t *e) {
    while (e && (e->kind == EX_MEMBER || e->kind == EX_INDEX)) {
        e = (e->kind == EX_MEMBER) ? e->u.mem.base : e->u.idx.base;
    }
    if (!e || e->kind != EX_IDENT) return;
    sh_sym_t *sym = sema_find(s, e->u.ident.name);
    if (!sym) return;
    if (sym->is_const || sym->is_ubo || sym->is_varying) {
        char msg[160];
        snprintf(msg, sizeof(msg), "cannot assign to read-only identifier `%s`", sym->name);
        diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
        return;
    }
    if (sym->param_ptr) sym->param_ptr->mutated = true;
    if (sym->decl_ptr)  sym->decl_ptr->mutated  = true;
    if (sym->is_out)    s->prog->out_write_count++;
    if (s->non_uniform_branch_depth > 0) sym->is_uniform = false;
}

static int swizzle_set(char c) {
    if (c == 'x' || c == 'y' || c == 'z' || c == 'w') return 1;
    if (c == 'r' || c == 'g' || c == 'b' || c == 'a') return 2;
    if (c == 's' || c == 't' || c == 'p' || c == 'q') return 3;
    return 0;
}
static int swizzle_idx(char c) {
    if (c == 'x' || c == 'r' || c == 's') return 0;
    if (c == 'y' || c == 'g' || c == 't') return 1;
    if (c == 'z' || c == 'b' || c == 'p') return 2;
    if (c == 'w' || c == 'a' || c == 'q') return 3;
    return -1;
}

static bool eval_const_float(const sh_expr_t *e, double *out, int depth) {
    if (!e || depth > 32) return false;
    if (e->kind == EX_FLOAT && e->u.lit_f.text) {
        *out = strtod(e->u.lit_f.text, NULL);
        return true;
    }
    if (e->kind == EX_UNARY && (e->u.unary.op == TK_PLUS || e->u.unary.op == TK_MINUS)) {
        double v = 0.0;
        if (!eval_const_float(e->u.unary.operand, &v, depth + 1)) return false;
        *out = (e->u.unary.op == TK_MINUS) ? -v : v;
        return true;
    }
    if (e->kind == EX_BINARY) {
        double a = 0.0, b = 0.0;
        if (!eval_const_float(e->u.binary.lhs, &a, depth + 1) ||
            !eval_const_float(e->u.binary.rhs, &b, depth + 1)) return false;
        if (e->u.binary.op == TK_PLUS)  { *out = a + b; return true; }
        if (e->u.binary.op == TK_MINUS) { *out = a - b; return true; }
        if (e->u.binary.op == TK_STAR)  { *out = a * b; return true; }
        if (e->u.binary.op == TK_SLASH && b != 0.0) { *out = a / b; return true; }
    }
    return false;
}

static bool lvalue_targets_out(const sh_expr_t *e) {
    while (e && (e->kind == EX_MEMBER || e->kind == EX_INDEX)) {
        e = (e->kind == EX_MEMBER) ? e->u.mem.base : e->u.idx.base;
    }
    return e && e->kind == EX_IDENT && e->u.ident.is_out;
}

static sh_type_t check_builtin_call(sh_sema_t *s, sh_expr_t *e) {
    const char *fn = e->u.call.name;
    size_t argc    = e->u.call.argc;
    sh_type_t a0 = (argc >= 1u) ? e->u.call.args[0]->type : TY_ERR;
    sh_type_t a1 = (argc >= 2u) ? e->u.call.args[1]->type : TY_ERR;
    sh_type_t a2 = (argc >= 3u) ? e->u.call.args[2]->type : TY_ERR;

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
                diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
                return TY_ERR;
            }
            if ((strcmp(fn, "dFdx") == 0 || strcmp(fn, "dFdy") == 0 || strcmp(fn, "fwidth") == 0) &&
                s->non_uniform_branch_depth > 0) {
                char msg[160];
                snprintf(msg, sizeof(msg), "`%s()` called inside non-uniform control flow (forbidden by WebGPU WGSL)", fn);
                diag_add(s->diags, s->file, e->line, e->col, false, "SH007", msg,
                         "Hoist `fwidth`/`dFdx`/`dFdy` calls above non-uniform `if`/`for` branches.");
            }
            if (strcmp(fn, "abs") == 0 || strcmp(fn, "sign") == 0) {
                if (ty_elem(a0) == TY_INT || ty_elem(a0) == TY_FLOAT) return a0;
            } else if (ty_elem(a0) == TY_FLOAT && !ty_is_mat(a0)) {
                return a0;
            }
            char msg[160];
            snprintf(msg, sizeof(msg), "invalid argument type `%s` for `%s()`", ty_glsl_name(a0), fn);
            diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "Pass a `float` or `vecN` value.");
            return TY_ERR;
        }
    }

    if (strcmp(fn, "atan") == 0) {
        if (argc == 1u && ty_elem(a0) == TY_FLOAT && !ty_is_mat(a0)) return a0;
        if (argc == 2u) {
            if (a0 == a1 && ty_elem(a0) == TY_FLOAT && !ty_is_mat(a0)) return a0;
            char msg[160];
            snprintf(msg, sizeof(msg), "invalid mixed argument types in `atan(%s, %s)`",
                     ty_glsl_name(a0), ty_glsl_name(a1));
            diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                     "GLSL/WGSL `atan(y, x)` requires matching `float` or `vecN` types for both arguments.");
            return TY_ERR;
        }
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008",
                 "`atan` expects `(x)` or `(y, x)` of float/vecN type", "");
        return TY_ERR;
    }

    if (strcmp(fn, "length") == 0) {
        if (argc == 1u && ty_elem(a0) == TY_FLOAT && !ty_is_mat(a0)) return TY_FLOAT;
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`length` expects 1 float/vecN argument", "");
        return TY_ERR;
    }
    if (strcmp(fn, "dot") == 0 || strcmp(fn, "distance") == 0) {
        if (argc == 2u && a0 == a1 && ty_elem(a0) == TY_FLOAT && !ty_is_mat(a0)) return TY_FLOAT;
        char msg[128];
        snprintf(msg, sizeof(msg), "`%s` expects 2 matching float/vecN arguments", fn);
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
        return TY_ERR;
    }
    if (strcmp(fn, "cross") == 0) {
        if (argc == 2u && a0 == TY_VEC3 && a1 == TY_VEC3) return TY_VEC3;
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`cross` expects two `vec3` arguments", "");
        return TY_ERR;
    }
    if (strcmp(fn, "reflect") == 0) {
        if (argc == 2u && a0 == a1 && ty_elem(a0) == TY_FLOAT && !ty_is_mat(a0)) return a0;
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`reflect` expects two matching float/vecN arguments", "");
        return TY_ERR;
    }
    if (strcmp(fn, "refract") == 0) {
        if (argc == 3u && a0 == a1 && a2 == TY_FLOAT && ty_elem(a0) == TY_FLOAT) return a0;
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`refract` expects `(vecN, vecN, float)`", "");
        return TY_ERR;
    }
    if (strcmp(fn, "pow") == 0) {
        if (argc != 2u) {
            char msg[128];
            snprintf(msg, sizeof(msg), "built-in `pow` expects 2 arguments (got %zu)", argc);
            diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
            return TY_ERR;
        }
        if (a0 == a1 && ty_elem(a0) == TY_FLOAT && !ty_is_mat(a0)) return a0;
        char msg[160];
        snprintf(msg, sizeof(msg), "invalid mixed argument types in `pow(%s, %s)`",
                 ty_glsl_name(a0), ty_glsl_name(a1));
        diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                 "GLSL/WGSL `pow(x, y)` requires identical `float` or `vecN` types (e.g. `pow(v, vec2(2.0))`).");
        return TY_ERR;
    }
    if (strcmp(fn, "step") == 0) {
        if (argc != 2u) {
            char msg[128];
            snprintf(msg, sizeof(msg), "built-in `step` expects 2 arguments (got %zu)", argc);
            diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
            return TY_ERR;
        }
        if (ty_elem(a0) == TY_FLOAT && ty_elem(a1) == TY_FLOAT &&
            !ty_is_mat(a0) && !ty_is_mat(a1) && (a0 == a1 || a0 == TY_FLOAT)) {
            return a1;
        }
        char msg[160];
        snprintf(msg, sizeof(msg), "invalid argument types in `step(%s, %s)`",
                 ty_glsl_name(a0), ty_glsl_name(a1));
        diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                 "GLSL `step(edge, x)` accepts `(genType, genType)` or `(float, vecN)` — never `(vecN, float)`.");
        return TY_ERR;
    }
    if (strcmp(fn, "min") == 0 || strcmp(fn, "max") == 0 || strcmp(fn, "mod") == 0) {
        if (argc != 2u) {
            char msg[128];
            snprintf(msg, sizeof(msg), "built-in `%s` expects 2 arguments (got %zu)", fn, argc);
            diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
            return TY_ERR;
        }
        sh_type_t e0 = ty_elem(a0), e1 = ty_elem(a1);
        bool mod_bad = (strcmp(fn, "mod") == 0 && e0 != TY_FLOAT);
        if (e0 != e1 || e0 == TY_ERR || e0 == TY_BOOL || mod_bad || ty_is_mat(a0) || ty_is_mat(a1)) {
            char msg[160];
            snprintf(msg, sizeof(msg), "type mismatch in `%s(%s, %s)`", fn, ty_glsl_name(a0), ty_glsl_name(a1));
            diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                     "Match element types explicitly (e.g. `0.0` instead of `0` for `float`/`vecN`).");
            return TY_ERR;
        }
        int d0 = ty_vec_dim(a0), d1 = ty_vec_dim(a1);
        if (d0 != d1 && d0 != 1 && d1 != 1) {
            diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                     "incompatible vector dimensions in binary built-in", "");
            return TY_ERR;
        }
        if (d0 == 1 && d1 > 1) {
            char msg[160];
            snprintf(msg, sizeof(msg), "invalid mixed argument order in `%s(%s, %s)`",
                     fn, ty_glsl_name(a0), ty_glsl_name(a1));
            diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                     "GLSL expects `(vecN, vecN)` or `(vecN, scalar)` — splat the first argument explicitly.");
            return TY_ERR;
        }
        sh_type_t res = (d0 >= d1) ? a0 : a1;
        if (strcmp(fn, "mod") == 0) {
            int dm = ty_vec_dim(res);
            if (dm >= 1 && dm <= 4) s->prog->uses_mod[dm] = true;
        }
        return res;
    }
    if (strcmp(fn, "clamp") == 0) {
        if (argc != 3u) {
            diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`clamp` expects 3 arguments", "");
            return TY_ERR;
        }
        sh_type_t el = ty_elem(a0);
        if (el == TY_ERR || ty_elem(a1) != el || ty_elem(a2) != el ||
            (a1 != a0 && !ty_is_scalar(a1)) || (a2 != a0 && !ty_is_scalar(a2))) {
            char msg[160];
            snprintf(msg, sizeof(msg), "type mismatch in `clamp(%s, %s, %s)`",
                     ty_glsl_name(a0), ty_glsl_name(a1), ty_glsl_name(a2));
            diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                     "Use matching float/int types (e.g. `clamp(x, 0.0, 1.0)`).");
            return TY_ERR;
        }
        return a0;
    }
    if (strcmp(fn, "mix") == 0) {
        if (argc != 3u) {
            diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`mix` expects 3 arguments", "");
            return TY_ERR;
        }
        if (a0 == a1 && ty_elem(a0) == TY_FLOAT && !ty_is_mat(a0) && (a2 == a0 || a2 == TY_FLOAT)) {
            return a0;
        }
        char msg[160];
        snprintf(msg, sizeof(msg), "type mismatch in `mix(%s, %s, %s)`",
                 ty_glsl_name(a0), ty_glsl_name(a1), ty_glsl_name(a2));
        diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                 "First two args must match (`float` or `vecN`), third arg `float` or matching `vecN`.");
        return TY_ERR;
    }
    if (strcmp(fn, "smoothstep") == 0) {
        if (argc != 3u) {
            diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`smoothstep` expects 3 arguments", "");
            return TY_ERR;
        }
        if (ty_elem(a0) == TY_FLOAT && ty_elem(a1) == TY_FLOAT && ty_elem(a2) == TY_FLOAT &&
            !ty_is_mat(a2) && (a0 == a2 || a0 == TY_FLOAT) && (a1 == a2 || a1 == TY_FLOAT)) {
            double c0 = 0.0, c1 = 0.0;
            if (eval_const_float(e->u.call.args[0], &c0, 0) &&
                eval_const_float(e->u.call.args[1], &c1, 0) && c0 >= c1) {
                diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                         "inverted or degenerate `smoothstep(edge0, edge1, x)` with `edge0 >= edge1` (undefined in GLSL/WGSL)",
                         "Use `1.0 - smoothstep(lo, hi, x)` with `lo < hi` instead.");
            }
            return a2;
        }
        char msg[160];
        snprintf(msg, sizeof(msg), "type mismatch in `smoothstep(%s, %s, %s)`",
                 ty_glsl_name(a0), ty_glsl_name(a1), ty_glsl_name(a2));
        diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                 "Use float literals (`0.0`, `1.0`) for `smoothstep` edges.");
        return TY_ERR;
    }
    if (strcmp(fn, "determinant") == 0) {
        if (argc == 1u && ty_is_mat(a0)) return TY_FLOAT;
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`determinant` expects a matrix", "");
        return TY_ERR;
    }
    if (strcmp(fn, "transpose") == 0) {
        if (argc == 1u && ty_is_mat(a0)) return a0;
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`transpose` expects a matrix", "");
        return TY_ERR;
    }
    if (strcmp(fn, "all") == 0 || strcmp(fn, "any") == 0) {
        if (argc == 1u && ty_elem(a0) == TY_BOOL && ty_is_vec(a0)) return TY_BOOL;
        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", "`all`/`any` expects a `bvecN`", "");
        return TY_ERR;
    }
    if (strcmp(fn, "texture") == 0 || strcmp(fn, "texture2D") == 0 || strcmp(fn, "texelFetch") == 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "texture sampling `%s()` is not supported in IG_SHADER_CANVAS", fn);
        diag_add(s->diags, s->file, e->line, e->col, false, "SH002", msg,
                 "Use analytical SDF / procedural noise math + `u_params[0..23]` uniforms.");
        return TY_ERR;
    }

    char msg[160];
    snprintf(msg, sizeof(msg), "undeclared function `%s`", fn);
    diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg,
             "Define helper functions above their call site, or check spelling of built-in GLSL math functions.");
    return TY_ERR;
}

static sh_type_t check_expr(sh_sema_t *s, sh_expr_t *e, bool allow_stmt_sidefx) {
    if (!e) return TY_ERR;
    if (!sema_enter(s, e->line, e->col)) { e->type = TY_ERR; return TY_ERR; }
    sh_type_t ret_ty = TY_ERR;
    switch (e->kind) {
        case EX_INT:   e->type = TY_INT;   e->is_uniform = true; ret_ty = TY_INT; break;
        case EX_UINT:  e->type = TY_UINT;  e->is_uniform = true; ret_ty = TY_UINT; break;
        case EX_FLOAT: e->type = TY_FLOAT; e->is_uniform = true; ret_ty = TY_FLOAT; break;
        case EX_BOOL:  e->type = TY_BOOL;  e->is_uniform = true; ret_ty = TY_BOOL; break;

        case EX_IDENT: {
            sh_sym_t *sym = sema_find(s, e->u.ident.name);
            if (!sym) {
                char msg[160], hint[256];
                snprintf(msg, sizeof(msg), "undeclared identifier `%s`", e->u.ident.name);
                suggest_ident_hint(s, e->u.ident.name, hint, sizeof(hint));
                diag_add(s->diags, s->file, e->line, e->col, false, "SH005", msg, hint);
                e->type = TY_ERR;
                ret_ty = TY_ERR;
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

        case EX_UNARY:
        case EX_POSTFIX: {
            sh_tk_kind_t op = e->u.unary.op;
            if ((op == TK_PLUSPLUS || op == TK_MINUSMINUS) && !allow_stmt_sidefx) {
                diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                         "`++`/`--` inside a larger expression is not valid in WebGPU WGSL",
                         "Use `i++`/`++i` only as a standalone statement or `for` loop update, or write `i + 1`.");
            }
            sh_type_t ot = check_expr(s, e->u.unary.operand, false);
            e->is_uniform = e->u.unary.operand->is_uniform;
            if (op == TK_PLUSPLUS || op == TK_MINUSMINUS) {
                mark_lvalue_mutated(s, e->u.unary.operand);
                if (ot != TY_INT && ot != TY_UINT && ot != TY_ERR) {
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "`++`/`--` requires an `int` or `uint` operand in WGSL", "");
                }
            }
            if (op == TK_BANG) {
                if (ot != TY_BOOL && ot != TY_ERR) {
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "logical `!` requires a `bool` operand", "");
                }
                e->type = TY_BOOL;
                ret_ty = TY_BOOL;
                break;
            }
            e->type = ot;
            ret_ty = ot;
            break;
        }

        case EX_BINARY: {
            sh_type_t lt = check_expr(s, e->u.binary.lhs, false);
            sh_type_t rt = check_expr(s, e->u.binary.rhs, false);
            e->is_uniform = e->u.binary.lhs->is_uniform && e->u.binary.rhs->is_uniform;
            if (lt == TY_ERR || rt == TY_ERR) { e->type = TY_ERR; ret_ty = TY_ERR; break; }
            sh_tk_kind_t op = e->u.binary.op;

            if (op == TK_ANDAND || op == TK_OROR) {
                if (lt != TY_BOOL || rt != TY_BOOL) {
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "logical `&&`/`||` requires `bool` operands", "");
                }
                e->type = TY_BOOL;
                ret_ty = TY_BOOL;
                break;
            }
            if (op == TK_LT || op == TK_LE || op == TK_GT || op == TK_GE) {
                if (!ty_is_scalar(lt) || lt != rt || lt == TY_BOOL) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "cannot compare `%s` and `%s`", ty_glsl_name(lt), ty_glsl_name(rt));
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                             "Use matching scalar types (e.g. `0.0` instead of `0` when comparing with `float`).");
                }
                e->type = TY_BOOL;
                ret_ty = TY_BOOL;
                break;
            }
            if (op == TK_EQEQ || op == TK_NEQ) {
                if (lt != rt) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "type mismatch in `==`/`!=` between `%s` and `%s`",
                             ty_glsl_name(lt), ty_glsl_name(rt));
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                             "Compare identical types explicitly.");
                } else if (ty_is_mat(lt)) {
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                             "matrix equality `==`/`!=` is not supported in WebGPU WGSL",
                             "Compare matrix columns explicitly (e.g. `m[0] == n[0] && m[1] == n[1]`).");
                }
                e->type = TY_BOOL;
                ret_ty = TY_BOOL;
                break;
            }
            if (op == TK_SHL || op == TK_SHR || op == TK_AMP || op == TK_PIPE || op == TK_CARET || op == TK_PERCENT) {
                if ((ty_elem(lt) != TY_INT && ty_elem(lt) != TY_UINT) ||
                    (op != TK_SHL && op != TK_SHR && ty_elem(lt) != ty_elem(rt)) ||
                    ((op == TK_SHL || op == TK_SHR) && ty_elem(rt) != TY_INT && ty_elem(rt) != TY_UINT)) {
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "integer bitwise/modulo operator requires matching `int`/`uint` operands",
                             "For floating-point remainder use `mod(x, y)`.");
                    e->type = TY_ERR;
                    ret_ty = TY_ERR;
                    break;
                }
                int dl = ty_vec_dim(lt), dr = ty_vec_dim(rt);
                if (dl != dr && dl != 1 && dr != 1) {
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                             "vector dimension mismatch in bitwise/shift/modulo operator", "");
                    e->type = TY_ERR;
                    ret_ty = TY_ERR;
                    break;
                }
                e->type = (dl >= dr) ? lt : rt;
                ret_ty = e->type;
                break;
            }
            /* Matrix multiplication */
            if (op == TK_STAR && (ty_is_mat(lt) || ty_is_mat(rt))) {
                if (ty_is_mat(lt) && ty_is_vec(rt) && ty_elem(rt) == TY_FLOAT && ty_mat_dim(lt) == ty_vec_dim(rt)) {
                    e->type = rt; ret_ty = rt; break;
                }
                if (ty_is_vec(lt) && ty_elem(lt) == TY_FLOAT && ty_is_mat(rt) && ty_vec_dim(lt) == ty_mat_dim(rt)) {
                    e->type = lt; ret_ty = lt; break;
                }
                if (ty_is_mat(lt) && lt == rt) { e->type = lt; ret_ty = lt; break; }
                if (ty_is_mat(lt) && rt == TY_FLOAT) { e->type = lt; ret_ty = lt; break; }
                if (lt == TY_FLOAT && ty_is_mat(rt)) { e->type = rt; ret_ty = rt; break; }
                char msg[160];
                snprintf(msg, sizeof(msg), "invalid matrix multiply `%s * %s`", ty_glsl_name(lt), ty_glsl_name(rt));
                diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
                e->type = TY_ERR; ret_ty = TY_ERR; break;
            }
            /* Arithmetic +, -, *, / */
            sh_type_t el = ty_elem(lt), er = ty_elem(rt);
            if (el != er || el == TY_BOOL || el == TY_ERR || ty_is_mat(lt) || ty_is_mat(rt)) {
                char msg[160];
                snprintf(msg, sizeof(msg), "implicit conversion / type mismatch between `%s` and `%s`",
                         ty_glsl_name(lt), ty_glsl_name(rt));
                diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                         "WebGPU WGSL forbids implicit `int` -> `float` conversion; write `1.0` or `float(x)` explicitly.");
                e->type = TY_ERR;
                ret_ty = TY_ERR;
                break;
            }
            int dl = ty_vec_dim(lt), dr = ty_vec_dim(rt);
            if (dl != dr && dl != 1 && dr != 1) {
                char msg[160];
                snprintf(msg, sizeof(msg), "vector dimension mismatch between `%s` and `%s`",
                         ty_glsl_name(lt), ty_glsl_name(rt));
                diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
                e->type = TY_ERR;
                ret_ty = TY_ERR;
                break;
            }
            e->type = (dl >= dr) ? lt : rt;
            ret_ty = e->type;
            break;
        }

        case EX_ASSIGN: {
            if (!allow_stmt_sidefx) {
                diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                         "chained or sub-expression assignment is not valid in WebGPU WGSL",
                         "Split chained assignments like `a = b = 1.0;` into separate statements: `b = 1.0; a = b;`.");
            }
            /* Track out_read carefully: LHS of `=` is a write, not a read */
            bool saved_out_read = s->prog->out_read;
            sh_type_t lt = check_expr(s, e->u.binary.lhs, false);
            bool direct_out_eq = (e->u.binary.op == TK_EQ &&
                                  e->u.binary.lhs->kind == EX_IDENT &&
                                  e->u.binary.lhs->u.ident.is_out);
            if (direct_out_eq) {
                s->prog->out_read = saved_out_read;
            } else if (lvalue_targets_out(e->u.binary.lhs)) {
                s->prog->out_has_partial_write = true;
            }
            /* Validate no duplicate components in lvalue swizzle (e.g. `c.xx = ...`) */
            if (e->u.binary.lhs->kind == EX_MEMBER && e->u.binary.lhs->u.mem.field) {
                const char *fl = e->u.binary.lhs->u.mem.field;
                unsigned mask = 0u;
                for (size_t k = 0u; fl[k]; k++) {
                    int ix = swizzle_idx(fl[k]);
                    if (ix >= 0) {
                        if (mask & (1u << (unsigned)ix)) {
                            diag_add(s->diags, s->file, e->u.binary.lhs->line, e->u.binary.lhs->col, false, "SH006",
                                     "duplicate component in lvalue swizzle assignment",
                                     "Each component in a swizzle target (e.g. `.xy`, `.rgb`) must appear at most once.");
                            break;
                        }
                        mask |= (1u << (unsigned)ix);
                    }
                }
            }
            sh_type_t rt = check_expr(s, e->u.binary.rhs, false);
            mark_lvalue_mutated(s, e->u.binary.lhs);
            e->is_uniform = e->u.binary.lhs->is_uniform && e->u.binary.rhs->is_uniform;
            if (lt == TY_ERR || rt == TY_ERR) { e->type = lt; ret_ty = lt; break; }
            if (e->u.binary.op == TK_EQ) {
                if (lt != rt) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "cannot assign `%s` to `%s`", ty_glsl_name(rt), ty_glsl_name(lt));
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                             "Match types explicitly (e.g. `1.0` or `float(x)`).");
                }
            } else {
                sh_type_t el = ty_elem(lt), er = ty_elem(rt);
                if (el != er || (!ty_is_scalar(rt) && lt != rt)) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "invalid compound assignment `%s` with `%s`",
                             ty_glsl_name(lt), ty_glsl_name(rt));
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
                }
            }
            e->type = lt;
            ret_ty = lt;
            break;
        }

        case EX_TERNARY: {
            sh_type_t ct = check_expr(s, e->u.tern.cond, false);
            sh_type_t tt = check_expr(s, e->u.tern.t_br, false);
            sh_type_t ft = check_expr(s, e->u.tern.f_br, false);
            e->is_uniform = e->u.tern.cond->is_uniform && e->u.tern.t_br->is_uniform && e->u.tern.f_br->is_uniform;
            if (ct != TY_BOOL && ct != TY_ERR) {
                diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                         "ternary condition must be `bool`", "");
            }
            if (tt != TY_ERR && ft != TY_ERR && tt != ft) {
                char msg[160];
                snprintf(msg, sizeof(msg), "ternary branches have mismatched types `%s` and `%s`",
                         ty_glsl_name(tt), ty_glsl_name(ft));
                diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                         "WGSL `select()` requires identical types on both branches.");
            }
            if (ty_is_mat(tt)) {
                diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                         "ternary `?:` on matrix types is not supported by WGSL `select()`",
                         "Use an `if / else` statement instead.");
            }
            e->type = (tt != TY_ERR) ? tt : ft;
            ret_ty = e->type;
            break;
        }

        case EX_INDEX: {
            sh_type_t bt = check_expr(s, e->u.idx.base, false);
            sh_type_t it = check_expr(s, e->u.idx.index, false);
            e->is_uniform = e->u.idx.base->is_uniform && e->u.idx.index->is_uniform;
            if (it != TY_INT && it != TY_UINT && it != TY_ERR) {
                diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                         "array/vector subscript index must be `int` or `uint`", "");
            }
            if (e->u.idx.base->kind == EX_IDENT && e->u.idx.base->u.ident.ubo_slot == 8) {
                /* u_params[i] -> vec4 */
                if (e->u.idx.index->kind == EX_INT) {
                    long iv = e->u.idx.index->u.lit_i.val;
                    if (iv < 0 || iv >= 24) {
                        char msg[128];
                        snprintf(msg, sizeof(msg), "`u_params[%ld]` is out of bounds (valid range: 0..23)", iv);
                        diag_add(s->diags, s->file, e->line, e->col, false, "SH009", msg,
                                 "Igni's UBO provides 24 custom vec4 slots (`u_params[0..23]` = 96 floats).");
                    }
                }
                e->type = TY_VEC4;
                ret_ty = TY_VEC4;
                break;
            }
            if (ty_is_vec(bt)) { e->type = ty_elem(bt); ret_ty = e->type; break; }
            if (ty_is_mat(bt)) { e->type = ty_make_vec(TY_FLOAT, ty_mat_dim(bt)); ret_ty = e->type; break; }
            e->type = TY_ERR;
            ret_ty = TY_ERR;
            break;
        }

        case EX_MEMBER: {
            sh_type_t bt = check_expr(s, e->u.mem.base, false);
            e->is_uniform = e->u.mem.base->is_uniform;
            if (bt == TY_ERR) { e->type = TY_ERR; ret_ty = TY_ERR; break; }
            if (!ty_is_vec(bt)) {
                char msg[160];
                snprintf(msg, sizeof(msg), "cannot swizzle non-vector type `%s` with `.%s`",
                         ty_glsl_name(bt), e->u.mem.field);
                diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg, "");
                e->type = TY_ERR; ret_ty = TY_ERR; break;
            }
            int bdim = ty_vec_dim(bt);
            size_t flen = strlen(e->u.mem.field);
            if (flen == 0u || flen > 4u) {
                diag_add(s->diags, s->file, e->line, e->col, false, "SH006",
                         "vector swizzle must have 1..4 components", "");
                e->type = TY_ERR; ret_ty = TY_ERR; break;
            }
            int set0 = swizzle_set(e->u.mem.field[0]);
            for (size_t k = 0u; k < flen; k++) {
                int st = swizzle_set(e->u.mem.field[k]);
                int ix = swizzle_idx(e->u.mem.field[k]);
                if (st == 0 || st != set0 || ix < 0 || ix >= bdim) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "invalid swizzle `.%s` on `%s`", e->u.mem.field, ty_glsl_name(bt));
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH006", msg,
                             "Do not mix xyzw/rgba/stpq sets or exceed vector length.");
                    e->type = TY_ERR; ret_ty = TY_ERR;
                    sema_leave(s);
                    return TY_ERR;
                }
            }
            e->type = ty_make_vec(ty_elem(bt), (int)flen);
            ret_ty = e->type;
            break;
        }

        case EX_CALL: {
            bool all_uni = true;
            for (size_t k = 0u; k < e->u.call.argc; k++) {
                check_expr(s, e->u.call.args[k], false);
                if (!e->u.call.args[k]->is_uniform) all_uni = false;
            }
            e->is_uniform = all_uni;
            /* Type constructor / cast */
            if (e->u.call.ctor_type != TY_ERR && e->u.call.ctor_type != TY_VOID) {
                sh_type_t ct = e->u.call.ctor_type;
                if (e->u.call.argc == 0u) {
                    diag_add(s->diags, s->file, e->line, e->col, false, "SH008",
                             "type constructor requires at least 1 argument", "");
                } else {
                    for (size_t k = 0u; k < e->u.call.argc; k++) {
                        sh_type_t at = e->u.call.args[k]->type;
                        if (at == TY_VOID) {
                            diag_add(s->diags, s->file, e->u.call.args[k]->line, e->u.call.args[k]->col,
                                     false, "SH006", "cannot pass `void` expression to constructor", "");
                        } else if ((ty_is_scalar(ct) || ty_is_vec(ct)) && ty_is_mat(at)) {
                            diag_add(s->diags, s->file, e->u.call.args[k]->line, e->u.call.args[k]->col,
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
            for (sh_func_t *fn = s->prog->funcs; fn; fn = fn->next) {
                if (strcmp(fn->name, e->u.call.name) == 0) {
                    found_fn = true;
                    e->u.call.is_user_fn = true;
                    if (fn == s->cur_fn) {
                        diag_add(s->diags, s->file, e->line, e->col, false, "SH007",
                                 "recursion is forbidden in GPU shaders (SPIR-V/WGSL/WebGL2)", "");
                    }
                    if (e->u.call.argc != fn->param_count) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "function `%s` expects %zu arguments (got %zu)",
                                 fn->name, fn->param_count, e->u.call.argc);
                        diag_add(s->diags, s->file, e->line, e->col, false, "SH008", msg, "");
                    } else {
                        for (size_t k = 0u; k < fn->param_count; k++) {
                            sh_type_t at = e->u.call.args[k]->type;
                            if (at != TY_ERR && at != fn->params[k].type) {
                                char msg[160];
                                snprintf(msg, sizeof(msg), "argument %zu of `%s`: expected `%s`, got `%s`",
                                         k + 1u, fn->name, ty_glsl_name(fn->params[k].type), ty_glsl_name(at));
                                diag_add(s->diags, s->file, e->u.call.args[k]->line, e->u.call.args[k]->col,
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
                e->type = check_builtin_call(s, e);
                ret_ty = e->type;
            }
            break;
        }
    }
    sema_leave(s);
    return ret_ty;
}

static void check_stmt(sh_sema_t *s, sh_stmt_t *st) {
    if (!st) return;
    if (!sema_enter(s, st->line, st->col)) return;
    switch (st->kind) {
        case ST_EMPTY:
        case ST_BREAK:
        case ST_CONTINUE:
        case ST_DISCARD:
            break;
        case ST_BLOCK:
            sema_push_scope(s);
            for (sh_stmt_t *c = st->u.block.first; c; c = c->next) check_stmt(s, c);
            sema_pop_scope(s);
            break;
        case ST_DECL:
            for (sh_decl_t *d = st->u.decl.first; d; d = d->next) {
                bool uni = (s->non_uniform_branch_depth == 0);
                if (d->init) {
                    sh_type_t it = check_expr(s, d->init, false);
                    if (it != TY_ERR && it != d->type) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "cannot initialize `%s %s` with `%s`",
                                 ty_glsl_name(d->type), d->name, ty_glsl_name(it));
                        diag_add(s->diags, s->file, d->line, d->col, false, "SH006", msg,
                                 "Use explicit float literals (`0.0`, `1.0`) or `float(...)` casts.");
                    }
                    uni = uni && d->init->is_uniform;
                } else {
                    d->mutated = true; /* uninitialized decl must be `var` in WGSL */
                }
                d->is_uniform = uni;
                sema_add(s, (sh_sym_t){
                    .name = d->name, .type = d->type, .is_const = d->is_const,
                    .is_uniform = uni, .decl_ptr = d
                });
            }
            break;
        case ST_EXPR:
            check_expr(s, st->u.expr_s.expr, true);
            break;
        case ST_IF: {
            sh_type_t ct = check_expr(s, st->u.if_s.cond, false);
            if (ct != TY_BOOL && ct != TY_ERR) {
                diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                         "`if` condition must be `bool`", "");
            }
            bool non_uni = !st->u.if_s.cond->is_uniform;
            if (non_uni) s->non_uniform_branch_depth++;
            check_stmt(s, st->u.if_s.then_s);
            if (st->u.if_s.else_s) check_stmt(s, st->u.if_s.else_s);
            if (non_uni) s->non_uniform_branch_depth--;
            break;
        }
        case ST_FOR: {
            sema_push_scope(s);
            if (st->u.for_s.init) check_stmt(s, st->u.for_s.init);
            bool non_uni = false;
            if (st->u.for_s.cond) {
                sh_type_t ct = check_expr(s, st->u.for_s.cond, false);
                if (ct != TY_BOOL && ct != TY_ERR) {
                    diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                             "`for` condition must be `bool`", "");
                }
                non_uni = !st->u.for_s.cond->is_uniform;
            }
            if (st->u.for_s.post) check_expr(s, st->u.for_s.post, true);
            if (non_uni) s->non_uniform_branch_depth++;
            check_stmt(s, st->u.for_s.body);
            if (non_uni) s->non_uniform_branch_depth--;
            sema_pop_scope(s);
            break;
        }
        case ST_WHILE: {
            sh_type_t ct = check_expr(s, st->u.while_s.cond, false);
            if (ct != TY_BOOL && ct != TY_ERR) {
                diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                         "`while` condition must be `bool`", "");
            }
            bool non_uni = !st->u.while_s.cond->is_uniform;
            if (non_uni) s->non_uniform_branch_depth++;
            check_stmt(s, st->u.while_s.body);
            if (non_uni) s->non_uniform_branch_depth--;
            break;
        }
        case ST_RETURN: {
            if (s->cur_fn == s->prog->main_fn) s->prog->main_has_return = true;
            if (s->cur_fn->ret_type == TY_VOID) {
                if (st->u.ret.expr) {
                    diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                             "`void` function cannot return a value", "");
                }
            } else {
                if (!st->u.ret.expr) {
                    diag_add(s->diags, s->file, st->line, st->col, false, "SH006",
                             "non-void function must return a value", "");
                } else {
                    sh_type_t rt = check_expr(s, st->u.ret.expr, false);
                    if (rt != TY_ERR && rt != s->cur_fn->ret_type) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "return type `%s` does not match function return type `%s`",
                                 ty_glsl_name(rt), ty_glsl_name(s->cur_fn->ret_type));
                        diag_add(s->diags, s->file, st->line, st->col, false, "SH006", msg, "");
                    }
                }
            }
            break;
        }
    }
    sema_leave(s);
}

static bool sema_check(sh_prog_t *prog, const char *file, sh_diags_t *diags) {
    sh_sema_t s;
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
            sema_add(&s, (sh_sym_t){
                .name = k_ubo_names[i], .type = TY_VEC4, .is_ubo = true,
                .ubo_slot = i, .is_uniform = true
            });
        }
    }
    if (prog->has_v_uv)        sema_add(&s, (sh_sym_t){ .name = "v_uv",        .type = TY_VEC2, .is_varying = true });
    if (prog->has_v_local_px)  sema_add(&s, (sh_sym_t){ .name = "v_local_px",  .type = TY_VEC2, .is_varying = true });
    if (prog->has_v_screen_px) sema_add(&s, (sh_sym_t){ .name = "v_screen_px", .type = TY_VEC2, .is_varying = true });
    if (prog->has_out_color && prog->out_name) {
        sema_add(&s, (sh_sym_t){ .name = prog->out_name, .type = TY_VEC4, .is_out = true });
    }

    for (sh_decl_t *g = prog->globals; g; g = g->next) {
        if (g->init) {
            sh_type_t it = check_expr(&s, g->init, false);
            if (it != TY_ERR && it != g->type) {
                char msg[160];
                snprintf(msg, sizeof(msg), "global `const %s %s` initialized with `%s`",
                         ty_glsl_name(g->type), g->name, ty_glsl_name(it));
                diag_add(diags, file, g->line, g->col, false, "SH006", msg, "");
            }
        }
        g->is_uniform = true;
        sema_add(&s, (sh_sym_t){
            .name = g->name, .type = g->type, .is_const = true, .is_uniform = true, .decl_ptr = g
        });
    }

    for (sh_func_t *fn = prog->funcs; fn; fn = fn->next) {
        s.cur_fn = fn;
        s.non_uniform_branch_depth = 0;
        sema_push_scope(&s);
        for (size_t k = 0u; k < fn->param_count; k++) {
            sema_add(&s, (sh_sym_t){
                .name = fn->params[k].name, .type = fn->params[k].type,
                .is_const = fn->params[k].is_const,
                .is_uniform = false, .param_ptr = &fn->params[k]
            });
        }
        if (fn->body) {
            for (sh_stmt_t *st = fn->body->u.block.first; st; st = st->next) {
                check_stmt(&s, st);
            }
        }
        sema_pop_scope(&s);
    }

    /* Check if main() writes out_color ONLY as its final top-level statement (no early return or partial writes) */
    if (prog->main_fn && prog->main_fn->body && prog->out_write_count == 1 &&
        !prog->out_read && !prog->out_has_partial_write && !prog->main_has_return) {
        sh_stmt_t *last = prog->main_fn->body->u.block.first;
        while (last && last->next) last = last->next;
        if (last && last->kind == ST_EXPR && last->u.expr_s.expr &&
            last->u.expr_s.expr->kind == EX_ASSIGN &&
            last->u.expr_s.expr->u.binary.op == TK_EQ &&
            last->u.expr_s.expr->u.binary.lhs->kind == EX_IDENT &&
            last->u.expr_s.expr->u.binary.lhs->u.ident.is_out) {
            prog->out_only_final_assign = true;
        }
    }

    return diags->errors == 0u;
}

/* ==================== Minified Token-Safe Emitters ==================== */

static const char *op_str(sh_tk_kind_t op) {
    switch (op) {
        case TK_PLUS: return "+";   case TK_MINUS: return "-";
        case TK_STAR: return "*";   case TK_SLASH: return "/";
        case TK_PERCENT: return "%"; case TK_AMP: return "&";
        case TK_PIPE: return "|";   case TK_CARET: return "^";
        case TK_TILDE: return "~";  case TK_BANG: return "!";
        case TK_LT: return "<";     case TK_GT: return ">";
        case TK_LE: return "<=";    case TK_GE: return ">=";
        case TK_EQ: return "=";     case TK_EQEQ: return "==";
        case TK_NEQ: return "!=";   case TK_ANDAND: return "&&";
        case TK_OROR: return "||";  case TK_SHL: return "<<";
        case TK_SHR: return ">>";   case TK_PLUSPLUS: return "++";
        case TK_MINUSMINUS: return "--";
        case TK_PLUSEQ: return "+="; case TK_MINUSEQ: return "-=";
        case TK_STAREQ: return "*="; case TK_SLASHEQ: return "/=";
        case TK_PERCENTEQ: return "%=";
        case TK_AMPEQ: return "&="; case TK_PIPEEQ: return "|=";
        case TK_CARETEQ: return "^=";
        default: return "";
    }
}

/* ---------- 1. Minified WebGPU WGSL Emitter ---------- */

typedef struct {
    sh_sb_t         *sb;
    const sh_prog_t *prog;
    bool             in_main;
    int              depth;
    uint32_t         tmp_id;
} wgsl_em_t;

static void wgsl_expr(wgsl_em_t *em, const sh_expr_t *e, int parent_prec);
static void wgsl_stmt(wgsl_em_t *em, const sh_stmt_t *st);

static bool is_wgsl_reserved_kw(const char *s) {
    if (!s || !s[0]) return false;
    static const char *const k_kw[] = {
        "alias","array","atomic","bitcast","bool","break","case","const","const_assert",
        "continue","continuing","default","diagnostic","discard","else","enable","f16",
        "f32","fallthrough","false","fn","for","function","i32","if","let","loop",
        "mat2x2","mat2x3","mat2x4","mat3x2","mat3x3","mat3x4","mat4x2","mat4x3","mat4x4",
        "override","private","ptr","read","read_write","ref","requires","return","select",
        "storage","struct","switch","true","type","u32","uniform","var","vec2","vec3",
        "vec4","while","workgroup","write",
        /* WGSL reserved words for future use + Igni synthetic names */
        "abstract","active","alignas","alignof","as","asm","asm_fragment","async","attribute",
        "auto","await","become","cast","catch","class","co_await","co_return","co_yield",
        "coherent","column_major","common","compile","compile_fragment","concept","const_cast",
        "consteval","constexpr","constinit","crate","debugger","decltype","delete","demote",
        "demote_to_helper","do","dynamic_cast","enum","explicit","export","extends","extern",
        "external","filter","final","finally","friend","from","fxgroup","get","goto","groupshared",
        "highp","impl","implements","import","inline","instanceof","interface","layout","lowp",
        "macro","macro_rules","match","mediump","meta","mod","module","move","mut","mutable",
        "namespace","new","nil","noexcept","noinline","nointerpolation","non_coherent",
        "noncoherent","noperspective","null","nullptr","of","operator","package","packoffset",
        "partition","pass","patch","pixelfragment","precise","precision","premerge","priv",
        "protected","pub","public","readonly","register","reinterpret_cast","require","resource",
        "restrict","self","set","shared","sizeof","smooth","snorm","static","static_assert",
        "static_cast","std","subroutine","super","target","template","this","thread_local",
        "throw","trait","try","typedef","typeid","typename","typeof","union","unless","unorm",
        "unsafe","unsized","use","using","varying","virtual","volatile","wgsl","where","with",
        "writeonly","yield","ubo","fs_main"
    };
    for (size_t i = 0u; i < sizeof(k_kw) / sizeof(k_kw[0]); i++) {
        if (strcmp(s, k_kw[i]) == 0) return true;
    }
    return false;
}

static void wgsl_emit_ident(sh_sb_t *sb, const char *name) {
    if (!name) return;
    if (is_wgsl_reserved_kw(name)) sb_puts(sb, "_ig_");
    sb_puts(sb, name);
}

static bool is_logical_op(sh_tk_kind_t op) {
    return op == TK_ANDAND || op == TK_OROR;
}
static bool is_bitwise_op(sh_tk_kind_t op) {
    return op == TK_AMP || op == TK_PIPE || op == TK_CARET || op == TK_SHL || op == TK_SHR;
}
static bool is_rel_op(sh_tk_kind_t op) {
    return op == TK_LT || op == TK_LE || op == TK_GT || op == TK_GE ||
           op == TK_EQEQ || op == TK_NEQ;
}

static bool wgsl_child_needs_parens(sh_tk_kind_t parent_op, const sh_expr_t *child, bool is_rhs) {
    if (!child || child->kind != EX_BINARY) return false;
    sh_tk_kind_t cop = child->u.binary.op;
    /* Vector == / != lowers to all(...)/any(...), which is already a call */
    if ((cop == TK_EQEQ || cop == TK_NEQ) && ty_is_vec(child->u.binary.lhs->type)) return false;
    int pp = bin_prec(parent_op);
    int cp = bin_prec(cop);
    if (cp < pp) return true;
    if (is_rhs && cp == pp) return true;
    if (is_logical_op(parent_op) && is_logical_op(cop) && cop != parent_op) return true;
    if ((is_bitwise_op(parent_op) || is_bitwise_op(cop)) &&
        (cop != parent_op || parent_op == TK_SHL || parent_op == TK_SHR ||
         cop == TK_SHL || cop == TK_SHR)) return true;
    if (is_rel_op(parent_op) && is_rel_op(cop)) return true;
    return false;
}

static sh_tk_kind_t compound_to_binop(sh_tk_kind_t op) {
    switch (op) {
        case TK_PLUSEQ:    return TK_PLUS;
        case TK_MINUSEQ:   return TK_MINUS;
        case TK_STAREQ:    return TK_STAR;
        case TK_SLASHEQ:   return TK_SLASH;
        case TK_PERCENTEQ: return TK_PERCENT;
        case TK_AMPEQ:     return TK_AMP;
        case TK_PIPEEQ:    return TK_PIPE;
        case TK_CARETEQ:   return TK_CARET;
        default:           return TK_EOF;
    }
}

static void wgsl_emit_splat(wgsl_em_t *em, const sh_expr_t *e, sh_type_t target_ty) {
    if (e->type != target_ty && ty_is_vec(target_ty) && ty_is_scalar(e->type)) {
        sb_puts(em->sb, ty_wgsl_name(target_ty));
        sb_putc(em->sb, '(');
        if (ty_elem(e->type) != ty_elem(target_ty) && e->type != TY_ERR) {
            sb_puts(em->sb, ty_wgsl_name(ty_elem(target_ty)));
            sb_putc(em->sb, '(');
            wgsl_expr(em, e, 0);
            sb_putc(em->sb, ')');
        } else {
            wgsl_expr(em, e, 0);
        }
        sb_putc(em->sb, ')');
    } else if (e->type != target_ty && e->type != TY_ERR && ty_vec_dim(e->type) == ty_vec_dim(target_ty)) {
        sb_puts(em->sb, ty_wgsl_name(target_ty));
        sb_putc(em->sb, '(');
        wgsl_expr(em, e, 0);
        sb_putc(em->sb, ')');
    } else {
        wgsl_expr(em, e, 0);
    }
}

static void wgsl_emit_cast_elem(wgsl_em_t *em, const sh_expr_t *e, sh_type_t target_elem) {
    if (e->type != TY_ERR && !ty_is_mat(e->type) && ty_elem(e->type) != target_elem) {
        sh_type_t cast_ty = ty_make_vec(target_elem, ty_vec_dim(e->type));
        sb_puts(em->sb, ty_wgsl_name(cast_ty));
        sb_putc(em->sb, '(');
        wgsl_expr(em, e, 0);
        sb_putc(em->sb, ')');
    } else {
        wgsl_expr(em, e, 0);
    }
}

static void wgsl_expr(wgsl_em_t *em, const sh_expr_t *e, int parent_prec) {
    if (!e || em->depth >= SH_MAX_RECURSION) return;
    em->depth++;
    switch (e->kind) {
        case EX_INT:   sb_puts(em->sb, e->u.lit_i.text); break;
        case EX_UINT:  sb_puts(em->sb, e->u.lit_u.text); break;
        case EX_FLOAT: sb_puts(em->sb, e->u.lit_f.text); break;
        case EX_BOOL:  sb_puts(em->sb, e->u.lit_b.val ? "true" : "false"); break;
        case EX_IDENT:
            if (e->u.ident.ubo_slot >= 0) {
                sb_puts(em->sb, "ubo.");
                sb_puts(em->sb, e->u.ident.name);
            } else if (e->u.ident.is_varying) {
                sb_puts(em->sb, e->u.ident.name);
            } else {
                wgsl_emit_ident(em->sb, e->u.ident.name);
            }
            break;
        case EX_UNARY: {
            sh_tk_kind_t op = e->u.unary.op;
            if (op == TK_PLUS) { wgsl_expr(em, e->u.unary.operand, parent_prec); break; }
            if (op == TK_PLUSPLUS || op == TK_MINUSMINUS) {
                /* WGSL only supports postfix `i++` / `i--` statements */
                wgsl_expr(em, e->u.unary.operand, 12);
                sb_puts(em->sb, op_str(op));
                break;
            }
            if (op == TK_MINUS && em->sb->len > 0u && em->sb->data[em->sb->len - 1u] == '-') sb_putc(em->sb, ' ');
            sb_puts(em->sb, op_str(op));
            wgsl_expr(em, e->u.unary.operand, 11);
            break;
        }
        case EX_POSTFIX:
            wgsl_expr(em, e->u.unary.operand, 12);
            sb_puts(em->sb, op_str(e->u.unary.op));
            break;
        case EX_INDEX:
            wgsl_expr(em, e->u.idx.base, 12);
            sb_putc(em->sb, '[');
            wgsl_expr(em, e->u.idx.index, 0);
            sb_putc(em->sb, ']');
            break;
        case EX_MEMBER:
            wgsl_expr(em, e->u.mem.base, 12);
            sb_putc(em->sb, '.');
            sb_puts(em->sb, e->u.mem.field);
            break;
        case EX_BINARY: {
            sh_tk_kind_t op = e->u.binary.op;
            const sh_expr_t *L = e->u.binary.lhs;
            const sh_expr_t *R = e->u.binary.rhs;
            /* Vector == / != lowers to all((L)==(R)) / any((L)!=(R)) in WGSL */
            if ((op == TK_EQEQ || op == TK_NEQ) && ty_is_vec(L->type)) {
                sb_puts(em->sb, (op == TK_EQEQ) ? "all((" : "any((");
                wgsl_expr(em, L, 0);
                sb_puts(em->sb, (op == TK_EQEQ) ? ")==(" : ")!=(");
                wgsl_expr(em, R, 0);
                sb_puts(em->sb, "))");
                break;
            }
            int prec = bin_prec(op);
            bool need_p = (parent_prec > 0 && prec <= parent_prec);
            bool splat_l = false, splat_r = false;
            sh_type_t splat_ty = TY_ERR;
            /* WGSL forbids vec op scalar / scalar op vec for +, -, scalar/vec, bitwise & modulo */
            if (op == TK_PLUS || op == TK_MINUS || op == TK_PERCENT ||
                op == TK_AMP || op == TK_PIPE || op == TK_CARET) {
                if (ty_is_vec(L->type) && ty_is_scalar(R->type))      { splat_r = true; splat_ty = L->type; }
                else if (ty_is_scalar(L->type) && ty_is_vec(R->type)) { splat_l = true; splat_ty = R->type; }
            } else if (op == TK_SLASH) {
                if (ty_is_scalar(L->type) && ty_is_vec(R->type))      { splat_l = true; splat_ty = R->type; }
            }
            if (need_p) sb_putc(em->sb, '(');
            if (splat_l) {
                wgsl_emit_splat(em, L, splat_ty);
            } else {
                bool lp = wgsl_child_needs_parens(op, L, false);
                if (lp) sb_putc(em->sb, '(');
                wgsl_expr(em, L, 0);
                if (lp) sb_putc(em->sb, ')');
            }
            sb_puts(em->sb, op_str(op));
            if (op == TK_SHL || op == TK_SHR) {
                /* WGSL shift count MUST be u32 (scalar LHS) or vecN<u32> (vector LHS) */
                if (ty_is_vec(L->type)) {
                    sh_type_t uty = ty_make_vec(TY_UINT, ty_vec_dim(L->type));
                    wgsl_emit_splat(em, R, uty);
                } else if (R->kind == EX_INT) {
                    sb_puts(em->sb, R->u.lit_i.text);
                    sb_putc(em->sb, 'u');
                } else if (R->type == TY_UINT) {
                    bool rp = wgsl_child_needs_parens(op, R, true);
                    if (rp) sb_putc(em->sb, '(');
                    wgsl_expr(em, R, 0);
                    if (rp) sb_putc(em->sb, ')');
                } else {
                    sb_puts(em->sb, "u32(");
                    wgsl_expr(em, R, 0);
                    sb_putc(em->sb, ')');
                }
            } else if (splat_r) {
                wgsl_emit_splat(em, R, splat_ty);
            } else {
                bool rp = wgsl_child_needs_parens(op, R, true);
                if (rp) sb_putc(em->sb, '(');
                wgsl_expr(em, R, 0);
                if (rp) sb_putc(em->sb, ')');
            }
            if (need_p) sb_putc(em->sb, ')');
            break;
        }
        case EX_ASSIGN: {
            sh_tk_kind_t op = e->u.binary.op;
            const sh_expr_t *L = e->u.binary.lhs;
            const sh_expr_t *R = e->u.binary.rhs;
            wgsl_expr(em, L, 0);
            sb_puts(em->sb, op_str(op));
            if ((op == TK_PLUSEQ || op == TK_MINUSEQ || op == TK_PERCENTEQ ||
                 op == TK_AMPEQ || op == TK_PIPEEQ || op == TK_CARETEQ) &&
                ty_is_vec(L->type) && ty_is_scalar(R->type)) {
                wgsl_emit_splat(em, R, L->type);
            } else {
                wgsl_expr(em, R, 0);
            }
            break;
        }
        case EX_TERNARY:
            sb_puts(em->sb, "select(");
            wgsl_expr(em, e->u.tern.f_br, 0);
            sb_putc(em->sb, ',');
            wgsl_expr(em, e->u.tern.t_br, 0);
            sb_putc(em->sb, ',');
            wgsl_expr(em, e->u.tern.cond, 0);
            sb_putc(em->sb, ')');
            break;
        case EX_CALL: {
            const char *fn = e->u.call.name;
            size_t argc    = e->u.call.argc;
            if (e->u.call.ctor_type != TY_ERR) {
                sh_type_t ct = e->u.call.ctor_type;
                /* Single-scalar diagonal matrix constructor: mat2(s) -> mat2x2<f32>(s,0.0,0.0,s) */
                if (ty_is_mat(ct) && argc == 1u && ty_is_scalar(e->u.call.args[0]->type)) {
                    int mdim = ty_mat_dim(ct);
                    sb_puts(em->sb, ty_wgsl_name(ct));
                    sb_putc(em->sb, '(');
                    for (int r = 0; r < mdim; r++) {
                        for (int c = 0; c < mdim; c++) {
                            if (r > 0 || c > 0) sb_putc(em->sb, ',');
                            if (r == c) wgsl_emit_cast_elem(em, e->u.call.args[0], TY_FLOAT);
                            else        sb_puts(em->sb, "0.0");
                        }
                    }
                    sb_putc(em->sb, ')');
                    break;
                }
                sb_puts(em->sb, ty_wgsl_name(ct));
                sb_putc(em->sb, '(');
                sh_type_t target_el = ty_elem(ct);
                for (size_t k = 0u; k < argc; k++) {
                    if (k > 0u) sb_putc(em->sb, ',');
                    const sh_expr_t *arg = e->u.call.args[k];
                    bool is_same_dim_vec_conv = (argc == 1u && ty_is_vec(ct) &&
                                                 ty_vec_dim(arg->type) == ty_vec_dim(ct));
                    if ((ty_is_vec(ct) || ty_is_mat(ct)) && !is_same_dim_vec_conv) {
                        wgsl_emit_cast_elem(em, arg, target_el);
                    } else {
                        wgsl_expr(em, arg, 0);
                    }
                }
                sb_putc(em->sb, ')');
                break;
            }
            if (e->u.call.is_user_fn) {
                wgsl_emit_ident(em->sb, fn);
                sb_putc(em->sb, '(');
                for (size_t k = 0u; k < argc; k++) {
                    if (k > 0u) sb_putc(em->sb, ',');
                    wgsl_expr(em, e->u.call.args[k], 0);
                }
                sb_putc(em->sb, ')');
                break;
            }
            /* Mapped built-ins */
            if (strcmp(fn, "mod") == 0 && argc == 2u) {
                int dm = ty_vec_dim(e->type);
                if (dm == 1)      sb_puts(em->sb, "_m1(");
                else if (dm == 2) sb_puts(em->sb, "_m2(");
                else if (dm == 3) sb_puts(em->sb, "_m3(");
                else              sb_puts(em->sb, "_m4(");
                wgsl_emit_splat(em, e->u.call.args[0], e->type);
                sb_putc(em->sb, ',');
                wgsl_emit_splat(em, e->u.call.args[1], e->type);
                sb_putc(em->sb, ')');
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

            sb_puts(em->sb, wfn);
            sb_putc(em->sb, '(');
            for (size_t k = 0u; k < argc; k++) {
                if (k > 0u) sb_putc(em->sb, ',');
                if (uniform_args && ty_is_vec(e->type)) {
                    wgsl_emit_splat(em, e->u.call.args[k], e->type);
                } else {
                    wgsl_expr(em, e->u.call.args[k], 0);
                }
            }
            sb_putc(em->sb, ')');
            break;
        }
    }
    em->depth--;
}

static bool wgsl_try_emit_swizzle_assign(wgsl_em_t *em, const sh_expr_t *e) {
    if (!e || e->kind != EX_ASSIGN) return false;
    const sh_expr_t *L = e->u.binary.lhs;
    const sh_expr_t *R = e->u.binary.rhs;
    if (!L || L->kind != EX_MEMBER || !L->u.mem.field) return false;
    size_t flen = strlen(L->u.mem.field);
    if (flen < 2u) return false;

    const sh_expr_t *base = L->u.mem.base;
    int bdim = ty_vec_dim(base->type);
    if (bdim < 2 || bdim > 4) return false;

    int map[4] = { -1, -1, -1, -1 }; /* base component index -> index inside temp [0..flen-1] */
    for (size_t j = 0u; j < flen; j++) {
        int ix = swizzle_idx(L->u.mem.field[j]);
        if (ix < 0 || ix >= bdim) return false;
        map[ix] = (int)j;
    }

    static const char k_xyzw[4] = { 'x', 'y', 'z', 'w' };
    uint32_t tid = em->tmp_id++;
    char tname[24];
    snprintf(tname, sizeof(tname), "_s%u", tid);

    /* let _sN = <rhs or (L <op> rhs)>; */
    sb_puts(em->sb, "let ");
    sb_puts(em->sb, tname);
    sb_putc(em->sb, '=');
    sh_tk_kind_t op = e->u.binary.op;
    if (op == TK_EQ) {
        wgsl_expr(em, R, 0);
    } else {
        sh_tk_kind_t bop = compound_to_binop(op);
        wgsl_expr(em, L, 0);
        sb_puts(em->sb, op_str(bop));
        if ((bop == TK_PLUS || bop == TK_MINUS || bop == TK_PERCENT ||
             bop == TK_AMP || bop == TK_PIPE || bop == TK_CARET) &&
            ty_is_vec(L->type) && ty_is_scalar(R->type)) {
            wgsl_emit_splat(em, R, L->type);
        } else {
            sb_putc(em->sb, '(');
            wgsl_expr(em, R, 0);
            sb_putc(em->sb, ')');
        }
    }
    sb_putc(em->sb, ';');

    /* base = vecN<T>(...); */
    wgsl_expr(em, base, 0);
    sb_putc(em->sb, '=');
    sb_puts(em->sb, ty_wgsl_name(base->type));
    sb_putc(em->sb, '(');
    for (int c = 0; c < bdim; c++) {
        if (c > 0) sb_putc(em->sb, ',');
        if (map[c] >= 0) {
            sb_puts(em->sb, tname);
            sb_putc(em->sb, '.');
            sb_putc(em->sb, k_xyzw[map[c]]);
        } else {
            wgsl_expr(em, base, 12);
            sb_putc(em->sb, '.');
            sb_putc(em->sb, k_xyzw[c]);
        }
    }
    sb_puts(em->sb, ");");
    return true;
}

static void wgsl_stmt_as_block(wgsl_em_t *em, const sh_stmt_t *st) {
    if (!st) { sb_puts(em->sb, "{}"); return; }
    if (st->kind == ST_BLOCK) { wgsl_stmt(em, st); return; }
    sb_putc(em->sb, '{');
    wgsl_stmt(em, st);
    sb_putc(em->sb, '}');
}

static void wgsl_decl_stmt(wgsl_em_t *em, const sh_decl_t *first, bool trailing_semi) {
    for (const sh_decl_t *d = first; d; d = d->next) {
        if (d->mutated || !d->init) {
            sb_puts(em->sb, "var ");
            wgsl_emit_ident(em->sb, d->name);
            sb_putc(em->sb, ':');
            sb_puts(em->sb, ty_wgsl_name(d->type));
            if (d->init) { sb_putc(em->sb, '='); wgsl_expr(em, d->init, 0); }
        } else {
            sb_puts(em->sb, "let ");
            wgsl_emit_ident(em->sb, d->name);
            sb_putc(em->sb, '=');
            wgsl_expr(em, d->init, 0);
        }
        if (d->next || trailing_semi) sb_putc(em->sb, ';');
    }
}

static void wgsl_stmt(wgsl_em_t *em, const sh_stmt_t *st) {
    if (!st || em->depth >= SH_MAX_RECURSION) return;
    em->depth++;
    switch (st->kind) {
        case ST_EMPTY: break;
        case ST_BLOCK:
            sb_putc(em->sb, '{');
            for (const sh_stmt_t *c = st->u.block.first; c; c = c->next) wgsl_stmt(em, c);
            sb_putc(em->sb, '}');
            break;
        case ST_DECL:
            wgsl_decl_stmt(em, st->u.decl.first, true);
            break;
        case ST_EXPR:
            if (em->in_main && em->prog->out_only_final_assign &&
                st->u.expr_s.expr && st->u.expr_s.expr->kind == EX_ASSIGN &&
                st->u.expr_s.expr->u.binary.lhs->kind == EX_IDENT &&
                st->u.expr_s.expr->u.binary.lhs->u.ident.is_out) {
                sb_puts(em->sb, "return ");
                wgsl_expr(em, st->u.expr_s.expr->u.binary.rhs, 0);
                sb_putc(em->sb, ';');
                break;
            }
            if (wgsl_try_emit_swizzle_assign(em, st->u.expr_s.expr)) break;
            wgsl_expr(em, st->u.expr_s.expr, 0);
            sb_putc(em->sb, ';');
            break;
        case ST_IF:
            sb_puts(em->sb, "if(");
            wgsl_expr(em, st->u.if_s.cond, 0);
            sb_putc(em->sb, ')');
            wgsl_stmt_as_block(em, st->u.if_s.then_s);
            if (st->u.if_s.else_s) {
                sb_puts(em->sb, "else");
                if (st->u.if_s.else_s->kind == ST_IF) {
                    sb_putc(em->sb, ' ');
                    wgsl_stmt(em, st->u.if_s.else_s);
                } else {
                    wgsl_stmt_as_block(em, st->u.if_s.else_s);
                }
            }
            break;
        case ST_FOR: {
            bool multi_decl = (st->u.for_s.init && st->u.for_s.init->kind == ST_DECL &&
                               st->u.for_s.init->u.decl.first && st->u.for_s.init->u.decl.first->next != NULL);
            if (multi_decl) {
                sb_putc(em->sb, '{');
                wgsl_decl_stmt(em, st->u.for_s.init->u.decl.first, true);
                sb_puts(em->sb, "for(;");
            } else {
                sb_puts(em->sb, "for(");
                if (st->u.for_s.init) {
                    if (st->u.for_s.init->kind == ST_DECL) wgsl_decl_stmt(em, st->u.for_s.init->u.decl.first, false);
                    else if (st->u.for_s.init->kind == ST_EXPR) wgsl_expr(em, st->u.for_s.init->u.expr_s.expr, 0);
                }
                sb_putc(em->sb, ';');
            }
            if (st->u.for_s.cond) wgsl_expr(em, st->u.for_s.cond, 0);
            sb_putc(em->sb, ';');
            if (st->u.for_s.post) wgsl_expr(em, st->u.for_s.post, 0);
            sb_putc(em->sb, ')');
            wgsl_stmt_as_block(em, st->u.for_s.body);
            if (multi_decl) sb_putc(em->sb, '}');
            break;
        }
        case ST_WHILE:
            sb_puts(em->sb, "while(");
            wgsl_expr(em, st->u.while_s.cond, 0);
            sb_putc(em->sb, ')');
            wgsl_stmt_as_block(em, st->u.while_s.body);
            break;
        case ST_RETURN:
            if (em->in_main) {
                sb_puts(em->sb, "return ");
                if (em->prog->out_name) wgsl_emit_ident(em->sb, em->prog->out_name);
                else sb_puts(em->sb, "vec4<f32>(0.0)");
                sb_putc(em->sb, ';');
            } else if (st->u.ret.expr) {
                sb_puts(em->sb, "return ");
                wgsl_expr(em, st->u.ret.expr, 0);
                sb_putc(em->sb, ';');
            } else {
                sb_puts(em->sb, "return;");
            }
            break;
        case ST_DISCARD:  sb_puts(em->sb, "discard;"); break;
        case ST_BREAK:    sb_puts(em->sb, "break;"); break;
        case ST_CONTINUE: sb_puts(em->sb, "continue;"); break;
    }
    em->depth--;
}

static void emit_wgsl(const sh_prog_t *prog, sh_sb_t *out) {
    sb_init(out, 4096u);
    wgsl_em_t em = { .sb = out, .prog = prog, .in_main = false, .depth = 0, .tmp_id = 0u };

    if (prog->uses_mod[1]) sb_puts(out, "fn _m1(a:f32,b:f32)->f32{return a-b*floor(a/b);}");
    if (prog->uses_mod[2]) sb_puts(out, "fn _m2(a:vec2<f32>,b:vec2<f32>)->vec2<f32>{return a-b*floor(a/b);}");
    if (prog->uses_mod[3]) sb_puts(out, "fn _m3(a:vec3<f32>,b:vec3<f32>)->vec3<f32>{return a-b*floor(a/b);}");
    if (prog->uses_mod[4]) sb_puts(out, "fn _m4(a:vec4<f32>,b:vec4<f32>)->vec4<f32>{return a-b*floor(a/b);}");

    for (const sh_decl_t *g = prog->globals; g; g = g->next) {
        sb_puts(out, "const ");
        wgsl_emit_ident(out, g->name);
        sb_putc(out, ':');
        sb_puts(out, ty_wgsl_name(g->type));
        sb_putc(out, '=');
        wgsl_expr(&em, g->init, 0);
        sb_putc(out, ';');
    }

    for (const sh_func_t *fn = prog->funcs; fn; fn = fn->next) {
        if (fn == prog->main_fn) {
            em.in_main = true;
            sb_puts(out, "@fragment fn fs_main(_i:IgShaderOut)->@location(0) vec4<f32>{");
            if (prog->uses_v_uv)        sb_puts(out, "let v_uv=_i.v_uv;");
            if (prog->uses_v_local_px)  sb_puts(out, "let v_local_px=_i.v_local_px;");
            if (prog->uses_v_screen_px) sb_puts(out, "let v_screen_px=_i.v_screen_px;");
            if (!prog->out_only_final_assign && prog->out_name) {
                sb_puts(out, "var ");
                wgsl_emit_ident(out, prog->out_name);
                sb_puts(out, ":vec4<f32>=vec4<f32>(0.0);");
            }
            if (fn->body) {
                for (const sh_stmt_t *st = fn->body->u.block.first; st; st = st->next) {
                    wgsl_stmt(&em, st);
                }
            }
            if (!prog->out_only_final_assign) {
                sb_puts(out, "return ");
                if (prog->out_name) wgsl_emit_ident(out, prog->out_name);
                else sb_puts(out, "vec4<f32>(0.0)");
                sb_putc(out, ';');
            }
            sb_putc(out, '}');
            em.in_main = false;
        } else {
            sb_puts(out, "fn ");
            wgsl_emit_ident(out, fn->name);
            sb_putc(out, '(');
            for (size_t k = 0u; k < fn->param_count; k++) {
                if (k > 0u) sb_putc(out, ',');
                if (fn->params[k].mutated) {
                    sb_puts(out, "_p_");
                    sb_puts(out, fn->params[k].name);
                } else {
                    wgsl_emit_ident(out, fn->params[k].name);
                }
                sb_putc(out, ':');
                sb_puts(out, ty_wgsl_name(fn->params[k].type));
            }
            sb_putc(out, ')');
            if (fn->ret_type != TY_VOID) {
                sb_puts(out, "->");
                sb_puts(out, ty_wgsl_name(fn->ret_type));
            }
            sb_putc(out, '{');
            for (size_t k = 0u; k < fn->param_count; k++) {
                if (fn->params[k].mutated) {
                    sb_puts(out, "var ");
                    wgsl_emit_ident(out, fn->params[k].name);
                    sb_puts(out, "=_p_");
                    sb_puts(out, fn->params[k].name);
                    sb_putc(out, ';');
                }
            }
            if (fn->body) {
                for (const sh_stmt_t *st = fn->body->u.block.first; st; st = st->next) {
                    wgsl_stmt(&em, st);
                }
            }
            sb_putc(out, '}');
        }
    }
}

/* ---------- 2. Minified WebGL2 GLSL ES 3.00 Emitter ---------- */

typedef struct {
    sh_sb_t         *sb;
    const sh_prog_t *prog;
    bool             in_main;
    bool             use_local_out;
    int              depth;
} gl2_em_t;

static void gl2_expr(gl2_em_t *em, const sh_expr_t *e, int parent_prec);
static void gl2_stmt(gl2_em_t *em, const sh_stmt_t *st);

static void gl2_expr(gl2_em_t *em, const sh_expr_t *e, int parent_prec) {
    if (!e || em->depth >= SH_MAX_RECURSION) return;
    em->depth++;
    switch (e->kind) {
        case EX_INT:   sb_puts(em->sb, e->u.lit_i.text); break;
        case EX_UINT:  sb_puts(em->sb, e->u.lit_u.text); break;
        case EX_FLOAT: sb_puts(em->sb, e->u.lit_f.text); break;
        case EX_BOOL:  sb_puts(em->sb, e->u.lit_b.val ? "true" : "false"); break;
        case EX_IDENT:
            if (e->u.ident.ubo_slot >= 0 && e->u.ident.ubo_slot < 8) {
                sb_printf(em->sb, "u_ubo[%d]", e->u.ident.ubo_slot);
            } else if (em->in_main && em->use_local_out && e->u.ident.is_out) {
                sb_puts(em->sb, "_ig_c");
            } else {
                sb_puts(em->sb, e->u.ident.name);
            }
            break;
        case EX_UNARY: {
            sh_tk_kind_t op = e->u.unary.op;
            if (op == TK_PLUS) { gl2_expr(em, e->u.unary.operand, parent_prec); break; }
            if (op == TK_MINUS && em->sb->len > 0u && em->sb->data[em->sb->len - 1u] == '-') sb_putc(em->sb, ' ');
            sb_puts(em->sb, op_str(op));
            gl2_expr(em, e->u.unary.operand, 11);
            break;
        }
        case EX_POSTFIX:
            gl2_expr(em, e->u.unary.operand, 12);
            sb_puts(em->sb, op_str(e->u.unary.op));
            break;
        case EX_INDEX:
            if (e->u.idx.base->kind == EX_IDENT && e->u.idx.base->u.ident.ubo_slot == 8) {
                if (e->u.idx.index->kind == EX_INT) {
                    sb_printf(em->sb, "u_ubo[%ld]", 8L + e->u.idx.index->u.lit_i.val);
                } else {
                    sb_puts(em->sb, "u_ubo[8+(");
                    gl2_expr(em, e->u.idx.index, 0);
                    sb_puts(em->sb, ")]");
                }
            } else {
                gl2_expr(em, e->u.idx.base, 12);
                sb_putc(em->sb, '[');
                gl2_expr(em, e->u.idx.index, 0);
                sb_putc(em->sb, ']');
            }
            break;
        case EX_MEMBER:
            gl2_expr(em, e->u.mem.base, 12);
            sb_putc(em->sb, '.');
            sb_puts(em->sb, e->u.mem.field);
            break;
        case EX_BINARY: {
            int prec = bin_prec(e->u.binary.op);
            bool need_p = (prec <= parent_prec);
            if (need_p) sb_putc(em->sb, '(');
            gl2_expr(em, e->u.binary.lhs, (e->u.binary.lhs->kind == EX_TERNARY) ? prec : (prec - 1));
            sb_puts(em->sb, op_str(e->u.binary.op));
            gl2_expr(em, e->u.binary.rhs, prec);
            if (need_p) sb_putc(em->sb, ')');
            break;
        }
        case EX_ASSIGN:
            if (!em->use_local_out && e->u.binary.op == TK_EQ &&
                e->u.binary.lhs->kind == EX_IDENT && e->u.binary.lhs->u.ident.is_out) {
                sb_puts(em->sb, e->u.binary.lhs->u.ident.name);
                sb_puts(em->sb, "=_ig_out(");
                gl2_expr(em, e->u.binary.rhs, 0);
                sb_putc(em->sb, ')');
            } else {
                gl2_expr(em, e->u.binary.lhs, 0);
                sb_puts(em->sb, op_str(e->u.binary.op));
                gl2_expr(em, e->u.binary.rhs, 0);
            }
            break;
        case EX_TERNARY: {
            bool need_p = (parent_prec > 0);
            if (need_p) sb_putc(em->sb, '(');
            gl2_expr(em, e->u.tern.cond, 1);
            sb_putc(em->sb, '?');
            gl2_expr(em, e->u.tern.t_br, 0);
            sb_putc(em->sb, ':');
            gl2_expr(em, e->u.tern.f_br, 1);
            if (need_p) sb_putc(em->sb, ')');
            break;
        }
        case EX_CALL:
            sb_puts(em->sb, e->u.call.name);
            sb_putc(em->sb, '(');
            for (size_t k = 0u; k < e->u.call.argc; k++) {
                if (k > 0u) sb_putc(em->sb, ',');
                gl2_expr(em, e->u.call.args[k], 0);
            }
            sb_putc(em->sb, ')');
            break;
    }
    em->depth--;
}

static void gl2_decl_list(gl2_em_t *em, const sh_decl_t *first, bool trailing_semi) {
    if (!first) return;
    if (first->is_const) sb_puts(em->sb, "const ");
    sb_puts(em->sb, ty_glsl_name(first->type));
    sb_putc(em->sb, ' ');
    for (const sh_decl_t *d = first; d; d = d->next) {
        if (d != first) sb_putc(em->sb, ',');
        sb_puts(em->sb, d->name);
        if (d->init) { sb_putc(em->sb, '='); gl2_expr(em, d->init, 0); }
    }
    if (trailing_semi) sb_putc(em->sb, ';');
}

static void gl2_stmt(gl2_em_t *em, const sh_stmt_t *st) {
    if (!st || em->depth >= SH_MAX_RECURSION) return;
    em->depth++;
    switch (st->kind) {
        case ST_EMPTY: sb_putc(em->sb, ';'); break;
        case ST_BLOCK:
            sb_putc(em->sb, '{');
            for (const sh_stmt_t *c = st->u.block.first; c; c = c->next) gl2_stmt(em, c);
            sb_putc(em->sb, '}');
            break;
        case ST_DECL:
            gl2_decl_list(em, st->u.decl.first, true);
            break;
        case ST_EXPR:
            gl2_expr(em, st->u.expr_s.expr, 0);
            sb_putc(em->sb, ';');
            break;
        case ST_IF:
            sb_puts(em->sb, "if(");
            gl2_expr(em, st->u.if_s.cond, 0);
            sb_putc(em->sb, ')');
            if (st->u.if_s.else_s && st->u.if_s.then_s->kind == ST_IF) {
                sb_putc(em->sb, '{'); gl2_stmt(em, st->u.if_s.then_s); sb_putc(em->sb, '}');
            } else {
                gl2_stmt(em, st->u.if_s.then_s);
            }
            if (st->u.if_s.else_s) {
                sb_puts(em->sb, "else");
                if (st->u.if_s.else_s->kind != ST_BLOCK) sb_putc(em->sb, ' ');
                gl2_stmt(em, st->u.if_s.else_s);
            }
            break;
        case ST_FOR:
            sb_puts(em->sb, "for(");
            if (st->u.for_s.init) {
                if (st->u.for_s.init->kind == ST_DECL) gl2_decl_list(em, st->u.for_s.init->u.decl.first, false);
                else if (st->u.for_s.init->kind == ST_EXPR) gl2_expr(em, st->u.for_s.init->u.expr_s.expr, 0);
            }
            sb_putc(em->sb, ';');
            if (st->u.for_s.cond) gl2_expr(em, st->u.for_s.cond, 0);
            sb_putc(em->sb, ';');
            if (st->u.for_s.post) gl2_expr(em, st->u.for_s.post, 0);
            sb_putc(em->sb, ')');
            gl2_stmt(em, st->u.for_s.body);
            break;
        case ST_WHILE:
            sb_puts(em->sb, "while(");
            gl2_expr(em, st->u.while_s.cond, 0);
            sb_putc(em->sb, ')');
            gl2_stmt(em, st->u.while_s.body);
            break;
        case ST_RETURN:
            if (em->in_main && em->use_local_out) {
                sb_putc(em->sb, '{');
                sb_puts(em->sb, em->prog->out_name ? em->prog->out_name : "out_color");
                sb_puts(em->sb, "=_ig_out(_ig_c);return;}");
            } else if (st->u.ret.expr) {
                sb_puts(em->sb, "return ");
                gl2_expr(em, st->u.ret.expr, 0);
                sb_putc(em->sb, ';');
            } else {
                sb_puts(em->sb, "return;");
            }
            break;
        case ST_DISCARD:  sb_puts(em->sb, "discard;"); break;
        case ST_BREAK:    sb_puts(em->sb, "break;"); break;
        case ST_CONTINUE: sb_puts(em->sb, "continue;"); break;
    }
    em->depth--;
}

static void emit_webgl2(const sh_prog_t *prog, sh_sb_t *out) {
    sb_init(out, 4096u);
    bool use_local = (prog->out_has_partial_write || prog->out_read);
    gl2_em_t em = { .sb = out, .prog = prog, .in_main = false, .use_local_out = use_local, .depth = 0 };

    sb_puts(out, "#version 300 es\nprecision highp float;precision highp int;"
                 "uniform vec4 u_ubo[32];uniform int u_linear_rt;"
                 "in vec2 v_uv;in vec2 v_local_px;in vec2 v_screen_px;out vec4 ");
    sb_puts(out, prog->out_name ? prog->out_name : "out_color");
    sb_puts(out, ";vec4 _ig_out(vec4 c){if(u_linear_rt!=0)return c;float a=c.a;"
                 "if(a<=1e-4)return vec4(0.,0.,0.,a);vec3 s=clamp(c.rgb/a,0.,1.);"
                 "vec3 r=mix(s*12.92,1.055*pow(max(s,vec3(1e-6)),vec3(1./2.4))-.055,step(vec3(.0031308),s));"
                 "return vec4(r*a,a);}");

    for (const sh_decl_t *g = prog->globals; g; g = g->next) {
        sb_puts(out, "const ");
        sb_puts(out, ty_glsl_name(g->type));
        sb_putc(out, ' ');
        sb_puts(out, g->name);
        sb_putc(out, '=');
        gl2_expr(&em, g->init, 0);
        sb_putc(out, ';');
    }

    for (const sh_func_t *fn = prog->funcs; fn; fn = fn->next) {
        sb_puts(out, ty_glsl_name(fn->ret_type));
        sb_putc(out, ' ');
        sb_puts(out, fn->name);
        sb_putc(out, '(');
        for (size_t k = 0u; k < fn->param_count; k++) {
            if (k > 0u) sb_putc(out, ',');
            if (fn->params[k].is_const) sb_puts(out, "const ");
            sb_puts(out, ty_glsl_name(fn->params[k].type));
            sb_putc(out, ' ');
            sb_puts(out, fn->params[k].name);
        }
        sb_putc(out, ')');
        if (fn == prog->main_fn && use_local) {
            em.in_main = true;
            sb_puts(out, "{vec4 _ig_c=vec4(0.);");
            if (fn->body) {
                for (const sh_stmt_t *st = fn->body->u.block.first; st; st = st->next) {
                    gl2_stmt(&em, st);
                }
            }
            sb_puts(out, prog->out_name ? prog->out_name : "out_color");
            sb_puts(out, "=_ig_out(_ig_c);}");
            em.in_main = false;
        } else {
            gl2_stmt(&em, fn->body);
        }
    }
}

/* ==================== File I/O & Direct fork/exec glslc ==================== */

static uint8_t *read_whole_file(const char *path, size_t *out_len) {
    if (out_len) *out_len = 0u;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 32L * 1024L * 1024L) { fclose(fp); return NULL; }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = (sz > 0) ? fread(buf, 1u, (size_t)sz, fp) : 0u;
    fclose(fp);
    if (rd != (size_t)sz) { free(buf); return NULL; }
    buf[rd] = '\0';
    if (out_len) *out_len = rd;
    return buf;
}

static bool compile_spirv_glslc(const char *in_path, uint8_t **out_bytes, size_t *out_len,
                                sh_diags_t *diags) {
    *out_bytes = NULL;
    *out_len   = 0u;
    char tmp_spv[] = "/tmp/igni-shader-XXXXXX";
    int tmp_fd = mkstemp(tmp_spv);
    if (tmp_fd < 0) {
        diag_add(diags, in_path, 1, 1, false, "SH020", "failed to create temporary SPIR-V file via mkstemp()", strerror(errno));
        return false;
    }
    close(tmp_fd);

    int err_pipe[2] = { -1, -1 };
    if (pipe(err_pipe) != 0) {
        diag_add(diags, in_path, 1, 1, false, "SH020", "failed to create pipe for `glslc`", "");
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(err_pipe[0]); close(err_pipe[1]);
        diag_add(diags, in_path, 1, 1, false, "SH020", "failed to fork `glslc`", "");
        return false;
    }
    if (pid == 0) {
        close(err_pipe[0]);
        dup2(err_pipe[1], STDERR_FILENO);
        dup2(err_pipe[1], STDOUT_FILENO);
        close(err_pipe[1]);
        const char *glslc = getenv("GLSLC");
        if (!glslc || !glslc[0]) glslc = "glslc";
        char *const argv_exec[] = {
            (char *)glslc, "-Os", "-fshader-stage=frag", (char *)in_path, "-o", tmp_spv, NULL
        };
        execvp(glslc, argv_exec);
        _exit(127);
    }

    close(err_pipe[1]);
    sh_sb_t err_sb;
    sb_init(&err_sb, 512u);
    char rbuf[512];
    for (;;) {
        ssize_t r = read(err_pipe[0], rbuf, sizeof(rbuf));
        if (r > 0) sb_putn(&err_sb, rbuf, (size_t)r);
        else if (r == 0 || errno != EINTR) break;
    }
    close(err_pipe[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    int code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;

    if (code == 127) {
        unlink(tmp_spv);
        sb_free(&err_sb);
        diag_add(diags, in_path, 1, 1, false, "SH020",
                 "`glslc` not found in PATH",
                 "Install `shaderc`/`glslc` for Vulkan SPIR-V output, or pass `--no-spv` for WebGPU/WebGL2-only output.");
        return false;
    }
    if (code != 0) {
        unlink(tmp_spv);
        char msg[240];
        snprintf(msg, sizeof(msg), "glslc failed (exit %d): %s", code,
                 (err_sb.data && err_sb.len > 0u) ? err_sb.data : "unknown error");
        for (char *q = msg; *q; q++) if (*q == '\n' || *q == '\r') *q = ' ';
        diag_add(diags, in_path, 1, 1, false, "SH021", msg,
                 "Fix the GLSL 450 error reported by `glslc`.");
        sb_free(&err_sb);
        return false;
    }
    sb_free(&err_sb);

    size_t spv_len = 0u;
    uint8_t *spv = read_whole_file(tmp_spv, &spv_len);
    unlink(tmp_spv);
    if (!spv || spv_len < 20u || (spv_len & 3u) != 0u) {
        free(spv);
        diag_add(diags, in_path, 1, 1, false, "SH021", "glslc produced invalid SPIR-V output", "");
        return false;
    }
    *out_bytes = spv;
    *out_len   = spv_len;
    return true;
}

/* ==================== Header Emission Helpers ==================== */

static void emit_u8_array(FILE *fp, const char *sym, const uint8_t *data, size_t len) {
    fprintf(fp, "static const uint8_t %s[%zuu] = {\n", sym, len);
    for (size_t i = 0u; i < len; i++) {
        if ((i % 16u) == 0u) fputs("    ", fp);
        fprintf(fp, "0x%02x", data[i]);
        if (i + 1u < len) fputc(',', fp);
        if ((i % 16u) == 15u || i + 1u == len) fputc('\n', fp);
    }
    fputs("};\n", fp);
}

static void emit_cstr_bytes(FILE *fp, const char *sym, const char *str, size_t len) {
    fprintf(fp, "static const char %s[%zuu] = {\n", sym, len + 1u);
    for (size_t i = 0u; i <= len; i++) {
        uint8_t b = (i < len) ? (uint8_t)str[i] : 0u;
        if ((i % 16u) == 0u) fputs("    ", fp);
        fprintf(fp, "0x%02x", b);
        if (i < len) fputc(',', fp);
        if ((i % 16u) == 15u || i == len) fputc('\n', fp);
    }
    fputs("};\n", fp);
}

static void emit_spv_words(FILE *fp, const char *sym, const uint8_t *data, size_t len) {
    size_t words = len / 4u;
    fprintf(fp, "static const uint32_t %s[%zuu] = {\n", sym, words);
    for (size_t i = 0u; i < words; i++) {
        const uint8_t *p = data + i * 4u;
        uint32_t w = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        if ((i % 8u) == 0u) fputs("    ", fp);
        fprintf(fp, "0x%08xu", w);
        if (i + 1u < words) fputc(',', fp);
        if ((i % 8u) == 7u || i + 1u == words) fputc('\n', fp);
    }
    fputs("};\n", fp);
}

static bool deflate_and_verify(const uint8_t *raw, size_t raw_len,
                               uint8_t **out_z, size_t *out_zlen) {
    *out_z = NULL; *out_zlen = 0u;
    if (!raw || raw_len == 0u) return false;
    size_t zlen = 0u;
    uint8_t *z = ig_deflate_raw(raw, raw_len, &zlen);
    if (!z || zlen == 0u) { free(z); return false; }

    uint8_t *chk = (uint8_t *)malloc(raw_len);
    if (!chk) { free(z); return false; }
    size_t chk_len = 0u;
    bool ok = ig_minipng_inflate_raw(z, zlen, chk, raw_len, &chk_len) &&
              chk_len == raw_len && memcmp(raw, chk, raw_len) == 0;
    free(chk);
    if (!ok) { free(z); return false; }
    *out_z = z;
    *out_zlen = zlen;
    return true;
}

static void sanitize_ident(const char *in, char *out, size_t cap, bool upper) {
    size_t o = 0u;
    for (size_t i = 0u; in[i] && o + 1u < cap; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '_') {
            out[o++] = (char)(upper ? toupper(c) : tolower(c));
        } else {
            out[o++] = '_';
        }
    }
    if (o == 0u && cap > 1u) out[o++] = 's';
    out[o] = '\0';
}

/* ==================== Subcommand: `igni shader init` ==================== */

static const char *const k_shader_template =
    "#version 450\n"
    "\n"
    "/*\n"
    " * Igni IG_SHADER_CANVAS Fragment Shader (Single-Source GLSL 450)\n"
    " * Compile for Vulkan SPIR-V + WebGPU WGSL + WebGL2 GLSL ES 3.00:\n"
    " *   igni shader check <this_file.frag>\n"
    " *   igni shader compile <this_file.frag> --out build/shaders/my_fx.h --prefix my_fx\n"
    " *\n"
    " * Fixed 512-byte (32 x vec4, std140) UBO contract across all 3 GPU backends:\n"
    " *   u_rect_px      : (x, y, w, h) physical pixels of this canvas\n"
    " *   u_clip_rect    : (x0, y0, x1, y1) ancestor clip bounds in physical px\n"
    " *   u_clip_radii   : (tl, tr, br, bl) ancestor clip corner radii\n"
    " *   u_radii        : (tl, tr, br, bl) canvas own corner radii\n"
    " *   u_time_dpi     : (time_sec, dt_sec, dpi_scale, is_dark)\n"
    " *   u_flags        : (opacity, reduced_motion, pointer_local_x, pointer_local_y)\n"
    " *   u_theme_bg     : theme SURFACE_BASE sRGB RGBA\n"
    " *   u_theme_accent : theme ACCENT sRGB RGBA\n"
    " *   u_params[24]   : 96 app-supplied floats via ig_shader_canvas_set_params()\n"
    " */\n"
    "\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px;\n"
    "    vec4 u_clip_rect;\n"
    "    vec4 u_clip_radii;\n"
    "    vec4 u_radii;\n"
    "    vec4 u_time_dpi;\n"
    "    vec4 u_flags;\n"
    "    vec4 u_theme_bg;\n"
    "    vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "\n"
    "layout(location = 0) out vec4 out_color;\n"
    "\n"
    "float srgb_to_lin_1(float c) {\n"
    "    c = clamp(c, 0.0, 1.0);\n"
    "    return (c <= 0.04045) ? (c / 12.92) : pow((c + 0.055) / 1.055, 2.4);\n"
    "}\n"
    "\n"
    "vec3 srgb_to_lin(vec3 c) {\n"
    "    return vec3(srgb_to_lin_1(c.r), srgb_to_lin_1(c.g), srgb_to_lin_1(c.b));\n"
    "}\n"
    "\n"
    "float sd_rbox(vec2 p, vec2 b, vec4 r) {\n"
    "    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y)\n"
    "                            : ((p.y > 0.0) ? r.w : r.x);\n"
    "    rad = min(rad, min(b.x, b.y));\n"
    "    vec2 q = abs(p) - b + vec2(rad);\n"
    "    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "    /* Ancestor clip + own rounded-rect anti-aliased mask */\n"
    "    vec2 clip_c = 0.5 * (u_clip_rect.xy + u_clip_rect.zw);\n"
    "    vec2 clip_h = max(0.5 * (u_clip_rect.zw - u_clip_rect.xy), vec2(0.0));\n"
    "    float m_clip = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_screen_px - clip_c, clip_h, u_clip_radii));\n"
    "\n"
    "    vec2 sz = max(u_rect_px.zw, vec2(1.0));\n"
    "    float m_own = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_local_px - 0.5 * sz, 0.5 * sz, u_radii));\n"
    "    float mask = m_clip * m_own * clamp(u_flags.x, 0.0, 1.0);\n"
    "    if (mask <= 0.001) discard;\n"
    "\n"
    "    float tm = u_time_dpi.x;\n"
    "    float intensity = (u_params[0].x > 0.001) ? clamp(u_params[0].x, 0.0, 1.5) : 1.0;\n"
    "    bool is_dark = (u_time_dpi.w > 0.5);\n"
    "\n"
    "    vec3 bg_lin  = srgb_to_lin(u_theme_bg.rgb);\n"
    "    vec3 acc_lin = srgb_to_lin(u_theme_accent.rgb);\n"
    "\n"
    "    vec2 p = v_uv - vec2(0.5 + 0.12 * sin(tm * 0.7), 0.5 + 0.10 * cos(tm * 0.5));\n"
    "    float glow = exp(-dot(p, p) * 6.5) * intensity;\n"
    "    vec3 col = is_dark ? (bg_lin + acc_lin * glow * 0.28)\n"
    "                       : mix(bg_lin, acc_lin, clamp(glow * 0.24, 0.0, 0.45));\n"
    "\n"
    "    /* Output premultiplied linear-light RGBA16F */\n"
    "    out_color = vec4(col * mask, mask);\n"
    "}\n";

static int cmd_shader_init(int argc, char **argv) {
    const char *out_path = NULL;
    bool force = false;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--force") == 0 || strcmp(argv[i], "-f") == 0) force = true;
        else if (argv[i][0] != '-') out_path = argv[i];
    }
    if (!out_path) {
        fprintf(stderr, "Usage: igni shader init <out.frag> [--force]\n");
        return 2;
    }
    if (!force && access(out_path, F_OK) == 0) {
        fprintf(stderr, "igni shader init: '%s' already exists (pass --force to overwrite)\n", out_path);
        return 1;
    }
    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        fprintf(stderr, "igni shader init: cannot write '%s': %s\n", out_path, strerror(errno));
        return 1;
    }
    fputs(k_shader_template, fp);
    fclose(fp);
    printf("Created portable Igni GLSL 450 shader template: %s\n"
           "Next steps:\n"
           "  1. Lint:    igni shader check %s\n"
           "  2. Compile: igni shader compile %s --out build/shaders/my_fx.h --prefix my_fx\n",
           out_path, out_path, out_path);
    return 0;
}

/* ==================== Subcommand: `igni shader check` ==================== */

static int cmd_shader_check(int argc, char **argv) {
    bool json = false;
    const char *files[128];
    int nfiles = 0;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) json = true;
        else if (argv[i][0] != '-' && nfiles < 128) files[nfiles++] = argv[i];
    }
    if (nfiles == 0) {
        fprintf(stderr, "Usage: igni shader check [--json] <files...>\n");
        return 2;
    }

    sh_diags_t diags;
    diags_init(&diags);

    for (int fi = 0; fi < nfiles; fi++) {
        size_t slen = 0u;
        uint8_t *raw = read_whole_file(files[fi], &slen);
        if (!raw) {
            diag_add(&diags, files[fi], 1, 1, false, "SH000", "cannot read input shader file", "");
            continue;
        }
        sh_lex_t lx;
        sh_arena_t arena;
        arena_init(&arena);
        size_t err_before = diags.errors;
        lex_source(&lx, files[fi], (const char *)raw, slen, &diags);
        if (diags.errors == err_before) {
            sh_parser_t parser = { .lx = &lx, .pos = 0u, .arena = &arena, .diags = &diags };
            sh_prog_t prog;
            parse_program(&parser, &prog);
            if (diags.errors == err_before) {
                sema_check(&prog, files[fi], &diags);
            }
        }
        free(lx.toks);
        arena_free(&arena);
        free(raw);
    }

    bool ok = (diags.errors == 0u);
    if (json) {
        printf("{\"ok\":%s,\"files\":%d,\"errors\":%zu,\"warnings\":%zu,\"diagnostics\":",
               ok ? "true" : "false", nfiles, diags.errors, diags.warnings);
        diags_print_json_array(&diags, stdout);
        printf("}\n");
    } else {
        if (diags.count > 0u) diags_print_human(&diags, stderr);
        if (ok) {
            printf("igni shader check: %d file%s OK (0 errors, %zu warning%s)\n",
                   nfiles, nfiles == 1 ? "" : "s",
                   diags.warnings, diags.warnings == 1u ? "" : "s");
        }
    }

    diags_free(&diags);
    return ok ? 0 : 1;
}

/* ==================== Subcommand: `igni shader compile` ==================== */

static int cmd_shader_compile(int argc, char **argv) {
    const char *in_path  = NULL;
    const char *out_path = NULL;
    const char *prefix   = NULL;
    bool json         = false;
    bool no_spv       = false;
    bool no_deflate   = false;
    bool deflate_wasm = false; /* Default: DEFLATE SPIR-V for native, plain minified WGSL/WebGL2 for Brotli-served WASM */

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0)                     json = true;
        else if (strcmp(argv[i], "--no-spv") == 0)              no_spv = true;
        else if (strcmp(argv[i], "--no-deflate") == 0)          no_deflate = true;
        else if (strcmp(argv[i], "--deflate-wasm") == 0)        deflate_wasm = true;
        else if (strcmp(argv[i], "--deflate-native-only") == 0) deflate_wasm = false;
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc)    out_path = argv[++i];
        else if (strcmp(argv[i], "--prefix") == 0 && i + 1 < argc) prefix   = argv[++i];
        else if (argv[i][0] != '-') in_path = argv[i];
    }

    if (!in_path || !out_path || !prefix) {
        fprintf(stderr, "Usage: igni shader compile [--json] <in.frag> --out <out.h> --prefix <NAME> [--no-spv] [--deflate-wasm] [--no-deflate]\n");
        return 2;
    }

    sh_diags_t diags;
    diags_init(&diags);

    size_t src_len = 0u;
    uint8_t *raw = read_whole_file(in_path, &src_len);
    if (!raw) {
        diag_add(&diags, in_path, 1, 1, false, "SH000", "cannot read input shader file", "");
        if (json) {
            printf("{\"ok\":false,\"diagnostics\":"); diags_print_json_array(&diags, stdout); printf("}\n");
        } else {
            diags_print_human(&diags, stderr);
        }
        diags_free(&diags);
        return 1;
    }

    sh_lex_t lx;
    sh_arena_t arena;
    arena_init(&arena);
    sh_prog_t prog;
    memset(&prog, 0, sizeof(prog));

    lex_source(&lx, in_path, (const char *)raw, src_len, &diags);
    if (diags.errors == 0u) {
        sh_parser_t parser = { .lx = &lx, .pos = 0u, .arena = &arena, .diags = &diags };
        parse_program(&parser, &prog);
        if (diags.errors == 0u) {
            sema_check(&prog, in_path, &diags);
        }
    }

    if (diags.errors > 0u) {
        if (json) {
            printf("{\"ok\":false,\"input\":"); json_escape_fputs(stdout, in_path);
            printf(",\"diagnostics\":"); diags_print_json_array(&diags, stdout);
            printf("}\n");
        } else {
            diags_print_human(&diags, stderr);
        }
        free(lx.toks);
        arena_free(&arena);
        free(raw);
        diags_free(&diags);
        return 1;
    }

    /* Emit minified WGSL and WebGL2 GLSL ES 3.00 */
    sh_sb_t wgsl_sb, gl2_sb;
    emit_wgsl(&prog, &wgsl_sb);
    emit_webgl2(&prog, &gl2_sb);

    /* Compile Vulkan SPIR-V via direct fork/exec glslc -Os */
    uint8_t *spv_raw = NULL;
    size_t   spv_raw_len = 0u;
    if (!no_spv) {
        compile_spirv_glslc(in_path, &spv_raw, &spv_raw_len, &diags);
    }

    if (diags.errors > 0u) {
        if (json) {
            printf("{\"ok\":false,\"input\":"); json_escape_fputs(stdout, in_path);
            printf(",\"diagnostics\":"); diags_print_json_array(&diags, stdout);
            printf("}\n");
        } else {
            diags_print_human(&diags, stderr);
        }
        free(spv_raw);
        sb_free(&wgsl_sb);
        sb_free(&gl2_sb);
        free(lx.toks);
        arena_free(&arena);
        free(raw);
        diags_free(&diags);
        return 1;
    }

    /* DEFLATE compress & roundtrip-verify */
    uint8_t *wgsl_z = NULL, *gl2_z = NULL, *spv_z = NULL;
    size_t   wgsl_zlen = 0u, gl2_zlen = 0u, spv_zlen = 0u;
    bool use_wgsl_z = false, use_gl2_z = false, use_spv_z = false;

    if (!no_deflate) {
        if (deflate_wasm) {
            if (deflate_and_verify((const uint8_t *)wgsl_sb.data, wgsl_sb.len, &wgsl_z, &wgsl_zlen) &&
                wgsl_zlen < wgsl_sb.len) {
                use_wgsl_z = true;
            }
            if (deflate_and_verify((const uint8_t *)gl2_sb.data, gl2_sb.len, &gl2_z, &gl2_zlen) &&
                gl2_zlen < gl2_sb.len) {
                use_gl2_z = true;
            }
        }
        if (spv_raw && spv_raw_len > 0u &&
            deflate_and_verify(spv_raw, spv_raw_len, &spv_z, &spv_zlen) &&
            spv_zlen < spv_raw_len) {
            use_spv_z = true;
        }
    }

    char pfx_lo[96], pfx_hi[96];
    sanitize_ident(prefix, pfx_lo, sizeof(pfx_lo), false);
    sanitize_ident(prefix, pfx_hi, sizeof(pfx_hi), true);

    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        diag_add(&diags, out_path, 1, 1, false, "SH022", "cannot open output header for writing", strerror(errno));
        if (json) {
            printf("{\"ok\":false,\"diagnostics\":"); diags_print_json_array(&diags, stdout); printf("}\n");
        } else {
            diags_print_human(&diags, stderr);
        }
        free(wgsl_z); free(gl2_z); free(spv_z); free(spv_raw);
        sb_free(&wgsl_sb); sb_free(&gl2_sb);
        free(lx.toks); arena_free(&arena); free(raw); diags_free(&diags);
        return 1;
    }

    size_t wgsl_out_sz = use_wgsl_z ? wgsl_zlen : (wgsl_sb.len + 1u);
    size_t gl2_out_sz  = use_gl2_z  ? gl2_zlen  : (gl2_sb.len + 1u);
    size_t spv_out_sz  = spv_raw ? (use_spv_z ? spv_zlen : spv_raw_len) : 0u;

    fprintf(fp,
            "/* AUTO-GENERATED by `igni shader compile` from %s — DO NOT EDIT. */\n"
            "#ifndef IGNI_SHADER_%s_H\n"
            "#define IGNI_SHADER_%s_H\n\n"
            "#include <igni/core/ig_shader.h>\n\n"
            "#ifdef __wasm__\n",
            in_path, pfx_hi, pfx_hi);

    char sym[160];
    if (use_wgsl_z) {
        fprintf(fp, "/* WebGPU WGSL: min %zu B -> DEFLATE %zu B */\n", wgsl_sb.len, wgsl_zlen);
        snprintf(sym, sizeof(sym), "k_%s_wgsl_z", pfx_lo);
        emit_u8_array(fp, sym, wgsl_z, wgsl_zlen);
        fprintf(fp, "#define K_%s_WGSL_RAW_SIZE %zuu\n\n", pfx_hi, wgsl_sb.len);
    } else {
        fprintf(fp, "/* WebGPU WGSL: raw minified %zu B */\n", wgsl_sb.len);
        snprintf(sym, sizeof(sym), "k_%s_wgsl", pfx_lo);
        emit_cstr_bytes(fp, sym, wgsl_sb.data, wgsl_sb.len);
        fputc('\n', fp);
    }

    if (use_gl2_z) {
        fprintf(fp, "/* WebGL2 GLSL ES 3.00: min %zu B -> DEFLATE %zu B */\n", gl2_sb.len, gl2_zlen);
        snprintf(sym, sizeof(sym), "k_%s_webgl2_z", pfx_lo);
        emit_u8_array(fp, sym, gl2_z, gl2_zlen);
        fprintf(fp, "#define K_%s_WEBGL2_RAW_SIZE %zuu\n", pfx_hi, gl2_sb.len);
    } else {
        fprintf(fp, "/* WebGL2 GLSL ES 3.00: raw minified %zu B */\n", gl2_sb.len);
        snprintf(sym, sizeof(sym), "k_%s_webgl2", pfx_lo);
        emit_cstr_bytes(fp, sym, gl2_sb.data, gl2_sb.len);
    }

    fputs("#else\n", fp);
    if (spv_raw && spv_raw_len > 0u) {
        if (use_spv_z) {
            fprintf(fp, "/* Vulkan SPIR-V: raw %zu B -> DEFLATE %zu B */\n", spv_raw_len, spv_zlen);
            snprintf(sym, sizeof(sym), "k_%s_spv_z", pfx_lo);
            emit_u8_array(fp, sym, spv_z, spv_zlen);
            fprintf(fp, "#define K_%s_SPV_RAW_SIZE %zuu\n", pfx_hi, spv_raw_len);
        } else {
            fprintf(fp, "/* Vulkan SPIR-V: raw %zu B */\n", spv_raw_len);
            snprintf(sym, sizeof(sym), "k_%s_spv", pfx_lo);
            emit_spv_words(fp, sym, spv_raw, spv_raw_len);
        }
    } else {
        fputs("/* Vulkan SPIR-V skipped (--no-spv) */\n", fp);
    }
    fputs("#endif\n\n", fp);

    fprintf(fp,
            "static inline ig_shader_desc_t ig_shader_desc_%s(const char *name) {\n"
            "    ig_shader_desc_t d = {\n"
            "        .name = name,\n"
            "#ifdef __wasm__\n",
            pfx_lo);
    if (use_wgsl_z) {
        fprintf(fp,
                "        .wgsl_deflate        = k_%s_wgsl_z,\n"
                "        .wgsl_deflate_size   = (uint32_t)sizeof(k_%s_wgsl_z),\n"
                "        .wgsl_raw_size       = K_%s_WGSL_RAW_SIZE,\n",
                pfx_lo, pfx_lo, pfx_hi);
    } else {
        fprintf(fp, "        .wgsl_src            = k_%s_wgsl,\n", pfx_lo);
    }
    if (use_gl2_z) {
        fprintf(fp,
                "        .webgl2_deflate      = k_%s_webgl2_z,\n"
                "        .webgl2_deflate_size = (uint32_t)sizeof(k_%s_webgl2_z),\n"
                "        .webgl2_raw_size     = K_%s_WEBGL2_RAW_SIZE,\n",
                pfx_lo, pfx_lo, pfx_hi);
    } else {
        fprintf(fp, "        .glsl_es300_src      = k_%s_webgl2,\n", pfx_lo);
    }
    fputs("#else\n", fp);
    if (spv_raw && spv_raw_len > 0u) {
        if (use_spv_z) {
            fprintf(fp,
                    "        .spv_deflate         = k_%s_spv_z,\n"
                    "        .spv_deflate_size    = (uint32_t)sizeof(k_%s_spv_z),\n"
                    "        .spv_raw_size        = K_%s_SPV_RAW_SIZE,\n",
                    pfx_lo, pfx_lo, pfx_hi);
        } else {
            fprintf(fp,
                    "        .spirv_words         = k_%s_spv,\n"
                    "        .spirv_word_count    = (uint32_t)(sizeof(k_%s_spv) / sizeof(k_%s_spv[0])),\n",
                    pfx_lo, pfx_lo, pfx_lo);
        }
    }
    fprintf(fp,
            "#endif\n"
            "    };\n"
            "    return d;\n"
            "}\n\n"
            "#endif /* IGNI_SHADER_%s_H */\n",
            pfx_hi);
    fclose(fp);

    if (json) {
        printf("{\"ok\":true,\"input\":"); json_escape_fputs(stdout, in_path);
        printf(",\"out\":"); json_escape_fputs(stdout, out_path);
        printf(",\"prefix\":"); json_escape_fputs(stdout, pfx_lo);
        printf(",\"source_bytes\":%zu,"
               "\"wgsl\":{\"min_bytes\":%zu,\"packed_bytes\":%zu,\"deflate\":%s},"
               "\"webgl2\":{\"min_bytes\":%zu,\"packed_bytes\":%zu,\"deflate\":%s},"
               "\"spirv\":{\"skipped\":%s,\"raw_bytes\":%zu,\"packed_bytes\":%zu,\"deflate\":%s},"
               "\"diagnostics\":[]}\n",
               src_len,
               wgsl_sb.len, wgsl_out_sz, use_wgsl_z ? "true" : "false",
               gl2_sb.len,  gl2_out_sz,  use_gl2_z  ? "true" : "false",
               no_spv ? "true" : "false", spv_raw_len, spv_out_sz, use_spv_z ? "true" : "false");
    } else {
        printf("igni shader compile: %s -> %s\n"
               "  WGSL   : %5zu B min -> %5zu B %s\n"
               "  WebGL2 : %5zu B min -> %5zu B %s\n",
               in_path, out_path,
               wgsl_sb.len, wgsl_out_sz, use_wgsl_z ? "DEFLATE" : "raw",
               gl2_sb.len,  gl2_out_sz,  use_gl2_z  ? "DEFLATE" : "raw");
        if (!no_spv) {
            printf("  SPIR-V : %5zu B raw -> %5zu B %s\n",
                   spv_raw_len, spv_out_sz, use_spv_z ? "DEFLATE" : "raw");
        }
    }

    free(wgsl_z); free(gl2_z); free(spv_z); free(spv_raw);
    sb_free(&wgsl_sb); sb_free(&gl2_sb);
    free(lx.toks); arena_free(&arena); free(raw); diags_free(&diags);
    return 0;
}

/* ==================== Help & Dispatch ==================== */

static void print_shader_help(void) {
    printf("igni shader — Single-Source Fragment Shader Linter, Transpiler & DEFLATE Packer\n\n"
           "Author ONE canonical Vulkan GLSL 450 fragment shader (.frag) and compile it cleanly\n"
           "into Vulkan SPIR-V, minified WebGPU WGSL, and minified WebGL2 GLSL ES 3.00 packed into\n"
           "a single target-guarded C11 header (zero external transpilers, zero hand-ported duplicates).\n\n"
           "Usage:\n"
           "  igni shader init <out.frag> [--force]\n"
           "      Scaffold a starter IG_SHADER_CANVAS GLSL 450 template with the portable Igni ABI.\n\n"
           "  igni shader check [--json] <files...>\n"
           "      Parse and type-check shaders against Igni's portable GLSL 450 fragment subset.\n"
           "      Reports exact file:line:col diagnostics with concrete fix hints.\n\n"
           "  igni shader compile [--json] <in.frag> --out <out.h> --prefix <NAME> [--no-spv] [--deflate-wasm] [--no-deflate]\n"
           "      Transpile, minify, compile SPIR-V (via glslc -Os), DEFLATE-pack SPIR-V for native\n"
           "      (emitting plain minified WGSL + WebGL2 by default so HTTP Brotli achieves the\n"
           "      smallest wire transfer; pass --deflate-wasm to DEFLATE-pack web targets too),\n"
           "      and emit one self-contained C11 header exposing:\n"
           "        ig_shader_desc_<NAME>(const char *shader_name)\n\n"
           "Portable Igni GLSL 450 Subset:\n"
           "  UBO (std140, set=0, binding=0): u_rect_px, u_clip_rect, u_clip_radii, u_radii,\n"
           "                                  u_time_dpi, u_flags, u_theme_bg, u_theme_accent, u_params[24]\n"
           "  Inputs (locations 0..2):        v_uv, v_local_px, v_screen_px (all vec2)\n"
           "  Output (location 0):            out vec4 out_color (premultiplied linear RGBA16F)\n"
           "  Types & Math:                   bool, int, uint, float, vec2..4, ivec/uvec/bvec, mat2..4,\n"
           "                                  sin/cos/tan/atan/exp/log/pow/sqrt/inversesqrt/abs/sign/\n"
           "                                  floor/ceil/fract/mod/min/max/clamp/mix/step/smoothstep/\n"
           "                                  dot/cross/length/distance/normalize/reflect/dFdx/dFdy/fwidth\n"
           "  Portability rules:              Use explicit float literals (1.0, not 1) in float math;\n"
           "                                  avoid samplers/SSBOs/double/#define/recursion; hoist\n"
           "                                  fwidth/dFdx/dFdy outside non-uniform branches.\n\n"
           "Examples:\n"
           "  igni shader init shaders/aurora.frag\n"
           "  igni shader check --json shaders/aurora.frag\n"
           "  igni shader compile shaders/aurora.frag --out build/shaders/aurora.h --prefix aurora\n");
}

int igni_cmd_shader(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0 ||
        strcmp(argv[1], "help") == 0) {
        print_shader_help();
        return 0;
    }
    const char *sub = argv[1];
    if (strcmp(sub, "init") == 0)    return cmd_shader_init(argc - 2, argv + 2);
    if (strcmp(sub, "check") == 0)   return cmd_shader_check(argc - 2, argv + 2);
    if (strcmp(sub, "compile") == 0) return cmd_shader_compile(argc - 2, argv + 2);

    fprintf(stderr, "igni shader: unknown subcommand '%s' (expected init, check, or compile; run `igni shader --help`)\n", sub);
    return 2;
}

#ifdef IGNI_SHADER_STANDALONE
int main(int argc, char **argv) {
    return igni_cmd_shader(argc, argv);
}
#endif
