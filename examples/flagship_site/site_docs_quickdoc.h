#ifndef IGNI_FLAGSHIP_SITE_DOCS_QUICKDOC_H
#define IGNI_FLAGSHIP_SITE_DOCS_QUICKDOC_H
/* ==================== Section 3: 15-Chapter Reactive UI Handbook & Auto-Generated API Reference ==================== */

/* ── Scope-Owned Docs Runtime (Quick-Doc Popover + Searchable API Reference, Zero Globals) ── */
#define SITE_API_CAT_COUNT 9u

static const char *const k_site_api_cats[SITE_API_CAT_COUNT] = {
    "All", "Core & Scene", "Signals", "Layout", "Components", "Text", "Rendering", "AI & Agent", "App & Events"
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
        tnode = IG_TEXT(sig, &(ig_text_t){ /* ig-lint-ok: horizontal scroll_x signature box */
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
    if (fabsf(ig_len_val(li.width) - w_rem) > 1e-3f ||
        fabsf(ig_len_val(li.max_w) - w_rem) > 1e-3f ||
        fabsf(ig_len_val(li.max_h) - h_rem) > 1e-3f ||
        fabsf(ig_len_val(li.inset_x) - x_rem) > 1e-3f ||
        fabsf(ig_len_val(li.inset_y) - y_rem) > 1e-3f) {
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
                                    .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true,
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
#endif /* IGNI_FLAGSHIP_SITE_DOCS_QUICKDOC_H */
