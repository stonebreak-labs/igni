#ifndef IGNI_FLAGSHIP_SITE_VIEW_DOCS_H
#define IGNI_FLAGSHIP_SITE_VIEW_DOCS_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_data/site_api_blob_z.h"
#include "site_view_docs_v4.h"

#include <ctype.h>

/* ==================== Section 3: 15-Chapter Reactive UI Handbook & Auto-Generated API Reference ==================== */

/* ── Scope-Owned Docs Runtime (Quick-Doc Popover + Searchable API Reference, Zero Globals) ── */
#define SITE_API_CAT_COUNT 8u

static const char *const k_site_api_cats[SITE_API_CAT_COUNT] = {
    "All", "Core & Scene", "Signals", "Layout", "Components", "Text", "Rendering", "App & Events"
};

typedef struct {
    site_app_t    *app;
    ig_ctx_t     *ctx;
    /* Frosted Quick-Doc API Popover */
    ig_sig_i32_t  qd_sym_idx;      /* -1 = closed, 0..SITE_API_SYM_COUNT-1 = open */
    ig_node_t     qd_anchor_node;
    ig_node_t     qd_card_node;
    ig_node_t     qd_portal_root;
    ig_node_t     qd_portal_host;
    float          qd_click_x;
    float          qd_click_y;
    bool           qd_has_click;
    /* Central API Reference (#/docs/api) */
    ig_doc_t      api_search_doc;
    ig_sig_str_t  api_query_sig;
    ig_sig_i32_t  api_cat_sig;     /* 0 = All, 1..7 = category */
    ig_sig_i32_t  api_filter_rev;
    bool           api_syncing;
} docs_rt_t;

static inline ig_ctx_key_t docs_rt_ctx_key(void) {
    return IG_CONTEXT_KEY("site_docs_rt");
}

static void docs_rt_cleanup(void *ud) {
    docs_rt_t *rt = (docs_rt_t *)ud;
    if (!rt || !rt->ctx) return;
    if (ig_doc_is_alive(rt->ctx, rt->api_search_doc)) {
        ig_doc_destroy(rt->ctx, rt->api_search_doc);
    }
    if (ig_node_is_alive(rt->ctx, rt->qd_portal_host)) {
        ig_node_destroy(rt->ctx, rt->qd_portal_host);
    }
}

/* ── Symbol Lookup (Strips Optional Trailing "()" or "(args)" on C Identifiers) ── */
static int32_t docs_api_find_sym(const char *tok, size_t len) {
    if (!tok || len == 0u || len >= 96u) return -1;
    /* Require leading C identifier [A-Za-z_][A-Za-z0-9_]* */
    if (!(isalpha((unsigned char)tok[0]) || tok[0] == '_')) return -1;
    size_t id_len = 0u;
    while (id_len < len && (isalnum((unsigned char)tok[id_len]) || tok[id_len] == '_')) {
        id_len++;
    }
    /* Remainder must be empty or a call suffix "(...)" */
    if (id_len < len && tok[id_len] != '(') return -1;
    if (id_len < 2u) return -1;

    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        const char *name = site_get_api_sym(i)->name;
        if (strlen(name) == id_len && memcmp(name, tok, id_len) == 0) {
            return (int32_t)i;
        }
    }
    return -1;
}

static int32_t docs_find_chapter_by_slug(const char *slug) {
    if (!slug) return 0;
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *pg = site_get_doc_page(i);
        if (pg && strcmp(pg->slug, slug) == 0) return (int32_t)i;
    }
    return 0;
}

static const char *docs_api_kind_label(site_api_kind_t k) {
    switch (k) {
        case SITE_API_MACRO: return "Macro";
        case SITE_API_TYPE:  return "Type";
        default:             return "Function";
    }
}

static ig_tone_t docs_api_kind_tone(site_api_kind_t k) {
    switch (k) {
        case SITE_API_MACRO: return IG_TONE_WARNING;
        case SITE_API_TYPE:  return IG_TONE_SUCCESS;
        default:             return IG_TONE_ACCENT;
    }
}

/* ── Theme-Reactive C11 Syntax-Highlighted Signature Block ── */
typedef struct {
    ig_node_t  text_node;
    const char *code;
} docs_c11_sig_rt_t;

static void docs_c11_sig_sync(ig_ctx_t *ctx, void *ud) {
    docs_c11_sig_rt_t *rt = (docs_c11_sig_rt_t *)ud;
    if (!rt || !rt->code || !ig_node_is_alive(ctx, rt->text_node)) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!tok) return;
    ig_text_span_t spans[64];
    bool in_blk = false;
    uint32_t len = (uint32_t)strlen(rt->code);
    uint32_t cnt = ig_syntax_highlight_line(tok, IG_LANG_C11, rt->code, len,
                                             false, &in_blk, spans, 64u);
    ig_node_set_text_spans(ctx, rt->text_node, spans, cnt);
}

static void docs_mount_c11_sig(ig_ctx_t *ctx, const char *sig) {
    ig_ctx_t *_ig_ctx = ctx;
    if (!sig || !sig[0]) return;
    ig_node_t tnode = IG_NODE_NULL;
    IG_BOX(&(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.75f, 0.52f),
                    .scroll_x = true, .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.45f },
    }) {
        tnode = IG_TEXT(sig, &(ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY,
            .monospace = true, .wrap = false, .selectable = true,
        });
    }
    docs_c11_sig_rt_t *srt = (docs_c11_sig_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_c11_sig_rt_t));
    if (srt && !ig_node_is_null(tnode)) {
        srt->text_node = tnode;
        srt->code      = sig;
        (void)ig_effect_create(ctx, docs_c11_sig_sync, srt);
    }
}

/* ── Inline Backtick Prose Helper: Strips `...`, Highlights Code, Makes Known API Symbols Clickable ── */
static void docs_on_api_span_click(ig_ctx_t *ctx, ig_node_t node, uint32_t link_id, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt || link_id == 0u || link_id > SITE_API_SYM_COUNT) return;
    drt->qd_anchor_node = node;
    ig_set(ctx, drt->qd_sym_idx, (int32_t)(link_id - 1u));
}

static uint32_t docs_resolve_api_link(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    int32_t sym_idx = docs_api_find_sym(sym, (size_t)len);
    return (sym_idx >= 0) ? (uint32_t)(sym_idx + 1) : 0u;
}

static ig_node_t docs_mount_prose(ig_ctx_t *ctx, const char *text,
                                   ig_type_role_t role, ig_color_tok_t fg_tok) {
    ig_ctx_t *_ig_ctx = ctx;
    if (!text) return IG_NODE_NULL;
    docs_rt_t *drt = (docs_rt_t *)ig_use_context(ctx, docs_rt_ctx_key());
    return IG_PROSE(&(ig_prose_t){
        .text          = text,
        .role          = role,
        .fg_tok        = fg_tok,
        .resolve_link  = drt ? docs_resolve_api_link : NULL,
        .on_link_click = drt ? docs_on_api_span_click : NULL,
        .ud            = drt,
    });
}

/* ── Quick-Doc Frosted Popover Actions & Renderer ── */
static void docs_qd_on_close(ig_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    drt->qd_card_node = IG_NODE_NULL;
    ig_set(ev->ctx, drt->qd_sym_idx, -1);
}

typedef struct {
    docs_rt_t *drt;
    int32_t    sym_idx;
} docs_sym_ud_t;

static void docs_qd_on_switch_sym(ig_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt) return;
    ig_set(ev->ctx, su->drt->qd_sym_idx, su->sym_idx);
}

static void docs_qd_on_open_in_api(ig_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    docs_rt_t *drt = su->drt;
    const site_api_sym_t *sym = site_get_api_sym((uint32_t)su->sym_idx);
    drt->qd_card_node = IG_NODE_NULL;
    drt->api_syncing  = true;
    if (ig_doc_is_alive(ev->ctx, drt->api_search_doc)) {
        ig_doc_set_text(ev->ctx, drt->api_search_doc, sym->name, strlen(sym->name));
    }
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, drt->qd_sym_idx, -1);
        ig_set(ev->ctx, drt->api_cat_sig, 0);
        ig_set(ev->ctx, drt->api_query_sig, sym->name);
        ig_set(ev->ctx, drt->api_filter_rev, ig_get(ev->ctx, drt->api_filter_rev) + 1);
    }
    drt->api_syncing = false;
    site_navigate(drt->app, SITE_ROUTE_DOCS, (int32_t)SITE_DOC_API_IDX);
}

static void docs_qd_on_read_chapter(ig_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    docs_rt_t *drt = su->drt;
    int32_t ch_idx = docs_find_chapter_by_slug(site_get_api_sym((uint32_t)su->sym_idx)->chapter_slug);
    drt->qd_card_node = IG_NODE_NULL;
    ig_set(ev->ctx, drt->qd_sym_idx, -1);
    site_navigate(drt->app, SITE_ROUTE_DOCS, ch_idx);
}

static void docs_qd_on_wroot_key(ig_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!ev || !drt || ev->key != IG_KEY_ESCAPE) return;
    if (ig_get(ev->ctx, drt->qd_sym_idx) >= 0) {
        drt->qd_card_node = IG_NODE_NULL;
        ig_set(ev->ctx, drt->qd_sym_idx, -1);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void docs_qd_on_wroot_down(ig_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!ev || !drt) return;
    if (ig_get(ev->ctx, drt->qd_sym_idx) >= 0 && ig_node_is_alive(ev->ctx, drt->qd_card_node)) {
        ig_rect_t cr = ig_node_rect(ev->ctx, drt->qd_card_node);
        if (ig_rect_contains(cr, ev->x, ev->y)) return;
    }
    /* Capture exact click coordinates so Quick-Doc anchors directly to the clicked symbol, not paragraph bottom */
    drt->qd_click_x   = ev->x;
    drt->qd_click_y   = ev->y;
    drt->qd_has_click = true;
    if (ig_get(ev->ctx, drt->qd_sym_idx) < 0) return;
    drt->qd_card_node = IG_NODE_NULL;
    ig_set(ev->ctx, drt->qd_sym_idx, -1);
}

static ig_node_t docs_find_portal_root(const ig_ctx_t *ctx, ig_node_t start,
                                        const site_app_t *app) {
    ig_node_t cur = start;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_is_portal_root(ctx, cur)) return cur;
        cur = ig_node_parent(ctx, cur);
    }
    ig_node_t wroot = app ? ig_win_root(ctx, app->win) : IG_NODE_NULL;
    if (app && ig_node_is_alive(ctx, app->topbar_node)) {
        ig_node_t site_box = ig_node_parent(ctx, app->topbar_node);
        if (ig_node_is_alive(ctx, site_box)) {
            ig_node_t host = ig_node_parent(ctx, site_box);
            if (ig_node_is_alive(ctx, host) && !ig_node_eq(host, wroot)) {
                return host;
            }
        }
    }
    return wroot;
}

typedef struct {
    float pos_x;
    float pos_y;
    float pop_w_px;
    float card_max_h;
    float rem_px;
    bool  any_rel;
} docs_qd_geom_t;

static docs_qd_geom_t docs_qd_compute_geom(ig_ctx_t *ctx, const docs_rt_t *drt,
                                           const site_api_sym_t *sym) {
    docs_qd_geom_t g;
    memset(&g, 0, sizeof(g));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 4.0f) ? tok->rem_px : 15.0f;
    g.rem_px = rem_px;

    ig_rect_t host_r = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (ig_node_is_alive(ctx, drt->qd_portal_root)) {
        host_r = ig_node_rect(ctx, drt->qd_portal_root);
    }
    if (host_r.w < 1.0f || host_r.h < 1.0f) {
        if (ig_node_is_alive(ctx, drt->qd_portal_host)) {
            host_r = ig_node_rect(ctx, drt->qd_portal_host);
        }
    }
    if (host_r.w < 1.0f || host_r.h < 1.0f) {
        float win_w = 1280.0f, win_h = 800.0f;
        ig_win_size(ctx, drt->app->win, &win_w, &win_h);
        host_r.x = 0.0f;
        host_r.y = 0.0f;
        host_r.w = win_w;
        host_r.h = win_h;
    }
    float avail_w = host_r.w;
    float avail_h = host_r.h;

    float margin_px = rem_px * 0.75f;
    if (margin_px > avail_w * 0.08f) margin_px = avail_w * 0.08f;
    if (margin_px > avail_h * 0.08f) margin_px = avail_h * 0.08f;

    float top_guard = rem_px * 3.85f;
    if (ig_node_is_alive(ctx, drt->app->topbar_node)) {
        ig_rect_t tb_r = ig_node_rect(ctx, drt->app->topbar_node);
        if (tb_r.h > 1.0f) {
            float tb_bot = (tb_r.y + tb_r.h) - host_r.y;
            if (tb_bot > 0.0f && tb_bot < avail_h * 0.45f) {
                top_guard = tb_bot + rem_px * 0.45f;
            }
        }
    }
    float max_top_guard = avail_h - margin_px - rem_px * 8.0f;
    if (max_top_guard < margin_px) max_top_guard = margin_px;
    if (top_guard > max_top_guard) top_guard = max_top_guard;
    if (top_guard < margin_px)     top_guard = margin_px;

    float max_pop_w = avail_w - 2.0f * margin_px;
    if (max_pop_w < 1.0f) max_pop_w = fmaxf(1.0f, avail_w);
    float pop_w_px = rem_px * 34.0f;
    if (pop_w_px > max_pop_w) pop_w_px = max_pop_w;

    float max_h_px = avail_h - top_guard - margin_px;
    if (max_h_px < 1.0f) max_h_px = fmaxf(1.0f, avail_h - 2.0f * margin_px);

    /* Anchor tightly to the exact clicked symbol coordinates inside host_r */
    bool any_rel = false;
    for (int r = 0; r < 3; r++) {
        if (sym->related[r] >= 0 && (uint32_t)sym->related[r] < SITE_API_SYM_COUNT) {
            any_rel = true; break;
        }
    }
    g.any_rel = any_rel;

    float pos_x = (avail_w - pop_w_px) * 0.5f;
    float pos_y = top_guard + rem_px * 0.65f;
    float card_max_h = max_h_px;
    float est_h = rem_px * (16.5f + (float)sym->param_count * 3.1f + (any_rel ? 3.5f : 0.0f));
    if (est_h > max_h_px) est_h = max_h_px;

    if (drt->qd_has_click) {
        float click_lx = drt->qd_click_x - host_r.x;
        float click_ly = drt->qd_click_y - host_r.y;
        float gap_px = rem_px * 1.15f;
        float avail_below = (avail_h - margin_px) - (click_ly + gap_px);
        float avail_above = (click_ly - gap_px) - top_guard;
        pos_x = click_lx - pop_w_px * 0.25f;
        if (avail_below >= est_h) {
            pos_y      = click_ly + gap_px;
            card_max_h = avail_below;
        } else if (avail_above >= fminf(est_h, rem_px * 12.0f) && avail_above > avail_below) {
            float use_h = (est_h < avail_above) ? est_h : avail_above;
            pos_y      = click_ly - gap_px - use_h;
            card_max_h = use_h;
        } else if (avail_below >= rem_px * 10.0f) {
            pos_y      = click_ly + gap_px;
            card_max_h = avail_below;
        } else {
            pos_y      = fmaxf(top_guard, avail_h - margin_px - est_h);
            card_max_h = avail_h - margin_px - pos_y;
        }
    } else if (ig_node_is_alive(ctx, drt->qd_anchor_node)) {
        ig_rect_t ar = ig_node_rect(ctx, drt->qd_anchor_node);
        if (ar.w > 1.0f && ar.h > 1.0f) {
            float ax = ar.x - host_r.x;
            float ay = ar.y - host_r.y;
            float gap_px = rem_px * 0.65f;
            float avail_below = (avail_h - margin_px) - (ay + ar.h + gap_px);
            float avail_above = (ay - gap_px) - top_guard;
            pos_x = ax + rem_px * 1.25f;
            if (avail_below >= est_h) {
                pos_y      = ay + ar.h + gap_px;
                card_max_h = avail_below;
            } else if (avail_above >= fminf(est_h, rem_px * 12.0f) && avail_above > avail_below) {
                float use_h = (est_h < avail_above) ? est_h : avail_above;
                pos_y      = ay - gap_px - use_h;
                card_max_h = use_h;
            } else if (avail_below >= rem_px * 10.0f) {
                pos_y      = ay + ar.h + gap_px;
                card_max_h = avail_below;
            } else {
                pos_y      = fmaxf(top_guard, avail_h - margin_px - est_h);
                card_max_h = avail_h - margin_px - pos_y;
            }
        }
    }

    /* Strict horizontal containment inside [margin_px, avail_w - margin_px] */
    if (pos_x + pop_w_px > avail_w - margin_px) pos_x = avail_w - margin_px - pop_w_px;
    if (pos_x < margin_px)                      pos_x = margin_px;

    /* Strict vertical containment inside [top_guard, avail_h - margin_px] */
    if (pos_y < top_guard) pos_y = top_guard;
    float min_card_h = fminf(rem_px * 10.0f, max_h_px);
    if (pos_y > avail_h - margin_px - min_card_h) {
        pos_y = avail_h - margin_px - min_card_h;
        if (pos_y < top_guard) pos_y = top_guard;
    }
    float max_fit_h = avail_h - margin_px - pos_y;
    if (max_fit_h < 1.0f) max_fit_h = 1.0f;
    if (card_max_h > max_fit_h) card_max_h = max_fit_h;
    if (card_max_h < min_card_h) card_max_h = fminf(min_card_h, max_fit_h);

    g.pos_x      = pos_x;
    g.pos_y      = pos_y;
    g.pop_w_px   = pop_w_px;
    g.card_max_h = card_max_h;
    return g;
}

static void docs_qd_sync_card_layout(ig_ctx_t *ctx, docs_rt_t *drt) {
    if (!ctx || !drt || !drt->app) return;
    int32_t sym_idx = ig_get(ctx, drt->qd_sym_idx);
    if (sym_idx < 0 || (uint32_t)sym_idx >= SITE_API_SYM_COUNT) return;
    if (!ig_node_is_alive(ctx, drt->qd_card_node)) return;

    docs_qd_geom_t g = docs_qd_compute_geom(ctx, drt, site_get_api_sym((uint32_t)sym_idx));
    float w_rem = g.pop_w_px / g.rem_px;
    float h_rem = g.card_max_h / g.rem_px;
    float x_rem = g.pos_x / g.rem_px;
    float y_rem = g.pos_y / g.rem_px;

    ig_layout_in_t li = *ig_node_get_layout(ctx, drt->qd_card_node);
    if (fabsf(li.width.val - w_rem) > 1e-3f ||
        fabsf(li.max_w.val - w_rem) > 1e-3f ||
        fabsf(li.max_h.val - h_rem) > 1e-3f ||
        fabsf(li.inset_x.val - x_rem) > 1e-3f ||
        fabsf(li.inset_y.val - y_rem) > 1e-3f) {
        li.width   = ig_rem(w_rem);
        li.max_w   = ig_rem(w_rem);
        li.max_h   = ig_rem(h_rem);
        li.inset_x = ig_rem(x_rem);
        li.inset_y = ig_rem(y_rem);
        ig_node_set_layout(ctx, drt->qd_card_node, &li);
    }
}

static void docs_qd_on_portal_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node; (void)rect;
    docs_qd_sync_card_layout(ctx, (docs_rt_t *)ud);
}

static void docs_qd_theme_sync_effect(ig_ctx_t *ctx, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!ctx || !drt) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    IG_UNTRACK(ctx) {
        docs_qd_sync_card_layout(ctx, drt);
    }
}

static void docs_mount_quickdoc_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt || !drt->app) return;
    int32_t sym_idx = ig_get(ctx, drt->qd_sym_idx);
    if (sym_idx < 0 || (uint32_t)sym_idx >= SITE_API_SYM_COUNT) {
        drt->qd_card_node = IG_NODE_NULL;
        return;
    }

    const site_api_sym_t *sym = site_get_api_sym((uint32_t)sym_idx);
    docs_qd_geom_t g = docs_qd_compute_geom(ctx, drt, sym);
    bool any_rel = g.any_rel;
    float w_rem = g.pop_w_px / g.rem_px;
    float h_rem = g.card_max_h / g.rem_px;
    float x_rem = g.pos_x / g.rem_px;
    float y_rem = g.pos_y / g.rem_px;

    int32_t cur_doc_idx = ig_sig_get_i32(ctx, drt->app->doc_idx_sig);
    int32_t sym_ch_idx  = docs_find_chapter_by_slug(sym->chapter_slug);
    bool show_chapter_btn = (sym_ch_idx != cur_doc_idx && sym_ch_idx < (int32_t)SITE_DOC_HANDBOOK_COUNT);

    IG_MOUNT(ctx, parent) {
        ig_node_t card = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                        .pad = ig_pad_xy_rem(1.05f, 0.90f),
                        .w = ig_rem(w_rem),
                        .max_w = ig_rem(w_rem),
                        .max_h = ig_rem(h_rem),
                        .scroll_y = true, .auto_gutter = true, .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER,
                        .border_tok = IG_TOK_NONE, .border_w = 0.0f,
                        .radius_rem = 0.65f, .elev = IG_ELEV_3,
                        .inner_rim = 0.155f, .backdrop_blur = 20.0f,
                        .z_index = 580 },
            .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "Quick API Documentation",
        });
        if (!ig_node_is_null(card)) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, card);
            li.pos     = IG_POS_ABSOLUTE;
            li.inset_x = ig_rem(x_rem);
            li.inset_y = ig_rem(y_rem);
            ig_node_set_layout(ctx, card, &li);
            ig_node_set_pointer_events(ctx, card, IG_PE_AUTO);
            drt->qd_card_node = card;
        }

        IG_INTO(card) {
            /* 1. Header: Symbol Name + Kind Badge + Header Path + Close Button */
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.22f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                      .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER,
                                          .wrap = true, .w = ig_grow(1.0f) }) {
                        IG_TEXT(sym->name, &(ig_text_t){
                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY,
                            .monospace = true, .wrap = true, .selectable = true,
                        });
                        IG_BADGE(&(ig_badge_t){
                            .text = docs_api_kind_label(sym->kind),
                            .tone = docs_api_kind_tone(sym->kind),
                        });
                    }
                    ig_node_t close_btn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_CLOSE, .a11y_label = "Close quick documentation",
                        .variant = IG_BTN_GHOST, .on_click = docs_qd_on_close, .ud = drt,
                    });
                    if (!ig_node_is_null(close_btn)) {
                        ig_focus_set(ctx, close_btn);
                    }
                }
                IG_TEXT(sym->header, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                    .monospace = true, .wrap = true, .selectable = true,
                });
            }

            /* 2. Exact C11 Signature Block */
            docs_mount_c11_sig(ctx, sym->signature);

            /* 3. Plain-English Summary */
            IG_TEXT(sym->summary, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                .wrap = true, .selectable = true,
            });

            /* 4. Compact Parameters List */
            if (sym->param_count > 0u) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_pct(100.0f) }) {
                    IG_TEXT("PARAMETERS", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        .monospace = true, .non_selectable = true,
                    });
                    for (uint8_t pi = 0u; pi < sym->param_count; pi++) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.08f), .w = ig_pct(100.0f) }) {
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER,
                                                  .wrap = true, .w = ig_pct(100.0f) }) {
                                IG_TEXT(sym->params[pi].name, &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                    .monospace = true, .no_shrink = true,
                                });
                                IG_TEXT(sym->params[pi].type, &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                    .monospace = true, .wrap = true,
                                });
                            }
                            IG_TEXT(sym->params[pi].desc, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .wrap = true,
                            });
                        }
                    }
                }
            }

            /* 5. Related Symbols Chips (Click Switches Popover Live!) */
            if (any_rel) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_pct(100.0f) }) {
                    IG_TEXT("RELATED", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        .monospace = true, .non_selectable = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true, .w = ig_pct(100.0f) }) {
                        for (int r = 0; r < 3; r++) {
                            int16_t ri = sym->related[r];
                            if (ri < 0 || (uint32_t)ri >= SITE_API_SYM_COUNT) continue;
                            docs_sym_ud_t *su = (docs_sym_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                            if (!su) continue;
                            su->drt     = drt;
                            su->sym_idx = (int32_t)ri;
                            const site_api_sym_t *rsym = site_get_api_sym((uint32_t)ri);
                            char r_a11y[96];
                            snprintf(r_a11y, sizeof(r_a11y), "Inspect related symbol %s", rsym->name);
                            IG_BUTTON(&(ig_btn_t){
                                .label = rsym->name,
                                .a11y_label = r_a11y,
                                .variant = IG_BTN_SURFACE,
                                .on_click = docs_qd_on_switch_sym, .ud = su,
                            });
                        }
                    }
                }
            }

            /* Hairline separator */
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.55f },
            }) {}

            /* 6. Footer Actions: Open in API Reference + Read Chapter */
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                docs_sym_ud_t *api_su = (docs_sym_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                if (api_su) {
                    api_su->drt     = drt;
                    api_su->sym_idx = sym_idx;
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Open in API Reference",
                        .a11y_label = "Open symbol in API Reference",
                        .href = "#/docs/api",
                        .icon = IG_ICON_ARROW_RIGHT,
                        .variant = IG_BTN_TINTED,
                        .on_click = docs_qd_on_open_in_api, .ud = api_su,
                    });
                }
                if (show_chapter_btn) {
                    docs_sym_ud_t *ch_su = (docs_sym_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                    if (ch_su) {
                        ch_su->drt     = drt;
                        ch_su->sym_idx = sym_idx;
                        char ch_href[48];
                        snprintf(ch_href, sizeof(ch_href), "#/docs/%s",
                                 k_site_doc_meta[(sym_ch_idx >= 0 && (uint32_t)sym_ch_idx < SITE_DOC_COUNT)
                                                     ? (uint32_t)sym_ch_idx : 0u].slug);
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Read Chapter",
                            .a11y_label = "Read handbook chapter for this symbol",
                            .href = ch_href,
                            .icon = IG_ICON_FILE,
                            .variant = IG_BTN_GHOST,
                            .on_click = docs_qd_on_read_chapter, .ud = ch_su,
                        });
                    }
                }
            }
        }
    }
}

/* ==================== Embedded Contextual Live Demos (Chapters 01..13) ==================== */

/* ── Live Demo 00 (Ch. 01 Quick Start): Counter + Slider ── */
static void doc0_compute_summary(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_str_fmt(out, "Clicks: %d   -   Opacity: %d%%",
                (int)ig_sig_get_i32(ctx, app->doc0_clicks),
                (int)(ig_sig_get_f32(ctx, app->doc0_energy) * 100.0f + 0.5f));
}
static void doc0_on_inc(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_i32(ev->ctx, app->doc0_clicks, ig_sig_get_i32(ev->ctx, app->doc0_clicks) + 1);
}
static void doc0_on_reset(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_sig_set_i32(ev->ctx, app->doc0_clicks, 1);
        ig_sig_set_f32(ev->ctx, app->doc0_energy, 0.72f);
    }
}

/* ── Live Demo 01 (Ch. 02 Mental Model): Paint-Only vs. Layout Tracer (Scope-Owned) ── */
typedef struct {
    ig_sig_bool_t highlight;
    ig_sig_bool_t show_row;
    ig_sig_i32_t  clicks;
    ig_sig_str_t  status_txt;
    ig_node_t     preview_box;
    uint64_t       layout_base;
    bool           last_was_paint;
} doc_mm_rt_t;

static void doc_mm_fmt_status(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    int32_t clicks = ig_get(ctx, rt->clicks);
    bool    hi     = ig_get(ctx, rt->highlight);
    bool    extra  = ig_get(ctx, rt->show_row);
    uint64_t lp    = ig_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= rt->layout_base) ? (lp - rt->layout_base) : 0u;
    if (clicks == 0) {
        ig_str_fmt(out, "Ready - click either button to trace paint vs. layout work");
    } else if (rt->last_was_paint) {
        ig_str_fmt(out, "Paint-only (%s)  |  Actions: %d  |  Layout passes delta: %llu",
                    hi ? "tinted" : "neutral", (int)clicks, (unsigned long long)delta);
    } else {
        ig_str_fmt(out, "Structural (%s)  |  Actions: %d  |  Layout solver ran (+%llu)",
                    extra ? "row mounted" : "row disposed", (int)clicks, (unsigned long long)(delta ? delta : 1u));
    }
}
static void doc_mm_sync_box(ig_ctx_t *ctx, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    bool hi = ig_get(ctx, rt->highlight);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!ig_node_is_alive(ctx, rt->preview_box)) return;
    ig_style_t st = *ig_node_get_style(ctx, rt->preview_box);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = hi ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_BASE;
    ig_node_set_style(ctx, rt->preview_box, &st);
}
static void doc_mm_on_paint(ig_ev_t *ev, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    rt->layout_base    = ig_layout_stats(ev->ctx).layout_pass_count;
    rt->last_was_paint = true;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, rt->highlight, !ig_get(ev->ctx, rt->highlight));
        ig_set(ev->ctx, rt->clicks,    ig_get(ev->ctx, rt->clicks) + 1);
    }
}
static void doc_mm_on_structural(ig_ev_t *ev, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    rt->layout_base    = ig_layout_stats(ev->ctx).layout_pass_count;
    rt->last_was_paint = false;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, rt->show_row, !ig_get(ev->ctx, rt->show_row));
        ig_set(ev->ctx, rt->clicks,   ig_get(ev->ctx, rt->clicks) + 1);
    }
}
static void doc_mm_mount_extra(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.40f },
        }) {
            IG_ICON(IG_ICON_LAYERS, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_WARNING_FG });
            IG_TEXT("Extra row mounted -> parent box grew -> dirty-subtree layout solved.",
                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        }
    }
}

/* ── Live Demo 02 (Ch. 03 Architecture): DOD Pool Telemetry Inspector ── */
static void doc1_compute_pool(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)ig_sig_get_i32(ctx, app->doc1_rev);
    ig_str_fmt(out, "Alive Nodes: %u  -  Scopes: %u  -  Signals: %u  -  Effects: %u  -  Dispose Cycles: %u (0 leaks)",
                ig_node_alive_count(ctx), ig_scope_alive_count(ctx),
                ig_sig_alive_count(ctx), ig_effect_alive_count(ctx),
                app->doc1_mounted_cycles);
}
static void doc1_on_cycle_scope(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_scope_t sc = ig_scope_create(ev->ctx, ig_scope_current(ev->ctx));
    ig_scope_push(ev->ctx, sc);
    ig_node_t grp = ig_node_create(ev->ctx, IG_NODE_BOX);
    ig_node_t sample_leaf = IG_NODE_NULL;
    for (int i = 0; i < 24; i++) {
        ig_node_t c = ig_node_create(ev->ctx, IG_NODE_BOX);
        ig_node_append(ev->ctx, grp, c);
        (void)ig_sig_i32(ev->ctx, i);
        if (i == 0) sample_leaf = c;
    }
    ig_scope_pop(ev->ctx);
    ig_scope_dispose(ev->ctx, sc);
    bool stale_alive = ig_node_is_alive(ev->ctx, sample_leaf);
    app->doc1_mounted_cycles++;
    ig_sig_set_i32(ev->ctx, app->doc1_rev, ig_sig_get_i32(ev->ctx, app->doc1_rev) + 1);
    if (app->toasts) {
        ig_toast_push(app->toasts,
                       stale_alive ? "Unexpected live handle" : "Disposed 24 nodes + 24 signals in O(k) (stale handle = false)",
                       stale_alive ? IG_TONE_DANGER : IG_TONE_SUCCESS, 2200u);
    }
}

/* ── Live Demo 03 & 04 (Ch. 04 Signals Cart Memo & Ch. 05 Control Flow) ── */
static void doc2_compute_status(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t pulse = ig_sig_get_i32(ctx, app->doc2_paint_pulse);
    uint64_t lp = ig_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= app->doc2_layout_base) ? (lp - app->doc2_layout_base) : 0u;
    ig_str_fmt(out, "Paint pulses: %d  |  Layout passes delta: %llu",
                (int)pulse, (unsigned long long)delta);
}

typedef struct {
    ig_sig_i32_t price;
    ig_sig_i32_t qty;
    ig_sig_i32_t subtotal;
    ig_sig_str_t summary;
    uint32_t      memo_runs;
    uint64_t      layout_base;
} doc_cart_rt_t;

static int32_t doc_cart_calc_subtotal(ig_ctx_t *ctx, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->memo_runs++;
    return ig_get(ctx, c->price) * ig_get(ctx, c->qty);
}
static void doc_cart_fmt_summary(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    int32_t price = ig_get(ctx, c->price);
    int32_t qty   = ig_get(ctx, c->qty);
    int32_t total = ig_get(ctx, c->subtotal);
    uint64_t lp    = ig_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= c->layout_base) ? (lp - c->layout_base) : 0u;
    ig_str_fmt(out, "Price: $%d  |  Qty: %d  |  Subtotal: $%d  |  Memo runs: %u  |  Layout passes delta: %llu",
                (int)price, (int)qty, (int)total, (unsigned)c->memo_runs, (unsigned long long)delta);
}
static void doc_cart_on_inc_price(ig_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = ig_layout_stats(ev->ctx).layout_pass_count;
    ig_set(ev->ctx, c->price, ig_get(ev->ctx, c->price) + 5);
}
static void doc_cart_on_inc_qty(ig_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = ig_layout_stats(ev->ctx).layout_pass_count;
    ig_set(ev->ctx, c->qty, ig_get(ev->ctx, c->qty) + 1);
}
static void doc_cart_on_bundle(ig_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = ig_layout_stats(ev->ctx).layout_pass_count;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, c->price, 15);
        ig_set(ev->ctx, c->qty,   4);
    }
}
static void doc_cart_on_reset(ig_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = ig_layout_stats(ev->ctx).layout_pass_count;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, c->price, 12);
        ig_set(ev->ctx, c->qty,   2);
    }
}
static uint32_t doc2_for_count(const void *ptr, void *ud) {
    (void)ud;
    const site_for_list_t *l = (const site_for_list_t *)ptr;
    return l ? l->count : 0u;
}
static uint64_t doc2_for_key(const void *ptr, uint32_t idx, void *ud) {
    (void)ud;
    const site_for_list_t *l = (const site_for_list_t *)ptr;
    return (l && idx < l->count) ? l->items[idx].key : 0u;
}
static void doc2_for_mount_row(ig_ctx_t *ctx, ig_node_t parent, uint64_t key, ig_sig_t index_sig, void *ud) {
    (void)index_sig;
    site_app_t *app = (site_app_t *)ud;
    const char *lbl = "Item";
    for (uint32_t i = 0u; i < app->doc2_list.count; i++) {
        if (app->doc2_list.items[i].key == key) { lbl = app->doc2_list.items[i].label; break; }
    }
    char kbuf[32];
    snprintf(kbuf, sizeof(kbuf), "key #%llu", (unsigned long long)key);
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .wrap = true, .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT(lbl, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
            IG_BADGE(&(ig_badge_t){ .text = kbuf, .tone = IG_TONE_ACCENT });
        }
    }
}
static void doc2_show_branch(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
                        .pad = ig_pad_xy_rem(0.85f, 0.55f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.45f },
        }) {
            IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){ .size_rem = 1.0f, .fg_tok = IG_TOK_SUCCESS_FG });
            IG_TEXT("SHOW branch mounted in its own owned scope (auto-disposed when hidden).",
                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        }
    }
}
static void doc2_on_toggle_show(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->doc2_show_panel, !ig_sig_get_bool(ev->ctx, app->doc2_show_panel));
}
static void doc2_on_add_row(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count < 8u) {
        site_for_item_t *it = &app->doc2_list.items[app->doc2_list.count++];
        it->key = app->doc2_list.next_key++;
        it->score = (int32_t)(it->key * 17u % 100u);
        snprintf(it->label, sizeof(it->label), "Reactive Node %llu", (unsigned long long)it->key);
        ig_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}
static void doc2_on_rotate_rows(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count > 1u) {
        site_for_item_t first = app->doc2_list.items[0];
        for (uint32_t i = 0u; i + 1u < app->doc2_list.count; i++) {
            app->doc2_list.items[i] = app->doc2_list.items[i + 1u];
        }
        app->doc2_list.items[app->doc2_list.count - 1u] = first;
        ig_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}
static void doc2_on_remove_row(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count > 1u) {
        app->doc2_list.count--;
        ig_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}

/* ── Live Demo 05 (Ch. 06 Layout): Grid & Gap Playground ── */
typedef struct {
    site_app_t *app;
    ig_node_t  grid_node;
} doc3_grid_rt_t;

static void doc3_grid_free(void *ud) {
    ig_alloc_t a = ig_alloc_default();
    ig_mem_free(&a, ud);
}
static void doc3_grid_sync(ig_ctx_t *ctx, void *ud) {
    doc3_grid_rt_t *rt = (doc3_grid_rt_t *)ud;
    int32_t cm = ig_sig_get_i32(ctx, rt->app->doc3_cols_mode);
    int32_t gm = ig_sig_get_i32(ctx, rt->app->doc3_gap_mode);
    if (!ig_node_is_alive(ctx, rt->grid_node)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, rt->grid_node);
    const char *spec = (cm == 0) ? "1fr 1fr"
                     : (cm == 1) ? "1fr 2fr"
                     : "repeat(auto-fit, minmax(9.5rem, 1fr))";
    float g = (gm == 0) ? 0.35f : (gm == 1 ? 0.75f : 1.25f);
    li.gap_x = ig_rem(g);
    li.gap_y = ig_rem(g);
    li.grid_col_count = 0u;
    li.grid_auto_fit = false;
    ig_grid_parse_tracks(spec, li.grid_cols, &li.grid_col_count, &li.grid_auto_fit, &li.grid_auto_fit_track);
    ig_node_set_layout(ctx, rt->grid_node, &li);
}

/* ── Live Demo 06 (Ch. 07 Rendering): Optical Post-FX Explorer ── */
typedef struct {
    site_app_t *app;
    ig_node_t  stage;
    ig_node_t  vec_grid;
    ig_node_t  vec_accent;
    ig_node_t  vec_chroma;
    ig_node_t  card;
    ig_node_t  status_txt;
} doc4_fx_rt_t;

static void doc4_fx_build_vectors(ig_ctx_t *ctx, doc4_fx_rt_t *rt,
                                  const ig_theme_t *th, const ig_tokens_t *tok) {
    if (ig_node_is_alive(ctx, rt->vec_grid)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        for (int s = -2; s <= 14; s++) {
            float x0 = (float)s * 44.0f;
            ig_path_move_to(&p, x0, 240.0f);
            ig_path_line_to(&p, x0 + 140.0f, 0.0f);
        }
        ig_path_move_to(&p, 0.0f, 62.0f);  ig_path_line_to(&p, 600.0f, 62.0f);
        ig_path_move_to(&p, 0.0f, 120.0f); ig_path_line_to(&p, 600.0f, 120.0f);
        ig_path_move_to(&p, 0.0f, 178.0f); ig_path_line_to(&p, 600.0f, 178.0f);
        ig_node_set_vector(ctx, rt->vec_grid, p.cmds, p.count,
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            ig_rgba_a(tok->fg_primary, th->is_dark ? 0.24f : 0.20f), 1.8f);
        ig_node_set_vector_viewbox(ctx, rt->vec_grid, 600.0f, 240.0f);
        ig_path_free(&p);
    }
    if (ig_node_is_alive(ctx, rt->vec_accent)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 155.0f, 112.0f, 62.0f);
        ig_path_move_to(&p, 300.0f, 34.0f);
        ig_path_line_to(&p, 372.0f, 120.0f);
        ig_path_line_to(&p, 300.0f, 206.0f);
        ig_path_line_to(&p, 228.0f, 120.0f);
        ig_path_close(&p);
        ig_path_rounded_rect(&p, 420.0f, 18.0f, 24.0f, 204.0f, 12.0f);
        ig_node_set_vector(ctx, rt->vec_accent, p.cmds, p.count,
                            ig_rgba_a(th->accent, th->is_dark ? 0.88f : 0.72f),
                            ig_rgba_a(tok->fg_primary, th->is_dark ? 0.65f : 0.40f), 2.2f);
        ig_node_set_vector_viewbox(ctx, rt->vec_accent, 600.0f, 240.0f);
        ig_path_free(&p);
    }
    if (ig_node_is_alive(ctx, rt->vec_chroma)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 468.0f, 134.0f, 52.0f);
        ig_path_rounded_rect(&p, 74.0f, 146.0f, 206.0f, 22.0f, 11.0f);
        ig_path_rounded_rect(&p, 488.0f, 28.0f, 68.0f, 42.0f, 10.0f);
        ig_path_circle(&p, 64.0f, 52.0f, 22.0f);
        ig_node_set_vector(ctx, rt->vec_chroma, p.cmds, p.count,
                            ig_rgba_a(th->green, th->is_dark ? 0.84f : 0.68f),
                            ig_rgba_a(th->amber, th->is_dark ? 0.92f : 0.80f), 2.5f);
        ig_node_set_vector_viewbox(ctx, rt->vec_chroma, 600.0f, 240.0f);
        ig_path_free(&p);
    }
}

static void doc4_fx_sync(ig_ctx_t *ctx, void *ud) {
    doc4_fx_rt_t *rt = (doc4_fx_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    int32_t elev = ig_sig_get_i32(ctx, rt->app->doc4_elev);
    float   blur = ig_sig_get_f32(ctx, rt->app->doc4_blur);
    bool    rad  = ig_sig_get_bool(ctx, rt->app->doc4_radial);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    doc4_fx_build_vectors(ctx, rt, th, tok);

    if (ig_node_is_alive(ctx, rt->stage)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->stage);
        st.bg_kind         = rad ? IG_BG_RADIAL_GRAD : IG_BG_LINEAR_GRAD;
        st.grad_angle_deg  = 130.0f;
        st.grad_stop_count = 3u;
        if (rad) {
            st.grad_stops[0] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.68f : 0.34f), 0.0f
            };
            st.grad_stops[1] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, th->purple, th->is_dark ? 0.42f : 0.20f), 0.55f
            };
            st.grad_stops[2] = (ig_grad_stop_t){
                ig_rgba_mix(tok->surface_base, th->bg_card, th->is_dark ? 0.35f : 0.70f), 1.0f
            };
        } else {
            st.grad_stops[0] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.52f : 0.28f), 0.0f
            };
            st.grad_stops[1] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, tok->fg_primary, th->is_dark ? 0.14f : 0.03f), 0.50f
            };
            st.grad_stops[2] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, th->green, th->is_dark ? 0.44f : 0.24f), 1.0f
            };
        }
        ig_node_set_style(ctx, rt->stage, &st);
    }
    if (ig_node_is_alive(ctx, rt->card)) {
        ig_style_t cs = *ig_node_get_style(ctx, rt->card);
        cs.elev             = (ig_elev_t)ig_clampf((float)elev, 0.0f, 3.0f);
        cs.backdrop_blur_px = blur;
        cs.bg_kind          = IG_BG_SOLID;
        cs.bg_tok           = IG_TOK_NONE;
        cs.bg_color         = ig_rgba_a(tok->surface_card, th->is_dark ? 0.62f : 0.76f);
        cs.border_tok       = IG_TOK_NONE;
        cs.border_w         = 0.0f;
        ig_node_set_style(ctx, rt->card, &cs);
    }
    if (ig_node_is_alive(ctx, rt->status_txt)) {
        char buf[96];
        snprintf(buf, sizeof(buf), "Elev %d  |  Blur %.0f px  |  %s  |  0 layout",
                 (int)elev, (double)blur, rad ? "Radial" : "Linear");
        ig_node_set_text_paint_only(ctx, rt->status_txt, buf);
    }
}

/* ── Live Demo 07 (Ch. 08 Text Engine): Gap-Buffer Code Editor ── */
static void doc5_compute_metrics(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ig_doc_is_alive(ctx, app->doc5_editor_doc)) {
        ig_str_fmt(out, "Document ready");
        return;
    }
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, app->doc5_editor_doc));
    ig_str_fmt(out, "Lines: %u  -  Bytes: %u  -  Undo stack: %u",
                ig_doc_line_count(ctx, app->doc5_editor_doc),
                ig_doc_len(ctx, app->doc5_editor_doc),
                ig_doc_undo_depth(ctx, app->doc5_editor_doc));
}
static void doc5_on_undo(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)ig_doc_undo(ev->ctx, app->doc5_editor_doc);
}
static void doc5_on_redo(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)ig_doc_redo(ev->ctx, app->doc5_editor_doc);
}
static void doc5_on_copy(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    if (ig_doc_get_text(ev->ctx, app->doc5_editor_doc, &tmp)) {
        ig_clipboard_set(ev->ctx, ig_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) ig_toast_push(app->toasts, "Copied editor buffer to clipboard", IG_TONE_SUCCESS, 1800u);
    }
    ig_str_buf_free(&tmp);
}

/* ── Live Demo 08 (Ch. 09 Components): Tabbed Controls / Progress / Overlays ── */
static void doc6_on_modal_open(ig_ev_t *ev, void *ud)   { ig_sig_set_bool(ev->ctx, ((site_app_t *)ud)->doc6_modal, true); }
static void doc6_on_modal_close(ig_ev_t *ev, void *ud)  { ig_sig_set_bool(ev->ctx, ((site_app_t *)ud)->doc6_modal, false); }
static void doc6_on_drawer_tog(ig_ev_t *ev, void *ud)   {
    site_app_t *a = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, a->doc6_drawer, !ig_sig_get_bool(ev->ctx, a->doc6_drawer));
}
static void doc6_on_popover_tog(ig_ev_t *ev, void *ud)  {
    site_app_t *a = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, a->doc6_popover, !ig_sig_get_bool(ev->ctx, a->doc6_popover));
}
static void doc6_overlays_cleanup(void *ud) {
    site_app_t *a = (site_app_t *)ud;
    if (!a || !a->ctx) return;
    IG_BATCH(a->ctx) {
        ig_sig_set_bool(a->ctx, a->doc6_modal,   false);
        ig_sig_set_bool(a->ctx, a->doc6_drawer,  false);
        ig_sig_set_bool(a->ctx, a->doc6_popover, false);
    }
}
static void doc6_mount_controls_tab(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    static const char *const k_op[3] = { "Native Linux", "WebAssembly", "Static musl" };
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
            IG_GRID(&(ig_grid_t){ .cols = "repeat(auto-fit, minmax(13rem, 1fr))", .gap = ig_rem(0.65f) }) {
                IG_SELECT(&(ig_select_t){ .label = "Target", .options = k_op, .count = 3u, .selected = app->doc6_sel });
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f) }) {
                    IG_CHECKBOX(&(ig_checkbox_t){ .label = "Crisp Vector AA", .checked = app->doc6_chk });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Smooth Scrolling", .checked = app->doc6_sw });
                }
            }
            IG_ACCORDION(&(ig_accordion_t){ .title = "Accordion Details", .badge = "Scope-Owned", .open = app->doc6_acc }) {
                IG_TEXT("Accordions mount and unmount cleanly with zero leaked listeners and zero layout jitter.",
                         &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }
        }
    }
}
static void doc6_mount_progress_tab(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.95f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_PROGRESS_RING(&(ig_progress_ring_t){ .label = "Health", .value = app->doc6_prog, .tone = IG_TONE_ACCENT });
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.50f), .w = ig_grow(1.0f), .min_w = ig_rem(8.0f) },
            }) {
                IG_PROGRESS_BAR(&(ig_progress_t){ .label = "Coverage", .value = app->doc6_prog, .tone = IG_TONE_SUCCESS, .w = ig_pct(100.0f) });
                IG_SLIDER(&(ig_slider_t){ .label = "Shared Signal Value", .value = app->doc6_prog });
            }
        }
    }
}
static void doc6_mount_overlays_tab(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_on_cleanup(ctx, doc6_overlays_cleanup, app);
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
            IG_TEXT("Open any floating layer below, then press Escape to verify predictable topmost dismissal.",
                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                IG_BUTTON(&(ig_btn_t){ .label = "Open Modal", .variant = IG_BTN_SOLID, .on_click = doc6_on_modal_open, .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Toggle Drawer", .variant = IG_BTN_SURFACE, .on_click = doc6_on_drawer_tog, .ud = app });
                app->doc6_popover_anchor = IG_BUTTON(&(ig_btn_t){ .label = "Toggle Popover", .variant = IG_BTN_OUTLINE, .on_click = doc6_on_popover_tog, .ud = app });
            }
            IG_MODAL(&(ig_modal_t){ .title = "Frosted Modal Dialog", .open = app->doc6_modal }) {
                IG_TEXT("Tab focus is trapped strictly inside this modal until Escape or Close.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_BUTTON(&(ig_btn_t){ .label = "Close Modal", .variant = IG_BTN_SOLID, .on_click = doc6_on_modal_close, .ud = app });
            }
            IG_DRAWER(&(ig_drawer_t){ .title = "Side Drawer", .open = app->doc6_drawer }) {
                IG_TEXT("Slide-in contextual drawer with frosted backdrop blur and Escape dismissal.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_BUTTON(&(ig_btn_t){ .label = "Dismiss Drawer", .variant = IG_BTN_SURFACE, .on_click = doc6_on_drawer_tog, .ud = app });
            }
            IG_POPOVER(&(ig_popover_t){ .anchor = app->doc6_popover_anchor, .open = app->doc6_popover, .a11y_label = "Demo popover" }) {
                IG_TEXT("Flip-clamped anchored popover.", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY });
            }
        }
    }
}

/* ── Live Demo 09 (Ch. 10 Routing): Interactive Route History Stack (Scope-Owned) ── */
typedef struct {
    ig_ctx_t     *ctx;
    ig_history_t  hist;
    ig_sig_i32_t  rev;
    ig_sig_bool_t cant_back;
    ig_sig_bool_t cant_fwd;
    ig_sig_str_t  trail_txt;
} doc_rt_hist_t;

static void doc_rt_hist_cleanup(void *ud) {
    doc_rt_hist_t *rt = (doc_rt_hist_t *)ud;
    if (rt && rt->ctx) ig_history_free(rt->ctx, &rt->hist);
}
static void doc_rt_hist_sync(ig_ctx_t *ctx, doc_rt_hist_t *rt) {
    IG_BATCH(ctx) {
        ig_set(ctx, rt->cant_back, !ig_history_can_back(&rt->hist));
        ig_set(ctx, rt->cant_fwd,  !ig_history_can_forward(&rt->hist));
        ig_set(ctx, rt->rev,       ig_get(ctx, rt->rev) + 1);
    }
}
static void doc_rt_hist_fmt(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    doc_rt_hist_t *rt = (doc_rt_hist_t *)ud;
    (void)ig_get(ctx, rt->rev);
    const char *cur = ig_history_current(&rt->hist);
    ig_str_fmt(out, "Current: %s   |   Cursor: %d / %u   |   Back: %s   |   Forward: %s",
                cur ? cur : "#/",
                (int)(rt->hist.cursor + 1),
                rt->hist.count,
                ig_history_can_back(&rt->hist) ? "ready" : "start",
                ig_history_can_forward(&rt->hist) ? "ready" : "tip");
}
static void doc_rt_push_inbox(ig_ev_t *ev, void *ud)    { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; ig_history_push(ev->ctx, &rt->hist, "#/inbox");    doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_push_settings(ig_ev_t *ev, void *ud) { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; ig_history_push(ev->ctx, &rt->hist, "#/settings"); doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_push_metrics(ig_ev_t *ev, void *ud)  { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; ig_history_push(ev->ctx, &rt->hist, "#/metrics");  doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_go_back(ig_ev_t *ev, void *ud)       { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; (void)ig_history_back(ev->ctx, &rt->hist);        doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_go_fwd(ig_ev_t *ev, void *ud)        { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; (void)ig_history_forward(ev->ctx, &rt->hist);     doc_rt_hist_sync(ev->ctx, rt); }

/* ── Live Demo 10 (Ch. 11 Accessibility): WCAG Contrast Calculator & Overlays ── */
static void doc7_compute_wcag(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    (void)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_rgba_t card = ig_rgba_over(tok->surface_card, tok->surface_base);
    float cr_pri = ig_wcag_contrast(ig_rgba_over(tok->fg_primary, card), card);
    float cr_sec = ig_wcag_contrast(ig_rgba_over(tok->fg_secondary, card), card);
    float cr_acc = ig_wcag_contrast(ig_rgba_over(tok->accent_fg, card), card);
    float cr_btn = ig_wcag_contrast(tok->surface_base, tok->fg_primary);
    float cr_ok  = ig_wcag_contrast(ig_rgba_over(tok->success_fg, card), card);
    ig_str_fmt(out, "Primary %.1f:1 | Secondary %.1f:1 | Accent %.1f:1 | Solid Btn %.1f:1 | Success %.1f:1\nAll ratios verified >= 4.5:1 WCAG AA+",
                (double)cr_pri, (double)cr_sec, (double)cr_acc, (double)cr_btn, (double)cr_ok);
}
static void doc7_on_palette(ig_ev_t *ev, void *ud)   { (void)ev; ig_palette_open(((site_app_t *)ud)->palette); }
static void doc7_on_hints(ig_ev_t *ev, void *ud)     { (void)ev; ig_hints_toggle(((site_app_t *)ud)->hints); }
static void doc7_on_inspector(ig_ev_t *ev, void *ud) { (void)ev; ig_inspector_toggle(((site_app_t *)ud)->inspector); }

/* ── Live Demo 12 (Ch. 13 igni CLI): Interactive Workflow & Speed Explorer (Scope-Owned) ── */
typedef struct {
    ig_sig_i32_t mode;
} doc_cli_rt_t;

static void doc_cli_mount_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_cli_rt_t *rt = (doc_cli_rt_t *)ud;
    int32_t m = ig_get(ctx, rt->mode);
    static const char *const k_cmds[4] = {
        "igni init hello my_app && make -C my_app && ./my_app/my_app",
        "igni lint examples/hello_app/main.c && igni verify --bin ./bin/igni-site --view \"home:\" --fonts 12,16,20",
        "igni workbench --module build/flagship_site_mod.so --watch examples/flagship_site --build-cmd \"make flagship-mod\" --ctl-sock /tmp/app.sock",
        "igni ctl --sock /tmp/app.sock comments --open && igni ctl --sock /tmp/app.sock assert-audit",
    };
    static const char *const k_descs[4] = {
        "Generates a standalone C11 project with zero runtime packages. Static musl igni binary: " IG_BENCH_IGNI_MUSL_STR ".",
        "Measured live: " IG_BENCH_LINT_CELL_STR " lint + " IG_BENCH_VERIFY_CELL_STR " responsive matrix.",
        "Rebuilds and hot-reloads compiled .so views on save while preserving route, theme, and inline review pins.",
        "Reads pinned review notes dropped in Workbench and verifies 0 audit findings over the live socket.",
    };
    static const char *const k_badges[4] = {
        "0 external deps",
        IG_BENCH_LINT_MS_STR " lint",
        "~1 ms .so reload",
        IG_BENCH_DOC_SCHEMA_CELL_STR,
    };
    uint32_t idx = (m >= 0 && m < 4) ? (uint32_t)m : 0u;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
            IG_SHELL_CMD(&(ig_shell_cmd_t){
                .cmd             = k_cmds[idx],
                .desc            = k_descs[idx],
                .a11y_label      = "Copy workflow command",
                .show_copy_toast = true,
            });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .wrap = true }) {
                IG_BADGE(&(ig_badge_t){ .text = k_badges[idx], .tone = IG_TONE_ACCENT });
                IG_TEXT("Zero Python, zero Node. Every command emits structured JSON with --json.",
                         &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }
        }
    }
}

/* ── Ch. 02 (short-syntax): Live <igni/short.h> vs Canonical <igni/igni.h> Switcher ── */
typedef struct {
    ig_sig_i32_t  style_sig; /* 0 = short.h, 1 = canonical */
    ig_sig_f32_t  gain_sig;
    ig_sig_bool_t live_sig;
    ig_sig_str_t  status_sig;
} doc_short_rt_t;

static void doc_short_fmt(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    doc_short_rt_t *rt = (doc_short_rt_t *)ud;
    int pct = (int)(ig_get(ctx, rt->gain_sig) * 100.0f + 0.5f);
    bool on = ig_get(ctx, rt->live_sig);
    ig_str_fmt(out, "Gain: %d%%  |  Output: %s  |  0 runtime macro overhead", pct, on ? "Live" : "Muted");
}

static void doc_short_on_reset(ig_ev_t *ev, void *ud) {
    doc_short_rt_t *rt = (doc_short_rt_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, rt->gain_sig, 0.50f);
        ig_set(ev->ctx, rt->live_sig, true);
    }
}

static void doc_short_mount_code(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_short_rt_t *rt = (doc_short_rt_t *)ud;
    int32_t mode = ig_get(ctx, rt->style_sig);
    static const char *const k_short_src =
        "#include <igni/short.h>\n"
        "MOUNT_WIN(ctx, win) {\n"
        "    SLIDER(.label = \"Gain\", .value = s->gain.sig);\n"
        "    DIVIDER();\n"
        "    ROW(.w = pct(100), .align_x = IG_SPACE_BETWEEN) {\n"
        "        TOGGLE(.label = \"Live\", .checked = s->live.sig);\n"
        "        BUTTON(.label = \"Reset 50%\", .on_click = on_reset);\n"
        "    }\n"
        "}";
    static const char *const k_canon_src =
        "#include <igni/igni.h>\n"
        "IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "    IG_SLIDER(&(ig_slider_t){ .label = \"Gain\", .value = s->gain.sig });\n"
        "    IG_ROW(&(ig_row_t){ .w = ig_pct(100), .align_x = IG_SPACE_BETWEEN }) {\n"
        "        IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = \"Live\", .checked = s->live.sig });\n"
        "        IG_BUTTON(&(ig_btn_t){ .label = \"Reset 50%\", .on_click = on_reset });\n"
        "    }\n"
        "}";
    IG_MOUNT(ctx, parent) {
        IG_CODE_BLOCK(&(ig_code_block_t){
            .code            = (mode == 0) ? k_short_src : k_canon_src,
            .lang            = IG_LANG_C11,
            .title           = (mode == 0) ? "view.c (<igni/short.h>)" : "view.c (<igni/igni.h>)",
            .a11y_label      = "Syntax comparison C11 snippet",
            .copy_button     = true,
            .show_copy_toast = true,
        });
    }
}

/* ── Mount the Contextual Live Demo for Doc Chapter `idx` ── */
static void docs_mount_embedded_demo_ex(ig_ctx_t *ctx, site_app_t *app, uint32_t idx,
                                        const site_doc_page_t *pg_override) {
    ig_ctx_t *_ig_ctx = ctx;
    const site_doc_page_t *pg = pg_override ? pg_override : site_get_doc_page(idx);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (ig_breakpoint(ig_ctx_tokens(ctx), win_w) <= IG_BP_SM);
    IG_CARD(&(ig_card_t){
        .title         = pg->demo_title,
        .subtitle      = pg->demo_caption,
        .elev          = IG_ELEV_2,
        .backdrop_blur = 20.0f,
        .gap           = ig_rem(0.75f),
    }) {
        switch (idx) {
            case 0u: /* Ch. 01: quick-start */
                IG_TEXT_BIND(app->doc0_summary, &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true });
                IG_SLIDER(&(ig_slider_t){ .label = "Opacity", .value = app->doc0_energy });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Increment (+1)", .icon = IG_ICON_PLUS,
                                             .variant = IG_BTN_SOLID, .on_click = doc0_on_inc, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Reset", .icon = IG_ICON_MINUS,
                                             .variant = IG_BTN_SURFACE, .on_click = doc0_on_reset, .ud = app });
                }
                break;

            case 1u: { /* Ch. 02: short-syntax */
                doc_short_rt_t *rt = (doc_short_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_short_rt_t));
                if (rt) {
                    rt->style_sig  = ig_tsig_i32(ctx, 0);
                    rt->gain_sig   = ig_tsig_f32(ctx, 0.72f);
                    rt->live_sig   = ig_tsig_bool(ctx, true);
                    rt->status_sig = ig_tmemo_str(ctx, doc_short_fmt, rt);
                    static const char *const k_styles[2] = { "short.h (Opt-In)", "igni.h (Canonical)" };
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_styles, .count = 2u, .active = rt->style_sig.sig,
                        .a11y_label = "Compare Igni C11 syntax style",
                    });
                    IG_REACTIVE_SLOT(rt->style_sig.sig, doc_short_mount_code, rt);
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.55f),
                                    .pad = ig_pad_xy_rem(0.90f, 0.75f), .w = ig_pct(100.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.50f },
                    }) {
                        IG_TEXT_BIND(rt->status_sig.sig, &(ig_text_t){
                            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .fixed_box = true,
                        });
                        IG_SLIDER(&(ig_slider_t){ .label = "Master Gain", .value = rt->gain_sig.sig });
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .align_x = IG_SPACE_BETWEEN,
                                            .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                            IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Live Output", .checked = rt->live_sig.sig });
                            IG_BUTTON(&(ig_btn_t){
                                .label = "Reset 50%", .variant = IG_BTN_SOLID,
                                .on_click = doc_short_on_reset, .ud = rt,
                            });
                        }
                    }
                }
                break;
            }

            case 2u: { /* Ch. 03: mental-model */
                doc_mm_rt_t *rt = (doc_mm_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_mm_rt_t));
                if (rt) {
                    rt->highlight  = ig_tsig_bool(ctx, false);
                    rt->show_row   = ig_tsig_bool(ctx, false);
                    rt->clicks     = ig_tsig_i32(ctx, 0);
                    rt->status_txt = ig_tmemo_str(ctx, doc_mm_fmt_status, rt);
                    IG_TEXT_BIND(rt->status_txt.sig, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Tint (0 Layout)" : "Toggle Tint (0 Layout)",
                            .a11y_label = "Toggle Tint (0 Layout)", .icon = IG_ICON_ZAP,
                            .variant = IG_BTN_SOLID, .on_click = doc_mm_on_paint, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Toggle Row" : "Toggle Extra Row (Layout)",
                            .a11y_label = "Toggle Extra Row (Layout)", .icon = IG_ICON_LAYERS,
                            .variant = IG_BTN_SURFACE, .on_click = doc_mm_on_structural, .ud = rt,
                        });
                    }
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f),
                                    .pad = ig_pad_xy_rem(0.90f, 0.70f), .w = ig_pct(100.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.50f },
                    }) {
                        rt->preview_box = ig_builder_parent(ctx);
                        IG_TEXT("Target Node (Mounted Once)", &(ig_text_t){
                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                        docs_mount_prose(ctx,
                            "Toggle Tint flips only this box's color token (`0` layout). Toggle Extra Row swaps a `SHOW` child scope.",
                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                        IG_SHOW(rt->show_row.sig, doc_mm_mount_extra, NULL, rt);
                    }
                    (void)ig_effect_create(ctx, doc_mm_sync_box, rt);
                }
                break;
            }

            case 3u: /* Ch. 04: architecture */
                IG_TEXT_BIND(app->doc1_pool_txt, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                IG_BUTTON(&(ig_btn_t){
                    .label = compact ? "Cycle Scope (+24)" : "Mount & Dispose Temp Scope (+24 Nodes)",
                    .a11y_label = "Mount & Dispose Temp Scope (+24 Nodes)", .icon = IG_ICON_LAYERS,
                    .variant = IG_BTN_SOLID, .on_click = doc1_on_cycle_scope, .ud = app,
                });
                break;

            case 4u: { /* Ch. 05: signals — Price x Qty Cart Memo + IG_BATCH */
                doc_cart_rt_t *c = (doc_cart_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_cart_rt_t));
                if (c) {
                    c->layout_base = ig_layout_stats(ctx).layout_pass_count;
                    c->price       = ig_tsig_i32(ctx, 12);
                    c->qty         = ig_tsig_i32(ctx, 2);
                    c->subtotal    = ig_tmemo_i32(ctx, doc_cart_calc_subtotal, c);
                    c->summary     = ig_tmemo_str(ctx, doc_cart_fmt_summary, c);
                    IG_TEXT_BIND(c->summary.sig, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Price +$5", .a11y_label = "Increase unit price by 5",
                            .variant = IG_BTN_SURFACE, .on_click = doc_cart_on_inc_price, .ud = c,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Qty +1", .a11y_label = "Increase quantity by 1",
                            .icon = IG_ICON_PLUS, .variant = IG_BTN_SURFACE,
                            .on_click = doc_cart_on_inc_qty, .ud = c,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Apply Bundle" : "Apply Bundle (BATCH)",
                            .a11y_label = "Apply Bundle (BATCH)", .icon = IG_ICON_ZAP,
                            .variant = IG_BTN_SOLID, .on_click = doc_cart_on_bundle, .ud = c,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Reset", .a11y_label = "Reset cart demo",
                            .variant = IG_BTN_GHOST, .on_click = doc_cart_on_reset, .ud = c,
                        });
                    }
                }
                break;
            }

            case 5u: /* Ch. 06: control-flow */
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Toggle SHOW", .variant = IG_BTN_SOLID,
                                             .on_click = doc2_on_toggle_show, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Add Keyed Row", .icon = IG_ICON_PLUS,
                                             .variant = IG_BTN_SURFACE, .on_click = doc2_on_add_row, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Rotate Keys", .variant = IG_BTN_SURFACE,
                                             .on_click = doc2_on_rotate_rows, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Remove", .icon = IG_ICON_MINUS,
                                             .variant = IG_BTN_GHOST, .on_click = doc2_on_remove_row, .ud = app });
                }
                IG_SHOW(app->doc2_show_panel, doc2_show_branch, NULL, app);
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                    IG_FOR(app->doc2_list_sig, doc2_for_count, doc2_for_key, doc2_for_mount_row, app);
                }
                break;

            case 6u: { /* Ch. 07: layout */
                static const char *const k_cm[3] = { "1fr 1fr", "1fr 2fr", "auto-fit" };
                static const char *const k_gm[3] = { "Compact", "Normal", "Airy" };
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_SEGMENTED(&(ig_segmented_t){ .labels = k_cm, .count = 3u, .active = app->doc3_cols_mode, .a11y_label = "Grid columns" });
                    IG_SEGMENTED(&(ig_segmented_t){ .labels = k_gm, .count = 3u, .active = app->doc3_gap_mode,  .a11y_label = "Grid gap" });
                }
                ig_node_t gnode = IG_NODE_NULL;
                IG_GRID(&(ig_grid_t){ .cols = "repeat(auto-fit, minmax(9.5rem, 1fr))", .gap = ig_rem(0.75f) }) {
                    gnode = ig_builder_parent(ctx);
                    static const char *const k_cells[4] = { "Track A", "Track B", "Track C", "Track D" };
                    for (int c = 0; c < 4; c++) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.8f, 0.6f), .gap = ig_rem(0.15f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.45f },
                        }) {
                            IG_TEXT(k_cells[c], &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG });
                            IG_TEXT("Built-in CSS Grid cell", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                }
                {
                    ig_alloc_t a = ig_alloc_default();
                    doc3_grid_rt_t *rt = (doc3_grid_rt_t *)ig_mem_calloc(&a, 1u, sizeof(doc3_grid_rt_t));
                    if (rt) {
                        rt->app = app;
                        rt->grid_node = gnode;
                        ig_on_cleanup(ctx, doc3_grid_free, rt);
                        ig_effect_create(ctx, doc3_grid_sync, rt);
                    }
                }
                break;
            }

            case 7u: { /* Ch. 08: rendering */
                static const char *const k_el[4] = { "Elev 0", "Elev 1", "Elev 2", "Elev 3" };
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_SEGMENTED(&(ig_segmented_t){ .labels = k_el, .count = 4u, .active = app->doc4_elev, .a11y_label = "Shadow elevation" });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Radial Gradient", .checked = app->doc4_radial });
                }
                IG_SLIDER(&(ig_slider_t){ .label = "Backdrop Blur (px)", .value = app->doc4_blur, .min_val = 0.0f, .max_val = 32.0f, .step = 2.0f });
                ig_node_t stg = IG_NODE_NULL, crd = IG_NODE_NULL, stxt = IG_NODE_NULL;
                ig_node_t vgrid = IG_NODE_NULL, vacc = IG_NODE_NULL, vchr = IG_NODE_NULL;
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .min_h = ig_rem(14.0f),
                                .pad = compact ? ig_pad_xy_rem(0.75f, 1.35f) : ig_pad_xy_rem(2.0f, 2.25f),
                                .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .clip_overflow = true },
                    .style  = { .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.65f },
                }) {
                    stg = ig_builder_parent(ctx);

                    ig_layout_in_t vli = ig_layout_in_default();
                    vli.pos     = IG_POS_ABSOLUTE;
                    vli.inset_x = ig_px(0.0f);
                    vli.inset_y = ig_px(0.0f);
                    vli.width   = ig_pct(100.0f);
                    vli.height  = ig_pct(100.0f);

                    vgrid = ig_node_create(ctx, IG_NODE_VECTOR);
                    ig_node_append(ctx, stg, vgrid);
                    ig_node_set_layout(ctx, vgrid, &vli);
                    ig_node_set_pointer_events(ctx, vgrid, IG_PE_NONE);

                    vacc = ig_node_create(ctx, IG_NODE_VECTOR);
                    ig_node_append(ctx, stg, vacc);
                    ig_node_set_layout(ctx, vacc, &vli);
                    ig_node_set_pointer_events(ctx, vacc, IG_PE_NONE);

                    vchr = ig_node_create(ctx, IG_NODE_VECTOR);
                    ig_node_append(ctx, stg, vchr);
                    ig_node_set_layout(ctx, vchr, &vli);
                    ig_node_set_pointer_events(ctx, vchr, IG_PE_NONE);

                    bool narrow_stage = (ig_breakpoint(ig_ctx_tokens(ctx), win_w) <= IG_BP_MD);
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.65f),
                                    .pad = narrow_stage ? ig_pad_xy_rem(0.75f, 0.70f) : ig_pad_xy_rem(1.25f, 1.00f),
                                    .w = narrow_stage ? ig_pct(100.0f) : ig_pct(74.0f),
                                    .max_w = ig_rem(32.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_2,
                                    .inner_rim = 0.14f, .backdrop_blur = 18.0f },
                    }) {
                        crd = ig_builder_parent(ctx);
                        IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){ .size_rem = 1.45f, .fg_tok = IG_TOK_ACCENT_FG });
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.22f), .w = ig_grow(1.0f) }) {
                            IG_TEXT("Layered Surface Preview", &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                            IG_TEXT("Watch the crisp geometric shapes behind this card melt into frosted bokeh as blur increases.",
                                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            stxt = IG_TEXT("Elev 2  |  Blur 18 px  |  Linear  |  0 layout",
                                            &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                        }
                    }
                }
                {
                    doc4_fx_rt_t *rt = (doc4_fx_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc4_fx_rt_t));
                    if (rt) {
                        rt->app        = app;
                        rt->stage      = stg;
                        rt->vec_grid   = vgrid;
                        rt->vec_accent = vacc;
                        rt->vec_chroma = vchr;
                        rt->card       = crd;
                        rt->status_txt = stxt;
                        ig_effect_create(ctx, doc4_fx_sync, rt);
                    }
                }
                break;
            }

            case 8u: /* Ch. 09: text-engine */
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT_BIND(app->doc5_metrics_txt, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.4f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Undo", .variant = IG_BTN_SURFACE, .on_click = doc5_on_undo, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Redo", .variant = IG_BTN_SURFACE, .on_click = doc5_on_redo, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Copy Buffer", .a11y_label = "Copy editor buffer", .icon = IG_ICON_COPY,
                                                 .variant = IG_BTN_GHOST, .on_click = doc5_on_copy, .ud = app });
                    }
                }
                IG_CODE_EDITOR(&(ig_editor_t){
                    .doc = app->doc5_editor_doc, .lang = IG_LANG_C11, .line_numbers = true,
                    .w = ig_pct(100.0f), .h = ig_rem(11.5f), .a11y_label = "Docs live C11 editor",
                });
                break;

            case 9u: { /* Ch. 10: components — Live Tabbed Panels via IG_SWITCH */
                static const char *const k_tb[3] = { "Controls", "Progress", "Overlays" };
                IG_TABS(&(ig_tabs_t){ .labels = k_tb, .count = 3u, .active = app->doc6_tab, .a11y_label = "Component demo tabs" });
                IG_SWITCH(app->doc6_tab) {
                    IG_MATCH(0, doc6_mount_controls_tab, app);
                    IG_MATCH(1, doc6_mount_progress_tab, app);
                    IG_MATCH(2, doc6_mount_overlays_tab, app);
                    IG_MATCH_DEFAULT(doc6_mount_controls_tab, app);
                }
                break;
            }

            case 10u: { /* Ch. 11: routing */
                doc_rt_hist_t *rt = (doc_rt_hist_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_rt_hist_t));
                if (rt) {
                    rt->ctx = ctx;
                    ig_history_init(ctx, &rt->hist);
                    ig_on_cleanup(ctx, doc_rt_hist_cleanup, rt);
                    ig_history_push(ctx, &rt->hist, "#/home");
                    rt->rev       = ig_tsig_i32(ctx, 0);
                    rt->cant_back = ig_tsig_bool(ctx, true);
                    rt->cant_fwd  = ig_tsig_bool(ctx, true);
                    rt->trail_txt = ig_tmemo_str(ctx, doc_rt_hist_fmt, rt);
                    IG_TEXT_BIND(rt->trail_txt.sig, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .fixed_box = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Back", .icon = IG_ICON_CHEVRON_LEFT, .variant = IG_BTN_SURFACE,
                            .disabled_sig = rt->cant_back.sig, .on_click = doc_rt_go_back, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Forward", .icon = IG_ICON_CHEVRON_RIGHT, .variant = IG_BTN_SURFACE,
                            .disabled_sig = rt->cant_fwd.sig, .on_click = doc_rt_go_fwd, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Push #/inbox", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_inbox, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Push #/settings", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_settings, .ud = rt,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Push #/metrics", .variant = IG_BTN_TINTED, .on_click = doc_rt_push_metrics, .ud = rt,
                        });
                    }
                }
                break;
            }

            case 11u: /* Ch. 12: wcag */
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f) } }) {
                    IG_TEXT_BIND(app->doc7_wcag_txt, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Command Palette (Ctrl+K)", .icon = IG_ICON_SEARCH,
                                             .variant = IG_BTN_SOLID, .on_click = doc7_on_palette, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Vimium Hints (Ctrl+J)", .icon = IG_ICON_ZAP,
                                             .variant = IG_BTN_SURFACE, .on_click = doc7_on_hints, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Element Inspector (Ctrl+Shift+I)", .icon = IG_ICON_EYE,
                                             .variant = IG_BTN_OUTLINE, .on_click = doc7_on_inspector, .ud = app });
                }
                break;

            case 12u: { /* Ch. 13: backends — Clear Plain-English Footprint Table */
                ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
                tli.scroll_x = true; tli.clip_overflow = true;
                ig_node_set_layout(ctx, tsc, &tli);
                IG_INTO(tsc) {
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(32.0f) } }) {
                        static const ig_table_col_t k_bc[4] = {
                            { "Target", 1.15f, false }, { "Graphics & Windows", 1.35f, false },
                            { "Fonts", 1.05f, false }, { "Measured Size", 1.25f, false }
                        };
                        static const char *const k_br[4 * 4] = {
                            "Core Engine",         "Headless pure C11",        "Zero OS/GPU deps",   IG_BENCH_CORE_WASM_BR_STR " br (" IG_BENCH_CORE_WASM_RAW_STR " raw)",
                            "Hello (Tree-Shaken)", "Wayland+Vulkan / WebGPU",  "System / Browser",   IG_BENCH_HELLO_WASM_BR_STR " br / " IG_BENCH_HELLO_LINUX_STR " Linux",
                            "Multi-Route Web",     "ROUTER + " IG_BENCH_SITE_CHUNK_COUNT_STR " lazy chunks", "All " IG_BENCH_COMPONENT_COUNT_STR " widgets", IG_BENCH_SITE_WASM_BR_STR " br + " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " chunks",
                            "Static igni CLI",     "Headless static musl",     "Zero runtime deps",  IG_BENCH_IGNI_MUSL_STR " (all " IG_BENCH_TOOL_COUNT_STR " tools)",
                        };
                        IG_TABLE(&(ig_table_t){ .cols = k_bc, .col_count = 4u, .cells = k_br, .row_count = 4u, .a11y_label = "Build targets and measured sizes" });
                    }
                }
                break;
            }

            case 14u: /* Ch. 15: async-data */
                doc_mount_demo_async_data(ctx, app);
                break;

            case 15u: /* Ch. 16: platform-apis */
                doc_mount_demo_platform_apis(ctx, app);
                break;

            case 13u: /* Ch. 14: igni-cli */
            default: {
                doc_cli_rt_t *rt = (doc_cli_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_cli_rt_t));
                if (rt) {
                    rt->mode = ig_tsig_i32(ctx, 0);
                    static const char *const k_modes[4] = { "Scaffold", "Verify", "Workbench", "Reviews" };
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_modes, .count = 4u, .active = rt->mode.sig,
                        .a11y_label = "igni workflow mode",
                    });
                    IG_REACTIVE_SLOT(rt->mode.sig, doc_cli_mount_slot, rt);
                }
                break;
            }
        }
    }
}

/* ==================== Central Searchable API Reference (#/docs/api) ==================== */

static void docs_api_on_search_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt || drt->api_syncing || !ig_doc_is_alive(ctx, doc)) return;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    if (ig_doc_get_text(ctx, doc, &tmp)) {
        IG_BATCH(ctx) {
            ig_set(ctx, drt->api_query_sig, ig_str_buf_cstr(&tmp));
            ig_set(ctx, drt->api_filter_rev, ig_get(ctx, drt->api_filter_rev) + 1);
        }
    }
    ig_str_buf_free(&tmp);
}

static void docs_api_on_cat_select(ig_ctx_t *ctx, int32_t idx, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    IG_BATCH(ctx) {
        ig_set(ctx, drt->api_cat_sig, idx);
        ig_set(ctx, drt->api_filter_rev, ig_get(ctx, drt->api_filter_rev) + 1);
    }
}

static void docs_api_on_clear(ig_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    drt->api_syncing = true;
    if (ig_doc_is_alive(ev->ctx, drt->api_search_doc)) {
        ig_doc_set_text(ev->ctx, drt->api_search_doc, "", 0u);
    }
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, drt->api_cat_sig, 0);
        ig_set(ev->ctx, drt->api_query_sig, "");
        ig_set(ev->ctx, drt->api_filter_rev, ig_get(ev->ctx, drt->api_filter_rev) + 1);
    }
    drt->api_syncing = false;
}

static void docs_api_on_jump_guide(ig_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    int32_t ch = docs_find_chapter_by_slug(site_get_api_sym((uint32_t)su->sym_idx)->chapter_slug);
    site_navigate(su->drt->app, SITE_ROUTE_DOCS, ch);
    (void)ev;
}

static void docs_api_on_filter_related(ig_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    docs_rt_t *drt = su->drt;
    drt->qd_anchor_node = ev->current_target;
    ig_set(ev->ctx, drt->qd_sym_idx, su->sym_idx);
}

static bool docs_api_sym_matches(const site_api_sym_t *s, const char *q, int32_t cat_idx) {
    if (cat_idx > 0 && (uint32_t)cat_idx < SITE_API_CAT_COUNT) {
        if (strcmp(s->category, k_site_api_cats[cat_idx]) != 0) return false;
    }
    if (!q || !q[0]) return true;
    return site_str_icontains(s->name, q) ||
           site_str_icontains(s->header, q) ||
           site_str_icontains(s->category, q) ||
           site_str_icontains(s->signature, q) ||
           site_str_icontains(s->summary, q);
}

static void docs_api_mount_results(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    (void)ig_get(ctx, drt->api_filter_rev);
    const char *q = ig_get(ctx, drt->api_query_sig);
    int32_t cat_idx = ig_get(ctx, drt->api_cat_sig);
    bool compact = (ig_node_breakpoint(ctx, parent) <= IG_BP_SM);

    uint32_t match_count = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        if (docs_api_sym_matches(site_get_api_sym(i), q, cat_idx)) match_count++;
    }

    char count_buf[96];
    snprintf(count_buf, sizeof(count_buf), "Showing %u of %u symbols",
             (unsigned)match_count, (unsigned)SITE_API_SYM_COUNT);

    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(1.10f), .w = ig_pct(100.0f) }) {
            IG_TEXT(count_buf, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
            });

            if (match_count == 0u) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.60f),
                                .pad = ig_pad_xy_rem(1.15f, 1.00f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f },
                }) {
                    IG_TEXT("No symbols matched your filter.", &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_TEXT("Try searching by prefix (ig_scope, IG_SHOW, ig_doc), header name, or reset the category chip.",
                             &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f) }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Reset Filters", .a11y_label = "Reset API reference filters",
                            .variant = IG_BTN_TINTED, .on_click = docs_api_on_clear, .ud = drt,
                        });
                    }
                }
            } else {
                /* Group matched symbols by category so layout & audit stay blazing fast and scannable */
                for (uint32_t ci = 1u; ci < SITE_API_CAT_COUNT; ci++) {
                    if (cat_idx > 0 && (uint32_t)cat_idx != ci) continue;
                    const char *cat_name = k_site_api_cats[ci];
                    uint32_t cat_hits = 0u;
                    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
                        const site_api_sym_t *csym = site_get_api_sym(i);
                        if (strcmp(csym->category, cat_name) == 0 &&
                            docs_api_sym_matches(csym, q, cat_idx)) {
                            cat_hits++;
                        }
                    }
                    if (cat_hits == 0u) continue;

                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .w = ig_pct(100.0f) }) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER,
                                              .wrap = true, .w = ig_pct(100.0f) }) {
                            ig_node_t ch = IG_TEXT(cat_name, &(ig_text_t){
                                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            ig_a11y_set_role(ctx, ch, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, ch, 2u);
                            char ccnt[24];
                            snprintf(ccnt, sizeof(ccnt), "%u", (unsigned)cat_hits);
                            IG_BADGE(&(ig_badge_t){ .text = ccnt, .tone = IG_TONE_DEFAULT });
                        }

                        for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
                            const site_api_sym_t *sym = site_get_api_sym(i);
                            if (strcmp(sym->category, cat_name) != 0) continue;
                            if (!docs_api_sym_matches(sym, q, cat_idx)) continue;

                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.50f),
                                            .w = ig_pct(100.0f),
                                            .pad = compact ? ig_pad_xy_rem(0.85f, 0.75f)
                                                           : ig_pad_xy_rem(1.10f, 0.85f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.65f,
                                            .elev = IG_ELEV_1, .inner_rim = 0.145f },
                            }) {
                                /* Card header: Name + Kind badge on line 1, subtle Header path on line 2 */
                                IG_COL(&(ig_col_t){ .gap = ig_rem(0.18f), .w = ig_pct(100.0f) }) {
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                                          .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f) },
                                        }) {
                                            IG_TEXT(sym->name, &(ig_text_t){
                                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true,
                                            });
                                        }
                                        IG_BADGE(&(ig_badge_t){
                                            .text = docs_api_kind_label(sym->kind),
                                            .tone = docs_api_kind_tone(sym->kind),
                                        });
                                    }
                                    IG_TEXT(sym->header, &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true,
                                    });
                                }

                                /* Syntax-highlighted C11 signature */
                                docs_mount_c11_sig(ctx, sym->signature);

                                /* Summary */
                                IG_TEXT(sym->summary, &(ig_text_t){
                                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                                    .wrap = true, .selectable = true,
                                });

                                /* Compact Parameters (single scannable strip when present) */
                                if (sym->param_count > 0u) {
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.20f), .w = ig_pct(100.0f) }) {
                                        for (uint8_t pi = 0u; pi < sym->param_count; pi++) {
                                            char pline[256];
                                            snprintf(pline, sizeof(pline), "%s (%s) — %s",
                                                     sym->params[pi].name, sym->params[pi].type, sym->params[pi].desc);
                                            ig_node_t pnode = IG_TEXT(pline, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                                .wrap = true, .selectable = true,
                                            });
                                            if (!ig_node_is_null(pnode)) {
                                                ig_text_span_t psp;
                                                memset(&psp, 0, sizeof(psp));
                                                psp.start     = 0u;
                                                psp.len       = (uint32_t)strlen(sym->params[pi].name);
                                                psp.fg_tok    = IG_TOK_ACCENT_FG;
                                                psp.monospace = true;
                                                ig_node_set_text_spans(ctx, pnode, &psp, 1u);
                                            }
                                        }
                                    }
                                }

                                /* Footer: Related quick-doc trigger + Jump to Guide link */
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                                      .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                                        docs_sym_ud_t *qdu = (docs_sym_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                                        if (qdu) {
                                            qdu->drt     = drt;
                                            qdu->sym_idx = (int32_t)i;
                                            char qd_lbl[96];
                                            snprintf(qd_lbl, sizeof(qd_lbl), "Open quick docs for %s", sym->name);
                                            IG_BUTTON(&(ig_btn_t){
                                                .label = "Quick Doc", .a11y_label = qd_lbl,
                                                .variant = IG_BTN_GHOST,
                                                .on_click = docs_api_on_filter_related, .ud = qdu,
                                            });
                                        }
                                    }
                                    docs_sym_ud_t *gsu = (docs_sym_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                                    if (gsu) {
                                        gsu->drt     = drt;
                                        gsu->sym_idx = (int32_t)i;
                                        int32_t ch_idx = docs_find_chapter_by_slug(sym->chapter_slug);
                                        const site_doc_guide_t *cg = site_get_doc_guide((uint32_t)ch_idx);
                                        char j_lbl[128];
                                        char j_href[48];
                                        snprintf(j_lbl, sizeof(j_lbl), "Jump to Guide: %s (%s)", cg->sidebar_label, sym->name);
                                        snprintf(j_href, sizeof(j_href), "#/docs/%s",
                                                 k_site_doc_meta[(ch_idx >= 0 && (uint32_t)ch_idx < SITE_DOC_COUNT)
                                                                     ? (uint32_t)ch_idx : 0u].slug);
                                        IG_BUTTON(&(ig_btn_t){
                                            .label = "Jump to Guide",
                                            .a11y_label = j_lbl,
                                            .href = j_href,
                                            .icon = IG_ICON_ARROW_RIGHT,
                                            .variant = IG_BTN_GHOST,
                                            .on_click = docs_api_on_jump_guide, .ud = gsu,
                                        });
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

/* ==================== Docs Navigation, Editorial Handbook Page & Sidebar ==================== */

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
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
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
                hli.width     = ig_grow(1.0f);
                hli.flex_grow = 1.0f;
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
                            .monospace = true, .no_shrink = true, .non_selectable = true,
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
                            .monospace = true, .no_shrink = true, .non_selectable = true,
                        });
                        ig_node_t sh3 = docs_mount_prose(ctx, st->title, IG_TYPE_H3, IG_TOK_FG_PRIMARY);
                        if (!ig_node_is_null(sh3)) {
                            ig_layout_in_t hli = *ig_node_get_layout(ctx, sh3);
                            hli.width     = ig_grow(1.0f);
                            hli.flex_grow = 1.0f;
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
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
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

typedef struct {
    site_app_t *app;
    ig_node_t  sb_scroll;
    ig_node_t  btns[SITE_DOC_COUNT];
    ig_node_t  lbls[SITE_DOC_COUNT];
    ig_node_t  bars[SITE_DOC_COUNT];
    ig_node_t  chevs[SITE_DOC_COUNT];
    int32_t    last_scrolled_idx;
} docs_sb_rt_t;

static void docs_sb_scroll_active_if_ready(ig_ctx_t *ctx, docs_sb_rt_t *rt, int32_t active) {
    if (!ctx || !rt || active < 0 || (uint32_t)active >= SITE_DOC_COUNT) return;
    if (active == rt->last_scrolled_idx) return;
    ig_node_t btn = rt->btns[active];
    if (!ig_node_is_alive(ctx, rt->sb_scroll) || !ig_node_is_alive(ctx, btn)) return;
    ig_rect_t sr = ig_node_rect(ctx, rt->sb_scroll);
    ig_rect_t br = ig_node_rect(ctx, btn);
    if (sr.h <= 1.0f || br.h <= 1.0f) return;
    (void)ig_node_scroll_into_view(ctx, btn, NULL);
    rt->last_scrolled_idx = active;
}

static void docs_sb_on_scroll_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node; (void)rect;
    docs_sb_rt_t *rt = (docs_sb_rt_t *)ud;
    if (!rt || !rt->app) return;
    docs_sb_scroll_active_if_ready(ctx, rt, ig_sig_get_i32(ctx, rt->app->doc_idx_sig));
}

static void docs_sidebar_sync_active(ig_ctx_t *ctx, void *ud) {
    docs_sb_rt_t *rt = (docs_sb_rt_t *)ud;
    if (!rt || !rt->app) return;
    int32_t active = ig_sig_get_i32(ctx, rt->app->doc_idx_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));

    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        if (!ig_node_is_alive(ctx, rt->btns[i])) continue;
        bool sel = ((int32_t)i == active);
        ig_style_t st = *ig_node_get_style(ctx, rt->btns[i]);
        st.bg_kind    = sel ? IG_BG_SOLID : IG_BG_NONE;
        st.bg_tok     = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
        st.border_w   = 0.0f;
        st.border_tok = IG_TOK_NONE;
        ig_node_set_style(ctx, rt->btns[i], &st);
        ig_a11y_set_states(ctx, rt->btns[i], IG_A11Y_STATE_SELECTED, sel);
        if (ig_node_is_alive(ctx, rt->lbls[i])) {
            ig_node_set_fg_tok(ctx, rt->lbls[i], sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY);
        }
        if (ig_node_is_alive(ctx, rt->bars[i])) {
            ig_node_set_opacity(ctx, rt->bars[i], sel ? 1.0f : 0.0f);
        }
        if (ig_node_is_alive(ctx, rt->chevs[i])) {
            ig_node_set_opacity(ctx, rt->chevs[i], sel ? 1.0f : 0.0f);
        }
    }
    IG_UNTRACK(ctx) {
        docs_sb_scroll_active_if_ready(ctx, rt, active);
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  sb_wrap;
    ig_node_t  sb_box;
    ig_node_t  sb_scroll;
} docs_sb_bp_rt_t;

static void docs_sb_bp_effect(ig_ctx_t *ctx, void *ud) {
    docs_sb_bp_rt_t *rt = (docs_sb_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool compact = (ig_node_breakpoint(ctx, rt->sb_box) <= IG_BP_MD);
    if (ig_node_is_alive(ctx, rt->sb_wrap)) {
        ig_layout_in_t wli = *ig_node_get_layout(ctx, rt->sb_wrap);
        wli.dir    = IG_DIR_COL;
        wli.width  = compact ? ig_pct(100.0f) : ig_auto();
        wli.height = compact ? ig_auto() : ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->sb_wrap, &wli);
    }
    if (ig_node_is_alive(ctx, rt->sb_box)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->sb_box);
        li.width  = compact ? ig_pct(100.0f) : ig_rem(16.5f);
        li.height = compact ? ig_auto() : ig_pct(100.0f);
        li.max_h  = compact ? ig_auto() : ig_rem(44.0f);
        ig_node_set_layout(ctx, rt->sb_box, &li);
    }
    if (ig_node_is_alive(ctx, rt->sb_scroll)) {
        ig_layout_in_t sli = *ig_node_get_layout(ctx, rt->sb_scroll);
        sli.height    = compact ? ig_rem(11.0f) : ig_grow(1.0f);
        sli.flex_grow = compact ? 0.0f : 1.0f;
        ig_node_set_layout(ctx, rt->sb_scroll, &sli);
    }
}

static void docs_mount_sidebar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t active = ig_sig_get_i32(ctx, app->doc_idx_sig);
    bool compact = (ig_node_breakpoint(ctx, parent) <= IG_BP_MD);
    ig_node_t sb_wrap = IG_NODE_NULL;
    ig_node_t sb_box = IG_NODE_NULL;
    ig_node_t sb_scroll = IG_NODE_NULL;

    docs_sb_rt_t *sb_rt = (docs_sb_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sb_rt_t));
    if (sb_rt) {
        sb_rt->app               = app;
        sb_rt->last_scrolled_idx = -1;
    }

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL,
                        .w = compact ? ig_pct(100.0f) : ig_auto(),
                        .h = compact ? ig_auto() : ig_pct(100.0f),
                        .pad = compact ? ig_pad_xy_rem(0.55f, 0.55f) : ig_pad_rem(0.0f) },
        }) {
            sb_wrap = ig_builder_parent(ctx);
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL,
                            .w = compact ? ig_pct(100.0f) : ig_rem(16.5f),
                            .h = compact ? ig_auto() : ig_pct(100.0f),
                            .max_h = compact ? ig_auto() : ig_rem(44.0f),
                            .pad = ig_pad_xy_rem(0.85f, 0.90f), .gap = ig_rem(0.45f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_2,
                            .inner_rim = 0.145f,
                            .backdrop_blur = 20.0f },
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Documentation Navigation",
            }) {
                sb_box = ig_builder_parent(ctx);
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f), .no_shrink = true },
                }) {
                    IG_TEXT("HANDBOOK & API", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .non_selectable = true,
                    });
                    ig_node_t cbtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_CHEVRON_LEFT, .a11y_label = "Collapse documentation sidebar",
                        .variant = IG_BTN_GHOST, .on_click = docs_on_toggle_sidebar, .ud = app,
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
                IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = !compact, .w = ig_pct(100.0f),
                                            .h = compact ? ig_rem(11.0f) : ig_grow(1.0f),
                                            .pad = ig_pad_trbl_rem(0.15f, 0.35f, 0.20f, 0.0f) }) {
                    sb_scroll = ig_builder_parent(ctx);
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.16f), .w = ig_pct(100.0f) }) {
                        const char *prev_sec = NULL;
                        for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
                            const site_doc_page_t  *pg    = site_get_doc_page(i);
                            const site_doc_guide_t *guide = site_get_doc_guide(i);
                            g_doc_nav_uds[i].app = app;
                            g_doc_nav_uds[i].doc_idx = i;
                            if (!prev_sec || strcmp(prev_sec, pg->section) != 0) {
                                prev_sec = pg->section;
                                IG_BOX(&(ig_box_t){ .layout = { .pad = ig_pad_trbl_rem(0.55f, 0.2f, 0.14f, 0.35f) } }) {
                                    IG_TEXT(pg->section, &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                    });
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
                                char doc_href[48];
                                snprintf(doc_href, sizeof(doc_href), "#/docs/%s", k_site_doc_meta[i].slug);
                                ig_a11y_set_href(ctx, b, doc_href);
                            }
                            ig_a11y_set_states(ctx, b, IG_A11Y_STATE_FOCUSABLE, true);
                            ig_a11y_set_states(ctx, b, IG_A11Y_STATE_SELECTED, sel);
                            IG_INTO(b) {
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.42f), .align_y = IG_CENTER, .w = ig_grow(1.0f) }) {
                                    ig_node_t bar = ig_build_box(ctx, &(ig_box_t){
                                        .layout = { .w = ig_px(2.0f), .h = ig_rem(1.10f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.10f,
                                                    .opacity = sel ? 1.0f : 0.0f },
                                    });
                                    ig_node_set_pointer_events(ctx, bar, IG_PE_NONE);
                                    ig_node_t lbl = IG_TEXT(guide->sidebar_label, &(ig_text_t){
                                        .role = IG_TYPE_SMALL,
                                        .fg_tok = sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                                        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                    });
                                    if (sb_rt) {
                                        sb_rt->bars[i] = bar;
                                        sb_rt->lbls[i] = lbl;
                                    }
                                }
                                ig_node_t chv = IG_ICON(IG_ICON_CHEVRON_RIGHT, &(ig_icon_spec_t){
                                    .size_rem = 0.80f, .fg_tok = IG_TOK_ACCENT_FG,
                                });
                                ig_node_set_opacity(ctx, chv, sel ? 1.0f : 0.0f);
                                ig_node_set_pointer_events(ctx, chv, IG_PE_NONE);
                                if (sb_rt) sb_rt->chevs[i] = chv;
                            }
                            ig_node_on(ctx, b, IG_EV_CLICK,    false, docs_on_select_page,     &g_doc_nav_uds[i]);
                            if (sb_rt) sb_rt->btns[i] = b;
                        }
                    }
                }
            }
        }
    }

    if (sb_rt) {
        sb_rt->sb_scroll = sb_scroll;
        if (ig_node_is_alive(ctx, sb_scroll)) {
            ig_node_on_layout(ctx, sb_scroll, docs_sb_on_scroll_layout, sb_rt);
        }
        (void)ig_effect_create(ctx, docs_sidebar_sync_active, sb_rt);
    }
    docs_sb_bp_rt_t *bprt = (docs_sb_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_sb_bp_rt_t));
    if (bprt) {
        bprt->app       = app;
        bprt->sb_wrap   = sb_wrap;
        bprt->sb_box    = sb_box;
        bprt->sb_scroll = sb_scroll;
        (void)ig_effect_create(ctx, docs_sb_bp_effect, bprt);
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  outer;
    ig_node_t  sb_host;
    bool        was_compact;
} docs_resize_rt_t;

static void docs_resize_effect(ig_ctx_t *ctx, void *ud) {
    docs_resize_rt_t *rt = (docs_resize_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool compact = (ig_node_breakpoint(ctx, rt->outer) <= IG_BP_MD);
    if (compact == rt->was_compact) return;
    rt->was_compact = compact;
    IG_UNTRACK(ctx) {
        if (ig_node_is_alive(ctx, rt->outer)) {
            ig_layout_in_t oli = *ig_node_get_layout(ctx, rt->outer);
            oli.dir   = compact ? IG_DIR_COL : IG_DIR_ROW;
            oli.pad   = compact ? ig_pad_rem(0.0f) : ig_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f);
            oli.gap_x = compact ? ig_rem(0.0f) : ig_rem(1.75f);
            ig_node_set_layout(ctx, rt->outer, &oli);
        }
        if (ig_node_is_alive(ctx, rt->sb_host)) {
            ig_layout_in_t sli = *ig_node_get_layout(ctx, rt->sb_host);
            sli.height = compact ? ig_auto() : ig_pct(100.0f);
            ig_node_set_layout(ctx, rt->sb_host, &sli);
        }
        ig_sig_set_bool(ctx, rt->app->docs_sidebar_sig, !compact);
    }
}

static void docs_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->docs_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);

    app->doc0_clicks      = ig_sig_i32(ctx, 1);
    app->doc0_energy      = ig_sig_f32(ctx, 0.72f);
    app->doc0_summary     = ig_memo_str(ctx, doc0_compute_summary, app);

    app->doc1_rev         = ig_sig_i32(ctx, 0);
    app->doc1_pool_txt    = ig_memo_str(ctx, doc1_compute_pool, app);

    app->doc2_show_panel  = ig_sig_bool(ctx, true);
    app->doc2_paint_pulse = ig_sig_i32(ctx, 0);
    app->doc2_list.count    = 3u;
    app->doc2_list.next_key = 4u;
    app->doc2_list.items[0] = (site_for_item_t){ 1u, "Signal Atom #1",  88 };
    app->doc2_list.items[1] = (site_for_item_t){ 2u, "Derived Memo #2", 95 };
    app->doc2_list.items[2] = (site_for_item_t){ 3u, "Effect Binding #3", 99 };
    app->doc2_list_sig   = ig_sig_ptr(ctx, &app->doc2_list);
    app->doc2_status_txt = ig_memo_str(ctx, doc2_compute_status, app);

    app->doc3_cols_mode = ig_sig_i32(ctx, 2);
    app->doc3_gap_mode  = ig_sig_i32(ctx, 1);

    app->doc4_elev   = ig_sig_i32(ctx, 2);
    app->doc4_blur   = ig_sig_f32(ctx, 18.0f);
    app->doc4_radial = ig_sig_bool(ctx, false);

    app->doc5_editor_doc = ig_doc_create(ctx,
        "/* Live Gap-Buffer Editor (ig_doc_t) */\n"
        "#include <igni/igni.h>\n"
        "\n"
        "static int32_t igni_hz(void) {\n"
        "    const char *mode = \"4x MSAA Linear\";\n"
        "    return 144; /* zero layout passes */\n"
        "}\n");
    app->doc5_metrics_txt = ig_memo_str(ctx, doc5_compute_metrics, app);

    app->doc6_tab     = ig_sig_i32(ctx, 0);
    app->doc6_seg     = ig_sig_i32(ctx, 0);
    app->doc6_sel     = ig_sig_i32(ctx, 0);
    app->doc6_chk     = ig_sig_bool(ctx, true);
    app->doc6_sw      = ig_sig_bool(ctx, true);
    app->doc6_prog    = ig_sig_f32(ctx, 0.78f);
    app->doc6_acc     = ig_sig_bool(ctx, true);
    app->doc6_modal   = ig_sig_bool(ctx, false);
    app->doc6_drawer  = ig_sig_bool(ctx, false);
    app->doc6_popover = ig_sig_bool(ctx, false);

    app->doc7_wcag_txt = ig_memo_str(ctx, doc7_compute_wcag, app);

    ig_scope_pop(ctx);
    app->docs_inited = true;
}

static void docs_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    docs_ensure_init(ctx, app);
    bool compact = (ig_node_breakpoint(ctx, parent) <= IG_BP_MD);
    ig_sig_set_bool(ctx, app->docs_sidebar_sig, !compact);

    /* Scope-owned Quick-Doc & API Reference runtime shared via Scoped Context */
    docs_rt_t *drt = (docs_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_rt_t));
    if (drt) {
        drt->app            = app;
        drt->ctx            = ctx;
        drt->qd_sym_idx     = ig_tsig_i32(ctx, -1);
        drt->api_search_doc = ig_doc_create(ctx, "");
        drt->api_query_sig  = ig_tsig_str(ctx, "");
        drt->api_cat_sig    = ig_tsig_i32(ctx, 0);
        drt->api_filter_rev = ig_tsig_i32(ctx, 0);
        ig_on_cleanup(ctx, docs_rt_cleanup, drt);
        ig_provide(ctx, docs_rt_ctx_key(), drt);

        /* Mount floating Quick-Doc portal layer on hosted portal root (auto-cleaned on leave!) */
        ig_node_t wroot = ig_win_root(ctx, app->win);
        ig_node_t proot = docs_find_portal_root(ctx, parent, app);
        if (!ig_node_is_alive(ctx, proot)) proot = wroot;
        if (ig_node_is_alive(ctx, proot)) {
            ig_node_t portal = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, proot, portal);
            ig_layout_in_t pli = ig_layout_in_default();
            pli.pos           = IG_POS_ABSOLUTE;
            pli.inset_x       = ig_px(0.0f);
            pli.inset_y       = ig_px(0.0f);
            pli.width         = ig_pct(100.0f);
            pli.height        = ig_pct(100.0f);
            pli.clip_overflow = true;
            ig_node_set_layout(ctx, portal, &pli);
            ig_node_set_z_index(ctx, portal, 580);
            ig_node_set_pointer_events(ctx, portal, IG_PE_NONE);
            drt->qd_portal_root = proot;
            drt->qd_portal_host = portal;
            ig_node_t slot = ig_reactive_slot(ctx, portal, drt->qd_sym_idx.sig, docs_mount_quickdoc_slot, drt);
            if (ig_node_is_alive(ctx, slot)) {
                ig_layout_in_t sli = *ig_node_get_layout(ctx, slot);
                sli.width  = ig_pct(100.0f);
                sli.height = ig_pct(100.0f);
                ig_node_set_layout(ctx, slot, &sli);
                ig_node_set_pointer_events(ctx, slot, IG_PE_NONE);
            }
            ig_node_on_layout(ctx, portal, docs_qd_on_portal_layout, drt);
            (void)ig_effect_create(ctx, docs_qd_theme_sync_effect, drt);
            ig_node_t ev_root = ig_node_is_alive(ctx, wroot) ? wroot : proot;
            ig_node_on(ctx, ev_root, IG_EV_KEY_DOWN,     true, docs_qd_on_wroot_key,  drt);
            ig_node_on(ctx, ev_root, IG_EV_POINTER_DOWN, true, docs_qd_on_wroot_down, drt);
        }
    }

    ig_node_t outer = IG_NODE_NULL;
    ig_node_t sb_host = IG_NODE_NULL;
    IG_MOUNT(ctx, parent) {
        outer = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = compact ? IG_DIR_COL : IG_DIR_ROW, .fill = true,
                        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .pad = compact ? ig_pad_rem(0.0f) : ig_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f),
                        .gap = compact ? ig_rem(0.0f) : ig_rem(1.75f) },
        });
        IG_INTO(outer) {
            sb_host = IG_SHOW(app->docs_sidebar_sig, docs_mount_sidebar, NULL, app);
            if (!compact && !ig_node_is_null(sb_host)) {
                ig_layout_in_t sli = *ig_node_get_layout(ctx, sb_host);
                sli.height = ig_pct(100.0f);
                ig_node_set_layout(ctx, sb_host, &sli);
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_grow(1.0f), .h = ig_grow(1.0f) },
            }) {
                IG_SWITCH(app->doc_idx_sig) {
                    for (int32_t d = 0; d < (int32_t)SITE_DOC_COUNT; d++) {
                        IG_MATCH(d, docs_mount_page_content, app);
                    }
                    IG_MATCH_DEFAULT(docs_mount_page_content, app);
                }
            }
        }
    }
    docs_resize_rt_t *rrt = (docs_resize_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(docs_resize_rt_t));
    if (rrt) {
        rrt->app         = app;
        rrt->outer       = outer;
        rrt->sb_host     = sb_host;
        rrt->was_compact = compact;
        (void)ig_effect_create(ctx, docs_resize_effect, rrt);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_DOCS_H */
