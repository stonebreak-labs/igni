#ifndef IGNI_RENDER_PLAN_H
#define IGNI_RENDER_PLAN_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_vector.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IG_CMD_RECT = 0,
    IG_CMD_SHADOW,
    IG_CMD_TEXT,
    IG_CMD_ICON,
    IG_CMD_IMAGE,
    IG_CMD_VECTOR_PATH,
    IG_CMD_BACKDROP_BLUR,
    IG_CMD_SHADER,
    IG_CMD_CLIP_PUSH,
    IG_CMD_CLIP_POP,
    IG_CMD_LAYER_PUSH,
    IG_CMD_LAYER_POP
} ig_cmd_kind_t;

typedef struct {
    ig_cmd_kind_t kind;
    ig_node_t     node;
    ig_rect_t     rect;
    ig_radii_t    radius;
    ig_rgba_t     color;
    ig_rgba_t     border_color;
    float          border_w;
    float          opacity;
    float          inner_rim;
    float          tactile_sheen;
    float          light_perim;

    /* Gradient (for IG_CMD_RECT when bg_kind == LINEAR/RADIAL) */
    ig_bg_kind_t   bg_kind;
    float           grad_angle_deg;
    uint8_t         grad_stop_count;
    ig_grad_stop_t grad_stops[4];

    /* Shadow (for IG_CMD_SHADOW) */
    float          shadow_ox;
    float          shadow_oy;
    float          shadow_blur;
    float          shadow_spread;

    /* Blur (for IG_CMD_BACKDROP_BLUR) */
    float          blur_px;
    bool           glass_crystal;
    float          glass_bevel_px;

    /* Text (for IG_CMD_TEXT) */
    uint32_t       text_offset;  /* offset into plan->text_arena */
    uint32_t       text_len;
    uint32_t       span_offset;  /* offset into plan->spans */
    uint32_t       span_count;
    float          font_px;
    uint8_t        font_weight;  /* 0=regular(400), 1=medium(500), 2=semibold(600), 3=bold(700) */
    uint8_t        text_align;   /* ig_text_align_t: 0=left, 1=center, 2=right */
    bool           monospace;
    bool           wrap;

    /* Icon / Image (asset_id is also optional bound ig_image_t for IG_CMD_SHADER) */
    uint32_t        asset_id;
    ig_image_fit_t  image_fit;
    float           img_uv[4];       /* fitted UV crop [u0, v0, u1, v1] for IG_CMD_IMAGE */
    float           img_saturation;  /* 1.0 = neutral, 0.0 = grayscale, >1 = vibrant */
    uint32_t        img_flags;       /* IG_IMAGE_* creation flags snapshot */
    uint32_t        img_tex_w;       /* source texture width in px */
    uint32_t        img_tex_h;       /* source texture height in px */
    bool            img_dimmed;      /* optional dark-mode dimming */

    /* Vector path (offset into plan->path_cmds + pre-tessellated triangles in plan->vec_mesh) */
    uint32_t       path_offset;
    uint32_t       path_count;
    float          stroke_w;
    uint32_t       vec_vtx_offset;
    uint32_t       vec_idx_offset;
    uint32_t       vec_idx_count;

    /* Custom GPU Shader (for IG_CMD_SHADER) */
    uint32_t       shader_id;
    uint32_t       shader_param_offset; /* float offset into plan->shader_params */
    uint32_t       shader_param_count;  /* 0..IG_SHADER_MAX_PARAMS */
    float          shader_time_sec;
    float          shader_dt_sec;

    /* 2D Affine Layer (for IG_CMD_LAYER_PUSH) */
    ig_affine2d_t transform;

    /* Optional secondary bound ig_image_t for IG_CMD_SHADER (u_image_b, 0 = none) */
    uint32_t       image_b_id;

    /* Optional extended typography overrides (for IG_CMD_TEXT) */
    float          letter_spacing_em; /* extra tracking per glyph cluster in em */
    bool           tabular_nums;      /* OpenType tnum / tabular-nums fixed-width proportional digits */
} ig_render_cmd_t;

typedef struct {
    ig_render_cmd_t *cmds;
    uint32_t          cmd_count;
    uint32_t          cmd_cap;

    char             *text_arena;
    uint32_t          text_len;
    uint32_t          text_cap;

    ig_text_span_t  *spans;
    uint32_t          span_count;
    uint32_t          span_cap;

    ig_path_cmd_t   *path_cmds;
    uint32_t          path_count;
    uint32_t          path_cap;

    ig_vec_mesh_t    vec_mesh;

    float            *shader_params;
    uint32_t          shader_param_count;
    uint32_t          shader_param_cap;

    const ig_ctx_t  *source_ctx;
    ig_rgba_t        theme_bg;
    ig_rgba_t        theme_accent;
    bool              reduced_motion;
    bool              has_pointer;
    uint8_t           subpixel_policy;
    float             pointer_x;
    float             pointer_y;
    float             shader_render_scale;

    uint64_t          compile_count;
    ig_alloc_t       alloc;
} ig_render_plan_t;

void ig_render_plan_init(ig_render_plan_t *plan, ig_alloc_t alloc);
void ig_render_plan_free(ig_render_plan_t *plan);

/* Compile retained scene graph for `win` into flat zero-churn draw/layer stream.
 * Skips recompilation (returns false) if nothing in `win` is paint- or layout-dirty
 * and `force == false`. Clears paint-dirty flags on compile.
 */
bool ig_render_plan_compile(ig_ctx_t *ctx, ig_win_t win, ig_render_plan_t *plan, bool force);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_RENDER_PLAN_H */
