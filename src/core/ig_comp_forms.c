#include "ig_w4_internal.h"

/* ==================== 1. IG_FORM_FIELD ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_node_t  wrap;
    ig_node_t  slot;
    ig_node_t  req_star;
    ig_node_t  msg_row;
    ig_node_t  err_icon;
    ig_node_t  msg_txt;
    char      *label;
    char      *helper;
    char      *static_err;
    ig_sig_t   error_sig;
    ig_sig_t   required_sig;
    bool       static_req;
    bool       layout_synced;
} w4_ff_rt_t;

static void w4_ff_free(void *ud) {
    w4_ff_rt_t *rt = (w4_ff_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->label);
    ig_mem_free(&a, rt->helper);
    ig_mem_free(&a, rt->static_err);
    ig_mem_free(&a, rt);
}

static void w4_ff_propagate_rec(ig_ctx_t *ctx, ig_node_t node, const char *label,
                                const char *desc, bool required, bool invalid) {
    if (!ig_node_is_alive(ctx, node)) return;
    ig_a11y_info_t info;
    if (ig_a11y_get_info(ctx, node, &info) && w4_is_form_control_role(info.role)) {
        if (label && label[0]) {
            ig_a11y_set_label(ctx, node, label);
        }
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_REQUIRED, required);
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_INVALID, invalid);
        if (desc && desc[0]) {
            ig_a11y_set_description(ctx, node, desc);
        } else {
            ig_a11y_set_description(ctx, node, NULL);
        }
        /* Subtle invalid border highlight on recessed form inputs (paint-only!) */
        if (info.role == IG_A11Y_ROLE_TEXTBOX ||
            info.role == IG_A11Y_ROLE_COMBOBOX) {
            uint32_t nidx = 0u;
            if (ig_node_resolve(ctx, node, &nidx)) {
                uint8_t want_bt = (uint8_t)(invalid ? IG_TOK_DANGER_FG : IG_TOK_BORDER_SUBTLE);
                float want_bw   = invalid ? 1.5f : 1.0f;
                if (ctx->nodes.style_hot[nidx].border_tok != want_bt ||
                    fabsf(ctx->nodes.style_hot[nidx].border_w - want_bw) > 0.01f) {
                    ctx->nodes.style_hot[nidx].border_tok = want_bt;
                    ctx->nodes.style_hot[nidx].border_w   = want_bw;
                    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
                }
            }
        }
        return;
    }
    for (ig_node_t c = ig_node_first_child(ctx, node);
         !ig_node_is_null(c);
         c = ig_node_next_sibling(ctx, c)) {
        w4_ff_propagate_rec(ctx, c, label, desc, required, invalid);
    }
}

static void w4_ff_sync(ig_ctx_t *ctx, void *ud) {
    w4_ff_rt_t *rt = (w4_ff_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->slot)) return;

    bool req = rt->static_req;
    if (!ig_sig_is_null(rt->required_sig)) {
        req = ig_sig_get_bool(ctx, rt->required_sig);
    }
    const char *err = rt->static_err;
    if (!ig_sig_is_null(rt->error_sig)) {
        const char *se = ig_sig_get_str(ctx, rt->error_sig);
        if (se && se[0]) err = se;
        else err = NULL;
    }
    bool invalid = (err && err[0] != '\0');
    const char *desc = invalid ? err : (rt->helper && rt->helper[0] ? rt->helper : NULL);

    if (ig_node_is_alive(ctx, rt->req_star)) {
        ig_node_set_display(ctx, rt->req_star, req ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, rt->msg_row) && ig_node_is_alive(ctx, rt->msg_txt)) {
        if (desc && desc[0]) {
            ig_node_set_display(ctx, rt->msg_row, IG_DISPLAY_FLEX);
            if (ig_node_is_alive(ctx, rt->err_icon)) {
                ig_node_set_display(ctx, rt->err_icon, invalid ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            }
            ig_node_set_text_style(ctx, rt->msg_txt, IG_TYPE_SMALL,
                                   invalid ? IG_TOK_DANGER_FG : IG_TOK_FG_SECONDARY,
                                   ig_rgba(0, 0, 0, 0), true);
            ig_node_set_text(ctx, rt->msg_txt, desc);
            ig_a11y_set_role(ctx, rt->msg_row, invalid ? IG_A11Y_ROLE_ALERT : IG_A11Y_ROLE_NONE);
            ig_a11y_set_label(ctx, rt->msg_row, invalid ? desc : NULL);
            ig_a11y_set_value_str(ctx, rt->msg_row, invalid ? "assertive" : NULL);
            ig_a11y_set_role(ctx, rt->msg_txt, invalid ? IG_A11Y_ROLE_ALERT : IG_A11Y_ROLE_TEXT);
        } else {
            ig_node_set_display(ctx, rt->msg_row, IG_DISPLAY_NONE);
        }
    }
    w4_ff_propagate_rec(ctx, rt->slot, rt->label, desc, req, invalid);
}

static void w4_ff_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    w4_ff_rt_t *rt = (w4_ff_rt_t *)ud;
    if (!rt || rt->layout_synced) return;
    rt->layout_synced = true;
    w4_ff_sync(ctx, rt);
}

static void w4_ff_lbl_click(ig_ev_t *ev, void *ud) {
    w4_ff_rt_t *rt = (w4_ff_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->slot)) return;
    ig_node_t first = ig_focus_first_in(ev->ctx, rt->slot);
    if (!ig_node_is_null(first)) ig_focus_set(ev->ctx, first);
}

static ig_node_t w4_form_field_mount(ig_ctx_t *ctx, const ig_form_field_t *spec, bool push_slot) {
    const char *lbl = (spec && spec->label && spec->label[0]) ? spec->label : NULL;
    const char *albl = (spec && spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label : (lbl ? lbl : "Form field");

    ig_node_t wrap = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_COL,
            .gap = ig_rem(0.30f),
            .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
        .role       = IG_A11Y_ROLE_GROUP,
        .a11y_label = albl,
    });
    if (ig_node_is_null(wrap)) return IG_NODE_NULL;

    ig_builder_push(ctx, wrap);

    ig_node_t lbl_row  = IG_NODE_NULL;
    ig_node_t req_star = IG_NODE_NULL;
    if (lbl) {
        lbl_row = ig_build_row(ctx, &(const ig_row_t){
            .gap = ig_rem(0.20f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, lbl_row);
        ig_build_text(ctx, lbl, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
        });
        req_star = ig_build_text(ctx, "*", &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_DANGER_FG, .non_selectable = true,
        });
        ig_a11y_set_states(ctx, req_star, IG_A11Y_STATE_HIDDEN, true);
        if (!(spec && spec->required)) {
            ig_node_set_display(ctx, req_star, IG_DISPLAY_NONE);
        }
        ig_builder_pop(ctx);
    }

    ig_node_t slot = ig_build_col(ctx, &(const ig_col_t){
        .gap = ig_rem(0.25f), .w = ig_pct(100.0f),
    });

    ig_node_t msg_row = ig_build_row(ctx, &(const ig_row_t){
        .gap = ig_rem(0.35f), .align_y = IG_CENTER, .w = ig_pct(100.0f),
    });
    ig_node_set_display(ctx, msg_row, IG_DISPLAY_NONE);
    ig_builder_push(ctx, msg_row);
    ig_node_t err_icon = ig_build_icon(ctx, IG_ICON_ERROR, &(const ig_icon_spec_t){
        .size_rem = 0.90f, .fg_tok = IG_TOK_DANGER_FG,
    });
    ig_node_set_display(ctx, err_icon, IG_DISPLAY_NONE);
    ig_node_t msg_txt = ig_build_text(ctx, "", &(const ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
    });
    {
        uint32_t midx = 0u;
        if (ig_node_resolve(ctx, msg_txt, &midx)) {
            ctx->nodes.layout_hot[midx].flex_grow = 1.0f;
            ig_layout_ext_t *mlx = ig_node_layout_ext_ensure(ctx, midx);
            if (mlx) mlx->min_w = ig_px(0.0f);
        }
    }
    ig_builder_pop(ctx);

    ig_builder_pop(ctx);

    w4_ff_rt_t *rt = (w4_ff_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_ff_rt_t));
    if (rt) {
        rt->alloc        = ctx->alloc;
        rt->ctx          = ctx;
        rt->wrap         = wrap;
        rt->slot         = slot;
        rt->req_star     = req_star;
        rt->msg_row      = msg_row;
        rt->err_icon     = err_icon;
        rt->msg_txt      = msg_txt;
        rt->label        = lbl ? ig_strdup_alloc(&ctx->alloc, lbl) : NULL;
        rt->helper       = (spec && spec->helper) ? ig_strdup_alloc(&ctx->alloc, spec->helper) : NULL;
        rt->static_err   = (spec && spec->error) ? ig_strdup_alloc(&ctx->alloc, spec->error) : NULL;
        rt->error_sig    = spec ? spec->error_sig : IG_SIG_NULL;
        rt->required_sig = spec ? spec->required_sig : IG_SIG_NULL;
        rt->static_req   = spec ? spec->required : false;

        /* Attach rt pointer to slot metadata via user_id? No, keep user_id untouched;
         * use ig_node_set_draggable(false, 0, rt) or a clean on_layout + effect! */
        ig_node_set_draggable(ctx, slot, false, 0x46465254ULL, rt);
        if (!ig_node_is_null(lbl_row)) {
            ig_node_on(ctx, lbl_row, IG_EV_CLICK, false, w4_ff_lbl_click, rt);
        }
        ig_on_cleanup(ctx, w4_ff_free, rt);
        ig_effect_create(ctx, w4_ff_sync, rt);
        ig_node_on_layout(ctx, slot, w4_ff_on_layout, rt);
    }

    if (push_slot) {
        ig_builder_push(ctx, slot);
    }
    ctx->build_last = slot;
    return slot;
}

ig_node_t ig_build_form_field_begin(ig_ctx_t *ctx, const ig_form_field_t *spec) {
    return w4_form_field_mount(ctx, spec, true);
}

void ig_build_form_field_end(ig_ctx_t *ctx, ig_node_t slot) {
    if (!ctx) return;
    ig_builder_pop(ctx);
    uint32_t sidx = 0u;
    if (ig_node_resolve(ctx, slot, &sidx)) {
        const ig_node_meta_t *m = ig_node_meta_ro(ctx, sidx);
        if (m && m->drag_type == 0x46465254ULL && m->drag_payload) {
            w4_ff_rt_t *rt = (w4_ff_rt_t *)m->drag_payload;
            rt->layout_synced = true;
            w4_ff_sync(ctx, rt);
        }
    }
}

ig_node_t ig_build_form_field(ig_ctx_t *ctx, const ig_form_field_t *spec) {
    return w4_form_field_mount(ctx, spec, false);
}

/* ==================== 2. IG_COMBOBOX ==================== */

typedef struct w4_cb_rt w4_cb_rt_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_cb_rt_t *rt;
    uint32_t    idx;
} w4_cb_item_ud_t;

struct w4_cb_rt {
    ig_alloc_t  alloc;
    ig_ctx_t   *ctx;
    ig_node_t   trigger;
    ig_node_t   chips_row;
    ig_node_t   query_txt;
    ig_node_t   menu;
    ig_node_t   empty_row;
    ig_node_t   win_root;
    ig_sig_t    selected;
    ig_sig_t    version_sig;
    ig_sig_t    open_sig;
    bool        multi;
    uint32_t    count;
    char      **options;
    ig_node_t  *opt_nodes;
    ig_node_t  *opt_lbls;
    ig_node_t  *opt_checks;
    ig_node_t  *chip_nodes;
    bool       *flags;
    bool       *ext_flags;
    bool       *matched;
    int32_t     hi_idx;
    char        query[128];
    size_t      query_len;
    char       *placeholder;
    uint32_t    outside_lid;
    uint32_t    key_cap_lid;
    bool        ovl_counted;
    void      (*on_change)(ig_ctx_t *ctx, int32_t index, void *ud);
    void      (*on_multi_change)(ig_ctx_t *ctx, const bool *flags, uint32_t count, void *ud);
    void       *ud;
};

static void w4_cb_item_free(void *ud) {
    w4_cb_item_ud_t *o = (w4_cb_item_ud_t *)ud;
    if (!o) return;
    ig_alloc_t a = o->alloc;
    ig_mem_free(&a, o);
}

static void w4_cb_cleanup(void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        w4_ovl_set(rt->ctx, IG_OVL_SELECT, &rt->ovl_counted, false);
        if (rt->outside_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->outside_lid);
        }
        if (rt->key_cap_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->key_cap_lid);
        }
        if (ig_node_is_alive(rt->ctx, rt->menu)) {
            ig_node_destroy(rt->ctx, rt->menu);
        }
    }
    ig_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->count; i++) {
        ig_mem_free(&a, rt->options[i]);
    }
    ig_mem_free(&a, rt->options);
    ig_mem_free(&a, rt->opt_nodes);
    ig_mem_free(&a, rt->opt_lbls);
    ig_mem_free(&a, rt->opt_checks);
    ig_mem_free(&a, rt->chip_nodes);
    ig_mem_free(&a, rt->flags);
    ig_mem_free(&a, rt->matched);
    ig_mem_free(&a, rt->placeholder);
    ig_mem_free(&a, rt);
}

static int32_t w4_cb_first_match(const w4_cb_rt_t *rt) {
    for (uint32_t i = 0u; i < rt->count; i++) {
        if (rt->matched[i]) return (int32_t)i;
    }
    return -1;
}

static int32_t w4_cb_step_match(const w4_cb_rt_t *rt, int32_t cur, int32_t dir) {
    if (rt->count == 0u) return -1;
    int32_t n = (int32_t)rt->count;
    int32_t start = (cur >= 0 && cur < n) ? cur : (dir > 0 ? -1 : 0);
    for (int32_t k = 1; k <= n; k++) {
        int32_t cand = (start + dir * k) % n;
        if (cand < 0) cand += n;
        if (rt->matched[cand]) return cand;
    }
    return -1;
}

static void w4_cb_sync(ig_ctx_t *ctx, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->trigger)) return;
    bool open = ig_sig_get_bool(ctx, rt->open_sig);
    int32_t sel = (!rt->multi && !ig_sig_is_null(rt->selected)) ? ig_sig_get_i32(ctx, rt->selected) : -1;
    if (!ig_sig_is_null(rt->version_sig)) (void)ig_sig_get_i32(ctx, rt->version_sig);

    /* Filter matches */
    uint32_t match_cnt = 0u;
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool m = w4_str_contains_ci(rt->options[i], rt->query);
        rt->matched[i] = m;
        if (m) match_cnt++;
        if (ig_node_is_alive(ctx, rt->opt_nodes[i])) {
            ig_node_set_display(ctx, rt->opt_nodes[i], m ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
    }
    if (ig_node_is_alive(ctx, rt->empty_row)) {
        ig_node_set_display(ctx, rt->empty_row, match_cnt == 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }

    if (rt->hi_idx < 0 || (uint32_t)rt->hi_idx >= rt->count || !rt->matched[rt->hi_idx]) {
        rt->hi_idx = w4_cb_first_match(rt);
    }

    /* Update multi chips & display text */
    uint32_t sel_cnt = 0u;
    if (rt->multi) {
        for (uint32_t i = 0u; i < rt->count; i++) {
            if (rt->flags[i]) sel_cnt++;
            if (ig_node_is_alive(ctx, rt->chip_nodes[i])) {
                ig_node_set_display(ctx, rt->chip_nodes[i], rt->flags[i] ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            }
        }
        if (ig_node_is_alive(ctx, rt->chips_row)) {
            ig_node_set_display(ctx, rt->chips_row, sel_cnt > 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
    }

    if (ig_node_is_alive(ctx, rt->query_txt)) {
        if (rt->query_len > 0u) {
            ig_node_set_text_style(ctx, rt->query_txt, IG_TYPE_BODY, IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text(ctx, rt->query_txt, rt->query);
            ig_node_set_text_dyn_flag(ctx, rt->query_txt, IG_TEXT_DYN_PLACEHOLDER, false);
        } else if (!rt->multi && sel >= 0 && (uint32_t)sel < rt->count) {
            ig_node_set_text_style(ctx, rt->query_txt, IG_TYPE_BODY, IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text(ctx, rt->query_txt, rt->options[sel]);
            ig_node_set_text_dyn_flag(ctx, rt->query_txt, IG_TEXT_DYN_PLACEHOLDER, false);
        } else {
            ig_node_set_text_style(ctx, rt->query_txt, IG_TYPE_BODY, IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text(ctx, rt->query_txt, rt->placeholder ? rt->placeholder : "Search...");
            ig_node_set_text_dyn_flag(ctx, rt->query_txt, IG_TEXT_DYN_PLACEHOLDER, true);
        }
    }

    /* Programmatic a11y value string & expanded state */
    if (!rt->multi && sel >= 0 && (uint32_t)sel < rt->count) {
        ig_a11y_set_value_str(ctx, rt->trigger, rt->options[sel]);
    } else if (rt->multi) {
        char vbuf[96];
        snprintf(vbuf, sizeof(vbuf), "%u selected", (unsigned)sel_cnt);
        ig_a11y_set_value_str(ctx, rt->trigger, vbuf);
    } else {
        ig_a11y_set_value_str(ctx, rt->trigger, "");
    }
    ig_a11y_set_states(ctx, rt->trigger, IG_A11Y_STATE_EXPANDED, open);

    uint32_t tidx = 0u;
    if (ig_node_resolve(ctx, rt->trigger, &tidx)) {
        float want_bw   = open ? 1.5f : 1.0f;
        uint8_t want_bt = (uint8_t)(open ? IG_TOK_ACCENT_FG : IG_TOK_BORDER_SUBTLE);
        if (fabsf(ctx->nodes.style_hot[tidx].border_w - want_bw) > 0.01f ||
            ctx->nodes.style_hot[tidx].border_tok != want_bt) {
            ctx->nodes.style_hot[tidx].border_w   = want_bw;
            ctx->nodes.style_hot[tidx].border_tok = want_bt;
            ig_node_mark_dirty(ctx, rt->trigger, IG_DIRTY_PAINT);
        }
    }

    if (open) {
        ig_rect_t tr = ig_node_rect(ctx, rt->trigger);
        uint32_t midx = 0u;
        if (tr.w > 1.0f && ig_node_resolve(ctx, rt->menu, &midx)) {
            const ig_tokens_t *tok = ig_ctx_tokens(ctx);
            float lo_w = ig_rem_px(tok, 11.0f);
            float hi_w = ig_rem_px(tok, 24.0f);
            float target_w = ig_clampf(tr.w, lo_w, hi_w);
            ig_lh_set_w(&ctx->nodes.layout_hot[midx], ig_px(target_w));
            ig_layout_ext_t *mlx = ig_node_layout_ext_ensure(ctx, midx);
            if (mlx) {
                mlx->min_w = ig_px(0.0f);
                mlx->max_w = ig_pct(90.0f);
            }
            ig_node_mark_dirty(ctx, rt->menu, IG_DIRTY_LAYOUT);
        }
    }
    ig_node_set_display(ctx, rt->menu, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    w4_ovl_set(ctx, IG_OVL_SELECT, &rt->ovl_counted, open);

    for (uint32_t i = 0u; i < rt->count; i++) {
        if (!ig_node_is_alive(ctx, rt->opt_nodes[i])) continue;
        bool active = ((int32_t)i == rt->hi_idx);
        bool picked = rt->multi ? rt->flags[i] : ((int32_t)i == sel);
        ig_style_t ost = *ig_node_get_style(ctx, rt->opt_nodes[i]);
        ost.bg_kind    = active ? IG_BG_SOLID : IG_BG_NONE;
        ost.bg_tok     = active ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
        ost.border_w   = active ? 1.0f : 0.0f;
        ost.border_tok = active ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
        ig_node_set_style(ctx, rt->opt_nodes[i], &ost);
        if (ig_node_is_alive(ctx, rt->opt_lbls[i])) {
            ig_node_set_text_style(ctx, rt->opt_lbls[i], IG_TYPE_BODY,
                                   (active || picked) ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY,
                                   ig_rgba(0, 0, 0, 0), false);
        }
        if (ig_node_is_alive(ctx, rt->opt_checks[i])) {
            ig_node_set_display(ctx, rt->opt_checks[i], picked ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ig_a11y_set_states(ctx, rt->opt_nodes[i], IG_A11Y_STATE_SELECTED, picked);
    }
}

static void w4_cb_choose(ig_ctx_t *ctx, w4_cb_rt_t *rt, uint32_t idx) {
    if (!rt || idx >= rt->count) return;
    if (rt->multi) {
        ig_node_t trig = rt->trigger;
        void (*cb)(ig_ctx_t *, const bool *, uint32_t, void *) = rt->on_multi_change;
        void *cud = rt->ud;
        rt->flags[idx] = !rt->flags[idx];
        if (rt->ext_flags) rt->ext_flags[idx] = rt->flags[idx];
        rt->query[0]  = '\0';
        rt->query_len = 0u;
        if (!ig_sig_is_null(rt->version_sig)) {
            ig_sig_set_i32(ctx, rt->version_sig, ig_sig_get_i32(ctx, rt->version_sig) + 1);
        }
        if (!ig_node_is_alive(ctx, trig)) return;
        w4_cb_sync(ctx, rt);
        if (cb && ig_node_is_alive(ctx, trig)) {
            cb(ctx, rt->flags, rt->count, cud);
        }
    } else {
        ig_node_t trig = rt->trigger;
        ig_sig_t osig = rt->open_sig;
        void (*cb)(ig_ctx_t *, int32_t, void *) = rt->on_change;
        void *cud = rt->ud;
        rt->hi_idx    = (int32_t)idx;
        rt->query[0]  = '\0';
        rt->query_len = 0u;
        if (!ig_sig_is_null(rt->selected)) ig_sig_set_i32(ctx, rt->selected, (int32_t)idx);
        if (ig_node_is_alive(ctx, trig)) ig_sig_set_bool(ctx, osig, false);
        if (ig_node_is_alive(ctx, trig)) ig_focus_set(ctx, trig);
        if (cb && ig_node_is_alive(ctx, trig)) cb(ctx, (int32_t)idx, cud);
    }
}

static void w4_cb_chip_remove(ig_ev_t *ev, void *ud) {
    w4_cb_item_ud_t *o = (w4_cb_item_ud_t *)ud;
    if (!o || !o->rt || o->idx >= o->rt->count) return;
    w4_cb_rt_t *rt = o->rt;
    if (rt->flags[o->idx]) {
        ig_node_t trig = rt->trigger;
        void (*cb)(ig_ctx_t *, const bool *, uint32_t, void *) = rt->on_multi_change;
        void *cud = rt->ud;
        rt->flags[o->idx] = false;
        if (rt->ext_flags) rt->ext_flags[o->idx] = false;
        if (!ig_sig_is_null(rt->version_sig)) {
            ig_sig_set_i32(ev->ctx, rt->version_sig, ig_sig_get_i32(ev->ctx, rt->version_sig) + 1);
        }
        if (ig_node_is_alive(ev->ctx, trig)) {
            w4_cb_sync(ev->ctx, rt);
            if (cb && ig_node_is_alive(ev->ctx, trig)) {
                cb(ev->ctx, rt->flags, rt->count, cud);
            }
        }
    }
    ev->stop_propagation = true;
}

static void w4_cb_chip_remove_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_cb_chip_remove(ev, ud);
        ev->prevent_default = true;
    }
}

static void w4_cb_opt_enter(ig_ev_t *ev, void *ud) {
    w4_cb_item_ud_t *o = (w4_cb_item_ud_t *)ud;
    if (!o || !o->rt) return;
    if (o->rt->hi_idx != (int32_t)o->idx) {
        o->rt->hi_idx = (int32_t)o->idx;
        w4_cb_sync(ev->ctx, o->rt);
    }
}

static void w4_cb_opt_click(ig_ev_t *ev, void *ud) {
    w4_cb_item_ud_t *o = (w4_cb_item_ud_t *)ud;
    if (!o || !o->rt) return;
    w4_cb_choose(ev->ctx, o->rt, o->idx);
    ev->stop_propagation = true;
}

static void w4_cb_trig_click(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    bool nxt = !ig_sig_get_bool(ev->ctx, rt->open_sig);
    ig_focus_set(ev->ctx, rt->trigger);
    ig_sig_set_bool(ev->ctx, rt->open_sig, nxt);
    ev->stop_propagation = true;
}

static void w4_cb_text_input(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!rt || !ev->text[0]) return;
    size_t add = strlen(ev->text);
    if (rt->query_len + add < sizeof(rt->query)) {
        memcpy(rt->query + rt->query_len, ev->text, add);
        rt->query_len += add;
        rt->query[rt->query_len] = '\0';
    }
    rt->hi_idx = -1;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, true);
    } else {
        w4_cb_sync(ev->ctx, rt);
    }
    ev->prevent_default = true;
}

static void w4_cb_key(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!rt) return;
    bool open = ig_sig_get_bool(ev->ctx, rt->open_sig);
    if (ev->key == IG_KEY_ESCAPE && open) {
        ig_node_t trig = rt->trigger;
        rt->query[0] = '\0';
        rt->query_len = 0u;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, trig)) ig_focus_set(ev->ctx, trig);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (ev->key == IG_KEY_BACKSPACE) {
        if (rt->query_len > 0u) {
            w4_utf8_pop_last(rt->query, &rt->query_len);
            rt->hi_idx = -1;
            w4_cb_sync(ev->ctx, rt);
            ev->prevent_default = true;
        } else if (rt->multi) {
            for (int32_t i = (int32_t)rt->count - 1; i >= 0; i--) {
                if (rt->flags[i]) {
                    ig_node_t trig = rt->trigger;
                    void (*cb)(ig_ctx_t *, const bool *, uint32_t, void *) = rt->on_multi_change;
                    void *cud = rt->ud;
                    rt->flags[i] = false;
                    if (rt->ext_flags) rt->ext_flags[i] = false;
                    if (!ig_sig_is_null(rt->version_sig)) {
                        ig_sig_set_i32(ev->ctx, rt->version_sig,
                                       ig_sig_get_i32(ev->ctx, rt->version_sig) + 1);
                    }
                    if (ig_node_is_alive(ev->ctx, trig)) {
                        w4_cb_sync(ev->ctx, rt);
                        if (cb && ig_node_is_alive(ev->ctx, trig)) {
                            cb(ev->ctx, rt->flags, rt->count, cud);
                        }
                    }
                    break;
                }
            }
            ev->prevent_default = true;
        }
        return;
    }
    if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_UP) {
        if (!open) {
            ig_sig_set_bool(ev->ctx, rt->open_sig, true);
        } else {
            int32_t d = (ev->key == IG_KEY_DOWN) ? 1 : -1;
            rt->hi_idx = w4_cb_step_match(rt, rt->hi_idx, d);
            w4_cb_sync(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ENTER) {
        if (!open) {
            ig_sig_set_bool(ev->ctx, rt->open_sig, true);
        } else if (rt->hi_idx >= 0 && (uint32_t)rt->hi_idx < rt->count && rt->matched[rt->hi_idx]) {
            w4_cb_choose(ev->ctx, rt, (uint32_t)rt->hi_idx);
        }
        ev->prevent_default = true;
    }
}

static void w4_cb_key_cap(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (w4_ovl_higher_open(ev->ctx, IG_OVL_SELECT)) return;
    if (ev->key == IG_KEY_ESCAPE) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        rt->query[0] = '\0';
        rt->query_len = 0u;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, rt->trigger)) ig_focus_set(ev->ctx, rt->trigger);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    } else if (ev->key == IG_KEY_TAB) {
        ig_node_set_display(ev->ctx, rt->menu, IG_DISPLAY_NONE);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

static void w4_cb_outside_down(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (!w4_node_is_desc(ev->ctx, ev->target, rt->trigger) &&
        !w4_node_is_desc(ev->ctx, ev->target, rt->menu)) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

ig_node_t ig_build_combobox(ig_ctx_t *ctx, const ig_combobox_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(const ig_col_t){
        .gap = ig_rem(0.30f),
        .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(col)) return col;

    const char *albl = (spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label
                     : ((spec->label && spec->label[0]) ? spec->label : "Combobox");

    ig_builder_push(ctx, col);
    if (spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    }

    ig_node_t trig = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_COL, .gap = ig_rem(0.30f),
            .pad = ig_pad_xy_rem(0.65f, 0.35f),
            .w = ig_pct(100.0f), .min_h = ig_rem(2.35f),
                    .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f,
        .role       = IG_A11Y_ROLE_COMBOBOX,
        .a11y_label = albl,
    });
    {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, trig, &tidx)) {
            ctx->nodes.style_hot[tidx].cursor = (uint8_t)IG_CURSOR_TEXT;
        }
    }
    ig_a11y_set_states(ctx, trig, IG_A11Y_STATE_FOCUSABLE, true);

    ig_builder_push(ctx, trig);
    ig_node_t chips_row = IG_NODE_NULL;
    if (spec->multi) {
        chips_row = ig_build_row(ctx, &(const ig_row_t){
            .gap = ig_rem(0.25f), .wrap = true, .w = ig_pct(100.0f),
        });
        ig_node_set_display(ctx, chips_row, IG_DISPLAY_NONE);
    }
    ig_node_t input_row = ig_build_row(ctx, &(const ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
        .gap = ig_rem(0.40f), .w = ig_pct(100.0f),
    });
    ig_builder_push(ctx, input_row);
    ig_node_t qtxt = ig_build_text(ctx, spec->placeholder ? spec->placeholder : "Search...", &(const ig_text_t){
        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_TERTIARY,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });
    {
        uint32_t qidx = 0u;
        if (ig_node_resolve(ctx, qtxt, &qidx)) {
            ctx->nodes.layout_hot[qidx].flex_grow   = 1.0f;
            ctx->nodes.layout_hot[qidx].flex_shrink = 1.0f;
            ig_layout_ext_t *qlx = ig_node_layout_ext_ensure(ctx, qidx);
            if (qlx) qlx->min_w = ig_px(0.0f);
        }
    }
    ig_build_icon(ctx, IG_ICON_CHEVRON_DOWN, &(const ig_icon_spec_t){
        .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY,
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_node_t wroot = w4_find_win_root(ctx, trig);
    if (ig_node_is_null(wroot)) wroot = col;
    ig_node_t proot = w4_find_portal_root(ctx, trig);
    if (ig_node_is_null(proot)) proot = wroot;

    w4_cb_rt_t *rt = (w4_cb_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cb_rt_t));
    if (!rt) return trig;
    uint32_t cnt = spec->count;
    uint32_t alloc_n = cnt > 0u ? cnt : 1u;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->trigger         = trig;
    rt->chips_row       = chips_row;
    rt->query_txt       = qtxt;
    rt->win_root        = wroot;
    rt->selected        = spec->selected;
    rt->version_sig     = spec->version_sig;
    rt->open_sig        = ig_sig_bool(ctx, false);
    rt->multi           = spec->multi;
    rt->count           = cnt;
    rt->ext_flags       = spec->selected_flags;
    rt->hi_idx          = -1;
    rt->placeholder     = ig_strdup_alloc(&ctx->alloc, spec->placeholder ? spec->placeholder : "Search...");
    rt->on_change       = spec->on_change;
    rt->on_multi_change = spec->on_multi_change;
    rt->ud              = spec->ud;
    rt->options         = (char **)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(char *));
    rt->opt_nodes       = (ig_node_t *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(ig_node_t));
    rt->opt_lbls        = (ig_node_t *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(ig_node_t));
    rt->opt_checks      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(ig_node_t));
    rt->chip_nodes      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(ig_node_t));
    rt->flags           = (bool *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(bool));
    rt->matched         = (bool *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(bool));

    for (uint32_t i = 0u; i < cnt; i++) {
        const char *os = (spec->options && spec->options[i]) ? spec->options[i] : "";
        rt->options[i] = ig_strdup_alloc(&ctx->alloc, os);
        rt->matched[i] = true;
        if (spec->multi) {
            bool init_on = false;
            if (spec->selected_flags) init_on = spec->selected_flags[i];
            else if (i < 64u && ((spec->initial_mask >> i) & 1ULL) != 0ULL) init_on = true;
            rt->flags[i] = init_on;
        }
    }

    /* Pre-mount retained chips inside chips_row (0 node churn on toggle!) */
    if (spec->multi && !ig_node_is_null(chips_row)) {
        ig_builder_push(ctx, chips_row);
        for (uint32_t i = 0u; i < cnt; i++) {
            char rlbl[80];
            snprintf(rlbl, sizeof(rlbl), "Remove %s", rt->options[i]);
            ig_node_t chip = ig_build_box(ctx, &(const ig_box_t){
                                    .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.25f),
                    .pad = ig_pad_xy_rem(0.45f, 0.12f), .min_h = ig_rem(1.85f),
                    .max_w = ig_pct(100.0f),
                                    .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.35f,
            });
            ig_node_set_display(ctx, chip, IG_DISPLAY_NONE);
            ig_builder_push(ctx, chip);
            ig_node_t clbl = ig_build_text(ctx, rt->options[i], &(const ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
            {
                uint32_t cidx = 0u;
                if (ig_node_resolve(ctx, clbl, &cidx)) {
                    ctx->nodes.layout_hot[cidx].flex_shrink = 1.0f;
                }
            }
            ig_node_t xbtn = ig_build_box(ctx, &(const ig_box_t){
                                    .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f), .no_shrink = true,
                .radius_rem = 0.25f,
                .role       = IG_A11Y_ROLE_BUTTON,
                .a11y_label = rlbl,
            });
            {
                uint32_t xidx = 0u;
                if (ig_node_resolve(ctx, xbtn, &xidx)) {
                    ctx->nodes.style_hot[xidx].cursor = (uint8_t)IG_CURSOR_POINTER;
                }
            }
            ig_a11y_set_states(ctx, xbtn, IG_A11Y_STATE_FOCUSABLE, true);
            ig_builder_push(ctx, xbtn);
            ig_build_icon(ctx, IG_ICON_CLOSE, &(const ig_icon_spec_t){
                .size_rem = 0.72f, .fg_tok = IG_TOK_ACCENT_FG,
            });
            ig_builder_pop(ctx);
            ig_builder_pop(ctx);

            rt->chip_nodes[i] = chip;
            w4_cb_item_ud_t *cu = (w4_cb_item_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cb_item_ud_t));
            if (cu) {
                cu->alloc = ctx->alloc;
                cu->rt    = rt;
                cu->idx   = i;
                ig_on_cleanup(ctx, w4_cb_item_free, cu);
                ig_node_on(ctx, xbtn, IG_EV_CLICK,    false, w4_cb_chip_remove,     cu);
                ig_node_on(ctx, xbtn, IG_EV_KEY_DOWN, false, w4_cb_chip_remove_key, cu);
            }
        }
        ig_builder_pop(ctx);
    }

    /* Portal-root-contained anchored dropdown menu */
    rt->menu = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, rt->menu);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = trig;
        li.anchor_side      = IG_SIDE_BOTTOM;
        li.anchor_offset_px = 4.0f;
        li.flip_clamp       = true;
        li.dir              = IG_DIR_COL;
        li.pad              = ig_pad_rem(0.35f);
        li.gap_y            = ig_rem(0.15f);
        li.width            = ig_rem(16.0f);
        li.min_w            = ig_rem(11.0f);
        li.max_w            = ig_pct(90.0f);
        li.max_h            = ig_rem(14.0f);
        li.scroll_y         = true;
        li.clip_overflow    = true;
        li.auto_gutter      = true;
        ig_node_set_layout(ctx, rt->menu, &li);

        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = 555;
        ig_node_set_style(ctx, rt->menu, &st);
        ig_a11y_set_role(ctx, rt->menu, IG_A11Y_ROLE_MENU);
        ig_a11y_set_label(ctx, rt->menu, albl);
    }

    ig_builder_push(ctx, rt->menu);
    for (uint32_t i = 0u; i < cnt; i++) {
        ig_node_t item = ig_build_box(ctx, &(const ig_box_t){
                            .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.65f, 0.35f),
                .w = ig_pct(100.0f), .min_h = ig_rem(2.15f), .no_shrink = true,
            .radius_rem = 0.40f,
            .role       = IG_A11Y_ROLE_MENUITEM,
            .a11y_label = rt->options[i],
        });
        {
            uint32_t iidx = 0u;
            if (ig_node_resolve(ctx, item, &iidx)) {
                ctx->nodes.style_hot[iidx].cursor = (uint8_t)IG_CURSOR_POINTER;
            }
        }
        ig_builder_push(ctx, item);
        ig_node_t olbl = ig_build_text(ctx, rt->options[i], &(const ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
        });
        if (!ig_node_is_null(olbl)) {
            ig_layout_in_t oli = *ig_node_get_layout(ctx, olbl);
            oli.flex_grow   = 1.0f;
            oli.flex_shrink = 1.0f;
            oli.min_w       = ig_px(0.0f);
            ig_node_set_layout(ctx, olbl, &oli);
        }
        ig_node_t ock = ig_build_icon(ctx, IG_ICON_CHECK, &(const ig_icon_spec_t){
            .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
        });
        ig_node_set_display(ctx, ock, IG_DISPLAY_NONE);
        ig_builder_pop(ctx);

        rt->opt_nodes[i]  = item;
        rt->opt_lbls[i]   = olbl;
        rt->opt_checks[i] = ock;

        w4_cb_item_ud_t *ou = (w4_cb_item_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cb_item_ud_t));
        if (ou) {
            ou->alloc = ctx->alloc;
            ou->rt    = rt;
            ou->idx   = i;
            ig_on_cleanup(ctx, w4_cb_item_free, ou);
            ig_node_on(ctx, item, IG_EV_POINTER_ENTER, false, w4_cb_opt_enter, ou);
            ig_node_on(ctx, item, IG_EV_CLICK,         false, w4_cb_opt_click, ou);
        }
    }

    rt->empty_row = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_y = IG_CENTER,
            .pad = ig_pad_xy_rem(0.65f, 0.45f), .w = ig_pct(100.0f),
    });
    ig_node_set_display(ctx, rt->empty_row, IG_DISPLAY_NONE);
    ig_builder_push(ctx, rt->empty_row);
    ig_build_text(ctx, (spec->empty_text && spec->empty_text[0]) ? spec->empty_text : "No matching options",
                  &(const ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    rt->outside_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, w4_cb_outside_down, rt);
    rt->key_cap_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, w4_cb_key_cap,      rt);
    ig_node_on(ctx, trig, IG_EV_CLICK,      false, w4_cb_trig_click, rt);
    ig_node_on(ctx, trig, IG_EV_KEY_DOWN,   false, w4_cb_key,        rt);
    ig_node_on(ctx, trig, IG_EV_TEXT_INPUT, false, w4_cb_text_input, rt);
    ig_on_cleanup(ctx, w4_cb_cleanup, rt);
    ig_effect_create(ctx, w4_cb_sync, rt);

    ctx->build_last = trig;
    return trig;
}
