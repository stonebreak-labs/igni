#include "ig_builder.h"

/*
 * Pure-ISO-C11 weak fallback for `ig_build_image_url_`, packaged strictly inside
 * standalone `libigni_core.a` (never inside `libigni.a`, `libigni_release.a`, or
 * `ig_core_unity.c`).
 *
 * Allows pure-core binaries & `-O0`/`-O1` tests linking only `libigni_core.a` to
 * call `IG_IMAGE()` without pulling in OS/network/codec decoders, while any native
 * or WASM target linking `ig_image_load.o` overrides this with the strong symbol.
 */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((weak))
#endif
ig_node_t ig_build_image_url_(ig_ctx_t *ctx, const ig_image_spec_t *spec) {
    return ig_build_image_plain_(ctx, 0u, spec);
}
