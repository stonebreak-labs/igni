#ifndef IGNI_COMP_INTERNAL_H
#define IGNI_COMP_INTERNAL_H

#include "ig_internal.h"

/* ==================== Shared Component Helpers (ig_comp_shared.c) ==================== */

ig_color_tok_t ig_comp_tone_fg_tok(ig_tone_t tone);
ig_color_tok_t ig_comp_tone_fill_tok(ig_tone_t tone);
ig_rgba_t      ig_comp_tone_color_resolved(const ig_tokens_t *tok, ig_tone_t tone);
ig_node_t      ig_comp_find_win_root(const ig_ctx_t *ctx, ig_node_t node);
ig_node_t      ig_comp_find_portal_root(const ig_ctx_t *ctx, ig_node_t node);
ig_node_t      ig_comp_resolve_builder_portal_root(const ig_ctx_t *ctx, ig_node_t fallback_wroot);
ig_rect_t      ig_comp_portal_bounds(const ig_ctx_t *ctx, ig_win_t win, ig_node_t proot);
ig_win_t       ig_comp_find_win_handle(const ig_ctx_t *ctx, ig_node_t node);
bool           ig_comp_node_is_descendant_of(const ig_ctx_t *ctx, ig_node_t node, ig_node_t anc);
bool           ig_comp_node_in_popover(const ig_ctx_t *ctx, ig_node_t node);
uint32_t       ig_comp_node_depth(const ig_ctx_t *ctx, ig_node_t node);

typedef struct {
    uint32_t in_trap;
    uint32_t in_popover;
    uint32_t focus_in;
    uint32_t depth;
} ig_scoped_ovl_rank_t;

bool           ig_comp_scoped_ovl_rank(const ig_ctx_t *ctx, ig_node_t portal_root,
                                       ig_node_t ev_target, bool bare_key,
                                       ig_scoped_ovl_rank_t *out);
bool           ig_comp_scoped_ovl_rank_better(ig_scoped_ovl_rank_t a, ig_scoped_ovl_rank_t b);
void           ig_comp_ovl_set_open(ig_ctx_t *ctx, ig_overlay_layer_t layer, bool *counted, bool open);
bool           ig_comp_ovl_higher_open(const ig_ctx_t *ctx, ig_overlay_layer_t my_layer);
ig_scope_t     ig_comp_win_ensure_svc_scope(ig_ctx_t *ctx, uint32_t widx);

/* ==================== TextArea Internal State (ig_comp_textarea*.c) ==================== */

typedef struct {
    uint32_t byte_start;
    uint32_t byte_end;
    uint32_t next_start;
    float    width_px;
} ig_ta_vline_t;

typedef struct {
    ig_node_t sel_node;
    ig_node_t txt_node;
} ig_ta_slot_t;

typedef struct {
    ig_alloc_t        alloc;
    ig_ctx_t         *ctx;
    ig_scope_t        owner_scope;
    ig_node_t         box;
    ig_node_t         canvas_box;
    ig_node_t         ph_node;
    ig_node_t         caret_node;
    ig_doc_t          doc;
    bool              owns_doc;
    ig_sig_t          value_sig;
    char             *placeholder;
    uint32_t          min_rows;
    uint32_t          max_rows;
    bool              monospace;
    bool              disabled;
    bool              read_only;
    bool              submit_on_enter;
    bool              hovered;
    bool              syncing_sig;
    bool              in_layout_sync;
    bool              has_pref_x;
    float             pref_x;
    float             last_wrap_w;
    float             last_box_h;
    float             last_dpi;
    float             scroll_y;
    ig_ta_vline_t    *lines;
    uint32_t          line_count;
    uint32_t          line_cap;
    ig_ta_slot_t     *slots;
    uint32_t          slot_count;
    uint32_t          slot_cap;
    ig_text_change_fn on_change;
    ig_text_change_fn on_submit;
    void             *ud;
} ig_ta_rt_t;

size_t   ig_ta_utf8_next(const char *s, size_t len, size_t pos);
void     ig_ta_build_vlines(ig_ctx_t *ctx, ig_ta_rt_t *rt, const char *s, uint32_t len,
                            float fpx, bool mono, float wrap_w);
uint32_t ig_ta_pos_to_vrow(const ig_ta_rt_t *rt, uint32_t byte_pos);
uint32_t ig_ta_vrow_x_to_pos(ig_ctx_t *ctx, const ig_ta_rt_t *rt, const char *s,
                             uint32_t vrow, float local_x, float fpx, bool mono);
void     ig_ta_sync_border(ig_ctx_t *ctx, ig_ta_rt_t *rt);
float    ig_ta_inner_wrap_w(ig_ctx_t *ctx, const ig_ta_rt_t *rt);
float    ig_ta_line_height(const ig_ctx_t *ctx, ig_node_t box, float fpx);
void     ig_ta_sync_view(ig_ctx_t *ctx, ig_ta_rt_t *rt);

#endif /* IGNI_COMP_INTERNAL_H */
