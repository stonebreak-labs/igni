#ifndef IG_CODE_EDITOR_WRAP_H
#define IG_CODE_EDITOR_WRAP_H

/* ==================== Virtualized Multiline Code Editor ==================== */

#define IG_ED_MAX_SLOTS 128u

typedef struct {
    ig_node_t row_box;
    ig_node_t gutter_txt;
    ig_node_t sel_box;
    ig_node_t code_txt;
} ig_ed_slot_t;

typedef struct {
    uint32_t line_idx;    /* 0-based logical line index */
    uint32_t byte_start;  /* byte offset within logical line */
    uint32_t byte_end;    /* exclusive byte offset within logical line */
    bool     is_first;    /* true for first visual row of logical line (shows gutter number) */
} ig_ed_vrow_t;

typedef struct {
    ig_alloc_t        alloc;
    ig_ctx_t         *ctx;
    ig_scope_t        owner_scope;
    ig_node_t         scroll_box;
    ig_node_t         spacer_box;
    ig_node_t         active_line_box;
    ig_node_t         caret_box;
    ig_ed_slot_t      slots[IG_ED_MAX_SLOTS];
    uint32_t           slot_count;

    ig_doc_t          doc;
    bool               owns_doc;
    ig_lang_t         lang;
    char               lang_name[32];
    bool               line_numbers;
    bool               read_only;
    bool               compact;
    bool               flush;
    bool               wrap;
    bool               tab_moves_focus;
    bool               has_synced;
    int32_t            last_doc_ver;
    float              last_fs_code;
    float              last_dpi;
    float              last_view_w;
    float              last_view_h;
    uint32_t           last_first_vrow;
    uint32_t           last_vis_count;

    /* Cached soft-wrap visual row table (used only when wrap == true) */
    ig_ed_vrow_t     *vrows;
    uint32_t           vrow_count;
    uint32_t           vrow_cap;
    uint64_t           wrap_doc_ver;
    float              wrap_avail_w;
    float              wrap_fpx;

    ig_text_change_fn on_change;
    void              *ud;
} ig_ed_rt_t;

static void ig_ed_cleanup(void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (!rt) return;
    if (rt->owns_doc && !ig_doc_is_null(rt->doc)) {
        ig_doc_destroy(rt->ctx, rt->doc);
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->vrows);
    ig_mem_free(&a, rt);
}

static ig_type_role_t ed_font_role(const ig_ed_rt_t *rt) {
    return (rt && rt->compact) ? IG_TYPE_CODE_SM : IG_TYPE_CODE;
}

static float ed_font_px(const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    if (!tok) return (rt && rt->compact) ? 12.0f : 13.0f;
    return (rt && rt->compact) ? tok->fs_code_sm : tok->fs_code;
}

static float ed_line_height_raw(const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float fpx = ed_font_px(tok, rt);
    return ceilf(fpx * ((rt && rt->compact) ? 1.38f : 1.48f));
}

static float ed_pad_y_raw(const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float rem = tok ? tok->rem_px : 14.0f;
    return ceilf(rem * ((rt && rt->compact) ? 0.55f : 0.85f));
}

static float ed_line_height(const ig_ctx_t *ctx, const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float dpi = ig_node_dpi_scale(ctx, rt ? rt->scroll_box : IG_NODE_NULL);
    return ig_snap_phys_px(ed_line_height_raw(tok, rt), dpi);
}

static float ed_gutter_width(const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float rem = tok ? tok->rem_px : 14.0f;
    bool ln = rt ? rt->line_numbers : true;
    if (rt && rt->compact) {
        return ceilf(rem * (ln ? 3.15f : 0.95f));
    }
    return ceilf(rem * (ln ? 3.55f : 1.05f));
}

static float ed_pad_y(const ig_ctx_t *ctx, const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float dpi = ig_node_dpi_scale(ctx, rt ? rt->scroll_box : IG_NODE_NULL);
    return ig_snap_phys_px(ed_pad_y_raw(tok, rt), dpi);
}

static float ed_row_y(float pad_y_phys, float lh_phys, float dpi, uint32_t vrow) {
    return (dpi >= 0.5f) ? ((pad_y_phys + (float)vrow * lh_phys) / dpi)
                         : (pad_y_phys + (float)vrow * lh_phys);
}

static void ed_compute_visible_window(const ig_ctx_t *ctx, uint32_t sidx,
                                      float pad_y, float line_h, uint32_t total_vrows,
                                      uint32_t *out_first, uint32_t *out_vis) {
    float raw_view_h = ctx->nodes.layout_out[sidx].rect.h;
    float view_h = raw_view_h;
    if (view_h < line_h * 4.0f) view_h = line_h * 16.0f;
    float scroll_y = ctx->nodes.layout_out[sidx].scroll_y;
    uint32_t first_vrow = (scroll_y > pad_y) ? (uint32_t)floorf((scroll_y - pad_y) / line_h) : 0u;
    if (first_vrow > 1u) first_vrow -= 1u;
    uint32_t vis_count = (uint32_t)ceilf(view_h / line_h) + 4u;
    if (vis_count > IG_ED_MAX_SLOTS) vis_count = IG_ED_MAX_SLOTS;
    if (first_vrow >= total_vrows) first_vrow = total_vrows - 1u;
    if (first_vrow + vis_count > total_vrows) vis_count = total_vrows - first_vrow;
    *out_first = first_vrow;
    *out_vis   = vis_count;
}

static bool ed_is_wrap_break_char(char ch) {
    return ch == ' ' || ch == '\t' || ch == ',' || ch == ';' ||
           ch == '(' || ch == '{'  || ch == ')' || ch == '=';
}

static float ed_wrap_avail_w(const ig_tokens_t *tok, float raw_view_w, float gut_w, float fpx) {
    if (raw_view_w <= 1.0f) return 0.0f;
    float sb_pad = fmaxf(16.0f, (tok ? tok->gutter_sb : 12.0f) + 4.0f);
    float pad_r  = 8.0f;
    return fmaxf(fpx * 8.0f, raw_view_w - gut_w - pad_r - sb_pad);
}

static bool ig_ed_push_vrow(ig_ed_rt_t *rt, uint32_t line_idx,
                             uint32_t b0, uint32_t b1, bool is_first) {
    if (rt->vrow_count >= rt->vrow_cap) {
        uint32_t ncap = rt->vrow_cap ? (rt->vrow_cap * 2u) : 64u;
        ig_ed_vrow_t *nv = (ig_ed_vrow_t *)ig_mem_realloc(
            &rt->alloc, rt->vrows, (size_t)ncap * sizeof(ig_ed_vrow_t));
        if (!nv) return false;
        rt->vrows    = nv;
        rt->vrow_cap = ncap;
    }
    ig_ed_vrow_t *vr = &rt->vrows[rt->vrow_count++];
    vr->line_idx   = line_idx;
    vr->byte_start = b0;
    vr->byte_end   = b1;
    vr->is_first   = is_first;
    return true;
}

static void ig_ed_rebuild_wrap(ig_ctx_t *ctx, ig_ed_rt_t *rt,
                                uint64_t doc_ver, float avail_w, float fpx) {
    if (!ctx || !rt || !rt->wrap) return;
    if (rt->vrow_count > 0u &&
        rt->wrap_doc_ver == doc_ver &&
        fabsf(rt->wrap_avail_w - avail_w) <= 0.5f &&
        fabsf(rt->wrap_fpx - fpx) <= 0.1f) {
        return;
    }

    rt->vrow_count = 0u;
    uint32_t total_lines = ig_doc_line_count(ctx, rt->doc);
    if (total_lines == 0u) total_lines = 1u;
    float eff_avail = (avail_w > 1.0f) ? avail_w : fmaxf(fpx * 48.0f, 320.0f);

    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);

    for (uint32_t li = 0u; li < total_lines; li++) {
        (void)ig_doc_line_copy(ctx, rt->doc, li, &lb);
        uint32_t len = (uint32_t)lb.len;
        if (len == 0u) {
            if (!ig_ed_push_vrow(rt, li, 0u, 0u, true)) break;
            continue;
        }
        if (doc_measure_prefix(ctx, lb.data, len, fpx, true) <= eff_avail + 0.5f) {
            if (!ig_ed_push_vrow(rt, li, 0u, len, true)) break;
            continue;
        }

        uint32_t pos = 0u;
        while (pos < len) {
            uint32_t rem = len - pos;
            const char *seg = lb.data + pos;
            if (doc_measure_prefix(ctx, seg, rem, fpx, true) <= eff_avail + 0.5f) {
                (void)ig_ed_push_vrow(rt, li, pos, len, pos == 0u);
                break;
            }

            /* Binary search max UTF-8 codepoint-aligned prefix that fits within eff_avail */
            uint32_t lo = 0u, hi = rem, best = 0u;
            while (lo <= hi) {
                uint32_t mid = lo + (hi - lo) / 2u;
                uint32_t aligned = mid;
                while (aligned > 0u && aligned < rem && is_utf8_cont((uint8_t)seg[aligned])) {
                    aligned--;
                }
                float w = (aligned > 0u) ? doc_measure_prefix(ctx, seg, aligned, fpx, true) : 0.0f;
                if (w <= eff_avail + 0.5f) {
                    best = aligned;
                    lo = mid + 1u;
                } else {
                    if (mid == 0u) break;
                    hi = mid - 1u;
                }
            }
            /* Guarantee >= 1 complete UTF-8 codepoint per visual row */
            if (best == 0u) {
                best = 1u;
                while (best < rem && is_utf8_cont((uint8_t)seg[best])) best++;
            }

            uint32_t seg_len = best;
            uint32_t min_break = best / 4u;
            for (uint32_t k = best; k > min_break; k--) {
                if (ed_is_wrap_break_char(seg[k - 1u])) {
                    seg_len = k;
                    break;
                }
            }
            if (!ig_ed_push_vrow(rt, li, pos, pos + seg_len, pos == 0u)) break;
            pos += seg_len;
        }
    }

    ig_str_buf_free(&lb);
    rt->wrap_doc_ver = doc_ver;
    rt->wrap_avail_w = avail_w;
    rt->wrap_fpx     = fpx;
}

static uint32_t ed_slice_spans(const ig_text_span_t *src, uint32_t src_count,
                               uint32_t b0, uint32_t b1,
                               ig_text_span_t *dst, uint32_t dst_cap) {
    uint32_t out = 0u;
    if (!src || !dst || b1 <= b0) return 0u;
    for (uint32_t i = 0u; i < src_count && out < dst_cap; i++) {
        uint32_t s0 = src[i].start;
        uint32_t s1 = s0 + src[i].len;
        if (s1 <= b0 || s0 >= b1) continue;
        uint32_t c0 = s0 > b0 ? s0 : b0;
        uint32_t c1 = s1 < b1 ? s1 : b1;
        if (c1 <= c0) continue;
        dst[out]       = src[i];
        dst[out].start = c0 - b0;
        dst[out].len   = c1 - c0;
        out++;
    }
    return out;
}

static uint32_t ed_find_caret_vrow(const ig_ed_rt_t *rt, uint32_t line_idx, uint32_t col_bytes,
                                   uint32_t *out_line_v0, uint32_t *out_line_v1) {
    if (!rt || !rt->wrap || rt->vrow_count == 0u) {
        if (out_line_v0) *out_line_v0 = line_idx;
        if (out_line_v1) *out_line_v1 = line_idx;
        return line_idx;
    }
    /* Binary search any vrow belonging to line_idx, then expand to [v0..v1] */
    uint32_t lo = 0u, hi = rt->vrow_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (rt->vrows[mid].line_idx < line_idx) lo = mid + 1u;
        else hi = mid;
    }
    uint32_t v0 = lo < rt->vrow_count ? lo : (rt->vrow_count - 1u);
    uint32_t v1 = v0;
    while (v1 + 1u < rt->vrow_count && rt->vrows[v1 + 1u].line_idx == line_idx) v1++;
    if (out_line_v0) *out_line_v0 = v0;
    if (out_line_v1) *out_line_v1 = v1;

    uint32_t caret_vi = v1;
    for (uint32_t vi = v0; vi <= v1; vi++) {
        if (col_bytes >= rt->vrows[vi].byte_start && col_bytes < rt->vrows[vi].byte_end) {
            caret_vi = vi;
            break;
        }
    }
    return caret_vi;
}

static bool ed_block_comment_before_line(ig_ctx_t *ctx, ig_doc_t doc, uint32_t target_line) {
    if (target_line == 0u) return false;
    /* Bounded fast scan backwards/forwards (up to 400 lines before target for 144Hz perf) */
    uint32_t start_line = target_line > 400u ? (target_line - 400u) : 0u;
    bool in_blk = false;
    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);
    for (uint32_t l = start_line; l < target_line; l++) {
        if (!ig_doc_line_copy(ctx, doc, l, &lb)) continue;
        const char *s = lb.data;
        uint32_t len = (uint32_t)lb.len;
        uint32_t i = 0u;
        while (i < len) {
            if (in_blk) {
                if (i + 1u < len && s[i] == '*' && s[i + 1u] == '/') { in_blk = false; i += 2u; continue; }
                i++;
            } else {
                if (s[i] == '"' || s[i] == '\'') {
                    char q = s[i++];
                    while (i < len) {
                        if (s[i] == '\\' && i + 1u < len) { i += 2u; continue; }
                        if (s[i] == q) { i++; break; }
                        i++;
                    }
                    continue;
                }
                if (i + 1u < len && s[i] == '/' && s[i + 1u] == '/') break;
                if (i + 1u < len && s[i] == '/' && s[i + 1u] == '*') { in_blk = true; i += 2u; continue; }
                i++;
            }
        }
    }
    ig_str_buf_free(&lb);
    return in_blk;
}

#endif /* IG_CODE_EDITOR_WRAP_H */
