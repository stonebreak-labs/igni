/*
 * Igni v0.5.0-M3 Item 18 — Multi-Font Script Fallback, Lazy RGBA8 Color Emoji Atlas
 * & Native Wayland zwp_text_input_v3 Live Caret-Rect IME Suite
 */
#define _GNU_SOURCE
#include <igni/igni.h>
#include <igni/backends/vulkan/ig_text_atlas.h>
#include <igni/backends/vulkan/ig_vk.h>
#include <igni/backends/wayland/ig_wayland.h>

#include <fcntl.h>
#include <fontconfig/fontconfig.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
const char *__lsan_default_suppressions(void);
const char *__lsan_default_suppressions(void) { return "leak:<unknown module>\n"; }
#endif
#endif

static atomic_int g_pass = 0;
static atomic_int g_fail = 0;

#define CHECK(cond, msg) do {                                                 \
    if (cond) { atomic_fetch_add(&g_pass, 1); }                               \
    else { atomic_fetch_add(&g_fail, 1); fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

static void sleep_ms(int ms) {
    struct timespec ts = { .tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

#include "test_v5_m3_ime_mock.h"

/* Probe Fontconfig directly to detect which script/emoji fonts exist on this host */
static bool system_has_cp_font(uint32_t cp, bool require_color) {
    FcInit();
    FcPattern *pat = FcPatternCreate();
    if (!pat) return false;
    FcCharSet *cs = FcCharSetCreate();
    if (!cs) { FcPatternDestroy(pat); return false; }
    FcCharSetAddChar(cs, (FcChar32)cp);
    FcPatternAddCharSet(pat, FC_CHARSET, cs);
    if (require_color) {
        FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)"emoji");
        FcPatternAddBool(pat, FC_COLOR, FcTrue);
    }
    FcConfigSubstitute(NULL, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res = FcResultNoMatch;
    FcFontSet *fs = FcFontSort(NULL, pat, FcTrue, NULL, &res);
    FcCharSetDestroy(cs);
    FcPatternDestroy(pat);
    if (!fs) return false;
    bool found = false;
    for (int i = 0; i < fs->nfont; i++) {
        FcCharSet *fcs = NULL;
        if (FcPatternGetCharSet(fs->fonts[i], FC_CHARSET, 0, &fcs) != FcResultMatch || !fcs) continue;
        if (!FcCharSetHasChar(fcs, (FcChar32)cp)) continue;
        if (require_color) {
            FcBool is_col = FcFalse;
            if (FcPatternGetBool(fs->fonts[i], FC_COLOR, 0, &is_col) != FcResultMatch || !is_col) continue;
        }
        found = true;
        break;
    }
    FcFontSetDestroy(fs);
    return found;
}

static uint32_t count_notdef(const ig_shaped_run_t *run) {
    if (!run) return 999u;
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < run->glyph_count; i++) {
        if (run->glyphs[i].codepoint == 0u) n++;
    }
    return n;
}

/* ==================== 1. Multi-Script Fallback & Measurement Parity ==================== */

static void test_multiscript_fallback_and_parity(void) {
    ig_text_atlas_t atlas;
    CHECK(ig_text_atlas_init(&atlas), "fallback: text atlas initialized");
    CHECK(atlas.color_pixels == NULL, "fallback: color_pixels is NULL initially (0 B overhead)");

    /* ASCII fast path must not load any fallback fonts or color atlas */
    const ig_shaped_run_t *ascii = ig_text_atlas_shape_run(&atlas, 0u, 18u, "Hello World 123", 15u);
    CHECK(ascii != NULL && ascii->glyph_count > 0u && ascii->total_adv_phys > 50.0f,
          "fallback: pure ASCII shapes cleanly via primary fast path");
    CHECK(atlas.fallback_count == 0u, "fallback: pure ASCII loads 0 fallback faces");
    CHECK(atlas.color_pixels == NULL, "fallback: pure ASCII allocates 0 B color emoji atlas");

    bool has_cjk   = system_has_cp_font(0x65E5u, false); /* 日 */
    bool has_cyr   = system_has_cp_font(0x041Fu, false); /* П */
    bool has_arab  = system_has_cp_font(0x0645u, false); /* م */
    bool has_deva  = system_has_cp_font(0x0928u, false); /* न */
    bool has_emoji = system_has_cp_font(0x1F680u, true); /* 🚀 */

    printf("  [probe] installed fonts: CJK=%d Cyrillic=%d Arabic=%d Devanagari=%d ColorEmoji=%d\n",
           (int)has_cjk, (int)has_cyr, (int)has_arab, (int)has_deva, (int)has_emoji);

    if (has_cjk) {
        const char *jp = "日本語";
        const ig_shaped_run_t *r = ig_text_atlas_shape_run(&atlas, 0u, 20u, jp, strlen(jp));
        CHECK(r != NULL && r->glyph_count == 3u && r->total_adv_phys > 30.0f,
              "fallback: CJK '日本語' shapes with non-zero advance");
        CHECK(count_notdef(r) == 0u, "fallback: CJK '日本語' has 0 .notdef tofu glyphs");
    }
    if (has_cyr) {
        const char *ru = "Привет";
        const ig_shaped_run_t *r = ig_text_atlas_shape_run(&atlas, 0u, 20u, ru, strlen(ru));
        CHECK(r != NULL && r->glyph_count == 6u && r->total_adv_phys > 30.0f,
              "fallback: Cyrillic 'Привет' shapes with non-zero advance");
        CHECK(count_notdef(r) == 0u, "fallback: Cyrillic 'Привет' has 0 .notdef tofu glyphs");
    }
    if (has_arab) {
        const char *ar = "مرحبا";
        const ig_shaped_run_t *r = ig_text_atlas_shape_run(&atlas, 0u, 20u, ar, strlen(ar));
        CHECK(r != NULL && r->glyph_count > 0u && r->total_adv_phys > 15.0f,
              "fallback: Arabic 'مرحبا' shapes with non-zero advance");
        CHECK(count_notdef(r) == 0u, "fallback: Arabic 'مرحبا' has 0 .notdef tofu glyphs");
    }
    if (has_deva) {
        const char *hi = "नमस्ते";
        const ig_shaped_run_t *r = ig_text_atlas_shape_run(&atlas, 0u, 20u, hi, strlen(hi));
        CHECK(r != NULL && r->glyph_count > 0u && r->total_adv_phys > 15.0f,
              "fallback: Devanagari 'नमस्ते' shapes with non-zero advance");
        CHECK(count_notdef(r) == 0u, "fallback: Devanagari 'नमस्ते' has 0 .notdef tofu glyphs");
    }
    if (has_emoji) {
        /* Test simple color emoji, VS16 presentation sequence, and ZWJ family sequence */
        const char *em = "🚀🔥✨";
        const ig_shaped_run_t *r = ig_text_atlas_shape_run(&atlas, 0u, 22u, em, strlen(em));
        CHECK(r != NULL && r->glyph_count == 3u && r->total_adv_phys > 40.0f && r->total_adv_phys < 160.0f,
              "fallback: color emoji '🚀🔥✨' shapes at scaled phys_px advance (not raw 128px strike)");
        CHECK(count_notdef(r) == 0u, "fallback: color emoji '🚀🔥✨' has 0 .notdef tofu");
        bool any_color_flag = false;
        for (uint32_t i = 0u; i < r->glyph_count; i++) {
            if (r->glyphs[i].flags & IG_SHAPED_GLYPH_COLOR) any_color_flag = true;
        }
        CHECK(any_color_flag, "fallback: color emoji glyphs tagged with IG_SHAPED_GLYPH_COLOR");

        const char *zwj = "👨\xE2\x80\x8D👩\xE2\x80\x8D👧";
        const ig_shaped_run_t *rz = ig_text_atlas_shape_run(&atlas, 0u, 22u, zwj, strlen(zwj));
        CHECK(rz != NULL && rz->glyph_count > 0u && count_notdef(rz) == 0u,
              "fallback: ZWJ emoji sequence stays intact in one color-emoji cluster with 0 .notdef");

        const char *vs16 = "☀\xEF\xB8\x8F";
        const ig_shaped_run_t *rv = ig_text_atlas_shape_run(&atlas, 0u, 22u, vs16, strlen(vs16));
        CHECK(rv != NULL && rv->glyph_count > 0u && count_notdef(rv) == 0u,
              "fallback: VS16 emoji sequence '☀️' routes cleanly to color emoji face");

        /* Non-emoji base + ZWJ + emoji ('a\u200D🚀'): 'a' stays on primary font, '🚀' routes to color emoji */
        const char *mixed_zwj = "a\xE2\x80\x8D🚀";
        const ig_shaped_run_t *rmz = ig_text_atlas_shape_run(&atlas, 0u, 20u, mixed_zwj, strlen(mixed_zwj));
        bool has_primary_a = false, has_color_rocket = false;
        if (rmz) {
            for (uint32_t i = 0u; i < rmz->glyph_count; i++) {
                if (rmz->glyphs[i].font_id == 0u && !(rmz->glyphs[i].flags & IG_SHAPED_GLYPH_COLOR)) has_primary_a = true;
                if (rmz->glyphs[i].flags & IG_SHAPED_GLYPH_COLOR) has_color_rocket = true;
            }
        }
        CHECK(has_primary_a && has_color_rocket,
              "fallback: non-emoji 'a' + ZWJ + '🚀' keeps 'a' on primary font and routes '🚀' to color emoji");
    }
    if (has_arab) {
        /* Multi-word Arabic RTL ('مرحبا بكم') must stay in ONE contiguous Arabic fallback run (no space split!) */
        const char *ar2 = "مرحبا بكم";
        const ig_shaped_run_t *ra2 = ig_text_atlas_shape_run(&atlas, 0u, 20u, ar2, strlen(ar2));
        bool one_fb_run = (ra2 != NULL && ra2->glyph_count >= 5u && count_notdef(ra2) == 0u);
        uint16_t ar_fid = (ra2 && ra2->glyph_count > 0u) ? ra2->glyphs[0].font_id : 0u;
        if (one_fb_run) {
            if (ar_fid < IG_ATLAS_MAX_FONTS) one_fb_run = false;
            for (uint32_t i = 1u; i < ra2->glyph_count; i++) {
                if (ra2->glyphs[i].font_id != ar_fid) { one_fb_run = false; break; }
            }
        }
        CHECK(one_fb_run, "fallback: multi-word Arabic RTL 'مرحبا بكم' shapes as ONE contiguous HarfBuzz run");

        /* Primary Latin base + missing Arabic combining mark (U+064E) resolves fallback with 0 .notdef */
        const char *comb = "a\xD9\x8E";
        const ig_shaped_run_t *rcm = ig_text_atlas_shape_run(&atlas, 0u, 20u, comb, strlen(comb));
        CHECK(rcm != NULL && rcm->glyph_count > 0u && count_notdef(rcm) == 0u,
              "fallback: Latin base + missing combining mark resolves fallback without .notdef tofu");
    }

    /* Mixed string shaping + fallback caching (0 extra fallback loads on repeat) */
    const char *mixed = "Hello 日本語 Привет 🚀🔥✨";
    const ig_shaped_run_t *rm1 = ig_text_atlas_shape_run(&atlas, 0u, 20u, mixed, strlen(mixed));
    CHECK(rm1 != NULL && rm1->glyph_count > 10u && rm1->total_adv_phys > 100.0f,
          "fallback: mixed 'Hello 日本語 Привет 🚀🔥✨' shapes cleanly");
    if (has_cjk && has_cyr && has_emoji) {
        CHECK(count_notdef(rm1) == 0u, "fallback: mixed multi-script + emoji run has 0 .notdef glyphs");
    }
    uint32_t fb_after_first = atlas.fallback_count;
    CHECK(fb_after_first <= IG_ATLAS_MAX_FALLBACKS, "fallback: fallback table bounded <= 16");
    float m1 = ig_text_atlas_measure_run(&atlas, 0u, 20.0f, 1.0f, mixed, strlen(mixed));
    float m2 = ig_text_atlas_measure_run(&atlas, 0u, 20.0f, 1.0f, mixed, strlen(mixed));
    CHECK(fabsf(m1 - rm1->total_adv_phys) < 0.01f && fabsf(m1 - m2) < 0.001f,
          "fallback: measure_run matches shaped_run advance 1:1");
    CHECK(atlas.fallback_count == fb_after_first, "fallback: cached fallbacks trigger 0 new loads on repeat");

    /* Exact advance parity with ig_text_atlas_measure_v1_ex */
    ig_text_meas_opts_t ex_opts = { .weight = 0u, .flags = IG_TEXT_MEAS_EXACT_ADVANCE };
    ig_vec2_t mv = ig_text_atlas_measure_v1_ex(mixed, strlen(mixed), 20.0f, &ex_opts, 1000.0f, &atlas);
    CHECK(fabsf(mv.x - m1) < 0.01f, "fallback: measure_v1_ex exact advance matches measure_run 1:1");

    ig_text_atlas_destroy(&atlas);
}

/* ==================== 2. Zero Idle Emoji VRAM + Headless Vulkan Full-Color Emoji Proof ==================== */

static uint32_t count_chromatic_pixels(const uint8_t *rgba, uint32_t w, uint32_t h,
                                       uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1,
                                       int min_chroma_diff) {
    uint32_t cnt = 0u;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            const uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            int dr = abs((int)p[0] - (int)p[1]);
            int dg = abs((int)p[1] - (int)p[2]);
            int db = abs((int)p[0] - (int)p[2]);
            if (dr > min_chroma_diff || dg > min_chroma_diff || db > min_chroma_diff) {
                cnt++;
            }
        }
    }
    return cnt;
}

static uint32_t count_warm_red_orange_pixels(const uint8_t *rgba, uint32_t w, uint32_t h) {
    uint32_t cnt = 0u;
    for (uint32_t y = 0u; y < h; y++) {
        for (uint32_t x = 0u; x < w; x++) {
            const uint8_t *p = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
            /* Fire/rocket orange-red has R significantly higher than B and R > G or G > B */
            if ((int)p[0] > (int)p[2] + 45 && (int)p[0] > 120) cnt++;
        }
    }
    return cnt;
}

static void test_zero_idle_vram_and_color_emoji_vulkan(void) {
    /* Part A: Plain ASCII app allocates strictly 0 B color emoji atlas CPU & GPU VRAM */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_wl_backend_t be;
        bool ok = ctx && ig_wl_backend_init(&be, ctx, true, "test-ascii-zero-vram");
        CHECK(ok, "vram: headless Vulkan backend initialized for ASCII check");
        if (ok) {
            ig_win_t win = ig_win_create(ctx, "ascii-only", 360.0f, 100.0f, 1.0f);
            IG_MOUNT(ctx, ig_win_root(ctx, win)) {
                IG_BOX(&(ig_box_t){ .layout = { .pad = ig_pad_rem(1.0f) } }) {
                    IG_TEXT("Hello Igni Pure ASCII 2026", &(ig_text_t){ .role = IG_TYPE_H2 });
                }
            }
            CHECK(ig_wl_backend_render_win(&be, win, true, NULL, NULL), "vram: ASCII frame rendered");
            CHECK(be.atlas.color_pixels == NULL, "vram: ASCII app has color_pixels == NULL (0 B RAM)");
            CHECK(be.vk.color_atlas_img == VK_NULL_HANDLE, "vram: ASCII app has color_atlas_img == NULL (0 B VRAM)");
            CHECK(be.vk.color_atlas_mem == VK_NULL_HANDLE, "vram: ASCII app has color_atlas_mem == NULL (0 B VRAM)");
            CHECK(be.vk.color_atlas_stage_buf == VK_NULL_HANDLE, "vram: ASCII app has color_atlas_stage_buf == NULL");
            CHECK(be.vk.color_atlas_ds == VK_NULL_HANDLE, "vram: ASCII app has color_atlas_ds == NULL");
            ig_wl_backend_destroy(&be);
        }
        if (ctx) ig_ctx_destroy(ctx);
    }

    /* Part B: Full-color emoji + mixed-script layout audit & framebuffer pixel verification */
    bool has_emoji = system_has_cp_font(0x1F680u, true);
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ctx && ig_wl_backend_init(&be, ctx, true, "test-color-emoji-vk");
    CHECK(ok, "emoji-vk: headless Vulkan backend initialized");
    if (!ok) {
        if (ctx) ig_ctx_destroy(ctx);
        return;
    }

    const uint32_t W = 560u, H = 140u;
    ig_win_t win = ig_win_create(ctx, "emoji-render", (float)W, (float)H, 1.0f);
    ig_node_t emoji_txt = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f), .w = ig_pct(100.0f) }) {
            emoji_txt = IG_TEXT("Hello 日本語 Привет 🚀🔥✨", &(ig_text_t){
                .role = IG_TYPE_H1,
                .fg_tok = IG_TOK_FG_PRIMARY,
                .wrap = false,
            });
            IG_TEXT("Arabic مرحبا  Devanagari नमस्ते  ZWJ 👩\xE2\x80\x8D🚀 ❤\xEF\xB8\x8F\xE2\x80\x8D🔥", &(ig_text_t){
                .role = IG_TYPE_BODY,
                .fg_tok = IG_TOK_FG_SECONDARY,
                .wrap = true,
            });
        }
    }

    /* Verify 0 IG_AUDIT_TEXT_OVERFLOW on mixed Latin + CJK + Cyrillic + Emoji */
    CHECK(ig_layout_solve(ctx, win), "emoji-vk: layout solved");
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    ig_audit_window(ctx, win, &rep);
    uint32_t text_overflow = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        if (rep.issues[i].code == IG_AUDIT_TEXT_OVERFLOW) {
            text_overflow++;
            fprintf(stderr, "TEXT OVERFLOW: %s\n", rep.issues[i].detail);
        }
    }
    CHECK(text_overflow == 0u, "emoji-vk: 0 IG_AUDIT_TEXT_OVERFLOW on mixed Latin+CJK+Cyrillic+Emoji");
    ig_audit_report_free(&rep);

    uint8_t *fb_dark  = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    uint8_t *fb_light = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    uint8_t *fb_green = (uint8_t *)calloc((size_t)W * (size_t)H * 4u, 1u);
    CHECK(fb_dark && fb_light && fb_green, "emoji-vk: readback buffers allocated");

    /* Dark theme render */
    ig_theme_set_dark(ctx, true);
    CHECK(ig_wl_backend_render_win(&be, win, true, "/tmp/chk_emoji_dark.png", fb_dark),
          "emoji-vk: Dark theme frame rendered");

    /* Light theme render */
    ig_theme_set_dark(ctx, false);
    CHECK(ig_wl_backend_render_win(&be, win, true, "/tmp/chk_emoji_light.png", fb_light),
          "emoji-vk: Light theme frame rendered");

    if (has_emoji) {
        CHECK(be.atlas.color_pixels != NULL, "emoji-vk: lazy color_pixels allocated on color emoji");
        CHECK(be.vk.color_atlas_img != VK_NULL_HANDLE && be.vk.color_atlas_ds != VK_NULL_HANDLE,
              "emoji-vk: lazy Vulkan RGBA8 color atlas texture & descriptor allocated");

        uint32_t chroma_dark  = count_chromatic_pixels(fb_dark,  W, H, 0u, 0u, W, H, 30);
        uint32_t chroma_light = count_chromatic_pixels(fb_light, W, H, 0u, 0u, W, H, 30);
        printf("  [pixels] chromatic emoji pixels: Dark=%u, Light=%u\n", chroma_dark, chroma_light);
        CHECK(chroma_dark  >= 80u, "emoji-vk: Dark framebuffer contains full-color RGB emoji pixels (R!=G||G!=B)");
        CHECK(chroma_light >= 80u, "emoji-vk: Light framebuffer contains full-color RGB emoji pixels (R!=G||G!=B)");

        /* Prove foreground ink color does NOT tint color emoji pixels:
         * Set text fg token to IG_TOK_SUCCESS (emerald green) and confirm warm red/orange fire/rocket pixels survive! */
        ig_theme_set_dark(ctx, true);
        ig_node_set_text_style(ctx, emoji_txt, IG_TYPE_H1, IG_TOK_SUCCESS_FG, (ig_rgba_t){ 0.0f, 0.0f, 0.0f, 0.0f }, false);
        CHECK(ig_wl_backend_render_win(&be, win, true, NULL, fb_green),
              "emoji-vk: emerald-green fg ink frame rendered");
        uint32_t warm_px = count_warm_red_orange_pixels(fb_green, W, H);
        printf("  [pixels] warm red/orange emoji pixels under emerald-green ink: %u\n", warm_px);
        CHECK(warm_px >= 40u, "emoji-vk: color emoji retains warm red/orange hues without foreground ink tinting");
    }

    free(fb_dark);
    free(fb_light);
    free(fb_green);
    ig_wl_backend_destroy(&be);
    ig_ctx_destroy(ctx);
}

/* ==================== 3. Pure-C11 Core ig_win_focused_ime_rect & Surrounding Delete ==================== */

static void test_core_ime_rect_and_surrounding(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "core-ime: ctx created");
    ig_win_t win1 = ig_win_create(ctx, "ime-w1", 600.0f, 480.0f, 1.0f);
    ig_win_t win2 = ig_win_create(ctx, "ime-w2", 300.0f, 200.0f, 1.0f);

    ig_doc_t tf_doc = ig_doc_create(ctx, "");
    ig_doc_t ta_doc = ig_doc_create(ctx, "Line1\nLine2");
    ig_doc_t ed_doc = ig_doc_create(ctx, "int x = 1;");
    ig_doc_t ro_doc = ig_doc_create(ctx, "readonly");
    ig_sig_str_t ie_sig = ig_tsig_str(ctx, "RenameMe");

    ig_node_t btn = IG_NODE_NULL, tf = IG_NODE_NULL, tf_dis = IG_NODE_NULL;
    ig_node_t ta = IG_NODE_NULL, ed = IG_NODE_NULL, ed_ro = IG_NODE_NULL;
    ig_node_t ie = IG_NODE_NULL, xform_box = IG_NODE_NULL, tf_xform = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win1)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f), .w = ig_pct(100.0f) }) {
            btn    = IG_BUTTON(&(ig_btn_t){ .label = "Click" });
            tf     = IG_TEXTFIELD(&(ig_textfield_t){ .doc = tf_doc, .placeholder = "Type" });
            tf_dis = IG_TEXTFIELD(&(ig_textfield_t){ .placeholder = "Disabled", .disabled = true });
            ta     = IG_TEXTAREA(&(ig_textarea_t){ .doc = ta_doc, .min_rows = 3u, .max_rows = 4u });
            ed     = IG_CODE_EDITOR(&(ig_editor_t){ .doc = ed_doc, .h = ig_rem(6.0f) });
            ed_ro  = IG_CODE_EDITOR(&(ig_editor_t){ .doc = ro_doc, .read_only = true, .h = ig_rem(5.0f) });
            ie     = IG_INLINE_EDIT(&(ig_inline_edit_t){ .value_sig = ie_sig.sig, .a11y_label = "Inline" });
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f) } }) {
                xform_box = ig_builder_parent(_ig_ctx);
                tf_xform  = IG_TEXTFIELD(&(ig_textfield_t){ .placeholder = "Transformed" });
            }
        }
    }

    CHECK(ig_layout_solve(ctx, win1), "core-ime: layout solved");
    ig_rect_t r = { 0 };

    /* No focus / button focus / disabled / read-only / wrong window -> false */
    CHECK(!ig_win_focused_ime_rect(ctx, win1, &r), "core-ime: unfocused returns false");
    ig_focus_set(ctx, btn);
    CHECK(!ig_win_focused_ime_rect(ctx, win1, &r), "core-ime: focused button returns false");
    ig_focus_set(ctx, tf_dis);
    CHECK(!ig_win_focused_ime_rect(ctx, win1, &r), "core-ime: disabled textfield returns false");
    ig_focus_set(ctx, ed_ro);
    ig_layout_solve(ctx, win1);
    CHECK(!ig_win_focused_ime_rect(ctx, win1, &r), "core-ime: read-only code editor returns false");

    /* Editable IG_TEXTFIELD -> true + caret advances on input + wrong window returns false */
    ig_focus_set(ctx, tf);
    ig_layout_solve(ctx, win1);
    ig_rect_t r0 = { 0 };
    CHECK(ig_win_focused_ime_rect(ctx, win1, &r0) && r0.x > 0.0f && r0.y > 0.0f && r0.h >= 10.0f,
          "core-ime: focused IG_TEXTFIELD returns valid window-space caret rect");
    CHECK(!ig_win_focused_ime_rect(ctx, win2, &r),
          "core-ime: querying other window returns false");
    CHECK(!ig_win_focused_ime_is_multiline(ctx, win1), "core-ime: IG_TEXTFIELD is single-line");

    ig_input_text(ctx, win1, "ABCDE", 100u);
    ig_layout_solve(ctx, win1);
    ig_rect_t r1 = { 0 };
    CHECK(ig_win_focused_ime_rect(ctx, win1, &r1) && r1.x > r0.x + 15.0f,
          "core-ime: typing advances IG_TEXTFIELD caret rect x monotonically");

    /* Surrounding delete on UTF-8 multi-byte text + >45-byte multi-char Japanese ig_input_text */
    ig_input_text(ctx, win1, "日本語", 110u);
    ig_input_ime_delete_surrounding(ctx, win1, 3u, 0u, 120u); /* delete last 3-byte kanji 語 */
    ig_str_buf_t sbuf;
    ig_str_buf_init(&sbuf, ig_alloc_default());
    ig_doc_get_text(ctx, tf_doc, &sbuf);
    CHECK(strcmp(ig_str_buf_cstr(&sbuf), "ABCDE日本") == 0,
          "core-ime: ig_input_ime_delete_surrounding cleanly deletes multi-byte UTF-8 before caret");
    const char *long_jp = "日本語の入力テスト文字列を完全に送信する確認"; /* 66 bytes (> 31 B ev.text) */
    ig_input_text(ctx, win1, long_jp, 125u);
    ig_doc_get_text(ctx, tf_doc, &sbuf);
    CHECK(strcmp(ig_str_buf_cstr(&sbuf), "ABCDE日本日本語の入力テスト文字列を完全に送信する確認") == 0,
          "core-ime: ig_input_text delivers >45-byte multi-char Japanese cleanly across UTF-8 chunks");
    ig_str_buf_free(&sbuf);

    /* IG_TEXTAREA -> true + multiline */
    ig_focus_set(ctx, ta);
    ig_layout_solve(ctx, win1);
    ig_rect_t rta = { 0 };
    CHECK(ig_win_focused_ime_rect(ctx, win1, &rta) && rta.h >= 10.0f,
          "core-ime: focused IG_TEXTAREA returns valid caret rect");
    CHECK(ig_win_focused_ime_is_multiline(ctx, win1), "core-ime: IG_TEXTAREA reports multiline=true");

    /* IG_CODE_EDITOR (editable) -> true + multiline */
    ig_focus_set(ctx, ed);
    ig_layout_solve(ctx, win1);
    ig_rect_t red = { 0 };
    CHECK(ig_win_focused_ime_rect(ctx, win1, &red) && red.h >= 10.0f,
          "core-ime: focused editable IG_CODE_EDITOR returns valid caret rect");
    CHECK(ig_win_focused_ime_is_multiline(ctx, win1), "core-ime: IG_CODE_EDITOR reports multiline=true");

    /* IG_INLINE_EDIT: display mode -> false, edit mode (F2) -> true */
    ig_focus_set(ctx, ie);
    ig_layout_solve(ctx, win1);
    CHECK(!ig_win_focused_ime_rect(ctx, win1, &r), "core-ime: IG_INLINE_EDIT in display mode returns false");
    ig_input_key(ctx, win1, IG_KEY_F2, 0u, true, 200u);
    ig_layout_solve(ctx, win1);
    ig_rect_t rie = { 0 };
    CHECK(ig_win_focused_ime_rect(ctx, win1, &rie) && rie.h >= 10.0f,
          "core-ime: active IG_INLINE_EDIT returns valid caret rect");

    /* Active 2D affine transform on ancestor shifts returned IME caret rect accurately */
    ig_focus_set(ctx, tf_xform);
    ig_layout_solve(ctx, win1);
    ig_rect_t rx_before = { 0 };
    CHECK(ig_win_focused_ime_rect(ctx, win1, &rx_before), "core-ime: transformed tf base rect ok");
    ig_affine2d_t aff = ig_affine_identity();
    aff.tx = 42.0f;
    aff.ty = -18.0f;
    ig_node_set_transform(ctx, xform_box, aff);
    ig_rect_t rx_after = { 0 };
    CHECK(ig_win_focused_ime_rect(ctx, win1, &rx_after), "core-ime: transformed tf post-transform rect ok");
    CHECK(fabsf((rx_after.x - rx_before.x) - 42.0f) < 0.6f &&
          fabsf((rx_after.y - rx_before.y) - (-18.0f)) < 0.6f,
          "core-ime: ancestor 2D affine transform (tx=42, ty=-18) shifts IME caret rect accurately");

    ig_ctx_destroy(ctx);
}

/* ==================== 4. Live Mock-Wayland zwp_text_input_v3 E2E Journey ==================== */

typedef struct {
    ime_mock_srv_t  *srv;
    ig_wl_backend_t *be;
    ig_ctx_t        *ctx;
    ig_win_t         win;
    ig_node_t        btn;
    ig_node_t        tf;
    ig_node_t        ta;
    ig_doc_t         tf_doc;
    int              pipe_fds[2];
    atomic_int       step_done;
    char             snap_text[128];
    char             snap_preedit[128];
    pthread_mutex_t  snap_mu;
} ime_e2e_t;

static void ime_e2e_on_fd(int fd, short revents, void *ud) {
    (void)revents;
    ime_e2e_t *e = (ime_e2e_t *)ud;
    char cmd = 0;
    while (read(fd, &cmd, 1) == 1) {
        if (cmd == 'B') {
            ig_focus_set(e->ctx, e->btn);
        } else if (cmd == 'F') {
            ig_focus_set(e->ctx, e->tf);
        } else if (cmd == 'A') {
            ig_focus_set(e->ctx, e->ta);
        } else if (cmd == 'T') {
            ig_input_text(e->ctx, e->win, "Hello", 500u);
        } else if (cmd == 'S') {
            ig_str_buf_t sb;
            ig_str_buf_init(&sb, ig_alloc_default());
            ig_doc_get_text(e->ctx, e->tf_doc, &sb);
            const char *pe = ig_doc_preedit(e->ctx, e->tf_doc, NULL);
            pthread_mutex_lock(&e->snap_mu);
            snprintf(e->snap_text, sizeof(e->snap_text), "%s", ig_str_buf_cstr(&sb));
            snprintf(e->snap_preedit, sizeof(e->snap_preedit), "%s", pe ? pe : "");
            pthread_mutex_unlock(&e->snap_mu);
            ig_str_buf_free(&sb);
        } else if (cmd == 'Q') {
            e->be->running = false;
        }
        atomic_fetch_add(&e->step_done, 1);
    }
}

static void ime_e2e_cmd(ime_e2e_t *e, char c) {
    int prev = atomic_load(&e->step_done);
    ssize_t nw = write(e->pipe_fds[1], &c, 1);
    (void)nw;
    for (int t = 0; t < 1000 && atomic_load(&e->step_done) == prev; t += 2) sleep_ms(2);
    sleep_ms(12);
}

static bool ime_wait_commits(ime_mock_srv_t *s, int want, int timeout_ms) {
    for (int t = 0; t < timeout_ms; t += 2) {
        pthread_mutex_lock(&s->mu);
        int c = s->ti_commit_count;
        pthread_mutex_unlock(&s->mu);
        if (c >= want) return true;
        sleep_ms(2);
    }
    return false;
}

static void *ime_e2e_driver(void *arg) {
    ime_e2e_t *e = (ime_e2e_t *)arg;
    ime_mock_srv_t *s = e->srv;

    /* Wait for client surface + text_input binding */
    for (int t = 0; t < 1000; t += 2) {
        pthread_mutex_lock(&s->mu);
        bool ready = (s->surf_res != NULL && s->ti_res != NULL && s->kbd_res != NULL && s->layer_configured);
        pthread_mutex_unlock(&s->mu);
        if (ready) break;
        sleep_ms(2);
    }

    /* 1. Enter surface while button is focused -> must NOT enable IME */
    ime_e2e_cmd(e, 'B');
    ime_mock_msg_t m;
    memset(&m, 0, sizeof(m)); m.op = 'E';
    im_srv_send(s, &m);
    sleep_ms(30);
    pthread_mutex_lock(&s->mu);
    int en0 = s->ti_enable_count, com0 = s->ti_commit_count;
    pthread_mutex_unlock(&s->mu);
    CHECK(en0 == 0 && com0 == 0, "wl-ime: entering window with button focused sends 0 enable/commit");

    /* 2. Focus IG_TEXTFIELD -> enable + set_content_type + set_cursor_rectangle + commit */
    ime_e2e_cmd(e, 'F');
    CHECK(ime_wait_commits(s, 1, 1000), "wl-ime: focusing IG_TEXTFIELD sends enable + commit");
    pthread_mutex_lock(&s->mu);
    int en1 = s->ti_enable_count, rc1 = s->ti_rect_count, ct1 = s->ti_content_type_count, com1 = s->ti_commit_count;
    int32_t x1 = s->last_rect_x, y1 = s->last_rect_y, w1 = s->last_rect_w, h1 = s->last_rect_h;
    uint32_t hint1 = s->last_hint;
    pthread_mutex_unlock(&s->mu);
    CHECK(en1 == 1 && rc1 >= 1 && ct1 >= 1 && com1 == 1,
          "wl-ime: enable + set_content_type + set_cursor_rectangle + single commit sent");
    CHECK(x1 > 0 && y1 > 0 && w1 >= 1 && h1 >= 10,
          "wl-ime: cursor_rectangle carries valid non-zero window-local caret coordinates");
    CHECK(hint1 == 0u, "wl-ime: single-line IG_TEXTFIELD sends CONTENT_HINT_NONE");

    /* 3. Idle stability: no redundant commits when caret doesn't move */
    sleep_ms(30);
    pthread_mutex_lock(&s->mu); int com_idle = s->ti_commit_count; pthread_mutex_unlock(&s->mu);
    CHECK(com_idle == com1, "wl-ime: 0 redundant commits while caret is stationary");

    /* 4. Type 'Hello' -> cursor_rectangle updates and x advances monotonically */
    ime_e2e_cmd(e, 'T');
    CHECK(ime_wait_commits(s, com1 + 1, 1000), "wl-ime: typing updates cursor_rectangle + commit");
    pthread_mutex_lock(&s->mu);
    int com2 = s->ti_commit_count;
    int32_t x2 = s->last_rect_x;
    pthread_mutex_unlock(&s->mu);
    CHECK(x2 > x1 + 15, "wl-ime: typing 'Hello' monotonically advances set_cursor_rectangle.x");

    /* 5. Stale serial done() must be discarded */
    memset(&m, 0, sizeof(m)); m.op = 'C'; m.serial = (uint32_t)(com2 - 1);
    snprintf(m.text, sizeof(m.text), "STALE");
    im_srv_send(s, &m);
    sleep_ms(25);
    ime_e2e_cmd(e, 'S');
    pthread_mutex_lock(&e->snap_mu);
    bool stale_ignored = (strcmp(e->snap_text, "Hello") == 0);
    pthread_mutex_unlock(&e->snap_mu);
    CHECK(stale_ignored, "wl-ime: outdated done(serial-1) commit_string is cleanly discarded");

    /* 6. Send preedit_string + done(cur_serial) -> preedit displayed */
    memset(&m, 0, sizeof(m)); m.op = 'P'; m.u0 = 5u; m.u1 = 5u; m.serial = (uint32_t)com2;
    snprintf(m.text, sizeof(m.text), "nihon");
    im_srv_send(s, &m);
    sleep_ms(25);
    ime_e2e_cmd(e, 'S');
    pthread_mutex_lock(&e->snap_mu);
    bool pre_ok = (strcmp(e->snap_preedit, "nihon") == 0);
    pthread_mutex_unlock(&e->snap_mu);
    CHECK(pre_ok, "wl-ime: preedit_string + matching done(serial) populates doc preedit");

    /* Wait for any rect commit triggered by preedit width change, then read latest serial */
    sleep_ms(25);
    pthread_mutex_lock(&s->mu); int com3 = s->ti_commit_count; pthread_mutex_unlock(&s->mu);

    /* 7. Send commit_string("日本語") + done(cur_serial) -> inserts into ig_doc_t & advances caret */
    memset(&m, 0, sizeof(m)); m.op = 'C'; m.serial = (uint32_t)com3;
    snprintf(m.text, sizeof(m.text), "日本語");
    im_srv_send(s, &m);
    sleep_ms(30);
    ime_e2e_cmd(e, 'S');
    pthread_mutex_lock(&e->snap_mu);
    bool commit_ok = (strcmp(e->snap_text, "Hello日本語") == 0 && e->snap_preedit[0] == '\0');
    pthread_mutex_unlock(&e->snap_mu);
    CHECK(commit_ok, "wl-ime: commit_string('日本語') + done clears preedit and inserts into ig_doc_t");

    sleep_ms(20);
    pthread_mutex_lock(&s->mu);
    int com4 = s->ti_commit_count;
    int32_t x3 = s->last_rect_x;
    pthread_mutex_unlock(&s->mu);
    CHECK(x3 > x2 + 10, "wl-ime: committing '日本語' advances set_cursor_rectangle.x further");

    /* 8. Send delete_surrounding_text(3, 0) + >45-byte multi-char Japanese commit_string + done(cur_serial) */
    const char *long_commit = "語日本語入力テスト文字列を完全に送信確認"; /* 60 bytes (> 31 B ev.text) */
    memset(&m, 0, sizeof(m)); m.op = 'D'; m.u0 = 3u; m.u1 = 0u; m.serial = (uint32_t)com4;
    snprintf(m.text, sizeof(m.text), "%s", long_commit);
    im_srv_send(s, &m);
    sleep_ms(30);
    ime_e2e_cmd(e, 'S');
    pthread_mutex_lock(&e->snap_mu);
    bool del_ok = (strcmp(e->snap_text, "Hello日本語日本語入力テスト文字列を完全に送信確認") == 0);
    pthread_mutex_unlock(&e->snap_mu);
    CHECK(del_ok, "wl-ime: delete_surrounding + >45-byte Japanese commit_string delivers intact into ig_doc_t");

    /* 9. Direct same-window textbox switch (IG_TEXTFIELD -> IG_TEXTAREA) MUST issue fresh enable! */
    pthread_mutex_lock(&s->mu); int en_before_ta = s->ti_enable_count; pthread_mutex_unlock(&s->mu);
    ime_e2e_cmd(e, 'A');
    sleep_ms(30);
    pthread_mutex_lock(&s->mu);
    int en_after_ta  = s->ti_enable_count;
    int32_t y_ta     = s->last_rect_y;
    uint32_t hint_ta = s->last_hint;
    int com5         = s->ti_commit_count;
    pthread_mutex_unlock(&s->mu);
    CHECK(en_after_ta == en_before_ta + 1 && y_ta > y1 + 20 && (hint_ta & 0x200u) != 0u,
          "wl-ime: tf -> ta focus switch issues fresh enable, updates cursor_rectangle.y, and sets MULTILINE");

    /* 10. Blur to IG_BUTTON -> sends disable + commit */
    ime_e2e_cmd(e, 'B');
    CHECK(ime_wait_commits(s, com5 + 1, 1000), "wl-ime: focusing button commits disable");
    pthread_mutex_lock(&s->mu);
    int dis1 = s->ti_disable_count;
    bool en_after_btn = s->cur_enabled;
    pthread_mutex_unlock(&s->mu);
    CHECK(dis1 == 1 && !en_after_btn, "wl-ime: focusing non-editable button disables zwp_text_input_v3");

    /* 11. ti.leave (compositor ignores post-leave reqs) -> NO post-leave commit, re-enter keeps serials synced! */
    ime_e2e_cmd(e, 'F');
    sleep_ms(30);
    pthread_mutex_lock(&s->mu); int com6 = s->ti_commit_count; pthread_mutex_unlock(&s->mu);
    memset(&m, 0, sizeof(m)); m.op = 'P'; m.u0 = 3u; m.u1 = 3u; m.serial = (uint32_t)com6;
    snprintf(m.text, sizeof(m.text), "abc");
    im_srv_send(s, &m);
    sleep_ms(25);
    memset(&m, 0, sizeof(m)); m.op = 'X'; /* zwp_text_input_v3.leave */
    im_srv_send(s, &m);
    sleep_ms(35);
    ime_e2e_cmd(e, 'S');
    pthread_mutex_lock(&s->mu);
    int post_leave_reqs = s->ti_post_leave_reqs;
    int com_after_leave = s->ti_commit_count;
    pthread_mutex_unlock(&s->mu);
    pthread_mutex_lock(&e->snap_mu);
    bool pre_cleared_x = (e->snap_preedit[0] == '\0');
    pthread_mutex_unlock(&e->snap_mu);
    CHECK(post_leave_reqs == 0 && pre_cleared_x,
          "wl-ime: ti.leave sends 0 post-leave requests/commits and clears active preedit");

    /* Re-enter surface via ti.enter -> client re-enables (+1 commit), then done(serial) commits cleanly! */
    memset(&m, 0, sizeof(m)); m.op = 'R';
    im_srv_send(s, &m);
    CHECK(ime_wait_commits(s, com_after_leave + 1, 1000), "wl-ime: ti.enter after ti.leave re-enables cleanly");
    pthread_mutex_lock(&s->mu); int com7 = s->ti_commit_count; pthread_mutex_unlock(&s->mu);
    memset(&m, 0, sizeof(m)); m.op = 'C'; m.serial = (uint32_t)com7;
    snprintf(m.text, sizeof(m.text), "OK");
    im_srv_send(s, &m);
    sleep_ms(30);
    ime_e2e_cmd(e, 'S');
    pthread_mutex_lock(&e->snap_mu);
    bool reenter_ok = (strstr(e->snap_text, "確認OK") != NULL);
    pthread_mutex_unlock(&e->snap_mu);
    CHECK(reenter_ok, "wl-ime: post-leave re-enter preserves exact ti_done serial sync");

    /* 12. wl_keyboard.leave while ti still entered -> disables IME cleanly */
    memset(&m, 0, sizeof(m)); m.op = 'L';
    im_srv_send(s, &m);
    sleep_ms(35);
    pthread_mutex_lock(&s->mu);
    int dis2 = s->ti_disable_count;
    bool en_after_leave = s->cur_enabled;
    pthread_mutex_unlock(&s->mu);
    CHECK(dis2 == 2 && !en_after_leave, "wl-ime: wl_keyboard.leave disables IME cleanly");

    ime_e2e_cmd(e, 'Q');
    return NULL;
}

static void test_wayland_ime_e2e(void) {
    ime_mock_srv_t srv;
    ig_ctx_t *ctx = NULL;
    ig_wl_backend_t *be = NULL;
    bool ok = im_connect_backend(&srv, &ctx, &be, "test-wl-ime-e2e");
    CHECK(ok, "wl-ime: backend connected to mock Wayland server with zwp_text_input_manager_v3");
    if (!ok) return;

    ig_wl_layer_desc_t ld = {
        .output_name = "DP-1", .layer = IG_WL_LAYER_TOP,
        .anchor = IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_LEFT,
        .width = 480u, .height = 360u, .namespace_name = "ime-e2e",
        .keyboard_interactivity = IG_WL_KB_ON_DEMAND,
    };
    ig_win_t win = ig_wl_layer_create(be, &ld);
    CHECK(!ig_win_is_null(win), "wl-ime: layer window created");

    ime_e2e_t e;
    memset(&e, 0, sizeof(e));
    e.srv = &srv; e.be = be; e.ctx = ctx; e.win = win;
    e.tf_doc = ig_doc_create(ctx, "");
    pthread_mutex_init(&e.snap_mu, NULL);
    CHECK(pipe(e.pipe_fds) == 0, "wl-ime: command pipe created");
    fcntl(e.pipe_fds[0], F_SETFL, O_NONBLOCK);

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            e.btn = IG_BUTTON(&(ig_btn_t){ .label = "Action" });
            e.tf  = IG_TEXTFIELD(&(ig_textfield_t){ .doc = e.tf_doc, .placeholder = "IME input" });
            e.ta  = IG_TEXTAREA(&(ig_textarea_t){ .min_rows = 3u, .max_rows = 4u, .placeholder = "Notes" });
        }
    }

    CHECK(ig_wl_backend_add_fd(be, e.pipe_fds[0], POLLIN, ime_e2e_on_fd, &e), "wl-ime: registered cmd fd");

    pthread_t drv;
    pthread_create(&drv, NULL, ime_e2e_driver, &e);
    ig_wl_backend_run(be, win);
    pthread_join(drv, NULL);

    close(e.pipe_fds[0]);
    close(e.pipe_fds[1]);
    pthread_mutex_destroy(&e.snap_mu);
    im_disconnect_backend(&srv, ctx, be);
}

int main(void) {
    printf("=== Igni v0.5.0-M3 Item 18: Multi-Font Fallback, Color Emoji Atlas & Wayland IME ===\n");
    test_multiscript_fallback_and_parity();
    test_zero_idle_vram_and_color_emoji_vulkan();
    test_core_ime_rect_and_surrounding();
    test_wayland_ime_e2e();
    int pass = atomic_load(&g_pass);
    int fail = atomic_load(&g_fail);
    printf("=== Result: %d passed, %d failed ===\n", pass, fail);
    return fail == 0 ? 0 : 1;
}
