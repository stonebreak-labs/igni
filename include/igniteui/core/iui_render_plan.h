#ifndef IGNITE_UI_RENDER_PLAN_H
#define IGNITE_UI_RENDER_PLAN_H

#include "iui_types.h"
#include "iui_scene.h"
#include "iui_vector.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IUI_CMD_RECT = 0,
    IUI_CMD_SHADOW,
    IUI_CMD_TEXT,
    IUI_CMD_ICON,
    IUI_CMD_IMAGE,
    IUI_CMD_VECTOR_PATH,
    IUI_CMD_BACKDROP_BLUR,
    IUI_CMD_SHADER,
    IUI_CMD_CLIP_PUSH,
    IUI_CMD_CLIP_POP,
    IUI_CMD_LAYER_PUSH,
    IUI_CMD_LAYER_POP
} iui_cmd_kind_t;

typedef struct {
    iui_cmd_kind_t kind;
    iui_node_t     node;
    iui_rect_t     rect;
    iui_radii_t    radius;
    iui_rgba_t     color;
    iui_rgba_t     border_color;
    float          border_w;
    float          opacity;
    float          inner_rim;
    float          tactile_sheen;
    float          light_perim;

    /* Gradient (for IUI_CMD_RECT when bg_kind == LINEAR/RADIAL) */
    iui_bg_kind_t   bg_kind;
    float           grad_angle_deg;
    uint8_t         grad_stop_count;
    iui_grad_stop_t grad_stops[4];

    /* Shadow (for IUI_CMD_SHADOW) */
    float          shadow_ox;
    float          shadow_oy;
    float          shadow_blur;
    float          shadow_spread;

    /* Blur (for IUI_CMD_BACKDROP_BLUR) */
    float          blur_px;
    bool           glass_crystal;
    float          glass_bevel_px;

    /* Text (for IUI_CMD_TEXT) */
    uint32_t       text_offset;  /* offset into plan->text_arena */
    uint32_t       text_len;
    uint32_t       span_offset;  /* offset into plan->spans */
    uint32_t       span_count;
    float          font_px;
    uint8_t        font_weight;  /* 0=regular(400), 1=medium(500), 2=semibold(600), 3=bold(700) */
    uint8_t        text_align;   /* iui_text_align_t: 0=left, 1=center, 2=right */
    bool           monospace;
    bool           wrap;

    /* Icon / Image */
    uint32_t        asset_id;
    iui_image_fit_t image_fit;

    /* Vector path (offset into plan->path_cmds + pre-tessellated triangles in plan->vec_mesh) */
    uint32_t       path_offset;
    uint32_t       path_count;
    float          stroke_w;
    uint32_t       vec_vtx_offset;
    uint32_t       vec_idx_offset;
    uint32_t       vec_idx_count;

    /* Custom GPU Shader (for IUI_CMD_SHADER) */
    uint32_t       shader_id;
    uint32_t       shader_param_offset; /* float offset into plan->shader_params */
    uint32_t       shader_param_count;  /* 0..IUI_SHADER_MAX_PARAMS */
    float          shader_time_sec;
    float          shader_dt_sec;

    /* 2D Affine Layer (for IUI_CMD_LAYER_PUSH) */
    iui_affine2d_t transform;
} iui_render_cmd_t;

typedef struct {
    iui_render_cmd_t *cmds;
    uint32_t          cmd_count;
    uint32_t          cmd_cap;

    char             *text_arena;
    uint32_t          text_len;
    uint32_t          text_cap;

    iui_text_span_t  *spans;
    uint32_t          span_count;
    uint32_t          span_cap;

    iui_path_cmd_t   *path_cmds;
    uint32_t          path_count;
    uint32_t          path_cap;

    iui_vec_mesh_t    vec_mesh;

    float            *shader_params;
    uint32_t          shader_param_count;
    uint32_t          shader_param_cap;

    const iui_ctx_t  *source_ctx;
    iui_rgba_t        theme_bg;
    iui_rgba_t        theme_accent;
    bool              reduced_motion;
    bool              has_pointer;
    float             pointer_x;
    float             pointer_y;
    float             shader_render_scale;

    uint64_t          compile_count;
    iui_alloc_t       alloc;
} iui_render_plan_t;

void iui_render_plan_init(iui_render_plan_t *plan, iui_alloc_t alloc);
void iui_render_plan_free(iui_render_plan_t *plan);

/* Compile retained scene graph for `win` into flat zero-churn draw/layer stream.
 * Skips recompilation (returns false) if nothing in `win` is paint- or layout-dirty
 * and `force == false`. Clears paint-dirty flags on compile.
 */
bool iui_render_plan_compile(iui_ctx_t *ctx, iui_win_t win, iui_render_plan_t *plan, bool force);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_RENDER_PLAN_H */
