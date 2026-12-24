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
#include "site_comp_v4_data.h"
#include "site_comp_v4_forms.h"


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
