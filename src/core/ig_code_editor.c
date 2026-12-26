#include "ig_doc_internal.h"
#include "ig_code_editor_wrap.h"

static void ig_ed_ensure_slots(ig_ctx_t *ctx, ig_ed_rt_t *rt, uint32_t want) {
    if (want > IG_ED_MAX_SLOTS) want = IG_ED_MAX_SLOTS;
    if (rt->slot_count >= want) return;
    /* Persistent pooled slot nodes MUST live in the editor's component scope,
     * NOT the transient re-running effect scope (which disposes on every re-run)! */
    bool pushed = false;
    if (!ig_scope_is_null(rt->owner_scope)) {
        ig_scope_push(ctx, rt->owner_scope);
        pushed = true;
    }
    while (rt->slot_count < want) {
        ig_ed_slot_t *sl = &rt->slots[rt->slot_count++];
        sl->row_box = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, rt->spacer_box, sl->row_box);
        {
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.dir     = IG_DIR_ROW;
            li.align_items = IG_CENTER;
            li.width   = ig_auto();
            li.min_w   = ig_pct(100.0f);
            li.display = IG_DISPLAY_NONE;
            ig_node_set_layout(ctx, sl->row_box, &li);
            ig_node_set_pointer_events(ctx, sl->row_box, IG_PE_NONE);
        }

        sl->sel_box = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, sl->row_box, sl->sel_box);
        {
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.display = IG_DISPLAY_NONE;
            ig_node_set_layout(ctx, sl->sel_box, &li);
            ig_style_t st = ig_style_default();
            st.bg_kind        = IG_BG_SOLID;
            st.bg_tok         = IG_TOK_SURFACE_TINTED;
            st.radius         = ig_radii_all(2.0f);
            st.pointer_events = IG_PE_NONE;
            ig_node_set_style(ctx, sl->sel_box, &st);
        }

        sl->gutter_txt = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_append(ctx, sl->row_box, sl->gutter_txt);
        ig_node_set_text_style(ctx, sl->gutter_txt, ed_font_role(rt), IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_selectable(ctx, sl->gutter_txt, false);
        ig_node_set_text_fixed_box(ctx, sl->gutter_txt, true);
        ig_node_set_pointer_events(ctx, sl->gutter_txt, IG_PE_NONE);
        {
            uint32_t gidx = 0u;
            if (ig_node_resolve(ctx, sl->gutter_txt, &gidx)) ctx->nodes.layout_hot[gidx].flex_shrink = 0.0f;
        }

        sl->code_txt = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_append(ctx, sl->row_box, sl->code_txt);
        ig_node_set_text_style(ctx, sl->code_txt, ed_font_role(rt), IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_selectable(ctx, sl->code_txt, false);
        ig_node_set_text_fixed_box(ctx, sl->code_txt, true);
        ig_node_set_pointer_events(ctx, sl->code_txt, IG_PE_NONE);
        {
            uint32_t cidx = 0u;
            if (ig_node_resolve(ctx, sl->code_txt, &cidx)) ctx->nodes.layout_hot[cidx].flex_shrink = 0.0f;
        }
    }
    if (pushed) ig_scope_pop(ctx);
}

static void ig_ed_sync(ig_ctx_t *ctx, ig_ed_rt_t *rt, bool scroll_to_caret) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->scroll_box)) return;
    uint32_t sidx = 0u, spidx = 0u;
    if (!ig_node_resolve(ctx, rt->scroll_box, &sidx) ||
        !ig_node_resolve(ctx, rt->spacer_box, &spidx)) return;

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float dpi        = ig_node_dpi_scale(ctx, rt->scroll_box);
    float fpx        = ed_font_px(tok, rt);
    float raw_lh     = ed_line_height_raw(tok, rt);
    float raw_py     = ed_pad_y_raw(tok, rt);
    float lh_phys    = (dpi >= 0.5f) ? roundf(raw_lh * dpi) : raw_lh;
    float pad_y_phys = (dpi >= 0.5f) ? roundf(raw_py * dpi) : raw_py;
    float line_h     = (dpi >= 0.5f) ? (lh_phys / dpi) : lh_phys;
    float pad_y      = (dpi >= 0.5f) ? (pad_y_phys / dpi) : pad_y_phys;
    float gut_w      = ed_gutter_width(tok, rt);

    uint32_t total_lines = ig_doc_line_count(ctx, rt->doc);
    if (total_lines == 0u) total_lines = 1u;
    int32_t doc_ver = ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));

    float sb_pad = fmaxf(16.0f, tok->gutter_sb + 4.0f);
    float raw_view_w = ctx->nodes.layout_out[sidx].rect.w;
    float raw_view_h = ctx->nodes.layout_out[sidx].rect.h;
    bool needs_hscroll = false;
    float tot_w = 0.0f;
    uint32_t total_vrows = total_lines;

    if (rt->wrap) {
        float avail_w = ed_wrap_avail_w(tok, raw_view_w, gut_w, fpx);
        ig_ed_rebuild_wrap(ctx, rt, (uint64_t)(uint32_t)doc_ver, avail_w, fpx);
        total_vrows = rt->vrow_count > 0u ? rt->vrow_count : 1u;
        needs_hscroll = false;
    } else {
        /* Update spacer height & horizontal width so long lines scroll cleanly with auto_gutter */
        float max_line_w = 0.0f;
        ig_str_buf_t scan;
        ig_str_buf_init(&scan, ctx->alloc);
        uint32_t scan_n = total_lines < 256u ? total_lines : 256u;
        for (uint32_t li_s = 0u; li_s < scan_n; li_s++) {
            if (ig_doc_line_copy(ctx, rt->doc, li_s, &scan) && scan.len > 0u) {
                float lw = doc_measure_prefix(ctx, scan.data, (uint32_t)scan.len, fpx, true);
                if (lw > max_line_w) max_line_w = lw;
            }
        }
        ig_str_buf_free(&scan);
        float content_w_needed = gut_w + max_line_w + 16.0f;
        needs_hscroll = (max_line_w > 1.0f) &&
                        (raw_view_w > 1.0f ? (content_w_needed > raw_view_w - sb_pad) : true);
        tot_w = content_w_needed + sb_pad;
    }

    float h_sb = needs_hscroll ? sb_pad : 0.0f;
    float tot_h = ((dpi >= 0.5f)
                    ? ((pad_y_phys * 2.0f + (float)total_vrows * lh_phys) / dpi)
                    : (pad_y_phys * 2.0f + (float)total_vrows * lh_phys))
                + h_sb;
    ig_len_t want_w = needs_hscroll ? ig_px(tot_w) : ig_pct(100.0f);
    ig_layout_hot_t *spli = &ctx->nodes.layout_hot[spidx];
    const ig_layout_ext_t *splx_ro = ig_node_layout_ext_ro(ctx, spidx);
    if (spli->height_u != (uint8_t)IG_LEN_PX ||
        fabsf(spli->height_val - tot_h) > 0.01f ||
        spli->width_u != (uint8_t)ig_len_unit(want_w) ||
        fabsf(spli->width_val - ig_len_val(want_w)) > 0.5f ||
        !splx_ro || ig_len_unit(splx_ro->min_w) != IG_LEN_PCT ||
        fabsf(ig_len_val(splx_ro->min_w) - 100.0f) > 0.5f) {
        ig_lh_set_h(spli, ig_px(tot_h));
        ig_lh_set_w(spli, want_w);
        ig_layout_ext_t *splx = ig_node_layout_ext_ensure(ctx, spidx);
        if (splx) splx->min_w = ig_pct(100.0f);
        ig_node_mark_dirty(ctx, rt->spacer_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }

    uint32_t cur = ig_doc_cursor(ctx, rt->doc);
    ig_doc_loc_t cloc = ig_doc_pos_to_loc(ctx, rt->doc, cur);
    uint32_t act_v0 = cloc.line, act_v1 = cloc.line;
    uint32_t caret_vi = ed_find_caret_vrow(rt, cloc.line, cloc.col_bytes, &act_v0, &act_v1);
    uint32_t sel_lo = 0u, sel_hi = 0u;
    ig_doc_get_selection(ctx, rt->doc, &sel_lo, &sel_hi);
    bool focused = ig_node_eq(ig_focus_get(ctx), rt->scroll_box);
    {
        ig_style_hot_t *ssh = &ctx->nodes.style_hot[sidx];
        uint8_t want_bd = (uint8_t)(focused ? IG_TOK_ACCENT_FG : IG_TOK_NONE);
        float   want_bw = focused ? 1.5f : 0.0f;
        if (ssh->border_tok != want_bd || fabsf(ssh->border_w - want_bw) > 0.01f) {
            ssh->border_tok = want_bd;
            ssh->border_w   = want_bw;
            ig_node_mark_dirty(ctx, rt->scroll_box, IG_DIRTY_PAINT);
        }
    }

    {
        ig_layout_out_t *slo = &ctx->nodes.layout_out[sidx];
        float view_h   = (raw_view_h > 1.0f) ? raw_view_h : (line_h * 16.0f);
        float scroll_y = slo->scroll_y;
        float max_sy   = fmaxf(0.0f, tot_h - view_h);

        if (scroll_to_caret) {
            float eff_view_h = (view_h > h_sb + line_h) ? (view_h - h_sb) : view_h;
            float cy0 = ed_row_y(pad_y_phys, lh_phys, dpi, caret_vi);
            float cy1 = cy0 + line_h;
            if (cy0 < scroll_y) scroll_y = cy0;
            else if (cy1 > scroll_y + eff_view_h) scroll_y = cy1 - eff_view_h;
            if (rt->wrap || cloc.col_bytes == 0u) slo->scroll_x = 0.0f;
        }
        ig_node_set_scroll(ctx, rt->scroll_box, slo->scroll_x, ig_clampf(scroll_y, 0.0f, max_sy));
    }

    uint32_t first_vrow = 0u, vis_count = 0u;
    ed_compute_visible_window(ctx, sidx, pad_y, line_h, total_vrows, &first_vrow, &vis_count);

    ig_ed_ensure_slots(ctx, rt, vis_count);

    /* Active-line subtle highlight band (only shown while editor is focused) */
    uint32_t alidx = 0u;
    if (ig_node_resolve(ctx, rt->active_line_box, &alidx)) {
        ig_layout_hot_t *ali = &ctx->nodes.layout_hot[alidx];
        ig_layout_ext_t *alx = ig_node_layout_ext_ensure(ctx, alidx);
        uint8_t want_disp = focused ? (uint8_t)IG_DISPLAY_FLEX : (uint8_t)IG_DISPLAY_NONE;
        float want_iy = ed_row_y(pad_y_phys, lh_phys, dpi, act_v0);
        float want_ah = (dpi >= 0.5f)
                      ? (((float)(act_v1 - act_v0 + 1u) * lh_phys) / dpi)
                      : ((float)(act_v1 - act_v0 + 1u) * lh_phys);
        bool lchg = (ali->display != want_disp) ||
                    (focused && ((ali->width_u != (uint8_t)IG_LEN_PCT) || fabsf(ali->width_val - 100.0f) > 0.5f ||
                                 (ali->height_u != (uint8_t)IG_LEN_PX) || fabsf(ali->height_val - want_ah) > 0.01f ||
                                 (alx && (ig_len_unit(alx->inset_x) != IG_LEN_PX || fabsf(ig_len_val(alx->inset_x)) > 0.5f ||
                                          ig_len_unit(alx->inset_y) != IG_LEN_PX || fabsf(ig_len_val(alx->inset_y) - want_iy) > 0.01f))));
        if (lchg) {
            ali->display = want_disp;
            if (focused) {
                if (alx) {
                    alx->inset_x = ig_px(0.0f);
                    alx->inset_y = ig_px(want_iy);
                }
                ig_lh_set_w(ali, ig_pct(100.0f));
                ig_lh_set_h(ali, ig_px(want_ah));
            }
            ig_node_mark_dirty(ctx, rt->active_line_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
    }

    uint32_t first_logical_line = (rt->wrap && rt->vrow_count > 0u)
                                ? rt->vrows[first_vrow].line_idx : first_vrow;
    bool in_blk = (rt->lang == IG_LANG_C11)
                ? ed_block_comment_before_line(ctx, rt->doc, first_logical_line) : false;

    uint32_t pre_cur = 0u;
    const char *pre = ig_doc_preedit(ctx, rt->doc, &pre_cur);
    size_t pre_len  = pre ? strlen(pre) : 0u;

    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);
    ig_text_span_t line_spans[96];
    ig_text_span_t row_spans[96];
    uint32_t cached_line = UINT32_MAX;
    uint32_t cached_ls = 0u, cached_le = 0u;
    uint32_t cached_span_cnt = 0u;

    for (uint32_t si = 0u; si < rt->slot_count; si++) {
        ig_ed_slot_t *sl = &rt->slots[si];
        if (si >= vis_count) {
            ig_node_set_display(ctx, sl->row_box, IG_DISPLAY_NONE);
            continue;
        }
        uint32_t vi = first_vrow + si;
        uint32_t line_i = vi;
        uint32_t b0 = 0u, b1 = 0u;
        bool is_first_vrow = true;
        bool is_last_vrow = true;
        if (rt->wrap && rt->vrow_count > 0u) {
            const ig_ed_vrow_t *vr = &rt->vrows[vi];
            line_i        = vr->line_idx;
            b0            = vr->byte_start;
            b1            = vr->byte_end;
            is_first_vrow = vr->is_first;
            is_last_vrow  = (vi + 1u >= rt->vrow_count) || (rt->vrows[vi + 1u].line_idx != line_i);
        }

        if (line_i != cached_line) {
            ig_doc_line_range(ctx, rt->doc, line_i, &cached_ls, &cached_le);
            (void)ig_doc_line_copy(ctx, rt->doc, line_i, &lb);
            cached_span_cnt = 0u;
            if (lb.len > 0u && rt->lang_name[0]) {
                cached_span_cnt = ig_syntax_highlight_line_by_name(tok, rt->lang_name, lb.data, (uint32_t)lb.len,
                                                                    in_blk, &in_blk, line_spans, 96u);
            } else if (lb.len > 0u && rt->lang != IG_LANG_NONE) {
                cached_span_cnt = ig_syntax_highlight_line(tok, rt->lang, lb.data, (uint32_t)lb.len,
                                                            in_blk, &in_blk, line_spans, 96u);
            }
            cached_line = line_i;
        }
        uint32_t ls = cached_ls;
        uint32_t le = cached_le;
        if (!rt->wrap) {
            b0 = 0u;
            b1 = (uint32_t)lb.len;
        } else {
            if (b0 > lb.len) b0 = (uint32_t)lb.len;
            if (b1 > lb.len) b1 = (uint32_t)lb.len;
            if (b1 < b0) b1 = b0;
        }
        uint32_t seg_len = b1 - b0;
        const char *seg_ptr = lb.data + b0;

        uint32_t ridx = 0u, gidx = 0u;
        if (ig_node_resolve(ctx, sl->row_box, &ridx)) {
            ig_layout_hot_t *rli = &ctx->nodes.layout_hot[ridx];
            ig_layout_ext_t *rlx = ig_node_layout_ext_ensure(ctx, ridx);
            float want_ry = ed_row_y(pad_y_phys, lh_phys, dpi, vi);
            bool rchg = (rli->display != (uint8_t)IG_DISPLAY_FLEX) ||
                        (rli->width_u != (uint8_t)IG_LEN_AUTO) ||
                        (rli->height_u != (uint8_t)IG_LEN_PX) || fabsf(rli->height_val - line_h) > 0.01f ||
                        (rlx && (ig_len_unit(rlx->inset_x) != IG_LEN_PX || fabsf(ig_len_val(rlx->inset_x)) > 0.5f ||
                                 ig_len_unit(rlx->inset_y) != IG_LEN_PX || fabsf(ig_len_val(rlx->inset_y) - want_ry) > 0.01f ||
                                 ig_len_unit(rlx->min_w) != IG_LEN_PCT || fabsf(ig_len_val(rlx->min_w) - 100.0f) > 0.5f));
            if (rchg) {
                rli->display = (uint8_t)IG_DISPLAY_FLEX;
                if (rlx) {
                    rlx->inset_x = ig_px(0.0f);
                    rlx->inset_y = ig_px(want_ry);
                    rlx->min_w   = ig_pct(100.0f);
                }
                ig_lh_set_w(rli, ig_auto());
                ig_lh_set_h(rli, ig_px(line_h));
                ig_node_mark_dirty(ctx, sl->row_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            }
        }
        if (ig_node_resolve(ctx, sl->gutter_txt, &gidx)) {
            ig_layout_hot_t *gli = &ctx->nodes.layout_hot[gidx];
            if (gli->display != (uint8_t)IG_DISPLAY_FLEX ||
                gli->width_u != (uint8_t)IG_LEN_PX || fabsf(gli->width_val - gut_w) > 0.5f) {
                ig_lh_set_w(gli, ig_px(gut_w));
                gli->display = (uint8_t)IG_DISPLAY_FLEX;
                ig_node_mark_dirty(ctx, sl->gutter_txt, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            }
            if (rt->line_numbers && is_first_vrow) {
                char num[20];
                if (rt->compact) {
                    if (total_lines < 100u)       snprintf(num, sizeof(num), "  %02u ", line_i + 1u);
                    else if (total_lines < 1000u) snprintf(num, sizeof(num), " %3u ", line_i + 1u);
                    else                          snprintf(num, sizeof(num), " %4u ", line_i + 1u);
                } else {
                    snprintf(num, sizeof(num), "%4u ", line_i + 1u);
                }
                ig_node_set_text_style(ctx, sl->gutter_txt, ed_font_role(rt),
                                        (line_i == cloc.line) ? IG_TOK_FG_PRIMARY : IG_TOK_FG_TERTIARY,
                                        ig_rgba(0, 0, 0, 0), false);
                ig_node_set_text(ctx, sl->gutter_txt, num);
            } else {
                ig_node_set_text(ctx, sl->gutter_txt, "");
            }
        }

        /* Per-visual-row selection highlight */
        uint32_t selidx = 0u;
        if (ig_node_resolve(ctx, sl->sel_box, &selidx)) {
            uint32_t row_ds = ls + b0;
            uint32_t row_de = ls + b1;
            bool row_sel = (sel_hi > sel_lo) && (sel_hi > row_ds) &&
                           (is_last_vrow ? (sel_lo <= row_de) : (sel_lo < row_de));
            if (row_sel) {
                uint32_t r0 = sel_lo > row_ds ? (sel_lo - row_ds) : 0u;
                uint32_t r1 = sel_hi < row_de ? (sel_hi - row_ds) : seg_len;
                float x0 = doc_measure_prefix(ctx, seg_ptr, r0, fpx, true);
                float x1 = doc_measure_prefix(ctx, seg_ptr, r1, fpx, true);
                if (is_last_vrow && sel_hi > le) x1 += fpx * 0.65f; /* include newline highlight */
                float sx0 = gut_w + x0;
                float sx1 = gut_w + x1;
                ig_layout_hot_t *sli = &ctx->nodes.layout_hot[selidx];
                ig_layout_ext_t *slx = ig_node_layout_ext_ensure(ctx, selidx);
                sli->display = (uint8_t)IG_DISPLAY_FLEX;
                if (slx) {
                    slx->inset_x = ig_px(sx0);
                    slx->inset_y = ig_px(1.0f);
                }
                ig_lh_set_w(sli, ig_px(fmaxf(6.0f, sx1 - sx0)));
                ig_lh_set_h(sli, ig_px(line_h - 2.0f));
                ig_node_mark_dirty(ctx, sl->sel_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            } else {
                ig_node_set_display(ctx, sl->sel_box, IG_DISPLAY_NONE);
            }
        }

        /* Syntax highlighting + optional IME preedit composition on caret visual row */
        if (vi == caret_vi && pre_len > 0u) {
            ig_str_buf_t vis;
            ig_str_buf_init(&vis, ctx->alloc);
            uint32_t ins = (cloc.col_bytes > b0) ? (cloc.col_bytes - b0) : 0u;
            if (ins > seg_len) ins = seg_len;
            if (ins > 0u) ig_str_buf_append(&vis, seg_ptr, ins);
            ig_str_buf_append(&vis, pre, pre_len);
            if (ins < seg_len) ig_str_buf_append(&vis, seg_ptr + ins, seg_len - ins);
            ig_node_set_text_n(ctx, sl->code_txt, vis.data, vis.len);
            ig_node_set_user_id(ctx, sl->code_txt,
                ((uint64_t)1u << 63) | ((uint64_t)(line_i & 0x7FFFFFFFu) << 32) | (uint64_t)(ls + b0));
            ig_text_span_t psp;
            memset(&psp, 0, sizeof(psp));
            psp.start     = ins;
            psp.len       = (uint32_t)pre_len;
            psp.fg_tok    = IG_TOK_ACCENT_FG;
            psp.underline = true;
            psp.monospace = true;
            ig_node_set_text_spans(ctx, sl->code_txt, &psp, 1u);
            ig_str_buf_free(&vis);
        } else {
            ig_node_set_text_n(ctx, sl->code_txt, seg_ptr, seg_len);
            ig_node_set_user_id(ctx, sl->code_txt,
                ((uint64_t)1u << 63) | ((uint64_t)(line_i & 0x7FFFFFFFu) << 32) | (uint64_t)(ls + b0));
            if (cached_span_cnt > 0u && seg_len > 0u) {
                if (rt->wrap) {
                    uint32_t rcnt = ed_slice_spans(line_spans, cached_span_cnt, b0, b1, row_spans, 96u);
                    ig_node_set_text_spans(ctx, sl->code_txt, rcnt > 0u ? row_spans : NULL, rcnt);
                } else {
                    ig_node_set_text_spans(ctx, sl->code_txt, line_spans, cached_span_cnt);
                }
            } else {
                ig_node_set_text_spans(ctx, sl->code_txt, NULL, 0u);
            }
        }
    }

    /* Crisp constant-width SDF caret bar (exact subpixel placement; backend snaps width cleanly) */
    uint32_t cidx = 0u;
    if (ig_node_resolve(ctx, rt->caret_box, &cidx)) {
        if (focused && !rt->read_only) {
            ctx->ime_caret_node = rt->caret_box;
            (void)ig_doc_line_copy(ctx, rt->doc, cloc.line, &lb);
            uint32_t cb0 = 0u, cb1 = (uint32_t)lb.len;
            if (rt->wrap && caret_vi < rt->vrow_count) {
                cb0 = rt->vrows[caret_vi].byte_start <= lb.len ? rt->vrows[caret_vi].byte_start : (uint32_t)lb.len;
                cb1 = rt->vrows[caret_vi].byte_end <= lb.len ? rt->vrows[caret_vi].byte_end : (uint32_t)lb.len;
                if (cb1 < cb0) cb1 = cb0;
            }
            uint32_t seg_col = (cloc.col_bytes > cb0) ? (cloc.col_bytes - cb0) : 0u;
            if (seg_col > (cb1 - cb0)) seg_col = cb1 - cb0;
            float cx = doc_measure_prefix(ctx, lb.data + cb0, seg_col, fpx, true);
            if (pre_len > 0u) {
                cx += doc_measure_prefix(ctx, pre, pre_cur <= pre_len ? pre_cur : pre_len, fpx, true);
            }
            float bx = gut_w + cx - 0.8f;
            if (bx < gut_w - 0.8f) bx = gut_w - 0.8f;
            ig_layout_hot_t *cli = &ctx->nodes.layout_hot[cidx];
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cidx);
            float want_cy = ed_row_y(pad_y_phys, lh_phys, dpi, caret_vi) + 1.0f;
            float want_ch = line_h - 2.0f;
            bool cchg = (cli->display != (uint8_t)IG_DISPLAY_FLEX) ||
                        (cli->width_u != (uint8_t)IG_LEN_PX) || fabsf(cli->width_val - 1.6f) > 0.2f ||
                        (cli->height_u != (uint8_t)IG_LEN_PX) || fabsf(cli->height_val - want_ch) > 0.01f ||
                        (clx && (ig_len_unit(clx->inset_x) != IG_LEN_PX || fabsf(ig_len_val(clx->inset_x) - bx) > 0.5f ||
                                 ig_len_unit(clx->inset_y) != IG_LEN_PX || fabsf(ig_len_val(clx->inset_y) - want_cy) > 0.01f));
            if (cchg) {
                cli->display = (uint8_t)IG_DISPLAY_FLEX;
                if (clx) {
                    clx->inset_x = ig_px(bx);
                    clx->inset_y = ig_px(want_cy);
                }
                ig_lh_set_w(cli, ig_px(1.6f));
                ig_lh_set_h(cli, ig_px(want_ch));
                ig_node_mark_dirty(ctx, rt->caret_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            }
        } else {
            ig_node_set_display(ctx, rt->caret_box, IG_DISPLAY_NONE);
        }
    }

    rt->has_synced      = true;
    rt->last_doc_ver    = doc_ver;
    rt->last_fs_code    = fpx;
    rt->last_dpi        = dpi;
    rt->last_view_w     = raw_view_w;
    rt->last_view_h     = raw_view_h;
    rt->last_first_vrow = first_vrow;
    rt->last_vis_count  = vis_count;

    ig_str_buf_free(&lb);
}

static void ig_ed_rehighlight_only(ig_ctx_t *ctx, ig_ed_rt_t *rt) {
    if (!ctx || !rt || !rt->has_synced || rt->slot_count == 0u) return;
    if (rt->lang == IG_LANG_NONE && !rt->lang_name[0]) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    uint32_t total_lines = ig_doc_line_count(ctx, rt->doc);
    if (total_lines == 0u) return;

    uint32_t total_vrows = (rt->wrap && rt->vrow_count > 0u) ? rt->vrow_count : total_lines;
    uint32_t first_vrow = rt->last_first_vrow;
    uint32_t vis_count  = rt->last_vis_count;
    if (first_vrow >= total_vrows) return;
    if (vis_count > rt->slot_count) vis_count = rt->slot_count;
    if (first_vrow + vis_count > total_vrows) vis_count = total_vrows - first_vrow;

    uint32_t first_logical = (rt->wrap && rt->vrow_count > 0u)
                           ? rt->vrows[first_vrow].line_idx : first_vrow;
    bool in_blk = (rt->lang == IG_LANG_C11)
                ? ed_block_comment_before_line(ctx, rt->doc, first_logical) : false;
    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);
    ig_text_span_t line_spans[96];
    ig_text_span_t row_spans[96];
    uint32_t cached_line = UINT32_MAX;
    uint32_t cached_span_cnt = 0u;

    for (uint32_t si = 0u; si < vis_count; si++) {
        ig_ed_slot_t *sl = &rt->slots[si];
        uint32_t vi = first_vrow + si;
        uint32_t line_i = (rt->wrap && rt->vrow_count > 0u) ? rt->vrows[vi].line_idx : vi;
        if (line_i != cached_line) {
            (void)ig_doc_line_copy(ctx, rt->doc, line_i, &lb);
            cached_span_cnt = 0u;
            if (lb.len > 0u && rt->lang_name[0]) {
                cached_span_cnt = ig_syntax_highlight_line_by_name(tok, rt->lang_name, lb.data, (uint32_t)lb.len,
                                                                    in_blk, &in_blk, line_spans, 96u);
            } else if (lb.len > 0u && rt->lang != IG_LANG_NONE) {
                cached_span_cnt = ig_syntax_highlight_line(tok, rt->lang, lb.data, (uint32_t)lb.len,
                                                            in_blk, &in_blk, line_spans, 96u);
            }
            cached_line = line_i;
        }
        if (rt->wrap && rt->vrow_count > 0u) {
            uint32_t b0 = rt->vrows[vi].byte_start <= lb.len ? rt->vrows[vi].byte_start : (uint32_t)lb.len;
            uint32_t b1 = rt->vrows[vi].byte_end <= lb.len ? rt->vrows[vi].byte_end : (uint32_t)lb.len;
            if (cached_span_cnt > 0u && b1 > b0) {
                uint32_t rcnt = ed_slice_spans(line_spans, cached_span_cnt, b0, b1, row_spans, 96u);
                ig_node_set_text_spans(ctx, sl->code_txt, rcnt > 0u ? row_spans : NULL, rcnt);
            }
        } else if (cached_span_cnt > 0u) {
            ig_node_set_text_spans(ctx, sl->code_txt, line_spans, cached_span_cnt);
        }
    }
    ig_str_buf_free(&lb);
}

static void ig_ed_effect(ig_ctx_t *ctx, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    int32_t dv = ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = ed_font_px(tok, rt);
    float dpi = ig_node_dpi_scale(ctx, rt->scroll_box);
    if (rt->has_synced && dv == rt->last_doc_ver &&
        fabsf(fpx - rt->last_fs_code) < 0.01f &&
        fabsf(dpi - rt->last_dpi) <= 0.005f) {
        ig_ed_rehighlight_only(ctx, rt);
        return;
    }
    ig_ed_sync(ctx, rt, true);
}

static uint32_t ig_ed_hit_pos(ig_ctx_t *ctx, ig_ed_rt_t *rt, float wx, float wy) {
    uint32_t sidx = 0u;
    if (!ig_node_resolve(ctx, rt->scroll_box, &sidx)) return 0u;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx    = ed_font_px(tok, rt);
    float line_h = ed_line_height(ctx, tok, rt);
    float gut_w  = ed_gutter_width(tok, rt);
    float pad_y  = ed_pad_y(ctx, tok, rt);

    ig_rect_t r = ctx->nodes.layout_out[sidx].rect;
    float sy = ctx->nodes.layout_out[sidx].scroll_y;
    float sx = ctx->nodes.layout_out[sidx].scroll_x;
    float rel_y = (wy - r.y) + sy - pad_y;
    if (rt->wrap) {
        int32_t doc_ver = ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));
        float avail_w = ed_wrap_avail_w(tok, r.w, gut_w, fpx);
        ig_ed_rebuild_wrap(ctx, rt, (uint64_t)(uint32_t)doc_ver, avail_w, fpx);
        if (rt->vrow_count == 0u) return 0u;
        uint32_t vi = rel_y > 0.0f ? (uint32_t)floorf(rel_y / line_h) : 0u;
        if (vi >= rt->vrow_count) vi = rt->vrow_count - 1u;
        const ig_ed_vrow_t *vr = &rt->vrows[vi];
        uint32_t ls = 0u, le = 0u;
        ig_doc_line_range(ctx, rt->doc, vr->line_idx, &ls, &le);
        ig_str_buf_t lb;
        ig_str_buf_init(&lb, ctx->alloc);
        (void)ig_doc_line_copy(ctx, rt->doc, vr->line_idx, &lb);
        uint32_t b0 = vr->byte_start <= lb.len ? vr->byte_start : (uint32_t)lb.len;
        uint32_t b1 = vr->byte_end <= lb.len ? vr->byte_end : (uint32_t)lb.len;
        if (b1 < b0) b1 = b0;
        float rel_x = (wx - r.x) + sx - gut_w;
        uint32_t col = doc_x_to_line_offset(ctx, lb.data + b0, b1 - b0, rel_x, fpx, true);
        ig_str_buf_free(&lb);
        return ls + b0 + col;
    }

    uint32_t total_lines = ig_doc_line_count(ctx, rt->doc);
    uint32_t line = rel_y > 0.0f ? (uint32_t)floorf(rel_y / line_h) : 0u;
    if (line >= total_lines) line = total_lines > 0u ? (total_lines - 1u) : 0u;

    uint32_t ls = 0u, le = 0u;
    ig_doc_line_range(ctx, rt->doc, line, &ls, &le);
    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);
    (void)ig_doc_line_copy(ctx, rt->doc, line, &lb);
    float rel_x = (wx - r.x) + sx - gut_w;
    uint32_t col = doc_x_to_line_offset(ctx, lb.data, (uint32_t)lb.len, rel_x, fpx, true);
    ig_str_buf_free(&lb);
    return ls + col;
}

static void ig_ed_on_down(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ev->button != 0u) return;
    ig_focus_set(ev->ctx, rt->scroll_box);
    ig_pointer_capture(ev->ctx, rt->scroll_box);
    uint32_t pos = ig_ed_hit_pos(ev->ctx, rt, ev->x, ev->y);
    if (ev->click_count >= 3u)      ig_doc_select_line_at(ev->ctx, rt->doc, pos);
    else if (ev->click_count == 2u) ig_doc_select_word_at(ev->ctx, rt->doc, pos);
    else                            ig_doc_set_cursor(ev->ctx, rt->doc, pos, (ev->mods & IG_MOD_SHIFT) != 0u);
    ev->stop_propagation = true;
}

static void ig_ed_on_move(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->scroll_box)) {
        uint32_t pos = ig_ed_hit_pos(ev->ctx, rt, ev->x, ev->y);
        ig_doc_set_cursor(ev->ctx, rt->doc, pos, true);
    }
}

static void ig_ed_on_up(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->scroll_box)) {
        ig_pointer_release(ev->ctx);
    }
}

static void ig_ed_on_dbl(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    uint32_t pos = ig_ed_hit_pos(ev->ctx, rt, ev->x, ev->y);
    ig_doc_select_word_at(ev->ctx, rt->doc, pos);
}

static void ig_ed_on_triple(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    uint32_t pos = ig_ed_hit_pos(ev->ctx, rt, ev->x, ev->y);
    ig_doc_select_line_at(ev->ctx, rt->doc, pos);
}

static void ig_ed_on_scroll(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    uint32_t sidx = 0u;
    if (rt->has_synced && ig_node_resolve(ev->ctx, rt->scroll_box, &sidx)) {
        const ig_tokens_t *tok = ig_ctx_tokens(ev->ctx);
        float dpi = ig_node_dpi_scale(ev->ctx, rt->scroll_box);
        if (fabsf(dpi - rt->last_dpi) <= 0.005f) {
            float line_h = ed_line_height(ev->ctx, tok, rt);
            float pad_y  = ed_pad_y(ev->ctx, tok, rt);
            uint32_t total_lines = ig_doc_line_count(ev->ctx, rt->doc);
            if (total_lines == 0u) total_lines = 1u;
            uint32_t total_vrows = (rt->wrap && rt->vrow_count > 0u) ? rt->vrow_count : total_lines;
            uint32_t first_vrow = 0u, vis_count = 0u;
            ed_compute_visible_window(ev->ctx, sidx, pad_y, line_h, total_vrows,
                                      &first_vrow, &vis_count);
            if (first_vrow == rt->last_first_vrow && vis_count == rt->last_vis_count) {
                return; /* smooth sub-line scroll: 0 syntax re-highlighting, 0 layout dirtying */
            }
        }
    }
    ig_ed_sync(ev->ctx, rt, false);
}

static void ig_ed_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (!ctx || !rt || rect.h <= 0.0f) return;
    float dpi = ig_node_dpi_scale(ctx, rt->scroll_box);
    if (fabsf(dpi - rt->last_dpi) > 0.005f ||
        fabsf(rect.h - rt->last_view_h) > 0.5f ||
        fabsf(rect.w - rt->last_view_w) > (rt->wrap ? 1.0f : 8.0f)) {
        ig_ed_sync(ctx, rt, false);
    }
}

static void ig_ed_on_key(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ev->key == IG_KEY_ESCAPE) {
        const char *pre = ig_doc_preedit(ev->ctx, rt->doc, NULL);
        if (pre && pre[0] != '\0') {
            ig_doc_clear_preedit(ev->ctx, rt->doc);
            ev->prevent_default = true;
            return;
        }
        /* WCAG 2.1.2 No Keyboard Trap: Esc cleanly exits editor to next (or prev with Shift) focusable control */
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (ev->mods & IG_MOD_SHIFT) (void)ig_focus_prev(ev->ctx, ev->win);
        else                          (void)ig_focus_next(ev->ctx, ev->win);
        ev->prevent_default = true;
        return;
    }
    if ((ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u && ev->key >= IG_KEY_CHAR) {
        uint32_t ch = ev->key - IG_KEY_CHAR;
        if (ch == 'm' || ch == 'M') {
            rt->tab_moves_focus = !rt->tab_moves_focus;
            ev->prevent_default = true;
            return;
        }
    }
    if (ev->key == IG_KEY_TAB && rt->tab_moves_focus) {
        /* Allow default Tab focus navigation when Tab-moves-focus mode is toggled via Ctrl+M */
        return;
    }
    bool mutated = false;
    if (doc_handle_key_chord(ev->ctx, rt->doc, ev, true, rt->read_only, &mutated)) {
        ev->prevent_default = true;
        if (mutated && rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
    }
}

static void ig_ed_on_text(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (rt->read_only || !ev->text[0]) return;
    ig_doc_commit_preedit(ev->ctx, rt->doc, ev->text, ev->time_ms);
    if (rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
    ev->prevent_default = true;
}

static void ig_ed_on_ime(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (rt->read_only) return;
    if (ev->type == IG_EV_IME_DELETE_SURROUNDING) {
        if (ig_doc_delete_surrounding(ev->ctx, rt->doc, ev->ime_del_before, ev->ime_del_after, ev->time_ms) &&
            rt->on_change) {
            rt->on_change(ev->ctx, rt->doc, rt->ud);
        }
    } else {
        ig_doc_set_preedit(ev->ctx, rt->doc, ev->ime_preedit, ev->ime_cursor);
    }
    ev->prevent_default = true;
}

static void ig_ed_on_context_menu(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (!rt || ev->prevent_default) return;
    ig_focus_set(ev->ctx, rt->scroll_box);
    if (ig_default_context_menu_for_doc(ev->ctx, ev->win, ev->x, ev->y, rt->doc,
                                        rt->read_only, rt->on_change, rt->ud)) {
        ev->prevent_default = true;
    }
}

static void ig_ed_on_focus_blur(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ev->type == IG_EV_BLUR) ig_doc_clear_preedit(ev->ctx, rt->doc);
    ig_ed_sync(ev->ctx, rt, false);
}

ig_node_t ig_build_code_editor(ig_ctx_t *ctx, const ig_editor_t *spec) {
    bool is_flush = (spec && spec->flush);
    bool is_wrap  = (spec && spec->wrap);
    ig_node_t box = ig_build_box(ctx, &(const ig_box_t){
                    .fill  = spec ? spec->fill : false,
            .w     = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h     = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h
                   : ((spec && spec->fill) ? ig_grow(1.0f) : ig_rem(14.0f)),
            .min_h = ig_rem(6.0f),
                    .bg_tok     = is_flush ? IG_TOK_SURFACE_BASE : IG_TOK_SURFACE_CARD,
            .border_tok = IG_TOK_NONE,
            .border_w   = 0.0f,
            .radius_rem = is_flush ? 0.0f : 0.45f,
            .elev       = is_flush ? IG_ELEV_0 : IG_ELEV_1,
            .inner_rim  = is_flush ? 0.0f : 0.14f,
        .role       = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Code editor",
    });
    if (ig_node_is_null(box)) return box;

    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        uint8_t sflags = (uint8_t)(IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW | IG_LH_AUTO_GUTTER);
        if (!is_wrap) sflags |= (uint8_t)IG_LH_SCROLL_X;
        ctx->nodes.layout_hot[bidx].flags |= sflags;
        ctx->nodes.style_hot[bidx].cursor         = (uint8_t)IG_CURSOR_TEXT;
    }
    ig_a11y_set_states(ctx, box, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_description(ctx, box, "Tab moves focus (Ctrl+M toggles Tab indent, Ctrl+]/Ctrl+[ indents/outdents, Escape exits)");

    ig_ed_rt_t *rt = (ig_ed_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_ed_rt_t));
    if (!rt) return box;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->owner_scope     = ig_scope_current(ctx);
    rt->scroll_box      = box;
    rt->lang            = spec ? spec->lang : IG_LANG_NONE;
    if (spec && spec->lang_name && spec->lang_name[0]) {
        snprintf(rt->lang_name, sizeof(rt->lang_name), "%s", spec->lang_name);
    }
    rt->line_numbers    = spec ? spec->line_numbers : true;
    rt->read_only       = spec ? spec->read_only : false;
    rt->compact         = spec ? spec->compact : false;
    rt->flush           = is_flush;
    rt->wrap            = is_wrap;
    rt->tab_moves_focus = true; /* WCAG 2.1.2 No Keyboard Trap: Tab/Shift+Tab move focus by default; Ctrl+M toggles Tab indent */
    rt->on_change       = spec ? spec->on_change : NULL;
    rt->ud              = spec ? spec->ud : NULL;

    if (spec && !ig_doc_is_null(spec->doc)) {
        rt->doc      = spec->doc;
        rt->owns_doc = false;
    } else {
        rt->doc      = ig_doc_create(ctx, "");
        rt->owns_doc = true;
    }
    ig_node_set_user_id(ctx, box, (uint64_t)rt->doc.raw);

    rt->spacer_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, box, rt->spacer_box);
    ig_node_set_pointer_events(ctx, rt->spacer_box, IG_PE_NONE);

    /* Active line highlight band */
    rt->active_line_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, rt->spacer_box, rt->active_line_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos     = IG_POS_ABSOLUTE;
        li.display = IG_DISPLAY_NONE;
        ig_node_set_layout(ctx, rt->active_line_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_tok         = IG_TOK_SURFACE_HOVER;
        st.opacity        = 0.42f;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->active_line_box, &st);
    }

    /* Crisp 2px SDF caret bar */
    rt->caret_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, rt->spacer_box, rt->caret_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos     = IG_POS_ABSOLUTE;
        li.display = IG_DISPLAY_NONE;
        ig_node_set_layout(ctx, rt->caret_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_tok         = IG_TOK_ACCENT_FG;
        st.radius         = ig_radii_all(0.0f);
        st.z_index        = 8;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->caret_box, &st);
    }

    ig_on_cleanup(ctx, ig_ed_cleanup, rt);
    ig_effect_create(ctx, ig_ed_effect, rt);

    ig_node_on(ctx, box, IG_EV_POINTER_DOWN, false, ig_ed_on_down,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_MOVE, false, ig_ed_on_move,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_UP,     false, ig_ed_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_POINTER_CANCEL, false, ig_ed_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_DBLCLICK,       false, ig_ed_on_dbl,        rt);
    ig_node_on(ctx, box, IG_EV_TRIPLECLICK,  false, ig_ed_on_triple,     rt);
    ig_node_on(ctx, box, IG_EV_SCROLL,       false, ig_ed_on_scroll,     rt);
    ig_node_on(ctx, box, IG_EV_KEY_DOWN,     false, ig_ed_on_key,        rt);
    ig_node_on(ctx, box, IG_EV_TEXT_INPUT,   false, ig_ed_on_text,       rt);
    ig_node_on(ctx, box, IG_EV_IME_PREEDIT,  false, ig_ed_on_ime,        rt);
    ig_node_on(ctx, box, IG_EV_IME_DELETE_SURROUNDING, false, ig_ed_on_ime, rt);
    ig_node_on(ctx, box, IG_EV_FOCUS,        false, ig_ed_on_focus_blur,   rt);
    ig_node_on(ctx, box, IG_EV_BLUR,         false, ig_ed_on_focus_blur,   rt);
    ig_node_on(ctx, box, IG_EV_CONTEXT_MENU, false, ig_ed_on_context_menu, rt);
    ig_node_on_layout(ctx, box, ig_ed_on_layout, rt);

    ctx->build_last = box;
    return box;
}
