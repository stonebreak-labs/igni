/* Lazy Shared-Memory WebAssembly Route Chunk: Swampbox Music Player (#/examples/music-player) */
#define IG_WASM_CHUNK 1
#define IG_WASM_CHUNK_EX_MUSIC 1
#include "../site_view_examples.h"

__attribute__((visibility("default"), export_name("ig_chunk_ex_music_mount")))
void ig_chunk_ex_music_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    examples_mount_section(ctx, parent, ud);
}
