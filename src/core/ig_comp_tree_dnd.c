#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 20. Collapsible Virtualized Tree View ==================== */

#define IG_TREE_MAX_DEPTH 64u

typedef struct {
    uint32_t item_idx;
    uint32_t depth;
} ig_tree_vis_t;

typedef struct {
    uint32_t parent_id;
    uint32_t head;
    uint32_t tail;
    uint8_t  used;
    uint8_t  expanded_done;
} ig_tree_bucket_t;

struct ig_tree_rt {
    ig_alloc_t         alloc;
    ig_ctx_t          *ctx;
    ig_node_t          scroll_box;
    ig_virtual_list_t *vl;
    ig_tree_item_t    *items;
    uint32_t            count;
    ig_tree_vis_t     *vis;
    uint32_t            vis_count;
    uint8_t            *visited;
    uint32_t           *next_sib;
    ig_tree_bucket_t  *buckets;
    uint32_t            bucket_cap;
    ig_sig_t           vis_count_sig;
    ig_sig_t           sel_id_sig;
    ig_sig_t           rev_sig;
    void              (*on_activate)(ig_ctx_t *ctx, uint32_t item_id, void *ud);
    void              (*on_toggle)(ig_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud);
    void               *ud;
};

typedef struct {
    ig_alloc_t    alloc;
    ig_tree_rt_t *rt;
    uint32_t       item_idx;
} ig_tree_row_ud_t;

static void ig_tree_cleanup(void *ud) {
    ig_tree_rt_t *rt = (ig_tree_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->vis);
    ig_mem_free(&a, rt->visited);
    ig_mem_free(&a, rt->next_sib);
    ig_mem_free(&a, rt->buckets);
    ig_mem_free(&a, rt);
}

static void ig_tree_row_ud_free(void *ud) {
    ig_tree_row_ud_t *u = (ig_tree_row_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static ig_tree_bucket_t *tree_bucket_find(ig_tree_rt_t *rt, uint32_t parent_id, bool create) {
    if (!rt->buckets || rt->bucket_cap == 0u) return NULL;
    uint32_t mask = rt->bucket_cap - 1u;
    uint32_t slot = (parent_id * 2654435761u) & mask;
    for (uint32_t probe = 0u; probe < rt->bucket_cap; probe++) {
        ig_tree_bucket_t *b = &rt->buckets[slot];
        if (!b->used) {
            if (!create) return NULL;
            b->parent_id     = parent_id;
            b->head          = IG_INVALID_IDX;
            b->tail          = IG_INVALID_IDX;
            b->used          = 1u;
            b->expanded_done = 0u;
            return b;
        }
        if (b->parent_id == parent_id) return b;
        slot = (slot + 1u) & mask;
    }
    return NULL;
}

static void tree_flatten_rec(ig_tree_rt_t *rt, uint32_t parent_id, uint32_t depth) {
    if (depth >= IG_TREE_MAX_DEPTH || rt->vis_count >= rt->count) return;
    ig_tree_bucket_t *b = tree_bucket_find(rt, parent_id, false);
    if (!b || b->expanded_done) return;
    b->expanded_done = 1u;
    for (uint32_t cur = b->head; cur != IG_INVALID_IDX && rt->vis_count < rt->count; cur = rt->next_sib[cur]) {
        if (rt->visited[cur]) continue;
        rt->visited[cur] = 1u;
        rt->vis[rt->vis_count].item_idx = cur;
        rt->vis[rt->vis_count].depth    = depth;
        rt->vis_count++;
        if (rt->items[cur].has_children && rt->items[cur].expanded && depth + 1u < IG_TREE_MAX_DEPTH) {
            tree_flatten_rec(rt, rt->items[cur].id, depth + 1u);
        }
    }
}

static void tree_rebuild_visible(ig_ctx_t *ctx, ig_tree_rt_t *rt) {
    rt->vis_count = 0u;
    if (rt->count > 0u && rt->items && rt->vis && rt->visited && rt->next_sib && rt->buckets && rt->bucket_cap > 0u) {
        memset(rt->visited, 0, (size_t)rt->count);
        memset(rt->buckets, 0, (size_t)rt->bucket_cap * sizeof(ig_tree_bucket_t));
        for (uint32_t i = 0u; i < rt->count; i++) {
            rt->next_sib[i] = IG_INVALID_IDX;
            ig_tree_bucket_t *b = tree_bucket_find(rt, rt->items[i].parent_id, true);
            if (!b) continue;
            if (b->head == IG_INVALID_IDX) {
                b->head = i;
                b->tail = i;
            } else {
                rt->next_sib[b->tail] = i;
                b->tail               = i;
            }
        }
        tree_flatten_rec(rt, 0u, 0u);
    }
    ig_node_t scroll_box = rt->scroll_box;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, rt->vis_count_sig, (int32_t)rt->vis_count);
        ig_sig_set_i32(ctx, rt->rev_sig, ig_sig_get_i32(ctx, rt->rev_sig) + 1);
    }
    if (ig_node_is_alive(ctx, scroll_box) && rt->vl) ig_virtual_list_sync(ctx, rt->vl);
}

static uint64_t tree_virt_key(uint32_t index, void *ud) {
    ig_tree_rt_t *rt = (ig_tree_rt_t *)ud;
    if (index >= rt->vis_count) return (uint64_t)index;
    uint32_t ii = rt->vis[index].item_idx;
    /* Include expanded bit + rev so toggling updates chevron & selection cleanly */
    uint64_t exp = rt->items[ii].expanded ? 1u : 0u;
    uint64_t sel = (!ig_sig_is_null(rt->sel_id_sig) &&
                    (uint32_t)ig_sig_get_i32(rt->ctx, rt->sel_id_sig) == rt->items[ii].id) ? 1u : 0u;
    return ((uint64_t)rt->items[ii].id << 8) | (exp << 1) | sel;
}

static void tree_on_chev_click(ig_ev_t *ev, void *ud) {
    ig_tree_row_ud_t *u = (ig_tree_row_ud_t *)ud;
    ig_tree_rt_t *rt = u->rt;
    ig_tree_item_t *it = &rt->items[u->item_idx];
    ev->stop_propagation = true;
    if (it->has_children) {
        it->expanded = !it->expanded;
        uint32_t item_id = it->id;
        bool expanded = it->expanded;
        void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
        void *cb_ud = rt->ud;
        ig_node_t scroll_box = rt->scroll_box;
        tree_rebuild_visible(ev->ctx, rt);
        if (on_toggle && ig_node_is_alive(ev->ctx, scroll_box)) {
            on_toggle(ev->ctx, item_id, expanded, cb_ud);
        }
    }
}

static void tree_on_row_click(ig_ev_t *ev, void *ud) {
    ig_tree_row_ud_t *u = (ig_tree_row_ud_t *)ud;
    ig_tree_rt_t *rt = u->rt;
    ig_tree_item_t *it = &rt->items[u->item_idx];
    uint32_t item_id = it->id;
    bool has_children = it->has_children;
    bool expanded = it->expanded;
    void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
    void (*on_activate)(ig_ctx_t *, uint32_t, void *)     = rt->on_activate;
    void *cb_ud = rt->ud;
    ig_node_t scroll_box = rt->scroll_box;
    if (has_children) {
        it->expanded = !it->expanded;
        expanded = it->expanded;
    }
    ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)item_id);
    if (!ig_node_is_alive(ev->ctx, scroll_box)) return;
    tree_rebuild_visible(ev->ctx, rt);
    if (!ig_node_is_alive(ev->ctx, scroll_box)) return;
    ig_focus_set(ev->ctx, scroll_box);
    if (!ig_node_is_alive(ev->ctx, scroll_box)) return;
    if (has_children) {
        if (on_toggle) on_toggle(ev->ctx, item_id, expanded, cb_ud);
    } else if (on_activate) {
        on_activate(ev->ctx, item_id, cb_ud);
    }
}

static void tree_mount_row(ig_ctx_t *ctx, ig_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key;
    ig_tree_rt_t *rt = (ig_tree_rt_t *)ud;
    if (index >= rt->vis_count) return;
    uint32_t ii    = rt->vis[index].item_idx;
    uint32_t depth = rt->vis[index].depth;
    const ig_tree_item_t *it = &rt->items[ii];
    bool sel = ((uint32_t)ig_sig_get_i32(ctx, rt->sel_id_sig) == it->id);

    IG_MOUNT(ctx, row_container) {
        ig_node_t r = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.4f),
                        .pad = ig_pad_trbl_rem(0.15f, 1.10f, 0.15f, 0.45f + (float)depth * 1.1f),
                        .w = ig_auto(), .min_w = ig_pct(100.0f), .h = ig_pct(100.0f), .min_h = ig_rem(2.15f) },
            .style  = { .bg_tok = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE, .radius_rem = 0.35f },
            .role   = IG_A11Y_ROLE_TREEITEM, .a11y_label = it->label ? it->label : "Item",
        });
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_POINTER;
        ig_a11y_set_states(ctx, r, IG_A11Y_STATE_SELECTED, sel);
        if (it->has_children) ig_a11y_set_states(ctx, r, IG_A11Y_STATE_EXPANDED, it->expanded);

        ig_tree_row_ud_t *ru = (ig_tree_row_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tree_row_ud_t));
        if (ru) {
            ru->alloc = ctx->alloc; ru->rt = rt; ru->item_idx = ii;
            ig_on_cleanup(ctx, ig_tree_row_ud_free, ru);
            ig_node_on(ctx, r, IG_EV_CLICK, false, tree_on_row_click, ru);
        }

        ig_builder_push(ctx, r);
        if (it->has_children) {
            ig_node_t ch = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_rem(1.3f), .h = ig_rem(1.3f), .align_x = IG_CENTER, .align_y = IG_CENTER },
            });
            ig_builder_push(ctx, ch);
            ig_build_icon(ctx, it->expanded ? IG_ICON_CHEVRON_DOWN : IG_ICON_CHEVRON_RIGHT,
                           &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_SECONDARY });
            ig_builder_pop(ctx);
            if (ru) ig_node_on(ctx, ch, IG_EV_CLICK, false, tree_on_chev_click, ru);
        } else {
            ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_rem(1.3f), .h = ig_rem(1.0f) } });
        }
        if (it->icon != IG_ICON_NONE) {
            ig_build_icon(ctx, it->icon, &(ig_icon_spec_t){
                .size_rem = 0.95f, .fg_tok = it->has_children ? IG_TOK_ACCENT_FG : IG_TOK_FG_SECONDARY,
            });
        }
        ig_node_t tlbl = ig_build_text(ctx, it->label ? it->label : "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY });
        uint32_t tlidx = 0u;
        if (ig_node_resolve(ctx, tlbl, &tlidx)) ctx->nodes.layout_hot[tlidx].flex_shrink = 0.0f;
        if (it->badge && it->badge[0]) {
            ig_build_spacer(ctx);
            ig_build_badge(ctx, &(ig_badge_t){ .text = it->badge, .tone = IG_TONE_MUTED });
        }
        ig_builder_pop(ctx);
    }
}

static void tree_on_key(ig_ev_t *ev, void *ud) {
    ig_tree_rt_t *rt = (ig_tree_rt_t *)ud;
    if (rt->vis_count == 0u) return;
    uint32_t sel_id = (uint32_t)ig_sig_get_i32(ev->ctx, rt->sel_id_sig);
    int32_t cur_v = -1;
    for (uint32_t i = 0u; i < rt->vis_count; i++) {
        if (rt->items[rt->vis[i].item_idx].id == sel_id) { cur_v = (int32_t)i; break; }
    }
    if (cur_v < 0) cur_v = 0;
    uint32_t ii = rt->vis[cur_v].item_idx;
    ig_tree_item_t *it = &rt->items[ii];

    ig_node_t scroll_box = rt->scroll_box;
    if (ev->key == IG_KEY_DOWN) {
        if (cur_v + 1 < (int32_t)rt->vis_count) {
            ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v + 1].item_idx].id);
            if (ig_node_is_alive(ev->ctx, scroll_box)) tree_rebuild_visible(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_UP) {
        if (cur_v > 0) {
            ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v - 1].item_idx].id);
            if (ig_node_is_alive(ev->ctx, scroll_box)) tree_rebuild_visible(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_RIGHT) {
        ev->prevent_default = true;
        if (it->has_children && !it->expanded) {
            uint32_t item_id = it->id;
            void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
            void *cb_ud = rt->ud;
            it->expanded = true;
            tree_rebuild_visible(ev->ctx, rt);
            if (on_toggle && ig_node_is_alive(ev->ctx, scroll_box)) {
                on_toggle(ev->ctx, item_id, true, cb_ud);
            }
        } else if (cur_v + 1 < (int32_t)rt->vis_count && rt->vis[cur_v + 1].depth > rt->vis[cur_v].depth) {
            ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)rt->items[rt->vis[cur_v + 1].item_idx].id);
            if (ig_node_is_alive(ev->ctx, scroll_box)) tree_rebuild_visible(ev->ctx, rt);
        }
    } else if (ev->key == IG_KEY_LEFT) {
        ev->prevent_default = true;
        if (it->has_children && it->expanded) {
            uint32_t item_id = it->id;
            void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
            void *cb_ud = rt->ud;
            it->expanded = false;
            tree_rebuild_visible(ev->ctx, rt);
            if (on_toggle && ig_node_is_alive(ev->ctx, scroll_box)) {
                on_toggle(ev->ctx, item_id, false, cb_ud);
            }
        } else if (it->parent_id != 0u) {
            ig_sig_set_i32(ev->ctx, rt->sel_id_sig, (int32_t)it->parent_id);
            if (ig_node_is_alive(ev->ctx, scroll_box)) tree_rebuild_visible(ev->ctx, rt);
        }
    } else if (ev->key == IG_KEY_ENTER) {
        ev->prevent_default = true;
        if (it->has_children) {
            uint32_t item_id = it->id;
            it->expanded = !it->expanded;
            bool expanded = it->expanded;
            void (*on_toggle)(ig_ctx_t *, uint32_t, bool, void *) = rt->on_toggle;
            void *cb_ud = rt->ud;
            tree_rebuild_visible(ev->ctx, rt);
            if (on_toggle && ig_node_is_alive(ev->ctx, scroll_box)) {
                on_toggle(ev->ctx, item_id, expanded, cb_ud);
            }
        } else if (rt->on_activate) {
            uint32_t item_id = it->id;
            void (*on_activate)(ig_ctx_t *, uint32_t, void *) = rt->on_activate;
            void *cb_ud = rt->ud;
            on_activate(ev->ctx, item_id, cb_ud);
        }
    }
}

ig_node_t ig_build_tree(ig_ctx_t *ctx, const ig_tree_t *spec) {
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .fill = spec ? spec->fill : false,
            .w    = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (spec && spec->h.unit != IG_LEN_AUTO) ? spec->h
                  : ((spec && spec->fill) ? ig_grow(1.0f) : ig_rem(14.0f)),
        },
        .style = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                   .border_w = 0.0f, .radius_rem = 0.55f, .elev = IG_ELEV_1,
                   .inner_rim = 0.14f },
        .role  = IG_A11Y_ROLE_TREE,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Tree view",
    });
    if (!spec || ig_node_is_null(box)) return box;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        ctx->nodes.layout_hot[bidx].flags |= (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW);
    }
    ig_a11y_set_states(ctx, box, IG_A11Y_STATE_FOCUSABLE, true);

    ig_tree_rt_t *rt = (ig_tree_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tree_rt_t));
    if (!rt) return box;
    rt->alloc         = ctx->alloc;
    rt->ctx           = ctx;
    rt->scroll_box    = box;
    rt->items         = spec->items;
    rt->count         = spec->count;
    {
        uint32_t ncnt = spec->count ? spec->count : 1u;
        uint32_t bcap = 16u;
        while (bcap < ncnt * 2u && bcap < (1u << 28)) bcap <<= 1u;
        rt->vis        = (ig_tree_vis_t *)ig_mem_calloc(&ctx->alloc, ncnt, sizeof(ig_tree_vis_t));
        rt->visited    = (uint8_t *)ig_mem_calloc(&ctx->alloc, ncnt, sizeof(uint8_t));
        rt->next_sib   = (uint32_t *)ig_mem_calloc(&ctx->alloc, ncnt, sizeof(uint32_t));
        rt->buckets    = (ig_tree_bucket_t *)ig_mem_calloc(&ctx->alloc, bcap, sizeof(ig_tree_bucket_t));
        rt->bucket_cap = rt->buckets ? bcap : 0u;
    }
    rt->vis_count_sig = ig_sig_i32(ctx, 0);
    rt->rev_sig       = ig_sig_i32(ctx, 0);
    rt->sel_id_sig    = !ig_sig_is_null(spec->selected_id)
                      ? spec->selected_id : ig_sig_i32(ctx, spec->count > 0u ? (int32_t)spec->items[0].id : 0);
    rt->on_activate   = spec->on_activate;
    rt->on_toggle     = spec->on_toggle;
    rt->ud            = spec->ud;

    float rh = spec->row_height_rem > 0.5f ? spec->row_height_rem : 2.25f;
    ig_on_cleanup(ctx, ig_tree_cleanup, rt);
    rt->vl = ig_virtual_list_create(ctx, box, rt->vis_count_sig, rh, 3u, tree_virt_key, tree_mount_row, rt);
    tree_rebuild_visible(ctx, rt);
    ig_node_on(ctx, box, IG_EV_KEY_DOWN, false, tree_on_key, rt);

    ctx->build_last = box;
    return box;
}

/* ==================== 21. Drag-and-Drop Reorderable List with Floating Ghost ==================== */

typedef struct {
    ig_alloc_t  alloc;
    ig_ctx_t   *ctx;
    ig_node_t   list_box;
    ig_node_t   win_root;
    ig_node_t   ghost;
    ig_node_t   ghost_lbl;
    ig_node_t  *rows;
    ig_node_t  *lbls;
    const char **items;
    uint32_t     count;
    int32_t      drag_from;
    int32_t      drag_over;
    int32_t      kb_grab_idx;
    uint32_t     move_lid;
    void       (*on_reorder)(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud);
    void        *ud;
} ig_dnd_rt_t;

typedef struct {
    ig_alloc_t   alloc;
    ig_dnd_rt_t *rt;
    uint32_t      slot_idx;
} ig_dnd_row_ud_t;

static void ig_dnd_cleanup(void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt) return;
    if (rt->move_lid) ig_node_off(rt->ctx, rt->win_root, rt->move_lid);
    if (ig_node_is_alive(rt->ctx, rt->ghost)) ig_node_destroy(rt->ctx, rt->ghost);
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->rows);
    ig_mem_free(&a, rt->lbls);
    ig_mem_free(&a, rt);
}

static void ig_dnd_ud_free(void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void ig_dnd_refresh_labels(ig_ctx_t *ctx, ig_dnd_rt_t *rt) {
    for (uint32_t i = 0u; i < rt->count; i++) {
        const char *txt = rt->items[i] ? rt->items[i] : "";
        ig_node_set_text(ctx, rt->lbls[i], txt);
        ig_a11y_set_label(ctx, rt->rows[i], txt);
        bool is_src  = ((int32_t)i == rt->drag_from);
        bool is_dst  = (rt->drag_from >= 0 && (int32_t)i == rt->drag_over && rt->drag_over != rt->drag_from);
        bool is_grab = ((int32_t)i == rt->kb_grab_idx);
        ig_node_set_opacity(ctx, rt->rows[i], is_src ? 0.45f : 1.0f);
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, rt->rows[i], &ridx)) {
            ig_style_hot_t *sh = &ctx->nodes.style_hot[ridx];
            sh->bg_kind     = (uint8_t)IG_BG_SOLID;
            sh->bg_tok      = (uint8_t)((is_dst || is_grab) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED);
            sh->border_w    = is_grab ? 2.0f : 1.0f;
            sh->border_tok  = (uint8_t)(is_grab ? IG_TOK_ACCENT : IG_TOK_BORDER_SUBTLE);
            sh->inner_rim_q = (uint8_t)(0.12f * 255.0f + 0.5f);
            ig_node_mark_dirty(ctx, rt->rows[i], IG_DIRTY_PAINT);
        }
        ig_a11y_set_states(ctx, rt->rows[i], IG_A11Y_STATE_SELECTED, is_grab);
    }
}

static void ig_dnd_move_item(ig_ctx_t *ctx, ig_dnd_rt_t *rt, int32_t from, int32_t to, bool focus_dst) {
    if (from < 0 || to < 0 || from == to ||
        (uint32_t)from >= rt->count || (uint32_t)to >= rt->count) return;
    void (*on_reorder)(ig_ctx_t *, uint32_t, uint32_t, void *) = rt->on_reorder;
    void *cb_ud = rt->ud;
    ig_node_t dst_row = rt->rows[to];
    const char *moved = rt->items[from];
    if (from < to) {
        for (int32_t i = from; i < to; i++) rt->items[i] = rt->items[i + 1];
    } else {
        for (int32_t i = from; i > to; i--) rt->items[i] = rt->items[i - 1];
    }
    rt->items[to] = moved;
    ig_dnd_refresh_labels(ctx, rt);
    if (focus_dst && ig_node_is_alive(ctx, dst_row)) {
        ig_focus_set(ctx, dst_row);
    }
    if (on_reorder && ig_node_is_alive(ctx, dst_row)) {
        on_reorder(ctx, (uint32_t)from, (uint32_t)to, cb_ud);
    }
}

static void ig_dnd_row_key(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u->rt;
    if (!rt || rt->count == 0u) return;
    int32_t slot = (int32_t)u->slot_idx;

    if (ev->key == IG_KEY_SPACE) {
        rt->kb_grab_idx = (rt->kb_grab_idx == slot) ? -1 : slot;
        ig_dnd_refresh_labels(ev->ctx, rt);
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        return;
    }
    if ((ev->key == IG_KEY_ENTER || ev->key == IG_KEY_ESCAPE) && rt->kb_grab_idx >= 0) {
        rt->kb_grab_idx = -1;
        ig_dnd_refresh_labels(ev->ctx, rt);
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        return;
    }
    if (ev->key == IG_KEY_UP || ev->key == IG_KEY_DOWN) {
        int32_t d   = (ev->key == IG_KEY_UP) ? -1 : 1;
        int32_t dst = slot + d;
        if (dst < 0 || (uint32_t)dst >= rt->count) {
            ev->prevent_default = true;
            return;
        }
        bool reorder = ((ev->mods & IG_MOD_ALT) != 0u) || (rt->kb_grab_idx == slot);
        ev->prevent_default  = true;
        ev->stop_propagation = true;
        if (reorder) {
            if (rt->kb_grab_idx == slot) rt->kb_grab_idx = dst;
            ig_dnd_move_item(ev->ctx, rt, slot, dst, true);
        } else {
            ig_focus_set(ev->ctx, rt->rows[dst]);
        }
    }
}

static void ig_dnd_row_blur(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u->rt;
    if (!rt || rt->kb_grab_idx < 0) return;
    ig_node_t cur = ig_focus_get(ev->ctx);
    for (uint32_t i = 0u; i < rt->count; i++) {
        if (ig_node_eq(cur, rt->rows[i])) return;
    }
    rt->kb_grab_idx = -1;
    ig_dnd_refresh_labels(ev->ctx, rt);
}

static void ig_dnd_on_start(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u->rt;
    rt->drag_from = (int32_t)u->slot_idx;
    rt->drag_over = (int32_t)u->slot_idx;
    ig_node_set_text(ev->ctx, rt->ghost_lbl, rt->items[u->slot_idx] ? rt->items[u->slot_idx] : "");
    uint32_t gidx = 0u;
    if (ig_node_resolve(ev->ctx, rt->ghost, &gidx)) {
        ev->ctx->nodes.layout_hot[gidx].display = (uint8_t)IG_DISPLAY_FLEX;
        ig_layout_ext_t *glx = ig_node_layout_ext_ensure(ev->ctx, gidx);
        if (glx) {
            ig_rect_t pr = ig_node_rect(ev->ctx, ig_node_parent(ev->ctx, rt->ghost));
            float gx = ev->x - pr.x + 10.0f;
            float gy = ev->y - pr.y - 16.0f;
            if (pr.w > 1.0f && pr.h > 1.0f) {
                ig_rect_t gr = ig_node_rect(ev->ctx, rt->ghost);
                float gw = gr.w > 1.0f ? gr.w : fminf(120.0f, pr.w);
                float gh = gr.h > 1.0f ? gr.h : fminf(32.0f, pr.h);
                gx = ig_clampf(gx, 0.0f, fmaxf(0.0f, pr.w - gw));
                gy = ig_clampf(gy, 0.0f, fmaxf(0.0f, pr.h - gh));
            }
            glx->inset_x = ig_px(gx);
            glx->inset_y = ig_px(gy);
        }
        ig_node_mark_dirty(ev->ctx, rt->ghost, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    ig_dnd_refresh_labels(ev->ctx, rt);
}

static void ig_dnd_on_move_over(ig_ev_t *ev, void *ud) {
    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->list_box) || rt->drag_from < 0) return;
    uint32_t gidx = 0u;
    if (ig_node_resolve(ev->ctx, rt->ghost, &gidx)) {
        ig_layout_ext_t *glx = ig_node_layout_ext_ensure(ev->ctx, gidx);
        if (glx) {
            ig_rect_t pr = ig_node_rect(ev->ctx, ig_node_parent(ev->ctx, rt->ghost));
            float gx = ev->x - pr.x + 10.0f;
            float gy = ev->y - pr.y - 16.0f;
            if (pr.w > 1.0f && pr.h > 1.0f) {
                ig_rect_t gr = ig_node_rect(ev->ctx, rt->ghost);
                float gw = gr.w > 1.0f ? gr.w : fminf(120.0f, pr.w);
                float gh = gr.h > 1.0f ? gr.h : fminf(32.0f, pr.h);
                gx = ig_clampf(gx, 0.0f, fmaxf(0.0f, pr.w - gw));
                gy = ig_clampf(gy, 0.0f, fmaxf(0.0f, pr.h - gh));
            }
            glx->inset_x = ig_px(gx);
            glx->inset_y = ig_px(gy);
        }
        ig_node_mark_dirty(ev->ctx, rt->ghost, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    for (uint32_t i = 0u; i < rt->count; i++) {
        ig_rect_t r = ig_node_rect(ev->ctx, rt->rows[i]);
        if (ev->y >= r.y && ev->y <= r.y + r.h) {
            if (rt->drag_over != (int32_t)i) {
                rt->drag_over = (int32_t)i;
                ig_dnd_refresh_labels(ev->ctx, rt);
            }
            break;
        }
    }
}

static void ig_dnd_on_drop_row(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    u->rt->drag_over = (int32_t)u->slot_idx;
    ev->drop_accepted = true;
}

static void ig_dnd_on_end(ig_ev_t *ev, void *ud) {
    ig_dnd_row_ud_t *u = (ig_dnd_row_ud_t *)ud;
    ig_dnd_rt_t *rt = u->rt;
    int32_t from = rt->drag_from;
    int32_t to   = rt->drag_over;
    for (uint32_t i = 0u; i < rt->count; i++) {
        ig_rect_t r = ig_node_rect(ev->ctx, rt->rows[i]);
        if (ev->y >= r.y && ev->y <= r.y + r.h) {
            to = (int32_t)i;
            break;
        }
    }
    rt->drag_from = -1;
    rt->drag_over = -1;
    ig_node_set_display(ev->ctx, rt->ghost, IG_DISPLAY_NONE);

    if (from >= 0 && to >= 0 && from != to &&
        (uint32_t)from < rt->count && (uint32_t)to < rt->count) {
        ig_dnd_move_item(ev->ctx, rt, from, to, false);
    } else {
        ig_dnd_refresh_labels(ev->ctx, rt);
    }
}

ig_node_t ig_build_dnd_list(ig_ctx_t *ctx, const ig_dnd_list_t *spec) {
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.4f),
                    .w = (spec && spec->w.unit != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f) },
        .role   = IG_A11Y_ROLE_LIST,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Reorderable list",
    });
    if (!spec || spec->count == 0u || ig_node_is_null(box)) return box;

    ig_node_t wroot = ig_comp_find_win_root(ctx, box);
    if (ig_node_is_null(wroot)) wroot = box;
    ig_node_t proot = ig_comp_find_portal_root(ctx, box);
    if (ig_node_is_null(proot)) proot = wroot;

    ig_dnd_rt_t *rt = (ig_dnd_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_dnd_rt_t));
    if (!rt) return box;
    rt->alloc      = ctx->alloc;
    rt->ctx        = ctx;
    rt->list_box   = box;
    rt->win_root   = wroot;
    rt->items      = spec->items;
    rt->count      = spec->count;
    rt->drag_from  = -1;
    rt->drag_over  = -1;
    rt->kb_grab_idx = -1;
    rt->on_reorder = spec->on_reorder;
    rt->ud         = spec->ud;
    rt->rows       = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_node_t));
    rt->lbls       = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->count, sizeof(ig_node_t));

    /* Floating ghost card under nearest portal root (or window root) */
    rt->ghost = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, rt->ghost);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display     = IG_DISPLAY_NONE;
        li.pos         = IG_POS_ABSOLUTE;
        li.dir         = IG_DIR_ROW;
        li.align_items = IG_CENTER;
        li.gap_x       = ig_rem(0.45f);
        li.pad         = ig_pad_xy_rem(0.75f, 0.4f);
        ig_node_set_layout(ctx, rt->ghost, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_tok         = IG_TOK_ACCENT;
        st.radius         = ig_radii_all(ctx->tokens.rad_md);
        st.elev           = IG_ELEV_3;
        st.opacity        = 0.90f;
        st.z_index        = 900;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->ghost, &st);
    }
    ig_builder_push(ctx, rt->ghost);
    ig_build_icon(ctx, IG_ICON_MENU, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_ON });
    rt->ghost_lbl = ig_build_text(ctx, "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_ON });
    ig_builder_pop(ctx);

    ig_builder_push(ctx, box);
    for (uint32_t i = 0u; i < spec->count; i++) {
        const char *lbl = spec->items[i] ? spec->items[i] : "";
        ig_node_t r = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
                        .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f), .min_h = ig_rem(2.35f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f, .inner_rim = 0.12f },
            .role   = IG_A11Y_ROLE_LISTITEM, .a11y_label = lbl,
        });
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, r, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_GRAB;
        ig_a11y_set_states(ctx, r, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, r);
        ig_build_icon(ctx, IG_ICON_MENU, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_FG_SECONDARY });
        rt->lbls[i] = ig_build_text(ctx, lbl, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        ig_builder_pop(ctx);
        rt->rows[i] = r;

        ig_dnd_row_ud_t *ru = (ig_dnd_row_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_dnd_row_ud_t));
        if (ru) {
            ru->alloc = ctx->alloc; ru->rt = rt; ru->slot_idx = i;
            ig_on_cleanup(ctx, ig_dnd_ud_free, ru);
            ig_node_set_draggable(ctx, r, true, 0xD1D10001u, ru);
            ig_node_on(ctx, r, IG_EV_DRAG_START, false, ig_dnd_on_start,    ru);
            ig_node_on(ctx, r, IG_EV_DROP,       false, ig_dnd_on_drop_row, ru);
            ig_node_on(ctx, r, IG_EV_DRAG_END,   false, ig_dnd_on_end,      ru);
            ig_node_on(ctx, r, IG_EV_KEY_DOWN,   false, ig_dnd_row_key,     ru);
            ig_node_on(ctx, r, IG_EV_BLUR,       false, ig_dnd_row_blur,    ru);
        }
    }
    ig_builder_pop(ctx);

    rt->move_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_MOVE, true, ig_dnd_on_move_over, rt);
    ig_on_cleanup(ctx, ig_dnd_cleanup, rt);
    ctx->build_last = box;
    return box;
}

