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
    uint32_t           count;
    ig_tree_vis_t     *vis;
    uint32_t           vis_count;
    uint8_t           *visited;
    uint32_t          *next_sib;
    ig_tree_bucket_t  *buckets;
    uint32_t           bucket_cap;
    ig_sig_t           vis_count_sig;
    ig_sig_t           sel_id_sig;
    ig_sig_t           rev_sig;
    void             (*on_activate)(ig_ctx_t *ctx, uint32_t item_id, void *ud);
    void             (*on_toggle)(ig_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud);
    void              *ud;
};

typedef struct {
    ig_alloc_t    alloc;
    ig_tree_rt_t *rt;
    uint32_t      item_idx;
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
            .w    = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h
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
