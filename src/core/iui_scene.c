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

static bool iui_nodes_grow(iui_ctx_t *ctx, uint32_t min_cap) {
    iui_nodes_soa_t *n = &ctx->nodes;
    if (min_cap <= n->cap) return true;
    uint32_t ncap = n->cap ? n->cap : 256u;
    while (ncap < min_cap) {
        if (ncap >= IUI_HANDLE_MAX_SLOTS / 2u) { ncap = IUI_HANDLE_MAX_SLOTS; break; }
        ncap *= 2u;
    }
    if (ncap > IUI_HANDLE_MAX_SLOTS) return false;

    const iui_alloc_t *a = &ctx->alloc;
    uint32_t ocap = n->cap;
    IUI_GROW_ARRAY(a, n->parent,       ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->first_child,  ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->last_child,   ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->prev_sib,     ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->next_sib,     ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->child_count,  ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->scope,        ocap, ncap, iui_scope_t);
    IUI_GROW_ARRAY(a, n->scope_prev,   ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->scope_next,   ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->owned_scope,  ocap, ncap, iui_scope_t);
    IUI_GROW_ARRAY(a, n->generation,   ocap, ncap, uint16_t);
    IUI_GROW_ARRAY(a, n->alive,        ocap, ncap, uint8_t);
    IUI_GROW_ARRAY(a, n->dirty,        ocap, ncap, uint8_t);
    IUI_GROW_ARRAY(a, n->window_idx,   ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->kind,         ocap, ncap, iui_node_kind_t);
    IUI_GROW_ARRAY(a, n->user_id,      ocap, ncap, uint64_t);
    IUI_GROW_ARRAY(a, n->layout_in,    ocap, ncap, iui_layout_in_t);
    IUI_GROW_ARRAY(a, n->layout_out,   ocap, ncap, iui_layout_out_t);
    IUI_GROW_ARRAY(a, n->style,        ocap, ncap, iui_style_t);
    IUI_GROW_ARRAY(a, n->content,      ocap, ncap, iui_node_content_t);
    IUI_GROW_ARRAY(a, n->a11y,         ocap, ncap, iui_node_a11y_t);
    IUI_GROW_ARRAY(a, n->ev_head,      ocap, ncap, uint32_t);
    IUI_GROW_ARRAY(a, n->draggable,    ocap, ncap, uint8_t);
    IUI_GROW_ARRAY(a, n->drag_type,    ocap, ncap, uint64_t);
    IUI_GROW_ARRAY(a, n->drag_payload, ocap, ncap, void *);

    for (uint32_t i = ocap; i < ncap; i++) {
        n->generation[i]  = 1u;
        n->parent[i]      = IUI_INVALID_IDX;
        n->first_child[i] = IUI_INVALID_IDX;
        n->last_child[i]  = IUI_INVALID_IDX;
        n->prev_sib[i]    = IUI_INVALID_IDX;
        n->next_sib[i]    = IUI_INVALID_IDX;
        n->scope_prev[i]  = IUI_INVALID_IDX;
        n->scope_next[i]  = IUI_INVALID_IDX;
        n->window_idx[i]  = IUI_INVALID_IDX;
        n->ev_head[i]     = IUI_INVALID_IDX;
    }
    n->cap = ncap;
    return true;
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

    /* Free any remaining per-node heap payloads */
    for (uint32_t i = 0; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        iui_node_content_t *c = &ctx->nodes.content[i];
        iui_mem_free(&a, c->text);
        iui_mem_free(&a, c->spans);
        iui_mem_free(&a, c->path_cmds);
        iui_a11y_free_node_strings(ctx, i);
    }

    for (uint32_t i = 0; i < ctx->wins.count; i++) {
        iui_mem_free(&a, ctx->wins.title[i]);
    }

    iui_doc_shutdown_ctx(ctx);
    iui_str_buf_free(&ctx->clipboard_buf);
    iui_signal_shutdown_ctx(ctx);
    iui_async_shutdown_ctx(ctx);
    iui_anim_shutdown_ctx(ctx);
    iui_event_shutdown_ctx(ctx);
    iui_a11y_shutdown_ctx(ctx);
    iui_trace_shutdown_ctx(ctx);

    iui_mem_free(&a, ctx->nodes.free_stack);
    iui_mem_free(&a, ctx->nodes.parent);
    iui_mem_free(&a, ctx->nodes.first_child);
    iui_mem_free(&a, ctx->nodes.last_child);
    iui_mem_free(&a, ctx->nodes.prev_sib);
    iui_mem_free(&a, ctx->nodes.next_sib);
    iui_mem_free(&a, ctx->nodes.child_count);
    iui_mem_free(&a, ctx->nodes.scope);
    iui_mem_free(&a, ctx->nodes.scope_prev);
    iui_mem_free(&a, ctx->nodes.scope_next);
    iui_mem_free(&a, ctx->nodes.owned_scope);
    iui_mem_free(&a, ctx->nodes.generation);
    iui_mem_free(&a, ctx->nodes.alive);
    iui_mem_free(&a, ctx->nodes.dirty);
    iui_mem_free(&a, ctx->nodes.window_idx);
    iui_mem_free(&a, ctx->nodes.kind);
    iui_mem_free(&a, ctx->nodes.user_id);
    iui_mem_free(&a, ctx->nodes.layout_in);
    iui_mem_free(&a, ctx->nodes.layout_out);
    iui_mem_free(&a, ctx->nodes.style);
    iui_mem_free(&a, ctx->nodes.content);
    iui_mem_free(&a, ctx->nodes.a11y);
    iui_mem_free(&a, ctx->nodes.ev_head);
    iui_mem_free(&a, ctx->nodes.draggable);
    iui_mem_free(&a, ctx->nodes.drag_type);
    iui_mem_free(&a, ctx->nodes.drag_payload);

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

static bool iui_url_is_safe_http(const char *url) {
    if (!url) return false;
    size_t scheme_len = 0u;
    if (strncmp(url, "https://", 8u) == 0)      scheme_len = 8u;
    else if (strncmp(url, "http://", 7u) == 0)  scheme_len = 7u;
    else return false;

    size_t len = strlen(url);
    if (len <= scheme_len || len > 2048u) return false;
    /* Host must start with a valid non-slash, non-whitespace character */
    unsigned char h0 = (unsigned char)url[scheme_len];
    if (h0 <= 0x20u || h0 == '/' || h0 == '?' || h0 == '#') return false;

    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)url[i];
        if (c <= 0x20u || c >= 0x7Fu) return false;
        if (c == '"' || c == '\'' || c == '`' || c == '\\' || c == '<' || c == '>') return false;
    }
    return true;
}

bool iui_open_url(iui_ctx_t *ctx, const char *url) {
    if (!iui_url_is_safe_http(url)) return false;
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
    ctx->nodes.window_idx[ridx] = idx;
    ctx->nodes.layout_in[ridx].width  = iui_px(w);
    ctx->nodes.layout_in[ridx].height = iui_px(h);
    ctx->nodes.a11y[ridx].role = IUI_A11Y_ROLE_WINDOW;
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

    iui_scope_t svc_sc = ctx->wins.svc_scope[idx];
    ctx->wins.svc_scope[idx]     = IUI_SCOPE_NULL;
    ctx->wins.svc_toasts[idx]    = NULL;
    ctx->wins.svc_tooltips[idx]  = NULL;
    ctx->wins.svc_palette[idx]   = NULL;
    ctx->wins.svc_menu[idx]      = NULL;
    ctx->wins.svc_hints[idx]     = NULL;
    ctx->wins.svc_inspector[idx] = NULL;
    ctx->wins.size_sig[idx]      = IUI_SIG_NULL;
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

void iui_win_resize(iui_ctx_t *ctx, iui_win_t win, float w, float h, float dpi_scale) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return;
    float old_w = ctx->wins.w[idx];
    float old_h = ctx->wins.h[idx];
    if (w > 0.0f) ctx->wins.w[idx] = w;
    if (h > 0.0f) ctx->wins.h[idx] = h;
    if (dpi_scale > 0.0f) ctx->wins.dpi_scale[idx] = dpi_scale;
    uint32_t ridx = 0u;
    if (iui_node_resolve(ctx, ctx->wins.root[idx], &ridx)) {
        ctx->nodes.layout_in[ridx].width  = iui_px(ctx->wins.w[idx]);
        ctx->nodes.layout_in[ridx].height = iui_px(ctx->wins.h[idx]);
        iui_node_mark_dirty(ctx, ctx->wins.root[idx], IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    }
    if ((fabsf(ctx->wins.w[idx] - old_w) > 0.5f || fabsf(ctx->wins.h[idx] - old_h) > 0.5f) &&
        !iui_sig_is_null(ctx->wins.size_sig[idx])) {
        iui_sig_set_i32(ctx, ctx->wins.size_sig[idx],
                        iui_sig_get_i32(ctx, ctx->wins.size_sig[idx]) + 1);
    }
}

iui_sig_t iui_win_size_signal(const iui_ctx_t *ctx, iui_win_t win) {
    uint32_t idx = 0u;
    if (!iui_win_resolve(ctx, win, &idx)) return IUI_SIG_NULL;
    return ctx->wins.size_sig[idx];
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

static void iui_propagate_window_idx(iui_ctx_t *ctx, uint32_t root_idx, uint32_t win_idx) {
    if (win_idx == IUI_INVALID_IDX) return;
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

    n->alive[idx]       = 1u;
    n->parent[idx]      = IUI_INVALID_IDX;
    n->first_child[idx] = IUI_INVALID_IDX;
    n->last_child[idx]  = IUI_INVALID_IDX;
    n->prev_sib[idx]    = IUI_INVALID_IDX;
    n->next_sib[idx]    = IUI_INVALID_IDX;
    n->child_count[idx] = 0u;
    n->scope[idx]       = IUI_SCOPE_NULL;
    n->scope_prev[idx]  = IUI_INVALID_IDX;
    n->scope_next[idx]  = IUI_INVALID_IDX;
    n->owned_scope[idx] = IUI_SCOPE_NULL;
    n->dirty[idx]       = (uint8_t)(IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    n->window_idx[idx]  = IUI_INVALID_IDX;
    n->kind[idx]        = kind;
    n->user_id[idx]     = 0u;

    n->layout_in[idx]   = iui_layout_in_default();
    memset(&n->layout_out[idx], 0, sizeof(iui_layout_out_t));
    n->style[idx]       = iui_style_default();
    memset(&n->content[idx], 0, sizeof(iui_node_content_t));
    n->content[idx].fg_tok     = IUI_TOK_FG_PRIMARY;
    n->content[idx].image_tint = iui_rgba(1.0f, 1.0f, 1.0f, 1.0f);
    memset(&n->a11y[idx], 0, sizeof(iui_node_a11y_t));
    if (kind == IUI_NODE_TEXT) n->a11y[idx].role = IUI_A11Y_ROLE_TEXT;
    else if (kind == IUI_NODE_IMAGE) n->a11y[idx].role = IUI_A11Y_ROLE_IMAGE;

    n->ev_head[idx]      = IUI_INVALID_IDX;
    n->draggable[idx]    = 0u;
    n->drag_type[idx]    = 0u;
    n->drag_payload[idx] = NULL;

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
        /* Paint-only propagation: NEVER touches IUI_DIRTY_LAYOUT or IUI_DIRTY_SUBTREE! */
        uint32_t p = n->parent[idx];
        while (p != IUI_INVALID_IDX && n->alive[p]) {
            if (n->dirty[p] & IUI_DIRTY_PAINT_SUBTREE) break;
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

    if (n->window_idx[pidx] != IUI_INVALID_IDX) {
        iui_propagate_window_idx(ctx, cidx, n->window_idx[pidx]);
    }
    iui_node_mark_dirty(ctx, child, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    iui_node_mark_dirty(ctx, parent, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
    if (n->a11y[cidx].role != IUI_A11Y_ROLE_NONE) {
        iui_a11y_push_change(ctx, IUI_A11Y_CHG_CREATED, child, parent,
                             n->a11y[cidx].role, n->a11y[cidx].states);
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

    if (n->window_idx[pidx] != IUI_INVALID_IDX) {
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
                          ? iui_node_from_idx(ctx, n->parent[idx]) : IUI_NODE_NULL;
        iui_scope_t owned = n->owned_scope[idx];
        iui_a11y_role_t role = n->a11y[idx].role;

        /* Mark dead & bump generation FIRST to prevent re-entrant double teardown */
        n->alive[idx]       = 0u;
        n->generation[idx]  = iui_gen_next(n->generation[idx]);
        n->owned_scope[idx] = IUI_SCOPE_NULL;
        if (n->alive_count > 0u) n->alive_count--;

        iui_signal_unregister_node(ctx, idx);
        iui_event_on_node_destroyed(ctx, idx, h);
        iui_anim_cancel_for_node(ctx, h);

        if (role != IUI_A11Y_ROLE_NONE) {
            iui_a11y_push_change(ctx, IUI_A11Y_CHG_REMOVED, h, par_h, role, 0u);
        }
        iui_a11y_free_node_strings(ctx, idx);

        iui_mem_free(a, n->content[idx].text);
        iui_mem_free(a, n->content[idx].spans);
        iui_mem_free(a, n->content[idx].path_cmds);
        memset(&n->content[idx], 0, sizeof(iui_node_content_t));

        n->parent[idx]      = IUI_INVALID_IDX;
        n->first_child[idx] = IUI_INVALID_IDX;
        n->last_child[idx]  = IUI_INVALID_IDX;
        n->prev_sib[idx]    = IUI_INVALID_IDX;
        n->next_sib[idx]    = IUI_INVALID_IDX;
        n->child_count[idx] = 0u;
        n->window_idx[idx]  = IUI_INVALID_IDX;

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
    return ctx->nodes.kind[idx];
}

iui_win_t iui_node_window(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return IUI_WIN_NULL;
    uint32_t widx = ctx->nodes.window_idx[idx];
    if (widx >= ctx->wins.count || !ctx->wins.alive[widx]) return IUI_WIN_NULL;
    iui_win_t w = { iui_handle_make(widx, ctx->wins.generation[widx]) };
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
    ctx->nodes.user_id[idx] = user_id;
}

uint64_t iui_node_user_id(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return 0u;
    return ctx->nodes.user_id[idx];
}

void iui_node_set_layout(iui_ctx_t *ctx, iui_node_t node, const iui_layout_in_t *in) {
    uint32_t idx = 0u;
    if (!in || !iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.layout_in[idx] = *in;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
}

const iui_layout_in_t *iui_node_get_layout(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return NULL;
    return &ctx->nodes.layout_in[idx];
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
    ctx->nodes.style[idx] = *style;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

const iui_style_t *iui_node_get_style(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return NULL;
    return &ctx->nodes.style[idx];
}

void iui_node_set_bg_color(iui_ctx_t *ctx, iui_node_t node, iui_rgba_t color) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_style_t *st = &ctx->nodes.style[idx];
    if (st->bg_kind == IUI_BG_SOLID && st->bg_tok == IUI_TOK_NONE && iui_rgba_eq(st->bg_color, color)) return;
    st->bg_kind  = IUI_BG_SOLID;
    st->bg_tok   = IUI_TOK_NONE;
    st->bg_color = color;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_bg_tok(iui_ctx_t *ctx, iui_node_t node, iui_color_tok_t tok) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_style_t *st = &ctx->nodes.style[idx];
    st->bg_kind = (tok == IUI_TOK_NONE) ? IUI_BG_NONE : IUI_BG_SOLID;
    st->bg_tok  = tok;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_opacity(iui_ctx_t *ctx, iui_node_t node, float opacity) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    opacity = iui_clampf(opacity, 0.0f, 1.0f);
    if (fabsf(ctx->nodes.style[idx].opacity - opacity) < 1e-5f) return;
    ctx->nodes.style[idx].opacity = opacity;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_transform(iui_ctx_t *ctx, iui_node_t node, iui_affine2d_t tf) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.style[idx].transform     = tf;
    ctx->nodes.style[idx].has_transform = true;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_shadow(iui_ctx_t *ctx, iui_node_t node, iui_shadow_t shadow) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.style[idx].shadow = shadow;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_backdrop_blur(iui_ctx_t *ctx, iui_node_t node, float blur_px) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.style[idx].backdrop_blur_px = blur_px > 0.0f ? blur_px : 0.0f;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_z_index(iui_ctx_t *ctx, iui_node_t node, int16_t z) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (ctx->nodes.style[idx].z_index == z) return;
    ctx->nodes.style[idx].z_index = z;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_pointer_events(iui_ctx_t *ctx, iui_node_t node, iui_pointer_events_t pe) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.style[idx].pointer_events = pe;
}

void iui_node_set_scroll(iui_ctx_t *ctx, iui_node_t node, float sx, float sy) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    (void)iui_scroll_apply_offset(ctx, idx, sx, sy, true);
}

void iui_node_set_display(iui_ctx_t *ctx, iui_node_t node, iui_display_t display) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    if (ctx->nodes.layout_in[idx].display == display) return;
    ctx->nodes.layout_in[idx].display = display;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT);
}

/* ==================== Content Setters ==================== */

static bool iui_node_set_text_buf(iui_ctx_t *ctx, uint32_t idx, const char *text, size_t len) {
    iui_node_content_t *c = &ctx->nodes.content[idx];
    if (!text) len = 0u;
    if (c->text && c->text_len == (uint32_t)len && (len == 0u || memcmp(c->text, text, len) == 0)) {
        return false;
    }
    if (len + 1u > c->text_cap) {
        uint32_t ncap = c->text_cap ? c->text_cap : 32u;
        while ((size_t)ncap < len + 1u) ncap *= 2u;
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

    const iui_node_content_t *c  = &ctx->nodes.content[idx];
    const iui_layout_in_t    *li = &ctx->nodes.layout_in[idx];
    const iui_layout_out_t   *lo = &ctx->nodes.layout_out[idx];
    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    if (c->fixed_box && lo->place_valid && fabsf(lo->place_rem_px - rem_px) < 0.01f &&
        lo->rect.w > 0.5f && lo->rect.h > 0.5f) {
        float pt = iui_len_resolve(li->pad.top,    lo->rect.h, rem_px, 0.0f);
        float pr = iui_len_resolve(li->pad.right,  lo->rect.w, rem_px, 0.0f);
        float pb = iui_len_resolve(li->pad.bottom, lo->rect.h, rem_px, 0.0f);
        float pl = iui_len_resolve(li->pad.left,   lo->rect.w, rem_px, 0.0f);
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
    ctx->nodes.content[idx].fixed_box = fixed_box;
}

const char *iui_node_get_text(const iui_ctx_t *ctx, iui_node_t node) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return "";
    return ctx->nodes.content[idx].text ? ctx->nodes.content[idx].text : "";
}

void iui_node_set_text_style(iui_ctx_t *ctx, iui_node_t node, iui_type_role_t role,
                             iui_color_tok_t fg_tok, iui_rgba_t fg_color, bool wrap) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = &ctx->nodes.content[idx];
    bool layout_changed = (c->type_role != role) || (c->wrap != wrap);
    c->type_role    = role;
    c->monospace    = (role == IUI_TYPE_CODE);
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
    iui_node_content_t *c = &ctx->nodes.content[idx];
    if (c->has_fg_color && c->fg_tok == IUI_TOK_NONE && iui_rgba_eq(c->fg_color, color)) return;
    c->fg_tok       = IUI_TOK_NONE;
    c->fg_color     = color;
    c->has_fg_color = true;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_fg_tok(iui_ctx_t *ctx, iui_node_t node, iui_color_tok_t tok) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = &ctx->nodes.content[idx];
    if (c->fg_tok == tok && !c->has_fg_color) return;
    c->fg_tok       = tok;
    c->has_fg_color = false;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_text_overflow(iui_ctx_t *ctx, iui_node_t node, iui_text_overflow_t overflow) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = &ctx->nodes.content[idx];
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
    iui_node_content_t *c = &ctx->nodes.content[idx];
    if (count > c->span_cap) {
        iui_text_span_t *ns = (iui_text_span_t *)iui_mem_realloc(&ctx->alloc, c->spans,
                                                                 (size_t)count * sizeof(iui_text_span_t));
        if (!ns) return;
        c->spans    = ns;
        c->span_cap = count;
    }
    if (count > 0u && spans) memcpy(c->spans, spans, (size_t)count * sizeof(iui_text_span_t));
    c->span_count = count;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_span_click(iui_ctx_t *ctx, iui_node_t node, iui_span_click_fn fn, void *ud) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.content[idx].span_click_fn = fn;
    ctx->nodes.content[idx].span_click_ud = ud;
}

void iui_node_set_text_selectable(iui_ctx_t *ctx, iui_node_t node, bool selectable) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    ctx->nodes.content[idx].selectable = selectable;
    ctx->nodes.style[idx].cursor = selectable ? IUI_CURSOR_TEXT : IUI_CURSOR_INHERIT;
    if (!selectable) {
        ctx->nodes.content[idx].sel_anchor = 0u;
        ctx->nodes.content[idx].sel_cursor = 0u;
    }
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_text_selection(iui_ctx_t *ctx, iui_node_t node, uint32_t start, uint32_t end) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = &ctx->nodes.content[idx];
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
    const iui_node_content_t *c = &ctx->nodes.content[idx];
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
    const iui_node_content_t *c = &ctx->nodes.content[idx];
    if (!c->text) return false;
    return iui_str_buf_set(out, c->text + lo, (size_t)(hi - lo));
}

void iui_node_set_icon(iui_ctx_t *ctx, iui_node_t node, iui_icon_t icon, float size_rem,
                       iui_color_tok_t fg_tok, iui_rgba_t fg_color) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = &ctx->nodes.content[idx];
    float new_sz = size_rem > 0.0f ? size_rem : 1.15f;
    bool size_changed = (c->icon_size_rem <= 0.0f) || (fabsf(c->icon_size_rem - new_sz) > 1e-4f);
    c->icon          = icon;
    c->icon_size_rem = new_sz;
    c->fg_tok        = fg_tok;
    c->fg_color      = fg_color;
    c->has_fg_color  = (fg_tok == IUI_TOK_NONE && fg_color.a > 0.0f);
    iui_node_mark_dirty(ctx, node, size_changed ? (uint8_t)(IUI_DIRTY_LAYOUT | IUI_DIRTY_PAINT)
                                                : (uint8_t)IUI_DIRTY_PAINT);
}

void iui_node_set_image(iui_ctx_t *ctx, iui_node_t node, uint32_t image_id,
                        iui_rgba_t tint, iui_image_fit_t fit, bool explicit_dimmed) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = &ctx->nodes.content[idx];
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
    iui_node_content_t *c = &ctx->nodes.content[idx];
    if (count > c->path_cap) {
        iui_path_cmd_t *np = (iui_path_cmd_t *)iui_mem_realloc(&ctx->alloc, c->path_cmds,
                                                               (size_t)count * sizeof(iui_path_cmd_t));
        if (!np) return;
        c->path_cmds = np;
        c->path_cap  = count;
    }
    if (count > 0u && cmds) memcpy(c->path_cmds, cmds, (size_t)count * sizeof(iui_path_cmd_t));
    c->path_count   = count;
    c->vec_fill     = fill;
    c->vec_stroke   = stroke;
    c->vec_stroke_w = stroke_w;
    iui_node_mark_dirty(ctx, node, IUI_DIRTY_PAINT);
}

void iui_node_set_vector_viewbox(iui_ctx_t *ctx, iui_node_t node, float vb_w, float vb_h) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return;
    iui_node_content_t *c = &ctx->nodes.content[idx];
    c->vec_viewbox_w = vb_w > 0.0f ? vb_w : 0.0f;
    c->vec_viewbox_h = vb_h > 0.0f ? vb_h : 0.0f;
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
