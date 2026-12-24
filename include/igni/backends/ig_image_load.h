#ifndef IGNI_IMAGE_LOAD_H
#define IGNI_IMAGE_LOAD_H

#include "../core/ig_types.h"
#include "../core/ig_image.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Opt-In Platform Image Loader (Outside libigni_core) ====================
 * Keeps all image codec dependencies (libpng16, optional libjpeg / libwebp on Linux;
 * native browser createImageBitmap() on WebAssembly) strictly outside pure ISO C11 core.
 */

typedef void (*ig_image_load_cb_t)(ig_ctx_t *ctx, ig_image_t img,
                                   uint32_t w, uint32_t h, bool ok, void *ud);

/* Synchronous native decoders (Linux: PNG via libpng16 + optional JPEG/WebP;
 * returns IG_IMAGE_NULL on WebAssembly where decoding is asynchronous).
 */
ig_image_t ig_image_load_file(ig_ctx_t *ctx, const char *path, uint32_t flags);
ig_image_t ig_image_load_mem(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags);

/* Cross-platform asynchronous loaders:
 *   - WebAssembly: native browser fetch() + createImageBitmap() -> zero decoder bytes in .wasm!
 *   - Native Linux: decodes immediately via libpng16/JPEG/WebP and invokes `cb` (for local paths
 *     or `file://` URLs in ig_image_load_url_async, and raw encoded bytes in ig_image_load_mem_async).
 */
bool ig_image_load_url_async(ig_ctx_t *ctx, const char *url, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud);
bool ig_image_load_mem_async(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_IMAGE_LOAD_H */
