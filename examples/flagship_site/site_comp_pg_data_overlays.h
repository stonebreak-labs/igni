#ifndef IGNI_FLAGSHIP_SITE_COMP_PG_DATA_OVERLAYS_H
#define IGNI_FLAGSHIP_SITE_COMP_PG_DATA_OVERLAYS_H

/* ==================== Component Wiki Playgrounds: Pages 8..11 ====================
 *   Page 8  (data-views)        : KV Row, Sparkline, Table, 100k VList, Tree & Keyed Custom-Row DnD List
 *   Page 9  (overlays-nav)      : Modal, Drawer, Popover, Context Menu, Toasts, Tooltips & DevTools
 *   Page 10 (shader-canvas)     : Pre-Compiled 3-Mode Shader Canvas + Dual-Texture (u_image + u_image_b) Crossfade
 *   Page 11 (shader-playground) : Live Editable GLSL 450 Shader Playground (Chunk-Local WASM)
 */

#include <stdlib.h>

/* ── Page 8 Helper: 64-Bit Keyed Custom-Row IG_DND_LIST ── */
typedef struct {
    uint64_t    key;
    ig_icon_t   icon;
    const char *title;
    const char *subtitle;
    const char *badge;
    ig_tone_t   tone;
} cw_dnd_stage_t;

typedef struct {
    site_app_t    *app;
    cw_dnd_stage_t items[4];
    uint32_t       count;
    ig_sig_t       list_sig;
    ig_sig_t       status_sig;
} cw_dnd_custom_rt_t;

static uint32_t cw_dnd_c_count(void *ud) {
    return ((cw_dnd_custom_rt_t *)ud)->count;
}

static uint64_t cw_dnd_c_key(uint32_t idx, void *ud) {
    cw_dnd_custom_rt_t *rt = (cw_dnd_custom_rt_t *)ud;
    return idx < rt->count ? rt->items[idx].key : 0u;
}

static const char *cw_dnd_c_label(uint32_t idx, void *ud) {
    cw_dnd_custom_rt_t *rt = (cw_dnd_custom_rt_t *)ud;
    return idx < rt->count ? rt->items[idx].title : "Stage";
}

static void cw_dnd_c_mount_row(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                               ig_node_t drag_handle, void *ud) {
    (void)key;
    cw_dnd_custom_rt_t *rt = (cw_dnd_custom_rt_t *)ud;
    uint32_t slot = (uint32_t)ig_sig_get_i32(ctx, index_sig);
    if (slot >= rt->count) slot = 0u;
    const cw_dnd_stage_t *st = &rt->items[slot];

    ig_node_t card = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
                    .pad = ig_pad_xy_rem(0.65f, 0.45f), .w = ig_pct(100.0f) },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.50f, .inner_rim = 0.14f },
    });
    IG_MOUNT(ctx, card) {
        if (!ig_node_is_null(drag_handle)) {
            ig_node_append(ctx, card, drag_handle);
        }
        IG_ICON(st->icon, &(ig_icon_spec_t){ .size_rem = 1.0f, .fg_tok = IG_TOK_ACCENT_FG });
        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_COL, .w = ig_grow(1.0f), .min_w = ig_px(0.0f), .gap = ig_rem(0.08f) } }) {
            IG_TEXT(st->title, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
            IG_TEXT(st->subtitle, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_SECONDARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
        }
        IG_BADGE(&(ig_badge_t){ .text = st->badge, .tone = st->tone });
    }
}

static void cw_dnd_c_on_move(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    cw_dnd_custom_rt_t *rt = (cw_dnd_custom_rt_t *)ud;
    if (!rt || from_idx >= rt->count || to_idx >= rt->count || from_idx == to_idx) return;
    cw_dnd_stage_t moved = rt->items[from_idx];
    if (from_idx < to_idx) {
        memmove(&rt->items[from_idx], &rt->items[from_idx + 1u],
                (size_t)(to_idx - from_idx) * sizeof(cw_dnd_stage_t));
    } else {
        memmove(&rt->items[to_idx + 1u], &rt->items[to_idx],
                (size_t)(from_idx - to_idx) * sizeof(cw_dnd_stage_t));
    }
    rt->items[to_idx] = moved;
    ig_sig_set_i32(ctx, rt->list_sig, ig_sig_get_i32(ctx, rt->list_sig) + 1);
    ig_sig_fmt(ctx, rt->status_sig, "Moved \"%s\" from #%u -> #%u (0 drag layout passes)",
               moved.title, (unsigned)(from_idx + 1u), (unsigned)(to_idx + 1u));
    if (rt->app && rt->app->toasts) {
        char msg[96];
        snprintf(msg, sizeof(msg), "Reordered %s -> #%u", moved.title, (unsigned)(to_idx + 1u));
        ig_toast_push(rt->app->toasts, msg, IG_TONE_ACCENT, 1400u);
    }
}

static void cw_mount_pg_dnd_custom_card(ig_ctx_t *ctx, site_app_t *app) {
    ig_ctx_t *_ig_ctx = ctx;
    cw_dnd_custom_rt_t *rt = (cw_dnd_custom_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_dnd_custom_rt_t));
    if (!rt) return;
    rt->app        = app;
    rt->count      = 4u;
    rt->list_sig   = ig_sig_i32(ctx, 1);
    rt->status_sig = ig_sig_str(ctx, "Drag any row or press Alt+Up / Alt+Down when focused to reorder.");
    rt->items[0]   = (cw_dnd_stage_t){ 101u, IG_ICON_CHECK,    "Static Lint Gate",     "igni lint --strict-hygiene", "0 Err",   IG_TONE_SUCCESS };
    rt->items[1]   = (cw_dnd_stage_t){ 102u, IG_ICON_CPU,      "ASan + UBSan Suite",   "gcc + clang + musl + wasm",  "0 Leaks", IG_TONE_ACCENT  };
    rt->items[2]   = (cw_dnd_stage_t){ 103u, IG_ICON_LAYERS,   "Stress-Text Matrix",   IG_BENCH_MATRIX_CASES_STR "x viewport & DPI", "WCAG AA", IG_TONE_WARNING };
    rt->items[3]   = (cw_dnd_stage_t){ 104u, IG_ICON_SPARKLES, "Vulkan 4x MSAA Diff",  "0.0000% Dark/Light drift",   "144 Hz",  IG_TONE_DEFAULT };

    IG_CARD(&(ig_card_t){
        .title    = "Keyed Custom-Row DnD List",
        .subtitle = "64-bit keyed rows with zero-layout transform shifts, portal-clamped ghost pill, and Alt+Up/Alt+Down reorder.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.55f),
    }) {
        IG_DND_LIST(&(ig_dnd_list_t){
            .list_sig     = rt->list_sig,
            .count_fn     = cw_dnd_c_count,
            .key_fn       = cw_dnd_c_key,
            .label_fn     = cw_dnd_c_label,
            .mount_row    = cw_dnd_c_mount_row,
            .on_move_item = cw_dnd_c_on_move,
            .w            = ig_pct(100.0f),
            .a11y_label   = "Keyed custom-row CI pipeline reorder list",
            .ud           = rt,
        });
        IG_TEXT_BIND(rt->status_sig, &(ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
        });
    }
}

/* ── Page 8 (Data Views) ── */
static void cw_mount_pg_data_views(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    ig_ctx_t *_ig_ctx = ctx;

    IG_GRID(&(ig_grid_t){
        .cols = "repeat(auto-fit, minmax(16rem, 1fr))",
        .gap  = ig_rem(0.85f),
    }) {
        IG_CARD(&(ig_card_t){ .title = "Key-Value Telemetry Rows", .elev = IG_ELEV_1, .gap = ig_rem(0.45f) }) {
            IG_KV_ROW(&(ig_kv_row_t){ .key = "Core WASM",        .value = IG_BENCH_CORE_WASM_PAREN_STR,  .tone = IG_TONE_SUCCESS });
            IG_KV_ROW(&(ig_kv_row_t){ .key = "Signal Flush",     .value = IG_BENCH_PAINT_NS_STR " / op", .tone = IG_TONE_ACCENT });
            IG_KV_ROW(&(ig_kv_row_t){ .key = "100k Virtual List",.value = IG_BENCH_VSCROLL_US_STR,       .tone = IG_TONE_DEFAULT });
            IG_KV_ROW(&(ig_kv_row_t){ .key = "Idle dGPU VRAM",   .value = "0 MiB",                       .tone = IG_TONE_SUCCESS });
        }
        IG_CARD(&(ig_card_t){ .title = "Vector Sparkline", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
            IG_SPARKLINE(&(ig_sparkline_t){
                .samples = app->cw_dv_spark_samples, .count = 16u,
                .version_sig = app->cw_dv_spark_ver, .tone = IG_TONE_ACCENT,
                .area_fill = true, .w = ig_pct(100.0f), .h = ig_rem(5.0f),
                .a11y_label = "Live data views vector sparkline",
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Push Live Sample", .icon = IG_ICON_ZAP,
                .variant = IG_BTN_TINTED, .on_click = cw_dv_on_push_spark, .ud = app,
            });
        }
    }

    IG_CARD(&(ig_card_t){
        .title    = "Sortable Data Table",
        .subtitle = "Click any column header to sort ascending/descending; click a row to select.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.60f),
    }) {
        ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
        ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
        tli.scroll_x = true; tli.clip_overflow = true;
        ig_node_set_layout(ctx, tsc, &tli);
        IG_INTO(tsc) {
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(26.0f) } }) {
                static const ig_table_col_t k_dc[4] = {
                    { "Subsystem", 1.3f, true }, { "Latency", 0.9f, true },
                    { "Memory",    1.0f, true }, { "Status",  0.9f, true },
                };
                static const char *const k_dr[4 * 4] = {
                    "Signal Graph",    IG_BENCH_PAINT_NS_STR,   "SoA flat",   "Verified",
                    "Dirty Layout",    IG_BENCH_SUBTREE_MS_STR, IG_BENCH_SUBTREE_VISITS_STR " visits", "Verified",
                    "Virtual List",    IG_BENCH_VSCROLL_US_STR, "O(visible)", "Verified",
                    "Kawase Backdrop", "0.42 ms",                "Pooled RT",  "Verified",
                };
                IG_TABLE(&(ig_table_t){
                    .cols = k_dc, .col_count = 4u, .cells = k_dr, .row_count = 4u,
                    .selected_row = app->cw_dv_tbl_sel, .sort_col = app->cw_dv_tbl_sort,
                    .sort_asc = app->cw_dv_tbl_asc, .a11y_label = "Sortable subsystem metrics table",
                });
            }
        }
    }

    IG_CARD(&(ig_card_t){
        .title    = "100,000-Row Virtualized List",
        .subtitle = "Scroll through 100,000 rows while Igni mounts only the rows currently on screen.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.55f),
    }) {
        IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(10.5f) } }) {
            (void)ig_build_vlist(ctx, &(ig_vlist_t){
                .total_count    = app->cw_dv_vlist_total,
                .selected_index = app->cw_dv_vlist_sel,
                .row_height_rem = 2.0f,
                .overscan       = 3u,
                .fill           = true,
                .w              = ig_pct(100.0f),
                .a11y_label     = "100,000-row virtualized demo list",
                .key_fn         = cw_dv_vlist_key,
                .mount_row      = cw_dv_vlist_mount_row,
                .ud             = app,
            });
        }
    }

    IG_GRID(&(ig_grid_t){
        .cols = "repeat(auto-fit, minmax(16rem, 1fr))",
        .gap  = ig_rem(0.85f),
    }) {
        IG_CARD(&(ig_card_t){ .title = "Collapsible Tree View", .elev = IG_ELEV_1, .gap = ig_rem(0.50f) }) {
            IG_TREE(&(ig_tree_t){
                .items = app->cw_dv_tree_items, .count = 7u,
                .selected_id = app->cw_dv_tree_sel, .h = ig_rem(10.0f),
                .w = ig_pct(100.0f), .a11y_label = "Component wiki collapsible tree",
            });
        }
        cw_mount_pg_dnd_custom_card(ctx, app);
    }
}

/* ── Page 9 (Overlays & Universal Navigation) ── */
static void cw_mount_pg_overlays(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;

    IG_CARD(&(ig_card_t){
        .title    = "Live Overlay & Universal Navigation Triggers",
        .subtitle = "Trigger every frosted overlay, cascading menu, toast, tooltip, and keyboard nav overlay directly below.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.80f),
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.60f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT_BIND(app->cw_ov_status, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
        }

        IG_TEXT("Layered Surfaces & Menus:", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .wrap = true }) {
            IG_BUTTON(&(ig_btn_t){
                .label = "Open Modal", .a11y_label = "Open Frosted Modal",
                .icon = IG_ICON_WINDOW, .variant = IG_BTN_SOLID,
                .on_click = cw_ov_modal_open, .ud = app,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Side Drawer", .a11y_label = "Toggle Side Drawer",
                .icon = IG_ICON_LAYERS, .variant = IG_BTN_TINTED,
                .on_click = cw_ov_drawer_tog, .ud = app,
            });
            app->cw_ov_pop_anchor = IG_BUTTON(&(ig_btn_t){
                .label = "Open Popover", .a11y_label = "Toggle Anchored Popover",
                .icon = IG_ICON_SPARKLES, .variant = IG_BTN_SURFACE,
                .on_click = cw_ov_popover_tog, .ud = app,
            });
            app->cw_ov_menu_anchor = IG_BUTTON(&(ig_btn_t){
                .label = "Context Menu", .a11y_label = "Open Cascading Context Menu",
                .icon = IG_ICON_MENU, .variant = IG_BTN_OUTLINE,
                .on_click = cw_ov_cmenu_open, .ud = app,
            });
        }

        IG_TEXT("Toasts, Tooltips & Universal DevTools:", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .wrap = true }) {
            ig_node_t tip_btn = IG_BUTTON(&(ig_btn_t){
                .label = "Hover Tooltip", .a11y_label = "Hover for viewport-clamped tooltip",
                .icon = IG_ICON_EYE, .variant = IG_BTN_SURFACE,
                .on_click = cw_ov_toast_ok, .ud = app,
            });
            if (app->tooltips) {
                ig_tooltip_attach(app->tooltips, tip_btn, "Viewport-clamped tooltip (stays inside margins at any DPI)");
            }
            IG_BUTTON(&(ig_btn_t){ .label = "Success Toast", .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_ok,   .ud = app });
            IG_BUTTON(&(ig_btn_t){ .label = "Warn Toast",    .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_warn, .ud = app });
            IG_BUTTON(&(ig_btn_t){ .label = compact ? "Palette" : "Command Palette (Ctrl+K)", .a11y_label = "Open Command Palette",     .icon = IG_ICON_SEARCH, .variant = IG_BTN_TINTED,  .on_click = cw_ov_palette,   .ud = app });
            IG_BUTTON(&(ig_btn_t){ .label = compact ? "Hints"   : "Vimium Hints (Ctrl+J)",    .a11y_label = "Toggle Vimium Hints",      .icon = IG_ICON_ZAP,    .variant = IG_BTN_OUTLINE, .on_click = cw_ov_hints,     .ud = app });
            IG_BUTTON(&(ig_btn_t){ .label = compact ? "Inspect" : "Inspector (Ctrl+Shift+I)", .a11y_label = "Toggle Element Inspector", .icon = IG_ICON_EYE,    .variant = IG_BTN_OUTLINE, .on_click = cw_ov_inspector, .ud = app });
        }
    }

    IG_MODAL(&(ig_modal_t){ .title = "Focus-Trapped Frosted Modal", .open = app->cw_ov_modal }) {
        IG_TEXT("Tab cycles strictly inside this frosted dialog. Press Escape or click Close Modal to restore focus.",
                &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .wrap = true }) {
            IG_BUTTON(&(ig_btn_t){ .label = "Close Modal", .variant = IG_BTN_SOLID,   .on_click = cw_ov_modal_close, .ud = app });
            IG_BUTTON(&(ig_btn_t){ .label = "Push Toast",  .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_ok,    .ud = app });
        }
    }
    IG_DRAWER(&(ig_drawer_t){ .title = "Slide-In Frosted Drawer", .open = app->cw_ov_drawer }) {
        IG_TEXT("Contextual side drawer with Dual Kawase blur, scrim dismiss, and Escape close.",
                &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        IG_BUTTON(&(ig_btn_t){ .label = "Dismiss Drawer", .variant = IG_BTN_SURFACE, .on_click = cw_ov_drawer_tog, .ud = app });
    }
    IG_POPOVER(&(ig_popover_t){ .anchor = app->cw_ov_pop_anchor, .open = app->cw_ov_popover, .a11y_label = "Anchored demo popover" }) {
        IG_TEXT("Anchored popover automatically flips near window edges. Tab through actions or past the last button to continue.",
                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
            IG_BUTTON(&(ig_btn_t){ .label = "Push Toast",    .a11y_label = "Push Popover Toast", .variant = IG_BTN_TINTED, .on_click = cw_ov_toast_ok,    .ud = app });
            IG_BUTTON(&(ig_btn_t){ .label = "Close Popover", .variant = IG_BTN_GHOST,            .on_click = cw_ov_popover_tog, .ud = app });
        }
    }
}

#include "site_comp_pg_shaders.h"

#endif /* IGNI_FLAGSHIP_SITE_COMP_PG_DATA_OVERLAYS_H */
