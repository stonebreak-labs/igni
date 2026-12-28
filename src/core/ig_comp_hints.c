#include "ig_comp_internal.h"

#include <math.h>
#include <string.h>

/* ==================== 29. Vimium Hint Overlay (f / Ctrl+J) ==================== */

#define IG_HINTS_MAX 81u

typedef struct {
    ig_node_t target;
    ig_node_t badge;
    ig_node_t ch_first;
    ig_rect_t vis_rect;
    ig_rect_t clamp_rect;
    ig_rect_t core_rect;
    ig_rect_t badge_rect;
    float     prominence;
    uint32_t  dom_order;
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
    uint32_t        ptr_lid;
    ig_hint_entry_t entries[IG_HINTS_MAX];
    uint32_t        count;
    char            typed[4];
    uint32_t        typed_len;
    bool            open;
    bool            ovl_counted;
};

static float hints_overlap_area(ig_rect_t a, ig_rect_t b) {
    float x0 = fmaxf(a.x, b.x);
    float y0 = fmaxf(a.y, b.y);
    float x1 = fminf(a.x + a.w, b.x + b.w);
    float y1 = fminf(a.y + a.h, b.y + b.h);
    return (x1 > x0 && y1 > y0) ? (x1 - x0) * (y1 - y0) : 0.0f;
}

static float hints_compute_prominence(const ig_ctx_t *ctx, uint32_t idx,
                                      ig_rect_t vis, ig_rect_t bounds) {
    float score = 0.0f;
    const ig_style_hot_t *st = &ctx->nodes.style_hot[idx];
    if (st->bg_tok == (uint8_t)IG_TOK_ACCENT || st->bg_tok == (uint8_t)IG_TOK_DANGER_BG) {
        score += 45.0f;
    } else if (st->bg_tok == (uint8_t)IG_TOK_SURFACE_TINTED) {
        score += 18.0f;
    }

    ig_a11y_role_t role = ig_node_a11y_role(ctx, idx);
    switch (role) {
        case IG_A11Y_ROLE_TEXTBOX:
        case IG_A11Y_ROLE_SEARCH:   score += 26.0f; break;
        case IG_A11Y_ROLE_SLIDER:   score += 22.0f; break;
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_COMBOBOX: score += 16.0f; break;
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_LINK:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:   score += 10.0f; break;
        default: break;
    }

    score += fminf((vis.w * vis.h) / 90.0f, 24.0f);

    float cy = bounds.y + bounds.h * 0.5f;
    float ty = vis.y + vis.h * 0.5f;
    float dy = fabsf(ty - cy) / fmaxf(bounds.h * 0.5f, 1.0f);
    if (dy <= 0.60f) score += 10.0f * (1.0f - dy);

    bool edge_chrome = (vis.w <= 36.0f && vis.h <= 36.0f) &&
                       ((vis.y - bounds.y) < 38.0f ||
                        ((bounds.y + bounds.h) - (vis.y + vis.h)) < 38.0f);
    if (edge_chrome) score -= 8.0f;
    return score;
}

static void hints_collect_rec(ig_hints_t *h, uint32_t idx, ig_rect_t bounds) {
    const ig_nodes_soa_t *n = &h->ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(h->ctx, idx)) return;
    uint32_t ast = ig_node_a11y_states(h->ctx, idx);
    if (ast & IG_A11Y_STATE_HIDDEN) return;
    ig_node_t nh = ig_node_from_idx(h->ctx, idx);
    if (ig_node_eq(nh, h->layer)) return;

    if ((ast & IG_A11Y_STATE_FOCUSABLE) &&
        !(ast & IG_A11Y_STATE_DISABLED) &&
        h->count < IG_HINTS_MAX) {
        ig_rect_t clip = n->layout_out[idx].clip_rect;
        ig_rect_t vis  = ig_rect_intersect(n->layout_out[idx].rect, clip);
        vis = ig_rect_intersect(vis, bounds);
        if (vis.w >= 8.0f && vis.h >= 8.0f) {
            bool dup = false;
            for (uint32_t d = 0u; d < h->count; d++) {
                ig_rect_t pv = h->entries[d].vis_rect;
                if (fabsf(pv.x - vis.x) < 4.0f && fabsf(pv.y - vis.y) < 4.0f &&
                    fabsf(pv.w - vis.w) < 6.0f && fabsf(pv.h - vis.h) < 6.0f) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                ig_rect_t inner = {
                    bounds.x + 2.0f, bounds.y + 2.0f,
                    fmaxf(1.0f, bounds.w - 4.0f), fmaxf(1.0f, bounds.h - 4.0f)
                };
                ig_rect_t clamp = inner;
                if (clip.w >= 1.0f && clip.h >= 1.0f) {
                    ig_rect_t ic = ig_rect_intersect(inner, clip);
                    if (ic.w >= 8.0f && ic.h >= 8.0f) clamp = ic;
                }
                ig_hint_entry_t *e = &h->entries[h->count];
                memset(e, 0, sizeof(*e));
                e->target     = nh;
                e->vis_rect   = vis;
                e->clamp_rect = clamp;
                e->prominence = hints_compute_prominence(h->ctx, idx, vis, bounds);
                e->dom_order  = h->count;
                h->count++;
            }
        }
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        hints_collect_rec(h, c, bounds);
    }
}

/* Home-row center-outward prefix-free code generator: maximizes 1-letter keys
 * for the highest-prominence controls while keeping 2-letter prefixes disjoint. */
static void hints_assign_codes(ig_hints_t *h) {
    static const char k_ergo[] = "fjdkslagheiruwovncmt";
    const uint32_t a = 20u;
    const uint32_t n = h->count;
    if (n == 0u) return;

    uint32_t p = 0u;
    while ((a - p) + p * a < n && p < a) p++;
    uint32_t singles = a - p;

    uint32_t order[IG_HINTS_MAX];
    for (uint32_t i = 0u; i < n; i++) order[i] = i;
    for (uint32_t i = 1u; i < n; i++) {
        uint32_t key = order[i];
        float kp = h->entries[key].prominence;
        uint32_t j = i;
        while (j > 0u) {
            uint32_t prev = order[j - 1u];
            float pp = h->entries[prev].prominence;
            if (pp > kp + 0.01f || (fabsf(pp - kp) <= 0.01f && prev < key)) break;
            order[j] = prev;
            j--;
        }
        order[j] = key;
    }

    uint32_t assigned = 0u;
    for (uint32_t i = 0u; i < singles && assigned < n; i++) {
        ig_hint_entry_t *e = &h->entries[order[assigned++]];
        e->keys[0] = k_ergo[i];
        e->keys[1] = '\0';
    }
    for (uint32_t pi = singles; pi < a && assigned < n; pi++) {
        char pref = k_ergo[pi];
        for (uint32_t j = 0u; j < a && assigned < n; j++) {
            ig_hint_entry_t *e = &h->entries[order[assigned++]];
            e->keys[0] = pref;
            e->keys[1] = k_ergo[j];
            e->keys[2] = '\0';
        }
    }
}

static ig_rect_t hints_place_badge(const ig_hints_t *h, uint32_t idx,
                                   ig_rect_t bounds, float bw, float bh) {
    const ig_hint_entry_t *e = &h->entries[idx];
    float rx = e->vis_rect.x - bounds.x;
    float ry = e->vis_rect.y - bounds.y;
    float rw = e->vis_rect.w;
    float rh = e->vis_rect.h;

    float cx0 = e->clamp_rect.x - bounds.x;
    float cy0 = e->clamp_rect.y - bounds.y;
    float cx1 = fmaxf(cx0, (e->clamp_rect.x + e->clamp_rect.w) - bounds.x - bw);
    float cy1 = fmaxf(cy0, (e->clamp_rect.y + e->clamp_rect.h) - bounds.y - bh);

    float raw_x[8], raw_y[8];
    bool is_small = (rw <= 48.0f && rh <= 48.0f);
    if (is_small) {
        /* Keep small icon glyphs unobstructed: prefer directly above/below, then corner overhang. */
        raw_x[0] = rx + (rw - bw) * 0.5f;  raw_y[0] = ry - bh - 2.0f;
        raw_x[1] = rx + (rw - bw) * 0.5f;  raw_y[1] = ry + rh + 2.0f;
        raw_x[2] = rx + rw - bw * 0.55f;   raw_y[2] = ry + rh - bh * 0.55f;
        raw_x[3] = rx + rw - bw * 0.55f;   raw_y[3] = ry - bh * 0.45f;
        raw_x[4] = rx - bw * 0.45f;        raw_y[4] = ry - bh * 0.45f;
        raw_x[5] = rx - bw * 0.45f;        raw_y[5] = ry + rh - bh * 0.55f;
        raw_x[6] = rx - bw - 2.0f;         raw_y[6] = ry + (rh - bh) * 0.5f;
        raw_x[7] = rx + rw + 2.0f;         raw_y[7] = ry + (rh - bh) * 0.5f;
    } else {
        /* Wide pills/sliders/rows: prefer outside-left, above/below edge, or inside-right whitespace. */
        raw_x[0] = rx - bw - 3.0f;         raw_y[0] = ry + (rh - bh) * 0.5f;
        raw_x[1] = rx;                     raw_y[1] = ry - bh - 2.0f;
        raw_x[2] = rx;                     raw_y[2] = ry + rh + 2.0f;
        raw_x[3] = rx + rw - bw - 4.0f;    raw_y[3] = ry + (rh - bh) * 0.5f;
        raw_x[4] = rx - bw * 0.35f;        raw_y[4] = ry - bh * 0.45f;
        raw_x[5] = rx + rw - bw * 0.65f;   raw_y[5] = ry - bh * 0.45f;
        raw_x[6] = rx + rw + 3.0f;         raw_y[6] = ry + (rh - bh) * 0.5f;
        raw_x[7] = rx + 2.0f;              raw_y[7] = ry + 2.0f;
    }

    ig_rect_t best = { ig_clampf(raw_x[0], cx0, cx1), ig_clampf(raw_y[0], cy0, cy1), bw, bh };
    float best_cost = 1e30f;

    for (uint32_t s = 0u; s < 8u; s++) {
        float px = ig_clampf(raw_x[s], cx0, cx1);
        float py = ig_clampf(raw_y[s], cy0, cy1);
        ig_rect_t cand = { px, py, bw, bh };

        float cost = (float)s * 1.5f;
        cost += (fabsf(px - raw_x[s]) + fabsf(py - raw_y[s])) * 1.4f;

        float own_wt = (!is_small && s == 3u) ? 2.0f : 14.0f;
        cost += hints_overlap_area(cand, e->core_rect) * own_wt;

        for (uint32_t j = 0u; j < h->count; j++) {
            if (j == idx) continue;
            cost += hints_overlap_area(cand, h->entries[j].core_rect) * 10.0f;
        }
        for (uint32_t k = 0u; k < idx; k++) {
            cost += hints_overlap_area(cand, h->entries[k].badge_rect) * 140.0f;
        }

        if (cost < best_cost) {
            best_cost = cost;
            best      = cand;
        }
    }
    return best;
}

static void hints_activate_target(ig_hints_t *h, ig_node_t tgt, uint64_t time_ms) {
    if (!h || !h->ctx) return;
    ig_ctx_t *ctx = h->ctx;
    ig_win_t  win = h->win;
    ig_hints_close(h);
    if (!ig_node_is_alive(ctx, tgt)) return;
    ig_focus_enter_keyboard_mode(ctx);
    ig_focus_set(ctx, tgt);
    ig_a11y_info_t info;
    if (ig_a11y_get_info(ctx, tgt, &info) && info.role != IG_A11Y_ROLE_TEXTBOX) {
        ig_ev_t clk;
        memset(&clk, 0, sizeof(clk));
        clk.win         = win;
        clk.type        = IG_EV_CLICK;
        clk.target      = tgt;
        clk.click_count = 1u;
        clk.time_ms     = time_ms;
        ig_event_dispatch(ctx, &clk);
    }
}

static void hints_layer_down(ig_ev_t *ev, void *ud) {
    ig_hints_t *h = (ig_hints_t *)ud;
    if (!h || !h->ctx || !h->open) return;
    for (uint32_t i = 0u; i < h->count; i++) {
        uint32_t bidx = 0u;
        if (!ig_node_resolve(h->ctx, h->entries[i].badge, &bidx) ||
            ig_node_is_display_hidden(h->ctx, bidx)) continue;
        ig_rect_t br = ig_node_rect(h->ctx, h->entries[i].badge);
        if (ev->x >= br.x && ev->x <= br.x + br.w &&
            ev->y >= br.y && ev->y <= br.y + br.h) {
            hints_activate_target(h, h->entries[i].target, ev->time_ms);
            ev->stop_propagation = true; ev->prevent_default = true;
            return;
        }
    }
    ig_hints_close(h);
    ev->stop_propagation = true; ev->prevent_default = true;
}

static void hints_sync_filter(ig_hints_t *h) {
    if (!h || !h->ctx) return;
    for (uint32_t i = 0u; i < h->count; i++) {
        bool match = (h->typed_len == 0u) ||
                     (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
        ig_node_set_display(h->ctx, h->entries[i].badge, match ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        if (match && !ig_node_is_null(h->entries[i].ch_first)) {
            ig_node_set_opacity(h->ctx, h->entries[i].ch_first,
                                (h->typed_len > 0u && h->entries[i].keys[1] != '\0') ? 0.42f : 1.0f);
        }
    }
}

static void hints_rebuild_badges(ig_hints_t *h) {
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

    /* Sort targets into clean visual reading order (18 px bands, left-to-right). */
    for (uint32_t i = 1u; i < h->count; i++) {
        ig_hint_entry_t tmp = h->entries[i];
        int32_t tb = (int32_t)floorf((tmp.vis_rect.y - bounds.y) / 18.0f);
        uint32_t j = i;
        while (j > 0u) {
            ig_hint_entry_t *pv = &h->entries[j - 1u];
            int32_t pb = (int32_t)floorf((pv->vis_rect.y - bounds.y) / 18.0f);
            bool after = (pb < tb) ||
                         (pb == tb && (pv->vis_rect.x < tmp.vis_rect.x - 0.5f ||
                                       (fabsf(pv->vis_rect.x - tmp.vis_rect.x) <= 0.5f &&
                                        pv->dom_order < tmp.dom_order)));
            if (after) break;
            h->entries[j] = *pv;
            j--;
        }
        h->entries[j] = tmp;
    }

    for (uint32_t i = 0u; i < h->count; i++) {
        ig_rect_t vr = h->entries[i].vis_rect;
        float rx = vr.x - bounds.x, ry = vr.y - bounds.y;
        float ins_x = (vr.w <= 48.0f && vr.h <= 48.0f) ? fminf(4.0f, vr.w * 0.16f) : 4.0f;
        float ins_y = (vr.w <= 48.0f && vr.h <= 48.0f) ? fminf(4.0f, vr.h * 0.16f) : 2.0f;
        h->entries[i].core_rect = (ig_rect_t){
            rx + ins_x, ry + ins_y,
            fmaxf(1.0f, vr.w - 2.0f * ins_x),
            fmaxf(1.0f, vr.h - 2.0f * ins_y)
        };
    }

    hints_assign_codes(h);

    float fs = h->ctx->tokens.fs_code_sm > 1.0f ? h->ctx->tokens.fs_code_sm : 11.0f;
    float pad_x = fmaxf(3.0f, roundf(fs * 0.26f));
    float pad_y = 1.0f;
    float est_bh = ceilf(fs * 1.18f + pad_y * 2.0f + 2.0f);

    for (uint32_t i = 0u; i < h->count; i++) {
        bool two = (h->entries[i].keys[1] != '\0');
        float est_bw = ceilf((two ? fs * 1.32f : fs * 0.70f) + pad_x * 2.0f + 2.0f);
        ig_rect_t placed = hints_place_badge(h, i, bounds, est_bw, est_bh);
        h->entries[i].badge_rect = placed;

        ig_node_t b = ig_node_create(h->ctx, IG_NODE_BOX);
        ig_node_append(h->ctx, h->layer, b);
        {
            ig_layout_in_t li = ig_layout_in_default();
            li.pos         = IG_POS_ABSOLUTE;
            li.dir         = IG_DIR_ROW;
            li.align_items = IG_ALIGN_CENTER;
            li.justify     = IG_ALIGN_CENTER;
            li.inset_x     = ig_px(roundf(placed.x));
            li.inset_y     = ig_px(roundf(placed.y));
            li.pad         = (ig_edges_t){ ig_px(pad_y), ig_px(pad_x), ig_px(pad_y), ig_px(pad_x) };
            ig_node_set_layout(h->ctx, b, &li);
            ig_style_t st = ig_style_default();
            st.bg_kind        = IG_BG_SOLID;
            st.bg_tok         = IG_TOK_ACCENT;
            st.border_w       = 1.0f;
            st.border_tok     = IG_TOK_SURFACE_CARD;
            st.radius         = ig_radii_all(fminf(4.0f, h->ctx->tokens.rad_sm));
            st.elev           = IG_ELEV_1;
            st.inner_rim      = 0.14f;
            st.pointer_events = IG_PE_NONE;
            ig_node_set_style(h->ctx, b, &st);
        }

        char c0[2] = { (char)(h->entries[i].keys[0] - 'a' + 'A'), '\0' };
        char c1[2] = { two ? (char)(h->entries[i].keys[1] - 'a' + 'A') : '\0', '\0' };
        IG_MOUNT(h->ctx, b) {
            h->entries[i].ch_first = ig_build_text(h->ctx, c0, &(const ig_text_t){
                .role = IG_TYPE_CODE_SM, .weight = IG_WEIGHT_BOLD,
                .fg_tok = IG_TOK_ACCENT_ON, .monospace = true, .non_selectable = true,
            });
            if (two) {
                (void)ig_build_text(h->ctx, c1, &(const ig_text_t){
                    .role = IG_TYPE_CODE_SM, .weight = IG_WEIGHT_BOLD,
                    .fg_tok = IG_TOK_ACCENT_ON, .monospace = true, .non_selectable = true,
                });
            }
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
    if (ev->key == IG_KEY_BACKSPACE) {
        if (h->typed_len > 0u) {
            h->typed[--h->typed_len] = '\0';
            hints_sync_filter(h);
        } else {
            ig_hints_close(h);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ch >= 'a' && ch <= 'z' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u) {
        if (h->typed_len < 2u) {
            h->typed[h->typed_len++] = (char)ch;
            h->typed[h->typed_len]   = '\0';
        }
        uint32_t matches = 0u;
        int32_t  exact   = -1;
        for (uint32_t i = 0u; i < h->count; i++) {
            bool pref = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            if (pref) matches++;
            if (strcmp(h->entries[i].keys, h->typed) == 0) exact = (int32_t)i;
        }
        if (exact >= 0) {
            hints_activate_target(h, h->entries[exact].target, ev->time_ms);
        } else if (matches == 0u) {
            ig_hints_close(h);
        } else {
            hints_sync_filter(h);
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
    if (h->ptr_lid && ig_node_is_alive(h->ctx, h->win_root)) ig_node_off(h->ctx, h->win_root, h->ptr_lid);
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
        st.bg_kind        = IG_BG_SOLID;
        st.bg_color       = (ig_rgba_t){ 0.0f, 0.0f, 0.0f, 0.14f };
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
    h->ptr_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, hints_layer_down, h);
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
