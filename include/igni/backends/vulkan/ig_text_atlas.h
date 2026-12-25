#ifndef IGNI_VK_TEXT_ATLAS_H
#define IGNI_VK_TEXT_ATLAS_H

#include "../../core/ig_types.h"
#include "../../core/ig_layout.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include <hb-ft.h>
#include <hb.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IG_ATLAS_W                 2048
#define IG_ATLAS_H                 2048
#define IG_ATLAS_MAX_GLYPHS        16384u
#define IG_ATLAS_MAX_FONTS         8u /* 0..3: proportional sans (400/500/600/700), 4..7: monospace (400/500/600/700) */
#define IG_ATLAS_MAX_FALLBACKS     16u /* lazy Fontconfig script & color-emoji fallback faces (8..23) */
#define IG_ATLAS_TOTAL_FONTS       (IG_ATLAS_MAX_FONTS + IG_ATLAS_MAX_FALLBACKS)
#define IG_ATLAS_MISS_CACHE_SLOTS  64u
#define IG_ATLAS_SHAPE_CACHE_SLOTS 2048u /* 4-way set-associative shaped-run cache (power of 2) */
#define IG_ATLAS_SHAPE_MAX_TEXT    256u
#define IG_COLOR_ATLAS_W           1024
#define IG_COLOR_ATLAS_H           1024

#define IG_SHAPED_GLYPH_COLOR      (1u << 0)

typedef struct {
    uint32_t codepoint;
    uint32_t cluster;
    int32_t  x_offset;
    int32_t  y_offset;
    int32_t  x_advance;
    uint16_t font_id;   /* 0..7 primary, 8..23 fallback */
    uint16_t flags;     /* IG_SHAPED_GLYPH_* */
} ig_shaped_glyph_t;

typedef struct {
    uint64_t            hash;
    uint16_t            font_id;
    uint16_t            px_size;
    uint32_t            text_len;
    uint32_t            text_cap;
    uint32_t            glyph_count;
    uint32_t            glyph_cap;
    uint32_t            cluster_count;
    float               total_adv_phys;
    uint64_t            last_use;
    char               *text;
    ig_shaped_glyph_t *glyphs;
    uint8_t             flags; /* IG_TEXT_MEAS_* bitmask (e.g. IG_TEXT_MEAS_TABULAR_NUMS) */
    bool                used;
} ig_shaped_run_t;

typedef enum {
    IG_ATLAS_SANS_REGULAR  = 0,
    IG_ATLAS_SANS_MEDIUM   = 1,
    IG_ATLAS_SANS_SEMIBOLD = 2,
    IG_ATLAS_SANS_BOLD     = 3,
    IG_ATLAS_MONO_REGULAR  = 4,
    IG_ATLAS_MONO_MEDIUM   = 5,
    IG_ATLAS_MONO_SEMIBOLD = 6,
    IG_ATLAS_MONO_BOLD     = 7
} ig_atlas_font_slot_t;

typedef struct {
    uint16_t font_id;
    uint16_t px_size;
    uint32_t glyph_idx;
    int16_t  bearing_x;
    int16_t  bearing_y;
    uint16_t w;
    uint16_t h;
    uint16_t atlas_x;
    uint16_t atlas_y;
    float    u0, v0, u1, v1;
    uint8_t  phase;          /* 0..3 horizontal fractional phase: 0.00, 0.25, 0.50, 0.75 px */
    bool     is_lcd;         /* true = 3x horizontal LCD subpixel bytes [R,G,B,...] packed in R8 atlas */
    bool     is_color;       /* true = packed in lazy RGBA8 color_pixels atlas */
    bool     used;
} ig_atlas_glyph_t;

typedef struct {
    FT_Face    face;
    hb_font_t *hb_font;
    void      *fc_charset; /* FcCharSet * (opaque in public header) */
    char       path[512];
    int        face_index;
    uint16_t   cur_px;
    float      bitmap_scale; /* 1.0f scalable; phys_px / strike_ppem for fixed CBDT strikes */
    bool       is_color;
    bool       is_fixed_size;
    bool       uses_ot_funcs;
    bool       in_use;
} ig_atlas_fb_font_t;

typedef struct ig_text_atlas {
    FT_Library        ft;
    FT_Face           faces[IG_ATLAS_MAX_FONTS];
    hb_font_t        *hb_fonts[IG_ATLAS_MAX_FONTS];
    uint16_t          cur_px[IG_ATLAS_MAX_FONTS];
    hb_buffer_t      *hb_buf;
    uint8_t          *pixels; /* IG_ATLAS_W * IG_ATLAS_H R8 */
    int               pen_x;
    int               pen_y;
    int               row_h;
    bool              dirty;
    int               dirty_y0;
    int               dirty_y1;
    float             measure_dpi_scale;

    /* Lazy Fontconfig script & color-emoji fallback cache (0 per-frame Fc calls once cached) */
    ig_atlas_fb_font_t fallbacks[IG_ATLAS_MAX_FALLBACKS];
    uint32_t           fallback_count;
    uint32_t           miss_cps[IG_ATLAS_MISS_CACHE_SLOTS];
    uint32_t           miss_cursor;

    /* Lazily allocated RGBA8 Color Emoji atlas (0 B allocated until first color glyph!) */
    uint8_t          *color_pixels; /* NULL until first color glyph; IG_COLOR_ATLAS_W * IG_COLOR_ATLAS_H * 4 premul sRGB RGBA8 */
    int               color_pen_x;
    int               color_pen_y;
    int               color_row_h;
    bool              color_dirty;
    int               color_dirty_y0;
    int               color_dirty_y1;
    uint32_t          color_glyph_count;
    uint32_t          color_reset_gen;

    /* Discovered desktop system typography metadata (resolves ISS-001) */
    char              sans_family[128];
    char              mono_family[128];
    char              font_paths[IG_ATLAS_MAX_FONTS][512];
    float             desktop_base_font_px;
    float             sans_ascent_em;
    float             sans_descent_em;
    float             mono_ascent_em;
    float             mono_descent_em;
    bool              sans_is_proportional;

    uint32_t          glyph_count;
    uint32_t          reset_gen;
    ig_atlas_glyph_t table[IG_ATLAS_MAX_GLYPHS];

    /* HarfBuzz shaped-run cache (skips hb_shape() on unchanged labels/lines!) */
    ig_shaped_run_t *shape_cache;
    ig_shaped_run_t  shape_scratch;
    uint64_t          shape_tick;
} ig_text_atlas_t;

/* Default cache dir (~/.cache/igni or $XDG_CACHE_HOME/igni) */
bool ig_vk_default_cache_dir(char *out, size_t cap);

#define IG_GSETTINGS_GOT_SANS       (1u << 0)
#define IG_GSETTINGS_GOT_MONO       (1u << 1)
#define IG_GSETTINGS_GOT_TEXT_SCALE (1u << 2)

/* Single-pass parser for `gsettings list-recursively org.gnome.desktop.interface` output.
 * Extracts `font-name`, `monospace-font-name`, and `text-scaling-factor` into non-NULL outputs
 * and returns a bitmask of IG_GSETTINGS_GOT_* flags for fields successfully parsed. */
uint32_t ig_text_atlas_parse_gsettings_interface(const char *output,
                                                 char *out_sans_fam, size_t sans_cap,
                                                 float *out_pt_size,
                                                 char *out_mono_fam, size_t mono_cap,
                                                 float *out_text_scale);

bool ig_text_atlas_init(ig_text_atlas_t *a);
bool ig_text_atlas_init_ex(ig_text_atlas_t *a,
                            const char *cache_dir_or_null,
                            const char *extra_watch_path_or_null);
void ig_text_atlas_destroy(ig_text_atlas_t *a);

/* Pick atlas slot (0..7) from monospace flag + weight (0=400, 1=500, 2=600, 3=700) */
static inline uint16_t ig_text_atlas_slot(bool monospace, uint8_t weight) {
    uint16_t w = weight > 3u ? 3u : (uint16_t)weight;
    return (uint16_t)((monospace ? 4u : 0u) + w);
}

void ig_text_atlas_set_size(ig_text_atlas_t *a, uint16_t font_id, uint16_t px_size);
const ig_atlas_glyph_t *ig_text_atlas_get_ex(ig_text_atlas_t *a, uint16_t font_id,
                                              uint16_t px_size, uint32_t glyph_idx,
                                              uint8_t phase, bool lcd_subpixel);
const ig_atlas_glyph_t *ig_text_atlas_get(ig_text_atlas_t *a, uint16_t font_id,
                                            uint16_t px_size, uint32_t glyph_idx,
                                            uint8_t phase);

/* Cached HarfBuzz shaped run lookup (O(1) 4-way cache, bit-exact hb_shape() output) */
const ig_shaped_run_t *ig_text_atlas_shape_run_ex(ig_text_atlas_t *a, uint16_t font_id,
                                                  uint16_t px_size, uint8_t flags,
                                                  const char *str, size_t len);
const ig_shaped_run_t *ig_text_atlas_shape_run(ig_text_atlas_t *a, uint16_t font_id,
                                                 uint16_t px_size, const char *str, size_t len);

/* Single-run horizontal advance in logical pixels */
float ig_text_atlas_measure_run_ex(ig_text_atlas_t *a, uint16_t font_id, float logical_px,
                                   float scale, uint8_t flags, float letter_spacing_em,
                                   const char *str, size_t len);
float ig_text_atlas_measure_run(ig_text_atlas_t *a, uint16_t font_id, float logical_px,
                                 float scale, const char *str, size_t len);

/* v1.0 text measurers (word-wrapping + multi-line HarfBuzz shaping) */
ig_vec2_t ig_text_atlas_measure_v1(const char *text, size_t len, float font_px,
                                     bool monospace, bool wrap, float max_w, void *ud);
ig_vec2_t ig_text_atlas_measure_v1_w(const char *text, size_t len, float font_px,
                                       bool monospace, uint8_t weight, bool wrap,
                                       float max_w, void *ud);
ig_vec2_t ig_text_atlas_measure_v1_ex(const char *text, size_t len, float font_px,
                                      const ig_text_meas_opts_t *opts, float max_w, void *ud);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_VK_TEXT_ATLAS_H */
