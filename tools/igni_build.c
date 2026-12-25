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
#define _XOPEN_SOURCE   700

#include "igni_cmds.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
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
    BLD_TARGET_NATIVE = 0,
    BLD_TARGET_MOD,
    BLD_TARGET_WASM
} bld_target_t;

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
    char build_inc[BLD_PATH_CAP];
    char lib_file[BLD_PATH_CAP];
    char core_lib[BLD_PATH_CAP];
    char native_lib[BLD_PATH_CAP];
    char wb_ui_obj[BLD_PATH_CAP];
    char wb_ui_src[BLD_PATH_CAP];
    char wasm_dev_dir[BLD_PATH_CAP];
    char wasm_lto_dir[BLD_PATH_CAP];
    char wasm_dev_pic[BLD_PATH_CAP];
    char wasm_lto_pic[BLD_PATH_CAP];
    char wasm_libc_inc[BLD_PATH_CAP];
    char wasm_host_js[BLD_PATH_CAP];
    char wasm_shaders_dir[BLD_PATH_CAP];
    bool from_pkg_config;
} bld_sdk_t;

typedef struct {
    const char  *input_path;
    const char  *out_path;
    const char  *sdk_override;
    const char  *exports_file;
    const char  *extra_incs[16];
    size_t       extra_inc_count;
    bld_target_t target;
    bool         release;
    bool         force;
    bool         verbose;
    bool         json;
    int          port;
    bool         serve_once;
} bld_opts_t;

typedef struct {
    bool   ok;
    bool   skipped;
    char   out_path[BLD_PATH_CAP];
    char   out_dir[BLD_PATH_CAP];
    char   app_name[128];
    char   error[512];
    uint32_t shaders_compiled;
    uint32_t chunks_built;
    uint32_t chunks_skipped;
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

static uint8_t *bld_read_file_all(const char *path, size_t max_bytes, size_t *out_len) {
    if (out_len) *out_len = 0u;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0L || (size_t)sz > max_bytes) { fclose(fp); return NULL; }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = (sz > 0L) ? fread(buf, 1u, (size_t)sz, fp) : 0u;
    fclose(fp);
    buf[rd] = '\0';
    if (out_len) *out_len = rd;
    return buf;
}

static bool bld_file_contains(const char *path, const char *needle) {
    size_t len = 0u;
    uint8_t *buf = bld_read_file_all(path, 2u * 1024u * 1024u, &len);
    if (!buf) return false;
    bool found = (strstr((const char *)buf, needle) != NULL);
    free(buf);
    return found;
}

static bool bld_copy_file(const char *src, const char *dst) {
    struct stat ss, sd;
    if (stat(src, &ss) != 0) return false;
    if (stat(dst, &sd) == 0) {
        if (ss.st_dev == sd.st_dev && ss.st_ino == sd.st_ino) return true;
        int64_t ms = (int64_t)ss.st_mtim.tv_sec * 1000000000LL + (int64_t)ss.st_mtim.tv_nsec;
        int64_t md = (int64_t)sd.st_mtim.tv_sec * 1000000000LL + (int64_t)sd.st_mtim.tv_nsec;
        if (md >= ms) return true;
    }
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
    snprintf(cand, sizeof(cand), "%.900s/build", dir);
    if (bld_dir_exists(cand)) snprintf(sdk->build_inc, sizeof(sdk->build_inc), "%s", cand);

    snprintf(cand, sizeof(cand), "%.900s/build/libigni.a", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->lib_file, sizeof(sdk->lib_file), "%s", cand);
    } else {
        snprintf(cand, sizeof(cand), "%.900s/lib/libigni.a", dir);
        if (bld_file_exists(cand)) {
            snprintf(sdk->lib_file, sizeof(sdk->lib_file), "%s", cand);
        } else {
            char c_lib[BLD_PATH_CAP], n_lib[BLD_PATH_CAP];
            snprintf(c_lib, sizeof(c_lib), "%.900s/build/libigni_core.a", dir);
            snprintf(n_lib, sizeof(n_lib), "%.900s/build/libigni_native.a", dir);
            if (bld_file_exists(c_lib) && bld_file_exists(n_lib)) {
                snprintf(sdk->core_lib, sizeof(sdk->core_lib), "%s", c_lib);
                snprintf(sdk->native_lib, sizeof(sdk->native_lib), "%s", n_lib);
            }
        }
    }

    static const char *const k_wb_objs[4] = {
        "build/ig_workbench_ui.o",
        "build/clang/tools/ig_workbench_ui.o",
        "build/gcc/tools/ig_workbench_ui.o",
        "lib/ig_workbench_ui.o"
    };
    for (int i = 0; i < 4; i++) {
        snprintf(cand, sizeof(cand), "%.850s/%s", dir, k_wb_objs[i]);
        if (bld_file_exists(cand)) { snprintf(sdk->wb_ui_obj, sizeof(sdk->wb_ui_obj), "%s", cand); break; }
    }
    snprintf(cand, sizeof(cand), "%.850s/src/workbench/ig_workbench_ui.c", dir);
    if (bld_file_exists(cand)) snprintf(sdk->wb_ui_src, sizeof(sdk->wb_ui_src), "%s", cand);

    /* Locate non-LTO WASM SDK objects & LTO WASM objects + optional PIC archives */
    static const char *const k_dev_dirs[2] = { "build/wasm/sdk", "share/igni/wasm" };
    for (int i = 0; i < 2; i++) {
        snprintf(cand, sizeof(cand), "%.800s/%s/wasm_core_unity.o", dir, k_dev_dirs[i]);
        if (bld_file_exists(cand)) {
            snprintf(sdk->wasm_dev_dir, sizeof(sdk->wasm_dev_dir), "%.800s/%s", dir, k_dev_dirs[i]);
            snprintf(cand, sizeof(cand), "%.850s/libigni_wasm_pic.a", sdk->wasm_dev_dir);
            if (bld_file_exists(cand)) snprintf(sdk->wasm_dev_pic, sizeof(sdk->wasm_dev_pic), "%s", cand);
            break;
        }
    }
    snprintf(cand, sizeof(cand), "%.800s/build/wasm/wasm_core_unity.o", dir);
    if (bld_file_exists(cand)) {
        snprintf(sdk->wasm_lto_dir, sizeof(sdk->wasm_lto_dir), "%.800s/build/wasm", dir);
        snprintf(cand, sizeof(cand), "%.850s/libigni_wasm_pic.a", sdk->wasm_lto_dir);
        if (bld_file_exists(cand)) snprintf(sdk->wasm_lto_pic, sizeof(sdk->wasm_lto_pic), "%s", cand);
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

static int64_t bld_max_ext_mtime(const char *dir, const char *ext) {
    int64_t best = -1;
    DIR *dp = opendir(dir);
    if (!dp) return best;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.' || !bld_has_ext(de->d_name, ext)) continue;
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

static int64_t bld_max_hdr_mtime(const char *dir) {
    return bld_max_ext_mtime(dir, ".h");
}

static int64_t bld_max_tree_mtime(const char *dir, const char *ext,
                                  const char *skip1, const char *skip2, int depth) {
    if (!dir || !dir[0] || depth > 8) return -1;
    int64_t best = -1;
    DIR *dp = opendir(dir);
    if (!dp) return best;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char full[BLD_PATH_CAP];
        int n = snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if ((skip1 && strcmp(de->d_name, skip1) == 0) ||
                (skip2 && strcmp(de->d_name, skip2) == 0)) continue;
            int64_t sub = bld_max_tree_mtime(full, ext, skip1, skip2, depth + 1);
            if (sub > best) best = sub;
        } else if (S_ISREG(st.st_mode) && bld_has_ext(de->d_name, ext)) {
            int64_t m = (int64_t)st.st_mtim.tv_sec * 1000000000LL + (int64_t)st.st_mtim.tv_nsec;
            if (m > best) best = m;
        }
    }
    closedir(dp);
    return best;
}

static bool bld_check_inrepo_native_sdk_fresh(const bld_sdk_t *sdk, bool is_native, bool uses_wb,
                                              char *err_buf, size_t err_cap) {
    if (!sdk || !sdk->root[0]) return true;
    char core_src_dir[BLD_PATH_CAP], be_src_dir[BLD_PATH_CAP], inc_igni_dir[BLD_PATH_CAP];
    snprintf(core_src_dir, sizeof(core_src_dir), "%.900s/src/core", sdk->root);
    snprintf(be_src_dir,   sizeof(be_src_dir),   "%.900s/src/backends", sdk->root);
    snprintf(inc_igni_dir, sizeof(inc_igni_dir), "%.900s/include/igni", sdk->root);
    if (!bld_dir_exists(core_src_dir) || !bld_dir_exists(be_src_dir)) return true;

    int64_t core_hdr_newest = bld_max_tree_mtime(inc_igni_dir, ".h", "backends", "workbench", 0);
    int64_t all_hdr_newest  = bld_max_tree_mtime(inc_igni_dir, ".h", "wasm", "workbench", 0);

    if (is_native) {
        int64_t core_newest = core_hdr_newest;
        int64_t m = bld_max_ext_mtime(core_src_dir, ".c");
        if (m > core_newest) core_newest = m;
        m = bld_max_ext_mtime(core_src_dir, ".h");
        if (m > core_newest) core_newest = m;

        int64_t be_newest = all_hdr_newest;
        m = bld_max_tree_mtime(be_src_dir, ".c", "wasm", NULL, 0);
        if (m > be_newest) be_newest = m;
        m = bld_max_tree_mtime(be_src_dir, ".h", "wasm", NULL, 0);
        if (m > be_newest) be_newest = m;

        int64_t all_newest = core_newest > be_newest ? core_newest : be_newest;
        if (sdk->lib_file[0]) {
            int64_t lib_m = bld_mtime_ns(sdk->lib_file);
            if (all_newest > 0 && lib_m < all_newest) {
                snprintf(err_buf, err_cap,
                         "in-repo build/libigni.a is stale — run 'make build/libigni.a' first");
                return false;
            }
        } else if (sdk->core_lib[0] && sdk->native_lib[0]) {
            int64_t cm = bld_mtime_ns(sdk->core_lib);
            int64_t nm = bld_mtime_ns(sdk->native_lib);
            if ((core_newest > 0 && cm < core_newest) || (be_newest > 0 && nm < be_newest)) {
                snprintf(err_buf, err_cap,
                         "in-repo build/libigni.a is stale — run 'make build/libigni.a' first");
                return false;
            }
        }
    }

    if (uses_wb && sdk->wb_ui_obj[0]) {
        char wb_src_dir[BLD_PATH_CAP], wb_inc_dir[BLD_PATH_CAP];
        snprintf(wb_src_dir, sizeof(wb_src_dir), "%.900s/src/workbench", sdk->root);
        snprintf(wb_inc_dir, sizeof(wb_inc_dir), "%.900s/include/igni/workbench", sdk->root);
        int64_t wb_newest = core_hdr_newest;
        int64_t m = bld_max_ext_mtime(wb_inc_dir, ".h");
        if (m > wb_newest) wb_newest = m;
        m = bld_max_ext_mtime(wb_src_dir, ".c");
        if (m > wb_newest) wb_newest = m;
        m = bld_max_ext_mtime(wb_src_dir, ".h");
        if (m > wb_newest) wb_newest = m;
        int64_t wb_m = bld_mtime_ns(sdk->wb_ui_obj);
        if (wb_newest > 0 && wb_m < wb_newest) {
            snprintf(err_buf, err_cap,
                     "in-repo ig_workbench_ui.o is stale — run 'make bin/igni' first");
            return false;
        }
    }
    return true;
}

static bool bld_check_inrepo_wasm_sdk_fresh(const bld_sdk_t *sdk, const char *wasm_obj_dir,
                                            char *err_buf, size_t err_cap) {
    if (!sdk || !sdk->root[0] || !wasm_obj_dir || !wasm_obj_dir[0]) return true;
    char core_src_dir[BLD_PATH_CAP], wasm_src_dir[BLD_PATH_CAP];
    snprintf(core_src_dir, sizeof(core_src_dir), "%.900s/src/core", sdk->root);
    snprintf(wasm_src_dir, sizeof(wasm_src_dir), "%.900s/src/backends/wasm", sdk->root);
    if (!bld_dir_exists(core_src_dir) || !bld_dir_exists(wasm_src_dir)) return true;

    char core_inc_dir[BLD_PATH_CAP], wasm_inc_dir[BLD_PATH_CAP];
    snprintf(core_inc_dir, sizeof(core_inc_dir), "%.900s/include/igni/core", sdk->root);
    snprintf(wasm_inc_dir, sizeof(wasm_inc_dir), "%.900s/include/igni/backends/wasm", sdk->root);

    int64_t hdr_newest = bld_max_ext_mtime(core_inc_dir, ".h");
    int64_t core_newest = hdr_newest;
    int64_t m = bld_max_ext_mtime(core_src_dir, ".c");
    if (m > core_newest) core_newest = m;
    char core_base_c[BLD_PATH_CAP], ig_wasm_c[BLD_PATH_CAP];
    snprintf(core_base_c, sizeof(core_base_c), "%.900s/wasm_core_base.c", wasm_src_dir);
    snprintf(ig_wasm_c,   sizeof(ig_wasm_c),   "%.900s/ig_wasm.c",        wasm_src_dir);
    m = bld_mtime_ns(core_base_c);
    if (m > core_newest) core_newest = m;

    int64_t be_newest = hdr_newest;
    m = bld_max_ext_mtime(wasm_inc_dir, ".h");
    if (m > be_newest) be_newest = m;
    m = bld_mtime_ns(ig_wasm_c);
    if (m > be_newest) be_newest = m;

    char core_obj[BLD_PATH_CAP], be_obj[BLD_PATH_CAP];
    snprintf(core_obj, sizeof(core_obj), "%.900s/wasm_core_unity.o", wasm_obj_dir);
    snprintf(be_obj,   sizeof(be_obj),   "%.900s/wasm_backend.o",    wasm_obj_dir);
    int64_t core_m = bld_mtime_ns(core_obj);
    int64_t be_m   = bld_mtime_ns(be_obj);
    if ((core_newest > 0 && core_m < core_newest) || (be_newest > 0 && be_m < be_newest)) {
        snprintf(err_buf, err_cap,
                 "in-repo WASM SDK objects are stale — run 'make wasm-sdk-objs' first");
        return false;
    }
    return true;
}

static bool bld_dir_headers_contain(const char *dir, const char *needle) {
    DIR *dp = opendir(dir);
    if (!dp) return false;
    struct dirent *de;
    bool hit = false;
    while (!hit && (de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.' || !bld_has_ext(de->d_name, ".h")) continue;
        char full[BLD_PATH_CAP];
        int n = snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        if (n > 0 && (size_t)n < sizeof(full) && bld_file_contains(full, needle)) hit = true;
    }
    closedir(dp);
    return hit;
}

static bool bld_project_uses_workbench(const char *proj_dir, const bld_paths_t *srcs) {
    static const char *const k_inc = "igni/workbench/ig_workbench.h";
    for (size_t i = 0u; i < srcs->count; i++) {
        if (bld_file_contains(srcs->items[i], k_inc)) return true;
    }
    if (bld_dir_headers_contain(proj_dir, k_inc)) return true;
    char sd[BLD_PATH_CAP];
    snprintf(sd, sizeof(sd), "%.900s/src", proj_dir);
    return bld_dir_exists(sd) && bld_dir_headers_contain(sd, k_inc);
}

#include "igni_build_mod_wrap.h"

static bool bld_discover_sources(const char *input, bld_target_t target,
                                 char *proj_dir, size_t proj_cap,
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

    bool found_mod_entry = false;
    if (target == BLD_TARGET_MOD) {
        bld_paths_t all_c;
        all_c.count = 0u;
        bld_scan_ext(proj_dir, ".c", true, &all_c);
        for (size_t i = 0u; i < all_c.count && srcs->count == 0u; i++) {
            if (bld_has_ext(all_c.items[i], "_mod.c")) {
                memcpy(srcs->items[srcs->count++], all_c.items[i], BLD_PATH_CAP);
                found_mod_entry = true;
            }
        }
        for (size_t i = 0u; i < all_c.count && srcs->count == 0u; i++) {
            if (bld_file_contains(all_c.items[i], "ig_workbench_entry")) {
                memcpy(srcs->items[srcs->count++], all_c.items[i], BLD_PATH_CAP);
                found_mod_entry = true;
            }
        }
    }
    if (srcs->count == 0u) {
        char main_c[BLD_PATH_CAP];
        snprintf(main_c, sizeof(main_c), "%s/main.c", proj_dir);
        if (bld_file_exists(main_c)) {
            snprintf(srcs->items[srcs->count++], BLD_PATH_CAP, "%s", main_c);
            if (target == BLD_TARGET_MOD && !found_mod_entry) {
                bld_paths_t sibs;
                sibs.count = 0u;
                bld_scan_ext(proj_dir, ".c", true, &sibs);
                for (size_t i = 0u; i < sibs.count && srcs->count < BLD_MAX_SRCS; i++) {
                    if (strcmp(sibs.items[i], main_c) == 0) continue;
                    if (bld_has_ext(sibs.items[i], "_mod.c")) continue;
                    if (bld_src_has_ident(sibs.items[i], "ig_workbench_entry")) continue;
                    bool has_main = false, ta = false;
                    bld_detect_main_arity(sibs.items[i], &has_main, &ta);
                    if (has_main) continue;
                    memcpy(srcs->items[srcs->count++], sibs.items[i], BLD_PATH_CAP);
                }
            }
        }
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

static bool bld_compile_project_shaders(const char *proj_dir, const bld_sdk_t *sdk,
                                        const bld_opts_t *opts,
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
    bool have_glslc = (opts->target != BLD_TARGET_WASM) && bld_find_in_path("glslc", NULL, 0u);
    bool in_sdk = false;
    if (sdk->build_inc[0]) {
        char rp[PATH_MAX], rs[PATH_MAX];
        if (realpath(proj_dir, rp) && realpath(sdk->root, rs)) {
            size_t sl = strlen(rs);
            if (strncmp(rp, rs, sl) == 0 && (rp[sl] == '/' || rp[sl] == '\0')) in_sdk = true;
        }
    }

    for (size_t i = 0u; i < frags.count; i++) {
        const char *frag = frags.items[i];
        const char *base = strrchr(frag, '/');
        base = base ? base + 1 : frag;
        char stem[128];
        snprintf(stem, sizeof(stem), "%s", base);
        char *dot = strrchr(stem, '.');
        if (dot) *dot = '\0';

        char out_h[BLD_PATH_CAP];
        snprintf(out_h, sizeof(out_h), "%.880s/%.120s.h", out_dir, stem);

        int64_t mf = bld_mtime_ns(frag);
        int64_t mh = bld_mtime_ns(out_h);
        /* For in-SDK apps without an app-local build/shaders/<stem>.h yet, reuse an up-to-date
         * repo SDK build/shaders/<stem>.h; external apps and modified shaders always emit locally. */
        if (in_sdk && !opts->force && mh <= 0 && sdk->build_inc[0]) {
            char sdk_h[BLD_PATH_CAP];
            snprintf(sdk_h, sizeof(sdk_h), "%.880s/shaders/%.120s.h", sdk->build_inc, stem);
            int64_t msh = bld_mtime_ns(sdk_h);
            bool sdk_need_spv = have_glslc && msh > 0 && bld_file_contains(sdk_h, "Vulkan SPIR-V skipped");
            if (!sdk_need_spv && msh >= mf && msh > 0) {
                if (msh > *max_hdr_m) *max_hdr_m = msh;
                continue;
            }
        }

        if (!*has_shader_dir) {
            if (!bld_mkdir_p(out_dir)) {
                snprintf(err_buf, err_cap, "failed to create shader output dir: %.400s", out_dir);
                return false;
            }
            *has_shader_dir = true;
        }

        char pfx[128];
        bld_sanitize_ident(stem, pfx, sizeof(pfx));

        bool need_spv_upgrade = have_glslc && mh > 0 && bld_file_contains(out_h, "Vulkan SPIR-V skipped");
        if (!opts->force && !need_spv_upgrade && mh >= mf && mh > 0) {
            if (mh > *max_hdr_m) *max_hdr_m = mh;
            continue;
        }

        bool wasm_from_glsl = bld_file_contains(frag, "@igni: wasm-from-glsl");
        if (opts->verbose) {
            fprintf(stderr, "[igni build] shader compile %s -> %s (prefix=%s%s%s)\n",
                    frag, out_h, pfx,
                    wasm_from_glsl ? ", --wasm-from-glsl" : "",
                    have_glslc ? "" : ", --no-spv");
        }

        char *av[12];
        int ac = 0;
        av[ac++] = (char *)"igni";
        av[ac++] = (char *)"compile";
        av[ac++] = (char *)frag;
        av[ac++] = (char *)"--out";
        av[ac++] = out_h;
        av[ac++] = (char *)"--prefix";
        av[ac++] = pfx;
        if (wasm_from_glsl) av[ac++] = (char *)"--wasm-from-glsl";
        if (!have_glslc)    av[ac++] = (char *)"--no-spv";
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

/* ==================== Incremental .d Depfile & WASM Import Section Parser ==================== */

static bool bld_depfile_uptodate(const char *dep_path, const char *obj_path) {
    int64_t om = bld_mtime_ns(obj_path);
    if (om <= 0) return false;
    size_t len = 0u;
    uint8_t *raw = bld_read_file_all(dep_path, 2u * 1024u * 1024u, &len);
    if (!raw) return false;

    const char *p = (const char *)raw;
    const char *end = p + len;
    /* Skip target up to unescaped ':' */
    while (p < end) {
        if (*p == '\\' && p + 1 < end) { p += 2; continue; }
        if (*p == ':') { p++; break; }
        p++;
    }
    if (p >= end) { free(raw); return false; }

    bool ok = true;
    char tok[BLD_PATH_CAP];
    while (p < end && ok) {
        while (p < end) {
            if (*p == '\\' && p + 1 < end && (p[1] == '\n' || (p[1] == '\r' && p + 2 < end && p[2] == '\n'))) {
                p += (p[1] == '\r') ? 3 : 2;
            } else if (isspace((unsigned char)*p)) {
                p++;
            } else {
                break;
            }
        }
        if (p >= end) break;
        size_t n = 0u;
        while (p < end && !isspace((unsigned char)*p)) {
            if (*p == '\\' && p + 1 < end && (p[1] == '\n' || p[1] == '\r')) break;
            if (*p == '\\' && p + 1 < end && (p[1] == ' ' || p[1] == '#' || p[1] == '\\')) p++;
            else if (*p == '$' && p + 1 < end && p[1] == '$') p++;
            if (n + 1u < sizeof(tok)) tok[n++] = *p;
            p++;
        }
        tok[n] = '\0';
        if (n > 0u) {
            int64_t dm = bld_mtime_ns(tok);
            if (dm < 0 || dm > om) ok = false;
        }
    }
    free(raw);
    return ok;
}

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} bld_symlist_t;

static void bld_symlist_free(bld_symlist_t *sl) {
    for (size_t i = 0u; i < sl->count; i++) free(sl->items[i]);
    free(sl->items);
    sl->items = NULL;
    sl->count = sl->cap = 0u;
}

static bool bld_symlist_add(bld_symlist_t *sl, const char *s, size_t n) {
    if (!s || n == 0u) return true;
    for (size_t i = 0u; i < sl->count; i++) {
        if (strlen(sl->items[i]) == n && memcmp(sl->items[i], s, n) == 0) return true;
    }
    if (sl->count >= sl->cap) {
        size_t nc = sl->cap ? sl->cap * 2u : 64u;
        char **ni = (char **)realloc(sl->items, nc * sizeof(char *));
        if (!ni) return false;
        sl->items = ni;
        sl->cap   = nc;
    }
    char *cp = (char *)malloc(n + 1u);
    if (!cp) return false;
    memcpy(cp, s, n);
    cp[n] = '\0';
    sl->items[sl->count++] = cp;
    return true;
}

static int bld_cmp_cstr_ptr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static bool bld_wasm_uleb(const uint8_t *b, size_t len, size_t *pos, uint32_t *out) {
    uint32_t v = 0u;
    unsigned sh = 0u;
    while (*pos < len && sh < 35u) {
        uint8_t x = b[(*pos)++];
        if (sh == 28u && (x & 0xF0u) != 0u) return false;
        v |= (uint32_t)(x & 0x7fu) << sh;
        if ((x & 0x80u) == 0u) { *out = v; return true; }
        sh += 7u;
    }
    return false;
}

static bool bld_wasm_skip_limits(const uint8_t *b, size_t len, size_t *pos) {
    if (*pos >= len) return false;
    uint8_t fl = b[(*pos)++];
    uint32_t d = 0u;
    if (!bld_wasm_uleb(b, len, pos, &d)) return false;
    return ((fl & 1u) == 0u) || bld_wasm_uleb(b, len, pos, &d);
}

static bool bld_is_js_host_sym(const char *s, size_t n) {
    if (n >= 11u && memcmp(s, "ig_wasm_js_", 11u) == 0) return true;
    if (n >= 10u && memcmp(s, "ig_studio_", 10u) == 0)  return true;
    static const char *const k_skip[] = {
        "memory", "__indirect_function_table", "__stack_pointer",
        "__memory_base", "__table_base",
        "ig_wasm_sinf", "ig_wasm_cosf", "ig_wasm_atan2f", "ig_wasm_expf", "ig_wasm_powf"
    };
    for (size_t i = 0u; i < sizeof(k_skip) / sizeof(k_skip[0]); i++) {
        if (strlen(k_skip[i]) == n && memcmp(s, k_skip[i], n) == 0) return true;
    }
    return false;
}

static bool bld_wasm_parse_imports(const char *wasm_path, bld_symlist_t *syms) {
    size_t len = 0u;
    uint8_t *buf = bld_read_file_all(wasm_path, 32u * 1024u * 1024u, &len);
    if (!buf || len < 8u || memcmp(buf, "\0asm\1\0\0\0", 8u) != 0) {
        free(buf);
        return false;
    }
    size_t pos = 8u;
    bool ok = true;
    while (pos < len && ok) {
        uint8_t sec_id = buf[pos++];
        uint32_t sec_sz = 0u;
        if (!bld_wasm_uleb(buf, len, &pos, &sec_sz) || sec_sz > len - pos) { ok = false; break; }
        size_t sec_end = pos + (size_t)sec_sz;
        if (sec_id == 2u) {
            uint32_t cnt = 0u;
            if (!bld_wasm_uleb(buf, sec_end, &pos, &cnt)) { ok = false; break; }
            for (uint32_t i = 0u; i < cnt && ok; i++) {
                uint32_t ml = 0u, nl = 0u, idx = 0u;
                if (!bld_wasm_uleb(buf, sec_end, &pos, &ml) || ml > sec_end - pos) { ok = false; break; }
                const char *mp = (const char *)(buf + pos); pos += ml;
                if (!bld_wasm_uleb(buf, sec_end, &pos, &nl) || nl > sec_end - pos) { ok = false; break; }
                const char *np = (const char *)(buf + pos); pos += nl;
                if (pos >= sec_end) { ok = false; break; }
                uint8_t kind = buf[pos++];
                if (kind == 0u)      ok = bld_wasm_uleb(buf, sec_end, &pos, &idx);
                else if (kind == 1u) ok = (pos < sec_end) && (++pos, bld_wasm_skip_limits(buf, sec_end, &pos));
                else if (kind == 2u) ok = bld_wasm_skip_limits(buf, sec_end, &pos);
                else if (kind == 3u) { ok = (pos + 2u <= sec_end); pos += 2u; }
                else if (kind == 4u) ok = (pos < sec_end) && (++pos, bld_wasm_uleb(buf, sec_end, &pos, &idx));
                else ok = false;
                if (!ok) break;
                bool is_env = (ml == 3u && memcmp(mp, "env", 3u) == 0 && (kind == 0u || kind == 3u));
                bool is_got = (ml == 8u && memcmp(mp, "GOT.func", 8u) == 0) ||
                              (ml == 7u && memcmp(mp, "GOT.mem", 7u) == 0);
                if ((is_env || is_got) && !bld_is_js_host_sym(np, nl)) {
                    if (!bld_symlist_add(syms, np, nl)) ok = false;
                }
            }
            break;
        }
        pos = sec_end;
    }
    free(buf);
    return ok;
}

static void bld_symlist_load_file(const char *path, bld_symlist_t *syms) {
    size_t len = 0u;
    uint8_t *buf = bld_read_file_all(path, 512u * 1024u, &len);
    if (!buf) return;
    const char *p = (const char *)buf;
    const char *end = p + len;
    while (p < end) {
        while (p < end && isspace((unsigned char)*p)) p++;
        if (p < end && *p == '#') { while (p < end && *p != '\n') p++; continue; }
        const char *s = p;
        while (p < end && !isspace((unsigned char)*p)) p++;
        size_t n = (size_t)(p - s);
        if (n > 20u && memcmp(s, "--export-if-defined=", 20u) == 0) { s += 20u; n -= 20u; }
        else if (n > 9u && memcmp(s, "--export=", 9u) == 0)         { s += 9u;  n -= 9u;  }
        if (n > 0u) (void)bld_symlist_add(syms, s, n);
    }
    free(buf);
}

static void bld_compute_cache_dir(const bld_sdk_t *sdk, const char *proj_dir,
                                  const char *app_stem, const char *cfg,
                                  char *out, size_t cap) {
    char rp[PATH_MAX], rs[PATH_MAX];
    bool in_sdk = false;
    if (sdk->build_inc[0] && realpath(proj_dir, rp) && realpath(sdk->root, rs)) {
        size_t sl = strlen(rs);
        if (strncmp(rp, rs, sl) == 0 && (rp[sl] == '/' || rp[sl] == '\0')) in_sdk = true;
    }
    if (in_sdk) {
        snprintf(out, cap, "%.700s/igni_cache/%.120s/%.32s", sdk->build_inc, app_stem, cfg);
    } else {
        snprintf(out, cap, "%.700s/build/igni_cache/%.120s/%.32s", proj_dir, app_stem, cfg);
    }
}

static void bld_chunk_name_from_src(const char *csrc, char *out, size_t cap) {
    const char *cb = strrchr(csrc, '/');
    cb = cb ? cb + 1 : csrc;
    char cstem[128];
    snprintf(cstem, sizeof(cstem), "%s", cb);
    char *dot = strrchr(cstem, '.');
    if (dot) *dot = '\0';
    const char *cname = (strncmp(cstem, "chunk_", 6u) == 0 && cstem[6]) ? (cstem + 6) : cstem;
    snprintf(out, cap, "%s", cname);
}

static bool bld_chunk_name_active(const bld_paths_t *chunk_srcs, const char *name, size_t nlen) {
    if (!chunk_srcs || nlen == 0u) return false;
    for (size_t i = 0u; i < chunk_srcs->count; i++) {
        char cname[128];
        bld_chunk_name_from_src(chunk_srcs->items[i], cname, sizeof(cname));
        if (strlen(cname) == nlen && memcmp(cname, name, nlen) == 0) return true;
    }
    return false;
}

static void bld_prune_orphan_chunks_in_dir(const char *dir, const bld_paths_t *chunk_srcs) {
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        const char *fn = de->d_name;
        if (strncmp(fn, "chunk_", 6u) != 0) continue;
        size_t flen = strlen(fn);
        if (flen <= 8u) continue;
        if (strcmp(fn + flen - 2u, ".o") != 0 && strcmp(fn + flen - 2u, ".d") != 0) continue;
        if (!bld_chunk_name_active(chunk_srcs, fn + 6, flen - 8u)) {
            char full[BLD_PATH_CAP];
            snprintf(full, sizeof(full), "%.900s/%.110s", dir, fn);
            (void)unlink(full);
        }
    }
    closedir(dp);
}

static void bld_prune_orphan_chunks(const char *cache_parent, const char *chunks_out_dir,
                                    const char *app_stem, const bld_paths_t *chunk_srcs) {
    DIR *dp = opendir(cache_parent);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            if (strncmp(de->d_name, "wasm_", 5u) != 0) continue;
            char sub[BLD_PATH_CAP];
            snprintf(sub, sizeof(sub), "%.900s/%.110s", cache_parent, de->d_name);
            if (bld_dir_exists(sub)) bld_prune_orphan_chunks_in_dir(sub, chunk_srcs);
        }
        closedir(dp);
    }

    if (chunks_out_dir && chunks_out_dir[0] && app_stem && app_stem[0] && bld_dir_exists(chunks_out_dir)) {
        char pfx[160];
        snprintf(pfx, sizeof(pfx), "%.140s_", app_stem);
        size_t plen = strlen(pfx);
        DIR *odp = opendir(chunks_out_dir);
        if (odp) {
            struct dirent *de;
            while ((de = readdir(odp)) != NULL) {
                const char *fn = de->d_name;
                if (strncmp(fn, pfx, plen) != 0) continue;
                size_t flen = strlen(fn);
                if (flen <= plen + 5u || strcmp(fn + flen - 5u, ".wasm") != 0) continue;
                if (!bld_chunk_name_active(chunk_srcs, fn + plen, flen - plen - 5u)) {
                    char full[BLD_PATH_CAP];
                    snprintf(full, sizeof(full), "%.900s/%.110s", chunks_out_dir, fn);
                    (void)unlink(full);
                }
            }
            closedir(odp);
        }
    }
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
        static const char *const k_host_js_mods[4] = {
            "igni_host.js",
            "igni_webgpu.js",
            "igni_webgl2.js",
            "igni_web_os.js"
        };
        char host_dir[BLD_PATH_CAP];
        bld_dirname(sdk->wasm_host_js, host_dir, sizeof(host_dir));
        for (int i = 0; i < 4; i++) {
            char src[BLD_PATH_CAP];
            snprintf(src, sizeof(src), "%.850s/%s", host_dir, k_host_js_mods[i]);
            snprintf(dst, sizeof(dst), "%.850s/%s", out_dir, k_host_js_mods[i]);
            if (bld_file_exists(src)) {
                (void)bld_copy_file(src, dst);
            }
        }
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

static void bld_run_wasm_opt(const char *wasm_path) {
    if (!bld_find_in_path("wasm-opt", NULL, 0u)) return;
    char opt_tmp[BLD_PATH_CAP];
    snprintf(opt_tmp, sizeof(opt_tmp), "%.950s.opt", wasm_path);
    char *oav[] = {
        (char *)"wasm-opt", (char *)"-Oz",
        (char *)"--enable-bulk-memory", (char *)"--enable-sign-ext",
        (char *)"--enable-nontrapping-float-to-int", (char *)"--enable-mutable-globals",
        (char *)"--enable-multivalue", (char *)"--enable-reference-types",
        (char *)wasm_path, (char *)"-o", opt_tmp, NULL
    };
    if (bld_exec_tool(oav, true, NULL, 0u) == 0) (void)rename(opt_tmp, wasm_path);
    else (void)unlink(opt_tmp);
}

static void bld_push_common_incs(bld_argv_t *a, const bld_sdk_t *sdk, const bld_opts_t *opts,
                                 bool has_sh_dir, const char *build_inc, const char *sh_inc) {
    if (has_sh_dir) {
        bld_argv_push_fmt(a, "-I", build_inc);
        bld_argv_push_fmt(a, "-I", sh_inc);
    }
    for (size_t i = 0u; i < opts->extra_inc_count; i++) {
        bld_argv_push_fmt(a, "-I", opts->extra_incs[i]);
    }
    if (sdk->inc_dir[0]) {
        char core_inc[BLD_PATH_CAP];
        snprintf(core_inc, sizeof(core_inc), "%.900s/igni/core", sdk->inc_dir);
        bld_argv_push_fmt(a, "-I", sdk->inc_dir);
        bld_argv_push_fmt(a, "-I", core_inc);
    }
    if (sdk->build_inc[0]) bld_argv_push_fmt(a, "-I", sdk->build_inc);
}

static int bld_wasm_compile_tu(const char *clang, const char *src, const char *obj, const char *dep,
                               bool is_chunk, bool release, bool use_lto,
                               const bld_sdk_t *sdk, const bld_opts_t *opts,
                               bool has_sh_dir, const char *build_inc, const char *sh_inc,
                               char *err_buf, size_t err_cap) {
    bld_argv_t cc;
    memset(&cc, 0, sizeof(cc));
    static const char *const k_wcc[] = {
        "--target=wasm32", "-std=c11",
        "-ffunction-sections", "-fdata-sections", "-fmerge-all-constants",
        "-nostdlib", "-fno-builtin", "-ffreestanding"
    };
    bld_argv_push(&cc, clang);
    bld_argv_push_many(&cc, k_wcc, sizeof(k_wcc) / sizeof(k_wcc[0]));
    bld_argv_push(&cc, release ? "-Oz" : "-O1");
    if (use_lto) bld_argv_push(&cc, "-flto");
    if (is_chunk) { bld_argv_push(&cc, "-fPIC"); bld_argv_push(&cc, "-fvisibility=hidden"); }
    bld_argv_push_fmt(&cc, "-I", sdk->wasm_libc_inc);
    bld_push_common_incs(&cc, sdk, opts, has_sh_dir, build_inc, sh_inc);
    bld_argv_push(&cc, "-MMD");
    bld_argv_push(&cc, "-MF");
    bld_argv_push(&cc, dep);
    bld_argv_push(&cc, "-c");
    bld_argv_push(&cc, src);
    bld_argv_push(&cc, "-o");
    bld_argv_push(&cc, obj);
    if (opts->verbose) bld_argv_print(&cc, stderr);
    char cerr[512];
    int rc = bld_exec_tool(cc.items, opts->json, cerr, sizeof(cerr));
    bld_argv_free(&cc);
    if (rc != 0) {
        snprintf(err_buf, err_cap, "wasm compile failed for %.200s%s%.240s",
                 src, cerr[0] ? ": " : "", cerr);
    }
    return rc;
}

static int bld_run_build(const bld_opts_t *opts, bld_result_t *res) {
    memset(res, 0, sizeof(*res));
    double t0 = bld_now_ms();

    char proj_dir[BLD_PATH_CAP];
    bld_paths_t srcs;
    if (!bld_discover_sources(opts->input_path, opts->target, proj_dir, sizeof(proj_dir),
                              res->app_name, sizeof(res->app_name), &srcs)) {
        snprintf(res->error, sizeof(res->error),
                 "no C source files found in '%s' (expected main.c, *_mod.c, src/*.c, or a .c file)",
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
    } else if (opts->target == BLD_TARGET_MOD) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s.so", proj_dir, res->app_name);
    } else if (opts->target == BLD_TARGET_WASM) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s.wasm", proj_dir, res->app_name);
    } else if (opts->release) {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s-release", proj_dir, res->app_name);
    } else {
        snprintf(res->out_path, sizeof(res->out_path), "%.850s/%.120s", proj_dir, res->app_name);
    }
    bld_dirname(res->out_path, res->out_dir, sizeof(res->out_dir));
    (void)bld_mkdir_p(res->out_dir);

    /* 1. Auto-compile project .frag shaders if present */
    bool has_sh_dir = false;
    int64_t max_in_m = -1;
    if (!bld_compile_project_shaders(proj_dir, &sdk, opts, &has_sh_dir, &max_in_m,
                                     &res->shaders_compiled, res->error, sizeof(res->error))) {
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }

    char build_inc[BLD_PATH_CAP], sh_inc[BLD_PATH_CAP];
    snprintf(build_inc, sizeof(build_inc), "%.900s/build", proj_dir);
    snprintf(sh_inc, sizeof(sh_inc), "%.900s/build/shaders", proj_dir);
    if (!has_sh_dir && bld_dir_exists(sh_inc)) has_sh_dir = true;

    /* 2. Freestanding WASM build (automatic chunk discovery, .d depfiles & import parser) */
    if (opts->target == BLD_TARGET_WASM) {
        const char *wasm_obj_dir = NULL;
        const char *pic_lib      = NULL;
        bool use_lto = false;
        if (opts->release) {
            if (sdk.wasm_lto_dir[0]) {
                wasm_obj_dir = sdk.wasm_lto_dir;
                use_lto      = true;
                pic_lib      = sdk.wasm_lto_pic[0] ? sdk.wasm_lto_pic : sdk.wasm_dev_pic;
            } else if (sdk.wasm_dev_dir[0]) {
                wasm_obj_dir = sdk.wasm_dev_dir;
                pic_lib      = sdk.wasm_dev_pic;
            }
        } else {
            if (sdk.wasm_dev_dir[0]) {
                wasm_obj_dir = sdk.wasm_dev_dir;
                pic_lib      = sdk.wasm_dev_pic[0] ? sdk.wasm_dev_pic : sdk.wasm_lto_pic;
            } else if (sdk.wasm_lto_dir[0]) {
                wasm_obj_dir = sdk.wasm_lto_dir;
                use_lto      = true;
                pic_lib      = sdk.wasm_lto_pic;
            }
        }
        if (!wasm_obj_dir || !sdk.wasm_libc_inc[0]) {
            snprintf(res->error, sizeof(res->error),
                     "WASM SDK objects not found under '%.350s' (run `make wasm-sdk-objs` in Igni)",
                     sdk.root);
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }
        if (!bld_check_inrepo_wasm_sdk_fresh(&sdk, wasm_obj_dir, res->error, sizeof(res->error))) {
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

        /* Derive app_stem from output .wasm filename */
        char app_stem[128];
        {
            const char *b = strrchr(res->out_path, '/');
            b = b ? b + 1 : res->out_path;
            snprintf(app_stem, sizeof(app_stem), "%.127s", b);
            size_t sl = strlen(app_stem);
            if (sl > 5u && strcmp(app_stem + sl - 5u, ".wasm") == 0) app_stem[sl - 5u] = '\0';
        }

        const char *wasm_cfg = opts->release ? "wasm_rel" : "wasm_dev";
        char cache_dir[BLD_PATH_CAP];
        bld_compute_cache_dir(&sdk, proj_dir, app_stem, wasm_cfg, cache_dir, sizeof(cache_dir));
        if (!bld_mkdir_p(cache_dir)) {
            snprintf(res->error, sizeof(res->error), "failed to create %.400s", cache_dir);
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }
        /* Detect dev <-> release switches targeting the same output path so outputs re-link cleanly */
        char prof_file[BLD_PATH_CAP], prof_tag[BLD_PATH_CAP + 48u];
        {
            char cache_parent[BLD_PATH_CAP];
            bld_dirname(cache_dir, cache_parent, sizeof(cache_parent));
            snprintf(prof_file, sizeof(prof_file), "%.900s/last_profile.txt", cache_parent);
            snprintf(prof_tag, sizeof(prof_tag), "%s|%s", wasm_cfg, res->out_path);
        }
        bool prof_switched = false;
        {
            size_t plen = 0u;
            uint8_t *oldp = bld_read_file_all(prof_file, 2048u, &plen);
            if (!oldp || plen != strlen(prof_tag) || memcmp(oldp, prof_tag, plen) != 0) {
                prof_switched = true;
            }
            free(oldp);
        }

        /* 2a. Auto-discover & incrementally build chunk sources */
        bld_paths_t chunk_srcs;
        chunk_srcs.count = 0u;
        {
            char chunks_src_dir[BLD_PATH_CAP];
            snprintf(chunks_src_dir, sizeof(chunks_src_dir), "%.900s/chunks", proj_dir);
            if (bld_dir_exists(chunks_src_dir)) bld_scan_ext(chunks_src_dir, ".c", true, &chunk_srcs);
        }
        char chunks_out_dir[BLD_PATH_CAP];
        snprintf(chunks_out_dir, sizeof(chunks_out_dir), "%.900s/chunks", res->out_dir);
        {
            char cache_parent[BLD_PATH_CAP];
            bld_dirname(cache_dir, cache_parent, sizeof(cache_parent));
            bld_prune_orphan_chunks(cache_parent, chunks_out_dir, app_stem, &chunk_srcs);
        }

        bld_paths_t chunk_wasms;
        chunk_wasms.count = 0u;
        bool has_chunks = (chunk_srcs.count > 0u);
        if (has_chunks) {
            if (!bld_mkdir_p(chunks_out_dir)) {
                snprintf(res->error, sizeof(res->error), "failed to create %.400s", chunks_out_dir);
                res->elapsed_ms = bld_now_ms() - t0;
                return 1;
            }
            int64_t pic_m = (pic_lib && pic_lib[0]) ? bld_mtime_ns(pic_lib) : -1;
            bool chunk_lto = opts->release && use_lto;

            for (size_t i = 0u; i < chunk_srcs.count; i++) {
                const char *csrc = chunk_srcs.items[i];
                char cname[128];
                bld_chunk_name_from_src(csrc, cname, sizeof(cname));

                char c_obj[BLD_PATH_CAP], c_dep[BLD_PATH_CAP], c_wasm[BLD_PATH_CAP];
                snprintf(c_obj, sizeof(c_obj), "%.850s/chunk_%.120s.o", cache_dir, cname);
                snprintf(c_dep, sizeof(c_dep), "%.850s/chunk_%.120s.d", cache_dir, cname);
                snprintf(c_wasm, sizeof(c_wasm), "%.780s/%.100s_%.100s.wasm", chunks_out_dir, app_stem, cname);
                snprintf(chunk_wasms.items[chunk_wasms.count++], BLD_PATH_CAP, "%s", c_wasm);

                bool obj_rebuilt = false;
                if (opts->force || (max_in_m > 0 && bld_mtime_ns(c_obj) < max_in_m) ||
                    !bld_depfile_uptodate(c_dep, c_obj)) {
                    int rc = bld_wasm_compile_tu(clang, csrc, c_obj, c_dep, true, opts->release, chunk_lto,
                                                 &sdk, opts, has_sh_dir, build_inc, sh_inc,
                                                 res->error, sizeof(res->error));
                    if (rc != 0) { res->elapsed_ms = bld_now_ms() - t0; return rc; }
                    obj_rebuilt = true;
                }
                int64_t cm = bld_mtime_ns(c_wasm);
                int64_t om = bld_mtime_ns(c_obj);
                if (!opts->force && !prof_switched && !obj_rebuilt && cm > 0 && cm >= om && (pic_m <= 0 || cm >= pic_m)) {
                    res->chunks_skipped++;
                    continue;
                }

                bld_argv_t cld;
                memset(&cld, 0, sizeof(cld));
                static const char *const k_cld[] = {
                    "--experimental-pic", "--shared", "--no-entry", "--allow-undefined",
                    "--gc-sections", "--strip-all"
                };
                bld_argv_push(&cld, wasm_ld);
                if (need_flavor) { bld_argv_push(&cld, "-flavor"); bld_argv_push(&cld, "wasm"); }
                bld_argv_push_many(&cld, k_cld, sizeof(k_cld) / sizeof(k_cld[0]));
                if (opts->release) {
                    bld_argv_push(&cld, "--compress-relocations");
                    bld_argv_push(&cld, "--merge-data-segments");
                    bld_argv_push(&cld, "-O2");
                    if (chunk_lto) bld_argv_push(&cld, "--lto-O2");
                } else {
                    bld_argv_push(&cld, "-O0");
                }
                bld_argv_push(&cld, c_obj);
                if (pic_lib && pic_lib[0]) bld_argv_push(&cld, pic_lib);
                bld_argv_push(&cld, "-o");
                bld_argv_push(&cld, c_wasm);

                if (opts->verbose) bld_argv_print(&cld, stderr);
                char lerr[512];
                int rc = bld_exec_tool(cld.items, opts->json, lerr, sizeof(lerr));
                bld_argv_free(&cld);
                if (rc != 0) {
                    snprintf(res->error, sizeof(res->error), "wasm chunk link failed for %.180s%s%.240s",
                             c_wasm, lerr[0] ? ": " : "", lerr);
                    res->elapsed_ms = bld_now_ms() - t0;
                    return rc;
                }
                if (opts->release) bld_run_wasm_opt(c_wasm);
                res->chunks_built++;
            }
        }

        /* 2b. Parse chunk WASM Import Sections + auto-discover wasm_exports.rsp -> auto_exports.rsp */
        char rsp_path[BLD_PATH_CAP] = "";
        bool exports_changed = false;
        char proj_wasm_rsp[BLD_PATH_CAP];
        snprintf(proj_wasm_rsp, sizeof(proj_wasm_rsp), "%.900s/wasm_exports.rsp", proj_dir);
        bool has_proj_wasm_rsp   = bld_file_exists(proj_wasm_rsp);
        bool has_explicit_export = (opts->exports_file && opts->exports_file[0] != '\0');
        if (has_explicit_export && !bld_file_exists(opts->exports_file)) {
            snprintf(res->error, sizeof(res->error), "exports file not found: %.400s", opts->exports_file);
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }

        char auto_rsp_cand[BLD_PATH_CAP];
        snprintf(auto_rsp_cand, sizeof(auto_rsp_cand), "%.900s/auto_exports.rsp", cache_dir);

        if (has_chunks || has_proj_wasm_rsp || has_explicit_export) {
            bld_symlist_t syms;
            memset(&syms, 0, sizeof(syms));
            if (has_chunks) {
                (void)bld_symlist_add(&syms, "malloc", 6u);
                for (size_t i = 0u; i < chunk_wasms.count; i++) {
                    if (!bld_wasm_parse_imports(chunk_wasms.items[i], &syms)) {
                        bld_symlist_free(&syms);
                        snprintf(res->error, sizeof(res->error),
                                 "failed to parse WASM imports from %.300s", chunk_wasms.items[i]);
                        res->elapsed_ms = bld_now_ms() - t0;
                        return 1;
                    }
                }
                char proj_exp[BLD_PATH_CAP];
                snprintf(proj_exp, sizeof(proj_exp), "%.900s/chunks/exports.txt", proj_dir);
                if (bld_file_exists(proj_exp)) bld_symlist_load_file(proj_exp, &syms);
            }
            if (has_proj_wasm_rsp)   bld_symlist_load_file(proj_wasm_rsp, &syms);
            if (has_explicit_export) bld_symlist_load_file(opts->exports_file, &syms);

            if (syms.count > 1u) qsort(syms.items, syms.count, sizeof(char *), bld_cmp_cstr_ptr);

            size_t total_len = 0u;
            for (size_t i = 0u; i < syms.count; i++) total_len += strlen(syms.items[i]) + 22u;
            char *rsp_buf = (char *)malloc(total_len + 1u);
            if (!rsp_buf) { bld_symlist_free(&syms); return 1; }
            size_t wp = 0u;
            for (size_t i = 0u; i < syms.count; i++) {
                int n = snprintf(rsp_buf + wp, total_len + 1u - wp, "--export-if-defined=%s\n", syms.items[i]);
                if (n > 0) wp += (size_t)n;
            }
            rsp_buf[wp] = '\0';
            bool any_syms = (syms.count > 0u);
            bld_symlist_free(&syms);

            if (any_syms) {
                snprintf(rsp_path, sizeof(rsp_path), "%s", auto_rsp_cand);
                size_t old_len = 0u;
                uint8_t *old_rsp = bld_read_file_all(rsp_path, 2u * 1024u * 1024u, &old_len);
                if (!old_rsp || old_len != wp || memcmp(old_rsp, rsp_buf, wp) != 0) {
                    exports_changed = true;
                    FILE *fp = fopen(rsp_path, "wb");
                    if (!fp || fwrite(rsp_buf, 1u, wp, fp) != wp || fclose(fp) != 0) {
                        free(old_rsp); free(rsp_buf);
                        snprintf(res->error, sizeof(res->error), "failed to write %.400s", rsp_path);
                        res->elapsed_ms = bld_now_ms() - t0;
                        return 1;
                    }
                }
                free(old_rsp);
            } else if (bld_file_exists(auto_rsp_cand)) {
                (void)unlink(auto_rsp_cand);
                exports_changed = true;
            }
            free(rsp_buf);
        } else if (bld_file_exists(auto_rsp_cand)) {
            (void)unlink(auto_rsp_cand);
            exports_changed = true;
        }

        /* 2c. Incrementally compile main shell sources via .d depfiles */
        bld_paths_t objs;
        objs.count = 0u;
        bool main_obj_rebuilt = false;
        for (size_t i = 0u; i < srcs.count; i++) {
            char obj_path[BLD_PATH_CAP], dep_path[BLD_PATH_CAP];
            snprintf(obj_path, sizeof(obj_path), "%.900s/u_%zu.o", cache_dir, i);
            snprintf(dep_path, sizeof(dep_path), "%.900s/u_%zu.d", cache_dir, i);
            if (opts->force || (max_in_m > 0 && bld_mtime_ns(obj_path) < max_in_m) ||
                !bld_depfile_uptodate(dep_path, obj_path)) {
                int rc = bld_wasm_compile_tu(clang, srcs.items[i], obj_path, dep_path, false,
                                             opts->release, use_lto, &sdk, opts, has_sh_dir,
                                             build_inc, sh_inc, res->error, sizeof(res->error));
                if (rc != 0) { res->elapsed_ms = bld_now_ms() - t0; return rc; }
                main_obj_rebuilt = true;
            }
            snprintf(objs.items[objs.count++], BLD_PATH_CAP, "%s", obj_path);
        }

        /* 2d. Check whether main shell .wasm needs re-linking */
        static const char *const k_sdk_objs[3] = {
            "wasm_libc.o", "wasm_core_unity.o", "wasm_backend.o"
        };
        int64_t out_m = bld_mtime_ns(res->out_path);
        bool need_link = opts->force || prof_switched || out_m <= 0 || main_obj_rebuilt || exports_changed;
        for (size_t i = 0u; !need_link && i < objs.count; i++) {
            if (bld_mtime_ns(objs.items[i]) > out_m) need_link = true;
        }
        for (int i = 0; !need_link && i < 3; i++) {
            char p[BLD_PATH_CAP];
            snprintf(p, sizeof(p), "%.900s/%s", wasm_obj_dir, k_sdk_objs[i]);
            if (bld_mtime_ns(p) > out_m) need_link = true;
        }
        {
            char opt_os[BLD_PATH_CAP];
            snprintf(opt_os, sizeof(opt_os), "%.900s/libigni_wasm_os.a", wasm_obj_dir);
            if (!need_link && bld_mtime_ns(opt_os) > out_m) need_link = true;
        }

        if (need_link) {
            bld_argv_t ld;
            memset(&ld, 0, sizeof(ld));
            bld_argv_push(&ld, wasm_ld);
            if (need_flavor) { bld_argv_push(&ld, "-flavor"); bld_argv_push(&ld, "wasm"); }
            bld_argv_push(&ld, "--no-entry");
            bld_argv_push(&ld, "--allow-undefined");
            bld_argv_push(&ld, "--gc-sections");
            bld_argv_push(&ld, "--strip-all");
            if (opts->release) {
                bld_argv_push(&ld, "--compress-relocations");
                bld_argv_push(&ld, "--merge-data-segments");
                bld_argv_push(&ld, "-O2");
                if (use_lto) bld_argv_push(&ld, "--lto-O2");
            } else {
                bld_argv_push(&ld, "-O0");
            }
            if (rsp_path[0]) {
                bld_argv_push_fmt(&ld, "@", rsp_path);
            }
            if (has_chunks) {
                bld_argv_push(&ld, "--export=__stack_pointer");
                bld_argv_push(&ld, "--export-table");
                bld_argv_push(&ld, "--growable-table");
            }
            bld_argv_push(&ld, "-z");
            bld_argv_push(&ld, "stack-size=1048576");
            bld_argv_push(&ld, has_chunks ? "--initial-memory=33554432" : "--initial-memory=25165824");
            bld_argv_push(&ld, "--max-memory=67108864");

            for (int i = 0; i < 3; i++) {
                char p[BLD_PATH_CAP];
                snprintf(p, sizeof(p), "%.900s/%s", wasm_obj_dir, k_sdk_objs[i]);
                bld_argv_push(&ld, p);
            }
            for (size_t i = 0u; i < objs.count; i++) bld_argv_push(&ld, objs.items[i]);
            {
                char opt_os[BLD_PATH_CAP];
                snprintf(opt_os, sizeof(opt_os), "%.900s/libigni_wasm_os.a", wasm_obj_dir);
                if (bld_file_exists(opt_os)) {
                    bld_argv_push(&ld, opt_os);
                } else {
                    char opt_img[BLD_PATH_CAP];
                    snprintf(opt_img, sizeof(opt_img), "%.900s/wasm_image_load.o", wasm_obj_dir);
                    if (bld_file_exists(opt_img)) bld_argv_push(&ld, opt_img);
                }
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
            if (opts->release) bld_run_wasm_opt(res->out_path);
        }

        if (prof_switched) {
            FILE *pf = fopen(prof_file, "wb");
            if (pf) { (void)fwrite(prof_tag, 1u, strlen(prof_tag), pf); fclose(pf); }
        }
        bld_stage_wasm_assets(&sdk, res->out_dir, res->app_name, res->out_path);
        res->ok         = true;
        res->skipped    = (!need_link && res->chunks_built == 0u && res->shaders_compiled == 0u);
        res->elapsed_ms = bld_now_ms() - t0;
        return 0;
    }

    /* 3. Incremental timestamp check for Native / --mod */
    bool uses_wb = bld_project_uses_workbench(proj_dir, &srcs);
    if (!bld_check_inrepo_native_sdk_fresh(&sdk, opts->target == BLD_TARGET_NATIVE, uses_wb,
                                           res->error, sizeof(res->error))) {
        res->elapsed_ms = bld_now_ms() - t0;
        return 1;
    }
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
    if (opts->target == BLD_TARGET_NATIVE) {
        if (sdk.lib_file[0]) {
            int64_t ml = bld_mtime_ns(sdk.lib_file);
            if (ml > max_in_m) max_in_m = ml;
        } else if (sdk.core_lib[0] && sdk.native_lib[0]) {
            int64_t mc = bld_mtime_ns(sdk.core_lib);
            int64_t mn = bld_mtime_ns(sdk.native_lib);
            if (mc > max_in_m) max_in_m = mc;
            if (mn > max_in_m) max_in_m = mn;
        }
    }
    if (uses_wb && sdk.wb_ui_obj[0]) {
        int64_t mw = bld_mtime_ns(sdk.wb_ui_obj);
        if (mw > max_in_m) max_in_m = mw;
    }

    int64_t out_m = bld_mtime_ns(res->out_path);
    if (!opts->force && out_m > 0 && max_in_m > 0 && out_m >= max_in_m) {
        res->ok         = true;
        res->skipped    = true;
        res->elapsed_ms = bld_now_ms() - t0;
        return 0;
    }

    /* 4. Native / Release / Workbench Module (.so) build */
    const char *cc = getenv("CC");
    if (!cc || !cc[0]) {
        if (bld_find_in_path("clang", NULL, 0u))    cc = "clang";
        else if (bld_find_in_path("gcc", NULL, 0u)) cc = "gcc";
        else                                        cc = "cc";
    }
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

    if (opts->release) {
        bld_argv_push(&cmd, "-Os");
        bld_argv_push(&cmd, strstr(cc, "clang") ? "-flto" : "-flto=auto");
        bld_argv_push(&cmd, "-ffunction-sections");
        bld_argv_push(&cmd, "-fdata-sections");
    } else {
        bld_argv_push(&cmd, "-O0");
        bld_argv_push(&cmd, "-g");
    }
    if (opts->target == BLD_TARGET_MOD) {
        bld_argv_push(&cmd, "-fPIC");
        bld_argv_push(&cmd, "-shared");
    }

    bld_push_common_incs(&cmd, &sdk, opts, has_sh_dir, build_inc, sh_inc);

    char mod_shim_dir[256]  = "";
    char mod_shim_file[320] = "";
    bool mod_wrapped = false;
    if (opts->target == BLD_TARGET_MOD) {
        mod_wrapped = bld_maybe_emit_mod_wrap_shim(&srcs, mod_shim_dir, sizeof(mod_shim_dir),
                                                   mod_shim_file, sizeof(mod_shim_file));
    }

    for (size_t i = 0u; i < srcs.count; i++) {
        bld_argv_push(&cmd, srcs.items[i]);
    }
    if (mod_wrapped) {
        bld_argv_push(&cmd, mod_shim_file);
    }
    if (uses_wb) {
        if (sdk.wb_ui_obj[0])      bld_argv_push(&cmd, sdk.wb_ui_obj);
        else if (sdk.wb_ui_src[0]) bld_argv_push(&cmd, sdk.wb_ui_src);
    }

    if (opts->target == BLD_TARGET_MOD) {
        if (mod_wrapped) {
            bld_argv_push(&cmd, "-Wl,-Bsymbolic-functions");
            bld_argv_push(&cmd, "-Wl,--wrap=ig_app_run");
            bld_argv_push(&cmd, "-Wl,--wrap=ig_win_root");
        }
        bld_argv_push(&cmd, "-o");
        bld_argv_push(&cmd, res->out_path);
        bld_argv_push(&cmd, "-pthread");
        bld_argv_push(&cmd, "-lm");
        bld_argv_push(&cmd, "-ldl");
    } else {
        if (uses_wb) {
            bld_argv_push(&cmd, "-rdynamic");
        }
        if (sdk.lib_file[0] || (sdk.native_lib[0] && sdk.core_lib[0])) {
            if (sdk.lib_file[0]) {
                if (uses_wb) bld_argv_push(&cmd, "-Wl,--whole-archive");
                bld_argv_push(&cmd, sdk.lib_file);
                if (uses_wb) bld_argv_push(&cmd, "-Wl,--no-whole-archive");
            } else {
                bld_argv_push(&cmd, sdk.native_lib);
                if (uses_wb) bld_argv_push(&cmd, "-Wl,--whole-archive");
                bld_argv_push(&cmd, sdk.core_lib);
                if (uses_wb) bld_argv_push(&cmd, "-Wl,--no-whole-archive");
            }
            static const char *const k_wl_pkgs[7] = {
                "wayland-client", "xkbcommon", "vulkan",
                "freetype2", "harfbuzz", "fontconfig", "libpng"
            };
            (void)bld_pkg_config_append(&cmd, "--cflags", k_wl_pkgs, 7u);
            if (opts->release) {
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
            bld_argv_push(&cmd, "-pthread");
            bld_argv_push(&cmd, "-lm");
            bld_argv_push(&cmd, "-ldl");
        } else if (sdk.from_pkg_config) {
            const char *p = "igni";
            (void)bld_pkg_config_append(&cmd, "--cflags", &p, 1u);
            if (opts->release) {
                bld_argv_push(&cmd, "-Wl,--gc-sections");
                bld_argv_push(&cmd, "-s");
            }
            bld_argv_push(&cmd, "-o");
            bld_argv_push(&cmd, res->out_path);
            (void)bld_pkg_config_append(&cmd, "--libs", &p, 1u);
        } else {
            bld_argv_free(&cmd);
            snprintf(res->error, sizeof(res->error),
                     "libigni.a not found under '%.350s' (run `make` in Igni repo first)", sdk.root);
            res->elapsed_ms = bld_now_ms() - t0;
            return 1;
        }
    }

    if (opts->verbose) bld_argv_print(&cmd, stderr);
    char cerr[512];
    int rc = bld_exec_tool(cmd.items, opts->json, cerr, sizeof(cerr));
    if (mod_wrapped) bld_cleanup_mod_wrap_shim(mod_shim_dir, mod_shim_file);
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

static const char *bld_mode_name(const bld_opts_t *opts) {
    if (opts->target == BLD_TARGET_MOD)  return "mod";
    if (opts->target == BLD_TARGET_WASM) return opts->release ? "wasm-release" : "wasm";
    return opts->release ? "release" : "native";
}

static void bld_print_result(const bld_opts_t *opts, const bld_result_t *res) {
    if (opts->json) {
        fputs("{\"ok\":", stdout);
        fputs(res->ok ? "true" : "false", stdout);
        fputs(",\"mode\":", stdout);
        bld_json_str(stdout, bld_mode_name(opts));
        fputs(",\"out\":", stdout);
        bld_json_str(stdout, res->out_path);
        fprintf(stdout, ",\"skipped\":%s,\"shaders_compiled\":%u,\"chunks_built\":%u,\"chunks_skipped\":%u,\"elapsed_ms\":%.2f",
                res->skipped ? "true" : "false", res->shaders_compiled,
                res->chunks_built, res->chunks_skipped, res->elapsed_ms);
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
               res->out_path, bld_mode_name(opts), sz, res->elapsed_ms);
        if (res->shaders_compiled > 0u) {
            printf(", %u shader%s", res->shaders_compiled, res->shaders_compiled == 1u ? "" : "s");
        }
        if (res->chunks_built > 0u || res->chunks_skipped > 0u) {
            printf(", %u/%u chunks", res->chunks_built, res->chunks_built + res->chunks_skipped);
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
                if (write(cfd, r404, strlen(r404)) < 0) {}
            } else {
                fseek(fp, 0, SEEK_END);
                long sz = ftell(fp);
                rewind(fp);
                char hdr[512];
                int hlen = snprintf(hdr, sizeof(hdr),
                    "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\n"
                    "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                    bld_mime_for(full), sz > 0 ? sz : 0L);
                if (hlen > 0 && write(cfd, hdr, (size_t)hlen) > 0 && strncmp(req, "HEAD ", 5) != 0) {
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
          "Build a pure-C11 Igni project (fast -O0 dev builds by default; auto shaders/*.frag & WASM chunks/*.c).\n\n"
          "Options:\n"
          "  --release        Optimized build (native -Os -flto -s; WASM -Oz -flto + wasm-opt)\n"
          "  --mod            Build hot-reloadable shared .so module for `igni workbench`\n"
          "  --wasm           Build freestanding wasm32 module + auto chunks/*.c & wasm_exports.rsp\n"
          "  --out, -o PATH   Explicit output file path\n"
          "  --sdk DIR        Explicit Igni SDK root\n"
          "  --include, -I D  Additional include directory\n"
          "  --exports FILE   Optional extra WASM export symbols file\n"
          "  --force, -f      Force rebuild even if up-to-date\n"
          "  --verbose, -v    Print compiler & linker commands\n"
          "  --json           Emit RFC 8259 JSON summary\n"
          "  -h, --help       Show this help\n", stdout);
}

static void bld_print_run_help(void) {
    fputs("Usage: igni run [path] [options] [-- app_args...]\n\n"
          "Incrementally build via `igni build` and run native binary (or serve --wasm on localhost).\n\n"
          "Options:\n"
          "  --release        Build & run optimized release binary\n"
          "  --wasm           Build & serve WebAssembly app on http://127.0.0.1:<port>/\n"
          "  --port N         Port for --wasm loopback server (default: 8080, 0 = auto)\n"
          "  --out, -o PATH   Explicit output file path\n"
          "  --sdk DIR        Explicit Igni SDK root\n"
          "  --include, -I D  Additional include directory\n"
          "  --force, -f      Force rebuild before running\n"
          "  --verbose, -v    Print compiler & linker commands\n"
          "  -h, --help       Show this help\n", stdout);
}

static void bld_add_inc(bld_opts_t *opts, const char *dir) {
    if (dir && dir[0] && opts->extra_inc_count < 16u) {
        opts->extra_incs[opts->extra_inc_count++] = dir;
    }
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
            opts.release = true;
        } else if (strcmp(argv[i], "--mod") == 0) {
            opts.target = BLD_TARGET_MOD;
        } else if (strcmp(argv[i], "--wasm") == 0) {
            opts.target = BLD_TARGET_WASM;
        } else if ((strcmp(argv[i], "--out") == 0 || strcmp(argv[i], "-o") == 0) && i + 1 < argc) {
            opts.out_path = argv[++i];
        } else if (strcmp(argv[i], "--sdk") == 0 && i + 1 < argc) {
            opts.sdk_override = argv[++i];
        } else if ((strcmp(argv[i], "--include") == 0 || strcmp(argv[i], "-I") == 0) && i + 1 < argc) {
            bld_add_inc(&opts, argv[++i]);
        } else if (strncmp(argv[i], "-I", 2u) == 0 && argv[i][2]) {
            bld_add_inc(&opts, argv[i] + 2);
        } else if (strcmp(argv[i], "--exports") == 0 && i + 1 < argc) {
            opts.exports_file = argv[++i];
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
            opts.release = true;
        } else if (strcmp(argv[i], "--wasm") == 0) {
            opts.target = BLD_TARGET_WASM;
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            opts.port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--serve-once") == 0) {
            opts.serve_once = true;
        } else if ((strcmp(argv[i], "--out") == 0 || strcmp(argv[i], "-o") == 0) && i + 1 < argc) {
            opts.out_path = argv[++i];
        } else if (strcmp(argv[i], "--sdk") == 0 && i + 1 < argc) {
            opts.sdk_override = argv[++i];
        } else if ((strcmp(argv[i], "--include") == 0 || strcmp(argv[i], "-I") == 0) && i + 1 < argc) {
            bld_add_inc(&opts, argv[++i]);
        } else if (strncmp(argv[i], "-I", 2u) == 0 && argv[i][2]) {
            bld_add_inc(&opts, argv[i] + 2);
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

    if (opts.target == BLD_TARGET_WASM) {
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
