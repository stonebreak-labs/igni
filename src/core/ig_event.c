#include "ig_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Listener Registration & Teardown ==================== */

static void ig_listener_unlink_scope(ig_ctx_t *ctx, uint32_t lidx) {
    ig_ev_listener_t *l = &ctx->listeners[lidx];
    ig_scope_t sc = l->owner_scope;
    uint32_t prev  = l->scope_prev;
    uint32_t next  = l->scope_next;
    l->owner_scope = IG_SCOPE_NULL;
    l->scope_prev  = IG_INVALID_IDX;
    l->scope_next  = IG_INVALID_IDX;

    if (prev != IG_INVALID_IDX) {
        ctx->listeners[prev].scope_next = next;
    } else if (sc.raw != 0u) {
        uint32_t raw_sidx = ig_handle_idx(sc.raw);
        if (raw_sidx < ctx->scopes.count && ctx->scopes.first_listener[raw_sidx] == lidx) {
            ctx->scopes.first_listener[raw_sidx] = next;
        }
    }
    if (next != IG_INVALID_IDX) {
        ctx->listeners[next].scope_prev = prev;
    }
}

static uint32_t ig_node_on_impl_(ig_ctx_t *ctx, ig_node_t node, ig_ev_type_t type,
                                  bool capture, bool passive, ig_ev_fn fn, void *ud) {
    uint32_t nidx = 0u;
    if (!fn || !ig_node_resolve(ctx, node, &nidx)) return 0u;

    uint32_t lidx;
    if (ctx->listener_free_count > 0u) {
        lidx = ctx->listener_free[--ctx->listener_free_count];
    } else {
        if (ctx->listener_count >= ctx->listener_cap) {
            uint32_t ncap = ctx->listener_cap ? ctx->listener_cap * 2u : 64u;
            ig_ev_listener_t *nl = (ig_ev_listener_t *)ig_mem_realloc(
                &ctx->alloc, ctx->listeners, (size_t)ncap * sizeof(ig_ev_listener_t));
            if (!nl) return 0u;
            ctx->listeners    = nl;
            ctx->listener_cap = ncap;
        }
        lidx = ctx->listener_count++;
    }

    uint32_t id = ctx->next_listener_id++;
    if (id == 0u) id = ctx->next_listener_id++;

    ig_ev_listener_t *l = &ctx->listeners[lidx];
    l->alive       = true;
    l->id          = id;
    l->type        = type;
    l->capture     = capture;
    l->passive     = passive;
    l->fn          = fn;
    l->ud          = ud;
    l->next        = IG_INVALID_IDX;
    l->node        = node;
    l->owner_scope = IG_SCOPE_NULL;
    l->scope_prev  = IG_INVALID_IDX;
    l->scope_next  = IG_INVALID_IDX;

    /* Link into active reactive scope so disposing the scope auto-removes even win_root listeners! */
    ig_scope_t cur_sc = ig_scope_current(ctx);
    uint32_t sidx = 0u;
    if (ig_scope_resolve(ctx, cur_sc, &sidx)) {
        uint32_t head = ctx->scopes.first_listener[sidx];
        l->owner_scope = cur_sc;
        l->scope_next  = head;
        if (head != IG_INVALID_IDX) ctx->listeners[head].scope_prev = lidx;
        ctx->scopes.first_listener[sidx] = lidx;
    }

    /* Append to tail to preserve registration order */
    uint32_t *pp = &ctx->nodes.ev_head[nidx];
    while (*pp != IG_INVALID_IDX) pp = &ctx->listeners[*pp].next;
    *pp = lidx;
    return id;
}

uint32_t ig_node_on(ig_ctx_t *ctx, ig_node_t node, ig_ev_type_t type,
                     bool capture, ig_ev_fn fn, void *ud) {
    return ig_node_on_impl_(ctx, node, type, capture, false, fn, ud);
}

uint32_t ig_node_on_passive(ig_ctx_t *ctx, ig_node_t node, ig_ev_type_t type,
                             bool capture, ig_ev_fn fn, void *ud) {
    return ig_node_on_impl_(ctx, node, type, capture, true, fn, ud);
}

static void ig_listener_free_slot(ig_ctx_t *ctx, uint32_t lidx) {
    ig_listener_unlink_scope(ctx, lidx);
    ctx->listeners[lidx].alive = false;
    ctx->listeners[lidx].fn    = NULL;
    ctx->listeners[lidx].ud    = NULL;
    ctx->listeners[lidx].next  = IG_INVALID_IDX;
    ctx->listeners[lidx].node  = IG_NODE_NULL;
    if (ctx->listener_free_count >= ctx->listener_free_cap) {
        uint32_t ncap = ctx->listener_free_cap ? ctx->listener_free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, ctx->listener_free,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { ctx->listener_free = nf; ctx->listener_free_cap = ncap; }
    }
    if (ctx->listener_free_count < ctx->listener_free_cap) {
        ctx->listener_free[ctx->listener_free_count++] = lidx;
    }
}

void ig_event_cancel_scope_listeners(ig_ctx_t *ctx, uint32_t scope_idx) {
    if (!ctx || scope_idx >= ctx->scopes.count) return;
    while (ctx->scopes.first_listener[scope_idx] != IG_INVALID_IDX) {
        uint32_t lidx = ctx->scopes.first_listener[scope_idx];
        ig_node_t target = ctx->listeners[lidx].node;
        uint32_t nidx = 0u;
        if (ig_node_resolve(ctx, target, &nidx)) {
            uint32_t *pp = &ctx->nodes.ev_head[nidx];
            while (*pp != IG_INVALID_IDX) {
                if (*pp == lidx) {
                    *pp = ctx->listeners[lidx].next;
                    break;
                }
                pp = &ctx->listeners[*pp].next;
            }
        }
        ig_listener_free_slot(ctx, lidx);
    }
}

void ig_node_off(ig_ctx_t *ctx, ig_node_t node, uint32_t listener_id) {
    uint32_t nidx = 0u;
    if (!listener_id || !ig_node_resolve(ctx, node, &nidx)) return;
    uint32_t *pp = &ctx->nodes.ev_head[nidx];
    while (*pp != IG_INVALID_IDX) {
        uint32_t cur = *pp;
        if (ctx->listeners[cur].id == listener_id) {
            *pp = ctx->listeners[cur].next;
            ig_listener_free_slot(ctx, cur);
            return;
        }
        pp = &ctx->listeners[cur].next;
    }
}

void ig_event_on_node_destroyed(ig_ctx_t *ctx, uint32_t node_idx, ig_node_t handle, ig_node_t parent_hint) {
    uint32_t cur = ctx->nodes.ev_head[node_idx];
    ctx->nodes.ev_head[node_idx] = IG_INVALID_IDX;
    while (cur != IG_INVALID_IDX) {
        uint32_t next = ctx->listeners[cur].next;
        ig_listener_free_slot(ctx, cur);
        cur = next;
    }

    bool was_focus  = ig_node_eq(ctx->focus_node, handle);
    bool was_anchor = ig_node_eq(ctx->focus_anchor_node, handle);
    if (was_focus || was_anchor) {
        ig_node_t surv = IG_NODE_NULL;
        ig_node_t anc  = parent_hint;
        while (!ig_node_is_null(anc)) {
            if (ig_node_is_alive(ctx, anc)) {
                surv = anc;
                break;
            }
            uint32_t aidx = ig_handle_idx(anc.raw);
            if (aidx < ctx->nodes.count && ctx->nodes.parent[aidx] != IG_INVALID_IDX) {
                anc = ig_node_from_idx(ctx, ctx->nodes.parent[aidx]);
            } else {
                break;
            }
        }
        if (was_focus) ctx->focus_node = IG_NODE_NULL;
        ctx->focus_anchor_node = surv;
    }

    if (ig_node_eq(ctx->pointer_capture, handle))   ctx->pointer_capture   = IG_NODE_NULL;
    if (ig_node_eq(ctx->press_target, handle))      ctx->press_target      = IG_NODE_NULL;
    if (ig_node_eq(ctx->last_click_target, handle)) ctx->last_click_target = IG_NODE_NULL;
    if (ig_node_eq(ctx->drag_source, handle))     { ctx->drag_source = IG_NODE_NULL; ctx->drag_active = false; ctx->drag_candidate = false; }
    if (ig_node_eq(ctx->drag_over, handle))            ctx->drag_over            = IG_NODE_NULL;
    if (ig_node_eq(ctx->active_text_sel_node, handle)) { ctx->active_text_sel_node = IG_NODE_NULL; ctx->text_sel_dragging = false; }
    if (ig_node_eq(ctx->text_sel_scope_root, handle))  { ctx->text_sel_scope_root  = IG_NODE_NULL; ctx->text_sel_multi = false; ctx->text_sel_dragging = false; }
    if (ig_node_eq(ctx->text_sel_fallback_hit, handle)) { ctx->text_sel_fallback_hit = IG_NODE_NULL; ctx->text_sel_fallback_pending = false; }
    if (ig_node_eq(ctx->ime_caret_node, handle))        { ctx->ime_caret_node        = IG_NODE_NULL; }
    if (ig_node_eq(ctx->sb_hover_node, handle))        ctx->sb_hover_node        = IG_NODE_NULL;
    if (ig_node_eq(ctx->sb_drag_node, handle))         ctx->sb_drag_node         = IG_NODE_NULL;
    if (ig_node_eq(ctx->last_wheel_node, handle))      ctx->last_wheel_node      = IG_NODE_NULL;
    if (ig_node_eq(ctx->touch_scroll_node, handle)) {
        ctx->touch_scroll_node = IG_NODE_NULL;
        if (ctx->touch_mom_active) ig_touch_cancel_momentum(ctx);
    }
    if (ig_node_eq(ctx->hover_href_node, handle))      ctx->hover_href_node      = IG_NODE_NULL;
    if (ig_node_eq(ctx->cmenu_node, handle))           ctx->cmenu_node           = IG_NODE_NULL;

    for (uint32_t i = 0; i < ctx->hover_chain_len; i++) {
        if (ig_node_eq(ctx->hover_chain[i], handle)) ctx->hover_chain[i] = IG_NODE_NULL;
    }
}

void ig_event_shutdown_ctx(ig_ctx_t *ctx) {
    const ig_alloc_t *a = &ctx->alloc;
    ig_mem_free(a, ctx->listeners);
    ig_mem_free(a, ctx->listener_free);
    ig_mem_free(a, ctx->hover_chain);
    ig_mem_free(a, ctx->focus_traps);
}

/* ==================== Exact Live-Geometry Hit-Test ====================
 * Respects: z_index ordering (higher z first, later sibling on top),
 * scroll/overflow clip_rect, display:none, pointer_events, and inverse 2D affine transforms!
 */

typedef struct {
    uint32_t idx;
    int32_t  z;
    uint32_t order;
} ig_z_child_t;

static void ig_sort_z_children(ig_z_child_t *arr, uint32_t n) {
    /* Insertion sort: descending z_index, then descending DOM order (topmost first) */
    for (uint32_t i = 1u; i < n; i++) {
        ig_z_child_t key = arr[i];
        uint32_t j = i;
        while (j > 0u) {
            ig_z_child_t prev = arr[j - 1u];
            bool key_above = (key.z > prev.z) || (key.z == prev.z && key.order > prev.order);
            if (!key_above) break;
            arr[j] = prev;
            j--;
        }
        arr[j] = key;
    }
}

static bool ig_hit_test_rec(const ig_ctx_t *ctx, uint32_t idx, ig_vec2_t pt,
                             float sticky_dx, float sticky_dy,
                             ig_rect_t parent_clip, bool use_parent_clip,
                             ig_node_t exclude_subtree, ig_node_t *out_hit,
                             ig_vec2_t *out_local) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return false;
    ig_node_t h = ig_node_from_idx(ctx, idx);
    if (!ig_node_is_null(exclude_subtree) && ig_node_eq(h, exclude_subtree)) return false;

    const ig_layout_out_t *lo = &n->layout_out[idx];
    const ig_style_hot_t  *st = &n->style_hot[idx];
    const ig_style_ext_t  *sx = ig_node_style_ext_ro(ctx, idx);

    /* Skip hover-reveal children from pointer hit-test while faded out (still reachable by Tab!) */
    if ((st->flags & IG_SH_HOVER_REVEAL) && st->opacity < 0.05f) return false;

    /* Clip test in parent's effective coordinate space (sticky-aware) */
    ig_rect_t cur_clip = use_parent_clip ? parent_clip : lo->clip_rect;
    if (!ig_rect_contains(cur_clip, pt.x, pt.y)) return false;

    float sdx = 0.0f, sdy = 0.0f;
    if (n->layout_hot[idx].pos == (uint8_t)IG_POS_STICKY) {
        ig_node_sticky_offset(ctx, idx, &sdx, &sdy);
    }
    bool in_sticky = use_parent_clip ||
                     (n->layout_hot[idx].pos == (uint8_t)IG_POS_STICKY &&
                      (fabsf(sdx) > 0.001f || fabsf(sdy) > 0.001f));
    float next_sdx = sticky_dx + sdx;
    float next_sdy = sticky_dy + sdy;
    ig_rect_t eff_rect = { lo->rect.x + next_sdx, lo->rect.y + next_sdy, lo->rect.w, lo->rect.h };

    /* Apply inverse 2D affine transform if this node is transformed */
    ig_vec2_t local_pt = pt;
    if (sx && sx->has_transform) {
        if (!ig_affine_invert_rect(sx->transform, eff_rect, pt, &local_pt)) return false;
    }

    bool inside_self = ig_rect_contains(eff_rect, local_pt.x, local_pt.y);

    /* If this node clips its own overflow/scroll, skip children when outside self */
    bool clips_children = (n->layout_hot[idx].flags & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)) != 0u;
    ig_rect_t next_clip = clips_children ? ig_rect_intersect(cur_clip, eff_rect) : cur_clip;

    if (st->pointer_events != (uint8_t)IG_PE_BOX_ONLY && (!clips_children || inside_self) &&
        n->first_child[idx] != IG_INVALID_IDX) {
        bool need_z_sort = false;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (n->style_hot[c].z_index != 0 || n->layout_hot[c].pos == (uint8_t)IG_POS_STICKY) {
                need_z_sort = true;
                break;
            }
        }
        if (!need_z_sort) {
            /* Fast path (99% of containers): O(C), 0 allocations — walk reverse DOM order (topmost first) */
            for (uint32_t c = n->last_child[idx]; c != IG_INVALID_IDX; c = n->prev_sib[c]) {
                if (ig_hit_test_rec(ctx, c, local_pt, next_sdx, next_sdy, next_clip, in_sticky,
                                    exclude_subtree, out_hit, out_local)) {
                    return true;
                }
            }
        } else {
            uint32_t cc = n->child_count[idx];
            ig_z_child_t stack_buf[32];
            ig_z_child_t *arr = stack_buf;
            if (cc > 32u) {
                arr = (ig_z_child_t *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)cc * sizeof(ig_z_child_t));
            }
            if (arr) {
                uint32_t k = 0u;
                for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX && k < cc; c = n->next_sib[c]) {
                    arr[k].idx   = c;
                    arr[k].z     = (int32_t)n->style_hot[c].z_index * 2 +
                                   (n->layout_hot[c].pos == (uint8_t)IG_POS_STICKY ? 1 : 0);
                    arr[k].order = k;
                    k++;
                }
                ig_sort_z_children(arr, k);
                for (uint32_t i = 0; i < k; i++) {
                    if (ig_hit_test_rec(ctx, arr[i].idx, local_pt, next_sdx, next_sdy, next_clip, in_sticky,
                                        exclude_subtree, out_hit, out_local)) {
                        if (arr != stack_buf) ig_mem_free(&ctx->alloc, arr);
                        return true;
                    }
                }
                if (arr != stack_buf) ig_mem_free(&ctx->alloc, arr);
            }
        }
    }

    if (inside_self && st->pointer_events != (uint8_t)IG_PE_NONE) {
        if (out_hit) *out_hit = h;
        if (out_local) {
            out_local->x = local_pt.x - eff_rect.x;
            out_local->y = local_pt.y - eff_rect.y;
        }
        return true;
    }
    return false;
}

static ig_node_t ig_hit_test_ex(const ig_ctx_t *ctx, ig_win_t win, float x, float y,
                                  ig_node_t exclude_subtree, ig_vec2_t *out_local_pt) {
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return IG_NODE_NULL;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IG_NODE_NULL;
    ig_node_t hit = IG_NODE_NULL;
    ig_vec2_t pt  = { x, y };
    if (ig_hit_test_rec(ctx, ridx, pt, 0.0f, 0.0f, ctx->nodes.layout_out[ridx].clip_rect, false,
                        exclude_subtree, &hit, out_local_pt)) return hit;
    return IG_NODE_NULL;
}

ig_node_t ig_hit_test(const ig_ctx_t *ctx, ig_win_t win, float x, float y,
                        ig_vec2_t *out_local_pt) {
    return ig_hit_test_ex(ctx, win, x, y, IG_NODE_NULL, out_local_pt);
}

/* ==================== Capture -> Target -> Bubble Dispatch ==================== */

static bool ig_ev_bubbles(ig_ev_type_t type) {
    return type != IG_EV_POINTER_ENTER && type != IG_EV_POINTER_LEAVE &&
           type != IG_EV_FOCUS && type != IG_EV_BLUR;
}

typedef struct {
    uint32_t idx;
    uint32_t id;
} ig_ev_snap_t;

static void ig_fire_node_listeners(ig_ctx_t *ctx, uint32_t nidx, ig_ev_t *ev,
                                    bool want_capture, bool both_phases) {
    /* Snapshot { index, id } so slot reuse during dispatch can NEVER hijack a callback */
    ig_ev_snap_t stack_snaps[16];
    ig_ev_snap_t *snaps = stack_snaps;
    uint32_t cnt = 0u, cap = 16u;

    for (uint32_t l = ctx->nodes.ev_head[nidx]; l != IG_INVALID_IDX; l = ctx->listeners[l].next) {
        if (!ctx->listeners[l].alive || ctx->listeners[l].type != ev->type) continue;
        if (!both_phases && ctx->listeners[l].capture != want_capture) continue;
        if (cnt >= cap) {
            uint32_t ncap = ig_next_cap_u32(cap, cnt + 1u, 16u, 1u << 24);
            if (ncap == 0u) break;
            ig_ev_snap_t *ns = (ig_ev_snap_t *)ig_mem_realloc(&ctx->alloc, snaps == stack_snaps ? NULL : snaps,
                                                                (size_t)ncap * sizeof(ig_ev_snap_t));
            if (!ns) break;
            if (snaps == stack_snaps) memcpy(ns, stack_snaps, sizeof(stack_snaps));
            snaps = ns;
            cap = ncap;
        }
        snaps[cnt].idx = l;
        snaps[cnt].id  = ctx->listeners[l].id;
        cnt++;
    }

    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t lidx = snaps[i].idx;
        if (lidx >= ctx->listener_count) continue;
        if (!ctx->listeners[lidx].alive || ctx->listeners[lidx].id != snaps[i].id ||
            !ctx->listeners[lidx].fn) continue;
        ctx->listeners[lidx].fn(ev, ctx->listeners[lidx].ud);
    }

    if (snaps != stack_snaps) ig_mem_free(&ctx->alloc, snaps);
}

static uint32_t ig_collect_ancestor_chain(const ig_ctx_t *ctx, ig_node_t leaf,
                                           ig_node_t *stack_buf, uint32_t stack_cap,
                                           ig_node_t **out_heap) {
    *out_heap = NULL;
    ig_node_t *buf = stack_buf;
    uint32_t cap = stack_cap, len = 0u;
    ig_node_t cur = leaf;
    while (!ig_node_is_null(cur)) {
        if (len >= cap) {
            uint32_t ncap = cap * 2u;
            ig_node_t *nb = (ig_node_t *)ig_mem_realloc(&ctx->alloc, buf == stack_buf ? NULL : buf,
                                                           (size_t)ncap * sizeof(ig_node_t));
            if (!nb) break;
            if (buf == stack_buf) memcpy(nb, stack_buf, (size_t)len * sizeof(ig_node_t));
            buf = nb;
            cap = ncap;
        }
        buf[len++] = cur;
        cur = ig_node_parent(ctx, cur);
    }
    /* Reverse to [root, ..., parent, leaf] */
    for (uint32_t i = 0; i < len / 2u; i++) {
        ig_node_t tmp = buf[i];
        buf[i] = buf[len - 1u - i];
        buf[len - 1u - i] = tmp;
    }
    if (buf != stack_buf) *out_heap = buf;
    return len;
}

bool ig_event_dispatch(ig_ctx_t *ctx, ig_ev_t *ev) {
    if (!ctx || !ev || ig_node_is_null(ev->target)) return false;
    ev->ctx = ctx;

    ig_node_t stack_chain[32];
    ig_node_t *heap_chain = NULL;
    uint32_t len = ig_collect_ancestor_chain(ctx, ev->target, stack_chain, 32u, &heap_chain);
    ig_node_t *chain = heap_chain ? heap_chain : stack_chain;
    if (len == 0u) return false;

    bool bubbles     = ig_ev_bubbles(ev->type);
    bool has_capture = bubbles || ev->type == IG_EV_FOCUS || ev->type == IG_EV_BLUR;

    IG_BATCH(ctx) {
        /* 1. CAPTURE phase: root -> parent */
        if (has_capture) {
            ev->phase = IG_PHASE_CAPTURE;
            for (uint32_t i = 0; i + 1u < len && !ev->stop_propagation; i++) {
                uint32_t nidx = 0u;
                if (!ig_node_resolve(ctx, chain[i], &nidx)) continue;
                ev->current_target = chain[i];
                ig_fire_node_listeners(ctx, nidx, ev, true, false);
            }
        }

        /* 2. TARGET phase (capture listeners before bubble listeners on target) */
        if (!ev->stop_propagation) {
            uint32_t tidx = 0u;
            if (ig_node_resolve(ctx, chain[len - 1u], &tidx)) {
                ev->phase          = IG_PHASE_TARGET;
                ev->current_target = chain[len - 1u];
                if (has_capture) {
                    ig_fire_node_listeners(ctx, tidx, ev, true, false);
                    if (!ev->stop_propagation && ig_node_resolve(ctx, chain[len - 1u], &tidx)) {
                        ig_fire_node_listeners(ctx, tidx, ev, false, false);
                    }
                } else {
                    ig_fire_node_listeners(ctx, tidx, ev, false, true);
                }
            }
        }

        /* 3. BUBBLE phase: parent -> root */
        if (bubbles && !ev->stop_propagation && len > 1u) {
            ev->phase = IG_PHASE_BUBBLE;
            for (uint32_t i = len - 1u; i > 0u && !ev->stop_propagation; i--) {
                uint32_t nidx = 0u;
                if (!ig_node_resolve(ctx, chain[i - 1u], &nidx)) continue;
                ev->current_target = chain[i - 1u];
                ig_fire_node_listeners(ctx, nidx, ev, false, false);
            }
        }
    }

    if (heap_chain) ig_mem_free(&ctx->alloc, heap_chain);
    return ev->prevent_default;
}

bool ig_node_is_tactile(const ig_ctx_t *ctx, uint32_t node_idx) {
    if (!ctx || node_idx >= ctx->nodes.count || !ctx->nodes.alive[node_idx]) return false;
    const ig_node_a11y_t *a = ig_node_a11y_ro(ctx, node_idx);
    if (!a) return false;
    if (a->states & IG_A11Y_STATE_DISABLED) return false;
    switch (a->role) {
        case IG_A11Y_ROLE_BUTTON:
        case IG_A11Y_ROLE_TAB:
        case IG_A11Y_ROLE_MENUITEM:
        case IG_A11Y_ROLE_TREEITEM:
        case IG_A11Y_ROLE_ROW:
        case IG_A11Y_ROLE_COMBOBOX:
        case IG_A11Y_ROLE_CHECKBOX:
        case IG_A11Y_ROLE_SWITCH:
        case IG_A11Y_ROLE_RADIO:
            return true;
        default:
            return false;
    }
}

static void ig_mark_tactile_ancestors_paint(ig_ctx_t *ctx, ig_node_t start) {
    ig_node_t cur = start;
    while (!ig_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (!ig_node_resolve(ctx, cur, &idx)) break;
        if (ig_node_is_tactile(ctx, idx)) {
            ig_node_mark_dirty(ctx, cur, IG_DIRTY_PAINT);
            break;
        }
        cur = ig_node_parent(ctx, cur);
    }
}

/* ==================== Hover Enter / Leave Diffing ==================== */

static bool ig_chain_contains(const ig_node_t *chain, uint32_t len, ig_node_t node) {
    for (uint32_t i = 0; i < len; i++) {
        if (ig_node_eq(chain[i], node)) return true;
    }
    return false;
}

ig_node_t ig_find_href_node(const ig_ctx_t *ctx, ig_node_t start, const char **out_href) {
    if (out_href) *out_href = NULL;
    if (!g_ig_href_registered || !ctx) return IG_NODE_NULL;
    ig_node_t cur = start;
    while (!ig_node_is_null(cur)) {
        const char *href = ig_a11y_get_href(ctx, cur);
        if (href && href[0]) {
            if (out_href) *out_href = href;
            return cur;
        }
        cur = ig_node_parent(ctx, cur);
    }
    return IG_NODE_NULL;
}

static bool ig_node_has_click_listener_in_chain(const ig_ctx_t *ctx, ig_node_t target, ig_node_t stop_anc) {
    ig_node_t cur = target;
    while (!ig_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, cur, &idx)) {
            for (uint32_t l = ctx->nodes.ev_head[idx]; l != IG_INVALID_IDX; l = ctx->listeners[l].next) {
                if (ctx->listeners[l].alive && !ctx->listeners[l].passive &&
                    ctx->listeners[l].type == IG_EV_CLICK) return true;
            }
        }
        if (ig_node_eq(cur, stop_anc)) break;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static void ig_update_hover(ig_ctx_t *ctx, ig_win_t win, ig_node_t new_hit,
                             float x, float y, uint64_t time_ms) {
    /* Update subtle bottom-left hover URL preview hint (paint-only, 0 layout passes) */
    ig_node_t next_href = ig_find_href_node(ctx, new_hit, NULL);
    if (!ig_node_eq(ctx->hover_href_node, next_href)) {
        ctx->hover_href_node = next_href;
        ig_node_t wroot = ig_win_root(ctx, win);
        if (ig_node_is_alive(ctx, wroot)) {
            ig_node_mark_dirty(ctx, wroot, IG_DIRTY_PAINT);
        }
    }

    ig_node_t stack_new[32];
    ig_node_t *heap_new = NULL;
    uint32_t new_len = ig_node_is_null(new_hit)
                     ? 0u : ig_collect_ancestor_chain(ctx, new_hit, stack_new, 32u, &heap_new);
    ig_node_t *new_chain = heap_new ? heap_new : stack_new;

    /* Fire POINTER_LEAVE (innermost -> outermost) on nodes no longer in hover chain */
    for (uint32_t i = ctx->hover_chain_len; i > 0u; i--) {
        ig_node_t old_n = ctx->hover_chain[i - 1u];
        if (!ig_node_is_alive(ctx, old_n)) continue;
        if (!ig_chain_contains(new_chain, new_len, old_n)) {
            uint32_t oidx = 0u;
            if (ig_node_resolve(ctx, old_n, &oidx) && ig_node_is_tactile(ctx, oidx)) {
                ig_node_mark_dirty(ctx, old_n, IG_DIRTY_PAINT);
            }
            ig_ev_t ev;
            memset(&ev, 0, sizeof(ev));
            ev.win     = win;
            ev.type    = IG_EV_POINTER_LEAVE;
            ev.target  = old_n;
            ev.x       = x;
            ev.y       = y;
            ev.time_ms = time_ms;
            ig_event_dispatch(ctx, &ev);
        }
    }

    /* Fire POINTER_ENTER (outermost -> innermost) on newly hovered nodes */
    for (uint32_t i = 0; i < new_len; i++) {
        ig_node_t nn = new_chain[i];
        if (!ig_chain_contains(ctx->hover_chain, ctx->hover_chain_len, nn)) {
            uint32_t nidx = 0u;
            if (ig_node_resolve(ctx, nn, &nidx) && ig_node_is_tactile(ctx, nidx)) {
                ig_node_mark_dirty(ctx, nn, IG_DIRTY_PAINT);
            }
            ig_ev_t ev;
            memset(&ev, 0, sizeof(ev));
            ev.win     = win;
            ev.type    = IG_EV_POINTER_ENTER;
            ev.target  = nn;
            ev.x       = x;
            ev.y       = y;
            ev.time_ms = time_ms;
            ig_event_dispatch(ctx, &ev);
        }
    }

    if (new_len > ctx->hover_chain_cap) {
        ig_node_t *nc = (ig_node_t *)ig_mem_realloc(&ctx->alloc, ctx->hover_chain,
                                                       (size_t)new_len * sizeof(ig_node_t));
        if (nc) { ctx->hover_chain = nc; ctx->hover_chain_cap = new_len; }
    }
    if (new_len <= ctx->hover_chain_cap && new_len > 0u) {
        memcpy(ctx->hover_chain, new_chain, (size_t)new_len * sizeof(ig_node_t));
    }
    ctx->hover_chain_len = new_len <= ctx->hover_chain_cap ? new_len : 0u;

    if (heap_new) ig_mem_free(&ctx->alloc, heap_new);
}

void ig_resync_hover_(ig_ctx_t *ctx, uint64_t time_ms) {
    if (!ctx || !ctx->has_hover_pos || ig_win_is_null(ctx->hover_win)) return;
    if (!ig_node_is_null(ctx->pointer_capture) || !ig_node_is_null(ctx->sb_drag_node)) return;
    if (!ig_win_is_alive(ctx, ctx->hover_win)) {
        ctx->hover_win = IG_WIN_NULL;
        return;
    }
    ig_vec2_t local = { 0.0f, 0.0f };
    ig_node_t hit = ig_hit_test(ctx, ctx->hover_win, ctx->hover_x, ctx->hover_y, &local);
    ig_update_hover(ctx, ctx->hover_win, hit, ctx->hover_x, ctx->hover_y, time_ms);
}

/* ==================== Raw OS Input Entrypoints ==================== */

/* ==================== Selectable Text Drag-Highlight Helpers ==================== */

/* Identical line-by-line word/break-word wrapping via shared core ig_text_next_line_ex() */
static bool ev_spanned_find_line(const ig_ctx_t *ctx, const ig_node_content_t *cn,
                                 float fpx, bool base_mono, uint8_t base_wt,
                                 uint8_t flags, float ls_em, float max_w,
                                 int target_line, bool clamp_last,
                                 uint32_t *out_ls, uint32_t *out_le, float *out_lw) {
    uint32_t last_ls = 0u, last_le = 0u;
    float last_lw = 0.0f;
    int cur_line = 0;
    uint32_t pos = 0u;
    ig_text_line_t ln;
    while (ig_text_next_line_ex(ctx, cn->text, cn->text_len, cn->spans, cn->span_count,
                                fpx, base_mono, base_wt, flags, ls_em, cn->wrap, max_w, pos, &ln)) {
        last_ls = ln.start; last_le = ln.end; last_lw = ln.width;
        if (cur_line == target_line) {
            *out_ls = ln.start; *out_le = ln.end; *out_lw = ln.width;
            return (ln.end > ln.start) || clamp_last;
        }
        cur_line++;
        pos = ln.next_pos;
        if (cn->wrap && cn->max_lines > 0u && cur_line >= (int)cn->max_lines) break;
    }
    if (clamp_last) {
        *out_ls = last_ls; *out_le = last_le; *out_lw = last_lw;
        return true;
    }
    return false;
}

static uint32_t ev_text_node_hit_offset(const ig_ctx_t *ctx, uint32_t idx, float wx, float wy) {
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    const ig_rect_t r = ctx->nodes.layout_out[idx].rect;
    if (!cn || !cn->text || cn->text_len == 0u) return 0u;

    float fpx = ig_tok_font_px(&ctx->tokens, cn->type_role);
    bool mono = cn->monospace || ig_type_role_is_mono(cn->type_role);
    uint8_t base_wt = g_ig_typo_ext_registered ? ig_text_effective_weight(cn, cn->type_role) : ig_type_role_weight(cn->type_role);
    uint8_t flags   = g_ig_typo_ext_registered ? ig_text_meas_flags(cn) : 0u;
    float   ls_em   = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(cn->letter_spacing_em) : 0.0f;
    float line_h = ceilf(fpx * 1.38f);
    float max_w = r.w > 1.0f ? r.w : 1e6f;
    int target_line = (wy > r.y) ? (int)floorf((wy - r.y) / line_h) : 0;
    if (target_line < 0) target_line = 0;
    if (cn->wrap && cn->max_lines > 0u && target_line >= (int)cn->max_lines) {
        target_line = (int)cn->max_lines - 1;
    }

    uint32_t ls = 0u, le = 0u;
    float line_w = 0.0f;
    (void)ev_spanned_find_line(ctx, cn, fpx, mono, base_wt, flags, ls_em, max_w, target_line, true,
                               &ls, &le, &line_w);
    float dx = 0.0f;
    if (cn->text_align == (uint8_t)IG_TEXT_CENTER) {
        dx = fmaxf(0.0f, (r.w - line_w) * 0.5f);
    } else if (cn->text_align == (uint8_t)IG_TEXT_RIGHT) {
        dx = fmaxf(0.0f, r.w - line_w);
    }
    float lx = wx - (r.x + dx);
    if (lx <= 0.0f) return ls;
    uint32_t best = ls;
    float best_d = lx;
    uint32_t p = ls;
    while (p < le) {
        p++;
        while (p < le && (((uint8_t)cn->text[p] & 0xC0u) == 0x80u)) p++;
        float w = ig_layout_measure_range_exact_ex(ctx, cn->text, cn->spans, cn->span_count,
                                                   fpx, mono, base_wt, flags, ls_em, ls, p);
        float d = fabsf(w - lx);
        if (d < best_d) { best_d = d; best = p; }
        if (w > lx + fpx) break;
    }
    return best;
}

static uint32_t ig_text_hit_span_link(const ig_ctx_t *ctx, uint32_t idx, float wx, float wy) {
    if (!g_ig_span_links_registered) return 0u;
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    const ig_rect_t r = ctx->nodes.layout_out[idx].rect;
    if (!cn || !cn->text || cn->text_len == 0u || !cn->spans || cn->span_count == 0u) return 0u;

    bool any_link = false;
    for (uint32_t si = 0u; si < cn->span_count; si++) {
        if (cn->spans[si].link_id != 0u && cn->spans[si].len > 0u) {
            any_link = true;
            break;
        }
    }
    if (!any_link) return 0u;
    if (wy < r.y || wx < r.x - 3.0f || wx > r.x + r.w + 3.0f) return 0u;

    float fpx = ig_tok_font_px(&ctx->tokens, cn->type_role);
    bool base_mono = cn->monospace || ig_type_role_is_mono(cn->type_role);
    uint8_t base_wt = g_ig_typo_ext_registered ? ig_text_effective_weight(cn, cn->type_role) : ig_type_role_weight(cn->type_role);
    uint8_t flags   = g_ig_typo_ext_registered ? ig_text_meas_flags(cn) : 0u;
    float   ls_em   = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(cn->letter_spacing_em) : 0.0f;
    float line_h = ceilf(fpx * 1.38f);
    float max_w = r.w > 1.0f ? r.w : 1e6f;
    int target_line = (int)floorf((wy - r.y) / line_h);
    if (target_line < 0) return 0u;

    uint32_t ls = 0u, le = 0u;
    float line_w = 0.0f;
    if (!ev_spanned_find_line(ctx, cn, fpx, base_mono, base_wt, flags, ls_em, max_w, target_line, false,
                              &ls, &le, &line_w) || le <= ls) {
        return 0u;
    }

    float dx = 0.0f;
    if (cn->text_align == (uint8_t)IG_TEXT_CENTER) {
        dx = fmaxf(0.0f, (r.w - line_w) * 0.5f);
    } else if (cn->text_align == (uint8_t)IG_TEXT_RIGHT) {
        dx = fmaxf(0.0f, r.w - line_w);
    }

    float lx = wx - (r.x + dx);
    float pen_x = 0.0f;
    uint32_t p = ls;
    bool prev_run = false;
    while (p < le) {
        uint32_t run_end = le;
        const ig_text_span_t *sp = ig_layout_span_at(cn->spans, cn->span_count, p, le, &run_end);
        bool rmono = base_mono || (sp != NULL && sp->monospace);
        uint8_t rwt = (sp != NULL && sp->bold) ? 3u : base_wt;
        float rfpx = ig_span_font_px(sp, fpx, base_mono);
        ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
        if (prev_run && ls_em != 0.0f) pen_x += ig_text_track_step_px(ctx, fpx, ls_em);
        float text_x = pen_x + ins.left_outer + ins.left_inner;
        float adv = ig_layout_measure_run_exact_ex(ctx, cn->text + p, (size_t)(run_end - p),
                                                   rfpx, rmono, rwt, flags, ls_em);
        if (sp && sp->link_id != 0u) {
            float hit_l = ig_span_has_pill(sp)
                        ? (text_x - (ins.left_inner > 0.0f ? ins.left_inner : 2.0f))
                        : (text_x - 1.5f);
            float hit_r = ig_span_has_pill(sp)
                        ? (text_x + adv + (ins.right_inner > 0.0f ? ins.right_inner : 2.0f))
                        : (text_x + adv + 1.5f);
            if (lx >= hit_l && lx <= hit_r) {
                return sp->link_id;
            }
        }
        pen_x = text_x + adv + ins.right_inner + ins.right_outer;
        prev_run = true;
        p = run_end;
    }
    return 0u;
}

bool ig_node_is_text_selectable(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ctx->nodes.kind[idx] != IG_NODE_TEXT) return false;
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (!cn || cn->non_selectable || cn->text_len == 0u) return false;
    if (cn->selectable) return true;

    /* Walk self & ancestors: interactive/tactile controls & tooltips never enter text selection */
    uint32_t cur = idx;
    while (cur != IG_INVALID_IDX && cur < ctx->nodes.count && ctx->nodes.alive[cur]) {
        if (ctx->nodes.draggable[cur]) return false;
        const ig_node_a11y_t *a = ig_node_a11y_ro(ctx, cur);
        if (a) {
            if (a->states & IG_A11Y_STATE_FOCUSABLE) return false;
            switch (a->role) {
                case IG_A11Y_ROLE_BUTTON:
                case IG_A11Y_ROLE_TAB:
                case IG_A11Y_ROLE_CHECKBOX:
                case IG_A11Y_ROLE_SWITCH:
                case IG_A11Y_ROLE_RADIO:
                case IG_A11Y_ROLE_SLIDER:
                case IG_A11Y_ROLE_COMBOBOX:
                case IG_A11Y_ROLE_MENUITEM:
                case IG_A11Y_ROLE_TREEITEM:
                case IG_A11Y_ROLE_LINK:
                case IG_A11Y_ROLE_ALERT:
                case IG_A11Y_ROLE_TOOLTIP:
                case IG_A11Y_ROLE_TEXTBOX:
                case IG_A11Y_ROLE_MENU:
                    return false;
                default:
                    break;
            }
        }
        ig_cursor_t c = (ig_cursor_t)ctx->nodes.style_hot[cur].cursor;
        if (cur != idx && (c == IG_CURSOR_POINTER || c == IG_CURSOR_GRAB ||
                           c == IG_CURSOR_GRABBING || c == IG_CURSOR_EW_RESIZE ||
                           c == IG_CURSOR_NS_RESIZE || c == IG_CURSOR_MOVE)) {
            return false;
        }
        cur = ctx->nodes.parent[cur];
    }
    return true;
}

static bool ev_is_word_ch(uint8_t b) {
    return b >= 0x80u || (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') || b == '_';
}

static void ev_set_node_sel_idx(ig_ctx_t *ctx, uint32_t idx, uint32_t a, uint32_t c) {
    ig_node_content_t *cn = ig_node_content_mut_if(ctx, idx);
    if (cn && (cn->sel_anchor != a || cn->sel_cursor != c)) {
        cn->sel_anchor = a;
        cn->sel_cursor = c;
        ig_node_mark_dirty(ctx, ig_node_from_idx(ctx, idx), IG_DIRTY_PAINT);
    }
}

static void ev_clear_sel_walk(ig_ctx_t *ctx, uint32_t idx, uint32_t depth) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx] || depth > 64u) return;
    if (ctx->nodes.kind[idx] == IG_NODE_TEXT) ev_set_node_sel_idx(ctx, idx, 0u, 0u);
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        ev_clear_sel_walk(ctx, c, depth + 1u);
    }
}

static void ev_clear_active_text_sel(ig_ctx_t *ctx) {
    if (!ctx) return;
    uint32_t idx = 0u;
    if (ctx->text_sel_multi && ig_node_resolve(ctx, ctx->text_sel_scope_root, &idx)) {
        ev_clear_sel_walk(ctx, idx, 0u);
    } else if (ig_node_resolve(ctx, ctx->active_text_sel_node, &idx)) {
        ev_set_node_sel_idx(ctx, idx, 0u, 0u);
    }
    ctx->active_text_sel_node = IG_NODE_NULL;
    ctx->text_sel_anchor_off  = 0u;
    ctx->text_sel_scope_root  = IG_NODE_NULL;
    ctx->text_sel_multi       = false;
    ctx->text_sel_dragging    = false;
}

static bool ig_node_is_ancestor_or_eq(const ig_ctx_t *ctx, ig_node_t anc, ig_node_t desc);

static ig_node_t ev_find_text_sel_scope(const ig_ctx_t *ctx, ig_win_t win, ig_node_t anchor) {
    ig_node_t limit = ig_win_root(ctx, win);
    if (ctx->focus_trap_len > 0u) {
        ig_node_t tr = ctx->focus_traps[ctx->focus_trap_len - 1u].modal_root;
        if (ig_node_is_ancestor_or_eq(ctx, tr, anchor)) limit = tr;
    }
    ig_node_t cur = ig_node_parent(ctx, anchor);
    while (!ig_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, cur, &idx) &&
            ((ctx->nodes.layout_hot[idx].flags & IG_LH_SCROLL_Y) != 0u || ig_node_is_portal_root(ctx, cur))) {
            return cur;
        }
        if (ig_node_eq(cur, limit)) break;
        cur = ig_node_parent(ctx, cur);
    }
    return limit;
}

typedef struct { uint32_t *idxs; uint32_t count, cap; bool heap; } ev_sel_list_t;

static void ev_collect_sel_text_walk(const ig_ctx_t *ctx, uint32_t idx, uint32_t depth,
                                     uint32_t anchor_idx, ev_sel_list_t *out) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx] || depth > 64u) return;
    if (ig_node_is_display_hidden(ctx, idx) || ctx->nodes.style_hot[idx].opacity <= 0.01f ||
        (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN)) return;
    if (ctx->nodes.kind[idx] == IG_NODE_TEXT && ig_node_is_text_selectable(ctx, idx)) {
        const ig_rect_t rc = ctx->nodes.layout_out[idx].rect;
        if ((rc.w > 0.5f && rc.h > 0.5f) || idx == anchor_idx) {
            if (out->count >= out->cap) {
                uint32_t ncap = out->cap * 2u;
                uint32_t *nx = (uint32_t *)ig_mem_realloc(&ctx->alloc, out->heap ? out->idxs : NULL,
                                                          (size_t)ncap * sizeof(uint32_t));
                if (!nx) return;
                if (!out->heap) memcpy(nx, out->idxs, (size_t)out->count * sizeof(uint32_t));
                out->idxs = nx; out->cap = ncap; out->heap = true;
            }
            out->idxs[out->count++] = idx;
        }
    }
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        ev_collect_sel_text_walk(ctx, c, depth + 1u, anchor_idx, out);
    }
}

static void ev_update_text_sel_drag(ig_ctx_t *ctx, float x, float y) {
    uint32_t aidx = 0u;
    if (!ctx || !ig_node_resolve(ctx, ctx->active_text_sel_node, &aidx)) return;

    /* O(1) fast path while dragging within the anchor node and not yet multi-node */
    const ig_rect_t arc = ctx->nodes.layout_out[aidx].rect;
    if (!ctx->text_sel_multi && y >= arc.y && y <= arc.y + arc.h) {
        ev_set_node_sel_idx(ctx, aidx, ctx->text_sel_anchor_off, ev_text_node_hit_offset(ctx, aidx, x, y));
        return;
    }

    uint32_t root_idx = 0u;
    if (!ig_node_resolve(ctx, ctx->text_sel_scope_root, &root_idx)) {
        ctx->text_sel_scope_root = ev_find_text_sel_scope(ctx, ctx->text_sel_win, ctx->active_text_sel_node);
    }

    uint32_t stack_buf[128];
    ev_sel_list_t list = { stack_buf, 0u, 128u, false };
    if (ig_node_resolve(ctx, ctx->text_sel_scope_root, &root_idx)) {
        ev_collect_sel_text_walk(ctx, root_idx, 0u, aidx, &list);
    }

    int32_t ai = -1;
    for (uint32_t i = 0u; i < list.count; i++) {
        if (list.idxs[i] == aidx) { ai = (int32_t)i; break; }
    }
    if (ai < 0) { list.idxs[0] = aidx; list.count = 1u; ai = 0; }

    int32_t  fi = ai, hit_i = -1, band_i = -1, above_i = -1, below_i = -1;
    float    band_dx = 1e30f, above_bot = -1e30f, below_top = 1e30f;
    uint32_t focus_off = ctx->text_sel_anchor_off;

    for (uint32_t i = 0u; i < list.count; i++) {
        const ig_rect_t rc = ctx->nodes.layout_out[list.idxs[i]].rect;
        float bot = rc.y + rc.h;
        if (y >= rc.y && y <= bot) {
            float dx = fabsf(x - ig_clampf(x, rc.x, rc.x + rc.w));
            if (dx <= 0.0f) { hit_i = (int32_t)i; break; }
            if (band_i < 0 || dx < band_dx) { band_i = (int32_t)i; band_dx = dx; }
        } else if (bot < y && bot > above_bot) {
            above_i = (int32_t)i; above_bot = bot;
        } else if (rc.y > y && rc.y < below_top) {
            below_i = (int32_t)i; below_top = rc.y;
        }
    }

    int32_t exact_i = (hit_i >= 0) ? hit_i : band_i;
    if (exact_i >= 0) {
        fi        = exact_i;
        focus_off = ev_text_node_hit_offset(ctx, list.idxs[exact_i], x, y);
    } else if (above_i >= 0 && (below_i < 0 || above_i >= ai ||
                                (below_i > ai && (y - above_bot) <= (below_top - y)))) {
        const ig_node_content_t *acn = ig_node_content_ro(ctx, list.idxs[above_i]);
        fi = above_i; focus_off = acn ? acn->text_len : 0u;
    } else if (below_i >= 0) {
        fi = below_i; focus_off = 0u;
    }

    uint32_t lo_i = (uint32_t)(ai < fi ? ai : fi);
    uint32_t hi_i = (uint32_t)(ai < fi ? fi : ai);
    ctx->text_sel_multi = (lo_i != hi_i);

    for (uint32_t k = 0u; k < list.count; k++) {
        uint32_t nidx = list.idxs[k];
        if (k < lo_i || k > hi_i) {
            ev_set_node_sel_idx(ctx, nidx, 0u, 0u);
            continue;
        }
        const ig_node_content_t *cn = ig_node_content_ro(ctx, nidx);
        uint32_t tlen = cn ? cn->text_len : 0u;
        uint32_t aoff = ctx->text_sel_anchor_off <= tlen ? ctx->text_sel_anchor_off : tlen;
        uint32_t foff = focus_off <= tlen ? focus_off : tlen;
        uint32_t nanc = 0u, ncur = tlen;
        if (ai == fi)     { nanc = aoff; ncur = foff; }
        else if (ai < fi) { if ((int32_t)k == ai) nanc = aoff; else if ((int32_t)k == fi) ncur = foff; }
        else              { nanc = tlen; ncur = 0u; if ((int32_t)k == fi) ncur = foff; else if ((int32_t)k == ai) nanc = aoff; }
        ev_set_node_sel_idx(ctx, nidx, nanc, ncur);
    }

    if (list.heap) ig_mem_free(&ctx->alloc, list.idxs);
}

static bool ev_node_or_ancestor_is_interactive(const ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || ig_node_is_null(node)) return false;
    uint32_t cur = 0u;
    if (!ig_node_resolve(ctx, node, &cur)) return false;
    while (cur != IG_INVALID_IDX && cur < ctx->nodes.count && ctx->nodes.alive[cur]) {
        if (ctx->nodes.draggable[cur]) return true;
        const ig_node_a11y_t *a = ig_node_a11y_ro(ctx, cur);
        if (a) {
            if (a->states & IG_A11Y_STATE_FOCUSABLE) return true;
            if (a->href && a->href[0]) return true;
            switch (a->role) {
                case IG_A11Y_ROLE_BUTTON:
                case IG_A11Y_ROLE_TAB:
                case IG_A11Y_ROLE_CHECKBOX:
                case IG_A11Y_ROLE_SWITCH:
                case IG_A11Y_ROLE_RADIO:
                case IG_A11Y_ROLE_SLIDER:
                case IG_A11Y_ROLE_COMBOBOX:
                case IG_A11Y_ROLE_MENUITEM:
                case IG_A11Y_ROLE_TREEITEM:
                case IG_A11Y_ROLE_LINK:
                case IG_A11Y_ROLE_TEXTBOX:
                case IG_A11Y_ROLE_MENU:
                    return true;
                default:
                    break;
            }
        }
        ig_cursor_t c = (ig_cursor_t)ctx->nodes.style_hot[cur].cursor;
        if (c == IG_CURSOR_POINTER || c == IG_CURSOR_GRAB || c == IG_CURSOR_GRABBING ||
            c == IG_CURSOR_EW_RESIZE || c == IG_CURSOR_NS_RESIZE ||
            c == IG_CURSOR_MOVE || c == IG_CURSOR_CROSSHAIR) {
            return true;
        }
        /* Non-root bubble click/pointer-down listeners indicate interactive widgets (sliders, split panes, etc.) */
        if (ctx->nodes.parent[cur] != IG_INVALID_IDX) {
            for (uint32_t li = ctx->nodes.ev_head[cur]; li != IG_INVALID_IDX; li = ctx->listeners[li].next) {
                const ig_ev_listener_t *l = &ctx->listeners[li];
                if (l->alive && !l->passive && !l->capture &&
                    (l->type == IG_EV_CLICK || l->type == IG_EV_POINTER_DOWN)) {
                    return true;
                }
            }
        }
        cur = ctx->nodes.parent[cur];
    }
    return false;
}

typedef struct {
    ig_node_t hit_container;
    float     px;
    float     py;
    float     cur_x;
    float     cur_y;
    float     margin;
    ig_node_t best_node;
    float     best_score;
    float     best_cx;
    float     best_cy;
    ig_rect_t best_vis;
} ev_near_text_search_t;

static void ev_find_nearest_sel_text_walk(const ig_ctx_t *ctx, uint32_t idx, uint32_t depth,
                                          ev_near_text_search_t *st) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx] || depth > 48u) return;
    if (ig_node_is_display_hidden(ctx, idx)) return;
    if (ctx->nodes.style_hot[idx].opacity <= 0.01f) return;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return;

    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    uint32_t lfl = ctx->nodes.layout_hot[idx].flags;
    if ((lfl & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)) != 0u) {
        ig_rect_t cbox = ig_rect_intersect(lo->rect, lo->clip_rect);
        if (st->px < cbox.x - st->margin || st->px > cbox.x + cbox.w + st->margin ||
            st->py < cbox.y - st->margin || st->py > cbox.y + cbox.h + st->margin) {
            return;
        }
    }

    if (ctx->nodes.kind[idx] == IG_NODE_TEXT && ig_node_is_text_selectable(ctx, idx)) {
        ig_rect_t vis = ig_rect_intersect(lo->rect, lo->clip_rect);
        if (vis.w > 0.5f && vis.h > 0.5f) {
            float cx = ig_clampf(st->px, vis.x, vis.x + vis.w);
            float cy = ig_clampf(st->py, vis.y, vis.y + vis.h);
            float dx = st->px - cx;
            float dy = st->py - cy;
            float dist = sqrtf(dx * dx + dy * dy);
            if (dist <= st->margin) {
                /* Prioritize same horizontal band (dy == 0) over vertically offset text */
                float score = fabsf(dx) + fabsf(dy) * 2.5f;
                ig_node_t cand = ig_node_from_idx(ctx, idx);
                if (!ig_node_is_null(st->hit_container) &&
                    ig_node_is_ancestor_or_eq(ctx, st->hit_container, cand)) {
                    score *= 0.65f;
                }
                float cx2 = ig_clampf(st->cur_x, vis.x, vis.x + vis.w);
                float cy2 = ig_clampf(st->cur_y, vis.y, vis.y + vis.h);
                float d2x = st->cur_x - cx2;
                float d2y = st->cur_y - cy2;
                float dist2 = sqrtf(d2x * d2x + d2y * d2y);
                if (dist2 <= dist + 1.0f) {
                    score *= 0.90f;
                }
                if (ig_node_is_null(st->best_node) || score < st->best_score) {
                    st->best_node  = cand;
                    st->best_score = score;
                    st->best_cx    = cx;
                    st->best_cy    = cy;
                    st->best_vis   = vis;
                }
            }
        }
    }

    for (uint32_t c = ctx->nodes.first_child[idx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        ev_find_nearest_sel_text_walk(ctx, c, depth + 1u, st);
    }
}

static ig_node_t ev_find_nearest_selectable_text(ig_ctx_t *ctx, ig_win_t win,
                                                 ig_node_t hit_container,
                                                 float px, float py,
                                                 float cur_x, float cur_y,
                                                 float margin) {
    if (!ctx || margin <= 0.5f) return IG_NODE_NULL;
    ig_node_t root = ig_focus_trap_current(ctx);
    if (ig_node_is_null(root) || !ig_node_is_alive(ctx, root) ||
        !ig_win_eq(ig_node_window(ctx, root), win)) {
        root = ig_win_root(ctx, win);
    }
    uint32_t ridx = 0u;
    if (!ig_node_resolve(ctx, root, &ridx)) return IG_NODE_NULL;

    ev_near_text_search_t st;
    memset(&st, 0, sizeof(st));
    st.hit_container = hit_container;
    st.px            = px;
    st.py            = py;
    st.cur_x         = cur_x;
    st.cur_y         = cur_y;
    st.margin        = margin;
    st.best_node     = IG_NODE_NULL;
    st.best_score    = 1e30f;

    ev_find_nearest_sel_text_walk(ctx, ridx, 0u, &st);
    if (ig_node_is_null(st.best_node)) return IG_NODE_NULL;

    /* Ensure the nearest text node is unobstructed at its anchor point (never select behind an overlay) */
    float tx = (st.best_vis.w > 2.0f)
             ? ig_clampf(st.best_cx, st.best_vis.x + 1.0f, st.best_vis.x + st.best_vis.w - 1.0f)
             : (st.best_vis.x + st.best_vis.w * 0.5f);
    float ty = (st.best_vis.h > 2.0f)
             ? ig_clampf(st.best_cy, st.best_vis.y + 1.0f, st.best_vis.y + st.best_vis.h - 1.0f)
             : (st.best_vis.y + st.best_vis.h * 0.5f);
    ig_node_t hit = ig_hit_test(ctx, win, tx, ty, NULL);
    if (!ig_node_eq(hit, st.best_node) && !ig_node_is_ancestor_or_eq(ctx, st.best_node, hit)) {
        return IG_NODE_NULL;
    }
    return st.best_node;
}

static bool ig_sb_hit_ancestor(const ig_ctx_t *ctx, ig_node_t start, float x, float y,
                                ig_node_t *out_node, bool *out_horiz, bool *out_on_thumb,
                                ig_rect_t *out_track, ig_rect_t *out_thumb) {
    ig_node_t cur = start;
    while (!ig_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, cur, &idx)) {
            for (int axis = 0; axis < 2; axis++) {
                bool horiz = (axis == 1);
                ig_rect_t track, thumb;
                if (!ig_sb_compute_geom(ctx, idx, horiz, &track, &thumb)) continue;
                ig_rect_t hit_r = { track.x - 2.0f, track.y - 2.0f, track.w + 4.0f, track.h + 4.0f };
                if (ig_rect_contains(hit_r, x, y)) {
                    if (out_node) *out_node = cur;
                    if (out_horiz) *out_horiz = horiz;
                    if (out_track) *out_track = track;
                    if (out_thumb) *out_thumb = thumb;
                    ig_rect_t thumb_hit = { thumb.x - 2.0f, thumb.y - 2.0f, thumb.w + 4.0f, thumb.h + 4.0f };
                    if (out_on_thumb) *out_on_thumb = ig_rect_contains(thumb_hit, x, y);
                    return true;
                }
            }
        }
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static bool ig_node_is_ancestor_or_eq(const ig_ctx_t *ctx, ig_node_t anc, ig_node_t desc) {
    ig_node_t cur = desc;
    while (!ig_node_is_null(cur)) {
        if (ig_node_eq(cur, anc)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static bool ig_node_can_scroll_dir(const ig_ctx_t *ctx, ig_node_t node, float wx, float wy) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    float cur_x = lo->scroll_anim_active ? lo->scroll_target_x : lo->scroll_x;
    float cur_y = lo->scroll_anim_active ? lo->scroll_target_y : lo->scroll_y;
    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
    if ((li->flags & IG_LH_SCROLL_Y) && fabsf(wy) > 1e-4f) {
        if ((wy > 0.0f && cur_y < max_y - 0.5f) || (wy < 0.0f && cur_y > 0.5f)) return true;
    }
    if ((li->flags & IG_LH_SCROLL_X) && fabsf(wx) > 1e-4f) {
        if ((wx > 0.0f && cur_x < max_x - 0.5f) || (wx < 0.0f && cur_x > 0.5f)) return true;
    }
    return false;
}

void ig_input_pointer_move(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint64_t time_ms) {
    if (!ctx) return;
    ctx->hover_win     = win;
    ctx->hover_x       = x;
    ctx->hover_y       = y;
    ctx->has_hover_pos = true;

    /* Active scrollbar thumb drag (0 layout passes!) */
    if (!ig_node_is_null(ctx->sb_drag_node)) {
        uint32_t sidx = 0u;
        if (ig_node_resolve(ctx, ctx->sb_drag_node, &sidx)) {
            ig_rect_t track, thumb;
            if (ig_sb_compute_geom(ctx, sidx, ctx->sb_drag_horiz, &track, &thumb)) {
                const ig_layout_out_t *lo = &ctx->nodes.layout_out[sidx];
                if (ctx->sb_drag_horiz) {
                    float travel = track.w - thumb.w;
                    float frac = travel > 1e-3f ? ig_clampf((x - ctx->sb_drag_grab_px - track.x) / travel, 0.0f, 1.0f) : 0.0f;
                    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
                    (void)ig_scroll_apply_offset(ctx, sidx, frac * max_x, lo->scroll_y, true);
                } else {
                    float travel = track.h - thumb.h;
                    float frac = travel > 1e-3f ? ig_clampf((y - ctx->sb_drag_grab_px - track.y) / travel, 0.0f, 1.0f) : 0.0f;
                    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
                    (void)ig_scroll_apply_offset(ctx, sidx, lo->scroll_x, frac * max_y, true);
                }
            }
            return;
        }
        ctx->sb_drag_node = IG_NODE_NULL;
    }

    ig_vec2_t local = { 0.0f, 0.0f };
    ig_node_t target = IG_NODE_NULL;

    if (!ig_node_is_null(ctx->pointer_capture) && ig_node_is_alive(ctx, ctx->pointer_capture)) {
        target = ctx->pointer_capture;
        ig_rect_t r = ig_node_rect(ctx, target);
        local.x = x - r.x;
        local.y = y - r.y;
    } else {
        target = ig_hit_test(ctx, win, x, y, &local);
        /* Update scrollbar hover highlight (paint-only) */
        ig_node_t sbn = IG_NODE_NULL;
        bool sbh = false;
        (void)ig_sb_hit_ancestor(ctx, target, x, y, &sbn, &sbh, NULL, NULL, NULL);
        if (!ig_node_eq(ctx->sb_hover_node, sbn) || ctx->sb_hover_horiz != sbh) {
            if (ig_node_is_alive(ctx, ctx->sb_hover_node)) {
                ig_node_mark_dirty(ctx, ctx->sb_hover_node, IG_DIRTY_PAINT);
            }
            ctx->sb_hover_node  = sbn;
            ctx->sb_hover_horiz = sbh;
            if (ig_node_is_alive(ctx, sbn)) {
                ig_node_mark_dirty(ctx, sbn, IG_DIRTY_PAINT);
            }
        }
    }

    ig_update_hover(ctx, win, target, x, y, time_ms);

    /* Drag-and-drop activation past 4px deadzone */
    if (ctx->drag_candidate && !ctx->drag_active && ig_node_is_alive(ctx, ctx->drag_source)) {
        float dx = x - ctx->press_x;
        float dy = y - ctx->press_y;
        if (dx * dx + dy * dy >= 16.0f) {
            ctx->drag_active = true;
            ig_ev_t dev;
            memset(&dev, 0, sizeof(dev));
            dev.win          = win;
            dev.type         = IG_EV_DRAG_START;
            dev.target       = ctx->drag_source;
            dev.x            = x;
            dev.y            = y;
            dev.time_ms      = time_ms;
            dev.drag_source  = ctx->drag_source;
            dev.drag_type    = ctx->drag_type;
            dev.drag_payload = ctx->drag_payload;
            ig_event_dispatch(ctx, &dev);
            if (dev.prevent_default) {
                ctx->drag_active    = false;
                ctx->drag_candidate = false;
            }
        }
    }

    if (ctx->drag_active) {
        ig_vec2_t dloc = { 0, 0 };
        ig_node_t drop_hit = ig_hit_test_ex(ctx, win, x, y, ctx->drag_source, &dloc);
        ctx->drag_over = drop_hit;
        if (!ig_node_is_null(drop_hit)) {
            ig_ev_t ov;
            memset(&ov, 0, sizeof(ov));
            ov.win          = win;
            ov.type         = IG_EV_DRAG_OVER;
            ov.target       = drop_hit;
            ov.x            = x;
            ov.y            = y;
            ov.local_x      = dloc.x;
            ov.local_y      = dloc.y;
            ov.time_ms      = time_ms;
            ov.drag_source  = ctx->drag_source;
            ov.drag_type    = ctx->drag_type;
            ov.drag_payload = ctx->drag_payload;
            ig_event_dispatch(ctx, &ov);
        }
    }

    /* Forgiving text-highlight drag from slightly outside a selectable text box */
    if (ctx->text_sel_fallback_pending && !ctx->drag_active && !ctx->text_sel_dragging &&
        ig_node_is_null(ctx->pointer_capture)) {
        float fdx = x - ctx->press_x;
        float fdy = y - ctx->press_y;
        if (fdx * fdx + fdy * fdy >= 16.0f) {
            ctx->text_sel_fallback_pending = false;
            float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 16.0f;
            float margin = 1.5f * rem_px;
            ig_node_t near_txt = ev_find_nearest_selectable_text(
                ctx, ctx->text_sel_fallback_win, ctx->text_sel_fallback_hit,
                ctx->press_x, ctx->press_y, x, y, margin);
            ctx->text_sel_fallback_hit = IG_NODE_NULL;
            uint32_t sidx = 0u;
            ig_node_content_t *scn = NULL;
            if (!ig_node_is_null(near_txt) && ig_node_resolve(ctx, near_txt, &sidx) &&
                (scn = ig_node_content_mut_if(ctx, sidx)) != NULL) {
                uint32_t anc = ev_text_node_hit_offset(ctx, sidx, ctx->press_x, ctx->press_y);
                uint32_t cur = ev_text_node_hit_offset(ctx, sidx, x, y);
                scn->sel_anchor = anc;
                scn->sel_cursor = cur;
                ctx->active_text_sel_node = near_txt;
                ctx->text_sel_anchor_off  = anc;
                ctx->text_sel_win         = ctx->text_sel_fallback_win;
                ctx->text_sel_scope_root  = ev_find_text_sel_scope(ctx, ctx->text_sel_fallback_win, near_txt);
                ctx->text_sel_dragging    = true;
                ig_pointer_capture(ctx, near_txt);
                ig_node_mark_dirty(ctx, near_txt, IG_DIRTY_PAINT);
                ev_update_text_sel_drag(ctx, x, y);
            }
        }
    }

    if (ctx->text_sel_dragging && !ig_node_is_null(ctx->active_text_sel_node)) {
        ev_update_text_sel_drag(ctx, x, y);
    }

    if (!ig_node_is_null(target)) {
        ig_ev_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.win     = win;
        ev.type    = IG_EV_POINTER_MOVE;
        ev.target  = target;
        ev.x       = x;
        ev.y       = y;
        ev.local_x = local.x;
        ev.local_y = local.y;
        ev.time_ms = time_ms;
        ig_event_dispatch(ctx, &ev);
    }
}

void ig_input_pointer_leave(ig_ctx_t *ctx, ig_win_t win, uint64_t time_ms) {
    if (!ctx) return;
    ctx->has_hover_pos = false;
    ctx->hover_win     = IG_WIN_NULL;
    if (!ig_node_is_null(ctx->sb_hover_node)) {
        if (ig_node_is_alive(ctx, ctx->sb_hover_node)) {
            ig_node_mark_dirty(ctx, ctx->sb_hover_node, IG_DIRTY_PAINT);
        }
        ctx->sb_hover_node = IG_NODE_NULL;
    }
    ig_update_hover(ctx, win, IG_NODE_NULL, -1.0f, -1.0f, time_ms);
}

static uint8_t ev_next_click_streak(const ig_ctx_t *ctx, ig_node_t tgt,
                                    float x, float y, uint64_t time_ms) {
    float ddx = x - ctx->last_click_x;
    float ddy = y - ctx->last_click_y;
    bool within = !ig_node_is_null(tgt) &&
                  ig_node_eq(tgt, ctx->last_click_target) &&
                  (time_ms >= ctx->last_click_ms) &&
                  (time_ms - ctx->last_click_ms <= 400u) &&
                  (ddx * ddx + ddy * ddy <= 36.0f);
    if (!within) return 1u;
    return (ctx->click_streak < 3u) ? (uint8_t)(ctx->click_streak + 1u) : 1u;
}

static bool ev_node_matches_win(const ig_ctx_t *ctx, ig_node_t node, ig_win_t win) {
    return ig_win_is_null(win) || (!ig_node_is_null(node) && ig_win_eq(ig_node_window(ctx, node), win));
}

void ig_input_pointer_cancel(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return;
    uint64_t now = (ctx->has_backend && ctx->backend.now_ms)
                 ? ctx->backend.now_ms(ctx->backend.ud) : ctx->now_ms;

    bool all_wins = ig_win_is_null(win);
    bool m_cap    = ev_node_matches_win(ctx, ctx->pointer_capture, win);
    bool m_drag   = ev_node_matches_win(ctx, ctx->drag_source, win);
    bool m_press  = ev_node_matches_win(ctx, ctx->press_target, win);
    bool m_sb     = ev_node_matches_win(ctx, ctx->sb_drag_node, win);

    ig_node_t targets[3] = {
        m_cap ? ctx->pointer_capture : IG_NODE_NULL,
        (m_drag && ctx->drag_active) ? ctx->drag_source : IG_NODE_NULL,
        m_press ? ctx->press_target : IG_NODE_NULL
    };
    ig_node_t prev_sb  = m_sb ? ctx->sb_drag_node : IG_NODE_NULL;
    uint8_t   prev_btn = ctx->press_button;

    if (m_sb) ctx->sb_drag_node = IG_NODE_NULL;
    if (m_drag) {
        ctx->drag_active    = false;
        ctx->drag_candidate = false;
        ctx->drag_source    = IG_NODE_NULL;
        ctx->drag_over      = IG_NODE_NULL;
    }
    if (ctx->text_sel_dragging && (all_wins || ig_win_eq(ctx->text_sel_win, win))) {
        ctx->text_sel_dragging = false;
    }
    if (ctx->text_sel_fallback_pending && (all_wins || ig_win_eq(ctx->text_sel_fallback_win, win))) {
        ctx->text_sel_fallback_pending = false;
        ctx->text_sel_fallback_hit     = IG_NODE_NULL;
    }
    if (m_press) {
        ctx->insp_suppressed_press = false;
        ctx->press_target          = IG_NODE_NULL;
    }
    if (m_cap) ctx->pointer_capture = IG_NODE_NULL;
    if (m_press || ev_node_matches_win(ctx, ctx->last_click_target, win)) {
        ctx->click_streak      = 0u;
        ctx->last_click_target = IG_NODE_NULL;
    }

    if (!ig_node_is_null(prev_sb))    ig_node_mark_dirty(ctx, prev_sb, IG_DIRTY_PAINT);
    if (!ig_node_is_null(targets[2])) ig_mark_tactile_ancestors_paint(ctx, targets[2]);

    /* Dispatch along the deepest live descendant of each active ancestor chain so
     * shared ancestors never receive redundant capture/bubble cancellation events. */
    for (uint32_t i = 0u; i < 3u; i++) {
        ig_win_t tw = ig_node_window(ctx, targets[i]);
        if (ig_win_is_null(tw)) continue;
        bool skip = false;
        for (uint32_t j = 0u; j < 3u; j++) {
            if (j == i || ig_node_is_null(targets[j])) continue;
            bool same = ig_node_eq(targets[j], targets[i]);
            if ((same && j < i) || (!same && ig_node_is_ancestor_or_eq(ctx, targets[i], targets[j]))) {
                skip = true;
                break;
            }
        }
        if (skip) continue;
        ig_ev_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.win     = tw;
        ev.type    = IG_EV_POINTER_CANCEL;
        ev.target  = targets[i];
        ev.x       = ctx->hover_x;
        ev.y       = ctx->hover_y;
        ev.button  = prev_btn;
        ev.mods    = ctx->input_mods;
        ev.time_ms = now;
        ig_event_dispatch(ctx, &ev);
    }

    if (all_wins ||
        (ctx->touch_active && ig_win_eq(ctx->touch_win, win)) ||
        (ctx->touch_mom_active && ig_win_eq(ctx->touch_mom_win, win))) {
        ig_input_touch_cancel(ctx, win, -1, now);
    }
}

void ig_input_pointer_down(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint8_t button, uint64_t time_ms) {
    if (!ctx) return;
    ig_touch_cancel_momentum(ctx);
    if (button != IG_MOUSE_LEFT) {
        ctx->click_streak      = 0u;
        ctx->last_click_target = IG_NODE_NULL;
    }
    if (button == IG_MOUSE_BACK || button == IG_MOUSE_FORWARD) {
        if (!ctx->host_owns_nav_shortcuts) {
            ig_input_nav(ctx, win, button == IG_MOUSE_FORWARD, time_ms);
        }
        return;
    }
    ctx->hover_win     = win;
    ctx->hover_x       = x;
    ctx->hover_y       = y;
    ctx->has_hover_pos = true;
    if (ctx->keyboard_mode) {
        ctx->keyboard_mode = false;
        if (ig_node_is_alive(ctx, ctx->focus_node)) {
            ig_node_mark_dirty(ctx, ctx->focus_node, IG_DIRTY_PAINT);
        }
    }

    ig_vec2_t local = { 0.0f, 0.0f };
    ig_node_t target = ig_hit_test(ctx, win, x, y, &local);
    ig_update_hover(ctx, win, target, x, y, time_ms);

    /* Interactive scrollbar thumb drag or track jump */
    if (button == 0u) {
        ig_node_t sbn = IG_NODE_NULL;
        bool sbh = false, on_thumb = false;
        ig_rect_t track, thumb;
        if (ig_sb_hit_ancestor(ctx, target, x, y, &sbn, &sbh, &on_thumb, &track, &thumb)) {
            uint32_t sidx = 0u;
            if (ig_node_resolve(ctx, sbn, &sidx)) {
                ctx->sb_drag_node  = sbn;
                ctx->sb_drag_horiz = sbh;
                ig_pointer_capture(ctx, sbn);
                if (on_thumb) {
                    ctx->sb_drag_grab_px = sbh ? (x - thumb.x) : (y - thumb.y);
                } else {
                    const ig_layout_out_t *lo = &ctx->nodes.layout_out[sidx];
                    if (sbh) {
                        ctx->sb_drag_grab_px = thumb.w * 0.5f;
                        float travel = track.w - thumb.w;
                        float frac = travel > 1e-3f ? ig_clampf((x - thumb.w * 0.5f - track.x) / travel, 0.0f, 1.0f) : 0.0f;
                        float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
                        (void)ig_scroll_apply_offset(ctx, sidx, frac * max_x, lo->scroll_y, true);
                    } else {
                        ctx->sb_drag_grab_px = thumb.h * 0.5f;
                        float travel = track.h - thumb.h;
                        float frac = travel > 1e-3f ? ig_clampf((y - thumb.h * 0.5f - track.y) / travel, 0.0f, 1.0f) : 0.0f;
                        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
                        (void)ig_scroll_apply_offset(ctx, sidx, lo->scroll_x, frac * max_y, true);
                    }
                }
                if (!ig_node_is_null(ctx->focus_node)) {
                    ig_focus_clear(ctx);
                }
                ctx->focus_anchor_node = !ig_node_is_null(target) ? target : sbn;
                ig_node_mark_dirty(ctx, sbn, IG_DIRTY_PAINT);
                return;
            }
        }
    }

    /* When Element Inspector or a host pointer-intercept mode (e.g. Workbench comment mode)
     * is active over a non-ignored target, intercept left-click cleanly BEFORE tactile press,
     * drag initiation, focus changes, or prose text selection can start. */
    ctx->insp_suppressed_press = false;
    bool host_intercept = (button == 0u && ctx->pointer_intercept_fn &&
                           ctx->pointer_intercept_fn(ctx, target, NULL, ctx->pointer_intercept_ud));
    if (button == 0u && ((ctx->inspector_intercept_fn && ctx->inspector_intercept_fn(ctx, target)) || host_intercept)) {
        ctx->press_target          = IG_NODE_NULL;
        ctx->drag_candidate        = false;
        ctx->drag_active           = false;
        ctx->drag_source           = IG_NODE_NULL;
        ctx->insp_suppressed_press = true;
        if (!ig_node_is_null(target)) {
            ig_ev_t ev;
            memset(&ev, 0, sizeof(ev));
            ev.win     = win;
            ev.type    = IG_EV_POINTER_DOWN;
            ev.target  = target;
            ev.x       = x;
            ev.y       = y;
            ev.local_x = local.x;
            ev.local_y = local.y;
            ev.button  = button;
            ev.time_ms = time_ms;
            ig_event_dispatch(ctx, &ev);
        }
        return;
    }

    ctx->press_target = target;
    ctx->press_button = button;
    ctx->press_x      = x;
    ctx->press_y      = y;
    if (button == 0u) ig_mark_tactile_ancestors_paint(ctx, target);

    /* Check if target or ancestor is draggable */
    ctx->drag_candidate = false;
    ctx->drag_active    = false;
    ctx->drag_source    = IG_NODE_NULL;
    if (button == 0u) {
        ig_node_t cur = target;
        while (!ig_node_is_null(cur)) {
            uint32_t idx = 0u;
            if (ig_node_resolve(ctx, cur, &idx) && ctx->nodes.draggable[idx]) {
                const ig_node_meta_t *m = ig_node_meta_ro(ctx, idx);
                ctx->drag_candidate = true;
                ctx->drag_source    = cur;
                ctx->drag_type      = m ? m->drag_type : 0u;
                ctx->drag_payload   = m ? m->drag_payload : NULL;
                break;
            }
            cur = ig_node_parent(ctx, cur);
        }
    }

    /* Move focus to nearest focusable ancestor on pointer down; always record DOM anchor */
    ig_node_t fcur = target;
    bool focused_any = false;
    while (!ig_node_is_null(fcur)) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, fcur, &idx) &&
            (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_FOCUSABLE) &&
            !(ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_DISABLED)) {
            ig_focus_set(ctx, fcur);
            ctx->focus_anchor_node = fcur;
            focused_any = true;
            break;
        }
        fcur = ig_node_parent(ctx, fcur);
    }
    if (!focused_any) {
        if (!ig_node_is_null(ctx->focus_node)) {
            ig_focus_clear(ctx);
        }
        ctx->focus_anchor_node = target;
    }

    /* Selectable text node drag-highlight initiation (automatic for readable prose!) */
    ctx->text_sel_fallback_pending = false;
    ctx->text_sel_fallback_hit     = IG_NODE_NULL;
    bool direct_sel_txt = false;
    if (button == 0u) {
        uint32_t tidx = 0u;
        ig_node_content_t *tcn = NULL;
        bool is_sel_txt = ig_node_resolve(ctx, target, &tidx) &&
                          ig_node_is_text_selectable(ctx, tidx) &&
                          (tcn = ig_node_content_mut_if(ctx, tidx)) != NULL;
        if (!is_sel_txt) {
            ev_clear_active_text_sel(ctx);
        } else {
            direct_sel_txt = true;
            ev_clear_active_text_sel(ctx);
            uint32_t pos = ev_text_node_hit_offset(ctx, tidx, x, y);
            tcn->sel_anchor = pos;
            tcn->sel_cursor = pos;
            ctx->active_text_sel_node = target;
            ctx->text_sel_anchor_off  = pos;
            ctx->text_sel_win         = win;
            ctx->text_sel_scope_root  = ev_find_text_sel_scope(ctx, win, target);
            ctx->text_sel_dragging    = true;
            ig_pointer_capture(ctx, target);
            ig_node_mark_dirty(ctx, target, IG_DIRTY_PAINT);
        }
    }

    bool down_prevented = false;
    if (!ig_node_is_null(target)) {
        ig_ev_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.win         = win;
        ev.type        = IG_EV_POINTER_DOWN;
        ev.target      = target;
        ev.x           = x;
        ev.y           = y;
        ev.local_x     = local.x;
        ev.local_y     = local.y;
        ev.button      = button;
        ev.click_count = (button == IG_MOUSE_LEFT) ? ev_next_click_streak(ctx, target, x, y, time_ms) : 1u;
        ev.mods        = ctx->input_mods;
        ev.time_ms     = time_ms;
        down_prevented = ig_event_dispatch(ctx, &ev);
    }

    if (button == 0u && !direct_sel_txt && !down_prevented &&
        !ctx->drag_candidate && !ctx->text_sel_dragging &&
        ig_node_is_null(ctx->pointer_capture) &&
        !ev_node_or_ancestor_is_interactive(ctx, target)) {
        ctx->text_sel_fallback_pending = true;
        ctx->text_sel_fallback_win     = win;
        ctx->text_sel_fallback_hit     = target;
    }
}

void ig_input_pointer_up(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint8_t button, uint64_t time_ms) {
    if (!ctx) return;
    if (button != IG_MOUSE_LEFT) {
        ctx->click_streak      = 0u;
        ctx->last_click_target = IG_NODE_NULL;
    }
    if (button == IG_MOUSE_BACK || button == IG_MOUSE_FORWARD) return;
    ctx->hover_win     = win;
    ctx->hover_x       = x;
    ctx->hover_y       = y;
    ctx->has_hover_pos = true;

    if (!ig_node_is_null(ctx->sb_drag_node)) {
        ig_node_t prev = ctx->sb_drag_node;
        ctx->sb_drag_node = IG_NODE_NULL;
        if (ig_node_eq(ctx->pointer_capture, prev)) ctx->pointer_capture = IG_NODE_NULL;
        if (ig_node_is_alive(ctx, prev)) ig_node_mark_dirty(ctx, prev, IG_DIRTY_PAINT);
        ctx->press_target = IG_NODE_NULL;
        return;
    }

    if (button == 0u && ctx->insp_suppressed_press) {
        ctx->insp_suppressed_press = false;
        ctx->press_target          = IG_NODE_NULL;
        return;
    }

    ig_vec2_t local = { 0.0f, 0.0f };
    ig_node_t hit = ig_hit_test(ctx, win, x, y, &local);
    ig_node_t target = (!ig_node_is_null(ctx->pointer_capture) && ig_node_is_alive(ctx, ctx->pointer_capture))
                      ? ctx->pointer_capture : hit;

    if (ctx->drag_active) {
        ig_vec2_t dloc = { 0, 0 };
        ig_node_t drop_hit = ig_hit_test_ex(ctx, win, x, y, ctx->drag_source, &dloc);
        bool accepted = false;
        if (!ig_node_is_null(drop_hit)) {
            ig_ev_t drop_ev;
            memset(&drop_ev, 0, sizeof(drop_ev));
            drop_ev.win          = win;
            drop_ev.type         = IG_EV_DROP;
            drop_ev.target       = drop_hit;
            drop_ev.x            = x;
            drop_ev.y            = y;
            drop_ev.local_x      = dloc.x;
            drop_ev.local_y      = dloc.y;
            drop_ev.time_ms      = time_ms;
            drop_ev.drag_source  = ctx->drag_source;
            drop_ev.drag_type    = ctx->drag_type;
            drop_ev.drag_payload = ctx->drag_payload;
            ig_event_dispatch(ctx, &drop_ev);
            accepted = drop_ev.drop_accepted;
        }
        if (ig_node_is_alive(ctx, ctx->drag_source)) {
            ig_ev_t end_ev;
            memset(&end_ev, 0, sizeof(end_ev));
            end_ev.win           = win;
            end_ev.type          = IG_EV_DRAG_END;
            end_ev.target        = ctx->drag_source;
            end_ev.x             = x;
            end_ev.y             = y;
            end_ev.time_ms       = time_ms;
            end_ev.drag_source   = ctx->drag_source;
            end_ev.drag_type     = ctx->drag_type;
            end_ev.drag_payload  = ctx->drag_payload;
            end_ev.drop_accepted = accepted;
            ig_event_dispatch(ctx, &end_ev);
        }
        ctx->drag_active    = false;
        ctx->drag_candidate = false;
        ctx->drag_source    = IG_NODE_NULL;
        ctx->drag_over      = IG_NODE_NULL;
        ig_mark_tactile_ancestors_paint(ctx, ctx->press_target);
        ctx->press_target   = IG_NODE_NULL;
        return;
    }
    ctx->drag_candidate = false;
    ctx->text_sel_fallback_pending = false;
    ctx->text_sel_fallback_hit     = IG_NODE_NULL;

    if (ctx->text_sel_dragging) {
        ctx->text_sel_dragging = false;
        if (ig_node_eq(ctx->pointer_capture, ctx->active_text_sel_node)) {
            ctx->pointer_capture = IG_NODE_NULL;
        }
    }

    if (!ig_node_is_null(target)) {
        ig_ev_t up;
        memset(&up, 0, sizeof(up));
        up.win         = win;
        up.type        = IG_EV_POINTER_UP;
        up.target      = target;
        up.x           = x;
        up.y           = y;
        up.local_x     = local.x;
        up.local_y     = local.y;
        up.button      = button;
        up.click_count = (button == IG_MOUSE_LEFT &&
                          button == ctx->press_button &&
                          !ig_node_is_null(ctx->press_target))
                       ? ev_next_click_streak(ctx, hit, x, y, time_ms) : 1u;
        up.mods        = ctx->input_mods;
        up.time_ms     = time_ms;
        ig_event_dispatch(ctx, &up);
    }

    /* Click / Double-click / Triple-click detection */
    if (!ig_node_is_null(hit) && !ig_node_is_null(ctx->press_target) && button == ctx->press_button) {
        /* Common ancestor or same target click */
        ig_node_t click_target = ig_node_eq(hit, ctx->press_target) ? hit : IG_NODE_NULL;
        if (ig_node_is_null(click_target)) {
            /* Find lowest common ancestor */
            ig_node_t a = hit;
            while (!ig_node_is_null(a) && ig_node_is_null(click_target)) {
                ig_node_t b = ctx->press_target;
                while (!ig_node_is_null(b)) {
                    if (ig_node_eq(a, b)) { click_target = a; break; }
                    b = ig_node_parent(ctx, b);
                }
                a = ig_node_parent(ctx, a);
            }
        }
        if (!ig_node_is_null(click_target)) {
            const char *href_url = NULL;
            ig_node_t href_node = ig_find_href_node(ctx, click_target, &href_url);
            bool open_new_tab = (href_url && href_url[0]) &&
                                (button == IG_MOUSE_MIDDLE ||
                                 (button == IG_MOUSE_LEFT &&
                                  (ctx->input_mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u));

            if (open_new_tab) {
                (void)ig_open_url(ctx, href_url);
            } else if (button == IG_MOUSE_LEFT) {
                ctx->click_streak      = ev_next_click_streak(ctx, click_target, x, y, time_ms);
                ctx->last_click_target = click_target;
                ctx->last_click_ms     = time_ms;
                ctx->last_click_x      = x;
                ctx->last_click_y      = y;

                bool had_click_l = (!ig_node_is_null(href_node))
                                 ? ig_node_has_click_listener_in_chain(ctx, click_target, href_node)
                                 : false;

                ig_ev_t clk;
                memset(&clk, 0, sizeof(clk));
                clk.win         = win;
                clk.type        = IG_EV_CLICK;
                clk.target      = click_target;
                clk.x           = x;
                clk.y           = y;
                clk.local_x     = local.x;
                clk.local_y     = local.y;
                clk.button      = button;
                clk.mods        = ctx->input_mods;
                clk.click_count = ctx->click_streak;
                clk.time_ms     = time_ms;
                ig_event_dispatch(ctx, &clk);

                if (!clk.prevent_default && !had_click_l && !ig_node_is_null(href_node) &&
                    ig_node_is_alive(ctx, href_node)) {
                    const char *live_href = ig_a11y_get_href(ctx, href_node);
                    if (live_href && live_href[0]) {
                        if ((live_href[0] == '#' || live_href[0] == '/') && ctx->router_go) {
                            ctx->router_go(ctx, live_href);
                        } else {
                            (void)ig_open_url(ctx, live_href);
                        }
                    }
                }

                /* Inline rich-text clickable span activation (left-click without drag selection) */
                if (!clk.prevent_default && ctx->click_streak == 1u) {
                    uint32_t cidx = 0u;
                    if (ig_node_resolve(ctx, click_target, &cidx) &&
                        ctx->nodes.kind[cidx] == IG_NODE_TEXT) {
                        const ig_node_content_t *cn = ig_node_content_ro(ctx, cidx);
                        if (cn) {
                            bool has_drag_sel = ig_node_is_text_selectable(ctx, cidx) &&
                                                (cn->sel_anchor != cn->sel_cursor);
                            if (!has_drag_sel && cn->span_click_fn && cn->span_count > 0u) {
                                uint32_t lid = ig_text_hit_span_link(ctx, cidx, x, y);
                                if (lid != 0u && ig_text_hit_span_link(ctx, cidx, ctx->press_x, ctx->press_y) == lid) {
                                    ig_span_click_fn fn = cn->span_click_fn;
                                    void             *ud = cn->span_click_ud;
                                    fn(ctx, click_target, lid, ud);
                                }
                            }
                        }
                    }
                }

                if (ctx->click_streak == 2u) {
                    /* Double-click word selection on readable selectable text node */
                    uint32_t cidx = 0u;
                    ig_node_content_t *cn = NULL;
                    if (ig_node_resolve(ctx, click_target, &cidx) &&
                        ig_node_is_text_selectable(ctx, cidx) &&
                        (cn = ig_node_content_mut_if(ctx, cidx)) != NULL &&
                        cn->text_len > 0u) {
                        uint32_t pos = ev_text_node_hit_offset(ctx, cidx, x, y);
                        if (pos >= cn->text_len) pos = cn->text_len - 1u;
                        if (cn->text[pos] == '\n' && pos > 0u) pos--;
                        bool w = ev_is_word_ch((uint8_t)cn->text[pos]);
                        uint32_t lo = pos, hi = pos + 1u;
                        while (lo > 0u && ev_is_word_ch((uint8_t)cn->text[lo - 1u]) == w && cn->text[lo - 1u] != '\n') lo--;
                        while (hi < cn->text_len && ev_is_word_ch((uint8_t)cn->text[hi]) == w && cn->text[hi] != '\n') hi++;
                        ev_clear_active_text_sel(ctx);
                        ig_node_set_text_selection(ctx, click_target, lo, hi);
                    }
                    clk.type = IG_EV_DBLCLICK;
                    clk.stop_propagation = false;
                    clk.prevent_default  = false;
                    ig_event_dispatch(ctx, &clk);
                } else if (ctx->click_streak >= 3u) {
                    uint32_t cidx = 0u;
                    const ig_node_content_t *cn = NULL;
                    if (ig_node_resolve(ctx, click_target, &cidx) &&
                        ig_node_is_text_selectable(ctx, cidx) &&
                        (cn = ig_node_content_ro(ctx, cidx)) != NULL) {
                        uint32_t full_len = cn->text_len;
                        ev_clear_active_text_sel(ctx);
                        ig_node_set_text_selection(ctx, click_target, 0u, full_len);
                    }
                    clk.type = IG_EV_TRIPLECLICK;
                    clk.stop_propagation = false;
                    clk.prevent_default  = false;
                    ig_event_dispatch(ctx, &clk);
                }
            }
        }
    }

    if (!ig_node_is_null(ctx->press_target)) {
        ig_mark_tactile_ancestors_paint(ctx, ctx->press_target);
    }
    ctx->press_target = IG_NODE_NULL;
}

static bool ig_wheel_dispatch_internal(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                                        float wx, float wy, int32_t v120_x, int32_t v120_y,
                                        ig_wheel_source_t source, bool smooth, uint64_t time_ms,
                                        bool is_touch_source) {
    if (!ctx) return false;
    if (!is_touch_source) {
        ig_touch_cancel_momentum(ctx);
    } else if (!ig_node_is_null(ctx->touch_scroll_node)) {
        if (!ig_node_is_alive(ctx, ctx->touch_scroll_node) ||
            !ig_node_is_effectively_visible(ctx, ctx->touch_scroll_node)) {
            ctx->touch_scroll_node = IG_NODE_NULL;
            if (!ctx->touch_active) return false;
        } else {
            bool moved = smooth
                       ? ig_scroll_by_smooth(ctx, ctx->touch_scroll_node, wx, wy)
                       : ig_scroll_by(ctx, ctx->touch_scroll_node, wx, wy);
            if (moved) {
                ctx->last_wheel_node = ctx->touch_scroll_node;
                ctx->last_wheel_ms   = time_ms;
                return true;
            }
            /* During active drag, chain cleanly to an enclosing scrollable ancestor
             * (nested scroll containers) without hit-testing passing overlays.
             * During momentum fling, stop cleanly at the container boundary. */
            if (!ctx->touch_active) return false;
            ig_node_t anc = ig_node_parent(ctx, ctx->touch_scroll_node);
            while (!ig_node_is_null(anc)) {
                bool anc_moved = smooth
                               ? ig_scroll_by_smooth(ctx, anc, wx, wy)
                               : ig_scroll_by(ctx, anc, wx, wy);
                if (anc_moved) {
                    ctx->touch_scroll_node = anc;
                    ctx->last_wheel_node   = anc;
                    ctx->last_wheel_ms     = time_ms;
                    return true;
                }
                anc = ig_node_parent(ctx, anc);
            }
            return false;
        }
    }
    ig_vec2_t local = { 0.0f, 0.0f };
    ig_node_t target = ig_hit_test(ctx, win, x, y, &local);
    if (ig_node_is_null(target)) return false;

    /* Anti-scroll-hijack latching (220ms window) */
    if (!ig_node_is_null(ctx->last_wheel_node) &&
        ig_node_is_alive(ctx, ctx->last_wheel_node) &&
        time_ms >= ctx->last_wheel_ms &&
        (time_ms - ctx->last_wheel_ms) <= 220u &&
        ig_node_is_ancestor_or_eq(ctx, ctx->last_wheel_node, target) &&
        ig_node_can_scroll_dir(ctx, ctx->last_wheel_node, wx, wy)) {
        bool moved = smooth
                   ? ig_scroll_by_smooth(ctx, ctx->last_wheel_node, wx, wy)
                   : ig_scroll_by(ctx, ctx->last_wheel_node, wx, wy);
        if (moved) {
            ctx->last_wheel_ms = time_ms;
            if (is_touch_source) ctx->touch_scroll_node = ctx->last_wheel_node;
            return true;
        }
    }

    int32_t sx = v120_x / 120;
    int32_t sy = v120_y / 120;

    ig_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win           = win;
    ev.type          = IG_EV_WHEEL;
    ev.target        = target;
    ev.x             = x;
    ev.y             = y;
    ev.local_x       = local.x;
    ev.local_y       = local.y;
    ev.wheel_x       = wx;
    ev.wheel_y       = wy;
    ev.wheel_v120_x  = v120_x;
    ev.wheel_v120_y  = v120_y;
    ev.wheel_steps_x = sx;
    ev.wheel_steps_y = sy;
    ev.wheel_steps   = (sy != 0) ? sy : sx;
    ev.wheel_source  = source;
    ev.mods          = ctx->input_mods;
    ev.time_ms       = time_ms;
    bool prevented = ig_event_dispatch(ctx, &ev);
    if (prevented) return true;

    /* Default wheel bubbling: scroll nearest scrollable ancestor that can consume delta */
    ig_node_t cur = target;
    while (!ig_node_is_null(cur)) {
        bool moved = smooth
                   ? ig_scroll_by_smooth(ctx, cur, wx, wy)
                   : ig_scroll_by(ctx, cur, wx, wy);
        if (moved) {
            ctx->last_wheel_node = cur;
            ctx->last_wheel_ms   = time_ms;
            if (is_touch_source) ctx->touch_scroll_node = cur;
            return true;
        }
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

void ig_input_wheel_v120(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                         float wx, float wy, int32_t v120_x, int32_t v120_y,
                         ig_wheel_source_t source, bool smooth, uint64_t time_ms) {
    (void)ig_wheel_dispatch_internal(ctx, win, x, y, wx, wy, v120_x, v120_y, source, smooth, time_ms, false);
}

void ig_input_wheel_ex(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                        float wx, float wy, bool smooth, uint64_t time_ms) {
    int32_t vx = (smooth && wx != 0.0f) ? (wx > 0.0f ? 120 : -120) : 0;
    int32_t vy = (smooth && wy != 0.0f) ? (wy > 0.0f ? 120 : -120) : 0;
    (void)ig_wheel_dispatch_internal(ctx, win, x, y, wx, wy, vx, vy,
                                     smooth ? IG_WHEEL_MOUSE : IG_WHEEL_TOUCHPAD, smooth, time_ms, false);
}

void ig_input_wheel(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                     float wx, float wy, uint64_t time_ms) {
    ig_input_wheel_ex(ctx, win, x, y, wx, wy, false, time_ms);
}

/* ==================== Single-Touch Drag, Tap Discrimination & Inertial Momentum ==================== */

#define IG_TOUCH_MAX_SAMPLES       12u
#define IG_TOUCH_TAP_SLOP_PX       8.0f
#define IG_TOUCH_AXIS_LOCK_RATIO   1.5f
#define IG_TOUCH_MOM_STOP_SPEED    40.0f
#define IG_TOUCH_FLING_MIN_SPEED   80.0f
#define IG_TOUCH_FLING_MAX_SPEED   4500.0f
#define IG_TOUCH_MOM_MIN_SPEED     25.0f
#define IG_TOUCH_MOM_TAU_SEC       0.34f
#define IG_TOUCH_SAMPLE_WINDOW_MS  100u
#define IG_TOUCH_STALE_RELEASE_MS  80u
#define IG_TOUCH_MIN_FLING_DT_MS   8u

static inline float ig_touch_hypot(float x, float y) {
    return sqrtf(x * x + y * y);
}

static void ig_touch_push_sample(ig_ctx_t *ctx, float x, float y, uint64_t time_ms) {
    ctx->touch_samples[ctx->touch_sample_head].x       = x;
    ctx->touch_samples[ctx->touch_sample_head].y       = y;
    ctx->touch_samples[ctx->touch_sample_head].time_ms = time_ms;
    ctx->touch_sample_head = (uint8_t)((ctx->touch_sample_head + 1u) % IG_TOUCH_MAX_SAMPLES);
    if (ctx->touch_sample_count < IG_TOUCH_MAX_SAMPLES) {
        ctx->touch_sample_count++;
    }
}

void ig_touch_cancel_momentum(ig_ctx_t *ctx) {
    if (!ctx) return;
    ctx->touch_mom_active = false;
    ctx->touch_mom_win    = IG_WIN_NULL;
    ctx->touch_mom_vx     = 0.0f;
    ctx->touch_mom_vy     = 0.0f;
    if (!ctx->touch_active) {
        ctx->touch_scroll_node = IG_NODE_NULL;
    }
}

void ig_input_touch_down(ig_ctx_t *ctx, ig_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms) {
    if (!ctx) return;
    if (g_ig_canvas_hooks_registered && ctx->canvas_touch_hook &&
        ctx->canvas_touch_hook(ctx, win, 0u, touch_id, x, y, time_ms)) return;
    if (ctx->touch_active) return; /* ignore secondary touches cleanly */

    bool stopped_mom = false;
    if (ctx->touch_mom_active) {
        if (ig_touch_hypot(ctx->touch_mom_vx, ctx->touch_mom_vy) > IG_TOUCH_MOM_STOP_SPEED) {
            stopped_mom = true;
        }
        ig_touch_cancel_momentum(ctx);
    }

    ctx->touch_active           = true;
    ctx->touch_id               = touch_id;
    ctx->touch_win              = win;
    ctx->touch_start_x          = x;
    ctx->touch_start_y          = y;
    ctx->touch_last_x           = x;
    ctx->touch_last_y           = y;
    ctx->touch_last_ms          = time_ms;
    ctx->touch_is_scrolling     = false;
    ctx->touch_axis_lock        = 0u;
    ctx->touch_stopped_momentum = stopped_mom;
    ctx->touch_scroll_node      = IG_NODE_NULL;
    ctx->touch_sample_head      = 0u;
    ctx->touch_sample_count     = 0u;
    ig_touch_push_sample(ctx, x, y, time_ms);
}

void ig_input_touch_move(ig_ctx_t *ctx, ig_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms) {
    if (!ctx) return;
    if (g_ig_canvas_hooks_registered && ctx->canvas_touch_hook &&
        ctx->canvas_touch_hook(ctx, win, 1u, touch_id, x, y, time_ms)) return;
    if (!ctx->touch_active || touch_id != ctx->touch_id) return;
    ig_win_t use_win = !ig_win_is_null(win) ? win : ctx->touch_win;

    if (!ctx->touch_is_scrolling) {
        float dx_total = x - ctx->touch_start_x;
        float dy_total = y - ctx->touch_start_y;
        if (ig_touch_hypot(dx_total, dy_total) >= IG_TOUCH_TAP_SLOP_PX) {
            ctx->touch_is_scrolling = true;
            float ax = fabsf(dx_total);
            float ay = fabsf(dy_total);
            if (ay > ax * IG_TOUCH_AXIS_LOCK_RATIO) {
                ctx->touch_axis_lock = 2u; /* vertical lock */
            } else if (ax > ay * IG_TOUCH_AXIS_LOCK_RATIO) {
                ctx->touch_axis_lock = 1u; /* horizontal lock */
            } else {
                ctx->touch_axis_lock = 0u; /* unlocked diagonal */
            }
            ig_input_pointer_leave(ctx, use_win, time_ms);
        }
    }

    if (ctx->touch_is_scrolling) {
        float step_x = ctx->touch_last_x - x;
        float step_y = ctx->touch_last_y - y;
        if (ctx->touch_axis_lock == 2u) step_x = 0.0f;
        else if (ctx->touch_axis_lock == 1u) step_y = 0.0f;
        ctx->touch_last_x = x;
        ctx->touch_last_y = y;
        if (fabsf(step_x) > 1e-4f || fabsf(step_y) > 1e-4f) {
            (void)ig_wheel_dispatch_internal(ctx, use_win, x, y, step_x, step_y,
                                             0, 0, IG_WHEEL_TOUCHPAD, false, time_ms, true);
        }
    }

    ctx->touch_last_ms = time_ms;
    ig_touch_push_sample(ctx, x, y, time_ms);
}

void ig_input_touch_up(ig_ctx_t *ctx, ig_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms) {
    if (!ctx) return;
    if (g_ig_canvas_hooks_registered && ctx->canvas_touch_hook &&
        ctx->canvas_touch_hook(ctx, win, 2u, touch_id, x, y, time_ms)) return;
    if (!ctx->touch_active || touch_id != ctx->touch_id) return;
    ig_win_t use_win = !ig_win_is_null(win) ? win : ctx->touch_win;

    bool     was_scrolling = ctx->touch_is_scrolling;
    bool     stopped_mom   = ctx->touch_stopped_momentum;
    uint8_t  axis_lock     = ctx->touch_axis_lock;
    uint64_t last_ms       = ctx->touch_last_ms;

    ctx->touch_active           = false;
    ctx->touch_is_scrolling     = false;
    ctx->touch_stopped_momentum = false;

    if (!was_scrolling) {
        ctx->touch_scroll_node = IG_NODE_NULL;
        if (!stopped_mom) {
            ig_input_pointer_move(ctx, use_win, x, y, time_ms);
            ig_input_pointer_down(ctx, use_win, x, y, IG_MOUSE_LEFT, time_ms);
            ig_input_pointer_up(ctx, use_win, x, y, IG_MOUSE_LEFT, time_ms);
        }
        return;
    }

    /* Multi-sample rolling velocity fling estimation */
    if (ctx->touch_sample_count >= 2u &&
        time_ms >= last_ms &&
        (time_ms - last_ms) <= IG_TOUCH_STALE_RELEASE_MS) {
        uint32_t latest_idx = (uint32_t)((ctx->touch_sample_head + IG_TOUCH_MAX_SAMPLES - 1u) % IG_TOUCH_MAX_SAMPLES);
        uint32_t start_idx  = (uint32_t)((ctx->touch_sample_head + IG_TOUCH_MAX_SAMPLES - ctx->touch_sample_count) % IG_TOUCH_MAX_SAMPLES);
        const ig_touch_sample_t *latest = &ctx->touch_samples[latest_idx];
        const ig_touch_sample_t *oldest = NULL;
        for (uint8_t i = 0u; i < ctx->touch_sample_count; i++) {
            uint32_t idx = (start_idx + (uint32_t)i) % IG_TOUCH_MAX_SAMPLES;
            const ig_touch_sample_t *s = &ctx->touch_samples[idx];
            if (time_ms >= s->time_ms && (time_ms - s->time_ms) <= IG_TOUCH_SAMPLE_WINDOW_MS) {
                oldest = s;
                break;
            }
        }
        if (oldest && latest->time_ms >= oldest->time_ms) {
            uint64_t dt_ms = latest->time_ms - oldest->time_ms;
            if (dt_ms >= IG_TOUCH_MIN_FLING_DT_MS) {
                float vx = ((oldest->x - latest->x) / (float)dt_ms) * 1000.0f;
                float vy = ((oldest->y - latest->y) / (float)dt_ms) * 1000.0f;
                if (axis_lock == 2u) vx = 0.0f;
                else if (axis_lock == 1u) vy = 0.0f;
                float spd = ig_touch_hypot(vx, vy);
                if (spd > IG_TOUCH_FLING_MAX_SPEED) {
                    float scale = IG_TOUCH_FLING_MAX_SPEED / spd;
                    vx *= scale;
                    vy *= scale;
                    spd = IG_TOUCH_FLING_MAX_SPEED;
                }
                if (!ctx->calm_motion && spd >= IG_TOUCH_FLING_MIN_SPEED) {
                    ctx->touch_mom_active = true;
                    ctx->touch_mom_win    = use_win;
                    ctx->touch_mom_x      = x;
                    ctx->touch_mom_y      = y;
                    ctx->touch_mom_vx     = vx;
                    ctx->touch_mom_vy     = vy;
                }
            }
        }
    }
    if (!ctx->touch_mom_active) {
        ctx->touch_scroll_node = IG_NODE_NULL;
    }
}

void ig_input_touch_cancel(ig_ctx_t *ctx, ig_win_t win, int32_t touch_id, uint64_t time_ms) {
    if (!ctx) return;
    if (g_ig_canvas_hooks_registered && ctx->canvas_touch_hook &&
        ctx->canvas_touch_hook(ctx, win, 3u, touch_id, 0.0f, 0.0f, time_ms)) return;
    if (ctx->touch_active && touch_id >= 0 && touch_id != ctx->touch_id) return;
    ctx->touch_active           = false;
    ctx->touch_is_scrolling     = false;
    ctx->touch_axis_lock        = 0u;
    ctx->touch_stopped_momentum = false;
    ctx->touch_sample_head      = 0u;
    ctx->touch_sample_count     = 0u;
    ctx->touch_scroll_node      = IG_NODE_NULL;
    ig_touch_cancel_momentum(ctx);
}

bool ig_touch_momentum_tick(ig_ctx_t *ctx, float dt_sec) {
    if (!ctx || !ctx->touch_mom_active) return false;
    if (ctx->calm_motion || !ig_win_resolve(ctx, ctx->touch_mom_win, NULL)) {
        ig_touch_cancel_momentum(ctx);
        return false;
    }
    if (!isfinite(dt_sec) || dt_sec < (1.0f / 240.0f)) dt_sec = 1.0f / 240.0f;
    if (dt_sec > 0.05f) dt_sec = 0.05f;

    float dx = ctx->touch_mom_vx * dt_sec;
    float dy = ctx->touch_mom_vy * dt_sec;
    uint64_t step_ms = ctx->last_wheel_ms + (uint64_t)(dt_sec * 1000.0f);
    bool moved = ig_wheel_dispatch_internal(ctx, ctx->touch_mom_win,
                                             ctx->touch_mom_x, ctx->touch_mom_y,
                                             dx, dy, 0, 0, IG_WHEEL_TOUCHPAD, false, step_ms, true);
    if (!moved) {
        ig_touch_cancel_momentum(ctx);
        return false;
    }

    float decay = expf(-dt_sec / IG_TOUCH_MOM_TAU_SEC);
    ctx->touch_mom_vx *= decay;
    ctx->touch_mom_vy *= decay;
    if (!isfinite(ctx->touch_mom_vx) || !isfinite(ctx->touch_mom_vy) ||
        ig_touch_hypot(ctx->touch_mom_vx, ctx->touch_mom_vy) < IG_TOUCH_MOM_MIN_SPEED) {
        ig_touch_cancel_momentum(ctx);
        return false;
    }
    return true;
}

static bool ig_node_is_kb_activatable_role(ig_a11y_role_t role, uint32_t key) {
    if (role == IG_A11Y_ROLE_LINK) return key == IG_KEY_ENTER;
    return role == IG_A11Y_ROLE_BUTTON || role == IG_A11Y_ROLE_TAB ||
           role == IG_A11Y_ROLE_SWITCH || role == IG_A11Y_ROLE_CHECKBOX ||
           role == IG_A11Y_ROLE_RADIO  || role == IG_A11Y_ROLE_COMBOBOX ||
           role == IG_A11Y_ROLE_MENUITEM;
}

static bool ig_node_can_scroll_y_any(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ig_node_is_display_hidden(ctx, idx)) return false;
    if ((ctx->nodes.layout_hot[idx].flags & IG_LH_SCROLL_Y) == 0u) return false;
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    return lo->rect.w > 1.0f && lo->rect.h > 1.0f && lo->content_h > lo->rect.h + 1.0f;
}

static void ig_find_largest_scroll_y_rec(const ig_ctx_t *ctx, uint32_t idx, uint32_t depth,
                                         ig_node_t *best_node, float *best_area) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx] || depth > 48u) return;
    if (ig_node_is_display_hidden(ctx, idx)) return;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return;
    if (ctx->nodes.style_hot[idx].opacity <= 0.001f) return;
    if (ig_node_can_scroll_y_any(ctx, idx)) {
        const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
        float area = lo->rect.w * lo->rect.h;
        if (area > *best_area) {
            *best_area = area;
            *best_node = ig_node_from_idx(ctx, idx);
        }
    }
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        ig_find_largest_scroll_y_rec(ctx, c, depth + 1u, best_node, best_area);
    }
}

static ig_node_t ig_find_kb_scroll_container(const ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return IG_NODE_NULL;
    ig_node_t scope_root = ig_focus_trap_current(ctx);
    if (ig_node_is_null(scope_root)) scope_root = ig_win_root(ctx, win);
    uint32_t ridx = 0u;
    if (!ig_node_resolve(ctx, scope_root, &ridx)) return IG_NODE_NULL;

    /* 1. Nearest scrollable ancestor of focused node or focus anchor inside scope_root */
    ig_node_t seeds[2] = { ctx->focus_node, ctx->focus_anchor_node };
    for (int s = 0; s < 2; s++) {
        ig_node_t cur = seeds[s];
        if (ig_node_is_null(cur) || !ig_node_is_alive(ctx, cur)) continue;
        if (!ig_node_is_ancestor_or_eq(ctx, scope_root, cur)) continue;
        while (!ig_node_is_null(cur)) {
            uint32_t idx = 0u;
            if (ig_node_resolve(ctx, cur, &idx) && ig_node_can_scroll_y_any(ctx, idx)) {
                return cur;
            }
            if (ig_node_eq(cur, scope_root)) break;
            cur = ig_node_parent(ctx, cur);
        }
    }

    /* 2. Primary (largest visible) vertical scroll container inside scope_root */
    ig_node_t best = IG_NODE_NULL;
    float best_area = 0.0f;
    ig_find_largest_scroll_y_rec(ctx, ridx, 0u, &best, &best_area);
    return best;
}

void ig_input_set_mods(ig_ctx_t *ctx, uint32_t mods) {
    if (ctx) ctx->input_mods = mods;
}

bool ig_input_key_consumed(const ig_ctx_t *ctx) {
    return ctx ? ctx->last_key_consumed : false;
}

void ig_ctx_set_tab_yield_at_boundary(ig_ctx_t *ctx, bool enable) {
    if (ctx) ctx->tab_yield_at_boundary = enable;
}

bool ig_ctx_tab_yield_at_boundary(const ig_ctx_t *ctx) {
    return ctx ? ctx->tab_yield_at_boundary : false;
}

void ig_ctx_set_host_owns_nav_shortcuts(ig_ctx_t *ctx, bool enable) {
    if (ctx) ctx->host_owns_nav_shortcuts = enable;
}

bool ig_ctx_host_owns_nav_shortcuts(const ig_ctx_t *ctx) {
    return ctx ? ctx->host_owns_nav_shortcuts : false;
}

void ig_ctx_set_shortcut_flags(ig_ctx_t *ctx, uint32_t flags) {
    if (ctx) ctx->shortcut_flags = flags;
}

uint32_t ig_ctx_shortcut_flags(const ig_ctx_t *ctx) {
    return ctx ? ctx->shortcut_flags : 0u;
}

bool ig_input_context_menu(ig_ctx_t *ctx, ig_win_t win, float x, float y, uint32_t mods, uint64_t time_ms) {
    if (!ctx) return false;
    ctx->input_mods = mods;
    /* Close any stale open context menu BEFORE hit-testing so it never blocks new menus
     * or suppresses the native browser menu on empty canvas. */
    if (ctx->cmenu_close_win) ctx->cmenu_close_win(ctx, win);
    ig_vec2_t local = { 0.0f, 0.0f };
    ig_node_t target = ig_hit_test(ctx, win, x, y, &local);
    ig_node_t dispatch_target = !ig_node_is_null(target) ? target : ig_win_root(ctx, win);
    if (ig_node_is_null(dispatch_target)) return false;

    ig_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win     = win;
    ev.type    = IG_EV_CONTEXT_MENU;
    ev.target  = dispatch_target;
    ev.x       = x;
    ev.y       = y;
    ev.local_x = local.x;
    ev.local_y = local.y;
    ev.button  = IG_MOUSE_RIGHT;
    ev.mods    = mods;
    ev.time_ms = time_ms;
    ig_event_dispatch(ctx, &ev);

    if (ev.prevent_default || ev.stop_propagation ||
        (ctx->cmenu_is_open_win && ctx->cmenu_is_open_win(ctx, win))) {
        return true;
    }
    return ctx->cmenu_default_for_node ? ctx->cmenu_default_for_node(ctx, win, x, y, target) : false;
}

static void ig_ev_utf8_encode_cp(uint32_t cp, char *out) {
    if (cp == 0u || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) { out[0] = '\0'; return; }
    uint32_t n = (cp < 0x80u) ? 1u : (cp < 0x800u ? 2u : (cp < 0x10000u ? 3u : 4u));
    if (n == 1u) {
        out[0] = (char)cp;
    } else {
        for (uint32_t i = n - 1u; i > 0u; i--) {
            out[i] = (char)(0x80u | (cp & 0x3Fu));
            cp >>= 6;
        }
        out[0] = (char)((0xFFu << (8u - n)) | cp);
    }
    out[n] = '\0';
}

static uint32_t ig_ev_utf8_decode_first(const char *s, size_t *out_bytes) {
    unsigned char b0 = (unsigned char)s[0];
    if (b0 < 0x80u) { *out_bytes = 1u; return (uint32_t)b0; }
    uint32_t n = ((b0 & 0xE0u) == 0xC0u) ? 2u : (((b0 & 0xF0u) == 0xE0u) ? 3u : (((b0 & 0xF8u) == 0xF0u) ? 4u : 0u));
    if (n == 0u) { *out_bytes = 0u; return 0u; }
    uint32_t cp = (uint32_t)(b0 & (0x7Fu >> n));
    for (uint32_t i = 1u; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c & 0xC0u) != 0x80u) { *out_bytes = 0u; return 0u; }
        cp = (cp << 6) | (uint32_t)(c & 0x3Fu);
    }
    *out_bytes = n;
    return cp;
}

void ig_input_key_ex(ig_ctx_t *ctx, ig_win_t win, uint32_t key, uint32_t mods,
                     bool pressed, const char *utf8_text, uint64_t time_ms) {
    if (!ctx) return;
    ctx->input_mods          = mods;
    ctx->last_key_consumed   = false;
    ctx->key_entered_kb_mode = false;

    /* Normalize single printable UTF-8 text into IG_KEY_CHAR when key is IG_KEY_NONE */
    if (key == IG_KEY_NONE && utf8_text && utf8_text[0]) {
        size_t n = 0u;
        uint32_t cp = ig_ev_utf8_decode_first(utf8_text, &n);
        if (n > 0u && utf8_text[n] == '\0' && cp >= 0x20u && cp != 0x7Fu) {
            if (cp == ' ')                   key = IG_KEY_SPACE;
            else if (cp == '+' || cp == '=') key = IG_KEY_PLUS;
            else if (cp == '-')              key = IG_KEY_MINUS;
            else if (cp == '0')              key = IG_KEY_0;
            else                             key = IG_KEY_CHAR + cp;
        }
    }

    bool focus_is_space_activatable = false;
    if (ig_node_is_alive(ctx, ctx->focus_node)) {
        uint32_t fidx = 0u;
        if (ig_node_resolve(ctx, ctx->focus_node, &fidx)) {
            focus_is_space_activatable = ig_node_is_kb_activatable_role(ig_node_a11y_role(ctx, fidx), IG_KEY_SPACE);
        }
    }

    if (pressed && (key == IG_KEY_TAB || key == IG_KEY_UP || key == IG_KEY_DOWN ||
                    ((key == IG_KEY_LEFT || key == IG_KEY_RIGHT) && (mods & IG_MOD_ALT) == 0u) ||
                    key == IG_KEY_ESCAPE ||
                    (key == IG_KEY_ENTER && !ig_focus_is_text_input(ctx)) ||
                    (key == IG_KEY_SPACE && focus_is_space_activatable && !ig_focus_is_text_input(ctx)))) {
        bool was_kb = ctx->keyboard_mode;
        ig_focus_enter_keyboard_mode(ctx);
        ctx->key_entered_kb_mode = !was_kb;
    }

    ig_node_t target = ig_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : ig_win_root(ctx, win);
    if (ig_node_is_null(target)) {
        ctx->key_entered_kb_mode = false;
        return;
    }

    ig_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win     = win;
    ev.type    = pressed ? IG_EV_KEY_DOWN : IG_EV_KEY_UP;
    ev.target  = target;
    ev.key     = key;
    ev.mods    = mods;
    ev.time_ms = time_ms;
    if (utf8_text && utf8_text[0] && (unsigned char)utf8_text[0] >= 0x20u && (unsigned char)utf8_text[0] != 0x7Fu) {
        size_t tlen = strlen(utf8_text);
        if (tlen >= sizeof(ev.text)) tlen = sizeof(ev.text) - 1u;
        memcpy(ev.text, utf8_text, tlen);
        ev.text[tlen] = '\0';
    } else {
        uint32_t cp = ig_key_to_char(key);
        if (cp >= 0x20u && cp != 0x7Fu) {
            if (cp >= 'a' && cp <= 'z' && (mods & IG_MOD_SHIFT) != 0u &&
                (mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u) {
                cp = cp - 'a' + 'A';
            }
            ig_ev_utf8_encode_cp(cp, ev.text);
        }
    }
    bool prevented = ig_event_dispatch(ctx, &ev);
    if (pressed && !prevented && !ev.stop_propagation && key == IG_KEY_ESCAPE) {
        if (ig_escape_try_unwind(ctx, win)) {
            prevented = true;
            ev.stop_propagation = true;
        }
    }
    if (prevented || ev.stop_propagation) {
        ctx->last_key_consumed = true;
    }

    if (pressed && !prevented) {
        if ((mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u &&
            (mods & IG_MOD_ALT) == 0u &&
            (ig_ctx_has_text_selection(ctx) || ig_node_is_alive(ctx, ctx->active_text_sel_node))) {
            uint32_t ch = (key >= IG_KEY_CHAR) ? (key - IG_KEY_CHAR) : 0u;
            if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
            if (ch == 'c') {
                ig_str_buf_t sb;
                ig_str_buf_init(&sb, ctx->alloc);
                if (ig_ctx_get_selected_text(ctx, &sb) && sb.len > 0u) {
                    ig_clipboard_set(ctx, sb.data, sb.len);
                    ctx->last_key_consumed = true;
                }
                ig_str_buf_free(&sb);
                ctx->key_entered_kb_mode = false;
                return;
            } else if (ch == 'a' && !ig_focus_is_text_input(ctx)) {
                uint32_t sidx = 0u;
                if (ig_node_resolve(ctx, ctx->active_text_sel_node, &sidx)) {
                    const ig_node_content_t *cn = ig_node_content_ro(ctx, sidx);
                    if (cn) {
                        uint32_t full_len = cn->text_len;
                        ig_node_t target_sel = ctx->active_text_sel_node;
                        ev_clear_active_text_sel(ctx);
                        ig_node_set_text_selection(ctx, target_sel, 0u, full_len);
                    }
                }
                ctx->last_key_consumed = true;
                ctx->key_entered_kb_mode = false;
                return;
            }
        }
        if (!ctx->host_owns_nav_shortcuts &&
            (mods & IG_MOD_ALT) != 0u && (mods & (IG_MOD_CTRL | IG_MOD_SHIFT | IG_MOD_SUPER)) == 0u &&
            (key == IG_KEY_LEFT || key == IG_KEY_RIGHT)) {
            ig_input_nav(ctx, win, key == IG_KEY_RIGHT, time_ms);
            ctx->last_key_consumed = true;
            ctx->key_entered_kb_mode = false;
            return;
        }
        if (key == IG_KEY_F10 && (mods & IG_MOD_SHIFT) != 0u &&
            (mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u &&
            ig_node_is_alive(ctx, ctx->focus_node)) {
            ig_rect_t fr = ig_node_rect(ctx, ctx->focus_node);
            ig_ev_t cev;
            memset(&cev, 0, sizeof(cev));
            cev.win     = win;
            cev.type    = IG_EV_CONTEXT_MENU;
            cev.target  = ctx->focus_node;
            cev.x       = fr.x + fr.w * 0.5f;
            cev.y       = fr.y + fr.h;
            cev.button  = 0u; /* keyboard-triggered context menu */
            cev.mods    = mods;
            cev.time_ms = time_ms;
            ig_event_dispatch(ctx, &cev);
            if (cev.prevent_default || cev.stop_propagation ||
                (ctx->cmenu_is_open_win && ctx->cmenu_is_open_win(ctx, win))) {
                ctx->last_key_consumed = true;
            }
        } else if (key == IG_KEY_TAB && (mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u) {
            bool tab_consumed = false;
            (void)ig_focus_step_ex(ctx, win, (mods & IG_MOD_SHIFT) ? -1 : +1,
                                   ctx->tab_yield_at_boundary, &tab_consumed);
            ctx->last_key_consumed = tab_consumed;
        } else {
            bool activated = false;
            if ((key == IG_KEY_ENTER || key == IG_KEY_SPACE) &&
                (mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER | IG_MOD_SHIFT)) == 0u &&
                ig_node_is_alive(ctx, ctx->focus_node)) {
                /* Standard WCAG 2.1.1 / WAI-ARIA keyboard activation:
                 * Enter activates controls & links; Space activates controls (never links -> scrolls page). */
                uint32_t fidx = 0u;
                if (ig_node_resolve(ctx, ctx->focus_node, &fidx) &&
                    ig_node_is_kb_activatable_role(ig_node_a11y_role(ctx, fidx), key)) {
                    ig_node_t act_node = ctx->focus_node;
                    const char *href_url = NULL;
                    ig_node_t href_node = ig_find_href_node(ctx, act_node, &href_url);
                    bool had_click_l = (!ig_node_is_null(href_node))
                                     ? ig_node_has_click_listener_in_chain(ctx, act_node, href_node)
                                     : false;

                    ig_ev_t clk;
                    memset(&clk, 0, sizeof(clk));
                    clk.win         = win;
                    clk.type        = IG_EV_CLICK;
                    clk.target      = act_node;
                    clk.button      = IG_MOUSE_LEFT;
                    clk.click_count = 1u;
                    clk.time_ms     = time_ms;
                    ig_event_dispatch(ctx, &clk);

                    if (!clk.prevent_default && !had_click_l && !ig_node_is_null(href_node) &&
                        ig_node_is_alive(ctx, href_node)) {
                        const char *live_href = ig_a11y_get_href(ctx, href_node);
                        if (live_href && live_href[0]) {
                            if ((live_href[0] == '#' || live_href[0] == '/') && ctx->router_go) {
                                ctx->router_go(ctx, live_href);
                            } else {
                                (void)ig_open_url(ctx, live_href);
                            }
                        }
                    }
                    activated = true;
                    ctx->last_key_consumed = true;
                }
            }
            if (!activated && !ig_focus_is_text_input(ctx) &&
                (mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u) {
                bool is_page_key = ((key == IG_KEY_PAGE_DOWN || key == IG_KEY_PAGE_UP ||
                                     key == IG_KEY_HOME || key == IG_KEY_END) &&
                                    (mods & IG_MOD_SHIFT) == 0u) ||
                                   (key == IG_KEY_SPACE);
                if (is_page_key) {
                    ig_node_t sc = ig_find_kb_scroll_container(ctx, win);
                    uint32_t sidx = 0u;
                    if (!ig_node_is_null(sc) && ig_node_resolve(ctx, sc, &sidx)) {
                        const ig_layout_out_t *lo = &ctx->nodes.layout_out[sidx];
                        float vp_h  = lo->rect.h;
                        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
                        float cur_y = lo->scroll_anim_active ? lo->scroll_target_y : lo->scroll_y;
                        float step  = fmaxf(64.0f, vp_h * 0.85f);
                        float dy    = 0.0f;
                        if (key == IG_KEY_PAGE_DOWN || (key == IG_KEY_SPACE && (mods & IG_MOD_SHIFT) == 0u)) {
                            dy = step;
                        } else if (key == IG_KEY_PAGE_UP || (key == IG_KEY_SPACE && (mods & IG_MOD_SHIFT) != 0u)) {
                            dy = -step;
                        } else if (key == IG_KEY_HOME) {
                            dy = -cur_y;
                        } else if (key == IG_KEY_END) {
                            dy = max_y - cur_y;
                        }
                        if (fabsf(dy) > 0.5f) {
                            (void)ig_scroll_by_smooth(ctx, sc, 0.0f, dy);
                        }
                        ctx->last_key_consumed = true;
                    }
                }
            }
        }
    }
    ctx->key_entered_kb_mode = false;
}

void ig_input_key(ig_ctx_t *ctx, ig_win_t win, uint32_t key, uint32_t mods,
                   bool pressed, uint64_t time_ms) {
    ig_input_key_ex(ctx, win, key, mods, pressed, NULL, time_ms);
}

static size_t ig_utf8_snap_len(const char *s, size_t max_len) {
    if (!s || max_len == 0u) return 0u;
    size_t n = max_len;
    while (n > 0u && (((uint8_t)s[n] & 0xC0u) == 0x80u)) n--;
    return n > 0u ? n : max_len;
}

void ig_input_text(ig_ctx_t *ctx, ig_win_t win, const char *utf8_text, uint64_t time_ms) {
    if (!ctx || !utf8_text || !*utf8_text) return;
    ig_node_t target = ig_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : ig_win_root(ctx, win);
    if (ig_node_is_null(target)) return;

    size_t total = strlen(utf8_text);
    size_t off = 0u;
    while (off < total && ig_node_is_alive(ctx, target)) {
        size_t rem = total - off;
        size_t chunk = (rem < sizeof(((ig_ev_t *)0)->text))
                     ? rem
                     : ig_utf8_snap_len(utf8_text + off, sizeof(((ig_ev_t *)0)->text) - 1u);
        ig_ev_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.win     = win;
        ev.type    = IG_EV_TEXT_INPUT;
        ev.target  = target;
        ev.time_ms = time_ms;
        memcpy(ev.text, utf8_text + off, chunk);
        ev.text[chunk] = '\0';
        ig_event_dispatch(ctx, &ev);
        off += chunk;
    }
}

void ig_input_ime_preedit(ig_ctx_t *ctx, ig_win_t win, const char *utf8_preedit,
                           uint32_t cursor_byte, uint64_t time_ms) {
    if (!ctx) return;
    ig_node_t target = ig_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : ig_win_root(ctx, win);
    if (ig_node_is_null(target)) return;

    ig_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win     = win;
    ev.type    = IG_EV_IME_PREEDIT;
    ev.target  = target;
    ev.time_ms = time_ms;
    size_t len = 0u;
    if (utf8_preedit && utf8_preedit[0]) {
        len = strlen(utf8_preedit);
        if (len >= sizeof(ev.ime_preedit)) {
            len = ig_utf8_snap_len(utf8_preedit, sizeof(ev.ime_preedit) - 1u);
        }
        memcpy(ev.ime_preedit, utf8_preedit, len);
        ev.ime_preedit[len] = '\0';
    }
    if (cursor_byte > (uint32_t)len) cursor_byte = (uint32_t)len;
    while (cursor_byte > 0u && (((uint8_t)ev.ime_preedit[cursor_byte] & 0xC0u) == 0x80u)) {
        cursor_byte--;
    }
    ev.ime_cursor = cursor_byte;
    ig_event_dispatch(ctx, &ev);
}

void ig_input_ime_delete_surrounding(ig_ctx_t *ctx, ig_win_t win,
                                     uint32_t before_bytes, uint32_t after_bytes,
                                     uint64_t time_ms) {
    if (!ctx || (before_bytes == 0u && after_bytes == 0u)) return;
    ig_node_t target = ig_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : ig_win_root(ctx, win);
    if (ig_node_is_null(target)) return;

    ig_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win            = win;
    ev.type           = IG_EV_IME_DELETE_SURROUNDING;
    ev.target         = target;
    ev.time_ms        = time_ms;
    ev.ime_del_before = before_bytes;
    ev.ime_del_after  = after_bytes;
    ig_event_dispatch(ctx, &ev);
}

void ig_input_nav(ig_ctx_t *ctx, ig_win_t win, bool forward, uint64_t time_ms) {
    if (!ctx) return;
    ig_node_t target = ig_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : ig_win_root(ctx, win);
    if (ig_node_is_null(target)) return;

    ig_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win     = win;
    ev.type    = forward ? IG_EV_NAV_FORWARD : IG_EV_NAV_BACK;
    ev.target  = target;
    ev.time_ms = time_ms;
    ig_event_dispatch(ctx, &ev);
}

void ig_clipboard_set(ig_ctx_t *ctx, const char *utf8, size_t len) {
    if (!ctx || !utf8) return;
    ig_str_buf_set(&ctx->clipboard_buf, utf8, len);
    if (ctx->has_backend && ctx->backend.clipboard_set) {
        (void)ctx->backend.clipboard_set(ctx->backend.ud, utf8, len);
    }
}

bool ig_clipboard_get(ig_ctx_t *ctx, ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    if (ctx->has_backend && ctx->backend.clipboard_get) {
        if (ctx->backend.clipboard_get(ctx->backend.ud, out) && out->len > 0u) {
            return true;
        }
    }
    if (ctx->clipboard_buf.len > 0u) {
        return ig_str_buf_set(out, ctx->clipboard_buf.data, ctx->clipboard_buf.len);
    }
    return false;
}

/* ==================== Pointer Capture, Hover & Drag API ==================== */

void ig_pointer_capture(ig_ctx_t *ctx, ig_node_t node) {
    if (ctx && ig_node_is_alive(ctx, node)) ctx->pointer_capture = node;
}

void ig_pointer_release(ig_ctx_t *ctx) {
    if (ctx) ctx->pointer_capture = IG_NODE_NULL;
}

ig_node_t ig_pointer_captured_node(const ig_ctx_t *ctx) {
    return ctx ? ctx->pointer_capture : IG_NODE_NULL;
}

ig_node_t ig_hovered_node(const ig_ctx_t *ctx) {
    if (!ctx || ctx->hover_chain_len == 0u) return IG_NODE_NULL;
    return ctx->hover_chain[ctx->hover_chain_len - 1u];
}

ig_node_t ig_pressed_node(const ig_ctx_t *ctx) {
    return ctx ? ctx->press_target : IG_NODE_NULL;
}

ig_cursor_t ig_node_effective_cursor(const ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx) return IG_CURSOR_DEFAULT;
    bool first = true;
    ig_node_t cur = node;
    while (!ig_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (!ig_node_resolve(ctx, cur, &idx)) break;
        ig_cursor_t c = (ig_cursor_t)ctx->nodes.style_hot[idx].cursor;
        if (c != IG_CURSOR_INHERIT) return c;
        if (first && ig_node_is_text_selectable(ctx, idx)) {
            return IG_CURSOR_TEXT;
        }
        first = false;
        cur = ig_node_parent(ctx, cur);
    }
    return IG_CURSOR_DEFAULT;
}

ig_cursor_t ig_effective_cursor(const ig_ctx_t *ctx) {
    if (!ctx) return IG_CURSOR_DEFAULT;
    if (ctx->drag_active) return IG_CURSOR_GRABBING;
    if (!ig_node_is_null(ctx->sb_drag_node) && ig_node_is_alive(ctx, ctx->sb_drag_node)) {
        return IG_CURSOR_GRABBING;
    }
    ig_node_t hov = ig_hovered_node(ctx);
    if (ctx->inspector_intercept_fn && ctx->inspector_intercept_fn(ctx, hov)) {
        return IG_CURSOR_CROSSHAIR;
    }
    if (ctx->pointer_intercept_fn) {
        ig_cursor_t ov_cur = IG_CURSOR_CROSSHAIR;
        if (ctx->pointer_intercept_fn(ctx, hov, &ov_cur, ctx->pointer_intercept_ud)) {
            return ov_cur;
        }
    }
    if (!ig_node_is_null(ctx->sb_hover_node) && ig_node_is_alive(ctx, ctx->sb_hover_node)) {
        return IG_CURSOR_POINTER;
    }
    if (!ig_node_is_null(ctx->pointer_capture) && ig_node_is_alive(ctx, ctx->pointer_capture)) {
        return ig_node_effective_cursor(ctx, ctx->pointer_capture);
    }
    if (ctx->has_hover_pos && !ctx->text_sel_dragging && !ig_node_is_null(hov)) {
        uint32_t hidx = 0u;
        if (ig_node_resolve(ctx, hov, &hidx) &&
            ctx->nodes.kind[hidx] == IG_NODE_TEXT) {
            const ig_node_content_t *hcn = ig_node_content_ro(ctx, hidx);
            if (hcn && hcn->span_count > 0u &&
                ig_text_hit_span_link(ctx, hidx, ctx->hover_x, ctx->hover_y) != 0u) {
                return IG_CURSOR_POINTER;
            }
        }
    }
    return ig_node_effective_cursor(ctx, hov);
}

void ig_ctx_set_pointer_intercept(ig_ctx_t *ctx, ig_pointer_intercept_fn fn, void *ud) {
    if (!ctx) return;
    ctx->pointer_intercept_fn = fn;
    ctx->pointer_intercept_ud = ud;
}

void ig_node_set_draggable(ig_ctx_t *ctx, ig_node_t node, bool draggable,
                            uint64_t drag_type, void *payload) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.draggable[idx] = draggable ? 1u : 0u;
    if (draggable || drag_type != 0u || payload != NULL) {
        ig_node_meta_t *m = ig_node_meta_ensure(ctx, idx);
        if (m) {
            m->drag_type    = drag_type;
            m->drag_payload = payload;
        }
    }
}

bool ig_is_dragging(const ig_ctx_t *ctx) {
    return ctx ? ctx->drag_active : false;
}

/* ==================== Focus Manager & Modal Focus Traps ==================== */

void ig_focus_enter_keyboard_mode(ig_ctx_t *ctx) {
    if (!ctx) return;
    bool was_kb = ctx->keyboard_mode;
    ctx->keyboard_mode = true;
    if (!was_kb && ig_node_is_alive(ctx, ctx->focus_node)) {
        (void)ig_node_scroll_into_view(ctx, ctx->focus_node, NULL);
        ig_node_mark_dirty(ctx, ctx->focus_node, IG_DIRTY_PAINT);
    }
}

bool ig_node_is_effectively_visible(const ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || ig_node_is_null(node)) return false;
    ig_node_t cur = node;
    while (!ig_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (!ig_node_resolve(ctx, cur, &idx)) return false;
        if (ig_node_is_display_hidden(ctx, idx)) return false;
        if ((ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) != 0u) return false;
        if (ctx->nodes.style_hot[idx].opacity <= 0.001f &&
            !(ctx->nodes.style_hot[idx].flags & IG_SH_HOVER_REVEAL)) return false;
        cur = ig_node_parent(ctx, cur);
    }
    return true;
}

void ig_focus_set(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx) return;
    if (ig_node_eq(ctx->focus_node, node)) {
        if (!ig_node_is_null(node) && ig_node_is_alive(ctx, node)) {
            ctx->focus_anchor_node = node;
            if (ctx->keyboard_mode) {
                (void)ig_node_scroll_into_view(ctx, node, NULL);
                ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
            }
        }
        return;
    }

    ig_node_t prev = ctx->focus_node;
    ig_node_t next = ig_node_is_alive(ctx, node) ? node : IG_NODE_NULL;
    /* Update focus_node BEFORE dispatching BLUR so blur listeners see ig_focus_get() != prev! */
    ctx->focus_node     = next;
    ctx->ime_caret_node = IG_NODE_NULL;
    if (!ig_node_is_null(next)) {
        ctx->focus_anchor_node = next;
    }

    if (ig_node_is_alive(ctx, prev)) {
        ig_a11y_set_states(ctx, prev, IG_A11Y_STATE_FOCUSED, false);
        ig_node_mark_dirty(ctx, prev, IG_DIRTY_PAINT);
        ig_ev_t bl;
        memset(&bl, 0, sizeof(bl));
        bl.type   = IG_EV_BLUR;
        bl.target = prev;
        ig_event_dispatch(ctx, &bl);
    }

    if (ig_node_eq(ctx->focus_node, next) && !ig_node_is_null(next) && ig_node_is_alive(ctx, next)) {
        uint32_t idx = 0u;
        ig_node_resolve(ctx, next, &idx);
        ig_a11y_set_states(ctx, next, IG_A11Y_STATE_FOCUSED, true);
        ig_a11y_push_change(ctx, IG_A11Y_CHG_FOCUS, next,
                             ig_node_parent(ctx, next),
                             ig_node_a11y_role(ctx, idx), ig_node_a11y_states(ctx, idx));
        if (ctx->keyboard_mode) {
            (void)ig_node_scroll_into_view(ctx, next, NULL);
        }
        ig_node_mark_dirty(ctx, next, IG_DIRTY_PAINT);

        ig_ev_t fc;
        memset(&fc, 0, sizeof(fc));
        fc.type   = IG_EV_FOCUS;
        fc.target = next;
        ig_event_dispatch(ctx, &fc);
    }
}

void ig_focus_clear(ig_ctx_t *ctx) {
    ig_focus_set(ctx, IG_NODE_NULL);
}

ig_node_t ig_focus_get(const ig_ctx_t *ctx) {
    return (ctx && ig_node_is_alive(ctx, ctx->focus_node)) ? ctx->focus_node : IG_NODE_NULL;
}

bool ig_focus_is_keyboard_mode(const ig_ctx_t *ctx) {
    return ctx ? ctx->keyboard_mode : false;
}

bool ig_focus_is_text_input(const ig_ctx_t *ctx) {
    if (!ctx) return false;
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, ctx->focus_node, &idx)) return false;
    return ig_node_a11y_role(ctx, idx) == IG_A11Y_ROLE_TEXTBOX;
}

static bool ig_ime_transform_rect_to_win(const ig_ctx_t *ctx, uint32_t target_idx,
                                         ig_rect_t r, ig_rect_t *out_rect) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t chain[64];
    uint32_t nc = 0u;
    float sdx = 0.0f, sdy = 0.0f;
    bool has_xform = false;
    for (uint32_t cur = target_idx; cur != IG_INVALID_IDX && cur < n->count && n->alive[cur] && nc < 64u;
         cur = n->parent[cur]) {
        if (ig_node_is_display_hidden(ctx, cur)) return false;
        chain[nc++] = cur;
        if (n->layout_hot[cur].pos == (uint8_t)IG_POS_STICKY) {
            float dx = 0.0f, dy = 0.0f;
            ig_node_sticky_offset(ctx, cur, &dx, &dy);
            sdx += dx; sdy += dy;
        }
        const ig_style_ext_t *sx = ig_node_style_ext_ro(ctx, cur);
        if (sx && sx->has_transform) has_xform = true;
    }
    if (nc == 0u) return false;
    r.x += sdx; r.y += sdy;
    if (!has_xform) { *out_rect = r; return true; }

    ig_vec2_t p0 = { r.x, r.y }, p1 = { r.x + r.w, r.y + r.h };
    for (uint32_t k = 0u; k < nc; k++) {
        uint32_t idx = chain[k];
        const ig_style_ext_t *sx = ig_node_style_ext_ro(ctx, idx);
        if (sx && sx->has_transform) {
            ig_rect_t ar = n->layout_out[idx].rect;
            p0 = ig_affine_apply_rect(sx->transform, ar, p0);
            p1 = ig_affine_apply_rect(sx->transform, ar, p1);
        }
    }
    out_rect->x = fminf(p0.x, p1.x);
    out_rect->y = fminf(p0.y, p1.y);
    out_rect->w = fmaxf(1.0f, fabsf(p1.x - p0.x));
    out_rect->h = fmaxf(1.0f, fabsf(p1.y - p0.y));
    return true;
}

bool ig_win_focused_ime_rect(const ig_ctx_t *ctx, ig_win_t win, ig_rect_t *out_rect) {
    uint32_t widx = 0u, fidx = 0u;
    if (!ctx || !out_rect || !ig_win_resolve(ctx, win, &widx) || !ig_node_resolve(ctx, ctx->focus_node, &fidx)) {
        return false;
    }
    if (ctx->nodes.window_idx[fidx] != (uint16_t)widx ||
        ig_node_a11y_role(ctx, fidx) != IG_A11Y_ROLE_TEXTBOX ||
        (ig_node_a11y_states(ctx, fidx) & IG_A11Y_STATE_DISABLED) != 0u) {
        return false;
    }

    uint32_t target_idx = fidx, cidx = 0u;
    ig_rect_t base = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (ig_node_resolve(ctx, ctx->ime_caret_node, &cidx) &&
        ctx->nodes.window_idx[cidx] == (uint16_t)widx &&
        !ig_node_is_display_hidden(ctx, cidx) &&
        ig_node_is_ancestor_or_eq(ctx, ctx->focus_node, ctx->ime_caret_node)) {
        target_idx = cidx;
        base = ctx->nodes.layout_out[cidx].rect;
        if ((ctx->nodes.dirty[cidx] & IG_DIRTY_LAYOUT) != 0u || base.h <= 1.0f) {
            uint32_t pidx = ctx->nodes.parent[cidx];
            const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, cidx);
            const ig_layout_hot_t *cli = &ctx->nodes.layout_hot[cidx];
            if (pidx != IG_INVALID_IDX && clx && ig_len_unit(clx->inset_x) == IG_LEN_PX && ig_len_unit(clx->inset_y) == IG_LEN_PX) {
                const ig_layout_out_t *plo = &ctx->nodes.layout_out[pidx];
                base = (ig_rect_t){
                    plo->rect.x - plo->scroll_x + ig_len_val(clx->inset_x),
                    plo->rect.y - plo->scroll_y + ig_len_val(clx->inset_y),
                    (cli->width_u == (uint8_t)IG_LEN_PX && cli->width_val > 0.5f) ? cli->width_val : 2.0f,
                    (cli->height_u == (uint8_t)IG_LEN_PX && cli->height_val > 1.0f) ? cli->height_val : fmaxf(14.0f, base.h),
                };
            }
        }
        if (base.h <= 1.0f) return false;
    } else {
        if (!ig_doc_is_null(ig_node_get_doc(ctx, ctx->focus_node))) return false;
        const ig_rect_t r = ctx->nodes.layout_out[fidx].rect;
        if (r.w <= 0.5f || r.h <= 0.5f) return false;
        base = (ig_rect_t){ r.x + 8.0f, r.y + 4.0f, 2.0f, fmaxf(14.0f, r.h - 8.0f) };
    }

    ig_rect_t tr;
    if (!ig_ime_transform_rect_to_win(ctx, target_idx, base, &tr)) return false;
    float ww = 0.0f, wh = 0.0f;
    ig_win_size(ctx, win, &ww, &wh);
    if (ww > 1.0f) { tr.x = fminf(fmaxf(tr.x, 0.0f), ww - 1.0f); tr.w = fmaxf(1.0f, fminf(tr.w, ww - tr.x)); }
    if (wh > 1.0f) { tr.y = fminf(fmaxf(tr.y, 0.0f), wh - 1.0f); tr.h = fmaxf(1.0f, fminf(tr.h, wh - tr.y)); }
    *out_rect = tr;
    return true;
}

bool ig_win_focused_ime_is_multiline(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u, fidx = 0u;
    if (!ctx || !ig_win_resolve(ctx, win, &widx) || !ig_node_resolve(ctx, ctx->focus_node, &fidx)) {
        return false;
    }
    if (ctx->nodes.window_idx[fidx] != (uint16_t)widx) return false;
    if (ig_node_a11y_role(ctx, fidx) != IG_A11Y_ROLE_TEXTBOX) return false;
    return (ctx->nodes.layout_hot[fidx].flags & IG_LH_SCROLL_Y) != 0u;
}

bool ig_focus_caret_rect(const ig_ctx_t *ctx, ig_rect_t *out_rect) {
    uint32_t idx = 0u;
    if (!ctx || !out_rect || !ig_focus_is_text_input(ctx)) return false;
    if (ig_node_resolve(ctx, ctx->ime_caret_node, &idx) &&
        !ig_node_is_display_hidden(ctx, idx) &&
        ctx->nodes.layout_out[idx].rect.h > 1.0f) {
        *out_rect = ctx->nodes.layout_out[idx].rect;
        return true;
    }
    if (!ig_node_resolve(ctx, ctx->focus_node, &idx)) return false;
    const ig_rect_t r = ctx->nodes.layout_out[idx].rect;
    if (r.w <= 0.5f || r.h <= 0.5f) return false;
    *out_rect = (ig_rect_t){ r.x + 8.0f, r.y + 4.0f, 2.0f, fmaxf(14.0f, r.h - 8.0f) };
    return true;
}

static void ig_collect_focusables_rec(const ig_ctx_t *ctx, uint32_t idx,
                                       bool respect_roving, bool require_bounds,
                                       ig_node_t **list, uint32_t *count, uint32_t *cap) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    uint32_t st = ig_node_a11y_states(ctx, idx);
    if (st & IG_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.001f &&
        !(n->style_hot[idx].flags & IG_SH_HOVER_REVEAL)) return;

    bool deg_bounds = false;
    if (require_bounds && !(n->dirty[idx] & IG_DIRTY_LAYOUT)) {
        const ig_layout_out_t *lo = &n->layout_out[idx];
        if (lo->rect.w <= 0.5f || lo->rect.h <= 0.5f) {
            deg_bounds = true;
            if ((n->layout_hot[idx].flags & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)) != 0u) {
                return;
            }
        }
    }

    if (!deg_bounds &&
        (st & IG_A11Y_STATE_FOCUSABLE) &&
        !(st & IG_A11Y_STATE_DISABLED) &&
        (!respect_roving || !(st & IG_A11Y_STATE_ROVING_SKIP))) {
        if (*count >= *cap) {
            uint32_t ncap = *cap ? (*cap * 2u) : 32u;
            ig_node_t *nl = (ig_node_t *)ig_mem_realloc(&ctx->alloc, *list,
                                                           (size_t)ncap * sizeof(ig_node_t));
            if (!nl) return;
            *list = nl;
            *cap  = ncap;
        }
        (*list)[(*count)++] = ig_node_from_idx(ctx, idx);
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_collect_focusables_rec(ctx, c, respect_roving, require_bounds, list, count, cap);
    }
}

void ig_event_collect_focusables(const ig_ctx_t *ctx, uint32_t root_idx, bool respect_roving,
                                  ig_node_t **list, uint32_t *count, uint32_t *cap) {
    if (!ctx || root_idx >= ctx->nodes.count || !ctx->nodes.alive[root_idx]) return;
    const ig_layout_out_t *rlo = &ctx->nodes.layout_out[root_idx];
    bool require_bounds = (rlo->rect.w > 0.5f && rlo->rect.h > 0.5f);
    ig_collect_focusables_rec(ctx, root_idx, respect_roving, require_bounds, list, count, cap);
}

static bool ig_node_is_in_viewport(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    if (lo->rect.w <= 0.5f || lo->rect.h <= 0.5f) return false;
    if (lo->clip_rect.w <= 0.5f || lo->clip_rect.h <= 0.5f) return false;
    float ix0 = lo->rect.x > lo->clip_rect.x ? lo->rect.x : lo->clip_rect.x;
    float iy0 = lo->rect.y > lo->clip_rect.y ? lo->rect.y : lo->clip_rect.y;
    float ix1 = (lo->rect.x + lo->rect.w) < (lo->clip_rect.x + lo->clip_rect.w)
              ? (lo->rect.x + lo->rect.w) : (lo->clip_rect.x + lo->clip_rect.w);
    float iy1 = (lo->rect.y + lo->rect.h) < (lo->clip_rect.y + lo->clip_rect.h)
              ? (lo->rect.y + lo->rect.h) : (lo->clip_rect.y + lo->clip_rect.h);
    return (ix1 - ix0) > 1.0f && (iy1 - iy0) > 1.0f;
}

typedef struct {
    ig_node_t        anchor;
    bool              seen_anchor;
    bool              in_anchor_subtree;
    int               first_inside;
    int               last_inside;
    int               first_after;
    int               last_before;
    const ig_node_t *list;
    uint32_t          list_count;
    uint32_t          list_cursor;
} ig_anchor_walk_t;

static void ig_anchor_walk_rec(const ig_ctx_t *ctx, uint32_t idx, ig_anchor_walk_t *w) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    uint32_t st = ig_node_a11y_states(ctx, idx);
    if (st & IG_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.001f &&
        !(n->style_hot[idx].flags & IG_SH_HOVER_REVEAL)) return;

    ig_node_t h = ig_node_from_idx(ctx, idx);
    bool is_anchor = ig_node_eq(h, w->anchor);
    if (is_anchor) {
        w->seen_anchor       = true;
        w->in_anchor_subtree = true;
    }

    if (w->list_cursor < w->list_count && ig_node_eq(w->list[w->list_cursor], h)) {
        int pos = (int)w->list_cursor++;
        if (w->in_anchor_subtree) {
            if (!is_anchor) {
                if (w->first_inside < 0) w->first_inside = pos;
                w->last_inside = pos;
            }
        } else if (!w->seen_anchor) {
            w->last_before = pos;
        } else {
            if (w->first_after < 0) w->first_after = pos;
        }
    }

    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_anchor_walk_rec(ctx, c, w);
    }

    if (is_anchor) {
        w->in_anchor_subtree = false;
    }
}

static bool ig_focus_pick_by_anchor(const ig_ctx_t *ctx, uint32_t root_idx, ig_node_t anchor,
                                     const ig_node_t *list, uint32_t count, int dir,
                                     uint32_t *out_pos) {
    if (!ctx || ig_node_is_null(anchor) || count == 0u || !out_pos) return false;
    ig_anchor_walk_t w;
    memset(&w, 0, sizeof(w));
    w.anchor       = anchor;
    w.first_inside = -1;
    w.last_inside  = -1;
    w.first_after  = -1;
    w.last_before  = -1;
    w.list         = list;
    w.list_count   = count;
    ig_anchor_walk_rec(ctx, root_idx, &w);
    if (!w.seen_anchor) return false;

    if (w.first_inside >= 0) {
        if (dir >= 0) {
            uint32_t pick = (uint32_t)w.first_inside;
            if (!ig_node_is_in_viewport(ctx, list[pick])) {
                for (int k = w.first_inside; k <= w.last_inside; k++) {
                    if (ig_node_is_in_viewport(ctx, list[k])) {
                        pick = (uint32_t)k;
                        break;
                    }
                }
            }
            *out_pos = pick;
        } else {
            uint32_t pick = (uint32_t)w.last_inside;
            if (!ig_node_is_in_viewport(ctx, list[pick])) {
                for (int k = w.last_inside; k >= w.first_inside; k--) {
                    if (ig_node_is_in_viewport(ctx, list[k])) {
                        pick = (uint32_t)k;
                        break;
                    }
                }
            }
            *out_pos = pick;
        }
        return true;
    }

    if (dir >= 0) {
        *out_pos = (w.first_after >= 0) ? (uint32_t)w.first_after : 0u;
    } else {
        *out_pos = (w.last_before >= 0) ? (uint32_t)w.last_before : (count - 1u);
    }
    return true;
}

ig_node_t ig_focus_step_ex(ig_ctx_t *ctx, ig_win_t win, int dir,
                           bool yield_at_boundary, bool *out_consumed) {
    if (out_consumed) *out_consumed = false;
    if (!ctx) return IG_NODE_NULL;
    ig_node_t trap_root  = ig_focus_trap_current(ctx);
    bool      has_trap   = !ig_node_is_null(trap_root);
    ig_node_t scope_root = has_trap ? trap_root : ig_win_root(ctx, win);
    uint32_t ridx = 0u;
    if (!ig_node_resolve(ctx, scope_root, &ridx)) return IG_NODE_NULL;

    ig_node_t *list = NULL;
    uint32_t count = 0u, cap = 0u;
    ig_event_collect_focusables(ctx, ridx, true, &list, &count, &cap);
    if (count == 0u) {
        ig_mem_free(&ctx->alloc, list);
        if (yield_at_boundary && !has_trap) {
            ig_focus_clear(ctx);
            ctx->focus_anchor_node = IG_NODE_NULL;
        }
        return IG_NODE_NULL;
    }

    int cur_pos = -1;
    for (uint32_t i = 0; i < count; i++) {
        if (ig_node_eq(list[i], ctx->focus_node)) { cur_pos = (int)i; break; }
    }

    uint32_t next_pos = 0u;
    if (cur_pos >= 0) {
        if (yield_at_boundary && !has_trap) {
            if ((dir >= 0 && cur_pos + 1 >= (int)count) || (dir < 0 && cur_pos <= 0)) {
                ig_mem_free(&ctx->alloc, list);
                ig_focus_clear(ctx);
                ctx->focus_anchor_node = IG_NODE_NULL;
                if (out_consumed) *out_consumed = false;
                return IG_NODE_NULL;
            }
            next_pos = (uint32_t)(cur_pos + (dir >= 0 ? 1 : -1));
        } else {
            if (dir >= 0) next_pos = (uint32_t)((cur_pos + 1) % (int)count);
            else          next_pos = (uint32_t)((cur_pos - 1 + (int)count) % (int)count);
        }
    } else {
        bool picked = false;
        /* Priority 1: recorded click/destruction DOM focus anchor inside scope_root */
        if (!ig_node_is_null(ctx->focus_anchor_node) && ig_node_is_alive(ctx, ctx->focus_anchor_node)) {
            picked = ig_focus_pick_by_anchor(ctx, ridx, ctx->focus_anchor_node, list, count, dir, &next_pos);
        }
        /* Priority 2: live hovered node inside scope_root (skip bare scope_root) */
        if (!picked) {
            ig_node_t hov = ig_hovered_node(ctx);
            if (!ig_node_is_null(hov) && !ig_node_eq(hov, scope_root) && ig_node_is_alive(ctx, hov)) {
                picked = ig_focus_pick_by_anchor(ctx, ridx, hov, list, count, dir, &next_pos);
            }
        }
        /* Priority 3: first/last focusable currently intersecting the visible viewport */
        if (!picked) {
            if (dir >= 0) {
                for (uint32_t i = 0u; i < count; i++) {
                    if (ig_node_is_in_viewport(ctx, list[i])) {
                        next_pos = i;
                        picked = true;
                        break;
                    }
                }
            } else {
                for (uint32_t i = count; i > 0u; i--) {
                    if (ig_node_is_in_viewport(ctx, list[i - 1u])) {
                        next_pos = i - 1u;
                        picked = true;
                        break;
                    }
                }
            }
        }
        /* Priority 4: fallback to first/last focusable in scope_root */
        if (!picked) {
            next_pos = (dir >= 0) ? 0u : (count - 1u);
        }
    }

    ig_node_t chosen = list[next_pos];
    ig_mem_free(&ctx->alloc, list);

    ig_focus_enter_keyboard_mode(ctx);
    ig_focus_set(ctx, chosen);
    if (out_consumed) *out_consumed = true;
    return chosen;
}

ig_node_t ig_focus_next(ig_ctx_t *ctx, ig_win_t win) {
    return ig_focus_step_ex(ctx, win, +1, false, NULL);
}

ig_node_t ig_focus_prev(ig_ctx_t *ctx, ig_win_t win) {
    return ig_focus_step_ex(ctx, win, -1, false, NULL);
}

bool ig_focus_skip_to_main(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return false;
    ig_node_t main_n = ig_a11y_find_landmark(ctx, win, IG_A11Y_ROLE_MAIN);
    if (ig_node_is_null(main_n)) main_n = ig_win_root(ctx, win);
    if (ig_node_is_null(main_n)) return false;

    ig_focus_enter_keyboard_mode(ctx);
    (void)ig_node_scroll_into_view(ctx, main_n, NULL);
    ig_node_t first = ig_focus_first_in(ctx, main_n);
    if (!ig_node_is_null(first)) return true;

    ctx->focus_anchor_node = main_n;
    return true;
}

ig_node_t ig_focus_first_in(ig_ctx_t *ctx, ig_node_t root) {
    if (!ctx) return IG_NODE_NULL;
    uint32_t ridx = 0u;
    if (!ig_node_resolve(ctx, root, &ridx)) return IG_NODE_NULL;
    ig_node_t *list = NULL;
    uint32_t count = 0u, cap = 0u;
    ig_event_collect_focusables(ctx, ridx, true, &list, &count, &cap);
    ig_node_t first = (count > 0u) ? list[0] : IG_NODE_NULL;
    ig_mem_free(&ctx->alloc, list);
    if (!ig_node_is_null(first)) {
        ig_focus_set(ctx, first);
    }
    return first;
}

/* ==================== Scope-Owned LIFO Escape Unwind Stack ==================== */

typedef struct {
    ig_ctx_t *ctx;
    uint32_t  id;
} ig_esc_reg_t;

static void ig_esc_cleanup(void *ud) {
    ig_esc_reg_t *r = (ig_esc_reg_t *)ud;
    if (!r || !r->ctx) return;
    ig_ctx_t *ctx = r->ctx;
    for (uint32_t i = 0u; i < ctx->esc_stack_len; i++) {
        if (ctx->esc_stack[i].id == r->id) {
            for (uint32_t j = i + 1u; j < ctx->esc_stack_len; j++) {
                ctx->esc_stack[j - 1u] = ctx->esc_stack[j];
            }
            ctx->esc_stack_len--;
            break;
        }
    }
}

void ig_on_escape(ig_ctx_t *ctx, ig_win_t win, ig_escape_fn fn, void *ud) {
    if (!ctx || !fn || ctx->esc_stack_len >= 32u) return;
    uint32_t id = ++ctx->next_esc_id;
    if (id == 0u) id = ++ctx->next_esc_id;
    ig_esc_reg_t *r = (ig_esc_reg_t *)ig_scope_alloc(ctx, sizeof(ig_esc_reg_t));
    if (!r) return;
    r->ctx = ctx;
    r->id  = id;
    ctx->esc_stack[ctx->esc_stack_len].win = win;
    ctx->esc_stack[ctx->esc_stack_len].fn  = fn;
    ctx->esc_stack[ctx->esc_stack_len].ud  = ud;
    ctx->esc_stack[ctx->esc_stack_len].id  = id;
    ctx->esc_stack_len++;
    ig_on_cleanup(ctx, ig_esc_cleanup, r);
}

bool ig_escape_try_unwind(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx || ctx->esc_stack_len == 0u) return false;
    for (int i = (int)ctx->esc_stack_len - 1; i >= 0; i--) {
        ig_win_t ew = ctx->esc_stack[i].win;
        if (!ig_win_is_null(ew) && !ig_win_is_null(win) && !ig_win_eq(ew, win)) continue;
        ig_escape_fn fn = ctx->esc_stack[i].fn;
        void *ud = ctx->esc_stack[i].ud;
        if (fn && fn(ctx, ud)) return true;
    }
    return false;
}

void ig_focus_trap_push(ig_ctx_t *ctx, ig_node_t modal_root, ig_node_t restore_focus) {
    if (!ctx || !ig_node_is_alive(ctx, modal_root)) return;
    if (ctx->focus_trap_len >= ctx->focus_trap_cap) {
        uint32_t ncap = ctx->focus_trap_cap ? ctx->focus_trap_cap * 2u : 8u;
        ig_focus_trap_t *nt = (ig_focus_trap_t *)ig_mem_realloc(
            &ctx->alloc, ctx->focus_traps, (size_t)ncap * sizeof(ig_focus_trap_t));
        if (!nt) return;
        ctx->focus_traps    = nt;
        ctx->focus_trap_cap = ncap;
    }
    ctx->focus_traps[ctx->focus_trap_len].modal_root    = modal_root;
    ctx->focus_traps[ctx->focus_trap_len].restore_focus = ig_node_is_null(restore_focus)
                                                        ? ctx->focus_node : restore_focus;
    ctx->focus_trap_len++;
}

void ig_focus_trap_pop(ig_ctx_t *ctx) {
    if (!ctx || ctx->focus_trap_len == 0u) return;
    ig_focus_trap_t popped = ctx->focus_traps[--ctx->focus_trap_len];
    if (ig_node_is_alive(ctx, popped.restore_focus) &&
        ig_node_is_effectively_visible(ctx, popped.restore_focus)) {
        ig_focus_set(ctx, popped.restore_focus);
    } else {
        ig_focus_clear(ctx);
    }
}

void ig_focus_trap_pop_node(ig_ctx_t *ctx, ig_node_t modal_root, bool restore) {
    if (!ctx || ctx->focus_trap_len == 0u) return;
    uint32_t found = ctx->focus_trap_len;
    for (uint32_t i = ctx->focus_trap_len; i > 0u; i--) {
        if (ig_node_eq(ctx->focus_traps[i - 1u].modal_root, modal_root)) {
            found = i - 1u;
            break;
        }
    }
    if (found == ctx->focus_trap_len) return;
    ig_focus_trap_t popped = ctx->focus_traps[found];
    bool was_top = (found + 1u == ctx->focus_trap_len);
    for (uint32_t i = found; i + 1u < ctx->focus_trap_len; i++) {
        ctx->focus_traps[i] = ctx->focus_traps[i + 1u];
    }
    ctx->focus_trap_len--;
    if (!was_top) {
        /* Transfer restore_focus upward if the entry above pointed inside the closed modal */
        if (found < ctx->focus_trap_len &&
            (!ig_node_is_alive(ctx, ctx->focus_traps[found].restore_focus) ||
             !ig_node_is_effectively_visible(ctx, ctx->focus_traps[found].restore_focus))) {
            ctx->focus_traps[found].restore_focus = popped.restore_focus;
        }
        return;
    }
    if (restore) {
        if (ig_node_is_alive(ctx, popped.restore_focus) &&
            ig_node_is_effectively_visible(ctx, popped.restore_focus)) {
            ig_focus_set(ctx, popped.restore_focus);
        } else {
            ig_focus_clear(ctx);
        }
    }
}

ig_node_t ig_focus_trap_current(const ig_ctx_t *ctx) {
    if (!ctx) return IG_NODE_NULL;
    for (uint32_t i = ctx->focus_trap_len; i > 0u; i--) {
        if (ig_node_is_effectively_visible(ctx, ctx->focus_traps[i - 1u].modal_root)) {
            return ctx->focus_traps[i - 1u].modal_root;
        }
    }
    return IG_NODE_NULL;
}
