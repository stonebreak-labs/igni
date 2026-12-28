#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 30. Built-In Interactive Element Inspector (Ctrl+Shift+I) ==================== */

struct ig_inspector {
    ig_alloc_t alloc;
    ig_ctx_t  *ctx;
    ig_win_t   win;
    ig_node_t  win_root;
    ig_node_t  ignore_root;
    ig_node_t  overlay;
    ig_node_t  pin_box;
    ig_node_t  hl_box;
    ig_node_t  hover_tag;
    ig_node_t  hover_tag_txt;
    ig_node_t  hud_card;
    ig_node_t  hud_txt;
    ig_node_t  hud_close_btn;
    ig_sig_t   enabled_sig;
    uint32_t    key_lid;
    uint32_t    move_lid;
    uint32_t    down_lid;
    uint32_t    leave_lid;
    bool        enabled;
    bool        ovl_counted;
    bool        pin_shown;
    bool        hud_in_bottom;
    float       last_ww;
    float       last_wh;
    ig_rect_t  last_pin_vis;
    ig_node_t  hovered;
    ig_node_t  pinned;
    ig_node_t  prev_focus;
    char        last_hud_txt[256];
};

static const char *node_kind_name(ig_node_kind_t k) {
    switch (k) {
        case IG_NODE_BOX:    return "box";
        case IG_NODE_TEXT:   return "text";
        case IG_NODE_ICON:   return "icon";
        case IG_NODE_IMAGE:  return "image";
        case IG_NODE_VECTOR: return "vector";
        case IG_NODE_CUSTOM: return "custom";
        case IG_NODE_SHADER: return "shader";
        default:              return "unknown";
    }
}

static bool insp_is_ignored(const ig_inspector_t *in, ig_node_t target) {
    if (!in || ig_node_is_null(target)) return true;
    if (ig_comp_node_is_descendant_of(in->ctx, target, in->overlay)) return true;
    if (!ig_node_is_null(in->ignore_root) &&
        ig_node_is_alive(in->ctx, in->ignore_root) &&
        ig_comp_node_is_descendant_of(in->ctx, target, in->ignore_root)) {
        return true;
    }
    return false;
}

bool ig_inspector_should_intercept(const ig_ctx_t *ctx, ig_node_t target) {
    if (!ctx || !ctx->inspector_ptr || ig_node_is_null(target)) return false;
    const ig_inspector_t *in = (const ig_inspector_t *)ctx->inspector_ptr;
    if (!in->enabled) return false;
    if (!ig_comp_node_is_descendant_of(ctx, target, in->win_root)) return false;
    return !insp_is_ignored(in, target);
}

static void insp_copy_short_label(const char *src, char *dst, size_t dst_cap, size_t max_chars) {
    if (!dst || dst_cap == 0u) return;
    dst[0] = '\0';
    if (!src || !src[0] || max_chars == 0u) return;
    size_t si = 0u, di = 0u, chars = 0u;
    /* Reserve room for optional "..." + NUL terminator */
    size_t limit = (dst_cap > 4u) ? (dst_cap - 4u) : 0u;
    while (src[si] && chars < max_chars) {
        unsigned char c = (unsigned char)src[si];
        if (c == '\n' || c == '\r' || c == '\t') {
            if (di + 1u > limit) break;
            dst[di++] = ' ';
            si++;
            chars++;
        } else if (c < 0x80u) {
            if (di + 1u > limit) break;
            dst[di++] = (char)c;
            si++;
            chars++;
        } else {
            size_t clen = 1u;
            if ((c & 0xE0u) == 0xC0u)      clen = 2u;
            else if ((c & 0xF0u) == 0xE0u) clen = 3u;
            else if ((c & 0xF8u) == 0xF0u) clen = 4u;
            if (di + clen > limit) break;
            bool valid = true;
            for (size_t k = 1u; k < clen; k++) {
                if (!src[si + k]) { valid = false; break; }
            }
            if (!valid) break;
            for (size_t k = 0u; k < clen; k++) dst[di++] = src[si++];
            chars++;
        }
    }
    while (di > 0u && dst[di - 1u] == ' ') di--;
    if (src[si] != '\0' && di + 3u < dst_cap) {
        dst[di++] = '.'; dst[di++] = '.'; dst[di++] = '.';
    }
    dst[di] = '\0';
}

static void insp_format_hover_tag(const ig_ctx_t *ctx, ig_node_t node, ig_rect_t r,
                                  char *out, size_t out_cap) {
    ig_node_kind_t kind = ig_node_kind(ctx, node);
    const char *kname = node_kind_name(kind);
    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)ig_a11y_get_info(ctx, node, &ai);

    const char *raw_lbl = (ai.label && ai.label[0]) ? ai.label : NULL;
    if (kind == IG_NODE_TEXT) {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, node, &tidx)) {
            const ig_node_content_t *cn = ig_node_content_ro(ctx, tidx);
            if (cn && cn->text && cn->text[0]) raw_lbl = cn->text;
        }
    }

    char short_lbl[96];
    insp_copy_short_label(raw_lbl, short_lbl, sizeof(short_lbl), 20u);

    if (kind == IG_NODE_TEXT && short_lbl[0]) {
        snprintf(out, out_cap, "<%s> \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                 kname, short_lbl, (double)r.w, (double)r.h);
    } else if (ai.role != IG_A11Y_ROLE_NONE && ai.role != IG_A11Y_ROLE_TEXT) {
        const char *rname = ig_a11y_role_name(ai.role);
        if (short_lbl[0]) {
            snprintf(out, out_cap, "<%s> %s \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                     kname, rname, short_lbl, (double)r.w, (double)r.h);
        } else {
            snprintf(out, out_cap, "<%s> %s \xC2\xB7 %.0f\xC3\x97%.0f",
                     kname, rname, (double)r.w, (double)r.h);
        }
    } else if (short_lbl[0]) {
        snprintf(out, out_cap, "<%s> \"%s\" \xC2\xB7 %.0f\xC3\x97%.0f",
                 kname, short_lbl, (double)r.w, (double)r.h);
    } else {
        snprintf(out, out_cap, "<%s> \xC2\xB7 %.0f\xC3\x97%.0f",
                 kname, (double)r.w, (double)r.h);
    }
}

static bool insp_place_box(ig_ctx_t *ctx, ig_node_t box, ig_rect_t raw_r, ig_rect_t win_r,
                           ig_rect_t *out_vis) {
    ig_rect_t vis = ig_rect_intersect(raw_r, win_r);
    if (vis.w <= 0.5f || vis.h <= 0.5f) {
        ig_node_set_display(ctx, box, IG_DISPLAY_NONE);
        return false;
    }
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        ig_layout_hot_t *li = &ctx->nodes.layout_hot[bidx];
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, bidx);
        li->display = (uint8_t)IG_DISPLAY_FLEX;
        if (lx) {
            lx->inset_x = ig_px(vis.x);
            lx->inset_y = ig_px(vis.y);
        }
        ig_lh_set_w(li, ig_px(fmaxf(2.0f, vis.w)));
        ig_lh_set_h(li, ig_px(fmaxf(2.0f, vis.h)));
        ig_node_mark_dirty(ctx, box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
    if (out_vis) *out_vis = vis;
    return true;
}

static void insp_position_hud(ig_inspector_t *in, bool target_in_bottom_left) {
    if (!in) return;
    float ww = 800.0f, wh = 600.0f;
    ig_win_size(in->ctx, in->win, &ww, &wh);
    const ig_tokens_t *tok = ig_ctx_tokens(in->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pad = 12.0f;
    float max_w = fminf(rem * 46.0f, fmaxf(140.0f, ww - pad * 2.0f));
    float pad_x = rem * 0.75f;
    float pad_y = rem * 0.45f;
    float gap_x = rem * 0.55f;
    float btn_w = fmaxf(28.0f, rem * 2.4f);
    float est_w = max_w;
    float est_h = fmaxf(btn_w + pad_y * 2.0f + 2.0f, rem * 2.4f);
    uint32_t tidx = 0u;
    if (ig_node_resolve(in->ctx, in->hud_txt, &tidx)) {
        float inner_w = max_w - pad_x * 2.0f - gap_x - btn_w - 2.0f;
        if (inner_w < 48.0f) inner_w = 48.0f;
        ig_vec2_t ts = ig_layout_measure_text_node(in->ctx, tidx, inner_w);
        float mw = ceilf(ts.x + pad_x * 2.0f + gap_x + btn_w + 4.0f);
        if (mw < est_w) est_w = mw;
        float mh = ceilf(fmaxf(btn_w, ts.y) + pad_y * 2.0f + 4.0f);
        if (mh > est_h) est_h = mh;
    }

    float top_y = pad;
    if (!ig_node_is_null(in->ignore_root) && ig_node_is_alive(in->ctx, in->ignore_root)) {
        ig_rect_t ir = ig_node_rect(in->ctx, in->ignore_root);
        if (ir.h > 1.0f && ir.y <= pad + 16.0f && ir.y + ir.h < wh * 0.45f) {
            top_y = ir.y + ir.h + pad;
        }
    }
    float max_x = fmaxf(pad, ww - est_w - pad);
    float max_y = fmaxf(pad, wh - est_h - pad);
    float ix = ig_clampf(pad, pad, max_x);
    float iy = ig_clampf(target_in_bottom_left ? top_y : (wh - est_h - pad), pad, max_y);

    uint32_t cidx = 0u;
    if (ig_node_resolve(in->ctx, in->hud_card, &cidx)) {
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(in->ctx, cidx);
        if (lx) {
            lx->inset_x = ig_px(ix);
            lx->inset_y = ig_px(iy);
            lx->max_w   = ig_px(max_w);
        }
        ig_node_mark_dirty(in->ctx, in->hud_card, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

static void insp_position_hover_tag(ig_inspector_t *in, ig_rect_t hr, float ww, float wh) {
    if (!in) return;
    const ig_tokens_t *tok = ig_ctx_tokens(in->ctx);
    float rem = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 14.0f;
    float pad_x = rem * 0.45f;
    float pad_y = rem * 0.20f;
    float max_tag_w = fmaxf(80.0f, ww - 8.0f);
    float tag_w = 140.0f;
    float tag_h = ceilf(fmaxf(22.0f, rem * 1.4f + pad_y * 2.0f + 2.0f));
    uint32_t tidx = 0u;
    if (ig_node_resolve(in->ctx, in->hover_tag_txt, &tidx)) {
        ig_vec2_t ts = ig_layout_measure_text_node(in->ctx, tidx, max_tag_w);
        tag_w = fminf(max_tag_w, ceilf(ts.x + pad_x * 2.0f + 6.0f));
        tag_h = ceilf(fmaxf(22.0f, ts.y + pad_y * 2.0f + 4.0f));
    }

    float min_top_y = 4.0f;
    if (!ig_node_is_null(in->ignore_root) && ig_node_is_alive(in->ctx, in->ignore_root)) {
        ig_rect_t ir = ig_node_rect(in->ctx, in->ignore_root);
        if (ir.h > 1.0f && ir.y <= 16.0f && ir.y + ir.h < wh * 0.45f) {
            min_top_y = ir.y + ir.h + 4.0f;
        }
    }

    const float gap = 4.0f;
    float ty = hr.y - tag_h - gap;
    if (hr.y < 28.0f || ty < min_top_y) {
        if (hr.y + hr.h + gap + tag_h <= wh - 4.0f) {
            ty = hr.y + hr.h + gap;
        } else {
            ty = fmaxf(min_top_y, hr.y + 4.0f);
        }
    }
    ty = ig_clampf(ty, 4.0f, fmaxf(4.0f, wh - tag_h - 4.0f));
    float tx = ig_clampf(hr.x, 4.0f, fmaxf(4.0f, ww - tag_w - 4.0f));

    uint32_t gidx = 0u;
    if (ig_node_resolve(in->ctx, in->hover_tag, &gidx)) {
        ig_layout_hot_t *li = &in->ctx->nodes.layout_hot[gidx];
        ig_layout_ext_t *lx = ig_node_layout_ext_ensure(in->ctx, gidx);
        li->display = (uint8_t)IG_DISPLAY_FLEX;
        if (lx) {
            lx->inset_x = ig_px(tx);
            lx->inset_y = ig_px(ty);
            lx->max_w   = ig_px(max_tag_w);
        }
        ig_node_mark_dirty(in->ctx, in->hover_tag, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }
}

static void insp_update_visual(ig_inspector_t *in) {
    if (!in || !in->enabled || !in->ctx || !ig_node_is_alive(in->ctx, in->overlay)) return;

    float ww = 800.0f, wh = 600.0f;
    ig_win_size(in->ctx, in->win, &ww, &wh);
    ig_rect_t win_r = { 0.0f, 0.0f, ww, wh };

    bool has_pin = ig_node_is_alive(in->ctx, in->pinned) && !insp_is_ignored(in, in->pinned);
    if (!has_pin && !ig_node_is_null(in->pinned)) {
        in->pinned = IG_NODE_NULL;
    }
    bool has_hov = ig_node_is_alive(in->ctx, in->hovered) && !insp_is_ignored(in, in->hovered);
    if (!has_hov && !ig_node_is_null(in->hovered)) {
        in->hovered = IG_NODE_NULL;
    }

    /* 1. Pinned element highlight (semantic Warning/Amber, independent from live hover) */
    if (has_pin) {
        ig_rect_t pr = ig_node_rect(in->ctx, in->pinned);
        ig_rect_t pv = ig_rect_intersect(pr, win_r);
        bool pin_changed = !in->pin_shown ||
            fabsf(pv.x - in->last_pin_vis.x) > 0.25f || fabsf(pv.y - in->last_pin_vis.y) > 0.25f ||
            fabsf(pv.w - in->last_pin_vis.w) > 0.25f || fabsf(pv.h - in->last_pin_vis.h) > 0.25f;
        if (pin_changed) {
            uint32_t pidx = 0u;
            if (ig_node_resolve(in->ctx, in->pin_box, &pidx)) {
                in->ctx->nodes.style_hot[pidx].bg_color = ig_rgba_a(in->ctx->tokens.warning_fg, 0.12f);
            }
            in->pin_shown = insp_place_box(in->ctx, in->pin_box, pr, win_r, &in->last_pin_vis);
        }
    } else if (in->pin_shown) {
        in->pin_shown = false;
        memset(&in->last_pin_vis, 0, sizeof(in->last_pin_vis));
        ig_node_set_display(in->ctx, in->pin_box, IG_DISPLAY_NONE);
    }

    /* 2. Live hover highlight + floating dimension/tag badge (semantic Accent/Cyan, always live!) */
    ig_rect_t hov_vis = { 0.0f, 0.0f, 0.0f, 0.0f };
    bool hov_shown = false;
    if (has_hov) {
        uint32_t hidx = 0u;
        if (ig_node_resolve(in->ctx, in->hl_box, &hidx)) {
            in->ctx->nodes.style_hot[hidx].bg_color = ig_rgba_a(in->ctx->tokens.accent_fg, 0.16f);
        }
        ig_rect_t hr = ig_node_rect(in->ctx, in->hovered);
        hov_shown = insp_place_box(in->ctx, in->hl_box, hr, win_r, &hov_vis);
        if (hov_shown) {
            char tag_buf[160];
            insp_format_hover_tag(in->ctx, in->hovered, hr, tag_buf, sizeof(tag_buf));
            ig_node_set_text(in->ctx, in->hover_tag_txt, tag_buf);
            insp_position_hover_tag(in, hov_vis, ww, wh);
        }
    }
    if (!hov_shown) {
        ig_node_set_display(in->ctx, in->hl_box,    IG_DISPLAY_NONE);
        ig_node_set_display(in->ctx, in->hover_tag, IG_DISPLAY_NONE);
    }

    /* 3. Bottom HUD summary (pinned takes precedence for inspection readout, else hovered) */
    ig_node_t cur = has_pin ? in->pinned : (has_hov ? in->hovered : IG_NODE_NULL);
    bool win_resized = (fabsf(ww - in->last_ww) > 0.5f || fabsf(wh - in->last_wh) > 0.5f);
    in->last_ww = ww;
    in->last_wh = wh;

    char buf[256];
    bool in_bottom = false;
    if (ig_node_is_null(cur)) {
        snprintf(buf, sizeof(buf),
                 "Inspector Active \xE2\x80\x94 Tap or hover to inspect (Esc or \xE2\x9C\x95 to close)");
    } else {
        ig_rect_t r = ig_node_rect(in->ctx, cur);
        ig_a11y_info_t ai;
        memset(&ai, 0, sizeof(ai));
        (void)ig_a11y_get_info(in->ctx, cur, &ai);
        snprintf(buf, sizeof(buf), "%s #%u <%s> role=%s rect=[%.0f,%.0f %.0fx%.0f] \"%s\"",
                 has_pin ? "[PINNED]" : "[HOVER]",
                 cur.raw, node_kind_name(ig_node_kind(in->ctx, cur)),
                 ig_a11y_role_name(ai.role),
                 (double)r.x, (double)r.y, (double)r.w, (double)r.h,
                 ai.label ? ai.label : "");
        in_bottom = (r.y + r.h > wh - 76.0f && r.x < ww * 0.75f);
        if (!in_bottom && hov_shown) {
            in_bottom = (hov_vis.y + hov_vis.h > wh - 76.0f && hov_vis.x < ww * 0.75f);
        }
    }
    bool hud_txt_changed = (strcmp(in->last_hud_txt, buf) != 0);
    if (hud_txt_changed) {
        size_t blen = strlen(buf);
        if (blen >= sizeof(in->last_hud_txt)) blen = sizeof(in->last_hud_txt) - 1u;
        memcpy(in->last_hud_txt, buf, blen);
        in->last_hud_txt[blen] = '\0';
        ig_node_set_text(in->ctx, in->hud_txt, in->last_hud_txt);
    }
    if (hud_txt_changed || in_bottom != in->hud_in_bottom || win_resized) {
        in->hud_in_bottom = in_bottom;
        insp_position_hud(in, in_bottom);
    }
}

static void insp_key_cap(ig_ev_t *ev, void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    uint32_t sflags = ig_ctx_shortcut_flags(ev->ctx);
    bool toggle_insp = (sflags & IG_SHORTCUT_INSPECTOR_ALT_SHIFT)
        ? ((ev->mods & IG_MOD_ALT) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u &&
           (ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) == 0u && ch == 'i')
        : ((ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u && ch == 'i');
    if (toggle_insp) {
        ig_inspector_toggle(in);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (in->enabled && ev->key == IG_KEY_ESCAPE &&
               !ig_comp_ovl_higher_open(ev->ctx, IG_OVL_INSPECTOR)) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (!ig_node_is_null(in->pinned)) {
            in->pinned = IG_NODE_NULL;
            insp_update_visual(in);
        } else {
            ig_inspector_set_enabled(in, false);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void insp_move_cap(ig_ev_t *ev, void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in || !in->enabled) return;
    if (!insp_is_ignored(in, ev->target)) {
        if (ig_node_eq(in->hovered, ev->target)) return;
        in->hovered = ev->target;
        insp_update_visual(in);
    } else if (!ig_node_is_null(in->hovered)) {
        in->hovered = IG_NODE_NULL;
        insp_update_visual(in);
    }
}

static void insp_down_cap(ig_ev_t *ev, void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in || !in->enabled || ev->button != 0u) return;
    if (!insp_is_ignored(in, ev->target)) {
        if (ig_node_eq(in->pinned, ev->target)) {
            in->pinned = IG_NODE_NULL;
        } else {
            in->pinned = ev->target;
        }
        in->hovered = ev->target;
        insp_update_visual(in);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void insp_on_close_btn(ig_ev_t *ev, void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in) return;
    ig_inspector_set_enabled(in, false);
    if (ev) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void insp_leave_win(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in || !in->enabled) return;
    if (!ig_node_is_null(in->hovered)) {
        in->hovered = IG_NODE_NULL;
        insp_update_visual(in);
    }
}

static void insp_cleanup(void *ud) {
    ig_inspector_t *in = (ig_inspector_t *)ud;
    if (!in) return;
    ig_comp_ovl_set_open(in->ctx, IG_OVL_INSPECTOR, &in->ovl_counted, false);
    if (in->ctx) {
        if (in->ctx->inspector_ptr == in) {
            in->ctx->inspector_ptr          = NULL;
            in->ctx->inspector_intercept_fn = NULL;
        }
        for (uint32_t i = 0u; i < in->ctx->wins.count; i++) {
            if (in->ctx->wins.svc_inspector[i] == in) in->ctx->wins.svc_inspector[i] = NULL;
        }
    }
    if (in->key_lid   && ig_node_is_alive(in->ctx, in->win_root)) ig_node_off(in->ctx, in->win_root, in->key_lid);
    if (in->move_lid  && ig_node_is_alive(in->ctx, in->win_root)) ig_node_off(in->ctx, in->win_root, in->move_lid);
    if (in->down_lid  && ig_node_is_alive(in->ctx, in->win_root)) ig_node_off(in->ctx, in->win_root, in->down_lid);
    if (in->leave_lid && ig_node_is_alive(in->ctx, in->win_root)) ig_node_off(in->ctx, in->win_root, in->leave_lid);
    if (ig_node_is_alive(in->ctx, in->overlay)) ig_node_destroy(in->ctx, in->overlay);
    ig_alloc_t a = in->alloc;
    ig_mem_free(&a, in);
}

ig_inspector_t *ig_inspector_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_inspector_t *in = (ig_inspector_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_inspector_t));
    if (!in) return NULL;
    in->alloc       = ctx->alloc;
    in->ctx         = ctx;
    in->win         = win;
    in->win_root    = wroot;
    in->ignore_root = IG_NODE_NULL;
    in->enabled_sig = ig_sig_bool(ctx, false);

    in->overlay = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, wroot, in->overlay);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(0.0f);
        li.inset_y = ig_px(0.0f);
        li.width   = ig_pct(100.0f);
        li.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, in->overlay, &li);
        ig_style_t st = ig_style_default();
        st.z_index        = 960;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, in->overlay, &st);
    }

    /* Pinned highlight box (semantic Warning/Amber token) */
    in->pin_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, in->overlay, in->pin_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, in->pin_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_color       = ig_rgba_a(ctx->tokens.warning_fg, 0.12f);
        st.border_w       = 2.0f;
        st.border_tok     = IG_TOK_WARNING_FG;
        st.radius         = ig_radii_all(ctx->tokens.rad_sm);
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, in->pin_box, &st);
    }

    /* Live hover highlight box (semantic Accent/Cyan token) */
    in->hl_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, in->overlay, in->hl_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, in->hl_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_color       = ig_rgba_a(ctx->tokens.accent_fg, 0.16f);
        st.border_w       = 2.0f;
        st.border_tok     = IG_TOK_ACCENT_FG;
        st.radius         = ig_radii_all(ctx->tokens.rad_sm);
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, in->hl_box, &st);
    }

    /* Compact floating hover dimension/tag badge attached to hl_box */
    in->hover_tag = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, in->overlay, in->hover_tag);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        li.pad     = ig_pad_xy_rem(0.45f, 0.20f);
        ig_node_set_layout(ctx, in->hover_tag, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_sm);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.14f;
        /* Keep Inspector hover badge crisp opaque popover (0 extra full-screen Kawase blur passes at z=960) */
        st.pointer_events   = IG_PE_NONE;
        ig_node_set_style(ctx, in->hover_tag, &st);
    }
    IG_MOUNT(ctx, in->hover_tag) {
        in->hover_tag_txt = ig_build_text(ctx, "", &(const ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
            .wrap = false, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
        });
        ig_node_set_pointer_events(ctx, in->hover_tag_txt, IG_PE_NONE);
    }

    /* Bottom-left HUD pill with tappable Close (✕) button so touch users can always exit */
    in->hud_card = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, in->overlay, in->hud_card);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos         = IG_POS_ABSOLUTE;
        li.dir         = IG_DIR_ROW;
        li.align_items = IG_CENTER;
        li.gap_x       = ig_rem(0.55f);
        li.inset_x     = ig_rem(0.75f);
        li.inset_y     = ig_rem(0.75f);
        li.pad         = ig_pad_xy_rem(0.75f, 0.45f);
        li.max_w       = ig_rem(46.0f);
        ig_node_set_layout(ctx, in->hud_card, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind          = IG_BG_SOLID;
        st.bg_tok           = IG_TOK_SURFACE_POPOVER;
        st.border_w         = 1.0f;
        st.border_tok       = IG_TOK_BORDER_SUBTLE;
        st.radius           = ig_radii_all(ctx->tokens.rad_md);
        st.elev             = IG_ELEV_3;
        st.inner_rim        = 0.15f;
        /* Keep Inspector HUD pill crisp opaque popover (0 extra full-screen Kawase blur passes at z=960) */
        st.pointer_events   = IG_PE_AUTO;
        ig_node_set_style(ctx, in->hud_card, &st);
    }
    IG_MOUNT(ctx, in->hud_card) {
        in->hud_txt = ig_build_text(ctx, "Inspector Active", &(const ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
            .wrap = true, .non_selectable = true,
        });
        ig_node_set_pointer_events(ctx, in->hud_txt, IG_PE_NONE);
        {
            uint32_t tidx = 0u;
            if (ig_node_resolve(ctx, in->hud_txt, &tidx)) {
                ctx->nodes.layout_hot[tidx].flex_shrink = 1.0f;
                ig_layout_ext_t *tlx = ig_node_layout_ext_ensure(ctx, tidx);
                if (tlx) tlx->min_w = ig_px(0.0f);
            }
        }
        in->hud_close_btn = ig_build_icon_button_plain_(ctx, &(const ig_icon_btn_t){
            .icon       = IG_ICON_CLOSE,
            .a11y_label = "Close Element Inspector",
            .variant    = IG_BTN_GHOST,
            .on_click   = insp_on_close_btn,
            .ud         = in,
        });
        {
            uint32_t bidx = 0u;
            if (ig_node_resolve(ctx, in->hud_close_btn, &bidx)) {
                ctx->nodes.layout_hot[bidx].flex_shrink = 0.0f;
                ig_layout_ext_t *blx = ig_node_layout_ext_ensure(ctx, bidx);
                if (blx) {
                    blx->min_w = ig_rem(2.4f);
                    blx->min_h = ig_rem(2.4f);
                }
            }
        }
    }
    insp_position_hud(in, false);

    in->key_lid   = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN,      true,  insp_key_cap,   in);
    in->move_lid  = ig_node_on(ctx, wroot, IG_EV_POINTER_MOVE,  true,  insp_move_cap,  in);
    in->down_lid  = ig_node_on(ctx, wroot, IG_EV_POINTER_DOWN,  true,  insp_down_cap,  in);
    in->leave_lid = ig_node_on(ctx, wroot, IG_EV_POINTER_LEAVE, false, insp_leave_win, in);
    ctx->inspector_ptr          = in;
    ctx->inspector_intercept_fn = ig_inspector_should_intercept;
    ig_on_cleanup(ctx, insp_cleanup, in);
    return in;
}

void ig_inspector_set_enabled(ig_inspector_t *insp, bool enabled) {
    if (!insp || !insp->ctx || !ig_node_is_alive(insp->ctx, insp->overlay)) return;
    if (insp->enabled == enabled) {
        if (!enabled) {
            insp->pinned  = IG_NODE_NULL;
            insp->hovered = IG_NODE_NULL;
            ig_node_set_display(insp->ctx, insp->hl_box,    IG_DISPLAY_NONE);
            ig_node_set_display(insp->ctx, insp->pin_box,   IG_DISPLAY_NONE);
            ig_node_set_display(insp->ctx, insp->hover_tag, IG_DISPLAY_NONE);
            ig_node_set_display(insp->ctx, insp->overlay,   IG_DISPLAY_NONE);
        }
        return;
    }
    insp->enabled = enabled;
    ig_comp_ovl_set_open(insp->ctx, IG_OVL_INSPECTOR, &insp->ovl_counted, enabled);
    if (!enabled) {
        bool had_ovl_focus = ig_comp_node_is_descendant_of(insp->ctx, ig_focus_get(insp->ctx), insp->overlay);
        ig_node_t restore_tgt = insp->prev_focus;
        insp->prev_focus      = IG_NODE_NULL;
        insp->pinned          = IG_NODE_NULL;
        insp->hovered         = IG_NODE_NULL;
        insp->pin_shown       = false;
        insp->last_hud_txt[0] = '\0';
        memset(&insp->last_pin_vis, 0, sizeof(insp->last_pin_vis));
        ig_node_set_display(insp->ctx, insp->hl_box,    IG_DISPLAY_NONE);
        ig_node_set_display(insp->ctx, insp->pin_box,   IG_DISPLAY_NONE);
        ig_node_set_display(insp->ctx, insp->hover_tag, IG_DISPLAY_NONE);
        ig_node_set_display(insp->ctx, insp->overlay,   IG_DISPLAY_NONE);
        if (had_ovl_focus || ig_node_is_null(ig_focus_get(insp->ctx))) {
            if (ig_node_is_alive(insp->ctx, restore_tgt) &&
                ig_node_is_effectively_visible(insp->ctx, restore_tgt)) {
                ig_focus_set(insp->ctx, restore_tgt);
            } else if (had_ovl_focus) {
                (void)ig_focus_first_in(insp->ctx, insp->win_root);
            }
        }
    } else {
        ig_node_t cur_foc = ig_focus_get(insp->ctx);
        if (ig_node_is_alive(insp->ctx, cur_foc) &&
            !ig_comp_node_is_descendant_of(insp->ctx, cur_foc, insp->overlay)) {
            insp->prev_focus = cur_foc;
        } else {
            insp->prev_focus = IG_NODE_NULL;
        }
        insp->pinned          = IG_NODE_NULL;
        insp->pin_shown       = false;
        insp->last_hud_txt[0] = '\0';
        memset(&insp->last_pin_vis, 0, sizeof(insp->last_pin_vis));
        ig_node_t hov = ig_hovered_node(insp->ctx);
        if (ig_node_is_alive(insp->ctx, hov) &&
            ig_comp_node_is_descendant_of(insp->ctx, hov, insp->win_root) &&
            !insp_is_ignored(insp, hov)) {
            insp->hovered = hov;
        } else {
            insp->hovered = IG_NODE_NULL;
        }
        ig_node_set_display(insp->ctx, insp->overlay, IG_DISPLAY_FLEX);
        insp_update_visual(insp);
    }
    if (!ig_sig_is_null(insp->enabled_sig)) {
        ig_sig_set_bool(insp->ctx, insp->enabled_sig, enabled);
    }
}

void ig_inspector_toggle(ig_inspector_t *insp) {
    if (insp) ig_inspector_set_enabled(insp, !insp->enabled);
}

bool ig_inspector_is_enabled(const ig_inspector_t *insp) { return insp ? insp->enabled : false; }

ig_sig_t ig_inspector_enabled_signal(const ig_inspector_t *insp) {
    return insp ? insp->enabled_sig : IG_SIG_NULL;
}

void ig_inspector_set_ignore_root(ig_inspector_t *insp, ig_node_t ignore_root) {
    if (!insp) return;
    insp->ignore_root = ignore_root;
    if (insp->enabled) {
        bool changed = false;
        if (!ig_node_is_null(insp->hovered) && insp_is_ignored(insp, insp->hovered)) {
            insp->hovered = IG_NODE_NULL;
            changed = true;
        }
        if (!ig_node_is_null(insp->pinned) && insp_is_ignored(insp, insp->pinned)) {
            insp->pinned = IG_NODE_NULL;
            changed = true;
        }
        if (changed) insp_update_visual(insp);
    }
}

void ig_inspector_pin(ig_inspector_t *insp, ig_node_t node) {
    if (!insp) return;
    insp->pinned = (!ig_node_is_null(node) && !insp_is_ignored(insp, node)) ? node : IG_NODE_NULL;
    if (insp->enabled) insp_update_visual(insp);
}

ig_node_t ig_inspector_pinned(const ig_inspector_t *insp) { return insp ? insp->pinned : IG_NODE_NULL; }
ig_node_t ig_inspector_hovered(const ig_inspector_t *insp) { return insp ? insp->hovered : IG_NODE_NULL; }

ig_inspector_t *ig_ctx_inspector(const ig_ctx_t *ctx) {
    return ctx ? (ig_inspector_t *)ctx->inspector_ptr : NULL;
}

bool ig_inspector_dump_json(const ig_ctx_t *ctx, const ig_inspector_t *insp, ig_str_buf_t *out) {
    if (!ctx || !out) return false;
    ig_str_buf_clear(out);
    ig_node_t target = IG_NODE_NULL;
    bool enabled = false;
    bool is_pinned = false;
    if (insp) {
        enabled = insp->enabled;
        if (ig_node_is_alive(ctx, insp->pinned))       { target = insp->pinned; is_pinned = true; }
        else if (ig_node_is_alive(ctx, insp->hovered)) { target = insp->hovered; }
    }
    if (ig_node_is_null(target)) target = ig_hovered_node(ctx);
    if (ig_node_is_null(target)) target = ig_focus_get(ctx);

    ig_rect_t r = ig_node_rect(ctx, target);
    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    (void)ig_a11y_get_info(ctx, target, &ai);
    char buf[256];
    snprintf(buf, sizeof(buf),
             "{\"ok\":true,\"enabled\":%s,\"pinned\":%s,\"node\":%u,\"kind\":\"%s\",\"role\":\"%s\","
             "\"rect\":[%.1f,%.1f,%.1f,%.1f],\"label\":\"",
             enabled ? "true" : "false", is_pinned ? "true" : "false",
             target.raw, node_kind_name(ig_node_kind(ctx, target)),
             ig_a11y_role_name(ai.role),
             (double)r.x, (double)r.y, (double)r.w, (double)r.h);
    ig_str_buf_append_cstr(out, buf);
    for (const unsigned char *p = (const unsigned char *)(ai.label ? ai.label : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            ig_str_buf_append(out, esc, 2u);
        } else if (*p == '\n') {
            ig_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            ig_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            ig_str_buf_append_cstr(out, "\\t");
        } else if (*p == '\b') {
            ig_str_buf_append_cstr(out, "\\b");
        } else if (*p == '\f') {
            ig_str_buf_append_cstr(out, "\\f");
        } else if (*p < 0x20u) {
            char u[8];
            snprintf(u, sizeof(u), "\\u%04x", (unsigned)*p);
            ig_str_buf_append_cstr(out, u);
        } else {
            char ch = (char)*p;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    ig_str_buf_append_cstr(out, "\"}");
    return true;
}


ig_inspector_t *ig_win_inspector(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_inspector[widx]) return (ig_inspector_t *)ctx->wins.svc_inspector[widx];
    ig_scope_t sc = ig_comp_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_inspector_t *svc = ig_inspector_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_inspector[widx] = svc;
    return svc;
}
