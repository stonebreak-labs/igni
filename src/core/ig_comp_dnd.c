#include "ig_comp_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 21. Drag-and-Drop Reorderable List ==================== */

#define IG_DND_DRAG_TYPE   0xD1D10001u
#define IG_DND_SHIFT_SEC   0.130f
#define IG_DND_FLIP_SEC    0.160f
#define IG_DND_DIM_OPACITY 0.35f

typedef struct ig_dnd_rt ig_dnd_rt_t;
typedef struct { ig_dnd_rt_t *rt; uint32_t slot_idx; } ig_dnd_row_ud_t;
typedef struct { uint64_t key; uint32_t idx; uint8_t used; } ig_dnd_key_slot_t;

typedef struct {
    uint64_t         key;
    ig_scope_t       scope;
    ig_node_t        row_node, lbl_node, drag_handle;
    ig_sig_t         index_sig;
    ig_dnd_row_ud_t *row_ud;
    float            target_ty;
    bool             kept;
} ig_dnd_entry_t;

struct ig_dnd_rt {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_scope_t      owner_scope;
    ig_node_t       list_box, win_root, portal_root, ghost, ghost_lbl, drag_node;
    float           ghost_w_px, drag_pitch_px, drag_gap_px;
    ig_dnd_entry_t *entries;
    uint32_t        count, static_count, reconcile_gen, move_lid, key_lid, cancel_lid;
    int32_t         drag_from, drag_over, kb_grab_idx;
    uint64_t        pending_focus_key;
    bool            custom_mode, handle_only, suppress_drag, captured_drag, ovl_counted;
    bool            suppress_next_flip, pending_flip_rec, has_pending_focus, pending_focus_handle;
    const char    **items;
    ig_sig_t        order_sig, list_sig;
    uint32_t      (*count_fn)(void *ud);
    uint64_t      (*key_fn)(uint32_t index, void *ud);
    const char   *(*label_fn)(uint32_t index, void *ud);
    void          (*mount_row)(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                               ig_node_t drag_handle, void *ud);
    void          (*on_move_item)(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud);
    void          (*on_reorder)(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud);
    void           *ud;
};

static uint32_t dnd_hash_u64(uint64_t k) { k ^= k >> 33; k *= 0xff51afd7ed558ccdULL; return (uint32_t)(k ^ (k >> 33)); }
static void dnd_sync_ovl(ig_ctx_t *ctx, ig_dnd_rt_t *rt) {
    if (rt) ig_comp_ovl_set_open(ctx, IG_OVL_SELECT, &rt->ovl_counted, rt->drag_from >= 0 || rt->kb_grab_idx >= 0);
}

static const char *dnd_row_label(const ig_dnd_rt_t *rt, uint32_t idx) {
    if (!rt || idx >= rt->count) return "Item";
    const char *s = rt->custom_mode ? (rt->label_fn ? rt->label_fn(idx, rt->ud) : NULL)
                                    : (rt->items ? rt->items[idx] : NULL);
    return (s && s[0]) ? s : "Item";
}

static void dnd_set_tf_clean(ig_ctx_t *ctx, ig_node_t node, ig_affine2d_t tf) {
    ig_node_set_transform(ctx, node, tf);
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, node, &nidx)) return;
    ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, nidx);
    if (ext && ext->has_transform && fabsf(tf.tx) < 1e-4f && fabsf(tf.ty) < 1e-4f &&
        fabsf(tf.sx - 1.0f) < 1e-4f && fabsf(tf.sy - 1.0f) < 1e-4f && fabsf(tf.rot_rad) < 1e-4f)
        ext->has_transform = false;
}

static void dnd_set_ty_immediate(ig_ctx_t *ctx, ig_node_t node, float ty) {
    ig_anim_cancel_for_node(ctx, node);
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, node, &nidx)) return;
    const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, nidx);
    if (fabsf(ty) < 1e-4f && (!ext || !ext->has_transform)) return;
    ig_affine2d_t tf = (ext && ext->has_transform) ? ext->transform : ig_affine_identity();
    tf.ty = ty; dnd_set_tf_clean(ctx, node, tf);
}

static void dnd_position_ghost(ig_ctx_t *ctx, ig_dnd_rt_t *rt, float ptr_x, float ptr_y) {
    if (!rt || !ig_node_is_alive(ctx, rt->ghost)) return;
    ig_rect_t pr = ig_comp_portal_bounds(ctx, ig_comp_find_win_handle(ctx, rt->list_box), rt->portal_root);
    ig_rect_t gr = ig_node_rect(ctx, rt->ghost);
    float rem18 = ig_rem_px(&ctx->tokens, 18.0f);
    float gw = gr.w > 1.0f ? gr.w : (rt->ghost_w_px > 1.0f ? rt->ghost_w_px : rem18);
    float gh = gr.h > 1.0f ? gr.h : ig_rem_px(&ctx->tokens, 2.25f);
    float gx = ig_clampf(ptr_x + 10.0f,     pr.x, pr.x + fmaxf(0.0f, pr.w - gw));
    float gy = ig_clampf(ptr_y - gh * 0.5f, pr.y, pr.y + fmaxf(0.0f, pr.h - gh));
    ig_affine2d_t tf = ig_affine_identity();
    tf.tx = gx - gr.x; tf.ty = gy - gr.y;
    ig_node_set_transform(ctx, rt->ghost, tf);
}

static void dnd_on_portal_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt || rt->drag_from >= 0 || !ig_node_is_alive(ctx, rt->ghost)) return;
    float rem18 = ig_rem_px(&ctx->tokens, 18.0f);
    float cap_w = (rect.w > 24.0f) ? fminf(rem18, fmaxf(48.0f, rect.w - 16.0f)) : rem18;
    if (fabsf(cap_w - rt->ghost_w_px) <= 0.5f) return;
    rt->ghost_w_px = cap_w;
    uint32_t gidx = 0u;
    if (ig_node_resolve(ctx, rt->ghost, &gidx)) {
        ctx->nodes.layout_hot[gidx].width_val = cap_w; ctx->nodes.layout_hot[gidx].width_u = (uint8_t)IG_LEN_PX;
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, gidx);
        if (lx) { lx->max_w.val = cap_w; lx->max_w.unit = IG_LEN_PX; }
        ig_node_mark_dirty(ctx, rt->ghost, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

static void dnd_refresh_visuals(ig_ctx_t *ctx, ig_dnd_rt_t *rt) {
    for (uint32_t i = 0u; i < rt->count; i++) {
        ig_node_t rn = rt->entries[i].row_node;
        bool is_src = ((int32_t)i == rt->drag_from), is_grab = ((int32_t)i == rt->kb_grab_idx);
        bool is_dst = (rt->drag_from >= 0 && (int32_t)i == rt->drag_over && rt->drag_over != rt->drag_from);
        ig_node_set_opacity(ctx, rn, is_src ? IG_DND_DIM_OPACITY : 1.0f);
        ig_a11y_set_states(ctx, rn, IG_A11Y_STATE_SELECTED, is_grab);
        ig_a11y_set_states(ctx, rn, IG_A11Y_STATE_HIDDEN,   is_src);
        uint32_t ridx = 0u;
        if (!rt->custom_mode && ig_node_resolve(ctx, rn, &ridx)) {
            ig_style_hot_t *sh = &ctx->nodes.style_hot[ridx];
            sh->bg_kind = (uint8_t)IG_BG_SOLID;
            sh->bg_tok  = (uint8_t)((is_dst || is_grab) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED);
            sh->border_w = is_grab ? 2.0f : 1.0f;
            sh->border_tok = (uint8_t)(is_grab ? IG_TOK_ACCENT : IG_TOK_BORDER_SUBTLE);
            sh->inner_rim_q = (uint8_t)(0.12f * 255.0f + 0.5f);
            ig_node_mark_dirty(ctx, rn, IG_DIRTY_PAINT);
        }
    }
}

static int32_t dnd_slot_at_y(const ig_ctx_t *ctx, const ig_dnd_rt_t *rt, float y) {
    if (!rt || rt->count == 0u) return -1;
    if (y <= ig_node_rect(ctx, rt->entries[0].row_node).y) return 0;
    ig_rect_t rl = ig_node_rect(ctx, rt->entries[rt->count - 1u].row_node);
    if (y >= rl.y + rl.h) return (int32_t)(rt->count - 1u);
    for (uint32_t i = 0u; i < rt->count; i++) {
        ig_rect_t rr = ig_node_rect(ctx, rt->entries[i].row_node);
        float bot = (i + 1u < rt->count) ? ig_node_rect(ctx, rt->entries[i + 1u].row_node).y : (rr.y + rr.h);
        if (y < bot) return (int32_t)i;
    }
    return (int32_t)(rt->count - 1u);
}

static void dnd_apply_neighbor_shifts(ig_ctx_t *ctx, ig_dnd_rt_t *rt, bool animate) {
    bool imm = !animate || ig_calm_motion(ctx), shifted = (rt->drag_from >= 0 && rt->drag_over >= 0 && rt->drag_over != rt->drag_from);
    float src_shift = 0.0f;
    if (shifted) {
        int32_t lo = rt->drag_over > rt->drag_from ? rt->drag_from + 1 : rt->drag_over;
        int32_t hi = rt->drag_over > rt->drag_from ? rt->drag_over     : rt->drag_from - 1;
        float sign = rt->drag_over > rt->drag_from ? 1.0f : -1.0f;
        for (int32_t k = lo; k <= hi; k++) src_shift += sign * (ig_node_rect(ctx, rt->entries[k].row_node).h + rt->drag_gap_px);
    }
    for (uint32_t i = 0u; i < rt->count; i++) {
        float want = 0.0f;
        if (shifted) {
            int32_t si = (int32_t)i;
            if (si == rt->drag_from) want = src_shift;
            else if (rt->drag_over > rt->drag_from && si > rt->drag_from && si <= rt->drag_over) want = -rt->drag_pitch_px;
            else if (rt->drag_over < rt->drag_from && si >= rt->drag_over && si < rt->drag_from) want = rt->drag_pitch_px;
        }
        if (fabsf(want - rt->entries[i].target_ty) > 0.01f || (imm && fabsf(want) < 1e-4f)) {
            rt->entries[i].target_ty = want;
            if (imm) dnd_set_ty_immediate(ctx, rt->entries[i].row_node, want);
            else (void)ig_transition_node(ctx, rt->entries[i].row_node, IG_ANIM_PROP_TY, want, IG_DND_SHIFT_SEC, IG_EASE_OUT_CUBIC);
        }
    }
}

static void dnd_end_drag_state(ig_ctx_t *ctx, ig_dnd_rt_t *rt, bool reset_visuals, bool animate) {
    if (!rt || rt->drag_from < 0) return;
    if (rt->captured_drag && ig_node_eq(ig_pointer_captured_node(ctx), rt->drag_node)) ig_pointer_release(ctx);
    if (ig_node_eq(ctx->drag_source, rt->drag_node)) {
        ctx->drag_active = false; ctx->drag_candidate = false;
        ctx->drag_source = IG_NODE_NULL; ctx->drag_over = IG_NODE_NULL;
    }
    rt->captured_drag = false; rt->drag_from = -1; rt->drag_over = -1;
    rt->drag_pitch_px = 0.0f;  rt->drag_gap_px = 0.0f; rt->drag_node = IG_NODE_NULL;
    dnd_sync_ovl(ctx, rt);
    if (!reset_visuals) return;
    if (ig_node_is_alive(ctx, rt->ghost)) {
        ig_node_set_opacity(ctx, rt->ghost, 0.0f);
        ig_a11y_set_states(ctx, rt->ghost, IG_A11Y_STATE_HIDDEN, true);
        dnd_set_tf_clean(ctx, rt->ghost, ig_affine_identity());
    }
    dnd_apply_neighbor_shifts(ctx, rt, animate);
    dnd_refresh_visuals(ctx, rt);
}

static bool dnd_is_interactive_child(const ig_ctx_t *ctx, ig_node_t target,
                                     ig_node_t row_node, ig_node_t drag_handle) {
    for (ig_node_t cur = target; !ig_node_is_null(cur) && !ig_node_eq(cur, row_node);
         cur = ig_node_parent(ctx, cur)) {
        if (!ig_node_is_null(drag_handle) && ig_node_eq(cur, drag_handle)) return false;
        uint32_t nidx = 0u;
        if (!ig_node_resolve(ctx, cur, &nidx)) continue;
        ig_a11y_role_t r = ig_node_a11y_role(ctx, nidx);
        if (r == IG_A11Y_ROLE_BUTTON || r == IG_A11Y_ROLE_LINK || r == IG_A11Y_ROLE_CHECKBOX ||
            r == IG_A11Y_ROLE_SWITCH || r == IG_A11Y_ROLE_RADIO || r == IG_A11Y_ROLE_SLIDER ||
            r == IG_A11Y_ROLE_TEXTBOX || r == IG_A11Y_ROLE_COMBOBOX ||
            r == IG_A11Y_ROLE_TAB || r == IG_A11Y_ROLE_MENUITEM ||
            (ig_node_a11y_states(ctx, nidx) & IG_A11Y_STATE_FOCUSABLE) != 0u ||
            (ctx->nodes.style_hot[nidx].flags & IG_SH_INTERACTIVE) != 0u) return true;
        for (uint32_t l = ctx->nodes.ev_head[nidx]; l != IG_INVALID_IDX; l = ctx->listeners[l].next) {
            if (ctx->listeners[l].alive && !ctx->listeners[l].passive &&
                ctx->listeners[l].type == IG_EV_CLICK) return true;
        }
    }
    return false;
}

static void dnd_focus_key(ig_ctx_t *ctx, ig_dnd_rt_t *rt, uint64_t key, bool on_handle) {
    for (uint32_t i = 0u; i < rt->count; i++) {
        if (rt->entries[i].key != key) continue;
        ig_node_t ft = (on_handle && ig_node_is_alive(ctx, rt->entries[i].drag_handle)) ? rt->entries[i].drag_handle : rt->entries[i].row_node;
        if (ig_node_is_alive(ctx, ft)) ig_focus_set(ctx, ft);
        return;
    }
}

static void dnd_commit_move(ig_ctx_t *ctx, ig_dnd_rt_t *rt, int32_t from, int32_t to,
                            bool focus_dst, bool focus_handle, bool flip_anim) {
    if (!rt || from < 0 || to < 0 || from == to || (uint32_t)from >= rt->count || (uint32_t)to >= rt->count) return;
    ig_node_t list_box = rt->list_box;
    ig_sig_t order_sig = rt->order_sig;
    void (*on_move)(ig_ctx_t *, uint32_t, uint32_t, void *) = rt->on_move_item;
    void (*on_reor)(ig_ctx_t *, uint32_t, uint32_t, void *) = rt->on_reorder;
    void *cb_ud = rt->ud;
    if (!rt->custom_mode) {
        ig_node_t dst_row = rt->entries[to].row_node;
        float dy = ig_node_rect(ctx, rt->entries[from].row_node).y - ig_node_rect(ctx, dst_row).y;
        const char *moved = rt->items[from];
        if (from < to) memmove(&rt->items[from], &rt->items[from + 1], (size_t)(to - from) * sizeof(const char *));
        else memmove(&rt->items[to + 1], &rt->items[to], (size_t)(from - to) * sizeof(const char *));
        rt->items[to] = moved;
        for (uint32_t i = 0u; i < rt->count; i++) {
            const char *txt = (rt->items && rt->items[i]) ? rt->items[i] : "";
            ig_node_set_text(ctx, rt->entries[i].lbl_node, txt);
            ig_a11y_set_label(ctx, rt->entries[i].row_node, txt[0] ? txt : "Item");
        }
        dnd_refresh_visuals(ctx, rt);
        if (flip_anim && !ig_calm_motion(ctx) && fabsf(dy) > 0.5f) {
            dnd_set_ty_immediate(ctx, dst_row, dy);
            (void)ig_transition_node(ctx, dst_row, IG_ANIM_PROP_TY, 0.0f, IG_DND_SHIFT_SEC, IG_EASE_OUT_CUBIC);
        }
        if (focus_dst && ig_node_is_alive(ctx, dst_row)) ig_focus_set(ctx, dst_row);
        if (!ig_sig_is_null(order_sig) && ig_node_is_alive(ctx, list_box))
            ig_sig_set_i32(ctx, order_sig, ig_sig_get_i32(ctx, order_sig) + 1);
        if (on_move && ig_node_is_alive(ctx, list_box)) on_move(ctx, (uint32_t)from, (uint32_t)to, cb_ud);
        if (on_reor && on_reor != on_move && ig_node_is_alive(ctx, list_box)) on_reor(ctx, (uint32_t)from, (uint32_t)to, cb_ud);
        return;
    }
    uint64_t moved_key = rt->entries[from].key;
    uint32_t gen_before = rt->reconcile_gen, lidx = 0u;
    bool has_lsig = !ig_sig_is_null(rt->list_sig) && ig_sig_resolve(ctx, rt->list_sig, &lidx);
    uint64_t lver_before = has_lsig ? ctx->sigs.version[lidx] : 0u;
    bool did_flip = flip_anim && !ig_calm_motion(ctx) && ctx->layout_stats.layout_pass_count > 0u;
    if (did_flip) ig_anim_flip_record(ctx, list_box);
    rt->pending_flip_rec = did_flip; rt->suppress_next_flip = !flip_anim;
    rt->has_pending_focus = focus_dst; rt->pending_focus_key = moved_key; rt->pending_focus_handle = focus_handle;
    if (on_move) on_move(ctx, (uint32_t)from, (uint32_t)to, cb_ud);
    if (!ig_node_is_alive(ctx, list_box)) return;
    if (on_reor && on_reor != on_move) {
        on_reor(ctx, (uint32_t)from, (uint32_t)to, cb_ud);
        if (!ig_node_is_alive(ctx, list_box)) return;
    }
    bool lsig_bumped = has_lsig && ig_sig_resolve(ctx, rt->list_sig, &lidx) && ctx->sigs.version[lidx] != lver_before;
    if (!lsig_bumped && rt->reconcile_gen == gen_before) {
        rt->pending_flip_rec = false; rt->suppress_next_flip = false; rt->has_pending_focus = false;
        if ((uint32_t)from < rt->count && (uint32_t)to < rt->count) {
            ig_dnd_entry_t mv = rt->entries[from];
            if (from < to) memmove(&rt->entries[from], &rt->entries[from + 1], (size_t)(to - from) * sizeof(ig_dnd_entry_t));
            else memmove(&rt->entries[to + 1], &rt->entries[to], (size_t)(from - to) * sizeof(ig_dnd_entry_t));
            rt->entries[to] = mv;
            ig_node_t cursor = ig_node_first_child(ctx, list_box);
            for (uint32_t i = 0u; i < rt->count; i++) {
                if (rt->entries[i].row_ud) rt->entries[i].row_ud->slot_idx = i;
                if (!ig_sig_is_null(rt->entries[i].index_sig)) ig_sig_set_i32(ctx, rt->entries[i].index_sig, (int32_t)i);
                ig_node_t want = rt->entries[i].row_node;
                if (ig_node_eq(cursor, want)) cursor = ig_node_next_sibling(ctx, cursor);
                else ig_node_insert_before(ctx, list_box, want, cursor);
            }
            if (did_flip) ig_anim_flip_play(ctx, list_box, IG_DND_FLIP_SEC, IG_EASE_OUT_CUBIC);
        }
        if (focus_dst) dnd_focus_key(ctx, rt, moved_key, focus_handle);
    }
}

static void ig_dnd_row_ptr_down_cap(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u ? u->rt : NULL;
    if (!rt || u->slot_idx >= rt->count) return;
    ig_dnd_entry_t *e = &rt->entries[u->slot_idx];
    if (ev->button != IG_MOUSE_LEFT ||
        dnd_is_interactive_child(ev->ctx, ev->target, e->row_node, e->drag_handle)) {
        rt->suppress_drag = true;
        if (ig_node_eq(ev->ctx->drag_source, e->row_node) || ig_node_eq(ev->ctx->drag_source, e->drag_handle)) {
            ev->ctx->drag_candidate = false; ev->ctx->drag_source = IG_NODE_NULL;
        }
    } else { rt->suppress_drag = false; }
}

static void ig_dnd_on_start(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u ? u->rt : NULL;
    if (!rt || u->slot_idx >= rt->count || rt->suppress_drag) { ev->prevent_default = true; return; }
    rt->drag_from = (int32_t)u->slot_idx; rt->drag_over = (int32_t)u->slot_idx; dnd_sync_ovl(ev->ctx, rt);
    float gap_px = 0.0f;
    if (rt->count >= 2u) {
        ig_rect_t r0 = ig_node_rect(ev->ctx, rt->entries[0].row_node);
        gap_px = fmaxf(0.0f, ig_node_rect(ev->ctx, rt->entries[1].row_node).y - (r0.y + r0.h));
    }
    rt->drag_gap_px = gap_px; rt->drag_node = ev->drag_source;
    rt->drag_pitch_px = ig_node_rect(ev->ctx, rt->entries[u->slot_idx].row_node).h + gap_px;
    ig_pointer_capture(ev->ctx, rt->drag_node);
    rt->captured_drag = ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->drag_node);
    const char *raw = dnd_row_label(rt, u->slot_idx);
    char buf[384]; size_t i = 0u;
    while (raw[i] && i + 1u < sizeof(buf)) { char c = raw[i]; buf[i++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : c; }
    while (i > 0u && (((uint8_t)raw[i] & 0xC0u) == 0x80u)) i--;
    buf[i] = '\0';
    ig_node_set_text_paint_only(ev->ctx, rt->ghost_lbl, buf);
    ig_a11y_set_states(ev->ctx, rt->ghost, IG_A11Y_STATE_HIDDEN, false);
    ig_node_set_opacity(ev->ctx, rt->ghost, 0.96f);
    dnd_position_ghost(ev->ctx, rt, ev->x, ev->y);
    dnd_refresh_visuals(ev->ctx, rt);
}

static void ig_dnd_on_move_over(ig_ev_t *ev, void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->list_box) || rt->drag_from < 0) return;
    if (rt->captured_drag && !ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->drag_node)) { dnd_end_drag_state(ev->ctx, rt, true, true); return; }
    dnd_position_ghost(ev->ctx, rt, ev->x, ev->y);
    int32_t over = dnd_slot_at_y(ev->ctx, rt, ev->y);
    if (over >= 0 && over != rt->drag_over) { rt->drag_over = over; dnd_apply_neighbor_shifts(ev->ctx, rt, true); dnd_refresh_visuals(ev->ctx, rt); }
}

static void ig_dnd_on_drop_row(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    if (u && u->rt && u->rt->drag_from >= 0) { u->rt->drag_over = (int32_t)u->slot_idx; ev->drop_accepted = true; }
}

static void ig_dnd_on_end(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u ? u->rt : NULL;
    if (!rt || rt->drag_from < 0) return;
    if (rt->captured_drag && !ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->drag_node)) { dnd_end_drag_state(ev->ctx, rt, true, true); return; }
    int32_t from = rt->drag_from, to = dnd_slot_at_y(ev->ctx, rt, ev->y);
    if (to < 0) to = rt->drag_over;
    dnd_end_drag_state(ev->ctx, rt, true, false);
    if (from >= 0 && to >= 0 && from != to && (uint32_t)from < rt->count && (uint32_t)to < rt->count)
        dnd_commit_move(ev->ctx, rt, from, to, false, false, false);
}

static void ig_dnd_on_key_capture(ig_ev_t *ev, void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt || ev->key != IG_KEY_ESCAPE || !ig_node_is_alive(ev->ctx, rt->list_box) ||
        ig_comp_ovl_higher_open(ev->ctx, IG_OVL_SELECT)) return;
    if (rt->drag_from >= 0) { dnd_end_drag_state(ev->ctx, rt, true, true); ev->prevent_default = ev->stop_propagation = true; }
    else if (rt->kb_grab_idx >= 0) {
        rt->kb_grab_idx = -1; dnd_sync_ovl(ev->ctx, rt); dnd_refresh_visuals(ev->ctx, rt);
        ev->prevent_default = ev->stop_propagation = true;
    }
}

static void ig_dnd_on_pointer_cancel(ig_ev_t *ev, void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt || !ev || !ev->ctx || !ig_node_is_alive(ev->ctx, rt->list_box)) return;
    if (rt->drag_from >= 0) {
        dnd_end_drag_state(ev->ctx, rt, true, false);
    }
}

static void ig_dnd_row_key(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u ? u->rt : NULL;
    if (!rt || rt->count == 0u || u->slot_idx >= rt->count) return;
    int32_t slot = (int32_t)u->slot_idx;
    ig_dnd_entry_t *e = &rt->entries[slot];
    ig_node_t foc = ig_focus_get(ev->ctx);
    bool on_handle = !ig_node_is_null(e->drag_handle) && ig_node_eq(foc, e->drag_handle);
    bool on_self = ig_node_eq(foc, e->row_node) || on_handle;
    if (ev->key == IG_KEY_SPACE && on_self) {
        rt->kb_grab_idx = (rt->kb_grab_idx == slot) ? -1 : slot;
        dnd_sync_ovl(ev->ctx, rt); dnd_refresh_visuals(ev->ctx, rt); ev->prevent_default = ev->stop_propagation = true; return;
    }
    if ((ev->key == IG_KEY_ENTER || ev->key == IG_KEY_ESCAPE) && rt->kb_grab_idx >= 0) {
        rt->kb_grab_idx = -1; dnd_sync_ovl(ev->ctx, rt); dnd_refresh_visuals(ev->ctx, rt); ev->prevent_default = ev->stop_propagation = true; return;
    }
    if (ev->key == IG_KEY_UP || ev->key == IG_KEY_DOWN) {
        bool reorder = ((ev->mods & IG_MOD_ALT) != 0u) || (rt->kb_grab_idx == slot);
        if (!reorder && !on_self) return;
        int32_t dst = slot + (ev->key == IG_KEY_UP ? -1 : 1);
        ev->prevent_default = ev->stop_propagation = true;
        if (dst < 0 || (uint32_t)dst >= rt->count) return;
        if (reorder) {
            if (rt->kb_grab_idx == slot) rt->kb_grab_idx = dst;
            dnd_commit_move(ev->ctx, rt, slot, dst, true, on_handle, true);
        } else {
            ig_node_t tgt = (on_handle && ig_node_is_alive(ev->ctx, rt->entries[dst].drag_handle))
                          ? rt->entries[dst].drag_handle : rt->entries[dst].row_node;
            if (ig_node_is_alive(ev->ctx, tgt)) ig_focus_set(ev->ctx, tgt);
        }
    }
}

static void ig_dnd_row_blur(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u ? u->rt : NULL;
    if (!rt) return;
    ig_node_t cur = ig_focus_get(ev->ctx);
    if (rt->drag_from == (int32_t)u->slot_idx && u->slot_idx < rt->count) {
        ig_dnd_entry_t *e = &rt->entries[u->slot_idx];
        if (!ig_node_eq(cur, e->row_node) && (ig_node_is_null(e->drag_handle) || !ig_node_eq(cur, e->drag_handle)))
            dnd_end_drag_state(ev->ctx, rt, true, true);
    }
    if (rt->kb_grab_idx < 0) return;
    for (uint32_t i = 0u; i < rt->count; i++)
        if (ig_node_eq(cur, rt->entries[i].row_node) || (!ig_node_is_null(rt->entries[i].drag_handle) && ig_node_eq(cur, rt->entries[i].drag_handle))) return;
    rt->kb_grab_idx = -1; dnd_sync_ovl(ev->ctx, rt); dnd_refresh_visuals(ev->ctx, rt);
}

static void dnd_wire_row_events(ig_ctx_t *ctx, ig_dnd_rt_t *rt, ig_dnd_entry_t *e) {
    ig_node_t dtgt = (rt->handle_only && !ig_node_is_null(e->drag_handle)) ? e->drag_handle : e->row_node;
    ig_node_set_draggable(ctx, dtgt, true, IG_DND_DRAG_TYPE, e->row_ud);
    ig_node_on(ctx, e->row_node, IG_EV_POINTER_DOWN, true,  ig_dnd_row_ptr_down_cap, e->row_ud);
    ig_node_on(ctx, dtgt,        IG_EV_DRAG_START,   false, ig_dnd_on_start,         e->row_ud);
    ig_node_on(ctx, e->row_node, IG_EV_DROP,         false, ig_dnd_on_drop_row,      e->row_ud);
    ig_node_on(ctx, dtgt,        IG_EV_DRAG_END,     false, ig_dnd_on_end,           e->row_ud);
    ig_node_on(ctx, e->row_node, IG_EV_KEY_DOWN,     false, ig_dnd_row_key,          e->row_ud);
    ig_node_on(ctx, e->row_node, IG_EV_BLUR,         true,  ig_dnd_row_blur,         e->row_ud);
}

static void dnd_mount_custom_entry(ig_ctx_t *ctx, ig_dnd_rt_t *rt, uint32_t idx, uint64_t key, ig_dnd_entry_t *out) {
    memset(out, 0, sizeof(*out));
    out->key = key; out->scope = ig_scope_create(ctx, rt->owner_scope);
    ig_scope_push(ctx, out->scope);
    out->index_sig = ig_sig_i32(ctx, (int32_t)idx);
    const char *lbl = rt->label_fn ? rt->label_fn(idx, rt->ud) : NULL;
    if (!lbl || !lbl[0]) lbl = "Item";
    ig_builder_push(ctx, rt->list_box);
    ig_node_t rw = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) }, .role = IG_A11Y_ROLE_LISTITEM, .a11y_label = lbl,
    });
    ig_builder_pop(ctx);
    uint32_t ridx = 0u;
    if (ig_node_resolve(ctx, rw, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)(rt->handle_only ? IG_CURSOR_INHERIT : IG_CURSOR_GRAB);
    ig_a11y_set_states(ctx, rw, IG_A11Y_STATE_FOCUSABLE, true);
    char albl[96]; snprintf(albl, sizeof(albl), "Reorder %.64s", lbl);
    ig_node_t handle = ig_node_create(ctx, IG_NODE_BOX);
    if (!ig_node_is_null(handle)) {
        ig_layout_in_t li = ig_layout_in_default();
        li.dir = IG_DIR_ROW; li.justify = IG_CENTER; li.align_items = IG_CENTER; li.flex_shrink = 0.0f;
        li.pad = ig_pad_rem(0.35f);
        li.min_w = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum target */
        li.min_h = ig_px(24.0f); /* ig-lint-ok: WCAG 2.5.8 24px minimum target */
        ig_node_set_layout(ctx, handle, &li);
        ig_style_t st = ig_style_default(); st.cursor = IG_CURSOR_GRAB; st.radius = ig_radii_all(ctx->tokens.rad_sm);
        ig_node_set_style(ctx, handle, &st);
        ig_a11y_set_role(ctx, handle, IG_A11Y_ROLE_BUTTON); ig_a11y_set_label(ctx, handle, albl);
        ig_a11y_set_states(ctx, handle, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, handle);
        ig_build_icon(ctx, IG_ICON_MENU, &(ig_icon_spec_t){ .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY });
        ig_builder_pop(ctx);
    }
    ig_builder_push(ctx, rw);
    if (rt->mount_row) rt->mount_row(ctx, key, out->index_sig, handle, rt->ud);
    ig_builder_pop(ctx);
    if (!ig_node_is_null(handle) && ig_node_is_null(ig_node_parent(ctx, handle))) {
        if (rt->handle_only) {
            if (ig_node_resolve(ctx, rw, &ridx)) {
                ctx->nodes.layout_hot[ridx].dir = (uint8_t)IG_DIR_ROW; ctx->nodes.layout_hot[ridx].align_items = (uint8_t)IG_CENTER;
                ctx->nodes.layout_hot[ridx].gap_x_val = 0.4f; ctx->nodes.layout_hot[ridx].gap_x_u = (uint8_t)IG_LEN_REM;
            }
            ig_node_insert_before(ctx, rw, handle, ig_node_first_child(ctx, rw));
        } else { ig_node_destroy(ctx, handle); handle = IG_NODE_NULL; }
    }
    out->row_node = rw; out->drag_handle = handle;
    out->row_ud = (ig_dnd_row_ud_t *)ig_scope_alloc(ctx, sizeof(ig_dnd_row_ud_t));
    if (out->row_ud) { out->row_ud->rt = rt; out->row_ud->slot_idx = idx; dnd_wire_row_events(ctx, rt, out); }
    ig_scope_pop(ctx);
}

static void dnd_reconcile_custom(ig_ctx_t *ctx, ig_dnd_rt_t *rt) {
    if (!rt || !ig_node_is_alive(ctx, rt->list_box)) return;
    if (rt->drag_from >= 0) dnd_end_drag_state(ctx, rt, true, false);
    rt->reconcile_gen++;
    uint32_t new_n = rt->count_fn ? rt->count_fn(rt->ud) : rt->static_count;
    bool flip_rec = rt->pending_flip_rec;
    if (!flip_rec && rt->count > 0u && !rt->suppress_next_flip && !ig_calm_motion(ctx) && ctx->layout_stats.layout_pass_count > 0u) {
        ig_anim_flip_record(ctx, rt->list_box); flip_rec = true;
    }
    rt->pending_flip_rec = false; rt->suppress_next_flip = false;
    uint32_t map_cap = 16u;
    while (map_cap < rt->count * 2u + 8u) map_cap *= 2u;
    ig_dnd_key_slot_t *map = (ig_dnd_key_slot_t *)ig_mem_calloc(&rt->alloc, map_cap, sizeof(ig_dnd_key_slot_t));
    for (uint32_t i = 0u; i < rt->count; i++) {
        rt->entries[i].kept = false;
        if (!map) continue;
        uint32_t h = dnd_hash_u64(rt->entries[i].key) & (map_cap - 1u);
        while (map[h].used) h = (h + 1u) & (map_cap - 1u);
        map[h].used = 1u; map[h].key = rt->entries[i].key; map[h].idx = i;
    }
    ig_dnd_entry_t *next = new_n > 0u ? (ig_dnd_entry_t *)ig_mem_calloc(&rt->alloc, new_n, sizeof(ig_dnd_entry_t)) : NULL;
    bool any_kept = false;
    for (uint32_t i = 0u; i < new_n && next; i++) {
        uint64_t k = rt->key_fn ? rt->key_fn(i, rt->ud) : (uint64_t)i;
        uint32_t found = IG_INVALID_IDX;
        if (map) for (uint32_t h = dnd_hash_u64(k) & (map_cap - 1u); map[h].used; h = (h + 1u) & (map_cap - 1u))
            if (map[h].key == k) { found = map[h].idx; break; }
        if (found != IG_INVALID_IDX && !rt->entries[found].kept) {
            rt->entries[found].kept = true; next[i] = rt->entries[found]; next[i].target_ty = 0.0f;
            if (next[i].row_ud) next[i].row_ud->slot_idx = i;
            ig_sig_set_i32(ctx, next[i].index_sig, (int32_t)i);
            const char *lbl = rt->label_fn ? rt->label_fn(i, rt->ud) : NULL;
            if (lbl && lbl[0]) ig_a11y_set_label(ctx, next[i].row_node, lbl);
            any_kept = true;
        } else { dnd_mount_custom_entry(ctx, rt, i, k, &next[i]); next[i].kept = true; }
    }
    for (uint32_t i = 0u; i < rt->count; i++)
        if (!rt->entries[i].kept && !ig_scope_is_null(rt->entries[i].scope)) ig_scope_dispose(ctx, rt->entries[i].scope);
    bool any_reordered = (new_n != rt->count);
    ig_node_t cursor = ig_node_first_child(ctx, rt->list_box);
    for (uint32_t i = 0u; i < new_n && next; i++) {
        ig_node_t want = next[i].row_node;
        if (ig_node_eq(cursor, want)) cursor = ig_node_next_sibling(ctx, cursor);
        else { ig_node_insert_before(ctx, rt->list_box, want, cursor); any_reordered = true; }
    }
    if (flip_rec) ig_anim_flip_play(ctx, rt->list_box, (any_kept && any_reordered) ? IG_DND_FLIP_SEC : 0.0f, IG_EASE_OUT_CUBIC);
    ig_mem_free(&rt->alloc, map); ig_mem_free(&rt->alloc, rt->entries);
    rt->entries = next; rt->count = next ? new_n : 0u;
    if (rt->has_pending_focus) {
        uint64_t fk = rt->pending_focus_key; bool fh = rt->pending_focus_handle;
        rt->has_pending_focus = false; dnd_focus_key(ctx, rt, fk, fh);
    }
}

static void ig_dnd_reconcile_effect(ig_ctx_t *ctx, void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    uint32_t idx = 0u;
    if (ig_sig_resolve(ctx, rt->list_sig, &idx)) {
        switch (ctx->sigs.kind[idx]) {
            case IG_VAL_BOOL: (void)ig_sig_get_bool(ctx, rt->list_sig); break; case IG_VAL_I32: (void)ig_sig_get_i32(ctx, rt->list_sig); break;
            case IG_VAL_F32:  (void)ig_sig_get_f32(ctx, rt->list_sig);  break; case IG_VAL_RGBA: (void)ig_sig_get_rgba(ctx, rt->list_sig); break;
            case IG_VAL_STR:  (void)ig_sig_get_str(ctx, rt->list_sig);  break; case IG_VAL_PTR: (void)ig_sig_get_ptr(ctx, rt->list_sig); break;
        }
    }
    ig_untrack_begin(ctx); dnd_reconcile_custom(ctx, rt); ig_untrack_end(ctx);
}

static void ig_dnd_cleanup(void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt) return;
    if (rt->drag_from >= 0) dnd_end_drag_state(rt->ctx, rt, false, false);
    ig_comp_ovl_set_open(rt->ctx, IG_OVL_SELECT, &rt->ovl_counted, false);
    if (rt->move_lid)   ig_node_off(rt->ctx, rt->win_root, rt->move_lid);
    if (rt->key_lid)    ig_node_off(rt->ctx, rt->win_root, rt->key_lid);
    if (rt->cancel_lid) ig_node_off(rt->ctx, rt->win_root, rt->cancel_lid);
    if (ig_node_is_alive(rt->ctx, rt->ghost)) ig_node_destroy(rt->ctx, rt->ghost);
    if (rt->custom_mode)
        for (uint32_t i = 0u; i < rt->count; i++)
            if (!ig_scope_is_null(rt->entries[i].scope) && ig_scope_is_alive(rt->ctx, rt->entries[i].scope))
                ig_scope_dispose(rt->ctx, rt->entries[i].scope);
    ig_alloc_t a = rt->alloc; ig_mem_free(&a, rt->entries); ig_mem_free(&a, rt);
}

static void dnd_build_ghost(ig_ctx_t *ctx, ig_dnd_rt_t *rt) {
    rt->ghost_w_px = ig_rem_px(&ctx->tokens, 18.0f);
    ig_builder_push(ctx, rt->portal_root);
    rt->ghost = ig_build_box(ctx, &(ig_box_t){
        .layout = { .pos = IG_POS_ABSOLUTE, .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.45f), .pad = ig_pad_xy_rem(0.75f, 0.45f),
                    .w = ig_rem(18.0f), .max_w = ig_rem(18.0f), .min_h = ig_rem(2.25f), .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f,
                    .elev = IG_ELEV_2, .inner_rim = 0.14f, .z_index = 900, .pointer_events = IG_PE_NONE },
    });
    ig_node_set_opacity(ctx, rt->ghost, 0.0f);
    ig_builder_pop(ctx);
    ig_a11y_set_states(ctx, rt->ghost, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_push(ctx, rt->ghost);
    ig_node_t gic = ig_build_icon(ctx, IG_ICON_MENU, &(ig_icon_spec_t){ .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY });
    ig_node_set_pointer_events(ctx, gic, IG_PE_NONE);
    uint32_t idx = 0u;
    if (ig_node_resolve(ctx, gic, &idx)) ctx->nodes.layout_hot[idx].flex_shrink = 0.0f;
    rt->ghost_lbl = ig_build_text(ctx, " ", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .non_selectable = true });
    ig_node_set_pointer_events(ctx, rt->ghost_lbl, IG_PE_NONE);
    if (ig_node_resolve(ctx, rt->ghost_lbl, &idx)) {
        ctx->nodes.layout_hot[idx].flex_grow = 1.0f;
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, idx);
        if (lx) lx->min_w = ig_px(0.0f);
    }
    ig_builder_pop(ctx);
    ig_node_on_layout(ctx, rt->portal_root, dnd_on_portal_layout, rt);
}

static void dnd_mount_legacy_rows(ig_ctx_t *ctx, ig_dnd_rt_t *rt, const ig_dnd_list_t *spec) {
    rt->entries = (ig_dnd_entry_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_dnd_entry_t));
    if (!rt->entries) return;
    rt->count = spec->count;
    ig_builder_push(ctx, rt->list_box);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *lbl = (spec->items && spec->items[i]) ? spec->items[i] : "";
        ig_node_t r = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f), .pad = ig_pad_xy_rem(0.75f, 0.45f),
                        .w = ig_pct(100.0f), .min_h = ig_px(24.0f) /* ig-lint-ok: WCAG 2.5.8 24px minimum target */ },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f,
                        .radius_rem = 0.50f, .inner_rim = 0.12f },
            .role   = IG_A11Y_ROLE_LISTITEM, .a11y_label = lbl[0] ? lbl : "Item",
        });
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_GRAB;
        ig_a11y_set_states(ctx, r, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, r);
        ig_build_icon(ctx, IG_ICON_MENU, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY });
        ig_node_t txt = ig_build_text(ctx, lbl, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        ig_builder_pop(ctx);
        ig_dnd_entry_t *e = &rt->entries[i];
        e->key = (uint64_t)i; e->row_node = r; e->lbl_node = txt;
        e->row_ud = (ig_dnd_row_ud_t *)ig_scope_alloc(ctx, sizeof(ig_dnd_row_ud_t));
        if (e->row_ud) { e->row_ud->rt = rt; e->row_ud->slot_idx = i; dnd_wire_row_events(ctx, rt, e); }
    }
    ig_builder_pop(ctx);
}

ig_node_t ig_build_dnd_list(ig_ctx_t *ctx, const ig_dnd_list_t *spec) {
    ig_len_t gap = (spec && spec->gap.unit != IG_LEN_AUTO) ? spec->gap : ig_rem(0.4f);
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .gap = gap, .w = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f) },
        .role   = IG_A11Y_ROLE_LIST, .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Reorderable list",
    });
    bool custom = (spec && spec->mount_row != NULL);
    if (!spec || ig_node_is_null(box) || (!custom && spec->count == 0u)) return box;
    ig_node_t wroot = ig_comp_find_win_root(ctx, box), proot = ig_comp_find_portal_root(ctx, box);
    if (ig_node_is_null(wroot)) wroot = box;
    if (ig_node_is_null(proot)) proot = wroot;
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_dnd_rt_t));
    if (!rt) return box;
    ig_scope_t own_sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_signal_attach_owned_scope(ctx, box, own_sc);
    ig_scope_push(ctx, own_sc);
    rt->alloc = ctx->alloc; rt->ctx = ctx; rt->owner_scope = own_sc; rt->list_box = box; rt->win_root = wroot; rt->portal_root = proot;
    rt->custom_mode = custom; rt->handle_only = spec->handle_only; rt->drag_from = -1; rt->drag_over = -1; rt->kb_grab_idx = -1;
    rt->static_count = spec->count; rt->items = spec->items; rt->order_sig = spec->order_sig; rt->list_sig = spec->list_sig;
    rt->count_fn = spec->count_fn; rt->key_fn = spec->key_fn; rt->label_fn = spec->label_fn; rt->mount_row = spec->mount_row;
    rt->on_move_item = spec->on_move_item; rt->on_reorder = spec->on_reorder; rt->ud = spec->ud;
    dnd_build_ghost(ctx, rt);
    if (custom) { if (!ig_sig_is_null(rt->list_sig)) ig_effect_create(ctx, ig_dnd_reconcile_effect, rt); else dnd_reconcile_custom(ctx, rt); }
    else dnd_mount_legacy_rows(ctx, rt, spec);
    rt->move_lid   = ig_node_on(ctx, wroot, IG_EV_POINTER_MOVE,   true, ig_dnd_on_move_over,      rt);
    rt->key_lid    = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,       true, ig_dnd_on_key_capture,    rt);
    rt->cancel_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_CANCEL, true, ig_dnd_on_pointer_cancel, rt);
    ig_on_cleanup(ctx, ig_dnd_cleanup, rt);
    ig_scope_pop(ctx);
    ctx->build_last = box;
    return box;
}
