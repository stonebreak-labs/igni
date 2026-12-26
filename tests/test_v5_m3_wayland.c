#define _GNU_SOURCE
#include <igni/igni.h>
#include <igni/backends/wayland/ig_wayland.h>

#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
const char *__lsan_default_suppressions(void);
const char *__lsan_default_suppressions(void) { return "leak:<unknown module>\n"; }
#endif
#endif

extern const struct wl_interface zwlr_layer_shell_v1_interface;
extern const struct wl_interface zwlr_layer_surface_v1_interface;
extern const struct wl_interface wp_viewporter_interface;
extern const struct wl_interface wp_viewport_interface;
extern const struct wl_interface xdg_wm_base_interface;
extern const struct wl_interface xdg_surface_interface;
extern const struct wl_interface xdg_toplevel_interface;
extern const struct wl_interface xdg_popup_interface;
extern const struct wl_interface xdg_positioner_interface;
extern const struct wl_interface zwp_linux_dmabuf_v1_interface;
extern const struct wl_interface zwp_linux_dmabuf_feedback_v1_interface;

static atomic_int g_pass = 0;
static atomic_int g_fail = 0;

#define CHECK(cond, msg) do {                                                 \
    if (cond) { atomic_fetch_add(&g_pass, 1); }                               \
    else { atomic_fetch_add(&g_fail, 1); fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

static void sleep_ms(int ms) {
    struct timespec ts = { .tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

#include "test_v5_m3_wayland_mock.h"

/* ==================== Test 1: Vblank Pacing & 0% Idle CPU (Item 20) ==================== */

typedef struct {
    mock_srv_t      *srv;
    ig_wl_backend_t *be;
    ig_ctx_t        *ctx;
    ig_sig_bool_t    anim_sig;
    ig_sig_i32_t     burst_sig;
    ig_node_t        label_node;
    int              pipe_fds[2];
    atomic_int       sig_updates, frame_steps, last_dt_us;
} pacing_test_t;

static void pacing_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    pacing_test_t *pt = (pacing_test_t *)ud;
    atomic_store(&pt->last_dt_us, (int)llround(dt_sec * 1e6));
    atomic_fetch_add(&pt->frame_steps, 1);
    ig_node_mark_dirty(ctx, pt->label_node, IG_DIRTY_PAINT);
}

static void pacing_on_extra_fd(int fd, short revents, void *ud) {
    (void)revents;
    pacing_test_t *pt = (pacing_test_t *)ud;
    char cmd = 0;
    while (read(fd, &cmd, 1) == 1) {
        if (cmd == 'B') {
            ig_set(pt->ctx, pt->burst_sig, ig_get(pt->ctx, pt->burst_sig) + 1);
            ig_node_mark_dirty(pt->ctx, pt->label_node, IG_DIRTY_PAINT);
            atomic_fetch_add(&pt->sig_updates, 1);
        } else if (cmd == 'P') {
            ig_set(pt->ctx, pt->anim_sig, false);
        } else if (cmd == 'Q') {
            pt->be->running = false;
        }
    }
}

static void *pacing_driver_thread(void *arg) {
    pacing_test_t *pt = (pacing_test_t *)arg;
    mock_srv_t *s = pt->srv;

    CHECK(wait_for_frame_req(s, 1, 1000), "pacing: initial frame requested wl_surface.frame #1");
    mock_srv_send(s, 'F', 16u);
    CHECK(wait_for_frame_req(s, 2, 1000), "pacing: vblank 16ms requested wl_surface.frame #2");

    int steps_before = atomic_load(&pt->frame_steps);
    pthread_mutex_lock(&s->mu); int commits_before = s->commit_count; pthread_mutex_unlock(&s->mu);

    for (int i = 0; i < 20; i++) {
        char b = 'B'; ssize_t nw = write(pt->pipe_fds[1], &b, 1); (void)nw;
        sleep_ms(1);
    }
    for (int w = 0; w < 500 && atomic_load(&pt->sig_updates) < 20; w += 2) sleep_ms(2);
    sleep_ms(10);

    pthread_mutex_lock(&s->mu); int commits_mid = s->commit_count - commits_before; pthread_mutex_unlock(&s->mu);
    CHECK(atomic_load(&pt->sig_updates) == 20, "pacing: all 20 extra_fd bursts updated reactive signal immediately");
    CHECK((atomic_load(&pt->frame_steps) - steps_before) == 0, "pacing: 0 on_frame steps mid-vblank during 20 bursts");
    CHECK(commits_mid == 0, "pacing: 0 Vulkan frame commits submitted mid-vblank during 20 bursts");

    mock_srv_send(s, 'F', 23u);
    CHECK(wait_for_frame_req(s, 3, 1000), "pacing: vblank 23ms stepped and requested wl_surface.frame #3");
    int steps_vblank = atomic_load(&pt->frame_steps) - steps_before;
    int dt_us        = atomic_load(&pt->last_dt_us);
    pthread_mutex_lock(&s->mu); int commits_vblank = s->commit_count - commits_before; pthread_mutex_unlock(&s->mu);
    CHECK(steps_vblank == 1, "pacing: vblank 16->23 stepped on_frame strictly ONCE");
    CHECK(dt_us >= 6500 && dt_us <= 7500, "pacing: vblank 16->23 produced exact ~0.007s (144Hz) dt_sec");
    CHECK(commits_vblank == 1, "pacing: vblank 16->23 submitted strictly 1 frame instead of 20");

    int steps_occ_before = atomic_load(&pt->frame_steps);
    sleep_ms(135);
    CHECK(atomic_load(&pt->frame_steps) > steps_occ_before,
          "pacing: occluded surface (>100ms without frame_cb) advances safely without deadlock");

    char pause_cmd = 'P'; ssize_t np = write(pt->pipe_fds[1], &pause_cmd, 1); (void)np;
    sleep_ms(20);
    pthread_mutex_lock(&s->mu); int reqs_paused = s->frame_req_count, com_paused = s->commit_count; pthread_mutex_unlock(&s->mu);
    sleep_ms(40);
    pthread_mutex_lock(&s->mu); int reqs_idle = s->frame_req_count, com_idle = s->commit_count; pthread_mutex_unlock(&s->mu);
    CHECK(reqs_idle == reqs_paused && com_idle == com_paused,
          "pacing: animate_sig=false stops requesting wl_surface.frame (0% idle CPU)");

    char quit_cmd = 'Q'; ssize_t nq = write(pt->pipe_fds[1], &quit_cmd, 1); (void)nq;
    return NULL;
}

static void test_vblank_pacing(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    bool ok = connect_mock_backend(&srv, &ctx, &be, "test-vblank-pacing");
    CHECK(ok, "pacing: backend connected to mock Wayland server");
    if (!ok) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 320u, .height = 180u, .namespace_name = "pace-test",
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    CHECK(!ig_win_is_null(win), "pacing: layer-shell window created on mock Wayland");

    pacing_test_t pt;
    memset(&pt, 0, sizeof(pt));
    pt.srv = &srv; pt.be = be; pt.ctx = ctx;
    CHECK(pipe(pt.pipe_fds) == 0, "pacing: extra_fd burst pipe created");
    fcntl(pt.pipe_fds[0], F_SETFL, O_NONBLOCK);
    pt.anim_sig   = ig_tsig_bool(ctx, true);
    pt.burst_sig  = ig_tsig_i32(ctx, 0);
    pt.label_node = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, pt.label_node, "Pacing");
    ig_node_append(ctx, ig_win_root(ctx, win), pt.label_node);
    (void)ig_on_frame(ctx, pt.anim_sig.sig, pacing_on_frame, &pt);
    CHECK(ig_wl_backend_add_fd(be, pt.pipe_fds[0], POLLIN, pacing_on_extra_fd, &pt),
          "pacing: registered extra_fd pipe");

    pthread_t drv;
    pthread_create(&drv, NULL, pacing_driver_thread, &pt);
    ig_wl_backend_run(be, win);
    pthread_join(drv, NULL);

    close(pt.pipe_fds[0]); close(pt.pipe_fds[1]);
    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Helpers for Content-Fit Tests ==================== */

static void append_test_rows(ig_ctx_t *ctx, ig_node_t parent, int count, bool long_wrap) {
    ig_rgba_t fg = ig_ctx_tokens(ctx)->fg_primary;
    for (int i = 0; i < count; i++) {
        ig_node_t row = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t li = ig_layout_in_default();
        li.width = ig_pct(100.0f);
        li.pad   = ig_pad_px(6.0f);
        if (!long_wrap) li.height = ig_px(36.0f); /* ig-lint-ok: deterministic pixel geometry test */
        ig_node_set_layout(ctx, row, &li);

        ig_node_t txt = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_set_text(ctx, txt, long_wrap
            ? "Wrapping row description that wraps cleanly when scrollbar auto_gutter activates"
            : "Queue row item");
        ig_node_set_text_style(ctx, txt, IG_TYPE_BODY, IG_TOK_FG_PRIMARY, fg, true);
        ig_node_append(ctx, row, txt);
        ig_node_append(ctx, parent, row);
    }
}

/* ==================== Test (a): Smooth Scroll Progression with on_tick == NULL ==================== */

typedef struct {
    mock_srv_t      *srv;
    ig_wl_backend_t *be;
    ig_ctx_t        *ctx;
    ig_node_t        scroll_node;
    int              pipe_fds[2];
    atomic_int       sampled_y_x10;
    atomic_int       anim_active_flag;
    atomic_int       sample_seq;
} scroll_test_t;

static void scroll_on_extra_fd(int fd, short revents, void *ud) {
    (void)revents;
    scroll_test_t *st = (scroll_test_t *)ud;
    char cmd = 0;
    while (read(fd, &cmd, 1) == 1) {
        if (cmd == 'S') {
            (void)ig_scroll_by_smooth(st->ctx, st->scroll_node, 0.0f, 300.0f);
        } else if (cmd == 'Q') {
            const ig_layout_out_t *lo = ig_node_get_rect_out(st->ctx, st->scroll_node);
            atomic_store(&st->sampled_y_x10, lo ? (int)lroundf(lo->scroll_y * 10.0f) : 0);
            atomic_store(&st->anim_active_flag, ig_anim_has_active(st->ctx) ? 1 : 0);
            atomic_fetch_add(&st->sample_seq, 1);
            st->be->running = false;
        } else if (cmd == 'P') {
            const ig_layout_out_t *lo = ig_node_get_rect_out(st->ctx, st->scroll_node);
            atomic_store(&st->sampled_y_x10, lo ? (int)lroundf(lo->scroll_y * 10.0f) : 0);
            atomic_store(&st->anim_active_flag, ig_anim_has_active(st->ctx) ? 1 : 0);
            atomic_fetch_add(&st->sample_seq, 1);
        }
    }
}

static void *scroll_driver_thread(void *arg) {
    scroll_test_t *st = (scroll_test_t *)arg;
    mock_srv_t *s = st->srv;
    for (int t = 0; t < 500; t += 2) {
        pthread_mutex_lock(&s->mu); int cc = s->commit_count; pthread_mutex_unlock(&s->mu);
        if (cc >= 2) break;
        sleep_ms(2);
    }
    sleep_ms(15);

    /* Trigger smooth wheel scroll while idle and with on_tick == NULL */
    char cmd_s = 'S'; ssize_t ns = write(st->pipe_fds[1], &cmd_s, 1); (void)ns;
    CHECK(wait_for_frame_req(s, 1, 1000), "smooth-scroll: ig_scroll_by_smooth armed wl_surface.frame with on_tick==NULL");

    /* Pump 144Hz (7ms) vblanks until smooth scroll settles to target 300px */
    uint32_t ts = 100u;
    int req_n = 1;
    for (int f = 0; f < 90; f++) {
        ts += 7u;
        mock_srv_send(s, 'F', ts);
        if (!wait_for_frame_req(s, req_n + 1, 30)) {
            break;
        }
        req_n++;
    }
    sleep_ms(20);

    int prev_seq = atomic_load(&st->sample_seq);
    char cmd_p = 'P'; ssize_t np = write(st->pipe_fds[1], &cmd_p, 1); (void)np;
    for (int t = 0; t < 500 && atomic_load(&st->sample_seq) == prev_seq; t += 2) sleep_ms(2);

    float final_y = (float)atomic_load(&st->sampled_y_x10) * 0.1f;
    CHECK(fabsf(final_y - 300.0f) < 1.5f && atomic_load(&st->anim_active_flag) == 0,
          "smooth-scroll: progressed to completion (scroll_y~=300px, anim settled)");

    pthread_mutex_lock(&s->mu); int req_after = s->frame_req_count; pthread_mutex_unlock(&s->mu);
    sleep_ms(30);
    pthread_mutex_lock(&s->mu); int req_idle = s->frame_req_count; pthread_mutex_unlock(&s->mu);
    CHECK(req_idle == req_after, "smooth-scroll: 0 further frame_cb requests once settled (0% idle CPU)");

    char cmd_q = 'Q'; ssize_t nq = write(st->pipe_fds[1], &cmd_q, 1); (void)nq;
    return NULL;
}

static void test_smooth_scroll_wayland(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    if (!connect_mock_backend(&srv, &ctx, &be, "test-smooth-scroll")) return;
    CHECK(be->on_tick == NULL, "smooth-scroll: on_tick is NULL");

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 360u, .height = 200u, .namespace_name = "scroll-test",
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_t scroll = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t sli = ig_layout_in_default();
    sli.dir = IG_DIR_COL; sli.width = ig_pct(100.0f); sli.height = ig_pct(100.0f);
    sli.scroll_y = true; sli.gap_y = ig_px(4.0f);
    ig_node_set_layout(ctx, scroll, &sli);
    ig_node_append(ctx, root, scroll);
    append_test_rows(ctx, scroll, 30, false);

    scroll_test_t st;
    memset(&st, 0, sizeof(st));
    st.srv = &srv; st.be = be; st.ctx = ctx; st.scroll_node = scroll;
    CHECK(pipe(st.pipe_fds) == 0, "smooth-scroll: pipe created");
    fcntl(st.pipe_fds[0], F_SETFL, O_NONBLOCK);
    ig_wl_backend_add_fd(be, st.pipe_fds[0], POLLIN, scroll_on_extra_fd, &st);

    pthread_t drv;
    pthread_create(&drv, NULL, scroll_driver_thread, &st);
    ig_wl_backend_run(be, win);
    pthread_join(drv, NULL);

    close(st.pipe_fds[0]); close(st.pipe_fds[1]);
    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Test (b): Multi-Window Single-Step & Zero Spurious Commits ==================== */

typedef struct {
    mock_srv_t      *srv;
    ig_wl_backend_t *be;
    ig_ctx_t        *ctx;
    ig_sig_bool_t    anim_sig;
    ig_node_t        bar_lbl, pop_lbl;
    int              pipe_fds[2];
    atomic_int       dirty_both;
    atomic_int       frame_steps, last_dt_us;
} multi_win_test_t;

static void multi_win_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    multi_win_test_t *mt = (multi_win_test_t *)ud;
    atomic_store(&mt->last_dt_us, (int)llround(dt_sec * 1e6));
    atomic_fetch_add(&mt->frame_steps, 1);
    ig_node_mark_dirty(ctx, mt->pop_lbl, IG_DIRTY_PAINT);
    if (atomic_load(&mt->dirty_both)) {
        ig_node_mark_dirty(ctx, mt->bar_lbl, IG_DIRTY_PAINT);
    }
}

static void multi_win_on_extra_fd(int fd, short revents, void *ud) {
    (void)revents;
    multi_win_test_t *mt = (multi_win_test_t *)ud;
    char cmd = 0;
    while (read(fd, &cmd, 1) == 1) {
        if (cmd == 'B') atomic_store(&mt->dirty_both, 1);
        else if (cmd == 'Q') mt->be->running = false;
    }
}

static void *multi_win_driver_thread(void *arg) {
    multi_win_test_t *mt = (multi_win_test_t *)arg;
    mock_srv_t *s = mt->srv;

    CHECK(wait_for_frame_req(s, 1, 1000), "multi-win: initial frame armed 1 wl_surface.frame");
    mock_srv_send(s, 'F', 16u);
    CHECK(wait_for_frame_req(s, 2, 1000), "multi-win: vblank #1 armed frame_cb #2");
    mock_srv_send(s, 'F', 23u);
    CHECK(wait_for_frame_req(s, 3, 1000), "multi-win: vblank #2 armed frame_cb #3");

    /* Snapshot clean bar (surf 0) stats while only popout (surf 1) is dirty */
    pthread_mutex_lock(&s->mu);
    int bar_com_0 = s->surfs[0].commit_count;
    int bar_req_0 = s->surfs[0].frame_req_count;
    int tot_req_0 = s->frame_req_count;
    pthread_mutex_unlock(&s->mu);
    int steps_0 = atomic_load(&mt->frame_steps);

    uint32_t ts = 23u;
    bool all_exact_dt = true;
    for (int i = 0; i < 4; i++) {
        ts += 7u;
        mock_srv_send(s, 'F', ts);
        CHECK(wait_for_frame_req(s, tot_req_0 + i + 1, 1000), "multi-win: vblank stepped cleanly");
        int dt_us = atomic_load(&mt->last_dt_us);
        if (dt_us < 6500 || dt_us > 7500) all_exact_dt = false;
    }

    pthread_mutex_lock(&s->mu);
    int bar_com_1 = s->surfs[0].commit_count;
    int bar_req_1 = s->surfs[0].frame_req_count;
    int tot_req_1 = s->frame_req_count;
    pthread_mutex_unlock(&s->mu);
    int steps_1 = atomic_load(&mt->frame_steps);

    CHECK((steps_1 - steps_0) == 4 && all_exact_dt,
          "multi-win: 4 vblanks stepped on_frame strictly 4 times with exact 7ms dt_sec");
    CHECK((tot_req_1 - tot_req_0) == 4,
          "multi-win: strictly 1 wl_surface.frame armed per vblank across 2 windows");
    CHECK(bar_com_1 == bar_com_0 && bar_req_1 == bar_req_0,
          "multi-win: clean sibling bar had 0 spurious commits and 0 spurious frame_cb requests");

    /* Now dirty BOTH bar and popout every frame -> still strictly 1 frame_cb & 1 step per vblank */
    char cmd_b = 'B'; ssize_t nb = write(mt->pipe_fds[1], &cmd_b, 1); (void)nb;
    int steps_b0 = atomic_load(&mt->frame_steps);
    pthread_mutex_lock(&s->mu); int req_b0 = s->frame_req_count; pthread_mutex_unlock(&s->mu);
    for (int i = 0; i < 3; i++) {
        ts += 7u;
        mock_srv_send(s, 'F', ts);
        CHECK(wait_for_frame_req(s, req_b0 + i + 1, 1000), "multi-win-both: vblank stepped");
    }
    pthread_mutex_lock(&s->mu); int req_b1 = s->frame_req_count; pthread_mutex_unlock(&s->mu);
    int steps_b1 = atomic_load(&mt->frame_steps);
    CHECK((steps_b1 - steps_b0) == 3 && (req_b1 - req_b0) == 3,
          "multi-win: 2 simultaneously dirty windows still step once & arm 1 pacing frame_cb per vblank");

    char cmd_q = 'Q'; ssize_t nq = write(mt->pipe_fds[1], &cmd_q, 1); (void)nq;
    return NULL;
}

static void test_multi_window_pacing(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    if (!connect_mock_backend(&srv, &ctx, &be, "test-multi-win")) return;

    ig_wl_layer_desc_t bar_d = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT,
        .width = 0u, .height = 36u, .namespace_name = "multi-bar",
    };
    ig_wl_layer_desc_t pop_d = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_OVERLAY,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 320u, .height = 200u, .namespace_name = "multi-popout",
    };
    ig_win_t bar = ig_wl_layer_create(be, &bar_d);
    ig_win_t pop = ig_wl_layer_create(be, &pop_d);
    CHECK(!ig_win_is_null(bar) && !ig_win_is_null(pop), "multi-win: bar + popout created");

    multi_win_test_t mt;
    memset(&mt, 0, sizeof(mt));
    mt.srv = &srv; mt.be = be; mt.ctx = ctx;
    CHECK(pipe(mt.pipe_fds) == 0, "multi-win: pipe created");
    fcntl(mt.pipe_fds[0], F_SETFL, O_NONBLOCK);
    mt.anim_sig = ig_tsig_bool(ctx, true);
    mt.bar_lbl  = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, mt.bar_lbl, "Bar");
    ig_node_append(ctx, ig_win_root(ctx, bar), mt.bar_lbl);
    mt.pop_lbl  = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, mt.pop_lbl, "Popout");
    ig_node_append(ctx, ig_win_root(ctx, pop), mt.pop_lbl);
    (void)ig_on_frame(ctx, mt.anim_sig.sig, multi_win_on_frame, &mt);
    ig_wl_backend_add_fd(be, mt.pipe_fds[0], POLLIN, multi_win_on_extra_fd, &mt);

    pthread_t drv;
    pthread_create(&drv, NULL, multi_win_driver_thread, &mt);
    ig_wl_backend_run(be, bar);
    pthread_join(drv, NULL);

    close(mt.pipe_fds[0]); close(mt.pipe_fds[1]);
    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Test (c): Idle-Resume 120ms Animation (Zero 100ms Snap) ==================== */

typedef struct {
    mock_srv_t      *srv;
    ig_wl_backend_t *be;
    ig_ctx_t        *ctx;
    ig_node_t        anim_box;
    int              pipe_fds[2];
    atomic_int       opacity_milli;
    atomic_int       sample_seq;
} resume_test_t;

static void resume_on_extra_fd(int fd, short revents, void *ud) {
    (void)revents;
    resume_test_t *rt = (resume_test_t *)ud;
    char cmd = 0;
    while (read(fd, &cmd, 1) == 1) {
        if (cmd == 'A') {
            (void)ig_transition_node(rt->ctx, rt->anim_box, IG_ANIM_PROP_OPACITY,
                                     1.0f, 0.120f, IG_EASE_OUT_CUBIC);
        } else if (cmd == 'P') {
            const ig_style_t *st = ig_node_get_style(rt->ctx, rt->anim_box);
            atomic_store(&rt->opacity_milli, st ? (int)lroundf(st->opacity * 1000.0f) : 0);
            atomic_fetch_add(&rt->sample_seq, 1);
        } else if (cmd == 'Q') {
            rt->be->running = false;
        }
    }
}

static void *resume_driver_thread(void *arg) {
    resume_test_t *rt = (resume_test_t *)arg;
    mock_srv_t *s = rt->srv;
    for (int t = 0; t < 500; t += 2) {
        pthread_mutex_lock(&s->mu); int cc = s->commit_count; pthread_mutex_unlock(&s->mu);
        if (cc >= 2) break;
        sleep_ms(2);
    }
    /* Idle pause >= 250ms before starting a fresh 120ms animation */
    sleep_ms(260);

    char cmd_a = 'A'; ssize_t na = write(rt->pipe_fds[1], &cmd_a, 1); (void)na;
    CHECK(wait_for_frame_req(s, 1, 1000), "idle-resume: 120ms animation armed wl_surface.frame #1");

    int seq0 = atomic_load(&rt->sample_seq);
    char cmd_p = 'P'; ssize_t np = write(rt->pipe_fds[1], &cmd_p, 1); (void)np;
    for (int t = 0; t < 500 && atomic_load(&rt->sample_seq) == seq0; t += 2) sleep_ms(2);
    float op_f0 = (float)atomic_load(&rt->opacity_milli) * 0.001f;
    CHECK(op_f0 < 0.20f, "idle-resume: frame-0 after 260ms idle did NOT jump 100ms (progress < 0.20)");

    /* Pump 25 vblanks @ 7ms (175ms > 120ms) -> animation finishes cleanly to 1.0 */
    uint32_t ts = 500u;
    int req_n = 1;
    for (int f = 0; f < 30; f++) {
        ts += 7u;
        mock_srv_send(s, 'F', ts);
        if (!wait_for_frame_req(s, req_n + 1, 30)) break;
        req_n++;
    }
    sleep_ms(15);
    int seq1 = atomic_load(&rt->sample_seq);
    np = write(rt->pipe_fds[1], &cmd_p, 1); (void)np;
    for (int t = 0; t < 500 && atomic_load(&rt->sample_seq) == seq1; t += 2) sleep_ms(2);
    float op_done = (float)atomic_load(&rt->opacity_milli) * 0.001f;
    CHECK(op_done > 0.99f, "idle-resume: 120ms animation progressed smoothly to 1.0 over vblanks");

    char cmd_q = 'Q'; ssize_t nq = write(rt->pipe_fds[1], &cmd_q, 1); (void)nq;
    return NULL;
}

static void test_idle_resume_no_snap(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    if (!connect_mock_backend(&srv, &ctx, &be, "test-idle-resume")) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 240u, .height = 120u, .namespace_name = "resume-test",
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    ig_node_t box = ig_node_create(ctx, IG_NODE_BOX);
    ig_style_t st = ig_style_default();
    st.opacity = 0.0f;
    ig_node_set_style(ctx, box, &st);
    ig_node_append(ctx, ig_win_root(ctx, win), box);

    resume_test_t rt;
    memset(&rt, 0, sizeof(rt));
    rt.srv = &srv; rt.be = be; rt.ctx = ctx; rt.anim_box = box;
    CHECK(pipe(rt.pipe_fds) == 0, "idle-resume: pipe created");
    fcntl(rt.pipe_fds[0], F_SETFL, O_NONBLOCK);
    ig_wl_backend_add_fd(be, rt.pipe_fds[0], POLLIN, resume_on_extra_fd, &rt);

    pthread_t drv;
    pthread_create(&drv, NULL, resume_driver_thread, &rt);
    ig_wl_backend_run(be, win);
    pthread_join(drv, NULL);

    close(rt.pipe_fds[0]); close(rt.pipe_fds[1]);
    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Test 2: Content-Fit Layer-Shell & Anti-Oscillation (Item 21) ==================== */

static void test_content_fit_and_anti_oscillation(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    bool ok = connect_mock_backend(&srv, &ctx, &be, "test-content-fit");
    CHECK(ok, "fit: backend connected to mock Wayland server (1920x1080)");
    if (!ok) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_OVERLAY, .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 360u, .height = 0u, .margin_top = 40, .margin_bottom = 8,
        .namespace_name = "fit-popout", .fit_content_w = false, .fit_content_h = true,
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    CHECK(!ig_win_is_null(win), "fit: fit_content_h layer-shell popout created");
    ig_node_t root = ig_win_root(ctx, win);
    ig_layout_in_t rli = ig_layout_in_default();
    rli.dir = IG_DIR_COL; rli.pad = ig_pad_px(12.0f); rli.gap_y = ig_px(6.0f);
    ig_node_set_layout(ctx, root, &rli);
    ig_node_t scroll = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t sli = ig_layout_in_default();
    sli.dir = IG_DIR_COL; sli.width = ig_pct(100.0f); sli.flex_grow = 1.0f;
    sli.gap_y = ig_px(6.0f); sli.scroll_y = true; sli.auto_gutter = true;
    ig_node_set_layout(ctx, scroll, &sli);
    ig_node_append(ctx, root, scroll);

    append_test_rows(ctx, scroll, 3, false);
    CHECK(ig_wl_backend_render_win(be, win, true, NULL, NULL), "fit: 3-row render succeeded");
    wl_display_roundtrip(be->dpy);
    float lw3 = 0.0f, lh3 = 0.0f; ig_win_size(ctx, win, &lw3, &lh3);
    pthread_mutex_lock(&srv.mu);
    uint32_t sw3 = srv.last_set_size_w, sh3 = srv.last_set_size_h;
    int32_t vw3 = srv.last_vp_w, vh3 = srv.last_vp_h; int ss3 = srv.set_size_count;
    pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(lw3) == 360 && lroundf(lh3) == 144 && sw3 == 360u && sh3 == 144u && vw3 == 360 && vh3 == 144,
          "fit: 3-row flex_grow scroll popout commits exact snug H_3=144 to layer_surface & wp_viewport");

    append_test_rows(ctx, scroll, 9, false);
    CHECK(ig_wl_backend_render_win(be, win, false, NULL, NULL), "fit: 12-row render succeeded");
    wl_display_roundtrip(be->dpy);
    float lw12 = 0.0f, lh12 = 0.0f; ig_win_size(ctx, win, &lw12, &lh12);
    pthread_mutex_lock(&srv.mu);
    uint32_t sw12 = srv.last_set_size_w, sh12 = srv.last_set_size_h; int ss12 = srv.set_size_count;
    pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(lh12) == 522 && sw12 == 360u && sh12 == 522u && (ss12 - ss3) == 1,
          "fit: 12-row drawer grows to H_12=522 in 1 frame (1 set_size, 0 roundtrip blocks)");

    ig_node_clear_children(ctx, scroll);
    append_test_rows(ctx, scroll, 100, true);
    CHECK(ig_wl_backend_render_win(be, win, false, NULL, NULL), "fit: 100-row clamped render succeeded");
    wl_display_roundtrip(be->dpy);
    float lwc = 0.0f, lhc = 0.0f; ig_win_size(ctx, win, &lwc, &lhc);
    pthread_mutex_lock(&srv.mu);
    uint32_t swc = srv.last_set_size_w, shc = srv.last_set_size_h; int ssc = srv.set_size_count;
    pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(lwc) == 360 && lroundf(lhc) == 1032 && swc == 360u && shc == 1032u,
          "fit: 100 wrapping rows clamp cleanly to output_h - margins (1080 - 48 = 1032)");

    bool zero_osc = true;
    for (int f = 0; f < 10; f++) {
        ig_node_mark_dirty(ctx, root, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
        (void)ig_wl_backend_render_win(be, win, false, NULL, NULL);
        float fw = 0.0f, fh = 0.0f; ig_win_size(ctx, win, &fw, &fh);
        if (lroundf(fw) != 360 || lroundf(fh) != 1032) { zero_osc = false; break; }
    }
    wl_display_roundtrip(be->dpy);
    pthread_mutex_lock(&srv.mu); int ss10 = srv.set_size_count, perrs = srv.protocol_errors; pthread_mutex_unlock(&srv.mu);
    CHECK(zero_osc && ss10 == ssc && perrs == 0,
          "fit: 10 consecutive layout-dirty frames with auto_gutter wrapping exhibit 0 oscillation");

    ig_node_clear_children(ctx, scroll);
    append_test_rows(ctx, scroll, 3, false);
    (void)ig_wl_backend_render_win(be, win, false, NULL, NULL);
    wl_display_roundtrip(be->dpy);
    float lws = 0.0f, lhs = 0.0f; ig_win_size(ctx, win, &lws, &lhs);
    CHECK(lroundf(lhs) == 144, "fit: shrinking back to 3 rows restores snug height H_3=144");

    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Test (d): Clamped Configure Stabilization & xdg_popup Configure Sync ==================== */

static void test_clamped_configure_and_popup_sync(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    if (!connect_mock_backend(&srv, &ctx, &be, "test-clamp-popup")) return;

    /* 1. Dual-anchor bar compliance */
    ig_wl_layer_desc_t bar_d = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT | IG_WL_ANCHOR_TOP,
        .width = 0u, .height = 0u, .namespace_name = "dual-anchor-bar",
        .fit_content_w = false, .fit_content_h = true,
    };
    ig_win_t bar = ig_wl_layer_create(be, &bar_d);
    ig_node_t broot = ig_win_root(ctx, bar);
    ig_layout_in_t bli = ig_layout_in_default();
    bli.dir = IG_DIR_COL; bli.pad = ig_pad_px(8.0f); bli.gap_y = ig_px(4.0f);
    ig_node_set_layout(ctx, broot, &bli);
    append_test_rows(ctx, broot, 4, false);
    CHECK(ig_wl_backend_render_win(be, bar, true, NULL, NULL), "dual: dual-anchor layer rendered");
    wl_display_roundtrip(be->dpy);
    pthread_mutex_lock(&srv.mu);
    uint32_t d_w = srv.last_set_size_w, d_h = srv.last_set_size_h; int d_e = srv.protocol_errors;
    pthread_mutex_unlock(&srv.mu);
    CHECK(d_w == 0u && d_h == 172u && d_e == 0,
          "dual: LEFT|RIGHT|TOP fit_content_h passes width=0, height=172 (0 protocol errors)");
    ig_wl_win_destroy(be, bar);

    /* 2. Compositor-clamped configure: request h=720, compositor clamps to h=600 -> 0 ping-pong across 10 frames */
    pthread_mutex_lock(&srv.mu);
    srv.clamp_max_h            = 600u;
    srv.auto_reconfigure_layer = true;
    pthread_mutex_unlock(&srv.mu);

    ig_wl_layer_desc_t cld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_OVERLAY,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 360u, .height = 0u, .namespace_name = "clamp-popout",
        .fit_content_w = false, .fit_content_h = true,
    };
    ig_win_t cwin = ig_wl_layer_create(be, &cld);
    ig_node_t croot = ig_win_root(ctx, cwin);
    ig_layout_in_t crli = ig_layout_in_default();
    crli.dir = IG_DIR_COL;
    ig_node_set_layout(ctx, croot, &crli);
    append_test_rows(ctx, croot, 20, false); /* 20 * 36 = 720px */

    CHECK(ig_wl_backend_render_win(be, cwin, true, NULL, NULL), "clamp: initial render requested 720px");
    wl_display_roundtrip(be->dpy); /* receives clamped configure(360, 600) */
    float cw0 = 0.0f, ch0 = 0.0f; ig_win_size(ctx, cwin, &cw0, &ch0);
    pthread_mutex_lock(&srv.mu); int ss_clamped = srv.set_size_count; pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(cw0) == 360 && lroundf(ch0) == 600,
          "clamp: compositor clamped 720px request down to 600px");

    bool zero_pingpong = true;
    for (int f = 0; f < 10; f++) {
        ig_node_mark_dirty(ctx, croot, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
        (void)ig_wl_backend_render_win(be, cwin, false, NULL, NULL);
        wl_display_roundtrip(be->dpy);
        float fw = 0.0f, fh = 0.0f; ig_win_size(ctx, cwin, &fw, &fh);
        if (lroundf(fw) != 360 || lroundf(fh) != 600) { zero_pingpong = false; break; }
    }
    pthread_mutex_lock(&srv.mu); int ss_after10 = srv.set_size_count; pthread_mutex_unlock(&srv.mu);
    CHECK(zero_pingpong && ss_after10 == ss_clamped,
          "clamp: 10 subsequent layout-dirty frames stabilize with 0 ping-pong set_size calls");

    /* Shrinking natural content below clamp (5 * 36 = 180 < 600) clears clamp & shrinks cleanly */
    ig_node_clear_children(ctx, croot);
    append_test_rows(ctx, croot, 5, false);
    (void)ig_wl_backend_render_win(be, cwin, false, NULL, NULL);
    wl_display_roundtrip(be->dpy);
    float cw_sh = 0.0f, ch_sh = 0.0f; ig_win_size(ctx, cwin, &cw_sh, &ch_sh);
    CHECK(lroundf(ch_sh) == 180, "clamp: shrinking natural content below 600px clears clamp to 180px");
    ig_wl_win_destroy(be, cwin);

    /* 3. xdg_popup reposition MUST wait for xdg_popup.configure + xdg_surface.configure before presenting */
    pthread_mutex_lock(&srv.mu);
    srv.clamp_max_w           = 0u;
    srv.clamp_max_h           = 0u;
    srv.hold_popup_reposition = true;
    pthread_mutex_unlock(&srv.mu);

    ig_win_t top = ig_win_create(ctx, "Parent", 640.0f, 480.0f, 1.0f);
    ig_rect_t anchor = { 20.0f, 20.0f, 80.0f, 28.0f };
    ig_win_t pop = ig_win_create_popup(ctx, top, anchor, 240.0f, 160.0f);
    CHECK(ig_wl_win_set_fit_content(be, pop, true, true, 480u, 320u),
          "popup: ig_wl_win_set_fit_content succeeds on xdg_popup");
    ig_node_t proot = ig_win_root(ctx, pop);
    ig_layout_in_t pli = ig_layout_in_default();
    pli.dir = IG_DIR_COL; pli.pad = ig_pad_px(10.0f); pli.gap_y = ig_px(4.0f);
    ig_node_set_layout(ctx, proot, &pli);
    ig_node_t box = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t xli = ig_layout_in_default();
    xli.width = ig_px(280.0f); xli.height = ig_px(180.0f); /* ig-lint-ok: deterministic popup fit size */
    ig_node_set_layout(ctx, box, &xli);
    ig_node_append(ctx, proot, box);

    pthread_mutex_lock(&srv.mu); int com_before_pop = srv.commit_count; pthread_mutex_unlock(&srv.mu);
    CHECK(ig_wl_backend_render_win(be, pop, true, NULL, NULL), "popup: reposition request issued");
    wl_display_roundtrip(be->dpy);

    float pw_pre = 0.0f, ph_pre = 0.0f; ig_win_size(ctx, pop, &pw_pre, &ph_pre);
    uint32_t phys_w_pre = 0u, phys_h_pre = 0u;
    (void)ig_wl_backend_win_phys_size(be, pop, &phys_w_pre, &phys_h_pre);
    pthread_mutex_lock(&srv.mu);
    int repos_pre = srv.popup_reposition_count;
    int com_pre   = srv.commit_count;
    int32_t gw_pre = srv.last_geom_w;
    pthread_mutex_unlock(&srv.mu);
    CHECK(repos_pre == 1 && lroundf(pw_pre) == 240 && lroundf(ph_pre) == 160 &&
          phys_w_pre == 240u && phys_h_pre == 160u && com_pre == com_before_pop && gw_pre != 300,
          "popup: waits for xdg_popup.configure + xdg_surface.configure before resizing or presenting");

    /* Release held configure -> client acks, resizes, sets geometry, and presents at 300x200 */
    mock_srv_send(&srv, 'R', 0u);
    sleep_ms(10);
    wl_display_roundtrip(be->dpy);
    CHECK(ig_wl_backend_render_win(be, pop, false, NULL, NULL), "popup: post-configure render succeeded");
    wl_display_roundtrip(be->dpy);
    float pw = 0.0f, ph = 0.0f; ig_win_size(ctx, pop, &pw, &ph);
    uint32_t phys_w = 0u, phys_h = 0u;
    (void)ig_wl_backend_win_phys_size(be, pop, &phys_w, &phys_h);
    pthread_mutex_lock(&srv.mu);
    int repos_post = srv.popup_reposition_count;
    int com_post   = srv.commit_count;
    int32_t gw = srv.last_geom_w, gh = srv.last_geom_h;
    pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(pw) == 300 && lroundf(ph) == 200 && phys_w == 300u && phys_h == 200u &&
          gw == 300 && gh == 200 && repos_post == 1 && com_post > com_before_pop,
          "popup: post-configure resize & present stabilized at 300x200 with 0 extra repositions");

    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Test (e) & (f): Divider/Fixed-Scroll Sizing & Zero Side Effects ==================== */

typedef struct {
    int   bp_fires;
    int   size_fires;
    int   obs_fires;
    float max_obs_w;
    bool  armed;
    ig_sig_t bp_sig;
    ig_sig_t size_sig;
} fit_side_fx_t;

static void fit_bp_eff(ig_ctx_t *ctx, void *ud) {
    fit_side_fx_t *fx = (fit_side_fx_t *)ud;
    (void)ig_sig_get_i32(ctx, fx->bp_sig);
    if (fx->armed) fx->bp_fires++;
}

static void fit_size_eff(ig_ctx_t *ctx, void *ud) {
    fit_side_fx_t *fx = (fit_side_fx_t *)ud;
    (void)ig_sig_get_i32(ctx, fx->size_sig);
    if (fx->armed) fx->size_fires++;
}

static void fit_layout_obs(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)ctx; (void)node;
    fit_side_fx_t *fx = (fit_side_fx_t *)ud;
    if (fx->armed) {
        fx->obs_fires++;
        if (rect.w > fx->max_obs_w) fx->max_obs_w = rect.w;
    }
}

static void test_divider_fixed_scroll_and_zero_side_effects(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    if (!connect_mock_backend(&srv, &ctx, &be, "test-fit-tree")) return;

    /* (e1) fit_content_w with IG_DIVIDER (width=100%) must size snugly to text/button, NOT cap_w=1920 */
    ig_wl_layer_desc_t wd = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_OVERLAY,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 0u, .height = 0u, .namespace_name = "divider-fit",
        .fit_content_w = true, .fit_content_h = true,
    };
    ig_win_t wdiv = ig_wl_layer_create(be, &wd);
    ig_node_t droot = ig_win_root(ctx, wdiv);
    ig_layout_in_t drli = ig_layout_in_default();
    drli.dir = IG_DIR_COL; drli.pad = ig_pad_rem(0.75f); drli.gap_y = ig_rem(0.5f);
    ig_node_set_layout(ctx, droot, &drli);

    IG_MOUNT(ctx, droot) {
        IG_TEXT("Compact Popout", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE }
        }) {}
        IG_BUTTON(&(ig_btn_t){ .label = "Apply", .variant = IG_BTN_SOLID });
    }
    CHECK(ig_wl_backend_render_win(be, wdiv, true, NULL, NULL), "divider-fit: render succeeded");
    wl_display_roundtrip(be->dpy);
    float dw = 0.0f, dh = 0.0f; ig_win_size(ctx, wdiv, &dw, &dh);
    CHECK(dw > 70.0f && dw < 320.0f && dh > 40.0f && dh < 200.0f,
          "divider-fit: fit_content_w with 100%-width divider sizes snugly (NOT cap_w=1920)");
    ig_wl_win_destroy(be, wdiv);

    /* (e2) fit_content_h with fixed-height IG_SCROLL (h=12rem) + 2000px inner items sizes snugly to 12rem + chrome */
    ig_wl_layer_desc_t sd = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_OVERLAY,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 360u, .height = 0u, .margin_top = 40, .margin_bottom = 8,
        .namespace_name = "fixed-scroll-fit",
        .fit_content_w = false, .fit_content_h = true,
    };
    ig_win_t wscr = ig_wl_layer_create(be, &sd);
    ig_node_t sroot = ig_win_root(ctx, wscr);
    ig_layout_in_t srli = ig_layout_in_default();
    srli.dir = IG_DIR_COL; srli.pad = ig_pad_px(12.0f); srli.gap_y = ig_px(6.0f);
    ig_node_set_layout(ctx, sroot, &srli);

    ig_node_t hdr = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t hli = ig_layout_in_default();
    hli.width = ig_pct(100.0f); hli.height = ig_px(32.0f); /* ig-lint-ok: deterministic chrome height */
    ig_node_set_layout(ctx, hdr, &hli);
    ig_node_append(ctx, sroot, hdr);

    ig_node_t fscroll = IG_NODE_NULL;
    IG_MOUNT(ctx, sroot) {
        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .w = ig_pct(100.0f), .h = ig_rem(12.0f) }) {
            fscroll = ig_builder_parent(ctx);
        }
    }
    append_test_rows(ctx, fscroll, 56, false); /* 56 * 36 = 2016px inside 12rem viewport */
    CHECK(ig_wl_backend_render_win(be, wscr, true, NULL, NULL), "fixed-scroll: render succeeded");
    wl_display_roundtrip(be->dpy);
    float sw = 0.0f, sh = 0.0f; ig_win_size(ctx, wscr, &sw, &sh);
    float rem_px = ig_ctx_tokens(ctx)->rem_px;
    float expect_h = ceilf(24.0f + 32.0f + 6.0f + 12.0f * rem_px);
    CHECK(fabsf(sh - expect_h) <= 2.0f && sh < 400.0f,
          "fixed-scroll: fit_content_h with h=12rem IG_SCROLL + 2016px items sizes snugly to 12rem+chrome");

    /* (f) Preserved scroll_y (> 0), preserved focus on show_until_bp, and 0 spurious bp_sig / on_layout fires */
    ig_node_t focus_btn = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t fli = ig_layout_in_default();
    fli.width = ig_px(80.0f); fli.height = ig_px(28.0f); /* ig-lint-ok: deterministic focus target */
    fli.show_until_bp = IG_UNTIL_BP(IG_BP_MD);
    ig_node_set_layout(ctx, focus_btn, &fli);
    ig_a11y_set_role(ctx, focus_btn, IG_A11Y_ROLE_BUTTON);
    ig_a11y_set_states(ctx, focus_btn, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_append(ctx, hdr, focus_btn);

    CHECK(ig_wl_backend_render_win(be, wscr, false, NULL, NULL), "side-fx: settle render with focus target");
    CHECK(ig_scroll_by(ctx, fscroll, 0.0f, 140.0f), "side-fx: scrolled fscroll to y=140");
    ig_focus_set(ctx, focus_btn);

    fit_side_fx_t fx;
    memset(&fx, 0, sizeof(fx));
    fx.bp_sig   = ig_win_bp_signal(ctx, wscr);
    fx.size_sig = ig_win_size_signal(ctx, wscr);
    (void)ig_effect_create(ctx, fit_bp_eff, &fx);
    (void)ig_effect_create(ctx, fit_size_eff, &fx);
    ig_node_on_layout(ctx, hdr, fit_layout_obs, &fx);
    ig_node_mark_dirty(ctx, sroot, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
    CHECK(ig_wl_backend_render_win(be, wscr, false, NULL, NULL), "side-fx: baseline observer pass");

    fx.armed = true;
    for (int i = 0; i < 3; i++) {
        ig_node_mark_dirty(ctx, sroot, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
        (void)ig_wl_backend_render_win(be, wscr, false, NULL, NULL);
    }
    const ig_layout_out_t *slo = ig_node_get_rect_out(ctx, fscroll);
    float cur_sy = slo ? slo->scroll_y : -1.0f;
    CHECK(fabsf(cur_sy - 140.0f) < 0.5f, "side-fx: scroll_y=140 preserved across fit_content_h measurements");
    CHECK(fx.bp_fires == 0 && fx.size_fires == 0,
          "side-fx: 0 spurious bp_sig/size_sig fires during fit_content_h measurement");
    CHECK(fx.obs_fires == 0 && fx.max_obs_w < 500.0f,
          "side-fx: 0 spurious on_layout observer fires (never probed at 1920x1080)");
    CHECK(ig_node_eq(ig_focus_get(ctx), focus_btn),
          "side-fx: focus on show_until_bp node preserved across fit measurement");

    disconnect_mock_backend(&srv, ctx, be);
}

#include "test_v5_m3_wayland_extra.h"

int main(void) {
    test_vblank_pacing();
    test_smooth_scroll_wayland();
    test_multi_window_pacing();
    test_idle_resume_no_snap();
    test_content_fit_and_anti_oscillation();
    test_clamped_configure_and_popup_sync();
    test_divider_fixed_scroll_and_zero_side_effects();
    test_input_vblank_coalescing();
    test_high_refresh_360hz_monotonic_dt();
    test_dmabuf_main_device_capture();
    test_dmabuf_live_gpu_hotswap();
    test_vk_device_recreation_and_image_shadow_lifecycle();
    test_multi_window_sparse_hotswap();
    test_hotswap_fallback_and_null_device_cleanup();
    int p = atomic_load(&g_pass), f = atomic_load(&g_fail);
    printf("[test_v5_m3_wayland] %d passed, %d failed\n", p, f);
    return f == 0 ? 0 : 1;
}
