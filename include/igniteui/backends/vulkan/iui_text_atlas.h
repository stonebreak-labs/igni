#ifndef IGNITE_UI_VK_TEXT_ATLAS_H
#define IGNITE_UI_VK_TEXT_ATLAS_H

#include "../../core/iui_types.h"
#include "../../core/iui_layout.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include <hb-ft.h>
#include <hb.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IUI_ATLAS_W                 2048
#define IUI_ATLAS_H                 2048
#define IUI_ATLAS_MAX_GLYPHS        16384u
#define IUI_ATLAS_MAX_FONTS         8u /* 0..3: proportional sans (400/500/600/700), 4..7: monospace (400/500/600/700) */
#define IUI_ATLAS_SHAPE_CACHE_SLOTS 2048u /* 4-way set-associative shaped-run cache (power of 2) */
#define IUI_ATLAS_SHAPE_MAX_TEXT    256u

typedef struct {
    uint32_t codepoint;
    int32_t  x_offset;
    int32_t  y_offset;
    int32_t  x_advance;
} iui_shaped_glyph_t;

typedef struct {
    uint64_t            hash;
    uint16_t            font_id;
    uint16_t            px_size;
    uint32_t            text_len;
    uint32_t            text_cap;
    uint32_t            glyph_count;
    uint32_t            glyph_cap;
    float               total_adv_phys;
    uint64_t            last_use;
    char               *text;
    iui_shaped_glyph_t *glyphs;
    bool                used;
} iui_shaped_run_t;

typedef enum {
    IUI_ATLAS_SANS_REGULAR  = 0,
    IUI_ATLAS_SANS_MEDIUM   = 1,
    IUI_ATLAS_SANS_SEMIBOLD = 2,
    IUI_ATLAS_SANS_BOLD     = 3,
    IUI_ATLAS_MONO_REGULAR  = 4,
    IUI_ATLAS_MONO_MEDIUM   = 5,
    IUI_ATLAS_MONO_SEMIBOLD = 6,
    IUI_ATLAS_MONO_BOLD     = 7
} iui_atlas_font_slot_t;

typedef struct {
    uint16_t font_id;
    uint16_t px_size;
    uint32_t glyph_idx;
    int16_t  bearing_x;
    int16_t  bearing_y;
    uint16_t w;
    uint16_t h;
    float    u0, v0, u1, v1;
    uint8_t  phase; /* 0..3 horizontal fractional phase: 0.00, 0.25, 0.50, 0.75 px */
    bool     used;
} iui_atlas_glyph_t;

typedef struct iui_text_atlas {
    FT_Library        ft;
    FT_Face           faces[IUI_ATLAS_MAX_FONTS];
    hb_font_t        *hb_fonts[IUI_ATLAS_MAX_FONTS];
    uint16_t          cur_px[IUI_ATLAS_MAX_FONTS];
    hb_buffer_t      *hb_buf;
    uint8_t          *pixels; /* IUI_ATLAS_W * IUI_ATLAS_H R8 */
    int               pen_x;
    int               pen_y;
    int               row_h;
    bool              dirty;
    int               dirty_y0;
    int               dirty_y1;
    float             measure_dpi_scale;

    /* Discovered desktop system typography metadata (resolves ISS-001) */
    char              sans_family[128];
    char              mono_family[128];
    char              font_paths[IUI_ATLAS_MAX_FONTS][512];
    float             desktop_base_font_px;
    bool              sans_is_proportional;

    uint32_t          glyph_count;
    iui_atlas_glyph_t table[IUI_ATLAS_MAX_GLYPHS];

    /* HarfBuzz shaped-run cache (skips hb_shape() on unchanged labels/lines!) */
    iui_shaped_run_t *shape_cache;
    iui_shaped_run_t  shape_scratch;
    uint64_t          shape_tick;
} iui_text_atlas_t;

/* Default cache dir (~/.cache/ignite-ui or $XDG_CACHE_HOME/ignite-ui) */
bool iui_vk_default_cache_dir(char *out, size_t cap);

bool iui_text_atlas_init(iui_text_atlas_t *a);
bool iui_text_atlas_init_ex(iui_text_atlas_t *a,
                            const char *cache_dir_or_null,
                            const char *extra_watch_path_or_null);
void iui_text_atlas_destroy(iui_text_atlas_t *a);

/* Pick atlas slot (0..7) from monospace flag + weight (0=400, 1=500, 2=600, 3=700) */
static inline uint16_t iui_text_atlas_slot(bool monospace, uint8_t weight) {
    uint16_t w = weight > 3u ? 3u : (uint16_t)weight;
    return (uint16_t)((monospace ? 4u : 0u) + w);
}

void iui_text_atlas_set_size(iui_text_atlas_t *a, uint16_t font_id, uint16_t px_size);
const iui_atlas_glyph_t *iui_text_atlas_get(iui_text_atlas_t *a, uint16_t font_id,
                                            uint16_t px_size, uint32_t glyph_idx,
                                            uint8_t phase);

/* Cached HarfBuzz shaped run lookup (O(1) 4-way cache, bit-exact hb_shape() output) */
const iui_shaped_run_t *iui_text_atlas_shape_run(iui_text_atlas_t *a, uint16_t font_id,
                                                 uint16_t px_size, const char *str, size_t len);

/* Single-run horizontal advance in logical pixels */
float iui_text_atlas_measure_run(iui_text_atlas_t *a, uint16_t font_id, float logical_px,
                                 float scale, const char *str, size_t len);

/* v1.0 text measurers (word-wrapping + multi-line HarfBuzz shaping) */
iui_vec2_t iui_text_atlas_measure_v1(const char *text, size_t len, float font_px,
                                     bool monospace, bool wrap, float max_w, void *ud);
iui_vec2_t iui_text_atlas_measure_v1_w(const char *text, size_t len, float font_px,
                                       bool monospace, uint8_t weight, bool wrap,
                                       float max_w, void *ud);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_VK_TEXT_ATLAS_H */
