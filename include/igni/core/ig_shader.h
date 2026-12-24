#ifndef IGNI_SHADER_H
#define IGNI_SHADER_H

#include "ig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Cross-Backend Custom GPU Shader Contract ====================
 * Pure ISO C11 shader registry & display-rate frame subscription runtime.
 * Zero Vulkan, Wayland, GL, WebGPU, or OS headers.
 *
 * Fixed 512-byte (32 x vec4, std140) uniform block identical across:
 *   - Vulkan GLSL 450 (SPIR-V, set = 0, binding = 0)
 *   - WebGPU WGSL     (@group(0) @binding(0))
 *   - WebGL2 GLSL ES 3.00 (uniform vec4 u_ubo[32])
 *
 * Standard 8 x vec4 (128 bytes):
 *   0: u_rect_px      (x, y, w, h physical px)
 *   1: u_clip_rect    (x0, y0, x1, y1 physical px)
 *   2: u_clip_radii   (tl, tr, br, bl physical px)
 *   3: u_radii        (tl, tr, br, bl own corner radii in physical px)
 *   4: u_time_dpi     (time_sec, dt_sec, dpi_scale, is_dark)
 *   5: u_flags        (opacity, reduced_motion, pointer_local_x, pointer_local_y)
 *   6: u_theme_bg     (theme surface_base sRGB RGBA)
 *   7: u_theme_accent (theme accent sRGB RGBA)
 *
 * App custom params 24 x vec4 (384 bytes = 96 floats):
 *   8..31: u_params[0..23]
 */

#define IG_SHADER_STD_VEC4S   8u
#define IG_SHADER_PARAM_VEC4S 24u
#define IG_SHADER_UBO_VEC4S   (IG_SHADER_STD_VEC4S + IG_SHADER_PARAM_VEC4S)
#define IG_SHADER_MAX_PARAMS  (IG_SHADER_PARAM_VEC4S * 4u)
#define IG_SHADER_UBO_BYTES   (IG_SHADER_UBO_VEC4S * 16u)

typedef struct {
    const char     *name;
    const uint32_t *spirv_words;
    uint32_t        spirv_word_count;
    const char     *wgsl_src;
    const char     *glsl_es300_src;
    const char     *glsl450_src;
    /* Optional RFC 1951 raw DEFLATE compressed payloads (inflated transparently on register) */
    const uint8_t  *spv_deflate;
    uint32_t        spv_deflate_size;
    uint32_t        spv_raw_size;
    const uint8_t  *wgsl_deflate;
    uint32_t        wgsl_deflate_size;
    uint32_t        wgsl_raw_size;
    const uint8_t  *webgl2_deflate;
    uint32_t        webgl2_deflate_size;
    uint32_t        webgl2_raw_size;
} ig_shader_desc_t;

/* Shared pure-ISO-C11 RFC 1951 raw DEFLATE inflater (zero OS/POSIX/zlib deps).
 * Used by both shader payload decompression and build-time packed read-only tables. */
bool ig_inflate_raw(const uint8_t *src, size_t src_len,
                    uint8_t *dst, size_t dst_cap, size_t *out_len);

/* Register a custom fragment shader (deduplicated by `name` if already registered & alive). */
ig_shader_t             ig_shader_register(ig_ctx_t *ctx, const ig_shader_desc_t *desc);
void                     ig_shader_unregister(ig_ctx_t *ctx, ig_shader_t sh);
bool                     ig_shader_is_alive(const ig_ctx_t *ctx, ig_shader_t sh);
ig_shader_t             ig_shader_find(const ig_ctx_t *ctx, const char *name);
const ig_shader_desc_t *ig_shader_get_desc(const ig_ctx_t *ctx, ig_shader_t sh);
uint32_t                 ig_shader_get_version(const ig_ctx_t *ctx, ig_shader_t sh);

/* Pure-C11 Shader Introspection & Enumeration (for Workbench Shader Studio & DevTools).
 * Dead-code-strips cleanly to 0 bytes in apps that do not call these functions. */
typedef struct {
    ig_shader_t handle;
    uint32_t    id;              /* handle.raw */
    uint32_t    version;
    const char *name;
    const char *source_path;     /* optional .frag path ("" if unset) */
    const char *glsl450_src;     /* optional canonical GLSL 450 source (NULL if unset) */
    bool        has_spirv;
    bool        has_wgsl;
    bool        has_webgl2;
    bool        compile_ok;      /* last compile status (true by default) */
    const char *last_error;      /* "" when compile_ok is true */
    uint32_t    node_count;      /* live IG_NODE_SHADER nodes bound to this shader */
    ig_node_t   primary_node;    /* first live bound IG_NODE_SHADER node (or IG_NODE_NULL) */
    uint32_t    param_count;     /* active uniform float count on primary_node (0..IG_SHADER_MAX_PARAMS) */
    float       params[IG_SHADER_MAX_PARAMS];
    float       drs_scale;       /* active context DRS scale [0.25..1.0] */
    bool        drs_enabled;
    uint32_t    frame_time_us;   /* latest recorded frame time in microseconds */
} ig_shader_info_t;

uint32_t ig_shader_count(const ig_ctx_t *ctx);
bool     ig_shader_get_info(const ig_ctx_t *ctx, uint32_t alive_idx, ig_shader_info_t *out);
void     ig_shader_set_source_path(ig_ctx_t *ctx, ig_shader_t sh, const char *path);
void     ig_shader_set_status(ig_ctx_t *ctx, ig_shader_t sh, bool ok, const char *err_msg);
void     ig_shader_set_frame_time_us(ig_ctx_t *ctx, ig_shader_t sh, uint32_t frame_time_us);
bool     ig_ctx_has_shaders(const ig_ctx_t *ctx);

/* Per-node shader binding & paint-only uniform parameter updates (0 layout passes!). */
void ig_shader_canvas_set_shader(ig_ctx_t *ctx, ig_node_t node, ig_shader_t shader);
void ig_shader_canvas_set_params(ig_ctx_t *ctx, ig_node_t node,
                                  const float *params, uint32_t float_count);

/* ==================== Scope-Owned Display-Rate Frame Subscriptions ====================
 * Invoked at native display refresh rate (Wayland wl_surface_frame / Browser rAF)
 * ONLY while `active_sig` is true (or NULL) AND `!ig_theme_reduced_motion(ctx)`.
 * Automatically unsubscribed when the owning ig_scope_t disposes (zero leaks/UAF).
 * When no subscriptions are active, backends sleep at 0% idle CPU.
 */

typedef void (*ig_frame_cb_t)(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud);

ig_frame_sub_t ig_on_frame(ig_ctx_t *ctx, ig_sig_t active_sig, ig_frame_cb_t cb, void *ud);
void            ig_frame_sub_cancel(ig_ctx_t *ctx, ig_frame_sub_t sub);

/* Returns true ONLY if >= 1 live subscription is active AND reduced-motion is false. */
bool ig_ctx_has_active_frame_cbs(const ig_ctx_t *ctx);

/* Advance display-rate frame subscriptions with clamped dt_sec in [0.0..0.05]. */
void ig_ctx_tick_frames(ig_ctx_t *ctx, double now_ms);

/* ==================== Dynamic Resolution Scaling (DRS) ====================
 * Optional per-context render scale [0.25..1.0] for IG_SHADER_CANVAS passes.
 * UI typography, vectors, frosted glass, and controls remain at 100% native DPI
 * while heavy custom fragment shaders automatically scale their offscreen target
 * and bilinear-upsample in linear light to hold the requested target frame rate.
 */
void  ig_shader_set_render_scale(ig_ctx_t *ctx, float scale);
float ig_shader_render_scale(const ig_ctx_t *ctx);
void  ig_shader_set_dynamic_scale(ig_ctx_t *ctx, bool enabled,
                                   float target_fps, float min_scale);
bool  ig_shader_dynamic_scale_can_step_down(const ig_ctx_t *ctx);
void  ig_ctx_report_frame_ms(ig_ctx_t *ctx, float frame_ms);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_SHADER_H */
