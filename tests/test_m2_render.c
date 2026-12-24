#define _POSIX_C_SOURCE 200809L
#include "../examples/m2_showcase_scene.h"
#include "../examples/flagship_site/site_music_viz.h"
#include "../examples/flagship_site/site_nocturne.h"
#include <igni/backends/wayland/ig_wayland.h>
#include FT_MODULE_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { g_passed++; } \
        else { g_failed++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
    } while (0)

static bool region_has_variance(const uint8_t *rgba, uint32_t img_w, uint32_t img_h,
                                ig_rect_t r, float scale, uint32_t *out_unique) {
    uint32_t x0 = (uint32_t)fmaxf(0.0f, floorf(r.x * scale));
    uint32_t y0 = (uint32_t)fmaxf(0.0f, floorf(r.y * scale));
    uint32_t x1 = (uint32_t)fminf((float)img_w, ceilf((r.x + r.w) * scale));
    uint32_t y1 = (uint32_t)fminf((float)img_h, ceilf((r.y + r.h) * scale));
    if (x1 <= x0 || y1 <= y0) return false;

    uint32_t first_px = 0u;
    bool have_first = false;
    uint32_t diff_cnt = 0u;
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            const uint8_t *p = rgba + ((size_t)y * (size_t)img_w + (size_t)x) * 4u;
            uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2];
            if (!have_first) { first_px = v; have_first = true; }
            else if (v != first_px) diff_cnt++;
        }
    }
    if (out_unique) *out_unique = diff_cnt;
    return diff_cnt > 16u;
}

static void test_vector_engine(void) {
    ig_path_t p;
    ig_vec_mesh_t m;
    ig_path_init(&p, ig_alloc_default());
    ig_vec_mesh_init(&m, ig_alloc_default());

    /* Concave 5-point star polygon fill */
    for (int i = 0; i < 10; i++) {
        float ang = (float)i * (3.14159265f / 5.0f);
        float rad = (i % 2 == 0) ? 40.0f : 16.0f;
        float x = 50.0f + cosf(ang) * rad;
        float y = 50.0f + sinf(ang) * rad;
        if (i == 0) ig_path_move_to(&p, x, y);
        else        ig_path_line_to(&p, x, y);
    }
    ig_path_close(&p);

    bool ok_fill = ig_vec_tessellate_fill(p.cmds, p.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                           ig_rgba(0.2f, 0.7f, 1.0f, 1.0f), 1.0f, &m);
    CHECK(ok_fill && m.vtx_count >= 10u && m.idx_count >= 24u, "concave star ear-clipping fill");

    uint32_t prev_idx = m.idx_count;
    bool ok_stroke = ig_vec_tessellate_stroke(p.cmds, p.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                               2.0f, ig_rgba(1.0f, 1.0f, 1.0f, 1.0f), 1.0f, &m);
    CHECK(ok_stroke && m.idx_count > prev_idx, "AA stroke expansion produces triangles");

    /* Regression: open Bezier arc MUST generate 0 fill triangles, while closed rounded rect fills */
    {
        ig_path_t open_arc;
        ig_path_init(&open_arc, ig_alloc_default());
        ig_path_move_to(&open_arc, 10.0f, 40.0f);
        ig_path_quad_to(&open_arc, 60.0f, 4.0f, 110.0f, 40.0f);
        ig_vec_mesh_clear(&m);
        bool ok_open_fill = ig_vec_tessellate_fill(open_arc.cmds, open_arc.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                                    ig_rgba(1.0f, 0.3f, 0.1f, 1.0f), 1.0f, &m);
        CHECK(ok_open_fill && m.vtx_count == 0u && m.idx_count == 0u,
              "open Bezier subpath generates 0 fill triangles (never auto-closes)");
        bool ok_open_stroke = ig_vec_tessellate_stroke(open_arc.cmds, open_arc.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                                        2.0f, ig_rgba(1.0f, 0.3f, 0.1f, 1.0f), 1.0f, &m);
        CHECK(ok_open_stroke && m.idx_count > 0u, "open Bezier subpath strokes cleanly");

        ig_path_clear(&open_arc);
        ig_path_rounded_rect(&open_arc, 8.0f, 8.0f, 64.0f, 36.0f, 8.0f);
        ig_vec_mesh_clear(&m);
        bool ok_closed_fill = ig_vec_tessellate_fill(open_arc.cmds, open_arc.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                                      ig_rgba(0.2f, 0.7f, 1.0f, 1.0f), 1.0f, &m);
        CHECK(ok_closed_fill && m.idx_count > 0u, "closed rounded rect generates fill triangles");
        ig_path_free(&open_arc);
    }

    /* Verify every built-in vector icon tessellates cleanly with valid indices */
    static const ig_icon_t all_icons[] = {
        IG_ICON_PLUS, IG_ICON_MINUS, IG_ICON_CLOSE, IG_ICON_CHECK,
        IG_ICON_CHEVRON_RIGHT, IG_ICON_CHEVRON_DOWN, IG_ICON_CHEVRON_UP, IG_ICON_CHEVRON_LEFT,
        IG_ICON_SEARCH, IG_ICON_SETTINGS, IG_ICON_SUN_MOON, IG_ICON_SUN, IG_ICON_MOON,
        IG_ICON_PLAY, IG_ICON_PAUSE, IG_ICON_FOLDER, IG_ICON_FILE, IG_ICON_CODE,
        IG_ICON_TERMINAL, IG_ICON_SLIDERS, IG_ICON_LAYERS, IG_ICON_SPARKLES,
        IG_ICON_COPY, IG_ICON_WINDOW, IG_ICON_MENU, IG_ICON_INFO, IG_ICON_WARNING,
        IG_ICON_ERROR, IG_ICON_ARROW_RIGHT, IG_ICON_EXTERNAL_LINK, IG_ICON_EYE, IG_ICON_ZAP, IG_ICON_MESSAGE
    };
    bool all_ok = true;
    for (size_t i = 0u; i < sizeof(all_icons) / sizeof(all_icons[0]); i++) {
        ig_vec_mesh_clear(&m);
        bool ok = ig_icon_tessellate(all_icons[i], (ig_rect_t){ 0, 0, 24, 24 },
                                      ig_rgba(1, 1, 1, 1), 0.85f, &m);
        if (!ok || m.vtx_count == 0u || m.idx_count == 0u || (m.idx_count % 3u) != 0u) {
            all_ok = false;
            break;
        }
        for (uint32_t k = 0u; k < m.idx_count; k++) {
            if (m.indices[k] >= m.vtx_count) { all_ok = false; break; }
        }
    }
    CHECK(all_ok, "all 32 built-in vector icons tessellate cleanly with valid indices");

    ig_vec_mesh_free(&m);
    ig_path_free(&p);
}

static bool write_zoom4_crop(const char *path, const uint8_t *rgba, uint32_t img_w, uint32_t img_h,
                             uint32_t cx, uint32_t cy, uint32_t cw, uint32_t ch) {
    if (!path || !rgba || cx >= img_w || cy >= img_h) return false;
    if (cx + cw > img_w) cw = img_w - cx;
    if (cy + ch > img_h) ch = img_h - cy;
    uint32_t zw = cw * 4u;
    uint32_t zh = ch * 4u;
    uint8_t *out = (uint8_t *)malloc((size_t)zw * (size_t)zh * 4u);
    if (!out) return false;
    for (uint32_t y = 0u; y < ch; y++) {
        for (uint32_t x = 0u; x < cw; x++) {
            const uint8_t *src = rgba + ((size_t)(cy + y) * (size_t)img_w + (size_t)(cx + x)) * 4u;
            for (uint32_t dy = 0u; dy < 4u; dy++) {
                for (uint32_t dx = 0u; dx < 4u; dx++) {
                    uint8_t *dst = out + ((size_t)(y * 4u + dy) * (size_t)zw + (size_t)(x * 4u + dx)) * 4u;
                    dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = 255u;
                }
            }
        }
    }
    bool ok = ig_vk_write_png(path, out, zw, zh);
    free(out);
    return ok;
}

static double glyph_atlas_centroid_x(const ig_text_atlas_t *a, const ig_atlas_glyph_t *g) {
    if (!a || !g || g->w == 0u || g->h == 0u) return 0.0;
    uint32_t ax = (uint32_t)lroundf(g->u0 * (float)IG_ATLAS_W);
    uint32_t ay = (uint32_t)lroundf(g->v0 * (float)IG_ATLAS_H);
    double sum_w = 0.0, sum_x = 0.0;
    for (uint32_t r = 0u; r < g->h; r++) {
        const uint8_t *row = a->pixels + (size_t)(ay + r) * (size_t)IG_ATLAS_W + (size_t)ax;
        for (uint32_t c = 0u; c < g->w; c++) {
            double v = (double)row[c];
            sum_w += v;
            sum_x += v * ((double)g->bearing_x + (double)c + 0.5);
        }
    }
    return sum_w > 0.0 ? (sum_x / sum_w) : 0.0;
}

static bool glyph_bitmaps_equal(const ig_text_atlas_t *a,
                                const ig_atlas_glyph_t *g0,
                                const ig_atlas_glyph_t *g1) {
    if (!a || !g0 || !g1) return false;
    if (g0->w != g1->w || g0->h != g1->h || g0->bearing_x != g1->bearing_x) return false;
    uint32_t ax0 = (uint32_t)lroundf(g0->u0 * (float)IG_ATLAS_W);
    uint32_t ay0 = (uint32_t)lroundf(g0->v0 * (float)IG_ATLAS_H);
    uint32_t ax1 = (uint32_t)lroundf(g1->u0 * (float)IG_ATLAS_W);
    uint32_t ay1 = (uint32_t)lroundf(g1->v0 * (float)IG_ATLAS_H);
    for (uint32_t r = 0u; r < g0->h; r++) {
        const uint8_t *r0 = a->pixels + (size_t)(ay0 + r) * (size_t)IG_ATLAS_W + (size_t)ax0;
        const uint8_t *r1 = a->pixels + (size_t)(ay1 + r) * (size_t)IG_ATLAS_W + (size_t)ax1;
        if (memcmp(r0, r1, g0->w) != 0) return false;
    }
    return true;
}

static void test_oled_4phase_atlas(ig_text_atlas_t *atlas) {
    FT_Bool no_dark = 1;
    FT_Error perr = FT_Property_Get(atlas->ft, "autofitter", "no-stem-darkening", &no_dark);
    CHECK(perr == 0 && no_dark == 0, "FreeType autofitter native stem darkening is enabled");

    FT_Face face = atlas->faces[IG_ATLAS_SANS_REGULAR];
    static const uint32_t k_chars[] = { 'i', 'l', 'a', 'e' };
    for (size_t ci = 0u; ci < sizeof(k_chars) / sizeof(k_chars[0]); ci++) {
        FT_UInt gidx = FT_Get_Char_Index(face, k_chars[ci]);
        CHECK(gidx != 0u, "glyph index found for OLED phase test char");
        const ig_atlas_glyph_t *gs[4];
        double cx[4];
        for (uint8_t p = 0u; p < 4u; p++) {
            gs[p] = ig_text_atlas_get(atlas, IG_ATLAS_SANS_REGULAR, 14u, gidx, p);
            CHECK(gs[p] != NULL && gs[p]->phase == p && gs[p]->w > 0u && gs[p]->h > 0u,
                  "4-phase atlas entry cached with matching phase");
            cx[p] = glyph_atlas_centroid_x(atlas, gs[p]);
        }
        bool all_distinct = true;
        for (uint8_t p0 = 0u; p0 < 4u; p0++) {
            for (uint8_t p1 = (uint8_t)(p0 + 1u); p1 < 4u; p1++) {
                if (glyph_bitmaps_equal(atlas, gs[p0], gs[p1])) all_distinct = false;
            }
        }
        CHECK(all_distinct, "phases 0..3 produce 4 distinct grayscale glyph bitmaps");
        bool mono_shift = (cx[1] > cx[0] + 0.12 && cx[2] > cx[1] + 0.12 && cx[3] > cx[2] + 0.12);
        CHECK(mono_shift, "phases 0..3 advance horizontal centroid monotonically by ~0.25 px");
        printf("[M5 4-Phase '%c' @14px] centroids: p0=%.3f p1=%.3f (+%.3f) p2=%.3f (+%.3f) p3=%.3f (+%.3f)\n",
               (char)k_chars[ci], cx[0], cx[1], cx[1] - cx[0], cx[2], cx[2] - cx[1], cx[3], cx[3] - cx[2]);
    }
}

static ig_rgba_t hex_rgba(uint32_t rgb) {
    return ig_rgba((float)((rgb >> 16) & 0xffu) / 255.0f,
                    (float)((rgb >> 8)  & 0xffu) / 255.0f,
                    (float)(rgb         & 0xffu) / 255.0f, 1.0f);
}

static double measure_strip_weight(const uint8_t *rgba, uint32_t img_w, uint32_t img_h,
                                   ig_rect_t r, float scale, ig_rgba_t fg, ig_rgba_t bg,
                                   uint32_t *out_max_rgb_diff) {
    uint32_t x0 = (uint32_t)fmaxf(0.0f, floorf(r.x * scale));
    uint32_t y0 = (uint32_t)fmaxf(0.0f, floorf(r.y * scale));
    uint32_t x1 = (uint32_t)fminf((float)img_w, ceilf((r.x + r.w) * scale));
    uint32_t y1 = (uint32_t)fminf((float)img_h, ceilf((r.y + r.h) * scale));
    if (x1 <= x0 || y1 <= y0) return 0.0;

    double fg_y = 0.2126 * fg.r + 0.7152 * fg.g + 0.0722 * fg.b;
    double bg_y = 0.2126 * bg.r + 0.7152 * bg.g + 0.0722 * bg.b;
    double span = fabs(fg_y - bg_y);
    if (span < 0.05) span = 0.05;

    double total = 0.0;
    uint32_t max_chroma = 0u;
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            const uint8_t *p = rgba + ((size_t)y * (size_t)img_w + (size_t)x) * 4u;
            uint32_t drg = (uint32_t)abs((int)p[0] - (int)p[1]);
            uint32_t dgb = (uint32_t)abs((int)p[1] - (int)p[2]);
            uint32_t drb = (uint32_t)abs((int)p[0] - (int)p[2]);
            uint32_t mc = drg > dgb ? drg : dgb;
            if (drb > mc) mc = drb;
            if (mc > max_chroma) max_chroma = mc;

            double py = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
            double frac = fabs(py - bg_y) / span;
            if (frac > 1.0) frac = 1.0;
            if (frac > 0.02) total += frac;
        }
    }
    if (out_max_rgb_diff) *out_max_rgb_diff = max_chroma;
    return total / (double)((x1 - x0) * (y1 - y0));
}

static void test_oled_calibration_strip(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    ig_win_t cal_win = ig_win_create(ctx, "OLED Calibration Strip", 1200.0f, 820.0f, 1.0f);
    CHECK(!ig_win_is_null(cal_win), "OLED calibration window created");
    ig_node_t root = ig_win_root(ctx, cal_win);

    ig_rgba_t bg_dark  = hex_rgba(0x111113u);
    ig_rgba_t bg_light = hex_rgba(0xf5f5f7u);

    typedef struct { const char *name; uint32_t hex; bool neutral; } swatch_t;
    static const swatch_t k_dark_sw[] = {
        { "White #fafafa",  0xfafafau, true  },
        { "Muted #a1a1aa",  0xa1a1aau, false },
        { "Ember #f05d2e",  0xf05d2eu, false },
        { "Emerald #34d399",0x34d399u, false },
        { "Cyan #38bdf8",   0x38bdf8u, false },
        { "Indigo #818cf8", 0x818cf8u, false },
        { "Amber #fbbf24",  0xfbbf24u, false },
        { "Rose #fb7185",   0xfb7185u, false },
    };
    static const swatch_t k_light_sw[] = {
        { "Ink #100f0f",    0x100f0fu, true  },
        { "Muted #52525b",  0x52525bu, false },
        { "Ember #c2410c",  0xc2410cu, false },
        { "Blue #1d4ed8",   0x1d4ed8u, false },
    };
    static const ig_type_role_t k_roles[] = {
        IG_TYPE_SMALL, IG_TYPE_BODY, IG_TYPE_H3, IG_TYPE_H2, IG_TYPE_H1
    };
    static const char *k_role_lbl[] = { "12px", "14px", "16px", "19px", "25px" };

    float saved_base_px = ig_ctx_theme(ctx)->base_font_px;
    ig_theme_set_base_font(ctx, 14.0f);

    ig_node_t dark_nodes[8];
    ig_node_t light_nodes[4];

    const char *sample = "iliili minim AVATAR Typography 0123456789 Ignite OLED";
    const char *mono_sample = "if (cov <= 0.002f) return pow(cov, gamma_exp);";

    IG_MOUNT(ctx, root) {
        IG_ROW(&(ig_row_t){ .fill = true, .gap = ig_px(0.0f) }) {
            /* Left pane: Carbon Dark (#111113) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_px(600.0f), .h = ig_px(820.0f),
                            .pad = { ig_px(20.0f), ig_px(20.0f), ig_px(20.0f), ig_px(20.0f) },
                            .gap = ig_px(8.0f) },
                .style  = { .bg_color = bg_dark },
            }) {
                for (size_t i = 0u; i < 8u; i++) {
                    char line[128];
                    snprintf(line, sizeof(line), "%-15s %s", k_dark_sw[i].name, sample);
                    dark_nodes[i] = IG_TEXT(line, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_color = hex_rgba(k_dark_sw[i].hex),
                    });
                }
                IG_TEXT(mono_sample, &(ig_text_t){
                    .role = IG_TYPE_BODY, .monospace = true, .fg_color = hex_rgba(0xfafafau),
                });
                for (size_t s = 0u; s < 5u; s++) {
                    char line[96];
                    snprintf(line, sizeof(line), "%s  iliili minim AVATAR Ignite OLED 0123", k_role_lbl[s]);
                    IG_TEXT(line, &(ig_text_t){
                        .role = k_roles[s], .fg_color = hex_rgba(0xfafafau),
                    });
                }
                IG_TEXT("14px Ember Accent: iliili minim AVATAR Igni OLED", &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_color = hex_rgba(0xf05d2eu),
                });
            }

            /* Right pane: Alabaster Light (#f5f5f7) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_px(600.0f), .h = ig_px(820.0f),
                            .pad = { ig_px(20.0f), ig_px(20.0f), ig_px(20.0f), ig_px(20.0f) },
                            .gap = ig_px(8.0f) },
                .style  = { .bg_color = bg_light },
            }) {
                for (size_t i = 0u; i < 4u; i++) {
                    char line[128];
                    snprintf(line, sizeof(line), "%-15s %s", k_light_sw[i].name, sample);
                    light_nodes[i] = IG_TEXT(line, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_color = hex_rgba(k_light_sw[i].hex),
                    });
                }
                IG_TEXT(mono_sample, &(ig_text_t){
                    .role = IG_TYPE_BODY, .monospace = true, .fg_color = hex_rgba(0x100f0fu),
                });
                for (size_t s = 0u; s < 5u; s++) {
                    char line[96];
                    snprintf(line, sizeof(line), "%s  iliili minim AVATAR Ignite OLED 0123", k_role_lbl[s]);
                    IG_TEXT(line, &(ig_text_t){
                        .role = k_roles[s], .fg_color = hex_rgba(0x100f0fu),
                    });
                }
                IG_TEXT("14px Deep Ember: iliili minim AVATAR Igni OLED", &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_color = hex_rgba(0xc2410cu),
                });
            }
        }
    }

    /* Render 1.0x (1200x820 — 27" 1440p ~109 PPI QD-OLED) */
    uint32_t pw1 = 1200u, ph1 = 820u;
    uint8_t *buf1 = (uint8_t *)malloc((size_t)pw1 * (size_t)ph1 * 4u);
    CHECK(buf1 != NULL, "alloc 1.0x calibration buffer");
    CHECK(ig_wl_backend_render_win(be, cal_win, true, "/tmp/ig_m2_shots/m5_oled_cal_1x.png", buf1),
          "render 1.0x OLED calibration strip");

    /* Quantitative grayscale & stroke-weight uniformity audit at 1.0x */
    double dark_w[8];
    uint32_t max_chroma_dark_white = 0u;
    printf("[M5 OLED 1.0x Dark Weights]");
    for (size_t i = 0u; i < 8u; i++) {
        uint32_t mc = 0u;
        dark_w[i] = measure_strip_weight(buf1, pw1, ph1, ig_node_rect(ctx, dark_nodes[i]),
                                         1.0f, hex_rgba(k_dark_sw[i].hex), bg_dark, &mc);
        if (i == 0u) max_chroma_dark_white = mc;
        printf(" %s=%.4f", k_dark_sw[i].name, dark_w[i]);
    }
    printf("\n");
    CHECK(max_chroma_dark_white <= 2u, "zero RGB subpixel fringing on neutral white-on-dark text (<=2 LSB)");
    bool dark_uniform = true;
    for (size_t i = 1u; i < 8u; i++) {
        double ratio = dark_w[i] / dark_w[0];
        if (ratio < 0.85 || ratio > 1.15) dark_uniform = false;
    }
    CHECK(dark_uniform, "uniform perceived stroke weight across all 8 dark-mode colors (within +/-15% of white)");

    double light_w[4];
    uint32_t max_chroma_light_ink = 0u;
    printf("[M5 OLED 1.0x Light Weights]");
    for (size_t i = 0u; i < 4u; i++) {
        uint32_t mc = 0u;
        light_w[i] = measure_strip_weight(buf1, pw1, ph1, ig_node_rect(ctx, light_nodes[i]),
                                          1.0f, hex_rgba(k_light_sw[i].hex), bg_light, &mc);
        if (i == 0u) max_chroma_light_ink = mc;
        printf(" %s=%.4f", k_light_sw[i].name, light_w[i]);
    }
    printf("\n");
    CHECK(max_chroma_light_ink <= 2u, "zero RGB subpixel fringing on neutral dark-on-light text (<=2 LSB)");
    bool light_uniform = true;
    for (size_t i = 1u; i < 4u; i++) {
        double ratio = light_w[i] / light_w[0];
        if (ratio < 0.85 || ratio > 1.15) light_uniform = false;
    }
    CHECK(light_uniform, "uniform perceived stroke weight across all 4 light-mode colors (within +/-15% of #100f0f)");
    CHECK(light_w[0] > 0.110, "dark-on-light #100f0f stems remain rich and non-washed-out (>0.110)");

    /* Save 4x nearest-neighbor zoomed pixel crops at 1.0x */
    CHECK(write_zoom4_crop("/tmp/ig_m2_shots/m5_zoom4_dark_colors_1x.png",  buf1, pw1, ph1, 120u,  18u, 280u, 225u),
          "write 4x zoom crop: 1.0x dark colors");
    CHECK(write_zoom4_crop("/tmp/ig_m2_shots/m5_zoom4_dark_sizes_1x.png",   buf1, pw1, ph1,  18u, 240u, 320u, 180u),
          "write 4x zoom crop: 1.0x dark sizes");
    CHECK(write_zoom4_crop("/tmp/ig_m2_shots/m5_zoom4_light_colors_1x.png", buf1, pw1, ph1, 720u,  18u, 280u, 140u),
          "write 4x zoom crop: 1.0x light colors");
    CHECK(write_zoom4_crop("/tmp/ig_m2_shots/m5_zoom4_light_sizes_1x.png",  buf1, pw1, ph1, 618u, 150u, 320u, 180u),
          "write 4x zoom crop: 1.0x light sizes");
    free(buf1);

    /* Render 1.25x (1500x1025 — laptop OLED) */
    ig_win_resize(ctx, cal_win, 1200.0f, 820.0f, 1.25f);
    uint32_t pw2 = 1500u, ph2 = 1025u;
    uint8_t *buf2 = (uint8_t *)malloc((size_t)pw2 * (size_t)ph2 * 4u);
    CHECK(buf2 != NULL, "alloc 1.25x calibration buffer");
    CHECK(ig_wl_backend_render_win(be, cal_win, true, "/tmp/ig_m2_shots/m5_oled_cal_125x.png", buf2),
          "render 1.25x OLED calibration strip");
    CHECK(write_zoom4_crop("/tmp/ig_m2_shots/m5_zoom4_dark_colors_125x.png",  buf2, pw2, ph2, 150u,  22u, 320u, 275u),
          "write 4x zoom crop: 1.25x dark colors");
    CHECK(write_zoom4_crop("/tmp/ig_m2_shots/m5_zoom4_light_colors_125x.png", buf2, pw2, ph2, 900u,  22u, 320u, 175u),
          "write 4x zoom crop: 1.25x light colors");
    free(buf2);

    ig_win_destroy(ctx, cal_win);
    ig_theme_set_base_font(ctx, saved_base_px);
}

static void test_rounded_clip_border_corner(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    /* Regression: rounded bordered clipped container with flush bright square child
     * (+ nested radius=0 clip child + orange box right above it) must:
     *  1. Keep exterior corner pixels pure background (<= 2 LSB),
     *  2. Keep all 4 straight edges & 4 rounded corner arcs pure neutral gray (|R-B|<=4, |R-G|<=4),
     *  3. Preserve circular TL/BL symmetry with zero square child corner poke-through. */
    ig_win_t win = ig_win_create(ctx, "Corner Clip Test", 240.0f, 240.0f, 1.0f);
    CHECK(!ig_win_is_null(win), "create 240x240 rounded-clip border test window");
    ig_node_t root = ig_win_root(ctx, win);

    const ig_rgba_t bg_col     = ig_rgba(0.06f, 0.06f, 0.06f, 1.0f);
    const ig_rgba_t border_col = ig_rgba(0.55f, 0.55f, 0.55f, 1.0f);
    const ig_rgba_t orange_col = ig_rgba(1.00f, 0.35f, 0.05f, 1.0f);
    const ig_rgba_t cyan_col   = ig_rgba(0.05f, 0.85f, 1.00f, 1.0f);
    const ig_rgba_t red_col    = ig_rgba(1.00f, 0.08f, 0.08f, 1.0f);
    const ig_rgba_t mag_col    = ig_rgba(1.00f, 0.10f, 0.90f, 1.0f);

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL },
            .style  = { .bg_color = bg_col },
        }) {
            /* Bright orange box sitting directly above the rounded frame */
            ig_node_t ob = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, ig_builder_parent(ctx), ob);
            {
                ig_layout_in_t li = ig_layout_in_default();
                li.pos = IG_POS_ABSOLUTE; li.inset_x = ig_px(40.0f); li.inset_y = ig_px(8.0f);
                li.width = ig_px(160.0f); li.height = ig_px(20.0f);
                ig_node_set_layout(ctx, ob, &li);
                ig_style_t st = ig_style_default();
                st.bg_kind = IG_BG_SOLID; st.bg_color = orange_col;
                ig_node_set_style(ctx, ob, &st);
            }

            /* Rounded bordered clipped container [40, 40, 160, 160], border=1px neutral gray, r=10px */
            ig_node_t frame = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, ig_builder_parent(ctx), frame);
            {
                ig_layout_in_t li = ig_layout_in_default();
                li.pos = IG_POS_ABSOLUTE; li.inset_x = ig_px(40.0f); li.inset_y = ig_px(40.0f);
                li.width = ig_px(160.0f); li.height = ig_px(160.0f);
                li.dir = IG_DIR_COL; li.clip_overflow = true;
                ig_node_set_layout(ctx, frame, &li);
                ig_style_t st = ig_style_default();
                st.bg_kind = IG_BG_SOLID; st.bg_color = bg_col;
                st.border_w = 1.0f; st.border_color = border_col;
                st.radius = ig_radii_all(10.0f);
                ig_node_set_style(ctx, frame, &st);
            }

            /* Top flush square child with bright red border + cyan fill (simulates flush navbar) */
            ig_node_t top_child = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, frame, top_child);
            {
                ig_layout_in_t li = ig_layout_in_default();
                li.width = ig_pct(100.0f); li.height = ig_px(80.0f);
                ig_node_set_layout(ctx, top_child, &li);
                ig_style_t st = ig_style_default();
                st.bg_kind = IG_BG_SOLID; st.bg_color = cyan_col;
                st.border_w = 1.0f; st.border_color = red_col;
                st.radius = ig_radii_all(0.0f);
                ig_node_set_style(ctx, top_child, &st);
            }

            /* Bottom nested radius=0 clipped child containing bright magenta square fill */
            ig_node_t bot_clip = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, frame, bot_clip);
            {
                ig_layout_in_t li = ig_layout_in_default();
                li.width = ig_pct(100.0f); li.height = ig_px(80.0f);
                li.clip_overflow = true;
                ig_node_set_layout(ctx, bot_clip, &li);
                ig_style_t st = ig_style_default();
                st.bg_kind = IG_BG_SOLID; st.bg_color = mag_col;
                st.radius = ig_radii_all(0.0f);
                ig_node_set_style(ctx, bot_clip, &st);
            }
        }
    }

    uint32_t pw = 0u, ph = 0u;
    CHECK(ig_wl_backend_win_phys_size(be, win, &pw, &ph) && pw == 240u && ph == 240u,
          "rounded-clip border test window is 240x240");
    uint8_t *buf = (uint8_t *)calloc((size_t)pw * (size_t)ph * 4u, 1u);
    CHECK(buf != NULL, "alloc rounded-clip border test buffer");
    CHECK(ig_wl_backend_render_win(be, win, true, "/tmp/ig_m2_shots/test_rounded_clip_border.png", buf),
          "render rounded-clip border test PNG");
    (void)write_zoom4_crop("/tmp/ig_m2_shots/test_rounded_clip_tl_400.png", buf, pw, ph, 34u, 34u, 36u, 36u);
    (void)write_zoom4_crop("/tmp/ig_m2_shots/test_rounded_clip_bl_400.png", buf, pw, ph, 34u, 170u, 36u, 36u);

    /* Sample background reference at (10, 120) */
    const uint8_t *bg_ref = buf + ((size_t)120u * pw + 10u) * 4u;

    /* 1. Exterior corner pixels outside the r=10 circular arc MUST remain pure background (<= 2 LSB) */
    const uint32_t ext_pts[][2] = {
        { 40u, 40u }, { 41u, 40u }, { 40u, 41u },
        { 199u, 40u }, { 198u, 40u }, { 199u, 41u },
        { 40u, 199u }, { 41u, 199u }, { 40u, 198u },
        { 199u, 199u }, { 198u, 199u }, { 199u, 198u },
    };
    int max_ext_err = 0;
    for (size_t i = 0u; i < sizeof(ext_pts) / sizeof(ext_pts[0]); i++) {
        const uint8_t *p = buf + ((size_t)ext_pts[i][1] * pw + ext_pts[i][0]) * 4u;
        for (int ch = 0; ch < 3; ch++) {
            int d = abs((int)p[ch] - (int)bg_ref[ch]);
            if (d > max_ext_err) max_ext_err = d;
        }
    }
    CHECK(max_ext_err <= 2, "exterior rounded-corner pixels remain pure background (<= 2 LSB, zero square corner bleed)");

    /* 2. All 4 straight border edges MUST remain pure neutral gray (|R-B| <= 4, |R-G| <= 4, R >= 100) */
    const uint32_t edge_pts[][2] = {
        { 120u, 40u }, { 120u, 199u }, { 40u, 70u }, { 199u, 70u }, { 40u, 150u }, { 199u, 150u },
    };
    int max_edge_chroma = 0;
    int min_edge_luma   = 255;
    for (size_t i = 0u; i < sizeof(edge_pts) / sizeof(edge_pts[0]); i++) {
        const uint8_t *p = buf + ((size_t)edge_pts[i][1] * pw + edge_pts[i][0]) * 4u;
        int drb = abs((int)p[0] - (int)p[2]);
        int drg = abs((int)p[0] - (int)p[1]);
        if (drb > max_edge_chroma) max_edge_chroma = drb;
        if (drg > max_edge_chroma) max_edge_chroma = drg;
        if ((int)p[0] < min_edge_luma) min_edge_luma = (int)p[0];
    }
    CHECK(max_edge_chroma <= 4 && min_edge_luma >= 100,
          "all 4 straight border edges remain continuous neutral gray (zero child overwrite/bleed)");

    /* 3. All 4 outer rounded corner arc pixels (dist = sqrt(7.5^2 + 6.5^2) = 9.92 px on r=10 outer arc,
     *    outside inner AA band r_in=9) must stay pure neutral gray (|R-B| <= 4, |R-G| <= 4, zero child/orange bleed) */
    const uint32_t arc_pts[][2] = {
        { 42u, 43u }, { 43u, 42u },
        { 197u, 43u }, { 196u, 42u },
        { 42u, 196u }, { 43u, 197u },
        { 197u, 196u }, { 196u, 197u },
    };
    int max_arc_chroma = 0;
    int min_arc_luma   = 255;
    for (size_t i = 0u; i < 8u; i++) {
        const uint8_t *p = buf + ((size_t)arc_pts[i][1] * pw + arc_pts[i][0]) * 4u;
        int drb = abs((int)p[0] - (int)p[2]);
        int drg = abs((int)p[0] - (int)p[1]);
        if (drb > max_arc_chroma) max_arc_chroma = drb;
        if (drg > max_arc_chroma) max_arc_chroma = drg;
        if ((int)p[0] < min_arc_luma) min_arc_luma = (int)p[0];
    }
    CHECK(max_arc_chroma <= 4 && min_arc_luma >= 75,
          "all 4 rounded corner arc pixels stay pure neutral gray (|R-B| <= 4, zero orange/child bleed)");

    /* 4. Circular symmetry between TL and BL corners across the exterior + arc pixels */
    int max_sym_err = 0;
    for (uint32_t dy = 0u; dy < 5u; dy++) {
        for (uint32_t dx = 0u; dx < 5u; dx++) {
            /* Exclude interior pixels (distance to arc center (50,50) < 9.0) where top is cyan and bottom is magenta */
            float dist = hypotf(10.0f - ((float)dx + 0.5f), 10.0f - ((float)dy + 0.5f));
            if (dist < 9.2f) continue;
            const uint8_t *ptl = buf + ((size_t)(40u + dy) * pw + (40u + dx)) * 4u;
            const uint8_t *pbl = buf + ((size_t)(199u - dy) * pw + (40u + dx)) * 4u;
            for (int ch = 0; ch < 3; ch++) {
                int d = abs((int)ptl[ch] - (int)pbl[ch]);
                if (d > max_sym_err) max_sym_err = d;
            }
        }
    }
    CHECK(max_sym_err <= 4, "TL and BL rounded corners have smooth circular symmetry (<= 4 LSB)");
    printf("[Corner Clip Test] max_ext_err=%d max_edge_chroma=%d min_edge_luma=%d max_arc_chroma=%d min_arc_luma=%d max_sym_err=%d\n",
           max_ext_err, max_edge_chroma, min_edge_luma, max_arc_chroma, min_arc_luma, max_sym_err);

    free(buf);
    ig_win_destroy(ctx, win);
}

static void test_hidpi_125_caret_precision(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    /* Regression: at fractional 1.25x HiDPI, the editor caret MUST keep 100% identical
     * physical pixel width across every consecutive column (zero 2px <-> 3px wobble)
     * and track exact monospace glyph boundaries within <= 0.55 physical px. */
    ig_win_t win = ig_win_create(ctx, "HiDPI 1.25x Caret Test", 480.0f, 120.0f, 1.25f);
    CHECK(!ig_win_is_null(win), "create 1.25x HiDPI caret precision test window");
    be->atlas.measure_dpi_scale = 1.25f;

    ig_doc_t doc = ig_doc_create(ctx, "abcdefghij0123456789");
    ig_node_t ed = IG_NODE_NULL;
    ig_node_t root = ig_win_root(ctx, win);
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .pad = ig_pad_rem(0.5f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            ed = IG_CODE_EDITOR(&(ig_editor_t){
                .doc = doc, .lang = IG_LANG_NONE, .line_numbers = true,
                .h = ig_rem(5.0f),
            });
        }
    }
    ig_focus_set(ctx, ed);

    uint32_t pw = 0u, ph = 0u;
    CHECK(ig_wl_backend_win_phys_size(be, win, &pw, &ph) && pw == 600u && ph == 150u,
          "1.25x HiDPI caret test framebuffer is 600x150");
    uint8_t *buf = (uint8_t *)calloc((size_t)pw * (size_t)ph * 4u, 1u);
    CHECK(buf != NULL, "alloc 1.25x caret test buffer");

    /* Exact single-character physical advance for Adwaita Mono at 1.25x */
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float adv1_phys = ig_text_atlas_measure_run(&be->atlas, IG_ATLAS_MONO_REGULAR,
                                                 tok->fs_code, 1.25f, "a", 1u) * 1.25f;

    uint32_t widths[10];
    double   centers[10];
    bool     all_found = true;
    uint32_t min_w = 999u, max_w = 0u;

    for (uint32_t col = 0u; col < 10u; col++) {
        ig_doc_set_cursor(ctx, doc, col, false);
        bool ok = ig_wl_backend_render_win(be, win, true, NULL, buf);
        if (!ok) { all_found = false; break; }

        /* Save 400% zoomed crops for visual inspection on col 3 and col 6 */
        if (col == 3u) {
            (void)write_zoom4_crop("/tmp/ig_m2_shots/caret_125x_col3_400.png", buf, pw, ph, 55u, 10u, 150u, 45u);
        } else if (col == 6u) {
            (void)write_zoom4_crop("/tmp/ig_m2_shots/caret_125x_col6_400.png", buf, pw, ph, 55u, 10u, 150u, 45u);
        }

        /* Scan interior of line 0 for vivid orange accent caret pixels (R > 160 && R - B > 70) */
        ig_rect_t er = ig_node_rect(ctx, ed);
        uint32_t sy0 = (uint32_t)lroundf((er.y + 10.0f) * 1.25f);
        uint32_t sy1 = (uint32_t)lroundf((er.y + 22.0f) * 1.25f);
        uint32_t sx0 = (uint32_t)lroundf((er.x + 12.0f) * 1.25f);
        uint32_t sx1 = (uint32_t)lroundf((er.x + er.w - 12.0f) * 1.25f);
        if (sy1 > ph) sy1 = ph;
        if (sx1 > pw) sx1 = pw;

        /* Pick the middle scanline of the caret for exact horizontal width measurement */
        uint32_t mid_y = (sy0 + sy1) / 2u;
        uint32_t c_min_x = pw, c_max_x = 0u;
        double sum_w = 0.0, sum_x = 0.0;
        for (uint32_t x = sx0; x < sx1; x++) {
            const uint8_t *p = buf + ((size_t)mid_y * pw + x) * 4u;
            int mx = (int)p[0] > (int)p[1] ? ((int)p[0] > (int)p[2] ? (int)p[0] : (int)p[2])
                                           : ((int)p[1] > (int)p[2] ? (int)p[1] : (int)p[2]);
            int mn = (int)p[0] < (int)p[1] ? ((int)p[0] < (int)p[2] ? (int)p[0] : (int)p[2])
                                           : ((int)p[1] < (int)p[2] ? (int)p[1] : (int)p[2]);
            int chroma = mx - mn;
            if (mx > 150 && chroma > 55) {
                if (x < c_min_x) c_min_x = x;
                if (x > c_max_x) c_max_x = x;
                sum_w += (double)chroma;
                sum_x += (double)chroma * ((double)x + 0.5);
            }
        }
        if (c_max_x < c_min_x || sum_w <= 0.0) {
            all_found = false;
            widths[col]  = 0u;
            centers[col] = 0.0;
        } else {
            widths[col]  = c_max_x - c_min_x + 1u;
            centers[col] = sum_x / sum_w;
            if (widths[col] < min_w) min_w = widths[col];
            if (widths[col] > max_w) max_w = widths[col];
        }
    }

    double max_pos_err = 0.0;
    if (all_found) {
        double origin_sum = 0.0;
        for (uint32_t col = 0u; col < 10u; col++) {
            origin_sum += centers[col] - (double)col * (double)adv1_phys;
        }
        double origin = origin_sum / 10.0;
        for (uint32_t col = 0u; col < 10u; col++) {
            double expected = origin + (double)col * (double)adv1_phys;
            double err = fabs(centers[col] - expected);
            if (err > max_pos_err) max_pos_err = err;
        }
    }
    printf("[HiDPI 1.25x Caret] adv1_phys=%.3f widths=[%u,%u,%u,%u,%u,%u,%u,%u,%u,%u] max_pos_err=%.3f px\n",
           adv1_phys, widths[0], widths[1], widths[2], widths[3], widths[4],
           widths[5], widths[6], widths[7], widths[8], widths[9], max_pos_err);
    CHECK(all_found, "1.25x HiDPI caret rendered visibly across all 10 consecutive columns");
    CHECK(all_found && min_w == max_w && min_w == 2u,
          "1.25x HiDPI caret maintains 100% constant 2px physical width across all 10 columns (zero 2<->3px jump)");
    CHECK(all_found && max_pos_err <= 0.52,
          "1.25x HiDPI caret center tracks exact monospace column advance within <= 0.52 physical px");

    free(buf);
    ig_win_destroy(ctx, win);
}

static void test_hidpi_scale_render_and_glyphs(ig_wl_backend_t *be, ig_ctx_t *ctx, float scale) {
    /* Verify fractional 1.5x AND integer 2.0x HiDPI:
     *  1. Exact physical framebuffer dimensions (480*scale x 160*scale),
     *  2. Crisp OLED grayscale text with zero RGB fringing (<= 2 LSB) and visible stroke coverage,
     *  3. Constant caret physical pixel width across 10 consecutive columns & exact glyph boundary alignment,
     *  4. Bit-identical 0-LSB Dark -> Light -> Dark roundtrip with 0 layout passes. */
    const float log_w = 480.0f, log_h = 160.0f;
    uint32_t exp_pw = (uint32_t)lroundf(log_w * scale);
    uint32_t exp_ph = (uint32_t)lroundf(log_h * scale);

    char wtitle[64];
    snprintf(wtitle, sizeof(wtitle), "HiDPI %.2fx Pixel & Glyph Test", (double)scale);
    ig_win_t win = ig_win_create(ctx, wtitle, log_w, log_h, scale);
    CHECK(!ig_win_is_null(win), "HiDPI 1.5x/2.0x: window created");
    float saved_dpi = be->atlas.measure_dpi_scale;
    be->atlas.measure_dpi_scale = scale;

    ig_doc_t  doc      = ig_doc_create(ctx, "abcdefghij0123456789");
    ig_node_t ed       = IG_NODE_NULL;
    ig_node_t txt_node = IG_NODE_NULL;
    ig_node_t root     = ig_win_root(ctx, win);
    ig_rgba_t bg_dark  = hex_rgba(0x111113u);
    ig_rgba_t fg_white = hex_rgba(0xfafafau);

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .pad = ig_pad_rem(0.5f), .gap = ig_rem(0.35f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.45f, 0.20f) },
                .style  = { .bg_color = bg_dark, .radius_rem = 0.25f },
            }) {
                txt_node = IG_TEXT("HiDPI OLED Glyph Alignment 0123456789 iliili", &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_color = fg_white,
                });
            }
            ed = IG_CODE_EDITOR(&(ig_editor_t){
                .doc = doc, .lang = IG_LANG_NONE, .line_numbers = true,
                .h = ig_rem(5.0f),
            });
        }
    }
    ig_focus_set(ctx, ed);

    uint32_t pw = 0u, ph = 0u;
    CHECK(ig_wl_backend_win_phys_size(be, win, &pw, &ph) && pw == exp_pw && ph == exp_ph,
          "HiDPI 1.5x/2.0x: physical framebuffer matches exact scaled dimensions");

    size_t bsz = (size_t)pw * (size_t)ph * 4u;
    uint8_t *buf     = (uint8_t *)calloc(bsz, 1u);
    uint8_t *buf_lt  = (uint8_t *)calloc(bsz, 1u);
    uint8_t *buf_rt  = (uint8_t *)calloc(bsz, 1u);
    CHECK(buf && buf_lt && buf_rt, "HiDPI 1.5x/2.0x: alloc readback buffers");

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float adv1_phys = ig_text_atlas_measure_run(&be->atlas, IG_ATLAS_MONO_REGULAR,
                                                 tok->fs_code, scale, "a", 1u) * scale;

    uint32_t widths[10];
    double   centers[10];
    bool     all_found = true;
    uint32_t min_w = 999u, max_w = 0u;

    for (uint32_t col = 0u; col < 10u; col++) {
        ig_doc_set_cursor(ctx, doc, col, false);
        bool ok = ig_wl_backend_render_win(be, win, true, NULL, buf);
        if (!ok) { all_found = false; break; }

        ig_rect_t er = ig_node_rect(ctx, ed);
        uint32_t sy0 = (uint32_t)lroundf((er.y + 10.0f) * scale);
        uint32_t sy1 = (uint32_t)lroundf((er.y + 22.0f) * scale);
        uint32_t sx0 = (uint32_t)lroundf((er.x + 12.0f) * scale);
        uint32_t sx1 = (uint32_t)lroundf((er.x + er.w - 12.0f) * scale);
        if (sy1 > ph) sy1 = ph;
        if (sx1 > pw) sx1 = pw;

        uint32_t mid_y = (sy0 + sy1) / 2u;
        uint32_t c_min_x = pw, c_max_x = 0u;
        double sum_w = 0.0, sum_x = 0.0;
        for (uint32_t x = sx0; x < sx1; x++) {
            const uint8_t *p = buf + ((size_t)mid_y * pw + x) * 4u;
            int mx = (int)p[0] > (int)p[1] ? ((int)p[0] > (int)p[2] ? (int)p[0] : (int)p[2])
                                           : ((int)p[1] > (int)p[2] ? (int)p[1] : (int)p[2]);
            int mn = (int)p[0] < (int)p[1] ? ((int)p[0] < (int)p[2] ? (int)p[0] : (int)p[2])
                                           : ((int)p[1] < (int)p[2] ? (int)p[1] : (int)p[2]);
            int chroma = mx - mn;
            if (mx > 150 && chroma > 55) {
                if (x < c_min_x) c_min_x = x;
                if (x > c_max_x) c_max_x = x;
                sum_w += (double)chroma;
                sum_x += (double)chroma * ((double)x + 0.5);
            }
        }
        if (c_max_x < c_min_x || sum_w <= 0.0) {
            all_found = false;
            widths[col]  = 0u;
            centers[col] = 0.0;
        } else {
            widths[col]  = c_max_x - c_min_x + 1u;
            centers[col] = sum_x / sum_w;
            if (widths[col] < min_w) min_w = widths[col];
            if (widths[col] > max_w) max_w = widths[col];
        }
    }

    double max_pos_err = 0.0;
    if (all_found) {
        double origin_sum = 0.0;
        for (uint32_t col = 0u; col < 10u; col++) {
            origin_sum += centers[col] - (double)col * (double)adv1_phys;
        }
        double origin = origin_sum / 10.0;
        for (uint32_t col = 0u; col < 10u; col++) {
            double expected = origin + (double)col * (double)adv1_phys;
            double err = fabs(centers[col] - expected);
            if (err > max_pos_err) max_pos_err = err;
        }
    }

    /* Check rendered OLED grayscale text quality & zero RGB fringing at this HiDPI scale */
    uint32_t max_chroma_txt = 0u;
    double txt_weight = measure_strip_weight(buf, pw, ph, ig_node_rect(ctx, txt_node),
                                             scale, fg_white, bg_dark, &max_chroma_txt);
    CHECK(txt_weight > 0.05 && max_chroma_txt <= 2u,
          "HiDPI 1.5x/2.0x: crisp grayscale glyphs rendered with zero RGB subpixel fringing (<= 2 LSB)");

    CHECK(all_found, "HiDPI 1.5x/2.0x: caret rendered visibly across all 10 consecutive columns");
    CHECK(all_found && min_w == max_w && min_w >= 2u,
          "HiDPI 1.5x/2.0x: caret keeps constant physical pixel width across all 10 columns");
    CHECK(all_found && max_pos_err <= 0.55,
          "HiDPI 1.5x/2.0x: caret center tracks monospace glyph advance within <= 0.55 physical px");

    /* Verify exact 0-LSB Dark -> Light -> Dark roundtrip at this HiDPI scale */
    uint64_t lp0 = ig_layout_stats(ctx).layout_pass_count;
    ig_theme_toggle(ctx);
    CHECK(ig_wl_backend_render_win(be, win, false, NULL, buf_lt), "HiDPI 1.5x/2.0x: render Light");
    ig_theme_toggle(ctx);
    CHECK(ig_wl_backend_render_win(be, win, false, NULL, buf_rt), "HiDPI 1.5x/2.0x: render Dark roundtrip");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp0, "HiDPI 1.5x/2.0x: theme roundtrip 0 layout passes");

    uint64_t npx = (uint64_t)pw * (uint64_t)ph;
    uint64_t d_rt = 0u, d_dl = 0u;
    for (uint64_t p = 0u; p < npx; p++) {
        if (memcmp(buf + p * 4u, buf_rt + p * 4u, 4u) != 0) d_rt++;
        if (memcmp(buf + p * 4u, buf_lt + p * 4u, 4u) != 0) d_dl++;
    }
    printf("[HiDPI %.2fx] fb=%ux%u txt_w=%.4f max_chroma=%u caret_w=%u..%u max_pos_err=%.3fpx rt_drift=%llu/%llu\n",
           (double)scale, pw, ph, txt_weight, max_chroma_txt, min_w, max_w, max_pos_err,
           (unsigned long long)d_rt, (unsigned long long)npx);
    CHECK(d_dl > npx / 4u, "HiDPI 1.5x/2.0x: Dark and Light themes visually distinct");
    CHECK(d_rt == 0u, "HiDPI 1.5x/2.0x: Dark->Light->Dark roundtrip is exact 0 LSB bit-identical");

    free(buf);
    free(buf_lt);
    free(buf_rt);
    ig_win_destroy(ctx, win);
    be->atlas.measure_dpi_scale = saved_dpi;
}

static void test_custom_gpu_shader_canvas(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    ig_win_t  swin  = ig_win_create(ctx, "ShaderCanvasGPU", 520.0f, 320.0f, 1.0f);
    ig_node_t sroot = ig_win_root(ctx, swin);
    ig_shader_t sh  = site_music_viz_register(ctx);
    CHECK(!ig_shader_is_null(sh), "gpu_shader: register Swampbox SPIR-V shader");

    site_viz_sim_t sim;
    site_viz_init_frozen_pose(&sim, 0, 1.0f);
    float params[IG_SHADER_MAX_PARAMS];
    site_viz_pack_params(&sim, 0, true, 0.50f, 1.0f, false, ig_rgba(0, 0, 0, 0), 0.96f, 0.24f, params);

    ig_node_t cv = IG_NODE_NULL;
    IG_MOUNT(ctx, sroot) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .fill = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader              = sh,
                .w                   = ig_pct(100.0f),
                .h                   = ig_pct(100.0f),
                .radius              = 16.0f,
                .initial_params      = params,
                .initial_param_count = IG_SHADER_MAX_PARAMS,
                .a11y_label          = "GPU Shader Test Stage",
            });
        }
    }

    uint32_t pw = 0u, ph = 0u;
    CHECK(ig_wl_backend_win_phys_size(be, swin, &pw, &ph) && pw == 520u && ph == 320u,
          "gpu_shader: offscreen framebuffer is 520x320");
    size_t bsz = (size_t)pw * (size_t)ph * 4u;
    uint8_t *b_spec  = (uint8_t *)calloc(1u, bsz);
    uint8_t *b_wave  = (uint8_t *)calloc(1u, bsz);
    uint8_t *b_rad   = (uint8_t *)calloc(1u, bsz);
    uint8_t *b_tick  = (uint8_t *)calloc(1u, bsz);
    uint8_t *b_light = (uint8_t *)calloc(1u, bsz);
    uint8_t *b_rt    = (uint8_t *)calloc(1u, bsz);

    CHECK(ig_wl_backend_render_win(be, swin, true, NULL, b_spec), "gpu_shader: render Mode 0 (Spectrum)");
    uint32_t u_spec = 0u, u_wave = 0u, u_rad = 0u;
    ig_rect_t cvr = ig_node_rect(ctx, cv);
    CHECK(region_has_variance(b_spec, pw, ph, cvr, 1.0f, &u_spec) && u_spec > 500u,
          "gpu_shader: Spectrum renders rich non-blank GPU pixels");

    uint64_t lp0 = ig_layout_stats(ctx).layout_pass_count;
    site_viz_pack_params(&sim, 1, true, 0.50f, 1.0f, false, ig_rgba(0, 0, 0, 0), 0.96f, 0.24f, params);
    ig_shader_canvas_set_params(ctx, cv, params, IG_SHADER_MAX_PARAMS);
    CHECK(ig_wl_backend_render_win(be, swin, false, NULL, b_wave), "gpu_shader: render Mode 1 (Waveform)");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp0, "gpu_shader: Mode switch performs 0 layout passes");
    CHECK(region_has_variance(b_wave, pw, ph, cvr, 1.0f, &u_wave) && u_wave > 500u,
          "gpu_shader: Waveform renders rich non-blank GPU pixels");

    site_viz_pack_params(&sim, 2, true, 0.50f, 1.0f, false, ig_rgba(0, 0, 0, 0), 0.96f, 0.24f, params);
    ig_shader_canvas_set_params(ctx, cv, params, IG_SHADER_MAX_PARAMS);
    CHECK(ig_wl_backend_render_win(be, swin, false, NULL, b_rad), "gpu_shader: render Mode 2 (Radial)");
    CHECK(region_has_variance(b_rad, pw, ph, cvr, 1.0f, &u_rad) && u_rad > 500u,
          "gpu_shader: Radial renders rich non-blank GPU pixels");

    uint64_t d_sw = 0u, d_wr = 0u, d_sr = 0u;
    uint64_t npx = (uint64_t)pw * (uint64_t)ph;
    for (uint64_t p = 0u; p < npx; p++) {
        if (memcmp(b_spec + p * 4u, b_wave + p * 4u, 4u) != 0) d_sw++;
        if (memcmp(b_wave + p * 4u, b_rad  + p * 4u, 4u) != 0) d_wr++;
        if (memcmp(b_spec + p * 4u, b_rad  + p * 4u, 4u) != 0) d_sr++;
    }
    CHECK(d_sw > 5000u && d_wr > 5000u && d_sr > 5000u,
          "gpu_shader: Spectrum, Waveform, and Radial modes render distinct frames");

    site_viz_step(&sim, 0.033, 0, 1.0f, 1.0f);
    site_viz_step(&sim, 0.033, 0, 1.0f, 1.0f);
    site_viz_step(&sim, 0.033, 0, 1.0f, 1.0f);
    site_viz_pack_params(&sim, 2, true, 0.50f, 1.0f, false, ig_rgba(0, 0, 0, 0), 0.96f, 0.24f, params);
    ig_shader_canvas_set_params(ctx, cv, params, IG_SHADER_MAX_PARAMS);
    CHECK(ig_wl_backend_render_win(be, swin, false, NULL, b_tick), "gpu_shader: render animated frame");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp0,
          "gpu_shader: animated uniform update performs 0 layout passes");
    uint64_t d_anim = 0u;
    for (uint64_t p = 0u; p < npx; p++) {
        if (memcmp(b_rad + p * 4u, b_tick + p * 4u, 4u) != 0) d_anim++;
    }
    CHECK(d_anim > 1000u, "gpu_shader: physics step visibly animates rendered GPU pixels");

    ig_theme_toggle(ctx);
    CHECK(ig_wl_backend_render_win(be, swin, false, NULL, b_light), "gpu_shader: render Light mode");
    ig_theme_toggle(ctx);
    CHECK(ig_wl_backend_render_win(be, swin, false, NULL, b_rt), "gpu_shader: render Dark roundtrip");
    uint64_t d_rt = 0u;
    for (uint64_t p = 0u; p < npx; p++) {
        if (memcmp(b_tick + p * 4u, b_rt + p * 4u, 4u) != 0) d_rt++;
    }
    printf("[GPU Shader Canvas] spec=%u wave=%u rad=%u anim_diff=%llu rt_drift=%llu/%llu px | layout_delta=0\n",
           u_spec, u_wave, u_rad, (unsigned long long)d_anim, (unsigned long long)d_rt, (unsigned long long)npx);
    CHECK(d_rt == 0u, "gpu_shader: Dark->Light->Dark roundtrip is 0.0000% bit-identical");

    free(b_spec); free(b_wave); free(b_rad); free(b_tick); free(b_light); free(b_rt);
    ig_win_destroy(ctx, swin);
}

static void test_carved_crystal_glass(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    /* Quantitative Vulkan GPU test for Carved Thick-Crystal Glass (.glass_crystal, .glass_bevel_px)
     * over live Nocturne silk filaments AND over pitch-black backdrop (proving zero gray specular floor,
     * zero corner pinching/bleed, bounded luminance, and 0.0000% Dark<->Light roundtrip!). */
    ig_win_t cwin = ig_win_create(ctx, "Carved Crystal Glass Test", 480.0f, 320.0f, 1.0f);
    CHECK(!ig_win_is_null(cwin), "crystal_glass: create 480x320 headless window");

    ig_shader_t noc_sh = site_nocturne_register(ctx);
    CHECK(ig_shader_is_alive(ctx, noc_sh), "crystal_glass: register nocturne_hero SPIR-V shader");

    ig_node_t noc_cv = IG_NODE_NULL;
    ig_node_t crystal_card = IG_NODE_NULL;
    ig_node_t root = ig_win_root(ctx, cwin);
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_rem(2.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            noc_cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader     = noc_sh,
                .position   = IG_POS_ABSOLUTE,
                .inset_left = ig_px(0.0f),
                .inset_top  = ig_px(0.0f),
                .w          = ig_pct(100.0f),
                .h          = ig_pct(100.0f),
                .z_index    = 0,
                .decorative = true,
            });
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_px(340.0f), .h = ig_px(200.0f),
                            .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f) },
                .style  = { .bg_color = ig_rgba(0.075f, 0.082f, 0.114f, 0.58f),
                            .radius_rem = 0.85f, .elev = IG_ELEV_3,
                            .backdrop_blur = 24.0f, .glass_crystal = true,
                            .glass_bevel_px = 10.0f, .z_index = 1 },
            }) {
                crystal_card = ig_builder_parent(ctx);
                IG_TEXT("Carved Thick-Crystal Glass", &(ig_text_t){
                    .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY,
                });
            }
        }
    }

    float np[8];
    site_nocturne_pack_params(ctx, SITE_NOCTURNE_INIT_SEC, 1.0f, false, np);
    ig_shader_canvas_set_params(ctx, noc_cv, np, 8u);

    uint32_t pw = 0u, ph = 0u;
    CHECK(ig_wl_backend_win_phys_size(be, cwin, &pw, &ph) && pw == 480u && ph == 320u,
          "crystal_glass: framebuffer is 480x320");
    size_t nbytes = (size_t)pw * (size_t)ph * 4u;
    uint8_t *b_dark  = (uint8_t *)calloc(nbytes, 1u);
    uint8_t *b_light = (uint8_t *)calloc(nbytes, 1u);
    uint8_t *b_rt    = (uint8_t *)calloc(nbytes, 1u);
    CHECK(b_dark && b_light && b_rt, "crystal_glass: alloc readback buffers");

    CHECK(ig_wl_backend_render_win(be, cwin, true, "/tmp/ig_m2_shots/test_crystal_dark.png", b_dark),
          "crystal_glass: render Dark crystal over Nocturne");

    ig_rect_t cr = ig_node_rect(ctx, crystal_card);
    uint32_t u_crys = 0u;
    CHECK(region_has_variance(b_dark, pw, ph, cr, 1.0f, &u_crys) && u_crys > 200u,
          "crystal_glass: refracted crystal card has rich pixel variance");

    /* Verify bevel rim is visibly distinct from interior core AND luminance is bounded (no blowout) */
    uint32_t cx = (uint32_t)(cr.x + cr.w * 0.5f);
    uint32_t cy_top = (uint32_t)(cr.y + 1.0f);
    uint32_t cy_mid = (uint32_t)(cr.y + cr.h * 0.5f);
    const uint8_t *p_lip = b_dark + ((size_t)cy_top * pw + cx) * 4u;
    const uint8_t *p_mid = b_dark + ((size_t)cy_mid * pw + cx) * 4u;
    int lip_luma = (p_lip[0] * 21 + p_lip[1] * 72 + p_lip[2] * 7) / 100;
    int mid_luma = (p_mid[0] * 21 + p_mid[1] * 72 + p_mid[2] * 7) / 100;
    CHECK(lip_luma >= mid_luma && lip_luma < 245 && mid_luma < 110,
          "crystal_glass: top optical lip catches refracted light while smoked core stays dark & legible");

    /* Dark -> Light -> Dark roundtrip (0 layout passes, 0.0000% pixel drift) */
    uint64_t lp0 = ig_layout_stats(ctx).layout_pass_count;
    ig_theme_toggle(ctx);
    site_nocturne_pack_params(ctx, SITE_NOCTURNE_INIT_SEC, 1.0f, false, np);
    ig_shader_canvas_set_params(ctx, noc_cv, np, 8u);
    ig_node_set_bg_color(ctx, crystal_card, ig_rgba_a(ig_ctx_tokens(ctx)->surface_card, 0.74f));
    CHECK(ig_wl_backend_render_win(be, cwin, false, "/tmp/ig_m2_shots/test_crystal_light.png", b_light),
          "crystal_glass: render Light Frosted Alabaster crystal");

    ig_theme_toggle(ctx);
    site_nocturne_pack_params(ctx, SITE_NOCTURNE_INIT_SEC, 1.0f, false, np);
    ig_shader_canvas_set_params(ctx, noc_cv, np, 8u);
    ig_node_set_bg_color(ctx, crystal_card, ig_rgba(0.075f, 0.082f, 0.114f, 0.58f));
    CHECK(ig_wl_backend_render_win(be, cwin, false, NULL, b_rt),
          "crystal_glass: render Dark roundtrip");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp0,
          "crystal_glass: theme toggle performs 0 layout passes");

    uint64_t npx = (uint64_t)pw * (uint64_t)ph;
    uint64_t d_rt = 0u, d_dl = 0u;
    for (uint64_t p = 0u; p < npx; p++) {
        if (memcmp(b_dark + p * 4u, b_rt + p * 4u, 4u) != 0) d_rt++;
        if (memcmp(b_dark + p * 4u, b_light + p * 4u, 4u) != 0) d_dl++;
    }
    CHECK(d_dl > 50000u, "crystal_glass: Dark and Light crystal modes visually distinct");
    CHECK(d_rt == 0u, "crystal_glass: Dark->Light->Dark roundtrip is 0.0000% bit-identical");

    /* Pitch-black backdrop zero-gray-specular-floor verification */
    ig_node_set_display(ctx, noc_cv, IG_DISPLAY_NONE);
    ig_node_set_bg_color(ctx, ig_node_first_child(ctx, root), ig_rgba(0.0f, 0.0f, 0.0f, 1.0f));
    ig_node_set_bg_color(ctx, crystal_card, ig_rgba(0.02f, 0.02f, 0.03f, 0.58f));
    CHECK(ig_wl_backend_render_win(be, cwin, false, NULL, b_rt),
          "crystal_glass: render pitch-black backdrop test");
    const uint8_t *p_blk_lip = b_rt + ((size_t)cy_top * pw + cx) * 4u;
    int blk_lip_luma = (p_blk_lip[0] * 21 + p_blk_lip[1] * 72 + p_blk_lip[2] * 7) / 100;
    printf("[Carved Crystal Glass] var=%u lip_luma=%d mid_luma=%d pitch_black_lip=%d rt_drift=%llu/%llu px\n",
           u_crys, lip_luma, mid_luma, blk_lip_luma, (unsigned long long)d_rt, (unsigned long long)npx);
    CHECK(blk_lip_luma <= 42, "crystal_glass: pitch-black backdrop has ZERO fake bright gray specular floor");

    free(b_dark); free(b_light); free(b_rt);
    ig_win_destroy(ctx, cwin);
}

static void test_vk_shader_cache_eviction_and_bad_spirv(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    ig_win_t swin = ig_win_create(ctx, "ShaderChurnTest", 240.0f, 160.0f, 1.0f);
    CHECK(!ig_win_is_null(swin), "shader_churn: create headless window");

    ig_node_t cv = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, swin)) {
        cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
            .w = ig_pct(100.0f), .h = ig_pct(100.0f), .decorative = true,
        });
    }

    /* Reuse real valid SPIR-V bytecode from the registered Nocturne shader */
    ig_shader_t ref_sh = site_nocturne_register(ctx);
    const ig_shader_desc_t *ref_desc = ig_shader_get_desc(ctx, ref_sh);
    CHECK(ref_desc != NULL && ref_desc->spirv_words != NULL && ref_desc->spirv_word_count > 5u,
          "shader_churn: valid reference SPIR-V available");

    /* 1. Churn > 64 (80) distinct register -> render -> unregister cycles: cache must evict dead entries */
    uint32_t ok_renders = 0u;
    uint32_t max_cache_seen = 0u;
    for (uint32_t i = 0u; i < 80u; i++) {
        char sname[64];
        snprintf(sname, sizeof(sname), "churn.shader.%u", i);
        ig_shader_t sh = ig_shader_register(ctx, &(ig_shader_desc_t){
            .name             = sname,
            .spirv_words      = ref_desc->spirv_words,
            .spirv_word_count = ref_desc->spirv_word_count,
        });
        ig_shader_canvas_set_shader(ctx, cv, sh);
        if (ig_wl_backend_render_win(be, swin, true, NULL, NULL)) ok_renders++;
        if (be->vk.shader_cache_count > max_cache_seen) max_cache_seen = be->vk.shader_cache_count;
        ig_shader_unregister(ctx, sh);
    }
    CHECK(ok_renders == 80u, "shader_churn: all 80 (>64) register/render/unregister cycles succeeded");
    CHECK(max_cache_seen <= IG_VK_MAX_SHADERS && be->vk.shader_cache_count <= 4u,
          "shader_churn: dead shaders evicted cleanly without exhausting IG_VK_MAX_SHADERS");

    /* 2. Malformed SPIR-V failure path: must fail cleanly without leaking cache slots or crashing */
    uint32_t cache_before_bad = be->vk.shader_cache_count;
    static const uint32_t k_bad_spv[6] = { 0xDEADBEEFu, 0x12345678u, 0xCAFEBABEu, 1u, 2u, 3u };
    for (uint32_t i = 0u; i < 16u; i++) {
        char bname[64];
        snprintf(bname, sizeof(bname), "bad.spirv.%u", i);
        ig_shader_t bad_sh = ig_shader_register(ctx, &(ig_shader_desc_t){
            .name             = bname,
            .spirv_words      = k_bad_spv,
            .spirv_word_count = 6u,
        });
        ig_shader_canvas_set_shader(ctx, cv, bad_sh);
        CHECK(ig_wl_backend_render_win(be, swin, true, NULL, NULL),
              "shader_churn: malformed SPIR-V render recovers cleanly without crashing");
        ig_shader_unregister(ctx, bad_sh);
    }
    CHECK(be->vk.shader_cache_count <= cache_before_bad,
          "shader_churn: malformed SPIR-V does not leak Vulkan shader cache slots");

    /* 3. Subsequent valid shader still compiles & renders crisp non-blank pixels cleanly */
    ig_shader_t good_sh = ig_shader_register(ctx, &(ig_shader_desc_t){
        .name             = "churn.recovery.good",
        .spirv_words      = ref_desc->spirv_words,
        .spirv_word_count = ref_desc->spirv_word_count,
    });
    float np[8];
    site_nocturne_pack_params(ctx, SITE_NOCTURNE_INIT_SEC, 1.0f, false, np);
    ig_shader_canvas_set_shader(ctx, cv, good_sh);
    ig_shader_canvas_set_params(ctx, cv, np, 8u);
    uint8_t *px = (uint8_t *)calloc(240u * 160u * 4u, 1u);
    CHECK(px && ig_wl_backend_render_win(be, swin, true, NULL, px),
          "shader_churn: valid shader renders cleanly after 80 churn cycles + 16 bad SPIR-V failures");
    uint32_t uniq = 0u;
    CHECK(region_has_variance(px, 240u, 160u, ig_node_rect(ctx, cv), 1.0f, &uniq) && uniq > 100u,
          "shader_churn: recovered valid shader draws rich non-blank GPU output");
    free(px);
    ig_shader_unregister(ctx, good_sh);
    ig_win_destroy(ctx, swin);
}

static uint32_t m2_prose_resolve_link(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if ((len == 16u && memcmp(sym, "ig_scope_alloc()", 16u) == 0) ||
        (len == 10u && memcmp(sym, "on_mount()", 10u) == 0) ||
        (len == 14u && memcmp(sym, "ig_theme_set()", 14u) == 0) ||
        (len == 11u && memcmp(sym, "IG_TEXTAREA", 11u) == 0)) {
        return 1u;
    }
    return 0u;
}

static void test_inline_code_pill_rendering_and_roundtrip(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    ig_win_t win = ig_win_create(ctx, "Prose Pills", 780.0f, 380.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_t prose_node = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.75f), .gap = ig_rem(1.0f), .fill = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_CARD(&(ig_card_t){
                .title = "Inline Code Chips & Clickable API Links",
                .subtitle = "Rounded pill quads rendered behind monospace spans across Dark & Light themes.",
                .elev = IG_ELEV_1,
                .gap = ig_rem(0.85f),
            }) {
                prose_node = IG_PROSE(&(ig_prose_t){
                    .text = "Allocate view state with `ig_scope_alloc()` inside `on_mount()` so every `rem`-scaled widget and `ig_ctx_t` handle cleans up automatically when its scope disposes.",
                    .resolve_link = m2_prose_resolve_link,
                });
                IG_PROSE(&(ig_prose_t){
                    .text = "Pair `IG_TEXTAREA` with `igni ctl comments --open` or toggle presets via `ig_theme_set()` with `0.0000%` roundtrip pixel drift and `0` layout passes.",
                    .resolve_link = m2_prose_resolve_link,
                });
            }
        }
    }

    (void)mkdir("/tmp/prose_textarea_verify", 0755);
    uint32_t pw = 0u, ph = 0u;
    CHECK(ig_wl_backend_win_phys_size(be, win, &pw, &ph) && pw == 780u && ph == 380u,
          "prose_pills: Dark framebuffer is 780x380");
    size_t fb_bytes = (size_t)pw * (size_t)ph * 4u;
    uint8_t *buf_d1 = (uint8_t *)calloc(1u, fb_bytes);
    uint8_t *buf_lt = (uint8_t *)calloc(1u, fb_bytes);
    uint8_t *buf_d2 = (uint8_t *)calloc(1u, fb_bytes);

    ig_theme_set_dark(ctx, true);
    CHECK(buf_d1 != NULL &&
          ig_wl_backend_render_win(be, win, true, "/tmp/prose_textarea_verify/prose_pills_dark.png", buf_d1),
          "prose_pills: render Dark PNG");

    ig_rect_t pr = ig_node_rect(ctx, prose_node);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    uint8_t card_r = (uint8_t)lroundf(ig_clampf(tok->surface_card.r, 0.0f, 1.0f) * 255.0f);
    uint8_t card_g = (uint8_t)lroundf(ig_clampf(tok->surface_card.g, 0.0f, 1.0f) * 255.0f);
    uint8_t card_b = (uint8_t)lroundf(ig_clampf(tok->surface_card.b, 0.0f, 1.0f) * 255.0f);
    uint32_t pill_px = 0u;
    uint32_t x0 = pr.x > 0.0f ? (uint32_t)pr.x : 0u;
    uint32_t y0 = pr.y > 0.0f ? (uint32_t)pr.y : 0u;
    uint32_t x1 = (uint32_t)(pr.x + pr.w); if (x1 > pw) x1 = pw;
    uint32_t y1 = (uint32_t)(pr.y + pr.h); if (y1 > ph) y1 = ph;
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            const uint8_t *px = buf_d1 + ((size_t)y * (size_t)pw + (size_t)x) * 4u;
            int dr = abs((int)px[0] - (int)card_r);
            int dg = abs((int)px[1] - (int)card_g);
            int db = abs((int)px[2] - (int)card_b);
            if ((dr + dg + db) >= 12 && (int)px[0] < 160 && (int)px[1] < 175) {
                pill_px++;
            }
        }
    }
    CHECK(pill_px > 400u, "prose_pills: rounded inline code pill quads render visibly behind monospace spans");

    uint32_t lp0 = ig_layout_pass_count(ctx);
    ig_theme_set_dark(ctx, false);
    CHECK(buf_lt != NULL &&
          ig_wl_backend_render_win(be, win, false, "/tmp/prose_textarea_verify/prose_pills_light.png", buf_lt),
          "prose_pills: render Light PNG");
    uint32_t lp1 = ig_layout_pass_count(ctx);
    ig_theme_set_dark(ctx, true);
    CHECK(buf_d2 != NULL &&
          ig_wl_backend_render_win(be, win, false, NULL, buf_d2),
          "prose_pills: render Dark roundtrip");
    uint32_t lp2 = ig_layout_pass_count(ctx);

    uint64_t diff_rt = 0u;
    uint64_t total_px = (uint64_t)pw * (uint64_t)ph;
    for (uint64_t p = 0u; p < total_px; p++) {
        if (memcmp(buf_d1 + p * 4u, buf_d2 + p * 4u, 4u) != 0) diff_rt++;
    }
    CHECK(lp1 == lp0 && lp2 == lp1, "prose_pills: Dark<->Light toggle uses 0 layout passes");
    CHECK(diff_rt == 0u, "prose_pills: Dark->Light->Dark roundtrip drift is 0.0000% (0 LSB)");

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "prose_pills: 0 WCAG/layout audit issues");
    ig_audit_report_free(&rep);

    free(buf_d1);
    free(buf_lt);
    free(buf_d2);
    ig_win_destroy(ctx, win);
}

typedef struct {
    uint32_t last_id;
    uint32_t hits[8];
} pin5_click_ud_t;

static uint32_t pin5_resolve_link(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 10u && memcmp(sym, "on_mount()", 10u) == 0)        return 1u;
    if (len == 16u && memcmp(sym, "ig_scope_alloc()", 16u) == 0) return 2u;
    if (len == 13u && memcmp(sym, "ig_tsig_i32()", 13u) == 0)    return 3u;
    if (len == 13u && memcmp(sym, "ig_tsig_f32()", 13u) == 0)    return 4u;
    if (len == 8u  && memcmp(sym, "IG_MOUNT", 8u) == 0)          return 5u;
    if (len == 8u  && memcmp(sym, "ig_set()", 8u) == 0)          return 6u;
    return 0u;
}

static void pin5_on_click(ig_ctx_t *ctx, ig_node_t node, uint32_t link_id, void *ud) {
    (void)ctx; (void)node;
    pin5_click_ud_t *st = (pin5_click_ud_t *)ud;
    st->last_id = link_id;
    if (link_id < 8u) st->hits[link_id]++;
}

static void test_pin5_multiline_wrapped_prose_link_clicks(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    /* Exact 3-line Docs paragraph from live Workbench Pin #5 with real HarfBuzz Sans + Mono fonts! */
    ig_win_t win = ig_win_create(ctx, "Pin5 Wrapped Links", 640.0f, 280.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    pin5_click_ud_t ud;
    memset(&ud, 0, sizeof(ud));
    ig_node_t pn = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.25f), .w = ig_pct(100.0f), .fill = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            pn = IG_PROSE(&(ig_prose_t){
                .text = "Inside `on_mount()`, allocate your app state with `ig_scope_alloc()`, create typed signals like `ig_tsig_i32()` and `ig_tsig_f32()`, and build your widgets inside `IG_MOUNT`. Those nodes stay alive in memory; later clicks only write to signals via `ig_set()`.",
                .resolve_link  = pin5_resolve_link,
                .on_link_click = pin5_on_click,
                .ud            = &ud,
            });
        }
    }

    CHECK(ig_wl_backend_render_win(be, win, true, NULL, NULL), "pin5: headless Vulkan render succeeds");
    ig_rect_t pr = ig_node_rect(ctx, pn);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = tok->fs_body;
    float line_h = ceilf(fpx * 1.38f);
    CHECK(pr.h >= line_h * 3.0f - 1.0f,
          "pin5: wrapped prose with 6 monospace chips reserves >= 3 lines in layout");

    /* Compute each rendered span's exact (x_mid, y_mid) via real HarfBuzz atlas measurement and click it! */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    (void)ig_render_plan_compile(ctx, win, &plan, true);
    const ig_render_cmd_t *tc = NULL;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_TEXT && ig_node_eq(plan.cmds[i].node, pn)) {
            tc = &plan.cmds[i];
            break;
        }
    }
    CHECK(tc != NULL && tc->span_count == 6u, "pin5: render plan contains all 6 API link spans");
    if (tc && tc->span_count == 6u) {
        const char *txt = plan.text_arena + tc->text_offset;
        uint32_t len = tc->text_len;
        const ig_text_span_t *spans = plan.spans + tc->span_offset;
        uint16_t base_slot = ig_text_atlas_slot(false, 0u);
        float space_w = ig_text_atlas_measure_run(&be->atlas, base_slot, fpx, 1.0f, " ", 1u);

        uint32_t pos = 0u, line_idx = 0u;
        uint64_t ts = 100u;
        while (pos < len) {
            while (pos < len && txt[pos] == ' ') pos++;
            uint32_t ls = pos, le = pos;
            float lw = 0.0f;
            uint32_t psp = 0u;
            while (pos < len && txt[pos] != '\n') {
                if (txt[pos] == ' ') {
                    uint32_t s0 = pos;
                    while (pos < len && txt[pos] == ' ') pos++;
                    psp += (pos - s0);
                    continue;
                }
                uint32_t ws = pos;
                while (pos < len && txt[pos] != ' ' && txt[pos] != '\n') pos++;
                /* Measure word across spans */
                float ww = 0.0f;
                uint32_t wp = ws;
                while (wp < pos) {
                    uint32_t re = pos;
                    const ig_text_span_t *sp = NULL;
                    for (uint32_t si = 0u; si < tc->span_count; si++) {
                        uint32_t a = spans[si].start, b = a + spans[si].len;
                        if (wp >= a && wp < b) { sp = &spans[si]; re = b < pos ? b : pos; break; }
                        if (a > wp && a < re) re = a;
                    }
                    uint16_t sl = ig_text_atlas_slot(sp && sp->monospace, (sp && sp->bold) ? 3u : 0u);
                    ww += ig_text_atlas_measure_run(&be->atlas, sl, fpx, 1.0f, txt + wp, re - wp);
                    wp = re;
                }
                float need = lw + (float)psp * space_w + ww;
                if (lw > 0.0f && pr.w > fpx * 1.5f && need > pr.w + 0.5f) { pos = ws; break; }
                lw = need;
                le = pos;
                psp = 0u;
            }
            /* Walk line runs and click the center of every link span on this line */
            float px = pr.x;
            float py = pr.y + ((float)line_idx + 0.5f) * line_h;
            uint32_t p = ls;
            while (p < le) {
                uint32_t re = le;
                const ig_text_span_t *sp = NULL;
                for (uint32_t si = 0u; si < tc->span_count; si++) {
                    uint32_t a = spans[si].start, b = a + spans[si].len;
                    if (p >= a && p < b) { sp = &spans[si]; re = b < le ? b : le; break; }
                    if (a > p && a < re) re = a;
                }
                uint16_t sl = ig_text_atlas_slot(sp && sp->monospace, (sp && sp->bold) ? 3u : 0u);
                float adv = ig_text_atlas_measure_run(&be->atlas, sl, fpx, 1.0f, txt + p, re - p);
                if (sp && sp->link_id != 0u) {
                    float cx = px + adv * 0.5f;
                    ig_input_pointer_move(ctx, win, cx, py, ts);
                    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_POINTER,
                          "pin5: hovering wrapped inline link switches cursor to pointer");
                    ig_input_pointer_down(ctx, win, cx, py, 0u, ts + 5u);
                    ig_input_pointer_up(ctx, win, cx, py, 0u, ts + 10u);
                    ts += 30u;
                }
                px += adv;
                p = re;
            }
            line_idx++;
            if (pos < len && txt[pos] == '\n') pos++;
        }
        CHECK(line_idx >= 3u, "pin5: paragraph wrapped across >= 3 lines");
        for (uint32_t lid = 1u; lid <= 6u; lid++) {
            CHECK(ud.hits[lid] == 1u,
                  "pin5: clicking rendered center of every wrapped API link (lines 1..3, incl. ig_set()) fires on_link_click");
        }
    }

    ig_render_plan_free(&plan);
    ig_win_destroy(ctx, win);
}

static void test_gsettings_single_pass_parser(void) {
    /* 1. Typical `gsettings list-recursively org.gnome.desktop.interface` output with distractors */
    const char *sample =
        "\n"
        "org.gnome.desktop.wm.preferences font-name 'Wrong Schema 22'\n"
        "org.gnome.desktop.interface color-scheme 'prefer-dark'\n"
        "org.gnome.desktop.interface document-font-name 'Distractor Serif 18'\n"
        "org.gnome.desktop.interface font-name 'Adwaita Sans 11'\r\n"
        "org.gnome.desktop.interface\tmonospace-font-name\t'JetBrainsMono Nerd Font 10.5'  \n"
        "org.gnome.desktop.interface text-scaling-factor 1.25\n";

    char sans[128] = "sans-serif";
    char mono[128] = "monospace";
    float pt = 10.5f;
    float scale = 1.0f;
    uint32_t mask = ig_text_atlas_parse_gsettings_interface(
        sample, sans, sizeof(sans), &pt, mono, sizeof(mono), &scale);
    CHECK(mask == (IG_GSETTINGS_GOT_SANS | IG_GSETTINGS_GOT_MONO | IG_GSETTINGS_GOT_TEXT_SCALE),
          "gsettings single-pass parser extracts all 3 fields");
    CHECK(strcmp(sans, "Adwaita Sans") == 0, "gsettings font-name family extracted cleanly");
    CHECK(fabsf(pt - 11.0f) < 0.01f, "gsettings font-name pt size extracted cleanly");
    CHECK(strcmp(mono, "JetBrainsMono Nerd Font") == 0,
          "gsettings monospace-font-name preserves multi-word family and ignores its pt size");
    CHECK(fabsf(scale - 1.25f) < 0.001f, "gsettings text-scaling-factor extracted cleanly");

    /* 2. Style suffix trimming + fractional point size */
    const char *styled =
        "org.gnome.desktop.interface font-name 'Inter SemiBold 10.5'\n"
        "org.gnome.desktop.interface text-scaling-factor 1.0\n";
    snprintf(sans, sizeof(sans), "%s", "sans-serif");
    snprintf(mono, sizeof(mono), "%s", "monospace");
    pt = 9.0f;
    scale = 1.5f;
    mask = ig_text_atlas_parse_gsettings_interface(
        styled, sans, sizeof(sans), &pt, mono, sizeof(mono), &scale);
    CHECK(mask == (IG_GSETTINGS_GOT_SANS | IG_GSETTINGS_GOT_TEXT_SCALE),
          "gsettings parser reports exact bitmask when monospace-font-name is absent");
    CHECK(strcmp(sans, "Inter") == 0 && fabsf(pt - 10.5f) < 0.01f,
          "gsettings font-name strips trailing style word and parses fractional pt");
    CHECK(strcmp(mono, "monospace") == 0, "absent monospace-font-name preserves default");
    CHECK(fabsf(scale - 1.0f) < 0.001f, "gsettings text-scaling-factor 1.0 parsed");

    /* 3. Malformed, missing, empty, and out-of-range lines preserve defaults */
    const char *malformed =
        "not-enough-tokens\n"
        "org.gnome.desktop.interface font-name\n"
        "org.gnome.desktop.interface font-name ''\n"
        "org.gnome.desktop.interface font-name '   '\n"
        "org.gnome.desktop.interface monospace-font-name \"\"\n"
        "org.gnome.desktop.interface font-name-extra 'Should Ignore 16'\n"
        "org.gnome.desktop.interface text-scaling-factor bogus\n"
        "org.gnome.desktop.interface text-scaling-factor 1.25abc\n"
        "org.gnome.desktop.interface text-scaling-factor 0.25\n"
        "org.gnome.desktop.interface text-scaling-factor 9.0\n";
    snprintf(sans, sizeof(sans), "%s", "sans-serif");
    snprintf(mono, sizeof(mono), "%s", "monospace");
    pt = 10.5f;
    scale = 1.0f;
    mask = ig_text_atlas_parse_gsettings_interface(
        malformed, sans, sizeof(sans), &pt, mono, sizeof(mono), &scale);
    CHECK(mask == 0u, "malformed/out-of-range gsettings lines return 0 mask");
    CHECK(strcmp(sans, "sans-serif") == 0 && strcmp(mono, "monospace") == 0 &&
          fabsf(pt - 10.5f) < 0.001f && fabsf(scale - 1.0f) < 0.001f,
          "malformed gsettings lines leave all defaults untouched");
    CHECK(ig_text_atlas_parse_gsettings_interface(NULL, sans, sizeof(sans), &pt,
                                                  mono, sizeof(mono), &scale) == 0u,
          "NULL gsettings buffer handled safely");
}

static void test_mid_frame_atlas_wipe_guard(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    /* 1. Unit check: shelf reset increments reset_gen and marks full atlas dirty */
    ig_text_atlas_t *atlas = &be->atlas;
    FT_Face face = atlas->faces[IG_ATLAS_SANS_REGULAR];
    FT_UInt gidx_m = FT_Get_Char_Index(face, 'M');
    CHECK(gidx_m != 0u, "atlas wipe unit: glyph index for 'M' found");

    uint32_t gen0 = atlas->reset_gen;
    atlas->pen_x = IG_ATLAS_W - 8;
    atlas->pen_y = IG_ATLAS_H - 12;
    atlas->row_h = 16;
    const ig_atlas_glyph_t *g_after = ig_text_atlas_get(atlas, IG_ATLAS_SANS_REGULAR, 96u, gidx_m, 0u);
    CHECK(g_after != NULL && g_after->w > 0u && g_after->h > 0u &&
          g_after->u1 > g_after->u0 && g_after->v1 > g_after->v0,
          "atlas wipe unit: shelf overflow returns freshly rasterized glyph with valid UVs");
    CHECK(atlas->reset_gen == gen0 + 1u,
          "atlas wipe unit: shelf reset increments ig_text_atlas_t.reset_gen");
    CHECK(atlas->dirty && atlas->dirty_y0 == 0 && atlas->dirty_y1 == IG_ATLAS_H,
          "atlas wipe unit: shelf reset marks full atlas [0, IG_ATLAS_H) dirty for upload");

    /* 2. Headless Vulkan end-to-end mid-frame wipe guard during ig_vk_render_plan() */
    uint32_t pw = 480u, ph = 240u;
    ig_win_t win = ig_win_create(ctx, "Atlas Wipe Guard", (float)pw, (float)ph, 1.0f);
    CHECK(!ig_win_is_null(win), "atlas wipe e2e: headless window created");

    ig_node_t root       = ig_win_root(ctx, win);
    ig_node_t early_node = IG_NODE_NULL;
    ig_node_t late_node  = IG_NODE_NULL;
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .pad = { ig_px(16.0f), ig_px(16.0f), ig_px(16.0f), ig_px(16.0f) },
                        .gap = ig_px(20.0f) },
            .style  = { .bg_color = hex_rgba(0x0b0e14u) },
        }) {
            early_node = IG_TEXT("EARLY FRAME TEXT SURVIVES", &(ig_text_t){
                .role     = IG_TYPE_SMALL,
                .fg_color = hex_rgba(0xf8fafcu),
            });
            late_node  = IG_TEXT("WIPE", &(ig_text_t){
                .role     = IG_TYPE_DISPLAY,
                .fg_color = hex_rgba(0xf8fafcu),
            });
        }
    }

    size_t img_bytes = (size_t)pw * (size_t)ph * 4u;
    uint8_t *buf_wipe   = (uint8_t *)calloc(img_bytes, 1u);
    uint8_t *buf_steady = (uint8_t *)calloc(img_bytes, 1u);
    CHECK(buf_wipe != NULL && buf_steady != NULL, "atlas wipe e2e: readback buffers allocated");

    /* Position shelf near bottom so SMALL early_node fits BEFORE reset, while DISPLAY late_node
     * overflows `pen_y + gh + 2 >= IG_ATLAS_H` and triggers atlas_reset_shelf() MID-FRAME. */
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    int shelf_margin = (int)ceilf(tok->fs_small * 1.5f) + 4;
    uint32_t gen_before = atlas->reset_gen;
    atlas->pen_x = 2;
    atlas->pen_y = IG_ATLAS_H - shelf_margin;
    atlas->row_h = 2;

    CHECK(ig_wl_backend_render_win(be, win, true, "/tmp/ig_m2_shots/m2_atlas_wipe.png", buf_wipe),
          "atlas wipe e2e: render frame with mid-frame glyph atlas reset");
    CHECK(atlas->reset_gen == gen_before + 1u,
          "atlas wipe e2e: mid-frame atlas reset triggered exactly once during render plan");

    ig_rect_t early_rect = ig_node_rect(ctx, early_node);
    ig_rect_t late_rect  = ig_node_rect(ctx, late_node);
    uint32_t u_early = 0u, u_late = 0u;
    CHECK(region_has_variance(buf_wipe, pw, ph, early_rect, 1.0f, &u_early),
          "atlas wipe e2e: early-frame text quads survive mid-frame wipe and render visibly");
    CHECK(region_has_variance(buf_wipe, pw, ph, late_rect, 1.0f, &u_late),
          "atlas wipe e2e: late-frame trigger text renders visibly");

    /* Render steady-state second frame (zero resets) and verify bit-identical output */
    uint32_t gen_mid = atlas->reset_gen;
    CHECK(ig_wl_backend_render_win(be, win, true, NULL, buf_steady),
          "atlas wipe e2e: render steady-state comparison frame");
    CHECK(atlas->reset_gen == gen_mid,
          "atlas wipe e2e: steady-state second frame triggers zero atlas resets");

    uint64_t diff_px = 0u;
    uint64_t total_px = (uint64_t)pw * (uint64_t)ph;
    for (uint64_t i = 0u; i < total_px; i++) {
        if (memcmp(buf_wipe + i * 4u, buf_steady + i * 4u, 4u) != 0) diff_px++;
    }
    printf("[M2 Atlas Wipe Guard] early_diff=%u late_diff=%u steady_mismatch=%llu/%llu px\n",
           u_early, u_late, (unsigned long long)diff_px, (unsigned long long)total_px);
    CHECK(diff_px == 0u,
          "atlas wipe e2e: re-flattened mid-frame-wipe render is bit-identical to steady-state frame");

    free(buf_wipe);
    free(buf_steady);
    ig_win_destroy(ctx, win);
}

int main(void) {
    (void)mkdir("/tmp/ig_m2_shots", 0755);

    test_vector_engine();
    test_gsettings_single_pass_parser();

    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ig_ctx_create");

    ig_wl_backend_t be;
    bool ok_init = ig_wl_backend_init(&be, ctx, true, "test-m2-render");
    CHECK(ok_init, "headless Vulkan backend init");
    if (!ok_init) {
        ig_ctx_destroy(ctx);
        return 1;
    }

    /* 1. Verify System Font Discovery (ISS-001) */
    printf("[M2 Fonts] GPU='%s' | Sans='%s' (%s) | Mono='%s' | DesktopBase=%.1fpx\n",
           be.vk.gpu_name, be.atlas.sans_family,
           be.atlas.sans_is_proportional ? "proportional" : "fixed",
           be.atlas.mono_family, be.atlas.desktop_base_font_px);
    CHECK(be.atlas.sans_family[0] != '\0', "discovered system sans family");
    CHECK(be.atlas.mono_family[0] != '\0', "discovered system monospace family");
    CHECK(be.atlas.sans_is_proportional, "UI sans font is proportional (not monospace)");
    CHECK(be.atlas.desktop_base_font_px > 12.0f, "desktop default font size > 12px (resolves ISS-001)");

    float sans_i = ig_text_atlas_measure_run(&be.atlas, IG_ATLAS_SANS_REGULAR, 16.0f, 1.0f, "iiii", 4u);
    float sans_m = ig_text_atlas_measure_run(&be.atlas, IG_ATLAS_SANS_REGULAR, 16.0f, 1.0f, "MMMM", 4u);
    float mono_i = ig_text_atlas_measure_run(&be.atlas, IG_ATLAS_MONO_REGULAR, 16.0f, 1.0f, "iiii", 4u);
    float mono_m = ig_text_atlas_measure_run(&be.atlas, IG_ATLAS_MONO_REGULAR, 16.0f, 1.0f, "MMMM", 4u);
    CHECK(sans_m > sans_i * 1.4f, "proportional sans 'MMMM' significantly wider than 'iiii'");
    CHECK(fabsf(mono_m - mono_i) < 1.5f, "monospace 'MMMM' and 'iiii' have matching advance");

    /* Verify 7-step typographic scale */
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    CHECK(tok->fs_display > tok->fs_h1 && tok->fs_h1 > tok->fs_h2 &&
          tok->fs_h2 > tok->fs_h3 && tok->fs_h3 > tok->fs_body &&
          tok->fs_body > tok->fs_small && tok->fs_code >= 10.0f,
          "7-step typographic scale strictly ordered");

    /* 2. Mount M2 Showcase on 1200x760 @ 1x */
    ig_win_t win = ig_win_create(ctx, "M2 Showcase", 1200.0f, 760.0f, 1.0f);
    CHECK(!ig_win_is_null(win), "primary window create");

    m2_showcase_t sc;
    m2_showcase_mount(ctx, win, &sc);

    uint32_t pw = 1200u, ph = 760u;
    size_t img_bytes = (size_t)pw * (size_t)ph * 4u;
    uint8_t *buf_dark1 = (uint8_t *)malloc(img_bytes);
    uint8_t *buf_light = (uint8_t *)malloc(img_bytes);
    uint8_t *buf_dark2 = (uint8_t *)malloc(img_bytes);
    CHECK(buf_dark1 && buf_light && buf_dark2, "allocate RGBA8 readback buffers");

    /* Render Dark (initial) */
    CHECK(ig_wl_backend_render_win(&be, win, true, "/tmp/ig_m2_shots/m2_dark_1x.png", buf_dark1),
          "render 1x Dark PNG");

    /* Verify WCAG 2.2 AA+ Audit on Dark 1x */
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    ig_audit_window(ctx, win, &rep);
    if (rep.count > 0u) {
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  [AUDIT DARK 1x] %s: %.2f vs %.2f (%s)\n",
                    ig_audit_code_name(rep.issues[i].code),
                    rep.issues[i].measured, rep.issues[i].required, rep.issues[i].detail);
        }
    }
    CHECK(rep.count == 0u, "zero WCAG 2.2 AA+ audit violations on Dark 1x");
    ig_audit_report_free(&rep);

    /* Verify non-empty rendered content in blur/gradient/vector/text/transform regions */
    uint32_t u_blur = 0u, u_vec = 0u, u_txt = 0u, u_rot = 0u;
    CHECK(region_has_variance(buf_dark1, pw, ph, ig_node_rect(ctx, sc.blur_card_node), 1.0f, &u_blur),
          "frosted Kawase blur card has rich rendered content");
    CHECK(region_has_variance(buf_dark1, pw, ph, ig_node_rect(ctx, sc.vector_node), 1.0f, &u_vec),
          "2D vector path artwork rendered non-empty pixels");
    CHECK(region_has_variance(buf_dark1, pw, ph, ig_node_rect(ctx, sc.rich_text_node), 1.0f, &u_txt),
          "rich multi-span text rendered non-empty pixels");
    CHECK(region_has_variance(buf_dark1, pw, ph, ig_node_rect(ctx, sc.spring_badge_node), 1.0f, &u_rot),
          "rotated affine radial-gradient layer rendered non-empty pixels");
    printf("[M2 Regions] blur_diff=%u vector_diff=%u text_diff=%u affine_diff=%u\n",
           u_blur, u_vec, u_txt, u_rot);

    /* 3. ISS-003 Proof: Dark -> Light -> Dark toggle with 0 layout passes & 0.00% pixel drift! */
    uint64_t passes_before = ig_layout_stats(ctx).layout_pass_count;
    ig_theme_toggle(ctx);
    CHECK(ig_wl_backend_render_win(&be, win, false, "/tmp/ig_m2_shots/m2_light_1x.png", buf_light),
          "render 1x Light PNG");
    uint64_t passes_after_light = ig_layout_stats(ctx).layout_pass_count;
    CHECK(passes_after_light - passes_before == 0u, "Dark->Light theme toggle performs 0 layout passes");

    /* WCAG Audit on Light 1x */
    ig_audit_report_init(&rep, ig_alloc_default());
    ig_audit_window(ctx, win, &rep);
    if (rep.count > 0u) {
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  [AUDIT LIGHT 1x] %s: %.2f vs %.2f (%s)\n",
                    ig_audit_code_name(rep.issues[i].code),
                    rep.issues[i].measured, rep.issues[i].required, rep.issues[i].detail);
        }
    }
    CHECK(rep.count == 0u, "zero WCAG 2.2 AA+ audit violations on Light 1x");
    ig_audit_report_free(&rep);

    /* Toggle Light -> Dark and verify BIT-IDENTICAL 0.00% roundtrip */
    ig_theme_toggle(ctx);
    CHECK(ig_wl_backend_render_win(&be, win, false, "/tmp/ig_m2_shots/m2_dark_roundtrip_1x.png", buf_dark2),
          "render 1x Dark roundtrip PNG");
    uint64_t passes_after_dark = ig_layout_stats(ctx).layout_pass_count;
    CHECK(passes_after_dark - passes_after_light == 0u, "Light->Dark theme toggle performs 0 layout passes");

    uint64_t diff_dark_light = 0u, diff_roundtrip = 0u;
    uint64_t total_px = (uint64_t)pw * (uint64_t)ph;
    for (uint64_t p = 0u; p < total_px; p++) {
        const uint8_t *d1 = buf_dark1 + p * 4u;
        const uint8_t *lt = buf_light + p * 4u;
        const uint8_t *d2 = buf_dark2 + p * 4u;
        if (memcmp(d1, lt, 4u) != 0) diff_dark_light++;
        if (memcmp(d1, d2, 4u) != 0) diff_roundtrip++;
    }
    double pct_dl = 100.0 * (double)diff_dark_light / (double)total_px;
    double pct_rt = 100.0 * (double)diff_roundtrip  / (double)total_px;
    printf("[M2 Theme ISS-003] Dark vs Light diff = %.2f%% | Dark->Light->Dark roundtrip drift = %.4f%% (%llu/%llu px) | layout_passes_delta=0\n",
           pct_dl, pct_rt, (unsigned long long)diff_roundtrip, (unsigned long long)total_px);
    CHECK(pct_dl > 50.0, "Dark and Light themes visually distinct (>50% pixels differ)");
    CHECK(diff_roundtrip == 0u, "Dark->Light->Dark roundtrip pixel-diff is EXACTLY 0.00% (bit-identical!)");

    /* 4. Fractional HiDPI 1.25x (1500x950 physical pixels) Dark & Light PNGs */
    ig_win_resize(ctx, win, 1200.0f, 760.0f, 1.25f);
    CHECK(ig_wl_backend_render_win(&be, win, true, "/tmp/ig_m2_shots/m2_dark_125x.png", NULL),
          "render 1.25x HiDPI Dark PNG");
    uint32_t hi_w = 0u, hi_h = 0u;
    CHECK(ig_wl_backend_win_phys_size(&be, win, &hi_w, &hi_h) && hi_w == 1500u && hi_h == 950u,
          "1.25x HiDPI physical framebuffer is 1500x950");

    ig_theme_toggle(ctx);
    CHECK(ig_wl_backend_render_win(&be, win, false, "/tmp/ig_m2_shots/m2_light_125x.png", NULL),
          "render 1.25x HiDPI Light PNG");
    ig_theme_toggle(ctx);

    /* 5. Multi-Window + Escaping Popup Headless Lifecycle */
    ig_ev_t fake_ev;
    memset(&fake_ev, 0, sizeof(fake_ev));
    fake_ev.ctx = ctx;
    fake_ev.win = win;
    m2_on_open_secondary(&fake_ev, &sc);
    CHECK(!ig_win_is_null(sc.secondary_win) && ig_win_is_alive(ctx, sc.secondary_win),
          "secondary window created on shared ig_ctx_t");
    CHECK(ig_wl_backend_render_win(&be, sc.secondary_win, true, "/tmp/ig_m2_shots/m2_secondary.png", NULL),
          "secondary window renders cleanly");

    m2_on_open_popup(&fake_ev, &sc);
    CHECK(!ig_win_is_null(sc.popup_win) && ig_win_is_alive(ctx, sc.popup_win),
          "escaping popup window created");
    CHECK(ig_wl_backend_render_win(&be, sc.popup_win, true, "/tmp/ig_m2_shots/m2_popup.png", NULL),
          "escaping popup renders cleanly");

    ig_win_destroy(ctx, sc.popup_win);
    ig_win_destroy(ctx, sc.secondary_win);
    CHECK(!ig_win_is_alive(ctx, sc.popup_win) && !ig_win_is_alive(ctx, sc.secondary_win),
          "secondary window & popup destroyed cleanly");

    /* 6. M5 OLED 4-Phase Fractional Atlas & Luminance Calibration Strip */
    test_oled_4phase_atlas(&be.atlas);
    test_oled_calibration_strip(&be, ctx);

    /* 7. Rounded-Clip + Border Corner Geometry & 1.25x / 1.5x / 2.0x HiDPI Render & Glyph Precision */
    test_rounded_clip_border_corner(&be, ctx);
    test_hidpi_125_caret_precision(&be, ctx);
    test_hidpi_scale_render_and_glyphs(&be, ctx, 1.5f);
    test_hidpi_scale_render_and_glyphs(&be, ctx, 2.0f);

    /* 8. Custom GPU Shader Canvas (Vulkan SPIR-V 3-Mode Visualizer + 0-Layout + 0.0000% Roundtrip) */
    test_custom_gpu_shader_canvas(&be, ctx);

    /* 9. Carved Thick-Crystal Glass over Nocturne + Pitch-Black Zero-Gray-Floor + 0.0000% Roundtrip */
    test_carved_crystal_glass(&be, ctx);

    /* 10. Vulkan Custom Shader >64 Churn Eviction & Malformed SPIR-V Recovery */
    test_vk_shader_cache_eviction_and_bad_spirv(&be, ctx);

    /* 11. Rounded Inline Code Pills (IG_PROSE) Vulkan Pixel & Roundtrip Proof */
    test_inline_code_pill_rendering_and_roundtrip(&be, ctx);

    /* 12. Pin #5 Regression: Click ALL 6 wrapped inline API links across lines 1..3 with real HarfBuzz fonts */
    test_pin5_multiline_wrapped_prose_link_clicks(&be, ctx);

    /* 13. Mid-frame Vulkan glyph atlas wipe guard (reset_gen + bounded 1-retry re-flatten) */
    test_mid_frame_atlas_wipe_guard(&be, ctx);

    free(buf_dark1);
    free(buf_light);
    free(buf_dark2);
    ig_wl_backend_destroy(&be);
    ig_ctx_destroy(ctx);

    printf("test_m2_render: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
