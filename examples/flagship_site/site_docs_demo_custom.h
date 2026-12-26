#ifndef IGNI_FLAGSHIP_SITE_DOCS_DEMO_CUSTOM_H
#define IGNI_FLAGSHIP_SITE_DOCS_DEMO_CUSTOM_H

/* ── Ch. 18 (#/docs/custom-components): Live COMPONENT + Slotted CONTAINER + ig_node_* Demo ── */

typedef struct {
    const char *title;
    ig_sig_t    badge_sig;
    ig_node_t  *out_root;
} doc_cc_group_spec_t;

CONTAINER(doc_cc_build_group, doc_cc_group_spec_t, ctx, s) {
    ig_node_t slot = IG_NODE_NULL;
    BOX(
        .dir = IG_DIR_COL, .w = pct(100.0f), .gap = rem(0.55f),
        .pad = pad_xy_rem(0.85f, 0.75f), .radius_rem = 0.55f,
        .bg_tok = IG_TOK_SURFACE_BASE,
        .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f
    ) {
        if (s->out_root) *s->out_root = ig_builder_parent(ctx);
        ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .gap = rem(0.50f), .wrap = true) {
            ROW(.gap = rem(0.40f), .align_y = IG_CENTER) {
                ICON(IG_ICON_LAYERS, .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG);
                TEXT(s->title ? s->title : "Slotted Group",
                     .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
            }
            if (!ig_sig_is_null(s->badge_sig)) {
                BADGE(.label_sig = s->badge_sig, .tone = IG_TONE_ACCENT);
            }
        }
        slot = ig_build_col(ctx, &(const ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.45f) });
    }
    return slot;
}
#define DOC_CC_GROUP(...) CALL_CONTAINER(doc_cc_build_group, doc_cc_group_spec_t, __VA_ARGS__)

typedef struct {
    const char *label;
    ig_icon_t   icon;
    ig_sig_t    val_sig;
    ig_sig_t    fill_sig;
    ig_sig_t    active_sig;
} doc_cc_row_spec_t;

COMPONENT(doc_cc_build_row, doc_cc_row_spec_t, ctx, s) {
    BOX(
        .dir = IG_DIR_COL, .w = pct(100.0f), .gap = rem(0.32f),
        .pad = pad_xy_rem(0.75f, 0.55f), .radius_rem = 0.45f,
        .bg_tok = IG_TOK_SURFACE_ELEVATED,
        .active_sig = s->active_sig,
        .a11y_label = s->label ? s->label : "Telemetry channel"
    ) {
        ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .gap = rem(0.45f), .wrap = true) {
            ROW(.gap = rem(0.40f), .align_y = IG_CENTER) {
                ICON(s->icon ? s->icon : IG_ICON_CPU,
                     .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG);
                TEXT(s->label ? s->label : "Channel",
                     .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
            }
            if (!ig_sig_is_null(s->val_sig)) {
                TEXT_BIND(s->val_sig,
                          .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                          .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
            }
        }
        if (!ig_sig_is_null(s->fill_sig)) {
            PROGRESS_BAR(.value = s->fill_sig);
        }
    }
}
#define DOC_CC_ROW(...) CALL_COMPONENT(doc_cc_build_row, doc_cc_row_spec_t, __VA_ARGS__)

typedef struct {
    site_app_t   *app;
    ig_node_t     group_node;
    ig_sig_i32_t  sel_ch;
    ig_sig_i32_t  accent_idx;
    ig_sig_f32_t  load[3];
    ig_sig_str_t  val_txt[3];
    ig_sig_bool_t active[3];
    ig_sig_str_t  badge_txt;
    ig_sig_str_t  status_txt;
    uint64_t      layout_base;
} doc_cc_rt_t;

typedef struct {
    doc_cc_rt_t *rt;
    int32_t      ch;
} doc_cc_ch_ud_t;

static const char *const k_doc_cc_names[3] = {
    "Frame Solver", "Glyph Atlas", "Kawase Glass"
};

static void doc_cc_sync_strings(ig_ctx_t *ctx, doc_cc_rt_t *rt) {
    int32_t sel = ig_get(ctx, rt->sel_ch);
    if (sel < 0 || sel > 2) sel = 0;
    for (int i = 0; i < 3; i++) {
        int pct_v = (int)(ig_get(ctx, rt->load[i]) * 100.0f + 0.5f);
        ig_tsig_fmt(ctx, rt->val_txt[i], "%d%%", pct_v);
        ig_set(ctx, rt->active[i], i == sel);
    }
    ig_tsig_fmt(ctx, rt->badge_txt, "Solo: %s", k_doc_cc_names[sel]);
    uint64_t dl = ig_layout_stats(ctx).layout_pass_count - rt->layout_base;
    ig_tsig_fmt(ctx, rt->status_txt,
                "Selected: %s (%d%%)  |  Layout passes delta: %llu",
                k_doc_cc_names[sel],
                (int)(ig_get(ctx, rt->load[sel]) * 100.0f + 0.5f),
                (unsigned long long)dl);
}

static void doc_cc_sync_accent(ig_ctx_t *ctx, void *ud) {
    doc_cc_rt_t *rt = (doc_cc_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->group_node)) return;
    int32_t mode = ig_get(ctx, rt->accent_idx);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    if (mode == 0) {
        ig_node_set_accent(ctx, rt->group_node, NULL);
    } else {
        ig_rgba_t col = (mode == 1) ? tk->success_fg : ((mode == 2) ? tk->warning_fg : tk->danger_fg);
        ig_node_set_accent(ctx, rt->group_node, &col);
    }
}

static void doc_cc_on_row_click(ig_ev_t *ev, void *ud) {
    doc_cc_ch_ud_t *cu = (doc_cc_ch_ud_t *)ud;
    if (!cu || !cu->rt) return;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, cu->rt->sel_ch, cu->ch);
        doc_cc_sync_strings(ev->ctx, cu->rt);
    }
}

static void doc_cc_on_boost(ig_ctx_t *ctx, void *ud) {
    doc_cc_rt_t *rt = (doc_cc_rt_t *)ud;
    if (!rt) return;
    int32_t sel = ig_get(ctx, rt->sel_ch);
    if (sel < 0 || sel > 2) sel = 0;
    float next = ig_get(ctx, rt->load[sel]) + 0.15f;
    if (next > 1.0f) next = 0.20f;
    IG_BATCH(ctx) {
        ig_set(ctx, rt->load[sel], next);
        doc_cc_sync_strings(ctx, rt);
    }
}

static void doc_cc_on_boost_btn(ig_ev_t *ev, void *ud) {
    doc_cc_on_boost(ev->ctx, ud);
}

static void doc_cc_on_reset(ig_ctx_t *ctx, void *ud) {
    doc_cc_rt_t *rt = (doc_cc_rt_t *)ud;
    if (!rt) return;
    static const float k_defs[3] = { 0.38f, 0.64f, 0.52f };
    IG_BATCH(ctx) {
        ig_set(ctx, rt->sel_ch, 0);
        ig_set(ctx, rt->accent_idx, 0);
        for (int i = 0; i < 3; i++) ig_set(ctx, rt->load[i], k_defs[i]);
        doc_cc_sync_strings(ctx, rt);
    }
}

static void doc_cc_on_reset_btn(ig_ev_t *ev, void *ud) {
    doc_cc_on_reset(ev->ctx, ud);
}

static SITE_NOINLINE void doc_mount_demo_custom_components(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    VIEW(ctx) {
        doc_cc_rt_t *rt = (doc_cc_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_cc_rt_t));
        if (!rt) return;
        rt->app         = app;
        rt->layout_base = ig_layout_stats(ctx).layout_pass_count;
        rt->sel_ch      = ig_tsig_i32(ctx, 0);
        rt->accent_idx  = ig_tsig_i32(ctx, 0);
        rt->load[0]     = ig_tsig_f32(ctx, 0.38f);
        rt->load[1]     = ig_tsig_f32(ctx, 0.64f);
        rt->load[2]     = ig_tsig_f32(ctx, 0.52f);
        for (int i = 0; i < 3; i++) {
            rt->val_txt[i] = ig_tsig_str(ctx, "");
            rt->active[i]  = ig_tsig_bool(ctx, i == 0);
        }
        rt->badge_txt  = ig_tsig_str(ctx, "");
        rt->status_txt = ig_tsig_str(ctx, "");
        doc_cc_sync_strings(ctx, rt);

        static const char *const k_accents[4] = { "Theme", "Emerald", "Amber", "Crimson" };
        ROW(.gap = rem(0.55f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .wrap = true, .w = pct(100.0f)) {
            SEGMENTED(.labels = k_accents, .count = 4u, .active = rt->accent_idx.sig,
                      .a11y_label = "Subtree accent override");
            ROW(.gap = rem(0.45f), .wrap = true) {
                BUTTON(.label = "Step Load (+15%)", .icon = IG_ICON_ZAP,
                       .variant = IG_BTN_SOLID, .on_click = doc_cc_on_boost_btn, .ud = rt);
                BUTTON(.label = "Reset", .variant = IG_BTN_SURFACE,
                       .on_click = doc_cc_on_reset_btn, .ud = rt);
            }
        }

        static const ig_icon_t k_icons[3] = { IG_ICON_CPU, IG_ICON_SPARKLES, IG_ICON_LAYERS };
        ig_menu_item_t menu_items[2];
        memset(menu_items, 0, sizeof(menu_items));
        menu_items[0].label     = "Step Selected Channel (+15%)";
        menu_items[0].icon      = IG_ICON_ZAP;
        menu_items[0].on_select = doc_cc_on_boost;
        menu_items[0].ud        = rt;
        menu_items[1].label     = "Reset All Channels";
        menu_items[1].icon      = IG_ICON_MINUS;
        menu_items[1].on_select = doc_cc_on_reset;
        menu_items[1].ud        = rt;

        DOC_CC_GROUP(.title = "Telemetry Kit (Custom CONTAINER)",
                     .badge_sig = rt->badge_txt.sig,
                     .out_root = &rt->group_node) {
            for (int32_t i = 0; i < 3; i++) {
                doc_cc_ch_ud_t *cu = (doc_cc_ch_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_cc_ch_ud_t));
                if (cu) { cu->rt = rt; cu->ch = i; }
                ig_node_t row = DOC_CC_ROW(
                    .label      = k_doc_cc_names[i],
                    .icon       = k_icons[i],
                    .val_sig    = rt->val_txt[i].sig,
                    .fill_sig   = rt->load[i].sig,
                    .active_sig = rt->active[i].sig
                );
                ig_node_on_click(ctx, row, doc_cc_on_row_click, cu);
                ig_node_set_tooltip(ctx, row, "Click to solo channel; right-click for context actions");
                ig_node_set_menu(ctx, row, menu_items, 2u);
            }
        }

        TEXT_BIND(rt->status_txt.sig,
                  .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG,
                  .wrap = true, .fixed_box = true);
        (void)ig_effect_create(ctx, doc_cc_sync_accent, rt);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_DOCS_DEMO_CUSTOM_H */
