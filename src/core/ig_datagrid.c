#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 100k-Row Virtualized Reactive DataGrid ==================== */

typedef struct {
    char            title[64];
    bool            fixed;          /* true = explicit width_rem; false = flex */
    float           width_rem;      /* current width in rem when fixed */
    float           flex;           /* flex weight when !fixed */
    float           min_width_rem;
    float           max_width_rem;
    ig_text_align_t align;
    bool            sortable;
    bool            resizable;
    ig_node_t       hdr_cell;
    ig_node_t       hdr_btn;
    ig_node_t       hdr_icon;
    ig_node_t       resize_handle;
    ig_node_t       resize_bar;
} ig_dg_col_rt_t;

typedef struct ig_dg_cell_bind ig_dg_cell_bind_t;

typedef struct {
    ig_node_t          row_node;
    ig_node_t         *cell_nodes;
    ig_node_t         *cell_text_nodes;
    ig_sig_t          *cell_sigs;
    ig_effect_t       *cell_effs;
    ig_dg_cell_bind_t *cell_binds;
    uint32_t           row_index;
    bool               active;
    bool               bound;
} ig_dg_slot_t;

typedef struct {
    ig_data_grid_t *dg;
    uint32_t        idx;
} ig_dg_idx_ud_t;

struct ig_dg_cell_bind {
    ig_data_grid_t *dg;
    uint32_t        slot_idx;
    uint32_t        col_idx;
    ig_sig_t        sig;
};

struct ig_data_grid {
    ig_alloc_t                alloc;
    ig_ctx_t                 *ctx;
    ig_scope_t                owner_scope;
    ig_node_t                 root;
    ig_node_t                 inner;
    ig_node_t                 header_row;
    ig_node_t                 viewport;
    ig_node_t                 spacer;

    ig_dg_col_rt_t           *cols;
    uint32_t                  col_count;

    ig_sig_t                  row_count_sig;
    uint32_t                  static_row_count;
    ig_sig_t                  sel_sig;
    ig_sig_t                  sort_col_sig;
    ig_sig_t                  sort_asc_sig;
    ig_sig_t                  data_ver_sig;

    float                     row_height_rem;
    uint32_t                  overscan;

    ig_data_grid_bind_row_fn  on_bind_row;
    ig_data_grid_cell_text_fn get_cell_text;
    ig_data_grid_sort_fn      on_sort;
    ig_data_grid_select_fn    on_select;
    ig_data_grid_select_fn    on_activate;
    ig_data_grid_resize_fn    on_col_resize;
    void                     *ud;

    ig_dg_slot_t             *pool;
    uint32_t                  pool_cap;
    uint32_t                  mounted_count;
    uint32_t                  first_vis;
    uint32_t                  last_vis;
    float                     last_view_h;
    float                     last_rem_px;
    uint32_t                  last_total;
    bool                      has_synced;

    int32_t                   hover_slot;

    /* Interactive column resize drag state */
    bool                      resizing;
    uint32_t                  resize_col;
    float                     resize_start_x;
    float                     resize_start_w_px;
};

/* ==================== Helpers ==================== */

static uint32_t ig_dg_total_rows(ig_ctx_t *ctx, const ig_data_grid_t *dg) {
    if (!dg) return 0u;
    if (!ig_sig_is_null(dg->row_count_sig)) {
        int32_t v = ig_sig_get_i32(ctx, dg->row_count_sig);
        return v > 0 ? (uint32_t)v : 0u;
    }
    return dg->static_row_count;
}

static float ig_dg_total_min_w_rem(const ig_data_grid_t *dg) {
    float sum = 0.75f + 1.25f; /* row horizontal padding (2 * 0.35rem) + vertical scrollbar auto_gutter reserve */
    for (uint32_t c = 0u; c < dg->col_count; c++) {
        float w = dg->cols[c].fixed ? dg->cols[c].width_rem : dg->cols[c].min_width_rem;
        if (w < dg->cols[c].min_width_rem) w = dg->cols[c].min_width_rem;
        sum += w;
        if (dg->cols[c].resizable) sum += 0.40f;
    }
    return sum > 1.0f ? sum : 8.0f;
}

static void ig_dg_apply_col_layout_to_node(ig_ctx_t *ctx, ig_node_t node, const ig_dg_col_rt_t *col) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_layout_hot_t *lh = &ctx->nodes.layout_hot[idx];
    ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, idx);
    if (col->fixed) {
        ig_lh_set_w(lh, ig_rem(col->width_rem));
        lh->flex_grow   = 0.0f;
        lh->flex_shrink = 0.0f;
        if (lx) {
            lx->min_w = ig_rem(col->min_width_rem);
            lx->max_w = ig_rem(col->max_width_rem);
        }
    } else {
        float fw = col->flex > 0.0f ? col->flex : 1.0f;
        ig_lh_set_w(lh, ig_grow(fw));
        lh->flex_grow   = fw;
        lh->flex_shrink = 1.0f;
        if (lx) {
            lx->min_w = ig_rem(col->min_width_rem);
            lx->max_w = ig_auto();
        }
    }
    ig_node_mark_dirty(ctx, node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
}

static void ig_dg_update_inner_min_w(ig_ctx_t *ctx, ig_data_grid_t *dg) {
    uint32_t iidx = 0u;
    if (!ig_node_resolve(ctx, dg->inner, &iidx)) return;
    ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, iidx);
    if (lx) {
        float mw = ig_dg_total_min_w_rem(dg);
        if (ig_len_unit(lx->min_w) != IG_LEN_REM || fabsf(ig_len_val(lx->min_w) - mw) > 0.01f) {
            lx->min_w = ig_rem(mw);
            ig_node_mark_dirty(ctx, dg->inner, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
    }
}

static void ig_dg_paint_slot_bg(ig_ctx_t *ctx, ig_data_grid_t *dg, uint32_t sidx, int32_t sel_row) {
    if (!ctx || !dg || sidx >= dg->pool_cap) return;
    const ig_dg_slot_t *sl = &dg->pool[sidx];
    if (!sl->active || !ig_node_is_alive(ctx, sl->row_node)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!tok) return;

    bool is_sel = (sel_row >= 0 && (uint32_t)sel_row == sl->row_index);
    bool is_hov = ((int32_t)sidx == dg->hover_slot);
    if (is_sel) {
        ig_node_set_bg_tok(ctx, sl->row_node, IG_TOK_SURFACE_TINTED);
    } else if (is_hov) {
        ig_node_set_bg_color(ctx, sl->row_node,
                             ig_rgba_a(tok->surface_elevated, tok->is_dark ? 0.72f : 0.78f));
    } else if ((sl->row_index & 1u) != 0u) {
        ig_node_set_bg_color(ctx, sl->row_node,
                             ig_rgba_a(tok->surface_elevated, tok->is_dark ? 0.34f : 0.42f));
    } else {
        ig_node_set_bg_tok(ctx, sl->row_node, IG_TOK_NONE);
    }
    ig_a11y_set_states(ctx, sl->row_node, IG_A11Y_STATE_SELECTED, is_sel);
}

static void ig_dg_slot_clear_cell_effs(ig_ctx_t *ctx, ig_data_grid_t *dg, ig_dg_slot_t *sl) {
    if (!ctx || !dg || !sl || !sl->cell_effs) return;
    for (uint32_t c = 0u; c < dg->col_count; c++) {
        if (!ig_effect_is_null(sl->cell_effs[c])) {
            ig_effect_dispose(ctx, sl->cell_effs[c]);
            sl->cell_effs[c] = IG_EFFECT_NULL;
        }
        sl->cell_sigs[c] = IG_SIG_NULL;
    }
}

static void ig_dg_bind_slot(ig_ctx_t *ctx, ig_data_grid_t *dg, uint32_t sidx,
                            uint32_t row_index, int32_t sel_row, bool force_rebind) {
    if (!ctx || !dg || sidx >= dg->pool_cap) return;
    ig_dg_slot_t *sl = &dg->pool[sidx];
    bool row_changed = (!sl->bound || sl->row_index != row_index);
    if (!row_changed && !force_rebind) {
        ig_dg_paint_slot_bg(ctx, dg, sidx, sel_row);
        return;
    }

    if (row_changed) {
        ig_dg_slot_clear_cell_effs(ctx, dg, sl);
    }
    sl->row_index = row_index;
    sl->bound     = true;

    /* Position row in rem so runtime font zoom scales seamlessly */
    uint32_t nidx = 0u;
    if (ig_node_resolve(ctx, sl->row_node, &nidx)) {
        float y_rem = (float)row_index * dg->row_height_rem;
        ig_layout_hot_t *rli = &ctx->nodes.layout_hot[nidx];
        ig_layout_ext_t *rlx = ig_node_layout_ext_ensure(ctx, nidx);
        bool dirty_geo = false;
        if (rli->display != (uint8_t)IG_DISPLAY_FLEX) {
            rli->display = (uint8_t)IG_DISPLAY_FLEX;
            dirty_geo = true;
        }
        if (rlx && (ig_len_unit(rlx->inset_y) != IG_LEN_REM || fabsf(ig_len_val(rlx->inset_y) - y_rem) > 0.001f)) {
            rlx->inset_y = ig_rem(y_rem);
            dirty_geo = true;
        }
        if (rli->height_u != (uint8_t)IG_LEN_REM || fabsf(rli->height_val - dg->row_height_rem) > 0.001f) {
            ig_lh_set_h(rli, ig_rem(dg->row_height_rem));
            dirty_geo = true;
        }
        if (dirty_geo) ig_node_mark_dirty(ctx, sl->row_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }

    if (dg->get_cell_text) {
        char buf[256];
        for (uint32_t c = 0u; c < dg->col_count; c++) {
            buf[0] = '\0';
            dg->get_cell_text(row_index, c, buf, sizeof(buf), dg->ud);
            ig_node_set_text(ctx, sl->cell_text_nodes[c], buf);
        }
    }

    if (dg->on_bind_row) {
        ig_data_grid_row_t view;
        view.grid            = dg;
        view.slot_idx        = sidx;
        view.row_index       = row_index;
        view.col_count       = dg->col_count;
        view.selected        = (sel_row >= 0 && (uint32_t)sel_row == row_index);
        view.row_node        = sl->row_node;
        view.cell_nodes      = sl->cell_nodes;
        view.cell_text_nodes = sl->cell_text_nodes;
        dg->on_bind_row(ctx, &view, row_index, dg->ud);
    }

    ig_dg_paint_slot_bg(ctx, dg, sidx, sel_row);
}

/* ==================== Pooled Row Creation ==================== */

static void ig_dg_row_enter(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->pool_cap) return;
    u->dg->hover_slot = (int32_t)u->idx;
    int32_t sel = ig_sig_get_i32(ev->ctx, u->dg->sel_sig);
    ig_dg_paint_slot_bg(ev->ctx, u->dg, u->idx, sel);
}

static void ig_dg_row_leave(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->pool_cap) return;
    if (u->dg->hover_slot == (int32_t)u->idx) u->dg->hover_slot = -1;
    int32_t sel = ig_sig_get_i32(ev->ctx, u->dg->sel_sig);
    ig_dg_paint_slot_bg(ev->ctx, u->dg, u->idx, sel);
}

static void ig_dg_row_click(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->pool_cap) return;
    ig_data_grid_t *dg = u->dg;
    if (!dg->pool[u->idx].active) return;
    int32_t ridx = (int32_t)dg->pool[u->idx].row_index;
    ig_node_t root = dg->root;
    ig_data_grid_select_fn on_sel = dg->on_select;
    void *cud = dg->ud;
    ig_focus_set(ev->ctx, dg->viewport);
    ig_sig_set_i32(ev->ctx, dg->sel_sig, ridx);
    if (on_sel && ig_node_is_alive(ev->ctx, root)) on_sel(ev->ctx, ridx, cud);
}

static bool ig_dg_ensure_pool(ig_ctx_t *ctx, ig_data_grid_t *dg, uint32_t need) {
    if (need <= dg->pool_cap) return true;
    ig_dg_slot_t *np = (ig_dg_slot_t *)ig_mem_realloc(
        &dg->alloc, dg->pool, (size_t)need * sizeof(ig_dg_slot_t));
    if (!np) return false;
    memset(np + dg->pool_cap, 0, (size_t)(need - dg->pool_cap) * sizeof(ig_dg_slot_t));
    dg->pool = np;

    ig_scope_push(ctx, dg->owner_scope);
    for (uint32_t s = dg->pool_cap; s < need; s++) {
        ig_dg_slot_t *sl = &dg->pool[s];
        sl->cell_nodes      = (ig_node_t *)ig_mem_calloc(&dg->alloc, dg->col_count, sizeof(ig_node_t));
        sl->cell_text_nodes = (ig_node_t *)ig_mem_calloc(&dg->alloc, dg->col_count, sizeof(ig_node_t));
        sl->cell_sigs       = (ig_sig_t *)ig_mem_calloc(&dg->alloc, dg->col_count, sizeof(ig_sig_t));
        sl->cell_effs       = (ig_effect_t *)ig_mem_calloc(&dg->alloc, dg->col_count, sizeof(ig_effect_t));
        sl->cell_binds      = (ig_dg_cell_bind_t *)ig_mem_calloc(&dg->alloc, dg->col_count, sizeof(ig_dg_cell_bind_t));
        if (!sl->cell_nodes || !sl->cell_text_nodes || !sl->cell_sigs || !sl->cell_effs || !sl->cell_binds) {
            ig_mem_free(&dg->alloc, sl->cell_nodes);      sl->cell_nodes = NULL;
            ig_mem_free(&dg->alloc, sl->cell_text_nodes); sl->cell_text_nodes = NULL;
            ig_mem_free(&dg->alloc, sl->cell_sigs);       sl->cell_sigs = NULL;
            ig_mem_free(&dg->alloc, sl->cell_effs);       sl->cell_effs = NULL;
            ig_mem_free(&dg->alloc, sl->cell_binds);      sl->cell_binds = NULL;
            dg->pool_cap = s;
            ig_scope_pop(ctx);
            return false;
        }

        ig_node_t row = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t li = ig_layout_in_default();
        li.display     = IG_DISPLAY_NONE;
        li.dir         = IG_DIR_ROW;
        li.align_items = IG_CENTER;
        li.pos         = IG_POS_ABSOLUTE;
        li.inset_x     = ig_px(0.0f);
        li.inset_y     = ig_rem(0.0f);
        li.width       = ig_pct(100.0f);
        li.height      = ig_rem(dg->row_height_rem);
        li.pad         = ig_pad_xy_rem(0.35f, 0.0f);
        li.clip_overflow = true;
        ig_node_set_layout(ctx, row, &li);

        ig_style_t rst = ig_style_default();
        rst.cursor = IG_CURSOR_POINTER;
        ig_node_set_style(ctx, row, &rst);
        ig_a11y_set_role(ctx, row, IG_A11Y_ROLE_ROW);
        ig_node_append(ctx, dg->spacer, row);

        for (uint32_t c = 0u; c < dg->col_count; c++) {
            ig_node_t cell = ig_node_create(ctx, IG_NODE_BOX);
            ig_layout_in_t cli = ig_layout_in_default();
            cli.dir           = IG_DIR_ROW;
            cli.align_items   = IG_CENTER;
            cli.pad           = ig_pad_xy_rem(0.65f, 0.0f);
            cli.height        = ig_pct(100.0f);
            cli.clip_overflow = true;
            ig_node_set_layout(ctx, cell, &cli);
            ig_dg_apply_col_layout_to_node(ctx, cell, &dg->cols[c]);
            ig_a11y_set_role(ctx, cell, IG_A11Y_ROLE_CELL);
            ig_node_append(ctx, row, cell);

            ig_node_t tn = ig_node_create(ctx, IG_NODE_TEXT);
            ig_layout_in_t tli = ig_layout_in_default();
            tli.width = ig_pct(100.0f);
            ig_node_set_layout(ctx, tn, &tli);
            ig_node_set_text_style(ctx, tn, IG_TYPE_SMALL,
                                   (c == 0u) ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                                   ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text_align(ctx, tn, dg->cols[c].align);
            ig_node_set_text_overflow(ctx, tn, IG_TEXT_ELLIPSIS);
            ig_node_set_text_fixed_box(ctx, tn, true);
            ig_node_set_text(ctx, tn, "");
            ig_node_append(ctx, cell, tn);

            sl->cell_nodes[c]      = cell;
            sl->cell_text_nodes[c] = tn;

            /* Spacer matching header resize handle so cell columns align 1:1 with headers */
            if (dg->cols[c].resizable) {
                ig_node_t gap_pad = ig_node_create(ctx, IG_NODE_BOX);
                ig_layout_in_t gli = ig_layout_in_default();
                gli.width       = ig_rem(0.40f);
                gli.height      = ig_pct(100.0f);
                gli.flex_shrink = 0.0f;
                ig_node_set_layout(ctx, gap_pad, &gli);
                ig_node_set_pointer_events(ctx, gap_pad, IG_PE_NONE);
                ig_node_append(ctx, row, gap_pad);
            }
        }

        sl->row_node = row;
        sl->active   = false;
        sl->bound    = false;

        ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ig_scope_alloc(ctx, sizeof(ig_dg_idx_ud_t));
        if (u) {
            u->dg  = dg;
            u->idx = s;
            ig_node_on(ctx, row, IG_EV_POINTER_ENTER, false, ig_dg_row_enter, u);
            ig_node_on(ctx, row, IG_EV_POINTER_LEAVE, false, ig_dg_row_leave, u);
            ig_node_on(ctx, row, IG_EV_CLICK,         false, ig_dg_row_click, u);
        }
    }
    ig_scope_pop(ctx);
    dg->pool_cap = need;
    return true;
}

/* ==================== Core Virtual Sync (O(visible), 0 Node Churn) ==================== */

static void ig_dg_sync_internal(ig_ctx_t *ctx, ig_data_grid_t *dg, bool force_rebind) {
    if (!ctx || !dg) return;
    uint32_t vidx = 0u, sidx = 0u;
    if (!ig_node_resolve(ctx, dg->viewport, &vidx) ||
        !ig_node_resolve(ctx, dg->spacer, &sidx)) return;

    uint32_t total = ig_dg_total_rows(ctx, dg);
    float rem      = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float row_h    = fmaxf(1.0f, dg->row_height_rem * rem);

    dg->has_synced  = true;
    dg->last_total  = total;
    dg->last_rem_px = rem;

    /* Update virtual spacer height in rem */
    float tot_rem = (float)total * dg->row_height_rem;
    if (ctx->nodes.layout_hot[sidx].height_u != (uint8_t)IG_LEN_REM ||
        fabsf(ctx->nodes.layout_hot[sidx].height_val - tot_rem) > 0.01f) {
        ig_lh_set_h(&ctx->nodes.layout_hot[sidx], ig_rem(tot_rem));
        ig_lh_set_w(&ctx->nodes.layout_hot[sidx], ig_pct(100.0f));
        ig_node_mark_dirty(ctx, dg->spacer, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }

    float scroll_y   = ctx->nodes.layout_out[vidx].scroll_y;
    float raw_view_h = ctx->nodes.layout_out[vidx].rect.h;
    float view_h     = raw_view_h > 1.0f ? raw_view_h : (14.0f * rem);
    dg->last_view_h  = raw_view_h;

    uint32_t first = 0u, last = 0u;
    if (total > 0u) {
        float sy_pos       = (isfinite(scroll_y) && scroll_y > 0.0f) ? scroll_y : 0.0f;
        float rf           = floorf(sy_pos / row_h);
        float rl           = ceilf((sy_pos + view_h) / row_h);
        uint32_t raw_first = (isfinite(rf) && rf > 0.0f) ? (rf >= (float)total ? total - 1u : (uint32_t)rf) : 0u;
        uint32_t raw_last  = (isfinite(rl) && rl > 0.0f) ? (rl >= (float)total ? total - 1u : (uint32_t)rl) : 0u;
        first = raw_first > dg->overscan ? (raw_first - dg->overscan) : 0u;
        last  = (total > dg->overscan && raw_last <= total - 1u - dg->overscan)
              ? (raw_last + dg->overscan)
              : (total - 1u);
        if (last >= total) last = total - 1u;
        if (first > last) first = last;
    }

    dg->first_vis = first;
    dg->last_vis  = total > 0u ? last : 0u;

    uint32_t want_n = total > 0u ? (last - first + 1u) : 0u;
    if (!ig_dg_ensure_pool(ctx, dg, want_n)) return;

    ig_untrack_begin(ctx);
    int32_t sel_row = ig_sig_get_i32(ctx, dg->sel_sig);

    /* Phase 1: keep any already-mounted slots whose row_index is still in [first..last] */
    for (uint32_t s = 0u; s < dg->pool_cap; s++) {
        ig_dg_slot_t *sl = &dg->pool[s];
        if (sl->active && total > 0u && sl->row_index >= first && sl->row_index <= last) {
            /* Keep in place */
        } else if (sl->active) {
            sl->active = false;
        }
    }

    /* Phase 2: assign every row in [first..last] not yet kept to a free pooled slot */
    for (uint32_t ri = first; want_n > 0u && ri <= last; ri++) {
        uint32_t kept_slot = IG_INVALID_IDX;
        for (uint32_t s = 0u; s < dg->pool_cap; s++) {
            if (dg->pool[s].active && dg->pool[s].row_index == ri) {
                kept_slot = s;
                break;
            }
        }
        if (kept_slot != IG_INVALID_IDX) {
            ig_dg_bind_slot(ctx, dg, kept_slot, ri, sel_row, force_rebind);
        } else {
            uint32_t free_slot = IG_INVALID_IDX;
            for (uint32_t s = 0u; s < dg->pool_cap; s++) {
                if (!dg->pool[s].active) { free_slot = s; break; }
            }
            if (free_slot != IG_INVALID_IDX) {
                dg->pool[free_slot].active = true;
                ig_dg_bind_slot(ctx, dg, free_slot, ri, sel_row, true);
            }
        }
    }

    /* Phase 3: hide any excess pooled slots */
    uint32_t active_cnt = 0u;
    for (uint32_t s = 0u; s < dg->pool_cap; s++) {
        if (dg->pool[s].active) {
            active_cnt++;
        } else {
            ig_dg_slot_clear_cell_effs(ctx, dg, &dg->pool[s]);
            dg->pool[s].bound = false;
            if (ig_node_is_alive(ctx, dg->pool[s].row_node)) {
                ig_node_set_display(ctx, dg->pool[s].row_node, IG_DISPLAY_NONE);
            }
        }
    }
    dg->mounted_count = active_cnt;
    ig_untrack_end(ctx);
}

/* ==================== Fine-Grained Reactive Cell Helpers ==================== */

static void ig_dg_cell_bind_run(ig_ctx_t *ctx, void *ud) {
    ig_dg_cell_bind_t *b = (ig_dg_cell_bind_t *)ud;
    if (!b || !b->dg || b->slot_idx >= b->dg->pool_cap || b->col_idx >= b->dg->col_count) return;
    ig_dg_slot_t *sl = &b->dg->pool[b->slot_idx];
    if (!sl->active) return;
    const char *txt = ig_sig_get_str(ctx, b->sig);
    ig_node_t tn = sl->cell_text_nodes[b->col_idx];
    if (ig_node_is_alive(ctx, tn)) {
        ig_node_set_text(ctx, tn, txt ? txt : "");
    }
}

void ig_data_grid_cell_set_text(ig_ctx_t *ctx, const ig_data_grid_row_t *row,
                                uint32_t col, const char *text) {
    if (!ctx || !row || col >= row->col_count) return;
    ig_node_set_text(ctx, row->cell_text_nodes[col], text ? text : "");
}

void ig_data_grid_cell_set_fg_tok(ig_ctx_t *ctx, const ig_data_grid_row_t *row,
                                  uint32_t col, ig_color_tok_t fg_tok) {
    if (!ctx || !row || col >= row->col_count) return;
    ig_node_set_fg_tok(ctx, row->cell_text_nodes[col], fg_tok);
}

void ig_data_grid_cell_bind_sig(ig_ctx_t *ctx, const ig_data_grid_row_t *row,
                                uint32_t col, ig_sig_t str_sig) {
    if (!ctx || !row || !row->grid || col >= row->col_count) return;
    ig_data_grid_t *dg = row->grid;
    if (row->slot_idx >= dg->pool_cap) return;
    ig_dg_slot_t *sl = &dg->pool[row->slot_idx];

    if (ig_sig_eq(sl->cell_sigs[col], str_sig) && !ig_effect_is_null(sl->cell_effs[col])) {
        return; /* Already bound to this exact signal — 0 churn! */
    }
    if (!ig_effect_is_null(sl->cell_effs[col])) {
        ig_effect_dispose(ctx, sl->cell_effs[col]);
        sl->cell_effs[col] = IG_EFFECT_NULL;
    }
    sl->cell_sigs[col] = str_sig;
    if (ig_sig_is_null(str_sig)) return;

    if (!sl->cell_binds) return;
    ig_dg_cell_bind_t *b = &sl->cell_binds[col];
    b->dg       = dg;
    b->slot_idx = row->slot_idx;
    b->col_idx  = col;
    b->sig      = str_sig;

    ig_scope_push(ctx, dg->owner_scope);
    sl->cell_effs[col] = ig_effect_create(ctx, ig_dg_cell_bind_run, b);
    ig_scope_pop(ctx);
}

/* ==================== Header Sort, Drag Resize & Keyboard Navigation ==================== */

static void ig_dg_sync_sort_icons(ig_ctx_t *ctx, void *ud) {
    ig_data_grid_t *dg = (ig_data_grid_t *)ud;
    if (!dg) return;
    int32_t scol = ig_sig_get_i32(ctx, dg->sort_col_sig);
    bool    sasc = ig_sig_get_bool(ctx, dg->sort_asc_sig);
    for (uint32_t c = 0u; c < dg->col_count; c++) {
        bool active = ((int32_t)c == scol);
        if (dg->cols[c].sortable && ig_node_is_alive(ctx, dg->cols[c].hdr_btn)) {
            char albl[96];
            if (active) {
                snprintf(albl, sizeof(albl), "%s, sorted %s",
                         dg->cols[c].title, sasc ? "ascending" : "descending");
                ig_a11y_set_value_str(ctx, dg->cols[c].hdr_btn, sasc ? "ascending" : "descending");
            } else {
                snprintf(albl, sizeof(albl), "%s, sortable", dg->cols[c].title);
                ig_a11y_set_value_str(ctx, dg->cols[c].hdr_btn, "none");
            }
            ig_a11y_set_label(ctx, dg->cols[c].hdr_btn, albl);
        }
        ig_node_t ic = dg->cols[c].hdr_icon;
        if (!ig_node_is_alive(ctx, ic)) continue;
        ig_node_set_display(ctx, ic, active ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        if (active) {
            ig_node_set_icon(ctx, ic, sasc ? IG_ICON_CHEVRON_UP : IG_ICON_CHEVRON_DOWN,
                             0.85f, IG_TOK_ACCENT_FG, ig_rgba(0, 0, 0, 0));
        }
    }
    if (dg->has_synced) {
        ig_dg_sync_internal(ctx, dg, true);
    }
}

static void ig_dg_hdr_click(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->col_count) return;
    ig_data_grid_t *dg = u->dg;
    ig_node_t root = dg->root;
    uint32_t col_i = u->idx;
    ig_data_grid_sort_fn on_srt = dg->on_sort;
    void *cud = dg->ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, dg->sort_col_sig);
    bool new_asc = true;
    if (cur == (int32_t)col_i) {
        new_asc = !ig_sig_get_bool(ev->ctx, dg->sort_asc_sig);
        ig_sig_set_bool(ev->ctx, dg->sort_asc_sig, new_asc);
    } else {
        IG_BATCH(ev->ctx) {
            ig_sig_set_i32(ev->ctx, dg->sort_col_sig, (int32_t)col_i);
            ig_sig_set_bool(ev->ctx, dg->sort_asc_sig, true);
        }
    }
    if (!ig_node_is_alive(ev->ctx, root)) return;
    if (on_srt) on_srt(ev->ctx, (int32_t)col_i, new_asc, cud);
    if (ig_node_is_alive(ev->ctx, root)) ig_dg_sync_internal(ev->ctx, dg, true);
}

static void ig_dg_hdr_key(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        ig_dg_hdr_click(ev, ud);
        ev->prevent_default = true;
    } else if (u && u->dg && u->idx < u->dg->col_count && u->dg->cols[u->idx].resizable &&
               (ev->mods & IG_MOD_ALT) != 0u &&
               (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_RIGHT)) {
        float rem = ev->ctx->tokens.rem_px > 1.0f ? ev->ctx->tokens.rem_px : 14.0f;
        ig_rect_t hr = ig_node_rect(ev->ctx, u->dg->cols[u->idx].hdr_cell);
        float cur_rem = (hr.w > 1.0f) ? (hr.w / rem) : u->dg->cols[u->idx].width_rem;
        float delta = (ev->key == IG_KEY_RIGHT) ? 1.5f : -1.5f;
        ig_data_grid_set_col_width_rem(ev->ctx, u->dg, u->idx, cur_rem + delta);
        if (u->dg->on_col_resize) {
            u->dg->on_col_resize(ev->ctx, u->idx, u->dg->cols[u->idx].width_rem, u->dg->ud);
        }
        ev->prevent_default = true;
    }
}

static void ig_dg_hdr_enter(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->col_count) return;
    ig_node_set_bg_tok(ev->ctx, u->dg->cols[u->idx].hdr_btn, IG_TOK_SURFACE_HOVER);
}

static void ig_dg_hdr_leave(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->col_count) return;
    ig_node_set_bg_tok(ev->ctx, u->dg->cols[u->idx].hdr_btn, IG_TOK_NONE);
}

/* Column drag-to-resize handlers */
static void ig_dg_resizer_enter(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->col_count) return;
    ig_node_set_bg_tok(ev->ctx, u->dg->cols[u->idx].resize_bar, IG_TOK_ACCENT);
}

static void ig_dg_resizer_leave(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->col_count) return;
    if (!u->dg->resizing || u->dg->resize_col != u->idx) {
        ig_node_set_bg_tok(ev->ctx, u->dg->cols[u->idx].resize_bar, IG_TOK_BORDER_SUBTLE);
    }
}

static void ig_dg_resizer_down(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || u->idx >= u->dg->col_count || ev->button != 0u) return;
    ig_data_grid_t *dg = u->dg;
    ig_rect_t hr = ig_node_rect(ev->ctx, dg->cols[u->idx].hdr_cell);
    float rem = ev->ctx->tokens.rem_px > 1.0f ? ev->ctx->tokens.rem_px : 14.0f;
    float cur_w = hr.w > 1.0f ? hr.w : (dg->cols[u->idx].width_rem * rem);

    dg->resizing          = true;
    dg->resize_col        = u->idx;
    dg->resize_start_x    = ev->x;
    dg->resize_start_w_px = cur_w;
    ig_pointer_capture(ev->ctx, dg->cols[u->idx].resize_handle);
    ig_node_set_bg_tok(ev->ctx, dg->cols[u->idx].resize_bar, IG_TOK_ACCENT);
    ev->stop_propagation = true;
    ev->prevent_default  = true;
}

static void ig_dg_resizer_move(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || !u->dg->resizing || u->dg->resize_col != u->idx) return;
    ig_data_grid_t *dg = u->dg;
    float rem = ev->ctx->tokens.rem_px > 1.0f ? ev->ctx->tokens.rem_px : 14.0f;
    float target_px  = dg->resize_start_w_px + (ev->x - dg->resize_start_x);
    float target_rem = target_px / rem;
    ig_data_grid_set_col_width_rem(ev->ctx, dg, u->idx, target_rem);
    ev->stop_propagation = true;
}

static void ig_dg_resizer_up(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || !u->dg->resizing || u->dg->resize_col != u->idx) return;
    ig_data_grid_t *dg = u->dg;
    dg->resizing = false;
    ig_pointer_release(ev->ctx);
    ig_node_set_bg_tok(ev->ctx, dg->cols[u->idx].resize_bar, IG_TOK_BORDER_SUBTLE);
    if (dg->on_col_resize) {
        dg->on_col_resize(ev->ctx, u->idx, dg->cols[u->idx].width_rem, dg->ud);
    }
    ev->stop_propagation = true;
}

static void ig_dg_resizer_cancel(ig_ev_t *ev, void *ud) {
    ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ud;
    if (!u || !u->dg || !u->dg->resizing || u->dg->resize_col != u->idx) return;
    ig_data_grid_t *dg = u->dg;
    dg->resizing = false;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), dg->cols[u->idx].resize_handle)) {
        ig_pointer_release(ev->ctx);
    }
    ig_node_set_bg_tok(ev->ctx, dg->cols[u->idx].resize_bar, IG_TOK_BORDER_SUBTLE);
}

/* Keyboard navigation on viewport */
static void ig_dg_viewport_key(ig_ev_t *ev, void *ud) {
    ig_data_grid_t *dg = (ig_data_grid_t *)ud;
    if (!dg) return;
    uint32_t total = ig_dg_total_rows(ev->ctx, dg);
    if (total == 0u) return;

    ig_node_t root = dg->root;
    ig_data_grid_select_fn on_act = dg->on_activate;
    ig_data_grid_select_fn on_sel = dg->on_select;
    void *cud = dg->ud;

    int32_t cur = ig_sig_get_i32(ev->ctx, dg->sel_sig);
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        if (cur < 0) cur = 0;
        if ((uint32_t)cur >= total) cur = (int32_t)(total - 1u);
        ig_sig_set_i32(ev->ctx, dg->sel_sig, cur);
        if (ig_node_is_alive(ev->ctx, root)) {
            if (on_act)      on_act(ev->ctx, cur, cud);
            else if (on_sel) on_sel(ev->ctx, cur, cud);
        }
        ev->prevent_default = true;
        return;
    }

    float rem   = ev->ctx->tokens.rem_px > 1.0f ? ev->ctx->tokens.rem_px : 14.0f;
    float row_h = fmaxf(1.0f, dg->row_height_rem * rem);
    const ig_layout_out_t *lo = ig_node_get_rect_out(ev->ctx, dg->viewport);
    float vh = (lo && lo->rect.h > 1.0f) ? lo->rect.h : (14.0f * rem);
    int32_t page = (int32_t)floorf(vh / row_h);
    if (page < 1) page = 1;

    int32_t nxt = cur;
    if (ev->key == IG_KEY_DOWN)           nxt = (cur < 0) ? 0 : (cur + 1);
    else if (ev->key == IG_KEY_UP)        nxt = (cur < 0) ? 0 : (cur - 1);
    else if (ev->key == IG_KEY_PAGE_DOWN) nxt = (cur < 0) ? 0 : (cur + page);
    else if (ev->key == IG_KEY_PAGE_UP)   nxt = (cur < 0) ? 0 : (cur - page);
    else if (ev->key == IG_KEY_HOME)      nxt = 0;
    else if (ev->key == IG_KEY_END)       nxt = (int32_t)(total - 1u);
    else return;

    if (nxt < 0) nxt = 0;
    if ((uint32_t)nxt >= total) nxt = (int32_t)(total - 1u);

    ig_sig_set_i32(ev->ctx, dg->sel_sig, nxt);
    if (ig_node_is_alive(ev->ctx, root)) {
        ig_data_grid_scroll_to_row(ev->ctx, dg, (uint32_t)nxt);
        if (on_sel && ig_node_is_alive(ev->ctx, root)) on_sel(ev->ctx, nxt, cud);
    }
    ev->prevent_default = true;
}

/* Reactive observers */
static void ig_dg_count_effect(ig_ctx_t *ctx, void *ud) {
    ig_data_grid_t *dg = (ig_data_grid_t *)ud;
    if (!dg) return;
    (void)ig_sig_get_i32(ctx, ctx->theme_ver_sig);
    uint32_t tot = ig_dg_total_rows(ctx, dg);
    float rem    = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    if (dg->has_synced && tot == dg->last_total && fabsf(rem - dg->last_rem_px) < 1e-4f) {
        /* Theme toggle with unchanged rem_px: paint-only row tint update (0 layout passes!) */
        int32_t sel = ig_sig_get_i32(ctx, dg->sel_sig);
        for (uint32_t s = 0u; s < dg->pool_cap; s++) {
            if (dg->pool[s].active) ig_dg_paint_slot_bg(ctx, dg, s, sel);
        }
        return;
    }
    ig_dg_sync_internal(ctx, dg, false);
}

static void ig_dg_sel_effect(ig_ctx_t *ctx, void *ud) {
    ig_data_grid_t *dg = (ig_data_grid_t *)ud;
    if (!dg) return;
    int32_t sel = ig_sig_get_i32(ctx, dg->sel_sig);
    for (uint32_t s = 0u; s < dg->pool_cap; s++) {
        if (dg->pool[s].active) ig_dg_paint_slot_bg(ctx, dg, s, sel);
    }
}

static void ig_dg_data_ver_effect(ig_ctx_t *ctx, void *ud) {
    ig_data_grid_t *dg = (ig_data_grid_t *)ud;
    if (!dg || ig_sig_is_null(dg->data_ver_sig)) return;
    (void)ig_sig_get_i32(ctx, dg->data_ver_sig);
    if (dg->has_synced) {
        ig_dg_sync_internal(ctx, dg, true);
    }
}

static void ig_dg_on_scroll(ig_ev_t *ev, void *ud) {
    ig_data_grid_t *dg = (ig_data_grid_t *)ud;
    if (!dg) return;
    ig_dg_sync_internal(ev->ctx, dg, false);
}

static void ig_dg_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ig_data_grid_t *dg = (ig_data_grid_t *)ud;
    if (!ctx || !dg || rect.h <= 0.0f) return;
    float rem   = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float row_h = fmaxf(1.0f, dg->row_height_rem * rem);
    if (fabsf(rect.h - dg->last_view_h) > row_h * 0.5f) {
        ig_dg_sync_internal(ctx, dg, false);
    }
}

static void ig_dg_cleanup(void *ud) {
    ig_data_grid_t *dg = (ig_data_grid_t *)ud;
    if (!dg) return;
    ig_alloc_t a = dg->alloc;
    if (dg->pool) {
        for (uint32_t s = 0u; s < dg->pool_cap; s++) {
            ig_mem_free(&a, dg->pool[s].cell_nodes);
            ig_mem_free(&a, dg->pool[s].cell_text_nodes);
            ig_mem_free(&a, dg->pool[s].cell_sigs);
            ig_mem_free(&a, dg->pool[s].cell_effs);
            ig_mem_free(&a, dg->pool[s].cell_binds);
        }
        ig_mem_free(&a, dg->pool);
    }
    ig_mem_free(&a, dg->cols);
    ig_mem_free(&a, dg);
}

/* ==================== Public Builder & Runtime API ==================== */

ig_data_grid_nodes_t ig_build_data_grid(ig_ctx_t *ctx, const ig_data_grid_spec_t *spec) {
    ig_data_grid_nodes_t out = { IG_NODE_NULL, IG_NODE_NULL, NULL };
    if (!ctx || !spec || !spec->cols || spec->col_count == 0u) return out;

    const char *label = (spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : "Data grid";

    ig_node_t root = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir  = IG_DIR_COL,
            .fill = spec->fill,
            .w    = (ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h
                  : (spec->fill ? ig_grow(1.0f) : ig_rem(18.0f)),
            .scroll_x      = true,
            .clip_overflow = true,
        },
        .style = {
            .bg_tok     = IG_TOK_SURFACE_CARD,
            .border_tok = IG_TOK_NONE,
            .border_w   = 0.0f,
            .radius_rem = 0.70f,
            .elev       = IG_ELEV_1,
            .inner_rim  = 0.14f,
        },
        .role       = IG_A11Y_ROLE_TABLE,
        .a11y_label = label,
    });
    if (ig_node_is_null(root)) return out;

    ig_data_grid_t *dg = (ig_data_grid_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_data_grid_t));
    if (!dg) return out;

    dg->alloc            = ctx->alloc;
    dg->ctx              = ctx;
    dg->owner_scope      = ig_scope_current(ctx);
    dg->root             = root;
    dg->col_count        = spec->col_count;
    dg->row_count_sig    = spec->row_count_sig;
    dg->static_row_count = spec->row_count;
    dg->sel_sig          = !ig_sig_is_null(spec->selected_row) ? spec->selected_row : ig_sig_i32(ctx, -1);
    dg->sort_col_sig     = !ig_sig_is_null(spec->sort_col)     ? spec->sort_col     : ig_sig_i32(ctx, -1);
    dg->sort_asc_sig     = !ig_sig_is_null(spec->sort_asc)     ? spec->sort_asc     : ig_sig_bool(ctx, true);
    dg->data_ver_sig     = spec->data_version;
    dg->row_height_rem   = spec->row_height_rem > 0.5f ? spec->row_height_rem : 2.35f;
    dg->overscan         = spec->overscan > 0u ? spec->overscan : 3u;
    dg->on_bind_row      = spec->on_bind_row;
    dg->get_cell_text    = spec->get_cell_text;
    dg->on_sort          = spec->on_sort;
    dg->on_select        = spec->on_select;
    dg->on_activate      = spec->on_activate;
    dg->on_col_resize    = spec->on_col_resize;
    dg->ud               = spec->ud;
    dg->hover_slot       = -1;

    dg->cols = (ig_dg_col_rt_t *)ig_mem_calloc(&ctx->alloc, spec->col_count, sizeof(ig_dg_col_rt_t));
    if (!dg->cols) {
        ig_mem_free(&ctx->alloc, dg);
        return out;
    }
    for (uint32_t c = 0u; c < spec->col_count; c++) {
        const char *ctitle = (spec->cols[c].title && spec->cols[c].title[0]) ? spec->cols[c].title : "Column";
        snprintf(dg->cols[c].title, sizeof(dg->cols[c].title), "%s", ctitle);
        float mn = spec->cols[c].min_width_rem > 1.5f ? spec->cols[c].min_width_rem : 4.5f;
        float mx = spec->cols[c].max_width_rem > mn ? spec->cols[c].max_width_rem : 48.0f;
        dg->cols[c].min_width_rem = mn;
        dg->cols[c].max_width_rem = mx;
        dg->cols[c].fixed         = (spec->cols[c].width_rem > 0.0f);
        dg->cols[c].width_rem     = dg->cols[c].fixed ? ig_clampf(spec->cols[c].width_rem, mn, mx) : mn;
        dg->cols[c].flex          = spec->cols[c].flex > 0.0f ? spec->cols[c].flex : 1.0f;
        dg->cols[c].align         = spec->cols[c].align;
        dg->cols[c].sortable      = spec->cols[c].sortable;
        dg->cols[c].resizable     = spec->cols[c].resizable || spec->resizable_cols;
    }

    ig_builder_push(ctx, root);

    /* Inner column canvas (guarantees header + virtual body scroll horizontally in 1:1 lockstep) */
    dg->inner = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir   = IG_DIR_COL,
            .w     = ig_pct(100.0f),
            .h     = ig_pct(100.0f),
            .min_w = ig_rem(ig_dg_total_min_w_rem(dg)),
        },
    });
    ig_builder_push(ctx, dg->inner);

    /* Sticky Header Row */
    dg->header_row = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir       = IG_DIR_ROW,
            .align_y   = IG_CENTER,
            .w         = ig_pct(100.0f),
            .min_h     = ig_rem(2.45f),
            .pad       = ig_pad_xy_rem(0.35f, 0.25f),
            .no_shrink = true,
        },
        .role = IG_A11Y_ROLE_ROW,
    });
    ig_builder_push(ctx, dg->header_row);

    for (uint32_t c = 0u; c < spec->col_count; c++) {
        const char *title = (spec->cols[c].title && spec->cols[c].title[0]) ? spec->cols[c].title : "Column";
        ig_node_t hc = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir           = IG_DIR_ROW,
                .align_y       = IG_CENTER,
                .gap           = ig_rem(0.30f),
                .pad           = ig_pad_xy_rem(0.65f, 0.20f),
                .min_h         = ig_rem(2.30f),
                .clip_overflow = true,
            },
            .role       = dg->cols[c].sortable ? IG_A11Y_ROLE_BUTTON : IG_A11Y_ROLE_CELL,
            .a11y_label = title,
        });
        ig_dg_apply_col_layout_to_node(ctx, hc, &dg->cols[c]);

        uint32_t hidx = 0u;
        if (ig_node_resolve(ctx, hc, &hidx)) {
            if (dg->cols[c].sortable) ctx->nodes.style_hot[hidx].cursor = (uint8_t)IG_CURSOR_POINTER;
        }
        if (dg->cols[c].sortable) ig_a11y_set_states(ctx, hc, IG_A11Y_STATE_FOCUSABLE, true);

        ig_builder_push(ctx, hc);
        ig_build_text(ctx, title, &(ig_text_t){
            .role           = IG_TYPE_SMALL,
            .fg_tok         = IG_TOK_FG_SECONDARY,
            .overflow       = IG_TEXT_ELLIPSIS,
            .align          = dg->cols[c].align,
            .non_selectable = true,
        });
        if (dg->cols[c].sortable) {
            dg->cols[c].hdr_icon = ig_build_icon(ctx, IG_ICON_CHEVRON_UP, &(ig_icon_spec_t){
                .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
            });
            ig_node_set_display(ctx, dg->cols[c].hdr_icon, IG_DISPLAY_NONE);

            ig_dg_idx_ud_t *u = (ig_dg_idx_ud_t *)ig_scope_alloc(ctx, sizeof(ig_dg_idx_ud_t));
            if (u) {
                u->dg  = dg;
                u->idx = c;
                ig_node_on(ctx, hc, IG_EV_CLICK,         false, ig_dg_hdr_click, u);
                ig_node_on(ctx, hc, IG_EV_KEY_DOWN,      false, ig_dg_hdr_key,   u);
                ig_node_on(ctx, hc, IG_EV_POINTER_ENTER, false, ig_dg_hdr_enter, u);
                ig_node_on(ctx, hc, IG_EV_POINTER_LEAVE, false, ig_dg_hdr_leave, u);
            }
        }
        ig_builder_pop(ctx);
        dg->cols[c].hdr_cell = hc;
        dg->cols[c].hdr_btn  = hc;

        if (dg->cols[c].resizable) {
            char rlbl[96];
            snprintf(rlbl, sizeof(rlbl), "Resize %.64s column", title);
            ig_node_t rh = ig_build_box(ctx, &(ig_box_t){
                .layout = {
                    .dir       = IG_DIR_ROW,
                    .align_x   = IG_CENTER,
                    .align_y   = IG_CENTER,
                    .w         = ig_rem(0.40f),
                    .h         = ig_rem(1.85f),
                    .no_shrink = true,
                    .cursor    = IG_CURSOR_EW_RESIZE,
                },
                .role       = IG_A11Y_ROLE_SEPARATOR,
                .a11y_label = rlbl,
            });
            ig_builder_push(ctx, rh);
            ig_node_t bar = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_px(1.0f), .h = ig_rem(1.15f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            });
            ig_node_set_pointer_events(ctx, bar, IG_PE_NONE);
            ig_builder_pop(ctx);

            dg->cols[c].resize_handle = rh;
            dg->cols[c].resize_bar    = bar;

            ig_dg_idx_ud_t *ru = (ig_dg_idx_ud_t *)ig_scope_alloc(ctx, sizeof(ig_dg_idx_ud_t));
            if (ru) {
                ru->dg  = dg;
                ru->idx = c;
                ig_node_on(ctx, rh, IG_EV_POINTER_ENTER, false, ig_dg_resizer_enter, ru);
                ig_node_on(ctx, rh, IG_EV_POINTER_LEAVE, false, ig_dg_resizer_leave, ru);
                ig_node_on(ctx, rh, IG_EV_POINTER_DOWN,  false, ig_dg_resizer_down,  ru);
                ig_node_on(ctx, rh, IG_EV_POINTER_MOVE,   false, ig_dg_resizer_move,   ru);
                ig_node_on(ctx, rh, IG_EV_POINTER_UP,     false, ig_dg_resizer_up,     ru);
                ig_node_on(ctx, rh, IG_EV_POINTER_CANCEL, false, ig_dg_resizer_cancel, ru);
            }
        }
    }
    ig_builder_pop(ctx); /* header_row */

    /* Subtle 1px horizontal hairline separating header from scrolling rows */
    {
        ig_node_t hdiv = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        });
        ig_node_set_pointer_events(ctx, hdiv, IG_PE_NONE);
    }

    /* Vertically scrolling virtualized body viewport */
    char vlbl[96];
    snprintf(vlbl, sizeof(vlbl), "%.72s rows", label);
    dg->viewport = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir           = IG_DIR_COL,
            .w             = ig_pct(100.0f),
            .h             = ig_grow(1.0f),
            .scroll_y      = true,
            .clip_overflow = true,
            .auto_gutter   = true,
        },
        .role       = IG_A11Y_ROLE_LIST,
        .a11y_label = vlbl,
    });
    ig_a11y_set_states(ctx, dg->viewport, IG_A11Y_STATE_FOCUSABLE, true);

    dg->spacer = ig_node_create(ctx, IG_NODE_BOX);
    {
        ig_layout_in_t sli = ig_layout_in_default();
        sli.width  = ig_pct(100.0f);
        sli.height = ig_rem(0.0f);
        ig_node_set_layout(ctx, dg->spacer, &sli);
    }
    ig_node_append(ctx, dg->viewport, dg->spacer);

    ig_builder_pop(ctx); /* inner */
    ig_builder_pop(ctx); /* root */

    ig_on_cleanup(ctx, ig_dg_cleanup, dg);
    ig_node_on(ctx, dg->viewport, IG_EV_SCROLL,   false, ig_dg_on_scroll,    dg);
    ig_node_on(ctx, dg->viewport, IG_EV_KEY_DOWN, false, ig_dg_viewport_key, dg);
    ig_node_on_layout(ctx, dg->viewport, ig_dg_on_layout, dg);

    ig_effect_create(ctx, ig_dg_count_effect,    dg);
    ig_effect_create(ctx, ig_dg_sel_effect,      dg);
    ig_effect_create(ctx, ig_dg_sync_sort_icons, dg);
    if (!ig_sig_is_null(dg->data_ver_sig)) {
        ig_effect_create(ctx, ig_dg_data_ver_effect, dg);
    }

    out.root     = root;
    out.viewport = dg->viewport;
    out.grid     = dg;
    ctx->build_last = root;
    return out;
}

void ig_data_grid_sync(ig_ctx_t *ctx, ig_data_grid_t *grid) {
    ig_dg_sync_internal(ctx, grid, false);
}

void ig_data_grid_refresh(ig_ctx_t *ctx, ig_data_grid_t *grid) {
    ig_dg_sync_internal(ctx, grid, true);
}

void ig_data_grid_scroll_to_row(ig_ctx_t *ctx, ig_data_grid_t *grid, uint32_t row_index) {
    if (!ctx || !grid) return;
    uint32_t total = ig_dg_total_rows(ctx, grid);
    if (total == 0u) return;
    if (row_index >= total) row_index = total - 1u;

    float rem   = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float row_h = fmaxf(1.0f, grid->row_height_rem * rem);
    float top_y = (float)row_index * row_h;

    const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, grid->viewport);
    float sy = lo ? lo->scroll_y : 0.0f;
    float vh = (lo && lo->rect.h > 1.0f) ? lo->rect.h : (14.0f * rem);
    if (top_y < sy) {
        sy = top_y;
    } else if (top_y + row_h > sy + vh) {
        sy = top_y + row_h - vh;
    }
    if (sy < 0.0f) sy = 0.0f;
    ig_node_set_scroll(ctx, grid->viewport, 0.0f, sy);
    ig_dg_sync_internal(ctx, grid, false);
}

void ig_data_grid_set_col_width_rem(ig_ctx_t *ctx, ig_data_grid_t *grid,
                                    uint32_t col, float width_rem) {
    if (!ctx || !grid || col >= grid->col_count || !isfinite(width_rem)) return;
    ig_dg_col_rt_t *c = &grid->cols[col];
    float clamped = ig_clampf(width_rem, c->min_width_rem, c->max_width_rem);
    c->fixed     = true;
    c->width_rem = clamped;
    ig_dg_apply_col_layout_to_node(ctx, c->hdr_cell, c);
    for (uint32_t s = 0u; s < grid->pool_cap; s++) {
        ig_dg_apply_col_layout_to_node(ctx, grid->pool[s].cell_nodes[col], c);
    }
    ig_dg_update_inner_min_w(ctx, grid);
}

float ig_data_grid_col_width_rem(const ig_data_grid_t *grid, uint32_t col) {
    if (!grid || col >= grid->col_count) return 0.0f;
    return grid->cols[col].width_rem;
}

uint32_t ig_data_grid_mounted_count(const ig_data_grid_t *grid) {
    return grid ? grid->mounted_count : 0u;
}

uint32_t ig_data_grid_pool_capacity(const ig_data_grid_t *grid) {
    return grid ? grid->pool_cap : 0u;
}

uint32_t ig_data_grid_first_visible(const ig_data_grid_t *grid) {
    return grid ? grid->first_vis : 0u;
}

uint32_t ig_data_grid_last_visible(const ig_data_grid_t *grid) {
    return grid ? grid->last_vis : 0u;
}

ig_sig_t ig_data_grid_selected_sig(const ig_data_grid_t *grid) {
    return grid ? grid->sel_sig : IG_SIG_NULL;
}

ig_sig_t ig_data_grid_sort_col_sig(const ig_data_grid_t *grid) {
    return grid ? grid->sort_col_sig : IG_SIG_NULL;
}

ig_sig_t ig_data_grid_sort_asc_sig(const ig_data_grid_t *grid) {
    return grid ? grid->sort_asc_sig : IG_SIG_NULL;
}

ig_node_t ig_data_grid_header_node(const ig_data_grid_t *grid, uint32_t col) {
    if (!grid || col >= grid->col_count) return IG_NODE_NULL;
    return grid->cols[col].hdr_btn;
}

ig_node_t ig_data_grid_resize_handle(const ig_data_grid_t *grid, uint32_t col) {
    if (!grid || col >= grid->col_count) return IG_NODE_NULL;
    return grid->cols[col].resize_handle;
}

ig_node_t ig_data_grid_row_node(const ig_data_grid_t *grid, uint32_t row_index) {
    if (!grid) return IG_NODE_NULL;
    for (uint32_t s = 0u; s < grid->pool_cap; s++) {
        if (grid->pool[s].active && grid->pool[s].row_index == row_index) {
            return grid->pool[s].row_node;
        }
    }
    return IG_NODE_NULL;
}
