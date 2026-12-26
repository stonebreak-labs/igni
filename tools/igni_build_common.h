/*
 * tools/igni_build_common.h — Shared Types, Path/File Helpers & Process Runners
 *
 * Included by tools/igni_build.c (pure ISO C11 + POSIX fork/execvp, zero /bin/sh).
 */
#ifndef IGNI_BUILD_COMMON_H
#define IGNI_BUILD_COMMON_H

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
    char rel_lib_file[BLD_PATH_CAP];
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

#endif /* IGNI_BUILD_COMMON_H */
