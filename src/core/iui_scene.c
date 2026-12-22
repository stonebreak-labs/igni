#include "iui_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Growable SoA Helpers ==================== */

#define IUI_GROW_ARRAY(alloc, ptr, old_cap, new_cap, type) \
    do { \
        type *_np = (type *)iui_mem_realloc((alloc), (ptr), (size_t)(new_cap) * sizeof(type)); \
        if (!_np) return false; \
        if ((new_cap) > (old_cap)) { \
            memset(_np + (old_cap), 0, (size_t)((new_cap) - (old_cap)) * sizeof(type)); \
        } \
        (ptr) = _np; \
    } while (0)

static size_t iui_align64(size_t v) {
    return (v + 63u) & ~(size_t)63u;
}

static bool iui_nodes_grow_to(iui_ctx_t *ctx, uint32_t ncap) {
    iui_nodes_soa_t *n = &ctx->nodes;
    if (ncap <= n->cap) return true;
    if (ncap > IUI_HANDLE_MAX_SLOTS) return false;

    const iui_alloc_t *a = &ctx->alloc;
    uint32_t ocap  = n->cap;
    uint32_t copy_n = n->count;

    /* Compute 64-byte aligned offsets for ALL hot SoA arrays inside ONE single slab! */
    size_t off = 0u;
    size_t o_alive      = off; off = iui_align64(off + (size_t)ncap * sizeof(uint8_t));
    size_t o_dirty      = off; off = iui_align64(off + (size_t)ncap * sizeof(uint8_t));
    size_t o_kind       = off; off = iui_align64(off + (size_t)ncap * sizeof(uint8_t));
    size_t o_draggable  = off; off = iui_align64(off + (size_t)ncap * sizeof(uint8_t));
    size_t o_gen        = off; off = iui_align64(off + (size_t)ncap * sizeof(uint16_t));
    size_t o_win        = off; off = iui_align64(off + (size_t)ncap * sizeof(uint16_t));
    size_t o_parent     = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_fchild     = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_lchild     = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_psib       = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_nsib       = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_ccount     = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_scope      = off; off = iui_align64(off + (size_t)ncap * sizeof(iui_scope_t));
    size_t o_sprev      = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_snext      = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_owned      = off; off = iui_align64(off + (size_t)ncap * sizeof(iui_scope_t));
    size_t o_ev         = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_cidx       = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_aidx       = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_sxidx      = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_lxidx      = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_midx       = off; off = iui_align64(off + (size_t)ncap * sizeof(uint32_t));
    size_t o_lhot       = off; off = iui_align64(off + (size_t)ncap * sizeof(iui_layout_hot_t));
    size_t o_lout       = off; off = iui_align64(off + (size_t)ncap * sizeof(iui_layout_out_t));
    size_t o_shot       = off; off = iui_align64(off + (size_t)ncap * sizeof(iui_style_hot_t));

    uint8_t *slab = (uint8_t *)iui_mem_realloc(a, NULL, off);
    if (!slab) return false;

    uint8_t          *n_alive      = (uint8_t *)(slab + o_alive);
    uint8_t          *n_dirty      = (uint8_t *)(slab + o_dirty);
    uint8_t          *n_kind       = (uint8_t *)(slab + o_kind);
    uint8_t          *n_draggable  = (uint8_t *)(slab + o_draggable);
    uint16_t         *n_gen        = (uint16_t *)(slab + o_gen);
    uint16_t         *n_win        = (uint16_t *)(slab + o_win);
    uint32_t         *n_parent     = (uint32_t *)(slab + o_parent);
    uint32_t         *n_fchild     = (uint32_t *)(slab + o_fchild);
    uint32_t         *n_lchild     = (uint32_t *)(slab + o_lchild);
    uint32_t         *n_psib       = (uint32_t *)(slab + o_psib);
    uint32_t         *n_nsib       = (uint32_t *)(slab + o_nsib);
    uint32_t         *n_ccount     = (uint32_t *)(slab + o_ccount);
    iui_scope_t      *n_scope      = (iui_scope_t *)(slab + o_scope);
    uint32_t         *n_sprev      = (uint32_t *)(slab + o_sprev);
    uint32_t         *n_snext      = (uint32_t *)(slab + o_snext);
    iui_scope_t      *n_owned      = (iui_scope_t *)(slab + o_owned);
    uint32_t         *n_ev         = (uint32_t *)(slab + o_ev);
    uint32_t         *n_cidx       = (uint32_t *)(slab + o_cidx);
    uint32_t         *n_aidx       = (uint32_t *)(slab + o_aidx);
    uint32_t         *n_sxidx      = (uint32_t *)(slab + o_sxidx);
    uint32_t         *n_lxidx      = (uint32_t *)(slab + o_lxidx);
    uint32_t         *n_midx       = (uint32_t *)(slab + o_midx);
    iui_layout_hot_t *n_lhot       = (iui_layout_hot_t *)(slab + o_lhot);
    iui_layout_out_t *n_lout       = (iui_layout_out_t *)(slab + o_lout);
    iui_style_hot_t  *n_shot       = (iui_style_hot_t *)(slab + o_shot);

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
        memcpy(n_scope,     n->scope,          (size_t)copy_n * sizeof(iui_scope_t));
        memcpy(n_sprev,     n->scope_prev,     (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_snext,     n->scope_next,     (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_owned,     n->owned_scope,    (size_t)copy_n * sizeof(iui_scope_t));
        memcpy(n_ev,        n->ev_head,        (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_cidx,      n->content_idx,    (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_aidx,      n->a11y_idx,       (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_sxidx,     n->style_ext_idx,  (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_lxidx,     n->layout_ext_idx, (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_midx,      n->meta_idx,       (size_t)copy_n * sizeof(uint32_t));
        memcpy(n_lhot,      n->layout_hot,     (size_t)copy_n * sizeof(iui_layout_hot_t));
        memcpy(n_lout,      n->layout_out,     (size_t)copy_n * sizeof(iui_layout_out_t));
        memcpy(n_shot,      n->style_hot,      (size_t)copy_n * sizeof(iui_style_hot_t));
    }
    if (ncap > copy_n) {
        memset(n_alive + copy_n, 0, (size_t)(ncap - copy_n) * sizeof(uint8_t));
        for (uint32_t i = copy_n; i < ncap; i++) n_gen[i] = 1u;
    }
    (void)ocap;

    iui_mem_free(a, n->hot_slab);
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

static bool iui_nodes_grow(iui_ctx_t *ctx, uint32_t min_cap) {
    iui_nodes_soa_t *n = &ctx->nodes;
    if (min_cap <= n->cap) return true;
    uint32_t ncap = n->cap ? n->cap : 256u;
    while (ncap < min_cap) {
        if (ncap >= IUI_HANDLE_MAX_SLOTS / 2u) { ncap = IUI_HANDLE_MAX_SLOTS; break; }
        ncap *= 2u;
    }
    return iui_nodes_grow_to(ctx, ncap);
}

bool iui_nodes_reserve(iui_ctx_t *ctx, uint32_t capacity) {
    if (!ctx) return false;
    if (capacity <= ctx->nodes.cap) return true;
    return iui_nodes_grow_to(ctx, capacity);
}

/* ==================== Cold Side-Pool Allocators (Free-List Recycled) ==================== */

static bool iui_u32_free_push(const iui_alloc_t *a, uint32_t **stack, uint32_t *count,
                              uint32_t *cap, uint32_t idx) {
    if (*count >= *cap) {
        uint32_t ncap = *cap ? (*cap * 2u) : 32u;
        uint32_t *nf = (uint32_t *)iui_mem_realloc(a, *stack, (size_t)ncap * sizeof(uint32_t));
        if (!nf) return false;
        *stack = nf;
        *cap   = ncap;
    }
    (*stack)[(*count)++] = idx;
    return true;
}

iui_node_content_t *iui_node_content_ensure(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t cidx = n->content_idx[idx];
    if (cidx != IUI_INVALID_IDX) return &n->content_pool[cidx];

    if (n->content_free_count > 0u) {
        cidx = n->content_free[--n->content_free_count];
    } else {
        if (n->content_count >= n->content_cap) {
            uint32_t ncap = n->content_cap ? (n->content_cap * 2u) : 64u;
            iui_node_content_t *np = (iui_node_content_t *)iui_mem_realloc(
                &ctx->alloc, n->content_pool, (size_t)ncap * sizeof(iui_node_content_t));
            if (!np) return NULL;
            n->content_pool = np;
            n->content_cap  = ncap;
        }
        cidx = n->content_count++;
    }

    iui_node_content_t *c = &n->content_pool[cidx];
    memset(c, 0, sizeof(*c));
    c->fg_tok     = IUI_TOK_FG_PRIMARY;
    c->image_tint = iui_rgba(1.0f, 1.0f, 1.0f, 1.0f);
    n->content_idx[idx] = cidx;
    return c;
}

void iui_node_content_release(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t cidx = n->content_idx[idx];
    if (cidx == IUI_INVALID_IDX) return;

    iui_node_content_t *c = &n->content_pool[cidx];
    iui_mem_free(&ctx->alloc, c->text);
    iui_mem_free(&ctx->alloc, c->spans);
    iui_mem_free(&ctx->alloc, c->path_cmds);
    iui_mem_free(&ctx->alloc, c->vec_cache_verts);
    iui_mem_free(&ctx->alloc, c->vec_cache_indices);
    iui_mem_free(&ctx->alloc, c->shader_params);
    memset(c, 0, sizeof(*c));
    n->content_idx[idx] = IUI_INVALID_IDX;
    (void)iui_u32_free_push(&ctx->alloc, &n->content_free, &n->content_free_count,
                            &n->content_free_cap, cidx);
}

iui_node_a11y_t *iui_node_a11y_ensure(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t aidx = n->a11y_idx[idx];
    if (aidx != IUI_INVALID_IDX) return &n->a11y_pool[aidx];

    if (n->a11y_free_count > 0u) {
        aidx = n->a11y_free[--n->a11y_free_count];
    } else {
        if (n->a11y_count >= n->a11y_cap) {
            uint32_t ncap = n->a11y_cap ? (n->a11y_cap * 2u) : 64u;
            iui_node_a11y_t *np = (iui_node_a11y_t *)iui_mem_realloc(
                &ctx->alloc, n->a11y_pool, (size_t)ncap * sizeof(iui_node_a11y_t));
            if (!np) return NULL;
            n->a11y_pool = np;
            n->a11y_cap  = ncap;
        }
        aidx = n->a11y_count++;
    }

    iui_node_a11y_t *a = &n->a11y_pool[aidx];
    memset(a, 0, sizeof(*a));
    if (n->kind[idx] == IUI_NODE_TEXT)       a->role = IUI_A11Y_ROLE_TEXT;
    else if (n->kind[idx] == IUI_NODE_IMAGE) a->role = IUI_A11Y_ROLE_IMAGE;
    n->a11y_idx[idx] = aidx;
    return a;
}

void iui_node_a11y_release(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t aidx = n->a11y_idx[idx];
    if (aidx == IUI_INVALID_IDX) return;

    iui_a11y_free_node_strings(ctx, idx);
    memset(&n->a11y_pool[aidx], 0, sizeof(iui_node_a11y_t));
    n->a11y_idx[idx] = IUI_INVALID_IDX;
    (void)iui_u32_free_push(&ctx->alloc, &n->a11y_free, &n->a11y_free_count,
                            &n->a11y_free_cap, aidx);
}

iui_style_ext_t *iui_node_style_ext_ensure(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t sidx = n->style_ext_idx[idx];
    if (sidx != IUI_INVALID_IDX) return &n->style_ext_pool[sidx];

    if (n->style_ext_free_count > 0u) {
        sidx = n->style_ext_free[--n->style_ext_free_count];
    } else {
        if (n->style_ext_count >= n->style_ext_cap) {
            uint32_t ncap = n->style_ext_cap ? (n->style_ext_cap * 2u) : 32u;
            iui_style_ext_t *np = (iui_style_ext_t *)iui_mem_realloc(
                &ctx->alloc, n->style_ext_pool, (size_t)ncap * sizeof(iui_style_ext_t));
            if (!np) return NULL;
            n->style_ext_pool = np;
            n->style_ext_cap  = ncap;
        }
        sidx = n->style_ext_count++;
    }

    iui_style_ext_t *ext = &n->style_ext_pool[sidx];
    memset(ext, 0, sizeof(*ext));
    ext->transform = iui_affine_identity();
    n->style_ext_idx[idx] = sidx;
    return ext;
}

void iui_node_style_ext_release(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t sidx = n->style_ext_idx[idx];
    if (sidx == IUI_INVALID_IDX) return;
    n->style_ext_idx[idx] = IUI_INVALID_IDX;
    (void)iui_u32_free_push(&ctx->alloc, &n->style_ext_free, &n->style_ext_free_count,
                            &n->style_ext_free_cap, sidx);
}

iui_layout_ext_t *iui_node_layout_ext_ensure(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t lidx = n->layout_ext_idx[idx];
    if (lidx != IUI_INVALID_IDX) return &n->layout_ext_pool[lidx];

    if (n->layout_ext_free_count > 0u) {
        lidx = n->layout_ext_free[--n->layout_ext_free_count];
    } else {
        if (n->layout_ext_count >= n->layout_ext_cap) {
            uint32_t ncap = n->layout_ext_cap ? (n->layout_ext_cap * 2u) : 64u;
            iui_layout_ext_t *np = (iui_layout_ext_t *)iui_mem_realloc(
                &ctx->alloc, n->layout_ext_pool, (size_t)ncap * sizeof(iui_layout_ext_t));
            if (!np) return NULL;
            n->layout_ext_pool = np;
            n->layout_ext_cap  = ncap;
        }
        lidx = n->layout_ext_count++;
    }

    iui_layout_ext_t *lx = &n->layout_ext_pool[lidx];
    memset(lx, 0, sizeof(*lx));
    lx->grid_pool_idx = IUI_INVALID_IDX;
    n->layout_ext_idx[idx] = lidx;
    return lx;
}

void iui_node_layout_ext_release(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t lidx = n->layout_ext_idx[idx];
    if (lidx == IUI_INVALID_IDX) return;
    if (n->layout_ext_pool[lidx].grid_pool_idx != IUI_INVALID_IDX) {
        iui_node_grid_release(ctx, idx);
    }
    n->layout_ext_idx[idx] = IUI_INVALID_IDX;
    (void)iui_u32_free_push(&ctx->alloc, &n->layout_ext_free, &n->layout_ext_free_count,
                            &n->layout_ext_free_cap, lidx);
}

iui_grid_data_t *iui_node_grid_ensure(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    iui_layout_ext_t *lx = iui_node_layout_ext_ensure(ctx, idx);
    if (!lx) return NULL;
    uint32_t gidx = lx->grid_pool_idx;
    if (gidx != IUI_INVALID_IDX) return &n->grid_pool[gidx];

    if (n->grid_free_count > 0u) {
        gidx = n->grid_free[--n->grid_free_count];
    } else {
        if (n->grid_count >= n->grid_cap) {
            uint32_t ncap = n->grid_cap ? (n->grid_cap * 2u) : 16u;
            iui_grid_data_t *np = (iui_grid_data_t *)iui_mem_realloc(
                &ctx->alloc, n->grid_pool, (size_t)ncap * sizeof(iui_grid_data_t));
            if (!np) return NULL;
            n->grid_pool = np;
            n->grid_cap  = ncap;
        }
        gidx = n->grid_count++;
    }

    memset(&n->grid_pool[gidx], 0, sizeof(iui_grid_data_t));
    lx->grid_pool_idx = gidx;
    return &n->grid_pool[gidx];
}

void iui_node_grid_release(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    iui_layout_ext_t *lx = iui_node_layout_ext_mut_if(ctx, idx);
    if (!lx || lx->grid_pool_idx == IUI_INVALID_IDX) return;
    uint32_t gidx = lx->grid_pool_idx;
    lx->grid_pool_idx = IUI_INVALID_IDX;
    (void)iui_u32_free_push(&ctx->alloc, &n->grid_free, &n->grid_free_count,
                            &n->grid_free_cap, gidx);
}

iui_node_meta_t *iui_node_meta_ensure(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t midx = n->meta_idx[idx];
    if (midx != IUI_INVALID_IDX) return &n->meta_pool[midx];

    if (n->meta_free_count > 0u) {
        midx = n->meta_free[--n->meta_free_count];
    } else {
        if (n->meta_count >= n->meta_cap) {
            uint32_t ncap = n->meta_cap ? (n->meta_cap * 2u) : 32u;
            iui_node_meta_t *np = (iui_node_meta_t *)iui_mem_realloc(
                &ctx->alloc, n->meta_pool, (size_t)ncap * sizeof(iui_node_meta_t));
            if (!np) return NULL;
            n->meta_pool = np;
            n->meta_cap  = ncap;
        }
        midx = n->meta_count++;
    }

    memset(&n->meta_pool[midx], 0, sizeof(iui_node_meta_t));
    n->meta_idx[idx] = midx;
    return &n->meta_pool[midx];
}

void iui_node_meta_release(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t midx = n->meta_idx[idx];
    if (midx == IUI_INVALID_IDX) return;
    n->meta_idx[idx] = IUI_INVALID_IDX;
    (void)iui_u32_free_push(&ctx->alloc, &n->meta_free, &n->meta_free_count,
                            &n->meta_free_cap, midx);
}

static bool iui_wins_grow(iui_ctx_t *ctx, uint32_t min_cap) {
    iui_wins_soa_t *w = &ctx->wins;
    if (min_cap <= w->cap) return true;
    uint32_t ncap = w->cap ? w->cap * 2u : 4u;
    while (ncap < min_cap) ncap *= 2u;
    const iui_alloc_t *a = &ctx->alloc;
    uint32_t ocap = w->cap;
    IUI_GROW_ARRAY(a, w->alive,       ocap, ncap, uint8_t);
    IUI_GROW_ARRAY(a, w->generation,  ocap, ncap, uint16_t);
    IUI_GROW_ARRAY(a, w->root,        ocap, ncap, iui_node_t);
    IUI_GROW_ARRAY(a, w->parent_win,  ocap, ncap, iui_win_t);
    IUI_GROW_ARRAY(a, w->is_popup,    ocap, ncap, uint8_t);
    IUI_GROW_ARRAY(a, w->anchor_rect, ocap, ncap, iui_rect_t);
    IUI_GROW_ARRAY(a, w->w,           ocap, ncap, float);
    IUI_GROW_ARRAY(a, w->h,           ocap, ncap, float);
    IUI_GROW_ARRAY(a, w->dpi_scale,     ocap, ncap, float);
    IUI_GROW_ARRAY(a, w->title,         ocap, ncap, char *);
    IUI_GROW_ARRAY(a, w->svc_scope,     ocap, ncap, iui_scope_t);
    IUI_GROW_ARRAY(a, w->svc_toasts,    ocap, ncap, void *);
    IUI_GROW_ARRAY(a, w->svc_tooltips,  ocap, ncap, void *);
    IUI_GROW_ARRAY(a, w->svc_palette,   ocap, ncap, void *);
    IUI_GROW_ARRAY(a, w->svc_menu,      ocap, ncap, void *);
    IUI_GROW_ARRAY(a, w->svc_hints,     ocap, ncap, void *);
    IUI_GROW_ARRAY(a, w->svc_inspector, ocap, ncap, void *);
    IUI_GROW_ARRAY(a, w->size_sig,      ocap, ncap, iui_sig_t);
    IUI_GROW_ARRAY(a, w->bp_sig,        ocap, ncap, iui_sig_t);
    for (uint32_t i = ocap; i < ncap; i++) w->generation[i] = 1u;
    w->cap = ncap;
    return true;
}

static bool iui_scratch_ensure(iui_ctx_t *ctx, uint32_t need) {
    if (need <= ctx->scratch_u32_cap) return true;
    uint32_t ncap = ctx->scratch_u32_cap ? ctx->scratch_u32_cap : 64u;
    while (ncap < need) ncap *= 2u;
    uint32_t *np = (uint32_t *)iui_mem_realloc(&ctx->alloc, ctx->scratch_u32,
                                               (size_t)ncap * sizeof(uint32_t));
    if (!np) return false;
    ctx->scratch_u32     = np;
    ctx->scratch_u32_cap = ncap;
    return true;
}

/* ==================== Defaults ==================== */

static const iui_layout_hot_t k_layout_hot_default = {
    .flex_shrink   = 1.0f,
    .display       = (uint8_t)IUI_DISPLAY_FLEX,
    .dir           = (uint8_t)IUI_DIR_COL,
    .justify       = (uint8_t)IUI_START,
    .align_items   = (uint8_t)IUI_STRETCH,
    .align_self    = (uint8_t)IUI_ALIGN_AUTO,
    .align_content = (uint8_t)IUI_START,
    .flags         = IUI_LH_FLIP_CLAMP,
};

static const iui_style_hot_t k_style_hot_default = {
    .opacity        = 1.0f,
    .pointer_events = (uint8_t)IUI_PE_AUTO,
    .flags          = IUI_SH_FOCUS_RING,
};

iui_layout_in_t iui_layout_in_default(void) {
    iui_layout_in_t l;
    memset(&l, 0, sizeof(l));
    l.display       = IUI_DISPLAY_FLEX;
    l.dir           = IUI_DIR_COL;
    l.justify       = IUI_START;
    l.align_items   = IUI_STRETCH;
    l.align_self    = IUI_ALIGN_AUTO;
    l.align_content = IUI_START;
    l.flex_shrink   = 1.0f;
    l.flip_clamp    = true;
    return l;
}

iui_style_t iui_style_default(void) {
    iui_style_t s;
    memset(&s, 0, sizeof(s));
    s.opacity            = 1.0f;
    s.transform          = iui_affine_identity();
    s.pointer_events     = IUI_PE_AUTO;
    s.focus_ring_enabled = true;
    return s;
}

/* ==================== Context Lifecycle ==================== */

iui_ctx_t *iui_ctx_create_with_alloc(iui_alloc_t alloc) {
    if (!alloc.realloc_fn) alloc = iui_alloc_default();
    iui_ctx_t *ctx = (iui_ctx_t *)iui_mem_calloc(&alloc, 1u, sizeof(iui_ctx_t));
    if (!ctx) return NULL;
    ctx->alloc            = alloc;
    ctx->next_listener_id = 1u;

    if (!iui_nodes_grow(ctx, 256u) || !iui_wins_grow(ctx, 4u)) {
        iui_ctx_destroy(ctx);
        return NULL;
    }

    iui_signal_init_ctx(ctx);
    iui_async_init_ctx(ctx);
    iui_anim_init_ctx(ctx);
    iui_theme_init_ctx(ctx);
    iui_doc_init_ctx(ctx);
    iui_shader_init_ctx(ctx);
    iui_str_buf_init(&ctx->clipboard_buf, alloc);
    return ctx;
}

iui_ctx_t *iui_ctx_create(void) {
    return iui_ctx_create_with_alloc(iui_alloc_default());
}

void iui_ctx_destroy(iui_ctx_t *ctx) {
    if (!ctx) return;
    iui_alloc_t a = ctx->alloc;

    /* Dispose root scope first (runs cleanups, cancels timers, disposes effects/signals) */
    if (!iui_scope_is_null(ctx->root_scope)) {
        iui_scope_dispose(ctx, ctx->root_scope);
    }

    /* Free any remaining per-node heap payloads in cold pools */
    for (uint32_t i = 0; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        if (ctx->nodes.content_idx[i] != IUI_INVALID_IDX) {
            iui_node_content_t *c = &ctx->nodes.content_pool[ctx->nodes.content_idx[i]];
            iui_mem_free(&a, c->text);
            iui_mem_free(&a, c->spans);
            iui_mem_free(&a, c->path_cmds);
            iui_mem_free(&a, c->vec_cache_verts);
            iui_mem_free(&a, c->vec_cache_indices);
            iui_mem_free(&a, c->shader_params);
        }
        if (ctx->nodes.a11y_idx[i] != IUI_INVALID_IDX) {
            iui_a11y_free_node_strings(ctx, i);
        }
    }

    for (uint32_t i = 0; i < ctx->wins.count; i++) {
        iui_mem_free(&a, ctx->wins.title[i]);
    }

    iui_doc_shutdown_ctx(ctx);
    iui_shader_shutdown_ctx(ctx);
    iui_layout_shutdown_ctx(ctx);
    if (ctx->history_inited) {
        iui_history_free(ctx, &ctx->history);
        ctx->history_inited = false;
    }
    iui_str_buf_free(&ctx->clipboard_buf);
    iui_signal_shutdown_ctx(ctx);
    iui_async_shutdown_ctx(ctx);
    iui_anim_shutdown_ctx(ctx);
    iui_event_shutdown_ctx(ctx);
    iui_a11y_shutdown_ctx(ctx);
    iui_trace_shutdown_ctx(ctx);

    iui_mem_free(&a, ctx->nodes.free_stack);
    iui_mem_free(&a, ctx->nodes.hot_slab);

    iui_mem_free(&a, ctx->nodes.content_pool);
    iui_mem_free(&a, ctx->nodes.content_free);
    iui_mem_free(&a, ctx->nodes.a11y_pool);
    iui_mem_free(&a, ctx->nodes.a11y_free);
    iui_mem_free(&a, ctx->nodes.style_ext_pool);
    iui_mem_free(&a, ctx->nodes.style_ext_free);
    iui_mem_free(&a, ctx->nodes.layout_ext_pool);
    iui_mem_free(&a, ctx->nodes.layout_ext_free);
    iui_mem_free(&a, ctx->nodes.grid_pool);
    iui_mem_free(&a, ctx->nodes.grid_free);
    iui_mem_free(&a, ctx->nodes.meta_pool);
    iui_mem_free(&a, ctx->nodes.meta_free);

    iui_mem_free(&a, ctx->wins.free_stack);
    iui_mem_free(&a, ctx->wins.alive);
    iui_mem_free(&a, ctx->wins.generation);
    iui_mem_free(&a, ctx->wins.root);
    iui_mem_free(&a, ctx->wins.parent_win);
    iui_mem_free(&a, ctx->wins.is_popup);
    iui_mem_free(&a, ctx->wins.anchor_rect);
    iui_mem_free(&a, ctx->wins.w);
    iui_mem_free(&a, ctx->wins.h);
    iui_mem_free(&a, ctx->wins.dpi_scale);
    iui_mem_free(&a, ctx->wins.title);
    iui_mem_free(&a, ctx->wins.svc_scope);
    iui_mem_free(&a, ctx->wins.svc_toasts);
    iui_mem_free(&a, ctx->wins.svc_tooltips);
    iui_mem_free(&a, ctx->wins.svc_palette);
    iui_mem_free(&a, ctx->wins.svc_menu);
    iui_mem_free(&a, ctx->wins.svc_hints);
    iui_mem_free(&a, ctx->wins.svc_inspector);
    iui_mem_free(&a, ctx->wins.size_sig);
    iui_mem_free(&a, ctx->wins.bp_sig);

    iui_mem_free(&a, ctx->build_stack);
    iui_mem_free(&a, ctx->sw_cases);
    iui_mem_free(&a, ctx->scratch_u32);

    iui_mem_free(&a, ctx);
}

void iui_frame_begin(iui_ctx_t *ctx) {
    if (!ctx) return;
    iui_theme_commit_pending(ctx);
    ctx->in_frame = true;
}

void iui_frame_end(iui_ctx_t *ctx) {
    if (!ctx) return;
    ctx->in_frame = false;
    iui_theme_commit_pending(ctx);
}

void iui_ctx_set_backend(iui_ctx_t *ctx, const iui_backend_vtable_t *backend) {
    if (!ctx) return;
    if (!backend) {
        memset(&ctx->backend, 0, sizeof(ctx->backend));
        ctx->has_backend     = false;
        ctx->measure_text    = NULL;
        ctx->measure_text_w  = NULL;
        ctx->measure_advance = NULL;
        ctx->measure_text_ud = NULL;
        return;
    }
    ctx->backend     = *backend;
    ctx->has_backend = true;
    if (backend->measure_text || backend->measure_text_w || backend->measure_advance) {
        ctx->measure_text    = backend->measure_text;
        ctx->measure_text_w  = backend->measure_text_w;
        ctx->measure_advance = backend->measure_advance;
        ctx->measure_text_ud = backend->ud;
    }
    if (backend->wake) {
        ctx->wake_fn = backend->wake;
        ctx->wake_ud = backend->ud;
    }
    if (backend->load_system_theme) {
        iui_theme_set_loader(ctx, backend->load_system_theme, backend->ud);
        iui_theme_reload(ctx);
    }
}

const iui_backend_vtable_t *iui_ctx_backend(const iui_ctx_t *ctx) {
    return (ctx && ctx->has_backend) ? &ctx->backend : NULL;
}

double iui_now_ms_f64(iui_ctx_t *ctx) {
    if (!ctx) return 0.0;
    if (ctx->has_backend) {
        if (ctx->backend.now_ms_f64) return ctx->backend.now_ms_f64(ctx->backend.ud);
        if (ctx->backend.now_ms)     return (double)ctx->backend.now_ms(ctx->backend.ud);
    }
    return (double)ctx->now_ms;
}

static bool iui_url_is_safe(const char *url) {
    if (!url) return false;
    size_t len = strlen(url);
    if (len == 0u || len > 2048u) return false;

    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)url[i];
        if (c <= 0x20u || c >= 0x7Fu) return false;
        if (c == '"' || c == '\'' || c == '`' || c == '\\' || c == '<' || c == '>') return false;
    }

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

bool iui_open_url(iui_ctx_t *ctx, const char *url) {
    if (!iui_url_is_safe(url)) return false;
    if (ctx && ctx->has_backend && ctx->backend.open_url) {
        return ctx->backend.open_url(ctx->backend.ud, url);
    }
    return false;
}

void iui_win_set_route(iui_ctx_t *ctx, iui_win_t win, const char *hash, const char *title) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return;
    if (title) {
        iui_mem_free(&ctx->alloc, ctx->wins.title[idx]);
        ctx->wins.title[idx] = iui_strdup_alloc(&ctx->alloc, title);
        iui_a11y_set_label(ctx, ctx->wins.root[idx], title);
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

static void iui_history_sync_sigs(iui_ctx_t *ctx, iui_history_t *h) {
    if (!ctx || !h) return;
    bool cb = iui_history_can_back(h);
    bool cf = iui_history_can_forward(h);
    IUI_BATCH(ctx) {
        if (!iui_sig_is_null(h->can_back_sig))    iui_sig_set_bool(ctx, h->can_back_sig, cb);
        if (!iui_sig_is_null(h->can_forward_sig)) iui_sig_set_bool(ctx, h->can_forward_sig, cf);
    }
}

void iui_history_init(iui_ctx_t *ctx, iui_history_t *h) {
    if (!h) return;
    memset(h, 0, sizeof(*h));
    h->cursor = -1;
    if (ctx) {
        h->can_back_sig    = iui_sig_bool(ctx, false);
        h->can_forward_sig = iui_sig_bool(ctx, false);
    }
}

void iui_history_free(iui_ctx_t *ctx, iui_history_t *h) {
    if (!h) return;
    iui_alloc_t a = ctx ? ctx->alloc : iui_alloc_default();
    for (uint32_t i = 0u; i < h->count && i < IUI_HISTORY_MAX_ENTRIES; i++) {
        iui_mem_free(&a, h->entries[i]);
        h->entries[i] = NULL;
    }
    h->count  = 0u;
    h->cursor = -1;
}

void iui_history_push(iui_ctx_t *ctx, iui_history_t *h, const char *route) {
    if (!ctx || !h || !route || route[0] == '\0') return;
    /* Deduplicate consecutive identical routes */
    if (h->cursor >= 0 && (uint32_t)h->cursor < h->count &&
        h->entries[h->cursor] && strcmp(h->entries[h->cursor], route) == 0) {
        return;
    }
    /* Truncate forward entries if pushing after navigating back */
    if (h->cursor + 1 < (int32_t)h->count) {
        for (uint32_t i = (uint32_t)(h->cursor + 1); i < h->count; i++) {
            iui_mem_free(&ctx->alloc, h->entries[i]);
            h->entries[i] = NULL;
        }
        h->count = (uint32_t)(h->cursor + 1);
    }
    /* Evict oldest entry when capped ring reaches capacity */
    if (h->count >= IUI_HISTORY_MAX_ENTRIES) {
        iui_mem_free(&ctx->alloc, h->entries[0]);
        memmove(&h->entries[0], &h->entries[1],
                (IUI_HISTORY_MAX_ENTRIES - 1u) * sizeof(h->entries[0]));
        h->entries[IUI_HISTORY_MAX_ENTRIES - 1u] = NULL;
        h->count = IUI_HISTORY_MAX_ENTRIES - 1u;
        if (h->cursor > 0) h->cursor--;
    }
    char *copy = iui_strdup_alloc(&ctx->alloc, route);
    if (!copy) return;
    h->entries[h->count] = copy;
    h->cursor            = (int32_t)h->count;
    h->count++;
    iui_history_sync_sigs(ctx, h);
}

const char *iui_history_back(iui_ctx_t *ctx, iui_history_t *h) {
    if (!ctx || !h || h->cursor <= 0) return NULL;
    h->cursor--;
    iui_history_sync_sigs(ctx, h);
    return h->entries[h->cursor];
}

const char *iui_history_forward(iui_ctx_t *ctx, iui_history_t *h) {
    if (!ctx || !h || h->cursor < 0 || (uint32_t)(h->cursor + 1) >= h->count) return NULL;
    h->cursor++;
    iui_history_sync_sigs(ctx, h);
    return h->entries[h->cursor];
}

const char *iui_history_current(const iui_history_t *h) {
    if (!h || h->cursor < 0 || (uint32_t)h->cursor >= h->count) return NULL;
    return h->entries[h->cursor];
}

bool iui_history_can_back(const iui_history_t *h) {
    return h != NULL && h->cursor > 0;
}

bool iui_history_can_forward(const iui_history_t *h) {
    return h != NULL && h->cursor >= 0 && (uint32_t)(h->cursor + 1) < h->count;
}

uint32_t iui_history_count(const iui_history_t *h) {
    return h ? h->count : 0u;
}

iui_history_t *iui_ctx_history(iui_ctx_t *ctx) {
    if (!ctx) return NULL;
    if (!ctx->history_inited) {
        /* Own context-global history signals in root_scope so child scope disposal never drops them */
        iui_scope_push(ctx, ctx->root_scope);
        iui_history_init(ctx, &ctx->history);
        iui_scope_pop(ctx);
        ctx->history_inited = true;
    }
    return &ctx->history;
}

void iui_ctx_history_push(iui_ctx_t *ctx, const char *route) {
    iui_history_t *h = iui_ctx_history(ctx);
    if (h) iui_history_push(ctx, h, route);
}

const char *iui_ctx_history_back(iui_ctx_t *ctx) {
    iui_history_t *h = iui_ctx_history(ctx);
    return h ? iui_history_back(ctx, h) : NULL;
}

const char *iui_ctx_history_forward(iui_ctx_t *ctx) {
    iui_history_t *h = iui_ctx_history(ctx);
    return h ? iui_history_forward(ctx, h) : NULL;
}

const char *iui_ctx_history_current(const iui_ctx_t *ctx) {
    if (!ctx || !ctx->history_inited) return NULL;
    return iui_history_current(&ctx->history);
}

iui_sig_t iui_ctx_history_can_back_sig(iui_ctx_t *ctx) {
    iui_history_t *h = iui_ctx_history(ctx);
    return h ? h->can_back_sig : IUI_SIG_NULL;
}

iui_sig_t iui_ctx_history_can_forward_sig(iui_ctx_t *ctx) {
    iui_history_t *h = iui_ctx_history(ctx);
    return h ? h->can_forward_sig : IUI_SIG_NULL;
}

/* ==================== Windows ==================== */

static iui_win_t iui_win_alloc_common(iui_ctx_t *ctx, const char *title,
                                      iui_win_t parent_win, bool is_popup,
                                      iui_rect_t anchor_rect, float w, float h, float dpi) {
    if (!ctx) return IUI_WIN_NULL;
    uint32_t idx;
    if (ctx->wins.free_count > 0u) {
        idx = ctx->wins.free_stack[--ctx->wins.free_count];
    } else {
        if (!iui_wins_grow(ctx, ctx->wins.count + 1u)) return IUI_WIN_NULL;
        idx = ctx->wins.count++;
    }

    iui_node_t root = iui_node_create(ctx, IUI_NODE_BOX);
    if (iui_node_is_null(root)) return IUI_WIN_NULL;

    uint32_t ridx = 0u;
    iui_node_resolve(ctx, root, &ridx);
    ctx->nodes.window_idx[ridx] = (uint16_t)idx;
    iui_lh_set_w(&ctx->nodes.layout_hot[ridx], iui_px(w));
    iui_lh_set_h(&ctx->nodes.layout_hot[ridx], iui_px(h));
    iui_node_a11y_t *ra = iui_node_a11y_ensure(ctx, ridx);
    if (ra) ra->role = IUI_A11Y_ROLE_WINDOW;
    if (title) iui_a11y_set_label(ctx, root, title);

    ctx->wins.alive[idx]       = 1u;
    ctx->wins.root[idx]        = root;
    ctx->wins.parent_win[idx]  = parent_win;
    ctx->wins.is_popup[idx]    = is_popup ? 1u : 0u;
    ctx->wins.anchor_rect[idx] = anchor_rect;
    ctx->wins.w[idx]           = w > 0.0f ? w : 1.0f;
    ctx->wins.h[idx]           = h > 0.0f ? h : 1.0f;
    ctx->wins.dpi_scale[idx]     = dpi > 0.0f ? dpi : 1.0f;
    ctx->wins.title[idx]         = title ? iui_strdup_alloc(&ctx->alloc, title) : NULL;
    ctx->wins.svc_scope[idx]     = IUI_SCOPE_NULL;
    ctx->wins.svc_toasts[idx]    = NULL;
    ctx->wins.svc_tooltips[idx]  = NULL;
    ctx->wins.svc_palette[idx]   = NULL;
    ctx->wins.svc_menu[idx]      = NULL;
    ctx->wins.svc_hints[idx]     = NULL;
    ctx->wins.svc_inspector[idx] = NULL;
    iui_scope_push(ctx, ctx->root_scope);
    ctx->wins.size_sig[idx]      = iui_sig_i32(ctx, 1);
    ctx->wins.bp_sig[idx]        = iui_sig_i32(ctx, (int32_t)iui_breakpoint(&ctx->tokens, ctx->wins.w[idx]));
    iui_scope_pop(ctx);

    iui_win_t handle = { iui_handle_make(idx, ctx->wins.generation[idx]) };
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

iui_win_t iui_win_create(iui_ctx_t *ctx, const char *title, float w, float h, float dpi_scale) {
    iui_rect_t zero = { 0, 0, 0, 0 };
    return iui_win_alloc_common(ctx, title, IUI_WIN_NULL, false, zero, w, h, dpi_scale);
}

iui_win_t iui_win_create_popup(iui_ctx_t *ctx, iui_win_t parent_win, iui_rect_t anchor_rect,
                               float w, float h) {
    float dpi = iui_win_dpi_scale(ctx, parent_win);
    return iui_win_alloc_common(ctx, "Popup", parent_win, true, anchor_rect, w, h, dpi);
}

void iui_win_destroy(iui_ctx_t *ctx, iui_win_t win) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return;

    if (ctx->has_backend && ctx->backend.win_destroy) {
        ctx->backend.win_destroy(ctx->backend.ud, win);
    }

    iui_scope_t svc_sc   = ctx->wins.svc_scope[idx];
    iui_sig_t   size_sig = ctx->wins.size_sig[idx];
    iui_sig_t   bp_sig   = ctx->wins.bp_sig[idx];
    ctx->wins.svc_scope[idx]     = IUI_SCOPE_NULL;
    ctx->wins.svc_toasts[idx]    = NULL;
    ctx->wins.svc_tooltips[idx]  = NULL;
    ctx->wins.svc_palette[idx]   = NULL;
    ctx->wins.svc_menu[idx]      = NULL;
    ctx->wins.svc_hints[idx]     = NULL;
    ctx->wins.svc_inspector[idx] = NULL;
    ctx->wins.size_sig[idx]      = IUI_SIG_NULL;
    ctx->wins.bp_sig[idx]        = IUI_SIG_NULL;
    if (!iui_sig_is_null(size_sig)) iui_sig_dispose(ctx, size_sig);
    if (!iui_sig_is_null(bp_sig))   iui_sig_dispose(ctx, bp_sig);
    if (!iui_scope_is_null(svc_sc)) {
        iui_scope_dispose(ctx, svc_sc);
    }

    iui_node_t root = ctx->wins.root[idx];
    ctx->wins.alive[idx] = 0u;
    ctx->wins.generation[idx] = iui_gen_next(ctx->wins.generation[idx]);
    iui_mem_free(&ctx->alloc, ctx->wins.title[idx]);
    ctx->wins.title[idx] = NULL;
    ctx->wins.root[idx]  = IUI_NODE_NULL;

    if (!iui_node_is_null(root)) iui_node_destroy(ctx, root);

    if (ctx->wins.free_count >= ctx->wins.free_cap) {
        uint32_t ncap = ctx->wins.free_cap ? ctx->wins.free_cap * 2u : 4u;
        uint32_t *nf = (uint32_t *)iui_mem_realloc(&ctx->alloc, ctx->wins.free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { ctx->wins.free_stack = nf; ctx->wins.free_cap = ncap; }
    }
    if (ctx->wins.free_count < ctx->wins.free_cap) {
        ctx->wins.free_stack[ctx->wins.free_count++] = idx;
    }
}

bool iui_win_is_alive(const iui_ctx_t *ctx, iui_win_t win) {
    return iui_win_resolve(ctx, win, NULL);
}

static void iui_invalidate_subtree_layout_cache(iui_ctx_t *ctx, uint32_t root_idx) {
    if (!ctx || root_idx >= ctx->nodes.count || !ctx->nodes.alive[root_idx]) return;
    if (!iui_scratch_ensure(ctx, 1u)) return;
    uint32_t sp = 0u;
    ctx->scratch_u32[sp++] = root_idx;
    while (sp > 0u) {
        uint32_t cur = ctx->scratch_u32[--sp];
        ctx->nodes.layout_out[cur].measure_valid = false;
        ctx->nodes.layout_out[cur].place_valid   = false;
        for (uint32_t c = ctx->nodes.first_child[cur]; c != IUI_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
            if (!ctx->nodes.alive[c]) continue;
            if (!iui_scratch_ensure(ctx, sp + 1u)) return;
            ctx->scratch_u32[sp++] = c;
        }
    }
}

float iui_node_bp_width_idx(const iui_ctx_t *ctx, uint32_t idx) {
    if (!ctx) return 1280.0f;
    float w = 1280.0f;
    uint16_t widx = ctx->nodes.window_idx[idx];
    if (widx != IUI_INVALID_WIN_IDX && (uint32_t)widx < ctx->wins.count && ctx->wins.alive[widx]) {
        w = ctx->wins.w[widx];
    }
    if (ctx->bp_scope_count > 0u) {
        uint32_t cur = idx;
        int guard = 0;
        while (cur != IUI_INVALID_IDX && guard++ < 128) {
            if ((ctx->nodes.layout_hot[cur].flags & IUI_LH_BP_SCOPE) != 0u) {
                const iui_layout_ext_t *lx = iui_node_layout_ext_ro(ctx, cur);
                if (lx && lx->bp_scope_w > 0.0f && lx->bp_scope_w < w) {
                    w = lx->bp_scope_w;
                }
            }
            cur = ctx->nodes.parent[cur];
        }
    }
    return w;
}

bool iui_node_is_display_hidden(const iui_ctx_t *ctx, uint32_t idx) {
    const iui_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];
    if (lh->display == (uint8_t)IUI_DISPLAY_NONE) return true;
    if (lh->show_from_bp == 0u && lh->show_until_bp == 0u) return false;
    return iui_node_bp_hidden_at(lh, iui_node_cur_bp(ctx, idx));
}

void iui_win_sync_breakpoints(iui_ctx_t *ctx) {
    if (!ctx) return;
    for (uint32_t i = 0u; i < ctx->wins.count; i++) {
        if (!ctx->wins.alive[i]) continue;
        if (!iui_sig_is_null(ctx->wins.bp_sig[i])) {
            int32_t nb = (int32_t)iui_breakpoint(&ctx->tokens, ctx->wins.w[i]);
            iui_sig_set_i32(ctx, ctx->wins.bp_sig[i], nb);
        }
    }
    if (!iui_node_is_null(ctx->focus_node) && !iui_node_is_effectively_visible(ctx, ctx->focus_node)) {
        iui_focus_clear(ctx);
    }
}

void iui_win_resize(iui_ctx_t *ctx, iui_win_t win, float w, float h, float dpi_scale) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return;
    float old_w   = ctx->wins.w[idx];
    float old_h   = ctx->wins.h[idx];
    float old_dpi = ctx->wins.dpi_scale[idx];
    iui_bp_t old_bp = iui_breakpoint(&ctx->tokens, old_w);
    if (w > 0.0f) ctx->wins.w[idx] = w;
    if (h > 0.0f) ctx->wins.h[idx] = h;
    if (dpi_scale > 0.0f) ctx->wins.dpi_scale[idx] = dpi_scale;
    bool dpi_changed = (dpi_scale > 0.0f && fabsf(ctx->wins.dpi_scale[idx] - old_dpi) > 0.005f);
    iui_bp_t new_bp = iui_breakpoint(&ctx->tokens, ctx->wins.w[idx]);
    uint32_t ridx = 0u;
    if (iui_node_resolve(ctx, ctx->wins.root[idx], &ridx)) {
        iui_lh_set_w(&ctx->nodes.layout_hot[ridx], iui_px(ctx->wins.w[idx]));
        iui_lh_set_h(&ctx->nodes.layout_hot[ridx], iui_px(ctx->wins.h[idx]));
        if (new_bp != old_bp || dpi_changed) {
            iui_invalidate_subtree_layout_cache(ctx, ridx);
        }
        iui_node_mark_dirty(ctx, ctx->wins.root[idx],
                            (new_bp != old_bp || dpi_changed)
                            ? (IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE | IUI_DIRTY_PAINT)
                            : (IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT));
    }
    bool size_changed = (fabsf(ctx->wins.w[idx] - old_w) > 0.5f || fabsf(ctx->wins.h[idx] - old_h) > 0.5f);
    if (size_changed || new_bp != old_bp) {
        IUI_BATCH(ctx) {
            if (new_bp != old_bp && !iui_sig_is_null(ctx->wins.bp_sig[idx])) {
                iui_sig_set_i32(ctx, ctx->wins.bp_sig[idx], (int32_t)new_bp);
            }
            if (size_changed && !iui_sig_is_null(ctx->wins.size_sig[idx])) {
                iui_sig_set_i32(ctx, ctx->wins.size_sig[idx],
                                iui_sig_get_i32(ctx, ctx->wins.size_sig[idx]) + 1);
            }
        }
    }
    if (new_bp != old_bp && !iui_node_is_null(ctx->focus_node) &&
        !iui_node_is_effectively_visible(ctx, ctx->focus_node)) {
        iui_focus_clear(ctx);
    }
}

iui_sig_t iui_win_size_signal(const iui_ctx_t *ctx, iui_win_t win) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return IUI_SIG_NULL;
    return ctx->wins.size_sig[idx];
}

iui_sig_t iui_win_bp_signal(const iui_ctx_t *ctx, iui_win_t win) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return IUI_SIG_NULL;
    return ctx->wins.bp_sig[idx];
}

float iui_win_width_rem(const iui_ctx_t *ctx, iui_win_t win) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return 0.0f;
    float rem = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    return ctx->wins.w[idx] / rem;
}

void iui_node_set_bp_scope_width(iui_ctx_t *ctx, iui_node_t node, float width_px) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    bool had_scope = (ctx->nodes.layout_hot[idx].flags & IUI_LH_BP_SCOPE) != 0u;
    float old_w = 0.0f;
    if (had_scope) {
        const iui_layout_ext_t *olx = iui_node_layout_ext_ro(ctx, idx);
        if (olx) old_w = olx->bp_scope_w;
    }

    if (width_px > 0.0f) {
        iui_layout_ext_t *lx = iui_node_layout_ext_ensure(ctx, idx);
        if (!lx) return;
        lx->bp_scope_w = width_px;
        if (!had_scope) {
            ctx->nodes.layout_hot[idx].flags |= IUI_LH_BP_SCOPE;
            ctx->bp_scope_count++;
        }
    } else {
        if (had_scope) {
            ctx->nodes.layout_hot[idx].flags &= (uint8_t)~IUI_LH_BP_SCOPE;
            if (ctx->bp_scope_count > 0u) ctx->bp_scope_count--;
            iui_layout_ext_t *lx = iui_node_layout_ext_mut_if(ctx, idx);
            if (lx) lx->bp_scope_w = 0.0f;
        }
    }

    float new_w = width_px > 0.0f ? width_px : 0.0f;
    if (had_scope != (width_px > 0.0f) || fabsf(old_w - new_w) > 0.5f) {
        iui_invalidate_subtree_layout_cache(ctx, idx);
        iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE | IUI_DIRTY_PAINT);
        uint16_t widx = ctx->nodes.window_idx[idx];
        if (widx != IUI_INVALID_WIN_IDX && (uint32_t)widx < ctx->wins.count &&
            ctx->wins.alive[widx] && !iui_sig_is_null(ctx->wins.size_sig[widx])) {
            iui_sig_set_i32(ctx, ctx->wins.size_sig[widx],
                            iui_sig_get_i32(ctx, ctx->wins.size_sig[widx]) + 1);
        }
        if (!iui_node_is_null(ctx->focus_node) &&
            !iui_node_is_effectively_visible(ctx, ctx->focus_node)) {
            iui_focus_clear(ctx);
        }
    }
}

float iui_node_bp_width_px(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return 0.0f;
    return iui_node_bp_width_idx(ctx, idx);
}

float iui_node_bp_width_rem(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return 0.0f;
    float rem = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    return iui_node_bp_width_idx(ctx, idx) / rem;
}

iui_bp_t iui_node_breakpoint(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_BP_XL;
    return iui_node_cur_bp(ctx, idx);
}

bool iui_node_is_visible(const iui_ctx_t *ctx, iui_node_t node) {
    return iui_node_is_effectively_visible(ctx, node);
}

void iui_node_set_portal_root(iui_ctx_t *ctx, iui_node_t node, bool enabled) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    bool had = (ctx->nodes.layout_hot[idx].flags & IUI_LH_PORTAL_ROOT) != 0u;
    if (enabled) ctx->nodes.layout_hot[idx].flags |= IUI_LH_PORTAL_ROOT;
    else         ctx->nodes.layout_hot[idx].flags &= (uint8_t)~IUI_LH_PORTAL_ROOT;
    if (had != enabled) {
        iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE | IUI_DIRTY_PAINT);
    }
}

bool iui_node_is_portal_root(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return false;
    return (ctx->nodes.layout_hot[idx].flags & IUI_LH_PORTAL_ROOT) != 0u;
}

iui_node_t iui_win_root(const iui_ctx_t *ctx, iui_win_t win) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return IUI_NODE_NULL;
    return ctx->wins.root[idx];
}

void iui_win_size(const iui_ctx_t *ctx, iui_win_t win, float *out_w, float *out_h) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) {
        if (out_w) *out_w = 0.0f;
        if (out_h) *out_h = 0.0f;
        return;
    }
    if (out_w) *out_w = ctx->wins.w[idx];
    if (out_h) *out_h = ctx->wins.h[idx];
}

float iui_win_dpi_scale(const iui_ctx_t *ctx, iui_win_t win) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return 1.0f;
    return ctx->wins.dpi_scale[idx];
}

/* ==================== Node CRUD, Dirty Propagation & O(k) Teardown ==================== */

static void iui_propagate_window_idx(iui_ctx_t *ctx, uint32_t root_idx, uint16_t win_idx) {
    if (win_idx == IUI_INVALID_WIN_IDX) return;
    if (ctx->nodes.first_child[root_idx] == IUI_INVALID_IDX) {
        ctx->nodes.window_idx[root_idx] = win_idx;
        return;
    }
    if (!iui_scratch_ensure(ctx, 1u)) return;
    uint32_t sp = 0u;
    ctx->scratch_u32[sp++] = root_idx;
    while (sp > 0u) {
        uint32_t cur = ctx->scratch_u32[--sp];
        ctx->nodes.window_idx[cur] = win_idx;
        for (uint32_t c = ctx->nodes.first_child[cur]; c != IUI_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
            if (!iui_scratch_ensure(ctx, sp + 1u)) return;
            ctx->scratch_u32[sp++] = c;
        }
    }
}

iui_node_t iui_node_create(iui_ctx_t *ctx, iui_node_kind_t kind) {
    if (!ctx) return IUI_NODE_NULL;
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t idx;
    if (n->free_count > 0u) {
        idx = n->free_stack[--n->free_count];
    } else {
        if (!iui_nodes_grow(ctx, n->count + 1u)) return IUI_NODE_NULL;
        idx = n->count++;
    }

    n->alive[idx]          = 1u;
    n->parent[idx]         = IUI_INVALID_IDX;
    n->first_child[idx]    = IUI_INVALID_IDX;
    n->last_child[idx]     = IUI_INVALID_IDX;
    n->prev_sib[idx]       = IUI_INVALID_IDX;
    n->next_sib[idx]       = IUI_INVALID_IDX;
    n->child_count[idx]    = 0u;
    n->scope[idx]          = IUI_SCOPE_NULL;
    n->scope_prev[idx]     = IUI_INVALID_IDX;
    n->scope_next[idx]     = IUI_INVALID_IDX;
    n->owned_scope[idx]    = IUI_SCOPE_NULL;
    n->dirty[idx]          = (uint8_t)(IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    n->window_idx[idx]     = IUI_INVALID_WIN_IDX;
    n->kind[idx]           = (uint8_t)kind;
    n->draggable[idx]      = 0u;

    n->layout_hot[idx]     = k_layout_hot_default;
    memset(&n->layout_out[idx], 0, sizeof(iui_layout_out_t));
    n->style_hot[idx]      = k_style_hot_default;

    n->ev_head[idx]        = IUI_INVALID_IDX;
    n->content_idx[idx]    = IUI_INVALID_IDX;
    n->a11y_idx[idx]       = IUI_INVALID_IDX;
    n->style_ext_idx[idx]  = IUI_INVALID_IDX;
    n->layout_ext_idx[idx] = IUI_INVALID_IDX;
    n->meta_idx[idx]       = IUI_INVALID_IDX;

    n->alive_count++;
    iui_signal_register_node(ctx, idx);

    iui_node_t h = { iui_handle_make(idx, n->generation[idx]) };
    return h;
}

bool iui_node_is_alive(const iui_ctx_t *ctx, iui_node_t node) {
    return iui_node_resolve(ctx, node, NULL);
}

uint32_t iui_node_alive_count(const iui_ctx_t *ctx) {
    return ctx ? ctx->nodes.alive_count : 0u;
}

void iui_node_mark_dirty(iui_ctx_t *ctx, iui_node_t node, uint8_t mask) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx) || mask == 0u) return;

    iui_nodes_soa_t *n = &ctx->nodes;
    n->dirty[idx] |= mask;
    if (ctx->trace_enabled) {
        iui_trace_record(ctx, IUI_TRACE_NODE_DIRTY, node.raw, (uint32_t)mask, 0u, 0u);
    }

    if (mask & IUI_DIRTY_LAYOUT) {
        n->layout_out[idx].measure_valid = false;
        n->layout_out[idx].place_valid   = false;
        uint32_t p = n->parent[idx];
        while (p != IUI_INVALID_IDX && n->alive[p]) {
            n->layout_out[p].measure_valid = false;
            n->layout_out[p].place_valid   = false;
            uint8_t prev = n->dirty[p];
            n->dirty[p] |= (uint8_t)(IUI_DIRTY_SUBTREE | IUI_DIRTY_PAINT_SUBTREE);
            if ((prev & IUI_DIRTY_SUBTREE) && (prev & IUI_DIRTY_PAINT_SUBTREE)) break;
            p = n->parent[p];
        }
    } else if (mask & IUI_DIRTY_PAINT) {
        /* Paint-only propagation: NEVER touches IUI_DIRTY_LAYOUT or IUI_DIRTY_SUBTREE!
         * Propagate all the way to root so stale bits on hidden subtrees can never drop repaints. */
        uint32_t p = n->parent[idx];
        while (p != IUI_INVALID_IDX && n->alive[p]) {
            n->dirty[p] |= (uint8_t)IUI_DIRTY_PAINT_SUBTREE;
            p = n->parent[p];
        }
    }
}

uint8_t iui_node_dirty_mask(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return 0u;
    return ctx->nodes.dirty[idx];
}

static void iui_node_unlink_idx(iui_ctx_t *ctx, uint32_t cidx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t pidx = n->parent[cidx];
    if (pidx == IUI_INVALID_IDX) return;

    uint32_t prev = n->prev_sib[cidx];
    uint32_t next = n->next_sib[cidx];
    if (prev != IUI_INVALID_IDX) n->next_sib[prev] = next;
    else                         n->first_child[pidx] = next;
    if (next != IUI_INVALID_IDX) n->prev_sib[next] = prev;
    else                         n->last_child[pidx] = prev;

    if (n->child_count[pidx] > 0u) n->child_count[pidx]--;
    n->parent[cidx]   = IUI_INVALID_IDX;
    n->prev_sib[cidx] = IUI_INVALID_IDX;
    n->next_sib[cidx] = IUI_INVALID_IDX;
    iui_node_mark_dirty(ctx, iui_node_from_idx(ctx, pidx), IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
}

bool iui_node_remove(iui_ctx_t *ctx, iui_node_t child) {
    uint32_t cidx = 0u;
    if (!iui_node_resolve(ctx, child, &cidx)) return false;
    iui_node_unlink_idx(ctx, cidx);
    return true;
}

bool iui_node_append(iui_ctx_t *ctx, iui_node_t parent, iui_node_t child) {
    uint32_t pidx = 0u, cidx = 0u;
    if (!iui_node_resolve(ctx, parent, &pidx) || !iui_node_resolve(ctx, child, &cidx)) return false;
    if (pidx == cidx) return false;
    /* Guard against ancestor cycles (cannot append an ancestor inside its own descendant) */
    for (uint32_t anc = ctx->nodes.parent[pidx]; anc != IUI_INVALID_IDX; anc = ctx->nodes.parent[anc]) {
        if (anc == cidx) return false;
    }

    if (ctx->nodes.parent[cidx] != IUI_INVALID_IDX) iui_node_unlink_idx(ctx, cidx);

    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t last = n->last_child[pidx];
    n->parent[cidx]   = pidx;
    n->prev_sib[cidx] = last;
    n->next_sib[cidx] = IUI_INVALID_IDX;
    if (last != IUI_INVALID_IDX) n->next_sib[last] = cidx;
    else                         n->first_child[pidx] = cidx;
    n->last_child[pidx] = cidx;
    n->child_count[pidx]++;

    if (n->window_idx[pidx] != IUI_INVALID_WIN_IDX) {
        iui_propagate_window_idx(ctx, cidx, n->window_idx[pidx]);
    }
    iui_node_mark_dirty(ctx, child, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    iui_node_mark_dirty(ctx, parent, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    iui_a11y_role_t role = iui_node_a11y_role(ctx, cidx);
    if (role != IUI_A11Y_ROLE_NONE) {
        iui_a11y_push_change(ctx, IUI_A11Y_CHG_CREATED, child, parent,
                             role, iui_node_a11y_states(ctx, cidx));
    }
    return true;
}

bool iui_node_insert_before(iui_ctx_t *ctx, iui_node_t parent, iui_node_t child, iui_node_t before) {
    if (iui_node_is_null(before)) return iui_node_append(ctx, parent, child);
    uint32_t pidx = 0u, cidx = 0u, bidx = 0u;
    if (!iui_node_resolve(ctx, parent, &pidx) ||
        !iui_node_resolve(ctx, child, &cidx) ||
        !iui_node_resolve(ctx, before, &bidx)) return false;
    if (pidx == cidx || cidx == bidx || ctx->nodes.parent[bidx] != pidx) return false;
    for (uint32_t anc = ctx->nodes.parent[pidx]; anc != IUI_INVALID_IDX; anc = ctx->nodes.parent[anc]) {
        if (anc == cidx) return false;
    }

    if (ctx->nodes.parent[cidx] != IUI_INVALID_IDX) iui_node_unlink_idx(ctx, cidx);

    iui_nodes_soa_t *n = &ctx->nodes;
    uint32_t prev = n->prev_sib[bidx];
    n->parent[cidx]   = pidx;
    n->prev_sib[cidx] = prev;
    n->next_sib[cidx] = bidx;
    n->prev_sib[bidx] = cidx;
    if (prev != IUI_INVALID_IDX) n->next_sib[prev] = cidx;
    else                         n->first_child[pidx] = cidx;
    n->child_count[pidx]++;

    if (n->window_idx[pidx] != IUI_INVALID_WIN_IDX) {
        iui_propagate_window_idx(ctx, cidx, n->window_idx[pidx]);
    }
    iui_node_mark_dirty(ctx, child, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    iui_node_mark_dirty(ctx, parent, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    return true;
}

void iui_node_clear_children(iui_ctx_t *ctx, iui_node_t parent) {
    uint32_t pidx = 0u;
    if (!iui_node_resolve(ctx, parent, &pidx)) return;
    while (ctx->nodes.first_child[pidx] != IUI_INVALID_IDX) {
        uint32_t cidx = ctx->nodes.first_child[pidx];
        iui_node_destroy(ctx, iui_node_from_idx(ctx, cidx));
    }
}

void iui_node_destroy(iui_ctx_t *ctx, iui_node_t node) {
    uint32_t root_idx = 0u;
    if (!iui_node_resolve(ctx, node, &root_idx)) return;

    uint32_t orig_parent_idx = ctx->nodes.parent[root_idx];
    iui_node_t surviving_parent = (orig_parent_idx != IUI_INVALID_IDX)
                                ? iui_node_from_idx(ctx, orig_parent_idx) : IUI_NODE_NULL;
    iui_node_unlink_idx(ctx, root_idx);

    /* Iterative BFS/DFS collection into local queue so O(k) teardown never overflows C stack
     * and handles re-entrant scope disposal safely. */
    iui_alloc_t *a = &ctx->alloc;
    uint32_t qcap = 64u, qlen = 0u;
    uint32_t *q = (uint32_t *)iui_mem_realloc(a, NULL, (size_t)qcap * sizeof(uint32_t));
    if (!q) return;
    q[qlen++] = root_idx;

    iui_nodes_soa_t *n = &ctx->nodes;
    for (uint32_t qi = 0u; qi < qlen; qi++) {
        uint32_t cur = q[qi];
        for (uint32_t c = n->first_child[cur]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
            if (qlen >= qcap) {
                uint32_t ncap = qcap * 2u;
                uint32_t *nq = (uint32_t *)iui_mem_realloc(a, q, (size_t)ncap * sizeof(uint32_t));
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

        iui_node_t h      = iui_node_from_idx(ctx, idx);
        iui_node_t par_h  = (n->parent[idx] != IUI_INVALID_IDX)
                          ? iui_node_from_idx(ctx, n->parent[idx])
                          : ((idx == root_idx) ? surviving_parent : IUI_NODE_NULL);
        iui_scope_t owned = n->owned_scope[idx];
        iui_a11y_role_t role = iui_node_a11y_role(ctx, idx);

        /* Mark dead & bump generation FIRST to prevent re-entrant double teardown */
        n->alive[idx]       = 0u;
        n->generation[idx]  = iui_gen_next(n->generation[idx]);
        n->owned_scope[idx] = IUI_SCOPE_NULL;
        if (n->alive_count > 0u) n->alive_count--;

        iui_signal_unregister_node(ctx, idx);
        iui_event_on_node_destroyed(ctx, idx, h, par_h);
        iui_anim_cancel_for_node(ctx, h);
        iui_layout_cancel_node_obs(ctx, h);

        if (role != IUI_A11Y_ROLE_NONE) {
            iui_a11y_push_change(ctx, IUI_A11Y_CHG_REMOVED, h, par_h, role, 0u);
        }
        if ((n->layout_hot[idx].flags & IUI_LH_BP_SCOPE) != 0u) {
            n->layout_hot[idx].flags &= (uint8_t)~IUI_LH_BP_SCOPE;
            if (ctx->bp_scope_count > 0u) ctx->bp_scope_count--;
        }
        if (n->layout_out[idx].scroll_anim_active) {
            n->layout_out[idx].scroll_anim_active = false;
            if (ctx->active_scroll_anims > 0u) ctx->active_scroll_anims--;
        }
        n->layout_hot[idx].flags &= (uint8_t)~IUI_LH_PORTAL_ROOT;
        iui_node_a11y_release(ctx, idx);
        iui_node_content_release(ctx, idx);
        iui_node_style_ext_release(ctx, idx);
        iui_node_layout_ext_release(ctx, idx);
        iui_node_meta_release(ctx, idx);

        n->parent[idx]      = IUI_INVALID_IDX;
        n->first_child[idx] = IUI_INVALID_IDX;
        n->last_child[idx]  = IUI_INVALID_IDX;
        n->prev_sib[idx]    = IUI_INVALID_IDX;
        n->next_sib[idx]    = IUI_INVALID_IDX;
        n->child_count[idx] = 0u;
        n->window_idx[idx]  = IUI_INVALID_WIN_IDX;

        if (n->free_count >= n->free_cap) {
            uint32_t ncap = n->free_cap ? n->free_cap * 2u : 64u;
            uint32_t *nf = (uint32_t *)iui_mem_realloc(a, n->free_stack, (size_t)ncap * sizeof(uint32_t));
            if (nf) { n->free_stack = nf; n->free_cap = ncap; }
        }
        if (n->free_count < n->free_cap) n->free_stack[n->free_count++] = idx;

        if (!iui_scope_is_null(owned)) {
            iui_scope_dispose(ctx, owned);
        }
    }

    iui_mem_free(a, q);
}

/* ==================== Traversal & Property Accessors ==================== */

iui_node_t iui_node_parent(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_NODE_NULL;
    uint32_t p = ctx->nodes.parent[idx];
    return p == IUI_INVALID_IDX ? IUI_NODE_NULL : iui_node_from_idx(ctx, p);
}

iui_node_t iui_node_first_child(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_NODE_NULL;
    uint32_t c = ctx->nodes.first_child[idx];
    return c == IUI_INVALID_IDX ? IUI_NODE_NULL : iui_node_from_idx(ctx, c);
}

iui_node_t iui_node_last_child(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_NODE_NULL;
    uint32_t c = ctx->nodes.last_child[idx];
    return c == IUI_INVALID_IDX ? IUI_NODE_NULL : iui_node_from_idx(ctx, c);
}

iui_node_t iui_node_next_sibling(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_NODE_NULL;
    uint32_t s = ctx->nodes.next_sib[idx];
    return s == IUI_INVALID_IDX ? IUI_NODE_NULL : iui_node_from_idx(ctx, s);
}

iui_node_t iui_node_prev_sibling(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_NODE_NULL;
    uint32_t s = ctx->nodes.prev_sib[idx];
    return s == IUI_INVALID_IDX ? IUI_NODE_NULL : iui_node_from_idx(ctx, s);
}

uint32_t iui_node_child_count(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return 0u;
    return ctx->nodes.child_count[idx];
}

iui_node_kind_t iui_node_kind(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_NODE_BOX;
    return (iui_node_kind_t)ctx->nodes.kind[idx];
}

iui_win_t iui_node_window(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_WIN_NULL;
    uint16_t widx = ctx->nodes.window_idx[idx];
    if (widx == IUI_INVALID_WIN_IDX || (uint32_t)widx >= ctx->wins.count || !ctx->wins.alive[widx]) return IUI_WIN_NULL;
    iui_win_t w = { iui_handle_make((uint32_t)widx, ctx->wins.generation[widx]) };
    return w;
}

iui_scope_t iui_node_scope(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_SCOPE_NULL;
    return ctx->nodes.scope[idx];
}

void iui_node_set_user_id(iui_ctx_t *ctx, iui_node_t node, uint64_t user_id) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (user_id == 0u && ctx->nodes.meta_idx[idx] == IUI_INVALID_IDX) return;
    iui_node_meta_t *m = iui_node_meta_ensure(ctx, idx);
    if (m) m->user_id = user_id;
}

uint64_t iui_node_user_id(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return 0u;
    const iui_node_meta_t *m = iui_node_meta_ro(ctx, idx);
    return m ? m->user_id : 0u;
}

static inline bool iui_edges_has_any(iui_edges_t e) {
    return e.top.unit != IUI_LEN_AUTO || e.right.unit != IUI_LEN_AUTO ||
           e.bottom.unit != IUI_LEN_AUTO || e.left.unit != IUI_LEN_AUTO;
}

void iui_node_set_layout(iui_ctx_t *ctx, iui_node_t node, const iui_layout_in_t *in) {
    uint32_t idx = 0u;
    if (!in || !iui_node_resolve(ctx, node, &idx)) return;
    iui_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];
    lh->width_val      = in->width.val;
    lh->height_val     = in->height.val;
    lh->flex_grow      = in->flex_grow;
    lh->flex_shrink    = in->flex_shrink;
    lh->gap_x_val      = in->gap_x.val;
    lh->gap_y_val      = in->gap_y.val;
    lh->pad_t          = in->pad.top.val;
    lh->pad_r          = in->pad.right.val;
    lh->pad_b          = in->pad.bottom.val;
    lh->pad_l          = in->pad.left.val;
    lh->width_u        = (uint8_t)in->width.unit;
    lh->height_u       = (uint8_t)in->height.unit;
    lh->gap_x_u        = (uint8_t)in->gap_x.unit;
    lh->gap_y_u        = (uint8_t)in->gap_y.unit;
    lh->pad_t_u        = (uint8_t)in->pad.top.unit;
    lh->pad_r_u        = (uint8_t)in->pad.right.unit;
    lh->pad_b_u        = (uint8_t)in->pad.bottom.unit;
    lh->pad_l_u        = (uint8_t)in->pad.left.unit;
    lh->display        = (uint8_t)in->display;
    lh->dir            = (uint8_t)in->dir;
    lh->justify        = (uint8_t)in->justify;
    lh->align_items    = (uint8_t)in->align_items;
    lh->align_self     = (uint8_t)in->align_self;
    lh->align_content  = (uint8_t)in->align_content;
    lh->pos            = (uint8_t)in->pos;
    uint8_t keep_flags = (uint8_t)(lh->flags & (IUI_LH_BP_SCOPE | IUI_LH_PORTAL_ROOT));
    lh->flags          = (uint8_t)(keep_flags |
                                   (in->wrap          ? IUI_LH_WRAP          : 0u) |
                                   (in->flip_clamp    ? IUI_LH_FLIP_CLAMP    : 0u) |
                                   (in->scroll_x      ? IUI_LH_SCROLL_X      : 0u) |
                                   (in->scroll_y      ? IUI_LH_SCROLL_Y      : 0u) |
                                   (in->clip_overflow ? IUI_LH_CLIP_OVERFLOW : 0u) |
                                   (in->auto_gutter   ? IUI_LH_AUTO_GUTTER   : 0u));
    lh->grid_col_start = in->grid_col_start;
    lh->grid_row_start = in->grid_row_start;
    lh->grid_col_span  = in->grid_col_span;
    lh->grid_row_span  = in->grid_row_span;
    lh->show_from_bp   = in->show_from_bp;
    lh->show_until_bp  = in->show_until_bp;
    lh->stack_below_bp = in->stack_below_bp;

    bool need_grid = (in->display == IUI_DISPLAY_GRID || in->grid_col_count > 0u ||
                      in->grid_row_count > 0u || in->grid_auto_fit);
    bool need_ext  = need_grid || ((keep_flags & IUI_LH_BP_SCOPE) != 0u) ||
                     in->flex_basis.unit != IUI_LEN_AUTO ||
                     in->min_w.unit != IUI_LEN_AUTO || in->max_w.unit != IUI_LEN_AUTO ||
                     in->min_h.unit != IUI_LEN_AUTO || in->max_h.unit != IUI_LEN_AUTO ||
                     in->inset_x.unit != IUI_LEN_AUTO || in->inset_y.unit != IUI_LEN_AUTO ||
                     !iui_node_is_null(in->anchor) || in->anchor_offset_px != 0.0f ||
                     in->anchor_side != IUI_SIDE_BOTTOM || in->anchor_align != IUI_ALIGN_AUTO ||
                     iui_edges_has_any(in->margin);

    if (need_ext) {
        iui_layout_ext_t *lx = iui_node_layout_ext_ensure(ctx, idx);
        if (lx) {
            lx->flex_basis       = in->flex_basis;
            lx->min_w            = in->min_w;
            lx->max_w            = in->max_w;
            lx->min_h            = in->min_h;
            lx->max_h            = in->max_h;
            lx->margin           = in->margin;
            lx->inset_x          = in->inset_x;
            lx->inset_y          = in->inset_y;
            lx->anchor           = in->anchor;
            lx->anchor_offset_px = in->anchor_offset_px;
            lx->anchor_side      = (uint8_t)in->anchor_side;
            lx->anchor_align     = (uint8_t)in->anchor_align;
            if (need_grid) {
                iui_grid_data_t *gd = iui_node_grid_ensure(ctx, idx);
                if (gd) {
                    gd->grid_col_count      = in->grid_col_count;
                    gd->grid_row_count      = in->grid_row_count;
                    gd->grid_auto_fit       = in->grid_auto_fit;
                    gd->grid_auto_fit_track = in->grid_auto_fit_track;
                    memcpy(gd->grid_cols, in->grid_cols, sizeof(gd->grid_cols));
                    memcpy(gd->grid_rows, in->grid_rows, sizeof(gd->grid_rows));
                }
            } else if (lx->grid_pool_idx != IUI_INVALID_IDX) {
                iui_node_grid_release(ctx, idx);
            }
        }
    } else if (ctx->nodes.layout_ext_idx[idx] != IUI_INVALID_IDX) {
        iui_node_layout_ext_release(ctx, idx);
    }

    if (ctx->nodes.parent[idx] == IUI_INVALID_IDX && !ctx->trace_enabled) {
        ctx->nodes.dirty[idx] |= (uint8_t)(IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
        ctx->nodes.layout_out[idx].measure_valid = false;
        ctx->nodes.layout_out[idx].place_valid   = false;
    } else {
        iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    if (!iui_node_is_null(ctx->focus_node) && !iui_node_is_effectively_visible(ctx, ctx->focus_node)) {
        iui_focus_clear(ctx);
    }
}

const iui_layout_in_t *iui_node_get_layout(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return NULL;
    iui_ctx_t *mctx = (iui_ctx_t *)ctx;
    iui_layout_in_t *out = &mctx->layout_scratch[mctx->layout_scratch_cursor++ & 3u];
    const iui_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];

    memset(out, 0, sizeof(*out));
    out->display          = (iui_display_t)lh->display;
    out->dir              = (iui_flex_dir_t)lh->dir;
    out->wrap             = (lh->flags & IUI_LH_WRAP) != 0u;
    out->justify          = (iui_align_t)lh->justify;
    out->align_items      = (iui_align_t)lh->align_items;
    out->align_self       = (iui_align_t)lh->align_self;
    out->align_content    = (iui_align_t)lh->align_content;
    out->flex_grow        = lh->flex_grow;
    out->flex_shrink      = lh->flex_shrink;
    out->width            = iui_lh_width(lh);
    out->height           = iui_lh_height(lh);
    out->pad              = iui_lh_pad(lh);
    out->gap_x            = iui_lh_gap_x(lh);
    out->gap_y            = iui_lh_gap_y(lh);
    out->grid_col_start   = lh->grid_col_start;
    out->grid_row_start   = lh->grid_row_start;
    out->grid_col_span    = lh->grid_col_span;
    out->grid_row_span    = lh->grid_row_span;
    out->pos              = (iui_pos_mode_t)lh->pos;
    out->flip_clamp       = (lh->flags & IUI_LH_FLIP_CLAMP) != 0u;
    out->scroll_x         = (lh->flags & IUI_LH_SCROLL_X) != 0u;
    out->scroll_y         = (lh->flags & IUI_LH_SCROLL_Y) != 0u;
    out->clip_overflow    = (lh->flags & IUI_LH_CLIP_OVERFLOW) != 0u;
    out->auto_gutter      = (lh->flags & IUI_LH_AUTO_GUTTER) != 0u;
    out->show_from_bp     = lh->show_from_bp;
    out->show_until_bp    = lh->show_until_bp;
    out->stack_below_bp   = lh->stack_below_bp;

    const iui_layout_ext_t *lx = iui_node_layout_ext_ro(ctx, idx);
    if (lx) {
        out->flex_basis       = lx->flex_basis;
        out->min_w            = lx->min_w;
        out->max_w            = lx->max_w;
        out->min_h            = lx->min_h;
        out->max_h            = lx->max_h;
        out->margin           = lx->margin;
        out->inset_x          = lx->inset_x;
        out->inset_y          = lx->inset_y;
        out->anchor           = lx->anchor;
        out->anchor_side      = (iui_side_t)lx->anchor_side;
        out->anchor_align     = (iui_align_t)lx->anchor_align;
        out->anchor_offset_px = lx->anchor_offset_px;
        if (lx->grid_pool_idx != IUI_INVALID_IDX) {
            const iui_grid_data_t *gd = &ctx->nodes.grid_pool[lx->grid_pool_idx];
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

const iui_layout_out_t *iui_node_get_rect_out(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return NULL;
    return &ctx->nodes.layout_out[idx];
}

iui_rect_t iui_node_rect(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) {
        iui_rect_t z = { 0, 0, 0, 0 };
        return z;
    }
    return ctx->nodes.layout_out[idx].rect;
}

/* Paint-only style mutators: mark ONLY IUI_DIRTY_PAINT (0 layout work!) */
void iui_node_set_style(iui_ctx_t *ctx, iui_node_t node, const iui_style_t *style) {
    uint32_t idx = 0u;
    if (!style || !iui_node_resolve(ctx, node, &idx)) return;
    iui_style_hot_t *sh = &ctx->nodes.style_hot[idx];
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
    sh->flags          = (uint8_t)((style->focus_ring_enabled ? IUI_SH_FOCUS_RING    : 0u) |
                                   (custom_rad                ? IUI_SH_CUSTOM_RADII  : 0u) |
                                   (has_bcol                  ? IUI_SH_BORDER_COLOR  : 0u) |
                                   (style->tactile_sheen      ? IUI_SH_TACTILE_SHEEN : 0u));
    sh->inner_rim_q    = (style->inner_rim > 0.0f)
                       ? (uint8_t)(iui_clampf(style->inner_rim, 0.0f, 1.0f) * 255.0f + 0.5f)
                       : 0u;

    bool need_ext = (custom_rad || has_bcol ||
                     style->bg_kind == IUI_BG_LINEAR_GRAD || style->bg_kind == IUI_BG_RADIAL_GRAD ||
                     style->grad_stop_count > 0u || style->shadow.enabled || style->has_transform ||
                     style->backdrop_blur_px > 0.0f || style->glass_crystal || style->glass_bevel_px > 0.0f ||
                     style->use_paint_frac || style->use_paint_slide);
    if (need_ext) {
        iui_style_ext_t *ext = iui_node_style_ext_ensure(ctx, idx);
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
    } else if (ctx->nodes.style_ext_idx[idx] != IUI_INVALID_IDX) {
        iui_node_style_ext_release(ctx, idx);
    }

    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
    if ((prev_opacity <= 0.01f) != (sh->opacity <= 0.01f)) {
        iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node,
                             iui_node_parent(ctx, node),
                             iui_node_a11y_role(ctx, idx),
                             iui_node_a11y_states(ctx, idx));
    }
}

const iui_style_t *iui_node_get_style(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return NULL;
    iui_ctx_t *mctx = (iui_ctx_t *)ctx;
    iui_style_t *out = &mctx->style_scratch[mctx->style_scratch_cursor++ & 3u];
    const iui_style_hot_t *sh = &ctx->nodes.style_hot[idx];

    memset(out, 0, sizeof(*out));
    out->bg_kind            = (iui_bg_kind_t)sh->bg_kind;
    out->bg_tok             = (iui_color_tok_t)sh->bg_tok;
    out->bg_color           = sh->bg_color;
    out->border_w           = sh->border_w;
    out->border_tok         = (iui_color_tok_t)sh->border_tok;
    out->radius             = iui_radii_all(sh->radius_all);
    out->elev               = (iui_elev_t)sh->elev;
    out->opacity            = sh->opacity;
    out->z_index            = sh->z_index;
    out->pointer_events     = (iui_pointer_events_t)sh->pointer_events;
    out->cursor             = (iui_cursor_t)sh->cursor;
    out->focus_ring_enabled = (sh->flags & IUI_SH_FOCUS_RING) != 0u;
    out->tactile_sheen      = (sh->flags & IUI_SH_TACTILE_SHEEN) != 0u;
    out->inner_rim          = (float)sh->inner_rim_q / 255.0f;

    const iui_style_ext_t *ext = iui_node_style_ext_ro(ctx, idx);
    if (ext) {
        if (sh->flags & IUI_SH_BORDER_COLOR) out->border_color = ext->border_color;
        if (sh->flags & IUI_SH_CUSTOM_RADII) out->radius       = ext->radius;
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
        out->transform = iui_affine_identity();
    }
    return out;
}

void iui_node_set_bg_color(iui_ctx_t *ctx, iui_node_t node, iui_rgba_t color) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_style_hot_t *st = &ctx->nodes.style_hot[idx];
    if (st->bg_kind == (uint8_t)IUI_BG_SOLID && st->bg_tok == (uint8_t)IUI_TOK_NONE && iui_rgba_eq(st->bg_color, color)) return;
    st->bg_kind  = (uint8_t)IUI_BG_SOLID;
    st->bg_tok   = (uint8_t)IUI_TOK_NONE;
    st->bg_color = color;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_bg_tok(iui_ctx_t *ctx, iui_node_t node, iui_color_tok_t tok) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_style_hot_t *st = &ctx->nodes.style_hot[idx];
    st->bg_kind = (uint8_t)((tok == IUI_TOK_NONE) ? IUI_BG_NONE : IUI_BG_SOLID);
    st->bg_tok  = (uint8_t)tok;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_opacity(iui_ctx_t *ctx, iui_node_t node, float opacity) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    opacity = iui_clampf(opacity, 0.0f, 1.0f);
    float prev = ctx->nodes.style_hot[idx].opacity;
    if (fabsf(prev - opacity) < 1e-5f) return;
    ctx->nodes.style_hot[idx].opacity = opacity;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
    if ((prev <= 0.01f) != (opacity <= 0.01f)) {
        iui_a11y_push_change(ctx, IUI_A11Y_CHG_UPDATED, node,
                             iui_node_parent(ctx, node),
                             iui_node_a11y_role(ctx, idx),
                             iui_node_a11y_states(ctx, idx));
    }
}

void iui_node_set_transform(iui_ctx_t *ctx, iui_node_t node, iui_affine2d_t tf) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_style_ext_t *ext = iui_node_style_ext_ensure(ctx, idx);
    if (!ext) return;
    ext->transform     = tf;
    ext->has_transform = true;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_shadow(iui_ctx_t *ctx, iui_node_t node, iui_shadow_t shadow) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (!shadow.enabled) {
        iui_style_ext_t *ext = iui_node_style_ext_mut_if(ctx, idx);
        if (ext) ext->shadow = shadow;
    } else {
        iui_style_ext_t *ext = iui_node_style_ext_ensure(ctx, idx);
        if (ext) ext->shadow = shadow;
    }
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_backdrop_blur(iui_ctx_t *ctx, iui_node_t node, float blur_px) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    float b = blur_px > 0.0f ? blur_px : 0.0f;
    if (b <= 0.0f) {
        iui_style_ext_t *ext = iui_node_style_ext_mut_if(ctx, idx);
        if (ext) ext->backdrop_blur_px = 0.0f;
    } else {
        iui_style_ext_t *ext = iui_node_style_ext_ensure(ctx, idx);
        if (ext) ext->backdrop_blur_px = b;
    }
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_glass_crystal(iui_ctx_t *ctx, iui_node_t node, bool enabled, float bevel_px) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    float bv = bevel_px > 0.0f ? bevel_px : 0.0f;
    if (!enabled && bv <= 0.0f) {
        iui_style_ext_t *ext = iui_node_style_ext_mut_if(ctx, idx);
        if (ext) {
            ext->glass_crystal  = false;
            ext->glass_bevel_px = 0.0f;
        }
    } else {
        iui_style_ext_t *ext = iui_node_style_ext_ensure(ctx, idx);
        if (ext) {
            ext->glass_crystal  = enabled;
            ext->glass_bevel_px = bv;
        }
    }
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_z_index(iui_ctx_t *ctx, iui_node_t node, int16_t z) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (ctx->nodes.style_hot[idx].z_index == z) return;
    ctx->nodes.style_hot[idx].z_index = z;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_pointer_events(iui_ctx_t *ctx, iui_node_t node, iui_pointer_events_t pe) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.style_hot[idx].pointer_events = (uint8_t)pe;
}

void iui_node_set_scroll(iui_ctx_t *ctx, iui_node_t node, float sx, float sy) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    const iui_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    iui_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    bool pending_layout =
        ((ctx->nodes.dirty[idx] & (IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE)) != 0u) ||
        !lo->place_valid;
    if (pending_layout) {
        /* Avoid clamping against stale pre-layout content_w/content_h; iui_layout_node
         * will place children at this offset and clamp against freshly measured content. */
        float nx = (li->flags & IUI_LH_SCROLL_X) ? fmaxf(0.0f, sx) : 0.0f;
        float ny = (li->flags & IUI_LH_SCROLL_Y) ? fmaxf(0.0f, sy) : 0.0f;
        lo->scroll_target_x    = nx;
        lo->scroll_target_y    = ny;
        if (lo->scroll_anim_active) {
            lo->scroll_anim_active = false;
            if (ctx->active_scroll_anims > 0u) ctx->active_scroll_anims--;
        }
        if (fabsf(lo->scroll_x - nx) > 1e-4f || fabsf(lo->scroll_y - ny) > 1e-4f) {
            lo->scroll_x = nx;
            lo->scroll_y = ny;
            iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
        }
        return;
    }
    (void)iui_scroll_apply_offset(ctx, idx, sx, sy, true);
}

void iui_node_set_display(iui_ctx_t *ctx, iui_node_t node, iui_display_t display) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (ctx->nodes.layout_hot[idx].display == (uint8_t)display) return;
    ctx->nodes.layout_hot[idx].display = (uint8_t)display;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    if (display == IUI_DISPLAY_NONE && !iui_node_is_null(ctx->focus_node) &&
        !iui_node_is_effectively_visible(ctx, ctx->focus_node)) {
        iui_focus_clear(ctx);
    }
}

/* ==================== Content Setters ==================== */

static bool iui_node_set_text_buf(iui_ctx_t *ctx, uint32_t idx, const char *text, size_t len) {
    if (!text) len = 0u;
    iui_node_content_t *c = iui_node_content_mut_if(ctx, idx);
    if (!c && len == 0u) return false;
    if (!c) {
        c = iui_node_content_ensure(ctx, idx);
        if (!c) return false;
    }
    if (c->text && c->text_len == (uint32_t)len && (len == 0u || memcmp(c->text, text, len) == 0)) {
        return false;
    }
    if (len > (size_t)0x3FFFFFFEu) return false;
    if (len + 1u > c->text_cap) {
        uint32_t ncap = iui_next_cap_u32(c->text_cap, (uint32_t)(len + 1u), 32u, 0x40000000u);
        if (ncap == 0u) return false;
        char *nb = (char *)iui_mem_realloc(&ctx->alloc, c->text, ncap);
        if (!nb) return false;
        c->text     = nb;
        c->text_cap = ncap;
    }
    if (len > 0u) memcpy(c->text, text, len);
    c->text[len] = '\0';
    c->text_len  = (uint32_t)len;
    return true;
}

void iui_node_set_text_n(iui_ctx_t *ctx, iui_node_t node, const char *text, size_t len) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (!iui_node_set_text_buf(ctx, idx, text, len)) return;

    const iui_node_content_t *c  = iui_node_content_ro(ctx, idx);
    const iui_layout_hot_t   *li = &ctx->nodes.layout_hot[idx];
    const iui_layout_out_t   *lo = &ctx->nodes.layout_out[idx];
    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    if (c && c->fixed_box && lo->place_valid && fabsf(lo->place_rem_px - rem_px) < 0.01f &&
        lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        float pt = iui_len_resolve(iui_lh_len(li->pad_t, li->pad_t_u), lo->rect.h, rem_px, 0.0f);
        float pr = iui_len_resolve(iui_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
        float pb = iui_len_resolve(iui_lh_len(li->pad_b, li->pad_b_u), lo->rect.h, rem_px, 0.0f);
        float pl = iui_len_resolve(iui_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
        float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;
        float box_h = lo->rect.h > (pt + pb) ? (lo->rect.h - pt - pb) : 0.0f;
        iui_vec2_t ts = iui_layout_measure_text_node(ctx, idx, c->wrap ? box_w : 1e6f);
        if (ts.x <= box_w + 1.5f && ts.y <= box_h + 1.5f) {
            iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT | IUI_DIRTY_A11Y);
            return;
        }
    }
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT | IUI_DIRTY_A11Y);
}

void iui_node_set_text(iui_ctx_t *ctx, iui_node_t node, const char *text) {
    iui_node_set_text_n(ctx, node, text, text ? strlen(text) : 0u);
}

void iui_node_set_text_n_paint_only(iui_ctx_t *ctx, iui_node_t node, const char *text, size_t len) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (!iui_node_set_text_buf(ctx, idx, text, len)) return;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT | IUI_DIRTY_A11Y);
}

void iui_node_set_text_paint_only(iui_ctx_t *ctx, iui_node_t node, const char *text) {
    iui_node_set_text_n_paint_only(ctx, node, text, text ? strlen(text) : 0u);
}

void iui_node_set_text_fixed_box(iui_ctx_t *ctx, iui_node_t node, bool fixed_box) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (c) c->fixed_box = fixed_box;
}

const char *iui_node_get_text(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return "";
    const char *t = iui_node_text_ro(ctx, idx);
    return t ? t : "";
}

void iui_node_set_text_style(iui_ctx_t *ctx, iui_node_t node, iui_type_role_t role,
                             iui_color_tok_t fg_tok, iui_rgba_t fg_color, bool wrap) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    bool layout_changed = (c->type_role != role) || (c->wrap != wrap);
    c->type_role    = role;
    c->monospace    = iui_type_role_is_mono(role);
    c->fg_tok       = fg_tok;
    c->fg_color     = fg_color;
    c->has_fg_color = (fg_tok == IUI_TOK_NONE && fg_color.a > 0.0f);
    c->wrap         = wrap;
    iui_node_mark_dirty(ctx, node, layout_changed ? (uint8_t)(IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT)
                                                  : (uint8_t)IUI_DIRTY_PAINT);
}

void iui_node_set_fg_color(iui_ctx_t *ctx, iui_node_t node, iui_rgba_t color) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->has_fg_color && c->fg_tok == IUI_TOK_NONE && iui_rgba_eq(c->fg_color, color)) return;
    c->fg_tok       = IUI_TOK_NONE;
    c->fg_color     = color;
    c->has_fg_color = true;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_fg_tok(iui_ctx_t *ctx, iui_node_t node, iui_color_tok_t tok) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->fg_tok == tok && !c->has_fg_color) return;
    c->fg_tok       = tok;
    c->has_fg_color = false;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_text_align(iui_ctx_t *ctx, iui_node_t node, iui_text_align_t align) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    uint8_t a = (uint8_t)align;
    if (c->text_align != a) {
        c->text_align = a;
        iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
    }
}

void iui_node_set_text_overflow(iui_ctx_t *ctx, iui_node_t node, iui_text_overflow_t overflow) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    if (c->overflow != overflow) {
        c->overflow = overflow;
        if (overflow != IUI_TEXT_ELLIPSIS) c->is_truncated = false;
        iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    if (overflow == IUI_TEXT_ELLIPSIS && !c->ellipsis_tip_wired) {
        c->ellipsis_tip_wired = true;
        iui_ellipsis_wire_tooltip(ctx, node);
    }
}

bool iui_node_is_text_truncated(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return false;
    return iui_text_node_is_truncated(ctx, idx);
}

void iui_node_set_text_spans(iui_ctx_t *ctx, iui_node_t node, const iui_text_span_t *spans, uint32_t count) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (count > 0u && !spans) count = 0u;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    if (count > c->span_cap) {
        iui_text_span_t *ns = (iui_text_span_t *)iui_mem_realloc(&ctx->alloc, c->spans,
                                                                 (size_t)count * sizeof(iui_text_span_t));
        if (!ns) return;
        c->spans    = ns;
        c->span_cap = count;
    }
    if (count > 0u) memcpy(c->spans, spans, (size_t)count * sizeof(iui_text_span_t));
    c->span_count = count;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_span_click(iui_ctx_t *ctx, iui_node_t node, iui_span_click_fn fn, void *ud) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = fn ? iui_node_content_ensure(ctx, idx) : iui_node_content_mut_if(ctx, idx);
    if (!c) return;
    c->span_click_fn = fn;
    c->span_click_ud = ud;
}

void iui_node_set_text_selectable(iui_ctx_t *ctx, iui_node_t node, bool selectable) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (c) {
        c->selectable     = selectable;
        c->non_selectable = !selectable;
        if (!selectable) {
            c->sel_anchor = 0u;
            c->sel_cursor = 0u;
        }
    }
    ctx->nodes.style_hot[idx].cursor = (uint8_t)(selectable ? IUI_CURSOR_TEXT : IUI_CURSOR_INHERIT);
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_text_selection(iui_ctx_t *ctx, iui_node_t node, uint32_t start, uint32_t end) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_mut_if(ctx, idx);
    if (!c) return;
    if (start > c->text_len) start = c->text_len;
    if (end   > c->text_len) end   = c->text_len;
    if (c->sel_anchor == start && c->sel_cursor == end) return;
    c->sel_anchor = start;
    c->sel_cursor = end;
    if (start != end) ctx->active_text_sel_node = node;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

bool iui_node_get_text_selection(const iui_ctx_t *ctx, iui_node_t node, uint32_t *out_lo, uint32_t *out_hi) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) {
        if (out_lo) *out_lo = 0u;
        if (out_hi) *out_hi = 0u;
        return false;
    }
    const iui_node_content_t *c = iui_node_content_ro(ctx, idx);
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

bool iui_node_get_selected_text(const iui_ctx_t *ctx, iui_node_t node, iui_str_buf_t *out) {
    if (!out) return false;
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return false;
    uint32_t lo = 0u, hi = 0u;
    if (!iui_node_get_text_selection(ctx, node, &lo, &hi)) {
        iui_str_buf_clear(out);
        return false;
    }
    const iui_node_content_t *c = iui_node_content_ro(ctx, idx);
    if (!c || !c->text) return false;
    return iui_str_buf_set(out, c->text + lo, (size_t)(hi - lo));
}

void iui_node_set_icon(iui_ctx_t *ctx, iui_node_t node, iui_icon_t icon, float size_rem,
                       iui_color_tok_t fg_tok, iui_rgba_t fg_color) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    float new_sz = size_rem > 0.0f ? size_rem : 1.15f;
    bool size_changed = (c->icon_size_rem <= 0.0f) || (fabsf(c->icon_size_rem - new_sz) > 1e-4f);
    c->icon          = icon;
    c->icon_size_rem = new_sz;
    c->fg_tok        = fg_tok;
    c->fg_color      = fg_color;
    c->has_fg_color  = (fg_tok == IUI_TOK_NONE && fg_color.a > 0.0f);
    c->vec_path_gen++;
    c->vec_cache_valid = false;
    iui_node_mark_dirty(ctx, node, size_changed ? (uint8_t)(IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT)
                                                : (uint8_t)IUI_DIRTY_PAINT);
}

void iui_node_set_image(iui_ctx_t *ctx, iui_node_t node, uint32_t image_id,
                        iui_rgba_t tint, iui_image_fit_t fit, bool explicit_dimmed) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    c->image_id     = image_id;
    c->image_tint   = (tint.a > 0.0f || tint.r > 0.0f || tint.g > 0.0f || tint.b > 0.0f)
                    ? tint : iui_rgba(1.0f, 1.0f, 1.0f, 1.0f);
    c->image_fit    = fit;
    c->image_dimmed = explicit_dimmed;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_vector(iui_ctx_t *ctx, iui_node_t node, const iui_path_cmd_t *cmds, uint32_t count,
                         iui_rgba_t fill, iui_rgba_t stroke, float stroke_w) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (count > 0u && !cmds) count = 0u;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    if (count > c->path_cap) {
        iui_path_cmd_t *np = (iui_path_cmd_t *)iui_mem_realloc(&ctx->alloc, c->path_cmds,
                                                               (size_t)count * sizeof(iui_path_cmd_t));
        if (!np) return;
        c->path_cmds = np;
        c->path_cap  = count;
    }
    if (count > 0u) memcpy(c->path_cmds, cmds, (size_t)count * sizeof(iui_path_cmd_t));
    c->path_count      = count;
    c->vec_fill        = fill;
    c->vec_stroke      = stroke;
    c->vec_stroke_w    = stroke_w;
    c->vec_path_gen++;
    c->vec_cache_valid = false;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_vector_viewbox(iui_ctx_t *ctx, iui_node_t node, float vb_w, float vb_h) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = iui_node_content_ensure(ctx, idx);
    if (!c) return;
    float nw = vb_w > 0.0f ? vb_w : 0.0f;
    float nh = vb_h > 0.0f ? vb_h : 0.0f;
    if (fabsf(c->vec_viewbox_w - nw) > 1e-4f || fabsf(c->vec_viewbox_h - nh) > 1e-4f) {
        c->vec_cache_valid = false;
    }
    c->vec_viewbox_w = nw;
    c->vec_viewbox_h = nh;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

/* ==================== CSS Grid Track String Parser ==================== */

static const char *iui_skip_ws(const char *p) {
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

static bool iui_parse_float_unit(const char **pp, iui_track_kind_t *out_kind, float *out_val) {
    const char *p = iui_skip_ws(*pp);
    if (strncmp(p, "auto", 4) == 0 && !isalnum((unsigned char)p[4])) {
        *out_kind = IUI_TRACK_AUTO;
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
        *out_kind = IUI_TRACK_REM; p += 3;
    } else if (strncmp(p, "px", 2) == 0) {
        *out_kind = IUI_TRACK_PX; p += 2;
    } else if (strncmp(p, "fr", 2) == 0) {
        *out_kind = IUI_TRACK_FR; p += 2;
    } else if (*p == '%') {
        *out_kind = IUI_TRACK_PCT; p += 1;
    } else {
        *out_kind = IUI_TRACK_PX;
    }
    *out_val = v;
    *pp = p;
    return true;
}

static bool iui_parse_single_track(const char **pp, iui_grid_track_t *out) {
    const char *p = iui_skip_ws(*pp);
    memset(out, 0, sizeof(*out));
    if (strncmp(p, "minmax(", 7) == 0) {
        p += 7;
        iui_track_kind_t k1, k2;
        float v1, v2;
        if (!iui_parse_float_unit(&p, &k1, &v1)) return false;
        p = iui_skip_ws(p);
        if (*p == ',') p++;
        if (!iui_parse_float_unit(&p, &k2, &v2)) return false;
        p = iui_skip_ws(p);
        if (*p == ')') p++;
        out->kind     = IUI_TRACK_MINMAX;
        out->min_kind = k1;
        out->min_val  = v1;
        out->max_kind = k2;
        out->max_val  = v2;
        *pp = p;
        return true;
    }
    iui_track_kind_t k;
    float v;
    if (!iui_parse_float_unit(&p, &k, &v)) return false;
    out->kind = k;
    out->val  = v;
    *pp = p;
    return true;
}

bool iui_grid_parse_tracks(const char *spec, iui_grid_track_t *out_tracks, uint8_t *out_count,
                           bool *out_auto_fit, iui_grid_track_t *out_auto_fit_track) {
    if (out_count) *out_count = 0u;
    if (out_auto_fit) *out_auto_fit = false;
    if (!spec || !*spec) return false;

    const char *p = spec;
    uint8_t cnt = 0u;
    while (*(p = iui_skip_ws(p))) {
        if (strncmp(p, "repeat(", 7) == 0) {
            p = iui_skip_ws(p + 7);
            if (strncmp(p, "auto-fit", 8) == 0 || strncmp(p, "auto-fill", 9) == 0) {
                p += (p[5] == 'f' && p[6] == 'i' && p[7] == 't') ? 8 : 9;
                p = iui_skip_ws(p);
                if (*p == ',') p++;
                iui_grid_track_t tr;
                if (!iui_parse_single_track(&p, &tr)) return false;
                p = iui_skip_ws(p);
                if (*p == ')') p++;
                if (out_auto_fit) *out_auto_fit = true;
                if (out_auto_fit_track) *out_auto_fit_track = tr;
                return true;
            } else {
                int reps = 0;
                while (isdigit((unsigned char)*p)) { reps = reps * 10 + (*p - '0'); p++; }
                p = iui_skip_ws(p);
                if (*p == ',') p++;
                iui_grid_track_t tr;
                if (!iui_parse_single_track(&p, &tr)) return false;
                p = iui_skip_ws(p);
                if (*p == ')') p++;
                for (int r = 0; r < reps && cnt < IUI_GRID_MAX_TRACKS; r++) {
                    if (out_tracks) out_tracks[cnt] = tr;
                    cnt++;
                }
            }
        } else {
            iui_grid_track_t tr;
            if (!iui_parse_single_track(&p, &tr)) break;
            if (cnt < IUI_GRID_MAX_TRACKS) {
                if (out_tracks) out_tracks[cnt] = tr;
                cnt++;
            }
        }
    }
    if (out_count) *out_count = cnt;
    return cnt > 0u;
}
