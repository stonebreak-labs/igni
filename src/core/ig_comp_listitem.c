#include "ig_comp_internal.h"

#include <math.h>
#include <string.h>

/* ==================== 1. Rich Multi-Slot List Item (IG_LIST_ITEM) ==================== */

typedef struct {
    ig_node_t       row;
    ig_selection_t *selection;
    ig_sig_t        selected_sig;
    ig_sig_t        active_bool_sig;
    uint64_t        item_key;
    uint32_t        item_index;
    ig_sig_t        index_sig;
    uint32_t        total_count;
    ig_sig_t        total_count_sig;
    ig_sel_key_fn   key_at;
    void           *key_at_ud;
    ig_ev_fn        on_click;
    ig_ev_fn        on_double_click;
    ig_ev_fn        on_right_click;
    void           *ud;
    ig_sig_t        disabled_sig;
    bool            base_disabled;
    bool            is_disabled;
    bool            is_interactive;
} ig_li_rt_t;

static bool ig_li_role_is_nested_ctrl(ig_a11y_role_t role) {
    switch (role) {
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
        case IG_A11Y_ROLE_SLIDER:
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_COMBOBOX:
        case IG_A11Y_ROLE_LINK:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_MENUITEM:
            return true;
        default:
            return false;
    }
}

static bool ig_li_target_is_nested_interactive(const ig_ctx_t *ctx, ig_node_t target, ig_node_t row) {
    ig_node_t cur = target;
    int guard = 0;
    while (!ig_node_is_null(cur) && !ig_node_eq(cur, row) && guard++ < 64) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, cur, &idx)) {
            if (ig_li_role_is_nested_ctrl(ig_node_a11y_role(ctx, idx))) return true;
            if ((ctx->nodes.style_hot[idx].flags & IG_SH_INTERACTIVE) != 0u) return true;
            if ((ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_FOCUSABLE) != 0u) return true;
        }
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static void ig_li_sel_effect(ig_ctx_t *ctx, void *ud) {
    ig_li_rt_t *rt = (ig_li_rt_t *)ud;
    if (!rt || !rt->selection || !ig_node_is_alive(ctx, rt->row)) return;
    (void)ig_sig_get_i32(ctx, ig_selection_version_sig(rt->selection));
    bool on = ig_selection_contains(rt->selection, rt->item_key);
    if (!ig_sig_is_null(rt->selected_sig)) {
        on = on || ig_sig_get_bool(ctx, rt->selected_sig);
    }
    ig_sig_set_bool(ctx, rt->active_bool_sig, on);
}

static void ig_li_disabled_effect(ig_ctx_t *ctx, void *ud) {
    ig_li_rt_t *rt = (ig_li_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->row)) return;
    bool dis = rt->base_disabled;
    if (!ig_sig_is_null(rt->disabled_sig)) {
        dis = dis || ig_sig_get_bool(ctx, rt->disabled_sig);
    }
    rt->is_disabled = dis;
    ig_a11y_set_states(ctx, rt->row, IG_A11Y_STATE_DISABLED, dis);
    ig_a11y_set_states(ctx, rt->row, IG_A11Y_STATE_FOCUSABLE, rt->is_interactive && !dis);
    uint32_t ridx = 0u;
    if (ig_node_resolve(ctx, rt->row, &ridx)) {
        ctx->nodes.style_hot[ridx].opacity = dis ? 0.55f : 1.0f;
        ctx->nodes.style_hot[ridx].cursor  = (uint8_t)(dis ? IG_CURSOR_NOT_ALLOWED
                                             : (rt->is_interactive ? IG_CURSOR_POINTER : IG_CURSOR_INHERIT));
        ig_node_mark_dirty(ctx, rt->row, IG_DIRTY_PAINT);
    }
}

static void ig_li_on_click(ig_ev_t *ev, void *ud) {
    ig_li_rt_t *rt = (ig_li_rt_t *)ud;
    if (!rt || rt->is_disabled || ev->prevent_default) return;
    if (ig_li_target_is_nested_interactive(ev->ctx, ev->target, rt->row)) return;

    ig_ctx_t       *ctx    = ev->ctx;
    ig_node_t       row    = rt->row;
    ig_selection_t *sel    = rt->selection;
    uint64_t        key    = rt->item_key;
    uint32_t        idx    = rt->item_index;
    uint32_t        tot    = rt->total_count;
    ig_sel_key_fn   key_at = rt->key_at;
    void           *key_ud = rt->key_at_ud ? rt->key_at_ud : rt->ud;
    ig_ev_fn        cb     = rt->on_click;
    void           *cb_ud  = rt->ud;
    uint32_t        mods   = ev->mods;

    if (!ig_sig_is_null(rt->index_sig)) {
        int32_t iv = ig_sig_get_i32(ctx, rt->index_sig);
        if (iv >= 0) idx = (uint32_t)iv;
    }
    if (!ig_sig_is_null(rt->total_count_sig)) {
        int32_t tv = ig_sig_get_i32(ctx, rt->total_count_sig);
        if (tv > 0) tot = (uint32_t)tv;
    }

    if (sel) {
        if (tot == 0u) {
            uint32_t max_i = idx;
            int32_t anc = ig_selection_anchor_index(sel);
            if (anc > 0 && (uint32_t)anc > max_i) max_i = (uint32_t)anc;
            tot = max_i + 1u;
        }
        ig_selection_handle_click(sel, idx, key, tot, key_at, key_ud, mods);
    }
    if (cb && ig_node_is_alive(ctx, row)) {
        cb(ev, cb_ud);
    }
}

static void ig_li_on_dblclick(ig_ev_t *ev, void *ud) {
    ig_li_rt_t *rt = (ig_li_rt_t *)ud;
    if (!rt || rt->is_disabled || ev->prevent_default) return;
    if (ig_li_target_is_nested_interactive(ev->ctx, ev->target, rt->row)) return;
    ig_ev_fn cb    = rt->on_double_click;
    void    *cb_ud = rt->ud;
    if (cb) cb(ev, cb_ud);
}

static void ig_li_on_right_click(ig_ev_t *ev, void *ud) {
    ig_li_rt_t *rt = (ig_li_rt_t *)ud;
    if (!rt || rt->is_disabled || ev->prevent_default) return;
    if (ig_li_target_is_nested_interactive(ev->ctx, ev->target, rt->row)) return;
    ig_ev_fn cb    = rt->on_right_click;
    void    *cb_ud = rt->ud;
    if (cb) {
        cb(ev, cb_ud);
        ev->prevent_default = true;
    }
}

static void ig_li_set_shrink_zero(ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, node, &idx)) {
        ctx->nodes.layout_hot[idx].flex_shrink = 0.0f;
    }
}

static void ig_li_set_text_flex_bound(ig_ctx_t *ctx, ig_node_t txt) {
    if (ig_node_is_null(txt)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, txt);
    li.width       = ig_pct(100.0f);
    li.min_w       = ig_px(0.0f);
    li.flex_shrink = 1.0f;
    ig_node_set_layout(ctx, txt, &li);
}

static void ig_li_mount_leading(ig_ctx_t *ctx, const ig_list_item_t *spec) {
    if (!spec) return;
    if (spec->mount_leading) {
        ig_node_t slot = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .no_shrink = true },
        });
        if (!ig_node_is_null(slot)) {
            ig_builder_push(ctx, slot);
            spec->mount_leading(ctx, spec->ud);
            ig_builder_pop(ctx);
        }
        return;
    }
    if (!ig_image_is_null(spec->leading_image) || !ig_sig_is_null(spec->leading_image_sig)) {
        float sz  = (spec->leading_size_rem > 0.0f) ? spec->leading_size_rem
                  : (spec->compact ? 1.55f : 2.0f);
        float rad = (spec->leading_radius_rem > 0.0f) ? spec->leading_radius_rem : 0.35f;
        ig_node_t img = ig_build_image(ctx, spec->leading_image, &(ig_image_spec_t){
            .image_sig  = spec->leading_image_sig,
            .w          = ig_rem(sz),
            .h          = ig_rem(sz),
            .radius_rem = rad,
            .fit        = IG_FIT_COVER,
            .decorative = true,
        });
        ig_li_set_shrink_zero(ctx, img);
        return;
    }
    if (spec->leading_icon != IG_ICON_NONE || !ig_sig_is_null(spec->leading_icon_sig)) {
        ig_icon_t ic = !ig_sig_is_null(spec->leading_icon_sig)
                     ? (ig_icon_t)ig_sig_get_i32(ctx, spec->leading_icon_sig)
                     : spec->leading_icon;
        float sz = (spec->leading_size_rem > 0.0f) ? spec->leading_size_rem : 1.05f;
        ig_color_tok_t tok = (spec->leading_icon_tok != IG_TOK_NONE)
                           ? spec->leading_icon_tok : IG_TOK_FG_SECONDARY;
        ig_node_t ic_node = ig_build_icon(ctx, ic, &(ig_icon_spec_t){
            .size_rem = sz,
            .fg_tok   = tok,
        });
        if (!ig_sig_is_null(spec->leading_icon_sig)) {
            ig_bind_icon(ctx, ic_node, spec->leading_icon_sig);
        }
        ig_li_set_shrink_zero(ctx, ic_node);
    }
}

static void ig_li_mount_body(ig_ctx_t *ctx, const ig_list_item_t *spec) {
    ig_node_t body = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir   = IG_DIR_COL,
            .w     = ig_grow(1.0f),
            .min_w = ig_px(0.0f),
            .gap   = ig_rem(0.10f),
        },
    });
    if (ig_node_is_null(body)) return;

    ig_builder_push(ctx, body);
    ig_text_t tspec = {
        .role           = IG_TYPE_BODY,
        .fg_tok         = IG_TOK_FG_PRIMARY,
        .wrap           = (spec && spec->wrap_title),
        .max_lines      = (spec && spec->wrap_title)
                        ? (spec->max_lines > 0u ? spec->max_lines : 2u) : 0u,
        .overflow       = (spec && spec->wrap_title) ? IG_TEXT_OVERFLOW_DEFAULT : IG_TEXT_ELLIPSIS,
        .non_selectable = true,
    };
    ig_node_t tnode = (spec && !ig_sig_is_null(spec->title_sig))
                    ? ig_build_text_bind(ctx, spec->title_sig, &tspec)
                    : ig_build_text(ctx, (spec && spec->title) ? spec->title : "", &tspec);
    ig_li_set_text_flex_bound(ctx, tnode);

    bool has_sub = spec && ((spec->subtitle && spec->subtitle[0]) || !ig_sig_is_null(spec->subtitle_sig));
    if (has_sub) {
        bool sub_wrap = (spec->subtitle_max_lines > 0u);
        ig_text_t sspec = {
            .role           = IG_TYPE_SMALL,
            .fg_tok         = IG_TOK_FG_SECONDARY,
            .wrap           = sub_wrap,
            .max_lines      = sub_wrap ? spec->subtitle_max_lines : 0u,
            .overflow       = sub_wrap ? IG_TEXT_OVERFLOW_DEFAULT : IG_TEXT_ELLIPSIS,
            .non_selectable = true,
        };
        ig_node_t snode = !ig_sig_is_null(spec->subtitle_sig)
                        ? ig_build_text_bind(ctx, spec->subtitle_sig, &sspec)
                        : ig_build_text(ctx, spec->subtitle ? spec->subtitle : "", &sspec);
        ig_li_set_text_flex_bound(ctx, snode);
    }
    ig_builder_pop(ctx);
}

ig_node_t ig_build_list_item(ig_ctx_t *ctx, const ig_list_item_t *spec) {
    if (!ctx) return IG_NODE_NULL;

    bool compact  = spec ? spec->compact : false;
    bool has_menu = spec && spec->menu_items && spec->menu_count > 0u;
    bool has_sel  = spec && (spec->selection != NULL || !ig_sig_is_null(spec->selected_sig));
    bool is_inter = spec && (spec->on_click != NULL || spec->on_double_click != NULL ||
                             spec->on_right_click != NULL || has_menu || has_sel ||
                             spec->hover_bg_tok != IG_TOK_NONE || spec->press_bg_tok != IG_TOK_NONE);

    ig_len_t min_target_px = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum target */
    ig_node_t row = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir     = IG_DIR_ROW,
            .align_y = IG_CENTER,
            .w       = ig_pct(100.0f),
            .min_w   = ig_px(0.0f),
            .min_h   = compact ? min_target_px : ig_rem(2.50f),
            .pad     = compact ? ig_pad_xy_rem(0.55f, 0.22f) : ig_pad_xy_rem(0.75f, 0.42f),
            .gap     = compact ? ig_rem(0.50f) : ig_rem(0.65f),
        },
        .style = {
            .radius_rem = 0.45f,
        },
        .role       = (spec && spec->role != IG_A11Y_ROLE_NONE) ? spec->role : IG_A11Y_ROLE_LISTITEM,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label
                    : ((spec && spec->title) ? spec->title : NULL),
    });
    if (ig_node_is_null(row)) return row;

    ig_li_rt_t *rt = (ig_li_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_li_rt_t));
    if (rt && spec) {
        rt->row             = row;
        rt->selection       = spec->selection;
        rt->selected_sig    = spec->selected_sig;
        rt->item_key        = spec->item_key;
        rt->item_index      = spec->item_index;
        rt->index_sig       = spec->index_sig;
        rt->total_count     = spec->total_count;
        rt->total_count_sig = spec->total_count_sig;
        rt->key_at          = spec->key_at;
        rt->key_at_ud       = spec->key_at_ud;
        rt->on_click        = spec->on_click;
        rt->on_double_click = spec->on_double_click;
        rt->on_right_click  = spec->on_right_click;
        rt->ud              = spec->ud;
        rt->disabled_sig    = spec->disabled_sig;
        rt->base_disabled   = spec->disabled;
        rt->is_disabled     = spec->disabled;
        rt->is_interactive  = is_inter;

        ig_sig_t eff_active = spec->selected_sig;
        if (spec->selection) {
            bool init_on = ig_selection_contains(spec->selection, spec->item_key);
            if (!ig_sig_is_null(spec->selected_sig)) {
                init_on = init_on || ig_sig_get_bool(ctx, spec->selected_sig);
            }
            rt->active_bool_sig = ig_sig_bool(ctx, init_on);
            eff_active          = rt->active_bool_sig;
            ig_effect_create(ctx, ig_li_sel_effect, rt);
        }

        if (is_inter) {
            ig_interactive_cfg_t ic = {
                .interactive     = true,
                .on_click        = (spec->on_click || spec->selection) ? ig_li_on_click : NULL,
                .on_double_click = spec->on_double_click ? ig_li_on_dblclick : NULL,
                .on_right_click  = NULL,
                .ud              = rt,
                .menu_items      = spec->menu_items,
                .menu_count      = spec->menu_count,
                .active_sig      = eff_active,
                .hover_bg_tok    = spec->hover_bg_tok,
                .press_bg_tok    = spec->press_bg_tok,
                .explicit_cursor = false,
            };
            ig_interactive_attach(ctx, row, &ic);
        } else if (spec->trailing_on_hover) {
            uint32_t ridx = 0u;
            if (ig_node_resolve(ctx, row, &ridx)) {
                ctx->nodes.style_hot[ridx].flags |= IG_SH_INTERACTIVE;
            }
        }

        if (spec->on_right_click) {
            ig_node_on(ctx, row, IG_EV_CONTEXT_MENU, false, ig_li_on_right_click, rt);
        }
        if (spec->tooltip && spec->tooltip[0]) {
            ig_build_attach_tooltip_(ctx, row, spec->tooltip);
        }
        if (has_menu) {
            ig_build_attach_menu_(ctx, row, spec->menu_items, spec->menu_count);
        }
        if (spec->disabled || !ig_sig_is_null(spec->disabled_sig)) {
            ig_effect_create(ctx, ig_li_disabled_effect, rt);
        }
    }

    ig_builder_push(ctx, row);
    ig_li_mount_leading(ctx, spec);
    ig_li_mount_body(ctx, spec);

    if (spec && ((spec->meta && spec->meta[0]) || !ig_sig_is_null(spec->meta_sig))) {
        ig_text_t mspec = {
            .role           = IG_TYPE_SMALL,
            .fg_tok         = IG_TOK_FG_SECONDARY,
            .align          = IG_TEXT_RIGHT,
            .overflow       = IG_TEXT_ELLIPSIS,
            .no_shrink      = true,
            .non_selectable = true,
        };
        ig_node_t mnode = !ig_sig_is_null(spec->meta_sig)
                        ? ig_build_text_bind(ctx, spec->meta_sig, &mspec)
                        : ig_build_text(ctx, spec->meta, &mspec);
        if (!ig_node_is_null(mnode)) {
            ig_layout_in_t mli = *ig_node_get_layout(ctx, mnode);
            mli.max_w = ig_pct(38.0f);
            mli.min_w = ig_px(0.0f);
            ig_node_set_layout(ctx, mnode, &mli);
        }
    }

    if (spec && spec->mount_trailing) {
        ig_node_t trail = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir       = IG_DIR_ROW,
                .align_y   = IG_CENTER,
                .gap       = ig_rem(0.25f),
                .no_shrink = true,
            },
            .style = {
                .show_on_parent_hover = spec->trailing_on_hover,
            },
        });
        if (!ig_node_is_null(trail)) {
            ig_builder_push(ctx, trail);
            spec->mount_trailing(ctx, spec->ud);
            ig_builder_pop(ctx);
        }
    }

    ig_builder_pop(ctx);
    ctx->build_last = row;
    return row;
}

/* ==================== 2. Inline Click / F2 / Enter to Rename (IG_INLINE_EDIT) ==================== */

typedef struct {
    ig_alloc_t               alloc;
    ig_ctx_t                *ctx;
    ig_node_t                root;
    ig_node_t                display_node;
    ig_node_t                display_txt;
    ig_node_t                input_node;
    ig_doc_t                 doc;
    ig_sig_t                 value_sig;
    ig_sig_t                 disabled_sig;
    ig_type_role_t           role;
    char                    *current_text;
    char                    *pre_edit;
    char                    *placeholder;
    bool                     activate_on_single_click;
    bool                     select_all_on_edit;
    bool                     allow_empty;
    bool                     base_disabled;
    bool                     is_disabled;
    bool                     editing;
    bool                     hovered;
    bool                     ovl_counted;
    ig_inline_edit_commit_fn on_commit;
    ig_inline_edit_cancel_fn on_cancel;
    void                    *ud;
} ig_ie_rt_t;

static void ig_ie_set_str_copy(const ig_alloc_t *alloc, char **dst, const char *src) {
    ig_mem_free(alloc, *dst);
    *dst = ig_strdup_alloc(alloc, src ? src : "");
}

static bool ig_ie_is_ascii_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void ig_ie_sync_display(ig_ctx_t *ctx, ig_ie_rt_t *rt) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->display_txt)) return;
    const char *cur = rt->current_text ? rt->current_text : "";
    bool empty = (cur[0] == '\0');
    const char *shown = empty ? (rt->placeholder ? rt->placeholder : "") : cur;
    ig_node_set_text(ctx, rt->display_txt, shown);
    ig_node_set_text_dyn_flag(ctx, rt->display_txt, IG_TEXT_DYN_PLACEHOLDER, empty);
    ig_node_set_text_style(ctx, rt->display_txt, rt->role,
                           empty ? IG_TOK_FG_TERTIARY : IG_TOK_FG_PRIMARY,
                           ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
    ig_a11y_set_value_str(ctx, rt->display_node, cur);
}

static void ig_ie_apply_hover_bg(ig_ctx_t *ctx, ig_ie_rt_t *rt) {
    uint32_t didx = 0u;
    if (!ctx || !rt || !ig_node_resolve(ctx, rt->display_node, &didx)) return;
    if (rt->hovered && !rt->is_disabled) {
        ig_node_set_bg_tok(ctx, rt->display_node, IG_TOK_SURFACE_HOVER);
    } else {
        ctx->nodes.style_hot[didx].bg_kind = (uint8_t)IG_BG_NONE;
        ctx->nodes.style_hot[didx].bg_tok  = (uint8_t)IG_TOK_NONE;
        ig_node_mark_dirty(ctx, rt->display_node, IG_DIRTY_PAINT);
    }
}

static void ig_ie_begin_edit(ig_ctx_t *ctx, ig_ie_rt_t *rt) {
    if (!ctx || !rt || rt->editing || rt->is_disabled) return;
    if (!ig_node_is_alive(ctx, rt->root) || !ig_node_is_alive(ctx, rt->input_node)) return;

    const char *cur = rt->current_text ? rt->current_text : "";
    if (!ig_sig_is_null(rt->value_sig)) {
        const char *sv = ig_sig_get_str(ctx, rt->value_sig);
        if (sv) {
            cur = sv;
            ig_ie_set_str_copy(&rt->alloc, &rt->current_text, sv);
        }
    }
    ig_ie_set_str_copy(&rt->alloc, &rt->pre_edit, cur);

    (void)ig_doc_set_text(ctx, rt->doc, cur, strlen(cur));
    if (rt->select_all_on_edit) {
        ig_doc_select_all(ctx, rt->doc);
    } else {
        ig_doc_move_end(ctx, rt->doc, true, false);
    }

    rt->editing = true;
    rt->hovered = false;
    ig_ie_apply_hover_bg(ctx, rt);
    ig_comp_ovl_set_open(ctx, IG_OVL_SELECT, &rt->ovl_counted, true);
    ig_node_set_display(ctx, rt->display_node, IG_DISPLAY_NONE);
    ig_node_set_display(ctx, rt->input_node, IG_DISPLAY_FLEX);
    ig_focus_set(ctx, rt->input_node);
}

static void ig_ie_restore_live_text(ig_ctx_t *ctx, ig_ie_rt_t *rt, const ig_alloc_t *alloc,
                                    ig_doc_t doc, ig_sig_t val_sig, const char *fallback) {
    const char *live = NULL;
    if (!ig_sig_is_null(val_sig)) {
        ig_untrack_begin(ctx);
        live = ig_sig_get_str(ctx, val_sig);
        ig_untrack_end(ctx);
    }
    const char *keep = live ? live : (fallback ? fallback : "");
    ig_ie_set_str_copy(alloc, &rt->current_text, keep);
    (void)ig_doc_set_text(ctx, doc, keep, strlen(keep));
    ig_ie_sync_display(ctx, rt);
}

static void ig_ie_finish_edit(ig_ctx_t *ctx, ig_ie_rt_t *rt, bool commit, bool restore_focus) {
    if (!ctx || !rt || !rt->editing) return;

    /* Clear editing flag FIRST so focus movement's IG_EV_BLUR never re-enters! */
    rt->editing = false;
    ig_comp_ovl_set_open(ctx, IG_OVL_SELECT, &rt->ovl_counted, false);
    ig_doc_clear_preedit(ctx, rt->doc);

    /* Snapshot fields to stay 100% UAF-safe if signal writes or callbacks dispose our scope */
    ig_alloc_t               alloc        = rt->alloc;
    ig_node_t                root         = rt->root;
    ig_node_t                display_node = rt->display_node;
    ig_node_t                input_node   = rt->input_node;
    ig_doc_t                 doc          = rt->doc;
    ig_sig_t                 val_sig      = rt->value_sig;
    bool                     allow_empty  = rt->allow_empty;
    ig_inline_edit_commit_fn on_commit    = rt->on_commit;
    ig_inline_edit_cancel_fn on_cancel    = rt->on_cancel;
    void                    *cb_ud        = rt->ud;

    ig_str_buf_t edited;
    ig_str_buf_init(&edited, alloc);
    (void)ig_doc_get_text(ctx, doc, &edited);

    ig_str_buf_t pre_copy;
    ig_str_buf_init(&pre_copy, alloc);
    if (rt->pre_edit && rt->pre_edit[0]) {
        (void)ig_str_buf_append(&pre_copy, rt->pre_edit, strlen(rt->pre_edit));
    }

    ig_node_set_display(ctx, input_node, IG_DISPLAY_NONE);
    ig_node_set_display(ctx, display_node, IG_DISPLAY_FLEX);

    if (commit) {
        const char *raw = ig_str_buf_cstr(&edited);
        size_t start = 0u;
        size_t end   = edited.len;
        if (!allow_empty) {
            while (start < end && ig_ie_is_ascii_ws(raw[start])) start++;
            while (end > start && ig_ie_is_ascii_ws(raw[end - 1u])) end--;
        }
        size_t final_len = end - start;
        bool valid = allow_empty || (final_len > 0u);

        if (valid) {
            ig_str_buf_t final_buf;
            ig_str_buf_init(&final_buf, alloc);
            if (final_len > 0u) {
                (void)ig_str_buf_append(&final_buf, raw + start, final_len);
            }
            const char *final_str = ig_str_buf_cstr(&final_buf);
            bool changed = (strcmp(final_str, ig_str_buf_cstr(&pre_copy)) != 0);

            if (changed) {
                ig_ie_set_str_copy(&alloc, &rt->current_text, final_str);
                ig_ie_sync_display(ctx, rt);
                if (!ig_sig_is_null(val_sig)) {
                    ig_sig_set_str(ctx, val_sig, final_str);
                }
                if (restore_focus && ig_node_is_alive(ctx, display_node)) {
                    ig_focus_set(ctx, display_node);
                }
                if (on_commit && ig_node_is_alive(ctx, root)) {
                    on_commit(ctx, final_str, cb_ud);
                }
            } else {
                ig_ie_restore_live_text(ctx, rt, &alloc, doc, val_sig, ig_str_buf_cstr(&pre_copy));
                if (restore_focus && ig_node_is_alive(ctx, display_node)) {
                    ig_focus_set(ctx, display_node);
                }
            }
            ig_str_buf_free(&final_buf);
        } else {
            ig_ie_restore_live_text(ctx, rt, &alloc, doc, val_sig, ig_str_buf_cstr(&pre_copy));
            if (restore_focus && ig_node_is_alive(ctx, display_node)) {
                ig_focus_set(ctx, display_node);
            }
        }
    } else {
        ig_ie_restore_live_text(ctx, rt, &alloc, doc, val_sig, ig_str_buf_cstr(&pre_copy));
        if (restore_focus && ig_node_is_alive(ctx, display_node)) {
            ig_focus_set(ctx, display_node);
        }
        if (on_cancel && ig_node_is_alive(ctx, root)) {
            on_cancel(ctx, cb_ud);
        }
    }

    ig_str_buf_free(&pre_copy);
    ig_str_buf_free(&edited);
}

static void ig_ie_cleanup(void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt) return;
    ig_comp_ovl_set_open(rt->ctx, IG_OVL_SELECT, &rt->ovl_counted, false);
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->current_text);
    ig_mem_free(&a, rt->pre_edit);
    ig_mem_free(&a, rt->placeholder);
    rt->current_text = NULL;
    rt->pre_edit     = NULL;
    rt->placeholder  = NULL;
}

static void ig_ie_value_effect(ig_ctx_t *ctx, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt || ig_sig_is_null(rt->value_sig) || !ig_node_is_alive(ctx, rt->root)) return;
    const char *sv = ig_sig_get_str(ctx, rt->value_sig);
    if (!sv) sv = "";
    if (!rt->editing) {
        if (!rt->current_text || strcmp(rt->current_text, sv) != 0) {
            ig_ie_set_str_copy(&rt->alloc, &rt->current_text, sv);
            ig_ie_sync_display(ctx, rt);
        }
    }
}

static void ig_ie_disabled_effect(ig_ctx_t *ctx, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->root)) return;
    ig_node_t root = rt->root;
    bool dis = rt->base_disabled;
    if (!ig_sig_is_null(rt->disabled_sig)) {
        dis = dis || ig_sig_get_bool(ctx, rt->disabled_sig);
    }
    rt->is_disabled = dis;
    if (dis && rt->editing) {
        ig_ie_finish_edit(ctx, rt, false, false);
        if (!ig_node_is_alive(ctx, root)) return;
    }
    ig_a11y_set_states(ctx, rt->display_node, IG_A11Y_STATE_DISABLED, dis);
    ig_a11y_set_states(ctx, rt->display_node, IG_A11Y_STATE_FOCUSABLE, !dis);
    uint32_t didx = 0u;
    if (ig_node_resolve(ctx, rt->display_node, &didx)) {
        ctx->nodes.style_hot[didx].opacity = dis ? 0.55f : 1.0f;
        ctx->nodes.style_hot[didx].cursor  = (uint8_t)(dis ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_TEXT);
        ig_node_mark_dirty(ctx, rt->display_node, IG_DIRTY_PAINT);
    }
}

static void ig_ie_root_on_focus(ig_ev_t *ev, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt || rt->is_disabled || !ig_node_eq(ev->target, rt->root)) return;
    ig_node_t dest = rt->editing ? rt->input_node : rt->display_node;
    if (ig_node_is_alive(ev->ctx, dest)) ig_focus_set(ev->ctx, dest);
}

static void ig_ie_root_key_cap(ig_ev_t *ev, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt || !rt->editing || ev->stop_propagation || ev->prevent_default) return;
    if (ev->key == IG_KEY_ESCAPE) {
        if (ig_comp_ovl_higher_open(ev->ctx, IG_OVL_SELECT)) return;
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        ig_ie_finish_edit(ev->ctx, rt, false, true);
        return;
    }
    if (ev->key == IG_KEY_ENTER &&
        (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER | IG_MOD_SHIFT)) == 0u) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        ig_ie_finish_edit(ev->ctx, rt, true, true);
    }
}

static void ig_ie_display_on_enter(ig_ev_t *ev, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt) return;
    rt->hovered = true;
    ig_ie_apply_hover_bg(ev->ctx, rt);
}

static void ig_ie_display_on_leave(ig_ev_t *ev, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt) return;
    rt->hovered = false;
    ig_ie_apply_hover_bg(ev->ctx, rt);
}

static void ig_ie_display_on_click(ig_ev_t *ev, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt || rt->is_disabled || rt->editing || !rt->activate_on_single_click) return;
    ev->stop_propagation = true;
    ig_ie_begin_edit(ev->ctx, rt);
}

static void ig_ie_display_on_dblclick(ig_ev_t *ev, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt || rt->is_disabled || rt->editing) return;
    ev->stop_propagation = true;
    ig_ie_begin_edit(ev->ctx, rt);
}

static void ig_ie_display_on_key(ig_ev_t *ev, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt || rt->is_disabled || rt->editing || ev->prevent_default) return;
    if ((ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) != 0u) return;
    if (ev->key == IG_KEY_F2 || ev->key == IG_KEY_ENTER) {
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        ig_ie_begin_edit(ev->ctx, rt);
    }
}

static void ig_ie_input_on_blur(ig_ev_t *ev, void *ud) {
    ig_ie_rt_t *rt = (ig_ie_rt_t *)ud;
    if (!rt || !rt->editing) return;
    ig_ie_finish_edit(ev->ctx, rt, true, false);
}

ig_node_t ig_build_inline_edit(ig_ctx_t *ctx, const ig_inline_edit_t *spec) {
    if (!ctx) return IG_NODE_NULL;

    const char *a11y = (spec && spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label : "Inline rename";
    ig_len_t min_target_px = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum target */

    ig_node_t root = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir   = IG_DIR_ROW,
            .align_y = IG_CENTER,
            .w     = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .min_w = ig_px(0.0f),
        },
    });
    if (ig_node_is_null(root)) return root;

    ig_scope_t own_sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_signal_attach_owned_scope(ctx, root, own_sc);
    ig_scope_push(ctx, own_sc);

    ig_ie_rt_t *rt = (ig_ie_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_ie_rt_t));
    if (!rt) {
        ig_scope_pop(ctx);
        return root;
    }

    const char *init = "";
    if (spec && !ig_sig_is_null(spec->value_sig)) {
        const char *sv = ig_sig_get_str(ctx, spec->value_sig);
        if (sv) init = sv;
    } else if (spec && spec->initial_text) {
        init = spec->initial_text;
    }

    rt->alloc                    = ctx->alloc;
    rt->ctx                      = ctx;
    rt->root                     = root;
    rt->value_sig                = spec ? spec->value_sig : IG_SIG_NULL;
    rt->disabled_sig             = spec ? spec->disabled_sig : IG_SIG_NULL;
    rt->role                     = (spec && spec->role != IG_TYPE_BODY) ? spec->role : IG_TYPE_BODY;
    rt->current_text             = ig_strdup_alloc(&ctx->alloc, init);
    rt->pre_edit                 = ig_strdup_alloc(&ctx->alloc, init);
    rt->placeholder              = (spec && spec->placeholder)
                                 ? ig_strdup_alloc(&ctx->alloc, spec->placeholder) : NULL;
    rt->activate_on_single_click = spec ? spec->activate_on_single_click : false;
    rt->select_all_on_edit       = !(spec && spec->no_select_all);
    rt->allow_empty              = spec ? spec->allow_empty : false;
    rt->base_disabled            = spec ? spec->disabled : false;
    rt->is_disabled              = rt->base_disabled;
    rt->on_commit                = spec ? spec->on_commit : NULL;
    rt->on_cancel                = spec ? spec->on_cancel : NULL;
    rt->ud                       = spec ? spec->ud : NULL;
    rt->doc                      = ig_doc_create_in_scope(ctx, init);

    ig_builder_push(ctx, root);

    rt->display_node = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir     = IG_DIR_ROW,
            .align_y = IG_CENTER,
            .w       = ig_pct(100.0f),
            .min_w   = min_target_px,
            .min_h   = min_target_px,
            .pad     = ig_pad_xy_rem(0.35f, 0.20f),
        },
        .style = {
            .radius_rem = 0.35f,
        },
        .role       = IG_A11Y_ROLE_BUTTON,
        .a11y_label = a11y,
    });
    if (!ig_node_is_null(rt->display_node)) {
        uint32_t didx = 0u;
        if (ig_node_resolve(ctx, rt->display_node, &didx)) {
            ctx->nodes.style_hot[didx].cursor = (uint8_t)(rt->is_disabled
                                              ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_TEXT);
        }
        ig_a11y_set_states(ctx, rt->display_node, IG_A11Y_STATE_FOCUSABLE, !rt->is_disabled);
        if (rt->is_disabled) ig_a11y_set_states(ctx, rt->display_node, IG_A11Y_STATE_DISABLED, true);

        ig_builder_push(ctx, rt->display_node);
        rt->display_txt = ig_build_text(ctx, "", &(ig_text_t){
            .role           = rt->role,
            .fg_tok         = IG_TOK_FG_PRIMARY,
            .overflow       = IG_TEXT_ELLIPSIS,
            .non_selectable = true,
        });
        ig_li_set_text_flex_bound(ctx, rt->display_txt);
        ig_builder_pop(ctx);
    }

    rt->input_node = ig_build_textfield(ctx, &(ig_textfield_t){
        .doc         = rt->doc,
        .placeholder = spec ? spec->placeholder : NULL,
        .a11y_label  = a11y,
        .w           = ig_pct(100.0f),
    });
    if (!ig_node_is_null(rt->input_node)) {
        ig_layout_in_t ili = *ig_node_get_layout(ctx, rt->input_node);
        ili.display = IG_DISPLAY_NONE;
        ili.min_h   = ig_rem(2.45f);
        ili.min_w   = min_target_px;
        ig_node_set_layout(ctx, rt->input_node, &ili);
    }

    ig_builder_pop(ctx);

    ig_ie_sync_display(ctx, rt);
    ig_on_cleanup(ctx, ig_ie_cleanup, rt);

    if (!ig_sig_is_null(rt->value_sig)) {
        ig_effect_create(ctx, ig_ie_value_effect, rt);
    }
    if (rt->base_disabled || !ig_sig_is_null(rt->disabled_sig)) {
        ig_effect_create(ctx, ig_ie_disabled_effect, rt);
    }

    ig_node_on(ctx, root, IG_EV_FOCUS,    false, ig_ie_root_on_focus, rt);
    ig_node_on(ctx, root, IG_EV_KEY_DOWN, true,  ig_ie_root_key_cap,  rt);

    if (!ig_node_is_null(rt->display_node)) {
        ig_node_on_passive(ctx, rt->display_node, IG_EV_POINTER_ENTER, false, ig_ie_display_on_enter, rt);
        ig_node_on_passive(ctx, rt->display_node, IG_EV_POINTER_LEAVE, false, ig_ie_display_on_leave, rt);
        ig_node_on(ctx, rt->display_node, IG_EV_CLICK,    false, ig_ie_display_on_click,    rt);
        ig_node_on(ctx, rt->display_node, IG_EV_DBLCLICK, false, ig_ie_display_on_dblclick, rt);
        ig_node_on(ctx, rt->display_node, IG_EV_KEY_DOWN, false, ig_ie_display_on_key,      rt);
    }
    if (!ig_node_is_null(rt->input_node)) {
        ig_node_on(ctx, rt->input_node, IG_EV_BLUR, false, ig_ie_input_on_blur, rt);
    }

    ig_scope_pop(ctx);
    ctx->build_last = root;
    return root;
}
