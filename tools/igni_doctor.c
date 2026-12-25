/*
 * igni doctor — Pure-C11 Toolchain Diagnostics & Zero-Drift Auditor
 *
 * Checks local C11/Wayland/Vulkan/WASM toolchain availability AND (--check-drift)
 * verifies ZERO retired Clay symbols, ZERO legacy separate-CLI references,
 * ZERO header/doc/skill/schema drift across include/igni/core headers,
 * skills SKILL.md files, DESIGN-SYSTEM.md, BACKEND-GUIDE.md, `igni schema`,
 * and pure-C11 Web-Shell structural hygiene on site/index.html + site/igni_host.js.
 * Zero Python, zero system()/popen().
 *
 * Usage:
 *   igni doctor [--check-drift] [--json] [--root <dir>]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"
#include "igni_cli_catalog.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_CHECKS 64
#define MAX_DRIFT  256

typedef struct {
    char name[64];
    bool ok;
    bool required;
    char detail[256];
} doc_check_t;

typedef struct {
    char file[256];
    int  line;
    char kind[48];
    char detail[256];
} drift_item_t;

static doc_check_t  g_checks[MAX_CHECKS];
static int          g_check_count = 0;
static drift_item_t g_drift[MAX_DRIFT];
static int          g_drift_count = 0;

static void add_check(const char *name, bool ok, bool required, const char *detail) {
    if (g_check_count >= MAX_CHECKS) return;
    doc_check_t *c = &g_checks[g_check_count++];
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->ok = ok;
    c->required = required;
    snprintf(c->detail, sizeof(c->detail), "%s", detail ? detail : "");
}

static void add_drift(const char *file, int line, const char *kind, const char *detail) {
    if (g_drift_count >= MAX_DRIFT) return;
    drift_item_t *d = &g_drift[g_drift_count++];
    snprintf(d->file, sizeof(d->file), "%s", file);
    d->line = line;
    snprintf(d->kind, sizeof(d->kind), "%s", kind);
    snprintf(d->detail, sizeof(d->detail), "%s", detail);
}

static void json_str(const char *s) {
    putchar('"');
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p == '"' || *p == '\\') { putchar('\\'); putchar((int)*p); }
            else if (*p == '\n')         fputs("\\n", stdout);
            else if (*p == '\r')         fputs("\\r", stdout);
            else if (*p == '\t')         fputs("\\t", stdout);
            else if (*p < 0x20u)         printf("\\u%04x", (unsigned)*p);
            else                         putchar((int)*p);
        }
    }
    putchar('"');
}

static bool find_in_path(const char *exe, char *out_path, size_t cap) {
    if (!exe || !exe[0]) return false;
    if (strchr(exe, '/')) {
        if (access(exe, X_OK) == 0) {
            snprintf(out_path, cap, "%s", exe);
            return true;
        }
        return false;
    }
    const char *path = getenv("PATH");
    if (!path) path = "/usr/local/bin:/usr/bin:/bin";
    const char *p = path;
    while (*p) {
        const char *colon = strchr(p, ':');
        size_t dlen = colon ? (size_t)(colon - p) : strlen(p);
        char cand[512];
        if (dlen == 0u) {
            snprintf(cand, sizeof(cand), "./%s", exe);
        } else {
            if (dlen > 400u) dlen = 400u;
            snprintf(cand, sizeof(cand), "%.*s/%s", (int)dlen, p, exe);
        }
        if (access(cand, X_OK) == 0) {
            snprintf(out_path, cap, "%.*s", (int)(cap > 0u ? cap - 1u : 0u), cand);
            return true;
        }
        if (!colon) break;
        p = colon + 1;
    }
    return false;
}

static int run_exec_capture(char *const argv[], char *out, size_t out_cap) {
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]); close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t len = 0u;
    if (out && out_cap > 0u) out[0] = '\0';
    for (;;) {
        char tmp[512];
        ssize_t r = read(pfd[0], tmp, sizeof(tmp));
        if (r <= 0) break;
        if (out && out_cap > 1u && len + 1u < out_cap) {
            size_t cp = (size_t)r;
            if (cp > out_cap - 1u - len) cp = out_cap - 1u - len;
            memcpy(out + len, tmp, cp);
            len += cp;
            out[len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    (void)waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static bool has_vulkan_icd(char *detail, size_t cap) {
    const char *env = getenv("VK_DRIVER_FILES");
    if (!env || !env[0]) env = getenv("VK_ICD_FILENAMES");
    if (env && env[0]) {
        snprintf(detail, cap, "env: %.200s", env);
        return true;
    }
    static const char *const k_dirs[] = {
        "/usr/share/vulkan/icd.d",
        "/etc/vulkan/icd.d",
        "/usr/local/share/vulkan/icd.d"
    };
    int count = 0;
    for (size_t i = 0u; i < sizeof(k_dirs) / sizeof(k_dirs[0]); i++) {
        DIR *d = opendir(k_dirs[i]);
        if (!d) continue;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl > 5u && strcmp(ent->d_name + nl - 5u, ".json") == 0) count++;
        }
        closedir(d);
    }
    if (count > 0) {
        snprintf(detail, cap, "%d ICD JSON manifest(s) detected", count);
        return true;
    }
    snprintf(detail, cap, "no Vulkan ICD JSON manifests found");
    return false;
}

static bool find_rust_lld(char *out, size_t cap) {
    char rustc_path[256];
    if (!find_in_path("rustc", rustc_path, sizeof(rustc_path))) return false;
    char *argv[] = { "rustc", "--print", "sysroot", NULL };
    char buf[384];
    if (run_exec_capture(argv, buf, sizeof(buf)) != 0) return false;
    size_t len = strlen(buf);
    while (len > 0u && (buf[len - 1u] == '\n' || buf[len - 1u] == '\r')) buf[--len] = '\0';
    char cand[512];
    snprintf(cand, sizeof(cand), "%.380s/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld", buf);
    if (access(cand, X_OK) == 0) {
        snprintf(out, cap, "%.*s", (int)(cap > 0u ? cap - 1u : 0u), cand);
        return true;
    }
    return false;
}

static void run_toolchain_checks(bool skip_native_deps) {
    bool native_req = !skip_native_deps;
    char p[256] = "";
    bool ok;
    ok = find_in_path("gcc", p, sizeof(p));
    add_check("gcc", ok, true, ok ? p : "not found");
    p[0] = '\0';
    ok = find_in_path("clang", p, sizeof(p));
    add_check("clang", ok, false, ok ? p : "not found");
    p[0] = '\0';
    ok = find_in_path("musl-gcc", p, sizeof(p));
    add_check("musl-gcc", ok, false, ok ? p : "not found (optional static unity build)");
    p[0] = '\0';
    ok = find_in_path("glslc", p, sizeof(p));
    add_check("glslc", ok, native_req, ok ? p : (native_req ? "not found" : "not found (skipped in CI/headless mode)"));
    p[0] = '\0';
    ok = find_in_path("wayland-scanner", p, sizeof(p));
    add_check("wayland-scanner", ok, native_req, ok ? p : (native_req ? "not found" : "not found (skipped in CI/headless mode)"));

    p[0] = '\0';
    bool has_wasm_ld = find_in_path("wasm-ld", p, sizeof(p)) || find_rust_lld(p, sizeof(p));
    add_check("wasm-ld", has_wasm_ld, false, has_wasm_ld ? p : "not found (optional freestanding wasm32)");

    static const char *const k_pkgs[] = {
        "wayland-client", "wayland-protocols", "xkbcommon",
        "vulkan", "freetype2", "harfbuzz", "fontconfig", "libpng"
    };
    for (size_t i = 0u; i < sizeof(k_pkgs) / sizeof(k_pkgs[0]); i++) {
        char ver[128] = "";
        char *argv[] = { "pkg-config", "--modversion", (char *)k_pkgs[i], NULL };
        int rc = run_exec_capture(argv, ver, sizeof(ver));
        size_t vl = strlen(ver);
        while (vl > 0u && (ver[vl - 1u] == '\n' || ver[vl - 1u] == '\r')) ver[--vl] = '\0';
        char cname[64];
        snprintf(cname, sizeof(cname), "pkg:%s", k_pkgs[i]);
        add_check(cname, rc == 0, native_req,
                  rc == 0 ? ver : (native_req ? "missing pkg-config package" : "missing (skipped in CI/headless mode)"));
    }

    const char *wl_dpy = getenv("WAYLAND_DISPLAY");
    add_check("wayland-session", wl_dpy && wl_dpy[0], false,
              (wl_dpy && wl_dpy[0]) ? wl_dpy : "headless (WAYLAND_DISPLAY unset)");

    char vk_det[256] = "";
    bool vk_ok = has_vulkan_icd(vk_det, sizeof(vk_det));
    add_check("vulkan-icd", vk_ok, native_req, vk_det);

    p[0] = '\0';
    bool has_chr = find_in_path("/usr/lib/chromium/chromium", p, sizeof(p)) ||
                   find_in_path("chromium", p, sizeof(p)) ||
                   find_in_path("google-chrome", p, sizeof(p)) ||
                   find_in_path("chromium-browser", p, sizeof(p));
    add_check("chromium", has_chr, false, has_chr ? p : "not found (optional for `igni verify --wasm`)");

    p[0] = '\0';
    bool has_zen = find_in_path("zen-browser", p, sizeof(p)) ||
                   find_in_path("firefox", p, sizeof(p));
    add_check("zen-browser", has_zen, false, has_zen ? p : "not found (optional BiDi target for `igni verify --wasm`)");
}

/* ==================== Drift & Retired-Symbol Auditor ==================== */

static char *read_file_text(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 4 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1u, (size_t)sz, fp);
    buf[rd] = '\0';
    fclose(fp);
    return buf;
}

static bool is_ident_c(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static bool line_has_symbol(const char *line, const char *sym) {
    size_t slen = strlen(sym);
    const char *p = strstr(line, sym);
    while (p) {
        bool lb = (p == line) || !is_ident_c(p[-1]);
        bool rb = !is_ident_c(sym[slen - 1u]) || !is_ident_c(p[slen]);
        if (lb && rb) return true;
        p = strstr(p + 1, sym);
    }
    return false;
}

static void scan_file_for_retired_clay(const char *path, bool is_core_header) {
    FILE *fp = fopen(path, "r");
    if (!fp) {
        add_drift(path, 0, "MISSING_FILE", "Expected repository file does not exist");
        return;
    }

    static const char *const k_retired[] = {
        "CLAY(", "CLAY_ID(", "CLAY_TEXT(", "CLAY_SIZING_", "CLAY_BORDER_ALL",
        "Clay_Layout", "Clay_GetScrollOffset", "Clay_RenderCommand", "clay.h",
        "iui_draw.h", "iui_w_button", "iui_w_slider", "iui_w_tabs",
        "iui_w_textfield", "iui_w_chip_flow", "iui_w_artwork", "iui_w_badge"
    };

    static const char *const k_banned_inc[] = {
        "<unistd.h>", "<fcntl.h>", "<pthread.h>", "<dlfcn.h>", "<poll.h>",
        "<sys/", "<linux/", "<wayland", "<vulkan", "<freetype", "<hb.h>", "<png.h>"
    };

    static const char *const k_retired_cli[] = {
        "ignite-ui-init", "ignite-ui-lint", "ignite-ui-verify", "ignite-ui-audit",
        "ignite-ui-ctl", "ignite-ui-workbench", "ignite-ui-doc", "ignite-ui-schema",
        "ignite-ui-doctor", "ignite-ui-learn"
    };

    char line[4096];
    int lno = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        lno++;
        for (size_t i = 0u; i < sizeof(k_retired) / sizeof(k_retired[0]); i++) {
            if (line_has_symbol(line, k_retired[i])) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Retired legacy Clay/v0.3 symbol '%s' found", k_retired[i]);
                add_drift(path, lno, "STALE_CLAY_REF", msg);
            }
        }
        if (!is_core_header) {
            for (size_t i = 0u; i < sizeof(k_retired_cli) / sizeof(k_retired_cli[0]); i++) {
                if (strstr(line, k_retired_cli[i]) != NULL) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Retired legacy CLI '%s' found (use `igni <subcmd>`)", k_retired_cli[i]);
                    add_drift(path, lno, "STALE_CLI_REF", msg);
                }
            }
        }
        if (is_core_header && strstr(line, "#include") != NULL) {
            for (size_t i = 0u; i < sizeof(k_banned_inc) / sizeof(k_banned_inc[0]); i++) {
                if (strstr(line, k_banned_inc[i]) != NULL) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Forbidden OS/GPU header '%s' in core header", k_banned_inc[i]);
                    add_drift(path, lno, "CORE_ISOLATION", msg);
                }
            }
        }
    }
    fclose(fp);
}

static char *concat_core_headers(const char *root) {
    char dir_path[512];
    snprintf(dir_path, sizeof(dir_path), "%s/include/igni/core", root);
    DIR *d = opendir(dir_path);
    if (!d) {
        add_drift(dir_path, 0, "MISSING_CORE_DIR", "Cannot open include/igni/core");
        return NULL;
    }

    size_t cap = 65536u;
    size_t len = 0u;
    char *all = (char *)malloc(cap);
    if (!all) { closedir(d); return NULL; }
    all[0] = '\0';

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        size_t nl = strlen(ent->d_name);
        if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
        char fpath[768];
        snprintf(fpath, sizeof(fpath), "%.450s/%.200s", dir_path, ent->d_name);
        scan_file_for_retired_clay(fpath, true);

        char *txt = read_file_text(fpath);
        if (!txt) continue;
        size_t tlen = strlen(txt);
        if (len + tlen + 2u > cap) {
            while (len + tlen + 2u > cap) cap *= 2u;
            char *nb = (char *)realloc(all, cap);
            if (!nb) { free(txt); break; }
            all = nb;
        }
        memcpy(all + len, txt, tlen);
        len += tlen;
        all[len++] = '\n';
        all[len] = '\0';
        free(txt);
    }
    closedir(d);
    return all;
}

static int line_number_at(const char *buf, const char *pos) {
    if (!buf || !pos || pos < buf) return 0;
    int line = 1;
    for (const char *p = buf; p < pos; p++) {
        if (*p == '\n') line++;
    }
    return line;
}

static bool has_css_prop_val(const char *src, const char *prop, const char *val) {
    size_t plen = strlen(prop);
    size_t vlen = strlen(val);
    const char *p = strstr(src, prop);
    while (p) {
        bool lb = (p == src) || (!is_ident_c(p[-1]) && p[-1] != '-');
        if (lb) {
            const char *q = p + plen;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == ':') {
                q++;
                while (*q == ' ' || *q == '\t') q++;
                if (strncmp(q, val, vlen) == 0 && !is_ident_c(q[vlen]) && q[vlen] != '-') {
                    return true;
                }
            }
        }
        p = strstr(p + 1, prop);
    }
    return false;
}

static bool pos_in_js_line_comment(const char *buf, const char *pos) {
    const char *ls = pos;
    while (ls > buf && ls[-1] != '\n') ls--;
    const char *trim = ls;
    while (trim < pos && (*trim == ' ' || *trim == '\t' || *trim == '\r')) trim++;
    if (trim + 1 < pos && trim[0] == '/' && (trim[1] == '/' || trim[1] == '*')) return true;
    if (trim < pos && trim[0] == '*') return true;
    for (const char *c = trim; c + 1 < pos; c++) {
        if (c[0] == '/' && c[1] == '/' && (c == trim || (c[-1] != ':' && c[-1] != '\\'))) {
            return true;
        }
    }
    return false;
}

static int find_code_symbol_line(const char *src, const char *sym) {
    size_t slen = strlen(sym);
    int lno = 1;
    const char *line = src;
    while (line && *line) {
        const char *nl = strchr(line, '\n');
        size_t llen = nl ? (size_t)(nl - line) : strlen(line);
        const char *trim = line;
        while (trim < line + llen && (*trim == ' ' || *trim == '\t' || *trim == '\r')) trim++;
        size_t rem = (size_t)((line + llen) - trim);
        bool is_comment = (rem >= 2u && trim[0] == '/' && (trim[1] == '/' || trim[1] == '*')) ||
                          (rem >= 1u && trim[0] == '*');
        if (!is_comment && rem >= slen) {
            for (const char *p = trim; p + slen <= line + llen; p++) {
                if (memcmp(p, sym, slen) == 0) {
                    bool lb = (p == trim) || !is_ident_c(p[-1]);
                    bool rb = (p + slen == line + llen) || !is_ident_c(p[slen]);
                    if (lb && rb && !pos_in_js_line_comment(line, p)) return lno;
                }
            }
        }
        if (!nl) break;
        line = nl + 1;
        lno++;
    }
    return 0;
}

static const char *find_js_method_body(const char *js, const char *name,
                                       const char **out_sig_start,
                                       const char **out_sig_end,
                                       const char **out_body_end) {
    size_t nlen = strlen(name);
    const char *p = strstr(js, name);
    while (p) {
        bool lb = (p == js) || (!is_ident_c(p[-1]) && p[-1] != '.');
        if (lb && p[nlen] == '(' && !pos_in_js_line_comment(js, p)) {
            const char *rp = strchr(p + nlen + 1, ')');
            if (rp) {
                const char *q = rp + 1;
                while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
                if (*q == '{') {
                    int depth = 0;
                    const char *cur = q;
                    while (*cur) {
                        if (*cur == '{') {
                            depth++;
                        } else if (*cur == '}') {
                            depth--;
                            if (depth == 0) {
                                if (out_sig_start) *out_sig_start = p;
                                if (out_sig_end)   *out_sig_end = rp + 1;
                                if (out_body_end)  *out_body_end = cur + 1;
                                return q;
                            }
                        }
                        cur++;
                    }
                    return NULL;
                }
            }
        }
        p = strstr(p + 1, name);
    }
    return NULL;
}

static const char *find_js_listener_body(const char *js, const char *event_name,
                                         const char **out_body_end) {
    size_t elen = strlen(event_name);
    const char *p = strstr(js, "addEventListener(");
    while (p) {
        if (!pos_in_js_line_comment(js, p)) {
            const char *q = p + 17;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            if ((*q == '"' || *q == '\'') &&
                strncmp(q + 1, event_name, elen) == 0 &&
                q[1 + elen] == *q) {
                const char *brace = strchr(q + 2 + elen, '{');
                if (brace) {
                    int depth = 0;
                    const char *cur = brace;
                    while (*cur) {
                        if (*cur == '/' && cur[1] == '/') {
                            cur += 2;
                            while (*cur && *cur != '\n') cur++;
                            continue;
                        }
                        if (*cur == '/' && cur[1] == '*') {
                            cur += 2;
                            while (*cur && !(cur[0] == '*' && cur[1] == '/')) cur++;
                            if (*cur) cur += 2;
                            continue;
                        }
                        if (*cur == '"' || *cur == '\'' || *cur == '`') {
                            char quote = *cur++;
                            while (*cur && *cur != quote) {
                                if (*cur == '\\' && cur[1]) cur += 2;
                                else cur++;
                            }
                            if (*cur == quote) cur++;
                            continue;
                        }
                        if (*cur == '{') {
                            depth++;
                        } else if (*cur == '}') {
                            depth--;
                            if (depth == 0) {
                                if (out_body_end) *out_body_end = cur + 1;
                                return brace;
                            }
                        }
                        cur++;
                    }
                    return NULL;
                }
            }
        }
        p = strstr(p + 1, "addEventListener(");
    }
    return NULL;
}

static const char *js_skip_ws(const char *p, const char *end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static bool js_skip_trivia(const char **pp, const char *end) {
    const char *p = *pp;
    if (p + 1 < end && p[0] == '/' && p[1] == '/') {
        p += 2;
        while (p < end && *p != '\n') p++;
        *pp = p;
        return true;
    }
    if (p + 1 < end && p[0] == '/' && p[1] == '*') {
        p += 2;
        while (p + 1 < end && !(p[0] == '*' && p[1] == '/')) p++;
        if (p + 1 < end) p += 2;
        else p = end;
        *pp = p;
        return true;
    }
    if (p < end && (*p == '"' || *p == '\'' || *p == '`')) {
        char q = *p++;
        while (p < end && *p != q) {
            if (*p == '\\' && p + 1 < end) p += 2;
            else p++;
        }
        if (p < end && *p == q) p++;
        *pp = p;
        return true;
    }
    return false;
}

static const char *find_code_substr(const char *buf, const char *end, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0u || !buf || !end || end <= buf) return NULL;
    bool left_id  = is_ident_c(needle[0]);
    bool right_id = is_ident_c(needle[nlen - 1u]);
    const char *p = buf;
    while (p < end) {
        if (js_skip_trivia(&p, end)) continue;
        if (p + nlen <= end && memcmp(p, needle, nlen) == 0) {
            bool lb = !left_id  || (p == buf) || !is_ident_c(p[-1]);
            bool rb = !right_id || (p + nlen == end) || !is_ident_c(p[nlen]);
            if (lb && rb) return p;
        }
        p++;
    }
    return NULL;
}

static const char *js_match_eq_op(const char *p, const char *end) {
    p = js_skip_ws(p, end);
    if (p + 3 <= end && p[0] == '=' && p[1] == '=' && p[2] == '=') return p + 3;
    if (p + 2 <= end && p[0] == '=' && p[1] == '=' && (p + 2 == end || p[2] != '=')) return p + 2;
    return NULL;
}

static const char *js_match_ident_tok(const char *p, const char *end, const char *tok) {
    p = js_skip_ws(p, end);
    size_t tlen = strlen(tok);
    if (p + tlen <= end && memcmp(p, tok, tlen) == 0 &&
        (p + tlen == end || !is_ident_c(p[tlen]))) {
        return p + tlen;
    }
    return NULL;
}

static const char *js_match_quoted_lit(const char *p, const char *end, const char *lit) {
    p = js_skip_ws(p, end);
    size_t llen = strlen(lit);
    if (p + llen + 2u <= end && (*p == '"' || *p == '\'')) {
        char q = *p;
        if (memcmp(p + 1, lit, llen) == 0 && p[1 + llen] == q) {
            return p + llen + 2u;
        }
    }
    return NULL;
}

static const char *find_js_zoom_reset_cond(const char *buf, const char *end, const char **out_next) {
    if (!buf || !end || end <= buf) return NULL;
    const char *p = buf;
    while (p < end) {
        if (js_skip_trivia(&p, end)) continue;
        if (is_ident_c(*p) && (p == buf || !is_ident_c(p[-1]))) {
            const char *m = NULL;
            /* 1. IG_KEY_0 symbol */
            if ((m = js_match_ident_tok(p, end, "IG_KEY_0")) != NULL) {
                if (out_next) *out_next = m;
                return p;
            }
            /* 2. k === 17 / k == 17 (whitespace-tolerant, strict digit boundary so 170 never matches) */
            if ((m = js_match_ident_tok(p, end, "k")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = eq ? js_match_ident_tok(eq, end, "17") : NULL;
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 2b. Reversed 17 === k / 17 == k */
            if ((m = js_match_ident_tok(p, end, "17")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = eq ? js_match_ident_tok(eq, end, "k") : NULL;
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 3. keyCode === 48 / which === 48 (whitespace-tolerant, digit boundary) */
            if ((m = js_match_ident_tok(p, end, "keyCode")) != NULL ||
                (m = js_match_ident_tok(p, end, "which")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = eq ? js_match_ident_tok(eq, end, "48") : NULL;
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 3b. Reversed 48 === ev.keyCode / 48 === keyCode */
            if ((m = js_match_ident_tok(p, end, "48")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                if (eq) {
                    const char *q = js_skip_ws(eq, end);
                    while (q < end && (is_ident_c(*q) || *q == '.')) {
                        const char *rhs = js_match_ident_tok(q, end, "keyCode");
                        if (!rhs) rhs = js_match_ident_tok(q, end, "which");
                        if (rhs) {
                            if (out_next) *out_next = rhs;
                            return p;
                        }
                        if (*q == '.') q++;
                        else { while (q < end && is_ident_c(*q)) q++; }
                    }
                }
            }
            /* 4. key === "0" / key == '0' (whitespace-tolerant) */
            if ((m = js_match_ident_tok(p, end, "key")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = eq ? js_match_quoted_lit(eq, end, "0") : NULL;
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 5. code === "Digit0" / "Numpad0" (whitespace-tolerant) */
            if ((m = js_match_ident_tok(p, end, "code")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = NULL;
                if (eq) {
                    rhs = js_match_quoted_lit(eq, end, "Digit0");
                    if (!rhs) rhs = js_match_quoted_lit(eq, end, "Numpad0");
                }
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 6. switch case "Digit0" / "Numpad0" / "0" / 17 / 48 */
            if ((m = js_match_ident_tok(p, end, "case")) != NULL) {
                const char *rhs = js_match_quoted_lit(m, end, "Digit0");
                if (!rhs) rhs = js_match_quoted_lit(m, end, "Numpad0");
                if (!rhs) rhs = js_match_quoted_lit(m, end, "0");
                if (!rhs) rhs = js_match_ident_tok(m, end, "17");
                if (!rhs) rhs = js_match_ident_tok(m, end, "48");
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            while (p < end && is_ident_c(*p)) p++;
            continue;
        }
        p++;
    }
    return NULL;
}

static bool has_fontcss_logical_px(const char *src) {
    const char *p = strstr(src, "fontCss(");
    while (p) {
        if (!pos_in_js_line_comment(src, p)) {
            const char *comma = strchr(p + 8, ',');
            const char *rp = strchr(p + 8, ')');
            if (comma && rp && comma < rp) {
                const char *arg = comma + 1;
                while (arg < rp && (*arg == ' ' || *arg == '\t')) arg++;
                if ((size_t)(rp - arg) >= 9u && memcmp(arg, "logicalPx", 9u) == 0) {
                    const char *after = arg + 9;
                    while (after < rp && (*after == ' ' || *after == '\t')) after++;
                    if (after == rp) return true;
                }
            }
        }
        p = strstr(p + 1, "fontCss(");
    }
    return false;
}

static const char *find_substr_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return NULL;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return p;
    }
    return NULL;
}

static bool has_md_http_link(const char *s) {
    const char *p = s;
    while ((p = strstr(p, "](http")) != NULL) {
        const char *lb = p;
        while (lb > s && *lb != '\n' && *lb != '[') lb--;
        if (*lb == '[' && lb + 1 < p) return true;
        p += 6;
    }
    return false;
}

static void check_web_shell_hygiene(const char *root) {
    char html_path[512];
    snprintf(html_path, sizeof(html_path), "%s/site/index.html", root);
    char *html = read_file_text(html_path);
    if (html) {
        /* 1. Static 100vh without 100dvh clips mobile browser bottoms behind OS toolbars */
        const char *vh = strstr(html, "100vh");
        if (vh != NULL && strstr(html, "100dvh") == NULL) {
            add_drift(html_path, line_number_at(html, vh), "WEB_STATIC_100VH",
                      "Static '100vh' used without '100dvh' (clips mobile browser bottoms behind OS toolbars)");
        }
        /* 2. Missing overscroll-behavior: none allows mobile rubber-band / pull-to-refresh */
        if (!has_css_prop_val(html, "overscroll-behavior", "none")) {
            add_drift(html_path, 0, "WEB_NO_OVERSCROLL_LOCK",
                      "Missing 'overscroll-behavior: none' in site/index.html (allows mobile pull-to-refresh/bounce)");
        }
        free(html);
    }

    char js_path[512];
    snprintf(js_path, sizeof(js_path), "%s/site/igni_host.js", root);
    char *js = read_file_text(js_path);
    if (js) {
        /* 3. Missing visualViewport tracking misses mobile address bar & virtual keyboard resizes */
        if (find_code_symbol_line(js, "visualViewport") == 0) {
            add_drift(js_path, 0, "WEB_NO_VISUAL_VIEWPORT",
                      "Missing 'visualViewport' resize tracking in site/igni_host.js (mobile toolbar & keyboard layout)");
        }

        /* 4. Text measurement/rasterization scale drift: measureRun vs getRun physical-pixel rounding */
        {
            const char *mr_sig_s = NULL, *mr_sig_e = NULL, *mr_end = NULL;
            const char *mr_body = find_js_method_body(js, "measureRun", &mr_sig_s, &mr_sig_e, &mr_end);
            const char *gr_end = NULL;
            const char *gr_body = find_js_method_body(js, "getRun", NULL, NULL, &gr_end);
            if (mr_body && mr_end && mr_end > mr_body) {
                size_t mr_len = (size_t)(mr_end - mr_body);
                char *mr_src = (char *)malloc(mr_len + 1u);
                if (mr_src) {
                    memcpy(mr_src, mr_body, mr_len);
                    mr_src[mr_len] = '\0';

                    bool uses_logical_font = has_fontcss_logical_px(mr_src);
                    bool gr_uses_phys = false;
                    if (gr_body && gr_end && gr_end > gr_body) {
                        size_t gr_len = (size_t)(gr_end - gr_body);
                        char *gr_src = (char *)malloc(gr_len + 1u);
                        if (gr_src) {
                            memcpy(gr_src, gr_body, gr_len);
                            gr_src[gr_len] = '\0';
                            gr_uses_phys = (strstr(gr_src, "physPx") != NULL) ||
                                           (strstr(gr_src, "Math.round") != NULL);
                            free(gr_src);
                        }
                    }

                    bool mr_sig_has_scale = false;
                    if (mr_sig_s && mr_sig_e && mr_sig_e > mr_sig_s) {
                        size_t sig_len = (size_t)(mr_sig_e - mr_sig_s);
                        char sig_buf[256];
                        if (sig_len >= sizeof(sig_buf)) sig_len = sizeof(sig_buf) - 1u;
                        memcpy(sig_buf, mr_sig_s, sig_len);
                        sig_buf[sig_len] = '\0';
                        mr_sig_has_scale = line_has_symbol(sig_buf, "scale");
                    }

                    bool mr_uses_phys = (strstr(mr_src, "physPx") != NULL) ||
                                        (strstr(mr_src, "PhysPx") != NULL) ||
                                        (strstr(mr_src, "Math.round") != NULL) ||
                                        (strstr(mr_src, "getRun(") != NULL);
                    bool mr_uses_scale = !mr_sig_has_scale || line_has_symbol(mr_src, "scale");

                    if (uses_logical_font) {
                        add_drift(js_path, line_number_at(js, mr_body), "WEB_TEXT_SCALE_DRIFT",
                                  "GlyphAtlas.measureRun uses fontCss(slot, logicalPx) instead of rounded physical px (physPx)");
                    } else if (gr_uses_phys && (!mr_uses_phys || !mr_uses_scale)) {
                        add_drift(js_path, line_number_at(js, mr_body), "WEB_TEXT_SCALE_DRIFT",
                                  "GlyphAtlas.measureRun does not match getRun physical-pixel (physPx) rounding & scale");
                    }
                    free(mr_src);
                }
            }
        }

        /* 5. Thin-Host law: touch drag & momentum physics belong in C11 core, not JS */
        {
            int mom_fn_line  = find_code_symbol_line(js, "startTouchMomentum");
            int mom_raf_line = find_code_symbol_line(js, "momentumRaf");
            if (mom_fn_line > 0 || mom_raf_line > 0) {
                int line = (mom_fn_line > 0 && (mom_raf_line == 0 || mom_fn_line < mom_raf_line))
                           ? mom_fn_line : mom_raf_line;
                add_drift(js_path, line, "WEB_JS_TOUCH_PHYSICS",
                          "Duplicated JS touch momentum physics (startTouchMomentum/momentumRaf) violates Thin-Host law; move to C11 core");
            }
        }

        /* 6. Option 1 Zoom Hygiene: allow Ctrl/Cmd++ and - to drive Igni's crisp rem reflow zoom,
         *    but NEVER preventDefault Ctrl+0 / Cmd+0 reset (traps saved browser zoom) or Ctrl+Wheel. */
        {
            const char *kd_end = NULL;
            const char *kd_body = find_js_listener_body(js, "keydown", &kd_end);
            if (kd_body && kd_end && kd_end > kd_body) {
                const char *scan = kd_body;
                const char *hit = NULL;
                const char *next_scan = NULL;
                while ((hit = find_js_zoom_reset_cond(scan, kd_end, &next_scan)) != NULL) {
                    const char *stmt_end = next_scan ? next_scan : (hit + 1);
                    int brace_depth = 0;
                    while (stmt_end < kd_end) {
                        if (js_skip_trivia(&stmt_end, kd_end)) continue;
                        if (*stmt_end == '{') brace_depth++;
                        else if (*stmt_end == '}') {
                            if (brace_depth == 0) break;
                            brace_depth--;
                            if (brace_depth == 0) { stmt_end++; break; }
                        } else if (*stmt_end == ';' && brace_depth == 0) {
                            stmt_end++;
                            break;
                        }
                        stmt_end++;
                    }
                    if (find_code_substr(next_scan ? next_scan : hit, stmt_end, "preventDefault") != NULL) {
                        add_drift(js_path, line_number_at(js, hit), "WEB_ZOOM_RESET_HIJACK",
                                  "keydown listener calls preventDefault() on Ctrl+0/Cmd+0 zoom reset (traps saved browser zoom)");
                        break;
                    }
                    scan = next_scan ? next_scan : (hit + 1);
                }
            }

            const char *wh_end = NULL;
            const char *wh_body = find_js_listener_body(js, "wheel", &wh_end);
            if (wh_body && wh_end && wh_end > wh_body) {
                const char *pd = find_code_substr(wh_body, wh_end, "preventDefault");
                if (pd) {
                    const char *ctrl_guard = find_code_substr(wh_body, pd, "ctrlKey");
                    if (!ctrl_guard) {
                        add_drift(js_path, line_number_at(js, pd), "WEB_ZOOM_WHEEL_HIJACK",
                                  "wheel listener calls preventDefault() without checking ev.ctrlKey (blocks native browser zoom/pinch)");
                    }
                }
            }
        }

        free(js);
    }

    /* 6b. Generic Host Isolation: all 4 generic browser host ES modules must stay 100% generic
     *     for EVERY Igni app with zero flagship-site Studio compiler, Local AI, or app-specific symbols. */
    {
        static const char *const k_host_js_modules[4] = {
            "site/igni_host.js",
            "site/igni_webgpu.js",
            "site/igni_webgl2.js",
            "site/igni_web_os.js"
        };
        static const char *const k_banned_host_tokens[] = {
            "ig_studio_", "cc_worker", "studio_worker", "cc.wasm",
            "STUDIO_AI_", "ollama", "llama.cpp", "studio_guest",
            "sdk_headers", "igni_site.wasm", "studioWorker", "studioAi"
        };
        for (size_t m = 0u; m < sizeof(k_host_js_modules) / sizeof(k_host_js_modules[0]); m++) {
            char mod_path[512];
            snprintf(mod_path, sizeof(mod_path), "%s/%s", root, k_host_js_modules[m]);
            char *mod_js = read_file_text(mod_path);
            if (!mod_js) continue;
            for (size_t i = 0u; i < sizeof(k_banned_host_tokens) / sizeof(k_banned_host_tokens[0]); i++) {
                const char *hit = find_substr_ci(mod_js, k_banned_host_tokens[i]);
                if (hit) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "App-specific / flagship-site symbol '%s' found in generic %s "
                             "(move behind mountIgni opts.extraImports)",
                             k_banned_host_tokens[i], k_host_js_modules[m]);
                    add_drift(mod_path, line_number_at(mod_js, hit), "WEB_HOST_APP_LEAK", msg);
                }
            }
            free(mod_js);
        }
    }

    /* 7. Discovery hygiene: evergreen site/llms.txt + ARD v1.0 manifest matching skills/igni-* */
    {
        char llms_path[512];
        snprintf(llms_path, sizeof(llms_path), "%s/site/llms.txt", root);
        char *llms = read_file_text(llms_path);
        if (!llms) {
            add_drift(llms_path, 0, "WEB_LLMS_MISSING", "Missing site/llms.txt");
        } else {
            bool has_h1 = (strncmp(llms, "# ", 2u) == 0) || (strstr(llms, "\n# ") != NULL);
            if (strlen(llms) <= 50u || !has_h1 || !has_md_http_link(llms)) {
                add_drift(llms_path, 0, "WEB_LLMS_INVALID",
                          "site/llms.txt must be >50 bytes with '# ' H1 and a Markdown [text](http...) link");
            }
            free(llms);
        }

        char ard_path[512];
        snprintf(ard_path, sizeof(ard_path), "%s/site/.well-known/ard.json", root);
        char *ard = read_file_text(ard_path);
        if (!ard) {
            add_drift(ard_path, 0, "WEB_ARD_MISSING", "Missing site/.well-known/ard.json");
        } else {
            if (!strstr(ard, "\"specVersion\"") || !strstr(ard, "\"urn:air:igni.stonebreak.dev:skill:")) {
                add_drift(ard_path, 0, "WEB_ARD_INVALID",
                          "site/.well-known/ard.json missing \"specVersion\" or \"urn:air:igni.stonebreak.dev:skill:\"");
            }
            char sk_dir[512];
            snprintf(sk_dir, sizeof(sk_dir), "%s/skills", root);
            DIR *sd = opendir(sk_dir);
            if (sd) {
                struct dirent *ent;
                while ((ent = readdir(sd)) != NULL) {
                    if (strncmp(ent->d_name, "igni-", 5u) != 0) continue;
                    char sp[768];
                    snprintf(sp, sizeof(sp), "%.460s/%.200s", sk_dir, ent->d_name);
                    struct stat st;
                    if (stat(sp, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                    char urn[160];
                    snprintf(urn, sizeof(urn), "\"urn:air:igni.stonebreak.dev:skill:%.100s\"", ent->d_name);
                    if (!strstr(ard, urn)) {
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                                 "site/.well-known/ard.json missing entry for skills/%.64s",
                                 ent->d_name);
                        add_drift(ard_path, 0, "WEB_ARD_SKILL_DRIFT", msg);
                    }
                }
                closedir(sd);
            }
            free(ard);
        }
    }
}

static bool doc_parse_define_str(const char *buf, const char *macro, char *out, size_t cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "#define %s", macro);
    const char *p = strstr(buf, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return false;
    p++;
    size_t pos = 0u;
    while (*p && *p != '"' && *p != '\n' && *p != '\r') {
        if (*p == '\\' && p[1]) p++;
        if (pos + 1u < cap) out[pos++] = *p;
        p++;
    }
    if (cap > 0u) out[pos] = '\0';
    return (*p == '"' && pos > 0u);
}

static bool doc_parse_define_u32(const char *buf, const char *macro, uint32_t *out) {
    char pat[128];
    snprintf(pat, sizeof(pat), "#define %s", macro);
    const char *p = strstr(buf, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (!isdigit((unsigned char)*p)) return false;
    *out = (uint32_t)strtoul(p, NULL, 10);
    return true;
}

static uint32_t doc_count_icons(const char *root) {
    char fpath[512];
    snprintf(fpath, sizeof(fpath), "%s/include/igni/core/ig_types.h", root);
    FILE *fp = fopen(fpath, "r");
    if (!fp) return 0u;
    char line[512];
    bool in_enum = false;
    uint32_t count = 0u;
    while (fgets(line, (int)sizeof(line), fp)) {
        if (!in_enum) {
            if (strstr(line, "IG_ICON_NONE") != NULL) in_enum = true;
            continue;
        }
        if (strstr(line, "IG_ICON_USER_BASE") != NULL) break;
        if (strstr(line, "IG_ICON_") != NULL) count++;
    }
    fclose(fp);
    return count;
}

static uint32_t doc_count_skills(const char *root) {
    char dpath[512];
    snprintf(dpath, sizeof(dpath), "%s/skills", root);
    DIR *d = opendir(dpath);
    if (!d) return 0u;
    uint32_t count = 0u;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char p[768];
        snprintf(p, sizeof(p), "%.460s/%.200s/SKILL.md", dpath, ent->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) count++;
    }
    closedir(d);
    return count;
}

static void scan_file_for_stale_claims(const char *spath, const char *const *claims, size_t n_claims) {
    FILE *sfp = fopen(spath, "r");
    if (!sfp) return;
    char sline[4096];
    int slno = 0;
    while (fgets(sline, (int)sizeof(sline), sfp)) {
        slno++;
        for (size_t ci = 0u; ci < n_claims; ci++) {
            const char *cl = claims[ci];
            bool num_lead = isdigit((unsigned char)cl[0]);
            const char *p = strstr(sline, cl);
            while (p != NULL) {
                if (!num_lead || p == sline || (!isdigit((unsigned char)p[-1]) && p[-1] != '.')) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Stale hardcoded stat/claim '%s' (wire to site_benchmarks_data.h or live value)",
                             cl);
                    add_drift(spath, slno, "STALE_SITE_STAT", msg);
                    break;
                }
                p = strstr(p + 1, cl);
            }
        }
    }
    fclose(sfp);
}

static int strncasecmp_ascii(const char *a, const char *b, size_t n) {
    for (size_t i = 0u; i < n; i++) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb || ca == 0) return ca - cb;
    }
    return 0;
}

static bool has_digit_arrow_delta(const char *line) {
    for (const char *p = line; *p; p++) {
        if (!isdigit((unsigned char)*p)) continue;
        const char *q = p;
        while (isdigit((unsigned char)*q)) q++;
        while (*q == ' ' || *q == '\t') q++;
        if ((q[0] == '-' && q[1] == '>') ||
            (memcmp(q, "\xE2\x86\x92", 3u) == 0)) {
            return true;
        }
    }
    return false;
}

static bool is_historical_doc_line(const char *line) {
    return strstr(line, "v0.4.") != NULL ||
           strstr(line, "v0.3.") != NULL ||
           strstr(line, "v0.2.") != NULL ||
           strstr(line, "v0.1.") != NULL ||
           strstr(line, "Previously in") != NULL ||
           has_digit_arrow_delta(line);
}

static void check_live_doc_counts(const char *root, uint32_t bench_comps, uint32_t live_icons) {
    static const char *const k_comp_docs[] = {
        "AGENTS.md",
        "README.md",
        "DESIGN-SYSTEM.md",
        "skills/igni-components/SKILL.md"
    };
    static const char *const k_icon_docs[] = {
        "AGENTS.md",
        "README.md",
        "DESIGN-SYSTEM.md",
        "skills/igni-craft/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-backends/SKILL.md"
    };

    if (bench_comps > 0u) {
        for (size_t di = 0u; di < sizeof(k_comp_docs) / sizeof(k_comp_docs[0]); di++) {
            char fpath[512];
            snprintf(fpath, sizeof(fpath), "%s/%s", root, k_comp_docs[di]);
            FILE *fp = fopen(fpath, "r");
            if (!fp) continue;
            bool saw_live = false;
            char line[8192];
            int lno = 0;
            while (fgets(line, (int)sizeof(line), fp)) {
                lno++;
                if (is_historical_doc_line(line)) continue;
                for (const char *p = line; *p; p++) {
                    if (!isdigit((unsigned char)*p) || (p > line && (isalnum((unsigned char)p[-1]) || p[-1] == '~'))) {
                        continue;
                    }
                    char *endp = NULL;
                    unsigned long val = strtoul(p, &endp, 10);
                    if (!endp || endp == p) continue;
                    const char *q = endp;
                    while (*q == ' ' || *q == '\t') q++;
                    bool is_comp_phrase = false;
                    if (strncasecmp_ascii(q, "retained", 8u) == 0) {
                        const char *r = q + 8;
                        while (*r == ' ' || *r == '\t') r++;
                        if (strncasecmp_ascii(r, "component", 9u) == 0 ||
                            strncasecmp_ascii(r, "widget", 6u) == 0 ||
                            strncasecmp_ascii(r, "pure-c11", 8u) == 0 ||
                            strncasecmp_ascii(r, "igni", 4u) == 0) {
                            is_comp_phrase = true;
                        }
                    } else if (*endp == '-' && strncasecmp_ascii(endp + 1, "Component", 9u) == 0) {
                        is_comp_phrase = true;
                    } else if ((strncasecmp_ascii(q, "widgets", 7u) == 0 ||
                                strncasecmp_ascii(q, "components", 10u) == 0) &&
                               (p - line >= 4 && strncasecmp_ascii(p - 4, "all ", 4u) == 0)) {
                        is_comp_phrase = true;
                    }
                    if (is_comp_phrase && val >= 20ul && val <= 500ul) {
                        if ((uint32_t)val == bench_comps) {
                            saw_live = true;
                        } else {
                            char msg[256];
                            snprintf(msg, sizeof(msg),
                                     "Stale component count %lu in %s (expected live IG_BENCH_COMPONENT_COUNT=%u)",
                                     val, k_comp_docs[di], bench_comps);
                            add_drift(k_comp_docs[di], lno, "LIVE_COUNT_DRIFT", msg);
                        }
                    }
                    p = endp - 1;
                }
            }
            fclose(fp);
            if (!saw_live) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "%s does not mention live component count (%u retained components/widgets)",
                         k_comp_docs[di], bench_comps);
                add_drift(k_comp_docs[di], 0, "LIVE_COUNT_DRIFT", msg);
            }
        }
    }

    if (live_icons > 0u) {
        for (size_t di = 0u; di < sizeof(k_icon_docs) / sizeof(k_icon_docs[0]); di++) {
            char fpath[512];
            snprintf(fpath, sizeof(fpath), "%s/%s", root, k_icon_docs[di]);
            FILE *fp = fopen(fpath, "r");
            if (!fp) continue;
            char line[8192];
            int lno = 0;
            while (fgets(line, (int)sizeof(line), fp)) {
                lno++;
                if (is_historical_doc_line(line)) continue;
                if (find_substr_ci(line, "icon") == NULL) continue;
                for (const char *p = line; *p; p++) {
                    if (!isdigit((unsigned char)*p) || (p > line && (isalnum((unsigned char)p[-1]) || p[-1] == '~'))) {
                        continue;
                    }
                    char *endp = NULL;
                    unsigned long val = strtoul(p, &endp, 10);
                    if (!endp || endp == p) continue;
                    const char *q = endp;
                    while (*q == ' ' || *q == '\t') q++;
                    if (strncasecmp_ascii(q, "built-in", 8u) == 0 && val >= 16ul && val <= 512ul) {
                        if ((uint32_t)val != live_icons) {
                            char msg[256];
                            snprintf(msg, sizeof(msg),
                                     "Stale built-in icon count %lu in %s (expected live ig_types.h count %u)",
                                     val, k_icon_docs[di], live_icons);
                            add_drift(k_icon_docs[di], lno, "LIVE_COUNT_DRIFT", msg);
                        }
                    }
                    p = endp - 1;
                }
            }
            fclose(fp);
        }
    }
}

static void check_live_metrics_and_docs(const char *root, uint32_t schema_comp_count, uint32_t schema_tsv_rows) {
    /* 1. Scan all flagship_site headers (except generated data headers) + tools/igni.c + tools/igni_schema.c */
    static const char *const k_stale_code_claims[] = {
        "41,776",
        "~41.8k",
        "304 KB native Linux",
        "10 C11 CLIs",
        "10 compiled command-line tools",
        "readable in an afternoon",
        "read and audit in an afternoon",
        "\"Layout passes: 0\"",
        "2.72 us",
        "35.5 ns",
        "0.035 us",
        "80.0 us",
        "69 KB",
        "756x Overflow",
        "Overview (38)",
        "38 retained",
        "38 Retained",
        "All 38 components",
        "Filter all 38",
        "Filter 38",
        "COMPONENTS (38)",
        "Component Wiki (38)",
        "32 resolution-independent",
        "38 widgets"
    };
    const size_t n_code_claims = sizeof(k_stale_code_claims) / sizeof(k_stale_code_claims[0]);

    char site_dir[512];
    snprintf(site_dir, sizeof(site_dir), "%s/examples/flagship_site", root);
    DIR *sd = opendir(site_dir);
    if (sd) {
        struct dirent *ent;
        while ((ent = readdir(sd)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
            if (strcmp(ent->d_name, "site_benchmarks_data.h") == 0 ||
                strcmp(ent->d_name, "site_api_data.h") == 0) continue;
            char fpath[768];
            snprintf(fpath, sizeof(fpath), "%.450s/%.200s", site_dir, ent->d_name);
            scan_file_for_stale_claims(fpath, k_stale_code_claims, n_code_claims);
        }
        closedir(sd);
    }

    static const char *const k_tool_files[] = {
        "tools/igni.c",
        "tools/igni_schema.c",
        "tools/igni_init_templates.h"
    };
    for (size_t i = 0u; i < sizeof(k_tool_files) / sizeof(k_tool_files[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_tool_files[i]);
        scan_file_for_stale_claims(fpath, k_stale_code_claims, n_code_claims);
    }

    /* 2. Parse live IG_BENCH_* macros from site_benchmarks_data.h & cross-check source of truth */
    char bench_path[512];
    snprintf(bench_path, sizeof(bench_path), "%s/examples/flagship_site/site_benchmarks_data.h", root);
    char *bench_txt = read_file_text(bench_path);
    if (!bench_txt) {
        add_drift(bench_path, 0, "BENCH_DATA_MISSING", "Missing site_benchmarks_data.h (run `make update-benchmarks`)");
        return;
    }

    char musl_str[32] = "";
    uint32_t bench_comps = 0u, bench_icons = 0u, bench_skills = 0u, bench_api_syms = 0u, bench_tools = 0u;
    uint32_t bench_doc_chapters = 0u;
    (void)doc_parse_define_str(bench_txt, "IG_BENCH_IGNI_MUSL_STR", musl_str, sizeof(musl_str));
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_COMPONENT_COUNT", &bench_comps);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_ICON_COUNT", &bench_icons);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_SKILL_COUNT", &bench_skills);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_API_SYM_COUNT", &bench_api_syms);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_DOC_CHAPTER_COUNT", &bench_doc_chapters);
    (void)doc_parse_define_u32(bench_txt, "IG_BENCH_TOOL_COUNT", &bench_tools);
    free(bench_txt);

    {
        #define IG_DOC_CNT_CLI_(name, usage, cli_sum, site_sum) 1u +
        const uint32_t live_cli_cmds = IG_CLI_COMMANDS(IG_DOC_CNT_CLI_) 0u;
        #undef IG_DOC_CNT_CLI_
        if (bench_tools > 0u && bench_tools != live_cli_cmds) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "IG_BENCH_TOOL_COUNT (%u) != tools/igni_cli_catalog.h command count (%u)",
                     bench_tools, live_cli_cmds);
            add_drift(bench_path, 0, "METRIC_DRIFT", msg);
        }
    }

    /* Verify SITE_COMP_CATALOG_MAX == bench_comps == schema_comp_count */
    {
        char meta_path[512];
        snprintf(meta_path, sizeof(meta_path), "%s/examples/flagship_site/site_nav_meta.h", root);
        char *st_txt = read_file_text(meta_path);
        const char *used_path = meta_path;
        char state_path[512];
        if (!st_txt) {
            snprintf(state_path, sizeof(state_path), "%s/examples/flagship_site/site_state.h", root);
            st_txt = read_file_text(state_path);
            used_path = state_path;
        }
        if (st_txt) {
            uint32_t cat_max = 0u;
            if (doc_parse_define_u32(st_txt, "SITE_COMP_CATALOG_MAX", &cat_max)) {
                if (bench_comps > 0u && cat_max != bench_comps) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "SITE_COMP_CATALOG_MAX (%u) != IG_BENCH_COMPONENT_COUNT (%u)",
                             cat_max, bench_comps);
                    add_drift(used_path, 0, "METRIC_DRIFT", msg);
                }
                if (schema_comp_count > 0u && schema_comp_count != cat_max) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "igni schema component_count (%u) != SITE_COMP_CATALOG_MAX (%u)",
                             schema_comp_count, cat_max);
                    add_drift(used_path, 0, "METRIC_DRIFT", msg);
                }
                if (schema_tsv_rows > 0u && schema_tsv_rows != cat_max) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "igni schema catalog TSV rows (%u) != SITE_COMP_CATALOG_MAX (%u)",
                             schema_tsv_rows, cat_max);
                    add_drift("tools/igni_init_templates.h", 0, "METRIC_DRIFT", msg);
                }
            }
            uint32_t live_docs = 0u;
            if (doc_parse_define_u32(st_txt, "SITE_DOC_COUNT", &live_docs) &&
                bench_doc_chapters != live_docs) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "IG_BENCH_DOC_CHAPTER_COUNT (%u) != SITE_DOC_COUNT (%u) — run `make update-benchmarks`",
                         bench_doc_chapters, live_docs);
                add_drift(bench_path, 0, "METRIC_DRIFT", msg);
            }
            free(st_txt);
        }
    }

    /* Verify live icon count, skill count, and API symbol count match site_benchmarks_data.h */
    uint32_t live_icons  = doc_count_icons(root);
    uint32_t live_skills = doc_count_skills(root);
    if (live_icons > 0u && bench_icons != live_icons) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "IG_BENCH_ICON_COUNT (%u) != ig_types.h built-in icon count (%u) — run `make update-benchmarks`",
                 bench_icons, live_icons);
        add_drift(bench_path, 0, "METRIC_DRIFT", msg);
    }
    if (live_skills > 0u && bench_skills != live_skills) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "IG_BENCH_SKILL_COUNT (%u) != skills SKILL.md count (%u) — run `make update-benchmarks`",
                 bench_skills, live_skills);
        add_drift(bench_path, 0, "METRIC_DRIFT", msg);
    }
    {
        char api_path[512];
        snprintf(api_path, sizeof(api_path), "%s/examples/flagship_site/site_api_data.h", root);
        char *api_txt = read_file_text(api_path);
        if (api_txt) {
            uint32_t live_syms = 0u;
            if (doc_parse_define_u32(api_txt, "SITE_API_SYM_COUNT", &live_syms) &&
                bench_api_syms != live_syms) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "IG_BENCH_API_SYM_COUNT (%u) != SITE_API_SYM_COUNT (%u) — run `make update-benchmarks`",
                         bench_api_syms, live_syms);
                add_drift(bench_path, 0, "METRIC_DRIFT", msg);
            }
            free(api_txt);
        }
    }

    /* 3. Verify README.md, DESIGN-SYSTEM.md, and skills/ match live IG_BENCH_IGNI_MUSL_STR and have no stale numbers */
    if (musl_str[0]) {
        static const char *const k_musl_size_docs[] = {
            "README.md",
            "DESIGN-SYSTEM.md",
            "skills/igni-testing/SKILL.md"
        };
        for (size_t i = 0u; i < sizeof(k_musl_size_docs) / sizeof(k_musl_size_docs[0]); i++) {
            char fpath[512];
            snprintf(fpath, sizeof(fpath), "%s/%s", root, k_musl_size_docs[i]);
            char *txt = read_file_text(fpath);
            if (!txt) continue;
            if (strstr(txt, musl_str) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "%s does not match live IG_BENCH_IGNI_MUSL_STR ('%s')",
                         k_musl_size_docs[i], musl_str);
                add_drift(k_musl_size_docs[i], 0, "METRIC_DRIFT", msg);
            }
            free(txt);
        }
    }

    static const char *const k_stale_doc_metrics[] = {
        "278 KB",
        "410 KB",
        "348 KB",
        "206 KB",
        "11.9 ms",
        "2.4 ms",
        "4.45",
        "32 built-in",
        "229 auto-generated",
        "38 -> 48+",
        "38 \xE2\x86\x92 48+"
    };
    const size_t n_doc_stale = sizeof(k_stale_doc_metrics) / sizeof(k_stale_doc_metrics[0]);
    static const char *const k_metric_docs[] = {
        "README.md",
        "DESIGN-SYSTEM.md",
        "ROADMAP.md",
        "skills/igni-craft/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-backends/SKILL.md"
    };
    for (size_t i = 0u; i < sizeof(k_metric_docs) / sizeof(k_metric_docs[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_metric_docs[i]);
        scan_file_for_stale_claims(fpath, k_stale_doc_metrics, n_doc_stale);
    }

    static const char *const k_stale_v3_counts[] = {
        "42 retained",
        "42 Retained",
        "11 commands",
        " 11 CLI"
    };
    static const char *const k_v4_count_docs[] = {
        "AGENTS.md",
        "README.md",
        "DESIGN-SYSTEM.md",
        "skills/igni-craft/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-backends/SKILL.md"
    };
    for (size_t i = 0u; i < sizeof(k_v4_count_docs) / sizeof(k_v4_count_docs[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_v4_count_docs[i]);
        scan_file_for_stale_claims(fpath, k_stale_v3_counts,
                                   sizeof(k_stale_v3_counts) / sizeof(k_stale_v3_counts[0]));
    }

    check_live_doc_counts(root, bench_comps, live_icons);
}

static void scan_file_for_stale_brand(const char *fpath) {
    FILE *fp = fopen(fpath, "r");
    if (!fp) return;
    static const char *const k_stale_brand[] = {
        "Ignite UI",
        "ignite-ui.dev",
        "libigniteui",
        "IUI_"
    };
    char line[4096];
    int lno = 0;
    while (fgets(line, (int)sizeof(line), fp)) {
        lno++;
        if (strstr(line, "legacy-clay-v0.3.0") != NULL) continue;
        for (size_t i = 0u; i < sizeof(k_stale_brand) / sizeof(k_stale_brand[0]); i++) {
            if (strstr(line, k_stale_brand[i]) != NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Stale pre-rebrand token '%s' found (use Igni / igni.stonebreak.dev / libigni / IG_)",
                         k_stale_brand[i]);
                add_drift(fpath, lno, "STALE_BRAND_REF", msg);
            }
        }
    }
    fclose(fp);
}

static void scan_dir_for_stale_brand(const char *dir_path, const char *skip_basename) {
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        if (skip_basename && strcmp(ent->d_name, skip_basename) == 0) continue;
        char full[768];
        snprintf(full, sizeof(full), "%.460s/%.200s", dir_path, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            scan_dir_for_stale_brand(full, skip_basename);
        } else if (S_ISREG(st.st_mode)) {
            size_t nl = strlen(ent->d_name);
            if ((nl > 2u && (strcmp(ent->d_name + nl - 2u, ".h") == 0 ||
                             strcmp(ent->d_name + nl - 2u, ".c") == 0)) ||
                (nl > 3u && strcmp(ent->d_name + nl - 3u, ".md") == 0)) {
                scan_file_for_stale_brand(full);
            }
        }
    }
    closedir(d);
}

static bool str_has_word_ci(const char *hay, size_t hay_len, const char *needle, size_t nlen) {
    if (!hay || !needle || nlen == 0u || nlen > hay_len) return false;
    for (size_t i = 0u; i + nlen <= hay_len; i++) {
        size_t j = 0u;
        while (j < nlen && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == nlen) {
            bool lb = (i == 0u) || !is_ident_c(hay[i - 1u]);
            bool rb = (i + nlen == hay_len) || !is_ident_c(hay[i + nlen]);
            if (lb && rb) return true;
        }
    }
    return false;
}

static bool comp_data_has_macro(const char *comp_txt, const char *macro) {
    if (!comp_txt || !macro || strncmp(macro, "IG_", 3u) != 0) return false;
    size_t clen = strlen(comp_txt);
    size_t mlen = strlen(macro);
    if (str_has_word_ci(comp_txt, clen, macro, mlen)) return true;

    const char *short_name = macro + 3;
    size_t slen = strlen(short_name);
    if (str_has_word_ci(comp_txt, clen, short_name, slen)) return true;

    char spaced[64];
    char collapsed[64];
    if (slen < sizeof(spaced)) {
        size_t ci = 0u;
        for (size_t i = 0u; i < slen; i++) {
            spaced[i] = (short_name[i] == '_') ? ' ' : short_name[i];
            if (short_name[i] != '_') collapsed[ci++] = short_name[i];
        }
        spaced[slen] = '\0';
        collapsed[ci] = '\0';
        if (str_has_word_ci(comp_txt, clen, spaced, slen)) return true;
        if (ci > 0u && str_has_word_ci(comp_txt, clen, collapsed, ci)) return true;
    }

    /* Multi-word match on a single line (e.g. IG_DND_LIST -> "Tree & DnD List") */
    const char *parts[8];
    size_t plens[8];
    size_t nparts = 0u;
    const char *q = short_name;
    while (*q && nparts < 8u) {
        const char *us = strchr(q, '_');
        size_t len = us ? (size_t)(us - q) : strlen(q);
        if (len > 0u) {
            parts[nparts] = q;
            plens[nparts] = len;
            nparts++;
        }
        if (!us) break;
        q = us + 1;
    }
    if (nparts < 2u) return false;

    const char *line = comp_txt;
    while (line && *line) {
        const char *nl = strchr(line, '\n');
        size_t llen = nl ? (size_t)(nl - line) : strlen(line);
        bool all_ok = true;
        for (size_t pi = 0u; pi < nparts; pi++) {
            if (!str_has_word_ci(line, llen, parts[pi], plens[pi])) {
                all_ok = false;
                break;
            }
        }
        if (all_ok) return true;
        if (!nl) break;
        line = nl + 1;
    }
    return false;
}

static bool is_non_widget_ig_macro(const char *macro) {
    static const char *const k_skip[] = {
        "IG_MOUNT", "IG_INTO", "IG_SHOW", "IG_REACTIVE_SLOT",
        "IG_SWITCH", "IG_MATCH", "IG_MATCH_DEFAULT",
        "IG_FOR", "IG_FOR_SLICE", "IG_SLICE_AT",
        "IG_CONTEXT_KEY", "IG_PP_CAT", "IG_BATCH", "IG_UNTRACK",
        "IG_GROW_CONST", "IG_FROM_BP", "IG_UNTIL_BP", "IG_BELOW_BP",
        "IG_VER_STR"
    };
    for (size_t i = 0u; i < sizeof(k_skip) / sizeof(k_skip[0]); i++) {
        if (strcmp(macro, k_skip[i]) == 0) return true;
    }
    return false;
}

static bool is_base_builder_ig_macro(const char *macro) {
    static const char *const k_base[] = {
        "IG_BOX", "IG_ROW", "IG_COL", "IG_GRID", "IG_CARD",
        "IG_TEXT", "IG_TEXT_BIND", "IG_TEXT_SIG", "IG_ICON", "IG_SPACER"
    };
    for (size_t i = 0u; i < sizeof(k_base) / sizeof(k_base[0]); i++) {
        if (strcmp(macro, k_base[i]) == 0) return true;
    }
    return false;
}

static void check_component_registry_drift(const char *root, const char *live_schema_txt) {
    char p_short[512], p_schema[512], p_skill[512], p_comp[512], core_dir[512];
    snprintf(p_short,  sizeof(p_short),  "%s/include/igni/short.h", root);
    snprintf(p_schema, sizeof(p_schema), "%s/tools/igni_init_templates.h", root);
    snprintf(p_skill,  sizeof(p_skill),  "%s/skills/igni-components/SKILL.md", root);
    snprintf(p_comp,   sizeof(p_comp),   "%s/examples/flagship_site/site_components_data.h", root);
    snprintf(core_dir, sizeof(core_dir), "%s/include/igni/core", root);

    char *short_txt  = read_file_text(p_short);
    char *schema_txt = read_file_text(p_schema);
    char *skill_txt  = read_file_text(p_skill);
    char *comp_txt   = read_file_text(p_comp);

    DIR *cd = opendir(core_dir);
    if (!cd) {
        add_drift("include/igni/core", 0, "MISSING_CORE_DIR", "Cannot open include/igni/core");
    } else {
        struct dirent *ent;
        while ((ent = readdir(cd)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
            char rel_hdr[256], hpath[768];
            snprintf(rel_hdr, sizeof(rel_hdr), "include/igni/core/%.200s", ent->d_name);
            snprintf(hpath, sizeof(hpath), "%.460s/%.200s", core_dir, ent->d_name);
            FILE *fp = fopen(hpath, "r");
            if (!fp) continue;

            char line[1024];
            int lno = 0;
            while (fgets(line, (int)sizeof(line), fp)) {
                lno++;
                const char *p = line;
                while (*p == ' ' || *p == '\t') p++;
                if (strncmp(p, "#define", 7u) != 0) continue;
                p += 7;
                if (*p != ' ' && *p != '\t') continue;
                while (*p == ' ' || *p == '\t') p++;
                if (strncmp(p, "IG_", 3u) != 0) continue;
                const char *start = p;
                while (*p && (isupper((unsigned char)*p) || isdigit((unsigned char)*p) || *p == '_')) p++;
                if (*p != '(') continue;
                size_t mlen = (size_t)(p - start);
                if (mlen <= 3u || mlen >= 64u) continue;
                if (start[mlen - 1u] == '_') continue;
                if (mlen >= 6u && memcmp(start + mlen - 3u, "_IN", 3u) == 0) continue;

                char macro[64];
                memcpy(macro, start, mlen);
                macro[mlen] = '\0';

                if (is_non_widget_ig_macro(macro)) continue;

                if (short_txt && !line_has_symbol(short_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from include/igni/short.h",
                             macro, rel_hdr, lno);
                    add_drift("include/igni/short.h", 0, "COMPONENT_CATALOG_DRIFT", msg);
                }

                if (is_base_builder_ig_macro(macro)) {
                    /* Leaf helpers IG_TEXT_SIG, IG_ICON, IG_SPACER are short.h aliases; container/text builders must be in schema + skill */
                    if (strcmp(macro, "IG_TEXT_SIG") != 0 &&
                        strcmp(macro, "IG_ICON") != 0 &&
                        strcmp(macro, "IG_SPACER") != 0) {
                        if (schema_txt && !line_has_symbol(schema_txt, macro)) {
                            char msg[512];
                            snprintf(msg, sizeof(msg), "Core builder '%s' from %s:%d missing from tools/igni_init_templates.h (igni schema)",
                                     macro, rel_hdr, lno);
                            add_drift("tools/igni_init_templates.h", 0, "COMPONENT_CATALOG_DRIFT", msg);
                        }
                        if (skill_txt && !line_has_symbol(skill_txt, macro)) {
                            char msg[512];
                            snprintf(msg, sizeof(msg), "Core builder '%s' from %s:%d missing from skills/igni-components/SKILL.md",
                                     macro, rel_hdr, lno);
                            add_drift("skills/igni-components/SKILL.md", 0, "COMPONENT_CATALOG_DRIFT", msg);
                        }
                    }
                    continue;
                }

                if (schema_txt && !line_has_symbol(schema_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from tools/igni_init_templates.h (igni schema)",
                             macro, rel_hdr, lno);
                    add_drift("tools/igni_init_templates.h", 0, "COMPONENT_CATALOG_DRIFT", msg);
                } else if (live_schema_txt && !line_has_symbol(live_schema_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from compiled `igni schema` output (rebuild bin/igni)",
                             macro, rel_hdr, lno);
                    add_drift("igni schema", 0, "COMPONENT_CATALOG_DRIFT", msg);
                }
                if (skill_txt && !line_has_symbol(skill_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from skills/igni-components/SKILL.md",
                             macro, rel_hdr, lno);
                    add_drift("skills/igni-components/SKILL.md", 0, "COMPONENT_CATALOG_DRIFT", msg);
                }
                if (comp_txt && !comp_data_has_macro(comp_txt, macro)) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Component macro '%s' from %s:%d missing from examples/flagship_site/site_components_data.h",
                             macro, rel_hdr, lno);
                    add_drift("examples/flagship_site/site_components_data.h", 0, "COMPONENT_CATALOG_DRIFT", msg);
                }
            }
            fclose(fp);
        }
        closedir(cd);
    }

    free(short_txt);
    free(schema_txt);
    free(skill_txt);
    free(comp_txt);
}

static void check_rebrand_drift(const char *root) {
    char p[512];
    snprintf(p, sizeof(p), "%s/include/igni", root);
    scan_dir_for_stale_brand(p, NULL);
    snprintf(p, sizeof(p), "%s/examples/flagship_site", root);
    scan_dir_for_stale_brand(p, NULL);
    snprintf(p, sizeof(p), "%s/tools", root);
    scan_dir_for_stale_brand(p, "igni_doctor.c");
    snprintf(p, sizeof(p), "%s/skills", root);
    scan_dir_for_stale_brand(p, NULL);

    /* Verify opt-in short-names header exists and exposes core declarative aliases */
    snprintf(p, sizeof(p), "%s/include/igni/short.h", root);
    char *sh = read_file_text(p);
    if (!sh) {
        add_drift("include/igni/short.h", 0, "MISSING_FILE", "Missing opt-in short-names header include/igni/short.h");
    } else {
        if (!strstr(sh, "IG_MOUNT") || !strstr(sh, "IG_BOX") || !strstr(sh, "IG_BUTTON")) {
            add_drift("include/igni/short.h", 0, "HEADER_DRIFT", "include/igni/short.h missing core IG_* short aliases");
        }
        free(sh);
    }
}

static void check_file_contains_version(const char *root, const char *relpath, const char *needle) {
    char fpath[512];
    snprintf(fpath, sizeof(fpath), "%s/%s", root, relpath);
    char *txt = read_file_text(fpath);
    if (!txt) {
        add_drift(relpath, 0, "MISSING_FILE", "Expected release file does not exist");
        return;
    }
    if (strstr(txt, needle) == NULL) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s missing current release tag '%s'", relpath, needle);
        add_drift(relpath, 0, "VERSION_DRIFT", msg);
    }
    free(txt);
}

/* ==================== Pure-C11 WASM Binary Chunk Contract Checker ==================== */

typedef struct {
    char    mod[64];
    char    name[128];
    uint8_t kind; /* 0=func, 1=table, 2=memory, 3=global, 4=tag */
} wasm_sym_t;

typedef struct {
    wasm_sym_t *items;
    size_t      count;
    size_t      cap;
} wasm_sym_list_t;

static void wasm_sym_list_free(wasm_sym_list_t *l) {
    free(l->items);
    l->items = NULL;
    l->count = 0u;
    l->cap   = 0u;
}

static bool wasm_sym_list_push(wasm_sym_list_t *l, const char *mod, size_t mlen,
                               const char *name, size_t nlen, uint8_t kind) {
    if (l->count >= l->cap) {
        size_t ncap = l->cap ? l->cap * 2u : 128u;
        wasm_sym_t *ni = (wasm_sym_t *)realloc(l->items, ncap * sizeof(wasm_sym_t));
        if (!ni) return false;
        l->items = ni;
        l->cap   = ncap;
    }
    wasm_sym_t *s = &l->items[l->count++];
    size_t mc = (mlen < sizeof(s->mod) - 1u) ? mlen : (sizeof(s->mod) - 1u);
    if (mod && mc > 0u) memcpy(s->mod, mod, mc);
    s->mod[mc] = '\0';
    size_t nc = (nlen < sizeof(s->name) - 1u) ? nlen : (sizeof(s->name) - 1u);
    if (name && nc > 0u) memcpy(s->name, name, nc);
    s->name[nc] = '\0';
    s->kind = kind;
    return true;
}

static bool wasm_read_uleb(const uint8_t *buf, size_t len, size_t *pos, uint32_t *out) {
    uint32_t val = 0u;
    unsigned shift = 0u;
    while (*pos < len && shift < 35u) {
        uint8_t b = buf[(*pos)++];
        if (shift == 28u && (b & 0xF0u) != 0u) return false;
        val |= (uint32_t)(b & 0x7fu) << shift;
        if ((b & 0x80u) == 0u) {
            *out = val;
            return true;
        }
        shift += 7u;
    }
    return false;
}

static bool wasm_skip_limits(const uint8_t *buf, size_t len, size_t *pos) {
    if (*pos >= len) return false;
    uint8_t flags = buf[(*pos)++];
    uint32_t dummy = 0u;
    if (!wasm_read_uleb(buf, len, pos, &dummy)) return false;
    if ((flags & 0x01u) != 0u) {
        if (!wasm_read_uleb(buf, len, pos, &dummy)) return false;
    }
    return true;
}

static uint8_t *read_file_bytes(const char *path, size_t *out_len) {
    if (out_len) *out_len = 0u;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 32 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1u, (size_t)sz, fp);
    fclose(fp);
    if (out_len) *out_len = rd;
    return buf;
}

static bool wasm_parse_sections(const uint8_t *buf, size_t len,
                                wasm_sym_list_t *imports, wasm_sym_list_t *exports) {
    if (!buf || len < 8u) return false;
    if (buf[0] != 0x00u || buf[1] != 0x61u || buf[2] != 0x73u || buf[3] != 0x6du ||
        buf[4] != 0x01u || buf[5] != 0x00u || buf[6] != 0x00u || buf[7] != 0x00u) {
        return false;
    }
    size_t pos = 8u;
    while (pos < len) {
        uint8_t sec_id = buf[pos++];
        uint32_t sec_sz = 0u;
        if (!wasm_read_uleb(buf, len, &pos, &sec_sz)) return false;
        if (sec_sz > len - pos) return false;
        size_t sec_end = pos + (size_t)sec_sz;

        if (sec_id == 2u && imports) {
            uint32_t cnt = 0u;
            if (!wasm_read_uleb(buf, sec_end, &pos, &cnt)) return false;
            for (uint32_t i = 0u; i < cnt; i++) {
                uint32_t mlen = 0u, nlen = 0u;
                if (!wasm_read_uleb(buf, sec_end, &pos, &mlen) || mlen > sec_end - pos) return false;
                const char *mptr = (const char *)(buf + pos);
                pos += mlen;
                if (!wasm_read_uleb(buf, sec_end, &pos, &nlen) || nlen > sec_end - pos) return false;
                const char *nptr = (const char *)(buf + pos);
                pos += nlen;
                if (pos >= sec_end) return false;
                uint8_t kind = buf[pos++];
                if (kind == 0u) {
                    uint32_t tidx = 0u;
                    if (!wasm_read_uleb(buf, sec_end, &pos, &tidx)) return false;
                } else if (kind == 1u) {
                    if (pos >= sec_end) return false;
                    pos++; /* elem_type */
                    if (!wasm_skip_limits(buf, sec_end, &pos)) return false;
                } else if (kind == 2u) {
                    if (!wasm_skip_limits(buf, sec_end, &pos)) return false;
                } else if (kind == 3u) {
                    if (pos + 2u > sec_end) return false;
                    pos += 2u; /* val_type + mut */
                } else if (kind == 4u) {
                    uint32_t tidx = 0u;
                    if (pos >= sec_end) return false;
                    pos++; /* attr */
                    if (!wasm_read_uleb(buf, sec_end, &pos, &tidx)) return false;
                } else {
                    return false;
                }
                if (!wasm_sym_list_push(imports, mptr, mlen, nptr, nlen, kind)) return false;
            }
        } else if (sec_id == 7u && exports) {
            uint32_t cnt = 0u;
            if (!wasm_read_uleb(buf, sec_end, &pos, &cnt)) return false;
            for (uint32_t i = 0u; i < cnt; i++) {
                uint32_t nlen = 0u, idx = 0u;
                if (!wasm_read_uleb(buf, sec_end, &pos, &nlen) || nlen > sec_end - pos) return false;
                const char *nptr = (const char *)(buf + pos);
                pos += nlen;
                if (pos >= sec_end) return false;
                uint8_t kind = buf[pos++];
                if (!wasm_read_uleb(buf, sec_end, &pos, &idx)) return false;
                if (!wasm_sym_list_push(exports, "", 0u, nptr, nlen, kind)) return false;
            }
        }
        pos = sec_end;
    }
    return true;
}

static bool wasm_exports_has(const wasm_sym_list_t *exps, const char *name, int req_kind) {
    for (size_t i = 0u; i < exps->count; i++) {
        if (strcmp(exps->items[i].name, name) == 0 &&
            (req_kind < 0 || (int)exps->items[i].kind == req_kind)) {
            return true;
        }
    }
    return false;
}

static bool wasm_host_env_has_func(const char *name) {
    static const char *const k_host_funcs[] = {
        "floorf", "ceilf", "sqrtf", "fabsf", "fmaxf", "fminf", "roundf",
        "sinf", "cosf", "powf", "expf", "atan2f", "fmodf",
        "sin", "cos", "sqrt", "pow", "floor", "ceil", "round", "fabs", "exp", "log", "atan2",
        "ig_wasm_sinf", "ig_wasm_cosf", "ig_wasm_atan2f", "ig_wasm_expf", "ig_wasm_powf",
        "ig_wasm_js_now_ms"
    };
    for (size_t i = 0u; i < sizeof(k_host_funcs) / sizeof(k_host_funcs[0]); i++) {
        if (strcmp(name, k_host_funcs[i]) == 0) return true;
    }
    return false;
}

static void check_file_size_cap(const char *root, const char *rel, size_t max_bytes, const char *code) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", root, rel);
    struct stat st;
    if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) {
        if ((size_t)st.st_size > max_bytes) {
            char msg[512];
            snprintf(msg, sizeof(msg), "%s is %zu B (exceeds hard cap %zu B)",
                     rel, (size_t)st.st_size, max_bytes);
            add_drift(rel, 0, code, msg);
        }
    }
}

static void check_hello_wasm_leak_tripwire(const char *root) {
    char p[512];
    snprintf(p, sizeof(p), "%s/site/igni_hello.wasm", root);
    size_t len = 0u;
    uint8_t *bytes = read_file_bytes(p, &len);
    if (!bytes) return;

    wasm_sym_list_t imports = {0};
    wasm_sym_list_t exports = {0};
    if (wasm_parse_sections(bytes, len, &imports, &exports)) {
        /* Minimal apps like hello_app must strip opt-in libigni_wasm_os.a plumbing cleanly (0 B overhead). */
        static const char *const k_banned_hello_imports[] = {
            "ig_wasm_js_file_open",
            "ig_wasm_js_file_save",
            "ig_wasm_js_notify",
            "ig_wasm_js_prefs_load",
            "ig_wasm_js_prefs_save",
            "ig_wasm_js_wall_clock_ms",
            "ig_wasm_js_image_load_url",
            "ig_wasm_js_image_load_mem"
        };
        static const char *const k_banned_hello_exports[] = {
            "ig_wasm_os_alloc",
            "ig_wasm_on_file_dialog",
            "ig_wasm_file_drop"
        };
        for (size_t i = 0u; i < imports.count; i++) {
            for (size_t b = 0u; b < sizeof(k_banned_hello_imports) / sizeof(k_banned_hello_imports[0]); b++) {
                if (strcmp(imports.items[i].name, k_banned_hello_imports[b]) == 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "site/igni_hello.wasm unexpectedly imports opt-in OS/media symbol '%s' "
                             "(check libigni_wasm_os.a stripping)",
                             imports.items[i].name);
                    add_drift("site/igni_hello.wasm", 0, "WASM_HELLO_OPT_IN_LEAK", msg);
                }
            }
        }
        for (size_t i = 0u; i < exports.count; i++) {
            for (size_t b = 0u; b < sizeof(k_banned_hello_exports) / sizeof(k_banned_hello_exports[0]); b++) {
                if (strcmp(exports.items[i].name, k_banned_hello_exports[b]) == 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "site/igni_hello.wasm unexpectedly exports opt-in OS symbol '%s' "
                             "(check libigni_wasm_os.a stripping)",
                             exports.items[i].name);
                    add_drift("site/igni_hello.wasm", 0, "WASM_HELLO_OPT_IN_LEAK", msg);
                }
            }
        }
    }
    wasm_sym_list_free(&imports);
    wasm_sym_list_free(&exports);
    free(bytes);
}

static void check_wasm_chunk_contract(const char *root, bool explicit_mode) {
    /* 1. Enforce WASM & native release footprint budgets when artifacts are built */
    check_file_size_cap(root, "build/igni_core.wasm", 81920u, "WASM_SIZE_CAP");
    check_file_size_cap(root, "site/igni_hello.wasm", 238u * 1024u, "WASM_SIZE_CAP");
    check_hello_wasm_leak_tripwire(root);
    if (!explicit_mode) {
#if defined(__aarch64__) || defined(__arm64__)
        const size_t k_elf_page_pad = 196608u; /* 64 KB arm64 ELF segment alignment */
#else
        const size_t k_elf_page_pad = 0u;
#endif
        check_file_size_cap(root, "bin/release/igni-hello",  364u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-sysmon", 380u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-notes",  396u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-site",   1568u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/musl/igni",           655360u + k_elf_page_pad,       "BINARY_SIZE_CAP");
    }

    char site_wasm_p[512];
    snprintf(site_wasm_p, sizeof(site_wasm_p), "%s/site/igni_site.wasm", root);
    char chunks_dir_p[512];
    snprintf(chunks_dir_p, sizeof(chunks_dir_p), "%s/site/chunks", root);

    size_t site_len = 0u;
    uint8_t *site_bytes = read_file_bytes(site_wasm_p, &site_len);
    if (!site_bytes) {
        if (explicit_mode) {
            add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                      "Missing site/igni_site.wasm (run `./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm`)");
        }
        return;
    }

    /* 2. Initial Home shell raw byte cap (<= 588 KB = 602,112 B; includes Black Hole + Browser Compat + Ctrl+F Find + v0.5.0 M1+M2 core icons/sliders/buttons/dual-image/sticky/FLIP) */
    const size_t k_site_cap = 588u * 1024u;
    if (site_len > k_site_cap) {
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "site/igni_site.wasm initial Home shell is %zu B (exceeds cap %zu B)",
                 site_len, k_site_cap);
        add_drift("site/igni_site.wasm", 0, "WASM_SIZE_CAP", msg);
    }

    wasm_sym_list_t main_exports = {0};
    if (!wasm_parse_sections(site_bytes, site_len, NULL, &main_exports)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "Failed to parse WebAssembly binary header/sections in site/igni_site.wasm");
        free(site_bytes);
        wasm_sym_list_free(&main_exports);
        return;
    }
    free(site_bytes);

    /* Main module must export shared-memory chunk ABI anchors */
    if (!wasm_exports_has(&main_exports, "memory", 2)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required memory export 'memory'");
    }
    if (!wasm_exports_has(&main_exports, "__indirect_function_table", 1)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required table export '__indirect_function_table'");
    }
    if (!wasm_exports_has(&main_exports, "__stack_pointer", 3)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required global export '__stack_pointer'");
    }
    if (!wasm_exports_has(&main_exports, "malloc", 0)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required function export 'malloc'");
    }

    /* 3. Inspect every site/chunks/igni_site_*.wasm side module */
    DIR *cd = opendir(chunks_dir_p);
    if (!cd) {
        if (explicit_mode) {
            add_drift("site/chunks", 0, "WASM_CHUNK_IMPORT_DRIFT",
                      "Missing site/chunks directory (run `./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm`)");
        }
        wasm_sym_list_free(&main_exports);
        return;
    }

    int chunk_count = 0;
    const size_t k_chunk_cap = 240u * 1024u; /* 240 KB raw ceiling per lazy route chunk (plain text tables for optimal Brotli wire size) */
    struct dirent *ent;
    while ((ent = readdir(cd)) != NULL) {
        size_t nl = strlen(ent->d_name);
        if (nl < 16u || strncmp(ent->d_name, "igni_site_", 10u) != 0 ||
            strcmp(ent->d_name + nl - 5u, ".wasm") != 0) {
            continue;
        }
        chunk_count++;
        char rel[256];
        snprintf(rel, sizeof(rel), "site/chunks/%.200s", ent->d_name);
        char full[768];
        snprintf(full, sizeof(full), "%.450s/%.200s", chunks_dir_p, ent->d_name);

        size_t clen = 0u;
        uint8_t *cbytes = read_file_bytes(full, &clen);
        if (!cbytes) {
            add_drift(rel, 0, "WASM_CHUNK_IMPORT_DRIFT", "Unable to read WASM chunk file");
            continue;
        }

        if (clen > k_chunk_cap) {
            char msg[512];
            snprintf(msg, sizeof(msg),
                     "%.140s is %zu B (exceeds per-chunk cap %zu B)", rel, clen, k_chunk_cap);
            add_drift(rel, 0, "WASM_SIZE_CAP", msg);
        }

        wasm_sym_list_t c_imports = {0};
        wasm_sym_list_t c_exports = {0};
        if (!wasm_parse_sections(cbytes, clen, &c_imports, &c_exports)) {
            add_drift(rel, 0, "WASM_CHUNK_IMPORT_DRIFT",
                      "Failed to parse WebAssembly binary header/sections in route chunk");
            free(cbytes);
            wasm_sym_list_free(&c_imports);
            wasm_sym_list_free(&c_exports);
            continue;
        }
        free(cbytes);

        /* Verify 0 unresolved imports against site/igni_site.wasm exports + site/igni_host.js env */
        for (size_t i = 0u; i < c_imports.count; i++) {
            const wasm_sym_t *imp = &c_imports.items[i];
            bool ok = false;
            if (strcmp(imp->mod, "env") == 0) {
                if (imp->kind == 2u && strcmp(imp->name, "memory") == 0) {
                    ok = wasm_exports_has(&main_exports, "memory", 2);
                } else if (imp->kind == 1u && strcmp(imp->name, "__indirect_function_table") == 0) {
                    ok = wasm_exports_has(&main_exports, "__indirect_function_table", 1);
                } else if (imp->kind == 3u &&
                           (strcmp(imp->name, "__memory_base") == 0 ||
                            strcmp(imp->name, "__table_base") == 0)) {
                    ok = true;
                } else if (imp->kind == 3u && strcmp(imp->name, "__stack_pointer") == 0) {
                    ok = wasm_exports_has(&main_exports, "__stack_pointer", 3);
                } else if (imp->kind == 0u) {
                    ok = wasm_exports_has(&main_exports, imp->name, 0) ||
                         wasm_host_env_has_func(imp->name);
                }
            } else if (strcmp(imp->mod, "GOT.func") == 0) {
                ok = wasm_exports_has(&main_exports, imp->name, 0) ||
                     wasm_host_env_has_func(imp->name);
            } else if (strcmp(imp->mod, "GOT.mem") == 0) {
                ok = wasm_exports_has(&main_exports, imp->name, 3);
            }
            if (!ok) {
                char msg[512];
                snprintf(msg, sizeof(msg),
                         "Unresolved chunk import '%s.%s' (kind=%u) not provided by site/igni_site.wasm or igni_host.js",
                         imp->mod, imp->name, (unsigned)imp->kind);
                add_drift(rel, 0, "WASM_CHUNK_IMPORT_DRIFT", msg);
            }
        }

        /* Verify 0 core library duplication inside side chunks */
        static const char *const k_banned_core_exports[] = {
            "ig_ctx_create", "ig_ctx_destroy", "ig_layout_solve", "ig_render_plan_compile",
            "ig_node_create", "ig_sig_i32", "ig_scope_create", "ig_audit_window",
            "ig_router", "malloc", "free", "calloc", "realloc", "snprintf"
        };
        for (size_t i = 0u; i < c_exports.count; i++) {
            const char *en = c_exports.items[i].name;
            bool dup = false;
            if (strncmp(en, "ig_", 3u) == 0 && strncmp(en, "ig_chunk_", 9u) != 0) {
                dup = true;
            }
            for (size_t b = 0u; !dup && b < sizeof(k_banned_core_exports) / sizeof(k_banned_core_exports[0]); b++) {
                if (strcmp(en, k_banned_core_exports[b]) == 0) dup = true;
            }
            if (dup) {
                char msg[512];
                snprintf(msg, sizeof(msg),
                         "Chunk exports duplicated core/libc symbol '%s' (must import from main site/igni_site.wasm)",
                         en);
                add_drift(rel, 0, "WASM_CHUNK_CORE_DUP", msg);
            }
        }

        wasm_sym_list_free(&c_imports);
        wasm_sym_list_free(&c_exports);
    }
    closedir(cd);

    if (explicit_mode && chunk_count == 0) {
        add_drift("site/chunks", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "No site/chunks/igni_site_*.wasm modules found");
    }

    wasm_sym_list_free(&main_exports);
}

#include "igni_doctor_docs.h"
#include "igni_doctor_ubo.h"

static void run_drift_checks(const char *root) {
    char *core_hdrs = concat_core_headers(root);

    static const char *const k_docs[] = {
        "skills/igni-craft/SKILL.md",
        "skills/igni-testing/SKILL.md",
        "skills/igni-components/SKILL.md",
        "skills/igni-shaders/SKILL.md",
        "skills/igni-backends/SKILL.md",
        "DESIGN-SYSTEM.md",
        "BACKEND-GUIDE.md"
    };
    for (size_t i = 0u; i < sizeof(k_docs) / sizeof(k_docs[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_docs[i]);
        scan_file_for_retired_clay(fpath, false);
    }

    /* Verify release-facing surfaces match IGNI_VERSION_TAG */
    check_file_contains_version(root, "README.md", IGNI_VERSION_TAG);
    check_file_contains_version(root, "ROADMAP.md", IGNI_VERSION_TAG);

    /* Verify key core APIs documented in skills/docs actually exist in core headers */
    static const char *const k_required_core_syms[] = {
        "IG_MOUNT", "IG_BOX", "IG_GRID", "IG_CARD", "IG_BUTTON", "IG_ICON_BUTTON",
        "IG_CODE_BLOCK", "IG_SHELL_CMD", "IG_SPLIT_PANE", "IG_VLIST", "IG_REACTIVE_SLOT",
        "ig_scope_alloc", "ig_tsig_i32", "ig_get", "ig_set", "ig_app_run",
        "ig_win_toasts", "ig_win_palette", "ig_win_inspector",
        "IG_TEXT_ELLIPSIS", "auto_gutter", "ig_syntax_register_lang",
        "ig_trace_set_enabled", "ig_trace_write_json", "ig_backend_vtable_t",
        "ig_render_plan_compile", "ig_audit_window",
        "ig_a11y_check_focus_obscured", "ig_theme_set_reduced_motion",
        "IG_AUDIT_NON_TEXT_CONTRAST", "IG_AUDIT_FOCUS_OBSCURED",
        "IG_SHADER_CANVAS", "ig_shader_register", "ig_on_frame",
        "IG_ROUTER", "ig_router_go"
    };
    if (core_hdrs) {
        for (size_t i = 0u; i < sizeof(k_required_core_syms) / sizeof(k_required_core_syms[0]); i++) {
            if (strstr(core_hdrs, k_required_core_syms[i]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Documented " IGNI_VERSION_TAG " core API '%s' missing from include/igni/core/*.h",
                         k_required_core_syms[i]);
                add_drift("include/igni/core", 0, "HEADER_DRIFT", msg);
            }
        }
    }

    /* Verify `igni schema` consistency against IGNI_VERSION & core headers */
    char igni_path[512];
    snprintf(igni_path, sizeof(igni_path), "%s/bin/igni", root);
    char *schema_txt = NULL;
    bool schema_from_src = false;
    if (access(igni_path, X_OK) != 0) {
        ssize_t n = readlink("/proc/self/exe", igni_path, sizeof(igni_path) - 1u);
        if (n > 0) igni_path[n] = '\0';
        else igni_path[0] = '\0';
    }
    if (igni_path[0] && access(igni_path, X_OK) == 0) {
        char *buf = (char *)malloc(262144u);
        if (buf) {
            char *argv[] = { igni_path, "schema", NULL };
            if (run_exec_capture(argv, buf, 262144u) == 0) schema_txt = buf;
            else free(buf);
        }
    }
    if (!schema_txt) {
        char src_p[512];
        snprintf(src_p, sizeof(src_p), "%s/tools/igni_schema.c", root);
        schema_txt = read_file_text(src_p);
        schema_from_src = true;
    }

    uint32_t schema_comp_count = 0u;
    uint32_t schema_tsv_rows = 0u;
    if (!schema_txt) {
        add_drift("tools/igni_schema.c", 0, "SCHEMA_MISSING", "Unable to inspect igni schema");
    } else {
        const char *cc_p = strstr(schema_txt, "\"component_count\"");
        if (cc_p) {
            const char *colon = strchr(cc_p, ':');
            if (colon) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (isdigit((unsigned char)*colon)) {
                    schema_comp_count = (uint32_t)strtoul(colon, NULL, 10);
                }
            }
        }
        if (!schema_from_src) {
            const char *ws_p = schema_txt;
            while ((ws_p = strstr(ws_p, "\"wiki_slug\"")) != NULL) {
                schema_tsv_rows++;
                ws_p += 11;
            }
        }
        bool has_ver = schema_from_src
            ? (strstr(schema_txt, "IGNI_VERSION") != NULL || strstr(schema_txt, IGNI_VERSION) != NULL)
            : (strstr(schema_txt, "\"version\": \"" IGNI_VERSION "\"") != NULL ||
               strstr(schema_txt, IGNI_VERSION) != NULL);
        if (!has_ver) {
            add_drift("igni schema", 0, "VERSION_DRIFT",
                      "igni schema version is not " IGNI_VERSION);
        }
        #define IG_DOC_CLI_NAME_(name, usage, cli_sum, site_sum) "igni " #name,
        static const char *const k_cli_cmds[] = {
            IG_CLI_COMMANDS(IG_DOC_CLI_NAME_)
        };
        #undef IG_DOC_CLI_NAME_
        const size_t k_cli_cmd_count = sizeof(k_cli_cmds) / sizeof(k_cli_cmds[0]);
        for (size_t i = 0u; i < k_cli_cmd_count; i++) {
            if (strstr(schema_txt, k_cli_cmds[i]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "igni schema missing CLI subcommand '%s' from tools/igni_cli_catalog.h",
                         k_cli_cmds[i]);
                add_drift("igni schema", 0, "SCHEMA_DRIFT", msg);
            }
        }
        static const char *const k_schema_must_have[] = {
            "ig_scope_alloc", "IG_REACTIVE_SLOT", "ig_app_run",
            "IG_CODE_BLOCK", "IG_SHELL_CMD", "IG_SPLIT_PANE", "IG_VLIST",
            "IG_SHADER_CANVAS", "ig_shader_register", "ig_on_frame",
            "IG_TEXT_ELLIPSIS", "ig_syntax_register_lang",
            "--trace-json",
            "NON_TEXT_CONTRAST", "FOCUS_OBSCURED", "--reduced-motion"
        };
        for (size_t i = 0u; i < sizeof(k_schema_must_have) / sizeof(k_schema_must_have[0]); i++) {
            if (strstr(schema_txt, k_schema_must_have[i]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "igni schema missing " IGNI_VERSION_TAG " item '%s'", k_schema_must_have[i]);
                add_drift("igni schema", 0, "SCHEMA_DRIFT", msg);
            }
        }
        /* Ensure the Home CLI showcase card generates subcommands directly from tools/igni_cli_catalog.h */
        char home_path[512];
        snprintf(home_path, sizeof(home_path), "%s/examples/flagship_site/site_view_home.h", root);
        char *home_txt = read_file_text(home_path);
        if (home_txt) {
            if (strstr(home_txt, "igni_cli_catalog.h") == NULL ||
                strstr(home_txt, "IG_CLI_COMMANDS(") == NULL) {
                add_drift("examples/flagship_site/site_view_home.h", 0, "HOME_CLI_DRIFT",
                          "Home CLI showcase must include tools/igni_cli_catalog.h and expand IG_CLI_COMMANDS(...)");
            }
            free(home_txt);
        }
    }

    /* Scan all flagship site views, tools, benchmarks header & docs for metric drift */
    check_live_metrics_and_docs(root, schema_comp_count, schema_tsv_rows);

    /* Verify auto-generated API docs (site_api_data.h) match core headers when bin/gen_api_docs is built */
    {
        char gen_path[512], api_hdr[512];
        snprintf(gen_path, sizeof(gen_path), "%s/bin/gen_api_docs", root);
        snprintf(api_hdr, sizeof(api_hdr), "%s/examples/flagship_site/site_api_data.h", root);
        if (access(api_hdr, R_OK) != 0) {
            add_drift(api_hdr, 0, "API_DOCS_MISSING", "Missing auto-generated site_api_data.h (run `make update-api-docs`)");
        } else if (access(gen_path, X_OK) == 0) {
            char *argv[] = { gen_path, "--root", (char *)root, "--out", api_hdr, "--check", NULL };
            char obuf[256] = "";
            if (run_exec_capture(argv, obuf, sizeof(obuf)) != 0) {
                add_drift(api_hdr, 0, "API_DOCS_DRIFT",
                          "site_api_data.h is out of date with core headers (run `make update-api-docs`)");
            }
        }
    }

    check_web_shell_hygiene(root);
    check_rebrand_drift(root);
    check_component_registry_drift(root, schema_from_src ? NULL : schema_txt);
    check_docs_and_api_drift(root);
    check_shader_ubo_drift(root);
    check_wasm_chunk_contract(root, false);

    free(schema_txt);
    free(core_hdrs);
}

int igni_cmd_doctor(int argc, char **argv) {
    g_check_count = 0;
    g_drift_count = 0;
    bool check_drift = false;
    bool check_wasm_chunks = false;
    bool skip_native_deps = false;
    bool json = false;
    const char *root = ".";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check-drift") == 0) {
            check_drift = true;
        } else if (strcmp(argv[i], "--check-wasm-chunks") == 0) {
            check_wasm_chunks = true;
        } else if (strcmp(argv[i], "--skip-native-deps") == 0 ||
                   strcmp(argv[i], "--ci-skip-gpu") == 0) {
            skip_native_deps = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni doctor [--check-drift] [--check-wasm-chunks] [--skip-native-deps|--ci-skip-gpu] [--json] [--root <dir>]\n");
            return 0;
        }
    }

    if (check_wasm_chunks && !check_drift) {
        check_wasm_chunk_contract(root, true);
        bool ok = (g_drift_count == 0);
        if (json) {
            printf("{\"ok\":%s,\"drift_count\":%d,\"drift\":[", ok ? "true" : "false", g_drift_count);
            for (int i = 0; i < g_drift_count; i++) {
                if (i > 0) putchar(',');
                printf("{\"file\":"); json_str(g_drift[i].file);
                printf(",\"line\":%d,\"kind\":", g_drift[i].line);
                json_str(g_drift[i].kind);
                printf(",\"detail\":"); json_str(g_drift[i].detail);
                putchar('}');
            }
            printf("]}\n");
        } else {
            printf("WASM Chunk Contract: %s (%d issue%s)\n",
                   ok ? "PASS" : "FAIL", g_drift_count, g_drift_count == 1 ? "" : "s");
            for (int i = 0; i < g_drift_count; i++) {
                printf("  %s [%s] %s\n", g_drift[i].file, g_drift[i].kind, g_drift[i].detail);
            }
        }
        return ok ? 0 : 1;
    }

    run_toolchain_checks(skip_native_deps);
    if (check_drift) run_drift_checks(root);

    bool req_ok = true;
    for (int i = 0; i < g_check_count; i++) {
        if (g_checks[i].required && !g_checks[i].ok) req_ok = false;
    }
    bool overall_ok = req_ok && (!check_drift || g_drift_count == 0);

    if (json) {
        printf("{\"ok\":%s,\"version\":\"" IGNI_VERSION "\",\"toolchain_ok\":%s,\"drift_checked\":%s,\"drift_count\":%d,\"checks\":[",
               overall_ok ? "true" : "false",
               req_ok ? "true" : "false",
               check_drift ? "true" : "false",
               g_drift_count);
        for (int i = 0; i < g_check_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"name\":"); json_str(g_checks[i].name);
            printf(",\"ok\":%s,\"required\":%s,\"detail\":",
                   g_checks[i].ok ? "true" : "false",
                   g_checks[i].required ? "true" : "false");
            json_str(g_checks[i].detail);
            putchar('}');
        }
        printf("],\"drift\":[");
        for (int i = 0; i < g_drift_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"file\":"); json_str(g_drift[i].file);
            printf(",\"line\":%d,\"kind\":", g_drift[i].line);
            json_str(g_drift[i].kind);
            printf(",\"detail\":"); json_str(g_drift[i].detail);
            putchar('}');
        }
        printf("]}\n");
    } else {
        printf("Igni " IGNI_VERSION_TAG " Doctor\n\nToolchain:\n");
        for (int i = 0; i < g_check_count; i++) {
            printf("  [%-4s] %-22s %s\n",
                   g_checks[i].ok ? "OK" : (g_checks[i].required ? "FAIL" : "WARN"),
                   g_checks[i].name, g_checks[i].detail);
        }
        if (check_drift) {
            printf("\nDrift Check: %s (%d issue%s)\n",
                   g_drift_count == 0 ? "PASS" : "FAIL",
                   g_drift_count, g_drift_count == 1 ? "" : "s");
            for (int i = 0; i < g_drift_count; i++) {
                printf("  %s:%d [%s] %s\n",
                       g_drift[i].file, g_drift[i].line, g_drift[i].kind, g_drift[i].detail);
            }
        }
    }

    return overall_ok ? 0 : 1;
}
