/*
 * tests/test_v5_m3_oled_text.c — Igni v0.5.0-M3 Item 15
 * Quantitative & Mock-Wayland Regression Suite for Unified Spacing-Locked Text Engine
 * & Per-Monitor Subpixel Policy:
 *   1. 100% Spacing, Layout & Advance Invariance (0 layout passes, 0.0000 px measure/rect drift,
 *      per-character horizontal luminance centroids match < 0.15 px across Grayscale / RGB / BGR)
 *   2. OLED Zero-Fringe Guarantee (0 LSB max |R-G|, |G-B|, |R-B| on Grayscale & OLED Auto)
 *   3. Non-OLED 3x Linear-Light LCD Subpixel & RGB<->BGR Mirror Proof + Rotated IG_ARC_TEXT 0-LSB Guard
 *   4. Transparent Surface Fringe Guard (surf.transparent = true -> 0 LSB even under RGB/Auto)
 *   5. Translated Layer Screen-Pixel Snapping Proof (+0.50 phys px ty matches untranslated stem contrast)
 *   6. Wayland Per-Output & Per-Window Auto-Switch Proof (LCD, 180->BGR, 90->Gray, OLED, OLED desc, HiDPI, straddle)
 *   7. Dark <-> Light Roundtrip Idempotency (0 diff pixels across all 4 policies)
 */
#define _POSIX_C_SOURCE 200809L

#include <igni/igni.h>
#include <igni/backends/vulkan/ig_text_atlas.h>
#include <igni/backends/wayland/ig_wayland.h>
#include "../src/backends/vulkan/ig_vk_spv_delta.h"
#include "../tools/ig_minipng.h"
#include "shaders/ui_sdf.frag.spv.h"
#include "shaders/ui_sdf_nodual.frag.spv.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { g_passed++; } \
        else { g_failed++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
    } while (0)

static ig_rgba_t neutral_gray(float v) {
    ig_rgba_t c = { v, v, v, 1.0f };
    return c;
}

typedef struct {
    uint32_t max_chroma_lsb;
    uint32_t ink_pixels;
    double   sum_r;
    double   sum_g;
    double   sum_b;
    double   peak_row_density;
} region_metrics_t;

static bool clamp_box(int *x0, int *y0, int *x1, int *y1, uint32_t w, uint32_t h) {
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 > (int)w) *x1 = (int)w;
    if (*y1 > (int)h) *y1 = (int)h;
    return (*x1 > *x0 && *y1 > *y0);
}

static region_metrics_t measure_region(const uint8_t *rgba, uint32_t w, uint32_t h,
                                       ig_rect_t rect, float scale, bool light_on_dark) {
    region_metrics_t m;
    memset(&m, 0, sizeof(m));
    int x0 = (int)floorf(rect.x * scale) - 2, y0 = (int)floorf(rect.y * scale) - 2;
    int x1 = (int)ceilf((rect.x + rect.w) * scale) + 2, y1 = (int)ceilf((rect.y + rect.h) * scale) + 2;
    if (!clamp_box(&x0, &y0, &x1, &y1, w, h)) return m;
    const uint8_t *bg = rgba + ((size_t)y0 * (size_t)w + (size_t)x0) * 4u;
    double bg_r = (double)bg[0] / 255.0, bg_g = (double)bg[1] / 255.0, bg_b = (double)bg[2] / 255.0;

    for (int y = y0; y < y1; y++) {
        double row_dens = 0.0;
        for (int x = x0; x < x1; x++) {
            const uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            uint32_t drg = (uint32_t)abs((int)p[0] - (int)p[1]);
            uint32_t dgb = (uint32_t)abs((int)p[1] - (int)p[2]);
            uint32_t drb = (uint32_t)abs((int)p[0] - (int)p[2]);
            uint32_t cm = drg > dgb ? drg : dgb;
            if (drb > cm) cm = drb;
            if (cm > m.max_chroma_lsb) m.max_chroma_lsb = cm;

            double r = (double)p[0] / 255.0;
            double g = (double)p[1] / 255.0;
            double b = (double)p[2] / 255.0;
            double ir = light_on_dark ? fmax(0.0, r - bg_r) : fmax(0.0, bg_r - r);
            double ig = light_on_dark ? fmax(0.0, g - bg_g) : fmax(0.0, bg_g - g);
            double ib = light_on_dark ? fmax(0.0, b - bg_b) : fmax(0.0, bg_b - b);
            double il = 0.2126 * ir + 0.7152 * ig + 0.0722 * ib;
            row_dens += il;
            if (il > 0.04) {
                m.ink_pixels++;
                m.sum_r += ir;
                m.sum_g += ig;
                m.sum_b += ib;
            }
        }
        double mean_row = row_dens / (double)(x1 - x0);
        if (mean_row > m.peak_row_density) m.peak_row_density = mean_row;
    }
    return m;
}

static double measure_x_centroid(const uint8_t *rgba, uint32_t w, uint32_t h,
                                 int x0, int y0, int x1, int y1, bool light_on_dark) {
    if (!clamp_box(&x0, &y0, &x1, &y1, w, h)) return 0.0;
    const uint8_t *bg = rgba + ((size_t)y0 * (size_t)w + (size_t)x0) * 4u;
    double bg_l = (0.2126 * (double)bg[0] + 0.7152 * (double)bg[1] + 0.0722 * (double)bg[2]) / 255.0;
    double wsum = 0.0, xsum = 0.0;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            const uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            double lum = (0.2126 * (double)p[0] + 0.7152 * (double)p[1] + 0.0722 * (double)p[2]) / 255.0;
            double ink = light_on_dark ? fmax(0.0, lum - bg_l) : fmax(0.0, bg_l - lum);
            if (ink > 0.02) {
                wsum += ink;
                xsum += ((double)x + 0.5) * ink;
            }
        }
    }
    return (wsum > 1e-6) ? (xsum / wsum) : 0.0;
}

static uint32_t count_diff_pixels(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h) {
    uint32_t diffs = 0u;
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0u; i < n; i++) {
        const uint8_t *pa = a + i * 4u;
        const uint8_t *pb = b + i * 4u;
        if (pa[0] != pb[0] || pa[1] != pb[1] || pa[2] != pb[2] || pa[3] != pb[3]) {
            diffs++;
        }
    }
    return diffs;
}

/* ==================== 1. Spacing, Layout & Centroid Invariance ==================== */

static void test_spacing_layout_and_centroid_invariance(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    CHECK(ig_wl_backend_init(&be, ctx, true, "test_subpixel_inv"), "init headless backend (invariance)");
    CHECK(ig_theme_subpixel_policy(ctx) == IG_SUBPIXEL_AUTO, "default subpixel policy is IG_SUBPIXEL_AUTO");

    /* Out-of-range clamp */
    ig_theme_set_subpixel_policy(ctx, (ig_subpixel_policy_t)99);
    CHECK(ig_theme_subpixel_policy(ctx) == IG_SUBPIXEL_AUTO, "out-of-range subpixel policy clamps to AUTO");

    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_theme_commit_pending(ctx);

    static const float k_dpis[4] = { 1.0f, 1.25f, 1.5f, 2.0f };
    static const float k_sizes[5] = { 11.0f, 14.0f, 16.0f, 20.0f, 28.0f };
    static const ig_subpixel_policy_t k_pols[4] = {
        IG_SUBPIXEL_AUTO, IG_SUBPIXEL_GRAYSCALE, IG_SUBPIXEL_RGB, IG_SUBPIXEL_BGR
    };
    static const char *k_word = "llltiHMN 0123456789";

    ig_win_t win = ig_win_create(ctx, "Invariance", 520.0f, 200.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_t txt_node = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.25f),
                        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
            .bg_color = neutral_gray(0.063f),
        }) {
            txt_node = IG_TEXT(k_word, &(ig_text_t){
                .role = IG_TYPE_BODY, .wrap = true,
            });
            ig_node_set_fg_color(ctx, txt_node, neutral_gray(0.933f));
        }
    }

    bool meas_exact = true;
    bool rect_exact = true;
    uint64_t total_layout_delta = 0u;

    for (uint32_t di = 0u; di < 4u; di++) {
        float sc = k_dpis[di];
        ig_win_resize(ctx, win, 520.0f, 200.0f, sc);
        be.atlas.measure_dpi_scale = sc;
        ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_GRAYSCALE);
        ig_layout_solve(ctx, win);

        ig_rect_t ref_rect = ig_node_rect(ctx, txt_node);
        ig_vec2_t ref_meas[5];
        for (uint32_t si = 0u; si < 5u; si++) {
            ig_text_meas_opts_t opts = { .weight = 0u, .monospace = false, .wrap = false };
            ref_meas[si] = ig_text_atlas_measure_v1_ex(k_word, strlen(k_word), k_sizes[si], &opts, 480.0f, &be.atlas);
        }

        for (uint32_t pi = 0u; pi < 4u; pi++) {
            uint64_t lp0 = ig_layout_stats(ctx).layout_pass_count;
            ig_theme_set_subpixel_policy(ctx, k_pols[pi]);
            CHECK(ig_theme_subpixel_policy(ctx) == k_pols[pi], "subpixel policy getter reflects setter");
            ig_layout_solve(ctx, win);
            total_layout_delta += (ig_layout_stats(ctx).layout_pass_count - lp0);

            ig_rect_t cur_rect = ig_node_rect(ctx, txt_node);
            if (fabsf(cur_rect.x - ref_rect.x) > 1e-4f || fabsf(cur_rect.y - ref_rect.y) > 1e-4f ||
                fabsf(cur_rect.w - ref_rect.w) > 1e-4f || fabsf(cur_rect.h - ref_rect.h) > 1e-4f) {
                rect_exact = false;
            }
            for (uint32_t si = 0u; si < 5u; si++) {
                ig_text_meas_opts_t opts = { .weight = 0u, .monospace = false, .wrap = false };
                ig_vec2_t mv = ig_text_atlas_measure_v1_ex(k_word, strlen(k_word), k_sizes[si], &opts, 480.0f, &be.atlas);
                if (fabsf(mv.x - ref_meas[si].x) > 1e-4f || fabsf(mv.y - ref_meas[si].y) > 1e-4f) {
                    meas_exact = false;
                }
            }
        }
    }

    CHECK(total_layout_delta == 0u, "policy switches trigger 0 layout passes (IG_DIRTY_PAINT only)");
    CHECK(meas_exact, "0.0000 px drift in measure_text across all DPIs, sizes & policies");
    CHECK(rect_exact, "0.0000 px drift in layout rects across all DPIs & policies");

    /* Rendered per-character horizontal luminance centroids across Grayscale / RGB / BGR at 1.0x & 1.25x */
    static const float k_c_dpis[2] = { 1.0f, 1.25f };
    double max_centroid_err = 0.0;
    uint32_t checked_chars = 0u;

    for (uint32_t di = 0u; di < 2u; di++) {
        float sc = k_c_dpis[di];
        ig_win_resize(ctx, win, 520.0f, 200.0f, sc);
        be.atlas.measure_dpi_scale = sc;
        ig_layout_solve(ctx, win);
        uint32_t pw = (uint32_t)lroundf(520.0f * sc);
        uint32_t ph = (uint32_t)lroundf(200.0f * sc);
        uint8_t *buf_g   = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
        uint8_t *buf_rgb = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
        uint8_t *buf_bgr = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);

        ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_GRAYSCALE);
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_g), "render grayscale centroid specimen");
        ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_RGB);
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_rgb), "render RGB centroid specimen");
        ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_BGR);
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_bgr), "render BGR centroid specimen");

        ig_rect_t tr = ig_node_rect(ctx, txt_node);
        float fpx = ig_tok_font_px(ig_ctx_tokens(ctx), IG_TYPE_BODY);
        uint16_t phys_px = (uint16_t)lroundf(fpx * sc);
        const ig_shaped_run_t *run = ig_text_atlas_shape_run(&be.atlas, 0u, phys_px, k_word, strlen(k_word));
        CHECK(run != NULL && run->glyph_count >= 8u, "shaped centroid run has >= 8 glyphs");
        if (run) {
            float pen = tr.x * sc;
            int y0 = (int)floorf(tr.y * sc) - 2;
            int y1 = (int)ceilf((tr.y + tr.h) * sc) + 2;
            for (uint32_t gi = 0u; gi < run->glyph_count; gi++) {
                float adv = (float)run->glyphs[gi].x_advance / 64.0f;
                int x0 = (int)floorf(pen);
                int x1 = (int)ceilf(pen + adv);
                pen += adv;
                if (x1 - x0 < 3) continue;
                double cg = measure_x_centroid(buf_g, pw, ph, x0, y0, x1, y1, true);
                double cr = measure_x_centroid(buf_rgb, pw, ph, x0, y0, x1, y1, true);
                double cb = measure_x_centroid(buf_bgr, pw, ph, x0, y0, x1, y1, true);
                if (cg > 1.0 && cr > 1.0 && cb > 1.0) {
                    double er = fabs(cr - cg);
                    double eb = fabs(cb - cg);
                    if (er > max_centroid_err) max_centroid_err = er;
                    if (eb > max_centroid_err) max_centroid_err = eb;
                    checked_chars++;
                }
            }
        }
        free(buf_g);
        free(buf_rgb);
        free(buf_bgr);
    }

    printf("  [spacing] checked_glyphs=%u max_centroid_err=%.4f px (budget < 0.15 px)\n",
           checked_chars, max_centroid_err);
    CHECK(checked_chars >= 12u, "measured >= 12 per-glyph horizontal luminance centroids");
    CHECK(max_centroid_err < 0.15, "per-glyph centroids match < 0.15 px across Grayscale / RGB / BGR");

    ig_wl_backend_destroy(&be);
    ig_ctx_destroy(ctx);
}

/* ==================== 2, 3, 4 & 7. OLED Zero-Fringe, 3x LCD Mirror, Arc, Transparent & Roundtrip ==================== */

static void test_oled_lcd_mirror_arc_transparent_and_roundtrip(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    CHECK(ig_wl_backend_init(&be, ctx, true, "test_subpixel_optical"), "init headless backend (optical)");
    printf("  [vk] gpu='%s' has_dual_src_blend=%d\n", be.vk.gpu_name, be.vk.has_dual_src_blend ? 1 : 0);

    ig_win_t win = ig_win_create(ctx, "Optical", 560.0f, 340.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_t body_node = IG_NODE_NULL;
    ig_node_t arc_node  = IG_NODE_NULL;
    ig_node_t bg_box    = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        bg_box = ig_build_box(ctx, &(ig_box_t){
            .dir = IG_DIR_COL, .gap = ig_rem(1.0f), .pad = ig_pad_rem(1.25f),
                        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
            .bg_color = neutral_gray(0.063f),
        });
        IG_INTO(bg_box) {
            body_node = IG_TEXT("Illumination HMN EFG 0123456789 ig_scope_alloc()", &(ig_text_t){
                .role = IG_TYPE_BODY, .wrap = true,
            });
            ig_node_set_fg_color(ctx, body_node, neutral_gray(0.925f));
            arc_node = IG_ARC_TEXT(&(ig_arc_text_t){
                .text = "ROTATED ARC TEXT", .rise_rem = 1.15f,
                .role = IG_TYPE_H3, .fg_color = neutral_gray(0.925f),
            });
        }
    }

    /* Check Dark and Light neutral zero-fringe on OLED/Grayscale & Auto(headless) */
    for (int theme_idx = 0; theme_idx < 2; theme_idx++) {
        bool is_dark = (theme_idx == 0);
        ig_theme_apply_preset(ctx, is_dark ? IG_PRESET_STONEBREAK_DARK : IG_PRESET_STONEBREAK_LIGHT);
        ig_theme_commit_pending(ctx);

        ig_node_set_bg_color(ctx, bg_box, is_dark ? neutral_gray(0.063f) : neutral_gray(0.961f));
        ig_node_set_fg_color(ctx, body_node, is_dark ? neutral_gray(0.925f) : neutral_gray(0.071f));

        ig_layout_solve(ctx, win);
        uint32_t pw = 0u, ph = 0u;
        ig_wl_backend_win_phys_size(&be, win, &pw, &ph);
        uint8_t *buf_auto = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
        uint8_t *buf_gray = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);

        ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_AUTO);
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_auto), "render OLED Auto");
        ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_GRAYSCALE);
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_gray), "render OLED Grayscale");

        ig_rect_t br = ig_node_rect(ctx, body_node);
        region_metrics_t ma = measure_region(buf_auto, pw, ph, br, 1.0f, is_dark);
        region_metrics_t mg = measure_region(buf_gray, pw, ph, br, 1.0f, is_dark);
        CHECK(ma.ink_pixels > 80u && mg.ink_pixels > 80u, "text rasterized non-empty ink pixels");
        CHECK(ma.max_chroma_lsb == 0u, "AUTO on headless/OLED has 0 LSB chroma");
        CHECK(mg.max_chroma_lsb == 0u, "GRAYSCALE has 0 LSB chroma");
        free(buf_auto);
        free(buf_gray);
    }

    /* Dark neutral mode: RGB vs BGR 3x LCD proof + rotated IG_ARC_TEXT 0-LSB proof */
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_theme_commit_pending(ctx);
    {
        ig_node_set_bg_color(ctx, bg_box, neutral_gray(0.063f));
        ig_node_set_fg_color(ctx, body_node, neutral_gray(0.925f));
    }
    ig_layout_solve(ctx, win);
    uint32_t pw = 0u, ph = 0u;
    ig_wl_backend_win_phys_size(&be, win, &pw, &ph);
    uint8_t *buf_rgb = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
    uint8_t *buf_bgr = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);

    ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_RGB);
    CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_rgb), "render IG_SUBPIXEL_RGB");
    ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_BGR);
    CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_bgr), "render IG_SUBPIXEL_BGR");

    ig_rect_t br = ig_node_rect(ctx, body_node);
    ig_rect_t ar = ig_node_rect(ctx, arc_node);
    region_metrics_t m_rgb = measure_region(buf_rgb, pw, ph, br, 1.0f, true);
    region_metrics_t m_bgr = measure_region(buf_bgr, pw, ph, br, 1.0f, true);
    region_metrics_t m_arc = measure_region(buf_rgb, pw, ph, ar, 1.0f, true);

    if (be.vk.has_dual_src_blend) {
        CHECK(m_rgb.max_chroma_lsb > 8u, "RGB LCD produces genuine per-channel subpixel coverage (> 8 LSB)");
        CHECK(m_bgr.max_chroma_lsb > 8u, "BGR LCD produces genuine per-channel subpixel coverage (> 8 LSB)");
        double balance_rgb = fabs(m_rgb.sum_r - m_rgb.sum_b) / fmax(m_rgb.sum_g, 1.0);
        CHECK(balance_rgb < 0.05, "RGB LCD glyph ink totals stay color-balanced (< 5% R vs B delta)");

        /* Exact RGB <-> BGR channel mirror symmetry check */
        int x0 = (int)floorf(br.x), y0 = (int)floorf(br.y);
        int x1 = (int)ceilf(br.x + br.w), y1 = (int)ceilf(br.y + br.h);
        (void)clamp_box(&x0, &y0, &x1, &y1, pw, ph);
        uint32_t max_swap_err = 0u, max_same_diff = 0u;
        for (int y = y0; y < y1; y++) {
            for (int x = x0; x < x1; x++) {
                const uint8_t *pr = buf_rgb + ((size_t)y * (size_t)pw + (size_t)x) * 4u;
                const uint8_t *pb = buf_bgr + ((size_t)y * (size_t)pw + (size_t)x) * 4u;
                uint32_t er = (uint32_t)abs((int)pr[0] - (int)pb[2]);
                uint32_t eg = (uint32_t)abs((int)pr[1] - (int)pb[1]);
                uint32_t eb = (uint32_t)abs((int)pr[2] - (int)pb[0]);
                if (er > max_swap_err) max_swap_err = er;
                if (eg > max_swap_err) max_swap_err = eg;
                if (eb > max_swap_err) max_swap_err = eb;
                uint32_t sd = (uint32_t)abs((int)pr[0] - (int)pb[0]);
                if (sd > max_same_diff) max_same_diff = sd;
            }
        }
        printf("  [lcd] rgb_chroma=%u bgr_chroma=%u balance=%.4f swap_err=%u same_diff=%u arc_chroma=%u\n",
               m_rgb.max_chroma_lsb, m_bgr.max_chroma_lsb, balance_rgb,
               max_swap_err, max_same_diff, m_arc.max_chroma_lsb);
        CHECK(max_swap_err <= 2u, "RGB and BGR are exact R<->B mirrors (<= 2 LSB)");
        CHECK(max_same_diff > 8u, "RGB.R and BGR.R genuinely differ on fractional stems (> 8 LSB)");
    }
    CHECK(m_arc.ink_pixels > 40u, "IG_ARC_TEXT rasterized inside RGB window");
    CHECK(m_arc.max_chroma_lsb == 0u, "rotated IG_ARC_TEXT stays 0 LSB grayscale inside IG_SUBPIXEL_RGB window");

    /* 27" 4K HiDPI (scale = 2.0) AUTO forces 0 LSB grayscale even when output_subpixel == 1 (RGB) */
    {
        be.wins[0].vk_surf.output_subpixel = 1u;
        ig_win_resize(ctx, win, 560.0f, 340.0f, 2.0f);
        ig_layout_solve(ctx, win);
        uint32_t pw2 = 1120u, ph2 = 680u;
        uint8_t *buf_2x = (uint8_t *)calloc((size_t)pw2 * (size_t)ph2, 4u);
        ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_AUTO);
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_2x), "render 2.0x HiDPI AUTO");
        region_metrics_t m2x = measure_region(buf_2x, pw2, ph2, ig_node_rect(ctx, body_node), 2.0f, true);
        CHECK(m2x.max_chroma_lsb == 0u, "2.0x HiDPI AUTO resolves to 0 LSB grayscale even on RGB output");
        free(buf_2x);
        be.wins[0].vk_surf.output_subpixel = 0u;
        ig_win_resize(ctx, win, 560.0f, 340.0f, 1.0f);
        ig_layout_solve(ctx, win);
    }

    /* Transparent surface fringe guard: surf.transparent = true -> 0 LSB even under RGB */
    {
        CHECK(ig_wl_win_set_transparent(&be, win, true), "enable transparent window");
        ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_RGB);
        uint8_t *buf_tr = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, buf_tr), "render transparent under RGB");
        region_metrics_t m_tr = measure_region(buf_tr, pw, ph, ig_node_rect(ctx, body_node), 1.0f, true);
        CHECK(m_tr.ink_pixels > 80u, "transparent surface text rasterized");
        CHECK(m_tr.max_chroma_lsb == 0u, "transparent surface forces 0 LSB grayscale under IG_SUBPIXEL_RGB");
        free(buf_tr);
        CHECK(ig_wl_win_set_transparent(&be, win, false), "restore opaque window");
    }

    /* Dark -> Light -> Dark roundtrip idempotency across all 4 policies */
    static const ig_subpixel_policy_t k_pols[4] = {
        IG_SUBPIXEL_AUTO, IG_SUBPIXEL_GRAYSCALE, IG_SUBPIXEL_RGB, IG_SUBPIXEL_BGR
    };
    uint8_t *rt_a = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
    uint8_t *rt_b = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
    for (uint32_t pi = 0u; pi < 4u; pi++) {
        ig_theme_set_subpixel_policy(ctx, k_pols[pi]);
        ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
        ig_theme_commit_pending(ctx);
        ig_wl_backend_render_win(&be, win, true, NULL, rt_a);

        ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_LIGHT);
        ig_theme_commit_pending(ctx);
        ig_wl_backend_render_win(&be, win, true, NULL, rt_b);

        ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
        ig_theme_commit_pending(ctx);
        ig_wl_backend_render_win(&be, win, true, NULL, rt_b);

        CHECK(count_diff_pixels(rt_a, rt_b, pw, ph) == 0u,
              "Dark->Light->Dark roundtrip has 0 diff pixels across subpixel policy");
    }

    free(rt_a);
    free(rt_b);
    free(buf_rgb);
    free(buf_bgr);
    ig_wl_backend_destroy(&be);
    ig_ctx_destroy(ctx);
}

/* ==================== 5. Translated Layer Screen-Pixel Snapping Proof ==================== */

static void test_translated_layer_snapping(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    CHECK(ig_wl_backend_init(&be, ctx, true, "test_subpixel_snap"), "init headless backend (layer snap)");
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_theme_commit_pending(ctx);
    ig_theme_set_subpixel_policy(ctx, IG_SUBPIXEL_GRAYSCALE);

    float scale = 1.25f;
    ig_win_t win = ig_win_create(ctx, "Layer Snap", 440.0f, 180.0f, scale);
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_t layer_a = IG_NODE_NULL, txt_a = IG_NODE_NULL;
    ig_node_t layer_b = IG_NODE_NULL, txt_b = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .gap = ig_rem(1.0f), .pad = ig_pad_rem(1.25f),
                        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
            .bg_color = neutral_gray(0.063f),
        }) {
            layer_a = ig_build_box(ctx, &(ig_box_t){ .dir = IG_DIR_ROW });
            IG_INTO(layer_a) {
                txt_a = IG_TEXT("HHHHH EEEEE FFFFF ZZZZZ", &(ig_text_t){
                    .role = IG_TYPE_BODY, .wrap = true,
                });
                ig_node_set_fg_color(ctx, txt_a, neutral_gray(0.941f));
            }
            layer_b = ig_build_box(ctx, &(ig_box_t){ .dir = IG_DIR_ROW });
            IG_INTO(layer_b) {
                txt_b = IG_TEXT("HHHHH EEEEE FFFFF ZZZZZ", &(ig_text_t){
                    .role = IG_TYPE_BODY, .wrap = true,
                });
                ig_node_set_fg_color(ctx, txt_b, neutral_gray(0.941f));
            }
        }
    }

    /* Translate layer_b by ty = 0.4f logical px at 1.25x DPI => +0.50 physical px! */
    ig_affine2d_t tf_half = ig_affine_identity();
    tf_half.tx = 0.4f;
    tf_half.ty = 0.4f;
    ig_node_set_transform(ctx, layer_b, tf_half);
    (void)layer_a;

    ig_layout_solve(ctx, win);
    uint32_t pw = 0u, ph = 0u;
    ig_wl_backend_win_phys_size(&be, win, &pw, &ph);
    uint8_t *rgba = (uint8_t *)calloc((size_t)pw * (size_t)ph, 4u);
    CHECK(ig_wl_backend_render_win(&be, win, true, NULL, rgba), "render translated layer snap specimen");

    ig_rect_t ra = ig_node_rect(ctx, txt_a);
    ig_rect_t rb = ig_node_rect(ctx, txt_b);
    rb.x += 0.4f;
    rb.y += 0.4f;
    region_metrics_t ma = measure_region(rgba, pw, ph, ra, scale, true);
    region_metrics_t mb = measure_region(rgba, pw, ph, rb, scale, true);
    double rel_diff = fabs(ma.peak_row_density - mb.peak_row_density) / fmax(ma.peak_row_density, 1e-6);
    printf("  [layer-snap] untranslated_peak=%.4f translated_halfpx_peak=%.4f rel_diff=%.4f\n",
           ma.peak_row_density, mb.peak_row_density, rel_diff);
    CHECK(ma.peak_row_density > 0.15, "untranslated horizontal stems have strong peak row contrast");
    CHECK(rel_diff < 0.03, "fractional +0.50 phys px layer matches untranslated peak horizontal-stem contrast (< 3%)");

    free(rgba);
    ig_wl_backend_destroy(&be);
    ig_ctx_destroy(ctx);
}

/* ==================== 6. Wayland Per-Output & Per-Window Auto-Switch Proof ==================== */

static void test_wayland_output_subpixel_policy(void) {
    ig_wl_output_info_t o;
    memset(&o, 0, sizeof(o));
    o.active = true;
    o.width = 2560;
    o.height = 1440;
    o.phys_width_mm = 597;
    o.phys_height_mm = 336;
    o.subpixel = WL_OUTPUT_SUBPIXEL_HORIZONTAL_RGB;
    o.transform = WL_OUTPUT_TRANSFORM_NORMAL;
    snprintf(o.description, sizeof(o.description), "Dell U2723QE IPS");
    CHECK(ig_wl_output_resolve_subpixel(&o) == 1u, "(a) 27\" 1440p HORIZONTAL_RGB (109 PPI) -> RGB (1)");

    o.transform = WL_OUTPUT_TRANSFORM_180;
    CHECK(ig_wl_output_resolve_subpixel(&o) == 2u, "(b) HORIZONTAL_RGB + TRANSFORM_180 -> BGR (2)");

    o.transform = WL_OUTPUT_TRANSFORM_90;
    CHECK(ig_wl_output_resolve_subpixel(&o) == 0u, "(c) HORIZONTAL_RGB + TRANSFORM_90 -> GRAYSCALE (0)");

    o.transform = WL_OUTPUT_TRANSFORM_NORMAL;
    o.subpixel = WL_OUTPUT_SUBPIXEL_NONE;
    CHECK(ig_wl_output_resolve_subpixel(&o) == 0u, "(d) WL_OUTPUT_SUBPIXEL_NONE (OLED) -> GRAYSCALE (0)");

    o.subpixel = WL_OUTPUT_SUBPIXEL_HORIZONTAL_RGB;
    snprintf(o.description, sizeof(o.description), "MSI MPG271QX OLED");
    CHECK(ig_wl_output_resolve_subpixel(&o) == 0u, "(e) misreported HORIZONTAL_RGB with OLED description -> GRAYSCALE (0)");

    /* Retina >= 175 PPI guard */
    snprintf(o.description, sizeof(o.description), "Apple Studio Display IPS");
    o.width = 5120;
    o.height = 2880;
    o.phys_width_mm = 597;
    o.phys_height_mm = 336;
    CHECK(ig_wl_output_resolve_subpixel(&o) == 0u, "(f) >= 175 PPI HiDPI panel -> GRAYSCALE (0)");

    /* Multi-monitor window straddle (OLED slot 0 + LCD slot 1) */
    ig_wl_backend_t be;
    memset(&be, 0, sizeof(be));
    be.outputs[0] = (ig_wl_output_info_t){
        .active = true, .width = 2560, .height = 1440, .phys_width_mm = 597,
        .subpixel = WL_OUTPUT_SUBPIXEL_NONE, .transform = WL_OUTPUT_TRANSFORM_NORMAL,
    };
    snprintf(be.outputs[0].description, sizeof(be.outputs[0].description), "LG 27GR95QE OLED");
    be.outputs[1] = (ig_wl_output_info_t){
        .active = true, .width = 2560, .height = 1440, .phys_width_mm = 597,
        .subpixel = WL_OUTPUT_SUBPIXEL_HORIZONTAL_RGB, .transform = WL_OUTPUT_TRANSFORM_NORMAL,
    };
    snprintf(be.outputs[1].description, sizeof(be.outputs[1].description), "Dell U2723 IPS");

    ig_wl_win_t w;
    memset(&w, 0, sizeof(w));
    w.active = true;
    w.transparent = false;
    w.entered_output_mask = 0x3u; /* straddling OLED + LCD */
    CHECK(ig_wl_win_resolve_subpixel(&be, &w) == 0u, "(g1) window straddling OLED + LCD -> GRAYSCALE (0)");

    w.entered_output_mask = 0x2u; /* left OLED, solely on LCD */
    CHECK(ig_wl_win_resolve_subpixel(&be, &w) == 1u, "(g2) window solely on LCD after leaving OLED -> RGB (1)");

    w.transparent = true;
    CHECK(ig_wl_win_resolve_subpixel(&be, &w) == 0u, "(g3) transparent window on LCD -> GRAYSCALE (0)");
}

static void test_spv_nodual_delta_bit_exact(void) {
    /* Verify ui_sdf_nodual.frag.spv delta patch is < 1 KB and reconstructs glslc output bit-for-bit */
    CHECK(sizeof(k_ui_sdf_nodual_frag_spv_delta_z) < 1024u,
          "spv_delta: ui_sdf_nodual delta payload is < 1 KB (.rodata)");

    FILE *fp = fopen("build/shaders/ui_sdf_nodual.frag.spv", "rb");
    CHECK(fp != NULL, "spv_delta: build/shaders/ui_sdf_nodual.frag.spv exists");
    if (!fp) return;
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    rewind(fp);
    CHECK(fsz == (long)k_ui_sdf_nodual_frag_spv_raw_size,
          "spv_delta: raw target size matches build/shaders/ui_sdf_nodual.frag.spv");

    uint8_t *expected = (uint8_t *)malloc((size_t)fsz);
    uint8_t *base_raw = (uint8_t *)malloc(k_ui_sdf_frag_spv_raw_size);
    uint8_t *patch    = (uint8_t *)malloc(k_ui_sdf_nodual_frag_spv_delta_raw_size);
    uint32_t base_nw  = k_ui_sdf_frag_spv_raw_size / 4u;
    uint32_t out_nw   = k_ui_sdf_nodual_frag_spv_raw_size / 4u;
    uint32_t *base_w  = (uint32_t *)malloc((size_t)base_nw * sizeof(uint32_t));
    uint32_t *out_w   = (uint32_t *)malloc((size_t)out_nw * sizeof(uint32_t));
    uint8_t  *out_b   = (uint8_t *)malloc(k_ui_sdf_nodual_frag_spv_raw_size);

    size_t rd = expected ? fread(expected, 1u, (size_t)fsz, fp) : 0u;
    fclose(fp);

    size_t base_len = 0u, patch_len = 0u;
    bool inf_ok = expected && base_raw && patch && base_w && out_w && out_b && rd == (size_t)fsz &&
                  ig_minipng_inflate_raw(k_ui_sdf_frag_spv_z, sizeof(k_ui_sdf_frag_spv_z),
                                         base_raw, k_ui_sdf_frag_spv_raw_size, &base_len) &&
                  base_len == k_ui_sdf_frag_spv_raw_size &&
                  ig_minipng_inflate_raw(k_ui_sdf_nodual_frag_spv_delta_z,
                                         sizeof(k_ui_sdf_nodual_frag_spv_delta_z),
                                         patch, k_ui_sdf_nodual_frag_spv_delta_raw_size, &patch_len) &&
                  patch_len == k_ui_sdf_nodual_frag_spv_delta_raw_size;
    CHECK(inf_ok, "spv_delta: inflate base ui_sdf.frag.spv and delta patch cleanly");
    if (inf_ok) {
        for (uint32_t i = 0u; i < base_nw; i++) {
            base_w[i] = ig_spv_rd_u32_le(base_raw + (size_t)i * 4u);
        }
        bool applied = ig_spv_apply_delta(base_w, base_nw, patch, patch_len, out_w, out_nw);
        CHECK(applied, "spv_delta: ig_spv_apply_delta succeeds");
        if (applied) {
            for (uint32_t i = 0u; i < out_nw; i++) {
                out_b[(size_t)i * 4u + 0u] = (uint8_t)(out_w[i] & 0xFFu);
                out_b[(size_t)i * 4u + 1u] = (uint8_t)((out_w[i] >> 8) & 0xFFu);
                out_b[(size_t)i * 4u + 2u] = (uint8_t)((out_w[i] >> 16) & 0xFFu);
                out_b[(size_t)i * 4u + 3u] = (uint8_t)((out_w[i] >> 24) & 0xFFu);
            }
            CHECK(memcmp(out_b, expected, k_ui_sdf_nodual_frag_spv_raw_size) == 0,
                  "spv_delta: reconstructed ui_sdf_nodual.frag.spv matches glslc output byte-for-byte");
        }
    }
    free(out_b);
    free(out_w);
    free(base_w);
    free(patch);
    free(base_raw);
    free(expected);
}

int main(void) {
    printf("=== Igni v0.5.0-M3 Item 15: Spacing-Locked Text & Per-Monitor Subpixel Suite ===\n");
    test_spacing_layout_and_centroid_invariance();
    test_oled_lcd_mirror_arc_transparent_and_roundtrip();
    test_translated_layer_snapping();
    test_wayland_output_subpixel_policy();
    test_spv_nodual_delta_bit_exact();
    printf("Result: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
