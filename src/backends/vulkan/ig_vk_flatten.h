#ifndef IG_VK_FLATTEN_H
#define IG_VK_FLATTEN_H

/* ==================== Render Plan Flattener ==================== */

typedef struct {
    float    x0, y0, x1, y1;
    uint32_t shadow_node_raw; /* non-zero iff this dirty rect came solely from IG_CMD_SHADOW of that node */
} vk_dirty_rect_t;

typedef struct {
    bool            have_blur;
    bool            have_drs_shader;
    int32_t         last_blur_q;
    int32_t         last_blur_op_idx;
    vk_dirty_rect_t dirty_rects[64];
    uint32_t        dirty_count;
} vk_flatten_blur_state_t;

static void vk_xform_aabb(vk_mat2d_t m, float x, float y, float w, float h,
                          const float clip[4], float *ox0, float *oy0, float *ox1, float *oy1) {
    float cx[4] = { x, x + w, x, x + w };
    float cy[4] = { y, y, y + h, y + h };
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (int k = 0; k < 4; k++) {
        float sx = m.a * cx[k] + m.b * cy[k] + m.tx;
        float sy = m.c * cx[k] + m.d * cy[k] + m.ty;
        if (sx < x0) x0 = sx;
        if (sy < y0) y0 = sy;
        if (sx > x1) x1 = sx;
        if (sy > y1) y1 = sy;
    }
    if (clip) {
        if (x0 < clip[0]) x0 = clip[0];
        if (y0 < clip[1]) y0 = clip[1];
        if (x1 > clip[2]) x1 = clip[2];
        if (y1 > clip[3]) y1 = clip[3];
    }
    *ox0 = x0; *oy0 = y0; *ox1 = x1; *oy1 = y1;
}

static void vk_record_dirty(vk_dirty_rect_t *rects, uint32_t *count, bool have_blur,
                            float x0, float y0, float x1, float y1, uint32_t shadow_node_raw) {
    if (!have_blur || x1 <= x0 || y1 <= y0) return;
    if (*count > 0u) {
        vk_dirty_rect_t *last = &rects[*count - 1u];
        if (last->shadow_node_raw == shadow_node_raw &&
            x0 < last->x1 && x1 > last->x0 &&
            y0 < last->y1 && y1 > last->y0) {
            if (x0 < last->x0) last->x0 = x0;
            if (y0 < last->y0) last->y0 = y0;
            if (x1 > last->x1) last->x1 = x1;
            if (y1 > last->y1) last->y1 = y1;
            return;
        }
    }
    if (*count < 64u) {
        rects[*count].x0 = x0;
        rects[*count].y0 = y0;
        rects[*count].x1 = x1;
        rects[*count].y1 = y1;
        rects[*count].shadow_node_raw = shadow_node_raw;
        (*count)++;
    } else {
        /* Conservative union into slot 0 when dirty list saturates */
        vk_dirty_rect_t *r0 = &rects[0];
        if (x0 < r0->x0) r0->x0 = x0;
        if (y0 < r0->y0) r0->y0 = y0;
        if (x1 > r0->x1) r0->x1 = x1;
        if (y1 > r0->y1) r0->y1 = y1;
        r0->shadow_node_raw = 0u;
    }
}

static void vk_flatten_clip_push(const ig_render_cmd_t *c, float scale, vk_mat2d_t mat,
                                 const vk_clip_entry_t *ce, vk_clip_entry_t *ne) {
    float nx0, ny0, nx1, ny1;
    float nr[4];
    if (c->border_w > 0.01f && c->rect.w > 0.0f && c->rect.h > 0.0f) {
        float bw = c->border_w;
        float bw_phys = fmaxf(1.0f, roundf(bw * scale));
        nx0 = roundf((c->rect.x - bw) * scale) + bw_phys;
        ny0 = roundf((c->rect.y - bw) * scale) + bw_phys;
        nx1 = roundf((c->rect.x + c->rect.w + bw) * scale) - bw_phys;
        ny1 = roundf((c->rect.y + c->rect.h + bw) * scale) - bw_phys;
        if (nx1 < nx0) nx1 = nx0;
        if (ny1 < ny0) ny1 = ny0;
        nr[0] = (c->radius.tl > 0.001f) ? fmaxf(0.0f, (c->radius.tl + bw) * scale - bw_phys) : 0.0f;
        nr[1] = (c->radius.tr > 0.001f) ? fmaxf(0.0f, (c->radius.tr + bw) * scale - bw_phys) : 0.0f;
        nr[2] = (c->radius.br > 0.001f) ? fmaxf(0.0f, (c->radius.br + bw) * scale - bw_phys) : 0.0f;
        nr[3] = (c->radius.bl > 0.001f) ? fmaxf(0.0f, (c->radius.bl + bw) * scale - bw_phys) : 0.0f;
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
    const float *screen_clip = ce->screen_rect;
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

        float ix0 = fmaxf(screen_clip[0], tx0);
        float iy0 = fmaxf(screen_clip[1], ty0);
        float ix1 = fminf(screen_clip[2], tx1);
        float iy1 = fminf(screen_clip[3], ty1);
        ne->screen_rect[0] = ix0;
        ne->screen_rect[1] = iy0;
        ne->screen_rect[2] = ix1;
        ne->screen_rect[3] = iy1;
        const float *pr = ce->screen_radii;
        float r_tl = (ix0 > tx0 + 0.5f || iy0 > ty0 + 0.5f) ? 0.0f : nr[0];
        float r_tr = (ix1 < tx1 - 0.5f || iy0 > ty0 + 0.5f) ? 0.0f : nr[1];
        float r_br = (ix1 < tx1 - 0.5f || iy1 < ty1 - 0.5f) ? 0.0f : nr[2];
        float r_bl = (ix0 > tx0 + 0.5f || iy1 < ty1 - 0.5f) ? 0.0f : nr[3];
        if (ix0 <= screen_clip[0] + 1.0f && iy0 <= screen_clip[1] + 1.0f) r_tl = fmaxf(r_tl, pr[0]);
        if (ix1 >= screen_clip[2] - 1.0f && iy0 <= screen_clip[1] + 1.0f) r_tr = fmaxf(r_tr, pr[1]);
        if (ix1 >= screen_clip[2] - 1.0f && iy1 >= screen_clip[3] - 1.0f) r_br = fmaxf(r_br, pr[2]);
        if (ix0 <= screen_clip[0] + 1.0f && iy1 >= screen_clip[3] - 1.0f) r_bl = fmaxf(r_bl, pr[3]);
        ne->screen_radii[0] = r_tl;
        ne->screen_radii[1] = r_tr;
        ne->screen_radii[2] = r_br;
        ne->screen_radii[3] = r_bl;
        ne->has_oriented = false;
    } else {
        float ax0, ay0, ax1, ay1;
        vk_xform_aabb(mat, nx0, ny0, nx1 - nx0, ny1 - ny0, screen_clip, &ax0, &ay0, &ax1, &ay1);
        ne->screen_rect[0] = ax0;
        ne->screen_rect[1] = ay0;
        ne->screen_rect[2] = ax1;
        ne->screen_rect[3] = ay1;
        ne->has_oriented   = true;
        ne->clip_mat       = mat;
        if (ce->has_oriented && mat2d_approx_eq(mat, ce->clip_mat)) {
            float lx0 = fmaxf(ce->local_rect[0], nx0);
            float ly0 = fmaxf(ce->local_rect[1], ny0);
            float lx1 = fminf(ce->local_rect[2], nx1);
            float ly1 = fminf(ce->local_rect[3], ny1);
            ne->local_rect[0] = lx0; ne->local_rect[1] = ly0;
            ne->local_rect[2] = lx1; ne->local_rect[3] = ly1;
            const float *pr = ce->local_radii;
            float r_tl = (lx0 > nx0 + 0.5f || ly0 > ny0 + 0.5f) ? 0.0f : nr[0];
            float r_tr = (lx1 < nx1 - 0.5f || ly0 > ny0 + 0.5f) ? 0.0f : nr[1];
            float r_br = (lx1 < nx1 - 0.5f || ly1 < ny1 - 0.5f) ? 0.0f : nr[2];
            float r_bl = (lx0 > nx0 + 0.5f || ly1 < ny1 - 0.5f) ? 0.0f : nr[3];
            if (lx0 <= ce->local_rect[0] + 1.0f && ly0 <= ce->local_rect[1] + 1.0f) r_tl = fmaxf(r_tl, pr[0]);
            if (lx1 >= ce->local_rect[2] - 1.0f && ly0 <= ce->local_rect[1] + 1.0f) r_tr = fmaxf(r_tr, pr[1]);
            if (lx1 >= ce->local_rect[2] - 1.0f && ly1 >= ce->local_rect[3] - 1.0f) r_br = fmaxf(r_br, pr[2]);
            if (lx0 <= ce->local_rect[0] + 1.0f && ly1 >= ce->local_rect[3] - 1.0f) r_bl = fmaxf(r_bl, pr[3]);
            ne->local_radii[0] = r_tl; ne->local_radii[1] = r_tr;
            ne->local_radii[2] = r_br; ne->local_radii[3] = r_bl;
        } else {
            ne->local_rect[0] = nx0; ne->local_rect[1] = ny0;
            ne->local_rect[2] = nx1; ne->local_rect[3] = ny1;
            memcpy(ne->local_radii, nr, sizeof(ne->local_radii));
        }
    }
}

static void vk_flatten_backdrop_blur(ig_vk_t *v, const ig_render_cmd_t *c,
                                     uint32_t phys_w, uint32_t phys_h, float scale, bool is_dark,
                                     const float clip[4], const float screen_clip[4],
                                     vk_mat2d_t mat, float op, vk_flatten_blur_state_t *bs) {
    float blur_phys = c->blur_px * scale;
    int32_t bq = (int32_t)lroundf(blur_phys * 2.0f);
    float bx0, by0, bx1, by1;
    vk_xform_aabb(mat, c->rect.x * scale, c->rect.y * scale,
                  c->rect.w * scale, c->rect.h * scale, screen_clip, &bx0, &by0, &bx1, &by1);
    bool can_reuse = false;
    if (bs->have_blur && bq == bs->last_blur_q) {
        /* Exact screen-rect overlap check: disjoint sibling cards/bars separated by
         * 6-24px gutters share the same Kawase backdrop blur without cross-bleed,
         * while overlapping modals/popovers/menus always trigger a fresh blur. */
        can_reuse = true;
        for (uint32_t di = 0u; di < bs->dirty_count; di++) {
            if (bs->dirty_rects[di].shadow_node_raw != 0u &&
                bs->dirty_rects[di].shadow_node_raw == c->node.raw) {
                continue;
            }
            if (bx0 < bs->dirty_rects[di].x1 && bx1 > bs->dirty_rects[di].x0 &&
                by0 < bs->dirty_rects[di].y1 && by1 > bs->dirty_rects[di].y0) {
                can_reuse = false;
                break;
            }
        }
    }
    if (bx1 > bx0 && by1 > by0) {
        float pad = ceilf(fminf(blur_phys, 32.0f) * 2.5f) + 24.0f;
        float px0 = fmaxf(0.0f, bx0 - pad);
        float py0 = fmaxf(0.0f, by0 - pad);
        float px1 = fminf((float)phys_w, bx1 + pad);
        float py1 = fminf((float)phys_h, by1 + pad);
        if (!can_reuse && v->op_count < IG_VK_MAX_OPS) {
            uint32_t op_idx = v->op_count++;
            ig_vk_op_t *bo = &v->ops[op_idx];
            memset(bo, 0, sizeof(*bo));
            bo->kind         = IG_VK_OP_BLUR;
            bo->blur_px      = blur_phys;
            bo->blur_rect[0] = px0;
            bo->blur_rect[1] = py0;
            bo->blur_rect[2] = px1;
            bo->blur_rect[3] = py1;
            bs->have_blur        = true;
            bs->last_blur_q      = bq;
            bs->last_blur_op_idx = (int32_t)op_idx;
            bs->dirty_count      = 0u;
        } else if (can_reuse && bs->last_blur_op_idx >= 0 && (uint32_t)bs->last_blur_op_idx < v->op_count) {
            ig_vk_op_t *bo = &v->ops[bs->last_blur_op_idx];
            if (bo->kind == IG_VK_OP_BLUR) {
                if (px0 < bo->blur_rect[0]) bo->blur_rect[0] = px0;
                if (py0 < bo->blur_rect[1]) bo->blur_rect[1] = py0;
                if (px1 > bo->blur_rect[2]) bo->blur_rect[2] = px1;
                if (py1 > bo->blur_rect[3]) bo->blur_rect[3] = py1;
            }
        }
    }
    ig_gpu_quad_t q;
    memset(&q, 0, sizeof(q));
    q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
    q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
    q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
    q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
    q.fill_rgba[0] = c->color.r; q.fill_rgba[1] = c->color.g;
    q.fill_rgba[2] = c->color.b; q.fill_rgba[3] = c->color.a;
    q.border_rgba[0] = c->border_color.r; q.border_rgba[1] = c->border_color.g;
    q.border_rgba[2] = c->border_color.b; q.border_rgba[3] = c->border_color.a;
    memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
    q.params[0] = 3.0f; /* kind = backdrop blur / carved thick-crystal glass */
    q.params[1] = c->glass_crystal ? ((c->glass_bevel_px > 0.5f ? c->glass_bevel_px : 7.0f) * scale) : 0.0f;
    q.params[2] = c->glass_crystal ? 1.0f : 0.0f;
    q.params[3] = is_dark ? 1.0f : 0.0f;
    q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b; q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
    q.xform_t[0] = mat.tx; q.xform_t[1] = mat.ty; q.xform_t[2] = op;
    vk_push_quad(v, &q);
    vk_record_dirty(bs->dirty_rects, &bs->dirty_count, bs->have_blur, bx0, by0, bx1, by1, 0u);
}

static void vk_flatten_rect_cmd(ig_vk_t *v, const ig_render_cmd_t *c, float scale,
                                const float clip[4], const float screen_clip[4],
                                vk_mat2d_t mat, float op, vk_flatten_blur_state_t *bs) {
    ig_gpu_quad_t q;
    memset(&q, 0, sizeof(q));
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
    q.fill_rgba[0] = c->color.r; q.fill_rgba[1] = c->color.g;
    q.fill_rgba[2] = c->color.b; q.fill_rgba[3] = c->color.a;
    q.border_rgba[0] = c->border_color.r; q.border_rgba[1] = c->border_color.g;
    q.border_rgba[2] = c->border_color.b; q.border_rgba[3] = c->border_color.a;
    q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
    q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
    memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
    q.params[0] = 0.0f; /* kind = rounded rect */
    q.params[1] = (is_axis && c->border_w > 0.01f)
                ? fmaxf(1.0f, roundf(c->border_w * scale))
                : (c->border_w * scale);
    q.params[2] = (float)c->bg_kind;
    q.params[3] = (c->bg_kind == IG_BG_SHIMMER)
                ? c->grad_angle_deg
                : (c->grad_angle_deg * (3.14159265358979323846f / 180.0f));
    q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b; q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
    q.xform_t[0] = mat.tx; q.xform_t[1] = mat.ty; q.xform_t[2] = op;
    q.xform_t[3] = (float)(c->grad_stop_count >= 2u ? c->grad_stop_count : 2u);
    q.extra1[0]  = c->inner_rim;
    q.extra1[1]  = c->tactile_sheen;
    q.extra1[2]  = fmaxf(1.0f, scale);
    q.extra1[3]  = c->light_perim;
    if (c->bg_kind == IG_BG_LINEAR_GRAD || c->bg_kind == IG_BG_RADIAL_GRAD) {
        const ig_grad_stop_t *gs = c->grad_stops;
        q.grad_s0[0] = gs[0].color.r; q.grad_s0[1] = gs[0].color.g; q.grad_s0[2] = gs[0].color.b; q.grad_s0[3] = gs[0].color.a;
        q.grad_s1[0] = gs[1].color.r; q.grad_s1[1] = gs[1].color.g; q.grad_s1[2] = gs[1].color.b; q.grad_s1[3] = gs[1].color.a;
        q.grad_s2[0] = gs[2].color.r; q.grad_s2[1] = gs[2].color.g; q.grad_s2[2] = gs[2].color.b; q.grad_s2[3] = gs[2].color.a;
        q.grad_s3[0] = gs[3].color.r; q.grad_s3[1] = gs[3].color.g; q.grad_s3[2] = gs[3].color.b; q.grad_s3[3] = gs[3].color.a;
        q.grad_pos[0] = gs[0].pos; q.grad_pos[1] = gs[1].pos; q.grad_pos[2] = gs[2].pos; q.grad_pos[3] = gs[3].pos;
    }
    vk_push_quad(v, &q);
    if (bs->have_blur) {
        float rx0, ry0, rx1, ry1;
        vk_xform_aabb(mat, q.rect[0], q.rect[1], q.rect[2], q.rect[3], screen_clip, &rx0, &ry0, &rx1, &ry1);
        vk_record_dirty(bs->dirty_rects, &bs->dirty_count, bs->have_blur, rx0, ry0, rx1, ry1, 0u);
    }
}

static void vk_flatten_shader_cmd(ig_vk_t *v, const ig_render_plan_t *plan, const ig_render_cmd_t *c,
                                  uint32_t phys_w, uint32_t phys_h, float scale, bool is_dark,
                                  const vk_clip_entry_t *ce, bool use_oriented,
                                  const float clip[4], const float screen_clip[4],
                                  vk_mat2d_t mat, float op, vk_flatten_blur_state_t *bs) {
    if (c->shader_id == 0u || v->shader_draw_count >= IG_VK_MAX_SHADER_DRAWS ||
        v->op_count >= IG_VK_MAX_OPS) {
        return;
    }
    float drs_req = plan->shader_render_scale;
    bool use_drs  = (drs_req >= 0.25f && drs_req < 0.99f && phys_w >= 64u && phys_h >= 64u);
    if (use_drs && bs->have_drs_shader) {
        /* Only split the 4x MSAA scene pass for a second+ DRS shader when its
         * physical footprint is large enough (>= 35% viewport) to beat split bandwidth. */
        float vp_area = (float)phys_w * (float)phys_h;
        float sh_area = (c->rect.w * scale) * (c->rect.h * scale);
        if (sh_area < vp_area * 0.35f) use_drs = false;
    }
    uint32_t drs_w = 0u, drs_h = 0u;
    float sx = 1.0f, sy = 1.0f, sr = 1.0f;
    if (use_drs) {
        drs_w = (uint32_t)lroundf((float)phys_w * drs_req);
        drs_h = (uint32_t)lroundf((float)phys_h * drs_req);
        if (drs_w < 64u) drs_w = 64u;
        if (drs_h < 64u) drs_h = 64u;
        if (drs_w >= phys_w && drs_h >= phys_h) {
            use_drs = false;
            drs_w = drs_h = 0u;
        } else {
            if (drs_w > phys_w) drs_w = phys_w;
            if (drs_h > phys_h) drs_h = phys_h;
            sx = (float)drs_w / (float)phys_w;
            sy = (float)drs_h / (float)phys_h;
            sr = 0.5f * (sx + sy);
            bs->have_drs_shader = true;
        }
    }

    uint32_t fi   = v->frame_idx;
    uint32_t slot = v->shader_draw_count++;
    float *ubo = (float *)(v->shader_ubo_map[fi] + (size_t)slot * (size_t)v->shader_ubo_stride);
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
        float lx = plan->pointer_x * scale, ly = plan->pointer_y * scale;
        (void)mat2d_inv_pt(mat, lx, ly, &lx, &ly);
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

    ig_vk_op_t *so = &v->ops[v->op_count++];
    memset(so, 0, sizeof(*so));
    so->kind       = IG_VK_OP_SHADER;
    so->first      = slot;
    so->count      = c->shader_id;
    so->image_id   = c->asset_id;
    so->image_b_id = c->image_b_id;
    so->drs_w      = drs_w;
    so->drs_h      = drs_h;
    so->shader_pc.viewport_extra[0] = use_drs ? (float)drs_w : (float)phys_w;
    so->shader_pc.viewport_extra[1] = use_drs ? (float)drs_h : (float)phys_h;
    so->shader_pc.viewport_extra[2] = scale * sr;
    so->shader_pc.viewport_extra[3] = is_dark ? 1.0f : 0.0f;
    so->shader_pc.xform_mat[0] = mat.a;
    so->shader_pc.xform_mat[1] = mat.b * (sx / sy);
    so->shader_pc.xform_mat[2] = mat.c * (sy / sx);
    so->shader_pc.xform_mat[3] = mat.d;
    so->shader_pc.xform_t[0]   = mat.tx * sx;
    so->shader_pc.xform_t[1]   = mat.ty * sy;
    so->shader_pc.xform_t[2]   = op * c->opacity;
    so->shader_pc.xform_t[3]   = use_oriented ? 1.0f : 0.0f;
    if (bs->have_blur) {
        float shx0, shy0, shx1, shy1;
        vk_xform_aabb(mat, c->rect.x * scale, c->rect.y * scale,
                      c->rect.w * scale, c->rect.h * scale, screen_clip, &shx0, &shy0, &shx1, &shy1);
        vk_record_dirty(bs->dirty_rects, &bs->dirty_count, bs->have_blur, shx0, shy0, shx1, shy1, 0u);
    }
}

static void vk_flatten_image_cmd(ig_vk_t *v, const ig_render_cmd_t *c, float scale,
                                 const float clip[4], const float screen_clip[4],
                                 vk_mat2d_t mat, float op, vk_flatten_blur_state_t *bs) {
    ig_vk_image_t *im = vk_find_image(v, c->asset_id);
    if (!im || im->view == VK_NULL_HANDLE || c->rect.w <= 0.01f || c->rect.h <= 0.01f) return;
    ig_gpu_quad_t q;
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
    uint32_t img_flg = (im->tex_is_linear ? 1u : 0u)
                     | ((im->flags & IG_IMAGE_PREMUL) ? 2u : 0u)
                     | ((im->mip_levels > 1u) ? 4u : 0u)
                     | (c->img_dimmed ? 8u : 0u);
    q.params[0] = 4.0f; /* kind = image */
    q.params[1] = c->blur_px * scale;
    q.params[2] = c->img_saturation;
    q.params[3] = (float)img_flg;
    q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b;
    q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
    q.xform_t[0]   = mat.tx; q.xform_t[1] = mat.ty;
    q.xform_t[2]   = op * c->opacity;
    q.xform_t[3]   = (im->mip_levels > 1u) ? (float)(im->mip_levels - 1u) : 0.0f;
    q.extra1[0]    = (float)im->width;
    q.extra1[1]    = (float)im->height;
    vk_push_image_quad(v, &q, c->asset_id);
    if (bs->have_blur) {
        float ix0, iy0, ix1, iy1;
        vk_xform_aabb(mat, q.rect[0], q.rect[1], q.rect[2], q.rect[3], screen_clip, &ix0, &iy0, &ix1, &iy1);
        vk_record_dirty(bs->dirty_rects, &bs->dirty_count, bs->have_blur, ix0, iy0, ix1, iy1, 0u);
    }
}

static void vk_flatten_render_plan(ig_vk_t *v, const ig_render_plan_t *plan,
                                   uint32_t phys_w, uint32_t phys_h, float scale,
                                   bool is_dark, uint8_t eff_subpixel) {
    v->quad_count        = 0u;
    v->vec_vtx_count     = 0u;
    v->vec_idx_count     = 0u;
    v->shader_draw_count = 0u;
    v->op_count          = 0u;
    if (!plan) return;

    /* Copy pre-tessellated vector vertices & indices once into current frame slot */
    bool vec_vtx_clamped = false;
    if (plan->vec_mesh.vtx_count > 0u && plan->vec_mesh.idx_count > 0u) {
        uint32_t fi = v->frame_idx;
        uint32_t vc = plan->vec_mesh.vtx_count;
        uint32_t ic = plan->vec_mesh.idx_count;
        if (vc > IG_VK_MAX_VEC_VERTS) { vc = IG_VK_MAX_VEC_VERTS; vec_vtx_clamped = true; }
        if (ic > IG_VK_MAX_VEC_INDICES) ic = IG_VK_MAX_VEC_INDICES;
        memcpy(v->vec_vtx_map[fi], plan->vec_mesh.verts, (size_t)vc * sizeof(ig_vec_vtx_t));
        memcpy(v->vec_idx_map[fi], plan->vec_mesh.indices, (size_t)ic * sizeof(uint32_t));
        v->vec_vtx_count = vc;
        v->vec_idx_count = ic;
    }

    vk_clip_entry_t clip_stack[32];
    int             clip_sp = 0;
    memset(&clip_stack[0], 0, sizeof(clip_stack[0]));
    clip_stack[0].screen_rect[0] = 0.0f;
    clip_stack[0].screen_rect[1] = 0.0f;
    clip_stack[0].screen_rect[2] = (float)phys_w;
    clip_stack[0].screen_rect[3] = (float)phys_h;
    memset(v->cur_clip_radii, 0, sizeof(v->cur_clip_radii));

    vk_mat2d_t mat_stack[32];
    float      op_stack[32];
    int        lay_sp = 0;
    mat_stack[0] = mat2d_identity();
    op_stack[0]  = 1.0f;

    /* Sibling backdrop-blur coalescing: reuse already-blurred half_img whenever no overlapping
     * foreground geometry has been drawn since the last Kawase blur pass of matching radius! */
    vk_flatten_blur_state_t bs;
    memset(&bs, 0, sizeof(bs));
    bs.last_blur_q      = -1;
    bs.last_blur_op_idx = -1;

    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        const ig_render_cmd_t *c = &plan->cmds[i];
        vk_mat2d_t             mat = mat_stack[lay_sp];
        float                  op  = op_stack[lay_sp];
        const vk_clip_entry_t *ce  = &clip_stack[clip_sp];
        bool                   use_oriented = ce->has_oriented && mat2d_approx_eq(mat, ce->clip_mat);
        const float           *screen_clip  = ce->screen_rect;
        const float           *clip         = use_oriented ? ce->local_rect : ce->screen_rect;
        if (use_oriented) {
            for (int rk = 0; rk < 4; rk++) v->cur_clip_radii[rk] = -(ce->local_radii[rk] + 1.0f);
        } else {
            memcpy(v->cur_clip_radii, ce->screen_radii, sizeof(v->cur_clip_radii));
        }

        switch (c->kind) {
            case IG_CMD_CLIP_PUSH:
                if (clip_sp + 1 < 32) {
                    vk_flatten_clip_push(c, scale, mat, ce, &clip_stack[clip_sp + 1]);
                    clip_sp++;
                }
                break;

            case IG_CMD_CLIP_POP:
                if (clip_sp > 0) clip_sp--;
                break;

            case IG_CMD_LAYER_PUSH:
                if (lay_sp + 1 < 32) {
                    vk_mat2d_t lm = mat2d_from_layer(c->transform, c->rect, scale);
                    mat_stack[lay_sp + 1] = mat2d_mul(mat, lm);
                    op_stack[lay_sp + 1]  = op * c->opacity;
                    lay_sp++;
                }
                break;

            case IG_CMD_LAYER_POP:
                if (lay_sp > 0) lay_sp--;
                break;

            case IG_CMD_BACKDROP_BLUR:
                vk_flatten_backdrop_blur(v, c, phys_w, phys_h, scale, is_dark, clip, screen_clip, mat, op, &bs);
                break;

            case IG_CMD_SHADOW: {
                ig_gpu_quad_t q;
                memset(&q, 0, sizeof(q));
                q.rect[0] = c->rect.x * scale; q.rect[1] = c->rect.y * scale;
                q.rect[2] = c->rect.w * scale; q.rect[3] = c->rect.h * scale;
                q.uv[0] = c->shadow_ox * scale; q.uv[1] = c->shadow_oy * scale;
                q.uv[2] = c->shadow_blur * scale; q.uv[3] = c->shadow_spread * scale;
                q.fill_rgba[0] = c->color.r; q.fill_rgba[1] = c->color.g;
                q.fill_rgba[2] = c->color.b; q.fill_rgba[3] = c->color.a;
                q.radii[0] = c->radius.tl * scale; q.radii[1] = c->radius.tr * scale;
                q.radii[2] = c->radius.br * scale; q.radii[3] = c->radius.bl * scale;
                memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
                q.params[0] = 2.0f; /* kind = analytical erf shadow */
                q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b; q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
                q.xform_t[0] = mat.tx; q.xform_t[1] = mat.ty; q.xform_t[2] = op;
                vk_push_quad(v, &q);
                /* Do not let soft outer shadow aprons invalidate disjoint sibling cards' backdrop blur */
                break;
            }

            case IG_CMD_RECT:
                vk_flatten_rect_cmd(v, c, scale, clip, screen_clip, mat, op, &bs);
                break;

            case IG_CMD_TEXT:
                vk_emit_text_cmd(v, plan, c, scale, is_dark, eff_subpixel, clip, mat, op);
                if (bs.have_blur) {
                    float tx0, ty0, tx1, ty1;
                    vk_xform_aabb(mat, c->rect.x * scale, c->rect.y * scale,
                                  c->rect.w * scale, c->rect.h * scale, screen_clip, &tx0, &ty0, &tx1, &ty1);
                    vk_record_dirty(bs.dirty_rects, &bs.dirty_count, bs.have_blur, tx0, ty0, tx1, ty1, 0u);
                }
                break;

            case IG_CMD_ICON:
            case IG_CMD_VECTOR_PATH:
                if (c->vec_idx_count > 0u && c->vec_idx_offset + c->vec_idx_count <= v->vec_idx_count &&
                    c->vec_vtx_offset < v->vec_vtx_count &&
                    v->op_count < IG_VK_MAX_OPS) {
                    bool idx_ok = true;
                    if (vec_vtx_clamped) {
                        for (uint32_t vi = 0u; vi < c->vec_idx_count; vi++) {
                            if (plan->vec_mesh.indices[c->vec_idx_offset + vi] >= v->vec_vtx_count) {
                                idx_ok = false;
                                break;
                            }
                        }
                    }
                    if (!idx_ok) break;
                    ig_vk_op_t *vo = &v->ops[v->op_count++];
                    memset(vo, 0, sizeof(*vo));
                    vo->kind  = IG_VK_OP_VECTOR;
                    vo->first = c->vec_idx_offset;
                    vo->count = c->vec_idx_count;
                    vo->vec_pc.viewport_scale_op[0] = (float)phys_w;
                    vo->vec_pc.viewport_scale_op[1] = (float)phys_h;
                    vo->vec_pc.viewport_scale_op[2] = scale;
                    vo->vec_pc.viewport_scale_op[3] = op;
                    memcpy(vo->vec_pc.clip_rect, clip, sizeof(vo->vec_pc.clip_rect));
                    vo->vec_pc.xform_mat[0] = mat.a; vo->vec_pc.xform_mat[1] = mat.b;
                    vo->vec_pc.xform_mat[2] = mat.c; vo->vec_pc.xform_mat[3] = mat.d;
                    vo->vec_pc.xform_t[0]   = mat.tx; vo->vec_pc.xform_t[1] = mat.ty;
                    vo->vec_pc.xform_t[2]   = use_oriented ? 1.0f : 0.0f;
                    if (bs.have_blur) {
                        float vx0, vy0, vx1, vy1;
                        vk_xform_aabb(mat, c->rect.x * scale, c->rect.y * scale,
                                      c->rect.w * scale, c->rect.h * scale, screen_clip, &vx0, &vy0, &vx1, &vy1);
                        vk_record_dirty(bs.dirty_rects, &bs.dirty_count, bs.have_blur, vx0, vy0, vx1, vy1, 0u);
                    }
                }
                break;

            case IG_CMD_SHADER:
                if (g_ig_shader_hooks_registered) {
                    vk_flatten_shader_cmd(v, plan, c, phys_w, phys_h, scale, is_dark,
                                          ce, use_oriented, clip, screen_clip, mat, op, &bs);
                }
                break;

            case IG_CMD_IMAGE:
                if (g_ig_image_hooks_registered) {
                    vk_flatten_image_cmd(v, c, scale, clip, screen_clip, mat, op, &bs);
                }
                break;

            default:
                break;
        }
    }
}

#endif /* IG_VK_FLATTEN_H */
