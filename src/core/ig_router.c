#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define IG_ROUTER_MAX_PARAMS   8u
#define IG_ROUTER_MAX_HIST     64u
#define IG_ROUTER_MAX_ANCHORS  64u
#define IG_ROUTER_MAX_CHUNKS   32u
#define IG_ROUTER_PATH_CAP     256u
#define IG_ROUTER_ANCHOR_CAP   96u
#define IG_ROUTER_NAME_CAP     64u
#define IG_ROUTER_VAL_CAP      128u

typedef struct {
    char name[IG_ROUTER_NAME_CAP];
    char value[IG_ROUTER_VAL_CAP];
} ig_router_param_t;

typedef struct {
    char       *path;
    char       *title;
    ig_mount_fn mount;
    void       *ud;
    char       *chunk;
    char       *chunk_entry;
    bool        reuse;
} ig_router_route_rec_t;

typedef struct {
    char  path[IG_ROUTER_PATH_CAP];
    char  anchor[IG_ROUTER_ANCHOR_CAP];
    float scroll_x;
    float scroll_y;
} ig_router_hist_entry_t;

typedef struct {
    char      name[IG_ROUTER_ANCHOR_CAP];
    ig_node_t node;
} ig_router_anchor_rec_t;

typedef struct {
    char        name[IG_ROUTER_NAME_CAP];
    char        entry[96];
    ig_mount_fn entry_fn;
} ig_router_chunk_cache_t;

typedef struct {
    ig_alloc_t             alloc;
    ig_ctx_t              *ctx;
    ig_win_t               win;
    ig_node_t              outlet;
    ig_scope_t             owner_scope;
    ig_scope_t             route_scope;

    ig_route_mode_t        mode;
    ig_router_route_rec_t *routes;
    uint32_t               route_count;
    ig_mount_fn            fallback;
    void                  *fallback_ud;
    ig_mount_fn            loading;
    void                  *loading_ud;
    void                 (*on_change)(ig_ctx_t *ctx, const char *path, void *ud);
    void                  *on_change_ud;

    char                   cur_path[IG_ROUTER_PATH_CAP];
    char                   cur_anchor[IG_ROUTER_ANCHOR_CAP];
    char                   cur_title[IG_ROUTER_PATH_CAP];
    ig_router_param_t      params[IG_ROUTER_MAX_PARAMS];
    uint32_t               param_count;
    int32_t                active_route_idx; /* -1 = fallback, -2 = none yet */

    ig_sig_t               path_sig;
    ig_sig_t               can_back_sig;
    ig_sig_t               can_forward_sig;

    ig_router_hist_entry_t hist[IG_ROUTER_MAX_HIST];
    uint32_t               hist_count;
    int32_t                hist_cursor;

    ig_router_anchor_rec_t anchors[IG_ROUTER_MAX_ANCHORS];
    uint32_t               anchor_count;

    ig_router_chunk_cache_t chunk_cache[IG_ROUTER_MAX_CHUNKS];
    uint32_t                chunk_cache_count;
    char                    waiting_chunk[IG_ROUTER_NAME_CAP];
    char                    waiting_entry[96];
    int32_t                 waiting_route_idx;
    bool                    waiting_restore_scroll;
    float                   waiting_scroll_x;
    float                   waiting_scroll_y;
    bool                    last_chunk_failed;

    bool                    pending_scroll_restore;
    float                   pending_scroll_x;
    float                   pending_scroll_y;
    bool                    pending_anchor_scroll;
    char                    pending_anchor[IG_ROUTER_ANCHOR_CAP];
    bool                    nav_in_progress;
    bool                    destroyed;

    bool                    pending_nav;
    bool                    pending_nav_push;
    bool                    pending_nav_replace;
    char                    pending_nav_path[IG_ROUTER_PATH_CAP + IG_ROUTER_ANCHOR_CAP + 4u];
} ig_router_rt_t;

typedef struct {
    ig_ctx_t *ctx;
    char      path[IG_ROUTER_PATH_CAP];
} ig_router_prefetch_ud_t;

/* ==================== Path Normalization & Pattern Matching ==================== */

static void ig_router_split_raw(const char *raw, char *out_path, size_t path_cap,
                                char *out_anchor, size_t anchor_cap) {
    if (out_path && path_cap > 0u) out_path[0] = '\0';
    if (out_anchor && anchor_cap > 0u) out_anchor[0] = '\0';
    if (!raw) raw = "/";

    while (*raw == ' ' || *raw == '\t') raw++;
    /* Strip leading '#' for hash URLs like "#/docs/layout#grid" or "#/" */
    if (*raw == '#') raw++;

    /* Split optional trailing "#anchor" */
    const char *hash_pos = strchr(raw, '#');
    size_t body_len = hash_pos ? (size_t)(hash_pos - raw) : strlen(raw);
    if (hash_pos && out_anchor && anchor_cap > 1u) {
        const char *anc = hash_pos + 1;
        size_t alen = strlen(anc);
        while (alen > 0u && (anc[alen - 1u] == ' ' || anc[alen - 1u] == '\t')) alen--;
        if (alen >= anchor_cap) alen = anchor_cap - 1u;
        memcpy(out_anchor, anc, alen);
        out_anchor[alen] = '\0';
    }

    /* Strip optional query string (?...) before matching */
    const char *q_pos = (const char *)memchr(raw, '?', body_len);
    if (q_pos) body_len = (size_t)(q_pos - raw);

    /* Trim trailing whitespace and trailing slashes (keep leading "/") */
    while (body_len > 0u && (raw[body_len - 1u] == ' ' || raw[body_len - 1u] == '\t')) body_len--;
    while (body_len > 1u && raw[body_len - 1u] == '/') body_len--;

    if (!out_path || path_cap < 2u) return;

    size_t pos = 0u;
    if (body_len == 0u || raw[0] != '/') {
        out_path[pos++] = '/';
    }
    for (size_t i = 0u; i < body_len && pos + 1u < path_cap; i++) {
        /* Collapse duplicate slashes */
        if (raw[i] == '/' && pos > 0u && out_path[pos - 1u] == '/') continue;
        out_path[pos++] = raw[i];
    }
    while (pos > 1u && out_path[pos - 1u] == '/') pos--;
    out_path[pos] = '\0';
}

static bool ig_router_match_pattern(const char *pattern, const char *path,
                                    ig_router_param_t *out_params, uint32_t *out_param_count) {
    if (out_param_count) *out_param_count = 0u;
    if (!pattern || !path) return false;

    char norm_pat[IG_ROUTER_PATH_CAP];
    ig_router_split_raw(pattern, norm_pat, sizeof(norm_pat), NULL, 0u);

    const char *p = norm_pat;
    const char *s = path;
    if (*p == '/') p++;
    if (*s == '/') s++;

    uint32_t pcnt = 0u;

    /* Root exact match */
    if (*p == '\0' && *s == '\0') return true;

    while (*p != '\0' || *s != '\0') {
        if (*p == '\0' || *s == '\0') return false;

        const char *p_end = strchr(p, '/');
        size_t plen = p_end ? (size_t)(p_end - p) : strlen(p);

        /* Catch-all wildcard segment "*" */
        if (plen == 1u && p[0] == '*') {
            if (out_params && pcnt < IG_ROUTER_MAX_PARAMS) {
                snprintf(out_params[pcnt].name, sizeof(out_params[pcnt].name), "*");
                snprintf(out_params[pcnt].value, sizeof(out_params[pcnt].value), "%s", s);
                pcnt++;
            }
            if (out_param_count) *out_param_count = pcnt;
            return true;
        }

        const char *s_end = strchr(s, '/');
        size_t slen = s_end ? (size_t)(s_end - s) : strlen(s);
        if (slen == 0u) return false;

        if (p[0] == ':' && plen > 1u) {
            if (out_params && pcnt < IG_ROUTER_MAX_PARAMS) {
                size_t nlen = plen - 1u;
                if (nlen >= IG_ROUTER_NAME_CAP) nlen = IG_ROUTER_NAME_CAP - 1u;
                memcpy(out_params[pcnt].name, p + 1, nlen);
                out_params[pcnt].name[nlen] = '\0';

                size_t vlen = slen;
                if (vlen >= IG_ROUTER_VAL_CAP) vlen = IG_ROUTER_VAL_CAP - 1u;
                memcpy(out_params[pcnt].value, s, vlen);
                out_params[pcnt].value[vlen] = '\0';
                pcnt++;
            }
        } else {
            if (plen != slen || memcmp(p, s, plen) != 0) return false;
        }

        p = p_end ? (p_end + 1) : (p + plen);
        s = s_end ? (s_end + 1) : (s + slen);
    }

    if (out_param_count) *out_param_count = pcnt;
    return true;
}

static int32_t ig_router_find_route(const ig_router_rt_t *rt, const char *path,
                                    ig_router_param_t *out_params, uint32_t *out_param_count) {
    if (!rt || !path) return -1;
    for (uint32_t i = 0u; i < rt->route_count; i++) {
        if (ig_router_match_pattern(rt->routes[i].path, path, out_params, out_param_count)) {
            return (int32_t)i;
        }
    }
    if (out_param_count) *out_param_count = 0u;
    return -1;
}

/* ==================== Scroll Discovery, Restoration & #anchor Jump ==================== */

static void ig_router_find_scroll_walk(const ig_ctx_t *ctx, uint32_t idx, uint32_t depth,
                                       bool in_nav,
                                       ig_node_t *best_y, float *best_y_area,
                                       ig_node_t *best_any, float *best_any_area) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx] || depth > 48u) return;
    if (ig_node_is_display_hidden(ctx, idx)) return;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return;
    if (ctx->nodes.style_hot[idx].opacity <= 0.001f) return;

    ig_a11y_role_t role = ig_node_a11y_role(ctx, idx);
    bool child_in_nav = in_nav || (role == IG_A11Y_ROLE_NAVIGATION);

    uint32_t fl = ctx->nodes.layout_hot[idx].flags;
    if ((fl & (IG_LH_SCROLL_Y | IG_LH_SCROLL_X)) != 0u) {
        const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
        float area = (lo->rect.w > 1.0f && lo->rect.h > 1.0f) ? (lo->rect.w * lo->rect.h) : 0.0f;
        if (!child_in_nav && (fl & IG_LH_SCROLL_Y) != 0u && area > 0.0f && lo->content_h > lo->rect.h + 1.0f) {
            if (area > *best_y_area) {
                *best_y_area = area;
                *best_y      = ig_node_from_idx(ctx, idx);
            }
        }
        if (!child_in_nav && area > *best_any_area) {
            *best_any_area = area;
            *best_any      = ig_node_from_idx(ctx, idx);
        } else if (ig_node_is_null(*best_any)) {
            *best_any = ig_node_from_idx(ctx, idx);
        }
    }
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        ig_router_find_scroll_walk(ctx, c, depth + 1u, child_in_nav, best_y, best_y_area, best_any, best_any_area);
    }
}

static ig_node_t ig_router_find_scroll_rec(const ig_ctx_t *ctx, ig_node_t node, uint32_t depth) {
    (void)depth;
    uint32_t ridx = 0u;
    if (!ctx || !ig_node_resolve(ctx, node, &ridx)) return IG_NODE_NULL;
    ig_node_t best_y = IG_NODE_NULL, best_any = IG_NODE_NULL;
    float best_y_area = 0.0f, best_any_area = 0.0f;
    ig_router_find_scroll_walk(ctx, ridx, 0u, false, &best_y, &best_y_area, &best_any, &best_any_area);
    return !ig_node_is_null(best_y) ? best_y : best_any;
}

static ig_node_t ig_router_find_scroll_ancestor(const ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || ig_node_is_null(node)) return IG_NODE_NULL;
    ig_node_t cur = ig_node_parent(ctx, node);
    while (!ig_node_is_null(cur)) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, cur, &idx) &&
            (ctx->nodes.layout_hot[idx].flags & (IG_LH_SCROLL_Y | IG_LH_SCROLL_X)) != 0u) {
            return cur;
        }
        cur = ig_node_parent(ctx, cur);
    }
    return IG_NODE_NULL;
}

static void ig_router_capture_scroll(ig_router_rt_t *rt) {
    if (!rt || !rt->ctx || rt->hist_cursor < 0 || (uint32_t)rt->hist_cursor >= rt->hist_count) return;
    ig_node_t sn = ig_router_find_scroll_rec(rt->ctx, rt->outlet, 0u);
    if (ig_node_is_null(sn)) return;
    const ig_layout_out_t *lo = ig_node_get_rect_out(rt->ctx, sn);
    if (!lo) return;
    rt->hist[rt->hist_cursor].scroll_x = lo->scroll_x;
    rt->hist[rt->hist_cursor].scroll_y = lo->scroll_y;
}

static bool ig_router_apply_anchor_ex(ig_router_rt_t *rt, const char *anchor, bool smooth) {
    if (!rt || !rt->ctx || !anchor || !anchor[0]) return false;
    ig_node_t target = IG_NODE_NULL;
    for (uint32_t i = 0u; i < rt->anchor_count; i++) {
        if (strcmp(rt->anchors[i].name, anchor) == 0 &&
            ig_node_is_alive(rt->ctx, rt->anchors[i].node)) {
            target = rt->anchors[i].node;
            break;
        }
    }
    if (ig_node_is_null(target)) return false;
    ig_node_t sc = ig_router_find_scroll_ancestor(rt->ctx, target);
    if (ig_node_is_null(sc)) sc = ig_router_find_scroll_rec(rt->ctx, rt->outlet, 0u);
    if (ig_node_is_null(sc)) return false;

    const ig_layout_out_t *slo = ig_node_get_rect_out(rt->ctx, sc);
    const ig_layout_out_t *tlo = ig_node_get_rect_out(rt->ctx, target);
    if (!slo || !tlo || slo->rect.h <= 0.5f) return false;
    float desired_y = (tlo->rect.y - slo->rect.y) + slo->scroll_y - 12.0f;
    if (desired_y < 0.0f) desired_y = 0.0f;
    if (smooth) {
        float cur_y = slo->scroll_anim_active ? slo->scroll_target_y : slo->scroll_y;
        float dy = desired_y - cur_y;
        if (fabsf(dy) > 0.5f) {
            (void)ig_scroll_by_smooth(rt->ctx, sc, 0.0f, dy);
        }
    } else {
        ig_node_set_scroll(rt->ctx, sc, slo->scroll_x, desired_y);
    }
    return true;
}

static void ig_router_apply_anchor_now(ig_router_rt_t *rt, const char *anchor) {
    (void)ig_router_apply_anchor_ex(rt, anchor, false);
}

static void ig_router_prune_dead_anchors(ig_router_rt_t *rt) {
    if (!rt || !rt->ctx || rt->anchor_count == 0u) return;
    uint32_t wr = 0u;
    for (uint32_t i = 0u; i < rt->anchor_count; i++) {
        if (ig_node_is_alive(rt->ctx, rt->anchors[i].node)) {
            if (wr != i) rt->anchors[wr] = rt->anchors[i];
            wr++;
        }
    }
    rt->anchor_count = wr;
}

static void ig_router_post_layout(ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    if (rt->pending_scroll_restore) {
        rt->pending_scroll_restore = false;
        ig_node_t sn = ig_router_find_scroll_rec(ctx, rt->outlet, 0u);
        if (!ig_node_is_null(sn)) {
            ig_node_set_scroll(ctx, sn, rt->pending_scroll_x, rt->pending_scroll_y);
        }
    } else if (rt->pending_anchor_scroll && rt->pending_anchor[0]) {
        /* Clear pending only once the anchor actually resolved (or when no lazy chunk is waiting),
         * so anchors mounted by reactive slots or async chunks always scroll accurately on layout! */
        bool applied = ig_router_apply_anchor_ex(rt, rt->pending_anchor, false);
        if (applied || rt->waiting_chunk[0] == '\0') {
            rt->pending_anchor_scroll = false;
        }
    }
}

/* ==================== URL Sync & Chunk Cache Helpers ==================== */

static void ig_router_format_url(const ig_router_rt_t *rt, const char *path, const char *anchor,
                                 char *out, size_t cap) {
    const char *p = (path && path[0]) ? path : "/";
    const char *a = (anchor && anchor[0]) ? anchor : NULL;
    if (rt->mode == IG_ROUTE_HISTORY) {
        if (a) snprintf(out, cap, "%s#%s", p, a);
        else   snprintf(out, cap, "%s", p);
    } else {
        if (a) snprintf(out, cap, "#%s#%s", p, a);
        else   snprintf(out, cap, "#%s", p);
    }
}

static void ig_router_sync_backend_url(ig_router_rt_t *rt, bool replace) {
    if (!rt || !rt->ctx) return;
    char url[IG_ROUTER_PATH_CAP + IG_ROUTER_ANCHOR_CAP + 8u];
    ig_router_format_url(rt, rt->cur_path, rt->cur_anchor, url, sizeof(url));
    const char *title = rt->cur_title[0] ? rt->cur_title : NULL;

    if (rt->ctx->has_backend && rt->ctx->backend.router_sync_url) {
        rt->ctx->backend.router_sync_url(rt->ctx->backend.ud, rt->win, url,
                                         title ? title : "", (uint8_t)rt->mode, replace);
        if (title) {
            uint32_t widx = 0u;
            if (ig_win_resolve(rt->ctx, rt->win, &widx)) {
                ig_mem_free(&rt->ctx->alloc, rt->ctx->wins.title[widx]);
                rt->ctx->wins.title[widx] = ig_strdup_alloc(&rt->ctx->alloc, title);
                ig_a11y_set_label(rt->ctx, rt->ctx->wins.root[widx], title);
            }
        }
    } else if (!ig_win_is_null(rt->win)) {
        ig_win_set_route(rt->ctx, rt->win, url, title);
    }
}

static void ig_router_sync_hist_sigs(ig_router_rt_t *rt) {
    if (!rt || !rt->ctx) return;
    ig_ctx_t *ctx = rt->ctx;
    bool cb = (rt->hist_cursor > 0);
    bool cf = (rt->hist_cursor >= 0 && (uint32_t)(rt->hist_cursor + 1) < rt->hist_count);
    ig_sig_t back_sig = rt->can_back_sig;
    ig_sig_t fwd_sig  = rt->can_forward_sig;
    IG_BATCH(ctx) {
        if (!ig_sig_is_null(back_sig)) ig_sig_set_bool(ctx, back_sig, cb);
        if (!ig_sig_is_null(fwd_sig))  ig_sig_set_bool(ctx, fwd_sig, cf);
    }
}

static void ig_router_chunk_entry_name(const ig_router_route_rec_t *r, char *out, size_t cap) {
    if (r->chunk_entry && r->chunk_entry[0]) {
        snprintf(out, cap, "%s", r->chunk_entry);
    } else if (r->chunk && r->chunk[0]) {
        snprintf(out, cap, "ig_chunk_%s_mount", r->chunk);
    } else if (cap > 0u) {
        out[0] = '\0';
    }
}

static ig_mount_fn ig_router_cache_find(const ig_router_rt_t *rt, const char *chunk, const char *entry) {
    if (!rt || !chunk || !chunk[0]) return NULL;
    const char *e = (entry && entry[0]) ? entry : "";
    for (uint32_t i = 0u; i < rt->chunk_cache_count; i++) {
        if (strcmp(rt->chunk_cache[i].name, chunk) == 0 &&
            strcmp(rt->chunk_cache[i].entry, e) == 0) {
            return rt->chunk_cache[i].entry_fn;
        }
    }
    return NULL;
}

static void ig_router_cache_store(ig_router_rt_t *rt, const char *chunk, const char *entry, ig_mount_fn fn) {
    if (!rt || !chunk || !chunk[0] || !fn) return;
    const char *e = (entry && entry[0]) ? entry : "";
    for (uint32_t i = 0u; i < rt->chunk_cache_count; i++) {
        if (strcmp(rt->chunk_cache[i].name, chunk) == 0 &&
            strcmp(rt->chunk_cache[i].entry, e) == 0) {
            rt->chunk_cache[i].entry_fn = fn;
            return;
        }
    }
    if (rt->chunk_cache_count < IG_ROUTER_MAX_CHUNKS) {
        ig_router_chunk_cache_t *c = &rt->chunk_cache[rt->chunk_cache_count++];
        snprintf(c->name,  sizeof(c->name),  "%s", chunk);
        snprintf(c->entry, sizeof(c->entry), "%s", e);
        c->entry_fn = fn;
    }
}

static void ig_router_free_rt(ig_router_rt_t *rt) {
    if (!rt) return;
    if (rt->routes) {
        for (uint32_t i = 0u; i < rt->route_count; i++) {
            ig_mem_free(&rt->alloc, rt->routes[i].path);
            ig_mem_free(&rt->alloc, rt->routes[i].title);
            ig_mem_free(&rt->alloc, rt->routes[i].chunk);
            ig_mem_free(&rt->alloc, rt->routes[i].chunk_entry);
        }
        ig_mem_free(&rt->alloc, rt->routes);
    }
    ig_mem_free(&rt->alloc, rt);
}

static void ig_router_default_loading(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(const ig_box_t){
            .dir = IG_DIR_COL, .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_rem(2.0f), .gap = ig_rem(0.5f),
            .role   = IG_A11Y_ROLE_REGION,
            .a11y_label = "Loading route",
        }) {
            IG_TEXT("Loading view...", &(const ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
            });
        }
    }
}

static void ig_router_default_fallback(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(const ig_box_t){
            .dir = IG_DIR_COL, .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_rem(2.0f), .gap = ig_rem(0.5f),
            .role   = IG_A11Y_ROLE_REGION,
            .a11y_label = "Page not found",
        }) {
            IG_TEXT("404 — Route not found", &(const ig_text_t){
                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
        }
    }
}

/* ==================== Core Route Mounting & Transition ==================== */

static bool ig_router_mount_fn_into_outlet(ig_router_rt_t *rt, ig_mount_fn fn, void *ud,
                                           bool restore_scroll, float sx, float sy) {
    ig_ctx_t *ctx = rt->ctx;
    if (!ctx || ctx->router_ptr != rt || rt->destroyed) return false;
    if (!ig_node_is_alive(ctx, rt->outlet)) return false;

    ig_untrack_begin(ctx);
    if (!ig_scope_is_null(rt->route_scope)) {
        ig_scope_t old_scope = rt->route_scope;
        rt->route_scope = IG_SCOPE_NULL;
        ig_scope_dispose(ctx, old_scope);
        if (ctx->router_ptr != rt || rt->destroyed) {
            ig_untrack_end(ctx);
            return false;
        }
    }
    if (!ig_node_is_alive(ctx, rt->outlet)) {
        ig_untrack_end(ctx);
        return false;
    }
    ig_node_clear_children(ctx, rt->outlet);
    rt->anchor_count = 0u;

    rt->route_scope = ig_scope_create(ctx, rt->owner_scope);
    ig_scope_push(ctx, rt->route_scope);
    if (fn) {
        fn(ctx, rt->outlet, ud);
    }
    ig_scope_pop(ctx);

    if (ctx->router_ptr != rt || rt->destroyed) {
        ig_untrack_end(ctx);
        return false;
    }

    if (restore_scroll) {
        rt->pending_scroll_restore = true;
        rt->pending_scroll_x       = sx;
        rt->pending_scroll_y       = sy;
        rt->pending_anchor_scroll  = false;
    } else if (rt->cur_anchor[0]) {
        rt->pending_scroll_restore = false;
        rt->pending_anchor_scroll  = true;
        snprintf(rt->pending_anchor, sizeof(rt->pending_anchor), "%s", rt->cur_anchor);
    } else {
        rt->pending_scroll_restore = false;
        rt->pending_anchor_scroll  = false;
        if (ig_node_is_alive(ctx, rt->outlet)) {
            ig_node_t sn = ig_router_find_scroll_rec(ctx, rt->outlet, 0u);
            if (!ig_node_is_null(sn)) ig_node_set_scroll(ctx, sn, 0.0f, 0.0f);
        }
    }
    ig_untrack_end(ctx);
    return true;
}

static void ig_router_navigate_once(ig_router_rt_t *rt, const char *raw_path,
                                    bool push_hist, bool replace_hist,
                                    bool sync_url, bool url_replace,
                                    bool restore_scroll, float saved_sx, float saved_sy) {
    ig_ctx_t *ctx = rt->ctx;
    if (!ctx || ctx->router_ptr != rt || rt->destroyed) return;

    char norm_path[IG_ROUTER_PATH_CAP];
    char norm_anchor[IG_ROUTER_ANCHOR_CAP];
    ig_router_split_raw(raw_path, norm_path, sizeof(norm_path), norm_anchor, sizeof(norm_anchor));

    /* Capture scroll position of outgoing route before transitioning (only when pushing/replacing;
     * back/forward/external history matches already captured outgoing scroll before moving hist_cursor). */
    if ((push_hist || replace_hist) && rt->active_route_idx != -2 && ig_node_is_alive(ctx, rt->outlet)) {
        ig_router_capture_scroll(rt);
    }

    /* Same path: scroll smoothly to #anchor or back to y = 0 without tearing down route */
    if (rt->active_route_idx != -2 && !rt->last_chunk_failed && rt->waiting_chunk[0] == '\0' &&
        strcmp(rt->cur_path, norm_path) == 0) {
        bool anchor_changed = (strcmp(rt->cur_anchor, norm_anchor) != 0);
        snprintf(rt->cur_anchor, sizeof(rt->cur_anchor), "%s", norm_anchor);
        if (!ig_win_is_null(rt->win) && ctx->cmenu_close_win) {
            ctx->cmenu_close_win(ctx, rt->win);
        }
        if (anchor_changed) {
            if (push_hist) {
                if (rt->hist_cursor + 1 < (int32_t)rt->hist_count) {
                    rt->hist_count = (uint32_t)(rt->hist_cursor + 1);
                }
                if (rt->hist_count >= IG_ROUTER_MAX_HIST) {
                    memmove(&rt->hist[0], &rt->hist[1],
                            (IG_ROUTER_MAX_HIST - 1u) * sizeof(rt->hist[0]));
                    rt->hist_count = IG_ROUTER_MAX_HIST - 1u;
                    if (rt->hist_cursor > 0) rt->hist_cursor--;
                }
                ig_router_hist_entry_t *he = &rt->hist[rt->hist_count];
                snprintf(he->path, sizeof(he->path), "%s", norm_path);
                snprintf(he->anchor, sizeof(he->anchor), "%s", norm_anchor);
                he->scroll_x = 0.0f;
                he->scroll_y = 0.0f;
                rt->hist_cursor = (int32_t)rt->hist_count;
                rt->hist_count++;
                ig_router_sync_hist_sigs(rt);
                if (ctx->router_ptr != rt || rt->destroyed) return;
            } else if (replace_hist && rt->hist_cursor >= 0 && (uint32_t)rt->hist_cursor < rt->hist_count) {
                snprintf(rt->hist[rt->hist_cursor].anchor, sizeof(rt->hist[rt->hist_cursor].anchor),
                         "%s", norm_anchor);
            }
            if (sync_url) ig_router_sync_backend_url(rt, url_replace);
        }
        if (restore_scroll && ig_node_is_alive(ctx, rt->outlet)) {
            ig_node_t sn = ig_router_find_scroll_rec(ctx, rt->outlet, 0u);
            if (!ig_node_is_null(sn)) {
                ig_node_set_scroll(ctx, sn, saved_sx, saved_sy);
                rt->pending_scroll_restore = false;
            } else {
                rt->pending_scroll_restore = true;
                rt->pending_scroll_x       = saved_sx;
                rt->pending_scroll_y       = saved_sy;
            }
            rt->pending_anchor_scroll = false;
        } else if (norm_anchor[0] && ig_node_is_alive(ctx, rt->outlet)) {
            if (!ig_router_apply_anchor_ex(rt, norm_anchor, true)) {
                rt->pending_anchor_scroll = true;
                snprintf(rt->pending_anchor, sizeof(rt->pending_anchor), "%s", norm_anchor);
            }
        } else if ((push_hist || replace_hist || anchor_changed) && ig_node_is_alive(ctx, rt->outlet)) {
            /* Clicking the active nav tab or brand logo smoothly scrolls the main view back to top */
            ig_node_t sn = ig_router_find_scroll_rec(ctx, rt->outlet, 0u);
            if (!ig_node_is_null(sn)) {
                const ig_layout_out_t *slo = ig_node_get_rect_out(ctx, sn);
                if (slo) {
                    float cur_y = slo->scroll_anim_active ? slo->scroll_target_y : slo->scroll_y;
                    if (cur_y > 0.5f) {
                        (void)ig_scroll_by_smooth(ctx, sn, 0.0f, -cur_y);
                    }
                }
            }
        }
        return;
    }

    ig_router_param_t next_params[IG_ROUTER_MAX_PARAMS];
    uint32_t next_param_count = 0u;
    int32_t match_idx = ig_router_find_route(rt, norm_path, next_params, &next_param_count);

    bool keep_shell = false;
    if (rt->active_route_idx >= 0 && match_idx >= 0 && !rt->last_chunk_failed &&
        rt->waiting_chunk[0] == '\0' && !ig_scope_is_null(rt->route_scope) &&
        ig_node_is_alive(ctx, rt->outlet)) {
        const ig_router_route_rec_t *prev_r = &rt->routes[rt->active_route_idx];
        const ig_router_route_rec_t *next_r = &rt->routes[match_idx];
        if (prev_r->reuse && next_r->reuse && prev_r->ud == next_r->ud &&
            prev_r->mount == next_r->mount) {
            bool same_chunk = (prev_r->chunk && next_r->chunk &&
                               strcmp(prev_r->chunk, next_r->chunk) == 0);
            bool same_entry = (prev_r->chunk_entry == next_r->chunk_entry) ||
                              (prev_r->chunk_entry && next_r->chunk_entry &&
                               strcmp(prev_r->chunk_entry, next_r->chunk_entry) == 0);
            bool same_mount = (!prev_r->chunk && !next_r->chunk && prev_r->mount != NULL);
            if ((same_chunk && same_entry) || same_mount) {
                keep_shell = true;
            }
        }
    }

    snprintf(rt->cur_path, sizeof(rt->cur_path), "%s", norm_path);
    snprintf(rt->cur_anchor, sizeof(rt->cur_anchor), "%s", norm_anchor);
    rt->param_count = next_param_count;
    if (next_param_count > 0u) {
        memcpy(rt->params, next_params, (size_t)next_param_count * sizeof(ig_router_param_t));
    }
    rt->active_route_idx   = match_idx;
    rt->waiting_chunk[0]   = '\0';
    rt->waiting_entry[0]   = '\0';
    rt->waiting_route_idx  = -2;
    rt->last_chunk_failed  = false;

    if (match_idx >= 0 && rt->routes[match_idx].title && rt->routes[match_idx].title[0]) {
        snprintf(rt->cur_title, sizeof(rt->cur_title), "%s", rt->routes[match_idx].title);
    } else {
        rt->cur_title[0] = '\0';
    }

    /* Update history stack */
    if (push_hist) {
        bool dup = (rt->hist_cursor >= 0 && (uint32_t)rt->hist_cursor < rt->hist_count &&
                    strcmp(rt->hist[rt->hist_cursor].path, norm_path) == 0 &&
                    strcmp(rt->hist[rt->hist_cursor].anchor, norm_anchor) == 0);
        if (!dup) {
            if (rt->hist_cursor + 1 < (int32_t)rt->hist_count) {
                rt->hist_count = (uint32_t)(rt->hist_cursor + 1);
            }
            if (rt->hist_count >= IG_ROUTER_MAX_HIST) {
                memmove(&rt->hist[0], &rt->hist[1],
                        (IG_ROUTER_MAX_HIST - 1u) * sizeof(rt->hist[0]));
                rt->hist_count = IG_ROUTER_MAX_HIST - 1u;
                if (rt->hist_cursor > 0) rt->hist_cursor--;
            }
            ig_router_hist_entry_t *he = &rt->hist[rt->hist_count];
            snprintf(he->path, sizeof(he->path), "%s", norm_path);
            snprintf(he->anchor, sizeof(he->anchor), "%s", norm_anchor);
            he->scroll_x = 0.0f;
            he->scroll_y = 0.0f;
            rt->hist_cursor = (int32_t)rt->hist_count;
            rt->hist_count++;
            ig_router_sync_hist_sigs(rt);
            if (ctx->router_ptr != rt || rt->destroyed) return;
        }
    } else if (replace_hist) {
        if (rt->hist_cursor < 0 || rt->hist_count == 0u) {
            ig_router_hist_entry_t *he = &rt->hist[0];
            snprintf(he->path, sizeof(he->path), "%s", norm_path);
            snprintf(he->anchor, sizeof(he->anchor), "%s", norm_anchor);
            he->scroll_x = 0.0f;
            he->scroll_y = 0.0f;
            rt->hist_count  = 1u;
            rt->hist_cursor = 0;
        } else {
            ig_router_hist_entry_t *he = &rt->hist[rt->hist_cursor];
            snprintf(he->path, sizeof(he->path), "%s", norm_path);
            snprintf(he->anchor, sizeof(he->anchor), "%s", norm_anchor);
            he->scroll_x = 0.0f;
            he->scroll_y = 0.0f;
        }
        ig_router_sync_hist_sigs(rt);
        if (ctx->router_ptr != rt || rt->destroyed) return;
    }

    /* Dismiss any open context menu before transitioning to a new route */
    if (!ig_win_is_null(rt->win) && ctx->cmenu_close_win) {
        ctx->cmenu_close_win(ctx, rt->win);
    }

    /* Dispose outgoing route scope BEFORE updating path_sig / calling on_change so
     * outgoing effects/slots never wastefully re-run right before teardown. */
    if (!keep_shell) {
        ig_untrack_begin(ctx);
        if (!ig_scope_is_null(rt->route_scope)) {
            ig_scope_t old_scope = rt->route_scope;
            rt->route_scope = IG_SCOPE_NULL;
            ig_scope_dispose(ctx, old_scope);
            if (ctx->router_ptr != rt || rt->destroyed) {
                ig_untrack_end(ctx);
                return;
            }
        }
        if (ig_node_is_alive(ctx, rt->outlet)) {
            ig_node_clear_children(ctx, rt->outlet);
        }
        rt->anchor_count = 0u;
        ig_untrack_end(ctx);
    }

    /* On keep_shell transitions without restore_scroll/anchor, reset the primary content
     * scroll container BEFORE on_change runs — while the previous layout is still intact —
     * so newly-mounted IG_SWITCH panes (area=0 before layout) never cause fallback onto a
     * sidebar scroll container, and intentional scroll-into-view inside on_change is preserved. */
    if (keep_shell && !restore_scroll && !norm_anchor[0] && ig_node_is_alive(ctx, rt->outlet)) {
        ig_node_t sn = ig_router_find_scroll_rec(ctx, rt->outlet, 0u);
        if (!ig_node_is_null(sn)) ig_node_set_scroll(ctx, sn, 0.0f, 0.0f);
    }

    if (!ig_sig_is_null(rt->path_sig)) {
        ig_sig_set_str(ctx, rt->path_sig, rt->cur_path);
        if (ctx->router_ptr != rt || rt->destroyed) return;
    }

    /* Notify on_change BEFORE mounting so app signals (like active tab / slug index) are up to date */
    if (rt->on_change) {
        rt->on_change(ctx, rt->cur_path, rt->on_change_ud);
        if (ctx->router_ptr != rt || rt->destroyed) return;
    }

    if (sync_url) {
        ig_router_sync_backend_url(rt, url_replace);
    } else if (rt->cur_title[0] && !ig_win_is_null(rt->win)) {
        uint32_t widx = 0u;
        if (ig_win_resolve(ctx, rt->win, &widx)) {
            ig_mem_free(&ctx->alloc, ctx->wins.title[widx]);
            ctx->wins.title[widx] = ig_strdup_alloc(&ctx->alloc, rt->cur_title);
            ig_a11y_set_label(ctx, ctx->wins.root[widx], rt->cur_title);
        }
        if (ctx->has_backend && ctx->backend.win_set_title) {
            ctx->backend.win_set_title(ctx->backend.ud, rt->win, rt->cur_title);
        }
    }

    if (keep_shell) {
        ig_router_prune_dead_anchors(rt);
        if (restore_scroll) {
            rt->pending_scroll_restore = true;
            rt->pending_scroll_x       = saved_sx;
            rt->pending_scroll_y       = saved_sy;
            rt->pending_anchor_scroll  = false;
        } else if (norm_anchor[0] && ig_node_is_alive(ctx, rt->outlet)) {
            ig_router_apply_anchor_now(rt, norm_anchor);
            rt->pending_scroll_restore = false;
            rt->pending_anchor_scroll  = true;
            snprintf(rt->pending_anchor, sizeof(rt->pending_anchor), "%s", norm_anchor);
        } else {
            rt->pending_scroll_restore = false;
            rt->pending_anchor_scroll  = false;
        }
        return;
    }

    if (!ig_node_is_alive(ctx, rt->outlet)) return;

    /* Mount route (direct or via lazy WASM chunk) */
    if (match_idx >= 0) {
        const ig_router_route_rec_t *r = &rt->routes[match_idx];
        bool use_chunk = (r->chunk && r->chunk[0] &&
                          ctx->has_backend && ctx->backend.chunk_request != NULL);
        if (use_chunk) {
            char entry_name[96];
            ig_router_chunk_entry_name(r, entry_name, sizeof(entry_name));
            ig_mount_fn cfn = ig_router_cache_find(rt, r->chunk, entry_name);
            if (!cfn) {
                if (ctx->backend.chunk_request(ctx->backend.ud, r->chunk, entry_name, &cfn) && cfn) {
                    if (ctx->router_ptr != rt || rt->destroyed) return;
                    ig_router_cache_store(rt, r->chunk, entry_name, cfn);
                } else if (ctx->router_ptr != rt || rt->destroyed) {
                    return;
                }
            }
            if (cfn) {
                (void)ig_router_mount_fn_into_outlet(rt, cfn, r->ud, restore_scroll, saved_sx, saved_sy);
            } else {
                snprintf(rt->waiting_chunk, sizeof(rt->waiting_chunk), "%s", r->chunk);
                snprintf(rt->waiting_entry, sizeof(rt->waiting_entry), "%s", entry_name);
                rt->waiting_route_idx      = match_idx;
                rt->waiting_restore_scroll = restore_scroll;
                rt->waiting_scroll_x       = saved_sx;
                rt->waiting_scroll_y       = saved_sy;
                ig_mount_fn lfn = rt->loading ? rt->loading : ig_router_default_loading;
                (void)ig_router_mount_fn_into_outlet(rt, lfn, rt->loading ? rt->loading_ud : NULL,
                                                     false, 0.0f, 0.0f);
            }
        } else if (r->mount) {
            (void)ig_router_mount_fn_into_outlet(rt, r->mount, r->ud, restore_scroll, saved_sx, saved_sy);
        } else {
            ig_mount_fn ffn = rt->fallback ? rt->fallback : ig_router_default_fallback;
            (void)ig_router_mount_fn_into_outlet(rt, ffn, rt->fallback ? rt->fallback_ud : NULL,
                                                 false, 0.0f, 0.0f);
        }
    } else {
        ig_mount_fn ffn = rt->fallback ? rt->fallback : ig_router_default_fallback;
        (void)ig_router_mount_fn_into_outlet(rt, ffn, rt->fallback ? rt->fallback_ud : NULL,
                                             false, 0.0f, 0.0f);
    }
}

static void ig_router_finish_nav(ig_router_rt_t *rt, bool outer_nav) {
    if (!rt || outer_nav) return;
    ig_ctx_t *ctx = rt->ctx;
    for (uint32_t redirects = 0u; redirects < 8u; redirects++) {
        if (rt->destroyed || !ctx || ctx->router_ptr != rt || !rt->pending_nav) break;
        char next_path[IG_ROUTER_PATH_CAP + IG_ROUTER_ANCHOR_CAP + 4u];
        snprintf(next_path, sizeof(next_path), "%s", rt->pending_nav_path);
        bool npush = rt->pending_nav_push;
        bool nrep  = rt->pending_nav_replace;
        rt->pending_nav = false;
        ig_router_navigate_once(rt, next_path, npush, nrep, true, nrep, false, 0.0f, 0.0f);
    }

    rt->pending_nav     = false;
    rt->nav_in_progress = false;
    if (rt->destroyed) {
        ig_router_free_rt(rt);
    }
}

static void ig_router_navigate_internal(ig_router_rt_t *rt, const char *raw_path,
                                        bool push_hist, bool replace_hist,
                                        bool sync_url, bool url_replace,
                                        bool restore_scroll, float saved_sx, float saved_sy) {
    if (!rt || !rt->ctx || rt->destroyed) return;
    if (rt->nav_in_progress) {
        /* Queue a single pending redirect if user code calls go/replace inside mount/on_change */
        if ((push_hist || replace_hist) && raw_path && raw_path[0]) {
            rt->pending_nav         = true;
            rt->pending_nav_push    = push_hist;
            rt->pending_nav_replace = replace_hist;
            snprintf(rt->pending_nav_path, sizeof(rt->pending_nav_path), "%s", raw_path);
        }
        return;
    }

    rt->nav_in_progress = true;
    ig_router_navigate_once(rt, raw_path, push_hist, replace_hist, sync_url, url_replace,
                            restore_scroll, saved_sx, saved_sy);
    ig_router_finish_nav(rt, false);
}

/* ==================== Lifecycle & Event Handlers ==================== */

static void ig_router_on_nav_back(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    if (ig_router_back(ev->ctx)) {
        ev->stop_propagation = true;
    }
}

static void ig_router_on_nav_forward(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    if (ig_router_forward(ev->ctx)) {
        ev->stop_propagation = true;
    }
}

static void ig_router_cleanup(void *ud) {
    ig_router_rt_t *rt = (ig_router_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx && rt->ctx->router_ptr == rt) {
        rt->ctx->router_ptr             = NULL;
        rt->ctx->router_post_layout     = NULL;
        rt->ctx->router_go              = NULL;
        rt->ctx->router_prefetch        = NULL;
        rt->ctx->router_handle_external = NULL;
        rt->ctx->router_on_chunk_ready  = NULL;
        rt->ctx->router_on_chunk_error  = NULL;
        rt->ctx->router_chunk_at        = NULL;
    }
    rt->destroyed = true;
    if (rt->nav_in_progress) {
        /* Defer free until ig_router_navigate_internal unwinds cleanly (prevents heap-UAF) */
        return;
    }
    ig_router_free_rt(rt);
}

static void ig_router_prefetch_ev(ig_ev_t *ev, void *ud) {
    ig_router_prefetch_ud_t *pu = (ig_router_prefetch_ud_t *)ud;
    if (!ev || !ev->ctx || !pu || !pu->path[0]) return;
    ig_router_prefetch(ev->ctx, pu->path);
}

/* ==================== Public API ==================== */

ig_node_t ig_router(ig_ctx_t *ctx, ig_node_t parent, const ig_router_t *spec) {
    if (!ctx || !spec) return IG_NODE_NULL;

    ig_node_t outlet = ig_node_create(ctx, IG_NODE_BOX);
    if (ig_node_is_null(outlet)) return IG_NODE_NULL;
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.dir       = IG_DIR_COL;
        li.width     = ig_pct(100.0f);
        li.height    = ig_grow(1.0f);
        li.flex_grow = 1.0f;
        ig_node_set_layout(ctx, outlet, &li);
        ig_a11y_set_role(ctx, outlet, IG_A11Y_ROLE_MAIN);
    }
    if (!ig_node_is_null(parent)) {
        ig_node_append(ctx, parent, outlet);
    }

    ig_router_rt_t *rt = (ig_router_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_router_rt_t));
    if (!rt) return outlet;
    rt->alloc            = ctx->alloc;
    rt->ctx              = ctx;
    rt->win              = ig_node_window(ctx, outlet);
    if (ig_win_is_null(rt->win) && !ig_node_is_null(parent)) {
        rt->win = ig_node_window(ctx, parent);
    }
    rt->outlet           = outlet;
    rt->owner_scope      = ig_scope_current(ctx);
    rt->route_scope      = IG_SCOPE_NULL;
    rt->mode             = spec->mode;
    rt->fallback         = spec->fallback;
    rt->fallback_ud      = spec->fallback_ud;
    rt->loading          = spec->loading;
    rt->loading_ud       = spec->loading_ud;
    rt->on_change        = spec->on_change;
    rt->on_change_ud     = spec->on_change_ud;
    rt->active_route_idx = -2;
    rt->waiting_route_idx = -2;
    rt->hist_cursor      = -1;

    if (spec->count > 0u && spec->routes) {
        rt->routes = (ig_router_route_rec_t *)ig_mem_calloc(&ctx->alloc, spec->count,
                                                             sizeof(ig_router_route_rec_t));
        if (rt->routes) {
            rt->route_count = spec->count;
            for (uint32_t i = 0u; i < spec->count; i++) {
                const ig_route_t *s = &spec->routes[i];
                rt->routes[i].path        = ig_strdup_alloc(&ctx->alloc, s->path ? s->path : "/");
                rt->routes[i].title       = s->title ? ig_strdup_alloc(&ctx->alloc, s->title) : NULL;
                rt->routes[i].mount       = s->mount;
                rt->routes[i].ud          = s->ud;
                rt->routes[i].chunk       = s->chunk ? ig_strdup_alloc(&ctx->alloc, s->chunk) : NULL;
                rt->routes[i].chunk_entry = s->chunk_entry ? ig_strdup_alloc(&ctx->alloc, s->chunk_entry) : NULL;
                rt->routes[i].reuse       = s->reuse;
            }
        }
    }

    rt->path_sig        = ig_sig_str(ctx, "/");
    rt->can_back_sig    = ig_sig_bool(ctx, false);
    rt->can_forward_sig = ig_sig_bool(ctx, false);

    ctx->router_ptr             = rt;
    g_ig_router_hooks_registered = 1u;
    ctx->router_post_layout     = ig_router_post_layout;
    ctx->router_go              = ig_router_go;
    ctx->router_prefetch        = ig_router_prefetch;
    ctx->router_handle_external = ig_router_handle_external;
    ctx->router_on_chunk_ready  = ig_router_on_chunk_ready;
    ctx->router_on_chunk_error  = ig_router_on_chunk_error;
    ctx->router_chunk_at        = ig_router_chunk_at;
    ig_on_cleanup(ctx, ig_router_cleanup, rt);

    /* Automatically wire native Alt+Left/Alt+Right and Wayland mouse side-buttons */
    if (!ig_win_is_null(rt->win)) {
        ig_node_t wroot = ig_win_root(ctx, rt->win);
        if (!ig_node_is_null(wroot)) {
            ig_node_on(ctx, wroot, IG_EV_NAV_BACK,    false, ig_router_on_nav_back,    rt);
            ig_node_on(ctx, wroot, IG_EV_NAV_FORWARD, false, ig_router_on_nav_forward, rt);
        }
    }

    const char *init_p = (spec->initial_path && spec->initial_path[0]) ? spec->initial_path : "/";
    ig_router_navigate_internal(rt, init_p, true, false, true, true, false, 0.0f, 0.0f);

    ctx->build_last = outlet;
    return outlet;
}

ig_node_t ig_build_router(ig_ctx_t *ctx, const ig_router_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    return ig_router(ctx, ig_builder_parent(ctx), spec);
}

void ig_router_go(ig_ctx_t *ctx, const char *path) {
    if (!ctx || !ctx->router_ptr || !path) return;
    ig_router_navigate_internal((ig_router_rt_t *)ctx->router_ptr, path,
                                true, false, true, false, false, 0.0f, 0.0f);
}

void ig_router_replace(ig_ctx_t *ctx, const char *path) {
    if (!ctx || !ctx->router_ptr || !path) return;
    ig_router_navigate_internal((ig_router_rt_t *)ctx->router_ptr, path,
                                false, true, true, true, false, 0.0f, 0.0f);
}

bool ig_router_back(ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return false;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    if (rt->nav_in_progress || rt->destroyed) return false;
    if (rt->hist_cursor <= 0) return false;
    ig_router_capture_scroll(rt);
    rt->hist_cursor--;

    char full[IG_ROUTER_PATH_CAP + IG_ROUTER_ANCHOR_CAP + 4u];
    const ig_router_hist_entry_t *he = &rt->hist[rt->hist_cursor];
    if (he->anchor[0]) snprintf(full, sizeof(full), "%s#%s", he->path, he->anchor);
    else               snprintf(full, sizeof(full), "%s", he->path);
    float sx = he->scroll_x;
    float sy = he->scroll_y;

    rt->nav_in_progress = true;
    ig_router_sync_hist_sigs(rt);
    if (ctx->router_ptr != rt || rt->destroyed) {
        ig_router_finish_nav(rt, false);
        return false;
    }

    ig_router_navigate_once(rt, full, false, false, true, true, true, sx, sy);
    ig_router_finish_nav(rt, false);
    return true;
}

bool ig_router_forward(ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return false;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    if (rt->nav_in_progress || rt->destroyed) return false;
    if (rt->hist_cursor < 0 || (uint32_t)(rt->hist_cursor + 1) >= rt->hist_count) return false;
    ig_router_capture_scroll(rt);
    rt->hist_cursor++;

    char full[IG_ROUTER_PATH_CAP + IG_ROUTER_ANCHOR_CAP + 4u];
    const ig_router_hist_entry_t *he = &rt->hist[rt->hist_cursor];
    if (he->anchor[0]) snprintf(full, sizeof(full), "%s#%s", he->path, he->anchor);
    else               snprintf(full, sizeof(full), "%s", he->path);
    float sx = he->scroll_x;
    float sy = he->scroll_y;

    rt->nav_in_progress = true;
    ig_router_sync_hist_sigs(rt);
    if (ctx->router_ptr != rt || rt->destroyed) {
        ig_router_finish_nav(rt, false);
        return false;
    }

    ig_router_navigate_once(rt, full, false, false, true, true, true, sx, sy);
    ig_router_finish_nav(rt, false);
    return true;
}

bool ig_router_can_back(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return false;
    const ig_router_rt_t *rt = (const ig_router_rt_t *)ctx->router_ptr;
    return rt->hist_cursor > 0;
}

bool ig_router_can_forward(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return false;
    const ig_router_rt_t *rt = (const ig_router_rt_t *)ctx->router_ptr;
    return rt->hist_cursor >= 0 && (uint32_t)(rt->hist_cursor + 1) < rt->hist_count;
}

ig_sig_t ig_router_can_back_sig(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return IG_SIG_NULL;
    return ((const ig_router_rt_t *)ctx->router_ptr)->can_back_sig;
}

ig_sig_t ig_router_can_forward_sig(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return IG_SIG_NULL;
    return ((const ig_router_rt_t *)ctx->router_ptr)->can_forward_sig;
}

const char *ig_router_path(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return "/";
    const ig_router_rt_t *rt = (const ig_router_rt_t *)ctx->router_ptr;
    return rt->cur_path[0] ? rt->cur_path : "/";
}

const char *ig_router_anchor(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return "";
    return ((const ig_router_rt_t *)ctx->router_ptr)->cur_anchor;
}

const char *ig_router_param(const ig_ctx_t *ctx, const char *name) {
    if (!ctx || !ctx->router_ptr || !name || !name[0]) return NULL;
    const ig_router_rt_t *rt = (const ig_router_rt_t *)ctx->router_ptr;
    for (uint32_t i = 0u; i < rt->param_count; i++) {
        if (strcmp(rt->params[i].name, name) == 0) return rt->params[i].value;
    }
    return NULL;
}

ig_sig_t ig_router_path_signal(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->router_ptr) return IG_SIG_NULL;
    return ((const ig_router_rt_t *)ctx->router_ptr)->path_sig;
}

void ig_router_set_title(ig_ctx_t *ctx, const char *title) {
    if (!ctx || !ctx->router_ptr || !title) return;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    snprintf(rt->cur_title, sizeof(rt->cur_title), "%s", title);
    if (!rt->nav_in_progress) {
        ig_router_sync_backend_url(rt, true);
    }
}

void ig_router_set_anchor(ig_ctx_t *ctx, ig_node_t node, const char *anchor) {
    if (!ctx || !ctx->router_ptr || ig_node_is_null(node) || !anchor || !anchor[0]) return;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    ig_router_prune_dead_anchors(rt);
    for (uint32_t i = 0u; i < rt->anchor_count; i++) {
        if (strcmp(rt->anchors[i].name, anchor) == 0) {
            rt->anchors[i].node = node;
            return;
        }
    }
    if (rt->anchor_count < IG_ROUTER_MAX_ANCHORS) {
        ig_router_anchor_rec_t *ar = &rt->anchors[rt->anchor_count++];
        snprintf(ar->name, sizeof(ar->name), "%s", anchor);
        ar->node = node;
    }
}

void ig_router_scroll_to_anchor(ig_ctx_t *ctx, const char *anchor) {
    if (!ctx || !ctx->router_ptr || !anchor || !anchor[0]) return;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    ig_router_apply_anchor_now(rt, anchor);
}

void ig_router_prefetch(ig_ctx_t *ctx, const char *path) {
    if (!ctx || !ctx->router_ptr || !path || !path[0]) return;
    if (!ctx->has_backend || !ctx->backend.chunk_prefetch) return;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;

    char norm_path[IG_ROUTER_PATH_CAP];
    ig_router_split_raw(path, norm_path, sizeof(norm_path), NULL, 0u);
    int32_t idx = ig_router_find_route(rt, norm_path, NULL, NULL);
    if (idx < 0) return;

    const ig_router_route_rec_t *r = &rt->routes[idx];
    if (!r->chunk || !r->chunk[0]) return;
    char entry_name[96];
    ig_router_chunk_entry_name(r, entry_name, sizeof(entry_name));
    if (ig_router_cache_find(rt, r->chunk, entry_name) != NULL) return; /* already instantiated */

    ctx->backend.chunk_prefetch(ctx->backend.ud, r->chunk, entry_name);
}

void ig_router_wire_prefetch(ig_ctx_t *ctx, ig_node_t node, const char *path) {
    if (!ctx || ig_node_is_null(node) || !path || !path[0]) return;
    ig_router_prefetch_ud_t *pu = (ig_router_prefetch_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*pu));
    if (!pu) return;
    pu->ctx = ctx;
    snprintf(pu->path, sizeof(pu->path), "%s", path);
    ig_node_on(ctx, node, IG_EV_POINTER_ENTER, false, ig_router_prefetch_ev, pu);
    ig_node_on(ctx, node, IG_EV_FOCUS,         false, ig_router_prefetch_ev, pu);
}

void ig_router_handle_external(ig_ctx_t *ctx, const char *raw_path_or_hash) {
    if (!ctx || !ctx->router_ptr || !raw_path_or_hash) return;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    if (rt->nav_in_progress || rt->destroyed) return;

    char norm_path[IG_ROUTER_PATH_CAP];
    char norm_anchor[IG_ROUTER_ANCHOR_CAP];
    ig_router_split_raw(raw_path_or_hash, norm_path, sizeof(norm_path), norm_anchor, sizeof(norm_anchor));

    /* Already at current history entry? Avoid pushing a duplicate. */
    if (rt->hist_cursor >= 0 && (uint32_t)rt->hist_cursor < rt->hist_count &&
        !rt->last_chunk_failed && rt->waiting_chunk[0] == '\0' &&
        strcmp(rt->hist[rt->hist_cursor].path, norm_path) == 0 &&
        strcmp(rt->hist[rt->hist_cursor].anchor, norm_anchor) == 0) {
        return;
    }

    /* Match adjacent Back/Forward (or multi-step history jump) so browser Back/Forward
     * moves the history cursor cleanly and restores the saved scroll position instead of
     * pushing duplicates and wiping forward history. */
    int32_t matched = -1;
    if (rt->hist_cursor > 0 &&
        strcmp(rt->hist[rt->hist_cursor - 1].path, norm_path) == 0 &&
        strcmp(rt->hist[rt->hist_cursor - 1].anchor, norm_anchor) == 0) {
        matched = rt->hist_cursor - 1;
    } else if (rt->hist_cursor >= 0 && (uint32_t)(rt->hist_cursor + 1) < rt->hist_count &&
               strcmp(rt->hist[rt->hist_cursor + 1].path, norm_path) == 0 &&
               strcmp(rt->hist[rt->hist_cursor + 1].anchor, norm_anchor) == 0) {
        matched = rt->hist_cursor + 1;
    } else if (rt->hist_cursor >= 0 && rt->hist_count > 1u) {
        for (int32_t dist = 2; dist < (int32_t)rt->hist_count; dist++) {
            int32_t back_i = rt->hist_cursor - dist;
            if (back_i >= 0 &&
                strcmp(rt->hist[back_i].path, norm_path) == 0 &&
                strcmp(rt->hist[back_i].anchor, norm_anchor) == 0) {
                matched = back_i;
                break;
            }
            int32_t fwd_i = rt->hist_cursor + dist;
            if (fwd_i >= 0 && (uint32_t)fwd_i < rt->hist_count &&
                strcmp(rt->hist[fwd_i].path, norm_path) == 0 &&
                strcmp(rt->hist[fwd_i].anchor, norm_anchor) == 0) {
                matched = fwd_i;
                break;
            }
        }
    }

    if (matched >= 0) {
        if (rt->active_route_idx != -2 && ig_node_is_alive(ctx, rt->outlet)) {
            ig_router_capture_scroll(rt);
        }
        rt->hist_cursor = matched;
        float sx = rt->hist[matched].scroll_x;
        float sy = rt->hist[matched].scroll_y;
        rt->nav_in_progress = true;
        ig_router_sync_hist_sigs(rt);
        if (ctx->router_ptr != rt || rt->destroyed) {
            ig_router_finish_nav(rt, false);
            return;
        }
        ig_router_navigate_once(rt, raw_path_or_hash, false, false, false, false, true, sx, sy);
        ig_router_finish_nav(rt, false);
        return;
    }

    /* Genuinely new external URL (address bar edit or CLI --route): push without re-syncing URL. */
    ig_router_navigate_internal(rt, raw_path_or_hash, true, false, false, false, false, 0.0f, 0.0f);
}

void ig_router_on_chunk_ready(ig_ctx_t *ctx, const char *chunk, ig_mount_fn entry_fn) {
    if (!ctx || !ctx->router_ptr || !chunk || !chunk[0]) return;
    if (!entry_fn) {
        ig_router_on_chunk_error(ctx, chunk, "chunk entry function missing");
        return;
    }
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    if (rt->destroyed) return;

    char entry_name[96];
    bool cache_ok = true;
    if (rt->waiting_chunk[0] && strcmp(rt->waiting_chunk, chunk) == 0 && rt->waiting_entry[0]) {
        snprintf(entry_name, sizeof(entry_name), "%s", rt->waiting_entry);
    } else {
        /* Resolve exact chunk_entry from declared routes when a superseded/prefetched chunk completes */
        entry_name[0] = '\0';
        for (uint32_t i = 0u; i < rt->route_count; i++) {
            const ig_router_route_rec_t *rr = &rt->routes[i];
            if (!rr->chunk || strcmp(rr->chunk, chunk) != 0) continue;
            char cand[96];
            ig_router_chunk_entry_name(rr, cand, sizeof(cand));
            if (!entry_name[0]) {
                snprintf(entry_name, sizeof(entry_name), "%s", cand);
            } else if (strcmp(entry_name, cand) != 0) {
                /* Ambiguous shared chunk with multiple distinct entries; wait for explicit request */
                cache_ok = false;
                break;
            }
        }
        if (cache_ok && !entry_name[0]) {
            snprintf(entry_name, sizeof(entry_name), "ig_chunk_%s_mount", chunk);
        }
    }
    if (cache_ok) {
        ig_router_cache_store(rt, chunk, entry_name, entry_fn);
    }

    if (rt->waiting_chunk[0] && strcmp(rt->waiting_chunk, chunk) == 0 &&
        rt->waiting_route_idx >= 0 && rt->waiting_route_idx == rt->active_route_idx &&
        (uint32_t)rt->waiting_route_idx < rt->route_count) {
        const ig_router_route_rec_t *r = &rt->routes[rt->waiting_route_idx];
        void *ud     = r->ud;
        bool restore = rt->waiting_restore_scroll;
        float sx     = rt->waiting_scroll_x;
        float sy     = rt->waiting_scroll_y;
        rt->waiting_chunk[0]  = '\0';
        rt->waiting_entry[0]  = '\0';
        rt->waiting_route_idx = -2;
        rt->last_chunk_failed = false;

        bool outer_nav      = rt->nav_in_progress;
        rt->nav_in_progress = true;
        (void)ig_router_mount_fn_into_outlet(rt, entry_fn, ud, restore, sx, sy);
        ig_router_finish_nav(rt, outer_nav);
    }
}

void ig_router_on_chunk_error(ig_ctx_t *ctx, const char *chunk, const char *err_msg) {
    if (!ctx || !ctx->router_ptr || !chunk || !chunk[0]) return;
    ig_router_rt_t *rt = (ig_router_rt_t *)ctx->router_ptr;
    if (rt->destroyed) return;
    if (rt->waiting_chunk[0] && strcmp(rt->waiting_chunk, chunk) == 0) {
        rt->waiting_chunk[0]  = '\0';
        rt->waiting_entry[0]  = '\0';
        rt->waiting_route_idx = -2;
        rt->active_route_idx  = -2; /* Allow immediate retry of same path */
        rt->last_chunk_failed = true;
        (void)err_msg;
        ig_mount_fn ffn = rt->fallback ? rt->fallback : ig_router_default_fallback;
        void       *fud = rt->fallback ? rt->fallback_ud : NULL;

        bool outer_nav      = rt->nav_in_progress;
        rt->nav_in_progress = true;
        (void)ig_router_mount_fn_into_outlet(rt, ffn, fud, false, 0.0f, 0.0f);
        ig_router_finish_nav(rt, outer_nav);
    }
}

const char *ig_router_chunk_at(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx || !ctx->router_ptr) return NULL;
    const ig_router_rt_t *rt = (const ig_router_rt_t *)ctx->router_ptr;
    if (rt->destroyed || !rt->routes || rt->route_count == 0u) return NULL;
    uint32_t seen = 0u;
    for (uint32_t i = 0u; i < rt->route_count; i++) {
        const char *ch = rt->routes[i].chunk;
        if (!ch || !ch[0]) continue;
        bool dup = false;
        for (uint32_t j = 0u; j < i; j++) {
            const char *prev = rt->routes[j].chunk;
            if (prev && prev[0] && strcmp(prev, ch) == 0) {
                dup = true;
                break;
            }
        }
        if (dup) continue;
        if (seen == idx) return ch;
        seen++;
    }
    return NULL;
}
