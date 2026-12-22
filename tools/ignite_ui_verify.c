/*
 * igni verify — Standalone Pure-C11 Warm-Worker Parallel Matrix Auditor for libigniteui.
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
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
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
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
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
    if (wn <= 0 || write(fd, wire, (size_t)wn) != (ssize_t)wn) {
        close(fd);
        return -1;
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
    snprintf(w->sock, sizeof(w->sock), "/tmp/iui_vfy_%d_%d.sock", (int)getpid(), w->slot_id);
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
    bool quiet = false;
    bool json_mode = false;
    bool wcag_200 = false;
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int max_jobs = (ncpu > 0 && ncpu <= MAX_WORKERS) ? (int)ncpu : 16;

    view_spec_t views[MAX_VIEWS];
    int nviews = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bin") == 0 && i + 1 < argc) {
            bin_path = argv[++i];
        } else if (strcmp(argv[i], "--view") == 0 && i + 1 < argc) {
            if (nviews < MAX_VIEWS) {
                const char *spec = argv[++i];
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
        } else if (strcmp(argv[i], "--viewports") == 0 && i + 1 < argc) {
            vp_csv = argv[++i];
        } else if ((strcmp(argv[i], "--dpi") == 0 || strcmp(argv[i], "--dpis") == 0) && i + 1 < argc) {
            dpi_csv = argv[++i];
        } else if (strcmp(argv[i], "--fonts") == 0 && i + 1 < argc) {
            font_csv = argv[++i];
        } else if (strcmp(argv[i], "--themes") == 0 && i + 1 < argc) {
            theme_csv = argv[++i];
        } else if (strcmp(argv[i], "--out-dir") == 0 && i + 1 < argc) {
            out_dir = argv[++i];
        } else if (strcmp(argv[i], "--jobs") == 0 && i + 1 < argc) {
            max_jobs = atoi(argv[++i]);
            if (max_jobs < 1) max_jobs = 1;
            if (max_jobs > MAX_WORKERS) max_jobs = MAX_WORKERS;
        } else if (strcmp(argv[i], "--one-shot") == 0) {
            g_force_oneshot = true;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            quiet = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else if (strcmp(argv[i], "--wcag-200") == 0) {
            wcag_200 = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni verify --bin <app> --view \"name:args\" ... "
                   "[--viewports ...] [--dpi 1.0,1.25] [--fonts ...] [--themes ...] [--wcag-200] "
                   "[--out-dir dir] [--jobs N] [--one-shot] [--json]\n");
            return 0;
        }
    }

    if (!bin_path || nviews == 0) {
        fprintf(stderr, "igni verify: --bin and at least one --view are required\n");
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

    bool include_dpi_in_id = (ndpis > 1) || (strcmp(dpis[0], "1.0") != 0);
    g_ncases = 0;
    g_multi_view = (nviews > 1);
    for (int v = 0; v < nviews && g_ncases < MAX_CASES; v++) {
        for (int p = 0; p < nvps && g_ncases < MAX_CASES; p++) {
            for (int d = 0; d < ndpis && g_ncases < MAX_CASES; d++) {
                for (int f = 0; f < nfonts && g_ncases < MAX_CASES; f++) {
                    for (int t = 0; t < nthemes && g_ncases < MAX_CASES; t++) {
                        matrix_case_t *c = &g_cases[g_ncases++];
                        memset(c, 0, sizeof(*c));
                        if (include_dpi_in_id) {
                            snprintf(c->id, sizeof(c->id), "%.52s_%.28s_d%.12s_f%.14s_%.14s",
                                     views[v].name, vps[p], dpis[d], fonts[f], themes[t]);
                        } else {
                            snprintf(c->id, sizeof(c->id), "%.60s_%.30s_f%.15s_%.15s",
                                     views[v].name, vps[p], fonts[f], themes[t]);
                        }
                        snprintf(c->bin, sizeof(c->bin), "%.255s", bin_path);
                        snprintf(c->extra, sizeof(c->extra), "%.255s", views[v].extra);
                        snprintf(c->route_arg, sizeof(c->route_arg), "%.191s", views[v].route_arg);
                        snprintf(c->base_extra, sizeof(c->base_extra), "%.255s", views[v].base_extra);
                        c->has_route_flag = views[v].has_route_flag;
                        snprintf(c->vp, sizeof(c->vp), "%.31s", vps[p]);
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

    double t0 = now_ms();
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

    int passed = 0;
    int failed = 0;
    for (int i = 0; i < g_ncases; i++) {
        if (g_results[i].ok) {
            passed++;
        } else {
            failed++;
            if (!json_mode) {
                fprintf(stderr, "FAIL %s (rc=%d):\n%s\n",
                        g_cases[i].id, g_results[i].rc, g_results[i].message);
            }
        }
    }

    double elapsed_ms = now_ms() - t0;
    if (json_mode) {
        printf("{\"ok\":%s,\"bin\":", failed == 0 ? "true" : "false");
        json_str(bin_path);
        printf(",\"passed\":%d,\"total\":%d,\"failed\":%d,\"elapsed_ms\":%.1f,\"failures\":[",
               passed, g_ncases, failed, elapsed_ms);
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
        printf("]}\n");
    } else if (!quiet || failed > 0) {
        printf("igni verify: %s (%d/%d matrix cases passed, failures=%d, %.0f ms)\n",
               failed == 0 ? "PASS" : "FAIL", passed, g_ncases, failed, elapsed_ms);
    }
    return failed == 0 ? 0 : 1;
}
