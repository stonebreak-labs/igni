#include "ig_comp_internal.h"

#include <math.h>
#include <string.h>

/* ==================== 29. Vimium Hint Overlay (f / Ctrl+J) ==================== */

#define IG_HINTS_MAX 81u

typedef struct {
    ig_node_t target;
    ig_node_t badge;
    ig_rect_t vis_rect;
    char      keys[4];
} ig_hint_entry_t;

struct ig_hints {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_hints_t     *next;
    ig_win_t        win;
    ig_scope_t      owner_scope;
    ig_node_t       win_root;
    ig_node_t       portal_root;
    ig_node_t       layer;
    uint32_t        key_lid;
    ig_hint_entry_t entries[IG_HINTS_MAX];
    uint32_t        count;
    char            typed[4];
    uint32_t        typed_len;
    bool            open;
    bool            ovl_counted;
};

static void hints_collect_rec(ig_hints_t *h, uint32_t idx, ig_rect_t win_r) {
    const ig_nodes_soa_t *n = &h->ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(h->ctx, idx)) return;
    uint32_t ast = ig_node_a11y_states(h->ctx, idx);
    if (ast & IG_A11Y_STATE_HIDDEN) return;
    ig_node_t nh = ig_node_from_idx(h->ctx, idx);
    if (ig_node_eq(nh, h->layer)) return;

    if ((ast & IG_A11Y_STATE_FOCUSABLE) &&
        !(ast & IG_A11Y_STATE_DISABLED) &&
        h->count < IG_HINTS_MAX) {
        ig_rect_t vis = ig_rect_intersect(n->layout_out[idx].rect, n->layout_out[idx].clip_rect);
        vis = ig_rect_intersect(vis, win_r);
        if (vis.w >= 4.0f && vis.h >= 4.0f) {
            h->entries[h->count].target   = nh;
            h->entries[h->count].vis_rect = vis;
            h->count++;
        }
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        hints_collect_rec(h, c, win_r);
    }
}

static void hints_rebuild_badges(ig_hints_t *h) {
    static const char k_home[] = "asdfghjkl";
    ig_node_clear_children(h->ctx, h->layer);
    h->count     = 0u;
    h->typed[0]  = '\0';
    h->typed_len = 0u;

    ig_node_t proot = ig_node_is_alive(h->ctx, h->portal_root) ? h->portal_root : h->win_root;
    if (ig_node_is_alive(h->ctx, h->layer) && ig_node_is_alive(h->ctx, proot) &&
        !ig_node_eq(ig_node_parent(h->ctx, h->layer), proot)) {
        ig_node_append(h->ctx, proot, h->layer);
    }
    ig_rect_t bounds = ig_comp_portal_bounds(h->ctx, h->win, proot);

    ig_node_t scope = ig_focus_trap_current(h->ctx);
    if (ig_node_is_null(scope)) scope = proot;
    uint32_t ridx = 0u;
    if (ig_node_resolve(h->ctx, scope, &ridx)) hints_collect_rec(h, ridx, bounds);

    float rem = (h->ctx->tokens.rem_px > 1.0f) ? h->ctx->tokens.rem_px : 14.0f;
    bool two_char = (h->count > 9u);
    float est_bw = ceilf(rem * (two_char ? 1.95f : 1.45f));
    float est_bh = ceilf(rem * 1.45f);
    for (uint32_t i = 0u; i < h->count; i++) {
        if (!two_char) {
            h->entries[i].keys[0] = k_home[i % 9u];
            h->entries[i].keys[1] = '\0';
        } else {
            h->entries[i].keys[0] = k_home[(i / 9u) % 9u];
            h->entries[i].keys[1] = k_home[i % 9u];
            h->entries[i].keys[2] = '\0';
        }
        ig_rect_t vr = h->entries[i].vis_rect;
        float bx = ig_clampf(vr.x - bounds.x, 2.0f, fmaxf(2.0f, bounds.w - est_bw - 2.0f));
        float by = ig_clampf(vr.y - bounds.y, 2.0f, fmaxf(2.0f, bounds.h - est_bh - 2.0f));
        ig_node_t b = ig_node_create(h->ctx, IG_NODE_BOX);
        ig_node_append(h->ctx, h->layer, b);
        {
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.inset_x = ig_px(bx);
            li.inset_y = ig_px(by);
            li.pad     = ig_pad_xy_rem(0.35f, 0.1f);
            ig_node_set_layout(h->ctx, b, &li);
            ig_style_t st = ig_style_default();
            st.bg_kind        = IG_BG_SOLID;
            st.bg_tok         = IG_TOK_ACCENT;
            st.radius         = ig_radii_all(h->ctx->tokens.rad_sm);
            st.elev           = IG_ELEV_2;
            st.inner_rim      = 0.18f;
            st.pointer_events = IG_PE_NONE;
            ig_node_set_style(h->ctx, b, &st);
        }
        IG_MOUNT(h->ctx, b) {
            ig_build_text(h->ctx, h->entries[i].keys, &(const ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_ON, .monospace = true, .non_selectable = true,
            });
        }
        h->entries[i].badge = b;
    }
}

static bool hints_any_open_on_win(const ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return false;
    for (const ig_hints_t *it = (const ig_hints_t *)ctx->hints_head; it; it = it->next) {
        if (it->win.raw == win.raw && it->open) return true;
    }
    return false;
}

static ig_hints_t *hints_pick_shortcut_target(const ig_ctx_t *ctx, ig_win_t win,
                                              ig_node_t ev_target, bool bare_key) {
    if (!ctx) return NULL;
    ig_hints_t *best = NULL;
    ig_scoped_ovl_rank_t best_rank = { 0u, 0u, 0u, 0u };
    for (ig_hints_t *it = (ig_hints_t *)ctx->hints_head; it; it = it->next) {
        if (it->win.raw != win.raw) continue;
        ig_node_t proot = ig_node_is_alive(ctx, it->portal_root) ? it->portal_root : it->win_root;
        ig_scoped_ovl_rank_t rk;
        if (!ig_comp_scoped_ovl_rank(ctx, proot, ev_target, bare_key, &rk)) continue;
        if (!best || ig_comp_scoped_ovl_rank_better(rk, best_rank)) {
            best      = it;
            best_rank = rk;
        }
    }
    return best;
}

static void hints_key_cap(ig_ev_t *ev, void *ud) {
    ig_hints_t *h = (ig_hints_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    uint32_t sflags = ig_ctx_shortcut_flags(ev->ctx);
    bool is_ctrl_j = !(sflags & IG_SHORTCUT_DISABLE_CTRL_J) &&
                     (ev->mods & IG_MOD_CTRL) != 0u && ch == 'j';
    bool is_bare_f = !is_ctrl_j && !(sflags & IG_SHORTCUT_DISABLE_BARE_KEYS) &&
                     ch == 'f' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u &&
                     !ig_focus_is_text_input(ev->ctx);

    if (is_ctrl_j) {
        if (h->open) {
            ig_hints_close(h);
            ev->stop_propagation = true; ev->prevent_default = true;
            return;
        }
        if (hints_any_open_on_win(ev->ctx, ev->win)) return;
        if (hints_pick_shortcut_target(ev->ctx, ev->win, ev->target, false) == h) {
            ig_hints_open(h);
            ev->stop_propagation = true; ev->prevent_default = true;
        }
        return;
    }
    if (!h->open && is_bare_f) {
        if (hints_any_open_on_win(ev->ctx, ev->win)) return;
        if (hints_pick_shortcut_target(ev->ctx, ev->win, ev->target, true) == h) {
            ig_hints_open(h);
            ev->stop_propagation = true; ev->prevent_default = true;
        }
        return;
    }
    if (!h->open) return;

    if (ev->key == IG_KEY_ESCAPE) {
        ig_hints_close(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ev->key == IG_KEY_BACKSPACE && h->typed_len > 0u) {
        h->typed[--h->typed_len] = '\0';
        for (uint32_t i = 0u; i < h->count; i++) {
            bool match = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            ig_node_set_display(h->ctx, h->entries[i].badge, match ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ch >= 'a' && ch <= 'z' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT)) == 0u) {
        if (h->typed_len < 2u) {
            h->typed[h->typed_len++] = (char)ch;
            h->typed[h->typed_len]   = '\0';
        }
        uint32_t matches = 0u;
        int32_t  exact   = -1;
        for (uint32_t i = 0u; i < h->count; i++) {
            bool pref = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            ig_node_set_display(h->ctx, h->entries[i].badge, pref ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            if (pref) matches++;
            if (strcmp(h->entries[i].keys, h->typed) == 0) exact = (int32_t)i;
        }
        if (exact >= 0) {
            ig_node_t tgt = h->entries[exact].target;
            ig_hints_close(h);
            if (ig_node_is_alive(h->ctx, tgt)) {
                ig_focus_enter_keyboard_mode(h->ctx);
                ig_focus_set(h->ctx, tgt);
                ig_a11y_info_t info;
                if (ig_a11y_get_info(h->ctx, tgt, &info) && info.role != IG_A11Y_ROLE_TEXTBOX) {
                    ig_ev_t clk;
                    memset(&clk, 0, sizeof(clk));
                    clk.win         = h->win;
                    clk.type        = IG_EV_CLICK;
                    clk.target      = tgt;
                    clk.click_count = 1u;
                    clk.time_ms     = ev->time_ms;
                    ig_event_dispatch(h->ctx, &clk);
                }
            }
        } else if (matches == 0u) {
            ig_hints_close(h);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void hints_cleanup(void *ud) {
    ig_hints_t *h = (ig_hints_t *)ud;
    if (!h) return;
    ig_comp_ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, false);
    if (h->ctx) {
        ig_hints_t **pp = (ig_hints_t **)&h->ctx->hints_head;
        while (*pp) {
            if (*pp == h) { *pp = h->next; break; }
            pp = &(*pp)->next;
        }
        for (uint32_t i = 0u; i < h->ctx->wins.count; i++) {
            if (h->ctx->wins.svc_hints[i] == h) h->ctx->wins.svc_hints[i] = NULL;
        }
    }
    if (h->key_lid && ig_node_is_alive(h->ctx, h->win_root)) ig_node_off(h->ctx, h->win_root, h->key_lid);
    if (ig_node_is_alive(h->ctx, h->layer)) ig_node_destroy(h->ctx, h->layer);
    ig_alloc_t a = h->alloc;
    ig_mem_free(&a, h);
}

static bool hints_ensure_layer(ig_hints_t *h) {
    if (!h || !h->ctx) return false;
    ig_ctx_t *ctx = h->ctx;
    ig_node_t wroot = ig_win_root(ctx, h->win);
    if (!ig_node_is_alive(ctx, wroot)) return false;
    h->win_root = wroot;
    ig_node_t proot = ig_node_is_alive(ctx, h->portal_root) ? h->portal_root : wroot;
    if (ig_node_is_alive(ctx, h->layer)) {
        if (!ig_node_eq(ig_node_parent(ctx, h->layer), proot)) {
            ig_node_append(ctx, proot, h->layer);
        }
        return true;
    }
    ig_scope_t sc = ig_scope_is_alive(ctx, h->owner_scope) ? h->owner_scope : IG_SCOPE_NULL;
    if (ig_scope_is_null(sc)) {
        uint32_t widx = 0u;
        if (ig_win_resolve(ctx, h->win, &widx)) sc = ig_comp_win_ensure_svc_scope(ctx, widx);
    }
    bool pushed = false;
    if (!ig_scope_is_null(sc)) { ig_scope_push(ctx, sc); pushed = true; }
    ig_node_t saved_last = ctx->build_last;
    h->layer = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, h->layer);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(0.0f);
        li.inset_y = ig_px(0.0f);
        li.width   = ig_pct(100.0f);
        li.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, h->layer, &li);
        ig_style_t st = ig_style_default();
        st.z_index        = 940;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, h->layer, &st);
    }
    ctx->build_last = saved_last;
    if (pushed) ig_scope_pop(ctx);
    return ig_node_is_alive(ctx, h->layer);
}

ig_hints_t *ig_hints_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_node_t proot = ig_comp_find_portal_root(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    ig_hints_t *h = (ig_hints_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_hints_t));
    if (!h) return NULL;
    h->alloc       = ctx->alloc;
    h->ctx         = ctx;
    h->win         = win;
    h->owner_scope = ig_scope_current(ctx);
    h->win_root    = wroot;
    h->portal_root = proot;
    (void)hints_ensure_layer(h);
    h->next = (ig_hints_t *)ctx->hints_head;
    ctx->hints_head = h;
    h->key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true, hints_key_cap, h);
    ig_on_cleanup(ctx, hints_cleanup, h);
    return h;
}

void ig_hints_open(ig_hints_t *h) {
    if (!h || !hints_ensure_layer(h)) return;
    h->open = true;
    ig_focus_enter_keyboard_mode(h->ctx);
    ig_comp_ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, true);
    hints_rebuild_badges(h);
    ig_node_set_display(h->ctx, h->layer, IG_DISPLAY_FLEX);
}

void ig_hints_close(ig_hints_t *h) {
    if (!h) return;
    h->open = false;
    ig_comp_ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, false);
    h->typed_len = 0u;
    h->typed[0]  = '\0';
    ig_node_set_display(h->ctx, h->layer, IG_DISPLAY_NONE);
}

void ig_hints_toggle(ig_hints_t *h) {
    if (!h) return;
    if (h->open) ig_hints_close(h);
    else         ig_hints_open(h);
}

bool ig_hints_is_open(const ig_hints_t *h) { return h ? h->open : false; }
uint32_t ig_hints_count(const ig_hints_t *h) { return h ? h->count : 0u; }
const char *ig_hints_key_for_index(const ig_hints_t *h, uint32_t idx) {
    return (h && idx < h->count) ? h->entries[idx].keys : "";
}

ig_hints_t *ig_win_hints_peek(const ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx || ig_win_is_null(win)) return NULL;
    uint32_t widx = ig_handle_idx(win.raw);
    if (widx >= ctx->wins.count || !ctx->wins.alive[widx] ||
        ctx->wins.generation[widx] != ig_handle_gen(win.raw)) {
        return NULL;
    }
    return (ig_hints_t *)ctx->wins.svc_hints[widx];
}

ig_hints_t *ig_win_hints(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_hints[widx]) {
        ig_hints_t *h = (ig_hints_t *)ctx->wins.svc_hints[widx];
        ig_node_t proot = ig_comp_resolve_builder_portal_root(ctx, h->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            h->portal_root = proot;
            if (ig_node_is_alive(ctx, h->layer) && !ig_node_eq(ig_node_parent(ctx, h->layer), proot)) {
                ig_node_append(ctx, proot, h->layer);
            }
        }
        return h;
    }
    ig_scope_t sc = ig_comp_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_hints_t *svc = ig_hints_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_hints[widx] = svc;
    return svc;
}
