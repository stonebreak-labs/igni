#ifndef IGNI_IMAGE_LOAD_H
#define IGNI_IMAGE_LOAD_H

#include "../core/ig_types.h"
#include "../core/ig_image.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Opt-In Platform Image Loader (Outside libigni_core) ====================
 * Keeps all image codec & network cache dependencies (libpng16, optional libjpeg / libwebp,
 * POSIX HTTP + runtime libcurl HTTPS + $XDG_CACHE_HOME SHA-256 disk cache on Linux;
 * native browser fetch() + createImageBitmap() on WebAssembly) strictly outside ISO C11 core.
 */

typedef void (*ig_image_load_cb_t)(ig_ctx_t *ctx, ig_image_t img,
                                   uint32_t w, uint32_t h, bool ok, void *ud);
typedef void (*ig_image_load_cancel_fn)(ig_ctx_t *ctx, void *ud);

/* Optional scope-lifetime & cancellation controls for ig_image_load_url_async_ex(). */
typedef struct {
    ig_scope_t              owner_scope; /* non-null: bind cancellation to this scope instead of current scope */
    ig_image_load_cancel_fn on_cancel;   /* optional: invoked if owner scope disposes before cb runs */
} ig_image_load_url_opts_t;

/* Synchronous native decoders (Linux: PNG via libpng16 + optional JPEG/WebP;
 * returns IG_IMAGE_NULL on WebAssembly where decoding is asynchronous).
 */
ig_image_t ig_image_load_file(ig_ctx_t *ctx, const char *path, uint32_t flags);
ig_image_t ig_image_load_mem(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags);

/* Cross-platform asynchronous loaders:
 *   - WebAssembly: native browser fetch() + createImageBitmap() -> zero decoder bytes in .wasm!
 *   - Native Linux: local paths & `file://` decode immediately; `http://` & `https://` URLs
 *     check `$XDG_CACHE_HOME/igni/img/<sha256>.img` first and fetch/decode off-thread on a
 *     non-blocking worker pool, delivering `cb` cleanly on the UI thread (scope- & hot-reload-safe).
 */
bool ig_image_load_url_async(ig_ctx_t *ctx, const char *url, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud);
bool ig_image_load_url_async_ex(ig_ctx_t *ctx, const char *url, uint32_t flags,
                                 const ig_image_load_url_opts_t *opts,
                                 ig_image_load_cb_t cb, void *ud);
bool ig_image_load_mem_async(ig_ctx_t *ctx, const uint8_t *bytes, size_t len, uint32_t flags,
                              ig_image_load_cb_t cb, void *ud);
uint32_t ig_image_load_active_count(void);

/* Extract a vibrant, WCAG-calibrated accent color (sRGB, alpha=1.0) from raw RGBA8 pixels,
 * ready to pass straight into `ig_set(ctx, accent_sig, col)`.
 */
ig_rgba_t ig_image_extract_accent(const uint8_t *rgba, uint32_t w, uint32_t h);

/* Retrieve the WCAG-calibrated accent color automatically extracted when `img` was loaded
 * via `ig_image_load_file`, `ig_image_load_mem`, or `ig_image_load_url_async`.
 */
ig_rgba_t ig_image_last_accent(ig_image_t img);

/* Register a pre-created GPU texture (for example procedural artwork or an embedded asset)
 * under a logical URI (such as "art://0") so declarative `IMAGE(0u, .url = uri, ...)` and
 * `.url_sig` resolve instantaneously in both native Vulkan and browser WASM with zero I/O.
 * If `take_ownership` is true, the URL cache destroys `img` on context cleanup.
 */
bool ig_image_register_url_alias(ig_ctx_t *ctx, const char *uri,
                                 ig_image_t img, ig_rgba_t accent, bool take_ownership);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_IMAGE_LOAD_H */
