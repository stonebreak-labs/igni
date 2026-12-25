/*
 * Igni v0.5.0-M2 (Item 9): Immediate-Inside-Retained IG_CANVAS_2D & ig_viewport_2d_t Suite
 * Verifies all 2D painter primitives, hit regions with stack-allocated tooltips under
 * ASan detect_stack_use_after_return=1, cursor-anchored wheel/pinch zoom, pan, fit_rect,
 * and STRICT 0 heap allocations + layout_passes_delta == 0 across 1,000 live frames.
 */

#define IG_SHORT_NAMES
#include <igni/igni.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t g_pass = 0u;
static uint32_t g_fail = 0u;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

static bool feq(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

/* ==================== Counting Custom Allocator ==================== */

typedef struct {
    uint64_t alloc_calls;
    uint64_t free_calls;
    uint64_t alloc_bytes;
} counting_alloc_t;

static void *cnt_realloc(void *ptr, size_t new_size, void *ud) {
    counting_alloc_t *ca = (counting_alloc_t *)ud;
    if (new_size == 0u) {
        if (ptr) ca->free_calls++;
        free(ptr);
        return NULL;
    }
    ca->alloc_calls++;
    ca->alloc_bytes += (uint64_t)new_size;
    return realloc(ptr, new_size);
}

static void cnt_free(void *ptr, void *ud) {
    counting_alloc_t *ca = (counting_alloc_t *)ud;
    if (ptr) ca->free_calls++;
    free(ptr);
}

static ig_alloc_t make_counting_alloc(counting_alloc_t *ca) {
    ig_alloc_t a = { cnt_realloc, cnt_free, ca };
    return a;
}

/* ==================== Mock Backend Text Measurer ==================== */

typedef struct {
    uint32_t measure_calls;
} mock_be_t;

static ig_vec2_t mock_measure_text(const char *utf8, size_t len, float font_px,
                                   bool mono, bool wrap, float max_w, void *ud) {
    (void)utf8; (void)mono; (void)wrap; (void)max_w;
    mock_be_t *mb = (mock_be_t *)ud;
    if (mb) mb->measure_calls++;
    ig_vec2_t out = { (float)len * font_px * 0.55f, ceilf(font_px * 1.38f) };
    return out;
}

/* ==================== Test 1: All Painter Primitives ==================== */

typedef struct {
    ig_image_t img;
    uint32_t   paint_calls;
} prim_state_t;

static void paint_all_primitives(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    const ig_rgba_t c_none = { 0.0f, 0.0f, 0.0f, 0.0f };
    prim_state_t *s = (prim_state_t *)ud;
    s->paint_calls++;

    /* Shadow & rects */
    ig_paint_shadow(p, (ig_rect_t){ 16.0f, 16.0f, 120.0f, 64.0f }, ig_radii_all(8.0f),
                    0.0f, 4.0f, 12.0f, 0.0f, ig_rgba_a(tk->surface_scrim, 0.35f));
    ig_paint_rect(p, (ig_rect_t){ 8.0f, 8.0f, 40.0f, 20.0f }, tk->accent);
    ig_paint_round_rect(p, (ig_rect_t){ 16.0f, 16.0f, 120.0f, 64.0f }, ig_radii_all(8.0f),
                        tk->surface_card, 1.5f, tk->accent, 0.15f);

    /* Linear & radial gradients */
    ig_grad_stop_t stops[2] = {
        { tk->accent, 0.0f },
        { tk->warning_fg, 1.0f }
    };
    ig_paint_gradient_linear(p, (ig_rect_t){ 150.0f, 16.0f, 90.0f, 40.0f },
                             ig_radii_all(6.0f), 45.0f, stops, 2u);
    ig_paint_gradient_radial(p, (ig_rect_t){ 250.0f, 16.0f, 90.0f, 40.0f },
                             ig_radii_all(6.0f), stops, 2u);

    /* State stack + unpopped clip auto-balance on restore */
    ig_paint_save(p);
    ig_paint_translate(p, 10.0f, 10.0f);
    ig_paint_scale(p, 1.25f, 1.25f);
    ig_paint_mul_opacity(p, 0.85f);
    ig_paint_push_clip(p, (ig_rect_t){ 0.0f, 0.0f, rect.w, rect.h }, ig_radii_all(4.0f));

    /* Lines, dashed lines, Beziers & dashed Beziers */
    ig_paint_line(p, (ig_vec2_t){ 10.0f, 90.0f }, (ig_vec2_t){ 180.0f, 90.0f },
                  2.0f, tk->fg_primary);
    ig_paint_line_dashed(p, (ig_vec2_t){ 10.0f, 106.0f }, (ig_vec2_t){ 180.0f, 106.0f },
                         2.0f, tk->success_fg, 8.0f, 4.0f, 2.5f);
    ig_paint_quad_bezier(p, (ig_vec2_t){ 10.0f, 120.0f }, (ig_vec2_t){ 95.0f, 165.0f },
                         (ig_vec2_t){ 180.0f, 120.0f }, 2.0f, tk->warning_fg);
    ig_paint_cubic_bezier(p, (ig_vec2_t){ 10.0f, 145.0f }, (ig_vec2_t){ 60.0f, 110.0f },
                          (ig_vec2_t){ 130.0f, 185.0f }, (ig_vec2_t){ 180.0f, 145.0f },
                          2.2f, tk->accent);
    ig_paint_cubic_bezier_dashed(p, (ig_vec2_t){ 10.0f, 165.0f }, (ig_vec2_t){ 60.0f, 130.0f },
                                 (ig_vec2_t){ 130.0f, 205.0f }, (ig_vec2_t){ 180.0f, 165.0f },
                                 2.0f, tk->danger_fg, 6.0f, 4.0f, 1.0f);

    /* Arc, circle, polyline & concave polygon */
    ig_paint_arc(p, 240.0f, 120.0f, 26.0f, 0.0f, 4.2f, 3.0f, tk->success_fg);
    ig_paint_circle(p, 300.0f, 120.0f, 22.0f, ig_rgba_a(tk->accent, 0.6f), 2.0f, tk->fg_primary);
    ig_vec2_t pl_pts[4] = {
        { 210.0f, 165.0f }, { 245.0f, 150.0f }, { 275.0f, 175.0f }, { 315.0f, 155.0f }
    };
    ig_paint_polyline(p, pl_pts, 4u, 2.0f, tk->warning_fg, false);
    ig_vec2_t poly_pts[5] = {
        { 340.0f, 100.0f }, { 385.0f, 100.0f }, { 365.0f, 122.0f },
        { 385.0f, 148.0f }, { 340.0f, 148.0f }
    };
    ig_paint_polygon(p, poly_pts, 5u, ig_rgba_a(tk->accent, 0.7f), 1.5f, tk->fg_primary);
    ig_paint_restore(p); /* auto-pops the unpopped clip! */

    /* Typography alignments */
    ig_paint_text(p, "Start",  (ig_vec2_t){ 20.0f, 220.0f }, IG_ALIGN_START,
                  IG_TYPE_BODY, IG_FONT_WEIGHT_REGULAR, tk->fg_primary);
    ig_paint_text(p, "Center", (ig_vec2_t){ 180.0f, 220.0f }, IG_ALIGN_CENTER,
                  IG_TYPE_H3, IG_FONT_WEIGHT_BOLD, tk->fg_primary);
    ig_paint_text(p, "End",    (ig_vec2_t){ 340.0f, 220.0f }, IG_ALIGN_END,
                  IG_TYPE_CODE_SM, IG_FONT_WEIGHT_AUTO, tk->fg_secondary);

    /* GPU image */
    if (!ig_image_is_null(s->img)) {
        ig_paint_image(p, s->img, (ig_rect_t){ 360.0f, 16.0f, 64.0f, 64.0f },
                       IG_FIT_COVER, ig_radii_all(8.0f), c_none, 0.9f);
    }
}

static void test_all_primitives_and_render_plan(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created");

    mock_be_t mb;
    memset(&mb, 0, sizeof(mb));
    ig_backend_vtable_t vtbl;
    memset(&vtbl, 0, sizeof(vtbl));
    vtbl.ud           = &mb;
    vtbl.measure_text = mock_measure_text;
    ig_ctx_set_backend(ctx, &vtbl);

    ig_win_t win = ig_win_create(ctx, "CanvasPrims", 800.0f, 600.0f, 1.0f);
    uint8_t px_rgba[16u * 8u * 4u];
    memset(px_rgba, 0xCC, sizeof(px_rgba));
    prim_state_t st;
    memset(&st, 0, sizeof(st));
    st.img = ig_image_create_rgba8(ctx, px_rgba, 16u, 8u, IG_IMAGE_LINEAR);

    ig_node_t cv = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        cv = CANVAS_2D(
            .w = rem(36.0f),
            .h = rem(24.0f),
            .bg_tok = IG_TOK_SURFACE_CARD,
            .border_tok = IG_TOK_BORDER_SUBTLE,
            .radius = 8.0f,
            .a11y_label = "Test Primitives Canvas",
            .on_paint = paint_all_primitives,
            .ud = &st
        );
    }
    CHECK(!ig_node_is_null(cv), "CANVAS_2D built via short.h macro");
    ig_layout_solve(ctx, win);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    bool compiled = ig_render_plan_compile(ctx, win, &plan, true);
    CHECK(compiled && st.paint_calls == 1u, "render plan compiled & invoked on_paint once");

    uint32_t n_shadow = 0u, n_solid = 0u, n_lin = 0u, n_rad = 0u;
    uint32_t n_vec = 0u, n_text = 0u, n_img = 0u;
    int32_t  clip_bal = 0;
    float    txt_start_x = 0.0f, txt_center_x = 0.0f, txt_end_x = 0.0f;
    float    img_u0 = 0.0f, img_u1 = 0.0f;

    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        const ig_render_cmd_t *c = &plan.cmds[i];
        if (c->kind == IG_CMD_CLIP_PUSH) clip_bal++;
        if (c->kind == IG_CMD_CLIP_POP)  clip_bal--;
        if (!ig_node_eq(c->node, cv)) continue;
        switch (c->kind) {
            case IG_CMD_SHADOW: n_shadow++; break;
            case IG_CMD_RECT:
                if (c->bg_kind == IG_BG_SOLID)       n_solid++;
                else if (c->bg_kind == IG_BG_LINEAR_GRAD) n_lin++;
                else if (c->bg_kind == IG_BG_RADIAL_GRAD) n_rad++;
                break;
            case IG_CMD_VECTOR_PATH: n_vec++; break;
            case IG_CMD_TEXT:
                if (n_text == 0u) txt_start_x  = c->rect.x;
                if (n_text == 1u) txt_center_x = c->rect.x;
                if (n_text == 2u) txt_end_x    = c->rect.x;
                n_text++;
                break;
            case IG_CMD_IMAGE:
                n_img++;
                img_u0 = c->img_uv[0];
                img_u1 = c->img_uv[2];
                break;
            default: break;
        }
    }

    CHECK(clip_bal == 0, "CLIP_PUSH and CLIP_POP perfectly balanced (auto-restored)");
    CHECK(n_shadow >= 1u, "IG_CMD_SHADOW emitted");
    CHECK(n_solid >= 2u, "IG_CMD_RECT solid emitted");
    CHECK(n_lin >= 1u && n_rad >= 1u, "IG_CMD_RECT linear & radial gradients emitted");
    CHECK(n_vec >= 1u, "IG_CMD_VECTOR_PATH emitted");
    CHECK(plan.vec_mesh.vtx_count > 150u && plan.vec_mesh.idx_count > 300u,
          "non-empty vec_mesh triangles tessellated");
    bool idx_valid = true;
    for (uint32_t i = 0u; i < plan.vec_mesh.idx_count; i++) {
        if (plan.vec_mesh.indices[i] >= plan.vec_mesh.vtx_count) { idx_valid = false; break; }
    }
    CHECK(idx_valid, "all vec_mesh triangle indices within vtx_count");
    CHECK(n_text == 3u && mb.measure_calls >= 3u, "IG_CMD_TEXT emitted and measured via backend.measure_text");
    ig_rect_t cvr = ig_node_rect(ctx, cv);
    CHECK(feq(txt_start_x, cvr.x + 20.0f, 0.5f), "IG_ALIGN_START places text at exact x");
    CHECK(txt_center_x < cvr.x + 180.0f, "IG_ALIGN_CENTER shifts text left by half width");
    CHECK(txt_end_x < cvr.x + 340.0f, "IG_ALIGN_END shifts text left by full width");
    CHECK(n_img == 1u && feq(img_u0, 0.25f, 1e-3f) && feq(img_u1, 0.75f, 1e-3f),
          "IG_CMD_IMAGE emitted with exact 16x8 COVER UV crop [0.25..0.75]");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 2: Hit Regions, Stack Tooltips (ASan) & 2.5x Viewport ==================== */

typedef struct {
    ig_viewport_2d_t vp;
    uint64_t         last_click_id;
    uint64_t         last_dbl_id;
    uint64_t         last_rclick_id;
    uint64_t         last_down_id;
    uint64_t         last_up_id;
    uint32_t         click_count;
    uint32_t         dbl_count;
    uint32_t         rclick_count;
} hit_state_t;

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static void paint_stack_hit_regions(ig_ctx_t *ctx, ig_painter_t *p, const ig_viewport_2d_t *vp) {
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    const ig_rgba_t c_none = { 0.0f, 0.0f, 0.0f, 0.0f };
    ig_paint_save(p);
    ig_paint_apply_viewport(p, vp);

    char tip1[64], tip2[64], tip3[64];
    snprintf(tip1, sizeof(tip1), "StackTip-%u", 101u);
    snprintf(tip2, sizeof(tip2), "StackTip-%u", 102u);
    snprintf(tip3, sizeof(tip3), "StackTip-%u", 201u);

    ig_paint_rect(p, (ig_rect_t){ 20.0f, 20.0f, 40.0f, 30.0f }, tk->accent);
    ig_paint_hit_rect(p, 101u, (ig_rect_t){ 20.0f, 20.0f, 40.0f, 30.0f }, IG_CURSOR_POINTER, tip1);

    ig_paint_rect(p, (ig_rect_t){ 35.0f, 25.0f, 40.0f, 30.0f }, tk->danger_fg);
    ig_paint_hit_rect(p, 102u, (ig_rect_t){ 35.0f, 25.0f, 40.0f, 30.0f }, IG_CURSOR_MOVE, tip2);

    ig_paint_circle(p, 110.0f, 40.0f, 15.0f, tk->success_fg, 0.0f, c_none);
    ig_paint_hit_circle(p, 201u, 110.0f, 40.0f, 15.0f, IG_CURSOR_CROSSHAIR, tip3);

    ig_paint_restore(p);
}

static void on_hit_paint(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    (void)rect;
    hit_state_t *hs = (hit_state_t *)ud;
    paint_stack_hit_regions(ctx, p, &hs->vp);
}

static void on_hit_event(ig_ctx_t *ctx, uint64_t hit_id, ig_ev_t *ev, void *ud) {
    (void)ctx;
    hit_state_t *hs = (hit_state_t *)ud;
    if (ev->type == IG_EV_POINTER_DOWN) hs->last_down_id = hit_id;
    if (ev->type == IG_EV_POINTER_UP)   hs->last_up_id   = hit_id;
    if (ev->type == IG_EV_CLICK)        { hs->last_click_id = hit_id; hs->click_count++; }
    if (ev->type == IG_EV_DBLCLICK)     { hs->last_dbl_id   = hit_id; hs->dbl_count++; }
    if (ev->type == IG_EV_CONTEXT_MENU) { hs->last_rclick_id = hit_id; hs->rclick_count++; }
}

static void test_hit_regions_stack_tooltips_and_viewport_transform(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "CanvasHit", 800.0f, 600.0f, 1.0f);

    hit_state_t hs;
    memset(&hs, 0, sizeof(hs));
    ig_viewport_2d_init(&hs.vp, 0.25f, 8.0f);
    hs.vp.pan_x = 45.0f;
    hs.vp.pan_y = 25.0f;
    hs.vp.zoom  = 2.5f;

    ig_node_t cv = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        cv = IG_CANVAS_2D(&(ig_canvas_2d_t){
            .w = ig_rem(40.0f),
            .h = ig_rem(28.0f),
            .viewport = &hs.vp,
            .on_paint = on_hit_paint,
            .on_hit   = on_hit_event,
            .ud       = &hs,
        });
    }

    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "hit test render plan compiled");

    ig_rect_t cr = ig_node_rect(ctx, cv);

    /* 1. Hover rect 101 at world (25, 30) under pan=(45,25), zoom=2.5 */
    ig_vec2_t p101 = ig_viewport_world_to_screen(&hs.vp, (ig_vec2_t){ 25.0f, 30.0f });
    ig_input_pointer_move(ctx, win, cr.x + p101.x, cr.y + p101.y, 100u);
    CHECK(ig_canvas_hovered_hit(ctx, cv) == 101u, "hovered hit_rect 101 under 2.5x viewport");
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_POINTER, "hit_rect 101 sets IG_CURSOR_POINTER");

    /* Verify delayed tooltip uses deep-copied string (safe under stack-use-after-return!) */
    ig_timers_tick(ctx, 600u);
    ig_tooltip_mgr_t *tips = ig_win_tooltips_peek(ctx, win);
    CHECK(tips != NULL && ig_tooltip_is_visible(tips), "delayed canvas tooltip shown after 450ms");
    CHECK(tips != NULL && strcmp(ig_tooltip_active_text(tips), "StackTip-101") == 0,
          "stack-formatted tooltip text preserved safely without dangling");

    /* 2. Overlap of 101 & 102 at world (45, 35): top-most z-order (102, last painted) MUST win */
    ig_vec2_t pov = ig_viewport_world_to_screen(&hs.vp, (ig_vec2_t){ 45.0f, 35.0f });
    ig_input_pointer_move(ctx, win, cr.x + pov.x, cr.y + pov.y, 650u);
    CHECK(ig_canvas_hovered_hit(ctx, cv) == 102u, "top-most z-order hit_rect 102 wins on overlap");
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_MOVE, "hit_rect 102 sets IG_CURSOR_MOVE");

    /* Click & double-click on 102 */
    ig_input_pointer_down(ctx, win, cr.x + pov.x, cr.y + pov.y, IG_MOUSE_LEFT, 700u);
    ig_input_pointer_up(ctx, win, cr.x + pov.x, cr.y + pov.y, IG_MOUSE_LEFT, 720u);
    CHECK(hs.last_down_id == 102u && hs.last_up_id == 102u && hs.last_click_id == 102u && hs.click_count == 1u,
          "click on overlap dispatches on_hit(102)");
    ig_input_pointer_down(ctx, win, cr.x + pov.x, cr.y + pov.y, IG_MOUSE_LEFT, 780u);
    ig_input_pointer_up(ctx, win, cr.x + pov.x, cr.y + pov.y, IG_MOUSE_LEFT, 800u);
    CHECK(hs.last_dbl_id == 102u && hs.dbl_count == 1u, "double-click dispatches on_hit(102)");

    /* 3. Circle 201 hit & miss + right-click context menu */
    ig_vec2_t pc_in = ig_viewport_world_to_screen(&hs.vp, (ig_vec2_t){ 118.0f, 46.0f });
    ig_input_pointer_move(ctx, win, cr.x + pc_in.x, cr.y + pc_in.y, 900u);
    CHECK(ig_canvas_hovered_hit(ctx, cv) == 201u, "hit_circle 201 hit inside 2.5x scaled radius");
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_CROSSHAIR, "hit_circle 201 sets IG_CURSOR_CROSSHAIR");
    bool rc_ok = ig_input_context_menu(ctx, win, cr.x + pc_in.x, cr.y + pc_in.y, 0u, 920u);
    CHECK(rc_ok && hs.last_rclick_id == 201u && hs.rclick_count == 1u,
          "right-click context menu dispatches on_hit(201)");

    /* Outside circle bounding corner (dist = sqrt(13^2+13^2) = 18.38 > 15) */
    ig_vec2_t pc_out = ig_viewport_world_to_screen(&hs.vp, (ig_vec2_t){ 123.0f, 53.0f });
    ig_input_pointer_move(ctx, win, cr.x + pc_out.x, cr.y + pc_out.y, 960u);
    CHECK(ig_canvas_hovered_hit(ctx, cv) == 0u, "corner outside hit_circle 201 misses accurately");

    /* 4. Middle-mouse drag over a hit region pans the viewport instead of sticking to hit_rect */
    float pan_x0 = hs.vp.pan_x, pan_y0 = hs.vp.pan_y;
    ig_input_pointer_down(ctx, win, cr.x + pov.x, cr.y + pov.y, IG_MOUSE_MIDDLE, 1000u);
    ig_input_pointer_move(ctx, win, cr.x + pov.x + 25.0f, cr.y + pov.y - 15.0f, 1016u);
    ig_input_pointer_up(ctx, win, cr.x + pov.x + 25.0f, cr.y + pov.y - 15.0f, IG_MOUSE_MIDDLE, 1032u);
    CHECK(feq(hs.vp.pan_x, pan_x0 + 25.0f, 0.1f) && feq(hs.vp.pan_y, pan_y0 - 15.0f, 0.1f),
          "middle-mouse drag over hit region pans viewport cleanly");

    /* 5. Direct right-button down+up on circle 201 fires on_hit with IG_MOUSE_RIGHT */
    (void)ig_render_plan_compile(ctx, win, &plan, false);
    ig_vec2_t pc_r = ig_viewport_world_to_screen(&hs.vp, (ig_vec2_t){ 110.0f, 40.0f });
    hs.last_down_id = 0u; hs.last_up_id = 0u;
    ig_input_pointer_down(ctx, win, cr.x + pc_r.x, cr.y + pc_r.y, IG_MOUSE_RIGHT, 1100u);
    ig_input_pointer_up(ctx, win, cr.x + pc_r.x, cr.y + pc_r.y, IG_MOUSE_RIGHT, 1120u);
    CHECK(hs.last_down_id == 201u && hs.last_up_id == 201u,
          "right-button down+up on hit_circle 201 dispatches on_hit(201)");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 3: Pan/Zoom Accuracy, Touch Pinch & 1,000-Frame 0-Alloc Proof ==================== */

typedef struct {
    ig_viewport_2d_t vp;
    uint32_t         paint_count;
} stress_state_t;

static void paint_stress_scene(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    (void)rect;
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    const ig_rgba_t c_none = { 0.0f, 0.0f, 0.0f, 0.0f };
    stress_state_t *s = (stress_state_t *)ud;
    s->paint_count++;

    ig_paint_save(p);
    ig_paint_apply_viewport(p, &s->vp);
    for (int i = 0; i < 6; i++) {
        float x = (float)i * 60.0f;
        ig_paint_round_rect(p, (ig_rect_t){ x, 20.0f, 48.0f, 32.0f }, ig_radii_all(6.0f),
                            tk->surface_card, 1.0f, tk->accent, 0.1f);
        ig_paint_cubic_bezier_dashed(p, (ig_vec2_t){ x + 48.0f, 36.0f },
                                     (ig_vec2_t){ x + 68.0f, 16.0f },
                                     (ig_vec2_t){ x + 76.0f, 56.0f },
                                     (ig_vec2_t){ x + 96.0f, 36.0f },
                                     1.5f, tk->accent, 5.0f, 3.0f, 0.0f);
        ig_paint_circle(p, x + 24.0f, 80.0f, 10.0f, tk->success_fg, 0.0f, c_none);
        ig_paint_hit_rect(p, (uint64_t)(i + 1), (ig_rect_t){ x, 20.0f, 48.0f, 32.0f },
                          IG_CURSOR_POINTER, "Node");
    }
    ig_vec2_t tri[3] = { { 10.0f, 120.0f }, { 90.0f, 120.0f }, { 50.0f, 175.0f } };
    ig_paint_polygon(p, tri, 3u, ig_rgba_a(tk->accent, 0.8f), 1.5f, tk->fg_primary);
    ig_paint_text(p, "Live", (ig_vec2_t){ 20.0f, 190.0f }, IG_ALIGN_START,
                  IG_TYPE_SMALL, IG_FONT_WEIGHT_MEDIUM, tk->fg_primary);
    ig_paint_restore(p);
}

static void test_viewport_math_touch_and_zero_alloc_1000_frames(void) {
    counting_alloc_t ca;
    memset(&ca, 0, sizeof(ca));
    ig_alloc_t alloc = make_counting_alloc(&ca);

    ig_ctx_t *ctx = ig_ctx_create_with_alloc(alloc);
    ig_win_t  win = ig_win_create(ctx, "CanvasStress", 800.0f, 600.0f, 1.0f);

    stress_state_t st;
    memset(&st, 0, sizeof(st));
    ig_viewport_2d_init(&st.vp, 0.2f, 10.0f);
    ig_sig_t vp_sig = ig_sig_i32(ctx, 0);
    ig_viewport_2d_set_change_sig(&st.vp, vp_sig);

    ig_node_t cv = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        cv = IG_CANVAS_2D(&(ig_canvas_2d_t){
            .w = ig_rem(42.0f),
            .h = ig_rem(30.0f),
            .viewport = &st.vp,
            .on_paint = paint_stress_scene,
            .ud       = &st,
        });
    }

    ig_layout_solve(ctx, win);
    ig_rect_t cr = ig_node_rect(ctx, cv);

    /* Cursor-anchored wheel zoom accuracy (< 0.01f world drift) */
    ig_vec2_t cursor = { 173.5f, 91.25f };
    ig_vec2_t w0 = ig_viewport_screen_to_world(&st.vp, cursor);
    bool anchor_ok = true;
    for (int i = 0; i < 6; i++) {
        ig_input_wheel(ctx, win, cr.x + cursor.x, cr.y + cursor.y, 0.0f, -120.0f, (uint64_t)(10 + i * 16));
        ig_vec2_t w1 = ig_viewport_screen_to_world(&st.vp, cursor);
        if (!feq(w0.x, w1.x, 0.01f) || !feq(w0.y, w1.y, 0.01f)) anchor_ok = false;
    }
    CHECK(anchor_ok && st.vp.zoom > 2.0f, "cursor-anchored wheel zoom keeps world point stationary (<0.01f)");

    /* ig_viewport_fit_rect */
    ig_viewport_fit_rect(&st.vp, (ig_rect_t){ -100.0f, -50.0f, 200.0f, 100.0f }, cr, 20.0f);
    ig_vec2_t ctr_s = ig_viewport_world_to_screen(&st.vp, (ig_vec2_t){ 0.0f, 0.0f });
    CHECK(feq(ctr_s.x, cr.w * 0.5f, 0.5f) && feq(ctr_s.y, cr.h * 0.5f, 0.5f),
          "ig_viewport_fit_rect centers world bounds cleanly");

    /* Left-drag on empty background pans viewport with 0 layout passes */
    ig_viewport_2d_init(&st.vp, 0.2f, 10.0f);
    ig_viewport_2d_set_change_sig(&st.vp, vp_sig);
    uint64_t lp0 = ig_layout_stats(ctx).layout_pass_count;
    float bg_x = cr.x + cr.w - 30.0f;
    float bg_y = cr.y + cr.h - 30.0f;
    ig_input_pointer_down(ctx, win, bg_x, bg_y, IG_MOUSE_LEFT, 200u);
    ig_input_pointer_move(ctx, win, bg_x + 42.0f, bg_y - 18.0f, 216u);
    ig_input_pointer_up(ctx, win, bg_x + 42.0f, bg_y - 18.0f, IG_MOUSE_LEFT, 232u);
    CHECK(feq(st.vp.pan_x, 42.0f, 0.1f) && feq(st.vp.pan_y, -18.0f, 0.1f),
          "background left-drag pans viewport accurately");

    /* Two-finger touch pan & pinch-zoom */
    ig_viewport_2d_init(&st.vp, 0.2f, 10.0f);
    ig_viewport_2d_set_change_sig(&st.vp, vp_sig);
    float f0x = cr.x + 150.0f, f0y = cr.y + 150.0f;
    float f1x = cr.x + 250.0f, f1y = cr.y + 150.0f; /* mid = (200, 150), dist = 100 */
    ig_input_touch_down(ctx, win, 10, f0x, f0y, 300u);
    ig_input_touch_down(ctx, win, 11, f1x, f1y, 302u);
    /* Shift both fingers by (+30, -20) -> pure pan */
    ig_input_touch_move(ctx, win, 10, f0x + 30.0f, f0y - 20.0f, 316u);
    ig_input_touch_move(ctx, win, 11, f1x + 30.0f, f1y - 20.0f, 317u);
    CHECK(feq(st.vp.pan_x, 30.0f, 1.0f) && feq(st.vp.pan_y, -20.0f, 1.0f) && feq(st.vp.zoom, 1.0f, 0.05f),
          "two-finger touch drag pans viewport accurately");
    /* Spread fingers 2x apart symmetrically around midpoint -> ~2x zoom */
    ig_input_touch_move(ctx, win, 10, f0x + 30.0f - 50.0f, f0y - 20.0f, 332u);
    ig_input_touch_move(ctx, win, 11, f1x + 30.0f + 50.0f, f1y - 20.0f, 333u);
    ig_input_touch_up(ctx, win, 10, f0x - 20.0f, f0y - 20.0f, 350u);
    ig_input_touch_up(ctx, win, 11, f1x + 80.0f, f1y - 20.0f, 351u);
    CHECK(st.vp.zoom > 1.85f && st.vp.zoom < 2.15f, "two-finger touch pinch scales zoom ~2x");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp0, "pan/zoom/pinch trigger 0 layout passes");

    /* Warm up render plan + canvas scratch buffers */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, alloc);
    for (int w = 0; w < 3; w++) {
        ig_viewport_pan_by_ctx(ctx, &st.vp, 1.0f, 0.5f);
        (void)ig_render_plan_compile(ctx, win, &plan, false);
    }

    /* Reset allocator counters and run 1,000 continuous pan + zoom + compile frames! */
    uint64_t lp_before    = ig_layout_stats(ctx).layout_pass_count;
    uint32_t paint_before = st.paint_count;
    ca.alloc_calls = 0u;
    ca.alloc_bytes = 0u;

    for (int f = 0; f < 1000; f++) {
        float dir = (f & 1) ? 1.015f : (1.0f / 1.015f);
        ig_viewport_pan_by(&st.vp, (f & 1) ? 0.5f : -0.5f, 0.25f);
        ig_viewport_zoom_at_ctx(ctx, &st.vp, 200.0f, 150.0f, dir);
        bool ok = ig_render_plan_compile(ctx, win, &plan, false);
        if (!ok) {
            CHECK(false, "frame failed to recompile after viewport change");
            break;
        }
    }

    CHECK(st.paint_count == paint_before + 1000u, "all 1,000 pan+zoom frames compiled & painted");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp_before,
          "1,000 continuous pan+zoom frames have layout_passes_delta == 0");
    CHECK(ca.alloc_calls == 0u && ca.alloc_bytes == 0u,
          "1,000 continuous pan+zoom+compile frames allocate STRICT 0 heap bytes");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 4: animate_sig & Scope Disposal Safety ==================== */

static void paint_anim_cb(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    uint32_t *cnt = (uint32_t *)ud;
    (*cnt)++;
    ig_paint_rect(p, (ig_rect_t){ 0.0f, 0.0f, rect.w * 0.5f, rect.h * 0.5f }, tk->accent);
}

static void test_animate_sig_and_scope_cleanup(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "CanvasAnim", 640.0f, 480.0f, 1.0f);

    ig_sig_t anim_sig  = ig_sig_bool(ctx, false);
    ig_sig_t watch_sig = ig_sig_i32(ctx, 1);
    ig_viewport_2d_t vp;
    ig_viewport_2d_init(&vp, 0.5f, 4.0f);
    uint32_t paints = 0u;

    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_node_t dec_cv = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        (void)IG_CANVAS_2D(&(ig_canvas_2d_t){
            .w = ig_rem(20.0f),
            .h = ig_rem(15.0f),
            .watch_sig   = watch_sig,
            .animate_sig = anim_sig,
            .viewport    = &vp,
            .on_paint    = paint_anim_cb,
            .ud          = &paints,
        });
        dec_cv = IG_CANVAS_2D(&(ig_canvas_2d_t){
            .w = ig_rem(8.0f),
            .h = ig_rem(4.0f),
            .decorative = true,
        });
    }
    ig_scope_pop(ctx);
    ig_a11y_info_t dec_info;
    memset(&dec_info, 0, sizeof(dec_info));
    CHECK(ig_a11y_get_info(ctx, dec_cv, &dec_info) && (dec_info.states & IG_A11Y_STATE_HIDDEN) != 0u,
          "decorative canvas is hidden from screen readers");

    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    (void)ig_render_plan_compile(ctx, win, &plan, true);
    CHECK(!ig_ctx_has_active_frame_cbs(ctx), "animate_sig=false keeps idle frame_cbs inactive (0% CPU)");

    uint64_t lp = ig_layout_stats(ctx).layout_pass_count;
    ig_sig_set_i32(ctx, watch_sig, 2);
    CHECK(ig_render_plan_compile(ctx, win, &plan, false) && paints == 2u,
          "watch_sig mutation triggers paint-only repaint");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp, "watch_sig repaint causes 0 layout passes");

    ig_sig_set_bool(ctx, anim_sig, true);
    CHECK(ig_ctx_has_active_frame_cbs(ctx), "animate_sig=true activates display-rate frame_cbs");
    ig_ctx_tick_frames(ctx, 16.0);
    CHECK(ig_render_plan_compile(ctx, win, &plan, false) && paints == 3u,
          "animate_sig tick repaints canvas");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp, "animate_sig repaint causes 0 layout passes");

    /* Dispose owning scope and verify clean teardown + safe subsequent events */
    ig_scope_dispose(ctx, sc);
    CHECK(!ig_ctx_has_active_frame_cbs(ctx), "scope disposal cancels canvas frame subscription");
    ig_input_touch_down(ctx, win, 1, 50.0f, 50.0f, 100u);
    ig_input_touch_up(ctx, win, 1, 50.0f, 50.0f, 120u);
    (void)ig_render_plan_compile(ctx, win, &plan, true);
    CHECK(paints == 3u, "disposed canvas never invokes on_paint again");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 5: Adversarial Review Regressions (All 7 Items) ==================== */

typedef struct {
    ig_scope_t scope_to_dispose;
    bool       disposed;
} self_dispose_state_t;

static void on_ptr_self_dispose(ig_ev_t *ev, void *ud) {
    self_dispose_state_t *sd = (self_dispose_state_t *)ud;
    if (ev->type == IG_EV_POINTER_DOWN && !sd->disposed) {
        sd->disposed = true;
        ig_scope_dispose(ev->ctx, sd->scope_to_dispose);
    }
}

typedef struct {
    uint32_t w_calls;
} mock_weight_be_t;

static ig_vec2_t mock_measure_text_w(const char *utf8, size_t len, float font_px,
                                     bool mono, uint8_t weight, bool wrap, float max_w, void *ud) {
    (void)utf8; (void)mono; (void)wrap; (void)max_w;
    mock_weight_be_t *mb = (mock_weight_be_t *)ud;
    if (mb) mb->w_calls++;
    float scale = (weight >= IG_FONT_WEIGHT_BOLD) ? 0.80f : 0.50f;
    ig_vec2_t out = { (float)len * font_px * scale, ceilf(font_px * 1.38f) };
    return out;
}

static void paint_adversarial_scene(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    (void)rect; (void)ud;
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    const float f_nan = (float)NAN;
    const float f_inf = (float)INFINITY;

    /* 1. NAN/INF torture under UBSan */
    ig_paint_translate(p, f_nan, f_inf);
    ig_paint_scale(p, f_nan, f_inf);
    ig_paint_set_opacity(p, f_nan);
    ig_paint_arc(p, 50.0f, 50.0f, f_inf, 0.0f, f_nan, 2.0f, tk->accent);
    ig_paint_arc(p, 50.0f, 50.0f, 1e30f, 0.0f, 1e30f, 2.0f, tk->accent);
    ig_paint_circle(p, 50.0f, 50.0f, f_inf, tk->accent, 2.0f, tk->fg_primary);
    ig_paint_circle(p, 50.0f, 50.0f, 1e30f, tk->accent, 1.0f, tk->fg_primary);
    ig_paint_line_dashed(p, (ig_vec2_t){ 0.0f, 0.0f }, (ig_vec2_t){ 50.0f, 0.0f },
                         2.0f, tk->accent, f_nan, f_inf, f_nan);

    /* 2. Negative & disjoint clip rects must reject hit regions inside them */
    ig_paint_push_clip(p, (ig_rect_t){ 100.0f, 100.0f, -50.0f, -50.0f }, ig_radii_all(0.0f));
    ig_paint_hit_rect(p, 301u, (ig_rect_t){ 50.0f, 50.0f, 60.0f, 60.0f }, IG_CURSOR_POINTER, "Neg");
    ig_paint_pop_clip(p);

    ig_paint_push_clip(p, (ig_rect_t){ 10.0f, 10.0f, 40.0f, 40.0f }, ig_radii_all(0.0f));
    ig_paint_push_clip(p, (ig_rect_t){ 200.0f, 200.0f, 40.0f, 40.0f }, ig_radii_all(0.0f));
    ig_paint_hit_rect(p, 302u, (ig_rect_t){ 200.0f, 200.0f, 40.0f, 40.0f }, IG_CURSOR_POINTER, "Disj");
    ig_paint_pop_clip(p);
    ig_paint_pop_clip(p);

    /* 3. Depth > 16 save & clip pairing */
    ig_paint_save(p);
    ig_paint_translate(p, 10.0f, 10.0f);
    for (int i = 0; i < 20; i++) {
        ig_paint_save(p);
        ig_paint_push_clip(p, (ig_rect_t){ 0.0f, 0.0f, 300.0f, 300.0f }, ig_radii_all(0.0f));
    }
    for (int i = 0; i < 20; i++) {
        ig_paint_pop_clip(p);
        ig_paint_restore(p);
    }
    ig_paint_hit_rect(p, 303u, (ig_rect_t){ 5.0f, 5.0f, 30.0f, 30.0f }, IG_CURSOR_POINTER, "LiveScopeTip");
    ig_paint_restore(p);

    /* 4. Exact-weight text alignment (REGULAR vs BOLD at same IG_ALIGN_END x) */
    ig_paint_text(p, "WeightTest", (ig_vec2_t){ 280.0f, 120.0f }, IG_ALIGN_END,
                  IG_TYPE_BODY, IG_FONT_WEIGHT_REGULAR, tk->fg_primary);
    ig_paint_text(p, "WeightTest", (ig_vec2_t){ 280.0f, 150.0f }, IG_ALIGN_END,
                  IG_TYPE_BODY, IG_FONT_WEIGHT_BOLD, tk->fg_primary);
}

static void test_adversarial_regressions(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    mock_weight_be_t wb;
    memset(&wb, 0, sizeof(wb));
    ig_layout_set_measurer_w(ctx, mock_measure_text_w, &wb);

    ig_win_t win = ig_win_create(ctx, "CanvasAdv", 640.0f, 480.0f, 1.0f);

    /* Viewport NaN/Inf poisoning resistance */
    ig_viewport_2d_t vp;
    ig_viewport_2d_init(&vp, 0.2f, 8.0f);
    ig_viewport_pan_by(&vp, (float)NAN, (float)INFINITY);
    CHECK(!ig_viewport_zoom_at(&vp, (float)NAN, 10.0f, 2.0f), "zoom_at rejects NaN cursor");
    CHECK(!ig_viewport_zoom_at(&vp, 10.0f, 10.0f, (float)INFINITY), "zoom_at rejects Inf factor");
    ig_viewport_fit_rect(&vp, (ig_rect_t){ (float)NAN, 0.0f, (float)INFINITY, 50.0f },
                         (ig_rect_t){ 0.0f, 0.0f, 400.0f, 300.0f }, (float)NAN);
    CHECK(isfinite(vp.pan_x) && isfinite(vp.pan_y) && isfinite(vp.zoom) && feq(vp.zoom, 1.0f, 1e-4f),
          "viewport remains unpoisoned after NaN/Inf inputs");

    /* Mount canvas in child scope to test clips, weights, depth>16, tooltip cleanup & self-dispose */
    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    self_dispose_state_t sd = { sc, false };
    ig_node_t cv = IG_NODE_NULL;

    ig_scope_push(ctx, sc);
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        cv = IG_CANVAS_2D(&(ig_canvas_2d_t){
            .w = ig_rem(26.0f),
            .h = ig_rem(20.0f),
            .on_paint   = paint_adversarial_scene,
            .on_pointer = on_ptr_self_dispose,
            .ud         = &sd,
        });
    }
    ig_scope_pop(ctx);

    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "adversarial scene compiled without UB");

    int32_t clip_bal = 0;
    float x_reg = 0.0f, x_bold = 0.0f;
    uint32_t txt_seen = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        const ig_render_cmd_t *c = &plan.cmds[i];
        if (c->kind == IG_CMD_CLIP_PUSH) clip_bal++;
        if (c->kind == IG_CMD_CLIP_POP)  clip_bal--;
        if (ig_node_eq(c->node, cv) && c->kind == IG_CMD_TEXT) {
            if (txt_seen == 0u) x_reg  = c->rect.x;
            if (txt_seen == 1u) x_bold = c->rect.x;
            txt_seen++;
        }
    }
    CHECK(clip_bal == 0, "depth > 16 save/clip pairing keeps CLIP_PUSH/POP balanced");
    CHECK(txt_seen == 2u && wb.w_calls >= 2u && x_bold < x_reg - 10.0f,
          "ig_paint_text uses exact-weight measure_text_w (BOLD wider than REGULAR)");

    /* Disjoint & negative clips reject hit regions 301 & 302; valid 303 hits at translated (15,15) */
    ig_rect_t cr = ig_node_rect(ctx, cv);
    ig_input_pointer_move(ctx, win, cr.x + 75.0f, cr.y + 75.0f, 100u);
    CHECK(ig_canvas_hovered_hit(ctx, cv) == 0u, "negative clip rect rejects hit_rect 301");
    ig_input_pointer_move(ctx, win, cr.x + 215.0f, cr.y + 215.0f, 120u);
    CHECK(ig_canvas_hovered_hit(ctx, cv) == 0u, "disjoint empty clip rejects hit_rect 302");
    ig_input_pointer_move(ctx, win, cr.x + 25.0f, cr.y + 25.0f, 140u);
    CHECK(ig_canvas_hovered_hit(ctx, cv) == 303u, "outer translate preserved after depth>16 & hits 303");

    /* Show tooltip on 303, then trigger on_pointer self-dispose on POINTER_DOWN! */
    ig_timers_tick(ctx, 700u);
    ig_tooltip_mgr_t *tips = ig_win_tooltips_peek(ctx, win);
    CHECK(tips != NULL && ig_tooltip_is_visible(tips), "tooltip visible before scope disposal");

    ig_input_pointer_down(ctx, win, cr.x + 25.0f, cr.y + 25.0f, IG_MOUSE_LEFT, 720u);
    CHECK(sd.disposed && !ig_node_is_alive(ctx, cv), "on_pointer self-disposed canvas scope with 0 UAF");
    CHECK(!ig_tooltip_is_visible(tips), "visible tooltip cleanly hidden on ig_scope_dispose");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

int main(void) {
    test_all_primitives_and_render_plan();
    test_hit_regions_stack_tooltips_and_viewport_transform();
    test_viewport_math_touch_and_zero_alloc_1000_frames();
    test_animate_sig_and_scope_cleanup();
    test_adversarial_regressions();

    printf("test_v5_m2_canvas: %u passed, %u failed\n", g_pass, g_fail);
    return g_fail == 0u ? 0 : 1;
}
