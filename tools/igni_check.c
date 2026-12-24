/*
 * igni check — Unified One-Command Mechanical Verification Gate
 *
 * Chains the entire Igni safety net in ONE command via direct POSIX fork/execv
 * of /proc/self/exe (zero /bin/sh, zero system(), zero Python):
 *   1. build  — igni build <target> [--release] [--sdk <dir>] --json (if dir/.c)
 *   2. lint   — igni lint --json <project .c/.h files>               (if dir/.c)
 *   3. verify — igni verify --json --bin <bin> (viewports x DPI x fonts x Dark/Light)
 *   4. audit  — igni audit --bin <bin> --size 1280x760 --explore --json (+ contact sheet)
 *   5. wasm   — igni verify --bin <bin> --wasm <dir> --json          (if --wasm)
 *
 * Usage:
 *   igni check <app-dir-or-bin> [--routes <list>] [--wasm <site-dir>] [--stress-text]
 *              [--screenshots-dir <dir>] [--contact-sheet <path.png>]
 *              [--release] [--sdk <dir>] [--json]
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHK_MAX_FINDINGS 24
#define CHK_MAX_ROUTES   32

typedef struct {
    char step[16];
    char rule[64];
    char path[256];
    char message[256];
    char screenshot[256];
} chk_finding_t;

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} chk_strvec_t;

typedef struct {
    int    rc;
    double elapsed_ms;
    char  *out;
    size_t out_len;
    char   err[512];
} chk_exec_t;

static double chk_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static void chk_json_str(const char *s) {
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

static void chk_sv_free(chk_strvec_t *v) {
    for (size_t i = 0u; i < v->count; i++) free(v->items[i]);
    free(v->items);
    v->items = NULL;
    v->count = 0u;
    v->cap   = 0u;
}

static bool chk_sv_push(chk_strvec_t *v, const char *s) {
    if (v->count >= v->cap) {
        size_t ncap = v->cap ? v->cap * 2u : 32u;
        char **ni = (char **)realloc(v->items, ncap * sizeof(char *));
        if (!ni) return false;
        v->items = ni;
        v->cap   = ncap;
    }
    size_t len = strlen(s);
    char *cp = (char *)malloc(len + 1u);
    if (!cp) return false;
    memcpy(cp, s, len + 1u);
    v->items[v->count++] = cp;
    return true;
}

static bool chk_ends_with(const char *s, const char *suf) {
    size_t sl = strlen(s), fl = strlen(suf);
    return sl >= fl && strcmp(s + sl - fl, suf) == 0;
}

static void chk_collect_sources(const char *dir, chk_strvec_t *out, int depth) {
    if (depth > 8 || out->count >= 512u) return;
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        const char *name = de->d_name;
        if (name[0] == '.') continue;
        char path[512];
        int n = snprintf(path, sizeof(path), "%s/%s", dir, name);
        if (n <= 0 || (size_t)n >= sizeof(path)) continue;
        struct stat st;
        if (stat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (strcmp(name, "build") == 0 || strcmp(name, "bin") == 0 ||
                strcmp(name, "dist") == 0 || strcmp(name, "node_modules") == 0 ||
                strcmp(name, "chunks") == 0 || strcmp(name, "shaders") == 0) {
                continue;
            }
            chk_collect_sources(path, out, depth + 1);
        } else if (S_ISREG(st.st_mode)) {
            if (chk_ends_with(name, ".spv.h") || chk_ends_with(name, "_z.h")) continue;
            if (chk_ends_with(name, ".c") || chk_ends_with(name, ".h")) {
                (void)chk_sv_push(out, path);
            }
        }
    }
    closedir(dp);
}

/* ==================== Direct fork/execv Self Runner (Zero /bin/sh) ==================== */

static bool chk_run_self(const char *self_exe, char *const argv[], chk_exec_t *res) {
    memset(res, 0, sizeof(*res));
    res->rc = 127;

    int out_p[2] = { -1, -1 };
    int err_p[2] = { -1, -1 };
    if (pipe(out_p) != 0) return false;
    if (pipe(err_p) != 0) { close(out_p[0]); close(out_p[1]); return false; }

    double t0 = chk_now_ms();
    pid_t pid = fork();
    if (pid < 0) {
        close(out_p[0]); close(out_p[1]);
        close(err_p[0]); close(err_p[1]);
        return false;
    }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        close(out_p[0]); close(err_p[0]);
        (void)dup2(out_p[1], STDOUT_FILENO);
        (void)dup2(err_p[1], STDERR_FILENO);
        close(out_p[1]); close(err_p[1]);
        execv(self_exe, argv);
        _exit(127);
    }

    close(out_p[1]);
    close(err_p[1]);
    (void)fcntl(out_p[0], F_SETFL, O_NONBLOCK);
    (void)fcntl(err_p[0], F_SETFL, O_NONBLOCK);

    size_t cap = 4096u, len = 0u, elen = 0u;
    char *buf = (char *)malloc(cap);
    if (buf) buf[0] = '\0';

    bool out_open = true, err_open = true;
    while (out_open || err_open) {
        struct pollfd pfds[2];
        int np = 0;
        if (out_open) { pfds[np].fd = out_p[0]; pfds[np].events = POLLIN | POLLHUP; pfds[np].revents = 0; np++; }
        if (err_open) { pfds[np].fd = err_p[0]; pfds[np].events = POLLIN | POLLHUP; pfds[np].revents = 0; np++; }
        (void)poll(pfds, (nfds_t)np, 50);

        if (out_open) {
            for (;;) {
                char tmp[2048];
                ssize_t r = read(out_p[0], tmp, sizeof(tmp));
                if (r > 0) {
                    if (buf) {
                        while (len + (size_t)r + 1u >= cap) {
                            cap *= 2u;
                            char *nb = (char *)realloc(buf, cap);
                            if (!nb) { free(buf); buf = NULL; break; }
                            buf = nb;
                        }
                        if (buf) {
                            memcpy(buf + len, tmp, (size_t)r);
                            len += (size_t)r;
                            buf[len] = '\0';
                        }
                    }
                } else if (r == 0) {
                    out_open = false;
                    break;
                } else {
                    if (errno == EINTR) continue;
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    out_open = false;
                    break;
                }
            }
        }
        if (err_open) {
            for (;;) {
                char tmp[512];
                ssize_t r = read(err_p[0], tmp, sizeof(tmp));
                if (r > 0) {
                    for (ssize_t k = 0; k < r && elen + 1u < sizeof(res->err); k++) {
                        char ch = tmp[k];
                        if (ch == '\r') continue;
                        if (ch == '\n') ch = ' ';
                        res->err[elen++] = ch;
                    }
                    res->err[elen] = '\0';
                } else if (r == 0) {
                    err_open = false;
                    break;
                } else {
                    if (errno == EINTR) continue;
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    err_open = false;
                    break;
                }
            }
        }
    }
    close(out_p[0]);
    close(err_p[0]);

    int st = 0;
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) break;
    }
    res->elapsed_ms = chk_now_ms() - t0;
    res->rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    res->out = buf;
    res->out_len = len;
    return true;
}

/* ==================== Minimal JSON Span Extractors ==================== */

static const char *cj_skip_str(const char *p) {
    if (!p || *p != '"') return p;
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) p += 2;
        else p++;
    }
    return (*p == '"') ? (p + 1) : p;
}

static bool cj_parse_str(const char *p, char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    if (!p || *p != '"') return false;
    p++;
    size_t pos = 0u;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\' && *p) {
            char e = *p++;
            if (e == 'n') c = '\n';
            else if (e == 'r') c = '\r';
            else if (e == 't') c = '\t';
            else c = e;
        }
        if (out && pos + 1u < cap) out[pos++] = c;
    }
    if (out && cap > 0u) out[pos] = '\0';
    return true;
}

static const char *cj_find_key(const char *start, const char *end, const char *key) {
    size_t klen = strlen(key);
    int depth = 0;
    const char *p = start;
    while (p < end && *p) {
        if (*p == '"') {
            if (depth == 0) {
                const char *ke = cj_skip_str(p);
                if ((size_t)(ke - p) == klen + 2u && strncmp(p + 1, key, klen) == 0) {
                    const char *q = ke;
                    while (q < end && isspace((unsigned char)*q)) q++;
                    if (q < end && *q == ':') {
                        q++;
                        while (q < end && isspace((unsigned char)*q)) q++;
                        return q;
                    }
                }
                p = ke;
                continue;
            }
            p = cj_skip_str(p);
            continue;
        }
        if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') {
            if (depth == 0) break;
            depth--;
        }
        p++;
    }
    return NULL;
}

static bool cj_get_bool(const char *js, const char *key, bool fallback) {
    if (!js) return fallback;
    const char *s = strchr(js, '{');
    if (!s) return fallback;
    const char *v = cj_find_key(s + 1, js + strlen(js), key);
    if (!v) return fallback;
    if (strncmp(v, "true", 4) == 0) return true;
    if (strncmp(v, "false", 5) == 0) return false;
    return fallback;
}

static int cj_get_int(const char *js, const char *key, int fallback) {
    if (!js) return fallback;
    const char *s = strchr(js, '{');
    if (!s) return fallback;
    const char *v = cj_find_key(s + 1, js + strlen(js), key);
    return v ? atoi(v) : fallback;
}

static bool cj_get_str(const char *js, const char *key, char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    if (!js) return false;
    const char *s = strchr(js, '{');
    if (!s) return false;
    const char *v = cj_find_key(s + 1, js + strlen(js), key);
    if (!v || *v != '"') return false;
    return cj_parse_str(v, out, cap);
}

static int cj_count_array_objs(const char *js, const char *key) {
    if (!js) return 0;
    const char *s = strchr(js, '{');
    if (!s) return 0;
    const char *end = js + strlen(js);
    const char *arr = cj_find_key(s + 1, end, key);
    if (!arr || *arr != '[') return 0;
    int cnt = 0;
    const char *p = arr + 1;
    while (p < end) {
        while (p < end && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= end || *p == ']') break;
        if (*p == '{') {
            cnt++;
            int d = 1; p++;
            while (p < end && d > 0) {
                if (*p == '"') { p = cj_skip_str(p); continue; }
                if (*p == '{') d++;
                else if (*p == '}') d--;
                p++;
            }
        } else if (*p == '"') {
            cnt++;
            p = cj_skip_str(p);
        } else {
            break;
        }
    }
    return cnt;
}

static void cj_push_finding(chk_finding_t *list, int *count, const char *step,
                            const char *rule, const char *path,
                            const char *message, const char *screenshot) {
    if (*count >= CHK_MAX_FINDINGS) return;
    chk_finding_t *f = &list[(*count)++];
    memset(f, 0, sizeof(*f));
    snprintf(f->step, sizeof(f->step), "%.15s", step ? step : "");
    snprintf(f->rule, sizeof(f->rule), "%.63s", rule && rule[0] ? rule : "FAIL");
    snprintf(f->path, sizeof(f->path), "%.255s", path ? path : "");
    snprintf(f->message, sizeof(f->message), "%.255s", message ? message : "");
    snprintf(f->screenshot, sizeof(f->screenshot), "%.255s", screenshot ? screenshot : "");
}

static void cj_extract_array_findings(const char *js, const char *arr_key,
                                      const char *step, int max_take,
                                      chk_finding_t *list, int *count) {
    if (!js) return;
    const char *s = strchr(js, '{');
    if (!s) return;
    const char *end = js + strlen(js);
    const char *arr = cj_find_key(s + 1, end, arr_key);
    if (!arr || *arr != '[') return;
    const char *p = arr + 1;
    int taken = 0;
    while (p < end && taken < max_take && *count < CHK_MAX_FINDINGS) {
        while (p < end && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= end || *p == ']') break;
        if (*p != '{') break;
        const char *os = p + 1;
        const char *q = os;
        int d = 1;
        while (q < end && d > 0) {
            if (*q == '"') { q = cj_skip_str(q); continue; }
            if (*q == '{') d++;
            else if (*q == '}') d--;
            q++;
        }
        const char *oe = (d == 0) ? (q - 1) : q;
        char rule[64] = "", path[256] = "", msg[256] = "", shot[256] = "", file[128] = "";
        const char *v;
        if ((v = cj_find_key(os, oe, "rule")) && *v == '"') cj_parse_str(v, rule, sizeof(rule));
        if ((v = cj_find_key(os, oe, "path")) && *v == '"') cj_parse_str(v, path, sizeof(path));
        if (!path[0] && (v = cj_find_key(os, oe, "id")) && *v == '"') cj_parse_str(v, path, sizeof(path));
        if (!path[0] && (v = cj_find_key(os, oe, "file")) && *v == '"') {
            cj_parse_str(v, file, sizeof(file));
            int ln = 0;
            const char *lv = cj_find_key(os, oe, "line");
            if (lv) ln = atoi(lv);
            if (ln > 0) snprintf(path, sizeof(path), "%.220s:%d", file, ln);
            else        snprintf(path, sizeof(path), "%.255s", file);
        }
        if ((v = cj_find_key(os, oe, "message")) && *v == '"') cj_parse_str(v, msg, sizeof(msg));
        if ((v = cj_find_key(os, oe, "screenshot")) && *v == '"') cj_parse_str(v, shot, sizeof(shot));
        cj_push_finding(list, count, step, rule, path, msg, shot);
        taken++;
        p = q;
    }
}

static void chk_slug(const char *s, char *out, size_t cap) {
    size_t pos = 0u;
    for (const char *p = s ? s : ""; *p && pos + 1u < cap; p++) {
        if (isalnum((unsigned char)*p)) out[pos++] = *p;
        else if (pos > 0u && out[pos - 1u] != '_') out[pos++] = '_';
    }
    while (pos > 1u && out[pos - 1u] == '_') pos--;
    if (pos == 0u) snprintf(out, cap, "home");
    else out[pos] = '\0';
}

static int chk_split_routes(const char *csv, char out[][128], int max_n) {
    int n = 0;
    const char *p = csv;
    while (p && *p && n < max_n) {
        while (*p && (*p == ',' || isspace((unsigned char)*p))) p++;
        if (!*p) break;
        const char *q = p;
        while (*q && *q != ',') q++;
        size_t len = (size_t)(q - p);
        while (len > 0u && isspace((unsigned char)p[len - 1u])) len--;
        if (len > 0u && len < 128u) {
            memcpy(out[n], p, len);
            out[n][len] = '\0';
            n++;
        }
        p = *q ? q + 1 : q;
    }
    return n;
}

static void chk_usage(void) {
    printf("Usage: igni check <app-dir-or-bin> [options]\n\n"
           "Chains build + lint + verify + audit --explore (+ optional --wasm) in ONE command.\n\n"
           "Options:\n"
           "  --routes <list>           Comma-separated routes to verify & explore\n"
           "  --wasm <site-dir>         Also run native-vs-browser WASM parity gate\n"
           "  --stress-text             Forward --stress-text to igni verify\n"
           "  --screenshots-dir <dir>   Save route/overlay PNGs + auto-generate contact_sheet.png\n"
           "  --contact-sheet <path>    Explicit output path for the composited Contact-Sheet PNG\n"
           "  --release                 Build with --release (when target is a dir/.c)\n"
           "  --sdk <dir>               Explicit Igni SDK root (forwarded to igni build)\n"
           "  --json                    Emit unified RFC 8259 JSON verdict\n");
}

int igni_cmd_check(int argc, char **argv) {
    const char *target          = NULL;
    const char *routes_csv      = NULL;
    const char *wasm_dir        = NULL;
    const char *screenshots_dir = NULL;
    const char *contact_sheet   = NULL;
    const char *sdk_dir         = NULL;
    bool        stress_text     = false;
    bool        release_mode    = false;
    bool        json_mode       = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            chk_usage();
            return 0;
        } else if (strcmp(argv[i], "--routes") == 0 && i + 1 < argc) {
            routes_csv = argv[++i];
        } else if (strcmp(argv[i], "--wasm") == 0 && i + 1 < argc) {
            wasm_dir = argv[++i];
        } else if (strcmp(argv[i], "--screenshots-dir") == 0 && i + 1 < argc) {
            screenshots_dir = argv[++i];
        } else if (strcmp(argv[i], "--contact-sheet") == 0 && i + 1 < argc) {
            contact_sheet = argv[++i];
        } else if (strcmp(argv[i], "--sdk") == 0 && i + 1 < argc) {
            sdk_dir = argv[++i];
        } else if (strcmp(argv[i], "--stress-text") == 0) {
            stress_text = true;
        } else if (strcmp(argv[i], "--release") == 0) {
            release_mode = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "igni check: unknown option '%s' (run `igni check --help`)\n", argv[i]);
            return 2;
        } else if (!target) {
            target = argv[i];
        } else {
            fprintf(stderr, "igni check: unexpected extra argument '%s'\n", argv[i]);
            return 2;
        }
    }

    if (!target || !target[0]) {
        fprintf(stderr, "igni check: <app-dir-or-bin> is required (run `igni check --help`)\n");
        return 2;
    }

    struct stat tst;
    if (stat(target, &tst) != 0) {
        fprintf(stderr, "igni check: cannot access '%s': %s\n", target, strerror(errno));
        return 2;
    }
    bool is_dir  = S_ISDIR(tst.st_mode);
    bool is_csrc = S_ISREG(tst.st_mode) && chk_ends_with(target, ".c");
    bool is_bin  = S_ISREG(tst.st_mode) && !is_csrc && (access(target, X_OK) == 0);
    if (!is_dir && !is_csrc && !is_bin) {
        fprintf(stderr, "igni check: '%s' must be a project directory, .c source, or executable binary\n", target);
        return 2;
    }

    char self_exe[512];
    ssize_t slen = readlink("/proc/self/exe", self_exe, sizeof(self_exe) - 1u);
    if (slen > 0) self_exe[slen] = '\0';
    else          snprintf(self_exe, sizeof(self_exe), "%s", argv[0]);

    double t_all0 = chk_now_ms();

    chk_finding_t findings[CHK_MAX_FINDINGS];
    int finding_count = 0;

    char bin_path[512] = "";
    char eff_sheet[512] = "";
    if (contact_sheet && contact_sheet[0]) {
        snprintf(eff_sheet, sizeof(eff_sheet), "%.511s", contact_sheet);
    } else if (screenshots_dir && screenshots_dir[0]) {
        snprintf(eff_sheet, sizeof(eff_sheet), "%.480s/contact_sheet.png", screenshots_dir);
    }

    /* Step states */
    bool build_ok = true, build_skip = false;
    double build_ms = 0.0;
    char build_out[512] = "";

    bool lint_ok = true, lint_skip = false;
    double lint_ms = 0.0;
    int lint_files = 0, lint_findings = 0;

    bool verify_ok = true, verify_skip = false;
    double verify_ms = 0.0;
    int verify_passed = 0, verify_total = 0, verify_failed = 0;

    bool audit_ok = true, audit_skip = false;
    double audit_ms = 0.0;
    int audit_routes = 0, audit_controls = 0, audit_overlays = 0, audit_ov_cap = 0, audit_defects = 0;
    char reported_sheet[512] = "";

    bool wasm_ok = true, wasm_skip = true;
    double wasm_ms = 0.0;
    int wasm_passed = 0, wasm_total = 0, wasm_failed = 0;

    /* ── Step 1: build (if directory or .c source) ──────────────────────── */
    if (is_bin) {
        build_skip = true;
        snprintf(bin_path, sizeof(bin_path), "%.511s", target);
        snprintf(build_out, sizeof(build_out), "%.511s", target);
    } else {
        char *bav[16];
        int ba = 0;
        bav[ba++] = self_exe;
        bav[ba++] = "build";
        bav[ba++] = (char *)target;
        if (release_mode) bav[ba++] = "--release";
        if (sdk_dir && sdk_dir[0]) { bav[ba++] = "--sdk"; bav[ba++] = (char *)sdk_dir; }
        bav[ba++] = "--json";
        bav[ba]   = NULL;

        chk_exec_t bx;
        (void)chk_run_self(self_exe, bav, &bx);
        build_ms = bx.elapsed_ms;
        build_ok = (bx.rc == 0) && cj_get_bool(bx.out, "ok", false);
        (void)cj_get_str(bx.out, "out", build_out, sizeof(build_out));
        if (build_ok && build_out[0]) {
            snprintf(bin_path, sizeof(bin_path), "%.511s", build_out);
        }
        if (!build_ok) {
            char berr[256] = "";
            if (!cj_get_str(bx.out, "error", berr, sizeof(berr)) || !berr[0]) {
                snprintf(berr, sizeof(berr), "%.255s", bx.err[0] ? bx.err : "igni build failed");
            }
            cj_push_finding(findings, &finding_count, "build", "BUILD_FAILED", target, berr, "");
        }
        free(bx.out);
    }

    /* ── Step 2: lint (if directory or .c source) ───────────────────────── */
    if (is_bin) {
        lint_skip = true;
    } else {
        chk_strvec_t srcs = { NULL, 0u, 0u };
        if (is_csrc) (void)chk_sv_push(&srcs, target);
        else         chk_collect_sources(target, &srcs, 0);

        if (srcs.count == 0u) {
            lint_skip = true;
        } else {
            char **lav = (char **)malloc((srcs.count + 4u) * sizeof(char *));
            if (lav) {
                size_t la = 0u;
                lav[la++] = self_exe;
                lav[la++] = "lint";
                lav[la++] = "--json";
                for (size_t i = 0u; i < srcs.count; i++) lav[la++] = srcs.items[i];
                lav[la] = NULL;

                chk_exec_t lx;
                (void)chk_run_self(self_exe, lav, &lx);
                lint_ms = lx.elapsed_ms;
                lint_files = cj_get_int(lx.out, "files", (int)srcs.count);
                lint_findings = cj_count_array_objs(lx.out, "findings");
                lint_ok = (lx.rc == 0) && cj_get_bool(lx.out, "ok", false);
                if (!lint_ok) {
                    cj_extract_array_findings(lx.out, "findings", "lint", 5, findings, &finding_count);
                    if (lint_findings == 0) {
                        cj_push_finding(findings, &finding_count, "lint", "LINT_ERROR", target,
                                        lx.err[0] ? lx.err : "igni lint failed", "");
                    }
                }
                free(lx.out);
                free(lav);
            }
        }
        chk_sv_free(&srcs);
    }

    /* ── Step 3: verify (responsive viewports x DPI x fonts x Dark/Light) ─ */
    if (!build_ok || !bin_path[0]) {
        verify_skip = true;
        verify_ok   = false;
    } else {
        char routes[CHK_MAX_ROUTES][128];
        int nroutes = routes_csv ? chk_split_routes(routes_csv, routes, CHK_MAX_ROUTES) : 0;
        char view_specs[CHK_MAX_ROUTES][192];
        int nviews = 0;
        if (nroutes > 0) {
            for (int i = 0; i < nroutes; i++) {
                if (strcmp(routes[i], "/") == 0) {
                    snprintf(view_specs[nviews++], 192u, "home:");
                } else {
                    char sl[48];
                    chk_slug(routes[i], sl, sizeof(sl));
                    snprintf(view_specs[nviews++], 192u, "%.40s:--route %.127s", sl, routes[i]);
                }
            }
        } else {
            snprintf(view_specs[nviews++], 192u, "default:");
        }

        char *vav[CHK_MAX_ROUTES * 2 + 24];
        int va = 0;
        vav[va++] = self_exe;
        vav[va++] = "verify";
        vav[va++] = "--json";
        vav[va++] = "--bin";
        vav[va++] = bin_path;
        for (int i = 0; i < nviews; i++) {
            vav[va++] = "--view";
            vav[va++] = view_specs[i];
        }
        vav[va++] = "--viewports";
        vav[va++] = "310x620,760x620,1280x760";
        vav[va++] = "--dpi";
        vav[va++] = "1.0,1.25";
        vav[va++] = "--fonts";
        vav[va++] = "12,18";
        vav[va++] = "--themes";
        vav[va++] = "dark,light";
        if (stress_text) vav[va++] = "--stress-text";
        vav[va] = NULL;

        chk_exec_t vx;
        (void)chk_run_self(self_exe, vav, &vx);
        verify_ms     = vx.elapsed_ms;
        verify_passed = cj_get_int(vx.out, "passed", 0);
        verify_total  = cj_get_int(vx.out, "total", 0);
        verify_failed = cj_get_int(vx.out, "failed", 0);
        verify_ok     = (vx.rc == 0) && cj_get_bool(vx.out, "ok", false);
        if (!verify_ok) {
            int before = finding_count;
            cj_extract_array_findings(vx.out, "failures", "verify", 5, findings, &finding_count);
            if (finding_count == before) {
                cj_push_finding(findings, &finding_count, "verify", "VERIFY_FAILED", bin_path,
                                vx.err[0] ? vx.err : "igni verify failed", "");
            }
        }
        free(vx.out);
    }

    /* ── Step 4: audit --explore (+ automatic Contact-Sheet PNG) ────────── */
    if (!build_ok || !bin_path[0]) {
        audit_skip = true;
        audit_ok   = false;
    } else {
        char *aav[24];
        int aa = 0;
        aav[aa++] = self_exe;
        aav[aa++] = "audit";
        aav[aa++] = "--bin";
        aav[aa++] = bin_path;
        aav[aa++] = "--size";
        aav[aa++] = "1280x760";
        aav[aa++] = "--explore";
        aav[aa++] = "--json";
        if (routes_csv && routes_csv[0]) { aav[aa++] = "--routes"; aav[aa++] = (char *)routes_csv; }
        if (screenshots_dir && screenshots_dir[0]) {
            aav[aa++] = "--screenshots-dir";
            aav[aa++] = (char *)screenshots_dir;
        }
        if (eff_sheet[0]) {
            aav[aa++] = "--contact-sheet";
            aav[aa++] = eff_sheet;
        }
        aav[aa] = NULL;

        chk_exec_t ax;
        (void)chk_run_self(self_exe, aav, &ax);
        audit_ms       = ax.elapsed_ms;
        audit_routes   = cj_get_int(ax.out, "routes_checked", 0);
        audit_controls = cj_get_int(ax.out, "controls_tested", 0);
        audit_overlays = cj_get_int(ax.out, "overlays_tested", 0);
        audit_ov_cap   = cj_count_array_objs(ax.out, "overlays_captured");
        audit_defects  = cj_get_int(ax.out, "defect_count", 0);
        (void)cj_get_str(ax.out, "contact_sheet", reported_sheet, sizeof(reported_sheet));
        audit_ok       = (ax.rc == 0) && cj_get_bool(ax.out, "ok", false);
        if (!audit_ok) {
            int before = finding_count;
            cj_extract_array_findings(ax.out, "defects", "audit", 5, findings, &finding_count);
            if (finding_count == before) {
                cj_push_finding(findings, &finding_count, "audit", "AUDIT_FAILED", bin_path,
                                ax.err[0] ? ax.err : "igni audit --explore failed", "");
            }
        }
        free(ax.out);
    }

    /* ── Step 5: wasm (optional when --wasm <dir> is passed) ────────────── */
    if (wasm_dir && wasm_dir[0]) {
        if (!build_ok || !bin_path[0]) {
            wasm_skip = true;
            wasm_ok   = false;
        } else {
            wasm_skip = false;
            char *wav[16];
            int wa = 0;
            wav[wa++] = self_exe;
            wav[wa++] = "verify";
            wav[wa++] = "--bin";
            wav[wa++] = bin_path;
            wav[wa++] = "--wasm";
            wav[wa++] = (char *)wasm_dir;
            if (routes_csv && routes_csv[0]) { wav[wa++] = "--routes"; wav[wa++] = (char *)routes_csv; }
            wav[wa++] = "--json";
            wav[wa]   = NULL;

            chk_exec_t wx;
            (void)chk_run_self(self_exe, wav, &wx);
            wasm_ms     = wx.elapsed_ms;
            wasm_passed = cj_get_int(wx.out, "passed", 0);
            wasm_total  = cj_get_int(wx.out, "total", 0);
            wasm_failed = cj_get_int(wx.out, "failed", 0);
            wasm_ok     = (wx.rc == 0) && cj_get_bool(wx.out, "ok", false);
            if (!wasm_ok) {
                int before = finding_count;
                cj_extract_array_findings(wx.out, "failures", "wasm", 5, findings, &finding_count);
                if (finding_count == before) {
                    cj_push_finding(findings, &finding_count, "wasm", "WASM_VERIFY_FAILED", wasm_dir,
                                    wx.err[0] ? wx.err : "igni verify --wasm failed", "");
                }
            }
            free(wx.out);
        }
    }

    double total_ms = chk_now_ms() - t_all0;
    bool all_ok = build_ok && lint_ok && verify_ok && audit_ok && wasm_ok;

    if (json_mode) {
        printf("{\"ok\":%s,\"target\":", all_ok ? "true" : "false");
        chk_json_str(target);
        printf(",\"bin\":"); chk_json_str(bin_path);
        printf(",\"total_ms\":%.1f", total_ms);
        printf(",\"contact_sheet\":");
        if (reported_sheet[0]) chk_json_str(reported_sheet);
        else                   fputs("null", stdout);
        printf(",\"steps\":{");
        printf("\"build\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"out\":",
               build_ok ? "true" : "false", build_skip ? "true" : "false", build_ms);
        chk_json_str(build_out);
        printf("},\"lint\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"files\":%d,\"findings\":%d}",
               lint_ok ? "true" : "false", lint_skip ? "true" : "false", lint_ms, lint_files, lint_findings);
        printf(",\"verify\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"passed\":%d,\"total\":%d,\"failed\":%d}",
               verify_ok ? "true" : "false", verify_skip ? "true" : "false", verify_ms,
               verify_passed, verify_total, verify_failed);
        printf(",\"audit\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"routes\":%d,"
               "\"controls\":%d,\"overlays\":%d,\"overlays_captured\":%d,\"defects\":%d}",
               audit_ok ? "true" : "false", audit_skip ? "true" : "false", audit_ms,
               audit_routes, audit_controls, audit_overlays, audit_ov_cap, audit_defects);
        printf(",\"wasm\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"passed\":%d,\"total\":%d,\"failed\":%d}",
               wasm_ok ? "true" : "false", wasm_skip ? "true" : "false", wasm_ms,
               wasm_passed, wasm_total, wasm_failed);
        printf("},\"findings\":[");
        for (int i = 0; i < finding_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"step\":"); chk_json_str(findings[i].step);
            printf(",\"rule\":"); chk_json_str(findings[i].rule);
            printf(",\"path\":"); chk_json_str(findings[i].path);
            printf(",\"message\":"); chk_json_str(findings[i].message);
            printf(",\"screenshot\":"); chk_json_str(findings[i].screenshot);
            putchar('}');
        }
        printf("]}\n");
    } else {
        printf("igni check %s\n", target);
        printf("  [%s] build   %s (%.0f ms)\n",
               build_skip ? "SKIP" : (build_ok ? "PASS" : "FAIL"),
               build_out[0] ? build_out : target, build_ms);
        printf("  [%s] lint    %d files, %d findings (%.0f ms)\n",
               lint_skip ? "SKIP" : (lint_ok ? "PASS" : "FAIL"),
               lint_files, lint_findings, lint_ms);
        printf("  [%s] verify  %d/%d matrix cases (%.0f ms)\n",
               verify_skip ? "SKIP" : (verify_ok ? "PASS" : "FAIL"),
               verify_passed, verify_total, verify_ms);
        printf("  [%s] audit   %d routes, %d controls, %d overlays (%d captured), %d defects (%.0f ms)\n",
               audit_skip ? "SKIP" : (audit_ok ? "PASS" : "FAIL"),
               audit_routes, audit_controls, audit_overlays, audit_ov_cap, audit_defects, audit_ms);
        if (!wasm_skip) {
            printf("  [%s] wasm    %d/%d parity checks (%.0f ms)\n",
                   wasm_ok ? "PASS" : "FAIL", wasm_passed, wasm_total, wasm_ms);
        }
        if (reported_sheet[0]) {
            printf("  sheet: %s\n", reported_sheet);
        }
        for (int i = 0; i < finding_count; i++) {
            printf("    * [%s | %s] %s: %s%s%s\n",
                   findings[i].step, findings[i].rule, findings[i].path, findings[i].message,
                   findings[i].screenshot[0] ? " -> " : "", findings[i].screenshot);
        }
        printf("igni check: %s (%.0f ms)\n", all_ok ? "PASS" : "FAIL", total_ms);
    }

    return all_ok ? 0 : 1;
}
