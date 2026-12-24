/*
 * tools/igni_build.c — Unified Pure-C11 `igni build` & `igni run` Commands
 *
 * Pure ISO C11 + POSIX (`fork`/`execvp` only — zero `system()`, zero `popen()`,
 * zero Python, zero shell delegation). Compiles cleanly into both dynamic `bin/igni`
 * and static zero-dependency `bin/musl/igni`.
 *
 * Usage:
 *   igni build [path] [--release] [--mod] [--wasm] [--out <path>] [--sdk <dir>]
 *              [--force] [--verbose] [--json]
 *   igni run   [path] [--release] [--wasm] [--port <N>] [--out <path>] [--sdk <dir>]
 *              [--force] [--verbose] [--json] [-- app_args...]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BLD_MAX_SRCS    128u
#define BLD_MAX_SHADERS 64u
#define BLD_MAX_ARGS    512u
#define BLD_PATH_CAP    1024u

typedef enum {
    BLD_MODE_NATIVE = 0,
    BLD_MODE_RELEASE,
    BLD_MODE_MOD,
    BLD_MODE_WASM
} bld_mode_t;

typedef struct {
    char  *items[BLD_MAX_ARGS];
    size_t count;
} bld_argv_t;

typedef struct {
    char items[BLD_MAX_SRCS][BLD_PATH_CAP];
    size_t count;
} bld_paths_t;

typedef struct {
    char root[BLD_PATH_CAP];
    char inc_dir[BLD_PATH_CAP];
    char lib_file[BLD_PATH_CAP];
    char wasm_obj_dir[BLD_PATH_CAP];
    char wasm_libc_inc[BLD_PATH_CAP];
    char wasm_host_js[BLD_PATH_CAP];
    char wasm_shaders_dir[BLD_PATH_CAP];
    bool wasm_uses_lto;
    bool from_pkg_config;
} bld_sdk_t;

typedef struct {
    const char *input_path;
    const char *out_path;
    const char *sdk_override;
    bld_mode_t  mode;
    bool        force;
    bool        verbose;
    bool        json;
    int         port;
    bool        serve_once;
} bld_opts_t;

typedef struct {
    bool   ok;
    bool   skipped;
    char   out_path[BLD_PATH_CAP];
    char   out_dir[BLD_PATH_CAP];
    char   app_name[128];
    char   error[512];
    uint32_t shaders_compiled;
    double elapsed_ms;
    bld_argv_t last_cmd;
} bld_result_t;

/* ==================== Small Utilities ==================== */

static double bld_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static void bld_json_str(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', fp); fputc((int)*p, fp); }
        else if (*p == '\n')         fputs("\\n", fp);
        else if (*p == '\r')         fputs("\\r", fp);
        else if (*p == '\t')         fputs("\\t", fp);
        else if (*p < 0x20u)         fprintf(fp, "\\u%04x", (unsigned)*p);
        else                         fputc((int)*p, fp);
    }
    fputc('"', fp);
}

static void bld_argv_free(bld_argv_t *a) {
    for (size_t i = 0u; i < a->count; i++) {
        free(a->items[i]);
        a->items[i] = NULL;
    }
    a->count = 0u;
}

static bool bld_argv_push(bld_argv_t *a, const char *s) {
    if (!a || !s || a->count + 1u >= BLD_MAX_ARGS) return false;
    size_t n = strlen(s);
    char *cp = (char *)malloc(n + 1u);
    if (!cp) return false;
    memcpy(cp, s, n + 1u);
    a->items[a->count++] = cp;
    a->items[a->count]   = NULL;
    return true;
}

static bool bld_argv_push_fmt(bld_argv_t *a, const char *pfx, const char *val) {
    char buf[BLD_PATH_CAP + 32u];
    int n = snprintf(buf, sizeof(buf), "%s%s", pfx, val);
    if (n < 0 || (size_t)n >= sizeof(buf)) return false;
    return bld_argv_push(a, buf);
}

static void bld_argv_push_many(bld_argv_t *a, const char *const *list, size_t n) {
    for (size_t i = 0u; i < n; i++) (void)bld_argv_push(a, list[i]);
}

static void bld_argv_print(const bld_argv_t *a, FILE *fp) {
    for (size_t i = 0u; i < a->count; i++) {
        if (i > 0u) fputc(' ', fp);
        fputs(a->items[i], fp);
    }
    fputc('\n', fp);
}

static bool bld_file_exists(const char *p) {
    struct stat st;
    return (p && p[0] && stat(p, &st) == 0 && S_ISREG(st.st_mode));
}

static bool bld_dir_exists(const char *p) {
    struct stat st;
    return (p && p[0] && stat(p, &st) == 0 && S_ISDIR(st.st_mode));
}

static bool bld_mkdir_p(const char *path) {
    char tmp[BLD_PATH_CAP];
    int n = snprintf(tmp, sizeof(tmp), "%s", path ? path : "");
    if (n <= 0 || (size_t)n >= sizeof(tmp)) return false;
    size_t len = (size_t)n;
    while (len > 1u && tmp[len - 1u] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return false;
            *p = '/';
        }
    }
    return (mkdir(tmp, 0755) == 0 || errno == EEXIST);
}

static int64_t bld_mtime_ns(const char *path) {
    struct stat st;
    if (!path || !path[0] || stat(path, &st) != 0) return -1;
    return (int64_t)st.st_mtim.tv_sec * 1000000000LL + (int64_t)st.st_mtim.tv_nsec;
}

static bool bld_has_ext(const char *name, const char *ext) {
    size_t nl = strlen(name), el = strlen(ext);
    return nl > el && strcmp(name + nl - el, ext) == 0;
}

static void bld_dirname(const char *path, char *out, size_t cap) {
    char tmp[BLD_PATH_CAP];
    snprintf(tmp, sizeof(tmp), "%s", path ? path : ".");
    size_t len = strlen(tmp);
    while (len > 1u && tmp[len - 1u] == '/') tmp[--len] = '\0';
    char *sl = strrchr(tmp, '/');
    if (!sl) {
        snprintf(out, cap, ".");
    } else if (sl == tmp) {
        snprintf(out, cap, "/");
    } else {
        *sl = '\0';
        snprintf(out, cap, "%s", tmp);
    }
}

static void bld_derive_name(const char *path, char *out, size_t cap) {
    char cwd[BLD_PATH_CAP];
    const char *src = path ? path : ".";
    if (strcmp(src, ".") == 0 && getcwd(cwd, sizeof(cwd)) != NULL) src = cwd;
    char tmp[BLD_PATH_CAP];
    snprintf(tmp, sizeof(tmp), "%s", src);
    size_t len = strlen(tmp);
    while (len > 1u && tmp[len - 1u] == '/') tmp[--len] = '\0';
    const char *base = strrchr(tmp, '/');
    base = base ? base + 1 : tmp;
    size_t pos = 0u;
    for (const char *p = base; *p && *p != '.' && pos + 1u < cap; p++) {
        unsigned char c = (unsigned char)*p;
        if (isalnum(c) || c == '_' || (c == '-' && pos > 0u)) out[pos++] = (char)c;
        else out[pos++] = '_';
    }
    out[pos] = '\0';
    if (!out[0]) snprintf(out, cap, "app");
}

static void bld_sanitize_ident(const char *stem, char *out, size_t cap) {
    size_t pos = 0u;
    for (const char *p = stem ? stem : "shader"; *p && pos + 1u < cap; p++) {
        unsigned char c = (unsigned char)*p;
        if (isalnum(c) || c == '_') out[pos++] = (char)tolower(c);
        else                        out[pos++] = '_';
    }
    out[pos] = '\0';
    if (!out[0] || isdigit((unsigned char)out[0])) {
        char tmp[128];
        snprintf(tmp, sizeof(tmp), "sh_%.115s", out[0] ? out : "fx");
        snprintf(out, cap, "%s", tmp);
    }
}

static bool bld_find_in_path(const char *prog, char *out, size_t cap) {
    if (!prog || !prog[0]) return false;
    if (strchr(prog, '/') != NULL) {
        if (access(prog, X_OK) == 0) {
            if (out) snprintf(out, cap, "%s", prog);
            return true;
        }
        return false;
    }
    const char *path = getenv("PATH");
    if (!path || !path[0]) path = "/usr/local/bin:/usr/bin:/bin";
    const char *p = path;
    while (*p) {
        const char *col = strchr(p, ':');
        size_t dlen = col ? (size_t)(col - p) : strlen(p);
        if (dlen > 0u && dlen + strlen(prog) + 2u < BLD_PATH_CAP) {
            char cand[BLD_PATH_CAP];
            memcpy(cand, p, dlen);
            cand[dlen] = '/';
            strcpy(cand + dlen + 1u, prog);
            if (access(cand, X_OK) == 0) {
                if (out) snprintf(out, cap, "%s", cand);
                return true;
            }
        }
        if (!col) break;
        p = col + 1;
    }
    return false;
}

static bool bld_copy_file(const char *src, const char *dst) {
    int64_t ms = bld_mtime_ns(src);
    int64_t md = bld_mtime_ns(dst);
    if (ms > 0 && md >= ms) return true;
    FILE *fi = fopen(src, "rb");
    if (!fi) return false;
    FILE *fo = fopen(dst, "wb");
    if (!fo) { fclose(fi); return false; }
    uint8_t buf[8192];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1u, sizeof(buf), fi)) > 0u) {
        if (fwrite(buf, 1u, n, fo) != n) { ok = false; break; }
    }
    if (fclose(fo) != 0) ok = false;
    fclose(fi);
    return ok;
}

/* ==================== Direct fork/execvp Runners (Zero /bin/sh) ==================== */

static int bld_exec_capture(char *const argv[], char *out, size_t out_cap) {
    if (out && out_cap > 0u) out[0] = '\0';
    int pfd[2] = { -1, -1 };
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { dup2(devnull, STDERR_FILENO); close(devnull); }
        close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t len = 0u;
    char buf[512];
    ssize_t rd;
    while ((rd = read(pfd[0], buf, sizeof(buf))) > 0) {
        if (out && len + 1u < out_cap) {
            size_t take = (size_t)rd;
            if (len + take >= out_cap) take = out_cap - 1u - len;
            memcpy(out + len, buf, take);
            len += take;
            out[len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return (WIFEXITED(st)) ? WEXITSTATUS(st) : 128;
}

static int bld_exec_tool(char *const argv[], bool quiet_stdout, char *err_buf, size_t err_cap) {
    if (err_buf && err_cap > 0u) err_buf[0] = '\0';
    int pfd[2] = { -1, -1 };
    if (quiet_stdout && pipe(pfd) != 0) return -1;

    pid_t pid = fork();
    if (pid < 0) {
        if (quiet_stdout) { close(pfd[0]); close(pfd[1]); }
        return -1;
    }
    if (pid == 0) {
        if (quiet_stdout) {
            close(pfd[0]);
            dup2(pfd[1], STDOUT_FILENO);
            dup2(pfd[1], STDERR_FILENO);
            close(pfd[1]);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    if (quiet_stdout) {
        close(pfd[1]);
        size_t len = 0u;
        char buf[512];
        ssize_t rd;
        while ((rd = read(pfd[0], buf, sizeof(buf))) > 0) {
            if (err_buf && len + 1u < err_cap) {
                size_t take = (size_t)rd;
                if (len + take >= err_cap) take = err_cap - 1u - len;
                memcpy(err_buf + len, buf, take);
                len += take;
                err_buf[len] = '\0';
            }
        }
        close(pfd[0]);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return (WIFEXITED(st)) ? WEXITSTATUS(st) : 128;
}

static void bld_append_ws_tokens(bld_argv_t *args, const char *text) {
    if (!text) return;
    const char *p = text;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *s = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        size_t n = (size_t)(p - s);
        if (n > 0u && n < BLD_PATH_CAP) {
            char tok[BLD_PATH_CAP];
            memcpy(tok, s, n);
            tok[n] = '\0';
            (void)bld_argv_push(args, tok);
        }
    }
}

static bool bld_pkg_config_append(bld_argv_t *args, const char *flag, const char *const *pkgs, size_t n_pkgs) {
    char *av[32];
    size_t k = 0u;
    av[k++] = (char *)"pkg-config";
    av[k++] = (char *)flag;
    for (size_t i = 0u; i < n_pkgs && k + 1u < 32u; i++) av[k++] = (char *)pkgs[i];
    av[k] = NULL;
    char out[4096];
    if (bld_exec_capture(av, out, sizeof(out)) != 0) return false;
    bld_append_ws_tokens(args, out);
    return true;
}

static bool bld_pkg_exists(const char *pkg) {
    char *av[4] = { (char *)"pkg-config", (char *)"--exists", (char *)pkg, NULL };
    return bld_exec_capture(av, NULL, 0u) == 0;
}

/* ==================== SDK Auto-Detection ==================== */

static bool bld_try_sdk_dir(const char *dir, bld_sdk_t *sdk) {
    if (!dir || !dir[0]) return false;
    char hdr[BLD_PATH_CAP];
    snprintf(hdr, sizeof(hdr), "%.900s/include/igni/igni.h", dir);
    if (!bld_file_exists(hdr)) return false;

    memset(sdk, 0, sizeof(*sdk));
    snprintf(sdk->root, sizeof(sdk->root), "%s", dir);
    snprintf(sdk->inc_dir, sizeof(sdk->inc_dir), "%.900s/include", dir);

    char cand[BLD_PATH_CAP];
    snprintf(cand, sizeof(cand), "%.900s/build/libigni.a", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->lib_file, sizeof(sdk->lib_file), "%s", cand);
    } else {
        snprintf(cand, sizeof(cand), "%.900s/lib/libigni.a", dir);
        if (bld_file_exists(cand)) snprintf(sdk->lib_file, sizeof(sdk->lib_file), "%s", cand);
    }

    /* Locate WASM SDK objects & libc headers */
    static const char *const k_wasm_dirs[3] = {
        "build/wasm/sdk", "share/igni/wasm", "build/wasm"
    };
    for (int i = 0; i < 3; i++) {
        char probe[BLD_PATH_CAP];
        snprintf(probe, sizeof(probe), "%.800s/%s/wasm_core_unity.o", dir, k_wasm_dirs[i]);
        if (bld_file_exists(probe)) {
            snprintf(sdk->wasm_obj_dir, sizeof(sdk->wasm_obj_dir), "%.800s/%s", dir, k_wasm_dirs[i]);
            sdk->wasm_uses_lto = (i == 2);
            break;
        }
    }
    snprintf(cand, sizeof(cand), "%.850s/src/backends/wasm/wasm_libc/stdint.h", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->wasm_libc_inc, sizeof(sdk->wasm_libc_inc), "%.850s/src/backends/wasm/wasm_libc", dir);
    } else {
        snprintf(cand, sizeof(cand), "%.850s/share/igni/wasm/wasm_libc/stdint.h", dir);
        if (bld_file_exists(cand)) {
            snprintf(sdk->wasm_libc_inc, sizeof(sdk->wasm_libc_inc), "%.850s/share/igni/wasm/wasm_libc", dir);
        }
    }
    snprintf(cand, sizeof(cand), "%.850s/site/igni_host.js", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->wasm_host_js, sizeof(sdk->wasm_host_js), "%s", cand);
    } else {
        snprintf(cand, sizeof(cand), "%.850s/share/igni/wasm/igni_host.js", dir);
        if (bld_file_exists(cand)) snprintf(sdk->wasm_host_js, sizeof(sdk->wasm_host_js), "%s", cand);
    }
    snprintf(cand, sizeof(cand), "%.850s/shaders/webgpu", dir);
    if (bld_dir_exists(cand)) {
        snprintf(sdk->wasm_shaders_dir, sizeof(sdk->wasm_shaders_dir), "%.850s/shaders", dir);
    } else {
        snprintf(cand, sizeof(cand), "%.850s/share/igni/wasm/shaders/webgpu", dir);
        if (bld_dir_exists(cand)) snprintf(sdk->wasm_shaders_dir, sizeof(sdk->wasm_shaders_dir), "%.850s/share/igni/wasm/shaders", dir);
    }
    return true;
}

static bool bld_detect_sdk(const char *override, bld_sdk_t *sdk) {
    if (override && override[0]) {
        return bld_try_sdk_dir(override, sdk);
    }
    /* 1. Walk up from /proc/self/exe (bin/igni or bin/musl/igni) */
    char exe[BLD_PATH_CAP];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1u);
    if (n > 0) {
        exe[n] = '\0';
        for (int up = 0; up < 4; up++) {
            char *sl = strrchr(exe, '/');
            if (!sl || sl == exe) break;
            *sl = '\0';
            if (bld_try_sdk_dir(exe, sdk)) return true;
        }
    }
    /* 2. Walk up from current working directory */
    char cwd[BLD_PATH_CAP];
    if (getcwd(cwd, sizeof(cwd)) != NULL) {
        char probe[BLD_PATH_CAP];
        snprintf(probe, sizeof(probe), "%s", cwd);
        for (int up = 0; up < 5; up++) {
            if (bld_try_sdk_dir(probe, sdk)) return true;
            char *sl = strrchr(probe, '/');
            if (!sl || sl == probe) break;
            *sl = '\0';
        }
    }
    /* 3. Fallback to pkg-config igni */
    if (bld_pkg_exists("igni")) {
        char pfx[BLD_PATH_CAP];
        char *av[4] = { (char *)"pkg-config", (char *)"--variable=prefix", (char *)"igni", NULL };
        if (bld_exec_capture(av, pfx, sizeof(pfx)) == 0) {
            size_t len = strlen(pfx);
            while (len > 0u && isspace((unsigned char)pfx[len - 1u])) pfx[--len] = '\0';
            if (bld_try_sdk_dir(pfx, sdk)) {
                sdk->from_pkg_config = true;
                return true;
            }
        }
        memset(sdk, 0, sizeof(*sdk));
        sdk->from_pkg_config = true;
        return true;
    }
    return false;
}

/* ==================== Project Source & Shader Discovery ==================== */

static int bld_cmp_path(const void *a, const void *b) {
    return strcmp((const char *)a, (const char *)b);
}

static void bld_scan_ext(const char *dir, const char *ext, bool skip_tests, bld_paths_t *out) {
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (!bld_has_ext(de->d_name, ext)) continue;
        if (skip_tests && strstr(de->d_name, "_test.c") != NULL) continue;
        if (out->count >= BLD_MAX_SRCS) break;
        int n = snprintf(out->items[out->count], BLD_PATH_CAP, "%s/%s", dir, de->d_name);
        if (n > 0 && (size_t)n < BLD_PATH_CAP && bld_file_exists(out->items[out->count])) {
            out->count++;
        }
    }
    closedir(dp);
    if (out->count > 1u) {
        qsort(out->items, out->count, BLD_PATH_CAP, bld_cmp_path);
    }
}

static int64_t bld_max_hdr_mtime(const char *dir) {
    int64_t best = -1;
    DIR *dp = opendir(dir);
    if (!dp) return best;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.' || !bld_has_ext(de->d_name, ".h")) continue;
        char full[BLD_PATH_CAP];
        int n = snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        if (n > 0 && (size_t)n < sizeof(full)) {
            int64_t m = bld_mtime_ns(full);
            if (m > best) best = m;
        }
    }
    closedir(dp);
    return best;
}

static bool bld_discover_sources(const char *input, char *proj_dir, size_t proj_cap,
                                 char *app_name, size_t name_cap, bld_paths_t *srcs) {
    srcs->count = 0u;
    const char *in = (input && input[0]) ? input : ".";
    if (bld_file_exists(in) && bld_has_ext(in, ".c")) {
        bld_dirname(in, proj_dir, proj_cap);
        bld_derive_name(in, app_name, name_cap);
        snprintf(srcs->items[srcs->count++], BLD_PATH_CAP, "%s", in);
        return true;
    }
    if (!bld_dir_exists(in)) return false;
    snprintf(proj_dir, proj_cap, "%s", in);
    size_t pl = strlen(proj_dir);
    while (pl > 1u && proj_dir[pl - 1u] == '/') proj_dir[--pl] = '\0';
    bld_derive_name(proj_dir, app_name, name_cap);

    char main_c[BLD_PATH_CAP];
    snprintf(main_c, sizeof(main_c), "%s/main.c", proj_dir);
    if (bld_file_exists(main_c)) {
        snprintf(srcs->items[srcs->count++], BLD_PATH_CAP, "%s", main_c);
    }
    char src_dir[BLD_PATH_CAP];
    snprintf(src_dir, sizeof(src_dir), "%s/src", proj_dir);
    if (bld_dir_exists(src_dir)) {
        bld_scan_ext(src_dir, ".c", true, srcs);
    }
    if (srcs->count == 0u) {
        bld_scan_ext(proj_dir, ".c", true, srcs);
    }
    return srcs->count > 0u;
}

/* ==================== Built-In Single-Source Shader Auto-Compile ==================== */

static bool bld_compile_project_shaders(const char *proj_dir, const bld_opts_t *opts,
                                        bool *has_shader_dir, int64_t *max_hdr_m,
                                        uint32_t *compiled_out, char *err_buf, size_t err_cap) {
    *has_shader_dir = false;
    *compiled_out   = 0u;
    char sh_dir[BLD_PATH_CAP];
    snprintf(sh_dir, sizeof(sh_dir), "%s/shaders", proj_dir);
    if (!bld_dir_exists(sh_dir)) return true;

    bld_paths_t frags;
    frags.count = 0u;
    bld_scan_ext(sh_dir, ".frag", false, &frags);
    if (frags.count == 0u) return true;

    char out_dir[BLD_PATH_CAP];
    snprintf(out_dir, sizeof(out_dir), "%s/build/shaders", proj_dir);
    if (!bld_mkdir_p(out_dir)) {
        snprintf(err_buf, err_cap, "failed to create shader output dir: %.400s", out_dir);
        return false;
    }
    *has_shader_dir = true;

    bool have_glslc = (opts->mode != BLD_MODE_WASM) && bld_find_in_path("glslc", NULL, 0u);

    for (size_t i = 0u; i < frags.count; i++) {
        const char *frag = frags.items[i];
        const char *base = strrchr(frag, '/');
        base = base ? base + 1 : frag;
        char stem[128];
        snprintf(stem, sizeof(stem), "%s", base);
        char *dot = strrchr(stem, '.');
        if (dot) *dot = '\0';

        char pfx[128];
        bld_sanitize_ident(stem, pfx, sizeof(pfx));

        char out_h[BLD_PATH_CAP];
        snprintf(out_h, sizeof(out_h), "%.880s/%.120s.h", out_dir, stem);

        int64_t mf = bld_mtime_ns(frag);
        int64_t mh = bld_mtime_ns(out_h);
        if (!opts->force && mh >= mf && mh > 0) {
            if (mh > *max_hdr_m) *max_hdr_m = mh;
            continue;
        }

        if (opts->verbose) {
            fprintf(stderr, "[igni build] shader compile %s -> %s (prefix=%s%s)\n",
                    frag, out_h, pfx, have_glslc ? "" : ", --no-spv");
        }

        char *av[10];
        int ac = 0;
        av[ac++] = (char *)"igni";
        av[ac++] = (char *)"compile";
        av[ac++] = (char *)frag;
        av[ac++] = (char *)"--out";
        av[ac++] = out_h;
        av[ac++] = (char *)"--prefix";
        av[ac++] = pfx;
        if (!have_glslc) av[ac++] = (char *)"--no-spv";
        av[ac] = NULL;

        /* Suppress igni_cmd_shader stdout noise when building with --json */
        int saved_out = -1;
        if (opts->json) {
            fflush(stdout);
            saved_out = dup(STDOUT_FILENO);
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) { dup2(dn, STDOUT_FILENO); close(dn); }
        }
        int rc = igni_cmd_shader(ac, av);
        if (saved_out >= 0) {
            fflush(stdout);
            dup2(saved_out, STDOUT_FILENO);
            close(saved_out);
        }
        if (rc != 0) {
            snprintf(err_buf, err_cap, "shader check/compile failed for %s", frag);
            return false;
        }
        (*compiled_out)++;
        int64_t nh = bld_mtime_ns(out_h);
        if (nh > *max_hdr_m) *max_hdr_m = nh;
    }
    return true;
}

/* ==================== WASM Asset Staging Helper ==================== */

static void bld_stage_wasm_assets(const bld_sdk_t *sdk, const char *out_dir, const char *app_name, const char *out_path) {
    char dst[BLD_PATH_CAP];
    const char *wasm_file = (out_path && out_path[0]) ? strrchr(out_path, '/') : NULL;
    wasm_file = wasm_file ? wasm_file + 1 : ((out_path && out_path[0]) ? out_path : NULL);
    char wasm_fallback[144];
    if (!wasm_file || !wasm_file[0]) {
        snprintf(wasm_fallback, sizeof(wasm_fallback), "%.128s.wasm", app_name);
        wasm_file = wasm_fallback;
    }
    if (sdk->wasm_host_js[0]) {
        snprintf(dst, sizeof(dst), "%.900s/igni_host.js", out_dir);
        (void)bld_copy_file(sdk->wasm_host_js, dst);
    }
    if (sdk->wasm_shaders_dir[0]) {
        static const char *const k_wgsl[3] = { "ui_sdf.wgsl", "ui_vector.wgsl", "ui_blur.wgsl" };
        static const char *const k_gl2[6]  = { "ui_sdf.vert", "ui_sdf.frag", "ui_vector.vert",
                                               "ui_vector.frag", "ui_blur.vert", "ui_blur.frag" };
        char d_wg[BLD_PATH_CAP], d_gl[BLD_PATH_CAP];
        snprintf(d_wg, sizeof(d_wg), "%.900s/shaders/webgpu", out_dir);
        snprintf(d_gl, sizeof(d_gl), "%.900s/shaders/webgl2", out_dir);
        if (bld_mkdir_p(d_wg)) {
            for (int i = 0; i < 3; i++) {
                char s[BLD_PATH_CAP], d[BLD_PATH_CAP];
                snprintf(s, sizeof(s), "%.850s/webgpu/%s", sdk->wasm_shaders_dir, k_wgsl[i]);
                snprintf(d, sizeof(d), "%.850s/%s", d_wg, k_wgsl[i]);
                (void)bld_copy_file(s, d);
            }
        }
        if (bld_mkdir_p(d_gl)) {
            for (int i = 0; i < 6; i++) {
                char s[BLD_PATH_CAP], d[BLD_PATH_CAP];
                snprintf(s, sizeof(s), "%.850s/webgl2/%s", sdk->wasm_shaders_dir, k_gl2[i]);
                snprintf(d, sizeof(d), "%.850s/%s", d_gl, k_gl2[i]);
                (void)bld_copy_file(s, d);
            }
        }
    }
    snprintf(dst, sizeof(dst), "%.900s/index.html", out_dir);
    if (!bld_file_exists(dst)) {
        FILE *fp = fopen(dst, "wb");
        if (fp) {
            fprintf(fp,
                "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\"/>"
                "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1,viewport-fit=cover\"/>"
                "<title>%s — Igni</title>"
                "<style>*{box-sizing:border-box;margin:0;padding:0}"
                "html,body{width:100%%;height:100dvh;overflow:hidden;overscroll-behavior:none;background:#0b0e13}"
                "#igni-canvas{display:block;width:100%%;height:100%%;outline:none;touch-action:none}"
                ".ig-a11y-overlay{position:fixed;inset:0;pointer-events:none;overflow:hidden}</style></head>"
                "<body><canvas id=\"igni-canvas\" tabindex=\"0\" aria-owns=\"ig-a11y-root\"></canvas>"
                "<div id=\"ig-a11y-root\" class=\"ig-a11y-overlay\"></div>"
                "<script type=\"module\">import{mountIgni}from\"./igni_host.js\";"
                "mountIgni(document.getElementById(\"igni-canvas\"),{wasmUrl:\"./%s\",shadersUrl:\"./shaders\"});"
                "</script></body></html>\n", app_name, wasm_file);
            fclose(fp);
        }
    }
}

/* ==================== Find wasm-ld / rust-lld ==================== */

static bool bld_find_wasm_ld(char *prog_out, size_t cap, bool *need_flavor_wasm) {
    *need_flavor_wasm = false;
    const char *env = getenv("WASM_LD");
    if (env && env[0] && bld_find_in_path(env, prog_out, cap)) return true;
    if (bld_find_in_path("wasm-ld", prog_out, cap)) return true;

    char sysroot[BLD_PATH_CAP];
    char *av[4] = { (char *)"rustc", (char *)"--print", (char *)"sysroot", NULL };
    if (bld_exec_capture(av, sysroot, sizeof(sysroot)) == 0) {
        size_t len = strlen(sysroot);
        while (len > 0u && isspace((unsigned char)sysroot[len - 1u])) sysroot[--len] = '\0';
        char cand[BLD_PATH_CAP];
        snprintf(cand, sizeof(cand), "%.850s/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld", sysroot);
        if (access(cand, X_OK) == 0) {
            snprintf(prog_out, cap, "%s", cand);
            *need_flavor_wasm = true;
            return true;
        }
    }
    return false;
}

/* ==================== Core Build Engine ==================== */

static int bld_run_build(const bld_opts_t *opts, bld_result_t *res) {
    memset(res, 0, sizeof(*res));
    double t0 = bld_now_ms();

    char proj_dir[BLD_PATH_CAP];
    bld_paths_t srcs;
    if (!bld_discover_sources(opts->input_path, proj_dir, sizeof(proj_dir),
                              res->app_name, sizeof(res->app_name), &srcs)) {
        snprintf(res->error, sizeof(res->error),
                 "no C source files found in '%s' (expected main.c, src/*.c, or a .c file)",
                 opts->input_path ? opts->input_path : ".");
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    bld_sdk_t sdk;
    if (!bld_detect_sdk(opts->sdk_override, &sdk)) {
        snprintf(res->error, sizeof(res->error),
                 "could not locate Igni SDK (pass --sdk <dir> or install igni.pc)");
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    /* Resolve output path */
    if (opts->out_path && opts->out_path[0]) {
        snprintf(res->out_path, sizeof(res->out_path), "%s", opts->out_path);
    } else if (opts->mode == BLD_MODE_RELEASE) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s-release", proj_dir, res->app_name);
    } else if (opts->mode == BLD_MODE_MOD) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s.so", proj_dir, res->app_name);
    } else if (opts->mode == BLD_MODE_WASM) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s.wasm", proj_dir, res->app_name);
    } else {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s", proj_dir, res->app_name);
    }
    bld_dirname(res->out_path, res->out_dir, sizeof(res->out_dir));
    (void)bld_mkdir_p(res->out_dir);

    /* 1. Auto-compile project .frag shaders if present */
    bool has_sh_dir = false;
    int64_t max_in_m = -1;
    if (!bld_compile_project_shaders(proj_dir, opts, &has_sh_dir, &max_in_m,
                                     &res->shaders_compiled, res->error, sizeof(res->error))) {
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    /* 2. Incremental timestamp check */
    for (size_t i = 0u; i < srcs.count; i++) {
        int64_t m = bld_mtime_ns(srcs.items[i]);
        if (m > max_in_m) max_in_m = m;
    }
    int64_t mh = bld_max_hdr_mtime(proj_dir);
    if (mh > max_in_m) max_in_m = mh;
    {
        char sd[BLD_PATH_CAP];
        snprintf(sd, sizeof(sd), "%.900s/src", proj_dir);
        if (bld_dir_exists(sd)) {
            int64_t ms = bld_max_hdr_mtime(sd);
            if (ms > max_in_m) max_in_m = ms;
        }
    }
    if ((opts->mode == BLD_MODE_NATIVE || opts->mode == BLD_MODE_RELEASE) && sdk.lib_file[0]) {
        int64_t ml = bld_mtime_ns(sdk.lib_file);
        if (ml > max_in_m) max_in_m = ml;
    }

    int64_t out_m = bld_mtime_ns(res->out_path);
    if (!opts->force && out_m > 0 && max_in_m > 0 && out_m >= max_in_m) {
        if (opts->mode == BLD_MODE_WASM) bld_stage_wasm_assets(&sdk, res->out_dir, res->app_name, res->out_path);
        res->ok         = true;
        res->skipped    = true;
        res->elapsed_ms = bld_now_ms() - t0;
        return 0;
    }

    char build_inc[BLD_PATH_CAP], sh_inc[BLD_PATH_CAP];
    snprintf(build_inc, sizeof(build_inc), "%.900s/build", proj_dir);
    snprintf(sh_inc, sizeof(sh_inc), "%.900s/build/shaders", proj_dir);

    /* 3. Execute mode-specific build */
    if (opts->mode == BLD_MODE_WASM) {
        if (!sdk.wasm_obj_dir[0] || !sdk.wasm_libc_inc[0]) {
            snprintf(res->error, sizeof(res->error),
                     "WASM SDK objects not found under '%s' (run `make wasm-sdk-objs` or `make wasm` in Igni)",
                     sdk.root);
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }
        char wasm_ld[BLD_PATH_CAP];
        bool need_flavor = false;
        if (!bld_find_wasm_ld(wasm_ld, sizeof(wasm_ld), &need_flavor)) {
            snprintf(res->error, sizeof(res->error), "wasm-ld / rust-lld not found on PATH");
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }
        const char *clang = getenv("CLANG");
        if (!clang || !clang[0]) clang = "clang";
        if (!bld_find_in_path(clang, NULL, 0u)) {
            snprintf(res->error, sizeof(res->error), "clang not found on PATH (required for --wasm)");
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }

        char obj_dir[BLD_PATH_CAP];
        snprintf(obj_dir, sizeof(obj_dir), "%.900s/build/wasm_obj", proj_dir);
        if (!bld_mkdir_p(obj_dir)) {
            snprintf(res->error, sizeof(res->error), "failed to create %.400s", obj_dir);
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }

        bld_paths_t objs;
        objs.count = 0u;
        for (size_t i = 0u; i < srcs.count; i++) {
            char obj_path[BLD_PATH_CAP];
            snprintf(obj_path, sizeof(obj_path), "%.900s/u_%zu.o", obj_dir, i);

            bld_argv_t cc;
            memset(&cc, 0, sizeof(cc));
            static const char *const k_wcc[] = {
                "--target=wasm32", "-std=c11", "-Oz",
                "-ffunction-sections", "-fdata-sections", "-fmerge-all-constants",
                "-nostdlib", "-fno-builtin", "-ffreestanding"
            };
            bld_argv_push(&cc, clang);
            bld_argv_push_many(&cc, k_wcc, sizeof(k_wcc) / sizeof(k_wcc[0]));
            if (sdk.wasm_uses_lto) bld_argv_push(&cc, "-flto");
            bld_argv_push_fmt(&cc, "-I", sdk.wasm_libc_inc);
            bld_argv_push_fmt(&cc, "-I", sdk.inc_dir);
            {
                char core_inc[BLD_PATH_CAP];
                snprintf(core_inc, sizeof(core_inc), "%.900s/igni/core", sdk.inc_dir);
                bld_argv_push_fmt(&cc, "-I", core_inc);
            }
            if (has_sh_dir) {
                bld_argv_push_fmt(&cc, "-I", build_inc);
                bld_argv_push_fmt(&cc, "-I", sh_inc);
            }
            bld_argv_push(&cc, "-c");
            bld_argv_push(&cc, srcs.items[i]);
            bld_argv_push(&cc, "-o");
            bld_argv_push(&cc, obj_path);

            if (opts->verbose) bld_argv_print(&cc, stderr);
            char cerr[512];
            int rc = bld_exec_tool(cc.items, opts->json, cerr, sizeof(cerr));
            bld_argv_free(&cc);
            if (rc != 0) {
                snprintf(res->error, sizeof(res->error), "wasm compile failed for %.200s%s%.240s",
                         srcs.items[i], cerr[0] ? ": " : "", cerr);
                res->elapsed_ms = bld_now_ms() - t0;
                return rc;
            }
            snprintf(objs.items[objs.count++], BLD_PATH_CAP, "%s", obj_path);
        }

        bld_argv_t ld;
        memset(&ld, 0, sizeof(ld));
        static const char *const k_wld[] = {
            "--no-entry", "--allow-undefined", "--gc-sections", "--strip-all",
            "--compress-relocations", "--merge-data-segments", "-O2",
            "-z", "stack-size=1048576", "--initial-memory=25165824", "--max-memory=67108864"
        };
        bld_argv_push(&ld, wasm_ld);
        if (need_flavor) { bld_argv_push(&ld, "-flavor"); bld_argv_push(&ld, "wasm"); }
        bld_argv_push_many(&ld, k_wld, sizeof(k_wld) / sizeof(k_wld[0]));
        if (sdk.wasm_uses_lto) bld_argv_push(&ld, "--lto-O2");

        static const char *const k_sdk_objs[3] = {
            "wasm_libc.o", "wasm_core_unity.o", "wasm_backend.o"
        };
        for (int i = 0; i < 3; i++) {
            char p[BLD_PATH_CAP];
            snprintf(p, sizeof(p), "%.900s/%s", sdk.wasm_obj_dir, k_sdk_objs[i]);
            bld_argv_push(&ld, p);
        }
        for (size_t i = 0u; i < objs.count; i++) bld_argv_push(&ld, objs.items[i]);
        {
            char opt_os[BLD_PATH_CAP], opt_img[BLD_PATH_CAP];
            snprintf(opt_os, sizeof(opt_os), "%.900s/libigni_wasm_os.a", sdk.wasm_obj_dir);
            if (bld_file_exists(opt_os)) bld_argv_push(&ld, opt_os);
            snprintf(opt_img, sizeof(opt_img), "%.900s/wasm_image_load.o", sdk.wasm_obj_dir);
            if (bld_file_exists(opt_img)) bld_argv_push(&ld, opt_img);
        }
        bld_argv_push(&ld, "-o");
        bld_argv_push(&ld, res->out_path);

        if (opts->verbose) bld_argv_print(&ld, stderr);
        char lerr[512];
        int rc = bld_exec_tool(ld.items, opts->json, lerr, sizeof(lerr));
        res->last_cmd = ld; /* transfer ownership for JSON output */
        if (rc != 0) {
            snprintf(res->error, sizeof(res->error), "wasm link failed%s%.450s", lerr[0] ? ": " : "", lerr);
            res->elapsed_ms = bld_now_ms() - t0;
            return rc;
        }

        /* Optional wasm-opt -Oz pass */
        if (bld_find_in_path("wasm-opt", NULL, 0u)) {
            char opt_tmp[BLD_PATH_CAP];
            snprintf(opt_tmp, sizeof(opt_tmp), "%.950s.opt", res->out_path);
            char *oav[] = {
                (char *)"wasm-opt", (char *)"-Oz",
                (char *)"--enable-bulk-memory", (char *)"--enable-sign-ext",
                (char *)"--enable-nontrapping-float-to-int", (char *)"--enable-mutable-globals",
                (char *)"--enable-multivalue", (char *)"--enable-reference-types",
                res->out_path, (char *)"-o", opt_tmp, NULL
            };
            if (bld_exec_tool(oav, true, NULL, 0u) == 0) {
                (void)rename(opt_tmp, res->out_path);
            } else {
                (void)unlink(opt_tmp);
            }
        }
        bld_stage_wasm_assets(&sdk, res->out_dir, res->app_name, res->out_path);
        res->ok         = true;
        res->elapsed_ms = bld_now_ms() - t0;
        return 0;
    }

    /* Native / Release / Workbench Module (.so) build */
    const char *cc = getenv("CC");
    if (!cc || !cc[0]) cc = bld_find_in_path("gcc", NULL, 0u) ? "gcc" : "cc";
    if (!bld_find_in_path(cc, NULL, 0u)) {
        snprintf(res->error, sizeof(res->error), "C compiler '%s' not found on PATH", cc);
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    bld_argv_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    bld_argv_push(&cmd, cc);
    bld_argv_push(&cmd, "-std=c11");
    bld_argv_push(&cmd, "-Wall");
    bld_argv_push(&cmd, "-Wextra");

    if (opts->mode == BLD_MODE_RELEASE) {
        bld_argv_push(&cmd, "-Os");
        bld_argv_push(&cmd, "-flto=auto");
        bld_argv_push(&cmd, "-ffunction-sections");
        bld_argv_push(&cmd, "-fdata-sections");
    } else {
        bld_argv_push(&cmd, "-O2");
        bld_argv_push(&cmd, "-g");
    }
    if (opts->mode == BLD_MODE_MOD) {
        bld_argv_push(&cmd, "-fPIC");
        bld_argv_push(&cmd, "-shared");
    }

    if (sdk.inc_dir[0]) {
        char core_inc[BLD_PATH_CAP];
        snprintf(core_inc, sizeof(core_inc), "%.900s/igni/core", sdk.inc_dir);
        bld_argv_push_fmt(&cmd, "-I", sdk.inc_dir);
        bld_argv_push_fmt(&cmd, "-I", core_inc);
    }
    if (has_sh_dir) {
        bld_argv_push_fmt(&cmd, "-I", build_inc);
        bld_argv_push_fmt(&cmd, "-I", sh_inc);
    }

    for (size_t i = 0u; i < srcs.count; i++) {
        bld_argv_push(&cmd, srcs.items[i]);
    }

    if (opts->mode == BLD_MODE_MOD) {
        bld_argv_push(&cmd, "-o");
        bld_argv_push(&cmd, res->out_path);
        bld_argv_push(&cmd, "-lm");
        bld_argv_push(&cmd, "-ldl");
    } else {
        if (sdk.lib_file[0]) {
            bld_argv_push(&cmd, sdk.lib_file);
            static const char *const k_wl_pkgs[7] = {
                "wayland-client", "xkbcommon", "vulkan",
                "freetype2", "harfbuzz", "fontconfig", "libpng"
            };
            (void)bld_pkg_config_append(&cmd, "--cflags", k_wl_pkgs, 7u);
            if (opts->mode == BLD_MODE_RELEASE) {
                bld_argv_push(&cmd, "-Wl,--gc-sections");
                bld_argv_push(&cmd, "-s");
            }
            bld_argv_push(&cmd, "-o");
            bld_argv_push(&cmd, res->out_path);
            if (!bld_pkg_config_append(&cmd, "--libs", k_wl_pkgs, 7u)) {
                /* Direct library fallback if pkg-config is absent */
                static const char *const k_fb[] = {
                    "-lwayland-client", "-lxkbcommon", "-lvulkan",
                    "-lharfbuzz", "-lfontconfig", "-lfreetype", "-lpng16"
                };
                for (size_t i = 0u; i < sizeof(k_fb) / sizeof(k_fb[0]); i++) bld_argv_push(&cmd, k_fb[i]);
            }
            if (bld_pkg_exists("libjpeg")) {
                const char *p = "libjpeg";
                (void)bld_pkg_config_append(&cmd, "--libs", &p, 1u);
            }
            if (bld_pkg_exists("libwebp")) {
                const char *p = "libwebp";
                (void)bld_pkg_config_append(&cmd, "--libs", &p, 1u);
            }
            bld_argv_push(&cmd, "-lm");
            bld_argv_push(&cmd, "-ldl");
        } else if (sdk.from_pkg_config) {
            const char *p = "igni";
            (void)bld_pkg_config_append(&cmd, "--cflags", &p, 1u);
            if (opts->mode == BLD_MODE_RELEASE) {
                bld_argv_push(&cmd, "-Wl,--gc-sections");
                bld_argv_push(&cmd, "-s");
            }
            bld_argv_push(&cmd, "-o");
            bld_argv_push(&cmd, res->out_path);
            (void)bld_pkg_config_append(&cmd, "--libs", &p, 1u);
        } else {
            bld_argv_free(&cmd);
            snprintf(res->error, sizeof(res->error),
                     "libigni.a not found under '%s' (run `make` in Igni repo first)", sdk.root);
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }
    }

    if (opts->verbose) bld_argv_print(&cmd, stderr);
    char cerr[512];
    int rc = bld_exec_tool(cmd.items, opts->json, cerr, sizeof(cerr));
    res->last_cmd = cmd;
    res->elapsed_ms = bld_now_ms() - t0;
    if (rc != 0) {
        snprintf(res->error, sizeof(res->error), "compiler exited with status %d%s%.440s",
                 rc, cerr[0] ? ": " : "", cerr);
        return rc;
    }
    res->ok = true;
    return 0;
}

static const char *bld_mode_name(bld_mode_t m) {
    switch (m) {
        case BLD_MODE_RELEASE: return "release";
        case BLD_MODE_MOD:     return "mod";
        case BLD_MODE_WASM:    return "wasm";
        default:               return "native";
    }
}

static void bld_print_result(const bld_opts_t *opts, const bld_result_t *res) {
    if (opts->json) {
        fputs("{\"ok\":", stdout);
        fputs(res->ok ? "true" : "false", stdout);
        fputs(",\"mode\":", stdout);
        bld_json_str(stdout, bld_mode_name(opts->mode));
        fputs(",\"out\":", stdout);
        bld_json_str(stdout, res->out_path);
        fprintf(stdout, ",\"skipped\":%s,\"shaders_compiled\":%u,\"elapsed_ms\":%.2f",
                res->skipped ? "true" : "false", res->shaders_compiled, res->elapsed_ms);
        if (res->last_cmd.count > 0u) {
            fputs(",\"cmd\":[", stdout);
            for (size_t i = 0u; i < res->last_cmd.count; i++) {
                if (i > 0u) fputc(',', stdout);
                bld_json_str(stdout, res->last_cmd.items[i]);
            }
            fputc(']', stdout);
        }
        if (!res->ok) {
            fputs(",\"error\":", stdout);
            bld_json_str(stdout, res->error);
        }
        fputs("}\n", stdout);
        return;
    }
    if (!res->ok) {
        fprintf(stderr, "igni build: %s\n", res->error);
        return;
    }
    if (res->skipped) {
        printf("igni build: up-to-date (%s, %.1f ms)\n", res->out_path, res->elapsed_ms);
    } else {
        struct stat st;
        long long sz = (stat(res->out_path, &st) == 0) ? (long long)st.st_size : 0LL;
        printf("igni build: %s (%s, %lld B, %.1f ms",
               res->out_path, bld_mode_name(opts->mode), sz, res->elapsed_ms);
        if (res->shaders_compiled > 0u) {
            printf(", %u shader%s", res->shaders_compiled, res->shaders_compiled == 1u ? "" : "s");
        }
        printf(")\n");
    }
}

/* ==================== Minimal Loopback HTTP/1.1 Server (for `igni run --wasm`) ==================== */

static volatile sig_atomic_t g_srv_stop = 0;

static void bld_on_sig(int sig) {
    (void)sig;
    g_srv_stop = 1;
}

static const char *bld_mime_for(const char *path) {
    if (bld_has_ext(path, ".html")) return "text/html; charset=utf-8";
    if (bld_has_ext(path, ".js"))   return "application/javascript; charset=utf-8";
    if (bld_has_ext(path, ".wasm")) return "application/wasm";
    if (bld_has_ext(path, ".json")) return "application/json; charset=utf-8";
    if (bld_has_ext(path, ".css"))  return "text/css; charset=utf-8";
    if (bld_has_ext(path, ".png"))  return "image/png";
    return "text/plain; charset=utf-8";
}

static int bld_serve_wasm(const char *root_dir, int port, bool serve_once) {
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) { fprintf(stderr, "igni run --wasm: socket() failed\n"); return 1; }
    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port        = htons((uint16_t)(port >= 0 ? port : 8080));
    if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        addr.sin_port = 0;
        if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
            close(lfd);
            fprintf(stderr, "igni run --wasm: bind() failed\n");
            return 1;
        }
    }
    if (listen(lfd, 16) != 0) { close(lfd); return 1; }
    socklen_t alen = sizeof(addr);
    if (getsockname(lfd, (struct sockaddr *)&addr, &alen) != 0) { close(lfd); return 1; }
    int bound_port = (int)ntohs(addr.sin_port);

    printf("Serving %s at http://127.0.0.1:%d/\n", root_dir, bound_port);
    fflush(stdout);

    g_srv_stop = 0;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = bld_on_sig;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    while (!g_srv_stop) {
        int cfd = accept(lfd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }
        char req[2048];
        ssize_t n = read(cfd, req, sizeof(req) - 1u);
        if (n > 0) {
            req[n] = '\0';
            char url[512] = "/";
            if (strncmp(req, "GET ", 4) == 0 || strncmp(req, "HEAD ", 5) == 0) {
                const char *sp = strchr(req, ' ');
                if (sp) {
                    sp++;
                    size_t ui = 0u;
                    while (*sp && *sp != ' ' && *sp != '?' && *sp != '\r' && ui + 1u < sizeof(url)) {
                        url[ui++] = *sp++;
                    }
                    url[ui] = '\0';
                }
            }
            if (strcmp(url, "/") == 0) snprintf(url, sizeof(url), "/index.html");
            bool safe = (url[0] == '/' && strstr(url, "..") == NULL &&
                         strstr(url, "\\") == NULL && strstr(url, "%2e") == NULL &&
                         strstr(url, "%2E") == NULL && strstr(url, "%00") == NULL);
            char full[BLD_PATH_CAP];
            FILE *fp = NULL;
            if (safe) {
                snprintf(full, sizeof(full), "%.700s%.250s", root_dir, url);
                if (bld_file_exists(full)) fp = fopen(full, "rb");
            }
            if (!fp) {
                const char *r404 = "HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot Found";
                (void)write(cfd, r404, strlen(r404));
            } else {
                fseek(fp, 0, SEEK_END);
                long sz = ftell(fp);
                rewind(fp);
                char hdr[512];
                int hlen = snprintf(hdr, sizeof(hdr),
                    "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\n"
                    "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                    bld_mime_for(full), sz > 0 ? sz : 0L);
                (void)write(cfd, hdr, (size_t)hlen);
                if (strncmp(req, "HEAD ", 5) != 0) {
                    uint8_t buf[8192];
                    size_t rd;
                    while ((rd = fread(buf, 1u, sizeof(buf), fp)) > 0u) {
                        if (write(cfd, buf, rd) < 0) break;
                    }
                }
                fclose(fp);
            }
        }
        close(cfd);
        if (serve_once) break;
    }
    close(lfd);
    return 0;
}

/* ==================== CLI Entrypoints ==================== */

static void bld_print_build_help(void) {
    fputs("Usage: igni build [path] [options]\n\n"
          "Build a pure-C11 Igni project (single .c file or directory with main.c / src/ + shaders/).\n"
          "Automatically checks & compiles shaders/*.frag via `igni shader` when newer than headers.\n\n"
          "Options:\n"
          "  --release       Size/speed optimized native build (-Os -flto -Wl,--gc-sections -s)\n"
          "  --mod           Build hot-reloadable shared .so module for `igni workbench`\n"
          "  --wasm          Build freestanding wasm32 module (clang --target=wasm32 + wasm-ld)\n"
          "  --out, -o PATH  Explicit output file path\n"
          "  --sdk DIR       Explicit Igni SDK root (auto-detects local repo or pkg-config igni)\n"
          "  --force, -f     Force rebuild even if output is up-to-date\n"
          "  --verbose, -v   Print exact compiler & linker commands\n"
          "  --json          Emit machine-readable RFC 8259 JSON summary\n"
          "  -h, --help      Show this help\n", stdout);
}

static void bld_print_run_help(void) {
    fputs("Usage: igni run [path] [options] [-- app_args...]\n\n"
          "Incrementally build via `igni build` (skipping recompile when up-to-date)\n"
          "and execute the built native binary directly (or serve --wasm on localhost).\n\n"
          "Options:\n"
          "  --release       Build & run optimized release binary\n"
          "  --wasm          Build & serve WebAssembly app on http://127.0.0.1:<port>/\n"
          "  --port N        Port for --wasm loopback server (default: 8080, 0 = auto)\n"
          "  --out, -o PATH  Explicit output file path\n"
          "  --sdk DIR       Explicit Igni SDK root\n"
          "  --force, -f     Force rebuild before running\n"
          "  --verbose, -v   Print exact compiler & linker commands\n"
          "  -h, --help      Show this help\n", stdout);
}

int igni_cmd_build(int argc, char **argv) {
    bld_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.port = 8080;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            bld_print_build_help();
            return 0;
        } else if (strcmp(argv[i], "--release") == 0) {
            opts.mode = BLD_MODE_RELEASE;
        } else if (strcmp(argv[i], "--mod") == 0) {
            opts.mode = BLD_MODE_MOD;
        } else if (strcmp(argv[i], "--wasm") == 0) {
            opts.mode = BLD_MODE_WASM;
        } else if ((strcmp(argv[i], "--out") == 0 || strcmp(argv[i], "-o") == 0) && i + 1 < argc) {
            opts.out_path = argv[++i];
        } else if (strcmp(argv[i], "--sdk") == 0 && i + 1 < argc) {
            opts.sdk_override = argv[++i];
        } else if (strcmp(argv[i], "--force") == 0 || strcmp(argv[i], "-f") == 0) {
            opts.force = true;
        } else if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
            opts.verbose = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            opts.json = true;
        } else if (argv[i][0] != '-' && !opts.input_path) {
            opts.input_path = argv[i];
        } else {
            fprintf(stderr, "igni build: unknown option '%s'\n", argv[i]);
            return 2;
        }
    }

    bld_result_t res;
    int rc = bld_run_build(&opts, &res);
    bld_print_result(&opts, &res);
    bld_argv_free(&res.last_cmd);
    return rc;
}

int igni_cmd_run(int argc, char **argv) {
    bld_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.port = 8080;

    int app_start = argc;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--") == 0) {
            app_start = i + 1;
            break;
        }
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            bld_print_run_help();
            return 0;
        } else if (strcmp(argv[i], "--release") == 0) {
            opts.mode = BLD_MODE_RELEASE;
        } else if (strcmp(argv[i], "--wasm") == 0) {
            opts.mode = BLD_MODE_WASM;
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            opts.port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--serve-once") == 0) {
            opts.serve_once = true;
        } else if ((strcmp(argv[i], "--out") == 0 || strcmp(argv[i], "-o") == 0) && i + 1 < argc) {
            opts.out_path = argv[++i];
        } else if (strcmp(argv[i], "--sdk") == 0 && i + 1 < argc) {
            opts.sdk_override = argv[++i];
        } else if (strcmp(argv[i], "--force") == 0 || strcmp(argv[i], "-f") == 0) {
            opts.force = true;
        } else if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
            opts.verbose = true;
        } else if (argv[i][0] != '-' && !opts.input_path) {
            opts.input_path = argv[i];
        } else {
            fprintf(stderr, "igni run: unknown option '%s' (pass app arguments after `--`)\n", argv[i]);
            return 2;
        }
    }

    bld_result_t res;
    int rc = bld_run_build(&opts, &res);
    if (rc != 0 || !res.ok) {
        fprintf(stderr, "igni run: %s\n", res.error);
        bld_argv_free(&res.last_cmd);
        return rc != 0 ? rc : 1;
    }
    if (opts.verbose && !res.skipped) {
        fprintf(stderr, "[igni run] built %s in %.1f ms\n", res.out_path, res.elapsed_ms);
    }
    bld_argv_free(&res.last_cmd);

    if (opts.mode == BLD_MODE_WASM) {
        return bld_serve_wasm(res.out_dir, opts.port, opts.serve_once);
    }

    /* Execute native binary directly via fork/execv */
    int n_app = (app_start < argc) ? (argc - app_start) : 0;
    char **run_av = (char **)malloc((size_t)(n_app + 2) * sizeof(char *));
    if (!run_av) return 1;
    run_av[0] = res.out_path;
    for (int i = 0; i < n_app; i++) run_av[1 + i] = argv[app_start + i];
    run_av[1 + n_app] = NULL;

    pid_t pid = fork();
    if (pid < 0) {
        free(run_av);
        fprintf(stderr, "igni run: fork() failed\n");
        return 1;
    }
    if (pid == 0) {
        execv(res.out_path, run_av);
        fprintf(stderr, "igni run: failed to exec '%s': %s\n", res.out_path, strerror(errno));
        _exit(127);
    }
    free(run_av);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    if (WIFSIGNALED(st)) return 128 + WTERMSIG(st);
    return 1;
}
