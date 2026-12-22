#ifndef IGNITE_UI_SHADER_H
#define IGNITE_UI_SHADER_H

#include "iui_types.h"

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

#define IUI_SHADER_STD_VEC4S   8u
#define IUI_SHADER_PARAM_VEC4S 24u
#define IUI_SHADER_UBO_VEC4S   (IUI_SHADER_STD_VEC4S + IUI_SHADER_PARAM_VEC4S)
#define IUI_SHADER_MAX_PARAMS  (IUI_SHADER_PARAM_VEC4S * 4u)
#define IUI_SHADER_UBO_BYTES   (IUI_SHADER_UBO_VEC4S * 16u)

typedef struct {
    const char     *name;
    const uint32_t *spirv_words;
    uint32_t        spirv_word_count;
    const char     *wgsl_src;
    const char     *glsl_es300_src;
} iui_shader_desc_t;

/* Register a custom fragment shader (deduplicated by `name` if already registered & alive). */
iui_shader_t             iui_shader_register(iui_ctx_t *ctx, const iui_shader_desc_t *desc);
void                     iui_shader_unregister(iui_ctx_t *ctx, iui_shader_t sh);
bool                     iui_shader_is_alive(const iui_ctx_t *ctx, iui_shader_t sh);
const iui_shader_desc_t *iui_shader_get_desc(const iui_ctx_t *ctx, iui_shader_t sh);
uint32_t                 iui_shader_get_version(const iui_ctx_t *ctx, iui_shader_t sh);

/* Per-node shader binding & paint-only uniform parameter updates (0 layout passes!). */
void iui_shader_canvas_set_shader(iui_ctx_t *ctx, iui_node_t node, iui_shader_t shader);
void iui_shader_canvas_set_params(iui_ctx_t *ctx, iui_node_t node,
                                  const float *params, uint32_t float_count);

/* ==================== Scope-Owned Display-Rate Frame Subscriptions ====================
 * Invoked at native display refresh rate (Wayland wl_surface_frame / Browser rAF)
 * ONLY while `active_sig` is true (or NULL) AND `!iui_theme_reduced_motion(ctx)`.
 * Automatically unsubscribed when the owning iui_scope_t disposes (zero leaks/UAF).
 * When no subscriptions are active, backends sleep at 0% idle CPU.
 */

typedef void (*iui_frame_cb_t)(iui_ctx_t *ctx, double now_ms, double dt_sec, void *ud);

iui_frame_sub_t iui_on_frame(iui_ctx_t *ctx, iui_sig_t active_sig, iui_frame_cb_t cb, void *ud);
void            iui_frame_sub_cancel(iui_ctx_t *ctx, iui_frame_sub_t sub);

/* Returns true ONLY if >= 1 live subscription is active AND reduced-motion is false. */
bool iui_ctx_has_active_frame_cbs(const iui_ctx_t *ctx);

/* Advance display-rate frame subscriptions with clamped dt_sec in [0.0..0.05]. */
void iui_ctx_tick_frames(iui_ctx_t *ctx, double now_ms);

/* ==================== Dynamic Resolution Scaling (DRS) ====================
 * Optional per-context render scale [0.25..1.0] for IUI_SHADER_CANVAS passes.
 * UI typography, vectors, frosted glass, and controls remain at 100% native DPI
 * while heavy custom fragment shaders automatically scale their offscreen target
 * and bilinear-upsample in linear light to hold the requested target frame rate.
 */
void  iui_shader_set_render_scale(iui_ctx_t *ctx, float scale);
float iui_shader_render_scale(const iui_ctx_t *ctx);
void  iui_shader_set_dynamic_scale(iui_ctx_t *ctx, bool enabled,
                                   float target_fps, float min_scale);
bool  iui_shader_dynamic_scale_can_step_down(const iui_ctx_t *ctx);
void  iui_ctx_report_frame_ms(iui_ctx_t *ctx, float frame_ms);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_SHADER_H */
