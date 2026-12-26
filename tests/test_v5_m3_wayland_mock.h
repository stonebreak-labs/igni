#ifndef IGNI_TEST_V5_M3_WAYLAND_MOCK_H
#define IGNI_TEST_V5_M3_WAYLAND_MOCK_H

/* In-process mock Wayland server for tests/test_v5_m3_wayland.c
 * Supports per-surface commit/frame tracking, compositor-clamped configure,
 * and holdable xdg_popup.reposition -> repositioned + configure + xdg_surface.configure. */

#define MOCK_MAX_SURFS 8

typedef struct {
    struct wl_resource *surf_res;
    struct wl_resource *pending_cb;
    int                 frame_req_count;
    int                 commit_count;
} mock_surf_rec_t;

typedef struct {
    struct wl_display  *dpy;
    int                 ctrl_fds[2], sv[2];
    pthread_mutex_t     mu;
    pthread_cond_t      cv;
    pthread_t           thread;
    char                saved_dpy[256];
    struct wl_global   *g_comp, *g_out, *g_vp, *g_layer, *g_xdg, *g_dmabuf;
    struct wl_resource *active_dmabuf_fb;
    bool                advertise_dmabuf;
    uint32_t            dmabuf_major, dmabuf_minor;
    int                 dmabuf_bound_count, dmabuf_fb_req_count;
    int                 dmabuf_destroyed_count, dmabuf_fb_destroyed_count;
    int32_t             out_w, out_h;
    uint32_t            next_serial;

    mock_surf_rec_t     surfs[MOCK_MAX_SURFS];
    int                 surf_count;
    struct wl_resource *pending_frame_cb, *last_layer_surf, *last_xdg_surf, *last_xdg_pop;
    bool                last_layer_configured, last_xdg_configured;
    bool                layer_size_dirty;
    bool                auto_reconfigure_layer;
    uint32_t            clamp_max_w, clamp_max_h;

    bool                hold_popup_reposition;
    struct wl_resource *held_pop_res;
    struct wl_resource *held_pop_xdg_surf;
    uint32_t            held_pop_token, held_pop_w, held_pop_h;

    int                 frame_req_count, commit_count, set_size_count, popup_reposition_count, protocol_errors;
    uint32_t            last_set_size_w, last_set_size_h, last_anchor, last_pos_w, last_pos_h;
    int32_t             last_margin_t, last_margin_r, last_margin_b, last_margin_l;
    int32_t             last_vp_w, last_vp_h, last_geom_w, last_geom_h;
} mock_srv_t;

typedef struct { char op; uint32_t arg; uint32_t arg2; } mock_ctrl_msg_t;

static mock_surf_rec_t *mock_find_surf_locked(mock_srv_t *s, struct wl_resource *sr) {
    for (int i = 0; i < s->surf_count; i++) {
        if (s->surfs[i].surf_res == sr) return &s->surfs[i];
    }
    return NULL;
}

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
    pthread_mutex_lock(&s->mu);
    if (s->pending_frame_cb == res) s->pending_frame_cb = NULL;
    for (int i = 0; i < s->surf_count; i++) {
        if (s->surfs[i].pending_cb == res) s->surfs[i].pending_cb = NULL;
    }
    pthread_mutex_unlock(&s->mu);
}

static void mock_surf_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    mock_surf_rec_t *rec = mock_find_surf_locked(s, res);
    if (rec) rec->surf_res = NULL;
    pthread_mutex_unlock(&s->mu);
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
    pthread_mutex_lock(&s->mu);
    s->pending_frame_cb = cr;
    s->frame_req_count++;
    mock_surf_rec_t *rec = mock_find_surf_locked(s, res);
    if (rec) {
        rec->pending_cb = cr;
        rec->frame_req_count++;
    }
    pthread_cond_broadcast(&s->cv);
    pthread_mutex_unlock(&s->mu);
}

static uint32_t mock_apply_clamp(uint32_t v, uint32_t clamp_max) {
    return (clamp_max > 0u && v > clamp_max) ? clamp_max : v;
}

static void mock_surf_commit(struct wl_client *cli, struct wl_resource *res) {
    (void)cli;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    struct wl_resource *send_layer = NULL, *send_xdg = NULL, *send_pop = NULL;
    uint32_t serial = 0u, cw = 0u, ch = 0u;
    pthread_mutex_lock(&s->mu);
    s->commit_count++;
    mock_surf_rec_t *rec = mock_find_surf_locked(s, res);
    if (rec) rec->commit_count++;

    if (s->last_layer_surf && (!s->last_layer_configured || (s->auto_reconfigure_layer && s->layer_size_dirty))) {
        s->last_layer_configured = true;
        s->layer_size_dirty      = false;
        send_layer = s->last_layer_surf;
        serial = ++s->next_serial;
        bool sx = (s->last_anchor & (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT)) == (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT);
        bool sy = (s->last_anchor & (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM)) == (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM);
        cw = (s->last_set_size_w == 0u && sx) ? (uint32_t)(s->out_w - s->last_margin_l - s->last_margin_r) : s->last_set_size_w;
        ch = (s->last_set_size_h == 0u && sy) ? (uint32_t)(s->out_h - s->last_margin_t - s->last_margin_b) : s->last_set_size_h;
        if (cw == 0u) cw = 320u;
        if (ch == 0u) ch = 64u;
        cw = mock_apply_clamp(cw, s->clamp_max_w);
        ch = mock_apply_clamp(ch, s->clamp_max_h);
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
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(r);
    struct wl_resource *sr = wl_resource_create(cli, &wl_surface_interface, 4, id);
    if (!sr) return;
    wl_resource_set_implementation(sr, &k_surf_impl, s, mock_surf_destroy_cb);
    if (s) {
        pthread_mutex_lock(&s->mu);
        if (s->surf_count < MOCK_MAX_SURFS) {
            memset(&s->surfs[s->surf_count], 0, sizeof(s->surfs[s->surf_count]));
            s->surfs[s->surf_count].surf_res = sr;
            s->surf_count++;
        }
        pthread_mutex_unlock(&s->mu);
    }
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
    if (s->last_layer_surf == res) { s->last_layer_surf = NULL; s->last_layer_configured = false; s->layer_size_dirty = false; }
    pthread_mutex_unlock(&s->mu);
}
static int mock_ls_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return 0;
    pthread_mutex_lock(&s->mu);
    if (op == 0u) {
        s->set_size_count++;
        s->last_set_size_w = a[0].u;
        s->last_set_size_h = a[1].u;
        s->layer_size_dirty = true;
    } else if (op == 1u) {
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
            pthread_mutex_lock(&s->mu);
            s->last_layer_surf = ls;
            s->last_layer_configured = false;
            s->layer_size_dirty = false;
            pthread_mutex_unlock(&s->mu);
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
    if (op == 0u) {
        pthread_mutex_lock(&s->mu);
        if (s->last_xdg_pop == res) s->last_xdg_pop = NULL;
        if (s->held_pop_res == res) s->held_pop_res = NULL;
        pthread_mutex_unlock(&s->mu);
        wl_resource_destroy(res);
    } else if (op == 2u && s) {
        uint32_t tok = a[1].u;
        struct wl_resource *xs = NULL;
        uint32_t pw = 0u, ph = 0u, serial = 0u;
        bool hold = false;
        pthread_mutex_lock(&s->mu);
        s->popup_reposition_count++;
        pw   = mock_apply_clamp(s->last_pos_w > 0u ? s->last_pos_w : 320u, s->clamp_max_w);
        ph   = mock_apply_clamp(s->last_pos_h > 0u ? s->last_pos_h : 200u, s->clamp_max_h);
        xs   = s->last_xdg_surf;
        hold = s->hold_popup_reposition;
        if (hold) {
            s->held_pop_res      = res;
            s->held_pop_xdg_surf = xs;
            s->held_pop_token    = tok;
            s->held_pop_w        = pw;
            s->held_pop_h        = ph;
        } else {
            serial = ++s->next_serial;
        }
        pthread_mutex_unlock(&s->mu);
        if (!hold) {
            wl_resource_post_event(res, 2u, tok);
            wl_resource_post_event(res, 0u, 0, 0, (int32_t)pw, (int32_t)ph);
            if (xs) wl_resource_post_event(xs, 0u, serial);
        }
    }
    return 0;
}
static int mock_xsurf_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u) {
        pthread_mutex_lock(&s->mu);
        if (s->last_xdg_surf == res) { s->last_xdg_surf = NULL; s->last_xdg_configured = false; }
        if (s->held_pop_xdg_surf == res) s->held_pop_xdg_surf = NULL;
        pthread_mutex_unlock(&s->mu);
        wl_resource_destroy(res);
    } else if (op == 1u) { struct wl_resource *tp = wl_resource_create(wl_resource_get_client(res), &xdg_toplevel_interface, 3, a[0].n); if (tp) wl_resource_set_dispatcher(tp, mock_top_disp, NULL, s, NULL); }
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

static void mock_dmabuf_fb_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    if (s->active_dmabuf_fb == res) s->active_dmabuf_fb = NULL;
    s->dmabuf_fb_destroyed_count++;
    pthread_mutex_unlock(&s->mu);
}
static int mock_dmabuf_fb_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m; (void)a;
    if (op == 0u) wl_resource_destroy((struct wl_resource *)t);
    return 0;
}
static void mock_dmabuf_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    s->dmabuf_destroyed_count++;
    pthread_mutex_unlock(&s->mu);
}
static int mock_dmabuf_disp(const void *i, void *t, uint32_t op, const struct wl_message *m, union wl_argument *a) {
    (void)i; (void)m;
    struct wl_resource *res = (struct wl_resource *)t;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (op == 0u) {
        wl_resource_destroy(res);
    } else if (op == 2u && s) {
        struct wl_resource *fb = wl_resource_create(wl_resource_get_client(res),
                                                    &zwp_linux_dmabuf_feedback_v1_interface, 4, a[0].n);
        if (fb) {
            wl_resource_set_dispatcher(fb, mock_dmabuf_fb_disp, NULL, s, mock_dmabuf_fb_destroy_cb);
            pthread_mutex_lock(&s->mu);
            s->active_dmabuf_fb = fb;
            s->dmabuf_fb_req_count++;
            uint32_t maj = s->dmabuf_major;
            uint32_t min = s->dmabuf_minor;
            pthread_mutex_unlock(&s->mu);

            int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
            if (fd >= 0) {
                wl_resource_post_event(fb, 1u, fd, 16u); /* format_table */
                close(fd);
            }
            dev_t dev = makedev(maj, min);
            struct wl_array arr;
            wl_array_init(&arr);
            void *p = wl_array_add(&arr, sizeof(dev));
            if (p) memcpy(p, &dev, sizeof(dev));
            wl_resource_post_event(fb, 2u, &arr); /* main_device */
            wl_array_release(&arr);
            wl_resource_post_event(fb, 0u); /* done */
        }
    }
    return 0;
}
static void mock_dmabuf_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    mock_srv_t *s = (mock_srv_t *)data;
    uint32_t bv = ver > 4u ? 4u : ver;
    struct wl_resource *r = wl_resource_create(cli, &zwp_linux_dmabuf_v1_interface, (int)bv, id);
    if (r) {
        wl_resource_set_dispatcher(r, mock_dmabuf_disp, NULL, s, mock_dmabuf_destroy_cb);
        if (s) {
            pthread_mutex_lock(&s->mu);
            s->dmabuf_bound_count++;
            pthread_mutex_unlock(&s->mu);
        }
    }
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
                struct wl_resource *cbs[MOCK_MAX_SURFS];
                int n_cbs = 0;
                pthread_mutex_lock(&s->mu);
                s->pending_frame_cb = NULL;
                for (int i = 0; i < s->surf_count; i++) {
                    if (s->surfs[i].pending_cb) {
                        cbs[n_cbs++] = s->surfs[i].pending_cb;
                        s->surfs[i].pending_cb = NULL;
                    }
                }
                pthread_mutex_unlock(&s->mu);
                for (int i = 0; i < n_cbs; i++) {
                    wl_callback_send_done(cbs[i], msg.arg);
                    wl_resource_destroy(cbs[i]);
                }
            } else if (msg.op == 'R') {
                struct wl_resource *pr_res = NULL, *xs_res = NULL;
                uint32_t tok = 0u, pw = 0u, ph = 0u, serial = 0u;
                pthread_mutex_lock(&s->mu);
                pr_res = s->held_pop_res;
                xs_res = s->held_pop_xdg_surf;
                tok    = s->held_pop_token;
                pw     = s->held_pop_w;
                ph     = s->held_pop_h;
                s->held_pop_res      = NULL;
                s->held_pop_xdg_surf = NULL;
                if (pr_res) serial = ++s->next_serial;
                pthread_mutex_unlock(&s->mu);
                if (pr_res) {
                    wl_resource_post_event(pr_res, 2u, tok);
                    wl_resource_post_event(pr_res, 0u, 0, 0, (int32_t)pw, (int32_t)ph);
                    if (xs_res) wl_resource_post_event(xs_res, 0u, serial);
                }
            } else if (msg.op == 'D') {
                struct wl_resource *fb_res = NULL;
                pthread_mutex_lock(&s->mu);
                fb_res = s->active_dmabuf_fb;
                pthread_mutex_unlock(&s->mu);
                if (fb_res) {
                    dev_t dev = makedev(msg.arg, msg.arg2);
                    struct wl_array arr;
                    wl_array_init(&arr);
                    void *p = wl_array_add(&arr, sizeof(dev));
                    if (p) memcpy(p, &dev, sizeof(dev));
                    wl_resource_post_event(fb_res, 2u, &arr); /* main_device */
                    wl_array_release(&arr);
                    wl_resource_post_event(fb_res, 0u); /* done */
                }
            }
            wl_display_flush_clients(s->dpy);
        }
    }
    return NULL;
}

static bool mock_srv_start_ex(mock_srv_t *s, int32_t out_w, int32_t out_h,
                              bool advertise_dmabuf, uint32_t dmabuf_maj, uint32_t dmabuf_min) {
    memset(s, 0, sizeof(*s));
    s->sv[0] = s->sv[1] = s->ctrl_fds[0] = s->ctrl_fds[1] = -1;
    s->out_w = out_w; s->out_h = out_h;
    s->advertise_dmabuf = advertise_dmabuf;
    s->dmabuf_major = dmabuf_maj;
    s->dmabuf_minor = dmabuf_min;
    pthread_mutex_init(&s->mu, NULL);
    {
        pthread_condattr_t ca;
        pthread_condattr_init(&ca);
        pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
        pthread_cond_init(&s->cv, &ca);
        pthread_condattr_destroy(&ca);
    }
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s->sv) != 0 || pipe(s->ctrl_fds) != 0) return false;
    s->dpy = wl_display_create();
    if (!s->dpy) return false;
    wl_display_init_shm(s->dpy);
    s->g_comp  = wl_global_create(s->dpy, &wl_compositor_interface, 4, s, mock_comp_bind);
    s->g_out   = wl_global_create(s->dpy, &wl_output_interface, 4, s, mock_out_bind);
    s->g_vp    = wl_global_create(s->dpy, &wp_viewporter_interface, 1, s, mock_vpmgr_bind);
    s->g_layer = wl_global_create(s->dpy, &zwlr_layer_shell_v1_interface, 4, s, mock_lshell_bind);
    s->g_xdg   = wl_global_create(s->dpy, &xdg_wm_base_interface, 3, s, mock_xdg_bind);
    if (advertise_dmabuf) {
        s->g_dmabuf = wl_global_create(s->dpy, &zwp_linux_dmabuf_v1_interface, 4, s, mock_dmabuf_bind);
    }
    if (!wl_client_create(s->dpy, s->sv[0])) return false;
    pthread_create(&s->thread, NULL, mock_srv_thread, s);
    const char *old_dpy = getenv("WAYLAND_DISPLAY");
    if (old_dpy) snprintf(s->saved_dpy, sizeof(s->saved_dpy), "%s", old_dpy);
    char fd_str[32]; snprintf(fd_str, sizeof(fd_str), "%d", s->sv[1]);
    setenv("WAYLAND_SOCKET", fd_str, 1); unsetenv("WAYLAND_DISPLAY");
    return true;
}

static bool mock_srv_start(mock_srv_t *s, int32_t out_w, int32_t out_h) {
    return mock_srv_start_ex(s, out_w, out_h, false, 0u, 0u);
}

static void mock_srv_restore_env(mock_srv_t *s) {
    unsetenv("WAYLAND_SOCKET");
    if (s->saved_dpy[0]) setenv("WAYLAND_DISPLAY", s->saved_dpy, 1);
}
static void mock_srv_send(mock_srv_t *s, char op, uint32_t arg) {
    mock_ctrl_msg_t m = { .op = op, .arg = arg, .arg2 = 0u };
    ssize_t nw = write(s->ctrl_fds[1], &m, sizeof(m)); (void)nw;
}
static void mock_srv_send_dmabuf_dev(mock_srv_t *s, uint32_t maj, uint32_t min) {
    mock_ctrl_msg_t m = { .op = 'D', .arg = maj, .arg2 = min };
    ssize_t nw = write(s->ctrl_fds[1], &m, sizeof(m)); (void)nw;
}
static void mock_srv_stop(mock_srv_t *s) {
    mock_srv_send(s, 'Q', 0u);
    pthread_join(s->thread, NULL);
    struct wl_global *gs[6] = { s->g_dmabuf, s->g_xdg, s->g_layer, s->g_vp, s->g_out, s->g_comp };
    for (int i = 0; i < 6; i++) {
        if (gs[i]) wl_global_destroy(gs[i]);
    }
    if (s->dpy) wl_display_destroy(s->dpy);
    for (int i = 0; i < 2; i++) {
        if (s->ctrl_fds[i] >= 0) close(s->ctrl_fds[i]);
    }
    pthread_cond_destroy(&s->cv);
    pthread_mutex_destroy(&s->mu);
}

static bool mock_srv_has_pending_cb_locked(const mock_srv_t *s) {
    for (int i = 0; i < s->surf_count; i++) {
        if (s->surfs[i].pending_cb != NULL) return true;
    }
    return s->pending_frame_cb != NULL;
}

static bool wait_for_frame_req(mock_srv_t *s, int want_min, int timeout_ms) {
    struct timespec dl;
    clock_gettime(CLOCK_MONOTONIC, &dl);
    dl.tv_sec  += timeout_ms / 1000;
    dl.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (dl.tv_nsec >= 1000000000L) {
        dl.tv_sec++;
        dl.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&s->mu);
    while (!(s->frame_req_count >= want_min && mock_srv_has_pending_cb_locked(s))) {
        if (pthread_cond_timedwait(&s->cv, &s->mu, &dl) != 0) break;
    }
    bool ready = (s->frame_req_count >= want_min && mock_srv_has_pending_cb_locked(s));
    pthread_mutex_unlock(&s->mu);
    return ready;
}

static bool connect_mock_backend(mock_srv_t *srv, ig_ctx_t **out_ctx, ig_wl_backend_t **out_be, const char *name) {
    if (!mock_srv_start(srv, 1920, 1080)) return false;
    ig_wl_backend_t *be = (ig_wl_backend_t *)calloc(1u, sizeof(ig_wl_backend_t));
    if (!be) { mock_srv_restore_env(srv); mock_srv_stop(srv); return false; }
    *out_ctx = ig_ctx_create();
    bool ok = ig_wl_backend_init(be, *out_ctx, false, name);
    mock_srv_restore_env(srv);
    if (!ok) { ig_ctx_destroy(*out_ctx); free(be); mock_srv_stop(srv); return false; }
    be->vk_headless_fallback = true;
    *out_be = be;
    return true;
}

static void disconnect_mock_backend(mock_srv_t *srv, ig_ctx_t *ctx, ig_wl_backend_t *be) {
    ig_ctx_destroy(ctx);
    ig_wl_backend_destroy(be);
    free(be);
    mock_srv_stop(srv);
}

#endif /* IGNI_TEST_V5_M3_WAYLAND_MOCK_H */
