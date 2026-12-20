#define _POSIX_C_SOURCE 200809L
#include "../examples/m2_showcase_scene.h"
#include <igniteui/backends/wayland/iui_wayland.h>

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

    free(buf_dark1);
    free(buf_light);
    free(buf_dark2);
    iui_wl_backend_destroy(&be);
    iui_ctx_destroy(ctx);

    printf("test_m2_render: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
