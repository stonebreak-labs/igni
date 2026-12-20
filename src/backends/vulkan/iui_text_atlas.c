#define _POSIX_C_SOURCE 200809L
#include "iui_text_atlas.h"

#include <fontconfig/fontconfig.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

bool iui_vk_default_cache_dir(char *out, size_t cap) {
    if (!out || cap == 0) return false;
    const char *xdg = getenv("XDG_CACHE_HOME");
    if (xdg && xdg[0] != '\0') {
        snprintf(out, cap, "%s/ignite-ui", xdg);
        return true;
    }
    const char *home = getenv("HOME");
    if (!home || home[0] == '\0') {
        return false;
    }
    char p1[512];
    snprintf(p1, sizeof(p1), "%s/.cache", home);
    (void)mkdir(p1, 0755);
    snprintf(out, cap, "%s/.cache/ignite-ui", home);
    return true;
}

static bool resolve_font_path(const char *pattern_str, char *out, size_t cap) {
    FcPattern *pat = FcNameParse((const FcChar8 *)pattern_str);
    if (!pat) return false;
    FcConfigSubstitute(NULL, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res;
    FcPattern *match = FcFontMatch(NULL, pat, &res);
    bool ok = false;
    if (match) {
        FcChar8 *file = NULL;
        if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
            snprintf(out, cap, "%s", (const char *)file);
            ok = true;
        }
        FcPatternDestroy(match);
    }
    FcPatternDestroy(pat);
    return ok;
}

static time_t fontconfig_mtime(const char *extra_watch_path) {
    const char *home = getenv("HOME");
    char p[512];
    struct stat st;
    time_t newest = 0;
    if (home && home[0] != '\0') {
        snprintf(p, sizeof(p), "%s/.config/fontconfig/fonts.conf", home);
        if (stat(p, &st) == 0 && st.st_mtime > newest) {
            newest = st.st_mtime;
        }
    }
    if (extra_watch_path && extra_watch_path[0] != '\0') {
        if (stat(extra_watch_path, &st) == 0 && st.st_mtime > newest) {
            newest = st.st_mtime;
        }
    }
    return newest;
}

static bool load_cached_fonts(const char *cache_dir, const char *extra_watch_path,
                              char paths[IUI_ATLAS_MAX_FONTS][512]) {
    char dir[448], cache_path[512];
    if (cache_dir && cache_dir[0]) {
        snprintf(dir, sizeof(dir), "%s", cache_dir);
    } else if (!iui_vk_default_cache_dir(dir, sizeof(dir))) {
        return false;
    }
    snprintf(cache_path, sizeof(cache_path), "%s/ui-sysfonts.cache", dir);
    struct stat cst;
    if (stat(cache_path, &cst) != 0) return false;
    if (fontconfig_mtime(extra_watch_path) > cst.st_mtime) return false;

    FILE *f = fopen(cache_path, "r");
    if (!f) return false;
    for (int i = 0; i < IUI_ATLAS_MAX_FONTS; i++) {
        if (!fgets(paths[i], 512, f)) {
            fclose(f);
            return false;
        }
        size_t len = strlen(paths[i]);
        while (len > 0 && (paths[i][len - 1] == '\n' || paths[i][len - 1] == '\r')) {
            paths[i][--len] = '\0';
        }
        struct stat st;
        if (len == 0 || stat(paths[i], &st) != 0) {
            fclose(f);
            return false;
        }
    }
    fclose(f);
    return true;
}

static void save_cached_fonts(const char *cache_dir, char paths[IUI_ATLAS_MAX_FONTS][512]) {
    char dir[448], cache_path[512];
    if (cache_dir && cache_dir[0]) {
        snprintf(dir, sizeof(dir), "%s", cache_dir);
    } else if (!iui_vk_default_cache_dir(dir, sizeof(dir))) {
        return;
    }
    (void)mkdir(dir, 0755);
    snprintf(cache_path, sizeof(cache_path), "%s/ui-sysfonts.cache", dir);
    FILE *f = fopen(cache_path, "w");
    if (!f) return;
    for (int i = 0; i < IUI_ATLAS_MAX_FONTS; i++) {
        fprintf(f, "%s\n", paths[i]);
    }
    fclose(f);
}

bool iui_text_atlas_init_ex(iui_text_atlas_t *a,
                            const char *cache_dir_or_null,
                            const char *extra_watch_path_or_null) {
    if (!a) return false;
    memset(a, 0, sizeof(*a));
    if (FT_Init_FreeType(&a->ft) != 0) return false;

    char paths[IUI_ATLAS_MAX_FONTS][512];
    memset(paths, 0, sizeof(paths));

    if (!load_cached_fonts(cache_dir_or_null, extra_watch_path_or_null, paths)) {
        FcInit();
        const char *pats[IUI_ATLAS_MAX_FONTS] = {
            "monospace:weight=regular",
            "monospace:weight=semibold",
            "monospace:weight=bold",
            "monospace:weight=medium",
        };
        for (int i = 0; i < IUI_ATLAS_MAX_FONTS; i++) {
            (void)resolve_font_path(pats[i], paths[i], sizeof(paths[i]));
        }
        save_cached_fonts(cache_dir_or_null, paths);
    }

    for (int i = 0; i < IUI_ATLAS_MAX_FONTS; i++) {
        if (paths[i][0] == '\0' || FT_New_Face(a->ft, paths[i], 0, &a->faces[i]) != 0) {
            if (i > 0 && a->faces[0]) {
                a->faces[i] = a->faces[0];
            } else {
                return false;
            }
        }
        FT_Set_Pixel_Sizes(a->faces[i], 0, 14);
        a->cur_px[i] = 14;
        a->hb_fonts[i] = hb_ft_font_create_referenced(a->faces[i]);
        hb_ft_font_set_load_flags(a->hb_fonts[i], FT_LOAD_DEFAULT | FT_LOAD_TARGET_NORMAL);
    }
    a->hb_buf = hb_buffer_create();
    a->pixels = (uint8_t *)calloc((size_t)IUI_ATLAS_W * (size_t)IUI_ATLAS_H, 1u);
    a->pen_x = 2;
    a->pen_y = 2;
    a->row_h = 2;
    a->dirty = true;
    a->dirty_y0 = IUI_ATLAS_H;
    a->dirty_y1 = 0;
    return a->pixels != NULL;
}

bool iui_text_atlas_init(iui_text_atlas_t *a) {
    return iui_text_atlas_init_ex(a, NULL, NULL);
}

void iui_text_atlas_destroy(iui_text_atlas_t *a) {
    if (!a) return;
    if (a->hb_buf) hb_buffer_destroy(a->hb_buf);
    for (int i = 0; i < IUI_ATLAS_MAX_FONTS; i++) {
        if (a->hb_fonts[i]) hb_font_destroy(a->hb_fonts[i]);
    }
    for (int i = 0; i < IUI_ATLAS_MAX_FONTS; i++) {
        if (a->faces[i] && (i == 0 || a->faces[i] != a->faces[0])) {
            FT_Done_Face(a->faces[i]);
        }
    }
    if (a->ft) FT_Done_FreeType(a->ft);
    free(a->pixels);
    memset(a, 0, sizeof(*a));
}

void iui_text_atlas_set_size(iui_text_atlas_t *a, uint16_t font_id, uint16_t px_size) {
    if (!a) return;
    if (font_id >= IUI_ATLAS_MAX_FONTS) font_id = 0;
    if (px_size < 8) px_size = 8;
    if (px_size > 48) px_size = 48;
    if (a->cur_px[font_id] != px_size) {
        FT_Set_Pixel_Sizes(a->faces[font_id], 0, px_size);
        hb_ft_font_changed(a->hb_fonts[font_id]);
        a->cur_px[font_id] = px_size;
    }
}

static uint32_t glyph_hash(uint16_t font_id, uint16_t px_size, uint32_t glyph_idx) {
    uint32_t h = ((uint32_t)font_id << 24) ^ ((uint32_t)px_size << 16) ^ glyph_idx;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    return h & (IUI_ATLAS_MAX_GLYPHS - 1u);
}

const iui_atlas_glyph_t *iui_text_atlas_get(iui_text_atlas_t *a, uint16_t font_id,
                                            uint16_t px_size, uint32_t glyph_idx) {
    if (!a) return NULL;
    if (font_id >= IUI_ATLAS_MAX_FONTS) font_id = 0;
    uint32_t slot = glyph_hash(font_id, px_size, glyph_idx);
    for (uint32_t probe = 0u; probe < IUI_ATLAS_MAX_GLYPHS; probe++) {
        uint32_t idx = (slot + probe) & (IUI_ATLAS_MAX_GLYPHS - 1u);
        iui_atlas_glyph_t *g = &a->table[idx];
        if (g->used) {
            if (g->font_id == font_id && g->px_size == px_size && g->glyph_idx == glyph_idx) {
                return g;
            }
            continue;
        }
        iui_text_atlas_set_size(a, font_id, px_size);
        FT_Face face = a->faces[font_id];
        if (FT_Load_Glyph(face, glyph_idx, FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL) != 0) {
            return NULL;
        }
        FT_GlyphSlot gs = face->glyph;
        int gw = (int)gs->bitmap.width;
        int gh = (int)gs->bitmap.rows;

        if (gw > 0 && gh > 0) {
            if (a->pen_x + gw + 2 >= IUI_ATLAS_W) {
                a->pen_x = 2;
                a->pen_y += a->row_h + 2;
                a->row_h = 2;
            }
            if (a->pen_y + gh + 2 >= IUI_ATLAS_H) {
                return NULL;
            }
            for (int r = 0; r < gh; r++) {
                memcpy(a->pixels + (size_t)(a->pen_y + r) * IUI_ATLAS_W + (size_t)a->pen_x,
                       gs->bitmap.buffer + r * gs->bitmap.pitch,
                       (size_t)gw);
            }
            g->u0 = (float)a->pen_x / (float)IUI_ATLAS_W;
            g->v0 = (float)a->pen_y / (float)IUI_ATLAS_H;
            g->u1 = (float)(a->pen_x + gw) / (float)IUI_ATLAS_W;
            g->v1 = (float)(a->pen_y + gh) / (float)IUI_ATLAS_H;
            a->pen_x += gw + 2;
            if (gh > a->row_h) a->row_h = gh;
            if (a->pen_y < a->dirty_y0) a->dirty_y0 = a->pen_y;
            if (a->pen_y + gh > a->dirty_y1) a->dirty_y1 = a->pen_y + gh;
            a->dirty = true;
        }
        g->font_id   = font_id;
        g->px_size   = px_size;
        g->glyph_idx = glyph_idx;
        g->bearing_x = (int16_t)gs->bitmap_left;
        g->bearing_y = (int16_t)gs->bitmap_top;
        g->w         = (uint16_t)gw;
        g->h         = (uint16_t)gh;
        g->used      = true;
        return g;
    }
    return NULL;
}

void iui_text_atlas_measure(iui_text_atlas_t *a, uint16_t font_id, float logical_px,
                            float scale, const char *str, int len,
                            float *out_w_logical, float *out_h_logical) {
    if (!a) {
        if (out_w_logical) *out_w_logical = 0.0f;
        if (out_h_logical) *out_h_logical = 0.0f;
        return;
    }
    if (font_id >= IUI_ATLAS_MAX_FONTS) font_id = 0;
    uint16_t phys_px = (uint16_t)lroundf(logical_px * scale);
    if (phys_px < 9) phys_px = 9;
    iui_text_atlas_set_size(a, font_id, phys_px);

    hb_buffer_clear_contents(a->hb_buf);
    hb_buffer_add_utf8(a->hb_buf, str, len, 0, len);
    hb_buffer_guess_segment_properties(a->hb_buf);
    hb_shape(a->hb_fonts[font_id], a->hb_buf, NULL, 0);

    unsigned int count = 0;
    hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(a->hb_buf, &count);
    float pen = 0.0f;
    for (unsigned int i = 0; i < count; i++) {
        pen += (float)pos[i].x_advance / 64.0f;
    }
    if (font_id == IUI_FONT_ICON) {
        float sz = fmaxf(pen / scale, logical_px * 1.05f);
        if (out_w_logical) *out_w_logical = sz;
        if (out_h_logical) *out_h_logical = logical_px * 1.15f;
        return;
    }
    if (out_w_logical) *out_w_logical = pen / scale;
    if (out_h_logical) *out_h_logical = logical_px * 1.28f;
}

static void text_atlas_measure_cb(void *ud, uint16_t font_id, float logical_px, float scale,
                                  const char *text, int32_t len, float *out_w, float *out_h) {
    iui_text_atlas_measure((iui_text_atlas_t *)ud, font_id, logical_px, scale,
                           text, (int)len, out_w, out_h);
}

iui_text_measurer_t iui_text_atlas_measurer(iui_text_atlas_t *a) {
    return (iui_text_measurer_t){
        .ud      = a,
        .measure = a ? text_atlas_measure_cb : NULL,
    };
}
