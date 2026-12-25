#ifndef IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_H
#define IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_music_viz.h"
#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT) && !defined(IG_WASM_CHUNK_V5_COMP)
#include "site_view_components_v4.h"
#endif
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_AI_CHAT)
#include "site_comp_ai.h"
#endif

#include "site_comp_helpers.h"
#include "site_comp_playground.h"


typedef struct {
    site_app_t *app;
    ig_node_t   scroll_node;
    bool        is_compact;
} cw_page_bp_rt_t;

static void cw_page_bp_effect(ig_ctx_t *ctx, void *ud) {
    cw_page_bp_rt_t *rt = (cw_page_bp_rt_t *)ud;
    if (!rt || !rt->app || !ig_node_is_alive(ctx, rt->scroll_node)) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool compact = (ig_node_breakpoint(ctx, rt->scroll_node) <= IG_BP_SM);
    if (compact == rt->is_compact) return;
    rt->is_compact = compact;
    ig_layout_in_t sli = *ig_node_get_layout(ctx, rt->scroll_node);
    sli.pad = compact ? ig_pad_trbl_rem(0.75f, 0.45f, 1.5f, 0.45f)
                      : ig_pad_trbl_rem(0.25f, 1.25f, 2.0f, 1.25f);
    ig_node_set_layout(ctx, rt->scroll_node, &sli);
}

typedef struct {
    site_app_t *app;
    ig_node_t  btn;
} cw_cat_btn_rt_t;

static void cw_cat_btn_sync(ig_ctx_t *ctx, void *ud) {
    cw_cat_btn_rt_t *rt = (cw_cat_btn_rt_t *)ud;
    if (!rt || !rt->app || !ig_node_is_alive(ctx, rt->btn)) return;
    bool open = ig_sig_get_bool(ctx, rt->app->comp_sidebar_sig);
    ig_node_set_display(ctx, rt->btn, open ? IG_DISPLAY_NONE : IG_DISPLAY_FLEX);
}

/* ── Mount One Component Wiki Page (Header + Playground + C11 Snippet + API Table + WCAG Contract + Prev/Next) ── */
static void cw_mount_page_content(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx_i = ig_sig_get_i32(ctx, app->comp_idx_sig);
    uint32_t idx = (idx_i >= 0 && (uint32_t)idx_i < SITE_COMP_COUNT) ? (uint32_t)idx_i : 0u;
    const site_comp_page_t *pg = site_get_comp_page(idx);
    bool compact = (ig_node_breakpoint(ctx, parent) <= IG_BP_SM);
    ig_node_t scroll_node = IG_NODE_NULL;
    ig_node_t cat_btn = IG_NODE_NULL;

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? ig_pad_trbl_rem(0.75f, 0.45f, 1.5f, 0.45f)
                           : ig_pad_trbl_rem(0.25f, 1.25f, 2.0f, 1.25f),
        }) {
            scroll_node = ig_builder_parent(ctx);
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.00f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.95f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(68.0f) },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = pg->title,
                }) {
                    /* Breadcrumbs + Sidebar Toggle (shown only when sidebar is collapsed) */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                        const char *bc[3] = { "Igni", "Components", pg->category };
                        ig_node_t bc_row = IG_BREADCRUMBS(&(ig_breadcrumbs_t){ .items = bc, .count = 3u, .on_click = cw_on_bc_click, .ud = app });
                        cw_wire_bc_hrefs(ctx, bc_row);
                        cat_btn = IG_BUTTON(&(ig_btn_t){
                            .label = "Catalog", .a11y_label = "Toggle component wiki sidebar",
                            .icon = IG_ICON_MENU, .variant = IG_BTN_GHOST,
                            .on_click = cw_on_toggle_sidebar, .ud = app,
                        });
                    }

                    /* Title & Subtitle (crisp lead hierarchy, zero duplicate eyebrow) */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                        ig_node_t h1 = IG_TEXT(pg->title, &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, h1, 1u);
                        IG_TEXT(pg->subtitle, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,   .wrap = true, .selectable = true });
                        IG_TEXT(pg->overview, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                    }

                    /* Live Interactive Playground / Searchable Catalog */
                    cw_mount_playground(ctx, app, idx, compact);

                    /* Copyable Syntax-Highlighted Pure-C11 Usage Snippet */
                    site_build_code_card(ctx, app, pg->code_title, pg->code_snippet);

                    /* Structured API Options Table (on detail pages) */
                    if (pg->props && pg->prop_count > 0u) {
                        IG_CARD(&(ig_card_t){
                            .title    = "Pure-C11 API Options",
                            .subtitle = "Designated-initializer struct fields — zero magic strings, checked at compile time.",
                            .elev     = IG_ELEV_1,
                            .gap      = ig_rem(0.60f),
                        }) {
                            const char *cells[48];
                            uint32_t rc = pg->prop_count > 12u ? 12u : pg->prop_count;
                            for (uint32_t r = 0u; r < rc; r++) {
                                cells[r * 4u + 0u] = pg->props[r].name;
                                cells[r * 4u + 1u] = pg->props[r].type;
                                cells[r * 4u + 2u] = pg->props[r].def_val;
                                cells[r * 4u + 3u] = pg->props[r].desc;
                            }
                            static const ig_table_col_t k_ac[4] = {
                                { "Field",       1.0f, false },
                                { "C11 Type",    1.15f, false },
                                { "Default",     0.95f, false },
                                { "Description", 2.10f, false },
                            };
                            ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                            ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
                            tli.scroll_x = true; tli.clip_overflow = true;
                            ig_node_set_layout(ctx, tsc, &tli);
                            IG_INTO(tsc) {
                                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(38.0f) } }) {
                                    IG_TABLE(&(ig_table_t){
                                        .cols = k_ac, .col_count = 4u, .cells = cells, .row_count = rc,
                                        .a11y_label = "Component API options table",
                                    });
                                }
                            }
                        }
                    }

                    /* Keyboard & WCAG 2.2 AA+ Contract */
                    IG_GRID(&(ig_grid_t){
                        .cols = "repeat(auto-fit, minmax(16rem, 1fr))",
                        .gap  = ig_rem(0.85f),
                    }) {
                        IG_CARD(&(ig_card_t){ .title = "Keyboard Contract", .elev = IG_ELEV_1, .gap = ig_rem(0.45f) }) {
                            IG_TEXT(pg->kb_contract, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                        }
                        IG_CARD(&(ig_card_t){ .title = "WCAG 2.2 AA+ Contract", .elev = IG_ELEV_1, .gap = ig_rem(0.45f) }) {
                            IG_TEXT(pg->wcag_contract, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                        }
                    }

                    /* Prev / Next Component Page Footer (follows logical sidebar order) */
                    {
                        uint32_t sb_pos = cw_sidebar_pos_of(idx);
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_x = IG_SPACE_BETWEEN, .wrap = true, .w = ig_pct(100.0f) }) {
                            if (sb_pos > 0u) {
                                uint32_t prev_idx = k_cw_sidebar_order[sb_pos - 1u];
                                const site_comp_page_t *prev_pg = site_get_comp_page(prev_idx);
                                char prev_href[64];
                                cw_format_href(prev_href, sizeof(prev_href), prev_idx);
                                IG_BUTTON(&(ig_btn_t){
                                    .label = compact ? "Previous" : prev_pg->short_label, .a11y_label = "Previous component page",
                                    .href = prev_href,
                                    .icon = IG_ICON_CHEVRON_LEFT, .variant = IG_BTN_SURFACE,
                                    .on_click = cw_on_prev, .ud = app,
                                });
                            } else {
                                IG_SPACER();
                            }
                            if (sb_pos + 1u < SITE_COMP_COUNT) {
                                uint32_t next_idx = k_cw_sidebar_order[sb_pos + 1u];
                                const site_comp_page_t *next_pg = site_get_comp_page(next_idx);
                                char next_href[64];
                                cw_format_href(next_href, sizeof(next_href), next_idx);
                                IG_BUTTON(&(ig_btn_t){
                                    .label = compact ? "Next" : next_pg->short_label, .a11y_label = "Next component page",
                                    .href = next_href,
                                    .icon = IG_ICON_CHEVRON_RIGHT, .variant = IG_BTN_TINTED,
                                    .on_click = cw_on_next, .ud = app,
                                });
                            }
                        }
                    }
                }
            }
        }
    }
    cw_page_bp_rt_t *bprt = (cw_page_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_page_bp_rt_t));
    if (bprt) {
        bprt->app         = app;
        bprt->scroll_node = scroll_node;
        bprt->is_compact  = compact;
        (void)ig_effect_create(ctx, cw_page_bp_effect, bprt);
    }
    cw_cat_btn_rt_t *crt = (cw_cat_btn_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_cat_btn_rt_t));
    if (crt) {
        crt->app = app;
        crt->btn = cat_btn;
        (void)ig_effect_create(ctx, cw_cat_btn_sync, crt);
    }
}

/* ── Left Categorized Sidebar with Live Search Filter ── */
typedef struct {
    site_app_t *app;
    ig_node_t   host;
    ig_node_t   sb_scroll;
    ig_scope_t  parent_scope;
    ig_scope_t  child_scope;
    int32_t     last_scrolled_idx;
} cw_sb_list_rt_t;

static void cw_sb_on_active_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    cw_sb_list_rt_t *rt = (cw_sb_list_rt_t *)ud;
    if (!ctx || !rt || !rt->app || rect.h <= 1.0f) return;
    int32_t active = ig_sig_get_i32(ctx, rt->app->comp_idx_sig);
    if (active == rt->last_scrolled_idx) return;
    if (!ig_node_is_alive(ctx, rt->sb_scroll)) return;
    ig_rect_t sr = ig_node_rect(ctx, rt->sb_scroll);
    if (sr.h <= 1.0f) return;
    (void)ig_node_scroll_into_view(ctx, node, NULL);
    rt->last_scrolled_idx = active;
}

static void cw_sidebar_list_sync(ig_ctx_t *ctx, void *ud) {
    cw_sb_list_rt_t *rt = (cw_sb_list_rt_t *)ud;
    site_app_t *app = rt->app;
    int32_t active = ig_sig_get_i32(ctx, app->comp_idx_sig);
    const char *q  = ig_sig_get_str(ctx, app->cw_search_sig);
    if (!ig_node_is_alive(ctx, rt->host)) return;

    IG_UNTRACK(ctx) {
        if (!ig_scope_is_null(rt->child_scope)) {
            ig_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IG_SCOPE_NULL;
        }
        rt->child_scope = ig_scope_create(ctx, rt->parent_scope);
        ig_scope_push(ctx, rt->child_scope);

        IG_MOUNT(ctx, rt->host) {
            const char *prev_cat = NULL;
            uint32_t shown = 0u;
            for (uint32_t ord = 0u; ord < SITE_COMP_COUNT; ord++) {
                uint32_t i = k_cw_sidebar_order[ord];
                const site_comp_page_t *pg = site_get_comp_page(i);
                if (q && q[0] != '\0' && i > 0u) {
                    if (!site_str_icontains(pg->title, q) &&
                        !site_str_icontains(pg->short_label, q) &&
                        !site_str_icontains(pg->category, q) &&
                        !site_str_icontains(pg->subtitle, q)) {
                        continue;
                    }
                }
                shown++;
                g_cw_nav_uds[i].app = app;
                g_cw_nav_uds[i].page_idx = i;

                if (!prev_cat || strcmp(prev_cat, pg->category) != 0) {
                    prev_cat = pg->category;
                    IG_BOX(&(ig_box_t){ .layout = { .pad = ig_pad_trbl_rem(0.50f, 0.20f, 0.14f, 0.30f) } }) {
                        IG_TEXT(pg->category, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS });
                    }
                }
                bool sel = ((int32_t)i == active);
                ig_node_t b = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .gap = ig_rem(0.35f),
                                .pad = ig_pad_trbl_rem(0.36f, 0.50f, 0.36f, 0.28f),
                                .w = ig_pct(100.0f), .min_h = ig_rem(2.15f),
                                .cursor = IG_CURSOR_POINTER },
                    .style  = { .bg_tok = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE,
                                .border_tok = IG_TOK_NONE, .border_w = 0.0f,
                                .radius_rem = 0.38f },
                    .role   = IG_A11Y_ROLE_LINK, .a11y_label = pg->title,
                });
                {
                    char sb_href[64];
                    cw_format_href(sb_href, sizeof(sb_href), i);
                    ig_a11y_set_href(ctx, b, sb_href);
                }
                ig_a11y_set_states(ctx, b, IG_A11Y_STATE_FOCUSABLE, true);
                ig_a11y_set_states(ctx, b, IG_A11Y_STATE_SELECTED, sel);
                IG_INTO(b) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.42f), .align_y = IG_CENTER, .w = ig_grow(1.0f) }) {
                        ig_node_t bar = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .w = ig_px(2.0f), .h = ig_rem(1.10f), .no_shrink = true },
                            .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.10f },
                        });
                        ig_node_set_opacity(ctx, bar, sel ? 1.0f : 0.0f);
                        ig_node_set_pointer_events(ctx, bar, IG_PE_NONE);
                        IG_TEXT(pg->short_label, &(ig_text_t){
                            .role = IG_TYPE_SMALL,
                            .fg_tok = sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                        });
                    }
                    if (sel) {
                        ig_node_t chv = IG_ICON(IG_ICON_CHEVRON_RIGHT, &(ig_icon_spec_t){
                            .size_rem = 0.80f, .fg_tok = IG_TOK_ACCENT_FG,
                        });
                        ig_node_set_pointer_events(ctx, chv, IG_PE_NONE);
                    }
                }
                ig_node_on(ctx, b, IG_EV_CLICK,    false, cw_on_select_page,     &g_cw_nav_uds[i]);
                if (sel) {
                    ig_node_on_layout(ctx, b, cw_sb_on_active_layout, rt);
                }
            }
            if (shown == 0u) {
                IG_TEXT("No matching pages", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
            }
        }
        ig_scope_pop(ctx);
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  sb_wrap;
    ig_node_t  sb_box;
    ig_node_t  sb_scroll;
} cw_sb_bp_rt_t;

static void cw_sb_bp_effect(ig_ctx_t *ctx, void *ud) {
    cw_sb_bp_rt_t *rt = (cw_sb_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool narrow = (ig_node_breakpoint(ctx, rt->sb_box) <= IG_BP_MD);
    if (ig_node_is_alive(ctx, rt->sb_wrap)) {
        ig_layout_in_t wli = *ig_node_get_layout(ctx, rt->sb_wrap);
        wli.dir    = IG_DIR_COL;
        wli.width  = narrow ? ig_pct(100.0f) : ig_auto();
        wli.height = narrow ? ig_auto() : ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->sb_wrap, &wli);
    }
    if (ig_node_is_alive(ctx, rt->sb_box)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->sb_box);
        li.width  = narrow ? ig_pct(100.0f) : ig_rem(16.0f);
        li.height = narrow ? ig_auto() : ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->sb_box, &li);
    }
    if (ig_node_is_alive(ctx, rt->sb_scroll)) {
        ig_layout_in_t sli = *ig_node_get_layout(ctx, rt->sb_scroll);
        sli.height    = narrow ? ig_rem(11.0f) : ig_grow(1.0f);
        sli.flex_grow = narrow ? 0.0f : 1.0f;
        ig_node_set_layout(ctx, rt->sb_scroll, &sli);
    }
}

static void cw_mount_sidebar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool narrow = (ig_node_breakpoint(ctx, parent) <= IG_BP_MD);
    ig_node_t sb_wrap = IG_NODE_NULL;
    ig_node_t sb_box = IG_NODE_NULL;
    ig_node_t sb_scroll = IG_NODE_NULL;

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL,
                        .w = narrow ? ig_pct(100.0f) : ig_auto(),
                        .h = narrow ? ig_auto() : ig_pct(100.0f),
                        .pad = narrow ? ig_pad_xy_rem(0.55f, 0.55f) : ig_pad_rem(0.0f) },
        }) {
            sb_wrap = ig_builder_parent(ctx);
            /* Floating Frosted Rounded Card Sidebar (1:1 Stonebreak Core) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL,
                            .w = narrow ? ig_pct(100.0f) : ig_rem(16.0f),
                            .h = narrow ? ig_auto() : ig_pct(100.0f),
                            .pad = ig_pad_xy_rem(0.85f, 0.90f), .gap = ig_rem(0.45f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_2,
                            .inner_rim = 0.145f,
                            .backdrop_blur = 20.0f },
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Component Wiki Navigation",
            }) {
                sb_box = ig_builder_parent(ctx);
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f), .no_shrink = true },
                }) {
                    IG_TEXT("COMPONENTS (" IG_BENCH_COMPONENT_COUNT_STR ")", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
                    });
                    ig_node_t cbtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_CHEVRON_LEFT, .a11y_label = "Collapse component wiki sidebar",
                        .variant = IG_BTN_GHOST, .on_click = cw_on_toggle_sidebar, .ud = app,
                    });
                    ig_node_t cic = ig_node_first_child(ctx, cbtn);
                    if (ig_node_is_alive(ctx, cic)) {
                        ig_node_set_icon(ctx, cic, IG_ICON_CHEVRON_LEFT, 0.85f, IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0));
                    }
                    ig_layout_in_t cli = *ig_node_get_layout(ctx, cbtn);
                    cli.pad   = ig_pad_rem(0.24f);
                    cli.min_w = ig_rem(2.05f);
                    cli.min_h = ig_rem(2.05f);
                    cli.flex_shrink = 0.0f;
                    ig_node_set_layout(ctx, cbtn, &cli);
                    ig_style_t cst = *ig_node_get_style(ctx, cbtn);
                    cst.radius = ig_radii_all(99.0f);
                    ig_node_set_style(ctx, cbtn, &cst);
                }
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc         = app->cw_search_doc,
                    .value_sig   = app->cw_search_sig,
                    .placeholder = "Filter...",
                    .a11y_label  = "Filter component sidebar",
                    .w           = ig_pct(100.0f),
                });
                IG_SCROLL(&(ig_scroll_t){
                    .scroll_y = true, .fill = !narrow, .w = ig_pct(100.0f),
                    .h = narrow ? ig_rem(11.0f) : ig_grow(1.0f),
                    .pad = ig_pad_trbl_rem(0.20f, 0.50f, 0.25f, 0.0f),
                }) {
                    sb_scroll = ig_builder_parent(ctx);
                    ig_node_t list_col = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.20f), .w = ig_pct(100.0f) });
                    cw_sb_list_rt_t *rt = (cw_sb_list_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_sb_list_rt_t));
                    if (rt) {
                        rt->app               = app;
                        rt->host              = list_col;
                        rt->sb_scroll         = sb_scroll;
                        rt->parent_scope      = ig_scope_current(ctx);
                        rt->last_scrolled_idx = -1;
                        ig_effect_create(ctx, cw_sidebar_list_sync, rt);
                    }
                }
            }
        }
    }
    cw_sb_bp_rt_t *sbrt = (cw_sb_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_sb_bp_rt_t));
    if (sbrt) {
        sbrt->app       = app;
        sbrt->sb_wrap   = sb_wrap;
        sbrt->sb_box    = sb_box;
        sbrt->sb_scroll = sb_scroll;
        (void)ig_effect_create(ctx, cw_sb_bp_effect, sbrt);
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  outer;
    ig_node_t  sb_host;
    bool        was_narrow;
} cw_resize_rt_t;

static void cw_resize_effect(ig_ctx_t *ctx, void *ud) {
    cw_resize_rt_t *rt = (cw_resize_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool narrow = (ig_node_breakpoint(ctx, rt->outer) <= IG_BP_MD);
    if (narrow == rt->was_narrow) return;
    rt->was_narrow = narrow;
    IG_UNTRACK(ctx) {
        if (ig_node_is_alive(ctx, rt->outer)) {
            ig_layout_in_t oli = *ig_node_get_layout(ctx, rt->outer);
            oli.dir   = narrow ? IG_DIR_COL : IG_DIR_ROW;
            oli.pad   = narrow ? ig_pad_rem(0.0f) : ig_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f);
            oli.gap_x = narrow ? ig_rem(0.0f) : ig_rem(1.75f);
            ig_node_set_layout(ctx, rt->outer, &oli);
        }
        if (ig_node_is_alive(ctx, rt->sb_host)) {
            ig_layout_in_t sli = *ig_node_get_layout(ctx, rt->sb_host);
            sli.height = narrow ? ig_auto() : ig_pct(100.0f);
            ig_node_set_layout(ctx, rt->sb_host, &sli);
        }
        ig_sig_set_bool(ctx, rt->app->comp_sidebar_sig, !narrow);
    }
}

static void components_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->components_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);

    app->cw_search_doc = ig_doc_create(ctx, "");
    app->cw_search_sig = ig_sig_str(ctx, "");
    app->cw_cat_filter = ig_sig_i32(ctx, 0);

    app->cw_btn_variant  = ig_sig_i32(ctx, 0);
    app->cw_btn_disabled = ig_sig_bool(ctx, false);
    app->cw_btn_icon     = ig_sig_bool(ctx, true);
    app->cw_btn_clicks   = ig_sig_i32(ctx, 0);
    app->cw_btn_status   = ig_memo_str(ctx, cw_btn_compute_status, app);

    app->cw_sel_chk     = ig_sig_bool(ctx, true);
    app->cw_sel_sw      = ig_sig_bool(ctx, true);
    app->cw_sel_radio   = ig_sig_i32(ctx, 0);
    app->cw_sel_seg     = ig_sig_i32(ctx, 0);
    app->cw_sel_drop    = ig_sig_i32(ctx, 0);
    app->cw_sel_ops     = ig_sig_i32(ctx, 0);
    app->cw_sel_readout = ig_memo_str(ctx, cw_sel_compute_readout, app);

    app->cw_sl_val      = ig_sig_f32(ctx, 0.68f);
    app->cw_sl_readout  = ig_memo_str(ctx, cw_sl_compute_readout, app);
    app->cw_sl_ring_lbl = ig_memo_str(ctx, cw_sl_compute_ring_lbl, app);

    app->cw_tf_doc   = ig_doc_create(ctx, "Igni " IGNI_VERSION_TAG " — Pure ISO C11");
    app->cw_tf_val   = ig_sig_str(ctx, "Igni " IGNI_VERSION_TAG " — Pure ISO C11");
    app->cw_tf_stats = ig_memo_str(ctx, cw_tf_compute_stats, app);
    app->cw_ed_doc   = ig_doc_create(ctx,
        "/* Live Component Wiki C11 Editor (ig_doc_t) */\n"
        "#include <igni/igni.h>\n"
        "\n"
        "static void mount_badge(ig_ctx_t *ctx, ig_node_t root) {\n"
        "    IG_MOUNT(ctx, root) {\n"
        "        IG_BADGE(&(ig_badge_t){ .text = \"Zero UAF\", .tone = IG_TONE_SUCCESS });\n"
        "    }\n"
        "}\n");
    app->cw_ed_stats = ig_memo_str(ctx, cw_ed_compute_stats, app);

    app->cw_prose_status = ig_sig_str(ctx, "Click any highlighted inline code chip above to inspect its signature.");
    app->cw_arc_rise     = ig_sig_f32(ctx, 1.20f);
    app->cw_arc_readout  = ig_memo_str(ctx, cw_arc_compute_readout, app);
    app->cw_tnum_enabled = ig_sig_bool(ctx, true);
    app->cw_tnum_counter = ig_sig_i32(ctx, 42);
    app->cw_tnum_text    = ig_memo_str(ctx, cw_tnum_compute_text, app);
    app->cw_clarity_mode = ig_sig_i32(ctx, (int32_t)ig_theme_subpixel_policy(ctx));
    app->cw_ta_doc       = ig_doc_create(ctx,
        "IG_TEXTAREA soft-wraps proportional UTF-8 text cleanly across 310px mobile tiles and wide desktop panels.\n"
        "Edit here, try Ctrl+Z / Ctrl+Y undo/redo, or press Ctrl+Enter to submit.");
    app->cw_ta_val       = ig_sig_str(ctx, "");
    app->cw_ta_stats     = ig_memo_str(ctx, cw_ta_compute_stats, app);

    app->cw_ln_tab    = ig_sig_i32(ctx, 0);
    app->cw_ln_chip   = ig_sig_i32(ctx, 0);
    app->cw_ln_acc1   = ig_sig_bool(ctx, true);
    app->cw_ln_acc2   = ig_sig_bool(ctx, false);
    app->cw_ln_hsplit = ig_sig_f32(ctx, 0.44f);
    app->cw_ln_vsplit = ig_sig_f32(ctx, 0.50f);
    app->cw_ln_bc_txt = ig_sig_str(ctx, "Click any breadcrumb segment above to inspect its callback.");

    app->cw_dv_tbl_sel     = ig_sig_i32(ctx, 0);
    app->cw_dv_tbl_sort    = ig_sig_i32(ctx, -1);
    app->cw_dv_tbl_asc     = ig_sig_bool(ctx, true);
    app->cw_dv_spark_ver   = ig_sig_i32(ctx, 1);
    static const float k_dv_sp[16] = { 28, 34, 31, 42, 48, 39, 52, 46, 55, 61, 53, 58, 64, 59, 66, 62 };
    memcpy(app->cw_dv_spark_samples, k_dv_sp, sizeof(k_dv_sp));
    app->cw_dv_vlist_total = ig_sig_i32(ctx, 100000);
    app->cw_dv_vlist_sel   = ig_sig_i32(ctx, 0);
    app->cw_dv_tree_sel    = ig_sig_i32(ctx, 3);
    app->cw_dv_tree_items[0] = (ig_tree_item_t){ 1u, 0u, "components",    IG_BENCH_COMPONENT_COUNT_STR, IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[1] = (ig_tree_item_t){ 2u, 1u, "controls",      "8",    IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[2] = (ig_tree_item_t){ 3u, 2u, "button.c",      "WCAG", IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[3] = (ig_tree_item_t){ 4u, 2u, "slider.c",      "144Hz",IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[4] = (ig_tree_item_t){ 5u, 1u, "overlays",      "9",    IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[5] = (ig_tree_item_t){ 6u, 5u, "modal.c",       "Trap", IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[6] = (ig_tree_item_t){ 7u, 5u, "palette.c",     "CtrlK",IG_ICON_CODE,   false, false };
    app->cw_dv_dnd_items[0] = "1. Static Lint Gate";
    app->cw_dv_dnd_items[1] = "2. ASan + UBSan Suite";
    app->cw_dv_dnd_items[2] = "3. " IG_BENCH_MATRIX_CASES_STR "x Overflow Matrix";
    app->cw_dv_dnd_items[3] = "4. Vulkan 4x MSAA Diff";

    app->cw_ov_modal   = ig_sig_bool(ctx, false);
    app->cw_ov_drawer  = ig_sig_bool(ctx, false);
    app->cw_ov_popover = ig_sig_bool(ctx, false);
    app->cw_ov_status  = ig_sig_str(ctx, "Ready - click any overlay trigger below (Escape dismisses active overlay).");

    app->cw_sh_mode      = ig_sig_i32(ctx, 0);
    app->cw_sh_playing   = ig_sig_bool(ctx, false);
    app->cw_sh_intensity = ig_sig_f32(ctx, 1.0f);
    app->cw_sh_speed     = ig_sig_f32(ctx, 1.0f);
    app->cw_sh_freq      = ig_sig_f32(ctx, 1.0f);
    app->cw_sh_status    = ig_sig_str(ctx, "Mode: Spectrum  |  Paused (0% idle CPU)  |  Layout passes delta: 0");

    app->cw_pg_playing   = ig_sig_bool(ctx, false);
    app->cw_pg_speed     = ig_sig_f32(ctx, 1.0f);

    ig_scope_pop(ctx);
    app->components_inited = true;
}

static void components_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    components_ensure_init(ctx, app);
    ig_bp_t bp = ig_node_breakpoint(ctx, parent);
    bool narrow = (bp <= IG_BP_MD); /* < 48rem stacked responsive layout */
    ig_sig_set_bool(ctx, app->comp_sidebar_sig, !narrow);

    ig_node_t outer = IG_NODE_NULL;
    ig_node_t sb_host = IG_NODE_NULL;
    IG_MOUNT(ctx, parent) {
        outer = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = narrow ? IG_DIR_COL : IG_DIR_ROW, .fill = true,
                        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .pad = narrow ? ig_pad_rem(0.0f) : ig_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f),
                        .gap = narrow ? ig_rem(0.0f) : ig_rem(1.75f) },
        });
        IG_INTO(outer) {
            sb_host = IG_SHOW(app->comp_sidebar_sig, cw_mount_sidebar, NULL, app);
            if (!narrow && !ig_node_is_null(sb_host)) {
                ig_layout_in_t sli = *ig_node_get_layout(ctx, sb_host);
                sli.height = ig_pct(100.0f);
                ig_node_set_layout(ctx, sb_host, &sli);
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_grow(1.0f), .h = ig_grow(1.0f) },
            }) {
                IG_SWITCH(app->comp_idx_sig) {
                    for (int32_t c = 0; c < (int32_t)SITE_COMP_COUNT; c++) {
                        IG_MATCH(c, cw_mount_page_content, app);
                    }
                    IG_MATCH_DEFAULT(cw_mount_page_content, app);
                }
            }
        }
    }
    cw_resize_rt_t *rrt = (cw_resize_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_resize_rt_t));
    if (rrt) {
        rrt->app        = app;
        rrt->outer      = outer;
        rrt->sb_host    = sb_host;
        rrt->was_narrow = narrow;
        (void)ig_effect_create(ctx, cw_resize_effect, rrt);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_H */
