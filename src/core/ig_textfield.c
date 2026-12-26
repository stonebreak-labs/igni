#include "ig_doc_internal.h"

/* ==================== Retained Single-Line TextField ==================== */

typedef struct {
    ig_alloc_t        alloc;
    ig_ctx_t         *ctx;
    ig_node_t         box;
    ig_node_t         text_node;
    ig_node_t         sel_node;
    ig_node_t         caret_node;
    ig_doc_t          doc;
    bool               owns_doc;
    ig_sig_t          value_sig;
    char              *placeholder;
    bool               monospace;
    bool               disabled;
    bool               syncing_sig;
    bool               in_layout_sync;
    float              scroll_x;
    ig_text_change_fn on_change;
    ig_text_change_fn on_submit;
    ig_scope_t        owner_scope;
    uint32_t          debounce_ms;
    ig_timer_t        debounce_timer;
    bool              debounce_pending;
    void              *ud;
} ig_tf_rt_t;

static void ig_tf_debounce_fire(ig_ctx_t *ctx, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!ctx || !rt) return;
    rt->debounce_timer   = IG_TIMER_NULL;
    rt->debounce_pending = false;
    if (!ig_node_is_alive(ctx, rt->box) || !ig_doc_is_alive(ctx, rt->doc)) return;
    if (rt->on_change) rt->on_change(ctx, rt->doc, rt->ud);
}

static void ig_tf_flush_change(ig_ctx_t *ctx, ig_tf_rt_t *rt) {
    if (!ctx || !rt || !rt->debounce_pending) return;
    if (!ig_timer_is_null(rt->debounce_timer)) {
        ig_timer_cancel(ctx, rt->debounce_timer);
        rt->debounce_timer = IG_TIMER_NULL;
    }
    rt->debounce_pending = false;
    ig_node_t box        = rt->box;
    ig_doc_t doc         = rt->doc;
    ig_text_change_fn fn = rt->on_change;
    void *cb_ud          = rt->ud;
    if (fn && ig_node_is_alive(ctx, box) && ig_doc_is_alive(ctx, doc)) {
        fn(ctx, doc, cb_ud);
    }
}

static void ig_tf_cmenu_on_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!ctx || !rt) return;
    if (!ig_timer_is_null(rt->debounce_timer)) {
        ig_timer_cancel(ctx, rt->debounce_timer);
        rt->debounce_timer = IG_TIMER_NULL;
    }
    rt->debounce_pending = false;
    ig_text_change_fn fn = rt->on_change;
    void *cb_ud          = rt->ud;
    if (fn && ig_doc_is_alive(ctx, doc)) {
        fn(ctx, doc, cb_ud);
    }
}

static void ig_tf_emit_change(ig_ctx_t *ctx, ig_tf_rt_t *rt) {
    if (!ctx || !rt || !rt->on_change) return;
    if (rt->debounce_ms == 0u) {
        rt->on_change(ctx, rt->doc, rt->ud);
        return;
    }
    if (!ig_timer_is_null(rt->debounce_timer)) {
        ig_timer_cancel(ctx, rt->debounce_timer);
        rt->debounce_timer = IG_TIMER_NULL;
    }
    rt->debounce_pending = true;
    if (ig_scope_is_alive(ctx, rt->owner_scope)) {
        ig_scope_push(ctx, rt->owner_scope);
        rt->debounce_timer = ig_timer_after(ctx, (uint64_t)rt->debounce_ms, ig_tf_debounce_fire, rt);
        ig_scope_pop(ctx);
    } else {
        rt->debounce_timer = ig_timer_after(ctx, (uint64_t)rt->debounce_ms, ig_tf_debounce_fire, rt);
    }
}

static void ig_tf_cleanup(void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx && rt->ctx->cmenu_doc_ud == rt) {
        rt->ctx->cmenu_doc_on_change = NULL;
        rt->ctx->cmenu_doc_ud        = NULL;
    }
    if (!ig_timer_is_null(rt->debounce_timer)) {
        ig_timer_cancel(rt->ctx, rt->debounce_timer);
        rt->debounce_timer = IG_TIMER_NULL;
    }
    rt->debounce_pending = false;
    if (rt->owns_doc && !ig_doc_is_null(rt->doc)) {
        ig_doc_destroy(rt->ctx, rt->doc);
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->placeholder);
    ig_mem_free(&a, rt);
}

static void ig_tf_sync_view(ig_ctx_t *ctx, ig_tf_rt_t *rt) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->box)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = rt->monospace ? tok->fs_code : tok->fs_body;

    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);

    uint32_t pre_cur = 0u;
    const char *pre = ig_doc_preedit(ctx, rt->doc, &pre_cur);
    size_t pre_len  = pre ? strlen(pre) : 0u;
    uint32_t cur    = ig_doc_cursor(ctx, rt->doc);
    uint32_t lo = 0u, hi = 0u;
    ig_doc_get_selection(ctx, rt->doc, &lo, &hi);
    bool focused = ig_node_eq(ig_focus_get(ctx), rt->box);
    {
        uint32_t bidx = 0u;
        if (ig_node_resolve(ctx, rt->box, &bidx)) {
            uint8_t want_bd = (uint8_t)(focused ? IG_TOK_ACCENT_FG : IG_TOK_BORDER_SUBTLE);
            float   want_bw = focused ? 1.5f : 1.0f;
            if (ctx->nodes.style_hot[bidx].border_tok != want_bd ||
                fabsf(ctx->nodes.style_hot[bidx].border_w - want_bw) > 0.01f) {
                ctx->nodes.style_hot[bidx].border_tok = want_bd;
                ctx->nodes.style_hot[bidx].border_w   = want_bw;
                ig_node_mark_dirty(ctx, rt->box, IG_DIRTY_PAINT);
            }
        }
    }

    /* Render placeholder when empty and no preedit; also measure total_w & caret_x on exact rendered string */
    float total_w = 0.0f;
    float caret_x = 0.0f;
    if (txt.len == 0u && pre_len == 0u) {
        const char *ph = rt->placeholder ? rt->placeholder : "";
        ig_node_set_text_style(ctx, rt->text_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text(ctx, rt->text_node, ph);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_PLACEHOLDER, true);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_INPUT_FIXED, false);
        ig_node_set_text_spans(ctx, rt->text_node, NULL, 0u);
    } else if (pre_len > 0u) {
        ig_str_buf_t vis;
        ig_str_buf_init(&vis, ctx->alloc);
        uint32_t ins = cur <= txt.len ? cur : (uint32_t)txt.len;
        if (ins > 0u) ig_str_buf_append(&vis, txt.data, ins);
        ig_str_buf_append(&vis, pre, pre_len);
        if (ins < txt.len) ig_str_buf_append(&vis, txt.data + ins, txt.len - ins);
        ig_node_set_text_style(ctx, rt->text_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_n(ctx, rt->text_node, vis.data, vis.len);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_PLACEHOLDER, false);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_INPUT_FIXED, rt->disabled);
        ig_text_span_t sp;
        memset(&sp, 0, sizeof(sp));
        sp.start     = ins;
        sp.len       = (uint32_t)pre_len;
        sp.fg_tok    = IG_TOK_ACCENT_FG;
        sp.underline = true;
        sp.monospace = rt->monospace;
        ig_node_set_text_spans(ctx, rt->text_node, &sp, 1u);
        uint32_t pre_adv = pre_cur <= pre_len ? pre_cur : (uint32_t)pre_len;
        total_w = doc_measure_prefix(ctx, vis.data, vis.len, fpx, rt->monospace);
        caret_x = doc_measure_prefix(ctx, vis.data, ins + pre_adv, fpx, rt->monospace);
        ig_str_buf_free(&vis);
    } else {
        ig_node_set_text_style(ctx, rt->text_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_n(ctx, rt->text_node, txt.data, txt.len);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_PLACEHOLDER, false);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_INPUT_FIXED, rt->disabled);
        ig_node_set_text_spans(ctx, rt->text_node, NULL, 0u);
        total_w = doc_measure_prefix(ctx, txt.data, txt.len, fpx, rt->monospace);
        caret_x = (cur >= txt.len)
                ? total_w
                : doc_measure_prefix(ctx, txt.data, cur, fpx, rt->monospace);
    }

    float pad_x = tok->rem_px * 0.65f;
    ig_rect_t brect = ig_node_rect(ctx, rt->box);
    float box_w = brect.w;
    float box_h = brect.h;
    float caret_h = ceilf(fmaxf(fpx * 1.25f, tok->rem_px * 1.35f));
    float caret_y = (box_h > caret_h + 2.0f) ? floorf((box_h - caret_h) * 0.5f) : 4.0f;

    float sx = rt->scroll_x;
    {
        uint32_t bidx = 0u;
        if (ig_node_resolve(ctx, rt->box, &bidx)) {
            sx = ctx->nodes.layout_out[bidx].scroll_x;
        }
    }
    if (box_w > pad_x * 2.0f + 4.0f) {
        float inner_w     = box_w - pad_x * 2.0f;
        float caret_guard = 3.0f;
        float max_scroll  = total_w + caret_guard - inner_w;
        if (max_scroll < 0.0f) max_scroll = 0.0f;
        if (sx > max_scroll) sx = max_scroll;
        if (caret_x - sx > inner_w - caret_guard) {
            sx = caret_x - (inner_w - caret_guard);
        }
        if (caret_x - sx < 0.0f) {
            float peek = fminf(24.0f, inner_w * 0.2f);
            sx = caret_x > peek ? (caret_x - peek) : 0.0f;
        }
        if (sx > max_scroll) sx = max_scroll;
        if (sx < 0.0f)       sx = 0.0f;
    } else {
        sx = 0.0f;
    }
    rt->scroll_x = sx;
    ig_node_set_scroll(ctx, rt->box, sx, 0.0f);

    /* Selection highlight rect (vertically centered with half-leading text) */
    uint32_t sidx = 0u;
    if (ig_node_resolve(ctx, rt->sel_node, &sidx)) {
        if (focused && hi > lo) {
            float x0  = doc_measure_prefix(ctx, txt.data, lo, fpx, rt->monospace);
            float x1  = doc_measure_prefix(ctx, txt.data, hi, fpx, rt->monospace);
            float sx0 = pad_x + x0;
            float sx1 = pad_x + x1;
            ig_layout_hot_t *sli = &ctx->nodes.layout_hot[sidx];
            ig_layout_ext_t *slx = ig_node_layout_ext_ensure(ctx, sidx);
            sli->display = (uint8_t)IG_DISPLAY_FLEX;
            if (slx) {
                slx->inset_x = ig_px(sx0);
                slx->inset_y = ig_px(caret_y);
            }
            ig_lh_set_w(sli, ig_px(fmaxf(4.0f, sx1 - sx0)));
            ig_lh_set_h(sli, ig_px(caret_h));
            ig_node_mark_dirty(ctx, rt->sel_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        } else {
            ig_node_set_display(ctx, rt->sel_node, IG_DISPLAY_NONE);
        }
    }

    /* Crisp constant-width analytical SDF caret bar centered on exact character boundary */
    uint32_t cidx = 0u;
    if (ig_node_resolve(ctx, rt->caret_node, &cidx)) {
        if (focused && !rt->disabled) {
            ctx->ime_caret_node = rt->caret_node;
            float bx = pad_x + caret_x - 0.8f;
            if (bx < pad_x - 0.8f) bx = pad_x - 0.8f;
            ig_layout_hot_t *cli = &ctx->nodes.layout_hot[cidx];
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cidx);
            cli->display = (uint8_t)IG_DISPLAY_FLEX;
            if (clx) {
                clx->inset_x = ig_px(bx);
                clx->inset_y = ig_px(caret_y);
            }
            ig_lh_set_w(cli, ig_px(1.6f));
            ig_lh_set_h(cli, ig_px(caret_h));
            ig_node_mark_dirty(ctx, rt->caret_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        } else {
            ig_node_set_display(ctx, rt->caret_node, IG_DISPLAY_NONE);
        }
    }

    ig_a11y_set_value_str(ctx, rt->box, ig_str_buf_cstr(&txt));
    if (!ig_sig_is_null(rt->value_sig) && !rt->syncing_sig) {
        rt->syncing_sig = true;
        ig_sig_set_str(ctx, rt->value_sig, ig_str_buf_cstr(&txt));
        rt->syncing_sig = false;
    }
    ig_str_buf_free(&txt);
}

static void ig_tf_doc_effect(ig_ctx_t *ctx, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ig_tf_sync_view(ctx, rt);
}

static void ig_tf_sig_effect(ig_ctx_t *ctx, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (ig_sig_is_null(rt->value_sig)) return;
    const char *sv = ig_sig_get_str(ctx, rt->value_sig);
    if (rt->syncing_sig || !sv) return;
    ig_str_buf_t cur;
    ig_str_buf_init(&cur, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &cur);
    if (strcmp(ig_str_buf_cstr(&cur), sv) != 0) {
        rt->syncing_sig = true;
        ig_doc_set_text(ctx, rt->doc, sv, strlen(sv));
        rt->syncing_sig = false;
    }
    ig_str_buf_free(&cur);
}

static uint32_t ig_tf_hit_pos(ig_ctx_t *ctx, ig_tf_rt_t *rt, float world_x) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = rt->monospace ? tok->fs_code : tok->fs_body;
    ig_rect_t r = ig_node_rect(ctx, rt->box);
    float pad_x = tok->rem_px * 0.65f;
    float sx = rt->scroll_x;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        sx = ctx->nodes.layout_out[bidx].scroll_x;
    }
    float lx = (world_x - r.x) + sx - pad_x;
    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);
    uint32_t pos = doc_x_to_line_offset(ctx, txt.data, (uint32_t)txt.len, lx, fpx, rt->monospace);
    ig_str_buf_free(&txt);
    return pos;
}

static void ig_tf_on_down(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled || ev->button != 0u) return;
    ig_focus_set(ev->ctx, rt->box);
    ig_pointer_capture(ev->ctx, rt->box);
    uint32_t pos = ig_tf_hit_pos(ev->ctx, rt, ev->x);
    if (ev->click_count >= 3u)      ig_doc_select_all(ev->ctx, rt->doc);
    else if (ev->click_count == 2u) ig_doc_select_word_at(ev->ctx, rt->doc, pos);
    else                            ig_doc_set_cursor(ev->ctx, rt->doc, pos, (ev->mods & IG_MOD_SHIFT) != 0u);
    ev->stop_propagation = true;
}

static void ig_tf_on_move(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->box)) {
        uint32_t pos = ig_tf_hit_pos(ev->ctx, rt, ev->x);
        ig_doc_set_cursor(ev->ctx, rt->doc, pos, true);
    }
}

static void ig_tf_on_up(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->box)) {
        ig_pointer_release(ev->ctx);
    }
}

static void ig_tf_on_dbl(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    uint32_t pos = ig_tf_hit_pos(ev->ctx, rt, ev->x);
    ig_doc_select_word_at(ev->ctx, rt->doc, pos);
}

static void ig_tf_on_triple(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    ig_doc_select_all(ev->ctx, rt->doc);
}

static void ig_tf_on_key(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    if (ev->key == IG_KEY_ESCAPE) {
        ig_doc_clear_preedit(ev->ctx, rt->doc);
        ig_focus_clear(ev->ctx);
        ev->prevent_default = true;
        return;
    }
    if (ev->key == IG_KEY_ENTER) {
        ig_ctx_t *ctx        = ev->ctx;
        ig_node_t box        = rt->box;
        ig_doc_t doc         = rt->doc;
        ig_text_change_fn fn = rt->on_submit;
        void *cb_ud          = rt->ud;
        ig_tf_flush_change(ctx, rt);
        if (fn && ig_node_is_alive(ctx, box) && ig_doc_is_alive(ctx, doc)) {
            fn(ctx, doc, cb_ud);
        }
        ev->prevent_default = true;
        return;
    }
    bool mutated = false;
    if (doc_handle_key_chord(ev->ctx, rt->doc, ev, false, rt->disabled, &mutated)) {
        ev->prevent_default = true;
        if (mutated) ig_tf_emit_change(ev->ctx, rt);
    }
}

static void ig_tf_on_text(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled || !ev->text[0]) return;
    /* Strip newlines in single-line TextField using dynamic ig_str_buf_t (no 31-byte truncation!) */
    ig_str_buf_t clean;
    ig_str_buf_init(&clean, ev->ctx->alloc);
    for (size_t i = 0u; ev->text[i] != '\0'; i++) {
        if (ev->text[i] != '\n' && ev->text[i] != '\r') {
            (void)ig_str_buf_append(&clean, &ev->text[i], 1u);
        }
    }
    if (clean.len > 0u) {
        ig_doc_commit_preedit(ev->ctx, rt->doc, ig_str_buf_cstr(&clean), ev->time_ms);
        ig_tf_emit_change(ev->ctx, rt);
        ev->prevent_default = true;
    }
    ig_str_buf_free(&clean);
}

static void ig_tf_on_ime(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    if (ev->type == IG_EV_IME_DELETE_SURROUNDING) {
        if (ig_doc_delete_surrounding(ev->ctx, rt->doc, ev->ime_del_before, ev->ime_del_after, ev->time_ms)) {
            ig_tf_emit_change(ev->ctx, rt);
        }
    } else {
        ig_doc_set_preedit(ev->ctx, rt->doc, ev->ime_preedit, ev->ime_cursor);
    }
    ev->prevent_default = true;
}

static void ig_tf_on_context_menu(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!rt || rt->disabled || ev->prevent_default) return;
    ig_focus_set(ev->ctx, rt->box);
    ig_text_change_fn cm_cb = rt->on_change ? ig_tf_cmenu_on_change : NULL;
    void *cm_ud             = rt->on_change ? (void *)rt : NULL;
    if (ig_default_context_menu_for_doc(ev->ctx, ev->win, ev->x, ev->y, rt->doc,
                                        rt->disabled, cm_cb, cm_ud)) {
        ev->prevent_default = true;
    }
}

static void ig_tf_on_focus_blur(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    ig_ctx_t *ctx  = ev->ctx;
    ig_node_t box  = rt->box;
    if (ev->type == IG_EV_BLUR) {
        ig_doc_clear_preedit(ctx, rt->doc);
        ig_tf_flush_change(ctx, rt);
        if (!ig_node_is_alive(ctx, box)) return;
    }
    ig_tf_sync_view(ctx, rt);
}

static void ig_tf_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node; (void)rect;
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!rt || rt->in_layout_sync) return;
    rt->in_layout_sync = true;
    ig_tf_sync_view(ctx, rt);
    rt->in_layout_sync = false;
}

ig_node_t ig_build_textfield(ig_ctx_t *ctx, const ig_textfield_t *spec) {
    ig_node_t box = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_y = IG_CENTER,
            .pad = ig_pad_xy_rem(0.65f, 0.35f),
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .min_h = ig_rem(2.35f),
                    .bg_tok = IG_TOK_SURFACE_BASE,
            .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f,
            .radius_rem = 0.35f,
            .opacity = (spec && spec->disabled) ? 0.55f : 1.0f,
        .role = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label
                    : ((spec && spec->placeholder) ? spec->placeholder : "Text input"),
    });
    if (ig_node_is_null(box)) return box;

    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        ctx->nodes.layout_hot[bidx].flags |= (IG_LH_SCROLL_X | IG_LH_CLIP_OVERFLOW);
        ctx->nodes.style_hot[bidx].cursor         = (uint8_t)((spec && spec->disabled)
                                                  ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_TEXT);
    }
    ig_a11y_set_states(ctx, box, IG_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) ig_a11y_set_states(ctx, box, IG_A11Y_STATE_DISABLED, true);

    ig_tf_rt_t *rt = (ig_tf_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tf_rt_t));
    if (!rt) return box;
    rt->alloc     = ctx->alloc;
    rt->ctx       = ctx;
    rt->box       = box;
    rt->value_sig = spec ? spec->value_sig : IG_SIG_NULL;
    rt->monospace = spec ? spec->monospace : false;
    rt->disabled  = spec ? spec->disabled  : false;
    rt->on_change      = spec ? spec->on_change   : NULL;
    rt->on_submit      = spec ? spec->on_submit   : NULL;
    rt->owner_scope    = ig_scope_current(ctx);
    rt->debounce_ms    = spec ? spec->debounce_ms : 0u;
    rt->debounce_timer = IG_TIMER_NULL;
    rt->ud             = spec ? spec->ud          : NULL;
    if (spec && spec->placeholder) rt->placeholder = ig_strdup_alloc(&ctx->alloc, spec->placeholder);

    if (spec && !ig_doc_is_null(spec->doc)) {
        rt->doc      = spec->doc;
        rt->owns_doc = false;
    } else {
        const char *init = (spec && !ig_sig_is_null(spec->value_sig))
                         ? ig_sig_get_str(ctx, spec->value_sig) : "";
        rt->doc      = ig_doc_create(ctx, init ? init : "");
        rt->owns_doc = true;
    }
    ig_node_set_user_id(ctx, box, (uint64_t)rt->doc.raw);

    ig_builder_push(ctx, box);

    /* Absolute selection highlight behind text */
    rt->sel_node = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, box, rt->sel_node);
    {
        ig_layout_in_t sli = ig_layout_in_default();
        sli.display = IG_DISPLAY_NONE;
        sli.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, rt->sel_node, &sli);
        ig_style_t sst = ig_style_default();
        sst.bg_kind        = IG_BG_SOLID;
        sst.bg_tok         = IG_TOK_SURFACE_TINTED;
        sst.radius         = ig_radii_all(3.0f);
        sst.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->sel_node, &sst);
    }

    rt->text_node = ig_build_text(ctx, "", &(const ig_text_t){
        .role = rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
        .fg_tok = IG_TOK_FG_PRIMARY,
        .wrap = false,
        .monospace = rt->monospace,
    });
    ig_node_set_pointer_events(ctx, rt->text_node, IG_PE_NONE);
    {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, rt->text_node, &tidx)) {
            ig_layout_ext_t *tlx = ig_node_layout_ext_ensure(ctx, tidx);
            if (tlx) tlx->margin.right = ig_px(4.0f);
        }
    }

    /* Crisp 2px SDF caret bar */
    rt->caret_node = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, box, rt->caret_node);
    {
        ig_layout_in_t cli = ig_layout_in_default();
        cli.display = IG_DISPLAY_NONE;
        cli.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, rt->caret_node, &cli);
        ig_style_t cst = ig_style_default();
        cst.bg_kind        = IG_BG_SOLID;
        cst.bg_tok         = IG_TOK_ACCENT_FG;
        cst.radius         = ig_radii_all(0.0f);
        cst.z_index        = 5;
        cst.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->caret_node, &cst);
    }

    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_tf_cleanup, rt);
    ig_effect_create(ctx, ig_tf_doc_effect, rt);
    if (!ig_sig_is_null(rt->value_sig)) {
        ig_effect_create(ctx, ig_tf_sig_effect, rt);
    }

    ig_node_on(ctx, box, IG_EV_POINTER_DOWN, false, ig_tf_on_down,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_MOVE, false, ig_tf_on_move,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_UP,     false, ig_tf_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_POINTER_CANCEL, false, ig_tf_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_DBLCLICK,       false, ig_tf_on_dbl,        rt);
    ig_node_on(ctx, box, IG_EV_TRIPLECLICK,  false, ig_tf_on_triple,     rt);
    ig_node_on(ctx, box, IG_EV_KEY_DOWN,     false, ig_tf_on_key,        rt);
    ig_node_on(ctx, box, IG_EV_TEXT_INPUT,   false, ig_tf_on_text,       rt);
    ig_node_on(ctx, box, IG_EV_IME_PREEDIT,  false, ig_tf_on_ime,        rt);
    ig_node_on(ctx, box, IG_EV_IME_DELETE_SURROUNDING, false, ig_tf_on_ime, rt);
    ig_node_on(ctx, box, IG_EV_FOCUS,        false, ig_tf_on_focus_blur,   rt);
    ig_node_on(ctx, box, IG_EV_BLUR,         false, ig_tf_on_focus_blur,   rt);
    ig_node_on(ctx, box, IG_EV_CONTEXT_MENU, false, ig_tf_on_context_menu, rt);
    ig_node_on_layout(ctx, box, ig_tf_on_layout, rt);

    ctx->build_last = box;
    return box;
}
