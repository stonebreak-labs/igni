/*
 * igni verify — Standalone Pure-C11 Warm-Worker Parallel Matrix Auditor for libigni.
 *
 * Fans out view x viewport x dpi x font-size x theme audit cases across a persistent pool of
 * warm headless `--ctl-sock` workers with AF_UNIX sliding-window command pipelining
 * (eliminating both repeated Vulkan/FreeType/Fontconfig cold startups AND intermediate
 * offscreen frame stalls), with automatic fallback to one-shot `--audit-json` for
 * binaries that do not expose `--ctl-sock`. Zero Python, PR_SET_PDEATHSIG cleanup.
 *
 * Usage:
 *   igni verify --bin ./bin/my-app \
 *     --view "home:" --view "docs:--route #/docs" ... \
 *     --viewports 310x620,760x620 \
 *     --dpi 1.0,1.25 \
 *     --fonts 12,16,20 \
 *     --themes dark,light \
 *     [--wcag-200] [--out-dir /tmp/pngs] [--jobs N] [--one-shot] [--quiet] [--json]
 */
#define _XOPEN_SOURCE 700

#include "igni_cmds.h"
#include "ig_wasm_verify.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_VIEWS    64
#define MAX_ITEMS    16
#define MAX_CASES    8192
#define MAX_ARGS     48
#define MAX_WORKERS  32
#define OUT_BUF_CAP  16384
#define PIPE_WIN     4

typedef struct {
    char name[64];
    char extra[256];
    char route_arg[192];
    char base_extra[256];
    bool has_route_flag;
} view_spec_t;

typedef struct {
    char id[160];
    char bin[256];
    char extra[256];
    char route_arg[192];
    char base_extra[256];
    bool has_route_flag;
    char vp[32];
    char dpi[16];
    char font[16];
    char theme[16];
    char png_path[512];
} matrix_case_t;

typedef struct {
    bool ok;
    int  rc;
    char rule[64];
    char message[256];
} case_result_t;

typedef struct {
    int *case_indices;
    int  count;
    int  cap;
    char vp[32];
    char dpi[16];
    char font[16];
    char base_extra[256];
} work_group_t;

static matrix_case_t g_cases[MAX_CASES];
static case_result_t g_results[MAX_CASES];
static int           g_ncases = 0;

static work_group_t  g_groups[MAX_CASES];
static int           g_ngroups = 0;
static int           g_next_group = 0;
static pthread_mutex_t g_queue_mu = PTHREAD_MUTEX_INITIALIZER;

static bool          g_multi_view = false;
static bool          g_force_oneshot = false;
static bool          g_ctl_unsupported = false;

/* ==================== Utilities & JSON ==================== */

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

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&ts, NULL);
}

static int split_csv(const char *s, char out[][32], int max_n) {
    int n = 0;
    const char *p = s;
    while (*p && n < max_n) {
        while (*p && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (!*p) break;
        const char *q = p;
        while (*q && *q != ',') q++;
        size_t len = (size_t)(q - p);
        while (len > 0 && isspace((unsigned char)p[len - 1])) len--;
        if (len > 0 && len < 32) {
            memcpy(out[n], p, len);
            out[n][len] = '\0';
            n++;
        }
        p = *q ? q + 1 : q;
    }
    return n;
}

static int split_words(char *s, char **argv, int max_n) {
    int n = 0;
    char *p = s;
    while (*p && n < max_n) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        if (*p == '"' || *p == '\'') {
            char q = *p++;
            argv[n++] = p;
            while (*p && *p != q) p++;
            if (*p) *p++ = '\0';
        } else {
            argv[n++] = p;
            while (*p && !isspace((unsigned char)*p)) p++;
            if (*p) *p++ = '\0';
        }
    }
    return n;
}

static void parse_view_extra(view_spec_t *v) {
    v->route_arg[0] = '\0';
    v->base_extra[0] = '\0';
    v->has_route_flag = false;

    char copy[256];
    snprintf(copy, sizeof(copy), "%s", v->extra);
    char *toks[MAX_ARGS];
    int nt = split_words(copy, toks, MAX_ARGS);
    size_t bpos = 0u;
    for (int i = 0; i < nt; i++) {
        if (strcmp(toks[i], "--route") == 0 && i + 1 < nt) {
            v->has_route_flag = true;
            snprintf(v->route_arg, sizeof(v->route_arg), "%s", toks[++i]);
        } else {
            size_t tl = strlen(toks[i]);
            if (bpos > 0u && bpos + 1u < sizeof(v->base_extra)) {
                v->base_extra[bpos++] = ' ';
            }
            if (bpos + tl < sizeof(v->base_extra)) {
                memcpy(v->base_extra + bpos, toks[i], tl);
                bpos += tl;
                v->base_extra[bpos] = '\0';
            }
        }
    }
}

static bool output_has_ok_true(const char *buf) {
    if (!buf) return false;
    const char *p = buf;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        while (len > 0 && isspace((unsigned char)*p)) { p++; len--; }
        if (len >= 8 && p[0] == '{') {
            char line[4096];
            size_t cl = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
            memcpy(line, p, cl);
            line[cl] = '\0';
            if (strstr(line, "\"ok\":true") != NULL || strstr(line, "\"ok\": true") != NULL) {
                return true;
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    return false;
}

static void fill_failure(case_result_t *r, int rc, const char *buf) {
    r->ok = false;
    r->rc = rc;
    snprintf(r->rule, sizeof(r->rule), "VERIFY_MATRIX_FAIL");
    if (buf) {
        const char *cp = strstr(buf, "\"code\":\"");
        if (cp) {
            cp += 8;
            const char *ce = strchr(cp, '"');
            if (ce && ce > cp) {
                size_t cl = (size_t)(ce - cp);
                if (cl >= sizeof(r->rule)) cl = sizeof(r->rule) - 1u;
                memcpy(r->rule, cp, cl);
                r->rule[cl] = '\0';
            }
        }
        snprintf(r->message, sizeof(r->message), "%.240s", buf);
    } else {
        r->message[0] = '\0';
    }
}

/* ==================== Pipelined AF_UNIX Control Socket Client ==================== */

static int ctl_open_write(const char *sock, const char *cmd) {
#ifdef SOCK_CLOEXEC
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
#else
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd >= 0) (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
#endif
    if (fd < 0) return -1;
    struct timeval tv;
    tv.tv_sec  = 10;
    tv.tv_usec = 0;
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }

    char wire[1024];
    int wn = snprintf(wire, sizeof(wire), "%s\n", cmd);
    if (wn <= 0 || (size_t)wn >= sizeof(wire)) {
        close(fd);
        return -1;
    }
    size_t sent = 0u;
    while (sent < (size_t)wn) {
#ifdef MSG_NOSIGNAL
        ssize_t n = send(fd, wire + sent, (size_t)wn - sent, MSG_NOSIGNAL);
#else
        ssize_t n = write(fd, wire + sent, (size_t)wn - sent);
#endif
        if (n < 0) {
            if (errno == EINTR) continue;
            close(fd);
            return -1;
        }
        if (n == 0) {
            close(fd);
            return -1;
        }
        sent += (size_t)n;
    }
    return fd;
}

static bool ctl_read_close(int fd, char *resp, size_t resp_cap) {
    if (resp && resp_cap > 0u) resp[0] = '\0';
    if (fd < 0) return false;
    size_t len = 0u;
    for (;;) {
        char tmp[2048];
        ssize_t r = read(fd, tmp, sizeof(tmp));
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            break;
        }
        if (resp && resp_cap > 1u && len + 1u < resp_cap) {
            size_t avail = resp_cap - 1u - len;
            size_t cp = (size_t)r < avail ? (size_t)r : avail;
            memcpy(resp + len, tmp, cp);
            len += cp;
            resp[len] = '\0';
        }
    }
    close(fd);
    return len > 0u;
}

static bool ctl_send(const char *sock, const char *cmd, char *resp, size_t resp_cap) {
    int fd = ctl_open_write(sock, cmd);
    if (fd < 0) {
        if (resp && resp_cap > 0u) resp[0] = '\0';
        return false;
    }
    return ctl_read_close(fd, resp, resp_cap);
}

static bool extract_json_str_val(const char *json, const char *key, char *out, size_t cap) {
    if (out && cap > 0u) out[0] = '\0';
    if (!json || !key) return false;
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    size_t pos = 0u;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) p++;
        if (out && pos + 1u < cap) out[pos++] = *p;
        p++;
    }
    if (out && cap > 0u) out[pos] = '\0';
    return (*p == '"');
}

/* ==================== One-Shot Fallback Execution ==================== */

static void run_one_shot_case(int case_idx) {
    const matrix_case_t *c = &g_cases[case_idx];
    case_result_t *res = &g_results[case_idx];

    int pfd[2];
    if (pipe(pfd) != 0) {
        fill_failure(res, 127, strerror(errno));
        return;
    }
    (void)fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[1], F_SETFD, FD_CLOEXEC);

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        fill_failure(res, 127, strerror(errno));
        return;
    }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);

        char extra_copy[256];
        snprintf(extra_copy, sizeof(extra_copy), "%s", c->extra);
        char *argv[MAX_ARGS];
        int argc = 0;
        argv[argc++] = (char *)c->bin;
        argc += split_words(extra_copy, argv + argc, MAX_ARGS - 14);
        argv[argc++] = "--size";
        argv[argc++] = (char *)c->vp;
        if (c->dpi[0]) {
            argv[argc++] = "--dpi";
            argv[argc++] = (char *)c->dpi;
        }
        argv[argc++] = "--font-size";
        argv[argc++] = (char *)c->font;
        argv[argc++] = "--theme";
        argv[argc++] = (char *)c->theme;
        argv[argc++] = "--audit-json";
        if (c->png_path[0]) {
            argv[argc++] = "--render-png";
            argv[argc++] = (char *)c->png_path;
        }
        argv[argc] = NULL;
        execvp(argv[0], argv);
        _exit(127);
    }

    close(pfd[1]);
    char buf[OUT_BUF_CAP];
    size_t len = 0u;
    buf[0] = '\0';
    for (;;) {
        char tmp[2048];
        ssize_t r = read(pfd[0], tmp, sizeof(tmp));
        if (r > 0) {
            size_t avail = OUT_BUF_CAP - 1u - len;
            size_t cp = (size_t)r < avail ? (size_t)r : avail;
            if (cp > 0u) {
                memcpy(buf + len, tmp, cp);
                len += cp;
                buf[len] = '\0';
            }
        } else if (r == 0) {
            break;
        } else {
            if (errno == EINTR) continue;
            break;
        }
    }
    close(pfd[0]);

    int st = 0;
    (void)waitpid(pid, &st, 0);
    int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    if (rc == 0 && output_has_ok_true(buf)) {
        res->ok = true;
        res->rc = 0;
    } else {
        fill_failure(res, rc, buf);
    }
}

/* ==================== Warm Headless Worker + Sliding-Window Pipeline ==================== */

typedef struct {
    int   slot_id;
    pid_t pid;
    char  sock[256];
    char  bin[256];
    char  base_extra[256];
    char  cur_vp[32];
    char  cur_dpi[16];
    char  cur_font[16];
    char  cur_theme[16];
    char  cur_route[192];
    char  default_route[192];
    bool  alive;
} warm_worker_t;

typedef enum {
    PCMD_SETUP = 0,
    PCMD_AUDIT,
    PCMD_SCREENSHOT
} pipe_cmd_kind_t;

typedef struct {
    pipe_cmd_kind_t kind;
    int             case_idx;
    char            text[640];
} pipe_cmd_t;

static void warm_worker_stop(warm_worker_t *w) {
    if (w->alive && w->pid > 0) {
        char resp[256];
        (void)ctl_send(w->sock, "quit", resp, sizeof(resp));
        bool reaped = false;
        for (int i = 0; i < 100; i++) {
            int st = 0;
            if (waitpid(w->pid, &st, WNOHANG) == w->pid) {
                reaped = true;
                break;
            }
            sleep_ms(2);
        }
        if (!reaped) {
            kill(w->pid, SIGKILL);
            (void)waitpid(w->pid, NULL, 0);
        }
    }
    if (w->sock[0]) unlink(w->sock);
    w->pid   = -1;
    w->alive = false;
}

static bool warm_worker_start(warm_worker_t *w, const matrix_case_t *seed) {
    warm_worker_stop(w);
    snprintf(w->sock, sizeof(w->sock), "/tmp/ig_vfy_%d_%d.sock", (int)getpid(), w->slot_id);
    unlink(w->sock);

    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            (void)dup2(devnull, STDOUT_FILENO);
            (void)dup2(devnull, STDERR_FILENO);
            close(devnull);
        }

        char extra_copy[256];
        snprintf(extra_copy, sizeof(extra_copy), "%s", seed->base_extra);
        char *argv[MAX_ARGS];
        int argc = 0;
        argv[argc++] = (char *)seed->bin;
        argc += split_words(extra_copy, argv + argc, MAX_ARGS - 18);
        argv[argc++] = "--headless";
        argv[argc++] = "--size";
        argv[argc++] = (char *)seed->vp;
        if (seed->dpi[0]) {
            argv[argc++] = "--dpi";
            argv[argc++] = (char *)seed->dpi;
        }
        argv[argc++] = "--font-size";
        argv[argc++] = (char *)seed->font;
        argv[argc++] = "--theme";
        argv[argc++] = (char *)seed->theme;
        if (seed->has_route_flag && seed->route_arg[0]) {
            argv[argc++] = "--route";
            argv[argc++] = (char *)seed->route_arg;
        }
        argv[argc++] = "--ctl-sock";
        argv[argc++] = w->sock;
        argv[argc] = NULL;
        execvp(argv[0], argv);
        _exit(127);
    }

    w->pid = pid;
    char resp[512];
    bool ready = false;
    for (int attempt = 0; attempt < 750; attempt++) {
        /* Probe directly with `route` (or `ping` fallback) so boot saves a roundtrip */
        if (ctl_send(w->sock, "route", resp, sizeof(resp)) && strstr(resp, "\"ok\":true")) {
            ready = true;
            break;
        }
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) {
            w->pid = -1;
            unlink(w->sock);
            return false;
        }
        sleep_ms(attempt < 250 ? 2 : 10);
    }

    if (!ready) {
        kill(pid, SIGKILL);
        (void)waitpid(pid, NULL, 0);
        w->pid = -1;
        unlink(w->sock);
        return false;
    }

    w->alive = true;
    snprintf(w->bin, sizeof(w->bin), "%s", seed->bin);
    snprintf(w->base_extra, sizeof(w->base_extra), "%s", seed->base_extra);
    snprintf(w->cur_vp, sizeof(w->cur_vp), "%s", seed->vp);
    snprintf(w->cur_dpi, sizeof(w->cur_dpi), "%s", seed->dpi);
    snprintf(w->cur_font, sizeof(w->cur_font), "%s", seed->font);
    snprintf(w->cur_theme, sizeof(w->cur_theme), "%s", seed->theme);

    char cur_r[192] = "";
    (void)extract_json_str_val(resp, "route", cur_r, sizeof(cur_r));
    snprintf(w->cur_route, sizeof(w->cur_route), "%s", cur_r);
    if (!seed->has_route_flag) {
        snprintf(w->default_route, sizeof(w->default_route), "%s", cur_r[0] ? cur_r : "#/");
    } else {
        snprintf(w->default_route, sizeof(w->default_route), "#/");
    }
    return true;
}

static bool parse_vp_wh(const char *vp, int *out_w, int *out_h) {
    int w = 0, h = 0;
    if (sscanf(vp, "%dx%d", &w, &h) == 2 && w >= 100 && h >= 100) {
        *out_w = w;
        *out_h = h;
        return true;
    }
    return false;
}

static bool warm_worker_run_group(warm_worker_t *w, const work_group_t *grp) {
    if (grp->count <= 0) return true;
    const matrix_case_t *seed = &g_cases[grp->case_indices[0]];

    if (!w->alive || strcmp(w->base_extra, seed->base_extra) != 0) {
        if (!warm_worker_start(w, seed)) {
            return false;
        }
    }

    int cap = grp->count * 7 + 4;
    pipe_cmd_t *cmds = (pipe_cmd_t *)malloc((size_t)cap * sizeof(pipe_cmd_t));
    int *fds         = (int *)malloc((size_t)cap * sizeof(int));
    bool *need_one   = (bool *)calloc((size_t)grp->count, sizeof(bool));
    bool *done_case  = (bool *)calloc((size_t)grp->count, sizeof(bool));
    if (!cmds || !fds || !need_one || !done_case) {
        free(cmds); free(fds); free(need_one); free(done_case);
        return false;
    }

    int ncmds = 0;
    for (int k = 0; k < grp->count; k++) {
        int ci = grp->case_indices[k];
        const matrix_case_t *c = &g_cases[ci];

        if (strcmp(w->cur_vp, c->vp) != 0) {
            int vw = 0, vh = 0;
            if (!parse_vp_wh(c->vp, &vw, &vh)) {
                need_one[k] = true;
                continue;
            }
            pipe_cmd_t *pc = &cmds[ncmds++];
            pc->kind = PCMD_SETUP;
            pc->case_idx = k;
            snprintf(pc->text, sizeof(pc->text), "resize %d %d", vw, vh);
            snprintf(w->cur_vp, sizeof(w->cur_vp), "%s", c->vp);
        }

        if (c->dpi[0] && strcmp(w->cur_dpi, c->dpi) != 0) {
            pipe_cmd_t *pc = &cmds[ncmds++];
            pc->kind = PCMD_SETUP;
            pc->case_idx = k;
            snprintf(pc->text, sizeof(pc->text), "dpi %s", c->dpi);
            snprintf(w->cur_dpi, sizeof(w->cur_dpi), "%s", c->dpi);
        }

        if (strcmp(w->cur_font, c->font) != 0) {
            pipe_cmd_t *pc = &cmds[ncmds++];
            pc->kind = PCMD_SETUP;
            pc->case_idx = k;
            snprintf(pc->text, sizeof(pc->text), "font %s", c->font);
            snprintf(w->cur_font, sizeof(w->cur_font), "%s", c->font);
        }

        if (g_multi_view || c->has_route_flag) {
            const char *target_r = (c->has_route_flag && c->route_arg[0])
                                 ? c->route_arg
                                 : (w->default_route[0] ? w->default_route : "#/");
            if (strcmp(w->cur_route, target_r) != 0) {
                pipe_cmd_t *pc = &cmds[ncmds++];
                pc->kind = PCMD_SETUP;
                pc->case_idx = k;
                snprintf(pc->text, sizeof(pc->text), "route \"%s\"", target_r);
                snprintf(w->cur_route, sizeof(w->cur_route), "%s", target_r);
            }
        }

        if (strcmp(w->cur_theme, c->theme) != 0) {
            pipe_cmd_t *pc = &cmds[ncmds++];
            pc->kind = PCMD_SETUP;
            pc->case_idx = k;
            snprintf(pc->text, sizeof(pc->text), "theme %s", c->theme);
            snprintf(w->cur_theme, sizeof(w->cur_theme), "%s", c->theme);
        }

        {
            pipe_cmd_t *pc = &cmds[ncmds++];
            pc->kind = PCMD_AUDIT;
            pc->case_idx = k;
            snprintf(pc->text, sizeof(pc->text), "audit");
        }

        if (c->png_path[0]) {
            pipe_cmd_t *pc = &cmds[ncmds++];
            pc->kind = PCMD_SCREENSHOT;
            pc->case_idx = k;
            snprintf(pc->text, sizeof(pc->text), "screenshot %s", c->png_path);
        }
    }

    /*
     * Stream all commands through a sliding window of PIPE_WIN (4) concurrent AF_UNIX
     * connections. Because the server drains its listen(8) backlog continuously before
     * re-entering offscreen Vulkan rendering, keeping >= 1 next command pre-queued
     * avoids ~40ms wasted headless renders between audit cells!
     */
    int sent = 0, recvd = 0;
    bool pipe_broken = false;
    char resp[OUT_BUF_CAP];

    while (recvd < ncmds) {
        while (!pipe_broken && sent < ncmds && (sent - recvd) < PIPE_WIN) {
            fds[sent] = ctl_open_write(w->sock, cmds[sent].text);
            if (fds[sent] < 0) {
                pipe_broken = true;
                w->alive = false;
                break;
            }
            sent++;
        }
        if (recvd >= sent) break;

        bool got = ctl_read_close(fds[recvd], resp, sizeof(resp));
        const pipe_cmd_t *pc = &cmds[recvd];
        int k = pc->case_idx;
        int ci = grp->case_indices[k];

        if (!got) {
            pipe_broken = true;
            w->alive = false;
            need_one[k] = true;
        } else if (pc->kind == PCMD_SETUP) {
            if (!strstr(resp, "\"ok\":true")) {
                need_one[k] = true;
            }
        } else if (pc->kind == PCMD_AUDIT) {
            if (output_has_ok_true(resp)) {
                g_results[ci].ok = true;
                g_results[ci].rc = 0;
                done_case[k] = true;
            } else {
                /* Never mask live resize/font-zoom audit failures behind cold one-shot retries! */
                fill_failure(&g_results[ci], 1, resp);
                done_case[k] = true;
            }
        } else if (pc->kind == PCMD_SCREENSHOT) {
            if (!strstr(resp, "\"ok\":true")) {
                need_one[k] = true;
                done_case[k] = false;
            }
        }
        recvd++;
    }

    /* Close any remaining open fds on broken pipe */
    for (int i = recvd; i < sent; i++) {
        if (fds[i] >= 0) close(fds[i]);
    }

    /* Confirm/fallback any case that didn't complete cleanly on the warm worker */
    for (int k = 0; k < grp->count; k++) {
        if (need_one[k] || !done_case[k]) {
            run_one_shot_case(grp->case_indices[k]);
        }
    }

    free(cmds);
    free(fds);
    free(need_one);
    free(done_case);
    return true;
}

typedef struct {
    int slot_id;
} thread_arg_t;

static void *worker_thread_main(void *arg) {
    thread_arg_t *ta = (thread_arg_t *)arg;
    warm_worker_t w;
    memset(&w, 0, sizeof(w));
    w.slot_id = ta->slot_id;
    w.pid = -1;

    for (;;) {
        pthread_mutex_lock(&g_queue_mu);
        int gi = g_next_group;
        if (gi < g_ngroups) g_next_group++;
        bool use_oneshot = g_force_oneshot || g_ctl_unsupported;
        pthread_mutex_unlock(&g_queue_mu);

        if (gi >= g_ngroups) break;

        const work_group_t *grp = &g_groups[gi];
        if (use_oneshot) {
            for (int k = 0; k < grp->count; k++) {
                run_one_shot_case(grp->case_indices[k]);
            }
            continue;
        }

        if (!warm_worker_run_group(&w, grp)) {
            /* Binary doesn't support --ctl-sock; switch pool to one-shot fallback */
            if (!w.alive && !g_ctl_unsupported) {
                pthread_mutex_lock(&g_queue_mu);
                g_ctl_unsupported = true;
                pthread_mutex_unlock(&g_queue_mu);
            }
            for (int k = 0; k < grp->count; k++) {
                run_one_shot_case(grp->case_indices[k]);
            }
        }
    }

    warm_worker_stop(&w);
    return NULL;
}

/* ==================== Group Partitioning ==================== */

static void free_work_groups(void) {
    for (int g = 0; g < g_ngroups; g++) {
        free(g_groups[g].case_indices);
        g_groups[g].case_indices = NULL;
        g_groups[g].count = 0;
        g_groups[g].cap = 0;
    }
    g_ngroups = 0;
    g_next_group = 0;
}

static bool group_push_case(work_group_t *g, int case_idx) {
    if (g->count >= g->cap) {
        int ncap = g->cap > 0 ? g->cap * 2 : 16;
        int *ni = (int *)realloc(g->case_indices, (size_t)ncap * sizeof(int));
        if (!ni) return false;
        g->case_indices = ni;
        g->cap = ncap;
    }
    g->case_indices[g->count++] = case_idx;
    return true;
}

static void build_work_groups(int nviews, int max_jobs) {
    free_work_groups();

    if (g_force_oneshot) {
        for (int i = 0; i < g_ncases; i++) {
            work_group_t *g = &g_groups[g_ngroups++];
            memset(g, 0, sizeof(*g));
            (void)group_push_case(g, i);
        }
        return;
    }

    if (nviews >= 2) {
        /*
         * Multi-view routed apps: group by (base_extra, vp, dpi, font) so every warm worker
         * boots ONCE at the exact (vp, dpi, font) and sweeps all views x themes with 0 mount-time
         * breakpoint drift! Split large groups when we have spare worker cores.
         */
        for (int i = 0; i < g_ncases; i++) {
            const matrix_case_t *c = &g_cases[i];
            int found = -1;
            for (int g = 0; g < g_ngroups; g++) {
                if (strcmp(g_groups[g].vp, c->vp) == 0 &&
                    strcmp(g_groups[g].dpi, c->dpi) == 0 &&
                    strcmp(g_groups[g].font, c->font) == 0 &&
                    strcmp(g_groups[g].base_extra, c->base_extra) == 0) {
                    found = g;
                    break;
                }
            }
            if (found < 0) {
                found = g_ngroups++;
                memset(&g_groups[found], 0, sizeof(g_groups[found]));
                snprintf(g_groups[found].vp, sizeof(g_groups[found].vp), "%s", c->vp);
                snprintf(g_groups[found].dpi, sizeof(g_groups[found].dpi), "%s", c->dpi);
                snprintf(g_groups[found].font, sizeof(g_groups[found].font), "%s", c->font);
                snprintf(g_groups[found].base_extra, sizeof(g_groups[found].base_extra), "%s", c->base_extra);
            }
            (void)group_push_case(&g_groups[found], i);
        }

        /* Split hefty groups across spare worker slots for maximum parallelism */
        while (g_ngroups < max_jobs && g_ngroups < MAX_CASES) {
            int best = -1;
            for (int g = 0; g < g_ngroups; g++) {
                if (g_groups[g].count >= 12 &&
                    (best < 0 || g_groups[g].count > g_groups[best].count)) {
                    best = g;
                }
            }
            if (best < 0) break;
            work_group_t *src = &g_groups[best];
            work_group_t *dst = &g_groups[g_ngroups++];
            memset(dst, 0, sizeof(*dst));
            int half = src->count / 2;
            int tail = src->count - half;
            memcpy(dst->vp, src->vp, sizeof(dst->vp));
            memcpy(dst->dpi, src->dpi, sizeof(dst->dpi));
            memcpy(dst->font, src->font, sizeof(dst->font));
            memcpy(dst->base_extra, src->base_extra, sizeof(dst->base_extra));
            for (int k = 0; k < tail; k++) {
                (void)group_push_case(dst, src->case_indices[half + k]);
            }
            src->count = half;
        }
    } else {
        /*
         * Single-view apps (e.g. 30-case hello, 36-case sysmon/notes):
         * Partition across warm workers (target ~6 cases per warm worker, capped at max_jobs)
         * so each worker boots ONCE and pipelines resize/dpi/font/theme/audit!
         */
        int target_workers = (g_ncases + 5) / 6;
        if (target_workers < 1) target_workers = 1;
        if (target_workers > max_jobs) target_workers = max_jobs;
        if (target_workers > g_ncases) target_workers = g_ncases;

        int per = (g_ncases + target_workers - 1) / target_workers;
        for (int start = 0; start < g_ncases; start += per) {
            work_group_t *g = &g_groups[g_ngroups++];
            memset(g, 0, sizeof(*g));
            for (int i = start; i < start + per && i < g_ncases; i++) {
                (void)group_push_case(g, i);
            }
        }
    }
}

/* ==================== WASM Parity JSON & Human Formatters ==================== */

static void emit_wasm_rt_json(const wv_runtime_res_t *rt) {
    printf("{\"browser\":"); json_str(rt->browser);
    printf(",\"renderer\":"); json_str(rt->renderer);
    printf(",\"available\":%s,\"skipped\":%s",
           rt->available ? "true" : "false",
           rt->skipped ? "true" : "false");
    if (rt->skip_reason[0]) {
        printf(",\"skip_reason\":"); json_str(rt->skip_reason);
    }
    printf(",\"frame_count\":%d,\"gpu_busy_deferrals\":%d,\"deferral_ratio\":%.4f",
           rt->frame_count, rt->gpu_busy_deferrals, rt->deferral_ratio);
    printf(",\"errors\":[");
    int en = rt->error_count < WV_MAX_LOGS ? rt->error_count : WV_MAX_LOGS;
    for (int i = 0; i < en; i++) {
        if (i > 0) putchar(',');
        json_str(rt->errors[i]);
    }
    printf("],\"warnings\":[");
    int wn = rt->warning_count < WV_MAX_LOGS ? rt->warning_count : WV_MAX_LOGS;
    for (int i = 0; i < wn; i++) {
        if (i > 0) putchar(',');
        json_str(rt->warnings[i]);
    }
    putchar(']');
    if (rt->has_geom) {
        printf(",\"geometry\":{\"viewport\":"); json_str(rt->geom.viewport);
        printf(",\"matched_nodes\":%d,\"missing_required\":%d,\"max_rect_delta_px\":%.2f,\"ok\":%s}",
               rt->geom.matched_nodes, rt->geom.missing_required,
               rt->geom.max_rect_delta, rt->geom.ok ? "true" : "false");
    }
    if (rt->routes_checked > 0) {
        printf(",\"routes_checked\":%d", rt->routes_checked);
    }
    printf(",\"ok\":%s}", rt->ok ? "true" : "false");
}

static void emit_wasm_parity_json(const wv_config_t *wcfg, const wv_report_t *wrep) {
    printf(",\"wasm_parity\":{\"ok\":%s,\"site_dir\":", wrep->ok ? "true" : "false");
    json_str(wcfg->site_dir);
    printf(",\"elapsed_ms\":%.1f,\"thresholds\":{\"max_rect_delta_px\":%.2f,\"max_full_mae\":%.2f,\"max_region_mae\":%.2f}",
           wrep->elapsed_ms, wcfg->max_rect_delta, wcfg->max_full_mae, wcfg->max_region_mae);
    if (wrep->fatal_error[0]) {
        printf(",\"fatal_error\":"); json_str(wrep->fatal_error);
    }
    printf(",\"geometry\":{\"ok\":%s,\"viewports\":[", wrep->geom_ok ? "true" : "false");
    for (int i = 0; i < wrep->ngeom; i++) {
        const wv_geom_res_t *g = &wrep->geom[i];
        if (i > 0) putchar(',');
        printf("{\"viewport\":"); json_str(g->viewport);
        printf(",\"size\":\"%dx%d\",\"dpr\":%.3f,\"browser_dpr\":%.3f,\"canvas\":[%d,%d],"
               "\"a11y_count\":%d,\"matched_nodes\":%d,\"missing_required\":%d,"
               "\"max_rect_delta_px\":%.2f,\"ok\":%s",
               g->width, g->height, g->dpr, g->browser_dpr, g->canvas_w, g->canvas_h,
               g->a11y_count, g->matched_nodes, g->missing_required,
               g->max_rect_delta, g->ok ? "true" : "false");
        if (g->worst_node[0]) {
            printf(",\"worst_node\":"); json_str(g->worst_node);
        }
        if (g->error[0]) {
            printf(",\"error\":"); json_str(g->error);
        }
        putchar('}');
    }
    printf("]}");

    printf(",\"zoom_out\":{\"enabled\":%s,\"ok\":%s",
           wrep->zoom.enabled ? "true" : "false",
           wrep->zoom_ok ? "true" : "false");
    if (wrep->zoom.enabled) {
        printf(",\"logical\":[%d,%d],\"dpr\":%.3f,\"browser_dpr\":%.3f,"
               "\"canvas\":[%d,%d],\"max_allowed\":[%d,%d]",
               wrep->zoom.logical_w, wrep->zoom.logical_h, wrep->zoom.dpr,
               wrep->zoom.browser_dpr, wrep->zoom.canvas_w, wrep->zoom.canvas_h,
               wrep->zoom.max_w, wrep->zoom.max_h);
        if (wrep->zoom.error[0]) {
            printf(",\"error\":"); json_str(wrep->zoom.error);
        }
    }
    putchar('}');

    printf(",\"visual\":{\"enabled\":%s,\"ok\":%s",
           wrep->visual.enabled ? "true" : "false",
           wrep->visual_ok ? "true" : "false");
    if (wrep->visual.enabled) {
        printf(",\"viewport\":"); json_str(wrep->visual.viewport);
        printf(",\"native_dims\":[%u,%u],\"browser_dims\":[%u,%u],"
               "\"region_label\":",
               (unsigned)wrep->visual.native_w, (unsigned)wrep->visual.native_h,
               (unsigned)wrep->visual.browser_w, (unsigned)wrep->visual.browser_h);
        json_str(wrep->visual.region_label);
        printf(",\"full_mae\":%.3f,\"region_mae\":%.3f",
               wrep->visual.full_mae, wrep->visual.region_mae);
        if (wrep->visual.error[0]) {
            printf(",\"error\":"); json_str(wrep->visual.error);
        }
    }
    putchar('}');

    printf(",\"browsers\":{\"ok\":%s,\"chromium_webgl2\":", wrep->runtime_ok ? "true" : "false");
    emit_wasm_rt_json(&wrep->chr_gl2);
    printf(",\"chromium_webgpu\":");
    emit_wasm_rt_json(&wrep->chr_webgpu);
    printf(",\"zen\":");
    emit_wasm_rt_json(&wrep->zen);
    putchar('}');

    if (wrep->nroutes > 0) {
        const wv_vp_t *rvp = &wcfg->vps[wv_route_vp_idx(wcfg)];
        printf(",\"routes_checked\":%d,\"root_eager_chunks\":%d,\"total_http_errors\":%d,\"chunks_loaded\":[",
               wrep->nroutes, wrep->root_eager_chunks, wrep->total_http_errors);
        for (int c = 0; c < wrep->nchunks_loaded; c++) {
            if (c > 0) putchar(',');
            json_str(wrep->chunks_loaded[c]);
        }
        printf("],\"routes\":{\"ok\":%s,\"viewport\":", wrep->routes_ok ? "true" : "false");
        json_str(rvp->name);
        printf(",\"routes_checked\":%d,\"root_eager_chunks\":%d,\"http_errors\":%d,\"entries\":[",
               wrep->nroutes, wrep->root_eager_chunks, wrep->total_http_errors);
        for (int r = 0; r < wrep->nroutes; r++) {
            const wv_route_res_t *rr = &wrep->routes[r];
            if (r > 0) putchar(',');
            printf("{\"route\":"); json_str(rr->route);
            printf(",\"ok\":%s,\"console_errors\":%d,\"warnings\":%d,\"http_errors\":%d,"
                   "\"matched_nodes\":%d,\"missing_required\":%d,\"geom_max_delta_px\":%.2f,"
                   "\"canvas\":[%d,%d],\"a11y_count\":%d,\"elapsed_ms\":%.1f",
                   rr->ok ? "true" : "false", rr->console_errors, rr->warnings, rr->http_errors,
                   rr->matched_nodes, rr->missing_required, rr->geom_max_delta_px,
                   rr->canvas_w, rr->canvas_h, rr->a11y_count, rr->elapsed_ms);
            if (rr->nchunks_added > 0) {
                printf(",\"chunks\":[");
                for (int c = 0; c < rr->nchunks_added; c++) {
                    if (c > 0) putchar(',');
                    json_str(rr->chunks_added[c]);
                }
                putchar(']');
            }
            if (rr->worst_node[0]) {
                printf(",\"worst_node\":"); json_str(rr->worst_node);
            }
            if (rr->error[0]) {
                printf(",\"error\":"); json_str(rr->error);
            }
            putchar('}');
        }
        printf("]}");
    }
    putchar('}');
}

static void emit_wasm_failures_into_array(const wv_report_t *wrep, bool *first_f) {
    if (wrep->fatal_error[0]) {
        if (!*first_f) putchar(',');
        *first_f = false;
        printf("{\"id\":\"wasm_fatal\",\"rc\":1,\"rule\":\"WASM_PARITY_FATAL\",\"message\":");
        json_str(wrep->fatal_error);
        putchar('}');
    }
    for (int i = 0; i < wrep->ngeom; i++) {
        if (wrep->geom[i].ok) continue;
        if (!*first_f) putchar(',');
        *first_f = false;
        printf("{\"id\":"); json_str(wrep->geom[i].viewport);
        printf(",\"rc\":1,\"rule\":\"WASM_GEOM_DRIFT\",\"message\":");
        json_str(wrep->geom[i].error[0] ? wrep->geom[i].error : "geometry parity mismatch");
        putchar('}');
    }
    if (wrep->zoom.enabled && !wrep->zoom.ok) {
        if (!*first_f) putchar(',');
        *first_f = false;
        printf("{\"id\":\"wasm_zoom_out\",\"rc\":1,\"rule\":\"WASM_ZOOM_OUT_DPR\",\"message\":");
        json_str(wrep->zoom.error[0] ? wrep->zoom.error : "zoom-out DPR canvas exceeded bound");
        putchar('}');
    }
    if (wrep->visual.enabled && !wrep->visual.ok) {
        if (!*first_f) putchar(',');
        *first_f = false;
        printf("{\"id\":\"wasm_visual\",\"rc\":1,\"rule\":\"WASM_PIXEL_MAE\",\"message\":");
        json_str(wrep->visual.error[0] ? wrep->visual.error : "visual MAE exceeded threshold");
        putchar('}');
    }
    const wv_runtime_res_t *rts[3] = { &wrep->chr_gl2, &wrep->chr_webgpu, &wrep->zen };
    for (int r = 0; r < 3; r++) {
        if (rts[r]->skipped || rts[r]->ok) continue;
        if (!*first_f) putchar(',');
        *first_f = false;
        char msg[256];
        if (rts[r]->error_count > 0) {
            snprintf(msg, sizeof(msg), "%s", rts[r]->errors[0]);
        } else if (rts[r]->warning_count > 0) {
            snprintf(msg, sizeof(msg), "%s", rts[r]->warnings[0]);
        } else if (rts[r]->has_geom && !rts[r]->geom.ok) {
            snprintf(msg, sizeof(msg), "%s", rts[r]->geom.error);
        } else if (rts[r]->skip_reason[0]) {
            snprintf(msg, sizeof(msg), "%s", rts[r]->skip_reason);
        } else {
            snprintf(msg, sizeof(msg), "frames=%d deferrals=%d (%.1f%%)",
                     rts[r]->frame_count, rts[r]->gpu_busy_deferrals,
                     rts[r]->deferral_ratio * 100.0);
        }
        printf("{\"id\":"); json_str(rts[r]->browser);
        printf(",\"rc\":1,\"rule\":\"WASM_RUNTIME_FAIL\",\"message\":");
        json_str(msg);
        putchar('}');
    }
    if (wrep->nroutes > 0) {
        if (wrep->root_eager_chunks > 0) {
            if (!*first_f) putchar(',');
            *first_f = false;
            char msg[192];
            snprintf(msg, sizeof(msg), "initial '/' eagerly fetched %d lazy .wasm chunk(s)",
                     wrep->root_eager_chunks);
            printf("{\"id\":\"wasm_root_eager_chunks\",\"rc\":1,\"rule\":\"WASM_EAGER_CHUNK\",\"message\":");
            json_str(msg);
            putchar('}');
        }
        if (wrep->total_http_errors > 0) {
            if (!*first_f) putchar(',');
            *first_f = false;
            char msg[256];
            snprintf(msg, sizeof(msg), "%d HTTP 4xx/5xx error(s)%s%.200s",
                     wrep->total_http_errors,
                     wrep->first_http_error[0] ? ": " : "",
                     wrep->first_http_error);
            printf("{\"id\":\"wasm_http_errors\",\"rc\":1,\"rule\":\"WASM_HTTP_ERROR\",\"message\":");
            json_str(msg);
            putchar('}');
        }
        for (int r = 0; r < wrep->nroutes; r++) {
            if (wrep->routes[r].ok) continue;
            if (!*first_f) putchar(',');
            *first_f = false;
            printf("{\"id\":"); json_str(wrep->routes[r].route);
            printf(",\"rc\":1,\"rule\":\"WASM_ROUTE_FAIL\",\"message\":");
            json_str(wrep->routes[r].error[0] ? wrep->routes[r].error : "route verification failed");
            putchar('}');
        }
    }
}

static void print_wasm_parity_human(const wv_config_t *wcfg, const wv_report_t *wrep) {
    printf("igni verify --wasm (%s, %.0f ms): %s\n",
           wcfg->site_dir, wrep->elapsed_ms, wrep->ok ? "PASS" : "FAIL");
    if (wrep->fatal_error[0]) {
        fprintf(stderr, "  [FAIL] fatal: %s\n", wrep->fatal_error);
    }
    printf("  [%s] Geometry Lockstep (max_rect_delta <= %.1fpx):\n",
           wrep->geom_ok ? "PASS" : "FAIL", wcfg->max_rect_delta);
    for (int i = 0; i < wrep->ngeom; i++) {
        const wv_geom_res_t *g = &wrep->geom[i];
        printf("        %-24s matched=%d missing=%d max_delta=%.2fpx a11y=%d canvas=%dx%d [%s]\n",
               g->viewport, g->matched_nodes, g->missing_required, g->max_rect_delta,
               g->a11y_count, g->canvas_w, g->canvas_h, g->ok ? "PASS" : "FAIL");
        if (!g->ok && g->error[0]) fprintf(stderr, "          -> %s\n", g->error);
    }
    if (wrep->zoom.enabled) {
        printf("  [%s] Zoom-Out DPR Guard (%dx%d @ %.3fx): canvas=%dx%d <= %dx%d\n",
               wrep->zoom.ok ? "PASS" : "FAIL",
               wrep->zoom.logical_w, wrep->zoom.logical_h, wrep->zoom.dpr,
               wrep->zoom.canvas_w, wrep->zoom.canvas_h, wrep->zoom.max_w, wrep->zoom.max_h);
        if (!wrep->zoom.ok && wrep->zoom.error[0]) fprintf(stderr, "          -> %s\n", wrep->zoom.error);
    }
    if (wrep->visual.enabled) {
        printf("  [%s] Visual Pixel Parity (%s): full_mae=%.3f (<=%.1f), region_mae=%.3f (<=%.1f) [%s]\n",
               wrep->visual.ok ? "PASS" : "FAIL", wrep->visual.viewport,
               wrep->visual.full_mae, wcfg->max_full_mae,
               wrep->visual.region_mae, wcfg->max_region_mae,
               wrep->visual.region_label);
        if (!wrep->visual.ok && wrep->visual.error[0]) fprintf(stderr, "          -> %s\n", wrep->visual.error);
    }
    printf("  [%s] Zero-Error Runtime & Multi-Browser Parity:\n",
           wrep->runtime_ok ? "PASS" : "FAIL");
    const wv_runtime_res_t *rts[3] = { &wrep->chr_gl2, &wrep->chr_webgpu, &wrep->zen };
    for (int r = 0; r < 3; r++) {
        if (!rts[r]->browser[0]) continue;
        if (rts[r]->skipped) {
            printf("        %-16s SKIPPED (%s)\n", rts[r]->browser, rts[r]->skip_reason);
        } else {
            printf("        %-16s renderer=%-6s frames=%d deferrals=%d (%.1f%%) errors=%d warnings=%d",
                   rts[r]->browser, rts[r]->renderer[0] ? rts[r]->renderer : "-",
                   rts[r]->frame_count, rts[r]->gpu_busy_deferrals,
                   rts[r]->deferral_ratio * 100.0, rts[r]->error_count, rts[r]->warning_count);
            if (rts[r]->has_geom) {
                printf(" geom_delta=%.2fpx", rts[r]->geom.max_rect_delta);
            }
            if (rts[r]->routes_checked > 0) {
                printf(" routes=%d", rts[r]->routes_checked);
            }
            printf(" [%s]\n", rts[r]->ok ? "PASS" : "FAIL");
            int en = rts[r]->error_count < WV_MAX_LOGS ? rts[r]->error_count : WV_MAX_LOGS;
            for (int e = 0; e < en; e++) fprintf(stderr, "          err: %s\n", rts[r]->errors[e]);
            int wn = rts[r]->warning_count < WV_MAX_LOGS ? rts[r]->warning_count : WV_MAX_LOGS;
            for (int w = 0; w < wn; w++) fprintf(stderr, "          warn: %s\n", rts[r]->warnings[w]);
            if (rts[r]->has_geom && !rts[r]->geom.ok && rts[r]->geom.error[0]) {
                fprintf(stderr, "          geom: %s\n", rts[r]->geom.error);
            }
        }
    }
    if (wrep->nroutes > 0) {
        printf("  [%s] Multi-Route Lazy-Chunk Sweep (%d routes, root_eager_chunks=%d, http_errors=%d, chunks_loaded=%d):\n",
               wrep->routes_ok ? "PASS" : "FAIL",
               wrep->nroutes, wrep->root_eager_chunks, wrep->total_http_errors, wrep->nchunks_loaded);
        if (wrep->nchunks_loaded > 0) {
            printf("        chunks_loaded:");
            for (int c = 0; c < wrep->nchunks_loaded; c++) {
                printf(" %s", wrep->chunks_loaded[c]);
            }
            putchar('\n');
        }
        if (wrep->root_eager_chunks > 0) {
            fprintf(stderr, "          -> FAIL: initial '/' eagerly fetched %d lazy .wasm chunk(s)\n",
                    wrep->root_eager_chunks);
        }
        if (wrep->total_http_errors > 0) {
            fprintf(stderr, "          -> FAIL: %d HTTP 4xx/5xx error(s): %s\n",
                    wrep->total_http_errors, wrep->first_http_error);
        }
        for (int r = 0; r < wrep->nroutes; r++) {
            const wv_route_res_t *rr = &wrep->routes[r];
            printf("        %-32s matched=%-3d missing=%d max_delta=%.2fpx console_err=%d http_err=%d %.0fms [%s]\n",
                   rr->route, rr->matched_nodes, rr->missing_required, rr->geom_max_delta_px,
                   rr->console_errors, rr->http_errors, rr->elapsed_ms,
                   rr->ok ? "PASS" : "FAIL");
            if (!rr->ok && rr->error[0]) fprintf(stderr, "          -> %s\n", rr->error);
        }
    }
}

/* ==================== Strict CLI Argument Helpers ==================== */

static const char *need_opt_val(int argc, char **argv, int *idx, const char *flag) {
    if (*idx + 1 >= argc) {
        fprintf(stderr, "igni verify: %s requires a value\n", flag);
        return NULL;
    }
    return argv[++(*idx)];
}

static bool parse_double_opt(const char *s, double min_v, double max_v, double *out) {
    if (!s || !s[0]) return false;
    errno = 0;
    char *end = NULL;
    double v = strtod(s, &end);
    if (errno != 0 || end == s || !end || *end != '\0') return false;
    if (!isfinite(v) || v < min_v || v > max_v) return false;
    *out = v;
    return true;
}

static bool parse_int_opt(const char *s, int min_v, int max_v, int *out) {
    if (!s || !s[0]) return false;
    errno = 0;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || !end || *end != '\0') return false;
    if (v < (long)min_v || v > (long)max_v) return false;
    *out = (int)v;
    return true;
}

static bool parse_vp_wh_at(const char *s, int *out_w, int *out_h, const char **out_at) {
    if (!s || !s[0]) return false;
    const char *at = strchr(s, '@');
    const char *x  = strchr(s, 'x');
    if (!x || (at && x > at)) return false;
    char wbuf[16], hbuf[16];
    size_t wl = (size_t)(x - s);
    size_t hl = at ? (size_t)(at - (x + 1)) : strlen(x + 1);
    if (wl == 0u || wl >= sizeof(wbuf) || hl == 0u || hl >= sizeof(hbuf)) return false;
    memcpy(wbuf, s, wl); wbuf[wl] = '\0';
    memcpy(hbuf, x + 1, hl); hbuf[hl] = '\0';
    int w = 0, h = 0;
    if (!parse_int_opt(wbuf, 100, 16384, &w) || !parse_int_opt(hbuf, 100, 16384, &h)) return false;
    *out_w = w;
    *out_h = h;
    if (out_at) *out_at = at;
    return true;
}

/* ==================== CLI Entrypoint ==================== */

int igni_cmd_verify(int argc, char **argv) {
    g_force_oneshot = false;
    g_ctl_unsupported = false;
    g_ncases = 0;
    free_work_groups();
    const char *bin_path = NULL;
    const char *vp_csv = "310x620,450x540,760x620,1280x900";
    const char *dpi_csv = "1.0";
    const char *font_csv = "12,16,20";
    const char *theme_csv = "dark,light";
    const char *out_dir = "";
    const char *wasm_dir = NULL;
    const char *routes_csv = NULL;
    const char *settled_hash = "";
    wv_browser_mode_t browser_mode = WV_BROWSER_AUTO;
    double max_rect_delta = 4.0;
    double max_full_mae = 9.0;
    double max_region_mae = 7.0;
    bool region_mae_set = false;
    bool check_zoom_out = true;
    bool require_webgpu = false;
    bool require_zen = false;
    bool vp_csv_set = false;
    bool dpi_csv_set = false;
    bool quiet = false;
    bool json_mode = false;
    bool wcag_200 = false;
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int max_jobs = (ncpu > 0 && ncpu <= MAX_WORKERS) ? (int)ncpu : 16;

    view_spec_t views[MAX_VIEWS];
    int nviews = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bin") == 0) {
            bin_path = need_opt_val(argc, argv, &i, "--bin");
            if (!bin_path) return 2;
        } else if (strcmp(argv[i], "--view") == 0) {
            const char *spec = need_opt_val(argc, argv, &i, "--view");
            if (!spec) return 2;
            if (nviews < MAX_VIEWS) {
                const char *col = strchr(spec, ':');
                if (col) {
                    size_t nl = (size_t)(col - spec);
                    if (nl >= sizeof(views[nviews].name)) nl = sizeof(views[nviews].name) - 1;
                    memcpy(views[nviews].name, spec, nl);
                    views[nviews].name[nl] = '\0';
                    snprintf(views[nviews].extra, sizeof(views[nviews].extra), "%s", col + 1);
                } else {
                    snprintf(views[nviews].name, sizeof(views[nviews].name), "%s", spec);
                    views[nviews].extra[0] = '\0';
                }
                parse_view_extra(&views[nviews]);
                nviews++;
            }
        } else if (strcmp(argv[i], "--viewports") == 0) {
            vp_csv = need_opt_val(argc, argv, &i, "--viewports");
            if (!vp_csv) return 2;
            vp_csv_set = true;
        } else if (strcmp(argv[i], "--dpi") == 0 || strcmp(argv[i], "--dpis") == 0) {
            dpi_csv = need_opt_val(argc, argv, &i, argv[i]);
            if (!dpi_csv) return 2;
            dpi_csv_set = true;
        } else if (strcmp(argv[i], "--fonts") == 0) {
            font_csv = need_opt_val(argc, argv, &i, "--fonts");
            if (!font_csv) return 2;
        } else if (strcmp(argv[i], "--themes") == 0) {
            theme_csv = need_opt_val(argc, argv, &i, "--themes");
            if (!theme_csv) return 2;
        } else if (strcmp(argv[i], "--out-dir") == 0) {
            out_dir = need_opt_val(argc, argv, &i, "--out-dir");
            if (!out_dir) return 2;
        } else if (strcmp(argv[i], "--wasm") == 0) {
            wasm_dir = need_opt_val(argc, argv, &i, "--wasm");
            if (!wasm_dir) return 2;
        } else if (strcmp(argv[i], "--routes") == 0) {
            routes_csv = need_opt_val(argc, argv, &i, "--routes");
            if (!routes_csv) return 2;
        } else if (strcmp(argv[i], "--browser") == 0) {
            const char *bm = need_opt_val(argc, argv, &i, "--browser");
            if (!bm) return 2;
            if (strcmp(bm, "auto") == 0)          browser_mode = WV_BROWSER_AUTO;
            else if (strcmp(bm, "chromium") == 0) browser_mode = WV_BROWSER_CHROMIUM;
            else if (strcmp(bm, "zen") == 0)      browser_mode = WV_BROWSER_ZEN;
            else if (strcmp(bm, "all") == 0)      browser_mode = WV_BROWSER_ALL;
            else {
                fprintf(stderr, "igni verify: invalid --browser '%s' (expected auto|chromium|zen|all)\n", bm);
                return 2;
            }
        } else if (strcmp(argv[i], "--settled-hash") == 0) {
            settled_hash = need_opt_val(argc, argv, &i, "--settled-hash");
            if (!settled_hash) return 2;
        } else if (strcmp(argv[i], "--max-rect-delta") == 0) {
            const char *vs = need_opt_val(argc, argv, &i, "--max-rect-delta");
            if (!vs) return 2;
            if (!parse_double_opt(vs, 0.0, 10000.0, &max_rect_delta)) {
                fprintf(stderr, "igni verify: invalid --max-rect-delta '%s' (expected finite number >= 0)\n", vs);
                return 2;
            }
        } else if (strcmp(argv[i], "--max-mae") == 0) {
            const char *vs = need_opt_val(argc, argv, &i, "--max-mae");
            if (!vs) return 2;
            if (!parse_double_opt(vs, 0.0, 255.0, &max_full_mae)) {
                fprintf(stderr, "igni verify: invalid --max-mae '%s' (expected 0..255)\n", vs);
                return 2;
            }
            if (!region_mae_set && max_full_mae < max_region_mae) max_region_mae = max_full_mae;
        } else if (strcmp(argv[i], "--max-region-mae") == 0) {
            const char *vs = need_opt_val(argc, argv, &i, "--max-region-mae");
            if (!vs) return 2;
            if (!parse_double_opt(vs, 0.0, 255.0, &max_region_mae)) {
                fprintf(stderr, "igni verify: invalid --max-region-mae '%s' (expected 0..255)\n", vs);
                return 2;
            }
            region_mae_set = true;
        } else if (strcmp(argv[i], "--no-zoom-out") == 0) {
            check_zoom_out = false;
        } else if (strcmp(argv[i], "--require-webgpu") == 0) {
            require_webgpu = true;
        } else if (strcmp(argv[i], "--require-zen") == 0) {
            require_zen = true;
        } else if (strcmp(argv[i], "--jobs") == 0) {
            const char *vs = need_opt_val(argc, argv, &i, "--jobs");
            if (!vs) return 2;
            if (!parse_int_opt(vs, 1, MAX_WORKERS, &max_jobs)) {
                fprintf(stderr, "igni verify: invalid --jobs '%s' (expected 1..%d)\n", vs, MAX_WORKERS);
                return 2;
            }
        } else if (strcmp(argv[i], "--one-shot") == 0) {
            g_force_oneshot = true;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            quiet = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else if (strcmp(argv[i], "--wcag-200") == 0) {
            wcag_200 = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni verify --bin <app> [--view \"name:args\" ...] [options]\n\n"
                   "Native Matrix Audit Options:\n"
                   "  --view \"name:args\"      Add a view/route to the native WCAG/overflow matrix\n"
                   "  --viewports WxH,...     Comma-separated viewports (supports WxH@DPR in --wasm mode;\n"
                   "                          when --viewports and --dpi have equal counts > 1 without @DPR,\n"
                   "                          --wasm pairs them 1-to-1 instead of Cartesian product)\n"
                   "  --dpi S,...             Comma-separated fractional DPI scales (default: 1.0)\n"
                   "  --fonts N,...           Comma-separated base font sizes in px (default: 12,16,20)\n"
                   "  --themes dark,light     Comma-separated themes (default: dark,light)\n"
                   "  --wcag-200              Include 28px (200%% WCAG zoom) font size\n"
                   "  --out-dir <dir>         Save rendered PNG screenshots for matrix cases\n"
                   "  --jobs N                Parallel native worker count\n"
                   "  --one-shot              Force cold one-shot --audit-json workers\n\n"
                   "Native-vs-Browser WASM Mechanical Parity Gate:\n"
                   "  --wasm <site_dir>       Verify native Vulkan vs browser WASM geometry, DPR, MAE & runtime\n"
                   "  --routes <r1,r2,...>    Comma-separated routes to sweep warm in --wasm mode (verifies lazy\n"
                   "                          .wasm chunks, 0 eager chunk fetch on '/', 0 HTTP/console/shader\n"
                   "                          errors, and native-vs-browser geometry lockstep on every route)\n"
                   "  --browser <mode>        auto|chromium|zen|all (default: auto)\n"
                   "  --settled-hash <hash>   Optional URL hash for deterministic settled state (e.g. #settled)\n"
                   "  --max-rect-delta <px>   Max native-vs-browser a11y rect delta in px (default: 4.0)\n"
                   "  --max-mae <val>         Max full-frame RGB MAE threshold (default: 9.0; region: 7.0)\n"
                   "  --max-region-mae <val>  Max content region/card RGB MAE threshold (default: 7.0)\n"
                   "  --no-zoom-out           Skip 5800x3200 @ 0.375x zoom-out DPR canvas clamp check\n"
                   "  --require-webgpu        Fail if Chromium WebGPU adapter is unavailable\n"
                   "  --require-zen           Fail if Zen/Firefox BiDi browser is unavailable\n\n"
                   "Output Options:\n"
                   "  --json                  Emit machine-readable RFC 8259 JSON summary\n"
                   "  --quiet                 Suppress PASS summary line\n");
            return 0;
        } else {
            fprintf(stderr, "igni verify: unknown option '%s' (run `igni verify --help` for usage)\n", argv[i]);
            return 2;
        }
    }

    if (!bin_path || (nviews == 0 && !wasm_dir)) {
        fprintf(stderr, "igni verify: --bin and at least one --view (or --wasm <site_dir>) are required\n");
        return 2;
    }
    if (routes_csv && !wasm_dir) {
        fprintf(stderr, "igni verify: --routes requires --wasm <site_dir> (use --view for native matrix)\n");
        return 2;
    }

    char vps[MAX_ITEMS][32], dpis[MAX_ITEMS][32], fonts[MAX_ITEMS][32], themes[MAX_ITEMS][32];
    int nvps = split_csv(vp_csv, vps, MAX_ITEMS);
    int ndpis = split_csv(dpi_csv, dpis, MAX_ITEMS);
    if (ndpis <= 0) {
        snprintf(dpis[0], sizeof(dpis[0]), "1.0");
        ndpis = 1;
    }
    int nfonts = split_csv(font_csv, fonts, MAX_ITEMS);
    if (wcag_200) {
        bool has_28 = false;
        for (int f = 0; f < nfonts; f++) {
            if (strcmp(fonts[f], "28") == 0) { has_28 = true; break; }
        }
        if (!has_28 && nfonts < MAX_ITEMS) {
            snprintf(fonts[nfonts++], 32u, "28");
        }
    }
    int nthemes = split_csv(theme_csv, themes, MAX_ITEMS);

    if (out_dir[0]) (void)mkdir(out_dir, 0755);

    double t0 = now_ms();
    int matrix_passed = 0;
    int matrix_failed = 0;
    int passed = 0;
    int failed = 0;

    if (nviews > 0) {
        bool include_dpi_in_id = (ndpis > 1) || (strcmp(dpis[0], "1.0") != 0);
        g_ncases = 0;
        g_multi_view = (nviews > 1);
        for (int v = 0; v < nviews && g_ncases < MAX_CASES; v++) {
            for (int p = 0; p < nvps && g_ncases < MAX_CASES; p++) {
                /* Strip optional @DPR suffix for native matrix */
                char vp_clean[32];
                snprintf(vp_clean, sizeof(vp_clean), "%.31s", vps[p]);
                char *at = strchr(vp_clean, '@');
                if (at) *at = '\0';
                for (int d = 0; d < ndpis && g_ncases < MAX_CASES; d++) {
                    for (int f = 0; f < nfonts && g_ncases < MAX_CASES; f++) {
                        for (int t = 0; t < nthemes && g_ncases < MAX_CASES; t++) {
                            matrix_case_t *c = &g_cases[g_ncases++];
                            memset(c, 0, sizeof(*c));
                            if (include_dpi_in_id) {
                                snprintf(c->id, sizeof(c->id), "%.52s_%.28s_d%.12s_f%.14s_%.14s",
                                         views[v].name, vp_clean, dpis[d], fonts[f], themes[t]);
                            } else {
                                snprintf(c->id, sizeof(c->id), "%.60s_%.30s_f%.15s_%.15s",
                                         views[v].name, vp_clean, fonts[f], themes[t]);
                            }
                            snprintf(c->bin, sizeof(c->bin), "%.255s", bin_path);
                            snprintf(c->extra, sizeof(c->extra), "%.255s", views[v].extra);
                            snprintf(c->route_arg, sizeof(c->route_arg), "%.191s", views[v].route_arg);
                            snprintf(c->base_extra, sizeof(c->base_extra), "%.255s", views[v].base_extra);
                            c->has_route_flag = views[v].has_route_flag;
                            snprintf(c->vp, sizeof(c->vp), "%.31s", vp_clean);
                            snprintf(c->dpi, sizeof(c->dpi), "%.15s", dpis[d]);
                            snprintf(c->font, sizeof(c->font), "%.15s", fonts[f]);
                            snprintf(c->theme, sizeof(c->theme), "%.15s", themes[t]);
                            if (out_dir[0]) {
                                char id_copy[160];
                                memcpy(id_copy, c->id, sizeof(id_copy));
                                snprintf(c->png_path, sizeof(c->png_path), "%.340s/%.159s.png", out_dir, id_copy);
                            }
                        }
                    }
                }
            }
        }

        memset(g_results, 0, sizeof(g_results));
        build_work_groups(nviews, max_jobs);

        int nworkers = max_jobs;
        if (nworkers > g_ngroups) nworkers = g_ngroups;
        if (nworkers < 1) nworkers = 1;

        pthread_t threads[MAX_WORKERS];
        thread_arg_t targs[MAX_WORKERS];
        int started = 0;
        for (int i = 0; i < nworkers; i++) {
            targs[i].slot_id = i;
            if (pthread_create(&threads[i], NULL, worker_thread_main, &targs[i]) == 0) {
                started++;
            } else {
                worker_thread_main(&targs[i]);
            }
        }
        for (int i = 0; i < started; i++) {
            (void)pthread_join(threads[i], NULL);
        }
        free_work_groups();

        for (int i = 0; i < g_ncases; i++) {
            if (g_results[i].ok) {
                matrix_passed++;
            } else {
                matrix_failed++;
                if (!json_mode) {
                    fprintf(stderr, "FAIL %s (rc=%d):\n%s\n",
                            g_cases[i].id, g_results[i].rc, g_results[i].message);
                }
            }
        }
        passed += matrix_passed;
        failed += matrix_failed;
    }

    wv_config_t wcfg;
    wv_report_t wrep;
    memset(&wcfg, 0, sizeof(wcfg));
    memset(&wrep, 0, sizeof(wrep));
    bool ran_wasm = false;

    if (wasm_dir) {
        ran_wasm = true;
        snprintf(wcfg.site_dir, sizeof(wcfg.site_dir), "%s", wasm_dir);
        snprintf(wcfg.bin_path, sizeof(wcfg.bin_path), "%s", bin_path);
        snprintf(wcfg.settled_hash, sizeof(wcfg.settled_hash), "%s", settled_hash);
        wcfg.browser_mode   = browser_mode;
        wcfg.max_rect_delta = max_rect_delta;
        wcfg.max_full_mae   = max_full_mae;
        wcfg.max_region_mae = max_region_mae;
        wcfg.check_zoom_out = check_zoom_out;
        wcfg.require_webgpu = require_webgpu;
        wcfg.require_zen    = require_zen || (browser_mode == WV_BROWSER_ZEN);

        if (routes_csv) {
            const char *rp = routes_csv;
            while (*rp) {
                while (*rp && (isspace((unsigned char)*rp) || *rp == ',')) rp++;
                if (!*rp) break;
                const char *rq = rp;
                while (*rq && *rq != ',') rq++;
                size_t rlen = (size_t)(rq - rp);
                while (rlen > 0u && isspace((unsigned char)rp[rlen - 1u])) rlen--;
                if (rlen > 0u) {
                    if (wcfg.nroutes >= WV_MAX_ROUTES) {
                        fprintf(stderr, "igni verify: too many --routes entries (max %d)\n", WV_MAX_ROUTES);
                        return 2;
                    }
                    if (rlen >= sizeof(wcfg.routes[0])) {
                        fprintf(stderr, "igni verify: route entry too long (max %zu chars)\n",
                                sizeof(wcfg.routes[0]) - 1u);
                        return 2;
                    }
                    memcpy(wcfg.routes[wcfg.nroutes], rp, rlen);
                    wcfg.routes[wcfg.nroutes][rlen] = '\0';
                    wcfg.nroutes++;
                }
                rp = *rq ? rq + 1 : rq;
            }
            if (wcfg.nroutes == 0) {
                fprintf(stderr, "igni verify: --routes requires at least one non-empty route\n");
                return 2;
            }
        }

        if (!vp_csv_set && !dpi_csv_set) {
            /* Default canonical WASM parity matrix: desktop 1x, HiDPI 1.25x, mobile 2x */
            static const struct { int w, h; double d; } k_def[3] = {
                { 1280,  720, 1.0  },
                { 2048, 1152, 1.25 },
                {  390,  844, 2.0  }
            };
            for (int i = 0; i < 3; i++) {
                wv_vp_t *vp = &wcfg.vps[wcfg.nvps++];
                vp->width  = k_def[i].w;
                vp->height = k_def[i].h;
                vp->dpr    = k_def[i].d;
                vp->mobile = (vp->width <= 500);
                snprintf(vp->name, sizeof(vp->name), "%dx%d@%.3gx", vp->width, vp->height, vp->dpr);
            }
        } else {
            bool any_inline_dpr = false;
            for (int p = 0; p < nvps; p++) {
                if (strchr(vps[p], '@') != NULL) { any_inline_dpr = true; break; }
            }
            if (any_inline_dpr) {
                for (int p = 0; p < nvps && wcfg.nvps < WV_MAX_VPS; p++) {
                    int w = 0, h = 0;
                    double d = 1.0;
                    const char *at = NULL;
                    if (!parse_vp_wh_at(vps[p], &w, &h, &at)) {
                        fprintf(stderr, "igni verify: invalid viewport '%s' (expected WxH or WxH@DPR)\n", vps[p]);
                        return 2;
                    }
                    if (at && !parse_double_opt(at + 1, 0.25, 4.0, &d)) {
                        fprintf(stderr, "igni verify: invalid @DPR in viewport '%s' (expected 0.25..4.0)\n", vps[p]);
                        return 2;
                    }
                    wv_vp_t *vp = &wcfg.vps[wcfg.nvps++];
                    vp->width = w; vp->height = h; vp->dpr = d;
                    vp->mobile = (w <= 500);
                    snprintf(vp->name, sizeof(vp->name), "%dx%d@%.3gx", w, h, d);
                }
            } else if (nvps == ndpis && nvps > 1) {
                /* 1-to-1 paired viewports x DPIs (e.g. 1280x720,2048x1152,390x844 with 1.0,1.25,2.0) */
                for (int p = 0; p < nvps && wcfg.nvps < WV_MAX_VPS; p++) {
                    int w = 0, h = 0;
                    double d = 1.0;
                    if (!parse_vp_wh_at(vps[p], &w, &h, NULL)) {
                        fprintf(stderr, "igni verify: invalid viewport '%s' (expected WxH)\n", vps[p]);
                        return 2;
                    }
                    if (!parse_double_opt(dpis[p], 0.25, 4.0, &d)) {
                        fprintf(stderr, "igni verify: invalid --dpi '%s' (expected 0.25..4.0)\n", dpis[p]);
                        return 2;
                    }
                    wv_vp_t *vp = &wcfg.vps[wcfg.nvps++];
                    vp->width = w; vp->height = h; vp->dpr = d;
                    vp->mobile = (w <= 500);
                    snprintf(vp->name, sizeof(vp->name), "%dx%d@%.3gx", w, h, d);
                }
            } else {
                for (int p = 0; p < nvps && wcfg.nvps < WV_MAX_VPS; p++) {
                    int w = 0, h = 0;
                    if (!parse_vp_wh_at(vps[p], &w, &h, NULL)) {
                        fprintf(stderr, "igni verify: invalid viewport '%s' (expected WxH)\n", vps[p]);
                        return 2;
                    }
                    for (int d = 0; d < ndpis && wcfg.nvps < WV_MAX_VPS; d++) {
                        double dv = 1.0;
                        if (!parse_double_opt(dpis[d], 0.25, 4.0, &dv)) {
                            fprintf(stderr, "igni verify: invalid --dpi '%s' (expected 0.25..4.0)\n", dpis[d]);
                            return 2;
                        }
                        wv_vp_t *vp = &wcfg.vps[wcfg.nvps++];
                        vp->width = w; vp->height = h; vp->dpr = dv;
                        vp->mobile = (w <= 500);
                        snprintf(vp->name, sizeof(vp->name), "%dx%d@%.3gx", w, h, dv);
                    }
                }
            }
        }

        if (wcfg.nvps == 0) {
            fprintf(stderr, "igni verify: no valid --viewports for --wasm parity\n");
            return 2;
        }

        /* Select visual PNG capture target (first 1.0x desktop viewport, else 0) */
        wcfg.png_vp_idx = 0;
        for (int i = 0; i < wcfg.nvps; i++) {
            if (fabs(wcfg.vps[i].dpr - 1.0) < 0.01 && !wcfg.vps[i].mobile) {
                wcfg.png_vp_idx = i;
                break;
            }
        }
        wcfg.vps[wcfg.png_vp_idx].capture_png = true;

        /* Select Zen HiDPI target (first non-mobile DPR > 1.05x, else 0) */
        wcfg.zen_vp_idx = 0;
        for (int i = 0; i < wcfg.nvps; i++) {
            if (wcfg.vps[i].dpr > 1.05 && !wcfg.vps[i].mobile) {
                wcfg.zen_vp_idx = i;
                break;
            }
        }

        (void)wv_run_parity(&wcfg, &wrep);
        passed += wrep.checks_passed;
        failed += (wrep.checks_total - wrep.checks_passed);
    }

    int total_checks = g_ncases + (ran_wasm ? wrep.checks_total : 0);
    bool overall_ok  = (failed == 0) && (!ran_wasm || wrep.ok);
    double elapsed_ms = now_ms() - t0;

    if (json_mode) {
        printf("{\"ok\":%s,\"bin\":", overall_ok ? "true" : "false");
        json_str(bin_path);
        printf(",\"passed\":%d,\"total\":%d,\"failed\":%d,\"elapsed_ms\":%.1f,\"failures\":[",
               passed, total_checks, failed, elapsed_ms);
        bool first_f = true;
        for (int i = 0; i < g_ncases; i++) {
            if (g_results[i].ok) continue;
            if (!first_f) putchar(',');
            first_f = false;
            printf("{\"id\":"); json_str(g_cases[i].id);
            printf(",\"rc\":%d,\"rule\":", g_results[i].rc); json_str(g_results[i].rule);
            printf(",\"message\":"); json_str(g_results[i].message);
            putchar('}');
        }
        if (ran_wasm) emit_wasm_failures_into_array(&wrep, &first_f);
        putchar(']');
        if (ran_wasm) emit_wasm_parity_json(&wcfg, &wrep);
        printf("}\n");
    } else if (!quiet || !overall_ok) {
        if (g_ncases > 0) {
            printf("igni verify: %s (%d/%d matrix cases passed, failures=%d, %.0f ms)\n",
                   (matrix_failed == 0) ? "PASS" : "FAIL",
                   matrix_passed, g_ncases, matrix_failed, elapsed_ms);
        }
        if (ran_wasm) {
            print_wasm_parity_human(&wcfg, &wrep);
        }
    }
    return overall_ok ? 0 : 1;
}
