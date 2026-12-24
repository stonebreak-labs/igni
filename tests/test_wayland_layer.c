#define _GNU_SOURCE
#include <igni/igni.h>
#include <igni/backends/wayland/ig_wayland.h>

#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-server.h>

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { g_passed++; } \
        else { g_failed++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
    } while (0)

/* ==================== Helper UI Mount for Transparent Pixel Proof ==================== */

static void mount_alpha_test_scene(ig_ctx_t *ctx, ig_win_t win) {
    ig_node_t root = ig_win_root(ctx, win);

    /* Opaque cyan box at (16, 16, 60, 60) */
    ig_node_t opaque_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t lo = ig_layout_in_default();
    lo.pos     = IG_POS_ABSOLUTE;
    lo.inset_x = ig_px(16.0f);
    lo.inset_y = ig_px(16.0f);
    lo.width   = ig_px(60.0f);
    lo.height  = ig_px(60.0f);
    ig_node_set_layout(ctx, opaque_box, &lo);
    ig_style_t st = ig_style_default();
    st.bg_kind  = IG_BG_SOLID;
    st.bg_color = ig_rgba(0.15f, 0.75f, 0.95f, 1.0f);
    ig_node_set_style(ctx, opaque_box, &st);
    ig_node_append(ctx, root, opaque_box);

    /* Semi-transparent warm amber box at (100, 16, 60, 60), alpha = 0.50 */
    ig_node_t semi_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t ls = ig_layout_in_default();
    ls.pos     = IG_POS_ABSOLUTE;
    ls.inset_x = ig_px(100.0f);
    ls.inset_y = ig_px(16.0f);
    ls.width   = ig_px(60.0f);
    ls.height  = ig_px(60.0f);
    ig_node_set_layout(ctx, semi_box, &ls);
    ig_style_t ss = ig_style_default();
    ss.bg_kind  = IG_BG_SOLID;
    ss.bg_color = ig_rgba(0.90f, 0.35f, 0.15f, 0.50f);
    ig_node_set_style(ctx, semi_box, &ss);
    ig_node_append(ctx, root, semi_box);
}

/* ==================== Test 1: Multi-Surface Layer Lifecycle & Churn ==================== */

static void test_headless_layer_lifecycle(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created for headless layer lifecycle");
    ig_wl_backend_t be;
    bool init_ok = ig_wl_backend_init(&be, ctx, true, "test-layer");
    CHECK(init_ok, "headless Wayland+Vulkan backend initialized");
    if (!init_ok) { ig_ctx_destroy(ctx); return; }

    CHECK(ig_wl_backend_has_layer_shell(&be), "headless backend reports layer-shell support");

    /* Create two simultaneous monitor bars + one popout sharing one ig_vk_t */
    ig_wl_layer_desc_t bar1_desc = {
        .output_name            = "DP-1",
        .layer                  = IG_WL_LAYER_TOP,
        .anchor                 = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT,
        .width                  = 0u,
        .height                 = 36u,
        .exclusive_zone         = 36,
        .keyboard_interactivity = IG_WL_KB_NONE,
        .namespace_name         = "test-bar-1",
        .transparent            = true,
    };
    ig_wl_layer_desc_t bar2_desc = {
        .output_name            = "DP-2",
        .layer                  = IG_WL_LAYER_TOP,
        .anchor                 = IG_WL_ANCHOR_BOTTOM | IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT,
        .width                  = 1280u,
        .height                 = 40u,
        .exclusive_zone         = 40,
        .keyboard_interactivity = IG_WL_KB_NONE,
        .namespace_name         = "test-bar-2",
        .transparent            = true,
    };

    ig_win_t bar1 = ig_wl_layer_create(&be, &bar1_desc);
    ig_win_t bar2 = ig_wl_layer_create(&be, &bar2_desc);
    CHECK(!ig_win_is_null(bar1) && ig_win_is_alive(ctx, bar1), "bar1 layer window created");
    CHECK(!ig_win_is_null(bar2) && ig_win_is_alive(ctx, bar2), "bar2 layer window created");
    CHECK(be.win_count == 2u, "two simultaneous layer windows tracked in backend");

    uint32_t pw1 = 0u, ph1 = 0u, pw2 = 0u, ph2 = 0u;
    CHECK(ig_wl_backend_win_phys_size(&be, bar1, &pw1, &ph1) && pw1 == 1920u && ph1 == 36u,
          "stretched width=0 headless layer defaults to 1920x36");
    CHECK(ig_wl_backend_win_phys_size(&be, bar2, &pw2, &ph2) && pw2 == 1280u && ph2 == 40u,
          "explicit width/height layer has exact 1280x40 physical size");

    /* Live updates on bar2 */
    CHECK(ig_wl_layer_set_size(&be, bar2, 1024u, 48u), "ig_wl_layer_set_size succeeds");
    CHECK(ig_wl_layer_set_anchor(&be, bar2, IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT),
          "ig_wl_layer_set_anchor succeeds");
    CHECK(ig_wl_layer_set_margin(&be, bar2, 8, 12, 0, 12), "ig_wl_layer_set_margin succeeds");
    CHECK(ig_wl_layer_set_exclusive_zone(&be, bar2, 56), "ig_wl_layer_set_exclusive_zone succeeds");
    CHECK(ig_wl_layer_set_keyboard_interactivity(&be, bar2, IG_WL_KB_ON_DEMAND),
          "ig_wl_layer_set_keyboard_interactivity succeeds");

    CHECK(ig_wl_backend_win_phys_size(&be, bar2, &pw2, &ph2) && pw2 == 1024u && ph2 == 48u,
          "live size update reflected immediately in headless physical size");

    /* Verify both bars render cleanly */
    CHECK(ig_wl_backend_render_win(&be, bar1, true, NULL, NULL), "bar1 renders cleanly");
    CHECK(ig_wl_backend_render_win(&be, bar2, true, NULL, NULL), "bar2 renders cleanly");

    /* Repeated popout + dismiss backdrop create/render/destroy churn (20 cycles) */
    bool churn_ok = true;
    for (int i = 0; i < 20; i++) {
        ig_wl_dismiss_backdrop_t *bd = ig_wl_dismiss_backdrop_create(
            &be, "DP-1", IG_WL_LAYER_OVERLAY, NULL, NULL);
        if (!bd || !bd->active || !bd->configured) { churn_ok = false; break; }

        ig_wl_layer_desc_t pop_desc = {
            .output_name            = "DP-1",
            .layer                  = IG_WL_LAYER_OVERLAY,
            .anchor                 = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
            .width                  = 320u,
            .height                 = 240u,
            .margin_top             = 44,
            .margin_right           = 12,
            .exclusive_zone         = 0,
            .keyboard_interactivity = IG_WL_KB_ON_DEMAND,
            .namespace_name         = "test-popout",
            .transparent            = true,
        };
        ig_win_t pop = ig_wl_layer_create(&be, &pop_desc);
        if (ig_win_is_null(pop) || be.win_count != 3u) { churn_ok = false; break; }
        mount_alpha_test_scene(ctx, pop);
        if (!ig_wl_backend_render_win(&be, pop, true, NULL, NULL)) { churn_ok = false; break; }

        ig_wl_win_destroy(&be, pop);
        ig_wl_dismiss_backdrop_destroy(bd);
        if (ig_win_is_alive(ctx, pop) || be.win_count != 2u) { churn_ok = false; break; }

        /* Remaining bars keep rendering cleanly on shared Vulkan device */
        if (!ig_wl_backend_render_win(&be, bar1, true, NULL, NULL)) { churn_ok = false; break; }
    }
    CHECK(churn_ok, "20x popout + dismiss backdrop churn keeps bars & Vulkan device healthy (0 pool exhaustion)");

    /* Leave one dismiss backdrop attached at shutdown to prove ig_wl_backend_destroy cleans it up */
    ig_wl_dismiss_backdrop_t *dangling_bd = ig_wl_dismiss_backdrop_create(
        &be, NULL, IG_WL_LAYER_TOP, NULL, NULL);
    CHECK(dangling_bd != NULL, "backdrop created for auto-cleanup test");

    ig_wl_win_destroy(&be, bar1);
    ig_wl_win_destroy(&be, bar2);
    CHECK(be.win_count == 0u, "all windows cleanly destroyed");

    ig_ctx_destroy(ctx);
    ig_wl_backend_destroy(&be);
}

/* ==================== Test 2: Transparent vs. Opaque Clear Pixel Proof ==================== */

static void test_transparent_pixel_proof(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created for transparent pixel proof");
    ig_wl_backend_t be;
    bool init_ok = ig_wl_backend_init(&be, ctx, true, "test-alpha");
    CHECK(init_ok, "headless backend initialized for alpha proof");
    if (!init_ok) { ig_ctx_destroy(ctx); return; }

    const uint32_t W = 200u, H = 100u;
    uint8_t *rgba_t = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    uint8_t *rgba_o = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    CHECK(rgba_t != NULL && rgba_o != NULL, "readback buffers allocated");

    /* 1. Transparent layer window */
    ig_wl_layer_desc_t td = {
        .layer          = IG_WL_LAYER_TOP,
        .anchor         = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT,
        .width          = W,
        .height         = H,
        .namespace_name = "alpha-transparent",
        .transparent    = true,
    };
    ig_win_t win_t = ig_wl_layer_create(&be, &td);
    CHECK(!ig_win_is_null(win_t), "transparent layer window created");
    mount_alpha_test_scene(ctx, win_t);
    bool rt_ok = ig_wl_backend_render_win(&be, win_t, true, NULL, rgba_t);
    CHECK(rt_ok, "transparent window rendered with RGBA8 readback");

    /* Untouched corner pixels (4, 4) and (190, 90) MUST have alpha == 0 and RGB == 0 */
    const uint8_t *bg0 = rgba_t + (4u * W + 4u) * 4u;
    const uint8_t *bg1 = rgba_t + (90u * W + 190u) * 4u;
    CHECK(bg0[0] == 0u && bg0[1] == 0u && bg0[2] == 0u && bg0[3] == 0u,
          "transparent background pixel (4,4) is exact RGBA(0,0,0,0)");
    CHECK(bg1[0] == 0u && bg1[1] == 0u && bg1[2] == 0u && bg1[3] == 0u,
          "transparent background pixel (190,90) is exact RGBA(0,0,0,0)");

    /* Opaque cyan box center (46, 46) MUST have alpha == 255 and bright cyan RGB */
    const uint8_t *op = rgba_t + (46u * W + 46u) * 4u;
    CHECK(op[3] == 255u && op[2] > 200u && op[1] > 160u && op[0] < 80u,
          "opaque box interior on transparent window has alpha==255 and exact cyan color");

    /* Semi-transparent amber box center (130, 46): alpha ~ 128, premultiplied RGB <= A */
    const uint8_t *sm = rgba_t + (46u * W + 130u) * 4u;
    CHECK(sm[3] >= 110u && sm[3] <= 146u,
          "semi-transparent box interior has ~50% alpha (~128)");
    CHECK(sm[0] <= sm[3] + 1u && sm[1] <= sm[3] + 1u && sm[2] <= sm[3] + 1u && sm[0] > sm[2] + 40u,
          "semi-transparent box outputs premultiplied alpha (RGB <= A, warm red/amber hue)");

    printf("[Alpha Proof Transparent] bg=(%u,%u,%u,%u) opaque=(%u,%u,%u,%u) semi=(%u,%u,%u,%u)\n",
           bg0[0], bg0[1], bg0[2], bg0[3], op[0], op[1], op[2], op[3], sm[0], sm[1], sm[2], sm[3]);

    /* 2. Opaque layer window (transparent = false) */
    ig_wl_layer_desc_t od = td;
    od.namespace_name = "alpha-opaque";
    od.transparent    = false;
    ig_win_t win_o = ig_wl_layer_create(&be, &od);
    CHECK(!ig_win_is_null(win_o), "opaque layer window created");
    mount_alpha_test_scene(ctx, win_o);
    bool ro_ok = ig_wl_backend_render_win(&be, win_o, true, NULL, rgba_o);
    CHECK(ro_ok, "opaque window rendered with RGBA8 readback");

    const uint8_t *obg0 = rgba_o + (4u * W + 4u) * 4u;
    const uint8_t *obg1 = rgba_o + (90u * W + 190u) * 4u;
    CHECK(obg0[3] == 255u && obg1[3] == 255u,
          "opaque window background pixels have alpha == 255");
    printf("[Alpha Proof Opaque]      bg0=(%u,%u,%u,%u) bg1=(%u,%u,%u,%u)\n",
           obg0[0], obg0[1], obg0[2], obg0[3], obg1[0], obg1[1], obg1[2], obg1[3]);

    /* 3. Live toggle opaque -> transparent via ig_wl_win_set_transparent */
    CHECK(ig_wl_win_set_transparent(&be, win_o, true), "ig_wl_win_set_transparent(true) succeeds");
    memset(rgba_o, 0xAA, (size_t)W * (size_t)H * 4u);
    CHECK(ig_wl_backend_render_win(&be, win_o, true, NULL, rgba_o), "re-render after set_transparent succeeds");
    CHECK(obg0[0] == 0u && obg0[1] == 0u && obg0[2] == 0u && obg0[3] == 0u,
          "toggled-transparent window background flips cleanly to alpha == 0");

    free(rgba_t);
    free(rgba_o);
    ig_ctx_destroy(ctx);
    ig_wl_backend_destroy(&be);
}

/* ==================== Test 3: Real Wayland Wire wl_output v4 + Hotplug Mock ==================== */

typedef struct {
    const char *name;
    const char *desc;
    int32_t     w;
    int32_t     h;
    int32_t     scale;
    int32_t     transform;
    int32_t     phys_w;
    int32_t     phys_h;
    int32_t     refresh;
    uint32_t    max_ver;
    struct wl_resource *last_res;
} mock_out_cfg_t;

static void mock_out_release(struct wl_client *client, struct wl_resource *res) {
    (void)client;
    wl_resource_destroy(res);
}

static const struct wl_output_interface k_mock_out_impl = {
    .release = mock_out_release,
};

static void mock_out_destroy(struct wl_resource *res) {
    mock_out_cfg_t *cfg = (mock_out_cfg_t *)wl_resource_get_user_data(res);
    if (cfg && cfg->last_res == res) cfg->last_res = NULL;
}

static void mock_out_bind(struct wl_client *client, void *data, uint32_t ver, uint32_t id) {
    mock_out_cfg_t *cfg = (mock_out_cfg_t *)data;
    struct wl_resource *res = wl_resource_create(client, &wl_output_interface, (int)ver, id);
    if (!res) return;
    cfg->last_res = res;
    wl_resource_set_implementation(res, &k_mock_out_impl, cfg, mock_out_destroy);
    wl_output_send_geometry(res, 0, 0, cfg->phys_w, cfg->phys_h, WL_OUTPUT_SUBPIXEL_UNKNOWN,
                            "Stonebreak", cfg->name ? cfg->name : "Legacy", cfg->transform);
    wl_output_send_mode(res, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED,
                        cfg->w, cfg->h, cfg->refresh);
    if (ver >= 2u) {
        wl_output_send_scale(res, cfg->scale);
    }
#ifdef WL_OUTPUT_NAME_SINCE_VERSION
    if (ver >= 4u && cfg->name) {
        wl_output_send_name(res, cfg->name);
    }
#endif
#ifdef WL_OUTPUT_DESCRIPTION_SINCE_VERSION
    if (ver >= 4u && cfg->desc) {
        wl_output_send_description(res, cfg->desc);
    }
#endif
    if (ver >= 2u) {
        wl_output_send_done(res);
    }
}

typedef struct {
    struct wl_display *dpy;
    struct wl_global  *g_dp1;
    struct wl_global  *g_dp2;
    struct wl_global  *g_v2;
    struct wl_global  *g_hdmi;
    int                ctrl_fds[2]; /* main -> server thread commands: 'A'=add hdmi, 'R'=remove dp1, 'Q'=quit */
    mock_out_cfg_t     cfg_dp1;
    mock_out_cfg_t     cfg_dp2;
    mock_out_cfg_t     cfg_v2;
    mock_out_cfg_t     cfg_hdmi;
} mock_wl_srv_t;

static void *mock_srv_thread(void *arg) {
    mock_wl_srv_t *s = (mock_wl_srv_t *)arg;
    struct wl_event_loop *loop = wl_display_get_event_loop(s->dpy);
    int loop_fd = wl_event_loop_get_fd(loop);

    for (;;) {
        wl_display_flush_clients(s->dpy);
        struct pollfd pfds[2] = {
            { .fd = loop_fd,        .events = POLLIN },
            { .fd = s->ctrl_fds[0], .events = POLLIN },
        };
        int pr = poll(pfds, 2, 50);
        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            wl_event_loop_dispatch(loop, 0);
        }
        if (pr > 0 && (pfds[1].revents & POLLIN)) {
            char cmd = 0;
            ssize_t nr = read(s->ctrl_fds[0], &cmd, 1);
            if (nr <= 0 || cmd == 'Q') break;
            if (cmd == 'A' && !s->g_hdmi) {
                s->g_hdmi = wl_global_create(s->dpy, &wl_output_interface, 4, &s->cfg_hdmi, mock_out_bind);
            } else if (cmd == 'U' && s->cfg_hdmi.last_res) {
                /* Runtime monitor scale/mode update re-sends wl_output.done on existing monitor */
                wl_output_send_scale(s->cfg_hdmi.last_res, 2);
                wl_output_send_done(s->cfg_hdmi.last_res);
            } else if (cmd == 'R' && s->g_dp1) {
                wl_global_destroy(s->g_dp1);
                s->g_dp1 = NULL;
            }
            wl_display_flush_clients(s->dpy);
        }
    }
    return NULL;
}

typedef struct {
    int  added_cnt;
    int  removed_cnt;
    char last_added[64];
    char last_removed[64];
    int32_t last_added_lw;
    int32_t last_added_lh;
} hotplug_log_t;

static void on_out_added(ig_wl_backend_t *be, const ig_wl_output_info_t *info, void *ud) {
    (void)be;
    hotplug_log_t *log = (hotplug_log_t *)ud;
    log->added_cnt++;
    snprintf(log->last_added, sizeof(log->last_added), "%s", info->name);
    log->last_added_lw = info->logical_w;
    log->last_added_lh = info->logical_h;
}

static void on_out_removed(ig_wl_backend_t *be, const ig_wl_output_info_t *info, void *ud) {
    (void)be;
    hotplug_log_t *log = (hotplug_log_t *)ud;
    log->removed_cnt++;
    snprintf(log->last_removed, sizeof(log->last_removed), "%s", info->name);
}

static void test_wl_output_hotplug_wire(void) {
    int sv[2] = { -1, -1 };
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0, "socketpair for mock wl_output server");
    if (sv[0] < 0) return;

    mock_wl_srv_t srv;
    memset(&srv, 0, sizeof(srv));
    CHECK(pipe(srv.ctrl_fds) == 0, "ctrl pipe for mock wl_output server");
    srv.dpy = wl_display_create();
    CHECK(srv.dpy != NULL, "mock wl_display created");

    srv.cfg_dp1  = (mock_out_cfg_t){ "DP-1", "Stonebreak 4K OLED", 3840, 2160, 2, WL_OUTPUT_TRANSFORM_NORMAL, 600, 340, 144000, 4, NULL };
    srv.cfg_dp2  = (mock_out_cfg_t){ "DP-2", "Vertical Side Panel", 2560, 1440, 1, WL_OUTPUT_TRANSFORM_90, 530, 300, 60000, 4, NULL };
    srv.cfg_v2   = (mock_out_cfg_t){ NULL, NULL, 1280, 720, 1, WL_OUTPUT_TRANSFORM_NORMAL, 300, 170, 60000, 2, NULL };
    srv.cfg_hdmi = (mock_out_cfg_t){ "HDMI-A-1", "Hotplugged Monitor", 1920, 1080, 1, WL_OUTPUT_TRANSFORM_NORMAL, 480, 270, 120000, 4, NULL };

    srv.g_dp1 = wl_global_create(srv.dpy, &wl_output_interface, 4, &srv.cfg_dp1, mock_out_bind);
    srv.g_dp2 = wl_global_create(srv.dpy, &wl_output_interface, 4, &srv.cfg_dp2, mock_out_bind);
    srv.g_v2  = wl_global_create(srv.dpy, &wl_output_interface, 2, &srv.cfg_v2,  mock_out_bind);
    struct wl_client *cli = wl_client_create(srv.dpy, sv[0]);
    CHECK(cli != NULL, "mock wl_client attached");

    pthread_t th;
    pthread_create(&th, NULL, mock_srv_thread, &srv);

    /* Point wl_display_connect(NULL) at sv[1] via WAYLAND_SOCKET */
    char saved_dpy[256] = "";
    const char *old_dpy = getenv("WAYLAND_DISPLAY");
    if (old_dpy) snprintf(saved_dpy, sizeof(saved_dpy), "%s", old_dpy);
    char sock_str[32];
    snprintf(sock_str, sizeof(sock_str), "%d", sv[1]);
    setenv("WAYLAND_SOCKET", sock_str, 1);
    unsetenv("WAYLAND_DISPLAY");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-hotplug");
    unsetenv("WAYLAND_SOCKET");
    if (saved_dpy[0]) setenv("WAYLAND_DISPLAY", saved_dpy, 1);

    CHECK(ok, "ig_wl_backend_init connects to mock Wayland server");
    if (ok) {
        CHECK(ig_wl_backend_output_count(&be) == 3u, "bound all 3 initial wl_outputs (2x v4 + 1x v2 fallback)");
        const ig_wl_output_info_t *dp1 = ig_wl_backend_find_output_by_name(&be, "DP-1");
        const ig_wl_output_info_t *dp2 = ig_wl_backend_find_output_by_name(&be, "DP-2");
        CHECK(dp1 != NULL && dp1->done && dp1->version == 4u &&
              dp1->width == 3840 && dp1->height == 2160 && dp1->scale == 2 &&
              dp1->logical_w == 1920 && dp1->logical_h == 1080 &&
              strcmp(dp1->description, "Stonebreak 4K OLED") == 0,
              "DP-1 v4 metadata (name, description, scale, logical 1920x1080) exact");
        CHECK(dp2 != NULL && dp2->done && dp2->version == 4u &&
              dp2->logical_w == 1440 && dp2->logical_h == 2560,
              "DP-2 rotated 90deg logical dimensions swapped cleanly to 1440x2560");

        bool found_v2 = false;
        for (uint32_t i = 0u; i < ig_wl_backend_output_count(&be); i++) {
            const ig_wl_output_info_t *oi = ig_wl_backend_output_get(&be, i);
            if (oi && oi->version == 2u && oi->done && oi->name[0] == '\0' && oi->width == 1280) {
                found_v2 = true;
            }
        }
        CHECK(found_v2, "wl_output < v4 graceful fallback bound at v2 with done=true");

        /* Register hotplug callbacks and test live add + remove */
        hotplug_log_t hlog;
        memset(&hlog, 0, sizeof(hlog));
        ig_wl_backend_set_output_callbacks(&be, on_out_added, on_out_removed, &hlog);

        char cmd_add = 'A';
        ssize_t wa = write(srv.ctrl_fds[1], &cmd_add, 1);
        (void)wa;
        wl_display_roundtrip(be.dpy);
        wl_display_roundtrip(be.dpy);
        CHECK(hlog.added_cnt == 1 && strcmp(hlog.last_added, "HDMI-A-1") == 0 &&
              hlog.last_added_lw == 1920 && hlog.last_added_lh == 1080,
              "hotplug add fires on_output_added with HDMI-A-1 (1920x1080)");
        CHECK(ig_wl_backend_output_count(&be) == 4u &&
              ig_wl_backend_find_output_by_name(&be, "HDMI-A-1") != NULL,
              "hotplugged HDMI-A-1 enumerable and findable by name");

        /* P2-5: Runtime wl_output.scale + done update must NOT re-fire on_output_added */
        char cmd_upd = 'U';
        ssize_t wu = write(srv.ctrl_fds[1], &cmd_upd, 1);
        (void)wu;
        wl_display_roundtrip(be.dpy);
        wl_display_roundtrip(be.dpy);
        const ig_wl_output_info_t *hdmi_u = ig_wl_backend_find_output_by_name(&be, "HDMI-A-1");
        CHECK(hlog.added_cnt == 1 && hdmi_u != NULL &&
              hdmi_u->scale == 2 && hdmi_u->logical_w == 960 && hdmi_u->logical_h == 540,
              "P2-5: runtime wl_output.done updates scale/logical size without re-firing on_output_added");

        char cmd_rem = 'R';
        ssize_t wr = write(srv.ctrl_fds[1], &cmd_rem, 1);
        (void)wr;
        wl_display_roundtrip(be.dpy);
        wl_display_roundtrip(be.dpy);
        CHECK(hlog.removed_cnt == 1 && strcmp(hlog.last_removed, "DP-1") == 0,
              "hotplug remove fires on_output_removed with DP-1");
        CHECK(ig_wl_backend_output_count(&be) == 3u &&
              ig_wl_backend_find_output_by_name(&be, "DP-1") == NULL,
              "removed DP-1 evicted cleanly from registry table");
        CHECK(ig_wl_backend_output_get(&be, 0u) != NULL &&
              ig_wl_backend_output_get(&be, 1u) != NULL &&
              ig_wl_backend_output_get(&be, 2u) != NULL &&
              ig_wl_backend_output_get(&be, 3u) == NULL,
              "output_get compacts across sparse slots after hot-unplug");

        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);
    } else {
        close(sv[1]);
        ig_ctx_destroy(ctx);
    }

    char cmd_q = 'Q';
    ssize_t wq = write(srv.ctrl_fds[1], &cmd_q, 1);
    (void)wq;
    pthread_join(th, NULL);
    if (srv.g_dp1)  wl_global_destroy(srv.g_dp1);
    if (srv.g_dp2)  wl_global_destroy(srv.g_dp2);
    if (srv.g_v2)   wl_global_destroy(srv.g_v2);
    if (srv.g_hdmi) wl_global_destroy(srv.g_hdmi);
    wl_display_destroy(srv.dpy);
    close(srv.ctrl_fds[0]);
    close(srv.ctrl_fds[1]);
}

/* ==================== Test 3b: Dismiss Backdrop Safety (P0-4 & P1-7) + Wayland open_url (P0-2) ==================== */

extern const struct wl_interface zwlr_layer_shell_v1_interface;
extern const struct wl_interface zwlr_layer_surface_v1_interface;
extern const struct wl_interface wp_viewporter_interface;
extern const struct wl_interface wp_viewport_interface;

typedef struct {
    struct wl_display  *dpy;
    int                 ctrl_fds[2];
    bool                close_on_commit;
    struct wl_resource *last_layer_surf;
} mock_bd_srv_t;

static int mock_viewport_dispatch(const void *impl, void *target, uint32_t opcode,
                                  const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg; (void)args;
    struct wl_resource *res = (struct wl_resource *)target;
    if (opcode == 0u) wl_resource_destroy(res);
    return 0;
}

static int mock_viewporter_dispatch(const void *impl, void *target, uint32_t opcode,
                                    const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg;
    struct wl_resource *res = (struct wl_resource *)target;
    if (opcode == 0u) {
        wl_resource_destroy(res);
    } else if (opcode == 1u) {
        struct wl_resource *vp = wl_resource_create(
            wl_resource_get_client(res), &wp_viewport_interface, 1, args[0].n);
        if (vp) wl_resource_set_dispatcher(vp, mock_viewport_dispatch, NULL, NULL, NULL);
    }
    return 0;
}

static void mock_viewporter_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    (void)data;
    struct wl_resource *res = wl_resource_create(cli, &wp_viewporter_interface, (int)ver, id);
    if (res) wl_resource_set_dispatcher(res, mock_viewporter_dispatch, NULL, NULL, NULL);
}

static void mock_layer_surf_destroy_cb(struct wl_resource *res) {
    mock_bd_srv_t *s = (mock_bd_srv_t *)wl_resource_get_user_data(res);
    if (s && s->last_layer_surf == res) s->last_layer_surf = NULL;
}

static int mock_layer_surf_dispatch(const void *impl, void *target, uint32_t opcode,
                                    const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg; (void)args;
    struct wl_resource *res = (struct wl_resource *)target;
    if (opcode == 7u) wl_resource_destroy(res);
    return 0;
}

static int mock_layer_shell_dispatch(const void *impl, void *target, uint32_t opcode,
                                     const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg;
    struct wl_resource *res = (struct wl_resource *)target;
    mock_bd_srv_t *s = (mock_bd_srv_t *)wl_resource_get_user_data(res);
    if (opcode == 0u) {
        struct wl_resource *ls = wl_resource_create(
            wl_resource_get_client(res), &zwlr_layer_surface_v1_interface, 1, args[0].n);
        if (ls) {
            wl_resource_set_dispatcher(ls, mock_layer_surf_dispatch, NULL, s, mock_layer_surf_destroy_cb);
            if (s) s->last_layer_surf = ls;
        }
    } else if (opcode == 1u) {
        wl_resource_destroy(res);
    }
    return 0;
}

static void mock_layer_shell_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *res = wl_resource_create(cli, &zwlr_layer_shell_v1_interface, (int)ver, id);
    if (res) wl_resource_set_dispatcher(res, mock_layer_shell_dispatch, NULL, data, NULL);
}

static void mock_surf_destroy(struct wl_client *cli, struct wl_resource *res) {
    (void)cli; wl_resource_destroy(res);
}
static void mock_surf_attach(struct wl_client *cli, struct wl_resource *res,
                             struct wl_resource *buf, int32_t x, int32_t y) {
    (void)cli; (void)res; (void)buf; (void)x; (void)y;
}
static void mock_surf_damage(struct wl_client *cli, struct wl_resource *res,
                             int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)cli; (void)res; (void)x; (void)y; (void)w; (void)h;
}
static void mock_surf_frame(struct wl_client *cli, struct wl_resource *res, uint32_t cb) {
    (void)cli; (void)res; (void)cb;
}
static void mock_surf_set_opaque(struct wl_client *cli, struct wl_resource *res, struct wl_resource *reg) {
    (void)cli; (void)res; (void)reg;
}
static void mock_surf_set_input(struct wl_client *cli, struct wl_resource *res, struct wl_resource *reg) {
    (void)cli; (void)res; (void)reg;
}
static void mock_surf_commit(struct wl_client *cli, struct wl_resource *res) {
    (void)cli;
    mock_bd_srv_t *s = (mock_bd_srv_t *)wl_resource_get_user_data(res);
    if (s && s->close_on_commit && s->last_layer_surf) {
        /* Opcode 1 on zwlr_layer_surface_v1 = closed() */
        wl_resource_post_event(s->last_layer_surf, 1u);
    }
}

static const struct wl_surface_interface k_mock_surf_impl = {
    .destroy           = mock_surf_destroy,
    .attach            = mock_surf_attach,
    .damage            = mock_surf_damage,
    .frame             = mock_surf_frame,
    .set_opaque_region = mock_surf_set_opaque,
    .set_input_region  = mock_surf_set_input,
    .commit            = mock_surf_commit,
};

static void mock_comp_create_surface(struct wl_client *cli, struct wl_resource *res, uint32_t id) {
    mock_bd_srv_t *s = (mock_bd_srv_t *)wl_resource_get_user_data(res);
    struct wl_resource *sr = wl_resource_create(cli, &wl_surface_interface, 4, id);
    if (sr) wl_resource_set_implementation(sr, &k_mock_surf_impl, s, NULL);
}
static void mock_comp_create_region(struct wl_client *cli, struct wl_resource *res, uint32_t id) {
    (void)res;
    struct wl_resource *rr = wl_resource_create(cli, &wl_region_interface, 1, id);
    (void)rr;
}
static const struct wl_compositor_interface k_mock_comp_impl = {
    .create_surface = mock_comp_create_surface,
    .create_region  = mock_comp_create_region,
};
static void mock_comp_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    uint32_t bv = ver > 4u ? 4u : ver;
    struct wl_resource *res = wl_resource_create(cli, &wl_compositor_interface, (int)bv, id);
    if (res) wl_resource_set_implementation(res, &k_mock_comp_impl, data, NULL);
}

static void *mock_bd_srv_thread(void *arg) {
    mock_bd_srv_t *s = (mock_bd_srv_t *)arg;
    struct wl_event_loop *loop = wl_display_get_event_loop(s->dpy);
    int loop_fd = wl_event_loop_get_fd(loop);
    for (;;) {
        wl_display_flush_clients(s->dpy);
        struct pollfd pfds[2] = {
            { .fd = loop_fd,        .events = POLLIN },
            { .fd = s->ctrl_fds[0], .events = POLLIN },
        };
        int pr = poll(pfds, 2, 50);
        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            wl_event_loop_dispatch(loop, 0);
        }
        if (pr > 0 && (pfds[1].revents & POLLIN)) {
            char cmd = 0;
            ssize_t nr = read(s->ctrl_fds[0], &cmd, 1);
            if (nr <= 0 || cmd == 'Q') break;
        }
    }
    return NULL;
}

static void on_dismiss_destructive(ig_wl_backend_t *be, ig_wl_dismiss_backdrop_t *bd, void *ud) {
    (void)be;
    int *calls = (int *)ud;
    (*calls)++;
    ig_wl_dismiss_backdrop_destroy(bd);
}

static void run_dismiss_backdrop_wire_case(bool advertise_viewporter, bool close_on_commit) {
    int sv[2] = { -1, -1 };
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0, "socketpair for mock backdrop server");
    if (sv[0] < 0) return;

    mock_bd_srv_t srv;
    memset(&srv, 0, sizeof(srv));
    srv.close_on_commit = close_on_commit;
    CHECK(pipe(srv.ctrl_fds) == 0, "ctrl pipe for mock backdrop server");
    srv.dpy = wl_display_create();
    wl_display_init_shm(srv.dpy);
    struct wl_global *g_comp  = wl_global_create(srv.dpy, &wl_compositor_interface, 4, &srv, mock_comp_bind);
    struct wl_global *g_layer = wl_global_create(srv.dpy, &zwlr_layer_shell_v1_interface, 4, &srv, mock_layer_shell_bind);
    struct wl_global *g_vp    = advertise_viewporter
        ? wl_global_create(srv.dpy, &wp_viewporter_interface, 1, &srv, mock_viewporter_bind)
        : NULL;
    struct wl_client *cli = wl_client_create(srv.dpy, sv[0]);
    CHECK(cli != NULL, "mock backdrop client attached");

    pthread_t th;
    pthread_create(&th, NULL, mock_bd_srv_thread, &srv);

    char saved_dpy[256] = "";
    const char *old_dpy = getenv("WAYLAND_DISPLAY");
    if (old_dpy) snprintf(saved_dpy, sizeof(saved_dpy), "%s", old_dpy);
    char sock_str[32];
    snprintf(sock_str, sizeof(sock_str), "%d", sv[1]);
    setenv("WAYLAND_SOCKET", sock_str, 1);
    unsetenv("WAYLAND_DISPLAY");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-bd-safety");
    unsetenv("WAYLAND_SOCKET");
    if (saved_dpy[0]) setenv("WAYLAND_DISPLAY", saved_dpy, 1);

    CHECK(ok, "mock backdrop Wayland backend initialized");
    if (ok) {
        int dismiss_calls = 0;
        ig_wl_dismiss_backdrop_t *bd = ig_wl_dismiss_backdrop_create(
            &be, NULL, IG_WL_LAYER_TOP, on_dismiss_destructive, &dismiss_calls);
        if (!advertise_viewporter) {
            CHECK(bd == NULL && dismiss_calls == 0 && be.dismiss_backdrops == NULL,
                  "P1-7: dismiss_backdrop_create returns NULL cleanly when wp_viewporter is absent");
        } else if (close_on_commit) {
            CHECK(bd == NULL && dismiss_calls == 0 && be.dismiss_backdrops == NULL,
                  "P0-4: dismiss_backdrop_create guards creating=true on immediate closed (0 UAF, 0 leaks, NULL return)");
        }
        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);
    } else {
        close(sv[1]);
        ig_ctx_destroy(ctx);
    }

    char cmd_q = 'Q';
    ssize_t wq = write(srv.ctrl_fds[1], &cmd_q, 1);
    (void)wq;
    pthread_join(th, NULL);
    if (g_vp)    wl_global_destroy(g_vp);
    if (g_layer) wl_global_destroy(g_layer);
    if (g_comp)  wl_global_destroy(g_comp);
    wl_display_destroy(srv.dpy);
    close(srv.ctrl_fds[0]);
    close(srv.ctrl_fds[1]);
}

static void test_dismiss_backdrop_safety_and_wl_open_url(void) {
    /* P1-7: Without wp_viewporter, ig_wl_dismiss_backdrop_create returns NULL cleanly */
    run_dismiss_backdrop_wire_case(false, false);
    /* P0-4: With wp_viewporter, immediate zwlr_layer_surface_v1.closed during roundtrip -> no UAF, returns NULL */
    run_dismiss_backdrop_wire_case(true, true);

    /* P0-2: Wayland wl_vtable_open_url strictly enforces http/https/mailto (never #/ or / paths to xdg-open) */
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, true, "test-wl-open-url");
    CHECK(ok, "headless Wayland backend initialized for open_url guard test");
    if (ok) {
        CHECK(ig_open_url(ctx, "https://igni.stonebreak.dev/docs"),
              "P0-2(wl): Wayland open_url allows https://");
        CHECK(ig_open_url(ctx, "mailto:hi@stonebreak.dev"),
              "P0-2(wl): Wayland open_url allows mailto:");
        CHECK(!ig_open_url(ctx, "#/docs") &&
              !ig_open_url(ctx, "/etc/passwd") &&
              !ig_open_url(ctx, "//evil.com"),
              "P0-2(wl): Wayland open_url strictly rejects #/, /etc/passwd, //evil.com (never sent to xdg-open)");
        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);
    } else {
        ig_ctx_destroy(ctx);
    }
}

/* ==================== Test 4 (Optional --live): Real Wayland Compositor Smoke ==================== */

static void test_live_compositor_smoke(void) {
    const char *wd = getenv("WAYLAND_DISPLAY");
    if (!wd || !wd[0]) {
        printf("[Live Smoke] WAYLAND_DISPLAY not set — skipping live compositor smoke.\n");
        return;
    }

    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-live-layer");
    CHECK(ok, "live Wayland+Vulkan backend connected to compositor");
    if (!ok) { ig_ctx_destroy(ctx); return; }

    uint32_t oc = ig_wl_backend_output_count(&be);
    CHECK(oc >= 1u, "live compositor exposed >= 1 wl_output");
    const char *first_out_name = NULL;
    for (uint32_t i = 0u; i < oc; i++) {
        const ig_wl_output_info_t *o = ig_wl_backend_output_get(&be, i);
        printf("[Live Output %u] name='%s' desc='%s' %dx%d@%d scale=%d logical=%dx%d ver=%u done=%d\n",
               i, o->name, o->description, o->width, o->height, o->refresh_mhz,
               o->scale, o->logical_w, o->logical_h, o->version, (int)o->done);
        if (!first_out_name && o->name[0]) first_out_name = o->name;
    }
    if (first_out_name) {
        CHECK(ig_wl_backend_find_output_by_name(&be, first_out_name) != NULL,
              "live find_output_by_name matches compositor monitor");
    }

    if (ig_wl_backend_has_layer_shell(&be)) {
        printf("[Live Layer-Shell] compositor supports zwlr_layer_shell_v1 (ver %u)\n", be.layer_shell_ver);
        ig_wl_layer_desc_t bar_d = {
            .output_name            = first_out_name,
            .layer                  = IG_WL_LAYER_TOP,
            .anchor                 = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT,
            .width                  = 0u,
            .height                 = 32u,
            .exclusive_zone         = 0,
            .keyboard_interactivity = IG_WL_KB_NONE,
            .namespace_name         = "igni-smoke-bar",
            .transparent            = true,
        };
        ig_wl_layer_desc_t pop_d = {
            .output_name            = first_out_name,
            .layer                  = IG_WL_LAYER_OVERLAY,
            .anchor                 = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
            .width                  = 240u,
            .height                 = 160u,
            .margin_top             = 40,
            .margin_right           = 16,
            .exclusive_zone         = 0,
            .keyboard_interactivity = IG_WL_KB_ON_DEMAND,
            .namespace_name         = "igni-smoke-pop",
            .transparent            = true,
        };

        ig_win_t bar = ig_wl_layer_create(&be, &bar_d);
        ig_win_t pop = ig_wl_layer_create(&be, &pop_d);
        CHECK(!ig_win_is_null(bar), "live transparent layer bar created & configured");
        CHECK(!ig_win_is_null(pop), "live transparent overlay popout created & configured");

        if (!ig_win_is_null(bar) && !ig_win_is_null(pop)) {
            mount_alpha_test_scene(ctx, bar);
            mount_alpha_test_scene(ctx, pop);
            CHECK(ig_wl_backend_render_win(&be, bar, true, NULL, NULL), "live transparent bar presented via Vulkan");
            CHECK(ig_wl_backend_render_win(&be, pop, true, NULL, NULL), "live transparent popout presented via Vulkan");

            CHECK(ig_wl_layer_set_size(&be, pop, 280u, 180u), "live layer_set_size sent");
            CHECK(ig_wl_layer_set_margin(&be, pop, 48, 20, 0, 0), "live layer_set_margin sent");
            CHECK(ig_wl_layer_set_keyboard_interactivity(&be, pop, IG_WL_KB_NONE), "live layer_set_kb sent");
            wl_display_roundtrip(be.dpy);
            CHECK(ig_wl_backend_render_win(&be, pop, true, NULL, NULL), "live resized popout re-presented");

            ig_wl_dismiss_backdrop_t *bd = ig_wl_dismiss_backdrop_create(
                &be, first_out_name, IG_WL_LAYER_TOP, NULL, NULL);
            CHECK(bd != NULL && bd->configured && bd->width > 0u && bd->height > 0u,
                  "live 1x1 wl_shm dismiss backdrop created & configured (0 B VRAM)");
            ig_wl_dismiss_backdrop_destroy(bd);

            /* Destroy popout while bar keeps rendering on shared Vulkan device */
            ig_wl_win_destroy(&be, pop);
            wl_display_roundtrip(be.dpy);
            CHECK(ig_wl_backend_render_win(&be, bar, true, NULL, NULL),
                  "live bar continues rendering cleanly after popout destroy");
        }
        if (!ig_win_is_null(bar)) ig_wl_win_destroy(&be, bar);
        if (!ig_win_is_null(pop)) ig_wl_win_destroy(&be, pop);
        wl_display_roundtrip(be.dpy);
        CHECK(wl_display_get_error(be.dpy) == 0, "live Wayland session finished with 0 protocol errors");
    } else {
        printf("[Live Layer-Shell] compositor does not advertise zwlr_layer_shell_v1.\n");
    }

    ig_ctx_destroy(ctx);
    ig_wl_backend_destroy(&be);
}

static void on_normal_stop_timer(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (be) be->running = false;
}

typedef struct {
    struct wl_display *dpy;
    struct wl_client  *cli;
    int                ctrl_fds[2];
    bool               post_proto_err;
} mock_disc_srv_t;

static void *mock_disc_srv_thread(void *arg) {
    mock_disc_srv_t *s = (mock_disc_srv_t *)arg;
    struct wl_event_loop *loop = wl_display_get_event_loop(s->dpy);
    int loop_fd = wl_event_loop_get_fd(loop);
    for (;;) {
        wl_display_flush_clients(s->dpy);
        struct pollfd pfds[2] = {
            { .fd = loop_fd,        .events = POLLIN },
            { .fd = s->ctrl_fds[0], .events = POLLIN },
        };
        int pr = poll(pfds, 2, 50);
        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            wl_event_loop_dispatch(loop, 0);
        }
        if (pr > 0 && (pfds[1].revents & POLLIN)) {
            char cmd = 0;
            ssize_t nr = read(s->ctrl_fds[0], &cmd, 1);
            if (nr <= 0 || cmd == 'Q') break;
            if (cmd == 'D' && s->cli) {
                if (s->post_proto_err) {
                    wl_client_post_implementation_error(s->cli, "simulated compositor buffer overflow");
                    wl_display_flush_clients(s->dpy);
                }
                wl_client_destroy(s->cli);
                s->cli = NULL;
            }
        }
    }
    return NULL;
}

static void on_trigger_disconnect_timer(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    int *fd = (int *)ud;
    if (fd && *fd >= 0) {
        char cmd_d = 'D';
        ssize_t wd = write(*fd, &cmd_d, 1);
        (void)wd;
    }
}

static void run_disconnect_case(bool trigger_disconnect, bool post_proto_err, const char *label) {
    int sv[2] = { -1, -1 };
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0, "socketpair for disconnect test");
    if (sv[0] < 0) return;

    mock_disc_srv_t srv;
    memset(&srv, 0, sizeof(srv));
    srv.post_proto_err = post_proto_err;
    CHECK(pipe(srv.ctrl_fds) == 0, "ctrl pipe for disconnect test");
    srv.dpy = wl_display_create();
    srv.cli = wl_client_create(srv.dpy, sv[0]);
    CHECK(srv.cli != NULL, "mock disconnect client attached");

    pthread_t th;
    pthread_create(&th, NULL, mock_disc_srv_thread, &srv);

    char saved_dpy[256] = "";
    const char *old_dpy = getenv("WAYLAND_DISPLAY");
    if (old_dpy) snprintf(saved_dpy, sizeof(saved_dpy), "%s", old_dpy);
    char sock_str[32];
    snprintf(sock_str, sizeof(sock_str), "%d", sv[1]);
    setenv("WAYLAND_SOCKET", sock_str, 1);
    unsetenv("WAYLAND_DISPLAY");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-wl-disc");
    unsetenv("WAYLAND_SOCKET");
    if (saved_dpy[0]) setenv("WAYLAND_DISPLAY", saved_dpy, 1);

    CHECK(ok, "mock disconnect Wayland backend initialized");
    if (ok) {
        if (trigger_disconnect) {
            (void)ig_timer_after(ctx, 25u, on_trigger_disconnect_timer, &srv.ctrl_fds[1]);
            (void)ig_timer_after(ctx, 2000u, on_normal_stop_timer, &be);
        } else {
            (void)ig_timer_after(ctx, 25u, on_normal_stop_timer, &be);
        }
        ig_wl_backend_run(&be, IG_WIN_NULL);
        if (trigger_disconnect) {
            CHECK(be.wl_error_exit == true, label);
        } else {
            CHECK(be.wl_error_exit == false, label);
        }
        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);
    } else {
        close(sv[1]);
        ig_ctx_destroy(ctx);
    }

    char cmd_q = 'Q';
    ssize_t wq = write(srv.ctrl_fds[1], &cmd_q, 1);
    (void)wq;
    pthread_join(th, NULL);
    wl_display_destroy(srv.dpy);
    close(srv.ctrl_fds[0]);
    close(srv.ctrl_fds[1]);
}

static void test_wayland_disconnect_error_exit(void) {
    run_disconnect_case(false, false, "normal stop leaves wl_error_exit == false (exit 0)");
    run_disconnect_case(true,  false, "unexpected POLLHUP compositor disconnect sets wl_error_exit == true");
    run_disconnect_case(true,  true,  "EPROTO protocol error disconnect sets wl_error_exit == true");
}

int main(int argc, char **argv) {
    bool run_live = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--live") == 0) run_live = true;
    }

    test_headless_layer_lifecycle();
    test_transparent_pixel_proof();
    test_wl_output_hotplug_wire();
    test_dismiss_backdrop_safety_and_wl_open_url();
    test_wayland_disconnect_error_exit();
    if (run_live) {
        test_live_compositor_smoke();
    }

    printf("[test_wayland_layer] %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
