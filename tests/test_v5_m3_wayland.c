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

/* ==================== In-Process Mock Wayland Server ==================== */

typedef struct {
    struct wl_display  *dpy;
    int                 ctrl_fds[2], sv[2];
    pthread_mutex_t     mu;
    pthread_t           thread;
    char                saved_dpy[256];
    struct wl_global   *g_comp, *g_out, *g_vp, *g_layer, *g_xdg;
    int32_t             out_w, out_h;
    uint32_t            next_serial;

    struct wl_resource *pending_frame_cb, *last_layer_surf, *last_xdg_surf, *last_xdg_pop;
    bool                last_layer_configured, last_xdg_configured;
    int                 frame_req_count, commit_count, set_size_count, popup_reposition_count, protocol_errors;
    uint32_t            last_set_size_w, last_set_size_h, last_anchor, last_pos_w, last_pos_h;
    int32_t             last_margin_t, last_margin_r, last_margin_b, last_margin_l;
    int32_t             last_vp_w, last_vp_h, last_geom_w, last_geom_h;
} mock_srv_t;

typedef struct { char op; uint32_t arg; } mock_ctrl_msg_t;

static void mock_out_release(struct wl_client *c, struct wl_resource *r) { (void)c; wl_resource_destroy(r); }
static const struct wl_output_interface k_out_impl = { .release = mock_out_release };
static void mock_out_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    mock_srv_t *s = (mock_srv_t *)data;
    uint32_t bv = ver > 4u ? 4u : ver;
    struct wl_resource *r = wl_resource_create(cli, &wl_output_interface, (int)bv, id);
    if (!r) return;
    wl_resource_set_implementation(r, &k_out_impl, s, NULL);
    wl_output_send_geometry(r, 0, 0, 520, 290, WL_OUTPUT_SUBPIXEL_UNKNOWN, "IgniMock", "DP-1", WL_OUTPUT_TRANSFORM_NORMAL);
    wl_output_send_mode(r, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED, s->out_w, s->out_h, 144000);
    if (bv >= 2u) wl_output_send_scale(r, 1);
    if (bv >= 4u) { wl_output_send_name(r, "DP-1"); wl_output_send_description(r, "Mock 144Hz"); }
    if (bv >= 2u) wl_output_send_done(r);
}
static void mock_cb_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu); if (s->pending_frame_cb == res) s->pending_frame_cb = NULL; pthread_mutex_unlock(&s->mu);
}
static void mock_surf_destroy(struct wl_client *c, struct wl_resource *r) { (void)c; wl_resource_destroy(r); }
static void mock_surf_att(struct wl_client *c, struct wl_resource *r, struct wl_resource *b, int32_t x, int32_t y) { (void)c; (void)r; (void)b; (void)x; (void)y; }
static void mock_surf_dmg(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) { (void)c; (void)r; (void)x; (void)y; (void)w; (void)h; }
static void mock_surf_reg(struct wl_client *c, struct wl_resource *r, struct wl_resource *g) { (void)c; (void)r; (void)g; }
static void mock_surf_frame(struct wl_client *cli, struct wl_resource *res, uint32_t cb_id) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    struct wl_resource *cr = wl_resource_create(cli, &wl_callback_interface, 1, cb_id);
    if (!cr || !s) return;
    wl_resource_set_user_data(cr, s);
    wl_resource_set_destructor(cr, mock_cb_destroy_cb);
    pthread_mutex_lock(&s->mu); s->pending_frame_cb = cr; s->frame_req_count++; pthread_mutex_unlock(&s->mu);
}

static void mock_surf_commit(struct wl_client *cli, struct wl_resource *res) {
    (void)cli;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    struct wl_resource *send_layer = NULL, *send_xdg = NULL, *send_pop = NULL;
    uint32_t serial = 0u, cw = 0u, ch = 0u;
    pthread_mutex_lock(&s->mu);
    s->commit_count++;
    if (s->last_layer_surf && !s->last_layer_configured) {
        s->last_layer_configured = true;
        send_layer = s->last_layer_surf;
        serial = ++s->next_serial;
        bool sx = (s->last_anchor & (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT)) == (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT);
        bool sy = (s->last_anchor & (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM)) == (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM);
        cw = (s->last_set_size_w == 0u && sx) ? (uint32_t)(s->out_w - s->last_margin_l - s->last_margin_r) : s->last_set_size_w;
        ch = (s->last_set_size_h == 0u && sy) ? (uint32_t)(s->out_h - s->last_margin_t - s->last_margin_b) : s->last_set_size_h;
        if (cw == 0u) cw = 320u;
        if (ch == 0u) ch = 64u;
    } else if (s->last_xdg_surf && !s->last_xdg_configured) {
        s->last_xdg_configured = true;
        send_xdg = s->last_xdg_surf; send_pop = s->last_xdg_pop; serial = ++s->next_serial;
        cw = s->last_pos_w > 0u ? s->last_pos_w : 320u;
        ch = s->last_pos_h > 0u ? s->last_pos_h : 200u;
    }
    pthread_mutex_unlock(&s->mu);
    if (send_layer) wl_resource_post_event(send_layer, 0u, serial, cw, ch);
    else if (send_xdg) {
        if (send_pop) wl_resource_post_event(send_pop, 0u, 0, 0, (int32_t)cw, (int32_t)ch);
        wl_resource_post_event(send_xdg, 0u, serial);
    }
}

static const struct wl_surface_interface k_surf_impl = {
    .destroy = mock_surf_destroy, .attach = mock_surf_att, .damage = mock_surf_dmg,
    .frame = mock_surf_frame, .set_opaque_region = mock_surf_reg,
    .set_input_region = mock_surf_reg, .commit = mock_surf_commit,
};
static void mock_comp_surf(struct wl_client *cli, struct wl_resource *r, uint32_t id) {
    struct wl_resource *sr = wl_resource_create(cli, &wl_surface_interface, 4, id);
    if (sr) wl_resource_set_implementation(sr, &k_surf_impl, wl_resource_get_user_data(r), NULL);
}
static void mock_comp_reg(struct wl_client *cli, struct wl_resource *r, uint32_t id) { (void)r; (void)wl_resource_create(cli, &wl_region_interface, 1, id); }
static const struct wl_compositor_interface k_comp_impl = { .create_surface = mock_comp_surf, .create_region = mock_comp_reg };
static void mock_comp_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *r = wl_resource_create(cli, &wl_compositor_interface, ver > 4u ? 4 : (int)ver, id);
    if (r) wl_resource_set_implementation(r, &k_comp_impl, data, NULL);
}

static int mock_vp_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u) wl_resource_destroy(res);
    else if (op == 2u && s) { pthread_mutex_lock(&s->mu); s->last_vp_w = a[0].i; s->last_vp_h = a[1].i; pthread_mutex_unlock(&s->mu); }
    return 0;
}
static int mock_vpmgr_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    if (op == 0u) wl_resource_destroy(res);
    else if (op == 1u) {
        struct wl_resource *vp = wl_resource_create(wl_resource_get_client(res), &wp_viewport_interface, 1, a[0].n);
        if (vp) wl_resource_set_dispatcher(vp, mock_vp_disp, NULL, wl_resource_get_user_data(res), NULL);
    }
    return 0;
}
static void mock_vpmgr_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *r = wl_resource_create(cli, &wp_viewporter_interface, (int)ver, id);
    if (r) wl_resource_set_dispatcher(r, mock_vpmgr_disp, NULL, data, NULL);
}

static void mock_ls_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    if (s->last_layer_surf == res) { s->last_layer_surf = NULL; s->last_layer_configured = false; }
    pthread_mutex_unlock(&s->mu);
}
static int mock_ls_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return 0;
    pthread_mutex_lock(&s->mu);
    if (op == 0u) { s->set_size_count++; s->last_set_size_w = a[0].u; s->last_set_size_h = a[1].u; }
    else if (op == 1u) {
        s->last_anchor = a[0].u;
        bool sx = (s->last_anchor & (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT)) == (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT);
        bool sy = (s->last_anchor & (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM)) == (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM);
        if ((s->last_set_size_w == 0u && !sx) || (s->last_set_size_h == 0u && !sy)) s->protocol_errors++;
    } else if (op == 3u) { s->last_margin_t = a[0].i; s->last_margin_r = a[1].i; s->last_margin_b = a[2].i; s->last_margin_l = a[3].i; }
    else if (op == 7u) { pthread_mutex_unlock(&s->mu); wl_resource_destroy(res); return 0; }
    pthread_mutex_unlock(&s->mu);
    return 0;
}
static int mock_lshell_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u && s) {
        struct wl_resource *ls = wl_resource_create(wl_resource_get_client(res), &zwlr_layer_surface_v1_interface, 4, a[0].n);
        if (ls) {
            wl_resource_set_dispatcher(ls, mock_ls_disp, NULL, s, mock_ls_destroy_cb);
            pthread_mutex_lock(&s->mu); s->last_layer_surf = ls; s->last_layer_configured = false; pthread_mutex_unlock(&s->mu);
        }
    } else if (op == 1u) wl_resource_destroy(res);
    return 0;
}
static void mock_lshell_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *r = wl_resource_create(cli, &zwlr_layer_shell_v1_interface, (int)ver, id);
    if (r) wl_resource_set_dispatcher(r, mock_lshell_disp, NULL, data, NULL);
}
static int mock_pos_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u) wl_resource_destroy(res);
    else if (op == 1u && s) { pthread_mutex_lock(&s->mu); s->last_pos_w = a[0].i > 0 ? (uint32_t)a[0].i : 1u; s->last_pos_h = a[1].i > 0 ? (uint32_t)a[1].i : 1u; pthread_mutex_unlock(&s->mu); }
    return 0;
}
static int mock_top_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) { (void)i; (void)m; (void)a; if (op == 0u) wl_resource_destroy((struct wl_resource *)t); return 0; }
static int mock_pop_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u) { pthread_mutex_lock(&s->mu); if (s->last_xdg_pop == res) s->last_xdg_pop = NULL; pthread_mutex_unlock(&s->mu); wl_resource_destroy(res); }
    else if (op == 2u && s) { pthread_mutex_lock(&s->mu); s->popup_reposition_count++; pthread_mutex_unlock(&s->mu); wl_resource_post_event(res, 2u, a[1].u); }
    return 0;
}
static int mock_xsurf_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u) { pthread_mutex_lock(&s->mu); if (s->last_xdg_surf == res) { s->last_xdg_surf = NULL; s->last_xdg_configured = false; } pthread_mutex_unlock(&s->mu); wl_resource_destroy(res); }
    else if (op == 1u) { struct wl_resource *tp = wl_resource_create(wl_resource_get_client(res), &xdg_toplevel_interface, 3, a[0].n); if (tp) wl_resource_set_dispatcher(tp, mock_top_disp, NULL, s, NULL); }
    else if (op == 2u && s) { struct wl_resource *pp = wl_resource_create(wl_resource_get_client(res), &xdg_popup_interface, 3, a[0].n); if (pp) { wl_resource_set_dispatcher(pp, mock_pop_disp, NULL, s, NULL); pthread_mutex_lock(&s->mu); s->last_xdg_pop = pp; pthread_mutex_unlock(&s->mu); } }
    else if (op == 3u && s) { pthread_mutex_lock(&s->mu); s->last_geom_w = a[2].i; s->last_geom_h = a[3].i; pthread_mutex_unlock(&s->mu); }
    return 0;
}
static int mock_xdg_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u) wl_resource_destroy(res);
    else if (op == 1u) { struct wl_resource *p = wl_resource_create(wl_resource_get_client(res), &xdg_positioner_interface, 3, a[0].n); if (p) wl_resource_set_dispatcher(p, mock_pos_disp, NULL, s, NULL); }
    else if (op == 2u && s) { struct wl_resource *xs = wl_resource_create(wl_resource_get_client(res), &xdg_surface_interface, 3, a[0].n); if (xs) { wl_resource_set_dispatcher(xs, mock_xsurf_disp, NULL, s, NULL); pthread_mutex_lock(&s->mu); s->last_xdg_surf = xs; s->last_xdg_pop = NULL; s->last_xdg_configured = false; pthread_mutex_unlock(&s->mu); } }
    return 0;
}
static void mock_xdg_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *r = wl_resource_create(cli, &xdg_wm_base_interface, ver > 3u ? 3 : (int)ver, id);
    if (r) wl_resource_set_dispatcher(r, mock_xdg_disp, NULL, data, NULL);
}

static void *mock_srv_thread(void *arg) {
    mock_srv_t *s = (mock_srv_t *)arg;
    struct wl_event_loop *loop = wl_display_get_event_loop(s->dpy);
    int loop_fd = wl_event_loop_get_fd(loop);
    for (;;) {
        wl_display_flush_clients(s->dpy);
        struct pollfd pfds[2] = { { .fd = loop_fd, .events = POLLIN }, { .fd = s->ctrl_fds[0], .events = POLLIN } };
        int pr = poll(pfds, 2, 20);
        if (pr > 0 && (pfds[0].revents & POLLIN)) wl_event_loop_dispatch(loop, 0);
        if (pr > 0 && (pfds[1].revents & POLLIN)) {
            mock_ctrl_msg_t msg;
            if (read(s->ctrl_fds[0], &msg, sizeof(msg)) != (ssize_t)sizeof(msg) || msg.op == 'Q') break;
            if (msg.op == 'F') {
                pthread_mutex_lock(&s->mu);
                struct wl_resource *cb = s->pending_frame_cb; s->pending_frame_cb = NULL;
                pthread_mutex_unlock(&s->mu);
                if (cb) { wl_callback_send_done(cb, msg.arg); wl_resource_destroy(cb); }
            }
            wl_display_flush_clients(s->dpy);
        }
    }
    return NULL;
}

static bool mock_srv_start(mock_srv_t *s, int32_t out_w, int32_t out_h) {
    memset(s, 0, sizeof(*s));
    s->sv[0] = s->sv[1] = s->ctrl_fds[0] = s->ctrl_fds[1] = -1;
    s->out_w = out_w; s->out_h = out_h;
    pthread_mutex_init(&s->mu, NULL);
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s->sv) != 0 || pipe(s->ctrl_fds) != 0) return false;
    s->dpy = wl_display_create();
    if (!s->dpy) return false;
    wl_display_init_shm(s->dpy);
    s->g_comp  = wl_global_create(s->dpy, &wl_compositor_interface, 4, s, mock_comp_bind);
    s->g_out   = wl_global_create(s->dpy, &wl_output_interface, 4, s, mock_out_bind);
    s->g_vp    = wl_global_create(s->dpy, &wp_viewporter_interface, 1, s, mock_vpmgr_bind);
    s->g_layer = wl_global_create(s->dpy, &zwlr_layer_shell_v1_interface, 4, s, mock_lshell_bind);
    s->g_xdg   = wl_global_create(s->dpy, &xdg_wm_base_interface, 3, s, mock_xdg_bind);
    if (!wl_client_create(s->dpy, s->sv[0])) return false;
    pthread_create(&s->thread, NULL, mock_srv_thread, s);
    const char *old_dpy = getenv("WAYLAND_DISPLAY");
    if (old_dpy) snprintf(s->saved_dpy, sizeof(s->saved_dpy), "%s", old_dpy);
    char fd_str[32]; snprintf(fd_str, sizeof(fd_str), "%d", s->sv[1]);
    setenv("WAYLAND_SOCKET", fd_str, 1); unsetenv("WAYLAND_DISPLAY");
    return true;
}

static void mock_srv_restore_env(mock_srv_t *s) {
    unsetenv("WAYLAND_SOCKET");
    if (s->saved_dpy[0]) setenv("WAYLAND_DISPLAY", s->saved_dpy, 1);
}
static void mock_srv_send(mock_srv_t *s, char op, uint32_t arg) {
    mock_ctrl_msg_t m = { .op = op, .arg = arg };
    ssize_t nw = write(s->ctrl_fds[1], &m, sizeof(m)); (void)nw;
}
static void mock_srv_stop(mock_srv_t *s) {
    mock_srv_send(s, 'Q', 0u);
    pthread_join(s->thread, NULL);
    struct wl_global *gs[5] = { s->g_xdg, s->g_layer, s->g_vp, s->g_out, s->g_comp };
    for (int i = 0; i < 5; i++) {
        if (gs[i]) wl_global_destroy(gs[i]);
    }
    if (s->dpy) wl_display_destroy(s->dpy);
    for (int i = 0; i < 2; i++) {
        if (s->ctrl_fds[i] >= 0) close(s->ctrl_fds[i]);
    }
    pthread_mutex_destroy(&s->mu);
}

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

static bool wait_for_frame_req(mock_srv_t *s, int want_min, int timeout_ms) {
    for (int t = 0; t < timeout_ms; t += 2) {
        pthread_mutex_lock(&s->mu);
        bool ready = (s->frame_req_count >= want_min && s->pending_frame_cb != NULL);
        pthread_mutex_unlock(&s->mu);
        if (ready) return true;
        sleep_ms(2);
    }
    return false;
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

    /* Fire wl_callback.done(23): 16 -> 23 = exact 7ms (144Hz) vblank delta */
    mock_srv_send(s, 'F', 23u);
    CHECK(wait_for_frame_req(s, 3, 1000), "pacing: vblank 23ms stepped and requested wl_surface.frame #3");
    int steps_vblank = atomic_load(&pt->frame_steps) - steps_before;
    int dt_us        = atomic_load(&pt->last_dt_us);
    pthread_mutex_lock(&s->mu); int commits_vblank = s->commit_count - commits_before; pthread_mutex_unlock(&s->mu);
    CHECK(steps_vblank == 1, "pacing: vblank 16->23 stepped on_frame strictly ONCE");
    CHECK(dt_us >= 6500 && dt_us <= 7500, "pacing: vblank 16->23 produced exact ~0.007s (144Hz) dt_sec");
    CHECK(commits_vblank == 1, "pacing: vblank 16->23 submitted strictly 1 frame instead of 20");

    /* Occlusion safety: withhold frame_cb #3 for 130ms -> must step safely without deadlocking */
    int steps_occ_before = atomic_load(&pt->frame_steps);
    sleep_ms(135);
    CHECK(atomic_load(&pt->frame_steps) > steps_occ_before,
          "pacing: occluded surface (>100ms without frame_cb) advances safely without deadlock");

    /* Disable animate_sig -> 0 further wl_surface.frame callbacks requested (0% idle CPU) */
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

static bool connect_mock_backend(mock_srv_t *srv, ig_ctx_t **out_ctx, ig_wl_backend_t *be, const char *name) {
    if (!mock_srv_start(srv, 1920, 1080)) return false;
    *out_ctx = ig_ctx_create();
    bool ok = ig_wl_backend_init(be, *out_ctx, false, name);
    mock_srv_restore_env(srv);
    if (!ok) { ig_ctx_destroy(*out_ctx); mock_srv_stop(srv); return false; }
    be->vk_headless_fallback = true;
    return true;
}

static void test_vblank_pacing(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t be;
    bool ok = connect_mock_backend(&srv, &ctx, &be, "test-vblank-pacing");
    CHECK(ok, "pacing: backend connected to mock Wayland server");
    if (!ok) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 320u, .height = 180u, .namespace_name = "pace-test",
    };
    ig_win_t win = ig_wl_layer_create(&be, &ld);
    CHECK(!ig_win_is_null(win), "pacing: layer-shell window created on mock Wayland");

    pacing_test_t pt;
    memset(&pt, 0, sizeof(pt));
    pt.srv = &srv; pt.be = &be; pt.ctx = ctx;
    CHECK(pipe(pt.pipe_fds) == 0, "pacing: extra_fd burst pipe created");
    fcntl(pt.pipe_fds[0], F_SETFL, O_NONBLOCK);
    pt.anim_sig   = ig_tsig_bool(ctx, true);
    pt.burst_sig  = ig_tsig_i32(ctx, 0);
    pt.label_node = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, pt.label_node, "Pacing");
    ig_node_append(ctx, ig_win_root(ctx, win), pt.label_node);
    (void)ig_on_frame(ctx, pt.anim_sig.sig, pacing_on_frame, &pt);
    CHECK(ig_wl_backend_add_fd(&be, pt.pipe_fds[0], POLLIN, pacing_on_extra_fd, &pt),
          "pacing: registered extra_fd pipe");

    pthread_t drv;
    pthread_create(&drv, NULL, pacing_driver_thread, &pt);
    ig_wl_backend_run(&be, win);
    pthread_join(drv, NULL);

    close(pt.pipe_fds[0]); close(pt.pipe_fds[1]);
    ig_ctx_destroy(ctx); ig_wl_backend_destroy(&be); mock_srv_stop(&srv);
}

/* ==================== Test 2: Content-Fit Layer-Shell & Anti-Oscillation (Item 21) ==================== */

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

static void test_content_fit_and_anti_oscillation(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t be;
    bool ok = connect_mock_backend(&srv, &ctx, &be, "test-content-fit");
    CHECK(ok, "fit: backend connected to mock Wayland server (1920x1080)");
    if (!ok) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_OVERLAY, .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_RIGHT,
        .width = 360u, .height = 0u, .margin_top = 40, .margin_bottom = 8,
        .namespace_name = "fit-popout", .fit_content_w = false, .fit_content_h = true,
    };
    ig_win_t win = ig_wl_layer_create(&be, &ld);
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

    /* 1. 3 rows -> snug H_3 = 12 + 3*36 + 2*6 + 12 = 144px */
    append_test_rows(ctx, scroll, 3, false);
    CHECK(ig_wl_backend_render_win(&be, win, true, NULL, NULL), "fit: 3-row render succeeded");
    wl_display_roundtrip(be.dpy);
    float lw3 = 0.0f, lh3 = 0.0f; ig_win_size(ctx, win, &lw3, &lh3);
    pthread_mutex_lock(&srv.mu);
    uint32_t sw3 = srv.last_set_size_w, sh3 = srv.last_set_size_h;
    int32_t vw3 = srv.last_vp_w, vh3 = srv.last_vp_h; int ss3 = srv.set_size_count;
    pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(lw3) == 360 && lroundf(lh3) == 144 && sw3 == 360u && sh3 == 144u && vw3 == 360 && vh3 == 144,
          "fit: 3-row flex_grow scroll popout commits exact snug H_3=144 to layer_surface & wp_viewport");

    /* 2. Open inline queue drawer (12 rows -> H_12 = 522px in 1 frame, 0 roundtrip blocks) */
    append_test_rows(ctx, scroll, 9, false);
    CHECK(ig_wl_backend_render_win(&be, win, false, NULL, NULL), "fit: 12-row render succeeded");
    wl_display_roundtrip(be.dpy);
    float lw12 = 0.0f, lh12 = 0.0f; ig_win_size(ctx, win, &lw12, &lh12);
    pthread_mutex_lock(&srv.mu);
    uint32_t sw12 = srv.last_set_size_w, sh12 = srv.last_set_size_h; int ss12 = srv.set_size_count;
    pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(lh12) == 522 && sw12 == 360u && sh12 == 522u && (ss12 - ss3) == 1,
          "fit: 12-row drawer grows to H_12=522 in 1 frame (1 set_size, 0 roundtrip blocks)");

    /* 3. 100 wrapping rows -> clamps cleanly to output_h - margins (1080 - 48 = 1032), 0 oscillation */
    ig_node_clear_children(ctx, scroll);
    append_test_rows(ctx, scroll, 100, true);
    CHECK(ig_wl_backend_render_win(&be, win, false, NULL, NULL), "fit: 100-row clamped render succeeded");
    wl_display_roundtrip(be.dpy);
    float lwc = 0.0f, lhc = 0.0f; ig_win_size(ctx, win, &lwc, &lhc);
    pthread_mutex_lock(&srv.mu);
    uint32_t swc = srv.last_set_size_w, shc = srv.last_set_size_h; int ssc = srv.set_size_count;
    pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(lwc) == 360 && lroundf(lhc) == 1032 && swc == 360u && shc == 1032u,
          "fit: 100 wrapping rows clamp cleanly to output_h - margins (1080 - 48 = 1032)");

    bool zero_osc = true;
    for (int f = 0; f < 10; f++) {
        ig_node_mark_dirty(ctx, root, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
        (void)ig_wl_backend_render_win(&be, win, false, NULL, NULL);
        float fw = 0.0f, fh = 0.0f; ig_win_size(ctx, win, &fw, &fh);
        if (lroundf(fw) != 360 || lroundf(fh) != 1032) { zero_osc = false; break; }
    }
    wl_display_roundtrip(be.dpy);
    pthread_mutex_lock(&srv.mu); int ss10 = srv.set_size_count, perrs = srv.protocol_errors; pthread_mutex_unlock(&srv.mu);
    CHECK(zero_osc && ss10 == ssc && perrs == 0,
          "fit: 10 consecutive layout-dirty frames with auto_gutter wrapping exhibit 0 oscillation");

    /* 4. Shrink back to 3 rows -> restores H_3=144 cleanly */
    ig_node_clear_children(ctx, scroll);
    append_test_rows(ctx, scroll, 3, false);
    (void)ig_wl_backend_render_win(&be, win, false, NULL, NULL);
    wl_display_roundtrip(be.dpy);
    float lws = 0.0f, lhs = 0.0f; ig_win_size(ctx, win, &lws, &lhs);
    CHECK(lroundf(lhs) == 144, "fit: shrinking back to 3 rows restores snug height H_3=144");

    ig_ctx_destroy(ctx); ig_wl_backend_destroy(&be); mock_srv_stop(&srv);
}

/* ==================== Test 3: Dual-Anchor Compliance & xdg_popup Fit (Item 21) ==================== */

static void test_dual_anchor_and_popup_fit(void) {
    mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t be;
    bool ok = connect_mock_backend(&srv, &ctx, &be, "test-dual-popup");
    CHECK(ok, "dual: backend connected to mock Wayland server");
    if (!ok) return;

    ig_wl_layer_desc_t bar_d = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT | IG_WL_ANCHOR_TOP,
        .width = 0u, .height = 0u, .namespace_name = "dual-anchor-bar",
        .fit_content_w = false, .fit_content_h = true,
    };
    ig_win_t bar = ig_wl_layer_create(&be, &bar_d);
    CHECK(!ig_win_is_null(bar), "dual: LEFT|RIGHT|TOP layer created");
    ig_node_t broot = ig_win_root(ctx, bar);
    ig_layout_in_t bli = ig_layout_in_default();
    bli.dir = IG_DIR_COL; bli.pad = ig_pad_px(8.0f); bli.gap_y = ig_px(4.0f);
    ig_node_set_layout(ctx, broot, &bli);
    append_test_rows(ctx, broot, 4, false);
    CHECK(ig_wl_backend_render_win(&be, bar, true, NULL, NULL), "dual: dual-anchor layer rendered");
    wl_display_roundtrip(be.dpy);
    pthread_mutex_lock(&srv.mu);
    uint32_t d_w = srv.last_set_size_w, d_h = srv.last_set_size_h; int d_e = srv.protocol_errors;
    pthread_mutex_unlock(&srv.mu);
    CHECK(d_w == 0u && d_h == 172u && d_e == 0,
          "dual: LEFT|RIGHT|TOP fit_content_h passes width=0, height=172 (0 protocol errors)");

    ig_win_t top = ig_win_create(ctx, "Parent", 640.0f, 480.0f, 1.0f);
    ig_rect_t anchor = { 20.0f, 20.0f, 80.0f, 28.0f };
    ig_win_t pop = ig_win_create_popup(ctx, top, anchor, 240.0f, 160.0f);
    CHECK(!ig_win_is_null(top) && !ig_win_is_null(pop), "popup: parent toplevel + child xdg_popup created");
    CHECK(ig_wl_win_set_fit_content(&be, pop, true, true, 480u, 320u),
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
    CHECK(ig_wl_backend_render_win(&be, pop, true, NULL, NULL), "popup: fitted xdg_popup rendered");
    wl_display_roundtrip(be.dpy);
    float pw = 0.0f, ph = 0.0f; ig_win_size(ctx, pop, &pw, &ph);
    pthread_mutex_lock(&srv.mu);
    int repos = srv.popup_reposition_count; int32_t gw = srv.last_geom_w, gh = srv.last_geom_h;
    pthread_mutex_unlock(&srv.mu);
    CHECK(lroundf(pw) == 300 && lroundf(ph) == 200 && repos >= 1 && gw == 300 && gh == 200,
          "popup: xdg_popup auto-fits to 300x200 via xdg_popup.reposition + set_window_geometry");

    ig_ctx_destroy(ctx); ig_wl_backend_destroy(&be); mock_srv_stop(&srv);
}

int main(void) {
    test_vblank_pacing();
    test_content_fit_and_anti_oscillation();
    test_dual_anchor_and_popup_fit();
    int p = atomic_load(&g_pass), f = atomic_load(&g_fail);
    printf("[test_v5_m3_wayland] %d passed, %d failed\n", p, f);
    return f == 0 ? 0 : 1;
}
