/*
 * ignite-ui-lint — Standalone Pure-C11 Static Design-System & Core-Isolation Linter (v1.0)
 *
 * Enforces Ignite UI v1.0 invariants mechanically with zero Python and zero allowlists:
 *   - CORE_ISOLATION: include/igniteui/core/ and src/core/ must never include OS/POSIX/GPU/font/image headers.
 *   - NO_LEGACY_CLAY: flags any leftover v0.3.0 Clay or immediate-mode macros/headers.
 *   - RAW_PIXEL_BP:   raw pixel viewport breakpoint comparisons instead of iui_breakpoint().
 *   - RAW_FIXED_PX:   unscaled iui_px(N > 6) layout dimensions instead of iui_rem()/iui_pct()/iui_grow().
 *   - RAW_COLOR_LIT:  hardcoded opaque iui_rgba()/iui_rgba_hex() literals instead of semantic IUI_TOK_*.
 *   - DIM_FG_MUTED:   fg_muted used on readable text.
 *   - PIPE_CARET:     literal '|' caret hack in text strings.
 *   - SNPRINTF_SELF:  self-overlapping snprintf(buf, ..., buf).
 *
 * Usage:
 *   ignite-ui-lint [--json] <file1.c> [file2.c ...]
 *
 * Escape hatch (optical/hardware constants only):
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

static bool is_ident_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static regex_t re_bp;
static regex_t re_px;
static regex_t re_color;
static regex_t re_clay;
static regex_t re_snprintf;

static bool compile_regexes(void) {
    if (regcomp(&re_bp,
                "(avail_w|win_w|content_w|panel_w|width|height)[[:space:]]*(<|<=|>|>=)[[:space:]]*([0-9]{3,4})(\\.[0-9]+)?f?",
                REG_EXTENDED) != 0) return false;
    if (regcomp(&re_px,
                "iui_px[[:space:]]*\\([[:space:]]*([0-9]+(\\.[0-9]+)?)f?[[:space:]]*\\)",
                REG_EXTENDED) != 0) return false;
    if (regcomp(&re_color,
                "iui_rgba(_hex)?[[:space:]]*\\(([^\\)]*)\\)",
                REG_EXTENDED) != 0) return false;
    if (regcomp(&re_clay,
                "\\b(CLAY|CLAY_ID|CLAY_TEXT|Clay_Layout|iui_w_button|iui_app_run)\\b|clay\\.h",
                REG_EXTENDED) != 0) return false;
    if (regcomp(&re_snprintf,
                "snprintf[[:space:]]*\\([[:space:]]*([A-Za-z_][A-Za-z0-9_]*)[[:space:]]*,",
                REG_EXTENDED) != 0) return false;
    return true;
}

static void free_regexes(void) {
    regfree(&re_bp);
    regfree(&re_px);
    regfree(&re_color);
    regfree(&re_clay);
    regfree(&re_snprintf);
}

static void check_core_isolation(const char *path, int lno, const char *line) {
    const char *p = line;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '#') return;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (strncmp(p, "include", 7) != 0) return;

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
            add_finding(path, lno, "CORE_ISOLATION", msg,
                        "Keep include/igniteui/core/ and src/core/ 100% pure ISO C11; route OS/GPU via iui_backend_vtable_t.");
            return;
        }
    }
}

static void lint_file(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        add_finding(path, 0, "IO_ERROR", "Unable to open file", "Check path");
        return;
    }

    bool core_file     = is_core_path(path);
    bool internal_file = is_toolkit_internal_path(path);

    char line[4096];
    int lno = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        lno++;
        size_t len = strlen(line);
        while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';

        if (is_comment_only_line(line)) continue;
        if (core_file) check_core_isolation(path, lno, line);
        if (has_ok_comment(line)) continue;

        /* 1. Zero legacy Clay leftovers */
        regmatch_t m[6];
        if (regexec(&re_clay, line, 6, m, 0) == 0) {
            add_finding(path, lno, "NO_LEGACY_CLAY",
                        "Legacy v0.3.0 Clay or immediate-mode API reference detected",
                        "Migrate cleanly onto v1.0 DOD retained builder API (IUI_BOX, IUI_CARD, IUI_BUTTON, etc.).");
        }

        /* 2. Self-overlapping snprintf(buf, sizeof(buf), ..., buf) */
        if (regexec(&re_snprintf, line, 6, m, 0) == 0) {
            size_t ilen = (size_t)(m[1].rm_eo - m[1].rm_so);
            if (ilen > 0u && ilen < 64u) {
                char ident[64];
                memcpy(ident, line + m[1].rm_so, ilen);
                ident[ilen] = '\0';
                const char *rest = line + m[0].rm_eo;
                const char *hit = strstr(rest, ident);
                while (hit) {
                    bool lb = (hit == rest) || !is_ident_char(hit[-1]);
                    bool rb = !is_ident_char(hit[ilen]);
                    if (lb && rb && (hit == rest || hit[-1] != '.' || hit[-1] != '>')) {
                        /* Ignore sizeof(ident) */
                        bool is_sizeof = (hit >= rest + 7 && strncmp(hit - 7, "sizeof(", 7) == 0);
                        if (!is_sizeof) {
                            add_finding(path, lno, "SNPRINTF_SELF",
                                        "Possible self-overlapping snprintf(buf, ..., buf) (UB in C11)",
                                        "Format into a temporary buffer or append via iui_str_buf_t.");
                            break;
                        }
                    }
                    hit = strstr(hit + ilen, ident);
                }
            }
        }

        /* 3. Literal '|' pipe caret hack */
        if (strstr(line, "\"%s|\"") != NULL || strstr(line, "\"|\"") != NULL) {
            add_finding(path, lno, "PIPE_CARET",
                        "Literal ASCII '|' caret hack detected",
                        "Use iui_build_textfield() / iui_build_code_editor() with analytical 2px SDF caret.");
        }

        if (internal_file) continue;

        /* 4. Raw pixel breakpoints */
        if (regexec(&re_bp, line, 6, m, 0) == 0) {
            add_finding(path, lno, "RAW_PIXEL_BP",
                        "Raw pixel breakpoint comparison detected",
                        "Use iui_breakpoint(tok, avail_w) (IUI_BP_XS..XL in rem).");
        }

        /* 5. Large hardcoded iui_px(N > 6) dimensions */
        if (regexec(&re_px, line, 6, m, 0) == 0) {
            char num[32];
            size_t nlen = (size_t)(m[1].rm_eo - m[1].rm_so);
            if (nlen > 0u && nlen < sizeof(num)) {
                memcpy(num, line + m[1].rm_so, nlen);
                num[nlen] = '\0';
                double v = strtod(num, NULL);
                if (v > 6.0) {
                    add_finding(path, lno, "RAW_FIXED_PX",
                                "Hardcoded layout dimension > 6px via iui_px()",
                                "Express layout sizes in iui_rem(), iui_pct(), or iui_grow() for WCAG 200% scaling.");
                }
            }
        }

        /* 6. Hardcoded opaque color literals */
        if (regexec(&re_color, line, 6, m, 0) == 0) {
            bool is_zero_rgba = (strstr(line, "iui_rgba(0, 0, 0, 0)") != NULL ||
                                 strstr(line, "iui_rgba(0.0f, 0.0f, 0.0f, 0.0f)") != NULL);
            if (!is_zero_rgba) {
                add_finding(path, lno, "RAW_COLOR_LIT",
                            "Hardcoded color literal iui_rgba/iui_rgba_hex in UI view",
                            "Use semantic IUI_TOK_* tokens or iui_tone_t so Dark/Light themes stay atomic.");
            }
        }

        /* 7. fg_muted on readable copy */
        if (strstr(line, "fg_muted") != NULL) {
            add_finding(path, lno, "DIM_FG_MUTED",
                        "ANSI fg_muted used directly in UI view",
                        "Use IUI_TOK_FG_SECONDARY or IUI_TOK_FG_TERTIARY derived from fg_bright.");
        }
    }
    fclose(fp);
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

int main(int argc, char **argv) {
    bool json_mode = false;
    int files_checked = 0;
    if (!compile_regexes()) {
        fprintf(stderr, "ignite-ui-lint: regex compile failed\n");
        return 2;
    }

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: ignite-ui-lint [--json] <file1.c> [file2.c ...]\n");
            free_regexes();
            return 0;
        } else {
            lint_file(argv[i]);
            files_checked++;
        }
    }

    if (files_checked == 0) {
        fprintf(stderr, "ignite-ui-lint: no input files\n");
        free_regexes();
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
        printf("ignite-ui-lint: %s (%d files, %d findings)\n",
               g_finding_count == 0 ? "PASS" : "FAIL", files_checked, g_finding_count);
    }

    free_regexes();
    return g_finding_count == 0 ? 0 : 1;
}
