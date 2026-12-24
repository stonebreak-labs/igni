#ifndef IGNI_FLAGSHIP_SITE_VIEW_DOCS_H
#define IGNI_FLAGSHIP_SITE_VIEW_DOCS_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_data/site_api_blob_z.h"
#include "site_view_docs_v4.h"

#include <ctype.h>

#include "site_docs_quickdoc.h"
#include "site_docs_demos_core.h"
#include "site_docs_demos_mount.h"


typedef struct {
    site_app_t *app;
    uint32_t    doc_idx;
} doc_nav_ud_t;

static doc_nav_ud_t g_doc_nav_uds[SITE_DOC_COUNT];

static void docs_on_select_page(ig_ev_t *ev, void *ud) {
    (void)ev;
    doc_nav_ud_t *d = (doc_nav_ud_t *)ud;
    site_navigate(d->app, SITE_ROUTE_DOCS, (int32_t)d->doc_idx);
}
static void docs_on_prev(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (cur > 0) site_navigate(app, SITE_ROUTE_DOCS, cur - 1);
}
static void docs_on_next(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (cur + 1 < (int32_t)SITE_DOC_COUNT) site_navigate(app, SITE_ROUTE_DOCS, cur + 1);
}
static void docs_on_open_api_ref(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, (int32_t)SITE_DOC_API_IDX);
}
static void docs_on_toggle_sidebar(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->docs_sidebar_sig, !ig_sig_get_bool(ev->ctx, app->docs_sidebar_sig));
}
static void docs_on_bc_click(ig_ctx_t *ctx, uint32_t index, void *ud) {
    (void)ctx;
    site_app_t *app = (site_app_t *)ud;
    if (index == 0u) site_navigate(app, SITE_ROUTE_HOME, -1);
    else if (index == 1u) site_navigate(app, SITE_ROUTE_DOCS, 0);
}
static void docs_wire_bc_hrefs(ig_ctx_t *ctx, ig_node_t bc_row) {
    static const char *const k_bc_hrefs[2] = { "#/", "#/docs" };
    uint32_t bi = 0u;
    for (ig_node_t ch = ig_node_first_child(ctx, bc_row);
         !ig_node_is_null(ch) && bi < 2u;
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_a11y_info_t info;
        if (ig_a11y_get_info(ctx, ch, &info) && info.role == IG_A11Y_ROLE_BUTTON) {
            ig_a11y_set_role(ctx, ch, IG_A11Y_ROLE_LINK);
            ig_a11y_set_href(ctx, ch, k_bc_hrefs[bi++]);
        }
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  btn;
} docs_topics_btn_rt_t;

static void docs_topics_btn_sync(ig_ctx_t *ctx, void *ud) {
    docs_topics_btn_rt_t *rt = (docs_topics_btn_rt_t *)ud;
    if (!rt || !rt->app || !ig_node_is_alive(ctx, rt->btn)) return;
    bool open = ig_sig_get_bool(ctx, rt->app->docs_sidebar_sig);
    ig_node_set_display(ctx, rt->btn, open ? IG_DISPLAY_NONE : IG_DISPLAY_FLEX);
}

static void docs_mount_api_reference_page(ig_ctx_t *ctx, ig_node_t parent, site_app_t *app, docs_rt_t *drt) {
    const site_doc_page_t *pg = site_get_doc_page(SITE_DOC_API_IDX);
    bool compact = (ig_node_breakpoint(ctx, parent) <= IG_BP_SM);
    ig_node_t topics_btn = IG_NODE_NULL;

    char sym_pill[48];
    snprintf(sym_pill, sizeof(sym_pill), "%u public symbols", (unsigned)SITE_API_SYM_COUNT);

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? ig_pad_trbl_rem(0.75f, 0.50f, 1.5f, 0.50f)
                           : ig_pad_trbl_rem(0.25f, 1.25f, 2.25f, 1.25f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.15f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.10f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(64.0f) },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = pg->title,
                }) {
                    /* Breadcrumbs + Symbol Count + Topics Toggle */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_x = IG_SPACE_BETWEEN,
                                          .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                        const char *bc[3] = { "Igni", "Docs", "Reference" };
                        ig_node_t bc_row = IG_BREADCRUMBS(&(ig_breadcrumbs_t){ .items = bc, .count = 3u, .on_click = docs_on_bc_click, .ud = app });
                        docs_wire_bc_hrefs(ctx, bc_row);
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_y = IG_CENTER, .wrap = true }) {
                            IG_TEXT(sym_pill, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                            });
                            topics_btn = IG_BUTTON(&(ig_btn_t){
                                .label = "Topics", .a11y_label = "Toggle docs sidebar",
                                .icon = IG_ICON_MENU, .variant = IG_BTN_GHOST,
                                .on_click = docs_on_toggle_sidebar, .ud = app,
                            });
                        }
                    }

                    /* Title & Intro */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_pct(100.0f) }) {
                        ig_node_t h1 = IG_TEXT(pg->title, &(ig_text_t){
                            .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                        ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, h1, 1u);
                        docs_mount_prose(ctx, pg->subtitle, IG_TYPE_BODY, IG_TOK_FG_PRIMARY);
                        docs_mount_prose(ctx, pg->lead, IG_TYPE_BODY, IG_TOK_FG_SECONDARY);
                        if (pg->body_a && pg->body_a[0]) {
                            docs_mount_prose(ctx, pg->body_a, IG_TYPE_BODY, IG_TOK_FG_SECONDARY);
                        }
                    }

                    /* Terminal lookup bar */
                    IG_SHELL_CMD(&(ig_shell_cmd_t){
                        .cmd             = "igni doc show ig_scope_alloc",
                        .desc            = "Look up any function, macro, or type from your terminal in ~" IG_BENCH_DOC_MS_STR ".",
                        .a11y_label      = "Copy igni doc show command",
                        .show_copy_toast = true,
                    });

                    /* Live Search Input + Clear Button + Category Chips */
                    if (drt) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .w = ig_pct(100.0f) }) {
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER,
                                                  .wrap = true, .w = ig_pct(100.0f) }) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .w = compact ? ig_pct(100.0f) : ig_grow(1.0f),
                                                .min_w = compact ? ig_auto() : ig_rem(10.0f) },
                                }) {
                                    IG_TEXTFIELD(&(ig_textfield_t){
                                        .doc         = drt->api_search_doc,
                                        .placeholder = "Filter by symbol, header, or keyword...",
                                        .a11y_label  = "Search C11 API reference",
                                        .w           = ig_pct(100.0f),
                                        .on_change   = docs_api_on_search_change,
                                        .ud          = drt,
                                    });
                                }
                                IG_BUTTON(&(ig_btn_t){
                                    .label = "Clear", .a11y_label = "Clear API search filter",
                                    .variant = IG_BTN_SURFACE,
                                    .on_click = docs_api_on_clear, .ud = drt,
                                });
                            }
                            IG_CHIP_FLOW(&(ig_chip_flow_t){
                                .labels     = k_site_api_cats,
                                .count      = SITE_API_CAT_COUNT,
                                .active_sig = drt->api_cat_sig.sig,
                                .on_select  = docs_api_on_cat_select,
                                .ud         = drt,
                            });
                        }

                        /* Reactive Auto-Generated Symbol Cards */
                        IG_REACTIVE_SLOT(drt->api_filter_rev.sig, docs_api_mount_results, drt);
                    }
                }
            }
        }
    }

    docs_topics_btn_rt_t *trt = (docs_topics_btn_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_topics_btn_rt_t));
    if (trt) {
        trt->app = app;
        trt->btn = topics_btn;
        (void)ig_effect_create(ctx, docs_topics_btn_sync, trt);
    }
}

static void docs_mount_chapter_body(ig_ctx_t *ctx, site_app_t *app, uint32_t idx,
                                    const site_doc_page_t *pg, const site_doc_guide_t *guide,
                                    bool compact) {
    ig_ctx_t *_ig_ctx = ctx;

    /* 2. Chapter Title, Subtitle & Clickable-Symbol Editorial Lead */
    IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
        ig_node_t h1 = IG_TEXT(pg->title, &(ig_text_t){
            .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
        });
        ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
        ig_a11y_set_heading_level(ctx, h1, 1u);
        docs_mount_prose(ctx, pg->subtitle, IG_TYPE_BODY, IG_TOK_FG_PRIMARY);
        docs_mount_prose(ctx, pg->lead, IG_TYPE_BODY, IG_TOK_FG_SECONDARY);
        if (pg->body_a && pg->body_a[0]) {
            docs_mount_prose(ctx, pg->body_a, IG_TYPE_BODY, IG_TOK_FG_SECONDARY);
        }
    }

    /* Optional Quick Shell Command Bar (ONLY for real starter terminal commands) */
    if (guide->shell_cmd && guide->shell_cmd[0]) {
        char cmd_a11y[64];
        snprintf(cmd_a11y, sizeof(cmd_a11y), "Copy %s command", pg->slug);
        IG_SHELL_CMD(&(ig_shell_cmd_t){
            .cmd             = guide->shell_cmd,
            .desc            = guide->shell_desc,
            .a11y_label      = cmd_a11y,
            .show_copy_toast = true,
        });
    }

    /* 3. Airy Technical-Handbook Editorial Flow (Hairline Dividers, Zero Nested Card Slop!) */
    char doc_route[96];
    snprintf(doc_route, sizeof(doc_route), "/docs/%s", pg->slug);
    char h2a_anchor[64];
    site_slugify_anchor(guide->steps_heading, h2a_anchor, sizeof(h2a_anchor));

    IG_COL(&(ig_col_t){ .gap = ig_rem(1.10f), .w = ig_pct(100.0f) }) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER,
                            .w = ig_pct(100.0f) }) {
            ig_node_t sh2_row = ig_builder_parent(ctx);
            if (h2a_anchor[0]) ig_router_set_anchor(ctx, sh2_row, h2a_anchor);
            if (pg->slug && pg->slug[0]) ig_router_set_anchor(ctx, sh2_row, pg->slug);
            ig_node_t sh2 = IG_TEXT(guide->steps_heading, &(ig_text_t){
                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            if (!ig_node_is_null(sh2)) {
                ig_layout_in_t hli = *ig_node_get_layout(ctx, sh2);
                hli.flex_shrink = 1.0f;
                ig_node_set_layout(ctx, sh2, &hli);
            }
            ig_a11y_set_role(ctx, sh2, IG_A11Y_ROLE_HEADING);
            ig_a11y_set_heading_level(ctx, sh2, 2u);
            if (h2a_anchor[0]) {
                (void)site_build_permalink_btn(ctx, app, doc_route, h2a_anchor, guide->steps_heading);
            }
        }

        for (uint32_t si = 0u; si < guide->step_count && si < SITE_DOC_MAX_STEPS; si++) {
            const site_doc_step_t *st = &guide->steps[si];
            if (si > 0u) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.42f },
                }) {}
            }
            char step_anchor[64];
            site_slugify_anchor(st->title, step_anchor, sizeof(step_anchor));
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.48f), .w = ig_pct(100.0f) }) {
                if (step_anchor[0]) ig_router_set_anchor(ctx, ig_builder_parent(ctx), step_anchor);
                if (compact) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                        .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_TEXT(st->num, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                            .no_shrink = true, .non_selectable = true,
                        });
                        if (step_anchor[0]) {
                            (void)site_build_permalink_btn(ctx, app, doc_route, step_anchor, st->title);
                        }
                    }
                    ig_node_t sh3 = docs_mount_prose(ctx, st->title, IG_TYPE_H3, IG_TOK_FG_PRIMARY);
                    ig_a11y_set_role(ctx, sh3, IG_A11Y_ROLE_HEADING);
                    ig_a11y_set_heading_level(ctx, sh3, 3u);
                } else {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER,
                                        .w = ig_pct(100.0f) }) {
                        IG_TEXT(st->num, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                            .no_shrink = true, .non_selectable = true,
                        });
                        ig_node_t sh3 = docs_mount_prose(ctx, st->title, IG_TYPE_H3, IG_TOK_FG_PRIMARY);
                        if (!ig_node_is_null(sh3)) {
                            ig_layout_in_t hli = *ig_node_get_layout(ctx, sh3);
                            hli.flex_shrink = 1.0f;
                            ig_node_set_layout(ctx, sh3, &hli);
                        }
                        ig_a11y_set_role(ctx, sh3, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, sh3, 3u);
                        if (step_anchor[0]) {
                            (void)site_build_permalink_btn(ctx, app, doc_route, step_anchor, st->title);
                        }
                    }
                }
                docs_mount_prose(ctx, st->body, IG_TYPE_BODY, IG_TOK_FG_SECONDARY);
                if (st->shell_cmd && st->shell_cmd[0]) {
                    char sa11y[64];
                    snprintf(sa11y, sizeof(sa11y), "Copy step %s command", st->num);
                    IG_SHELL_CMD(&(ig_shell_cmd_t){
                        .cmd             = st->shell_cmd,
                        .a11y_label      = sa11y,
                        .show_copy_toast = true,
                    });
                }
                if (st->code && st->code[0]) {
                    site_build_code_card(ctx, app, st->code_title ? st->code_title : "snippet.c", st->code);
                }
            }
        }
    }

    /* Hairline divider before full example */
    IG_BOX(&(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.45f },
    }) {}

    /* 4. Complete Copyable Pure-C11 Example */
    char h2b_anchor[64];
    site_slugify_anchor(pg->heading_b, h2b_anchor, sizeof(h2b_anchor));
    IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER,
                            .w = ig_pct(100.0f) }) {
            if (h2b_anchor[0]) ig_router_set_anchor(ctx, ig_builder_parent(ctx), h2b_anchor);
            ig_node_t ch2 = docs_mount_prose(ctx, pg->heading_b, IG_TYPE_H2, IG_TOK_FG_PRIMARY);
            if (!ig_node_is_null(ch2)) {
                ig_layout_in_t hli = *ig_node_get_layout(ctx, ch2);
                hli.width     = ig_grow(1.0f);
                hli.flex_grow = 1.0f;
                ig_node_set_layout(ctx, ch2, &hli);
            }
            ig_a11y_set_role(ctx, ch2, IG_A11Y_ROLE_HEADING);
            ig_a11y_set_heading_level(ctx, ch2, 2u);
            if (h2b_anchor[0]) {
                (void)site_build_permalink_btn(ctx, app, doc_route, h2b_anchor, pg->heading_b);
            }
        }
        docs_mount_prose(ctx, pg->body_b, IG_TYPE_BODY, IG_TOK_FG_SECONDARY);
        site_build_code_card(ctx, app, pg->code_title, pg->code_snippet);
    }

    /* 5. Warm-Amber "Watch Out For" Gotcha Callout Strip */
    if (guide->gotcha_title && guide->gotcha_body) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_STRETCH,
                        .gap = ig_rem(compact ? 0.45f : 0.75f), .w = ig_pct(100.0f),
                        .pad = compact ? ig_pad_xy_rem(0.45f, 0.65f)
                                       : ig_pad_xy_rem(1.05f, 0.85f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_px(2.0f), .min_h = ig_rem(1.5f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.10f },
            }) {}
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_grow(1.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_ICON(IG_ICON_WARNING, &(ig_icon_spec_t){
                        .size_rem = 0.95f, .fg_tok = IG_TOK_WARNING_FG,
                    });
                    IG_TEXT("WATCH OUT FOR", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_WARNING_FG,
                        .monospace = true, .non_selectable = true,
                    });
                }
                docs_mount_prose(ctx, guide->gotcha_title, IG_TYPE_H3, IG_TOK_FG_PRIMARY);
                docs_mount_prose(ctx, guide->gotcha_body, IG_TYPE_BODY, IG_TOK_FG_SECONDARY);
            }
        }
    }

    /* 6. Contextual Live Interactive Demo */
    docs_mount_embedded_demo_ex(ctx, app, idx, pg);
}

static void docs_mount_page_content(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx_i = ig_sig_get_i32(ctx, app->doc_idx_sig);
    uint32_t idx = (idx_i >= 0 && (uint32_t)idx_i < SITE_DOC_COUNT) ? (uint32_t)idx_i : 0u;
    docs_rt_t *drt = (docs_rt_t *)ig_use_context(ctx, docs_rt_ctx_key());

    /* Route #/docs/api renders the dedicated searchable API Reference */
    if (idx == SITE_DOC_API_IDX) {
        docs_mount_api_reference_page(ctx, parent, app, drt);
        return;
    }

    const site_doc_page_t  *pg    = site_get_doc_page(idx);
    const site_doc_guide_t *guide = site_get_doc_guide(idx);
    bool compact = (ig_node_breakpoint(ctx, parent) <= IG_BP_SM);
    ig_node_t topics_btn = IG_NODE_NULL;

    char chap_pill[32];
    snprintf(chap_pill, sizeof(chap_pill), "Chapter %s of %02u",
             guide->chapter_num, (unsigned)SITE_DOC_HANDBOOK_COUNT);

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? ig_pad_trbl_rem(0.75f, 0.50f, 1.5f, 0.50f)
                           : ig_pad_trbl_rem(0.25f, 1.25f, 2.25f, 1.25f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.35f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.35f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(56.0f) },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = pg->title,
                }) {
                    /* 1. Breadcrumbs + Chapter Progress + API Reference Jump + Sidebar Toggle */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_x = IG_SPACE_BETWEEN,
                                          .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                        const char *bc[3] = { "Igni", "Docs", pg->section };
                        ig_node_t bc_row = IG_BREADCRUMBS(&(ig_breadcrumbs_t){ .items = bc, .count = 3u, .on_click = docs_on_bc_click, .ud = app });
                        docs_wire_bc_hrefs(ctx, bc_row);
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_y = IG_CENTER, .wrap = true }) {
                            IG_TEXT(chap_pill, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                            });
                            IG_BUTTON(&(ig_btn_t){
                                .label = "API Reference", .a11y_label = "Open central C11 API Reference",
                                .href = "#/docs/api",
                                .icon = IG_ICON_CODE, .variant = IG_BTN_GHOST,
                                .on_click = docs_on_open_api_ref, .ud = app,
                                .show_from_bp = IG_FROM_BP(IG_BP_MD),
                            });
                            topics_btn = IG_BUTTON(&(ig_btn_t){
                                .label = "Topics", .a11y_label = "Toggle docs sidebar",
                                .icon = IG_ICON_MENU, .variant = IG_BTN_GHOST,
                                .on_click = docs_on_toggle_sidebar, .ud = app,
                            });
                        }
                    }

                    docs_mount_chapter_body(ctx, app, idx, pg, guide, compact);

                    /* 7. Prev / Next Chapter Course Footer */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_x = IG_SPACE_BETWEEN,
                                          .wrap = true, .w = ig_pct(100.0f) }) {
                        if (idx > 0u) {
                            const site_doc_guide_t *prev_g = site_get_doc_guide(idx - 1u);
                            char prev_href[48];
                            snprintf(prev_href, sizeof(prev_href), "#/docs/%s", k_site_doc_meta[idx - 1u].slug);
                            IG_BUTTON(&(ig_btn_t){
                                .label = compact ? "Previous" : prev_g->sidebar_label, .a11y_label = "Previous chapter",
                                .href = prev_href,
                                .icon = IG_ICON_CHEVRON_LEFT, .variant = IG_BTN_SURFACE,
                                .on_click = docs_on_prev, .ud = app,
                            });
                        } else {
                            IG_SPACER();
                        }
                        if (idx + 1u < SITE_DOC_COUNT) {
                            const site_doc_guide_t *next_g = site_get_doc_guide(idx + 1u);
                            char next_href[48];
                            snprintf(next_href, sizeof(next_href), "#/docs/%s", k_site_doc_meta[idx + 1u].slug);
                            IG_BUTTON(&(ig_btn_t){
                                .label = compact ? "Next" : next_g->sidebar_label, .a11y_label = "Next chapter",
                                .href = next_href,
                                .icon = IG_ICON_CHEVRON_RIGHT, .variant = IG_BTN_TINTED,
                                .on_click = docs_on_next, .ud = app,
                            });
                        }
                    }
                }
            }
        }
    }
    docs_topics_btn_rt_t *trt = (docs_topics_btn_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_topics_btn_rt_t));
    if (trt) {
        trt->app = app;
        trt->btn = topics_btn;
        (void)ig_effect_create(ctx, docs_topics_btn_sync, trt);
    }
}

#include "site_docs_sidebar.h"

#endif /* IGNI_FLAGSHIP_SITE_VIEW_DOCS_H */
