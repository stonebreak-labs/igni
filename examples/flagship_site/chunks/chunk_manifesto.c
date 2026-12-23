/* Lazy Shared-Memory WebAssembly Route Chunk: Manifesto (#/manifesto) */
#define IG_WASM_CHUNK 1
#include "../site_view_manifesto.h"

__attribute__((visibility("default"), export_name("ig_chunk_manifesto_mount")))
void ig_chunk_manifesto_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    manifesto_mount_section(ctx, parent, ud);
}
