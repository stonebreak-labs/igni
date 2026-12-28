#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Shared Helpers ==================== */

ig_color_tok_t ig_comp_tone_fg_tok(ig_tone_t tone) {
    switch (tone) {
        case IG_TONE_ACCENT:  return IG_TOK_ACCENT_FG;
        case IG_TONE_SUCCESS: return IG_TOK_SUCCESS_FG;
        case IG_TONE_WARNING: return IG_TOK_WARNING_FG;
        case IG_TONE_DANGER:  return IG_TOK_DANGER_FG;
        case IG_TONE_MUTED:   return IG_TOK_FG_SECONDARY;
        case IG_TONE_DEFAULT:
        default:               return IG_TOK_FG_PRIMARY;
    }
}

ig_color_tok_t ig_comp_tone_fill_tok(ig_tone_t tone) {
    switch (tone) {
        case IG_TONE_SUCCESS: return IG_TOK_SUCCESS_FG;
        case IG_TONE_WARNING: return IG_TOK_WARNING_FG;
        case IG_TONE_DANGER:  return IG_TOK_DANGER_FG;
        case IG_TONE_MUTED:   return IG_TOK_FG_SECONDARY;
        case IG_TONE_ACCENT:
        case IG_TONE_DEFAULT:
        default:              return IG_TOK_ACCENT;
    }
}

ig_rgba_t ig_comp_tone_color_resolved(const ig_tokens_t *tok, ig_tone_t tone) {
    if (!tok) return ig_rgba(0.22f, 0.74f, 0.97f, 1.0f);
    switch (tone) {
        case IG_TONE_SUCCESS: return tok->success_fg;
        case IG_TONE_WARNING: return tok->warning_fg;
        case IG_TONE_DANGER:  return tok->danger_fg;
        case IG_TONE_MUTED:   return tok->fg_secondary;
        case IG_TONE_ACCENT:
        case IG_TONE_DEFAULT:
        default:               return tok->accent;
    }
}

ig_node_t ig_comp_find_win_root(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    while (!ig_node_is_null(cur)) {
        ig_node_t p = ig_node_parent(ctx, cur);
        if (ig_node_is_null(p)) return cur;
        cur = p;
    }
    return IG_NODE_NULL;
}

ig_node_t ig_comp_find_portal_root(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_is_portal_root(ctx, cur)) return cur;
        cur = ig_node_parent(ctx, cur);
    }
    return ig_comp_find_win_root(ctx, node);
}

ig_node_t ig_comp_resolve_builder_portal_root(const ig_ctx_t *ctx, ig_node_t fallback_wroot) {
    ig_node_t bpar = ig_builder_parent(ctx);
    if (ig_node_is_null(bpar)) return IG_NODE_NULL;
    ig_node_t pr = ig_comp_find_portal_root(ctx, bpar);
    return ig_node_is_alive(ctx, pr) ? pr : fallback_wroot;
}

ig_rect_t ig_comp_portal_bounds(const ig_ctx_t *ctx, ig_win_t win, ig_node_t proot) {
    if (ctx && ig_node_is_alive(ctx, proot)) {
        ig_rect_t pr = ig_node_rect(ctx, proot);
        if (pr.w >= 1.0f && pr.h >= 1.0f) return pr;
    }
    float ww = 800.0f, wh = 600.0f;
    if (ctx && !ig_win_is_null(win)) ig_win_size(ctx, win, &ww, &wh);
    ig_rect_t r = { 0.0f, 0.0f, ww, wh };
    return r;
}

ig_win_t ig_comp_find_win_handle(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_WIN_NULL;
    uint32_t widx = ctx->nodes.window_idx[idx];
    if (widx >= ctx->wins.count || !ctx->wins.alive[widx]) return IG_WIN_NULL;
    ig_win_t w = { ig_handle_make(widx, ctx->wins.generation[widx]) };
    return w;
}

bool ig_comp_node_is_descendant_of(const ig_ctx_t *ctx, ig_node_t node, ig_node_t anc) {
    ig_node_t cur = node;
    while (!ig_node_is_null(cur)) {
        if (ig_node_eq(cur, anc)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

bool ig_comp_node_in_popover(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        uint32_t idx = 0u;
        if (!ig_node_resolve(ctx, cur, &idx)) break;
        const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
        if (lx && (lx->anchor_flags & IG_ANCHOR_F_POPOVER) != 0u) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

uint32_t ig_comp_node_depth(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t depth = 0u;
    ig_node_t cur = node;
    while (!ig_node_is_null(cur) && depth < 256u) {
        ig_node_t p = ig_node_parent(ctx, cur);
        if (ig_node_is_null(p)) break;
        depth++;
        cur = p;
    }
    return depth;
}

bool ig_comp_scoped_ovl_rank(const ig_ctx_t *ctx, ig_node_t portal_root,
                             ig_node_t ev_target, bool bare_key,
                             ig_scoped_ovl_rank_t *out) {
    if (!ctx || !out || !ig_node_is_alive(ctx, portal_root)) return false;
    if (!ig_node_is_effectively_visible(ctx, portal_root)) return false;
    bool in_pop = ig_comp_node_in_popover(ctx, portal_root);
    if (bare_key) {
        ig_overlay_layer_t gate = in_pop ? IG_OVL_POPOVER : IG_OVL_COUNT;
        if (ig_comp_ovl_higher_open(ctx, gate)) return false;
    }
    ig_node_t trap = ig_focus_trap_current(ctx);
    ig_node_t foc  = ig_focus_get(ctx);
    ig_node_t ref  = ig_node_is_alive(ctx, foc) ? foc : ev_target;
    out->in_trap    = (!ig_node_is_null(trap) && ig_comp_node_is_descendant_of(ctx, portal_root, trap)) ? 1u : 0u;
    out->in_popover = in_pop ? 1u : 0u;
    out->focus_in   = (!ig_node_is_null(ref) && ig_comp_node_is_descendant_of(ctx, ref, portal_root)) ? 1u : 0u;
    out->depth      = ig_comp_node_depth(ctx, portal_root);
    return true;
}

bool ig_comp_scoped_ovl_rank_better(ig_scoped_ovl_rank_t a, ig_scoped_ovl_rank_t b) {
    if (a.in_trap    != b.in_trap)    return a.in_trap    > b.in_trap;
    if (a.in_popover != b.in_popover) return a.in_popover > b.in_popover;
    if (a.focus_in   != b.focus_in)   return a.focus_in   > b.focus_in;
    return a.depth > b.depth;
}

void ig_comp_ovl_set_open(ig_ctx_t *ctx, ig_overlay_layer_t layer, bool *counted, bool open) {
    if (!ctx || !counted || (uint32_t)layer >= (uint32_t)IG_OVL_COUNT) return;
    if (open && !*counted) {
        ctx->overlay_open[layer]++;
        *counted = true;
    } else if (!open && *counted) {
        if (ctx->overlay_open[layer] > 0u) ctx->overlay_open[layer]--;
        *counted = false;
    }
}

bool ig_comp_ovl_higher_open(const ig_ctx_t *ctx, ig_overlay_layer_t my_layer) {
    if (!ctx) return false;
    for (uint32_t i = 0u; i < (uint32_t)my_layer; i++) {
        if (ctx->overlay_open[i] > 0u) return true;
    }
    return false;
}


ig_scope_t ig_comp_win_ensure_svc_scope(ig_ctx_t *ctx, uint32_t widx) {
    if (ig_scope_is_null(ctx->wins.svc_scope[widx]) ||
        !ig_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        ctx->wins.svc_scope[widx] = ig_scope_create(ctx, ctx->root_scope);
    }
    return ctx->wins.svc_scope[widx];
}

/* ==================== 26. Viewport-Clamped Tooltip Manager ==================== */

typedef struct ig_tip_bind ig_tip_bind_t;

struct ig_tooltip_mgr {
    ig_alloc_t     alloc;
    ig_ctx_t      *ctx;
    ig_win_t       win;
    ig_node_t      win_root;
    ig_node_t      portal_root;
    ig_node_t      tip_box;
    ig_node_t      tip_txt;
    ig_node_t      active_target;
    ig_node_t      pending_target;
    char          *pending_text;
    ig_timer_t     pending_timer;
    uint64_t       delay_ms;
    ig_tip_bind_t *binds_head;
};

struct ig_tip_bind {
    ig_alloc_t        alloc;
    ig_tooltip_mgr_t *mgr;
    ig_tip_bind_t    *prev;
    ig_tip_bind_t    *next;
    ig_node_t         target;
    char             *text;
};

static void tip_cancel_pending(ig_tooltip_mgr_t *m) {
    if (!m) return;
    if (!ig_timer_is_null(m->pending_timer)) {
        if (m->ctx) ig_timer_cancel(m->ctx, m->pending_timer);
        m->pending_timer = IG_TIMER_NULL;
    }
    m->pending_target = IG_NODE_NULL;
    if (m->pending_text) {
        ig_mem_free(&m->alloc, m->pending_text);
        m->pending_text = NULL;
    }
}

static void tip_mgr_cleanup(void *ud) {
    ig_tooltip_mgr_t *m = (ig_tooltip_mgr_t *)ud;
    if (!m) return;
    tip_cancel_pending(m);
    for (ig_tip_bind_t *b = m->binds_head; b; b = b->next) {
        b->mgr = NULL;
    }
    m->binds_head = NULL;
    if (m->ctx) {
        for (uint32_t i = 0u; i < m->ctx->wins.count; i++) {
            if (m->ctx->wins.svc_tooltips[i] == m) m->ctx->wins.svc_tooltips[i] = NULL;
        }
    }
    if (ig_node_is_alive(m->ctx, m->tip_box)) ig_node_destroy(m->ctx, m->tip_box);
    ig_alloc_t a = m->alloc;
    ig_mem_free(&a, m);
}

static void tip_bind_free(void *ud) {
    ig_tip_bind_t *b = (ig_tip_bind_t *)ud;
    if (!b) return;
    if (b->mgr) {
        ig_tooltip_hide_for(b->mgr, b->target);
        if (b->prev) b->prev->next = b->next;
        else if (b->mgr->binds_head == b) b->mgr->binds_head = b->next;
        if (b->next) b->next->prev = b->prev;
        b->mgr = NULL;
    }
    ig_alloc_t a = b->alloc;
    ig_mem_free(&a, b->text);
    ig_mem_free(&a, b);
}

static void tip_delay_timer_cb(ig_ctx_t *ctx, void *ud) {
    ig_tooltip_mgr_t *m = (ig_tooltip_mgr_t *)ud;
    if (!m) return;
    m->pending_timer = IG_TIMER_NULL;
    ig_node_t target = m->pending_target;
    char      *text   = m->pending_text;
    m->pending_target = IG_NODE_NULL;
    m->pending_text   = NULL;
    if (text && text[0] && ig_node_is_alive(ctx, target)) {
        ig_tooltip_show_for(m, target, text);
    }
    ig_mem_free(&m->alloc, text);
}

static void tip_schedule_show(ig_tooltip_mgr_t *m, ig_node_t target, const char *text) {
    if (!m || !text || !text[0] || !ig_node_is_alive(m->ctx, target)) return;
    if (m->delay_ms == 0u) {
        ig_tooltip_show_for(m, target, text);
        return;
    }
    tip_cancel_pending(m);
    if (!ig_node_is_null(m->active_target) && !ig_node_eq(m->active_target, target)) {
        m->active_target = IG_NODE_NULL;
        ig_node_set_display(m->ctx, m->tip_box, IG_DISPLAY_NONE);
        ig_node_t park = ig_node_is_alive(m->ctx, m->portal_root) ? m->portal_root : m->win_root;
        if (ig_node_is_alive(m->ctx, m->tip_box) && ig_node_is_alive(m->ctx, park) &&
            !ig_node_eq(ig_node_parent(m->ctx, m->tip_box), park)) {
            ig_node_append(m->ctx, park, m->tip_box);
        }
    }
    m->pending_target = target;
    m->pending_text   = ig_strdup_alloc(&m->alloc, text);
    m->pending_timer  = ig_timer_after(m->ctx, m->delay_ms, tip_delay_timer_cb, m);
}

static void tip_enter(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_tip_bind_t *b = (ig_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    tip_schedule_show(b->mgr, b->target, b->text);
}

static void tip_focus_show(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx || !ev->ctx->keyboard_mode) return;
    ig_tip_bind_t *b = (ig_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    ig_tooltip_show_for(b->mgr, b->target, b->text);
}

static void tip_hide(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_tip_bind_t *b = (ig_tip_bind_t *)ud;
    if (!b || !b->mgr) return;
    ig_tooltip_hide_for(b->mgr, b->target);
}

static bool tip_ensure_nodes(ig_tooltip_mgr_t *m, ig_node_t host) {
    if (!m || !m->ctx || !ig_node_is_alive(m->ctx, host)) return false;
    ig_ctx_t *ctx = m->ctx;
    if (ig_node_is_alive(ctx, m->tip_box) && ig_node_is_alive(ctx, m->tip_txt)) {
        if (!ig_node_eq(ig_node_parent(ctx, m->tip_box), host)) {
            ig_node_append(ctx, host, m->tip_box);
        }
        return true;
    }
    if (ig_node_is_alive(ctx, m->tip_box)) ig_node_destroy(ctx, m->tip_box);
    ig_scope_t sc = ctx->root_scope;
    uint32_t widx = 0u;
    if (ig_win_resolve(ctx, m->win, &widx) &&
        !ig_scope_is_null(ctx->wins.svc_scope[widx]) &&
        ig_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        sc = ctx->wins.svc_scope[widx];
    }
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    m->tip_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, host, m->tip_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor_side      = IG_SIDE_TOP;
        li.anchor_offset_px = 6.0f;
        li.flip_clamp       = true;
        li.pad              = ig_pad_xy_rem(0.6f, 0.35f);
        li.max_w            = ig_rem(18.0f);
        ig_node_set_layout(ctx, m->tip_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_sm);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.14f;
        st.backdrop_blur_px = 16.0f;
        st.z_index          = 920;
        st.pointer_events   = IG_PE_NONE;
        ig_node_set_style(ctx, m->tip_box, &st);
        ig_a11y_set_role(ctx, m->tip_box, IG_A11Y_ROLE_TOOLTIP);
    }
    IG_MOUNT(ctx, m->tip_box) {
        m->tip_txt = ig_build_text(ctx, "", &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .non_selectable = true,
        });
        ig_node_set_pointer_events(ctx, m->tip_txt, IG_PE_NONE);
    }
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    return ig_node_is_alive(ctx, m->tip_box) && ig_node_is_alive(ctx, m->tip_txt);
}

ig_tooltip_mgr_t *ig_tooltip_mgr_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_tooltip_mgr_t *m = (ig_tooltip_mgr_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tooltip_mgr_t));
    if (!m) return NULL;
    ig_node_t proot = ig_comp_find_portal_root(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    m->alloc       = ctx->alloc;
    m->ctx         = ctx;
    m->win         = win;
    m->win_root    = wroot;
    m->portal_root = proot;
    m->delay_ms    = 450u;
    (void)tip_ensure_nodes(m, proot);
    ig_on_cleanup(ctx, tip_mgr_cleanup, m);
    return m;
}

void ig_tooltip_mgr_set_delay_ms(ig_tooltip_mgr_t *mgr, uint64_t delay_ms) {
    if (mgr) mgr->delay_ms = delay_ms;
}

void ig_tooltip_show_for(ig_tooltip_mgr_t *mgr, ig_node_t target, const char *text) {
    if (!mgr || !text || !text[0] || !ig_node_is_alive(mgr->ctx, target)) return;
    tip_cancel_pending(mgr);
    ig_node_t proot = ig_comp_find_portal_root(mgr->ctx, target);
    if (!ig_node_is_alive(mgr->ctx, proot)) proot = mgr->win_root;
    if (!tip_ensure_nodes(mgr, proot)) return;
    mgr->active_target = target;
    ig_node_set_text(mgr->ctx, mgr->tip_txt, text);
    uint32_t tidx = 0u;
    if (ig_node_resolve(mgr->ctx, mgr->tip_box, &tidx)) {
        ig_layout_ext_t *tlx = ig_node_layout_ext_ensure(mgr->ctx, tidx);
        if (tlx) tlx->anchor = target;
        mgr->ctx->nodes.layout_hot[tidx].display = (uint8_t)IG_DISPLAY_FLEX;
        ig_node_mark_dirty(mgr->ctx, mgr->tip_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

void ig_tooltip_hide_for(ig_tooltip_mgr_t *mgr, ig_node_t target) {
    if (!mgr) return;
    if (ig_node_eq(mgr->pending_target, target)) {
        tip_cancel_pending(mgr);
    }
    if (ig_node_eq(mgr->active_target, target)) {
        mgr->active_target = IG_NODE_NULL;
        uint32_t tidx = 0u;
        if (ig_node_resolve(mgr->ctx, mgr->tip_box, &tidx)) {
            ig_layout_ext_t *tlx = ig_node_layout_ext_mut_if(mgr->ctx, tidx);
            if (tlx) {
                tlx->anchor               = IG_NODE_NULL;
                tlx->has_last_anchor_rect = false;
            }
            ig_node_set_display(mgr->ctx, mgr->tip_box, IG_DISPLAY_NONE);
        }
        ig_node_t park = ig_node_is_alive(mgr->ctx, mgr->portal_root) ? mgr->portal_root : mgr->win_root;
        if (ig_node_is_alive(mgr->ctx, mgr->tip_box) && ig_node_is_alive(mgr->ctx, park) &&
            !ig_node_eq(ig_node_parent(mgr->ctx, mgr->tip_box), park)) {
            ig_node_append(mgr->ctx, park, mgr->tip_box);
        }
    }
}

bool ig_tooltip_is_visible(const ig_tooltip_mgr_t *mgr) {
    if (!mgr || !mgr->ctx) return false;
    if (!ig_node_is_alive(mgr->ctx, mgr->active_target)) return false;
    uint32_t tidx = 0u;
    if (!ig_node_resolve(mgr->ctx, mgr->tip_box, &tidx)) return false;
    return mgr->ctx->nodes.layout_hot[tidx].display != (uint8_t)IG_DISPLAY_NONE;
}

const char *ig_tooltip_active_text(const ig_tooltip_mgr_t *mgr) {
    if (!ig_tooltip_is_visible(mgr)) return "";
    return ig_node_get_text(mgr->ctx, mgr->tip_txt);
}

ig_rect_t ig_tooltip_active_rect(const ig_tooltip_mgr_t *mgr) {
    ig_rect_t z = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!ig_tooltip_is_visible(mgr)) return z;
    return ig_node_rect(mgr->ctx, mgr->tip_box);
}

ig_node_t ig_tooltip_active_target(const ig_tooltip_mgr_t *mgr) {
    if (!ig_tooltip_is_visible(mgr)) return IG_NODE_NULL;
    return mgr->active_target;
}

static void ellipsis_tip_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    ig_ctx_t *ctx = ev->ctx;
    ig_node_t node = ev->current_target;
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (!cn || (cn->overflow != IG_TEXT_ELLIPSIS && !(cn->wrap && cn->max_lines > 0u))) return;
    if (ev->type == IG_EV_FOCUS && !ctx->keyboard_mode) return;
    if (!ig_text_node_is_truncated(ctx, idx)) return;
    ig_win_t win = !ig_win_is_null(ev->win) ? ev->win : ig_comp_find_win_handle(ctx, node);
    if (ig_win_is_null(win)) return;
    ig_tooltip_mgr_t *mgr = ig_win_tooltips(ctx, win);
    if (mgr && cn->text) {
        if (ev->type == IG_EV_FOCUS) {
            ig_tooltip_show_for(mgr, node, cn->text);
        } else {
            tip_schedule_show(mgr, node, cn->text);
        }
    }
}

static void ellipsis_tip_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    ig_ctx_t *ctx = ev->ctx;
    ig_node_t node = ev->current_target;
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_win_t win = !ig_win_is_null(ev->win) ? ev->win : ig_comp_find_win_handle(ctx, node);
    uint32_t widx = 0u;
    if (ig_win_resolve(ctx, win, &widx) && ctx->wins.svc_tooltips[widx]) {
        ig_tooltip_hide_for((ig_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx], node);
    }
}

void ig_ellipsis_wire_tooltip(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || !ig_node_is_alive(ctx, node)) return;
    ig_node_on_passive(ctx, node, IG_EV_POINTER_ENTER, false, ellipsis_tip_enter, NULL);
    ig_node_on_passive(ctx, node, IG_EV_POINTER_LEAVE, false, ellipsis_tip_leave, NULL);
    ig_node_on_passive(ctx, node, IG_EV_POINTER_DOWN,  false, ellipsis_tip_leave, NULL);
    ig_node_on_passive(ctx, node, IG_EV_CLICK,         false, ellipsis_tip_leave, NULL);
    ig_node_on_passive(ctx, node, IG_EV_FOCUS,         false, ellipsis_tip_enter, NULL);
    ig_node_on_passive(ctx, node, IG_EV_BLUR,          false, ellipsis_tip_leave, NULL);
}

void ig_tooltip_attach(ig_tooltip_mgr_t *mgr, ig_node_t target, const char *text) {
    if (!mgr || !text || !text[0] || !ig_node_is_alive(mgr->ctx, target)) return;
    ig_tip_bind_t *b = (ig_tip_bind_t *)ig_mem_calloc(&mgr->alloc, 1u, sizeof(ig_tip_bind_t));
    if (!b) return;
    b->alloc  = mgr->alloc;
    b->mgr    = mgr;
    b->target = target;
    b->text   = ig_strdup_alloc(&mgr->alloc, text);
    b->next   = mgr->binds_head;
    if (mgr->binds_head) mgr->binds_head->prev = b;
    mgr->binds_head = b;
    ig_on_cleanup(mgr->ctx, tip_bind_free, b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_POINTER_ENTER, false, tip_enter,      b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_POINTER_LEAVE, false, tip_hide,       b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_POINTER_DOWN,  false, tip_hide,       b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_CLICK,         false, tip_hide,       b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_FOCUS,         false, tip_focus_show, b);
    ig_node_on_passive(mgr->ctx, target, IG_EV_BLUR,          false, tip_hide,       b);
}


ig_tooltip_mgr_t *ig_win_tooltips(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_tooltips[widx]) {
        ig_tooltip_mgr_t *m = (ig_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx];
        ig_node_t proot = ig_comp_resolve_builder_portal_root(ctx, m->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            m->portal_root = proot;
            if (ig_node_is_null(m->active_target) && ig_node_is_alive(ctx, m->tip_box) &&
                !ig_node_eq(ig_node_parent(ctx, m->tip_box), proot)) {
                ig_node_append(ctx, proot, m->tip_box);
            }
        }
        return m;
    }
    ig_scope_t sc = ig_comp_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_tooltip_mgr_t *svc = ig_tooltip_mgr_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_tooltips[widx] = svc;
    return svc;
}

ig_tooltip_mgr_t *ig_win_tooltips_peek(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    return (ig_tooltip_mgr_t *)ctx->wins.svc_tooltips[widx];
}
