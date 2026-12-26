/*
 * igni audit — 1-Command Headless Audit + Theme Roundtrip + Anti-Flicker
 *              + Automated Zero-Script Stateful UI Explorer (--explore)
 *
 * Modular layout (every file < 1,000 lines):
 *   - tools/igni_audit_common.h  : shared types, PNG diff, AF_UNIX ctl client, JSON & defects
 *   - tools/igni_check_dynamic.h : live-tick remount, dropped-click & resize recovery gate
 *   - tools/igni_audit_pixels.h  : rendered-pixel shader/image contrast & vector audit
 *   - tools/igni_audit_explore.h : stateful --explore control/overlay crawler & Tab traversal
 *   - tools/igni_audit_sheet.h   : contact-sheet rasterizer, tile composition & report emission
 *   - tools/igni_audit.c         : warm worker pool, route orchestration & `igni_cmd_audit()`
 *
 * Usage:
 *   igni audit --bin ./bin/<app> [--routes /,#/manifesto,...]
 *              [--size 1280x760] [--font-size N] [--reduced-motion]
 *              [--explore] [--capture-overlays] [--contact-sheet <path.png>]
 *              [--jobs N] [--json]
 *              [--screenshots-dir <dir>] [--explore-screenshots <dir>]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"
#include "ig_minipng.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#ifndef IG_MINIPNG
#include <png.h>
#endif
#include <poll.h>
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

#include "igni_audit_common.h"
#include "igni_audit_sheet.h"
#include "igni_check_dynamic.h"
#include "igni_audit_pixels.h"
#include "igni_audit_explore.h"

/* ==================== Warm Headless App Pool & Single-Route Runner ==================== */

typedef struct {
    const char *bin_path;
    const char *size_str;
    const char *font_str;
    bool        explore_mode;
    bool        dynamic_gate;
    bool        capture_overlays;
    bool        reduced_motion;
    const char *extra_args[MAX_EXTRA_ARGS];
    int         extra_argc;
} audit_cfg_t;

typedef struct {
    pid_t pid;
    char  sock[256];
    bool  alive;
    bool  routing_supported;
    int   worker_id;
    char  init_font[16];
} warm_app_t;

static void warm_app_stop(warm_app_t *app) {
    ctl_hold_end();
    if (app->alive && app->pid > 0) {
        char resp[256];
        (void)ctl_send(app->sock, "quit", resp, sizeof(resp));
        bool reaped = false;
        for (int w = 0; w < 100; w++) {
            int st = 0;
            if (waitpid(app->pid, &st, WNOHANG) == app->pid) {
                reaped = true;
                break;
            }
            sleep_ms(2);
        }
        if (!reaped) {
            kill(app->pid, SIGKILL);
            (void)waitpid(app->pid, NULL, 0);
        }
    }
    if (app->sock[0]) unlink(app->sock);
    app->pid   = -1;
    app->alive = false;
}

static bool warm_app_boot(warm_app_t *app, const audit_cfg_t *cfg, const char *init_route) {
    warm_app_stop(app);
    snprintf(app->sock, sizeof(app->sock), "/tmp/ig_%s_%d_%d.sock",
             cfg->explore_mode ? "explore" : "audit", (int)getpid(), app->worker_id);
    unlink(app->sock);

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
        char *argv[48];
        int argc = 0;
        argv[argc++] = (char *)cfg->bin_path;
        argv[argc++] = "--headless";
        argv[argc++] = "--size";
        argv[argc++] = (char *)cfg->size_str;
        argv[argc++] = "--ctl-sock";
        argv[argc++] = app->sock;
        if (cfg->font_str && cfg->font_str[0]) {
            argv[argc++] = "--font-size";
            argv[argc++] = (char *)cfg->font_str;
        }
        if (init_route && init_route[0]) {
            argv[argc++] = "--route";
            argv[argc++] = (char *)init_route;
        }
        if (cfg->reduced_motion) {
            argv[argc++] = "--reduced-motion";
        }
        for (int e = 0; e < cfg->extra_argc && argc < 46; e++) {
            argv[argc++] = (char *)cfg->extra_args[e];
        }
        argv[argc] = NULL;
        execvp(argv[0], argv);
        _exit(127);
    }

    app->pid = pid;
    char resp[512];
    bool ready = false;
    for (int attempt = 0; attempt < 750; attempt++) {
        if (ctl_send(app->sock, "ping", resp, sizeof(resp)) && strstr(resp, "\"ok\":true")) {
            ready = true;
            break;
        }
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) {
            app->pid = -1;
            unlink(app->sock);
            return false;
        }
        sleep_ms(attempt < 250 ? 2 : 10);
    }

    if (!ready) {
        kill(pid, SIGKILL);
        (void)waitpid(pid, NULL, 0);
        app->pid = -1;
        unlink(app->sock);
        return false;
    }

    app->alive = true;
    app->routing_supported = false;
    snprintf(app->init_font, sizeof(app->init_font), "%s",
             (cfg->font_str && cfg->font_str[0]) ? cfg->font_str : "15");
    if (!cfg->font_str || !cfg->font_str[0]) {
        char sresp[2048];
        if (ctl_send(app->sock, "state", sresp, sizeof(sresp))) {
            const char *fp = strstr(sresp, "\"font_px\":");
            if (fp) {
                float fpx = (float)ig_tool_strtod(fp + 10, NULL);
                if (fpx >= 10.0f && fpx <= 28.0f) {
                    snprintf(app->init_font, sizeof(app->init_font), "%.1f", (double)fpx);
                }
            }
        }
    }
    return true;
}

static bool warm_app_prepare_route(warm_app_t *app, const audit_cfg_t *cfg, const char *route) {
    if (!app->alive) {
        return warm_app_boot(app, cfg, route);
    }

    /* Reset warm headless worker cleanly for the next route!
     * Dismiss any overlays, reset zoom/preset/font/size, switch route, and
     * advance simulated timers by 6s (6 steps, ~1ms) to expire any prior toasts/springs. */
    int vw = 1280, vh = 760;
    if (cfg->size_str && cfg->size_str[0]) {
        char *ep = NULL;
        long pw = strtol(cfg->size_str, &ep, 10);
        if (ep && (*ep == 'x' || *ep == 'X')) {
            long ph = strtol(ep + 1, &ep, 10);
            if (pw > 0 && ph > 0) { vw = (int)pw; vh = (int)ph; }
        }
    }
    char rcmd[320], scmd[64], fcmd[64];
    snprintf(scmd, sizeof(scmd), "resize %d %d", vw, vh);
    snprintf(fcmd, sizeof(fcmd), "font %s", app->init_font[0] ? app->init_font : "15");
    const char *target_r = (route && route[0]) ? route : "/";
    snprintf(rcmd, sizeof(rcmd), "route \"%s\"", target_r);

    /* Burst 1 (6 cmds <= listen(8) backlog): dismiss overlays + reset zoom/preset/font */
    int f_e1 = ctl_open_write(app->sock, "key Escape");
    int f_e2 = ctl_open_write(app->sock, "key Escape");
    int f_e3 = ctl_open_write(app->sock, "key Escape");
    int f_z0 = ctl_open_write(app->sock, "key Ctrl+0");
    int f_th = ctl_open_write(app->sock, "theme preset 0");
    int f_fn = ctl_open_write(app->sock, fcmd);

    free(ctl_read_dyn_close(f_e1, NULL));
    free(ctl_read_dyn_close(f_e2, NULL));
    free(ctl_read_dyn_close(f_e3, NULL));
    free(ctl_read_dyn_close(f_z0, NULL));
    char *b_th = ctl_read_dyn_close(f_th, NULL);
    char *b_fn = ctl_read_dyn_close(f_fn, NULL);

    /* Burst 2 (5 cmds): resize + route + expire toasts/springs + reset scroll & hover */
    int f_sz = ctl_open_write(app->sock, scmd);
    int f_rt = ctl_open_write(app->sock, rcmd);
    int f_wt = ctl_open_write(app->sock, "wait 6000 1000");
    int f_st = ctl_open_write(app->sock, "scroll-top");
    int f_hv = ctl_open_write(app->sock, "hover 0 0");

    char *b_sz = ctl_read_dyn_close(f_sz, NULL);
    char *b_rt = ctl_read_dyn_close(f_rt, NULL);
    free(ctl_read_dyn_close(f_wt, NULL));
    free(ctl_read_dyn_close(f_st, NULL));
    free(ctl_read_dyn_close(f_hv, NULL));

    bool ok = (b_th != NULL && b_fn != NULL && b_sz != NULL &&
               b_rt != NULL && strstr(b_rt, "\"ok\":true") != NULL);
    free(b_th); free(b_fn); free(b_sz); free(b_rt);

    if (!ok) {
        /* Target binary doesn't support dynamic `route` or child exited: fresh boot */
        return warm_app_boot(app, cfg, route);
    }
    return true;
}

static void audit_route_on_warm(warm_app_t *app, const audit_cfg_t *cfg,
                                const char *route, const char *screenshots_dir,
                                int idx, route_result_t *res) {
    memset(res, 0, sizeof(*res));
    res->explore_mode = cfg->explore_mode;
    snprintf(res->route, sizeof(res->route), "%.127s", (route && route[0]) ? route : "/");

    if (!warm_app_prepare_route(app, cfg, route)) {
        snprintf(res->error, sizeof(res->error), "app did not respond on --ctl-sock");
        return;
    }

    const char *sock = app->sock;
    ctl_hold_begin(sock);
    char resp[16384];
    char slug[64];
    sanitize_slug(route, slug, sizeof(slug));

    /* Capture initial route & baseline audit in 1 pipelined burst */
    char init_route[256] = "";
    int f_r0 = ctl_open_write(sock, "route");
    int f_a0 = ctl_open_write(sock, "audit");
    char *b_r0 = ctl_read_dyn_close(f_r0, NULL);
    char *b_a0 = ctl_read_dyn_close(f_a0, NULL);

    bool has_routing = (b_r0 != NULL && extract_json_str(b_r0, "route", init_route, sizeof(init_route)) &&
                        init_route[0] != '\0');
    free(b_r0);
    if (!has_routing && route && route[0]) {
        snprintf(init_route, sizeof(init_route), "%s", route);
    }

    /* 1. Static Baseline Audit */
    if (b_a0) {
        audit_snap_t base_aud;
        parse_audit_json(b_a0, &base_aud);
        free(b_a0);
        res->audit_ok    = base_aud.ok;
        res->issue_count = base_aud.issue_count;
        if (!base_aud.ok) {
            snprintf(res->audit_snippet, sizeof(res->audit_snippet), "%s: %s",
                     base_aud.first_code, base_aud.first_detail);
            char rstep[128];
            snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
            const char *st[] = { rstep, "audit" };
            record_defect_ex(res, sock, screenshots_dir, slug,
                             audit_code_to_wcag_sc(base_aud.first_code),
                             base_aud.first_code[0] ? base_aud.first_code : "BASELINE_AUDIT",
                             "<route>", base_aud.first_node,
                             base_aud.has_metrics, base_aud.first_measured, base_aud.first_required,
                             st, 2, base_aud.first_detail);
        }
    } else {
        snprintf(res->error, sizeof(res->error), "audit command failed");
    }

    /* 2. Dark -> Light -> Dark Roundtrip Pixel-Diff (pipelined 6-cmd burst!) */
    char p_d1[512], p_lt[512], p_d2[512];
    if (screenshots_dir && screenshots_dir[0]) {
        (void)mkdir(screenshots_dir, 0755);
        snprintf(p_d1, sizeof(p_d1), "%.360s/%.60s_dark.png", screenshots_dir, slug);
        snprintf(p_lt, sizeof(p_lt), "%.360s/%.60s_light.png", screenshots_dir, slug);
    } else {
        snprintf(p_d1, sizeof(p_d1), "/tmp/ig_audit_%d_%d_d1.png", (int)getpid(), idx);
        snprintf(p_lt, sizeof(p_lt), "/tmp/ig_audit_%d_%d_lt.png", (int)getpid(), idx);
    }
    snprintf(p_d2, sizeof(p_d2), "/tmp/ig_audit_%d_%d_d2.png", (int)getpid(), idx);

    char cmd_d1[640], cmd_lt[640], cmd_d2[640];
    snprintf(cmd_d1, sizeof(cmd_d1), "screenshot %s", p_d1);
    snprintf(cmd_lt, sizeof(cmd_lt), "screenshot %s", p_lt);
    snprintf(cmd_d2, sizeof(cmd_d2), "screenshot %s", p_d2);

    int f_t1  = ctl_open_write(sock, "theme dark");
    int f_s1  = ctl_open_write(sock, cmd_d1);
    int f_trd = ctl_open_write(sock, "tree");
    int f_t2  = ctl_open_write(sock, "theme light");
    int f_s2  = ctl_open_write(sock, cmd_lt);
    int f_trl = ctl_open_write(sock, "tree");
    int f_t3  = ctl_open_write(sock, "theme dark");
    int f_s3  = ctl_open_write(sock, cmd_d2);

    char *b_t1  = ctl_read_dyn_close(f_t1, NULL);
    char *b_s1  = ctl_read_dyn_close(f_s1, NULL);
    char *b_trd = ctl_read_dyn_close(f_trd, NULL);
    char *b_t2  = ctl_read_dyn_close(f_t2, NULL);
    char *b_s2  = ctl_read_dyn_close(f_s2, NULL);
    char *b_trl = ctl_read_dyn_close(f_trl, NULL);
    char *b_t3  = ctl_read_dyn_close(f_t3, NULL);
    char *b_s3  = ctl_read_dyn_close(f_s3, NULL);

    bool rt_cmds = (b_t1 != NULL) && (b_t2 != NULL) && (b_t3 != NULL) &&
                   (b_s1 != NULL && strstr(b_s1, "\"ok\":true") != NULL) &&
                   (b_s2 != NULL && strstr(b_s2, "\"ok\":true") != NULL) &&
                   (b_s3 != NULL && strstr(b_s3, "\"ok\":true") != NULL);
    free(b_t1); free(b_s1); free(b_t2); free(b_s2); free(b_t3); free(b_s3);

    if (rt_cmds &&
        png_diff_exact(p_d1, p_d2, &res->roundtrip_pct, &res->roundtrip_diff_pixels, &res->roundtrip_max_delta) &&
        png_diff_exact(p_d1, p_lt, &res->dark_light_pct, NULL, NULL)) {
        res->roundtrip_ok = (res->roundtrip_diff_pixels == 0u && res->roundtrip_max_delta == 0) &&
                            (res->dark_light_pct >= 5.0);
    } else {
        res->roundtrip_ok = false;
        if (!res->error[0]) snprintf(res->error, sizeof(res->error), "theme roundtrip screenshot/diff failed");
    }

    if (rt_cmds && (b_trd || b_trl)) {
        audit_pixels_run(sock, screenshots_dir, slug, p_d1, p_lt, b_trd, b_trl, cfg->size_str, res);
    }
    free(b_trd);
    free(b_trl);

    unlink(p_d2);
    if (screenshots_dir && screenshots_dir[0] && rt_cmds) {
        snprintf(res->dark_screenshot, sizeof(res->dark_screenshot), "%.319s", p_d1);
        snprintf(res->light_screenshot, sizeof(res->light_screenshot), "%.319s", p_lt);
    }
    if (!screenshots_dir || !screenshots_dir[0]) {
        unlink(p_d1);
        unlink(p_lt);
    }

    /* 3. Steady-Cursor Anti-Flicker Check (pipelined hover + 4 consecutive frame-hashes) */
    int f_hv = ctl_open_write(sock, "hover 120 80");
    int f_fh[4];
    for (int f = 0; f < 4; f++) f_fh[f] = ctl_open_write(sock, "frame-hash");
    free(ctl_read_dyn_close(f_hv, NULL));

    char base_hash[64] = "";
    int flicker = 0;
    bool hash_ok = true;
    for (int f = 0; f < 4; f++) {
        char *bh = ctl_read_dyn_close(f_fh[f], NULL);
        char h[64] = "";
        if (!bh || !extract_json_str(bh, "hash", h, sizeof(h))) {
            hash_ok = false;
        } else if (f == 0) {
            snprintf(base_hash, sizeof(base_hash), "%s", h);
        } else if (strcmp(base_hash, h) != 0) {
            flicker++;
        }
        free(bh);
    }
    res->flicker_frames = flicker;
    res->flicker_ok     = hash_ok && (flicker == 0);

    /* 3.5. (--dynamic-gate) Live-Tick Remount, Dropped-Click, Layout-Thrash & Resize Recovery */
    if ((cfg->dynamic_gate || cfg->explore_mode) && !res->error[0]) {
        bool routing_supported = app->routing_supported;
        if (!routing_supported && has_routing && init_route[0]) {
            char rcmd[320];
            snprintf(rcmd, sizeof(rcmd), "route \"%s\"", init_route);
            if (ctl_send(sock, rcmd, resp, sizeof(resp)) && strstr(resp, "\"ok\":true")) {
                routing_supported = true;
                app->routing_supported = true;
            }
        }
        if (cfg->dynamic_gate) {
            dyn_run_streaming_gate(sock, screenshots_dir, slug, cfg->size_str,
                                   routing_supported, init_route, res);
        }
        /* 4. (--explore) Full Stateful UI Exploration */
        if (cfg->explore_mode) {
            explore_run_phases(sock, screenshots_dir, slug, idx, cfg->capture_overlays,
                               true, routing_supported, init_route, res);
        }
    }

    res->ok = res->audit_ok && res->roundtrip_ok && res->flicker_ok &&
              (res->defect_count == 0) && !res->error[0];
    ctl_hold_end();
}

/* ==================== Parallel Warm Worker Pool ==================== */

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static bool write_all_fd(int fd, const void *src, size_t n) {
    const uint8_t *p = (const uint8_t *)src;
    size_t sent = 0u;
    while (sent < n) {
        ssize_t w = write(fd, p + sent, n - sent);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            return false;
        }
        sent += (size_t)w;
    }
    return true;
}

typedef struct {
    int            route_idx;
    route_result_t res;
} route_msg_t;

typedef struct {
    bool        active;
    pid_t       pid;
    int         pfd;
    size_t      bytes_read;
    route_msg_t cur_msg;
    double      last_activity_sec;
} pool_worker_t;

static void drain_pool_worker(pool_worker_t *w, route_result_t *results, bool *done_flags, int nroutes) {
    if (w->pfd < 0) return;
    uint8_t *buf = (uint8_t *)&w->cur_msg;
    size_t total = sizeof(route_msg_t);
    for (;;) {
        ssize_t r = read(w->pfd, buf + w->bytes_read, total - w->bytes_read);
        if (r > 0) {
            w->bytes_read += (size_t)r;
            if (w->bytes_read >= total) {
                int ri = w->cur_msg.route_idx;
                if (ri >= 0 && ri < nroutes) {
                    results[ri] = w->cur_msg.res;
                    done_flags[ri] = true;
                }
                w->bytes_read = 0u;
                w->last_activity_sec = now_sec();
            }
        } else if (r == 0) {
            close(w->pfd);
            w->pfd = -1;
            return;
        } else {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            close(w->pfd);
            w->pfd = -1;
            return;
        }
    }
}

static void run_routes_parallel(const audit_cfg_t *cfg, char routes[][128], int nroutes,
                                const char *screenshots_dir, int max_jobs, double timeout_sec,
                                route_result_t *results) {
    if (nroutes <= 1 || max_jobs <= 1) {
        warm_app_t app;
        memset(&app, 0, sizeof(app));
        app.pid = -1;
        app.worker_id = 0;
        for (int i = 0; i < nroutes; i++) {
            audit_route_on_warm(&app, cfg, routes[i], screenshots_dir, i, &results[i]);
        }
        warm_app_stop(&app);
        return;
    }

    if (max_jobs > MAX_WORKERS) max_jobs = MAX_WORKERS;
    if (max_jobs > nroutes) max_jobs = nroutes;

    /* Shared atomic 1-byte work-stealing queue across persistent warm workers */
    int work_pipe[2];
    if (pipe(work_pipe) != 0) {
        warm_app_t app;
        memset(&app, 0, sizeof(app));
        app.pid = -1;
        for (int i = 0; i < nroutes; i++) {
            audit_route_on_warm(&app, cfg, routes[i], screenshots_dir, i, &results[i]);
        }
        warm_app_stop(&app);
        return;
    }
    (void)fcntl(work_pipe[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(work_pipe[1], F_SETFD, FD_CLOEXEC);
    for (int i = 0; i < nroutes; i++) {
        uint8_t idx_b = (uint8_t)i;
        (void)write_all_fd(work_pipe[1], &idx_b, 1u);
    }
    close(work_pipe[1]);

    pool_worker_t *workers = (pool_worker_t *)calloc((size_t)max_jobs, sizeof(pool_worker_t));
    bool done_flags[MAX_ROUTES];
    memset(done_flags, 0, sizeof(done_flags));
    if (!workers) {
        close(work_pipe[0]);
        return;
    }

    int running = 0;
    for (int slot = 0; slot < max_jobs; slot++) {
        workers[slot].pfd = -1;
        int pfd[2];
        if (pipe(pfd) != 0) continue;
        (void)fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
        (void)fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
        (void)fcntl(pfd[0], F_SETFL, O_NONBLOCK);

        pid_t pid = fork();
        if (pid < 0) {
            close(pfd[0]);
            close(pfd[1]);
            continue;
        }
        if (pid == 0) {
            (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
            close(pfd[0]);
            warm_app_t app;
            memset(&app, 0, sizeof(app));
            app.pid = -1;
            app.worker_id = slot;

            route_msg_t *msg = (route_msg_t *)calloc(1u, sizeof(route_msg_t));
            if (msg) {
                for (;;) {
                    uint8_t idx_b = 0u;
                    ssize_t rd = read(work_pipe[0], &idx_b, 1u);
                    if (rd <= 0) {
                        if (rd < 0 && errno == EINTR) continue;
                        break;
                    }
                    int ri = (int)idx_b;
                    if (ri < 0 || ri >= nroutes) continue;
                    msg->route_idx = ri;
                    audit_route_on_warm(&app, cfg, routes[ri], screenshots_dir, ri, &msg->res);
                    (void)write_all_fd(pfd[1], msg, sizeof(*msg));
                }
                free(msg);
            }
            warm_app_stop(&app);
            close(work_pipe[0]);
            close(pfd[1]);
            _exit(0);
        }

        close(pfd[1]);
        workers[slot].active            = true;
        workers[slot].pid               = pid;
        workers[slot].pfd               = pfd[0];
        workers[slot].bytes_read        = 0u;
        workers[slot].last_activity_sec = now_sec();
        running++;
    }
    close(work_pipe[0]);

    while (running > 0) {
        struct pollfd pfds[MAX_WORKERS];
        int pmap[MAX_WORKERS];
        int np = 0;
        for (int i = 0; i < max_jobs; i++) {
            if (workers[i].active && workers[i].pfd >= 0) {
                pfds[np].fd      = workers[i].pfd;
                pfds[np].events  = POLLIN | POLLHUP | POLLERR;
                pfds[np].revents = 0;
                pmap[np] = i;
                np++;
            }
        }
        if (np > 0) {
            (void)poll(pfds, (nfds_t)np, 25);
            for (int pi = 0; pi < np; pi++) {
                if (pfds[pi].revents != 0) {
                    drain_pool_worker(&workers[pmap[pi]], results, done_flags, nroutes);
                }
            }
        } else {
            sleep_ms(5);
        }

        double cur_t = now_sec();
        for (int i = 0; i < max_jobs; i++) {
            pool_worker_t *w = &workers[i];
            if (!w->active) continue;
            if (w->pfd >= 0) drain_pool_worker(w, results, done_flags, nroutes);

            int st = 0;
            pid_t wp = waitpid(w->pid, &st, WNOHANG);
            if (wp == w->pid) {
                if (w->pfd >= 0) {
                    drain_pool_worker(w, results, done_flags, nroutes);
                    if (w->pfd >= 0) { close(w->pfd); w->pfd = -1; }
                }
                w->active = false;
                running--;
            } else if (timeout_sec > 0.0 && (cur_t - w->last_activity_sec) > timeout_sec) {
                kill(w->pid, SIGKILL);
                (void)waitpid(w->pid, NULL, 0);
                if (w->pfd >= 0) { close(w->pfd); w->pfd = -1; }
                w->active = false;
                running--;
            }
        }
    }

    for (int i = 0; i < nroutes; i++) {
        if (!done_flags[i]) {
            memset(&results[i], 0, sizeof(route_result_t));
            snprintf(results[i].route, sizeof(results[i].route), "%.127s",
                     routes[i][0] ? routes[i] : "/");
            snprintf(results[i].error, sizeof(results[i].error),
                     "route worker timed out or exited before completing route");
        }
    }
    free(workers);
}

/* ==================== CLI Entrypoint ==================== */

static int split_routes(const char *csv, char out[][128], int max_n) {
    int n = 0;
    const char *p = csv;
    while (*p && n < max_n) {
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

int igni_cmd_audit(int argc, char **argv) {
    audit_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.size_str = "1280x760";

    const char *routes_csv      = NULL;
    const char *screenshots_dir = NULL;
    const char *contact_sheet   = NULL;
    bool        want_overlays   = false;
    bool        json            = false;
    long        ncpu            = sysconf(_SC_NPROCESSORS_ONLN);
    int         max_jobs        = (ncpu > 0 && ncpu <= 16) ? (int)ncpu : 16;
    double      timeout_sec     = 45.0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bin") == 0 && i + 1 < argc) {
            cfg.bin_path = argv[++i];
        } else if (strcmp(argv[i], "--routes") == 0 && i + 1 < argc) {
            routes_csv = argv[++i];
        } else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            cfg.size_str = argv[++i];
        } else if (strcmp(argv[i], "--font-size") == 0 && i + 1 < argc) {
            cfg.font_str = argv[++i];
        } else if ((strcmp(argv[i], "--screenshots-dir") == 0 ||
                    strcmp(argv[i], "--explore-screenshots") == 0) && i + 1 < argc) {
            screenshots_dir = argv[++i];
        } else if (strcmp(argv[i], "--contact-sheet") == 0 && i + 1 < argc) {
            contact_sheet = argv[++i];
        } else if (strcmp(argv[i], "--capture-overlays") == 0) {
            want_overlays = true;
        } else if (strcmp(argv[i], "--explore") == 0) {
            cfg.explore_mode = true;
        } else if (strcmp(argv[i], "--dynamic-gate") == 0) {
            cfg.dynamic_gate = true;
        } else if (strcmp(argv[i], "--no-dynamic-gate") == 0) {
            cfg.dynamic_gate = false;
        } else if (strcmp(argv[i], "--reduced-motion") == 0) {
            cfg.reduced_motion = true;
        } else if (strcmp(argv[i], "--paused") == 0) {
            if (cfg.extra_argc < MAX_EXTRA_ARGS) cfg.extra_args[cfg.extra_argc++] = "--paused";
        } else if (strcmp(argv[i], "--app-arg") == 0 && i + 1 < argc) {
            if (cfg.extra_argc < MAX_EXTRA_ARGS) cfg.extra_args[cfg.extra_argc++] = argv[++i];
        } else if (strcmp(argv[i], "--jobs") == 0 && i + 1 < argc) {
            max_jobs = atoi(argv[++i]);
            if (max_jobs < 1) max_jobs = 1;
            if (max_jobs > MAX_WORKERS) max_jobs = MAX_WORKERS;
        } else if (strcmp(argv[i], "--timeout") == 0 && i + 1 < argc) {
            timeout_sec = ig_tool_strtod(argv[++i], NULL);
            if (timeout_sec < 5.0) timeout_sec = 5.0;
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni audit --bin ./bin/<app> [--routes /,#/manifesto,...]\n"
                   "                  [--size 1280x760] [--font-size N] [--reduced-motion]\n"
                   "                  [--paused] [--app-arg ARG] [--explore] [--dynamic-gate]\n"
                   "                  [--capture-overlays] [--screenshots-dir <dir>]\n"
                   "                  [--contact-sheet <path.png>] [--jobs N] [--json]\n");
            return 0;
        }
    }

    if (!cfg.bin_path || !cfg.bin_path[0]) {
        fprintf(stderr, "igni audit: --bin ./bin/<app> is required\n");
        return 2;
    }

    char temp_sdir[256] = "";
    bool owns_temp_sdir = false;
    const char *work_sdir = screenshots_dir;
    if ((!work_sdir || !work_sdir[0]) && (contact_sheet || want_overlays)) {
        snprintf(temp_sdir, sizeof(temp_sdir), "/tmp/ig_audit_cap_%d", (int)getpid());
        (void)mkdir(temp_sdir, 0755);
        work_sdir = temp_sdir;
        owns_temp_sdir = (!want_overlays);
    }
    cfg.capture_overlays = cfg.explore_mode && (work_sdir != NULL && work_sdir[0] != '\0');

    char routes[MAX_ROUTES][128];
    int nroutes = 0;
    if (routes_csv && routes_csv[0]) {
        nroutes = split_routes(routes_csv, routes, MAX_ROUTES);
    }
    if (nroutes == 0) {
        routes[0][0] = '\0';
        nroutes = 1;
    }

    route_result_t *results = (route_result_t *)calloc((size_t)nroutes, sizeof(route_result_t));
    if (!results) return 2;

    run_routes_parallel(&cfg, routes, nroutes, work_sdir, max_jobs, timeout_sec, results);

    audit_summary_t sum;
    memset(&sum, 0, sizeof(sum));
    sum.all_ok = true;
    for (int i = 0; i < nroutes; i++) {
        if (!results[i].ok) sum.all_ok = false;
        sum.total_issues   += results[i].issue_count;
        sum.total_flicker  += results[i].flicker_frames;
        sum.total_defects  += results[i].defect_count;
        sum.total_controls += results[i].controls_tested;
        sum.total_overlays += results[i].overlays_tested;
        if (results[i].roundtrip_pct > sum.max_rt_pct) sum.max_rt_pct = results[i].roundtrip_pct;
        if (results[i].roundtrip_max_delta > sum.max_rt_delta) sum.max_rt_delta = results[i].roundtrip_max_delta;
    }

    overlay_capture_t global_ovs[MAX_GLOBAL_OVERLAYS];
    int global_ov_count = 0;
    if (cfg.capture_overlays && work_sdir && work_sdir[0]) {
        global_ov_count = audit_finalize_overlays(results, nroutes, work_sdir, global_ovs);
    }

    bool contact_sheet_written = false;
    if (contact_sheet && contact_sheet[0]) {
        contact_sheet_written = audit_build_contact_sheet(contact_sheet, results, nroutes,
                                                          global_ovs, global_ov_count, &sum);
    }

    if (owns_temp_sdir && temp_sdir[0]) {
        for (int i = 0; i < nroutes; i++) {
            if (results[i].dark_screenshot[0]) unlink(results[i].dark_screenshot);
            if (results[i].light_screenshot[0]) unlink(results[i].light_screenshot);
            for (int j = 0; j < results[i].defect_count; j++) {
                if (results[i].defects[j].screenshot[0]) unlink(results[i].defects[j].screenshot);
            }
        }
        for (int g = 0; g < global_ov_count; g++) {
            if (global_ovs[g].path[0]) unlink(global_ovs[g].path);
        }
        (void)rmdir(temp_sdir);
    }

    if (json) {
        audit_emit_json_report(cfg.bin_path, cfg.size_str, cfg.explore_mode, cfg.dynamic_gate,
                               results, nroutes, global_ovs, global_ov_count,
                               contact_sheet, contact_sheet_written, &sum);
    } else {
        audit_emit_text_report(cfg.explore_mode, results, nroutes,
                               contact_sheet, contact_sheet_written, global_ov_count, &sum);
    }

    free(results);
    return sum.all_ok ? 0 : 1;
}
