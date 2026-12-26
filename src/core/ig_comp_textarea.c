#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void ig_ta_cleanup(void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (!rt) return;
    if (rt->owns_doc && !ig_doc_is_null(rt->doc)) {
        ig_doc_destroy(rt->ctx, rt->doc);
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->placeholder);
    ig_mem_free(&a, rt->lines);
    ig_mem_free(&a, rt->slots);
}


static void ig_ta_doc_effect(ig_ctx_t *ctx, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ig_ta_sync_view(ctx, rt);
}

static void ig_ta_sig_effect(ig_ctx_t *ctx, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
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

static uint32_t ig_ta_hit_pos(ig_ctx_t *ctx, ig_ta_rt_t *rt, float world_x, float world_y) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float fpx    = rt->monospace ? tok->fs_code : tok->fs_body;
    float line_h = ig_ta_line_height(ctx, rt->box, fpx);
    float pad_x  = rem * 0.65f;
    float pad_y  = ceilf(rem * 0.45f);

    ig_rect_t br = ig_node_rect(ctx, rt->box);
    float sy = rt->scroll_y;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        sy = ctx->nodes.layout_out[bidx].scroll_y;
    }
    float lx = (world_x - br.x) - pad_x;
    float ly = (world_y - br.y) + sy - pad_y;
    int r_i = (int)floorf(ly / line_h);
    if (r_i < 0) r_i = 0;

    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);
    if (rt->line_count == 0u) {
        ig_ta_build_vlines(ctx, rt, ig_str_buf_cstr(&txt), (uint32_t)txt.len, fpx, rt->monospace, ig_ta_inner_wrap_w(ctx, rt));
    }
    uint32_t vrow = (uint32_t)r_i;
    if (vrow >= rt->line_count) vrow = rt->line_count - 1u;
    uint32_t pos = ig_ta_vrow_x_to_pos(ctx, rt, ig_str_buf_cstr(&txt), vrow, lx, fpx, rt->monospace);
    ig_str_buf_free(&txt);
    return pos;
}

static void ig_ta_on_down(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled || ev->button != 0u) return;
    ig_focus_set(ev->ctx, rt->box);
    ig_pointer_capture(ev->ctx, rt->box);
    rt->has_pref_x = false;
    uint32_t pos = ig_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    if (ev->click_count >= 3u)      ig_doc_select_line_at(ev->ctx, rt->doc, pos);
    else if (ev->click_count == 2u) ig_doc_select_word_at(ev->ctx, rt->doc, pos);
    else                            ig_doc_set_cursor(ev->ctx, rt->doc, pos, (ev->mods & IG_MOD_SHIFT) != 0u);
    ev->stop_propagation = true;
}

static void ig_ta_on_move(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled) return;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->box)) {
        uint32_t pos = ig_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
        ig_doc_set_cursor(ev->ctx, rt->doc, pos, true);
    }
}

static void ig_ta_on_up(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->box)) {
        ig_pointer_release(ev->ctx);
    }
}

static void ig_ta_on_dbl(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled) return;
    uint32_t pos = ig_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    ig_doc_select_word_at(ev->ctx, rt->doc, pos);
}

static void ig_ta_on_triple(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled) return;
    uint32_t pos = ig_ta_hit_pos(ev->ctx, rt, ev->x, ev->y);
    ig_doc_select_line_at(ev->ctx, rt->doc, pos);
}

static void ig_ta_move_vert(ig_ctx_t *ctx, ig_ta_rt_t *rt, int delta_rows, bool extend_sel) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = rt->monospace ? tok->fs_code : tok->fs_body;
    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);
    if (rt->line_count == 0u) {
        ig_ta_build_vlines(ctx, rt, ig_str_buf_cstr(&txt), (uint32_t)txt.len, fpx, rt->monospace, ig_ta_inner_wrap_w(ctx, rt));
    }
    uint32_t cur  = ig_doc_cursor(ctx, rt->doc);
    uint32_t vrow = ig_ta_pos_to_vrow(rt, cur);
    const char *s = ig_str_buf_cstr(&txt);
    if (!rt->has_pref_x) {
        const ig_ta_vline_t *vl = &rt->lines[vrow];
        uint32_t off = (cur > vl->byte_start)
                     ? ((cur <= vl->byte_end) ? (cur - vl->byte_start) : (vl->byte_end - vl->byte_start))
                     : 0u;
        rt->pref_x = (off > 0u) ? ig_measure_advance_px(ctx, s + vl->byte_start, off, fpx, rt->monospace) : 0.0f;
        rt->has_pref_x = true;
    }
    int target = (int)vrow + delta_rows;
    uint32_t new_pos;
    if (target < 0) {
        new_pos = 0u;
    } else if ((uint32_t)target >= rt->line_count) {
        new_pos = (uint32_t)txt.len;
    } else {
        new_pos = ig_ta_vrow_x_to_pos(ctx, rt, s, (uint32_t)target, rt->pref_x, fpx, rt->monospace);
    }
    ig_doc_set_cursor(ctx, rt->doc, new_pos, extend_sel);
    ig_str_buf_free(&txt);
}

static void ig_ta_on_key(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled) return;
    ig_node_t box = rt->box;
    ig_doc_t  doc = rt->doc;
    ig_text_change_fn on_change = rt->on_change;
    ig_text_change_fn on_submit = rt->on_submit;
    void *cb_ud = rt->ud;
    bool shift   = (ev->mods & IG_MOD_SHIFT) != 0u;
    bool ctrl    = (ev->mods & IG_MOD_CTRL)  != 0u;
    bool alt     = (ev->mods & IG_MOD_ALT)   != 0u;
    bool super   = (ev->mods & IG_MOD_SUPER) != 0u;
    bool primary = ctrl || super;
    uint32_t k = ev->key;
    uint32_t ch = (k >= IG_KEY_CHAR) ? (k - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    if (k == IG_KEY_ESCAPE) {
        ig_doc_clear_preedit(ev->ctx, doc);
        ig_focus_clear(ev->ctx);
        ev->prevent_default = true;
        return;
    }
    if (k == IG_KEY_ENTER) {
        bool do_submit = rt->submit_on_enter ? (!shift) : primary;
        if (do_submit) {
            ev->prevent_default = true;
            if (on_submit) on_submit(ev->ctx, doc, cb_ud);
            return;
        }
        if (!rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (ig_doc_insert_at_cursor(ev->ctx, doc, "\n", 1u, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) {
                on_change(ev->ctx, doc, cb_ud);
            }
        }
        return;
    }
    if (primary && !alt) {
        if (ch == 'a') { rt->has_pref_x = false; ig_doc_select_all(ev->ctx, doc); ev->prevent_default = true; return; }
        if (ch == 'c') { (void)ig_doc_copy(ev->ctx, doc); ev->prevent_default = true; return; }
        if (ch == 'x' && !rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (ig_doc_cut(ev->ctx, doc, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
            return;
        }
        if (ch == 'v' && !rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (ig_doc_paste(ev->ctx, doc, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
            return;
        }
        if (ch == 'z' && !rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            bool ok = shift ? ig_doc_redo(ev->ctx, doc) : ig_doc_undo(ev->ctx, doc);
            if (ok && on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
            return;
        }
        if (ch == 'y' && !rt->read_only) {
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (ig_doc_redo(ev->ctx, doc) &&
                on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
            return;
        }
    }

    switch (k) {
        case IG_KEY_LEFT:
            rt->has_pref_x = false;
            if (super && !ctrl && !alt) {
                if (rt->line_count == 0u) ig_doc_move_home(ev->ctx, doc, false, shift);
                else {
                    uint32_t vr = ig_ta_pos_to_vrow(rt, ig_doc_cursor(ev->ctx, doc));
                    ig_doc_set_cursor(ev->ctx, doc, rt->lines[vr].byte_start, shift);
                }
            } else {
                ig_doc_move_left(ev->ctx, doc, ctrl || alt, shift);
            }
            ev->prevent_default = true;
            return;
        case IG_KEY_RIGHT:
            rt->has_pref_x = false;
            if (super && !ctrl && !alt) {
                if (rt->line_count == 0u) ig_doc_move_end(ev->ctx, doc, false, shift);
                else {
                    uint32_t vr = ig_ta_pos_to_vrow(rt, ig_doc_cursor(ev->ctx, doc));
                    ig_doc_set_cursor(ev->ctx, doc, rt->lines[vr].byte_end, shift);
                }
            } else {
                ig_doc_move_right(ev->ctx, doc, ctrl || alt, shift);
            }
            ev->prevent_default = true;
            return;
        case IG_KEY_UP:
            if (super && !ctrl && !alt) { rt->has_pref_x = false; ig_doc_move_home(ev->ctx, doc, true, shift); }
            else                        ig_ta_move_vert(ev->ctx, rt, -1, shift);
            ev->prevent_default = true;
            return;
        case IG_KEY_DOWN:
            if (super && !ctrl && !alt) { rt->has_pref_x = false; ig_doc_move_end(ev->ctx, doc, true, shift); }
            else                        ig_ta_move_vert(ev->ctx, rt, 1, shift);
            ev->prevent_default = true;
            return;
        case IG_KEY_PAGE_UP:
            ig_ta_move_vert(ev->ctx, rt, -(int)(rt->max_rows > 1u ? (rt->max_rows - 1u) : 1u), shift);
            ev->prevent_default = true;
            return;
        case IG_KEY_PAGE_DOWN:
            ig_ta_move_vert(ev->ctx, rt, (int)(rt->max_rows > 1u ? (rt->max_rows - 1u) : 1u), shift);
            ev->prevent_default = true;
            return;
        case IG_KEY_HOME:
            rt->has_pref_x = false;
            if (primary || rt->line_count == 0u) {
                ig_doc_move_home(ev->ctx, doc, primary, shift);
            } else {
                uint32_t vr = ig_ta_pos_to_vrow(rt, ig_doc_cursor(ev->ctx, doc));
                ig_doc_set_cursor(ev->ctx, doc, rt->lines[vr].byte_start, shift);
            }
            ev->prevent_default = true;
            return;
        case IG_KEY_END:
            rt->has_pref_x = false;
            if (primary || rt->line_count == 0u) {
                ig_doc_move_end(ev->ctx, doc, primary, shift);
            } else {
                uint32_t vr = ig_ta_pos_to_vrow(rt, ig_doc_cursor(ev->ctx, doc));
                ig_doc_set_cursor(ev->ctx, doc, rt->lines[vr].byte_end, shift);
            }
            ev->prevent_default = true;
            return;
        case IG_KEY_BACKSPACE:
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (!rt->read_only && ig_doc_backspace(ev->ctx, doc, ctrl || alt, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) {
                on_change(ev->ctx, doc, cb_ud);
            }
            return;
        case IG_KEY_DELETE:
            rt->has_pref_x = false;
            ev->prevent_default = true;
            if (!rt->read_only && ig_doc_delete_forward(ev->ctx, doc, ctrl || alt, ev->time_ms) &&
                on_change && ig_node_is_alive(ev->ctx, box)) {
                on_change(ev->ctx, doc, cb_ud);
            }
            return;
        default:
            /* Leave Tab unhandled so WCAG 2.1.2 keyboard navigation moves cleanly to sibling controls */
            return;
    }
}

static void ig_ta_on_text(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled || rt->read_only || !ev->text[0]) return;
    ig_node_t box = rt->box;
    ig_doc_t  doc = rt->doc;
    ig_text_change_fn on_change = rt->on_change;
    void *cb_ud = rt->ud;
    rt->has_pref_x = false;
    ig_str_buf_t norm;
    ig_str_buf_init(&norm, ev->ctx->alloc);
    for (size_t i = 0u; ev->text[i] != '\0'; i++) {
        if (ev->text[i] == '\r') {
            if (ev->text[i + 1u] != '\n') (void)ig_str_buf_append(&norm, "\n", 1u);
        } else {
            (void)ig_str_buf_append(&norm, &ev->text[i], 1u);
        }
    }
    if (norm.len > 0u) {
        ig_doc_commit_preedit(ev->ctx, doc, ig_str_buf_cstr(&norm), ev->time_ms);
        ev->prevent_default = true;
        if (on_change && ig_node_is_alive(ev->ctx, box)) on_change(ev->ctx, doc, cb_ud);
    }
    ig_str_buf_free(&norm);
}

static void ig_ta_on_ime(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (rt->disabled || rt->read_only) return;
    if (ev->type == IG_EV_IME_DELETE_SURROUNDING) {
        ig_node_t box = rt->box;
        ig_doc_t  doc = rt->doc;
        ig_text_change_fn on_change = rt->on_change;
        void *cb_ud = rt->ud;
        rt->has_pref_x = false;
        if (ig_doc_delete_surrounding(ev->ctx, doc, ev->ime_del_before, ev->ime_del_after, ev->time_ms) &&
            on_change && ig_node_is_alive(ev->ctx, box)) {
            on_change(ev->ctx, doc, cb_ud);
        }
    } else {
        ig_doc_set_preedit(ev->ctx, rt->doc, ev->ime_preedit, ev->ime_cursor);
    }
    ev->prevent_default = true;
}

static void ig_ta_on_context_menu(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (!rt || rt->disabled || ev->prevent_default) return;
    ig_focus_set(ev->ctx, rt->box);
    if (ig_default_context_menu_for_doc(ev->ctx, ev->win, ev->x, ev->y, rt->doc,
                                        rt->read_only, rt->on_change, rt->ud)) {
        ev->prevent_default = true;
    }
}

static void ig_ta_on_focus_blur(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (ev->type == IG_EV_BLUR) ig_doc_clear_preedit(ev->ctx, rt->doc);
    ig_ta_sync_view(ev->ctx, rt);
}

static void ig_ta_on_hover(ig_ev_t *ev, void *ud) {
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    rt->hovered = (ev->type == IG_EV_POINTER_ENTER);
    ig_ta_sync_border(ev->ctx, rt);
}

static void ig_ta_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ud;
    if (!rt || rt->in_layout_sync) return;
    float nw = ig_ta_inner_wrap_w(ctx, rt);
    float dpi = ig_node_dpi_scale(ctx, rt->box);
    if (fabsf(dpi - rt->last_dpi) > 0.005f ||
        fabsf(nw - rt->last_wrap_w) > 0.5f || fabsf(rect.h - rt->last_box_h) > 0.5f) {
        rt->in_layout_sync = true;
        ig_ta_sync_view(ctx, rt);
        rt->in_layout_sync = false;
    }
}

ig_node_t ig_build_textarea(ig_ctx_t *ctx, const ig_textarea_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    uint32_t min_rows = (spec && spec->min_rows > 0u) ? spec->min_rows : 3u;
    uint32_t max_rows = (spec && spec->max_rows >= min_rows) ? spec->max_rows
                      : (min_rows > 6u ? min_rows : 6u);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    bool  mono   = spec ? spec->monospace : false;
    float fpx    = mono ? tok->fs_code : tok->fs_body;
    float line_h = ig_ta_line_height(ctx, IG_NODE_NULL, fpx);
    float pad_y  = ceilf(rem * 0.45f);

    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir           = IG_DIR_COL,
            .pad           = ig_pad_xy_rem(0.65f, 0.45f),
            .w             = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .min_h         = ig_px((float)min_rows * line_h + pad_y * 2.0f),
            .max_h         = ig_px((float)max_rows * line_h + pad_y * 2.0f),
            .scroll_y      = true,
            .clip_overflow = true,
            .auto_gutter   = true,
        },
        .style = {
            .bg_tok     = IG_TOK_SURFACE_BASE,
            .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w   = 1.0f,
            .radius_rem = 0.40f,
            .opacity    = (spec && spec->disabled) ? 0.55f : 1.0f,
        },
        .role       = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label
                    : ((spec && spec->placeholder) ? spec->placeholder : "Multiline text input"),
    });
    if (ig_node_is_null(box)) return box;

    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        ctx->nodes.style_hot[bidx].cursor = (uint8_t)((spec && spec->disabled)
                                          ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_TEXT);
        ctx->nodes.style_hot[bidx].flags |= IG_SH_FOCUS_RING;
    }
    ig_a11y_set_states(ctx, box, IG_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) ig_a11y_set_states(ctx, box, IG_A11Y_STATE_DISABLED, true);

    /* Allocate runtime state via ig_scope_alloc and register cleanup AFTER so LIFO frees sub-arrays first */
    ig_ta_rt_t *rt = (ig_ta_rt_t *)ig_scope_alloc(ctx, sizeof(ig_ta_rt_t));
    if (!rt) return box;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->owner_scope     = ig_scope_current(ctx);
    rt->box             = box;
    rt->value_sig       = spec ? spec->value_sig : IG_SIG_NULL;
    rt->min_rows        = min_rows;
    rt->max_rows        = max_rows;
    rt->monospace       = mono;
    rt->disabled        = spec ? spec->disabled : false;
    rt->read_only       = spec ? spec->read_only : false;
    rt->submit_on_enter = spec ? spec->submit_on_enter : false;
    rt->on_change       = spec ? spec->on_change : NULL;
    rt->on_submit       = spec ? spec->on_submit : NULL;
    rt->ud              = spec ? spec->ud : NULL;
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

    rt->canvas_box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_px((float)min_rows * line_h), .no_shrink = true },
    });
    ig_node_set_pointer_events(ctx, rt->canvas_box, IG_PE_NONE);

    ig_builder_push(ctx, rt->canvas_box);

    rt->ph_node = ig_build_text(ctx, rt->placeholder ? rt->placeholder : "", &(ig_text_t){
        .role           = mono ? IG_TYPE_CODE : IG_TYPE_BODY,
        .fg_tok         = IG_TOK_FG_TERTIARY,
        .wrap           = true,
        .non_selectable = true,
    });
    ig_node_set_text_dyn_flag(ctx, rt->ph_node, IG_TEXT_DYN_PLACEHOLDER, true);
    ig_node_set_pointer_events(ctx, rt->ph_node, IG_PE_NONE);
    {
        ig_layout_in_t pli = *ig_node_get_layout(ctx, rt->ph_node);
        pli.pos     = IG_POS_ABSOLUTE;
        pli.inset_x = ig_px(0.0f);
        pli.inset_y = ig_px(0.0f);
        pli.width   = ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->ph_node, &pli);
    }

    rt->caret_node = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, rt->canvas_box, rt->caret_node);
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

    ig_builder_pop(ctx); /* canvas_box */
    ig_builder_pop(ctx); /* box */

    ig_on_cleanup(ctx, ig_ta_cleanup, rt);
    ig_effect_create(ctx, ig_ta_doc_effect, rt);
    if (!ig_sig_is_null(rt->value_sig)) {
        ig_effect_create(ctx, ig_ta_sig_effect, rt);
    }

    ig_node_on(ctx, box, IG_EV_POINTER_DOWN,  false, ig_ta_on_down,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_MOVE,  false, ig_ta_on_move,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_UP,     false, ig_ta_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_POINTER_CANCEL, false, ig_ta_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_DBLCLICK,       false, ig_ta_on_dbl,        rt);
    ig_node_on(ctx, box, IG_EV_TRIPLECLICK,   false, ig_ta_on_triple,     rt);
    ig_node_on(ctx, box, IG_EV_KEY_DOWN,      false, ig_ta_on_key,        rt);
    ig_node_on(ctx, box, IG_EV_TEXT_INPUT,    false, ig_ta_on_text,       rt);
    ig_node_on(ctx, box, IG_EV_IME_PREEDIT,   false, ig_ta_on_ime,        rt);
    ig_node_on(ctx, box, IG_EV_IME_DELETE_SURROUNDING, false, ig_ta_on_ime, rt);
    ig_node_on(ctx, box, IG_EV_FOCUS,         false, ig_ta_on_focus_blur, rt);
    ig_node_on(ctx, box, IG_EV_BLUR,          false, ig_ta_on_focus_blur, rt);
    ig_node_on(ctx, box, IG_EV_POINTER_ENTER, false, ig_ta_on_hover,        rt);
    ig_node_on(ctx, box, IG_EV_POINTER_LEAVE, false, ig_ta_on_hover,        rt);
    ig_node_on(ctx, box, IG_EV_CONTEXT_MENU,  false, ig_ta_on_context_menu, rt);
    ig_node_on_layout(ctx, box, ig_ta_on_layout, rt);

    ctx->build_last = box;
    return box;
}
