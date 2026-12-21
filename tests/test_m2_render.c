#define _POSIX_C_SOURCE 200809L
#include "../examples/m2_showcase_scene.h"
#include <igniteui/backends/wayland/iui_wayland.h>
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
                                iui_rect_t r, float scale, uint32_t *out_unique) {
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
    iui_path_t p;
    iui_vec_mesh_t m;
    iui_path_init(&p, iui_alloc_default());
    iui_vec_mesh_init(&m, iui_alloc_default());

    /* Concave 5-point star polygon fill */
    for (int i = 0; i < 10; i++) {
        float ang = (float)i * (3.14159265f / 5.0f);
        float rad = (i % 2 == 0) ? 40.0f : 16.0f;
        float x = 50.0f + cosf(ang) * rad;
        float y = 50.0f + sinf(ang) * rad;
        if (i == 0) iui_path_move_to(&p, x, y);
        else        iui_path_line_to(&p, x, y);
    }
    iui_path_close(&p);

    bool ok_fill = iui_vec_tessellate_fill(p.cmds, p.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                           iui_rgba(0.2f, 0.7f, 1.0f, 1.0f), 1.0f, &m);
    CHECK(ok_fill && m.vtx_count >= 10u && m.idx_count >= 24u, "concave star ear-clipping fill");

    uint32_t prev_idx = m.idx_count;
    bool ok_stroke = iui_vec_tessellate_stroke(p.cmds, p.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                               2.0f, iui_rgba(1.0f, 1.0f, 1.0f, 1.0f), 1.0f, &m);
    CHECK(ok_stroke && m.idx_count > prev_idx, "AA stroke expansion produces triangles");

    /* Regression: open Bezier arc MUST generate 0 fill triangles, while closed rounded rect fills */
    {
        iui_path_t open_arc;
        iui_path_init(&open_arc, iui_alloc_default());
        iui_path_move_to(&open_arc, 10.0f, 40.0f);
        iui_path_quad_to(&open_arc, 60.0f, 4.0f, 110.0f, 40.0f);
        iui_vec_mesh_clear(&m);
        bool ok_open_fill = iui_vec_tessellate_fill(open_arc.cmds, open_arc.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                                    iui_rgba(1.0f, 0.3f, 0.1f, 1.0f), 1.0f, &m);
        CHECK(ok_open_fill && m.vtx_count == 0u && m.idx_count == 0u,
              "open Bezier subpath generates 0 fill triangles (never auto-closes)");
        bool ok_open_stroke = iui_vec_tessellate_stroke(open_arc.cmds, open_arc.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                                        2.0f, iui_rgba(1.0f, 0.3f, 0.1f, 1.0f), 1.0f, &m);
        CHECK(ok_open_stroke && m.idx_count > 0u, "open Bezier subpath strokes cleanly");

        iui_path_clear(&open_arc);
        iui_path_rounded_rect(&open_arc, 8.0f, 8.0f, 64.0f, 36.0f, 8.0f);
        iui_vec_mesh_clear(&m);
        bool ok_closed_fill = iui_vec_tessellate_fill(open_arc.cmds, open_arc.count, 0.0f, 0.0f, 1.0f, 1.0f,
                                                      iui_rgba(0.2f, 0.7f, 1.0f, 1.0f), 1.0f, &m);
        CHECK(ok_closed_fill && m.idx_count > 0u, "closed rounded rect generates fill triangles");
        iui_path_free(&open_arc);
    }

    /* Verify every built-in vector icon tessellates cleanly with valid indices */
    static const iui_icon_t all_icons[] = {
        IUI_ICON_PLUS, IUI_ICON_MINUS, IUI_ICON_CLOSE, IUI_ICON_CHECK,
        IUI_ICON_CHEVRON_RIGHT, IUI_ICON_CHEVRON_DOWN, IUI_ICON_CHEVRON_UP, IUI_ICON_CHEVRON_LEFT,
        IUI_ICON_SEARCH, IUI_ICON_SETTINGS, IUI_ICON_SUN_MOON, IUI_ICON_SUN, IUI_ICON_MOON,
        IUI_ICON_PLAY, IUI_ICON_PAUSE, IUI_ICON_FOLDER, IUI_ICON_FILE, IUI_ICON_CODE,
        IUI_ICON_TERMINAL, IUI_ICON_SLIDERS, IUI_ICON_LAYERS, IUI_ICON_SPARKLES,
        IUI_ICON_COPY, IUI_ICON_WINDOW, IUI_ICON_MENU, IUI_ICON_INFO, IUI_ICON_WARNING,
        IUI_ICON_ERROR, IUI_ICON_ARROW_RIGHT, IUI_ICON_EXTERNAL_LINK, IUI_ICON_EYE, IUI_ICON_ZAP
    };
    bool all_ok = true;
    for (size_t i = 0u; i < sizeof(all_icons) / sizeof(all_icons[0]); i++) {
        iui_vec_mesh_clear(&m);
        bool ok = iui_icon_tessellate(all_icons[i], (iui_rect_t){ 0, 0, 24, 24 },
                                      iui_rgba(1, 1, 1, 1), 0.85f, &m);
        if (!ok || m.vtx_count == 0u || m.idx_count == 0u || (m.idx_count % 3u) != 0u) {
            all_ok = false;
            break;
        }
        for (uint32_t k = 0u; k < m.idx_count; k++) {
            if (m.indices[k] >= m.vtx_count) { all_ok = false; break; }
        }
    }
    CHECK(all_ok, "all 32 built-in vector icons tessellate cleanly with valid indices");

    iui_vec_mesh_free(&m);
    iui_path_free(&p);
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
    bool ok = iui_vk_write_png(path, out, zw, zh);
    free(out);
    return ok;
}

static double glyph_atlas_centroid_x(const iui_text_atlas_t *a, const iui_atlas_glyph_t *g) {
    if (!a || !g || g->w == 0u || g->h == 0u) return 0.0;
    uint32_t ax = (uint32_t)lroundf(g->u0 * (float)IUI_ATLAS_W);
    uint32_t ay = (uint32_t)lroundf(g->v0 * (float)IUI_ATLAS_H);
    double sum_w = 0.0, sum_x = 0.0;
    for (uint32_t r = 0u; r < g->h; r++) {
        const uint8_t *row = a->pixels + (size_t)(ay + r) * (size_t)IUI_ATLAS_W + (size_t)ax;
        for (uint32_t c = 0u; c < g->w; c++) {
            double v = (double)row[c];
            sum_w += v;
            sum_x += v * ((double)g->bearing_x + (double)c + 0.5);
        }
    }
    return sum_w > 0.0 ? (sum_x / sum_w) : 0.0;
}

static bool glyph_bitmaps_equal(const iui_text_atlas_t *a,
                                const iui_atlas_glyph_t *g0,
                                const iui_atlas_glyph_t *g1) {
    if (!a || !g0 || !g1) return false;
    if (g0->w != g1->w || g0->h != g1->h || g0->bearing_x != g1->bearing_x) return false;
    uint32_t ax0 = (uint32_t)lroundf(g0->u0 * (float)IUI_ATLAS_W);
    uint32_t ay0 = (uint32_t)lroundf(g0->v0 * (float)IUI_ATLAS_H);
    uint32_t ax1 = (uint32_t)lroundf(g1->u0 * (float)IUI_ATLAS_W);
    uint32_t ay1 = (uint32_t)lroundf(g1->v0 * (float)IUI_ATLAS_H);
    for (uint32_t r = 0u; r < g0->h; r++) {
        const uint8_t *r0 = a->pixels + (size_t)(ay0 + r) * (size_t)IUI_ATLAS_W + (size_t)ax0;
        const uint8_t *r1 = a->pixels + (size_t)(ay1 + r) * (size_t)IUI_ATLAS_W + (size_t)ax1;
        if (memcmp(r0, r1, g0->w) != 0) return false;
    }
    return true;
}

static void test_oled_4phase_atlas(iui_text_atlas_t *atlas) {
    FT_Bool no_dark = 1;
    FT_Error perr = FT_Property_Get(atlas->ft, "autofitter", "no-stem-darkening", &no_dark);
    CHECK(perr == 0 && no_dark == 0, "FreeType autofitter native stem darkening is enabled");

    FT_Face face = atlas->faces[IUI_ATLAS_SANS_REGULAR];
    static const uint32_t k_chars[] = { 'i', 'l', 'a', 'e' };
    for (size_t ci = 0u; ci < sizeof(k_chars) / sizeof(k_chars[0]); ci++) {
        FT_UInt gidx = FT_Get_Char_Index(face, k_chars[ci]);
        CHECK(gidx != 0u, "glyph index found for OLED phase test char");
        const iui_atlas_glyph_t *gs[4];
        double cx[4];
        for (uint8_t p = 0u; p < 4u; p++) {
            gs[p] = iui_text_atlas_get(atlas, IUI_ATLAS_SANS_REGULAR, 14u, gidx, p);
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

static iui_rgba_t hex_rgba(uint32_t rgb) {
    return iui_rgba((float)((rgb >> 16) & 0xffu) / 255.0f,
                    (float)((rgb >> 8)  & 0xffu) / 255.0f,
                    (float)(rgb         & 0xffu) / 255.0f, 1.0f);
}

static double measure_strip_weight(const uint8_t *rgba, uint32_t img_w, uint32_t img_h,
                                   iui_rect_t r, float scale, iui_rgba_t fg, iui_rgba_t bg,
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

static void test_oled_calibration_strip(iui_wl_backend_t *be, iui_ctx_t *ctx) {
    iui_win_t cal_win = iui_win_create(ctx, "OLED Calibration Strip", 1200.0f, 820.0f, 1.0f);
    CHECK(!iui_win_is_null(cal_win), "OLED calibration window created");
    iui_node_t root = iui_win_root(ctx, cal_win);

    iui_rgba_t bg_dark  = hex_rgba(0x111113u);
    iui_rgba_t bg_light = hex_rgba(0xf5f5f7u);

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
    static const iui_type_role_t k_roles[] = {
        IUI_TYPE_SMALL, IUI_TYPE_BODY, IUI_TYPE_H3, IUI_TYPE_H2, IUI_TYPE_H1
    };
    static const char *k_role_lbl[] = { "12px", "14px", "16px", "19px", "25px" };

    float saved_base_px = iui_ctx_theme(ctx)->base_font_px;
    iui_theme_set_base_font(ctx, 14.0f);

    iui_node_t dark_nodes[8];
    iui_node_t light_nodes[4];

    const char *sample = "iliili minim AVATAR Typography 0123456789 Ignite OLED";
    const char *mono_sample = "if (cov <= 0.002f) return pow(cov, gamma_exp);";

    IUI_MOUNT(ctx, root) {
        IUI_ROW(&(iui_row_t){ .fill = true, .gap = iui_px(0.0f) }) {
            /* Left pane: Carbon Dark (#111113) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_px(600.0f), .h = iui_px(820.0f),
                            .pad = { iui_px(20.0f), iui_px(20.0f), iui_px(20.0f), iui_px(20.0f) },
                            .gap = iui_px(8.0f) },
                .style  = { .bg_color = bg_dark },
            }) {
                for (size_t i = 0u; i < 8u; i++) {
                    char line[128];
                    snprintf(line, sizeof(line), "%-15s %s", k_dark_sw[i].name, sample);
                    dark_nodes[i] = IUI_TEXT(line, &(iui_text_t){
                        .role = IUI_TYPE_BODY, .fg_color = hex_rgba(k_dark_sw[i].hex),
                    });
                }
                IUI_TEXT(mono_sample, &(iui_text_t){
                    .role = IUI_TYPE_BODY, .monospace = true, .fg_color = hex_rgba(0xfafafau),
                });
                for (size_t s = 0u; s < 5u; s++) {
                    char line[96];
                    snprintf(line, sizeof(line), "%s  iliili minim AVATAR Ignite OLED 0123", k_role_lbl[s]);
                    IUI_TEXT(line, &(iui_text_t){
                        .role = k_roles[s], .fg_color = hex_rgba(0xfafafau),
                    });
                }
                IUI_TEXT("14px Ember Accent: iliili minim AVATAR Ignite UI OLED", &(iui_text_t){
                    .role = IUI_TYPE_BODY, .fg_color = hex_rgba(0xf05d2eu),
                });
            }

            /* Right pane: Alabaster Light (#f5f5f7) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_px(600.0f), .h = iui_px(820.0f),
                            .pad = { iui_px(20.0f), iui_px(20.0f), iui_px(20.0f), iui_px(20.0f) },
                            .gap = iui_px(8.0f) },
                .style  = { .bg_color = bg_light },
            }) {
                for (size_t i = 0u; i < 4u; i++) {
                    char line[128];
                    snprintf(line, sizeof(line), "%-15s %s", k_light_sw[i].name, sample);
                    light_nodes[i] = IUI_TEXT(line, &(iui_text_t){
                        .role = IUI_TYPE_BODY, .fg_color = hex_rgba(k_light_sw[i].hex),
                    });
                }
                IUI_TEXT(mono_sample, &(iui_text_t){
                    .role = IUI_TYPE_BODY, .monospace = true, .fg_color = hex_rgba(0x100f0fu),
                });
                for (size_t s = 0u; s < 5u; s++) {
                    char line[96];
                    snprintf(line, sizeof(line), "%s  iliili minim AVATAR Ignite OLED 0123", k_role_lbl[s]);
                    IUI_TEXT(line, &(iui_text_t){
                        .role = k_roles[s], .fg_color = hex_rgba(0x100f0fu),
                    });
                }
                IUI_TEXT("14px Deep Ember: iliili minim AVATAR Ignite UI OLED", &(iui_text_t){
                    .role = IUI_TYPE_BODY, .fg_color = hex_rgba(0xc2410cu),
                });
            }
        }
    }

    /* Render 1.0x (1200x820 — 27" 1440p ~109 PPI QD-OLED) */
    uint32_t pw1 = 1200u, ph1 = 820u;
    uint8_t *buf1 = (uint8_t *)malloc((size_t)pw1 * (size_t)ph1 * 4u);
    CHECK(buf1 != NULL, "alloc 1.0x calibration buffer");
    CHECK(iui_wl_backend_render_win(be, cal_win, true, "/tmp/iui_m2_shots/m5_oled_cal_1x.png", buf1),
          "render 1.0x OLED calibration strip");

    /* Quantitative grayscale & stroke-weight uniformity audit at 1.0x */
    double dark_w[8];
    uint32_t max_chroma_dark_white = 0u;
    printf("[M5 OLED 1.0x Dark Weights]");
    for (size_t i = 0u; i < 8u; i++) {
        uint32_t mc = 0u;
        dark_w[i] = measure_strip_weight(buf1, pw1, ph1, iui_node_rect(ctx, dark_nodes[i]),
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
        light_w[i] = measure_strip_weight(buf1, pw1, ph1, iui_node_rect(ctx, light_nodes[i]),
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
    CHECK(write_zoom4_crop("/tmp/iui_m2_shots/m5_zoom4_dark_colors_1x.png",  buf1, pw1, ph1, 120u,  18u, 280u, 225u),
          "write 4x zoom crop: 1.0x dark colors");
    CHECK(write_zoom4_crop("/tmp/iui_m2_shots/m5_zoom4_dark_sizes_1x.png",   buf1, pw1, ph1,  18u, 240u, 320u, 180u),
          "write 4x zoom crop: 1.0x dark sizes");
    CHECK(write_zoom4_crop("/tmp/iui_m2_shots/m5_zoom4_light_colors_1x.png", buf1, pw1, ph1, 720u,  18u, 280u, 140u),
          "write 4x zoom crop: 1.0x light colors");
    CHECK(write_zoom4_crop("/tmp/iui_m2_shots/m5_zoom4_light_sizes_1x.png",  buf1, pw1, ph1, 618u, 150u, 320u, 180u),
          "write 4x zoom crop: 1.0x light sizes");
    free(buf1);

    /* Render 1.25x (1500x1025 — laptop OLED) */
    iui_win_resize(ctx, cal_win, 1200.0f, 820.0f, 1.25f);
    uint32_t pw2 = 1500u, ph2 = 1025u;
    uint8_t *buf2 = (uint8_t *)malloc((size_t)pw2 * (size_t)ph2 * 4u);
    CHECK(buf2 != NULL, "alloc 1.25x calibration buffer");
    CHECK(iui_wl_backend_render_win(be, cal_win, true, "/tmp/iui_m2_shots/m5_oled_cal_125x.png", buf2),
          "render 1.25x OLED calibration strip");
    CHECK(write_zoom4_crop("/tmp/iui_m2_shots/m5_zoom4_dark_colors_125x.png",  buf2, pw2, ph2, 150u,  22u, 320u, 275u),
          "write 4x zoom crop: 1.25x dark colors");
    CHECK(write_zoom4_crop("/tmp/iui_m2_shots/m5_zoom4_light_colors_125x.png", buf2, pw2, ph2, 900u,  22u, 320u, 175u),
          "write 4x zoom crop: 1.25x light colors");
    free(buf2);

    iui_win_destroy(ctx, cal_win);
    iui_theme_set_base_font(ctx, saved_base_px);
}

int main(void) {
    (void)mkdir("/tmp/iui_m2_shots", 0755);

    test_vector_engine();

    iui_ctx_t *ctx = iui_ctx_create();
    CHECK(ctx != NULL, "iui_ctx_create");

    iui_wl_backend_t be;
    bool ok_init = iui_wl_backend_init(&be, ctx, true, "test-m2-render");
    CHECK(ok_init, "headless Vulkan backend init");
    if (!ok_init) {
        iui_ctx_destroy(ctx);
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

    float sans_i = iui_text_atlas_measure_run(&be.atlas, IUI_ATLAS_SANS_REGULAR, 16.0f, 1.0f, "iiii", 4u);
    float sans_m = iui_text_atlas_measure_run(&be.atlas, IUI_ATLAS_SANS_REGULAR, 16.0f, 1.0f, "MMMM", 4u);
    float mono_i = iui_text_atlas_measure_run(&be.atlas, IUI_ATLAS_MONO_REGULAR, 16.0f, 1.0f, "iiii", 4u);
    float mono_m = iui_text_atlas_measure_run(&be.atlas, IUI_ATLAS_MONO_REGULAR, 16.0f, 1.0f, "MMMM", 4u);
    CHECK(sans_m > sans_i * 1.4f, "proportional sans 'MMMM' significantly wider than 'iiii'");
    CHECK(fabsf(mono_m - mono_i) < 1.5f, "monospace 'MMMM' and 'iiii' have matching advance");

    /* Verify 7-step typographic scale */
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    CHECK(tok->fs_display > tok->fs_h1 && tok->fs_h1 > tok->fs_h2 &&
          tok->fs_h2 > tok->fs_h3 && tok->fs_h3 > tok->fs_body &&
          tok->fs_body > tok->fs_small && tok->fs_code >= 10.0f,
          "7-step typographic scale strictly ordered");

    /* 2. Mount M2 Showcase on 1200x760 @ 1x */
    iui_win_t win = iui_win_create(ctx, "M2 Showcase", 1200.0f, 760.0f, 1.0f);
    CHECK(!iui_win_is_null(win), "primary window create");

    m2_showcase_t sc;
    m2_showcase_mount(ctx, win, &sc);

    uint32_t pw = 1200u, ph = 760u;
    size_t img_bytes = (size_t)pw * (size_t)ph * 4u;
    uint8_t *buf_dark1 = (uint8_t *)malloc(img_bytes);
    uint8_t *buf_light = (uint8_t *)malloc(img_bytes);
    uint8_t *buf_dark2 = (uint8_t *)malloc(img_bytes);
    CHECK(buf_dark1 && buf_light && buf_dark2, "allocate RGBA8 readback buffers");

    /* Render Dark (initial) */
    CHECK(iui_wl_backend_render_win(&be, win, true, "/tmp/iui_m2_shots/m2_dark_1x.png", buf_dark1),
          "render 1x Dark PNG");

    /* Verify WCAG 2.2 AA+ Audit on Dark 1x */
    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    iui_audit_window(ctx, win, &rep);
    if (rep.count > 0u) {
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  [AUDIT DARK 1x] %s: %.2f vs %.2f (%s)\n",
                    iui_audit_code_name(rep.issues[i].code),
                    rep.issues[i].measured, rep.issues[i].required, rep.issues[i].detail);
        }
    }
    CHECK(rep.count == 0u, "zero WCAG 2.2 AA+ audit violations on Dark 1x");
    iui_audit_report_free(&rep);

    /* Verify non-empty rendered content in blur/gradient/vector/text/transform regions */
    uint32_t u_blur = 0u, u_vec = 0u, u_txt = 0u, u_rot = 0u;
    CHECK(region_has_variance(buf_dark1, pw, ph, iui_node_rect(ctx, sc.blur_card_node), 1.0f, &u_blur),
          "frosted Kawase blur card has rich rendered content");
    CHECK(region_has_variance(buf_dark1, pw, ph, iui_node_rect(ctx, sc.vector_node), 1.0f, &u_vec),
          "2D vector path artwork rendered non-empty pixels");
    CHECK(region_has_variance(buf_dark1, pw, ph, iui_node_rect(ctx, sc.rich_text_node), 1.0f, &u_txt),
          "rich multi-span text rendered non-empty pixels");
    CHECK(region_has_variance(buf_dark1, pw, ph, iui_node_rect(ctx, sc.spring_badge_node), 1.0f, &u_rot),
          "rotated affine radial-gradient layer rendered non-empty pixels");
    printf("[M2 Regions] blur_diff=%u vector_diff=%u text_diff=%u affine_diff=%u\n",
           u_blur, u_vec, u_txt, u_rot);

    /* 3. ISS-003 Proof: Dark -> Light -> Dark toggle with 0 layout passes & 0.00% pixel drift! */
    uint64_t passes_before = iui_layout_stats(ctx).layout_pass_count;
    iui_theme_toggle(ctx);
    CHECK(iui_wl_backend_render_win(&be, win, false, "/tmp/iui_m2_shots/m2_light_1x.png", buf_light),
          "render 1x Light PNG");
    uint64_t passes_after_light = iui_layout_stats(ctx).layout_pass_count;
    CHECK(passes_after_light - passes_before == 0u, "Dark->Light theme toggle performs 0 layout passes");

    /* WCAG Audit on Light 1x */
    iui_audit_report_init(&rep, iui_alloc_default());
    iui_audit_window(ctx, win, &rep);
    if (rep.count > 0u) {
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  [AUDIT LIGHT 1x] %s: %.2f vs %.2f (%s)\n",
                    iui_audit_code_name(rep.issues[i].code),
                    rep.issues[i].measured, rep.issues[i].required, rep.issues[i].detail);
        }
    }
    CHECK(rep.count == 0u, "zero WCAG 2.2 AA+ audit violations on Light 1x");
    iui_audit_report_free(&rep);

    /* Toggle Light -> Dark and verify BIT-IDENTICAL 0.00% roundtrip */
    iui_theme_toggle(ctx);
    CHECK(iui_wl_backend_render_win(&be, win, false, "/tmp/iui_m2_shots/m2_dark_roundtrip_1x.png", buf_dark2),
          "render 1x Dark roundtrip PNG");
    uint64_t passes_after_dark = iui_layout_stats(ctx).layout_pass_count;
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
    iui_win_resize(ctx, win, 1200.0f, 760.0f, 1.25f);
    CHECK(iui_wl_backend_render_win(&be, win, true, "/tmp/iui_m2_shots/m2_dark_125x.png", NULL),
          "render 1.25x HiDPI Dark PNG");
    uint32_t hi_w = 0u, hi_h = 0u;
    CHECK(iui_wl_backend_win_phys_size(&be, win, &hi_w, &hi_h) && hi_w == 1500u && hi_h == 950u,
          "1.25x HiDPI physical framebuffer is 1500x950");

    iui_theme_toggle(ctx);
    CHECK(iui_wl_backend_render_win(&be, win, false, "/tmp/iui_m2_shots/m2_light_125x.png", NULL),
          "render 1.25x HiDPI Light PNG");
    iui_theme_toggle(ctx);

    /* 5. Multi-Window + Escaping Popup Headless Lifecycle */
    iui_ev_t fake_ev;
    memset(&fake_ev, 0, sizeof(fake_ev));
    fake_ev.ctx = ctx;
    fake_ev.win = win;
    m2_on_open_secondary(&fake_ev, &sc);
    CHECK(!iui_win_is_null(sc.secondary_win) && iui_win_is_alive(ctx, sc.secondary_win),
          "secondary window created on shared iui_ctx_t");
    CHECK(iui_wl_backend_render_win(&be, sc.secondary_win, true, "/tmp/iui_m2_shots/m2_secondary.png", NULL),
          "secondary window renders cleanly");

    m2_on_open_popup(&fake_ev, &sc);
    CHECK(!iui_win_is_null(sc.popup_win) && iui_win_is_alive(ctx, sc.popup_win),
          "escaping popup window created");
    CHECK(iui_wl_backend_render_win(&be, sc.popup_win, true, "/tmp/iui_m2_shots/m2_popup.png", NULL),
          "escaping popup renders cleanly");

    iui_win_destroy(ctx, sc.popup_win);
    iui_win_destroy(ctx, sc.secondary_win);
    CHECK(!iui_win_is_alive(ctx, sc.popup_win) && !iui_win_is_alive(ctx, sc.secondary_win),
          "secondary window & popup destroyed cleanly");

    /* 6. M5 OLED 4-Phase Fractional Atlas & Luminance Calibration Strip */
    test_oled_4phase_atlas(&be.atlas);
    test_oled_calibration_strip(&be, ctx);

    free(buf_dark1);
    free(buf_light);
    free(buf_dark2);
    iui_wl_backend_destroy(&be);
    iui_ctx_destroy(ctx);

    printf("test_m2_render: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
