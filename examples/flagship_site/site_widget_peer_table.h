#ifndef IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H
#define IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_data/site_copy_blob_z.h"

/* ==================== Interactive 8-Peer Comparison Table ==================== */
/* Order: Native GPU -> Classic Native -> Cross-Platform -> Web */
#define k_site_peer_meta SC_GET_ARR(peer_meta)
#define k_site_peer_rows SC_GET_ARR(peer_rows)

static void site_peer_mount_mobile_cards(ig_ctx_t *ctx, int32_t peer, const char *const *cells) {
    VIEW(ctx) {
    COL(
        .gap = rem(0.55f), .w = pct(100.0f),
        .show_until_bp = IG_UNTIL_BP(IG_BP_SM)
    ) {
        for (uint32_t r = 0u; r < 7u; r++) {
            BOX(
                .dir = IG_DIR_COL, .gap = rem(0.35f),
                            .pad = pad_xy_rem(0.95f, 0.75f), .w = pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                            .inner_rim = 0.145f
            ) {
                TEXT(cells[r * 3u + 0u],
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                );
                COL(.gap = rem(0.10f), .w = pct(100.0f)) {
                    TEXT("Igni " IGNI_VERSION_TAG,
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG
                    );
                    TEXT(cells[r * 3u + 1u],
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                    );
                }
                COL(.gap = rem(0.10f), .w = pct(100.0f)) {
                    TEXT(k_site_peer_meta[peer].header,
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .overflow = IG_TEXT_ELLIPSIS
                    );
                    TEXT(cells[r * 3u + 2u],
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true
                    );
                }
            }
        }
    }
    }
}

static void site_peer_mount_table(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t peer = ig_sig_get_i32(ctx, app->bench_peer_idx);
    if (peer < 0 || (uint32_t)peer >= SITE_PEER_COUNT) peer = 0;

    const char *const *cells = (const char *const *)k_site_peer_rows[peer];

    ig_table_col_t cols[3] = {
        { "Capability",                    0.90f, false },
        { "Igni " IGNI_VERSION_TAG,        1.45f, false },
        { k_site_peer_meta[peer].header,   1.45f, false },
    };

    MOUNT(ctx, parent) {
        /* Declarative breakpoint swap: stacked cards on XS/SM (<= 34rem), 3-column table on MD+ */
        site_peer_mount_mobile_cards(ctx, peer, cells);
        BOX(
            .w = pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true,
                        .show_from_bp = IG_FROM_BP(IG_BP_MD)
        ) {
            BOX(
                .w = pct(100.0f), .min_w = rem(28.0f)
            ) {
                ig_node_t tbl = TABLE(
                    .cols       = cols,
                    .col_count  = 3u,
                    .cells      = cells,
                    .row_count  = 7u,
                    .a11y_label = "Framework comparison table"
                );
                ig_node_t inner = ig_node_first_child(ctx, tbl);
                ig_node_t hrow  = !ig_node_is_null(inner) ? ig_node_first_child(ctx, inner) : IG_NODE_NULL;
                ig_node_t hc0   = !ig_node_is_null(hrow)  ? ig_node_first_child(ctx, hrow)  : IG_NODE_NULL;
                ig_node_t hc1   = !ig_node_is_null(hc0)   ? ig_node_next_sibling(ctx, hc0)  : IG_NODE_NULL;
                ig_node_t htxt1 = !ig_node_is_null(hc1)   ? ig_node_first_child(ctx, hc1)   : IG_NODE_NULL;
                if (!ig_node_is_null(htxt1)) {
                    ig_node_set_fg_tok(ctx, htxt1, IG_TOK_ACCENT_FG);
                }
            }
        }
    }
}

typedef struct site_peer_bar_rt site_peer_bar_rt_t;

typedef struct {
    site_peer_bar_rt_t *rt;
    int32_t             idx;
} site_peer_pill_ud_t;

struct site_peer_bar_rt {
    site_app_t          *app;
    ig_node_t            pills[SITE_PEER_COUNT];
    ig_node_t            lbls[SITE_PEER_COUNT];
    site_peer_pill_ud_t  items[SITE_PEER_COUNT];
    int32_t              hovered_idx;
};

static void site_peer_pill_apply(ig_ctx_t *ctx, site_peer_bar_rt_t *rt, int32_t idx, int32_t active) {
    if (!ctx || !rt || idx < 0 || (uint32_t)idx >= SITE_PEER_COUNT) return;
    if (!ig_node_is_alive(ctx, rt->pills[idx])) return;
    bool sel = (idx == active);
    bool hov = (!sel && idx == rt->hovered_idx);
    ig_style_t st = *ig_node_get_style(ctx, rt->pills[idx]);
    st.bg_kind       = IG_BG_SOLID;
    st.bg_tok        = sel ? IG_TOK_SURFACE_TINTED
                           : (hov ? IG_TOK_SURFACE_HIGHEST : IG_TOK_SURFACE_ELEVATED);
    st.border_tok    = IG_TOK_NONE;
    st.border_w      = 0.0f;
    st.elev          = sel ? IG_ELEV_1 : IG_ELEV_0;
    st.inner_rim     = sel ? 0.18f : (hov ? 0.14f : 0.095f);
    st.tactile_sheen = sel;
    ig_node_set_style(ctx, rt->pills[idx], &st);
    if (ig_node_is_alive(ctx, rt->lbls[idx])) {
        ig_node_set_fg_tok(ctx, rt->lbls[idx],
                           sel ? IG_TOK_ACCENT_FG
                               : (hov ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY));
    }
}

static void site_peer_bar_sync(ig_ctx_t *ctx, void *ud) {
    site_peer_bar_rt_t *rt = (site_peer_bar_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    int32_t cur = ig_sig_get_i32(ctx, rt->app->bench_peer_idx);
    if (cur < 0 || (uint32_t)cur >= SITE_PEER_COUNT) cur = 0;
    for (uint32_t i = 0u; i < SITE_PEER_COUNT; i++) {
        bool sel = ((int32_t)i == cur);
        if (ig_node_is_alive(ctx, rt->pills[i])) {
            ig_a11y_set_states(ctx, rt->pills[i], IG_A11Y_STATE_SELECTED, sel);
            ig_a11y_set_states(ctx, rt->pills[i], IG_A11Y_STATE_ROVING_SKIP, !sel);
        }
        site_peer_pill_apply(ctx, rt, (int32_t)i, cur);
    }
}

static void site_peer_pill_select(ig_ctx_t *ctx, site_peer_bar_rt_t *rt, int32_t idx, bool move_focus) {
    if (!ctx || !rt || !rt->app || idx < 0 || (uint32_t)idx >= SITE_PEER_COUNT) return;
    ig_sig_set_i32(ctx, rt->app->bench_peer_idx, idx);
    if (move_focus && ig_node_is_alive(ctx, rt->pills[idx])) {
        ig_focus_set(ctx, rt->pills[idx]);
    }
}

static void site_peer_pill_on_click(ig_ev_t *ev, void *ud) {
    site_peer_pill_ud_t *it = (site_peer_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !it || !it->rt) return;
    site_peer_pill_select(ev->ctx, it->rt, it->idx, false);
}

static void site_peer_pill_on_key(ig_ev_t *ev, void *ud) {
    site_peer_pill_ud_t *it = (site_peer_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !it || !it->rt) return;
    int32_t nxt = it->idx;
    if (ev->key == IG_KEY_RIGHT || ev->key == IG_KEY_DOWN) {
        nxt = (it->idx + 1) % (int32_t)SITE_PEER_COUNT;
    } else if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_UP) {
        nxt = (it->idx + (int32_t)SITE_PEER_COUNT - 1) % (int32_t)SITE_PEER_COUNT;
    } else if (ev->key == IG_KEY_HOME) {
        nxt = 0;
    } else if (ev->key == IG_KEY_END) {
        nxt = (int32_t)SITE_PEER_COUNT - 1;
    } else if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        ev->prevent_default = true;
        site_peer_pill_select(ev->ctx, it->rt, it->idx, false);
        return;
    } else {
        return;
    }
    ev->prevent_default = true;
    site_peer_pill_select(ev->ctx, it->rt, nxt, true);
}

static void site_peer_pill_on_enter(ig_ev_t *ev, void *ud) {
    site_peer_pill_ud_t *it = (site_peer_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !it || !it->rt || !it->rt->app) return;
    it->rt->hovered_idx = it->idx;
    int32_t cur = ig_sig_get_i32(ev->ctx, it->rt->app->bench_peer_idx);
    if (cur < 0 || (uint32_t)cur >= SITE_PEER_COUNT) cur = 0;
    site_peer_pill_apply(ev->ctx, it->rt, it->idx, cur);
}

static void site_peer_pill_on_leave(ig_ev_t *ev, void *ud) {
    site_peer_pill_ud_t *it = (site_peer_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !it || !it->rt || !it->rt->app) return;
    if (it->rt->hovered_idx == it->idx) it->rt->hovered_idx = -1;
    int32_t cur = ig_sig_get_i32(ev->ctx, it->rt->app->bench_peer_idx);
    if (cur < 0 || (uint32_t)cur >= SITE_PEER_COUNT) cur = 0;
    site_peer_pill_apply(ev->ctx, it->rt, it->idx, cur);
}

static void site_mount_peer_comparison(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    VIEW(ctx) {

    site_peer_bar_rt_t *rt = (site_peer_bar_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(site_peer_bar_rt_t));
    if (rt) {
        rt->app         = app;
        rt->hovered_idx = -1;
    }

    COL(.gap = rem(0.85f), .w = pct(100.0f)) {
        COL(.gap = rem(0.25f), .w = pct(100.0f)) {
            TEXT("ARCHITECTURE BENCHMARKS",
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true
            );
            ig_node_t h2 = TEXT("How Igni Compares",
                .role = IG_TYPE_H2,
                .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
            );
            ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
            ig_a11y_set_heading_level(ctx, h2, 2u);
        }
        ROW(
            .gap = rem(0.35f), .align_y = IG_CENTER,
            .wrap = true, .w = pct(100.0f)
        ) {
            ig_node_t bar = ig_builder_parent(ctx);
            ig_a11y_set_role(ctx, bar, IG_A11Y_ROLE_TABLIST);
            ig_a11y_set_label(ctx, bar, "Compare Igni against peer framework");
            for (uint32_t i = 0u; i < SITE_PEER_COUNT; i++) {
                ig_node_t pill = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .pad = ig_pad_xy_rem(0.75f, 0.34f),
                                .min_w = ig_rem(2.35f), .min_h = ig_rem(2.15f),
                                .cursor = IG_CURSOR_POINTER,
                    .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 9.0f, .inner_rim = 0.095f,
                    .role   = IG_A11Y_ROLE_TAB,
                    .a11y_label = k_site_peer_meta[i].a11y_label,
                });
                ig_a11y_set_states(ctx, pill, IG_A11Y_STATE_FOCUSABLE, true);
                ig_node_t lbl = IG_NODE_NULL;
                INTO(pill) {
                    lbl = TEXT(k_site_peer_meta[i].pill,
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true
                    );
                }
                if (rt) {
                    rt->pills[i]     = pill;
                    rt->lbls[i]      = lbl;
                    rt->items[i].rt  = rt;
                    rt->items[i].idx = (int32_t)i;
                    ig_node_on(ctx, pill, IG_EV_CLICK,         false, site_peer_pill_on_click, &rt->items[i]);
                    ig_node_on(ctx, pill, IG_EV_KEY_DOWN,      false, site_peer_pill_on_key,   &rt->items[i]);
                    ig_node_on(ctx, pill, IG_EV_POINTER_ENTER, false, site_peer_pill_on_enter, &rt->items[i]);
                    ig_node_on(ctx, pill, IG_EV_POINTER_LEAVE, false, site_peer_pill_on_leave, &rt->items[i]);
                }
            }
        }
        if (rt) {
            ig_effect_create(ctx, site_peer_bar_sync, rt);
        }
        IG_REACTIVE_SLOT(app->bench_peer_idx, site_peer_mount_table, app);
    }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H */
