#include "ig_w4_internal.h"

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

    ig_node_t wrap = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_rem(sz_rem), .h = ig_rem(sz_rem), .no_shrink = true,
        .role       = is_dec ? IG_A11Y_ROLE_NONE : IG_A11Y_ROLE_IMAGE,
        .a11y_label = albl,
    });
    if (ig_node_is_null(wrap)) return wrap;
    if (is_dec) ig_a11y_set_states(ctx, wrap, IG_A11Y_STATE_HIDDEN, true);

    ig_builder_push(ctx, wrap);
    ig_node_t circle = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .bg_tok = IG_TOK_ACCENT, .radius_rem = rad_rem,
            .elev = IG_ELEV_1, .inner_rim = 0.14f,
    });
    ig_builder_push(ctx, circle);

    ig_node_t img_node = ig_build_image_plain_(ctx, spec ? spec->image : IG_IMAGE_NULL, &(const ig_image_spec_t){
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
        fb_node = ig_build_icon(ctx, ic, &(const ig_icon_spec_t){
            .size_rem = sz_rem * 0.45f, .fg_tok = IG_TOK_ACCENT_ON,
        });
    } else {
        ig_type_role_t tr = (sz_rem < 2.3f) ? IG_TYPE_SMALL : (sz_rem > 3.2f ? IG_TYPE_H3 : IG_TYPE_BODY);
        fb_node = ig_build_text(ctx, init_str, &(const ig_text_t){
            .role = tr, .fg_tok = IG_TOK_ACCENT_ON, .non_selectable = true,
        });
    }
    ig_builder_pop(ctx);

    /* Optional status indicator dot at bottom-right */
    float dot_rem = fmaxf(0.55f, sz_rem * 0.25f);
    ig_node_t dot_lane = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .align_x = IG_END, .align_y = IG_END,
        .z_index = 2,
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
    ig_node_t dot = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_rem(dot_rem), .h = ig_rem(dot_rem), .no_shrink = true,
        .bg_tok = IG_TOK_SUCCESS_FG, .border_tok = IG_TOK_SURFACE_BASE,
                    .border_w = 1.5f, .radius_rem = dot_rem * 0.5f,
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

