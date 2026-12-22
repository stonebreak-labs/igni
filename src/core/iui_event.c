#include "iui_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Listener Registration & Teardown ==================== */

static void iui_listener_unlink_scope(iui_ctx_t *ctx, uint32_t lidx) {
    iui_ev_listener_t *l = &ctx->listeners[lidx];
    iui_scope_t sc = l->owner_scope;
    uint32_t prev  = l->scope_prev;
    uint32_t next  = l->scope_next;
    l->owner_scope = IUI_SCOPE_NULL;
    l->scope_prev  = IUI_INVALID_IDX;
    l->scope_next  = IUI_INVALID_IDX;

    if (prev != IUI_INVALID_IDX) {
        ctx->listeners[prev].scope_next = next;
    } else if (sc.raw != 0u) {
        uint32_t raw_sidx = iui_handle_idx(sc.raw);
        if (raw_sidx < ctx->scopes.count && ctx->scopes.first_listener[raw_sidx] == lidx) {
            ctx->scopes.first_listener[raw_sidx] = next;
        }
    }
    if (next != IUI_INVALID_IDX) {
        ctx->listeners[next].scope_prev = prev;
    }
}

uint32_t iui_node_on(iui_ctx_t *ctx, iui_node_t node, iui_ev_type_t type,
                     bool capture, iui_ev_fn fn, void *ud) {
    uint32_t nidx = 0u;
    if (!fn || !iui_node_resolve(ctx, node, &nidx)) return 0u;

    uint32_t lidx;
    if (ctx->listener_free_count > 0u) {
        lidx = ctx->listener_free[--ctx->listener_free_count];
    } else {
        if (ctx->listener_count >= ctx->listener_cap) {
            uint32_t ncap = ctx->listener_cap ? ctx->listener_cap * 2u : 64u;
            iui_ev_listener_t *nl = (iui_ev_listener_t *)iui_mem_realloc(
                &ctx->alloc, ctx->listeners, (size_t)ncap * sizeof(iui_ev_listener_t));
            if (!nl) return 0u;
            ctx->listeners    = nl;
            ctx->listener_cap = ncap;
        }
        lidx = ctx->listener_count++;
    }

    uint32_t id = ctx->next_listener_id++;
    if (id == 0u) id = ctx->next_listener_id++;

    iui_ev_listener_t *l = &ctx->listeners[lidx];
    l->alive       = true;
    l->id          = id;
    l->type        = type;
    l->capture     = capture;
    l->fn          = fn;
    l->ud          = ud;
    l->next        = IUI_INVALID_IDX;
    l->node        = node;
    l->owner_scope = IUI_SCOPE_NULL;
    l->scope_prev  = IUI_INVALID_IDX;
    l->scope_next  = IUI_INVALID_IDX;

    /* Link into active reactive scope so disposing the scope auto-removes even win_root listeners! */
    iui_scope_t cur_sc = iui_scope_current(ctx);
    uint32_t sidx = 0u;
    if (iui_scope_resolve(ctx, cur_sc, &sidx)) {
        uint32_t head = ctx->scopes.first_listener[sidx];
        l->owner_scope = cur_sc;
        l->scope_next  = head;
        if (head != IUI_INVALID_IDX) ctx->listeners[head].scope_prev = lidx;
        ctx->scopes.first_listener[sidx] = lidx;
    }

    /* Append to tail to preserve registration order */
    uint32_t *pp = &ctx->nodes.ev_head[nidx];
    while (*pp != IUI_INVALID_IDX) pp = &ctx->listeners[*pp].next;
    *pp = lidx;
    return id;
}

static void iui_listener_free_slot(iui_ctx_t *ctx, uint32_t lidx) {
    iui_listener_unlink_scope(ctx, lidx);
    ctx->listeners[lidx].alive = false;
    ctx->listeners[lidx].fn    = NULL;
    ctx->listeners[lidx].ud    = NULL;
    ctx->listeners[lidx].next  = IUI_INVALID_IDX;
    ctx->listeners[lidx].node  = IUI_NODE_NULL;
    if (ctx->listener_free_count >= ctx->listener_free_cap) {
        uint32_t ncap = ctx->listener_free_cap ? ctx->listener_free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)iui_mem_realloc(&ctx->alloc, ctx->listener_free,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { ctx->listener_free = nf; ctx->listener_free_cap = ncap; }
    }
    if (ctx->listener_free_count < ctx->listener_free_cap) {
        ctx->listener_free[ctx->listener_free_count++] = lidx;
    }
}

void iui_event_cancel_scope_listeners(iui_ctx_t *ctx, uint32_t scope_idx) {
    if (!ctx || scope_idx >= ctx->scopes.count) return;
    while (ctx->scopes.first_listener[scope_idx] != IUI_INVALID_IDX) {
        uint32_t lidx = ctx->scopes.first_listener[scope_idx];
        iui_node_t target = ctx->listeners[lidx].node;
        uint32_t nidx = 0u;
        if (iui_node_resolve(ctx, target, &nidx)) {
            uint32_t *pp = &ctx->nodes.ev_head[nidx];
            while (*pp != IUI_INVALID_IDX) {
                if (*pp == lidx) {
                    *pp = ctx->listeners[lidx].next;
                    break;
                }
                pp = &ctx->listeners[*pp].next;
            }
        }
        iui_listener_free_slot(ctx, lidx);
    }
}

void iui_node_off(iui_ctx_t *ctx, iui_node_t node, uint32_t listener_id) {
    uint32_t nidx = 0u;
    if (!listener_id || !iui_node_resolve(ctx, node, &nidx)) return;
    uint32_t *pp = &ctx->nodes.ev_head[nidx];
    while (*pp != IUI_INVALID_IDX) {
        uint32_t cur = *pp;
        if (ctx->listeners[cur].id == listener_id) {
            *pp = ctx->listeners[cur].next;
            iui_listener_free_slot(ctx, cur);
            return;
        }
        pp = &ctx->listeners[cur].next;
    }
}

void iui_event_on_node_destroyed(iui_ctx_t *ctx, uint32_t node_idx, iui_node_t handle, iui_node_t parent_hint) {
    uint32_t cur = ctx->nodes.ev_head[node_idx];
    ctx->nodes.ev_head[node_idx] = IUI_INVALID_IDX;
    while (cur != IUI_INVALID_IDX) {
        uint32_t next = ctx->listeners[cur].next;
        iui_listener_free_slot(ctx, cur);
        cur = next;
    }

    bool was_focus  = iui_node_eq(ctx->focus_node, handle);
    bool was_anchor = iui_node_eq(ctx->focus_anchor_node, handle);
    if (was_focus || was_anchor) {
        iui_node_t surv = IUI_NODE_NULL;
        iui_node_t anc  = parent_hint;
        while (!iui_node_is_null(anc)) {
            if (iui_node_is_alive(ctx, anc)) {
                surv = anc;
                break;
            }
            uint32_t aidx = iui_handle_idx(anc.raw);
            if (aidx < ctx->nodes.count && ctx->nodes.parent[aidx] != IUI_INVALID_IDX) {
                anc = iui_node_from_idx(ctx, ctx->nodes.parent[aidx]);
            } else {
                break;
            }
        }
        if (was_focus) ctx->focus_node = IUI_NODE_NULL;
        ctx->focus_anchor_node = surv;
    }

    if (iui_node_eq(ctx->pointer_capture, handle))   ctx->pointer_capture   = IUI_NODE_NULL;
    if (iui_node_eq(ctx->press_target, handle))      ctx->press_target      = IUI_NODE_NULL;
    if (iui_node_eq(ctx->last_click_target, handle)) ctx->last_click_target = IUI_NODE_NULL;
    if (iui_node_eq(ctx->drag_source, handle))     { ctx->drag_source = IUI_NODE_NULL; ctx->drag_active = false; ctx->drag_candidate = false; }
    if (iui_node_eq(ctx->drag_over, handle))            ctx->drag_over            = IUI_NODE_NULL;
    if (iui_node_eq(ctx->active_text_sel_node, handle)) { ctx->active_text_sel_node = IUI_NODE_NULL; ctx->text_sel_dragging = false; }
    if (iui_node_eq(ctx->sb_hover_node, handle))        ctx->sb_hover_node        = IUI_NODE_NULL;
    if (iui_node_eq(ctx->sb_drag_node, handle))         ctx->sb_drag_node         = IUI_NODE_NULL;
    if (iui_node_eq(ctx->last_wheel_node, handle))      ctx->last_wheel_node      = IUI_NODE_NULL;

    for (uint32_t i = 0; i < ctx->hover_chain_len; i++) {
        if (iui_node_eq(ctx->hover_chain[i], handle)) ctx->hover_chain[i] = IUI_NODE_NULL;
    }
}

void iui_event_shutdown_ctx(iui_ctx_t *ctx) {
    const iui_alloc_t *a = &ctx->alloc;
    iui_mem_free(a, ctx->listeners);
    iui_mem_free(a, ctx->listener_free);
    iui_mem_free(a, ctx->hover_chain);
    iui_mem_free(a, ctx->focus_traps);
}

/* ==================== Exact Live-Geometry Hit-Test ====================
 * Respects: z_index ordering (higher z first, later sibling on top),
 * scroll/overflow clip_rect, display:none, pointer_events, and inverse 2D affine transforms!
 */

typedef struct {
    uint32_t idx;
    int16_t  z;
    uint32_t order;
} iui_z_child_t;

static void iui_sort_z_children(iui_z_child_t *arr, uint32_t n) {
    /* Insertion sort: descending z_index, then descending DOM order (topmost first) */
    for (uint32_t i = 1u; i < n; i++) {
        iui_z_child_t key = arr[i];
        uint32_t j = i;
        while (j > 0u) {
            iui_z_child_t prev = arr[j - 1u];
            bool key_above = (key.z > prev.z) || (key.z == prev.z && key.order > prev.order);
            if (!key_above) break;
            arr[j] = prev;
            j--;
        }
        arr[j] = key;
    }
}

static bool iui_hit_test_rec(const iui_ctx_t *ctx, uint32_t idx, iui_vec2_t pt,
                             iui_node_t exclude_subtree, iui_node_t *out_hit,
                             iui_vec2_t *out_local) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return false;
    iui_node_t h = iui_node_from_idx(ctx, idx);
    if (!iui_node_is_null(exclude_subtree) && iui_node_eq(h, exclude_subtree)) return false;

    const iui_layout_out_t *lo = &n->layout_out[idx];
    const iui_style_hot_t  *st = &n->style_hot[idx];
    const iui_style_ext_t  *sx = iui_node_style_ext_ro(ctx, idx);

    /* Clip test in parent's coordinate space */
    if (!iui_rect_contains(lo->clip_rect, pt.x, pt.y)) return false;

    /* Apply inverse 2D affine transform if this node is transformed */
    iui_vec2_t local_pt = pt;
    if (sx && sx->has_transform) {
        if (!iui_affine_invert_rect(sx->transform, lo->rect, pt, &local_pt)) return false;
    }

    bool inside_self = iui_rect_contains(lo->rect, local_pt.x, local_pt.y);

    /* If this node clips its own overflow/scroll, skip children when outside self */
    bool clips_children = (n->layout_hot[idx].flags & (IUI_LH_SCROLL_X | IUI_LH_SCROLL_Y | IUI_LH_CLIP_OVERFLOW)) != 0u;

    if (st->pointer_events != (uint8_t)IUI_PE_BOX_ONLY && (!clips_children || inside_self) &&
        n->first_child[idx] != IUI_INVALID_IDX) {
        bool any_nonzero_z = false;
        for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
            if (n->style_hot[c].z_index != 0) { any_nonzero_z = true; break; }
        }
        if (!any_nonzero_z) {
            /* Fast path (99% of containers): O(C), 0 allocations — walk reverse DOM order (topmost first) */
            for (uint32_t c = n->last_child[idx]; c != IUI_INVALID_IDX; c = n->prev_sib[c]) {
                if (iui_hit_test_rec(ctx, c, local_pt, exclude_subtree, out_hit, out_local)) {
                    return true;
                }
            }
        } else {
            uint32_t cc = n->child_count[idx];
            iui_z_child_t stack_buf[32];
            iui_z_child_t *arr = stack_buf;
            if (cc > 32u) {
                arr = (iui_z_child_t *)iui_mem_realloc(&ctx->alloc, NULL, (size_t)cc * sizeof(iui_z_child_t));
            }
            if (arr) {
                uint32_t k = 0u;
                for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX && k < cc; c = n->next_sib[c]) {
                    arr[k].idx   = c;
                    arr[k].z     = n->style_hot[c].z_index;
                    arr[k].order = k;
                    k++;
                }
                iui_sort_z_children(arr, k);
                for (uint32_t i = 0; i < k; i++) {
                    if (iui_hit_test_rec(ctx, arr[i].idx, local_pt, exclude_subtree, out_hit, out_local)) {
                        if (arr != stack_buf) iui_mem_free(&ctx->alloc, arr);
                        return true;
                    }
                }
                if (arr != stack_buf) iui_mem_free(&ctx->alloc, arr);
            }
        }
    }

    if (inside_self && st->pointer_events != (uint8_t)IUI_PE_NONE) {
        if (out_hit) *out_hit = h;
        if (out_local) {
            out_local->x = local_pt.x - lo->rect.x;
            out_local->y = local_pt.y - lo->rect.y;
        }
        return true;
    }
    return false;
}

static iui_node_t iui_hit_test_ex(const iui_ctx_t *ctx, iui_win_t win, float x, float y,
                                  iui_node_t exclude_subtree, iui_vec2_t *out_local_pt) {
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return IUI_NODE_NULL;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IUI_NODE_NULL;
    iui_node_t hit = IUI_NODE_NULL;
    iui_vec2_t pt  = { x, y };
    if (iui_hit_test_rec(ctx, ridx, pt, exclude_subtree, &hit, out_local_pt)) return hit;
    return IUI_NODE_NULL;
}

iui_node_t iui_hit_test(const iui_ctx_t *ctx, iui_win_t win, float x, float y,
                        iui_vec2_t *out_local_pt) {
    return iui_hit_test_ex(ctx, win, x, y, IUI_NODE_NULL, out_local_pt);
}

/* ==================== Capture -> Target -> Bubble Dispatch ==================== */

static bool iui_ev_bubbles(iui_ev_type_t type) {
    return type != IUI_EV_POINTER_ENTER && type != IUI_EV_POINTER_LEAVE &&
           type != IUI_EV_FOCUS && type != IUI_EV_BLUR;
}

typedef struct {
    uint32_t idx;
    uint32_t id;
} iui_ev_snap_t;

static void iui_fire_node_listeners(iui_ctx_t *ctx, uint32_t nidx, iui_ev_t *ev,
                                    bool want_capture, bool both_phases) {
    /* Snapshot { index, id } so slot reuse during dispatch can NEVER hijack a callback */
    iui_ev_snap_t stack_snaps[16];
    iui_ev_snap_t *snaps = stack_snaps;
    uint32_t cnt = 0u, cap = 16u;

    for (uint32_t l = ctx->nodes.ev_head[nidx]; l != IUI_INVALID_IDX; l = ctx->listeners[l].next) {
        if (!ctx->listeners[l].alive || ctx->listeners[l].type != ev->type) continue;
        if (!both_phases && ctx->listeners[l].capture != want_capture) continue;
        if (cnt >= cap) {
            uint32_t ncap = iui_next_cap_u32(cap, cnt + 1u, 16u, 1u << 24);
            if (ncap == 0u) break;
            iui_ev_snap_t *ns = (iui_ev_snap_t *)iui_mem_realloc(&ctx->alloc, snaps == stack_snaps ? NULL : snaps,
                                                                (size_t)ncap * sizeof(iui_ev_snap_t));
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

    if (snaps != stack_snaps) iui_mem_free(&ctx->alloc, snaps);
}

static uint32_t iui_collect_ancestor_chain(const iui_ctx_t *ctx, iui_node_t leaf,
                                           iui_node_t *stack_buf, uint32_t stack_cap,
                                           iui_node_t **out_heap) {
    *out_heap = NULL;
    iui_node_t *buf = stack_buf;
    uint32_t cap = stack_cap, len = 0u;
    iui_node_t cur = leaf;
    while (!iui_node_is_null(cur)) {
        if (len >= cap) {
            uint32_t ncap = cap * 2u;
            iui_node_t *nb = (iui_node_t *)iui_mem_realloc(&ctx->alloc, buf == stack_buf ? NULL : buf,
                                                           (size_t)ncap * sizeof(iui_node_t));
            if (!nb) break;
            if (buf == stack_buf) memcpy(nb, stack_buf, (size_t)len * sizeof(iui_node_t));
            buf = nb;
            cap = ncap;
        }
        buf[len++] = cur;
        cur = iui_node_parent(ctx, cur);
    }
    /* Reverse to [root, ..., parent, leaf] */
    for (uint32_t i = 0; i < len / 2u; i++) {
        iui_node_t tmp = buf[i];
        buf[i] = buf[len - 1u - i];
        buf[len - 1u - i] = tmp;
    }
    if (buf != stack_buf) *out_heap = buf;
    return len;
}

bool iui_event_dispatch(iui_ctx_t *ctx, iui_ev_t *ev) {
    if (!ctx || !ev || iui_node_is_null(ev->target)) return false;
    ev->ctx = ctx;

    iui_node_t stack_chain[32];
    iui_node_t *heap_chain = NULL;
    uint32_t len = iui_collect_ancestor_chain(ctx, ev->target, stack_chain, 32u, &heap_chain);
    iui_node_t *chain = heap_chain ? heap_chain : stack_chain;
    if (len == 0u) return false;

    bool bubbles = iui_ev_bubbles(ev->type);

    IUI_BATCH(ctx) {
        /* 1. CAPTURE phase: root -> parent */
        if (bubbles) {
            ev->phase = IUI_PHASE_CAPTURE;
            for (uint32_t i = 0; i + 1u < len && !ev->stop_propagation; i++) {
                uint32_t nidx = 0u;
                if (!iui_node_resolve(ctx, chain[i], &nidx)) continue;
                ev->current_target = chain[i];
                iui_fire_node_listeners(ctx, nidx, ev, true, false);
            }
        }

        /* 2. TARGET phase */
        if (!ev->stop_propagation) {
            uint32_t tidx = 0u;
            if (iui_node_resolve(ctx, chain[len - 1u], &tidx)) {
                ev->phase          = IUI_PHASE_TARGET;
                ev->current_target = chain[len - 1u];
                iui_fire_node_listeners(ctx, tidx, ev, false, true);
            }
        }

        /* 3. BUBBLE phase: parent -> root */
        if (bubbles && !ev->stop_propagation && len > 1u) {
            ev->phase = IUI_PHASE_BUBBLE;
            for (uint32_t i = len - 1u; i > 0u && !ev->stop_propagation; i--) {
                uint32_t nidx = 0u;
                if (!iui_node_resolve(ctx, chain[i - 1u], &nidx)) continue;
                ev->current_target = chain[i - 1u];
                iui_fire_node_listeners(ctx, nidx, ev, false, false);
            }
        }
    }

    if (heap_chain) iui_mem_free(&ctx->alloc, heap_chain);
    return ev->prevent_default;
}

bool iui_node_is_tactile(const iui_ctx_t *ctx, uint32_t node_idx) {
    if (!ctx || node_idx >= ctx->nodes.count || !ctx->nodes.alive[node_idx]) return false;
    const iui_node_a11y_t *a = iui_node_a11y_ro(ctx, node_idx);
    if (!a) return false;
    if (a->states & IUI_A11Y_STATE_DISABLED) return false;
    switch (a->role) {
        case IUI_A11Y_ROLE_BUTTON:
        case IUI_A11Y_ROLE_TAB:
        case IUI_A11Y_ROLE_MENUITEM:
        case IUI_A11Y_ROLE_TREEITEM:
        case IUI_A11Y_ROLE_ROW:
        case IUI_A11Y_ROLE_COMBOBOX:
        case IUI_A11Y_ROLE_CHECKBOX:
        case IUI_A11Y_ROLE_SWITCH:
        case IUI_A11Y_ROLE_RADIO:
            return true;
        default:
            return false;
    }
}

static void iui_mark_tactile_ancestors_paint(iui_ctx_t *ctx, iui_node_t start) {
    iui_node_t cur = start;
    while (!iui_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (!iui_node_resolve(ctx, cur, &idx)) break;
        if (iui_node_is_tactile(ctx, idx)) {
            iui_node_mark_dirty(ctx, cur, IUI_DIRTY_PAINT);
            break;
        }
        cur = iui_node_parent(ctx, cur);
    }
}

/* ==================== Hover Enter / Leave Diffing ==================== */

static bool iui_chain_contains(const iui_node_t *chain, uint32_t len, iui_node_t node) {
    for (uint32_t i = 0; i < len; i++) {
        if (iui_node_eq(chain[i], node)) return true;
    }
    return false;
}

static void iui_update_hover(iui_ctx_t *ctx, iui_win_t win, iui_node_t new_hit,
                             float x, float y, uint64_t time_ms) {
    iui_node_t stack_new[32];
    iui_node_t *heap_new = NULL;
    uint32_t new_len = iui_node_is_null(new_hit)
                     ? 0u : iui_collect_ancestor_chain(ctx, new_hit, stack_new, 32u, &heap_new);
    iui_node_t *new_chain = heap_new ? heap_new : stack_new;

    /* Fire POINTER_LEAVE (innermost -> outermost) on nodes no longer in hover chain */
    for (uint32_t i = ctx->hover_chain_len; i > 0u; i--) {
        iui_node_t old_n = ctx->hover_chain[i - 1u];
        if (!iui_node_is_alive(ctx, old_n)) continue;
        if (!iui_chain_contains(new_chain, new_len, old_n)) {
            uint32_t oidx = 0u;
            if (iui_node_resolve(ctx, old_n, &oidx) && iui_node_is_tactile(ctx, oidx)) {
                iui_node_mark_dirty(ctx, old_n, IUI_DIRTY_PAINT);
            }
            iui_ev_t ev;
            memset(&ev, 0, sizeof(ev));
            ev.win     = win;
            ev.type    = IUI_EV_POINTER_LEAVE;
            ev.target  = old_n;
            ev.x       = x;
            ev.y       = y;
            ev.time_ms = time_ms;
            iui_event_dispatch(ctx, &ev);
        }
    }

    /* Fire POINTER_ENTER (outermost -> innermost) on newly hovered nodes */
    for (uint32_t i = 0; i < new_len; i++) {
        iui_node_t nn = new_chain[i];
        if (!iui_chain_contains(ctx->hover_chain, ctx->hover_chain_len, nn)) {
            uint32_t nidx = 0u;
            if (iui_node_resolve(ctx, nn, &nidx) && iui_node_is_tactile(ctx, nidx)) {
                iui_node_mark_dirty(ctx, nn, IUI_DIRTY_PAINT);
            }
            iui_ev_t ev;
            memset(&ev, 0, sizeof(ev));
            ev.win     = win;
            ev.type    = IUI_EV_POINTER_ENTER;
            ev.target  = nn;
            ev.x       = x;
            ev.y       = y;
            ev.time_ms = time_ms;
            iui_event_dispatch(ctx, &ev);
        }
    }

    if (new_len > ctx->hover_chain_cap) {
        iui_node_t *nc = (iui_node_t *)iui_mem_realloc(&ctx->alloc, ctx->hover_chain,
                                                       (size_t)new_len * sizeof(iui_node_t));
        if (nc) { ctx->hover_chain = nc; ctx->hover_chain_cap = new_len; }
    }
    if (new_len <= ctx->hover_chain_cap && new_len > 0u) {
        memcpy(ctx->hover_chain, new_chain, (size_t)new_len * sizeof(iui_node_t));
    }
    ctx->hover_chain_len = new_len <= ctx->hover_chain_cap ? new_len : 0u;

    if (heap_new) iui_mem_free(&ctx->alloc, heap_new);
}

/* ==================== Raw OS Input Entrypoints ==================== */

/* ==================== Selectable Text Drag-Highlight Helpers ==================== */

static float ev_measure_text_px(const iui_ctx_t *ctx, const char *s, size_t len, float fpx, bool mono) {
    return iui_measure_advance_px(ctx, s, len, fpx, mono);
}

static const iui_text_span_t *ev_span_at(const iui_text_span_t *spans, uint32_t span_count,
                                         uint32_t pos, uint32_t limit, uint32_t *out_end) {
    uint32_t next_start = limit;
    for (uint32_t si = 0u; si < span_count; si++) {
        uint32_t s0 = spans[si].start;
        uint32_t s1 = s0 + spans[si].len;
        if (s1 <= s0) continue;
        if (pos >= s0 && pos < s1) {
            *out_end = (s1 < limit) ? s1 : limit;
            return &spans[si];
        }
        if (s0 > pos && s0 < next_start) next_start = s0;
    }
    *out_end = next_start;
    return NULL;
}

static uint8_t ev_role_weight(iui_type_role_t role) {
    switch (role) {
        case IUI_TYPE_DISPLAY:
        case IUI_TYPE_H1:      return 3u;
        case IUI_TYPE_H2:      return 2u;
        case IUI_TYPE_H3:      return 1u;
        default:               return 0u;
    }
}

static float ev_measure_run_px(const iui_ctx_t *ctx, const char *s, size_t len,
                               float fpx, bool mono, uint8_t wt) {
    if (!s || len == 0u) return 0.0f;
    if (wt == 0u || mono) {
        return iui_measure_advance_px(ctx, s, len, fpx, mono);
    }
    if (ctx && ctx->measure_text_w) {
        float w = ctx->measure_text_w(s, len, fpx, mono, wt, false, 1e6f, ctx->measure_text_ud).x;
        return w > 1.0f ? (w - 1.0f) : w;
    }
    float wscale = (wt == 1u) ? 1.03f : ((wt == 2u) ? 1.06f : 1.09f);
    return iui_measure_advance_px(ctx, s, len, fpx, mono) * wscale;
}

static float ev_measure_spanned_range(const iui_ctx_t *ctx, const char *txt,
                                      const iui_text_span_t *spans, uint32_t span_count,
                                      float fpx, bool base_mono, uint8_t base_wt,
                                      uint32_t r0, uint32_t r1) {
    float total = 0.0f;
    uint32_t p = r0;
    while (p < r1) {
        uint32_t run_end = r1;
        const iui_text_span_t *sp = ev_span_at(spans, span_count, p, r1, &run_end);
        bool rmono = base_mono || (sp != NULL && sp->monospace);
        uint8_t rwt = (sp != NULL && sp->bold) ? 3u : base_wt;
        float rfpx = iui_span_font_px(sp, fpx, base_mono);
        iui_span_pill_insets_t ins = iui_span_pill_insets(sp, p, run_end, rfpx);
        total += ins.left_outer + ins.left_inner
               + ev_measure_run_px(ctx, txt + p, (size_t)(run_end - p), rfpx, rmono, rwt)
               + ins.right_inner + ins.right_outer;
        p = run_end;
    }
    return total;
}

/* Identical line-by-line spanned word wrapping to iui_layout.c, iui_vk.c, and iui_wasm.c */
static bool ev_spanned_find_line(const iui_ctx_t *ctx, const iui_node_content_t *cn,
                                 float fpx, bool base_mono, uint8_t base_wt, float max_w,
                                 int target_line, bool clamp_last,
                                 uint32_t *out_ls, uint32_t *out_le, float *out_lw) {
    uint32_t last_ls = 0u, last_le = 0u;
    float last_lw = 0.0f;
    int cur_line = 0;
    uint32_t pos = 0u;
    while (pos < cn->text_len) {
        if (cn->text[pos] == '\n') {
            last_ls = pos; last_le = pos; last_lw = 0.0f;
            if (cur_line == target_line) {
                *out_ls = pos; *out_le = pos; *out_lw = 0.0f;
                return clamp_last;
            }
            cur_line++;
            pos++;
            continue;
        }
        uint32_t s = pos, e = pos;
        float lw = 0.0f;
        if (!cn->wrap) {
            while (pos < cn->text_len && cn->text[pos] != '\n') pos++;
            e = pos;
            if (e > s && cn->text[e - 1u] == '\r') e--;
            lw = ev_measure_spanned_range(ctx, cn->text, cn->spans, cn->span_count,
                                          fpx, base_mono, base_wt, s, e);
        } else {
            while (pos < cn->text_len && cn->text[pos] == ' ') pos++;
            s = pos;
            e = pos;
            float pending_sp_w = 0.0f;
            while (pos < cn->text_len && cn->text[pos] != '\n') {
                if (cn->text[pos] == ' ') {
                    uint32_t sp0 = pos;
                    while (pos < cn->text_len && cn->text[pos] == ' ') pos++;
                    if (lw > 0.0f) {
                        pending_sp_w += ev_measure_spanned_range(
                            ctx, cn->text, cn->spans, cn->span_count, fpx, base_mono, base_wt, sp0, pos);
                    }
                    continue;
                }
                uint32_t ws = pos;
                while (pos < cn->text_len && cn->text[pos] != ' ' && cn->text[pos] != '\n') pos++;
                float ww = ev_measure_spanned_range(ctx, cn->text, cn->spans, cn->span_count,
                                                    fpx, base_mono, base_wt, ws, pos);
                float need = lw + pending_sp_w + ww;
                if (lw > 0.0f && max_w > fpx * 1.5f && need > max_w + 0.5f) {
                    pos = ws;
                    break;
                }
                lw = need;
                e = pos;
                pending_sp_w = 0.0f;
            }
        }
        last_ls = s; last_le = e; last_lw = lw;
        if (cur_line == target_line) {
            *out_ls = s; *out_le = e; *out_lw = lw;
            return true;
        }
        cur_line++;
        if (pos < cn->text_len && cn->text[pos] == '\n') pos++;
    }
    if (clamp_last) {
        *out_ls = last_ls; *out_le = last_le; *out_lw = last_lw;
        return true;
    }
    return false;
}

static uint32_t ev_text_node_hit_offset(const iui_ctx_t *ctx, uint32_t idx, float wx, float wy) {
    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    const iui_rect_t r = ctx->nodes.layout_out[idx].rect;
    if (!cn || !cn->text || cn->text_len == 0u) return 0u;

    float fpx = iui_tok_font_px(&ctx->tokens, cn->type_role);
    bool mono = cn->monospace || iui_type_role_is_mono(cn->type_role);
    float line_h = ceilf(fpx * 1.38f);
    float max_w = r.w > 1.0f ? r.w : 1e6f;
    int target_line = (wy > r.y) ? (int)floorf((wy - r.y) / line_h) : 0;
    if (target_line < 0) target_line = 0;

    if (cn->spans && cn->span_count > 0u) {
        uint8_t base_wt = ev_role_weight(cn->type_role);
        uint32_t ls = 0u, le = 0u;
        float line_w = 0.0f;
        (void)ev_spanned_find_line(ctx, cn, fpx, mono, base_wt, max_w, target_line, true,
                                   &ls, &le, &line_w);
        float dx = 0.0f;
        if (cn->text_align == (uint8_t)IUI_TEXT_CENTER) {
            dx = fmaxf(0.0f, (r.w - line_w) * 0.5f);
        } else if (cn->text_align == (uint8_t)IUI_TEXT_RIGHT) {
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
            float w = ev_measure_spanned_range(ctx, cn->text, cn->spans, cn->span_count,
                                               fpx, mono, base_wt, ls, p);
            float d = fabsf(w - lx);
            if (d < best_d) { best_d = d; best = p; }
            if (w > lx + fpx) break;
        }
        return best;
    }

    float space_w = ev_measure_text_px(ctx, " ", 1u, fpx, mono);
    uint32_t ls = 0u, le = 0u;
    int cur_line = 0;
    uint32_t i = 0u;
    while (i < cn->text_len) {
        uint32_t s = i, e = i;
        if (cn->text[i] == '\n') {
            s = i; e = i; i++;
        } else if (!cn->wrap) {
            while (i < cn->text_len && cn->text[i] != '\n') i++;
            e = i;
            if (i < cn->text_len && cn->text[i] == '\n') i++;
        } else {
            float cur_w = 0.0f;
            while (i < cn->text_len && cn->text[i] != '\n') {
                uint32_t ws = i;
                while (i < cn->text_len && cn->text[i] != ' ' && cn->text[i] != '\n') i++;
                uint32_t wl = i - ws;
                float ww = wl > 0u ? ev_measure_text_px(ctx, cn->text + ws, wl, fpx, mono) : 0.0f;
                if (cur_w > 0.0f && cur_w + ww > max_w + 1.5f) { i = ws; break; }
                cur_w += ww;
                e = i;
                if (i < cn->text_len && cn->text[i] == ' ') { cur_w += space_w; i++; }
            }
            if (i < cn->text_len && cn->text[i] == '\n') i++;
        }
        ls = s; le = e;
        if (cur_line == target_line) break;
        cur_line++;
    }

    float lx = wx - r.x;
    if (lx <= 0.0f) return ls;
    uint32_t best = ls;
    float best_d = lx;
    uint32_t p = ls;
    while (p < le) {
        p++;
        while (p < le && (((uint8_t)cn->text[p] & 0xC0u) == 0x80u)) p++;
        float w = ev_measure_text_px(ctx, cn->text + ls, (size_t)(p - ls), fpx, mono);
        float d = fabsf(w - lx);
        if (d < best_d) { best_d = d; best = p; }
        if (w > lx + fpx) break;
    }
    return best;
}

static uint32_t iui_text_hit_span_link(const iui_ctx_t *ctx, uint32_t idx, float wx, float wy) {
    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    const iui_rect_t r = ctx->nodes.layout_out[idx].rect;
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

    float fpx = iui_tok_font_px(&ctx->tokens, cn->type_role);
    bool base_mono = cn->monospace || iui_type_role_is_mono(cn->type_role);
    uint8_t base_wt = ev_role_weight(cn->type_role);
    float line_h = ceilf(fpx * 1.38f);
    float max_w = r.w > 1.0f ? r.w : 1e6f;
    int target_line = (int)floorf((wy - r.y) / line_h);
    if (target_line < 0) return 0u;

    uint32_t ls = 0u, le = 0u;
    float line_w = 0.0f;
    if (!ev_spanned_find_line(ctx, cn, fpx, base_mono, base_wt, max_w, target_line, false,
                              &ls, &le, &line_w) || le <= ls) {
        return 0u;
    }

    float dx = 0.0f;
    if (cn->text_align == (uint8_t)IUI_TEXT_CENTER) {
        dx = fmaxf(0.0f, (r.w - line_w) * 0.5f);
    } else if (cn->text_align == (uint8_t)IUI_TEXT_RIGHT) {
        dx = fmaxf(0.0f, r.w - line_w);
    }

    float lx = wx - (r.x + dx);
    float pen_x = 0.0f;
    uint32_t p = ls;
    while (p < le) {
        uint32_t run_end = le;
        const iui_text_span_t *sp = ev_span_at(cn->spans, cn->span_count, p, le, &run_end);
        bool rmono = base_mono || (sp != NULL && sp->monospace);
        uint8_t rwt = (sp != NULL && sp->bold) ? 3u : base_wt;
        float rfpx = iui_span_font_px(sp, fpx, base_mono);
        iui_span_pill_insets_t ins = iui_span_pill_insets(sp, p, run_end, rfpx);
        float text_x = pen_x + ins.left_outer + ins.left_inner;
        float adv = ev_measure_run_px(ctx, cn->text + p, (size_t)(run_end - p), rfpx, rmono, rwt);
        if (sp && sp->link_id != 0u) {
            float hit_l = iui_span_has_pill(sp)
                        ? (text_x - (ins.left_inner > 0.0f ? ins.left_inner : 2.0f))
                        : (text_x - 1.5f);
            float hit_r = iui_span_has_pill(sp)
                        ? (text_x + adv + (ins.right_inner > 0.0f ? ins.right_inner : 2.0f))
                        : (text_x + adv + 1.5f);
            if (lx >= hit_l && lx <= hit_r) {
                return sp->link_id;
            }
        }
        pen_x = text_x + adv + ins.right_inner + ins.right_outer;
        p = run_end;
    }
    return 0u;
}

bool iui_node_is_text_selectable(const iui_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ctx->nodes.kind[idx] != IUI_NODE_TEXT) return false;
    const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
    if (!cn || cn->non_selectable || cn->text_len == 0u) return false;
    if (cn->selectable) return true;

    /* Walk self & ancestors: interactive/tactile controls & tooltips never enter text selection */
    uint32_t cur = idx;
    while (cur != IUI_INVALID_IDX && cur < ctx->nodes.count && ctx->nodes.alive[cur]) {
        if (ctx->nodes.draggable[cur]) return false;
        const iui_node_a11y_t *a = iui_node_a11y_ro(ctx, cur);
        if (a) {
            if (a->states & IUI_A11Y_STATE_FOCUSABLE) return false;
            switch (a->role) {
                case IUI_A11Y_ROLE_BUTTON:
                case IUI_A11Y_ROLE_TAB:
                case IUI_A11Y_ROLE_CHECKBOX:
                case IUI_A11Y_ROLE_SWITCH:
                case IUI_A11Y_ROLE_RADIO:
                case IUI_A11Y_ROLE_SLIDER:
                case IUI_A11Y_ROLE_COMBOBOX:
                case IUI_A11Y_ROLE_MENUITEM:
                case IUI_A11Y_ROLE_TREEITEM:
                case IUI_A11Y_ROLE_LINK:
                case IUI_A11Y_ROLE_ALERT:
                case IUI_A11Y_ROLE_TOOLTIP:
                case IUI_A11Y_ROLE_TEXTBOX:
                case IUI_A11Y_ROLE_MENU:
                    return false;
                default:
                    break;
            }
        }
        iui_cursor_t c = (iui_cursor_t)ctx->nodes.style_hot[cur].cursor;
        if (cur != idx && (c == IUI_CURSOR_POINTER || c == IUI_CURSOR_GRAB ||
                           c == IUI_CURSOR_GRABBING || c == IUI_CURSOR_EW_RESIZE ||
                           c == IUI_CURSOR_NS_RESIZE || c == IUI_CURSOR_MOVE)) {
            return false;
        }
        cur = ctx->nodes.parent[cur];
    }
    return true;
}

static bool ev_is_word_ch(uint8_t b) {
    return b >= 0x80u || (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') || b == '_';
}

static void ev_clear_active_text_sel(iui_ctx_t *ctx) {
    if (!ctx || iui_node_is_null(ctx->active_text_sel_node)) return;
    uint32_t idx = 0u;
    if (iui_node_resolve(ctx, ctx->active_text_sel_node, &idx)) {
        iui_node_content_t *cn = iui_node_content_mut_if(ctx, idx);
        if (cn && (cn->sel_anchor != 0u || cn->sel_cursor != 0u)) {
            cn->sel_anchor = 0u;
            cn->sel_cursor = 0u;
            iui_node_mark_dirty(ctx, ctx->active_text_sel_node, IUI_DIRTY_PAINT);
        }
    }
    ctx->active_text_sel_node = IUI_NODE_NULL;
    ctx->text_sel_dragging    = false;
}

static bool iui_sb_hit_ancestor(const iui_ctx_t *ctx, iui_node_t start, float x, float y,
                                iui_node_t *out_node, bool *out_horiz, bool *out_on_thumb,
                                iui_rect_t *out_track, iui_rect_t *out_thumb) {
    iui_node_t cur = start;
    while (!iui_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (iui_node_resolve(ctx, cur, &idx)) {
            for (int axis = 0; axis < 2; axis++) {
                bool horiz = (axis == 1);
                iui_rect_t track, thumb;
                if (!iui_sb_compute_geom(ctx, idx, horiz, &track, &thumb)) continue;
                iui_rect_t hit_r = { track.x - 2.0f, track.y - 2.0f, track.w + 4.0f, track.h + 4.0f };
                if (iui_rect_contains(hit_r, x, y)) {
                    if (out_node) *out_node = cur;
                    if (out_horiz) *out_horiz = horiz;
                    if (out_track) *out_track = track;
                    if (out_thumb) *out_thumb = thumb;
                    iui_rect_t thumb_hit = { thumb.x - 2.0f, thumb.y - 2.0f, thumb.w + 4.0f, thumb.h + 4.0f };
                    if (out_on_thumb) *out_on_thumb = iui_rect_contains(thumb_hit, x, y);
                    return true;
                }
            }
        }
        cur = iui_node_parent(ctx, cur);
    }
    return false;
}

static bool iui_node_is_ancestor_or_eq(const iui_ctx_t *ctx, iui_node_t anc, iui_node_t desc) {
    iui_node_t cur = desc;
    while (!iui_node_is_null(cur)) {
        if (iui_node_eq(cur, anc)) return true;
        cur = iui_node_parent(ctx, cur);
    }
    return false;
}

static bool iui_node_can_scroll_dir(const iui_ctx_t *ctx, iui_node_t node, float wx, float wy) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return false;
    const iui_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    const iui_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    float cur_x = lo->scroll_anim_active ? lo->scroll_target_x : lo->scroll_x;
    float cur_y = lo->scroll_anim_active ? lo->scroll_target_y : lo->scroll_y;
    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
    if ((li->flags & IUI_LH_SCROLL_Y) && fabsf(wy) > 1e-4f) {
        if ((wy > 0.0f && cur_y < max_y - 0.5f) || (wy < 0.0f && cur_y > 0.5f)) return true;
    }
    if ((li->flags & IUI_LH_SCROLL_X) && fabsf(wx) > 1e-4f) {
        if ((wx > 0.0f && cur_x < max_x - 0.5f) || (wx < 0.0f && cur_x > 0.5f)) return true;
    }
    return false;
}

void iui_input_pointer_move(iui_ctx_t *ctx, iui_win_t win, float x, float y, uint64_t time_ms) {
    if (!ctx) return;
    ctx->hover_x       = x;
    ctx->hover_y       = y;
    ctx->has_hover_pos = true;

    /* Active scrollbar thumb drag (0 layout passes!) */
    if (!iui_node_is_null(ctx->sb_drag_node)) {
        uint32_t sidx = 0u;
        if (iui_node_resolve(ctx, ctx->sb_drag_node, &sidx)) {
            iui_rect_t track, thumb;
            if (iui_sb_compute_geom(ctx, sidx, ctx->sb_drag_horiz, &track, &thumb)) {
                const iui_layout_out_t *lo = &ctx->nodes.layout_out[sidx];
                if (ctx->sb_drag_horiz) {
                    float travel = track.w - thumb.w;
                    float frac = travel > 1e-3f ? iui_clampf((x - ctx->sb_drag_grab_px - track.x) / travel, 0.0f, 1.0f) : 0.0f;
                    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
                    (void)iui_scroll_apply_offset(ctx, sidx, frac * max_x, lo->scroll_y, true);
                } else {
                    float travel = track.h - thumb.h;
                    float frac = travel > 1e-3f ? iui_clampf((y - ctx->sb_drag_grab_px - track.y) / travel, 0.0f, 1.0f) : 0.0f;
                    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
                    (void)iui_scroll_apply_offset(ctx, sidx, lo->scroll_x, frac * max_y, true);
                }
            }
            return;
        }
        ctx->sb_drag_node = IUI_NODE_NULL;
    }

    iui_vec2_t local = { 0.0f, 0.0f };
    iui_node_t target = IUI_NODE_NULL;

    if (!iui_node_is_null(ctx->pointer_capture) && iui_node_is_alive(ctx, ctx->pointer_capture)) {
        target = ctx->pointer_capture;
        iui_rect_t r = iui_node_rect(ctx, target);
        local.x = x - r.x;
        local.y = y - r.y;
    } else {
        target = iui_hit_test(ctx, win, x, y, &local);
        /* Update scrollbar hover highlight (paint-only) */
        iui_node_t sbn = IUI_NODE_NULL;
        bool sbh = false;
        (void)iui_sb_hit_ancestor(ctx, target, x, y, &sbn, &sbh, NULL, NULL, NULL);
        if (!iui_node_eq(ctx->sb_hover_node, sbn) || ctx->sb_hover_horiz != sbh) {
            if (iui_node_is_alive(ctx, ctx->sb_hover_node)) {
                iui_node_mark_dirty(ctx, ctx->sb_hover_node, IUI_DIRTY_PAINT);
            }
            ctx->sb_hover_node  = sbn;
            ctx->sb_hover_horiz = sbh;
            if (iui_node_is_alive(ctx, sbn)) {
                iui_node_mark_dirty(ctx, sbn, IUI_DIRTY_PAINT);
            }
        }
    }

    iui_update_hover(ctx, win, target, x, y, time_ms);

    /* Drag-and-drop activation past 4px deadzone */
    if (ctx->drag_candidate && !ctx->drag_active && iui_node_is_alive(ctx, ctx->drag_source)) {
        float dx = x - ctx->press_x;
        float dy = y - ctx->press_y;
        if (dx * dx + dy * dy >= 16.0f) {
            ctx->drag_active = true;
            iui_ev_t dev;
            memset(&dev, 0, sizeof(dev));
            dev.win          = win;
            dev.type         = IUI_EV_DRAG_START;
            dev.target       = ctx->drag_source;
            dev.x            = x;
            dev.y            = y;
            dev.time_ms      = time_ms;
            dev.drag_source  = ctx->drag_source;
            dev.drag_type    = ctx->drag_type;
            dev.drag_payload = ctx->drag_payload;
            iui_event_dispatch(ctx, &dev);
            if (dev.prevent_default) {
                ctx->drag_active    = false;
                ctx->drag_candidate = false;
            }
        }
    }

    if (ctx->drag_active) {
        iui_vec2_t dloc = { 0, 0 };
        iui_node_t drop_hit = iui_hit_test_ex(ctx, win, x, y, ctx->drag_source, &dloc);
        ctx->drag_over = drop_hit;
        if (!iui_node_is_null(drop_hit)) {
            iui_ev_t ov;
            memset(&ov, 0, sizeof(ov));
            ov.win          = win;
            ov.type         = IUI_EV_DRAG_OVER;
            ov.target       = drop_hit;
            ov.x            = x;
            ov.y            = y;
            ov.local_x      = dloc.x;
            ov.local_y      = dloc.y;
            ov.time_ms      = time_ms;
            ov.drag_source  = ctx->drag_source;
            ov.drag_type    = ctx->drag_type;
            ov.drag_payload = ctx->drag_payload;
            iui_event_dispatch(ctx, &ov);
        }
    }

    if (ctx->text_sel_dragging && !iui_node_is_null(ctx->active_text_sel_node)) {
        uint32_t sidx = 0u;
        if (iui_node_resolve(ctx, ctx->active_text_sel_node, &sidx)) {
            iui_node_content_t *cn = iui_node_content_mut_if(ctx, sidx);
            uint32_t pos = ev_text_node_hit_offset(ctx, sidx, x, y);
            if (cn && cn->sel_cursor != pos) {
                cn->sel_cursor = pos;
                /* Paint-only update: ZERO layout passes while dragging text selection! */
                iui_node_mark_dirty(ctx, ctx->active_text_sel_node, IUI_DIRTY_PAINT);
            }
        }
    }

    if (!iui_node_is_null(target)) {
        iui_ev_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.win     = win;
        ev.type    = IUI_EV_POINTER_MOVE;
        ev.target  = target;
        ev.x       = x;
        ev.y       = y;
        ev.local_x = local.x;
        ev.local_y = local.y;
        ev.time_ms = time_ms;
        iui_event_dispatch(ctx, &ev);
    }
}

void iui_input_pointer_leave(iui_ctx_t *ctx, iui_win_t win, uint64_t time_ms) {
    if (!ctx) return;
    ctx->has_hover_pos = false;
    if (!iui_node_is_null(ctx->sb_hover_node)) {
        if (iui_node_is_alive(ctx, ctx->sb_hover_node)) {
            iui_node_mark_dirty(ctx, ctx->sb_hover_node, IUI_DIRTY_PAINT);
        }
        ctx->sb_hover_node = IUI_NODE_NULL;
    }
    iui_update_hover(ctx, win, IUI_NODE_NULL, -1.0f, -1.0f, time_ms);
}

void iui_input_pointer_down(iui_ctx_t *ctx, iui_win_t win, float x, float y, uint8_t button, uint64_t time_ms) {
    if (!ctx) return;
    iui_touch_cancel_momentum(ctx);
    if (button == IUI_MOUSE_BACK || button == IUI_MOUSE_FORWARD) {
        iui_input_nav(ctx, win, button == IUI_MOUSE_FORWARD, time_ms);
        return;
    }
    ctx->hover_x       = x;
    ctx->hover_y       = y;
    ctx->has_hover_pos = true;
    if (ctx->keyboard_mode) {
        ctx->keyboard_mode = false;
        if (iui_node_is_alive(ctx, ctx->focus_node)) {
            iui_node_mark_dirty(ctx, ctx->focus_node, IUI_DIRTY_PAINT);
        }
    }

    iui_vec2_t local = { 0.0f, 0.0f };
    iui_node_t target = iui_hit_test(ctx, win, x, y, &local);
    iui_update_hover(ctx, win, target, x, y, time_ms);

    /* Interactive scrollbar thumb drag or track jump */
    if (button == 0u) {
        iui_node_t sbn = IUI_NODE_NULL;
        bool sbh = false, on_thumb = false;
        iui_rect_t track, thumb;
        if (iui_sb_hit_ancestor(ctx, target, x, y, &sbn, &sbh, &on_thumb, &track, &thumb)) {
            uint32_t sidx = 0u;
            if (iui_node_resolve(ctx, sbn, &sidx)) {
                ctx->sb_drag_node  = sbn;
                ctx->sb_drag_horiz = sbh;
                iui_pointer_capture(ctx, sbn);
                if (on_thumb) {
                    ctx->sb_drag_grab_px = sbh ? (x - thumb.x) : (y - thumb.y);
                } else {
                    const iui_layout_out_t *lo = &ctx->nodes.layout_out[sidx];
                    if (sbh) {
                        ctx->sb_drag_grab_px = thumb.w * 0.5f;
                        float travel = track.w - thumb.w;
                        float frac = travel > 1e-3f ? iui_clampf((x - thumb.w * 0.5f - track.x) / travel, 0.0f, 1.0f) : 0.0f;
                        float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
                        (void)iui_scroll_apply_offset(ctx, sidx, frac * max_x, lo->scroll_y, true);
                    } else {
                        ctx->sb_drag_grab_px = thumb.h * 0.5f;
                        float travel = track.h - thumb.h;
                        float frac = travel > 1e-3f ? iui_clampf((y - thumb.h * 0.5f - track.y) / travel, 0.0f, 1.0f) : 0.0f;
                        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
                        (void)iui_scroll_apply_offset(ctx, sidx, lo->scroll_x, frac * max_y, true);
                    }
                }
                if (!iui_node_is_null(ctx->focus_node)) {
                    iui_focus_clear(ctx);
                }
                ctx->focus_anchor_node = !iui_node_is_null(target) ? target : sbn;
                iui_node_mark_dirty(ctx, sbn, IUI_DIRTY_PAINT);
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
    if (button == 0u && (iui_inspector_should_intercept(ctx, target) || host_intercept)) {
        ctx->press_target          = IUI_NODE_NULL;
        ctx->drag_candidate        = false;
        ctx->drag_active           = false;
        ctx->drag_source           = IUI_NODE_NULL;
        ctx->insp_suppressed_press = true;
        if (!iui_node_is_null(target)) {
            iui_ev_t ev;
            memset(&ev, 0, sizeof(ev));
            ev.win     = win;
            ev.type    = IUI_EV_POINTER_DOWN;
            ev.target  = target;
            ev.x       = x;
            ev.y       = y;
            ev.local_x = local.x;
            ev.local_y = local.y;
            ev.button  = button;
            ev.time_ms = time_ms;
            iui_event_dispatch(ctx, &ev);
        }
        return;
    }

    ctx->press_target = target;
    ctx->press_button = button;
    ctx->press_x      = x;
    ctx->press_y      = y;
    if (button == 0u) iui_mark_tactile_ancestors_paint(ctx, target);

    /* Check if target or ancestor is draggable */
    ctx->drag_candidate = false;
    ctx->drag_active    = false;
    ctx->drag_source    = IUI_NODE_NULL;
    if (button == 0u) {
        iui_node_t cur = target;
        while (!iui_node_is_null(cur)) {
            uint32_t idx = 0u;
            if (iui_node_resolve(ctx, cur, &idx) && ctx->nodes.draggable[idx]) {
                const iui_node_meta_t *m = iui_node_meta_ro(ctx, idx);
                ctx->drag_candidate = true;
                ctx->drag_source    = cur;
                ctx->drag_type      = m ? m->drag_type : 0u;
                ctx->drag_payload   = m ? m->drag_payload : NULL;
                break;
            }
            cur = iui_node_parent(ctx, cur);
        }
    }

    /* Move focus to nearest focusable ancestor on pointer down; always record DOM anchor */
    iui_node_t fcur = target;
    bool focused_any = false;
    while (!iui_node_is_null(fcur)) {
        uint32_t idx = 0u;
        if (iui_node_resolve(ctx, fcur, &idx) &&
            (iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_FOCUSABLE) &&
            !(iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_DISABLED)) {
            iui_focus_set(ctx, fcur);
            ctx->focus_anchor_node = fcur;
            focused_any = true;
            break;
        }
        fcur = iui_node_parent(ctx, fcur);
    }
    if (!focused_any) {
        if (!iui_node_is_null(ctx->focus_node)) {
            iui_focus_clear(ctx);
        }
        ctx->focus_anchor_node = target;
    }

    /* Selectable text node drag-highlight initiation (automatic for readable prose!) */
    if (button == 0u) {
        uint32_t tidx = 0u;
        iui_node_content_t *tcn = NULL;
        bool is_sel_txt = iui_node_resolve(ctx, target, &tidx) &&
                          iui_node_is_text_selectable(ctx, tidx) &&
                          (tcn = iui_node_content_mut_if(ctx, tidx)) != NULL;
        if (!is_sel_txt) {
            ev_clear_active_text_sel(ctx);
        } else {
            if (!iui_node_eq(ctx->active_text_sel_node, target)) {
                ev_clear_active_text_sel(ctx);
            }
            uint32_t pos = ev_text_node_hit_offset(ctx, tidx, x, y);
            tcn->sel_anchor = pos;
            tcn->sel_cursor = pos;
            ctx->active_text_sel_node = target;
            ctx->text_sel_dragging    = true;
            iui_pointer_capture(ctx, target);
            iui_node_mark_dirty(ctx, target, IUI_DIRTY_PAINT);
        }
    }

    if (!iui_node_is_null(target)) {
        iui_ev_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.win     = win;
        ev.type    = IUI_EV_POINTER_DOWN;
        ev.target  = target;
        ev.x       = x;
        ev.y       = y;
        ev.local_x = local.x;
        ev.local_y = local.y;
        ev.button  = button;
        ev.time_ms = time_ms;
        iui_event_dispatch(ctx, &ev);
    }
}

void iui_input_pointer_up(iui_ctx_t *ctx, iui_win_t win, float x, float y, uint8_t button, uint64_t time_ms) {
    if (!ctx) return;
    if (button == IUI_MOUSE_BACK || button == IUI_MOUSE_FORWARD) return;
    ctx->hover_x       = x;
    ctx->hover_y       = y;
    ctx->has_hover_pos = true;

    if (!iui_node_is_null(ctx->sb_drag_node)) {
        iui_node_t prev = ctx->sb_drag_node;
        ctx->sb_drag_node = IUI_NODE_NULL;
        if (iui_node_eq(ctx->pointer_capture, prev)) ctx->pointer_capture = IUI_NODE_NULL;
        if (iui_node_is_alive(ctx, prev)) iui_node_mark_dirty(ctx, prev, IUI_DIRTY_PAINT);
        ctx->press_target = IUI_NODE_NULL;
        return;
    }

    if (button == 0u && ctx->insp_suppressed_press) {
        ctx->insp_suppressed_press = false;
        ctx->press_target          = IUI_NODE_NULL;
        return;
    }

    iui_vec2_t local = { 0.0f, 0.0f };
    iui_node_t hit = iui_hit_test(ctx, win, x, y, &local);
    iui_node_t target = (!iui_node_is_null(ctx->pointer_capture) && iui_node_is_alive(ctx, ctx->pointer_capture))
                      ? ctx->pointer_capture : hit;

    if (ctx->drag_active) {
        iui_vec2_t dloc = { 0, 0 };
        iui_node_t drop_hit = iui_hit_test_ex(ctx, win, x, y, ctx->drag_source, &dloc);
        bool accepted = false;
        if (!iui_node_is_null(drop_hit)) {
            iui_ev_t drop_ev;
            memset(&drop_ev, 0, sizeof(drop_ev));
            drop_ev.win          = win;
            drop_ev.type         = IUI_EV_DROP;
            drop_ev.target       = drop_hit;
            drop_ev.x            = x;
            drop_ev.y            = y;
            drop_ev.local_x      = dloc.x;
            drop_ev.local_y      = dloc.y;
            drop_ev.time_ms      = time_ms;
            drop_ev.drag_source  = ctx->drag_source;
            drop_ev.drag_type    = ctx->drag_type;
            drop_ev.drag_payload = ctx->drag_payload;
            iui_event_dispatch(ctx, &drop_ev);
            accepted = drop_ev.drop_accepted;
        }
        if (iui_node_is_alive(ctx, ctx->drag_source)) {
            iui_ev_t end_ev;
            memset(&end_ev, 0, sizeof(end_ev));
            end_ev.win           = win;
            end_ev.type          = IUI_EV_DRAG_END;
            end_ev.target        = ctx->drag_source;
            end_ev.x             = x;
            end_ev.y             = y;
            end_ev.time_ms       = time_ms;
            end_ev.drag_source   = ctx->drag_source;
            end_ev.drag_type     = ctx->drag_type;
            end_ev.drag_payload  = ctx->drag_payload;
            end_ev.drop_accepted = accepted;
            iui_event_dispatch(ctx, &end_ev);
        }
        ctx->drag_active    = false;
        ctx->drag_candidate = false;
        ctx->drag_source    = IUI_NODE_NULL;
        ctx->drag_over      = IUI_NODE_NULL;
        iui_mark_tactile_ancestors_paint(ctx, ctx->press_target);
        ctx->press_target   = IUI_NODE_NULL;
        return;
    }
    ctx->drag_candidate = false;

    if (ctx->text_sel_dragging) {
        ctx->text_sel_dragging = false;
        if (iui_node_eq(ctx->pointer_capture, ctx->active_text_sel_node)) {
            ctx->pointer_capture = IUI_NODE_NULL;
        }
    }

    if (!iui_node_is_null(target)) {
        iui_ev_t up;
        memset(&up, 0, sizeof(up));
        up.win     = win;
        up.type    = IUI_EV_POINTER_UP;
        up.target  = target;
        up.x       = x;
        up.y       = y;
        up.local_x = local.x;
        up.local_y = local.y;
        up.button  = button;
        up.time_ms = time_ms;
        iui_event_dispatch(ctx, &up);
    }

    /* Click / Double-click / Triple-click detection */
    if (!iui_node_is_null(hit) && !iui_node_is_null(ctx->press_target) && button == ctx->press_button) {
        /* Common ancestor or same target click */
        iui_node_t click_target = iui_node_eq(hit, ctx->press_target) ? hit : IUI_NODE_NULL;
        if (iui_node_is_null(click_target)) {
            /* Find lowest common ancestor */
            iui_node_t a = hit;
            while (!iui_node_is_null(a) && iui_node_is_null(click_target)) {
                iui_node_t b = ctx->press_target;
                while (!iui_node_is_null(b)) {
                    if (iui_node_eq(a, b)) { click_target = a; break; }
                    b = iui_node_parent(ctx, b);
                }
                a = iui_node_parent(ctx, a);
            }
        }
        if (!iui_node_is_null(click_target)) {
            float ddx = x - ctx->last_click_x;
            float ddy = y - ctx->last_click_y;
            bool within_multi = iui_node_eq(click_target, ctx->last_click_target) &&
                                (time_ms >= ctx->last_click_ms) &&
                                (time_ms - ctx->last_click_ms <= 400u) &&
                                (ddx * ddx + ddy * ddy <= 36.0f);
            ctx->click_streak      = within_multi ? (uint8_t)(ctx->click_streak + 1u) : 1u;
            ctx->last_click_target = click_target;
            ctx->last_click_ms     = time_ms;
            ctx->last_click_x      = x;
            ctx->last_click_y      = y;

            iui_ev_t clk;
            memset(&clk, 0, sizeof(clk));
            clk.win         = win;
            clk.type        = IUI_EV_CLICK;
            clk.target      = click_target;
            clk.x           = x;
            clk.y           = y;
            clk.local_x     = local.x;
            clk.local_y     = local.y;
            clk.button      = button;
            clk.click_count = ctx->click_streak;
            clk.time_ms     = time_ms;
            iui_event_dispatch(ctx, &clk);

            /* Inline rich-text clickable span activation (left-click without drag selection) */
            if (button == 0u && !clk.prevent_default && ctx->click_streak == 1u) {
                uint32_t cidx = 0u;
                if (iui_node_resolve(ctx, click_target, &cidx) &&
                    ctx->nodes.kind[cidx] == IUI_NODE_TEXT) {
                    const iui_node_content_t *cn = iui_node_content_ro(ctx, cidx);
                    if (cn) {
                        bool has_drag_sel = iui_node_is_text_selectable(ctx, cidx) &&
                                            (cn->sel_anchor != cn->sel_cursor);
                        if (!has_drag_sel && cn->span_click_fn && cn->span_count > 0u) {
                            uint32_t lid = iui_text_hit_span_link(ctx, cidx, x, y);
                            if (lid != 0u && iui_text_hit_span_link(ctx, cidx, ctx->press_x, ctx->press_y) == lid) {
                                iui_span_click_fn fn = cn->span_click_fn;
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
                iui_node_content_t *cn = NULL;
                if (iui_node_resolve(ctx, click_target, &cidx) &&
                    iui_node_is_text_selectable(ctx, cidx) &&
                    (cn = iui_node_content_mut_if(ctx, cidx)) != NULL &&
                    cn->text_len > 0u) {
                    uint32_t pos = ev_text_node_hit_offset(ctx, cidx, x, y);
                    if (pos >= cn->text_len) pos = cn->text_len - 1u;
                    if (cn->text[pos] == '\n' && pos > 0u) pos--;
                    bool w = ev_is_word_ch((uint8_t)cn->text[pos]);
                    uint32_t lo = pos, hi = pos + 1u;
                    while (lo > 0u && ev_is_word_ch((uint8_t)cn->text[lo - 1u]) == w && cn->text[lo - 1u] != '\n') lo--;
                    while (hi < cn->text_len && ev_is_word_ch((uint8_t)cn->text[hi]) == w && cn->text[hi] != '\n') hi++;
                    iui_node_set_text_selection(ctx, click_target, lo, hi);
                }
                clk.type = IUI_EV_DBLCLICK;
                clk.stop_propagation = false;
                clk.prevent_default  = false;
                iui_event_dispatch(ctx, &clk);
            } else if (ctx->click_streak >= 3u) {
                uint32_t cidx = 0u;
                const iui_node_content_t *cn = NULL;
                if (iui_node_resolve(ctx, click_target, &cidx) &&
                    iui_node_is_text_selectable(ctx, cidx) &&
                    (cn = iui_node_content_ro(ctx, cidx)) != NULL) {
                    iui_node_set_text_selection(ctx, click_target, 0u, cn->text_len);
                }
                clk.type = IUI_EV_TRIPLECLICK;
                clk.stop_propagation = false;
                clk.prevent_default  = false;
                iui_event_dispatch(ctx, &clk);
            }
        }
    }

    if (!iui_node_is_null(ctx->press_target)) {
        iui_mark_tactile_ancestors_paint(ctx, ctx->press_target);
    }
    ctx->press_target = IUI_NODE_NULL;
}

static bool iui_wheel_dispatch_internal(iui_ctx_t *ctx, iui_win_t win, float x, float y,
                                        float wx, float wy, bool smooth, uint64_t time_ms,
                                        bool is_touch_source) {
    if (!ctx) return false;
    if (!is_touch_source) {
        iui_touch_cancel_momentum(ctx);
    }
    iui_vec2_t local = { 0.0f, 0.0f };
    iui_node_t target = iui_hit_test(ctx, win, x, y, &local);
    if (iui_node_is_null(target)) return false;

    /* Anti-scroll-hijack latching (220ms window) */
    if (!iui_node_is_null(ctx->last_wheel_node) &&
        iui_node_is_alive(ctx, ctx->last_wheel_node) &&
        time_ms >= ctx->last_wheel_ms &&
        (time_ms - ctx->last_wheel_ms) <= 220u &&
        iui_node_is_ancestor_or_eq(ctx, ctx->last_wheel_node, target) &&
        iui_node_can_scroll_dir(ctx, ctx->last_wheel_node, wx, wy)) {
        bool moved = smooth
                   ? iui_scroll_by_smooth(ctx, ctx->last_wheel_node, wx, wy)
                   : iui_scroll_by(ctx, ctx->last_wheel_node, wx, wy);
        if (moved) {
            ctx->last_wheel_ms = time_ms;
            return true;
        }
    }

    iui_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win     = win;
    ev.type    = IUI_EV_WHEEL;
    ev.target  = target;
    ev.x       = x;
    ev.y       = y;
    ev.local_x = local.x;
    ev.local_y = local.y;
    ev.wheel_x = wx;
    ev.wheel_y = wy;
    ev.time_ms = time_ms;
    bool prevented = iui_event_dispatch(ctx, &ev);
    if (prevented) return true;

    /* Default wheel bubbling: scroll nearest scrollable ancestor that can consume delta */
    iui_node_t cur = target;
    while (!iui_node_is_null(cur)) {
        bool moved = smooth
                   ? iui_scroll_by_smooth(ctx, cur, wx, wy)
                   : iui_scroll_by(ctx, cur, wx, wy);
        if (moved) {
            ctx->last_wheel_node = cur;
            ctx->last_wheel_ms   = time_ms;
            return true;
        }
        cur = iui_node_parent(ctx, cur);
    }
    return false;
}

void iui_input_wheel_ex(iui_ctx_t *ctx, iui_win_t win, float x, float y,
                        float wx, float wy, bool smooth, uint64_t time_ms) {
    (void)iui_wheel_dispatch_internal(ctx, win, x, y, wx, wy, smooth, time_ms, false);
}

void iui_input_wheel(iui_ctx_t *ctx, iui_win_t win, float x, float y,
                     float wx, float wy, uint64_t time_ms) {
    iui_input_wheel_ex(ctx, win, x, y, wx, wy, false, time_ms);
}

/* ==================== Single-Touch Drag, Tap Discrimination & Inertial Momentum ==================== */

#define IUI_TOUCH_MAX_SAMPLES       12u
#define IUI_TOUCH_TAP_SLOP_PX       8.0f
#define IUI_TOUCH_AXIS_LOCK_RATIO   1.5f
#define IUI_TOUCH_MOM_STOP_SPEED    40.0f
#define IUI_TOUCH_FLING_MIN_SPEED   80.0f
#define IUI_TOUCH_FLING_MAX_SPEED   4500.0f
#define IUI_TOUCH_MOM_MIN_SPEED     25.0f
#define IUI_TOUCH_MOM_TAU_SEC       0.34f
#define IUI_TOUCH_SAMPLE_WINDOW_MS  100u
#define IUI_TOUCH_STALE_RELEASE_MS  80u
#define IUI_TOUCH_MIN_FLING_DT_MS   8u

static inline float iui_touch_hypot(float x, float y) {
    return sqrtf(x * x + y * y);
}

static void iui_touch_push_sample(iui_ctx_t *ctx, float x, float y, uint64_t time_ms) {
    ctx->touch_samples[ctx->touch_sample_head].x       = x;
    ctx->touch_samples[ctx->touch_sample_head].y       = y;
    ctx->touch_samples[ctx->touch_sample_head].time_ms = time_ms;
    ctx->touch_sample_head = (uint8_t)((ctx->touch_sample_head + 1u) % IUI_TOUCH_MAX_SAMPLES);
    if (ctx->touch_sample_count < IUI_TOUCH_MAX_SAMPLES) {
        ctx->touch_sample_count++;
    }
}

void iui_touch_cancel_momentum(iui_ctx_t *ctx) {
    if (!ctx) return;
    ctx->touch_mom_active = false;
    ctx->touch_mom_win    = IUI_WIN_NULL;
    ctx->touch_mom_vx     = 0.0f;
    ctx->touch_mom_vy     = 0.0f;
}

void iui_input_touch_down(iui_ctx_t *ctx, iui_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms) {
    if (!ctx) return;
    if (ctx->touch_active) return; /* ignore secondary touches cleanly */

    bool stopped_mom = false;
    if (ctx->touch_mom_active) {
        if (iui_touch_hypot(ctx->touch_mom_vx, ctx->touch_mom_vy) > IUI_TOUCH_MOM_STOP_SPEED) {
            stopped_mom = true;
        }
        iui_touch_cancel_momentum(ctx);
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
    ctx->touch_sample_head      = 0u;
    ctx->touch_sample_count     = 0u;
    iui_touch_push_sample(ctx, x, y, time_ms);
}

void iui_input_touch_move(iui_ctx_t *ctx, iui_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms) {
    if (!ctx || !ctx->touch_active || touch_id != ctx->touch_id) return;
    iui_win_t use_win = !iui_win_is_null(win) ? win : ctx->touch_win;

    if (!ctx->touch_is_scrolling) {
        float dx_total = x - ctx->touch_start_x;
        float dy_total = y - ctx->touch_start_y;
        if (iui_touch_hypot(dx_total, dy_total) >= IUI_TOUCH_TAP_SLOP_PX) {
            ctx->touch_is_scrolling = true;
            float ax = fabsf(dx_total);
            float ay = fabsf(dy_total);
            if (ay > ax * IUI_TOUCH_AXIS_LOCK_RATIO) {
                ctx->touch_axis_lock = 2u; /* vertical lock */
            } else if (ax > ay * IUI_TOUCH_AXIS_LOCK_RATIO) {
                ctx->touch_axis_lock = 1u; /* horizontal lock */
            } else {
                ctx->touch_axis_lock = 0u; /* unlocked diagonal */
            }
            iui_input_pointer_leave(ctx, use_win, time_ms);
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
            (void)iui_wheel_dispatch_internal(ctx, use_win, x, y, step_x, step_y, false, time_ms, true);
        }
    }

    ctx->touch_last_ms = time_ms;
    iui_touch_push_sample(ctx, x, y, time_ms);
}

void iui_input_touch_up(iui_ctx_t *ctx, iui_win_t win, int32_t touch_id, float x, float y, uint64_t time_ms) {
    if (!ctx || !ctx->touch_active || touch_id != ctx->touch_id) return;
    iui_win_t use_win = !iui_win_is_null(win) ? win : ctx->touch_win;

    bool     was_scrolling = ctx->touch_is_scrolling;
    bool     stopped_mom   = ctx->touch_stopped_momentum;
    uint8_t  axis_lock     = ctx->touch_axis_lock;
    uint64_t last_ms       = ctx->touch_last_ms;

    ctx->touch_active           = false;
    ctx->touch_is_scrolling     = false;
    ctx->touch_stopped_momentum = false;

    if (!was_scrolling) {
        if (!stopped_mom) {
            iui_input_pointer_move(ctx, use_win, x, y, time_ms);
            iui_input_pointer_down(ctx, use_win, x, y, IUI_MOUSE_LEFT, time_ms);
            iui_input_pointer_up(ctx, use_win, x, y, IUI_MOUSE_LEFT, time_ms);
        }
        return;
    }

    /* Multi-sample rolling velocity fling estimation */
    if (ctx->touch_sample_count >= 2u &&
        time_ms >= last_ms &&
        (time_ms - last_ms) <= IUI_TOUCH_STALE_RELEASE_MS) {
        uint32_t latest_idx = (uint32_t)((ctx->touch_sample_head + IUI_TOUCH_MAX_SAMPLES - 1u) % IUI_TOUCH_MAX_SAMPLES);
        uint32_t start_idx  = (uint32_t)((ctx->touch_sample_head + IUI_TOUCH_MAX_SAMPLES - ctx->touch_sample_count) % IUI_TOUCH_MAX_SAMPLES);
        const iui_touch_sample_t *latest = &ctx->touch_samples[latest_idx];
        const iui_touch_sample_t *oldest = NULL;
        for (uint8_t i = 0u; i < ctx->touch_sample_count; i++) {
            uint32_t idx = (start_idx + (uint32_t)i) % IUI_TOUCH_MAX_SAMPLES;
            const iui_touch_sample_t *s = &ctx->touch_samples[idx];
            if (time_ms >= s->time_ms && (time_ms - s->time_ms) <= IUI_TOUCH_SAMPLE_WINDOW_MS) {
                oldest = s;
                break;
            }
        }
        if (oldest && latest->time_ms >= oldest->time_ms) {
            uint64_t dt_ms = latest->time_ms - oldest->time_ms;
            if (dt_ms >= IUI_TOUCH_MIN_FLING_DT_MS) {
                float vx = ((oldest->x - latest->x) / (float)dt_ms) * 1000.0f;
                float vy = ((oldest->y - latest->y) / (float)dt_ms) * 1000.0f;
                if (axis_lock == 2u) vx = 0.0f;
                else if (axis_lock == 1u) vy = 0.0f;
                float spd = iui_touch_hypot(vx, vy);
                if (spd > IUI_TOUCH_FLING_MAX_SPEED) {
                    float scale = IUI_TOUCH_FLING_MAX_SPEED / spd;
                    vx *= scale;
                    vy *= scale;
                    spd = IUI_TOUCH_FLING_MAX_SPEED;
                }
                if (!ctx->calm_motion && spd >= IUI_TOUCH_FLING_MIN_SPEED) {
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
}

void iui_input_touch_cancel(iui_ctx_t *ctx, iui_win_t win, int32_t touch_id, uint64_t time_ms) {
    (void)win; (void)time_ms;
    if (!ctx) return;
    if (ctx->touch_active && touch_id >= 0 && touch_id != ctx->touch_id) return;
    ctx->touch_active           = false;
    ctx->touch_is_scrolling     = false;
    ctx->touch_axis_lock        = 0u;
    ctx->touch_stopped_momentum = false;
    ctx->touch_sample_head      = 0u;
    ctx->touch_sample_count     = 0u;
    iui_touch_cancel_momentum(ctx);
}

bool iui_touch_momentum_tick(iui_ctx_t *ctx, float dt_sec) {
    if (!ctx || !ctx->touch_mom_active) return false;
    if (ctx->calm_motion || !iui_win_resolve(ctx, ctx->touch_mom_win, NULL)) {
        iui_touch_cancel_momentum(ctx);
        return false;
    }
    if (!isfinite(dt_sec) || dt_sec < (1.0f / 240.0f)) dt_sec = 1.0f / 240.0f;
    if (dt_sec > 0.05f) dt_sec = 0.05f;

    float dx = ctx->touch_mom_vx * dt_sec;
    float dy = ctx->touch_mom_vy * dt_sec;
    uint64_t step_ms = ctx->last_wheel_ms + (uint64_t)(dt_sec * 1000.0f);
    bool moved = iui_wheel_dispatch_internal(ctx, ctx->touch_mom_win,
                                             ctx->touch_mom_x, ctx->touch_mom_y,
                                             dx, dy, false, step_ms, true);
    if (!moved) {
        iui_touch_cancel_momentum(ctx);
        return false;
    }

    float decay = expf(-dt_sec / IUI_TOUCH_MOM_TAU_SEC);
    ctx->touch_mom_vx *= decay;
    ctx->touch_mom_vy *= decay;
    if (!isfinite(ctx->touch_mom_vx) || !isfinite(ctx->touch_mom_vy) ||
        iui_touch_hypot(ctx->touch_mom_vx, ctx->touch_mom_vy) < IUI_TOUCH_MOM_MIN_SPEED) {
        iui_touch_cancel_momentum(ctx);
        return false;
    }
    return true;
}

void iui_input_key(iui_ctx_t *ctx, iui_win_t win, uint32_t key, uint32_t mods,
                   bool pressed, uint64_t time_ms) {
    if (!ctx) return;
    ctx->key_entered_kb_mode = false;
    if (pressed && (key == IUI_KEY_TAB || key == IUI_KEY_UP || key == IUI_KEY_DOWN ||
                    ((key == IUI_KEY_LEFT || key == IUI_KEY_RIGHT) && (mods & IUI_MOD_ALT) == 0u) ||
                    key == IUI_KEY_HOME || key == IUI_KEY_END ||
                    key == IUI_KEY_PAGE_UP || key == IUI_KEY_PAGE_DOWN ||
                    key == IUI_KEY_ESCAPE ||
                    ((key == IUI_KEY_ENTER || key == IUI_KEY_SPACE) && !iui_focus_is_text_input(ctx)))) {
        bool was_kb = ctx->keyboard_mode;
        iui_focus_enter_keyboard_mode(ctx);
        ctx->key_entered_kb_mode = !was_kb;
    }

    iui_node_t target = iui_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : iui_win_root(ctx, win);
    if (iui_node_is_null(target)) {
        ctx->key_entered_kb_mode = false;
        return;
    }

    iui_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win     = win;
    ev.type    = pressed ? IUI_EV_KEY_DOWN : IUI_EV_KEY_UP;
    ev.target  = target;
    ev.key     = key;
    ev.mods    = mods;
    ev.time_ms = time_ms;
    bool prevented = iui_event_dispatch(ctx, &ev);

    if (pressed && !prevented) {
        if ((mods & IUI_MOD_CTRL) != 0u && iui_node_is_alive(ctx, ctx->active_text_sel_node)) {
            uint32_t ch = (key >= IUI_KEY_CHAR) ? (key - IUI_KEY_CHAR) : 0u;
            if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
            if (ch == 'c') {
                iui_str_buf_t sb;
                iui_str_buf_init(&sb, ctx->alloc);
                if (iui_node_get_selected_text(ctx, ctx->active_text_sel_node, &sb) && sb.len > 0u) {
                    iui_clipboard_set(ctx, sb.data, sb.len);
                }
                iui_str_buf_free(&sb);
                ctx->key_entered_kb_mode = false;
                return;
            } else if (ch == 'a' && !iui_focus_is_text_input(ctx)) {
                uint32_t sidx = 0u;
                if (iui_node_resolve(ctx, ctx->active_text_sel_node, &sidx)) {
                    const iui_node_content_t *cn = iui_node_content_ro(ctx, sidx);
                    if (cn) iui_node_set_text_selection(ctx, ctx->active_text_sel_node, 0u, cn->text_len);
                }
                ctx->key_entered_kb_mode = false;
                return;
            }
        }
        if ((mods & IUI_MOD_ALT) != 0u && (mods & (IUI_MOD_CTRL | IUI_MOD_SHIFT | IUI_MOD_SUPER)) == 0u &&
            (key == IUI_KEY_LEFT || key == IUI_KEY_RIGHT)) {
            iui_input_nav(ctx, win, key == IUI_KEY_RIGHT, time_ms);
            ctx->key_entered_kb_mode = false;
            return;
        }
        if (key == IUI_KEY_TAB) {
            if (mods & IUI_MOD_SHIFT) iui_focus_prev(ctx, win);
            else                      iui_focus_next(ctx, win);
        } else if ((key == IUI_KEY_ENTER || key == IUI_KEY_SPACE) &&
                   iui_node_is_alive(ctx, ctx->focus_node)) {
            /* Standard WCAG 2.1.1 keyboard activation for focused button/tab/switch/radio/combobox */
            uint32_t fidx = 0u;
            if (iui_node_resolve(ctx, ctx->focus_node, &fidx)) {
                iui_a11y_role_t role = iui_node_a11y_role(ctx, fidx);
                if (role == IUI_A11Y_ROLE_BUTTON || role == IUI_A11Y_ROLE_TAB ||
                    role == IUI_A11Y_ROLE_SWITCH || role == IUI_A11Y_ROLE_CHECKBOX ||
                    role == IUI_A11Y_ROLE_RADIO  || role == IUI_A11Y_ROLE_COMBOBOX ||
                    role == IUI_A11Y_ROLE_MENUITEM || role == IUI_A11Y_ROLE_LINK) {
                    iui_ev_t clk;
                    memset(&clk, 0, sizeof(clk));
                    clk.win         = win;
                    clk.type        = IUI_EV_CLICK;
                    clk.target      = ctx->focus_node;
                    clk.click_count = 1u;
                    clk.time_ms     = time_ms;
                    iui_event_dispatch(ctx, &clk);
                }
            }
        }
    }
    ctx->key_entered_kb_mode = false;
}

void iui_input_text(iui_ctx_t *ctx, iui_win_t win, const char *utf8_text, uint64_t time_ms) {
    if (!ctx || !utf8_text || !*utf8_text) return;
    iui_node_t target = iui_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : iui_win_root(ctx, win);
    if (iui_node_is_null(target)) return;

    iui_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win     = win;
    ev.type    = IUI_EV_TEXT_INPUT;
    ev.target  = target;
    ev.time_ms = time_ms;
    size_t len = strlen(utf8_text);
    if (len >= sizeof(ev.text)) len = sizeof(ev.text) - 1u;
    memcpy(ev.text, utf8_text, len);
    ev.text[len] = '\0';
    iui_event_dispatch(ctx, &ev);
}

void iui_input_ime_preedit(iui_ctx_t *ctx, iui_win_t win, const char *utf8_preedit,
                           uint32_t cursor_byte, uint64_t time_ms) {
    if (!ctx) return;
    iui_node_t target = iui_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : iui_win_root(ctx, win);
    if (iui_node_is_null(target)) return;

    iui_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win        = win;
    ev.type       = IUI_EV_IME_PREEDIT;
    ev.target     = target;
    ev.time_ms    = time_ms;
    ev.ime_cursor = cursor_byte;
    if (utf8_preedit && utf8_preedit[0]) {
        size_t len = strlen(utf8_preedit);
        if (len >= sizeof(ev.ime_preedit)) len = sizeof(ev.ime_preedit) - 1u;
        memcpy(ev.ime_preedit, utf8_preedit, len);
        ev.ime_preedit[len] = '\0';
    }
    iui_event_dispatch(ctx, &ev);
}

void iui_input_nav(iui_ctx_t *ctx, iui_win_t win, bool forward, uint64_t time_ms) {
    if (!ctx) return;
    iui_node_t target = iui_node_is_alive(ctx, ctx->focus_node)
                      ? ctx->focus_node : iui_win_root(ctx, win);
    if (iui_node_is_null(target)) return;

    iui_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win     = win;
    ev.type    = forward ? IUI_EV_NAV_FORWARD : IUI_EV_NAV_BACK;
    ev.target  = target;
    ev.time_ms = time_ms;
    iui_event_dispatch(ctx, &ev);
}

void iui_clipboard_set(iui_ctx_t *ctx, const char *utf8, size_t len) {
    if (!ctx || !utf8) return;
    iui_str_buf_set(&ctx->clipboard_buf, utf8, len);
    if (ctx->has_backend && ctx->backend.clipboard_set) {
        (void)ctx->backend.clipboard_set(ctx->backend.ud, utf8, len);
    }
}

bool iui_clipboard_get(iui_ctx_t *ctx, iui_str_buf_t *out) {
    if (!ctx || !out) return false;
    if (ctx->has_backend && ctx->backend.clipboard_get) {
        if (ctx->backend.clipboard_get(ctx->backend.ud, out) && out->len > 0u) {
            return true;
        }
    }
    if (ctx->clipboard_buf.len > 0u) {
        return iui_str_buf_set(out, ctx->clipboard_buf.data, ctx->clipboard_buf.len);
    }
    return false;
}

/* ==================== Pointer Capture, Hover & Drag API ==================== */

void iui_pointer_capture(iui_ctx_t *ctx, iui_node_t node) {
    if (ctx && iui_node_is_alive(ctx, node)) ctx->pointer_capture = node;
}

void iui_pointer_release(iui_ctx_t *ctx) {
    if (ctx) ctx->pointer_capture = IUI_NODE_NULL;
}

iui_node_t iui_pointer_captured_node(const iui_ctx_t *ctx) {
    return ctx ? ctx->pointer_capture : IUI_NODE_NULL;
}

iui_node_t iui_hovered_node(const iui_ctx_t *ctx) {
    if (!ctx || ctx->hover_chain_len == 0u) return IUI_NODE_NULL;
    return ctx->hover_chain[ctx->hover_chain_len - 1u];
}

iui_cursor_t iui_node_effective_cursor(const iui_ctx_t *ctx, iui_node_t node) {
    if (!ctx) return IUI_CURSOR_DEFAULT;
    bool first = true;
    iui_node_t cur = node;
    while (!iui_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (!iui_node_resolve(ctx, cur, &idx)) break;
        iui_cursor_t c = (iui_cursor_t)ctx->nodes.style_hot[idx].cursor;
        if (c != IUI_CURSOR_INHERIT) return c;
        if (first && iui_node_is_text_selectable(ctx, idx)) {
            return IUI_CURSOR_TEXT;
        }
        first = false;
        cur = iui_node_parent(ctx, cur);
    }
    return IUI_CURSOR_DEFAULT;
}

iui_cursor_t iui_effective_cursor(const iui_ctx_t *ctx) {
    if (!ctx) return IUI_CURSOR_DEFAULT;
    if (ctx->drag_active) return IUI_CURSOR_GRABBING;
    if (!iui_node_is_null(ctx->sb_drag_node) && iui_node_is_alive(ctx, ctx->sb_drag_node)) {
        return IUI_CURSOR_GRABBING;
    }
    iui_node_t hov = iui_hovered_node(ctx);
    if (iui_inspector_should_intercept(ctx, hov)) {
        return IUI_CURSOR_CROSSHAIR;
    }
    if (ctx->pointer_intercept_fn) {
        iui_cursor_t ov_cur = IUI_CURSOR_CROSSHAIR;
        if (ctx->pointer_intercept_fn(ctx, hov, &ov_cur, ctx->pointer_intercept_ud)) {
            return ov_cur;
        }
    }
    if (!iui_node_is_null(ctx->sb_hover_node) && iui_node_is_alive(ctx, ctx->sb_hover_node)) {
        return IUI_CURSOR_POINTER;
    }
    if (!iui_node_is_null(ctx->pointer_capture) && iui_node_is_alive(ctx, ctx->pointer_capture)) {
        return iui_node_effective_cursor(ctx, ctx->pointer_capture);
    }
    if (ctx->has_hover_pos && !ctx->text_sel_dragging && !iui_node_is_null(hov)) {
        uint32_t hidx = 0u;
        if (iui_node_resolve(ctx, hov, &hidx) &&
            ctx->nodes.kind[hidx] == IUI_NODE_TEXT) {
            const iui_node_content_t *hcn = iui_node_content_ro(ctx, hidx);
            if (hcn && hcn->span_count > 0u &&
                iui_text_hit_span_link(ctx, hidx, ctx->hover_x, ctx->hover_y) != 0u) {
                return IUI_CURSOR_POINTER;
            }
        }
    }
    return iui_node_effective_cursor(ctx, hov);
}

void iui_ctx_set_pointer_intercept(iui_ctx_t *ctx, iui_pointer_intercept_fn fn, void *ud) {
    if (!ctx) return;
    ctx->pointer_intercept_fn = fn;
    ctx->pointer_intercept_ud = ud;
}

void iui_node_set_draggable(iui_ctx_t *ctx, iui_node_t node, bool draggable,
                            uint64_t drag_type, void *payload) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.draggable[idx] = draggable ? 1u : 0u;
    if (draggable || drag_type != 0u || payload != NULL) {
        iui_node_meta_t *m = iui_node_meta_ensure(ctx, idx);
        if (m) {
            m->drag_type    = drag_type;
            m->drag_payload = payload;
        }
    }
}

bool iui_is_dragging(const iui_ctx_t *ctx) {
    return ctx ? ctx->drag_active : false;
}

/* ==================== Focus Manager & Modal Focus Traps ==================== */

void iui_focus_enter_keyboard_mode(iui_ctx_t *ctx) {
    if (!ctx) return;
    bool was_kb = ctx->keyboard_mode;
    ctx->keyboard_mode = true;
    if (!was_kb && iui_node_is_alive(ctx, ctx->focus_node)) {
        (void)iui_node_scroll_into_view(ctx, ctx->focus_node, NULL);
        iui_node_mark_dirty(ctx, ctx->focus_node, IUI_DIRTY_PAINT);
    }
}

bool iui_node_is_effectively_visible(const iui_ctx_t *ctx, iui_node_t node) {
    if (!ctx || iui_node_is_null(node)) return false;
    iui_node_t cur = node;
    while (!iui_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (!iui_node_resolve(ctx, cur, &idx)) return false;
        if (iui_node_is_display_hidden(ctx, idx)) return false;
        if ((iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_HIDDEN) != 0u) return false;
        if (ctx->nodes.style_hot[idx].opacity <= 0.001f) return false;
        cur = iui_node_parent(ctx, cur);
    }
    return true;
}

void iui_focus_set(iui_ctx_t *ctx, iui_node_t node) {
    if (!ctx) return;
    if (iui_node_eq(ctx->focus_node, node)) {
        if (!iui_node_is_null(node) && iui_node_is_alive(ctx, node)) {
            ctx->focus_anchor_node = node;
            if (ctx->keyboard_mode) {
                (void)iui_node_scroll_into_view(ctx, node, NULL);
                iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
            }
        }
        return;
    }

    iui_node_t prev = ctx->focus_node;
    iui_node_t next = iui_node_is_alive(ctx, node) ? node : IUI_NODE_NULL;
    /* Update focus_node BEFORE dispatching BLUR so blur listeners see iui_focus_get() != prev! */
    ctx->focus_node = next;
    if (!iui_node_is_null(next)) {
        ctx->focus_anchor_node = next;
    }

    if (iui_node_is_alive(ctx, prev)) {
        iui_a11y_set_states(ctx, prev, IUI_A11Y_STATE_FOCUSED, false);
        iui_node_mark_dirty(ctx, prev, IUI_DIRTY_PAINT);
        iui_ev_t bl;
        memset(&bl, 0, sizeof(bl));
        bl.type   = IUI_EV_BLUR;
        bl.target = prev;
        iui_event_dispatch(ctx, &bl);
    }

    if (iui_node_eq(ctx->focus_node, next) && !iui_node_is_null(next) && iui_node_is_alive(ctx, next)) {
        uint32_t idx = 0u;
        iui_node_resolve(ctx, next, &idx);
        iui_a11y_set_states(ctx, next, IUI_A11Y_STATE_FOCUSED, true);
        iui_a11y_push_change(ctx, IUI_A11Y_CHG_FOCUS, next,
                             iui_node_parent(ctx, next),
                             iui_node_a11y_role(ctx, idx), iui_node_a11y_states(ctx, idx));
        if (ctx->keyboard_mode) {
            (void)iui_node_scroll_into_view(ctx, next, NULL);
        }
        iui_node_mark_dirty(ctx, next, IUI_DIRTY_PAINT);

        iui_ev_t fc;
        memset(&fc, 0, sizeof(fc));
        fc.type   = IUI_EV_FOCUS;
        fc.target = next;
        iui_event_dispatch(ctx, &fc);
    }
}

void iui_focus_clear(iui_ctx_t *ctx) {
    iui_focus_set(ctx, IUI_NODE_NULL);
}

iui_node_t iui_focus_get(const iui_ctx_t *ctx) {
    return (ctx && iui_node_is_alive(ctx, ctx->focus_node)) ? ctx->focus_node : IUI_NODE_NULL;
}

bool iui_focus_is_keyboard_mode(const iui_ctx_t *ctx) {
    return ctx ? ctx->keyboard_mode : false;
}

bool iui_focus_is_text_input(const iui_ctx_t *ctx) {
    if (!ctx) return false;
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, ctx->focus_node, &idx)) return false;
    return iui_node_a11y_role(ctx, idx) == IUI_A11Y_ROLE_TEXTBOX;
}

static void iui_collect_focusables_rec(const iui_ctx_t *ctx, uint32_t idx,
                                       bool respect_roving, bool require_bounds,
                                       iui_node_t **list, uint32_t *count, uint32_t *cap) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return;
    uint32_t st = iui_node_a11y_states(ctx, idx);
    if (st & IUI_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.001f) return;

    bool deg_bounds = false;
    if (require_bounds && !(n->dirty[idx] & IUI_DIRTY_LAYOUT)) {
        const iui_layout_out_t *lo = &n->layout_out[idx];
        if (lo->rect.w <= 0.5f || lo->rect.h <= 0.5f) {
            deg_bounds = true;
            if ((n->layout_hot[idx].flags & (IUI_LH_SCROLL_X | IUI_LH_SCROLL_Y | IUI_LH_CLIP_OVERFLOW)) != 0u) {
                return;
            }
        }
    }

    if (!deg_bounds &&
        (st & IUI_A11Y_STATE_FOCUSABLE) &&
        !(st & IUI_A11Y_STATE_DISABLED) &&
        (!respect_roving || !(st & IUI_A11Y_STATE_ROVING_SKIP))) {
        if (*count >= *cap) {
            uint32_t ncap = *cap ? (*cap * 2u) : 32u;
            iui_node_t *nl = (iui_node_t *)iui_mem_realloc(&ctx->alloc, *list,
                                                           (size_t)ncap * sizeof(iui_node_t));
            if (!nl) return;
            *list = nl;
            *cap  = ncap;
        }
        (*list)[(*count)++] = iui_node_from_idx(ctx, idx);
    }
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        iui_collect_focusables_rec(ctx, c, respect_roving, require_bounds, list, count, cap);
    }
}

void iui_event_collect_focusables(const iui_ctx_t *ctx, uint32_t root_idx, bool respect_roving,
                                  iui_node_t **list, uint32_t *count, uint32_t *cap) {
    if (!ctx || root_idx >= ctx->nodes.count || !ctx->nodes.alive[root_idx]) return;
    const iui_layout_out_t *rlo = &ctx->nodes.layout_out[root_idx];
    bool require_bounds = (rlo->rect.w > 0.5f && rlo->rect.h > 0.5f);
    iui_collect_focusables_rec(ctx, root_idx, respect_roving, require_bounds, list, count, cap);
}

static bool iui_node_is_in_viewport(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return false;
    const iui_layout_out_t *lo = &ctx->nodes.layout_out[idx];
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
    iui_node_t        anchor;
    bool              seen_anchor;
    bool              in_anchor_subtree;
    int               first_inside;
    int               last_inside;
    int               first_after;
    int               last_before;
    const iui_node_t *list;
    uint32_t          list_count;
    uint32_t          list_cursor;
} iui_anchor_walk_t;

static void iui_anchor_walk_rec(const iui_ctx_t *ctx, uint32_t idx, iui_anchor_walk_t *w) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return;
    uint32_t st = iui_node_a11y_states(ctx, idx);
    if (st & IUI_A11Y_STATE_HIDDEN) return;
    if (n->style_hot[idx].opacity <= 0.001f) return;

    iui_node_t h = iui_node_from_idx(ctx, idx);
    bool is_anchor = iui_node_eq(h, w->anchor);
    if (is_anchor) {
        w->seen_anchor       = true;
        w->in_anchor_subtree = true;
    }

    if (w->list_cursor < w->list_count && iui_node_eq(w->list[w->list_cursor], h)) {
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

    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        iui_anchor_walk_rec(ctx, c, w);
    }

    if (is_anchor) {
        w->in_anchor_subtree = false;
    }
}

static bool iui_focus_pick_by_anchor(const iui_ctx_t *ctx, uint32_t root_idx, iui_node_t anchor,
                                     const iui_node_t *list, uint32_t count, int dir,
                                     uint32_t *out_pos) {
    if (!ctx || iui_node_is_null(anchor) || count == 0u || !out_pos) return false;
    iui_anchor_walk_t w;
    memset(&w, 0, sizeof(w));
    w.anchor       = anchor;
    w.first_inside = -1;
    w.last_inside  = -1;
    w.first_after  = -1;
    w.last_before  = -1;
    w.list         = list;
    w.list_count   = count;
    iui_anchor_walk_rec(ctx, root_idx, &w);
    if (!w.seen_anchor) return false;

    if (w.first_inside >= 0) {
        if (dir >= 0) {
            uint32_t pick = (uint32_t)w.first_inside;
            if (!iui_node_is_in_viewport(ctx, list[pick])) {
                for (int k = w.first_inside; k <= w.last_inside; k++) {
                    if (iui_node_is_in_viewport(ctx, list[k])) {
                        pick = (uint32_t)k;
                        break;
                    }
                }
            }
            *out_pos = pick;
        } else {
            uint32_t pick = (uint32_t)w.last_inside;
            if (!iui_node_is_in_viewport(ctx, list[pick])) {
                for (int k = w.last_inside; k >= w.first_inside; k--) {
                    if (iui_node_is_in_viewport(ctx, list[k])) {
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

static iui_node_t iui_focus_step(iui_ctx_t *ctx, iui_win_t win, int dir) {
    if (!ctx) return IUI_NODE_NULL;
    iui_node_t scope_root = iui_focus_trap_current(ctx);
    if (iui_node_is_null(scope_root)) scope_root = iui_win_root(ctx, win);
    uint32_t ridx = 0u;
    if (!iui_node_resolve(ctx, scope_root, &ridx)) return IUI_NODE_NULL;

    iui_node_t *list = NULL;
    uint32_t count = 0u, cap = 0u;
    iui_event_collect_focusables(ctx, ridx, true, &list, &count, &cap);
    if (count == 0u) {
        iui_mem_free(&ctx->alloc, list);
        return IUI_NODE_NULL;
    }

    int cur_pos = -1;
    for (uint32_t i = 0; i < count; i++) {
        if (iui_node_eq(list[i], ctx->focus_node)) { cur_pos = (int)i; break; }
    }

    uint32_t next_pos = 0u;
    if (cur_pos >= 0) {
        if (dir >= 0) next_pos = (uint32_t)((cur_pos + 1) % (int)count);
        else          next_pos = (uint32_t)((cur_pos - 1 + (int)count) % (int)count);
    } else {
        bool picked = false;
        /* Priority 1: recorded click/destruction DOM focus anchor inside scope_root */
        if (!iui_node_is_null(ctx->focus_anchor_node) && iui_node_is_alive(ctx, ctx->focus_anchor_node)) {
            picked = iui_focus_pick_by_anchor(ctx, ridx, ctx->focus_anchor_node, list, count, dir, &next_pos);
        }
        /* Priority 2: live hovered node inside scope_root (skip bare scope_root) */
        if (!picked) {
            iui_node_t hov = iui_hovered_node(ctx);
            if (!iui_node_is_null(hov) && !iui_node_eq(hov, scope_root) && iui_node_is_alive(ctx, hov)) {
                picked = iui_focus_pick_by_anchor(ctx, ridx, hov, list, count, dir, &next_pos);
            }
        }
        /* Priority 3: first/last focusable currently intersecting the visible viewport */
        if (!picked) {
            if (dir >= 0) {
                for (uint32_t i = 0u; i < count; i++) {
                    if (iui_node_is_in_viewport(ctx, list[i])) {
                        next_pos = i;
                        picked = true;
                        break;
                    }
                }
            } else {
                for (uint32_t i = count; i > 0u; i--) {
                    if (iui_node_is_in_viewport(ctx, list[i - 1u])) {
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

    iui_node_t chosen = list[next_pos];
    iui_mem_free(&ctx->alloc, list);

    iui_focus_enter_keyboard_mode(ctx);
    iui_focus_set(ctx, chosen);
    return chosen;
}

iui_node_t iui_focus_next(iui_ctx_t *ctx, iui_win_t win) { return iui_focus_step(ctx, win, +1); }
iui_node_t iui_focus_prev(iui_ctx_t *ctx, iui_win_t win) { return iui_focus_step(ctx, win, -1); }

iui_node_t iui_focus_first_in(iui_ctx_t *ctx, iui_node_t root) {
    if (!ctx) return IUI_NODE_NULL;
    uint32_t ridx = 0u;
    if (!iui_node_resolve(ctx, root, &ridx)) return IUI_NODE_NULL;
    iui_node_t *list = NULL;
    uint32_t count = 0u, cap = 0u;
    iui_event_collect_focusables(ctx, ridx, true, &list, &count, &cap);
    iui_node_t first = (count > 0u) ? list[0] : IUI_NODE_NULL;
    iui_mem_free(&ctx->alloc, list);
    if (!iui_node_is_null(first)) {
        iui_focus_set(ctx, first);
    }
    return first;
}

void iui_focus_trap_push(iui_ctx_t *ctx, iui_node_t modal_root, iui_node_t restore_focus) {
    if (!ctx || !iui_node_is_alive(ctx, modal_root)) return;
    if (ctx->focus_trap_len >= ctx->focus_trap_cap) {
        uint32_t ncap = ctx->focus_trap_cap ? ctx->focus_trap_cap * 2u : 8u;
        iui_focus_trap_t *nt = (iui_focus_trap_t *)iui_mem_realloc(
            &ctx->alloc, ctx->focus_traps, (size_t)ncap * sizeof(iui_focus_trap_t));
        if (!nt) return;
        ctx->focus_traps    = nt;
        ctx->focus_trap_cap = ncap;
    }
    ctx->focus_traps[ctx->focus_trap_len].modal_root    = modal_root;
    ctx->focus_traps[ctx->focus_trap_len].restore_focus = iui_node_is_null(restore_focus)
                                                        ? ctx->focus_node : restore_focus;
    ctx->focus_trap_len++;
}

void iui_focus_trap_pop(iui_ctx_t *ctx) {
    if (!ctx || ctx->focus_trap_len == 0u) return;
    iui_focus_trap_t popped = ctx->focus_traps[--ctx->focus_trap_len];
    if (iui_node_is_alive(ctx, popped.restore_focus) &&
        iui_node_is_effectively_visible(ctx, popped.restore_focus)) {
        iui_focus_set(ctx, popped.restore_focus);
    } else {
        iui_focus_clear(ctx);
    }
}

void iui_focus_trap_pop_node(iui_ctx_t *ctx, iui_node_t modal_root, bool restore) {
    if (!ctx || ctx->focus_trap_len == 0u) return;
    uint32_t found = ctx->focus_trap_len;
    for (uint32_t i = ctx->focus_trap_len; i > 0u; i--) {
        if (iui_node_eq(ctx->focus_traps[i - 1u].modal_root, modal_root)) {
            found = i - 1u;
            break;
        }
    }
    if (found == ctx->focus_trap_len) return;
    iui_focus_trap_t popped = ctx->focus_traps[found];
    bool was_top = (found + 1u == ctx->focus_trap_len);
    for (uint32_t i = found; i + 1u < ctx->focus_trap_len; i++) {
        ctx->focus_traps[i] = ctx->focus_traps[i + 1u];
    }
    ctx->focus_trap_len--;
    if (!was_top) {
        /* Transfer restore_focus upward if the entry above pointed inside the closed modal */
        if (found < ctx->focus_trap_len &&
            (!iui_node_is_alive(ctx, ctx->focus_traps[found].restore_focus) ||
             !iui_node_is_effectively_visible(ctx, ctx->focus_traps[found].restore_focus))) {
            ctx->focus_traps[found].restore_focus = popped.restore_focus;
        }
        return;
    }
    if (restore) {
        if (iui_node_is_alive(ctx, popped.restore_focus) &&
            iui_node_is_effectively_visible(ctx, popped.restore_focus)) {
            iui_focus_set(ctx, popped.restore_focus);
        } else {
            iui_focus_clear(ctx);
        }
    }
}

iui_node_t iui_focus_trap_current(const iui_ctx_t *ctx) {
    if (!ctx) return IUI_NODE_NULL;
    for (uint32_t i = ctx->focus_trap_len; i > 0u; i--) {
        if (iui_node_is_effectively_visible(ctx, ctx->focus_traps[i - 1u].modal_root)) {
            return ctx->focus_traps[i - 1u].modal_root;
        }
    }
    return IUI_NODE_NULL;
}
