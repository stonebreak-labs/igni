/*
 * src/core/ig_vgrid.c — Virtualized 2D Responsive Grid (IG_VGRID)
 *
 * Retained O(visible) 2D virtualized grid for 100,000+ cards at 144Hz:
 * - Responsive auto-fit columns recalculated on layout resize (ig_node_on_layout)
 * - Zero per-frame heap churn during scroll (persistent slot/hash-map scratch buffers)
 * - Full 2D keyboard navigation (Left/Right/Up/Down/Home/End/PageUp/PageDown) + scroll-into-view
 * - Optional ig_selection_t or selected_index signal with paint-only selection highlight
 * - Isolated unit: dead-code-stripped to 0 B when unused.
 */
#include "ig_internal.h"
#include "ig_collections.h"

#include <math.h>
#include <string.h>

typedef struct {
    uint32_t   index;
    uint64_t   key;
    ig_scope_t scope;
    ig_node_t  node;
    float      pos_x;
    float      pos_y;
    float      box_w;
    float      box_h;
    bool       kept;
} ig_vgrid_slot_t;

typedef struct {
    uint64_t key;
    uint32_t slot_idx;
    uint8_t  used;
} ig_vgrid_map_slot_t;

struct ig_vgrid_rt {
    ig_alloc_t           alloc;
    ig_ctx_t            *ctx;
    ig_scope_t           owner_scope;
    ig_node_t            scroll_box;
    ig_node_t            spacer;
    ig_sig_t             total_sig;
    ig_selection_t      *selection;
    ig_sig_t             selected_sig;
    float                min_col_rem;
    float                row_height_rem;
    float                gap_rem;
    uint32_t             overscan_rows;
    ig_virt_key_fn       key_fn;
    ig_virt_mount_row_fn mount_cell;
    void                *ud;

    ig_vgrid_slot_t     *slots;
    uint32_t             slot_count;
    uint32_t             slot_cap;
    ig_vgrid_slot_t     *next_slots;
    uint32_t             next_cap;
    ig_vgrid_map_slot_t *slot_map;
    uint32_t             slot_map_cap;

    uint32_t             cols;
    uint32_t             first_row;
    uint32_t             last_row;
    uint32_t             first_idx;
    uint32_t             last_idx;
    int32_t              focus_idx;

    bool                 has_synced;
    uint32_t             last_total;
    float                last_rem_px;
    float                last_avail_w;
    float                last_view_h;
    float                last_scroll_y;
};

/* ==================== Geometry & Selection Paint Helpers ==================== */

static uint32_t vg_hash_u64(uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return (uint32_t)x;
}

static float vg_len_px(ig_len_t l, float rem_px, float ref_px) {
    switch (ig_len_unit(l)) {
        case IG_LEN_PX:  return ig_len_val(l);
        case IG_LEN_REM: return ig_len_val(l) * rem_px;
        case IG_LEN_PCT: return ig_len_val(l) * 0.01f * ref_px;
        default:         return 0.0f;
    }
}

static float vg_resolve_avail_w(const ig_ctx_t *ctx, uint32_t pidx, uint32_t sidx, float rem_px) {
    float sw = ctx->nodes.layout_out[sidx].rect.w;
    if (isfinite(sw) && sw > 1.0f) return sw;
    float pw = ctx->nodes.layout_out[pidx].rect.w;
    if (isfinite(pw) && pw > 1.0f) {
        const ig_layout_hot_t *lh = &ctx->nodes.layout_hot[pidx];
        float pl = vg_len_px(ig_lh_len(lh->pad_l, lh->pad_l_u), rem_px, pw);
        float pr = vg_len_px(ig_lh_len(lh->pad_r, lh->pad_r_u), rem_px, pw);
        float inner = pw - pl - pr;
        if (inner > 1.0f) return inner;
        return pw;
    }
    return 640.0f;
}

static uint32_t vg_compute_cols(const ig_vgrid_rt_t *vg, float avail_w, float rem_px) {
    float min_col_px = fmaxf(16.0f, vg->min_col_rem * rem_px);
    float gap_px     = fmaxf(0.0f, vg->gap_rem * rem_px);
    float raw        = floorf((avail_w + gap_px) / (min_col_px + gap_px));
    uint32_t cols    = (isfinite(raw) && raw >= 1.0f) ? (uint32_t)raw : 1u;
    return cols > 0u ? cols : 1u;
}

static void vg_apply_selection_paint(ig_ctx_t *ctx, ig_vgrid_rt_t *vg) {
    if (!ctx || !vg) return;
    bool use_sel = (vg->selection != NULL);
    bool use_idx = (!use_sel && !ig_sig_is_null(vg->selected_sig));
    if (!use_sel && !use_idx) return;

    int32_t sel_idx = use_idx ? ig_sig_get_i32(ctx, vg->selected_sig) : -1;
    for (uint32_t i = 0u; i < vg->slot_count; i++) {
        ig_node_t cell = vg->slots[i].node;
        uint32_t nidx = 0u;
        if (!ig_node_resolve(ctx, cell, &nidx)) continue;
        bool active = use_sel
                    ? ig_selection_contains(vg->selection, vg->slots[i].key)
                    : (sel_idx >= 0 && vg->slots[i].index == (uint32_t)sel_idx);
        ig_style_hot_t *sh = &ctx->nodes.style_hot[nidx];
        uint8_t want_bg   = (uint8_t)(active ? IG_BG_SOLID : IG_BG_NONE);
        uint8_t want_tok  = (uint8_t)(active ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE);
        if (sh->bg_kind != want_bg || sh->bg_tok != want_tok) {
            sh->bg_kind = want_bg;
            sh->bg_tok  = want_tok;
            ig_node_mark_dirty(ctx, cell, IG_DIRTY_PAINT);
        }
        uint32_t fc = ctx->nodes.first_child[nidx];
        if (fc != IG_INVALID_IDX) {
            ig_a11y_set_states(ctx, ig_node_from_idx(ctx, fc), IG_A11Y_STATE_SELECTED, active);
        }
    }
}

/* ==================== Core O(visible) 2D Reconciliation ==================== */

static bool vg_ensure_scratch(ig_vgrid_rt_t *vg, uint32_t want_n, uint32_t old_n) {
    if (want_n > vg->next_cap) {
        uint32_t ncap = vg->next_cap ? vg->next_cap : 64u;
        while (ncap < want_n) ncap *= 2u;
        ig_vgrid_slot_t *ns = (ig_vgrid_slot_t *)ig_mem_realloc(
            &vg->alloc, vg->next_slots, (size_t)ncap * sizeof(ig_vgrid_slot_t));
        if (!ns) return false;
        vg->next_slots = ns;
        vg->next_cap   = ncap;
    }
    uint32_t need_map = 32u;
    while (need_map < old_n * 2u + 8u) need_map *= 2u;
    if (need_map > vg->slot_map_cap) {
        ig_vgrid_map_slot_t *nm = (ig_vgrid_map_slot_t *)ig_mem_realloc(
            &vg->alloc, vg->slot_map, (size_t)need_map * sizeof(ig_vgrid_map_slot_t));
        if (!nm) return false;
        vg->slot_map     = nm;
        vg->slot_map_cap = need_map;
    }
    return true;
}

static void vg_update_cell_box(ig_ctx_t *ctx, ig_vgrid_slot_t *sl,
                               float x, float y, float w, float h) {
    if (fabsf(sl->pos_x - x) <= 0.05f && fabsf(sl->pos_y - y) <= 0.05f &&
        fabsf(sl->box_w - w) <= 0.05f && fabsf(sl->box_h - h) <= 0.05f) {
        return;
    }
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, sl->node, &nidx)) return;
    ig_layout_hot_t *rli = &ctx->nodes.layout_hot[nidx];
    ig_layout_ext_t *rlx = ig_node_layout_ext_ensure(ctx, nidx);
    if (!rlx) return;
    rlx->inset_x = ig_px(x);
    rlx->inset_y = ig_px(y);
    ig_lh_set_w(rli, ig_px(w));
    ig_lh_set_h(rli, ig_px(h));
    sl->pos_x = x;
    sl->pos_y = y;
    sl->box_w = w;
    sl->box_h = h;
    ig_node_mark_dirty(ctx, sl->node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
}

void ig_vgrid_sync(ig_ctx_t *ctx, ig_vgrid_rt_t *vg) {
    if (!ctx || !vg) return;
    uint32_t pidx = 0u, sidx = 0u;
    if (!ig_node_resolve(ctx, vg->scroll_box, &pidx) ||
        !ig_node_resolve(ctx, vg->spacer, &sidx)) return;

    int32_t raw_tot = ig_sig_get_i32(ctx, vg->total_sig);
    uint32_t total  = raw_tot > 0 ? (uint32_t)raw_tot : 0u;
    float rem       = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float avail_w   = vg_resolve_avail_w(ctx, pidx, sidx, rem);
    float raw_vh    = ctx->nodes.layout_out[pidx].rect.h;
    float view_h    = (isfinite(raw_vh) && raw_vh > 1.0f) ? raw_vh : 400.0f;
    float scroll_y  = ctx->nodes.layout_out[pidx].scroll_y;
    if (!isfinite(scroll_y) || scroll_y < 0.0f) scroll_y = 0.0f;

    uint32_t cols     = vg_compute_cols(vg, avail_w, rem);
    float row_h_px    = fmaxf(16.0f, vg->row_height_rem * rem);
    float gap_px      = fmaxf(0.0f, vg->gap_rem * rem);
    float pitch_y     = fmaxf(1.0f, row_h_px + gap_px);
    float cell_w_px   = fmaxf(1.0f, (avail_w - (float)(cols - 1u) * gap_px) / (float)cols);
    uint32_t tot_rows = total > 0u ? (total + cols - 1u) / cols : 0u;

    /* Update spacer total height in rem (skip dirty mark when unchanged) */
    float tot_rem = tot_rows > 0u
                  ? ((float)tot_rows * (vg->row_height_rem + vg->gap_rem) - vg->gap_rem)
                  : 0.0f;
    if (tot_rem < 0.0f) tot_rem = 0.0f;
    if (ctx->nodes.layout_hot[sidx].height_u != (uint8_t)IG_LEN_REM ||
        fabsf(ctx->nodes.layout_hot[sidx].height_val - tot_rem) > 0.01f) {
        ig_lh_set_h(&ctx->nodes.layout_hot[sidx], ig_rem(tot_rem));
        ig_lh_set_w(&ctx->nodes.layout_hot[sidx], ig_pct(100.0f));
        ig_node_mark_dirty(ctx, vg->spacer, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }

    /* Clamp scroll_y against new content height so shrinks & widening resizes never leave blank rows */
    float max_sy = fmaxf(0.0f, tot_rem * rem - view_h);
    if (scroll_y > max_sy) {
        scroll_y = max_sy;
        if (isfinite(raw_vh) && raw_vh > 1.0f) {
            ctx->nodes.layout_out[pidx].scroll_y = scroll_y;
            if (ctx->nodes.layout_out[pidx].scroll_anim_active &&
                ctx->nodes.layout_out[pidx].scroll_target_y > max_sy) {
                ctx->nodes.layout_out[pidx].scroll_target_y = max_sy;
            }
            ig_node_mark_dirty(ctx, vg->scroll_box, IG_DIRTY_PAINT);
        }
    }

    uint32_t first_row = 0u, last_row = 0u, first_idx = 0u, last_idx = 0u, want_n = 0u;
    if (total > 0u && tot_rows > 0u) {
        float rf = floorf(scroll_y / pitch_y);
        float rl = floorf(fmaxf(0.0f, scroll_y + view_h - 0.01f) / pitch_y);
        uint32_t raw_first = (isfinite(rf) && rf > 0.0f)
                           ? (rf >= (float)tot_rows ? tot_rows - 1u : (uint32_t)rf) : 0u;
        uint32_t raw_last  = (isfinite(rl) && rl > 0.0f)
                           ? (rl >= (float)tot_rows ? tot_rows - 1u : (uint32_t)rl) : 0u;
        first_row = raw_first > vg->overscan_rows ? (raw_first - vg->overscan_rows) : 0u;
        last_row  = (raw_last + vg->overscan_rows < tot_rows)
                  ? (raw_last + vg->overscan_rows) : (tot_rows - 1u);
        if (first_row > last_row) first_row = last_row;
        first_idx = first_row * cols;
        last_idx  = (last_row + 1u) * cols - 1u;
        if (last_idx >= total) last_idx = total - 1u;
        if (first_idx <= last_idx) want_n = last_idx - first_idx + 1u;
    }

    bool geom_same = vg->has_synced &&
                     vg->last_total == total &&
                     vg->cols == cols &&
                     fabsf(vg->last_avail_w - avail_w) <= 0.5f &&
                     fabsf(vg->last_rem_px - rem) <= 0.01f;

    vg->last_view_h   = raw_vh;
    vg->last_scroll_y = scroll_y;
    if (geom_same && vg->first_idx == first_idx && vg->last_idx == last_idx &&
        vg->slot_count == want_n) {
        return;
    }

    vg->has_synced   = true;
    vg->last_total   = total;
    vg->last_rem_px  = rem;
    vg->last_avail_w = avail_w;
    vg->cols         = cols;
    vg->first_row    = first_row;
    vg->last_row     = tot_rows > 0u ? last_row : 0u;
    vg->first_idx    = first_idx;
    vg->last_idx     = total > 0u ? last_idx : 0u;

    ig_untrack_begin(ctx);
    if (!vg_ensure_scratch(vg, want_n, vg->slot_count)) {
        ig_untrack_end(ctx);
        return;
    }

    uint32_t mask = vg->slot_map_cap - 1u;
    memset(vg->slot_map, 0, (size_t)vg->slot_map_cap * sizeof(ig_vgrid_map_slot_t));
    for (uint32_t i = 0u; i < vg->slot_count; i++) {
        vg->slots[i].kept = false;
        uint32_t h = vg_hash_u64(vg->slots[i].key) & mask;
        while (vg->slot_map[h].used) h = (h + 1u) & mask;
        vg->slot_map[h].used     = 1u;
        vg->slot_map[h].key      = vg->slots[i].key;
        vg->slot_map[h].slot_idx = i;
    }

    for (uint32_t wi = 0u; wi < want_n; wi++) {
        uint32_t idx = first_idx + wi;
        uint64_t key = vg->key_fn ? vg->key_fn(idx, vg->ud) : (uint64_t)idx;
        uint32_t r   = idx / cols;
        uint32_t c   = idx % cols;
        float cx     = (float)c * (cell_w_px + gap_px);
        float cy     = (float)r * pitch_y;

        uint32_t found = IG_INVALID_IDX;
        uint32_t h = vg_hash_u64(key) & mask;
        while (vg->slot_map[h].used) {
            if (vg->slot_map[h].key == key) {
                uint32_t cand = vg->slot_map[h].slot_idx;
                if (!vg->slots[cand].kept) { found = cand; break; }
            }
            h = (h + 1u) & mask;
        }

        if (found != IG_INVALID_IDX) {
            vg->slots[found].kept = true;
            vg->next_slots[wi]       = vg->slots[found];
            vg->next_slots[wi].index = idx;
            vg_update_cell_box(ctx, &vg->next_slots[wi], cx, cy, cell_w_px, row_h_px);
        } else {
            ig_scope_t csc = ig_scope_create(ctx, vg->owner_scope);
            ig_scope_push(ctx, csc);
            ig_node_t cell = ig_node_create(ctx, IG_NODE_BOX);
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.inset_x = ig_px(cx);
            li.inset_y = ig_px(cy);
            li.width   = ig_px(cell_w_px);
            li.height  = ig_px(row_h_px);
            ig_node_set_layout(ctx, cell, &li);
            ig_node_append(ctx, vg->spacer, cell);
            if (vg->mount_cell) vg->mount_cell(ctx, cell, idx, key, vg->ud);
            ig_scope_pop(ctx);

            vg->next_slots[wi].index = idx;
            vg->next_slots[wi].key   = key;
            vg->next_slots[wi].scope = csc;
            vg->next_slots[wi].node  = cell;
            vg->next_slots[wi].pos_x = cx;
            vg->next_slots[wi].pos_y = cy;
            vg->next_slots[wi].box_w = cell_w_px;
            vg->next_slots[wi].box_h = row_h_px;
            vg->next_slots[wi].kept  = true;
        }
    }

    for (uint32_t i = 0u; i < vg->slot_count; i++) {
        if (!vg->slots[i].kept && !ig_scope_is_null(vg->slots[i].scope)) {
            ig_scope_dispose(ctx, vg->slots[i].scope);
        }
    }

    ig_vgrid_slot_t *tmp_ptr = vg->slots;
    uint32_t         tmp_cap = vg->slot_cap;
    vg->slots      = vg->next_slots;
    vg->slot_cap   = vg->next_cap;
    vg->next_slots = tmp_ptr;
    vg->next_cap   = tmp_cap;
    vg->slot_count = want_n;

    vg_apply_selection_paint(ctx, vg);
    ig_untrack_end(ctx);
}

/* ==================== Effects, Resize, Scroll & 2D Keyboard ==================== */

static void vg_cleanup(void *ud) {
    ig_vgrid_rt_t *vg = (ig_vgrid_rt_t *)ud;
    if (!vg) return;
    for (uint32_t i = 0u; i < vg->slot_count; i++) {
        if (!ig_scope_is_null(vg->slots[i].scope)) {
            ig_scope_dispose(vg->ctx, vg->slots[i].scope);
        }
    }
    ig_alloc_t a = vg->alloc;
    ig_mem_free(&a, vg->slots);
    ig_mem_free(&a, vg->next_slots);
    ig_mem_free(&a, vg->slot_map);
    ig_mem_free(&a, vg);
}

static void vg_count_effect(ig_ctx_t *ctx, void *ud) {
    ig_vgrid_rt_t *vg = (ig_vgrid_rt_t *)ud;
    if (!vg) return;
    (void)ig_sig_get_i32(ctx, ctx->theme_ver_sig);
    int32_t raw_tot = ig_sig_get_i32(ctx, vg->total_sig);
    uint32_t tot    = raw_tot > 0 ? (uint32_t)raw_tot : 0u;
    float rem       = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    if (vg->has_synced && tot == vg->last_total && fabsf(rem - vg->last_rem_px) < 1e-4f) {
        return;
    }
    ig_vgrid_sync(ctx, vg);
}

static void vg_sel_effect(ig_ctx_t *ctx, void *ud) {
    ig_vgrid_rt_t *vg = (ig_vgrid_rt_t *)ud;
    if (!vg) return;
    if (vg->selection) {
        (void)ig_sig_get_i32(ctx, ig_selection_version_sig(vg->selection));
    } else if (!ig_sig_is_null(vg->selected_sig)) {
        (void)ig_sig_get_i32(ctx, vg->selected_sig);
    }
    vg_apply_selection_paint(ctx, vg);
}

static void vg_on_scroll(ig_ev_t *ev, void *ud) {
    ig_vgrid_rt_t *vg = (ig_vgrid_rt_t *)ud;
    if (!vg || !ev) return;
    ig_vgrid_sync(ev->ctx, vg);
}

static void vg_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ig_vgrid_rt_t *vg = (ig_vgrid_rt_t *)ud;
    if (!ctx || !vg || rect.w <= 0.0f) return;
    uint32_t pidx = 0u, sidx = 0u;
    if (!ig_node_resolve(ctx, vg->scroll_box, &pidx) ||
        !ig_node_resolve(ctx, vg->spacer, &sidx)) return;
    float rem     = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float avail_w = vg_resolve_avail_w(ctx, pidx, sidx, rem);
    float row_h   = fmaxf(16.0f, vg->row_height_rem * rem);
    float cur_sy  = ctx->nodes.layout_out[pidx].scroll_y;
    if (!isfinite(cur_sy) || cur_sy < 0.0f) cur_sy = 0.0f;
    if (!vg->has_synced ||
        fabsf(avail_w - vg->last_avail_w) > 0.5f ||
        fabsf(rect.h - vg->last_view_h) > row_h * 0.5f ||
        fabsf(cur_sy - vg->last_scroll_y) > 0.5f) {
        ig_vgrid_sync(ctx, vg);
    }
}

void ig_vgrid_scroll_to_index(ig_ctx_t *ctx, ig_vgrid_rt_t *vg, uint32_t index) {
    if (!ctx || !vg) return;
    int32_t raw_tot = ig_sig_get_i32(ctx, vg->total_sig);
    uint32_t total  = raw_tot > 0 ? (uint32_t)raw_tot : 0u;
    uint32_t cols   = vg->cols > 0u ? vg->cols : 1u;
    float rem       = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float row_h     = fmaxf(16.0f, vg->row_height_rem * rem);
    float gap_px    = fmaxf(0.0f, vg->gap_rem * rem);
    float pitch_y   = fmaxf(1.0f, row_h + gap_px);
    uint32_t row    = index / cols;
    float target_y  = (float)row * pitch_y;

    const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, vg->scroll_box);
    if (!lo) return;
    float sy = lo->scroll_y;
    float vh = lo->rect.h > 1.0f ? lo->rect.h : 400.0f;
    if (target_y < sy) {
        sy = target_y;
    } else if (target_y + row_h > sy + vh) {
        sy = target_y + row_h - vh;
    }
    uint32_t tot_rows = total > 0u ? (total + cols - 1u) / cols : 0u;
    float content_h   = tot_rows > 0u ? ((float)tot_rows * pitch_y - gap_px) : 0.0f;
    float max_sy      = fmaxf(0.0f, content_h - vh);
    if (sy > max_sy) sy = max_sy;
    if (sy < 0.0f)   sy = 0.0f;
    ig_node_set_scroll(ctx, vg->scroll_box, 0.0f, sy);
    ig_vgrid_sync(ctx, vg);
}

static void vg_on_key(ig_ev_t *ev, void *ud) {
    ig_vgrid_rt_t *vg = (ig_vgrid_rt_t *)ud;
    if (!vg || !ev || !ev->ctx) return;
    int32_t raw_tot = ig_sig_get_i32(ev->ctx, vg->total_sig);
    if (raw_tot <= 0) return;
    uint32_t tot  = (uint32_t)raw_tot;
    uint32_t cols = vg->cols > 0u ? vg->cols : 1u;

    /* Ctrl+A / Escape delegated to multi-selection controller when present */
    if (vg->selection &&
        ((ev->key == IG_KEY_ESCAPE) ||
         (((ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u) &&
          ev->key >= IG_KEY_CHAR &&
          ((ev->key - IG_KEY_CHAR) == 'a' || (ev->key - IG_KEY_CHAR) == 'A')))) {
        if (ig_selection_handle_key(vg->selection, ev->key, ev->mods, tot, vg->key_fn, vg->ud)) {
            ev->prevent_default  = true;
            ev->stop_propagation = true;
            return;
        }
    }

    if ((ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) != 0u) return;

    int32_t cur = vg->focus_idx;
    if (vg->selection) {
        cur = ig_selection_focus_index(vg->selection);
    } else if (!ig_sig_is_null(vg->selected_sig)) {
        cur = ig_sig_get_i32(ev->ctx, vg->selected_sig);
    }

    float rem     = ev->ctx->tokens.rem_px > 1.0f ? ev->ctx->tokens.rem_px : 14.0f;
    float pitch_y = fmaxf(1.0f, (vg->row_height_rem + vg->gap_rem) * rem);
    const ig_layout_out_t *lo = ig_node_get_rect_out(ev->ctx, vg->scroll_box);
    float vh = (lo && lo->rect.h > 1.0f) ? lo->rect.h : 400.0f;
    int32_t page_rows = (int32_t)floorf(vh / pitch_y);
    if (page_rows < 1) page_rows = 1;

    int64_t nxt = (int64_t)cur;
    if (ev->key == IG_KEY_LEFT)           nxt = (cur > 0) ? ((int64_t)cur - 1) : 0;
    else if (ev->key == IG_KEY_RIGHT)     nxt = (cur < 0) ? 0 : ((int64_t)cur + 1);
    else if (ev->key == IG_KEY_UP)        nxt = (cur < 0) ? 0 : ((cur >= (int32_t)cols) ? ((int64_t)cur - (int64_t)cols) : (int64_t)cur);
    else if (ev->key == IG_KEY_DOWN)      nxt = (cur < 0) ? 0 : ((int64_t)cur + (int64_t)cols);
    else if (ev->key == IG_KEY_HOME)      nxt = 0;
    else if (ev->key == IG_KEY_END)       nxt = (int64_t)tot - 1;
    else if (ev->key == IG_KEY_PAGE_DOWN) nxt = (int64_t)(cur < 0 ? 0 : cur) + (int64_t)page_rows * (int64_t)cols;
    else if (ev->key == IG_KEY_PAGE_UP)   nxt = (int64_t)(cur < 0 ? 0 : cur) - (int64_t)page_rows * (int64_t)cols;
    else return;

    if (nxt < 0) nxt = 0;
    if (nxt >= (int64_t)tot) nxt = (int64_t)tot - 1;
    vg->focus_idx = (int32_t)nxt;

    if (vg->selection) {
        uint64_t nk = vg->key_fn ? vg->key_fn((uint32_t)nxt, vg->ud) : (uint64_t)nxt;
        if ((ev->mods & IG_MOD_SHIFT) != 0u && ig_selection_mode(vg->selection) == IG_SEL_MULTI) {
            ig_selection_handle_click(vg->selection, (uint32_t)nxt, nk, tot,
                                      vg->key_fn, vg->ud, IG_MOD_SHIFT);
        } else {
            ig_selection_select_one(vg->selection, (uint32_t)nxt, nk);
        }
    }
    if (!ig_sig_is_null(vg->selected_sig)) {
        ig_sig_set_i32(ev->ctx, vg->selected_sig, nxt);
    }

    ig_vgrid_scroll_to_index(ev->ctx, vg, (uint32_t)nxt);
    ev->prevent_default  = true;
    ev->stop_propagation = true;
}

/* ==================== Builder & Queries ==================== */

ig_vgrid_nodes_t ig_build_vgrid(ig_ctx_t *ctx, const ig_vgrid_t *spec) {
    ig_vgrid_nodes_t out = { IG_NODE_NULL, NULL };
    if (!ctx || !spec) return out;

    out.scroll_box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .fill = spec->fill,
            .w    = (ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h
                  : (spec->fill ? ig_grow(1.0f) : ig_rem(22.0f)),
            .pad  = ig_pad_rem(0.5f),
        },
        .style = {
            .bg_tok     = IG_TOK_SURFACE_CARD,
            .border_tok = IG_TOK_NONE,
            .border_w   = 0.0f,
            .radius_rem = 0.55f,
            .elev       = IG_ELEV_1,
            .inner_rim  = 0.14f,
        },
        .role       = IG_A11Y_ROLE_LIST,
        .a11y_label = spec->a11y_label ? spec->a11y_label : "Virtual grid",
    });
    if (ig_node_is_null(out.scroll_box)) return out;

    uint32_t sidx = 0u;
    if (ig_node_resolve(ctx, out.scroll_box, &sidx)) {
        ctx->nodes.layout_hot[sidx].flags |= (IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW | IG_LH_AUTO_GUTTER);
    }
    ig_a11y_set_states(ctx, out.scroll_box, IG_A11Y_STATE_FOCUSABLE, true);

    ig_vgrid_rt_t *vg = (ig_vgrid_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_vgrid_rt_t));
    if (!vg) return out;

    ig_node_t spacer = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, out.scroll_box, spacer);

    vg->alloc          = ctx->alloc;
    vg->ctx            = ctx;
    vg->owner_scope    = ig_scope_current(ctx);
    vg->scroll_box     = out.scroll_box;
    vg->spacer         = spacer;
    vg->total_sig      = spec->total_count;
    vg->selection      = spec->selection;
    vg->selected_sig   = spec->selected_index;
    vg->min_col_rem    = spec->min_col_rem > 0.5f ? spec->min_col_rem : 11.0f;
    vg->row_height_rem = spec->row_height_rem > 0.5f ? spec->row_height_rem : 9.5f;
    vg->gap_rem        = spec->gap_rem > 0.0f ? spec->gap_rem : 0.65f;
    vg->overscan_rows  = spec->overscan_rows > 0u ? spec->overscan_rows : 2u;
    vg->key_fn         = spec->key_fn;
    vg->mount_cell     = spec->mount_cell;
    vg->ud             = spec->ud;
    vg->cols           = 1u;
    vg->focus_idx      = -1;

    ig_on_cleanup(ctx, vg_cleanup, vg);
    ig_effect_create(ctx, vg_count_effect, vg);
    if (vg->selection || !ig_sig_is_null(vg->selected_sig)) {
        ig_effect_create(ctx, vg_sel_effect, vg);
    }
    ig_node_on(ctx, out.scroll_box, IG_EV_SCROLL, false, vg_on_scroll, vg);
    ig_node_on(ctx, out.scroll_box, IG_EV_KEY_DOWN, false, vg_on_key, vg);
    ig_node_on_layout(ctx, out.scroll_box, vg_on_layout, vg);

    out.vg          = vg;
    ctx->build_last = out.scroll_box;
    return out;
}

uint32_t ig_vgrid_cols(const ig_vgrid_rt_t *vg) {
    return vg ? vg->cols : 0u;
}

uint32_t ig_vgrid_mounted_count(const ig_vgrid_rt_t *vg) {
    return vg ? vg->slot_count : 0u;
}

uint32_t ig_vgrid_first_visible_row(const ig_vgrid_rt_t *vg) {
    return vg ? vg->first_row : 0u;
}

uint32_t ig_vgrid_last_visible_row(const ig_vgrid_rt_t *vg) {
    return vg ? vg->last_row : 0u;
}
