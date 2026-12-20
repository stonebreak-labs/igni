#ifndef IGNITE_UI_WORKBENCH_H
#define IGNITE_UI_WORKBENCH_H

#include "iui_app.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI — Hot-Reloadable Prototype Module ABI (.so)
 *
 * Export `const iui_workbench_module_t *iui_workbench_entry(void)` from a
 * shared library to iterate on live UI code in < 200ms while preserving
 * application state across reloads.
 */

typedef struct {
    uint32_t    abi_version;   /* Must be IGNITE_UI_ABI_VERSION */
    uint32_t    state_size;    /* Host allocates and preserves state across reloads while unchanged */
    const char *title;
    void (*on_init)(iui_app_t *app, void *state);
    void (*on_reload)(iui_app_t *app, void *state, uint32_t reload_gen);
    void (*on_frame)(iui_app_t *app, iui_ctx_t *ctx, void *state, float w, float h);
    bool (*on_key)(iui_app_t *app, void *state, const iui_key_event_t *ev);
    void (*on_palette_cmd)(iui_app_t *app, void *state, uint32_t cmd_id);
} iui_workbench_module_t;

typedef const iui_workbench_module_t *(*iui_workbench_entry_fn)(void);

#define IUI_WORKBENCH_EXPORT __attribute__((visibility("default")))

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_WORKBENCH_H */
