#ifndef IGNITE_UI_VECTOR_H
#define IGNITE_UI_VECTOR_H

#include "iui_types.h"
#include "iui_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Pure-C11 2D Vector Path & Tessellation Engine ====================
 * 100% pure ISO C11 (zero OS/GPU/font/image headers).
 * Builds vector paths, triangulates fills (ear-clipping + AA fringe), expands AA strokes,
 * and provides a curated built-in 24x24 crisp vector icon library.
 */

/* Flat GPU-ready 2D vector vertex (24 bytes, identical across Vulkan, WebGPU & WebGL2) */
typedef struct {
    float x, y;
    float r, g, b, a;
} iui_vec_vtx_t;

typedef struct {
    iui_vec_vtx_t *verts;
    uint32_t       vtx_count;
    uint32_t       vtx_cap;
    uint32_t      *indices;
    uint32_t       idx_count;
    uint32_t       idx_cap;
    iui_alloc_t    alloc;
} iui_vec_mesh_t;

typedef struct {
    iui_path_cmd_t *cmds;
    uint32_t        count;
    uint32_t        cap;
    iui_alloc_t     alloc;
} iui_path_t;

/* Path builder lifecycle & primitives */
void iui_path_init(iui_path_t *p, iui_alloc_t alloc);
void iui_path_free(iui_path_t *p);
void iui_path_clear(iui_path_t *p);

bool iui_path_move_to(iui_path_t *p, float x, float y);
bool iui_path_line_to(iui_path_t *p, float x, float y);
bool iui_path_quad_to(iui_path_t *p, float cx, float cy, float x, float y);
bool iui_path_cubic_to(iui_path_t *p, float c1x, float c1y, float c2x, float c2y, float x, float y);
bool iui_path_arc(iui_path_t *p, float cx, float cy, float r, float a0_rad, float a1_rad, bool move_start);
bool iui_path_rect(iui_path_t *p, float x, float y, float w, float h);
bool iui_path_rounded_rect(iui_path_t *p, float x, float y, float w, float h, float r);
bool iui_path_circle(iui_path_t *p, float cx, float cy, float r);
bool iui_path_close(iui_path_t *p);

/* Tessellated mesh lifecycle & operations */
void iui_vec_mesh_init(iui_vec_mesh_t *m, iui_alloc_t alloc);
void iui_vec_mesh_free(iui_vec_mesh_t *m);
void iui_vec_mesh_clear(iui_vec_mesh_t *m);

/* Tessellate path commands into `mesh` (coordinates transformed by: out = (ox + p.x*sx, oy + p.y*sy)) */
bool iui_vec_tessellate_fill(const iui_path_cmd_t *cmds, uint32_t count,
                             float ox, float oy, float sx, float sy,
                             iui_rgba_t color, float aa_px, iui_vec_mesh_t *mesh);

bool iui_vec_tessellate_stroke(const iui_path_cmd_t *cmds, uint32_t count,
                               float ox, float oy, float sx, float sy,
                               float stroke_w, iui_rgba_t color, float aa_px,
                               iui_vec_mesh_t *mesh);

/* Curated Built-in 24x24 Crisp Vector Icon Library */
bool iui_icon_build_path(iui_icon_t icon, iui_path_t *out_fill, iui_path_t *out_stroke,
                         float *out_stroke_w);

bool iui_icon_tessellate(iui_icon_t icon, iui_rect_t rect, iui_rgba_t color,
                         float aa_px, iui_vec_mesh_t *mesh);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_VECTOR_H */
