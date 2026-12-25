#ifndef IGNI_IMAGE_H
#define IGNI_IMAGE_H

#include "ig_types.h"
#include "ig_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Direct-to-Metal GPU Image & External Surface API ====================
 * 100% pure ISO C11, zero OS, POSIX, Vulkan, WebGPU, WebGL, or image-decoder headers.
 * Self-contained dead-code-stripped subsystem: apps that never call `ig_image_*`
 * pay 0 bytes in freestanding WASM and 0 bytes in hot per-node SoA slabs.
 */

/* 32-bit generational GPU texture handle (12-bit generation | 20-bit slot index; 0 = NULL).
 * Directly compatible with `IG_IMAGE(img, ...)` and `ig_node_set_image(ctx, node, img, ...)`.
 */
typedef uint32_t ig_image_t;

#define IG_IMAGE_NULL ((ig_image_t)0u)

static inline bool ig_image_is_null(ig_image_t h) { return h == 0u; }
static inline bool ig_image_eq(ig_image_t a, ig_image_t b) { return a == b; }

/* Convenience aliases matching ig_image_fit_t in ig_scene.h */
#define IG_IMAGE_FIT_CONTAIN IG_FIT_CONTAIN
#define IG_IMAGE_FIT_COVER   IG_FIT_COVER
#define IG_IMAGE_FIT_FILL    IG_FIT_FILL

/* Texture creation & sampling flags */
#define IG_IMAGE_NONE        0u
#define IG_IMAGE_MIPMAP      (1u << 0) /* Generate GPU mipmap chain for crisp downscaling & blur */
#define IG_IMAGE_LINEAR      (1u << 1) /* Bilinear/trilinear filtering (default) */
#define IG_IMAGE_NEAREST     (1u << 2) /* Nearest-neighbor filtering (pixel art / crisp masks) */
#define IG_IMAGE_CLAMP       (1u << 3) /* Clamp-to-edge UV addressing (default) */
#define IG_IMAGE_REPEAT      (1u << 4) /* Repeat UV addressing */
#define IG_IMAGE_SRGB        (1u << 5) /* Source RGBA8 pixels are sRGB-encoded (default) */
#define IG_IMAGE_DATA_LINEAR (1u << 6) /* Source RGBA8 pixels are already linear-light */
#define IG_IMAGE_PREMUL      (1u << 7) /* Source RGBA8 pixels are premultiplied alpha */

#define IG_IMAGE_MAX_DIM     16384u

/* Platform-opaque zero-copy external GPU surface descriptor */
typedef enum {
    IG_EXT_IMAGE_NONE = 0,
    IG_EXT_IMAGE_DMABUF,      /* Linux DMA-BUF fd + plane stride/offset + DRM fourcc/modifier */
    IG_EXT_IMAGE_VK_IMAGE,    /* Native Vulkan VkImage / VkImageView handles (opaque uint64_t) */
    IG_EXT_IMAGE_WEB_HANDLE   /* Browser external handle (ImageBitmap / HTMLVideoElement / GPUExternalTexture) */
} ig_external_image_kind_t;

typedef struct ig_external_image_desc {
    ig_external_image_kind_t kind;
    uint32_t width;
    uint32_t height;
    uint32_t flags;             /* IG_IMAGE_* flags */

    /* IG_EXT_IMAGE_DMABUF */
    int32_t  dmabuf_fd;         /* >= 0 valid DMA-BUF file descriptor */
    uint32_t dmabuf_offset;     /* plane 0 byte offset */
    uint32_t dmabuf_stride;     /* plane 0 row pitch in bytes */
    uint32_t drm_fourcc;        /* DRM_FORMAT_* 4CC (0 defaults to ABGR8888 / RGBA8) */
    uint64_t drm_modifier;      /* DRM_FORMAT_MOD_* (0 = linear, 0x00ffffffffffffffULL = invalid/implicit) */
    bool     take_fd_ownership; /* true = backend closes dmabuf_fd on destroy */

    /* IG_EXT_IMAGE_VK_IMAGE */
    uint64_t vk_image;          /* (uint64_t)(uintptr_t)VkImage (optional if vk_image_view provided) */
    uint64_t vk_image_view;     /* (uint64_t)(uintptr_t)VkImageView */
    uint32_t vk_format;         /* VkFormat numeric value (0 = VK_FORMAT_R8G8B8A8_UNORM) */
    uint32_t vk_layout;         /* VkImageLayout numeric value (0 = SHADER_READ_ONLY_OPTIMAL) */

    /* IG_EXT_IMAGE_WEB_HANDLE */
    uint32_t web_handle_id;     /* Non-zero JS external image registry ID */
} ig_external_image_desc_t;

/* Exact aspect-ratio fit destination rectangle & normalized UV crop coordinates */
typedef struct {
    ig_rect_t dst_rect;
    float     u0;
    float     v0;
    float     u1;
    float     v1;
} ig_image_fit_rect_t;

ig_image_fit_rect_t ig_image_compute_fit(ig_rect_t box, uint32_t img_w, uint32_t img_h,
                                          ig_image_fit_t fit);

/* ==================== GPU Texture Lifecycle ==================== */

/* Create a GPU RGBA8 texture from tight-packed (w * h * 4 bytes) pixel data.
 * Caller may free `pixels` immediately after this call returns.
 */
ig_image_t ig_image_create_rgba8(ig_ctx_t *ctx, const uint8_t *pixels,
                                  uint32_t w, uint32_t h, uint32_t flags);

/* Fast in-place replacement of an existing RGBA8 texture (reuses GPU storage & descriptors
 * with zero reallocation churn when dimensions match; reallocates cleanly when w/h change).
 */
bool       ig_image_update_rgba8(ig_ctx_t *ctx, ig_image_t img,
                                  const uint8_t *pixels, uint32_t w, uint32_t h);

/* Import a zero-copy external GPU surface (DMA-BUF, VkImage, or browser external handle). */
ig_image_t ig_image_create_external(ig_ctx_t *ctx, const ig_external_image_desc_t *desc);

/* Destroy GPU texture and invalidate all generational handles referencing it. */
void       ig_image_destroy(ig_ctx_t *ctx, ig_image_t img);

/* Query texture liveness, dimensions, creation flags, and mutation version. */
bool       ig_image_is_alive(const ig_ctx_t *ctx, ig_image_t img);
bool       ig_image_info(const ig_ctx_t *ctx, ig_image_t img, uint32_t *out_w, uint32_t *out_h);
uint32_t   ig_image_flags(const ig_ctx_t *ctx, ig_image_t img);
uint32_t   ig_image_version(const ig_ctx_t *ctx, ig_image_t img);
bool       ig_image_is_external(const ig_ctx_t *ctx, ig_image_t img);

/* Attach automatic `ig_image_destroy()` cleanup to the currently active `ig_scope_t`. */
void       ig_image_own_in_scope(ig_ctx_t *ctx, ig_image_t img);

/* ==================== Node Image FX & Custom Shader Binding ==================== */

/* Configure hardware blurred/tinted image backdrop effects on an IG_NODE_IMAGE (0 layout passes!).
 *   blur_px    : 0 = sharp; > 0 = GPU mip-assisted multi-tap Gaussian blur radius in logical px
 *   saturation : 0.0 = grayscale, 1.0 = neutral, > 1.0 = vibrant (clamped to [0..3])
 *   tint       : multiplicative linear-light tint RGBA (use ig_rgba(1,1,1,1) for neutral)
 */
void       ig_node_set_image_fx(ig_ctx_t *ctx, ig_node_t node,
                                 float blur_px, float saturation, ig_rgba_t tint);

/* Bind an optional `ig_image_t` texture to an `IG_NODE_SHADER` (`IG_SHADER_CANVAS`) so custom
 * shaders can sample it via `u_image` (set=0, binding=1 in GLSL 450; binding=2/3 in WGSL;
 * `uniform sampler2D u_image` unit 0 in WebGL2). For a secondary texture (`u_image_b`,
 * set=0, binding=2 in GLSL 450; binding=4/5 in WGSL; unit 1 in WebGL2), use
 * `ig_shader_canvas_set_image_b()`. Paint-only update (0 layout passes!).
 */
void       ig_shader_canvas_set_image(ig_ctx_t *ctx, ig_node_t node, ig_image_t img);
void       ig_shader_canvas_set_image_b(ig_ctx_t *ctx, ig_node_t node, ig_image_t img);
/* Scope-owned reactive bindings from an i32 signal storing an ig_image_t handle (paint-only). */
void       ig_shader_canvas_bind_image(ig_ctx_t *ctx, ig_node_t node, ig_sig_t image_sig);
void       ig_shader_canvas_bind_image_b(ig_ctx_t *ctx, ig_node_t node, ig_sig_t image_b_sig);

/* ==================== Deferred-Sync Backend Helper (WASM / Custom Backends) ==================== */

typedef enum {
    IG_IMAGE_SYNC_CREATE_RGBA8 = 1,
    IG_IMAGE_SYNC_UPDATE_RGBA8 = 2,
    IG_IMAGE_SYNC_CREATE_EXT   = 3,
    IG_IMAGE_SYNC_DESTROY      = 4
} ig_image_sync_op_t;

typedef struct {
    ig_image_sync_op_t        op;
    ig_image_t                img;
    uint32_t                  w;
    uint32_t                  h;
    uint32_t                  flags;
    const uint8_t            *pixels; /* valid during callback only */
    ig_external_image_desc_t  ext;
} ig_image_sync_rec_t;

typedef void (*ig_image_sync_cb_t)(const ig_image_sync_rec_t *rec, void *ud);

/* Drain pending deferred image uploads/updates/destroys (for backends without immediate vtable
 * upload hooks, such as freestanding WASM) and release temporary CPU staging buffers immediately.
 */
uint32_t   ig_image_drain_pending(ig_ctx_t *ctx, ig_image_sync_cb_t cb, void *ud);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_IMAGE_H */
