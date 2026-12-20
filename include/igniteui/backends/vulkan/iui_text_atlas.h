#ifndef IGNITE_UI_VK_TEXT_ATLAS_H
#define IGNITE_UI_VK_TEXT_ATLAS_H

#include "../../core/iui_draw.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb-ft.h>
#include <hb.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IUI_ATLAS_W          2048
#define IUI_ATLAS_H          2048
#define IUI_ATLAS_MAX_GLYPHS 4096
#define IUI_ATLAS_MAX_FONTS  4

typedef struct {
    uint16_t font_id;
    uint16_t px_size;
    uint32_t glyph_idx;
    int16_t  bearing_x;
    int16_t  bearing_y;
    uint16_t w;
    uint16_t h;
    float    u0, v0, u1, v1;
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
    iui_atlas_glyph_t table[IUI_ATLAS_MAX_GLYPHS];
} iui_text_atlas_t;

/* Default cache dir (~/.cache/ignite-ui or $XDG_CACHE_HOME/ignite-ui) */
bool iui_vk_default_cache_dir(char *out, size_t cap);

bool iui_text_atlas_init(iui_text_atlas_t *a);
bool iui_text_atlas_init_ex(iui_text_atlas_t *a,
                            const char *cache_dir_or_null,
                            const char *extra_watch_path_or_null);
void iui_text_atlas_destroy(iui_text_atlas_t *a);

void iui_text_atlas_set_size(iui_text_atlas_t *a, uint16_t font_id, uint16_t px_size);
const iui_atlas_glyph_t *iui_text_atlas_get(iui_text_atlas_t *a, uint16_t font_id,
                                            uint16_t px_size, uint32_t glyph_idx);
void iui_text_atlas_measure(iui_text_atlas_t *a, uint16_t font_id, float logical_px,
                            float scale, const char *str, int len,
                            float *out_w_logical, float *out_h_logical);

/* Return a portable iui_text_measurer_t interface backed by this atlas */
iui_text_measurer_t iui_text_atlas_measurer(iui_text_atlas_t *a);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_VK_TEXT_ATLAS_H */
