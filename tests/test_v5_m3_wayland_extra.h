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
        CHECK(be->dmabuf != NULL && be->dmabuf_fb != NULL,
              "dmabuf: feedback & manager proxies stay alive across session for mid-session GPU hot-swap");
        CHECK(bound == 1 && fb_req == 1 && d_dest == 0 && f_dest == 0,
              "dmabuf: server confirmed 1 bind, 1 persistent default feedback listener while alive");
    }
    if (ctx) ig_ctx_destroy(ctx);
    if (be) {
        ig_wl_backend_destroy(be);
        free(be);
    }
    if (ok) {
        for (int t = 0; t < 200; t += 2) {
            pthread_mutex_lock(&srv.mu);
            bool done = (srv.dmabuf_destroyed_count == 1 && srv.dmabuf_fb_destroyed_count == 1);
            pthread_mutex_unlock(&srv.mu);
            if (done) break;
            sleep_ms(2);
        }
        pthread_mutex_lock(&srv.mu);
        int d_dest = srv.dmabuf_destroyed_count;
        int f_dest = srv.dmabuf_fb_destroyed_count;
        pthread_mutex_unlock(&srv.mu);
        CHECK(d_dest == 1 && f_dest == 1,
              "dmabuf: shutdown cleanly destroyed both feedback and manager proxies (0 leaked proxies)");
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
    int64_t prev_fire_ns = hr360_now_ns();
    int min_dt_on_2ms_delta = 1000000;
    int two_ms_delta_count  = 0;
    int sub_ms_samples      = 0;
    int req_n = 2;
    for (int i = 0; i < 18; i++) {
        int64_t target_ns = prev_fire_ns + 2778000LL;
        hr360_sleep_until_ns(target_ns);
        int64_t fire_ns = hr360_now_ns();
        prev_fire_ns = fire_ns;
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

/* ==================== Test (j) & (k): Live Mid-Session GPU Hot-Swapping (Item 36) ==================== */

static const char k_hotswap_shader_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 1) uniform sampler2D u_image;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "void main() {\n"
    "    vec4 s = texture(u_image, v_uv);\n"
    "    out_color = vec4(clamp(s.r * 0.5 + 0.1, 0.0, 1.0), clamp(s.g * 0.5 + 0.4, 0.0, 1.0), 0.9, 1.0);\n"
    "}\n";

static void hs_fill_quadrant_rgba(uint8_t *buf, uint32_t w, uint32_t h, bool swapped_colors) {
    for (uint32_t y = 0u; y < h; y++) {
        for (uint32_t x = 0u; x < w; x++) {
            bool right = (x >= w / 2u);
            bool bot   = (y >= h / 2u);
            uint8_t r = 0u, g = 0u, b = 0u;
            if (!swapped_colors) {
                if (!right && !bot)      { r = 240u; g = 20u;  b = 20u;  } /* TL: red */
                else if (right && !bot)  { r = 20u;  g = 235u; b = 30u;  } /* TR: green */
                else if (!right && bot)  { r = 20u;  g = 40u;  b = 245u; } /* BL: blue */
                else                     { r = 245u; g = 225u; b = 20u;  } /* BR: yellow */
            } else {
                if (!right && !bot)      { r = 240u; g = 30u;  b = 230u; } /* TL: magenta */
                else if (right && !bot)  { r = 20u;  g = 230u; b = 240u; } /* TR: cyan */
                else if (!right && bot)  { r = 245u; g = 140u; b = 20u;  } /* BL: orange */
                else                     { r = 240u; g = 240u; b = 240u; } /* BR: white */
            }
            size_t o = ((size_t)y * (size_t)w + (size_t)x) * 4u;
            buf[o + 0u] = r; buf[o + 1u] = g; buf[o + 2u] = b; buf[o + 3u] = 255u;
        }
    }
}

static bool hs_rect_has_color(const uint8_t *px, uint32_t fw, uint32_t fh,
                              uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1,
                              int want_r, int want_g, int want_b, int tol) {
    if (!px || x1 > fw || y1 > fh || x0 >= x1 || y0 >= y1) return false;
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            size_t o = ((size_t)y * (size_t)fw + (size_t)x) * 4u;
            int dr = abs((int)px[o + 0u] - want_r);
            int dg = abs((int)px[o + 1u] - want_g);
            int db = abs((int)px[o + 2u] - want_b);
            if (dr <= tol && dg <= tol && db <= tol) return true;
        }
    }
    return false;
}

static uint32_t hs_count_non_bg(const uint8_t *px, uint32_t fw, uint32_t fh,
                                uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) {
    if (!px || x1 > fw || y1 > fh || x0 >= x1 || y0 >= y1) return 0u;
    uint8_t br = px[0], bg = px[1], bb = px[2];
    uint32_t diff = 0u;
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            size_t o = ((size_t)y * (size_t)fw + (size_t)x) * 4u;
            int d = abs((int)px[o + 0u] - (int)br) + abs((int)px[o + 1u] - (int)bg) +
                    abs((int)px[o + 2u] - (int)bb);
            if (d > 45) diff++;
        }
    }
    return diff;
}

static uint32_t hs_discover_host_drm_gpus(int64_t out_maj[8], int64_t out_min[8], char out_names[8][128]) {
    ig_vk_t probe;
    /* Pass synthetic non-APU (0:0) so ig_vk_narrow_igpu_icd keeps all host Vulkan ICDs visible */
    if (!ig_vk_init_device_drm(&probe, false, "hs-probe", false, true, 0, 0)) {
        return 0u;
    }
    uint32_t n = ig_vk_phys_device_count(&probe);
    uint32_t found = 0u;
    for (uint32_t i = 0u; i < n && found < 8u; i++) {
        bool hp = false, hr = false;
        int64_t pmaj = 0, pmin = 0, rmaj = 0, rmin = 0;
        if (!ig_vk_phys_device_drm_info(&probe, i, &hp, &pmaj, &pmin, &hr, &rmaj, &rmin)) continue;
        int64_t maj = hr ? rmaj : pmaj;
        int64_t min = hr ? rmin : pmin;
        bool dup = false;
        for (uint32_t j = 0u; j < found; j++) {
            if (out_maj[j] == maj && out_min[j] == min) { dup = true; break; }
        }
        if (dup) continue;
        out_maj[found] = maj;
        out_min[found] = min;
        out_names[found][0] = '\0';
        if (ig_vk_migrate_to_phys_index(&probe, i)) {
            snprintf(out_names[found], 128u, "%.127s", probe.gpu_name);
        }
        found++;
    }
    ig_vk_destroy(&probe);
    return found;
}

typedef struct {
    ig_image_t  img;
    ig_shader_t sh;
    ig_sig_i32_t state_sig;
    bool        shader_ok;
} hs_scene_t;

static hs_scene_t hs_mount_rich_scene_ex(ig_ctx_t *ctx, ig_win_t win, bool swapped_colors, const char *title) {
    hs_scene_t sc;
    memset(&sc, 0, sizeof(sc));
    sc.state_sig = ig_tsig_i32(ctx, swapped_colors ? 99 : 42);

    uint8_t img_rgba[32u * 32u * 4u];
    hs_fill_quadrant_rgba(img_rgba, 32u, 32u, swapped_colors);
    sc.img = ig_image_create_rgba8(ctx, img_rgba, 32u, 32u, IG_IMAGE_NEAREST);

    char sh_err[256] = "";
    const ig_backend_vtable_t *vt = ig_ctx_backend(ctx);
    uint32_t *spv_words = NULL;
    uint32_t spv_count = 0u;
    if (vt && vt->compile_glsl_spv &&
        vt->compile_glsl_spv(vt->ud, k_hotswap_shader_glsl, strlen(k_hotswap_shader_glsl),
                             &spv_words, &spv_count, sh_err, sizeof(sh_err)) &&
        spv_words && spv_count > 0u) {
        ig_shader_desc_t sd = {
            .name             = "hs_test_shader",
            .spirv_words      = spv_words,
            .spirv_word_count = spv_count,
        };
        sc.sh = ig_shader_register(ctx, &sd);
        free(spv_words);
    }
    sc.shader_ok = !ig_shader_is_null(sc.sh);

    ig_node_t root = ig_win_root(ctx, win);
    ig_layout_in_t rli = ig_layout_in_default();
    rli.dir = IG_DIR_COL; rli.pad = ig_pad_rem(0.5f); rli.gap_y = ig_rem(0.5f);
    ig_node_set_layout(ctx, root, &rli);

    IG_MOUNT(ctx, root) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_y = IG_ALIGN_CENTER }) {
            IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){ .size_rem = 1.25f, .fg_tok = IG_TOK_ACCENT });
            IG_TEXT(title ? title : "HotSwap GPU Parity",
                    &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                  .overflow = IG_TEXT_ELLIPSIS });
        }
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f) }) {
            IG_IMAGE(sc.img, &(ig_image_spec_t){
                .fit        = IG_IMAGE_FIT_FILL,
                .w          = ig_px(96.0f), /* ig-lint-ok: deterministic pixel-readback test */
                .h          = ig_px(96.0f), /* ig-lint-ok: deterministic pixel-readback test */
                .decorative = true,
            });
            if (sc.shader_ok) {
                IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                    .shader     = sc.sh,
                    .image      = sc.img,
                    .w          = ig_px(96.0f), /* ig-lint-ok: deterministic pixel-readback test */
                    .h          = ig_px(96.0f), /* ig-lint-ok: deterministic pixel-readback test */
                    .decorative = true,
                });
            }
        }
    }
    return sc;
}

static hs_scene_t hs_mount_rich_scene(ig_ctx_t *ctx, ig_win_t win) {
    return hs_mount_rich_scene_ex(ctx, win, false, "HotSwap GPU Parity");
}

static void hs_verify_frame_pixels(const uint8_t *rgba, uint32_t w, uint32_t h,
                                   bool expect_shader, bool swapped_img, const char *tag) {
    char msg[160];
    uint32_t hdr_px = hs_count_non_bg(rgba, w, h, 4u, 4u, w - 4u, 44u);
    snprintf(msg, sizeof(msg), "%s: header text & vector icon rendered non-empty pixels", tag);
    CHECK(hdr_px >= 60u, msg);

    if (!swapped_img) {
        bool has_r = hs_rect_has_color(rgba, w, h, 4u, 40u, 116u, 152u, 240, 20, 20, 35);
        bool has_g = hs_rect_has_color(rgba, w, h, 4u, 40u, 116u, 152u, 20, 235, 30, 35);
        bool has_b = hs_rect_has_color(rgba, w, h, 4u, 40u, 116u, 152u, 20, 40, 245, 35);
        bool has_y = hs_rect_has_color(rgba, w, h, 4u, 40u, 116u, 152u, 245, 225, 20, 35);
        snprintf(msg, sizeof(msg), "%s: IG_IMAGE preserved all 4 RGBA8 quadrants (R/G/B/Y)", tag);
        CHECK(has_r && has_g && has_b && has_y, msg);
    } else {
        bool has_m = hs_rect_has_color(rgba, w, h, 4u, 40u, 116u, 152u, 240, 30, 230, 35);
        bool has_c = hs_rect_has_color(rgba, w, h, 4u, 40u, 116u, 152u, 20, 230, 240, 35);
        snprintf(msg, sizeof(msg), "%s: updated IG_IMAGE preserved new magenta/cyan quadrants", tag);
        CHECK(has_m && has_c, msg);
    }

    if (expect_shader) {
        /* Custom shader outputs blue channel = 0.9 linear (~243 sRGB) in right-hand box [116..220] */
        uint32_t blue_hits = 0u;
        for (uint32_t y = 44u; y < 144u && y < h; y++) {
            for (uint32_t x = 112u; x < 224u && x < w; x++) {
                size_t o = ((size_t)y * (size_t)w + (size_t)x) * 4u;
                if (rgba[o + 2u] >= 220u && rgba[o + 1u] >= 140u) blue_hits++;
            }
        }
        snprintf(msg, sizeof(msg), "%s: IG_SHADER_CANVAS pipeline rendered expected blue-tinted output", tag);
        CHECK(blue_hits >= 500u, msg);
    }
}

typedef struct {
    mock_srv_t      *srv;
    ig_wl_backend_t *be;
    int              pipe_fds[2];
    uint32_t         target_maj;
    uint32_t         target_min;
    uint32_t         want_count;
    atomic_uint      observed_count;
} hs_loop_test_t;

static void hs_loop_on_fd(int fd, short revents, void *ud) {
    (void)revents;
    hs_loop_test_t *lt = (hs_loop_test_t *)ud;
    char cmd = 0;
    while (read(fd, &cmd, 1) == 1) {
        if (cmd == 'P') {
            atomic_store(&lt->observed_count, ig_wl_backend_gpu_hotswap_count(lt->be));
        } else if (cmd == 'Q') {
            lt->be->running = false;
        }
    }
}

static void *hs_loop_driver(void *arg) {
    hs_loop_test_t *lt = (hs_loop_test_t *)arg;
    sleep_ms(15);
    mock_srv_send_dmabuf_dev(lt->srv, lt->target_maj, lt->target_min);
    for (int t = 0; t < 1000; t += 10) {
        char p = 'P';
        ssize_t np = write(lt->pipe_fds[1], &p, 1);
        (void)np;
        if (atomic_load(&lt->observed_count) >= lt->want_count) break;
        sleep_ms(10);
    }
    char q = 'Q';
    ssize_t nw = write(lt->pipe_fds[1], &q, 1);
    (void)nw;
    return NULL;
}

static void test_dmabuf_live_gpu_hotswap(void) {
    int64_t g_maj[8], g_min[8];
    char g_names[8][128];
    uint32_t ngpus = hs_discover_host_drm_gpus(g_maj, g_min, g_names);
    uint32_t init_maj = ngpus >= 1u ? (uint32_t)g_maj[0] : 226u;
    uint32_t init_min = ngpus >= 1u ? (uint32_t)g_min[0] : 128u;

    mock_srv_t srv;
    if (!mock_srv_start_ex(&srv, 1920, 1080, true, init_maj, init_min)) {
        CHECK(false, "hotswap: mock Wayland server started");
        return;
    }
    ig_wl_backend_t *be = (ig_wl_backend_t *)calloc(1u, sizeof(ig_wl_backend_t));
    ig_ctx_t *ctx = ig_ctx_create();
    bool ok = be && ctx && ig_wl_backend_init(be, ctx, false, "test-gpu-hotswap");
    mock_srv_restore_env(&srv);
    CHECK(ok, "hotswap: connected to mock Wayland compositor with dmabuf v4");
    if (!ok) {
        if (ctx) ig_ctx_destroy(ctx);
        if (be) { ig_wl_backend_destroy(be); free(be); }
        mock_srv_stop(&srv);
        return;
    }
    be->vk_headless_fallback = true;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT,
        .width = 256u, .height = 176u, .namespace_name = "hs-test",
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    CHECK(!ig_win_is_null(win), "hotswap: layer-shell window created");

    hs_scene_t sc = hs_mount_rich_scene(ctx, win);
    CHECK(sc.img != IG_IMAGE_NULL, "hotswap: created RGBA8 image for shadow preservation test");

    const uint32_t W = 256u, H = 176u;
    uint8_t *rgba = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    CHECK(rgba != NULL, "hotswap: allocated pixel readback buffer");
    CHECK(ig_wl_backend_render_win(be, win, true, NULL, rgba), "hotswap: pre-swap render succeeded");
    hs_verify_frame_pixels(rgba, W, H, sc.shader_ok, false, "hotswap-pre");
    CHECK(ig_wl_backend_gpu_hotswap_count(be) == 0u, "hotswap: initial gpu_hotswap_count == 0");

    /* Case 1a: unchanged main_device -> idempotent 0-churn no-op */
    if (be->vk.has_drm_render || be->vk.has_drm_primary) {
        uint32_t cur_maj = (uint32_t)(be->vk.has_drm_render ? be->vk.drm_render_major : be->vk.drm_primary_major);
        uint32_t cur_min = (uint32_t)(be->vk.has_drm_render ? be->vk.drm_render_minor : be->vk.drm_primary_minor);
        mock_srv_send_dmabuf_dev(&srv, cur_maj, cur_min);
        sleep_ms(10);
        wl_display_roundtrip(be->dpy);
        CHECK(!be->has_pending_gpu_hotswap, "hotswap(1a): identical main_device does not latch pending swap");
        CHECK(ig_wl_backend_render_win(be, win, false, NULL, rgba), "hotswap(1a): render after same-dev ok");
        CHECK(ig_wl_backend_gpu_hotswap_count(be) == 0u, "hotswap(1a): unchanged main_device kept hotswap_count == 0");
    }

    /* Case 1b: bogus makedev(254, 99) -> safely ignored, rendering intact */
    mock_srv_send_dmabuf_dev(&srv, 254u, 99u);
    sleep_ms(10);
    wl_display_roundtrip(be->dpy);
    CHECK(!be->has_pending_gpu_hotswap, "hotswap(1b): bogus makedev(254,99) safely ignored");
    CHECK(ig_wl_backend_render_win(be, win, true, NULL, rgba), "hotswap(1b): rendering intact after bogus dev");
    CHECK(ig_wl_backend_gpu_hotswap_count(be) == 0u, "hotswap(1b): bogus dev kept hotswap_count == 0");
    hs_verify_frame_pixels(rgba, W, H, sc.shader_ok, false, "hotswap-after-bogus");

    /* Case 1c: multi-GPU host -> broadcast alternate GPU over zwp_linux_dmabuf_feedback_v1 + done */
    if (ngpus >= 2u) {
        int alt_idx = -1;
        for (uint32_t i = 0u; i < ngpus; i++) {
            if (!ig_vk_matches_drm_dev(&be->vk, g_maj[i], g_min[i])) {
                alt_idx = (int)i;
                break;
            }
        }
        if (alt_idx >= 0) {
            char before_gpu[256];
            snprintf(before_gpu, sizeof(before_gpu), "%s", be->vk.gpu_name);
            int64_t orig_maj = be->vk.has_drm_render ? be->vk.drm_render_major : be->vk.drm_primary_major;
            int64_t orig_min = be->vk.has_drm_render ? be->vk.drm_render_minor : be->vk.drm_primary_minor;

            mock_srv_send_dmabuf_dev(&srv, (uint32_t)g_maj[alt_idx], (uint32_t)g_min[alt_idx]);
            sleep_ms(10);
            wl_display_roundtrip(be->dpy);
            CHECK(be->has_pending_gpu_hotswap, "hotswap(1c): alternate host GPU latched pending hot-swap");
            CHECK(ig_wl_backend_render_win(be, win, false, NULL, rgba), "hotswap(1c): post-swap render succeeded");
            CHECK(ig_wl_backend_gpu_hotswap_count(be) == 1u, "hotswap(1c): gpu_hotswap_count == 1 after live swap");
            CHECK(ig_vk_matches_drm_dev(&be->vk, g_maj[alt_idx], g_min[alt_idx]),
                  "hotswap(1c): active VkPhysicalDevice switched to broadcast DRM GPU");
            CHECK(ig_get(ctx, sc.state_sig) == 42, "hotswap(1c): retained signal state preserved across GPU swap");
            hs_verify_frame_pixels(rgba, W, H, sc.shader_ok, false, "hotswap-post-gpuB");
            printf("  [hotswap live multi-GPU] %s -> %s (count=%u)\n",
                   before_gpu, be->vk.gpu_name, ig_wl_backend_gpu_hotswap_count(be));

            /* Swap BACK to original GPU on the now-live multi-GPU VkInstance (verifying round-trip!) */
            VkInstance inst_before_back = be->vk.instance;
            mock_srv_send_dmabuf_dev(&srv, (uint32_t)orig_maj, (uint32_t)orig_min);
            sleep_ms(10);
            wl_display_roundtrip(be->dpy);
            CHECK(be->has_pending_gpu_hotswap, "hotswap(1c-back): return to original GPU latched");
            CHECK(ig_wl_backend_render_win(be, win, false, NULL, rgba), "hotswap(1c-back): round-trip render ok");
            CHECK(ig_wl_backend_gpu_hotswap_count(be) == 2u, "hotswap(1c-back): gpu_hotswap_count == 2");
            CHECK(be->vk.instance == inst_before_back,
                  "hotswap(1c-back): round-trip swap kept VkInstance alive");
            CHECK(ig_vk_matches_drm_dev(&be->vk, orig_maj, orig_min),
                  "hotswap(1c-back): active VkPhysicalDevice returned to original GPU");
            hs_verify_frame_pixels(rgba, W, H, sc.shader_ok, false, "hotswap-post-gpuA-return");

            /* Also prove live async event-loop wakeup: poll() -> dmabuf_fb_done -> wl_pacing_step_and_render */
            hs_loop_test_t lt;
            memset(&lt, 0, sizeof(lt));
            lt.srv        = &srv;
            lt.be         = be;
            lt.target_maj = (uint32_t)g_maj[alt_idx];
            lt.target_min = (uint32_t)g_min[alt_idx];
            lt.want_count = 3u;
            if (pipe(lt.pipe_fds) == 0) {
                fcntl(lt.pipe_fds[0], F_SETFL, O_NONBLOCK);
                ig_wl_backend_add_fd(be, lt.pipe_fds[0], POLLIN, hs_loop_on_fd, &lt);
                pthread_t drv;
                pthread_create(&drv, NULL, hs_loop_driver, &lt);
                ig_wl_backend_run(be, win);
                pthread_join(drv, NULL);
                ig_wl_backend_remove_fd(be, lt.pipe_fds[0]);
                close(lt.pipe_fds[0]);
                close(lt.pipe_fds[1]);
                CHECK(ig_wl_backend_gpu_hotswap_count(be) == 3u,
                      "hotswap(1c-loop): ig_wl_backend_run poll() woke on dmabuf_feedback & migrated at frame boundary");
                CHECK(ig_vk_matches_drm_dev(&be->vk, g_maj[alt_idx], g_min[alt_idx]),
                      "hotswap(1c-loop): event-loop hot-swap switched active VkPhysicalDevice to GPU B");
                CHECK(ig_wl_backend_render_win(be, win, true, NULL, rgba),
                      "hotswap(1c-loop): post-event-loop pixel readback succeeded");
                hs_verify_frame_pixels(rgba, W, H, sc.shader_ok, false, "hotswap-post-loop");
            }
        }
    }

    free(rgba);
    disconnect_mock_backend(&srv, ctx, be);
}

static void test_vk_device_recreation_and_image_shadow_lifecycle(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    if (!connect_mock_backend(&srv, &ctx, &be, "test-vk-recreate")) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT,
        .width = 256u, .height = 176u, .namespace_name = "vk-recreate",
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    CHECK(!ig_win_is_null(win), "vk-recreate: layer window created");

    hs_scene_t sc = hs_mount_rich_scene(ctx, win);
    /* Also create a temporary second image and destroy it to verify 0 shadow-memory leaks */
    uint8_t tmp_px[16u * 16u * 4u];
    hs_fill_quadrant_rgba(tmp_px, 16u, 16u, false);
    ig_image_t tmp_img = ig_image_create_rgba8(ctx, tmp_px, 16u, 16u, IG_IMAGE_NEAREST);
    CHECK(tmp_img != IG_IMAGE_NULL, "vk-recreate: created temporary image");
    ig_image_destroy(ctx, tmp_img);

    const uint32_t W = 256u, H = 176u;
    uint8_t *rgba = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    CHECK(ig_wl_backend_render_win(be, win, true, NULL, rgba), "vk-recreate: pre-migration render ok");
    hs_verify_frame_pixels(rgba, W, H, sc.shader_ok, false, "vk-recreate-pre");

    /* Recreate VkDevice on phys_idx 0 (universal single- & multi-GPU test!) */
    VkInstance inst_before = be->vk.instance;
    CHECK(be->vk.atlas_inited && (!sc.shader_ok || be->vk.shader_cache_count >= 1u),
          "vk-recreate: pre-migration GPU atlas & custom shader pipeline populated");
    CHECK(ig_wl_backend_migrate_to_phys_device_index(be, 0u),
          "vk-recreate: ig_wl_backend_migrate_to_phys_device_index(0) succeeded");
    CHECK(be->vk.instance == inst_before && be->vk.device != VK_NULL_HANDLE &&
          !be->vk.atlas_inited && be->vk.shader_cache_count == 0u,
          "vk-recreate: VkInstance preserved while VkDevice, atlas & shader pipelines were cleanly reset");
    CHECK(ig_wl_backend_gpu_hotswap_count(be) == 1u, "vk-recreate: gpu_hotswap_count incremented to 1");

    CHECK(ig_wl_backend_render_win(be, win, false, NULL, rgba), "vk-recreate: post-migration render ok");
    CHECK(be->vk.atlas_inited && (!sc.shader_ok || be->vk.shader_cache_count >= 1u),
          "vk-recreate: post-migration render transparently re-uploaded glyph atlas & recompiled custom shader");
    hs_verify_frame_pixels(rgba, W, H, sc.shader_ok, false, "vk-recreate-post1");

    /* Update existing image (different dimensions 48x48 + new colors), then migrate a second time! */
    uint8_t upd_px[48u * 48u * 4u];
    hs_fill_quadrant_rgba(upd_px, 48u, 48u, true);
    CHECK(ig_image_update_rgba8(ctx, sc.img, upd_px, 48u, 48u),
          "vk-recreate: ig_image_update_rgba8 resized & updated CPU shadow copy");
    CHECK(ig_wl_backend_migrate_to_phys_device_index(be, 0u),
          "vk-recreate: second VkDevice recreation after image update succeeded");
    CHECK(ig_wl_backend_gpu_hotswap_count(be) == 2u, "vk-recreate: gpu_hotswap_count == 2");

    CHECK(ig_wl_backend_render_win(be, win, false, NULL, rgba), "vk-recreate: render after 2nd migration ok");
    hs_verify_frame_pixels(rgba, W, H, sc.shader_ok, true, "vk-recreate-post2");
    CHECK(ig_get(ctx, sc.state_sig) == 42, "vk-recreate: core signal state intact across 2 migrations");

    /* Out-of-range phys index must fail cleanly with 0 state corruption */
    CHECK(!ig_wl_backend_migrate_to_phys_device_index(be, 99u),
          "vk-recreate: out-of-range phys_idx returns false safely");
    CHECK(ig_wl_backend_gpu_hotswap_count(be) == 2u, "vk-recreate: failed migration did not increment count");

    free(rgba);
    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Test (l): Multi-Window Sparse-Slot Hot-Swap (ogre-shell Realistic) ==================== */

static void test_multi_window_sparse_hotswap(void) {
    int64_t g_maj[8], g_min[8];
    char g_names[8][128];
    uint32_t ngpus = hs_discover_host_drm_gpus(g_maj, g_min, g_names);
    uint32_t init_maj = ngpus >= 1u ? (uint32_t)g_maj[0] : 226u;
    uint32_t init_min = ngpus >= 1u ? (uint32_t)g_min[0] : 128u;

    mock_srv_t srv;
    if (!mock_srv_start_ex(&srv, 1920, 1080, true, init_maj, init_min)) {
        CHECK(false, "multi-hs: mock server started");
        return;
    }
    ig_wl_backend_t *be = (ig_wl_backend_t *)calloc(1u, sizeof(ig_wl_backend_t));
    ig_ctx_t *ctx = ig_ctx_create();
    bool ok = be && ctx && ig_wl_backend_init(be, ctx, false, "test-multi-hs");
    mock_srv_restore_env(&srv);
    CHECK(ok, "multi-hs: connected to mock Wayland compositor");
    if (!ok) {
        if (ctx) ig_ctx_destroy(ctx);
        if (be) { ig_wl_backend_destroy(be); free(be); }
        mock_srv_stop(&srv);
        return;
    }
    be->vk_headless_fallback = true;

    const uint32_t W = 256u, H = 176u;
    ig_wl_layer_desc_t d0 = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP, .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT,
        .width = W, .height = H, .namespace_name = "hs-bar0",
    };
    ig_wl_layer_desc_t dp = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_OVERLAY, .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 200u, .height = 120u, .namespace_name = "hs-popout",
    };
    ig_wl_layer_desc_t d1 = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP, .anchor = IG_WL_ANCHOR_BOTTOM | IG_WL_ANCHOR_LEFT,
        .width = W, .height = H, .namespace_name = "hs-bar1",
    };
    ig_win_t bar0 = ig_wl_layer_create(be, &d0);
    ig_win_t pop  = ig_wl_layer_create(be, &dp);
    ig_win_t bar1 = ig_wl_layer_create(be, &d1);
    CHECK(!ig_win_is_null(bar0) && !ig_win_is_null(pop) && !ig_win_is_null(bar1),
          "multi-hs: created 2 monitor bars + 1 transient popout across slots 0..2");

    hs_scene_t sc0 = hs_mount_rich_scene_ex(ctx, bar0, false, "Bar 0");
    hs_scene_t sc1 = hs_mount_rich_scene_ex(ctx, bar1, true,  "Bar 1");
    uint8_t *rgba0 = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    uint8_t *rgba1 = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);

    CHECK(ig_wl_backend_render_win(be, bar0, true, NULL, rgba0) &&
          ig_wl_backend_render_win(be, pop,  true, NULL, NULL) &&
          ig_wl_backend_render_win(be, bar1, true, NULL, rgba1),
          "multi-hs: initial render of all 3 windows succeeded");
    hs_verify_frame_pixels(rgba0, W, H, sc0.shader_ok, false, "multi-hs-bar0-pre");
    hs_verify_frame_pixels(rgba1, W, H, sc1.shader_ok, true,  "multi-hs-bar1-pre");

    /* Close middle slot (slot 1) -> sparse active slots [0]=active, [1]=inactive, [2]=active */
    ig_wl_win_destroy(be, pop);
    CHECK(be->wins[0].active && !be->wins[1].active && be->wins[2].active,
          "multi-hs: destroyed middle popout leaving sparse inactive slot 1");

    if (ngpus >= 2u) {
        int alt_idx = -1;
        for (uint32_t i = 0u; i < ngpus; i++) {
            if (!ig_vk_matches_drm_dev(&be->vk, g_maj[i], g_min[i])) { alt_idx = (int)i; break; }
        }
        if (alt_idx >= 0) {
            int64_t orig_maj = be->vk.has_drm_render ? be->vk.drm_render_major : be->vk.drm_primary_major;
            int64_t orig_min = be->vk.has_drm_render ? be->vk.drm_render_minor : be->vk.drm_primary_minor;

            /* 1. VkInstance-widening hot-swap across sparse multi-window table */
            mock_srv_send_dmabuf_dev(&srv, (uint32_t)g_maj[alt_idx], (uint32_t)g_min[alt_idx]);
            sleep_ms(10);
            wl_display_roundtrip(be->dpy);
            CHECK(ig_wl_backend_render_win(be, bar0, false, NULL, rgba0) &&
                  ig_wl_backend_render_win(be, bar1, false, NULL, rgba1),
                  "multi-hs: both surviving bars rendered cleanly after widening hot-swap");
            hs_verify_frame_pixels(rgba0, W, H, sc0.shader_ok, false, "multi-hs-bar0-gpuB");
            hs_verify_frame_pixels(rgba1, W, H, sc1.shader_ok, true,  "multi-hs-bar1-gpuB");

            /* 2. Same-VkInstance hot-swap back to original GPU across sparse multi-window table */
            VkInstance kept_inst = be->vk.instance;
            mock_srv_send_dmabuf_dev(&srv, (uint32_t)orig_maj, (uint32_t)orig_min);
            sleep_ms(10);
            wl_display_roundtrip(be->dpy);
            CHECK(ig_wl_backend_render_win(be, bar0, false, NULL, rgba0) &&
                  ig_wl_backend_render_win(be, bar1, false, NULL, rgba1),
                  "multi-hs: both surviving bars rendered cleanly after same-instance swap back");
            CHECK(be->vk.instance == kept_inst, "multi-hs: same-instance swap preserved VkInstance");
            hs_verify_frame_pixels(rgba0, W, H, sc0.shader_ok, false, "multi-hs-bar0-gpuA");
            hs_verify_frame_pixels(rgba1, W, H, sc1.shader_ok, true,  "multi-hs-bar1-gpuA");
        }
    }

    /* Universal single/multi-GPU sparse multi-window VkDevice recreation */
    CHECK(ig_wl_backend_migrate_to_phys_device_index(be, 0u),
          "multi-hs: universal phys-index recreation succeeded across sparse window slots");
    CHECK(ig_wl_backend_render_win(be, bar0, false, NULL, rgba0) &&
          ig_wl_backend_render_win(be, bar1, false, NULL, rgba1),
          "multi-hs: both bars re-rendered cleanly after phys-index recreation");
    hs_verify_frame_pixels(rgba0, W, H, sc0.shader_ok, false, "multi-hs-bar0-phys0");
    hs_verify_frame_pixels(rgba1, W, H, sc1.shader_ok, true,  "multi-hs-bar1-phys0");
    CHECK(ig_get(ctx, sc0.state_sig) == 42 && ig_get(ctx, sc1.state_sig) == 99,
          "multi-hs: independent per-window signal states intact");

    free(rgba0);
    free(rgba1);
    disconnect_mock_backend(&srv, ctx, be);
}

/* ==================== Test (m): Null-Device Shadow Cleanup (LSan), Null-Surface Guard & Widening Rollback ==================== */

static void test_hotswap_fallback_and_null_device_cleanup(void) {
    /* 1. ig_vk_destroy() MUST free cpu_rgba + v->images even when v->device == VK_NULL_HANDLE (0 LSan leaks) */
    ig_vk_t v_null;
    memset(&v_null, 0, sizeof(v_null));
    v_null.images = (ig_vk_image_t *)calloc(2u, sizeof(ig_vk_image_t));
    CHECK(v_null.images != NULL, "null-dev: allocated synthetic retained image table");
    if (v_null.images) {
        v_null.image_count = v_null.image_cap = 2u;
        for (uint32_t i = 0u; i < 2u; i++) {
            v_null.images[i].alive    = true;
            v_null.images[i].owned_fd = -1;
            v_null.images[i].cpu_rgba = (uint8_t *)malloc(64u * 64u * 4u);
            if (v_null.images[i].cpu_rgba) memset(v_null.images[i].cpu_rgba, 0xAB, 64u * 64u * 4u);
        }
        ig_vk_destroy(&v_null);
        CHECK(v_null.images == NULL && v_null.image_count == 0u,
              "null-dev: ig_vk_destroy freed retained cpu_rgba shadows & image table when device==NULL");
    }

    /* 2. ig_vk_surf_resize() rejects non-headless surface with VkSurfaceKHR == VK_NULL_HANDLE cleanly */
    ig_vk_t v_probe;
    if (ig_vk_init_device(&v_probe, false, "null-surf-guard")) {
        ig_vk_surf_t bad_surf;
        memset(&bad_surf, 0, sizeof(bad_surf));
        bad_surf.headless = false;
        bad_surf.surface  = VK_NULL_HANDLE;
        CHECK(!ig_vk_surf_resize(&v_probe, &bad_surf, 128u, 128u),
              "null-surf: ig_vk_surf_resize safely returns false when VkSurfaceKHR==NULL");
        /* Non-DRM char device (1:3 /dev/null) & bogus (254:99) never trigger VkInstance widening */
        CHECK(!ig_vk_drm_needs_instance_recreate(&v_probe, 1, 3) &&
              !ig_vk_drm_needs_instance_recreate(&v_probe, 254, 99),
              "prefilter: non-DRM and nonexistent char devices never trigger VkInstance widening");
        ig_vk_destroy(&v_probe);
    }

    /* 3. Widening rollback survival: force target GPU invisible on widened VkInstance via VK_LOADER_DRIVERS_SELECT */
    int64_t g_maj[8], g_min[8];
    char g_names[8][128];
    uint32_t ngpus = hs_discover_host_drm_gpus(g_maj, g_min, g_names);
    if (ngpus >= 2u) {
        int apu_idx = -1, alt_idx = -1;
        for (uint32_t i = 0u; i < ngpus; i++) {
            if (strstr(g_names[i], "Radeon") || strstr(g_names[i], "Intel") || strstr(g_names[i], "AMD")) {
                if (apu_idx < 0) apu_idx = (int)i;
            }
        }
        if (apu_idx >= 0) {
            for (uint32_t i = 0u; i < ngpus; i++) {
                if ((int)i != apu_idx) { alt_idx = (int)i; break; }
            }
        }
        if (apu_idx >= 0 && alt_idx >= 0) {
            const char *old_sel = getenv("VK_LOADER_DRIVERS_SELECT");
            char saved_sel[128] = "";
            if (old_sel) snprintf(saved_sel, sizeof(saved_sel), "%.127s", old_sel);
            setenv("VK_LOADER_DRIVERS_SELECT", "radeon*,intel*", 1);

            mock_srv_t srv;
            if (mock_srv_start_ex(&srv, 1920, 1080, true, (uint32_t)g_maj[apu_idx], (uint32_t)g_min[apu_idx])) {
                ig_wl_backend_t *be = (ig_wl_backend_t *)calloc(1u, sizeof(ig_wl_backend_t));
                ig_ctx_t *ctx = ig_ctx_create();
                bool ok = be && ctx && ig_wl_backend_init(be, ctx, false, "test-hs-rollback");
                mock_srv_restore_env(&srv);
                if (ok) {
                    be->vk_headless_fallback = true;
                    ig_wl_layer_desc_t ld = {
                        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
                        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT,
                        .width = 256u, .height = 176u, .namespace_name = "hs-rollback",
                    };
                    ig_win_t win = ig_wl_layer_create(be, &ld);
                    hs_scene_t sc = hs_mount_rich_scene_ex(ctx, win, false, "Rollback Survival");
                    uint8_t *rgba = (uint8_t *)calloc(256u * 176u * 4u, 1u);
                    CHECK(ig_wl_backend_render_win(be, win, true, NULL, rgba),
                          "rollback: pre-migration render on APU ok");

                    /* Widens VkInstance, fails to find masked dGPU, must roll back cleanly onto APU! */
                    uint64_t alt_dev = (uint64_t)makedev((unsigned int)g_maj[alt_idx], (unsigned int)g_min[alt_idx]);
                    bool mig_ok = ig_wl_backend_migrate_to_drm_dev(be, alt_dev);
                    CHECK(!mig_ok, "rollback: missing target GPU on widened VkInstance returns false");
                    CHECK(be->vk.device != VK_NULL_HANDLE,
                          "rollback: v->device survived failure and was NOT left VK_NULL_HANDLE");
                    CHECK(ig_vk_matches_drm_dev(&be->vk, g_maj[apu_idx], g_min[apu_idx]),
                          "rollback: cleanly restored previous working APU DRM GPU");
                    CHECK(ig_wl_backend_gpu_hotswap_count(be) == 0u,
                          "rollback: failed target switch did not falsely increment hotswap_count");
                    CHECK(ig_wl_backend_render_win(be, win, true, NULL, rgba),
                          "rollback: post-rollback rendering & pixel readback succeeded");
                    hs_verify_frame_pixels(rgba, 256u, 176u, sc.shader_ok, false, "rollback-post");
                    free(rgba);
                }
                if (ctx) ig_ctx_destroy(ctx);
                if (be) { ig_wl_backend_destroy(be); free(be); }
                mock_srv_stop(&srv);
            }

            if (saved_sel[0]) setenv("VK_LOADER_DRIVERS_SELECT", saved_sel, 1);
            else              unsetenv("VK_LOADER_DRIVERS_SELECT");
        }
    }
}

#endif /* IGNI_TEST_V5_M3_WAYLAND_EXTRA_H */
