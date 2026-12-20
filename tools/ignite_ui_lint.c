/*
 * ignite-ui-lint — Standalone Pure-C11 Static Design-System Linter for libigniteui.
 *
 * Enforces Design System invariants mechanically with zero Python and zero external
 * dependencies (POSIX C11 + <regex.h>).
 *
 * Usage:
 *   ignite-ui-lint [--json] <file.c> [file2.c ...]
 *
 * Escape hatch (justified custom optical canvases/stages only):
 *   Add an inline `iui-lint-ok: <reason>` block comment on the same line.
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <math.h>
#include <regex.h>
#include <stdbool.h>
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

static bool has_ok_comment(const char *line) {
    const char *p = strstr(line, "/*");
    while (p) {
        p += 2;
        while (*p && isspace((unsigned char)*p)) p++;
        if (strncmp(p, "iui-lint-ok:", 12) == 0) {
            p += 12;
            while (*p && isspace((unsigned char)*p)) p++;
            const char *end = strstr(p, "*/");
            if (end && end > p) return true;
        }
        p = strstr(p, "/*");
    }
    return false;
}

static bool is_comment_only_line(const char *line) {
    const char *p = line;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p == '\0') return true;
    if (p[0] == '/' && p[1] == '/') return true;
    if (p[0] == '*') return true;
    if (p[0] == '/' && p[1] == '*') return true;
    return false;
}

static bool is_transparent_color_body(const char *s, size_t len) {
    char buf[256];
    if (len >= sizeof(buf)) return false;
    memcpy(buf, s, len);
    buf[len] = '\0';

    int parts = 0;
    char *tok = buf;
    while (*tok) {
        while (*tok && (isspace((unsigned char)*tok) || *tok == ',')) tok++;
        if (!*tok) break;
        char *end = tok;
        while (*end && *end != ',') end++;
        char saved = *end;
        *end = '\0';
        /* Trim trailing whitespace and f/F/u/U suffix */
        char *t = end;
        while (t > tok && isspace((unsigned char)t[-1])) *--t = '\0';
        while (t > tok && (t[-1] == 'f' || t[-1] == 'F' || t[-1] == 'u' || t[-1] == 'U')) *--t = '\0';
        char *ep = NULL;
        double v = strtod(tok, &ep);
        if (ep == tok || *ep != '\0') return false;
        if (fabs(v) >= 1e-6) return false;
        parts++;
        *end = saved;
        tok = saved ? end + 1 : end;
    }
    return parts >= 0;
}

static bool is_ident_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static bool is_toolkit_internal_path(const char *path) {
    if (strncmp(path, "src/ui/", 7) == 0 || strstr(path, "/src/ui/") != NULL) return true;
    if (strncmp(path, "src/core/", 9) == 0 || strstr(path, "/src/core/") != NULL) return true;
    if (strncmp(path, "src/backends/", 13) == 0 || strstr(path, "/src/backends/") != NULL) return true;
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    return strncmp(base, "ignite_", 7) == 0 || strncmp(base, "iui_", 4) == 0;
}

static regex_t re_bp;
static regex_t re_fixed;
static regex_t re_color;
static regex_t re_border_all;
static regex_t re_scroll_assign;
static regex_t re_pipe_caret;
static regex_t re_snprintf;
static regex_t re_fg_muted;

static void init_regexes(void) {
    const char *bp_pat =
        "(^|[^A-Za-z0-9_>])(avail_w|col_w|win_w|panel_w|content_w|card_w|body_w|page_w|"
        "in->width|in->height|win_h|panel_h)[[:space:]]*(<=|>=|<|>)[[:space:]]*"
        "([0-9]+(\\.[0-9]+)?f?)([^A-Za-z0-9_]|$)";
    const char *fixed_pat =
        "(^|[^A-Za-z0-9_])CLAY_SIZING_FIXED[[:space:]]*\\([[:space:]]*([0-9]+(\\.[0-9]+)?f?)[[:space:]]*\\)";
    const char *color_pat =
        "\\([[:space:]]*(iui_rgba_t|Clay_Color)[[:space:]]*\\)[[:space:]]*\\{[[:space:]]*([^}]+)\\}";
    const char *border_pat = "(^|[^A-Za-z0-9_])CLAY_BORDER_ALL[[:space:]]*\\(";
    const char *scroll_pat = "=[[:space:]]*Clay_GetScrollOffset[[:space:]]*\\([[:space:]]*\\)";
    const char *pipe_pat   = "\"[^\"]*(%\\.\\*s\\|%s|\\|[[:space:]]*%s)[^\"]*\"";
    const char *snp_pat    =
        "(^|[^A-Za-z0-9_])snprintf[[:space:]]*\\([[:space:]]*([A-Za-z_][][A-Za-z0-9_.>-]*)[[:space:]]*,([^;]+)\\)";
    const char *muted_pat  = "(^|[^A-Za-z0-9_])(th|theme)->fg_muted([^A-Za-z0-9_]|$)";

    if (regcomp(&re_bp, bp_pat, REG_EXTENDED) != 0 ||
        regcomp(&re_fixed, fixed_pat, REG_EXTENDED) != 0 ||
        regcomp(&re_color, color_pat, REG_EXTENDED) != 0 ||
        regcomp(&re_border_all, border_pat, REG_EXTENDED) != 0 ||
        regcomp(&re_scroll_assign, scroll_pat, REG_EXTENDED) != 0 ||
        regcomp(&re_pipe_caret, pipe_pat, REG_EXTENDED) != 0 ||
        regcomp(&re_snprintf, snp_pat, REG_EXTENDED) != 0 ||
        regcomp(&re_fg_muted, muted_pat, REG_EXTENDED) != 0) {
        fprintf(stderr, "ignite-ui-lint: internal regex compile error\n");
        exit(2);
    }
}

static void free_regexes(void) {
    regfree(&re_bp);
    regfree(&re_fixed);
    regfree(&re_color);
    regfree(&re_border_all);
    regfree(&re_scroll_assign);
    regfree(&re_pipe_caret);
    regfree(&re_snprintf);
    regfree(&re_fg_muted);
}

static void lint_file(const char *path, bool is_internal) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        add_finding(path, 0, "IO_ERROR", "Cannot open file", "Verify file path exists");
        return;
    }

    char line[4096];
    int lineno = 0;
    while (fgets(line, sizeof(line), fp)) {
        lineno++;
        if (has_ok_comment(line) || is_comment_only_line(line)) continue;

        /* Rule 1: Raw pixel breakpoints */
        {
            const char *p = line;
            regmatch_t m[8];
            while (regexec(&re_bp, p, 8, m, 0) == 0) {
                const char *after = p + m[4].rm_eo;
                while (*after && isspace((unsigned char)*after)) after++;
                bool multiplied = (*after == '*');
                double val = strtod(p + m[4].rm_so, NULL);
                if (!multiplied && val >= 80.0) {
                    int mlen = (int)(m[4].rm_eo - m[2].rm_so);
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Hardcoded pixel breakpoint `%.*s`",
                             mlen > 160 ? 160 : mlen, p + m[2].rm_so);
                    add_finding(path, lineno, "RAW_PX_BREAKPOINT", msg,
                                "Use iui_breakpoint(tok, avail_w) or iui_rem(tok, n) instead of raw px literals");
                }
                if (m[0].rm_eo <= 0) break;
                p += m[0].rm_eo;
            }
        }

        /* Rule 2: Raw CLAY_SIZING_FIXED(<literal > 8>) */
        {
            const char *p = line;
            regmatch_t m[4];
            while (regexec(&re_fixed, p, 4, m, 0) == 0) {
                double val = strtod(p + m[2].rm_so, NULL);
                if (val > 8.0) {
                    int mlen = (int)(m[0].rm_eo - m[0].rm_so);
                    const char *s = p + m[0].rm_so;
                    if (m[1].rm_eo > m[1].rm_so) {
                        s = p + m[1].rm_eo;
                        mlen = (int)(m[0].rm_eo - m[1].rm_eo);
                    }
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Hardcoded pixel size `%.*s`",
                             mlen > 160 ? 160 : mlen, s);
                    add_finding(path, lineno, "RAW_FIXED_SIZE", msg,
                                "Use CLAY_SIZING_GROW/FIT, tok->btn_*/pill_h/row_*, or iui_rem(tok, n)");
                }
                if (m[0].rm_eo <= 0) break;
                p += m[0].rm_eo;
            }
        }

        /* Rule 3: Raw non-transparent color literals in app UI */
        if (!is_internal) {
            const char *p = line;
            regmatch_t m[4];
            while (regexec(&re_color, p, 4, m, 0) == 0) {
                size_t blen = (size_t)(m[2].rm_eo - m[2].rm_so);
                if (!is_transparent_color_body(p + m[2].rm_so, blen)) {
                    int mlen = (int)(m[0].rm_eo - m[0].rm_so);
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Raw color literal `%.*s` in app UI",
                             mlen > 160 ? 160 : mlen, p + m[0].rm_so);
                    add_finding(path, lineno, "RAW_COLOR_LITERAL", msg,
                                "Use semantic tok->* / th->* tokens or iui_rgba_a()/iui_rgba_mix()");
                }
                if (m[0].rm_eo <= 0) break;
                p += m[0].rm_eo;
            }
        }

        /* Rule 4: CLAY_BORDER_ALL */
        if (regexec(&re_border_all, line, 0, NULL, 0) == 0) {
            add_finding(path, lineno, "CLAY_BORDER_ALL",
                        "CLAY_BORDER_ALL() is forbidden on flex containers",
                        "Use CLAY_BORDER_OUTSIDE(w)");
        }

        /* Rule 5: Non-inline Clay_GetScrollOffset() */
        if (regexec(&re_scroll_assign, line, 0, NULL, 0) == 0 &&
            strstr(line, ".childOffset") == NULL) {
            add_finding(path, lineno, "NON_INLINE_SCROLL_OFFSET",
                        "Clay_GetScrollOffset() must be evaluated inline inside CLAY(...) .clip",
                        "Move Clay_GetScrollOffset() directly into .clip = { .childOffset = Clay_GetScrollOffset() }");
        }

        /* Rule 6: Literal pipe-caret formatting hack */
        if (regexec(&re_pipe_caret, line, 0, NULL, 0) == 0) {
            add_finding(path, lineno, "PIPE_CARET_HACK",
                        "Literal '|' caret string injection detected",
                        "Use iui_w_textfield() which renders a crisp analytical SDF caret bar");
        }

        /* Rule 7: Self-overlapping snprintf(dst, ..., dst) */
        {
            const char *p = line;
            regmatch_t m[5];
            while (regexec(&re_snprintf, p, 5, m, 0) == 0) {
                size_t dlen = (size_t)(m[2].rm_eo - m[2].rm_so);
                char dst[128];
                if (dlen > 0 && dlen < sizeof(dst)) {
                    memcpy(dst, p + m[2].rm_so, dlen);
                    dst[dlen] = '\0';
                    const char *rest = p + m[3].rm_so;
                    size_t rlen = (size_t)(m[3].rm_eo - m[3].rm_so);
                    /* Search for `, <ws> dst <ws> (, | ) | end)` */
                    for (size_t i = 0; i < rlen; i++) {
                        if (rest[i] != ',') continue;
                        size_t j = i + 1;
                        while (j < rlen && isspace((unsigned char)rest[j])) j++;
                        if (j + dlen <= rlen && memcmp(rest + j, dst, dlen) == 0) {
                            size_t k = j + dlen;
                            while (k < rlen && isspace((unsigned char)rest[k])) k++;
                            if (k == rlen || rest[k] == ',' || rest[k] == ')') {
                                /* Ensure dst is not preceded by ident char */
                                if (j == 0 || !is_ident_char(rest[j - 1])) {
                                    char msg[256];
                                    snprintf(msg, sizeof(msg),
                                             "Self-overlapping snprintf destination `%s` (UB under glibc -O2)",
                                             dst);
                                    add_finding(path, lineno, "SNPRINTF_SELF_OVERLAP", msg,
                                                "Copy to a temporary buffer or skip snprintf when src == dst");
                                    break;
                                }
                            }
                        }
                    }
                }
                if (m[0].rm_eo <= 0) break;
                p += m[0].rm_eo;
            }
        }

        /* Rule 8: Direct th->fg_muted in app UI */
        if (!is_internal && regexec(&re_fg_muted, line, 0, NULL, 0) == 0) {
            add_finding(path, lineno, "DIM_ANSI_FG_MUTED",
                        "Direct use of th->fg_muted (ANSI color8 fails WCAG over glass/art)",
                        "Use tok->fg_secondary or tok->fg_tertiary");
        }
    }
    fclose(fp);
}

static void print_json_str(const char *s) {
    putchar('"');
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') { putchar('\\'); putchar(*s); }
        else if (*s == '\n') fputs("\\n", stdout);
        else putchar(*s);
    }
    putchar('"');
}

int main(int argc, char **argv) {
    bool want_json = false;
    int first_file = 1;
    const char *files[512];
    int nfiles = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            want_json = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: ignite-ui-lint [--json] <file.c> [file2.c ...]\n");
            return 0;
        } else if (argv[i][0] != '-' && nfiles < 512) {
            files[nfiles++] = argv[i];
        }
        (void)first_file;
    }

    if (nfiles == 0) {
        fprintf(stderr, "ignite-ui-lint: no input files\n");
        return 2;
    }

    init_regexes();
    for (int i = 0; i < nfiles; i++) {
        lint_file(files[i], is_toolkit_internal_path(files[i]));
    }
    free_regexes();

    if (want_json) {
        printf("{\"ok\":%s,\"checked_files\":%d,\"violation_count\":%d,\"violations\":[",
               g_finding_count == 0 ? "true" : "false", nfiles, g_finding_count);
        for (int i = 0; i < g_finding_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"file\":"); print_json_str(g_findings[i].file);
            printf(",\"line\":%d,\"rule\":", g_findings[i].line);
            print_json_str(g_findings[i].rule);
            printf(",\"message\":"); print_json_str(g_findings[i].message);
            printf(",\"fix\":"); print_json_str(g_findings[i].fix);
            putchar('}');
        }
        printf("]}\n");
    } else {
        for (int i = 0; i < g_finding_count; i++) {
            fprintf(stderr, "%s:%d: [%s] %s -> %s\n",
                    g_findings[i].file, g_findings[i].line,
                    g_findings[i].rule, g_findings[i].message, g_findings[i].fix);
        }
        printf("ignite-ui-lint: %s (files=%d, allowlisted=0, violations=%d)\n",
               g_finding_count == 0 ? "PASS" : "FAIL", nfiles, g_finding_count);
    }

    return g_finding_count == 0 ? 0 : 1;
}
