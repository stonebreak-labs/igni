#ifndef IGNI_ROUTER_H
#define IGNI_ROUTER_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_builder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Declarative Pure-C11 Router & Lazy WASM Splitting ====================
 * Zero OS/POSIX/GPU headers, zero bundler dependencies.
 * Supports Hash (#/docs/layout) and HTML5 History (/docs/layout) modes, :param extraction,
 * #anchor section scrolling, unified native/browser Back/Forward history with per-entry
 * scroll restoration, scoped mount/dispose, hover/focus chunk prefetching, and shared-memory
 * side .wasm route chunks on WebAssembly (direct zero-overhead linking on native Linux).
 */

typedef enum {
    IG_ROUTE_HASH    = 0, /* #/docs/layout (default — zero-config static hosting like GitHub Pages) */
    IG_ROUTE_HISTORY = 1  /* /docs/layout (HTML5 pushState — for servers / Cloudflare Pages) */
} ig_route_mode_t;

typedef struct {
    const char   *path;        /* e.g. "/", "/manifesto", "/docs/:slug", "/components/:slug" */
    const char   *title;       /* optional window / document.title */
    ig_mount_fn   mount;       /* direct mount fn (always used on native; used on WASM when chunk == NULL) */
    void         *ud;
    const char   *chunk;       /* optional lazy WASM chunk name, e.g. "docs", "benchmarks", "examples" */
    const char   *chunk_entry; /* optional exported symbol name in chunk (defaults to "ig_chunk_<chunk>_mount") */
    bool          reuse;       /* if true, navigating across routes sharing mount/chunk keeps shell mounted */
} ig_route_t;

typedef struct {
    const ig_route_t *routes;
    uint32_t          count;
    ig_route_mode_t   mode;          /* default IG_ROUTE_HASH */
    const char       *initial_path;  /* default "/" */
    ig_mount_fn       fallback;      /* 404 / unmatched route mount */
    void             *fallback_ud;
    ig_mount_fn       loading;       /* optional clean loading view while a cold WASM chunk downloads */
    void             *loading_ud;
    void            (*on_change)(ig_ctx_t *ctx, const char *path, void *ud);
    void             *on_change_ud;
} ig_router_t;

/* Mounts a router outlet inside `parent` (or current builder parent via IG_ROUTER). */
ig_node_t ig_router(ig_ctx_t *ctx, ig_node_t parent, const ig_router_t *spec);
ig_node_t ig_build_router(ig_ctx_t *ctx, const ig_router_t *spec);

/* Navigation, history & route queries */
void        ig_router_go(ig_ctx_t *ctx, const char *path);
void        ig_router_replace(ig_ctx_t *ctx, const char *path);
bool        ig_router_back(ig_ctx_t *ctx);
bool        ig_router_forward(ig_ctx_t *ctx);
bool        ig_router_can_back(const ig_ctx_t *ctx);
bool        ig_router_can_forward(const ig_ctx_t *ctx);
ig_sig_t    ig_router_can_back_sig(const ig_ctx_t *ctx);
ig_sig_t    ig_router_can_forward_sig(const ig_ctx_t *ctx);
const char *ig_router_path(const ig_ctx_t *ctx);
const char *ig_router_anchor(const ig_ctx_t *ctx);
const char *ig_router_param(const ig_ctx_t *ctx, const char *name);
ig_sig_t    ig_router_path_signal(const ig_ctx_t *ctx);
void        ig_router_set_title(ig_ctx_t *ctx, const char *title);

/* Named section anchors (#anchor scrolling) */
void        ig_router_set_anchor(ig_ctx_t *ctx, ig_node_t node, const char *anchor);
void        ig_router_scroll_to_anchor(ig_ctx_t *ctx, const char *anchor);

/* Hover/focus chunk prefetching (instant no-op on native; background fetch+compile on WASM) */
void        ig_router_prefetch(ig_ctx_t *ctx, const char *path);
void        ig_router_wire_prefetch(ig_ctx_t *ctx, ig_node_t node, const char *path);

/* External route sync (browser popstate/hashchange, CLI --route, Workbench hot-reload) */
void        ig_router_handle_external(ig_ctx_t *ctx, const char *raw_path_or_hash);

/* Backend chunk loader callbacks & enumerator (invoked by WASM host for lazy route chunks) */
void        ig_router_on_chunk_ready(ig_ctx_t *ctx, const char *chunk, ig_mount_fn entry_fn);
void        ig_router_on_chunk_error(ig_ctx_t *ctx, const char *chunk, const char *err_msg);
const char *ig_router_chunk_at(const ig_ctx_t *ctx, uint32_t idx);

/* Declarative pure-C11 macro */
#define IG_ROUTER(...) ig_build_router(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_ROUTER_H */
