#include "ig_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Declarative Interactive Containers & Group-Hover Reveal ====================
 * Pure ISO C11, 0 B overhead on plain non-interactive boxes, 0 layout passes on hover/press/reveal,
 * and 0.0000% Dark<->Light roundtrip drift via theme-signal snap.
 */

typedef struct {
    ig_node_t                  node;
    ig_ev_fn                   on_click;
    ig_ev_fn                   on_double_click;
    ig_ev_fn                   on_right_click;
    ig_wheel_step_fn           on_wheel_step;
    void                      *ud;
    ig_sig_t                   active_sig;
    ig_bg_kind_t               base_bg_kind;
    ig_color_tok_t             base_bg_tok;
    ig_rgba_t                  base_bg_color;
    ig_color_tok_t             hover_bg_tok;
    ig_color_tok_t             press_bg_tok;
    ig_color_tok_t             active_bg_tok;
    float                      hover_lift_px;
    float                      press_scale;
    ig_anim_t                  bg_anim;
    int32_t                    last_theme_ver;
    bool                       mounted;
    bool                       hovered;
    bool                       pressed;
    bool                       stop_click_propagation;
} ig_inter_rt_t;

typedef struct {
    ig_node_t           child;
    ig_node_t           host;
    ig_anim_t           op_anim;
    ig_anim_t           ty_anim;
    ig_pointer_events_t base_pe;
    bool                hovered;
    bool                focus_within;
} ig_reveal_rt_t;

static ig_win_t ig_inter_find_win(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    int guard = 0;
    while (!ig_node_is_null(cur) && guard++ < 128) {
        ig_win_t w = ig_node_window(ctx, cur);
        if (!ig_win_is_null(w)) return w;
        cur = ig_node_parent(ctx, cur);
    }
    return IG_WIN_NULL;
}

static bool ig_inter_is_self_or_desc(const ig_ctx_t *ctx, ig_node_t node, ig_node_t anc) {
    ig_node_t cur = node;
    int guard = 0;
    while (!ig_node_is_null(cur) && guard++ < 128) {
        if (ig_node_eq(cur, anc)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static bool ig_inter_role_auto_activates(ig_a11y_role_t role, uint32_t key) {
    switch (role) {
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_RADIO:
        case IG_A11Y_ROLE_MENUITEM:
        case IG_A11Y_ROLE_TREEITEM:
            return true;
        case IG_A11Y_ROLE_LINK:
            return key == IG_KEY_ENTER;
        default:
            return false;
    }
}

static ig_color_tok_t ig_inter_opaque_step_tok(ig_color_tok_t base_tok) {
    switch (base_tok) {
        case IG_TOK_SURFACE_BASE:     return IG_TOK_SURFACE_CARD;
        case IG_TOK_SURFACE_CARD:     return IG_TOK_SURFACE_CARD_HOVER;
        case IG_TOK_SURFACE_ELEVATED: return IG_TOK_SURFACE_HIGHEST;
        case IG_TOK_SURFACE_HIGHEST:  return IG_TOK_SURFACE_POPOVER;
        default:                      return IG_TOK_NONE;
    }
}

static void ig_inter_apply_bg(ig_ctx_t *ctx, ig_inter_rt_t *rt, bool animate) {
    uint32_t idx = 0u;
    if (!ctx || !rt || !ig_node_resolve(ctx, rt->node, &idx)) return;

    bool active = false;
    if (!ig_sig_is_null(rt->active_sig)) {
        ig_untrack_begin(ctx);
        active = ig_sig_get_bool(ctx, rt->active_sig);
        ig_untrack_end(ctx);
        ig_a11y_set_states(ctx, rt->node, IG_A11Y_STATE_SELECTED, active);
    }

    bool instant = !animate || ig_calm_motion(ctx) || ctx->layout_stats.layout_pass_count == 0u;
    ig_style_hot_t *st = &ctx->nodes.style_hot[idx];

    ig_tokens_t ltok;
    const ig_tokens_t *tok = ig_node_tokens(ctx, rt->node, &ltok);
    ig_rgba_t base_col = (rt->base_bg_tok != IG_TOK_NONE)
                       ? ig_tok_color(tok, rt->base_bg_tok)
                       : rt->base_bg_color;
    bool opaque_base = (rt->base_bg_kind == IG_BG_SOLID && base_col.a >= 0.50f);

    if (instant) {
        if (!ig_anim_is_null(rt->bg_anim)) {
            ig_anim_cancel(ctx, rt->bg_anim);
            rt->bg_anim = IG_ANIM_NULL;
        }
        ig_color_tok_t pick = IG_TOK_NONE;
        bool is_state = false;
        if (rt->pressed)      { pick = rt->press_bg_tok;  is_state = true; }
        else if (active)      { pick = rt->active_bg_tok; is_state = true; }
        else if (rt->hovered) { pick = rt->hover_bg_tok;  is_state = true; }

        if (is_state) {
            ig_rgba_t tc = (pick != IG_TOK_NONE) ? ig_tok_color(tok, pick) : ig_rgba(0, 0, 0, 0);
            if (opaque_base && pick != IG_TOK_NONE && tc.a < 0.45f) {
                ig_color_tok_t step = (pick == IG_TOK_SURFACE_HOVER)
                                    ? ig_inter_opaque_step_tok(rt->base_bg_tok) : IG_TOK_NONE;
                if (step != IG_TOK_NONE) {
                    ig_node_set_bg_tok(ctx, rt->node, step);
                } else {
                    ig_node_set_bg_color(ctx, rt->node, ig_rgba_a(ig_rgba_over(tc, base_col), base_col.a));
                }
            } else {
                ig_node_set_bg_tok(ctx, rt->node, pick);
            }
        } else {
            st->bg_kind  = (uint8_t)rt->base_bg_kind;
            st->bg_tok   = (uint8_t)rt->base_bg_tok;
            st->bg_color = rt->base_bg_color;
            ig_node_mark_dirty(ctx, rt->node, IG_DIRTY_PAINT);
        }
        return;
    }

    ig_color_tok_t target_tok = IG_TOK_NONE;
    ig_bg_kind_t   final_kind = IG_BG_SOLID;
    ig_rgba_t      fallback   = rt->base_bg_color;

    if (rt->pressed) {
        target_tok = rt->press_bg_tok;
        final_kind = (target_tok != IG_TOK_NONE) ? IG_BG_SOLID : IG_BG_NONE;
    } else if (active) {
        target_tok = rt->active_bg_tok;
        final_kind = (target_tok != IG_TOK_NONE) ? IG_BG_SOLID : IG_BG_NONE;
    } else if (rt->hovered) {
        target_tok = rt->hover_bg_tok;
        final_kind = (target_tok != IG_TOK_NONE) ? IG_BG_SOLID : IG_BG_NONE;
    } else {
        target_tok = rt->base_bg_tok;
        final_kind = rt->base_bg_kind;
        if (target_tok == IG_TOK_NONE && final_kind != IG_BG_SOLID) {
            fallback = ig_rgba_a(ig_tok_color(tok, rt->hover_bg_tok), 0.0f);
        }
    }

    /* Never erase an opaque surface with a translucent overlay hover token: step semantically or composite */
    if (opaque_base && target_tok != IG_TOK_NONE && (rt->pressed || active || rt->hovered)) {
        ig_rgba_t tc = ig_tok_color(tok, target_tok);
        if (tc.a < 0.45f) {
            ig_color_tok_t step = (target_tok == IG_TOK_SURFACE_HOVER)
                                ? ig_inter_opaque_step_tok(rt->base_bg_tok) : IG_TOK_NONE;
            if (step != IG_TOK_NONE) {
                target_tok = step;
            } else {
                fallback   = ig_rgba_a(ig_rgba_over(tc, base_col), base_col.a);
                target_tok = IG_TOK_NONE;
                final_kind = IG_BG_SOLID;
            }
        }
    }

    ig_rgba_t target_col = (target_tok != IG_TOK_NONE)
                         ? ig_tok_color(tok, target_tok)
                         : fallback;
    if (st->bg_kind == (uint8_t)IG_BG_NONE && st->bg_tok == (uint8_t)IG_TOK_NONE) {
        st->bg_color = ig_rgba_a(target_col, 0.0f);
    }
    float dur = (rt->hovered || rt->pressed || active) ? 0.11f : 0.06f;
    rt->bg_anim = ig_transition_bg_tok(ctx, rt->node, target_tok, final_kind, fallback,
                                       dur, IG_EASE_OUT_CUBIC);
}

static void ig_inter_effect(ig_ctx_t *ctx, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->node)) return;

    int32_t tver = ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!ig_sig_is_null(rt->active_sig)) {
        (void)ig_sig_get_bool(ctx, rt->active_sig);
    }
    bool theme_changed = rt->mounted && (tver != rt->last_theme_ver);
    rt->last_theme_ver = tver;
    bool animate       = rt->mounted && !theme_changed;
    rt->mounted        = true;
    ig_inter_apply_bg(ctx, rt, animate);
}

static void ig_inter_apply_motion(ig_ctx_t *ctx, ig_inter_rt_t *rt, bool animate) {
    if (!ctx || !rt) return;
    bool has_lift  = (rt->hover_lift_px > 0.01f || rt->hover_lift_px < -0.01f);
    bool has_scale = (rt->press_scale > 0.5f && rt->press_scale < 1.25f);
    if (!has_lift && !has_scale) return;
    bool instant = !animate || ig_calm_motion(ctx) || ctx->layout_stats.layout_pass_count == 0u;
    float tgt_ty = (rt->hovered && !rt->pressed) ? -rt->hover_lift_px : 0.0f;
    float tgt_sc = rt->pressed ? rt->press_scale : 1.0f;
    if (instant) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, rt->node, &idx)) {
            ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, idx);
            if (ext) {
                if (has_lift)  ext->transform.ty = tgt_ty;
                if (has_scale) { ext->transform.sx = tgt_sc; ext->transform.sy = tgt_sc; }
                ig_node_mark_dirty(ctx, rt->node, IG_DIRTY_PAINT);
            }
        }
        return;
    }
    if (has_lift) {
        (void)ig_transition_node(ctx, rt->node, IG_ANIM_PROP_TY, tgt_ty, 0.14f, IG_EASE_OUT_CUBIC);
    }
    if (has_scale) {
        ig_spring_cfg_t sp = ig_spring_snappy();
        (void)ig_spring_node(ctx, rt->node, IG_ANIM_PROP_SX, tgt_sc, sp);
        (void)ig_spring_node(ctx, rt->node, IG_ANIM_PROP_SY, tgt_sc, sp);
    }
}

static void ig_inter_on_enter(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt) return;
    rt->hovered = true;
    ig_inter_apply_bg(ev->ctx, rt, true);
    ig_inter_apply_motion(ev->ctx, rt, true);
}

static void ig_inter_on_leave(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt) return;
    rt->hovered = false;
    rt->pressed = false;
    ig_inter_apply_bg(ev->ctx, rt, true);
    ig_inter_apply_motion(ev->ctx, rt, true);
}

static void ig_inter_on_down(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt) return;
    if (rt->stop_click_propagation) ev->stop_propagation = true;
    if (ev->button == IG_MOUSE_LEFT) {
        rt->pressed = true;
        ig_inter_apply_bg(ev->ctx, rt, true);
        ig_inter_apply_motion(ev->ctx, rt, true);
    }
}

static void ig_inter_on_up(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt) return;
    if (ev->button == IG_MOUSE_LEFT && rt->pressed) {
        rt->pressed = false;
        ig_inter_apply_bg(ev->ctx, rt, true);
        ig_inter_apply_motion(ev->ctx, rt, true);
    }
}

static void ig_inter_on_cancel(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt || !rt->pressed) return;
    rt->pressed = false;
    ig_inter_apply_bg(ev->ctx, rt, true);
    ig_inter_apply_motion(ev->ctx, rt, true);
}

static void ig_inter_on_click(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt) return;
    if (rt->stop_click_propagation) ev->stop_propagation = true;
    if (rt->on_click) rt->on_click(ev, rt->ud);
}

static void ig_inter_on_wheel(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt || !rt->on_wheel_step || !ev || !ev->ctx) return;
    float w = ig_ev_wheel_delta(ev);
    int dir = ev->wheel_steps ? ev->wheel_steps : (w < 0.0f ? 1 : (w > 0.0f ? -1 : 0));
    if (!dir) return;
    rt->on_wheel_step(ev->ctx, dir, ev->mods, rt->ud);
    ev->stop_propagation = true;
}

static void ig_inter_on_dblclick(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (rt && rt->on_double_click) rt->on_double_click(ev, rt->ud);
}

static void ig_inter_on_context_menu(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt) return;
    if (rt->on_right_click) {
        rt->on_right_click(ev, rt->ud);
        ev->prevent_default = true;
    }
}

typedef struct {
    ig_alloc_t      alloc;
    ig_node_t       node;
    ig_menu_item_t *items;
    uint32_t        count;
} ig_menu_bind_rt_t;

static void ig_menu_bind_free_items(const ig_alloc_t *alloc, ig_menu_item_t *items, uint32_t count) {
    if (!items) return;
    for (uint32_t i = 0u; i < count; i++) {
        ig_mem_free(alloc, (void *)(uintptr_t)items[i].label);
        ig_mem_free(alloc, (void *)(uintptr_t)items[i].shortcut);
        if (items[i].children && items[i].child_count > 0u) {
            ig_menu_bind_free_items(alloc, (ig_menu_item_t *)(uintptr_t)items[i].children,
                                    items[i].child_count);
        }
    }
    ig_mem_free(alloc, items);
}

static ig_menu_item_t *ig_menu_bind_clone_items(const ig_alloc_t *alloc,
                                                const ig_menu_item_t *src, uint32_t count,
                                                uint32_t depth) {
    if (!src || count == 0u || depth >= 8u) return NULL;
    ig_menu_item_t *dst = (ig_menu_item_t *)ig_mem_calloc(alloc, count, sizeof(ig_menu_item_t));
    if (!dst) return NULL;
    for (uint32_t i = 0u; i < count; i++) {
        dst[i]          = src[i];
        dst[i].label    = src[i].label    ? ig_strdup_alloc(alloc, src[i].label)    : NULL;
        dst[i].shortcut = src[i].shortcut ? ig_strdup_alloc(alloc, src[i].shortcut) : NULL;
        dst[i].children = NULL;
        dst[i].child_count = 0u;
        if (src[i].children && src[i].child_count > 0u && depth + 1u < 8u) {
            ig_menu_item_t *sub = ig_menu_bind_clone_items(alloc, src[i].children,
                                                           src[i].child_count, depth + 1u);
            if (sub) {
                dst[i].children    = sub;
                dst[i].child_count = src[i].child_count;
            }
        }
    }
    return dst;
}

static void ig_menu_bind_cleanup(void *ud) {
    ig_menu_bind_rt_t *mb = (ig_menu_bind_rt_t *)ud;
    if (!mb) return;
    ig_menu_bind_free_items(&mb->alloc, mb->items, mb->count);
    mb->items = NULL;
    mb->count = 0u;
}

static bool ig_menu_target_is_nested_ctrl(const ig_ctx_t *ctx, ig_node_t target, ig_node_t host) {
    ig_node_t cur = target;
    int guard = 0;
    while (!ig_node_is_null(cur) && !ig_node_eq(cur, host) && guard++ < 64) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, cur, &idx)) {
            ig_a11y_role_t role = ig_node_a11y_role(ctx, idx);
            if (role == IG_A11Y_ROLE_BUTTON || role == IG_A11Y_ROLE_CHECKBOX ||
                role == IG_A11Y_ROLE_SWITCH || role == IG_A11Y_ROLE_RADIO ||
                role == IG_A11Y_ROLE_SLIDER || role == IG_A11Y_ROLE_TEXTBOX ||
                role == IG_A11Y_ROLE_COMBOBOX || role == IG_A11Y_ROLE_LINK ||
                role == IG_A11Y_ROLE_TAB || role == IG_A11Y_ROLE_MENUITEM ||
                (ctx->nodes.style_hot[idx].flags & IG_SH_INTERACTIVE) != 0u ||
                (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_FOCUSABLE) != 0u) {
                return true;
            }
        }
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static void ig_menu_bind_on_ctx_menu(ig_ev_t *ev, void *ud) {
    ig_menu_bind_rt_t *mb = (ig_menu_bind_rt_t *)ud;
    if (!mb || !mb->items || mb->count == 0u || ev->stop_propagation) return;
    uint32_t nidx = 0u;
    if (ig_node_resolve(ev->ctx, mb->node, &nidx) &&
        (ig_node_a11y_states(ev->ctx, nidx) & IG_A11Y_STATE_DISABLED) != 0u) {
        return;
    }
    if (ig_menu_target_is_nested_ctrl(ev->ctx, ev->target, mb->node)) return;
    ig_win_t win = !ig_win_is_null(ev->win) ? ev->win : ig_inter_find_win(ev->ctx, mb->node);
    ig_context_menu_t *menu = ig_win_menu(ev->ctx, win);
    if (!menu) return;
    if (ev->button == 0u) {
        if (ig_win_has_open_menu(ev->ctx, win) &&
            !ig_context_menu_is_anchored_at_(menu, mb->node)) {
            return;
        }
        ig_context_menu_open_at_node(menu, mb->node, mb->items, mb->count);
    } else {
        if (ig_win_has_open_menu(ev->ctx, win)) return;
        ig_context_menu_open(menu, ev->x, ev->y, mb->items, mb->count);
    }
    ev->prevent_default  = true;
    ev->stop_propagation = true;
}

void ig_build_attach_tooltip_(ig_ctx_t *ctx, ig_node_t node, const char *tooltip) {
    if (!ctx || !tooltip || !tooltip[0] || !ig_node_is_alive(ctx, node)) return;
    ig_a11y_set_description(ctx, node, tooltip);
    ig_win_t win = ig_inter_find_win(ctx, node);
    if (!ig_win_is_null(win)) {
        ig_tooltip_mgr_t *tips = ig_win_tooltips(ctx, win);
        if (tips) ig_tooltip_attach(tips, node, tooltip);
    }
}

void ig_build_attach_menu_(ig_ctx_t *ctx, ig_node_t node,
                           const struct ig_menu_item *items, uint32_t count) {
    if (!ctx || !items || count == 0u || !ig_node_is_alive(ctx, node)) return;
    ig_menu_bind_rt_t *mb = (ig_menu_bind_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_menu_bind_rt_t));
    if (!mb) return;
    mb->alloc = ctx->alloc;
    mb->node  = node;
    mb->items = ig_menu_bind_clone_items(&ctx->alloc, items, count, 0u);
    if (!mb->items) return;
    mb->count = count;
    ig_on_cleanup(ctx, ig_menu_bind_cleanup, mb);
    ig_node_on(ctx, node, IG_EV_CONTEXT_MENU, false, ig_menu_bind_on_ctx_menu, mb);
}

void ig_build_attach_hover_reveal_(ig_ctx_t *ctx, ig_node_t node) {
    ig_hover_reveal_attach(ctx, node);
}

static void ig_inter_on_key(ig_ev_t *ev, void *ud) {
    ig_inter_rt_t *rt = (ig_inter_rt_t *)ud;
    if (!rt || !rt->on_click || ev->prevent_default) return;
    if (!ig_node_eq(ev->target, rt->node)) return;
    if (ev->key != IG_KEY_ENTER && ev->key != IG_KEY_SPACE) return;
    if ((ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER | IG_MOD_SHIFT)) != 0u) return;

    uint32_t idx = 0u;
    if (ig_node_resolve(ev->ctx, rt->node, &idx) &&
        ig_inter_role_auto_activates(ig_node_a11y_role(ev->ctx, idx), ev->key)) {
        return; /* ig_input_key already synthesizes IG_EV_CLICK for this role */
    }
    ig_ev_t clk;
    memset(&clk, 0, sizeof(clk));
    clk.ctx         = ev->ctx;
    clk.win         = ev->win;
    clk.type        = IG_EV_CLICK;
    clk.target      = rt->node;
    clk.current_target = rt->node;
    clk.button      = IG_MOUSE_LEFT;
    clk.click_count = 1u;
    clk.time_ms     = ev->time_ms;
    rt->on_click(&clk, rt->ud);
    ev->prevent_default = true;
}

void ig_interactive_attach(ig_ctx_t *ctx, ig_node_t node, const ig_interactive_cfg_t *cfg) {
    uint32_t idx = 0u;
    if (!ctx || !cfg || !ig_node_resolve(ctx, node, &idx)) return;

    bool has_menu = (cfg->menu_items != NULL && cfg->menu_count > 0u);
    bool is_inter = cfg->interactive || cfg->on_click != NULL || cfg->on_double_click != NULL ||
                    cfg->on_right_click != NULL || cfg->on_wheel_step != NULL || has_menu ||
                    !ig_sig_is_null(cfg->active_sig) || cfg->hover_bg_tok != IG_TOK_NONE ||
                    cfg->press_bg_tok != IG_TOK_NONE || cfg->hover_lift_px != 0.0f ||
                    cfg->press_scale != 0.0f || cfg->stop_click_propagation;
    if (!is_inter) return;

    ig_inter_rt_t *rt = (ig_inter_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_inter_rt_t));
    if (!rt) return;

    ig_style_hot_t *st = &ctx->nodes.style_hot[idx];
    rt->node            = node;
    rt->on_click        = cfg->on_click;
    rt->on_double_click = cfg->on_double_click;
    rt->on_right_click  = cfg->on_right_click;
    rt->on_wheel_step   = cfg->on_wheel_step;
    rt->ud              = cfg->ud;
    rt->active_sig      = cfg->active_sig;
    rt->base_bg_kind    = (ig_bg_kind_t)st->bg_kind;
    rt->base_bg_tok     = (ig_color_tok_t)st->bg_tok;
    rt->base_bg_color   = st->bg_color;
    rt->hover_bg_tok    = (cfg->hover_bg_tok != IG_TOK_NONE) ? cfg->hover_bg_tok : IG_TOK_SURFACE_HOVER;
    rt->press_bg_tok    = (cfg->press_bg_tok != IG_TOK_NONE)
                        ? cfg->press_bg_tok
                        : ((rt->base_bg_tok == IG_TOK_SURFACE_HIGHEST)
                           ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_HIGHEST);
    rt->active_bg_tok   = (cfg->press_bg_tok != IG_TOK_NONE) ? cfg->press_bg_tok : IG_TOK_SURFACE_TINTED;
    rt->hover_lift_px   = cfg->hover_lift_px;
    rt->press_scale     = cfg->press_scale;
    rt->stop_click_propagation = cfg->stop_click_propagation;

    bool want_focus_bg = cfg->interactive || cfg->on_click != NULL || cfg->on_double_click != NULL ||
                         cfg->on_right_click != NULL || has_menu || !ig_sig_is_null(cfg->active_sig) ||
                         cfg->hover_bg_tok != IG_TOK_NONE || cfg->press_bg_tok != IG_TOK_NONE ||
                         cfg->hover_lift_px != 0.0f || cfg->press_scale != 0.0f;
    if (want_focus_bg) {
        st->flags |= IG_SH_INTERACTIVE;
        if (!cfg->explicit_cursor && st->cursor == (uint8_t)IG_CURSOR_INHERIT) {
            st->cursor = (uint8_t)IG_CURSOR_POINTER;
        }
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_FOCUSABLE, true);
        if (cfg->on_click != NULL) {
            ig_a11y_role_t cur_role = ig_node_a11y_role(ctx, idx);
            if (cur_role == IG_A11Y_ROLE_NONE || cur_role == IG_A11Y_ROLE_REGION) {
                ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_BUTTON);
            }
        }
        ig_node_on_passive(ctx, node, IG_EV_POINTER_ENTER, false, ig_inter_on_enter, rt);
        ig_node_on_passive(ctx, node, IG_EV_POINTER_LEAVE, false, ig_inter_on_leave, rt);
        ig_node_on_passive(ctx, node, IG_EV_POINTER_DOWN,   false, ig_inter_on_down,   rt);
        ig_node_on_passive(ctx, node, IG_EV_POINTER_UP,     false, ig_inter_on_up,     rt);
        ig_node_on_passive(ctx, node, IG_EV_POINTER_CANCEL, false, ig_inter_on_cancel, rt);
        ig_effect_create(ctx, ig_inter_effect, rt);
    } else if (cfg->stop_click_propagation) {
        ig_node_on_passive(ctx, node, IG_EV_POINTER_DOWN,   false, ig_inter_on_down,   rt);
    }
    if (cfg->on_click || cfg->stop_click_propagation) ig_node_on(ctx, node, IG_EV_CLICK, false, ig_inter_on_click, rt);
    if (cfg->on_double_click) ig_node_on(ctx, node, IG_EV_DBLCLICK,     false, ig_inter_on_dblclick,     rt);
    if (cfg->on_right_click)  ig_node_on(ctx, node, IG_EV_CONTEXT_MENU, false, ig_inter_on_context_menu, rt);
    if (cfg->on_click)        ig_node_on(ctx, node, IG_EV_KEY_DOWN,     false, ig_inter_on_key,          rt);
    if (cfg->on_wheel_step)   ig_node_on(ctx, node, IG_EV_WHEEL,        false, ig_inter_on_wheel,        rt);
}

void ig_build_attach_box_inter_(ig_ctx_t *ctx, ig_node_t node, const ig_box_t *spec) {
    if (!spec) return;
    ig_interactive_cfg_t ic = {
        .interactive            = spec->interactive,
        .on_click               = spec->on_click,
        .on_double_click        = spec->on_double_click,
        .on_right_click         = spec->on_right_click,
        .on_wheel_step          = spec->on_wheel_step,
        .ud                     = spec->ud,
        .menu_items             = spec->menu_items,
        .menu_count             = spec->menu_count,
        .active_sig             = spec->active_sig,
        .hover_bg_tok           = spec->hover_bg_tok,
        .press_bg_tok           = spec->press_bg_tok,
        .hover_lift_px          = spec->hover_lift_px,
        .press_scale            = spec->press_scale,
        .explicit_cursor        = (spec->cursor != IG_CURSOR_INHERIT),
        .stop_click_propagation = spec->stop_click_propagation,
    };
    ig_interactive_attach(ctx, node, &ic);
}

void ig_build_attach_card_inter_(ig_ctx_t *ctx, ig_node_t node, const ig_card_t *spec) {
    if (!spec) return;
    ig_interactive_cfg_t ic = {
        .interactive     = spec->interactive,
        .on_click        = spec->on_click,
        .on_double_click = spec->on_double_click,
        .on_right_click  = spec->on_right_click,
        .ud              = spec->ud,
        .menu_items      = spec->menu_items,
        .menu_count      = spec->menu_count,
        .active_sig      = spec->active_sig,
        .hover_bg_tok    = spec->hover_bg_tok,
        .press_bg_tok    = spec->press_bg_tok,
        .hover_lift_px   = spec->hover_lift_px,
        .press_scale     = spec->press_scale,
        .explicit_cursor = false,
    };
    ig_interactive_attach(ctx, node, &ic);
}

ig_node_t ig_build_box_rich_(ig_ctx_t *ctx, const ig_box_t *spec, bool push) {
    ig_node_t node = ig_build_box_plain_(ctx, spec);
    if (spec && !ig_node_is_null(node)) {
        ig_build_attach_box_ext_(ctx, node, spec);
        ig_build_attach_box_inter_(ctx, node, spec);
        if (spec->tooltip)              ig_build_attach_tooltip_(ctx, node, spec->tooltip);
        if (spec->show_on_parent_hover) ig_build_attach_hover_reveal_(ctx, node);
        if (spec->enter_trans != IG_TRANS_NONE) ig_node_enter(ctx, node, spec->enter_trans, 150u);
    }
    if (push) ig_builder_push(ctx, node);
    return node;
}

ig_node_t ig_build_card_rich_(ig_ctx_t *ctx, const ig_card_t *spec, bool push) {
    ig_node_t node = ig_build_card_plain_(ctx, spec);
    if (spec && !ig_node_is_null(node)) {
        ig_build_attach_card_inter_(ctx, node, spec);
        if (spec->tooltip) ig_build_attach_tooltip_(ctx, node, spec->tooltip);
        if (spec->enter_trans != IG_TRANS_NONE) ig_node_enter(ctx, node, spec->enter_trans, 150u);
    }
    if (push) ig_builder_push(ctx, node);
    return node;
}

/* ==================== Group-Hover & Focus-Within Reveal ==================== */

static void ig_reveal_sync(ig_ctx_t *ctx, ig_reveal_rt_t *rt, bool animate) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->child)) return;
    bool show = (rt->hovered || rt->focus_within);
    float target = show ? 1.0f : 0.0f;
    float target_ty = show ? 0.0f : 4.0f;
    ig_node_set_pointer_events(ctx, rt->child, show ? rt->base_pe : IG_PE_NONE);
    if (!animate || ig_calm_motion(ctx) || ctx->layout_stats.layout_pass_count == 0u) {
        if (!ig_anim_is_null(rt->op_anim)) {
            ig_anim_cancel(ctx, rt->op_anim);
            rt->op_anim = IG_ANIM_NULL;
        }
        if (!ig_anim_is_null(rt->ty_anim)) {
            ig_anim_cancel(ctx, rt->ty_anim);
            rt->ty_anim = IG_ANIM_NULL;
        }
        ig_node_set_opacity(ctx, rt->child, target);
        uint32_t cidx = 0u;
        if (ig_node_resolve(ctx, rt->child, &cidx)) {
            ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, cidx);
            if (ext) ext->transform.ty = 0.0f;
        }
    } else {
        rt->op_anim = ig_transition_node(ctx, rt->child, IG_ANIM_PROP_OPACITY,
                                         target, show ? 0.12f : 0.055f, IG_EASE_OUT_CUBIC);
        rt->ty_anim = ig_transition_node(ctx, rt->child, IG_ANIM_PROP_TY,
                                         target_ty, show ? 0.14f : 0.055f, IG_EASE_OUT_CUBIC);
    }
}

static void ig_reveal_on_enter(ig_ev_t *ev, void *ud) {
    ig_reveal_rt_t *rt = (ig_reveal_rt_t *)ud;
    if (!rt) return;
    rt->hovered = true;
    ig_reveal_sync(ev->ctx, rt, true);
}

static void ig_reveal_on_leave(ig_ev_t *ev, void *ud) {
    ig_reveal_rt_t *rt = (ig_reveal_rt_t *)ud;
    if (!rt) return;
    rt->hovered = false;
    ig_reveal_sync(ev->ctx, rt, true);
}

static void ig_reveal_on_focus_cap(ig_ev_t *ev, void *ud) {
    ig_reveal_rt_t *rt = (ig_reveal_rt_t *)ud;
    if (!rt) return;
    rt->focus_within = true;
    ig_reveal_sync(ev->ctx, rt, true);
}

static void ig_reveal_on_blur_cap(ig_ev_t *ev, void *ud) {
    ig_reveal_rt_t *rt = (ig_reveal_rt_t *)ud;
    if (!rt) return;
    rt->focus_within = ig_inter_is_self_or_desc(ev->ctx, ig_focus_get(ev->ctx), rt->host);
    ig_reveal_sync(ev->ctx, rt, true);
}

void ig_hover_reveal_attach(ig_ctx_t *ctx, ig_node_t node) {
    uint32_t cidx = 0u;
    if (!ctx || !ig_node_resolve(ctx, node, &cidx)) return;
    if ((ctx->nodes.style_hot[cidx].flags & IG_SH_HOVER_REVEAL) != 0u) return;

    ig_pointer_events_t base_pe = (ig_pointer_events_t)ctx->nodes.style_hot[cidx].pointer_events;
    ctx->nodes.style_hot[cidx].flags  |= IG_SH_HOVER_REVEAL;
    ctx->nodes.style_hot[cidx].opacity = 0.0f;
    ctx->nodes.style_hot[cidx].pointer_events = (uint8_t)IG_PE_NONE;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);

    /* Prefer nearest interactive ancestor; fall back to immediate parent box */
    ig_node_t par  = ig_node_parent(ctx, node);
    ig_node_t host = par;
    ig_node_t cur  = par;
    int guard = 0;
    while (!ig_node_is_null(cur) && guard++ < 16) {
        uint32_t aidx = 0u;
        if (ig_node_resolve(ctx, cur, &aidx) &&
            (ctx->nodes.style_hot[aidx].flags & IG_SH_INTERACTIVE) != 0u) {
            host = cur;
            break;
        }
        cur = ig_node_parent(ctx, cur);
    }
    if (ig_node_is_null(host)) return;

    ig_reveal_rt_t *rt = (ig_reveal_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_reveal_rt_t));
    if (!rt) return;
    rt->child   = node;
    rt->host    = host;
    rt->base_pe = base_pe;

    for (uint32_t i = 0u; i < ctx->hover_chain_len; i++) {
        if (ig_node_eq(ctx->hover_chain[i], host)) { rt->hovered = true; break; }
    }
    if (ig_inter_is_self_or_desc(ctx, ig_focus_get(ctx), host)) {
        rt->focus_within = true;
    }
    if (rt->hovered || rt->focus_within) {
        ig_reveal_sync(ctx, rt, false);
    }

    ig_node_on_passive(ctx, host, IG_EV_POINTER_ENTER, false, ig_reveal_on_enter,     rt);
    ig_node_on_passive(ctx, host, IG_EV_POINTER_LEAVE, false, ig_reveal_on_leave,     rt);
    ig_node_on_passive(ctx, host, IG_EV_FOCUS,         true,  ig_reveal_on_focus_cap, rt);
    ig_node_on_passive(ctx, host, IG_EV_BLUR,          true,  ig_reveal_on_blur_cap,  rt);
}

/* ==================== Explicit Plain-C Node Decorators ==================== */

void ig_node_set_tooltip(ig_ctx_t *ctx, ig_node_t node, const char *tooltip) {
    ig_build_attach_tooltip_(ctx, node, tooltip);
}

void ig_node_set_menu(ig_ctx_t *ctx, ig_node_t node,
                      const struct ig_menu_item *items, uint32_t count) {
    ig_build_attach_menu_(ctx, node, items, count);
}

typedef struct {
    ig_ev_fn fn;
    void    *ud;
} ig_node_rclick_rt_t;

static void ig_node_rclick_trampoline_(ig_ev_t *ev, void *ud) {
    ig_node_rclick_rt_t *rc = (ig_node_rclick_rt_t *)ud;
    if (!rc || !rc->fn) return;
    rc->fn(ev, rc->ud);
    ev->prevent_default = true;
}

void ig_node_on_click(ig_ctx_t *ctx, ig_node_t node, ig_ev_fn fn, void *ud) {
    uint32_t idx = 0u;
    if (!ctx || !fn || !ig_node_resolve(ctx, node, &idx)) return;
    bool already_inter = (ctx->nodes.style_hot[idx].flags & IG_SH_INTERACTIVE) != 0u;
    bool already_focus = (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_FOCUSABLE) != 0u;
    if (!already_inter && !already_focus) {
        ig_interactive_cfg_t ic = {
            .interactive = true,
            .on_click    = fn,
            .ud          = ud,
        };
        ig_interactive_attach(ctx, node, &ic);
    } else {
        ig_node_on(ctx, node, IG_EV_CLICK, false, fn, ud);
    }
}

void ig_node_on_double_click(ig_ctx_t *ctx, ig_node_t node, ig_ev_fn fn, void *ud) {
    uint32_t idx = 0u;
    if (!ctx || !fn || !ig_node_resolve(ctx, node, &idx)) return;
    bool already_inter = (ctx->nodes.style_hot[idx].flags & IG_SH_INTERACTIVE) != 0u;
    bool already_focus = (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_FOCUSABLE) != 0u;
    if (!already_inter && !already_focus) {
        ig_interactive_cfg_t ic = {
            .interactive     = true,
            .on_double_click = fn,
            .ud              = ud,
        };
        ig_interactive_attach(ctx, node, &ic);
    } else {
        ig_node_on(ctx, node, IG_EV_DBLCLICK, false, fn, ud);
    }
}

void ig_node_on_right_click(ig_ctx_t *ctx, ig_node_t node, ig_ev_fn fn, void *ud) {
    uint32_t idx = 0u;
    if (!ctx || !fn || !ig_node_resolve(ctx, node, &idx)) return;
    ig_node_rclick_rt_t *rc = (ig_node_rclick_rt_t *)ig_scope_alloc(ctx, sizeof(ig_node_rclick_rt_t));
    if (!rc) return;
    rc->fn = fn;
    rc->ud = ud;
    ig_node_on(ctx, node, IG_EV_CONTEXT_MENU, false, ig_node_rclick_trampoline_, rc);
}

void ig_node_set_hover_reveal(ig_ctx_t *ctx, ig_node_t node, bool enabled) {
    uint32_t idx = 0u;
    if (!ctx || !ig_node_resolve(ctx, node, &idx)) return;
    if (enabled) {
        ig_hover_reveal_attach(ctx, node);
    } else {
        ctx->nodes.style_hot[idx].flags &= (uint8_t)~IG_SH_HOVER_REVEAL;
        ig_node_set_opacity(ctx, node, 1.0f);
    }
}
