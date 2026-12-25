#include <igni/igni.h>
#include <igni/short.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); g_fail++; } \
} while (0)

typedef struct {
    int   input_count;
    int   commit_count;
    float last_input;
    float last_commit;
} slider_cb_log_t;

static void on_slider_input_cb(ig_ctx_t *ctx, float val, void *ud) {
    (void)ctx;
    slider_cb_log_t *log = (slider_cb_log_t *)ud;
    log->input_count++;
    log->last_input = val;
}

static void on_slider_commit_cb(ig_ctx_t *ctx, float val, void *ud) {
    (void)ctx;
    slider_cb_log_t *log = (slider_cb_log_t *)ud;
    log->commit_count++;
    log->last_commit = val;
}

static ig_node_t nth_child(const ig_ctx_t *ctx, ig_node_t parent, uint32_t idx) {
    ig_node_t c = ig_node_first_child(ctx, parent);
    for (uint32_t i = 0u; i < idx && !ig_node_is_null(c); i++) {
        c = ig_node_next_sibling(ctx, c);
    }
    return c;
}

static void assert_centerline_h(ig_ctx_t *ctx, ig_node_t track, const char *tag) {
    ig_node_t rail  = nth_child(ctx, track, 0u);
    ig_node_t lane  = nth_child(ctx, track, 1u);
    ig_node_t thumb = nth_child(ctx, lane,  0u);
    ig_rect_t tr = ig_node_rect(ctx, track);
    ig_rect_t rr = ig_node_rect(ctx, rail);
    ig_rect_t th = ig_node_rect(ctx, thumb);
    float rail_cy  = rr.y + 0.5f * rr.h;
    float thumb_cy = th.y + 0.5f * th.h;
    CHECK(tr.h >= 24.0f && tr.w >= 24.0f, tag);
    CHECK(fabsf(thumb_cy - rail_cy) < 0.01f, tag);
}

static void assert_centerline_v(ig_ctx_t *ctx, ig_node_t track, const char *tag) {
    ig_node_t rail  = nth_child(ctx, track, 0u);
    ig_node_t lane  = nth_child(ctx, track, 1u);
    ig_node_t thumb = nth_child(ctx, lane,  0u);
    ig_rect_t tr = ig_node_rect(ctx, track);
    ig_rect_t rr = ig_node_rect(ctx, rail);
    ig_rect_t th = ig_node_rect(ctx, thumb);
    float rail_cx  = rr.x + 0.5f * rr.w;
    float thumb_cx = th.x + 0.5f * th.w;
    CHECK(tr.w >= 24.0f && tr.h >= 24.0f, tag);
    CHECK(fabsf(thumb_cx - rail_cx) < 0.01f, tag);
}

/* ── 1. Inline Label-Less Slider, .a11y_label, .w = ig_grow(1.0f) & Zero Audit Issues ── */
static void test_inline_labelless_and_audit(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Slider Inline", 640.0f, 360.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_f32_t seek_sig = ig_tsig_f32(ctx, 45.0f);
    ig_sig_f32_t vol_sig  = ig_tsig_f32(ctx, 0.75f);
    ig_sig_f32_t val_only = ig_tsig_f32(ctx, 0.40f);
    ig_node_t row_node    = IG_NODE_NULL;
    ig_node_t seek_track  = IG_NODE_NULL;
    ig_node_t vol_track   = IG_NODE_NULL;
    ig_node_t val_track   = IG_NODE_NULL;

    MOUNT(ctx, root) {
        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {
            ROW(.gap = rem(0.75f), .align_y = IG_CENTER, .w = pct(100.0f)) {
                row_node = ig_builder_parent(ctx);
                TEXT("0:45", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
                seek_track = SLIDER(
                    .a11y_label = "Seek",
                    .value      = seek_sig.sig,
                    .min_val    = 0.0f,
                    .max_val    = 180.0f,
                    .w          = grow(1.0f),
                    .variant    = IG_SLIDER_SLIM
                );
                TEXT("3:00", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
                vol_track = SLIDER(
                    .a11y_label = "Volume",
                    .value      = vol_sig.sig,
                    .w          = rem(8.0f),
                    .variant    = IG_SLIDER_SLIM
                );
            }
            val_track = IG_SLIDER(&(ig_slider_t){
                .a11y_label = "Gain readout",
                .value      = val_only.sig,
                .show_value = true,
            });
        }
    }

    ig_layout_solve(ctx, win);

    /* Label-less slider mounts directly into IG_ROW (no wrapper col / header row!) */
    CHECK(ig_node_eq(ig_node_parent(ctx, seek_track), row_node),
          "label-less IG_SLIDER mounts directly in IG_ROW with zero header row");
    CHECK(ig_node_eq(ig_node_parent(ctx, vol_track), row_node),
          "volume IG_SLIDER mounts directly in IG_ROW with zero header row");

    /* Accessible names decoupled from visible label */
    ig_a11y_info_t sa = {0}, va = {0}, ga = {0};
    CHECK(ig_a11y_get_info(ctx, seek_track, &sa) && sa.role == IG_A11Y_ROLE_SLIDER &&
          sa.label && strcmp(sa.label, "Seek") == 0,
          "seek slider has ROLE_SLIDER and decoupled a11y_label 'Seek'");
    CHECK(ig_a11y_get_info(ctx, vol_track, &va) && va.role == IG_A11Y_ROLE_SLIDER &&
          va.label && strcmp(va.label, "Volume") == 0,
          "volume slider has ROLE_SLIDER and decoupled a11y_label 'Volume'");
    CHECK(ig_a11y_get_info(ctx, val_track, &ga) && ga.role == IG_A11Y_ROLE_SLIDER &&
          ga.label && strcmp(ga.label, "Gain readout") == 0,
          "show_value-only slider preserves decoupled a11y_label");

    /* Explicit sizing: grow(1.0f) fills remaining space, rem(8.0f) is exact 8rem */
    ig_rect_t sr = ig_node_rect(ctx, seek_track);
    ig_rect_t vr = ig_node_rect(ctx, vol_track);
    float rem_px = ig_ctx_tokens(ctx)->rem_px;
    CHECK(sr.w > 200.0f, "seek slider with .w = ig_grow(1.0f) flex-grows inside IG_ROW");
    CHECK(fabsf(vr.w - 8.0f * rem_px) < 1.0f, "volume slider with .w = ig_rem(8.0f) honors explicit width");

    /* Full WCAG / hit-target / duplicate-label window audit must pass with 0 issues */
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool ok = ig_audit_window(ctx, win, &rep);
    if (!ok || rep.count > 0u) {
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  audit issue[%u]: %s — %s\n",
                    i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
        }
    }
    CHECK(ok && rep.count == 0u, "inline label-less sliders pass ig_audit_window with 0 WCAG/duplicate-label issues");
    ig_audit_report_free(&rep);

    ig_ctx_destroy(ctx);
}

/* ── 2. Exact Mathematical Thumb-Center-to-Rail-Center Alignment Across Fonts & DPIs ── */
static void test_centerline_alignment_matrix(void) {
    static const float k_fonts[3] = { 14.0f, 16.0f, 22.0f };
    static const float k_dpis[3]  = { 1.0f, 1.25f, 1.5f };

    for (uint32_t fi = 0u; fi < 3u; fi++) {
        for (uint32_t di = 0u; di < 3u; di++) {
            ig_ctx_t *ctx = ig_ctx_create();
            ig_theme_set_base_font(ctx, k_fonts[fi]);
            ig_theme_commit_pending(ctx);
            ig_win_t  win  = ig_win_create(ctx, "Centerline", 720.0f, 480.0f, k_dpis[di]);
            ig_node_t root = ig_win_root(ctx, win);

            ig_sig_f32_t v0 = ig_tsig_f32(ctx, 0.35f);
            ig_sig_f32_t v1 = ig_tsig_f32(ctx, 0.60f);
            ig_sig_f32_t v2 = ig_tsig_f32(ctx, 0.50f);
            ig_sig_f32_t v3 = ig_tsig_f32(ctx, 0.25f);
            ig_node_t h_def = IG_NODE_NULL, h_slim = IG_NODE_NULL;
            ig_node_t v_def = IG_NODE_NULL, v_slim = IG_NODE_NULL;

            MOUNT(ctx, root) {
                COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {
                    h_def  = SLIDER(.label = "Default H", .value = v0.sig, .variant = IG_SLIDER_DEFAULT);
                    h_slim = SLIDER(.a11y_label = "Slim H", .value = v1.sig, .variant = IG_SLIDER_SLIM);
                    ROW(.gap = rem(1.5f)) {
                        v_def  = SLIDER_V(.label = "Def V", .value = v2.sig, .h = rem(6.0f));
                        v_slim = SLIDER_V(.a11y_label = "Slim V", .value = v3.sig, .h = rem(6.0f),
                                          .variant = IG_SLIDER_SLIM);
                    }
                }
            }

            ig_layout_solve(ctx, win);
            assert_centerline_h(ctx, h_def,  "IG_SLIDER_DEFAULT thumb Y center == rail Y center");
            assert_centerline_h(ctx, h_slim, "IG_SLIDER_SLIM thumb Y center == rail Y center");
            assert_centerline_v(ctx, v_def,  "IG_SLIDER_V DEFAULT thumb X center == rail X center");
            assert_centerline_v(ctx, v_slim, "IG_SLIDER_V SLIM thumb X center == rail X center");

            /* Slim rail thickness == ~0.25rem */
            ig_node_t slim_rail = nth_child(ctx, h_slim, 0u);
            ig_rect_t srr = ig_node_rect(ctx, slim_rail);
            float rem_px = ig_ctx_tokens(ctx)->rem_px;
            CHECK(fabsf(srr.h - 0.25f * rem_px) < 0.25f, "IG_SLIDER_SLIM rail height is ~0.25rem");

            ig_ctx_destroy(ctx);
        }
    }
}

/* ── 3. Slim Hover/Focus/Drag Scale & Buffered Track Execute With 0 Layout Passes ── */
static void test_slim_hover_buffered_zero_layout(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Slim Zero Layout", 640.0f, 360.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_f32_t pos_sig = ig_tsig_f32(ctx, 20.0f);
    ig_sig_f32_t buf_sig = ig_tsig_f32(ctx, 40.0f);
    ig_sig_f32_t vpos    = ig_tsig_f32(ctx, 0.30f);
    ig_sig_f32_t vbuf    = ig_tsig_f32(ctx, 0.70f);
    ig_node_t    h_track = IG_NODE_NULL;
    ig_node_t    v_track = IG_NODE_NULL;

    MOUNT(ctx, root) {
        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {
            h_track = SLIDER(
                .a11y_label   = "Media Seek",
                .value        = pos_sig.sig,
                .buffered_sig = buf_sig.sig,
                .min_val      = 0.0f,
                .max_val      = 100.0f,
                .variant      = IG_SLIDER_SLIM
            );
            v_track = SLIDER_V(
                .a11y_label   = "Vertical Buffer",
                .value        = vpos.sig,
                .buffered_sig = vbuf.sig,
                .h            = rem(6.0f),
                .variant      = IG_SLIDER_SLIM
            );
        }
    }

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, true);
    uint64_t lp0 = ig_layout_pass_count(ctx);

    ig_node_t h_rail     = nth_child(ctx, h_track, 0u);
    ig_node_t h_buf_fill = nth_child(ctx, h_rail,  0u);
    ig_node_t h_lane     = nth_child(ctx, h_track, 1u);
    ig_node_t h_thumb    = nth_child(ctx, h_lane,  0u);
    ig_rect_t hr         = ig_node_rect(ctx, h_track);
    float hx = hr.x + hr.w * 0.5f;
    float hy = hr.y + hr.h * 0.5f;

    /* Rest state: no scale transform */
    const ig_style_t *st_rest = ig_node_get_style(ctx, h_thumb);
    CHECK(st_rest && !st_rest->has_transform, "SLIM thumb starts at rest with no transform");

    /* Hover: thumb scales up via GPU 2D transform, 0 layout passes */
    ig_input_pointer_move(ctx, win, hx, hy, 10u);
    ig_render_plan_compile(ctx, win, &plan, false);
    const ig_style_t *st_hov = ig_node_get_style(ctx, h_thumb);
    CHECK(st_hov && st_hov->has_transform && st_hov->transform.sx > 1.10f && st_hov->transform.sy > 1.10f,
          "SLIM thumb scales up on hover via 2D transform");
    CHECK(ig_layout_pass_count(ctx) == lp0, "SLIM hover scale causes 0 layout passes");

    /* Drag: thumb scales up further, 0 layout passes */
    ig_input_pointer_down(ctx, win, hx, hy, IG_MOUSE_LEFT, 20u);
    ig_render_plan_compile(ctx, win, &plan, false);
    const ig_style_t *st_drag = ig_node_get_style(ctx, h_thumb);
    CHECK(st_drag && st_drag->has_transform && st_drag->transform.sx > 1.20f,
          "SLIM thumb scales further on active drag");
    CHECK(ig_layout_pass_count(ctx) == lp0, "SLIM drag scale causes 0 layout passes");

    ig_input_pointer_up(ctx, win, hx, hy, IG_MOUSE_LEFT, 30u);
    ig_input_pointer_move(ctx, win, 2.0f, 2.0f, 40u);

    /* Focus: thumb scales up on keyboard focus, 0 layout passes */
    ig_focus_set(ctx, h_track);
    const ig_style_t *st_foc = ig_node_get_style(ctx, h_thumb);
    CHECK(st_foc && st_foc->has_transform && st_foc->transform.sx > 1.10f,
          "SLIM thumb scales up on keyboard focus");
    CHECK(ig_layout_pass_count(ctx) == lp0, "SLIM focus scale causes 0 layout passes");

    /* Buffered secondary track updates across 60 frames with 0 layout passes */
    for (int i = 1; i <= 60; i++) {
        ig_sig_set_f32(ctx, buf_sig.sig, (float)i * (100.0f / 60.0f));
        ig_sig_set_f32(ctx, vbuf.sig, (float)i / 60.0f);
    }
    ig_render_plan_compile(ctx, win, &plan, false);
    const ig_style_t *bst_h = ig_node_get_style(ctx, h_buf_fill);
    ig_node_t v_rail     = nth_child(ctx, v_track, 0u);
    ig_node_t v_buf_fill = nth_child(ctx, v_rail,  0u);
    const ig_style_t *bst_v = ig_node_get_style(ctx, v_buf_fill);
    CHECK(bst_h && bst_h->use_paint_frac && fabsf(bst_h->paint_w_frac - 1.0f) < 1e-4f,
          "horizontal buffered_sig updates paint_w_frac");
    CHECK(bst_v && bst_v->use_paint_frac && bst_v->paint_from_bottom && fabsf(bst_v->paint_h_frac - 1.0f) < 1e-4f,
          "vertical buffered_sig updates paint_h_frac from bottom");
    CHECK(ig_layout_pass_count(ctx) == lp0, "buffered_sig updates execute with layout_passes_delta == 0");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ── 4. Programmatic 60 Hz Ticks vs User-Only .on_input / .on_commit (Zero Feedback Loops) ── */
static void test_user_only_callbacks_and_no_feedback_loop(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Slider Callbacks", 640.0f, 360.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_f32_t    pos_sig = ig_tsig_f32(ctx, 0.0f);
    ig_sig_f32_t    v_sig   = ig_tsig_f32(ctx, 0.5f);
    slider_cb_log_t h_log   = {0};
    slider_cb_log_t v_log   = {0};
    ig_node_t       h_track = IG_NODE_NULL;
    ig_node_t       v_track = IG_NODE_NULL;

    MOUNT(ctx, root) {
        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {
            h_track = SLIDER(
                .a11y_label = "Playback Seek",
                .value      = pos_sig.sig,
                .min_val    = 0.0f,
                .max_val    = 240.0f,
                .step       = 5.0f,
                .variant    = IG_SLIDER_SLIM,
                .on_input   = on_slider_input_cb,
                .on_commit  = on_slider_commit_cb,
                .ud         = &h_log
            );
            v_track = SLIDER_V(
                .a11y_label = "Master Fader",
                .value      = v_sig.sig,
                .min_val    = 0.0f,
                .max_val    = 1.0f,
                .step       = 0.1f,
                .h          = rem(6.0f),
                .variant    = IG_SLIDER_SLIM,
                .on_input   = on_slider_input_cb,
                .on_commit  = on_slider_commit_cb,
                .ud         = &v_log
            );
        }
    }

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, true);
    uint64_t lp0 = ig_layout_pass_count(ctx);

    /* 60 Hz programmatic ticks: MUST NEVER fire on_input or on_commit, and 0 layout passes! */
    for (int f = 1; f <= 60; f++) {
        ig_sig_set_f32(ctx, pos_sig.sig, (float)f * 2.0f);
        ig_sig_set_f32(ctx, v_sig.sig,   0.1f + (float)f * 0.01f);
    }
    ig_render_plan_compile(ctx, win, &plan, false);
    CHECK(h_log.input_count == 0 && h_log.commit_count == 0,
          "60 Hz programmatic ticks fire on_input==0 and on_commit==0 on IG_SLIDER");
    CHECK(v_log.input_count == 0 && v_log.commit_count == 0,
          "60 Hz programmatic ticks fire on_input==0 and on_commit==0 on IG_SLIDER_V");
    CHECK(ig_layout_pass_count(ctx) == lp0,
          "60 Hz programmatic slider ticks execute with layout_passes_delta == 0");

    /* Verify visual track actually reflects programmatic value 120.0 / 240.0 = 0.5 */
    ig_node_t h_rail = nth_child(ctx, h_track, 0u);
    ig_node_t h_fill = nth_child(ctx, h_rail,  0u);
    const ig_style_t *fst = ig_node_get_style(ctx, h_fill);
    CHECK(fst && fst->use_paint_frac && fabsf(fst->paint_w_frac - 0.5f) < 0.01f,
          "programmatic tick visually updates slider fill to 0.5");

    /* User drag on horizontal slider: down + 4 moves + mid-drag external tick + up */
    ig_rect_t hr = ig_node_rect(ctx, h_track);
    float cy = hr.y + 0.5f * hr.h;
    float x0 = hr.x + hr.w * 0.25f;
    ig_input_pointer_move(ctx, win, x0, cy, 100u);
    ig_input_pointer_down(ctx, win, x0, cy, IG_MOUSE_LEFT, 110u);
    CHECK(h_log.input_count == 1 && h_log.commit_count == 0,
          "pointer down fires on_input once and does not fire on_commit");

    float last_x = x0;
    for (int k = 1; k <= 4; k++) {
        last_x = hr.x + hr.w * (0.25f + 0.12f * (float)k);
        ig_input_pointer_move(ctx, win, last_x, cy, (uint64_t)(110 + k * 10));
    }
    CHECK(h_log.input_count == 5 && h_log.commit_count == 0,
          "pointer drag moves fire on_input continuously with commit still 0");

    /* Background 60 Hz playback tick during active user drag must NOT snap thumb back or fire callbacks */
    float drag_val_before = h_log.last_input;
    ig_sig_set_f32(ctx, pos_sig.sig, 12.0f);
    CHECK(h_log.input_count == 5 && h_log.commit_count == 0,
          "background tick during drag fires neither on_input nor on_commit");
    const ig_style_t *fst_mid = ig_node_get_style(ctx, h_fill);
    CHECK(fst_mid && fst_mid->paint_w_frac > 0.50f,
          "background tick during active drag yields so thumb does not jump back");

    ig_input_pointer_up(ctx, win, last_x, cy, IG_MOUSE_LEFT, 160u);
    CHECK(h_log.commit_count == 1 && fabsf(h_log.last_commit - drag_val_before) < 0.01f,
          "pointer release fires on_commit exactly once with final drag value");

    /* Keyboard Arrow / Home / End fires BOTH on_input and on_commit */
    ig_sig_set_f32(ctx, pos_sig.sig, 100.0f);
    ig_focus_set(ctx, h_track);
    int in_before  = h_log.input_count;
    int com_before = h_log.commit_count;
    ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 170u);
    CHECK(h_log.input_count == in_before + 1 && h_log.commit_count == com_before + 1,
          "keyboard Right fires both on_input and on_commit");
    CHECK(fabsf(ig_sig_get_f32(ctx, pos_sig.sig) - 105.0f) < 0.01f,
          "keyboard Right steps value by .step (100 -> 105)");

    ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 180u);
    CHECK(h_log.input_count == in_before + 2 && h_log.commit_count == com_before + 2 &&
          fabsf(ig_sig_get_f32(ctx, pos_sig.sig) - 0.0f) < 0.01f,
          "keyboard Home jumps to min_val and fires on_input + on_commit");

    /* Vertical slider drag & keyboard callbacks */
    ig_rect_t vr = ig_node_rect(ctx, v_track);
    float cx = vr.x + 0.5f * vr.w;
    ig_input_pointer_move(ctx, win, cx, vr.y + vr.h * 0.25f, 200u);
    ig_input_pointer_down(ctx, win, cx, vr.y + vr.h * 0.25f, IG_MOUSE_LEFT, 210u);
    ig_input_pointer_move(ctx, win, cx, vr.y + vr.h * 0.15f, 220u);
    ig_input_pointer_up(ctx, win, cx, vr.y + vr.h * 0.15f, IG_MOUSE_LEFT, 230u);
    CHECK(v_log.input_count == 2 && v_log.commit_count == 1 && v_log.last_commit > 0.70f,
          "IG_SLIDER_V drag fires on_input on scrub and on_commit on release");

    ig_focus_set(ctx, v_track);
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 240u);
    CHECK(v_log.input_count == 3 && v_log.commit_count == 2,
          "IG_SLIDER_V keyboard Down fires both on_input and on_commit");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

int main(void) {
    test_inline_labelless_and_audit();
    test_centerline_alignment_matrix();
    test_slim_hover_buffered_zero_layout();
    test_user_only_callbacks_and_no_feedback_loop();

    printf("test_v5_m2_slider: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
