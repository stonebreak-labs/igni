#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 14. Selectable Syntax-Highlighted Code Block ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  scroll_box;
    ig_node_t  text_node;
    char       *code;
    ig_lang_t  lang;
    char        lang_name[32];
    bool        show_copy_toast;
} ig_cblk_rt_t;

static void ig_cblk_free(void *ud) {
    ig_cblk_rt_t *rt = (ig_cblk_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->code);
    ig_mem_free(&a, rt);
}

static void ig_cblk_sync(ig_ctx_t *ctx, void *ud) {
    ig_cblk_rt_t *rt = (ig_cblk_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (ig_node_is_alive(ctx, rt->scroll_box)) {
        ig_node_set_bg_tok(ctx, rt->scroll_box,
                           (tok && !tok->is_dark) ? IG_TOK_SURFACE_POPOVER : IG_TOK_SURFACE_BASE);
    }
    if (!rt->code || (rt->lang == IG_LANG_NONE && !rt->lang_name[0])) return;
    uint32_t len = (uint32_t)strlen(rt->code);
    ig_text_span_t spans[256];
    uint32_t total_sp = 0u;
    bool in_blk = false;
    uint32_t pos = 0u;
    while (pos < len && total_sp < 256u) {
        uint32_t ls = pos;
        while (pos < len && rt->code[pos] != '\n') pos++;
        uint32_t llen = pos - ls;
        if (llen > 0u) {
            uint32_t n = rt->lang_name[0]
                ? ig_syntax_highlight_line_by_name(tok, rt->lang_name, rt->code + ls, llen,
                                                    in_blk, &in_blk, spans + total_sp, 256u - total_sp)
                : ig_syntax_highlight_line(tok, rt->lang, rt->code + ls, llen,
                                            in_blk, &in_blk, spans + total_sp, 256u - total_sp);
            for (uint32_t i = 0u; i < n; i++) spans[total_sp + i].start += ls;
            total_sp += n;
        }
        if (pos < len && rt->code[pos] == '\n') pos++;
    }
    ig_node_set_text_spans(ctx, rt->text_node, spans, total_sp);
}

static void ig_cblk_copy(ig_ev_t *ev, void *ud) {
    ig_cblk_rt_t *rt = (ig_cblk_rt_t *)ud;
    if (rt && rt->code) {
        ig_clipboard_set(ev->ctx, rt->code, strlen(rt->code));
        if (rt->show_copy_toast) {
            ig_win_t w = !ig_win_is_null(ev->win) ? ev->win : ig_comp_find_win_handle(ev->ctx, rt->text_node);
            ig_toast_mgr_t *tm = ig_win_toasts(ev->ctx, w);
            if (tm) ig_toast_push(tm, "Copied to clipboard", IG_TONE_SUCCESS, 1800u);
        }
    }
}

ig_node_t ig_build_code_block_spec(ig_ctx_t *ctx, const ig_code_block_t *spec) {
    ig_cmenu_register_(ctx);
    const char *code = (spec && spec->code) ? spec->code : "";
    ig_lang_t  lang = spec ? spec->lang : IG_LANG_NONE;
    const char *lname = (spec && spec->lang_name && spec->lang_name[0]) ? spec->lang_name : NULL;
    const char *a11y  = (spec && spec->a11y_label) ? spec->a11y_label
                      : ((spec && spec->title) ? spec->title : "Code snippet");
    bool show_copy    = (spec && (spec->copy_button || spec->show_copy_toast));

    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.0f), .gap = ig_px(0.0f),
                    .w = ig_pct(100.0f), .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f },
        .role   = IG_A11Y_ROLE_REGION, .a11y_label = a11y,
    });
    if (ig_node_is_null(box)) return box;

    ig_cblk_rt_t *rt = (ig_cblk_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_cblk_rt_t));
    if (!rt) return box;
    rt->alloc           = ctx->alloc;
    rt->code            = ig_strdup_alloc(&ctx->alloc, code);
    rt->lang            = lang;
    rt->show_copy_toast = spec ? spec->show_copy_toast : false;
    if (lname) snprintf(rt->lang_name, sizeof(rt->lang_name), "%s", lname);

    const char *hdr_title = (spec && spec->title && spec->title[0]) ? spec->title
                          : (lname ? lname
                          : (lang == IG_LANG_C11 ? "C11"
                          : (lang == IG_LANG_JSON ? "JSON"
                          : (lang == IG_LANG_SH ? "SH" : "TEXT"))));

    ig_builder_push(ctx, box);
    ig_node_t hdr = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f),
                    .pad = ig_pad_xy_rem(0.85f, 0.42f) },
        .style  = { .bg_tok = IG_TOK_NONE },
    });
    ig_builder_push(ctx, hdr);
    ig_build_text(ctx, hdr_title, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS });
    if (show_copy) {
        ig_node_t cbtn = ig_build_button(ctx, &(ig_btn_t){
            .label = "Copy", .icon = IG_ICON_COPY, .variant = IG_BTN_SURFACE, .on_click = ig_cblk_copy, .ud = rt,
        });
        uint32_t cbidx = 0u;
        if (ig_node_resolve(ctx, cbtn, &cbidx)) {
            ig_layout_in_t cli = *ig_node_get_layout(ctx, cbtn);
            cli.pad         = ig_pad_xy_rem(0.55f, 0.20f);
            cli.min_h       = ig_rem(2.05f);
            cli.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, cbtn, &cli);
            ig_node_t clbl = ig_node_last_child(ctx, cbtn);
            if (ig_node_is_alive(ctx, clbl) && ig_node_kind(ctx, clbl) == IG_NODE_TEXT) {
                ig_node_set_text_style(ctx, clbl, IG_TYPE_SMALL, IG_TOK_FG_PRIMARY,
                                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }
    }
    ig_builder_pop(ctx);

    /* Crisp single bottom hairline separating code header from recessed buffer */
    (void)ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
        .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
    });

    ig_node_t sc = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .pad = ig_pad_trbl_rem(0.60f, 0.75f, 0.85f, 0.75f),
                    .scroll_x = true, .clip_overflow = true, .auto_gutter = true },
        .style  = { .bg_tok = ctx->tokens.is_dark ? IG_TOK_SURFACE_BASE : IG_TOK_SURFACE_POPOVER },
    });
    rt->scroll_box = sc;
    ig_builder_push(ctx, sc);
    rt->text_node = ig_build_text(ctx, rt->code, &(ig_text_t){
        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .selectable = true,
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_cblk_free, rt);
    ig_effect_create(ctx, ig_cblk_sync, rt);
    ctx->build_last = rt->text_node;
    return rt->text_node;
}

ig_node_t ig_build_code_block(ig_ctx_t *ctx, const char *code, ig_lang_t lang, const char *a11y_label) {
    ig_code_block_t spec;
    memset(&spec, 0, sizeof(spec));
    spec.code        = code;
    spec.lang        = lang;
    spec.a11y_label  = a11y_label;
    spec.copy_button = true;
    return ig_build_code_block_spec(ctx, &spec);
}

/* ==================== 14b. Shell Command Terminal Bar (IG_SHELL_CMD) ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_scope_t owner_scope;
    ig_node_t  text_node;
    ig_node_t  copy_icon;
    ig_timer_t reset_timer;
    char       *cmd;
    bool        show_copy_toast;
} ig_shell_cmd_rt_t;

static void ig_shell_cmd_free(void *ud) {
    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx && !ig_timer_is_null(rt->reset_timer)) {
        ig_timer_cancel(rt->ctx, rt->reset_timer);
        rt->reset_timer = IG_TIMER_NULL;
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->cmd);
    ig_mem_free(&a, rt);
}

static void ig_shell_cmd_sync(ig_ctx_t *ctx, void *ud) {
    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!rt || !rt->cmd || !ig_node_is_alive(ctx, rt->text_node)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    uint32_t len = (uint32_t)strlen(rt->cmd);
    if (len == 0u) return;
    ig_text_span_t spans[96];
    uint32_t n = ig_syntax_highlight_line_by_name(tok, "sh", rt->cmd, len, false, NULL, spans, 96u);
    ig_node_set_text_spans(ctx, rt->text_node, spans, n);
}

static void ig_shell_cmd_reset_icon(ig_ctx_t *ctx, void *ud) {
    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ud;
    if (!rt) return;
    rt->reset_timer = IG_TIMER_NULL;
    if (ig_node_is_alive(ctx, rt->copy_icon)) {
        ig_node_set_icon(ctx, rt->copy_icon, IG_ICON_COPY, 0.95f,
                          IG_TOK_FG_SECONDARY, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    }
}

static void ig_shell_cmd_on_copy(ig_ev_t *ev, void *ud) {
    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->cmd) return;
    ig_clipboard_set(ev->ctx, rt->cmd, strlen(rt->cmd));
    if (ig_node_is_alive(ev->ctx, rt->copy_icon)) {
        ig_node_set_icon(ev->ctx, rt->copy_icon, IG_ICON_CHECK, 0.95f,
                          IG_TOK_SUCCESS_FG, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    }
    if (!ig_timer_is_null(rt->reset_timer)) {
        ig_timer_cancel(ev->ctx, rt->reset_timer);
        rt->reset_timer = IG_TIMER_NULL;
    }
    bool pushed = false;
    if (ig_scope_is_alive(ev->ctx, rt->owner_scope)) {
        ig_scope_push(ev->ctx, rt->owner_scope);
        pushed = true;
    }
    rt->reset_timer = ig_timer_after(ev->ctx, 1600u, ig_shell_cmd_reset_icon, rt);
    if (pushed) ig_scope_pop(ev->ctx);

    if (rt->show_copy_toast) {
        ig_win_t w = !ig_win_is_null(ev->win) ? ev->win : ig_comp_find_win_handle(ev->ctx, rt->text_node);
        ig_toast_mgr_t *tm = ig_win_toasts(ev->ctx, w);
        if (tm) ig_toast_push(tm, "Command copied to clipboard", IG_TONE_SUCCESS, 1600u);
    }
}

ig_node_t ig_build_shell_cmd(ig_ctx_t *ctx, const ig_shell_cmd_t *spec) {
    const char *cmd    = (spec && spec->cmd) ? spec->cmd : "";
    const char *desc   = (spec && spec->desc && spec->desc[0]) ? spec->desc : NULL;
    const char *prompt = (spec && spec->prompt && spec->prompt[0]) ? spec->prompt : "$";

    char default_copy_a11y[128];
    snprintf(default_copy_a11y, sizeof(default_copy_a11y), "Copy command: %.100s", cmd);
    const char *copy_a11y = (spec && spec->a11y_label && spec->a11y_label[0])
                          ? spec->a11y_label : default_copy_a11y;

    ig_shell_cmd_rt_t *rt = (ig_shell_cmd_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_shell_cmd_rt_t));
    if (!rt) return IG_NODE_NULL;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->owner_scope     = ig_scope_current(ctx);
    rt->cmd             = ig_strdup_alloc(&ctx->alloc, cmd);
    rt->show_copy_toast = spec ? spec->show_copy_toast : false;

    ig_node_t outer = IG_NODE_NULL;
    if (desc) {
        outer = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.75f, 0.60f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f },
        });
        if (ig_node_is_null(outer)) {
            ig_shell_cmd_free(rt);
            return IG_NODE_NULL;
        }
        ig_builder_push(ctx, outer);
    }

    ig_color_tok_t bar_bg = desc ? IG_TOK_SURFACE_BASE : IG_TOK_SURFACE_CARD;
    ig_color_tok_t bar_bd = desc ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
    ig_node_t bar = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.40f),
                    .pad = ig_pad_trbl_rem(0.22f, 0.30f, 0.22f, 0.65f), .w = ig_pct(100.0f) },
        .style  = { .bg_tok = bar_bg,
                    .border_tok = bar_bd,
                    .border_w = desc ? 1.0f : 0.0f,
                    .radius_rem = desc ? 0.35f : 0.65f,
                    .elev = desc ? IG_ELEV_0 : IG_ELEV_1,
                    .inner_rim = desc ? 0.0f : 0.14f },
        .role   = IG_A11Y_ROLE_REGION, .a11y_label = cmd[0] ? cmd : "Shell command",
    });
    if (ig_node_is_null(bar)) {
        if (desc) ig_builder_pop(ctx);
        ig_shell_cmd_free(rt);
        return IG_NODE_NULL;
    }

    ig_builder_push(ctx, bar);

    ig_node_t p_node = ig_build_text(ctx, prompt, &(ig_text_t){
        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_TERTIARY,
        .monospace = true, .no_shrink = true,
    });
    ig_node_set_pointer_events(ctx, p_node, IG_PE_NONE);

    ig_node_t sc = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f),
                    .pad = ig_pad_xy_rem(0.0f, 0.62f),
                    .scroll_x = true, .clip_overflow = true },
    });
    ig_builder_push(ctx, sc);
    rt->text_node = ig_build_text(ctx, rt->cmd ? rt->cmd : "", &(ig_text_t){
        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY,
        .monospace = true, .selectable = true, .no_shrink = true,
    });
    ig_builder_pop(ctx);

    ig_node_t cbtn = ig_build_button(ctx, &(ig_btn_t){
        .a11y_label = copy_a11y,
        .variant    = IG_BTN_GHOST,
        .on_click   = ig_shell_cmd_on_copy,
        .ud         = rt,
    });
    if (!ig_node_is_null(cbtn)) {
        uint32_t cbidx = 0u;
        if (ig_node_resolve(ctx, cbtn, &cbidx)) {
            ctx->nodes.layout_hot[cbidx].flex_shrink = 0.0f;
            ig_lh_set_pad(&ctx->nodes.layout_hot[cbidx], ig_pad_rem(0.32f));
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cbidx);
            if (clx) {
                clx->min_w = ig_rem(2.15f);
                clx->min_h = ig_rem(2.15f);
            }
        }
        ig_builder_push(ctx, cbtn);
        rt->copy_icon = ig_build_icon(ctx, IG_ICON_COPY, &(ig_icon_spec_t){
            .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY,
        });
        ig_node_set_pointer_events(ctx, rt->copy_icon, IG_PE_NONE);
        ig_builder_pop(ctx);
    }

    ig_builder_pop(ctx); /* bar */

    if (desc) {
        ig_build_text(ctx, desc, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
        ig_builder_pop(ctx); /* outer */
    }

    ig_on_cleanup(ctx, ig_shell_cmd_free, rt);
    ig_effect_create(ctx, ig_shell_cmd_sync, rt);

    ig_node_t root_ret = desc ? outer : bar;
    ctx->build_last = root_ret;
    return root_ret;
}


/* ==================== Custom GPU Shader Canvas Component ==================== */

typedef struct {
    ig_ev_fn fn;
    void     *ud;
} sc_key_box_t;

static void shader_canvas_key_cb(ig_ev_t *ev, void *ud) {
    if (!ev || !ud) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        sc_key_box_t *box = (sc_key_box_t *)ud;
        ig_ev_fn fn = box->fn;
        void *cb_ud = box->ud;
        if (fn) {
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            fn(ev, cb_ud);
        }
    }
}

ig_node_t ig_build_shader_canvas(ig_ctx_t *ctx, ig_node_t parent,
                                   const ig_shader_canvas_spec_t *spec) {
    if (!ctx || !spec) return IG_NODE_NULL;
    ig_node_t n = ig_node_create(ctx, IG_NODE_SHADER);
    if (ig_node_is_null(n)) return IG_NODE_NULL;

    ig_layout_in_t li = ig_layout_in_default();
    li.pos       = spec->position;
    li.width     = spec->w;
    li.height    = spec->h;
    li.min_w     = spec->min_w;
    li.min_h     = spec->min_h;
    li.flex_grow = spec->grow;
    if (spec->position == IG_POS_ABSOLUTE) {
        li.inset_x = spec->inset_left;
        li.inset_y = spec->inset_top;
        if (ig_len_unit(li.width) == IG_LEN_AUTO) {
            li.width = ig_pct(100.0f);
        }
        if (ig_len_unit(li.height) == IG_LEN_AUTO) {
            li.height = ig_pct(100.0f);
        }
    }
    ig_node_set_layout(ctx, n, &li);

    ig_style_t st = ig_style_default();
    float rad = spec->radius;
    if (spec->radius_rem > 0.0f) rad = spec->radius_rem * ig_ctx_tokens(ctx)->rem_px;
    if (rad > 0.0f) st.radius = ig_radii_all(rad);
    st.opacity = (spec->opacity > 0.0f) ? ig_clampf(spec->opacity, 0.0f, 1.0f) : 1.0f;
    st.z_index = spec->z_index;
    if (spec->on_click) {
        st.cursor = (spec->cursor != IG_CURSOR_INHERIT) ? spec->cursor : IG_CURSOR_POINTER;
    } else if (spec->decorative) {
        st.pointer_events = IG_PE_NONE;
    } else if (spec->cursor != IG_CURSOR_INHERIT) {
        st.cursor = spec->cursor;
    }
    ig_node_set_style(ctx, n, &st);

    {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, n, &idx)) {
            ig_node_content_t *cn = ig_node_content_ensure(ctx, idx);
            if (cn) {
                cn->shader     = spec->shader;
                cn->image_id   = spec->image;
                cn->image_b_id = spec->image_b;
            }
        }
    }
    ig_shader_canvas_bind_imgs_(ctx, n, spec->image_sig, spec->image_b_sig);
    if (spec->initial_params && spec->initial_param_count > 0u) {
        ig_shader_canvas_set_params(ctx, n, spec->initial_params, spec->initial_param_count);
    }

    if (spec->on_click) {
        ig_a11y_set_role(ctx, n, IG_A11Y_ROLE_BUTTON);
        ig_a11y_set_label(ctx, n, (spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : "Interactive shader canvas");
        ig_a11y_set_states(ctx, n, IG_A11Y_STATE_FOCUSABLE, true);
        (void)ig_node_on(ctx, n, IG_EV_CLICK, false, spec->on_click, spec->on_click_ud);
        sc_key_box_t *kb = (sc_key_box_t *)ig_scope_alloc(ctx, sizeof(sc_key_box_t));
        if (kb) {
            kb->fn = spec->on_click;
            kb->ud = spec->on_click_ud;
            (void)ig_node_on(ctx, n, IG_EV_KEY_DOWN, false, shader_canvas_key_cb, kb);
        }
    } else if (spec->decorative) {
        ig_a11y_set_role(ctx, n, IG_A11Y_ROLE_NONE);
        ig_a11y_set_states(ctx, n, IG_A11Y_STATE_HIDDEN, true);
    } else {
        ig_a11y_set_role(ctx, n, IG_A11Y_ROLE_IMAGE);
        if (spec->a11y_label && spec->a11y_label[0]) {
            ig_a11y_set_label(ctx, n, spec->a11y_label);
        }
    }

    if (spec->on_frame) {
        (void)ig_on_frame(ctx, spec->animate_sig, spec->on_frame, spec->on_frame_ud);
    } else if (!ig_sig_is_null(spec->animate_sig)) {
        ig_shader_canvas_attach_local_clock(ctx, n, spec->animate_sig);
    }

    if (!ig_node_is_null(parent)) {
        ig_node_append(ctx, parent, n);
    }
    ctx->build_last = n;
    return n;
}

/* ==================== 34. Inline Code Chips Prose (IG_PROSE) ==================== */

ig_node_t ig_build_prose(ig_ctx_t *ctx, const ig_prose_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    if (!spec || !spec->non_selectable) ig_cmenu_register_(ctx);
    const char *src = (spec && spec->text) ? spec->text : "";
    size_t src_len = strlen(src);

    ig_str_buf_t out;
    ig_str_buf_init(&out, ctx->alloc);

    ig_text_span_t stack_spans[16];
    ig_text_span_t *spans = stack_spans;
    uint32_t span_count = 0u;
    uint32_t span_cap   = 16u;

    size_t i = 0u;
    while (i < src_len) {
        if (src[i] == '`') {
            if (i + 1u < src_len && src[i + 1u] == '`') {
                /* Escaped double backtick -> literal single backtick */
                (void)ig_str_buf_append(&out, "`", 1u);
                i += 2u;
                continue;
            }
            size_t close_pos = i + 1u;
            while (close_pos < src_len && src[close_pos] != '`') close_pos++;
            if (close_pos < src_len && close_pos > i + 1u) {
                const char *sym = src + i + 1u;
                uint32_t sym_len = (uint32_t)(close_pos - (i + 1u));
                uint32_t sp_start = (uint32_t)out.len;
                (void)ig_str_buf_append(&out, sym, sym_len);

                if (span_count >= span_cap) {
                    uint32_t ncap = span_cap * 2u;
                    ig_text_span_t *ns = NULL;
                    if (spans == stack_spans) {
                        ns = (ig_text_span_t *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)ncap * sizeof(ig_text_span_t));
                        if (ns) memcpy(ns, stack_spans, (size_t)span_count * sizeof(ig_text_span_t));
                    } else {
                        ns = (ig_text_span_t *)ig_mem_realloc(&ctx->alloc, spans, (size_t)ncap * sizeof(ig_text_span_t));
                    }
                    if (ns) {
                        spans    = ns;
                        span_cap = ncap;
                    }
                }
                if (span_count < span_cap) {
                    ig_text_span_t *sp = &spans[span_count++];
                    memset(sp, 0, sizeof(*sp));
                    sp->start     = sp_start;
                    sp->len       = sym_len;
                    sp->monospace = true;
                    float chip_rad = fmaxf(2.0f, roundf(ctx->tokens.rem_px * 0.18f));
                    uint32_t lid = (spec && spec->resolve_link)
                                 ? spec->resolve_link(sym, sym_len, spec->ud) : 0u;
                    if (lid != 0u) {
                        sp->fg_tok       = IG_TOK_ACCENT_FG;
                        sp->bg_tok       = IG_TOK_SURFACE_TINTED;
                        sp->bg_radius_px = chip_rad;
                        sp->underline    = true;
                        sp->link_id      = lid;
                    } else {
                        sp->fg_tok       = IG_TOK_FG_PRIMARY;
                        sp->bg_tok       = IG_TOK_SURFACE_CODE;
                        sp->bg_radius_px = chip_rad;
                    }
                }
                i = close_pos + 1u;
                continue;
            }
        }
        size_t plain_start = i;
        i++;
        while (i < src_len && src[i] != '`') i++;
        (void)ig_str_buf_append(&out, src + plain_start, i - plain_start);
    }

    ig_color_tok_t fg_tok = (spec && spec->fg_tok != IG_TOK_NONE) ? spec->fg_tok : IG_TOK_FG_SECONDARY;
    bool do_wrap = !(spec && spec->no_wrap);
    bool do_sel  = !(spec && spec->non_selectable);
    ig_node_t node = ig_build_text(ctx, ig_str_buf_cstr(&out), &(ig_text_t){
        .role           = spec ? spec->role : IG_TYPE_BODY,
        .fg_tok         = fg_tok,
        .wrap           = do_wrap,
        .selectable     = do_sel,
        .non_selectable = !do_sel,
        .align          = spec ? spec->align : IG_TEXT_LEFT,
    });
    if (!ig_node_is_null(node)) {
        if (span_count > 0u) {
            ig_node_set_text_spans(ctx, node, spans, span_count);
        }
        if (spec && spec->on_link_click) {
            ig_node_set_span_click(ctx, node, spec->on_link_click, spec->ud);
        }
        if (spec && spec->a11y_label && spec->a11y_label[0]) {
            ig_a11y_set_label(ctx, node, spec->a11y_label);
        }
    }

    if (spans != stack_spans) ig_mem_free(&ctx->alloc, spans);
    ig_str_buf_free(&out);
    ctx->build_last = node;
    return node;
}

