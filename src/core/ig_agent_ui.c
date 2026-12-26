#include "ig_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 1. IG_TOOL_STEP ==================== */

typedef struct {
    ig_sig_t  state_sig;
    ig_sig_t  code_sig;
    ig_sig_t  expanded_sig;
    ig_sig_t  streaming_sig;
    ig_lang_t lang;
    char      code_title[96];
    char      a11y_code[112];
    ig_node_t code_scroll;
} ag_step_ui_rt_t;

static void ag_step_ui_icon_for_state(int32_t s, ig_icon_t *out_ic, ig_color_tok_t *out_fg) {
    switch ((ig_agent_step_state_t)s) {
        case IG_AGENT_STEP_DONE:
            *out_ic = IG_ICON_CHECK;   *out_fg = IG_TOK_SUCCESS_FG; break;
        case IG_AGENT_STEP_WARN:
            *out_ic = IG_ICON_WARNING; *out_fg = IG_TOK_WARNING_FG; break;
        case IG_AGENT_STEP_ERROR:
            *out_ic = IG_ICON_ERROR;   *out_fg = IG_TOK_DANGER_FG;  break;
        case IG_AGENT_STEP_ACTIVE:
        default:
            *out_ic = IG_ICON_ZAP;     *out_fg = IG_TOK_ACCENT_FG;  break;
    }
}

static void ag_step_mount_status_icon(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ag_step_ui_rt_t *rt = (ag_step_ui_rt_t *)ud;
    if (!rt) return;
    int32_t s = ig_sig_get_i32(ctx, rt->state_sig);
    ig_icon_t ic = IG_ICON_ZAP;
    ig_color_tok_t fg = IG_TOK_ACCENT_FG;
    ag_step_ui_icon_for_state(s, &ic, &fg);
    IG_MOUNT(ctx, parent) {
        IG_ICON(ic, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = fg });
    }
}

static void ag_step_mount_chevron(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ag_step_ui_rt_t *rt = (ag_step_ui_rt_t *)ud;
    if (!rt) return;
    bool open = ig_sig_get_bool(ctx, rt->expanded_sig);
    IG_MOUNT(ctx, parent) {
        IG_ICON(open ? IG_ICON_CHEVRON_DOWN : IG_ICON_CHEVRON_RIGHT,
                &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG });
    }
}

static void ag_step_toggle_cb(ig_ev_t *ev, void *ud) {
    ag_step_ui_rt_t *rt = (ag_step_ui_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || ig_sig_is_null(rt->expanded_sig)) return;
    bool cur = ig_sig_get_bool(ev->ctx, rt->expanded_sig);
    ig_sig_set_bool(ev->ctx, rt->expanded_sig, !cur);
}

static void ag_step_key_cb(ig_ev_t *ev, void *ud) {
    if (!ev) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        ag_step_toggle_cb(ev, ud);
        ev->prevent_default = true;
    }
}

static void ag_step_on_code_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node; (void)rect;
    ag_step_ui_rt_t *rt = (ag_step_ui_rt_t *)ud;
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->code_scroll)) return;
    const ig_layout_out_t *ro = ig_node_get_rect_out(ctx, rt->code_scroll);
    if (!ro) return;
    float max_y = (ro->content_h > ro->rect.h) ? (ro->content_h - ro->rect.h) : 0.0f;
    if (fabsf(ro->scroll_y - max_y) > 0.5f) {
        ig_node_set_scroll(ctx, rt->code_scroll, 0.0f, max_y);
    }
}

static void ag_step_mount_code_live(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ag_step_ui_rt_t *rt = (ag_step_ui_rt_t *)ud;
    if (!rt) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.60f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_REGION,
            .a11y_label = rt->a11y_code,
        }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                .align_y = IG_CENTER, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.70f, 0.35f) }) {
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f) } }) {
                    IG_TEXT(rt->code_title[0] ? rt->code_title : "code", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                    });
                }
                IG_TEXT("Streaming", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .no_shrink = true,
                });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.65f },
            }) {}
            ig_node_t sc = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .max_h = ig_rem(14.0f),
                            .pad = ig_pad_xy_rem(0.65f, 0.55f),
                            .scroll_y = true, .auto_gutter = true, .clip_overflow = true },
            });
            if (!ig_node_is_null(sc)) {
                rt->code_scroll = sc;
                IG_INTO(sc) {
                    ig_node_t ct = IG_TEXT_BIND(rt->code_sig, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY,
                        .monospace = true, .wrap = true,
                    });
                    if (!ig_node_is_null(ct)) {
                        ig_node_on_layout(ctx, ct, ag_step_on_code_layout, rt);
                    }
                }
            }
        }
    }
}

static void ag_step_mount_code_final(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ag_step_ui_rt_t *rt = (ag_step_ui_rt_t *)ud;
    if (!rt) return;
    const char *src = ig_sig_get_str(ctx, rt->code_sig);
    if (!src || !src[0]) return;
    IG_MOUNT(ctx, parent) {
        ig_build_code_block_spec(ctx, &(ig_code_block_t){
            .title           = rt->code_title[0] ? rt->code_title : "code",
            .code            = src,
            .lang            = rt->lang,
            .a11y_label      = rt->a11y_code,
            .copy_button     = true,
            .show_copy_toast = true,
        });
    }
}

static void ag_step_mount_drawer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ag_step_ui_rt_t *rt = (ag_step_ui_rt_t *)ud;
    if (!rt) return;
    IG_MOUNT(ctx, parent) {
        if (!ig_sig_is_null(rt->streaming_sig)) {
            ig_node_t sw = IG_SHOW(rt->streaming_sig, ag_step_mount_code_live,
                                   ag_step_mount_code_final, rt);
            if (!ig_node_is_null(sw)) {
                ig_layout_in_t li = *ig_node_get_layout(ctx, sw);
                li.width = ig_pct(100.0f);
                ig_node_set_layout(ctx, sw, &li);
            }
        } else {
            ag_step_mount_code_final(ctx, parent, rt);
        }
    }
}

ig_node_t ig_build_tool_step(ig_ctx_t *ctx, const ig_tool_step_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    ag_step_ui_rt_t *rt = (ag_step_ui_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ag_step_ui_rt_t));
    if (!rt) return IG_NODE_NULL;

    bool has_code = (spec && ((spec->code && spec->code[0]) || !ig_sig_is_null(spec->code_sig)));
    rt->state_sig = (spec && !ig_sig_is_null(spec->state_sig))
                  ? spec->state_sig
                  : ig_sig_i32(ctx, (int32_t)(spec ? spec->state : IG_AGENT_STEP_ACTIVE));
    rt->lang = (spec && spec->lang != IG_LANG_NONE) ? spec->lang : IG_LANG_C11;

    if (has_code) {
        rt->code_sig = !ig_sig_is_null(spec->code_sig)
                     ? spec->code_sig
                     : ig_sig_str(ctx, spec->code ? spec->code : "");
        rt->expanded_sig = !ig_sig_is_null(spec->expanded_sig)
                         ? spec->expanded_sig
                         : ig_sig_bool(ctx, spec->expanded);
        rt->streaming_sig = spec->streaming_sig;
        snprintf(rt->code_title, sizeof(rt->code_title), "%s",
                 (spec->code_title && spec->code_title[0]) ? spec->code_title : "code");
        snprintf(rt->a11y_code, sizeof(rt->a11y_code), "Code output for %.80s", rt->code_title);
    }

    ig_node_t root = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .min_w = ig_px(0.0f),
                    .gap = ig_rem(0.25f) },
    });
    if (ig_node_is_null(root)) return root;

    ig_builder_push(ctx, root);

    const char *lbl_init = (spec && !ig_sig_is_null(spec->label_sig))
                         ? ig_sig_get_str(ctx, spec->label_sig)
                         : ((spec && spec->label) ? spec->label : "Tool step");
    char row_a11y[128];
    if (spec && spec->a11y_label && spec->a11y_label[0]) {
        snprintf(row_a11y, sizeof(row_a11y), "%s", spec->a11y_label);
    } else if (has_code) {
        snprintf(row_a11y, sizeof(row_a11y), "Toggle code for %.96s",
                 (lbl_init && lbl_init[0]) ? lbl_init : rt->code_title);
    } else {
        snprintf(row_a11y, sizeof(row_a11y), "%s", (lbl_init && lbl_init[0]) ? lbl_init : "Tool step");
    }

    ig_node_t row = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir     = IG_DIR_ROW,
            .align_x = IG_SPACE_BETWEEN,
            .align_y = IG_CENTER,
            .wrap    = true,
            .w       = ig_pct(100.0f),
            .min_w   = ig_px(0.0f),
            .min_h   = ig_rem(has_code ? 2.05f : 1.75f),
            .gap     = ig_rem(0.40f),
            .pad     = ig_pad_xy_rem(0.55f, has_code ? 0.30f : 0.24f),
        },
        .style = {
            .bg_tok     = IG_TOK_SURFACE_ELEVATED,
            .radius_rem = has_code ? 0.45f : 0.40f,
            .inner_rim  = 0.12f,
        },
        .role       = has_code ? IG_A11Y_ROLE_BUTTON : IG_A11Y_ROLE_STATUS,
        .a11y_label = row_a11y,
    });
    if (!ig_node_is_null(row)) {
        if (has_code) {
            ig_style_t rsty = *ig_node_get_style(ctx, row);
            rsty.cursor = IG_CURSOR_POINTER;
            ig_node_set_style(ctx, row, &rsty);
            ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, true);
            ig_node_on(ctx, row, IG_EV_CLICK,    false, ag_step_toggle_cb, rt);
            ig_node_on(ctx, row, IG_EV_KEY_DOWN, false, ag_step_key_cb,    rt);
        }
        ig_builder_push(ctx, row);

        /* Left cluster: chevron (if code) + status icon + ellipsizing label */
        ig_node_t left = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.35f),
                        .w = ig_grow(1.0f), .min_w = ig_px(0.0f), .clip_overflow = true },
        });
        if (!ig_node_is_null(left)) {
            ig_layout_in_t lli = *ig_node_get_layout(ctx, left);
            lli.flex_basis = ig_pct(54.0f);
            ig_node_set_layout(ctx, left, &lli);
        }
        ig_builder_push(ctx, left);
        if (has_code) {
            (void)ig_reactive_slot(ctx, left, rt->expanded_sig, ag_step_mount_chevron, rt);
        }
        (void)ig_reactive_slot(ctx, left, rt->state_sig, ag_step_mount_status_icon, rt);

        ig_node_t lwrap = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f), .clip_overflow = true },
        });
        ig_builder_push(ctx, lwrap);
        if (spec && !ig_sig_is_null(spec->label_sig)) {
            ig_build_text_bind(ctx, spec->label_sig, &(ig_text_t){
                .role      = IG_TYPE_SMALL,
                .fg_tok    = has_code ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                .monospace = has_code,
                .overflow  = IG_TEXT_ELLIPSIS,
            });
        } else {
            ig_build_text(ctx, (spec && spec->label) ? spec->label : "", &(ig_text_t){
                .role      = IG_TYPE_SMALL,
                .fg_tok    = has_code ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                .monospace = has_code,
                .overflow  = IG_TEXT_ELLIPSIS,
            });
        }
        ig_builder_pop(ctx); /* lwrap */
        ig_builder_pop(ctx); /* left */

        /* Right metric readout */
        bool has_metric = (spec && (!ig_sig_is_null(spec->metric_sig) ||
                                    (spec->metric && spec->metric[0])));
        if (has_metric) {
            ig_node_t mbox = ig_build_box(ctx, &(ig_box_t){
                .layout = { .no_shrink = true, .max_w = ig_pct(42.0f), .clip_overflow = true },
            });
            ig_builder_push(ctx, mbox);
            if (!ig_sig_is_null(spec->metric_sig)) {
                ig_build_text_bind(ctx, spec->metric_sig, &(ig_text_t){
                    .role      = IG_TYPE_SMALL,
                    .fg_tok    = has_code ? IG_TOK_ACCENT_FG : IG_TOK_FG_TERTIARY,
                    .monospace = true,
                    .overflow  = IG_TEXT_ELLIPSIS,
                    .align     = IG_TEXT_RIGHT,
                });
            } else {
                ig_build_text(ctx, spec->metric, &(ig_text_t){
                    .role      = IG_TYPE_SMALL,
                    .fg_tok    = has_code ? IG_TOK_ACCENT_FG : IG_TOK_FG_TERTIARY,
                    .monospace = true,
                    .overflow  = IG_TEXT_ELLIPSIS,
                    .align     = IG_TEXT_RIGHT,
                });
            }
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx); /* row */
    }

    if (has_code) {
        ig_node_t drw = ig_show(ctx, root, rt->expanded_sig, ag_step_mount_drawer, NULL, rt);
        if (!ig_node_is_null(drw)) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, drw);
            li.width = ig_pct(100.0f);
            ig_node_set_layout(ctx, drw, &li);
        }
    }

    ig_builder_pop(ctx); /* root */
    ctx->build_last = root;
    return root;
}

/* ==================== 2. IG_CHAT_THREAD ==================== */

typedef struct {
    ig_ctx_t    *ctx;
    ig_agent_t  *agent;
    ig_node_t    scroll_box;
    ig_node_t    content_box;
    bool         pin_enabled;
    bool         pinned;
    bool         autoscrolling;
    uint32_t     last_turns;
    char         assistant_label[64];
    ig_icon_t    assistant_icon;
    char         empty_title[96];
    char         empty_desc[256];
    const char *const *chips;
    uint32_t     chip_count;
    void       (*on_chip_click)(ig_ctx_t *ctx, uint32_t chip_idx, const char *label, void *ud);
    ig_mount_fn  mount_empty;
    void        *ud;
    ig_lang_t    code_lang;
} ag_thread_rt_t;

typedef struct {
    ag_thread_rt_t *rt;
    uint32_t        idx;
} ag_chip_ud_t;

static void ag_thread_snap_bottom(ag_thread_rt_t *rt) {
    if (!rt || !rt->ctx || !rt->pin_enabled || !rt->pinned) return;
    if (!ig_node_is_alive(rt->ctx, rt->scroll_box)) return;
    const ig_layout_out_t *ro = ig_node_get_rect_out(rt->ctx, rt->scroll_box);
    if (!ro) return;
    float max_y = (ro->content_h > ro->rect.h) ? (ro->content_h - ro->rect.h) : 0.0f;
    if (fabsf(ro->scroll_y - max_y) <= 0.5f) return;
    rt->autoscrolling = true;
    ig_node_set_scroll(rt->ctx, rt->scroll_box, 0.0f, max_y);
    rt->autoscrolling = false;
}

static void ag_thread_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)ctx; (void)node; (void)rect;
    ag_thread_snap_bottom((ag_thread_rt_t *)ud);
}

static void ag_thread_on_scroll(ig_ev_t *ev, void *ud) {
    ag_thread_rt_t *rt = (ag_thread_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->pin_enabled || rt->autoscrolling) return;
    if (!ig_node_is_alive(ev->ctx, rt->scroll_box)) return;
    if (ev->dy < -0.5f) {
        rt->pinned = false;
        return;
    }
    const ig_layout_out_t *ro = ig_node_get_rect_out(ev->ctx, rt->scroll_box);
    if (!ro) return;
    float max_y = ro->content_h - ro->rect.h;
    rt->pinned = (max_y <= 0.0f) || (ro->scroll_y >= max_y - 16.0f);
}

static void ag_thread_on_chip_click(ig_ev_t *ev, void *ud) {
    ag_chip_ud_t *cu = (ag_chip_ud_t *)ud;
    if (!ev || !ev->ctx || !cu || !cu->rt || !cu->rt->on_chip_click) return;
    if (cu->idx >= cu->rt->chip_count) return;
    cu->rt->on_chip_click(ev->ctx, cu->idx, cu->rt->chips[cu->idx], cu->rt->ud);
}

static void ag_thread_mount_empty(ig_ctx_t *ctx, ig_node_t parent, ag_thread_rt_t *rt) {
    if (rt->mount_empty) {
        rt->mount_empty(ctx, parent, rt->ud);
        return;
    }
    if (!rt->empty_title[0] && !rt->empty_desc[0] && rt->chip_count == 0u) return;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.60f),
                            .pad = ig_pad_xy_rem(0.25f, 0.50f) }) {
            if (rt->empty_title[0]) {
                IG_TEXT(rt->empty_title, &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
            }
            if (rt->empty_desc[0]) {
                IG_TEXT(rt->empty_desc, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
            }
            if (rt->chips && rt->chip_count > 0u) {
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.38f), .wrap = true }) {
                    for (uint32_t i = 0u; i < rt->chip_count; i++) {
                        ag_chip_ud_t *cu = (ag_chip_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*cu));
                        if (cu) { cu->rt = rt; cu->idx = i; }
                        IG_BUTTON(&(ig_btn_t){
                            .label    = rt->chips[i],
                            .variant  = IG_BTN_SURFACE,
                            .on_click = ag_thread_on_chip_click,
                            .ud       = cu,
                        });
                    }
                }
            }
        }
    }
}

static void ag_thread_mount_turns(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ag_thread_rt_t *rt = (ag_thread_rt_t *)ud;
    if (!rt || !rt->agent) return;
    uint32_t count = ig_agent_turn_count(rt->agent);

    if (count > rt->last_turns && count > 0u) {
        ig_agent_turn_info_t newest;
        if (ig_agent_turn_info(rt->agent, count - 1u, &newest) && newest.role == IG_AGENT_USER) {
            rt->pinned = true;
        }
    }
    rt->last_turns = count;

    if (count == 0u) {
        ag_thread_mount_empty(ctx, parent, rt);
        return;
    }

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                        .min_w = ig_px(0.0f), .gap = ig_rem(0.75f) } }) {
            for (uint32_t ti = 0u; ti < count; ti++) {
                ig_agent_turn_info_t t;
                if (!ig_agent_turn_info(rt->agent, ti, &t)) continue;

                if (t.role == IG_AGENT_USER) {
                    IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_END }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .max_w = ig_pct(88.0f),
                                        .pad = ig_pad_xy_rem(0.75f, 0.55f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED,
                                        .radius_rem = 0.75f, .inner_rim = 0.12f },
                        }) {
                            IG_TEXT_BIND(t.text_sig, &(ig_text_t){
                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                        }
                    }
                } else if (t.role == IG_AGENT_SYSTEM) {
                    IG_TEXT_BIND(t.text_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                    });
                } else {
                    IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                                    .min_w = ig_px(0.0f), .gap = ig_rem(0.42f) } }) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER }) {
                            IG_ICON(rt->assistant_icon, &(ig_icon_spec_t){
                                .size_rem = 0.80f, .fg_tok = IG_TOK_ACCENT_FG,
                            });
                            IG_TEXT(rt->assistant_label, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                            });
                        }
                        IG_TEXT_BIND(t.text_sig, &(ig_text_t){
                            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                        if (t.step_count > 0u) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                            .min_w = ig_px(0.0f), .gap = ig_rem(0.28f),
                                            .pad = ig_pad_trbl_rem(0.08f, 0.0f, 0.0f, 0.55f) },
                            }) {
                                for (uint32_t si = 0u; si < t.step_count; si++) {
                                    ig_agent_step_info_t st;
                                    if (!ig_agent_step_info(rt->agent, ti, si, &st)) continue;
                                    char a11y[128];
                                    const char *sl = ig_sig_get_str(ctx, st.label_sig);
                                    snprintf(a11y, sizeof(a11y), "%s %.72s (%u.%u)",
                                             st.has_code ? "Toggle code" : "Tool step",
                                             (sl && sl[0]) ? sl : "step",
                                             (unsigned)(ti + 1u), (unsigned)(si + 1u));
                                    ig_lang_t step_lang = rt->code_lang;
                                    if (st.code_title &&
                                        (strcmp(st.code_title, "json") == 0 ||
                                         strstr(st.code_title, ".json") != NULL)) {
                                        step_lang = IG_LANG_JSON;
                                    }
                                    IG_TOOL_STEP(&(ig_tool_step_t){
                                        .state_sig     = st.state_sig,
                                        .label_sig     = st.label_sig,
                                        .metric_sig    = st.metric_sig,
                                        .code_title    = st.code_title,
                                        .code_sig      = st.has_code ? st.code_sig : IG_SIG_NULL,
                                        .expanded_sig  = st.has_code ? st.expanded_sig : IG_SIG_NULL,
                                        .streaming_sig = st.has_code ? st.streaming_sig : IG_SIG_NULL,
                                        .lang          = step_lang,
                                        .a11y_label    = a11y,
                                    });
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

ig_node_t ig_build_chat_thread(ig_ctx_t *ctx, const ig_chat_thread_t *spec) {
    if (!ctx || !spec || !spec->agent) return IG_NODE_NULL;

    ag_thread_rt_t *rt = (ag_thread_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ag_thread_rt_t));
    if (!rt) return IG_NODE_NULL;

    rt->ctx            = ctx;
    rt->agent          = spec->agent;
    rt->pin_enabled    = !spec->no_pin_bottom;
    rt->pinned         = rt->pin_enabled;
    rt->assistant_icon = (spec->assistant_icon != IG_ICON_NONE) ? spec->assistant_icon : IG_ICON_SPARKLES;
    rt->chips          = spec->chips;
    rt->chip_count     = spec->chip_count;
    rt->on_chip_click  = spec->on_chip_click;
    rt->mount_empty    = spec->mount_empty;
    rt->ud             = spec->ud;
    rt->code_lang      = (spec->code_lang != IG_LANG_NONE) ? spec->code_lang : IG_LANG_C11;

    snprintf(rt->assistant_label, sizeof(rt->assistant_label), "%s",
             (spec->assistant_label && spec->assistant_label[0]) ? spec->assistant_label : "Agent");
    if (spec->empty_title) snprintf(rt->empty_title, sizeof(rt->empty_title), "%s", spec->empty_title);
    if (spec->empty_desc)  snprintf(rt->empty_desc, sizeof(rt->empty_desc), "%s", spec->empty_desc);

    ig_len_t w = (ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f);
    ig_len_t h = (ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h : ig_grow(1.0f);

    ig_node_t sc = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir           = IG_DIR_COL,
            .w             = w,
            .h             = h,
            .min_w         = ig_px(0.0f),
            .min_h         = ig_px(0.0f),
            .pad           = ig_pad_xy_rem(0.65f, 0.65f),
            .scroll_y      = true,
            .auto_gutter   = true,
            .clip_overflow = true,
        },
        .role       = IG_A11Y_ROLE_REGION,
        .a11y_label = (spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : "Chat conversation",
    });
    if (ig_node_is_null(sc)) return sc;
    rt->scroll_box = sc;

    ig_builder_push(ctx, sc);
    ig_node_t content = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .min_w = ig_px(0.0f) },
    });
    rt->content_box = content;
    if (!ig_node_is_null(content)) {
        (void)ig_reactive_slot(ctx, content, ig_agent_turns_rev_sig(spec->agent),
                               ag_thread_mount_turns, rt);
        ig_node_on_layout(ctx, content, ag_thread_on_layout, rt);
    }
    ig_builder_pop(ctx);

    ig_node_on_layout(ctx, sc, ag_thread_on_layout, rt);
    ig_node_on(ctx, sc, IG_EV_SCROLL, false, ag_thread_on_scroll, rt);

    ctx->build_last = sc;
    return sc;
}

/* ==================== 3. IG_CHAT_COMPOSER ==================== */

typedef struct {
    ig_agent_t *agent;
    ig_doc_t    doc;
    ig_sig_t    busy_sig;
    void      (*on_send)(ig_ctx_t *ctx, const char *text, void *ud);
    void      (*on_cancel)(ig_ctx_t *ctx, void *ud);
    void       *ud;
} ag_composer_rt_t;

static int32_t ag_composer_btn_tone(ig_ctx_t *ctx, void *ud) {
    ag_composer_rt_t *rt = (ag_composer_rt_t *)ud;
    bool busy = (rt && !ig_sig_is_null(rt->busy_sig)) ? ig_sig_get_bool(ctx, rt->busy_sig) : false;
    return (int32_t)(busy ? IG_TONE_DANGER : IG_TONE_ACCENT);
}

static int32_t ag_composer_btn_icon(ig_ctx_t *ctx, void *ud) {
    ag_composer_rt_t *rt = (ag_composer_rt_t *)ud;
    bool busy = (rt && !ig_sig_is_null(rt->busy_sig)) ? ig_sig_get_bool(ctx, rt->busy_sig) : false;
    return (int32_t)(busy ? IG_ICON_CLOSE : IG_ICON_ARROW_RIGHT);
}

static void ag_composer_trigger_send(ig_ctx_t *ctx, ag_composer_rt_t *rt) {
    if (!ctx || !rt || !ig_doc_is_alive(ctx, rt->doc)) return;
    ig_str_buf_t buf;
    ig_str_buf_init(&buf, ctx->alloc);
    if (!ig_doc_get_text(ctx, rt->doc, &buf)) {
        ig_str_buf_free(&buf);
        return;
    }
    const char *s = ig_str_buf_cstr(&buf);
    size_t len = buf.len;
    size_t a = 0u;
    while (a < len && isspace((unsigned char)s[a])) a++;
    size_t b = len;
    while (b > a && isspace((unsigned char)s[b - 1u])) b--;
    if (b <= a) {
        ig_str_buf_free(&buf);
        return;
    }
    ig_str_buf_t trimmed;
    ig_str_buf_init(&trimmed, ctx->alloc);
    ig_str_buf_set(&trimmed, s + a, b - a);
    ig_str_buf_free(&buf);

    ig_doc_set_text(ctx, rt->doc, "", 0u);
    ig_doc_set_cursor(ctx, rt->doc, 0u, false);

    if (rt->on_send) {
        rt->on_send(ctx, ig_str_buf_cstr(&trimmed), rt->ud);
    } else if (rt->agent) {
        (void)ig_agent_send(ctx, rt->agent, ig_str_buf_cstr(&trimmed), NULL);
    }
    ig_str_buf_free(&trimmed);
}

static void ag_composer_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc;
    ag_composer_rt_t *rt = (ag_composer_rt_t *)ud;
    if (!ctx || !rt) return;
    if (!ig_sig_is_null(rt->busy_sig) && ig_sig_get_bool(ctx, rt->busy_sig)) return;
    ag_composer_trigger_send(ctx, rt);
}

static void ag_composer_on_btn_click(ig_ev_t *ev, void *ud) {
    ag_composer_rt_t *rt = (ag_composer_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    bool busy = !ig_sig_is_null(rt->busy_sig) && ig_sig_get_bool(ev->ctx, rt->busy_sig);
    if (busy) {
        if (rt->on_cancel)      rt->on_cancel(ev->ctx, rt->ud);
        else if (rt->agent)     ig_agent_cancel(ev->ctx, rt->agent);
        return;
    }
    ag_composer_trigger_send(ev->ctx, rt);
}

ig_node_t ig_build_chat_composer(ig_ctx_t *ctx, const ig_chat_composer_t *spec) {
    if (!ctx) return IG_NODE_NULL;
    ag_composer_rt_t *rt = (ag_composer_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ag_composer_rt_t));
    if (!rt) return IG_NODE_NULL;

    rt->agent     = spec ? spec->agent : NULL;
    rt->on_send   = spec ? spec->on_send : NULL;
    rt->on_cancel = spec ? spec->on_cancel : NULL;
    rt->ud        = spec ? spec->ud : NULL;
    rt->doc       = (spec && !ig_doc_is_null(spec->doc))
                  ? spec->doc
                  : ig_doc_create_in_scope(ctx, "");
    rt->busy_sig  = (spec && !ig_sig_is_null(spec->busy_sig))
                  ? spec->busy_sig
                  : (rt->agent ? ig_agent_busy_sig(rt->agent) : ig_sig_bool(ctx, false));
    ig_sig_t rate_sig = (spec && !ig_sig_is_null(spec->tok_rate_sig))
                      ? spec->tok_rate_sig
                      : (rt->agent ? ig_agent_tok_rate_sig(rt->agent) : IG_SIG_NULL);

    const char *send_lbl = (spec && spec->send_label && spec->send_label[0]) ? spec->send_label : "Send";
    const char *stop_lbl = (spec && spec->stop_label && spec->stop_label[0]) ? spec->stop_label : "Stop";
    const char *ph       = (spec && spec->placeholder && spec->placeholder[0])
                         ? spec->placeholder : "Message the agent...";
    const char *a11y     = (spec && spec->a11y_label && spec->a11y_label[0])
                         ? spec->a11y_label : "Chat prompt composer";

    ig_sig_t btn_lbl_sig  = ig_memo_fmt_bool(ctx, rt->busy_sig, stop_lbl, send_lbl);
    ig_sig_t btn_tone_sig = ig_memo_i32(ctx, ag_composer_btn_tone, rt);
    ig_sig_t btn_icon_sig = ig_memo_i32(ctx, ag_composer_btn_icon, rt);

    ig_node_t outer = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .min_w = ig_px(0.0f),
                    .gap = ig_rem(0.42f), .no_shrink = true },
    });
    if (ig_node_is_null(outer)) return outer;

    ig_builder_push(ctx, outer);

    if (spec && spec->mount_banner_slot) {
        ig_node_t bslot = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .no_shrink = true },
        });
        if (!ig_node_is_null(bslot)) {
            spec->mount_banner_slot(ctx, bslot, spec->ud);
        }
    }

    /* Elevated Stonebreak Core composer card (zero 4-sided borders, fixed-height footer) */
    ig_node_t card = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .min_w = ig_px(0.0f),
                    .gap = ig_rem(0.38f), .pad = ig_pad_rem(0.55f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.60f,
                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
        .role   = IG_A11Y_ROLE_REGION,
        .a11y_label = a11y,
    });
    if (!ig_node_is_null(card)) {
        ig_builder_push(ctx, card);

        ig_build_textarea(ctx, &(ig_textarea_t){
            .doc             = rt->doc,
            .placeholder     = ph,
            .a11y_label      = a11y,
            .min_rows        = (spec && spec->min_rows > 0u) ? spec->min_rows : 2u,
            .max_rows        = (spec && spec->max_rows > 0u) ? spec->max_rows : 5u,
            .disabled        = spec ? spec->disabled : false,
            .submit_on_enter = true,
            .on_submit       = ag_composer_on_submit,
            .ud              = rt,
        });

        /* Min-height wrapping footer row prevents Send <-> Stop vertical jitter while staying
         * zero-overflow on narrow tiles (310px) at 200% WCAG zoom and under --stress-text. */
        ig_node_t footer = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir       = IG_DIR_ROW,
                .w         = ig_pct(100.0f),
                .min_h     = ig_rem(2.35f),
                .min_w     = ig_px(0.0f),
                .align_x   = IG_SPACE_BETWEEN,
                .align_y   = IG_CENTER,
                .wrap      = true,
                .gap       = ig_rem(0.35f),
                .no_shrink = true,
            },
        });
        if (!ig_node_is_null(footer)) {
            ig_builder_push(ctx, footer);

            if (spec && spec->mount_left_slot) {
                ig_node_t lslot = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                .wrap = true, .gap = ig_rem(0.30f), .min_w = ig_px(0.0f),
                                .max_w = ig_pct(100.0f) },
                });
                if (!ig_node_is_null(lslot)) {
                    spec->mount_left_slot(ctx, lslot, spec->ud);
                }
            }

            /* Fixed-box paint-only throughput readout (0 layout passes & 0 height jitter) */
            ig_node_t rwrap = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .w = ig_grow(1.0f), .min_w = ig_px(0.0f),
                            .align_x = IG_END, .align_y = IG_CENTER, .clip_overflow = true },
            });
            ig_builder_push(ctx, rwrap);
            if ((!spec || !spec->hide_tok_rate) && !ig_sig_is_null(rate_sig)) {
                ig_build_text_bind(ctx, rate_sig, &(ig_text_t){
                    .role      = IG_TYPE_SMALL,
                    .fg_tok    = IG_TOK_FG_TERTIARY,
                    .monospace = true,
                    .overflow  = IG_TEXT_ELLIPSIS,
                    .align     = IG_TEXT_RIGHT,
                    .fixed_box = true,
                });
            }
            ig_builder_pop(ctx);

            ig_node_t sbtn = ig_build_button(ctx, &(ig_btn_t){
                .label_sig  = btn_lbl_sig,
                .a11y_label = "Send or stop agent message",
                .icon_sig   = btn_icon_sig,
                .tone_sig   = btn_tone_sig,
                .variant    = IG_BTN_SOLID,
                .disabled   = spec ? spec->disabled : false,
                .on_click   = ag_composer_on_btn_click,
                .ud         = rt,
            });
            if (!ig_node_is_null(sbtn)) {
                ig_layout_in_t li = *ig_node_get_layout(ctx, sbtn);
                li.flex_shrink = 0.0f;
                li.min_w       = ig_rem(5.0f);
                li.max_w       = ig_pct(100.0f);
                li.pad         = ig_pad_xy_rem(0.55f, 0.28f);
                ig_node_set_layout(ctx, sbtn, &li);
            }

            ig_builder_pop(ctx); /* footer */
        }
        ig_builder_pop(ctx); /* card */
    }

    ig_builder_pop(ctx); /* outer */
    ctx->build_last = outer;
    return outer;
}
