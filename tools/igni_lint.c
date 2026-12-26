/*
 * igni lint — Standalone Pure-C11 Token-Aware Design-System & Core-Isolation Linter
 *
 * Multi-line ISO C11 lexer/token scanner (zero false positives in comments or strings):
 *   - CORE_ISOLATION:   include/igni/core/ and src/core/ must never include OS/POSIX/GPU/font/image headers.
 *   - NO_LEGACY_CLAY:   flags any leftover v0.3.0 Clay or immediate-mode macros/headers.
 *   - RAW_PIXEL_BP:     raw pixel viewport breakpoint comparisons instead of ig_breakpoint().
 *   - RAW_FIXED_PX:     unscaled ig_px(N > 6) layout dimensions (including multi-line calls).
 *   - RAW_COLOR_LIT:    hardcoded opaque ig_rgba()/ig_rgba_hex() literals (including multi-line calls).
 *   - DIM_FG_MUTED:     fg_muted used on readable text (checked in views & core components).
 *   - CARD_RAW_BORDER:  SURFACE_CARD paired with boxy BORDER_SUBTLE stroke (views & core components).
 *   - PIPE_CARET:       literal '|' caret hack in text strings.
 *   - SNPRINTF_SELF:            self-overlapping snprintf(buf, ..., buf).
 *   - ICON_BTN_NO_A11Y:         IG_ICON_BUTTON / ig_build_icon_button compound literal missing .a11y_label.
 *   - RAW_BOX_SLIDER:           hand-rolled pointer-drag raw-box slider instead of IG_SLIDER.
 *   - VECTOR_RAW_PX_STROKE:     unscaled raw-pixel IG_NODE_VECTOR stroke mode or >2.5f in <=24 viewBox.
 *   - MANUAL_HOVER_BOILERPLATE: 3+ imperative pointer-state ig_node_on() listeners instead of .interactive.
 *   - COARSE_REACTIVE_SLOT:     heavy/page-scale IG_REACTIVE_SLOT callback (>60 lines / >=8 controls / heavy view).
 *
 * Usage:
 *   igni lint [--json] <file1.c> [file2.c ...]
 *
 * Escape hatch (optical/hardware constants only):
 *   Add an inline `ig-lint-ok: <reason>` block comment on the relevant line.
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FINDINGS 2048

typedef struct {
    char file[256];
    int  line;
    bool is_warning;
    char rule[40];
    char message[256];
    char fix[320];
} lint_finding_t;

static lint_finding_t g_findings[MAX_FINDINGS];
static int            g_finding_count  = 0;
static int            g_error_count    = 0;
static int            g_warning_count  = 0;
static bool           g_strict_hygiene = false;
static int            g_max_file_lines = 1000;
static int            g_max_fn_lines   = 220;

static void add_finding_ex(const char *file, int line, const char *rule,
                           const char *message, const char *fix, bool is_warning) {
    if (g_finding_count >= MAX_FINDINGS) return;
    lint_finding_t *f = &g_findings[g_finding_count++];
    snprintf(f->file, sizeof(f->file), "%s", file);
    f->line       = line;
    f->is_warning = is_warning;
    snprintf(f->rule, sizeof(f->rule), "%s", rule);
    snprintf(f->message, sizeof(f->message), "%s", message);
    snprintf(f->fix, sizeof(f->fix), "%s", fix);
    if (is_warning) g_warning_count++;
    else            g_error_count++;
}

static void add_finding(const char *file, int line, const char *rule,
                        const char *message, const char *fix) {
    add_finding_ex(file, line, rule, message, fix, false);
}

static bool is_core_path(const char *path) {
    return strstr(path, "include/igni/core/") != NULL ||
           strstr(path, "src/core/") != NULL ||
           strncmp(path, "core/", 5) == 0;
}

static bool is_toolkit_internal_path(const char *path) {
    return is_core_path(path) ||
           strstr(path, "src/backends/") != NULL ||
           strstr(path, "include/igni/backends/") != NULL;
}

static bool is_core_component_path(const char *path) {
    return strstr(path, "src/core/ig_components.c") != NULL ||
           strstr(path, "src/core/ig_comp_") != NULL ||
           strstr(path, "src/core/ig_doc.c") != NULL ||
           strstr(path, "src/core/ig_builder.c") != NULL ||
           strstr(path, "src/core/ig_shader_playground.c") != NULL;
}

/* ==================== C11 Lexer / Token Stream ==================== */

typedef enum {
    TOK_IDENT = 0,
    TOK_NUMBER,
    TOK_STRING,
    TOK_CHAR,
    TOK_PUNCT,
    TOK_PP_LINE
} tok_kind_t;

typedef struct {
    tok_kind_t  kind;
    int         line;
    const char *start;
    size_t      len;
} token_t;

typedef struct {
    token_t *items;
    size_t   count;
    size_t   cap;
    bool    *ok_lines;
    int      max_line;
    int      total_lines;
} lex_result_t;

static void lex_push(lex_result_t *lr, tok_kind_t kind, int line, const char *start, size_t len) {
    if (lr->count >= lr->cap) {
        size_t nc = lr->cap ? lr->cap * 2u : 512u;
        token_t *ni = (token_t *)realloc(lr->items, nc * sizeof(token_t));
        if (!ni) return;
        lr->items = ni;
        lr->cap = nc;
    }
    lr->items[lr->count++] = (token_t){ kind, line, start, len };
}

static void mark_ok_line(lex_result_t *lr, int line) {
    if (line <= 0) return;
    if (line >= lr->max_line) {
        int nm = lr->max_line ? lr->max_line * 2 : 256;
        while (nm <= line) nm *= 2;
        bool *nb = (bool *)realloc(lr->ok_lines, (size_t)nm * sizeof(bool));
        if (!nb) return;
        memset(nb + lr->max_line, 0, (size_t)(nm - lr->max_line) * sizeof(bool));
        lr->ok_lines = nb;
        lr->max_line = nm;
    }
    lr->ok_lines[line] = true;
}

static bool line_is_ok(const lex_result_t *lr, int line) {
    return (line > 0 && line < lr->max_line && lr->ok_lines[line]);
}

static bool tok_eq(const token_t *t, const char *s) {
    size_t sl = strlen(s);
    return t->len == sl && memcmp(t->start, s, sl) == 0;
}

static bool is_id_start(unsigned char c) { return isalpha(c) || c == '_'; }
static bool is_id_cont(unsigned char c)  { return isalnum(c) || c == '_'; }

static void lex_c11(const char *src, lex_result_t *lr) {
    memset(lr, 0, sizeof(*lr));
    const char *p = src;
    int line = 1;
    bool at_line_start = true;

    while (*p) {
        unsigned char c = (unsigned char)*p;
        if (c == '\n') {
            line++;
            at_line_start = true;
            p++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v') {
            p++;
            continue;
        }

        /* Line comment */
        if (p[0] == '/' && p[1] == '/') {
            p += 2;
            while (*p && *p != '\n') p++;
            continue;
        }

        /* Block comment — check for ig-lint-ok: <reason> */
        if (p[0] == '/' && p[1] == '*') {
            int start_line = line;
            const char *cstart = p + 2;
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/')) {
                if (*p == '\n') line++;
                p++;
            }
            const char *cend = p;
            if (p[0] == '*' && p[1] == '/') p += 2;

            /* Inspect comment body for ig-lint-ok: <non-empty> */
            const char *q = cstart;
            while (q < cend && isspace((unsigned char)*q)) q++;
            if ((size_t)(cend - q) > 11u && strncmp(q, "ig-lint-ok:", 11) == 0) {
                q += 11;
                while (q < cend && isspace((unsigned char)*q)) q++;
                if (q < cend) {
                    for (int ln = start_line; ln <= line; ln++) mark_ok_line(lr, ln);
                }
            }
            continue;
        }

        /* Preprocessor directive line (handle #include checks cleanly) */
        if (at_line_start && c == '#') {
            int pline = line;
            const char *pstart = p;
            while (*p && *p != '\n') {
                if (p[0] == '\\' && p[1] == '\n') { line++; p += 2; continue; }
                if (p[0] == '/' && p[1] == '/') break;
                if (p[0] == '/' && p[1] == '*') break;
                p++;
            }
            lex_push(lr, TOK_PP_LINE, pline, pstart, (size_t)(p - pstart));
            at_line_start = false;
            continue;
        }

        at_line_start = false;

        /* String literal */
        if (c == '"') {
            int sline = line;
            const char *sstart = p++;
            while (*p && *p != '"') {
                if (*p == '\\' && p[1]) {
                    if (p[1] == '\n') line++;
                    p += 2;
                    continue;
                }
                if (*p == '\n') line++;
                p++;
            }
            if (*p == '"') p++;
            lex_push(lr, TOK_STRING, sline, sstart, (size_t)(p - sstart));
            continue;
        }

        /* Char literal */
        if (c == '\'') {
            int cline = line;
            const char *cstart = p++;
            while (*p && *p != '\'') {
                if (*p == '\\' && p[1]) { p += 2; continue; }
                if (*p == '\n') line++;
                p++;
            }
            if (*p == '\'') p++;
            lex_push(lr, TOK_CHAR, cline, cstart, (size_t)(p - cstart));
            continue;
        }

        /* Identifier */
        if (is_id_start(c)) {
            int iline = line;
            const char *istart = p++;
            while (*p && is_id_cont((unsigned char)*p)) p++;
            lex_push(lr, TOK_IDENT, iline, istart, (size_t)(p - istart));
            continue;
        }

        /* Numeric literal */
        if (isdigit(c) || (c == '.' && isdigit((unsigned char)p[1]))) {
            int nline = line;
            const char *nstart = p++;
            while (*p && (isalnum((unsigned char)*p) || *p == '.' || *p == '_')) {
                if ((*p == 'e' || *p == 'E' || *p == 'p' || *p == 'P') &&
                    (p[1] == '+' || p[1] == '-')) {
                    p += 2;
                    continue;
                }
                p++;
            }
            lex_push(lr, TOK_NUMBER, nline, nstart, (size_t)(p - nstart));
            continue;
        }

        /* Multi-character punctuators */
        if ((p[0] == '<' && p[1] == '=') || (p[0] == '>' && p[1] == '=') ||
            (p[0] == '=' && p[1] == '=') || (p[0] == '!' && p[1] == '=') ||
            (p[0] == '-' && p[1] == '>') || (p[0] == '&' && p[1] == '&') ||
            (p[0] == '|' && p[1] == '|')) {
            lex_push(lr, TOK_PUNCT, line, p, 2u);
            p += 2;
            continue;
        }

        lex_push(lr, TOK_PUNCT, line, p, 1u);
        p++;
    }
    lr->total_lines = (src && src[0]) ? ((p > src && p[-1] == '\n') ? (line - 1) : line) : 0;
}

static void lex_free(lex_result_t *lr) {
    free(lr->items);
    free(lr->ok_lines);
    memset(lr, 0, sizeof(*lr));
}

/* ==================== Token-Level Rules ==================== */

static void check_pp_line(const char *path, bool core_file, const lex_result_t *lr, const token_t *t) {
    if (line_is_ok(lr, t->line)) return;
    char buf[512];
    size_t cp = t->len < sizeof(buf) - 1u ? t->len : sizeof(buf) - 1u;
    memcpy(buf, t->start, cp);
    buf[cp] = '\0';

    const char *p = buf + 1;
    while (*p && isspace((unsigned char)*p)) p++;
    if (strncmp(p, "include", 7) != 0) return;

    if (strstr(p, "clay.h") != NULL) {
        add_finding(path, t->line, "NO_LEGACY_CLAY",
                    "Legacy clay.h include detected",
                    "Use <igni/igni.h> DOD retained core.");
    }
    if (!core_file) return;

    static const char k_banned[] =
        "<unistd.h> <fcntl.h> <pthread.h> <dlfcn.h> <poll.h> "
        "<signal.h> <dirent.h> <errno.h> <sys/ <linux/ "
        "<wayland <vulkan <xkbcommon <ft2build <freetype "
        "<hb.h> <fontconfig <png.h> <jpeglib.h> <webp/";
    for (const char *b = k_banned; *b; ) {
        while (*b == ' ') b++;
        const char *e = b;
        while (*e && *e != ' ') e++;
        char pat[32];
        size_t pl = (size_t)(e - b);
        if (pl > 0u && pl < sizeof(pat)) {
            memcpy(pat, b, pl);
            pat[pl] = '\0';
            if (strstr(p, pat) != NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Forbidden non-ISO-C11 header '%s' in pure core file", pat);
                add_finding(path, t->line, "CORE_ISOLATION", msg,
                            "Keep include/igni/core/ and src/core/ 100% pure ISO C11; route OS/GPU via ig_backend_vtable_t.");
                return;
            }
        }
        b = e;
    }
}

static bool tok_in_list(const token_t *t, const char *words) {
    for (const char *p = words; *p; ) {
        while (*p == ' ') p++;
        const char *q = p;
        while (*q && *q != ' ') q++;
        if ((size_t)(q - p) == t->len && memcmp(t->start, p, t->len) == 0) return true;
        p = q;
    }
    return false;
}

static size_t find_matching_delim(const lex_result_t *lr, size_t start, char open_c, char close_c, int step) {
    int depth = 0;
    for (size_t i = start; i < lr->count; i = (size_t)((ptrdiff_t)i + step)) {
        if (lr->items[i].kind == TOK_PUNCT && lr->items[i].len == 1u) {
            char ch = lr->items[i].start[0];
            if (ch == open_c) depth++;
            else if (ch == close_c && --depth == 0) return i;
        }
        if (step < 0 && i == 0u) break;
    }
    return lr->count;
}

static size_t find_matching_paren(const lex_result_t *lr, size_t open_idx) {
    return find_matching_delim(lr, open_idx, '(', ')', 1);
}

static size_t find_matching_brace(const lex_result_t *lr, size_t open_idx) {
    return find_matching_delim(lr, open_idx, '{', '}', 1);
}

static bool range_has_ok(const lex_result_t *lr, int l0, int l1) {
    for (int ln = l0; ln <= l1; ln++) {
        if (line_is_ok(lr, ln)) return true;
    }
    return false;
}

static size_t find_matching_open_paren(const lex_result_t *lr, size_t close_idx) {
    return find_matching_delim(lr, close_idx, ')', '(', -1);
}

static bool is_c_control_kw(const token_t *t) {
    return tok_in_list(t, "if for while switch else do return sizeof typedef struct enum union");
}

static bool is_pure_str_expr(const lex_result_t *lr, size_t a0, size_t a1) {
    if (a0 >= a1) return true;
    bool ok = true, has_str = false;
    int depth = 0;
    size_t q_idx = a1, c_idx = a1;
    for (size_t j = a0; j < a1; j++) {
        const token_t *tj = &lr->items[j];
        if (tj->kind == TOK_STRING) {
            has_str = true;
        } else if (tj->kind == TOK_IDENT && tj->len > 0u) {
            bool caps = true;
            for (size_t k = 0u; k < tj->len; k++) {
                unsigned char ch = (unsigned char)tj->start[k];
                if (islower(ch)) { caps = false; break; }
            }
            if (!caps) ok = false;
        } else {
            ok = false;
            if (tj->kind == TOK_PUNCT) {
                char ch = tj->start[0];
                if (ch == '(' || ch == '{' || ch == '[') depth++;
                else if ((ch == ')' || ch == '}' || ch == ']') && depth > 0) depth--;
                else if (depth == 0 && ch == '?' && q_idx == a1) q_idx = j;
                else if (depth == 0 && ch == ':' && q_idx < a1 && c_idx == a1) c_idx = j;
            }
        }
    }
    if (ok && has_str) return true;
    if (q_idx < c_idx && c_idx + 1u < a1) {
        return is_pure_str_expr(lr, q_idx + 1u, c_idx) && is_pure_str_expr(lr, c_idx + 1u, a1);
    }
    return false;
}

static void check_dynamic_text_call(const char *path, const lex_result_t *lr,
                                    size_t call_idx, bool is_bind) {
    const token_t *t = &lr->items[call_idx];
    size_t open_p = call_idx + 1u;
    size_t close_p = find_matching_paren(lr, open_p);
    if (close_p >= lr->count || range_has_ok(lr, t->line, lr->items[close_p].line)) return;

    int depth = 0;
    size_t arg0_end = close_p, spec_start = close_p;
    for (size_t j = open_p + 1u; j < close_p; j++) {
        const token_t *tj = &lr->items[j];
        if (tj->kind == TOK_PUNCT) {
            char ch = tj->start[0];
            if (ch == '(' || ch == '{' || ch == '[') depth++;
            else if ((ch == ')' || ch == '}' || ch == ']') && depth > 0) depth--;
            else if (depth == 0 && ch == ',') { arg0_end = j; spec_start = j + 1u; break; }
        }
    }
    if (!is_bind && is_pure_str_expr(lr, open_p + 1u, arg0_end)) return;

    bool has_spec = (spec_start < close_p);
    bool has_lit  = (spec_start + 1u == close_p && tok_eq(&lr->items[spec_start], "NULL"));
    bool bounded  = false;
    for (size_t j = spec_start; j < close_p; j++) {
        const token_t *tj = &lr->items[j];
        if (tj->kind == TOK_PUNCT && (tok_eq(tj, "{") || tok_eq(tj, "."))) has_lit = true;
        if (j + 3u < close_p && tok_eq(tj, ".") && lr->items[j + 1u].kind == TOK_IDENT &&
            tok_eq(&lr->items[j + 2u], "=")) {
            const token_t *f = &lr->items[j + 1u], *v = &lr->items[j + 3u];
            if ((tok_eq(f, "overflow") && tok_eq(v, "IG_TEXT_ELLIPSIS")) ||
                ((tok_eq(f, "wrap") || tok_eq(f, "fixed_box")) && (tok_eq(v, "true") || tok_eq(v, "1")))) {
                bounded = true;
                break;
            }
        }
    }
    if (has_spec && !has_lit) return;
    if (!bounded) {
        add_finding_ex(path, t->line, "DYNAMIC_TEXT_UNBOUNDED",
                       "Dynamic text missing .overflow = IG_TEXT_ELLIPSIS or .wrap = true",
                       "Add .overflow = IG_TEXT_ELLIPSIS or .wrap = true, or /* ig-lint-ok: <reason> */.",
                       !g_strict_hygiene);
    }
}

static void check_hygiene_limits(const char *path, const lex_result_t *lr) {
    char msg[160], fix[320];
    if (g_max_file_lines > 0 && lr->total_lines > g_max_file_lines && !range_has_ok(lr, 1, 10)) {
        snprintf(msg, sizeof(msg), "File has %d lines (> %d)", lr->total_lines, g_max_file_lines);
        snprintf(fix, sizeof(fix),
                 "NEVER delete features or controls to shrink line count — split logical sections into #include'd <app>_<section>.h sub-headers (or chunks/<route>.c route modules) <= %d lines, or add /* ig-lint-ok: <reason> */ in top 10 lines.",
                 g_max_file_lines);
        add_finding_ex(path, 1, "FILE_TOO_LARGE", msg, fix, !g_strict_hygiene);
    }
    if (g_max_fn_lines <= 0) return;
    int bdepth = 0;
    for (size_t i = 0u; i < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_PUNCT) continue;
        if (tok_eq(t, "}")) { if (bdepth > 0) bdepth--; continue; }
        if (!tok_eq(t, "{")) continue;
        if (bdepth == 0 && i >= 2u) {
            size_t cb = find_matching_brace(lr, i);
            size_t pe = i - 1u;
            while (pe >= 2u && tok_eq(&lr->items[pe], ")")) {
                size_t op = find_matching_open_paren(lr, pe);
                if (op < lr->count && op >= 2u && tok_eq(&lr->items[op - 1u], "__attribute__")) {
                    pe = op - 2u;
                    continue;
                }
                if (op < lr->count && op >= 1u && lr->items[op - 1u].kind == TOK_IDENT &&
                    !is_c_control_kw(&lr->items[op - 1u]) && cb < lr->count) {
                    const token_t *fn = &lr->items[op - 1u];
                    int flines = lr->items[cb].line - fn->line + 1;
                    if (flines > g_max_fn_lines && !range_has_ok(lr, fn->line > 1 ? fn->line - 1 : 1, t->line)) {
                        snprintf(msg, sizeof(msg), "Function '%.*s' has %d lines (> %d)",
                                 (int)(fn->len < 48u ? fn->len : 48u), fn->start, flines, g_max_fn_lines);
                        snprintf(fix, sizeof(fix),
                                 "NEVER delete features or controls to shrink line count — split logical sections into static void mount_<section>(...) helpers <= %d lines (or #include'd <app>_<section>.h sub-headers), or add /* ig-lint-ok: <reason> */.",
                                 g_max_fn_lines);
                        add_finding_ex(path, fn->line, "FUNCTION_TOO_LARGE", msg, fix, !g_strict_hygiene);
                    }
                }
                break;
            }
        }
        bdepth++;
    }
}

static void check_card_raw_border_range(const char *path, const lex_result_t *lr,
                                        int report_line, size_t open_idx, size_t close_idx) {
    if (close_idx >= lr->count) return;
    if (range_has_ok(lr, report_line, lr->items[close_idx].line)) return;

    bool has_card_bg   = false;
    bool has_subtle_bd = false;
    int depth = 0;
    int field = 0; /* 0 = other, 1 = .bg_tok = ..., 2 = .border_tok = ... */
    for (size_t j = open_idx + 1u; j < close_idx; j++) {
        const token_t *tj = &lr->items[j];
        if (tj->kind == TOK_PUNCT) {
            if (tok_eq(tj, "{") || tok_eq(tj, "(")) { depth++; continue; }
            if (tok_eq(tj, "}") || tok_eq(tj, ")")) { if (depth > 0) depth--; continue; }
            if (depth == 0 && tok_eq(tj, ",")) { field = 0; continue; }
            if (depth == 0 && tok_eq(tj, ".") && j + 2u < close_idx &&
                lr->items[j + 1u].kind == TOK_IDENT && tok_eq(&lr->items[j + 2u], "=")) {
                if (tok_eq(&lr->items[j + 1u], "bg_tok")) field = 1;
                else if (tok_eq(&lr->items[j + 1u], "border_tok")) field = 2;
                else field = 0;
                j += 2u;
                continue;
            }
        }
        if (tj->kind == TOK_IDENT) {
            if (field == 1 && tok_eq(tj, "IG_TOK_SURFACE_CARD"))  has_card_bg = true;
            if (field == 2 && tok_eq(tj, "IG_TOK_BORDER_SUBTLE")) has_subtle_bd = true;
        }
    }
    if (has_card_bg && has_subtle_bd) {
        add_finding(path, report_line, "CARD_RAW_BORDER",
                    "SURFACE_CARD container paired with boxy 4-sided BORDER_SUBTLE stroke",
                    "Use stepped tonal elevation + .inner_rim = 0.145f (omit BORDER_SUBTLE on cards), or add /* ig-lint-ok: <reason> */.");
    }
}

static void check_card_raw_border_brace(const char *path, const lex_result_t *lr,
                                        int report_line, size_t brace_idx) {
    check_card_raw_border_range(path, lr, report_line, brace_idx, find_matching_brace(lr, brace_idx));
}

static double parse_tok_double(const token_t *t) {
    char num[64];
    size_t cp = t->len < sizeof(num) - 1u ? t->len : sizeof(num) - 1u;
    memcpy(num, t->start, cp);
    num[cp] = '\0';
    return ig_tool_strtod(num, NULL);
}

static bool is_bp_var(const token_t *t) {
    return tok_in_list(t, "avail_w win_w content_w panel_w width height");
}

static bool is_cmp_op(const token_t *t) {
    return tok_in_list(t, "< <= > >=");
}

static void check_snprintf_self(const char *path, const lex_result_t *lr, size_t i) {
    const token_t *t = &lr->items[i];
    size_t close_idx = find_matching_paren(lr, i + 1u);
    if (close_idx >= lr->count || lr->items[i + 2u].kind != TOK_IDENT ||
        range_has_ok(lr, t->line, lr->items[close_idx].line)) {
        return;
    }
    const token_t *dst = &lr->items[i + 2u];
    if (i + 3u >= close_idx || !tok_eq(&lr->items[i + 3u], ",")) return;
    for (size_t j = i + 4u; j < close_idx; j++) {
        if (lr->items[j].kind != TOK_IDENT) continue;
        if (lr->items[j].len != dst->len ||
            memcmp(lr->items[j].start, dst->start, dst->len) != 0) continue;
        bool is_sizeof = (j >= 2u && tok_eq(&lr->items[j - 1u], "(") &&
                          tok_eq(&lr->items[j - 2u], "sizeof"));
        bool is_member = (j >= 1u && (tok_eq(&lr->items[j - 1u], ".") ||
                                      tok_eq(&lr->items[j - 1u], "->")));
        if (!is_sizeof && !is_member) {
            add_finding(path, t->line, "SNPRINTF_SELF",
                        "Possible self-overlapping snprintf(buf, ..., buf) (UB in C11)",
                        "Format into a temporary buffer or append via ig_str_buf_t.");
            return;
        }
    }
}

#include "igni_lint_offroad.h"
#include "igni_lint_antislop.h"

static void lint_file(const char *path, bool inherited_short_names) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        add_finding(path, 0, "IO_ERROR", "Unable to open file", "Check path");
        return;
    }
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return; }
    rewind(fp);
    char *src = (char *)malloc((size_t)sz + 1u);
    if (!src) { fclose(fp); return; }
    size_t rd = fread(src, 1u, (size_t)sz, fp);
    src[rd] = '\0';
    fclose(fp);

    bool core_file       = is_core_path(path);
    bool internal_file   = is_toolkit_internal_path(path);
    bool component_file  = is_core_component_path(path);

    lex_result_t lr;
    lex_c11(src, &lr);
    check_hygiene_limits(path, &lr);
    bool has_short_names = inherited_short_names ||
                           offroad_detect_short_names(&lr, offroad_is_header_path(path));

    for (size_t i = 0u; i < lr.count; i++) {
        const token_t *t = &lr.items[i];

        if (t->kind == TOK_PP_LINE) {
            check_pp_line(path, core_file, &lr, t);
            continue;
        }

        if (t->kind == TOK_STRING) {
            if (!line_is_ok(&lr, t->line) &&
                (tok_eq(t, "\"%s|\"") || tok_eq(t, "\"|\""))) {
                add_finding(path, t->line, "PIPE_CARET",
                            "Literal ASCII '|' caret hack detected",
                            "Use IG_TEXTFIELD / IG_CODE_EDITOR with analytical 2px SDF caret.");
            }
            continue;
        }

        if (t->kind != TOK_IDENT) continue;

        /* 1. Zero legacy Clay leftovers */
        if (!line_is_ok(&lr, t->line) &&
            tok_in_list(t, "CLAY CLAY_ID CLAY_TEXT Clay_Layout iui_w_button ig_w_button")) {
            add_finding(path, t->line, "NO_LEGACY_CLAY",
                        "Legacy v0.3.0 Clay or immediate-mode API reference detected",
                        "Migrate cleanly onto " IGNI_VERSION_TAG " DOD retained builder API (IG_BOX, IG_CARD, IG_BUTTON, etc.).");
        }

        /* 2. Self-overlapping snprintf(buf, ..., buf) (multi-line safe) */
        if (tok_eq(t, "snprintf") && i + 2u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
            check_snprintf_self(path, &lr, i);
        }

        if (internal_file && !component_file) continue;

        /* 2b. CARD_RAW_BORDER: flat BOX(...) / (ig_box_t){ ... } / (ig_style_t){ ... } / .style = { ... }
         * pairing SURFACE_CARD + BORDER_SUBTLE. Checked across both user views AND core component files. */
        if (has_short_names && tok_eq(t, "BOX") &&
            i + 1u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
            check_card_raw_border_range(path, &lr, t->line, i + 1u, find_matching_paren(&lr, i + 1u));
        } else if (tok_eq(t, "ig_box_t")) {
            if (i >= 1u && tok_eq(&lr.items[i - 1u], "(") &&
                i + 2u < lr.count && tok_eq(&lr.items[i + 1u], ")") &&
                tok_eq(&lr.items[i + 2u], "{")) {
                check_card_raw_border_brace(path, &lr, t->line, i + 2u);
            } else if (i + 3u < lr.count && lr.items[i + 1u].kind == TOK_IDENT &&
                       tok_eq(&lr.items[i + 2u], "=") && tok_eq(&lr.items[i + 3u], "{")) {
                check_card_raw_border_brace(path, &lr, t->line, i + 3u);
            }
        } else if (i >= 1u && tok_eq(&lr.items[i - 1u], ".") && tok_eq(t, "style") &&
                   i + 2u < lr.count && tok_eq(&lr.items[i + 1u], "=")) {
            size_t brace_idx = i + 2u;
            if (brace_idx < lr.count && tok_eq(&lr.items[brace_idx], "(")) {
                size_t cp = find_matching_paren(&lr, brace_idx);
                if (cp < lr.count) brace_idx = cp + 1u;
            }
            if (brace_idx < lr.count && tok_eq(&lr.items[brace_idx], "{")) {
                check_card_raw_border_brace(path, &lr, t->line, brace_idx);
            }
        } else if (tok_eq(t, "ig_style_t") && i >= 1u && tok_eq(&lr.items[i - 1u], "(") &&
                   i + 2u < lr.count && tok_eq(&lr.items[i + 1u], ")") &&
                   tok_eq(&lr.items[i + 2u], "{") &&
                   !(i >= 3u && tok_eq(&lr.items[i - 2u], "=") && tok_eq(&lr.items[i - 3u], "style"))) {
            check_card_raw_border_brace(path, &lr, t->line, i + 2u);
        }

        /* 2c. fg_muted on readable copy (checked across both views AND core component files) */
        if (tok_eq(t, "fg_muted") && !line_is_ok(&lr, t->line)) {
            add_finding(path, t->line, "DIM_FG_MUTED",
                        "ANSI fg_muted used directly in UI view or component",
                        "Use IG_TOK_FG_SECONDARY or IG_TOK_FG_TERTIARY derived from fg_bright.");
        }

        if (internal_file) continue;

        /* 2d. Unconstrained dynamic text (IG_TEXT / IG_TEXT_BIND / TEXT / TEXT_BIND) */
        if (i + 1u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
            bool is_ig_text      = tok_eq(t, "IG_TEXT");
            bool is_ig_text_bind = tok_eq(t, "IG_TEXT_BIND") || tok_eq(t, "IG_TEXT_SIG");
            bool is_short_text      = has_short_names && tok_eq(t, "TEXT");
            bool is_short_text_bind = has_short_names && (tok_eq(t, "TEXT_BIND") || tok_eq(t, "TEXT_SIG"));
            if (is_ig_text || is_short_text) {
                check_dynamic_text_call(path, &lr, i, false);
            } else if (is_ig_text_bind || is_short_text_bind) {
                check_dynamic_text_call(path, &lr, i, true);
            }
        }

        /* 3. IG_ICON_BUTTON / ICON_BUTTON / ig_build_icon_button missing .a11y_label */
        if ((tok_eq(t, "IG_ICON_BUTTON") || tok_eq(t, "ig_build_icon_button") ||
             (has_short_names && tok_eq(t, "ICON_BUTTON"))) &&
            i + 1u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
            bool is_short_icon_btn = (has_short_names && tok_eq(t, "ICON_BUTTON"));
            size_t close_idx = find_matching_paren(&lr, i + 1u);
            if (close_idx < lr.count && !range_has_ok(&lr, t->line, lr.items[close_idx].line)) {
                bool has_brace = false;
                bool has_a11y  = false;
                for (size_t j = i + 2u; j < close_idx; j++) {
                    if (tok_eq(&lr.items[j], "{")) has_brace = true;
                    if (lr.items[j].kind == TOK_IDENT && tok_eq(&lr.items[j], "a11y_label")) {
                        has_a11y = true;
                        break;
                    }
                }
                if ((has_brace || is_short_icon_btn) && !has_a11y) {
                    add_finding(path, t->line, "ICON_BTN_NO_A11Y",
                                is_short_icon_btn
                                    ? "ICON_BUTTON missing required .a11y_label (WCAG 4.1.2)"
                                    : "IG_ICON_BUTTON missing required .a11y_label (WCAG 4.1.2)",
                                "Add .a11y_label = \"<clear action name>\" to every icon-only button.");
                }
            }
        }

        /* 4. Raw pixel breakpoints (var < 540.0f) */
        if (is_bp_var(t) && i + 2u < lr.count &&
            lr.items[i + 1u].kind == TOK_PUNCT && is_cmp_op(&lr.items[i + 1u]) &&
            lr.items[i + 2u].kind == TOK_NUMBER) {
            if (!range_has_ok(&lr, t->line, lr.items[i + 2u].line)) {
                double val = parse_tok_double(&lr.items[i + 2u]);
                if (val >= 100.0 && val <= 9999.0) {
                    add_finding(path, t->line, "RAW_PIXEL_BP",
                                "Raw pixel breakpoint comparison detected",
                                "Use ig_breakpoint(tok, avail_w) (IG_BP_XS..XL in rem).");
                }
            }
        }

        /* 5. Multi-line ig_px(N > 6) / short.h px(N > 6) */
        if ((tok_eq(t, "ig_px") || (has_short_names && tok_eq(t, "px"))) &&
            i + 2u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
            size_t close_idx = find_matching_paren(&lr, i + 1u);
            if (close_idx < lr.count && !range_has_ok(&lr, t->line, lr.items[close_idx].line)) {
                size_t num_idx = i + 2u;
                if (num_idx < close_idx && (tok_eq(&lr.items[num_idx], "+") || tok_eq(&lr.items[num_idx], "-"))) {
                    num_idx++;
                }
                if (num_idx + 1u == close_idx && lr.items[num_idx].kind == TOK_NUMBER) {
                    double v = parse_tok_double(&lr.items[num_idx]);
                    if (v > 6.0) {
                        add_finding(path, t->line, "RAW_FIXED_PX",
                                    "Hardcoded layout dimension > 6px via ig_px()",
                                    "Express layout sizes in ig_rem(), ig_pct(), or ig_grow() for WCAG 200% scaling.");
                    }
                }
            }
        }

        /* 6. Multi-line hardcoded color literals ig_rgba(...) / ig_rgba_hex(...) */
        if ((tok_eq(t, "ig_rgba") || tok_eq(t, "ig_rgba_hex")) &&
            i + 1u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
            size_t close_idx = find_matching_paren(&lr, i + 1u);
            if (close_idx < lr.count && !range_has_ok(&lr, t->line, lr.items[close_idx].line)) {
                bool all_zero = true;
                int  num_count = 0;
                for (size_t j = i + 2u; j < close_idx; j++) {
                    if (tok_eq(&lr.items[j], ",")) continue;
                    if (lr.items[j].kind == TOK_NUMBER && parse_tok_double(&lr.items[j]) == 0.0) {
                        num_count++;
                    } else {
                        all_zero = false;
                        break;
                    }
                }
                if (!(tok_eq(t, "ig_rgba") && all_zero && num_count == 4)) {
                    add_finding(path, t->line, "RAW_COLOR_LIT",
                                "Hardcoded color literal ig_rgba/ig_rgba_hex in UI view",
                                "Use semantic IG_TOK_* tokens or ig_tone_t so Dark/Light themes stay atomic.");
                }
            }
        }
    }

    if (!internal_file) {
        check_offroad_rules(path, &lr, has_short_names);
        check_antislop_rules(path, &lr, has_short_names);
    }

    lex_free(&lr);
    free(src);
}

static void print_json_escaped(const char *s) {
    putchar('"');
    for (const char *p = s; *p; p++) {
        if (*p == '"' || *p == '\\') { putchar('\\'); putchar(*p); }
        else if (*p == '\n')         fputs("\\n", stdout);
        else                         putchar(*p);
    }
    putchar('"');
}

static bool parse_pos_int(const char *s, int *out) {
    if (!s || !s[0]) return false;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!end || *end != '\0' || v < 1L || v > 1000000L) return false;
    *out = (int)v;
    return true;
}

int igni_cmd_lint(int argc, char **argv) {
    g_finding_count  = 0;
    g_error_count    = 0;
    g_warning_count  = 0;
    g_strict_hygiene = false;
    g_max_file_lines = 1000;
    g_max_fn_lines   = 220;
    bool json_mode   = false;
    int files_checked = 0;

    /* Pass 1: parse options */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else if (strcmp(argv[i], "--strict-hygiene") == 0) {
            g_strict_hygiene = true;
        } else if (strcmp(argv[i], "--max-file-lines") == 0) {
            if (i + 1 >= argc || !parse_pos_int(argv[++i], &g_max_file_lines)) {
                fprintf(stderr, "igni lint: --max-file-lines requires a positive integer\n");
                return 2;
            }
        } else if (strcmp(argv[i], "--max-fn-lines") == 0) {
            if (i + 1 >= argc || !parse_pos_int(argv[++i], &g_max_fn_lines)) {
                fprintf(stderr, "igni lint: --max-fn-lines requires a positive integer\n");
                return 2;
            }
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni lint [--json] [--strict-hygiene] [--max-file-lines N] [--max-fn-lines N] <files...>\n"
                   "  --strict-hygiene    Fail on DYNAMIC_TEXT_UNBOUNDED / COARSE_REACTIVE_SLOT / FILE_TOO_LARGE / FUNCTION_TOO_LARGE\n"
                   "  --max-file-lines N  File line limit (default: 1000)\n"
                   "  --max-fn-lines N    Function line limit (default: 220)\n");
            return 0;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "igni lint: unknown option '%s'\n", argv[i]);
            return 2;
        }
    }

    /* Pass 1.5: propagate <igni/short.h> from .c entry points to sibling/nested .h headers */
    char   short_dirs[64][256];
    size_t short_dir_cnt = 0u;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0 || strcmp(argv[i], "--strict-hygiene") == 0) continue;
        if (strcmp(argv[i], "--max-file-lines") == 0 || strcmp(argv[i], "--max-fn-lines") == 0) { i++; continue; }
        if (!offroad_is_header_path(argv[i]) && offroad_file_pp_uses_short_names(argv[i]) &&
            short_dir_cnt < 64u) {
            const char *sl = strrchr(argv[i], '/');
            size_t dlen = sl ? (size_t)(sl - argv[i] + 1) : 0u;
            if (dlen >= sizeof(short_dirs[0])) dlen = sizeof(short_dirs[0]) - 1u;
            bool dup = false;
            for (size_t d = 0u; d < short_dir_cnt; d++) {
                if (strlen(short_dirs[d]) == dlen && memcmp(short_dirs[d], argv[i], dlen) == 0) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                memcpy(short_dirs[short_dir_cnt], argv[i], dlen);
                short_dirs[short_dir_cnt][dlen] = '\0';
                short_dir_cnt++;
            }
        }
    }

    /* Pass 2: lint input files */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0 || strcmp(argv[i], "--strict-hygiene") == 0) {
            continue;
        }
        if (strcmp(argv[i], "--max-file-lines") == 0 || strcmp(argv[i], "--max-fn-lines") == 0) {
            i++;
            continue;
        }
        bool inherited_short = false;
        if (offroad_is_header_path(argv[i])) {
            for (size_t d = 0u; d < short_dir_cnt; d++) {
                size_t dlen = strlen(short_dirs[d]);
                if (dlen == 0u || strncmp(argv[i], short_dirs[d], dlen) == 0) {
                    inherited_short = true;
                    break;
                }
            }
        }
        lint_file(argv[i], inherited_short);
        files_checked++;
    }

    if (files_checked == 0) {
        fprintf(stderr, "igni lint: no input files\n");
        return 2;
    }

    bool ok = (g_error_count == 0);
    if (json_mode) {
        printf("{\"ok\":%s,\"files\":%d,\"errors\":%d,\"warnings\":%d,\"findings\":[",
               ok ? "true" : "false", files_checked, g_error_count, g_warning_count);
        for (int i = 0; i < g_finding_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"file\":"); print_json_escaped(g_findings[i].file);
            printf(",\"line\":%d,\"severity\":\"%s\",\"rule\":",
                   g_findings[i].line, g_findings[i].is_warning ? "warning" : "error");
            print_json_escaped(g_findings[i].rule);
            printf(",\"message\":"); print_json_escaped(g_findings[i].message);
            printf(",\"fix\":"); print_json_escaped(g_findings[i].fix);
            putchar('}');
        }
        printf("]}\n");
    } else {
        for (int i = 0; i < g_finding_count; i++) {
            fprintf(stderr, "%s:%d: [%s%s] %s\n  Fix: %s\n",
                    g_findings[i].file, g_findings[i].line,
                    g_findings[i].is_warning ? "WARN:" : "",
                    g_findings[i].rule,
                    g_findings[i].message, g_findings[i].fix);
        }
        if (g_warning_count > 0) {
            printf("igni lint: %s (%d files, %d findings, %d warnings)\n",
                   ok ? "PASS" : "FAIL", files_checked, g_error_count, g_warning_count);
        } else {
            printf("igni lint: %s (%d files, %d findings)\n",
                   ok ? "PASS" : "FAIL", files_checked, g_error_count);
        }
    }

    return ok ? 0 : 1;
}
