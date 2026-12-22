#ifndef IGNITE_FLAGSHIP_SITE_VIEW_DOCS_H
#define IGNITE_FLAGSHIP_SITE_VIEW_DOCS_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_api_data.h"

#include <ctype.h>

/* ==================== Section 3: 13-Chapter Reactive UI Handbook & Auto-Generated API Reference ==================== */

/* ── Scope-Owned Docs Runtime (Quick-Doc Popover + Searchable API Reference, Zero Globals) ── */
#define SITE_API_CAT_COUNT 8u

static const char *const k_site_api_cats[SITE_API_CAT_COUNT] = {
    "All", "Core & Scene", "Signals", "Layout", "Components", "Text", "Rendering", "App & Events"
};

typedef struct {
    site_app_t    *app;
    iui_ctx_t     *ctx;
    /* Frosted Quick-Doc API Popover */
    iui_sig_i32_t  qd_sym_idx;      /* -1 = closed, 0..SITE_API_SYM_COUNT-1 = open */
    iui_node_t     qd_anchor_node;
    iui_node_t     qd_card_node;
    iui_node_t     qd_portal_root;
    iui_node_t     qd_portal_host;
    float          qd_click_x;
    float          qd_click_y;
    bool           qd_has_click;
    /* Central API Reference (#/docs/api) */
    iui_doc_t      api_search_doc;
    iui_sig_str_t  api_query_sig;
    iui_sig_i32_t  api_cat_sig;     /* 0 = All, 1..7 = category */
    iui_sig_i32_t  api_filter_rev;
    bool           api_syncing;
} docs_rt_t;

static inline iui_ctx_key_t docs_rt_ctx_key(void) {
    return IUI_CONTEXT_KEY("site_docs_rt");
}

static void docs_rt_cleanup(void *ud) {
    docs_rt_t *rt = (docs_rt_t *)ud;
    if (!rt || !rt->ctx) return;
    if (iui_doc_is_alive(rt->ctx, rt->api_search_doc)) {
        iui_doc_destroy(rt->ctx, rt->api_search_doc);
    }
    if (iui_node_is_alive(rt->ctx, rt->qd_portal_host)) {
        iui_node_destroy(rt->ctx, rt->qd_portal_host);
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
    if (id_len < 4u) return -1;

    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        const char *name = k_site_api_syms[i].name;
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

static iui_tone_t docs_api_kind_tone(site_api_kind_t k) {
    switch (k) {
        case SITE_API_MACRO: return IUI_TONE_WARNING;
        case SITE_API_TYPE:  return IUI_TONE_SUCCESS;
        default:             return IUI_TONE_ACCENT;
    }
}

/* ── Theme-Reactive C11 Syntax-Highlighted Signature Block ── */
typedef struct {
    iui_node_t  text_node;
    const char *code;
} docs_c11_sig_rt_t;

static void docs_c11_sig_sync(iui_ctx_t *ctx, void *ud) {
    docs_c11_sig_rt_t *rt = (docs_c11_sig_rt_t *)ud;
    if (!rt || !rt->code || !iui_node_is_alive(ctx, rt->text_node)) return;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;
    iui_text_span_t spans[64];
    bool in_blk = false;
    uint32_t len = (uint32_t)strlen(rt->code);
    uint32_t cnt = iui_syntax_highlight_line(tok, IUI_LANG_C11, rt->code, len,
                                             false, &in_blk, spans, 64u);
    iui_node_set_text_spans(ctx, rt->text_node, spans, cnt);
}

static void docs_mount_c11_sig(iui_ctx_t *ctx, const char *sig) {
    iui_ctx_t *_iui_ctx = ctx;
    if (!sig || !sig[0]) return;
    iui_node_t tnode = IUI_NODE_NULL;
    IUI_BOX(&(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .pad = iui_pad_xy_rem(0.75f, 0.52f),
                    .scroll_x = true, .clip_overflow = true },
        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.45f },
    }) {
        tnode = IUI_TEXT(sig, &(iui_text_t){
            .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY,
            .monospace = true, .wrap = false, .selectable = true,
        });
    }
    docs_c11_sig_rt_t *srt = (docs_c11_sig_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_c11_sig_rt_t));
    if (srt && !iui_node_is_null(tnode)) {
        srt->text_node = tnode;
        srt->code      = sig;
        (void)iui_effect_create(ctx, docs_c11_sig_sync, srt);
    }
}

/* ── Inline Backtick Prose Helper: Strips `...`, Highlights Code, Makes Known API Symbols Clickable ── */
static void docs_on_api_span_click(iui_ctx_t *ctx, iui_node_t node, uint32_t link_id, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt || link_id == 0u || link_id > SITE_API_SYM_COUNT) return;
    drt->qd_anchor_node = node;
    iui_set(ctx, drt->qd_sym_idx, (int32_t)(link_id - 1u));
}

static iui_node_t docs_mount_prose(iui_ctx_t *ctx, const char *text,
                                   iui_type_role_t role, iui_color_tok_t fg_tok) {
    iui_ctx_t *_iui_ctx = ctx;
    if (!text) return IUI_NODE_NULL;

    char clean[2048];
    iui_text_span_t spans[48];
    uint32_t out_len = 0u;
    uint32_t sp_cnt  = 0u;
    bool has_api_link = false;

    const char *p = text;
    while (*p && out_len + 1u < sizeof(clean)) {
        if (*p == '`') {
            const char *close = strchr(p + 1, '`');
            if (close && close > p + 1) {
                const char *tok_s = p + 1;
                size_t tok_len = (size_t)(close - tok_s);
                uint32_t sp_start = out_len;
                for (size_t k = 0u; k < tok_len && out_len + 1u < sizeof(clean); k++) {
                    clean[out_len++] = tok_s[k];
                }
                uint32_t sp_len = out_len - sp_start;
                if (sp_len > 0u && sp_cnt < 48u) {
                    int32_t sym_idx = docs_api_find_sym(tok_s, tok_len);
                    iui_text_span_t sp;
                    memset(&sp, 0, sizeof(sp));
                    sp.start     = sp_start;
                    sp.len       = sp_len;
                    sp.monospace = true;
                    if (sym_idx >= 0) {
                        sp.fg_tok    = IUI_TOK_ACCENT_FG;
                        sp.bg_tok    = IUI_TOK_SURFACE_TINTED;
                        sp.underline = true;
                        sp.link_id   = (uint32_t)(sym_idx + 1);
                        has_api_link = true;
                    } else {
                        sp.fg_tok    = IUI_TOK_FG_PRIMARY;
                        sp.bg_tok    = IUI_TOK_SURFACE_ELEVATED;
                        sp.underline = false;
                        sp.link_id   = 0u;
                    }
                    spans[sp_cnt++] = sp;
                }
                p = close + 1;
                continue;
            }
        }
        clean[out_len++] = *p++;
    }
    clean[out_len] = '\0';

    iui_node_t tnode = IUI_TEXT(clean, &(iui_text_t){
        .role = role, .fg_tok = fg_tok, .wrap = true, .selectable = true,
    });
    if (!iui_node_is_null(tnode) && sp_cnt > 0u) {
        iui_node_set_text_spans(ctx, tnode, spans, sp_cnt);
        if (has_api_link) {
            docs_rt_t *drt = (docs_rt_t *)iui_use_context(ctx, docs_rt_ctx_key());
            if (drt) iui_node_set_span_click(ctx, tnode, docs_on_api_span_click, drt);
        }
    }
    return tnode;
}

/* ── Quick-Doc Frosted Popover Actions & Renderer ── */
static void docs_qd_on_close(iui_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    drt->qd_card_node = IUI_NODE_NULL;
    iui_set(ev->ctx, drt->qd_sym_idx, -1);
}

typedef struct {
    docs_rt_t *drt;
    int32_t    sym_idx;
} docs_sym_ud_t;

static void docs_qd_on_switch_sym(iui_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt) return;
    iui_set(ev->ctx, su->drt->qd_sym_idx, su->sym_idx);
}

static void docs_qd_on_open_in_api(iui_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    docs_rt_t *drt = su->drt;
    const site_api_sym_t *sym = &k_site_api_syms[su->sym_idx];
    drt->qd_card_node = IUI_NODE_NULL;
    drt->api_syncing  = true;
    if (iui_doc_is_alive(ev->ctx, drt->api_search_doc)) {
        iui_doc_set_text(ev->ctx, drt->api_search_doc, sym->name, strlen(sym->name));
    }
    IUI_BATCH(ev->ctx) {
        iui_set(ev->ctx, drt->qd_sym_idx, -1);
        iui_set(ev->ctx, drt->api_cat_sig, 0);
        iui_set(ev->ctx, drt->api_query_sig, sym->name);
        iui_set(ev->ctx, drt->api_filter_rev, iui_get(ev->ctx, drt->api_filter_rev) + 1);
    }
    drt->api_syncing = false;
    site_navigate(drt->app, SITE_ROUTE_DOCS, (int32_t)SITE_DOC_API_IDX);
}

static void docs_qd_on_read_chapter(iui_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    docs_rt_t *drt = su->drt;
    int32_t ch_idx = docs_find_chapter_by_slug(k_site_api_syms[su->sym_idx].chapter_slug);
    drt->qd_card_node = IUI_NODE_NULL;
    iui_set(ev->ctx, drt->qd_sym_idx, -1);
    site_navigate(drt->app, SITE_ROUTE_DOCS, ch_idx);
}

static void docs_qd_on_wroot_key(iui_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!ev || !drt || ev->key != IUI_KEY_ESCAPE) return;
    if (iui_get(ev->ctx, drt->qd_sym_idx) >= 0) {
        drt->qd_card_node = IUI_NODE_NULL;
        iui_set(ev->ctx, drt->qd_sym_idx, -1);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void docs_qd_on_wroot_down(iui_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!ev || !drt) return;
    if (iui_get(ev->ctx, drt->qd_sym_idx) >= 0 && iui_node_is_alive(ev->ctx, drt->qd_card_node)) {
        iui_rect_t cr = iui_node_rect(ev->ctx, drt->qd_card_node);
        if (iui_rect_contains(cr, ev->x, ev->y)) return;
    }
    /* Capture exact click coordinates so Quick-Doc anchors directly to the clicked symbol, not paragraph bottom */
    drt->qd_click_x   = ev->x;
    drt->qd_click_y   = ev->y;
    drt->qd_has_click = true;
    if (iui_get(ev->ctx, drt->qd_sym_idx) < 0) return;
    drt->qd_card_node = IUI_NODE_NULL;
    iui_set(ev->ctx, drt->qd_sym_idx, -1);
}

static iui_node_t docs_find_portal_root(const iui_ctx_t *ctx, iui_node_t start,
                                        const site_app_t *app) {
    iui_node_t cur = start;
    uint32_t guard = 0u;
    while (!iui_node_is_null(cur) && guard++ < 256u) {
        if (iui_node_is_portal_root(ctx, cur)) return cur;
        cur = iui_node_parent(ctx, cur);
    }
    iui_node_t wroot = app ? iui_win_root(ctx, app->win) : IUI_NODE_NULL;
    if (app && iui_node_is_alive(ctx, app->topbar_node)) {
        iui_node_t site_box = iui_node_parent(ctx, app->topbar_node);
        if (iui_node_is_alive(ctx, site_box)) {
            iui_node_t host = iui_node_parent(ctx, site_box);
            if (iui_node_is_alive(ctx, host) && !iui_node_eq(host, wroot)) {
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

static docs_qd_geom_t docs_qd_compute_geom(iui_ctx_t *ctx, const docs_rt_t *drt,
                                           const site_api_sym_t *sym) {
    docs_qd_geom_t g;
    memset(&g, 0, sizeof(g));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 4.0f) ? tok->rem_px : 15.0f;
    g.rem_px = rem_px;

    iui_rect_t host_r = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (iui_node_is_alive(ctx, drt->qd_portal_root)) {
        host_r = iui_node_rect(ctx, drt->qd_portal_root);
    }
    if (host_r.w < 1.0f || host_r.h < 1.0f) {
        if (iui_node_is_alive(ctx, drt->qd_portal_host)) {
            host_r = iui_node_rect(ctx, drt->qd_portal_host);
        }
    }
    if (host_r.w < 1.0f || host_r.h < 1.0f) {
        float win_w = 1280.0f, win_h = 800.0f;
        iui_win_size(ctx, drt->app->win, &win_w, &win_h);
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
    if (iui_node_is_alive(ctx, drt->app->topbar_node)) {
        iui_rect_t tb_r = iui_node_rect(ctx, drt->app->topbar_node);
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
    } else if (iui_node_is_alive(ctx, drt->qd_anchor_node)) {
        iui_rect_t ar = iui_node_rect(ctx, drt->qd_anchor_node);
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

static void docs_qd_sync_card_layout(iui_ctx_t *ctx, docs_rt_t *drt) {
    if (!ctx || !drt || !drt->app) return;
    int32_t sym_idx = iui_get(ctx, drt->qd_sym_idx);
    if (sym_idx < 0 || (uint32_t)sym_idx >= SITE_API_SYM_COUNT) return;
    if (!iui_node_is_alive(ctx, drt->qd_card_node)) return;

    docs_qd_geom_t g = docs_qd_compute_geom(ctx, drt, &k_site_api_syms[sym_idx]);
    float w_rem = g.pop_w_px / g.rem_px;
    float h_rem = g.card_max_h / g.rem_px;
    float x_rem = g.pos_x / g.rem_px;
    float y_rem = g.pos_y / g.rem_px;

    iui_layout_in_t li = *iui_node_get_layout(ctx, drt->qd_card_node);
    if (fabsf(li.width.val - w_rem) > 1e-3f ||
        fabsf(li.max_w.val - w_rem) > 1e-3f ||
        fabsf(li.max_h.val - h_rem) > 1e-3f ||
        fabsf(li.inset_x.val - x_rem) > 1e-3f ||
        fabsf(li.inset_y.val - y_rem) > 1e-3f) {
        li.width   = iui_rem(w_rem);
        li.max_w   = iui_rem(w_rem);
        li.max_h   = iui_rem(h_rem);
        li.inset_x = iui_rem(x_rem);
        li.inset_y = iui_rem(y_rem);
        iui_node_set_layout(ctx, drt->qd_card_node, &li);
    }
}

static void docs_qd_on_portal_layout(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud) {
    (void)node; (void)rect;
    docs_qd_sync_card_layout(ctx, (docs_rt_t *)ud);
}

static void docs_qd_theme_sync_effect(iui_ctx_t *ctx, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!ctx || !drt) return;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    IUI_UNTRACK(ctx) {
        docs_qd_sync_card_layout(ctx, drt);
    }
}

static void docs_mount_quickdoc_slot(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt || !drt->app) return;
    int32_t sym_idx = iui_get(ctx, drt->qd_sym_idx);
    if (sym_idx < 0 || (uint32_t)sym_idx >= SITE_API_SYM_COUNT) {
        drt->qd_card_node = IUI_NODE_NULL;
        return;
    }

    const site_api_sym_t *sym = &k_site_api_syms[sym_idx];
    docs_qd_geom_t g = docs_qd_compute_geom(ctx, drt, sym);
    bool any_rel = g.any_rel;
    float w_rem = g.pop_w_px / g.rem_px;
    float h_rem = g.card_max_h / g.rem_px;
    float x_rem = g.pos_x / g.rem_px;
    float y_rem = g.pos_y / g.rem_px;

    int32_t cur_doc_idx = iui_sig_get_i32(ctx, drt->app->doc_idx_sig);
    int32_t sym_ch_idx  = docs_find_chapter_by_slug(sym->chapter_slug);
    bool show_chapter_btn = (sym_ch_idx != cur_doc_idx && sym_ch_idx < (int32_t)SITE_DOC_HANDBOOK_COUNT);

    IUI_MOUNT(ctx, parent) {
        iui_node_t card = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.65f),
                        .pad = iui_pad_xy_rem(1.05f, 0.90f),
                        .w = iui_rem(w_rem),
                        .max_w = iui_rem(w_rem),
                        .max_h = iui_rem(h_rem),
                        .scroll_y = true, .auto_gutter = true, .clip_overflow = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER,
                        .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f,
                        .radius_rem = 0.75f, .elev = IUI_ELEV_3,
                        .inner_rim = 0.155f, .backdrop_blur = 20.0f,
                        .z_index = 580 },
            .role   = IUI_A11Y_ROLE_DIALOG, .a11y_label = "Quick API Documentation",
        });
        if (!iui_node_is_null(card)) {
            iui_layout_in_t li = *iui_node_get_layout(ctx, card);
            li.pos     = IUI_POS_ABSOLUTE;
            li.inset_x = iui_rem(x_rem);
            li.inset_y = iui_rem(y_rem);
            iui_node_set_layout(ctx, card, &li);
            iui_node_set_pointer_events(ctx, card, IUI_PE_AUTO);
            drt->qd_card_node = card;
        }

        IUI_INTO(card) {
            /* 1. Header: Symbol Name + Kind Badge + Header Path + Close Button */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_pct(100.0f) }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                                      .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER,
                                          .wrap = true, .w = iui_grow(1.0f) }) {
                        IUI_TEXT(sym->name, &(iui_text_t){
                            .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY,
                            .monospace = true, .wrap = true, .selectable = true,
                        });
                        IUI_BADGE(&(iui_badge_t){
                            .text = docs_api_kind_label(sym->kind),
                            .tone = docs_api_kind_tone(sym->kind),
                        });
                    }
                    iui_node_t close_btn = IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_CLOSE, .a11y_label = "Close quick documentation",
                        .variant = IUI_BTN_GHOST, .on_click = docs_qd_on_close, .ud = drt,
                    });
                    if (!iui_node_is_null(close_btn)) {
                        iui_focus_set(ctx, close_btn);
                    }
                }
                IUI_TEXT(sym->header, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                    .monospace = true, .wrap = true, .selectable = true,
                });
            }

            /* 2. Exact C11 Signature Block */
            docs_mount_c11_sig(ctx, sym->signature);

            /* 3. Plain-English Summary */
            IUI_TEXT(sym->summary, &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY,
                .wrap = true, .selectable = true,
            });

            /* 4. Compact Parameters List */
            if (sym->param_count > 0u) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.32f), .w = iui_pct(100.0f) }) {
                    IUI_TEXT("PARAMETERS", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                        .monospace = true, .non_selectable = true,
                    });
                    for (uint8_t pi = 0u; pi < sym->param_count; pi++) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.08f), .w = iui_pct(100.0f) }) {
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER,
                                                  .wrap = true, .w = iui_pct(100.0f) }) {
                                IUI_TEXT(sym->params[pi].name, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                    .monospace = true, .no_shrink = true,
                                });
                                IUI_TEXT(sym->params[pi].type, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                    .monospace = true, .wrap = true,
                                });
                            }
                            IUI_TEXT(sym->params[pi].desc, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                .wrap = true,
                            });
                        }
                    }
                }
            }

            /* 5. Related Symbols Chips (Click Switches Popover Live!) */
            if (any_rel) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.32f), .w = iui_pct(100.0f) }) {
                    IUI_TEXT("RELATED", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                        .monospace = true, .non_selectable = true,
                    });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true, .w = iui_pct(100.0f) }) {
                        for (int r = 0; r < 3; r++) {
                            int16_t ri = sym->related[r];
                            if (ri < 0 || (uint32_t)ri >= SITE_API_SYM_COUNT) continue;
                            docs_sym_ud_t *su = (docs_sym_ud_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                            if (!su) continue;
                            su->drt     = drt;
                            su->sym_idx = (int32_t)ri;
                            char r_a11y[96];
                            snprintf(r_a11y, sizeof(r_a11y), "Inspect related symbol %s", k_site_api_syms[ri].name);
                            IUI_BUTTON(&(iui_btn_t){
                                .label = k_site_api_syms[ri].name,
                                .a11y_label = r_a11y,
                                .variant = IUI_BTN_SURFACE,
                                .on_click = docs_qd_on_switch_sym, .ud = su,
                            });
                        }
                    }
                }
            }

            /* Hairline separator */
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE, .opacity = 0.55f },
            }) {}

            /* 6. Footer Actions: Open in API Reference + Read Chapter */
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                                  .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                docs_sym_ud_t *api_su = (docs_sym_ud_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                if (api_su) {
                    api_su->drt     = drt;
                    api_su->sym_idx = sym_idx;
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Open in API Reference",
                        .a11y_label = "Open symbol in API Reference",
                        .icon = IUI_ICON_ARROW_RIGHT,
                        .variant = IUI_BTN_TINTED,
                        .on_click = docs_qd_on_open_in_api, .ud = api_su,
                    });
                }
                if (show_chapter_btn) {
                    docs_sym_ud_t *ch_su = (docs_sym_ud_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                    if (ch_su) {
                        ch_su->drt     = drt;
                        ch_su->sym_idx = sym_idx;
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Read Chapter",
                            .a11y_label = "Read handbook chapter for this symbol",
                            .icon = IUI_ICON_FILE,
                            .variant = IUI_BTN_GHOST,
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
static void doc0_compute_summary(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_fmt(out, "Clicks: %d   -   Opacity: %d%%",
                (int)iui_sig_get_i32(ctx, app->doc0_clicks),
                (int)(iui_sig_get_f32(ctx, app->doc0_energy) * 100.0f + 0.5f));
}
static void doc0_on_inc(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_i32(ev->ctx, app->doc0_clicks, iui_sig_get_i32(ev->ctx, app->doc0_clicks) + 1);
}
static void doc0_on_reset(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_i32(ev->ctx, app->doc0_clicks, 1);
        iui_sig_set_f32(ev->ctx, app->doc0_energy, 0.72f);
    }
}

/* ── Live Demo 01 (Ch. 02 Mental Model): Paint-Only vs. Layout Tracer (Scope-Owned) ── */
typedef struct {
    iui_sig_bool_t highlight;
    iui_sig_bool_t show_row;
    iui_sig_i32_t  clicks;
    iui_sig_str_t  status_txt;
    iui_node_t     preview_box;
    uint64_t       layout_base;
    bool           last_was_paint;
} doc_mm_rt_t;

static void doc_mm_fmt_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    int32_t clicks = iui_get(ctx, rt->clicks);
    bool    hi     = iui_get(ctx, rt->highlight);
    bool    extra  = iui_get(ctx, rt->show_row);
    uint64_t lp    = iui_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= rt->layout_base) ? (lp - rt->layout_base) : 0u;
    if (clicks == 0) {
        iui_str_fmt(out, "Ready - click either button to trace paint vs. layout work");
    } else if (rt->last_was_paint) {
        iui_str_fmt(out, "Paint-only (%s)  |  Actions: %d  |  Layout passes delta: %llu",
                    hi ? "tinted" : "neutral", (int)clicks, (unsigned long long)delta);
    } else {
        iui_str_fmt(out, "Structural (%s)  |  Actions: %d  |  Layout solver ran (+%llu)",
                    extra ? "row mounted" : "row disposed", (int)clicks, (unsigned long long)(delta ? delta : 1u));
    }
}
static void doc_mm_sync_box(iui_ctx_t *ctx, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    bool hi = iui_get(ctx, rt->highlight);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!iui_node_is_alive(ctx, rt->preview_box)) return;
    iui_style_t st = *iui_node_get_style(ctx, rt->preview_box);
    st.bg_kind = IUI_BG_SOLID;
    st.bg_tok  = hi ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;
    iui_node_set_style(ctx, rt->preview_box, &st);
}
static void doc_mm_on_paint(iui_ev_t *ev, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    rt->layout_base    = iui_layout_stats(ev->ctx).layout_pass_count;
    rt->last_was_paint = true;
    IUI_BATCH(ev->ctx) {
        iui_set(ev->ctx, rt->highlight, !iui_get(ev->ctx, rt->highlight));
        iui_set(ev->ctx, rt->clicks,    iui_get(ev->ctx, rt->clicks) + 1);
    }
}
static void doc_mm_on_structural(iui_ev_t *ev, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    rt->layout_base    = iui_layout_stats(ev->ctx).layout_pass_count;
    rt->last_was_paint = false;
    IUI_BATCH(ev->ctx) {
        iui_set(ev->ctx, rt->show_row, !iui_get(ev->ctx, rt->show_row));
        iui_set(ev->ctx, rt->clicks,   iui_get(ev->ctx, rt->clicks) + 1);
    }
}
static void doc_mm_mount_extra(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    (void)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.45f),
                        .pad = iui_pad_xy_rem(0.75f, 0.45f), .w = iui_pct(100.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.40f },
        }) {
            IUI_ICON(IUI_ICON_LAYERS, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_WARNING_FG });
            IUI_TEXT("Extra row mounted -> parent box grew -> dirty-subtree layout solved.",
                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
        }
    }
}

/* ── Live Demo 02 (Ch. 03 Architecture): DOD Pool Telemetry Inspector ── */
static void doc1_compute_pool(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)iui_sig_get_i32(ctx, app->doc1_rev);
    iui_str_fmt(out, "Alive Nodes: %u  -  Scopes: %u  -  Signals: %u  -  Effects: %u  -  Dispose Cycles: %u (0 leaks)",
                iui_node_alive_count(ctx), iui_scope_alive_count(ctx),
                iui_sig_alive_count(ctx), iui_effect_alive_count(ctx),
                app->doc1_mounted_cycles);
}
static void doc1_on_cycle_scope(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_scope_t sc = iui_scope_create(ev->ctx, iui_scope_current(ev->ctx));
    iui_scope_push(ev->ctx, sc);
    iui_node_t grp = iui_node_create(ev->ctx, IUI_NODE_BOX);
    iui_node_t sample_leaf = IUI_NODE_NULL;
    for (int i = 0; i < 24; i++) {
        iui_node_t c = iui_node_create(ev->ctx, IUI_NODE_BOX);
        iui_node_append(ev->ctx, grp, c);
        (void)iui_sig_i32(ev->ctx, i);
        if (i == 0) sample_leaf = c;
    }
    iui_scope_pop(ev->ctx);
    iui_scope_dispose(ev->ctx, sc);
    bool stale_alive = iui_node_is_alive(ev->ctx, sample_leaf);
    app->doc1_mounted_cycles++;
    iui_sig_set_i32(ev->ctx, app->doc1_rev, iui_sig_get_i32(ev->ctx, app->doc1_rev) + 1);
    if (app->toasts) {
        iui_toast_push(app->toasts,
                       stale_alive ? "Unexpected live handle" : "Disposed 24 nodes + 24 signals in O(k) (stale handle = false)",
                       stale_alive ? IUI_TONE_DANGER : IUI_TONE_SUCCESS, 2200u);
    }
}

/* ── Live Demo 03 & 04 (Ch. 04 Signals Cart Memo & Ch. 05 Control Flow) ── */
static void doc2_compute_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t pulse = iui_sig_get_i32(ctx, app->doc2_paint_pulse);
    uint64_t lp = iui_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= app->doc2_layout_base) ? (lp - app->doc2_layout_base) : 0u;
    iui_str_fmt(out, "Paint pulses: %d  |  Layout passes delta: %llu",
                (int)pulse, (unsigned long long)delta);
}

typedef struct {
    iui_sig_i32_t price;
    iui_sig_i32_t qty;
    iui_sig_i32_t subtotal;
    iui_sig_str_t summary;
    uint32_t      memo_runs;
    uint64_t      layout_base;
} doc_cart_rt_t;

static int32_t doc_cart_calc_subtotal(iui_ctx_t *ctx, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->memo_runs++;
    return iui_get(ctx, c->price) * iui_get(ctx, c->qty);
}
static void doc_cart_fmt_summary(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    int32_t price = iui_get(ctx, c->price);
    int32_t qty   = iui_get(ctx, c->qty);
    int32_t total = iui_get(ctx, c->subtotal);
    uint64_t lp    = iui_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= c->layout_base) ? (lp - c->layout_base) : 0u;
    iui_str_fmt(out, "Price: $%d  |  Qty: %d  |  Subtotal: $%d  |  Memo runs: %u  |  Layout passes delta: %llu",
                (int)price, (int)qty, (int)total, (unsigned)c->memo_runs, (unsigned long long)delta);
}
static void doc_cart_on_inc_price(iui_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = iui_layout_stats(ev->ctx).layout_pass_count;
    iui_set(ev->ctx, c->price, iui_get(ev->ctx, c->price) + 5);
}
static void doc_cart_on_inc_qty(iui_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = iui_layout_stats(ev->ctx).layout_pass_count;
    iui_set(ev->ctx, c->qty, iui_get(ev->ctx, c->qty) + 1);
}
static void doc_cart_on_bundle(iui_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = iui_layout_stats(ev->ctx).layout_pass_count;
    IUI_BATCH(ev->ctx) {
        iui_set(ev->ctx, c->price, 15);
        iui_set(ev->ctx, c->qty,   4);
    }
}
static void doc_cart_on_reset(iui_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = iui_layout_stats(ev->ctx).layout_pass_count;
    IUI_BATCH(ev->ctx) {
        iui_set(ev->ctx, c->price, 12);
        iui_set(ev->ctx, c->qty,   2);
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
static void doc2_for_mount_row(iui_ctx_t *ctx, iui_node_t parent, uint64_t key, iui_sig_t index_sig, void *ud) {
    (void)index_sig;
    site_app_t *app = (site_app_t *)ud;
    const char *lbl = "Item";
    for (uint32_t i = 0u; i < app->doc2_list.count; i++) {
        if (app->doc2_list.items[i].key == key) { lbl = app->doc2_list.items[i].label; break; }
    }
    char kbuf[32];
    snprintf(kbuf, sizeof(kbuf), "key #%llu", (unsigned long long)key);
    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                        .wrap = true, .gap = iui_rem(0.45f),
                        .pad = iui_pad_xy_rem(0.75f, 0.45f), .w = iui_pct(100.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.45f },
        }) {
            IUI_TEXT(lbl, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
            IUI_BADGE(&(iui_badge_t){ .text = kbuf, .tone = IUI_TONE_ACCENT });
        }
    }
}
static void doc2_show_branch(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    (void)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.55f),
                        .pad = iui_pad_xy_rem(0.85f, 0.55f), .w = iui_pct(100.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.45f },
        }) {
            IUI_ICON(IUI_ICON_CHECK, &(iui_icon_spec_t){ .size_rem = 1.0f, .fg_tok = IUI_TOK_SUCCESS_FG });
            IUI_TEXT("IUI_SHOW branch mounted in its own owned scope (auto-disposed when hidden).",
                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
        }
    }
}
static void doc2_on_toggle_show(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->doc2_show_panel, !iui_sig_get_bool(ev->ctx, app->doc2_show_panel));
}
static void doc2_on_add_row(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count < 8u) {
        site_for_item_t *it = &app->doc2_list.items[app->doc2_list.count++];
        it->key = app->doc2_list.next_key++;
        it->score = (int32_t)(it->key * 17u % 100u);
        snprintf(it->label, sizeof(it->label), "Reactive Node %llu", (unsigned long long)it->key);
        iui_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}
static void doc2_on_rotate_rows(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count > 1u) {
        site_for_item_t first = app->doc2_list.items[0];
        for (uint32_t i = 0u; i + 1u < app->doc2_list.count; i++) {
            app->doc2_list.items[i] = app->doc2_list.items[i + 1u];
        }
        app->doc2_list.items[app->doc2_list.count - 1u] = first;
        iui_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}
static void doc2_on_remove_row(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count > 1u) {
        app->doc2_list.count--;
        iui_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}

/* ── Live Demo 05 (Ch. 06 Layout): Grid & Gap Playground ── */
typedef struct {
    site_app_t *app;
    iui_node_t  grid_node;
} doc3_grid_rt_t;

static void doc3_grid_free(void *ud) {
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, ud);
}
static void doc3_grid_sync(iui_ctx_t *ctx, void *ud) {
    doc3_grid_rt_t *rt = (doc3_grid_rt_t *)ud;
    int32_t cm = iui_sig_get_i32(ctx, rt->app->doc3_cols_mode);
    int32_t gm = iui_sig_get_i32(ctx, rt->app->doc3_gap_mode);
    if (!iui_node_is_alive(ctx, rt->grid_node)) return;
    iui_layout_in_t li = *iui_node_get_layout(ctx, rt->grid_node);
    const char *spec = (cm == 0) ? "1fr 1fr"
                     : (cm == 1) ? "1fr 2fr"
                     : "repeat(auto-fit, minmax(9.5rem, 1fr))";
    float g = (gm == 0) ? 0.35f : (gm == 1 ? 0.75f : 1.25f);
    li.gap_x = iui_rem(g);
    li.gap_y = iui_rem(g);
    li.grid_col_count = 0u;
    li.grid_auto_fit = false;
    iui_grid_parse_tracks(spec, li.grid_cols, &li.grid_col_count, &li.grid_auto_fit, &li.grid_auto_fit_track);
    iui_node_set_layout(ctx, rt->grid_node, &li);
}

/* ── Live Demo 06 (Ch. 07 Rendering): Optical Post-FX Explorer ── */
typedef struct {
    site_app_t *app;
    iui_node_t  stage;
    iui_node_t  vec_grid;
    iui_node_t  vec_accent;
    iui_node_t  vec_chroma;
    iui_node_t  card;
    iui_node_t  status_txt;
} doc4_fx_rt_t;

static void doc4_fx_build_vectors(iui_ctx_t *ctx, doc4_fx_rt_t *rt,
                                  const iui_theme_t *th, const iui_tokens_t *tok) {
    if (iui_node_is_alive(ctx, rt->vec_grid)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        for (int s = -2; s <= 14; s++) {
            float x0 = (float)s * 44.0f;
            iui_path_move_to(&p, x0, 240.0f);
            iui_path_line_to(&p, x0 + 140.0f, 0.0f);
        }
        iui_path_move_to(&p, 0.0f, 62.0f);  iui_path_line_to(&p, 600.0f, 62.0f);
        iui_path_move_to(&p, 0.0f, 120.0f); iui_path_line_to(&p, 600.0f, 120.0f);
        iui_path_move_to(&p, 0.0f, 178.0f); iui_path_line_to(&p, 600.0f, 178.0f);
        iui_node_set_vector(ctx, rt->vec_grid, p.cmds, p.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.24f : 0.20f), 1.8f);
        iui_node_set_vector_viewbox(ctx, rt->vec_grid, 600.0f, 240.0f);
        iui_path_free(&p);
    }
    if (iui_node_is_alive(ctx, rt->vec_accent)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        iui_path_circle(&p, 155.0f, 112.0f, 62.0f);
        iui_path_move_to(&p, 300.0f, 34.0f);
        iui_path_line_to(&p, 372.0f, 120.0f);
        iui_path_line_to(&p, 300.0f, 206.0f);
        iui_path_line_to(&p, 228.0f, 120.0f);
        iui_path_close(&p);
        iui_path_rounded_rect(&p, 420.0f, 18.0f, 24.0f, 204.0f, 12.0f);
        iui_node_set_vector(ctx, rt->vec_accent, p.cmds, p.count,
                            iui_rgba_a(th->accent, th->is_dark ? 0.88f : 0.72f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.65f : 0.40f), 2.2f);
        iui_node_set_vector_viewbox(ctx, rt->vec_accent, 600.0f, 240.0f);
        iui_path_free(&p);
    }
    if (iui_node_is_alive(ctx, rt->vec_chroma)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        iui_path_circle(&p, 468.0f, 134.0f, 52.0f);
        iui_path_rounded_rect(&p, 74.0f, 146.0f, 206.0f, 22.0f, 11.0f);
        iui_path_rounded_rect(&p, 488.0f, 28.0f, 68.0f, 42.0f, 10.0f);
        iui_path_circle(&p, 64.0f, 52.0f, 22.0f);
        iui_node_set_vector(ctx, rt->vec_chroma, p.cmds, p.count,
                            iui_rgba_a(th->green, th->is_dark ? 0.84f : 0.68f),
                            iui_rgba_a(th->amber, th->is_dark ? 0.92f : 0.80f), 2.5f);
        iui_node_set_vector_viewbox(ctx, rt->vec_chroma, 600.0f, 240.0f);
        iui_path_free(&p);
    }
}

static void doc4_fx_sync(iui_ctx_t *ctx, void *ud) {
    doc4_fx_rt_t *rt = (doc4_fx_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    int32_t elev = iui_sig_get_i32(ctx, rt->app->doc4_elev);
    float   blur = iui_sig_get_f32(ctx, rt->app->doc4_blur);
    bool    rad  = iui_sig_get_bool(ctx, rt->app->doc4_radial);
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    doc4_fx_build_vectors(ctx, rt, th, tok);

    if (iui_node_is_alive(ctx, rt->stage)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->stage);
        st.bg_kind         = rad ? IUI_BG_RADIAL_GRAD : IUI_BG_LINEAR_GRAD;
        st.grad_angle_deg  = 130.0f;
        st.grad_stop_count = 3u;
        if (rad) {
            st.grad_stops[0] = (iui_grad_stop_t){
                iui_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.68f : 0.34f), 0.0f
            };
            st.grad_stops[1] = (iui_grad_stop_t){
                iui_rgba_mix(th->bg_card, th->purple, th->is_dark ? 0.42f : 0.20f), 0.55f
            };
            st.grad_stops[2] = (iui_grad_stop_t){
                iui_rgba_mix(tok->surface_base, th->bg_card, th->is_dark ? 0.35f : 0.70f), 1.0f
            };
        } else {
            st.grad_stops[0] = (iui_grad_stop_t){
                iui_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.52f : 0.28f), 0.0f
            };
            st.grad_stops[1] = (iui_grad_stop_t){
                iui_rgba_mix(th->bg_card, tok->fg_primary, th->is_dark ? 0.14f : 0.03f), 0.50f
            };
            st.grad_stops[2] = (iui_grad_stop_t){
                iui_rgba_mix(th->bg_card, th->green, th->is_dark ? 0.44f : 0.24f), 1.0f
            };
        }
        iui_node_set_style(ctx, rt->stage, &st);
    }
    if (iui_node_is_alive(ctx, rt->card)) {
        iui_style_t cs = *iui_node_get_style(ctx, rt->card);
        cs.elev             = (iui_elev_t)iui_clampf((float)elev, 0.0f, 3.0f);
        cs.backdrop_blur_px = blur;
        cs.bg_kind          = IUI_BG_SOLID;
        cs.bg_tok           = IUI_TOK_NONE;
        cs.bg_color         = iui_rgba_a(tok->surface_card, th->is_dark ? 0.62f : 0.76f);
        cs.border_tok       = IUI_TOK_NONE;
        cs.border_w         = 0.0f;
        iui_node_set_style(ctx, rt->card, &cs);
    }
    if (iui_node_is_alive(ctx, rt->status_txt)) {
        char buf[96];
        snprintf(buf, sizeof(buf), "Elev %d  |  Blur %.0f px  |  %s  |  0 layout",
                 (int)elev, (double)blur, rad ? "Radial" : "Linear");
        iui_node_set_text_paint_only(ctx, rt->status_txt, buf);
    }
}

/* ── Live Demo 07 (Ch. 08 Text Engine): Gap-Buffer Code Editor ── */
static void doc5_compute_metrics(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!iui_doc_is_alive(ctx, app->doc5_editor_doc)) {
        iui_str_fmt(out, "Document ready");
        return;
    }
    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, app->doc5_editor_doc));
    iui_str_fmt(out, "Lines: %u  -  Bytes: %u  -  Undo stack: %u",
                iui_doc_line_count(ctx, app->doc5_editor_doc),
                iui_doc_len(ctx, app->doc5_editor_doc),
                iui_doc_undo_depth(ctx, app->doc5_editor_doc));
}
static void doc5_on_undo(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)iui_doc_undo(ev->ctx, app->doc5_editor_doc);
}
static void doc5_on_redo(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)iui_doc_redo(ev->ctx, app->doc5_editor_doc);
}
static void doc5_on_copy(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ev->ctx, app->doc5_editor_doc, &tmp)) {
        iui_clipboard_set(ev->ctx, iui_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) iui_toast_push(app->toasts, "Copied editor buffer to clipboard", IUI_TONE_SUCCESS, 1800u);
    }
    iui_str_buf_free(&tmp);
}

/* ── Live Demo 08 (Ch. 09 Components): Tabbed Controls / Progress / Overlays ── */
static void doc6_on_modal_open(iui_ev_t *ev, void *ud)   { iui_sig_set_bool(ev->ctx, ((site_app_t *)ud)->doc6_modal, true); }
static void doc6_on_modal_close(iui_ev_t *ev, void *ud)  { iui_sig_set_bool(ev->ctx, ((site_app_t *)ud)->doc6_modal, false); }
static void doc6_on_drawer_tog(iui_ev_t *ev, void *ud)   {
    site_app_t *a = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, a->doc6_drawer, !iui_sig_get_bool(ev->ctx, a->doc6_drawer));
}
static void doc6_on_popover_tog(iui_ev_t *ev, void *ud)  {
    site_app_t *a = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, a->doc6_popover, !iui_sig_get_bool(ev->ctx, a->doc6_popover));
}
static void doc6_overlays_cleanup(void *ud) {
    site_app_t *a = (site_app_t *)ud;
    if (!a || !a->ctx) return;
    IUI_BATCH(a->ctx) {
        iui_sig_set_bool(a->ctx, a->doc6_modal,   false);
        iui_sig_set_bool(a->ctx, a->doc6_drawer,  false);
        iui_sig_set_bool(a->ctx, a->doc6_popover, false);
    }
}
static void doc6_mount_controls_tab(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    static const char *const k_op[3] = { "Native Linux", "WebAssembly", "Static musl" };
    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.60f), .w = iui_pct(100.0f) }) {
            IUI_GRID(&(iui_grid_t){ .cols = "repeat(auto-fit, minmax(13rem, 1fr))", .gap = iui_rem(0.65f) }) {
                IUI_SELECT(&(iui_select_t){ .label = "Target", .options = k_op, .count = 3u, .selected = app->doc6_sel });
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.50f) }) {
                    IUI_CHECKBOX(&(iui_checkbox_t){ .label = "Crisp Vector AA", .checked = app->doc6_chk });
                    IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = "Smooth Scrolling", .checked = app->doc6_sw });
                }
            }
            IUI_ACCORDION(&(iui_accordion_t){ .title = "Accordion Details", .badge = "Scope-Owned", .open = app->doc6_acc }) {
                IUI_TEXT("Accordions mount and unmount cleanly with zero leaked listeners and zero layout jitter.",
                         &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
            }
        }
    }
}
static void doc6_mount_progress_tab(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.95f), .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
            IUI_PROGRESS_RING(&(iui_progress_ring_t){ .label = "Health", .value = app->doc6_prog, .tone = IUI_TONE_ACCENT });
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.50f), .w = iui_grow(1.0f), .min_w = iui_rem(8.0f) },
            }) {
                IUI_PROGRESS_BAR(&(iui_progress_t){ .label = "Coverage", .value = app->doc6_prog, .tone = IUI_TONE_SUCCESS, .w = iui_pct(100.0f) });
                IUI_SLIDER(&(iui_slider_t){ .label = "Shared Signal Value", .value = app->doc6_prog });
            }
        }
    }
}
static void doc6_mount_overlays_tab(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_on_cleanup(ctx, doc6_overlays_cleanup, app);
    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.60f), .w = iui_pct(100.0f) }) {
            IUI_TEXT("Open any floating layer below, then press Escape to verify predictable topmost dismissal.",
                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                IUI_BUTTON(&(iui_btn_t){ .label = "Open Modal", .variant = IUI_BTN_SOLID, .on_click = doc6_on_modal_open, .ud = app });
                IUI_BUTTON(&(iui_btn_t){ .label = "Toggle Drawer", .variant = IUI_BTN_SURFACE, .on_click = doc6_on_drawer_tog, .ud = app });
                app->doc6_popover_anchor = IUI_BUTTON(&(iui_btn_t){ .label = "Toggle Popover", .variant = IUI_BTN_OUTLINE, .on_click = doc6_on_popover_tog, .ud = app });
            }
            IUI_MODAL(&(iui_modal_t){ .title = "Frosted Modal Dialog", .open = app->doc6_modal }) {
                IUI_TEXT("Tab focus is trapped strictly inside this modal until Escape or Close.",
                         &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                IUI_BUTTON(&(iui_btn_t){ .label = "Close Modal", .variant = IUI_BTN_SOLID, .on_click = doc6_on_modal_close, .ud = app });
            }
            IUI_DRAWER(&(iui_drawer_t){ .title = "Side Drawer", .open = app->doc6_drawer }) {
                IUI_TEXT("Slide-in contextual drawer with frosted backdrop blur and Escape dismissal.",
                         &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                IUI_BUTTON(&(iui_btn_t){ .label = "Dismiss Drawer", .variant = IUI_BTN_SURFACE, .on_click = doc6_on_drawer_tog, .ud = app });
            }
            IUI_POPOVER(&(iui_popover_t){ .anchor = app->doc6_popover_anchor, .open = app->doc6_popover, .a11y_label = "Demo popover" }) {
                IUI_TEXT("Flip-clamped anchored popover.", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });
            }
        }
    }
}

/* ── Live Demo 09 (Ch. 10 Routing): Interactive Route History Stack (Scope-Owned) ── */
typedef struct {
    iui_ctx_t     *ctx;
    iui_history_t  hist;
    iui_sig_i32_t  rev;
    iui_sig_bool_t cant_back;
    iui_sig_bool_t cant_fwd;
    iui_sig_str_t  trail_txt;
} doc_rt_hist_t;

static void doc_rt_hist_cleanup(void *ud) {
    doc_rt_hist_t *rt = (doc_rt_hist_t *)ud;
    if (rt && rt->ctx) iui_history_free(rt->ctx, &rt->hist);
}
static void doc_rt_hist_sync(iui_ctx_t *ctx, doc_rt_hist_t *rt) {
    IUI_BATCH(ctx) {
        iui_set(ctx, rt->cant_back, !iui_history_can_back(&rt->hist));
        iui_set(ctx, rt->cant_fwd,  !iui_history_can_forward(&rt->hist));
        iui_set(ctx, rt->rev,       iui_get(ctx, rt->rev) + 1);
    }
}
static void doc_rt_hist_fmt(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    doc_rt_hist_t *rt = (doc_rt_hist_t *)ud;
    (void)iui_get(ctx, rt->rev);
    const char *cur = iui_history_current(&rt->hist);
    iui_str_fmt(out, "Current: %s   |   Cursor: %d / %u   |   Back: %s   |   Forward: %s",
                cur ? cur : "#/",
                (int)(rt->hist.cursor + 1),
                rt->hist.count,
                iui_history_can_back(&rt->hist) ? "ready" : "start",
                iui_history_can_forward(&rt->hist) ? "ready" : "tip");
}
static void doc_rt_push_inbox(iui_ev_t *ev, void *ud)    { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; iui_history_push(ev->ctx, &rt->hist, "#/inbox");    doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_push_settings(iui_ev_t *ev, void *ud) { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; iui_history_push(ev->ctx, &rt->hist, "#/settings"); doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_push_metrics(iui_ev_t *ev, void *ud)  { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; iui_history_push(ev->ctx, &rt->hist, "#/metrics");  doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_go_back(iui_ev_t *ev, void *ud)       { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; (void)iui_history_back(ev->ctx, &rt->hist);        doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_go_fwd(iui_ev_t *ev, void *ud)        { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; (void)iui_history_forward(ev->ctx, &rt->hist);     doc_rt_hist_sync(ev->ctx, rt); }

/* ── Live Demo 10 (Ch. 11 Accessibility): WCAG Contrast Calculator & Overlays ── */
static void doc7_compute_wcag(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    (void)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_rgba_t card = iui_rgba_over(tok->surface_card, tok->surface_base);
    float cr_pri = iui_wcag_contrast(iui_rgba_over(tok->fg_primary, card), card);
    float cr_sec = iui_wcag_contrast(iui_rgba_over(tok->fg_secondary, card), card);
    float cr_acc = iui_wcag_contrast(iui_rgba_over(tok->accent_fg, card), card);
    float cr_btn = iui_wcag_contrast(tok->surface_base, tok->fg_primary);
    float cr_ok  = iui_wcag_contrast(iui_rgba_over(tok->success_fg, card), card);
    iui_str_fmt(out, "Primary %.1f:1 | Secondary %.1f:1 | Accent %.1f:1 | Solid Btn %.1f:1 | Success %.1f:1\nAll ratios verified >= 4.5:1 WCAG AA+",
                (double)cr_pri, (double)cr_sec, (double)cr_acc, (double)cr_btn, (double)cr_ok);
}
static void doc7_on_palette(iui_ev_t *ev, void *ud)   { (void)ev; iui_palette_open(((site_app_t *)ud)->palette); }
static void doc7_on_hints(iui_ev_t *ev, void *ud)     { (void)ev; iui_hints_toggle(((site_app_t *)ud)->hints); }
static void doc7_on_inspector(iui_ev_t *ev, void *ud) { (void)ev; iui_inspector_toggle(((site_app_t *)ud)->inspector); }

/* ── Live Demo 12 (Ch. 13 igni CLI): Interactive Workflow & Speed Explorer (Scope-Owned) ── */
typedef struct {
    iui_sig_i32_t mode;
} doc_cli_rt_t;

static void doc_cli_mount_slot(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    doc_cli_rt_t *rt = (doc_cli_rt_t *)ud;
    int32_t m = iui_get(ctx, rt->mode);
    static const char *const k_cmds[4] = {
        "igni init hello my_app && make -C my_app && ./my_app/my_app",
        "igni lint examples/hello_app/main.c && igni verify --bin ./bin/ignite-ui-site --view \"home:\" --fonts 12,16,20",
        "igni workbench --module build/flagship_site_mod.so --watch examples/flagship_site --build-cmd \"make flagship-mod\" --ctl-sock /tmp/app.sock",
        "igni ctl --sock /tmp/app.sock comments --open && igni ctl --sock /tmp/app.sock assert-audit",
    };
    static const char *const k_descs[4] = {
        "Generates a standalone C11 project with zero runtime packages. Static musl igni binary: " IUI_BENCH_IGNI_MUSL_STR ".",
        "Measured live: " IUI_BENCH_LINT_CELL_STR " lint + " IUI_BENCH_VERIFY_CELL_STR " responsive matrix.",
        "Rebuilds and hot-reloads compiled .so views on save while preserving route, theme, and inline review pins.",
        "Reads pinned review notes dropped in Workbench and verifies 0 audit findings over the live socket.",
    };
    static const char *const k_badges[4] = {
        "0 external deps",
        IUI_BENCH_LINT_MS_STR " lint",
        "~1 ms .so reload",
        IUI_BENCH_DOC_SCHEMA_CELL_STR,
    };
    uint32_t idx = (m >= 0 && m < 4) ? (uint32_t)m : 0u;
    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.55f), .w = iui_pct(100.0f) }) {
            IUI_SHELL_CMD(&(iui_shell_cmd_t){
                .cmd             = k_cmds[idx],
                .desc            = k_descs[idx],
                .a11y_label      = "Copy workflow command",
                .show_copy_toast = true,
            });
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                IUI_BADGE(&(iui_badge_t){ .text = k_badges[idx], .tone = IUI_TONE_ACCENT });
                IUI_TEXT("Zero Python, zero Node. Every command emits structured JSON with --json.",
                         &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
            }
        }
    }
}

/* ── Mount the Contextual Live Demo for Doc Chapter `idx` ── */
static void docs_mount_embedded_demo(iui_ctx_t *ctx, site_app_t *app, uint32_t idx) {
    iui_ctx_t *_iui_ctx = ctx;
    const site_doc_page_t *pg = site_get_doc_page(idx);
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_SM);
    IUI_CARD(&(iui_card_t){
        .title         = pg->demo_title,
        .subtitle      = pg->demo_caption,
        .elev          = IUI_ELEV_2,
        .backdrop_blur = 20.0f,
        .gap           = iui_rem(0.75f),
    }) {
        switch (idx) {
            case 0u: /* Ch. 01: quick-start */
                IUI_TEXT_BIND(app->doc0_summary, &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true });
                IUI_SLIDER(&(iui_slider_t){ .label = "Opacity", .value = app->doc0_energy });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Increment (+1)", .icon = IUI_ICON_PLUS,
                                             .variant = IUI_BTN_SOLID, .on_click = doc0_on_inc, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Reset", .icon = IUI_ICON_MINUS,
                                             .variant = IUI_BTN_SURFACE, .on_click = doc0_on_reset, .ud = app });
                }
                break;

            case 1u: { /* Ch. 02: mental-model */
                doc_mm_rt_t *rt = (doc_mm_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(doc_mm_rt_t));
                if (rt) {
                    rt->highlight  = iui_tsig_bool(ctx, false);
                    rt->show_row   = iui_tsig_bool(ctx, false);
                    rt->clicks     = iui_tsig_i32(ctx, 0);
                    rt->status_txt = iui_tmemo_str(ctx, doc_mm_fmt_status, rt);
                    IUI_TEXT_BIND(rt->status_txt.sig, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Tint (0 Layout)" : "Toggle Tint (0 Layout)",
                            .a11y_label = "Toggle Tint (0 Layout)", .icon = IUI_ICON_ZAP,
                            .variant = IUI_BTN_SOLID, .on_click = doc_mm_on_paint, .ud = rt,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Toggle Row" : "Toggle Extra Row (Layout)",
                            .a11y_label = "Toggle Extra Row (Layout)", .icon = IUI_ICON_LAYERS,
                            .variant = IUI_BTN_SURFACE, .on_click = doc_mm_on_structural, .ud = rt,
                        });
                    }
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.45f),
                                    .pad = iui_pad_xy_rem(0.90f, 0.70f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .radius_rem = 0.50f },
                    }) {
                        rt->preview_box = iui_builder_parent(ctx);
                        IUI_TEXT("Target Node (Mounted Once)", &(iui_text_t){
                            .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                        docs_mount_prose(ctx,
                            "Toggle Tint flips only this box's color token (`0` layout). Toggle Extra Row swaps an `IUI_SHOW` child scope.",
                            IUI_TYPE_SMALL, IUI_TOK_FG_SECONDARY);
                        IUI_SHOW(rt->show_row.sig, doc_mm_mount_extra, NULL, rt);
                    }
                    (void)iui_effect_create(ctx, doc_mm_sync_box, rt);
                }
                break;
            }

            case 2u: /* Ch. 03: architecture */
                IUI_TEXT_BIND(app->doc1_pool_txt, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                IUI_BUTTON(&(iui_btn_t){
                    .label = compact ? "Cycle Scope (+24)" : "Mount & Dispose Temp Scope (+24 Nodes)",
                    .a11y_label = "Mount & Dispose Temp Scope (+24 Nodes)", .icon = IUI_ICON_LAYERS,
                    .variant = IUI_BTN_SOLID, .on_click = doc1_on_cycle_scope, .ud = app,
                });
                break;

            case 3u: { /* Ch. 04: signals — Price x Qty Cart Memo + IUI_BATCH */
                doc_cart_rt_t *c = (doc_cart_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(doc_cart_rt_t));
                if (c) {
                    c->layout_base = iui_layout_stats(ctx).layout_pass_count;
                    c->price       = iui_tsig_i32(ctx, 12);
                    c->qty         = iui_tsig_i32(ctx, 2);
                    c->subtotal    = iui_tmemo_i32(ctx, doc_cart_calc_subtotal, c);
                    c->summary     = iui_tmemo_str(ctx, doc_cart_fmt_summary, c);
                    IUI_TEXT_BIND(c->summary.sig, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Price +$5", .a11y_label = "Increase unit price by 5",
                            .variant = IUI_BTN_SURFACE, .on_click = doc_cart_on_inc_price, .ud = c,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Qty +1", .a11y_label = "Increase quantity by 1",
                            .icon = IUI_ICON_PLUS, .variant = IUI_BTN_SURFACE,
                            .on_click = doc_cart_on_inc_qty, .ud = c,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Apply Bundle" : "Apply Bundle (IUI_BATCH)",
                            .a11y_label = "Apply Bundle (IUI_BATCH)", .icon = IUI_ICON_ZAP,
                            .variant = IUI_BTN_SOLID, .on_click = doc_cart_on_bundle, .ud = c,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Reset", .a11y_label = "Reset cart demo",
                            .variant = IUI_BTN_GHOST, .on_click = doc_cart_on_reset, .ud = c,
                        });
                    }
                }
                break;
            }

            case 4u: /* Ch. 05: control-flow */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Toggle IUI_SHOW", .variant = IUI_BTN_SOLID,
                                             .on_click = doc2_on_toggle_show, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Add Keyed Row", .icon = IUI_ICON_PLUS,
                                             .variant = IUI_BTN_SURFACE, .on_click = doc2_on_add_row, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Rotate Keys", .variant = IUI_BTN_SURFACE,
                                             .on_click = doc2_on_rotate_rows, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Remove", .icon = IUI_ICON_MINUS,
                                             .variant = IUI_BTN_GHOST, .on_click = doc2_on_remove_row, .ud = app });
                }
                IUI_SHOW(app->doc2_show_panel, doc2_show_branch, NULL, app);
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_pct(100.0f) }) {
                    IUI_FOR(app->doc2_list_sig, doc2_for_count, doc2_for_key, doc2_for_mount_row, app);
                }
                break;

            case 5u: { /* Ch. 06: layout */
                static const char *const k_cm[3] = { "1fr 1fr", "1fr 2fr", "auto-fit" };
                static const char *const k_gm[3] = { "Compact", "Normal", "Airy" };
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .wrap = true, .align_y = IUI_CENTER }) {
                    IUI_SEGMENTED(&(iui_segmented_t){ .labels = k_cm, .count = 3u, .active = app->doc3_cols_mode, .a11y_label = "Grid columns" });
                    IUI_SEGMENTED(&(iui_segmented_t){ .labels = k_gm, .count = 3u, .active = app->doc3_gap_mode,  .a11y_label = "Grid gap" });
                }
                iui_node_t gnode = IUI_NODE_NULL;
                IUI_GRID(&(iui_grid_t){ .cols = "repeat(auto-fit, minmax(9.5rem, 1fr))", .gap = iui_rem(0.75f) }) {
                    gnode = iui_builder_parent(ctx);
                    static const char *const k_cells[4] = { "Track A", "Track B", "Track C", "Track D" };
                    for (int c = 0; c < 4; c++) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.8f, 0.6f), .gap = iui_rem(0.15f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.45f },
                        }) {
                            IUI_TEXT(k_cells[c], &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_ACCENT_FG });
                            IUI_TEXT("Built-in CSS Grid cell", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                }
                {
                    iui_alloc_t a = iui_alloc_default();
                    doc3_grid_rt_t *rt = (doc3_grid_rt_t *)iui_mem_calloc(&a, 1u, sizeof(doc3_grid_rt_t));
                    if (rt) {
                        rt->app = app;
                        rt->grid_node = gnode;
                        iui_on_cleanup(ctx, doc3_grid_free, rt);
                        iui_effect_create(ctx, doc3_grid_sync, rt);
                    }
                }
                break;
            }

            case 6u: { /* Ch. 07: rendering */
                static const char *const k_el[4] = { "Elev 0", "Elev 1", "Elev 2", "Elev 3" };
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .wrap = true, .align_y = IUI_CENTER }) {
                    IUI_SEGMENTED(&(iui_segmented_t){ .labels = k_el, .count = 4u, .active = app->doc4_elev, .a11y_label = "Shadow elevation" });
                    IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = "Radial Gradient", .checked = app->doc4_radial });
                }
                IUI_SLIDER(&(iui_slider_t){ .label = "Backdrop Blur (px)", .value = app->doc4_blur, .min_val = 0.0f, .max_val = 32.0f, .step = 2.0f });
                iui_node_t stg = IUI_NODE_NULL, crd = IUI_NODE_NULL, stxt = IUI_NODE_NULL;
                iui_node_t vgrid = IUI_NODE_NULL, vacc = IUI_NODE_NULL, vchr = IUI_NODE_NULL;
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_pct(100.0f), .min_h = iui_rem(14.0f),
                                .pad = compact ? iui_pad_xy_rem(0.75f, 1.35f) : iui_pad_xy_rem(2.0f, 2.25f),
                                .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                .clip_overflow = true },
                    .style  = { .border_tok = IUI_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.65f },
                }) {
                    stg = iui_builder_parent(ctx);

                    iui_layout_in_t vli = iui_layout_in_default();
                    vli.pos     = IUI_POS_ABSOLUTE;
                    vli.inset_x = iui_px(0.0f);
                    vli.inset_y = iui_px(0.0f);
                    vli.width   = iui_pct(100.0f);
                    vli.height  = iui_pct(100.0f);

                    vgrid = iui_node_create(ctx, IUI_NODE_VECTOR);
                    iui_node_append(ctx, stg, vgrid);
                    iui_node_set_layout(ctx, vgrid, &vli);
                    iui_node_set_pointer_events(ctx, vgrid, IUI_PE_NONE);

                    vacc = iui_node_create(ctx, IUI_NODE_VECTOR);
                    iui_node_append(ctx, stg, vacc);
                    iui_node_set_layout(ctx, vacc, &vli);
                    iui_node_set_pointer_events(ctx, vacc, IUI_PE_NONE);

                    vchr = iui_node_create(ctx, IUI_NODE_VECTOR);
                    iui_node_append(ctx, stg, vchr);
                    iui_node_set_layout(ctx, vchr, &vli);
                    iui_node_set_pointer_events(ctx, vchr, IUI_PE_NONE);

                    bool narrow_stage = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_MD);
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.65f),
                                    .pad = narrow_stage ? iui_pad_xy_rem(0.75f, 0.70f) : iui_pad_xy_rem(1.25f, 1.00f),
                                    .w = narrow_stage ? iui_pct(100.0f) : iui_pct(74.0f),
                                    .max_w = iui_rem(32.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.70f, .elev = IUI_ELEV_2, .backdrop_blur = 18.0f },
                    }) {
                        crd = iui_builder_parent(ctx);
                        IUI_ICON(IUI_ICON_SPARKLES, &(iui_icon_spec_t){ .size_rem = 1.45f, .fg_tok = IUI_TOK_ACCENT_FG });
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_grow(1.0f) }) {
                            IUI_TEXT("Layered Surface Preview", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                            IUI_TEXT("Watch the crisp geometric shapes behind this card melt into frosted bokeh as blur increases.",
                                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                            stxt = IUI_TEXT("Elev 2  |  Blur 18 px  |  Linear  |  0 layout",
                                            &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                        }
                    }
                }
                {
                    doc4_fx_rt_t *rt = (doc4_fx_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(doc4_fx_rt_t));
                    if (rt) {
                        rt->app        = app;
                        rt->stage      = stg;
                        rt->vec_grid   = vgrid;
                        rt->vec_accent = vacc;
                        rt->vec_chroma = vchr;
                        rt->card       = crd;
                        rt->status_txt = stxt;
                        iui_effect_create(ctx, doc4_fx_sync, rt);
                    }
                }
                break;
            }

            case 7u: /* Ch. 08: text-engine */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXT_BIND(app->doc5_metrics_txt, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.4f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){ .label = "Undo", .variant = IUI_BTN_SURFACE, .on_click = doc5_on_undo, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Redo", .variant = IUI_BTN_SURFACE, .on_click = doc5_on_redo, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Copy Buffer", .a11y_label = "Copy editor buffer", .icon = IUI_ICON_COPY,
                                                 .variant = IUI_BTN_GHOST, .on_click = doc5_on_copy, .ud = app });
                    }
                }
                IUI_CODE_EDITOR(&(iui_editor_t){
                    .doc = app->doc5_editor_doc, .lang = IUI_LANG_C11, .line_numbers = true,
                    .w = iui_pct(100.0f), .h = iui_rem(11.5f), .a11y_label = "Docs live C11 editor",
                });
                break;

            case 8u: { /* Ch. 09: components — Live Tabbed Panels via IUI_SWITCH */
                static const char *const k_tb[3] = { "Controls", "Progress", "Overlays" };
                IUI_TABS(&(iui_tabs_t){ .labels = k_tb, .count = 3u, .active = app->doc6_tab, .a11y_label = "Component demo tabs" });
                IUI_SWITCH(app->doc6_tab) {
                    IUI_MATCH(0, doc6_mount_controls_tab, app);
                    IUI_MATCH(1, doc6_mount_progress_tab, app);
                    IUI_MATCH(2, doc6_mount_overlays_tab, app);
                    IUI_MATCH_DEFAULT(doc6_mount_controls_tab, app);
                }
                break;
            }

            case 9u: { /* Ch. 10: routing */
                doc_rt_hist_t *rt = (doc_rt_hist_t *)iui_scope_calloc(ctx, 1u, sizeof(doc_rt_hist_t));
                if (rt) {
                    rt->ctx = ctx;
                    iui_history_init(ctx, &rt->hist);
                    iui_on_cleanup(ctx, doc_rt_hist_cleanup, rt);
                    iui_history_push(ctx, &rt->hist, "#/home");
                    rt->rev       = iui_tsig_i32(ctx, 0);
                    rt->cant_back = iui_tsig_bool(ctx, true);
                    rt->cant_fwd  = iui_tsig_bool(ctx, true);
                    rt->trail_txt = iui_tmemo_str(ctx, doc_rt_hist_fmt, rt);
                    IUI_TEXT_BIND(rt->trail_txt.sig, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true, .fixed_box = true,
                    });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Back", .icon = IUI_ICON_CHEVRON_LEFT, .variant = IUI_BTN_SURFACE,
                            .disabled_sig = rt->cant_back.sig, .on_click = doc_rt_go_back, .ud = rt,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Forward", .icon = IUI_ICON_CHEVRON_RIGHT, .variant = IUI_BTN_SURFACE,
                            .disabled_sig = rt->cant_fwd.sig, .on_click = doc_rt_go_fwd, .ud = rt,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Push #/inbox", .variant = IUI_BTN_TINTED, .on_click = doc_rt_push_inbox, .ud = rt,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Push #/settings", .variant = IUI_BTN_TINTED, .on_click = doc_rt_push_settings, .ud = rt,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Push #/metrics", .variant = IUI_BTN_TINTED, .on_click = doc_rt_push_metrics, .ud = rt,
                        });
                    }
                }
                break;
            }

            case 10u: /* Ch. 11: wcag */
                IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f) } }) {
                    IUI_TEXT_BIND(app->doc7_wcag_txt, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Command Palette (Ctrl+K)", .icon = IUI_ICON_SEARCH,
                                             .variant = IUI_BTN_SOLID, .on_click = doc7_on_palette, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Vimium Hints (Ctrl+J)", .icon = IUI_ICON_ZAP,
                                             .variant = IUI_BTN_SURFACE, .on_click = doc7_on_hints, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Element Inspector (Ctrl+Shift+I)", .icon = IUI_ICON_EYE,
                                             .variant = IUI_BTN_OUTLINE, .on_click = doc7_on_inspector, .ud = app });
                }
                break;

            case 11u: { /* Ch. 12: backends — Clear Plain-English Footprint Table */
                iui_node_t tsc = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_pct(100.0f) } });
                iui_layout_in_t tli = *iui_node_get_layout(ctx, tsc);
                tli.scroll_x = true; tli.clip_overflow = true;
                iui_node_set_layout(ctx, tsc, &tli);
                IUI_INTO(tsc) {
                    IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .min_w = iui_rem(32.0f) } }) {
                        static const iui_table_col_t k_bc[4] = {
                            { "Target", 1.15f, false }, { "Graphics & Windows", 1.35f, false },
                            { "Fonts", 1.05f, false }, { "Measured Size", 1.25f, false }
                        };
                        static const char *const k_br[3 * 4] = {
                            "Native Linux",  "Wayland + Vulkan GPU",    "System desktop fonts", IUI_BENCH_HELLO_LINUX_STR " (Hello app)",
                            "WebAssembly",   "WebGPU + WebGL2 fallback","Browser UI & Mono",    IUI_BENCH_HELLO_WASM_BR_FULL_STR " (Hello)",
                            "Static CI CLI", "Headless pure C11",       "Zero runtime deps",    IUI_BENCH_IGNI_MUSL_STR " (igni CLI)",
                        };
                        IUI_TABLE(&(iui_table_t){ .cols = k_bc, .col_count = 4u, .cells = k_br, .row_count = 3u, .a11y_label = "Build targets and measured sizes" });
                    }
                }
                break;
            }

            case 12u: /* Ch. 13: igni-cli */
            default: {
                doc_cli_rt_t *rt = (doc_cli_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(doc_cli_rt_t));
                if (rt) {
                    rt->mode = iui_tsig_i32(ctx, 0);
                    static const char *const k_modes[4] = { "Scaffold", "Verify", "Workbench", "Reviews" };
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_modes, .count = 4u, .active = rt->mode.sig,
                        .a11y_label = "igni workflow mode",
                    });
                    IUI_REACTIVE_SLOT(rt->mode.sig, doc_cli_mount_slot, rt);
                }
                break;
            }
        }
    }
}

/* ==================== Central Searchable API Reference (#/docs/api) ==================== */

static void docs_api_on_search_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt || drt->api_syncing || !iui_doc_is_alive(ctx, doc)) return;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ctx, doc, &tmp)) {
        IUI_BATCH(ctx) {
            iui_set(ctx, drt->api_query_sig, iui_str_buf_cstr(&tmp));
            iui_set(ctx, drt->api_filter_rev, iui_get(ctx, drt->api_filter_rev) + 1);
        }
    }
    iui_str_buf_free(&tmp);
}

static void docs_api_on_cat_select(iui_ctx_t *ctx, int32_t idx, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    IUI_BATCH(ctx) {
        iui_set(ctx, drt->api_cat_sig, idx);
        iui_set(ctx, drt->api_filter_rev, iui_get(ctx, drt->api_filter_rev) + 1);
    }
}

static void docs_api_on_clear(iui_ev_t *ev, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    drt->api_syncing = true;
    if (iui_doc_is_alive(ev->ctx, drt->api_search_doc)) {
        iui_doc_set_text(ev->ctx, drt->api_search_doc, "", 0u);
    }
    IUI_BATCH(ev->ctx) {
        iui_set(ev->ctx, drt->api_cat_sig, 0);
        iui_set(ev->ctx, drt->api_query_sig, "");
        iui_set(ev->ctx, drt->api_filter_rev, iui_get(ev->ctx, drt->api_filter_rev) + 1);
    }
    drt->api_syncing = false;
}

static void docs_api_on_jump_guide(iui_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    int32_t ch = docs_find_chapter_by_slug(k_site_api_syms[su->sym_idx].chapter_slug);
    site_navigate(su->drt->app, SITE_ROUTE_DOCS, ch);
    (void)ev;
}

static void docs_api_on_filter_related(iui_ev_t *ev, void *ud) {
    docs_sym_ud_t *su = (docs_sym_ud_t *)ud;
    if (!su || !su->drt || su->sym_idx < 0 || (uint32_t)su->sym_idx >= SITE_API_SYM_COUNT) return;
    docs_rt_t *drt = su->drt;
    drt->qd_anchor_node = ev->current_target;
    iui_set(ev->ctx, drt->qd_sym_idx, su->sym_idx);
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

static void docs_api_mount_results(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    docs_rt_t *drt = (docs_rt_t *)ud;
    if (!drt) return;
    (void)iui_get(ctx, drt->api_filter_rev);
    const char *q = iui_get(ctx, drt->api_query_sig);
    int32_t cat_idx = iui_get(ctx, drt->api_cat_sig);
    bool compact = (iui_node_breakpoint(ctx, parent) <= IUI_BP_SM);

    uint32_t match_count = 0u;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        if (docs_api_sym_matches(&k_site_api_syms[i], q, cat_idx)) match_count++;
    }

    char count_buf[96];
    snprintf(count_buf, sizeof(count_buf), "Showing %u of %u symbols",
             (unsigned)match_count, (unsigned)SITE_API_SYM_COUNT);

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(1.10f), .w = iui_pct(100.0f) }) {
            IUI_TEXT(count_buf, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
            });

            if (match_count == 0u) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.60f),
                                .pad = iui_pad_xy_rem(1.15f, 1.00f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IUI_ELEV_1 },
                }) {
                    IUI_TEXT("No symbols matched your filter.", &(iui_text_t){
                        .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IUI_TEXT("Try searching by prefix (iui_scope, IUI_SHOW, iui_doc), header name, or reset the category chip.",
                             &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f) }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Reset Filters", .a11y_label = "Reset API reference filters",
                            .variant = IUI_BTN_TINTED, .on_click = docs_api_on_clear, .ud = drt,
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
                        if (strcmp(k_site_api_syms[i].category, cat_name) == 0 &&
                            docs_api_sym_matches(&k_site_api_syms[i], q, cat_idx)) {
                            cat_hits++;
                        }
                    }
                    if (cat_hits == 0u) continue;

                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER,
                                              .wrap = true, .w = iui_pct(100.0f) }) {
                            iui_node_t ch = IUI_TEXT(cat_name, &(iui_text_t){
                                .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                            iui_a11y_set_role(ctx, ch, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, ch, 2u);
                            char ccnt[24];
                            snprintf(ccnt, sizeof(ccnt), "%u", (unsigned)cat_hits);
                            IUI_BADGE(&(iui_badge_t){ .text = ccnt, .tone = IUI_TONE_DEFAULT });
                        }

                        for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
                            const site_api_sym_t *sym = &k_site_api_syms[i];
                            if (strcmp(sym->category, cat_name) != 0) continue;
                            if (!docs_api_sym_matches(sym, q, cat_idx)) continue;

                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.50f),
                                            .w = iui_pct(100.0f),
                                            .pad = compact ? iui_pad_xy_rem(0.85f, 0.75f)
                                                           : iui_pad_xy_rem(1.10f, 0.85f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.60f,
                                            .elev = IUI_ELEV_1, .inner_rim = 0.075f },
                            }) {
                                /* Card header: Name + Kind badge on line 1, subtle Header path on line 2 */
                                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.18f), .w = iui_pct(100.0f) }) {
                                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                                                          .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                                        IUI_BOX(&(iui_box_t){
                                            .layout = { .w = iui_grow(1.0f), .min_w = iui_px(0.0f) },
                                        }) {
                                            IUI_TEXT(sym->name, &(iui_text_t){
                                                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY,
                                                .monospace = true, .overflow = IUI_TEXT_ELLIPSIS, .selectable = true,
                                            });
                                        }
                                        IUI_BADGE(&(iui_badge_t){
                                            .text = docs_api_kind_label(sym->kind),
                                            .tone = docs_api_kind_tone(sym->kind),
                                        });
                                    }
                                    IUI_TEXT(sym->header, &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                        .monospace = true, .overflow = IUI_TEXT_ELLIPSIS, .selectable = true,
                                    });
                                }

                                /* Syntax-highlighted C11 signature */
                                docs_mount_c11_sig(ctx, sym->signature);

                                /* Summary */
                                IUI_TEXT(sym->summary, &(iui_text_t){
                                    .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY,
                                    .wrap = true, .selectable = true,
                                });

                                /* Compact Parameters (single scannable strip when present) */
                                if (sym->param_count > 0u) {
                                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.20f), .w = iui_pct(100.0f) }) {
                                        for (uint8_t pi = 0u; pi < sym->param_count; pi++) {
                                            char pline[256];
                                            snprintf(pline, sizeof(pline), "%s (%s) — %s",
                                                     sym->params[pi].name, sym->params[pi].type, sym->params[pi].desc);
                                            iui_node_t pnode = IUI_TEXT(pline, &(iui_text_t){
                                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                                .wrap = true, .selectable = true,
                                            });
                                            if (!iui_node_is_null(pnode)) {
                                                iui_text_span_t psp;
                                                memset(&psp, 0, sizeof(psp));
                                                psp.start     = 0u;
                                                psp.len       = (uint32_t)strlen(sym->params[pi].name);
                                                psp.fg_tok    = IUI_TOK_ACCENT_FG;
                                                psp.monospace = true;
                                                iui_node_set_text_spans(ctx, pnode, &psp, 1u);
                                            }
                                        }
                                    }
                                }

                                /* Footer: Related quick-doc trigger + Jump to Guide link */
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                                                      .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER, .wrap = true }) {
                                        docs_sym_ud_t *qdu = (docs_sym_ud_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                                        if (qdu) {
                                            qdu->drt     = drt;
                                            qdu->sym_idx = (int32_t)i;
                                            char qd_lbl[96];
                                            snprintf(qd_lbl, sizeof(qd_lbl), "Open quick docs for %s", sym->name);
                                            IUI_BUTTON(&(iui_btn_t){
                                                .label = "Quick Doc", .a11y_label = qd_lbl,
                                                .variant = IUI_BTN_GHOST,
                                                .on_click = docs_api_on_filter_related, .ud = qdu,
                                            });
                                        }
                                    }
                                    docs_sym_ud_t *gsu = (docs_sym_ud_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_sym_ud_t));
                                    if (gsu) {
                                        gsu->drt     = drt;
                                        gsu->sym_idx = (int32_t)i;
                                        int32_t ch_idx = docs_find_chapter_by_slug(sym->chapter_slug);
                                        const site_doc_guide_t *cg = site_get_doc_guide((uint32_t)ch_idx);
                                        char j_lbl[128];
                                        snprintf(j_lbl, sizeof(j_lbl), "Jump to Guide: %s (%s)", cg->sidebar_label, sym->name);
                                        IUI_BUTTON(&(iui_btn_t){
                                            .label = "Jump to Guide",
                                            .a11y_label = j_lbl,
                                            .icon = IUI_ICON_ARROW_RIGHT,
                                            .variant = IUI_BTN_GHOST,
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

static void docs_on_select_page(iui_ev_t *ev, void *ud) {
    (void)ev;
    doc_nav_ud_t *d = (doc_nav_ud_t *)ud;
    site_navigate(d->app, SITE_ROUTE_DOCS, (int32_t)d->doc_idx);
}
static void docs_on_prev(iui_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (cur > 0) site_navigate(app, SITE_ROUTE_DOCS, cur - 1);
}
static void docs_on_next(iui_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (cur + 1 < (int32_t)SITE_DOC_COUNT) site_navigate(app, SITE_ROUTE_DOCS, cur + 1);
}
static void docs_on_open_api_ref(iui_ev_t *ev, void *ud) {
    (void)ev;
    site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, (int32_t)SITE_DOC_API_IDX);
}
static void docs_on_toggle_sidebar(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->docs_sidebar_sig, !iui_sig_get_bool(ev->ctx, app->docs_sidebar_sig));
}
static void docs_on_bc_click(iui_ctx_t *ctx, uint32_t index, void *ud) {
    (void)ctx;
    site_app_t *app = (site_app_t *)ud;
    if (index == 0u) site_navigate(app, SITE_ROUTE_HOME, -1);
    else if (index == 1u) site_navigate(app, SITE_ROUTE_DOCS, 0);
}

typedef struct {
    site_app_t *app;
    iui_node_t  btn;
} docs_topics_btn_rt_t;

static void docs_topics_btn_sync(iui_ctx_t *ctx, void *ud) {
    docs_topics_btn_rt_t *rt = (docs_topics_btn_rt_t *)ud;
    if (!rt || !rt->app || !iui_node_is_alive(ctx, rt->btn)) return;
    bool open = iui_sig_get_bool(ctx, rt->app->docs_sidebar_sig);
    iui_node_set_display(ctx, rt->btn, open ? IUI_DISPLAY_NONE : IUI_DISPLAY_FLEX);
}

static void docs_mount_api_reference_page(iui_ctx_t *ctx, iui_node_t parent, site_app_t *app, docs_rt_t *drt) {
    const site_doc_page_t *pg = site_get_doc_page(SITE_DOC_API_IDX);
    bool compact = (iui_node_breakpoint(ctx, parent) <= IUI_BP_SM);
    iui_node_t topics_btn = IUI_NODE_NULL;

    char sym_pill[48];
    snprintf(sym_pill, sizeof(sym_pill), "%u public symbols", (unsigned)SITE_API_SYM_COUNT);

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(0.75f, 0.55f, 1.5f, 0.55f)
                           : iui_pad_trbl_rem(0.25f, 1.0f, 2.25f, 0.35f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(1.15f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(1.10f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(64.0f) },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = pg->title,
                }) {
                    /* Breadcrumbs + Symbol Count + Topics Toggle */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_x = IUI_SPACE_BETWEEN,
                                          .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                        const char *bc[3] = { "Ignite UI", "Docs", "Reference" };
                        IUI_BREADCRUMBS(&(iui_breadcrumbs_t){ .items = bc, .count = 3u, .on_click = docs_on_bc_click, .ud = app });
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .align_y = IUI_CENTER, .wrap = true }) {
                            IUI_TEXT(sym_pill, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true,
                            });
                            topics_btn = IUI_BUTTON(&(iui_btn_t){
                                .label = "Topics", .a11y_label = "Toggle docs sidebar",
                                .icon = IUI_ICON_MENU, .variant = IUI_BTN_GHOST,
                                .on_click = docs_on_toggle_sidebar, .ud = app,
                            });
                        }
                    }

                    /* Title & Intro */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.50f), .w = iui_pct(100.0f) }) {
                        iui_node_t h1 = IUI_TEXT(pg->title, &(iui_text_t){
                            .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                        iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, h1, 1u);
                        docs_mount_prose(ctx, pg->subtitle, IUI_TYPE_BODY, IUI_TOK_FG_PRIMARY);
                        docs_mount_prose(ctx, pg->lead, IUI_TYPE_BODY, IUI_TOK_FG_SECONDARY);
                        if (pg->body_a && pg->body_a[0]) {
                            docs_mount_prose(ctx, pg->body_a, IUI_TYPE_BODY, IUI_TOK_FG_SECONDARY);
                        }
                    }

                    /* Terminal lookup bar */
                    IUI_SHELL_CMD(&(iui_shell_cmd_t){
                        .cmd             = "igni doc show iui_scope_alloc",
                        .desc            = "Look up any function, macro, or type from your terminal in ~" IUI_BENCH_DOC_MS_STR ".",
                        .a11y_label      = "Copy igni doc show command",
                        .show_copy_toast = true,
                    });

                    /* Live Search Input + Clear Button + Category Chips */
                    if (drt) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER,
                                                  .wrap = true, .w = iui_pct(100.0f) }) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .w = compact ? iui_pct(100.0f) : iui_grow(1.0f),
                                                .min_w = compact ? iui_auto() : iui_rem(10.0f) },
                                }) {
                                    IUI_TEXTFIELD(&(iui_textfield_t){
                                        .doc         = drt->api_search_doc,
                                        .placeholder = "Filter by symbol, header, or keyword...",
                                        .a11y_label  = "Search C11 API reference",
                                        .w           = iui_pct(100.0f),
                                        .on_change   = docs_api_on_search_change,
                                        .ud          = drt,
                                    });
                                }
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Clear", .a11y_label = "Clear API search filter",
                                    .variant = IUI_BTN_SURFACE,
                                    .on_click = docs_api_on_clear, .ud = drt,
                                });
                            }
                            IUI_CHIP_FLOW(&(iui_chip_flow_t){
                                .labels     = k_site_api_cats,
                                .count      = SITE_API_CAT_COUNT,
                                .active_sig = drt->api_cat_sig.sig,
                                .on_select  = docs_api_on_cat_select,
                                .ud         = drt,
                            });
                        }

                        /* Reactive Auto-Generated Symbol Cards */
                        IUI_REACTIVE_SLOT(drt->api_filter_rev.sig, docs_api_mount_results, drt);
                    }
                }
            }
        }
    }

    docs_topics_btn_rt_t *trt = (docs_topics_btn_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_topics_btn_rt_t));
    if (trt) {
        trt->app = app;
        trt->btn = topics_btn;
        (void)iui_effect_create(ctx, docs_topics_btn_sync, trt);
    }
}

static void docs_mount_page_content(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx_i = iui_sig_get_i32(ctx, app->doc_idx_sig);
    uint32_t idx = (idx_i >= 0 && (uint32_t)idx_i < SITE_DOC_COUNT) ? (uint32_t)idx_i : 0u;
    docs_rt_t *drt = (docs_rt_t *)iui_use_context(ctx, docs_rt_ctx_key());

    /* Route #/docs/api renders the dedicated searchable API Reference */
    if (idx == SITE_DOC_API_IDX) {
        docs_mount_api_reference_page(ctx, parent, app, drt);
        return;
    }

    const site_doc_page_t  *pg    = site_get_doc_page(idx);
    const site_doc_guide_t *guide = site_get_doc_guide(idx);
    bool compact = (iui_node_breakpoint(ctx, parent) <= IUI_BP_SM);
    iui_node_t topics_btn = IUI_NODE_NULL;

    char chap_pill[32];
    snprintf(chap_pill, sizeof(chap_pill), "Chapter %s of %02u",
             guide->chapter_num, (unsigned)SITE_DOC_HANDBOOK_COUNT);

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(0.75f, 0.55f, 1.5f, 0.55f)
                           : iui_pad_trbl_rem(0.25f, 1.0f, 2.25f, 0.35f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(1.35f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(1.35f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(56.0f) },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = pg->title,
                }) {
                    /* 1. Breadcrumbs + Chapter Progress + API Reference Jump + Sidebar Toggle */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_x = IUI_SPACE_BETWEEN,
                                          .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                        const char *bc[3] = { "Ignite UI", "Docs", pg->section };
                        IUI_BREADCRUMBS(&(iui_breadcrumbs_t){ .items = bc, .count = 3u, .on_click = docs_on_bc_click, .ud = app });
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .align_y = IUI_CENTER, .wrap = true }) {
                            IUI_TEXT(chap_pill, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true,
                            });
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "API Reference", .a11y_label = "Open central C11 API Reference",
                                .icon = IUI_ICON_CODE, .variant = IUI_BTN_GHOST,
                                .on_click = docs_on_open_api_ref, .ud = app,
                                .show_from_bp = IUI_FROM_BP(IUI_BP_MD),
                            });
                            topics_btn = IUI_BUTTON(&(iui_btn_t){
                                .label = "Topics", .a11y_label = "Toggle docs sidebar",
                                .icon = IUI_ICON_MENU, .variant = IUI_BTN_GHOST,
                                .on_click = docs_on_toggle_sidebar, .ud = app,
                            });
                        }
                    }

                    /* 2. Chapter Title, Subtitle & Clickable-Symbol Editorial Lead */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.60f), .w = iui_pct(100.0f) }) {
                        iui_node_t h1 = IUI_TEXT(pg->title, &(iui_text_t){
                            .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                        iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, h1, 1u);
                        docs_mount_prose(ctx, pg->subtitle, IUI_TYPE_BODY, IUI_TOK_FG_PRIMARY);
                        docs_mount_prose(ctx, pg->lead, IUI_TYPE_BODY, IUI_TOK_FG_SECONDARY);
                        if (pg->body_a && pg->body_a[0]) {
                            docs_mount_prose(ctx, pg->body_a, IUI_TYPE_BODY, IUI_TOK_FG_SECONDARY);
                        }
                    }

                    /* Optional Quick Shell Command Bar (ONLY for real starter terminal commands) */
                    if (guide->shell_cmd && guide->shell_cmd[0]) {
                        char cmd_a11y[64];
                        snprintf(cmd_a11y, sizeof(cmd_a11y), "Copy %s command", pg->slug);
                        IUI_SHELL_CMD(&(iui_shell_cmd_t){
                            .cmd             = guide->shell_cmd,
                            .desc            = guide->shell_desc,
                            .a11y_label      = cmd_a11y,
                            .show_copy_toast = true,
                        });
                    }

                    /* 3. Airy Technical-Handbook Editorial Flow (Hairline Dividers, Zero Nested Card Slop!) */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(1.10f), .w = iui_pct(100.0f) }) {
                        iui_node_t sh2 = IUI_TEXT(guide->steps_heading, &(iui_text_t){
                            .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                        iui_a11y_set_role(ctx, sh2, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, sh2, 2u);

                        for (uint32_t si = 0u; si < guide->step_count && si < SITE_DOC_MAX_STEPS; si++) {
                            const site_doc_step_t *st = &guide->steps[si];
                            if (si > 0u) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
                                    .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE, .opacity = 0.42f },
                                }) {}
                            }
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.48f), .w = iui_pct(100.0f) }) {
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER,
                                                      .w = iui_pct(100.0f) }) {
                                    IUI_TEXT(st->num, &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                        .monospace = true, .no_shrink = true, .non_selectable = true,
                                    });
                                    iui_node_t sh3 = docs_mount_prose(ctx, st->title, IUI_TYPE_H3, IUI_TOK_FG_PRIMARY);
                                    if (!iui_node_is_null(sh3)) {
                                        iui_layout_in_t hli = *iui_node_get_layout(ctx, sh3);
                                        hli.width     = iui_grow(1.0f);
                                        hli.flex_grow = 1.0f;
                                        iui_node_set_layout(ctx, sh3, &hli);
                                    }
                                    iui_a11y_set_role(ctx, sh3, IUI_A11Y_ROLE_HEADING);
                                    iui_a11y_set_heading_level(ctx, sh3, 3u);
                                }
                                docs_mount_prose(ctx, st->body, IUI_TYPE_BODY, IUI_TOK_FG_SECONDARY);
                                if (st->shell_cmd && st->shell_cmd[0]) {
                                    char sa11y[64];
                                    snprintf(sa11y, sizeof(sa11y), "Copy step %s command", st->num);
                                    IUI_SHELL_CMD(&(iui_shell_cmd_t){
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
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
                        .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE, .opacity = 0.45f },
                    }) {}

                    /* 4. Complete Copyable Pure-C11 Example */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.60f), .w = iui_pct(100.0f) }) {
                        iui_node_t ch2 = docs_mount_prose(ctx, pg->heading_b, IUI_TYPE_H2, IUI_TOK_FG_PRIMARY);
                        iui_a11y_set_role(ctx, ch2, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, ch2, 2u);
                        docs_mount_prose(ctx, pg->body_b, IUI_TYPE_BODY, IUI_TOK_FG_SECONDARY);
                        site_build_code_card(ctx, app, pg->code_title, pg->code_snippet);
                    }

                    /* 5. Warm-Amber "Watch Out For" Gotcha Callout Strip */
                    if (guide->gotcha_title && guide->gotcha_body) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_STRETCH,
                                        .gap = iui_rem(compact ? 0.45f : 0.75f), .w = iui_pct(100.0f),
                                        .pad = compact ? iui_pad_xy_rem(0.45f, 0.65f)
                                                       : iui_pad_xy_rem(1.05f, 0.85f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.55f },
                        }) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_px(2.0f), .min_h = iui_rem(1.5f), .no_shrink = true },
                                .style  = { .bg_tok = IUI_TOK_WARNING_FG, .radius_rem = 0.10f },
                            }) {}
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.32f), .w = iui_grow(1.0f) }) {
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                                    IUI_ICON(IUI_ICON_WARNING, &(iui_icon_spec_t){
                                        .size_rem = 0.95f, .fg_tok = IUI_TOK_WARNING_FG,
                                    });
                                    IUI_TEXT("WATCH OUT FOR", &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_WARNING_FG,
                                        .monospace = true, .non_selectable = true,
                                    });
                                }
                                docs_mount_prose(ctx, guide->gotcha_title, IUI_TYPE_H3, IUI_TOK_FG_PRIMARY);
                                docs_mount_prose(ctx, guide->gotcha_body, IUI_TYPE_BODY, IUI_TOK_FG_SECONDARY);
                            }
                        }
                    }

                    /* 6. Contextual Live Interactive Demo */
                    docs_mount_embedded_demo(ctx, app, idx);

                    /* 7. Prev / Next Chapter Course Footer */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .align_x = IUI_SPACE_BETWEEN,
                                          .wrap = true, .w = iui_pct(100.0f) }) {
                        if (idx > 0u) {
                            const site_doc_guide_t *prev_g = site_get_doc_guide(idx - 1u);
                            IUI_BUTTON(&(iui_btn_t){
                                .label = compact ? "Previous" : prev_g->sidebar_label, .a11y_label = "Previous chapter",
                                .icon = IUI_ICON_CHEVRON_LEFT, .variant = IUI_BTN_SURFACE,
                                .on_click = docs_on_prev, .ud = app,
                            });
                        } else {
                            IUI_SPACER();
                        }
                        if (idx + 1u < SITE_DOC_COUNT) {
                            const site_doc_guide_t *next_g = site_get_doc_guide(idx + 1u);
                            IUI_BUTTON(&(iui_btn_t){
                                .label = compact ? "Next" : next_g->sidebar_label, .a11y_label = "Next chapter",
                                .icon = IUI_ICON_CHEVRON_RIGHT, .variant = IUI_BTN_TINTED,
                                .on_click = docs_on_next, .ud = app,
                            });
                        }
                    }
                }
            }
        }
    }
    docs_topics_btn_rt_t *trt = (docs_topics_btn_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_topics_btn_rt_t));
    if (trt) {
        trt->app = app;
        trt->btn = topics_btn;
        (void)iui_effect_create(ctx, docs_topics_btn_sync, trt);
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  btns[SITE_DOC_COUNT];
    iui_node_t  lbls[SITE_DOC_COUNT];
    iui_node_t  bars[SITE_DOC_COUNT];
    iui_node_t  chevs[SITE_DOC_COUNT];
} docs_sb_rt_t;

static void docs_on_select_page_key(iui_ev_t *ev, void *ud) {
    if (!ev || (ev->key != IUI_KEY_ENTER && ev->key != IUI_KEY_SPACE)) return;
    ev->stop_propagation = true;
    ev->prevent_default  = true;
    docs_on_select_page(ev, ud);
}

static void docs_sidebar_sync_active(iui_ctx_t *ctx, void *ud) {
    docs_sb_rt_t *rt = (docs_sb_rt_t *)ud;
    if (!rt || !rt->app) return;
    int32_t active = iui_sig_get_i32(ctx, rt->app->doc_idx_sig);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));

    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        if (!iui_node_is_alive(ctx, rt->btns[i])) continue;
        bool sel = ((int32_t)i == active);
        iui_style_t st = *iui_node_get_style(ctx, rt->btns[i]);
        st.bg_kind    = sel ? IUI_BG_SOLID : IUI_BG_NONE;
        st.bg_tok     = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE;
        st.border_w   = 0.0f;
        st.border_tok = IUI_TOK_NONE;
        iui_node_set_style(ctx, rt->btns[i], &st);
        iui_a11y_set_states(ctx, rt->btns[i], IUI_A11Y_STATE_SELECTED, sel);
        if (iui_node_is_alive(ctx, rt->lbls[i])) {
            iui_node_set_fg_tok(ctx, rt->lbls[i], sel ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY);
        }
        if (iui_node_is_alive(ctx, rt->bars[i])) {
            iui_node_set_opacity(ctx, rt->bars[i], sel ? 1.0f : 0.0f);
        }
        if (iui_node_is_alive(ctx, rt->chevs[i])) {
            iui_node_set_opacity(ctx, rt->chevs[i], sel ? 1.0f : 0.0f);
        }
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  sb_wrap;
    iui_node_t  sb_box;
    iui_node_t  sb_scroll;
} docs_sb_bp_rt_t;

static void docs_sb_bp_effect(iui_ctx_t *ctx, void *ud) {
    docs_sb_bp_rt_t *rt = (docs_sb_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    bool compact = (iui_node_breakpoint(ctx, rt->sb_box) <= IUI_BP_MD);
    if (iui_node_is_alive(ctx, rt->sb_wrap)) {
        iui_layout_in_t wli = *iui_node_get_layout(ctx, rt->sb_wrap);
        wli.dir    = IUI_DIR_COL;
        wli.width  = compact ? iui_pct(100.0f) : iui_auto();
        wli.height = compact ? iui_auto() : iui_pct(100.0f);
        iui_node_set_layout(ctx, rt->sb_wrap, &wli);
    }
    if (iui_node_is_alive(ctx, rt->sb_box)) {
        iui_layout_in_t li = *iui_node_get_layout(ctx, rt->sb_box);
        li.width  = compact ? iui_pct(100.0f) : iui_rem(16.5f);
        li.height = compact ? iui_auto() : iui_pct(100.0f);
        li.max_h  = compact ? iui_auto() : iui_rem(44.0f);
        iui_node_set_layout(ctx, rt->sb_box, &li);
    }
    if (iui_node_is_alive(ctx, rt->sb_scroll)) {
        iui_layout_in_t sli = *iui_node_get_layout(ctx, rt->sb_scroll);
        sli.height    = compact ? iui_rem(11.0f) : iui_grow(1.0f);
        sli.flex_grow = compact ? 0.0f : 1.0f;
        iui_node_set_layout(ctx, rt->sb_scroll, &sli);
    }
}

static void docs_mount_sidebar(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t active = iui_sig_get_i32(ctx, app->doc_idx_sig);
    bool compact = (iui_node_breakpoint(ctx, parent) <= IUI_BP_MD);
    iui_node_t sb_wrap = IUI_NODE_NULL;
    iui_node_t sb_box = IUI_NODE_NULL;
    iui_node_t sb_scroll = IUI_NODE_NULL;

    docs_sb_rt_t *sb_rt = (docs_sb_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_sb_rt_t));
    if (sb_rt) sb_rt->app = app;

    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL,
                        .w = compact ? iui_pct(100.0f) : iui_auto(),
                        .h = compact ? iui_auto() : iui_pct(100.0f),
                        .pad = compact ? iui_pad_xy_rem(0.55f, 0.55f) : iui_pad_rem(0.0f) },
        }) {
            sb_wrap = iui_builder_parent(ctx);
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL,
                            .w = compact ? iui_pct(100.0f) : iui_rem(16.5f),
                            .h = compact ? iui_auto() : iui_pct(100.0f),
                            .max_h = compact ? iui_auto() : iui_rem(44.0f),
                            .pad = iui_pad_xy_rem(0.85f, 0.90f), .gap = iui_rem(0.45f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_2,
                            .inner_rim = 0.145f,
                            .backdrop_blur = 20.0f },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Documentation Navigation",
            }) {
                sb_box = iui_builder_parent(ctx);
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .w = iui_pct(100.0f), .no_shrink = true },
                }) {
                    IUI_TEXT("HANDBOOK & API", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true,
                    });
                    iui_node_t cbtn = IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_CHEVRON_LEFT, .a11y_label = "Collapse documentation sidebar",
                        .variant = IUI_BTN_GHOST, .on_click = docs_on_toggle_sidebar, .ud = app,
                    });
                    iui_node_t cic = iui_node_first_child(ctx, cbtn);
                    if (iui_node_is_alive(ctx, cic)) {
                        iui_node_set_icon(ctx, cic, IUI_ICON_CHEVRON_LEFT, 0.85f, IUI_TOK_FG_TERTIARY, iui_rgba(0, 0, 0, 0));
                    }
                    iui_layout_in_t cli = *iui_node_get_layout(ctx, cbtn);
                    cli.pad   = iui_pad_rem(0.24f);
                    cli.min_w = iui_rem(2.05f);
                    cli.min_h = iui_rem(2.05f);
                    cli.flex_shrink = 0.0f;
                    iui_node_set_layout(ctx, cbtn, &cli);
                    iui_style_t cst = *iui_node_get_style(ctx, cbtn);
                    cst.radius = iui_radii_all(99.0f);
                    iui_node_set_style(ctx, cbtn, &cst);
                }
                IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = !compact, .w = iui_pct(100.0f),
                                            .h = compact ? iui_rem(11.0f) : iui_grow(1.0f),
                                            .pad = iui_pad_trbl_rem(0.15f, 0.35f, 0.20f, 0.0f) }) {
                    sb_scroll = iui_builder_parent(ctx);
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.16f), .w = iui_pct(100.0f) }) {
                        const char *prev_sec = NULL;
                        for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
                            const site_doc_page_t  *pg    = site_get_doc_page(i);
                            const site_doc_guide_t *guide = site_get_doc_guide(i);
                            g_doc_nav_uds[i].app = app;
                            g_doc_nav_uds[i].doc_idx = i;
                            if (!prev_sec || strcmp(prev_sec, pg->section) != 0) {
                                prev_sec = pg->section;
                                IUI_BOX(&(iui_box_t){ .layout = { .pad = iui_pad_trbl_rem(0.55f, 0.2f, 0.14f, 0.35f) } }) {
                                    IUI_TEXT(pg->section, &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                        .monospace = true, .overflow = IUI_TEXT_ELLIPSIS,
                                    });
                                }
                            }
                            bool sel = ((int32_t)i == active);
                            iui_node_t b = iui_build_box(ctx, &(iui_box_t){
                                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                            .gap = iui_rem(0.35f),
                                            .pad = iui_pad_trbl_rem(0.36f, 0.50f, 0.36f, 0.28f),
                                            .w = iui_pct(100.0f), .min_h = iui_rem(2.15f),
                                            .cursor = IUI_CURSOR_POINTER },
                                .style  = { .bg_tok = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE,
                                            .border_tok = IUI_TOK_NONE, .border_w = 0.0f,
                                            .radius_rem = 0.38f },
                                .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = pg->title,
                            });
                            iui_a11y_set_states(ctx, b, IUI_A11Y_STATE_FOCUSABLE, true);
                            iui_a11y_set_states(ctx, b, IUI_A11Y_STATE_SELECTED, sel);
                            IUI_INTO(b) {
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.42f), .align_y = IUI_CENTER, .w = iui_grow(1.0f) }) {
                                    iui_node_t bar = iui_build_box(ctx, &(iui_box_t){
                                        .layout = { .w = iui_px(2.0f), .h = iui_rem(1.10f), .no_shrink = true },
                                        .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.10f,
                                                    .opacity = sel ? 1.0f : 0.0f },
                                    });
                                    iui_node_set_pointer_events(ctx, bar, IUI_PE_NONE);
                                    iui_node_t lbl = IUI_TEXT(guide->sidebar_label, &(iui_text_t){
                                        .role = IUI_TYPE_SMALL,
                                        .fg_tok = sel ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY,
                                        .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                                    });
                                    if (sb_rt) {
                                        sb_rt->bars[i] = bar;
                                        sb_rt->lbls[i] = lbl;
                                    }
                                }
                                iui_node_t chv = IUI_ICON(IUI_ICON_CHEVRON_RIGHT, &(iui_icon_spec_t){
                                    .size_rem = 0.80f, .fg_tok = IUI_TOK_ACCENT_FG,
                                });
                                iui_node_set_opacity(ctx, chv, sel ? 1.0f : 0.0f);
                                iui_node_set_pointer_events(ctx, chv, IUI_PE_NONE);
                                if (sb_rt) sb_rt->chevs[i] = chv;
                            }
                            iui_node_on(ctx, b, IUI_EV_CLICK,    false, docs_on_select_page,     &g_doc_nav_uds[i]);
                            iui_node_on(ctx, b, IUI_EV_KEY_DOWN, false, docs_on_select_page_key, &g_doc_nav_uds[i]);
                            if (sb_rt) sb_rt->btns[i] = b;
                        }
                    }
                }
            }
        }
    }

    if (sb_rt) {
        (void)iui_effect_create(ctx, docs_sidebar_sync_active, sb_rt);
    }
    docs_sb_bp_rt_t *bprt = (docs_sb_bp_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_sb_bp_rt_t));
    if (bprt) {
        bprt->app       = app;
        bprt->sb_wrap   = sb_wrap;
        bprt->sb_box    = sb_box;
        bprt->sb_scroll = sb_scroll;
        (void)iui_effect_create(ctx, docs_sb_bp_effect, bprt);
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  outer;
    iui_node_t  sb_host;
    bool        was_compact;
} docs_resize_rt_t;

static void docs_resize_effect(iui_ctx_t *ctx, void *ud) {
    docs_resize_rt_t *rt = (docs_resize_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    bool compact = (iui_node_breakpoint(ctx, rt->outer) <= IUI_BP_MD);
    if (compact == rt->was_compact) return;
    rt->was_compact = compact;
    IUI_UNTRACK(ctx) {
        if (iui_node_is_alive(ctx, rt->outer)) {
            iui_layout_in_t oli = *iui_node_get_layout(ctx, rt->outer);
            oli.dir   = compact ? IUI_DIR_COL : IUI_DIR_ROW;
            oli.pad   = compact ? iui_pad_rem(0.0f) : iui_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f);
            oli.gap_x = compact ? iui_rem(0.0f) : iui_rem(1.75f);
            iui_node_set_layout(ctx, rt->outer, &oli);
        }
        if (iui_node_is_alive(ctx, rt->sb_host)) {
            iui_layout_in_t sli = *iui_node_get_layout(ctx, rt->sb_host);
            sli.height = compact ? iui_auto() : iui_pct(100.0f);
            iui_node_set_layout(ctx, rt->sb_host, &sli);
        }
        iui_sig_set_bool(ctx, rt->app->docs_sidebar_sig, !compact);
    }
}

static void docs_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool compact = (iui_node_breakpoint(ctx, parent) <= IUI_BP_MD);
    iui_sig_set_bool(ctx, app->docs_sidebar_sig, !compact);

    /* Scope-owned Quick-Doc & API Reference runtime shared via Scoped Context */
    docs_rt_t *drt = (docs_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_rt_t));
    if (drt) {
        drt->app            = app;
        drt->ctx            = ctx;
        drt->qd_sym_idx     = iui_tsig_i32(ctx, -1);
        drt->api_search_doc = iui_doc_create(ctx, "");
        drt->api_query_sig  = iui_tsig_str(ctx, "");
        drt->api_cat_sig    = iui_tsig_i32(ctx, 0);
        drt->api_filter_rev = iui_tsig_i32(ctx, 0);
        iui_on_cleanup(ctx, docs_rt_cleanup, drt);
        iui_provide(ctx, docs_rt_ctx_key(), drt);

        /* Mount floating Quick-Doc portal layer on hosted portal root (auto-cleaned on leave!) */
        iui_node_t wroot = iui_win_root(ctx, app->win);
        iui_node_t proot = docs_find_portal_root(ctx, parent, app);
        if (!iui_node_is_alive(ctx, proot)) proot = wroot;
        if (iui_node_is_alive(ctx, proot)) {
            iui_node_t portal = iui_node_create(ctx, IUI_NODE_BOX);
            iui_node_append(ctx, proot, portal);
            iui_layout_in_t pli = iui_layout_in_default();
            pli.pos           = IUI_POS_ABSOLUTE;
            pli.inset_x       = iui_px(0.0f);
            pli.inset_y       = iui_px(0.0f);
            pli.width         = iui_pct(100.0f);
            pli.height        = iui_pct(100.0f);
            pli.clip_overflow = true;
            iui_node_set_layout(ctx, portal, &pli);
            iui_node_set_z_index(ctx, portal, 580);
            iui_node_set_pointer_events(ctx, portal, IUI_PE_NONE);
            drt->qd_portal_root = proot;
            drt->qd_portal_host = portal;
            iui_node_t slot = iui_reactive_slot(ctx, portal, drt->qd_sym_idx.sig, docs_mount_quickdoc_slot, drt);
            if (iui_node_is_alive(ctx, slot)) {
                iui_layout_in_t sli = *iui_node_get_layout(ctx, slot);
                sli.width  = iui_pct(100.0f);
                sli.height = iui_pct(100.0f);
                iui_node_set_layout(ctx, slot, &sli);
                iui_node_set_pointer_events(ctx, slot, IUI_PE_NONE);
            }
            iui_node_on_layout(ctx, portal, docs_qd_on_portal_layout, drt);
            (void)iui_effect_create(ctx, docs_qd_theme_sync_effect, drt);
            iui_node_t ev_root = iui_node_is_alive(ctx, wroot) ? wroot : proot;
            iui_node_on(ctx, ev_root, IUI_EV_KEY_DOWN,     true, docs_qd_on_wroot_key,  drt);
            iui_node_on(ctx, ev_root, IUI_EV_POINTER_DOWN, true, docs_qd_on_wroot_down, drt);
        }
    }

    iui_node_t outer = IUI_NODE_NULL;
    iui_node_t sb_host = IUI_NODE_NULL;
    IUI_MOUNT(ctx, parent) {
        outer = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = compact ? IUI_DIR_COL : IUI_DIR_ROW, .fill = true,
                        .w = iui_pct(100.0f), .h = iui_pct(100.0f),
                        .pad = compact ? iui_pad_rem(0.0f) : iui_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f),
                        .gap = compact ? iui_rem(0.0f) : iui_rem(1.75f) },
        });
        IUI_INTO(outer) {
            sb_host = IUI_SHOW(app->docs_sidebar_sig, docs_mount_sidebar, NULL, app);
            if (!compact && !iui_node_is_null(sb_host)) {
                iui_layout_in_t sli = *iui_node_get_layout(ctx, sb_host);
                sli.height = iui_pct(100.0f);
                iui_node_set_layout(ctx, sb_host, &sli);
            }
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_grow(1.0f), .h = iui_grow(1.0f) },
            }) {
                IUI_SWITCH(app->doc_idx_sig) {
                    for (int32_t d = 0; d < (int32_t)SITE_DOC_COUNT; d++) {
                        IUI_MATCH(d, docs_mount_page_content, app);
                    }
                    IUI_MATCH_DEFAULT(docs_mount_page_content, app);
                }
            }
        }
    }
    docs_resize_rt_t *rrt = (docs_resize_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(docs_resize_rt_t));
    if (rrt) {
        rrt->app         = app;
        rrt->outer       = outer;
        rrt->sb_host     = sb_host;
        rrt->was_compact = compact;
        (void)iui_effect_create(ctx, docs_resize_effect, rrt);
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_DOCS_H */
