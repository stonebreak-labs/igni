/* Lazy Shared-Memory WebAssembly Route Chunk: Real App Examples (#/examples/:slug) */
#define IG_WASM_CHUNK 1
#include "../site_view_examples.h"

__attribute__((visibility("default"), export_name("ig_chunk_examples_mount")))
void ig_chunk_examples_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    examples_mount_section(ctx, parent, ud);
}
