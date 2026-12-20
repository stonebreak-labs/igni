#define _POSIX_C_SOURCE 200809L
#include "iui_icon_atlas.h"

#include <fcntl.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

bool iui_icon_atlas_init(iui_icon_atlas_t *a) {
    if (!a) return false;
    memset(a, 0, sizeof(*a));
    a->pixels = (uint8_t *)calloc((size_t)IUI_ICON_ATLAS_W * (size_t)IUI_ICON_ATLAS_H * 4u, 1u);
    a->pen_x = 2;
    a->pen_y = 2;
    a->row_h = 2;
    a->dirty = true;
    return a->pixels != NULL;
}

void iui_icon_atlas_destroy(iui_icon_atlas_t *a) {
    if (!a) return;
    free(a->pixels);
    memset(a, 0, sizeof(*a));
}

void iui_icon_atlas_clear(iui_icon_atlas_t *a) {
    if (!a || !a->pixels) return;
    memset(a->pixels, 0, (size_t)IUI_ICON_ATLAS_W * (size_t)IUI_ICON_ATLAS_H * 4u);
    a->pen_x = 2;
    a->pen_y = 2;
    a->row_h = 2;
    a->slot_count = 0;
    memset(a->slots, 0, sizeof(a->slots));
    a->dirty = true;
}

const iui_icon_slot_t *iui_icon_atlas_find(const iui_icon_atlas_t *a, const char *key) {
    if (!a || !key || !key[0]) return NULL;
    for (int i = 0; i < a->slot_count; i++) {
        if (a->slots[i].valid && strcmp(a->slots[i].key, key) == 0) {
            return &a->slots[i];
        }
    }
    return NULL;
}

const iui_icon_slot_t *iui_icon_atlas_load_png(iui_icon_atlas_t *a,
                                               const char *key,
                                               const char *png_path) {
    if (!a || !a->pixels || !key || !png_path) return NULL;
    const iui_icon_slot_t *existing = iui_icon_atlas_find(a, key);
    if (existing) return existing;
    if (a->slot_count >= IUI_ICON_MAX_SLOTS) return NULL;

    FILE *fp = fopen(png_path, "rb");
    if (!fp) return NULL;

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) { fclose(fp); return NULL; }
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); fclose(fp); return NULL; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return NULL;
    }

    png_init_io(png, fp);
    png_read_info(png, info);
    png_uint_32 w = png_get_image_width(png, info);
    png_uint_32 h = png_get_image_height(png, info);
    png_byte ct = png_get_color_type(png, info);
    png_byte bd = png_get_bit_depth(png, info);

    if (bd == 16) png_set_strip_16(png);
    if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    }
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png);
    }
    png_read_update_info(png, info);

    if (w == 0 || h == 0 || w > 96 || h > 96) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return NULL;
    }

    uint8_t *img = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
    png_bytep *rows = (png_bytep *)malloc(sizeof(png_bytep) * (size_t)h);
    if (!img || !rows) {
        free(img);
        free(rows);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return NULL;
    }
    for (png_uint_32 y = 0; y < h; y++) {
        rows[y] = img + (size_t)y * (size_t)w * 4u;
    }
    png_read_image(png, rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    free(rows);

    if (a->pen_x + (int)w + 2 >= IUI_ICON_ATLAS_W) {
        a->pen_x = 2;
        a->pen_y += a->row_h + 2;
        a->row_h = 2;
    }
    if (a->pen_y + (int)h + 2 >= IUI_ICON_ATLAS_H) {
        free(img);
        return NULL;
    }

    for (png_uint_32 y = 0; y < h; y++) {
        uint8_t *dst = a->pixels + ((size_t)(a->pen_y + (int)y) * IUI_ICON_ATLAS_W + (size_t)a->pen_x) * 4u;
        const uint8_t *src = img + (size_t)y * (size_t)w * 4u;
        for (png_uint_32 x = 0; x < w; x++) {
            unsigned alpha = src[x * 4u + 3u];
            dst[x * 4u + 0u] = (uint8_t)((src[x * 4u + 0u] * alpha + 127u) / 255u);
            dst[x * 4u + 1u] = (uint8_t)((src[x * 4u + 1u] * alpha + 127u) / 255u);
            dst[x * 4u + 2u] = (uint8_t)((src[x * 4u + 2u] * alpha + 127u) / 255u);
            dst[x * 4u + 3u] = (uint8_t)alpha;
        }
    }
    free(img);

    iui_icon_slot_t *s = &a->slots[a->slot_count++];
    memset(s, 0, sizeof(*s));
    snprintf(s->key, sizeof(s->key), "%s", key);
    s->w = (uint16_t)w;
    s->h = (uint16_t)h;
    s->u0 = (float)a->pen_x / (float)IUI_ICON_ATLAS_W;
    s->v0 = (float)a->pen_y / (float)IUI_ICON_ATLAS_H;
    s->u1 = (float)(a->pen_x + (int)w) / (float)IUI_ICON_ATLAS_W;
    s->v1 = (float)(a->pen_y + (int)h) / (float)IUI_ICON_ATLAS_H;
    s->valid = true;

    a->pen_x += (int)w + 2;
    if ((int)h > a->row_h) a->row_h = (int)h;
    a->dirty = true;
    return s;
}

static bool rasterize_svg_cached(const char *svg_path, const char *cache_png, int px_size) {
    struct stat sst, pst;
    if (stat(svg_path, &sst) != 0) return false;
    if (stat(cache_png, &pst) == 0 && pst.st_mtime >= sst.st_mtime && pst.st_size > 0) {
        return true;
    }
    char sz_str[16];
    char tmp_png[544];
    snprintf(sz_str, sizeof(sz_str), "%d", px_size);
    snprintf(tmp_png, sizeof(tmp_png), "%.500s.tmp.%ld", cache_png, (long)getpid());
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) {
            dup2(dn, STDIN_FILENO);
            dup2(dn, STDOUT_FILENO);
            dup2(dn, STDERR_FILENO);
            close(dn);
        }
        const char *argv[] = {
            "rsvg-convert", "-w", sz_str, "-h", sz_str, "--keep-aspect-ratio",
            svg_path, "-o", tmp_png, NULL
        };
        execvp("rsvg-convert", (char *const *)argv);
        _exit(127);
    }
    int status = 0;
    (void)waitpid(pid, &status, 0);
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
        stat(tmp_png, &pst) == 0 && pst.st_size > 0) {
        if (rename(tmp_png, cache_png) == 0) {
            return true;
        }
    }
    (void)unlink(tmp_png);
    return stat(cache_png, &pst) == 0 && pst.st_size > 0;
}

const iui_icon_slot_t *iui_icon_atlas_load_svg_cached(iui_icon_atlas_t *a,
                                                      const char *key,
                                                      const char *svg_path,
                                                      const char *cache_png,
                                                      int px_size) {
    if (!a || !key || !svg_path || !cache_png) return NULL;
    const iui_icon_slot_t *hit = iui_icon_atlas_find(a, key);
    if (hit) return hit;
    if (!rasterize_svg_cached(svg_path, cache_png, px_size)) return NULL;
    return iui_icon_atlas_load_png(a, key, cache_png);
}
