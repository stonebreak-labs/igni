#define _POSIX_C_SOURCE 200809L

#include <igni/igni.h>
#include <igni/backends/ig_asset_load.h>

#include <fontconfig/fontconfig.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_passed = 0;
static int g_failed = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { g_passed++; } \
        else { g_failed++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
    } while (0)

static ig_rgba_t test_rgba(float r, float g, float b, float a) {
    ig_rgba_t c = { r, g, b, a };
    return c;
}

typedef struct {
    uint32_t creates;
    uint32_t destroys;
    uint32_t last_w;
    uint32_t last_h;
    uint32_t last_flags;
    uint8_t  center_rgba[4];
} mock_asset_be_t;

static bool mock_be_create(void *ud, ig_image_t id, const uint8_t *rgba,
                           uint32_t w, uint32_t h, uint32_t flags) {
    (void)id;
    mock_asset_be_t *m = (mock_asset_be_t *)ud;
    if (!m || !rgba || w == 0u || h == 0u) return false;
    m->creates++;
    m->last_w     = w;
    m->last_h     = h;
    m->last_flags = flags;
    size_t idx = ((size_t)(h / 2u) * (size_t)w + (size_t)(w / 2u)) * 4u;
    memcpy(m->center_rgba, rgba + idx, 4u);
    return true;
}

static void mock_be_destroy(void *ud, ig_image_t id) {
    (void)id;
    mock_asset_be_t *m = (mock_asset_be_t *)ud;
    if (m) m->destroys++;
}

static void px_at(const uint8_t *rgba, uint32_t w, uint32_t x, uint32_t y, uint8_t out[4]) {
    size_t idx = ((size_t)y * (size_t)w + (size_t)x) * 4u;
    out[0] = rgba[idx + 0u];
    out[1] = rgba[idx + 1u];
    out[2] = rgba[idx + 2u];
    out[3] = rgba[idx + 3u];
}

static float px_luma(const uint8_t p[4]) {
    return (0.2126f * (float)p[0] + 0.7152f * (float)p[1] + 0.0722f * (float)p[2]) / 255.0f;
}

/* ==================== 1. Complex Paths, Compact Grammar, Even-Odd & Transforms ==================== */

static void test_svg_paths_shapes_and_transforms(void) {
    const ig_rgba_t white = test_rgba(1.0f, 1.0f, 1.0f, 1.0f);

    /* Even-odd concentric donut ring using path M/A/Z with compact arc flags `01` */
    const char *ring_svg =
        "<svg viewBox=\"0 0 64 64\">"
        "<path fill=\"#22CC88\" fill-rule=\"evenodd\" "
        "d=\"M32 4 A28 28 0 1131.99 4 Z M32 18 A14 14 0 1032.01 18 Z\"/>"
        "</svg>";
    uint8_t *rgba = NULL;
    bool ok = ig_svg_rasterize_rgba8(ring_svg, strlen(ring_svg), 64u, 64u,
                                     IG_SVG_COLOR_PRESERVE, white, true, &rgba);
    CHECK(ok && rgba != NULL, "evenodd ring rasterized");
    if (rgba) {
        uint8_t center[4], ring[4], corner[4];
        px_at(rgba, 64u, 32u, 32u, center);
        px_at(rgba, 64u, 32u, 11u, ring);
        px_at(rgba, 64u, 1u, 1u, corner);
        CHECK(center[3] == 0u, "evenodd center cutout is transparent");
        CHECK(ring[3] > 240u && ring[1] > 180u && ring[0] < 60u, "evenodd ring body is green opaque");
        CHECK(corner[3] == 0u, "outside corner is transparent");
        ig_svg_free_rgba8(rgba);
    }

    /* Compact SVG numbers (`10-5.5.3`, scientific `1e-4`), C/S/Q/T/H/V/L/Z + nested transforms */
    const char *complex_svg =
        "<svg viewBox=\"0 0 64 64\">"
        "<defs><rect x=\"0\" y=\"0\" width=\"64\" height=\"64\" fill=\"#FF0000\"/></defs>"
        "<g fill=\"#3366FF\" transform=\"translate(32 32) rotate(0) scale(2)\">"
        "  <g transform=\"translate(-16,-16)\">"
        "    <rect x=\"2\" y=\"2\" width=\"12\" height=\"12\" rx=\"3\"/>"
        "    <circle cx=\"24\" cy=\"8\" r=\"5\" fill=\"rgb(255, 128, 0)\"/>"
        "    <ellipse cx=\"8\" cy=\"24\" rx=\"6\" ry=\"4\" style=\"fill:#80F;fill-opacity:1\"/>"
        "    <polygon points=\"18,20 30,20 24,30\" fill=\"gold\"/>"
        "  </g>"
        "</g>"
        "<path d=\"M10-5.5.3l0 1e-4H20V10C22 10 24 12 24 14S26 18 28 18Q30 18 30 20T34 24Z\" "
        "fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>"
        "<line x1=\"4\" y1=\"60\" x2=\"60\" y2=\"60\" stroke=\"#FFFFFF\" stroke-width=\"3\" stroke-linecap=\"square\"/>"
        "<polyline points=\"4,54 20,54 36,54\" fill=\"none\" stroke=\"cyan\" stroke-width=\"2\" stroke-linejoin=\"bevel\"/>"
        "</svg>";
    rgba = NULL;
    ok = ig_svg_rasterize_rgba8(complex_svg, strlen(complex_svg), 64u, 64u,
                                IG_SVG_COLOR_PRESERVE, test_rgba(0.9f, 0.2f, 0.4f, 1.0f), true, &rgba);
    CHECK(ok && rgba != NULL, "complex multi-primitive SVG rasterized");
    if (rgba) {
        uint8_t bg[4], rect_p[4], circ_p[4], ell_p[4], poly_p[4], line_p[4];
        px_at(rgba, 64u, 0u, 0u, bg);
        px_at(rgba, 64u, 16u, 16u, rect_p);
        px_at(rgba, 64u, 48u, 16u, circ_p);
        px_at(rgba, 64u, 16u, 48u, ell_p);
        px_at(rgba, 64u, 48u, 48u, poly_p);
        px_at(rgba, 64u, 32u, 60u, line_p);
        CHECK(bg[3] == 0u, "<defs> rect skipped, background stays transparent");
        CHECK(rect_p[3] > 240u && rect_p[2] > 220u, "transformed rounded rect painted blue");
        CHECK(circ_p[3] > 240u && circ_p[0] > 220u && circ_p[1] > 100u && circ_p[2] < 30u,
              "circle painted orange via rgb()");
        CHECK(ell_p[3] > 240u && ell_p[0] > 110u && ell_p[2] > 220u,
              "ellipse painted purple via inline style #RGB");
        CHECK(poly_p[3] > 240u && poly_p[0] > 220u && poly_p[1] > 190u,
              "polygon painted named gold");
        CHECK(line_p[3] > 240u && line_p[0] > 240u && line_p[1] > 240u && line_p[2] > 240u,
              "stroked line painted white");
        ig_svg_free_rgba8(rgba);
    }

    /* Rotation + closed stroke + non-square viewBox + matrix() + currentColor + rgba() */
    const char *rot_svg =
        "<svg viewBox=\"0 0 40 40\">"
        "<g transform=\"rotate(90 20 20)\"><rect x=\"18\" y=\"4\" width=\"4\" height=\"32\" fill=\"#FFF\"/></g>"
        "</svg>";
    rgba = NULL;
    CHECK(ig_svg_rasterize_rgba8(rot_svg, strlen(rot_svg), 40u, 40u,
                                 IG_SVG_COLOR_PRESERVE, white, true, &rgba) && rgba,
          "rotate(90 cx cy) SVG rasterized");
    if (rgba) {
        uint8_t left_mid[4], top_mid[4];
        px_at(rgba, 40u, 8u, 20u, left_mid);
        px_at(rgba, 40u, 20u, 8u, top_mid);
        CHECK(left_mid[3] > 240u, "rotated bar covers horizontal midline");
        CHECK(top_mid[3] == 0u, "rotated bar vacated original vertical top");
        ig_svg_free_rgba8(rgba);
    }

    const char *stroked_ring =
        "<svg viewBox=\"0 0 100 50\">"
        "<circle cx=\"50\" cy=\"25\" r=\"18\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"6\"/>"
        "</svg>";
    rgba = NULL;
    CHECK(ig_svg_rasterize_rgba8(stroked_ring, strlen(stroked_ring), 64u, 64u,
                                 IG_SVG_COLOR_PRESERVE, test_rgba(0.1f, 0.9f, 0.9f, 1.0f), true, &rgba) && rgba,
          "non-square viewBox stroked circle rasterized");
    if (rgba) {
        uint8_t top_margin[4], center[4], ring_top[4];
        px_at(rgba, 64u, 32u, 2u, top_margin);
        px_at(rgba, 64u, 32u, 32u, center);
        px_at(rgba, 64u, 32u, 20u, ring_top);
        CHECK(top_margin[3] == 0u, "aspect-ratio preserve keeps top letterbox transparent");
        CHECK(center[3] == 0u, "stroked circle interior remains hollow");
        CHECK(ring_top[3] > 200u && ring_top[1] > 200u && ring_top[2] > 200u,
              "currentColor resolved to cyan tint on stroked circle");
        ig_svg_free_rgba8(rgba);
    }
}

/* ==================== 1b. Joins, 2-Pt Closed Stroke, Post-Z, CSS, Nonzero & ViewBox ==================== */

static void test_svg_joins_winding_and_spec_edge_cases(void) {
    const ig_rgba_t white = test_rgba(1.0f, 1.0f, 1.0f, 1.0f);

    /* 90-deg bend (6,20)->(20,20)->(20,34), sw=16 (hw=8): distinguish miter vs round vs bevel */
    const char *miter_svg =
        "<svg viewBox=\"0 0 40 40\">"
        "<path d=\"M6 20 L20 20 L20 34\" fill=\"none\" stroke=\"#FFF\" stroke-width=\"16\" stroke-linejoin=\"miter\"/>"
        "</svg>";
    const char *round_svg =
        "<svg viewBox=\"0 0 40 40\">"
        "<path d=\"M6 20 L20 20 L20 34\" fill=\"none\" stroke=\"#FFF\" stroke-width=\"16\" stroke-linejoin=\"round\"/>"
        "</svg>";
    const char *bevel_svg =
        "<svg viewBox=\"0 0 40 40\">"
        "<path d=\"M6 20 L20 20 L20 34\" fill=\"none\" stroke=\"#FFF\" stroke-width=\"16\" stroke-linejoin=\"bevel\"/>"
        "</svg>";

    uint8_t *m_px = NULL, *r_px = NULL, *b_px = NULL;
    CHECK(ig_svg_rasterize_rgba8(miter_svg, strlen(miter_svg), 40u, 40u, IG_SVG_COLOR_PRESERVE, white, true, &m_px),
          "miter join rasterized");
    CHECK(ig_svg_rasterize_rgba8(round_svg, strlen(round_svg), 40u, 40u, IG_SVG_COLOR_PRESERVE, white, true, &r_px),
          "round join rasterized");
    CHECK(ig_svg_rasterize_rgba8(bevel_svg, strlen(bevel_svg), 40u, 40u, IG_SVG_COLOR_PRESERVE, white, true, &b_px),
          "bevel join rasterized");
    if (m_px && r_px && b_px) {
        uint8_t mt[4], rt[4], bt[4], mm[4], rm[4], bm[4];
        px_at(m_px, 40u, 27u, 13u, mt); /* outer miter tip */
        px_at(r_px, 40u, 27u, 13u, rt);
        px_at(b_px, 40u, 27u, 13u, bt);
        px_at(m_px, 40u, 25u, 15u, mm); /* round arc region, outside bevel */
        px_at(r_px, 40u, 25u, 15u, rm);
        px_at(b_px, 40u, 25u, 15u, bm);
        CHECK(mt[3] > 240u && rt[3] == 0u && bt[3] == 0u,
              "miter outer tip opaque while round & bevel are transparent");
        CHECK(mm[3] > 240u && rm[3] > 200u && bm[3] == 0u,
              "round outer corner opaque while bevel cuts it off");
    }
    ig_svg_free_rgba8(m_px);
    ig_svg_free_rgba8(r_px);
    ig_svg_free_rgba8(b_px);

    /* 2-point closed stroke (`M 6 16 L 26 16 Z`) must render opaque stroked bar */
    const char *two_pt =
        "<svg viewBox=\"0 0 32 32\">"
        "<path d=\"M6 16 L26 16 Z\" fill=\"none\" stroke=\"#00FF88\" stroke-width=\"6\"/>"
        "</svg>";
    uint8_t *rgba = NULL;
    CHECK(ig_svg_rasterize_rgba8(two_pt, strlen(two_pt), 32u, 32u, IG_SVG_COLOR_PRESERVE, white, true, &rgba) && rgba,
          "2-point closed stroke rasterized");
    if (rgba) {
        uint8_t mid[4];
        px_at(rgba, 32u, 16u, 16u, mid);
        CHECK(mid[3] > 240u && mid[1] > 220u, "2-point closed stroke is opaque without cancellation");
        ig_svg_free_rgba8(rgba);
    }

    /* Post-Z drawing command starts new open subpath without corrupting closed square */
    const char *post_z =
        "<svg viewBox=\"0 0 32 32\">"
        "<path d=\"M4 4 H14 V14 H4 Z L28 28\" fill=\"#2288FF\" stroke=\"#FFCC00\" stroke-width=\"3\"/>"
        "</svg>";
    rgba = NULL;
    CHECK(ig_svg_rasterize_rgba8(post_z, strlen(post_z), 32u, 32u, IG_SVG_COLOR_PRESERVE, white, true, &rgba) && rgba,
          "post-Z path rasterized");
    if (rgba) {
        uint8_t sq[4], diag[4], empty[4];
        px_at(rgba, 32u, 9u, 9u, sq);
        px_at(rgba, 32u, 22u, 22u, diag);
        px_at(rgba, 32u, 26u, 6u, empty);
        CHECK(sq[3] > 240u, "closed square before Z stays filled");
        CHECK(diag[3] > 240u && diag[0] > 220u && diag[1] > 180u, "post-Z line stroked cleanly");
        CHECK(empty[3] == 0u, "outside region unaffected by post-Z subpath");
        ig_svg_free_rgba8(rgba);
    }

    /* Inline CSS style="..." overrides presentation attribute even when style appears first */
    const char *css_prec =
        "<svg viewBox=\"0 0 16 16\">"
        "<rect style=\"fill:#00DD44\" fill=\"#FF0000\" x=\"2\" y=\"2\" width=\"12\" height=\"12\"/>"
        "</svg>";
    rgba = NULL;
    CHECK(ig_svg_rasterize_rgba8(css_prec, strlen(css_prec), 16u, 16u, IG_SVG_COLOR_PRESERVE, white, true, &rgba) && rgba,
          "CSS precedence SVG rasterized");
    if (rgba) {
        uint8_t p[4];
        px_at(rgba, 16u, 8u, 8u, p);
        CHECK(p[3] > 240u && p[1] > 200u && p[0] < 20u, "inline style beats earlier/later fill attribute");
        ig_svg_free_rgba8(rgba);
    }

    /* Nonzero fill-rule compound holes: opposite winding cuts hole, same winding stays solid */
    const char *nz_opp =
        "<svg viewBox=\"0 0 40 40\">"
        "<path fill=\"#FFFFFF\" fill-rule=\"nonzero\" "
        "d=\"M4 4 H36 V36 H4 Z M12 12 V28 H28 V12 Z\"/>"
        "</svg>";
    const char *nz_same =
        "<svg viewBox=\"0 0 40 40\">"
        "<path fill=\"#FFFFFF\" fill-rule=\"nonzero\" "
        "d=\"M4 4 H36 V36 H4 Z M12 12 H28 V28 H12 Z\"/>"
        "</svg>";
    uint8_t *opp = NULL, *same = NULL;
    CHECK(ig_svg_rasterize_rgba8(nz_opp, strlen(nz_opp), 40u, 40u, IG_SVG_COLOR_PRESERVE, white, true, &opp) && opp,
          "nonzero opposite-winding SVG rasterized");
    CHECK(ig_svg_rasterize_rgba8(nz_same, strlen(nz_same), 40u, 40u, IG_SVG_COLOR_PRESERVE, white, true, &same) && same,
          "nonzero same-winding SVG rasterized");
    if (opp && same) {
        uint8_t c_opp[4], r_opp[4], c_same[4];
        px_at(opp, 40u, 20u, 20u, c_opp);
        px_at(opp, 40u, 8u, 20u, r_opp);
        px_at(same, 40u, 20u, 20u, c_same);
        CHECK(c_opp[3] == 0u && r_opp[3] > 240u, "nonzero opposite winding cuts center hole");
        CHECK(c_same[3] > 240u, "nonzero same winding keeps center solid");
    }
    ig_svg_free_rgba8(opp);
    ig_svg_free_rgba8(same);

    /* Non-zero viewBox origin (`-10 -20 40 40`): center is at (10, 0) */
    const char *vb_off =
        "<svg viewBox=\"-10 -20 40 40\">"
        "<circle cx=\"10\" cy=\"0\" r=\"8\" fill=\"#FF4488\"/>"
        "</svg>";
    rgba = NULL;
    CHECK(ig_svg_rasterize_rgba8(vb_off, strlen(vb_off), 40u, 40u, IG_SVG_COLOR_PRESERVE, white, true, &rgba) && rgba,
          "offset viewBox SVG rasterized");
    if (rgba) {
        uint8_t mid[4], edge[4];
        px_at(rgba, 40u, 20u, 20u, mid);
        px_at(rgba, 40u, 2u, 2u, edge);
        CHECK(mid[3] > 240u && mid[0] > 220u, "non-zero viewBox centers (10,0) at output (20,20)");
        CHECK(edge[3] == 0u, "non-zero viewBox corner stays transparent");
        ig_svg_free_rgba8(rgba);
    }
}

/* ==================== 2. Theme-Aware Luminance Adaptation & Monochrome Mode ==================== */

static void test_svg_theme_adaptation_and_load_apis(void) {
    const ig_rgba_t none_tint = test_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    const char *dark_brand =
        "<svg viewBox=\"0 0 32 32\"><circle cx=\"16\" cy=\"16\" r=\"12\" fill=\"#111111\"/></svg>";
    const char *light_brand =
        "<svg viewBox=\"0 0 32 32\"><circle cx=\"16\" cy=\"16\" r=\"12\" fill=\"#FAFAFA\"/></svg>";
    const char *shaded_dark =
        "<svg viewBox=\"0 0 32 32\">"
        "<rect x=\"2\" y=\"2\" width=\"14\" height=\"28\" fill=\"#101010\"/>"
        "<rect x=\"16\" y=\"2\" width=\"14\" height=\"28\" fill=\"#606060\"/>"
        "</svg>";
    const char *chroma_brand =
        "<svg viewBox=\"0 0 32 32\">"
        "<rect x=\"2\" y=\"2\" width=\"14\" height=\"28\" fill=\"#E53935\"/>"
        "<rect x=\"16\" y=\"2\" width=\"14\" height=\"28\" fill=\"#1E88E5\"/>"
        "</svg>";

    uint8_t *rgba = NULL;
    uint8_t p[4];

    /* Dark-ink brand SVG on Dark surface -> adapts to crisp light ink */
    CHECK(ig_svg_rasterize_rgba8(dark_brand, strlen(dark_brand), 32u, 32u,
                                 IG_SVG_COLOR_THEME_ADAPT, none_tint, true, &rgba),
          "adapt dark brand on dark surface");
    px_at(rgba, 32u, 16u, 16u, p);
    CHECK(p[3] > 240u && px_luma(p) > 0.85f, "#111111 brand adapted to crisp light ink on dark");
    ig_svg_free_rgba8(rgba);

    /* Dark-ink brand SVG on Light surface -> stays crisp dark ink */
    CHECK(ig_svg_rasterize_rgba8(dark_brand, strlen(dark_brand), 32u, 32u,
                                 IG_SVG_COLOR_THEME_ADAPT, none_tint, false, &rgba),
          "adapt dark brand on light surface");
    px_at(rgba, 32u, 16u, 16u, p);
    CHECK(p[3] > 240u && px_luma(p) < 0.15f, "#111111 brand stays dark ink on light surface");
    ig_svg_free_rgba8(rgba);

    /* Shaded grayscale dark brand on Dark surface preserves tonal contrast */
    CHECK(ig_svg_rasterize_rgba8(shaded_dark, strlen(shaded_dark), 32u, 32u,
                                 IG_SVG_COLOR_THEME_ADAPT, none_tint, true, &rgba),
          "adapt shaded dark grayscale brand on dark surface");
    if (rgba) {
        uint8_t lpx[4], rpx[4];
        px_at(rgba, 32u, 8u, 16u, lpx);
        px_at(rgba, 32u, 24u, 16u, rpx);
        CHECK(px_luma(lpx) > 0.80f && px_luma(rpx) > 0.55f && px_luma(lpx) > px_luma(rpx),
              "shaded grayscale inverted cleanly preserving tonal hierarchy");
        ig_svg_free_rgba8(rgba);
    }

    /* Light-ink brand SVG on Light surface -> adapts to crisp dark ink */
    CHECK(ig_svg_rasterize_rgba8(light_brand, strlen(light_brand), 32u, 32u,
                                 IG_SVG_COLOR_THEME_ADAPT, none_tint, false, &rgba),
          "adapt light brand on light surface");
    px_at(rgba, 32u, 16u, 16u, p);
    CHECK(p[3] > 240u && px_luma(p) < 0.15f, "#FAFAFA brand adapted to crisp dark ink on light");
    ig_svg_free_rgba8(rgba);

    /* Light-ink brand SVG on Dark surface -> stays crisp light ink */
    CHECK(ig_svg_rasterize_rgba8(light_brand, strlen(light_brand), 32u, 32u,
                                 IG_SVG_COLOR_THEME_ADAPT, none_tint, true, &rgba),
          "adapt light brand on dark surface");
    px_at(rgba, 32u, 16u, 16u, p);
    CHECK(p[3] > 240u && px_luma(p) > 0.90f, "#FAFAFA brand stays light ink on dark surface");
    ig_svg_free_rgba8(rgba);

    /* Multi-color chromatic SVG -> preserved untouched on BOTH Dark and Light surfaces */
    for (int dark = 0; dark <= 1; dark++) {
        CHECK(ig_svg_rasterize_rgba8(chroma_brand, strlen(chroma_brand), 32u, 32u,
                                     IG_SVG_COLOR_THEME_ADAPT, none_tint, dark != 0, &rgba),
              "chromatic brand rasterized in THEME_ADAPT");
        uint8_t left[4], right[4];
        px_at(rgba, 32u, 8u, 16u, left);
        px_at(rgba, 32u, 24u, 16u, right);
        CHECK(left[0] > 200u && left[2] < 80u, "chromatic red half preserved");
        CHECK(right[2] > 200u && right[0] < 60u, "chromatic blue half preserved");
        ig_svg_free_rgba8(rgba);
    }

    /* Monochrome tint mode replaces RGB and multiplies alpha */
    CHECK(ig_svg_rasterize_rgba8(chroma_brand, strlen(chroma_brand), 32u, 32u,
                                 IG_SVG_COLOR_MONOCHROME, test_rgba(0.2f, 0.8f, 0.4f, 0.5f), true, &rgba),
          "monochrome mode rasterized");
    px_at(rgba, 32u, 8u, 16u, p);
    CHECK(abs((int)p[0] - 51) <= 2 && abs((int)p[1] - 204) <= 2 && abs((int)p[2] - 102) <= 2 &&
          abs((int)p[3] - 128) <= 3, "monochrome replaces RGB and multiplies alpha");
    ig_svg_free_rgba8(rgba);

    /* Context-integrated ig_svg_load_mem & ig_svg_load_file with Dark/Light theme flip */
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created");
    mock_asset_be_t be;
    memset(&be, 0, sizeof(be));
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud                 = &be;
    vt.image_create_rgba8 = mock_be_create;
    vt.image_destroy      = mock_be_destroy;
    ig_ctx_set_backend(ctx, &vt);

    ig_theme_set_dark(ctx, true);
    ig_theme_commit_pending(ctx);
    ig_image_t img_dark = ig_svg_load_mem(ctx, dark_brand, strlen(dark_brand), 32u, 32u,
                                          IG_SVG_COLOR_THEME_ADAPT, none_tint);
    CHECK(!ig_image_is_null(img_dark) && be.creates == 1u && be.last_w == 32u && be.last_h == 32u,
          "ig_svg_load_mem uploaded GPU texture on dark theme");
    CHECK(px_luma(be.center_rgba) > 0.75f, "ig_svg_load_mem adapted #111 to dark theme fg_primary");

    /* IG_SVG_COLOR_MONOCHROME with default zero-alpha tint resolves to theme fg_primary */
    ig_image_t img_mono = ig_svg_load_mem(ctx, dark_brand, strlen(dark_brand), 32u, 32u,
                                          IG_SVG_COLOR_MONOCHROME, none_tint);
    CHECK(!ig_image_is_null(img_mono) && be.creates == 2u &&
          be.center_rgba[3] > 240u && px_luma(be.center_rgba) > 0.75f,
          "ig_svg_load_mem MONOCHROME default tint falls back to theme fg_primary");
    ig_image_destroy(ctx, img_mono);

    char tmp_path[] = "/tmp/igni_test_svg_XXXXXX";
    int fd = mkstemp(tmp_path);
    CHECK(fd >= 0, "temp SVG file created");
    if (fd >= 0) {
        ssize_t wr = write(fd, light_brand, strlen(light_brand));
        CHECK(wr == (ssize_t)strlen(light_brand), "temp SVG written");
        close(fd);

        ig_theme_set_dark(ctx, false);
        ig_theme_commit_pending(ctx);
        ig_image_t img_file = ig_svg_load_file(ctx, tmp_path, 48u, 48u,
                                               IG_SVG_COLOR_THEME_ADAPT, none_tint);
        CHECK(!ig_image_is_null(img_file) && be.creates == 3u && be.last_w == 48u && be.last_h == 48u,
              "ig_svg_load_file loaded and uploaded GPU texture");
        CHECK(px_luma(be.center_rgba) < 0.25f, "ig_svg_load_file adapted #FAFAFA to light theme fg_primary");
        ig_image_destroy(ctx, img_file);
        unlink(tmp_path);
    }

    CHECK(ig_image_is_null(ig_svg_load_file(ctx, "/tmp/igni_does_not_exist_999.svg",
                                            32u, 32u, IG_SVG_COLOR_PRESERVE, none_tint)),
          "nonexistent file returns IG_IMAGE_NULL");
    ig_image_destroy(ctx, img_dark);
    ig_ctx_destroy(ctx);
}

/* ==================== 3. Hostile / Malformed SVG Fuzz Hardening ==================== */

static void test_svg_hostile_fuzz_inputs(void) {
    const ig_rgba_t white = test_rgba(1.0f, 1.0f, 1.0f, 1.0f);
    uint8_t *rgba = NULL;
    const char *simple = "<svg viewBox=\"0 0 10 10\"><rect width=\"10\" height=\"10\"/></svg>";

    CHECK(!ig_svg_rasterize_rgba8(NULL, 10u, 32u, 32u, IG_SVG_COLOR_PRESERVE, white, true, &rgba),
          "NULL svg rejected");
    CHECK(!ig_svg_rasterize_rgba8("", 0u, 32u, 32u, IG_SVG_COLOR_PRESERVE, white, true, &rgba),
          "empty svg rejected");
    CHECK(!ig_svg_rasterize_rgba8(simple, strlen(simple), 99999u, 32u, IG_SVG_COLOR_PRESERVE, white, true, &rgba),
          "huge target_w=99999 rejected safely");
    CHECK(!ig_svg_rasterize_rgba8(simple, strlen(simple), 0u, 32u, IG_SVG_COLOR_PRESERVE, white, true, &rgba),
          "zero target_w rejected safely");
    CHECK(!ig_svg_rasterize_rgba8("not an svg document", 19u, 32u, 32u, IG_SVG_COLOR_PRESERVE, white, true, &rgba),
          "non-SVG text rejected");

    static const char *k_fuzz[] = {
        "<svg><path d=\"M0 0 L10 10",
        "<svg viewBox=\"0 0 0 0\"><path d=\"M NaN Inf L 1e999 -1e999 C 1e30 1e30 1e30 1e30 1e30 1e30\"/></svg>",
        "<svg><path d=\"M0 0 L1e100 -1e100 A3e38 3e38 0 1110 10 Z\"/></svg>",
        "<svg><g transform=\"scale(1e15)\"><path d=\"M0 0 A1e25 1e25 0 1110 10 Q1e25 1e25 5 5\"/></g></svg>",
        "<svg><path d=\"A 0 0 0 9 9 10 10 A 1e20 1e20 45 11 100 100 Z\"/></svg>",
        "<svg><rect width=\"-5\" height=\"NaN\" rx=\"999\" transform=\"matrix(1,2) rotate(abc) scale()\"/></svg>",
        "<svg><!-- unterminated comment",
        "<svg><path d=\"M 1 2 L 3 4\" fill=\"#ZZZ\" stroke=\"rgb(999,-5,abc)\" style=\"fill:;opacity:bad\"/></svg>"
    };
    for (size_t i = 0u; i < sizeof(k_fuzz) / sizeof(k_fuzz[0]); i++) {
        rgba = NULL;
        bool ok = ig_svg_rasterize_rgba8(k_fuzz[i], strlen(k_fuzz[i]), 32u, 32u,
                                         IG_SVG_COLOR_THEME_ADAPT, white, true, &rgba);
        if (ok) {
            CHECK(rgba != NULL, "fuzz ok returned non-null buffer");
            ig_svg_free_rgba8(rgba);
        } else {
            CHECK(rgba == NULL, "fuzz fail left out_rgba8 NULL");
        }
    }

    /* 64-deep nested <g> stress test (exceeds IG_SVG_MAX_DEPTH=32, zero stack overflow!) */
    char deep[4096];
    size_t pos = 0u;
    pos += (size_t)snprintf(deep + pos, sizeof(deep) - pos, "<svg viewBox=\"0 0 32 32\">");
    for (int i = 0; i < 64; i++) {
        pos += (size_t)snprintf(deep + pos, sizeof(deep) - pos, "<g transform=\"translate(0.1 0.1)\">");
    }
    pos += (size_t)snprintf(deep + pos, sizeof(deep) - pos, "<circle cx=\"16\" cy=\"16\" r=\"8\"/>");
    for (int i = 0; i < 64; i++) {
        pos += (size_t)snprintf(deep + pos, sizeof(deep) - pos, "</g>");
    }
    pos += (size_t)snprintf(deep + pos, sizeof(deep) - pos, "</svg>");

    rgba = NULL;
    CHECK(ig_svg_rasterize_rgba8(deep, pos, 32u, 32u, IG_SVG_COLOR_PRESERVE, white, true, &rgba),
          "64-deep nested <g> handled safely without stack overflow");
    ig_svg_free_rgba8(rgba);
}

/* ==================== 4. Fontconfig Glyph & PUA Coverage Probing ==================== */

static void test_fontconfig_pua_coverage(void) {
    CHECK(ig_font_has_codepoint(NULL, (uint32_t)'A'), "default sans covers ASCII 'A'");
    CHECK(ig_font_has_codepoint("sans-serif", (uint32_t)'Z'), "sans-serif covers ASCII 'Z'");
    CHECK(!ig_font_has_codepoint(NULL, 0x10FFFDu), "default sans does not cover 0x10FFFD");
    CHECK(!ig_font_has_codepoint(NULL, 0xF7FFu), "default sans does not cover uncovered PUA 0xF7FF");
    CHECK(!ig_font_has_codepoint(NULL, 0x110000u), "out-of-range Unicode > 0x10FFFF rejected");

    CHECK(!ig_font_has_codepoint("__Igni_NonExistent_Font_Family_999__", (uint32_t)'A'),
          "nonexistent concrete family rejected (no fallback false positive)");

    /* Blank-and-case-insensitive family matching (e.g. 'AdwaitaSans' <-> 'Adwaita Sans') */
    if (FcInit()) {
        FcPattern *p = FcPatternCreate();
        FcPatternAddString(p, FC_FAMILY, (const FcChar8 *)"sans-serif");
        FcConfigSubstitute(NULL, p, FcMatchPattern);
        FcDefaultSubstitute(p);
        FcResult res = FcResultNoMatch;
        FcPattern *m = FcFontMatch(NULL, p, &res);
        FcPatternDestroy(p);
        if (m && res == FcResultMatch) {
            FcChar8 *fam = NULL;
            if (FcPatternGetString(m, FC_FAMILY, 0, &fam) == FcResultMatch && fam && fam[0]) {
                char compact[128];
                size_t wi = 0u;
                for (const char *s = (const char *)fam; *s && wi + 1u < sizeof(compact); s++) {
                    if (*s != ' ' && *s != '\t') compact[wi++] = *s;
                }
                compact[wi] = '\0';
                CHECK(ig_font_has_codepoint(compact, (uint32_t)'A'),
                      "space-stripped concrete family variant matches installed font");
            }
            FcPatternDestroy(m);
        }
    }

    const uint32_t ascii_set[4] = { (uint32_t)'I', (uint32_t)'g', (uint32_t)'n', (uint32_t)'i' };
    const uint32_t mixed_set[2] = { (uint32_t)'A', 0x10FFFDu };
    CHECK(ig_font_has_codepoints(NULL, ascii_set, 4u), "default sans covers ASCII set");
    CHECK(!ig_font_has_codepoints(NULL, mixed_set, 2u), "default sans rejects mixed set with 0x10FFFD");
    CHECK(!ig_font_has_codepoints(NULL, NULL, 0u), "empty codepoint list returns false");

    const char *cands[] = {
        "__Igni_Missing_NerdFont_A__",
        "__Igni_Missing_NerdFont_B__",
        "sans-serif"
    };
    char picked[64];
    memset(picked, 0x55, sizeof(picked));
    CHECK(ig_font_pick_covering_family(cands, 3u, ascii_set, 4u, picked, sizeof(picked)),
          "pick_covering_family skips missing families and selects sans-serif");
    CHECK(strcmp(picked, "sans-serif") == 0, "picked family matches sans-serif");

    CHECK(!ig_font_pick_covering_family(cands, 3u, mixed_set, 2u, picked, sizeof(picked)),
          "pick_covering_family returns false when no candidate covers 0x10FFFD");
    CHECK(picked[0] == '\0', "out_family cleared on failure");
}

int main(void) {
    test_svg_paths_shapes_and_transforms();
    test_svg_joins_winding_and_spec_edge_cases();
    test_svg_theme_adaptation_and_load_apis();
    test_svg_hostile_fuzz_inputs();
    test_fontconfig_pua_coverage();

    printf("test_v5_m3_asset_load: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
