#include "ig_layout_internal.h"

static ig_vec2_t ig_fit_measure_node(ig_fit_env_t *env, uint32_t idx,
                                     float avail_w, float avail_h,
                                     bool is_root, bool shrink_w, bool shrink_h,
                                     uint32_t depth);

static ig_vec2_t ig_fit_measure_child_cb_(void *fit_env, uint32_t c, float cw, float ch,
                                          bool sw, bool sh, uint32_t d) {
    return ig_fit_measure_node((ig_fit_env_t *)fit_env, c, cw, ch, false, sw, sh, d);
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
        ig_vec2_t gs = { inner_avail_w, 0.0f };
        if (g_ig_grid_hooks_registered && g_ig_grid_fit_measure_fn) {
            gs = g_ig_grid_fit_measure_fn(env, idx, inner_avail_w, inner_avail_h,
                                           child_shrink_w, true, depth, ig_fit_measure_child_cb_);
        }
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

void ig_layout_set_win_edge_scroll(ig_ctx_t *ctx, ig_win_t win, bool enable_y) {
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return;
    uint8_t bits = (uint8_t)(IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW);
    bool cur = (ctx->nodes.layout_hot[ridx].flags & IG_LH_SCROLL_Y) != 0u;
    if (cur == enable_y) return;
    if (enable_y) {
        ctx->nodes.layout_hot[ridx].flags |= bits;
    } else {
        ctx->nodes.layout_hot[ridx].flags &= (uint8_t)~bits;
        ctx->nodes.layout_out[ridx].scroll_y        = 0.0f;
        ctx->nodes.layout_out[ridx].scroll_target_y = 0.0f;
        ctx->nodes.layout_out[ridx].gutter_r        = 0.0f;
    }
    ctx->nodes.layout_out[ridx].measure_valid = false;
    ctx->nodes.layout_out[ridx].place_valid   = false;
    ig_node_mark_dirty(ctx, ctx->wins.root[widx], IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
}
