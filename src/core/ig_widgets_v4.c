#include "ig_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Shared Pure-C11 Helpers (Zero Globals) ==================== */

static ig_node_t w4_find_win_root(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        ig_node_t p = ig_node_parent(ctx, cur);
        if (ig_node_is_null(p)) return cur;
        cur = p;
    }
    return IG_NODE_NULL;
}

static ig_node_t w4_find_portal_root(const ig_ctx_t *ctx, ig_node_t node) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_is_portal_root(ctx, cur)) return cur;
        cur = ig_node_parent(ctx, cur);
    }
    return w4_find_win_root(ctx, node);
}

static bool w4_node_is_desc(const ig_ctx_t *ctx, ig_node_t node, ig_node_t anc) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_eq(cur, anc)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static void w4_ovl_set(ig_ctx_t *ctx, ig_overlay_layer_t layer, bool *counted, bool open) {
    if (!ctx || !counted || (uint32_t)layer >= (uint32_t)IG_OVL_COUNT) return;
    if (open && !*counted) {
        ctx->overlay_open[layer]++;
        *counted = true;
    } else if (!open && *counted) {
        if (ctx->overlay_open[layer] > 0u) ctx->overlay_open[layer]--;
        *counted = false;
    }
}

static bool w4_ovl_higher_open(const ig_ctx_t *ctx, ig_overlay_layer_t my_layer) {
    if (!ctx) return false;
    for (uint32_t i = 0u; i < (uint32_t)my_layer; i++) {
        if (ctx->overlay_open[i] > 0u) return true;
    }
    return false;
}

static bool w4_str_contains_ci(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!hay || !hay[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t i = 0u;
        while (i < nlen && h[i]) {
            unsigned char ca = (unsigned char)h[i];
            unsigned char cb = (unsigned char)needle[i];
            if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
            if (ca != cb) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static void w4_utf8_pop_last(char *buf, size_t *io_len) {
    if (!buf || !io_len || *io_len == 0u) return;
    size_t n = *io_len;
    n--;
    while (n > 0u && (((unsigned char)buf[n]) & 0xC0u) == 0x80u) n--;
    buf[n] = '\0';
    *io_len = n;
}

/* Freestanding-safe float parser (zero strtof/strtod dependency for wasm32 -nostdlib) */
static bool w4_parse_f32(const char *s, float *out) {
    if (!s || !out) return false;
    while (*s == ' ' || *s == '\t') s++;
    bool neg = false;
    if (*s == '-') { neg = true; s++; }
    else if (*s == '+') { s++; }
    double val = 0.0;
    bool any = false;
    while (*s >= '0' && *s <= '9') {
        val = val * 10.0 + (double)(*s - '0');
        any = true;
        s++;
    }
    if (*s == '.') {
        s++;
        double frac = 0.1;
        while (*s >= '0' && *s <= '9') {
            val += (double)(*s - '0') * frac;
            frac *= 0.1;
            any = true;
            s++;
        }
    }
    if (!any) return false;
    *out = (float)(neg ? -val : val);
    return true;
}

static ig_rgba_t w4_tone_solid_bg(const ig_tokens_t *tok, ig_tone_t tone) {
    if (!tok) return ig_rgba(0.0f, 0.5f, 0.75f, 1.0f);
    switch (tone) {
        case IG_TONE_SUCCESS: return tok->success_fg;
        case IG_TONE_WARNING: return tok->warning_bg;
        case IG_TONE_DANGER:  return tok->danger_bg;
        case IG_TONE_MUTED:   return tok->surface_elevated;
        case IG_TONE_DEFAULT:
        case IG_TONE_ACCENT:
        default:              return tok->accent;
    }
}

static bool w4_is_form_control_role(ig_a11y_role_t r) {
    return r == IG_A11Y_ROLE_TEXTBOX ||
           r == IG_A11Y_ROLE_COMBOBOX ||
           r == IG_A11Y_ROLE_SLIDER ||
           r == IG_A11Y_ROLE_CHECKBOX ||
           r == IG_A11Y_ROLE_SWITCH ||
           r == IG_A11Y_ROLE_RADIO;
}

/* ==================== 1. IG_FORM_FIELD ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_node_t  wrap;
    ig_node_t  slot;
    ig_node_t  req_star;
    ig_node_t  msg_row;
    ig_node_t  err_icon;
    ig_node_t  msg_txt;
    char      *label;
    char      *helper;
    char      *static_err;
    ig_sig_t   error_sig;
    ig_sig_t   required_sig;
    bool       static_req;
    bool       layout_synced;
} w4_ff_rt_t;

static void w4_ff_free(void *ud) {
    w4_ff_rt_t *rt = (w4_ff_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->label);
    ig_mem_free(&a, rt->helper);
    ig_mem_free(&a, rt->static_err);
    ig_mem_free(&a, rt);
}

static void w4_ff_propagate_rec(ig_ctx_t *ctx, ig_node_t node, const char *label,
                                const char *desc, bool required, bool invalid) {
    if (!ig_node_is_alive(ctx, node)) return;
    ig_a11y_info_t info;
    if (ig_a11y_get_info(ctx, node, &info) && w4_is_form_control_role(info.role)) {
        if (label && label[0]) {
            ig_a11y_set_label(ctx, node, label);
        }
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_REQUIRED, required);
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_INVALID, invalid);
        if (desc && desc[0]) {
            ig_a11y_set_description(ctx, node, desc);
        } else {
            ig_a11y_set_description(ctx, node, NULL);
        }
        /* Subtle invalid border highlight on recessed form inputs (paint-only!) */
        if (info.role == IG_A11Y_ROLE_TEXTBOX ||
            info.role == IG_A11Y_ROLE_COMBOBOX) {
            uint32_t nidx = 0u;
            if (ig_node_resolve(ctx, node, &nidx)) {
                uint8_t want_bt = (uint8_t)(invalid ? IG_TOK_DANGER_FG : IG_TOK_BORDER_SUBTLE);
                float want_bw   = invalid ? 1.5f : 1.0f;
                if (ctx->nodes.style_hot[nidx].border_tok != want_bt ||
                    fabsf(ctx->nodes.style_hot[nidx].border_w - want_bw) > 0.01f) {
                    ctx->nodes.style_hot[nidx].border_tok = want_bt;
                    ctx->nodes.style_hot[nidx].border_w   = want_bw;
                    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
                }
            }
        }
        return;
    }
    for (ig_node_t c = ig_node_first_child(ctx, node);
         !ig_node_is_null(c);
         c = ig_node_next_sibling(ctx, c)) {
        w4_ff_propagate_rec(ctx, c, label, desc, required, invalid);
    }
}

static void w4_ff_sync(ig_ctx_t *ctx, void *ud) {
    w4_ff_rt_t *rt = (w4_ff_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->slot)) return;

    bool req = rt->static_req;
    if (!ig_sig_is_null(rt->required_sig)) {
        req = ig_sig_get_bool(ctx, rt->required_sig);
    }
    const char *err = rt->static_err;
    if (!ig_sig_is_null(rt->error_sig)) {
        const char *se = ig_sig_get_str(ctx, rt->error_sig);
        if (se && se[0]) err = se;
        else err = NULL;
    }
    bool invalid = (err && err[0] != '\0');
    const char *desc = invalid ? err : (rt->helper && rt->helper[0] ? rt->helper : NULL);

    if (ig_node_is_alive(ctx, rt->req_star)) {
        ig_node_set_display(ctx, rt->req_star, req ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, rt->msg_row) && ig_node_is_alive(ctx, rt->msg_txt)) {
        if (desc && desc[0]) {
            ig_node_set_display(ctx, rt->msg_row, IG_DISPLAY_FLEX);
            if (ig_node_is_alive(ctx, rt->err_icon)) {
                ig_node_set_display(ctx, rt->err_icon, invalid ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            }
            ig_node_set_text_style(ctx, rt->msg_txt, IG_TYPE_SMALL,
                                   invalid ? IG_TOK_DANGER_FG : IG_TOK_FG_SECONDARY,
                                   ig_rgba(0, 0, 0, 0), true);
            ig_node_set_text(ctx, rt->msg_txt, desc);
            ig_a11y_set_role(ctx, rt->msg_row, invalid ? IG_A11Y_ROLE_ALERT : IG_A11Y_ROLE_NONE);
            ig_a11y_set_label(ctx, rt->msg_row, invalid ? desc : NULL);
            ig_a11y_set_value_str(ctx, rt->msg_row, invalid ? "assertive" : NULL);
            ig_a11y_set_role(ctx, rt->msg_txt, invalid ? IG_A11Y_ROLE_ALERT : IG_A11Y_ROLE_TEXT);
        } else {
            ig_node_set_display(ctx, rt->msg_row, IG_DISPLAY_NONE);
        }
    }
    w4_ff_propagate_rec(ctx, rt->slot, rt->label, desc, req, invalid);
}

static void w4_ff_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    w4_ff_rt_t *rt = (w4_ff_rt_t *)ud;
    if (!rt || rt->layout_synced) return;
    rt->layout_synced = true;
    w4_ff_sync(ctx, rt);
}

static void w4_ff_lbl_click(ig_ev_t *ev, void *ud) {
    w4_ff_rt_t *rt = (w4_ff_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->slot)) return;
    ig_node_t first = ig_focus_first_in(ev->ctx, rt->slot);
    if (!ig_node_is_null(first)) ig_focus_set(ev->ctx, first);
}

static ig_node_t w4_form_field_mount(ig_ctx_t *ctx, const ig_form_field_t *spec, bool push_slot) {
    const char *lbl = (spec && spec->label && spec->label[0]) ? spec->label : NULL;
    const char *albl = (spec && spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label : (lbl ? lbl : "Form field");

    ig_node_t wrap = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_COL,
            .gap = ig_rem(0.30f),
            .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
        },
        .role       = IG_A11Y_ROLE_GROUP,
        .a11y_label = albl,
    });
    if (ig_node_is_null(wrap)) return IG_NODE_NULL;

    ig_builder_push(ctx, wrap);

    ig_node_t lbl_row  = IG_NODE_NULL;
    ig_node_t req_star = IG_NODE_NULL;
    if (lbl) {
        lbl_row = ig_build_row(ctx, &(ig_row_t){
            .gap = ig_rem(0.20f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, lbl_row);
        ig_build_text(ctx, lbl, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
        });
        req_star = ig_build_text(ctx, "*", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_DANGER_FG, .non_selectable = true,
        });
        ig_a11y_set_states(ctx, req_star, IG_A11Y_STATE_HIDDEN, true);
        if (!(spec && spec->required)) {
            ig_node_set_display(ctx, req_star, IG_DISPLAY_NONE);
        }
        ig_builder_pop(ctx);
    }

    ig_node_t slot = ig_build_col(ctx, &(ig_col_t){
        .gap = ig_rem(0.25f), .w = ig_pct(100.0f),
    });

    ig_node_t msg_row = ig_build_row(ctx, &(ig_row_t){
        .gap = ig_rem(0.35f), .align_y = IG_CENTER, .w = ig_pct(100.0f),
    });
    ig_node_set_display(ctx, msg_row, IG_DISPLAY_NONE);
    ig_builder_push(ctx, msg_row);
    ig_node_t err_icon = ig_build_icon(ctx, IG_ICON_ERROR, &(ig_icon_spec_t){
        .size_rem = 0.90f, .fg_tok = IG_TOK_DANGER_FG,
    });
    ig_node_set_display(ctx, err_icon, IG_DISPLAY_NONE);
    ig_node_t msg_txt = ig_build_text(ctx, "", &(ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
    });
    {
        uint32_t midx = 0u;
        if (ig_node_resolve(ctx, msg_txt, &midx)) {
            ctx->nodes.layout_hot[midx].flex_grow = 1.0f;
            ig_layout_ext_t *mlx = ig_node_layout_ext_ensure(ctx, midx);
            if (mlx) mlx->min_w = ig_px(0.0f);
        }
    }
    ig_builder_pop(ctx);

    ig_builder_pop(ctx);

    w4_ff_rt_t *rt = (w4_ff_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_ff_rt_t));
    if (rt) {
        rt->alloc        = ctx->alloc;
        rt->ctx          = ctx;
        rt->wrap         = wrap;
        rt->slot         = slot;
        rt->req_star     = req_star;
        rt->msg_row      = msg_row;
        rt->err_icon     = err_icon;
        rt->msg_txt      = msg_txt;
        rt->label        = lbl ? ig_strdup_alloc(&ctx->alloc, lbl) : NULL;
        rt->helper       = (spec && spec->helper) ? ig_strdup_alloc(&ctx->alloc, spec->helper) : NULL;
        rt->static_err   = (spec && spec->error) ? ig_strdup_alloc(&ctx->alloc, spec->error) : NULL;
        rt->error_sig    = spec ? spec->error_sig : IG_SIG_NULL;
        rt->required_sig = spec ? spec->required_sig : IG_SIG_NULL;
        rt->static_req   = spec ? spec->required : false;

        /* Attach rt pointer to slot metadata via user_id? No, keep user_id untouched;
         * use ig_node_set_draggable(false, 0, rt) or a clean on_layout + effect! */
        ig_node_set_draggable(ctx, slot, false, 0x46465254ULL, rt);
        if (!ig_node_is_null(lbl_row)) {
            ig_node_on(ctx, lbl_row, IG_EV_CLICK, false, w4_ff_lbl_click, rt);
        }
        ig_on_cleanup(ctx, w4_ff_free, rt);
        ig_effect_create(ctx, w4_ff_sync, rt);
        ig_node_on_layout(ctx, slot, w4_ff_on_layout, rt);
    }

    if (push_slot) {
        ig_builder_push(ctx, slot);
    }
    ctx->build_last = slot;
    return slot;
}

ig_node_t ig_build_form_field_begin(ig_ctx_t *ctx, const ig_form_field_t *spec) {
    return w4_form_field_mount(ctx, spec, true);
}

void ig_build_form_field_end(ig_ctx_t *ctx, ig_node_t slot) {
    if (!ctx) return;
    ig_builder_pop(ctx);
    uint32_t sidx = 0u;
    if (ig_node_resolve(ctx, slot, &sidx)) {
        const ig_node_meta_t *m = ig_node_meta_ro(ctx, sidx);
        if (m && m->drag_type == 0x46465254ULL && m->drag_payload) {
            w4_ff_rt_t *rt = (w4_ff_rt_t *)m->drag_payload;
            rt->layout_synced = true;
            w4_ff_sync(ctx, rt);
        }
    }
}

ig_node_t ig_build_form_field(ig_ctx_t *ctx, const ig_form_field_t *spec) {
    return w4_form_field_mount(ctx, spec, false);
}

/* ==================== 2. IG_COMBOBOX ==================== */

typedef struct w4_cb_rt w4_cb_rt_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_cb_rt_t *rt;
    uint32_t    idx;
} w4_cb_item_ud_t;

struct w4_cb_rt {
    ig_alloc_t  alloc;
    ig_ctx_t   *ctx;
    ig_node_t   trigger;
    ig_node_t   chips_row;
    ig_node_t   query_txt;
    ig_node_t   menu;
    ig_node_t   empty_row;
    ig_node_t   win_root;
    ig_sig_t    selected;
    ig_sig_t    version_sig;
    ig_sig_t    open_sig;
    bool        multi;
    uint32_t    count;
    char      **options;
    ig_node_t  *opt_nodes;
    ig_node_t  *opt_lbls;
    ig_node_t  *opt_checks;
    ig_node_t  *chip_nodes;
    bool       *flags;
    bool       *ext_flags;
    bool       *matched;
    int32_t     hi_idx;
    char        query[128];
    size_t      query_len;
    char       *placeholder;
    uint32_t    outside_lid;
    uint32_t    key_cap_lid;
    bool        ovl_counted;
    void      (*on_change)(ig_ctx_t *ctx, int32_t index, void *ud);
    void      (*on_multi_change)(ig_ctx_t *ctx, const bool *flags, uint32_t count, void *ud);
    void       *ud;
};

static void w4_cb_item_free(void *ud) {
    w4_cb_item_ud_t *o = (w4_cb_item_ud_t *)ud;
    if (!o) return;
    ig_alloc_t a = o->alloc;
    ig_mem_free(&a, o);
}

static void w4_cb_cleanup(void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        w4_ovl_set(rt->ctx, IG_OVL_SELECT, &rt->ovl_counted, false);
        if (rt->outside_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->outside_lid);
        }
        if (rt->key_cap_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->key_cap_lid);
        }
        if (ig_node_is_alive(rt->ctx, rt->menu)) {
            ig_node_destroy(rt->ctx, rt->menu);
        }
    }
    ig_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->count; i++) {
        ig_mem_free(&a, rt->options[i]);
    }
    ig_mem_free(&a, rt->options);
    ig_mem_free(&a, rt->opt_nodes);
    ig_mem_free(&a, rt->opt_lbls);
    ig_mem_free(&a, rt->opt_checks);
    ig_mem_free(&a, rt->chip_nodes);
    ig_mem_free(&a, rt->flags);
    ig_mem_free(&a, rt->matched);
    ig_mem_free(&a, rt->placeholder);
    ig_mem_free(&a, rt);
}

static int32_t w4_cb_first_match(const w4_cb_rt_t *rt) {
    for (uint32_t i = 0u; i < rt->count; i++) {
        if (rt->matched[i]) return (int32_t)i;
    }
    return -1;
}

static int32_t w4_cb_step_match(const w4_cb_rt_t *rt, int32_t cur, int32_t dir) {
    if (rt->count == 0u) return -1;
    int32_t n = (int32_t)rt->count;
    int32_t start = (cur >= 0 && cur < n) ? cur : (dir > 0 ? -1 : 0);
    for (int32_t k = 1; k <= n; k++) {
        int32_t cand = (start + dir * k) % n;
        if (cand < 0) cand += n;
        if (rt->matched[cand]) return cand;
    }
    return -1;
}

static void w4_cb_sync(ig_ctx_t *ctx, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->trigger)) return;
    bool open = ig_sig_get_bool(ctx, rt->open_sig);
    int32_t sel = (!rt->multi && !ig_sig_is_null(rt->selected)) ? ig_sig_get_i32(ctx, rt->selected) : -1;
    if (!ig_sig_is_null(rt->version_sig)) (void)ig_sig_get_i32(ctx, rt->version_sig);

    /* Filter matches */
    uint32_t match_cnt = 0u;
    for (uint32_t i = 0u; i < rt->count; i++) {
        bool m = w4_str_contains_ci(rt->options[i], rt->query);
        rt->matched[i] = m;
        if (m) match_cnt++;
        if (ig_node_is_alive(ctx, rt->opt_nodes[i])) {
            ig_node_set_display(ctx, rt->opt_nodes[i], m ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
    }
    if (ig_node_is_alive(ctx, rt->empty_row)) {
        ig_node_set_display(ctx, rt->empty_row, match_cnt == 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }

    if (rt->hi_idx < 0 || (uint32_t)rt->hi_idx >= rt->count || !rt->matched[rt->hi_idx]) {
        rt->hi_idx = w4_cb_first_match(rt);
    }

    /* Update multi chips & display text */
    uint32_t sel_cnt = 0u;
    if (rt->multi) {
        for (uint32_t i = 0u; i < rt->count; i++) {
            if (rt->flags[i]) sel_cnt++;
            if (ig_node_is_alive(ctx, rt->chip_nodes[i])) {
                ig_node_set_display(ctx, rt->chip_nodes[i], rt->flags[i] ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            }
        }
        if (ig_node_is_alive(ctx, rt->chips_row)) {
            ig_node_set_display(ctx, rt->chips_row, sel_cnt > 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
    }

    if (ig_node_is_alive(ctx, rt->query_txt)) {
        if (rt->query_len > 0u) {
            ig_node_set_text_style(ctx, rt->query_txt, IG_TYPE_BODY, IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text(ctx, rt->query_txt, rt->query);
            ig_node_set_text_dyn_flag(ctx, rt->query_txt, IG_TEXT_DYN_PLACEHOLDER, false);
        } else if (!rt->multi && sel >= 0 && (uint32_t)sel < rt->count) {
            ig_node_set_text_style(ctx, rt->query_txt, IG_TYPE_BODY, IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text(ctx, rt->query_txt, rt->options[sel]);
            ig_node_set_text_dyn_flag(ctx, rt->query_txt, IG_TEXT_DYN_PLACEHOLDER, false);
        } else {
            ig_node_set_text_style(ctx, rt->query_txt, IG_TYPE_BODY, IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text(ctx, rt->query_txt, rt->placeholder ? rt->placeholder : "Search...");
            ig_node_set_text_dyn_flag(ctx, rt->query_txt, IG_TEXT_DYN_PLACEHOLDER, true);
        }
    }

    /* Programmatic a11y value string & expanded state */
    if (!rt->multi && sel >= 0 && (uint32_t)sel < rt->count) {
        ig_a11y_set_value_str(ctx, rt->trigger, rt->options[sel]);
    } else if (rt->multi) {
        char vbuf[96];
        snprintf(vbuf, sizeof(vbuf), "%u selected", (unsigned)sel_cnt);
        ig_a11y_set_value_str(ctx, rt->trigger, vbuf);
    } else {
        ig_a11y_set_value_str(ctx, rt->trigger, "");
    }
    ig_a11y_set_states(ctx, rt->trigger, IG_A11Y_STATE_EXPANDED, open);

    uint32_t tidx = 0u;
    if (ig_node_resolve(ctx, rt->trigger, &tidx)) {
        float want_bw   = open ? 1.5f : 1.0f;
        uint8_t want_bt = (uint8_t)(open ? IG_TOK_ACCENT_FG : IG_TOK_BORDER_SUBTLE);
        if (fabsf(ctx->nodes.style_hot[tidx].border_w - want_bw) > 0.01f ||
            ctx->nodes.style_hot[tidx].border_tok != want_bt) {
            ctx->nodes.style_hot[tidx].border_w   = want_bw;
            ctx->nodes.style_hot[tidx].border_tok = want_bt;
            ig_node_mark_dirty(ctx, rt->trigger, IG_DIRTY_PAINT);
        }
    }

    if (open) {
        ig_rect_t tr = ig_node_rect(ctx, rt->trigger);
        uint32_t midx = 0u;
        if (tr.w > 1.0f && ig_node_resolve(ctx, rt->menu, &midx)) {
            const ig_tokens_t *tok = ig_ctx_tokens(ctx);
            float lo_w = ig_rem_px(tok, 11.0f);
            float hi_w = ig_rem_px(tok, 24.0f);
            float target_w = ig_clampf(tr.w, lo_w, hi_w);
            ig_lh_set_w(&ctx->nodes.layout_hot[midx], ig_px(target_w));
            ig_layout_ext_t *mlx = ig_node_layout_ext_ensure(ctx, midx);
            if (mlx) {
                mlx->min_w = ig_px(0.0f);
                mlx->max_w = ig_pct(90.0f);
            }
            ig_node_mark_dirty(ctx, rt->menu, IG_DIRTY_LAYOUT);
        }
    }
    ig_node_set_display(ctx, rt->menu, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    w4_ovl_set(ctx, IG_OVL_SELECT, &rt->ovl_counted, open);

    for (uint32_t i = 0u; i < rt->count; i++) {
        if (!ig_node_is_alive(ctx, rt->opt_nodes[i])) continue;
        bool active = ((int32_t)i == rt->hi_idx);
        bool picked = rt->multi ? rt->flags[i] : ((int32_t)i == sel);
        ig_style_t ost = *ig_node_get_style(ctx, rt->opt_nodes[i]);
        ost.bg_kind    = active ? IG_BG_SOLID : IG_BG_NONE;
        ost.bg_tok     = active ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
        ost.border_w   = active ? 1.0f : 0.0f;
        ost.border_tok = active ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
        ig_node_set_style(ctx, rt->opt_nodes[i], &ost);
        if (ig_node_is_alive(ctx, rt->opt_lbls[i])) {
            ig_node_set_text_style(ctx, rt->opt_lbls[i], IG_TYPE_BODY,
                                   (active || picked) ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY,
                                   ig_rgba(0, 0, 0, 0), false);
        }
        if (ig_node_is_alive(ctx, rt->opt_checks[i])) {
            ig_node_set_display(ctx, rt->opt_checks[i], picked ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ig_a11y_set_states(ctx, rt->opt_nodes[i], IG_A11Y_STATE_SELECTED, picked);
    }
}

static void w4_cb_choose(ig_ctx_t *ctx, w4_cb_rt_t *rt, uint32_t idx) {
    if (!rt || idx >= rt->count) return;
    if (rt->multi) {
        ig_node_t trig = rt->trigger;
        void (*cb)(ig_ctx_t *, const bool *, uint32_t, void *) = rt->on_multi_change;
        void *cud = rt->ud;
        rt->flags[idx] = !rt->flags[idx];
        if (rt->ext_flags) rt->ext_flags[idx] = rt->flags[idx];
        rt->query[0]  = '\0';
        rt->query_len = 0u;
        if (!ig_sig_is_null(rt->version_sig)) {
            ig_sig_set_i32(ctx, rt->version_sig, ig_sig_get_i32(ctx, rt->version_sig) + 1);
        }
        if (!ig_node_is_alive(ctx, trig)) return;
        w4_cb_sync(ctx, rt);
        if (cb && ig_node_is_alive(ctx, trig)) {
            cb(ctx, rt->flags, rt->count, cud);
        }
    } else {
        ig_node_t trig = rt->trigger;
        ig_sig_t osig = rt->open_sig;
        void (*cb)(ig_ctx_t *, int32_t, void *) = rt->on_change;
        void *cud = rt->ud;
        rt->hi_idx    = (int32_t)idx;
        rt->query[0]  = '\0';
        rt->query_len = 0u;
        if (!ig_sig_is_null(rt->selected)) ig_sig_set_i32(ctx, rt->selected, (int32_t)idx);
        if (ig_node_is_alive(ctx, trig)) ig_sig_set_bool(ctx, osig, false);
        if (ig_node_is_alive(ctx, trig)) ig_focus_set(ctx, trig);
        if (cb && ig_node_is_alive(ctx, trig)) cb(ctx, (int32_t)idx, cud);
    }
}

static void w4_cb_chip_remove(ig_ev_t *ev, void *ud) {
    w4_cb_item_ud_t *o = (w4_cb_item_ud_t *)ud;
    if (!o || !o->rt || o->idx >= o->rt->count) return;
    w4_cb_rt_t *rt = o->rt;
    if (rt->flags[o->idx]) {
        ig_node_t trig = rt->trigger;
        void (*cb)(ig_ctx_t *, const bool *, uint32_t, void *) = rt->on_multi_change;
        void *cud = rt->ud;
        rt->flags[o->idx] = false;
        if (rt->ext_flags) rt->ext_flags[o->idx] = false;
        if (!ig_sig_is_null(rt->version_sig)) {
            ig_sig_set_i32(ev->ctx, rt->version_sig, ig_sig_get_i32(ev->ctx, rt->version_sig) + 1);
        }
        if (ig_node_is_alive(ev->ctx, trig)) {
            w4_cb_sync(ev->ctx, rt);
            if (cb && ig_node_is_alive(ev->ctx, trig)) {
                cb(ev->ctx, rt->flags, rt->count, cud);
            }
        }
    }
    ev->stop_propagation = true;
}

static void w4_cb_chip_remove_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_cb_chip_remove(ev, ud);
        ev->prevent_default = true;
    }
}

static void w4_cb_opt_enter(ig_ev_t *ev, void *ud) {
    w4_cb_item_ud_t *o = (w4_cb_item_ud_t *)ud;
    if (!o || !o->rt) return;
    if (o->rt->hi_idx != (int32_t)o->idx) {
        o->rt->hi_idx = (int32_t)o->idx;
        w4_cb_sync(ev->ctx, o->rt);
    }
}

static void w4_cb_opt_click(ig_ev_t *ev, void *ud) {
    w4_cb_item_ud_t *o = (w4_cb_item_ud_t *)ud;
    if (!o || !o->rt) return;
    w4_cb_choose(ev->ctx, o->rt, o->idx);
    ev->stop_propagation = true;
}

static void w4_cb_trig_click(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    bool nxt = !ig_sig_get_bool(ev->ctx, rt->open_sig);
    ig_focus_set(ev->ctx, rt->trigger);
    ig_sig_set_bool(ev->ctx, rt->open_sig, nxt);
    ev->stop_propagation = true;
}

static void w4_cb_text_input(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!rt || !ev->text[0]) return;
    size_t add = strlen(ev->text);
    if (rt->query_len + add < sizeof(rt->query)) {
        memcpy(rt->query + rt->query_len, ev->text, add);
        rt->query_len += add;
        rt->query[rt->query_len] = '\0';
    }
    rt->hi_idx = -1;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, true);
    } else {
        w4_cb_sync(ev->ctx, rt);
    }
    ev->prevent_default = true;
}

static void w4_cb_key(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!rt) return;
    bool open = ig_sig_get_bool(ev->ctx, rt->open_sig);
    if (ev->key == IG_KEY_ESCAPE && open) {
        ig_node_t trig = rt->trigger;
        rt->query[0] = '\0';
        rt->query_len = 0u;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, trig)) ig_focus_set(ev->ctx, trig);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (ev->key == IG_KEY_BACKSPACE) {
        if (rt->query_len > 0u) {
            w4_utf8_pop_last(rt->query, &rt->query_len);
            rt->hi_idx = -1;
            w4_cb_sync(ev->ctx, rt);
            ev->prevent_default = true;
        } else if (rt->multi) {
            for (int32_t i = (int32_t)rt->count - 1; i >= 0; i--) {
                if (rt->flags[i]) {
                    ig_node_t trig = rt->trigger;
                    void (*cb)(ig_ctx_t *, const bool *, uint32_t, void *) = rt->on_multi_change;
                    void *cud = rt->ud;
                    rt->flags[i] = false;
                    if (rt->ext_flags) rt->ext_flags[i] = false;
                    if (!ig_sig_is_null(rt->version_sig)) {
                        ig_sig_set_i32(ev->ctx, rt->version_sig,
                                       ig_sig_get_i32(ev->ctx, rt->version_sig) + 1);
                    }
                    if (ig_node_is_alive(ev->ctx, trig)) {
                        w4_cb_sync(ev->ctx, rt);
                        if (cb && ig_node_is_alive(ev->ctx, trig)) {
                            cb(ev->ctx, rt->flags, rt->count, cud);
                        }
                    }
                    break;
                }
            }
            ev->prevent_default = true;
        }
        return;
    }
    if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_UP) {
        if (!open) {
            ig_sig_set_bool(ev->ctx, rt->open_sig, true);
        } else {
            int32_t d = (ev->key == IG_KEY_DOWN) ? 1 : -1;
            rt->hi_idx = w4_cb_step_match(rt, rt->hi_idx, d);
            w4_cb_sync(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ENTER) {
        if (!open) {
            ig_sig_set_bool(ev->ctx, rt->open_sig, true);
        } else if (rt->hi_idx >= 0 && (uint32_t)rt->hi_idx < rt->count && rt->matched[rt->hi_idx]) {
            w4_cb_choose(ev->ctx, rt, (uint32_t)rt->hi_idx);
        }
        ev->prevent_default = true;
    }
}

static void w4_cb_key_cap(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (w4_ovl_higher_open(ev->ctx, IG_OVL_SELECT)) return;
    if (ev->key == IG_KEY_ESCAPE) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        rt->query[0] = '\0';
        rt->query_len = 0u;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, rt->trigger)) ig_focus_set(ev->ctx, rt->trigger);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    } else if (ev->key == IG_KEY_TAB) {
        ig_node_set_display(ev->ctx, rt->menu, IG_DISPLAY_NONE);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

static void w4_cb_outside_down(ig_ev_t *ev, void *ud) {
    w4_cb_rt_t *rt = (w4_cb_rt_t *)ud;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (!w4_node_is_desc(ev->ctx, ev->target, rt->trigger) &&
        !w4_node_is_desc(ev->ctx, ev->target, rt->menu)) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

ig_node_t ig_build_combobox(ig_ctx_t *ctx, const ig_combobox_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(ig_col_t){
        .gap = ig_rem(0.30f),
        .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(col)) return col;

    const char *albl = (spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label
                     : ((spec->label && spec->label[0]) ? spec->label : "Combobox");

    ig_builder_push(ctx, col);
    if (spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    }

    ig_node_t trig = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_COL, .gap = ig_rem(0.30f),
            .pad = ig_pad_xy_rem(0.65f, 0.35f),
            .w = ig_pct(100.0f), .min_h = ig_rem(2.35f),
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f,
        },
        .role       = IG_A11Y_ROLE_COMBOBOX,
        .a11y_label = albl,
    });
    {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, trig, &tidx)) {
            ctx->nodes.style_hot[tidx].cursor = (uint8_t)IG_CURSOR_TEXT;
        }
    }
    ig_a11y_set_states(ctx, trig, IG_A11Y_STATE_FOCUSABLE, true);

    ig_builder_push(ctx, trig);
    ig_node_t chips_row = IG_NODE_NULL;
    if (spec->multi) {
        chips_row = ig_build_row(ctx, &(ig_row_t){
            .gap = ig_rem(0.25f), .wrap = true, .w = ig_pct(100.0f),
        });
        ig_node_set_display(ctx, chips_row, IG_DISPLAY_NONE);
    }
    ig_node_t input_row = ig_build_row(ctx, &(ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
        .gap = ig_rem(0.40f), .w = ig_pct(100.0f),
    });
    ig_builder_push(ctx, input_row);
    ig_node_t qtxt = ig_build_text(ctx, spec->placeholder ? spec->placeholder : "Search...", &(ig_text_t){
        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_TERTIARY,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });
    {
        uint32_t qidx = 0u;
        if (ig_node_resolve(ctx, qtxt, &qidx)) {
            ctx->nodes.layout_hot[qidx].flex_grow   = 1.0f;
            ctx->nodes.layout_hot[qidx].flex_shrink = 1.0f;
            ig_layout_ext_t *qlx = ig_node_layout_ext_ensure(ctx, qidx);
            if (qlx) qlx->min_w = ig_px(0.0f);
        }
    }
    ig_build_icon(ctx, IG_ICON_CHEVRON_DOWN, &(ig_icon_spec_t){
        .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY,
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_node_t wroot = w4_find_win_root(ctx, trig);
    if (ig_node_is_null(wroot)) wroot = col;
    ig_node_t proot = w4_find_portal_root(ctx, trig);
    if (ig_node_is_null(proot)) proot = wroot;

    w4_cb_rt_t *rt = (w4_cb_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cb_rt_t));
    if (!rt) return trig;
    uint32_t cnt = spec->count;
    uint32_t alloc_n = cnt > 0u ? cnt : 1u;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->trigger         = trig;
    rt->chips_row       = chips_row;
    rt->query_txt       = qtxt;
    rt->win_root        = wroot;
    rt->selected        = spec->selected;
    rt->version_sig     = spec->version_sig;
    rt->open_sig        = ig_sig_bool(ctx, false);
    rt->multi           = spec->multi;
    rt->count           = cnt;
    rt->ext_flags       = spec->selected_flags;
    rt->hi_idx          = -1;
    rt->placeholder     = ig_strdup_alloc(&ctx->alloc, spec->placeholder ? spec->placeholder : "Search...");
    rt->on_change       = spec->on_change;
    rt->on_multi_change = spec->on_multi_change;
    rt->ud              = spec->ud;
    rt->options         = (char **)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(char *));
    rt->opt_nodes       = (ig_node_t *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(ig_node_t));
    rt->opt_lbls        = (ig_node_t *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(ig_node_t));
    rt->opt_checks      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(ig_node_t));
    rt->chip_nodes      = (ig_node_t *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(ig_node_t));
    rt->flags           = (bool *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(bool));
    rt->matched         = (bool *)ig_mem_calloc(&ctx->alloc, alloc_n, sizeof(bool));

    for (uint32_t i = 0u; i < cnt; i++) {
        const char *os = (spec->options && spec->options[i]) ? spec->options[i] : "";
        rt->options[i] = ig_strdup_alloc(&ctx->alloc, os);
        rt->matched[i] = true;
        if (spec->multi) {
            bool init_on = false;
            if (spec->selected_flags) init_on = spec->selected_flags[i];
            else if (i < 64u && ((spec->initial_mask >> i) & 1ULL) != 0ULL) init_on = true;
            rt->flags[i] = init_on;
        }
    }

    /* Pre-mount retained chips inside chips_row (0 node churn on toggle!) */
    if (spec->multi && !ig_node_is_null(chips_row)) {
        ig_builder_push(ctx, chips_row);
        for (uint32_t i = 0u; i < cnt; i++) {
            char rlbl[80];
            snprintf(rlbl, sizeof(rlbl), "Remove %s", rt->options[i]);
            ig_node_t chip = ig_build_box(ctx, &(ig_box_t){
                .layout = {
                    .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.25f),
                    .pad = ig_pad_xy_rem(0.45f, 0.12f), .min_h = ig_rem(1.85f),
                    .max_w = ig_pct(100.0f),
                },
                .style = {
                    .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.35f,
                },
            });
            ig_node_set_display(ctx, chip, IG_DISPLAY_NONE);
            ig_builder_push(ctx, chip);
            ig_node_t clbl = ig_build_text(ctx, rt->options[i], &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
            {
                uint32_t cidx = 0u;
                if (ig_node_resolve(ctx, clbl, &cidx)) {
                    ctx->nodes.layout_hot[cidx].flex_shrink = 1.0f;
                }
            }
            ig_node_t xbtn = ig_build_box(ctx, &(ig_box_t){
                .layout = {
                    .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f), .no_shrink = true,
                },
                .style      = { .radius_rem = 0.25f },
                .role       = IG_A11Y_ROLE_BUTTON,
                .a11y_label = rlbl,
            });
            {
                uint32_t xidx = 0u;
                if (ig_node_resolve(ctx, xbtn, &xidx)) {
                    ctx->nodes.style_hot[xidx].cursor = (uint8_t)IG_CURSOR_POINTER;
                }
            }
            ig_a11y_set_states(ctx, xbtn, IG_A11Y_STATE_FOCUSABLE, true);
            ig_builder_push(ctx, xbtn);
            ig_build_icon(ctx, IG_ICON_CLOSE, &(ig_icon_spec_t){
                .size_rem = 0.72f, .fg_tok = IG_TOK_ACCENT_FG,
            });
            ig_builder_pop(ctx);
            ig_builder_pop(ctx);

            rt->chip_nodes[i] = chip;
            w4_cb_item_ud_t *cu = (w4_cb_item_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cb_item_ud_t));
            if (cu) {
                cu->alloc = ctx->alloc;
                cu->rt    = rt;
                cu->idx   = i;
                ig_on_cleanup(ctx, w4_cb_item_free, cu);
                ig_node_on(ctx, xbtn, IG_EV_CLICK,    false, w4_cb_chip_remove,     cu);
                ig_node_on(ctx, xbtn, IG_EV_KEY_DOWN, false, w4_cb_chip_remove_key, cu);
            }
        }
        ig_builder_pop(ctx);
    }

    /* Portal-root-contained anchored dropdown menu */
    rt->menu = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, rt->menu);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = trig;
        li.anchor_side      = IG_SIDE_BOTTOM;
        li.anchor_offset_px = 4.0f;
        li.flip_clamp       = true;
        li.dir              = IG_DIR_COL;
        li.pad              = ig_pad_rem(0.35f);
        li.gap_y            = ig_rem(0.15f);
        li.width            = ig_rem(16.0f);
        li.min_w            = ig_rem(11.0f);
        li.max_w            = ig_pct(90.0f);
        li.max_h            = ig_rem(14.0f);
        li.scroll_y         = true;
        li.clip_overflow    = true;
        li.auto_gutter      = true;
        ig_node_set_layout(ctx, rt->menu, &li);

        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = 555;
        ig_node_set_style(ctx, rt->menu, &st);
        ig_a11y_set_role(ctx, rt->menu, IG_A11Y_ROLE_MENU);
        ig_a11y_set_label(ctx, rt->menu, albl);
    }

    ig_builder_push(ctx, rt->menu);
    for (uint32_t i = 0u; i < cnt; i++) {
        ig_node_t item = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.65f, 0.35f),
                .w = ig_pct(100.0f), .min_h = ig_rem(2.15f), .no_shrink = true,
            },
            .style      = { .radius_rem = 0.40f },
            .role       = IG_A11Y_ROLE_MENUITEM,
            .a11y_label = rt->options[i],
        });
        {
            uint32_t iidx = 0u;
            if (ig_node_resolve(ctx, item, &iidx)) {
                ctx->nodes.style_hot[iidx].cursor = (uint8_t)IG_CURSOR_POINTER;
            }
        }
        ig_builder_push(ctx, item);
        ig_node_t olbl = ig_build_text(ctx, rt->options[i], &(ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
        });
        if (!ig_node_is_null(olbl)) {
            ig_layout_in_t oli = *ig_node_get_layout(ctx, olbl);
            oli.flex_grow   = 1.0f;
            oli.flex_shrink = 1.0f;
            oli.min_w       = ig_px(0.0f);
            ig_node_set_layout(ctx, olbl, &oli);
        }
        ig_node_t ock = ig_build_icon(ctx, IG_ICON_CHECK, &(ig_icon_spec_t){
            .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
        });
        ig_node_set_display(ctx, ock, IG_DISPLAY_NONE);
        ig_builder_pop(ctx);

        rt->opt_nodes[i]  = item;
        rt->opt_lbls[i]   = olbl;
        rt->opt_checks[i] = ock;

        w4_cb_item_ud_t *ou = (w4_cb_item_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cb_item_ud_t));
        if (ou) {
            ou->alloc = ctx->alloc;
            ou->rt    = rt;
            ou->idx   = i;
            ig_on_cleanup(ctx, w4_cb_item_free, ou);
            ig_node_on(ctx, item, IG_EV_POINTER_ENTER, false, w4_cb_opt_enter, ou);
            ig_node_on(ctx, item, IG_EV_CLICK,         false, w4_cb_opt_click, ou);
        }
    }

    rt->empty_row = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_y = IG_CENTER,
            .pad = ig_pad_xy_rem(0.65f, 0.45f), .w = ig_pct(100.0f),
        },
    });
    ig_node_set_display(ctx, rt->empty_row, IG_DISPLAY_NONE);
    ig_builder_push(ctx, rt->empty_row);
    ig_build_text(ctx, (spec->empty_text && spec->empty_text[0]) ? spec->empty_text : "No matching options",
                  &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    rt->outside_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, w4_cb_outside_down, rt);
    rt->key_cap_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, w4_cb_key_cap,      rt);
    ig_node_on(ctx, trig, IG_EV_CLICK,      false, w4_cb_trig_click, rt);
    ig_node_on(ctx, trig, IG_EV_KEY_DOWN,   false, w4_cb_key,        rt);
    ig_node_on(ctx, trig, IG_EV_TEXT_INPUT, false, w4_cb_text_input, rt);
    ig_on_cleanup(ctx, w4_cb_cleanup, rt);
    ig_effect_create(ctx, w4_cb_sync, rt);

    ctx->build_last = trig;
    return trig;
}

/* ==================== 3. IG_NUMBER_INPUT ==================== */

typedef struct {
    ig_alloc_t alloc;
    ig_node_t  spin;
    ig_node_t  val_txt;
    ig_sig_t   val_f32;
    ig_sig_t   val_i32;
    bool       use_i32;
    bool       has_bounds;
    float      min_v;
    float      max_v;
    float      step;
    int32_t    precision;
    bool       disabled;
    bool       editing;
    char       edit_buf[64];
    size_t     edit_len;
    bool       scrubbing;
    float      scrub_start_x;
    float      scrub_start_v;
    ig_node_t  scrub_node;
    void     (*on_change)(ig_ctx_t *ctx, float value, void *ud);
    void      *ud;
} w4_num_rt_t;

static void w4_num_free(void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static float w4_num_get(ig_ctx_t *ctx, const w4_num_rt_t *rt) {
    if (rt->use_i32) return (float)ig_sig_get_i32(ctx, rt->val_i32);
    if (!ig_sig_is_null(rt->val_f32)) return ig_sig_get_f32(ctx, rt->val_f32);
    return 0.0f;
}

static float w4_num_clamp(const w4_num_rt_t *rt, float v) {
    if (rt->has_bounds) v = ig_clampf(v, rt->min_v, rt->max_v);
    if (rt->use_i32) v = floorf(v + (v >= 0.0f ? 0.5f : -0.5f));
    return v;
}

static void w4_num_set(ig_ctx_t *ctx, w4_num_rt_t *rt, float v) {
    if (rt->disabled || !isfinite(v)) return;
    ig_node_t spin = rt->spin;
    void (*cb)(ig_ctx_t *, float, void *) = rt->on_change;
    void *cud = rt->ud;
    float cl = w4_num_clamp(rt, v);
    bool changed = false;
    if (rt->use_i32) {
        if (cl > 2147483520.0f) cl = 2147483520.0f;
        if (cl < -2147483520.0f) cl = -2147483520.0f;
        int32_t iv = (int32_t)cl;
        changed = ig_sig_set_i32(ctx, rt->val_i32, iv);
    } else if (!ig_sig_is_null(rt->val_f32)) {
        changed = ig_sig_set_f32(ctx, rt->val_f32, cl);
    }
    if (changed && cb && ig_node_is_alive(ctx, spin)) {
        cb(ctx, cl, cud);
    }
}

static void w4_num_format(const w4_num_rt_t *rt, float v, char *out, size_t cap) {
    if (!isfinite(v)) v = 0.0f;
    if (rt->use_i32 || rt->precision <= 0) {
        double dv = floor((double)v + (v >= 0.0f ? 0.5 : -0.5));
        if (dv > 2147483647.0) dv = 2147483647.0;
        if (dv < -2147483648.0) dv = -2147483648.0;
        int32_t iv = (int32_t)dv;
        snprintf(out, cap, "%d", (int)iv);
    } else {
        int p = rt->precision > 6 ? 6 : rt->precision;
        snprintf(out, cap, "%.*f", p, (double)v);
    }
}

static void w4_num_sync(ig_ctx_t *ctx, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->spin)) return;
    float v = w4_num_get(ctx, rt);
    char buf[64];
    if (rt->editing) {
        snprintf(buf, sizeof(buf), "%s", rt->edit_buf);
    } else {
        w4_num_format(rt, v, buf, sizeof(buf));
    }
    if (ig_node_is_alive(ctx, rt->val_txt)) {
        ig_node_set_text(ctx, rt->val_txt, buf);
    }
    ig_a11y_set_value_str(ctx, rt->spin, buf);
    if (rt->has_bounds) {
        ig_a11y_set_value_range(ctx, rt->spin, v, rt->min_v, rt->max_v);
    } else {
        ig_a11y_set_value_range(ctx, rt->spin, v, -1e6f, 1e6f);
    }
}

static void w4_num_commit_edit(ig_ctx_t *ctx, w4_num_rt_t *rt) {
    if (!rt->editing) return;
    ig_node_t spin = rt->spin;
    char tmp[64];
    snprintf(tmp, sizeof(tmp), "%s", rt->edit_buf);
    rt->editing     = false;
    rt->edit_buf[0] = '\0';
    rt->edit_len    = 0u;
    float parsed = 0.0f;
    if (w4_parse_f32(tmp, &parsed)) {
        w4_num_set(ctx, rt, parsed);
    }
    if (ig_node_is_alive(ctx, spin)) {
        w4_num_sync(ctx, rt);
    }
}

static void w4_num_dec_click(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled) return;
    w4_num_commit_edit(ev->ctx, rt);
    float mul = (ev->mods & IG_MOD_SHIFT) ? 10.0f : 1.0f;
    w4_num_set(ev->ctx, rt, w4_num_get(ev->ctx, rt) - rt->step * mul);
    ev->stop_propagation = true;
}

static void w4_num_inc_click(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled) return;
    w4_num_commit_edit(ev->ctx, rt);
    float mul = (ev->mods & IG_MOD_SHIFT) ? 10.0f : 1.0f;
    w4_num_set(ev->ctx, rt, w4_num_get(ev->ctx, rt) + rt->step * mul);
    ev->stop_propagation = true;
}

static void w4_num_dec_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_num_dec_click(ev, ud);
        ev->prevent_default = true;
    }
}

static void w4_num_inc_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_num_inc_click(ev, ud);
        ev->prevent_default = true;
    }
}

static void w4_num_scrub_down(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled || ev->button != IG_MOUSE_LEFT) return;
    w4_num_commit_edit(ev->ctx, rt);
    rt->scrubbing     = true;
    rt->scrub_start_x = ev->x;
    rt->scrub_start_v = w4_num_get(ev->ctx, rt);
    rt->scrub_node    = ev->current_target;
    ig_pointer_capture(ev->ctx, rt->scrub_node);
    ev->stop_propagation = true;
}

static void w4_num_scrub_move(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt->scrubbing) return;
    if (!ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->scrub_node)) return;
    float dx = ev->x - rt->scrub_start_x;
    float mul = (ev->mods & IG_MOD_SHIFT) ? 10.0f : ((ev->mods & IG_MOD_ALT) ? 0.1f : 1.0f);
    float steps = floorf((dx / 6.0f) + (dx >= 0.0f ? 0.5f : -0.5f));
    w4_num_set(ev->ctx, rt, rt->scrub_start_v + steps * rt->step * mul);
}

static void w4_num_scrub_up(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt->scrubbing) return;
    rt->scrubbing = false;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->scrub_node)) {
        ig_pointer_release(ev->ctx);
    }
}

static void w4_num_text_input(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled || !ev->text[0]) return;
    for (const char *p = ev->text; *p; p++) {
        char c = *p;
        bool ok = (c >= '0' && c <= '9') || c == '-' || c == '+' || (!rt->use_i32 && c == '.');
        if (!ok) continue;
        if (!rt->editing) {
            rt->editing = true;
            rt->edit_len = 0u;
            rt->edit_buf[0] = '\0';
        }
        if (rt->edit_len + 1u < sizeof(rt->edit_buf)) {
            rt->edit_buf[rt->edit_len++] = c;
            rt->edit_buf[rt->edit_len] = '\0';
        }
    }
    if (rt->editing) {
        w4_num_sync(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_num_key(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (rt->disabled) return;
    if (ev->key == IG_KEY_UP || ev->key == IG_KEY_DOWN) {
        w4_num_commit_edit(ev->ctx, rt);
        float mul = (ev->mods & IG_MOD_SHIFT) ? 10.0f : 1.0f;
        float d = (ev->key == IG_KEY_UP) ? rt->step * mul : -rt->step * mul;
        w4_num_set(ev->ctx, rt, w4_num_get(ev->ctx, rt) + d);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_HOME && rt->has_bounds) {
        w4_num_commit_edit(ev->ctx, rt);
        w4_num_set(ev->ctx, rt, rt->min_v);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_END && rt->has_bounds) {
        w4_num_commit_edit(ev->ctx, rt);
        w4_num_set(ev->ctx, rt, rt->max_v);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ENTER) {
        w4_num_commit_edit(ev->ctx, rt);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ESCAPE && rt->editing) {
        rt->editing = false;
        rt->edit_buf[0] = '\0';
        rt->edit_len = 0u;
        w4_num_sync(ev->ctx, rt);
        ev->prevent_default = true;
        ev->stop_propagation = true;
    } else if (ev->key == IG_KEY_BACKSPACE) {
        if (!rt->editing) {
            w4_num_format(rt, w4_num_get(ev->ctx, rt), rt->edit_buf, sizeof(rt->edit_buf));
            rt->edit_len = strlen(rt->edit_buf);
            rt->editing = true;
        }
        if (rt->edit_len > 0u) {
            rt->edit_buf[--rt->edit_len] = '\0';
        }
        w4_num_sync(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_num_blur(ig_ev_t *ev, void *ud) {
    w4_num_commit_edit(ev->ctx, (w4_num_rt_t *)ud);
}

static void w4_num_click(ig_ev_t *ev, void *ud) {
    w4_num_rt_t *rt = (w4_num_rt_t *)ud;
    if (!rt->disabled) ig_focus_set(ev->ctx, rt->spin);
}

ig_node_t ig_build_number_input(ig_ctx_t *ctx, const ig_number_input_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(ig_col_t){
        .gap = ig_rem(0.30f),
        .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(col)) return col;

    const char *albl = (spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label
                     : ((spec->label && spec->label[0]) ? spec->label : "Number input");

    ig_builder_push(ctx, col);
    ig_node_t scrub_lbl = IG_NODE_NULL;
    if (spec->label && spec->label[0]) {
        scrub_lbl = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .cursor = IG_CURSOR_EW_RESIZE },
        });
        ig_builder_push(ctx, scrub_lbl);
        ig_build_text(ctx, spec->label, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
        });
        ig_builder_pop(ctx);
    }

    ig_node_t ctrl = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.25f),
            .pad = ig_pad_xy_rem(0.25f, 0.20f),
            .w = ig_pct(100.0f), .min_h = ig_rem(2.35f),
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f,
            .opacity = spec->disabled ? 0.55f : 1.0f,
        },
        .role       = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = albl,
    });
    ig_a11y_set_states(ctx, ctrl, IG_A11Y_STATE_FOCUSABLE, !spec->disabled);
    if (spec->disabled) ig_a11y_set_states(ctx, ctrl, IG_A11Y_STATE_DISABLED, true);

    char dec_lbl[80], inc_lbl[80];
    snprintf(dec_lbl, sizeof(dec_lbl), "Decrease %s", albl);
    snprintf(inc_lbl, sizeof(inc_lbl), "Increase %s", albl);

    ig_builder_push(ctx, ctrl);
    ig_node_t dec_btn = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
            .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f), .no_shrink = true,
            .cursor = spec->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER,
        },
        .style      = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.28f },
        .role       = IG_A11Y_ROLE_BUTTON,
        .a11y_label = dec_lbl,
    });
    ig_a11y_set_states(ctx, dec_btn, IG_A11Y_STATE_FOCUSABLE, !spec->disabled);
    ig_builder_push(ctx, dec_btn);
    ig_build_icon(ctx, IG_ICON_MINUS, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_PRIMARY });
    ig_builder_pop(ctx);

    ig_node_t val_txt = ig_build_text(ctx, "0", &(ig_text_t){
        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
        .align = IG_TEXT_RIGHT, .overflow = IG_TEXT_ELLIPSIS,
        .non_selectable = true, .fixed_box = true,
    });
    ig_node_set_text_dyn_flag(ctx, val_txt, IG_TEXT_DYN_INPUT_FIXED, true);
    {
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, val_txt, &vidx)) {
            ctx->nodes.layout_hot[vidx].flex_grow = 1.0f;
            ig_layout_ext_t *vlx = ig_node_layout_ext_ensure(ctx, vidx);
            if (vlx) vlx->min_w = ig_px(0.0f);
        }
    }

    ig_node_t unit_badge = IG_NODE_NULL;
    if (spec->unit && spec->unit[0]) {
        unit_badge = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                .pad = ig_pad_xy_rem(0.35f, 0.15f), .no_shrink = true,
                .cursor = spec->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_EW_RESIZE,
            },
            .style = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.25f },
        });
        ig_builder_push(ctx, unit_badge);
        ig_build_text(ctx, spec->unit, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
            .non_selectable = true,
        });
        ig_builder_pop(ctx);
    }

    ig_node_t inc_btn = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
            .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f), .no_shrink = true,
            .cursor = spec->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER,
        },
        .style      = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.28f },
        .role       = IG_A11Y_ROLE_BUTTON,
        .a11y_label = inc_lbl,
    });
    ig_a11y_set_states(ctx, inc_btn, IG_A11Y_STATE_FOCUSABLE, !spec->disabled);
    ig_builder_push(ctx, inc_btn);
    ig_build_icon(ctx, IG_ICON_PLUS, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_PRIMARY });
    ig_builder_pop(ctx);

    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    w4_num_rt_t *rt = (w4_num_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_num_rt_t));
    if (rt) {
        rt->alloc      = ctx->alloc;
        rt->spin       = ctrl;
        rt->val_txt    = val_txt;
        rt->val_f32    = spec->value;
        rt->val_i32    = spec->value_i32;
        rt->use_i32    = !ig_sig_is_null(spec->value_i32);
        rt->has_bounds = (spec->max_val > spec->min_val);
        rt->min_v      = spec->min_val;
        rt->max_v      = spec->max_val;
        rt->step       = spec->step > 0.0f ? spec->step : 1.0f;
        rt->disabled   = spec->disabled;
        rt->on_change  = spec->on_change;
        rt->ud         = spec->ud;
        if (rt->use_i32) {
            rt->precision = 0;
        } else if (spec->has_precision || spec->precision > 0) {
            rt->precision = spec->precision < 0 ? 0 : (spec->precision > 6 ? 6 : spec->precision);
        } else {
            float stp = rt->step;
            if (fabsf(stp - floorf(stp + 0.5f)) < 1e-4f) rt->precision = 0;
            else if (stp >= 0.09f) rt->precision = 1;
            else rt->precision = 2;
        }

        ig_on_cleanup(ctx, w4_num_free, rt);
        ig_effect_create(ctx, w4_num_sync, rt);

        ig_node_on(ctx, dec_btn, IG_EV_CLICK,      false, w4_num_dec_click,  rt);
        ig_node_on(ctx, dec_btn, IG_EV_KEY_DOWN,   false, w4_num_dec_key,    rt);
        ig_node_on(ctx, inc_btn, IG_EV_CLICK,      false, w4_num_inc_click,  rt);
        ig_node_on(ctx, inc_btn, IG_EV_KEY_DOWN,   false, w4_num_inc_key,    rt);
        ig_node_on(ctx, ctrl,    IG_EV_CLICK,      false, w4_num_click,      rt);
        ig_node_on(ctx, ctrl,    IG_EV_KEY_DOWN,   false, w4_num_key,        rt);
        ig_node_on(ctx, ctrl,    IG_EV_TEXT_INPUT, false, w4_num_text_input, rt);
        ig_node_on(ctx, ctrl,    IG_EV_BLUR,       false, w4_num_blur,       rt);

        if (!ig_node_is_null(scrub_lbl)) {
            ig_node_on(ctx, scrub_lbl, IG_EV_POINTER_DOWN,   false, w4_num_scrub_down, rt);
            ig_node_on(ctx, scrub_lbl, IG_EV_POINTER_MOVE,   false, w4_num_scrub_move, rt);
            ig_node_on(ctx, scrub_lbl, IG_EV_POINTER_UP,     false, w4_num_scrub_up,   rt);
            ig_node_on(ctx, scrub_lbl, IG_EV_POINTER_CANCEL, false, w4_num_scrub_up,   rt);
        }
        if (!ig_node_is_null(unit_badge)) {
            ig_node_on(ctx, unit_badge, IG_EV_POINTER_DOWN,   false, w4_num_scrub_down, rt);
            ig_node_on(ctx, unit_badge, IG_EV_POINTER_MOVE,   false, w4_num_scrub_move, rt);
            ig_node_on(ctx, unit_badge, IG_EV_POINTER_UP,     false, w4_num_scrub_up,   rt);
            ig_node_on(ctx, unit_badge, IG_EV_POINTER_CANCEL, false, w4_num_scrub_up,   rt);
        }
    }

    ctx->build_last = ctrl;
    return ctrl;
}

/* ==================== 4. IG_DATE_PICKER (Powered by ig_temporal.h) ==================== */

typedef struct w4_dp_rt w4_dp_rt_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_dp_rt_t *rt;
    uint8_t     cell_idx;
} w4_dp_cell_ud_t;

struct w4_dp_rt {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_node_t       trigger;
    ig_node_t       val_txt;
    ig_node_t       pop;
    ig_node_t       month_lbl;
    ig_node_t       nav_btns[4];
    ig_node_t       cells[42];
    ig_node_t       cell_txts[42];
    ig_plain_date_t cell_dates[42];
    bool            cell_valid[42];
    ig_node_t       hour_txt;
    ig_node_t       min_txt;
    ig_node_t       win_root;
    ig_sig_t        date_sig;
    ig_sig_t        end_date_sig;
    ig_sig_t        iso_sig;
    ig_sig_t        open_sig;
    ig_plain_date_t sel_date;
    ig_plain_date_t end_date;
    ig_plain_date_t cursor_date;
    ig_plain_date_t today;
    ig_plain_date_t min_date;
    ig_plain_date_t max_date;
    ig_plain_time_t cur_time;
    int32_t         view_year;
    uint8_t         view_month;
    uint8_t         first_dow;
    bool            has_today_override;
    bool            range_mode;
    bool            picking_end;
    bool            show_time;
    uint32_t        outside_lid;
    uint32_t        key_cap_lid;
    bool            ovl_counted;
    void          (*on_change)(ig_ctx_t *ctx, ig_plain_date_t date, void *ud);
    void          (*on_range_change)(ig_ctx_t *ctx, ig_date_range_t range, void *ud);
    void          (*on_datetime_change)(ig_ctx_t *ctx, ig_plain_datetime_t dt, void *ud);
    void           *ud;
};

static const char *const k_w4_months[12] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

static const char *const k_w4_wdays_sun[7] = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" };
static const char *const k_w4_wdays_mon[7] = { "Mo", "Tu", "We", "Th", "Fr", "Sa", "Su" };

static void w4_dp_cell_free(void *ud) {
    w4_dp_cell_ud_t *c = (w4_dp_cell_ud_t *)ud;
    if (!c) return;
    ig_alloc_t a = c->alloc;
    ig_mem_free(&a, c);
}

static void w4_dp_cleanup(void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        w4_ovl_set(rt->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        if (rt->outside_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->outside_lid);
        }
        if (rt->key_cap_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->key_cap_lid);
        }
        if (ig_node_is_alive(rt->ctx, rt->pop)) {
            ig_node_destroy(rt->ctx, rt->pop);
        }
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static bool w4_dp_date_in_bounds(const w4_dp_rt_t *rt, ig_plain_date_t d) {
    if (!ig_date_is_valid(d)) return false;
    if (ig_date_is_valid(rt->min_date) && ig_date_compare(d, rt->min_date) < 0) return false;
    if (ig_date_is_valid(rt->max_date) && ig_date_compare(d, rt->max_date) > 0) return false;
    return true;
}

static void w4_dp_format_display(const w4_dp_rt_t *rt, char *out, size_t cap) {
    char d1[16];
    if (!ig_date_format_iso(rt->sel_date, d1, sizeof(d1))) {
        snprintf(out, cap, "YYYY-MM-DD");
        return;
    }
    if (rt->range_mode && ig_date_is_valid(rt->end_date)) {
        char d2[16];
        if (ig_date_format_iso(rt->end_date, d2, sizeof(d2))) {
            snprintf(out, cap, "%s .. %s", d1, d2);
            return;
        }
    }
    if (rt->show_time) {
        snprintf(out, cap, "%s %02u:%02u", d1, (unsigned)rt->cur_time.hour, (unsigned)rt->cur_time.minute);
        return;
    }
    snprintf(out, cap, "%s", d1);
}

static void w4_dp_sync(ig_ctx_t *ctx, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->trigger)) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    bool open = ig_sig_get_bool(ctx, rt->open_sig);

    /* Guarantee >= 24x24px WCAG 2.5.8 target size across 12..20px fonts while fitting 310px viewports */
    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float target_rem = fmaxf(1.55f, 24.8f / rem_px);
    for (uint8_t ni = 0u; ni < 4u; ni++) {
        uint32_t nidx = 0u;
        if (ig_node_resolve(ctx, rt->nav_btns[ni], &nidx)) {
            ig_layout_ext_t *nlx = ig_node_layout_ext_ensure(ctx, nidx);
            if (nlx && (ig_len_unit(nlx->min_w) != IG_LEN_REM || fabsf(ig_len_val(nlx->min_w) - target_rem) > 0.01f)) {
                nlx->min_w = ig_rem(target_rem);
                nlx->min_h = ig_rem(target_rem);
                ig_node_mark_dirty(ctx, rt->nav_btns[ni], IG_DIRTY_LAYOUT);
            }
        }
    }
    for (uint8_t ci = 0u; ci < 42u; ci++) {
        uint32_t cidx = 0u;
        if (ig_node_resolve(ctx, rt->cells[ci], &cidx)) {
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cidx);
            if (clx && (ig_len_unit(clx->min_w) != IG_LEN_REM || fabsf(ig_len_val(clx->min_w) - target_rem) > 0.01f)) {
                clx->min_w = ig_rem(target_rem);
                clx->min_h = ig_rem(target_rem);
                ig_node_mark_dirty(ctx, rt->cells[ci], IG_DIRTY_LAYOUT);
            }
        }
    }

    if (!ig_sig_is_null(rt->date_sig)) {
        ig_plain_date_t sd = ig_date_unpack(ig_sig_get_i32(ctx, rt->date_sig));
        if (ig_date_is_valid(sd)) rt->sel_date = sd;
    }
    if (rt->range_mode && !ig_sig_is_null(rt->end_date_sig)) {
        ig_plain_date_t ed = ig_date_unpack(ig_sig_get_i32(ctx, rt->end_date_sig));
        if (ig_date_is_valid(ed)) rt->end_date = ed;
    }
    if (!rt->has_today_override) {
        rt->today = ig_temporal_today(ctx);
    }

    char disp[48];
    w4_dp_format_display(rt, disp, sizeof(disp));
    if (ig_node_is_alive(ctx, rt->val_txt)) {
        ig_node_set_text(ctx, rt->val_txt, disp);
    }
    ig_a11y_set_value_str(ctx, rt->trigger, disp);
    ig_a11y_set_states(ctx, rt->trigger, IG_A11Y_STATE_EXPANDED, open);
    ig_node_set_display(ctx, rt->pop, open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    w4_ovl_set(ctx, IG_OVL_POPOVER, &rt->ovl_counted, open);

    if (ig_node_is_alive(ctx, rt->month_lbl) && rt->view_month >= 1u && rt->view_month <= 12u) {
        char mbuf[32];
        snprintf(mbuf, sizeof(mbuf), "%s %d", k_w4_months[rt->view_month - 1u], (int)rt->view_year);
        ig_node_set_text(ctx, rt->month_lbl, mbuf);
    }

    if (rt->show_time) {
        if (ig_node_is_alive(ctx, rt->hour_txt)) {
            char hb[8];
            snprintf(hb, sizeof(hb), "%02u", (unsigned)rt->cur_time.hour);
            ig_node_set_text(ctx, rt->hour_txt, hb);
        }
        if (ig_node_is_alive(ctx, rt->min_txt)) {
            char mnb[8];
            snprintf(mnb, sizeof(mnb), "%02u", (unsigned)rt->cur_time.minute);
            ig_node_set_text(ctx, rt->min_txt, mnb);
        }
    }

    ig_plain_date_t first = ig_plain_date(rt->view_year, rt->view_month, 1u);
    uint8_t dow = ig_date_day_of_week(first);
    uint8_t lead = (uint8_t)((dow + 7u - (rt->first_dow % 7u)) % 7u);
    uint8_t dim  = ig_date_days_in_month(rt->view_year, rt->view_month);

    for (uint8_t i = 0u; i < 42u; i++) {
        ig_node_t cn = rt->cells[i];
        ig_node_t tn = rt->cell_txts[i];
        if (!ig_node_is_alive(ctx, cn)) continue;
        if (i >= lead && i < (uint8_t)(lead + dim)) {
            uint8_t day = (uint8_t)(i - lead + 1u);
            ig_plain_date_t d = ig_plain_date(rt->view_year, rt->view_month, day);
            bool in_b = w4_dp_date_in_bounds(rt, d);
            rt->cell_dates[i] = d;
            rt->cell_valid[i] = in_b;

            bool is_sel = (ig_date_compare(d, rt->sel_date) == 0) ||
                          (rt->range_mode && ig_date_is_valid(rt->end_date) && ig_date_compare(d, rt->end_date) == 0);
            bool in_rng = rt->range_mode && ig_date_is_valid(rt->end_date) &&
                          ig_date_compare(d, rt->sel_date) > 0 && ig_date_compare(d, rt->end_date) < 0;
            bool is_cur = (ig_date_compare(d, rt->cursor_date) == 0);
            bool is_tod = (ig_date_compare(d, rt->today) == 0);

            ig_style_t st = *ig_node_get_style(ctx, cn);
            ig_rgba_t rng_bg = ig_rgba_a(
                ig_rgba_mix(tok->surface_popover, tok->accent, tok->is_dark ? 0.24f : 0.17f), 1.0f);
            if (is_sel) {
                st.bg_kind    = IG_BG_SOLID;
                st.bg_tok     = IG_TOK_ACCENT;
                st.bg_color   = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
                st.border_w   = 2.0f;
                st.border_tok = IG_TOK_FG_PRIMARY;
                st.elev       = IG_ELEV_1;
            } else if (in_rng || is_cur) {
                st.bg_kind    = IG_BG_SOLID;
                st.bg_tok     = IG_TOK_NONE;
                st.bg_color   = rng_bg;
                st.border_w   = (is_cur || is_tod) ? 2.0f : 1.0f;
                st.border_tok = IG_TOK_ACCENT_FG;
                st.elev       = IG_ELEV_0;
            } else {
                st.bg_kind    = IG_BG_NONE;
                st.bg_tok     = IG_TOK_NONE;
                st.bg_color   = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
                st.border_w   = is_tod ? 2.0f : 0.0f;
                st.border_tok = is_tod ? IG_TOK_ACCENT_FG : IG_TOK_NONE;
                st.elev       = IG_ELEV_0;
            }
            st.opacity = in_b ? 1.0f : 0.40f;
            st.cursor  = in_b ? IG_CURSOR_POINTER : IG_CURSOR_NOT_ALLOWED;
            ig_node_set_style(ctx, cn, &st);

            char db[8], al[24];
            snprintf(db, sizeof(db), "%u", (unsigned)day);
            ig_date_format_iso(d, al, sizeof(al));
            ig_color_tok_t day_fg = IG_TOK_FG_PRIMARY;
            if (is_sel) {
                day_fg = IG_TOK_ACCENT_ON;
            } else if (is_tod) {
                if ((in_rng || is_cur) && ig_wcag_contrast(tok->accent_fg, rng_bg) < 4.6f) {
                    day_fg = IG_TOK_FG_PRIMARY;
                } else {
                    day_fg = IG_TOK_ACCENT_FG;
                }
            }
            ig_node_set_text_style(ctx, tn, IG_TYPE_SMALL, day_fg, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text(ctx, tn, db);
            if (is_sel || is_tod || is_cur) {
                ig_text_span_t sp;
                memset(&sp, 0, sizeof(sp));
                sp.start     = 0u;
                sp.len       = (uint32_t)strlen(db);
                sp.fg_tok    = day_fg;
                sp.bold      = true;
                sp.underline = is_tod;
                ig_node_set_text_spans(ctx, tn, &sp, 1u);
            } else {
                ig_node_set_text_spans(ctx, tn, NULL, 0u);
            }
            ig_a11y_set_role(ctx, cn, IG_A11Y_ROLE_BUTTON);
            ig_a11y_set_label(ctx, cn, al);
            ig_a11y_set_description(ctx, cn, is_tod ? "Today" : NULL);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_DISABLED, !in_b);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_FOCUSABLE, false);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_SELECTED, is_sel);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_HIDDEN, false);
        } else {
            rt->cell_valid[i] = false;
            ig_style_t st = *ig_node_get_style(ctx, cn);
            st.bg_kind  = IG_BG_NONE;
            st.bg_tok   = IG_TOK_NONE;
            st.border_w = 0.0f;
            st.elev     = IG_ELEV_0;
            st.cursor   = IG_CURSOR_DEFAULT;
            st.opacity  = 1.0f;
            ig_node_set_style(ctx, cn, &st);
            ig_node_set_text_spans(ctx, tn, NULL, 0u);
            ig_node_set_text(ctx, tn, "");
            ig_a11y_set_role(ctx, cn, IG_A11Y_ROLE_NONE);
            ig_a11y_set_description(ctx, cn, NULL);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_FOCUSABLE, false);
            ig_a11y_set_states(ctx, cn, IG_A11Y_STATE_HIDDEN, true);
        }
    }
}

static void w4_dp_commit_date(ig_ctx_t *ctx, w4_dp_rt_t *rt, ig_plain_date_t d, bool close_pop) {
    if (!w4_dp_date_in_bounds(rt, d)) return;
    ig_node_t trig = rt->trigger;
    ig_sig_t dsig  = rt->date_sig;
    ig_sig_t edsig = rt->end_date_sig;
    ig_sig_t isig  = rt->iso_sig;
    ig_sig_t osig  = rt->open_sig;
    bool show_t    = rt->show_time;
    ig_plain_time_t cur_t = rt->cur_time;
    void (*on_chg)(ig_ctx_t *, ig_plain_date_t, void *) = rt->on_change;
    void (*on_rng)(ig_ctx_t *, ig_date_range_t, void *) = rt->on_range_change;
    void (*on_dt)(ig_ctx_t *, ig_plain_datetime_t, void *) = rt->on_datetime_change;
    void *cud = rt->ud;

    rt->cursor_date = d;
    rt->view_year   = d.year;
    rt->view_month  = d.month;

    if (rt->range_mode) {
        if (!rt->picking_end) {
            rt->sel_date    = d;
            rt->end_date    = d;
            rt->picking_end = true;
            close_pop       = false;
        } else {
            if (ig_date_compare(d, rt->sel_date) < 0) {
                rt->end_date = rt->sel_date;
                rt->sel_date = d;
            } else {
                rt->end_date = d;
            }
            rt->picking_end = false;
        }
        ig_date_range_t rng = { rt->sel_date, rt->end_date };
        char disp[48];
        w4_dp_format_display(rt, disp, sizeof(disp));
        if (!ig_sig_is_null(dsig)) ig_sig_set_i32(ctx, dsig, ig_date_pack(rng.start));
        if (ig_node_is_alive(ctx, trig) && !ig_sig_is_null(edsig)) ig_sig_set_i32(ctx, edsig, ig_date_pack(rng.end));
        if (ig_node_is_alive(ctx, trig) && !ig_sig_is_null(isig)) ig_sig_set_str(ctx, isig, disp);
        if (!ig_node_is_alive(ctx, trig)) return;
        if (close_pop) {
            ig_sig_set_bool(ctx, osig, false);
            if (ig_node_is_alive(ctx, trig)) ig_focus_set(ctx, trig);
        } else {
            w4_dp_sync(ctx, rt);
        }
        if (on_rng && ig_node_is_alive(ctx, trig)) {
            on_rng(ctx, rng, cud);
        }
        return;
    }

    rt->sel_date = d;
    char iso[32];
    if (show_t) {
        ig_datetime_format_iso(ig_plain_datetime(d, cur_t), false, iso, sizeof(iso));
    } else {
        ig_date_format_iso(d, iso, sizeof(iso));
    }
    if (!ig_sig_is_null(dsig)) ig_sig_set_i32(ctx, dsig, ig_date_pack(d));
    if (ig_node_is_alive(ctx, trig) && !ig_sig_is_null(isig)) ig_sig_set_str(ctx, isig, iso);
    if (!ig_node_is_alive(ctx, trig)) return;
    if (close_pop) {
        ig_sig_set_bool(ctx, osig, false);
        if (ig_node_is_alive(ctx, trig)) ig_focus_set(ctx, trig);
    } else {
        w4_dp_sync(ctx, rt);
    }
    if (on_chg && ig_node_is_alive(ctx, trig)) {
        on_chg(ctx, d, cud);
    }
    if (show_t && on_dt && ig_node_is_alive(ctx, trig)) {
        on_dt(ctx, ig_plain_datetime(d, cur_t), cud);
    }
}

static void w4_dp_shift_month(ig_ctx_t *ctx, w4_dp_rt_t *rt, int32_t dm) {
    ig_plain_date_t base = ig_plain_date(rt->view_year, rt->view_month, 1u);
    ig_plain_date_t nxt  = ig_date_add_months(base, dm);
    rt->view_year  = nxt.year;
    rt->view_month = nxt.month;
    rt->cursor_date = ig_date_add_months(rt->cursor_date, dm);
    rt->cursor_date = ig_date_clamp(rt->cursor_date, rt->min_date, rt->max_date);
    w4_dp_sync(ctx, rt);
}

static void w4_dp_prev_yr(ig_ev_t *ev, void *ud)  { w4_dp_shift_month(ev->ctx, (w4_dp_rt_t *)ud, -12); ev->stop_propagation = true; }
static void w4_dp_prev_mo(ig_ev_t *ev, void *ud)  { w4_dp_shift_month(ev->ctx, (w4_dp_rt_t *)ud, -1);  ev->stop_propagation = true; }
static void w4_dp_next_mo(ig_ev_t *ev, void *ud)  { w4_dp_shift_month(ev->ctx, (w4_dp_rt_t *)ud, +1);  ev->stop_propagation = true; }
static void w4_dp_next_yr(ig_ev_t *ev, void *ud)  { w4_dp_shift_month(ev->ctx, (w4_dp_rt_t *)ud, +12); ev->stop_propagation = true; }
static void w4_dp_prev_yr_key(ig_ev_t *ev, void *ud) { if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) { w4_dp_prev_yr(ev, ud); ev->prevent_default = true; } }
static void w4_dp_prev_mo_key(ig_ev_t *ev, void *ud) { if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) { w4_dp_prev_mo(ev, ud); ev->prevent_default = true; } }
static void w4_dp_next_mo_key(ig_ev_t *ev, void *ud) { if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) { w4_dp_next_mo(ev, ud); ev->prevent_default = true; } }
static void w4_dp_next_yr_key(ig_ev_t *ev, void *ud) { if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) { w4_dp_next_yr(ev, ud); ev->prevent_default = true; } }

static void w4_dp_today_click(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    ig_plain_date_t td = rt->has_today_override ? rt->today : ig_temporal_today(ev->ctx);
    td = ig_date_clamp(td, rt->min_date, rt->max_date);
    rt->picking_end = false;
    w4_dp_commit_date(ev->ctx, rt, td, !rt->range_mode && !rt->show_time);
    ev->stop_propagation = true;
}

static void w4_dp_time_step(ig_ctx_t *ctx, w4_dp_rt_t *rt, int32_t dh, int32_t dm) {
    int32_t h = ((int32_t)rt->cur_time.hour + dh) % 24;
    if (h < 0) h += 24;
    int32_t m = ((int32_t)rt->cur_time.minute + dm) % 60;
    if (m < 0) m += 60;
    rt->cur_time.hour   = (uint8_t)h;
    rt->cur_time.minute = (uint8_t)m;
    w4_dp_commit_date(ctx, rt, rt->sel_date, false);
}

static void w4_dp_hr_dec(ig_ev_t *ev, void *ud)  { w4_dp_time_step(ev->ctx, (w4_dp_rt_t *)ud, -1, 0); ev->stop_propagation = true; }
static void w4_dp_hr_inc(ig_ev_t *ev, void *ud)  { w4_dp_time_step(ev->ctx, (w4_dp_rt_t *)ud, +1, 0); ev->stop_propagation = true; }
static void w4_dp_min_dec(ig_ev_t *ev, void *ud) { w4_dp_time_step(ev->ctx, (w4_dp_rt_t *)ud, 0, -5); ev->stop_propagation = true; }
static void w4_dp_min_inc(ig_ev_t *ev, void *ud) { w4_dp_time_step(ev->ctx, (w4_dp_rt_t *)ud, 0, +5); ev->stop_propagation = true; }

static void w4_dp_cell_click(ig_ev_t *ev, void *ud) {
    w4_dp_cell_ud_t *c = (w4_dp_cell_ud_t *)ud;
    if (!c || !c->rt || !c->rt->cell_valid[c->cell_idx]) return;
    w4_dp_commit_date(ev->ctx, c->rt, c->rt->cell_dates[c->cell_idx], !c->rt->show_time);
    ev->stop_propagation = true;
}

static void w4_dp_trig_click(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    bool nxt = !ig_sig_get_bool(ev->ctx, rt->open_sig);
    if (nxt) {
        rt->cursor_date = rt->sel_date;
        rt->view_year   = rt->sel_date.year;
        rt->view_month  = rt->sel_date.month;
        rt->picking_end = false;
    }
    ig_focus_set(ev->ctx, rt->trigger);
    ig_sig_set_bool(ev->ctx, rt->open_sig, nxt);
    ev->stop_propagation = true;
}

static void w4_dp_key(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    bool open = ig_sig_get_bool(ev->ctx, rt->open_sig);
    if (!open) {
        if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE || ev->key == IG_KEY_DOWN) {
            rt->cursor_date = rt->sel_date;
            rt->view_year   = rt->sel_date.year;
            rt->view_month  = rt->sel_date.month;
            ig_sig_set_bool(ev->ctx, rt->open_sig, true);
            ev->prevent_default = true;
        }
        return;
    }

    ig_plain_date_t nxt = rt->cursor_date;
    bool moved = false;
    if (ev->key == IG_KEY_LEFT)       { nxt = ig_date_add_days(nxt, -1); moved = true; }
    else if (ev->key == IG_KEY_RIGHT) { nxt = ig_date_add_days(nxt, +1); moved = true; }
    else if (ev->key == IG_KEY_UP)    { nxt = ig_date_add_days(nxt, -7); moved = true; }
    else if (ev->key == IG_KEY_DOWN)  { nxt = ig_date_add_days(nxt, +7); moved = true; }
    else if (ev->key == IG_KEY_PAGE_UP) {
        nxt = ig_date_add_months(nxt, (ev->mods & IG_MOD_SHIFT) ? -12 : -1);
        moved = true;
    } else if (ev->key == IG_KEY_PAGE_DOWN) {
        nxt = ig_date_add_months(nxt, (ev->mods & IG_MOD_SHIFT) ? +12 : +1);
        moved = true;
    } else if (ev->key == IG_KEY_HOME) {
        nxt = ig_plain_date(rt->view_year, rt->view_month, 1u);
        moved = true;
    } else if (ev->key == IG_KEY_END) {
        nxt = ig_plain_date(rt->view_year, rt->view_month, ig_date_days_in_month(rt->view_year, rt->view_month));
        moved = true;
    } else if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_dp_commit_date(ev->ctx, rt, rt->cursor_date, !rt->show_time);
        ev->prevent_default = true;
        return;
    } else if (ev->key == IG_KEY_ESCAPE) {
        ig_node_t trig = rt->trigger;
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, trig)) ig_focus_set(ev->ctx, trig);
        ev->prevent_default = true;
        ev->stop_propagation = true;
        return;
    }

    if (moved) {
        nxt = ig_date_clamp(nxt, rt->min_date, rt->max_date);
        rt->cursor_date = nxt;
        rt->view_year   = nxt.year;
        rt->view_month  = nxt.month;
        w4_dp_sync(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_dp_key_cap(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (w4_ovl_higher_open(ev->ctx, IG_OVL_POPOVER)) return;
    if (!ig_node_is_effectively_visible(ev->ctx, rt->pop)) return;
    if (ev->key == IG_KEY_ESCAPE) {
        ig_node_t trig = rt->trigger;
        ig_focus_enter_keyboard_mode(ev->ctx);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (ig_node_is_alive(ev->ctx, trig)) ig_focus_set(ev->ctx, trig);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
    if (ev->key == IG_KEY_TAB) {
        uint32_t pidx = 0u;
        if (!ig_node_resolve(ev->ctx, rt->pop, &pidx)) return;
        ig_node_t *list = NULL;
        uint32_t count = 0u, cap = 0u;
        ig_event_collect_focusables(ev->ctx, pidx, true, &list, &count, &cap);
        int dir = (ev->mods & IG_MOD_SHIFT) ? -1 : +1;
        ig_node_t cur = ig_focus_get(ev->ctx);
        int cur_pos = -1;
        for (uint32_t i = 0u; i < count; i++) {
            if (ig_node_eq(list[i], cur)) { cur_pos = (int)i; break; }
        }
        if (count > 0u && cur_pos >= 0 &&
            ((dir > 0 && cur_pos + 1 < (int)count) || (dir < 0 && cur_pos > 0))) {
            uint32_t nxt = (uint32_t)(cur_pos + dir);
            ig_focus_enter_keyboard_mode(ev->ctx);
            ig_focus_set(ev->ctx, list[nxt]);
            ig_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        if (count > 0u && cur_pos < 0 && dir > 0 && ig_node_eq(cur, rt->trigger)) {
            ig_focus_enter_keyboard_mode(ev->ctx);
            ig_focus_set(ev->ctx, list[0]);
            ig_mem_free(&ev->ctx->alloc, list);
            ev->stop_propagation = true;
            ev->prevent_default  = true;
            return;
        }
        ig_mem_free(&ev->ctx->alloc, list);

        /* Non-modal Tab-out: dismiss DatePicker popover, anchor at trigger, and continue sequential focus! */
        ig_node_t trig = ig_node_is_alive(ev->ctx, rt->trigger) ? rt->trigger : IG_NODE_NULL;
        ig_node_set_display(ev->ctx, rt->pop, IG_DISPLAY_NONE);
        w4_ovl_set(ev->ctx, IG_OVL_POPOVER, &rt->ovl_counted, false);
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
        if (!ig_node_is_null(trig)) ig_focus_set(ev->ctx, trig);
        else                        ig_focus_clear(ev->ctx);
        if (dir >= 0) (void)ig_focus_next(ev->ctx, ev->win);
        else          (void)ig_focus_prev(ev->ctx, ev->win);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void w4_dp_outside_down(ig_ev_t *ev, void *ud) {
    w4_dp_rt_t *rt = (w4_dp_rt_t *)ud;
    if (!ig_sig_get_bool(ev->ctx, rt->open_sig)) return;
    if (!w4_node_is_desc(ev->ctx, ev->target, rt->trigger) &&
        !w4_node_is_desc(ev->ctx, ev->target, rt->pop)) {
        ig_sig_set_bool(ev->ctx, rt->open_sig, false);
    }
}

ig_node_t ig_build_date_picker(ig_ctx_t *ctx, const ig_date_picker_t *spec) {
    ig_node_t col = ig_build_col(ctx, &(ig_col_t){
        .gap = ig_rem(0.30f),
        .w   = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
    });
    if (!spec || ig_node_is_null(col)) return col;

    const char *albl = (spec->a11y_label && spec->a11y_label[0])
                     ? spec->a11y_label
                     : ((spec->label && spec->label[0]) ? spec->label : "Date");

    ig_builder_push(ctx, col);
    if (spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    }

    ig_node_t trig = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.75f, 0.40f),
            .w = ig_pct(100.0f), .min_h = ig_rem(2.35f),
            .cursor = IG_CURSOR_POINTER,
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f,
        },
        .role       = IG_A11Y_ROLE_COMBOBOX,
        .a11y_label = albl,
    });
    ig_a11y_set_states(ctx, trig, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, trig);
    ig_node_t vtxt = ig_build_text(ctx, spec->placeholder ? spec->placeholder : "YYYY-MM-DD", &(ig_text_t){
        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });
    ig_node_set_text_dyn_flag(ctx, vtxt, IG_TEXT_DYN_INPUT_FIXED, true);
    {
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, vtxt, &vidx)) {
            ctx->nodes.layout_hot[vidx].flex_grow   = 1.0f;
            ctx->nodes.layout_hot[vidx].flex_shrink = 1.0f;
            ig_layout_ext_t *vlx = ig_node_layout_ext_ensure(ctx, vidx);
            if (vlx) vlx->min_w = ig_px(0.0f);
        }
    }
    ig_build_icon(ctx, IG_ICON_CHEVRON_DOWN, &(ig_icon_spec_t){
        .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY,
    });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    ig_node_t wroot = w4_find_win_root(ctx, trig);
    if (ig_node_is_null(wroot)) wroot = col;
    ig_node_t proot = w4_find_portal_root(ctx, trig);
    if (ig_node_is_null(proot)) proot = wroot;

    w4_dp_rt_t *rt = (w4_dp_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_dp_rt_t));
    if (!rt) return trig;

    ig_plain_date_t init_d = spec->initial;
    if (!ig_sig_is_null(spec->date_sig)) {
        ig_plain_date_t sd = ig_date_unpack(ig_sig_get_i32(ctx, spec->date_sig));
        if (ig_date_is_valid(sd)) init_d = sd;
    }
    if (!ig_date_is_valid(init_d)) init_d = ig_temporal_today(ctx);
    init_d = ig_date_clamp(init_d, spec->min_date, spec->max_date);

    rt->alloc              = ctx->alloc;
    rt->ctx                = ctx;
    rt->trigger            = trig;
    rt->val_txt            = vtxt;
    rt->win_root           = wroot;
    rt->date_sig           = spec->date_sig;
    rt->end_date_sig       = spec->end_date_sig;
    rt->iso_sig            = spec->iso_sig;
    rt->open_sig           = ig_sig_bool(ctx, false);
    rt->sel_date           = init_d;
    rt->end_date           = ig_date_is_valid(spec->initial_end) ? spec->initial_end : init_d;
    rt->cursor_date        = init_d;
    rt->has_today_override = ig_date_is_valid(spec->today);
    rt->today              = rt->has_today_override ? spec->today : ig_temporal_today(ctx);
    rt->min_date           = spec->min_date;
    rt->max_date           = spec->max_date;
    rt->cur_time           = ig_time_is_valid(spec->initial_time) ? spec->initial_time : ig_plain_time(9u, 0u, 0u, 0u);
    rt->view_year          = init_d.year;
    rt->view_month         = init_d.month;
    rt->first_dow          = spec->first_day_of_week % 7u;
    rt->range_mode         = spec->range_mode;
    rt->show_time          = spec->show_time;
    rt->on_change          = spec->on_change;
    rt->on_range_change    = spec->on_range_change;
    rt->on_datetime_change = spec->on_datetime_change;
    rt->ud                 = spec->ud;

    /* Portal-root-contained calendar popover (fits cleanly inside 310px narrow viewports too!) */
    rt->pop = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, rt->pop);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display          = IG_DISPLAY_NONE;
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = trig;
        li.anchor_side      = IG_SIDE_BOTTOM;
        li.anchor_offset_px = 5.0f;
        li.flip_clamp       = true;
        li.dir              = IG_DIR_COL;
        li.pad              = ig_pad_rem(0.60f);
        li.gap_y            = ig_rem(0.40f);
        li.width            = ig_rem(16.6f);
        li.max_w            = ig_pct(96.0f);
        ig_node_set_layout(ctx, rt->pop, &li);

        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        st.backdrop_blur_px = 18.0f;
        st.z_index          = 565;
        ig_node_set_style(ctx, rt->pop, &st);
        ig_a11y_set_role(ctx, rt->pop, IG_A11Y_ROLE_DIALOG);
        ig_a11y_set_label(ctx, rt->pop, albl);
    }

    ig_builder_push(ctx, rt->pop);

    /* Month / Year navigation header */
    ig_node_t hdr = ig_build_row(ctx, &(ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
        .gap = ig_rem(0.15f), .w = ig_pct(100.0f),
    });
    ig_builder_push(ctx, hdr);
    ig_node_t b_py = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f), .no_shrink = true,
                    .cursor = IG_CURSOR_POINTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_HIGHEST, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.30f },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Previous year",
    });
    ig_builder_push(ctx, b_py);
    ig_build_text(ctx, "<<", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true });
    ig_builder_pop(ctx);

    ig_node_t b_pm = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f), .no_shrink = true,
                    .cursor = IG_CURSOR_POINTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_HIGHEST, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.30f },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Previous month",
    });
    ig_builder_push(ctx, b_pm);
    ig_build_icon(ctx, IG_ICON_CHEVRON_LEFT, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_PRIMARY });
    ig_builder_pop(ctx);

    rt->month_lbl = ig_build_text(ctx, "January 2026", &(ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .align = IG_TEXT_CENTER,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });
    {
        uint32_t midx = 0u;
        if (ig_node_resolve(ctx, rt->month_lbl, &midx)) ctx->nodes.layout_hot[midx].flex_grow = 1.0f;
    }

    ig_node_t b_nm = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f), .no_shrink = true,
                    .cursor = IG_CURSOR_POINTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_HIGHEST, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.30f },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Next month",
    });
    ig_builder_push(ctx, b_nm);
    ig_build_icon(ctx, IG_ICON_CHEVRON_RIGHT, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_PRIMARY });
    ig_builder_pop(ctx);

    ig_node_t b_ny = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f), .no_shrink = true,
                    .cursor = IG_CURSOR_POINTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_HIGHEST, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.30f },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Next year",
    });
    ig_builder_push(ctx, b_ny);
    ig_build_text(ctx, ">>", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true });
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    rt->nav_btns[0] = b_py;
    rt->nav_btns[1] = b_pm;
    rt->nav_btns[2] = b_nm;
    rt->nav_btns[3] = b_ny;
    ig_a11y_set_states(ctx, b_py, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_states(ctx, b_pm, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_states(ctx, b_nm, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_states(ctx, b_ny, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_on(ctx, b_py, IG_EV_CLICK,    false, w4_dp_prev_yr,     rt);
    ig_node_on(ctx, b_py, IG_EV_KEY_DOWN, false, w4_dp_prev_yr_key, rt);
    ig_node_on(ctx, b_pm, IG_EV_CLICK,    false, w4_dp_prev_mo,     rt);
    ig_node_on(ctx, b_pm, IG_EV_KEY_DOWN, false, w4_dp_prev_mo_key, rt);
    ig_node_on(ctx, b_nm, IG_EV_CLICK,    false, w4_dp_next_mo,     rt);
    ig_node_on(ctx, b_nm, IG_EV_KEY_DOWN, false, w4_dp_next_mo_key, rt);
    ig_node_on(ctx, b_ny, IG_EV_CLICK,    false, w4_dp_next_yr,     rt);
    ig_node_on(ctx, b_ny, IG_EV_KEY_DOWN, false, w4_dp_next_yr_key, rt);

    /* 7-column weekday header */
    ig_node_t wgrid = ig_build_grid(ctx, &(ig_grid_t){
        .cols = "1fr 1fr 1fr 1fr 1fr 1fr 1fr", .gap = ig_rem(0.12f),
    });
    {
        uint32_t wgidx = 0u;
        if (ig_node_resolve(ctx, wgrid, &wgidx)) ig_lh_set_w(&ctx->nodes.layout_hot[wgidx], ig_pct(100.0f));
    }
    ig_builder_push(ctx, wgrid);
    const char *const *wdays = (rt->first_dow == 1u) ? k_w4_wdays_mon : k_w4_wdays_sun;
    for (uint8_t wd = 0u; wd < 7u; wd++) {
        ig_build_text(ctx, wdays[wd], &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .align = IG_TEXT_CENTER,
            .non_selectable = true,
        });
    }
    ig_builder_pop(ctx);

    /* 6x7 retained day grid (zero node churn when switching months!) */
    ig_node_t dgrid = ig_build_grid(ctx, &(ig_grid_t){
        .cols = "1fr 1fr 1fr 1fr 1fr 1fr 1fr", .gap = ig_rem(0.12f),
    });
    {
        uint32_t dgidx = 0u;
        if (ig_node_resolve(ctx, dgrid, &dgidx)) ig_lh_set_w(&ctx->nodes.layout_hot[dgidx], ig_pct(100.0f));
    }
    ig_builder_push(ctx, dgrid);
    for (uint8_t ci = 0u; ci < 42u; ci++) {
        ig_node_t cell = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                .min_w = ig_rem(1.9f), .min_h = ig_rem(1.9f),
            },
            .style = { .radius_rem = 0.30f },
        });
        ig_builder_push(ctx, cell);
        ig_node_t ct = ig_build_text(ctx, "", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .align = IG_TEXT_CENTER,
            .non_selectable = true,
        });
        ig_builder_pop(ctx);
        rt->cells[ci]     = cell;
        rt->cell_txts[ci] = ct;

        w4_dp_cell_ud_t *cu = (w4_dp_cell_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_dp_cell_ud_t));
        if (cu) {
            cu->alloc    = ctx->alloc;
            cu->rt       = rt;
            cu->cell_idx = ci;
            ig_on_cleanup(ctx, w4_dp_cell_free, cu);
            ig_node_on(ctx, cell, IG_EV_CLICK, false, w4_dp_cell_click, cu);
        }
    }
    ig_builder_pop(ctx);

    /* Optional time selector row (HH:MM) */
    if (rt->show_time) {
        ig_node_t trow = ig_build_row(ctx, &(ig_row_t){
            .align_x = IG_CENTER, .align_y = IG_CENTER,
            .gap = ig_rem(0.25f), .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, trow);
        ig_node_t bh_d = ig_build_button(ctx, &(ig_btn_t){
            .label = "-", .a11y_label = "Decrease hour", .variant = IG_BTN_SURFACE,
            .on_click = w4_dp_hr_dec, .ud = rt,
        });
        (void)bh_d;
        rt->hour_txt = ig_build_text(ctx, "09", &(ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .non_selectable = true,
        });
        ig_node_t bh_i = ig_build_button(ctx, &(ig_btn_t){
            .label = "+", .a11y_label = "Increase hour", .variant = IG_BTN_SURFACE,
            .on_click = w4_dp_hr_inc, .ud = rt,
        });
        (void)bh_i;
        ig_build_text(ctx, ":", &(ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .non_selectable = true,
        });
        ig_node_t bm_d = ig_build_button(ctx, &(ig_btn_t){
            .label = "-", .a11y_label = "Decrease minute", .variant = IG_BTN_SURFACE,
            .on_click = w4_dp_min_dec, .ud = rt,
        });
        (void)bm_d;
        rt->min_txt = ig_build_text(ctx, "00", &(ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .non_selectable = true,
        });
        ig_node_t bm_i = ig_build_button(ctx, &(ig_btn_t){
            .label = "+", .a11y_label = "Increase minute", .variant = IG_BTN_SURFACE,
            .on_click = w4_dp_min_inc, .ud = rt,
        });
        (void)bm_i;
        ig_builder_pop(ctx);
    }

    /* Footer row with Today shortcut */
    ig_node_t ftr = ig_build_row(ctx, &(ig_row_t){
        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .w = ig_pct(100.0f),
    });
    ig_builder_push(ctx, ftr);
    ig_build_button(ctx, &(ig_btn_t){
        .label = "Today", .a11y_label = "Jump to today", .variant = IG_BTN_TINTED,
        .on_click = w4_dp_today_click, .ud = rt,
    });
    ig_builder_pop(ctx);

    ig_builder_pop(ctx);

    rt->outside_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, w4_dp_outside_down, rt);
    rt->key_cap_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, w4_dp_key_cap,      rt);
    ig_node_on(ctx, trig, IG_EV_CLICK,    false, w4_dp_trig_click, rt);
    ig_node_on(ctx, trig, IG_EV_KEY_DOWN, false, w4_dp_key,        rt);
    ig_on_cleanup(ctx, w4_dp_cleanup, rt);
    ig_effect_create(ctx, w4_dp_sync, rt);

    ctx->build_last = trig;
    return trig;
}

/* ==================== 5. IG_MENU_BAR ==================== */

typedef struct w4_mb_rt w4_mb_rt_t;

typedef struct {
    char       *label;
    char       *shortcut;
    ig_icon_t   icon;
    bool        separator;
    bool        disabled;
    bool        checkable;
    bool        checked;
    ig_sig_t    checked_sig;
    ig_node_t   node;
    ig_node_t   lbl_node;
    ig_node_t   check_node;
    void      (*on_select)(ig_ctx_t *ctx, void *ud);
    void      (*on_toggle)(ig_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} w4_mb_item_t;

typedef struct {
    char         *label;
    ig_node_t     trigger;
    ig_node_t     popup;
    w4_mb_item_t *items;
    uint32_t      item_count;
} w4_mb_menu_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_mb_rt_t *rt;
    uint32_t    menu_idx;
    uint32_t    item_idx;
} w4_mb_ud_t;

struct w4_mb_rt {
    ig_alloc_t    alloc;
    ig_ctx_t     *ctx;
    ig_node_t     bar;
    ig_node_t     win_root;
    w4_mb_menu_t *menus;
    uint32_t      menu_count;
    int32_t       open_menu; /* -1 = none */
    int32_t       hi_item;   /* -1 = none */
    uint32_t      outside_lid;
    uint32_t      key_cap_lid;
    bool          ovl_counted;
};

static void w4_mb_ud_free(void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void w4_mb_cleanup(void *ud) {
    w4_mb_rt_t *rt = (w4_mb_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx) {
        w4_ovl_set(rt->ctx, IG_OVL_MENU, &rt->ovl_counted, false);
        if (rt->outside_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->outside_lid);
        }
        if (rt->key_cap_lid && ig_node_is_alive(rt->ctx, rt->win_root)) {
            ig_node_off(rt->ctx, rt->win_root, rt->key_cap_lid);
        }
    }
    ig_alloc_t a = rt->alloc;
    for (uint32_t m = 0u; m < rt->menu_count; m++) {
        if (rt->ctx && ig_node_is_alive(rt->ctx, rt->menus[m].popup)) {
            ig_node_destroy(rt->ctx, rt->menus[m].popup);
        }
        ig_mem_free(&a, rt->menus[m].label);
        for (uint32_t i = 0u; i < rt->menus[m].item_count; i++) {
            ig_mem_free(&a, rt->menus[m].items[i].label);
            ig_mem_free(&a, rt->menus[m].items[i].shortcut);
        }
        ig_mem_free(&a, rt->menus[m].items);
    }
    ig_mem_free(&a, rt->menus);
    ig_mem_free(&a, rt);
}

static int32_t w4_mb_step_item(const w4_mb_menu_t *mn, int32_t cur, int32_t dir) {
    if (!mn || mn->item_count == 0u) return -1;
    int32_t n = (int32_t)mn->item_count;
    int32_t start = (cur >= 0 && cur < n) ? cur : (dir > 0 ? -1 : 0);
    for (int32_t k = 1; k <= n; k++) {
        int32_t cand = (start + dir * k) % n;
        if (cand < 0) cand += n;
        if (!mn->items[cand].separator && !mn->items[cand].disabled) return cand;
    }
    return -1;
}

static void w4_mb_sync(ig_ctx_t *ctx, w4_mb_rt_t *rt) {
    if (!rt) return;
    bool any_open = (rt->open_menu >= 0 && (uint32_t)rt->open_menu < rt->menu_count);
    w4_ovl_set(ctx, IG_OVL_MENU, &rt->ovl_counted, any_open);

    for (uint32_t m = 0u; m < rt->menu_count; m++) {
        bool active = ((int32_t)m == rt->open_menu);
        w4_mb_menu_t *mn = &rt->menus[m];
        if (ig_node_is_alive(ctx, mn->trigger)) {
            ig_style_t tst = *ig_node_get_style(ctx, mn->trigger);
            tst.bg_kind    = active ? IG_BG_SOLID : IG_BG_NONE;
            tst.bg_tok     = active ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
            tst.border_w   = active ? 1.0f : 0.0f;
            tst.border_tok = active ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
            tst.inner_rim  = active ? 0.14f : 0.0f;
            ig_node_set_style(ctx, mn->trigger, &tst);
            ig_a11y_set_states(ctx, mn->trigger, IG_A11Y_STATE_EXPANDED, active);
        }
        if (ig_node_is_alive(ctx, mn->popup)) {
            ig_node_set_display(ctx, mn->popup, active ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        if (active) {
            for (uint32_t i = 0u; i < mn->item_count; i++) {
                w4_mb_item_t *it = &mn->items[i];
                if (it->separator || !ig_node_is_alive(ctx, it->node)) continue;
                bool hi = ((int32_t)i == rt->hi_item) && !it->disabled;
                ig_style_t ist = *ig_node_get_style(ctx, it->node);
                ist.bg_kind    = hi ? IG_BG_SOLID : IG_BG_NONE;
                ist.bg_tok     = hi ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
                ist.border_w   = hi ? 1.0f : 0.0f;
                ist.border_tok = hi ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
                ist.inner_rim  = hi ? 0.14f : 0.0f;
                ig_node_set_style(ctx, it->node, &ist);
                if (ig_node_is_alive(ctx, it->lbl_node)) {
                    ig_node_set_text_style(ctx, it->lbl_node, IG_TYPE_BODY,
                                           hi ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY,
                                           ig_rgba(0, 0, 0, 0), false);
                }
                if (it->checkable) {
                    bool ck = !ig_sig_is_null(it->checked_sig) ? ig_sig_get_bool(ctx, it->checked_sig) : it->checked;
                    if (ig_node_is_alive(ctx, it->check_node)) {
                        ig_node_set_opacity(ctx, it->check_node, ck ? 1.0f : 0.0f);
                    }
                    ig_a11y_set_states(ctx, it->node, IG_A11Y_STATE_CHECKED, ck);
                }
            }
        }
    }
}

static void w4_mb_activate_item(ig_ctx_t *ctx, w4_mb_rt_t *rt, uint32_t mi, uint32_t ii) {
    if (mi >= rt->menu_count) return;
    w4_mb_menu_t *mn = &rt->menus[mi];
    if (ii >= mn->item_count) return;
    w4_mb_item_t *it = &mn->items[ii];
    if (it->separator || it->disabled) return;

    ig_node_t trig = mn->trigger;
    void (*on_sel)(ig_ctx_t *, void *) = it->on_select;
    void (*on_tog)(ig_ctx_t *, bool, void *) = it->on_toggle;
    void *cud = it->ud;
    bool next_ck = false;
    bool was_checkable = it->checkable;
    ig_sig_t cksig = it->checked_sig;
    if (was_checkable) {
        bool cur_ck = !ig_sig_is_null(cksig) ? ig_sig_get_bool(ctx, cksig) : it->checked;
        next_ck = !cur_ck;
        it->checked = next_ck;
    }
    rt->open_menu = -1;
    rt->hi_item   = -1;
    w4_mb_sync(ctx, rt);
    if (was_checkable && !ig_sig_is_null(cksig)) ig_sig_set_bool(ctx, cksig, next_ck);
    if (ig_node_is_alive(ctx, trig)) ig_focus_set(ctx, trig);
    if (was_checkable && on_tog && ig_node_is_alive(ctx, trig)) on_tog(ctx, next_ck, cud);
    if (on_sel && ig_node_is_alive(ctx, trig)) on_sel(ctx, cud);
}

static void w4_mb_trig_click(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt) return;
    w4_mb_rt_t *rt = u->rt;
    if (rt->open_menu == (int32_t)u->menu_idx) {
        rt->open_menu = -1;
        rt->hi_item   = -1;
    } else {
        rt->open_menu = (int32_t)u->menu_idx;
        rt->hi_item   = w4_mb_step_item(&rt->menus[u->menu_idx], -1, +1);
    }
    ig_focus_set(ev->ctx, rt->menus[u->menu_idx].trigger);
    w4_mb_sync(ev->ctx, rt);
    ev->stop_propagation = true;
}

static void w4_mb_trig_enter(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt) return;
    w4_mb_rt_t *rt = u->rt;
    if (rt->open_menu >= 0 && rt->open_menu != (int32_t)u->menu_idx) {
        rt->open_menu = (int32_t)u->menu_idx;
        rt->hi_item   = w4_mb_step_item(&rt->menus[u->menu_idx], -1, +1);
        ig_focus_set(ev->ctx, rt->menus[u->menu_idx].trigger);
        w4_mb_sync(ev->ctx, rt);
    }
}

static void w4_mb_item_enter(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt) return;
    if (u->rt->open_menu == (int32_t)u->menu_idx && u->rt->hi_item != (int32_t)u->item_idx) {
        u->rt->hi_item = (int32_t)u->item_idx;
        w4_mb_sync(ev->ctx, u->rt);
    }
}

static void w4_mb_item_click(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt) return;
    w4_mb_activate_item(ev->ctx, u->rt, u->menu_idx, u->item_idx);
    ev->stop_propagation = true;
}

static void w4_mb_trig_key(ig_ev_t *ev, void *ud) {
    w4_mb_ud_t *u = (w4_mb_ud_t *)ud;
    if (!u || !u->rt || u->rt->menu_count == 0u) return;
    w4_mb_rt_t *rt = u->rt;
    bool open = (rt->open_menu >= 0);

    if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_RIGHT) {
        int32_t cur = open ? rt->open_menu : (int32_t)u->menu_idx;
        int32_t d   = (ev->key == IG_KEY_RIGHT) ? 1 : -1;
        int32_t nxt = (cur + d + (int32_t)rt->menu_count) % (int32_t)rt->menu_count;
        ig_focus_set(ev->ctx, rt->menus[nxt].trigger);
        if (open) {
            rt->open_menu = nxt;
            rt->hi_item   = w4_mb_step_item(&rt->menus[nxt], -1, +1);
            w4_mb_sync(ev->ctx, rt);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_DOWN || ev->key == IG_KEY_UP) {
        if (!open) {
            rt->open_menu = (int32_t)u->menu_idx;
            rt->hi_item   = w4_mb_step_item(&rt->menus[u->menu_idx], -1, ev->key == IG_KEY_DOWN ? +1 : -1);
        } else {
            rt->hi_item = w4_mb_step_item(&rt->menus[rt->open_menu], rt->hi_item,
                                          ev->key == IG_KEY_DOWN ? +1 : -1);
        }
        w4_mb_sync(ev->ctx, rt);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        if (!open) {
            rt->open_menu = (int32_t)u->menu_idx;
            rt->hi_item   = w4_mb_step_item(&rt->menus[u->menu_idx], -1, +1);
            w4_mb_sync(ev->ctx, rt);
        } else if (rt->hi_item >= 0) {
            w4_mb_activate_item(ev->ctx, rt, (uint32_t)rt->open_menu, (uint32_t)rt->hi_item);
        }
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ESCAPE && open) {
        int32_t prev = rt->open_menu;
        rt->open_menu = -1;
        rt->hi_item   = -1;
        w4_mb_sync(ev->ctx, rt);
        if (prev >= 0 && (uint32_t)prev < rt->menu_count) {
            ig_focus_set(ev->ctx, rt->menus[prev].trigger);
        }
        ev->prevent_default = true;
        ev->stop_propagation = true;
    }
}

static void w4_mb_key_cap(ig_ev_t *ev, void *ud) {
    w4_mb_rt_t *rt = (w4_mb_rt_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    if (rt->open_menu < 0) return;
    if (w4_ovl_higher_open(ev->ctx, IG_OVL_MENU)) return;
    if (ev->key == IG_KEY_ESCAPE) {
        int32_t prev = rt->open_menu;
        rt->open_menu = -1;
        rt->hi_item   = -1;
        w4_mb_sync(ev->ctx, rt);
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (prev >= 0 && (uint32_t)prev < rt->menu_count &&
            ig_node_is_alive(ev->ctx, rt->menus[prev].trigger)) {
            ig_focus_set(ev->ctx, rt->menus[prev].trigger);
        }
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    } else if (ev->key == IG_KEY_TAB) {
        rt->open_menu = -1;
        rt->hi_item   = -1;
        w4_mb_sync(ev->ctx, rt);
    }
}

static void w4_mb_outside_down(ig_ev_t *ev, void *ud) {
    w4_mb_rt_t *rt = (w4_mb_rt_t *)ud;
    if (rt->open_menu < 0) return;
    if (w4_node_is_desc(ev->ctx, ev->target, rt->bar)) return;
    if ((uint32_t)rt->open_menu < rt->menu_count &&
        w4_node_is_desc(ev->ctx, ev->target, rt->menus[rt->open_menu].popup)) {
        return;
    }
    rt->open_menu = -1;
    rt->hi_item   = -1;
    w4_mb_sync(ev->ctx, rt);
}

ig_node_t ig_build_menu_bar(ig_ctx_t *ctx, const ig_menubar_t *spec) {
    ig_node_t bar = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_y = IG_CENTER, .wrap = true,
            .gap = ig_rem(0.15f), .pad = ig_pad_xy_rem(0.35f, 0.20f),
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.40f,
            .elev = IG_ELEV_1, .inner_rim = 0.12f,
        },
        .role       = IG_A11Y_ROLE_TOOLBAR,
        .a11y_label = (spec && spec->a11y_label && spec->a11y_label[0])
                    ? spec->a11y_label : "Application menu bar",
    });
    if (!spec || !spec->menus || spec->menu_count == 0u || ig_node_is_null(bar)) return bar;

    ig_node_t wroot = w4_find_win_root(ctx, bar);
    if (ig_node_is_null(wroot)) wroot = bar;
    ig_node_t proot = w4_find_portal_root(ctx, bar);
    if (ig_node_is_null(proot)) proot = wroot;

    w4_mb_rt_t *rt = (w4_mb_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_mb_rt_t));
    if (!rt) return bar;
    rt->alloc      = ctx->alloc;
    rt->ctx        = ctx;
    rt->bar        = bar;
    rt->win_root   = wroot;
    rt->menu_count = spec->menu_count;
    rt->open_menu  = -1;
    rt->hi_item    = -1;
    rt->menus      = (w4_mb_menu_t *)ig_mem_calloc(&ctx->alloc, spec->menu_count, sizeof(w4_mb_menu_t));

    ig_builder_push(ctx, bar);
    for (uint32_t m = 0u; m < spec->menu_count; m++) {
        const ig_menubar_menu_t *ms = &spec->menus[m];
        w4_mb_menu_t *mn = &rt->menus[m];
        const char *mlbl = (ms->label && ms->label[0]) ? ms->label : "Menu";
        mn->label = ig_strdup_alloc(&ctx->alloc, mlbl);

        mn->trigger = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                .pad = ig_pad_xy_rem(0.60f, 0.30f),
                .min_w = ig_rem(2.15f), .min_h = ig_rem(2.15f), .no_shrink = true,
                .cursor = IG_CURSOR_POINTER,
            },
            .style      = { .radius_rem = 0.32f },
            .role       = IG_A11Y_ROLE_MENUITEM,
            .a11y_label = mlbl,
        });
        ig_a11y_set_states(ctx, mn->trigger, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, mn->trigger);
        ig_build_text(ctx, mlbl, &(ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
        });
        ig_builder_pop(ctx);

        w4_mb_ud_t *tu = (w4_mb_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_mb_ud_t));
        if (tu) {
            tu->alloc    = ctx->alloc;
            tu->rt       = rt;
            tu->menu_idx = m;
            ig_on_cleanup(ctx, w4_mb_ud_free, tu);
            ig_node_on(ctx, mn->trigger, IG_EV_CLICK,         false, w4_mb_trig_click, tu);
            ig_node_on(ctx, mn->trigger, IG_EV_POINTER_ENTER, false, w4_mb_trig_enter, tu);
            ig_node_on(ctx, mn->trigger, IG_EV_KEY_DOWN,      false, w4_mb_trig_key,   tu);
        }

        /* Portal-root-contained anchored dropdown for this top-level menu */
        mn->popup = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, proot, mn->popup);
        {
            size_t max_chars = 10u;
            for (uint32_t i = 0u; i < ms->item_count && ms->items; i++) {
                if (ms->items[i].separator) continue;
                size_t ll = ms->items[i].label ? strlen(ms->items[i].label) : 6u;
                size_t sl = ms->items[i].shortcut ? strlen(ms->items[i].shortcut) + 2u : 0u;
                if (ll + sl > max_chars) max_chars = ll + sl;
            }
            float pop_w_rem = ig_clampf(5.5f + (float)max_chars * 0.52f, 13.5f, 18.5f);

            ig_layout_in_t li = ig_layout_in_default();
            li.display          = IG_DISPLAY_NONE;
            li.pos              = IG_POS_ANCHORED;
            li.anchor           = mn->trigger;
            li.anchor_side      = IG_SIDE_BOTTOM;
            li.anchor_offset_px = 4.0f;
            li.flip_clamp       = true;
            li.dir              = IG_DIR_COL;
            li.pad              = ig_pad_rem(0.35f);
            li.gap_y            = ig_rem(0.12f);
            li.width            = ig_rem(pop_w_rem);
            li.min_w            = ig_rem(12.0f);
            li.max_w            = ig_pct(90.0f);
            ig_node_set_layout(ctx, mn->popup, &li);

            ig_style_t st = ig_style_default();
            st.bg_kind          = IG_BG_SOLID;
            st.bg_tok           = IG_TOK_SURFACE_POPOVER;
            st.border_w         = 1.0f;
            st.border_tok       = IG_TOK_BORDER_SUBTLE;
            st.radius           = ig_radii_all(ctx->tokens.rad_md);
            st.elev             = IG_ELEV_3;
            st.inner_rim        = 0.15f;
            st.backdrop_blur_px = 18.0f;
            st.z_index          = 570;
            ig_node_set_style(ctx, mn->popup, &st);
            ig_a11y_set_role(ctx, mn->popup, IG_A11Y_ROLE_MENU);
            ig_a11y_set_label(ctx, mn->popup, mlbl);
        }

        mn->item_count = ms->item_count;
        if (ms->item_count > 0u && ms->items) {
            mn->items = (w4_mb_item_t *)ig_mem_calloc(&ctx->alloc, ms->item_count, sizeof(w4_mb_item_t));
            ig_builder_push(ctx, mn->popup);
            for (uint32_t i = 0u; i < ms->item_count; i++) {
                const ig_menubar_item_t *is = &ms->items[i];
                w4_mb_item_t *it = &mn->items[i];
                it->separator   = is->separator;
                it->disabled    = is->disabled;
                it->checkable   = is->checkable;
                it->checked     = is->checked;
                it->checked_sig = is->checked_sig;
                it->icon        = is->icon;
                it->on_select   = is->on_select;
                it->on_toggle   = is->on_toggle;
                it->ud          = is->ud;

                if (is->separator) {
                    it->node = ig_build_box(ctx, &(ig_box_t){
                        .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f),
                                    .margin = ig_pad_xy_rem(0.0f, 0.20f) },
                        .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                        .role   = IG_A11Y_ROLE_SEPARATOR,
                    });
                    continue;
                }

                const char *ilbl = (is->label && is->label[0]) ? is->label : "Action";
                it->label    = ig_strdup_alloc(&ctx->alloc, ilbl);
                it->shortcut = is->shortcut ? ig_strdup_alloc(&ctx->alloc, is->shortcut) : NULL;

                it->node = ig_build_box(ctx, &(ig_box_t){
                    .layout = {
                        .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.55f, 0.30f),
                        .w = ig_pct(100.0f), .min_h = ig_rem(2.15f), .no_shrink = true,
                        .cursor = is->disabled ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_POINTER,
                    },
                    .style = {
                        .radius_rem = 0.35f,
                        .opacity    = is->disabled ? 0.45f : 1.0f,
                    },
                    .role       = IG_A11Y_ROLE_MENUITEM,
                    .a11y_label = ilbl,
                });
                if (is->disabled) ig_a11y_set_states(ctx, it->node, IG_A11Y_STATE_DISABLED, true);

                ig_builder_push(ctx, it->node);
                ig_node_t left = ig_build_row(ctx, &(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER });
                ig_builder_push(ctx, left);
                if (is->checkable) {
                    bool ck = !ig_sig_is_null(is->checked_sig) ? ig_sig_get_bool(ctx, is->checked_sig) : is->checked;
                    it->check_node = ig_build_icon(ctx, IG_ICON_CHECK, &(ig_icon_spec_t){
                        .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
                    });
                    ig_node_set_opacity(ctx, it->check_node, ck ? 1.0f : 0.0f);
                } else if (is->icon != IG_ICON_NONE) {
                    ig_build_icon(ctx, is->icon, &(ig_icon_spec_t){
                        .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY,
                    });
                }
                it->lbl_node = ig_build_text(ctx, ilbl, &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                });
                ig_builder_pop(ctx);
                if (it->shortcut && it->shortcut[0]) {
                    ig_build_text(ctx, it->shortcut, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        .monospace = true, .non_selectable = true,
                    });
                }
                ig_builder_pop(ctx);

                w4_mb_ud_t *iu = (w4_mb_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_mb_ud_t));
                if (iu) {
                    iu->alloc    = ctx->alloc;
                    iu->rt       = rt;
                    iu->menu_idx = m;
                    iu->item_idx = i;
                    ig_on_cleanup(ctx, w4_mb_ud_free, iu);
                    ig_node_on(ctx, it->node, IG_EV_POINTER_ENTER, false, w4_mb_item_enter, iu);
                    ig_node_on(ctx, it->node, IG_EV_CLICK,         false, w4_mb_item_click, iu);
                }
            }
            ig_builder_pop(ctx);
        }
    }
    ig_builder_pop(ctx);

    rt->outside_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN, true, w4_mb_outside_down, rt);
    rt->key_cap_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,     true, w4_mb_key_cap,      rt);
    ig_on_cleanup(ctx, w4_mb_cleanup, rt);

    ctx->build_last = bar;
    return bar;
}

/* ==================== 6. IG_COLOR_PICKER ==================== */

void ig_color_rgb_to_hsv(ig_rgba_t rgb, float *out_h, float *out_s, float *out_v) {
    float r = ig_clampf(rgb.r, 0.0f, 1.0f);
    float g = ig_clampf(rgb.g, 0.0f, 1.0f);
    float b = ig_clampf(rgb.b, 0.0f, 1.0f);
    float mx = fmaxf(r, fmaxf(g, b));
    float mn = fminf(r, fminf(g, b));
    float d  = mx - mn;
    float h  = 0.0f;
    if (d > 1e-5f) {
        if (mx == r)      h = 60.0f * fmodf(((g - b) / d) + 6.0f, 6.0f);
        else if (mx == g) h = 60.0f * (((b - r) / d) + 2.0f);
        else              h = 60.0f * (((r - g) / d) + 4.0f);
    }
    float s = mx > 1e-5f ? (d / mx) : 0.0f;
    if (out_h) *out_h = h;
    if (out_s) *out_s = s;
    if (out_v) *out_v = mx;
}

ig_rgba_t ig_color_hsv_to_rgb(float h, float s, float v, float a) {
    h = fmodf(h, 360.0f);
    if (h < 0.0f) h += 360.0f;
    s = ig_clampf(s, 0.0f, 1.0f);
    v = ig_clampf(v, 0.0f, 1.0f);
    float c = v * s;
    float hp = h / 60.0f;
    float x = c * (1.0f - fabsf(fmodf(hp, 2.0f) - 1.0f));
    float r = 0.0f, g = 0.0f, b = 0.0f;
    if (hp < 1.0f)      { r = c; g = x; }
    else if (hp < 2.0f) { r = x; g = c; }
    else if (hp < 3.0f) { g = c; b = x; }
    else if (hp < 4.0f) { g = x; b = c; }
    else if (hp < 5.0f) { r = x; b = c; }
    else                { r = c; b = x; }
    float m = v - c;
    return ig_rgba(r + m, g + m, b + m, ig_clampf(a, 0.0f, 1.0f));
}

void ig_color_format_hex(ig_rgba_t c, bool include_alpha, char *out, size_t cap) {
    if (!out || cap < 8u) return;
    unsigned r = (unsigned)(ig_clampf(c.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    unsigned g = (unsigned)(ig_clampf(c.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    unsigned b = (unsigned)(ig_clampf(c.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    if (include_alpha && cap >= 10u) {
        unsigned a = (unsigned)(ig_clampf(c.a, 0.0f, 1.0f) * 255.0f + 0.5f);
        snprintf(out, cap, "#%02X%02X%02X%02X", r, g, b, a);
    } else {
        snprintf(out, cap, "#%02X%02X%02X", r, g, b);
    }
}

static int w4_hex_nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool ig_color_parse_hex(const char *hex, ig_rgba_t *out) {
    if (!hex || !out) return false;
    while (*hex == ' ' || *hex == '\t') hex++;
    if (*hex == '#') hex++;
    size_t n = 0u;
    while (w4_hex_nib(hex[n]) >= 0) n++;
    if (n != 6u && n != 8u) return false;
    int r = (w4_hex_nib(hex[0]) << 4) | w4_hex_nib(hex[1]);
    int g = (w4_hex_nib(hex[2]) << 4) | w4_hex_nib(hex[3]);
    int b = (w4_hex_nib(hex[4]) << 4) | w4_hex_nib(hex[5]);
    int a = (n == 8u) ? ((w4_hex_nib(hex[6]) << 4) | w4_hex_nib(hex[7])) : 255;
    *out = ig_rgba((float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f, (float)a / 255.0f);
    return true;
}

typedef struct w4_cp_rt w4_cp_rt_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_cp_rt_t *rt;
    ig_rgba_t   col;
} w4_cp_sw_ud_t;

struct w4_cp_rt {
    ig_alloc_t alloc;
    ig_node_t  root;
    ig_node_t  sv_box;
    ig_node_t  sv_thumb;
    ig_node_t  sv_thumb_inner;
    ig_node_t  hue_bar;
    ig_node_t  hue_thumb;
    ig_node_t  hue_thumb_inner;
    ig_node_t  alpha_bar;
    ig_node_t  alpha_grad;
    ig_node_t  alpha_thumb;
    ig_node_t  alpha_thumb_inner;
    ig_node_t  preview;
    ig_node_t  hex_box;
    ig_node_t  hex_txt;
    ig_sig_t   color_sig;
    float      hue;
    float      sat;
    float      val;
    float      alpha;
    bool       show_alpha;
    bool       editing_hex;
    char       hex_buf[16];
    size_t     hex_len;
    bool       in_write;
    void     (*on_change)(ig_ctx_t *ctx, ig_rgba_t color, void *ud);
    void      *ud;
};

static void w4_cp_sw_free(void *ud) {
    w4_cp_sw_ud_t *u = (w4_cp_sw_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void w4_cp_free(void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void w4_cp_sync_visuals(ig_ctx_t *ctx, w4_cp_rt_t *rt) {
    ig_rgba_t c = ig_color_hsv_to_rgb(rt->hue, rt->sat, rt->val, rt->show_alpha ? rt->alpha : 1.0f);
    ig_rgba_t pure_hue = ig_color_hsv_to_rgb(rt->hue, 1.0f, 1.0f, 1.0f);

    if (ig_node_is_alive(ctx, rt->sv_box)) {
        ig_node_set_bg_color(ctx, rt->sv_box, pure_hue);
    }
    ig_rgba_t ring_dark  = ig_color_hsv_to_rgb(0.0f, 0.0f, 0.06f, 1.0f);
    ig_rgba_t ring_light = ig_color_hsv_to_rgb(0.0f, 0.0f, 0.98f, 1.0f);
    if (ig_node_is_alive(ctx, rt->sv_thumb)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->sv_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = rt->sat;
        st.paint_slide_y   = rt->val;
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_NONE;
        st.bg_color        = ring_light;
        st.border_w        = 2.0f;
        st.border_tok      = IG_TOK_NONE;
        st.border_color    = ring_dark;
        ig_node_set_style(ctx, rt->sv_thumb, &st);
    }
    if (ig_node_is_alive(ctx, rt->sv_thumb_inner)) {
        ig_style_t ist = *ig_node_get_style(ctx, rt->sv_thumb_inner);
        ist.bg_kind      = IG_BG_SOLID;
        ist.bg_tok       = IG_TOK_NONE;
        ist.bg_color     = ig_rgba_a(c, 1.0f);
        ist.border_w     = 2.0f;
        ist.border_tok   = IG_TOK_NONE;
        ist.border_color = ring_light;
        ig_node_set_style(ctx, rt->sv_thumb_inner, &ist);
    }
    if (ig_node_is_alive(ctx, rt->hue_thumb)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->hue_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = ig_clampf(rt->hue / 360.0f, 0.0f, 1.0f);
        st.paint_slide_y   = 0.0f;
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_NONE;
        st.bg_color        = ring_light;
        st.border_w        = 2.0f;
        st.border_tok      = IG_TOK_NONE;
        st.border_color    = ring_dark;
        ig_node_set_style(ctx, rt->hue_thumb, &st);
    }
    if (ig_node_is_alive(ctx, rt->hue_thumb_inner)) {
        ig_style_t ist = *ig_node_get_style(ctx, rt->hue_thumb_inner);
        ist.bg_kind      = IG_BG_SOLID;
        ist.bg_tok       = IG_TOK_NONE;
        ist.bg_color     = pure_hue;
        ist.border_w     = 2.0f;
        ist.border_tok   = IG_TOK_NONE;
        ist.border_color = ring_light;
        ig_node_set_style(ctx, rt->hue_thumb_inner, &ist);
    }
    if (rt->show_alpha && ig_node_is_alive(ctx, rt->alpha_grad)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->alpha_grad);
        st.bg_kind            = IG_BG_LINEAR_GRAD;
        st.bg_tok             = IG_TOK_NONE;
        st.grad_angle_deg     = 0.0f;
        st.grad_stop_count    = 2u;
        st.grad_stops[0].pos   = 0.0f;
        st.grad_stops[0].color = ig_rgba_a(c, 0.0f);
        st.grad_stops[1].pos   = 1.0f;
        st.grad_stops[1].color = ig_rgba_a(c, 1.0f);
        ig_node_set_style(ctx, rt->alpha_grad, &st);
    }
    if (rt->show_alpha && ig_node_is_alive(ctx, rt->alpha_thumb)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->alpha_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = rt->alpha;
        st.paint_slide_y   = 0.0f;
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_NONE;
        st.bg_color        = ring_light;
        st.border_w        = 2.0f;
        st.border_tok      = IG_TOK_NONE;
        st.border_color    = ring_dark;
        ig_node_set_style(ctx, rt->alpha_thumb, &st);
    }
    if (rt->show_alpha && ig_node_is_alive(ctx, rt->alpha_thumb_inner)) {
        ig_style_t ist = *ig_node_get_style(ctx, rt->alpha_thumb_inner);
        ist.bg_kind      = IG_BG_SOLID;
        ist.bg_tok       = IG_TOK_NONE;
        ist.bg_color     = ig_rgba_a(c, 1.0f);
        ist.border_w     = 2.0f;
        ist.border_tok   = IG_TOK_NONE;
        ist.border_color = ring_light;
        ig_node_set_style(ctx, rt->alpha_thumb_inner, &ist);
    }
    if (ig_node_is_alive(ctx, rt->preview)) {
        ig_node_set_bg_color(ctx, rt->preview, c);
    }
    char hbuf[16];
    if (rt->editing_hex) {
        snprintf(hbuf, sizeof(hbuf), "%s", rt->hex_buf);
    } else {
        ig_color_format_hex(c, rt->show_alpha, hbuf, sizeof(hbuf));
    }
    if (ig_node_is_alive(ctx, rt->hex_txt)) {
        ig_node_set_text_paint_only(ctx, rt->hex_txt, hbuf);
    }
    if (ig_node_is_alive(ctx, rt->hex_box)) {
        ig_a11y_set_value_str(ctx, rt->hex_box, hbuf);
    }
}

static void w4_cp_emit(ig_ctx_t *ctx, w4_cp_rt_t *rt) {
    ig_node_t root = rt->root;
    void (*cb)(ig_ctx_t *, ig_rgba_t, void *) = rt->on_change;
    void *cud = rt->ud;
    ig_rgba_t c = ig_color_hsv_to_rgb(rt->hue, rt->sat, rt->val, rt->show_alpha ? rt->alpha : 1.0f);
    rt->in_write = true;
    if (!ig_sig_is_null(rt->color_sig)) ig_sig_set_rgba(ctx, rt->color_sig, c);
    if (!ig_node_is_alive(ctx, root)) return;
    rt->in_write = false;
    w4_cp_sync_visuals(ctx, rt);
    if (cb && ig_node_is_alive(ctx, root)) {
        cb(ctx, c, cud);
    }
}

static void w4_cp_sync_effect(ig_ctx_t *ctx, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (!rt || ig_sig_is_null(rt->color_sig)) return;
    ig_rgba_t c = ig_sig_get_rgba(ctx, rt->color_sig);
    if (!rt->in_write) {
        float h = 0.0f, s = 0.0f, v = 0.0f;
        ig_color_rgb_to_hsv(c, &h, &s, &v);
        if (s > 1e-3f && v > 1e-3f) rt->hue = h;
        rt->sat   = s;
        rt->val   = v;
        rt->alpha = c.a;
    }
    w4_cp_sync_visuals(ctx, rt);
}

static void w4_cp_sv_apply(ig_ev_t *ev, w4_cp_rt_t *rt) {
    ig_rect_t r = ig_node_rect(ev->ctx, rt->sv_box);
    if (r.w <= 1.0f || r.h <= 1.0f) return;
    rt->sat = ig_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f);
    rt->val = ig_clampf(1.0f - (ev->y - r.y) / r.h, 0.0f, 1.0f);
    rt->editing_hex = false;
    w4_cp_emit(ev->ctx, rt);
}

static void w4_cp_sv_down(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    ig_pointer_capture(ev->ctx, rt->sv_box);
    ig_focus_set(ev->ctx, rt->sv_box);
    w4_cp_sv_apply(ev, rt);
}
static void w4_cp_sv_move(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->sv_box)) w4_cp_sv_apply(ev, rt);
}
static void w4_cp_sv_up(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->sv_box)) ig_pointer_release(ev->ctx);
}
static void w4_cp_sv_key(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    float d = (ev->mods & IG_MOD_SHIFT) ? 0.10f : 0.02f;
    if (ev->key == IG_KEY_LEFT)       rt->sat = ig_clampf(rt->sat - d, 0.0f, 1.0f);
    else if (ev->key == IG_KEY_RIGHT) rt->sat = ig_clampf(rt->sat + d, 0.0f, 1.0f);
    else if (ev->key == IG_KEY_UP)    rt->val = ig_clampf(rt->val + d, 0.0f, 1.0f);
    else if (ev->key == IG_KEY_DOWN)  rt->val = ig_clampf(rt->val - d, 0.0f, 1.0f);
    else return;
    w4_cp_emit(ev->ctx, rt);
    ev->prevent_default = true;
}

static void w4_cp_hue_apply(ig_ev_t *ev, w4_cp_rt_t *rt) {
    ig_rect_t r = ig_node_rect(ev->ctx, rt->hue_bar);
    if (r.w <= 1.0f) return;
    rt->hue = ig_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f) * 359.9f;
    rt->editing_hex = false;
    w4_cp_emit(ev->ctx, rt);
}
static void w4_cp_hue_down(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    ig_pointer_capture(ev->ctx, rt->hue_bar);
    ig_focus_set(ev->ctx, rt->hue_bar);
    w4_cp_hue_apply(ev, rt);
}
static void w4_cp_hue_move(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->hue_bar)) w4_cp_hue_apply(ev, rt);
}
static void w4_cp_hue_up(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->hue_bar)) ig_pointer_release(ev->ctx);
}
static void w4_cp_hue_key(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    float d = (ev->mods & IG_MOD_SHIFT) ? 30.0f : 5.0f;
    if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_DOWN)       rt->hue = fmodf(rt->hue - d + 360.0f, 360.0f);
    else if (ev->key == IG_KEY_RIGHT || ev->key == IG_KEY_UP)   rt->hue = fmodf(rt->hue + d, 360.0f);
    else return;
    w4_cp_emit(ev->ctx, rt);
    ev->prevent_default = true;
}

static void w4_cp_alpha_apply(ig_ev_t *ev, w4_cp_rt_t *rt) {
    ig_rect_t r = ig_node_rect(ev->ctx, rt->alpha_bar);
    if (r.w <= 1.0f) return;
    rt->alpha = ig_clampf((ev->x - r.x) / r.w, 0.0f, 1.0f);
    rt->editing_hex = false;
    w4_cp_emit(ev->ctx, rt);
}
static void w4_cp_alpha_down(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    ig_pointer_capture(ev->ctx, rt->alpha_bar);
    ig_focus_set(ev->ctx, rt->alpha_bar);
    w4_cp_alpha_apply(ev, rt);
}
static void w4_cp_alpha_move(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->alpha_bar)) w4_cp_alpha_apply(ev, rt);
}
static void w4_cp_alpha_up(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->alpha_bar)) ig_pointer_release(ev->ctx);
}
static void w4_cp_alpha_key(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    float d = (ev->mods & IG_MOD_SHIFT) ? 0.10f : 0.02f;
    if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_DOWN)       rt->alpha = ig_clampf(rt->alpha - d, 0.0f, 1.0f);
    else if (ev->key == IG_KEY_RIGHT || ev->key == IG_KEY_UP)   rt->alpha = ig_clampf(rt->alpha + d, 0.0f, 1.0f);
    else return;
    w4_cp_emit(ev->ctx, rt);
    ev->prevent_default = true;
}

static void w4_cp_hex_commit(ig_ctx_t *ctx, w4_cp_rt_t *rt) {
    if (!rt->editing_hex) return;
    char tmp[16];
    snprintf(tmp, sizeof(tmp), "%s", rt->hex_buf);
    rt->editing_hex = false;
    rt->hex_buf[0]  = '\0';
    rt->hex_len     = 0u;
    ig_rgba_t parsed;
    if (ig_color_parse_hex(tmp, &parsed)) {
        float h = 0.0f, s = 0.0f, v = 0.0f;
        ig_color_rgb_to_hsv(parsed, &h, &s, &v);
        if (s > 1e-3f && v > 1e-3f) rt->hue = h;
        rt->sat = s;
        rt->val = v;
        if (rt->show_alpha) rt->alpha = parsed.a;
        w4_cp_emit(ctx, rt);
    } else {
        w4_cp_sync_visuals(ctx, rt);
    }
}

static void w4_cp_hex_text(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (!ev->text[0]) return;
    size_t max_len = rt->show_alpha ? 9u : 7u;
    for (const char *p = ev->text; *p; p++) {
        char c = *p;
        bool ok = (c == '#') || (w4_hex_nib(c) >= 0);
        if (!ok) continue;
        if (!rt->editing_hex) {
            rt->editing_hex = true;
            rt->hex_len = 0u;
            rt->hex_buf[0] = '\0';
        }
        if (rt->hex_len < max_len && rt->hex_len + 1u < sizeof(rt->hex_buf)) {
            rt->hex_buf[rt->hex_len++] = (char)toupper((unsigned char)c);
            rt->hex_buf[rt->hex_len]   = '\0';
        }
    }
    if (rt->editing_hex) {
        w4_cp_sync_visuals(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_cp_hex_key(ig_ev_t *ev, void *ud) {
    w4_cp_rt_t *rt = (w4_cp_rt_t *)ud;
    if (ev->key == IG_KEY_ENTER) {
        w4_cp_hex_commit(ev->ctx, rt);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ESCAPE && rt->editing_hex) {
        rt->editing_hex = false;
        rt->hex_buf[0]  = '\0';
        rt->hex_len     = 0u;
        w4_cp_sync_visuals(ev->ctx, rt);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_BACKSPACE) {
        if (!rt->editing_hex) {
            ig_rgba_t c = ig_color_hsv_to_rgb(rt->hue, rt->sat, rt->val, rt->alpha);
            ig_color_format_hex(c, rt->show_alpha, rt->hex_buf, sizeof(rt->hex_buf));
            rt->hex_len = strlen(rt->hex_buf);
            rt->editing_hex = true;
        }
        if (rt->hex_len > 0u) rt->hex_buf[--rt->hex_len] = '\0';
        w4_cp_sync_visuals(ev->ctx, rt);
        ev->prevent_default = true;
    }
}

static void w4_cp_hex_blur(ig_ev_t *ev, void *ud)  { w4_cp_hex_commit(ev->ctx, (w4_cp_rt_t *)ud); }
static void w4_cp_hex_click(ig_ev_t *ev, void *ud) { ig_focus_set(ev->ctx, ((w4_cp_rt_t *)ud)->hex_box); }

static void w4_cp_sw_click(ig_ev_t *ev, void *ud) {
    w4_cp_sw_ud_t *u = (w4_cp_sw_ud_t *)ud;
    if (!u || !u->rt) return;
    w4_cp_rt_t *rt = u->rt;
    float h = 0.0f, s = 0.0f, v = 0.0f;
    ig_color_rgb_to_hsv(u->col, &h, &s, &v);
    if (s > 1e-3f && v > 1e-3f) rt->hue = h;
    rt->sat = s;
    rt->val = v;
    if (rt->show_alpha) rt->alpha = u->col.a;
    rt->editing_hex = false;
    w4_cp_emit(ev->ctx, rt);
    ev->stop_propagation = true;
}

static void w4_cp_sw_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_cp_sw_click(ev, ud);
        ev->prevent_default = true;
    }
}

ig_node_t ig_build_color_picker(ig_ctx_t *ctx, const ig_color_picker_t *spec) {
    ig_node_t root = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_COL, .gap = ig_rem(0.55f), .pad = ig_pad_rem(0.85f),
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_CARD, .border_w = 0.0f,
            .radius_rem = 0.55f, .elev = IG_ELEV_1, .inner_rim = 0.145f,
        },
        .role       = IG_A11Y_ROLE_GROUP,
        .a11y_label = (spec && spec->a11y_label && spec->a11y_label[0])
                    ? spec->a11y_label
                    : ((spec && spec->label && spec->label[0]) ? spec->label : "Color picker"),
    });
    if (!spec || ig_node_is_null(root)) return root;

    ig_rgba_t init_c = !ig_sig_is_null(spec->color)
                     ? ig_sig_get_rgba(ctx, spec->color)
                     : ctx->tokens.accent;
    float ih = 0.0f, is = 0.0f, iv = 0.0f;
    ig_color_rgb_to_hsv(init_c, &ih, &is, &iv);

    ig_builder_push(ctx, root);
    if (spec->label && spec->label[0]) {
        ig_build_text(ctx, spec->label, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
    }

    /* 1. 2D Analytical HSV Saturation/Value Plane (layered linear gradients -> 0 shader hitch!) */
    ig_node_t sv_box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_rem(9.0f),
            .min_h = ig_rem(6.0f), .clip_overflow = true, .cursor = IG_CURSOR_CROSSHAIR,
        },
        .style = {
            .bg_color   = ig_color_hsv_to_rgb(ih, 1.0f, 1.0f, 1.0f),
            .border_tok = IG_TOK_FG_SECONDARY, .border_w = 1.0f, .radius_rem = 0.40f,
        },
        .role       = IG_A11Y_ROLE_SLIDER,
        .a11y_label = "Saturation and brightness plane",
    });
    ig_a11y_set_states(ctx, sv_box, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, sv_box);

    /* Horizontal white -> transparent saturation gradient (angle = 0 deg) */
    ig_node_t sat_grad = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
    });
    {
        uint32_t sidx = 0u;
        if (ig_node_resolve(ctx, sat_grad, &sidx)) {
            ctx->nodes.layout_hot[sidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, sidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_style_t st = ig_style_default();
        st.bg_kind            = IG_BG_LINEAR_GRAD;
        st.grad_angle_deg     = 0.0f;
        st.grad_stop_count    = 2u;
        st.grad_stops[0].pos   = 0.0f;
        st.grad_stops[0].color = ig_color_hsv_to_rgb(0.0f, 0.0f, 1.0f, 1.0f);
        st.grad_stops[1].pos   = 1.0f;
        st.grad_stops[1].color = ig_color_hsv_to_rgb(0.0f, 0.0f, 1.0f, 0.0f);
        ig_node_set_style(ctx, sat_grad, &st);
        ig_node_set_pointer_events(ctx, sat_grad, IG_PE_NONE);
        ig_a11y_set_states(ctx, sat_grad, IG_A11Y_STATE_HIDDEN, true);
    }

    /* Vertical transparent -> black value gradient (angle = 90 deg) */
    ig_node_t val_grad = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
        .style  = { .z_index = 1 },
    });
    {
        uint32_t vidx = 0u;
        if (ig_node_resolve(ctx, val_grad, &vidx)) {
            ctx->nodes.layout_hot[vidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, vidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_style_t st = ig_style_default();
        st.bg_kind            = IG_BG_LINEAR_GRAD;
        st.grad_angle_deg     = 90.0f;
        st.grad_stop_count    = 2u;
        st.grad_stops[0].pos   = 0.0f;
        st.grad_stops[0].color = ig_color_hsv_to_rgb(0.0f, 0.0f, 0.0f, 0.0f);
        st.grad_stops[1].pos   = 1.0f;
        st.grad_stops[1].color = ig_color_hsv_to_rgb(0.0f, 0.0f, 0.0f, 1.0f);
        st.z_index            = 1;
        ig_node_set_style(ctx, val_grad, &st);
        ig_node_set_pointer_events(ctx, val_grad, IG_PE_NONE);
        ig_a11y_set_states(ctx, val_grad, IG_A11Y_STATE_HIDDEN, true);
    }

    /* SV reticle positioned paint-only via paint_slide_x / paint_slide_y */
    ig_node_t sv_lane = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .align_x = IG_START, .align_y = IG_END },
        .style  = { .z_index = 2 },
    });
    {
        uint32_t lidx = 0u;
        if (ig_node_resolve(ctx, sv_lane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_node_set_pointer_events(ctx, sv_lane, IG_PE_NONE);
        ig_a11y_set_states(ctx, sv_lane, IG_A11Y_STATE_HIDDEN, true);
    }
    ig_builder_push(ctx, sv_lane);
    ig_node_t sv_thumb = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .w = ig_rem(1.10f), .h = ig_rem(1.10f), .pad = ig_pad_px(2.0f),
                    .no_shrink = true },
        .style  = { .radius_rem = 0.55f, .elev = IG_ELEV_1 },
    });
    ig_node_set_pointer_events(ctx, sv_thumb, IG_PE_NONE);
    ig_a11y_set_states(ctx, sv_thumb, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_push(ctx, sv_thumb);
    ig_node_t sv_thumb_inner = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
        .style  = { .radius_rem = 0.45f },
    });
    ig_node_set_pointer_events(ctx, sv_thumb_inner, IG_PE_NONE);
    ig_a11y_set_states(ctx, sv_thumb_inner, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    /* 2. Hue Rainbow Slider (two 4-stop gradients covering 0..180 and 180..360 deg) */
    ig_node_t hue_bar = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                    .w = ig_pct(100.0f), .h = ig_rem(2.05f), .min_h = ig_rem(2.05f),
                    .cursor = IG_CURSOR_POINTER },
        .role       = IG_A11Y_ROLE_SLIDER,
        .a11y_label = "Hue",
    });
    ig_a11y_set_states(ctx, hue_bar, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, hue_bar);

    ig_node_t hrail = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_rem(0.70f),
                    .clip_overflow = true },
        .style  = { .border_tok = IG_TOK_FG_SECONDARY, .border_w = 1.0f, .radius_rem = 0.35f },
    });
    ig_node_set_pointer_events(ctx, hrail, IG_PE_NONE);
    ig_builder_push(ctx, hrail);
    for (int half = 0; half < 2; half++) {
        ig_node_t seg = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(50.0f), .h = ig_pct(100.0f) },
        });
        ig_style_t st = ig_style_default();
        st.bg_kind         = IG_BG_LINEAR_GRAD;
        st.grad_angle_deg  = 0.0f;
        st.grad_stop_count = 4u;
        float base_h = half == 0 ? 0.0f : 180.0f;
        for (int k = 0; k < 4; k++) {
            st.grad_stops[k].pos   = (float)k / 3.0f;
            st.grad_stops[k].color = ig_color_hsv_to_rgb(base_h + (float)k * 60.0f, 1.0f, 1.0f, 1.0f);
        }
        ig_node_set_style(ctx, seg, &st);
        ig_node_set_pointer_events(ctx, seg, IG_PE_NONE);
        ig_a11y_set_states(ctx, seg, IG_A11Y_STATE_HIDDEN, true);
    }
    ig_builder_pop(ctx);

    ig_node_t hlane = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .align_x = IG_START, .align_y = IG_CENTER },
        .style  = { .z_index = 2 },
    });
    {
        uint32_t lidx = 0u;
        if (ig_node_resolve(ctx, hlane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_node_set_pointer_events(ctx, hlane, IG_PE_NONE);
        ig_a11y_set_states(ctx, hlane, IG_A11Y_STATE_HIDDEN, true);
    }
    ig_builder_push(ctx, hlane);
    ig_node_t hue_thumb = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .w = ig_rem(1.10f), .h = ig_rem(1.10f), .pad = ig_pad_px(2.0f),
                    .no_shrink = true },
        .style  = { .radius_rem = 0.55f, .elev = IG_ELEV_1 },
    });
    ig_node_set_pointer_events(ctx, hue_thumb, IG_PE_NONE);
    ig_a11y_set_states(ctx, hue_thumb, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_push(ctx, hue_thumb);
    ig_node_t hue_thumb_inner = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
        .style  = { .radius_rem = 0.45f },
    });
    ig_node_set_pointer_events(ctx, hue_thumb_inner, IG_PE_NONE);
    ig_a11y_set_states(ctx, hue_thumb_inner, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    /* 3. Optional Alpha Slider */
    ig_node_t alpha_bar = IG_NODE_NULL, alpha_grad = IG_NODE_NULL;
    ig_node_t alpha_thumb = IG_NODE_NULL, alpha_thumb_inner = IG_NODE_NULL;
    if (spec->show_alpha) {
        alpha_bar = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                        .w = ig_pct(100.0f), .h = ig_rem(2.05f), .min_h = ig_rem(2.05f),
                        .cursor = IG_CURSOR_POINTER },
            .role       = IG_A11Y_ROLE_SLIDER,
            .a11y_label = "Alpha opacity",
        });
        ig_a11y_set_states(ctx, alpha_bar, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, alpha_bar);
        alpha_grad = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_rem(0.70f), .clip_overflow = true },
            .style  = { .border_tok = IG_TOK_FG_SECONDARY, .border_w = 1.0f, .radius_rem = 0.35f },
        });
        ig_node_set_pointer_events(ctx, alpha_grad, IG_PE_NONE);

        ig_node_t alane = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .align_x = IG_START, .align_y = IG_CENTER },
            .style  = { .z_index = 2 },
        });
        {
            uint32_t lidx = 0u;
            if (ig_node_resolve(ctx, alane, &lidx)) {
                ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
                ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
                if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
            }
            ig_node_set_pointer_events(ctx, alane, IG_PE_NONE);
            ig_a11y_set_states(ctx, alane, IG_A11Y_STATE_HIDDEN, true);
        }
        ig_builder_push(ctx, alane);
        alpha_thumb = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .w = ig_rem(1.10f), .h = ig_rem(1.10f), .pad = ig_pad_px(2.0f),
                        .no_shrink = true },
            .style  = { .radius_rem = 0.55f, .elev = IG_ELEV_1 },
        });
        ig_node_set_pointer_events(ctx, alpha_thumb, IG_PE_NONE);
        ig_a11y_set_states(ctx, alpha_thumb, IG_A11Y_STATE_HIDDEN, true);
        ig_builder_push(ctx, alpha_thumb);
        alpha_thumb_inner = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .radius_rem = 0.45f },
        });
        ig_node_set_pointer_events(ctx, alpha_thumb_inner, IG_PE_NONE);
        ig_a11y_set_states(ctx, alpha_thumb_inner, IG_A11Y_STATE_HIDDEN, true);
        ig_builder_pop(ctx);
        ig_builder_pop(ctx);
        ig_builder_pop(ctx);
    }

    /* 4. Live Preview + Editable #RRGGBB Hex Field */
    ig_node_t hrow = ig_build_row(ctx, &(ig_row_t){
        .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f),
        .stack_below_bp = IG_BELOW_BP(IG_BP_SM),
    });
    ig_builder_push(ctx, hrow);
    ig_node_t preview = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(2.35f), .h = ig_rem(2.35f), .no_shrink = true },
        .style  = { .bg_color = init_c, .border_tok = IG_TOK_FG_SECONDARY,
                    .border_w = 1.0f, .radius_rem = 0.35f },
    });
    ig_node_t hex_box = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                    .pad = ig_pad_xy_rem(0.55f, 0.35f),
                    .w = ig_grow(1.0f), .min_w = ig_rem(6.2f), .min_h = ig_rem(2.35f),
                    .cursor = IG_CURSOR_TEXT },
        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.35f },
        .role       = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = "Hex color code",
    });
    ig_a11y_set_states(ctx, hex_box, IG_A11Y_STATE_FOCUSABLE, true);
    ig_builder_push(ctx, hex_box);
    ig_node_t hex_txt = ig_build_text(ctx, "#00A3D9FF", &(ig_text_t){
        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true, .fixed_box = true,
    });
    ig_node_set_text_dyn_flag(ctx, hex_txt, IG_TEXT_DYN_INPUT_FIXED, true);
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    w4_cp_rt_t *rt = (w4_cp_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cp_rt_t));
    if (rt) {
        rt->alloc             = ctx->alloc;
        rt->root              = root;
        rt->sv_box            = sv_box;
        rt->sv_thumb          = sv_thumb;
        rt->sv_thumb_inner    = sv_thumb_inner;
        rt->hue_bar           = hue_bar;
        rt->hue_thumb         = hue_thumb;
        rt->hue_thumb_inner   = hue_thumb_inner;
        rt->alpha_bar         = alpha_bar;
        rt->alpha_grad        = alpha_grad;
        rt->alpha_thumb       = alpha_thumb;
        rt->alpha_thumb_inner = alpha_thumb_inner;
        rt->preview           = preview;
        rt->hex_box     = hex_box;
        rt->hex_txt     = hex_txt;
        rt->color_sig   = spec->color;
        rt->hue         = ih;
        rt->sat         = is;
        rt->val         = iv;
        rt->alpha       = init_c.a;
        rt->show_alpha  = spec->show_alpha;
        rt->on_change   = spec->on_change;
        rt->ud          = spec->ud;
    }

    /* 5. Swatch Palette Row (wrapping cleanly at 310px!) */
    ig_rgba_t def_sw[8];
    const ig_rgba_t *sws = spec->swatches;
    uint32_t sw_cnt = spec->swatch_count;
    if (!sws || sw_cnt == 0u) {
        static const float k_def_hues[8] = { 195.0f, 225.0f, 265.0f, 330.0f, 10.0f, 35.0f, 145.0f, 175.0f };
        for (uint32_t k = 0u; k < 8u; k++) {
            def_sw[k] = ig_color_hsv_to_rgb(k_def_hues[k], 0.80f, 0.85f, 1.0f);
        }
        sws    = def_sw;
        sw_cnt = 8u;
    }

    ig_node_t sw_row = ig_build_row(ctx, &(ig_row_t){
        .gap = ig_rem(0.32f), .wrap = true, .w = ig_pct(100.0f),
    });
    ig_builder_push(ctx, sw_row);
    bool split_halves = (sw_cnt >= 6u && (sw_cnt % 2u) == 0u);
    uint32_t half_cnt = split_halves ? (sw_cnt / 2u) : sw_cnt;
    uint32_t grp_cnt  = split_halves ? 2u : 1u;
    for (uint32_t g = 0u; g < grp_cnt; g++) {
        uint32_t s_start = g * half_cnt;
        uint32_t s_end   = s_start + half_cnt;
        if (split_halves) {
            ig_node_t grp = ig_build_row(ctx, &(ig_row_t){
                .gap = ig_rem(0.32f), .wrap = true,
            });
            ig_builder_push(ctx, grp);
        }
        for (uint32_t s = s_start; s < s_end; s++) {
            char shx[16], slbl[40];
            ig_color_format_hex(sws[s], false, shx, sizeof(shx));
            snprintf(slbl, sizeof(slbl), "Swatch %s", shx);
            ig_node_t sw = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_rem(2.05f), .h = ig_rem(2.05f),
                            .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f), .no_shrink = true,
                            .cursor = IG_CURSOR_POINTER },
                .style  = { .bg_color = sws[s], .border_tok = IG_TOK_FG_SECONDARY,
                            .border_w = 1.0f, .radius_rem = 0.30f },
                .role       = IG_A11Y_ROLE_BUTTON,
                .a11y_label = slbl,
            });
            ig_a11y_set_states(ctx, sw, IG_A11Y_STATE_FOCUSABLE, true);
            if (rt) {
                w4_cp_sw_ud_t *su = (w4_cp_sw_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_cp_sw_ud_t));
                if (su) {
                    su->alloc = ctx->alloc;
                    su->rt    = rt;
                    su->col   = sws[s];
                    ig_on_cleanup(ctx, w4_cp_sw_free, su);
                    ig_node_on(ctx, sw, IG_EV_CLICK,    false, w4_cp_sw_click, su);
                    ig_node_on(ctx, sw, IG_EV_KEY_DOWN, false, w4_cp_sw_key,   su);
                }
            }
        }
        if (split_halves) {
            ig_builder_pop(ctx);
        }
    }
    ig_builder_pop(ctx);
    ig_builder_pop(ctx);

    if (rt) {
        ig_on_cleanup(ctx, w4_cp_free, rt);
        ig_node_on(ctx, sv_box, IG_EV_POINTER_DOWN,   false, w4_cp_sv_down, rt);
        ig_node_on(ctx, sv_box, IG_EV_POINTER_MOVE,   false, w4_cp_sv_move, rt);
        ig_node_on(ctx, sv_box, IG_EV_POINTER_UP,     false, w4_cp_sv_up,   rt);
        ig_node_on(ctx, sv_box, IG_EV_POINTER_CANCEL, false, w4_cp_sv_up,   rt);
        ig_node_on(ctx, sv_box, IG_EV_KEY_DOWN,       false, w4_cp_sv_key,  rt);

        ig_node_on(ctx, hue_bar, IG_EV_POINTER_DOWN,   false, w4_cp_hue_down, rt);
        ig_node_on(ctx, hue_bar, IG_EV_POINTER_MOVE,   false, w4_cp_hue_move, rt);
        ig_node_on(ctx, hue_bar, IG_EV_POINTER_UP,     false, w4_cp_hue_up,   rt);
        ig_node_on(ctx, hue_bar, IG_EV_POINTER_CANCEL, false, w4_cp_hue_up,   rt);
        ig_node_on(ctx, hue_bar, IG_EV_KEY_DOWN,       false, w4_cp_hue_key,  rt);

        if (spec->show_alpha && !ig_node_is_null(alpha_bar)) {
            ig_node_on(ctx, alpha_bar, IG_EV_POINTER_DOWN,   false, w4_cp_alpha_down, rt);
            ig_node_on(ctx, alpha_bar, IG_EV_POINTER_MOVE,   false, w4_cp_alpha_move, rt);
            ig_node_on(ctx, alpha_bar, IG_EV_POINTER_UP,     false, w4_cp_alpha_up,   rt);
            ig_node_on(ctx, alpha_bar, IG_EV_POINTER_CANCEL, false, w4_cp_alpha_up,   rt);
            ig_node_on(ctx, alpha_bar, IG_EV_KEY_DOWN,       false, w4_cp_alpha_key,  rt);
        }

        ig_node_on(ctx, hex_box, IG_EV_CLICK,      false, w4_cp_hex_click, rt);
        ig_node_on(ctx, hex_box, IG_EV_TEXT_INPUT, false, w4_cp_hex_text,  rt);
        ig_node_on(ctx, hex_box, IG_EV_KEY_DOWN,   false, w4_cp_hex_key,   rt);
        ig_node_on(ctx, hex_box, IG_EV_BLUR,       false, w4_cp_hex_blur,  rt);

        if (!ig_sig_is_null(spec->color)) {
            ig_effect_create(ctx, w4_cp_sync_effect, rt);
        } else {
            w4_cp_sync_visuals(ctx, rt);
        }
    }

    ctx->build_last = root;
    return root;
}

/* ==================== 7. IG_AVATAR ==================== */

typedef struct {
    ig_alloc_t         alloc;
    ig_node_t          wrap;
    ig_node_t          circle;
    ig_node_t          img_node;
    ig_node_t          fb_node;
    ig_node_t          dot_node;
    ig_image_t         static_img;
    ig_sig_t           img_sig;
    ig_avatar_status_t static_status;
    ig_sig_t           status_sig;
    ig_tone_t          tone;
    bool               fb_is_icon;
} w4_av_rt_t;

static void w4_av_free(void *ud) {
    w4_av_rt_t *rt = (w4_av_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt);
}

static void w4_av_extract_initials(const char *name, char out[4]) {
    out[0] = '\0';
    if (!name || !name[0]) return;
    const char *p = name;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) return;
    out[0] = (char)toupper((unsigned char)*p);
    out[1] = '\0';
    /* Look for second word initial */
    while (*p && *p != ' ' && *p != '\t') p++;
    while (*p == ' ' || *p == '\t') p++;
    if (*p) {
        out[1] = (char)toupper((unsigned char)*p);
        out[2] = '\0';
    }
}

static ig_color_tok_t w4_av_status_tok(ig_avatar_status_t st) {
    switch (st) {
        case IG_AVATAR_STATUS_ONLINE:  return IG_TOK_SUCCESS_FG;
        case IG_AVATAR_STATUS_BUSY:    return IG_TOK_DANGER_FG;
        case IG_AVATAR_STATUS_AWAY:    return IG_TOK_WARNING_FG;
        case IG_AVATAR_STATUS_OFFLINE: return IG_TOK_FG_TERTIARY;
        case IG_AVATAR_STATUS_NONE:
        default:                       return IG_TOK_NONE;
    }
}

static void w4_av_sync(ig_ctx_t *ctx, void *ud) {
    w4_av_rt_t *rt = (w4_av_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->circle)) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);

    ig_image_t img = rt->static_img;
    if (!ig_sig_is_null(rt->img_sig)) {
        img = (ig_image_t)ig_sig_get_i32(ctx, rt->img_sig);
    }
    bool has_img = !ig_image_is_null(img) && ig_image_is_alive(ctx, img);

    ig_rgba_t bg = w4_tone_solid_bg(tok, rt->tone);
    ig_rgba_t fg = ig_wcag_on_color(bg);
    {
        ig_style_t cst = *ig_node_get_style(ctx, rt->circle);
        if (has_img) {
            cst.bg_kind   = IG_BG_NONE;
            cst.bg_tok    = IG_TOK_NONE;
            cst.bg_color  = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
            cst.inner_rim = 0.0f;
        } else {
            cst.bg_kind   = IG_BG_SOLID;
            cst.bg_tok    = IG_TOK_NONE;
            cst.bg_color  = bg;
            cst.inner_rim = 0.14f;
        }
        ig_node_set_style(ctx, rt->circle, &cst);
    }

    if (ig_node_is_alive(ctx, rt->img_node)) {
        ig_node_set_display(ctx, rt->img_node, has_img ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        if (has_img) {
            ig_node_set_image(ctx, rt->img_node, img, ig_rgba(1.0f, 1.0f, 1.0f, 1.0f), IG_FIT_COVER, false);
        }
    }
    if (ig_node_is_alive(ctx, rt->fb_node)) {
        ig_node_set_display(ctx, rt->fb_node, has_img ? IG_DISPLAY_NONE : IG_DISPLAY_FLEX);
        if (!has_img) {
            if (rt->fb_is_icon) ig_node_set_fg_color(ctx, rt->fb_node, fg);
            else ig_node_set_fg_color(ctx, rt->fb_node, fg);
        }
    }

    if (ig_node_is_alive(ctx, rt->dot_node)) {
        ig_avatar_status_t st = rt->static_status;
        if (!ig_sig_is_null(rt->status_sig)) {
            st = (ig_avatar_status_t)ig_sig_get_i32(ctx, rt->status_sig);
        }
        ig_color_tok_t dtok = w4_av_status_tok(st);
        if (dtok == IG_TOK_NONE) {
            ig_node_set_display(ctx, rt->dot_node, IG_DISPLAY_NONE);
        } else {
            ig_node_set_display(ctx, rt->dot_node, IG_DISPLAY_FLEX);
            ig_node_set_bg_tok(ctx, rt->dot_node, dtok);
        }
    }
}

ig_node_t ig_build_avatar(ig_ctx_t *ctx, const ig_avatar_t *spec) {
    float sz_rem = 2.75f;
    if (spec) {
        if (spec->size_rem > 0.0f) sz_rem = spec->size_rem;
        else if (spec->size == IG_AVATAR_SM) sz_rem = 2.0f;
        else if (spec->size == IG_AVATAR_LG) sz_rem = 3.75f;
    }
    float rad_rem = (spec && spec->rounded_rect) ? (sz_rem * 0.22f) : (sz_rem * 0.50f);
    bool is_dec = (spec && spec->decorative);
    const char *albl = is_dec ? NULL
                     : ((spec && spec->alt && spec->alt[0]) ? spec->alt
                     : ((spec && spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label
                     : ((spec && spec->name && spec->name[0]) ? spec->name : "Avatar")));

    ig_node_t wrap = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(sz_rem), .h = ig_rem(sz_rem), .no_shrink = true },
        .role       = is_dec ? IG_A11Y_ROLE_NONE : IG_A11Y_ROLE_IMAGE,
        .a11y_label = albl,
    });
    if (ig_node_is_null(wrap)) return wrap;
    if (is_dec) ig_a11y_set_states(ctx, wrap, IG_A11Y_STATE_HIDDEN, true);

    ig_builder_push(ctx, wrap);
    ig_node_t circle = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
        },
        .style = {
            .bg_tok = IG_TOK_ACCENT, .radius_rem = rad_rem,
            .elev = IG_ELEV_1, .inner_rim = 0.14f,
        },
    });
    ig_builder_push(ctx, circle);

    ig_node_t img_node = ig_build_image(ctx, spec ? spec->image : IG_IMAGE_NULL, &(ig_image_spec_t){
        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
        .fit = IG_FIT_COVER, .radius_rem = rad_rem,
        .decorative = true,
    });

    char init_str[4] = "";
    if (spec && spec->initials && spec->initials[0]) {
        snprintf(init_str, sizeof(init_str), "%.2s", spec->initials);
    } else if (spec && spec->name && spec->name[0]) {
        w4_av_extract_initials(spec->name, init_str);
    }

    bool use_icon = (init_str[0] == '\0') || (spec && spec->fallback_icon != IG_ICON_NONE && !spec->name && !spec->initials);
    ig_node_t fb_node;
    if (use_icon) {
        ig_icon_t ic = (spec && spec->fallback_icon != IG_ICON_NONE) ? spec->fallback_icon : IG_ICON_SPARKLES;
        fb_node = ig_build_icon(ctx, ic, &(ig_icon_spec_t){
            .size_rem = sz_rem * 0.45f, .fg_tok = IG_TOK_ACCENT_ON,
        });
    } else {
        ig_type_role_t tr = (sz_rem < 2.3f) ? IG_TYPE_SMALL : (sz_rem > 3.2f ? IG_TYPE_H3 : IG_TYPE_BODY);
        fb_node = ig_build_text(ctx, init_str, &(ig_text_t){
            .role = tr, .fg_tok = IG_TOK_ACCENT_ON, .non_selectable = true,
        });
    }
    ig_builder_pop(ctx);

    /* Optional status indicator dot at bottom-right */
    float dot_rem = fmaxf(0.55f, sz_rem * 0.25f);
    ig_node_t dot_lane = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .align_x = IG_END, .align_y = IG_END },
        .style  = { .z_index = 2 },
    });
    {
        uint32_t lidx = 0u;
        if (ig_node_resolve(ctx, dot_lane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_node_set_pointer_events(ctx, dot_lane, IG_PE_NONE);
    }
    ig_builder_push(ctx, dot_lane);
    ig_node_t dot = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(dot_rem), .h = ig_rem(dot_rem), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_SUCCESS_FG, .border_tok = IG_TOK_SURFACE_BASE,
                    .border_w = 1.5f, .radius_rem = dot_rem * 0.5f },
    });
    ig_node_set_pointer_events(ctx, dot, IG_PE_NONE);
    ig_a11y_set_states(ctx, dot, IG_A11Y_STATE_HIDDEN, true);
    ig_builder_pop(ctx);

    ig_builder_pop(ctx);

    w4_av_rt_t *rt = (w4_av_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_av_rt_t));
    if (rt) {
        rt->alloc         = ctx->alloc;
        rt->wrap          = wrap;
        rt->circle        = circle;
        rt->img_node      = img_node;
        rt->fb_node       = fb_node;
        rt->dot_node      = dot;
        rt->static_img    = spec ? spec->image : IG_IMAGE_NULL;
        rt->img_sig       = spec ? spec->image_sig : IG_SIG_NULL;
        rt->static_status = spec ? spec->status : IG_AVATAR_STATUS_NONE;
        rt->status_sig    = spec ? spec->status_sig : IG_SIG_NULL;
        rt->tone          = spec ? spec->tone : IG_TONE_ACCENT;
        rt->fb_is_icon    = use_icon;
        ig_on_cleanup(ctx, w4_av_free, rt);
        ig_effect_create(ctx, w4_av_sync, rt);
    }

    ctx->build_last = wrap;
    return wrap;
}

/* ==================== 8. IG_CHART (Multi-Series 4x MSAA Vector Chart) ==================== */

#define W4_CHART_MAX_SERIES 8u
#define W4_CHART_MAX_TICKS  6u
#define W4_CHART_MAX_XLABS  8u

typedef struct w4_ch_rt w4_ch_rt_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_ch_rt_t *rt;
    uint32_t    series_idx;
} w4_ch_leg_ud_t;

struct w4_ch_rt {
    ig_alloc_t       alloc;
    ig_node_t        root;
    ig_node_t        plot;
    ig_node_t        grid_vec;
    ig_node_t        crosshair;
    ig_node_t        tooltip;
    ig_node_t        tooltip_txt;
    ig_node_t        y_tick_txts[W4_CHART_MAX_TICKS];
    uint32_t         y_ticks;
    ig_node_t        area_vecs[W4_CHART_MAX_SERIES];
    ig_node_t        line_vecs[W4_CHART_MAX_SERIES];
    ig_node_t        leg_btns[W4_CHART_MAX_SERIES];
    ig_node_t        leg_dots[W4_CHART_MAX_SERIES];
    bool             visible[W4_CHART_MAX_SERIES];
    char            *s_labels[W4_CHART_MAX_SERIES];
    const float     *s_values[W4_CHART_MAX_SERIES];
    uint32_t         s_counts[W4_CHART_MAX_SERIES];
    ig_tone_t        s_tones[W4_CHART_MAX_SERIES];
    ig_rgba_t        s_colors[W4_CHART_MAX_SERIES];
    bool             s_has_color[W4_CHART_MAX_SERIES];
    uint32_t         series_count;
    char           **x_labels;
    uint32_t         x_label_count;
    char            *y_unit;
    ig_chart_mode_t  mode;
    ig_sig_t         ver_sig;
    bool             fixed_range;
    float            y_min;
    float            y_max;
    bool             hide_grid;
    int32_t          hover_idx;
};

static void w4_ch_leg_free(void *ud) {
    w4_ch_leg_ud_t *u = (w4_ch_leg_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void w4_ch_free(void *ud) {
    w4_ch_rt_t *rt = (w4_ch_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->series_count; i++) {
        ig_mem_free(&a, rt->s_labels[i]);
    }
    for (uint32_t i = 0u; i < rt->x_label_count; i++) {
        ig_mem_free(&a, rt->x_labels[i]);
    }
    ig_mem_free(&a, rt->x_labels);
    ig_mem_free(&a, rt->y_unit);
    ig_mem_free(&a, rt);
}

static ig_rgba_t w4_ch_series_color(const ig_ctx_t *ctx, const ig_tokens_t *tok, const w4_ch_rt_t *rt, uint32_t s) {
    ig_rgba_t col;
    if (rt->s_has_color[s] || rt->s_colors[s].a > 0.01f) {
        col = rt->s_colors[s];
    } else if (tok) {
        switch (rt->s_tones[s]) {
            case IG_TONE_ACCENT:  col = tok->accent_fg;    break;
            case IG_TONE_SUCCESS: col = tok->success_fg;   break;
            case IG_TONE_WARNING: col = tok->warning_fg;   break;
            case IG_TONE_DANGER:  col = tok->danger_fg;    break;
            case IG_TONE_MUTED:   col = tok->fg_secondary; break;
            case IG_TONE_DEFAULT:
            default:
                /* Curated distinct multi-series palette harmonized with active theme */
                switch (s % 6u) {
                    case 0u: col = tok->accent_fg;  break;
                    case 1u: col = tok->warning_fg; break;
                    case 2u: col = tok->success_fg; break;
                    case 3u: col = tok->danger_fg;  break;
                    case 4u: col = ig_color_hsv_to_rgb(265.0f, tok->is_dark ? 0.62f : 0.72f, tok->is_dark ? 0.94f : 0.56f, 1.0f); break;
                    default: col = ig_color_hsv_to_rgb(175.0f, tok->is_dark ? 0.72f : 0.78f, tok->is_dark ? 0.88f : 0.48f, 1.0f); break;
                }
                break;
        }
    } else {
        col = ig_color_hsv_to_rgb((float)(s * 55u % 360u), 0.75f, 0.85f, 1.0f);
    }
    /* Guarantee WCAG 1.4.11 >= 3.5:1 non-text contrast against BOTH plot base & card backgrounds */
    if (tok && ctx) {
        if (ig_wcag_contrast(col, tok->surface_card) < 3.5f) {
            col = ig_wcag_adapt_fg(col, tok->surface_card, &ctx->theme, 3.5f);
        }
        if (ig_wcag_contrast(col, tok->surface_base) < 3.5f) {
            col = ig_wcag_adapt_fg(col, tok->surface_base, &ctx->theme, 3.5f);
        }
    }
    return col;
}

/* Pure-C11 nice axis step (1 / 2 / 5 * 10^k, zero log10f dependency for freestanding WASM!) */
static float w4_ch_nice_step(float range, uint32_t ticks) {
    if (range <= 1e-6f) return 1.0f;
    float raw = range / (float)(ticks > 1u ? (ticks - 1u) : 1u);
    float mag = 1.0f;
    while (raw / mag >= 10.0f) mag *= 10.0f;
    while (raw / mag < 1.0f)   mag *= 0.1f;
    float norm = raw / mag;
    float nice = (norm <= 1.5f) ? 1.0f : (norm <= 3.0f ? 2.0f : (norm <= 7.0f ? 5.0f : 10.0f));
    return nice * mag;
}

static void w4_ch_fmt_val(float v, const char *unit, char *out, size_t cap) {
    float av = fabsf(v);
    if (av >= 100.0f || fabsf(v - floorf(v + 0.5f)) < 0.05f) {
        int iv = (int)floorf(v + (v >= 0.0f ? 0.5f : -0.5f));
        snprintf(out, cap, "%d%s", iv, unit ? unit : "");
    } else {
        snprintf(out, cap, "%.1f%s", (double)v, unit ? unit : "");
    }
}

static uint32_t w4_ch_max_samples(const w4_ch_rt_t *rt) {
    uint32_t mx = 0u;
    for (uint32_t s = 0u; s < rt->series_count; s++) {
        if (rt->s_counts[s] > mx) mx = rt->s_counts[s];
    }
    return mx;
}

static void w4_ch_sync(ig_ctx_t *ctx, void *ud) {
    w4_ch_rt_t *rt = (w4_ch_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->plot)) return;
    if (!ig_sig_is_null(rt->ver_sig)) (void)ig_sig_get_i32(ctx, rt->ver_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);

    /* Compute Y range across all visible series */
    float mn = 0.0f, mx = 1.0f;
    if (rt->fixed_range && rt->y_max > rt->y_min) {
        mn = rt->y_min;
        mx = rt->y_max;
    } else {
        bool have = false;
        for (uint32_t s = 0u; s < rt->series_count; s++) {
            if (!rt->visible[s] || !rt->s_values[s] || rt->s_counts[s] == 0u) continue;
            for (uint32_t i = 0u; i < rt->s_counts[s]; i++) {
                float v = rt->s_values[s][i];
                if (!have) { mn = mx = v; have = true; }
                else {
                    if (v < mn) mn = v;
                    if (v > mx) mx = v;
                }
            }
        }
        if (!have) { mn = 0.0f; mx = 100.0f; }
        if (rt->mode == IG_CHART_BAR && mn > 0.0f) mn = 0.0f;
        if (mx - mn < 1e-4f) { mn -= 1.0f; mx += 1.0f; }
        float step = w4_ch_nice_step(mx - mn, rt->y_ticks);
        mn = floorf(mn / step) * step;
        mx = ceilf(mx / step) * step;
        if (mx <= mn) mx = mn + step;
    }

    /* Update Y-axis ticks (top = mx, bottom = mn) */
    for (uint32_t t = 0u; t < rt->y_ticks; t++) {
        if (!ig_node_is_alive(ctx, rt->y_tick_txts[t])) continue;
        float frac = (rt->y_ticks > 1u) ? (1.0f - (float)t / (float)(rt->y_ticks - 1u)) : 1.0f;
        float tv = mn + frac * (mx - mn);
        char tb[24];
        w4_ch_fmt_val(tv, rt->y_unit, tb, sizeof(tb));
        ig_node_set_text(ctx, rt->y_tick_txts[t], tb);
    }

    const float vb_w  = 100.0f;
    const float vb_h  = 100.0f;
    const float pad_x = 2.0f;
    const float pad_y = 6.0f;
    const float plot_w = vb_w - 2.0f * pad_x;
    const float plot_h = vb_h - 2.0f * pad_y;

    /* Gridlines vector */
    if (!rt->hide_grid && ig_node_is_alive(ctx, rt->grid_vec)) {
        ig_path_t gp;
        ig_path_init(&gp, ctx->alloc);
        for (uint32_t t = 0u; t < rt->y_ticks; t++) {
            float frac = (rt->y_ticks > 1u) ? ((float)t / (float)(rt->y_ticks - 1u)) : 0.0f;
            float gy = pad_y + frac * plot_h;
            ig_path_move_to(&gp, pad_x, gy);
            ig_path_line_to(&gp, vb_w - pad_x, gy);
        }
        ig_rgba_t gcol = ig_rgba_a(tok->fg_primary, tok->is_dark ? 0.10f : 0.12f);
        ig_node_set_vector(ctx, rt->grid_vec, gp.cmds, gp.count, ig_rgba(0, 0, 0, 0), gcol, 1.0f);
        ig_node_set_vector_viewbox(ctx, rt->grid_vec, vb_w, vb_h);
        ig_node_set_vector_stroke_mode(ctx, rt->grid_vec, IG_STROKE_RAW_PX);
        ig_path_free(&gp);
    }

    /* Count visible series for grouped BAR layout */
    uint32_t vis_cnt = 0u;
    for (uint32_t s = 0u; s < rt->series_count; s++) {
        if (rt->visible[s]) vis_cnt++;
    }
    if (vis_cnt == 0u) vis_cnt = 1u;

    uint32_t vis_slot = 0u;
    for (uint32_t s = 0u; s < rt->series_count; s++) {
        ig_rgba_t col = w4_ch_series_color(ctx, tok, rt, s);
        if (ig_node_is_alive(ctx, rt->leg_dots[s])) {
            ig_node_set_bg_color(ctx, rt->leg_dots[s], col);
        }
        if (ig_node_is_alive(ctx, rt->leg_btns[s])) {
            ig_style_t lst = *ig_node_get_style(ctx, rt->leg_btns[s]);
            lst.opacity    = rt->visible[s] ? 1.0f : 0.50f;
            lst.border_w   = rt->visible[s] ? 1.5f : 0.0f;
            lst.border_tok = rt->visible[s] ? IG_TOK_BORDER_STRONG : IG_TOK_NONE;
            ig_node_set_style(ctx, rt->leg_btns[s], &lst);
            ig_a11y_set_states(ctx, rt->leg_btns[s], IG_A11Y_STATE_PRESSED, rt->visible[s]);
        }

        if (!rt->visible[s] || !rt->s_values[s] || rt->s_counts[s] == 0u) {
            if (ig_node_is_alive(ctx, rt->line_vecs[s])) {
                ig_node_set_vector(ctx, rt->line_vecs[s], NULL, 0u, ig_rgba(0, 0, 0, 0), ig_rgba(0, 0, 0, 0), 0.0f);
            }
            if (ig_node_is_alive(ctx, rt->area_vecs[s])) {
                ig_node_set_vector(ctx, rt->area_vecs[s], NULL, 0u, ig_rgba(0, 0, 0, 0), ig_rgba(0, 0, 0, 0), 0.0f);
            }
            continue;
        }

        uint32_t cnt = rt->s_counts[s];
        if (rt->mode == IG_CHART_BAR) {
            ig_path_t bp;
            ig_path_init(&bp, ctx->alloc);
            float group_w = plot_w / (float)cnt;
            float bar_w   = (group_w * 0.72f) / (float)vis_cnt;
            float base_y  = pad_y + plot_h;
            for (uint32_t i = 0u; i < cnt; i++) {
                float norm = ig_clampf((rt->s_values[s][i] - mn) / (mx - mn), 0.0f, 1.0f);
                float bh   = fmaxf(norm * plot_h, 0.8f);
                float bx   = pad_x + (float)i * group_w + group_w * 0.14f + (float)vis_slot * bar_w;
                float by   = base_y - bh;
                ig_path_rect(&bp, bx, by, fmaxf(bar_w - 0.5f, 1.0f), bh);
            }
            ig_node_set_vector(ctx, rt->area_vecs[s], bp.cmds, bp.count,
                               ig_rgba_a(col, 0.88f), ig_rgba(0, 0, 0, 0), 0.0f);
            ig_node_set_vector_viewbox(ctx, rt->area_vecs[s], vb_w, vb_h);
            ig_node_set_vector(ctx, rt->line_vecs[s], NULL, 0u, ig_rgba(0, 0, 0, 0), ig_rgba(0, 0, 0, 0), 0.0f);
            ig_path_free(&bp);
        } else {
            ig_path_t lp;
            ig_path_init(&lp, ctx->alloc);
            for (uint32_t i = 0u; i < cnt; i++) {
                float fx   = (cnt > 1u) ? ((float)i / (float)(cnt - 1u)) : 0.5f;
                float norm = ig_clampf((rt->s_values[s][i] - mn) / (mx - mn), 0.0f, 1.0f);
                float px   = pad_x + fx * plot_w;
                float py   = (pad_y + plot_h) - norm * plot_h;
                if (i == 0u) ig_path_move_to(&lp, px, py);
                else         ig_path_line_to(&lp, px, py);
            }
            ig_node_set_vector(ctx, rt->line_vecs[s], lp.cmds, lp.count,
                               ig_rgba(0, 0, 0, 0), col, 2.0f);
            ig_node_set_vector_viewbox(ctx, rt->line_vecs[s], vb_w, vb_h);
            ig_node_set_vector_stroke_mode(ctx, rt->line_vecs[s], IG_STROKE_RAW_PX);

            if (rt->mode == IG_CHART_AREA && cnt >= 2u) {
                ig_path_line_to(&lp, pad_x + plot_w, pad_y + plot_h);
                ig_path_line_to(&lp, pad_x, pad_y + plot_h);
                ig_path_close(&lp);
                ig_node_set_vector(ctx, rt->area_vecs[s], lp.cmds, lp.count,
                                   ig_rgba_a(col, tok->is_dark ? 0.22f : 0.16f),
                                   ig_rgba(0, 0, 0, 0), 0.0f);
                ig_node_set_vector_viewbox(ctx, rt->area_vecs[s], vb_w, vb_h);
            } else {
                ig_node_set_vector(ctx, rt->area_vecs[s], NULL, 0u,
                                   ig_rgba(0, 0, 0, 0), ig_rgba(0, 0, 0, 0), 0.0f);
            }
            ig_path_free(&lp);
        }
        vis_slot++;
    }
}

static void w4_ch_show_idx(ig_ctx_t *ctx, w4_ch_rt_t *rt, uint32_t idx) {
    uint32_t max_n = w4_ch_max_samples(rt);
    if (max_n == 0u) return;
    if (idx >= max_n) idx = max_n - 1u;

    float snap_x;
    if (rt->mode == IG_CHART_BAR) {
        snap_x = ((float)idx + 0.5f) / (float)max_n;
    } else if (max_n > 1u) {
        snap_x = (float)idx / (float)(max_n - 1u);
    } else {
        snap_x = 0.5f;
    }

    rt->hover_idx = (int32_t)idx;

    /* Move vertical crosshair paint-only (0 layout passes!) */
    if (ig_node_is_alive(ctx, rt->crosshair)) {
        ig_node_set_display(ctx, rt->crosshair, IG_DISPLAY_FLEX);
        ig_style_t cst = *ig_node_get_style(ctx, rt->crosshair);
        cst.use_paint_slide = true;
        cst.paint_slide_x   = snap_x;
        cst.paint_slide_y   = 0.0f;
        ig_node_set_style(ctx, rt->crosshair, &cst);
    }

    /* Update live readout tooltip & accessible value_str */
    char buf[256];
    size_t pos = 0u;
    if (idx < rt->x_label_count && rt->x_labels[idx]) {
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "%s: ", rt->x_labels[idx]);
    } else {
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "#%u: ", (unsigned)idx);
    }
    bool first = true;
    for (uint32_t s = 0u; s < rt->series_count && pos + 8u < sizeof(buf); s++) {
        if (!rt->visible[s] || !rt->s_values[s] || idx >= rt->s_counts[s]) continue;
        char vb[24];
        w4_ch_fmt_val(rt->s_values[s][idx], rt->y_unit, vb, sizeof(vb));
        const char *sl = rt->s_labels[s] ? rt->s_labels[s] : "S";
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "%s%s %s",
                                first ? "" : " | ", sl, vb);
        first = false;
    }
    ig_a11y_set_value_str(ctx, rt->plot, buf);
    if (ig_node_is_alive(ctx, rt->tooltip) && ig_node_is_alive(ctx, rt->tooltip_txt)) {
        ig_node_set_display(ctx, rt->tooltip, IG_DISPLAY_FLEX);
        ig_node_set_text(ctx, rt->tooltip_txt, buf);
    }
}

static void w4_ch_hide_readout(ig_ctx_t *ctx, w4_ch_rt_t *rt) {
    rt->hover_idx = -1;
    if (ig_node_is_alive(ctx, rt->crosshair)) {
        ig_node_set_display(ctx, rt->crosshair, IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, rt->tooltip)) {
        ig_node_set_display(ctx, rt->tooltip, IG_DISPLAY_NONE);
    }
}

static void w4_ch_update_hover(ig_ctx_t *ctx, w4_ch_rt_t *rt, float local_x) {
    ig_rect_t pr = ig_node_rect(ctx, rt->plot);
    uint32_t max_n = w4_ch_max_samples(rt);
    if (pr.w <= 1.0f || max_n == 0u) return;

    float norm = ig_clampf(local_x / pr.w, 0.0f, 1.0f);
    uint32_t idx;
    if (rt->mode == IG_CHART_BAR) {
        idx = (uint32_t)floorf(norm * (float)max_n);
        if (idx >= max_n) idx = max_n - 1u;
    } else if (max_n > 1u) {
        idx = (uint32_t)floorf(norm * (float)(max_n - 1u) + 0.5f);
        if (idx >= max_n) idx = max_n - 1u;
    } else {
        idx = 0u;
    }
    w4_ch_show_idx(ctx, rt, idx);
}

static void w4_ch_plot_move(ig_ev_t *ev, void *ud) {
    w4_ch_update_hover(ev->ctx, (w4_ch_rt_t *)ud, ev->local_x);
}

static void w4_ch_plot_leave(ig_ev_t *ev, void *ud) {
    w4_ch_hide_readout(ev->ctx, (w4_ch_rt_t *)ud);
}

static void w4_ch_plot_focus(ig_ev_t *ev, void *ud) {
    w4_ch_rt_t *rt = (w4_ch_rt_t *)ud;
    uint32_t max_n = w4_ch_max_samples(rt);
    if (max_n == 0u) return;
    uint32_t idx = (rt->hover_idx >= 0 && (uint32_t)rt->hover_idx < max_n) ? (uint32_t)rt->hover_idx : 0u;
    w4_ch_show_idx(ev->ctx, rt, idx);
}

static void w4_ch_plot_blur(ig_ev_t *ev, void *ud) {
    w4_ch_hide_readout(ev->ctx, (w4_ch_rt_t *)ud);
}

static void w4_ch_plot_key(ig_ev_t *ev, void *ud) {
    w4_ch_rt_t *rt = (w4_ch_rt_t *)ud;
    uint32_t max_n = w4_ch_max_samples(rt);
    if (max_n == 0u) return;
    int32_t cur = rt->hover_idx >= 0 ? rt->hover_idx : 0;
    if (ev->key == IG_KEY_LEFT) {
        if (cur > 0) cur--;
        w4_ch_show_idx(ev->ctx, rt, (uint32_t)cur);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_RIGHT) {
        if ((uint32_t)(cur + 1) < max_n) cur++;
        w4_ch_show_idx(ev->ctx, rt, (uint32_t)cur);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_HOME) {
        w4_ch_show_idx(ev->ctx, rt, 0u);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_END) {
        w4_ch_show_idx(ev->ctx, rt, max_n - 1u);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ESCAPE && rt->hover_idx >= 0) {
        w4_ch_hide_readout(ev->ctx, rt);
        ev->prevent_default = true;
        ev->stop_propagation = true;
    }
}

static void w4_ch_leg_click(ig_ev_t *ev, void *ud) {
    w4_ch_leg_ud_t *u = (w4_ch_leg_ud_t *)ud;
    if (!u || !u->rt || u->series_idx >= u->rt->series_count) return;
    u->rt->visible[u->series_idx] = !u->rt->visible[u->series_idx];
    w4_ch_sync(ev->ctx, u->rt);
    ev->stop_propagation = true;
}

static void w4_ch_leg_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_ch_leg_click(ev, ud);
        ev->prevent_default = true;
    }
}

ig_node_t ig_build_chart(ig_ctx_t *ctx, const ig_chart_t *spec) {
    ig_node_t root = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_COL, .gap = ig_rem(0.45f), .pad = ig_pad_rem(0.85f),
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_CARD, .border_w = 0.0f,
            .radius_rem = 0.68f, .elev = IG_ELEV_1, .inner_rim = 0.145f,
        },
        .role       = IG_A11Y_ROLE_REGION,
        .a11y_label = (spec && spec->a11y_label && spec->a11y_label[0])
                    ? spec->a11y_label
                    : ((spec && spec->title && spec->title[0]) ? spec->title : "Chart"),
    });
    if (!spec || ig_node_is_null(root)) return root;

    uint32_t scnt = spec->series_count;
    if (scnt > W4_CHART_MAX_SERIES) scnt = W4_CHART_MAX_SERIES;
    uint32_t yticks = spec->y_ticks ? spec->y_ticks : 4u;
    if (yticks < 2u) yticks = 2u;
    if (yticks > W4_CHART_MAX_TICKS) yticks = W4_CHART_MAX_TICKS;

    w4_ch_rt_t *rt = (w4_ch_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_ch_rt_t));
    if (!rt) return root;
    rt->alloc        = ctx->alloc;
    rt->root         = root;
    rt->series_count = scnt;
    rt->y_ticks      = yticks;
    rt->mode         = spec->mode;
    rt->ver_sig      = spec->version_sig;
    rt->fixed_range  = spec->fixed_range;
    rt->y_min        = spec->y_min;
    rt->y_max        = spec->y_max;
    rt->hide_grid    = spec->hide_grid;
    rt->y_unit       = spec->y_unit ? ig_strdup_alloc(&ctx->alloc, spec->y_unit) : NULL;
    rt->hover_idx    = -1;

    for (uint32_t s = 0u; s < scnt; s++) {
        rt->visible[s]     = true;
        rt->s_labels[s]    = ig_strdup_alloc(&ctx->alloc, (spec->series && spec->series[s].label) ? spec->series[s].label : "Series");
        rt->s_values[s]    = spec->series ? spec->series[s].values : NULL;
        rt->s_counts[s]    = spec->series ? spec->series[s].count : 0u;
        rt->s_tones[s]     = spec->series ? spec->series[s].tone : IG_TONE_DEFAULT;
        rt->s_colors[s]    = spec->series ? spec->series[s].color : ig_rgba(0, 0, 0, 0);
        rt->s_has_color[s] = spec->series ? spec->series[s].has_color : false;
    }
    if (spec->x_labels && spec->x_label_count > 0u) {
        rt->x_label_count = spec->x_label_count;
        rt->x_labels = (char **)ig_mem_calloc(&ctx->alloc, spec->x_label_count, sizeof(char *));
        for (uint32_t i = 0u; i < spec->x_label_count; i++) {
            rt->x_labels[i] = ig_strdup_alloc(&ctx->alloc, spec->x_labels[i] ? spec->x_labels[i] : "");
        }
    }

    ig_builder_push(ctx, root);

    /* Header: Title + Interactive Legend */
    if ((spec->title && spec->title[0]) || (!spec->hide_legend && scnt > 0u)) {
        ig_node_t hdr = ig_build_row(ctx, &(ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, hdr);
        if (spec->title && spec->title[0]) {
            ig_build_text(ctx, spec->title, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
        }
        if (!spec->hide_legend && scnt > 0u) {
            ig_node_t leg = ig_build_row(ctx, &(ig_row_t){
                .gap = ig_rem(0.35f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f),
            });
            ig_builder_push(ctx, leg);
            for (uint32_t s = 0u; s < scnt; s++) {
                char llbl[80];
                snprintf(llbl, sizeof(llbl), "Toggle %s", rt->s_labels[s]);
                ig_node_t lbtn = ig_build_box(ctx, &(ig_box_t){
                    .layout = {
                        .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.30f),
                        .pad = ig_pad_xy_rem(0.45f, 0.18f), .min_h = ig_rem(2.05f),
                        .max_w = ig_pct(100.0f), .cursor = IG_CURSOR_POINTER,
                    },
                    .style      = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.30f },
                    .role       = IG_A11Y_ROLE_BUTTON,
                    .a11y_label = llbl,
                });
                ig_a11y_set_states(ctx, lbtn, IG_A11Y_STATE_FOCUSABLE, true);
                ig_builder_push(ctx, lbtn);
                ig_node_t dot = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .w = ig_rem(0.55f), .h = ig_rem(0.55f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.28f },
                });
                ig_a11y_set_states(ctx, dot, IG_A11Y_STATE_HIDDEN, true);
                ig_node_t ltxt = ig_build_text(ctx, rt->s_labels[s], &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
                {
                    uint32_t ltidx = 0u;
                    if (ig_node_resolve(ctx, ltxt, &ltidx)) {
                        ctx->nodes.layout_hot[ltidx].flex_shrink = 1.0f;
                    }
                }
                ig_builder_pop(ctx);

                rt->leg_btns[s] = lbtn;
                rt->leg_dots[s] = dot;

                w4_ch_leg_ud_t *lu = (w4_ch_leg_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_ch_leg_ud_t));
                if (lu) {
                    lu->alloc      = ctx->alloc;
                    lu->rt         = rt;
                    lu->series_idx = s;
                    ig_on_cleanup(ctx, w4_ch_leg_free, lu);
                    ig_node_on(ctx, lbtn, IG_EV_CLICK,    false, w4_ch_leg_click, lu);
                    ig_node_on(ctx, lbtn, IG_EV_KEY_DOWN, false, w4_ch_leg_key,   lu);
                }
            }
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);
    }

    /* Plot Area Row: Y-axis ticks + Vector Plot Canvas */
    ig_len_t plot_h = (ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h : ig_rem(11.0f);
    ig_node_t body = ig_build_row(ctx, &(ig_row_t){
        .gap = ig_rem(0.40f), .align_y = IG_STRETCH, .w = ig_pct(100.0f), .h = plot_h,
    });
    ig_builder_push(ctx, body);

    /* Y-axis tick column */
    ig_node_t ycol = ig_build_col(ctx, &(ig_col_t){
        .align_x = IG_END, .align_y = IG_SPACE_BETWEEN,
        .w = ig_rem(3.4f), .h = ig_pct(100.0f),
    });
    {
        uint32_t ycidx = 0u;
        if (ig_node_resolve(ctx, ycol, &ycidx)) ctx->nodes.layout_hot[ycidx].flex_shrink = 0.0f;
    }
    ig_builder_push(ctx, ycol);
    for (uint32_t t = 0u; t < yticks; t++) {
        rt->y_tick_txts[t] = ig_build_text(ctx, "0", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
            .monospace = true, .align = IG_TEXT_RIGHT,
            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true, .fixed_box = true,
        });
    }
    ig_builder_pop(ctx);

    /* Interactive Vector Plot Canvas (pointer hover + keyboard focus/arrow readout) */
    char plbl[96];
    snprintf(plbl, sizeof(plbl), "%s data plot",
             (spec->title && spec->title[0]) ? spec->title : "Chart");
    rt->plot = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_COL, .w = ig_grow(1.0f), .h = ig_pct(100.0f),
            .clip_overflow = true, .cursor = IG_CURSOR_CROSSHAIR,
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f,
        },
        .role       = IG_A11Y_ROLE_REGION,
        .a11y_label = plbl,
    });
    ig_a11y_set_states(ctx, rt->plot, IG_A11Y_STATE_FOCUSABLE, true);
    {
        uint32_t pidx = 0u;
        if (ig_node_resolve(ctx, rt->plot, &pidx)) ctx->nodes.layout_hot[pidx].flex_grow = 1.0f;
    }

    ig_builder_push(ctx, rt->plot);

    /* Background gridlines vector layer */
    if (!spec->hide_grid) {
        rt->grid_vec = ig_node_create(ctx, IG_NODE_VECTOR);
        ig_node_append(ctx, rt->plot, rt->grid_vec);
        ig_layout_in_t gli = ig_layout_in_default();
        gli.pos = IG_POS_ABSOLUTE;
        gli.inset_x = ig_px(0.0f);
        gli.inset_y = ig_px(0.0f);
        gli.width   = ig_pct(100.0f);
        gli.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->grid_vec, &gli);
        ig_node_set_pointer_events(ctx, rt->grid_vec, IG_PE_NONE);
    }

    /* Per-series area/bar + line vector layers */
    for (uint32_t s = 0u; s < scnt; s++) {
        rt->area_vecs[s] = ig_node_create(ctx, IG_NODE_VECTOR);
        ig_node_append(ctx, rt->plot, rt->area_vecs[s]);
        ig_layout_in_t ali = ig_layout_in_default();
        ali.pos     = IG_POS_ABSOLUTE;
        ali.inset_x = ig_px(0.0f);
        ali.inset_y = ig_px(0.0f);
        ali.width   = ig_pct(100.0f);
        ali.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->area_vecs[s], &ali);
        ig_node_set_pointer_events(ctx, rt->area_vecs[s], IG_PE_NONE);

        rt->line_vecs[s] = ig_node_create(ctx, IG_NODE_VECTOR);
        ig_node_append(ctx, rt->plot, rt->line_vecs[s]);
        ig_node_set_layout(ctx, rt->line_vecs[s], &ali);
        ig_node_set_pointer_events(ctx, rt->line_vecs[s], IG_PE_NONE);
    }

    /* Paint-only vertical hover crosshair */
    ig_node_t ch_lane = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .align_x = IG_START, .align_y = IG_STRETCH },
        .style  = { .z_index = 4 },
    });
    {
        uint32_t lidx = 0u;
        if (ig_node_resolve(ctx, ch_lane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_node_set_pointer_events(ctx, ch_lane, IG_PE_NONE);
        ig_a11y_set_states(ctx, ch_lane, IG_A11Y_STATE_HIDDEN, true);
    }
    ig_builder_push(ctx, ch_lane);
    rt->crosshair = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_px(1.5f), .h = ig_pct(100.0f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_ACCENT_FG, .opacity = 0.75f },
    });
    ig_node_set_pointer_events(ctx, rt->crosshair, IG_PE_NONE);
    ig_node_set_display(ctx, rt->crosshair, IG_DISPLAY_NONE);
    ig_builder_pop(ctx);

    /* Floating hover readout pill inside plot top-left */
    rt->tooltip = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_y = IG_CENTER,
            .pad = ig_pad_xy_rem(0.50f, 0.25f), .max_w = ig_pct(95.0f),
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f, .elev = IG_ELEV_2, .z_index = 6,
        },
    });
    {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, rt->tooltip, &tidx)) {
            ctx->nodes.layout_hot[tidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, tidx);
            if (lx) { lx->inset_x = ig_rem(0.40f); lx->inset_y = ig_rem(0.35f); }
        }
        ig_node_set_pointer_events(ctx, rt->tooltip, IG_PE_NONE);
        ig_node_set_display(ctx, rt->tooltip, IG_DISPLAY_NONE);
    }
    ig_builder_push(ctx, rt->tooltip);
    rt->tooltip_txt = ig_build_text(ctx, "", &(ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });
    ig_builder_pop(ctx);

    ig_builder_pop(ctx); /* plot */
    ig_builder_pop(ctx); /* body */

    /* Bottom X-axis labels (thin gracefully to <= 6 labels so 310px viewports never collide) */
    if (rt->x_label_count > 0u) {
        ig_node_t xrow = ig_build_row(ctx, &(ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .pad = ig_pad_trbl_rem(0.0f, 0.0f, 0.0f, 3.8f),
            .gap = ig_rem(0.25f), .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, xrow);
        uint32_t max_show = rt->x_label_count < 6u ? rt->x_label_count : 6u;
        for (uint32_t k = 0u; k < max_show; k++) {
            uint32_t xi = (max_show > 1u)
                        ? (uint32_t)((k * (rt->x_label_count - 1u)) / (max_show - 1u))
                        : 0u;
            ig_build_text(ctx, rt->x_labels[xi] ? rt->x_labels[xi] : "", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
        }
        ig_builder_pop(ctx);
    }

    ig_builder_pop(ctx); /* root */

    ig_node_on(ctx, rt->plot, IG_EV_POINTER_MOVE,  false, w4_ch_plot_move,  rt);
    ig_node_on(ctx, rt->plot, IG_EV_POINTER_LEAVE, false, w4_ch_plot_leave, rt);
    ig_node_on(ctx, rt->plot, IG_EV_FOCUS,         false, w4_ch_plot_focus, rt);
    ig_node_on(ctx, rt->plot, IG_EV_BLUR,          false, w4_ch_plot_blur,  rt);
    ig_node_on(ctx, rt->plot, IG_EV_KEY_DOWN,      false, w4_ch_plot_key,   rt);
    ig_on_cleanup(ctx, w4_ch_free, rt);
    ig_effect_create(ctx, w4_ch_sync, rt);

    ctx->build_last = root;
    return root;
}
