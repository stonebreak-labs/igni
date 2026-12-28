#ifndef IGNI_FLAGSHIP_SITE_DOCS_SIDEBAR_H
#define IGNI_FLAGSHIP_SITE_DOCS_SIDEBAR_H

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
    ig_node_t focused = ig_focus_get(ctx);
    if (!ig_node_is_null(focused) && focused.raw != btn.raw) {
        for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
            if (rt->btns[i].raw == focused.raw) {
                ig_focus_set(ctx, btn);
                break;
            }
        }
    }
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

    MOUNT(ctx, parent) {
        COL(.w = compact ? pct(100.0f) : ig_auto(), .h = compact ? ig_auto() : pct(100.0f), .pad = compact ? pad_xy_rem(0.55f, 0.55f) : pad_rem(0.0f)) {
            sb_wrap = ig_builder_parent(ctx);
            BOX(
                .dir = IG_DIR_COL,
                            .w = compact ? pct(100.0f) : rem(16.5f),
                            .h = compact ? ig_auto() : pct(100.0f),
                            .max_h = compact ? ig_auto() : rem(44.0f),
                            .pad = pad_xy_rem(0.85f, 0.90f), .gap = rem(0.45f),
                .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_2,
                            .inner_rim = 0.145f,
                            .backdrop_blur = 20.0f,
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Documentation Navigation"
            ) {
                sb_box = ig_builder_parent(ctx);
                BOX(
                    .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .w = pct(100.0f), .no_shrink = true
                ) {
                    TEXT("HANDBOOK & API",
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .non_selectable = true
                    );
                    ig_node_t cbtn = ICON_BUTTON(
                        .icon = IG_ICON_CHEVRON_LEFT, .a11y_label = "Collapse documentation sidebar",
                        .variant = IG_BTN_GHOST, .on_click = docs_on_toggle_sidebar, .ud = app
                    );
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
                SCROLL( .scroll_y = true, .fill = !compact, .w = pct(100.0f),
                                            .h = compact ? rem(11.0f) : grow(1.0f),
                                            .pad = pad_trbl_rem(0.15f, 0.35f, 0.20f, 0.0f) ) {
                    sb_scroll = ig_builder_parent(ctx);
                    COL(.gap = rem(0.16f), .w = pct(100.0f)) {
                        const char *prev_sec = NULL;
                        for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
                            const site_doc_page_t  *pg    = site_get_doc_page(i);
                            const site_doc_guide_t *guide = site_get_doc_guide(i);
                            g_doc_nav_uds[i].app = app;
                            g_doc_nav_uds[i].doc_idx = i;
                            if (!prev_sec || strcmp(prev_sec, pg->section) != 0) {
                                prev_sec = pg->section;
                                COL(.pad = pad_trbl_rem(0.55f, 0.2f, 0.14f, 0.35f)) {
                                    TEXT(pg->section,
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true
                                    );
                                }
                            }
                            bool sel = ((int32_t)i == active);
                            ig_node_t b = ig_build_box(ctx, &(const ig_box_t){
                                .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                            .gap = ig_rem(0.35f),
                                            .pad = ig_pad_trbl_rem(0.36f, 0.50f, 0.36f, 0.28f),
                                            .w = ig_pct(100.0f), .min_h = ig_rem(2.15f),
                                            .cursor = IG_CURSOR_POINTER, .interactive = true,
                                .bg_tok = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE,
                                            .hover_bg_tok = IG_TOK_SURFACE_HOVER,
                                            .border_tok = IG_TOK_NONE, .border_w = 0.0f,
                                            .radius_rem = 0.38f,
                                .role   = IG_A11Y_ROLE_LINK, .a11y_label = pg->title,
                            });
                            {
                                char doc_href[48];
                                snprintf(doc_href, sizeof(doc_href), "#/docs/%s", k_site_doc_meta[i].slug);
                                ig_a11y_set_href(ctx, b, doc_href);
                            }
                            ig_a11y_set_states(ctx, b, IG_A11Y_STATE_FOCUSABLE, true);
                            ig_a11y_set_states(ctx, b, IG_A11Y_STATE_SELECTED, sel);
                            INTO(b) {
                                ROW(.gap = rem(0.42f), .align_y = IG_CENTER, .w = grow(1.0f)) {
                                    ig_node_t bar = ig_build_box(ctx, &(const ig_box_t){
                                        .w = ig_px(2.0f), .h = ig_rem(1.10f), .no_shrink = true,
                                        .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.10f,
                                                    .opacity = sel ? 1.0f : 0.0f,
                                    });
                                    ig_node_set_pointer_events(ctx, bar, IG_PE_NONE);
                                    ig_node_t lbl = TEXT(guide->sidebar_label,
                                        .role = IG_TYPE_SMALL,
                                        .fg_tok = sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                                        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true
                                    );
                                    if (sb_rt) {
                                        sb_rt->bars[i] = bar;
                                        sb_rt->lbls[i] = lbl;
                                    }
                                }
                                ig_node_t chv = ICON(IG_ICON_CHEVRON_RIGHT,
                                    .size_rem = 0.80f, .fg_tok = IG_TOK_ACCENT_FG
                                );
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
#if !defined(IG_WASM_CHUNK_DOCS_ADV)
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
#else
    (void)ctx; (void)app;
#endif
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
        drt->api_cat_sig      = ig_tsig_i32(ctx, 0);
        drt->api_filter_rev   = ig_tsig_i32(ctx, 0);
        drt->api_status_sig   = ig_tsig_str(ctx, "");
        drt->api_more_lbl_sig = ig_tsig_str(ctx, "");
        drt->api_has_more_sig = ig_tsig_bool(ctx, false);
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
    MOUNT(ctx, parent) {
        outer = ig_build_box(ctx, &(const ig_box_t){
            .dir = compact ? IG_DIR_COL : IG_DIR_ROW, .fill = true,
                        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .pad = compact ? ig_pad_rem(0.0f) : ig_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f),
                        .gap = compact ? ig_rem(0.0f) : ig_rem(1.75f),
        });
        INTO(outer) {
            sb_host = IG_SHOW(app->docs_sidebar_sig, docs_mount_sidebar, NULL, app);
            if (!compact && !ig_node_is_null(sb_host)) {
                ig_layout_in_t sli = *ig_node_get_layout(ctx, sb_host);
                sli.height = ig_pct(100.0f);
                ig_node_set_layout(ctx, sb_host, &sli);
            }
            COL(.fill = true, .w = grow(1.0f), .h = grow(1.0f)) {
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
#endif /* IGNI_FLAGSHIP_SITE_DOCS_SIDEBAR_H */
