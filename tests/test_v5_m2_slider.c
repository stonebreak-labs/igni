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

typedef struct {
    ig_scope_t scope;
    int        input_count;
    int        commit_count;
} uaf_dispose_ud_t;

static void on_input_dispose_scope_cb(ig_ctx_t *ctx, float val, void *ud) {
    (void)val;
    uaf_dispose_ud_t *d = (uaf_dispose_ud_t *)ud;
    d->input_count++;
    if (!ig_scope_is_null(d->scope)) {
        ig_scope_t sc = d->scope;
        d->scope = IG_SCOPE_NULL;
        ig_scope_dispose(ctx, sc);
    }
}

static void on_commit_uaf_guard_cb(ig_ctx_t *ctx, float val, void *ud) {
    (void)ctx; (void)val;
    uaf_dispose_ud_t *d = (uaf_dispose_ud_t *)ud;
    d->commit_count++;
}

/* ── 5. Adversarial Regressions: UAF-on-unmount, Right-Click, Capture Loss & Post-Drag Reconcile ── */
static void test_uaf_unmount_and_pointer_edge_cases(void) {
    /* 5a. Scope disposal inside on_input on pointer_down (must be 0 ASan UAF) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "UAF Down", 480.0f, 240.0f, 1.0f);
        ig_scope_t child_sc = ig_scope_create(ctx, ctx ? ig_scope_current(ctx) : IG_SCOPE_NULL);
        ig_sig_f32_t sv = ig_tsig_f32(ctx, 0.25f);
        uaf_dispose_ud_t u = { .scope = child_sc, .input_count = 0, .commit_count = 0 };
        ig_node_t track = IG_NODE_NULL;

        ig_scope_push(ctx, child_sc);
        MOUNT(ctx, ig_win_root(ctx, win)) {
            track = SLIDER(
                .a11y_label = "Unmount Down",
                .value      = sv.sig,
                .variant    = IG_SLIDER_SLIM,
                .on_input   = on_input_dispose_scope_cb,
                .on_commit  = on_commit_uaf_guard_cb,
                .ud         = &u
            );
        }
        ig_scope_pop(ctx);

        ig_layout_solve(ctx, win);
        ig_rect_t tr = ig_node_rect(ctx, track);
        ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.6f, tr.y + tr.h * 0.5f, IG_MOUSE_LEFT, 10u);
        CHECK(u.input_count == 1 && u.commit_count == 0 && !ig_node_is_alive(ctx, track),
              "scope dispose inside pointer_down on_input cleanly unmounts with 0 UAF");
        ig_ctx_destroy(ctx);
    }

    /* 5b. Scope disposal inside on_input on IG_KEY_RIGHT (must not call on_commit after unmount) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "UAF Key", 480.0f, 240.0f, 1.0f);
        ig_scope_t child_sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_sig_f32_t sv = ig_tsig_f32(ctx, 0.25f);
        uaf_dispose_ud_t u = { .scope = child_sc, .input_count = 0, .commit_count = 0 };
        ig_node_t track = IG_NODE_NULL;

        ig_scope_push(ctx, child_sc);
        MOUNT(ctx, ig_win_root(ctx, win)) {
            track = SLIDER(
                .a11y_label = "Unmount Key",
                .value      = sv.sig,
                .variant    = IG_SLIDER_SLIM,
                .on_input   = on_input_dispose_scope_cb,
                .on_commit  = on_commit_uaf_guard_cb,
                .ud         = &u
            );
        }
        ig_scope_pop(ctx);

        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, track);
        ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 20u);
        CHECK(u.input_count == 1 && u.commit_count == 0 && !ig_node_is_alive(ctx, track),
              "scope dispose inside IG_KEY_RIGHT on_input skips on_commit with 0 UAF");
        ig_ctx_destroy(ctx);
    }

    /* 5c. Right/middle click ignored + external capture loss recovery + post-drag reconcile */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Edge Cases", 480.0f, 240.0f, 1.0f);
        ig_sig_f32_t sv = ig_tsig_f32(ctx, 0.50f);
        slider_cb_log_t log = {0};
        ig_node_t track = IG_NODE_NULL;

        MOUNT(ctx, ig_win_root(ctx, win)) {
            COL(.pad = pad_rem(1.0f), .w = pct(100.0f)) {
                track = SLIDER(
                    .a11y_label = "Edge Seek",
                    .value      = sv.sig,
                    .variant    = IG_SLIDER_SLIM,
                    .on_input   = on_slider_input_cb,
                    .on_commit  = on_slider_commit_cb,
                    .ud         = &log
                );
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t tr = ig_node_rect(ctx, track);
        float cx = tr.x + tr.w * 0.80f;
        float cy = tr.y + tr.h * 0.50f;

        /* Right-click and middle-click must NOT hijack slider */
        ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_RIGHT, 30u);
        ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_RIGHT, 35u);
        ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_MIDDLE, 40u);
        ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_MIDDLE, 45u);
        CHECK(log.input_count == 0 && log.commit_count == 0 &&
              fabsf(ig_sig_get_f32(ctx, sv.sig) - 0.50f) < 1e-4f &&
              ig_node_is_null(ig_pointer_captured_node(ctx)),
              "right/middle clicks never hijack slider value or capture");

        /* External pointer capture loss mid-drag must clear dragging so future ticks apply */
        ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.20f, cy, IG_MOUSE_LEFT, 50u);
        ig_pointer_release(ctx); /* external capture steal/release without pointer_up */
        ig_sig_set_f32(ctx, sv.sig, 0.90f);
        ig_node_t rail = nth_child(ctx, track, 0u);
        ig_node_t fill = nth_child(ctx, rail,  0u);
        const ig_style_t *fst_rec = ig_node_get_style(ctx, fill);
        CHECK(fst_rec && fabsf(fst_rec->paint_w_frac - 0.90f) < 0.02f,
              "external capture loss clears dragging so programmatic ticks resume updating visual");

        /* Post-drag visual/signal reconciliation when background tick mutates val_sig during drag */
        ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.80f, cy, IG_MOUSE_LEFT, 60u);
        ig_sig_set_f32(ctx, sv.sig, 0.15f); /* background tick during drag */
        ig_input_pointer_up(ctx, win, tr.x + tr.w * 0.80f, cy, IG_MOUSE_LEFT, 70u);
        const ig_style_t *fst_post = ig_node_get_style(ctx, fill);
        CHECK(fst_post && fabsf(fst_post->paint_w_frac - 0.15f) < 0.02f,
              "post-drag pointer_up reconciles visual fill to val_sig when on_commit leaves it unchanged");

        ig_ctx_destroy(ctx);
    }
}

/* ── 6. 10 px Base Font WCAG Audit & Labeled IG_SLIDER_V .h = ig_pct(100.0f) ── */
static void test_small_font_wcag_and_pct_height_vertical(void) {
    /* 6a. 10 px font: all 4 variants pass ig_audit_window with 0 HIT_TARGET_SMALL defects */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_theme_set_base_font(ctx, 10.0f);
        ig_theme_commit_pending(ctx);
        ig_win_t win = ig_win_create(ctx, "10px WCAG", 480.0f, 360.0f, 1.0f);

        ig_sig_f32_t s0 = ig_tsig_f32(ctx, 0.30f);
        ig_sig_f32_t s1 = ig_tsig_f32(ctx, 0.65f);
        ig_sig_f32_t s2 = ig_tsig_f32(ctx, 0.50f);
        ig_sig_f32_t s3 = ig_tsig_f32(ctx, 0.75f);
        ig_node_t h_def = IG_NODE_NULL, h_slim = IG_NODE_NULL;
        ig_node_t v_def = IG_NODE_NULL, v_slim = IG_NODE_NULL;

        MOUNT(ctx, ig_win_root(ctx, win)) {
            COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {
                h_def  = SLIDER(.label = "H Def 10px", .value = s0.sig);
                h_slim = SLIDER(.a11y_label = "H Slim 10px", .value = s1.sig, .variant = IG_SLIDER_SLIM);
                ROW(.gap = rem(1.5f)) {
                    v_def  = SLIDER_V(.label = "V Def", .value = s2.sig, .h = rem(6.0f));
                    v_slim = SLIDER_V(.a11y_label = "V Slim 10px", .value = s3.sig, .h = rem(6.0f),
                                      .variant = IG_SLIDER_SLIM);
                }
            }
        }
        ig_layout_solve(ctx, win);
        assert_centerline_h(ctx, h_def,  "10px IG_SLIDER_DEFAULT >=24px & centered");
        assert_centerline_h(ctx, h_slim, "10px IG_SLIDER_SLIM >=24px & centered");
        assert_centerline_v(ctx, v_def,  "10px IG_SLIDER_V DEFAULT >=24px & centered");
        assert_centerline_v(ctx, v_slim, "10px IG_SLIDER_V SLIM >=24px & centered");

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        bool ok = ig_audit_window(ctx, win, &rep);
        if (!ok || rep.count > 0u) {
            for (uint32_t i = 0u; i < rep.count; i++) {
                fprintf(stderr, "  10px audit[%u]: %s — %s\n",
                        i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
            }
        }
        CHECK(ok && rep.count == 0u, "10px base font sliders pass ig_audit_window with 0 HIT_TARGET_SMALL");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 6b. Labeled IG_SLIDER_V with .h = ig_pct(100.0f) fills container without collapsing */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Pct Height V", 400.0f, 320.0f, 1.0f);
        ig_sig_f32_t sv = ig_tsig_f32(ctx, 0.60f);
        ig_node_t v_track = IG_NODE_NULL;

        MOUNT(ctx, ig_win_root(ctx, win)) {
            BOX(.layout = { .w = rem(8.0f), .h = rem(16.0f), .dir = IG_DIR_COL }) {
                v_track = SLIDER_V(.label = "EQ", .value = sv.sig, .h = pct(100.0f));
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t tr = ig_node_rect(ctx, v_track);
        ig_rect_t wr = ig_node_rect(ctx, ig_node_parent(ctx, v_track));
        CHECK(wr.h > 200.0f && tr.h > 120.0f,
              "labeled IG_SLIDER_V with .h = ig_pct(100.0f) expands cleanly without collapsing");
        assert_centerline_v(ctx, v_track, "labeled pct(100%) IG_SLIDER_V thumb X == rail X");
        ig_ctx_destroy(ctx);
    }
}

/* ── 7. Scoped Subtree Accent (0 B hot_slab, 0 layout passes, sibling isolation, all 4 presets + HC) ── */
static void test_custom_vec_icon_paint(ig_path_t *fill_path, ig_path_t *stroke_path,
                                       float *stroke_w, ig_rgba_t fg, void *ud) {
    (void)fg;
    (void)ud;
    *stroke_w = 2.0f;
    ig_path_move_to(fill_path, 6.0f, 5.0f);
    ig_path_line_to(fill_path, 19.0f, 12.0f);
    ig_path_line_to(fill_path, 6.0f, 19.0f);
    ig_path_close(fill_path);
    ig_path_move_to(stroke_path, 4.0f, 4.0f);
    ig_path_line_to(stroke_path, 20.0f, 20.0f);
}

static bool rgba_near(ig_rgba_t a, ig_rgba_t b, float eps) {
    return fabsf(a.r - b.r) <= eps && fabsf(a.g - b.g) <= eps &&
           fabsf(a.b - b.b) <= eps && fabsf(a.a - b.a) <= eps;
}

static const ig_render_cmd_t *find_cmd_for(const ig_render_plan_t *plan, ig_node_t node,
                                           ig_cmd_kind_t kind, bool focus_ring) {
    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        const ig_render_cmd_t *c = &plan->cmds[i];
        if (!ig_node_eq(c->node, node) || c->kind != kind) continue;
        if (kind == IG_CMD_RECT) {
            bool is_fr = (c->bg_kind == IG_BG_NONE && fabsf(c->border_w - 2.0f) < 0.01f);
            if (is_fr != focus_ring) continue;
        }
        return c;
    }
    return NULL;
}

static void test_scoped_subtree_accent_and_slim_rail(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Scoped Accent", 760.0f, 540.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    const ig_rgba_t c_coral = ig_rgba_hex("#ff5c5c", 1.0f);
    const ig_rgba_t c_mint  = ig_rgba_hex("#2ee59d", 1.0f);
    ig_sig_rgba_t acc_sig   = ig_tsig_rgba(ctx, c_coral);
    ig_sig_f32_t  s_in_v    = ig_tsig_f32(ctx, 0.55f);
    ig_sig_f32_t  s_out_v   = ig_tsig_f32(ctx, 0.45f);
    ig_sig_f32_t  p_in_v    = ig_tsig_f32(ctx, 0.70f);

    ig_node_t scope_box = IG_NODE_NULL;
    ig_node_t sl_in = IG_NODE_NULL, sl_out = IG_NODE_NULL;
    ig_node_t ib_builtin_in = IG_NODE_NULL, ib_vec_in = IG_NODE_NULL, btn_in = IG_NODE_NULL;
    ig_node_t ib_builtin_out = IG_NODE_NULL, btn_out = IG_NODE_NULL;
    ig_node_t pb_in = IG_NODE_NULL, pr_in = IG_NODE_NULL;
    ig_scope_t dyn_scope = ig_scope_create(ctx, ig_scope_current(ctx));

    MOUNT(ctx, root) {
        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {
            /* Subtree A: reactive scoped accent via .style.accent_sig */
            ig_scope_push(ctx, dyn_scope);
            BOX(.layout = { .dir = IG_DIR_COL, .gap = rem(0.60f), .pad = pad_rem(0.75f), .w = pct(100.0f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.6f,
                            .inner_rim = 0.145f, .accent_sig = acc_sig.sig }) {
                scope_box = ig_builder_parent(ctx);
                sl_in = SLIDER(.a11y_label = "Scoped Seek", .value = s_in_v.sig, .variant = IG_SLIDER_SLIM);
                ROW(.gap = rem(0.50f)) {
                    ib_builtin_in = ICON_BUTTON(.icon = IG_ICON_PLAY, .a11y_label = "Scoped Play",
                                                .variant = IG_BTN_TINTED, .tone = IG_TONE_ACCENT);
                    ib_vec_in     = ICON_BUTTON(.a11y_label = "Scoped Custom Vec",
                                                .variant = IG_BTN_TINTED, .tone = IG_TONE_ACCENT,
                                                .on_paint_vec = test_custom_vec_icon_paint);
                    btn_in        = BUTTON(.label = "Scoped Action", .variant = IG_BTN_TINTED,
                                           .tone = IG_TONE_ACCENT);
                }
                pb_in = PROGRESS_BAR(.label = "Scoped Progress", .value = p_in_v.sig, .tone = IG_TONE_ACCENT);
                pr_in = PROGRESS_RING(.label = "Scoped Ring", .value = p_in_v.sig, .tone = IG_TONE_ACCENT);
            }
            ig_scope_pop(ctx);

            /* Subtree B: sibling outside accent scope MUST keep global ctx->tokens.accent */
            BOX(.layout = { .dir = IG_DIR_COL, .gap = rem(0.60f), .pad = pad_rem(0.75f), .w = pct(100.0f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.6f, .inner_rim = 0.145f }) {
                sl_out = SLIDER(.a11y_label = "Global Seek", .value = s_out_v.sig, .variant = IG_SLIDER_SLIM);
                ROW(.gap = rem(0.50f)) {
                    ib_builtin_out = ICON_BUTTON(.icon = IG_ICON_PLAY, .a11y_label = "Global Play",
                                                 .variant = IG_BTN_TINTED, .tone = IG_TONE_ACCENT);
                    btn_out        = BUTTON(.label = "Global Action", .variant = IG_BTN_TINTED,
                                            .tone = IG_TONE_ACCENT);
                }
            }
        }
    }

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_layout_solve(ctx, win);

    /* Put keyboard focus on scoped button to check scoped focus_ring in render plan */
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 5u);
    ig_focus_set(ctx, btn_in);
    ig_render_plan_compile(ctx, win, &plan, true);

    ig_tokens_t tok_coral;
    ig_tokens_build(&tok_coral, ig_ctx_theme(ctx), &c_coral);
    const ig_tokens_t *tok_global = ig_ctx_tokens(ctx);

    /* Resolve descendant nodes inside sliders & buttons */
    ig_node_t sl_in_rail   = nth_child(ctx, sl_in, 0u);
    ig_node_t sl_in_fill   = nth_child(ctx, sl_in_rail, 0u);
    ig_node_t sl_in_thumb  = nth_child(ctx, nth_child(ctx, sl_in, 1u), 0u);
    ig_node_t sl_out_rail  = nth_child(ctx, sl_out, 0u);
    ig_node_t sl_out_fill  = nth_child(ctx, sl_out_rail, 0u);
    ig_node_t sl_out_thumb = nth_child(ctx, nth_child(ctx, sl_out, 1u), 0u);
    ig_node_t ic_in        = nth_child(ctx, ib_builtin_in, 0u);
    ig_node_t ic_out       = nth_child(ctx, ib_builtin_out, 0u);
    ig_node_t vec_wrap     = nth_child(ctx, ib_vec_in, 0u);
    ig_node_t vec_fill_n   = nth_child(ctx, vec_wrap, 0u);
    ig_node_t vec_stroke_n = nth_child(ctx, vec_wrap, 1u);
    ig_node_t pb_fill_in   = nth_child(ctx, pb_in, 0u);

    /* Verify IG_SLIDER_SLIM unfilled rail is a translucent wash (not opaque elevated charcoal) */
    const ig_render_cmd_t *c_rail_in = find_cmd_for(&plan, sl_in_rail, IG_CMD_RECT, false);
    CHECK(c_rail_in && c_rail_in->color.a > 0.10f && c_rail_in->color.a < 0.22f,
          "IG_SLIDER_SLIM unfilled rail renders as translucent track wash");

    /* Verify scoped descendants use coral tokens while siblings use global tokens */
    const ig_render_cmd_t *c_fill_in   = find_cmd_for(&plan, sl_in_fill,   IG_CMD_RECT, false);
    const ig_render_cmd_t *c_thumb_in  = find_cmd_for(&plan, sl_in_thumb,  IG_CMD_RECT, false);
    const ig_render_cmd_t *c_fill_out  = find_cmd_for(&plan, sl_out_fill,  IG_CMD_RECT, false);
    const ig_render_cmd_t *c_thumb_out = find_cmd_for(&plan, sl_out_thumb, IG_CMD_RECT, false);
    const ig_render_cmd_t *c_ic_in     = find_cmd_for(&plan, ic_in,        IG_CMD_ICON, false);
    const ig_render_cmd_t *c_ic_out    = find_cmd_for(&plan, ic_out,       IG_CMD_ICON, false);
    const ig_render_cmd_t *c_vf_in     = find_cmd_for(&plan, vec_fill_n,   IG_CMD_VECTOR_PATH, false);
    const ig_render_cmd_t *c_vs_in     = find_cmd_for(&plan, vec_stroke_n, IG_CMD_VECTOR_PATH, false);
    const ig_render_cmd_t *c_btn_in    = find_cmd_for(&plan, btn_in,       IG_CMD_RECT, false);
    const ig_render_cmd_t *c_btn_out   = find_cmd_for(&plan, btn_out,      IG_CMD_RECT, false);
    const ig_render_cmd_t *c_fr_in     = find_cmd_for(&plan, btn_in,       IG_CMD_RECT, true);
    const ig_render_cmd_t *c_pb_in     = find_cmd_for(&plan, pb_fill_in,   IG_CMD_RECT, false);
    const ig_render_cmd_t *c_pr_in     = find_cmd_for(&plan, pr_in,        IG_CMD_VECTOR_PATH, false);

    CHECK(c_fill_in  && rgba_near(c_fill_in->color,  tok_coral.accent, 1e-4f), "scoped SLIM slider fill uses scoped accent");
    CHECK(c_thumb_in && rgba_near(c_thumb_in->color, tok_coral.accent, 1e-4f), "scoped SLIM slider thumb uses scoped accent");
    CHECK(c_fill_out  && rgba_near(c_fill_out->color,  tok_global->accent, 1e-4f), "sibling SLIM slider fill stays on global accent");
    CHECK(c_thumb_out && rgba_near(c_thumb_out->color, tok_global->accent, 1e-4f), "sibling SLIM slider thumb stays on global accent");
    CHECK(c_ic_in  && rgba_near(c_ic_in->color,  tok_coral.accent_fg, 1e-4f), "scoped IG_ICON_BUTTON icon uses scoped accent_fg");
    CHECK(c_ic_out && rgba_near(c_ic_out->color, tok_global->accent_fg, 1e-4f), "sibling IG_ICON_BUTTON icon stays on global accent_fg");
    CHECK(c_vf_in  && rgba_near(c_vf_in->color,        tok_coral.accent_fg, 1e-4f), "scoped .on_paint_vec fill resolves scoped accent_fg");
    CHECK(c_vs_in  && rgba_near(c_vs_in->border_color, tok_coral.accent_fg, 1e-4f), "scoped .on_paint_vec stroke resolves scoped accent_fg");
    CHECK(c_btn_in  && rgba_near(c_btn_in->color,  tok_coral.surface_tinted, 1e-4f), "scoped IG_BUTTON TINTED uses scoped surface_tinted");
    CHECK(c_btn_out && rgba_near(c_btn_out->color, tok_global->surface_tinted, 1e-4f), "sibling IG_BUTTON TINTED stays on global surface_tinted");
    CHECK(c_fr_in && rgba_near(c_fr_in->border_color, tok_coral.focus_ring, 1e-4f), "scoped keyboard focus_ring uses scoped focus_ring");
    CHECK(c_pb_in && rgba_near(c_pb_in->color, tok_coral.accent, 1e-4f), "scoped IG_PROGRESS_BAR uses scoped accent");
    CHECK(c_pr_in && rgba_near(c_pr_in->border_color, tok_coral.accent, 1e-4f), "scoped IG_PROGRESS_RING uses scoped accent");

    /* Reactive ig_tsig_rgba update -> 0 layout passes, all descendants including .on_paint_vec update! */
    uint64_t lp0 = ig_layout_pass_count(ctx);
    ig_set(ctx, acc_sig, c_mint);
    bool did_layout = ig_layout_solve(ctx, win);
    bool compiled   = ig_render_plan_compile(ctx, win, &plan, false);
    CHECK(!did_layout && ig_layout_pass_count(ctx) == lp0, "reactive accent_sig update triggers 0 layout passes");
    CHECK(compiled, "reactive accent_sig update marks subtree paint dirty for recompile");

    ig_tokens_t tok_mint;
    ig_tokens_build(&tok_mint, ig_ctx_theme(ctx), &c_mint);
    c_fill_in  = find_cmd_for(&plan, sl_in_fill,   IG_CMD_RECT, false);
    c_thumb_in = find_cmd_for(&plan, sl_in_thumb,  IG_CMD_RECT, false);
    c_vf_in    = find_cmd_for(&plan, vec_fill_n,   IG_CMD_VECTOR_PATH, false);
    c_vs_in    = find_cmd_for(&plan, vec_stroke_n, IG_CMD_VECTOR_PATH, false);
    c_fr_in    = find_cmd_for(&plan, btn_in,       IG_CMD_RECT, true);
    c_pr_in    = find_cmd_for(&plan, pr_in,        IG_CMD_VECTOR_PATH, false);
    CHECK(c_fill_in  && rgba_near(c_fill_in->color,        tok_mint.accent, 1e-4f), "reactive accent_sig updates slider fill to mint");
    CHECK(c_thumb_in && rgba_near(c_thumb_in->color,       tok_mint.accent, 1e-4f), "reactive accent_sig updates slider thumb to mint");
    CHECK(c_vf_in    && rgba_near(c_vf_in->color,          tok_mint.accent_fg, 1e-4f), "reactive accent_sig updates .on_paint_vec fill to mint");
    CHECK(c_vs_in    && rgba_near(c_vs_in->border_color,   tok_mint.accent_fg, 1e-4f), "reactive accent_sig updates .on_paint_vec stroke to mint");
    CHECK(c_fr_in    && rgba_near(c_fr_in->border_color,   tok_mint.focus_ring, 1e-4f), "reactive accent_sig updates focus_ring to mint");
    CHECK(c_pr_in    && rgba_near(c_pr_in->border_color,   tok_mint.accent, 1e-4f), "reactive accent_sig updates IG_PROGRESS_RING to mint");

    /* Audit across all 4 built-in presets + High Contrast (Dark & Light) -> 0 defects! */
    static const ig_theme_preset_t k_presets[4] = {
        IG_PRESET_STONEBREAK_DARK, IG_PRESET_STUDIO_INDIGO,
        IG_PRESET_STONEBREAK_LIGHT, IG_PRESET_WARM_PAPER
    };
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    for (int pi = 0; pi < 4; pi++) {
        ig_theme_apply_preset(ctx, k_presets[pi]);
        ig_theme_commit_pending(ctx);
        ig_layout_solve(ctx, win);
        bool ok = ig_audit_window(ctx, win, &rep);
        if (!ok || rep.count > 0u) {
            for (uint32_t i = 0u; i < rep.count; i++) {
                fprintf(stderr, "  scoped preset %d audit[%u]: %s — %s\n",
                        pi, i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
            }
        }
        CHECK(ok && rep.count == 0u, "scoped accent + IG_SLIDER_SLIM pass ig_audit_window across all 4 presets");
    }
    ig_theme_set_high_contrast(ctx, true);
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_theme_commit_pending(ctx);
    bool hc_d_ok = ig_audit_window(ctx, win, &rep);
    for (uint32_t i = 0u; i < rep.count; i++) {
        fprintf(stderr, "  HC dark audit[%u]: %s — %s\n",
                i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
    }
    CHECK(hc_d_ok && rep.count == 0u, "scoped accent + IG_SLIDER_SLIM pass High Contrast Dark audit");
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_LIGHT);
    ig_theme_commit_pending(ctx);
    bool hc_l_ok = ig_audit_window(ctx, win, &rep);
    for (uint32_t i = 0u; i < rep.count; i++) {
        fprintf(stderr, "  HC light audit[%u]: %s — %s\n",
                i, ig_audit_code_name(rep.issues[i].code), rep.issues[i].detail);
    }
    CHECK(hc_l_ok && rep.count == 0u, "scoped accent + IG_SLIDER_SLIM pass High Contrast Light audit");
    ig_theme_set_high_contrast(ctx, false);
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_theme_commit_pending(ctx);
    ig_audit_report_free(&rep);

    /* Dark <-> Light roundtrip preserves 0.0000% drift on both scoped and global tokens */
    ig_render_plan_compile(ctx, win, &plan, true);
    ig_rgba_t before_fill  = find_cmd_for(&plan, sl_in_fill, IG_CMD_RECT, false)->color;
    ig_rgba_t before_rail  = find_cmd_for(&plan, sl_in_rail, IG_CMD_RECT, false)->color;
    ig_rgba_t before_vec   = find_cmd_for(&plan, vec_fill_n, IG_CMD_VECTOR_PATH, false)->color;
    ig_theme_toggle(ctx);
    ig_theme_commit_pending(ctx);
    ig_render_plan_compile(ctx, win, &plan, true);
    ig_theme_toggle(ctx);
    ig_theme_commit_pending(ctx);
    ig_render_plan_compile(ctx, win, &plan, true);
    CHECK(rgba_near(find_cmd_for(&plan, sl_in_fill, IG_CMD_RECT, false)->color, before_fill, 1e-6f) &&
          rgba_near(find_cmd_for(&plan, sl_in_rail, IG_CMD_RECT, false)->color, before_rail, 1e-6f) &&
          rgba_near(find_cmd_for(&plan, vec_fill_n, IG_CMD_VECTOR_PATH, false)->color, before_vec, 1e-6f),
          "Dark<->Light roundtrip preserves 0.0000% drift with scoped accent & IG_SLIDER_SLIM");

    /* Clearing accent_sig to alpha 0 restores global ctx->tokens.accent with 0 layout passes */
    lp0 = ig_layout_pass_count(ctx);
    ig_set(ctx, acc_sig, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, false);
    CHECK(ig_layout_pass_count(ctx) == lp0, "clearing accent_sig to alpha 0 causes 0 layout passes");
    c_fill_in = find_cmd_for(&plan, sl_in_fill, IG_CMD_RECT, false);
    CHECK(c_fill_in && rgba_near(c_fill_in->color, ig_ctx_tokens(ctx)->accent, 1e-4f),
          "clearing accent_sig to alpha 0 restores global ctx->tokens.accent");
    ig_tokens_t scratch;
    CHECK(ig_node_tokens(ctx, sl_in_fill, &scratch) == ig_ctx_tokens(ctx),
          "ig_node_tokens fast-paths to &ctx->tokens when accent_scope_count == 0");

    /* Re-enable accent, then dispose dyn_scope -> destroying scoped node decrements accent_scope_count to 0 */
    ig_set(ctx, acc_sig, c_coral);
    CHECK(ig_node_tokens(ctx, sl_in_fill, &scratch) == &scratch &&
          rgba_near(scratch.accent, tok_coral.accent, 1e-4f),
          "ig_node_tokens returns scoped scratch tokens while scope is active");
    ig_scope_dispose(ctx, dyn_scope);
    CHECK(!ig_node_is_alive(ctx, scope_box), "dyn_scope disposal destroys scoped subtree");
    CHECK(ig_node_tokens(ctx, sl_out_fill, &scratch) == ig_ctx_tokens(ctx),
          "destroying scoped node decrements accent_scope_count cleanly back to 0");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

int main(void) {
    test_inline_labelless_and_audit();
    test_centerline_alignment_matrix();
    test_slim_hover_buffered_zero_layout();
    test_user_only_callbacks_and_no_feedback_loop();
    test_uaf_unmount_and_pointer_edge_cases();
    test_small_font_wcag_and_pct_height_vertical();
    test_scoped_subtree_accent_and_slim_rail();

    printf("test_v5_m2_slider: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
