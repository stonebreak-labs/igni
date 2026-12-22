/*
 * igni lint — Standalone Pure-C11 Token-Aware Design-System & Core-Isolation Linter
 *
 * Multi-line ISO C11 lexer/token scanner (zero false positives in comments or strings):
 *   - CORE_ISOLATION:   include/igniteui/core/ and src/core/ must never include OS/POSIX/GPU/font/image headers.
 *   - NO_LEGACY_CLAY:   flags any leftover v0.3.0 Clay or immediate-mode macros/headers.
 *   - RAW_PIXEL_BP:     raw pixel viewport breakpoint comparisons instead of iui_breakpoint().
 *   - RAW_FIXED_PX:     unscaled iui_px(N > 6) layout dimensions (including multi-line calls).
 *   - RAW_COLOR_LIT:    hardcoded opaque iui_rgba()/iui_rgba_hex() literals (including multi-line calls).
 *   - DIM_FG_MUTED:     fg_muted used on readable text.
 *   - PIPE_CARET:       literal '|' caret hack in text strings.
 *   - SNPRINTF_SELF:    self-overlapping snprintf(buf, ..., buf).
 *   - ICON_BTN_NO_A11Y: IUI_ICON_BUTTON / iui_build_icon_button compound literal missing .a11y_label.
 *
 * Usage:
 *   igni lint [--json] <file1.c> [file2.c ...]
 *
 * Escape hatch (optical/hardware constants only):
 *   Add an inline `iui-lint-ok: <reason>` block comment on the relevant line.
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FINDINGS 2048

typedef struct {
    char file[256];
    int  line;
    char rule[40];
    char message[256];
    char fix[256];
} lint_finding_t;

static lint_finding_t g_findings[MAX_FINDINGS];
static int            g_finding_count = 0;

static void add_finding(const char *file, int line, const char *rule,
                        const char *message, const char *fix) {
    if (g_finding_count >= MAX_FINDINGS) return;
    lint_finding_t *f = &g_findings[g_finding_count++];
    snprintf(f->file, sizeof(f->file), "%s", file);
    f->line = line;
    snprintf(f->rule, sizeof(f->rule), "%s", rule);
    snprintf(f->message, sizeof(f->message), "%s", message);
    snprintf(f->fix, sizeof(f->fix), "%s", fix);
}

static bool is_core_path(const char *path) {
    return strstr(path, "include/igniteui/core/") != NULL ||
           strstr(path, "src/core/") != NULL ||
           strncmp(path, "core/", 5) == 0;
}

static bool is_toolkit_internal_path(const char *path) {
    return is_core_path(path) ||
           strstr(path, "src/backends/") != NULL ||
           strstr(path, "include/igniteui/backends/") != NULL;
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

        /* Block comment — check for iui-lint-ok: <reason> */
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

            /* Inspect comment body for iui-lint-ok: <non-empty> */
            const char *q = cstart;
            while (q < cend && isspace((unsigned char)*q)) q++;
            if ((size_t)(cend - q) > 12u && strncmp(q, "iui-lint-ok:", 12) == 0) {
                q += 12;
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
                    "Use <igniteui/igniteui.h> DOD retained core.");
    }
    if (!core_file) return;

    static const char *const k_banned[] = {
        "<unistd.h>", "<fcntl.h>", "<pthread.h>", "<dlfcn.h>", "<poll.h>",
        "<signal.h>", "<dirent.h>", "<errno.h>", "<sys/", "<linux/",
        "<wayland", "<vulkan", "<xkbcommon", "<ft2build", "<freetype",
        "<hb.h>", "<fontconfig", "<png.h>", "<jpeglib.h>", "<webp/"
    };
    for (size_t i = 0u; i < sizeof(k_banned) / sizeof(k_banned[0]); i++) {
        if (strstr(p, k_banned[i]) != NULL) {
            char msg[256];
            snprintf(msg, sizeof(msg), "Forbidden non-ISO-C11 header '%s' in pure core file", k_banned[i]);
            add_finding(path, t->line, "CORE_ISOLATION", msg,
                        "Keep include/igniteui/core/ and src/core/ 100% pure ISO C11; route OS/GPU via iui_backend_vtable_t.");
            return;
        }
    }
}

static size_t find_matching_paren(const lex_result_t *lr, size_t open_idx) {
    int depth = 0;
    for (size_t i = open_idx; i < lr->count; i++) {
        if (lr->items[i].kind == TOK_PUNCT) {
            if (tok_eq(&lr->items[i], "(")) depth++;
            else if (tok_eq(&lr->items[i], ")")) {
                depth--;
                if (depth == 0) return i;
            }
        }
    }
    return lr->count;
}

static bool range_has_ok(const lex_result_t *lr, int l0, int l1) {
    for (int ln = l0; ln <= l1; ln++) {
        if (line_is_ok(lr, ln)) return true;
    }
    return false;
}

static double parse_tok_double(const token_t *t) {
    char num[64];
    size_t cp = t->len < sizeof(num) - 1u ? t->len : sizeof(num) - 1u;
    memcpy(num, t->start, cp);
    num[cp] = '\0';
    return strtod(num, NULL);
}

static bool is_bp_var(const token_t *t) {
    return tok_eq(t, "avail_w") || tok_eq(t, "win_w") || tok_eq(t, "content_w") ||
           tok_eq(t, "panel_w") || tok_eq(t, "width") || tok_eq(t, "height");
}

static bool is_cmp_op(const token_t *t) {
    return tok_eq(t, "<") || tok_eq(t, "<=") || tok_eq(t, ">") || tok_eq(t, ">=");
}

static void lint_file(const char *path) {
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

    bool core_file     = is_core_path(path);
    bool internal_file = is_toolkit_internal_path(path);

    lex_result_t lr;
    lex_c11(src, &lr);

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
                            "Use IUI_TEXTFIELD / IUI_CODE_EDITOR with analytical 2px SDF caret.");
            }
            continue;
        }

        if (t->kind != TOK_IDENT) continue;

        /* 1. Zero legacy Clay leftovers */
        if (!line_is_ok(&lr, t->line) &&
            (tok_eq(t, "CLAY") || tok_eq(t, "CLAY_ID") || tok_eq(t, "CLAY_TEXT") ||
             tok_eq(t, "Clay_Layout") || tok_eq(t, "iui_w_button"))) {
            add_finding(path, t->line, "NO_LEGACY_CLAY",
                        "Legacy v0.3.0 Clay or immediate-mode API reference detected",
                        "Migrate cleanly onto " IGNITE_UI_VERSION_TAG " DOD retained builder API (IUI_BOX, IUI_CARD, IUI_BUTTON, etc.).");
        }

        /* 2. Self-overlapping snprintf(buf, ..., buf) (multi-line safe) */
        if (tok_eq(t, "snprintf") && i + 2u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
            size_t close_idx = find_matching_paren(&lr, i + 1u);
            if (close_idx < lr.count && lr.items[i + 2u].kind == TOK_IDENT &&
                !range_has_ok(&lr, t->line, lr.items[close_idx].line)) {
                const token_t *dst = &lr.items[i + 2u];
                /* Only check simple identifier destination (next token is ',') */
                if (i + 3u < close_idx && tok_eq(&lr.items[i + 3u], ",")) {
                    for (size_t j = i + 4u; j < close_idx; j++) {
                        if (lr.items[j].kind != TOK_IDENT) continue;
                        if (lr.items[j].len != dst->len ||
                            memcmp(lr.items[j].start, dst->start, dst->len) != 0) continue;
                        /* Ignore sizeof(dst) and struct member .dst / ->dst */
                        bool is_sizeof = (j >= 2u && tok_eq(&lr.items[j - 1u], "(") &&
                                          tok_eq(&lr.items[j - 2u], "sizeof"));
                        bool is_member = (j >= 1u && (tok_eq(&lr.items[j - 1u], ".") ||
                                                      tok_eq(&lr.items[j - 1u], "->")));
                        if (!is_sizeof && !is_member) {
                            add_finding(path, t->line, "SNPRINTF_SELF",
                                        "Possible self-overlapping snprintf(buf, ..., buf) (UB in C11)",
                                        "Format into a temporary buffer or append via iui_str_buf_t.");
                            break;
                        }
                    }
                }
            }
        }

        if (internal_file) continue;

        /* 3. IUI_ICON_BUTTON / iui_build_icon_button missing .a11y_label */
        if ((tok_eq(t, "IUI_ICON_BUTTON") || tok_eq(t, "iui_build_icon_button")) &&
            i + 1u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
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
                if (has_brace && !has_a11y) {
                    add_finding(path, t->line, "ICON_BTN_NO_A11Y",
                                "IUI_ICON_BUTTON missing required .a11y_label (WCAG 4.1.2)",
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
                                "Use iui_breakpoint(tok, avail_w) (IUI_BP_XS..XL in rem).");
                }
            }
        }

        /* 5. Multi-line iui_px(N > 6) */
        if (tok_eq(t, "iui_px") && i + 2u < lr.count && tok_eq(&lr.items[i + 1u], "(")) {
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
                                    "Hardcoded layout dimension > 6px via iui_px()",
                                    "Express layout sizes in iui_rem(), iui_pct(), or iui_grow() for WCAG 200% scaling.");
                    }
                }
            }
        }

        /* 6. Multi-line hardcoded color literals iui_rgba(...) / iui_rgba_hex(...) */
        if ((tok_eq(t, "iui_rgba") || tok_eq(t, "iui_rgba_hex")) &&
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
                if (!(tok_eq(t, "iui_rgba") && all_zero && num_count == 4)) {
                    add_finding(path, t->line, "RAW_COLOR_LIT",
                                "Hardcoded color literal iui_rgba/iui_rgba_hex in UI view",
                                "Use semantic IUI_TOK_* tokens or iui_tone_t so Dark/Light themes stay atomic.");
                }
            }
        }

        /* 7. fg_muted on readable copy */
        if (tok_eq(t, "fg_muted") && !line_is_ok(&lr, t->line)) {
            add_finding(path, t->line, "DIM_FG_MUTED",
                        "ANSI fg_muted used directly in UI view",
                        "Use IUI_TOK_FG_SECONDARY or IUI_TOK_FG_TERTIARY derived from fg_bright.");
        }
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

int igni_cmd_lint(int argc, char **argv) {
    g_finding_count = 0;
    bool json_mode = false;
    int files_checked = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni lint [--json] <file1.c> [file2.c ...]\n");
            return 0;
        } else {
            lint_file(argv[i]);
            files_checked++;
        }
    }

    if (files_checked == 0) {
        fprintf(stderr, "igni lint: no input files\n");
        return 2;
    }

    if (json_mode) {
        printf("{\"ok\":%s,\"files\":%d,\"findings\":[",
               g_finding_count == 0 ? "true" : "false", files_checked);
        for (int i = 0; i < g_finding_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"file\":"); print_json_escaped(g_findings[i].file);
            printf(",\"line\":%d,\"rule\":", g_findings[i].line);
            print_json_escaped(g_findings[i].rule);
            printf(",\"message\":"); print_json_escaped(g_findings[i].message);
            printf(",\"fix\":"); print_json_escaped(g_findings[i].fix);
            putchar('}');
        }
        printf("]}\n");
    } else {
        for (int i = 0; i < g_finding_count; i++) {
            fprintf(stderr, "%s:%d: [%s] %s\n  Fix: %s\n",
                    g_findings[i].file, g_findings[i].line, g_findings[i].rule,
                    g_findings[i].message, g_findings[i].fix);
        }
        printf("igni lint: %s (%d files, %d findings)\n",
               g_finding_count == 0 ? "PASS" : "FAIL", files_checked, g_finding_count);
    }

    return g_finding_count == 0 ? 0 : 1;
}
