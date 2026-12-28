#ifndef IGNI_RESOURCE_VIEW_INTERNAL_H
#define IGNI_RESOURCE_VIEW_INTERNAL_H

/* ==================== 6. IG_RESOURCE_VIEW (Internal Split of ig_resource.c) ==================== */

typedef enum {
    IG_RV_MODE_UNSET   = -1,
    IG_RV_MODE_IDLE    = 0,
    IG_RV_MODE_LOADING = 1,
    IG_RV_MODE_ERROR   = 2,
    IG_RV_MODE_EMPTY   = 3,
    IG_RV_MODE_READY   = 4
} ig_rv_mode_t;

typedef struct {
    ig_alloc_t              alloc;
    ig_ctx_t               *ctx;
    ig_scope_t              owner_scope;
    ig_scope_t              slot_scope;
    ig_scope_t              banner_scope;
    ig_scope_t              refresh_scope;
    ig_node_t               root;
    ig_resource_t          *res;
    ig_res_mount_ready_fn   mount_ready;
    ig_res_mount_loading_fn mount_loading;
    void                   *ud;
    uint32_t                skeleton_lines;
    ig_icon_t               empty_icon;
    ig_transition_kind_t    transition;
    char                   *empty_title;
    char                   *empty_desc;
    char                   *error_title;
    ig_rv_mode_t            cur_mode;
    int32_t                 mounted_data_ver;
    bool                    banner_shown;
    bool                    refresh_shown;
} ig_res_view_rt_t;

static void ig_rv_cleanup(void *ud) {
    ig_res_view_rt_t *rt = (ig_res_view_rt_t *)ud;
    if (!rt) return;
    rt->slot_scope    = IG_SCOPE_NULL;
    rt->banner_scope  = IG_SCOPE_NULL;
    rt->refresh_scope = IG_SCOPE_NULL;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->empty_title);
    ig_mem_free(&a, rt->empty_desc);
    ig_mem_free(&a, rt->error_title);
    ig_mem_free(&a, rt);
}

static void ig_rv_retry_click(ig_ev_t *ev, void *ud) {
    ig_res_view_rt_t *rt = (ig_res_view_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->res) return;
    ig_resource_refetch(ev->ctx, rt->res);
}

static void ig_rv_mount_error_ui(ig_ctx_t *ctx, ig_res_view_rt_t *rt) {
    ig_build_alert(ctx, &(const ig_alert_t){
        .tone     = IG_ALERT_ERROR,
        .title    = rt->error_title ? rt->error_title : "Could not load data",
        .desc_sig = rt->res->error_sig,
    });
    ig_node_t row = ig_build_row(ctx, &(const ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER });
    ig_builder_push(ctx, row);
    ig_build_button_plain_(ctx, &(const ig_btn_t){
        .label = "Retry", .variant = IG_BTN_OUTLINE, .on_click = ig_rv_retry_click, .ud = rt,
    });
    ig_builder_pop(ctx);
}

static void ig_rv_sync_refresh_bar(ig_ctx_t *ctx, ig_res_view_rt_t *rt, bool want_refresh) {
    if (want_refresh == rt->refresh_shown) return;
    if (!want_refresh) {
        if (!ig_scope_is_null(rt->refresh_scope) && ig_scope_is_alive(ctx, rt->refresh_scope)) {
            ig_scope_dispose(ctx, rt->refresh_scope);
        }
        rt->refresh_scope = IG_SCOPE_NULL;
        rt->refresh_shown = false;
        return;
    }
    rt->refresh_scope = ig_scope_create(ctx, rt->owner_scope);
    ig_scope_push(ctx, rt->refresh_scope);
    ig_node_t first = ig_node_first_child(ctx, rt->root);
    ig_node_t bar = ig_build_skeleton(ctx, &(const ig_skeleton_t){
        .kind = IG_SKELETON_RECT, .w = ig_pct(100.0f), .h = ig_px(2.0f),
        .radius_rem = 0.1f, .active_sig = rt->res->loading_sig, .decorative = true,
    });
    if (!ig_node_is_null(bar)) {
        ig_node_set_bg_tok(ctx, bar, IG_TOK_ACCENT);
        ig_node_remove(ctx, bar);
        if (!ig_node_is_null(first)) ig_node_insert_before(ctx, rt->root, bar, first);
        else                         ig_node_append(ctx, rt->root, bar);
        rt->refresh_shown = true;
    }
    ig_scope_pop(ctx);
}

static void ig_rv_sync_banner(ig_ctx_t *ctx, ig_res_view_rt_t *rt, bool want_banner) {
    if (want_banner == rt->banner_shown) return;
    if (!want_banner) {
        if (!ig_scope_is_null(rt->banner_scope) && ig_scope_is_alive(ctx, rt->banner_scope)) {
            ig_scope_dispose(ctx, rt->banner_scope);
        }
        rt->banner_scope = IG_SCOPE_NULL;
        rt->banner_shown = false;
        return;
    }

    rt->banner_scope = ig_scope_create(ctx, rt->owner_scope);
    ig_scope_push(ctx, rt->banner_scope);
    ig_node_t first  = ig_node_first_child(ctx, rt->root);
    ig_node_t banner = ig_node_create(ctx, IG_NODE_BOX);
    if (!ig_node_is_null(banner)) {
        ig_layout_in_t li = ig_layout_in_default();
        li.dir   = IG_DIR_COL;
        li.width = ig_pct(100.0f);
        li.gap_y = ig_rem(0.45f);
        ig_node_set_layout(ctx, banner, &li);
        if (!ig_node_is_null(first)) ig_node_insert_before(ctx, rt->root, banner, first);
        else                         ig_node_append(ctx, rt->root, banner);
        IG_MOUNT(ctx, banner) {
            ig_rv_mount_error_ui(ctx, rt);
        }
        rt->banner_shown = true;
    }
    ig_scope_pop(ctx);
}

static void ig_rv_mount_branch(ig_ctx_t *ctx, ig_res_view_rt_t *rt, ig_rv_mode_t mode) {
    if (mode == IG_RV_MODE_IDLE) return;
    rt->slot_scope = ig_scope_create(ctx, rt->owner_scope);
    ig_scope_push(ctx, rt->slot_scope);
    IG_MOUNT(ctx, rt->root) {
        ig_node_t host = rt->root;
        bool wrap_trans = (rt->transition != IG_TRANS_NONE && mode != IG_RV_MODE_LOADING);
        if (wrap_trans) {
            host = ig_build_box(ctx, &(const ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f),
            });
            ig_builder_push(ctx, host);
        }
        if (mode == IG_RV_MODE_LOADING) {
            if (rt->mount_loading) rt->mount_loading(ctx, rt->ud);
            else ig_build_skeleton(ctx, &(const ig_skeleton_t){
                .kind = IG_SKELETON_TEXT, .lines = rt->skeleton_lines, .w = ig_pct(100.0f),
                .active_sig = rt->res->loading_sig,
            });
        } else if (mode == IG_RV_MODE_ERROR) {
            ig_rv_mount_error_ui(ctx, rt);
        } else if (mode == IG_RV_MODE_EMPTY) {
            ig_build_empty_state(ctx, &(const ig_empty_state_t){
                .icon = rt->empty_icon, .title = rt->empty_title, .description = rt->empty_desc,
            });
        } else if (mode == IG_RV_MODE_READY && rt->mount_ready) {
            rt->mount_ready(ctx, rt->res->data, rt->ud);
        }
        if (wrap_trans) {
            ig_builder_pop(ctx);
            ig_node_enter(ctx, host, rt->transition, 160u);
        }
    }
    ig_scope_pop(ctx);
}

static void ig_rv_sync(ig_ctx_t *ctx, void *ud) {
    ig_res_view_rt_t *rt = (ig_res_view_rt_t *)ud;
    if (!ctx || !rt || !rt->res || rt->res->disposed || !ig_node_is_alive(ctx, rt->root)) return;

    ig_res_state_t st = (ig_res_state_t)ig_sig_get_i32(ctx, rt->res->state_sig);
    (void)ig_sig_get_i32(ctx, rt->res->version_sig);
    bool loading      = ig_sig_get_bool(ctx, rt->res->loading_sig);
    bool has_data     = rt->res->has_data;
    int32_t data_ver  = rt->res->data_ver;

    ig_a11y_set_states(ctx, rt->root, IG_A11Y_STATE_BUSY,
                       loading || st == IG_RES_LOADING || st == IG_RES_REFRESHING);

    ig_rv_mode_t want = IG_RV_MODE_IDLE;
    bool want_banner  = false;
    if (st == IG_RES_IDLE) {
        want = IG_RV_MODE_IDLE;
    } else if (st == IG_RES_LOADING || (!has_data && (loading || st == IG_RES_REFRESHING))) {
        want = IG_RV_MODE_LOADING;
    } else if (st == IG_RES_ERROR && !has_data) {
        want = IG_RV_MODE_ERROR;
    } else if (has_data) {
        bool is_emp = rt->res->is_empty_fn ? rt->res->is_empty_fn(rt->res->data, rt->res->ud) : false;
        want        = is_emp ? IG_RV_MODE_EMPTY : IG_RV_MODE_READY;
        want_banner = (st == IG_RES_ERROR);
    }

    IG_UNTRACK(ctx) {
        /* Anti-flicker law: READY -> REFRESHING and REFRESHING -> ERROR (with preserved data)
         * keep existing mount_ready intact until data_ver actually advances. */
        bool need_remount = (want != rt->cur_mode) ||
                            (want == IG_RV_MODE_READY && data_ver != rt->mounted_data_ver);
        if (need_remount) {
            if (!ig_scope_is_null(rt->slot_scope) && ig_scope_is_alive(ctx, rt->slot_scope)) {
                ig_scope_dispose(ctx, rt->slot_scope);
            }
            rt->slot_scope       = IG_SCOPE_NULL;
            rt->cur_mode         = want;
            rt->mounted_data_ver = data_ver;
            ig_rv_mount_branch(ctx, rt, want);
        }
        ig_rv_sync_refresh_bar(ctx, rt, st == IG_RES_REFRESHING && has_data);
        ig_rv_sync_banner(ctx, rt, want_banner);
    }
}

ig_node_t ig_build_resource_view(ig_ctx_t *ctx, const ig_resource_view_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    ig_len_t w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f);
    ig_len_t h   = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h : ig_auto();
    ig_len_t gap = (spec && ig_len_unit(spec->gap) != IG_LEN_AUTO) ? spec->gap : ig_rem(0.50f);

    ig_node_t root = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_COL, .w = w, .h = h, .gap = gap,
    });
    if (ig_node_is_null(root) || !spec || !spec->resource) { ctx->build_last = root; return root; }

    ig_res_view_rt_t *rt = (ig_res_view_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_res_view_rt_t));
    if (!rt) { ctx->build_last = root; return root; }
    rt->alloc            = ctx->alloc;
    rt->ctx              = ctx;
    rt->owner_scope      = ig_scope_current(ctx);
    rt->slot_scope       = IG_SCOPE_NULL;
    rt->banner_scope     = IG_SCOPE_NULL;
    rt->refresh_scope    = IG_SCOPE_NULL;
    rt->root             = root;
    rt->res              = spec->resource;
    rt->mount_ready      = spec->mount_ready;
    rt->mount_loading    = spec->mount_loading;
    rt->ud               = spec->ud;
    rt->skeleton_lines   = spec->skeleton_lines > 0u ? spec->skeleton_lines : 3u;
    rt->empty_icon       = spec->empty_icon;
    rt->transition       = spec->transition;
    rt->cur_mode         = IG_RV_MODE_UNSET;
    rt->mounted_data_ver = -1;
    if (spec->empty_title && spec->empty_title[0]) rt->empty_title = ig_strdup_alloc(&ctx->alloc, spec->empty_title);
    if (spec->empty_desc  && spec->empty_desc[0])  rt->empty_desc  = ig_strdup_alloc(&ctx->alloc, spec->empty_desc);
    if (spec->error_title && spec->error_title[0]) rt->error_title = ig_strdup_alloc(&ctx->alloc, spec->error_title);

    ig_on_cleanup(ctx, ig_rv_cleanup, rt);
    ig_effect_create(ctx, ig_rv_sync, rt);
    ctx->build_last = root;
    return root;
}

#endif /* IGNI_RESOURCE_VIEW_INTERNAL_H */
