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
static void cw_on_open_custom_comp_doc(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, (int32_t)site_find_doc_slug("custom-components"));
}
static void cw_on_open_studio_from_cw(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1);
}

static SITE_NOINLINE void cw_mount_pg_overview(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    VIEW(ctx) {
    CARD(
        .title    = SC_GET_ARR(cw_copy)[0],
        .subtitle = SC_GET_ARR(cw_copy)[1],
        .badge    = "C11 SDK",
        .elev     = IG_ELEV_1,
        .gap      = rem(0.65f)
    ) {
        GRID(.cols = "repeat(auto-fit, minmax(13rem, 1fr))", .gap = rem(0.55f)) {
            BOX(.dir = IG_DIR_COL, .gap = rem(0.20f), .pad = pad_xy_rem(0.75f, 0.55f),
                .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f) {
                TEXT("Custom Widgets",
                     .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                     .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                TEXT(SC_GET_ARR(cw_copy)[2],
                     .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            }
            BOX(.dir = IG_DIR_COL, .gap = rem(0.20f), .pad = pad_xy_rem(0.75f, 0.55f),
                .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f) {
                TEXT("Slotted Containers",
                     .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                     .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                TEXT(SC_GET_ARR(cw_copy)[3],
                     .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            }
            BOX(.dir = IG_DIR_COL, .gap = rem(0.20f), .pad = pad_xy_rem(0.75f, 0.55f),
                .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f) {
                TEXT("Composable Behavior",
                     .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                     .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                TEXT(SC_GET_ARR(cw_copy)[4],
                     .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            }
        }
        ROW(.gap = rem(0.50f), .wrap = true, .align_y = IG_CENTER) {
            BUTTON(
                .label      = compact ? "Custom Components Guide" : "Read Custom Components Guide",
                .a11y_label = "Read Custom Components Guide",
                .href       = "#/docs/custom-components",
                .icon       = IG_ICON_LAYERS,
                .variant    = IG_BTN_SOLID,
                .on_click   = cw_on_open_custom_comp_doc,
                .ud         = app
            );
            BUTTON(
                .label      = "Try Live in Studio",
                .a11y_label = "Open Live C11 Studio",
                .href       = "#/studio",
                .icon       = IG_ICON_PLAY,
                .variant    = IG_BTN_SURFACE,
                .on_click   = cw_on_open_studio_from_cw,
                .ud         = app
            );
        }
    }

    CARD(
        .title    = "Interactive Component Catalog",
        .subtitle = SC_GET_ARR(cw_copy)[5],
        .elev     = IG_ELEV_1,
        .gap      = rem(0.75f)
    ) {
        ROW(.gap = rem(0.55f), .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
            TEXTFIELD(
                .doc         = app->cw_search_doc,
                .value_sig   = app->cw_search_sig,
                .placeholder = compact ? "Search widgets..." : "Filter " IG_BENCH_COMPONENT_COUNT_STR " components...",
                .a11y_label  = "Search component catalog",
                .w           = compact ? pct(100.0f) : rem(22.0f)
            );
            ig_node_t clr_btn = BUTTON(
                .label = "Clear", .a11y_label = "Clear component search filter",
                .icon = IG_ICON_CLOSE, .variant = IG_BTN_SURFACE,
                .on_click = cw_on_clear_search, .ud = app
            );
            site_btn_borderless(ctx, clr_btn);
        }
        CHIP_FLOW(
            .labels     = k_cw_cat_labels,
            .count      = CW_CAT_FILTER_COUNT,
            .active_sig = app->cw_cat_filter
        );
    }

    ig_node_t cat_host = ig_build_col(ctx, &(const ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) });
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
}

/* ── Page 1 (Buttons) ── */
static SITE_NOINLINE void cw_mount_pg_buttons(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    VIEW(ctx) {

    CARD(
        .title    = "Live Button Playground",
        .subtitle = "Switch variants, toggle icon or disabled state, and click the live button below.",
        .elev     = IG_ELEV_2,
        .gap      = rem(0.65f)
    ) {
        CHIP_FLOW(
            .labels     = k_cw_btn_variants,
            .count      = 6u,
            .active_sig = app->cw_btn_variant
        );
        ROW(.gap = rem(1.0f), .align_y = IG_CENTER, .wrap = true) {
            TOGGLE_SWITCH(.label = "Show Icon", .checked = app->cw_btn_icon);
            TOGGLE_SWITCH(.label = "Disabled",  .checked = app->cw_btn_disabled);
        }
        BOX(
            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = pad_xy_rem(0.95f, 0.80f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.50f
        ) {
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
        TEXT_BIND(app->cw_btn_status, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
    }

    GRID(
        .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
        .gap  = rem(0.85f)
    ) {
        CARD(.title = "All Button Variants", .elev = IG_ELEV_1, .gap = rem(0.55f)) {
            TEXT("Tactile Elevated (default: shadow + top rim + sheen)", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            ROW(.gap = rem(0.45f), .wrap = true) {
                BUTTON(.label = "Solid",        .icon = IG_ICON_ZAP,      .variant = IG_BTN_SOLID,   .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Solid Accent", .icon = IG_ICON_SPARKLES, .variant = IG_BTN_SOLID,   .tone = IG_TONE_ACCENT, .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Tinted",       .icon = IG_ICON_PLAY,     .variant = IG_BTN_TINTED,  .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Surface",      .variant = IG_BTN_SURFACE, .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Outline",      .variant = IG_BTN_OUTLINE, .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Ghost",        .variant = IG_BTN_GHOST,   .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Danger",       .icon = IG_ICON_CLOSE,    .variant = IG_BTN_DANGER,  .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Disabled",     .variant = IG_BTN_SURFACE, .disabled = true);
            }
            TEXT("Zero-Elevation Flat (.flat = true: no shadow/rim/sheen; hairline on Tinted/active)", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            ROW(.gap = rem(0.45f), .wrap = true) {
                BUTTON(.label = "Flat Tinted",  .icon = IG_ICON_PLAY, .variant = IG_BTN_TINTED,  .flat = true, .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Flat Surface", .variant = IG_BTN_SURFACE, .flat = true, .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Flat Accent",  .variant = IG_BTN_SOLID,   .tone = IG_TONE_ACCENT, .flat = true, .on_click = cw_btn_on_preview_click, .ud = app);
                BUTTON(.label = "Flat Outline", .variant = IG_BTN_OUTLINE, .tone = IG_TONE_ACCENT, .flat = true, .on_click = cw_btn_on_preview_click, .ud = app);
            }
        }
        CARD(.title = "Icon Buttons & Badges", .elev = IG_ELEV_1, .gap = rem(0.55f)) {
            ROW(.gap = rem(0.45f), .wrap = true, .align_y = IG_CENTER) {
                ICON_BUTTON(.icon = IG_ICON_SEARCH,   .a11y_label = "Search action",   .tooltip = "Solid Icon Button",   .variant = IG_BTN_SOLID,   .on_click = cw_btn_on_icon_action, .ud = app);
                ICON_BUTTON(.icon = IG_ICON_COPY,     .a11y_label = "Copy action",     .tooltip = "Tinted Icon Button",  .variant = IG_BTN_TINTED,  .on_click = cw_btn_on_icon_action, .ud = app);
                ICON_BUTTON(.icon = IG_ICON_SETTINGS, .a11y_label = "Settings action", .tooltip = "Surface Icon Button", .variant = IG_BTN_SURFACE, .on_click = cw_btn_on_icon_action, .ud = app);
                ICON_BUTTON(.icon = IG_ICON_EYE,      .a11y_label = "Inspect action",  .tooltip = "Outline Icon Button", .variant = IG_BTN_OUTLINE, .on_click = cw_btn_on_icon_action, .ud = app);
                ICON_BUTTON(.icon = IG_ICON_ZAP,      .a11y_label = "Flat tinted action", .tooltip = "Zero-Elevation Flat Icon Button (.flat = true)", .variant = IG_BTN_TINTED, .flat = true, .on_click = cw_btn_on_icon_action, .ud = app);
            }
            TEXT("Default Badges (subtle top rim + neutral border)", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            ROW(.gap = rem(0.22f), .wrap = true) {
                BADGE(.text = "DEFAULT", .tone = IG_TONE_DEFAULT);
                BADGE(.text = "ACCENT",  .tone = IG_TONE_ACCENT);
                BADGE(.text = "SUCCESS", .tone = IG_TONE_SUCCESS);
                BADGE(.text = "WARNING", .tone = IG_TONE_WARNING);
                BADGE(.text = "DANGER",  .tone = IG_TONE_DANGER);
                BADGE(.text = "MUTED",   .tone = IG_TONE_MUTED);
            }
            TEXT("Zero-Elevation Flat Badges (.flat = true: no rim + tone hairline)", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            ROW(.gap = rem(0.22f), .wrap = true) {
                BADGE(.text = "ACCENT",  .tone = IG_TONE_ACCENT,  .flat = true);
                BADGE(.text = "SUCCESS", .tone = IG_TONE_SUCCESS, .flat = true);
                BADGE(.text = "WARNING", .tone = IG_TONE_WARNING, .flat = true);
                BADGE(.text = "DANGER",  .tone = IG_TONE_DANGER,  .flat = true);
            }
        }
    }

    cw_mount_pg_buttons_m2(ctx, app);
    }
}

/* ── Page 2 (Selection Controls) ── */
static SITE_NOINLINE void cw_mount_pg_selection(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    VIEW(ctx) {
    app->cw_sel_layout_base = ig_layout_stats(ctx).layout_pass_count;

    CARD(
        .title    = "Selection Controls Playground",
        .subtitle = "Toggle any switch, checkbox, radio, segment, or select option — watch Layout passes delta remain 0.",
        .elev     = IG_ELEV_2,
        .gap      = rem(0.85f)
    ) {
        BOX(
            .dir = IG_DIR_COL, .pad = pad_xy_rem(0.85f, 0.65f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            TEXT_BIND(app->cw_sel_readout,
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true
            );
        }

        GRID(
            .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
            .gap  = rem(0.90f)
        ) {
            COL(.gap = rem(0.65f)) {
                CHECKBOX(
                    .label = "Spring Checkbox", .sublabel = "Zero-layout spring checkmark",
                    .checked = app->cw_sel_chk, .on_change = cw_sel_on_bool, .ud = app
                );
                TOGGLE_SWITCH(
                    .label = "Spring Toggle Switch", .sublabel = "144Hz GPU thumb spring",
                    .checked = app->cw_sel_sw, .on_change = cw_sel_on_bool, .ud = app
                );
                SELECT(
                    .label = "Theme Preset", .options = k_cw_sel_opts, .count = 4u,
                    .selected = app->cw_sel_drop, .on_change = cw_sel_on_idx, .ud = app
                );
            }
            COL(.gap = rem(0.75f)) {
                TEXT("Radio Group", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);
                RADIO_GROUP(
                    .options = k_cw_sel_radios, .count = 3u, .selected = app->cw_sel_radio,
                    .horizontal = false, .a11y_label = "Target runtime radio group",
                    .on_change = cw_sel_on_idx, .ud = app
                );
                TEXT("Segmented Control", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);
                SEGMENTED(
                    .labels = k_cw_sel_segs, .count = 3u, .active = app->cw_sel_seg,
                    .a11y_label = "Optical mode segmented control",
                    .on_change = cw_sel_on_idx, .ud = app
                );
            }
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
    VIEW(ctx) {
    cw_slim_rt_t *rt = (cw_slim_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_slim_rt_t));
    if (!rt) return;
    rt->pos_sig     = ig_sig_f32(ctx, 74.0f);
    rt->buf_sig     = ig_sig_f32(ctx, 168.0f);
    rt->elapsed_sig = ig_sig_str(ctx, "01:14");
    rt->status_sig  = ig_sig_str(ctx, "Idle  |  Live Preview: 01:14  |  Committed Seek: 01:14 (0 commits)  |  Buffered: 70%");
    rt->last_input  = 74.0f;
    rt->last_commit = 74.0f;

    CARD(
        .title    = "Media & Buffered Scrub Slider (IG_SLIDER_SLIM)",
        .subtitle = SC_GET_ARR(cw_copy)[45],
        .elev     = IG_ELEV_1,
        .gap      = rem(0.70f)
    ) {
        ROW(.gap = rem(0.65f), .align_y = IG_CENTER, .w = pct(100.0f)) {
            TEXT_BIND(rt->elapsed_sig,
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .fixed_box = true
            );
            SLIDER(
                .variant      = IG_SLIDER_SLIM,
                .a11y_label   = "Media timeline scrub slider",
                .value        = rt->pos_sig,
                .buffered_sig = rt->buf_sig,
                .min_val      = 0.0f,
                .max_val      = 240.0f,
                .step         = 5.0f,
                .w            = grow(1.0f),
                .on_input     = cw_slim_on_input,
                .on_commit    = cw_slim_on_commit,
                .ud           = rt
            );
            TEXT("04:00",
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY, .no_shrink = true
            );
        }
        ROW(.gap = rem(0.45f), .wrap = true) {
            BUTTON(
                .label = "+15% Buffer", .icon = IG_ICON_ZAP, .variant = IG_BTN_TINTED,
                .on_click = cw_slim_buf_add, .ud = rt
            );
            BUTTON(
                .label = "Reset Model Position", .icon = IG_ICON_REPEAT, .variant = IG_BTN_SURFACE,
                .on_click = cw_slim_buf_reset, .ud = rt
            );
        }
        TEXT_BIND(rt->status_sig,
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
        );
    }
    }
}

/* ── Page 3 (Sliders & Progress) ── */
static SITE_NOINLINE void cw_mount_pg_sliders(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    VIEW(ctx) {

    CARD(
        .title    = "Synchronized Float Signal Playground",
        .subtitle = "All four controls bind to one single reactive f32 signal for 144Hz lockstep updates.",
        .elev     = IG_ELEV_2,
        .gap      = rem(0.85f)
    ) {
        BOX(
            .dir = IG_DIR_COL, .pad = pad_xy_rem(0.85f, 0.65f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            TEXT_BIND(app->cw_sl_readout,
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
            );
        }

        {
            ig_node_t pbtns[5];
            ROW(.gap = rem(0.45f), .wrap = true) {
                pbtns[0] = BUTTON(.label = "0%",   .a11y_label = "Set shared value to 0 percent",   .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_0,   .ud = app);
                pbtns[1] = BUTTON(.label = "25%",  .a11y_label = "Set shared value to 25 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_25,  .ud = app);
                pbtns[2] = BUTTON(.label = "50%",  .a11y_label = "Set shared value to 50 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_50,  .ud = app);
                pbtns[3] = BUTTON(.label = "75%",  .a11y_label = "Set shared value to 75 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_75,  .ud = app);
                pbtns[4] = BUTTON(.label = "100%", .a11y_label = "Set shared value to 100 percent", .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_100, .ud = app);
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

        GRID(
            .cols = "repeat(auto-fit, minmax(14rem, 1fr))",
            .gap  = rem(1.0f)
        ) {
            COL(.gap = rem(0.75f)) {
                SLIDER(
                    .label = "Horizontal Slider", .value = app->cw_sl_val,
                    .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f
                );
                PROGRESS_BAR(
                    .label = "Progress (Accent)", .value = app->cw_sl_val,
                    .tone = IG_TONE_ACCENT, .w = pct(100.0f)
                );
                PROGRESS_BAR(
                    .label = "Progress (Success)", .value = app->cw_sl_val,
                    .tone = IG_TONE_SUCCESS, .w = pct(100.0f)
                );
            }
            ROW(.gap = rem(1.25f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
                SLIDER_V(
                    .label = "Vertical", .value = app->cw_sl_val,
                    .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f, .h = rem(8.5f)
                );
                COL(.gap = rem(0.45f), .align_x = IG_CENTER) {
                    PROGRESS_RING(
                        .label = "Vector Ring", .value = app->cw_sl_val,
                        .size_rem = 4.6f, .stroke_px = 5.0f, .tone = IG_TONE_ACCENT
                    );
                    ig_node_t rlbl = TEXT_BIND(app->cw_sl_ring_lbl,
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true
                    );
                    ig_layout_in_t rli = *ig_node_get_layout(ctx, rlbl);
                    rli.min_w = ig_rem(10.5f);
                    ig_node_set_layout(ctx, rlbl, &rli);
                }
            }
        }
    }

    cw_mount_pg_sliders_slim(ctx);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_PG_CONTROLS_H */
