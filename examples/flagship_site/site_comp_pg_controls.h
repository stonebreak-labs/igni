#ifndef IGNI_FLAGSHIP_SITE_COMP_PG_CONTROLS_H
#define IGNI_FLAGSHIP_SITE_COMP_PG_CONTROLS_H

/* ==================== Component Wiki Playgrounds: Pages 0..3 ====================
 *   Page 0 (overview)  : Search + Category Filter + 63-Component Catalog Grid
 *   Page 1 (buttons)   : Button Variants, Circle & Custom-Vector Icon Buttons, 65-Icon Gallery
 *   Page 2 (selection) : Spring Checkbox, Switch, Radio Group, Segmented, Select (0 layout)
 *   Page 3 (sliders)   : Shared f32 Signal Sliders/Meters + IG_SLIDER_SLIM Media Scrub Bar
 */

#include "site_comp_pg_icons.h"

/* ── Page 0 (Overview) ── */
static void cw_mount_pg_overview(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    IG_CARD(&(ig_card_t){
        .title    = "Interactive Component Catalog",
        .subtitle = "Filter all " IG_BENCH_COMPONENT_COUNT_STR " retained components by keyword or category, then click any card for live playgrounds and C11 API docs.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.75f),
    }) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_TEXTFIELD(&(ig_textfield_t){
                .doc         = app->cw_search_doc,
                .value_sig   = app->cw_search_sig,
                .placeholder = "Filter " IG_BENCH_COMPONENT_COUNT_STR " components...",
                .a11y_label  = "Search component catalog",
                .w           = compact ? ig_pct(100.0f) : ig_rem(22.0f),
            });
            ig_node_t clr_btn = IG_BUTTON(&(ig_btn_t){
                .label = "Clear", .a11y_label = "Clear component search filter",
                .icon = IG_ICON_CLOSE, .variant = IG_BTN_SURFACE,
                .on_click = cw_on_clear_search, .ud = app,
            });
            site_btn_borderless(ctx, clr_btn);
        }
        IG_CHIP_FLOW(&(ig_chip_flow_t){
            .labels     = k_cw_cat_labels,
            .count      = CW_CAT_FILTER_COUNT,
            .active_sig = app->cw_cat_filter,
        });
    }

    ig_node_t cat_host = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) });
    ig_alloc_t a = ig_alloc_default();
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
    if (rt) {
        rt->app          = app;
        rt->host         = cat_host;
        rt->parent_scope = ig_scope_current(ctx);
        ig_on_cleanup(ctx, cw_slot_free, rt);
        ig_effect_create(ctx, cw_overview_catalog_sync, rt);
    }
}

/* ── Page 1 (Buttons) ── */
static void cw_mount_pg_buttons(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    ig_ctx_t *_ig_ctx = ctx;

    IG_CARD(&(ig_card_t){
        .title    = "Live Button Playground",
        .subtitle = "Switch variants, toggle icon or disabled state, and click the live button below.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.65f),
    }) {
        IG_CHIP_FLOW(&(ig_chip_flow_t){
            .labels     = k_cw_btn_variants,
            .count      = 6u,
            .active_sig = app->cw_btn_variant,
        });
        IG_ROW(&(ig_row_t){ .gap = ig_rem(1.0f), .align_y = IG_CENTER, .wrap = true }) {
            IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Show Icon", .checked = app->cw_btn_icon });
            IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Disabled",  .checked = app->cw_btn_disabled });
        }
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.95f, 0.80f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.50f },
        }) {
            ig_node_t prev_host = ig_builder_parent(ctx);
            ig_node_t *bg_ud = (ig_node_t *)ig_scope_alloc(ctx, sizeof(ig_node_t));
            if (bg_ud) {
                *bg_ud = prev_host;
                ig_effect_create(ctx, cw_recessed_bg_sync, bg_ud);
            }
            ig_alloc_t a = ig_alloc_default();
            cw_slot_rt_t *rt = (cw_slot_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
            if (rt) {
                rt->app          = app;
                rt->host         = prev_host;
                rt->parent_scope = ig_scope_current(ctx);
                ig_on_cleanup(ctx, cw_slot_free, rt);
                ig_effect_create(ctx, cw_btn_preview_sync, rt);
            }
        }
        IG_TEXT_BIND(app->cw_btn_status, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
    }

    IG_GRID(&(ig_grid_t){
        .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
        .gap  = ig_rem(0.85f),
    }) {
        IG_CARD(&(ig_card_t){ .title = "All Button Variants", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                IG_BUTTON(&(ig_btn_t){ .label = "Solid",    .icon = IG_ICON_ZAP,   .variant = IG_BTN_SOLID,   .on_click = cw_btn_on_preview_click, .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Tinted",   .icon = IG_ICON_PLAY,  .variant = IG_BTN_TINTED,  .on_click = cw_btn_on_preview_click, .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Surface",  .variant = IG_BTN_SURFACE, .on_click = cw_btn_on_preview_click, .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Outline",  .variant = IG_BTN_OUTLINE, .on_click = cw_btn_on_preview_click, .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Ghost",    .variant = IG_BTN_GHOST,   .on_click = cw_btn_on_preview_click, .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Danger",   .icon = IG_ICON_CLOSE, .variant = IG_BTN_DANGER,  .on_click = cw_btn_on_preview_click, .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Disabled", .variant = IG_BTN_SURFACE, .disabled = true });
            }
        }
        IG_CARD(&(ig_card_t){ .title = "Icon Buttons & Badges", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true, .align_y = IG_CENTER }) {
                IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_SEARCH,   .a11y_label = "Search action",   .tooltip = "Solid Icon Button",   .variant = IG_BTN_SOLID,   .on_click = cw_btn_on_icon_action, .ud = app });
                IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_COPY,     .a11y_label = "Copy action",     .tooltip = "Tinted Icon Button",  .variant = IG_BTN_TINTED,  .on_click = cw_btn_on_icon_action, .ud = app });
                IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_SETTINGS, .a11y_label = "Settings action", .tooltip = "Surface Icon Button", .variant = IG_BTN_SURFACE, .on_click = cw_btn_on_icon_action, .ud = app });
                IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_EYE,      .a11y_label = "Inspect action",  .tooltip = "Outline Icon Button", .variant = IG_BTN_OUTLINE, .on_click = cw_btn_on_icon_action, .ud = app });
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.22f), .wrap = true }) {
                IG_BADGE(&(ig_badge_t){ .text = "DEFAULT", .tone = IG_TONE_DEFAULT });
                IG_BADGE(&(ig_badge_t){ .text = "ACCENT",  .tone = IG_TONE_ACCENT });
                IG_BADGE(&(ig_badge_t){ .text = "SUCCESS", .tone = IG_TONE_SUCCESS });
                IG_BADGE(&(ig_badge_t){ .text = "WARNING", .tone = IG_TONE_WARNING });
                IG_BADGE(&(ig_badge_t){ .text = "DANGER",  .tone = IG_TONE_DANGER });
                IG_BADGE(&(ig_badge_t){ .text = "MUTED",   .tone = IG_TONE_MUTED });
            }
        }
    }

    cw_mount_pg_buttons_m2(ctx, app);
}

/* ── Page 2 (Selection Controls) ── */
static void cw_mount_pg_selection(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    ig_ctx_t *_ig_ctx = ctx;
    app->cw_sel_layout_base = ig_layout_stats(ctx).layout_pass_count;

    IG_CARD(&(ig_card_t){
        .title    = "Selection Controls Playground",
        .subtitle = "Toggle any switch, checkbox, radio, segment, or select option — watch Layout passes delta remain 0.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.85f),
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT_BIND(app->cw_sel_readout, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
            });
        }

        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
            .gap  = ig_rem(0.90f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f) }) {
                IG_CHECKBOX(&(ig_checkbox_t){
                    .label = "Spring Checkbox", .sublabel = "Zero-layout spring checkmark",
                    .checked = app->cw_sel_chk, .on_change = cw_sel_on_bool, .ud = app,
                });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label = "Spring Toggle Switch", .sublabel = "144Hz GPU thumb spring",
                    .checked = app->cw_sel_sw, .on_change = cw_sel_on_bool, .ud = app,
                });
                IG_SELECT(&(ig_select_t){
                    .label = "Theme Preset", .options = k_cw_sel_opts, .count = 4u,
                    .selected = app->cw_sel_drop, .on_change = cw_sel_on_idx, .ud = app,
                });
            }
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f) }) {
                IG_TEXT("Radio Group", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                IG_RADIO_GROUP(&(ig_radio_group_t){
                    .options = k_cw_sel_radios, .count = 3u, .selected = app->cw_sel_radio,
                    .horizontal = false, .a11y_label = "Target runtime radio group",
                    .on_change = cw_sel_on_idx, .ud = app,
                });
                IG_TEXT("Segmented Control", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_cw_sel_segs, .count = 3u, .active = app->cw_sel_seg,
                    .a11y_label = "Optical mode segmented control",
                    .on_change = cw_sel_on_idx, .ud = app,
                });
            }
        }
    }
}

/* ── Page 3 Helper: Media & Buffered Scrub Slider (IG_SLIDER_SLIM) ── */
typedef struct {
    ig_sig_t pos_sig;
    ig_sig_t buf_sig;
    ig_sig_t elapsed_sig;
    ig_sig_t status_sig;
    int32_t  commits;
    float    last_input;
    float    last_commit;
} cw_slim_rt_t;

static void cw_slim_fmt_status(ig_ctx_t *ctx, cw_slim_rt_t *rt, const char *phase) {
    float pos = ig_sig_get_f32(ctx, rt->pos_sig);
    float buf = ig_sig_get_f32(ctx, rt->buf_sig);
    int ps = (int)(pos + 0.5f);
    int cs = (int)(rt->last_commit + 0.5f);
    int bp = (int)(buf / 240.0f * 100.0f + 0.5f);
    ig_sig_fmt(ctx, rt->elapsed_sig, "%02d:%02d", ps / 60, ps % 60);
    ig_sig_fmt(ctx, rt->status_sig,
               "%s  |  Live Preview: %02d:%02d  |  Committed Seek: %02d:%02d (%d commits)  |  Buffered: %d%%",
               phase, ps / 60, ps % 60, cs / 60, cs % 60, (int)rt->commits, bp);
}

static void cw_slim_on_input(ig_ctx_t *ctx, float value, void *ud) {
    cw_slim_rt_t *rt = (cw_slim_rt_t *)ud;
    rt->last_input = value;
    cw_slim_fmt_status(ctx, rt, "Scrubbing (.on_input)");
}

static void cw_slim_on_commit(ig_ctx_t *ctx, float value, void *ud) {
    cw_slim_rt_t *rt = (cw_slim_rt_t *)ud;
    rt->last_commit = value;
    rt->commits++;
    cw_slim_fmt_status(ctx, rt, "Seek committed (.on_commit)");
}

static void cw_slim_buf_add(ig_ev_t *ev, void *ud) {
    cw_slim_rt_t *rt = (cw_slim_rt_t *)ud;
    float next = ig_clampf(ig_sig_get_f32(ev->ctx, rt->buf_sig) + 36.0f, 0.0f, 240.0f);
    ig_sig_set_f32(ev->ctx, rt->buf_sig, next);
    cw_slim_fmt_status(ev->ctx, rt, "Buffer advanced");
}

static void cw_slim_buf_reset(ig_ev_t *ev, void *ud) {
    cw_slim_rt_t *rt = (cw_slim_rt_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_sig_set_f32(ev->ctx, rt->pos_sig, 74.0f);
        ig_sig_set_f32(ev->ctx, rt->buf_sig, 168.0f);
    }
    rt->last_input = 74.0f;
    cw_slim_fmt_status(ev->ctx, rt, "Model write (0 user callbacks fired)");
}

static void cw_mount_pg_sliders_slim(ig_ctx_t *ctx) {
    ig_ctx_t *_ig_ctx = ctx;
    cw_slim_rt_t *rt = (cw_slim_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_slim_rt_t));
    if (!rt) return;
    rt->pos_sig     = ig_sig_f32(ctx, 74.0f);
    rt->buf_sig     = ig_sig_f32(ctx, 168.0f);
    rt->elapsed_sig = ig_sig_str(ctx, "01:14");
    rt->status_sig  = ig_sig_str(ctx, "Idle  |  Live Preview: 01:14  |  Committed Seek: 01:14 (0 commits)  |  Buffered: 70%");
    rt->last_input  = 74.0f;
    rt->last_commit = 74.0f;

    IG_CARD(&(ig_card_t){
        .title    = "Media & Buffered Scrub Slider (IG_SLIDER_SLIM)",
        .subtitle = "Label-less inline scrub rail with .buffered_sig fill, .a11y_label decoupling, and user-only .on_input / .on_commit callbacks.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.70f),
    }) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
            IG_TEXT_BIND(rt->elapsed_sig, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .fixed_box = true,
            });
            IG_SLIDER(&(ig_slider_t){
                .variant      = IG_SLIDER_SLIM,
                .a11y_label   = "Media timeline scrub slider",
                .value        = rt->pos_sig,
                .buffered_sig = rt->buf_sig,
                .min_val      = 0.0f,
                .max_val      = 240.0f,
                .step         = 5.0f,
                .w            = ig_grow(1.0f),
                .on_input     = cw_slim_on_input,
                .on_commit    = cw_slim_on_commit,
                .ud           = rt,
            });
            IG_TEXT("04:00", &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY, .no_shrink = true,
            });
        }
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
            IG_BUTTON(&(ig_btn_t){
                .label = "+15% Buffer", .icon = IG_ICON_ZAP, .variant = IG_BTN_TINTED,
                .on_click = cw_slim_buf_add, .ud = rt,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Reset Model Position", .icon = IG_ICON_REPEAT, .variant = IG_BTN_SURFACE,
                .on_click = cw_slim_buf_reset, .ud = rt,
            });
        }
        IG_TEXT_BIND(rt->status_sig, &(ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
        });
    }
}

/* ── Page 3 (Sliders & Progress) ── */
static void cw_mount_pg_sliders(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    ig_ctx_t *_ig_ctx = ctx;

    IG_CARD(&(ig_card_t){
        .title    = "Synchronized Float Signal Playground",
        .subtitle = "All four controls bind to one single reactive f32 signal for 144Hz lockstep updates.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.85f),
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT_BIND(app->cw_sl_readout, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });
        }

        {
            ig_node_t pbtns[5];
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                pbtns[0] = IG_BUTTON(&(ig_btn_t){ .label = "0%",   .a11y_label = "Set shared value to 0 percent",   .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_0,   .ud = app });
                pbtns[1] = IG_BUTTON(&(ig_btn_t){ .label = "25%",  .a11y_label = "Set shared value to 25 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_25,  .ud = app });
                pbtns[2] = IG_BUTTON(&(ig_btn_t){ .label = "50%",  .a11y_label = "Set shared value to 50 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_50,  .ud = app });
                pbtns[3] = IG_BUTTON(&(ig_btn_t){ .label = "75%",  .a11y_label = "Set shared value to 75 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_75,  .ud = app });
                pbtns[4] = IG_BUTTON(&(ig_btn_t){ .label = "100%", .a11y_label = "Set shared value to 100 percent", .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_100, .ud = app });
            }
            ig_alloc_t a = ig_alloc_default();
            cw_sl_presets_rt_t *prt = (cw_sl_presets_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_sl_presets_rt_t));
            if (prt) {
                prt->app = app;
                for (int i = 0; i < 5; i++) {
                    prt->btns[i] = pbtns[i];
                    prt->lbls[i] = ig_node_first_child(ctx, pbtns[i]);
                }
                ig_on_cleanup(ctx, cw_sl_presets_free, prt);
                ig_effect_create(ctx, cw_sl_presets_sync, prt);
            }
        }

        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(14rem, 1fr))",
            .gap  = ig_rem(1.0f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f) }) {
                IG_SLIDER(&(ig_slider_t){
                    .label = "Horizontal Slider", .value = app->cw_sl_val,
                    .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
                });
                IG_PROGRESS_BAR(&(ig_progress_t){
                    .label = "Progress (Accent)", .value = app->cw_sl_val,
                    .tone = IG_TONE_ACCENT, .w = ig_pct(100.0f),
                });
                IG_PROGRESS_BAR(&(ig_progress_t){
                    .label = "Progress (Success)", .value = app->cw_sl_val,
                    .tone = IG_TONE_SUCCESS, .w = ig_pct(100.0f),
                });
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(1.25f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_SLIDER_V(&(ig_slider_v_t){
                    .label = "Vertical", .value = app->cw_sl_val,
                    .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f, .h = ig_rem(8.5f),
                });
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .align_x = IG_CENTER }) {
                    IG_PROGRESS_RING(&(ig_progress_ring_t){
                        .label = "Vector Ring", .value = app->cw_sl_val,
                        .size_rem = 4.6f, .stroke_px = 5.0f, .tone = IG_TONE_ACCENT,
                    });
                    ig_node_t rlbl = IG_TEXT_BIND(app->cw_sl_ring_lbl, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true,
                    });
                    ig_layout_in_t rli = *ig_node_get_layout(ctx, rlbl);
                    rli.min_w = ig_rem(10.5f);
                    ig_node_set_layout(ctx, rlbl, &rli);
                }
            }
        }
    }

    cw_mount_pg_sliders_slim(ctx);
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_PG_CONTROLS_H */
