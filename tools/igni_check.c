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
#define CHK_MAX_APP_ARGS 16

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

#include "igni_cmds.h"

static double chk_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static void chk_json_str(const char *s) { ig_tool_json_str(s); }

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

#include "igni_check_refdiff.h"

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

static const char *cj_skip_str(const char *p) { return p ? ig_tool_json_skip_str(p) : p; }

static bool cj_parse_str(const char *p, char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    return ig_tool_json_parse_str(p, out, (unsigned long)cap) != 0;
}

static const char *cj_find_key(const char *start, const char *end, const char *key) {
    return ig_tool_json_find_key(start, end, key);
}

static const char *cj_json_root(const char *js) {
    if (!js) return NULL;
    const char *best = NULL;
    for (const char *p = js; *p; ) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p == '{') {
            if (strstr(p, "\"ok\":") != NULL) best = p;
            else if (!best) best = p;
        }
        const char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
    }
    return best ? best : strchr(js, '{');
}

static bool cj_get_bool(const char *js, const char *key, bool fallback) {
    const char *s = cj_json_root(js);
    if (!s) return fallback;
    const char *v = cj_find_key(s + 1, js + strlen(js), key);
    if (!v) return fallback;
    if (strncmp(v, "true", 4) == 0) return true;
    if (strncmp(v, "false", 5) == 0) return false;
    return fallback;
}

static int cj_get_int(const char *js, const char *key, int fallback) {
    const char *s = cj_json_root(js);
    if (!s) return fallback;
    const char *v = cj_find_key(s + 1, js + strlen(js), key);
    return v ? atoi(v) : fallback;
}

static bool cj_get_str(const char *js, const char *key, char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    const char *s = cj_json_root(js);
    if (!s) return false;
    const char *v = cj_find_key(s + 1, js + strlen(js), key);
    if (!v || *v != '"') return false;
    return cj_parse_str(v, out, cap);
}

static int cj_count_array_objs(const char *js, const char *key) {
    const char *s = cj_json_root(js);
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
    const char *s = cj_json_root(js);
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
           "Chains build + lint + verify + audit --explore --dynamic-gate (+ --ref / --wasm) in ONE command.\n\n"
           "Options:\n"
           "  --routes <list>           Comma-separated routes to verify & explore\n"
           "  --size <WxH>              Viewport size for audit & live-tick gate (default 1280x760)\n"
           "  --app-arg <ARG>           Extra arg forwarded to target app (repeatable, up to 16)\n"
           "  --wasm <site-dir>         Also run native-vs-browser WASM parity gate\n"
           "  --stress-text             Forward --stress-text to igni verify\n"
           "  --no-dynamic-gate         Skip live-tick remount, click-cancel & resize gate\n"
           "  --ref <png-or-dir>        Side-by-side visual reference diff + 3-col heatmap sheet\n"
           "  --ref-sheet <path>        Explicit output path for the 3-col ref-diff heatmap PNG\n"
           "  --max-diff-mae <f>        Max perceptual RGB MAE [0..255] for --ref (default 0.25)\n"
           "  --screenshots-dir <dir>   Save route/overlay PNGs + auto-generate contact_sheet.png\n"
           "  --contact-sheet <path>    Explicit output path for the composited Contact-Sheet PNG\n"
           "  --release                 Build with --release (when target is a dir/.c)\n"
           "  --sdk <dir>               Explicit Igni SDK root (forwarded to igni build)\n"
           "  --json                    Emit unified RFC 8259 JSON verdict\n");
}

static void chk_cleanup_temp_dir(const char *dir) {
    if (!dir || !dir[0]) return;
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char fp[512];
        snprintf(fp, sizeof(fp), "%.360s/%.140s", dir, de->d_name);
        (void)unlink(fp);
    }
    closedir(dp);
    (void)rmdir(dir);
}

typedef struct {
    const char *target, *routes_csv, *wasm_dir, *screenshots_dir, *contact_sheet, *ref_sheet, *sdk_dir, *ref_path;
    const char *size_str;
    const char *app_args[CHK_MAX_APP_ARGS];
    int         app_argc;
    double      max_diff_mae;
    bool        stress_text, dynamic_gate, release_mode, json_mode;
    bool        is_dir, is_csrc, is_bin;
    char        self_exe[512], bin_path[512], eff_sheet[512], build_out[512], reported_sheet[512];
    bool        build_ok, build_skip, lint_ok, lint_skip, verify_ok, verify_skip;
    bool        audit_ok, audit_skip, ref_ok, wasm_ok, wasm_skip;
    double      build_ms, lint_ms, verify_ms, audit_ms, wasm_ms, total_ms;
    int         lint_files, lint_findings, verify_passed, verify_total, verify_failed;
    int         audit_routes, audit_controls, audit_overlays, audit_ov_cap, audit_defects;
    int         wasm_passed, wasm_total, wasm_failed;
    refdiff_report_t ref_rep;
    chk_finding_t    findings[CHK_MAX_FINDINGS];
    int              finding_count;
} chk_state_t;

static void chk_step_build_and_lint(chk_state_t *st) {
    if (st->is_bin) {
        st->build_skip = true;
        st->lint_skip  = true;
        snprintf(st->bin_path, sizeof(st->bin_path), "%.511s", st->target);
        snprintf(st->build_out, sizeof(st->build_out), "%.511s", st->target);
        return;
    }

    char *bav[16];
    int ba = 0;
    bav[ba++] = st->self_exe;
    bav[ba++] = "build";
    bav[ba++] = (char *)st->target;
    if (st->release_mode) bav[ba++] = "--release";
    if (st->sdk_dir && st->sdk_dir[0]) { bav[ba++] = "--sdk"; bav[ba++] = (char *)st->sdk_dir; }
    bav[ba++] = "--json";
    bav[ba]   = NULL;

    chk_exec_t bx;
    (void)chk_run_self(st->self_exe, bav, &bx);
    st->build_ms = bx.elapsed_ms;
    st->build_ok = (bx.rc == 0) && cj_get_bool(bx.out, "ok", false);
    (void)cj_get_str(bx.out, "out", st->build_out, sizeof(st->build_out));
    if (st->build_ok && st->build_out[0]) {
        snprintf(st->bin_path, sizeof(st->bin_path), "%.511s", st->build_out);
    }
    if (!st->build_ok) {
        char berr[256] = "";
        if (!cj_get_str(bx.out, "error", berr, sizeof(berr)) || !berr[0]) {
            snprintf(berr, sizeof(berr), "%.255s", bx.err[0] ? bx.err : "igni build failed");
        }
        cj_push_finding(st->findings, &st->finding_count, "build", "BUILD_FAILED", st->target, berr, "");
    }
    free(bx.out);

    chk_strvec_t srcs = { NULL, 0u, 0u };
    if (st->is_csrc) (void)chk_sv_push(&srcs, st->target);
    else             chk_collect_sources(st->target, &srcs, 0);
    if (srcs.count == 0u) {
        st->lint_skip = true;
    } else {
        char **lav = (char **)malloc((srcs.count + 4u) * sizeof(char *));
        if (lav) {
            size_t la = 0u;
            lav[la++] = st->self_exe;
            lav[la++] = "lint";
            lav[la++] = "--json";
            for (size_t i = 0u; i < srcs.count; i++) lav[la++] = srcs.items[i];
            lav[la] = NULL;

            chk_exec_t lx;
            (void)chk_run_self(st->self_exe, lav, &lx);
            st->lint_ms       = lx.elapsed_ms;
            st->lint_files    = cj_get_int(lx.out, "files", (int)srcs.count);
            st->lint_findings = cj_count_array_objs(lx.out, "findings");
            st->lint_ok       = (lx.rc == 0) && cj_get_bool(lx.out, "ok", false);
            if (!st->lint_ok) {
                cj_extract_array_findings(lx.out, "findings", "lint", 5, st->findings, &st->finding_count);
                if (st->lint_findings == 0) {
                    cj_push_finding(st->findings, &st->finding_count, "lint", "LINT_ERROR", st->target,
                                    lx.err[0] ? lx.err : "igni lint failed", "");
                }
            }
            free(lx.out);
            free(lav);
        }
    }
    chk_sv_free(&srcs);
}

static void chk_step_verify(chk_state_t *st) {
    if (!st->build_ok || !st->bin_path[0]) {
        st->verify_skip = true;
        st->verify_ok   = false;
        return;
    }
    char routes[CHK_MAX_ROUTES][128];
    int nroutes = st->routes_csv ? chk_split_routes(st->routes_csv, routes, CHK_MAX_ROUTES) : 0;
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

    char *vav[CHK_MAX_ROUTES * 2 + CHK_MAX_APP_ARGS * 2 + 28];
    int va = 0;
    vav[va++] = st->self_exe;
    vav[va++] = "verify";
    vav[va++] = "--json";
    vav[va++] = "--bin";
    vav[va++] = st->bin_path;
    for (int i = 0; i < st->app_argc; i++) { vav[va++] = "--app-arg"; vav[va++] = (char *)st->app_args[i]; }
    for (int i = 0; i < nviews; i++) { vav[va++] = "--view"; vav[va++] = view_specs[i]; }
    vav[va++] = "--viewports"; vav[va++] = "310x620,760x620,1280x760";
    vav[va++] = "--dpi";       vav[va++] = "1.0,1.25";
    vav[va++] = "--fonts";     vav[va++] = "12,18";
    vav[va++] = "--themes";    vav[va++] = "dark,light";
    if (st->stress_text) vav[va++] = "--stress-text";
    vav[va] = NULL;

    chk_exec_t vx;
    (void)chk_run_self(st->self_exe, vav, &vx);
    st->verify_ms     = vx.elapsed_ms;
    st->verify_passed = cj_get_int(vx.out, "passed", 0);
    st->verify_total  = cj_get_int(vx.out, "total", 0);
    st->verify_failed = cj_get_int(vx.out, "failed", 0);
    st->verify_ok     = (vx.rc == 0) && cj_get_bool(vx.out, "ok", false);
    if (!st->verify_ok) {
        int before = st->finding_count;
        cj_extract_array_findings(vx.out, "failures", "verify", 5, st->findings, &st->finding_count);
        if (st->finding_count == before) {
            cj_push_finding(st->findings, &st->finding_count, "verify", "VERIFY_FAILED", st->bin_path,
                            vx.err[0] ? vx.err : "igni verify failed", "");
        }
    }
    free(vx.out);
}

static void chk_parse_audit_routes(const char *js, chk_state_t *st, bool emit_failures) {
    const char *s = cj_json_root(js);
    if (!s) return;
    const char *end = js + strlen(js);
    const char *arr = cj_find_key(s + 1, end, "routes");
    if (!arr || *arr != '[') return;
    int r_count = 0, sum_ctrl = 0, sum_ov = 0, sum_def = 0;
    const char *p = arr + 1;
    while (p < end) {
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
        r_count++;
        const char *v;
        if ((v = cj_find_key(os, oe, "controls_tested")) != NULL) sum_ctrl += atoi(v);
        if ((v = cj_find_key(os, oe, "overlays_tested")) != NULL) sum_ov   += atoi(v);
        int r_def = 0;
        if ((v = cj_find_key(os, oe, "defect_count")) != NULL) { r_def = atoi(v); sum_def += r_def; }

        bool r_ok = true;
        if ((v = cj_find_key(os, oe, "ok")) != NULL && strncmp(v, "false", 5) == 0) r_ok = false;
        if (emit_failures && !r_ok) {
            char route[128] = "/";
            if ((v = cj_find_key(os, oe, "route")) && *v == '"') cj_parse_str(v, route, sizeof(route));
            char rerr[256] = "";
            if ((v = cj_find_key(os, oe, "error")) && *v == '"') cj_parse_str(v, rerr, sizeof(rerr));
            if (rerr[0]) {
                cj_push_finding(st->findings, &st->finding_count, "audit", "AUDIT_ROUTE_ERROR",
                                route, rerr, "");
            }
            bool rt_ok = true;
            if ((v = cj_find_key(os, oe, "roundtrip_ok")) != NULL && strncmp(v, "false", 5) == 0) rt_ok = false;
            if (!rt_ok) {
                double dl_pct = 0.0, rt_pct = 0.0;
                int diff_px = 0, max_ch = 0;
                if ((v = cj_find_key(os, oe, "dark_light_pct")) != NULL) dl_pct = ig_tool_strtod(v, NULL);
                if ((v = cj_find_key(os, oe, "roundtrip_pct")) != NULL) rt_pct = ig_tool_strtod(v, NULL);
                if ((v = cj_find_key(os, oe, "diff_pixels")) != NULL) diff_px = atoi(v);
                if ((v = cj_find_key(os, oe, "max_channel_delta")) != NULL) max_ch = atoi(v);
                if (dl_pct < 5.0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Dark vs Light renders differed by %.2f%% (< 5.00%% required; check theme tokens/shader u_theme_bg)",
                             dl_pct);
                    cj_push_finding(st->findings, &st->finding_count, "audit", "THEME_NO_DIFF", route, msg, "");
                }
                if (rt_pct > 0.0 || diff_px > 0 || max_ch > 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Dark -> Light -> Dark roundtrip drifted %.4f%% (%d diff px, max_channel_delta=%d; expected 0)",
                             rt_pct, diff_px, max_ch);
                    cj_push_finding(st->findings, &st->finding_count, "audit", "THEME_ROUNDTRIP_DRIFT", route, msg, "");
                }
            }
            bool flk_ok = true;
            int flk_n = 0;
            if ((v = cj_find_key(os, oe, "flicker_ok")) != NULL && strncmp(v, "false", 5) == 0) flk_ok = false;
            if ((v = cj_find_key(os, oe, "flicker_frames")) != NULL) flk_n = atoi(v);
            if (!flk_ok || flk_n > 0) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Steady-cursor frame hash changed on %d consecutive frames (expected 0)", flk_n);
                cj_push_finding(st->findings, &st->finding_count, "audit", "STEADY_CURSOR_FLICKER", route, msg, "");
            }
            bool aud_ok = true;
            int issues = 0;
            if ((v = cj_find_key(os, oe, "audit_ok")) != NULL && strncmp(v, "false", 5) == 0) aud_ok = false;
            if ((v = cj_find_key(os, oe, "issues")) != NULL) issues = atoi(v);
            if (!aud_ok && r_def == 0) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Static baseline audit failed (%d issue%s)", issues, issues == 1 ? "" : "s");
                cj_push_finding(st->findings, &st->finding_count, "audit", "BASELINE_AUDIT_FAILED", route, msg, "");
            }
        }
        p = q;
    }
    if (r_count > st->audit_routes)    st->audit_routes   = r_count;
    if (sum_ctrl > st->audit_controls) st->audit_controls = sum_ctrl;
    if (sum_ov > st->audit_overlays)   st->audit_overlays = sum_ov;
    if (sum_def > st->audit_defects)   st->audit_defects  = sum_def;
}

static void chk_step_audit_ref_wasm(chk_state_t *st) {
    char ref_temp_dir[256] = "";
    const char *audit_sdir = st->screenshots_dir;
    if ((!audit_sdir || !audit_sdir[0]) && st->ref_path && st->ref_path[0]) {
        snprintf(ref_temp_dir, sizeof(ref_temp_dir), "/tmp/ig_chk_ref_%d", (int)getpid());
        (void)mkdir(ref_temp_dir, 0755);
        audit_sdir = ref_temp_dir;
    }

    if (!st->build_ok || !st->bin_path[0]) {
        st->audit_skip = true;
        st->audit_ok   = false;
    } else {
        char *aav[CHK_MAX_APP_ARGS * 2 + 28];
        int aa = 0;
        aav[aa++] = st->self_exe; aav[aa++] = "audit";
        aav[aa++] = "--bin";      aav[aa++] = st->bin_path;
        aav[aa++] = "--size";     aav[aa++] = (st->size_str && st->size_str[0]) ? (char *)st->size_str : "1280x760";
        aav[aa++] = "--explore";
        if (st->dynamic_gate) aav[aa++] = "--dynamic-gate";
        aav[aa++] = "--json";
        for (int i = 0; i < st->app_argc; i++) { aav[aa++] = "--app-arg"; aav[aa++] = (char *)st->app_args[i]; }
        if (st->routes_csv && st->routes_csv[0]) { aav[aa++] = "--routes"; aav[aa++] = (char *)st->routes_csv; }
        if (audit_sdir && audit_sdir[0]) { aav[aa++] = "--screenshots-dir"; aav[aa++] = (char *)audit_sdir; }
        if (st->eff_sheet[0]) { aav[aa++] = "--contact-sheet"; aav[aa++] = st->eff_sheet; }
        aav[aa] = NULL;

        chk_exec_t ax;
        (void)chk_run_self(st->self_exe, aav, &ax);
        st->audit_ms       = ax.elapsed_ms;
        st->audit_routes   = cj_get_int(ax.out, "routes_checked", 0);
        st->audit_controls = cj_get_int(ax.out, "controls_tested", 0);
        st->audit_overlays = cj_get_int(ax.out, "overlays_tested", 0);
        st->audit_ov_cap   = cj_count_array_objs(ax.out, "overlays_captured");
        st->audit_defects  = cj_get_int(ax.out, "defect_count", 0);
        (void)cj_get_str(ax.out, "contact_sheet", st->reported_sheet, sizeof(st->reported_sheet));
        st->audit_ok       = (ax.rc == 0) && cj_get_bool(ax.out, "ok", false);
        int before = st->finding_count;
        if (!st->audit_ok) {
            cj_extract_array_findings(ax.out, "defects", "audit", 5, st->findings, &st->finding_count);
        }
        chk_parse_audit_routes(ax.out, st, !st->audit_ok);
        if (!st->audit_ok && st->finding_count == before) {
            cj_push_finding(st->findings, &st->finding_count, "audit", "AUDIT_FAILED", st->bin_path,
                            ax.err[0] ? ax.err : "igni audit --explore failed", "");
        }
        free(ax.out);
    }

    if (st->ref_path && st->ref_path[0]) {
        if (!st->build_ok || !audit_sdir || !audit_sdir[0]) {
            st->ref_ok = false;
        } else {
            char primary_slug[64] = "default";
            if (st->routes_csv && st->routes_csv[0]) {
                char r0[1][128];
                if (chk_split_routes(st->routes_csv, r0, 1) > 0 && strcmp(r0[0], "/") != 0) {
                    chk_slug(r0[0], primary_slug, sizeof(primary_slug));
                }
            }
            char ref_sheet[512] = "";
            if (st->ref_sheet && st->ref_sheet[0]) {
                snprintf(ref_sheet, sizeof(ref_sheet), "%.511s", st->ref_sheet);
            } else if (st->screenshots_dir && st->screenshots_dir[0]) {
                snprintf(ref_sheet, sizeof(ref_sheet), "%.460s/ref_diff_sheet.png", st->screenshots_dir);
            } else if (st->contact_sheet && st->contact_sheet[0]) {
                const char *slash = strrchr(st->contact_sheet, '/');
                const char *dot   = strrchr(st->contact_sheet, '.');
                if (dot && (!slash || dot > slash)) {
                    size_t stem = (size_t)(dot - st->contact_sheet);
                    if (stem > 480u) stem = 480u;
                    snprintf(ref_sheet, sizeof(ref_sheet), "%.*s_ref_diff.png", (int)stem, st->contact_sheet);
                } else {
                    snprintf(ref_sheet, sizeof(ref_sheet), "%.480s_ref_diff.png", st->contact_sheet);
                }
            }
            refdiff_run(st->ref_path, audit_sdir, primary_slug, st->max_diff_mae, ref_sheet, &st->ref_rep);
            st->ref_ok = st->ref_rep.ok;
            if (!st->ref_ok) {
                if (st->ref_rep.error[0]) {
                    cj_push_finding(st->findings, &st->finding_count, "ref_diff", "REF_DIFF_ERROR",
                                    st->ref_path, st->ref_rep.error, st->ref_rep.sheet_path);
                }
                for (int pi = 0; pi < st->ref_rep.pair_count; pi++) {
                    const refdiff_pair_t *pr = &st->ref_rep.pairs[pi];
                    if (!pr->ok) {
                        char rmsg[256];
                        if (pr->dim_mismatch) {
                            snprintf(rmsg, sizeof(rmsg), "Reference %ux%u != Current %ux%u",
                                     pr->ref_w, pr->ref_h, pr->cur_w, pr->cur_h);
                            cj_push_finding(st->findings, &st->finding_count, "ref_diff", "REF_SIZE_MISMATCH",
                                            pr->name, rmsg, st->ref_rep.sheet_path);
                        } else {
                            snprintf(rmsg, sizeof(rmsg),
                                     "MAE=%.3f > %.3f (RMSE=%.3f, changed=%.2f%%, block_shift=%.1f%%, max_delta=%d)",
                                     pr->mae, st->max_diff_mae, pr->rmse, pr->changed_px_pct,
                                     pr->block_shift_pct, pr->max_delta);
                            cj_push_finding(st->findings, &st->finding_count, "ref_diff", "REF_DIFF_EXCEEDED",
                                            pr->name, rmsg, st->ref_rep.sheet_path);
                        }
                    }
                }
            }
        }
    }
    if (ref_temp_dir[0]) chk_cleanup_temp_dir(ref_temp_dir);

    if (st->wasm_dir && st->wasm_dir[0]) {
        if (!st->build_ok || !st->bin_path[0]) {
            st->wasm_skip = true;
            st->wasm_ok   = false;
        } else {
            st->wasm_skip = false;
            char *wav[16];
            int wa = 0;
            wav[wa++] = st->self_exe; wav[wa++] = "verify";
            wav[wa++] = "--bin";      wav[wa++] = st->bin_path;
            wav[wa++] = "--wasm";     wav[wa++] = (char *)st->wasm_dir;
            if (st->routes_csv && st->routes_csv[0]) { wav[wa++] = "--routes"; wav[wa++] = (char *)st->routes_csv; }
            wav[wa++] = "--json";
            wav[wa]   = NULL;

            chk_exec_t wx;
            (void)chk_run_self(st->self_exe, wav, &wx);
            st->wasm_ms     = wx.elapsed_ms;
            st->wasm_passed = cj_get_int(wx.out, "passed", 0);
            st->wasm_total  = cj_get_int(wx.out, "total", 0);
            st->wasm_failed = cj_get_int(wx.out, "failed", 0);
            st->wasm_ok     = (wx.rc == 0) && cj_get_bool(wx.out, "ok", false);
            if (!st->wasm_ok) {
                int before = st->finding_count;
                cj_extract_array_findings(wx.out, "failures", "wasm", 5, st->findings, &st->finding_count);
                if (st->finding_count == before) {
                    cj_push_finding(st->findings, &st->finding_count, "wasm", "WASM_VERIFY_FAILED", st->wasm_dir,
                                    wx.err[0] ? wx.err : "igni verify --wasm failed", "");
                }
            }
            free(wx.out);
        }
    }
}

static void chk_emit_verdict(const chk_state_t *st, bool all_ok) {
    if (st->json_mode) {
        printf("{\"ok\":%s,\"target\":", all_ok ? "true" : "false");
        chk_json_str(st->target);
        printf(",\"bin\":"); chk_json_str(st->bin_path);
        printf(",\"total_ms\":%.1f", st->total_ms);
        printf(",\"contact_sheet\":");
        if (st->reported_sheet[0]) chk_json_str(st->reported_sheet);
        else                       fputs("null", stdout);
        if (st->ref_rep.enabled) refdiff_emit_json(&st->ref_rep);
        printf(",\"steps\":{");
        printf("\"build\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"out\":",
               st->build_ok ? "true" : "false", st->build_skip ? "true" : "false", st->build_ms);
        chk_json_str(st->build_out);
        printf("},\"lint\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"files\":%d,\"findings\":%d}",
               st->lint_ok ? "true" : "false", st->lint_skip ? "true" : "false", st->lint_ms,
               st->lint_files, st->lint_findings);
        printf(",\"verify\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"passed\":%d,\"total\":%d,\"failed\":%d}",
               st->verify_ok ? "true" : "false", st->verify_skip ? "true" : "false", st->verify_ms,
               st->verify_passed, st->verify_total, st->verify_failed);
        printf(",\"audit\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"routes\":%d,"
               "\"controls\":%d,\"overlays\":%d,\"overlays_captured\":%d,\"defects\":%d}",
               st->audit_ok ? "true" : "false", st->audit_skip ? "true" : "false", st->audit_ms,
               st->audit_routes, st->audit_controls, st->audit_overlays, st->audit_ov_cap, st->audit_defects);
        printf(",\"wasm\":{\"ok\":%s,\"skipped\":%s,\"elapsed_ms\":%.1f,\"passed\":%d,\"total\":%d,\"failed\":%d}",
               st->wasm_ok ? "true" : "false", st->wasm_skip ? "true" : "false", st->wasm_ms,
               st->wasm_passed, st->wasm_total, st->wasm_failed);
        printf("},\"findings\":[");
        for (int i = 0; i < st->finding_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"step\":"); chk_json_str(st->findings[i].step);
            printf(",\"rule\":"); chk_json_str(st->findings[i].rule);
            printf(",\"path\":"); chk_json_str(st->findings[i].path);
            printf(",\"message\":"); chk_json_str(st->findings[i].message);
            printf(",\"screenshot\":"); chk_json_str(st->findings[i].screenshot);
            putchar('}');
        }
        printf("]}\n");
        return;
    }

    printf("igni check %s\n", st->target);
    printf("  [%s] build   %s (%.0f ms)\n",
           st->build_skip ? "SKIP" : (st->build_ok ? "PASS" : "FAIL"),
           st->build_out[0] ? st->build_out : st->target, st->build_ms);
    printf("  [%s] lint    %d files, %d findings (%.0f ms)\n",
           st->lint_skip ? "SKIP" : (st->lint_ok ? "PASS" : "FAIL"),
           st->lint_files, st->lint_findings, st->lint_ms);
    printf("  [%s] verify  %d/%d matrix cases (%.0f ms)\n",
           st->verify_skip ? "SKIP" : (st->verify_ok ? "PASS" : "FAIL"),
           st->verify_passed, st->verify_total, st->verify_ms);
    printf("  [%s] audit   %d routes, %d controls, %d overlays (%d captured), %d defects (%.0f ms)\n",
           st->audit_skip ? "SKIP" : (st->audit_ok ? "PASS" : "FAIL"),
           st->audit_routes, st->audit_controls, st->audit_overlays, st->audit_ov_cap, st->audit_defects, st->audit_ms);
    if (!st->wasm_skip) {
        printf("  [%s] wasm    %d/%d parity checks (%.0f ms)\n",
               st->wasm_ok ? "PASS" : "FAIL", st->wasm_passed, st->wasm_total, st->wasm_ms);
    }
    if (st->ref_rep.enabled) {
        printf("  [%s] refdiff %d pair%s, max_mae=%.3f (limit %.3f)%s%s\n",
               st->ref_rep.ok ? "PASS" : "FAIL", st->ref_rep.pair_count,
               st->ref_rep.pair_count == 1 ? "" : "s",
               st->ref_rep.worst_mae, st->ref_rep.max_diff_mae,
               st->ref_rep.sheet_path[0] ? " -> " : "", st->ref_rep.sheet_path);
    }
    if (st->reported_sheet[0]) printf("  sheet: %s\n", st->reported_sheet);
    for (int i = 0; i < st->finding_count; i++) {
        printf("    * [%s | %s] %s: %s%s%s\n",
               st->findings[i].step, st->findings[i].rule, st->findings[i].path, st->findings[i].message,
               st->findings[i].screenshot[0] ? " -> " : "", st->findings[i].screenshot);
    }
    printf("igni check: %s (%.0f ms)\n", all_ok ? "PASS" : "FAIL", st->total_ms);
}

int igni_cmd_check(int argc, char **argv) {
    chk_state_t st;
    memset(&st, 0, sizeof(st));
    st.max_diff_mae = 0.25;
    st.dynamic_gate = true;
    st.build_ok = st.lint_ok = st.verify_ok = st.audit_ok = st.ref_ok = st.wasm_ok = true;
    st.wasm_skip = true;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            chk_usage();
            return 0;
        } else if (strcmp(argv[i], "--routes") == 0 && i + 1 < argc)          st.routes_csv = argv[++i];
        else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc)              st.size_str = argv[++i];
        else if (strcmp(argv[i], "--app-arg") == 0 && i + 1 < argc) {
            if (st.app_argc >= CHK_MAX_APP_ARGS) {
                fprintf(stderr, "igni check: too many --app-arg options (max %d)\n", CHK_MAX_APP_ARGS);
                return 2;
            }
            st.app_args[st.app_argc++] = argv[++i];
        } else if (strcmp(argv[i], "--wasm") == 0 && i + 1 < argc)            st.wasm_dir = argv[++i];
        else if (strcmp(argv[i], "--screenshots-dir") == 0 && i + 1 < argc)   st.screenshots_dir = argv[++i];
        else if (strcmp(argv[i], "--contact-sheet") == 0 && i + 1 < argc)     st.contact_sheet = argv[++i];
        else if (strcmp(argv[i], "--ref-sheet") == 0 && i + 1 < argc)         st.ref_sheet = argv[++i];
        else if (strcmp(argv[i], "--sdk") == 0 && i + 1 < argc)               st.sdk_dir = argv[++i];
        else if (strcmp(argv[i], "--ref") == 0 && i + 1 < argc)               st.ref_path = argv[++i];
        else if (strcmp(argv[i], "--max-diff-mae") == 0 && i + 1 < argc) {
            st.max_diff_mae = ig_tool_strtod(argv[++i], NULL);
            if (st.max_diff_mae < 0.0) st.max_diff_mae = 0.0;
        } else if (strcmp(argv[i], "--no-dynamic-gate") == 0) st.dynamic_gate = false;
        else if (strcmp(argv[i], "--stress-text") == 0)       st.stress_text = true;
        else if (strcmp(argv[i], "--release") == 0)           st.release_mode = true;
        else if (strcmp(argv[i], "--json") == 0)              st.json_mode = true;
        else if (argv[i][0] == '-') {
            fprintf(stderr, "igni check: unknown option '%s' (run `igni check --help`)\n", argv[i]);
            return 2;
        } else if (!st.target) {
            st.target = argv[i];
        } else {
            fprintf(stderr, "igni check: unexpected extra argument '%s'\n", argv[i]);
            return 2;
        }
    }

    if (!st.target || !st.target[0]) {
        fprintf(stderr, "igni check: <app-dir-or-bin> is required (run `igni check --help`)\n");
        return 2;
    }
    struct stat tst;
    if (stat(st.target, &tst) != 0) {
        fprintf(stderr, "igni check: cannot access '%s': %s\n", st.target, strerror(errno));
        return 2;
    }
    st.is_dir  = S_ISDIR(tst.st_mode);
    st.is_csrc = S_ISREG(tst.st_mode) && chk_ends_with(st.target, ".c");
    st.is_bin  = S_ISREG(tst.st_mode) && !st.is_csrc && (access(st.target, X_OK) == 0);
    if (!st.is_dir && !st.is_csrc && !st.is_bin) {
        fprintf(stderr, "igni check: '%s' must be a project directory, .c source, or executable binary\n", st.target);
        return 2;
    }

    ssize_t slen = readlink("/proc/self/exe", st.self_exe, sizeof(st.self_exe) - 1u);
    if (slen > 0) st.self_exe[slen] = '\0';
    else          snprintf(st.self_exe, sizeof(st.self_exe), "%s", argv[0]);

    if (st.contact_sheet && st.contact_sheet[0]) {
        snprintf(st.eff_sheet, sizeof(st.eff_sheet), "%.511s", st.contact_sheet);
    } else if (st.screenshots_dir && st.screenshots_dir[0]) {
        snprintf(st.eff_sheet, sizeof(st.eff_sheet), "%.480s/contact_sheet.png", st.screenshots_dir);
    }

    double t_all0 = chk_now_ms();
    chk_step_build_and_lint(&st);
    chk_step_verify(&st);
    chk_step_audit_ref_wasm(&st);
    st.total_ms = chk_now_ms() - t_all0;

    bool all_ok = st.build_ok && st.lint_ok && st.verify_ok && st.audit_ok && st.ref_ok && st.wasm_ok;
    chk_emit_verdict(&st, all_ok);
    return all_ok ? 0 : 1;
}
