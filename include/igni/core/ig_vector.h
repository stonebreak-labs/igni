#ifndef IGNI_VECTOR_H
#define IGNI_VECTOR_H

#include "ig_types.h"
#include "ig_scene.h"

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
} ig_vec_vtx_t;

typedef struct {
    ig_vec_vtx_t *verts;
    uint32_t       vtx_count;
    uint32_t       vtx_cap;
    uint32_t      *indices;
    uint32_t       idx_count;
    uint32_t       idx_cap;
    ig_alloc_t    alloc;
} ig_vec_mesh_t;

typedef struct {
    ig_path_cmd_t *cmds;
    uint32_t        count;
    uint32_t        cap;
    ig_alloc_t     alloc;
} ig_path_t;

/* Path builder lifecycle & primitives */
void ig_path_init(ig_path_t *p, ig_alloc_t alloc);
void ig_path_free(ig_path_t *p);
void ig_path_clear(ig_path_t *p);

bool ig_path_move_to(ig_path_t *p, float x, float y);
bool ig_path_line_to(ig_path_t *p, float x, float y);
bool ig_path_quad_to(ig_path_t *p, float cx, float cy, float x, float y);
bool ig_path_cubic_to(ig_path_t *p, float c1x, float c1y, float c2x, float c2y, float x, float y);
bool ig_path_arc(ig_path_t *p, float cx, float cy, float r, float a0_rad, float a1_rad, bool move_start);
bool ig_path_rect(ig_path_t *p, float x, float y, float w, float h);
bool ig_path_rounded_rect(ig_path_t *p, float x, float y, float w, float h, float r);
bool ig_path_circle(ig_path_t *p, float cx, float cy, float r);
bool ig_path_close(ig_path_t *p);

/* Tessellated mesh lifecycle & operations */
void ig_vec_mesh_init(ig_vec_mesh_t *m, ig_alloc_t alloc);
void ig_vec_mesh_free(ig_vec_mesh_t *m);
void ig_vec_mesh_clear(ig_vec_mesh_t *m);

/* Tessellate path commands into `mesh` (coordinates transformed by: out = (ox + p.x*sx, oy + p.y*sy)) */
bool ig_vec_tessellate_fill(const ig_path_cmd_t *cmds, uint32_t count,
                             float ox, float oy, float sx, float sy,
                             ig_rgba_t color, float aa_px, ig_vec_mesh_t *mesh);

bool ig_vec_tessellate_stroke(const ig_path_cmd_t *cmds, uint32_t count,
                               float ox, float oy, float sx, float sy,
                               float stroke_w, ig_rgba_t color, float aa_px,
                               ig_vec_mesh_t *mesh);

/* Curated Built-in 24x24 Crisp Vector Icon Library */
bool ig_icon_build_path(ig_icon_t icon, ig_path_t *out_fill, ig_path_t *out_stroke,
                         float *out_stroke_w);

bool ig_icon_tessellate(ig_icon_t icon, ig_rect_t rect, ig_rgba_t color,
                         float aa_px, ig_vec_mesh_t *mesh);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_VECTOR_H */
