#include "ig_layout_internal.h"

#include <ctype.h>

/* ==================== CSS Grid Track String Parser ==================== */

static const char *ig_skip_ws(const char *p) {
    while (*p && isspace((unsigned char)*p)) p++;
    return p;
}

static bool ig_parse_float_unit(const char **pp, ig_track_kind_t *out_kind, float *out_val) {
    const char *p = ig_skip_ws(*pp);
    if (strncmp(p, "auto", 4) == 0 && !isalnum((unsigned char)p[4])) {
        *out_kind = IG_TRACK_AUTO;
        *out_val  = 0.0f;
        *pp = p + 4;
        return true;
    }
    bool neg = false;
    if (*p == '-') { neg = true; p++; }
    else if (*p == '+') { p++; }
    if (!isdigit((unsigned char)*p) && *p != '.') return false;

    float v = 0.0f;
    while (isdigit((unsigned char)*p)) { v = v * 10.0f + (float)(*p - '0'); p++; }
    if (*p == '.') {
        p++;
        float frac = 0.1f;
        while (isdigit((unsigned char)*p)) { v += (float)(*p - '0') * frac; frac *= 0.1f; p++; }
    }
    if (neg) v = -v;

    if (strncmp(p, "rem", 3) == 0) {
        *out_kind = IG_TRACK_REM; p += 3;
    } else if (strncmp(p, "px", 2) == 0) {
        *out_kind = IG_TRACK_PX; p += 2;
    } else if (strncmp(p, "fr", 2) == 0) {
        *out_kind = IG_TRACK_FR; p += 2;
    } else if (*p == '%') {
        *out_kind = IG_TRACK_PCT; p += 1;
    } else {
        *out_kind = IG_TRACK_PX;
    }
    *out_val = v;
    *pp = p;
    return true;
}

static bool ig_parse_single_track(const char **pp, ig_grid_track_t *out) {
    const char *p = ig_skip_ws(*pp);
    memset(out, 0, sizeof(*out));
    if (strncmp(p, "minmax(", 7) == 0) {
        p += 7;
        ig_track_kind_t k1, k2;
        float v1, v2;
        if (!ig_parse_float_unit(&p, &k1, &v1)) return false;
        p = ig_skip_ws(p);
        if (*p == ',') p++;
        if (!ig_parse_float_unit(&p, &k2, &v2)) return false;
        p = ig_skip_ws(p);
        if (*p == ')') p++;
        out->kind     = IG_TRACK_MINMAX;
        out->min_kind = k1;
        out->min_val  = v1;
        out->max_kind = k2;
        out->max_val  = v2;
        *pp = p;
        return true;
    }
    ig_track_kind_t k;
    float v;
    if (!ig_parse_float_unit(&p, &k, &v)) return false;
    out->kind = k;
    out->val  = v;
    *pp = p;
    return true;
}

bool ig_grid_parse_tracks(const char *spec, ig_grid_track_t *out_tracks, uint8_t *out_count,
                           bool *out_auto_fit, ig_grid_track_t *out_auto_fit_track) {
    if (out_count) *out_count = 0u;
    if (out_auto_fit) *out_auto_fit = false;
    if (!spec || !*spec) return false;

    const char *p = spec;
    uint8_t cnt = 0u;
    while (*(p = ig_skip_ws(p))) {
        if (strncmp(p, "repeat(", 7) == 0) {
            p = ig_skip_ws(p + 7);
            if (strncmp(p, "auto-fit", 8) == 0 || strncmp(p, "auto-fill", 9) == 0) {
                p += (p[5] == 'f' && p[6] == 'i' && p[7] == 't') ? 8 : 9;
                p = ig_skip_ws(p);
                if (*p == ',') p++;
                ig_grid_track_t tr;
                if (!ig_parse_single_track(&p, &tr)) return false;
                p = ig_skip_ws(p);
                if (*p == ')') p++;
                if (out_auto_fit) *out_auto_fit = true;
                if (out_auto_fit_track) *out_auto_fit_track = tr;
                return true;
            } else {
                int reps = 0;
                while (isdigit((unsigned char)*p)) { reps = reps * 10 + (*p - '0'); p++; }
                p = ig_skip_ws(p);
                if (*p == ',') p++;
                ig_grid_track_t tr;
                if (!ig_parse_single_track(&p, &tr)) return false;
                p = ig_skip_ws(p);
                if (*p == ')') p++;
                for (int r = 0; r < reps && cnt < IG_GRID_MAX_TRACKS; r++) {
                    if (out_tracks) out_tracks[cnt] = tr;
                    cnt++;
                }
            }
        } else {
            ig_grid_track_t tr;
            if (!ig_parse_single_track(&p, &tr)) break;
            if (cnt < IG_GRID_MAX_TRACKS) {
                if (out_tracks) out_tracks[cnt] = tr;
                cnt++;
            }
        }
    }
    if (out_count) *out_count = cnt;
    return cnt > 0u;
}

static float ig_track_min_px(ig_grid_track_t tr, float avail, float rem_px) {
    switch (tr.kind) {
        case IG_TRACK_PX:     return tr.val;
        case IG_TRACK_REM:    return tr.val * rem_px;
        case IG_TRACK_PCT:    return avail * (tr.val * 0.01f);
        case IG_TRACK_MINMAX: {
            if (tr.min_kind == IG_TRACK_PX)  return tr.min_val;
            if (tr.min_kind == IG_TRACK_REM) return tr.min_val * rem_px;
            if (tr.min_kind == IG_TRACK_PCT) return avail * (tr.min_val * 0.01f);
            return 0.0f;
        }
        case IG_TRACK_FR:
        case IG_TRACK_AUTO:
        default:               return 0.0f;
    }
}

static void ig_solve_grid_tracks(const ig_grid_track_t *tracks, uint32_t count,
                                  float avail_inner, float gap, float rem_px,
                                  float *out_sizes) {
    if (count == 0u) return;
    if (count > IG_GRID_MAX_TRACKS) count = IG_GRID_MAX_TRACKS;
    float total_gap = count > 1u ? gap * (float)(count - 1u) : 0.0f;
    float space = avail_inner > total_gap ? (avail_inner - total_gap) : 0.0f;

    bool  frozen[IG_GRID_MAX_TRACKS];
    float flex_w[IG_GRID_MAX_TRACKS];
    float min_sz[IG_GRID_MAX_TRACKS];
    float fixed_sum = 0.0f;
    float fr_sum    = 0.0f;

    for (uint32_t i = 0; i < count; i++) {
        ig_grid_track_t tr = tracks[i];
        frozen[i] = true;
        flex_w[i] = 0.0f;
        min_sz[i] = 0.0f;
        switch (tr.kind) {
            case IG_TRACK_PX:
                out_sizes[i] = tr.val;
                fixed_sum += out_sizes[i];
                break;
            case IG_TRACK_REM:
                out_sizes[i] = tr.val * rem_px;
                fixed_sum += out_sizes[i];
                break;
            case IG_TRACK_PCT:
                out_sizes[i] = space * (tr.val * 0.01f);
                fixed_sum += out_sizes[i];
                break;
            case IG_TRACK_FR:
                frozen[i]    = false;
                flex_w[i]    = tr.val > 0.0f ? tr.val : 1.0f;
                out_sizes[i] = 0.0f;
                fr_sum      += flex_w[i];
                break;
            case IG_TRACK_MINMAX: {
                float mn = ig_track_min_px(tr, space, rem_px);
                min_sz[i]    = mn;
                out_sizes[i] = mn;
                if (tr.max_kind == IG_TRACK_FR) {
                    frozen[i] = false;
                    flex_w[i] = tr.max_val > 0.0f ? tr.max_val : 1.0f;
                    fr_sum   += flex_w[i];
                } else {
                    float mx = (tr.max_kind == IG_TRACK_PX)  ? tr.max_val
                             : (tr.max_kind == IG_TRACK_REM) ? tr.max_val * rem_px
                             : (tr.max_kind == IG_TRACK_PCT) ? space * (tr.max_val * 0.01f)
                             : mn;
                    out_sizes[i] = fmaxf(mn, mx);
                    fixed_sum += out_sizes[i];
                }
                break;
            }
            case IG_TRACK_AUTO:
            default:
                frozen[i]    = false;
                flex_w[i]    = 1.0f;
                out_sizes[i] = 0.0f;
                fr_sum      += 1.0f;
                break;
        }
    }

    /* Iterative track freezing (CSS Grid §12.7): freeze any minmax(min, fr) track whose
     * proportional share < min and re-solve remaining space across remaining flex tracks. */
    for (uint32_t iter = 0; iter < count && fr_sum > 0.0f; iter++) {
        float rem_space = space > fixed_sum ? (space - fixed_sum) : 0.0f;
        float unit = rem_space / fr_sum;
        bool froze_any = false;
        for (uint32_t i = 0; i < count; i++) {
            if (frozen[i]) continue;
            float share = unit * flex_w[i];
            if (share + 1e-4f < min_sz[i]) {
                out_sizes[i] = min_sz[i];
                frozen[i]    = true;
                fixed_sum   += min_sz[i];
                fr_sum      -= flex_w[i];
                froze_any    = true;
            }
        }
        if (!froze_any) break;
    }

    float rem_space = space > fixed_sum ? (space - fixed_sum) : 0.0f;
    float unit = fr_sum > 0.0f ? (rem_space / fr_sum) : 0.0f;
    for (uint32_t i = 0; i < count; i++) {
        if (!frozen[i]) out_sizes[i] = unit * flex_w[i];
    }
}

static void ig_grid_measure_cb_(void *env_ptr, uint32_t idx, float inner_avail_w, float inner_avail_h,
                                float pad_x, float pad_y, float *out_w_p, float *out_h_p) {
    ig_solve_env_t *env = (ig_solve_env_t *)env_ptr;
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    float out_w = 0.0f, out_h = 0.0f;
        const ig_grid_data_t *gd = ig_node_grid_ro(ctx, idx);
        ig_grid_track_t eff_cols[IG_GRID_MAX_TRACKS];
        uint32_t ncol = 1u;
        float gx = ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f);
        float gy = ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f);
        if (gd && gd->grid_auto_fit) {
            uint32_t g_items = 0u;
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (n->alive[c] && !ig_env_node_hidden(env, c) &&
                    ig_pos_is_in_flow(n->layout_hot[c].pos)) g_items++;
            }
            float mn = fmaxf(1.0f, ig_track_min_px(gd->grid_auto_fit_track, inner_avail_w, env->rem_px));
            float raw_cols = floorf((inner_avail_w + gx) / fmaxf(1.0f, mn + gx));
            ncol = (isfinite(raw_cols) && raw_cols >= 1.0f) ? (uint32_t)fminf(raw_cols, (float)IG_GRID_MAX_TRACKS) : 1u;
            if (g_items > 0u && ncol > g_items) ncol = g_items;
            if (ncol < 1u) ncol = 1u;
            if (ncol > IG_GRID_MAX_TRACKS) ncol = IG_GRID_MAX_TRACKS;
            if (ncol == 1u && mn > inner_avail_w && inner_avail_w > 0.0f) {
                memset(&eff_cols[0], 0, sizeof(eff_cols[0]));
                eff_cols[0].kind = IG_TRACK_FR;
                eff_cols[0].val  = 1.0f;
            } else {
                for (uint32_t c = 0; c < ncol; c++) eff_cols[c] = gd->grid_auto_fit_track;
            }
        } else if (gd && gd->grid_col_count > 0u) {
            ncol = gd->grid_col_count;
            memcpy(eff_cols, gd->grid_cols, (size_t)ncol * sizeof(ig_grid_track_t));
        } else {
            eff_cols[0].kind = IG_TRACK_FR; eff_cols[0].val = 1.0f;
        }
        float col_w[IG_GRID_MAX_TRACKS];
        ig_solve_grid_tracks(eff_cols, ncol, inner_avail_w, gx, env->rem_px, col_w);

        float row_h = 0.0f, tot_h = 0.0f;
        uint32_t col_i = 0u, rows_n = 0u;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
            if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
            uint32_t span = n->layout_hot[c].grid_col_span > 1u ? n->layout_hot[c].grid_col_span : 1u;
            if (col_i + span > ncol && col_i > 0u) {
                tot_h += row_h + (rows_n > 0u ? gy : 0.0f);
                rows_n++;
                row_h = 0.0f;
                col_i = 0u;
            }
            float cw = 0.0f;
            for (uint32_t s = 0; s < span && (col_i + s) < ncol; s++) {
                cw += col_w[col_i + s] + (s > 0u ? gx : 0.0f);
            }
            ig_vec2_t cs = ig_measure_node_(env, c, cw, inner_avail_h);
            if (cs.y > row_h) row_h = cs.y;
            col_i += span;
            if (col_i >= ncol) {
                tot_h += row_h + (rows_n > 0u ? gy : 0.0f);
                rows_n++;
                row_h = 0.0f;
                col_i = 0u;
            }
        }
        if (col_i > 0u) tot_h += row_h + (rows_n > 0u ? gy : 0.0f);
        out_w = inner_avail_w + pad_x;
        out_h = tot_h + pad_y;
    *out_w_p = out_w;
    *out_h_p = out_h;
}

static void ig_grid_layout_cb_(void *env_ptr, uint32_t idx, float x, float y, float w, float h,
                               ig_rect_t child_clip) {
    ig_solve_env_t *env = (ig_solve_env_t *)env_ptr;
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    const ig_grid_data_t  *gd = ig_node_grid_ro(ctx, idx);
    ig_layout_out_t *lo = &n->layout_out[idx];

    float pt, pr, pb, pl;
    ig_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
    pr += lo->gutter_r;
    pb += lo->gutter_b;
    float inner_w = w > (pl + pr) ? (w - pl - pr) : 0.0f;
    float inner_h = h > (pt + pb) ? (h - pt - pb) : 0.0f;
    float gx = ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_w, env->rem_px, 0.0f);
    float gy = ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_h, env->rem_px, 0.0f);

    ig_grid_track_t eff_cols[IG_GRID_MAX_TRACKS];
    uint32_t ncol = 1u;
    if (gd && gd->grid_auto_fit) {
        uint32_t g_items = 0u;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (n->alive[c] && !ig_env_node_hidden(env, c) &&
                ig_pos_is_in_flow(n->layout_hot[c].pos)) g_items++;
        }
        float mn = fmaxf(1.0f, ig_track_min_px(gd->grid_auto_fit_track, inner_w, env->rem_px));
        float raw_cols = floorf((inner_w + gx) / fmaxf(1.0f, mn + gx));
        ncol = (isfinite(raw_cols) && raw_cols >= 1.0f) ? (uint32_t)fminf(raw_cols, (float)IG_GRID_MAX_TRACKS) : 1u;
        if (g_items > 0u && ncol > g_items) ncol = g_items;
        if (ncol < 1u) ncol = 1u;
        if (ncol > IG_GRID_MAX_TRACKS) ncol = IG_GRID_MAX_TRACKS;
        if (ncol == 1u && mn > inner_w && inner_w > 0.0f) {
            memset(&eff_cols[0], 0, sizeof(eff_cols[0]));
            eff_cols[0].kind = IG_TRACK_FR;
            eff_cols[0].val  = 1.0f;
        } else {
            for (uint32_t c = 0; c < ncol; c++) eff_cols[c] = gd->grid_auto_fit_track;
        }
    } else if (gd && gd->grid_col_count > 0u) {
        ncol = gd->grid_col_count;
        memcpy(eff_cols, gd->grid_cols, (size_t)ncol * sizeof(ig_grid_track_t));
    } else {
        eff_cols[0].kind = IG_TRACK_FR; eff_cols[0].val = 1.0f;
    }

    float col_w[IG_GRID_MAX_TRACKS];
    float col_x[IG_GRID_MAX_TRACKS];
    ig_solve_grid_tracks(eff_cols, ncol, inner_w, gx, env->rem_px, col_w);
    float cx_acc = 0.0f;
    for (uint32_t c = 0; c < ncol; c++) {
        col_x[c] = cx_acc;
        cx_acc += col_w[c] + gx;
    }

    typedef struct {
        uint32_t idx;
        uint32_t col;
        uint32_t row;
        uint32_t cspan;
        uint32_t rspan;
        float    cell_w;
        float    meas_h;
    } grid_cell_t;

    uint32_t n_flow = 0u;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c]) continue;
        if (ig_env_node_hidden(env, c)) {
            ig_layout_clear_hidden_rect(ctx, c);
            continue;
        }
        if (ig_pos_is_in_flow(n->layout_hot[c].pos)) n_flow++;
    }
    if (n_flow == 0u) {
        lo->content_w = pl + pr;
        lo->content_h = pt + pb;
        return;
    }

    grid_cell_t *cells = (grid_cell_t *)ig_mem_calloc(&ctx->alloc, n_flow, sizeof(grid_cell_t));
    if (!cells) return;

    uint32_t cur_col = 0u, cur_row = 0u, max_row = 0u, ci = 0u;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
        if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
        const ig_layout_hot_t *cli = &n->layout_hot[c];
        uint32_t cspan = cli->grid_col_span > 1u ? cli->grid_col_span : 1u;
        uint32_t rspan = cli->grid_row_span > 1u ? cli->grid_row_span : 1u;
        if (cspan > ncol) cspan = ncol;

        uint32_t col = cli->grid_col_start > 0u ? (cli->grid_col_start - 1u) : cur_col;
        uint32_t row = cli->grid_row_start > 0u ? (cli->grid_row_start - 1u) : cur_row;
        if (cli->grid_col_start == 0u && col + cspan > ncol) {
            col = 0u;
            row++;
        }
        if (col + cspan > ncol) col = ncol - cspan;

        float cw = 0.0f;
        for (uint32_t s = 0; s < cspan; s++) cw += col_w[col + s] + (s > 0u ? gx : 0.0f);
        ig_vec2_t ms = ig_measure_node_(env, c, cw, inner_h);

        cells[ci].idx    = c;
        cells[ci].col    = col;
        cells[ci].row    = row;
        cells[ci].cspan  = cspan;
        cells[ci].rspan  = rspan;
        cells[ci].cell_w = cw;
        cells[ci].meas_h = ms.y;
        ci++;

        if (row + rspan > max_row) max_row = row + rspan;
        cur_col = col + cspan;
        cur_row = row;
        if (cur_col >= ncol) { cur_col = 0u; cur_row++; }
    }

    uint8_t gr_cnt = gd ? gd->grid_row_count : 0u;
    uint32_t nrow = max_row > gr_cnt ? max_row : gr_cnt;
    if (nrow == 0u) nrow = 1u;
    float *row_h = (float *)ig_mem_calloc(&ctx->alloc, nrow, sizeof(float));
    float *row_y = (float *)ig_mem_calloc(&ctx->alloc, nrow, sizeof(float));
    if (row_h && row_y) {
        if (gd && gr_cnt > 0u) {
            ig_solve_grid_tracks(gd->grid_rows, gr_cnt, inner_h, gy, env->rem_px, row_h);
        }
        for (uint32_t i = 0; i < ci; i++) {
            if (cells[i].rspan == 1u && cells[i].row < nrow) {
                bool explicit_r = (gd && cells[i].row < gr_cnt &&
                                   gd->grid_rows[cells[i].row].kind != IG_TRACK_AUTO);
                if (!explicit_r && cells[i].meas_h > row_h[cells[i].row]) {
                    row_h[cells[i].row] = cells[i].meas_h;
                }
            }
        }
        float ry_acc = 0.0f;
        for (uint32_t r = 0; r < nrow; r++) {
            row_y[r] = ry_acc;
            ry_acc += row_h[r] + gy;
        }
        for (uint32_t i = 0; i < ci; i++) {
            float ch = 0.0f;
            for (uint32_t s = 0; s < cells[i].rspan && (cells[i].row + s) < nrow; s++) {
                ch += row_h[cells[i].row + s] + (s > 0u ? gy : 0.0f);
            }
            float gx_pos = x + pl + col_x[cells[i].col] - lo->scroll_x;
            float gy_pos = y + pt + row_y[cells[i].row] - lo->scroll_y;
            ig_layout_node_(env, cells[i].idx, gx_pos, gy_pos, cells[i].cell_w, ch, child_clip);
        }
        lo->content_w = pl + pr + (cx_acc > gx ? (cx_acc - gx) : 0.0f);
        lo->content_h = pt + pb + (ry_acc > gy ? (ry_acc - gy) : 0.0f);
    }

    ig_mem_free(&ctx->alloc, row_h);
    ig_mem_free(&ctx->alloc, row_y);
    ig_mem_free(&ctx->alloc, cells);
}

static ig_vec2_t ig_grid_fit_measure_cb_(void *fit_env_ptr, uint32_t idx,
                                         float inner_avail_w, float inner_avail_h,
                                         bool shrink_w, bool shrink_h, uint32_t depth,
                                         ig_vec2_t (*measure_child)(void *fit_env, uint32_t c, float cw, float ch,
                                                                    bool sw, bool sh, uint32_t d)) {
    ig_fit_env_t *env = (ig_fit_env_t *)fit_env_ptr;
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
        ig_vec2_t cs = measure_child(fit_env_ptr, c, cw, inner_avail_h, shrink_w, shrink_h, depth + 1u);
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

void ig_grid_register_(ig_ctx_t *ctx) {
    g_ig_grid_hooks_registered = 1u;
    g_ig_grid_fit_measure_fn   = ig_grid_fit_measure_cb_;
    if (ctx) {
        ctx->grid_measure_fn = ig_grid_measure_cb_;
        ctx->grid_layout_fn  = ig_grid_layout_cb_;
    }
}

void (ig_node_set_layout)(ig_ctx_t *ctx, ig_node_t node, const ig_layout_in_t *in) {
    bool is_sticky   = in && in->pos == IG_POS_STICKY;
    bool is_baseline = in && (in->align_items == IG_ALIGN_BASELINE || in->align_self == IG_ALIGN_BASELINE);
    bool is_grid     = in && (in->display == IG_DISPLAY_GRID || in->grid_col_count > 0u ||
                              in->grid_row_count > 0u || in->grid_auto_fit);
    if (is_sticky)   ig_sticky_register_(ctx);
    if (is_baseline) ig_baseline_register_(ctx);
    if (is_grid)     ig_grid_register_(ctx);
    ig_node_set_layout_core_(ctx, node, in);
}

ig_node_t ig_build_grid(ig_ctx_t *ctx, const ig_grid_t *spec) {
    ig_grid_register_(ctx);
    ig_node_t node = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_t par  = ig_builder_parent(ctx);
    if (!ig_node_is_null(par)) ig_node_append(ctx, par, node);
    if (ctx) ctx->build_last = node;
    ig_layout_in_t li = ig_layout_in_default();
    li.display = IG_DISPLAY_GRID;
    if (spec) {
        li.pad = spec->pad;
        li.gap_x = (ig_len_unit(spec->gap_x) != IG_LEN_AUTO) ? spec->gap_x : spec->gap;
        li.gap_y = (ig_len_unit(spec->gap_y) != IG_LEN_AUTO) ? spec->gap_y : spec->gap;
        if (spec->fill) { li.width = ig_grow(1.0f); li.height = ig_grow(1.0f); li.flex_grow = 1.0f; }
        if (spec->cols) {
            ig_grid_parse_tracks(spec->cols, li.grid_cols, &li.grid_col_count,
                                  &li.grid_auto_fit, &li.grid_auto_fit_track);
        }
        if (spec->rows) {
            bool dummy = false;
            ig_grid_track_t dtr;
            ig_grid_parse_tracks(spec->rows, li.grid_rows, &li.grid_row_count, &dummy, &dtr);
        }
    }
    (ig_node_set_layout)(ctx, node, &li);
    return node;
}

ig_node_t ig_build_grid_push_(ig_ctx_t *ctx, const ig_grid_t *spec) {
    ig_node_t node = ig_build_grid(ctx, spec);
    ig_builder_push(ctx, node);
    return node;
}
