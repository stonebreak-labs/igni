/*
 * ignite-ui-verify — Standalone Pure-C11 Parallel Matrix Auditor for libigniteui.
 *
 * Fans out view x viewport x font-size x theme `--audit-json` cases across all
 * CPU threads via POSIX fork/exec/poll (zero Python, PR_SET_PDEATHSIG cleanup).
 *
 * Usage:
 *   ignite-ui-verify --bin ./bin/my-app \
 *     --view "home:--demo --library --tab home" ... \
 *     --viewports 310x620,760x620 \
 *     --fonts 12,16,20 \
 *     --themes dark,light \
 *     [--out-dir /tmp/pngs] [--jobs N] [--quiet]
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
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

#define MAX_VIEWS    64
#define MAX_ITEMS    16
#define MAX_CASES    2048
#define MAX_ARGS     48
#define MAX_WORKERS  64
#define OUT_BUF_CAP  16384

typedef struct {
    char name[64];
    char extra[256];
} view_spec_t;

typedef struct {
    char id[160];
    char bin[256];
    char extra[256];
    char vp[32];
    char font[16];
    char theme[16];
    char png_path[512];
} matrix_case_t;

typedef struct {
    bool   active;
    int    case_idx;
    pid_t  pid;
    int    fd;
    size_t len;
    char   buf[OUT_BUF_CAP];
} worker_slot_t;

typedef struct {
    char id[160];
    int  rc;
    char rule[64];
    char message[256];
} verify_fail_t;

static verify_fail_t g_fails[MAX_CASES];
static int           g_fail_n = 0;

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

static void record_failure(const char *id, int rc, const char *buf) {
    if (g_fail_n >= MAX_CASES) return;
    verify_fail_t *f = &g_fails[g_fail_n++];
    snprintf(f->id, sizeof(f->id), "%s", id);
    f->rc = rc;
    snprintf(f->rule, sizeof(f->rule), "VERIFY_MATRIX_FAIL");
    if (buf) {
        const char *cp = strstr(buf, "\"code\":\"");
        if (cp) {
            cp += 8;
            const char *ce = strchr(cp, '"');
            if (ce && ce > cp) {
                size_t cl = (size_t)(ce - cp);
                if (cl >= sizeof(f->rule)) cl = sizeof(f->rule) - 1u;
                memcpy(f->rule, cp, cl);
                f->rule[cl] = '\0';
            }
        }
        snprintf(f->message, sizeof(f->message), "%.240s", buf);
    } else {
        f->message[0] = '\0';
    }
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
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

static bool spawn_case(worker_slot_t *w, const matrix_case_t *c, int case_idx) {
    int pfd[2];
    if (pipe(pfd) != 0) return false;
    (void)fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[0], F_SETFL, O_NONBLOCK);

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return false;
    }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);

        char extra_copy[256];
        snprintf(extra_copy, sizeof(extra_copy), "%s", c->extra);
        char *argv[MAX_ARGS];
        int argc = 0;
        argv[argc++] = (char *)c->bin;
        argc += split_words(extra_copy, argv + argc, MAX_ARGS - 12);
        argv[argc++] = "--size";
        argv[argc++] = (char *)c->vp;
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
    w->active = true;
    w->case_idx = case_idx;
    w->pid = pid;
    w->fd = pfd[0];
    w->len = 0;
    w->buf[0] = '\0';
    return true;
}

static bool output_has_ok_true(const char *buf) {
    /* Scan lines for a JSON object containing `"ok":true` */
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

int main(int argc, char **argv) {
    const char *bin_path = NULL;
    const char *vp_csv = "310x620,450x540,760x620,1280x900";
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
                nviews++;
            }
        } else if (strcmp(argv[i], "--viewports") == 0 && i + 1 < argc) {
            vp_csv = argv[++i];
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
        } else if (strcmp(argv[i], "--quiet") == 0) {
            quiet = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            json_mode = true;
        } else if (strcmp(argv[i], "--wcag-200") == 0) {
            wcag_200 = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: ignite-ui-verify --bin <app> --view \"name:args\" ... "
                   "[--viewports ...] [--fonts ...] [--themes ...] [--wcag-200] [--out-dir dir] [--jobs N] [--json]\n");
            return 0;
        }
    }

    if (!bin_path || nviews == 0) {
        fprintf(stderr, "ignite-ui-verify: --bin and at least one --view are required\n");
        return 2;
    }

    char vps[MAX_ITEMS][32], fonts[MAX_ITEMS][32], themes[MAX_ITEMS][32];
    int nvps = split_csv(vp_csv, vps, MAX_ITEMS);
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

    static matrix_case_t cases[MAX_CASES];
    int ncases = 0;
    for (int v = 0; v < nviews; v++) {
        for (int p = 0; p < nvps; p++) {
            for (int f = 0; f < nfonts; f++) {
                for (int t = 0; t < nthemes; t++) {
                    if (ncases >= MAX_CASES) break;
                    matrix_case_t *c = &cases[ncases++];
                    memset(c, 0, sizeof(*c));
                    snprintf(c->id, sizeof(c->id), "%.60s_%.30s_f%.15s_%.15s",
                             views[v].name, vps[p], fonts[f], themes[t]);
                    snprintf(c->bin, sizeof(c->bin), "%.255s", bin_path);
                    snprintf(c->extra, sizeof(c->extra), "%.255s", views[v].extra);
                    snprintf(c->vp, sizeof(c->vp), "%.31s", vps[p]);
                    snprintf(c->font, sizeof(c->font), "%.15s", fonts[f]);
                    snprintf(c->theme, sizeof(c->theme), "%.15s", themes[t]);
                    if (out_dir[0]) {
                        snprintf(c->png_path, sizeof(c->png_path), "%.340s/%.159s.png", out_dir, c->id);
                    }
                }
            }
        }
    }

    double t0 = now_ms();
    static worker_slot_t workers[MAX_WORKERS];
    memset(workers, 0, sizeof(workers));

    int next_case = 0;
    int running = 0;
    int passed = 0;
    int failed = 0;

    while (next_case < ncases || running > 0) {
        while (running < max_jobs && next_case < ncases) {
            int slot = -1;
            for (int i = 0; i < max_jobs; i++) {
                if (!workers[i].active) { slot = i; break; }
            }
            if (slot < 0) break;
            if (spawn_case(&workers[slot], &cases[next_case], next_case)) {
                running++;
                next_case++;
            } else {
                if (!json_mode) {
                    fprintf(stderr, "FAIL %s: fork failed (%s)\n", cases[next_case].id, strerror(errno));
                }
                record_failure(cases[next_case].id, 127, strerror(errno));
                failed++;
                next_case++;
            }
        }

        struct pollfd pfds[MAX_WORKERS];
        int pmap[MAX_WORKERS];
        int np = 0;
        for (int i = 0; i < max_jobs; i++) {
            if (workers[i].active && workers[i].fd >= 0) {
                pfds[np].fd = workers[i].fd;
                pfds[np].events = POLLIN | POLLHUP | POLLERR;
                pfds[np].revents = 0;
                pmap[np] = i;
                np++;
            }
        }

        if (np > 0) {
            (void)poll(pfds, (nfds_t)np, 50);
            for (int pi = 0; pi < np; pi++) {
                if (pfds[pi].revents == 0) continue;
                worker_slot_t *w = &workers[pmap[pi]];
                for (;;) {
                    char tmp[2048];
                    ssize_t r = read(w->fd, tmp, sizeof(tmp));
                    if (r > 0) {
                        size_t avail = OUT_BUF_CAP - 1 - w->len;
                        size_t cp = (size_t)r < avail ? (size_t)r : avail;
                        if (cp > 0) {
                            memcpy(w->buf + w->len, tmp, cp);
                            w->len += cp;
                            w->buf[w->len] = '\0';
                        }
                    } else if (r == 0) {
                        close(w->fd);
                        w->fd = -1;
                        break;
                    } else {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                        close(w->fd);
                        w->fd = -1;
                        break;
                    }
                }
            }
        }

        for (int i = 0; i < max_jobs; i++) {
            worker_slot_t *w = &workers[i];
            if (!w->active) continue;
            int st = 0;
            pid_t wp = waitpid(w->pid, &st, WNOHANG);
            if (wp == w->pid) {
                /* Drain remaining pipe bytes */
                if (w->fd >= 0) {
                    for (;;) {
                        char tmp[2048];
                        ssize_t r = read(w->fd, tmp, sizeof(tmp));
                        if (r <= 0) break;
                        size_t avail = OUT_BUF_CAP - 1 - w->len;
                        size_t cp = (size_t)r < avail ? (size_t)r : avail;
                        if (cp > 0) {
                            memcpy(w->buf + w->len, tmp, cp);
                            w->len += cp;
                            w->buf[w->len] = '\0';
                        }
                    }
                    close(w->fd);
                    w->fd = -1;
                }
                int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
                bool ok = (rc == 0) && output_has_ok_true(w->buf);
                if (ok) {
                    passed++;
                } else {
                    failed++;
                    record_failure(cases[w->case_idx].id, rc, w->buf);
                    if (!json_mode) {
                        fprintf(stderr, "FAIL %s (rc=%d):\n%s\n",
                                cases[w->case_idx].id, rc, w->buf);
                    }
                }
                w->active = false;
                running--;
            }
        }
    }

    double elapsed_ms = now_ms() - t0;
    if (json_mode) {
        printf("{\"ok\":%s,\"bin\":", failed == 0 ? "true" : "false");
        json_str(bin_path);
        printf(",\"passed\":%d,\"total\":%d,\"failed\":%d,\"elapsed_ms\":%.1f,\"failures\":[",
               passed, ncases, failed, elapsed_ms);
        for (int i = 0; i < g_fail_n; i++) {
            if (i > 0) putchar(',');
            printf("{\"id\":"); json_str(g_fails[i].id);
            printf(",\"rc\":%d,\"rule\":", g_fails[i].rc); json_str(g_fails[i].rule);
            printf(",\"message\":"); json_str(g_fails[i].message);
            putchar('}');
        }
        printf("]}\n");
    } else if (!quiet || failed > 0) {
        printf("ignite-ui-verify: %s (%d/%d matrix cases passed, failures=%d, %.0f ms)\n",
               failed == 0 ? "PASS" : "FAIL", passed, ncases, failed, elapsed_ms);
    }
    return failed == 0 ? 0 : 1;
}
