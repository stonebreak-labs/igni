/*
 * tools/igni_doctor_common.h — Shared state, toolchain checks, and file/text helpers
 * Included only by tools/igni_doctor.c (single-TU unity compilation).
 */
#ifndef IGNI_DOCTOR_COMMON_H
#define IGNI_DOCTOR_COMMON_H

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

/* ==================== File, Text & Header Scanning Helpers ==================== */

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

static int line_number_at(const char *buf, const char *pos) {
    if (!buf || !pos || pos < buf) return 0;
    int line = 1;
    for (const char *p = buf; p < pos; p++) {
        if (*p == '\n') line++;
    }
    return line;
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

static int strncasecmp_ascii(const char *a, const char *b, size_t n) {
    for (size_t i = 0u; i < n; i++) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb || ca == 0) return ca - cb;
    }
    return 0;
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

#endif /* IGNI_DOCTOR_COMMON_H */
