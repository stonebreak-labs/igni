#include "ig_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Growable SoA Helpers ==================== */

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void *ig_grow_array_raw(const ig_alloc_t *a, void *ptr, uint32_t old_cap, uint32_t new_cap, size_t elem_sz) {
    uint8_t *np = (uint8_t *)ig_mem_realloc(a, ptr, (size_t)new_cap * elem_sz);
    if (!np) return NULL;
    if (new_cap > old_cap) {
        memset(np + (size_t)old_cap * elem_sz, 0, (size_t)(new_cap - old_cap) * elem_sz);
    }
    return np;
}

#define IG_GROW_ARRAY(alloc, ptr, old_cap, new_cap, type) \
    do { \
        type *_np = (type *)ig_grow_array_raw((alloc), (ptr), (old_cap), (new_cap), sizeof(type)); \
        if (!_np) return false; \
        (ptr) = _np; \
    } while (0)

static size_t ig_align64(size_t v) {
    return (v + 63u) & ~(size_t)63u;
}

static bool ig_nodes_grow_to(ig_ctx_t *ctx, uint32_t ncap) {
    ig_nodes_soa_t *n = &ctx->nodes;
    if (ncap <= n->cap) return true;
    if (ncap > IG_HANDLE_MAX_SLOTS) return false;

    const ig_alloc_t *a = &ctx->alloc;
    uint32_t copy_n = n->count;

    size_t off = 0u;
    size_t o_alive     = off; off = ig_align64(off + (size_t)ncap * sizeof(uint8_t));
    size_t o_dirty     = off; off = ig_align64(off + (size_t)ncap * sizeof(uint8_t));
    size_t o_kind      = off; off = ig_align64(off + (size_t)ncap * sizeof(uint8_t));
    size_t o_draggable = off; off = ig_align64(off + (size_t)ncap * sizeof(uint8_t));
    size_t o_gen       = off; off = ig_align64(off + (size_t)ncap * sizeof(uint16_t));
    size_t o_win       = off; off = ig_align64(off + (size_t)ncap * sizeof(uint16_t));
    size_t o_parent    = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_fchild    = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_lchild    = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_psib      = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_nsib      = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_ccount    = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_scope     = off; off = ig_align64(off + (size_t)ncap * sizeof(ig_scope_t));
    size_t o_sprev     = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_snext     = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_owned     = off; off = ig_align64(off + (size_t)ncap * sizeof(ig_scope_t));
    size_t o_ev        = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_cidx      = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_aidx      = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_sxidx     = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_lxidx     = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_midx      = off; off = ig_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_lhot      = off; off = ig_align64(off + (size_t)ncap * sizeof(ig_layout_hot_t));
    size_t o_lout      = off; off = ig_align64(off + (size_t)ncap * sizeof(ig_layout_out_t));
    size_t o_shot      = off; off = ig_align64(off + (size_t)ncap * sizeof(ig_style_hot_t));

    uint8_t *slab = (uint8_t *)ig_mem_realloc(a, NULL, off);
    if (!slab) return false;

    uint8_t         *n_alive     = (uint8_t *)(slab + o_alive);
    uint8_t         *n_dirty     = (uint8_t *)(slab + o_dirty);
    uint8_t         *n_kind      = (uint8_t *)(slab + o_kind);
    uint8_t         *n_draggable = (uint8_t *)(slab + o_draggable);
    uint16_t        *n_gen       = (uint16_t *)(slab + o_gen);
    uint16_t        *n_win       = (uint16_t *)(slab + o_win);
    uint32_t        *n_parent    = (uint32_t *)(slab + o_parent);
    uint32_t        *n_fchild    = (uint32_t *)(slab + o_fchild);
    uint32_t        *n_lchild    = (uint32_t *)(slab + o_lchild);
    uint32_t        *n_psib      = (uint32_t *)(slab + o_psib);
    uint32_t        *n_nsib      = (uint32_t *)(slab + o_nsib);
    uint32_t        *n_ccount    = (uint32_t *)(slab + o_ccount);
    ig_scope_t      *n_scope     = (ig_scope_t *)(slab + o_scope);
    uint32_t        *n_sprev     = (uint32_t *)(slab + o_sprev);
    uint32_t        *n_snext     = (uint32_t *)(slab + o_snext);
    ig_scope_t      *n_owned     = (ig_scope_t *)(slab + o_owned);
    uint32_t        *n_ev        = (uint32_t *)(slab + o_ev);
    uint32_t        *n_cidx      = (uint32_t *)(slab + o_cidx);
    uint32_t        *n_aidx      = (uint32_t *)(slab + o_aidx);
    uint32_t        *n_sxidx     = (uint32_t *)(slab + o_sxidx);
    uint32_t        *n_lxidx     = (uint32_t *)(slab + o_lxidx);
    uint32_t        *n_midx      = (uint32_t *)(slab + o_midx);
    ig_layout_hot_t *n_lhot      = (ig_layout_hot_t *)(slab + o_lhot);
    ig_layout_out_t *n_lout      = (ig_layout_out_t *)(slab + o_lout);
    ig_style_hot_t  *n_shot      = (ig_style_hot_t *)(slab + o_shot);

    if (copy_n > 0u && n->hot_slab) {
        memcpy(n_alive,     n->alive,          (size_t)copy_n * sizeof(uint8_t));
        memcpy(n_dirty,     n->dirty,          (size_t)copy_n * sizeof(uint8_t));
        memcpy(n_kind,      n->kind,           (size_t)copy_n * sizeof(uint8_t));
        memcpy(n_draggable, n->draggable,      (size_t)copy_n * sizeof(uint8_t));
        memcpy(n_gen,       n->generation,     (size_t)copy_n * sizeof(uint16_t));
        memcpy(n_win,       n->window_idx,     (size_t)copy_n * sizeof(uint16_t));
        memcpy(n_parent,    n->parent,         (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_fchild,    n->first_child,    (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_lchild,    n->last_child,     (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_psib,      n->prev_sib,       (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_nsib,      n->next_sib,       (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_ccount,    n->child_count,    (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_scope,     n->scope,          (size_t)copy_n * sizeof(ig_scope_t));
        memcpy(n_sprev,     n->scope_prev,     (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_snext,     n->scope_next,     (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_owned,     n->owned_scope,    (size_t)copy_n * sizeof(ig_scope_t));
        memcpy(n_ev,        n->ev_head,        (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_cidx,      n->content_idx,    (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_aidx,      n->a11y_idx,       (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_sxidx,     n->style_ext_idx,  (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_lxidx,     n->layout_ext_idx, (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_midx,      n->meta_idx,       (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_lhot,      n->layout_hot,     (size_t)copy_n * sizeof(ig_layout_hot_t));
        memcpy(n_lout,      n->layout_out,     (size_t)copy_n * sizeof(ig_layout_out_t));
        memcpy(n_shot,      n->style_hot,      (size_t)copy_n * sizeof(ig_style_hot_t));
    }
    if (ncap > copy_n) {
        memset(n_alive + copy_n, 0, (size_t)(ncap - copy_n) * sizeof(uint8_t));
        for (uint32_t i = copy_n; i < ncap; i++) n_gen[i] = 1u;
    }

    ig_mem_free(a, n->hot_slab);
    n->hot_slab       = slab;
    n->alive          = n_alive;
    n->dirty          = n_dirty;
    n->kind           = n_kind;
    n->draggable      = n_draggable;
    n->generation     = n_gen;
    n->window_idx     = n_win;
    n->parent         = n_parent;
    n->first_child    = n_fchild;
    n->last_child     = n_lchild;
    n->prev_sib       = n_psib;
    n->next_sib       = n_nsib;
    n->child_count    = n_ccount;
    n->scope          = n_scope;
    n->scope_prev     = n_sprev;
    n->scope_next     = n_snext;
    n->owned_scope    = n_owned;
    n->ev_head        = n_ev;
    n->content_idx    = n_cidx;
    n->a11y_idx       = n_aidx;
    n->style_ext_idx  = n_sxidx;
    n->layout_ext_idx = n_lxidx;
    n->meta_idx       = n_midx;
    n->layout_hot     = n_lhot;
    n->layout_out     = n_lout;
    n->style_hot      = n_shot;
    n->cap            = ncap;
    return true;
}

static bool ig_nodes_grow(ig_ctx_t *ctx, uint32_t min_cap) {
    ig_nodes_soa_t *n = &ctx->nodes;
    if (min_cap <= n->cap) return true;
    uint32_t ncap = n->cap ? n->cap : 256u;
    while (ncap < min_cap) {
        if (ncap >= IG_HANDLE_MAX_SLOTS / 2u) { ncap = IG_HANDLE_MAX_SLOTS; break; }
        ncap *= 2u;
    }
    return ig_nodes_grow_to(ctx, ncap);
}

bool ig_nodes_reserve(ig_ctx_t *ctx, uint32_t capacity) {
    if (!ctx) return false;
    if (capacity <= ctx->nodes.cap) return true;
    return ig_nodes_grow_to(ctx, capacity);
}

/* ==================== Cold Side-Pool Allocators (Free-List Recycled) ==================== */

static bool ig_u32_free_push(const ig_alloc_t *a, uint32_t **stack, uint32_t *count,
                              uint32_t *cap, uint32_t idx) {
    if (*count >= *cap) {
        uint32_t ncap = *cap ? (*cap * 2u) : 32u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(a, *stack, (size_t)ncap * sizeof(uint32_t));
        if (!nf) return false;
        *stack = nf;
        *cap   = ncap;
    }
    (*stack)[(*count)++] = idx;
    return true;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static void *ig_side_pool_alloc(const ig_alloc_t *a, void *pool, uint32_t *count, uint32_t *cap,
                                uint32_t *free_list, uint32_t *free_count,
                                size_t elem_sz, uint32_t init_cap, uint32_t *out_idx) {
    uint32_t slot;
    if (*free_count > 0u) {
        slot = free_list[--(*free_count)];
    } else {
        if (*count >= *cap) {
            uint32_t ncap = *cap ? (*cap * 2u) : init_cap;
            void *np = ig_mem_realloc(a, pool, (size_t)ncap * elem_sz);
            if (!np) return NULL;
            pool = np;
            *cap = ncap;
        }
        slot = (*count)++;
    }
    memset((uint8_t *)pool + (size_t)slot * elem_sz, 0, elem_sz);
    *out_idx = slot;
    return pool;
}

ig_node_content_t *ig_node_content_ensure(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t cidx = n->content_idx[idx];
    if (cidx != IG_INVALID_IDX) return &n->content_pool[cidx];
    ig_node_content_t *np = (ig_node_content_t *)ig_side_pool_alloc(
        &ctx->alloc, n->content_pool, &n->content_count, &n->content_cap,
        n->content_free, &n->content_free_count, sizeof(ig_node_content_t), 64u, &cidx);
    if (!np) return NULL;
    n->content_pool = np;
    ig_node_content_t *c = &np[cidx];
    c->fg_tok     = IG_TOK_FG_PRIMARY;
    c->image_tint = ig_rgba(1.0f, 1.0f, 1.0f, 1.0f);
    n->content_idx[idx] = cidx;
    return c;
}

void ig_node_content_release(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t cidx = n->content_idx[idx];
    if (cidx == IG_INVALID_IDX) return;

    ig_node_content_t *c = &n->content_pool[cidx];
    ig_mem_free(&ctx->alloc, c->text);
    ig_mem_free(&ctx->alloc, c->spans);
    ig_mem_free(&ctx->alloc, c->path_cmds);
    ig_mem_free(&ctx->alloc, c->vec_cache_verts);
    ig_mem_free(&ctx->alloc, c->vec_cache_indices);
    ig_mem_free(&ctx->alloc, c->shader_params);
    memset(c, 0, sizeof(*c));
    n->content_idx[idx] = IG_INVALID_IDX;
    (void)ig_u32_free_push(&ctx->alloc, &n->content_free, &n->content_free_count,
                            &n->content_free_cap, cidx);
}

ig_node_a11y_t *ig_node_a11y_ensure(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t aidx = n->a11y_idx[idx];
    if (aidx != IG_INVALID_IDX) return &n->a11y_pool[aidx];
    ig_node_a11y_t *np = (ig_node_a11y_t *)ig_side_pool_alloc(
        &ctx->alloc, n->a11y_pool, &n->a11y_count, &n->a11y_cap,
        n->a11y_free, &n->a11y_free_count, sizeof(ig_node_a11y_t), 64u, &aidx);
    if (!np) return NULL;
    n->a11y_pool = np;
    ig_node_a11y_t *a = &np[aidx];
    if (n->kind[idx] == IG_NODE_TEXT)       a->role = IG_A11Y_ROLE_TEXT;
    else if (n->kind[idx] == IG_NODE_IMAGE) a->role = IG_A11Y_ROLE_IMAGE;
    n->a11y_idx[idx] = aidx;
    return a;
}

void ig_node_a11y_release(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t aidx = n->a11y_idx[idx];
    if (aidx == IG_INVALID_IDX) return;

    ig_a11y_free_node_strings(ctx, idx);
    memset(&n->a11y_pool[aidx], 0, sizeof(ig_node_a11y_t));
    n->a11y_idx[idx] = IG_INVALID_IDX;
    (void)ig_u32_free_push(&ctx->alloc, &n->a11y_free, &n->a11y_free_count,
                            &n->a11y_free_cap, aidx);
}

ig_style_ext_t *ig_node_style_ext_ensure(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t sidx = n->style_ext_idx[idx];
    if (sidx != IG_INVALID_IDX) return &n->style_ext_pool[sidx];
    ig_style_ext_t *np = (ig_style_ext_t *)ig_side_pool_alloc(
        &ctx->alloc, n->style_ext_pool, &n->style_ext_count, &n->style_ext_cap,
        n->style_ext_free, &n->style_ext_free_count, sizeof(ig_style_ext_t), 32u, &sidx);
    if (!np) return NULL;
    n->style_ext_pool = np;
    ig_style_ext_t *ext = &np[sidx];
    ext->transform = ig_affine_identity();
    n->style_ext_idx[idx] = sidx;
    return ext;
}

void ig_node_style_ext_release(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t sidx = n->style_ext_idx[idx];
    if (sidx == IG_INVALID_IDX) return;
    if (n->style_ext_pool[sidx].has_accent_override) {
        n->style_ext_pool[sidx].has_accent_override = false;
        if (ctx->accent_scope_count > 0u) ctx->accent_scope_count--;
    }
    n->style_ext_idx[idx] = IG_INVALID_IDX;
    (void)ig_u32_free_push(&ctx->alloc, &n->style_ext_free, &n->style_ext_free_count,
                            &n->style_ext_free_cap, sidx);
}

ig_layout_ext_t *ig_node_layout_ext_ensure(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t lidx = n->layout_ext_idx[idx];
    if (lidx != IG_INVALID_IDX) return &n->layout_ext_pool[lidx];
    ig_layout_ext_t *np = (ig_layout_ext_t *)ig_side_pool_alloc(
        &ctx->alloc, n->layout_ext_pool, &n->layout_ext_count, &n->layout_ext_cap,
        n->layout_ext_free, &n->layout_ext_free_count, sizeof(ig_layout_ext_t), 64u, &lidx);
    if (!np) return NULL;
    n->layout_ext_pool = np;
    ig_layout_ext_t *lx = &np[lidx];
    lx->grid_pool_idx = IG_INVALID_IDX;
    n->layout_ext_idx[idx] = lidx;
    return lx;
}

void ig_node_layout_ext_release(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t lidx = n->layout_ext_idx[idx];
    if (lidx == IG_INVALID_IDX) return;
    if (n->layout_ext_pool[lidx].grid_pool_idx != IG_INVALID_IDX) {
        ig_node_grid_release(ctx, idx);
    }
    n->layout_ext_idx[idx] = IG_INVALID_IDX;
    (void)ig_u32_free_push(&ctx->alloc, &n->layout_ext_free, &n->layout_ext_free_count,
                            &n->layout_ext_free_cap, lidx);
}

ig_grid_data_t *ig_node_grid_ensure(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, idx);
    if (!lx) return NULL;
    uint32_t gidx = lx->grid_pool_idx;
    if (gidx != IG_INVALID_IDX) return &n->grid_pool[gidx];
    ig_grid_data_t *np = (ig_grid_data_t *)ig_side_pool_alloc(
        &ctx->alloc, n->grid_pool, &n->grid_count, &n->grid_cap,
        n->grid_free, &n->grid_free_count, sizeof(ig_grid_data_t), 16u, &gidx);
    if (!np) return NULL;
    n->grid_pool = np;
    lx->grid_pool_idx = gidx;
    return &np[gidx];
}

void ig_node_grid_release(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    ig_layout_ext_t *lx = ig_node_layout_ext_mut_if(ctx, idx);
    if (!lx || lx->grid_pool_idx == IG_INVALID_IDX) return;
    uint32_t gidx = lx->grid_pool_idx;
    lx->grid_pool_idx = IG_INVALID_IDX;
    (void)ig_u32_free_push(&ctx->alloc, &n->grid_free, &n->grid_free_count,
                            &n->grid_free_cap, gidx);
}

ig_node_meta_t *ig_node_meta_ensure(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t midx = n->meta_idx[idx];
    if (midx != IG_INVALID_IDX) return &n->meta_pool[midx];
    ig_node_meta_t *np = (ig_node_meta_t *)ig_side_pool_alloc(
        &ctx->alloc, n->meta_pool, &n->meta_count, &n->meta_cap,
        n->meta_free, &n->meta_free_count, sizeof(ig_node_meta_t), 32u, &midx);
    if (!np) return NULL;
    n->meta_pool = np;
    n->meta_idx[idx] = midx;
    return &np[midx];
}

void ig_node_meta_release(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t midx = n->meta_idx[idx];
    if (midx == IG_INVALID_IDX) return;
    n->meta_idx[idx] = IG_INVALID_IDX;
    (void)ig_u32_free_push(&ctx->alloc, &n->meta_free, &n->meta_free_count,
                            &n->meta_free_cap, midx);
}

static bool ig_wins_grow(ig_ctx_t *ctx, uint32_t min_cap) {
    ig_wins_soa_t *w = &ctx->wins;
    if (min_cap <= w->cap) return true;
    uint32_t ncap = w->cap ? w->cap * 2u : 4u;
    while (ncap < min_cap) ncap *= 2u;
    const ig_alloc_t *a = &ctx->alloc;
    uint32_t ocap = w->cap;
    IG_GROW_ARRAY(a, w->alive,       ocap, ncap, uint8_t);
    IG_GROW_ARRAY(a, w->generation,  ocap, ncap, uint16_t);
    IG_GROW_ARRAY(a, w->root,        ocap, ncap, ig_node_t);
    IG_GROW_ARRAY(a, w->parent_win,  ocap, ncap, ig_win_t);
    IG_GROW_ARRAY(a, w->is_popup,    ocap, ncap, uint8_t);
    IG_GROW_ARRAY(a, w->anchor_rect, ocap, ncap, ig_rect_t);
    IG_GROW_ARRAY(a, w->w,           ocap, ncap, float);
    IG_GROW_ARRAY(a, w->h,           ocap, ncap, float);
    IG_GROW_ARRAY(a, w->dpi_scale,     ocap, ncap, float);
    IG_GROW_ARRAY(a, w->title,         ocap, ncap, char *);
    IG_GROW_ARRAY(a, w->svc_scope,     ocap, ncap, ig_scope_t);
    IG_GROW_ARRAY(a, w->svc_toasts,    ocap, ncap, void *);
    IG_GROW_ARRAY(a, w->svc_tooltips,  ocap, ncap, void *);
    IG_GROW_ARRAY(a, w->svc_palette,   ocap, ncap, void *);
    IG_GROW_ARRAY(a, w->svc_menu,      ocap, ncap, void *);
    IG_GROW_ARRAY(a, w->svc_hints,     ocap, ncap, void *);
    IG_GROW_ARRAY(a, w->svc_inspector, ocap, ncap, void *);
    IG_GROW_ARRAY(a, w->size_sig,      ocap, ncap, ig_sig_t);
    IG_GROW_ARRAY(a, w->bp_sig,        ocap, ncap, ig_sig_t);
    for (uint32_t i = ocap; i < ncap; i++) w->generation[i] = 1u;
    w->cap = ncap;
    return true;
}

static bool ig_scratch_ensure(ig_ctx_t *ctx, uint32_t need) {
    if (need <= ctx->scratch_u32_cap) return true;
    uint32_t ncap = ctx->scratch_u32_cap ? ctx->scratch_u32_cap : 64u;
    while (ncap < need) ncap *= 2u;
    uint32_t *np = (uint32_t *)ig_mem_realloc(&ctx->alloc, ctx->scratch_u32,
                                               (size_t)ncap * sizeof(uint32_t));
    if (!np) return false;
    ctx->scratch_u32     = np;
    ctx->scratch_u32_cap = ncap;
    return true;
}

/* ==================== Defaults ==================== */

static const ig_layout_hot_t k_layout_hot_default = {
    .flex_shrink   = 1.0f,
    .display       = (uint8_t)IG_DISPLAY_FLEX,
    .dir           = (uint8_t)IG_DIR_COL,
    .justify       = (uint8_t)IG_START,
    .align_items   = (uint8_t)IG_STRETCH,
    .align_self    = (uint8_t)IG_ALIGN_AUTO,
    .align_content = (uint8_t)IG_START,
    .flags         = IG_LH_FLIP_CLAMP,
};

static const ig_style_hot_t k_style_hot_default = {
    .opacity        = 1.0f,
    .pointer_events = (uint8_t)IG_PE_AUTO,
    .flags          = IG_SH_FOCUS_RING,
};

ig_layout_in_t ig_layout_in_default(void) {
    ig_layout_in_t l;
    memset(&l, 0, sizeof(l));
    l.display       = IG_DISPLAY_FLEX;
    l.dir           = IG_DIR_COL;
    l.justify       = IG_START;
    l.align_items   = IG_STRETCH;
    l.align_self    = IG_ALIGN_AUTO;
    l.align_content = IG_START;
    l.flex_shrink   = 1.0f;
    l.flip_clamp    = true;
    return l;
}

ig_style_t ig_style_default(void) {
    ig_style_t s;
    memset(&s, 0, sizeof(s));
    s.opacity            = 1.0f;
    s.transform          = ig_affine_identity();
    s.pointer_events     = IG_PE_AUTO;
    s.focus_ring_enabled = true;
    return s;
}

/* ==================== Context Lifecycle ==================== */

ig_ctx_t *ig_ctx_create_with_alloc(ig_alloc_t alloc) {
    if (!alloc.realloc_fn) alloc = ig_alloc_default();
    ig_ctx_t *ctx = (ig_ctx_t *)ig_mem_calloc(&alloc, 1u, sizeof(ig_ctx_t));
    if (!ctx) return NULL;
    ctx->alloc            = alloc;
    ctx->next_listener_id = 1u;

    if (!ig_nodes_grow(ctx, 256u) || !ig_wins_grow(ctx, 4u)) {
        ig_ctx_destroy(ctx);
        return NULL;
    }

    ig_signal_init_ctx(ctx);
    ig_async_init_ctx(ctx);
    ig_anim_init_ctx(ctx);
    ig_theme_init_ctx(ctx);
    ig_doc_init_ctx(ctx);
    ig_shader_init_ctx(ctx);
    ig_str_buf_init(&ctx->clipboard_buf, alloc);
    return ctx;
}

ig_ctx_t *ig_ctx_create(void) {
    return ig_ctx_create_with_alloc(ig_alloc_default());
}

void ig_ctx_destroy(ig_ctx_t *ctx) {
    if (!ctx) return;
    ig_alloc_t a = ctx->alloc;

    /* Dispose root scope first (runs cleanups, cancels timers, disposes effects/signals) */
    if (!ig_scope_is_null(ctx->root_scope)) {
        ig_scope_dispose(ctx, ctx->root_scope);
    }

    /* Free any remaining per-node heap payloads in cold pools */
    for (uint32_t i = 0; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        if (ctx->nodes.content_idx[i] != IG_INVALID_IDX) {
            ig_node_content_t *c = &ctx->nodes.content_pool[ctx->nodes.content_idx[i]];
            ig_mem_free(&a, c->text);
            ig_mem_free(&a, c->spans);
            ig_mem_free(&a, c->path_cmds);
            ig_mem_free(&a, c->vec_cache_verts);
            ig_mem_free(&a, c->vec_cache_indices);
            ig_mem_free(&a, c->shader_params);
        }
        if (ctx->nodes.a11y_idx[i] != IG_INVALID_IDX) {
            ig_a11y_free_node_strings(ctx, i);
        }
    }

    for (uint32_t i = 0; i < ctx->wins.count; i++) {
        ig_mem_free(&a, ctx->wins.title[i]);
    }

    ig_doc_shutdown_ctx(ctx);
    ig_shader_shutdown_ctx(ctx);
    if (g_ig_image_hooks_registered && ctx->image_shutdown) {
        ctx->image_shutdown(ctx);
    }
    ig_layout_shutdown_ctx(ctx);
    if (ctx->history_inited) {
        ig_history_free(ctx, &ctx->history);
        ctx->history_inited = false;
    }
    ig_str_buf_free(&ctx->clipboard_buf);
    ig_signal_shutdown_ctx(ctx);
    ig_async_set_hooks(ctx, NULL, NULL, NULL, NULL, NULL);
    ig_async_shutdown_ctx(ctx);
    ig_anim_shutdown_ctx(ctx);
    ig_event_shutdown_ctx(ctx);
    ig_a11y_shutdown_ctx(ctx);
    ig_trace_shutdown_ctx(ctx);

    ig_mem_free(&a, ctx->nodes.free_stack);
    ig_mem_free(&a, ctx->nodes.hot_slab);

    ig_mem_free(&a, ctx->nodes.content_pool);
    ig_mem_free(&a, ctx->nodes.content_free);
    ig_mem_free(&a, ctx->nodes.a11y_pool);
    ig_mem_free(&a, ctx->nodes.a11y_free);
    ig_mem_free(&a, ctx->nodes.style_ext_pool);
    ig_mem_free(&a, ctx->nodes.style_ext_free);
    ig_mem_free(&a, ctx->nodes.layout_ext_pool);
    ig_mem_free(&a, ctx->nodes.layout_ext_free);
    ig_mem_free(&a, ctx->nodes.grid_pool);
    ig_mem_free(&a, ctx->nodes.grid_free);
    ig_mem_free(&a, ctx->nodes.meta_pool);
    ig_mem_free(&a, ctx->nodes.meta_free);

    ig_mem_free(&a, ctx->wins.free_stack);
    ig_mem_free(&a, ctx->wins.alive);
    ig_mem_free(&a, ctx->wins.generation);
    ig_mem_free(&a, ctx->wins.root);
    ig_mem_free(&a, ctx->wins.parent_win);
    ig_mem_free(&a, ctx->wins.is_popup);
    ig_mem_free(&a, ctx->wins.anchor_rect);
    ig_mem_free(&a, ctx->wins.w);
    ig_mem_free(&a, ctx->wins.h);
    ig_mem_free(&a, ctx->wins.dpi_scale);
    ig_mem_free(&a, ctx->wins.title);
    ig_mem_free(&a, ctx->wins.svc_scope);
    ig_mem_free(&a, ctx->wins.svc_toasts);
    ig_mem_free(&a, ctx->wins.svc_tooltips);
    ig_mem_free(&a, ctx->wins.svc_palette);
    ig_mem_free(&a, ctx->wins.svc_menu);
    ig_mem_free(&a, ctx->wins.svc_hints);
    ig_mem_free(&a, ctx->wins.svc_inspector);
    ig_mem_free(&a, ctx->wins.size_sig);
    ig_mem_free(&a, ctx->wins.bp_sig);

    ig_mem_free(&a, ctx->build_stack);
    ig_mem_free(&a, ctx->sw_cases);
    ig_mem_free(&a, ctx->scratch_u32);
    ig_mem_free(&a, ctx->ab);
    ctx->ab = NULL;

    ig_mem_free(&a, ctx);
}

void ig_frame_begin(ig_ctx_t *ctx) {
    if (!ctx) return;
    ig_theme_commit_pending(ctx);
    ctx->in_frame = true;
}

void ig_frame_end(ig_ctx_t *ctx) {
    if (!ctx) return;
    ctx->in_frame = false;
    ig_theme_commit_pending(ctx);
}

void ig_ctx_set_backend(ig_ctx_t *ctx, const ig_backend_vtable_t *backend) {
    if (!ctx) return;
    if (!backend) {
        memset(&ctx->backend, 0, sizeof(ctx->backend));
        ctx->has_backend     = false;
        ctx->measure_text    = NULL;
        ctx->measure_text_w  = NULL;
        ctx->measure_text_ex = NULL;
        ctx->measure_advance = NULL;
        ctx->measure_text_ud = NULL;
        return;
    }
    ctx->backend     = *backend;
    ctx->has_backend = true;
    if (backend->measure_text || backend->measure_text_w ||
        backend->measure_text_ex || backend->measure_advance) {
        ctx->measure_text    = backend->measure_text;
        ctx->measure_text_w  = backend->measure_text_w;
        ctx->measure_text_ex = backend->measure_text_ex;
        ctx->measure_advance = backend->measure_advance;
        ctx->measure_text_ud = backend->ud;
    }
    if (backend->wake) {
        ctx->wake_fn = backend->wake;
        ctx->wake_ud = backend->ud;
    }
    if (backend->load_system_theme) {
        ig_theme_set_loader(ctx, backend->load_system_theme, backend->ud);
        ig_theme_reload(ctx);
    }
}

const ig_backend_vtable_t *ig_ctx_backend(const ig_ctx_t *ctx) {
    return (ctx && ctx->has_backend) ? &ctx->backend : NULL;
}

double ig_now_ms_f64(ig_ctx_t *ctx) {
    if (!ctx) return 0.0;
    if (ctx->has_backend) {
        if (ctx->backend.now_ms_f64) return ctx->backend.now_ms_f64(ctx->backend.ud);
        if (ctx->backend.now_ms)     return (double)ctx->backend.now_ms(ctx->backend.ud);
    }
    return (double)ctx->now_ms;
}

static bool ig_url_chars_safe(const char *url, size_t *out_len) {
    if (!url) return false;
    size_t len = strlen(url);
    if (len == 0u || len > 2048u) return false;

    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)url[i];
        if (c <= 0x20u || c >= 0x7Fu) return false;
        if (c == '"' || c == '\'' || c == '`' || c == '\\' || c == '<' || c == '>') return false;
    }
    if (out_len) *out_len = len;
    return true;
}

bool ig_url_is_safe(const char *url) {
    size_t len = 0u;
    if (!ig_url_chars_safe(url, &len)) return false;

    if (strncmp(url, "https://", 8u) == 0 || strncmp(url, "http://", 7u) == 0) {
        size_t scheme_len = (url[4] == 's') ? 8u : 7u;
        if (len <= scheme_len) return false;
        /* Host must start with a valid non-slash, non-whitespace character */
        unsigned char h0 = (unsigned char)url[scheme_len];
        if (h0 == '/' || h0 == '?' || h0 == '#') return false;
        return true;
    }

    if (strncmp(url, "mailto:", 7u) == 0) {
        const char *addr = url + 7u;
        const char *q = strchr(addr, '?');
        size_t addr_len = q ? (size_t)(q - addr) : (len - 7u);
        if (addr_len < 5u) return false;
        const char *at = NULL;
        for (size_t i = 0u; i < addr_len; i++) {
            if (addr[i] == '@') {
                if (at) return false; /* multiple '@' */
                at = addr + i;
            }
        }
        if (!at || at == addr) return false;
        const char *dom = at + 1u;
        size_t dom_len = (size_t)((addr + addr_len) - dom);
        if (dom_len < 3u || dom[0] == '.' || dom[dom_len - 1u] == '.') return false;
        bool has_dot = false;
        for (size_t i = 0u; i < dom_len; i++) {
            if (dom[i] == '.') has_dot = true;
            if (dom[i] == '/' || dom[i] == '#') return false;
        }
        return has_dot;
    }

    return false;
}

bool ig_url_is_safe_href(const char *url) {
    if (ig_url_is_safe(url)) return true;
    size_t len = 0u;
    if (!ig_url_chars_safe(url, &len)) return false;
    /* Allow same-origin fragment (#...) and single-slash root-relative (/..., never //...) */
    if (url[0] == '#') return true;
    if (url[0] == '/' && (len == 1u || url[1] != '/')) return true;
    return false;
}

bool ig_open_url(ig_ctx_t *ctx, const char *url) {
    if (!ig_url_is_safe_href(url)) return false;
    if (ctx && ctx->has_backend && ctx->backend.open_url) {
        return ctx->backend.open_url(ctx->backend.ud, url);
    }
    return false;
}

bool ig_resolve_url(ig_ctx_t *ctx, const char *url, char *out_buf, uint32_t out_cap) {
    if (!url || !url[0] || !out_buf || out_cap < 2u) return false;
    if (!ig_url_is_safe_href(url)) return false;
    if (ctx && ctx->has_backend && ctx->backend.resolve_url &&
        ctx->backend.resolve_url(ctx->backend.ud, url, out_buf, out_cap) &&
        out_buf[0] != '\0') {
        return true;
    }
    size_t len = strlen(url);
    if (len >= (size_t)out_cap) len = (size_t)out_cap - 1u;
    memcpy(out_buf, url, len);
    out_buf[len] = '\0';
    return true;
}

void ig_win_set_route(ig_ctx_t *ctx, ig_win_t win, const char *hash, const char *title) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return;
    if (title) {
        ig_mem_free(&ctx->alloc, ctx->wins.title[idx]);
        ctx->wins.title[idx] = ig_strdup_alloc(&ctx->alloc, title);
        ig_a11y_set_label(ctx, ctx->wins.root[idx], title);
    }
    if (ctx->has_backend) {
        if (ctx->backend.win_set_route) {
            ctx->backend.win_set_route(ctx->backend.ud, win, hash ? hash : "", title ? title : "");
        } else if (title && ctx->backend.win_set_title) {
            ctx->backend.win_set_title(ctx->backend.ud, win, title);
        }
    }
}

/* ==================== Reactive Route History Stack ==================== */

static void ig_history_sync_sigs(ig_ctx_t *ctx, ig_history_t *h) {
    if (!ctx || !h) return;
    bool cb = ig_history_can_back(h);
    bool cf = ig_history_can_forward(h);
    IG_BATCH(ctx) {
        if (!ig_sig_is_null(h->can_back_sig))    ig_sig_set_bool(ctx, h->can_back_sig, cb);
        if (!ig_sig_is_null(h->can_forward_sig)) ig_sig_set_bool(ctx, h->can_forward_sig, cf);
    }
}

void ig_history_init(ig_ctx_t *ctx, ig_history_t *h) {
    if (!h) return;
    memset(h, 0, sizeof(*h));
    h->cursor = -1;
    if (ctx) {
        h->can_back_sig    = ig_sig_bool(ctx, false);
        h->can_forward_sig = ig_sig_bool(ctx, false);
    }
}

void ig_history_free(ig_ctx_t *ctx, ig_history_t *h) {
    if (!h) return;
    ig_alloc_t a = ctx ? ctx->alloc : ig_alloc_default();
    for (uint32_t i = 0u; i < h->count && i < IG_HISTORY_MAX_ENTRIES; i++) {
        ig_mem_free(&a, h->entries[i]);
        h->entries[i] = NULL;
    }
    h->count  = 0u;
    h->cursor = -1;
}

void ig_history_push(ig_ctx_t *ctx, ig_history_t *h, const char *route) {
    if (!ctx || !h || !route || route[0] == '\0') return;
    /* Deduplicate consecutive identical routes */
    if (h->cursor >= 0 && (uint32_t)h->cursor < h->count &&
        h->entries[h->cursor] && strcmp(h->entries[h->cursor], route) == 0) {
        return;
    }
    /* Truncate forward entries if pushing after navigating back */
    if (h->cursor + 1 < (int32_t)h->count) {
        for (uint32_t i = (uint32_t)(h->cursor + 1); i < h->count; i++) {
            ig_mem_free(&ctx->alloc, h->entries[i]);
            h->entries[i] = NULL;
        }
        h->count = (uint32_t)(h->cursor + 1);
    }
    /* Evict oldest entry when capped ring reaches capacity */
    if (h->count >= IG_HISTORY_MAX_ENTRIES) {
        ig_mem_free(&ctx->alloc, h->entries[0]);
        memmove(&h->entries[0], &h->entries[1],
                (IG_HISTORY_MAX_ENTRIES - 1u) * sizeof(h->entries[0]));
        h->entries[IG_HISTORY_MAX_ENTRIES - 1u] = NULL;
        h->count = IG_HISTORY_MAX_ENTRIES - 1u;
        if (h->cursor > 0) h->cursor--;
    }
    char *copy = ig_strdup_alloc(&ctx->alloc, route);
    if (!copy) return;
    h->entries[h->count] = copy;
    h->cursor            = (int32_t)h->count;
    h->count++;
    ig_history_sync_sigs(ctx, h);
}

const char *ig_history_back(ig_ctx_t *ctx, ig_history_t *h) {
    if (!ctx || !h || h->cursor <= 0) return NULL;
    h->cursor--;
    ig_history_sync_sigs(ctx, h);
    return h->entries[h->cursor];
}

const char *ig_history_forward(ig_ctx_t *ctx, ig_history_t *h) {
    if (!ctx || !h || h->cursor < 0 || (uint32_t)(h->cursor + 1) >= h->count) return NULL;
    h->cursor++;
    ig_history_sync_sigs(ctx, h);
    return h->entries[h->cursor];
}

const char *ig_history_current(const ig_history_t *h) {
    if (!h || h->cursor < 0 || (uint32_t)h->cursor >= h->count) return NULL;
    return h->entries[h->cursor];
}

bool ig_history_can_back(const ig_history_t *h) {
    return h != NULL && h->cursor > 0;
}

bool ig_history_can_forward(const ig_history_t *h) {
    return h != NULL && h->cursor >= 0 && (uint32_t)(h->cursor + 1) < h->count;
}

uint32_t ig_history_count(const ig_history_t *h) {
    return h ? h->count : 0u;
}

ig_history_t *ig_ctx_history(ig_ctx_t *ctx) {
    if (!ctx) return NULL;
    if (!ctx->history_inited) {
        /* Own context-global history signals in root_scope so child scope disposal never drops them */
        ig_scope_push(ctx, ctx->root_scope);
        ig_history_init(ctx, &ctx->history);
        ig_scope_pop(ctx);
        ctx->history_inited = true;
    }
    return &ctx->history;
}

void ig_ctx_history_push(ig_ctx_t *ctx, const char *route) {
    ig_history_t *h = ig_ctx_history(ctx);
    if (h) ig_history_push(ctx, h, route);
}

const char *ig_ctx_history_back(ig_ctx_t *ctx) {
    ig_history_t *h = ig_ctx_history(ctx);
    return h ? ig_history_back(ctx, h) : NULL;
}

const char *ig_ctx_history_forward(ig_ctx_t *ctx) {
    ig_history_t *h = ig_ctx_history(ctx);
    return h ? ig_history_forward(ctx, h) : NULL;
}

const char *ig_ctx_history_current(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->history_inited) return NULL;
    return ig_history_current(&ctx->history);
}

ig_sig_t ig_ctx_history_can_back_sig(ig_ctx_t *ctx) {
    ig_history_t *h = ig_ctx_history(ctx);
    return h ? h->can_back_sig : IG_SIG_NULL;
}

ig_sig_t ig_ctx_history_can_forward_sig(ig_ctx_t *ctx) {
    ig_history_t *h = ig_ctx_history(ctx);
    return h ? h->can_forward_sig : IG_SIG_NULL;
}

/* ==================== Windows ==================== */

static ig_win_t ig_win_alloc_common(ig_ctx_t *ctx, const char *title,
                                      ig_win_t parent_win, bool is_popup,
                                      ig_rect_t anchor_rect, float w, float h, float dpi) {
    if (!ctx) return IG_WIN_NULL;
    uint32_t idx;
    if (ctx->wins.free_count > 0u) {
        idx = ctx->wins.free_stack[--ctx->wins.free_count];
    } else {
        if (!ig_wins_grow(ctx, ctx->wins.count + 1u)) return IG_WIN_NULL;
        idx = ctx->wins.count++;
    }

    ig_node_t root = ig_node_create(ctx, IG_NODE_BOX);
    if (ig_node_is_null(root)) return IG_WIN_NULL;

    uint32_t ridx = 0u;
    ig_node_resolve(ctx, root, &ridx);
    ctx->nodes.window_idx[ridx] = (uint16_t)idx;
    ig_lh_set_w(&ctx->nodes.layout_hot[ridx], ig_px(w));
    ig_lh_set_h(&ctx->nodes.layout_hot[ridx], ig_px(h));
    ig_node_a11y_t *ra = ig_node_a11y_ensure(ctx, ridx);
    if (ra) ra->role = IG_A11Y_ROLE_WINDOW;
    if (title) ig_a11y_set_label(ctx, root, title);

    ctx->wins.alive[idx]       = 1u;
    ctx->wins.root[idx]        = root;
    ctx->wins.parent_win[idx]  = parent_win;
    ctx->wins.is_popup[idx]    = is_popup ? 1u : 0u;
    ctx->wins.anchor_rect[idx] = anchor_rect;
    ctx->wins.w[idx]           = w > 0.0f ? w : 1.0f;
    ctx->wins.h[idx]           = h > 0.0f ? h : 1.0f;
    ctx->wins.dpi_scale[idx]     = dpi > 0.0f ? dpi : 1.0f;
    ctx->wins.title[idx]         = title ? ig_strdup_alloc(&ctx->alloc, title) : NULL;
    ctx->wins.svc_scope[idx]     = IG_SCOPE_NULL;
    ctx->wins.svc_toasts[idx]    = NULL;
    ctx->wins.svc_tooltips[idx]  = NULL;
    ctx->wins.svc_palette[idx]   = NULL;
    ctx->wins.svc_menu[idx]      = NULL;
    ctx->wins.svc_hints[idx]     = NULL;
    ctx->wins.svc_inspector[idx] = NULL;
    ig_scope_push(ctx, ctx->root_scope);
    ctx->wins.size_sig[idx]      = ig_sig_i32(ctx, 1);
    ctx->wins.bp_sig[idx]        = ig_sig_i32(ctx, (int32_t)ig_breakpoint(&ctx->tokens, ctx->wins.w[idx]));
    ig_scope_pop(ctx);

    ig_win_t handle = { ig_handle_make(idx, ctx->wins.generation[idx]) };
    if (ctx->has_backend) {
        if (is_popup && ctx->backend.popup_create) {
            ctx->backend.popup_create(ctx->backend.ud, handle, parent_win, anchor_rect, w, h);
        } else if (!is_popup && ctx->backend.win_create) {
            ctx->backend.win_create(ctx->backend.ud, handle, title ? title : "", w, h,
                                    ctx->wins.dpi_scale[idx]);
        }
    }
    return handle;
}

ig_win_t ig_win_create(ig_ctx_t *ctx, const char *title, float w, float h, float dpi_scale) {
    ig_rect_t zero = { 0, 0, 0, 0 };
    return ig_win_alloc_common(ctx, title, IG_WIN_NULL, false, zero, w, h, dpi_scale);
}

ig_win_t ig_win_create_popup(ig_ctx_t *ctx, ig_win_t parent_win, ig_rect_t anchor_rect,
                               float w, float h) {
    float dpi = ig_win_dpi_scale(ctx, parent_win);
    return ig_win_alloc_common(ctx, "Popup", parent_win, true, anchor_rect, w, h, dpi);
}

void ig_win_destroy(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return;

    if (ctx->has_backend && ctx->backend.win_destroy) {
        ctx->backend.win_destroy(ctx->backend.ud, win);
    }

    ig_scope_t svc_sc   = ctx->wins.svc_scope[idx];
    ig_sig_t   size_sig = ctx->wins.size_sig[idx];
    ig_sig_t   bp_sig   = ctx->wins.bp_sig[idx];
    ctx->wins.svc_scope[idx]     = IG_SCOPE_NULL;
    ctx->wins.svc_toasts[idx]    = NULL;
    ctx->wins.svc_tooltips[idx]  = NULL;
    ctx->wins.svc_palette[idx]   = NULL;
    ctx->wins.svc_menu[idx]      = NULL;
    ctx->wins.svc_hints[idx]     = NULL;
    ctx->wins.svc_inspector[idx] = NULL;
    ctx->wins.size_sig[idx]      = IG_SIG_NULL;
    ctx->wins.bp_sig[idx]        = IG_SIG_NULL;
    if (!ig_sig_is_null(size_sig)) ig_sig_dispose(ctx, size_sig);
    if (!ig_sig_is_null(bp_sig))   ig_sig_dispose(ctx, bp_sig);
    if (!ig_scope_is_null(svc_sc)) {
        ig_scope_dispose(ctx, svc_sc);
    }

    ig_node_t root = ctx->wins.root[idx];
    ctx->wins.alive[idx] = 0u;
    ctx->wins.generation[idx] = ig_gen_next(ctx->wins.generation[idx]);
    ig_mem_free(&ctx->alloc, ctx->wins.title[idx]);
    ctx->wins.title[idx] = NULL;
    ctx->wins.root[idx]  = IG_NODE_NULL;

    if (!ig_node_is_null(root)) ig_node_destroy(ctx, root);

    if (ctx->wins.free_count >= ctx->wins.free_cap) {
        uint32_t ncap = ctx->wins.free_cap ? ctx->wins.free_cap * 2u : 4u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, ctx->wins.free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { ctx->wins.free_stack = nf; ctx->wins.free_cap = ncap; }
    }
    if (ctx->wins.free_count < ctx->wins.free_cap) {
        ctx->wins.free_stack[ctx->wins.free_count++] = idx;
    }
}

bool ig_win_is_alive(const ig_ctx_t *ctx, ig_win_t win) {
    return ig_win_resolve(ctx, win, NULL);
}

static void ig_invalidate_subtree_layout_cache(ig_ctx_t *ctx, uint32_t root_idx) {
    if (!ctx || root_idx >= ctx->nodes.count || !ctx->nodes.alive[root_idx]) return;
    if (!ig_scratch_ensure(ctx, 1u)) return;
    uint32_t sp = 0u;
    ctx->scratch_u32[sp++] = root_idx;
    while (sp > 0u) {
        uint32_t cur = ctx->scratch_u32[--sp];
        ctx->nodes.layout_out[cur].measure_valid = false;
        ctx->nodes.layout_out[cur].place_valid   = false;
        for (uint32_t c = ctx->nodes.first_child[cur]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
            if (!ctx->nodes.alive[c]) continue;
            if (!ig_scratch_ensure(ctx, sp + 1u)) return;
            ctx->scratch_u32[sp++] = c;
        }
    }
}

float ig_node_bp_width_idx(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx) return 1280.0f;
    float w = 1280.0f;
    uint16_t widx = ctx->nodes.window_idx[idx];
    if (widx != IG_INVALID_WIN_IDX && (uint32_t)widx < ctx->wins.count && ctx->wins.alive[widx]) {
        w = ctx->wins.w[widx];
    }
    if (ctx->bp_scope_count > 0u) {
        uint32_t cur = idx;
        int guard = 0;
        while (cur != IG_INVALID_IDX && guard++ < 128) {
            if ((ctx->nodes.layout_hot[cur].flags & IG_LH_BP_SCOPE) != 0u) {
                const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, cur);
                if (lx && lx->bp_scope_w > 0.0f && lx->bp_scope_w < w) {
                    w = lx->bp_scope_w;
                }
            }
            cur = ctx->nodes.parent[cur];
        }
    }
    return w;
}

bool ig_node_is_display_hidden(const ig_ctx_t *ctx, uint32_t idx) {
    const ig_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];
    if (lh->display == (uint8_t)IG_DISPLAY_NONE) return true;
    if (lh->show_from_bp == 0u && lh->show_until_bp == 0u) return false;
    return ig_node_bp_hidden_at(lh, ig_node_cur_bp(ctx, idx));
}

void ig_win_sync_breakpoints(ig_ctx_t *ctx) {
    if (!ctx) return;
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        if (!ig_sig_is_null(ctx->wins.bp_sig[i])) {
            int32_t nb = (int32_t)ig_breakpoint(&ctx->tokens, ctx->wins.w[i]);
            ig_sig_set_i32(ctx, ctx->wins.bp_sig[i], nb);
        }
    }
    if (!ig_node_is_null(ctx->focus_node) && !ig_node_is_effectively_visible(ctx, ctx->focus_node)) {
        ig_focus_clear(ctx);
    }
}

void ig_win_resize(ig_ctx_t *ctx, ig_win_t win, float w, float h, float dpi_scale) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return;
    float old_w   = ctx->wins.w[idx];
    float old_h   = ctx->wins.h[idx];
    float old_dpi = ctx->wins.dpi_scale[idx];
    ig_bp_t old_bp = ig_breakpoint(&ctx->tokens, old_w);
    if (w > 0.0f) ctx->wins.w[idx] = w;
    if (h > 0.0f) ctx->wins.h[idx] = h;
    if (dpi_scale > 0.0f) ctx->wins.dpi_scale[idx] = dpi_scale;
    bool dpi_changed = (dpi_scale > 0.0f && fabsf(ctx->wins.dpi_scale[idx] - old_dpi) > 0.005f);
    ig_bp_t new_bp = ig_breakpoint(&ctx->tokens, ctx->wins.w[idx]);
    uint32_t ridx = 0u;
    if (ig_node_resolve(ctx, ctx->wins.root[idx], &ridx)) {
        ig_lh_set_w(&ctx->nodes.layout_hot[ridx], ig_px(ctx->wins.w[idx]));
        ig_lh_set_h(&ctx->nodes.layout_hot[ridx], ig_px(ctx->wins.h[idx]));
        if (new_bp != old_bp || dpi_changed) {
            ig_invalidate_subtree_layout_cache(ctx, ridx);
        }
        ig_node_mark_dirty(ctx, ctx->wins.root[idx],
                            (new_bp != old_bp || dpi_changed)
                            ? (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT)
                            : (IG_DIRTY_LAYOUT | IG_DIRTY_PAINT));
    }
    bool size_changed = (fabsf(ctx->wins.w[idx] - old_w) > 0.5f || fabsf(ctx->wins.h[idx] - old_h) > 0.5f);
    if (size_changed || new_bp != old_bp) {
        IG_BATCH(ctx) {
            if (new_bp != old_bp && !ig_sig_is_null(ctx->wins.bp_sig[idx])) {
                ig_sig_set_i32(ctx, ctx->wins.bp_sig[idx], (int32_t)new_bp);
            }
            if (size_changed && !ig_sig_is_null(ctx->wins.size_sig[idx])) {
                ig_sig_set_i32(ctx, ctx->wins.size_sig[idx],
                                ig_sig_get_i32(ctx, ctx->wins.size_sig[idx]) + 1);
            }
        }
    }
    if (new_bp != old_bp && !ig_node_is_null(ctx->focus_node) &&
        !ig_node_is_effectively_visible(ctx, ctx->focus_node)) {
        ig_focus_clear(ctx);
    }
}

ig_sig_t ig_win_size_signal(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return IG_SIG_NULL;
    return ctx->wins.size_sig[idx];
}

ig_sig_t ig_win_bp_signal(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return IG_SIG_NULL;
    return ctx->wins.bp_sig[idx];
}

float ig_win_width_rem(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return 0.0f;
    float rem = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    return ctx->wins.w[idx] / rem;
}

void ig_node_set_bp_scope_width(ig_ctx_t *ctx, ig_node_t node, float width_px) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    bool had_scope = (ctx->nodes.layout_hot[idx].flags & IG_LH_BP_SCOPE) != 0u;
    float old_w = 0.0f;
    if (had_scope) {
        const ig_layout_ext_t *olx = ig_node_layout_ext_ro(ctx, idx);
        if (olx) old_w = olx->bp_scope_w;
    }

    if (width_px > 0.0f) {
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, idx);
        if (!lx) return;
        lx->bp_scope_w = width_px;
        if (!had_scope) {
            ctx->nodes.layout_hot[idx].flags |= IG_LH_BP_SCOPE;
            ctx->bp_scope_count++;
        }
    } else {
        if (had_scope) {
            ctx->nodes.layout_hot[idx].flags &= (uint8_t)~IG_LH_BP_SCOPE;
            if (ctx->bp_scope_count > 0u) ctx->bp_scope_count--;
            ig_layout_ext_t *lx = ig_node_layout_ext_mut_if(ctx, idx);
            if (lx) lx->bp_scope_w = 0.0f;
        }
    }

    float new_w = width_px > 0.0f ? width_px : 0.0f;
    if (had_scope != (width_px > 0.0f) || fabsf(old_w - new_w) > 0.5f) {
        ig_invalidate_subtree_layout_cache(ctx, idx);
        ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
        uint16_t widx = ctx->nodes.window_idx[idx];
        if (widx != IG_INVALID_WIN_IDX && (uint32_t)widx < ctx->wins.count &&
            ctx->wins.alive[widx] && !ig_sig_is_null(ctx->wins.size_sig[widx])) {
            ig_sig_set_i32(ctx, ctx->wins.size_sig[widx],
                            ig_sig_get_i32(ctx, ctx->wins.size_sig[widx]) + 1);
        }
        if (!ig_node_is_null(ctx->focus_node) &&
            !ig_node_is_effectively_visible(ctx, ctx->focus_node)) {
            ig_focus_clear(ctx);
        }
    }
}

float ig_node_bp_width_px(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return 0.0f;
    return ig_node_bp_width_idx(ctx, idx);
}

float ig_node_bp_width_rem(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return 0.0f;
    float rem = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    return ig_node_bp_width_idx(ctx, idx) / rem;
}

ig_bp_t ig_node_breakpoint(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_BP_XL;
    return ig_node_cur_bp(ctx, idx);
}

bool ig_node_is_visible(const ig_ctx_t *ctx, ig_node_t node) {
    return ig_node_is_effectively_visible(ctx, node);
}

void ig_node_set_portal_root(ig_ctx_t *ctx, ig_node_t node, bool enabled) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    bool had = (ctx->nodes.layout_hot[idx].flags & IG_LH_PORTAL_ROOT) != 0u;
    if (enabled) ctx->nodes.layout_hot[idx].flags |= IG_LH_PORTAL_ROOT;
    else         ctx->nodes.layout_hot[idx].flags &= (uint8_t)~IG_LH_PORTAL_ROOT;
    if (had != enabled) {
        ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
    }
}

bool ig_node_is_portal_root(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    return (ctx->nodes.layout_hot[idx].flags & IG_LH_PORTAL_ROOT) != 0u;
}

void ig_node_set_accent(ig_ctx_t *ctx, ig_node_t node, const ig_rgba_t *accent_or_null) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    bool enable = (accent_or_null != NULL && accent_or_null->a > 0.001f);
    ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, idx);
    bool had = (ext != NULL && ext->has_accent_override);
    if (enable) {
        ig_rgba_t col = *accent_or_null;
        col.a = 1.0f;
        if (had && ig_rgba_eq(ext->accent_override, col)) return;
        if (!ext) {
            ext = ig_node_style_ext_ensure(ctx, idx);
            if (!ext) return;
        }
        ext->accent_override = col;
        if (!ext->has_accent_override) {
            ext->has_accent_override = true;
            ctx->accent_scope_count++;
        }
        ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT | IG_DIRTY_PAINT_SUBTREE);
    } else {
        if (!had) return;
        ext->has_accent_override = false;
        ext->accent_override     = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
        if (ctx->accent_scope_count > 0u) ctx->accent_scope_count--;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT | IG_DIRTY_PAINT_SUBTREE);
    }
}

const ig_tokens_t *ig_node_tokens(const ig_ctx_t *ctx, ig_node_t node, ig_tokens_t *scratch) {
    if (!ctx) return NULL;
    if (ctx->accent_scope_count == 0u || !scratch) return &ctx->tokens;
    uint32_t cur = 0u;
    if (!ig_node_resolve(ctx, node, &cur)) return &ctx->tokens;
    uint32_t guard = 0u;
    while (cur != IG_INVALID_IDX && cur < ctx->nodes.count && ctx->nodes.alive[cur] && guard++ < 128u) {
        const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, cur);
        if (ext && ext->has_accent_override) {
            ig_tokens_build(scratch, &ctx->theme, &ext->accent_override);
            return scratch;
        }
        cur = ctx->nodes.parent[cur];
    }
    return &ctx->tokens;
}

ig_node_t ig_win_root(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return IG_NODE_NULL;
    return ctx->wins.root[idx];
}

void ig_win_size(const ig_ctx_t *ctx, ig_win_t win, float *out_w, float *out_h) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) {
        if (out_w) *out_w = 0.0f;
        if (out_h) *out_h = 0.0f;
        return;
    }
    if (out_w) *out_w = ctx->wins.w[idx];
    if (out_h) *out_h = ctx->wins.h[idx];
}

float ig_win_dpi_scale(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return 1.0f;
    return ctx->wins.dpi_scale[idx];
}

/* ==================== Node CRUD, Dirty Propagation & O(k) Teardown ==================== */

static void ig_propagate_window_idx(ig_ctx_t *ctx, uint32_t root_idx, uint16_t win_idx) {
    if (win_idx == IG_INVALID_WIN_IDX) return;
    if (ctx->nodes.first_child[root_idx] == IG_INVALID_IDX) {
        ctx->nodes.window_idx[root_idx] = win_idx;
        return;
    }
    if (!ig_scratch_ensure(ctx, 1u)) return;
    uint32_t sp = 0u;
    ctx->scratch_u32[sp++] = root_idx;
    while (sp > 0u) {
        uint32_t cur = ctx->scratch_u32[--sp];
        ctx->nodes.window_idx[cur] = win_idx;
        for (uint32_t c = ctx->nodes.first_child[cur]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
            if (!ig_scratch_ensure(ctx, sp + 1u)) return;
            ctx->scratch_u32[sp++] = c;
        }
    }
}

ig_node_t ig_node_create(ig_ctx_t *ctx, ig_node_kind_t kind) {
    if (!ctx) return IG_NODE_NULL;
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t idx;
    if (n->free_count > 0u) {
        idx = n->free_stack[--n->free_count];
    } else {
        if (!ig_nodes_grow(ctx, n->count + 1u)) return IG_NODE_NULL;
        idx = n->count++;
    }

    n->alive[idx]          = 1u;
    n->parent[idx]         = IG_INVALID_IDX;
    n->first_child[idx]    = IG_INVALID_IDX;
    n->last_child[idx]     = IG_INVALID_IDX;
    n->prev_sib[idx]       = IG_INVALID_IDX;
    n->next_sib[idx]       = IG_INVALID_IDX;
    n->child_count[idx]    = 0u;
    n->scope[idx]          = IG_SCOPE_NULL;
    n->scope_prev[idx]     = IG_INVALID_IDX;
    n->scope_next[idx]     = IG_INVALID_IDX;
    n->owned_scope[idx]    = IG_SCOPE_NULL;
    n->dirty[idx]          = (uint8_t)(IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    n->window_idx[idx]     = IG_INVALID_WIN_IDX;
    n->kind[idx]           = (uint8_t)kind;
    n->draggable[idx]      = 0u;

    n->layout_hot[idx]     = k_layout_hot_default;
    memset(&n->layout_out[idx], 0, sizeof(ig_layout_out_t));
    n->style_hot[idx]      = k_style_hot_default;

    n->ev_head[idx]        = IG_INVALID_IDX;
    n->content_idx[idx]    = IG_INVALID_IDX;
    n->a11y_idx[idx]       = IG_INVALID_IDX;
    n->style_ext_idx[idx]  = IG_INVALID_IDX;
    n->layout_ext_idx[idx] = IG_INVALID_IDX;
    n->meta_idx[idx]       = IG_INVALID_IDX;

    n->alive_count++;
    ig_signal_register_node(ctx, idx);

    ig_node_t h = { ig_handle_make(idx, n->generation[idx]) };
    return h;
}

bool ig_node_is_alive(const ig_ctx_t *ctx, ig_node_t node) {
    return ig_node_resolve(ctx, node, NULL);
}

uint32_t ig_node_alive_count(const ig_ctx_t *ctx) {
    return ctx ? ctx->nodes.alive_count : 0u;
}

void ig_node_mark_dirty(ig_ctx_t *ctx, ig_node_t node, uint8_t mask) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx) || mask == 0u) return;

    ig_nodes_soa_t *n = &ctx->nodes;
    n->dirty[idx] |= mask;
    if (ctx->trace_enabled) {
        ig_trace_record(ctx, IG_TRACE_NODE_DIRTY, node.raw, (uint32_t)mask, 0u, 0u);
    }

    if (mask & IG_DIRTY_LAYOUT) {
        n->layout_out[idx].measure_valid = false;
        n->layout_out[idx].place_valid   = false;
        uint32_t p = n->parent[idx];
        while (p != IG_INVALID_IDX && n->alive[p]) {
            n->layout_out[p].measure_valid = false;
            n->layout_out[p].place_valid   = false;
            uint8_t prev = n->dirty[p];
            n->dirty[p] |= (uint8_t)(IG_DIRTY_SUBTREE | IG_DIRTY_PAINT_SUBTREE);
            if ((prev & IG_DIRTY_SUBTREE) && (prev & IG_DIRTY_PAINT_SUBTREE)) break;
            p = n->parent[p];
        }
    } else if (mask & IG_DIRTY_PAINT) {
        /* Paint-only propagation: NEVER touches IG_DIRTY_LAYOUT or IG_DIRTY_SUBTREE!
         * Propagate all the way to root so stale bits on hidden subtrees can never drop repaints. */
        uint32_t p = n->parent[idx];
        while (p != IG_INVALID_IDX && n->alive[p]) {
            n->dirty[p] |= (uint8_t)IG_DIRTY_PAINT_SUBTREE;
            p = n->parent[p];
        }
    }
}

uint8_t ig_node_dirty_mask(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return 0u;
    return ctx->nodes.dirty[idx];
}

static void ig_node_unlink_idx(ig_ctx_t *ctx, uint32_t cidx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t pidx = n->parent[cidx];
    if (pidx == IG_INVALID_IDX) return;

    uint32_t prev = n->prev_sib[cidx];
    uint32_t next = n->next_sib[cidx];
    if (prev != IG_INVALID_IDX) n->next_sib[prev] = next;
    else                         n->first_child[pidx] = next;
    if (next != IG_INVALID_IDX) n->prev_sib[next] = prev;
    else                         n->last_child[pidx] = prev;

    if (n->child_count[pidx] > 0u) n->child_count[pidx]--;
    n->parent[cidx]   = IG_INVALID_IDX;
    n->prev_sib[cidx] = IG_INVALID_IDX;
    n->next_sib[cidx] = IG_INVALID_IDX;
    ig_node_mark_dirty(ctx, ig_node_from_idx(ctx, pidx), IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
}

bool ig_node_remove(ig_ctx_t *ctx, ig_node_t child) {
    uint32_t cidx = 0u;
    if (!ig_node_resolve(ctx, child, &cidx)) return false;
    ig_node_unlink_idx(ctx, cidx);
    return true;
}

bool ig_node_append(ig_ctx_t *ctx, ig_node_t parent, ig_node_t child) {
    uint32_t pidx = 0u, cidx = 0u;
    if (!ig_node_resolve(ctx, parent, &pidx) || !ig_node_resolve(ctx, child, &cidx)) return false;
    if (pidx == cidx) return false;
    /* Guard against ancestor cycles (cannot append an ancestor inside its own descendant) */
    for (uint32_t anc = ctx->nodes.parent[pidx]; anc != IG_INVALID_IDX; anc = ctx->nodes.parent[anc]) {
        if (anc == cidx) return false;
    }

    if (ctx->nodes.parent[cidx] != IG_INVALID_IDX) ig_node_unlink_idx(ctx, cidx);

    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t last = n->last_child[pidx];
    n->parent[cidx]   = pidx;
    n->prev_sib[cidx] = last;
    n->next_sib[cidx] = IG_INVALID_IDX;
    if (last != IG_INVALID_IDX) n->next_sib[last] = cidx;
    else                         n->first_child[pidx] = cidx;
    n->last_child[pidx] = cidx;
    n->child_count[pidx]++;

    if (n->window_idx[pidx] != IG_INVALID_WIN_IDX) {
        ig_propagate_window_idx(ctx, cidx, n->window_idx[pidx]);
    }
    ig_node_mark_dirty(ctx, child, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    ig_node_mark_dirty(ctx, parent, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    ig_a11y_role_t role = ig_node_a11y_role(ctx, cidx);
    if (role != IG_A11Y_ROLE_NONE) {
        ig_a11y_push_change(ctx, IG_A11Y_CHG_CREATED, child, parent,
                             role, ig_node_a11y_states(ctx, cidx));
    }
    return true;
}

bool ig_node_insert_before(ig_ctx_t *ctx, ig_node_t parent, ig_node_t child, ig_node_t before) {
    if (ig_node_is_null(before)) return ig_node_append(ctx, parent, child);
    uint32_t pidx = 0u, cidx = 0u, bidx = 0u;
    if (!ig_node_resolve(ctx, parent, &pidx) ||
        !ig_node_resolve(ctx, child, &cidx) ||
        !ig_node_resolve(ctx, before, &bidx)) return false;
    if (pidx == cidx || cidx == bidx || ctx->nodes.parent[bidx] != pidx) return false;
    for (uint32_t anc = ctx->nodes.parent[pidx]; anc != IG_INVALID_IDX; anc = ctx->nodes.parent[anc]) {
        if (anc == cidx) return false;
    }

    if (ctx->nodes.parent[cidx] != IG_INVALID_IDX) ig_node_unlink_idx(ctx, cidx);

    ig_nodes_soa_t *n = &ctx->nodes;
    uint32_t prev = n->prev_sib[bidx];
    n->parent[cidx]   = pidx;
    n->prev_sib[cidx] = prev;
    n->next_sib[cidx] = bidx;
    n->prev_sib[bidx] = cidx;
    if (prev != IG_INVALID_IDX) n->next_sib[prev] = cidx;
    else                         n->first_child[pidx] = cidx;
    n->child_count[pidx]++;

    if (n->window_idx[pidx] != IG_INVALID_WIN_IDX) {
        ig_propagate_window_idx(ctx, cidx, n->window_idx[pidx]);
    }
    ig_node_mark_dirty(ctx, child, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    ig_node_mark_dirty(ctx, parent, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    return true;
}

void ig_node_clear_children(ig_ctx_t *ctx, ig_node_t parent) {
    uint32_t pidx = 0u;
    if (!ig_node_resolve(ctx, parent, &pidx)) return;
    while (ctx->nodes.first_child[pidx] != IG_INVALID_IDX) {
        uint32_t cidx = ctx->nodes.first_child[pidx];
        ig_node_destroy(ctx, ig_node_from_idx(ctx, cidx));
    }
}

void ig_node_destroy(ig_ctx_t *ctx, ig_node_t node) {
    uint32_t root_idx = 0u;
    if (!ig_node_resolve(ctx, node, &root_idx)) return;

    uint32_t orig_parent_idx = ctx->nodes.parent[root_idx];
    ig_node_t surviving_parent = (orig_parent_idx != IG_INVALID_IDX)
                                ? ig_node_from_idx(ctx, orig_parent_idx) : IG_NODE_NULL;
    ig_node_unlink_idx(ctx, root_idx);

    /* Iterative BFS/DFS collection into local queue so O(k) teardown never overflows C stack
     * and handles re-entrant scope disposal safely. */
    ig_alloc_t *a = &ctx->alloc;
    uint32_t qcap = 64u, qlen = 0u;
    uint32_t *q = (uint32_t *)ig_mem_realloc(a, NULL, (size_t)qcap * sizeof(uint32_t));
    if (!q) return;
    q[qlen++] = root_idx;

    ig_nodes_soa_t *n = &ctx->nodes;
    for (uint32_t qi = 0u; qi < qlen; qi++) {
        uint32_t cur = q[qi];
        for (uint32_t c = n->first_child[cur]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (qlen >= qcap) {
                uint32_t ncap = qcap * 2u;
                uint32_t *nq = (uint32_t *)ig_mem_realloc(a, q, (size_t)ncap * sizeof(uint32_t));
                if (!nq) break;
                q = nq;
                qcap = ncap;
            }
            q[qlen++] = c;
        }
    }

    /* Tear down collected nodes in reverse order (children before parents) */
    for (uint32_t i = qlen; i > 0u; i--) {
        uint32_t idx = q[i - 1u];
        if (!n->alive[idx]) continue;

        ig_node_t h      = ig_node_from_idx(ctx, idx);
        ig_node_t par_h  = (n->parent[idx] != IG_INVALID_IDX)
                          ? ig_node_from_idx(ctx, n->parent[idx])
                          : ((idx == root_idx) ? surviving_parent : IG_NODE_NULL);
        ig_scope_t owned = n->owned_scope[idx];
        ig_a11y_role_t role = ig_node_a11y_role(ctx, idx);

        /* Mark dead & bump generation FIRST to prevent re-entrant double teardown */
        n->alive[idx]       = 0u;
        n->generation[idx]  = ig_gen_next(n->generation[idx]);
        n->owned_scope[idx] = IG_SCOPE_NULL;
        if (n->alive_count > 0u) n->alive_count--;

        ig_signal_unregister_node(ctx, idx);
        ig_event_on_node_destroyed(ctx, idx, h, par_h);
        ig_anim_cancel_for_node(ctx, h);
        ig_layout_cancel_node_obs(ctx, h);

        if (role != IG_A11Y_ROLE_NONE) {
            ig_a11y_push_change(ctx, IG_A11Y_CHG_REMOVED, h, par_h, role, 0u);
        }
        if ((n->layout_hot[idx].flags & IG_LH_BP_SCOPE) != 0u) {
            n->layout_hot[idx].flags &= (uint8_t)~IG_LH_BP_SCOPE;
            if (ctx->bp_scope_count > 0u) ctx->bp_scope_count--;
        }
        if (n->layout_out[idx].scroll_anim_active) {
            n->layout_out[idx].scroll_anim_active = false;
            if (ctx->active_scroll_anims > 0u) ctx->active_scroll_anims--;
        }
        n->layout_hot[idx].flags &= (uint8_t)~IG_LH_PORTAL_ROOT;
        ig_node_a11y_release(ctx, idx);
        ig_node_content_release(ctx, idx);
        ig_node_style_ext_release(ctx, idx);
        ig_node_layout_ext_release(ctx, idx);
        ig_node_meta_release(ctx, idx);

        n->parent[idx]      = IG_INVALID_IDX;
        n->first_child[idx] = IG_INVALID_IDX;
        n->last_child[idx]  = IG_INVALID_IDX;
        n->prev_sib[idx]    = IG_INVALID_IDX;
        n->next_sib[idx]    = IG_INVALID_IDX;
        n->child_count[idx] = 0u;
        n->window_idx[idx]  = IG_INVALID_WIN_IDX;

        if (n->free_count >= n->free_cap) {
            uint32_t ncap = n->free_cap ? n->free_cap * 2u : 64u;
            uint32_t *nf = (uint32_t *)ig_mem_realloc(a, n->free_stack, (size_t)ncap * sizeof(uint32_t));
            if (nf) { n->free_stack = nf; n->free_cap = ncap; }
        }
        if (n->free_count < n->free_cap) n->free_stack[n->free_count++] = idx;

        if (!ig_scope_is_null(owned)) {
            ig_scope_dispose(ctx, owned);
        }
    }

    ig_mem_free(a, q);
}

/* ==================== Traversal & Property Accessors ==================== */

ig_node_t ig_node_parent(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_NODE_NULL;
    uint32_t p = ctx->nodes.parent[idx];
    return p == IG_INVALID_IDX ? IG_NODE_NULL : ig_node_from_idx(ctx, p);
}

ig_node_t ig_node_first_child(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_NODE_NULL;
    uint32_t c = ctx->nodes.first_child[idx];
    return c == IG_INVALID_IDX ? IG_NODE_NULL : ig_node_from_idx(ctx, c);
}

ig_node_t ig_node_last_child(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_NODE_NULL;
    uint32_t c = ctx->nodes.last_child[idx];
    return c == IG_INVALID_IDX ? IG_NODE_NULL : ig_node_from_idx(ctx, c);
}

ig_node_t ig_node_next_sibling(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_NODE_NULL;
    uint32_t s = ctx->nodes.next_sib[idx];
    return s == IG_INVALID_IDX ? IG_NODE_NULL : ig_node_from_idx(ctx, s);
}

ig_node_t ig_node_prev_sibling(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_NODE_NULL;
    uint32_t s = ctx->nodes.prev_sib[idx];
    return s == IG_INVALID_IDX ? IG_NODE_NULL : ig_node_from_idx(ctx, s);
}

uint32_t ig_node_child_count(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return 0u;
    return ctx->nodes.child_count[idx];
}

ig_node_kind_t ig_node_kind(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_NODE_BOX;
    return (ig_node_kind_t)ctx->nodes.kind[idx];
}

ig_win_t ig_node_window(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_WIN_NULL;
    uint16_t widx = ctx->nodes.window_idx[idx];
    if (widx == IG_INVALID_WIN_IDX || (uint32_t)widx >= ctx->wins.count || !ctx->wins.alive[widx]) return IG_WIN_NULL;
    ig_win_t w = { ig_handle_make((uint32_t)widx, ctx->wins.generation[widx]) };
    return w;
}

ig_scope_t ig_node_scope(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return IG_SCOPE_NULL;
    return ctx->nodes.scope[idx];
}

void ig_node_set_user_id(ig_ctx_t *ctx, ig_node_t node, uint64_t user_id) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    if (user_id == 0u && ctx->nodes.meta_idx[idx] == IG_INVALID_IDX) return;
    ig_node_meta_t *m = ig_node_meta_ensure(ctx, idx);
    if (m) m->user_id = user_id;
}

uint64_t ig_node_user_id(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return 0u;
    const ig_node_meta_t *m = ig_node_meta_ro(ctx, idx);
    return m ? m->user_id : 0u;
}

static inline bool ig_edges_has_any(ig_edges_t e) {
    return ig_len_unit(e.top) != IG_LEN_AUTO || ig_len_unit(e.right) != IG_LEN_AUTO ||
           ig_len_unit(e.bottom) != IG_LEN_AUTO || ig_len_unit(e.left) != IG_LEN_AUTO;
}

void ig_node_set_layout_core_(ig_ctx_t *ctx, ig_node_t node, const ig_layout_in_t *in) {
    uint32_t idx = 0u;
    if (!in || !ig_node_resolve(ctx, node, &idx)) return;
    ig_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];
    lh->width_val      = ig_len_val(in->width);
    lh->height_val     = ig_len_val(in->height);
    lh->flex_grow      = in->flex_grow;
    lh->flex_shrink    = in->flex_shrink;
    lh->gap_x_val      = ig_len_val(in->gap_x);
    lh->gap_y_val      = ig_len_val(in->gap_y);
    lh->pad_t          = ig_len_val(in->pad.top);
    lh->pad_r          = ig_len_val(in->pad.right);
    lh->pad_b          = ig_len_val(in->pad.bottom);
    lh->pad_l          = ig_len_val(in->pad.left);
    lh->width_u        = (uint8_t)ig_len_unit(in->width);
    lh->height_u       = (uint8_t)ig_len_unit(in->height);
    lh->gap_x_u        = (uint8_t)ig_len_unit(in->gap_x);
    lh->gap_y_u        = (uint8_t)ig_len_unit(in->gap_y);
    lh->pad_t_u        = (uint8_t)ig_len_unit(in->pad.top);
    lh->pad_r_u        = (uint8_t)ig_len_unit(in->pad.right);
    lh->pad_b_u        = (uint8_t)ig_len_unit(in->pad.bottom);
    lh->pad_l_u        = (uint8_t)ig_len_unit(in->pad.left);
    lh->display        = (uint8_t)in->display;
    lh->dir            = (uint8_t)in->dir;
    lh->justify        = (uint8_t)in->justify;
    lh->align_items    = (uint8_t)in->align_items;
    lh->align_self     = (uint8_t)in->align_self;
    lh->align_content  = (uint8_t)in->align_content;
    lh->pos            = (uint8_t)in->pos;
    uint8_t keep_flags = (uint8_t)(lh->flags & (IG_LH_BP_SCOPE | IG_LH_PORTAL_ROOT));
    lh->flags          = (uint8_t)(keep_flags |
                                   (in->wrap          ? IG_LH_WRAP          : 0u) |
                                   (in->flip_clamp    ? IG_LH_FLIP_CLAMP    : 0u) |
                                   (in->scroll_x      ? IG_LH_SCROLL_X      : 0u) |
                                   (in->scroll_y      ? IG_LH_SCROLL_Y      : 0u) |
                                   (in->clip_overflow ? IG_LH_CLIP_OVERFLOW : 0u) |
                                   (in->auto_gutter   ? IG_LH_AUTO_GUTTER   : 0u));
    lh->grid_col_start = in->grid_col_start;
    lh->grid_row_start = in->grid_row_start;
    lh->grid_col_span  = in->grid_col_span;
    lh->grid_row_span  = in->grid_row_span;
    lh->show_from_bp   = in->show_from_bp;
    lh->show_until_bp  = in->show_until_bp;
    lh->stack_below_bp = in->stack_below_bp;

    float ar = (isfinite(in->aspect_ratio) && in->aspect_ratio > 0.001f) ? in->aspect_ratio : 0.0f;
    bool need_grid = (in->display == IG_DISPLAY_GRID || in->grid_col_count > 0u ||
                      in->grid_row_count > 0u || in->grid_auto_fit);
    bool need_ext  = need_grid || ((keep_flags & IG_LH_BP_SCOPE) != 0u) ||
                     ig_len_unit(in->flex_basis) != IG_LEN_AUTO ||
                     ig_len_unit(in->min_w) != IG_LEN_AUTO || ig_len_unit(in->max_w) != IG_LEN_AUTO ||
                     ig_len_unit(in->min_h) != IG_LEN_AUTO || ig_len_unit(in->max_h) != IG_LEN_AUTO ||
                     ig_len_unit(in->inset_x) != IG_LEN_AUTO || ig_len_unit(in->inset_y) != IG_LEN_AUTO ||
                     ig_edges_has_any(in->inset) || ar > 0.0f ||
                     !ig_node_is_null(in->anchor) || in->anchor_offset_px != 0.0f ||
                     in->anchor_side != IG_SIDE_BOTTOM || in->anchor_align != IG_ALIGN_AUTO ||
                     ig_edges_has_any(in->margin);

    if (need_ext) {
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, idx);
        if (lx) {
            lx->flex_basis       = in->flex_basis;
            lx->min_w            = in->min_w;
            lx->max_w            = in->max_w;
            lx->min_h            = in->min_h;
            lx->max_h            = in->max_h;
            lx->margin           = in->margin;
            lx->inset            = in->inset;
            lx->aspect_ratio     = ar;
            lx->inset_x          = in->inset_x;
            lx->inset_y          = in->inset_y;
            if (!ig_node_eq(lx->anchor, in->anchor)) {
                lx->has_last_anchor_rect = false;
                lx->last_anchor_rect     = (ig_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
            }
            lx->anchor           = in->anchor;
            if (!ig_node_is_null(in->anchor)) {
                uint32_t aidx = 0u;
                if (ig_node_resolve(ctx, in->anchor, &aidx)) {
                    ig_rect_t arect = ctx->nodes.layout_out[aidx].rect;
                    if (arect.w > 0.0f || arect.h > 0.0f) {
                        lx->last_anchor_rect     = arect;
                        lx->has_last_anchor_rect = true;
                    }
                }
            }
            lx->anchor_offset_px = in->anchor_offset_px;
            lx->anchor_side      = (uint8_t)in->anchor_side;
            lx->anchor_align     = (uint8_t)in->anchor_align;
            if (need_grid) {
                ig_grid_data_t *gd = ig_node_grid_ensure(ctx, idx);
                if (gd) {
                    gd->grid_col_count      = in->grid_col_count;
                    gd->grid_row_count      = in->grid_row_count;
                    gd->grid_auto_fit       = in->grid_auto_fit;
                    gd->grid_auto_fit_track = in->grid_auto_fit_track;
                    memcpy(gd->grid_cols, in->grid_cols, sizeof(gd->grid_cols));
                    memcpy(gd->grid_rows, in->grid_rows, sizeof(gd->grid_rows));
                }
            } else if (lx->grid_pool_idx != IG_INVALID_IDX) {
                ig_node_grid_release(ctx, idx);
            }
        }
    } else if (ctx->nodes.layout_ext_idx[idx] != IG_INVALID_IDX) {
        ig_node_layout_ext_release(ctx, idx);
    }

    if (ctx->nodes.parent[idx] == IG_INVALID_IDX && !ctx->trace_enabled) {
        ctx->nodes.dirty[idx] |= (uint8_t)(IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        ctx->nodes.layout_out[idx].measure_valid = false;
        ctx->nodes.layout_out[idx].place_valid   = false;
    } else {
        ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    if (!ig_node_is_null(ctx->focus_node) && !ig_node_is_effectively_visible(ctx, ctx->focus_node)) {
        ig_focus_clear(ctx);
    }
}

void (ig_node_set_layout)(ig_ctx_t *ctx, ig_node_t node, const ig_layout_in_t *in) {
    ig_node_set_layout_core_(ctx, node, in);
    if (ctx && in) {
        if (in->pos == IG_POS_STICKY) ig_sticky_register_(ctx);
        if (in->align_items == IG_ALIGN_BASELINE || in->align_self == IG_ALIGN_BASELINE) {
            ig_baseline_register_(ctx);
        }
    }
}

const ig_layout_in_t *ig_node_get_layout(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return NULL;
    ig_ctx_t *mctx = (ig_ctx_t *)ctx;
    ig_layout_in_t *out = &mctx->layout_scratch[mctx->layout_scratch_cursor++ & 3u];
    const ig_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];

    memset(out, 0, sizeof(*out));
    out->display          = (ig_display_t)lh->display;
    out->dir              = (ig_flex_dir_t)lh->dir;
    out->wrap             = (lh->flags & IG_LH_WRAP) != 0u;
    out->justify          = (ig_align_t)lh->justify;
    out->align_items      = (ig_align_t)lh->align_items;
    out->align_self       = (ig_align_t)lh->align_self;
    out->align_content    = (ig_align_t)lh->align_content;
    out->flex_grow        = lh->flex_grow;
    out->flex_shrink      = lh->flex_shrink;
    out->width            = ig_lh_width(lh);
    out->height           = ig_lh_height(lh);
    out->pad              = ig_lh_pad(lh);
    out->gap_x            = ig_lh_gap_x(lh);
    out->gap_y            = ig_lh_gap_y(lh);
    out->grid_col_start   = lh->grid_col_start;
    out->grid_row_start   = lh->grid_row_start;
    out->grid_col_span    = lh->grid_col_span;
    out->grid_row_span    = lh->grid_row_span;
    out->pos              = (ig_pos_mode_t)lh->pos;
    out->flip_clamp       = (lh->flags & IG_LH_FLIP_CLAMP) != 0u;
    out->scroll_x         = (lh->flags & IG_LH_SCROLL_X) != 0u;
    out->scroll_y         = (lh->flags & IG_LH_SCROLL_Y) != 0u;
    out->clip_overflow    = (lh->flags & IG_LH_CLIP_OVERFLOW) != 0u;
    out->auto_gutter      = (lh->flags & IG_LH_AUTO_GUTTER) != 0u;
    out->show_from_bp     = lh->show_from_bp;
    out->show_until_bp    = lh->show_until_bp;
    out->stack_below_bp   = lh->stack_below_bp;

    const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
    if (lx) {
        out->flex_basis       = lx->flex_basis;
        out->min_w            = lx->min_w;
        out->max_w            = lx->max_w;
        out->min_h            = lx->min_h;
        out->max_h            = lx->max_h;
        out->margin           = lx->margin;
        out->inset            = lx->inset;
        out->aspect_ratio     = lx->aspect_ratio;
        out->inset_x          = lx->inset_x;
        out->inset_y          = lx->inset_y;
        out->anchor           = lx->anchor;
        out->anchor_side      = (ig_side_t)lx->anchor_side;
        out->anchor_align     = (ig_align_t)lx->anchor_align;
        out->anchor_offset_px = lx->anchor_offset_px;
        if (lx->grid_pool_idx != IG_INVALID_IDX) {
            const ig_grid_data_t *gd = &ctx->nodes.grid_pool[lx->grid_pool_idx];
            out->grid_col_count      = gd->grid_col_count;
            out->grid_row_count      = gd->grid_row_count;
            out->grid_auto_fit       = gd->grid_auto_fit;
            out->grid_auto_fit_track = gd->grid_auto_fit_track;
            memcpy(out->grid_cols, gd->grid_cols, sizeof(out->grid_cols));
            memcpy(out->grid_rows, gd->grid_rows, sizeof(out->grid_rows));
        }
    }
    return out;
}

const ig_layout_out_t *ig_node_get_rect_out(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return NULL;
    return &ctx->nodes.layout_out[idx];
}

ig_rect_t ig_node_rect(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) {
        ig_rect_t z = { 0, 0, 0, 0 };
        return z;
    }
    ig_rect_t r = ctx->nodes.layout_out[idx].rect;
    float sdx = 0.0f, sdy = 0.0f;
    ig_node_sticky_total_offset(ctx, idx, &sdx, &sdy);
    r.x += sdx;
    r.y += sdy;
    return r;
}

/* Paint-only style mutators: mark ONLY IG_DIRTY_PAINT (0 layout work!) */
void ig_node_set_style(ig_ctx_t *ctx, ig_node_t node, const ig_style_t *style) {
    uint32_t idx = 0u;
    if (!style || !ig_node_resolve(ctx, node, &idx)) return;
    ig_style_hot_t *sh = &ctx->nodes.style_hot[idx];
    bool custom_rad = (fabsf(style->radius.tl - style->radius.tr) > 1e-4f ||
                       fabsf(style->radius.tl - style->radius.br) > 1e-4f ||
                       fabsf(style->radius.tl - style->radius.bl) > 1e-4f);
    bool has_bcol   = (style->border_color.a > 1e-5f || style->border_color.r > 1e-5f ||
                       style->border_color.g > 1e-5f || style->border_color.b > 1e-5f);
    float prev_opacity = sh->opacity;
    sh->bg_color       = style->bg_color;
    sh->border_w       = style->border_w;
    sh->radius_all     = style->radius.tl;
    sh->opacity        = style->opacity;
    sh->z_index        = style->z_index;
    sh->bg_kind        = (uint8_t)style->bg_kind;
    sh->bg_tok         = (uint8_t)style->bg_tok;
    sh->border_tok     = (uint8_t)style->border_tok;
    sh->elev           = (uint8_t)style->elev;
    sh->pointer_events = (uint8_t)style->pointer_events;
    sh->cursor         = (uint8_t)style->cursor;
    uint8_t keep_flags = (uint8_t)(sh->flags & (IG_SH_HOVER_REVEAL | IG_SH_INTERACTIVE));
    sh->flags          = (uint8_t)(keep_flags |
                                   (style->focus_ring_enabled ? IG_SH_FOCUS_RING    : 0u) |
                                   (custom_rad                ? IG_SH_CUSTOM_RADII  : 0u) |
                                   (has_bcol                  ? IG_SH_BORDER_COLOR  : 0u) |
                                   (style->tactile_sheen      ? IG_SH_TACTILE_SHEEN : 0u));
    sh->inner_rim_q    = (style->inner_rim > 0.0f)
                       ? (uint8_t)(ig_clampf(style->inner_rim, 0.0f, 1.0f) * 255.0f + 0.5f)
                       : 0u;

    const ig_style_ext_t *prev_ext = ig_node_style_ext_ro(ctx, idx);
    bool keep_accent = (prev_ext != NULL && prev_ext->has_accent_override);
    bool need_ext = (keep_accent || custom_rad || has_bcol ||
                     style->bg_kind == IG_BG_LINEAR_GRAD || style->bg_kind == IG_BG_RADIAL_GRAD ||
                     style->grad_stop_count > 0u || style->shadow.enabled || style->has_transform ||
                     style->backdrop_blur_px > 0.0f || style->glass_crystal || style->glass_bevel_px > 0.0f ||
                     style->use_paint_frac || style->use_paint_slide);
    if (need_ext) {
        ig_style_ext_t *ext = ig_node_style_ext_ensure(ctx, idx);
        if (ext) {
            ext->border_color      = style->border_color;
            ext->radius            = style->radius;
            ext->grad_angle_deg    = style->grad_angle_deg;
            ext->grad_stop_count   = style->grad_stop_count;
            memcpy(ext->grad_stops, style->grad_stops, sizeof(ext->grad_stops));
            ext->shadow            = style->shadow;
            ext->has_transform     = style->has_transform;
            ext->transform         = style->transform;
            ext->backdrop_blur_px  = style->backdrop_blur_px;
            ext->glass_crystal     = style->glass_crystal;
            ext->glass_bevel_px    = style->glass_bevel_px;
            ext->use_paint_frac    = style->use_paint_frac;
            ext->paint_from_bottom = style->paint_from_bottom;
            ext->paint_w_frac      = style->paint_w_frac;
            ext->paint_h_frac      = style->paint_h_frac;
            ext->use_paint_slide   = style->use_paint_slide;
            ext->paint_slide_x     = style->paint_slide_x;
            ext->paint_slide_y     = style->paint_slide_y;
        }
    } else if (ctx->nodes.style_ext_idx[idx] != IG_INVALID_IDX) {
        ig_node_style_ext_release(ctx, idx);
    }

    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
    if ((prev_opacity <= 0.01f) != (sh->opacity <= 0.01f)) {
        ig_a11y_push_change(ctx, IG_A11Y_CHG_UPDATED, node,
                             ig_node_parent(ctx, node),
                             ig_node_a11y_role(ctx, idx),
                             ig_node_a11y_states(ctx, idx));
    }
}

const ig_style_t *ig_node_get_style(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return NULL;
    ig_ctx_t *mctx = (ig_ctx_t *)ctx;
    ig_style_t *out = &mctx->style_scratch[mctx->style_scratch_cursor++ & 3u];
    const ig_style_hot_t *sh = &ctx->nodes.style_hot[idx];

    memset(out, 0, sizeof(*out));
    out->bg_kind            = (ig_bg_kind_t)sh->bg_kind;
    out->bg_tok             = (ig_color_tok_t)sh->bg_tok;
    out->bg_color           = sh->bg_color;
    out->border_w           = sh->border_w;
    out->border_tok         = (ig_color_tok_t)sh->border_tok;
    out->radius             = ig_radii_all(sh->radius_all);
    out->elev               = (ig_elev_t)sh->elev;
    out->opacity            = sh->opacity;
    out->z_index            = sh->z_index;
    out->pointer_events     = (ig_pointer_events_t)sh->pointer_events;
    out->cursor             = (ig_cursor_t)sh->cursor;
    out->focus_ring_enabled = (sh->flags & IG_SH_FOCUS_RING) != 0u;
    out->tactile_sheen      = (sh->flags & IG_SH_TACTILE_SHEEN) != 0u;
    out->inner_rim          = (float)sh->inner_rim_q / 255.0f;

    const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, idx);
    if (ext) {
        if (sh->flags & IG_SH_BORDER_COLOR) out->border_color = ext->border_color;
        if (sh->flags & IG_SH_CUSTOM_RADII) out->radius       = ext->radius;
        out->grad_angle_deg    = ext->grad_angle_deg;
        out->grad_stop_count   = ext->grad_stop_count;
        memcpy(out->grad_stops, ext->grad_stops, sizeof(out->grad_stops));
        out->shadow            = ext->shadow;
        out->has_transform     = ext->has_transform;
        out->transform         = ext->transform;
        out->backdrop_blur_px  = ext->backdrop_blur_px;
        out->glass_crystal     = ext->glass_crystal;
        out->glass_bevel_px    = ext->glass_bevel_px;
        out->use_paint_frac    = ext->use_paint_frac;
        out->paint_from_bottom = ext->paint_from_bottom;
        out->paint_w_frac      = ext->paint_w_frac;
        out->paint_h_frac      = ext->paint_h_frac;
        out->use_paint_slide   = ext->use_paint_slide;
        out->paint_slide_x     = ext->paint_slide_x;
        out->paint_slide_y     = ext->paint_slide_y;
    } else {
        out->transform = ig_affine_identity();
    }
    return out;
}

void ig_node_set_bg_color(ig_ctx_t *ctx, ig_node_t node, ig_rgba_t color) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_style_hot_t *st = &ctx->nodes.style_hot[idx];
    if (st->bg_kind == (uint8_t)IG_BG_SOLID && st->bg_tok == (uint8_t)IG_TOK_NONE && ig_rgba_eq(st->bg_color, color)) return;
    st->bg_kind  = (uint8_t)IG_BG_SOLID;
    st->bg_tok   = (uint8_t)IG_TOK_NONE;
    st->bg_color = color;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_bg_tok(ig_ctx_t *ctx, ig_node_t node, ig_color_tok_t tok) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_style_hot_t *st = &ctx->nodes.style_hot[idx];
    st->bg_kind = (uint8_t)((tok == IG_TOK_NONE) ? IG_BG_NONE : IG_BG_SOLID);
    st->bg_tok  = (uint8_t)tok;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_opacity(ig_ctx_t *ctx, ig_node_t node, float opacity) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    opacity = ig_clampf(opacity, 0.0f, 1.0f);
    float prev = ctx->nodes.style_hot[idx].opacity;
    if (fabsf(prev - opacity) < 1e-5f) return;
    ctx->nodes.style_hot[idx].opacity = opacity;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
    if ((prev <= 0.01f) != (opacity <= 0.01f)) {
        ig_a11y_push_change(ctx, IG_A11Y_CHG_UPDATED, node,
                             ig_node_parent(ctx, node),
                             ig_node_a11y_role(ctx, idx),
                             ig_node_a11y_states(ctx, idx));
    }
}

void ig_node_set_transform(ig_ctx_t *ctx, ig_node_t node, ig_affine2d_t tf) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_style_ext_t *ext = ig_node_style_ext_ensure(ctx, idx);
    if (!ext) return;
    ext->transform     = tf;
    ext->has_transform = true;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_shadow(ig_ctx_t *ctx, ig_node_t node, ig_shadow_t shadow) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    if (!shadow.enabled) {
        ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, idx);
        if (ext) ext->shadow = shadow;
    } else {
        ig_style_ext_t *ext = ig_node_style_ext_ensure(ctx, idx);
        if (ext) ext->shadow = shadow;
    }
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_backdrop_blur(ig_ctx_t *ctx, ig_node_t node, float blur_px) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    float b = blur_px > 0.0f ? blur_px : 0.0f;
    if (b <= 0.0f) {
        ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, idx);
        if (ext) ext->backdrop_blur_px = 0.0f;
    } else {
        ig_style_ext_t *ext = ig_node_style_ext_ensure(ctx, idx);
        if (ext) ext->backdrop_blur_px = b;
    }
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_glass_crystal(ig_ctx_t *ctx, ig_node_t node, bool enabled, float bevel_px) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    float bv = bevel_px > 0.0f ? bevel_px : 0.0f;
    if (!enabled && bv <= 0.0f) {
        ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, idx);
        if (ext) {
            ext->glass_crystal  = false;
            ext->glass_bevel_px = 0.0f;
        }
    } else {
        ig_style_ext_t *ext = ig_node_style_ext_ensure(ctx, idx);
        if (ext) {
            ext->glass_crystal  = enabled;
            ext->glass_bevel_px = bv;
        }
    }
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_z_index(ig_ctx_t *ctx, ig_node_t node, int16_t z) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    if (ctx->nodes.style_hot[idx].z_index == z) return;
    ctx->nodes.style_hot[idx].z_index = z;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_pointer_events(ig_ctx_t *ctx, ig_node_t node, ig_pointer_events_t pe) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.style_hot[idx].pointer_events = (uint8_t)pe;
}

void ig_node_set_scroll(ig_ctx_t *ctx, ig_node_t node, float sx, float sy) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    bool pending_layout =
        ((ctx->nodes.dirty[idx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) != 0u) ||
        !lo->place_valid;
    if (pending_layout) {
        /* Avoid clamping against stale pre-layout content_w/content_h; ig_layout_node
         * will place children at this offset and clamp against freshly measured content. */
        float nx = (li->flags & IG_LH_SCROLL_X) ? fmaxf(0.0f, sx) : 0.0f;
        float ny = (li->flags & IG_LH_SCROLL_Y) ? fmaxf(0.0f, sy) : 0.0f;
        lo->scroll_target_x    = nx;
        lo->scroll_target_y    = ny;
        if (lo->scroll_anim_active) {
            lo->scroll_anim_active = false;
            if (ctx->active_scroll_anims > 0u) ctx->active_scroll_anims--;
        }
        if (fabsf(lo->scroll_x - nx) > 1e-4f || fabsf(lo->scroll_y - ny) > 1e-4f) {
            lo->scroll_x = nx;
            lo->scroll_y = ny;
            ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
        return;
    }
    (void)ig_scroll_apply_offset(ctx, idx, sx, sy, true);
}

void ig_node_set_display(ig_ctx_t *ctx, ig_node_t node, ig_display_t display) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    if (ctx->nodes.layout_hot[idx].display == (uint8_t)display) return;
    ctx->nodes.layout_hot[idx].display = (uint8_t)display;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    if (display == IG_DISPLAY_NONE && !ig_node_is_null(ctx->focus_node) &&
        !ig_node_is_effectively_visible(ctx, ctx->focus_node)) {
        ig_focus_clear(ctx);
    }
}

/* ==================== Content Setters ==================== */

static bool ig_node_set_text_buf(ig_ctx_t *ctx, uint32_t idx, const char *text, size_t len) {
    if (!text) len = 0u;
    ig_node_content_t *c = ig_node_content_mut_if(ctx, idx);
    if (!c && len == 0u) return false;
    if (!c) {
        c = ig_node_content_ensure(ctx, idx);
        if (!c) return false;
    }
    if (c->text && c->text_len == (uint32_t)len && (len == 0u || memcmp(c->text, text, len) == 0)) {
        return false;
    }
    if (len > (size_t)0x3FFFFFFEu) return false;
    if (len + 1u > c->text_cap) {
        uint32_t ncap = ig_next_cap_u32(c->text_cap, (uint32_t)(len + 1u), 32u, 0x40000000u);
        if (ncap == 0u) return false;
        char *nb = (char *)ig_mem_realloc(&ctx->alloc, c->text, ncap);
        if (!nb) return false;
        c->text     = nb;
        c->text_cap = ncap;
    }
    if (len > 0u) memcpy(c->text, text, len);
    c->text[len]     = '\0';
    c->text_len      = (uint32_t)len;
    c->prewrap_valid = false;
    return true;
}

void ig_node_set_text_raw_n_(ig_ctx_t *ctx, uint32_t idx, const char *text, size_t len) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return;
    if (!ig_node_set_text_buf(ctx, idx, text, len)) return;
    ig_node_mark_dirty(ctx, ig_node_from_idx(ctx, idx), IG_DIRTY_LAYOUT | IG_DIRTY_PAINT | IG_DIRTY_A11Y);
}

void ig_node_set_text_initial_(ig_ctx_t *ctx, ig_node_t node, const char *text) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    size_t len = text ? strlen(text) : 0u;
    if (!ig_node_set_text_buf(ctx, idx, text, len)) return;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT | IG_DIRTY_A11Y);
}

void ig_node_set_text_n(ig_ctx_t *ctx, ig_node_t node, const char *text, size_t len) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *cm = ig_node_content_ensure(ctx, idx);
    if (cm) cm->text_dyn_flags |= IG_TEXT_DYN_RUNTIME;
    if (!ig_node_set_text_buf(ctx, idx, text, len)) return;

    const ig_node_content_t *c  = ig_node_content_ro(ctx, idx);
    const ig_layout_hot_t   *li = &ctx->nodes.layout_hot[idx];
    const ig_layout_out_t   *lo = &ctx->nodes.layout_out[idx];
    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    if (c && c->fixed_box && lo->place_valid && fabsf(lo->place_rem_px - rem_px) < 0.01f &&
        lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        float pt = ig_len_resolve(ig_lh_len(li->pad_t, li->pad_t_u), lo->rect.h, rem_px, 0.0f);
        float pr = ig_len_resolve(ig_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
        float pb = ig_len_resolve(ig_lh_len(li->pad_b, li->pad_b_u), lo->rect.h, rem_px, 0.0f);
        float pl = ig_len_resolve(ig_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
        float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;
        float box_h = lo->rect.h > (pt + pb) ? (lo->rect.h - pt - pb) : 0.0f;
        bool needs_prewrap = false;
        ig_vec2_t ts = ig_layout_measure_text_node_ex(ctx, idx, c->wrap ? box_w : 1e6f, &needs_prewrap);
        if (ts.x <= box_w + 1.5f && ts.y <= box_h + 1.5f) {
            if (cm) {
                cm->needs_prewrap      = needs_prewrap;
                cm->prewrap_valid      = true;
                cm->prewrap_measured_w = c->wrap ? box_w : lo->rect.w;
                cm->prewrap_rem_px     = rem_px;
            }
            ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT | IG_DIRTY_A11Y);
            return;
        }
    }
    ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT | IG_DIRTY_A11Y);
}

void ig_node_set_text(ig_ctx_t *ctx, ig_node_t node, const char *text) {
    ig_node_set_text_n(ctx, node, text, text ? strlen(text) : 0u);
}

void ig_node_set_text_n_paint_only(ig_ctx_t *ctx, ig_node_t node, const char *text, size_t len) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    if (!ig_node_set_text_buf(ctx, idx, text, len)) return;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT | IG_DIRTY_A11Y);
}

void ig_node_set_text_paint_only(ig_ctx_t *ctx, ig_node_t node, const char *text) {
    ig_node_set_text_n_paint_only(ctx, node, text, text ? strlen(text) : 0u);
}

void ig_node_set_text_fixed_box(ig_ctx_t *ctx, ig_node_t node, bool fixed_box) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (c) c->fixed_box = fixed_box;
}

const char *ig_node_get_text(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return "";
    const char *t = ig_node_text_ro(ctx, idx);
    return t ? t : "";
}

void ig_node_set_text_style(ig_ctx_t *ctx, ig_node_t node, ig_type_role_t role,
                             ig_color_tok_t fg_tok, ig_rgba_t fg_color, bool wrap) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    bool layout_changed = (c->type_role != role) || (c->wrap != wrap);
    c->type_role    = role;
    c->monospace    = ig_type_role_is_mono(role);
    c->fg_tok       = fg_tok;
    c->fg_color     = fg_color;
    c->has_fg_color = (fg_tok == IG_TOK_NONE && fg_color.a > 0.0f);
    c->wrap         = wrap;
    if (layout_changed) c->prewrap_valid = false;
    ig_node_mark_dirty(ctx, node, layout_changed ? (uint8_t)(IG_DIRTY_LAYOUT | IG_DIRTY_PAINT)
                                                  : (uint8_t)IG_DIRTY_PAINT);
}

void ig_node_set_fg_color(ig_ctx_t *ctx, ig_node_t node, ig_rgba_t color) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->has_fg_color && c->fg_tok == IG_TOK_NONE && ig_rgba_eq(c->fg_color, color)) return;
    c->fg_tok       = IG_TOK_NONE;
    c->fg_color     = color;
    c->has_fg_color = true;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_fg_tok(ig_ctx_t *ctx, ig_node_t node, ig_color_tok_t tok) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->fg_tok == tok && !c->has_fg_color) return;
    c->fg_tok       = tok;
    c->has_fg_color = false;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_text_align(ig_ctx_t *ctx, ig_node_t node, ig_text_align_t align) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    uint8_t a = (uint8_t)align;
    if (c->text_align != a) {
        c->text_align = a;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
    }
}

void ig_node_set_text_weight(ig_ctx_t *ctx, ig_node_t node, ig_font_weight_t weight) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    uint8_t w = (uint8_t)((uint32_t)weight <= (uint32_t)IG_WEIGHT_BOLD ? weight : IG_WEIGHT_AUTO);
    if (w != 0u) g_ig_typo_ext_registered = 1u;
    if (c->font_weight_override != w) {
        c->font_weight_override = w;
        c->prewrap_valid        = false;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

void ig_node_set_text_tabular_nums(ig_ctx_t *ctx, ig_node_t node, bool tabular_nums) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (tabular_nums) g_ig_typo_ext_registered = 1u;
    if (c->tabular_nums != tabular_nums) {
        c->tabular_nums  = tabular_nums;
        c->prewrap_valid = false;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

void ig_node_set_text_letter_spacing(ig_ctx_t *ctx, ig_node_t node, float letter_spacing_em) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    float clamped = ig_clamp_letter_spacing_em(letter_spacing_em);
    if (clamped != 0.0f) g_ig_typo_ext_registered = 1u;
    if (fabsf(c->letter_spacing_em - clamped) > 1e-6f) {
        c->letter_spacing_em = clamped;
        c->prewrap_valid     = false;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

void ig_node_set_text_overflow(ig_ctx_t *ctx, ig_node_t node, ig_text_overflow_t overflow) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->overflow != overflow) {
        c->overflow = overflow;
        if (overflow != IG_TEXT_ELLIPSIS) c->is_truncated = false;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    if (overflow == IG_TEXT_ELLIPSIS && !c->ellipsis_tip_wired) {
        c->ellipsis_tip_wired = true;
        ig_ellipsis_wire_tooltip(ctx, node);
    }
}

void ig_node_set_text_max_lines(ig_ctx_t *ctx, ig_node_t node, uint16_t max_lines) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->max_lines != max_lines) {
        c->max_lines     = max_lines;
        c->prewrap_valid = false;
        ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    if (max_lines > 0u && !c->ellipsis_tip_wired) {
        c->ellipsis_tip_wired = true;
        ig_ellipsis_wire_tooltip(ctx, node);
    }
}

bool ig_node_is_text_truncated(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    return ig_text_node_is_truncated(ctx, idx);
}

void ig_node_set_text_spans(ig_ctx_t *ctx, ig_node_t node, const ig_text_span_t *spans, uint32_t count) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    if (count > 0u && !spans) count = 0u;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (count > c->span_cap) {
        ig_text_span_t *ns = (ig_text_span_t *)ig_mem_realloc(&ctx->alloc, c->spans,
                                                                 (size_t)count * sizeof(ig_text_span_t));
        if (!ns) return;
        c->spans    = ns;
        c->span_cap = count;
    }
    if (count > 0u) memcpy(c->spans, spans, (size_t)count * sizeof(ig_text_span_t));
    c->span_count    = count;
    c->prewrap_valid = false;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_span_click(ig_ctx_t *ctx, ig_node_t node, ig_span_click_fn fn, void *ud) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = fn ? ig_node_content_ensure(ctx, idx) : ig_node_content_mut_if(ctx, idx);
    if (!c) return;
    c->span_click_fn = fn;
    c->span_click_ud = ud;
}

void ig_node_set_text_selectable(ig_ctx_t *ctx, ig_node_t node, bool selectable) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (c) {
        c->selectable     = selectable;
        c->non_selectable = !selectable;
        if (!selectable) {
            c->sel_anchor = 0u;
            c->sel_cursor = 0u;
        }
    }
    if (selectable) ig_cmenu_register_(ctx);
    ctx->nodes.style_hot[idx].cursor = (uint8_t)(selectable ? IG_CURSOR_TEXT : IG_CURSOR_INHERIT);
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_text_selection(ig_ctx_t *ctx, ig_node_t node, uint32_t start, uint32_t end) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_mut_if(ctx, idx);
    if (!c) return;
    if (start > c->text_len) start = c->text_len;
    if (end   > c->text_len) end   = c->text_len;
    if (c->sel_anchor == start && c->sel_cursor == end) return;
    c->sel_anchor = start;
    c->sel_cursor = end;
    if (start != end) ctx->active_text_sel_node = node;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

bool ig_node_get_text_selection(const ig_ctx_t *ctx, ig_node_t node, uint32_t *out_lo, uint32_t *out_hi) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) {
        if (out_lo) *out_lo = 0u;
        if (out_hi) *out_hi = 0u;
        return false;
    }
    const ig_node_content_t *c = ig_node_content_ro(ctx, idx);
    if (!c) {
        if (out_lo) *out_lo = 0u;
        if (out_hi) *out_hi = 0u;
        return false;
    }
    uint32_t a = c->sel_anchor <= c->text_len ? c->sel_anchor : c->text_len;
    uint32_t b = c->sel_cursor <= c->text_len ? c->sel_cursor : c->text_len;
    uint32_t lo = a < b ? a : b;
    uint32_t hi = a < b ? b : a;
    if (out_lo) *out_lo = lo;
    if (out_hi) *out_hi = hi;
    return hi > lo;
}

bool ig_node_get_selected_text(const ig_ctx_t *ctx, ig_node_t node, ig_str_buf_t *out) {
    if (!out) return false;
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    uint32_t lo = 0u, hi = 0u;
    if (!ig_node_get_text_selection(ctx, node, &lo, &hi)) {
        ig_str_buf_clear(out);
        return false;
    }
    const ig_node_content_t *c = ig_node_content_ro(ctx, idx);
    if (!c || !c->text) return false;
    return ig_str_buf_set(out, c->text + lo, (size_t)(hi - lo));
}

bool ig_ctx_node_in_text_selection(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t lo = 0u, hi = 0u;
    return ig_node_get_text_selection(ctx, node, &lo, &hi);
}

static void ig_sel_collect_walk(const ig_ctx_t *ctx, uint32_t idx, uint32_t depth,
                                ig_str_buf_t *out, bool *any_found) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx] || depth > 64u) return;
    if (ctx->nodes.kind[idx] == IG_NODE_TEXT) {
        const ig_node_content_t *c = ig_node_content_ro(ctx, idx);
        if (c && c->text && c->sel_anchor != c->sel_cursor) {
            uint32_t a = c->sel_anchor <= c->text_len ? c->sel_anchor : c->text_len;
            uint32_t b = c->sel_cursor <= c->text_len ? c->sel_cursor : c->text_len;
            uint32_t lo = a < b ? a : b, hi = a < b ? b : a;
            if (hi > lo) {
                *any_found = true;
                if (out) {
                    if (out->len > 0u) (void)ig_str_buf_append(out, "\n", 1u);
                    (void)ig_str_buf_append(out, c->text + lo, (size_t)(hi - lo));
                } else {
                    return;
                }
            }
        }
    }
    for (uint32_t ch = ctx->nodes.first_child[idx]; ch != IG_INVALID_IDX; ch = ctx->nodes.next_sib[ch]) {
        ig_sel_collect_walk(ctx, ch, depth + 1u, out, any_found);
        if (!out && *any_found) return;
    }
}

bool ig_ctx_has_text_selection(const ig_ctx_t *ctx) {
    if (!ctx) return false;
    uint32_t lo = 0u, hi = 0u;
    if (ig_node_get_text_selection(ctx, ctx->active_text_sel_node, &lo, &hi)) return true;
    uint32_t ridx = 0u;
    if (ctx->text_sel_multi && ig_node_resolve(ctx, ctx->text_sel_scope_root, &ridx)) {
        bool found = false;
        ig_sel_collect_walk(ctx, ridx, 0u, NULL, &found);
        return found;
    }
    return false;
}

bool ig_ctx_get_selected_text(const ig_ctx_t *ctx, ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    ig_str_buf_clear(out);
    uint32_t ridx = 0u;
    if (ctx->text_sel_multi && ig_node_resolve(ctx, ctx->text_sel_scope_root, &ridx)) {
        bool found = false;
        ig_sel_collect_walk(ctx, ridx, 0u, out, &found);
        if (found) return out->len > 0u;
    }
    return ig_node_get_selected_text(ctx, ctx->active_text_sel_node, out);
}

void ig_node_set_icon(ig_ctx_t *ctx, ig_node_t node, ig_icon_t icon, float size_rem,
                       ig_color_tok_t fg_tok, ig_rgba_t fg_color) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    float new_sz = size_rem > 0.0f ? size_rem : 1.15f;
    bool size_changed = (c->icon_size_rem <= 0.0f) || (fabsf(c->icon_size_rem - new_sz) > 1e-4f);
    c->icon          = icon;
    c->icon_size_rem = new_sz;
    c->fg_tok        = fg_tok;
    c->fg_color      = fg_color;
    c->has_fg_color  = (fg_tok == IG_TOK_NONE && fg_color.a > 0.0f);
    c->vec_path_gen++;
    c->vec_cache_valid = false;
    ig_node_mark_dirty(ctx, node, size_changed ? (uint8_t)(IG_DIRTY_LAYOUT | IG_DIRTY_PAINT)
                                                : (uint8_t)IG_DIRTY_PAINT);
}

void ig_node_set_image(ig_ctx_t *ctx, ig_node_t node, uint32_t image_id,
                        ig_rgba_t tint, ig_image_fit_t fit, bool explicit_dimmed) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    c->image_id     = image_id;
    c->image_tint   = (tint.a > 0.0f || tint.r > 0.0f || tint.g > 0.0f || tint.b > 0.0f)
                    ? tint : ig_rgba(1.0f, 1.0f, 1.0f, 1.0f);
    c->image_fit    = fit;
    c->image_dimmed = explicit_dimmed;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_vector(ig_ctx_t *ctx, ig_node_t node, const ig_path_cmd_t *cmds, uint32_t count,
                         ig_rgba_t fill, ig_rgba_t stroke, float stroke_w) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    if (count > 0u && !cmds) count = 0u;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    if (count > c->path_cap) {
        ig_path_cmd_t *np = (ig_path_cmd_t *)ig_mem_realloc(&ctx->alloc, c->path_cmds,
                                                               (size_t)count * sizeof(ig_path_cmd_t));
        if (!np) return;
        c->path_cmds = np;
        c->path_cap  = count;
    }
    if (count > 0u) memcpy(c->path_cmds, cmds, (size_t)count * sizeof(ig_path_cmd_t));
    c->path_count      = count;
    c->vec_fill        = fill;
    c->vec_stroke      = stroke;
    c->vec_stroke_w    = stroke_w;
    c->vec_fill_tok    = (uint8_t)IG_TOK_NONE;
    c->vec_stroke_tok  = (uint8_t)IG_TOK_NONE;
    c->vec_path_gen++;
    c->vec_cache_valid = false;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

void ig_node_set_vector_viewbox(ig_ctx_t *ctx, ig_node_t node, float vb_w, float vb_h) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_ensure(ctx, idx);
    if (!c) return;
    float nw = vb_w > 0.0f ? vb_w : 0.0f;
    float nh = vb_h > 0.0f ? vb_h : 0.0f;
    if (fabsf(c->vec_viewbox_w - nw) > 1e-4f || fabsf(c->vec_viewbox_h - nh) > 1e-4f) {
        c->vec_cache_valid = false;
    }
    c->vec_viewbox_w = nw;
    c->vec_viewbox_h = nh;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

/* ==================== CSS Grid Track String Parser ==================== */

static const char *ig_skip_ws(const char *p) {
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

static bool ig_parse_float_unit(const char **pp, ig_track_kind_t *out_kind, float *out_val) {
    const char *p = ig_skip_ws(*pp);
    if (strncmp(p, "auto", 4) == 0 && !isalnum((unsigned char)p[4])) {
        *out_kind = IG_TRACK_AUTO;
        *out_val  = 0.0f;
        *pp = p + 4;
        return true;
    }
    bool neg = false;
    if (*p == '-') { neg = true; p++; }
    else if (*p == '+') { p++; }
    if (!isdigit((unsigned char)*p) && *p != '.') return false;

    float v = 0.0f;
    while (isdigit((unsigned char)*p)) { v = v * 10.0f + (float)(*p - '0'); p++; }
    if (*p == '.') {
        p++;
        float frac = 0.1f;
        while (isdigit((unsigned char)*p)) { v += (float)(*p - '0') * frac; frac *= 0.1f; p++; }
    }
    if (neg) v = -v;

    if (strncmp(p, "rem", 3) == 0) {
        *out_kind = IG_TRACK_REM; p += 3;
    } else if (strncmp(p, "px", 2) == 0) {
        *out_kind = IG_TRACK_PX; p += 2;
    } else if (strncmp(p, "fr", 2) == 0) {
        *out_kind = IG_TRACK_FR; p += 2;
    } else if (*p == '%') {
        *out_kind = IG_TRACK_PCT; p += 1;
    } else {
        *out_kind = IG_TRACK_PX;
    }
    *out_val = v;
    *pp = p;
    return true;
}

static bool ig_parse_single_track(const char **pp, ig_grid_track_t *out) {
    const char *p = ig_skip_ws(*pp);
    memset(out, 0, sizeof(*out));
    if (strncmp(p, "minmax(", 7) == 0) {
        p += 7;
        ig_track_kind_t k1, k2;
        float v1, v2;
        if (!ig_parse_float_unit(&p, &k1, &v1)) return false;
        p = ig_skip_ws(p);
        if (*p == ',') p++;
        if (!ig_parse_float_unit(&p, &k2, &v2)) return false;
        p = ig_skip_ws(p);
        if (*p == ')') p++;
        out->kind     = IG_TRACK_MINMAX;
        out->min_kind = k1;
        out->min_val  = v1;
        out->max_kind = k2;
        out->max_val  = v2;
        *pp = p;
        return true;
    }
    ig_track_kind_t k;
    float v;
    if (!ig_parse_float_unit(&p, &k, &v)) return false;
    out->kind = k;
    out->val  = v;
    *pp = p;
    return true;
}

bool ig_grid_parse_tracks(const char *spec, ig_grid_track_t *out_tracks, uint8_t *out_count,
                           bool *out_auto_fit, ig_grid_track_t *out_auto_fit_track) {
    if (out_count) *out_count = 0u;
    if (out_auto_fit) *out_auto_fit = false;
    if (!spec || !*spec) return false;

    const char *p = spec;
    uint8_t cnt = 0u;
    while (*(p = ig_skip_ws(p))) {
        if (strncmp(p, "repeat(", 7) == 0) {
            p = ig_skip_ws(p + 7);
            if (strncmp(p, "auto-fit", 8) == 0 || strncmp(p, "auto-fill", 9) == 0) {
                p += (p[5] == 'f' && p[6] == 'i' && p[7] == 't') ? 8 : 9;
                p = ig_skip_ws(p);
                if (*p == ',') p++;
                ig_grid_track_t tr;
                if (!ig_parse_single_track(&p, &tr)) return false;
                p = ig_skip_ws(p);
                if (*p == ')') p++;
                if (out_auto_fit) *out_auto_fit = true;
                if (out_auto_fit_track) *out_auto_fit_track = tr;
                return true;
            } else {
                int reps = 0;
                while (isdigit((unsigned char)*p)) { reps = reps * 10 + (*p - '0'); p++; }
                p = ig_skip_ws(p);
                if (*p == ',') p++;
                ig_grid_track_t tr;
                if (!ig_parse_single_track(&p, &tr)) return false;
                p = ig_skip_ws(p);
                if (*p == ')') p++;
                for (int r = 0; r < reps && cnt < IG_GRID_MAX_TRACKS; r++) {
                    if (out_tracks) out_tracks[cnt] = tr;
                    cnt++;
                }
            }
        } else {
            ig_grid_track_t tr;
            if (!ig_parse_single_track(&p, &tr)) break;
            if (cnt < IG_GRID_MAX_TRACKS) {
                if (out_tracks) out_tracks[cnt] = tr;
                cnt++;
            }
        }
    }
    if (out_count) *out_count = cnt;
    return cnt > 0u;
}

/* ==================== Native Workbench A/B Review Registry (Pure ISO C11) ==================== */

struct ig_ab_registry {
    bool              enabled;
    bool              in_reload;
    uint32_t          count;
    int32_t           active_idx;
    int32_t           version;
    ig_sig_t          version_sig;
    ig_ab_item_info_t items[IG_AB_MAX_ITEMS];
    bool              seen[IG_AB_MAX_ITEMS];
};

static void ig_ab_copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0u) return;
    if (!src || !src[0]) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int32_t ig_ab_find_idx(const ig_ab_registry_t *ab, const char *id) {
    if (!ab || !id || !id[0]) return -1;
    for (uint32_t i = 0u; i < ab->count; i++) {
        if (strcmp(ab->items[i].id, id) == 0) return (int32_t)i;
    }
    return -1;
}

static void ig_ab_bump_version(ig_ctx_t *ctx, ig_ab_registry_t *ab) {
    if (!ctx || !ab) return;
    ab->version++;
    if (!ig_sig_is_null(ab->version_sig)) {
        ig_sig_set_i32(ctx, ab->version_sig, ab->version);
    }
}

void ig_ab_enable(ig_ctx_t *ctx, bool enabled) {
    if (!ctx) return;
    if (!enabled) {
        if (ctx->ab) ctx->ab->enabled = false;
        return;
    }
    if (!ctx->ab) {
        ig_ab_registry_t *ab = (ig_ab_registry_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_ab_registry_t));
        if (!ab) return;
        ig_scope_push(ctx, ctx->root_scope);
        ab->version_sig = ig_sig_i32(ctx, 0);
        ig_scope_pop(ctx);
        ctx->ab = ab;
    }
    ctx->ab->enabled = true;
}

bool ig_ab_is_enabled(const ig_ctx_t *ctx) {
    return ctx != NULL && ctx->ab != NULL && ctx->ab->enabled;
}

ig_sig_i32_t ig_ab_register(ig_ctx_t *ctx, const ig_ab_spec_t *spec) {
    ig_sig_i32_t null_s = { IG_SIG_NULL };
    if (!ctx || !ctx->ab || !ctx->ab->enabled || !spec || !spec->id || !spec->id[0] ||
        !spec->options || spec->option_count == 0u) {
        return null_s;
    }

    ig_ab_registry_t *ab = ctx->ab;
    uint32_t opt_n = spec->option_count;
    if (opt_n > IG_AB_MAX_OPTIONS) opt_n = IG_AB_MAX_OPTIONS;

    int32_t idx = ig_ab_find_idx(ab, spec->id);
    bool is_new = false;
    if (idx < 0) {
        if (ab->count >= IG_AB_MAX_ITEMS) return null_s;
        idx = (int32_t)(ab->count++);
        memset(&ab->items[idx], 0, sizeof(ab->items[idx]));
        is_new = true;
    }

    ig_ab_item_info_t *it = &ab->items[idx];
    ig_ab_copy_str(it->id, sizeof(it->id), spec->id);
    ig_ab_copy_str(it->title, sizeof(it->title),
                   (spec->title && spec->title[0]) ? spec->title : spec->id);
    ig_ab_copy_str(it->description, sizeof(it->description), spec->description);
    ig_ab_copy_str(it->route, sizeof(it->route), spec->route);
    ig_ab_copy_str(it->scroll_to, sizeof(it->scroll_to), spec->scroll_to);
    it->option_count = opt_n;
    for (uint32_t i = 0u; i < IG_AB_MAX_OPTIONS; i++) {
        if (i < opt_n) {
            ig_ab_copy_str(it->options[i], sizeof(it->options[i]),
                           spec->options[i] ? spec->options[i] : "");
            ig_ab_copy_str(it->option_notes[i], sizeof(it->option_notes[i]),
                           (spec->option_notes && spec->option_notes[i]) ? spec->option_notes[i] : "");
        } else {
            it->options[i][0]      = '\0';
            it->option_notes[i][0] = '\0';
        }
    }

    if (is_new) {
        int32_t def = spec->default_idx;
        if (def < 0 || (uint32_t)def >= opt_n) def = 0;
        it->selected_idx = def;
        it->picked_idx   = -1;
        it->marked_node  = IG_NODE_NULL;
        ig_scope_push(ctx, ctx->root_scope);
        it->sig = ig_sig_i32(ctx, it->selected_idx);
        ig_scope_pop(ctx);
    } else {
        if (it->selected_idx < 0 || (uint32_t)it->selected_idx >= opt_n) {
            it->selected_idx = 0;
        }
        if (it->picked_idx >= (int32_t)opt_n) {
            it->picked_idx = -1;
        }
        if (ig_sig_is_null(it->sig) || !ig_sig_is_alive(ctx, it->sig)) {
            ig_scope_push(ctx, ctx->root_scope);
            it->sig = ig_sig_i32(ctx, it->selected_idx);
            ig_scope_pop(ctx);
        } else {
            ig_sig_set_i32(ctx, it->sig, it->selected_idx);
        }
    }

    ab->seen[idx] = true;
    if (!ab->in_reload) {
        ig_ab_bump_version(ctx, ab);
    }

    ig_sig_i32_t out = { it->sig };
    return out;
}

ig_sig_i32_t ig_ab_signal(ig_ctx_t *ctx, const char *id) {
    ig_sig_i32_t null_s = { IG_SIG_NULL };
    if (!ctx || !ctx->ab || !ctx->ab->enabled || !id || !id[0]) return null_s;
    int32_t idx = ig_ab_find_idx(ctx->ab, id);
    if (idx < 0) return null_s;
    ig_sig_i32_t out = { ctx->ab->items[idx].sig };
    return out;
}

int32_t ig_ab_get(ig_ctx_t *ctx, const char *id, int32_t fallback_idx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || !id || !id[0]) return fallback_idx;
    int32_t idx = ig_ab_find_idx(ctx->ab, id);
    if (idx < 0) return fallback_idx;
    ig_sig_t s = ctx->ab->items[idx].sig;
    if (ig_sig_is_null(s)) return fallback_idx;
    return ig_sig_get_i32(ctx, s);
}

void ig_ab_mark_node(ig_ctx_t *ctx, const char *id, ig_node_t node) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || !id || !id[0]) return;
    int32_t idx = ig_ab_find_idx(ctx->ab, id);
    if (idx < 0) return;
    ctx->ab->items[idx].marked_node = node;
}

uint32_t ig_ab_count(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return 0u;
    return ctx->ab->count;
}

int32_t ig_ab_active_idx(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || ctx->ab->count == 0u) return 0;
    int32_t a = ctx->ab->active_idx;
    if (a < 0) a = 0;
    if ((uint32_t)a >= ctx->ab->count) a = (int32_t)(ctx->ab->count - 1u);
    return a;
}

void ig_ab_set_active_idx(ig_ctx_t *ctx, int32_t idx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || ctx->ab->count == 0u) return;
    if (idx < 0) idx = 0;
    if ((uint32_t)idx >= ctx->ab->count) idx = (int32_t)(ctx->ab->count - 1u);
    if (ctx->ab->active_idx != idx) {
        ctx->ab->active_idx = idx;
        ig_ab_bump_version(ctx, ctx->ab);
    }
}

bool ig_ab_item_info(const ig_ctx_t *ctx, uint32_t idx, ig_ab_item_info_t *out) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || idx >= ctx->ab->count || !out) return false;
    *out = ctx->ab->items[idx];
    return true;
}

bool ig_ab_set_option(ig_ctx_t *ctx, uint32_t idx, int32_t option_idx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || idx >= ctx->ab->count) return false;
    ig_ab_item_info_t *it = &ctx->ab->items[idx];
    if (option_idx < 0 || (uint32_t)option_idx >= it->option_count) return false;
    it->selected_idx = option_idx;
    if (!ig_sig_is_null(it->sig)) {
        ig_sig_set_i32(ctx, it->sig, option_idx);
    }
    ig_ab_bump_version(ctx, ctx->ab);
    return true;
}

bool ig_ab_pick_option(ig_ctx_t *ctx, uint32_t idx, int32_t option_idx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || idx >= ctx->ab->count) return false;
    ig_ab_item_info_t *it = &ctx->ab->items[idx];
    if (option_idx < -1 || (option_idx >= 0 && (uint32_t)option_idx >= it->option_count)) return false;
    it->picked_idx = option_idx;
    if (option_idx >= 0) {
        it->selected_idx = option_idx;
        if (!ig_sig_is_null(it->sig)) {
            ig_sig_set_i32(ctx, it->sig, option_idx);
        }
    }
    ig_ab_bump_version(ctx, ctx->ab);
    return true;
}

void ig_ab_clear_picks(ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return;
    for (uint32_t i = 0u; i < ctx->ab->count; i++) {
        ctx->ab->items[i].picked_idx = -1;
    }
    ig_ab_bump_version(ctx, ctx->ab);
}

void ig_ab_begin_reload(ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return;
    ig_ab_registry_t *ab = ctx->ab;
    ab->in_reload = true;
    for (uint32_t i = 0u; i < ab->count; i++) {
        ab->seen[i]                 = false;
        ab->items[i].marked_node    = IG_NODE_NULL;
    }
}

void ig_ab_end_reload(ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return;
    ig_ab_registry_t *ab = ctx->ab;
    ab->in_reload = false;
    uint32_t dst = 0u;
    for (uint32_t i = 0u; i < ab->count; i++) {
        if (ab->seen[i]) {
            if (dst != i) {
                ab->items[dst] = ab->items[i];
                ab->seen[dst]  = true;
            }
            dst++;
        } else {
            if (!ig_sig_is_null(ab->items[i].sig)) {
                ig_sig_dispose(ctx, ab->items[i].sig);
            }
        }
    }
    ab->count = dst;
    if (ab->count == 0u) {
        ab->active_idx = 0;
    } else if (ab->active_idx < 0) {
        ab->active_idx = 0;
    } else if ((uint32_t)ab->active_idx >= ab->count) {
        ab->active_idx = (int32_t)(ab->count - 1u);
    }
    ig_ab_bump_version(ctx, ab);
}

ig_sig_t ig_ab_version_signal(ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return IG_SIG_NULL;
    return ctx->ab->version_sig;
}

uint64_t ig_ab_node_visual_hash(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return 0u;

    const ig_style_hot_t *sh = &ctx->nodes.style_hot[idx];
    uint32_t words[24];
    uint32_t wc = 0u;
    words[wc++] = (uint32_t)ctx->nodes.kind[idx];
    words[wc++] = (uint32_t)sh->bg_kind | ((uint32_t)sh->bg_tok << 8) |
                  ((uint32_t)sh->border_tok << 16) | ((uint32_t)sh->elev << 24);
    words[wc++] = (uint32_t)(int)(sh->border_w * 10.0f + 0.5f);
    words[wc++] = (uint32_t)(int)(sh->radius_all * 10.0f + 0.5f);
    words[wc++] = (uint32_t)(int)(sh->opacity * 100.0f + 0.5f);
    words[wc++] = (uint32_t)sh->inner_rim_q | ((uint32_t)sh->flags << 8);
    if (sh->bg_kind == (uint8_t)IG_BG_SOLID && sh->bg_tok == (uint8_t)IG_TOK_NONE) {
        words[wc++] = (uint32_t)(int)(sh->bg_color.r * 255.0f + 0.5f) |
                      ((uint32_t)(int)(sh->bg_color.g * 255.0f + 0.5f) << 8) |
                      ((uint32_t)(int)(sh->bg_color.b * 255.0f + 0.5f) << 16) |
                      ((uint32_t)(int)(sh->bg_color.a * 255.0f + 0.5f) << 24);
    }

    const ig_style_ext_t *sx = ig_node_style_ext_ro(ctx, idx);
    if (sx) {
        words[wc++] = (uint32_t)(int)(sx->backdrop_blur_px * 10.0f + 0.5f) |
                      ((sx->glass_crystal ? 1u : 0u) << 16);
        words[wc++] = (uint32_t)(int)(sx->radius.tl * 10.0f + 0.5f) |
                      ((uint32_t)(int)(sx->radius.br * 10.0f + 0.5f) << 16);
    }

    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (cn) {
        words[wc++] = (uint32_t)cn->type_role | ((uint32_t)cn->fg_tok << 8) |
                      ((cn->monospace ? 1u : 0u) << 16) | ((uint32_t)cn->text_align << 18);
        if (cn->has_fg_color && cn->fg_tok == IG_TOK_NONE) {
            words[wc++] = (uint32_t)(int)(cn->fg_color.r * 255.0f + 0.5f) |
                          ((uint32_t)(int)(cn->fg_color.g * 255.0f + 0.5f) << 8) |
                          ((uint32_t)(int)(cn->fg_color.b * 255.0f + 0.5f) << 16) |
                          ((uint32_t)(int)(cn->fg_color.a * 255.0f + 0.5f) << 24);
        }
        if (ctx->nodes.kind[idx] == (uint8_t)IG_NODE_ICON) {
            words[wc++] = (uint32_t)cn->icon | ((uint32_t)(int)(cn->icon_size_rem * 100.0f + 0.5f) << 16);
        }
    }

    const ig_node_a11y_t *a11y = ig_node_a11y_ro(ctx, idx);
    if (a11y) {
        words[wc++] = (uint32_t)a11y->role | ((uint32_t)a11y->heading_level << 16);
    }

    return ig_hash_bytes(words, (size_t)wc * sizeof(uint32_t));
}

bool ig_ab_preview_set_now(ig_ctx_t *ctx, ig_sig_t sig, int32_t value) {
    if (!ctx || ig_sig_is_null(sig) || ctx->flushing) return false;
    uint32_t saved_batch = ctx->batch_depth;
    ctx->batch_depth = 0u;
    ig_reactive_flush(ctx);
    bool changed = ig_sig_set_i32(ctx, sig, value);
    ig_reactive_flush(ctx);
    ctx->batch_depth = saved_batch;
    return changed;
}

/* ==================== Zero-Cost Backend->Router Dispatchers ==================== */

bool ig_ctx_has_router(const ig_ctx_t *ctx) {
    return ctx && ctx->router_ptr != NULL;
}

void ig_ctx_router_dispatch_external(ig_ctx_t *ctx, const char *raw) {
    if (ctx && ctx->router_handle_external) {
        ctx->router_handle_external(ctx, raw);
    }
}

void ig_ctx_router_dispatch_chunk_ready(ig_ctx_t *ctx, const char *chunk, ig_mount_fn fn) {
    if (ctx && ctx->router_on_chunk_ready) {
        ctx->router_on_chunk_ready(ctx, chunk, fn);
    }
}

void ig_ctx_router_dispatch_chunk_error(ig_ctx_t *ctx, const char *chunk, const char *err) {
    if (ctx && ctx->router_on_chunk_error) {
        ctx->router_on_chunk_error(ctx, chunk, err);
    }
}

const char *ig_ctx_router_chunk_at(const ig_ctx_t *ctx, uint32_t idx) {
    if (ctx && ctx->router_chunk_at) {
        return ctx->router_chunk_at(ctx, idx);
    }
    return NULL;
}

/* ==================== Zero-Cost Backend->Find Queries ==================== */

uint32_t g_ig_find_hooks_registered = 0u;

bool ig_ctx_has_find_win(const ig_ctx_t *ctx, ig_win_t win) {
    if (!g_ig_find_hooks_registered || !ctx || !ctx->find_has_win) return false;
    return ctx->find_has_win(ctx, win);
}

bool ig_ctx_find_is_open(const ig_ctx_t *ctx, ig_win_t win) {
    if (!g_ig_find_hooks_registered || !ctx || !ctx->find_is_open_win) return false;
    return ctx->find_is_open_win(ctx, win);
}

/* ==================== Zero-Cost Backend->Image Query ==================== */

uint32_t g_ig_image_hooks_registered = 0u;

bool ig_ctx_has_images(const ig_ctx_t *ctx) {
    return g_ig_image_hooks_registered != 0u && ctx != NULL && ctx->image_reg != NULL;
}

/* ==================== Context-Wide Chaos Config ==================== */

void ig_ctx_set_chaos(ig_ctx_t *ctx, const ig_chaos_cfg_t *cfg) {
    if (!ctx) return;
    if (cfg) ctx->chaos_cfg = *cfg;
    else memset(&ctx->chaos_cfg, 0, sizeof(ctx->chaos_cfg));
}

const ig_chaos_cfg_t *ig_ctx_get_chaos(const ig_ctx_t *ctx) {
    return ctx ? &ctx->chaos_cfg : NULL;
}
