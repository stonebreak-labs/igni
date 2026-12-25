#ifndef IGNI_TEST_V5_M3_IME_MOCK_H
#define IGNI_TEST_V5_M3_IME_MOCK_H

/* In-process mock Wayland server with wl_seat + wl_keyboard + zwp_text_input_manager_v3
 * + zwp_text_input_v3 for end-to-end IME live caret-rect verification (v0.5.0 Item 18). */

extern const struct wl_interface zwlr_layer_shell_v1_interface;
extern const struct wl_interface zwlr_layer_surface_v1_interface;
extern const struct wl_interface wp_viewporter_interface;
extern const struct wl_interface wp_viewport_interface;
extern const struct wl_interface zwp_text_input_manager_v3_interface;
extern const struct wl_interface zwp_text_input_v3_interface;

typedef struct {
    char     op;
    uint32_t u0;
    uint32_t u1;
    uint32_t serial;
    char     text[128];
} ime_mock_msg_t;

typedef struct {
    struct wl_display  *dpy;
    int                 ctrl_fds[2];
    int                 sv[2];
    pthread_mutex_t     mu;
    pthread_t           thread;
    char                saved_dpy[256];
    struct wl_global       *g_comp, *g_out, *g_seat, *g_vp, *g_layer, *g_ti_mgr;
    struct wl_event_source *ctrl_src;

    struct wl_resource *surf_res;
    struct wl_resource *layer_res;
    struct wl_resource *kbd_res;
    struct wl_resource *ti_res;
    bool                layer_configured;
    uint32_t            next_serial;

    /* Recorded zwp_text_input_v3 client requests */
    bool                ti_entered;
    int                 ti_post_leave_reqs;
    int                 ti_enable_count;
    int                 ti_disable_count;
    int                 ti_commit_count;
    int                 ti_rect_count;
    int                 ti_content_type_count;
    int32_t             last_rect_x;
    int32_t             last_rect_y;
    int32_t             last_rect_w;
    int32_t             last_rect_h;
    uint32_t            last_hint;
    uint32_t            last_purpose;
    bool                cur_enabled;
} ime_mock_srv_t;

static void im_out_release(struct wl_client *c, struct wl_resource *r) { (void)c; wl_resource_destroy(r); }
static const struct wl_output_interface k_im_out_impl = { .release = im_out_release };
static void im_out_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    ime_mock_srv_t *s = (ime_mock_srv_t *)data;
    uint32_t bv = ver > 4u ? 4u : ver;
    struct wl_resource *r = wl_resource_create(cli, &wl_output_interface, (int)bv, id);
    if (!r) return;
    wl_resource_set_implementation(r, &k_im_out_impl, s, NULL);
    wl_output_send_geometry(r, 0, 0, 520, 290, WL_OUTPUT_SUBPIXEL_UNKNOWN, "IgniMock", "DP-1", WL_OUTPUT_TRANSFORM_NORMAL);
    wl_output_send_mode(r, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED, 1920, 1080, 144000);
    if (bv >= 2u) wl_output_send_scale(r, 1);
    if (bv >= 4u) { wl_output_send_name(r, "DP-1"); wl_output_send_description(r, "Mock IME Output"); }
    if (bv >= 2u) wl_output_send_done(r);
}

static void im_kbd_release(struct wl_client *c, struct wl_resource *r) { (void)c; wl_resource_destroy(r); }
static const struct wl_keyboard_interface k_im_kbd_impl = { .release = im_kbd_release };
static void im_kbd_destroy(struct wl_resource *r) {
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(r);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    if (s->kbd_res == r) s->kbd_res = NULL;
    pthread_mutex_unlock(&s->mu);
}

static void im_seat_get_ptr(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    (void)r; (void)wl_resource_create(c, &wl_pointer_interface, 1, id);
}
static void im_seat_get_kbd(struct wl_client *cli, struct wl_resource *r, uint32_t id) {
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(r);
    struct wl_resource *kr = wl_resource_create(cli, &wl_keyboard_interface, 5, id);
    if (!kr) return;
    wl_resource_set_implementation(kr, &k_im_kbd_impl, s, im_kbd_destroy);
    pthread_mutex_lock(&s->mu);
    s->kbd_res = kr;
    pthread_mutex_unlock(&s->mu);
}
static void im_seat_get_touch(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    (void)r; (void)wl_resource_create(c, &wl_touch_interface, 1, id);
}
static void im_seat_release(struct wl_client *c, struct wl_resource *r) { (void)c; wl_resource_destroy(r); }
static const struct wl_seat_interface k_im_seat_impl = {
    .get_pointer = im_seat_get_ptr, .get_keyboard = im_seat_get_kbd,
    .get_touch = im_seat_get_touch, .release = im_seat_release,
};
static void im_seat_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    uint32_t bv = ver > 5u ? 5u : ver;
    struct wl_resource *r = wl_resource_create(cli, &wl_seat_interface, (int)bv, id);
    if (!r) return;
    wl_resource_set_implementation(r, &k_im_seat_impl, data, NULL);
    wl_seat_send_capabilities(r, WL_SEAT_CAPABILITY_KEYBOARD);
    if (bv >= 2u) wl_seat_send_name(r, "seat0");
}

static void im_surf_destroy_cb(struct wl_resource *r) {
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(r);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    if (s->surf_res == r) s->surf_res = NULL;
    pthread_mutex_unlock(&s->mu);
}
static void im_surf_destroy(struct wl_client *c, struct wl_resource *r) { (void)c; wl_resource_destroy(r); }
static void im_surf_att(struct wl_client *c, struct wl_resource *r, struct wl_resource *b, int32_t x, int32_t y) {
    (void)c; (void)r; (void)b; (void)x; (void)y;
}
static void im_surf_dmg(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)c; (void)r; (void)x; (void)y; (void)w; (void)h;
}
static void im_surf_reg(struct wl_client *c, struct wl_resource *r, struct wl_resource *g) { (void)c; (void)r; (void)g; }
static void im_surf_frame(struct wl_client *cli, struct wl_resource *r, uint32_t cb_id) {
    (void)r; (void)wl_resource_create(cli, &wl_callback_interface, 1, cb_id);
}
static void im_surf_commit(struct wl_client *cli, struct wl_resource *r) {
    (void)cli;
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(r);
    if (!s) return;
    struct wl_resource *ls = NULL;
    uint32_t serial = 0u;
    pthread_mutex_lock(&s->mu);
    if (s->layer_res && !s->layer_configured) {
        s->layer_configured = true;
        ls = s->layer_res;
        serial = ++s->next_serial;
    }
    pthread_mutex_unlock(&s->mu);
    if (ls) wl_resource_post_event(ls, 0u, serial, 480u, 360u);
}
static const struct wl_surface_interface k_im_surf_impl = {
    .destroy = im_surf_destroy, .attach = im_surf_att, .damage = im_surf_dmg,
    .frame = im_surf_frame, .set_opaque_region = im_surf_reg,
    .set_input_region = im_surf_reg, .commit = im_surf_commit,
};
static void im_comp_surf(struct wl_client *cli, struct wl_resource *r, uint32_t id) {
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(r);
    struct wl_resource *sr = wl_resource_create(cli, &wl_surface_interface, 4, id);
    if (!sr) return;
    wl_resource_set_implementation(sr, &k_im_surf_impl, s, im_surf_destroy_cb);
    pthread_mutex_lock(&s->mu);
    s->surf_res = sr;
    pthread_mutex_unlock(&s->mu);
}
static void im_comp_reg(struct wl_client *cli, struct wl_resource *r, uint32_t id) {
    (void)r; (void)wl_resource_create(cli, &wl_region_interface, 1, id);
}
static const struct wl_compositor_interface k_im_comp_impl = {
    .create_surface = im_comp_surf, .create_region = im_comp_reg,
};
static void im_comp_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *r = wl_resource_create(cli, &wl_compositor_interface, ver > 4u ? 4 : (int)ver, id);
    if (r) wl_resource_set_implementation(r, &k_im_comp_impl, data, NULL);
}

static int im_vp_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m; (void)a;
    if (op == 0u) wl_resource_destroy((struct wl_resource *)t);
    return 0;
}
static int im_vpmgr_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    if (op == 0u) wl_resource_destroy(res);
    else if (op == 1u) {
        struct wl_resource *vp = wl_resource_create(wl_resource_get_client(res), &wp_viewport_interface, 1, a[0].n);
        if (vp) wl_resource_set_dispatcher(vp, im_vp_disp, NULL, wl_resource_get_user_data(res), NULL);
    }
    return 0;
}
static void im_vpmgr_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *r = wl_resource_create(cli, &wp_viewporter_interface, (int)ver, id);
    if (r) wl_resource_set_dispatcher(r, im_vpmgr_disp, NULL, data, NULL);
}

static void im_ls_destroy(struct wl_resource *r) {
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(r);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    if (s->layer_res == r) { s->layer_res = NULL; s->layer_configured = false; }
    pthread_mutex_unlock(&s->mu);
}
static int im_ls_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m; (void)a;
    if (op == 7u) wl_resource_destroy((struct wl_resource *)t);
    return 0;
}
static int im_lshell_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u && s) {
        struct wl_resource *ls = wl_resource_create(wl_resource_get_client(res), &zwlr_layer_surface_v1_interface, 4, a[0].n);
        if (ls) {
            wl_resource_set_dispatcher(ls, im_ls_disp, NULL, s, im_ls_destroy);
            pthread_mutex_lock(&s->mu);
            s->layer_res = ls;
            s->layer_configured = false;
            pthread_mutex_unlock(&s->mu);
        }
    } else if (op == 1u) {
        wl_resource_destroy(res);
    }
    return 0;
}
static void im_lshell_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *r = wl_resource_create(cli, &zwlr_layer_shell_v1_interface, (int)ver, id);
    if (r) wl_resource_set_dispatcher(r, im_lshell_disp, NULL, data, NULL);
}

/* ==================== zwp_text_input_manager_v3 / zwp_text_input_v3 ==================== */

static void im_ti_destroy(struct wl_resource *r) {
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(r);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    if (s->ti_res == r) s->ti_res = NULL;
    pthread_mutex_unlock(&s->mu);
}

static int im_ti_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return 0;
    if (op == 0u) {
        wl_resource_destroy(res);
        return 0;
    }
    pthread_mutex_lock(&s->mu);
    /* Per zwp_text_input_v3 spec: compositor ignores requests after leave until next enter */
    if (!s->ti_entered) {
        s->ti_post_leave_reqs++;
        pthread_mutex_unlock(&s->mu);
        return 0;
    }
    if (op == 1u) { /* enable */
        s->ti_enable_count++;
        s->cur_enabled = true;
    } else if (op == 2u) { /* disable */
        s->ti_disable_count++;
        s->cur_enabled = false;
    } else if (op == 5u) { /* set_content_type(hint, purpose) */
        s->ti_content_type_count++;
        s->last_hint    = a[0].u;
        s->last_purpose = a[1].u;
    } else if (op == 6u) { /* set_cursor_rectangle(x, y, w, h) */
        s->ti_rect_count++;
        s->last_rect_x = a[0].i;
        s->last_rect_y = a[1].i;
        s->last_rect_w = a[2].i;
        s->last_rect_h = a[3].i;
    } else if (op == 7u) { /* commit */
        s->ti_commit_count++;
    }
    pthread_mutex_unlock(&s->mu);
    return 0;
}

static int im_timgr_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    ime_mock_srv_t *s = (ime_mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u) {
        wl_resource_destroy(res);
    } else if (op == 1u && s) { /* get_text_input(id, seat) */
        struct wl_resource *ti = wl_resource_create(wl_resource_get_client(res), &zwp_text_input_v3_interface, 1, a[0].n);
        if (ti) {
            wl_resource_set_dispatcher(ti, im_ti_disp, NULL, s, im_ti_destroy);
            pthread_mutex_lock(&s->mu);
            s->ti_res = ti;
            pthread_mutex_unlock(&s->mu);
        }
    }
    return 0;
}

static void im_timgr_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *r = wl_resource_create(cli, &zwp_text_input_manager_v3_interface, ver > 1u ? 1 : (int)ver, id);
    if (r) wl_resource_set_dispatcher(r, im_timgr_disp, NULL, data, NULL);
}

static int im_ctrl_cb(int fd, uint32_t mask, void *data) {
    (void)mask;
    ime_mock_srv_t *s = (ime_mock_srv_t *)data;
    ime_mock_msg_t msg;
    while (read(fd, &msg, sizeof(msg)) == (ssize_t)sizeof(msg)) {
        if (msg.op == 'Q') {
            wl_display_terminate(s->dpy);
            return 0;
        }
        pthread_mutex_lock(&s->mu);
        struct wl_resource *surf = s->surf_res;
        struct wl_resource *kbd  = s->kbd_res;
        struct wl_resource *ti   = s->ti_res;
        uint32_t kser = ++s->next_serial;
        pthread_mutex_unlock(&s->mu);

        if (msg.op == 'E' && surf) { /* kbd.enter + ti.enter */
            if (kbd) {
                struct wl_array keys;
                wl_array_init(&keys);
                wl_keyboard_send_enter(kbd, kser, surf, &keys);
                wl_array_release(&keys);
            }
            if (ti) {
                pthread_mutex_lock(&s->mu); s->ti_entered = true; pthread_mutex_unlock(&s->mu);
                wl_resource_post_event(ti, 0u, surf);
            }
        } else if (msg.op == 'X' && surf && ti) { /* ti.leave (spec: compositor ignores post-leave reqs) */
            pthread_mutex_lock(&s->mu);
            s->ti_entered  = false;
            s->cur_enabled = false;
            pthread_mutex_unlock(&s->mu);
            wl_resource_post_event(ti, 1u, surf);
        } else if (msg.op == 'R' && surf && ti) { /* ti.enter re-entry */
            pthread_mutex_lock(&s->mu); s->ti_entered = true; pthread_mutex_unlock(&s->mu);
            wl_resource_post_event(ti, 0u, surf);
        } else if (msg.op == 'L' && surf) { /* kbd.leave */
            if (kbd) wl_keyboard_send_leave(kbd, kser, surf);
        } else if (msg.op == 'P' && ti) { /* preedit_string + done */
            wl_resource_post_event(ti, 2u, msg.text, (int32_t)msg.u0, (int32_t)msg.u1);
            wl_resource_post_event(ti, 5u, msg.serial);
        } else if (msg.op == 'C' && ti) { /* commit_string + done */
            wl_resource_post_event(ti, 3u, msg.text);
            wl_resource_post_event(ti, 5u, msg.serial);
        } else if (msg.op == 'D' && ti) { /* delete_surrounding + commit_string + done */
            wl_resource_post_event(ti, 4u, msg.u0, msg.u1);
            if (msg.text[0]) wl_resource_post_event(ti, 3u, msg.text);
            wl_resource_post_event(ti, 5u, msg.serial);
        }
        wl_display_flush_clients(s->dpy);
    }
    return 0;
}

static void *im_srv_thread(void *arg) {
    ime_mock_srv_t *s = (ime_mock_srv_t *)arg;
    wl_display_run(s->dpy);
    return NULL;
}

static void im_srv_send(ime_mock_srv_t *s, const ime_mock_msg_t *msg) {
    ssize_t nw = write(s->ctrl_fds[1], msg, sizeof(*msg));
    (void)nw;
}

static bool im_srv_start(ime_mock_srv_t *s) {
    memset(s, 0, sizeof(*s));
    s->ctrl_fds[0] = s->ctrl_fds[1] = s->sv[0] = s->sv[1] = -1;
    pthread_mutex_init(&s->mu, NULL);
    if (pipe(s->ctrl_fds) != 0 || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s->sv) != 0) return false;
    fcntl(s->ctrl_fds[0], F_SETFL, O_NONBLOCK);
    s->dpy = wl_display_create();
    if (!s->dpy) return false;
    s->g_comp   = wl_global_create(s->dpy, &wl_compositor_interface, 4, s, im_comp_bind);
    s->g_out    = wl_global_create(s->dpy, &wl_output_interface, 4, s, im_out_bind);
    s->g_seat   = wl_global_create(s->dpy, &wl_seat_interface, 5, s, im_seat_bind);
    s->g_vp     = wl_global_create(s->dpy, &wp_viewporter_interface, 1, s, im_vpmgr_bind);
    s->g_layer  = wl_global_create(s->dpy, &zwlr_layer_shell_v1_interface, 4, s, im_lshell_bind);
    s->g_ti_mgr = wl_global_create(s->dpy, &zwp_text_input_manager_v3_interface, 1, s, im_timgr_bind);
    if (!wl_client_create(s->dpy, s->sv[0])) return false;
    s->sv[0] = -1;
    s->ctrl_src = wl_event_loop_add_fd(wl_display_get_event_loop(s->dpy), s->ctrl_fds[0],
                                       WL_EVENT_READABLE, im_ctrl_cb, s);
    return pthread_create(&s->thread, NULL, im_srv_thread, s) == 0;
}

static void im_srv_stop(ime_mock_srv_t *s) {
    ime_mock_msg_t q;
    memset(&q, 0, sizeof(q));
    q.op = 'Q';
    im_srv_send(s, &q);
    pthread_join(s->thread, NULL);
    if (s->ctrl_src) wl_event_source_remove(s->ctrl_src);
    if (s->g_ti_mgr) wl_global_destroy(s->g_ti_mgr);
    if (s->g_layer)  wl_global_destroy(s->g_layer);
    if (s->g_vp)     wl_global_destroy(s->g_vp);
    if (s->g_seat)   wl_global_destroy(s->g_seat);
    if (s->g_out)    wl_global_destroy(s->g_out);
    if (s->g_comp)   wl_global_destroy(s->g_comp);
    if (s->dpy)      wl_display_destroy(s->dpy);
    if (s->ctrl_fds[0] >= 0) close(s->ctrl_fds[0]);
    if (s->ctrl_fds[1] >= 0) close(s->ctrl_fds[1]);
    if (s->sv[0] >= 0)       close(s->sv[0]);
    if (s->sv[1] >= 0)       close(s->sv[1]);
    pthread_mutex_destroy(&s->mu);
}

static bool im_connect_backend(ime_mock_srv_t *srv, ig_ctx_t **out_ctx, ig_wl_backend_t **out_be, const char *name) {
    if (!im_srv_start(srv)) return false;
    const char *old_dpy = getenv("WAYLAND_DISPLAY");
    if (old_dpy) snprintf(srv->saved_dpy, sizeof(srv->saved_dpy), "%s", old_dpy);
    char fd_str[32];
    snprintf(fd_str, sizeof(fd_str), "%d", srv->sv[1]);
    setenv("WAYLAND_SOCKET", fd_str, 1);
    unsetenv("WAYLAND_DISPLAY");
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t *be = (ig_wl_backend_t *)calloc(1u, sizeof(*be));
    bool ok = ctx && be && ig_wl_backend_init(be, ctx, false, name);
    unsetenv("WAYLAND_SOCKET");
    if (srv->saved_dpy[0]) setenv("WAYLAND_DISPLAY", srv->saved_dpy, 1);
    if (!ok) {
        if (be) free(be);
        if (ctx) ig_ctx_destroy(ctx);
        im_srv_stop(srv);
        return false;
    }
    srv->sv[1] = -1;
    be->vk_headless_fallback = true;
    *out_ctx = ctx;
    *out_be  = be;
    return true;
}

static void im_disconnect_backend(ime_mock_srv_t *srv, ig_ctx_t *ctx, ig_wl_backend_t *be) {
    ig_ctx_destroy(ctx);
    ig_wl_backend_destroy(be);
    free(be);
    im_srv_stop(srv);
}

#endif /* IGNI_TEST_V5_M3_IME_MOCK_H */
