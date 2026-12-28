#ifndef IG_WASM_RENDER_H
#define IG_WASM_RENDER_H

/* ==================== Render Plan Flattener ==================== */

typedef struct {
    float    x0, y0, x1, y1;
    uint32_t shadow_node_raw;
} wasm_dirty_rect_t;

typedef struct {
    bool              has_blur;
    uint32_t          last_blur_q;
    uint32_t          last_blur_op_idx;
    wasm_dirty_rect_t rects[64];
    uint32_t          count;
    bool              overflow;
} wasm_blur_dirty_t;

static void wasm_blur_dirty_reset(wasm_blur_dirty_t *bd, uint32_t blur_q, uint32_t op_idx) {
    bd->has_blur         = true;
    bd->last_blur_q      = blur_q;
    bd->last_blur_op_idx = op_idx;
    bd->count            = 0u;
    bd->overflow         = false;
}

static __attribute__((noinline)) void wasm_blur_dirty_add(wasm_blur_dirty_t *bd, float x0, float y0, float x1, float y1,
                                uint32_t shadow_node_raw) {
    if (!g_ig_blur_registered || !bd->has_blur || bd->overflow) return;
    if (x1 <= x0 || y1 <= y0) return;
    if (bd->count < 64u) {
        wasm_dirty_rect_t *r = &bd->rects[bd->count++];
        r->x0 = x0; r->y0 = y0; r->x1 = x1; r->y1 = y1;
        r->shadow_node_raw = shadow_node_raw;
    } else {
        bd->overflow = true;
    }
}

static bool wasm_blur_dirty_overlaps(const wasm_blur_dirty_t *bd, float x0, float y0,
                                     float x1, float y1, uint32_t node_raw) {
    if (!bd->has_blur || bd->overflow) return true;
    for (uint32_t i = 0u; i < bd->count; i++) {
        const wasm_dirty_rect_t *r = &bd->rects[i];
        if (node_raw != 0u && r->shadow_node_raw == node_raw) continue;
        if (x0 < r->x1 && x1 > r->x0 && y0 < r->y1 && y1 > r->y0) return true;
    }
    return false;
}

static __attribute__((noinline)) void wasm_clip_intersect_rounded(const float prev_r[4], const float prev_rad[4],
                                        float x0, float y0, float x1, float y1,
                                        const float nr[4],
                                        float out_r[4], float out_rad[4]) {
    float ix0 = fmaxf(prev_r[0], x0);
    float iy0 = fmaxf(prev_r[1], y0);
    float ix1 = fminf(prev_r[2], x1);
    float iy1 = fminf(prev_r[3], y1);
    out_r[0] = ix0; out_r[1] = iy0; out_r[2] = ix1; out_r[3] = iy1;
    float r_tl = (ix0 > x0 + 0.5f || iy0 > y0 + 0.5f) ? 0.0f : nr[0];
    float r_tr = (ix1 < x1 - 0.5f || iy0 > y0 + 0.5f) ? 0.0f : nr[1];
    float r_br = (ix1 < x1 - 0.5f || iy1 < y1 - 0.5f) ? 0.0f : nr[2];
    float r_bl = (ix0 > x0 + 0.5f || iy1 < y1 - 0.5f) ? 0.0f : nr[3];
    if (ix0 <= prev_r[0] + 1.0f && iy0 <= prev_r[1] + 1.0f) r_tl = fmaxf(r_tl, prev_rad[0]);
    if (ix1 >= prev_r[2] - 1.0f && iy0 <= prev_r[1] + 1.0f) r_tr = fmaxf(r_tr, prev_rad[1]);
    if (ix1 >= prev_r[2] - 1.0f && iy1 >= prev_r[3] - 1.0f) r_br = fmaxf(r_br, prev_rad[2]);
    if (ix0 <= prev_r[0] + 1.0f && iy1 >= prev_r[3] - 1.0f) r_bl = fmaxf(r_bl, prev_rad[3]);
    out_rad[0] = r_tl; out_rad[1] = r_tr; out_rad[2] = r_br; out_rad[3] = r_bl;
}

static __attribute__((noinline)) void wasm_mat2d_bounds(wasm_mat2d_t m, float x, float y, float w, float h,
                              float *ox0, float *oy0, float *ox1, float *oy1) {
    float xs[4] = { x, x + w, x, x + w };
    float ys[4] = { y, y, y + h, y + h };
    float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
    for (int k = 0; k < 4; k++) {
        float px = m.a * xs[k] + m.b * ys[k] + m.tx;
        float py = m.c * xs[k] + m.d * ys[k] + m.ty;
        if (px < minx) minx = px;
        if (py < miny) miny = py;
        if (px > maxx) maxx = px;
        if (py > maxy) maxy = py;
    }
    *ox0 = minx; *oy0 = miny; *ox1 = maxx; *oy1 = maxy;
}

static __attribute__((noinline)) void wasm_blur_dirty_add_xform(wasm_blur_dirty_t *bd, wasm_mat2d_t mat,
                                      const float clip[4], float x, float y, float w, float h) {
    if (!g_ig_blur_registered || !bd || !bd->has_blur || bd->overflow) return;
    float x0, y0, x1, y1;
    wasm_mat2d_bounds(mat, x, y, w, h, &x0, &y0, &x1, &y1);
    wasm_blur_dirty_add(bd, fmaxf(clip[0], x0), fmaxf(clip[1], y0),
                        fminf(clip[2], x1), fminf(clip[3], y1), 0u);
}

static void wasm_flatten_clip_push(const ig_render_cmd_t *c, float scale, wasm_mat2d_t mat,
                                   const wasm_clip_entry_t *ce, wasm_clip_entry_t *ne) {
    float nx0, ny0, nx1, ny1;
    float nr[4];
    const float cr[4] = { c->radius.tl, c->radius.tr, c->radius.br, c->radius.bl };
    if (c->border_w > 0.01f && c->rect.w > 0.0f && c->rect.h > 0.0f) {
        float bw = c->border_w;
        float bw_phys = fmaxf(1.0f, roundf(bw * scale));
        nx0 = roundf((c->rect.x - bw) * scale) + bw_phys;
        ny0 = roundf((c->rect.y - bw) * scale) + bw_phys;
        nx1 = roundf((c->rect.x + c->rect.w + bw) * scale) - bw_phys;
        ny1 = roundf((c->rect.y + c->rect.h + bw) * scale) - bw_phys;
        if (nx1 < nx0) nx1 = nx0;
        if (ny1 < ny0) ny1 = ny0;
        for (int k = 0; k < 4; k++) {
            nr[k] = (cr[k] > 0.001f) ? fmaxf(0.0f, (cr[k] + bw) * scale - bw_phys) : 0.0f;
        }
    } else {
        nx0 = roundf(c->rect.x * scale);
        ny0 = roundf(c->rect.y * scale);
        nx1 = roundf((c->rect.x + c->rect.w) * scale);
        ny1 = roundf((c->rect.y + c->rect.h) * scale);
        nr[0] = c->radius.tl * scale;
        nr[1] = c->radius.tr * scale;
        nr[2] = c->radius.br * scale;
        nr[3] = c->radius.bl * scale;
    }
    memset(ne, 0, sizeof(*ne));
    bool mat_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f);
    if (mat_axis) {
        float tx0 = mat.a * nx0 + mat.tx;
        float tx1 = mat.a * nx1 + mat.tx;
        if (tx0 > tx1) { float t = tx0; tx0 = tx1; tx1 = t; }
        float ty0 = mat.d * ny0 + mat.ty;
        float ty1 = mat.d * ny1 + mat.ty;
        if (ty0 > ty1) { float t = ty0; ty0 = ty1; ty1 = t; }
        float rsc = fminf(fabsf(mat.a), fabsf(mat.d));
        for (int rk = 0; rk < 4; rk++) nr[rk] *= rsc;

        wasm_clip_intersect_rounded(ce->screen_rect, ce->screen_radii,
                                    tx0, ty0, tx1, ty1, nr,
                                    ne->screen_rect, ne->screen_radii);
        ne->has_oriented = false;
    } else {
        float ax0, ay0, ax1, ay1;
        wasm_mat2d_bounds(mat, nx0, ny0, nx1 - nx0, ny1 - ny0, &ax0, &ay0, &ax1, &ay1);
        ne->screen_rect[0] = fmaxf(ce->screen_rect[0], ax0);
        ne->screen_rect[1] = fmaxf(ce->screen_rect[1], ay0);
        ne->screen_rect[2] = fminf(ce->screen_rect[2], ax1);
        ne->screen_rect[3] = fminf(ce->screen_rect[3], ay1);
        ne->has_oriented   = true;
        ne->clip_mat       = mat;
        if (ce->has_oriented && wmat_approx_eq(&mat, &ce->clip_mat)) {
            wasm_clip_intersect_rounded(ce->local_rect, ce->local_radii,
                                        nx0, ny0, nx1, ny1, nr,
                                        ne->local_rect, ne->local_radii);
        } else {
            ne->local_rect[0] = nx0; ne->local_rect[1] = ny0;
            ne->local_rect[2] = nx1; ne->local_rect[3] = ny1;
            memcpy(ne->local_radii, nr, sizeof(ne->local_radii));
        }
    }
}

static void wasm_flatten_backdrop_blur(const ig_render_cmd_t *c, float phys_w, float phys_h,
                                       float scale, bool is_dark,
                                       const float clip[4], const float screen_clip[4],
                                       wasm_mat2d_t mat, float op, wasm_blur_dirty_t *bd) {
    float b_px = c->blur_px * scale;
    uint32_t blur_q = (uint32_t)floorf(fmaxf(0.0f, b_px) * 2.0f + 0.5f);
    float bx0, by0, bx1, by1;
    wasm_mat2d_bounds(mat, c->rect.x * scale, c->rect.y * scale,
                      c->rect.w * scale, c->rect.h * scale, &bx0, &by0, &bx1, &by1);
    float qx0 = fmaxf(screen_clip[0], bx0);
    float qy0 = fmaxf(screen_clip[1], by0);
    float qx1 = fminf(screen_clip[2], bx1);
    float qy1 = fminf(screen_clip[3], by1);
    bool need_blur = !bd || !bd->has_blur || bd->last_blur_q != blur_q ||
                     wasm_blur_dirty_overlaps(bd, qx0, qy0, qx1, qy1, c->node.raw);
    if (qx1 > qx0 && qy1 > qy0) {
        float pad = ceilf(fminf(b_px, 32.0f) * 2.5f) + 24.0f;
        float px0 = fmaxf(0.0f, qx0 - pad);
        float py0 = fmaxf(0.0f, qy0 - pad);
        float px1 = fminf(phys_w, qx1 + pad);
        float py1 = fminf(phys_h, qy1 + pad);
        if (need_blur && g_op_count < WASM_MAX_OPS) {
            uint32_t op_idx = g_op_count++;
            wasm_draw_op_t *bo = &g_ops[op_idx];
            memset(bo, 0, sizeof(*bo));
            bo->kind         = 2u; /* BLUR */
            bo->blur_px      = b_px;
            bo->clip_rect[0] = px0;
            bo->clip_rect[1] = py0;
            bo->clip_rect[2] = px1;
            bo->clip_rect[3] = py1;
            if (bd) wasm_blur_dirty_reset(bd, blur_q, op_idx);
        } else if (!need_blur && bd && bd->has_blur && bd->last_blur_op_idx < g_op_count) {
            wasm_draw_op_t *bo = &g_ops[bd->last_blur_op_idx];
            if (bo->kind == 2u) {
                if (px0 < bo->clip_rect[0]) bo->clip_rect[0] = px0;
                if (py0 < bo->clip_rect[1]) bo->clip_rect[1] = py0;
                if (px1 > bo->clip_rect[2]) bo->clip_rect[2] = px1;
                if (py1 > bo->clip_rect[3]) bo->clip_rect[3] = py1;
            }
        }
    }
    wasm_gpu_quad_t q;
    wasm_init_quad_base(&q, 3.0f, clip, mat, op);
    q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
    q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
    wasm_set_quad_radii(q.radii, c->radius, scale);
    wasm_set_quad_rgba(q.fill_rgba, c->color);
    wasm_set_quad_rgba(q.border_rgba, c->border_color);
    q.params[1] = c->glass_crystal ? ((c->glass_bevel_px > 0.5f ? c->glass_bevel_px : 7.0f) * scale) : 0.0f;
    q.params[2] = c->glass_crystal ? 1.0f : 0.0f;
    q.params[3] = is_dark ? 1.0f : 0.0f;
    wasm_push_quad(&q);
    if (bd) {
        wasm_blur_dirty_add(bd, fmaxf(screen_clip[0], bx0), fmaxf(screen_clip[1], by0),
                            fminf(screen_clip[2], bx1), fminf(screen_clip[3], by1), 0u);
    }
}

static void wasm_flatten_rect_cmd(const ig_render_cmd_t *c, float scale,
                                  const float clip[4], const float screen_clip[4],
                                  wasm_mat2d_t mat, float op, wasm_blur_dirty_t *bd) {
    wasm_gpu_quad_t q;
    wasm_init_quad_base(&q, 0.0f, clip, mat, op);
    bool is_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                    fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
    if (is_axis) {
        float rx0 = roundf(c->rect.x * scale);
        float ry0 = roundf(c->rect.y * scale);
        float rx1 = roundf((c->rect.x + c->rect.w) * scale);
        float ry1 = roundf((c->rect.y + c->rect.h) * scale);
        q.rect[0] = rx0; q.rect[1] = ry0;
        q.rect[2] = (c->rect.w <= 4.0f)
                  ? fmaxf(1.0f, roundf(c->rect.w * scale))
                  : fmaxf(1.0f, rx1 - rx0);
        q.rect[3] = (c->rect.h <= 4.0f)
                  ? fmaxf(1.0f, roundf(c->rect.h * scale))
                  : fmaxf(1.0f, ry1 - ry0);
    } else {
        q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
        q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
    }
    wasm_set_quad_rgba(q.fill_rgba, c->color);
    wasm_set_quad_rgba(q.border_rgba, c->border_color);
    wasm_set_quad_radii(q.radii, c->radius, scale);
    q.params[1] = (is_axis && c->border_w > 0.01f)
                ? fmaxf(1.0f, roundf(c->border_w * scale))
                : (c->border_w * scale);
    q.params[2] = (float)c->bg_kind;
    q.params[3] = (c->bg_kind == IG_BG_SHIMMER)
                ? c->grad_angle_deg
                : (c->grad_angle_deg * (3.14159265358979323846f / 180.0f));
    q.xform_t[3] = (float)(c->grad_stop_count >= 2u ? c->grad_stop_count : 2u);
    q.extra1[0]  = c->inner_rim;
    q.extra1[1]  = c->tactile_sheen;
    q.extra1[2]  = fmaxf(1.0f, scale);
    q.extra1[3]  = c->light_perim;
    if (c->bg_kind == IG_BG_LINEAR_GRAD || c->bg_kind == IG_BG_RADIAL_GRAD) {
        const ig_grad_stop_t *gs = c->grad_stops;
        float *dst_stops[4] = { q.grad_s0, q.grad_s1, q.grad_s2, q.grad_s3 };
        for (int s = 0; s < 4; s++) {
            wasm_set_quad_rgba(dst_stops[s], gs[s].color);
            q.grad_pos[s] = gs[s].pos;
        }
    }
    wasm_push_quad(&q);
    wasm_blur_dirty_add_xform(bd, mat, screen_clip, q.rect[0], q.rect[1], q.rect[2], q.rect[3]);
}

static void wasm_flatten_shader_cmd(const ig_render_plan_t *plan, const ig_render_cmd_t *c,
                                    float phys_w, float phys_h, float scale,
                                    float ox_phys, float oy_phys, bool is_dark,
                                    const wasm_clip_entry_t *ce, bool use_oriented,
                                    const float clip[4], const float screen_clip[4],
                                    wasm_mat2d_t mat, float op, wasm_blur_dirty_t *bd) {
    if (!ig_ctx_has_shaders(g_ctx) || c->shader_id == 0u ||
        g_shader_ubo_count >= WASM_MAX_SHADER_DRAWS || g_op_count >= WASM_MAX_OPS) {
        return;
    }
    float drs_req = plan->shader_render_scale;
    bool use_drs  = (drs_req >= 0.25f && drs_req < 0.99f && phys_w >= 64.0f && phys_h >= 64.0f);
    float drs_w = phys_w, drs_h = phys_h;
    float sx = 1.0f, sy = 1.0f, sr = 1.0f;
    if (use_drs) {
        drs_w = floorf(phys_w * drs_req + 0.5f);
        drs_h = floorf(phys_h * drs_req + 0.5f);
        if (drs_w < 64.0f) drs_w = 64.0f;
        if (drs_h < 64.0f) drs_h = 64.0f;
        if (drs_w >= phys_w && drs_h >= phys_h) {
            use_drs = false;
            drs_w = phys_w;
            drs_h = phys_h;
        } else {
            if (drs_w > phys_w) drs_w = phys_w;
            if (drs_h > phys_h) drs_h = phys_h;
            sx = drs_w / phys_w;
            sy = drs_h / phys_h;
            sr = 0.5f * (sx + sy);
        }
    }

    uint32_t slot = g_shader_ubo_count++;
    float *ubo = g_shader_ubos + (size_t)slot * 128u;
    memset(ubo, 0, IG_SHADER_UBO_BYTES);
    /* 0: u_rect_px */
    ubo[0] = c->rect.x * scale * sx; ubo[1] = c->rect.y * scale * sy;
    ubo[2] = c->rect.w * scale * sx; ubo[3] = c->rect.h * scale * sy;
    /* 1: u_clip_rect */
    ubo[4] = clip[0] * sx; ubo[5] = clip[1] * sy;
    ubo[6] = clip[2] * sx; ubo[7] = clip[3] * sy;
    /* 2: u_clip_radii */
    const float *sh_cr = use_oriented ? ce->local_radii : ce->screen_radii;
    ubo[8]  = sh_cr[0] * sr; ubo[9]  = sh_cr[1] * sr;
    ubo[10] = sh_cr[2] * sr; ubo[11] = sh_cr[3] * sr;
    /* 3: u_radii */
    ubo[12] = c->radius.tl * scale * sr; ubo[13] = c->radius.tr * scale * sr;
    ubo[14] = c->radius.br * scale * sr; ubo[15] = c->radius.bl * scale * sr;
    /* 4: u_time_dpi */
    ubo[16] = c->shader_time_sec; ubo[17] = c->shader_dt_sec;
    ubo[18] = scale * sr;         ubo[19] = is_dark ? 1.0f : 0.0f;
    /* 5: u_flags */
    float plx = -1.0f, ply = -1.0f;
    if (plan->has_pointer && c->rect.w > 0.5f && c->rect.h > 0.5f) {
        float lx = ox_phys + plan->pointer_x * scale;
        float ly = oy_phys + plan->pointer_y * scale;
        (void)wmat_inv_pt(mat, lx, ly, &lx, &ly);
        plx = (lx - c->rect.x * scale) / (c->rect.w * scale);
        ply = (ly - c->rect.y * scale) / (c->rect.h * scale);
    }
    ubo[20] = op * c->opacity;
    ubo[21] = plan->reduced_motion ? 1.0f : 0.0f;
    ubo[22] = plx;
    ubo[23] = ply;
    /* 6: u_theme_bg */
    ubo[24] = plan->theme_bg.r; ubo[25] = plan->theme_bg.g;
    ubo[26] = plan->theme_bg.b; ubo[27] = plan->theme_bg.a;
    /* 7: u_theme_accent (respects per-subtree scoped .accent_sig) */
    ig_rgba_t sh_acc = (c->color.a > 0.001f) ? c->color : plan->theme_accent;
    ubo[28] = sh_acc.r; ubo[29] = sh_acc.g;
    ubo[30] = sh_acc.b; ubo[31] = sh_acc.a;
    /* 8..31: u_params[24] */
    if (c->shader_param_count > 0u && plan->shader_params) {
        uint32_t pc = c->shader_param_count;
        if (pc > IG_SHADER_MAX_PARAMS) pc = IG_SHADER_MAX_PARAMS;
        if (c->shader_param_offset + pc <= plan->shader_param_count) {
            memcpy(ubo + 32, plan->shader_params + c->shader_param_offset,
                   (size_t)pc * sizeof(float));
        }
    }

    wasm_draw_op_t *so = &g_ops[g_op_count++];
    memset(so, 0, sizeof(*so));
    so->kind    = 3u; /* SHADER */
    so->first   = slot;
    so->count   = c->shader_id;
    so->blur_px = use_drs ? 1.0f : 0.0f; /* 1.0 signals offscreen 1x DRS pass */
    if (ig_ctx_has_images(g_ctx)) {
        uint32_t sh_imgs[2] = { c->asset_id, c->image_b_id };
        memcpy(&so->clip_rect[0], sh_imgs, sizeof(sh_imgs));
    }
    so->vp_scale_op[0] = drs_w;      so->vp_scale_op[1] = drs_h;
    so->vp_scale_op[2] = scale * sr; so->vp_scale_op[3] = is_dark ? 1.0f : 0.0f;
    so->xform_mat[0] = mat.a;
    so->xform_mat[1] = mat.b * (sx / sy);
    so->xform_mat[2] = mat.c * (sy / sx);
    so->xform_mat[3] = mat.d;
    so->xform_t[0]   = mat.tx * sx;
    so->xform_t[1]   = mat.ty * sy;
    so->xform_t[2]   = op * c->opacity;
    so->xform_t[3]   = use_oriented ? 1.0f : 0.0f;
    wasm_blur_dirty_add_xform(bd, mat, screen_clip, c->rect.x * scale, c->rect.y * scale,
                              c->rect.w * scale, c->rect.h * scale);
}

static void wasm_flatten_image_cmd(const ig_render_cmd_t *c, float scale,
                                   const float clip[4], const float screen_clip[4],
                                   wasm_mat2d_t mat, float op, wasm_blur_dirty_t *bd) {
    if (!ig_ctx_has_images(g_ctx) || c->asset_id == 0u ||
        c->rect.w <= 0.01f || c->rect.h <= 0.01f) {
        return;
    }
    wasm_gpu_quad_t q;
    memset(&q, 0, sizeof(q));
    bool is_axis = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                    fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
    if (is_axis) {
        float rx0 = roundf(c->rect.x * scale);
        float ry0 = roundf(c->rect.y * scale);
        float rx1 = roundf((c->rect.x + c->rect.w) * scale);
        float ry1 = roundf((c->rect.y + c->rect.h) * scale);
        q.rect[0] = rx0; q.rect[1] = ry0;
        q.rect[2] = fmaxf(1.0f, rx1 - rx0);
        q.rect[3] = fmaxf(1.0f, ry1 - ry0);
    } else {
        q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
        q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
    }
    q.uv[0] = c->img_uv[0]; q.uv[1] = c->img_uv[1];
    q.uv[2] = c->img_uv[2]; q.uv[3] = c->img_uv[3];
    bool has_tint = (c->color.r > 0.0f || c->color.g > 0.0f || c->color.b > 0.0f || c->color.a > 0.0f);
    q.fill_rgba[0] = has_tint ? c->color.r : 1.0f;
    q.fill_rgba[1] = has_tint ? c->color.g : 1.0f;
    q.fill_rgba[2] = has_tint ? c->color.b : 1.0f;
    q.fill_rgba[3] = has_tint ? c->color.a : 1.0f;
    q.border_rgba[0] = fminf(q.uv[0], q.uv[2]);
    q.border_rgba[1] = fminf(q.uv[1], q.uv[3]);
    q.border_rgba[2] = fmaxf(q.uv[0], q.uv[2]);
    q.border_rgba[3] = fmaxf(q.uv[1], q.uv[3]);
    memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
    q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
    q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
    uint32_t mips = 1u;
    if ((c->img_flags & IG_IMAGE_MIPMAP) != 0u && (c->img_tex_w > 1u || c->img_tex_h > 1u)) {
        uint32_t md = c->img_tex_w > c->img_tex_h ? c->img_tex_w : c->img_tex_h;
        while (md > 1u && mips < 16u) { md >>= 1u; mips++; }
    }
    uint32_t img_flg = ((c->img_flags & IG_IMAGE_DATA_LINEAR) ? 1u : 0u)
                     | ((c->img_flags & IG_IMAGE_PREMUL) ? 2u : 0u)
                     | ((mips > 1u) ? 4u : 0u)
                     | (c->img_dimmed ? 8u : 0u);
    q.params[0] = 4.0f;
    q.params[1] = c->blur_px * scale;
    q.params[2] = c->img_saturation;
    q.params[3] = (float)img_flg;
    q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b;
    q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
    q.xform_t[0]   = mat.tx; q.xform_t[1] = mat.ty;
    q.xform_t[2]   = op * c->opacity;
    q.xform_t[3]   = (mips > 1u) ? (float)(mips - 1u) : 0.0f;
    q.extra1[0]    = (float)c->img_tex_w;
    q.extra1[1]    = (float)c->img_tex_h;
    wasm_push_image_quad(&q, c->asset_id);
    wasm_blur_dirty_add_xform(bd, mat, screen_clip, q.rect[0], q.rect[1], q.rect[2], q.rect[3]);
}

static void wasm_flatten_win(const wasm_win_slot_t *ws, float phys_w, float phys_h,
                             float scale, bool is_dark, wasm_blur_dirty_t *bd) {
    const ig_render_plan_t *plan = &ws->plan;
    float ox_phys = ws->offset_x * scale;
    float oy_phys = ws->offset_y * scale;

    /* Copy window's tessellated vectors into shared WASM vector buffer with vertex base offset */
    uint32_t vtx_base = g_vec_vtx_count;
    uint32_t idx_base = g_vec_idx_count;
    if (plan->vec_mesh.vtx_count > 0u && plan->vec_mesh.idx_count > 0u &&
        vtx_base + plan->vec_mesh.vtx_count <= WASM_MAX_VEC_VERTS &&
        idx_base + plan->vec_mesh.idx_count <= WASM_MAX_VEC_INDICES) {
        memcpy(g_vec_verts + vtx_base, plan->vec_mesh.verts,
               (size_t)plan->vec_mesh.vtx_count * sizeof(ig_vec_vtx_t));
        for (uint32_t k = 0u; k < plan->vec_mesh.idx_count; k++) {
            g_vec_indices[idx_base + k] = plan->vec_mesh.indices[k] + vtx_base;
        }
        g_vec_vtx_count += plan->vec_mesh.vtx_count;
        g_vec_idx_count += plan->vec_mesh.idx_count;
    }

    /* Portal drop shadow for popups & secondary windows */
    if (!ig_win_eq(ws->handle, g_primary_win)) {
        wasm_gpu_quad_t sh;
        memset(&sh, 0, sizeof(sh));
        sh.rect[0] = 0.0f; sh.rect[1] = 0.0f;
        sh.rect[2] = ws->w * scale; sh.rect[3] = ws->h * scale;
        sh.uv[0] = 0.0f; sh.uv[1] = 10.0f * scale; sh.uv[2] = 28.0f * scale; sh.uv[3] = 2.0f * scale;
        sh.fill_rgba[3] = is_dark ? 0.55f : 0.24f;
        sh.clip_rect[2] = phys_w; sh.clip_rect[3] = phys_h;
        sh.radii[0] = sh.radii[1] = sh.radii[2] = sh.radii[3] = 12.0f * scale;
        sh.params[0] = 2.0f;
        sh.xform_mat[0] = 1.0f; sh.xform_mat[3] = 1.0f;
        sh.xform_t[0] = ox_phys; sh.xform_t[1] = oy_phys; sh.xform_t[2] = 1.0f;
        wasm_push_quad(&sh);
        if (bd) wasm_blur_dirty_add(bd, 0.0f, 0.0f, phys_w, phys_h, 0u);
    }

    wasm_clip_entry_t clip_stack[32];
    int               clip_sp = 0;
    memset(&clip_stack[0], 0, sizeof(clip_stack[0]));
    clip_stack[0].screen_rect[0] = 0.0f;
    clip_stack[0].screen_rect[1] = 0.0f;
    clip_stack[0].screen_rect[2] = phys_w;
    clip_stack[0].screen_rect[3] = phys_h;
    memset(g_cur_clip_radii, 0, sizeof(g_cur_clip_radii));

    wasm_mat2d_t mat_stack[32];
    float        op_stack[32];
    int          lay_sp = 0;
    mat_stack[0] = wmat_id(ox_phys, oy_phys);
    op_stack[0]  = 1.0f;

    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        const ig_render_cmd_t   *c = &plan->cmds[i];
        wasm_mat2d_t             mat = mat_stack[lay_sp];
        float                    op  = op_stack[lay_sp];
        const wasm_clip_entry_t *ce  = &clip_stack[clip_sp];
        bool                     use_oriented = ce->has_oriented && wmat_approx_eq(&mat, &ce->clip_mat);
        const float             *screen_clip  = ce->screen_rect;
        const float             *clip         = use_oriented ? ce->local_rect : ce->screen_rect;
        if (use_oriented) {
            for (int rk = 0; rk < 4; rk++) g_cur_clip_radii[rk] = -(ce->local_radii[rk] + 1.0f);
        } else {
            memcpy(g_cur_clip_radii, ce->screen_radii, sizeof(g_cur_clip_radii));
        }

        switch (c->kind) {
            case IG_CMD_CLIP_PUSH:
                if (clip_sp + 1 < 32) {
                    wasm_flatten_clip_push(c, scale, mat, ce, &clip_stack[clip_sp + 1]);
                    clip_sp++;
                }
                break;
            case IG_CMD_CLIP_POP:
                if (clip_sp > 0) clip_sp--;
                break;
            case IG_CMD_LAYER_PUSH:
                if (lay_sp + 1 < 32) {
                    wasm_mat2d_t lm = wmat_from_layer(c->transform, c->rect, scale);
                    mat_stack[lay_sp + 1] = wmat_mul(mat, lm);
                    op_stack[lay_sp + 1]  = op * c->opacity;
                    lay_sp++;
                }
                break;
            case IG_CMD_LAYER_POP:
                if (lay_sp > 0) lay_sp--;
                break;
            case IG_CMD_BACKDROP_BLUR:
                if (g_ig_blur_registered) {
                    wasm_flatten_backdrop_blur(c, phys_w, phys_h, scale, is_dark, clip, screen_clip, mat, op, bd);
                }
                break;
            case IG_CMD_SHADOW: {
                wasm_gpu_quad_t q;
                wasm_init_quad_base(&q, 2.0f, clip, mat, op);
                q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                q.uv[0] = c->shadow_ox * scale; q.uv[1] = c->shadow_oy * scale;
                q.uv[2] = c->shadow_blur * scale; q.uv[3] = c->shadow_spread * scale;
                wasm_set_quad_rgba(q.fill_rgba, c->color);
                wasm_set_quad_radii(q.radii, c->radius, scale);
                wasm_push_quad(&q);
                break;
            }
            case IG_CMD_RECT:
                wasm_flatten_rect_cmd(c, scale, clip, screen_clip, mat, op, bd);
                break;
            case IG_CMD_TEXT:
                wasm_emit_text(plan, c, scale, is_dark, clip, mat, op);
                wasm_blur_dirty_add_xform(bd, mat, screen_clip, c->rect.x * scale, c->rect.y * scale,
                                          c->rect.w * scale, c->rect.h * scale);
                break;
            case IG_CMD_ICON:
            case IG_CMD_VECTOR_PATH:
                if (c->vec_idx_count > 0u && idx_base + c->vec_idx_offset + c->vec_idx_count <= g_vec_idx_count &&
                    g_op_count < WASM_MAX_OPS) {
                    wasm_draw_op_t *vo = &g_ops[g_op_count++];
                    memset(vo, 0, sizeof(*vo));
                    vo->kind  = 1u; /* VECTOR */
                    vo->first = idx_base + c->vec_idx_offset;
                    vo->count = c->vec_idx_count;
                    vo->vp_scale_op[0] = phys_w; vo->vp_scale_op[1] = phys_h;
                    vo->vp_scale_op[2] = scale;  vo->vp_scale_op[3] = op;
                    memcpy(vo->clip_rect, clip, sizeof(vo->clip_rect));
                    vo->xform_mat[0] = mat.a; vo->xform_mat[1] = mat.b;
                    vo->xform_mat[2] = mat.c; vo->xform_mat[3] = mat.d;
                    vo->xform_t[0]   = mat.tx; vo->xform_t[1] = mat.ty;
                    vo->xform_t[2]   = use_oriented ? 1.0f : 0.0f;
                    wasm_blur_dirty_add_xform(bd, mat, screen_clip, c->rect.x * scale, c->rect.y * scale,
                                              c->rect.w * scale, c->rect.h * scale);
                }
                break;
            case IG_CMD_SHADER:
                if (g_ig_shader_hooks_registered) {
                    wasm_flatten_shader_cmd(plan, c, phys_w, phys_h, scale, ox_phys, oy_phys, is_dark,
                                            ce, use_oriented, clip, screen_clip, mat, op, bd);
                }
                break;
            case IG_CMD_IMAGE:
                if (g_ig_image_hooks_registered) {
                    wasm_flatten_image_cmd(c, scale, clip, screen_clip, mat, op, bd);
                }
                break;
            default:
                break;
        }
    }
}

#endif /* IG_WASM_RENDER_H */
