#ifndef IGNI_LAYOUT_BASELINE_H
#define IGNI_LAYOUT_BASELINE_H

/*
 * src/core/ig_layout_baseline.h — Typographic First-Line Baseline Resolver
 *
 * Included directly by src/core/ig_layout.c (pure ISO C11, 0 hot_slab growth).
 * Resolves a flex item's first-line baseline offset from its outer top border-box edge
 * so horizontal rows with IG_ALIGN_BASELINE align mixed-scale text, icons, badges,
 * and nested containers cleanly without stale layout_out reads.
 */

static inline float ig_text_first_line_baseline_px(const ig_ctx_t *ctx, float fpx, bool mono) {
    float eff = fpx > 1.0f ? fpx : 14.0f;
    float line_h = ceilf(eff * 1.38f);
    float asc_em  = 0.80f;
    float desc_em = 0.20f;
    if (ctx) {
        float a = mono ? ctx->mono_ascent_em  : ctx->sans_ascent_em;
        float d = mono ? ctx->mono_descent_em : ctx->sans_descent_em;
        if (!(a > 0.1f && d >= 0.0f) && ctx->has_backend) {
            a = mono ? ctx->backend.mono_ascent_em  : ctx->backend.sans_ascent_em;
            d = mono ? ctx->backend.mono_descent_em : ctx->backend.sans_descent_em;
        }
        if (a > 0.1f && d >= 0.0f) {
            asc_em  = a;
            desc_em = d;
        }
    }
    float asc       = eff * asc_em;
    float desc      = eff * desc_em;
    float half_lead = fmaxf(0.0f, (line_h - (asc + desc)) * 0.5f);
    return roundf(half_lead + asc);
}

static float ig_node_baseline_y_rec(ig_solve_env_t *env, uint32_t idx,
                                    float box_w, float box_h,
                                    uint32_t depth, bool *out_has_text) {
    if (out_has_text) *out_has_text = false;
    ig_ctx_t *ctx = env->ctx;
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (idx >= n->count || !n->alive[idx]) return box_h;

    const ig_layout_hot_t *li = &n->layout_hot[idx];
    float pt, pr, pb, pl;
    ig_resolve_pad(li, box_w, box_h, env->rem_px, &pt, &pr, &pb, &pl);
    uint8_t kind = n->kind[idx];

    if (kind == (uint8_t)IG_NODE_TEXT) {
        const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
        ig_type_role_t role = cn ? cn->type_role : IG_TYPE_BODY;
        bool mono = cn ? (cn->monospace || ig_type_role_is_mono(role)) : false;
        float fpx = ig_tok_font_px(&ctx->tokens, role);
        float bl = pt + ig_text_first_line_baseline_px(ctx, fpx, mono);
        if (out_has_text) *out_has_text = true;
        return (box_h > 0.0f && bl > box_h) ? box_h : bl;
    }
    if (kind == (uint8_t)IG_NODE_ICON) {
        float inner_h = box_h > (pt + pb) ? (box_h - pt - pb) : 0.0f;
        return pt + inner_h * 0.84f;
    }
    if (kind != (uint8_t)IG_NODE_BOX || depth >= 16u || n->first_child[idx] == IG_INVALID_IDX) {
        return box_h;
    }

    float inner_w = box_w > (pl + pr) ? (box_w - pl - pr) : 0.0f;
    float inner_h = box_h > (pt + pb) ? (box_h - pt - pb) : 0.0f;
    bool is_flex = (li->display == (uint8_t)IG_DISPLAY_FLEX);
    uint8_t eff_dir = is_flex ? ig_layout_eff_dir(li, env->cur_bp) : (uint8_t)IG_DIR_COL;
    bool is_row = is_flex && (eff_dir == (uint8_t)IG_DIR_ROW || eff_dir == (uint8_t)IG_DIR_ROW_REV);
    bool is_rev = is_flex && (eff_dir == (uint8_t)IG_DIR_ROW_REV || eff_dir == (uint8_t)IG_DIR_COL_REV);
    bool row_bl = false;
    if (is_row) {
        row_bl = (li->align_items == (uint8_t)IG_ALIGN_BASELINE);
        if (!row_bl) {
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (!n->alive[c] || ig_env_node_hidden(env, c) || !ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
                if (n->layout_hot[c].align_self == (uint8_t)IG_ALIGN_BASELINE) {
                    row_bl = true;
                    break;
                }
            }
        }
    }
    bool  is_wrap = is_row && ((li->flags & IG_LH_WRAP) != 0u);
    float gap_x   = is_wrap ? ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_w, env->rem_px, 0.0f) : 0.0f;

    float main_off = 0.0f;
    if (is_flex && !is_row && (li->justify == (uint8_t)IG_CENTER || li->justify == (uint8_t)IG_END)) {
        float gap_y = ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_h, env->rem_px, 0.0f);
        float used = 0.0f;
        uint32_t cnt = 0u;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (!n->alive[c] || ig_env_node_hidden(env, c) || !ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
            float mt, mr, mb, ml;
            ig_resolve_margin(ig_node_layout_ext_ro(ctx, c), inner_w, inner_h, env->rem_px, &mt, &mr, &mb, &ml);
            ig_vec2_t cs = ig_measure_node(env, c, inner_w, inner_h);
            if (cnt++ > 0u) used += gap_y;
            used += cs.y + mt + mb;
        }
        float free_m = inner_h - used;
        if (free_m > 0.0f) main_off = (li->justify == (uint8_t)IG_CENTER) ? (free_m * 0.5f) : free_m;
    }

    float max_asc = 0.0f, first_txt_bl = box_h, fallback_bl = box_h;
    float line_main = 0.0f;
    uint32_t line_cnt = 0u;
    bool any_bl = false, any_txt = false, has_first_txt = false, has_fallback = false;
    uint32_t iter = is_rev ? n->last_child[idx] : n->first_child[idx];
    while (iter != IG_INVALID_IDX) {
        uint32_t next = is_rev ? n->prev_sib[iter] : n->next_sib[iter];
        if (n->alive[iter] && !ig_env_node_hidden(env, iter) && ig_pos_is_in_flow(n->layout_hot[iter].pos)) {
            const ig_layout_hot_t *cli = &n->layout_hot[iter];
            const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, iter);
            float mt, mr, mb, ml;
            ig_resolve_margin(clx, inner_w, inner_h, env->rem_px, &mt, &mr, &mb, &ml);
            ig_vec2_t cs = ig_measure_node(env, iter, inner_w, inner_h);
            float m_ext = cs.x + ml + mr;
            if (is_wrap && line_cnt > 0u && inner_w > 0.0f &&
                (line_main + gap_x + m_ext) > inner_w + 0.01f) {
                break;
            }
            if (line_cnt > 0u) line_main += gap_x;
            line_main += m_ext;
            line_cnt++;

            ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                          ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;

            float ch = cs.y;
            float c_off = pt + main_off + mt;
            if (is_row) {
                if (!row_bl && al == IG_STRETCH && !ig_unit_is_definite(cli->height_u)) {
                    float st = inner_h - mt - mb;
                    if (st > 0.0f) ch = ig_clamp_axis_ext(st, clx, false, inner_h, env->rem_px);
                }
                float rem_c = inner_h - (ch + mt + mb);
                if (al == IG_CENTER)   c_off += rem_c * 0.5f;
                else if (al == IG_END) c_off += rem_c;
            }

            bool ct = false;
            float cbl = ig_node_baseline_y_rec(env, iter, cs.x, ch, depth + 1u, &ct);
            if (row_bl) {
                if (al == IG_ALIGN_BASELINE) {
                    float asc = mt + cbl;
                    if (!any_bl || asc > max_asc) max_asc = asc;
                    any_bl = true;
                    if (ct) any_txt = true;
                } else if (!has_first_txt && ct) {
                    first_txt_bl = c_off + cbl;
                    has_first_txt = true;
                } else if (!has_fallback && n->kind[iter] == (uint8_t)IG_NODE_ICON) {
                    fallback_bl = c_off + cbl;
                    has_fallback = true;
                }
            } else {
                if (ct) {
                    if (out_has_text) *out_has_text = true;
                    return c_off + cbl;
                }
                if (!has_fallback && n->kind[iter] == (uint8_t)IG_NODE_ICON) {
                    fallback_bl = c_off + cbl;
                    has_fallback = true;
                }
                if (!is_row) break;
            }
        }
        iter = next;
    }

    if (row_bl && any_bl) {
        if (out_has_text) *out_has_text = any_txt;
        float bl = pt + max_asc;
        return (box_h > 0.0f && bl > box_h) ? box_h : bl;
    }
    if (has_first_txt) {
        if (out_has_text) *out_has_text = true;
        return first_txt_bl;
    }
    return has_fallback ? fallback_bl : box_h;
}

static float ig_node_baseline_y(ig_solve_env_t *env, uint32_t idx, float box_w, float box_h) {
    bool has_text = false;
    return ig_node_baseline_y_rec(env, idx, box_w, box_h, 0u, &has_text);
}

#endif /* IGNI_LAYOUT_BASELINE_H */
