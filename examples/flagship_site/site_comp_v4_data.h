#ifndef IGNI_FLAGSHIP_SITE_COMP_V4_DATA_H
#define IGNI_FLAGSHIP_SITE_COMP_V4_DATA_H

/* ==================== Page 12: DataGrid & Async Status ==================== */

typedef struct {
    site_app_t     *app;
    ig_data_grid_t *grid;
    ig_sig_t        sort_col;
    ig_sig_t        sort_asc;
    ig_sig_t        sel_row;
    ig_sig_t        data_ver;
    ig_sig_t        status_sig;
    ig_sig_t        anim_sig;
    ig_sig_t        alert_tone_sig;
    ig_sig_t        alert_vis_sig;
    ig_sig_t        empty_status_sig;
    int32_t         reload_count;
    ig_resource_t  *rv_res;
    ig_action_t    *save_act;
    ig_act_req_t    save_req;
    ig_sig_bool_t   rv_fail;
    ig_sig_str_t    rv_query;
    ig_sig_str_t    rv_save_status;
    uint32_t        rv_rev;
} cw_v4_data_rt_t;

static const char *const k_cw_dg_services[8] = {
    "vulkan-compositor", "wayland-seat", "font-atlas-4p", "kawase-blur",
    "signal-graph",      "gap-buffer",   "wasm-bridge",   "audit-engine"
};

static const char *const k_cw_dg_regions[6] = {
    "us-east-1", "us-west-2", "eu-central", "eu-north", "ap-northeast", "ap-south"
};

/* Deterministic O(1) virtual row mapping for 100,000-row sortable DataGrid */
static uint32_t cw_dg_map_row(const cw_v4_data_rt_t *rt, ig_ctx_t *ctx, uint32_t row_idx) {
    int32_t scol = rt ? ig_sig_get_i32(ctx, rt->sort_col) : -1;
    bool    asc  = rt ? ig_sig_get_bool(ctx, rt->sort_asc) : true;
    uint32_t eff = asc ? row_idx : (99999u - row_idx);
    if (scol == 1) {
        /* Group by service name (8 buckets x 12,500 rows) */
        uint32_t bucket = eff / 12500u;
        uint32_t offset = eff % 12500u;
        return offset * 8u + (bucket % 8u);
    }
    if (scol == 2) {
        /* Order by deterministic latency bucket (1.2ms .. 98.7ms) */
        uint32_t base = (eff * 17u) % 100000u;
        return base;
    }
    if (scol == 3) {
        /* Group by region (6 buckets) */
        uint32_t bucket = eff / 16667u;
        uint32_t offset = eff % 16667u;
        return (offset * 6u + (bucket % 6u)) % 100000u;
    }
    return eff;
}

static void cw_dg_cell_text(uint32_t row_index, uint32_t col_index,
                            char *out_buf, size_t out_cap, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    uint32_t rid = (rt && rt->app && rt->app->ctx)
                 ? cw_dg_map_row(rt, rt->app->ctx, row_index) : row_index;
    if (col_index == 0u) {
        snprintf(out_buf, out_cap, "#%06u", (unsigned)(rid + 1u));
    } else if (col_index == 1u) {
        snprintf(out_buf, out_cap, "%s-%02u", k_cw_dg_services[rid % 8u], (unsigned)((rid / 8u) % 32u));
    } else if (col_index == 2u) {
        uint32_t tenth_ms = 12u + ((rid * 37u + 13u) % 975u);
        snprintf(out_buf, out_cap, "%u.%u ms", (unsigned)(tenth_ms / 10u), (unsigned)(tenth_ms % 10u));
    } else {
        snprintf(out_buf, out_cap, "%s", k_cw_dg_regions[rid % 6u]);
    }
}

static void cw_dg_update_status(ig_ctx_t *ctx, cw_v4_data_rt_t *rt) {
    if (!ctx || !rt) return;
    static const char *const k_col_names[4] = { "ID", "Service", "Latency", "Region" };
    int32_t sel  = ig_sig_get_i32(ctx, rt->sel_row);
    int32_t scol = ig_sig_get_i32(ctx, rt->sort_col);
    bool    asc  = ig_sig_get_bool(ctx, rt->sort_asc);
    uint32_t mounted = rt->grid ? ig_data_grid_mounted_count(rt->grid) : 0u;
    char buf[160];
    snprintf(buf, sizeof(buf),
             "Rows: 100,000  |  Pooled live nodes: %u  |  Selected: #%d  |  Sort: %s %s",
             (unsigned)mounted,
             sel >= 0 ? (int)(sel + 1) : 0,
             (scol >= 0 && scol < 4) ? k_col_names[scol] : "Default",
             (scol >= 0 && scol < 4) ? (asc ? "(ASC)" : "(DESC)") : "");
    ig_sig_set_str(ctx, rt->status_sig, buf);
}

static void cw_dg_on_sort(ig_ctx_t *ctx, int32_t col_index, bool ascending, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt) return;
    (void)col_index;
    (void)ascending;
    ig_sig_set_i32(ctx, rt->data_ver, ig_sig_get_i32(ctx, rt->data_ver) + 1);
    cw_dg_update_status(ctx, rt);
}

static void cw_dg_on_select(ig_ctx_t *ctx, int32_t row_index, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt) return;
    (void)row_index;
    cw_dg_update_status(ctx, rt);
}

static void cw_dg_on_resize(ig_ctx_t *ctx, uint32_t col_index, float new_width_rem, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt) return;
    char buf[128];
    snprintf(buf, sizeof(buf), "Resized column %u to %.1f rem (0 row rebuilds)",
             (unsigned)(col_index + 1u), (double)new_width_rem);
    ig_sig_set_str(ctx, rt->status_sig, buf);
}

static void cw_dg_on_jump_mid(ig_ev_t *ev, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt || !rt->grid) return;
    ig_data_grid_scroll_to_row(ev->ctx, rt->grid, 50000u);
    ig_sig_set_i32(ev->ctx, rt->sel_row, 50000);
    cw_dg_update_status(ev->ctx, rt);
}

static void cw_dg_on_jump_end(ig_ev_t *ev, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt || !rt->grid) return;
    ig_data_grid_scroll_to_row(ev->ctx, rt->grid, 99999u);
    ig_sig_set_i32(ev->ctx, rt->sel_row, 99999);
    cw_dg_update_status(ev->ctx, rt);
}

static void cw_dg_on_jump_top(ig_ev_t *ev, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt || !rt->grid) return;
    ig_data_grid_scroll_to_row(ev->ctx, rt->grid, 0u);
    ig_sig_set_i32(ev->ctx, rt->sel_row, 0);
    cw_dg_update_status(ev->ctx, rt);
}

static void cw_alert_on_restore(ig_ev_t *ev, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt) return;
    ig_sig_set_bool(ev->ctx, rt->alert_vis_sig, true);
}

static void cw_alert_mount_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt) return;
    int32_t ti = ig_sig_get_i32(ctx, rt->alert_tone_sig);
    ig_alert_tone_t tone = IG_ALERT_INFO;
    const char *title = "Build queued";
    const char *desc  = "All WASM route chunks built with 0 errors.";
    if (ti == 1) {
        tone  = IG_ALERT_SUCCESS;
        title = "Audit passed";
        desc  = "All sizes, DPI scales, and themes passed cleanly.";
    } else if (ti == 2) {
        tone  = IG_ALERT_WARNING;
        title = "High p99";
        desc  = "Shader scale stepped down to 0.75x on iGPU.";
    } else if (ti == 3) {
        tone  = IG_ALERT_ERROR;
        title = "Host offline";
        desc  = "Stale data stayed visible during the error.";
    }
    IG_MOUNT(ctx, parent) {
        IG_ALERT(&(ig_alert_t){
            .tone        = tone,
            .title       = title,
            .description = desc,
            .visible_sig = rt->alert_vis_sig,
            .dismissible = true,
            .a11y_label  = "Component wiki alert preview",
        });
    }
}

static void cw_empty_on_reload(ig_ev_t *ev, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (!rt) return;
    rt->reload_count++;
    char buf[96];
    snprintf(buf, sizeof(buf), "EmptyState retry action fired (#%d).", rt->reload_count);
    ig_sig_set_str(ev->ctx, rt->empty_status_sig, buf);
    if (rt->app && rt->app->toasts) {
        ig_toast_push(rt->app->toasts, "Triggered EmptyState reload action", IG_TONE_SUCCESS, 1500u);
    }
}

static bool cw_rv_is_empty(const void *data, void *ud) {
    (void)data;
    const cw_v4_data_rt_t *rt = (const cw_v4_data_rt_t *)ud;
    if (!rt || !rt->app || !rt->app->ctx) return false;
    const char *q = ig_get(rt->app->ctx, rt->rv_query);
    return q && q[0] && !site_str_icontains("cluster-ready", q);
}

static void cw_rv_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    if (ig_get(ctx, rt->rv_fail)) {
        ig_resource_reject(req, "Upstream node unavailable (click Retry)");
        return;
    }
    rt->rv_rev++;
    ig_resource_resolve(req, rt, NULL, NULL);
}

static void cw_rv_mount_ready(ig_ctx_t *ctx, void *data, void *ud) {
    (void)data;
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    char rev_s[32];
    snprintf(rev_s, sizeof(rev_s), "Snapshot #%u", (unsigned)rt->rv_rev);
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_KV_ROW(&(ig_kv_row_t){ .key = "cluster-ready", .value = rev_s, .tone = IG_TONE_SUCCESS });
    }
}

static void cw_rv_on_query(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc;
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    ig_resource_refetch(ctx, rt->rv_res);
}

static void cw_rv_on_fail_toggle(ig_ctx_t *ctx, bool on, void *ud) {
    (void)on;
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    ig_resource_refetch(ctx, rt->rv_res);
}

static void cw_save_timer(ig_ctx_t *ctx, void *ud) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    ig_action_resolve(rt->save_req);
    ig_set(ctx, rt->rv_save_status, "Committed single-flight ACTION mutation.");
}

static void cw_save_run(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)arg;
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ud;
    rt->save_req = req;
    ig_set(ctx, rt->rv_save_status, "In flight (duplicate clicks dropped)...");
    ig_timer_after(ctx, 200u, cw_save_timer, rt);
}

static void cw_mount_resource_action_card(ig_ctx_t *ctx, cw_v4_data_rt_t *rt) {
    rt->rv_fail        = ig_tsig_bool(ctx, false);
    rt->rv_query       = ig_tsig_str(ctx, "");
    rt->rv_save_status = ig_tsig_str(ctx, "Single-flight ACTION prevents duplicate clicks and duplicate toasts.");
    rt->rv_res         = ig_resource_create(ctx, &(ig_resource_desc_t){
        .fetch = cw_rv_fetch, .is_empty = cw_rv_is_empty, .ud = rt,
    });
    rt->save_act = IG_ACTION(ctx, &(ig_action_desc_t){
        .policy     = IG_ACT_DROP_WHILE_PENDING,
        .run        = cw_save_run,
        .win        = rt->app ? rt->app->win : IG_WIN_NULL,
        .toast_done = "Snapshot saved",
        .toast_tone = IG_TONE_SUCCESS,
        .ud         = rt,
    });

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_CARD(&(ig_card_t){
            .title    = "ResourceView & Optimistic Action",
            .subtitle = "One-macro IG_RESOURCE_VIEW paired with debounced search and single-flight IG_ACTION.",
            .elev     = IG_ELEV_1,
            .gap      = ig_rem(0.60f),
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER, .wrap = true }) {
                IG_TEXTFIELD(&(ig_textfield_t){
                    .value_sig   = rt->rv_query.sig,
                    .placeholder = "Type 'none' for EmptyState (180 ms debounce)...",
                    .a11y_label  = "Filter ResourceView demo",
                    .w           = ig_rem(16.0f),
                    .debounce_ms = 180u,
                    .on_change   = cw_rv_on_query,
                    .ud          = rt,
                });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label     = "Error State",
                    .checked   = rt->rv_fail.sig,
                    .on_change = cw_rv_on_fail_toggle,
                    .ud        = rt,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label      = "Save Snapshot",
                    .a11y_label = "Trigger single-flight save action",
                    .icon       = IG_ICON_CHECK,
                    .variant    = IG_BTN_SOLID,
                    .action     = rt->save_act,
                });
            }
            IG_TEXT_BIND(rt->rv_save_status.sig, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });
            IG_RESOURCE_VIEW(&(ig_resource_view_t){
                .resource    = rt->rv_res,
                .mount_ready = cw_rv_mount_ready,
                .empty_icon  = IG_ICON_SEARCH,
                .empty_title = "No matching snapshot",
                .empty_desc  = "Clear the debounced filter to restore cluster-ready.",
                .error_title = "ResourceView Error Banner",
                .ud          = rt,
            });
        }
    }
}

static void cw_mount_playground_data_async(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    cw_v4_data_rt_t *rt = (cw_v4_data_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_v4_data_rt_t));
    if (!rt) return;
    rt->app              = app;
    rt->sort_col         = ig_sig_i32(ctx, 0);
    rt->sort_asc         = ig_sig_bool(ctx, true);
    rt->sel_row          = ig_sig_i32(ctx, 0);
    rt->data_ver         = ig_sig_i32(ctx, 1);
    rt->status_sig       = ig_sig_str(ctx, "Rows: 100,000  |  Selected: #1  |  Sort: ID (ASC)");
    rt->anim_sig         = ig_sig_bool(ctx, false);
    rt->alert_tone_sig   = ig_sig_i32(ctx, 0);
    rt->alert_vis_sig    = ig_sig_bool(ctx, true);
    rt->empty_status_sig = ig_sig_str(ctx, "Click Reload Sample below to test the EmptyState action handler.");

    static const ig_data_grid_col_t k_dg_cols[4] = {
        { "ID",      6.8f, 0.0f, 5.2f, 12.0f, IG_TEXT_RIGHT, true, true },
        { "Service", 0.0f, 1.6f, 9.5f, 24.0f, IG_TEXT_LEFT,  true, true },
        { "Latency", 7.8f, 0.0f, 6.2f, 14.0f, IG_TEXT_RIGHT, true, true },
        { "Region",  8.5f, 0.0f, 6.5f, 16.0f, IG_TEXT_LEFT,  true, true },
    };
    static const char *const k_alert_tones[4] = { "Info", "Success", "Warning", "Error" };

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        /* 1. 100,000-Row Virtualized DataGrid */
        IG_CARD(&(ig_card_t){
            .title    = "Live 100,000-Row Virtualized DataGrid",
            .subtitle = "Click any column header to sort ascending/descending, drag header dividers to resize columns, or jump straight to row #50,000 / #100,000 with O(visible) pooled rows.",
            .elev     = IG_ELEV_2,
            .gap      = ig_rem(0.70f),
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT_BIND(rt->status_sig, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Row #1", .a11y_label = "Jump DataGrid to first row",
                        .variant = IG_BTN_SURFACE, .on_click = cw_dg_on_jump_top, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Row #50k", .a11y_label = "Jump DataGrid to row 50000",
                        .variant = IG_BTN_SURFACE, .on_click = cw_dg_on_jump_mid, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Row #100k", .a11y_label = "Jump DataGrid to row 100000",
                        .variant = IG_BTN_TINTED, .on_click = cw_dg_on_jump_end, .ud = rt,
                    });
                }
            }

            ig_data_grid_nodes_t dgn = IG_DATA_GRID(&(ig_data_grid_spec_t){
                .cols           = k_dg_cols,
                .col_count      = 4u,
                .row_count      = 100000u,
                .selected_row   = rt->sel_row,
                .sort_col       = rt->sort_col,
                .sort_asc       = rt->sort_asc,
                .data_version   = rt->data_ver,
                .row_height_rem = 2.25f,
                .h              = ig_rem(compact ? 12.5f : 15.0f),
                .resizable_cols = true,
                .get_cell_text  = cw_dg_cell_text,
                .on_sort        = cw_dg_on_sort,
                .on_select      = cw_dg_on_select,
                .on_col_resize  = cw_dg_on_resize,
                .ud             = rt,
                .a11y_label     = "100k-row cluster latency DataGrid",
            });
            rt->grid = dgn.grid;
            cw_dg_update_status(ctx, rt);
        }

        /* 2. Skeleton, Spinner, Alert & EmptyState */
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_CARD(&(ig_card_t){
                .title    = "Skeleton & Spinner",
                .subtitle = "Pause cleanly at 0% idle CPU when active_sig is false or prefers-reduced-motion is active.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label   = "Animate Shimmer & Spinner",
                    .checked = rt->anim_sig,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                    IG_SKELETON(&(ig_skeleton_t){
                        .kind = IG_SKELETON_CIRCLE, .w = ig_rem(2.75f), .active_sig = rt->anim_sig,
                        .a11y_label = "Avatar skeleton placeholder",
                    });
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_grow(1.0f) } }) {
                        IG_SKELETON(&(ig_skeleton_t){
                            .kind = IG_SKELETON_TEXT, .lines = 3u, .active_sig = rt->anim_sig,
                            .a11y_label = "Paragraph text skeleton placeholder",
                        });
                    }
                }
                IG_SKELETON(&(ig_skeleton_t){
                    .kind = IG_SKELETON_RECT, .w = ig_pct(100.0f), .h = ig_rem(2.5f),
                    .active_sig = rt->anim_sig, .a11y_label = "Card skeleton placeholder",
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(1.0f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_SPINNER(&(ig_spinner_t){
                        .size_rem = 1.6f, .tone = IG_TONE_ACCENT,
                        .label = "Fetching metrics...", .active_sig = rt->anim_sig,
                    });
                    IG_SPINNER(&(ig_spinner_t){
                        .size_rem = 1.4f, .tone = IG_TONE_SUCCESS,
                        .label = "Validating", .active_sig = rt->anim_sig,
                    });
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "Alert & EmptyState",
                .subtitle = "Switch live-region severity tones, dismiss/restore Alert, or trigger EmptyState retry.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_alert_tones, .count = 4u, .active = rt->alert_tone_sig,
                        .a11y_label = "Select Alert tone",
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Restore Alert", .a11y_label = "Restore dismissed alert banner",
                        .variant = IG_BTN_GHOST, .on_click = cw_alert_on_restore, .ud = rt,
                    });
                }
                IG_REACTIVE_SLOT(rt->alert_tone_sig, cw_alert_mount_slot, rt);
                IG_EMPTY_STATE(&(ig_empty_state_t){
                    .icon         = IG_ICON_SEARCH,
                    .title        = "No live traces captured",
                    .description  = "Start a background capture or reload sample spans.",
                    .action_label = "Reload Sample",
                    .action_icon  = IG_ICON_PLAY,
                    .on_action    = cw_empty_on_reload,
                    .ud           = rt,
                    .a11y_label   = "Empty state trace preview",
                });
                IG_TEXT_BIND(rt->empty_status_sig, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        }

        cw_mount_resource_action_card(ctx, rt);
    }
}

/* ==================== Page 13: Forms & Pickers ==================== */
#endif /* IGNI_FLAGSHIP_SITE_COMP_V4_DATA_H */
