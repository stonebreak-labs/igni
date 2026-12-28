/*
 * src/core/ig_builder_media.h — Icon, Image, Spacer & Switch Builder Helpers
 *
 * Included by src/core/ig_builder.c to keep every translation unit modular (<= 1000 lines).
 */
#ifndef IG_BUILDER_MEDIA_H
#define IG_BUILDER_MEDIA_H

ig_node_t ig_build_icon(ig_ctx_t *ctx, ig_icon_t icon, const ig_icon_spec_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_ICON);
    if (ig_node_is_null(node)) return node;
    float sz = (spec && spec->size_rem > 0.0f) ? spec->size_rem : 1.15f;
    ig_color_tok_t tok = (spec && (spec->fg_tok != IG_TOK_NONE || spec->fg_color.a > 0.0f))
                        ? spec->fg_tok : IG_TOK_FG_PRIMARY;
    ig_rgba_t col = spec ? spec->fg_color : ig_rgba(0, 0, 0, 0);
    ig_node_set_icon(ctx, node, icon, sz, tok, col);
    if (spec && (spec->show_from_bp || spec->show_until_bp)) {
        uint32_t idx = 0u;
        if (ig_node_resolve(ctx, node, &idx)) {
            ctx->nodes.layout_hot[idx].show_from_bp  = spec->show_from_bp;
            ctx->nodes.layout_hot[idx].show_until_bp = spec->show_until_bp;
        }
    }
    uint32_t iidx = 0u;
    if (ig_node_resolve(ctx, node, &iidx)) ctx->nodes.layout_hot[iidx].flex_shrink = 0.0f;
    return node;
}

typedef struct {
    ig_node_t      node;
    ig_sig_t       image_sig;
    ig_rgba_t      tint;
    ig_image_fit_t fit;
    bool           dimmed;
    float          blur_px;
    float          saturation;
    bool           has_saturation;
} ig_img_rt_t;

static void ig_img_apply_fx(ig_ctx_t *ctx, ig_node_t node, const ig_img_rt_t *rt) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return;
    ig_node_content_t *c = ig_node_content_mut_if(ctx, idx);
    if (!c) return;
    c->image_blur_px = rt->blur_px > 0.0f ? rt->blur_px : 0.0f;
    if (rt->has_saturation || rt->saturation > 0.0f) {
        c->image_saturation = ig_clampf(rt->saturation, 0.0f, 3.0f);
        c->image_has_sat    = true;
    }
}

static void ig_img_sync_sig(ig_ctx_t *ctx, void *ud) {
    ig_img_rt_t *rt = (ig_img_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->node)) return;
    uint32_t id = (uint32_t)ig_sig_get_i32(ctx, rt->image_sig);
    ig_node_set_image(ctx, rt->node, id, rt->tint, rt->fit, rt->dimmed);
    ig_img_apply_fx(ctx, rt->node, rt);
}

ig_node_t ig_build_image_plain_(ig_ctx_t *ctx, uint32_t img_id, const ig_image_spec_t *spec) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_IMAGE);
    if (ig_node_is_null(node)) return node;
    if (spec) {
        ig_layout_in_t li = ig_layout_in_default();
        li.width        = spec->w;
        li.height       = spec->h;
        li.pos          = spec->pos;
        li.inset        = spec->inset;
        li.aspect_ratio = spec->aspect_ratio;
        ig_node_set_layout(ctx, node, &li);
        if (spec->radius_rem > 0.0f || spec->pointer_events != IG_PE_AUTO || spec->z_index != 0) {
            ig_style_t st = ig_style_default();
            if (spec->radius_rem > 0.0f) {
                st.radius = ig_radii_all(spec->radius_rem * ctx->tokens.rem_px);
            }
            st.pointer_events = spec->pointer_events;
            st.z_index        = spec->z_index;
            ig_node_set_style(ctx, node, &st);
        }
        uint32_t init_id = img_id;
        if (init_id == 0u && !ig_sig_is_null(spec->image_sig)) {
            init_id = (uint32_t)ig_sig_get_i32(ctx, spec->image_sig);
        }
        ig_node_set_image(ctx, node, init_id, spec->tint, spec->fit, spec->dimmed);
        if (spec->blur_px > 0.0f || spec->has_saturation || spec->saturation > 0.0f) {
            uint32_t idx = 0u;
            if (ig_node_resolve(ctx, node, &idx)) {
                ig_node_content_t *c = ig_node_content_mut_if(ctx, idx);
                if (c) {
                    c->image_blur_px = spec->blur_px > 0.0f ? spec->blur_px : 0.0f;
                    if (spec->has_saturation || spec->saturation > 0.0f) {
                        c->image_saturation = ig_clampf(spec->saturation, 0.0f, 3.0f);
                        c->image_has_sat    = true;
                    }
                }
            }
        }
        if (spec->decorative) {
            ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_NONE);
            ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, true);
        } else {
            const char *lbl = (spec->alt && spec->alt[0]) ? spec->alt : spec->a11y_label;
            if (lbl && lbl[0]) {
                ig_a11y_set_role(ctx, node, IG_A11Y_ROLE_IMAGE);
                ig_a11y_set_label(ctx, node, lbl);
            }
        }
        if (!ig_sig_is_null(spec->image_sig)) {
            ig_img_rt_t *rt = (ig_img_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_img_rt_t));
            if (rt) {
                rt->node           = node;
                rt->image_sig      = spec->image_sig;
                rt->tint           = spec->tint;
                rt->fit            = spec->fit;
                rt->dimmed         = spec->dimmed;
                rt->blur_px        = spec->blur_px;
                rt->saturation     = spec->saturation;
                rt->has_saturation = spec->has_saturation;
                ig_effect_create(ctx, ig_img_sync_sig, rt);
            }
        }
    } else {
        ig_node_set_image(ctx, node, img_id, ig_rgba(1, 1, 1, 1), IG_FIT_CONTAIN, false);
    }
    return node;
}

ig_node_t (ig_build_image)(ig_ctx_t *ctx, uint32_t img_id, const ig_image_spec_t *spec) {
    if (spec && spec->pos == IG_POS_STICKY) ig_sticky_register_(ctx);
    return ig_build_image_plain_(ctx, img_id, spec);
}

ig_node_t ig_build_spacer(ig_ctx_t *ctx) {
    ig_node_t node = ig_attach_new(ctx, IG_NODE_BOX);
    ig_layout_in_t li = ig_layout_in_default();
    li.flex_grow = 1.0f;
    ig_node_set_layout(ctx, node, &li);
    ig_node_set_pointer_events(ctx, node, IG_PE_NONE);
    return node;
}

/* ==================== Switch / Match Builder Helpers ==================== */

void ig_builder_switch_begin(ig_ctx_t *ctx, ig_sig_t key_sig) {
    if (!ctx) return;
    ctx->sw_key_sig    = key_sig;
    ctx->sw_case_count = 0u;
}

static void ig_builder_switch_add(ig_ctx_t *ctx, int32_t val, bool is_def, ig_mount_fn fn, void *ud) {
    if (!ctx) return;
    if (ctx->sw_case_count >= ctx->sw_case_cap) {
        uint32_t ncap = ctx->sw_case_cap ? ctx->sw_case_cap * 2u : 8u;
        ig_switch_case_t *nc = (ig_switch_case_t *)ig_mem_realloc(
            &ctx->alloc, ctx->sw_cases, (size_t)ncap * sizeof(ig_switch_case_t));
        if (!nc) return;
        ctx->sw_cases    = nc;
        ctx->sw_case_cap = ncap;
    }
    ig_switch_case_t *c = &ctx->sw_cases[ctx->sw_case_count++];
    c->match_val  = val;
    c->is_default = is_def;
    c->mount_fn   = fn;
    c->ud         = ud;
}

void ig_builder_switch_match(ig_ctx_t *ctx, int32_t val, ig_mount_fn fn, void *ud) {
    ig_builder_switch_add(ctx, val, false, fn, ud);
}

void ig_builder_switch_default(ig_ctx_t *ctx, ig_mount_fn fn, void *ud) {
    ig_builder_switch_add(ctx, 0, true, fn, ud);
}

void ig_builder_switch_end(ig_ctx_t *ctx) {
    if (!ctx) return;
    ctx->build_last = ig_switch(ctx, ig_builder_parent(ctx), ctx->sw_key_sig,
                                 ctx->sw_cases, ctx->sw_case_count);
    ctx->sw_case_count = 0u;
}

#endif /* IG_BUILDER_MEDIA_H */
