#ifndef IG_VK_TEXT_H
#define IG_VK_TEXT_H

/* ==================== 2D Affine Matrix Stack, Text Emission & Shader Cache ==================== */

typedef struct {
    float a, b, c, d, tx, ty;
} vk_mat2d_t;

static vk_mat2d_t mat2d_identity(void) {
    vk_mat2d_t m = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    return m;
}

static vk_mat2d_t mat2d_mul(vk_mat2d_t p, vk_mat2d_t q) {
    vk_mat2d_t r;
    r.a  = p.a * q.a + p.b * q.c;
    r.b  = p.a * q.b + p.b * q.d;
    r.c  = p.c * q.a + p.d * q.c;
    r.d  = p.c * q.b + p.d * q.d;
    r.tx = p.a * q.tx + p.b * q.ty + p.tx;
    r.ty = p.c * q.tx + p.d * q.ty + p.ty;
    return r;
}

static bool mat2d_approx_eq(vk_mat2d_t p, vk_mat2d_t q) {
    return fabsf(p.a - q.a) < 1e-4f && fabsf(p.b - q.b) < 1e-4f &&
           fabsf(p.c - q.c) < 1e-4f && fabsf(p.d - q.d) < 1e-4f &&
           fabsf(p.tx - q.tx) < 0.05f && fabsf(p.ty - q.ty) < 0.05f;
}

static bool mat2d_inv_pt(vk_mat2d_t m, float sx, float sy, float *ox, float *oy) {
    float det = m.a * m.d - m.b * m.c;
    if (fabsf(det) < 1e-6f) return false;
    float dx = sx - m.tx;
    float dy = sy - m.ty;
    float inv = 1.0f / det;
    *ox = ( m.d * dx - m.b * dy) * inv;
    *oy = (-m.c * dx + m.a * dy) * inv;
    return true;
}

typedef struct {
    float      screen_rect[4];
    float      screen_radii[4];
    bool       has_oriented;
    float      local_rect[4];
    float      local_radii[4];
    vk_mat2d_t clip_mat;
} vk_clip_entry_t;

static vk_mat2d_t mat2d_from_layer(ig_affine2d_t tf, ig_rect_t rect, float scale) {
    float cx = (rect.x + rect.w * tf.ox) * scale;
    float cy = (rect.y + rect.h * tf.oy) * scale;
    float sx = (fabsf(tf.sx) > 1e-5f) ? tf.sx : 1.0f;
    float sy = (fabsf(tf.sy) > 1e-5f) ? tf.sy : 1.0f;
    float co = cosf(tf.rot_rad);
    float si = sinf(tf.rot_rad);
    /* M = T(cx + tx*scale, cy + ty*scale) * R(rot) * S(sx, sy) * T(-cx, -cy) */
    vk_mat2d_t m;
    m.a  =  co * sx;
    m.b  = -si * sy;
    m.c  =  si * sx;
    m.d  =  co * sy;
    m.tx = (cx + tf.tx * scale) - (m.a * cx + m.b * cy);
    m.ty = (cy + tf.ty * scale) - (m.c * cx + m.d * cy);
    return m;
}

static void vk_push_quad(ig_vk_t *v, const ig_gpu_quad_t *q) {
    if (v->quad_count >= IG_VK_MAX_QUADS) return;
    uint32_t fi = v->frame_idx;
    uint32_t qi = v->quad_count++;
    v->quad_map[fi][qi] = *q;
    memcpy(v->quad_map[fi][qi].extra0, v->cur_clip_radii, sizeof(v->cur_clip_radii));
    if (v->op_count > 0u && v->ops[v->op_count - 1u].kind == IG_VK_OP_QUADS &&
        v->ops[v->op_count - 1u].first + v->ops[v->op_count - 1u].count == qi) {
        v->ops[v->op_count - 1u].count++;
    } else if (v->op_count < IG_VK_MAX_OPS) {
        ig_vk_op_t *op = &v->ops[v->op_count++];
        memset(op, 0, sizeof(*op));
        op->kind  = IG_VK_OP_QUADS;
        op->first = qi;
        op->count = 1u;
    }
}

static void vk_push_image_quad(ig_vk_t *v, const ig_gpu_quad_t *q, uint32_t image_id) {
    if (v->quad_count >= IG_VK_MAX_QUADS) return;
    uint32_t fi = v->frame_idx;
    uint32_t qi = v->quad_count++;
    v->quad_map[fi][qi] = *q;
    memcpy(v->quad_map[fi][qi].extra0, v->cur_clip_radii, sizeof(v->cur_clip_radii));
    if (v->op_count > 0u && v->ops[v->op_count - 1u].kind == IG_VK_OP_IMAGE &&
        v->ops[v->op_count - 1u].image_id == image_id &&
        v->ops[v->op_count - 1u].first + v->ops[v->op_count - 1u].count == qi) {
        v->ops[v->op_count - 1u].count++;
    } else if (v->op_count < IG_VK_MAX_OPS) {
        ig_vk_op_t *op = &v->ops[v->op_count++];
        memset(op, 0, sizeof(*op));
        op->kind     = IG_VK_OP_IMAGE;
        op->first    = qi;
        op->count    = 1u;
        op->image_id = image_id;
    }
}

static float vk_clamp_ls_em(float em) {
    if (!isfinite(em) || fabsf(em) < 1e-5f) return 0.0f;
    if (em < -0.25f) return -0.25f;
    if (em >  1.0f)  return  1.0f;
    return em;
}

static inline float vk_clamp01(float x) {
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

static float vk_text_clarity_sharp(uint8_t text_clarity, float scale, uint16_t phys_px) {
    if (text_clarity == (uint8_t)IG_TEXT_CLARITY_SOFT_EDITORIAL) {
        return 0.0f;
    }
    if (text_clarity == (uint8_t)IG_TEXT_CLARITY_CRISP_STEMS) {
        float sz_t = vk_clamp01((28.0f - (float)phys_px) / 8.0f);
        if (sz_t < 0.25f) sz_t = 0.25f;
        float dpi_t = vk_clamp01((1.85f - scale) / 0.60f);
        return sz_t * dpi_t;
    }
    float dpi_t = vk_clamp01((1.60f - scale) / 0.60f);
    float sz_t  = vk_clamp01((24.0f - (float)phys_px) / 8.0f);
    return dpi_t * sz_t * 0.60f;
}

static void vk_emit_shaped_run(ig_vk_t *v, ig_text_atlas_t *atlas,
                               uint16_t slot, float logical_px, float scale,
                               uint8_t flags, float letter_spacing_em,
                               uint8_t text_clarity,
                               float pen_x_phys, float baseline_y_phys,
                               ig_rgba_t col, bool stem_dark, bool underline,
                               const float clip[4], vk_mat2d_t mat, float opacity,
                               const char *str, size_t len, float *out_adv_phys) {
    if (!atlas || !str || len == 0u) {
        if (out_adv_phys) *out_adv_phys = 0.0f;
        return;
    }
    uint16_t phys_px = (uint16_t)lroundf(logical_px * scale);
    if (phys_px < 8u) phys_px = 8u;
    if (phys_px > 128u) phys_px = 128u;
    atlas->measure_dpi_scale = scale;

    const ig_shaped_run_t *run = ig_text_atlas_shape_run_ex(atlas, slot, phys_px, flags, str, len);
    if (!run) {
        if (out_adv_phys) *out_adv_phys = 0.0f;
        return;
    }

    bool grid_fit_stems = false;
    uint8_t phase_mode = 4u;
    if (text_clarity == (uint8_t)IG_TEXT_CLARITY_BALANCED) {
        if (scale <= 1.375f && phys_px <= 20u) {
            /* Integer-snapped 2D stem grid-fitting (never half-pixel-shift a grid-fitted stem!) */
            grid_fit_stems = true;
            phase_mode = 1u;
        }
    } else if (text_clarity == (uint8_t)IG_TEXT_CLARITY_CRISP_STEMS) {
        if (scale <= 1.60f && phys_px <= 24u) {
            grid_fit_stems = true;
            phase_mode = 1u;
        }
    }
    float sharp = vk_text_clarity_sharp(text_clarity, scale, phys_px);

    float ls_em   = vk_clamp_ls_em(letter_spacing_em);
    float ls_phys = (ls_em != 0.0f) ? (ls_em * (float)phys_px) : 0.0f;
    float pen = pen_x_phys;
    for (uint32_t i = 0u; i < run->glyph_count; i++) {
        const ig_shaped_glyph_t *sg = &run->glyphs[i];
        if (i > 0u && ls_phys != 0.0f && sg->cluster != run->glyphs[i - 1u].cluster) {
            pen += ls_phys;
        }
        float fx = pen + (float)sg->x_offset / 64.0f;
        int32_t int_x = 0;
        uint8_t phase = 0u;
        if (phase_mode == 1u) {
            int_x = (int32_t)floorf(fx + 0.5f);
            phase = 0u;
        } else if (phase_mode == 2u) {
            int32_t hqx = (int32_t)floorf(fx * 2.0f + 0.5f);
            int_x = (hqx >= 0) ? (hqx / 2) : -(((-hqx) + 1) / 2);
            phase = (uint8_t)((hqx - int_x * 2) * 2);
        } else {
            int32_t qx = (int32_t)floorf(fx * 4.0f + 0.5f);
            int_x = (qx >= 0) ? (qx / 4) : -(((-qx) + 3) / 4);
            phase = (uint8_t)(qx - int_x * 4);
        }
        const ig_atlas_glyph_t *g = ig_text_atlas_get_ex(atlas, sg->font_id, phys_px,
                                                         sg->codepoint, phase, grid_fit_stems);
        if (g && g->w > 0u && g->h > 0u) {
            float gx = (float)int_x + (float)g->bearing_x;
            float gy = roundf(baseline_y_phys - (float)sg->y_offset / 64.0f) - (float)g->bearing_y;
            ig_gpu_quad_t q;
            memset(&q, 0, sizeof(q));
            q.rect[0] = gx; q.rect[1] = gy; q.rect[2] = (float)g->w; q.rect[3] = (float)g->h;
            q.uv[0] = g->u0; q.uv[1] = g->v0; q.uv[2] = g->u1; q.uv[3] = g->v1;
            q.fill_rgba[0] = col.r; q.fill_rgba[1] = col.g; q.fill_rgba[2] = col.b; q.fill_rgba[3] = col.a;
            memcpy(q.clip_rect, clip, sizeof(q.clip_rect));
            q.params[0] = g->is_color ? 5.0f : 1.0f; /* 5 = color RGBA8 emoji, 1 = monochrome R8 glyph */
            q.params[1] = g->is_color ? 0.0f : sharp;
            q.xform_mat[0] = mat.a; q.xform_mat[1] = mat.b; q.xform_mat[2] = mat.c; q.xform_mat[3] = mat.d;
            q.xform_t[0] = mat.tx; q.xform_t[1] = mat.ty; q.xform_t[2] = opacity;
            q.xform_t[3] = stem_dark ? 1.0f : 0.0f;
            vk_push_quad(v, &q);
        }
        pen += (float)sg->x_advance / 64.0f;
    }

    float adv = fmaxf(0.0f, pen - pen_x_phys);
    if (underline && adv > 1.0f) {
        ig_gpu_quad_t uq;
        memset(&uq, 0, sizeof(uq));
        float ul_h = fmaxf(1.0f, roundf(1.25f * scale));
        uq.rect[0] = pen_x_phys;
        uq.rect[1] = baseline_y_phys + roundf(2.0f * scale);
        uq.rect[2] = adv;
        uq.rect[3] = ul_h;
        uq.fill_rgba[0] = col.r; uq.fill_rgba[1] = col.g; uq.fill_rgba[2] = col.b; uq.fill_rgba[3] = col.a;
        memcpy(uq.clip_rect, clip, sizeof(uq.clip_rect));
        uq.params[0] = 0.0f; /* rect */
        uq.params[2] = 1.0f; /* solid */
        uq.xform_mat[0] = mat.a; uq.xform_mat[1] = mat.b; uq.xform_mat[2] = mat.c; uq.xform_mat[3] = mat.d;
        uq.xform_t[0] = mat.tx; uq.xform_t[1] = mat.ty; uq.xform_t[2] = opacity;
        vk_push_quad(v, &uq);
    }
    if (out_adv_phys) *out_adv_phys = adv;
}

typedef struct {
    ig_rgba_t bg;
    float      radius_px;
    float      baseline_off;
    float      ascent_phys;
    float      descent_phys;
    float      pad_l_phys;
    float      pad_r_phys;
} vk_span_pill_t;

static void vk_emit_span_pill_bg(ig_vk_t *v, float text_x, float adv_phys, float base_x_phys,
                                 float pen_y, float line_h_phys, float scale,
                                 const vk_span_pill_t *pill,
                                 const float clip[4], vk_mat2d_t mat, float opacity) {
    if (!pill || pill->bg.a <= 0.001f || adv_phys <= 0.5f) return;
    float pad_y = 1.5f * scale;
    float line_top = pen_y - pill->baseline_off;
    float line_bot = line_top + line_h_phys;
    float py0 = pen_y - pill->ascent_phys - pad_y;
    float py1 = pen_y + pill->descent_phys + pad_y;
    if (py0 < line_top + 0.5f * scale) py0 = line_top + 0.5f * scale;
    if (py1 > line_bot - 0.5f * scale) py1 = line_bot - 0.5f * scale;
    if (py1 <= py0 + 0.5f) return;

    float px0 = text_x - pill->pad_l_phys;
    if (px0 < base_x_phys) px0 = base_x_phys;
    float px1 = text_x + adv_phys + pill->pad_r_phys;
    float pw  = px1 - px0;
    float ph  = py1 - py0;
    float rad = (pill->radius_px > 0.0f ? pill->radius_px : 4.0f) * scale;
    float max_r = 0.5f * (pw < ph ? pw : ph);
    if (rad > max_r) rad = max_r;

    ig_gpu_quad_t pq;
    memset(&pq, 0, sizeof(pq));
    pq.rect[0] = px0; pq.rect[1] = py0; pq.rect[2] = pw; pq.rect[3] = ph;
    pq.radii[0] = pq.radii[1] = pq.radii[2] = pq.radii[3] = rad;
    pq.fill_rgba[0] = pill->bg.r; pq.fill_rgba[1] = pill->bg.g;
    pq.fill_rgba[2] = pill->bg.b; pq.fill_rgba[3] = pill->bg.a;
    memcpy(pq.clip_rect, clip, sizeof(pq.clip_rect));
    pq.params[0] = 0.0f; /* rect */
    pq.params[2] = 1.0f; /* solid */
    pq.xform_mat[0] = mat.a; pq.xform_mat[1] = mat.b; pq.xform_mat[2] = mat.c; pq.xform_mat[3] = mat.d;
    pq.xform_t[0] = mat.tx; pq.xform_t[1] = mat.ty; pq.xform_t[2] = opacity;
    vk_push_quad(v, &pq);
}

static const ig_text_span_t *vk_span_at(const ig_text_span_t *spans, uint32_t span_count,
                                         uint32_t pos, uint32_t limit, uint32_t *out_end) {
    uint32_t next_start = limit;
    for (uint32_t si = 0u; si < span_count; si++) {
        uint32_t s0 = spans[si].start;
        uint32_t s1 = s0 + spans[si].len;
        if (s1 <= s0) continue;
        if (pos >= s0 && pos < s1) {
            *out_end = (s1 < limit) ? s1 : limit;
            return &spans[si];
        }
        if (s0 > pos && s0 < next_start) next_start = s0;
    }
    *out_end = next_start;
    return NULL;
}

static float vk_measure_spanned_range(ig_text_atlas_t *atlas, const ig_render_cmd_t *cmd,
                                      const ig_text_span_t *spans, uint32_t span_count,
                                      uint16_t base_slot, float fpx, float scale,
                                      uint8_t flags, float ls_em,
                                      const char *txt, uint32_t r0, uint32_t r1) {
    float total = 0.0f;
    uint32_t p = r0;
    bool prev_non_empty = false;
    uint16_t base_phys_px = (uint16_t)lroundf(fpx * scale);
    if (base_phys_px < 8u) base_phys_px = 8u;
    if (base_phys_px > 128u) base_phys_px = 128u;
    float base_ls_phys = (ls_em != 0.0f) ? (ls_em * (float)base_phys_px) : 0.0f;
    while (p < r1) {
        uint32_t run_end = r1;
        const ig_text_span_t *sp = vk_span_at(spans, span_count, p, r1, &run_end);
        uint16_t slot = base_slot;
        if (sp) {
            uint8_t wt = sp->bold ? 3u : cmd->font_weight;
            slot = ig_text_atlas_slot(sp->monospace || cmd->monospace, wt);
        }
        float rfpx = ig_span_font_px(sp, fpx, cmd->monospace);
        ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
        if (prev_non_empty && base_ls_phys != 0.0f) total += base_ls_phys;
        total += (ins.left_outer + ins.left_inner) * scale
               + ig_text_atlas_measure_run_ex(atlas, slot, rfpx, scale, flags, ls_em,
                                              txt + p, run_end - p) * scale
               + (ins.right_inner + ins.right_outer) * scale;
        prev_non_empty = true;
        p = run_end;
    }
    return fmaxf(0.0f, total);
}

static void vk_emit_text_cmd(ig_vk_t *v, const ig_render_plan_t *plan, const ig_render_cmd_t *cmd,
                             float scale, bool is_dark, const float clip[4], vk_mat2d_t mat, float opacity) {
    ig_text_atlas_t *atlas = v->text_atlas;
    if (!atlas || !plan->text_arena || cmd->text_len == 0u) return;
    const char *txt = plan->text_arena + cmd->text_offset;
    uint32_t len = cmd->text_len;
    float fpx = cmd->font_px > 1.0f ? cmd->font_px : 14.0f;
    float line_h_phys = roundf(ceilf(fpx * 1.38f) * scale);
    uint16_t base_slot = ig_text_atlas_slot(cmd->monospace, cmd->font_weight);
    uint8_t  tflags    = cmd->tabular_nums ? (uint8_t)IG_TEXT_MEAS_TABULAR_NUMS : 0u;
    float    ls_em     = vk_clamp_ls_em(cmd->letter_spacing_em);
    uint16_t phys_px = (uint16_t)lroundf(fpx * scale);
    if (phys_px < 8u) phys_px = 8u;
    if (phys_px > 128u) phys_px = 128u;
    float ls_phys = (ls_em != 0.0f) ? (ls_em * (float)phys_px) : 0.0f;
    float ls_log  = (ls_phys != 0.0f && scale > 0.0f) ? (ls_phys / scale) : 0.0f;
    ig_text_atlas_set_size(atlas, base_slot, phys_px);
    FT_Face face = atlas->faces[base_slot];
    /* Proper CSS half-leading vertical alignment: split extra line-height leading 50/50 top & bottom */
    float ascent_phys  = (face && face->size && face->size->metrics.ascender > 0)
                       ? ((float)face->size->metrics.ascender / 64.0f)
                       : roundf(fpx * 0.78f * scale);
    float descent_phys = (face && face->size && face->size->metrics.descender < 0)
                       ? ((float)(-face->size->metrics.descender) / 64.0f)
                       : roundf(fpx * 0.22f * scale);
    float half_lead    = fmaxf(0.0f, (line_h_phys - (ascent_phys + descent_phys)) * 0.5f);
    float baseline_off = roundf(half_lead) + ascent_phys;
    bool is_axis_aligned = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                            fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
    float base_x_phys = cmd->rect.x * scale;
    float base_y_phys = is_axis_aligned ? roundf(cmd->rect.y * scale) : (cmd->rect.y * scale);
    bool stem_dark = is_dark && (cmd->color.r * 0.2126f + cmd->color.g * 0.7152f + cmd->color.b * 0.0722f > 0.35f);

    /* Unified line-by-line multi-span rich text path (1:1 parity with ig_layout.c & ig_event.c) */
    if (cmd->span_count > 0u && plan->spans) {
        const ig_text_span_t *spans = plan->spans + cmd->span_offset;
        float max_w_phys = cmd->rect.w > 1.0f ? (cmd->rect.w * scale) : 1e6f;
        float pen_y = base_y_phys + baseline_off;
        uint32_t pos = 0u;
        while (pos < len) {
            if (txt[pos] == '\n') { pen_y += line_h_phys; pos++; continue; }
            uint32_t ls = pos;
            uint32_t le = pos;
            float line_w_phys = 0.0f;
            if (!cmd->wrap) {
                while (pos < len && txt[pos] != '\n') pos++;
                le = pos;
                if (le > ls && txt[le - 1u] == '\r') le--;
                line_w_phys = vk_measure_spanned_range(atlas, cmd, spans, cmd->span_count,
                                                       base_slot, fpx, scale, tflags, ls_em, txt, ls, le);
            } else {
                while (pos < len && txt[pos] == ' ') pos++;
                ls = pos;
                le = pos;
                float pending_sp_w = 0.0f;
                bool has_pending_sp = false;
                while (pos < len && txt[pos] != '\n') {
                    if (txt[pos] == ' ') {
                        uint32_t sp0 = pos;
                        while (pos < len && txt[pos] == ' ') pos++;
                        if (line_w_phys > 0.0f) {
                            pending_sp_w += vk_measure_spanned_range(
                                atlas, cmd, spans, cmd->span_count, base_slot, fpx, scale,
                                tflags, ls_em, txt, sp0, pos);
                            has_pending_sp = true;
                        }
                        continue;
                    }
                    uint32_t ws = pos;
                    while (pos < len && txt[pos] != ' ' && txt[pos] != '\n') pos++;
                    float ww = vk_measure_spanned_range(atlas, cmd, spans, cmd->span_count,
                                                        base_slot, fpx, scale, tflags, ls_em, txt, ws, pos);
                    float ls_join = (line_w_phys > 0.0f && has_pending_sp && ls_phys != 0.0f) ? (2.0f * ls_phys) : 0.0f;
                    float need = fmaxf(0.0f, line_w_phys + pending_sp_w + ls_join + ww);
                    if (line_w_phys > 0.0f && max_w_phys > fpx * scale * 1.5f &&
                        need > max_w_phys + 0.5f * scale) {
                        pos = ws;
                        break;
                    }
                    line_w_phys = need;
                    le = pos;
                    pending_sp_w = 0.0f;
                    has_pending_sp = false;
                }
            }
            if (le > ls) {
                float dx_phys = 0.0f;
                if (cmd->text_align == (uint8_t)IG_TEXT_CENTER) {
                    dx_phys = fmaxf(0.0f, (cmd->rect.w * scale - line_w_phys) * 0.5f);
                } else if (cmd->text_align == (uint8_t)IG_TEXT_RIGHT) {
                    dx_phys = fmaxf(0.0f, cmd->rect.w * scale - line_w_phys);
                }
                float pen_x = base_x_phys + dx_phys;
                uint32_t p = ls;
                bool prev_run = false;
                while (p < le) {
                    uint32_t run_end = le;
                    const ig_text_span_t *sp = vk_span_at(spans, cmd->span_count, p, le, &run_end);
                    uint16_t rslot = base_slot;
                    ig_rgba_t rcol = cmd->color;
                    bool rdark = stem_dark;
                    bool rul = false;
                    if (sp) {
                        uint8_t wt = sp->bold ? 3u : cmd->font_weight;
                        rslot = ig_text_atlas_slot(sp->monospace || cmd->monospace, wt);
                        if (sp->fg_color.a > 1e-4f) rcol = sp->fg_color;
                        rdark = is_dark && (rcol.r * 0.2126f + rcol.g * 0.7152f + rcol.b * 0.0722f > 0.35f);
                        rul = sp->underline;
                    }
                    if (prev_run && ls_phys != 0.0f) pen_x += ls_phys;
                    float rfpx = ig_span_font_px(sp, fpx, cmd->monospace);
                    ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
                    float text_x = pen_x + (ins.left_outer + ins.left_inner) * scale;
                    if (sp && ig_span_has_pill(sp) && sp->bg_color.a > 0.001f) {
                        float pad_l = (ins.left_inner  > 0.0f) ? (ins.left_inner  * scale) : (2.0f * scale);
                        float pad_r = (ins.right_inner > 0.0f) ? (ins.right_inner * scale) : (2.0f * scale);
                        vk_span_pill_t pill = {
                            .bg           = sp->bg_color,
                            .radius_px    = sp->bg_radius_px,
                            .baseline_off = baseline_off,
                            .ascent_phys  = ascent_phys,
                            .descent_phys = descent_phys,
                            .pad_l_phys   = pad_l,
                            .pad_r_phys   = pad_r,
                        };
                        float adv_est = ig_text_atlas_measure_run_ex(atlas, rslot, rfpx, scale,
                                                                     tflags, ls_em,
                                                                     txt + p, run_end - p) * scale;
                        vk_emit_span_pill_bg(v, text_x, adv_est, base_x_phys, pen_y,
                                             line_h_phys, scale, &pill, clip, mat, opacity);
                    }
                    float adv = 0.0f;
                    vk_emit_shaped_run(v, atlas, rslot, rfpx, scale, tflags, ls_em, plan->text_clarity,
                                       text_x, pen_y, rcol, rdark, rul, clip, mat, opacity,
                                       txt + p, run_end - p, &adv);
                    pen_x = text_x + adv + (ins.right_inner + ins.right_outer) * scale;
                    prev_run = true;
                    p = run_end;
                }
            }
            pen_y += line_h_phys;
            if (pos < len && txt[pos] == '\n') pos++;
        }
        return;
    }

    /* Plain / word-wrapped multi-line text */
    uint16_t slot = base_slot;
    float max_w_log = cmd->rect.w > 1.0f ? cmd->rect.w : 1e6f;
    float space_w_log = ig_text_atlas_measure_run_ex(atlas, slot, fpx, scale, tflags, 0.0f, " ", 1u);

    float line_y = base_y_phys + baseline_off;
    size_t i = 0u;
    while (i < len) {
        if (txt[i] == '\n') {
            line_y += line_h_phys;
            i++;
            continue;
        }
        if (!cmd->wrap) {
            size_t ls = i;
            while (i < len && txt[i] != '\n') i++;
            float dx = 0.0f;
            if (cmd->text_align != 0u && i > ls) {
                float lw = ig_text_atlas_measure_run_ex(atlas, slot, fpx, scale, tflags, ls_em, txt + ls, i - ls);
                if (cmd->text_align == (uint8_t)IG_TEXT_CENTER) dx = fmaxf(0.0f, (cmd->rect.w - lw) * 0.5f);
                else if (cmd->text_align == (uint8_t)IG_TEXT_RIGHT) dx = fmaxf(0.0f, cmd->rect.w - lw);
            }
            vk_emit_shaped_run(v, atlas, slot, fpx, scale, tflags, ls_em, plan->text_clarity,
                               base_x_phys + dx * scale, line_y,
                               cmd->color, stem_dark, false, clip, mat, opacity,
                               txt + ls, i - ls, NULL);
            if (i < len && txt[i] == '\n') { line_y += line_h_phys; i++; }
            continue;
        }

        /* Word-wrap into one line slice [ls .. le) matching ig_text_atlas_measure_v1_ex 1:1 */
        while (i < len && txt[i] == ' ') i++;
        size_t ls = i;
        size_t le = i;
        float cur_w = 0.0f;
        uint32_t pending_spaces = 0u;
        while (i < len && txt[i] != '\n') {
            if (txt[i] == ' ') {
                if (cur_w > 0.0f) pending_spaces++;
                i++;
                continue;
            }
            size_t ws = i;
            while (i < len && txt[i] != ' ' && txt[i] != '\n') i++;
            size_t wlen = i - ws;
            float ww = wlen > 0u ? ig_text_atlas_measure_run_ex(atlas, slot, fpx, scale, tflags, ls_em, txt + ws, wlen) : 0.0f;
            float sp_track = (cur_w > 0.0f && pending_spaces > 0u) ? ((float)(pending_spaces + 1u) * ls_log) : 0.0f;
            float need = fmaxf(0.0f, cur_w + (float)pending_spaces * space_w_log + sp_track + ww);
            if (cur_w > 0.0f && max_w_log > fpx * 1.5f && need > max_w_log + 0.25f) {
                i = ws; /* push word to next line */
                break;
            }
            cur_w = need;
            le = i;
            pending_spaces = 0u;
        }
        if (le > ls) {
            float dx = 0.0f;
            if (cmd->text_align == (uint8_t)IG_TEXT_CENTER) dx = fmaxf(0.0f, (cmd->rect.w - cur_w) * 0.5f);
            else if (cmd->text_align == (uint8_t)IG_TEXT_RIGHT) dx = fmaxf(0.0f, cmd->rect.w - cur_w);
            vk_emit_shaped_run(v, atlas, slot, fpx, scale, tflags, ls_em, plan->text_clarity,
                               base_x_phys + dx * scale, line_y,
                               cmd->color, stem_dark, false, clip, mat, opacity,
                               txt + ls, le - ls, NULL);
        }
        line_y += line_h_phys;
        if (i < len && txt[i] == '\n') i++;
    }
}

static void vk_evict_dead_shaders(ig_vk_t *v, const ig_ctx_t *ctx) {
    if (!v || !ctx || v->shader_cache_count == 0u) return;
    bool waited = false;
    uint32_t w = 0u;
    for (uint32_t i = 0u; i < v->shader_cache_count; i++) {
        ig_shader_t sid = { v->shaders[i].shader_id };
        if (!ig_shader_is_alive(ctx, sid)) {
            if (v->shaders[i].pipeline != VK_NULL_HANDLE || v->shaders[i].pipeline_1x != VK_NULL_HANDLE) {
                if (!waited) { vkDeviceWaitIdle(v->device); waited = true; }
                if (v->shaders[i].pipeline != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[i].pipeline, NULL);
                }
                if (v->shaders[i].pipeline_1x != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[i].pipeline_1x, NULL);
                }
            }
            continue;
        }
        if (w != i) v->shaders[w] = v->shaders[i];
        w++;
    }
    for (uint32_t i = w; i < v->shader_cache_count; i++) {
        memset(&v->shaders[i], 0, sizeof(v->shaders[i]));
    }
    v->shader_cache_count = w;
}

static VkPipeline vk_get_or_create_shader_pipe(ig_vk_t *v, const ig_ctx_t *ctx,
                                               uint32_t shader_id, bool for_drs_1x) {
    if (!v || !ctx || shader_id == 0u || !v->shader_vs) return VK_NULL_HANDLE;
    ig_shader_t sh = { shader_id };
    const ig_shader_desc_t *desc = ig_shader_get_desc(ctx, sh);
    if (!desc || !desc->spirv_words || desc->spirv_word_count == 0u) return VK_NULL_HANDLE;
    uint32_t ver = ig_shader_get_version(ctx, sh);

    int slot = -1;
    bool ver_match = false;
    for (uint32_t i = 0u; i < v->shader_cache_count; i++) {
        if (v->shaders[i].shader_id == shader_id) {
            slot = (int)i;
            ver_match = (v->shaders[i].version == ver);
            if (ver_match) {
                VkPipeline cached = for_drs_1x ? v->shaders[i].pipeline_1x : v->shaders[i].pipeline;
                if (cached != VK_NULL_HANDLE) return cached;
            }
            break;
        }
    }
    if (slot < 0) {
        vk_evict_dead_shaders(v, ctx);
        if (v->shader_cache_count >= IG_VK_MAX_SHADERS) return VK_NULL_HANDLE;
    }

    VkShaderModule fs = vk_shader_mod(v->device, desc->spirv_words,
                                      (size_t)desc->spirv_word_count * sizeof(uint32_t));
    if (!fs) {
        if (slot >= 0 && !ver_match) {
            if (v->shaders[slot].pipeline != VK_NULL_HANDLE || v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                vkDeviceWaitIdle(v->device);
                if (v->shaders[slot].pipeline != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[slot].pipeline, NULL);
                }
                if (v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[slot].pipeline_1x, NULL);
                }
            }
            uint32_t last = --v->shader_cache_count;
            if ((uint32_t)slot < last) v->shaders[slot] = v->shaders[last];
            memset(&v->shaders[last], 0, sizeof(v->shaders[last]));
        }
        return VK_NULL_HANDLE;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = v->shader_vs, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = fs, .pName = "main" },
    };
    VkPipelineVertexInputStateCreateInfo vi = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
    };
    VkPipelineInputAssemblyStateCreateInfo ia = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    VkPipelineViewportStateCreateInfo vp_st = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1u, .scissorCount = 1u,
    };
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo ms_st = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = for_drs_1x ? VK_SAMPLE_COUNT_1_BIT : v->scene_samples,
    };
    VkDynamicState dyn_states[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyn = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2u, .pDynamicStates = dyn_states,
    };
    VkPipelineColorBlendAttachmentState premul = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendStateCreateInfo cb = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1u, .pAttachments = &premul,
    };
    VkGraphicsPipelineCreateInfo gpi = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2u, .pStages = stages,
        .pVertexInputState = &vi, .pInputAssemblyState = &ia,
        .pViewportState = &vp_st, .pRasterizationState = &rs,
        .pMultisampleState = &ms_st, .pColorBlendState = &cb,
        .pDynamicState = &dyn, .layout = v->shader_pl,
        .renderPass = for_drs_1x ? v->rp_drs_clear : v->rp_scene_clear,
    };
    VkPipeline pipe = VK_NULL_HANDLE;
    VkResult res = vkCreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &gpi, NULL, &pipe);
    vkDestroyShaderModule(v->device, fs, NULL);
    if (res != VK_SUCCESS || pipe == VK_NULL_HANDLE) {
        if (slot >= 0 && !ver_match) {
            if (v->shaders[slot].pipeline != VK_NULL_HANDLE || v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                vkDeviceWaitIdle(v->device);
                if (v->shaders[slot].pipeline != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[slot].pipeline, NULL);
                }
                if (v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                    vkDestroyPipeline(v->device, v->shaders[slot].pipeline_1x, NULL);
                }
            }
            uint32_t last = --v->shader_cache_count;
            if ((uint32_t)slot < last) v->shaders[slot] = v->shaders[last];
            memset(&v->shaders[last], 0, sizeof(v->shaders[last]));
        }
        return VK_NULL_HANDLE;
    }

    if (slot < 0) {
        slot = (int)v->shader_cache_count++;
        memset(&v->shaders[slot], 0, sizeof(v->shaders[slot]));
    } else if (!ver_match) {
        if (v->shaders[slot].pipeline != VK_NULL_HANDLE || v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(v->device);
            if (v->shaders[slot].pipeline != VK_NULL_HANDLE) {
                vkDestroyPipeline(v->device, v->shaders[slot].pipeline, NULL);
                v->shaders[slot].pipeline = VK_NULL_HANDLE;
            }
            if (v->shaders[slot].pipeline_1x != VK_NULL_HANDLE) {
                vkDestroyPipeline(v->device, v->shaders[slot].pipeline_1x, NULL);
                v->shaders[slot].pipeline_1x = VK_NULL_HANDLE;
            }
        }
    }
    v->shaders[slot].shader_id = shader_id;
    v->shaders[slot].version   = ver;
    if (for_drs_1x) v->shaders[slot].pipeline_1x = pipe;
    else            v->shaders[slot].pipeline    = pipe;
    return pipe;
}

#endif /* IG_VK_TEXT_H */
