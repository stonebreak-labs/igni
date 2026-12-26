#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

size_t ig_ta_utf8_next(const char *s, size_t len, size_t pos) {
    if (pos >= len) return len;
    pos++;
    while (pos < len && (((uint8_t)s[pos] & 0xC0u) == 0x80u)) pos++;
    return pos;
}

static void ta_push_vline(ig_ta_rt_t *rt, uint32_t bs, uint32_t be, uint32_t ns, float w) {
    if (rt->line_count >= rt->line_cap) {
        uint32_t ncap = rt->line_cap ? rt->line_cap * 2u : 16u;
        ig_ta_vline_t *nl = (ig_ta_vline_t *)ig_mem_realloc(
            &rt->alloc, rt->lines, (size_t)ncap * sizeof(ig_ta_vline_t));
        if (!nl) return;
        rt->lines    = nl;
        rt->line_cap = ncap;
    }
    ig_ta_vline_t *vl = &rt->lines[rt->line_count++];
    vl->byte_start = bs;
    vl->byte_end   = be;
    vl->next_start = ns;
    vl->width_px   = w;
}

void ig_ta_build_vlines(ig_ctx_t *ctx, ig_ta_rt_t *rt, const char *s, uint32_t len,
                            float fpx, bool mono, float wrap_w) {
    rt->line_count = 0u;
    if (!s || len == 0u) {
        ta_push_vline(rt, 0u, 0u, 0u, 0.0f);
        return;
    }
    float eff_w = wrap_w > fpx * 2.0f ? wrap_w : 1e6f;
    uint32_t pos = 0u;
    while (pos < len) {
        if (s[pos] == '\n') {
            ta_push_vline(rt, pos, pos, pos + 1u, 0.0f);
            pos++;
            if (pos == len) {
                ta_push_vline(rt, len, len, len, 0.0f);
            }
            continue;
        }
        uint32_t hard_end = pos;
        while (hard_end < len && s[hard_end] != '\n') hard_end++;
        uint32_t next_after_hard = (hard_end < len && s[hard_end] == '\n') ? (hard_end + 1u) : hard_end;

        float full_w = ig_measure_advance_px(ctx, s + pos, hard_end - pos, fpx, mono);
        if (full_w <= eff_w + 0.25f) {
            ta_push_vline(rt, pos, hard_end, next_after_hard, full_w);
            pos = next_after_hard;
            if (pos == len && hard_end < len && s[hard_end] == '\n') {
                ta_push_vline(rt, len, len, len, 0.0f);
            }
            continue;
        }

        /* Soft-wrap within [pos .. hard_end) */
        uint32_t lp = pos;
        while (lp < hard_end) {
            uint32_t cur = lp;
            uint32_t last_fit = lp;
            float last_w = 0.0f;
            while (cur < hard_end) {
                uint32_t sp_end = cur;
                while (sp_end < hard_end && s[sp_end] == ' ') sp_end++;
                uint32_t w_end = sp_end;
                while (w_end < hard_end && s[w_end] != ' ') w_end++;
                if (w_end == cur) break;
                float cand_w = ig_measure_advance_px(ctx, s + lp, w_end - lp, fpx, mono);
                if (last_fit > lp && cand_w > eff_w + 0.25f) {
                    break;
                }
                if (last_fit == lp && cand_w > eff_w + 0.25f) {
                    /* Unbreakable long token wider than wrap_w: break cleanly on UTF-8 codepoint boundary */
                    uint32_t split = (uint32_t)ig_ta_utf8_next(s, hard_end, lp);
                    float sw = ig_measure_advance_px(ctx, s + lp, split - lp, fpx, mono);
                    while (split < w_end) {
                        uint32_t nxt = (uint32_t)ig_ta_utf8_next(s, hard_end, split);
                        float nw = ig_measure_advance_px(ctx, s + lp, nxt - lp, fpx, mono);
                        if (nw > eff_w + 0.25f) break;
                        split = nxt;
                        sw = nw;
                    }
                    last_fit = split;
                    last_w   = sw;
                    cur      = split;
                    break;
                }
                last_fit = w_end;
                last_w   = cand_w;
                cur      = w_end;
            }
            if (last_fit <= lp) {
                last_fit = (uint32_t)ig_ta_utf8_next(s, hard_end, lp);
                last_w   = ig_measure_advance_px(ctx, s + lp, last_fit - lp, fpx, mono);
            }
            uint32_t vis_end = last_fit;
            uint32_t nxt_s   = last_fit;
            if (nxt_s < hard_end) {
                while (nxt_s < hard_end && s[nxt_s] == ' ') nxt_s++;
                if (nxt_s == hard_end) {
                    nxt_s = next_after_hard;
                }
            } else {
                nxt_s = next_after_hard;
            }
            ta_push_vline(rt, lp, vis_end, nxt_s, last_w);
            lp = nxt_s;
            if (lp >= hard_end) break;
        }
        pos = next_after_hard;
        if (pos == len && hard_end < len && s[hard_end] == '\n') {
            ta_push_vline(rt, len, len, len, 0.0f);
        }
    }
    if (rt->line_count == 0u) {
        ta_push_vline(rt, 0u, 0u, 0u, 0.0f);
    }
}

uint32_t ig_ta_pos_to_vrow(const ig_ta_rt_t *rt, uint32_t byte_pos) {
    if (!rt || rt->line_count == 0u) return 0u;
    for (uint32_t r = 0u; r < rt->line_count; r++) {
        if (r + 1u == rt->line_count) return r;
        if (byte_pos < rt->lines[r].next_start) return r;
        if (byte_pos == rt->lines[r].byte_end &&
            rt->lines[r].next_start > rt->lines[r].byte_end) {
            return r;
        }
    }
    return rt->line_count - 1u;
}

uint32_t ig_ta_vrow_x_to_pos(ig_ctx_t *ctx, const ig_ta_rt_t *rt, const char *s,
                                 uint32_t vrow, float local_x, float fpx, bool mono) {
    if (!rt || rt->line_count == 0u) return 0u;
    if (vrow >= rt->line_count) vrow = rt->line_count - 1u;
    const ig_ta_vline_t *vl = &rt->lines[vrow];
    if (local_x <= 0.0f || vl->byte_end <= vl->byte_start) return vl->byte_start;
    uint32_t best = vl->byte_start;
    float best_d  = local_x;
    uint32_t p = vl->byte_start;
    while (p < vl->byte_end) {
        p = (uint32_t)ig_ta_utf8_next(s, vl->byte_end, p);
        float w = ig_measure_advance_px(ctx, s + vl->byte_start, p - vl->byte_start, fpx, mono);
        float d = fabsf(w - local_x);
        if (d < best_d) {
            best_d = d;
            best   = p;
        }
        if (w > local_x + fpx) break;
    }
    return best;
}

static void ta_ensure_slots(ig_ctx_t *ctx, ig_ta_rt_t *rt, uint32_t want) {
    if (rt->slot_count >= want) return;
    if (want > rt->slot_cap) {
        uint32_t ncap = rt->slot_cap ? rt->slot_cap * 2u : 8u;
        while (ncap < want) ncap *= 2u;
        ig_ta_slot_t *ns = (ig_ta_slot_t *)ig_mem_realloc(
            &rt->alloc, rt->slots, (size_t)ncap * sizeof(ig_ta_slot_t));
        if (!ns) return;
        rt->slots    = ns;
        rt->slot_cap = ncap;
    }
    bool pushed = false;
    if (!ig_scope_is_null(rt->owner_scope)) {
        ig_scope_push(ctx, rt->owner_scope);
        pushed = true;
    }
    while (rt->slot_count < want) {
        ig_ta_slot_t *sl = &rt->slots[rt->slot_count++];
        sl->sel_node = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, rt->canvas_box, sl->sel_node);
        {
            ig_layout_in_t sli = ig_layout_in_default();
            sli.display = IG_DISPLAY_NONE;
            sli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, sl->sel_node, &sli);
            ig_style_t sst = ig_style_default();
            sst.bg_kind        = IG_BG_SOLID;
            sst.bg_tok         = IG_TOK_SURFACE_TINTED;
            sst.radius         = ig_radii_all(3.0f);
            sst.z_index        = 1;
            sst.pointer_events = IG_PE_NONE;
            ig_node_set_style(ctx, sl->sel_node, &sst);
        }

        sl->txt_node = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_append(ctx, rt->canvas_box, sl->txt_node);
        {
            ig_layout_in_t tli = ig_layout_in_default();
            tli.display = IG_DISPLAY_NONE;
            tli.pos     = IG_POS_ABSOLUTE;
            ig_node_set_layout(ctx, sl->txt_node, &tli);
            ig_style_t tst = ig_style_default();
            tst.z_index        = 2;
            tst.pointer_events = IG_PE_NONE;
            ig_node_set_style(ctx, sl->txt_node, &tst);
        }
        ig_node_set_text_style(ctx, sl->txt_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_selectable(ctx, sl->txt_node, false);
        ig_node_set_text_fixed_box(ctx, sl->txt_node, true);
        ig_node_set_pointer_events(ctx, sl->txt_node, IG_PE_NONE);
    }
    if (pushed) ig_scope_pop(ctx);
}

void ig_ta_sync_border(ig_ctx_t *ctx, ig_ta_rt_t *rt) {
    uint32_t bidx = 0u;
    if (!ig_node_resolve(ctx, rt->box, &bidx)) return;
    bool focused = ig_node_eq(ig_focus_get(ctx), rt->box);
    uint8_t want_bd = (uint8_t)(focused ? IG_TOK_ACCENT_FG
                              : (rt->hovered ? IG_TOK_BORDER_STRONG : IG_TOK_BORDER_SUBTLE));
    float want_bw = focused ? 1.5f : 1.0f;
    if (ctx->nodes.style_hot[bidx].border_tok != want_bd ||
        fabsf(ctx->nodes.style_hot[bidx].border_w - want_bw) > 0.01f) {
        ctx->nodes.style_hot[bidx].border_tok = want_bd;
        ctx->nodes.style_hot[bidx].border_w   = want_bw;
        ig_node_mark_dirty(ctx, rt->box, IG_DIRTY_PAINT);
    }
}

float ig_ta_inner_wrap_w(ig_ctx_t *ctx, const ig_ta_rt_t *rt) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pad_x = rem * 0.65f;
    ig_rect_t cr = ig_node_rect(ctx, rt->canvas_box);
    if (cr.w > 24.0f) return cr.w - 4.0f;
    ig_rect_t br = ig_node_rect(ctx, rt->box);
    float gutter = 0.0f;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        gutter = ctx->nodes.layout_out[bidx].gutter_r;
    }
    if (br.w > pad_x * 2.0f + gutter + 16.0f) {
        return br.w - pad_x * 2.0f - gutter - 4.0f;
    }
    return rem * 20.0f;
}

float ig_ta_line_height(const ig_ctx_t *ctx, ig_node_t box, float fpx) {
    return ig_snap_phys_px(ceilf(fpx * 1.38f), ig_node_dpi_scale(ctx, box));
}

static void ta_sync_caret_and_scroll(ig_ctx_t *ctx, ig_ta_rt_t *rt, const char *vstr,
                                     uint32_t eff_cur, float fpx, float line_h,
                                     float lh_phys, float dpi, float pad_y,
                                     float content_h, uint32_t vis_rows, bool focused) {
    uint32_t crow = ig_ta_pos_to_vrow(rt, eff_cur);
    const ig_ta_vline_t *cvl = &rt->lines[crow];
    uint32_t cl_off = (eff_cur > cvl->byte_start)
                    ? ((eff_cur <= cvl->byte_end) ? (eff_cur - cvl->byte_start) : (cvl->byte_end - cvl->byte_start))
                    : 0u;
    float caret_x = (cl_off > 0u)
                  ? ig_measure_advance_px(ctx, vstr + cvl->byte_start, cl_off, fpx, rt->monospace)
                  : 0.0f;
    float caret_y = (dpi >= 0.5f) ? (((float)crow * lh_phys) / dpi) : ((float)crow * line_h);

    ig_rect_t brect = ig_node_rect(ctx, rt->box);
    rt->last_box_h = brect.h;
    float inner_h = (brect.h > pad_y * 2.0f + 4.0f) ? (brect.h - pad_y * 2.0f) : ((float)vis_rows * line_h);
    float sy = rt->scroll_y;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        sy = ctx->nodes.layout_out[bidx].scroll_y;
    }
    float max_sy = content_h > inner_h ? (content_h - inner_h) : 0.0f;
    if (focused) {
        if (caret_y < sy) sy = caret_y;
        if (caret_y + line_h > sy + inner_h) sy = caret_y + line_h - inner_h;
    }
    if (sy > max_sy) sy = max_sy;
    if (sy < 0.0f)   sy = 0.0f;
    rt->scroll_y = sy;
    ig_node_set_scroll(ctx, rt->box, 0.0f, sy);

    uint32_t cidx = 0u;
    if (ig_node_resolve(ctx, rt->caret_node, &cidx)) {
        if (focused && !rt->disabled && !rt->read_only) {
            ctx->ime_caret_node = rt->caret_node;
            ig_layout_hot_t *cli = &ctx->nodes.layout_hot[cidx];
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cidx);
            cli->display = (uint8_t)IG_DISPLAY_FLEX;
            if (clx) {
                clx->inset_x = ig_px(caret_x > 0.8f ? (caret_x - 0.8f) : 0.0f);
                clx->inset_y = ig_px(caret_y + 1.0f);
            }
            ig_lh_set_w(cli, ig_px(1.6f));
            ig_lh_set_h(cli, ig_px(fmaxf(10.0f, line_h - 2.0f)));
            ig_node_mark_dirty(ctx, rt->caret_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        } else {
            ig_node_set_display(ctx, rt->caret_node, IG_DISPLAY_NONE);
        }
    }
}

void ig_ta_sync_view(ig_ctx_t *ctx, ig_ta_rt_t *rt) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->box)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem    = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float fpx    = rt->monospace ? tok->fs_code : tok->fs_body;
    float dpi    = ig_node_dpi_scale(ctx, rt->box);
    float raw_lh = ceilf(fpx * 1.38f);
    float lh_phys = (dpi >= 0.5f) ? roundf(raw_lh * dpi) : raw_lh;
    float line_h = ig_ta_line_height(ctx, rt->box, fpx);
    float pad_y  = ceilf(rem * 0.45f);
    rt->last_dpi = dpi;

    ig_ta_sync_border(ctx, rt);

    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);

    uint32_t pre_cur = 0u;
    const char *pre = ig_doc_preedit(ctx, rt->doc, &pre_cur);
    size_t pre_len  = pre ? strlen(pre) : 0u;
    uint32_t cur    = ig_doc_cursor(ctx, rt->doc);
    uint32_t lo = 0u, hi = 0u;
    ig_doc_get_selection(ctx, rt->doc, &lo, &hi);
    bool focused = ig_node_eq(ig_focus_get(ctx), rt->box);

    /* Build combined visual string (inserting IME preedit inline when active) */
    ig_str_buf_t vis;
    ig_str_buf_init(&vis, ctx->alloc);
    uint32_t eff_cur = cur;
    uint32_t pre_start = 0u;
    if (pre_len > 0u) {
        uint32_t ins = cur <= txt.len ? cur : (uint32_t)txt.len;
        pre_start = ins;
        if (ins > 0u) (void)ig_str_buf_append(&vis, txt.data, ins);
        (void)ig_str_buf_append(&vis, pre, pre_len);
        if (ins < txt.len) (void)ig_str_buf_append(&vis, txt.data + ins, txt.len - ins);
        uint32_t pre_adv = pre_cur <= pre_len ? pre_cur : (uint32_t)pre_len;
        eff_cur = ins + pre_adv;
    } else if (txt.len > 0u) {
        (void)ig_str_buf_append(&vis, txt.data, txt.len);
    }

    float wrap_w = ig_ta_inner_wrap_w(ctx, rt);
    rt->last_wrap_w = wrap_w;
    ig_ta_build_vlines(ctx, rt, ig_str_buf_cstr(&vis), (uint32_t)vis.len, fpx, rt->monospace, wrap_w);

    uint32_t lcnt = rt->line_count > 0u ? rt->line_count : 1u;
    uint32_t vis_rows = lcnt;
    if (vis_rows < rt->min_rows) vis_rows = rt->min_rows;
    if (vis_rows > rt->max_rows) vis_rows = rt->max_rows;

    float min_box_h = (float)rt->min_rows * line_h + pad_y * 2.0f;
    float max_box_h = (float)rt->max_rows * line_h + pad_y * 2.0f;
    float content_h = (float)lcnt * line_h;
    if (content_h < (float)rt->min_rows * line_h) content_h = (float)rt->min_rows * line_h;

    /* Update outer box min_h/max_h (rem/font-zoom responsive) and canvas height */
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        ig_layout_ext_t *blx = ig_node_layout_ext_ensure(ctx, bidx);
        if (blx) {
            if (fabsf(ig_len_val(blx->min_h) - min_box_h) > 0.5f || ig_len_unit(blx->min_h) != IG_LEN_PX ||
                fabsf(ig_len_val(blx->max_h) - max_box_h) > 0.5f || ig_len_unit(blx->max_h) != IG_LEN_PX) {
                blx->min_h = ig_px(min_box_h);
                blx->max_h = ig_px(max_box_h);
                ig_node_mark_dirty(ctx, rt->box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            }
        }
    }
    uint32_t cvidx = 0u;
    if (ig_node_resolve(ctx, rt->canvas_box, &cvidx)) {
        ig_layout_hot_t *cvlh = &ctx->nodes.layout_hot[cvidx];
        if (fabsf(cvlh->height_val - content_h) > 0.5f || cvlh->height_u != (uint8_t)IG_LEN_PX) {
            ig_lh_set_h(cvlh, ig_px(content_h));
            ig_node_mark_dirty(ctx, rt->canvas_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
    }

    /* Placeholder visibility */
    bool is_empty = (vis.len == 0u);
    if (is_empty) {
        ig_node_set_display(ctx, rt->ph_node, IG_DISPLAY_FLEX);
        ig_node_set_text_style(ctx, rt->ph_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0), true);
        ig_node_set_text(ctx, rt->ph_node, rt->placeholder ? rt->placeholder : "");
    } else {
        ig_node_set_display(ctx, rt->ph_node, IG_DISPLAY_NONE);
    }

    /* Populate visual line slots */
    uint32_t need_slots = is_empty ? 0u : lcnt;
    ta_ensure_slots(ctx, rt, need_slots);
    const char *vstr = ig_str_buf_cstr(&vis);
    for (uint32_t r = 0u; r < rt->slot_count; r++) {
        ig_ta_slot_t *sl = &rt->slots[r];
        if (r >= need_slots) {
            ig_node_set_display(ctx, sl->txt_node, IG_DISPLAY_NONE);
            ig_node_set_display(ctx, sl->sel_node, IG_DISPLAY_NONE);
            continue;
        }
        const ig_ta_vline_t *vl = &rt->lines[r];
        float ly = (dpi >= 0.5f) ? (((float)r * lh_phys) / dpi) : ((float)r * line_h);

        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, sl->txt_node, &tidx)) {
            ig_layout_hot_t *tli = &ctx->nodes.layout_hot[tidx];
            ig_layout_ext_t *tlx = ig_node_layout_ext_ensure(ctx, tidx);
            tli->display = (uint8_t)IG_DISPLAY_FLEX;
            if (tlx) {
                tlx->inset_x = ig_px(0.0f);
                tlx->inset_y = ig_px(ly);
            }
            ig_lh_set_h(tli, ig_px(line_h));
        }
        uint32_t seg_len = vl->byte_end > vl->byte_start ? (vl->byte_end - vl->byte_start) : 0u;
        ig_node_set_text_style(ctx, sl->txt_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_n(ctx, sl->txt_node, vstr + vl->byte_start, seg_len);
        ig_node_set_user_id(ctx, sl->txt_node, ((uint64_t)1u << 63) | (uint64_t)vl->byte_start);
        if (pre_len > 0u && pre_start < vl->byte_end && pre_start + pre_len > vl->byte_start) {
            uint32_t ps0 = pre_start > vl->byte_start ? (pre_start - vl->byte_start) : 0u;
            uint32_t ps1 = (pre_start + (uint32_t)pre_len < vl->byte_end)
                         ? (pre_start + (uint32_t)pre_len - vl->byte_start) : seg_len;
            if (ps1 > ps0) {
                ig_text_span_t sp;
                memset(&sp, 0, sizeof(sp));
                sp.start     = ps0;
                sp.len       = ps1 - ps0;
                sp.fg_tok    = IG_TOK_ACCENT_FG;
                sp.underline = true;
                sp.monospace = rt->monospace;
                ig_node_set_text_spans(ctx, sl->txt_node, &sp, 1u);
            } else {
                ig_node_set_text_spans(ctx, sl->txt_node, NULL, 0u);
            }
        } else {
            ig_node_set_text_spans(ctx, sl->txt_node, NULL, 0u);
        }
        ig_node_mark_dirty(ctx, sl->txt_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);

        /* Multi-line selection highlight box for this visual line */
        uint32_t sidx = 0u;
        if (ig_node_resolve(ctx, sl->sel_node, &sidx)) {
            if (focused && pre_len == 0u && hi > lo &&
                hi > vl->byte_start && lo < vl->next_start) {
                uint32_t s0 = lo > vl->byte_start ? lo : vl->byte_start;
                uint32_t s1 = hi < vl->byte_end ? hi : vl->byte_end;
                float x0 = (s0 > vl->byte_start)
                         ? ig_measure_advance_px(ctx, vstr + vl->byte_start, s0 - vl->byte_start, fpx, rt->monospace)
                         : 0.0f;
                float x1 = (s1 > vl->byte_start)
                         ? ig_measure_advance_px(ctx, vstr + vl->byte_start, s1 - vl->byte_start, fpx, rt->monospace)
                         : 0.0f;
                if (hi >= vl->next_start && vl->next_start > vl->byte_end) {
                    x1 += fpx * 0.35f; /* show newline selection pill */
                }
                if (x1 < x0 + 4.0f) x1 = x0 + 4.0f;
                ig_layout_hot_t *sli = &ctx->nodes.layout_hot[sidx];
                ig_layout_ext_t *slx = ig_node_layout_ext_ensure(ctx, sidx);
                sli->display = (uint8_t)IG_DISPLAY_FLEX;
                if (slx) {
                    slx->inset_x = ig_px(x0);
                    slx->inset_y = ig_px(ly);
                }
                ig_lh_set_w(sli, ig_px(x1 - x0));
                ig_lh_set_h(sli, ig_px(line_h));
                ig_node_mark_dirty(ctx, sl->sel_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            } else {
                ig_node_set_display(ctx, sl->sel_node, IG_DISPLAY_NONE);
            }
        }
    }

    /* Caret placement + auto-scroll into view */
    ta_sync_caret_and_scroll(ctx, rt, vstr, eff_cur, fpx, line_h, lh_phys, dpi,
                             pad_y, content_h, vis_rows, focused);

    ig_a11y_set_value_str(ctx, rt->box, ig_str_buf_cstr(&txt));
    if (!ig_sig_is_null(rt->value_sig) && !rt->syncing_sig) {
        rt->syncing_sig = true;
        ig_sig_set_str(ctx, rt->value_sig, ig_str_buf_cstr(&txt));
        rt->syncing_sig = false;
    }
    ig_str_buf_free(&vis);
    ig_str_buf_free(&txt);
}

