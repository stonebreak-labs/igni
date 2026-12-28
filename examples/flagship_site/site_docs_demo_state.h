#ifndef IGNI_FLAGSHIP_SITE_DOCS_DEMO_STATE_H
#define IGNI_FLAGSHIP_SITE_DOCS_DEMO_STATE_H

/* Interactive sandbox for Ch. 07: State Management: Single-Source Stores & Wire Sync (#/docs/state-management) */

typedef struct {
    char id_str[24];
    char title[40];
    char artist[32];
    bool liked;
    bool offline;
} doc_state_row_t;

typedef struct {
    site_app_t       *app;
    ig_list_store_t  *queue;
    ig_sig_str_t      active_id;
    ig_sig_str_t      active_title;
    ig_sig_bool_t     active_liked;
    ig_sig_t          like_icon;
    ig_sig_str_t      telemetry;
    ig_action_t      *act_like;
    uint32_t          daemon_ticks;
    uint32_t          row_mounts;
    uint32_t          snap_phase;
} doc_state_rt_t;

typedef struct {
    doc_state_rt_t *rt;
    uint64_t        row_key;
} doc_state_row_ud_t;

static uint64_t doc_state_row_key(const void *elem, void *ud) {
    (void)ud;
    const doc_state_row_t *r = (const doc_state_row_t *)elem;
    return ig_hash_str(r->id_str);
}

static bool doc_state_parse_row(ig_jval_t obj, void *out_elem, void *ud) {
    (void)ud;
    doc_state_row_t *r = (doc_state_row_t *)out_elem;
    memset(r, 0, sizeof(*r));
    if (!ig_json_str(ig_json_get(obj, "id"), r->id_str, sizeof(r->id_str)) || !r->id_str[0]) return false;
    (void)ig_json_str(ig_json_get(obj, "title"), r->title, sizeof(r->title));
    (void)ig_json_str(ig_json_get(obj, "artist"), r->artist, sizeof(r->artist));
    r->liked   = ig_json_bool(ig_json_get(obj, "liked"), false);
    r->offline = ig_json_bool(ig_json_get(obj, "offline"), false);
    return true;
}

static void doc_state_sync_telemetry(ig_ctx_t *ctx, doc_state_rt_t *rt, const char *note) {
    char buf[160];
    snprintf(buf, sizeof(buf), "%s  |  daemon ticks: %u  |  row mounts: %u (0 remounts on edit/reorder)",
             note ? note : "Ready", (unsigned)rt->daemon_ticks, (unsigned)rt->row_mounts);
    ig_set(ctx, rt->telemetry, buf);
}

static void doc_state_apply_snapshot(ig_ctx_t *ctx, doc_state_rt_t *rt, uint32_t phase, const char *note) {
    static const char *const k_snaps[3] = {
        "{\"active_id\":\"trk_1\",\"active_title\":\"Copper Skyline\","
        "\"queue\":["
        "{\"id\":\"trk_1\",\"title\":\"Copper Skyline\",\"artist\":\"Stonebreak Tape\",\"liked\":true,\"offline\":true},"
        "{\"id\":\"trk_2\",\"title\":\"Nocturne Drift\",\"artist\":\"Linear Glass\",\"liked\":false,\"offline\":true},"
        "{\"id\":\"trk_3\",\"title\":\"Subpixel Pulse\",\"artist\":\"Vulcan Choir\",\"liked\":false,\"offline\":false}"
        "]}",
        "{\"active_id\":\"trk_2\",\"active_title\":\"Nocturne Drift (Remaster)\","
        "\"queue\":["
        "{\"id\":\"trk_2\",\"title\":\"Nocturne Drift (Remaster)\",\"artist\":\"Linear Glass\",\"liked\":true,\"offline\":true},"
        "{\"id\":\"trk_1\",\"title\":\"Copper Skyline\",\"artist\":\"Stonebreak Tape\",\"liked\":true,\"offline\":true},"
        "{\"id\":\"trk_3\",\"title\":\"Subpixel Pulse\",\"artist\":\"Vulcan Choir\",\"liked\":false,\"offline\":true}"
        "]}",
        "{\"active_id\":\"trk_3\",\"active_title\":\"Subpixel Pulse (Live)\","
        "\"queue\":["
        "{\"id\":\"trk_3\",\"title\":\"Subpixel Pulse (Live)\",\"artist\":\"Vulcan Choir\",\"liked\":true,\"offline\":true},"
        "{\"id\":\"trk_2\",\"title\":\"Nocturne Drift (Remaster)\",\"artist\":\"Linear Glass\",\"liked\":false,\"offline\":true},"
        "{\"id\":\"trk_1\",\"title\":\"Copper Skyline\",\"artist\":\"Stonebreak Tape\",\"liked\":true,\"offline\":true}"
        "]}"
    };
    ig_jval_t root = ig_json_parse_cstr(k_snaps[phase % 3u]);
    if (!ig_json_is_valid(root)) return;

    BATCH(ctx) {
        ig_sig_sync_str(ctx, rt->active_id, root, "active_id", NULL);
        ig_sig_sync_str(ctx, rt->active_title, root, "active_title", NULL);
        ig_jval_t qarr = ig_json_get(root, "queue");
        if (ig_json_is_valid(qarr)) {
            ig_list_store_reconcile_json(ctx, rt->queue, qarr, doc_state_parse_row, rt);
        }
        const doc_state_row_t *cur = (const doc_state_row_t *)ig_list_store_find(
            rt->queue, ig_hash_str(ig_get(ctx, rt->active_id)), NULL);
        if (cur && !ig_action_pending(ctx, rt->act_like)) {
            ig_set(ctx, rt->active_liked, cur->liked);
        }
        doc_state_sync_telemetry(ctx, rt, note);
    }
}

static void doc_state_on_tick(ig_ev_t *ev, void *ud) {
    doc_state_rt_t *rt = (doc_state_rt_t *)ud;
    if (!rt) return;
    rt->daemon_ticks++;
    rt->snap_phase = (rt->snap_phase + 1u) % 3u;
    ig_action_clear_lease(ev->ctx, rt->act_like);
    doc_state_apply_snapshot(ev->ctx, rt, rt->snap_phase, "Daemon JSON reconciled");
}

static void doc_state_like_exec(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)arg;
    doc_state_rt_t *rt = (doc_state_rt_t *)ud;
    if (!rt) return;
    bool next = !ig_get(ctx, rt->active_liked);
    ig_set(ctx, rt->active_liked, next);
    ig_action_resolve(req);
    doc_state_sync_telemetry(ctx, rt, next ? "Action leased: Favorited" : "Action leased: Cleared");
}

static void doc_state_on_pick_row(ig_ev_t *ev, void *ud) {
    doc_state_row_ud_t *ru = (doc_state_row_ud_t *)ud;
    if (!ru || !ru->rt) return;
    doc_state_rt_t *rt = ru->rt;
    const doc_state_row_t *r = (const doc_state_row_t *)ig_list_store_find(rt->queue, ru->row_key, NULL);
    if (!r) return;
    BATCH(ev->ctx) {
        ig_action_clear_lease(ev->ctx, rt->act_like);
        ig_set(ev->ctx, rt->active_id, r->id_str);
        ig_set(ev->ctx, rt->active_title, r->title);
        ig_set(ev->ctx, rt->active_liked, r->liked);
        doc_state_sync_telemetry(ev->ctx, rt, "Switched active row (0 remounts)");
    }
}

static void doc_state_mount_row(ig_ctx_t *ctx, const ig_store_row_t *row, void *ud) {
    doc_state_rt_t *rt = (doc_state_rt_t *)ud;
    if (!rt || !row) return;
    rt->row_mounts++;

    doc_state_row_ud_t *ru = STATE(ctx, doc_state_row_ud_t);
    ru->rt = rt;
    ru->row_key = row->key;

    ig_sig_t id_s    = ig_store_row_str(ctx, row, offsetof(doc_state_row_t, id_str));
    ig_sig_t title_s = ig_store_row_str(ctx, row, offsetof(doc_state_row_t, title));
    ig_sig_t art_s   = ig_store_row_str(ctx, row, offsetof(doc_state_row_t, artist));
    ig_sig_t off_s   = ig_store_row_bool(ctx, row, offsetof(doc_state_row_t, offline));
    ig_sig_t is_act  = MEMO_EQ_SIG_STR(ctx, id_s, rt->active_id);
    ig_sig_t pin_ico = MEMO_SELECT_I32(ctx, off_s, (int32_t)IG_ICON_PIN_FILL, (int32_t)IG_ICON_PIN);

    VIEW(ctx) {
        BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .gap = rem(0.60f), .align_y = IG_CENTER,
            .pad = pad_xy_rem(0.70f, 0.45f), .radius_rem = 0.50f,
            .bg_tok = IG_TOK_SURFACE_BASE, .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER,
            .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f,
            .active_sig = is_act, .interactive = true,
            .on_click = doc_state_on_pick_row, .ud = ru) {
            ig_node_t ico = ICON(IG_ICON_PIN, .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG);
            ig_bind_icon(ctx, ico, pin_ico);
            BOX(.dir = IG_DIR_COL, .w = grow(1.0f), .min_w = px(0.0f), .gap = rem(0.10f)) {
                TEXT_BIND(title_s, .role = IG_TYPE_BODY, .weight = IG_WEIGHT_MEDIUM,
                          .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS);
                TEXT_BIND(art_s, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                          .overflow = IG_TEXT_ELLIPSIS);
            }
            TEXT_BIND(id_s, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true);
        }
    }
}

static SITE_NOINLINE void doc_mount_demo_state_mgmt(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    VIEW(ctx) {
        doc_state_rt_t *rt = STATE(ctx, doc_state_rt_t);
        rt->app          = app;
        rt->active_id    = SIG_STR(ctx, "trk_1");
        rt->active_title = SIG_STR(ctx, "Copper Skyline");
        rt->active_liked = SIG_BOOL(ctx, true);
        rt->like_icon    = MEMO_SELECT_I32(ctx, rt->active_liked,
                                           (int32_t)IG_ICON_HEART_FILL, (int32_t)IG_ICON_HEART);
        rt->telemetry    = SIG_STR(ctx, "Ready  |  daemon ticks: 0  |  row mounts: 3 (0 remounts on edit/reorder)");
        rt->queue        = ig_list_store_create(ctx, &(ig_list_store_desc_t){
            .elem_size = sizeof(doc_state_row_t),
            .key_fn    = doc_state_row_key,
        });
        rt->act_like = ig_action_create(ctx, &(ig_action_desc_t){
            .run         = doc_state_like_exec,
            .ud          = rt,
            .toast_error = "Favorite toggle failed",
        });

        doc_state_apply_snapshot(ctx, rt, 0u, "Mounted 3 keyed rows");

        TEXT_BIND(rt->telemetry.sig, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG,
                  .wrap = true, .fixed_box = true);

        ROW(.gap = rem(0.55f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .wrap = true, .w = pct(100.0f)) {
            ROW(.gap = rem(0.45f), .align_y = IG_CENTER, .wrap = true) {
                BUTTON(.label = compact ? "Reconcile JSON" : "Simulate Daemon JSON Tick",
                       .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID,
                       .on_click = doc_state_on_tick, .ud = rt);
                ICON_BUTTON(.icon_sig = rt->like_icon, .active_sig = rt->active_liked.sig,
                            .variant = IG_BTN_GHOST, .flat = true, .action = rt->act_like,
                            .a11y_label = "Toggle favorite on active track",
                            .tooltip = "Toggle Favorite (MEMO_SELECT_I32 + IG_ICON_HEART_FILL)");
            }
            TEXT_BIND(rt->active_title.sig, .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                      .fg_tok = IG_TOK_ACCENT_FG, .overflow = IG_TEXT_ELLIPSIS);
        }

        FOR_STORE(.store = rt->queue, .mount_row = doc_state_mount_row, .ud = rt, .gap = rem(0.35f));
    }
}

#endif /* IGNI_FLAGSHIP_SITE_DOCS_DEMO_STATE_H */
