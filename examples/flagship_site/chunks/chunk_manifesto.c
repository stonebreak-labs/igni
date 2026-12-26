/* Lazy Shared-Memory WebAssembly Route Chunk: Manifesto (#/manifesto) */
#define IG_WASM_CHUNK 1
#include "../site_view_manifesto.h"

__attribute__((visibility("default"), export_name("ig_chunk_manifesto_init_audit")))
void ig_chunk_manifesto_init_audit(ig_ctx_t *ctx) {
    site_app_t *app = (site_app_t *)ig_use_context(ctx, IG_CONTEXT_KEY("site_app"));
    if (app) {
        app->audit_window_fn = ig_audit_window;
        app->devtools_act_fn = site_devtools_real_act;
    }
}

__attribute__((visibility("default"), export_name("ig_chunk_manifesto_init_devtools")))
void ig_chunk_manifesto_init_devtools(ig_ctx_t *ctx, site_app_t *app, uint32_t action) {
    if (!app) app = (site_app_t *)ig_use_context(ctx, IG_CONTEXT_KEY("site_app"));
    if (!app) return;
    app->audit_window_fn = ig_audit_window;
    app->devtools_act_fn = site_devtools_real_act;
    site_devtools_real_act(ctx, app, action);
}

__attribute__((visibility("default"), export_name("ig_chunk_manifesto_mount")))
void ig_chunk_manifesto_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    if (ud) {
        ((site_app_t *)ud)->audit_window_fn = ig_audit_window;
        ((site_app_t *)ud)->devtools_act_fn = site_devtools_real_act;
    }
    manifesto_mount_section(ctx, parent, ud);
}
