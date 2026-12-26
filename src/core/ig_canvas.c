#include "ig_canvas_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Immediate-Inside-Retained IG_CANVAS_2D Painter ====================
 * Pure ISO C11, zero per-frame heap allocations in steady state, zero backend shader changes.
 * Streams standard ig_render_plan_t commands (RECT, SHADOW, VECTOR_PATH, TEXT, IMAGE, CLIP)
 * identical across Native Vulkan, WebGPU WGSL, and WebGL2 GLSL ES 3.00.
 */

#define IG_PAINTER_MAX_STATE 16u
#define IG_CANVAS_PI         3.14159265358979323846f
#define IG_CANVAS_TAU        6.28318530717958647692f
#define IG_CANVAS_TIP_DELAY  450u

typedef struct {
    float    tx, ty;
    float    sx, sy;
    float    opacity;
    uint8_t  clip_depth;
    uint32_t clip_overflow;
} ig_paint_state_t;

struct ig_painter {
    ig_ctx_t         *ctx;
    ig_render_plan_t *plan;
    ig_canvas_rt_t   *rt;
    ig_node_t         node;
    ig_rect_t         canvas_rect;
    ig_paint_state_t  cur;
    ig_paint_state_t  stack[IG_PAINTER_MAX_STATE];
    uint32_t          sp;
    uint32_t          save_overflow;
    ig_rect_t         clip_stack[IG_PAINTER_MAX_STATE + 1u];
    uint32_t          clip_depth;
    uint32_t          clip_overflow;
};

/* ==================== Geometry & Transform Helpers ==================== */

static inline ig_vec2_t paint_xform_pt(const ig_painter_t *p, float lx, float ly) {
    ig_vec2_t out = {
        p->canvas_rect.x + lx * p->cur.sx + p->cur.tx,
        p->canvas_rect.y + ly * p->cur.sy + p->cur.ty
    };
    return out;
}

static inline float paint_avg_scale(const ig_painter_t *p) {
    return 0.5f * (fabsf(p->cur.sx) + fabsf(p->cur.sy));
}

static inline ig_rect_t paint_xform_rect(const ig_painter_t *p, ig_rect_t r) {
    ig_vec2_t a = paint_xform_pt(p, r.x, r.y);
    ig_vec2_t b = paint_xform_pt(p, r.x + r.w, r.y + r.h);
    float x0 = a.x < b.x ? a.x : b.x;
    float y0 = a.y < b.y ? a.y : b.y;
    float x1 = a.x > b.x ? a.x : b.x;
    float y1 = a.y > b.y ? a.y : b.y;
    ig_rect_t out = { x0, y0, x1 - x0, y1 - y0 };
    return out;
}

static inline ig_radii_t paint_scale_radii(const ig_painter_t *p, ig_radii_t r) {
    float s = paint_avg_scale(p);
    ig_radii_t out = { r.tl * s, r.tr * s, r.br * s, r.bl * s };
    return out;
}

static inline ig_rgba_t paint_apply_op(const ig_painter_t *p, ig_rgba_t c) {
    c.a = ig_clampf(c.a * p->cur.opacity, 0.0f, 1.0f);
    return c;
}

/* Zero-alloc vector tessellator, curves, arcs, circles, polygons & dashed strokes */
#include "ig_canvas_tess.h"

/* ==================== Painter State Stack & Clips ==================== */

void ig_paint_save(ig_painter_t *p) {
    if (!p) return;
    if (p->sp >= IG_PAINTER_MAX_STATE) {
        p->save_overflow++;
        return;
    }
    ig_paint_state_t s = p->cur;
    s.clip_depth    = (uint8_t)p->clip_depth;
    s.clip_overflow = p->clip_overflow;
    p->stack[p->sp++] = s;
}

void ig_paint_restore(ig_painter_t *p) {
    if (!p) return;
    if (p->save_overflow > 0u) {
        p->save_overflow--;
        return;
    }
    if (p->sp == 0u) return;
    ig_paint_state_t s = p->stack[--p->sp];
    while (p->clip_overflow > s.clip_overflow) {
        ig_paint_pop_clip(p);
    }
    while (p->clip_depth > (uint32_t)s.clip_depth) {
        ig_paint_pop_clip(p);
    }
    p->cur = s;
}

void ig_paint_translate(ig_painter_t *p, float dx, float dy) {
    if (!p || !isfinite(dx) || !isfinite(dy)) return;
    float ntx = p->cur.tx + dx * p->cur.sx;
    float nty = p->cur.ty + dy * p->cur.sy;
    if (isfinite(ntx) && isfinite(nty)) {
        p->cur.tx = ntx;
        p->cur.ty = nty;
    }
}

void ig_paint_scale(ig_painter_t *p, float sx, float sy) {
    if (!p || !isfinite(sx) || !isfinite(sy)) return;
    float nsx = p->cur.sx * sx;
    float nsy = p->cur.sy * sy;
    if (isfinite(nsx) && isfinite(nsy)) {
        p->cur.sx = nsx;
        p->cur.sy = nsy;
    }
}

void ig_paint_apply_viewport(ig_painter_t *p, const ig_viewport_2d_t *vp) {
    if (!p || !vp) return;
    float px = isfinite(vp->pan_x) ? vp->pan_x : 0.0f;
    float py = isfinite(vp->pan_y) ? vp->pan_y : 0.0f;
    float z  = (isfinite(vp->zoom) && vp->zoom > 1e-5f) ? vp->zoom : 1.0f;
    ig_paint_translate(p, px, py);
    ig_paint_scale(p, z, z);
}

void ig_paint_set_opacity(ig_painter_t *p, float alpha) {
    if (!p || !isfinite(alpha)) return;
    p->cur.opacity = ig_clampf(alpha, 0.0f, 1.0f);
}

void ig_paint_mul_opacity(ig_painter_t *p, float alpha) {
    if (!p || !isfinite(alpha)) return;
    p->cur.opacity = ig_clampf(p->cur.opacity * alpha, 0.0f, 1.0f);
}

void ig_paint_push_clip(ig_painter_t *p, ig_rect_t local_rect, ig_radii_t radius) {
    if (!p) return;
    if (p->clip_depth >= IG_PAINTER_MAX_STATE) {
        p->clip_overflow++;
        return;
    }
    ig_rect_t  cl = { 0.0f, 0.0f, 0.0f, 0.0f };
    ig_radii_t rd = ig_radii_all(0.0f);
    bool valid = isfinite(local_rect.x) && isfinite(local_rect.y) &&
                 isfinite(local_rect.w) && isfinite(local_rect.h) &&
                 local_rect.w > 0.0f && local_rect.h > 0.0f;
    if (valid) {
        ig_rect_t sr  = paint_xform_rect(p, local_rect);
        rd            = paint_scale_radii(p, radius);
        ig_rect_t par = p->clip_stack[p->clip_depth];
        cl            = ig_rect_intersect(par, sr);
        if (cl.w <= 0.0f || cl.h <= 0.0f) {
            cl = (ig_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
            rd = ig_radii_all(0.0f);
        } else {
            if (cl.x > sr.x + 0.5f) { rd.tl = 0.0f; rd.bl = 0.0f; }
            if (cl.y > sr.y + 0.5f) { rd.tl = 0.0f; rd.tr = 0.0f; }
            if (cl.x + cl.w < sr.x + sr.w - 0.5f) { rd.tr = 0.0f; rd.br = 0.0f; }
            if (cl.y + cl.h < sr.y + sr.h - 0.5f) { rd.bl = 0.0f; rd.br = 0.0f; }
        }
    }
    ig_render_cmd_t *cp = ig_render_plan_push_cmd(p->plan, IG_CMD_CLIP_PUSH, p->node);
    if (!cp) return;
    cp->rect   = cl;
    cp->radius = rd;
    p->clip_depth++;
    p->clip_stack[p->clip_depth] = cl;
}

void ig_paint_pop_clip(ig_painter_t *p) {
    if (!p) return;
    if (p->clip_overflow > 0u) {
        p->clip_overflow--;
        return;
    }
    if (p->clip_depth == 0u) return;
    p->clip_depth--;
    (void)ig_render_plan_push_cmd(p->plan, IG_CMD_CLIP_POP, p->node);
}

/* ==================== Rects, Gradients & Shadows ==================== */

void ig_paint_rect(ig_painter_t *p, ig_rect_t rect, ig_rgba_t fill) {
    ig_paint_round_rect(p, rect, ig_radii_all(0.0f), fill, 0.0f,
                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
}

void ig_paint_round_rect(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                         ig_rgba_t fill, float border_w, ig_rgba_t border_color,
                         float inner_rim) {
    if (!p || !isfinite(rect.x) || !isfinite(rect.y) || !isfinite(rect.w) || !isfinite(rect.h) ||
        !isfinite(border_w) || !isfinite(inner_rim) || rect.w <= 0.0f || rect.h <= 0.0f) return;
    ig_rgba_t fc = paint_apply_op(p, fill);
    ig_rgba_t bc = paint_apply_op(p, border_color);
    float bw = border_w > 0.0f ? (border_w * paint_avg_scale(p)) : 0.0f;
    bool has_fill = fc.a > 1e-4f;
    bool has_bd   = bw > 1e-4f && bc.a > 1e-4f;
    if (!has_fill && !has_bd) return;

    ig_render_cmd_t *rc = ig_render_plan_push_cmd(p->plan, IG_CMD_RECT, p->node);
    if (!rc) return;
    rc->rect         = paint_xform_rect(p, rect);
    rc->radius       = paint_scale_radii(p, radius);
    rc->bg_kind      = has_fill ? IG_BG_SOLID : IG_BG_NONE;
    rc->color        = fc;
    rc->border_w     = has_bd ? bw : 0.0f;
    rc->border_color = has_bd ? bc : ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    rc->inner_rim    = has_fill ? ig_clampf(inner_rim * p->cur.opacity, 0.0f, 1.0f) : 0.0f;
}

static void paint_gradient_common(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                                  ig_bg_kind_t kind, float angle_deg,
                                  const ig_grad_stop_t *stops, uint8_t stop_count) {
    if (!p || !stops || stop_count == 0u || !isfinite(angle_deg) ||
        !isfinite(rect.x) || !isfinite(rect.y) || !isfinite(rect.w) || !isfinite(rect.h) ||
        rect.w <= 0.0f || rect.h <= 0.0f) return;
    if (p->cur.opacity <= 1e-4f) return;
    uint8_t n = stop_count > 4u ? 4u : stop_count;
    ig_render_cmd_t *rc = ig_render_plan_push_cmd(p->plan, IG_CMD_RECT, p->node);
    if (!rc) return;
    rc->rect            = paint_xform_rect(p, rect);
    rc->radius          = paint_scale_radii(p, radius);
    rc->bg_kind         = kind;
    rc->grad_angle_deg  = angle_deg;
    rc->grad_stop_count = n;
    for (uint8_t i = 0u; i < n; i++) {
        rc->grad_stops[i].pos   = stops[i].pos;
        rc->grad_stops[i].color = paint_apply_op(p, stops[i].color);
    }
    rc->color = rc->grad_stops[0].color;
}

void ig_paint_gradient_linear(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                              float angle_deg, const ig_grad_stop_t *stops, uint8_t stop_count) {
    paint_gradient_common(p, rect, radius, IG_BG_LINEAR_GRAD, angle_deg, stops, stop_count);
}

void ig_paint_gradient_radial(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                              const ig_grad_stop_t *stops, uint8_t stop_count) {
    paint_gradient_common(p, rect, radius, IG_BG_RADIAL_GRAD, 0.0f, stops, stop_count);
}

void ig_paint_shadow(ig_painter_t *p, ig_rect_t rect, ig_radii_t radius,
                     float ox, float oy, float blur, float spread, ig_rgba_t color) {
    if (!p || !isfinite(rect.x) || !isfinite(rect.y) || !isfinite(rect.w) || !isfinite(rect.h) ||
        !isfinite(ox) || !isfinite(oy) || !isfinite(blur) || !isfinite(spread) ||
        rect.w <= 0.0f || rect.h <= 0.0f) return;
    ig_rgba_t sc_col = paint_apply_op(p, color);
    if (sc_col.a <= 1e-4f) return;
    ig_render_cmd_t *sc = ig_render_plan_push_cmd(p->plan, IG_CMD_SHADOW, p->node);
    if (!sc) return;
    float s = paint_avg_scale(p);
    sc->rect          = paint_xform_rect(p, rect);
    sc->radius        = paint_scale_radii(p, radius);
    sc->color         = sc_col;
    sc->shadow_ox     = ox * p->cur.sx;
    sc->shadow_oy     = oy * p->cur.sy;
    sc->shadow_blur   = blur * s;
    sc->shadow_spread = spread * s;
}

/* ==================== Typography & GPU Images ==================== */

void ig_paint_text(ig_painter_t *p, const char *text, ig_vec2_t pos,
                   ig_align_t align, ig_type_role_t role, uint8_t weight, ig_rgba_t color) {
    if (!p || !text || !text[0] || !isfinite(pos.x) || !isfinite(pos.y)) return;
    ig_rgba_t col = paint_apply_op(p, color);
    if (col.a <= 1e-4f) return;

    size_t len = strlen(text);
    float fpx = ig_tok_font_px(&p->ctx->tokens, role) * paint_avg_scale(p);
    if (!isfinite(fpx)) return;
    if (fpx < 4.0f) fpx = 4.0f;
    bool mono = ig_type_role_is_mono(role);
    uint8_t wt = (weight <= 3u) ? weight : ig_type_role_weight(role);

    float tw = ig_measure_str_px_w(p->ctx, text, len, fpx, mono, wt);
    if (!isfinite(tw)) return;
    float lh = ceilf(fpx * 1.38f);
    ig_vec2_t sp = paint_xform_pt(p, pos.x, pos.y);
    float rx = sp.x;
    uint8_t talign = (uint8_t)IG_TEXT_LEFT;
    if (align == IG_CENTER) {
        rx     = sp.x - tw * 0.5f;
        talign = (uint8_t)IG_TEXT_CENTER;
    } else if (align == IG_END) {
        rx     = sp.x - tw;
        talign = (uint8_t)IG_TEXT_RIGHT;
    }

    ig_render_cmd_t *tc = ig_render_plan_push_cmd(p->plan, IG_CMD_TEXT, p->node);
    if (!tc) return;
    tc->rect        = (ig_rect_t){ rx, sp.y, ceilf(tw) + 2.0f, lh };
    tc->color       = col;
    tc->font_px     = fpx;
    tc->font_weight = wt;
    tc->text_align  = talign;
    tc->monospace   = mono;
    tc->text_offset = ig_render_plan_copy_text(p->plan, text, (uint32_t)len);
    tc->text_len    = (uint32_t)len;
}

void ig_paint_image(ig_painter_t *p, ig_image_t image, ig_rect_t rect,
                    ig_image_fit_t fit, ig_radii_t radius, ig_rgba_t tint, float opacity) {
    if (!p || image == IG_IMAGE_NULL || !isfinite(opacity) ||
        !isfinite(rect.x) || !isfinite(rect.y) || !isfinite(rect.w) || !isfinite(rect.h) ||
        rect.w <= 0.0f || rect.h <= 0.0f) return;
    float eff_op = ig_clampf(opacity * p->cur.opacity, 0.0f, 1.0f);
    if (eff_op <= 1e-4f) return;

    ig_rect_t sr = paint_xform_rect(p, rect);
    ig_render_cmd_t *imc = ig_render_plan_push_cmd(p->plan, IG_CMD_IMAGE, p->node);
    if (!imc) return;
    imc->rect           = sr;
    imc->radius         = paint_scale_radii(p, radius);
    imc->opacity        = eff_op;
    imc->asset_id       = image;
    imc->color          = tint;
    imc->image_fit      = fit;
    imc->img_uv[0]      = 0.0f;
    imc->img_uv[1]      = 0.0f;
    imc->img_uv[2]      = 1.0f;
    imc->img_uv[3]      = 1.0f;
    imc->img_saturation = 1.0f;
    if (p->ctx->image_fill_cmd) {
        ig_node_content_t tmp_cn;
        memset(&tmp_cn, 0, sizeof(tmp_cn));
        tmp_cn.image_fit = fit;
        p->ctx->image_fill_cmd(p->ctx, imc, sr, &tmp_cn);
    }
}

/* ==================== Retained-Free Canvas Hit Regions ==================== */

static bool canvas_push_hit(ig_painter_t *p, uint64_t hit_id, uint8_t kind,
                            float x, float y, float w, float h,
                            ig_cursor_t cursor, const char *tooltip) {
    if (!p || !p->rt || hit_id == 0u) return false;
    if (!isfinite(x) || !isfinite(y) || !isfinite(w) || !isfinite(h)) return false;
    ig_rect_t active_clip = p->clip_stack[p->clip_depth];
    if (active_clip.w <= 0.0f || active_clip.h <= 0.0f) return false;
    ig_canvas_rt_t *rt = p->rt;
    if (rt->hit_count >= rt->hit_cap) {
        uint32_t ncap = rt->hit_cap ? rt->hit_cap * 2u : 32u;
        ig_canvas_hit_t *nh = (ig_canvas_hit_t *)ig_mem_realloc(
            &rt->alloc, rt->hits, (size_t)ncap * sizeof(ig_canvas_hit_t));
        if (!nh) return false;
        rt->hits    = nh;
        rt->hit_cap = ncap;
    }

    uint32_t tip_off = UINT32_MAX;
    uint32_t tip_len = 0u;
    if (tooltip && tooltip[0]) {
        size_t sl = strlen(tooltip);
        if (sl >= IG_CANVAS_TIP_MAX) sl = IG_CANVAS_TIP_MAX - 1u;
        uint32_t need = rt->tip_len + (uint32_t)sl + 1u;
        if (need > rt->tip_cap) {
            uint32_t ncap = rt->tip_cap ? rt->tip_cap * 2u : 256u;
            while (ncap < need) ncap *= 2u;
            char *nt = (char *)ig_mem_realloc(&rt->alloc, rt->tip_arena, ncap);
            if (nt) {
                rt->tip_arena = nt;
                rt->tip_cap   = ncap;
            }
        }
        if (rt->tip_arena && need <= rt->tip_cap) {
            tip_off = rt->tip_len;
            tip_len = (uint32_t)sl;
            memcpy(rt->tip_arena + tip_off, tooltip, sl);
            rt->tip_arena[tip_off + sl] = '\0';
            rt->tip_len += (uint32_t)sl + 1u;
        }
    }

    ig_canvas_hit_t *hr = &rt->hits[rt->hit_count++];
    hr->hit_id  = hit_id;
    hr->kind    = kind;
    hr->cursor  = cursor;
    hr->x       = x;
    hr->y       = y;
    hr->w       = w;
    hr->h       = h;
    hr->clip    = p->clip_stack[p->clip_depth];
    hr->tip_off = tip_off;
    hr->tip_len = tip_len;
    return true;
}

void ig_paint_hit_rect(ig_painter_t *p, uint64_t hit_id, ig_rect_t local_rect,
                       ig_cursor_t cursor, const char *tooltip) {
    if (!p || !isfinite(local_rect.x) || !isfinite(local_rect.y) ||
        !isfinite(local_rect.w) || !isfinite(local_rect.h) ||
        local_rect.w <= 0.0f || local_rect.h <= 0.0f) return;
    ig_rect_t sr = paint_xform_rect(p, local_rect);
    (void)canvas_push_hit(p, hit_id, IG_CANVAS_HIT_RECT, sr.x, sr.y, sr.w, sr.h, cursor, tooltip);
}

void ig_paint_hit_circle(ig_painter_t *p, uint64_t hit_id, float cx, float cy, float r,
                         ig_cursor_t cursor, const char *tooltip) {
    if (!p || !isfinite(cx) || !isfinite(cy) || !isfinite(r) || r <= 0.0f) return;
    ig_vec2_t ctr = paint_xform_pt(p, cx, cy);
    float rx = r * fabsf(p->cur.sx);
    float ry = r * fabsf(p->cur.sy);
    (void)canvas_push_hit(p, hit_id, IG_CANVAS_HIT_CIRCLE, ctr.x, ctr.y, rx, ry, cursor, tooltip);
}

static const ig_canvas_hit_t *canvas_hit_test(const ig_canvas_rt_t *rt, float sx, float sy) {
    if (!rt || rt->hit_count == 0u) return NULL;
    for (uint32_t i = rt->hit_count; i > 0u; i--) {
        const ig_canvas_hit_t *h = &rt->hits[i - 1u];
        if (h->clip.w <= 0.0f || h->clip.h <= 0.0f || !ig_rect_contains(h->clip, sx, sy)) {
            continue;
        }
        if (h->kind == IG_CANVAS_HIT_RECT) {
            if (sx >= h->x && sx <= h->x + h->w && sy >= h->y && sy <= h->y + h->h) {
                return h;
            }
        } else if (h->kind == IG_CANVAS_HIT_CIRCLE) {
            if (h->w > 1e-4f && h->h > 1e-4f) {
                float dx = (sx - h->x) / h->w;
                float dy = (sy - h->y) / h->h;
                if (dx * dx + dy * dy <= 1.0f) return h;
            }
        }
    }
    return NULL;
}

/* ==================== Interactive Hover, Tooltips & Events ==================== */

static ig_win_t canvas_find_win(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    for (int g = 0; g < 128 && !ig_node_is_null(cur); g++) {
        ig_win_t w = ig_node_window(ctx, cur);
        if (!ig_win_is_null(w)) return w;
        cur = ig_node_parent(ctx, cur);
    }
    return IG_WIN_NULL;
}

static void canvas_tip_hide(ig_canvas_rt_t *rt) {
    if (!rt || !rt->ctx) return;
    if (!ig_timer_is_null(rt->tip_timer)) {
        ig_timer_cancel(rt->ctx, rt->tip_timer);
        rt->tip_timer = IG_TIMER_NULL;
    }
    if (rt->tip_shown) {
        rt->tip_shown = false;
        ig_win_t win = !ig_win_is_null(rt->tip_win) ? rt->tip_win : canvas_find_win(rt->ctx, rt->node);
        rt->tip_win = IG_WIN_NULL;
        ig_tooltip_mgr_t *tips = ig_win_tooltips_peek(rt->ctx, win);
        if (tips) ig_tooltip_hide_for(tips, rt->node);
    }
}

static void canvas_tip_timer_cb(ig_ctx_t *ctx, void *ud) {
    ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ud;
    if (!rt) return;
    rt->tip_timer = IG_TIMER_NULL;
    if (!rt->active_tip[0] || rt->hover_hit_id == 0u || !ig_node_is_alive(ctx, rt->node)) return;
    ig_win_t win = canvas_find_win(ctx, rt->node);
    ig_tooltip_mgr_t *tips = ig_win_tooltips(ctx, win);
    if (tips) {
        ig_tooltip_show_for(tips, rt->node, rt->active_tip);
        rt->tip_win   = win;
        rt->tip_shown = true;
    }
}

static void canvas_set_cursor_if(ig_canvas_rt_t *rt, ig_cursor_t cur) {
    if (rt->last_cursor != cur) {
        rt->last_cursor = cur;
        ig_canvas_set_node_cursor_(rt->ctx, rt->node, cur);
    }
}

static void canvas_on_event(ig_ev_t *ev, void *ud) {
    ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ud;
    if (!rt || !ev || !ev->ctx) return;
    ig_ctx_t *ctx = ev->ctx;
    ig_node_t self = rt->node;

    if (rt->on_pointer) {
        rt->on_pointer(ev, rt->ud);
        if (!ig_node_is_alive(ctx, self) || ev->prevent_default) return;
    }

    switch (ev->type) {
        case IG_EV_POINTER_MOVE: {
            if (ig_canvas_viewport_move_pan_(rt, ev)) return;
            const ig_canvas_hit_t *h = canvas_hit_test(rt, ev->x, ev->y);
            uint64_t new_id = h ? h->hit_id : 0u;
            ig_cursor_t want_cur = IG_CURSOR_DEFAULT;
            if (h && h->cursor != IG_CURSOR_INHERIT) {
                want_cur = h->cursor;
            } else if (rt->viewport && rt->viewport->pan_enabled) {
                want_cur = IG_CURSOR_GRAB;
            }
            canvas_set_cursor_if(rt, want_cur);

            if (new_id != rt->hover_hit_id) {
                canvas_tip_hide(rt);
                rt->hover_hit_id  = new_id;
                rt->active_tip[0] = '\0';
                if (h && h->tip_off != UINT32_MAX && rt->tip_arena &&
                    h->tip_off + h->tip_len < rt->tip_cap && h->tip_len > 0u) {
                    uint32_t clen = h->tip_len < (IG_CANVAS_TIP_MAX - 1u)
                                  ? h->tip_len : (IG_CANVAS_TIP_MAX - 1u);
                    memcpy(rt->active_tip, rt->tip_arena + h->tip_off, clen);
                    rt->active_tip[clen] = '\0';
                    rt->tip_timer = ig_timer_after(ctx, IG_CANVAS_TIP_DELAY, canvas_tip_timer_cb, rt);
                }
            }
            uint64_t dispatch_id = rt->press_hit_id ? rt->press_hit_id : new_id;
            if (dispatch_id != 0u && rt->on_hit) {
                rt->on_hit(ctx, dispatch_id, ev, rt->ud);
            }
            break;
        }

        case IG_EV_POINTER_DOWN: {
            canvas_tip_hide(rt);
            const ig_canvas_hit_t *h = canvas_hit_test(rt, ev->x, ev->y);
            if (ev->button == IG_MOUSE_MIDDLE && ig_canvas_viewport_begin_pan_(rt, ev, false)) {
                return;
            }
            if (h) {
                rt->press_hit_id = h->hit_id;
                rt->press_button = ev->button;
                if (rt->on_hit) rt->on_hit(ctx, h->hit_id, ev, rt->ud);
            } else {
                rt->press_hit_id = 0u;
                (void)ig_canvas_viewport_begin_pan_(rt, ev, true);
            }
            break;
        }

        case IG_EV_POINTER_UP: {
            if (ig_canvas_viewport_end_pan_(rt, ev)) return;
            const ig_canvas_hit_t *h = canvas_hit_test(rt, ev->x, ev->y);
            uint64_t up_id = rt->press_hit_id ? rt->press_hit_id : (h ? h->hit_id : 0u);
            rt->press_hit_id = 0u;
            if (up_id != 0u && rt->on_hit) {
                rt->on_hit(ctx, up_id, ev, rt->ud);
            }
            break;
        }

        case IG_EV_CLICK:
        case IG_EV_DBLCLICK: {
            if (rt->panned_moved) {
                rt->panned_moved = false;
                return;
            }
            const ig_canvas_hit_t *h = canvas_hit_test(rt, ev->x, ev->y);
            if (h && rt->on_hit) {
                rt->on_hit(ctx, h->hit_id, ev, rt->ud);
            }
            break;
        }

        case IG_EV_CONTEXT_MENU: {
            canvas_tip_hide(rt);
            const ig_canvas_hit_t *h = canvas_hit_test(rt, ev->x, ev->y);
            if (h && rt->on_hit) {
                rt->on_hit(ctx, h->hit_id, ev, rt->ud);
                ev->prevent_default = true;
            }
            break;
        }

        case IG_EV_POINTER_LEAVE: {
            canvas_tip_hide(rt);
            rt->hover_hit_id  = 0u;
            rt->active_tip[0] = '\0';
            if (!rt->panning) {
                canvas_set_cursor_if(rt, IG_CURSOR_DEFAULT);
            }
            break;
        }

        case IG_EV_POINTER_CANCEL: {
            canvas_tip_hide(rt);
            rt->press_hit_id = 0u;
            ig_canvas_viewport_cancel_pan_(rt);
            break;
        }

        case IG_EV_WHEEL:
            ig_canvas_viewport_on_wheel_(rt, ev);
            break;

        default:
            break;
    }
}

/* ==================== Render-Plan Compile Hook & Lifecycle ==================== */

static void ig_canvas_compile_node_cb(ig_ctx_t *ctx, uint32_t node_idx,
                                      ig_render_plan_t *plan, ig_rect_t rect,
                                      ig_rect_t clip_rect, bool in_xform) {
    (void)in_xform;
    if (!ctx || !plan) return;
    ig_canvas_rt_t *rt = NULL;
    for (ig_canvas_rt_t *it = (ig_canvas_rt_t *)ctx->canvas_head; it; it = it->next) {
        if (it->node_idx == node_idx && ig_node_is_alive(ctx, it->node)) {
            rt = it;
            break;
        }
    }
    if (!rt || !rt->on_paint) return;

    rt->hit_count = 0u;
    rt->tip_len   = 0u;

    ig_painter_t painter;
    memset(&painter, 0, sizeof(painter));
    painter.ctx           = ctx;
    painter.plan          = plan;
    painter.rt            = rt;
    painter.node          = rt->node;
    painter.canvas_rect   = rect;
    painter.cur.sx        = 1.0f;
    painter.cur.sy        = 1.0f;
    painter.cur.opacity   = 1.0f;
    painter.clip_stack[0] = clip_rect;

    rt->on_paint(ctx, &painter, rect, rt->ud);

    painter.clip_overflow = 0u;
    while (painter.clip_depth > 0u) {
        ig_paint_pop_clip(&painter);
    }
}

static void canvas_track_any_sig(ig_ctx_t *ctx, ig_sig_t sig) {
    uint32_t sidx = 0u;
    if (!ctx || !ig_sig_resolve(ctx, sig, &sidx)) return;
    switch ((ig_val_kind_t)ctx->sigs.kind[sidx]) {
        case IG_VAL_BOOL: (void)ig_sig_get_bool(ctx, sig); break;
        case IG_VAL_I32:  (void)ig_sig_get_i32(ctx, sig);  break;
        case IG_VAL_F32:  (void)ig_sig_get_f32(ctx, sig);  break;
        case IG_VAL_RGBA: (void)ig_sig_get_rgba(ctx, sig); break;
        case IG_VAL_STR:  (void)ig_sig_get_str(ctx, sig);  break;
        case IG_VAL_PTR:  (void)ig_sig_get_ptr(ctx, sig);  break;
    }
}

static void canvas_watch_effect(ig_ctx_t *ctx, void *ud) {
    ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->node)) return;
    if (!ig_sig_is_null(rt->watch_sig))     canvas_track_any_sig(ctx, rt->watch_sig);
    if (!ig_sig_is_null(rt->vp_change_sig)) canvas_track_any_sig(ctx, rt->vp_change_sig);
    ig_node_mark_dirty(ctx, rt->node, IG_DIRTY_PAINT);
}

static void canvas_frame_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms; (void)dt_sec;
    ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ud;
    if (rt && ig_node_is_alive(ctx, rt->node)) {
        ig_node_mark_dirty(ctx, rt->node, IG_DIRTY_PAINT);
    }
}

static void canvas_rt_cleanup(void *ud) {
    ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ud;
    if (!rt) return;
    ig_ctx_t *ctx = rt->ctx;
    canvas_tip_hide(rt);
    if (ctx) {
        ig_canvas_rt_t *prev = NULL;
        ig_canvas_rt_t *cur  = (ig_canvas_rt_t *)ctx->canvas_head;
        while (cur) {
            if (cur == rt) {
                if (prev) prev->next = cur->next;
                else      ctx->canvas_head = cur->next;
                break;
            }
            prev = cur;
            cur  = cur->next;
        }
        if (!ctx->canvas_head) {
            ctx->canvas_compile_node = NULL;
            ctx->canvas_touch_hook   = NULL;
        }
    }
    ig_canvas_hook_release_();
    ig_mem_free(&rt->alloc, rt->hits);
    ig_mem_free(&rt->alloc, rt->tip_arena);
    ig_mem_free(&rt->alloc, rt->scratch_pts);
    ig_mem_free(&rt->alloc, rt->scratch_dash_pts);
    ig_mem_free(&rt->alloc, rt->scratch_ring);
    rt->hits             = NULL;
    rt->tip_arena        = NULL;
    rt->scratch_pts      = NULL;
    rt->scratch_dash_pts = NULL;
    rt->scratch_ring     = NULL;
}

ig_node_t ig_build_canvas_2d(ig_ctx_t *ctx, const ig_canvas_2d_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    ig_canvas_2d_t def;
    if (!spec) {
        memset(&def, 0, sizeof(def));
        spec = &def;
    }

    ig_node_t node = ig_node_create(ctx, IG_NODE_CUSTOM);
    if (ig_node_is_null(node)) return IG_NODE_NULL;
    ig_node_t parent = ig_builder_parent(ctx);
    if (!ig_node_is_null(parent)) ig_node_append(ctx, parent, node);

    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, node, &nidx)) return IG_NODE_NULL;

    ig_layout_in_t li = ig_layout_in_default();
    li.width         = (ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_grow(1.0f);
    li.height        = (ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h : ig_rem(14.0f);
    li.min_w         = spec->min_w;
    li.min_h         = spec->min_h;
    li.clip_overflow = !spec->no_clip;
    ig_node_set_layout(ctx, node, &li);

    bool is_interactive = (spec->on_hit != NULL) || (spec->on_pointer != NULL) ||
                          (spec->viewport != NULL);
    ig_style_t st = ig_style_default();
    if (spec->bg_tok != IG_TOK_NONE) {
        st.bg_kind = IG_BG_SOLID;
        st.bg_tok  = spec->bg_tok;
    }
    if (spec->border_tok != IG_TOK_NONE) {
        st.border_w   = 1.0f;
        st.border_tok = spec->border_tok;
    }
    float rad = spec->radius > 0.0f
              ? spec->radius
              : (spec->radius_rem > 0.0f ? ig_rem_px(&ctx->tokens, spec->radius_rem) : 0.0f);
    if (rad > 0.0f) st.radius = ig_radii_all(rad);
    if (spec->decorative && !is_interactive) {
        st.pointer_events = IG_PE_NONE;
    } else if (is_interactive) {
        st.focus_ring_enabled = true;
        if (spec->viewport && spec->viewport->pan_enabled) {
            st.cursor = IG_CURSOR_GRAB;
        }
    }
    ig_node_set_style(ctx, node, &st);

    if (spec->decorative) {
        ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_NONE);
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, true);
    } else {
        ig_a11y_set_role(ctx, node, is_interactive ? IG_A11Y_ROLE_GROUP : IG_A11Y_ROLE_IMAGE);
        ig_a11y_set_label(ctx, node,
                          (spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : "2D Canvas");
        if (is_interactive) {
            ig_a11y_set_states(ctx, node, IG_A11Y_STATE_FOCUSABLE, true);
        }
    }

    ig_canvas_rt_t *rt = (ig_canvas_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_canvas_rt_t));
    if (!rt) return node;
    rt->alloc         = ctx->alloc;
    rt->ctx           = ctx;
    rt->node          = node;
    rt->node_idx      = nidx;
    rt->on_paint      = spec->on_paint;
    rt->on_hit        = spec->on_hit;
    rt->on_pointer    = spec->on_pointer;
    rt->ud            = spec->ud;
    rt->viewport      = spec->viewport;
    rt->watch_sig     = spec->watch_sig;
    rt->vp_change_sig = spec->viewport ? spec->viewport->change_sig : IG_SIG_NULL;
    rt->last_cursor   = st.cursor;

    rt->next         = (ig_canvas_rt_t *)ctx->canvas_head;
    ctx->canvas_head = rt;
    ctx->canvas_compile_node = ig_canvas_compile_node_cb;
    if (spec->viewport) {
        ctx->canvas_touch_hook = ig_canvas_viewport_touch_hook_;
    }
    ig_canvas_hook_retain_();
    ig_on_cleanup(ctx, canvas_rt_cleanup, rt);

    if (!ig_sig_is_null(rt->watch_sig) || !ig_sig_is_null(rt->vp_change_sig)) {
        (void)ig_effect_create(ctx, canvas_watch_effect, rt);
    }
    if (!ig_sig_is_null(spec->animate_sig)) {
        rt->frame_sub = ig_on_frame(ctx, spec->animate_sig, canvas_frame_cb, rt);
    }

    if (is_interactive) {
        ig_node_on(ctx, node, IG_EV_POINTER_MOVE,  false, canvas_on_event, rt);
        ig_node_on(ctx, node, IG_EV_POINTER_DOWN,  false, canvas_on_event, rt);
        ig_node_on(ctx, node, IG_EV_POINTER_UP,    false, canvas_on_event, rt);
        ig_node_on(ctx, node, IG_EV_CLICK,         false, canvas_on_event, rt);
        ig_node_on(ctx, node, IG_EV_DBLCLICK,      false, canvas_on_event, rt);
        ig_node_on(ctx, node, IG_EV_CONTEXT_MENU,  false, canvas_on_event, rt);
        ig_node_on(ctx, node, IG_EV_POINTER_LEAVE,  false, canvas_on_event, rt);
        ig_node_on(ctx, node, IG_EV_POINTER_CANCEL, false, canvas_on_event, rt);
        ig_node_on(ctx, node, IG_EV_WHEEL,          false, canvas_on_event, rt);
    }

    ctx->build_last = node;
    return node;
}

void ig_canvas_invalidate(ig_ctx_t *ctx, ig_node_t canvas_node) {
    if (ctx && ig_node_is_alive(ctx, canvas_node)) {
        ig_node_mark_dirty(ctx, canvas_node, IG_DIRTY_PAINT);
    }
}

uint64_t ig_canvas_hovered_hit(const ig_ctx_t *ctx, ig_node_t canvas_node) {
    if (!ctx) return 0u;
    for (const ig_canvas_rt_t *rt = (const ig_canvas_rt_t *)ctx->canvas_head; rt; rt = rt->next) {
        if (ig_node_eq(rt->node, canvas_node)) return rt->hover_hit_id;
    }
    return 0u;
}
