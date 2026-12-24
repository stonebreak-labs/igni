#ifndef IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_V4_H
#define IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_V4_H

#include "site_state.h"
#include "site_art_gen.h"

/* ==================== Phase 3B: All 14 New v0.4.0 Component Wiki Playgrounds ====================
 * Modular header included by site_view_components.h:
 *   Page 12 (data-async)    : DataGrid (100k rows, sort + drag-resize), Skeleton, Spinner, Alert, EmptyState
 *   Page 13 (forms-pickers) : FormField (live validation), Combobox (single & multi), NumberInput (scrub),
 *                             DatePicker (Temporal single/range/time), ColorPicker (HSV + hex + swatches)
 *   Page 14 (desktop-media) : MenuBar (File|Edit|View hover-switch), Image (fit + rounded + blur/tint),
 *                             Avatar (GPU image + initials/icon + status), Chart (multi-series line/area/bar)
 */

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
    }
}

/* ==================== Page 13: Forms & Pickers ==================== */

typedef struct {
    site_app_t *app;
    ig_sig_t    slug_sig;
    ig_sig_t    slug_err_sig;
    ig_sig_t    combo_single;
    ig_sig_t    combo_multi_ver;
    bool        combo_flags[6];
    ig_sig_t    combo_status;
    ig_sig_t    num_blur;
    ig_sig_t    num_border;
    ig_sig_t    num_status;
    ig_sig_t    date_single_iso;
    ig_sig_t    date_range_iso;
    ig_sig_t    date_status;
    ig_sig_t    color_sig;
    ig_sig_t    color_status;
    ig_node_t   swatch_box;
    ig_node_t   swatch_txt;
} cw_v4_forms_rt_t;

static const char *const k_cw_backends[6] = {
    "Vulkan 1.3", "WebGPU WGSL", "WebGL2 ES 3.00", "Wayland Native", "Static musl", "Headless Audit"
};

static const char *const k_cw_features[6] = {
    "4x MSAA", "Kawase", "DMA-BUF", "Temporal", "DataGrid", "OLED 4P"
};

static void cw_forms_validate_slug(ig_ctx_t *ctx, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    const char *s = ig_sig_get_str(ctx, rt->slug_sig);
    size_t len = s ? strlen(s) : 0u;
    if (len == 0u) {
        ig_sig_set_str(ctx, rt->slug_err_sig, "Workspace slug is required.");
        return;
    }
    if (len < 3u) {
        ig_sig_set_str(ctx, rt->slug_err_sig, "Must be at least 3 characters.");
        return;
    }
    for (size_t i = 0u; i < len; i++) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
        if (!ok) {
            ig_sig_set_str(ctx, rt->slug_err_sig, "Use lowercase a-z, digits 0-9, or hyphens only.");
            return;
        }
    }
    ig_sig_set_str(ctx, rt->slug_err_sig, "");
}

static void cw_forms_sync_combo_status(ig_ctx_t *ctx, cw_v4_forms_rt_t *rt) {
    if (!rt) return;
    int32_t si = ig_sig_get_i32(ctx, rt->combo_single);
    const char *sname = (si >= 0 && si < 6) ? k_cw_backends[si] : "None";
    uint32_t mcnt = 0u;
    for (uint32_t i = 0u; i < 6u; i++) if (rt->combo_flags[i]) mcnt++;
    char buf[128];
    snprintf(buf, sizeof(buf), "Target: %s  |  Enabled features: %u / 6", sname, (unsigned)mcnt);
    ig_sig_set_str(ctx, rt->combo_status, buf);
}

static void cw_forms_on_combo_single(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)idx;
    cw_forms_sync_combo_status(ctx, (cw_v4_forms_rt_t *)ud);
}

static void cw_forms_on_combo_multi(ig_ctx_t *ctx, const bool *flags, uint32_t count, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    for (uint32_t i = 0u; i < 6u && i < count; i++) rt->combo_flags[i] = flags[i];
    cw_forms_sync_combo_status(ctx, rt);
}

static void cw_forms_sync_num(ig_ctx_t *ctx, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    float b = ig_sig_get_f32(ctx, rt->num_blur);
    float r = ig_sig_get_f32(ctx, rt->num_border);
    char buf[96];
    snprintf(buf, sizeof(buf), "Blur: %.0f px  |  Corner Radius: %.2f rem", (double)b, (double)r);
    ig_sig_set_str(ctx, rt->num_status, buf);
}

static void cw_forms_on_datetime(ig_ctx_t *ctx, ig_plain_datetime_t dt, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    int32_t iso_y = 0;
    uint8_t wk = ig_date_iso_week(dt.date, &iso_y);
    char iso[32] = "";
    ig_datetime_format_iso(dt, false, iso, sizeof(iso));
    char buf[128];
    snprintf(buf, sizeof(buf), "Selected: %s  |  ISO Week %d-W%02u", iso, (int)iso_y, (unsigned)wk);
    ig_sig_set_str(ctx, rt->date_status, buf);
}

static void cw_forms_on_range(ig_ctx_t *ctx, ig_date_range_t range, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    int64_t days = ig_date_days_between(range.start, range.end);
    char s0[16] = "", s1[16] = "";
    ig_date_format_iso(range.start, s0, sizeof(s0));
    ig_date_format_iso(range.end, s1, sizeof(s1));
    char buf[128];
    snprintf(buf, sizeof(buf), "Range: %s .. %s  (%lld days)", s0, s1, (long long)days);
    ig_sig_set_str(ctx, rt->date_status, buf);
}

static void cw_forms_sync_color(ig_ctx_t *ctx, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    ig_rgba_t c = ig_sig_get_rgba(ctx, rt->color_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    char hex[16] = "";
    ig_color_format_hex(c, true, hex, sizeof(hex));
    ig_rgba_t ink = ig_wcag_on_color(c);
    float ratio = ig_wcag_contrast(ink, c);
    char buf[128];
    snprintf(buf, sizeof(buf), "Hex: %s  |  Auto-Ink WCAG Contrast: %.2f:1", hex, (double)ratio);
    ig_sig_set_str(ctx, rt->color_status, buf);
    if (ig_node_is_alive(ctx, rt->swatch_box)) {
        ig_node_set_bg_color(ctx, rt->swatch_box, ig_rgba_a(c, 1.0f));
    }
}

static void cw_mount_playground_forms_pickers(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_v4_forms_rt_t));
    if (!rt) return;
    rt->app             = app;
    rt->slug_sig        = ig_sig_str(ctx, "stonebreak-ui");
    rt->slug_err_sig    = ig_sig_str(ctx, "");
    rt->combo_single    = ig_sig_i32(ctx, 0);
    rt->combo_multi_ver = ig_sig_i32(ctx, 1);
    rt->combo_flags[0]  = true;
    rt->combo_flags[2]  = true;
    rt->combo_flags[4]  = true;
    rt->combo_status    = ig_sig_str(ctx, "Target: Vulkan 1.3  |  Enabled features: 3 / 6");
    rt->num_blur        = ig_sig_f32(ctx, 18.0f);
    rt->num_border      = ig_sig_f32(ctx, 0.65f);
    rt->num_status      = ig_sig_str(ctx, "Blur: 18 px  |  Corner Radius: 0.65 rem");
    rt->date_single_iso = ig_sig_str(ctx, "2026-06-15T09:30");
    rt->date_range_iso  = ig_sig_str(ctx, "2026-06-10..2026-06-24");
    rt->date_status     = ig_sig_str(ctx, "Range: 2026-06-10 .. 2026-06-24  (14 days)");
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    rt->color_sig       = ig_sig_rgba(ctx, tok ? tok->accent : ig_rgba_a(ig_ctx_theme(ctx)->accent, 1.0f));
    rt->color_status    = ig_sig_str(ctx, "");

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        /* 1. FormField + NumberInput */
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_CARD(&(ig_card_t){
                .title    = "FormField (Live Validation)",
                .subtitle = "Type uppercase letters, spaces, or delete below 3 chars to trigger reactive inline error state.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.60f),
            }) {
                IG_FORM_FIELD(&(ig_form_field_t){
                    .label     = "Workspace Slug",
                    .helper    = "Lowercase letters, digits, and hyphens (min 3 chars).",
                    .error_sig = rt->slug_err_sig,
                    .required  = true,
                }) {
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .value_sig   = rt->slug_sig,
                        .placeholder = "stonebreak-ui",
                        .a11y_label  = "Workspace slug input",
                        .w           = ig_pct(100.0f),
                    });
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "NumberInput (Drag-to-Scrub + Units)",
                .subtitle = "Drag horizontally on the label or unit badge, use +/- steppers, or press Up/Down (Shift = 10x).",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.60f),
            }) {
                IG_NUMBER_INPUT(&(ig_number_input_t){
                    .label         = "Backdrop Blur",
                    .unit          = "px",
                    .value         = rt->num_blur,
                    .min_val       = 0.0f,
                    .max_val       = 48.0f,
                    .step          = 1.0f,
                    .precision     = 0,
                    .has_precision = true,
                });
                IG_NUMBER_INPUT(&(ig_number_input_t){
                    .label         = "Corner Radius",
                    .unit          = "rem",
                    .value         = rt->num_border,
                    .min_val       = 0.0f,
                    .max_val       = 2.0f,
                    .step          = 0.05f,
                    .precision     = 2,
                    .has_precision = true,
                });
                IG_TEXT_BIND(rt->num_status, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                });
            }
        }

        /* 2. Combobox (Single & Multi-Select) */
        IG_CARD(&(ig_card_t){
            .title    = "Combobox (Single & Multi-Select Filterable)",
            .subtitle = "Type to filter options live; multi-select renders removable chips and supports Backspace removal.",
            .elev     = IG_ELEV_1,
            .gap      = ig_rem(0.65f),
        }) {
            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(14rem, 1fr))",
                .gap  = ig_rem(0.85f),
            }) {
                IG_COMBOBOX(&(ig_combobox_t){
                    .label       = "Render Backend (Single)",
                    .placeholder = "Filter backends...",
                    .options     = k_cw_backends,
                    .count       = 6u,
                    .selected    = rt->combo_single,
                    .on_change   = cw_forms_on_combo_single,
                    .ud          = rt,
                });
                IG_COMBOBOX(&(ig_combobox_t){
                    .label           = "Pipeline Features (Multi)",
                    .placeholder     = "Add feature...",
                    .options         = k_cw_features,
                    .count           = 6u,
                    .multi           = true,
                    .initial_mask    = (1ull << 0) | (1ull << 2) | (1ull << 4),
                    .selected_flags  = rt->combo_flags,
                    .version_sig     = rt->combo_multi_ver,
                    .on_multi_change = cw_forms_on_combo_multi,
                    .ud              = rt,
                });
            }
            IG_TEXT_BIND(rt->combo_status, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });
        }

        /* 3. DatePicker (Temporal) + ColorPicker (HSV + Hex + Swatches) */
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(15.5rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_CARD(&(ig_card_t){
                .title    = "DatePicker (Pure-C11 Temporal)",
                .subtitle = "Single date + HH:MM time and inclusive range mode with Today jump & ISO 8601 output.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                {
                    ig_node_t dsc1 = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                    ig_layout_in_t dli1 = *ig_node_get_layout(ctx, dsc1);
                    dli1.scroll_x = true; dli1.clip_overflow = true;
                    ig_node_set_layout(ctx, dsc1, &dli1);
                    IG_INTO(dsc1) {
                        IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(14.5f) } }) {
                            IG_DATE_PICKER(&(ig_date_picker_t){
                                .label              = "Deploy Timestamp (Date + Time)",
                                .iso_sig            = rt->date_single_iso,
                                .initial            = ig_plain_date(2026, 6, 15),
                                .today              = ig_plain_date(2026, 6, 15),
                                .show_time          = true,
                                .initial_time       = ig_plain_time(9, 30, 0, 0),
                                .on_datetime_change = cw_forms_on_datetime,
                                .ud                 = rt,
                            });
                        }
                    }
                }
                {
                    ig_node_t dsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                    ig_layout_in_t dli = *ig_node_get_layout(ctx, dsc);
                    dli.scroll_x = true; dli.clip_overflow = true;
                    ig_node_set_layout(ctx, dsc, &dli);
                    IG_INTO(dsc) {
                        IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(19.0f) } }) {
                            IG_DATE_PICKER(&(ig_date_picker_t){
                                .label           = "Release Window (Range Mode)",
                                .iso_sig         = rt->date_range_iso,
                                .initial         = ig_plain_date(2026, 6, 10),
                                .initial_end     = ig_plain_date(2026, 6, 24),
                                .today           = ig_plain_date(2026, 6, 15),
                                .range_mode      = true,
                                .on_range_change = cw_forms_on_range,
                                .ud              = rt,
                            });
                        }
                    }
                }
                IG_TEXT_BIND(rt->date_status, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                });
            }

            IG_CARD(&(ig_card_t){
                .title    = "ColorPicker (HSV Plane + Hex + Swatches)",
                .subtitle = "Drag across the 2D HSV plane, adjust Hue/Alpha, edit #RRGGBBAA hex, or tap any swatch.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_COLOR_PICKER(&(ig_color_picker_t){
                    .color      = rt->color_sig,
                    .show_alpha = true,
                    .a11y_label = "Accent color picker playground",
                });
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.65f),
                                .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.65f, 0.50f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f },
                }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(1.75f), .h = ig_rem(1.75f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.35f },
                    }) { rt->swatch_box = ig_builder_parent(ctx); }
                    rt->swatch_txt = IG_TEXT_BIND(rt->color_status, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                }
            }
        }
    }

    ig_effect_create(ctx, cw_forms_validate_slug, rt);
    ig_effect_create(ctx, cw_forms_sync_num, rt);
    ig_effect_create(ctx, cw_forms_sync_color, rt);
}

/* ==================== Page 14: Desktop Chrome, Media & Charts ==================== */

typedef struct {
    site_app_t *app;
    ig_sig_t    menu_status;
    ig_sig_t    menu_grid_chk;
    ig_sig_t    menu_snap_chk;
    ig_image_t  art_img;
    ig_image_t  avatar_img;
    ig_sig_t    img_fit_sig;
    ig_sig_t    img_round_sig;
    ig_sig_t    img_blur_sig;
    ig_sig_t    img_sat_sig;
    ig_node_t   img_preview_node;
    ig_node_t   img_backdrop_node;
    ig_sig_t    avatar_status_sig;
    ig_sig_t    chart_mode_sig;
    ig_sig_t    chart_ver_sig;
    float       s_vulkan[8];
    float       s_webgpu[8];
    float       s_webgl2[8];
    int32_t     dataset_idx;
} cw_v4_media_rt_t;

static void cw_mb_act(ig_ctx_t *ctx, cw_v4_media_rt_t *rt, const char *msg) {
    if (!rt) return;
    ig_sig_set_str(ctx, rt->menu_status, msg);
    if (rt->app && rt->app->toasts) {
        ig_toast_push(rt->app->toasts, msg, IG_TONE_ACCENT, 1400u);
    }
}

static void cw_mb_new(ig_ctx_t *ctx, void *ud)    { cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, "MenuBar: File > New Project (Ctrl+N)"); }
static void cw_mb_open(ig_ctx_t *ctx, void *ud)   { cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, "MenuBar: File > Open Workspace (Ctrl+O)"); }
static void cw_mb_save(ig_ctx_t *ctx, void *ud)   { cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, "MenuBar: File > Save All (Ctrl+S)"); }
static void cw_mb_undo(ig_ctx_t *ctx, void *ud)   { cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, "MenuBar: Edit > Undo (Ctrl+Z)"); }
static void cw_mb_redo(ig_ctx_t *ctx, void *ud)   { cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, "MenuBar: Edit > Redo (Ctrl+Y)"); }
static void cw_mb_find(ig_ctx_t *ctx, void *ud)   { cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, "MenuBar: Edit > Find in Files (Ctrl+F)"); }
static void cw_mb_reset(ig_ctx_t *ctx, void *ud)  { cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, "MenuBar: View > Reset Zoom (100%)"); }
static void cw_mb_grid(ig_ctx_t *ctx, bool on, void *ud) {
    cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, on ? "MenuBar: View > Show Grid ON" : "MenuBar: View > Show Grid OFF");
}
static void cw_mb_snap(ig_ctx_t *ctx, bool on, void *ud) {
    cw_mb_act(ctx, (cw_v4_media_rt_t *)ud, on ? "MenuBar: View > Snap to Physical Pixel ON" : "MenuBar: View > Snap to Physical Pixel OFF");
}

static void cw_img_sync_effect(ig_ctx_t *ctx, void *ud) {
    cw_v4_media_rt_t *rt = (cw_v4_media_rt_t *)ud;
    if (!rt) return;
    int32_t fi   = ig_sig_get_i32(ctx, rt->img_fit_sig);
    bool    rnd  = ig_sig_get_bool(ctx, rt->img_round_sig);
    float   blur = ig_sig_get_f32(ctx, rt->img_blur_sig);
    float   sat  = ig_sig_get_f32(ctx, rt->img_sat_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);

    ig_image_fit_t fit = (fi == 1) ? IG_FIT_COVER : ((fi == 2) ? IG_FIT_FILL : IG_FIT_CONTAIN);
    if (ig_node_is_alive(ctx, rt->img_preview_node) && tok) {
        ig_node_set_image(ctx, rt->img_preview_node, rt->art_img, ig_rgba(0, 0, 0, 0), fit, false);
        ig_style_t st = *ig_node_get_style(ctx, rt->img_preview_node);
        st.radius = ig_radii_all(ig_rem_px(tok, rnd ? 1.25f : 0.20f));
        ig_node_set_style(ctx, rt->img_preview_node, &st);
    }
    if (ig_node_is_alive(ctx, rt->img_backdrop_node) && tok && th) {
        ig_rgba_t tint = th->is_dark
                       ? ig_rgba_mix(tok->fg_primary, tok->accent, 0.25f)
                       : ig_rgba_mix(tok->surface_card, tok->accent, 0.22f);
        tint.a = th->is_dark ? 0.82f : 0.58f;
        ig_node_set_image_fx(ctx, rt->img_backdrop_node, blur, sat, tint);
    }
}

static void cw_chart_load_dataset(cw_v4_media_rt_t *rt, int32_t idx) {
    static const float k_vk[2][8] = {
        { 1.8f, 1.9f, 2.1f, 1.7f, 1.8f, 2.0f, 1.9f, 1.8f },
        { 2.2f, 2.5f, 2.3f, 2.1f, 2.4f, 2.2f, 2.0f, 1.9f }
    };
    static const float k_wg[2][8] = {
        { 2.6f, 2.9f, 3.1f, 2.8f, 2.7f, 3.2f, 2.9f, 2.8f },
        { 3.1f, 3.6f, 3.4f, 3.0f, 3.3f, 3.5f, 3.2f, 2.9f }
    };
    static const float k_gl[2][8] = {
        { 4.4f, 4.9f, 5.2f, 4.7f, 4.8f, 5.4f, 5.0f, 4.6f },
        { 5.1f, 5.8f, 5.5f, 4.9f, 5.3f, 5.7f, 5.2f, 4.8f }
    };
    int32_t d = idx & 1;
    for (uint32_t i = 0u; i < 8u; i++) {
        rt->s_vulkan[i] = k_vk[d][i];
        rt->s_webgpu[i] = k_wg[d][i];
        rt->s_webgl2[i] = k_gl[d][i];
    }
}

static void cw_chart_on_next_data(ig_ev_t *ev, void *ud) {
    cw_v4_media_rt_t *rt = (cw_v4_media_rt_t *)ud;
    if (!rt) return;
    rt->dataset_idx ^= 1;
    cw_chart_load_dataset(rt, rt->dataset_idx);
    ig_sig_set_i32(ev->ctx, rt->chart_ver_sig, ig_sig_get_i32(ev->ctx, rt->chart_ver_sig) + 1);
}

static void cw_chart_mount_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    cw_v4_media_rt_t *rt = (cw_v4_media_rt_t *)ud;
    if (!rt) return;
    int32_t mi = ig_sig_get_i32(ctx, rt->chart_mode_sig);
    ig_chart_mode_t mode = (mi == 1) ? IG_CHART_AREA : ((mi == 2) ? IG_CHART_BAR : IG_CHART_LINE);
    static const char *const k_x[8] = { "T-7", "T-6", "T-5", "T-4", "T-3", "T-2", "T-1", "Now" };
    ig_chart_series_t series[3] = {
        { "Vulkan 1.3", rt->s_vulkan, 8u, IG_TONE_SUCCESS, ig_rgba(0, 0, 0, 0), false },
        { "WebGPU",     rt->s_webgpu, 8u, IG_TONE_ACCENT,  ig_rgba(0, 0, 0, 0), false },
        { "WebGL2",     rt->s_webgl2, 8u, IG_TONE_WARNING, ig_rgba(0, 0, 0, 0), false },
    };
    IG_MOUNT(ctx, parent) {
        IG_CHART(&(ig_chart_t){
            .title         = "Frame Time Across Backends (hover for crosshair)",
            .series        = series,
            .series_count  = 3u,
            .x_labels      = k_x,
            .x_label_count = 8u,
            .mode          = mode,
            .version_sig   = rt->chart_ver_sig,
            .y_unit        = "ms",
            .fixed_range   = true,
            .y_min         = 0.0f,
            .y_max         = 6.5f,
            .h             = ig_rem(13.5f),
            .a11y_label    = "Multi-series backend frame time chart",
        });
    }
}

static void cw_mount_playground_desktop_media(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    cw_v4_media_rt_t *rt = (cw_v4_media_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_v4_media_rt_t));
    if (!rt) return;
    rt->app               = app;
    rt->menu_status       = ig_sig_str(ctx, "Click File, Edit, or View and sweep horizontally across titles to hover-switch.");
    rt->menu_grid_chk     = ig_sig_bool(ctx, true);
    rt->menu_snap_chk     = ig_sig_bool(ctx, true);
    rt->art_img           = site_art_create_album_cover(ctx, 0);
    rt->avatar_img        = site_art_create_avatar(ctx);
    rt->img_fit_sig       = ig_sig_i32(ctx, 1); /* Cover */
    rt->img_round_sig     = ig_sig_bool(ctx, true);
    rt->img_blur_sig      = ig_sig_f32(ctx, 18.0f);
    rt->img_sat_sig       = ig_sig_f32(ctx, 1.25f);
    rt->avatar_status_sig = ig_sig_i32(ctx, (int32_t)IG_AVATAR_STATUS_ONLINE);
    rt->chart_mode_sig    = ig_sig_i32(ctx, 1); /* Area */
    rt->chart_ver_sig     = ig_sig_i32(ctx, 1);
    cw_chart_load_dataset(rt, 0);

    ig_menubar_item_t file_items[3] = {
        { .label = "New Project", .shortcut = "Ctrl+N", .icon = IG_ICON_FILE,   .on_select = cw_mb_new,  .ud = rt },
        { .label = "Open...",     .shortcut = "Ctrl+O", .icon = IG_ICON_FOLDER, .on_select = cw_mb_open, .ud = rt },
        { .label = "Save All",    .shortcut = "Ctrl+S", .icon = IG_ICON_CHECK,  .on_select = cw_mb_save, .ud = rt },
    };
    ig_menubar_item_t edit_items[4] = {
        { .label = "Undo", .shortcut = "Ctrl+Z", .on_select = cw_mb_undo, .ud = rt },
        { .label = "Redo", .shortcut = "Ctrl+Y", .on_select = cw_mb_redo, .ud = rt },
        { .separator = true },
        { .label = "Find", .shortcut = "Ctrl+F", .icon = IG_ICON_SEARCH, .on_select = cw_mb_find, .ud = rt },
    };
    ig_menubar_item_t view_items[4] = {
        { .label = "Show Grid",      .checkable = true, .checked_sig = rt->menu_grid_chk, .on_toggle = cw_mb_grid, .ud = rt },
        { .label = "Snap to Pixel",  .checkable = true, .checked_sig = rt->menu_snap_chk, .on_toggle = cw_mb_snap, .ud = rt },
        { .separator = true },
        { .label = "Reset Zoom",     .shortcut = "Ctrl+0", .on_select = cw_mb_reset, .ud = rt },
    };
    ig_menubar_menu_t menus[3] = {
        { "File", file_items, 3u },
        { "Edit", edit_items, 4u },
        { "View", view_items, 4u },
    };

    static const char *const k_fit_labels[3]    = { "Contain", "Cover", "Fill" };
    static const char *const k_status_labels[5] = { "None", "Online", "Busy", "Away", "Offline" };
    static const char *const k_chart_modes[3]   = { "Line", "Area", "Bar" };

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        /* 1. MenuBar (File | Edit | View) */
        IG_CARD(&(ig_card_t){
            .title    = "MenuBar (Desktop Hover-Switch)",
            .subtitle = "Open any top-level menu and glide across File, Edit, and View — menus switch smoothly and clamp inside the portal root.",
            .elev     = IG_ELEV_1,
            .gap      = ig_rem(0.60f),
        }) {
            IG_MENU_BAR(&(ig_menubar_t){
                .menus      = menus,
                .menu_count = 3u,
                .a11y_label = "Desktop showcase menu bar",
            });
            IG_TEXT_BIND(rt->menu_status, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });
        }

        /* 2. GPU Image (Fit modes + Rounded Clip + Blurred/Tinted Backdrop) & Avatar */
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(15.5rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_CARD(&(ig_card_t){
                .title    = "Image (GPU Fit Modes & Blurred Backdrop)",
                .subtitle = "Procedural RGBA8 texture uploaded once via ig_image_create_rgba8(); sliders update blur & saturation with 0 layout passes.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_fit_labels, .count = 3u, .active = rt->img_fit_sig,
                        .a11y_label = "Select GPU Image fit mode",
                    });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){
                        .label = "Rounded Clip", .checked = rt->img_round_sig,
                    });
                }

                /* Fit-mode preview stage (wide aspect box demonstrating Contain vs Cover vs Fill) */
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_rem(7.5f), .clip_overflow = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.55f },
                }) {
                    rt->img_preview_node = IG_IMAGE(rt->art_img, &(ig_image_spec_t){
                        .w          = ig_pct(100.0f),
                        .h          = ig_pct(100.0f),
                        .fit        = IG_FIT_COVER,
                        .radius_rem = 1.25f,
                        .alt        = "Procedural nocturnal skyline GPU texture preview",
                    });
                }

                /* Hardware Blurred & Tinted Backdrop Card with legible frosted pill */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f), .h = ig_rem(6.2f), .pad = ig_pad_rem(0.75f),
                                .clip_overflow = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.65f },
                }) {
                    rt->img_backdrop_node = IG_IMAGE(rt->art_img, &(ig_image_spec_t){
                        .w              = ig_pct(100.0f),
                        .h              = ig_pct(100.0f),
                        .fit            = IG_FIT_COVER,
                        .radius_rem     = 0.65f,
                        .dimmed         = true,
                        .blur_px        = 18.0f,
                        .saturation     = 1.25f,
                        .has_saturation = true,
                        .alt            = "Blurred GPU image backdrop",
                    });
                    if (!ig_node_is_null(rt->img_backdrop_node)) {
                        ig_layout_in_t bli = *ig_node_get_layout(ctx, rt->img_backdrop_node);
                        bli.pos     = IG_POS_ABSOLUTE;
                        bli.inset_x = ig_px(0.0f);
                        bli.inset_y = ig_px(0.0f);
                        ig_node_set_layout(ctx, rt->img_backdrop_node, &bli);
                        ig_node_set_pointer_events(ctx, rt->img_backdrop_node, IG_PE_NONE);
                    }
                    IG_BOX(&(ig_box_t){
                        .layout = { .pad = ig_pad_xy_rem(0.85f, 0.45f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .radius_rem = 0.45f, .elev = IG_ELEV_1 },
                    }) {
                        IG_TEXT("Hardware Mip-Blur + Tint Backdrop", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                }

                IG_GRID(&(ig_grid_t){
                    .cols = "repeat(auto-fit, minmax(10rem, 1fr))",
                    .gap  = ig_rem(0.65f),
                }) {
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Blur (px)", .value = rt->img_blur_sig,
                        .min_val = 0.0f, .max_val = 36.0f, .step = 1.0f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Saturation", .value = rt->img_sat_sig,
                        .min_val = 0.0f, .max_val = 2.0f, .step = 0.05f,
                    });
                }
            }

            IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.85f) }) {
                IG_CARD(&(ig_card_t){
                    .title    = "Avatar (GPU Image, Initials/Icon & Status)",
                    .subtitle = "Auto-computes WCAG >= 4.5:1 initials ink and binds presence status dots reactively.",
                    .elev     = IG_ELEV_1,
                    .gap      = ig_rem(0.75f),
                }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.85f), .align_y = IG_CENTER, .wrap = true }) {
                        IG_AVATAR(&(ig_avatar_t){
                            .image      = rt->avatar_img,
                            .name       = "Stonebreak Engineer",
                            .size       = IG_AVATAR_LG,
                            .status_sig = rt->avatar_status_sig,
                        });
                        IG_AVATAR(&(ig_avatar_t){
                            .name       = "Ada Lovelace",
                            .size       = IG_AVATAR_MD,
                            .tone       = IG_TONE_ACCENT,
                            .status_sig = rt->avatar_status_sig,
                        });
                        IG_AVATAR(&(ig_avatar_t){
                            .name         = "Grace Hopper",
                            .size         = IG_AVATAR_MD,
                            .tone         = IG_TONE_SUCCESS,
                            .rounded_rect = true,
                            .status       = IG_AVATAR_STATUS_BUSY,
                        });
                        IG_AVATAR(&(ig_avatar_t){
                            .fallback_icon = IG_ICON_CODE,
                            .size          = IG_AVATAR_SM,
                            .tone          = IG_TONE_WARNING,
                            .status        = IG_AVATAR_STATUS_AWAY,
                            .a11y_label    = "Icon fallback avatar",
                        });
                    }
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                        IG_TEXT("Reactive Presence Status", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        });
                        IG_CHIP_FLOW(&(ig_chip_flow_t){
                            .labels = k_status_labels, .count = 5u, .active_sig = rt->avatar_status_sig,
                        });
                    }
                }
            }
        }

        /* 3. Multi-Series Chart (Line / Area / Bar + Hover Crosshair) */
        IG_CARD(&(ig_card_t){
            .title    = "Chart (Multi-Series 4x MSAA Vector)",
            .subtitle = "Switch Line, Area, or Bar geometry and sweep the pointer across the plot to inspect per-series crosshair readouts.",
            .elev     = IG_ELEV_2,
            .gap      = ig_rem(0.70f),
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_chart_modes, .count = 3u, .active = rt->chart_mode_sig,
                    .a11y_label = "Select Chart rendering mode",
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Toggle Dataset", .icon = IG_ICON_ZAP,
                    .a11y_label = "Switch sample telemetry dataset",
                    .variant = IG_BTN_SURFACE, .on_click = cw_chart_on_next_data, .ud = rt,
                });
            }
            IG_REACTIVE_SLOT(rt->chart_mode_sig, cw_chart_mount_slot, rt);
        }
    }

    ig_effect_create(ctx, cw_img_sync_effect, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_V4_H */
