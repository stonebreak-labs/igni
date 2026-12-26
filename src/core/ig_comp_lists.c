#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 16. Key-Value Row ==================== */

ig_node_t ig_build_kv_row(ig_ctx_t *ctx, const ig_kv_row_t *spec) {
    ig_node_t row = ig_build_row(ctx, &(ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
        .wrap = true, .pad = ig_pad_xy_rem(0.25f, 0.25f), .w = ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(row)) return row;
    ig_builder_push(ctx, row);
    ig_build_text(ctx, spec->key ? spec->key : "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
    ig_text_t vt = { .role = IG_TYPE_BODY, .fg_tok = ig_comp_tone_fg_tok(spec->tone), .wrap = true, .selectable = spec->selectable };
    if (!ig_sig_is_null(spec->value_sig)) ig_build_text_bind(ctx, spec->value_sig, &vt);
    else                                   ig_build_text(ctx, spec->value ? spec->value : "", &vt);
    ig_builder_pop(ctx);
    ctx->build_last = row;
    return row;
}

/* ==================== 17. Selectable / Sortable Data Table ==================== */

typedef struct ig_table_rt {
    ig_alloc_t          alloc;
    ig_ctx_t           *ctx;
    ig_node_t           tbl_node;
    ig_scope_t          owner_scope;
    struct ig_table_rt *next;
    uint32_t            col_count;
    uint32_t            row_count;
    bool                interactive_rows;
    int32_t             hover_vr;
    char              **cells;
    ig_sig_t           *cell_sigs;
    ig_effect_t        *cell_effs;
    const char       *(*cell_str_fn)(ig_ctx_t *ctx, const struct ig_table_rt *rt, uint32_t orig_row, uint32_t col);
    uint32_t           *order;
    ig_node_t          *hdr_btns;
    ig_node_t          *hdr_icons;
    ig_node_t          *row_nodes;
    ig_node_t          *cell_nodes;
    ig_sig_t            sel_sig;
    ig_sig_t            sort_col_sig;
    ig_sig_t            sort_asc_sig;
    void              (*on_select)(ig_ctx_t *ctx, int32_t orig_row, void *ud);
    void               *ud;
} ig_table_rt_t;

typedef struct {
    ig_table_rt_t *rt;
    uint32_t       orig_row;
    uint32_t       col;
} ig_tbl_cell_ud_t;

typedef struct {
    ig_alloc_t     alloc;
    ig_table_rt_t *rt;
    uint32_t        idx;
} ig_tbl_ud_t;

static void ig_table_free(void *ud) {
    ig_table_rt_t *rt = (ig_table_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        ig_table_rt_t *prev = NULL;
        ig_table_rt_t *cur  = (ig_table_rt_t *)rt->ctx->table_head;
        while (cur) {
            if (cur == rt) {
                if (prev) prev->next = cur->next;
                else      rt->ctx->table_head = cur->next;
                break;
            }
            prev = cur;
            cur  = cur->next;
        }
    }
    ig_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->row_count * rt->col_count; i++) ig_mem_free(&a, rt->cells[i]);
    ig_mem_free(&a, rt->cells);
    ig_mem_free(&a, rt->cell_sigs);
    ig_mem_free(&a, rt->cell_effs);
    ig_mem_free(&a, rt->order);
    ig_mem_free(&a, rt->hdr_btns);
    ig_mem_free(&a, rt->hdr_icons);
    ig_mem_free(&a, rt->row_nodes);
    ig_mem_free(&a, rt->cell_nodes);
    ig_mem_free(&a, rt);
}

static const char *ig_table_cell_str_untracked(ig_ctx_t *ctx, const ig_table_rt_t *rt,
                                               uint32_t orig_row, uint32_t col) {
    uint32_t flat = orig_row * rt->col_count + col;
    if (rt->cell_sigs && !ig_sig_is_null(rt->cell_sigs[flat])) {
        ig_untrack_begin(ctx);
        const char *s = ig_sig_get_str(ctx, rt->cell_sigs[flat]);
        ig_untrack_end(ctx);
        return s ? s : "";
    }
    return (rt->cells && rt->cells[flat]) ? rt->cells[flat] : "";
}

static void ig_table_cell_sig_sync(ig_ctx_t *ctx, void *ud) {
    ig_tbl_cell_ud_t *cu = (ig_tbl_cell_ud_t *)ud;
    if (!cu || !cu->rt) return;
    ig_table_rt_t *rt = cu->rt;
    uint32_t flat = cu->orig_row * rt->col_count + cu->col;
    if (!rt->cell_sigs || ig_sig_is_null(rt->cell_sigs[flat])) return;
    const char *txt = ig_sig_get_str(ctx, rt->cell_sigs[flat]);
    /* Find current visual row corresponding to orig_row (handles sorted tables) */
    uint32_t vr = cu->orig_row;
    for (uint32_t i = 0u; i < rt->row_count; i++) {
        if (rt->order[i] == cu->orig_row) { vr = i; break; }
    }
    if (vr < rt->row_count) {
        ig_node_t tn = rt->cell_nodes[vr * rt->col_count + cu->col];
        if (ig_node_is_alive(ctx, tn)) {
            ig_node_set_text(ctx, tn, txt ? txt : "");
        }
    }
}

static bool ig_table_wire_cell_sig(ig_ctx_t *ctx, ig_table_rt_t *rt,
                                   uint32_t orig_row, uint32_t col, ig_sig_t str_sig) {
    if (!ctx || !rt || orig_row >= rt->row_count || col >= rt->col_count) return false;
    uint32_t total = rt->row_count * rt->col_count;
    if (!rt->cell_sigs) {
        rt->cell_sigs = (ig_sig_t *)ig_mem_calloc(&rt->alloc, total, sizeof(ig_sig_t));
        if (!rt->cell_sigs) return false;
    }
    if (!rt->cell_effs) {
        rt->cell_effs = (ig_effect_t *)ig_mem_calloc(&rt->alloc, total, sizeof(ig_effect_t));
        if (!rt->cell_effs) return false;
    }
    uint32_t flat = orig_row * rt->col_count + col;
    if (!ig_effect_is_null(rt->cell_effs[flat])) {
        ig_effect_dispose(ctx, rt->cell_effs[flat]);
        rt->cell_effs[flat] = IG_EFFECT_NULL;
    }
    rt->cell_sigs[flat] = str_sig;
    rt->cell_str_fn     = ig_table_cell_str_untracked;
    if (ig_sig_is_null(str_sig)) return true;

    /* Enable paint-only fixed_box fast path on every visual row cell in this column */
    for (uint32_t vr = 0u; vr < rt->row_count; vr++) {
        ig_node_t tn = rt->cell_nodes[vr * rt->col_count + col];
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, tn, &tidx)) {
            ig_node_set_text_fixed_box(ctx, tn, true);
            ig_lh_set_w(&ctx->nodes.layout_hot[tidx], ig_pct(100.0f));
            ig_node_mark_dirty(ctx, tn, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
    }

    ig_scope_push(ctx, rt->owner_scope);
    ig_tbl_cell_ud_t *cu = (ig_tbl_cell_ud_t *)ig_scope_alloc(ctx, sizeof(ig_tbl_cell_ud_t));
    if (cu) {
        cu->rt       = rt;
        cu->orig_row = orig_row;
        cu->col      = col;
        rt->cell_effs[flat] = ig_effect_create(ctx, ig_table_cell_sig_sync, cu);
    }
    ig_scope_pop(ctx);
    return cu != NULL;
}

bool ig_table_set_cell_sig(ig_ctx_t *ctx, ig_node_t table_node,
                           uint32_t orig_row, uint32_t col, ig_sig_t str_sig) {
    if (!ctx || !ig_node_is_alive(ctx, table_node)) return false;
    for (ig_table_rt_t *rt = (ig_table_rt_t *)ctx->table_head; rt; rt = rt->next) {
        if (ig_node_eq(rt->tbl_node, table_node)) {
            return ig_table_wire_cell_sig(ctx, rt, orig_row, col, str_sig);
        }
    }
    return false;
}

static void ig_tbl_ud_free(void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void ig_table_paint_row_bg(ig_ctx_t *ctx, ig_table_rt_t *rt, uint32_t vr, bool is_sel) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!tok || vr >= rt->row_count) return;
    if (is_sel) {
        ig_node_set_bg_tok(ctx, rt->row_nodes[vr], IG_TOK_SURFACE_TINTED);
    } else if (rt->interactive_rows && (int32_t)vr == rt->hover_vr) {
        ig_node_set_bg_color(ctx, rt->row_nodes[vr],
                              ig_rgba_a(tok->surface_elevated, tok->is_dark ? 0.72f : 0.78f));
    } else if ((vr & 1u) != 0u) {
        ig_node_set_bg_color(ctx, rt->row_nodes[vr],
                              ig_rgba_a(tok->surface_elevated, tok->is_dark ? 0.34f : 0.42f));
    } else {
        ig_node_set_bg_tok(ctx, rt->row_nodes[vr], IG_TOK_NONE);
    }
}

static bool ig_table_parse_metric(const char *s, double *out_val, int *out_dim) {
    if (!s) return false;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return false;
    bool neg = false;
    if (*s == '-') { neg = true; s++; }
    else if (*s == '+') { s++; }
    if (!(*s >= '0' && *s <= '9') && !(*s == '.' && s[1] >= '0' && s[1] <= '9')) return false;

    double val = 0.0;
    while (*s >= '0' && *s <= '9') {
        val = val * 10.0 + (double)(*s - '0');
        s++;
    }
    if (*s == '.') {
        s++;
        double frac = 0.1;
        while (*s >= '0' && *s <= '9') {
            val += (double)(*s - '0') * frac;
            frac *= 0.1;
            s++;
        }
    }
    if (neg) val = -val;
    while (*s == ' ' || *s == '\t') s++;

    int dim = 0;
    double scale = 1.0;
    if (*s == '\0' || *s == '/') {
        dim = 0;
    } else if (*s == '%') {
        dim = 3;
    } else if (strncmp(s, "ns", 2) == 0 && (s[2] == '\0' || s[2] == '/' || s[2] == ' ')) {
        dim = 1; scale = 1e-9;
    } else if ((strncmp(s, "us", 2) == 0 && (s[2] == '\0' || s[2] == '/' || s[2] == ' ')) ||
               (strncmp(s, "\xC2\xB5s", 3) == 0 && (s[3] == '\0' || s[3] == '/' || s[3] == ' ')) ||
               (strncmp(s, "\xCE\xBCs", 3) == 0 && (s[3] == '\0' || s[3] == '/' || s[3] == ' '))) {
        dim = 1; scale = 1e-6;
    } else if (strncmp(s, "ms", 2) == 0 && (s[2] == '\0' || s[2] == '/' || s[2] == ' ')) {
        dim = 1; scale = 1e-3;
    } else if (s[0] == 's' && (s[1] == '\0' || s[1] == '/' || s[1] == ' ')) {
        dim = 1; scale = 1.0;
    } else if (strncmp(s, "TiB", 3) == 0) {
        dim = 2; scale = 1099511627776.0;
    } else if (strncmp(s, "TB", 2) == 0) {
        dim = 2; scale = 1e12;
    } else if (strncmp(s, "GiB", 3) == 0) {
        dim = 2; scale = 1073741824.0;
    } else if (strncmp(s, "GB", 2) == 0) {
        dim = 2; scale = 1e9;
    } else if (strncmp(s, "MiB", 3) == 0) {
        dim = 2; scale = 1048576.0;
    } else if (strncmp(s, "MB", 2) == 0) {
        dim = 2; scale = 1e6;
    } else if (strncmp(s, "KiB", 3) == 0) {
        dim = 2; scale = 1024.0;
    } else if (strncmp(s, "KB", 2) == 0) {
        dim = 2; scale = 1e3;
    } else if (s[0] == 'B' && (s[1] == '\0' || s[1] == '/' || s[1] == ' ')) {
        dim = 2; scale = 1.0;
    } else {
        return false;
    }

    *out_val = val * scale;
    *out_dim = dim;
    return true;
}

static int ig_table_compare_cells(const char *a, const char *b) {
    const char *sa = a ? a : "";
    const char *sb = b ? b : "";
    double va = 0.0, vb = 0.0;
    int da = 0, db = 0;
    if (ig_table_parse_metric(sa, &va, &da) && ig_table_parse_metric(sb, &vb, &db) && da == db) {
        if (va < vb) return -1;
        if (va > vb) return 1;
        return 0;
    }
    return strcmp(sa, sb);
}

static void ig_table_sync(ig_ctx_t *ctx, void *ud) {
    ig_table_rt_t *rt = (ig_table_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    int32_t scol = ig_sig_get_i32(ctx, rt->sort_col_sig);
    bool    sasc = ig_sig_get_bool(ctx, rt->sort_asc_sig);
    int32_t sel  = ig_sig_get_i32(ctx, rt->sel_sig);

    for (uint32_t r = 0u; r < rt->row_count; r++) rt->order[r] = r;
    if (scol >= 0 && (uint32_t)scol < rt->col_count) {
        for (uint32_t i = 1u; i < rt->row_count; i++) {
            uint32_t key = rt->order[i];
            const char *ks = rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, key, (uint32_t)scol)
                                             : rt->cells[key * rt->col_count + (uint32_t)scol];
            uint32_t j = i;
            while (j > 0u) {
                uint32_t prev = rt->order[j - 1u];
                const char *ps = rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, prev, (uint32_t)scol)
                                                 : rt->cells[prev * rt->col_count + (uint32_t)scol];
                int cmp = ig_table_compare_cells(ps, ks);
                if (sasc ? (cmp <= 0) : (cmp >= 0)) break;
                rt->order[j] = rt->order[j - 1u];
                j--;
            }
            rt->order[j] = key;
        }
    }

    for (uint32_t c = 0u; c < rt->col_count; c++) {
        if (ig_node_is_alive(ctx, rt->hdr_icons[c])) {
            bool active = ((int32_t)c == scol);
            ig_node_set_display(ctx, rt->hdr_icons[c], active ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            if (active) {
                ig_node_set_icon(ctx, rt->hdr_icons[c],
                                  sasc ? IG_ICON_CHEVRON_UP : IG_ICON_CHEVRON_DOWN,
                                  0.85f, IG_TOK_ACCENT_FG, ig_rgba(0, 0, 0, 0));
            }
        }
    }

    for (uint32_t vr = 0u; vr < rt->row_count; vr++) {
        uint32_t orig = rt->order[vr];
        bool is_sel = rt->interactive_rows && ((int32_t)orig == sel);
        ig_table_paint_row_bg(ctx, rt, vr, is_sel);
        ig_a11y_set_states(ctx, rt->row_nodes[vr], IG_A11Y_STATE_SELECTED, is_sel);
        if (rt->interactive_rows && rt->col_count > 0u) {
            const char *c0 = rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, orig, 0u)
                                             : rt->cells[orig * rt->col_count + 0u];
            const char *c1 = (rt->col_count > 1u)
                           ? (rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, orig, 1u)
                                              : rt->cells[orig * rt->col_count + 1u])
                           : NULL;
            char row_lbl[160];
            if (c0 && c0[0] && c1 && c1[0]) {
                snprintf(row_lbl, sizeof(row_lbl), "%.72s %.72s", c0, c1);
            } else if (c0 && c0[0]) {
                snprintf(row_lbl, sizeof(row_lbl), "%.144s", c0);
            } else {
                snprintf(row_lbl, sizeof(row_lbl), "Row %u", vr + 1u);
            }
            ig_a11y_set_label(ctx, rt->row_nodes[vr], row_lbl);
        }
        for (uint32_t c = 0u; c < rt->col_count; c++) {
            const char *txt = rt->cell_str_fn ? rt->cell_str_fn(ctx, rt, orig, c)
                                              : rt->cells[orig * rt->col_count + c];
            ig_node_set_text(ctx, rt->cell_nodes[vr * rt->col_count + c], txt ? txt : "");
        }
    }
}

static void ig_table_hdr_click(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, u->rt->sort_col_sig);
    if (cur == (int32_t)u->idx) {
        ig_sig_set_bool(ev->ctx, u->rt->sort_asc_sig, !ig_sig_get_bool(ev->ctx, u->rt->sort_asc_sig));
    } else {
        IG_BATCH(ev->ctx) {
            ig_sig_set_i32(ev->ctx, u->rt->sort_col_sig, (int32_t)u->idx);
            ig_sig_set_bool(ev->ctx, u->rt->sort_asc_sig, true);
        }
    }
}

static void ig_table_hdr_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        ig_table_hdr_click(ev, ud);
        ev->prevent_default = true;
    }
}

static void ig_table_hdr_enter(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u || !u->rt || u->idx >= u->rt->col_count) return;
    ig_node_set_bg_tok(ev->ctx, u->rt->hdr_btns[u->idx], IG_TOK_SURFACE_HOVER);
}

static void ig_table_hdr_leave(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u || !u->rt || u->idx >= u->rt->col_count) return;
    ig_node_set_bg_tok(ev->ctx, u->rt->hdr_btns[u->idx], IG_TOK_NONE);
}

static void ig_table_row_enter(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u || !u->rt || !u->rt->interactive_rows || u->idx >= u->rt->row_count) return;
    u->rt->hover_vr = (int32_t)u->idx;
    int32_t sel = ig_sig_get_i32(ev->ctx, u->rt->sel_sig);
    bool is_sel = ((int32_t)u->rt->order[u->idx] == sel);
    ig_table_paint_row_bg(ev->ctx, u->rt, u->idx, is_sel);
}

static void ig_table_row_leave(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (!u || !u->rt || !u->rt->interactive_rows || u->idx >= u->rt->row_count) return;
    if (u->rt->hover_vr == (int32_t)u->idx) u->rt->hover_vr = -1;
    int32_t sel = ig_sig_get_i32(ev->ctx, u->rt->sel_sig);
    bool is_sel = ((int32_t)u->rt->order[u->idx] == sel);
    ig_table_paint_row_bg(ev->ctx, u->rt, u->idx, is_sel);
}

static void ig_table_row_click(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (u->idx >= u->rt->row_count) return;
    int32_t orig = (int32_t)u->rt->order[u->idx];
    ig_node_t row_node = u->rt->row_nodes[u->idx];
    void (*on_select)(ig_ctx_t *, int32_t, void *) = u->rt->on_select;
    void *cb_ud = u->rt->ud;
    ig_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
    if (on_select && ig_node_is_alive(ev->ctx, row_node)) on_select(ev->ctx, orig, cb_ud);
}

static void ig_table_row_key(ig_ev_t *ev, void *ud) {
    ig_tbl_ud_t *u = (ig_tbl_ud_t *)ud;
    if (u->rt->row_count == 0u) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        if (u->idx < u->rt->row_count) {
            int32_t orig = (int32_t)u->rt->order[u->idx];
            ig_node_t row_node = u->rt->row_nodes[u->idx];
            void (*on_select)(ig_ctx_t *, int32_t, void *) = u->rt->on_select;
            void *cb_ud = u->rt->ud;
            ev->prevent_default = true;
            ig_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
            if (on_select && ig_node_is_alive(ev->ctx, row_node)) on_select(ev->ctx, orig, cb_ud);
        }
        return;
    }
    int32_t nxt = (int32_t)u->idx;
    if (ev->key == IG_KEY_DOWN)      nxt = (nxt + 1 < (int32_t)u->rt->row_count) ? (nxt + 1) : nxt;
    else if (ev->key == IG_KEY_UP)   nxt = (nxt > 0) ? (nxt - 1) : 0;
    else if (ev->key == IG_KEY_HOME) nxt = 0;
    else if (ev->key == IG_KEY_END)  nxt = (int32_t)u->rt->row_count - 1;
    else return;
    int32_t orig = (int32_t)u->rt->order[nxt];
    ig_node_t target_row = u->rt->row_nodes[nxt];
    void (*on_select)(ig_ctx_t *, int32_t, void *) = u->rt->on_select;
    void *cb_ud = u->rt->ud;
    ev->prevent_default = true;
    ig_sig_set_i32(ev->ctx, u->rt->sel_sig, orig);
    if (ig_node_is_alive(ev->ctx, target_row)) {
        ig_focus_set(ev->ctx, target_row);
    }
    if (on_select && ig_node_is_alive(ev->ctx, target_row)) on_select(ev->ctx, orig, cb_ud);
}

ig_node_t ig_build_table_plain_(ig_ctx_t *ctx, const ig_table_t *spec) {
    ig_node_t tbl = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.70f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f },
        .role   = IG_A11Y_ROLE_TABLE,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Data table",
    });
    if (!spec || spec->col_count == 0u || ig_node_is_null(tbl)) return tbl;
    {
        uint32_t tbl_idx = 0u;
        if (ig_node_resolve(ctx, tbl, &tbl_idx)) {
            ctx->nodes.layout_hot[tbl_idx].flags |= (IG_LH_SCROLL_X | IG_LH_CLIP_OVERFLOW);
        }
    }

    bool interactive_rows = (spec->on_select != NULL) || !ig_sig_is_null(spec->selected_row);

    ig_table_rt_t *rt = (ig_table_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_table_rt_t));
    if (!rt) return tbl;
    rt->alloc            = ctx->alloc;
    rt->ctx              = ctx;
    rt->tbl_node         = tbl;
    rt->owner_scope      = ig_scope_current(ctx);
    rt->next             = (ig_table_rt_t *)ctx->table_head;
    ctx->table_head      = rt;
    rt->col_count        = spec->col_count;
    rt->row_count        = spec->row_count;
    rt->interactive_rows = interactive_rows;
    rt->hover_vr         = -1;
    rt->sel_sig          = !ig_sig_is_null(spec->selected_row) ? spec->selected_row : ig_sig_i32(ctx, -1);
    rt->sort_col_sig     = !ig_sig_is_null(spec->sort_col)     ? spec->sort_col     : ig_sig_i32(ctx, -1);
    rt->sort_asc_sig     = !ig_sig_is_null(spec->sort_asc)     ? spec->sort_asc     : ig_sig_bool(ctx, true);
    rt->on_select        = spec->on_select;
    rt->ud               = spec->ud;
    rt->hdr_btns         = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->col_count, sizeof(ig_node_t));
    rt->hdr_icons        = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->col_count, sizeof(ig_node_t));
    if (spec->row_count > 0u) {
        rt->order      = (uint32_t *)ig_mem_calloc(&ctx->alloc, spec->row_count, sizeof(uint32_t));
        rt->row_nodes  = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->row_count, sizeof(ig_node_t));
        rt->cell_nodes = (ig_node_t *)ig_mem_calloc(&ctx->alloc, spec->row_count * spec->col_count, sizeof(ig_node_t));
        rt->cells      = (char **)ig_mem_calloc(&ctx->alloc, spec->row_count * spec->col_count, sizeof(char *));
        for (uint32_t i = 0u; i < spec->row_count * spec->col_count; i++) {
            rt->cells[i] = ig_strdup_alloc(&ctx->alloc, (spec->cells && spec->cells[i]) ? spec->cells[i] : "");
        }
    }

    ig_builder_push(ctx, tbl);
    /* Inner full-width or horizontally-scrollable table canvas so narrow viewports never crush columns */
    ig_node_t inner = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                    .min_w = ig_rem((float)spec->col_count * 8.0f) },
    });
    ig_builder_push(ctx, inner);
    /* Header row (clean transparent editorial header separated by hairline) */
    ig_node_t hrow = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .w = ig_pct(100.0f),
                    .pad = ig_pad_xy_rem(0.45f, 0.45f) },
        .style  = { .bg_tok = IG_TOK_NONE },
        .role   = IG_A11Y_ROLE_ROW,
    });
    ig_builder_push(ctx, hrow);
    for (uint32_t c = 0u; c < spec->col_count; c++) {
        float w = spec->cols[c].weight > 0.0f ? spec->cols[c].weight : 1.0f;
        const char *title = spec->cols[c].title ? spec->cols[c].title : "Col";
        ig_node_t hc = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.30f),
                        .pad = ig_pad_xy_rem(0.75f, 0.25f), .w = ig_grow(w), .min_h = ig_rem(2.30f) },
            .role   = spec->cols[c].sortable ? IG_A11Y_ROLE_BUTTON : IG_A11Y_ROLE_CELL,
            .a11y_label = title,
        });
        uint32_t hidx = 0u;
        if (ig_node_resolve(ctx, hc, &hidx)) {
            ctx->nodes.layout_hot[hidx].flex_grow = w;
            if (spec->cols[c].sortable) ctx->nodes.style_hot[hidx].cursor = (uint8_t)IG_CURSOR_POINTER;
        }
        if (spec->cols[c].sortable) ig_a11y_set_states(ctx, hc, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, hc);
        ig_build_text(ctx, title, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
        });
        if (spec->cols[c].sortable) {
            rt->hdr_icons[c] = ig_build_icon(ctx, IG_ICON_CHEVRON_UP, &(ig_icon_spec_t){
                .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
            });
            ig_node_set_display(ctx, rt->hdr_icons[c], IG_DISPLAY_NONE);
            ig_tbl_ud_t *u = (ig_tbl_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tbl_ud_t));
            if (u) {
                u->alloc = ctx->alloc;
                u->rt    = rt;
                u->idx   = c;
                ig_on_cleanup(ctx, ig_tbl_ud_free, u);
                ig_node_on(ctx, hc, IG_EV_CLICK,         false, ig_table_hdr_click, u);
                ig_node_on(ctx, hc, IG_EV_KEY_DOWN,      false, ig_table_hdr_key,   u);
                ig_node_on(ctx, hc, IG_EV_POINTER_ENTER, false, ig_table_hdr_enter, u);
                ig_node_on(ctx, hc, IG_EV_POINTER_LEAVE, false, ig_table_hdr_leave, u);
            }
        }
        ig_builder_pop(ctx);
        rt->hdr_btns[c] = hc;
    }
    ig_builder_pop(ctx);

    /* Subtle 1px horizontal hairline header divider (zero heavy gridlines) */
    {
        ig_node_t hdiv = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        });
        ig_node_set_pointer_events(ctx, hdiv, IG_PE_NONE);
    }

    /* Data rows with 1px hairline separators and generous breathing room */
    for (uint32_t r = 0u; r < spec->row_count; r++) {
        if (r > 0u) {
            ig_node_t rdiv = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            });
            ig_node_set_pointer_events(ctx, rdiv, IG_PE_NONE);
        }
        ig_node_t dr = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.35f, 0.55f), .min_h = ig_rem(2.55f) },
            .role   = IG_A11Y_ROLE_ROW,
        });
        if (interactive_rows) {
            uint32_t ridx = 0u;
            if (ig_node_resolve(ctx, dr, &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_POINTER;
            ig_a11y_set_states(ctx, dr, IG_A11Y_STATE_FOCUSABLE, true);
        }
        ig_builder_push(ctx, dr);
        for (uint32_t c = 0u; c < spec->col_count; c++) {
            float w = spec->cols[c].weight > 0.0f ? spec->cols[c].weight : 1.0f;
            ig_node_t cell = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                            .pad = ig_pad_xy_rem(0.75f, 0.05f), .w = ig_grow(w) },
                .role   = IG_A11Y_ROLE_CELL,
            });
            uint32_t cidx = 0u;
            if (ig_node_resolve(ctx, cell, &cidx)) ctx->nodes.layout_hot[cidx].flex_grow = w;
            ig_builder_push(ctx, cell);
            rt->cell_nodes[r * spec->col_count + c] = ig_build_text(ctx, "", &(ig_text_t){
                .role   = IG_TYPE_SMALL,
                .fg_tok = (c == 0u) ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                .wrap   = true,
            });
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);
        rt->row_nodes[r] = dr;

        if (interactive_rows) {
            ig_tbl_ud_t *u = (ig_tbl_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tbl_ud_t));
            if (u) {
                u->alloc = ctx->alloc;
                u->rt    = rt;
                u->idx   = r;
                ig_on_cleanup(ctx, ig_tbl_ud_free, u);
                ig_node_on(ctx, dr, IG_EV_POINTER_ENTER, false, ig_table_row_enter, u);
                ig_node_on(ctx, dr, IG_EV_POINTER_LEAVE, false, ig_table_row_leave, u);
                ig_node_on(ctx, dr, IG_EV_CLICK,         false, ig_table_row_click, u);
                ig_node_on(ctx, dr, IG_EV_KEY_DOWN,      false, ig_table_row_key,   u);
            }
        }
    }
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_table_free, rt);
    ig_effect_create(ctx, ig_table_sync, rt);
    ctx->build_last = tbl;
    return tbl;
}

ig_node_t ig_build_table(ig_ctx_t *ctx, const ig_table_t *spec) {
    ig_node_t tbl = ig_build_table_plain_(ctx, spec);
    if (!ig_node_is_null(tbl) && spec && spec->cell_sigs) {
        for (uint32_t r = 0u; r < spec->row_count; r++) {
            for (uint32_t c = 0u; c < spec->col_count; c++) {
                ig_sig_t cs = spec->cell_sigs[r * spec->col_count + c];
                if (!ig_sig_is_null(cs)) {
                    ig_table_set_cell_sig(ctx, tbl, r, c, cs);
                }
            }
        }
    }
    return tbl;
}


/* ==================== 19. 100k-Row Virtualized List Wrapper ==================== */

typedef struct {
    ig_alloc_t         alloc;
    ig_node_t          scroll_box;
    ig_virtual_list_t *vl;
    ig_sig_t           total_sig;
    ig_sig_t           sel_sig;
    float               row_h_rem;
} ig_vlist_wrap_rt_t;

static void ig_vlist_wrap_free(void *ud) {
    ig_vlist_wrap_rt_t *rt = (ig_vlist_wrap_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void ig_vlist_key(ig_ev_t *ev, void *ud) {
    ig_vlist_wrap_rt_t *rt = (ig_vlist_wrap_rt_t *)ud;
    int32_t tot = ig_sig_get_i32(ev->ctx, rt->total_sig);
    if (tot <= 0 || ig_sig_is_null(rt->sel_sig)) return;
    int32_t cur = ig_sig_get_i32(ev->ctx, rt->sel_sig);
    int32_t nxt = cur;
    if (ev->key == IG_KEY_DOWN)           nxt = cur + 1;
    else if (ev->key == IG_KEY_UP)        nxt = cur - 1;
    else if (ev->key == IG_KEY_PAGE_DOWN) nxt = cur + 10;
    else if (ev->key == IG_KEY_PAGE_UP)   nxt = cur - 10;
    else if (ev->key == IG_KEY_HOME)      nxt = 0;
    else if (ev->key == IG_KEY_END)       nxt = tot - 1;
    else return;
    if (nxt < 0) nxt = 0;
    if (nxt >= tot) nxt = tot - 1;
    ig_sig_set_i32(ev->ctx, rt->sel_sig, nxt);
    float row_h = rt->row_h_rem * ev->ctx->tokens.rem_px;
    float target_y = (float)nxt * row_h;
    const ig_layout_out_t *lo = ig_node_get_rect_out(ev->ctx, rt->scroll_box);
    if (lo) {
        float sy = lo->scroll_y;
        float vh = lo->rect.h > 1.0f ? lo->rect.h : 200.0f;
        if (target_y < sy) sy = target_y;
        else if (target_y + row_h > sy + vh) sy = target_y + row_h - vh;
        ig_node_set_scroll(ev->ctx, rt->scroll_box, 0.0f, sy);
        ig_virtual_list_sync(ev->ctx, rt->vl);
    }
    ev->prevent_default = true;
}

static void ig_vlist_sel_effect(ig_ctx_t *ctx, void *ud) {
    ig_vlist_wrap_rt_t *rt = (ig_vlist_wrap_rt_t *)ud;
    if (!rt || !rt->vl || ig_sig_is_null(rt->sel_sig)) return;
    int32_t sel = ig_sig_get_i32(ctx, rt->sel_sig);
    ig_virtual_list_set_selected(ctx, rt->vl, sel);
}

ig_vlist_nodes_t ig_build_vlist(ig_ctx_t *ctx, const ig_vlist_t *spec) {
    ig_vlist_nodes_t out = { IG_NODE_NULL, NULL };
    if (!spec) return out;
    out.scroll_box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .fill = spec->fill,
            .w    = (ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h    = (ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h
                  : (spec->fill ? ig_grow(1.0f) : ig_rem(14.0f)),
        },
        .style = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                   .border_w = 0.0f, .radius_rem = 0.55f, .elev = IG_ELEV_1,
                   .inner_rim = 0.14f },
        .role  = IG_A11Y_ROLE_LIST,
        .a11y_label = spec->a11y_label ? spec->a11y_label : "Virtual list",
    });
    if (ig_node_is_null(out.scroll_box)) return out;
    uint32_t sidx = 0u;
    if (ig_node_resolve(ctx, out.scroll_box, &sidx)) {
        ctx->nodes.layout_hot[sidx].flags |= (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW | IG_LH_AUTO_GUTTER);
    }
    ig_a11y_set_states(ctx, out.scroll_box, IG_A11Y_STATE_FOCUSABLE, true);

    float rh = spec->row_height_rem > 0.5f ? spec->row_height_rem : 2.25f;
    uint32_t ov = spec->overscan ? spec->overscan : 3u;
    out.vl = ig_virtual_list_create(ctx, out.scroll_box, spec->total_count, rh, ov,
                                     spec->key_fn, spec->mount_row, spec->ud);

    ig_vlist_wrap_rt_t *rt = (ig_vlist_wrap_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_vlist_wrap_rt_t));
    if (rt) {
        rt->alloc      = ctx->alloc;
        rt->scroll_box = out.scroll_box;
        rt->vl         = out.vl;
        rt->total_sig  = spec->total_count;
        rt->sel_sig    = spec->selected_index;
        rt->row_h_rem  = rh;
        ig_on_cleanup(ctx, ig_vlist_wrap_free, rt);
        ig_node_on(ctx, out.scroll_box, IG_EV_KEY_DOWN, false, ig_vlist_key, rt);
        if (!ig_sig_is_null(rt->sel_sig)) {
            ig_effect_create(ctx, ig_vlist_sel_effect, rt);
        }
    }
    ctx->build_last = out.scroll_box;
    return out;
}

