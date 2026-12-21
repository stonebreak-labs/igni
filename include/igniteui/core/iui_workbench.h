#ifndef IGNITE_UI_WORKBENCH_H
#define IGNITE_UI_WORKBENCH_H

#include "iui_types.h"
#include "iui_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI v1.0 — Sub-Second .so Hot-Reload Workbench Module ABI (Pure ISO C11)
 *
 * Modules export `iui_workbench_entry(void)` returning a static descriptor.
 * When the .so is recompiled, `ignite-ui-workbench` disposes the module's owned
 * reactive scope, reloads the .so, preserves `state` intact when `state_size`
 * matches, calls `on_reload`, and remounts cleanly.
 */

#define IGNITE_UI_WORKBENCH_ABI_VERSION 10000u

#if defined(__GNUC__) || defined(__clang__)
#define IUI_WORKBENCH_EXPORT __attribute__((visibility("default")))
#else
#define IUI_WORKBENCH_EXPORT
#endif

typedef struct iui_workbench_module {
    uint32_t    abi_version;
    uint32_t    state_size;
    const char *title;
    void      (*on_init)(iui_ctx_t *ctx, void *state);
    void      (*on_mount)(iui_ctx_t *ctx, iui_node_t root, void *state);
    void      (*on_reload)(iui_ctx_t *ctx, void *state, uint32_t reload_gen);
    bool      (*on_tick)(iui_ctx_t *ctx, float dt_sec, void *state);
    void      (*on_route)(iui_ctx_t *ctx, const char *hash, void *state);
} iui_workbench_module_t;

typedef const iui_workbench_module_t *(*iui_workbench_entry_fn)(void);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_WORKBENCH_H */
