/* Lazy Shared-Memory WebAssembly Route Chunk: Shader Playground (#/components/shader-playground) */
#define IG_WASM_CHUNK 1
#define IG_WASM_CHUNK_SHADER_PG 1
#define IG_SITE_BLOB_DEFLATE_WASM 1
#include "../site_state.h"
#include "site_data/site_components_blob_z.h"
#include "../site_view_components.h"

__attribute__((visibility("default"), export_name("ig_chunk_shader_pg_mount")))
void ig_chunk_shader_pg_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    components_mount_section(ctx, parent, ud);
}
