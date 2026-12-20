#include "iui_layer3.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Checkbox, Switch & Radio Group ==================== */

bool iui_w_checkbox(iui_ctx_t *ctx, Clay_ElementId id, const char *label,
                    bool *checked, const iui_check_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !checked) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_check_opts_t d = opts ? *opts : (iui_check_opts_t){ 0 };
    if (d.tone == IUI_TONE_DEFAULT) d.tone = IUI_TONE_ACCENT;

    bool hov = !d.disabled && Clay_PointerOver(id);
    bool kact = !d.disabled && ctx->focus && iui_focus_consume_activate(ctx->focus, id.id);
    bool clicked = (hov && ctx->in && ctx->in->ptr_pressed) || kact;
    if (clicked) {
        *checked = !(*checked);
        if (ctx->in) ctx->in->need_redraw = true;
    }
    if (hov && ctx->in) ctx->in->want_cursor = IUI_CURSOR_POINTER;

    float spring_t = iui_use_spring(ctx, id.id ^ 0x43484B31u, *checked ? 1.0f : 0.0f, 340.0f, 28.0f);
    float box_sz = iui_clamp_rem(tok, 16.0f, 1.25f, 26.0f);
    iui_rgba_t row_bg = hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 }; /* iui-lint-ok: transparent idle */
    iui_rgba_t fg_col = d.disabled ? tok->fg_tertiary : tok->fg_primary;
    iui_rgba_t tint = iui_tone_solid(th, tok, d.tone);

    iui_draw_cmd_t *dc = ctx->draw ? iui_draw_pool_alloc(ctx->draw, IUI_DRAW_CHECKBOX) : NULL;
    if (dc) {
        dc->value = spring_t;
        dc->radius = roundf(box_sz * 0.24f);
        dc->tint = tint;
        dc->aux_col = tok->surface_elevated;
        dc->border_col = hov ? tok->border_strong : tok->border_subtle;
        dc->dimmed = d.disabled;
    }

    Clay_ElementId box_id = CLAY_IDI_LOCAL("IuiChkBox", id.id);
    uint16_t pad_x = (uint16_t)tok->space_xs;
    uint16_t pad_y = (uint16_t)tok->space_2xs;

    CLAY(id, {
        .layout = {
            .sizing = { d.grow_x ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(0),
                        CLAY_SIZING_FIT(tok->btn_sm) },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
            .padding = { pad_x, pad_x, pad_y, pad_y },
            .childGap = (uint16_t)tok->space_sm,
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
        },
        .backgroundColor = iui_clay_color(row_bg),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
    }) {
        CLAY(box_id, {
            .layout = { .sizing = { CLAY_SIZING_FIXED(box_sz), CLAY_SIZING_FIXED(box_sz) } },
            .custom = { .customData = dc },
        }) {}
        if (label && label[0]) {
            CLAY_AUTO_ID({
                .layout = {
                    .sizing = { d.grow_x ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .childGap = 1,
                },
            }) {
                Clay_String ls = ctx->arena ? iui_dup(ctx->arena, label) : iui_str(label);
                CLAY_TEXT(ls, CLAY_TEXT_CONFIG({
                    .fontId = IUI_FONT_SEMIBOLD,
                    .fontSize = th->fs_body,
                    .textColor = iui_clay_color(fg_col),
                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                }));
                if (d.sublabel && d.sublabel[0]) {
                    Clay_String ss = ctx->arena ? iui_dup(ctx->arena, d.sublabel) : iui_str(d.sublabel);
                    CLAY_TEXT(ss, CLAY_TEXT_CONFIG({
                        .fontId = IUI_FONT_REGULAR,
                        .fontSize = th->fs_small,
                        .textColor = iui_clay_color(tok->fg_secondary),
                        .wrapMode = CLAY_TEXT_WRAP_WORDS,
                    }));
                }
            }
        }
    }

    if (ctx->focus && !d.disabled) {
        const char *aname = (label && label[0]) ? label : (d.tooltip ? d.tooltip : "Checkbox");
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_CHECKBOX,
                           ctx->scroll_id, ctx->scope, tok->rad_sm, aname);
        iui_focus_set_value(ctx->focus, id.id, *checked ? "checked" : "unchecked");
    }
    if (d.tooltip && d.tooltip[0]) {
        if (hov) iui_tip_set(ctx, d.tooltip, NULL);
        else if (ctx->focus && iui_focus_is_focused_visible(ctx->focus, id.id)) {
            iui_tip_set_focused(ctx, id.id, d.tooltip, NULL);
        }
    }
    return clicked;
}

bool iui_w_switch(iui_ctx_t *ctx, Clay_ElementId id, const char *label,
                  bool *on, const iui_check_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !on) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_check_opts_t d = opts ? *opts : (iui_check_opts_t){ 0 };
    if (d.tone == IUI_TONE_DEFAULT) d.tone = IUI_TONE_ACCENT;

    bool hov = !d.disabled && Clay_PointerOver(id);
    bool kact = !d.disabled && ctx->focus && iui_focus_consume_activate(ctx->focus, id.id);
    bool clicked = (hov && ctx->in && ctx->in->ptr_pressed) || kact;
    if (clicked) {
        *on = !(*on);
        if (ctx->in) ctx->in->need_redraw = true;
    }
    if (hov && ctx->in) ctx->in->want_cursor = IUI_CURSOR_POINTER;

    float spring_t = iui_use_spring(ctx, id.id ^ 0x53575431u, *on ? 1.0f : 0.0f, 360.0f, 29.0f);
    float sw_h = iui_clamp_rem(tok, 18.0f, 1.35f, 28.0f);
    float sw_w = roundf(sw_h * 1.85f);
    iui_rgba_t row_bg = hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 }; /* iui-lint-ok: transparent idle */
    iui_rgba_t fg_col = d.disabled ? tok->fg_tertiary : tok->fg_primary;
    iui_rgba_t tint = iui_tone_solid(th, tok, d.tone);

    iui_draw_cmd_t *dc = ctx->draw ? iui_draw_pool_alloc(ctx->draw, IUI_DRAW_SWITCH) : NULL;
    if (dc) {
        dc->value = spring_t;
        dc->tint = tint;
        dc->aux_col = tok->surface_elevated;
        dc->border_col = tok->border_strong;
    }

    Clay_ElementId trk_id = CLAY_IDI_LOCAL("IuiSwTrk", id.id);
    uint16_t pad_x = (uint16_t)tok->space_sm;
    uint16_t pad_y = (uint16_t)tok->space_xs;

    CLAY(id, {
        .layout = {
            .sizing = { d.grow_x ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(0),
                        CLAY_SIZING_FIT(tok->row_sm) },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
            .padding = { pad_x, pad_x, pad_y, pad_y },
            .childGap = (uint16_t)tok->space_md,
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
        },
        .backgroundColor = iui_clay_color(row_bg),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
    }) {
        if (label && label[0]) {
            CLAY_AUTO_ID({
                .layout = {
                    .sizing = { d.grow_x ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .childGap = 1,
                },
            }) {
                Clay_String ls = ctx->arena ? iui_dup(ctx->arena, label) : iui_str(label);
                CLAY_TEXT(ls, CLAY_TEXT_CONFIG({
                    .fontId = IUI_FONT_SEMIBOLD,
                    .fontSize = th->fs_body,
                    .textColor = iui_clay_color(fg_col),
                    .wrapMode = CLAY_TEXT_WRAP_WORDS,
                }));
                if (d.sublabel && d.sublabel[0]) {
                    Clay_String ss = ctx->arena ? iui_dup(ctx->arena, d.sublabel) : iui_str(d.sublabel);
                    CLAY_TEXT(ss, CLAY_TEXT_CONFIG({
                        .fontId = IUI_FONT_REGULAR,
                        .fontSize = th->fs_small,
                        .textColor = iui_clay_color(tok->fg_secondary),
                        .wrapMode = CLAY_TEXT_WRAP_WORDS,
                    }));
                }
            }
        }
        CLAY(trk_id, {
            .layout = { .sizing = { CLAY_SIZING_FIXED(sw_w), CLAY_SIZING_FIXED(sw_h) } },
            .custom = { .customData = dc },
        }) {}
    }

    if (ctx->focus && !d.disabled) {
        const char *aname = (label && label[0]) ? label : (d.tooltip ? d.tooltip : "Switch");
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_SWITCH,
                           ctx->scroll_id, ctx->scope, tok->rad_sm, aname);
        iui_focus_set_value(ctx->focus, id.id, *on ? "on" : "off");
    }
    if (d.tooltip && d.tooltip[0]) {
        if (hov) iui_tip_set(ctx, d.tooltip, NULL);
        else if (ctx->focus && iui_focus_is_focused_visible(ctx->focus, id.id)) {
            iui_tip_set_focused(ctx, id.id, d.tooltip, NULL);
        }
    }
    return clicked;
}

bool iui_w_radio_group(iui_ctx_t *ctx, Clay_ElementId id,
                       const char *const *labels, uint32_t count,
                       int *selected, const iui_radio_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !labels || count == 0u || !selected) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_radio_opts_t d = opts ? *opts : (iui_radio_opts_t){ 0 };
    if (d.tone == IUI_TONE_DEFAULT) d.tone = IUI_TONE_ACCENT;

    bool changed = false;
    float dot_sz = iui_clamp_rem(tok, 16.0f, 1.25f, 24.0f);
    iui_rgba_t tint = iui_tone_solid(th, tok, d.tone);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0) },
            .layoutDirection = d.horizontal ? CLAY_LEFT_TO_RIGHT : CLAY_TOP_TO_BOTTOM,
            .childGap = (uint16_t)(d.horizontal ? tok->space_md : tok->space_xs),
        },
    }) {
        for (uint32_t i = 0; i < count; i++) {
            Clay_ElementId rid = CLAY_IDI_LOCAL("IuiRadOpt", (id.id * 31u) ^ (i + 1u));
            Clay_ElementId dot_id = CLAY_IDI_LOCAL("IuiRadDot", (id.id * 37u) ^ (i + 1u));
            bool is_sel = (*selected == (int)i);
            bool hov = Clay_PointerOver(rid);
            bool kact = ctx->focus && iui_focus_consume_activate(ctx->focus, rid.id);
            if ((hov && ctx->in && ctx->in->ptr_pressed) || kact) {
                if (*selected != (int)i) {
                    *selected = (int)i;
                    changed = true;
                    if (ctx->in) ctx->in->need_redraw = true;
                }
            }
            if (hov && ctx->in) ctx->in->want_cursor = IUI_CURSOR_POINTER;

            float spring_t = iui_use_spring(ctx, rid.id ^ 0x52414431u, is_sel ? 1.0f : 0.0f, 360.0f, 28.0f);
            iui_draw_cmd_t *dc = ctx->draw ? iui_draw_pool_alloc(ctx->draw, IUI_DRAW_RADIO) : NULL;
            if (dc) {
                dc->value = spring_t;
                dc->tint = tint;
                dc->aux_col = tok->surface_elevated;
                dc->border_col = hov ? tok->border_strong : tok->border_subtle;
            }
            iui_rgba_t row_bg = hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 }; /* iui-lint-ok: transparent idle */
            uint16_t pad_x = (uint16_t)tok->space_xs;
            uint16_t pad_y = (uint16_t)tok->space_2xs;

            CLAY(rid, {
                .layout = {
                    .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(tok->btn_sm) },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                    .padding = { pad_x, pad_x, pad_y, pad_y },
                    .childGap = (uint16_t)tok->space_sm,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
                },
                .backgroundColor = iui_clay_color(row_bg),
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
            }) {
                CLAY(dot_id, {
                    .layout = { .sizing = { CLAY_SIZING_FIXED(dot_sz), CLAY_SIZING_FIXED(dot_sz) } },
                    .custom = { .customData = dc },
                }) {}
                const char *lbl = labels[i] ? labels[i] : "";
                Clay_String ls = ctx->arena ? iui_dup(ctx->arena, lbl) : iui_str(lbl);
                CLAY_TEXT(ls, IUI_TEXT_LINE(is_sel ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR,
                                            th->fs_body, tok->fg_primary));
            }

            if (ctx->focus) {
                char aname[64];
                if (d.group_label && d.group_label[0]) {
                    snprintf(aname, sizeof(aname), "%s: %s", d.group_label, labels[i] ? labels[i] : "");
                } else {
                    snprintf(aname, sizeof(aname), "%s", labels[i] ? labels[i] : "Option");
                }
                iui_focus_register(ctx->focus, rid.id, IUI_ROLE_RADIO,
                                   ctx->scroll_id, ctx->scope, tok->rad_sm, aname);
                iui_focus_set_value(ctx->focus, rid.id, is_sel ? "selected" : "unselected");
            }
        }
    }
    return changed;
}

/* ==================== Resizable Split Panes ==================== */

bool iui_split_solve(iui_ctx_t *ctx, Clay_ElementId handle_id, float *ratio,
                     const iui_split_opts_t *opts,
                     float *out_first_px, float *out_second_px, float *out_handle_px) {
    if (!ctx || !ctx->tok || !ratio || !opts) return false;
    const iui_tokens_t *tok = ctx->tok;
    float min_r = (opts->min_ratio > 0.02f && opts->min_ratio < 0.9f) ? opts->min_ratio : 0.15f;
    float max_r = (opts->max_ratio > min_r && opts->max_ratio <= 0.98f) ? opts->max_ratio : 0.85f;
    float def_r = (opts->default_ratio >= min_r && opts->default_ratio <= max_r) ? opts->default_ratio : 0.35f;
    float handle_px = iui_clamp_rem(tok, 8.0f, 0.65f, 12.0f);
    float avail = opts->avail_span > handle_px + 32.0f ? opts->avail_span : handle_px + 32.0f;
    float usable = avail - handle_px;
    bool changed = false;

    *ratio = iui_clampf(*ratio, min_r, max_r);

    bool hov = Clay_PointerOver(handle_id);
    if (hov && ctx->in) {
        ctx->in->want_cursor = opts->vertical ? IUI_CURSOR_NS_RESIZE : IUI_CURSOR_EW_RESIZE;
    }

    if (hov && ctx->in && ctx->in->ptr_double_clicked) {
        if (fabsf(*ratio - def_r) > 0.001f) {
            *ratio = def_r;
            changed = true;
            if (ctx->in) ctx->in->need_redraw = true;
        }
    } else if (ctx->ui && ctx->in) {
        if (hov && ctx->in->ptr_pressed && ctx->ui->active_drag_id == 0u) {
            ctx->ui->active_drag_id = handle_id.id;
        }
        if (ctx->ui->active_drag_id == handle_id.id && ctx->in->ptr_down) {
            ctx->in->want_cursor = opts->vertical ? IUI_CURSOR_NS_RESIZE : IUI_CURSOR_EW_RESIZE;
            Clay_ElementData ed = Clay_GetElementData(handle_id);
            if (ed.found && usable > 1.0f) {
                /* Compute delta from handle center so nested split panes work seamlessly */
                float cur_center = opts->vertical
                    ? (ed.boundingBox.y + ed.boundingBox.height * 0.5f)
                    : (ed.boundingBox.x + ed.boundingBox.width * 0.5f);
                float ptr_pos = opts->vertical ? ctx->in->ptr_y : ctx->in->ptr_x;
                float delta = ptr_pos - cur_center;
                if (fabsf(delta) >= 0.5f) {
                    float nr = iui_clampf(*ratio + delta / usable, min_r, max_r);
                    if (fabsf(nr - *ratio) > 0.0005f) {
                        *ratio = nr;
                        changed = true;
                        ctx->in->need_redraw = true;
                    }
                }
            }
        }
    }

    if (ctx->focus) {
        int step = opts->vertical
            ? iui_focus_consume_step_y(ctx->focus, handle_id.id)
            : iui_focus_consume_step_x(ctx->focus, handle_id.id);
        if (step != 0) {
            float nr = *ratio;
            if (step <= -900) nr = min_r;
            else if (step >= 900) nr = max_r;
            else nr = iui_clampf(*ratio + (float)step * 0.04f, min_r, max_r);
            if (fabsf(nr - *ratio) > 0.0005f) {
                *ratio = nr;
                changed = true;
                if (ctx->in) ctx->in->need_redraw = true;
            }
        }
    }

    float first_px = floorf(usable * (*ratio));
    float second_px = usable - first_px;
    if (out_first_px) *out_first_px = first_px;
    if (out_second_px) *out_second_px = second_px;
    if (out_handle_px) *out_handle_px = handle_px;
    return changed;
}

void iui_w_split_handle(iui_ctx_t *ctx, Clay_ElementId handle_id,
                        bool vertical, float ratio, const char *label) {
    if (!ctx || !ctx->tok) return;
    const iui_tokens_t *tok = ctx->tok;
    float handle_px = iui_clamp_rem(tok, 8.0f, 0.65f, 12.0f);
    bool dragging = ctx->ui && ctx->ui->active_drag_id == handle_id.id;
    bool hov = Clay_PointerOver(handle_id) || dragging;
    bool kfoc = ctx->focus && iui_focus_is_focused_visible(ctx->focus, handle_id.id);

    float active_t = iui_use_spring(ctx, handle_id.id ^ 0x53504C54u, (hov || kfoc) ? 1.0f : 0.0f, 320.0f, 28.0f);
    iui_rgba_t bar_col = iui_rgba_mix(tok->border_subtle, tok->accent_fg, active_t);
    float bar_thick = 2.0f + active_t * 2.0f; /* iui-lint-ok: analytical splitter bar hairline */

    Clay_Sizing sizing = vertical
        ? (Clay_Sizing){ CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(handle_px) }
        : (Clay_Sizing){ CLAY_SIZING_FIXED(handle_px), CLAY_SIZING_GROW(0) };

    Clay_Sizing pill_sz = vertical
        ? (Clay_Sizing){ CLAY_SIZING_FIXED(iui_rem(tok, 3.0f)), CLAY_SIZING_FIXED(bar_thick) }
        : (Clay_Sizing){ CLAY_SIZING_FIXED(bar_thick), CLAY_SIZING_FIXED(iui_rem(tok, 3.0f)) };

    CLAY(handle_id, {
        .layout = {
            .sizing = sizing,
            .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER },
        },
        .backgroundColor = iui_clay_color(hov ? iui_rgba_a(tok->surface_hover, 0.55f) : (iui_rgba_t){ 0, 0, 0, 0 }), /* iui-lint-ok: idle transparent */
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
    }) {
        CLAY_AUTO_ID({
            .layout = { .sizing = pill_sz },
            .backgroundColor = iui_clay_color(bar_col),
            .cornerRadius = CLAY_CORNER_RADIUS(bar_thick * 0.5f),
        }) {}
    }

    if (ctx->focus) {
        char val[32];
        snprintf(val, sizeof(val), "%d%%", (int)roundf(ratio * 100.0f));
        iui_focus_register(ctx->focus, handle_id.id, IUI_ROLE_SPLITTER,
                           ctx->scroll_id, ctx->scope, tok->rad_sm,
                           (label && label[0]) ? label : (vertical ? "Vertical splitter" : "Horizontal splitter"));
        iui_focus_set_value(ctx->focus, handle_id.id, val);
    }
}

/* ==================== Virtualized List ==================== */

iui_vlist_slice_t iui_vlist_compute(Clay_ElementId scroll_id, uint32_t total_count,
                                    float row_h, float viewport_h, uint32_t overscan) {
    iui_vlist_slice_t sl = { 0 };
    if (row_h < 1.0f) row_h = 28.0f;
    sl.row_h = row_h;
    if (total_count == 0u) return sl;

    Clay_ScrollContainerData scd = Clay_GetScrollContainerData(scroll_id);
    float scroll_y = (scd.found && scd.scrollPosition) ? -scd.scrollPosition->y : 0.0f;
    if (scroll_y < 0.0f) scroll_y = 0.0f;
    float vh = (scd.found && scd.scrollContainerDimensions.height > 1.0f)
        ? scd.scrollContainerDimensions.height
        : (viewport_h > 1.0f ? viewport_h : row_h * 12.0f);

    uint32_t first = (uint32_t)floorf(scroll_y / row_h);
    uint32_t vis = (uint32_t)ceilf(vh / row_h) + 2u;
    first = (first > overscan) ? (first - overscan) : 0u;
    uint32_t last = first + vis + overscan * 2u;
    if (first > total_count) first = total_count;
    if (last > total_count) last = total_count;

    sl.first_idx = first;
    sl.last_idx = last;
    sl.top_pad_px = (float)first * row_h;
    sl.bot_pad_px = (float)(total_count - last) * row_h;
    return sl;
}

void iui_vlist_spacer(Clay_ElementId id, float height_px) {
    if (height_px <= 0.5f) return;
    CLAY(id, {
        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(height_px) } },
    }) {}
}

/* ==================== Collapsible Virtualized Tree View ==================== */

static bool tree_node_visible(const iui_tree_node_t *nodes, uint32_t count, int32_t idx) {
    int32_t cur = idx;
    int guard = 0;
    while (cur >= 0 && (uint32_t)cur < count && guard++ < 32) {
        int32_t p = nodes[cur].parent_idx;
        if (p < 0 || (uint32_t)p >= count) return true;
        if (!nodes[p].expanded) return false;
        cur = p;
    }
    return true;
}

bool iui_w_tree(iui_ctx_t *ctx, Clay_ElementId id,
                iui_tree_node_t *nodes, uint32_t count,
                int32_t *selected_idx, const iui_tree_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !nodes || count == 0u) return false;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_tree_opts_t d = opts ? *opts : (iui_tree_opts_t){ 0 };

    /* Flatten visible indices (fixed-capacity zero-heap stack buffer up to 2048 nodes) */
    uint32_t vis_idx[2048];
    uint32_t vis_count = 0u;
    for (uint32_t i = 0; i < count && vis_count < 2048u; i++) {
        if (tree_node_visible(nodes, count, (int32_t)i)) {
            vis_idx[vis_count++] = i;
        }
    }

    float row_h = tok->row_sm;
    float vh = d.viewport_h > row_h ? d.viewport_h : iui_rem(tok, 16.0f);
    float avail_w = d.avail_w > iui_rem(tok, 6.0f) ? d.avail_w : iui_rem(tok, 18.0f);
    iui_vlist_slice_t sl = iui_vlist_compute(id, vis_count, row_h, vh, 3u);

    uint32_t prev_scroll = ctx->scroll_id;
    bool sel_changed = false;
    uint16_t gutter = (uint16_t)tok->gutter_sb;
    float indent_step = iui_rem(tok, 1.05f);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(vh) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .padding = { 0, gutter, 0, 0 },
            .childGap = 0,
        },
        .clip = { .horizontal = true, .vertical = true, .childOffset = Clay_GetScrollOffset() },
    }) {
        ctx->scroll_id = id.id;
        iui_vlist_spacer(CLAY_IDI_LOCAL("IuiTreeTop", id.id), sl.top_pad_px);

        for (uint32_t vi = sl.first_idx; vi < sl.last_idx; vi++) {
            uint32_t ni = vis_idx[vi];
            iui_tree_node_t *nd = &nodes[ni];
            Clay_ElementId rid = CLAY_IDI_LOCAL("IuiTreeRow", (id.id * 31u) ^ (nd->id ? nd->id : (ni + 1u)));
            bool is_sel = selected_idx && (*selected_idx == (int32_t)ni);
            bool hov = Clay_PointerOver(rid);
            bool kact = ctx->focus && iui_focus_consume_activate(ctx->focus, rid.id);
            int kstep = ctx->focus ? iui_focus_consume_step_x(ctx->focus, rid.id) : 0;

            if (nd->expandable && kstep != 0) {
                nd->expanded = (kstep > 0);
                if (ctx->in) ctx->in->need_redraw = true;
            }
            if ((hov && ctx->in && ctx->in->ptr_pressed) || kact) {
                if (nd->expandable) {
                    /* Click toggles expand if already selected or on double-click/chevron */
                    bool on_chevron = false;
                    if (hov && ctx->in) {
                        Clay_ElementData ed = Clay_GetElementData(rid);
                        float chev_x = ed.boundingBox.x + (float)nd->depth * indent_step + iui_rem(tok, 1.8f);
                        if (ed.found && ctx->in->ptr_x <= chev_x) on_chevron = true;
                    }
                    if (on_chevron || is_sel || (ctx->in && ctx->in->ptr_double_clicked) || kact) {
                        nd->expanded = !nd->expanded;
                    }
                }
                if (selected_idx && *selected_idx != (int32_t)ni) {
                    *selected_idx = (int32_t)ni;
                    sel_changed = true;
                }
                if (ctx->in) ctx->in->need_redraw = true;
            }
            if (hov && ctx->in) ctx->in->want_cursor = IUI_CURSOR_POINTER;

            iui_rgba_t bg = is_sel ? tok->surface_tinted
                          : (hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 }); /* iui-lint-ok: transparent idle */
            iui_rgba_t fg = is_sel ? tok->accent_fg : tok->fg_primary;
            uint16_t pad_l = (uint16_t)(tok->space_xs + (float)nd->depth * indent_step);
            uint16_t pad_r = (uint16_t)tok->space_xs;

            char ell[128];
            float text_max = fmaxf(iui_rem(tok, 4.0f),
                                   avail_w - (float)pad_l - (float)gutter - iui_rem(tok, 4.5f));
            iui_ellipsize_px(ell, sizeof(ell), nd->label ? nd->label : "",
                             ctx->measurer, IUI_FONT_REGULAR, th->fs_body,
                             ctx->in ? ctx->in->scale : 1.0f, text_max);
            bool truncated = nd->label && strcmp(ell, nd->label) != 0;

            CLAY(rid, {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(row_h) },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                    .padding = { pad_l, pad_r, 0, 0 },
                    .childGap = (uint16_t)tok->space_xs,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
                },
                .backgroundColor = iui_clay_color(bg),
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
            }) {
                const char *chev = nd->expandable ? (nd->expanded ? "▾" : "▸") : " ";
                Clay_String cs = ctx->arena ? iui_dup(ctx->arena, chev) : iui_str(chev);
                CLAY_AUTO_ID({
                    .layout = { .sizing = { CLAY_SIZING_FIT(iui_rem(tok, 1.15f)), CLAY_SIZING_FIT(0) },
                                .childAlignment = { .x = CLAY_ALIGN_X_CENTER } },
                }) {
                    CLAY_TEXT(cs, IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_small, tok->fg_secondary));
                }
                if (nd->glyph && nd->glyph[0]) {
                    Clay_String gs = ctx->arena ? iui_dup(ctx->arena, nd->glyph) : iui_str(nd->glyph);
                    CLAY_TEXT(gs, IUI_TEXT_LINE(IUI_FONT_ICON, th->fs_body,
                                                is_sel ? tok->accent_fg : tok->fg_secondary));
                }
                Clay_String ls = ctx->arena ? iui_dup(ctx->arena, ell) : iui_str(ell);
                CLAY_TEXT(ls, IUI_TEXT_LINE(is_sel ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR,
                                            th->fs_body, fg));
                CLAY_AUTO_ID({ .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {} /* iui-lint-ok: flex spacer */
                if (nd->badge && nd->badge[0]) {
                    Clay_String bs = ctx->arena ? iui_dup(ctx->arena, nd->badge) : iui_str(nd->badge);
                    CLAY_TEXT(bs, IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_caption, tok->fg_tertiary));
                }
            }

            if (truncated && hov) {
                iui_tip_set(ctx, nd->label, NULL);
            }
            if (ctx->focus) {
                iui_focus_register(ctx->focus, rid.id, IUI_ROLE_TREE_ROW,
                                   id.id, ctx->scope, tok->rad_sm,
                                   (nd->label && nd->label[0]) ? nd->label : "Tree item");
                if (nd->expandable) {
                    iui_focus_set_value(ctx->focus, rid.id, nd->expanded ? "expanded" : "collapsed");
                }
            }
        }

        iui_vlist_spacer(CLAY_IDI_LOCAL("IuiTreeBot", id.id), sl.bot_pad_px);
    }

    ctx->scroll_id = prev_scroll;
    return sel_changed;
}

/* ==================== Context Menu & Cascading Submenus ==================== */

static int menu_next_enabled(const iui_menu_item_t *items, uint32_t count, int cur, int dir) {
    if (!items || count == 0u) return -1;
    for (uint32_t step = 0; step < count; step++) {
        cur = (cur + dir + (int)count) % (int)count;
        if (!items[cur].separator && !items[cur].disabled) return cur;
    }
    return -1;
}

bool iui_context_menu_handle_key(iui_ui_state_t *ui, const iui_key_event_t *ev,
                                 const iui_menu_item_t *items, uint32_t count,
                                 uint32_t *out_cmd_id) {
    if (out_cmd_id) *out_cmd_id = 0u;
    if (!ui || !ui->menu.open || !ev || !ev->pressed || !items || count == 0u) return false;
    iui_menu_state_t *m = &ui->menu;

    if (ev->key == IUI_KEY_ESC) {
        if (m->sub_open_idx >= 0) {
            m->sub_open_idx = -1;
            return true;
        }
        iui_menu_close(m);
        return true;
    }

    if (m->sub_open_idx >= 0 && (uint32_t)m->sub_open_idx < count) {
        const iui_menu_item_t *par = &items[m->sub_open_idx];
        if (par->submenu && par->submenu_count > 0u) {
            if (ev->key == IUI_KEY_LEFT) {
                m->sub_open_idx = -1;
                return true;
            }
            if (ev->key == IUI_KEY_UP) {
                m->sub_highlight = menu_next_enabled(par->submenu, par->submenu_count, m->sub_highlight, -1);
                return true;
            }
            if (ev->key == IUI_KEY_DOWN) {
                m->sub_highlight = menu_next_enabled(par->submenu, par->submenu_count, m->sub_highlight, 1);
                return true;
            }
            if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
                if (m->sub_highlight >= 0 && (uint32_t)m->sub_highlight < par->submenu_count) {
                    const iui_menu_item_t *si = &par->submenu[m->sub_highlight];
                    if (!si->separator && !si->disabled && si->cmd_id) {
                        if (out_cmd_id) *out_cmd_id = si->cmd_id;
                        iui_menu_close(m);
                        return true;
                    }
                }
            }
            return true;
        }
    }

    if (ev->key == IUI_KEY_UP) {
        m->highlight = menu_next_enabled(items, count, m->highlight, -1);
        return true;
    }
    if (ev->key == IUI_KEY_DOWN) {
        m->highlight = menu_next_enabled(items, count, m->highlight, 1);
        return true;
    }
    if (ev->key == IUI_KEY_RIGHT && m->highlight >= 0 && (uint32_t)m->highlight < count) {
        if (items[m->highlight].submenu && items[m->highlight].submenu_count > 0u) {
            m->sub_open_idx = m->highlight;
            m->sub_highlight = menu_next_enabled(items[m->highlight].submenu,
                                                 items[m->highlight].submenu_count, -1, 1);
            return true;
        }
    }
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        if (m->highlight >= 0 && (uint32_t)m->highlight < count) {
            const iui_menu_item_t *it = &items[m->highlight];
            if (it->submenu && it->submenu_count > 0u) {
                m->sub_open_idx = m->highlight;
                m->sub_highlight = menu_next_enabled(it->submenu, it->submenu_count, -1, 1);
                return true;
            }
            if (!it->separator && !it->disabled && it->cmd_id) {
                if (out_cmd_id) *out_cmd_id = it->cmd_id;
                iui_menu_close(m);
                return true;
            }
        }
    }
    return false;
}

static float menu_estimate_h(const iui_tokens_t *tok, const iui_menu_item_t *items, uint32_t count) {
    float h = tok->space_xs * 2.0f;
    for (uint32_t i = 0; i < count; i++) {
        h += items[i].separator ? (tok->space_xs * 2.0f + 1.0f) : tok->row_sm;
    }
    return h;
}

uint32_t iui_w_context_menu(iui_ctx_t *ctx, uint32_t menu_id,
                            const iui_menu_item_t *items, uint32_t count,
                            float win_w, float win_h) {
    if (!ctx || !ctx->ui || !ctx->theme || !ctx->tok || !items || count == 0u) return 0u;
    iui_menu_state_t *m = &ctx->ui->menu;
    if (!m->open || m->menu_id != menu_id) return 0u;

    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    float menu_w = iui_clamp_rem(tok, 170.0f, 14.5f, 280.0f);
    float menu_h = menu_estimate_h(tok, items, count);
    float mx = m->anchor_x;
    float my = m->anchor_y;
    if (win_w > 0.0f && mx + menu_w > win_w - 8.0f) mx = fmaxf(8.0f, mx - menu_w);
    if (win_h > 0.0f && my + menu_h > win_h - 8.0f) my = fmaxf(8.0f, win_h - menu_h - 8.0f);

    uint32_t activated = 0u;
    Clay_ElementId root_id = CLAY_IDI_LOCAL("IuiCtxMenu", menu_id);
    Clay_ElementId sub_id  = CLAY_IDI_LOCAL("IuiCtxSub", menu_id);
    bool over_root = Clay_PointerOver(root_id);
    bool over_sub  = (m->sub_open_idx >= 0) && Clay_PointerOver(sub_id);

    if (ctx->in && (ctx->in->ptr_pressed || ctx->in->ptr_right_pressed) &&
        !m->just_opened && !over_root && !over_sub) {
        iui_menu_close(m);
        ctx->in->need_redraw = true;
        return 0u;
    }

    uint16_t pad = (uint16_t)tok->space_xs;
    float sub_y_offset = (float)pad;

    CLAY(root_id, {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(menu_w), CLAY_SIZING_FIT(0) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .padding = { pad, pad, pad, pad },
            .childGap = 1,
        },
        .floating = {
            .attachTo = CLAY_ATTACH_TO_ROOT,
            .offset = { mx, my },
            .zIndex = 260,
        },
        .backgroundColor = iui_clay_color(tok->surface_popover),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_md),
        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = iui_clay_color(tok->border_strong) },
    }) {
        float y_acc = (float)pad;
        for (uint32_t i = 0; i < count; i++) {
            const iui_menu_item_t *it = &items[i];
            if (it->separator) {
                CLAY_AUTO_ID({
                    .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) },
                                .padding = { 0, 0, pad, pad } },
                    .backgroundColor = iui_clay_color(tok->border_subtle),
                }) {}
                y_acc += tok->space_xs * 2.0f + 1.0f;
                continue;
            }
            if ((int)i == m->sub_open_idx) sub_y_offset = y_acc;
            y_acc += tok->row_sm;

            Clay_ElementId iid = CLAY_IDI_LOCAL("IuiMenuIt", (menu_id * 37u) ^ (i + 1u));
            bool hov = !it->disabled && Clay_PointerOver(iid);
            if (hov) {
                m->highlight = (int)i;
                if (it->submenu && it->submenu_count > 0u) {
                    m->sub_open_idx = (int)i;
                } else {
                    m->sub_open_idx = -1;
                }
                if (ctx->in) ctx->in->want_cursor = IUI_CURSOR_POINTER;
            }
            bool is_hi = (m->highlight == (int)i) && !it->disabled;
            if (hov && ctx->in && ctx->in->ptr_pressed && !(it->submenu && it->submenu_count > 0u)) {
                activated = it->cmd_id;
                iui_menu_close(m);
                ctx->in->need_redraw = true;
            }

            iui_rgba_t bg = is_hi ? tok->surface_tinted : (iui_rgba_t){ 0, 0, 0, 0 }; /* iui-lint-ok: idle transparent */
            iui_rgba_t fg = it->disabled ? tok->fg_tertiary
                          : (it->tone != IUI_TONE_DEFAULT ? iui_tone_fg(tok, it->tone) : tok->fg_primary);

            CLAY(iid, {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(tok->row_sm) },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                    .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, 0, 0 },
                    .childGap = (uint16_t)tok->space_sm,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
                },
                .backgroundColor = iui_clay_color(bg),
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
            }) {
                const char *lead = it->checked ? "✓" : (it->glyph ? it->glyph : "");
                if (lead[0]) {
                    Clay_String gs = ctx->arena ? iui_dup(ctx->arena, lead) : iui_str(lead);
                    CLAY_TEXT(gs, IUI_TEXT_LINE(IUI_FONT_ICON, th->fs_small, fg));
                }
                const char *lbl = it->label ? it->label : "";
                Clay_String ls = ctx->arena ? iui_dup(ctx->arena, lbl) : iui_str(lbl);
                CLAY_TEXT(ls, IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_body, fg));
                CLAY_AUTO_ID({ .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {} /* iui-lint-ok: flex spacer */
                if (it->submenu && it->submenu_count > 0u) {
                    Clay_String ar = iui_str("▸");
                    CLAY_TEXT(ar, IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_small, tok->fg_secondary));
                } else if (it->shortcut && it->shortcut[0]) {
                    Clay_String ks = ctx->arena ? iui_dup(ctx->arena, it->shortcut) : iui_str(it->shortcut);
                    CLAY_TEXT(ks, IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_caption, tok->fg_tertiary));
                }
            }
        }
    }

    /* Render cascading submenu if active */
    if (m->open && m->sub_open_idx >= 0 && (uint32_t)m->sub_open_idx < count) {
        const iui_menu_item_t *par = &items[m->sub_open_idx];
        if (par->submenu && par->submenu_count > 0u) {
            float sub_w = iui_clamp_rem(tok, 150.0f, 12.5f, 240.0f);
            float sub_h = menu_estimate_h(tok, par->submenu, par->submenu_count);
            float sx = mx + menu_w + 4.0f;
            float sy = my + sub_y_offset;
            if (win_w > 0.0f && sx + sub_w > win_w - 8.0f) sx = fmaxf(8.0f, mx - sub_w - 4.0f);
            if (win_h > 0.0f && sy + sub_h > win_h - 8.0f) sy = fmaxf(8.0f, win_h - sub_h - 8.0f);

            CLAY(sub_id, {
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(sub_w), CLAY_SIZING_FIT(0) },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .padding = { pad, pad, pad, pad },
                    .childGap = 1,
                },
                .floating = {
                    .attachTo = CLAY_ATTACH_TO_ROOT,
                    .offset = { sx, sy },
                    .zIndex = 270,
                },
                .backgroundColor = iui_clay_color(tok->surface_popover),
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_md),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = iui_clay_color(tok->border_strong) },
            }) {
                for (uint32_t j = 0; j < par->submenu_count; j++) {
                    const iui_menu_item_t *si = &par->submenu[j];
                    if (si->separator) {
                        CLAY_AUTO_ID({
                            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } },
                            .backgroundColor = iui_clay_color(tok->border_subtle),
                        }) {}
                        continue;
                    }
                    Clay_ElementId sid = CLAY_IDI_LOCAL("IuiSubIt", (menu_id * 53u) ^ (j + 1u));
                    bool hov = !si->disabled && Clay_PointerOver(sid);
                    if (hov) {
                        m->sub_highlight = (int)j;
                        if (ctx->in) ctx->in->want_cursor = IUI_CURSOR_POINTER;
                    }
                    bool is_hi = (m->sub_highlight == (int)j) && !si->disabled;
                    if (hov && ctx->in && ctx->in->ptr_pressed) {
                        activated = si->cmd_id;
                        iui_menu_close(m);
                        ctx->in->need_redraw = true;
                    }
                    iui_rgba_t bg = is_hi ? tok->surface_tinted : (iui_rgba_t){ 0, 0, 0, 0 }; /* iui-lint-ok: idle transparent */
                    iui_rgba_t fg = si->disabled ? tok->fg_tertiary
                                  : (si->tone != IUI_TONE_DEFAULT ? iui_tone_fg(tok, si->tone) : tok->fg_primary);
                    CLAY(sid, {
                        .layout = {
                            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(tok->row_sm) },
                            .layoutDirection = CLAY_LEFT_TO_RIGHT,
                            .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, 0, 0 },
                            .childGap = (uint16_t)tok->space_sm,
                            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
                        },
                        .backgroundColor = iui_clay_color(bg),
                        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
                    }) {
                        const char *lbl = si->label ? si->label : "";
                        Clay_String ls = ctx->arena ? iui_dup(ctx->arena, lbl) : iui_str(lbl);
                        CLAY_TEXT(ls, IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_body, fg));
                    }
                }
            }
        }
    }

    return activated;
}

/* ==================== Multiline Text Area (with Undo/Redo) ==================== */

static void ta_push_undo(iui_textarea_t *ta) {
    if (!ta) return;
    /* Truncate any redo branch past current undo_pos */
    if (ta->undo_count > 0 && ta->undo_pos < ta->undo_count - 1) {
        ta->undo_count = ta->undo_pos + 1;
    }
    int slot;
    if (ta->undo_count < (int)IUI_TEXTAREA_UNDO_CAP) {
        slot = (ta->undo_head + ta->undo_count) % (int)IUI_TEXTAREA_UNDO_CAP;
        ta->undo_count++;
        ta->undo_pos = ta->undo_count - 1;
    } else {
        ta->undo_head = (ta->undo_head + 1) % (int)IUI_TEXTAREA_UNDO_CAP;
        slot = (ta->undo_head + ta->undo_count - 1) % (int)IUI_TEXTAREA_UNDO_CAP;
        ta->undo_pos = ta->undo_count - 1;
    }
    iui_ta_snap_t *sn = &ta->undo_ring[slot];
    memcpy(sn->buf, ta->buf, (size_t)ta->len + 1u);
    sn->len = ta->len;
    sn->cursor = ta->cursor;
    sn->sel_anchor = ta->sel_anchor;
}

static void ta_restore_undo(iui_textarea_t *ta, int pos) {
    int slot = (ta->undo_head + pos) % (int)IUI_TEXTAREA_UNDO_CAP;
    const iui_ta_snap_t *sn = &ta->undo_ring[slot];
    memcpy(ta->buf, sn->buf, (size_t)sn->len + 1u);
    ta->len = sn->len;
    ta->cursor = sn->cursor;
    ta->sel_anchor = sn->sel_anchor;
    ta->changed = true;
}

void iui_textarea_init(iui_textarea_t *ta, const char *placeholder) {
    if (!ta) return;
    memset(ta, 0, sizeof(*ta));
    ta->sel_anchor = -1;
    if (placeholder) snprintf(ta->placeholder, sizeof(ta->placeholder), "%s", placeholder);
    ta_push_undo(ta);
}

void iui_textarea_set_text(iui_textarea_t *ta, const char *utf8) {
    if (!ta) return;
    ta->len = utf8 ? (int)snprintf(ta->buf, sizeof(ta->buf), "%s", utf8) : 0;
    if (ta->len >= (int)sizeof(ta->buf)) ta->len = (int)sizeof(ta->buf) - 1;
    ta->buf[ta->len] = '\0';
    ta->cursor = ta->len;
    ta->sel_anchor = -1;
    ta->undo_head = 0;
    ta->undo_count = 0;
    ta->undo_pos = 0;
    ta_push_undo(ta);
}

bool iui_textarea_undo(iui_textarea_t *ta) {
    if (!ta || ta->undo_pos <= 0) return false;
    ta->undo_pos--;
    ta_restore_undo(ta, ta->undo_pos);
    return true;
}

bool iui_textarea_redo(iui_textarea_t *ta) {
    if (!ta || ta->undo_pos >= ta->undo_count - 1) return false;
    ta->undo_pos++;
    ta_restore_undo(ta, ta->undo_pos);
    return true;
}

static bool ta_delete_sel(iui_textarea_t *ta) {
    if (ta->sel_anchor < 0 || ta->sel_anchor == ta->cursor) return false;
    int a = ta->sel_anchor < ta->cursor ? ta->sel_anchor : ta->cursor;
    int b = ta->sel_anchor > ta->cursor ? ta->sel_anchor : ta->cursor;
    memmove(ta->buf + a, ta->buf + b, (size_t)(ta->len - b + 1));
    ta->len -= (b - a);
    ta->cursor = a;
    ta->sel_anchor = -1;
    ta->changed = true;
    return true;
}

static bool ta_insert(iui_textarea_t *ta, const char *s, int n) {
    if (!s || n <= 0) return false;
    ta_delete_sel(ta);
    int room = (int)sizeof(ta->buf) - 1 - ta->len;
    if (n > room) n = room;
    if (n <= 0) return false;
    memmove(ta->buf + ta->cursor + n, ta->buf + ta->cursor, (size_t)(ta->len - ta->cursor + 1));
    memcpy(ta->buf + ta->cursor, s, (size_t)n);
    ta->len += n;
    ta->cursor += n;
    ta->changed = true;
    return true;
}

static int ta_line_start(const iui_textarea_t *ta, int pos) {
    while (pos > 0 && ta->buf[pos - 1] != '\n') pos--;
    return pos;
}

static int ta_line_end(const iui_textarea_t *ta, int pos) {
    while (pos < ta->len && ta->buf[pos] != '\n') pos++;
    return pos;
}

bool iui_textarea_handle_key(iui_textarea_t *ta, const iui_key_event_t *ev,
                             const iui_clipboard_ops_t *clip, double now_ms) {
    if (!ta || !ta->focused || !ev || !ev->pressed) return false;
    ta->changed = false;
    bool ctrl  = (ev->mods & IUI_MOD_CTRL) != 0u;
    bool shift = (ev->mods & IUI_MOD_SHIFT) != 0u;
    bool alt   = (ev->mods & IUI_MOD_ALT) != 0u;

    if (ctrl && !alt) {
        if (ev->key == IUI_KEY_Z) {
            ta->last_edit_ms = now_ms;
            return shift ? iui_textarea_redo(ta) : iui_textarea_undo(ta);
        }
        if (ev->key == IUI_KEY_Y) {
            ta->last_edit_ms = now_ms;
            return iui_textarea_redo(ta);
        }
        if (ev->key == IUI_KEY_A) {
            ta->sel_anchor = 0;
            ta->cursor = ta->len;
            return true;
        }
        if ((ev->key == IUI_KEY_C || ev->key == IUI_KEY_X) && clip && clip->set_text) {
            if (ta->sel_anchor >= 0 && ta->sel_anchor != ta->cursor) {
                int a = ta->sel_anchor < ta->cursor ? ta->sel_anchor : ta->cursor;
                int b = ta->sel_anchor > ta->cursor ? ta->sel_anchor : ta->cursor;
                char tmp[IUI_TEXTAREA_CAP];
                int n = b - a;
                if (n >= (int)sizeof(tmp)) n = (int)sizeof(tmp) - 1;
                memcpy(tmp, ta->buf + a, (size_t)n);
                tmp[n] = '\0';
                clip->set_text(clip->ud, tmp);
                if (ev->key == IUI_KEY_X) {
                    ta_delete_sel(ta);
                    ta_push_undo(ta);
                    ta->last_edit_ms = now_ms;
                }
            }
            return true;
        }
        if (ev->key == IUI_KEY_V && clip && clip->get_text) {
            char tmp[IUI_TEXTAREA_CAP];
            int n = clip->get_text(clip->ud, tmp, sizeof(tmp));
            if (n > 0 && ta_insert(ta, tmp, n)) {
                ta_push_undo(ta);
                ta->last_edit_ms = now_ms;
            }
            return true;
        }
        return false;
    }

    if (ev->key == IUI_KEY_ESC) {
        ta->focused = false;
        return true;
    }
    if (ev->key == IUI_KEY_ENTER) {
        if (ta_insert(ta, "\n", 1)) {
            ta_push_undo(ta);
            ta->last_edit_ms = now_ms;
        }
        return true;
    }
    if (ev->key == IUI_KEY_BACKSPACE) {
        if (ta_delete_sel(ta)) {
            ta_push_undo(ta);
            ta->last_edit_ms = now_ms;
        } else if (ta->cursor > 0) {
            int prev = iui_utf8_prev_cp(ta->buf, ta->cursor);
            memmove(ta->buf + prev, ta->buf + ta->cursor, (size_t)(ta->len - ta->cursor + 1));
            ta->len -= (ta->cursor - prev);
            ta->cursor = prev;
            ta->changed = true;
            ta_push_undo(ta);
            ta->last_edit_ms = now_ms;
        }
        return true;
    }
    if (ev->key == IUI_KEY_DELETE) {
        if (ta_delete_sel(ta)) {
            ta_push_undo(ta);
            ta->last_edit_ms = now_ms;
        } else if (ta->cursor < ta->len) {
            int nxt = iui_utf8_next_cp(ta->buf, ta->len, ta->cursor);
            memmove(ta->buf + ta->cursor, ta->buf + nxt, (size_t)(ta->len - nxt + 1));
            ta->len -= (nxt - ta->cursor);
            ta->changed = true;
            ta_push_undo(ta);
            ta->last_edit_ms = now_ms;
        }
        return true;
    }

    /* Caret navigation */
    if (ev->key == IUI_KEY_LEFT || ev->key == IUI_KEY_RIGHT ||
        ev->key == IUI_KEY_UP || ev->key == IUI_KEY_DOWN ||
        ev->key == IUI_KEY_HOME || ev->key == IUI_KEY_END) {
        if (shift && ta->sel_anchor < 0) ta->sel_anchor = ta->cursor;
        if (!shift) ta->sel_anchor = -1;
        if (ev->key == IUI_KEY_LEFT) ta->cursor = iui_utf8_prev_cp(ta->buf, ta->cursor);
        else if (ev->key == IUI_KEY_RIGHT) ta->cursor = iui_utf8_next_cp(ta->buf, ta->len, ta->cursor);
        else if (ev->key == IUI_KEY_HOME) ta->cursor = ta_line_start(ta, ta->cursor);
        else if (ev->key == IUI_KEY_END) ta->cursor = ta_line_end(ta, ta->cursor);
        else if (ev->key == IUI_KEY_UP) {
            int ls = ta_line_start(ta, ta->cursor);
            int col = ta->cursor - ls;
            if (ls > 0) {
                int pls = ta_line_start(ta, ls - 1);
                int plen = (ls - 1) - pls;
                ta->cursor = pls + (col < plen ? col : plen);
            }
        } else if (ev->key == IUI_KEY_DOWN) {
            int ls = ta_line_start(ta, ta->cursor);
            int le = ta_line_end(ta, ta->cursor);
            int col = ta->cursor - ls;
            if (le < ta->len) {
                int nls = le + 1;
                int nle = ta_line_end(ta, nls);
                int nlen = nle - nls;
                ta->cursor = nls + (col < nlen ? col : nlen);
            }
        }
        ta->last_edit_ms = now_ms;
        return true;
    }

    if (ev->text_len > 0 && (unsigned char)ev->text[0] >= 0x20u) {
        if (ta_insert(ta, ev->text, ev->text_len)) {
            ta_push_undo(ta);
            ta->last_edit_ms = now_ms;
        }
        return true;
    }
    return false;
}

void iui_w_textarea(iui_ctx_t *ctx, Clay_ElementId id, iui_textarea_t *ta,
                    const iui_textarea_opts_t *opts) {
    if (!ctx || !ctx->theme || !ctx->tok || !ta) return;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    iui_textarea_opts_t d = opts ? *opts : (iui_textarea_opts_t){ 0 };
    float h = d.height_px > iui_rem(tok, 4.0f) ? d.height_px : iui_rem(tok, 9.5f);

    bool hov = Clay_PointerOver(id);
    if (hov && ctx->in) ctx->in->want_cursor = IUI_CURSOR_TEXT;
    if (ctx->in && ctx->in->ptr_pressed) {
        if (hov) {
            ta->focused = true;
            if (ctx->focus) iui_focus_set_focused(ctx->focus, id.id, false);
            ctx->in->need_redraw = true;
        } else if (ta->focused) {
            ta->focused = false;
            ctx->in->need_redraw = true;
        }
    }
    if (ctx->focus && iui_focus_is_focused(ctx->focus, id.id) && ctx->focus->keyboard_mode) {
        ta->focused = true;
    }

    iui_rgba_t bg = tok->surface_elevated;
    iui_rgba_t brd = ta->focused ? tok->accent_fg : (hov ? tok->border_strong : tok->border_subtle);
    uint16_t pad = (uint16_t)tok->space_sm;
    uint16_t gutter = (uint16_t)tok->gutter_sb;
    float line_h = ceilf((float)th->fs_body * 1.42f);

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(h) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .padding = { pad, gutter, pad, pad },
            .childGap = 2,
        },
        .clip = { .horizontal = true, .vertical = true, .childOffset = Clay_GetScrollOffset() },
        .backgroundColor = iui_clay_color(bg),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_md),
        .border = { .width = CLAY_BORDER_OUTSIDE(ta->focused ? 2 : 1), .color = iui_clay_color(brd) },
    }) {
        if (ta->len == 0 && !ta->focused && ta->placeholder[0]) {
            Clay_String ph = ctx->arena ? iui_dup(ctx->arena, ta->placeholder) : iui_str(ta->placeholder);
            CLAY_TEXT(ph, IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_body, tok->fg_tertiary));
        } else {
            /* Split buffer by '\n' into crisp per-line rows with optional line numbers + SDF caret */
            int pos = 0;
            int line_no = 1;
            int sel_a = (ta->sel_anchor >= 0 && ta->sel_anchor != ta->cursor)
                ? (ta->sel_anchor < ta->cursor ? ta->sel_anchor : ta->cursor) : -1;
            int sel_b = (ta->sel_anchor >= 0 && ta->sel_anchor != ta->cursor)
                ? (ta->sel_anchor > ta->cursor ? ta->sel_anchor : ta->cursor) : -1;

            while (pos <= ta->len && line_no <= 256) {
                int end = pos;
                while (end < ta->len && ta->buf[end] != '\n') end++;
                int llen = end - pos;
                bool has_caret = ta->focused && (ta->cursor >= pos && ta->cursor <= end);
                bool has_sel = (sel_a >= 0 && sel_b > pos && sel_a <= end);

                CLAY_AUTO_ID({
                    .layout = {
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(line_h) },
                        .layoutDirection = CLAY_LEFT_TO_RIGHT,
                        .childGap = (uint16_t)tok->space_xs,
                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
                    },
                    .backgroundColor = iui_clay_color(has_sel ? tok->surface_tinted : (iui_rgba_t){ 0, 0, 0, 0 }), /* iui-lint-ok: idle transparent */
                    .cornerRadius = CLAY_CORNER_RADIUS(3.0f),
                }) {
                    if (d.line_numbers) {
                        Clay_String lns = ctx->arena ? iui_fmt(ctx->arena, "%2d", line_no) : iui_str(" 1");
                        CLAY_AUTO_ID({
                            .layout = { .sizing = { CLAY_SIZING_FIXED(iui_rem(tok, 1.8f)), CLAY_SIZING_FIT(0) },
                                        .childAlignment = { .x = CLAY_ALIGN_X_RIGHT } },
                        }) {
                            CLAY_TEXT(lns, IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_caption, tok->fg_tertiary));
                        }
                    }

                    if (has_caret) {
                        int c_off = ta->cursor - pos;
                        if (c_off > 0 && ctx->arena) {
                            char pre[512];
                            int pn = c_off < (int)sizeof(pre) - 1 ? c_off : (int)sizeof(pre) - 1;
                            memcpy(pre, ta->buf + pos, (size_t)pn);
                            pre[pn] = '\0';
                            CLAY_TEXT(iui_dup(ctx->arena, pre),
                                      IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_body, tok->fg_primary));
                        }
                        /* Analytical 2 px SDF caret bar (never literal ASCII '|') */
                        CLAY_AUTO_ID({
                            .layout = { .sizing = { CLAY_SIZING_FIXED(2), CLAY_SIZING_FIXED(line_h - 3.0f) } }, /* iui-lint-ok: 2px SDF caret */
                            .backgroundColor = iui_clay_color(tok->accent_fg),
                            .cornerRadius = CLAY_CORNER_RADIUS(1.0f),
                        }) {}
                        if (c_off < llen && ctx->arena) {
                            char post[512];
                            int qn = (llen - c_off) < (int)sizeof(post) - 1 ? (llen - c_off) : (int)sizeof(post) - 1;
                            memcpy(post, ta->buf + pos + c_off, (size_t)qn);
                            post[qn] = '\0';
                            CLAY_TEXT(iui_dup(ctx->arena, post),
                                      IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_body, tok->fg_primary));
                        }
                    } else if (llen > 0 && ctx->arena) {
                        char line_buf[512];
                        int cn = llen < (int)sizeof(line_buf) - 1 ? llen : (int)sizeof(line_buf) - 1;
                        memcpy(line_buf, ta->buf + pos, (size_t)cn);
                        line_buf[cn] = '\0';
                        CLAY_TEXT(iui_dup(ctx->arena, line_buf),
                                  IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_body, tok->fg_primary));
                    }
                }

                if (end >= ta->len) break;
                pos = end + 1;
                line_no++;
            }
        }
    }

    if (ctx->focus) {
        char val[48];
        snprintf(val, sizeof(val), "%d chars", ta->len);
        iui_focus_register(ctx->focus, id.id, IUI_ROLE_TEXTAREA,
                           ctx->scroll_id, ctx->scope, tok->rad_md,
                           (d.label && d.label[0]) ? d.label : "Text area");
        iui_focus_set_value(ctx->focus, id.id, val);
    }
}

/* ==================== Breadcrumbs & Rich Popover ==================== */

int iui_w_breadcrumbs(iui_ctx_t *ctx, Clay_ElementId id,
                      const char *const *segments, uint32_t count) {
    if (!ctx || !ctx->theme || !ctx->tok || !segments || count == 0u) return -1;
    const iui_theme_t *th = ctx->theme;
    const iui_tokens_t *tok = ctx->tok;
    int clicked_idx = -1;

    CLAY(id, {
        .layout = {
            .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(tok->btn_sm) },
            .layoutDirection = CLAY_LEFT_TO_RIGHT,
            .childGap = (uint16_t)tok->space_xs,
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
        },
    }) {
        for (uint32_t i = 0; i < count; i++) {
            bool is_last = (i + 1u == count);
            Clay_ElementId bid = CLAY_IDI_LOCAL("IuiCrumb", (id.id * 29u) ^ (i + 1u));
            bool hov = !is_last && Clay_PointerOver(bid);
            bool kact = !is_last && ctx->focus && iui_focus_consume_activate(ctx->focus, bid.id);
            if ((hov && ctx->in && ctx->in->ptr_pressed) || kact) {
                clicked_idx = (int)i;
                if (ctx->in) ctx->in->need_redraw = true;
            }
            if (hov && ctx->in) ctx->in->want_cursor = IUI_CURSOR_POINTER;

            const char *seg = segments[i] ? segments[i] : "";
            Clay_String ss = ctx->arena ? iui_dup(ctx->arena, seg) : iui_str(seg);
            CLAY(bid, {
                .layout = {
                    .sizing = { CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(tok->btn_sm) },
                    .padding = { (uint16_t)tok->space_xs, (uint16_t)tok->space_xs, 0, 0 },
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
                },
                .backgroundColor = iui_clay_color(hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 }), /* iui-lint-ok: idle transparent */
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
            }) {
                CLAY_TEXT(ss, IUI_TEXT_LINE(is_last ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR,
                                            th->fs_small,
                                            is_last ? tok->fg_primary : tok->fg_secondary));
            }
            if (!is_last) {
                if (ctx->focus) {
                    iui_focus_register(ctx->focus, bid.id, IUI_ROLE_BUTTON,
                                       ctx->scroll_id, ctx->scope, tok->rad_sm,
                                       seg[0] ? seg : "Breadcrumb");
                }
                CLAY_TEXT(iui_str("/"), IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_small, tok->fg_tertiary));
            }
        }
    }
    return clicked_idx;
}

bool iui_popover_begin(iui_ctx_t *ctx, Clay_ElementId id, bool open,
                       float anchor_x, float anchor_y, float width_px,
                       float win_w, float win_h, bool *out_dismissed) {
    if (out_dismissed) *out_dismissed = false;
    if (!ctx || !ctx->tok || !open) return false;
    const iui_tokens_t *tok = ctx->tok;
    float pw = width_px > iui_rem(tok, 8.0f) ? width_px : iui_rem(tok, 16.0f);
    if (win_w > 0.0f && pw > win_w - 16.0f) pw = fmaxf(120.0f, win_w - 16.0f);
    float px = anchor_x;
    float py = anchor_y;
    if (win_w > 0.0f && px + pw > win_w - 8.0f) px = fmaxf(8.0f, win_w - pw - 8.0f);
    if (win_h > 0.0f && py > win_h - iui_rem(tok, 8.0f)) py = fmaxf(8.0f, win_h - iui_rem(tok, 10.0f));

    bool over = Clay_PointerOver(id);
    if (ctx->in && ctx->in->ptr_pressed && !over) {
        if (out_dismissed) *out_dismissed = true;
        return false;
    }

    uint16_t pad = (uint16_t)tok->space_md;
    Clay__OpenElementWithId(id);
    Clay__ConfigureOpenElement((Clay_ElementDeclaration){
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(pw), CLAY_SIZING_FIT(0) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .padding = { pad, pad, pad, pad },
            .childGap = (uint16_t)tok->space_sm,
        },
        .floating = {
            .attachTo = CLAY_ATTACH_TO_ROOT,
            .offset = { px, py },
            .zIndex = 240,
        },
        .backgroundColor = iui_clay_color(tok->surface_popover),
        .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_md),
        .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = iui_clay_color(tok->border_strong) },
    });
    if (ctx->ui) ctx->ui->scope_depth++;
    return true;
}

void iui_popover_end(iui_ctx_t *ctx) {
    Clay__CloseElement();
    if (ctx && ctx->ui && ctx->ui->scope_depth > 0) ctx->ui->scope_depth--;
}
