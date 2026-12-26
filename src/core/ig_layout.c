#include "ig_layout_internal.h"

static void ig_env_record_anchored(ig_solve_env_t *env, uint32_t idx) {
    if (env->anchored_count >= env->anchored_cap) {
        uint32_t ncap = env->anchored_cap ? env->anchored_cap * 2u : 16u;
        uint32_t *na = (uint32_t *)ig_mem_realloc(&env->ctx->alloc, env->anchored_list,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (!na) return;
        env->anchored_list = na;
        env->anchored_cap  = ncap;
    }
    env->anchored_list[env->anchored_count++] = idx;
}


/* Translate an already-clean subtree when only its origin shifted */
void ig_shift_subtree_(ig_ctx_t *ctx, uint32_t idx, float dx, float dy, ig_rect_t parent_clip) {
    ig_nodes_soa_t *n = &ctx->nodes;
    ig_layout_out_t *lo = &n->layout_out[idx];
    lo->rect.x += dx;
    lo->rect.y += dy;
    lo->clip_rect = parent_clip;
    ig_rect_t child_clip = parent_clip;
    if (n->layout_hot[idx].flags & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)) {
        child_clip = ig_rect_intersect(parent_clip, lo->rect);
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_node_is_display_hidden(ctx, c)) continue;
        ig_shift_subtree_(ctx, c, dx, dy, child_clip);
    }
}

ig_vec2_t ig_measure_node_(ig_solve_env_t *env, uint32_t idx, float avail_w, float avail_h) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    ig_layout_out_t *lo = &n->layout_out[idx];

    if (ig_env_node_hidden(env, idx)) {
        ig_vec2_t z = { 0.0f, 0.0f };
        return z;
    }

    float    prev_bp_w = env->cur_bp_w;
    ig_bp_t prev_bp   = env->cur_bp;
    env->cur_bp_w = ig_env_scope_w(env, idx);
    env->cur_bp   = (env->cur_bp_w != prev_bp_w)
                  ? ig_breakpoint(&ctx->tokens, env->cur_bp_w)
                  : prev_bp;

    /* O(1) measurement cache hit when clean & inputs match */
    if (lo->measure_valid &&
        !(n->dirty[idx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) &&
        fabsf(lo->cache_avail_w  - avail_w) < 0.25f &&
        fabsf(lo->cache_avail_h  - avail_h) < 0.25f &&
        fabsf(lo->measure_rem_px - env->rem_px) < 0.01f) {
        env->cache_hits++;
        env->cur_bp_w = prev_bp_w;
        env->cur_bp   = prev_bp;
        ig_vec2_t cached = { lo->cache_out_w, lo->cache_out_h };
        return cached;
    }

    const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
    float pt, pr, pb, pl;
    ig_resolve_pad(li, avail_w, avail_h, env->rem_px, &pt, &pr, &pb, &pl);
    float pad_x = pl + pr;
    float pad_y = pt + pb;

    bool has_w = ig_unit_is_definite(li->width_u);
    bool has_h = ig_unit_is_definite(li->height_u);
    float def_w = has_w ? ig_val_resolve(li->width_val, li->width_u, avail_w, env->rem_px, 0.0f) : avail_w;
    float def_h = has_h ? ig_val_resolve(li->height_val, li->height_u, avail_h, env->rem_px, 0.0f) : avail_h;
    if (lx && ig_len_is_definite(lx->min_w)) {
        float mn = ig_len_resolve(lx->min_w, avail_w, env->rem_px, def_w);
        if (def_w < mn) def_w = mn;
    }
    if (lx && ig_len_is_definite(lx->max_w)) {
        float mw = ig_len_resolve(lx->max_w, avail_w, env->rem_px, def_w);
        if (def_w > mw) def_w = mw;
    }
    float inner_avail_w = def_w > pad_x ? (def_w - pad_x) : 0.0f;
    bool  h_definite    = (has_h || li->height_u == (uint8_t)IG_LEN_GROW);
    float inner_avail_h = (h_definite && def_h > pad_y) ? (def_h - pad_y) : 0.0f;

    float out_w = 0.0f, out_h = 0.0f;

    if (n->kind[idx] == IG_NODE_TEXT) {
        ig_node_content_t *cn = ig_node_content_mut_if(ctx, idx);
        bool needs_prewrap = false;
        ig_vec2_t ts = ig_layout_measure_text_node_ex(ctx, idx, inner_avail_w, &needs_prewrap);
        if (cn) {
            cn->needs_prewrap      = needs_prewrap;
            cn->prewrap_valid      = true;
            cn->prewrap_measured_w = inner_avail_w;
            cn->prewrap_rem_px     = env->rem_px;
        }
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
    } else if (has_w && has_h) {
        out_w = def_w;
        out_h = def_h;
    } else if (li->display == (uint8_t)IG_DISPLAY_GRID) {
        if (g_ig_grid_hooks_registered && ctx->grid_measure_fn) {
            ctx->grid_measure_fn(env, idx, inner_avail_w, inner_avail_h, pad_x, pad_y, &out_w, &out_h);
        } else {
            out_w = inner_avail_w + pad_x;
            out_h = pad_y;
        }
    } else {
        /* Flex intrinsic measure */
        uint8_t eff_dir = ig_layout_eff_dir(li, env->cur_bp);
        bool is_row = (eff_dir == (uint8_t)IG_DIR_ROW || eff_dir == (uint8_t)IG_DIR_ROW_REV);
        bool wrap   = (li->flags & IG_LH_WRAP) != 0u;
        float main_gap  = is_row ? ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f)
                                 : ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f);
        float cross_gap = is_row ? ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f)
                                 : ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f);
        float line_main = 0.0f, line_cross = 0.0f;
        float max_main  = 0.0f, tot_cross  = 0.0f;
        uint32_t line_items = 0u, lines_n = 0u;
        float main_limit = is_row ? inner_avail_w : inner_avail_h;

        if (is_row && !wrap && inner_avail_w > 0.0f) {
            /* CSS Flexbox §9.4: solve hypothetical main sizes and re-measure cross height
             * when flex-grow or flex-shrink narrows a row child (so wrapped text height is exact). */
            typedef struct {
                uint32_t idx;
                float    base_w;
                float    final_w;
                float    h;
                float    grow;
                float    shrink;
                float    ml, mr, mt, mb;
            } mrow_item_t;

            uint32_t n_flow = 0u;
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (n->alive[c] && !ig_env_node_hidden(env, c) &&
                    ig_pos_is_in_flow(n->layout_hot[c].pos)) n_flow++;
            }
            mrow_item_t stack_m[32];
            mrow_item_t *mit = stack_m;
            if (n_flow > 32u) {
                mit = (mrow_item_t *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)n_flow * sizeof(mrow_item_t));
            }
            if (mit && n_flow > 0u) {
                uint32_t fi = 0u;
                float sum_base = (n_flow > 1u) ? main_gap * (float)(n_flow - 1u) : 0.0f;
                float grow_sum = 0.0f;
                for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                    if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
                    if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
                    const ig_layout_hot_t *cli = &n->layout_hot[c];
                    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, c);
                    mrow_item_t *it = &mit[fi++];
                    it->idx = c;
                    ig_resolve_margin(clx, inner_avail_w, inner_avail_h, env->rem_px,
                                       &it->mt, &it->mr, &it->mb, &it->ml);
                    ig_vec2_t cs = ig_measure_node_(env, c, inner_avail_w, inner_avail_h);
                    float basis = cs.x;
                    if (clx && ig_len_is_definite(clx->flex_basis)) {
                        basis = ig_len_resolve(clx->flex_basis, inner_avail_w, env->rem_px, basis);
                    } else if (cli->width_u == (uint8_t)IG_LEN_GROW) {
                        basis = 0.0f;
                    }
                    it->base_w  = basis;
                    it->final_w = basis;
                    it->h       = cs.y;
                    it->grow    = cli->flex_grow > 0.0f ? cli->flex_grow
                                : (cli->width_u == (uint8_t)IG_LEN_GROW ? cli->width_val : 0.0f);
                    it->shrink  = cli->flex_shrink;
                    sum_base   += basis + it->ml + it->mr;
                    grow_sum   += it->grow;
                }
                float free_m = inner_avail_w - sum_base;
                bool width_adjusted = false;
                if (free_m > 0.0f && grow_sum > 0.0f) {
                    for (uint32_t k = 0; k < fi; k++) {
                        if (mit[k].grow > 0.0f) {
                            const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, mit[k].idx);
                            float target = mit[k].base_w + free_m * (mit[k].grow / grow_sum);
                            mit[k].final_w = ig_clamp_axis_ext(target, clx, true, inner_avail_w, env->rem_px);
                            width_adjusted = true;
                        }
                    }
                } else if (free_m < 0.0f && !(li->flags & IG_LH_SCROLL_X)) {
                    float shrink_sum = 0.0f;
                    for (uint32_t k = 0; k < fi; k++) {
                        shrink_sum += mit[k].shrink * fmaxf(1.0f, mit[k].base_w);
                    }
                    if (shrink_sum > 0.0f) {
                        float deficit = -free_m;
                        for (uint32_t k = 0; k < fi; k++) {
                            const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, mit[k].idx);
                            float w_sh = mit[k].shrink * fmaxf(1.0f, mit[k].base_w);
                            float target = mit[k].base_w - deficit * (w_sh / shrink_sum);
                            mit[k].final_w = ig_clamp_axis_ext(target, clx, true, inner_avail_w, env->rem_px);
                            width_adjusted = true;
                        }
                    }
                }
                float used_w = (fi > 1u) ? main_gap * (float)(fi - 1u) : 0.0f;
                float bl_max_asc = 0.0f, bl_max_desc = 0.0f;
                bool  bl_any = false;
                for (uint32_t k = 0; k < fi; k++) {
                    if (width_adjusted && mit[k].final_w > 0.5f &&
                        fabsf(mit[k].final_w - inner_avail_w) > 0.5f &&
                        !ig_unit_is_definite(n->layout_hot[mit[k].idx].height_u)) {
                        ig_vec2_t rm = ig_measure_node_(env, mit[k].idx, mit[k].final_w, inner_avail_h);
                        mit[k].h = rm.y;
                    }
                    if (g_ig_baseline_hooks_registered && ctx->baseline_y_fn) {
                        const ig_layout_hot_t *cli = &n->layout_hot[mit[k].idx];
                        ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                                      ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;
                        if (al == IG_ALIGN_BASELINE) {
                            float bly  = ctx->baseline_y_fn(env, mit[k].idx, mit[k].final_w, mit[k].h);
                            float asc  = mit[k].mt + bly;
                            float desc = mit[k].h + mit[k].mb - bly;
                            if (!bl_any || asc  > bl_max_asc)  bl_max_asc  = asc;
                            if (!bl_any || desc > bl_max_desc) bl_max_desc = desc;
                            bl_any = true;
                        }
                    }
                    float cc = mit[k].h + mit[k].mt + mit[k].mb;
                    if (cc > tot_cross) tot_cross = cc;
                    used_w += mit[k].final_w + mit[k].ml + mit[k].mr;
                }
                if (g_ig_baseline_hooks_registered && bl_any && (bl_max_asc + bl_max_desc) > tot_cross) {
                    tot_cross = bl_max_asc + bl_max_desc;
                }
                max_main = used_w;
                if (mit != stack_m) ig_mem_free(&ctx->alloc, mit);
            }
        } else {
            float bl_max_asc = 0.0f, bl_max_desc = 0.0f;
            bool  bl_any = false;
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
                if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
                float mt, mr, mb, ml;
                ig_resolve_margin(ig_node_layout_ext_ro(ctx, c), inner_avail_w, inner_avail_h, env->rem_px, &mt, &mr, &mb, &ml);
                ig_vec2_t cs = ig_measure_node_(env, c, inner_avail_w, inner_avail_h);
                float cm = (is_row ? (cs.x + ml + mr) : (cs.y + mt + mb));
                float cc = (is_row ? (cs.y + mt + mb) : (cs.x + ml + mr));
                const ig_layout_hot_t *cli = &n->layout_hot[c];
                ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                              ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;

                if (wrap && line_items > 0u && main_limit > 0.0f &&
                    (line_main + main_gap + cm) > main_limit + 0.01f) {
                    if (g_ig_baseline_hooks_registered && is_row && bl_any && (bl_max_asc + bl_max_desc) > line_cross) {
                        line_cross = bl_max_asc + bl_max_desc;
                    }
                    if (line_main > max_main) max_main = line_main;
                    tot_cross += line_cross + (lines_n > 0u ? cross_gap : 0.0f);
                    lines_n++;
                    line_main  = cm;
                    line_cross = cc;
                    line_items = 1u;
                    bl_any = false; bl_max_asc = 0.0f; bl_max_desc = 0.0f;
                    if (g_ig_baseline_hooks_registered && is_row && ctx->baseline_y_fn && al == IG_ALIGN_BASELINE) {
                        float bly = ctx->baseline_y_fn(env, c, cs.x, cs.y);
                        bl_max_asc = mt + bly;
                        bl_max_desc = cs.y + mb - bly;
                        bl_any = true;
                    }
                } else {
                    if (line_items > 0u) line_main += main_gap;
                    line_main += cm;
                    if (cc > line_cross) line_cross = cc;
                    if (g_ig_baseline_hooks_registered && is_row && ctx->baseline_y_fn && al == IG_ALIGN_BASELINE) {
                        float bly  = ctx->baseline_y_fn(env, c, cs.x, cs.y);
                        float asc  = mt + bly;
                        float desc = cs.y + mb - bly;
                        if (!bl_any || asc  > bl_max_asc)  bl_max_asc  = asc;
                        if (!bl_any || desc > bl_max_desc) bl_max_desc = desc;
                        bl_any = true;
                    }
                    line_items++;
                }
            }
            if (line_items > 0u) {
                if (g_ig_baseline_hooks_registered && is_row && bl_any && (bl_max_asc + bl_max_desc) > line_cross) {
                    line_cross = bl_max_asc + bl_max_desc;
                }
                if (line_main > max_main) max_main = line_main;
                tot_cross += line_cross + (lines_n > 0u ? cross_gap : 0.0f);
            }
        }
        out_w = (is_row ? max_main : tot_cross) + pad_x;
        out_h = (is_row ? tot_cross : max_main) + pad_y;
    }

    if (has_w) out_w = def_w;
    else if (li->width_u == (uint8_t)IG_LEN_GROW && avail_w > 0.0f) {
        out_w = (li->flags & IG_LH_SCROLL_X) ? avail_w : fmaxf(out_w, avail_w);
    }
    if (has_h) out_h = def_h;
    else if (li->height_u == (uint8_t)IG_LEN_GROW && avail_h > 0.0f) {
        out_h = (li->flags & IG_LH_SCROLL_Y) ? avail_h : fmaxf(out_h, avail_h);
    }

    if (lx && isfinite(lx->aspect_ratio) && lx->aspect_ratio > 0.001f) {
        bool w_known = has_w || (li->width_u == (uint8_t)IG_LEN_GROW && avail_w > 0.0f);
        bool h_known = has_h || (li->height_u == (uint8_t)IG_LEN_GROW && avail_h > 0.0f);
        if (w_known && !h_known) {
            out_w = ig_clamp_axis_ext(out_w, lx, true, avail_w, env->rem_px);
            out_h = out_w / lx->aspect_ratio;
        } else if (h_known && !w_known) {
            out_h = ig_clamp_axis_ext(out_h, lx, false, avail_h, env->rem_px);
            out_w = out_h * lx->aspect_ratio;
        } else if (!w_known && !h_known) {
            if (out_w > 0.5f && out_h <= 0.5f)      out_h = out_w / lx->aspect_ratio;
            else if (out_h > 0.5f && out_w <= 0.5f) out_w = out_h * lx->aspect_ratio;
            else if (avail_w > 0.5f && out_w <= 0.5f && out_h <= 0.5f) {
                out_w = avail_w;
                out_h = out_w / lx->aspect_ratio;
            }
        }
    }

    out_w = ig_clamp_axis_ext(out_w, lx, true,  avail_w, env->rem_px);
    out_h = ig_clamp_axis_ext(out_h, lx, false, avail_h, env->rem_px);

    lo->measure_valid  = true;
    lo->cache_avail_w  = avail_w;
    lo->cache_avail_h  = avail_h;
    lo->measure_rem_px = env->rem_px;
    lo->cache_out_w    = out_w;
    lo->cache_out_h    = out_h;
    env->cur_bp_w = prev_bp_w;
    env->cur_bp   = prev_bp;
    ig_vec2_t res = { out_w, out_h };
    return res;
}

typedef struct {
    uint32_t idx;
    float    base_main;
    float    cross_size;
    float    final_main;
    float    baseline_y;
    float    grow;
    float    shrink;
    float    mt, mr, mb, ml;
    uint32_t line_idx;
} ig_flex_item_t;

typedef struct {
    uint32_t start;
    uint32_t count;
    float    main_sum;
    float    cross_size;
    float    baseline_ascent;
} ig_flex_line_t;

static void ig_layout_flex_children(ig_solve_env_t *env, uint32_t idx,
                                     float x, float y, float w, float h,
                                     ig_rect_t child_clip) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    ig_layout_out_t *lo = &n->layout_out[idx];

    float pt, pr, pb, pl;
    ig_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
    pr += lo->gutter_r;
    pb += lo->gutter_b;
    float inner_w = w > (pl + pr) ? (w - pl - pr) : 0.0f;
    float inner_h = h > (pt + pb) ? (h - pt - pb) : 0.0f;

    uint8_t eff_dir = ig_layout_eff_dir(li, env->cur_bp);
    bool is_row = (eff_dir == (uint8_t)IG_DIR_ROW || eff_dir == (uint8_t)IG_DIR_ROW_REV);
    bool is_rev = (eff_dir == (uint8_t)IG_DIR_ROW_REV || eff_dir == (uint8_t)IG_DIR_COL_REV);
    bool wrap   = (li->flags & IG_LH_WRAP) != 0u;
    bool scr_x  = (li->flags & IG_LH_SCROLL_X) != 0u;
    bool scr_y  = (li->flags & IG_LH_SCROLL_Y) != 0u;
    float main_avail  = is_row ? inner_w : inner_h;
    float cross_avail = is_row ? inner_h : inner_w;
    float main_gap  = is_row ? ig_val_resolve(li->gap_x_val, li->gap_x_u, main_avail, env->rem_px, 0.0f)
                             : ig_val_resolve(li->gap_y_val, li->gap_y_u, main_avail, env->rem_px, 0.0f);
    float cross_gap = is_row ? ig_val_resolve(li->gap_y_val, li->gap_y_u, cross_avail, env->rem_px, 0.0f)
                             : ig_val_resolve(li->gap_x_val, li->gap_x_u, cross_avail, env->rem_px, 0.0f);

    /* Collect flow children */
    uint32_t n_flow = 0u;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c]) continue;
        if (ig_env_node_hidden(env, c)) {
            ig_layout_clear_hidden_rect(ctx, c);
            continue;
        }
        if (ig_pos_is_in_flow(n->layout_hot[c].pos)) n_flow++;
    }

    ig_flex_item_t stack_items[32];
    ig_flex_item_t *items = stack_items;
    if (n_flow > 32u) {
        items = (ig_flex_item_t *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)n_flow * sizeof(ig_flex_item_t));
        if (!items) return;
    }

    uint32_t fi = 0u;
    uint32_t iter = is_rev ? n->last_child[idx] : n->first_child[idx];
    while (iter != IG_INVALID_IDX) {
        uint32_t next = is_rev ? n->prev_sib[iter] : n->next_sib[iter];
        if (n->alive[iter] && !ig_env_node_hidden(env, iter) &&
            ig_pos_is_in_flow(n->layout_hot[iter].pos)) {
            const ig_layout_hot_t *cli = &n->layout_hot[iter];
            const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, iter);
            ig_flex_item_t *it = &items[fi++];
            it->idx = iter;
            ig_resolve_margin(clx, inner_w, inner_h, env->rem_px,
                               &it->mt, &it->mr, &it->mb, &it->ml);
            ig_vec2_t ms = ig_measure_node_(env, iter, inner_w, inner_h);

            float basis = is_row ? ms.x : ms.y;
            if (clx && ig_len_is_definite(clx->flex_basis)) {
                basis = ig_len_resolve(clx->flex_basis, main_avail, env->rem_px, basis);
            } else if ((is_row && cli->width_u == (uint8_t)IG_LEN_GROW) ||
                       (!is_row && cli->height_u == (uint8_t)IG_LEN_GROW)) {
                basis = 0.0f;
            }
            it->base_main  = basis;
            it->final_main = basis;
            it->cross_size = is_row ? ms.y : ms.x;
            it->grow       = cli->flex_grow;
            if (it->grow <= 0.0f) {
                if (is_row && cli->width_u == (uint8_t)IG_LEN_GROW)       it->grow = cli->width_val;
                else if (!is_row && cli->height_u == (uint8_t)IG_LEN_GROW) it->grow = cli->height_val;
            }
            it->shrink     = cli->flex_shrink;
            it->line_idx   = 0u;
        }
        iter = next;
    }

    /* Partition items into flex lines (single line if !wrap, multi-line if wrap) */
    ig_flex_line_t stack_lines[16];
    ig_flex_line_t *lines = stack_lines;
    uint32_t line_cap = 16u, line_count = 0u;

    if (n_flow > 0u) {
        lines[0].start = 0u; lines[0].count = 0u; lines[0].main_sum = 0.0f; lines[0].cross_size = 0.0f;
        line_count = 1u;
        for (uint32_t i = 0; i < n_flow; i++) {
            float m_ext = items[i].base_main + (is_row ? (items[i].ml + items[i].mr) : (items[i].mt + items[i].mb));
            float c_ext = items[i].cross_size + (is_row ? (items[i].mt + items[i].mb) : (items[i].ml + items[i].mr));
            ig_flex_line_t *cur = &lines[line_count - 1u];
            if (wrap && cur->count > 0u && main_avail > 0.0f &&
                (cur->main_sum + main_gap + m_ext) > main_avail + 0.01f) {
                if (line_count >= line_cap) {
                    uint32_t ncap = line_cap * 2u;
                    ig_flex_line_t *nl = (ig_flex_line_t *)ig_mem_realloc(
                        &ctx->alloc, lines == stack_lines ? NULL : lines,
                        (size_t)ncap * sizeof(ig_flex_line_t));
                    if (!nl) break;
                    if (lines == stack_lines) memcpy(nl, stack_lines, sizeof(stack_lines));
                    lines = nl;
                    line_cap = ncap;
                }
                cur = &lines[line_count++];
                cur->start = i; cur->count = 0u; cur->main_sum = 0.0f; cur->cross_size = 0.0f;
            }
            if (cur->count > 0u) cur->main_sum += main_gap;
            cur->main_sum += m_ext;
            if (c_ext > cur->cross_size) cur->cross_size = c_ext;
            items[i].line_idx = line_count - 1u;
            cur->count++;
        }
    }

    /* Resolve grow/shrink per line FIRST, then re-measure cross sizes on rows (CSS Flexbox §9.4) */
    for (uint32_t l = 0; l < line_count; l++) {
        ig_flex_line_t *ln = &lines[l];
        float free_m = main_avail - ln->main_sum;
        bool main_changed = false;

        if (free_m > 0.0f) {
            float grow_sum = 0.0f;
            for (uint32_t k = 0; k < ln->count; k++) grow_sum += items[ln->start + k].grow;
            if (grow_sum > 0.0f) {
                for (uint32_t k = 0; k < ln->count; k++) {
                    ig_flex_item_t *it = &items[ln->start + k];
                    if (it->grow > 0.0f) {
                        const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, it->idx);
                        float target = it->base_main + free_m * (it->grow / grow_sum);
                        it->final_main = ig_clamp_axis_ext(target, clx, is_row, main_avail, env->rem_px);
                        main_changed = true;
                    }
                }
            }
        } else if (free_m < 0.0f && !(is_row ? scr_x : scr_y)) {
            float shrink_sum = 0.0f;
            for (uint32_t k = 0; k < ln->count; k++) {
                shrink_sum += items[ln->start + k].shrink * fmaxf(1.0f, items[ln->start + k].base_main);
            }
            if (shrink_sum > 0.0f) {
                float deficit = -free_m;
                for (uint32_t k = 0; k < ln->count; k++) {
                    ig_flex_item_t *it = &items[ln->start + k];
                    float w_sh = it->shrink * fmaxf(1.0f, it->base_main);
                    float target = it->base_main - deficit * (w_sh / shrink_sum);
                    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, it->idx);
                    it->final_main = ig_clamp_axis_ext(target, clx, is_row, main_avail, env->rem_px);
                    main_changed = true;
                }
            }
        }

        if (is_row && main_changed) {
            float new_cross = 0.0f;
            for (uint32_t k = 0; k < ln->count; k++) {
                ig_flex_item_t *it = &items[ln->start + k];
                if (it->final_main > 0.5f && fabsf(it->final_main - inner_w) > 0.5f &&
                    !ig_unit_is_definite(n->layout_hot[it->idx].height_u)) {
                    ig_vec2_t rm = ig_measure_node_(env, it->idx, it->final_main, inner_h);
                    it->cross_size = rm.y;
                }
                float ce = it->cross_size + it->mt + it->mb;
                if (ce > new_cross) new_cross = ce;
            }
            ln->cross_size = new_cross;
        }

        ln->baseline_ascent = 0.0f;
        if (g_ig_baseline_hooks_registered && is_row && ctx->baseline_y_fn) {
            float max_asc = 0.0f, max_desc = 0.0f;
            bool any_bl = false;
            for (uint32_t k = 0; k < ln->count; k++) {
                ig_flex_item_t *it = &items[ln->start + k];
                const ig_layout_hot_t *cli = &n->layout_hot[it->idx];
                ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                              ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;
                if (al == IG_ALIGN_BASELINE) {
                    it->baseline_y = ctx->baseline_y_fn(env, it->idx, it->final_main, it->cross_size);
                    float asc  = it->mt + it->baseline_y;
                    float desc = it->cross_size + it->mb - it->baseline_y;
                    if (!any_bl || asc  > max_asc)  max_asc  = asc;
                    if (!any_bl || desc > max_desc) max_desc = desc;
                    any_bl = true;
                }
            }
            if (any_bl) {
                ln->baseline_ascent = max_asc;
                if (max_asc + max_desc > ln->cross_size) {
                    ln->cross_size = max_asc + max_desc;
                }
            }
        }
    }

    /* Single-line cross sizing: match cross_avail, and in non-scroll_x columns never inflate above cross_avail */
    if (line_count == 1u && !wrap) {
        bool has_cross = is_row ? (ig_unit_is_definite(li->height_u) || li->height_u == (uint8_t)IG_LEN_GROW || cross_avail > 0.0f)
                                : (ig_unit_is_definite(li->width_u)  || li->width_u  == (uint8_t)IG_LEN_GROW || cross_avail > 0.0f);
        if (!is_row && !scr_x && cross_avail > 0.0f) {
            lines[0].cross_size = cross_avail;
        } else if (has_cross && cross_avail > lines[0].cross_size) {
            lines[0].cross_size = cross_avail;
        }
    }

    float tot_lines_cross = 0.0f;
    for (uint32_t l = 0; l < line_count; l++) {
        tot_lines_cross += lines[l].cross_size + (l > 0u ? cross_gap : 0.0f);
    }

    float cross_cursor = 0.0f;
    float line_extra_gap = cross_gap;
    if (line_count > 1u && cross_avail > tot_lines_cross) {
        float free_c = cross_avail - tot_lines_cross;
        switch (li->align_content) {
            case IG_CENTER:        cross_cursor = free_c * 0.5f; break;
            case IG_END:           cross_cursor = free_c; break;
            case IG_SPACE_BETWEEN: line_extra_gap = cross_gap + free_c / (float)(line_count - 1u); break;
            case IG_SPACE_AROUND:  line_extra_gap = cross_gap + free_c / (float)line_count; cross_cursor = (free_c / (float)line_count) * 0.5f; break;
            case IG_SPACE_EVENLY:  line_extra_gap = cross_gap + free_c / (float)(line_count + 1u); cross_cursor = free_c / (float)(line_count + 1u); break;
            default: break;
        }
    }

    float max_content_x = pl;
    float max_content_y = pt;

    for (uint32_t l = 0; l < line_count; l++) {
        ig_flex_line_t *ln = &lines[l];
        float used = ln->count > 1u ? main_gap * (float)(ln->count - 1u) : 0.0f;
        for (uint32_t k = 0; k < ln->count; k++) {
            ig_flex_item_t *it = &items[ln->start + k];
            used += it->final_main + (is_row ? (it->ml + it->mr) : (it->mt + it->mb));
        }
        float free_m = main_avail - used;

        float main_cursor = 0.0f;
        float item_gap    = main_gap;
        if (free_m > 0.0f) {
            switch (li->justify) {
                case IG_CENTER:        main_cursor = free_m * 0.5f; break;
                case IG_END:           main_cursor = free_m; break;
                case IG_SPACE_BETWEEN: if (ln->count > 1u) item_gap = main_gap + free_m / (float)(ln->count - 1u); break;
                case IG_SPACE_AROUND:  if (ln->count > 0u) { float s = free_m / (float)ln->count; item_gap = main_gap + s; main_cursor = s * 0.5f; } break;
                case IG_SPACE_EVENLY:  if (ln->count > 0u) { float s = free_m / (float)(ln->count + 1u); item_gap = main_gap + s; main_cursor = s; } break;
                default: break;
            }
        }

        for (uint32_t k = 0; k < ln->count; k++) {
            ig_flex_item_t *it = &items[ln->start + k];
            const ig_layout_hot_t *cli = &n->layout_hot[it->idx];
            ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                           ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;

            float m_lead  = is_row ? it->ml : it->mt;
            float m_trail = is_row ? it->mr : it->mb;
            float c_lead  = is_row ? it->mt : it->ml;
            float c_trail = is_row ? it->mb : it->mr;

            float c_size = it->cross_size;
            const ig_layout_ext_t *clx_ar = ig_node_layout_ext_ro(ctx, it->idx);
            bool has_ar = (clx_ar && isfinite(clx_ar->aspect_ratio) && clx_ar->aspect_ratio > 0.001f);
            bool cross_def = is_row
                           ? (ig_unit_is_definite(cli->height_u) || (has_ar && ig_unit_is_definite(cli->width_u)))
                           : (ig_unit_is_definite(cli->width_u)  || (has_ar && ig_unit_is_definite(cli->height_u)));
            if (al == IG_STRETCH && !cross_def) {
                float stretch_t = ln->cross_size - c_lead - c_trail;
                if (stretch_t > 0.0f) {
                    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, it->idx);
                    c_size = ig_clamp_axis_ext(stretch_t, clx, !is_row, ln->cross_size, env->rem_px);
                }
            } else if (!is_row && !scr_x && !cross_def && cross_avail > 0.0f) {
                float max_c = cross_avail > (c_lead + c_trail) ? (cross_avail - c_lead - c_trail) : 0.0f;
                if (c_size > max_c) {
                    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, it->idx);
                    c_size = ig_clamp_axis_ext(max_c, clx, true, cross_avail, env->rem_px);
                }
            }

            float c_off = c_lead;
            float rem_c = ln->cross_size - (c_size + c_lead + c_trail);
            if (g_ig_baseline_hooks_registered && is_row && ctx->baseline_y_fn && al == IG_ALIGN_BASELINE) c_off = ln->baseline_ascent - it->baseline_y;
            else if (al == IG_CENTER)                                    c_off += rem_c * 0.5f;
            else if (al == IG_END)                                       c_off += rem_c;

            float cx = is_row ? (x + pl + main_cursor + m_lead - lo->scroll_x)
                              : (x + pl + cross_cursor + c_off - lo->scroll_x);
            float cy = is_row ? (y + pt + cross_cursor + c_off - lo->scroll_y)
                              : (y + pt + main_cursor + m_lead - lo->scroll_y);
            float cw = is_row ? it->final_main : c_size;
            float ch = is_row ? c_size : it->final_main;

            ig_layout_node_(env, it->idx, cx, cy, cw, ch, child_clip);

            uint8_t cflags = n->layout_hot[it->idx].flags;
            float ext_w = (scr_x && !(cflags & (IG_LH_SCROLL_X | IG_LH_CLIP_OVERFLOW)))
                        ? fmaxf(cw, n->layout_out[it->idx].content_w) : cw;
            float ext_h = (scr_y && !(cflags & (IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)))
                        ? fmaxf(ch, n->layout_out[it->idx].content_h) : ch;
            float right_rel  = (cx + lo->scroll_x - x) + ext_w + it->mr;
            float bottom_rel = (cy + lo->scroll_y - y) + ext_h + it->mb;
            if (right_rel  > max_content_x) max_content_x = right_rel;
            if (bottom_rel > max_content_y) max_content_y = bottom_rel;

            main_cursor += m_lead + it->final_main + m_trail + item_gap;
        }
        cross_cursor += ln->cross_size + line_extra_gap;
    }

    lo->content_w = max_content_x + pr;
    lo->content_h = max_content_y + pb;

    if (items != stack_items) ig_mem_free(&ctx->alloc, items);
    if (lines != stack_lines) ig_mem_free(&ctx->alloc, lines);
}


static void ig_abs_axis_measure(ig_len_t a, ig_len_t b, uint8_t u, float parent_sz, float rem_px,
                                float *out_a, float *out_b, bool *out_has_a, bool *out_has_b,
                                bool *out_stretch, float *out_avail) {
    bool ha = (ig_len_unit(a) != IG_LEN_AUTO);
    bool hb = (ig_len_unit(b) != IG_LEN_AUTO);
    float ap = ha ? ig_len_resolve(a, parent_sz, rem_px, 0.0f) : 0.0f;
    float bp = hb ? ig_len_resolve(b, parent_sz, rem_px, 0.0f) : 0.0f;
    bool st = (ha && hb && !ig_unit_is_definite(u));
    *out_a = ap; *out_b = bp; *out_has_a = ha; *out_has_b = hb; *out_stretch = st;
    *out_avail = st ? fmaxf(0.0f, parent_sz - ap - bp) : parent_sz;
}

static float ig_abs_axis_size(bool stretch, float meas_avail, float val, uint8_t u,
                              float meas_sz, float parent_sz, const ig_layout_ext_t *clx,
                              bool is_x, float rem_px) {
    if (stretch) return ig_clamp_axis_ext(meas_avail, clx, is_x, parent_sz, rem_px);
    return ig_unit_is_definite(u) ? ig_val_resolve(val, u, parent_sz, rem_px, meas_sz) : meas_sz;
}

static void ig_layout_abs_child(ig_solve_env_t *env, uint32_t idx, uint32_t c,
                                float x, float y, float w, float h,
                                ig_rect_t clip, ig_rect_t child_clip) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li  = &n->layout_hot[idx];
    ig_layout_out_t       *lo  = &n->layout_out[idx];
    const ig_layout_hot_t *cli = &n->layout_hot[c];
    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, c);
    ig_len_t l_in = clx ? clx->inset.left   : ig_auto();
    ig_len_t r_in = clx ? clx->inset.right  : ig_auto();
    ig_len_t t_in = clx ? clx->inset.top    : ig_auto();
    ig_len_t b_in = clx ? clx->inset.bottom : ig_auto();
    float l_px, r_px, t_px, b_px, meas_aw, meas_ah;
    bool has_l, has_r, has_t, has_b, stretch_w, stretch_h;
    ig_abs_axis_measure(l_in, r_in, cli->width_u,  w, env->rem_px, &l_px, &r_px, &has_l, &has_r, &stretch_w, &meas_aw);
    ig_abs_axis_measure(t_in, b_in, cli->height_u, h, env->rem_px, &t_px, &b_px, &has_t, &has_b, &stretch_h, &meas_ah);
    ig_vec2_t cs = ig_measure_node_(env, c, meas_aw, meas_ah);
    float cw = ig_abs_axis_size(stretch_w, meas_aw, cli->width_val,  cli->width_u,  cs.x, w, clx, true,  env->rem_px);
    float ch = ig_abs_axis_size(stretch_h, meas_ah, cli->height_val, cli->height_u, cs.y, h, clx, false, env->rem_px);
    if (clx && isfinite(clx->aspect_ratio) && clx->aspect_ratio > 0.001f) {
        if (stretch_w && !stretch_h && !ig_unit_is_definite(cli->height_u)) {
            ch = ig_clamp_axis_ext(cw / clx->aspect_ratio, clx, false, h, env->rem_px);
        } else if (stretch_h && !stretch_w && !ig_unit_is_definite(cli->width_u)) {
            cw = ig_clamp_axis_ext(ch * clx->aspect_ratio, clx, true, w, env->rem_px);
        }
    }
    float ix = has_l ? l_px : (has_r ? (w - r_px - cw) : (clx ? ig_len_resolve(clx->inset_x, w, env->rem_px, 0.0f) : 0.0f));
    float iy = has_t ? t_px : (has_b ? (h - b_px - ch) : (clx ? ig_len_resolve(clx->inset_y, h, env->rem_px, 0.0f) : 0.0f));
    bool is_portal_root = (li->flags & IG_LH_PORTAL_ROOT) != 0u;
    ig_rect_t abs_clip = is_portal_root ? ig_rect_intersect(clip, lo->rect) : child_clip;
    float abs_x = is_portal_root ? (x + ix) : (x + ix - lo->scroll_x);
    float abs_y = is_portal_root ? (y + iy) : (y + iy - lo->scroll_y);
    ig_layout_node_(env, c, abs_x, abs_y, cw, ch, abs_clip);
    if (!is_portal_root) {
        float abs_r = ix + fmaxf(cw, n->layout_out[c].content_w);
        float abs_b = iy + fmaxf(ch, n->layout_out[c].content_h);
        if (abs_r > lo->content_w) lo->content_w = abs_r;
        if (abs_b > lo->content_h) lo->content_h = abs_b;
    }
}

void ig_layout_node_(ig_solve_env_t *env, uint32_t idx, float x, float y,
                            float w, float h, ig_rect_t clip) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    ig_layout_out_t *lo = &n->layout_out[idx];

    if (ig_env_node_hidden(env, idx)) {
        ig_layout_clear_hidden_rect(ctx, idx);
        return;
    }

    /* Incremental dirty-subtree skip: if clean & same size & same placement rem_px, skip or shift O(k)! */
    if (!(n->dirty[idx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) &&
        lo->place_valid &&
        fabsf(lo->rect.w - w) < 0.25f &&
        fabsf(lo->rect.h - h) < 0.25f &&
        fabsf(lo->place_rem_px - env->rem_px) < 0.01f) {
        env->cache_hits++;
        float dx = x - lo->rect.x;
        float dy = y - lo->rect.y;
        if (fabsf(dx) > 0.01f || fabsf(dy) > 0.01f ||
            fabsf(lo->clip_rect.x - clip.x) > 0.01f || fabsf(lo->clip_rect.y - clip.y) > 0.01f ||
            fabsf(lo->clip_rect.w - clip.w) > 0.01f || fabsf(lo->clip_rect.h - clip.h) > 0.01f) {
            ig_shift_subtree_(ctx, idx, dx, dy, clip);
        }
        return;
    }

    float    prev_bp_w = env->cur_bp_w;
    ig_bp_t prev_bp   = env->cur_bp;
    env->cur_bp_w = ig_env_scope_w(env, idx);
    env->cur_bp   = (env->cur_bp_w != prev_bp_w)
                  ? ig_breakpoint(&ctx->tokens, env->cur_bp_w)
                  : prev_bp;

    env->visits++;
    lo->rect.x    = x;
    lo->rect.y    = y;
    lo->rect.w    = w;
    lo->rect.h    = h;
    lo->clip_rect = clip;

    ig_rect_t child_clip = clip;
    bool scr_x = (li->flags & IG_LH_SCROLL_X) != 0u;
    bool scr_y = (li->flags & IG_LH_SCROLL_Y) != 0u;
    if (scr_x || scr_y || (li->flags & IG_LH_CLIP_OVERFLOW)) {
        child_clip = ig_rect_intersect(clip, lo->rect);
    }

    /* Clamp scroll before positioning children */
    if (!scr_x) lo->scroll_x = 0.0f;
    if (!scr_y) lo->scroll_y = 0.0f;
    lo->gutter_r = 0.0f;
    lo->gutter_b = 0.0f;

    if (n->first_child[idx] != IG_INVALID_IDX) {
        if (li->display == IG_DISPLAY_GRID) {
            if (g_ig_grid_hooks_registered && ctx->grid_layout_fn) ctx->grid_layout_fn(env, idx, x, y, w, h, child_clip);
        } else {
            ig_layout_flex_children(env, idx, x, y, w, h, child_clip);
        }

        /* Automatic scrollbar gutter reservation when overflowing (bounded <= 2 passes) */
        if ((li->flags & IG_LH_AUTO_GUTTER) && (scr_y || scr_x)) {
            float pt, pr, pb, pl;
            ig_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
            float gutter = fmaxf(14.0f, 0.95f * env->rem_px);
            for (int gp = 0; gp < 2; gp++) {
                float want_r = (scr_y && lo->content_h > h + 1.0f && pr < gutter) ? (gutter - pr) : 0.0f;
                float want_b = (scr_x && lo->content_w > w + 1.0f && pb < gutter) ? (gutter - pb) : 0.0f;
                if (want_r <= lo->gutter_r + 0.25f && want_b <= lo->gutter_b + 0.25f) break;
                if (want_r > lo->gutter_r) lo->gutter_r = want_r;
                if (want_b > lo->gutter_b) lo->gutter_b = want_b;
                if (li->display == IG_DISPLAY_GRID) {
                    if (g_ig_grid_hooks_registered && ctx->grid_layout_fn) ctx->grid_layout_fn(env, idx, x, y, w, h, child_clip);
                } else {
                    ig_layout_flex_children(env, idx, x, y, w, h, child_clip);
                }
            }
        }

        /* Clamp scroll after content size is known and shift already-placed flow children */
        float max_sx = lo->content_w > w ? (lo->content_w - w) : 0.0f;
        float max_sy = lo->content_h > h ? (lo->content_h - h) : 0.0f;
        float prev_sx = lo->scroll_x;
        float prev_sy = lo->scroll_y;
        if (lo->scroll_x > max_sx) lo->scroll_x = max_sx;
        if (lo->scroll_y > max_sy) lo->scroll_y = max_sy;
        if (lo->scroll_x < 0.0f)   lo->scroll_x = 0.0f;
        if (lo->scroll_y < 0.0f)   lo->scroll_y = 0.0f;
        if (!lo->scroll_anim_active) {
            lo->scroll_target_x = lo->scroll_x;
            lo->scroll_target_y = lo->scroll_y;
        }
        float clamp_dx = prev_sx - lo->scroll_x;
        float clamp_dy = prev_sy - lo->scroll_y;
        if (fabsf(clamp_dx) > 1e-4f || fabsf(clamp_dy) > 1e-4f) {
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
                if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
                ig_shift_subtree_(ctx, c, clamp_dx, clamp_dy, child_clip);
            }
        }

        /* Position out-of-flow ABSOLUTE children and queue ANCHORED children */
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (!n->alive[c]) continue;
            if (ig_env_node_hidden(env, c)) {
                ig_layout_clear_hidden_rect(ctx, c);
                continue;
            }
            if (n->layout_hot[c].pos == (uint8_t)IG_POS_ABSOLUTE) {
                ig_layout_abs_child(env, idx, c, x, y, w, h, clip, child_clip);
            } else if (n->layout_hot[c].pos == (uint8_t)IG_POS_ANCHORED) {
                ig_env_record_anchored(env, c);
            }
        }
    } else {
        lo->content_w = w;
        lo->content_h = h;
    }

    if (n->kind[idx] == IG_NODE_TEXT) {
        ig_node_content_t *cn = ig_node_content_mut_if(ctx, idx);
        if (cn) {
            if (cn->overflow == IG_TEXT_ELLIPSIS) {
                cn->is_truncated = ig_text_node_is_truncated(ctx, idx);
            }
            if (cn->wrap) {
                float pt, pr, pb, pl;
                ig_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
                float box_w = w > (pl + pr) ? (w - pl - pr) : 0.0f;
                if (box_w <= 0.5f) {
                    cn->needs_prewrap      = false;
                    cn->prewrap_valid      = true;
                    cn->prewrap_measured_w = box_w;
                    cn->prewrap_rem_px     = env->rem_px;
                } else if (!cn->prewrap_valid ||
                           fabsf(cn->prewrap_measured_w - box_w) > 0.25f ||
                           fabsf(cn->prewrap_rem_px - env->rem_px) >= 0.01f) {
                    bool needs_prewrap = false;
                    (void)ig_layout_measure_text_node_ex(ctx, idx, box_w, &needs_prewrap);
                    cn->needs_prewrap      = needs_prewrap;
                    cn->prewrap_valid      = true;
                    cn->prewrap_measured_w = box_w;
                    cn->prewrap_rem_px     = env->rem_px;
                }
            } else {
                cn->needs_prewrap      = false;
                cn->prewrap_valid      = true;
                cn->prewrap_measured_w = w;
                cn->prewrap_rem_px     = env->rem_px;
            }
        }
    }

    lo->place_valid  = true;
    lo->place_rem_px = env->rem_px;
    n->dirty[idx] &= (uint8_t)~(IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE);
    env->cur_bp_w = prev_bp_w;
    env->cur_bp   = prev_bp;
}
