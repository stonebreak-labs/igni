#ifndef IGNI_TEST_V5_M3_WAYLAND_EXTRA_H
#define IGNI_TEST_V5_M3_WAYLAND_EXTRA_H

/* ==================== Test (g): linux-dmabuf-v1 v4 main_device & Zero Proxy Leaks ==================== */

static void test_dmabuf_main_device_capture(void) {
    mock_srv_t srv;
    if (!mock_srv_start_ex(&srv, 1920, 1080, true, 226u, 128u)) {
        CHECK(false, "dmabuf: mock server started");
        return;
    }
    ig_wl_backend_t *be = (ig_wl_backend_t *)calloc(1u, sizeof(ig_wl_backend_t));
    ig_ctx_t *ctx = ig_ctx_create();
    bool ok = be && ctx && ig_wl_backend_init(be, ctx, false, "test-dmabuf-dev");
    mock_srv_restore_env(&srv);
    CHECK(ok, "dmabuf: backend connected to mock Wayland server with zwp_linux_dmabuf_v1 v4");
    if (ok) {
        wl_display_roundtrip(be->dpy);
        pthread_mutex_lock(&srv.mu);
        int bound  = srv.dmabuf_bound_count;
        int fb_req = srv.dmabuf_fb_req_count;
        int d_dest = srv.dmabuf_destroyed_count;
        int f_dest = srv.dmabuf_fb_destroyed_count;
        pthread_mutex_unlock(&srv.mu);
        CHECK(be->has_dmabuf_main_dev && be->dmabuf_dev_major == 226 && be->dmabuf_dev_minor == 128,
              "dmabuf: captured zwp_linux_dmabuf_feedback_v1.main_device (226:128)");
        CHECK(be->dmabuf == NULL && be->dmabuf_fb == NULL,
              "dmabuf: temporary client proxies cleared immediately after init roundtrips");
        CHECK(bound == 1 && fb_req == 1 && d_dest == 1 && f_dest == 1,
              "dmabuf: server confirmed 1 bind, 1 get_default_feedback, and 0 leaked proxies");
    }
    if (ctx) ig_ctx_destroy(ctx);
    if (be) {
        ig_wl_backend_destroy(be);
        free(be);
    }
    mock_srv_stop(&srv);
}

/* ==================== Test (h): Input-Driven Vblank Coalescing (want_continuous==false) ==================== */

typedef struct {
    mock_srv_t      *srv;
    ig_wl_backend_t *be;
    ig_ctx_t        *ctx;
    ig_node_t        label_node;
    int              pipe_fds[2];
    atomic_int       dirty_updates;
} input_coal_test_t;

static void input_coal_on_extra_fd(int fd, short revents, void *ud) {
    (void)revents;
    input_coal_test_t *ic = (input_coal_test_t *)ud;
    char cmd = 0;
    while (read(fd, &cmd, 1) == 1) {
        if (cmd == 'D') {
            int n = atomic_fetch_add(&ic->dirty_updates, 1) + 1;
            char buf[32];
            snprintf(buf, sizeof(buf), "Hover %d", n);
            ig_node_set_text(ic->ctx, ic->label_node, buf);
            ig_node_mark_dirty(ic->ctx, ic->label_node, IG_DIRTY_PAINT);
        } else if (cmd == 'Q') {
            ic->be->running = false;
        }
    }
}

static void *input_coal_driver_thread(void *arg) {
    input_coal_test_t *ic = (input_coal_test_t *)arg;
    mock_srv_t *s = ic->srv;

    for (int t = 0; t < 500; t += 2) {
        pthread_mutex_lock(&s->mu); int cc = s->commit_count; pthread_mutex_unlock(&s->mu);
        if (cc >= 2) break;
        sleep_ms(2);
    }
    sleep_ms(15);
    pthread_mutex_lock(&s->mu);
    int req_init = s->frame_req_count;
    pthread_mutex_unlock(&s->mu);
    CHECK(req_init == 0, "input-coal: idle first_frame does not arm spurious wl_surface.frame");

    /* 1st dirty input event -> renders immediately and arms wl_surface.frame #1 */
    char d = 'D'; ssize_t nw = write(ic->pipe_fds[1], &d, 1); (void)nw;
    CHECK(wait_for_frame_req(s, 1, 1000), "input-coal: dirty input present armed wl_surface.frame #1");
    pthread_mutex_lock(&s->mu);
    int com_after_1 = s->commit_count;
    int req_after_1 = s->frame_req_count;
    pthread_mutex_unlock(&s->mu);

    /* Burst 15 rapid input events mid-vblank (simulating 1000Hz pointer drag) */
    for (int i = 0; i < 15; i++) {
        nw = write(ic->pipe_fds[1], &d, 1); (void)nw;
        sleep_ms(1);
    }
    for (int t = 0; t < 500 && atomic_load(&ic->dirty_updates) < 16; t += 2) sleep_ms(2);
    sleep_ms(10);
    pthread_mutex_lock(&s->mu);
    int com_mid = s->commit_count - com_after_1;
    int req_mid = s->frame_req_count - req_after_1;
    pthread_mutex_unlock(&s->mu);
    CHECK(atomic_load(&ic->dirty_updates) == 16, "input-coal: all 15 mid-vblank inputs applied to UI state");
    CHECK(com_mid == 0 && req_mid == 0,
          "input-coal: 0 mid-vblank Vulkan commits & 0 extra frame_cb during 15-event burst");

    /* Next vblank fires -> flushes strictly 1 coalesced commit and arms frame_cb #2 */
    mock_srv_send(s, 'F', 100u);
    CHECK(wait_for_frame_req(s, req_after_1 + 1, 1000),
          "input-coal: vblank flushed coalesced dirty frame and armed frame_cb #2");
    pthread_mutex_lock(&s->mu);
    int com_vblank = s->commit_count - com_after_1;
    pthread_mutex_unlock(&s->mu);
    CHECK(com_vblank == 1, "input-coal: 15 mid-vblank inputs coalesced into strictly 1 commit");

    /* Clean vblank with no further input -> 0 commits, 0 new frame_cb, sleeps at 0% idle CPU */
    pthread_mutex_lock(&s->mu);
    int com_pre_clean = s->commit_count;
    int req_pre_clean = s->frame_req_count;
    pthread_mutex_unlock(&s->mu);
    mock_srv_send(s, 'F', 103u);
    sleep_ms(35);
    pthread_mutex_lock(&s->mu);
    int com_idle = s->commit_count;
    int req_idle = s->frame_req_count;
    bool has_cb  = mock_srv_has_pending_cb_locked(s);
    pthread_mutex_unlock(&s->mu);
    CHECK(com_idle == com_pre_clean && req_idle == req_pre_clean && !has_cb,
          "input-coal: clean vblank returns to 0 commits & 0 armed callbacks (timeout_ms==-1 idle)");

    char q = 'Q'; nw = write(ic->pipe_fds[1], &q, 1); (void)nw;
    return NULL;
}

static void test_input_vblank_coalescing(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    if (!connect_mock_backend(&srv, &ctx, &be, "test-input-coal")) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 260u, .height = 100u, .namespace_name = "coal-test",
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    input_coal_test_t ic;
    memset(&ic, 0, sizeof(ic));
    ic.srv = &srv; ic.be = be; ic.ctx = ctx;
    CHECK(pipe(ic.pipe_fds) == 0, "input-coal: pipe created");
    fcntl(ic.pipe_fds[0], F_SETFL, O_NONBLOCK);
    ic.label_node = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, ic.label_node, "Idle");
    ig_node_append(ctx, ig_win_root(ctx, win), ic.label_node);
    ig_wl_backend_add_fd(be, ic.pipe_fds[0], POLLIN, input_coal_on_extra_fd, &ic);

    pthread_t drv;
    pthread_create(&drv, NULL, input_coal_driver_thread, &ic);
    ig_wl_backend_run(be, win);
    pthread_join(drv, NULL);

    close(ic.pipe_fds[0]); close(ic.pipe_fds[1]);
    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Test (i): 360 Hz Sub-Microsecond Monotonic dt_sec ==================== */

static int64_t hr360_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

static void hr360_sleep_until_ns(int64_t target_ns) {
    int64_t now = hr360_now_ns();
    if (target_ns <= now) return;
    int64_t diff = target_ns - now;
    struct timespec ts = { .tv_sec = (time_t)(diff / 1000000000LL), .tv_nsec = (long)(diff % 1000000000LL) };
    nanosleep(&ts, NULL);
}

static void *hr360_driver_thread(void *arg) {
    pacing_test_t *pt = (pacing_test_t *)arg;
    mock_srv_t *s = pt->srv;

    CHECK(wait_for_frame_req(s, 1, 1000), "hr360: initial frame requested wl_surface.frame #1");
    int64_t base_ns = hr360_now_ns();
    uint32_t prev_cb_ms = (uint32_t)(base_ns / 1000000LL);
    if (prev_cb_ms == 0u) prev_cb_ms = 1u;
    mock_srv_send(s, 'F', prev_cb_ms);
    CHECK(wait_for_frame_req(s, 2, 1000), "hr360: baseline vblank requested wl_surface.frame #2");

    /* Establish steady 360 Hz (2.778 ms) real-clock vblank cadence with integer-ms truncated cb_ms */
    base_ns = hr360_now_ns();
    int min_dt_on_2ms_delta = 1000000;
    int two_ms_delta_count  = 0;
    int sub_ms_samples      = 0;
    int req_n = 2;
    for (int i = 0; i < 18; i++) {
        int64_t target_ns = base_ns + (int64_t)(i + 1) * 2778000LL;
        hr360_sleep_until_ns(target_ns);
        int64_t fire_ns = hr360_now_ns();
        uint32_t cb_ms = (uint32_t)(fire_ns / 1000000LL);
        if (cb_ms <= prev_cb_ms) cb_ms = prev_cb_ms + 1u;
        uint32_t delta_ms = cb_ms - prev_cb_ms;
        prev_cb_ms = cb_ms;
        mock_srv_send(s, 'F', cb_ms);
        if (!wait_for_frame_req(s, req_n + 1, 1000)) break;
        req_n++;
        int dt_us = atomic_load(&pt->last_dt_us);
        if ((dt_us % 1000) != 0) sub_ms_samples++;
        if (delta_ms == 2u && i >= 1) {
            two_ms_delta_count++;
            if (dt_us < min_dt_on_2ms_delta) min_dt_on_2ms_delta = dt_us;
        }
    }
    CHECK(sub_ms_samples >= 10 && (two_ms_delta_count == 0 || min_dt_on_2ms_delta > 2300),
          "hr360: 2.778ms (360Hz) vblanks use sub-us monotonic dt_sec (no 2000us integer quantization)");

    char q = 'Q'; ssize_t nq = write(pt->pipe_fds[1], &q, 1); (void)nq;
    return NULL;
}

static void test_high_refresh_360hz_monotonic_dt(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    if (!connect_mock_backend(&srv, &ctx, &be, "test-hr360")) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 240u, .height = 100u, .namespace_name = "hr360-test",
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    pacing_test_t pt;
    memset(&pt, 0, sizeof(pt));
    pt.srv = &srv; pt.be = be; pt.ctx = ctx;
    CHECK(pipe(pt.pipe_fds) == 0, "hr360: pipe created");
    fcntl(pt.pipe_fds[0], F_SETFL, O_NONBLOCK);
    pt.anim_sig   = ig_tsig_bool(ctx, true);
    pt.label_node = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, pt.label_node, "360Hz");
    ig_node_append(ctx, ig_win_root(ctx, win), pt.label_node);
    (void)ig_on_frame(ctx, pt.anim_sig.sig, pacing_on_frame, &pt);
    ig_wl_backend_add_fd(be, pt.pipe_fds[0], POLLIN, pacing_on_extra_fd, &pt);

    pthread_t drv;
    pthread_create(&drv, NULL, hr360_driver_thread, &pt);
    ig_wl_backend_run(be, win);
    pthread_join(drv, NULL);

    close(pt.pipe_fds[0]); close(pt.pipe_fds[1]);
    disconnect_mock_backend(&srv, ctx, be);
}

#endif /* IGNI_TEST_V5_M3_WAYLAND_EXTRA_H */
