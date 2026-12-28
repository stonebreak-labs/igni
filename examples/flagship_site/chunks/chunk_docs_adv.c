/* Lazy Shared-Memory WebAssembly Route Chunk: Advanced Handbook Chapters (#/docs/async-data..custom-components) */
#define IG_WASM_CHUNK 1
#define IG_WASM_CHUNK_DOCS_ADV 1
#define IG_SITE_BLOB_DEFLATE_WASM 1
#include "../site_state.h"
#include "site_data/site_docs_blob_z.h"
#include "../site_view_docs.h"

__attribute__((visibility("default"), export_name("ig_chunk_docs_adv_mount")))
void ig_chunk_docs_adv_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    docs_mount_section(ctx, parent, ud);
}
