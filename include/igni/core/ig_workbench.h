#ifndef IGNI_WORKBENCH_H
#define IGNI_WORKBENCH_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Igni v1.0 — Sub-Second .so Hot-Reload Workbench Module ABI (Pure ISO C11)
 *
 * Modules export `ig_workbench_entry(void)` returning a static descriptor.
 * When the .so is recompiled, `igni workbench` disposes the module's owned
 * reactive scope, reloads the .so, preserves `state` intact when `state_size`
 * matches, calls `on_reload`, and remounts cleanly.
 */

#define IGNI_WORKBENCH_ABI_VERSION 10000u

#if defined(__GNUC__) || defined(__clang__)
#define IG_WORKBENCH_EXPORT __attribute__((visibility("default")))
#else
#define IG_WORKBENCH_EXPORT
#endif

typedef struct ig_workbench_module {
    uint32_t    abi_version;
    uint32_t    state_size;
    const char *title;
    void      (*on_init)(ig_ctx_t *ctx, void *state);
    void      (*on_mount)(ig_ctx_t *ctx, ig_node_t root, void *state);
    void      (*on_reload)(ig_ctx_t *ctx, void *state, uint32_t reload_gen);
    bool      (*on_tick)(ig_ctx_t *ctx, float dt_sec, void *state);
    void      (*on_route)(ig_ctx_t *ctx, const char *hash, void *state);
    void      (*on_unmount)(ig_ctx_t *ctx, void *state);
    void      (*on_destroy)(ig_ctx_t *ctx, void *state);
} ig_workbench_module_t;

typedef const ig_workbench_module_t *(*ig_workbench_entry_fn)(void);

/* ==================== Native Workbench A/B Review Registry (Pure ISO C11) ====================
 * Zero-cost in shipping builds: when ig_ab_enable(ctx, true) has NOT been called
 * (all native & WASM production apps), ig_ab_register() returns a NULL signal with
 * zero heap allocation and zero signals, and ig_ab_get() immediately returns fallback_idx.
 * Inside `igni workbench`, items survive .so hot-reloads in root_scope so live option
 * flips, scene-graph diffing, Peek Original, and option-tagged pins work seamlessly.
 */

#define IG_AB_MAX_ITEMS   32u
#define IG_AB_MAX_OPTIONS 6u

typedef struct {
    const char        *id;           /* stable key across hot-reloads, e.g. "home_hero_copy" */
    const char        *title;        /* human title, e.g. "Home Hero Copy" */
    const char        *description;  /* optional 1-line summary */
    const char        *route;        /* route to auto-navigate to, e.g. "#/" */
    const char        *scroll_to;    /* optional visible/a11y label to scroll into view */
    const char *const *options;      /* 2..IG_AB_MAX_OPTIONS labels; index 0 = Original/Baseline */
    const char *const *option_notes; /* optional 1-line rationale per option (may be NULL) */
    uint32_t           option_count;
    int32_t            default_idx;  /* 0 in production */
} ig_ab_spec_t;

typedef struct {
    char      id[64];
    char      title[96];
    char      description[256];
    char      route[128];
    char      scroll_to[128];
    char      options[IG_AB_MAX_OPTIONS][64];
    char      option_notes[IG_AB_MAX_OPTIONS][160];
    uint32_t  option_count;
    int32_t   selected_idx;  /* 0..option_count-1 */
    int32_t   picked_idx;    /* -1 = unpicked, >= 0 = picked winner */
    ig_sig_t  sig;           /* root-scope i32 signal (survives .so hot-reloads) */
    ig_node_t marked_node;   /* optional target node marked by view (cleared on reload) */
} ig_ab_item_info_t;

void         ig_ab_enable(ig_ctx_t *ctx, bool enabled);
bool         ig_ab_is_enabled(const ig_ctx_t *ctx);
ig_sig_i32_t ig_ab_register(ig_ctx_t *ctx, const ig_ab_spec_t *spec);
ig_sig_i32_t ig_ab_signal(ig_ctx_t *ctx, const char *id);
int32_t      ig_ab_get(ig_ctx_t *ctx, const char *id, int32_t fallback_idx);
void         ig_ab_mark_node(ig_ctx_t *ctx, const char *id, ig_node_t node);

/* Workbench host query / mutation helpers */
uint32_t     ig_ab_count(const ig_ctx_t *ctx);
int32_t      ig_ab_active_idx(const ig_ctx_t *ctx);
void         ig_ab_set_active_idx(ig_ctx_t *ctx, int32_t idx);
bool         ig_ab_item_info(const ig_ctx_t *ctx, uint32_t idx, ig_ab_item_info_t *out);
bool         ig_ab_set_option(ig_ctx_t *ctx, uint32_t idx, int32_t option_idx);
bool         ig_ab_pick_option(ig_ctx_t *ctx, uint32_t idx, int32_t option_idx);
void         ig_ab_clear_picks(ig_ctx_t *ctx);
void         ig_ab_begin_reload(ig_ctx_t *ctx);
void         ig_ab_end_reload(ig_ctx_t *ctx);
ig_sig_t     ig_ab_version_signal(ig_ctx_t *ctx);
uint64_t     ig_ab_node_visual_hash(const ig_ctx_t *ctx, ig_node_t node);
bool         ig_ab_preview_set_now(ig_ctx_t *ctx, ig_sig_t sig, int32_t value);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_WORKBENCH_H */
