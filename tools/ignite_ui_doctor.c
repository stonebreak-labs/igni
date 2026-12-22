/*
 * igni doctor — Pure-C11 Toolchain Diagnostics & Zero-Drift Auditor
 *
 * Checks local C11/Wayland/Vulkan/WASM toolchain availability AND (--check-drift)
 * verifies ZERO retired Clay symbols, ZERO legacy separate-CLI references,
 * ZERO header/doc/skill/schema drift across include/igniteui/core headers,
 * skills SKILL.md files, DESIGN-SYSTEM.md, BACKEND-GUIDE.md, `igni schema`,
 * and pure-C11 Web-Shell structural hygiene on site/index.html + site/ignite_host.js.
 * Zero Python, zero system()/popen().
 *
 * Usage:
 *   igni doctor [--check-drift] [--json] [--root <dir>]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"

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
    snprintf(dir_path, sizeof(dir_path), "%s/include/igniteui/core", root);
    DIR *d = opendir(dir_path);
    if (!d) {
        add_drift(dir_path, 0, "MISSING_CORE_DIR", "Cannot open include/igniteui/core");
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
    snprintf(js_path, sizeof(js_path), "%s/site/ignite_host.js", root);
    char *js = read_file_text(js_path);
    if (js) {
        /* 3. Missing visualViewport tracking misses mobile address bar & virtual keyboard resizes */
        if (find_code_symbol_line(js, "visualViewport") == 0) {
            add_drift(js_path, 0, "WEB_NO_VISUAL_VIEWPORT",
                      "Missing 'visualViewport' resize tracking in site/ignite_host.js (mobile toolbar & keyboard layout)");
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

        free(js);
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

static void run_drift_checks(const char *root) {
    char *core_hdrs = concat_core_headers(root);

    static const char *const k_docs[] = {
        "skills/ignite-ui-craft/SKILL.md",
        "skills/ignite-ui-testing/SKILL.md",
        "skills/ignite-ui-components/SKILL.md",
        "skills/ignite-ui-backends/SKILL.md",
        "DESIGN-SYSTEM.md",
        "BACKEND-GUIDE.md"
    };
    for (size_t i = 0u; i < sizeof(k_docs) / sizeof(k_docs[0]); i++) {
        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/%s", root, k_docs[i]);
        scan_file_for_retired_clay(fpath, false);
    }

    /* Verify release-facing surfaces match IGNITE_UI_VERSION_TAG */
    check_file_contains_version(root, "README.md", IGNITE_UI_VERSION_TAG);
    check_file_contains_version(root, "ROADMAP.md", IGNITE_UI_VERSION_TAG);

    /* Verify key core APIs documented in skills/docs actually exist in core headers */
    static const char *const k_required_core_syms[] = {
        "IUI_MOUNT", "IUI_BOX", "IUI_GRID", "IUI_CARD", "IUI_BUTTON", "IUI_ICON_BUTTON",
        "IUI_CODE_BLOCK", "IUI_SHELL_CMD", "IUI_SPLIT_PANE", "IUI_VLIST", "IUI_REACTIVE_SLOT",
        "iui_scope_alloc", "iui_tsig_i32", "iui_get", "iui_set", "iui_app_run",
        "iui_win_toasts", "iui_win_palette", "iui_win_inspector",
        "IUI_TEXT_ELLIPSIS", "auto_gutter", "iui_syntax_register_lang",
        "iui_trace_set_enabled", "iui_trace_write_json", "iui_backend_vtable_t",
        "iui_render_plan_compile", "iui_audit_window",
        "iui_a11y_check_focus_obscured", "iui_theme_set_reduced_motion",
        "IUI_AUDIT_NON_TEXT_CONTRAST", "IUI_AUDIT_FOCUS_OBSCURED",
        "IUI_SHADER_CANVAS", "iui_shader_register", "iui_on_frame"
    };
    if (core_hdrs) {
        for (size_t i = 0u; i < sizeof(k_required_core_syms) / sizeof(k_required_core_syms[0]); i++) {
            if (strstr(core_hdrs, k_required_core_syms[i]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Documented " IGNITE_UI_VERSION_TAG " core API '%s' missing from include/igniteui/core/*.h",
                         k_required_core_syms[i]);
                add_drift("include/igniteui/core", 0, "HEADER_DRIFT", msg);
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
        char *buf = (char *)malloc(131072u);
        if (buf) {
            char *argv[] = { igni_path, "schema", NULL };
            if (run_exec_capture(argv, buf, 131072u) == 0) schema_txt = buf;
            else free(buf);
        }
    }
    if (!schema_txt) {
        char src_p[512];
        snprintf(src_p, sizeof(src_p), "%s/tools/ignite_ui_schema.c", root);
        schema_txt = read_file_text(src_p);
        schema_from_src = true;
    }

    if (!schema_txt) {
        add_drift("tools/ignite_ui_schema.c", 0, "SCHEMA_MISSING", "Unable to inspect igni schema");
    } else {
        bool has_ver = schema_from_src
            ? (strstr(schema_txt, "IGNI_VERSION") != NULL || strstr(schema_txt, IGNI_VERSION) != NULL)
            : (strstr(schema_txt, "\"version\": \"" IGNI_VERSION "\"") != NULL ||
               strstr(schema_txt, IGNI_VERSION) != NULL);
        if (!has_ver) {
            add_drift("igni schema", 0, "VERSION_DRIFT",
                      "igni schema version is not " IGNI_VERSION);
        }
        static const char *const k_schema_must_have[] = {
            "iui_scope_alloc", "IUI_REACTIVE_SLOT", "iui_app_run",
            "IUI_CODE_BLOCK", "IUI_SHELL_CMD", "IUI_SPLIT_PANE", "IUI_VLIST",
            "IUI_SHADER_CANVAS", "iui_shader_register", "iui_on_frame",
            "IUI_TEXT_ELLIPSIS", "iui_syntax_register_lang",
            "igni init", "igni lint", "igni verify", "igni audit", "igni ctl",
            "igni workbench", "igni doc", "igni schema", "igni doctor", "igni learn",
            "--trace-json",
            "NON_TEXT_CONTRAST", "FOCUS_OBSCURED", "--reduced-motion"
        };
        for (size_t i = 0u; i < sizeof(k_schema_must_have) / sizeof(k_schema_must_have[0]); i++) {
            if (strstr(schema_txt, k_schema_must_have[i]) == NULL) {
                char msg[256];
                snprintf(msg, sizeof(msg), "igni schema missing " IGNITE_UI_VERSION_TAG " item '%s'", k_schema_must_have[i]);
                add_drift("igni schema", 0, "SCHEMA_DRIFT", msg);
            }
        }
        free(schema_txt);
    }

    /* Scan flagship site views for stale hardcoded benchmark numbers or retired claims */
    static const char *const k_site_views[] = {
        "examples/flagship_site/site_view_home.h",
        "examples/flagship_site/site_view_manifesto.h",
        "examples/flagship_site/site_view_benchmarks.h"
    };
    static const char *const k_stale_claims[] = {
        "41,776",
        "~41.8k",
        "304 KB native Linux",
        "10 C11 CLIs",
        "10 compiled command-line tools",
        "readable in an afternoon",
        "read and audit in an afternoon",
        "\"Layout passes: 0\""
    };
    for (size_t si = 0u; si < sizeof(k_site_views) / sizeof(k_site_views[0]); si++) {
        char spath[512];
        snprintf(spath, sizeof(spath), "%s/%s", root, k_site_views[si]);
        FILE *sfp = fopen(spath, "r");
        if (!sfp) continue;
        char sline[4096];
        int slno = 0;
        while (fgets(sline, (int)sizeof(sline), sfp)) {
            slno++;
            for (size_t ci = 0u; ci < sizeof(k_stale_claims) / sizeof(k_stale_claims[0]); ci++) {
                if (strstr(sline, k_stale_claims[ci]) != NULL) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Stale hardcoded stat/claim '%s' (wire to site_benchmarks_data.h or honest wording)",
                             k_stale_claims[ci]);
                    add_drift(spath, slno, "STALE_SITE_STAT", msg);
                }
            }
        }
        fclose(sfp);
    }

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

    free(core_hdrs);
}

int igni_cmd_doctor(int argc, char **argv) {
    g_check_count = 0;
    g_drift_count = 0;
    bool check_drift = false;
    bool skip_native_deps = false;
    bool json = false;
    const char *root = ".";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check-drift") == 0) {
            check_drift = true;
        } else if (strcmp(argv[i], "--skip-native-deps") == 0 ||
                   strcmp(argv[i], "--ci-skip-gpu") == 0) {
            skip_native_deps = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni doctor [--check-drift] [--skip-native-deps|--ci-skip-gpu] [--json] [--root <dir>]\n");
            return 0;
        }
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
        printf("Ignite UI " IGNITE_UI_VERSION_TAG " Doctor\n\nToolchain:\n");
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
