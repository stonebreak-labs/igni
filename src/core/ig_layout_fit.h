#ifndef IGNI_LAYOUT_FIT_H
#define IGNI_LAYOUT_FIT_H

/* Side-Effect-Free Natural Content Measurement (Igni v0.5.0 Item 21)
 * Included internally by src/core/ig_layout.c.
 * Takes `const ig_ctx_t *ctx` so the compiler enforces ZERO mutations to
 * win->w/h, bp_sig, size_sig, focus, scroll_x/y, layout_out, observers, or flip_flush. */

typedef struct {
    const ig_ctx_t *ctx;
    float           rem_px;
    float           cur_bp_w;
    ig_bp_t         cur_bp;
} ig_fit_env_t;

static inline bool ig_fit_unit_is_fixed(uint8_t u) {
    return u == (uint8_t)IG_LEN_PX || u == (uint8_t)IG_LEN_REM;
}

static inline bool ig_fit_len_is_fixed(ig_len_t len) {
    return ig_fit_unit_is_fixed((uint8_t)ig_len_unit(len));
}

static float ig_fit_scope_w(const ig_fit_env_t *env, uint32_t idx) {
    float eff_w = env->cur_bp_w;
    const ig_layout_hot_t *lh = &env->ctx->nodes.layout_hot[idx];
    if ((lh->flags & IG_LH_BP_SCOPE) != 0u) {
        const ig_layout_ext_t *lx = ig_node_layout_ext_ro(env->ctx, idx);
        if (lx && lx->bp_scope_w > 0.0f && lx->bp_scope_w < eff_w) {
            eff_w = lx->bp_scope_w;
        }
    }
    return eff_w;
}

static bool ig_fit_node_hidden(const ig_fit_env_t *env, uint32_t idx) {
    const ig_layout_hot_t *lh = &env->ctx->nodes.layout_hot[idx];
    if (lh->display == (uint8_t)IG_DISPLAY_NONE) return true;
    if (lh->show_from_bp == 0u && lh->show_until_bp == 0u) return false;
    ig_bp_t eff_bp = env->cur_bp;
    if ((lh->flags & IG_LH_BP_SCOPE) != 0u) {
        float eff_w = ig_fit_scope_w(env, idx);
        if (eff_w != env->cur_bp_w) {
            eff_bp = ig_breakpoint(&env->ctx->tokens, eff_w);
        }
    }
    return ig_node_bp_hidden_at(lh, eff_bp);
}

static float ig_fit_clamp_axis(float v, const ig_layout_ext_t *lx, bool horiz,
                               float avail, float rem_px, bool shrink) {
    if (!lx) return v;
    ig_len_t mn = horiz ? lx->min_w : lx->min_h;
    ig_len_t mx = horiz ? lx->max_w : lx->max_h;
    if (shrink ? ig_fit_len_is_fixed(mn) : ig_len_is_definite(mn)) {
        float mnv = ig_len_resolve(mn, avail, rem_px, v);
        if (v < mnv) v = mnv;
    }
    if (ig_len_is_definite(mx)) {
        float mxv = ig_len_resolve(mx, avail, rem_px, v);
        if (mxv > 0.0f && v > mxv) v = mxv;
    }
    return v;
}

static ig_vec2_t ig_fit_measure_node(ig_fit_env_t *env, uint32_t idx,
                                     float avail_w, float avail_h,
                                     bool is_root, bool shrink_w, bool shrink_h,
                                     uint32_t depth);

static ig_vec2_t ig_fit_measure_grid(ig_fit_env_t *env, uint32_t idx,
                                     float inner_avail_w, float inner_avail_h,
                                     bool shrink_w, bool shrink_h, uint32_t depth) {
    const ig_ctx_t *ctx = env->ctx;
    const ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    const ig_grid_data_t *gd = ig_node_grid_ro(ctx, idx);

    ig_grid_track_t eff_cols[IG_GRID_MAX_TRACKS];
    uint32_t ncol = 1u;
    float gx = ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f);
    float gy = ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f);

    if (gd && gd->grid_auto_fit) {
        uint32_t g_items = 0u;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (n->alive[c] && !ig_fit_node_hidden(env, c) &&
                ig_pos_is_in_flow(n->layout_hot[c].pos)) g_items++;
        }
        float mn = fmaxf(1.0f, ig_track_min_px(gd->grid_auto_fit_track, inner_avail_w, env->rem_px));
        float raw_cols = floorf((inner_avail_w + gx) / fmaxf(1.0f, mn + gx));
        ncol = (isfinite(raw_cols) && raw_cols >= 1.0f)
             ? (uint32_t)fminf(raw_cols, (float)IG_GRID_MAX_TRACKS) : 1u;
        if (g_items > 0u && ncol > g_items) ncol = g_items;
        if (ncol < 1u) ncol = 1u;
        if (ncol > IG_GRID_MAX_TRACKS) ncol = IG_GRID_MAX_TRACKS;
        if (ncol == 1u && mn > inner_avail_w && inner_avail_w > 0.0f) {
            memset(&eff_cols[0], 0, sizeof(eff_cols[0]));
            eff_cols[0].kind = IG_TRACK_FR;
            eff_cols[0].val  = 1.0f;
        } else {
            for (uint32_t c = 0u; c < ncol; c++) eff_cols[c] = gd->grid_auto_fit_track;
        }
    } else if (gd && gd->grid_col_count > 0u) {
        ncol = gd->grid_col_count;
        if (ncol > IG_GRID_MAX_TRACKS) ncol = IG_GRID_MAX_TRACKS;
        memcpy(eff_cols, gd->grid_cols, (size_t)ncol * sizeof(ig_grid_track_t));
    } else {
        memset(&eff_cols[0], 0, sizeof(eff_cols[0]));
        eff_cols[0].kind = IG_TRACK_FR;
        eff_cols[0].val  = 1.0f;
    }

    float col_w[IG_GRID_MAX_TRACKS];
    ig_solve_grid_tracks(eff_cols, ncol, inner_avail_w, gx, env->rem_px, col_w);

    float nat_col_w[IG_GRID_MAX_TRACKS];
    for (uint32_t i = 0u; i < ncol; i++) {
        ig_grid_track_t tr = eff_cols[i];
        if (tr.kind == IG_TRACK_PX)       nat_col_w[i] = tr.val;
        else if (tr.kind == IG_TRACK_REM) nat_col_w[i] = tr.val * env->rem_px;
        else if (tr.kind == IG_TRACK_MINMAX) nat_col_w[i] = ig_track_min_px(tr, inner_avail_w, env->rem_px);
        else nat_col_w[i] = 0.0f;
    }

    float row_h = 0.0f, tot_h = 0.0f;
    uint32_t col_i = 0u, rows_n = 0u;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_fit_node_hidden(env, c)) continue;
        if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
        uint32_t span = n->layout_hot[c].grid_col_span > 1u ? n->layout_hot[c].grid_col_span : 1u;
        if (col_i + span > ncol && col_i > 0u) {
            tot_h += row_h + (rows_n > 0u ? gy : 0.0f);
            rows_n++;
            row_h = 0.0f;
            col_i = 0u;
        }
        float cw = 0.0f;
        for (uint32_t s = 0u; s < span && (col_i + s) < ncol; s++) {
            cw += col_w[col_i + s] + (s > 0u ? gx : 0.0f);
        }
        ig_vec2_t cs = ig_fit_measure_node(env, c, cw, inner_avail_h, false, shrink_w, shrink_h, depth + 1u);
        if (cs.y > row_h) row_h = cs.y;
        if (shrink_w && span == 1u && col_i < ncol && cs.x > nat_col_w[col_i]) {
            nat_col_w[col_i] = cs.x;
        }
        col_i += span;
        if (col_i >= ncol) {
            tot_h += row_h + (rows_n > 0u ? gy : 0.0f);
            rows_n++;
            row_h = 0.0f;
            col_i = 0u;
        }
    }
    if (col_i > 0u) tot_h += row_h + (rows_n > 0u ? gy : 0.0f);

    float out_w = inner_avail_w;
    if (shrink_w) {
        float sum_w = (ncol > 1u) ? gx * (float)(ncol - 1u) : 0.0f;
        for (uint32_t i = 0u; i < ncol; i++) sum_w += nat_col_w[i];
        out_w = (inner_avail_w > 0.0f && sum_w > inner_avail_w) ? inner_avail_w : sum_w;
    }
    ig_vec2_t out = { out_w, tot_h };
    return out;
}

static ig_vec2_t ig_fit_measure_flex_row_resolved(ig_fit_env_t *env, uint32_t idx,
                                                  float inner_avail_w, float inner_avail_h,
                                                  float main_gap, bool shrink_h, uint32_t depth) {
    const ig_ctx_t *ctx = env->ctx;
    const ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];

    typedef struct {
        uint32_t idx;
        float    base_w;
        float    final_w;
        float    h;
        float    grow;
        float    shrink;
        float    ml, mr, mt, mb;
    } fit_row_item_t;

    fit_row_item_t cache[32];
    uint32_t fi = 0u;
    float sum_base = 0.0f;
    float grow_sum = 0.0f;
    float shrink_sum = 0.0f;

    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_fit_node_hidden(env, c)) continue;
        if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
        const ig_layout_hot_t *cli = &n->layout_hot[c];
        const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, c);
        float mt, mr, mb, ml;
        ig_resolve_margin(clx, inner_avail_w, inner_avail_h, env->rem_px, &mt, &mr, &mb, &ml);
        ig_vec2_t cs = ig_fit_measure_node(env, c, inner_avail_w, inner_avail_h,
                                           false, true, shrink_h, depth + 1u);
        float basis = cs.x;
        if (clx && ig_len_is_definite(clx->flex_basis)) {
            basis = ig_len_resolve(clx->flex_basis, inner_avail_w, env->rem_px, basis);
        } else if (cli->width_u == (uint8_t)IG_LEN_GROW) {
            basis = 0.0f;
        }
        float grow = cli->flex_grow > 0.0f ? cli->flex_grow
                   : (cli->width_u == (uint8_t)IG_LEN_GROW ? cli->width_val : 0.0f);
        float sh = cli->flex_shrink;
        if (fi > 0u) sum_base += main_gap;
        sum_base   += basis + ml + mr;
        grow_sum   += grow;
        shrink_sum += sh * fmaxf(1.0f, basis);
        if (fi < 32u) {
            cache[fi].idx     = c;
            cache[fi].base_w  = basis;
            cache[fi].final_w = basis;
            cache[fi].h       = cs.y;
            cache[fi].grow    = grow;
            cache[fi].shrink  = sh;
            cache[fi].ml = ml; cache[fi].mr = mr; cache[fi].mt = mt; cache[fi].mb = mb;
        }
        fi++;
    }

    if (fi == 0u) {
        ig_vec2_t z = { 0.0f, 0.0f };
        return z;
    }

    float free_m = inner_avail_w - sum_base;
    bool do_grow   = (free_m > 0.0f && grow_sum > 0.0f);
    bool do_shrink = (!do_grow && free_m < 0.0f && !(li->flags & IG_LH_SCROLL_X) && shrink_sum > 0.0f);

    float tot_cross = 0.0f;
    float used_w    = (fi > 1u) ? main_gap * (float)(fi - 1u) : 0.0f;
    uint32_t k = 0u;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_fit_node_hidden(env, c)) continue;
        if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
        const ig_layout_hot_t *cli = &n->layout_hot[c];
        const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, c);
        float base_w, h, grow, sh, ml, mr, mt, mb;
        if (k < 32u) {
            base_w = cache[k].base_w; h = cache[k].h;
            grow   = cache[k].grow;   sh = cache[k].shrink;
            ml = cache[k].ml; mr = cache[k].mr; mt = cache[k].mt; mb = cache[k].mb;
        } else {
            ig_resolve_margin(clx, inner_avail_w, inner_avail_h, env->rem_px, &mt, &mr, &mb, &ml);
            ig_vec2_t cs = ig_fit_measure_node(env, c, inner_avail_w, inner_avail_h,
                                               false, true, shrink_h, depth + 1u);
            base_w = (clx && ig_len_is_definite(clx->flex_basis))
                   ? ig_len_resolve(clx->flex_basis, inner_avail_w, env->rem_px, cs.x)
                   : (cli->width_u == (uint8_t)IG_LEN_GROW ? 0.0f : cs.x);
            h    = cs.y;
            grow = cli->flex_grow > 0.0f ? cli->flex_grow
                 : (cli->width_u == (uint8_t)IG_LEN_GROW ? cli->width_val : 0.0f);
            sh   = cli->flex_shrink;
        }
        float final_w = base_w;
        if (do_grow && grow > 0.0f) {
            float target = base_w + free_m * (grow / grow_sum);
            final_w = ig_clamp_axis_ext(target, clx, true, inner_avail_w, env->rem_px);
        } else if (do_shrink) {
            float w_sh = sh * fmaxf(1.0f, base_w);
            float target = base_w - (-free_m) * (w_sh / shrink_sum);
            final_w = ig_clamp_axis_ext(target, clx, true, inner_avail_w, env->rem_px);
        }
        if ((do_grow || do_shrink) && final_w > 0.5f &&
            fabsf(final_w - inner_avail_w) > 0.5f &&
            !ig_fit_unit_is_fixed(cli->height_u)) {
            ig_vec2_t rm = ig_fit_measure_node(env, c, final_w, inner_avail_h,
                                               false, false, shrink_h, depth + 1u);
            h = rm.y;
        }
        float cc = h + mt + mb;
        if (cc > tot_cross) tot_cross = cc;
        used_w += final_w + ml + mr;
        k++;
    }
    ig_vec2_t out = { used_w, tot_cross };
    return out;
}

static ig_vec2_t ig_fit_measure_node(ig_fit_env_t *env, uint32_t idx,
                                     float avail_w, float avail_h,
                                     bool is_root, bool shrink_w, bool shrink_h,
                                     uint32_t depth) {
    const ig_ctx_t *ctx = env->ctx;
    const ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];

    if (depth >= 64u || !n->alive[idx] || ig_fit_node_hidden(env, idx)) {
        ig_vec2_t z = { 0.0f, 0.0f };
        return z;
    }

    float   prev_bp_w = env->cur_bp_w;
    ig_bp_t prev_bp   = env->cur_bp;
    env->cur_bp_w = ig_fit_scope_w(env, idx);
    env->cur_bp   = (env->cur_bp_w != prev_bp_w)
                  ? ig_breakpoint(&ctx->tokens, env->cur_bp_w)
                  : prev_bp;

    const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
    float pt, pr, pb, pl;
    ig_resolve_pad(li, avail_w, avail_h, env->rem_px, &pt, &pr, &pb, &pl);
    float pad_x = pl + pr;
    float pad_y = pt + pb;

    bool fixed_w = !is_root && ig_fit_unit_is_fixed(li->width_u);
    bool fixed_h = !is_root && ig_fit_unit_is_fixed(li->height_u);
    bool def_w_ok = fixed_w || (!is_root && !shrink_w && ig_unit_is_definite(li->width_u));
    bool def_h_ok = fixed_h || (!is_root && !shrink_h && ig_unit_is_definite(li->height_u));

    float resolved_w = def_w_ok
        ? ig_val_resolve(li->width_val, li->width_u, avail_w, env->rem_px, 0.0f)
        : avail_w;
    float resolved_h = def_h_ok
        ? ig_val_resolve(li->height_val, li->height_u, avail_h, env->rem_px, 0.0f)
        : avail_h;

    if (lx && (shrink_w ? ig_fit_len_is_fixed(lx->min_w) : ig_len_is_definite(lx->min_w))) {
        float mn = ig_len_resolve(lx->min_w, avail_w, env->rem_px, resolved_w);
        if (def_w_ok && resolved_w < mn) resolved_w = mn;
    }
    if (lx && ig_len_is_definite(lx->max_w)) {
        float mw = ig_len_resolve(lx->max_w, avail_w, env->rem_px, resolved_w);
        if (mw > 0.0f && resolved_w > mw) resolved_w = mw;
    }
    if (lx && (shrink_h ? ig_fit_len_is_fixed(lx->min_h) : ig_len_is_definite(lx->min_h))) {
        float mn = ig_len_resolve(lx->min_h, avail_h, env->rem_px, resolved_h);
        if (def_h_ok && resolved_h < mn) resolved_h = mn;
    }
    if (lx && ig_len_is_definite(lx->max_h)) {
        float mh = ig_len_resolve(lx->max_h, avail_h, env->rem_px, resolved_h);
        if (mh > 0.0f && resolved_h > mh) resolved_h = mh;
    }

    float inner_avail_w = resolved_w > pad_x ? (resolved_w - pad_x) : 0.0f;
    float inner_avail_h = resolved_h > pad_y ? (resolved_h - pad_y) : 0.0f;

    float out_w = 0.0f, out_h = 0.0f;

    if (n->kind[idx] == IG_NODE_TEXT) {
        const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
        ig_vec2_t ts = ig_layout_measure_text_node_ex(ctx, idx, inner_avail_w, NULL);
        if (cn && cn->overflow == IG_TEXT_ELLIPSIS && !cn->wrap &&
            avail_w >= 0.0f && ts.x > inner_avail_w) {
            ts.x = inner_avail_w;
        }
        out_w = ts.x + pad_x;
        out_h = ts.y + pad_y;
    } else if (n->kind[idx] == IG_NODE_ICON) {
        const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
        float sz = ((cn && cn->icon_size_rem > 0.0f) ? cn->icon_size_rem : 1.15f) * env->rem_px;
        out_w = sz + pad_x;
        out_h = sz + pad_y;
    } else if (def_w_ok && def_h_ok) {
        out_w = resolved_w;
        out_h = resolved_h;
    } else if (n->first_child[idx] == IG_INVALID_IDX) {
        out_w = def_w_ok ? resolved_w : pad_x;
        out_h = def_h_ok ? resolved_h : pad_y;
    } else if (li->display == (uint8_t)IG_DISPLAY_GRID) {
        bool child_shrink_w = shrink_w && !def_w_ok;
        ig_vec2_t gs = ig_fit_measure_grid(env, idx, inner_avail_w, inner_avail_h,
                                           child_shrink_w, true, depth);
        out_w = gs.x + pad_x;
        out_h = gs.y + pad_y;
    } else {
        uint8_t eff_dir = ig_layout_eff_dir(li, env->cur_bp);
        bool is_row = (eff_dir == (uint8_t)IG_DIR_ROW || eff_dir == (uint8_t)IG_DIR_ROW_REV);
        bool wrap   = (li->flags & IG_LH_WRAP) != 0u;
        float main_gap  = is_row ? ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f)
                                 : ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f);
        float cross_gap = is_row ? ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f)
                                 : ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f);

        bool row_resolved_w = is_row && !wrap && (!shrink_w || def_w_ok) && inner_avail_w > 0.0f;
        if (row_resolved_w) {
            ig_vec2_t rs = ig_fit_measure_flex_row_resolved(env, idx, inner_avail_w, inner_avail_h,
                                                            main_gap, true, depth);
            out_w = rs.x + pad_x;
            out_h = rs.y + pad_y;
        } else {
            float line_main = 0.0f, line_cross = 0.0f;
            float max_main  = 0.0f, tot_cross  = 0.0f;
            uint32_t line_items = 0u, lines_n = 0u;
            float main_limit = is_row ? inner_avail_w : inner_avail_h;
            bool child_shrink_w = is_row ? true : (shrink_w && !def_w_ok);

            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (!n->alive[c] || ig_fit_node_hidden(env, c)) continue;
                if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
                float mt, mr, mb, ml;
                ig_resolve_margin(ig_node_layout_ext_ro(ctx, c),
                                  inner_avail_w, inner_avail_h, env->rem_px, &mt, &mr, &mb, &ml);
                float c_aw = inner_avail_w;
                if (!is_row && !child_shrink_w && c_aw > (ml + mr)) {
                    c_aw -= (ml + mr);
                }
                ig_vec2_t cs = ig_fit_measure_node(env, c, c_aw, inner_avail_h,
                                                   false, child_shrink_w, true, depth + 1u);
                float cm = is_row ? (cs.x + ml + mr) : (cs.y + mt + mb);
                float cc = is_row ? (cs.y + mt + mb) : (cs.x + ml + mr);
                if (wrap && line_items > 0u && main_limit > 0.0f &&
                    (line_main + main_gap + cm) > main_limit + 0.01f) {
                    if (line_main > max_main) max_main = line_main;
                    tot_cross += line_cross + (lines_n > 0u ? cross_gap : 0.0f);
                    lines_n++;
                    line_main  = cm;
                    line_cross = cc;
                    line_items = 1u;
                } else {
                    if (line_items > 0u) line_main += main_gap;
                    line_main += cm;
                    if (cc > line_cross) line_cross = cc;
                    line_items++;
                }
            }
            if (line_items > 0u) {
                if (line_main > max_main) max_main = line_main;
                tot_cross += line_cross + (lines_n > 0u ? cross_gap : 0.0f);
            }
            out_w = (is_row ? max_main : tot_cross) + pad_x;
            out_h = (is_row ? tot_cross : max_main) + pad_y;
        }
    }

    if (def_w_ok) out_w = resolved_w;
    if (def_h_ok) out_h = resolved_h;

    if (lx && isfinite(lx->aspect_ratio) && lx->aspect_ratio > 0.001f) {
        if (def_w_ok && !def_h_ok) {
            out_w = ig_fit_clamp_axis(out_w, lx, true, avail_w, env->rem_px, shrink_w);
            out_h = out_w / lx->aspect_ratio;
        } else if (def_h_ok && !def_w_ok) {
            out_h = ig_fit_clamp_axis(out_h, lx, false, avail_h, env->rem_px, shrink_h);
            out_w = out_h * lx->aspect_ratio;
        } else if (!def_w_ok && !def_h_ok) {
            if (out_w > 0.5f && out_h <= 0.5f)      out_h = out_w / lx->aspect_ratio;
            else if (out_h > 0.5f && out_w <= 0.5f) out_w = out_h * lx->aspect_ratio;
        }
    }

    out_w = ig_fit_clamp_axis(out_w, lx, true,  avail_w, env->rem_px, shrink_w);
    out_h = ig_fit_clamp_axis(out_h, lx, false, avail_h, env->rem_px, shrink_h);

    env->cur_bp_w = prev_bp_w;
    env->cur_bp   = prev_bp;
    ig_vec2_t res = { out_w, out_h };
    return res;
}

void ig_layout_measure_win_content(const ig_ctx_t *ctx, ig_win_t win,
                                   float avail_w, float avail_h,
                                   bool fit_w, bool fit_h,
                                   float *out_w, float *out_h) {
    if (out_w) *out_w = 0.0f;
    if (out_h) *out_h = 0.0f;
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return;

    float aw = avail_w > 1.0f ? avail_w : 1.0f;
    float ah = avail_h > 1.0f ? avail_h : 1.0f;
    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;

    ig_fit_env_t env;
    env.ctx      = ctx;
    env.rem_px   = rem_px;
    env.cur_bp_w = aw;
    env.cur_bp   = ig_breakpoint(&ctx->tokens, aw);

    float res_w = aw;
    float res_h = ah;

    if (fit_w) {
        ig_vec2_t mw = ig_fit_measure_node(&env, ridx, aw, ah, true, true, true, 0u);
        res_w = mw.x;
        float clamped_w = ig_clampf(res_w, 1.0f, aw);
        ig_bp_t next_bp = ig_breakpoint(&ctx->tokens, clamped_w);
        if (next_bp != env.cur_bp) {
            env.cur_bp_w = clamped_w;
            env.cur_bp   = next_bp;
            mw = ig_fit_measure_node(&env, ridx, aw, ah, true, true, true, 0u);
            res_w = mw.x;
        }
        res_h = mw.y;
    }

    if (fit_h) {
        float use_w = fit_w ? ig_clampf(res_w, 1.0f, aw) : aw;
        env.cur_bp_w = use_w;
        env.cur_bp   = ig_breakpoint(&ctx->tokens, use_w);
        ig_vec2_t mh = ig_fit_measure_node(&env, ridx, use_w, ah, true, false, true, 0u);
        res_h = mh.y;
    }

    if (out_w) *out_w = res_w;
    if (out_h) *out_h = res_h;
}

#endif /* IGNI_LAYOUT_FIT_H */
