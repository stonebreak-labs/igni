#include "ig_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Opt-In Curved / Arched Text Primitive ====================
 * Pure ISO C11 implementation (0 OS/GPU/font headers, 0 B hot_slab bloat,
 * 0 B dead-code-stripped when unused).
 */

#define IG_ARC_PI             3.14159265358979323846f
#define IG_ARC_FLAT_EPS_PX    0.25f
#define IG_ARC_ROT_EPS_RAD    1e-4f
#define IG_ARC_STACK_CLUSTERS 64u

typedef struct {
    uint32_t byte_off;
    uint32_t byte_len;
    float    adv_px;
    float    box_w;
    float    cx;
    float    cy;
    float    rot_rad;
} ig_arc_cluster_t;

typedef struct {
    ig_alloc_t     alloc;
    ig_ctx_t      *ctx;
    ig_scope_t     own_sc;
    ig_node_t      root;
    ig_node_t      stage;
    ig_node_t      audit_probe;

    ig_node_t     *clusters;
    uint32_t       cluster_count;
    uint32_t       cluster_cap;

    ig_sig_t       text_sig;
    ig_sig_t       rise_rem_sig;
    ig_sig_t       fg_sig;

    ig_type_role_t role;
    ig_color_tok_t fg_tok;
    ig_rgba_t      fg_color;
    bool           use_fg_color;
    bool           monospace;
    float          letter_spacing_em;
    float          static_rise_rem;
    ig_len_t       explicit_w;

    char          *static_text;
    char          *a11y_override;
    char          *last_text;
    float          last_rise_rem;
    float          last_fpx;
    float          last_rem_px;
    bool           has_built;
} ig_arc_text_rt_t;

/* ==================== UTF-8 Codepoint & Cluster Segmentation ==================== */

static uint32_t arc_utf8_decode(const char *s, size_t len, size_t pos, size_t *out_next) {
    uint8_t b0 = (uint8_t)s[pos];
    if (b0 < 0x80u) { *out_next = pos + 1u; return (uint32_t)b0; }
    if ((b0 & 0xE0u) == 0xC0u && pos + 2u <= len && ((uint8_t)s[pos + 1u] & 0xC0u) == 0x80u) {
        *out_next = pos + 2u;
        return ((uint32_t)(b0 & 0x1Fu) << 6) | (uint32_t)((uint8_t)s[pos + 1u] & 0x3Fu);
    }
    if ((b0 & 0xF0u) == 0xE0u && pos + 3u <= len &&
        ((uint8_t)s[pos + 1u] & 0xC0u) == 0x80u && ((uint8_t)s[pos + 2u] & 0xC0u) == 0x80u) {
        *out_next = pos + 3u;
        return ((uint32_t)(b0 & 0x0Fu) << 12) | ((uint32_t)((uint8_t)s[pos + 1u] & 0x3Fu) << 6) |
               (uint32_t)((uint8_t)s[pos + 2u] & 0x3Fu);
    }
    if ((b0 & 0xF8u) == 0xF0u && pos + 4u <= len &&
        ((uint8_t)s[pos + 1u] & 0xC0u) == 0x80u && ((uint8_t)s[pos + 2u] & 0xC0u) == 0x80u &&
        ((uint8_t)s[pos + 3u] & 0xC0u) == 0x80u) {
        *out_next = pos + 4u;
        return ((uint32_t)(b0 & 0x07u) << 18) | ((uint32_t)((uint8_t)s[pos + 1u] & 0x3Fu) << 12) |
               ((uint32_t)((uint8_t)s[pos + 2u] & 0x3Fu) << 6) | (uint32_t)((uint8_t)s[pos + 3u] & 0x3Fu);
    }
    *out_next = pos + 1u;
    return 0xFFFDu;
}

static bool arc_is_cluster_ext(uint32_t cp) {
    return (cp >= 0x0300u && cp <= 0x036Fu) || (cp >= 0x1AB0u && cp <= 0x1AFFu) ||
           (cp >= 0x1DC0u && cp <= 0x1DFFu) || (cp >= 0x20D0u && cp <= 0x20FFu) ||
           (cp >= 0xFE20u && cp <= 0xFE2Fu) || (cp >= 0xFE00u && cp <= 0xFE0Fu) ||
           (cp >= 0xE0100u && cp <= 0xE01EFu) || (cp >= 0x1F3FBu && cp <= 0x1F3FFu) ||
           (cp >= 0x0591u && cp <= 0x05BDu) || (cp >= 0x064Bu && cp <= 0x065Fu) || cp == 0x0670u ||
           (cp >= 0x0900u && cp <= 0x0903u) || (cp >= 0x093Au && cp <= 0x094Fu) ||
           (cp >= 0x0951u && cp <= 0x0957u) || cp == 0x0E31u ||
           (cp >= 0x0E34u && cp <= 0x0E3Au) || (cp >= 0x0E47u && cp <= 0x0E4Eu);
}

static uint32_t arc_segment_clusters(const char *s, size_t len,
                                     ig_arc_cluster_t *out, uint32_t cap) {
    uint32_t count = 0u;
    size_t pos = 0u;
    while (pos < len) {
        if (s[pos] == '\r') {
            pos++;
            continue;
        }
        size_t start = pos;
        size_t next = pos;
        (void)arc_utf8_decode(s, len, pos, &next);
        pos = next;
        while (pos < len) {
            size_t peek = pos;
            uint32_t cp = arc_utf8_decode(s, len, pos, &peek);
            if (cp == 0x200Du) {
                pos = peek;
                if (pos < len) {
                    size_t joined = pos;
                    (void)arc_utf8_decode(s, len, pos, &joined);
                    pos = joined;
                }
                continue;
            }
            if (arc_is_cluster_ext(cp)) {
                pos = peek;
                continue;
            }
            break;
        }
        if (out && count < cap) {
            memset(&out[count], 0, sizeof(out[count]));
            out[count].byte_off = (uint32_t)start;
            out[count].byte_len = (uint32_t)(pos - start);
        }
        count++;
    }
    return count;
}

/* ==================== Cluster Measurement & Circular-Arc Solver ==================== */

static float arc_weight_scale(uint8_t wt, bool mono) {
    if (mono || wt == 0u) return 1.0f;
    if (wt == 1u) return 1.03f;
    if (wt == 2u) return 1.06f;
    return 1.09f;
}

static float arc_measure_line_h(const ig_ctx_t *ctx, float fpx, bool mono, uint8_t wt) {
    float lh = ceilf(fpx * 1.38f);
    if (ctx && ctx->measure_text_w) {
        float mh = ctx->measure_text_w("Hg", 2u, fpx, mono, wt, false, 1e6f, ctx->measure_text_ud).y;
        if (isfinite(mh) && mh > lh) lh = ceilf(mh);
    } else if (ctx && ctx->measure_text) {
        float mh = ctx->measure_text("Hg", 2u, fpx, mono, false, 1e6f, ctx->measure_text_ud).y;
        if (isfinite(mh) && mh > lh) lh = ceilf(mh);
    }
    return lh > 1.0f ? lh : 1.0f;
}

static void arc_measure_cluster(const ig_ctx_t *ctx, const char *s, size_t blen,
                                float fpx, bool mono, uint8_t wt,
                                float *out_adv, float *out_box_w) {
    const char *ms = s;
    size_t mlen = blen;
    if (blen == 1u && s[0] == '\n') {
        ms = " ";
        mlen = 1u;
    }
    bool has_be = (ctx != NULL) &&
                  (ctx->measure_text_w != NULL || ctx->measure_text != NULL || ctx->measure_advance != NULL);
    float adv = 0.0f;
    float bw  = 0.0f;
    if (has_be) {
        adv = ig_layout_measure_run_exact(ctx, ms, mlen, fpx, mono, wt);
        bw  = ig_measure_str_px_w(ctx, ms, mlen, fpx, mono, wt);
        if (!isfinite(adv) || adv < 0.0f) adv = 0.0f;
        if (!isfinite(bw) || bw < adv) bw = adv;
    } else {
        adv = fpx * (mono ? 0.60f : 0.56f) * arc_weight_scale(wt, mono);
        bw  = ceilf(adv);
    }
    if (adv < 1.0f && mlen > 0u) adv = fmaxf(1.0f, fpx * 0.25f);
    float box_w = ceilf(fmaxf(bw, adv)) + 1.0f;
    *out_adv   = adv;
    *out_box_w = box_w;
}

static void arc_solve_geometry(const ig_ctx_t *ctx, const char *text,
                               ig_arc_cluster_t *cl, uint32_t count,
                               float fpx, float rem_px, bool mono, uint8_t wt,
                               float rise_rem, float letter_spacing_em,
                               float *out_gh, float *out_min_x, float *out_min_y,
                               float *out_w, float *out_h) {
    float gh = arc_measure_line_h(ctx, fpx, mono, wt);
    *out_gh = gh;
    if (count == 0u) {
        *out_min_x = 0.0f;
        *out_min_y = 0.0f;
        *out_w     = 0.0f;
        *out_h     = gh;
        return;
    }

    float track_px = isfinite(letter_spacing_em) ? (letter_spacing_em * fpx) : 0.0f;
    float total_len = 0.0f;
    for (uint32_t i = 0u; i < count; i++) {
        arc_measure_cluster(ctx, text + cl[i].byte_off, (size_t)cl[i].byte_len,
                            fpx, mono, wt, &cl[i].adv_px, &cl[i].box_w);
        float step_i = fmaxf(0.5f, cl[i].adv_px + track_px);
        total_len += step_i;
    }
    if (!isfinite(total_len) || total_len < 0.5f) total_len = 0.5f;

    float safe_rise_rem = isfinite(rise_rem) ? rise_rem : 0.0f;
    float rise_px = safe_rise_rem * rem_px;
    bool curved = (count > 1u) && (fabsf(rise_px) >= IG_ARC_FLAT_EPS_PX);

    float R = 0.0f;
    float sign = (rise_px >= 0.0f) ? 1.0f : -1.0f;
    if (curved) {
        float h_eff = fabsf(rise_px);
        if (h_eff > total_len * 0.5f) h_eff = total_len * 0.5f;
        if (h_eff < 1e-4f) {
            curved = false;
        } else {
            R = (total_len * total_len) / (8.0f * h_eff) + 0.5f * h_eff;
            if (!isfinite(R) || R < 1e-3f) {
                curved = false;
            } else {
                float theta = total_len / R;
                if (theta > IG_ARC_PI) {
                    theta = IG_ARC_PI;
                    R = total_len / theta;
                }
            }
        }
    }

    float min_x = 1e30f, min_y = 1e30f;
    float max_x = -1e30f, max_y = -1e30f;
    float cum_s = 0.0f;
    float hh = 0.5f * gh;

    const float max_phi = 0.5f * IG_ARC_PI;
    for (uint32_t i = 0u; i < count; i++) {
        float step_i = fmaxf(0.5f, cl[i].adv_px + track_px);
        float s_mid  = cum_s + 0.5f * step_i;
        cum_s += step_i;

        if (curved) {
            float phi = (s_mid - 0.5f * total_len) / R;
            if (phi < -max_phi) phi = -max_phi;
            else if (phi > max_phi) phi = max_phi;
            float sh = sinf(0.5f * phi);
            cl[i].cx      = R * sinf(phi);
            cl[i].cy      = sign * (2.0f * R * sh * sh);
            cl[i].rot_rad = sign * phi;
        } else {
            cl[i].cx      = s_mid - 0.5f * total_len;
            cl[i].cy      = 0.0f;
            cl[i].rot_rad = 0.0f;
        }

        float hw = 0.5f * cl[i].box_w;
        float ca = fabsf(cosf(cl[i].rot_rad));
        float sa = fabsf(sinf(cl[i].rot_rad));
        float rx = hw * ca + hh * sa;
        float ry = hw * sa + hh * ca;

        if (cl[i].cx - rx < min_x) min_x = cl[i].cx - rx;
        if (cl[i].cx + rx > max_x) max_x = cl[i].cx + rx;
        if (cl[i].cy - ry < min_y) min_y = cl[i].cy - ry;
        if (cl[i].cy + ry > max_y) max_y = cl[i].cy + ry;
    }

    *out_min_x = min_x;
    *out_min_y = min_y;
    *out_w     = ceilf(fmaxf(0.0f, max_x - min_x));
    *out_h     = ceilf(fmaxf(gh, max_y - min_y));
}

/* ==================== Retained Cluster Node Pool & Sync ==================== */

static void arc_apply_node_fg(ig_ctx_t *ctx, ig_node_t node, const ig_arc_text_rt_t *rt) {
    if (rt->use_fg_color) ig_node_set_fg_color(ctx, node, rt->fg_color);
    else                  ig_node_set_fg_tok(ctx, node, rt->fg_tok);
}

static ig_node_t arc_create_cluster_node(ig_ctx_t *ctx, const ig_arc_text_rt_t *rt) {
    ig_scope_push(ctx, rt->own_sc);
    ig_node_t ch = ig_node_create(ctx, IG_NODE_TEXT);
    ig_scope_pop(ctx);
    if (ig_node_is_null(ch)) return IG_NODE_NULL;

    ig_node_append(ctx, rt->stage, ch);
    ig_node_set_text_style(ctx, ch, rt->role,
                           rt->use_fg_color ? IG_TOK_NONE : rt->fg_tok,
                           rt->use_fg_color ? rt->fg_color : ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                           false);
    uint32_t cidx = 0u;
    if (ig_node_resolve(ctx, ch, &cidx)) {
        ig_node_content_t *cn = ig_node_content_ensure(ctx, cidx);
        if (cn && rt->monospace) cn->monospace = true;
    }
    ig_node_set_text_align(ctx, ch, IG_TEXT_CENTER);
    ig_node_set_text_selectable(ctx, ch, false);
    ig_node_set_text_fixed_box(ctx, ch, true);
    ig_node_set_pointer_events(ctx, ch, IG_PE_NONE);
    ig_a11y_set_role(ctx, ch, IG_A11Y_ROLE_NONE);
    ig_a11y_set_states(ctx, ch, IG_A11Y_STATE_HIDDEN, true);
    return ch;
}

static bool arc_sync_cluster_pool(ig_ctx_t *ctx, ig_arc_text_rt_t *rt, uint32_t need) {
    if (need > rt->cluster_cap) {
        uint32_t ncap = ig_next_cap_u32(rt->cluster_cap, need, 16u, 65536u);
        if (ncap == 0u) return false;
        ig_node_t *na = (ig_node_t *)ig_mem_realloc(&rt->alloc, rt->clusters,
                                                    (size_t)ncap * sizeof(ig_node_t));
        if (!na) return false;
        rt->clusters    = na;
        rt->cluster_cap = ncap;
    }
    while (rt->cluster_count < need) {
        ig_node_t ch = arc_create_cluster_node(ctx, rt);
        if (ig_node_is_null(ch)) return false;
        rt->clusters[rt->cluster_count++] = ch;
    }
    while (rt->cluster_count > need) {
        rt->cluster_count--;
        ig_node_destroy(ctx, rt->clusters[rt->cluster_count]);
    }
    return true;
}

static void arc_place_clusters(ig_ctx_t *ctx, ig_arc_text_rt_t *rt, const char *text,
                               const ig_arc_cluster_t *cl, uint32_t count,
                               float gh, float min_x, float min_y) {
    for (uint32_t i = 0u; i < count; i++) {
        ig_node_t ch = rt->clusters[i];
        const char *cs = text + cl[i].byte_off;
        size_t clen = (size_t)cl[i].byte_len;
        if (clen == 1u && cs[0] == '\n') {
            cs = " ";
            clen = 1u;
        }
        ig_node_set_text_n(ctx, ch, cs, clen);

        ig_layout_in_t li = ig_layout_in_default();
        li.pos        = IG_POS_ABSOLUTE;
        li.inset.left = ig_px(cl[i].cx - min_x - 0.5f * cl[i].box_w);
        li.inset.top  = ig_px(cl[i].cy - min_y - 0.5f * gh);
        li.width      = ig_px(cl[i].box_w);
        li.height     = ig_px(gh);
        ig_node_set_layout(ctx, ch, &li);

        if (fabsf(cl[i].rot_rad) > IG_ARC_ROT_EPS_RAD) {
            ig_affine2d_t tf = { 0.0f, 0.0f, 1.0f, 1.0f, cl[i].rot_rad, 0.5f, 0.5f };
            ig_node_set_transform(ctx, ch, tf);
        } else {
            uint32_t cidx = 0u;
            if (ig_node_resolve(ctx, ch, &cidx)) {
                ig_style_ext_t *sx = ig_node_style_ext_mut_if(ctx, cidx);
                if (sx && sx->has_transform) {
                    sx->has_transform = false;
                    sx->transform     = ig_affine_identity();
                    ig_node_mark_dirty(ctx, ch, IG_DIRTY_PAINT);
                }
            }
        }
        arc_apply_node_fg(ctx, ch, rt);
    }
}

static void arc_geom_effect(ig_ctx_t *ctx, void *ud) {
    ig_arc_text_rt_t *rt = (ig_arc_text_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->root) || !ig_node_is_alive(ctx, rt->stage)) return;

    if (!ig_sig_is_null(ctx->theme_ver_sig)) {
        (void)ig_sig_get_i32(ctx, ctx->theme_ver_sig);
    }
    const char *raw_text = !ig_sig_is_null(rt->text_sig)
                         ? ig_sig_get_str(ctx, rt->text_sig)
                         : rt->static_text;
    if (!raw_text) raw_text = "";

    float rise_rem = !ig_sig_is_null(rt->rise_rem_sig)
                   ? ig_sig_get_f32(ctx, rt->rise_rem_sig)
                   : rt->static_rise_rem;
    if (!isfinite(rise_rem)) rise_rem = 0.0f;

    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float fpx    = ig_tok_font_px(&ctx->tokens, rt->role);

    /* Skip full geometry rebuild on pure color-only Dark <-> Light theme flips */
    if (rt->has_built &&
        rt->last_text && strcmp(rt->last_text, raw_text) == 0 &&
        fabsf(rt->last_rise_rem - rise_rem) <= 1e-5f &&
        fabsf(rt->last_fpx - fpx) <= 1e-4f &&
        fabsf(rt->last_rem_px - rem_px) <= 1e-4f) {
        return;
    }

    size_t text_len = strlen(raw_text);
    char *saved = ig_strdup_alloc(&rt->alloc, raw_text);
    if (!saved) return;
    ig_mem_free(&rt->alloc, rt->last_text);
    rt->last_text     = saved;
    rt->last_rise_rem = rise_rem;
    rt->last_fpx      = fpx;
    rt->last_rem_px   = rem_px;
    rt->has_built     = true;

    uint32_t count = arc_segment_clusters(saved, text_len, NULL, 0u);
    ig_arc_cluster_t stack_buf[IG_ARC_STACK_CLUSTERS];
    ig_arc_cluster_t *cl = stack_buf;
    if (count > IG_ARC_STACK_CLUSTERS) {
        cl = (ig_arc_cluster_t *)ig_mem_realloc(&rt->alloc, NULL,
                                                (size_t)count * sizeof(ig_arc_cluster_t));
        if (!cl) return;
    }
    if (count > 0u) (void)arc_segment_clusters(saved, text_len, cl, count);

    bool mono  = rt->monospace || ig_type_role_is_mono(rt->role);
    uint8_t wt = ig_type_role_weight(rt->role);
    float gh = 0.0f, min_x = 0.0f, min_y = 0.0f, aabb_w = 0.0f, aabb_h = 0.0f;
    arc_solve_geometry(ctx, saved, cl, count, fpx, rem_px, mono, wt,
                       rise_rem, rt->letter_spacing_em,
                       &gh, &min_x, &min_y, &aabb_w, &aabb_h);

    if (arc_sync_cluster_pool(ctx, rt, count) && count > 0u) {
        arc_place_clusters(ctx, rt, saved, cl, count, gh, min_x, min_y);
    }
    if (cl != stack_buf) ig_mem_free(&rt->alloc, cl);

    /* Update tight AABB on stage & outer container */
    ig_layout_in_t sl = ig_layout_in_default();
    sl.width       = ig_px(aabb_w);
    sl.height      = ig_px(aabb_h);
    sl.flex_shrink = 0.0f;
    ig_node_set_layout(ctx, rt->stage, &sl);

    ig_layout_in_t rl = ig_layout_in_default();
    rl.dir         = IG_DIR_ROW;
    rl.justify     = IG_CENTER;
    rl.align_items = IG_CENTER;
    rl.width       = (ig_len_unit(rt->explicit_w) != IG_LEN_AUTO) ? rt->explicit_w : ig_px(aabb_w);
    rl.height      = ig_px(aabb_h);
    rl.flex_shrink = (ig_len_unit(rt->explicit_w) != IG_LEN_AUTO) ? 1.0f : 0.0f;
    ig_node_set_layout(ctx, rt->root, &rl);

    /* Sync contrast audit probe (1-space when non-empty, empty when "") & accessible label */
    if (ig_node_is_alive(ctx, rt->audit_probe)) {
        ig_node_set_text_n(ctx, rt->audit_probe, count > 0u ? " " : "", count > 0u ? 1u : 0u);
    }
    if (!rt->a11y_override) {
        ig_a11y_set_label(ctx, rt->root, saved);
    }
}

static void arc_fg_effect(ig_ctx_t *ctx, void *ud) {
    ig_arc_text_rt_t *rt = (ig_arc_text_rt_t *)ud;
    if (!rt || ig_sig_is_null(rt->fg_sig)) return;
    ig_rgba_t col = ig_sig_get_rgba(ctx, rt->fg_sig);
    rt->fg_color     = col;
    rt->use_fg_color = true;
    if (ig_node_is_alive(ctx, rt->audit_probe)) {
        ig_node_set_fg_color(ctx, rt->audit_probe, col);
    }
    for (uint32_t i = 0u; i < rt->cluster_count; i++) {
        if (ig_node_is_alive(ctx, rt->clusters[i])) {
            ig_node_set_fg_color(ctx, rt->clusters[i], col);
        }
    }
}

static void arc_rt_cleanup(void *ud) {
    ig_arc_text_rt_t *rt = (ig_arc_text_rt_t *)ud;
    if (!rt) return;
    ig_mem_free(&rt->alloc, rt->clusters);
    ig_mem_free(&rt->alloc, rt->static_text);
    ig_mem_free(&rt->alloc, rt->a11y_override);
    ig_mem_free(&rt->alloc, rt->last_text);
    ig_mem_free(&rt->alloc, rt);
}

/* ==================== Public Retained Builder ==================== */

ig_node_t ig_build_arc_text(ig_ctx_t *ctx, const ig_arc_text_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    ig_arc_text_t def;
    if (!spec) {
        memset(&def, 0, sizeof(def));
        spec = &def;
    }

    ig_node_t root = ig_node_create(ctx, IG_NODE_BOX);
    if (ig_node_is_null(root)) return IG_NODE_NULL;
    ig_node_t parent = ig_builder_parent(ctx);
    if (!ig_node_is_null(parent)) ig_node_append(ctx, parent, root);

    ig_arc_text_rt_t *rt = (ig_arc_text_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_arc_text_rt_t));
    if (!rt) return root;

    ig_scope_t own_sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_signal_attach_owned_scope(ctx, root, own_sc);
    ig_scope_push(ctx, own_sc);

    rt->alloc             = ctx->alloc;
    rt->ctx               = ctx;
    rt->own_sc            = own_sc;
    rt->root              = root;
    rt->text_sig          = spec->text_sig;
    rt->rise_rem_sig      = spec->rise_rem_sig;
    rt->fg_sig            = spec->fg_sig;
    rt->role              = spec->role;
    rt->monospace         = spec->monospace;
    rt->letter_spacing_em = isfinite(spec->letter_spacing_em) ? spec->letter_spacing_em : 0.0f;
    rt->static_rise_rem   = isfinite(spec->rise_rem) ? spec->rise_rem : 0.0f;
    rt->explicit_w        = spec->w;

    if (!ig_sig_is_null(spec->fg_sig)) {
        rt->use_fg_color = true;
        rt->fg_tok       = IG_TOK_NONE;
        IG_UNTRACK(ctx) {
            rt->fg_color = ig_sig_get_rgba(ctx, spec->fg_sig);
        }
    } else if (spec->fg_tok != IG_TOK_NONE) {
        rt->use_fg_color = false;
        rt->fg_tok       = spec->fg_tok;
    } else if (spec->fg_color.a > 0.0f) {
        rt->use_fg_color = true;
        rt->fg_tok       = IG_TOK_NONE;
        rt->fg_color     = spec->fg_color;
    } else {
        rt->use_fg_color = false;
        rt->fg_tok       = IG_TOK_FG_PRIMARY;
    }

    if (spec->text && spec->text[0]) rt->static_text = ig_strdup_alloc(&rt->alloc, spec->text);
    if (spec->a11y_label && spec->a11y_label[0]) rt->a11y_override = ig_strdup_alloc(&rt->alloc, spec->a11y_label);

    if (spec->heading_level >= 1u && spec->heading_level <= 6u) {
        ig_a11y_set_role(ctx, root, IG_A11Y_ROLE_HEADING);
        ig_a11y_set_heading_level(ctx, root, spec->heading_level);
    } else {
        ig_a11y_set_role(ctx, root, IG_A11Y_ROLE_TEXT);
    }
    if (rt->a11y_override) ig_a11y_set_label(ctx, root, rt->a11y_override);

    /* 0x0 clipped WCAG 1.4.3 contrast probe (0 render commands, 0 overflow false positives) */
    ig_node_t probe = ig_node_create(ctx, IG_NODE_TEXT);
    if (!ig_node_is_null(probe)) {
        ig_node_append(ctx, root, probe);
        ig_layout_in_t pl = ig_layout_in_default();
        pl.pos           = IG_POS_ABSOLUTE;
        pl.width         = ig_px(0.0f);
        pl.height        = ig_px(0.0f);
        pl.clip_overflow = true;
        ig_node_set_layout(ctx, probe, &pl);
        ig_node_set_text_style(ctx, probe, rt->role,
                               rt->use_fg_color ? IG_TOK_NONE : rt->fg_tok,
                               rt->use_fg_color ? rt->fg_color : ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                               false);
        ig_node_set_text_selectable(ctx, probe, false);
        ig_node_set_text_fixed_box(ctx, probe, true);
        ig_node_set_pointer_events(ctx, probe, IG_PE_NONE);
        ig_a11y_set_role(ctx, probe, IG_A11Y_ROLE_NONE);
        ig_a11y_set_label(ctx, probe, "");
        rt->audit_probe = probe;
    }

    /* Cluster stage centered automatically inside root (kept un-hidden so ig_audit_walk checks
     * overflow/portal escapes while role=NONE + hidden cluster children keep a11y single-node) */
    ig_node_t stage = ig_node_create(ctx, IG_NODE_BOX);
    if (!ig_node_is_null(stage)) {
        ig_node_append(ctx, root, stage);
        ig_node_set_pointer_events(ctx, stage, IG_PE_NONE);
        ig_a11y_set_role(ctx, stage, IG_A11Y_ROLE_NONE);
        rt->stage = stage;
    }

    ig_on_cleanup(ctx, arc_rt_cleanup, rt);
    (void)ig_effect_create(ctx, arc_geom_effect, rt);
    if (!ig_sig_is_null(rt->fg_sig)) {
        (void)ig_effect_create(ctx, arc_fg_effect, rt);
    }

    ig_scope_pop(ctx);
    ctx->build_last = root;
    return root;
}
