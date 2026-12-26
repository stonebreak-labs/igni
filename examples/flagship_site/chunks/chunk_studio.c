/* Lazy Shared-Memory WebAssembly Route Chunk: Live C11 Studio (#/studio) */
#define IG_WASM_CHUNK 1
#define IG_SITE_BLOB_DEFLATE_WASM 1
#include "site_data/site_studio_demos_blob_z.h"
#include "../site_view_studio.h"

__attribute__((visibility("default"), export_name("ig_chunk_studio_mount")))
void ig_chunk_studio_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    if (ud) ((site_app_t *)ud)->audit_window_fn = ig_audit_window;
    studio_mount_section(ctx, parent, ud);
}
