/*
 * tests/test_v5_m3_oled_text.c — Igni v0.5.0-M3 Item 15
 * Quantitative & Visual Regression Suite for Native & OLED Text Clarity:
 *   1. Exact Layout & Advance Invariance (0.0000 px drift, layout_passes_delta == 0)
 *   2. Zero OLED Chroma Fringing (0 LSB max |R-G|, |G-B|, |R-B| on neutral text)
 *   3. Quantitative 1.0x / 1.25x Stem Acuity Proof (SOFT_EDITORIAL < BALANCED < CRISP_STEMS)
 *      and HiDPI 2.0x convergence (BALANCED == SOFT_EDITORIAL within <= 1 LSB)
 *   4. Dark -> Light -> Dark Roundtrip Idempotency (0 diff pixels across all 3 presets)
 */
#define _POSIX_C_SOURCE 200809L

#include <igni/igni.h>
#include <igni/backends/vulkan/ig_text_atlas.h>
#include <igni/backends/wayland/ig_wayland.h>
#include "../tools/ig_minipng.h"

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

static const char *k_sample_text = "Il1|HMN EFG 0123456789 (ig_scope_alloc)";
static const char *k_sample_body = "Pure ISO C11 optical stem alignment on 1.0x and 1.25x desktop OLED panels.";

static const char *clarity_slug(ig_text_clarity_t m) {
    switch (m) {
        case IG_TEXT_CLARITY_CRISP_STEMS:    return "crisp";
        case IG_TEXT_CLARITY_SOFT_EDITORIAL: return "soft";
        case IG_TEXT_CLARITY_BALANCED:
        default:                             return "balanced";
    }
}

typedef struct {
    uint32_t max_chroma_lsb;
    uint32_t ink_pixels;
    double   mean_ink_density;
    double   p75_ink_density;
    double   horiz_grad_sum;
    uint32_t clipped_edge_px;
} text_acuity_metrics_t;

static int cmp_double_asc(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da < db) ? -1 : ((da > db) ? 1 : 0);
}

static text_acuity_metrics_t measure_text_region(const uint8_t *rgba, uint32_t w, uint32_t h,
                                                 ig_rect_t rect, float scale, bool light_on_dark) {
    text_acuity_metrics_t m;
    memset(&m, 0, sizeof(m));

    int x0 = (int)floorf(rect.x * scale) - 2;
    int y0 = (int)floorf(rect.y * scale) - 2;
    int x1 = (int)ceilf((rect.x + rect.w) * scale) + 2;
    int y1 = (int)ceilf((rect.y + rect.h) * scale) + 2;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)w) x1 = (int)w;
    if (y1 > (int)h) y1 = (int)h;
    if (x1 <= x0 || y1 <= y0) return m;

    size_t max_px = (size_t)(x1 - x0) * (size_t)(y1 - y0);
    double *ink_vals = (double *)malloc(max_px * sizeof(double));
    size_t ink_n = 0u;
    double ink_sum = 0.0;

    for (int y = y0; y < y1; y++) {
        double prev_l = -1.0;
        for (int x = x0; x < x1; x++) {
            const uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            uint32_t drg = (uint32_t)abs((int)p[0] - (int)p[1]);
            uint32_t dgb = (uint32_t)abs((int)p[1] - (int)p[2]);
            uint32_t drb = (uint32_t)abs((int)p[0] - (int)p[2]);
            uint32_t cm = drg > dgb ? drg : dgb;
            if (drb > cm) cm = drb;
            if (cm > m.max_chroma_lsb) m.max_chroma_lsb = cm;

            double lum = (0.2126 * (double)p[0] + 0.7152 * (double)p[1] + 0.0722 * (double)p[2]) / 255.0;
            double dens = light_on_dark ? lum : (1.0 - lum);
            if (dens > 0.04) {
                ink_sum += dens;
                if (ink_vals) ink_vals[ink_n++] = dens;
                if (x == x0 || x == x1 - 1 || y == y0 || y == y1 - 1) {
                    m.clipped_edge_px++;
                }
            }
            if (prev_l >= 0.0) {
                m.horiz_grad_sum += fabs(lum - prev_l);
            }
            prev_l = lum;
        }
    }

    m.ink_pixels = (uint32_t)ink_n;
    if (ink_n > 0u) {
        m.mean_ink_density = ink_sum / (double)ink_n;
        if (ink_vals) {
            qsort(ink_vals, ink_n, sizeof(double), cmp_double_asc);
            m.p75_ink_density = ink_vals[(ink_n * 3u) / 4u];
        }
    }
    free(ink_vals);
    return m;
}

static uint32_t count_diff_pixels(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h,
                                  uint32_t *out_max_delta) {
    uint32_t diffs = 0u;
    uint32_t max_d = 0u;
    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0u; i < n; i++) {
        uint32_t dr = (uint32_t)abs((int)a[i * 4u + 0u] - (int)b[i * 4u + 0u]);
        uint32_t dg = (uint32_t)abs((int)a[i * 4u + 1u] - (int)b[i * 4u + 1u]);
        uint32_t db = (uint32_t)abs((int)a[i * 4u + 2u] - (int)b[i * 4u + 2u]);
        uint32_t md = dr > dg ? dr : dg;
        if (db > md) md = db;
        if (md > max_d) max_d = md;
        if (md > 0u) diffs++;
    }
    if (out_max_delta) *out_max_delta = max_d;
    return diffs;
}

static bool write_stacked_comparison(const char *path, const uint8_t *imgs[3],
                                     uint32_t w, uint32_t h, uint32_t crop_y0, uint32_t crop_h,
                                     uint32_t zoom) {
    if (crop_y0 >= h) return false;
    if (crop_y0 + crop_h > h) crop_h = h - crop_y0;
    uint32_t sep = 2u * zoom;
    uint32_t out_w = w * zoom;
    uint32_t out_h = crop_h * zoom * 3u + sep * 2u;
    uint8_t *out = (uint8_t *)malloc((size_t)out_w * (size_t)out_h * 4u);
    if (!out) return false;
    /* Cyan divider bar between stacked bands (Soft -> Balanced -> Crisp) */
    for (size_t i = 0u; i < (size_t)out_w * (size_t)out_h; i++) {
        out[i * 4u + 0u] = 0u;
        out[i * 4u + 1u] = 163u;
        out[i * 4u + 2u] = 217u;
        out[i * 4u + 3u] = 255u;
    }
    for (uint32_t band = 0u; band < 3u; band++) {
        uint32_t dst_y_base = band * (crop_h * zoom + sep);
        const uint8_t *src = imgs[band];
        for (uint32_t y = 0u; y < crop_h; y++) {
            for (uint32_t x = 0u; x < w; x++) {
                const uint8_t *sp = src + ((size_t)(crop_y0 + y) * (size_t)w + (size_t)x) * 4u;
                for (uint32_t zy = 0u; zy < zoom; zy++) {
                    for (uint32_t zx = 0u; zx < zoom; zx++) {
                        uint8_t *dp = out + ((size_t)(dst_y_base + y * zoom + zy) * (size_t)out_w +
                                             (size_t)(x * zoom + zx)) * 4u;
                        dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = 255u;
                    }
                }
            }
        }
    }
    bool ok = ig_minipng_write_rgba(path, out, out_w, out_h);
    free(out);
    return ok;
}

/* ==================== 1. Exact Layout & Advance Invariance ==================== */

static void test_layout_and_advance_invariance(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    ig_text_atlas_t *atlas = &be->atlas;
    CHECK(atlas->ft != NULL, "headless backend exposes real FreeType+HarfBuzz atlas");
    if (!atlas->ft) return;

    /* Verify grid_fit_stems=true vs false hash to distinct atlas entries with 0 wipes */
    uint32_t gen0 = atlas->reset_gen;
    FT_Face face = atlas->faces[IG_ATLAS_SANS_REGULAR];
    FT_UInt gi_H = FT_Get_Char_Index(face, 'H');
    FT_UInt gi_m = FT_Get_Char_Index(face, 'm');
    CHECK(gi_H != 0u && gi_m != 0u, "resolved 'H' and 'm' glyph indices");
    const ig_atlas_glyph_t *g_soft = ig_text_atlas_get_ex(atlas, IG_ATLAS_SANS_REGULAR, 14u, gi_H, 0u, false);
    const ig_atlas_glyph_t *g_fit  = ig_text_atlas_get_ex(atlas, IG_ATLAS_SANS_REGULAR, 14u, gi_H, 0u, true);
    const ig_atlas_glyph_t *g_soft2 = ig_text_atlas_get_ex(atlas, IG_ATLAS_SANS_REGULAR, 14u, gi_H, 0u, false);
    const ig_atlas_glyph_t *g_fit2  = ig_text_atlas_get_ex(atlas, IG_ATLAS_SANS_REGULAR, 14u, gi_H, 0u, true);
    CHECK(g_soft && g_fit && g_soft != g_fit,
          "grid_fit_stems=false and true occupy distinct cached atlas entries");
    CHECK(g_soft == g_soft2 && g_fit == g_fit2 && !g_soft->grid_fit_stems && g_fit->grid_fit_stems,
          "re-querying clarity presets hits distinct cached glyphs cleanly");
    CHECK(atlas->reset_gen == gen0, "caching grid-fit variants triggers 0 atlas wipes");

    /* Exact advance & layout invariance across 1.0x, 1.25x, 1.5x, 2.0x and 11..28px */
    static const float k_dpis[4]  = { 1.0f, 1.25f, 1.5f, 2.0f };
    static const float k_sizes[6] = { 11.0f, 13.0f, 14.0f, 16.0f, 20.0f, 28.0f };
    static const ig_text_clarity_t k_modes[3] = {
        IG_TEXT_CLARITY_BALANCED, IG_TEXT_CLARITY_CRISP_STEMS, IG_TEXT_CLARITY_SOFT_EDITORIAL
    };

    ig_win_t win = ig_win_create(ctx, "Clarity Invariance", 640.0f, 400.0f, 1.0f);
    ig_node_t n_sans = IG_NODE_NULL, n_mono = IG_NODE_NULL, n_wrap = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f), .w = ig_pct(100.0f) }) {
            n_sans = IG_TEXT(k_sample_text, &(ig_text_t){ .role = IG_TYPE_BODY });
            n_mono = IG_TEXT(k_sample_text, &(ig_text_t){ .role = IG_TYPE_CODE });
            n_wrap = IG_TEXT(k_sample_body, &(ig_text_t){ .role = IG_TYPE_BODY, .wrap = true });
        }
    }

    bool meas_exact = true;
    bool rect_exact = true;
    uint64_t total_layout_delta = 0u;
    for (uint32_t di = 0u; di < 4u; di++) {
        float sc = k_dpis[di];
        atlas->measure_dpi_scale = sc;
        ig_win_resize(ctx, win, 640.0f, 400.0f, sc);
        ig_theme_set_text_clarity(ctx, IG_TEXT_CLARITY_BALANCED);
        ig_layout_solve(ctx, win);

        ig_rect_t base_r[3] = {
            ig_node_rect(ctx, n_sans),
            ig_node_rect(ctx, n_mono),
            ig_node_rect(ctx, n_wrap),
        };
        ig_vec2_t base_m[6][2];
        for (uint32_t si = 0u; si < 6u; si++) {
            ig_text_meas_opts_t o0 = { .monospace = false, .wrap = false };
            ig_text_meas_opts_t o1 = { .monospace = true,  .wrap = false };
            base_m[si][0] = ig_text_atlas_measure_v1_ex(k_sample_text, strlen(k_sample_text), k_sizes[si], &o0, 1e6f, atlas);
            base_m[si][1] = ig_text_atlas_measure_v1_ex(k_sample_text, strlen(k_sample_text), k_sizes[si], &o1, 1e6f, atlas);
        }

        uint64_t lp_before = ig_layout_stats(ctx).layout_pass_count;
        for (uint32_t mi = 0u; mi < 3u; mi++) {
            ig_theme_set_text_clarity(ctx, k_modes[mi]);
            CHECK(ig_theme_text_clarity(ctx) == k_modes[mi], "ig_theme_text_clarity reflects setter");
            /* Paint-only change: ig_layout_solve must return false (0 layout passes!) */
            bool solved = ig_layout_solve(ctx, win);
            if (solved) total_layout_delta++;
            ig_rect_t cur_r[3] = {
                ig_node_rect(ctx, n_sans),
                ig_node_rect(ctx, n_mono),
                ig_node_rect(ctx, n_wrap),
            };
            for (int k = 0; k < 3; k++) {
                if (fabsf(cur_r[k].x - base_r[k].x) > 0.0f ||
                    fabsf(cur_r[k].y - base_r[k].y) > 0.0f ||
                    fabsf(cur_r[k].w - base_r[k].w) > 0.0f ||
                    fabsf(cur_r[k].h - base_r[k].h) > 0.0f) {
                    rect_exact = false;
                }
            }
            for (uint32_t si = 0u; si < 6u; si++) {
                ig_text_meas_opts_t o0 = { .monospace = false, .wrap = false };
                ig_text_meas_opts_t o1 = { .monospace = true,  .wrap = false };
                ig_vec2_t m0 = ig_text_atlas_measure_v1_ex(k_sample_text, strlen(k_sample_text), k_sizes[si], &o0, 1e6f, atlas);
                ig_vec2_t m1 = ig_text_atlas_measure_v1_ex(k_sample_text, strlen(k_sample_text), k_sizes[si], &o1, 1e6f, atlas);
                if (m0.x != base_m[si][0].x || m0.y != base_m[si][0].y ||
                    m1.x != base_m[si][1].x || m1.y != base_m[si][1].y) {
                    meas_exact = false;
                }
            }
        }
        uint64_t lp_after = ig_layout_stats(ctx).layout_pass_count;
        total_layout_delta += (lp_after - lp_before);
    }

    CHECK(meas_exact, "0.0000 px drift on ig_text_atlas_measure_v1_ex across all DPIs, sizes & clarity presets");
    CHECK(rect_exact, "0.0000 px drift on ig_layout_solve node rects across all DPIs & clarity presets");
    CHECK(total_layout_delta == 0u, "switching ig_theme_set_text_clarity triggers 0 layout passes (IG_DIRTY_PAINT only)");

    ig_theme_set_text_clarity(ctx, IG_TEXT_CLARITY_BALANCED);
    ig_win_destroy(ctx, win);
}

/* ==================== 2 & 3. Zero Chroma + Quantitative Stem Acuity + Visual Crops ==================== */

static void run_acuity_suite(ig_wl_backend_t *be, ig_ctx_t *ctx, float scale, bool light_on_dark,
                             const char *tag) {
    const float log_w = 560.0f;
    const float log_h = 160.0f;
    const uint32_t phys_w = (uint32_t)lroundf(log_w * scale);
    const uint32_t phys_h = (uint32_t)lroundf(log_h * scale);

    ig_theme_set_base_font(ctx, 14.0f);
    ig_theme_set_zoom(ctx, 1.0f);
    ig_theme_set_dark(ctx, light_on_dark);

    ig_win_t win = ig_win_create(ctx, "OLED Clarity Specimen", log_w, log_h, scale);
    CHECK(!ig_win_is_null(win), "create OLED clarity specimen window");

    ig_rgba_t bg = light_on_dark ? ig_rgba(0.0f, 0.0f, 0.0f, 1.0f) : ig_rgba(1.0f, 1.0f, 1.0f, 1.0f);
    ig_rgba_t fg = light_on_dark ? ig_rgba(1.0f, 1.0f, 1.0f, 1.0f) : ig_rgba(0.0f, 0.0f, 0.0f, 1.0f);

    ig_node_t n_body = IG_NODE_NULL, n_code = IG_NODE_NULL, n_small = IG_NODE_NULL, n_h1 = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_xy_rem(1.0f, 0.75f), .gap = ig_rem(0.45f) },
            .style  = { .bg_color = bg },
        }) {
            n_body  = IG_TEXT(k_sample_text, &(ig_text_t){ .role = IG_TYPE_BODY,  .fg_color = fg });
            n_code  = IG_TEXT(k_sample_text, &(ig_text_t){ .role = IG_TYPE_CODE,  .fg_color = fg });
            n_small = IG_TEXT(k_sample_body, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_color = fg });
            n_h1    = IG_TEXT("Display H1 26px", &(ig_text_t){ .role = IG_TYPE_H1, .fg_color = fg });
        }
    }
    ig_layout_solve(ctx, win);

    static const ig_text_clarity_t k_order[3] = {
        IG_TEXT_CLARITY_SOFT_EDITORIAL,
        IG_TEXT_CLARITY_BALANCED,
        IG_TEXT_CLARITY_CRISP_STEMS,
    };
    uint8_t *decoded[3] = { NULL, NULL, NULL };
    text_acuity_metrics_t met_body[3];
    text_acuity_metrics_t met_code[3];
    ig_rect_t r_body = ig_node_rect(ctx, n_body);
    ig_rect_t r_code = ig_node_rect(ctx, n_code);
    (void)n_small;
    (void)n_h1;

    for (int i = 0; i < 3; i++) {
        ig_theme_set_text_clarity(ctx, k_order[i]);
        char path[256];
        snprintf(path, sizeof(path), "/tmp/oled_clarity_ab/%s_%s.png", tag, clarity_slug(k_order[i]));
        CHECK(ig_wl_backend_render_win(be, win, true, path, NULL), "headless render clarity PNG");
        uint32_t rw = 0u, rh = 0u;
        CHECK(ig_minipng_read_rgba(path, &rw, &rh, &decoded[i]) && rw == phys_w && rh == phys_h,
              "decode rendered PNG via ig_minipng_read_rgba");
        if (decoded[i]) {
            /* Assert 0 LSB chroma fringing across the ENTIRE neutral framebuffer */
            uint32_t max_c = 0u;
            size_t npx = (size_t)rw * (size_t)rh;
            for (size_t k = 0u; k < npx; k++) {
                const uint8_t *p = decoded[i] + k * 4u;
                uint32_t drg = (uint32_t)abs((int)p[0] - (int)p[1]);
                uint32_t dgb = (uint32_t)abs((int)p[1] - (int)p[2]);
                uint32_t drb = (uint32_t)abs((int)p[0] - (int)p[2]);
                uint32_t cm = drg > dgb ? drg : dgb;
                if (drb > cm) cm = drb;
                if (cm > max_c) max_c = cm;
            }
            CHECK(max_c == 0u, "0 LSB OLED chroma fringing (R == G == B on every neutral pixel)");
            met_body[i] = measure_text_region(decoded[i], rw, rh, r_body, scale, light_on_dark);
            met_code[i] = measure_text_region(decoded[i], rw, rh, r_code, scale, light_on_dark);
            CHECK(met_body[i].ink_pixels > 50u && met_code[i].ink_pixels > 50u,
                  "rendered text glyphs contain non-trivial ink coverage");
            CHECK(met_body[i].clipped_edge_px == 0u && met_code[i].clipped_edge_px == 0u,
                  "rendered glyphs do not clip padded bounding box");
        }
    }

    printf("  [%s scale=%.2f %s]\n", tag, (double)scale, light_on_dark ? "Dark" : "Light");
    for (int i = 0; i < 3; i++) {
        printf("    %-8s body: p75=%.4f mean=%.4f hgrad=%.1f chroma=%u | code: p75=%.4f mean=%.4f hgrad=%.1f\n",
               clarity_slug(k_order[i]),
               met_body[i].p75_ink_density, met_body[i].mean_ink_density, met_body[i].horiz_grad_sum,
               met_body[i].max_chroma_lsb,
               met_code[i].p75_ink_density, met_code[i].mean_ink_density, met_code[i].horiz_grad_sum);
    }

    if (decoded[0] && decoded[1] && decoded[2]) {
        uint32_t md_sb = 0u, md_bc = 0u, md_sc = 0u;
        uint32_t diff_sb = count_diff_pixels(decoded[0], decoded[1], phys_w, phys_h, &md_sb);
        uint32_t diff_bc = count_diff_pixels(decoded[1], decoded[2], phys_w, phys_h, &md_bc);
        uint32_t diff_sc = count_diff_pixels(decoded[0], decoded[2], phys_w, phys_h, &md_sc);
        printf("    diffs: soft<->bal=%u (max=%u), bal<->crisp=%u (max=%u), soft<->crisp=%u (max=%u)\n",
               diff_sb, md_sb, diff_bc, md_bc, diff_sc, md_sc);

        if (scale <= 1.375f) {
            CHECK(diff_sb > 50u && diff_bc > 50u && diff_sc > 50u,
                  "SOFT_EDITORIAL, BALANCED, and CRISP_STEMS produce distinct renders at 1.0x/1.25x");
            CHECK(met_body[0].p75_ink_density < met_body[1].p75_ink_density &&
                  met_body[1].p75_ink_density <= met_body[2].p75_ink_density,
                  "body upper-quartile stem ink density rises over SOFT_EDITORIAL: SOFT < BALANCED <= CRISP");
            CHECK(met_body[0].horiz_grad_sum < met_body[1].horiz_grad_sum &&
                  met_body[0].horiz_grad_sum < met_body[2].horiz_grad_sum,
                  "body horizontal stem-edge sharpness rises over SOFT_EDITORIAL in BALANCED & CRISP_STEMS");
            CHECK(met_body[1].mean_ink_density < met_body[2].mean_ink_density &&
                  met_code[1].mean_ink_density < met_code[2].mean_ink_density,
                  "CRISP_STEMS increases CIE L* stem ink density monotonically over BALANCED (body & code)");
            if (scale <= 1.05f) {
                CHECK(met_code[0].horiz_grad_sum < met_code[1].horiz_grad_sum &&
                      met_code[1].horiz_grad_sum < met_code[2].horiz_grad_sum,
                      "1.0x code horizontal gradient sharpness increases monotonically: SOFT < BALANCED < CRISP");
            }
            /* Save stacked 1:1 and 4x close-up comparison strips (Soft -> Balanced -> Crisp) */
            const uint8_t *imgs[3] = { decoded[0], decoded[1], decoded[2] };
            char s1[256], s4[256];
            snprintf(s1, sizeof(s1), "/tmp/oled_clarity_ab/strip_%s.png", tag);
            snprintf(s4, sizeof(s4), "/tmp/oled_clarity_ab/zoom4_%s.png", tag);
            uint32_t cy0 = (uint32_t)fmaxf(0.0f, floorf(r_body.y * scale) - 4.0f);
            uint32_t ch  = (uint32_t)ceilf((r_code.y + r_code.h - r_body.y) * scale) + 12u;
            CHECK(write_stacked_comparison(s1, imgs, phys_w, phys_h, cy0, ch, 1u),
                  "write 1:1 stacked A/B comparison strip");
            CHECK(write_stacked_comparison(s4, imgs, phys_w, phys_h, cy0, ch, 4u),
                  "write 4x nearest-neighbor stacked A/B close-up strip");
        } else {
            /* At 2.0x HiDPI (28+ phys px), BALANCED converges smoothly to SOFT_EDITORIAL */
            CHECK(md_sb <= 1u, "2.0x HiDPI BALANCED converges to SOFT_EDITORIAL (max_channel_delta <= 1)");
        }
    }

    for (int i = 0; i < 3; i++) free(decoded[i]);
    ig_theme_set_text_clarity(ctx, IG_TEXT_CLARITY_BALANCED);
    ig_win_destroy(ctx, win);
}

/* ==================== 4. Dark -> Light -> Dark Roundtrip Idempotency ==================== */

static void test_theme_roundtrip_idempotency(ig_wl_backend_t *be, ig_ctx_t *ctx) {
    ig_theme_set_base_font(ctx, 14.0f);
    ig_theme_set_zoom(ctx, 1.0f);
    ig_win_t win = ig_win_create(ctx, "Clarity Roundtrip", 480.0f, 180.0f, 1.0f);
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_TEXT(k_sample_text, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
            IG_TEXT(k_sample_body, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        }
    }
    ig_layout_solve(ctx, win);

    static const ig_text_clarity_t k_modes[3] = {
        IG_TEXT_CLARITY_BALANCED, IG_TEXT_CLARITY_CRISP_STEMS, IG_TEXT_CLARITY_SOFT_EDITORIAL
    };
    uint32_t pw = 480u, ph = 180u;
    uint8_t *b0 = (uint8_t *)malloc((size_t)pw * (size_t)ph * 4u);
    uint8_t *b1 = (uint8_t *)malloc((size_t)pw * (size_t)ph * 4u);
    CHECK(b0 != NULL && b1 != NULL, "alloc roundtrip buffers");

    for (int i = 0; i < 3; i++) {
        ig_theme_set_text_clarity(ctx, k_modes[i]);
        ig_theme_set_dark(ctx, true);
        CHECK(ig_wl_backend_render_win(be, win, true, NULL, b0), "render initial Dark frame");
        ig_theme_set_dark(ctx, false);
        CHECK(ig_wl_backend_render_win(be, win, true, NULL, b1), "render intermediate Light frame");
        ig_theme_set_dark(ctx, true);
        CHECK(ig_theme_text_clarity(ctx) == k_modes[i], "Dark<->Light roundtrip preserves text_clarity");
        CHECK(ig_wl_backend_render_win(be, win, true, NULL, b1), "render roundtrip Dark frame");
        uint32_t max_d = 0u;
        uint32_t diffs = count_diff_pixels(b0, b1, pw, ph, &max_d);
        CHECK(diffs == 0u && max_d == 0u,
              "Dark -> Light -> Dark roundtrip has 0.0000% pixel drift under text_clarity preset");
    }

    free(b0);
    free(b1);
    ig_theme_set_text_clarity(ctx, IG_TEXT_CLARITY_BALANCED);
    ig_win_destroy(ctx, win);
}

int main(void) {
    (void)mkdir("/tmp/oled_clarity_ab", 0755);

    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "create Igni context");
    CHECK(ig_theme_text_clarity(ctx) == IG_TEXT_CLARITY_BALANCED,
          "default text clarity is IG_TEXT_CLARITY_BALANCED");

    ig_wl_backend_t *be = (ig_wl_backend_t *)calloc(1u, sizeof(ig_wl_backend_t));
    CHECK(be != NULL && ig_wl_backend_init(be, ctx, true, "test_v5_m3_oled_text"),
          "create headless Wayland+Vulkan backend");
    if (be && be->ctx) {
        test_layout_and_advance_invariance(be, ctx);
        run_acuity_suite(be, ctx, 1.00f, true,  "1x_dark");
        run_acuity_suite(be, ctx, 1.00f, false, "1x_light");
        run_acuity_suite(be, ctx, 1.25f, true,  "125x_dark");
        run_acuity_suite(be, ctx, 1.25f, false, "125x_light");
        run_acuity_suite(be, ctx, 2.00f, true,  "2x_dark");
        run_acuity_suite(be, ctx, 2.00f, false, "2x_light");
        test_theme_roundtrip_idempotency(be, ctx);
        ig_wl_backend_destroy(be);
    }
    free(be);

    ig_ctx_destroy(ctx);
    printf("test_v5_m3_oled_text: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
