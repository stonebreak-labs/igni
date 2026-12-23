/* Lazy Shared-Memory WebAssembly Route Chunk: Benchmarks & Stress (#/benchmarks) */
#define IG_WASM_CHUNK 1
#include "../site_view_benchmarks.h"

__attribute__((visibility("default"), export_name("ig_chunk_benchmarks_mount")))
void ig_chunk_benchmarks_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    bench_mount_section(ctx, parent, ud);
}
