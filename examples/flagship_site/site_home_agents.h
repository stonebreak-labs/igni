#ifndef IGNI_FLAGSHIP_SITE_HOME_AGENTS_H
#define IGNI_FLAGSHIP_SITE_HOME_AGENTS_H

#include "site_state.h"
#include "site_benchmarks_data.h"

/* ==================== Home AI Coding Agents & Bundled Skills Panel ==================== */

#define HOME_IGNI_AGENT_COUNT 10u

typedef struct {
    ig_node_t chips[HOME_IGNI_AGENT_COUNT];
    ig_node_t vec_a[HOME_IGNI_AGENT_COUNT];
    ig_node_t vec_b[HOME_IGNI_AGENT_COUNT];
    ig_sig_t  hovered;
} home_igni_agents_rt_t;

typedef struct {
    home_igni_agents_rt_t *rt;
    int32_t                idx;
} home_igni_agent_hover_ud_t;

typedef struct {
    site_app_t *app;
    const char *skill;
} home_igni_skill_ud_t;

static const char k_home_agent_prompt[] =
    "Read https://igni.stonebreak.dev/llms.txt, then build my pure-C11 Igni app using "
    "the Golden 3-Command Loop: igni index -> igni build / igni workbench --live -> "
    "igni check --stress-text (with <igni/short.h> and 1 contact_sheet.png).";

static void home_igni_copy_prompt_(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx) return;
    ig_clipboard_set(ev->ctx, k_home_agent_prompt, sizeof(k_home_agent_prompt) - 1u);
    if (app && app->toasts) {
        ig_toast_push(app->toasts, "Copied agent prompt to clipboard", IG_TONE_ACCENT, 1800u);
    }
}

static void home_igni_open_skill_(ig_ev_t *ev, void *ud) {
    home_igni_skill_ud_t *su = (home_igni_skill_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->skill) return;
    char url[192];
    int n = snprintf(url, sizeof(url),
                     "https://github.com/stonebreak-labs/igni/blob/main/skills/%s/SKILL.md",
                     su->skill);
    if (n <= 0 || (size_t)n >= sizeof(url)) return;
    if (!ig_open_url(ev->ctx, url)) {
        ig_clipboard_set(ev->ctx, url, (size_t)n);
        if (su->app && su->app->toasts) {
            ig_toast_push(su->app->toasts, "Copied skill URL to clipboard", IG_TONE_ACCENT, 1800u);
        }
    }
}

static void home_igni_agent_on_enter_(ig_ev_t *ev, void *ud) {
    home_igni_agent_hover_ud_t *h = (home_igni_agent_hover_ud_t *)ud;
    if (!ev || !ev->ctx || !h || !h->rt) return;
    ig_sig_set_i32(ev->ctx, h->rt->hovered, h->idx);
}

static void home_igni_agent_on_leave_(ig_ev_t *ev, void *ud) {
    home_igni_agent_hover_ud_t *h = (home_igni_agent_hover_ud_t *)ud;
    if (!ev || !ev->ctx || !h || !h->rt) return;
    if (ig_sig_get_i32(ev->ctx, h->rt->hovered) == h->idx) {
        ig_sig_set_i32(ev->ctx, h->rt->hovered, -1);
    }
}

static void home_igni_paint_agent_mark_(ig_ctx_t *ctx, uint32_t idx,
                                        ig_node_t va, ig_node_t vb,
                                        ig_rgba_t ink, float rem_scale) {
    const ig_rgba_t clear = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    ig_path_t pa, pb;
    ig_path_init(&pa, ig_alloc_default());
    ig_path_init(&pb, ig_alloc_default());

    ig_rgba_t fa = clear, sa = clear;
    float      swa = 0.0f;
    ig_rgba_t fb = clear, sb = clear;
    float      swb = 0.0f;

    switch (idx) {
        case 0u: {
            /* 1. Antigravity — exact Omarchy agy.svg 6-cubic arch silhouette */
            ig_path_move_to(&pa, 18.931f, 19.283f);
            ig_path_cubic_to(&pa, 19.878f, 19.994f, 21.300f, 19.520f, 19.997f, 18.217f);
            ig_path_cubic_to(&pa, 16.087f, 14.425f, 16.917f,  4.000f, 12.059f,  4.000f);
            ig_path_cubic_to(&pa,  7.202f,  4.000f,  8.031f, 14.425f,  4.122f, 18.217f);
            ig_path_cubic_to(&pa,  2.700f, 19.638f,  4.240f, 19.994f,  5.188f, 19.283f);
            ig_path_cubic_to(&pa,  8.860f, 16.795f,  8.624f, 12.412f, 12.059f, 12.412f);
            ig_path_cubic_to(&pa, 15.495f, 12.412f, 15.258f, 16.795f, 18.931f, 19.283f);
            ig_path_close(&pa);
            fa = ink;
            break;
        }
        case 1u: {
            /* 2. Claude Code — crisp 8-ray geometric starburst */
            const float rc = 8.6f;
            const float rd = 7.7f * 0.70710678f;
            ig_path_move_to(&pa, 12.0f - rc, 12.0f); ig_path_line_to(&pa, 12.0f + rc, 12.0f);
            ig_path_move_to(&pa, 12.0f, 12.0f - rc); ig_path_line_to(&pa, 12.0f, 12.0f + rc);
            ig_path_move_to(&pa, 12.0f - rd, 12.0f - rd); ig_path_line_to(&pa, 12.0f + rd, 12.0f + rd);
            ig_path_move_to(&pa, 12.0f + rd, 12.0f - rd); ig_path_line_to(&pa, 12.0f - rd, 12.0f + rd);
            sa  = ink;
            swa = 1.90f * rem_scale;
            ig_path_circle(&pb, 12.0f, 12.0f, 2.0f);
            fb = ink;
            break;
        }
        case 2u: {
            /* 3. Codex — crisp 6-lobe hexagonal interlocking knot */
            const float pi    = 3.14159265f;
            const float d     = 4.10f;
            const float r     = 4.45f;
            const float r_in  = (r - 0.5f * d) / 0.86602540f;
            const float alpha = 1.09211f;
            for (int k = 0; k < 6; k++) {
                float a   = (float)k * (pi / 3.0f) - (pi * 0.5f);
                float cx  = 12.0f + d * cosf(a);
                float cy  = 12.0f + d * sinf(a);
                float av  = a + (5.0f * pi / 6.0f);
                float a0  = a + (2.0f * pi / 3.0f);
                float a1  = a - ((2.0f * pi / 3.0f) - alpha);
                float vx  = 12.0f + r_in * cosf(av);
                float vy  = 12.0f + r_in * sinf(av);
                float px  = cx + r * cosf(a0);
                float py  = cy + r * sinf(a0);
                ig_path_move_to(&pa, vx, vy);
                ig_path_line_to(&pa, px, py);
                ig_path_arc(&pa, cx, cy, r, a0, a1, false);
            }
            sa  = ink;
            swa = 1.48f * rem_scale;
            break;
        }
        case 3u: {
            /* 4. Gemini CLI — crisp 4-point concave diamond star */
            ig_path_move_to(&pa, 12.0f, 2.8f);
            ig_path_cubic_to(&pa, 12.0f, 8.2f, 15.8f, 12.0f, 21.2f, 12.0f);
            ig_path_cubic_to(&pa, 15.8f, 12.0f, 12.0f, 15.8f, 12.0f, 21.2f);
            ig_path_cubic_to(&pa, 12.0f, 15.8f, 8.2f, 12.0f, 2.8f, 12.0f);
            ig_path_cubic_to(&pa, 8.2f, 12.0f, 12.0f, 8.2f, 12.0f, 2.8f);
            ig_path_close(&pa);
            fa = ink;
            break;
        }
        case 4u: {
            /* 5. OpenCode — crisp geometric square-bracketed >_ terminal mark */
            ig_path_move_to(&pa, 6.4f, 4.4f);
            ig_path_line_to(&pa, 3.4f, 4.4f);
            ig_path_line_to(&pa, 3.4f, 19.6f);
            ig_path_line_to(&pa, 6.4f, 19.6f);
            ig_path_move_to(&pa, 17.6f, 4.4f);
            ig_path_line_to(&pa, 20.6f, 4.4f);
            ig_path_line_to(&pa, 20.6f, 19.6f);
            ig_path_line_to(&pa, 17.6f, 19.6f);
            ig_path_move_to(&pa, 7.6f, 8.8f);
            ig_path_line_to(&pa, 11.2f, 12.0f);
            ig_path_line_to(&pa, 7.6f, 15.2f);
            ig_path_move_to(&pa, 12.6f, 15.2f);
            ig_path_line_to(&pa, 16.4f, 15.2f);
            sa  = ink;
            swa = 1.75f * rem_scale;
            break;
        }
        case 5u: {
            /* 6. Cursor — crisp faceted isometric cube / angled cursor prism */
            ig_path_move_to(&pa, 12.0f, 3.0f);
            ig_path_line_to(&pa, 19.8f, 7.5f);
            ig_path_line_to(&pa, 12.0f, 12.0f);
            ig_path_close(&pa);
            fa = ink;

            ig_path_move_to(&pb, 12.0f, 3.0f);
            ig_path_line_to(&pb, 19.8f, 7.5f);
            ig_path_line_to(&pb, 19.8f, 16.5f);
            ig_path_line_to(&pb, 12.0f, 21.0f);
            ig_path_line_to(&pb, 4.2f, 16.5f);
            ig_path_line_to(&pb, 4.2f, 7.5f);
            ig_path_close(&pb);
            ig_path_move_to(&pb, 4.2f, 7.5f);  ig_path_line_to(&pb, 12.0f, 12.0f);
            ig_path_move_to(&pb, 19.8f, 7.5f); ig_path_line_to(&pb, 12.0f, 12.0f);
            ig_path_move_to(&pb, 12.0f, 12.0f); ig_path_line_to(&pb, 12.0f, 21.0f);
            sb  = ink;
            swb = 1.60f * rem_scale;
            break;
        }
        case 6u: {
            /* 7. Grok — crisp circle intersected by a bold diagonal slash */
            ig_path_circle(&pa, 12.0f, 12.0f, 6.5f);
            sa  = ink;
            swa = 1.80f * rem_scale;
            ig_path_move_to(&pb, 4.0f, 20.0f);
            ig_path_line_to(&pb, 20.0f, 4.0f);
            sb  = ink;
            swb = 2.25f * rem_scale;
            break;
        }
        case 7u: {
            /* 8. GitHub Copilot — crisp rounded visor/goggles silhouette with two eye lenses */
            ig_path_rounded_rect(&pa, 3.0f, 7.4f, 18.0f, 10.2f, 4.5f);
            ig_path_move_to(&pa, 7.0f, 7.4f);
            ig_path_cubic_to(&pa, 7.8f, 4.4f, 16.2f, 4.4f, 17.0f, 7.4f);
            sa  = ink;
            swa = 1.72f * rem_scale;
            ig_path_move_to(&pb, 8.9f, 11.1f);  ig_path_line_to(&pb, 8.9f, 13.9f);
            ig_path_move_to(&pb, 15.1f, 11.1f); ig_path_line_to(&pb, 15.1f, 13.9f);
            sb  = ink;
            swb = 2.20f * rem_scale;
            break;
        }
        case 8u: {
            /* 9. Amp — crisp sharp geometric lightning bolt */
            ig_path_move_to(&pa, 13.6f, 2.8f);
            ig_path_line_to(&pa, 5.0f, 13.3f);
            ig_path_line_to(&pa, 11.3f, 13.3f);
            ig_path_line_to(&pa, 10.4f, 21.2f);
            ig_path_line_to(&pa, 19.0f, 10.7f);
            ig_path_line_to(&pa, 12.7f, 10.7f);
            ig_path_close(&pa);
            fa = ink;
            break;
        }
        case 9u:
        default: {
            /* 10. Pi — crisp geometric pi glyph */
            ig_path_move_to(&pa, 4.4f, 8.0f);
            ig_path_quad_to(&pa, 5.4f, 6.4f, 7.2f, 6.4f);
            ig_path_line_to(&pa, 19.4f, 6.4f);
            ig_path_move_to(&pa, 8.8f, 6.4f);
            ig_path_line_to(&pa, 8.8f, 15.6f);
            ig_path_quad_to(&pa, 8.8f, 18.2f, 7.0f, 18.8f);
            ig_path_move_to(&pa, 15.2f, 6.4f);
            ig_path_line_to(&pa, 15.2f, 16.0f);
            ig_path_quad_to(&pa, 15.2f, 18.8f, 17.4f, 18.8f);
            ig_path_quad_to(&pa, 18.8f, 18.8f, 19.4f, 17.8f);
            sa  = ink;
            swa = 1.92f * rem_scale;
            break;
        }
    }

    if (ig_node_is_alive(ctx, va)) {
        ig_node_set_vector(ctx, va, pa.cmds, pa.count, fa, sa, swa);
        ig_node_set_vector_viewbox(ctx, va, 24.0f, 24.0f);
    }
    if (ig_node_is_alive(ctx, vb)) {
        ig_node_set_vector(ctx, vb, pb.cmds, pb.count, fb, sb, swb);
        ig_node_set_vector_viewbox(ctx, vb, 24.0f, 24.0f);
    }

    ig_path_free(&pa);
    ig_path_free(&pb);
}

static void home_igni_agents_sync_(ig_ctx_t *ctx, void *ud) {
    home_igni_agents_rt_t *rt = (home_igni_agents_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!rt) return;
    int32_t hov = ig_sig_get_i32(ctx, rt->hovered);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!tok) return;

    float rem_scale = ig_clampf(tok->rem_px / 16.0f, 0.78f, 1.32f);
    ig_rgba_t rest_bg  = ig_rgba_over(tok->surface_card, tok->surface_base);
    ig_rgba_t hot_bg   = ig_rgba_over(tok->surface_elevated, tok->surface_base);
    ig_rgba_t ink_rest = ig_rgba_over(tok->fg_secondary, rest_bg);
    ig_rgba_t ink_hot  = ig_rgba_over(tok->fg_primary, hot_bg);
    ink_rest.a = 1.0f;
    ink_hot.a  = 1.0f;

    for (uint32_t i = 0u; i < HOME_IGNI_AGENT_COUNT; i++) {
        bool hot = (hov == (int32_t)i);
        if (ig_node_is_alive(ctx, rt->chips[i])) {
            ig_node_set_bg_tok(ctx, rt->chips[i],
                                hot ? IG_TOK_SURFACE_ELEVATED : IG_TOK_SURFACE_CARD);
        }
        ig_rgba_t ink = hot ? ink_hot : ink_rest;
        home_igni_paint_agent_mark_(ctx, i, rt->vec_a[i], rt->vec_b[i], ink, rem_scale);
    }
}

static ig_node_t site_home_mount_ext_link(ig_ctx_t *ctx, const char *label, const char *a11y_label,
                                          const char *href, ig_btn_variant_t variant, bool monospace,
                                          ig_ev_fn on_click, void *ud) {
    ig_ctx_t *_ig_ctx = ctx;
    ig_node_t btn = IG_BUTTON(&(ig_btn_t){
        .a11y_label = a11y_label,
        .href       = href,
        .variant    = variant,
        .tone       = IG_TONE_ACCENT,
        .on_click   = on_click,
        .ud         = ud,
    });
    ig_layout_in_t fli = *ig_node_get_layout(ctx, btn);
    fli.pad           = ig_pad_xy_rem(0.48f, monospace ? 0.22f : 0.16f);
    fli.gap_x         = ig_rem(0.28f);
    fli.align_items   = IG_CENTER;
    fli.min_w         = ig_rem(2.05f);
    fli.min_h         = ig_rem(2.05f);
    fli.max_w         = ig_pct(100.0f);
    fli.clip_overflow = true;
    ig_node_set_layout(ctx, btn, &fli);
    IG_INTO(btn) {
        IG_TEXT(label, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
            .monospace = monospace, .overflow = IG_TEXT_ELLIPSIS,
            .non_selectable = true,
        });
        IG_ICON(IG_ICON_EXTERNAL_LINK, &(ig_icon_spec_t){
            .size_rem = 0.74f, .fg_tok = IG_TOK_ACCENT_FG,
        });
    }
    return btn;
}

static ig_node_t site_home_mount_igni_agents(ig_ctx_t *ctx, site_app_t *app, ig_node_t parent, bool compact) {
    static const char *const k_skills[5] = {
        "igni-craft",
        "igni-components",
        "igni-shaders",
        "igni-testing",
        "igni-backends",
    };
    static const char *const k_agents[HOME_IGNI_AGENT_COUNT] = {
        "Antigravity",
        "Claude Code",
        "Codex",
        "Gemini CLI",
        "OpenCode",
        "Cursor",
        "Grok",
        "GitHub Copilot",
        "Amp",
        "Pi",
    };

    home_igni_agents_rt_t *rt = (home_igni_agents_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_igni_agents_rt_t));
    if (!rt) return IG_NODE_NULL;
    rt->hovered = ig_sig_i32(ctx, -1);

    ig_node_t card_node = IG_NODE_NULL;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.70f),
                        .pad = ig_pad_xy_rem(compact ? 0.65f : 1.05f, compact ? 0.75f : 0.95f),
                        .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.50f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "AI coding agents and bundled skills",
        }) {
            card_node = ig_builder_parent(ctx);
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.22f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Built for AI Coding Agents", &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_TEXT(
                    "All " IG_BENCH_TOOL_COUNT_STR " igni commands return structured JSON offline in milliseconds and ship with "
                    IG_BENCH_SKILL_COUNT_STR " built-in Agent Skills covering igni index, igni build, igni workbench --live, and igni check — "
                    "so coding agents write WCAG-clean, zero-overflow UI and verify every route in Live Studio or CI without guessing.",
                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }

            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f),
                            .pad = ig_pad_xy_rem(0.80f, 0.62f), .w = ig_pct(100.0f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.50f,
                            .elev = IG_ELEV_1, .inner_rim = 0.14f },
                .role   = IG_A11Y_ROLE_GROUP, .a11y_label = "Copyable AI agent prompt",
            }) {
                IG_ROW(&(ig_row_t){
                    .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f),
                }) {
                    IG_TEXT("AGENT PROMPT  \xC2\xB7  llms.txt", &(ig_text_t){
                        .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                        .monospace = true, .wrap = true, .non_selectable = true,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label      = "Copy prompt",
                        .a11y_label = "Copy AI agent prompt pointing to llms.txt",
                        .icon       = IG_ICON_COPY,
                        .variant    = IG_BTN_TINTED,
                        .tone       = IG_TONE_ACCENT,
                        .on_click   = home_igni_copy_prompt_,
                        .ud         = app,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .scroll_x = true },
                }) {
                    IG_TEXT(k_home_agent_prompt, &(ig_text_t){
                        .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                        .monospace = true, .wrap = true, .selectable = true,
                    });
                }
            }

            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                home_igni_skill_ud_t *suds = (home_igni_skill_ud_t *)ig_scope_calloc(
                    ctx, (size_t)(sizeof(k_skills) / sizeof(k_skills[0])), sizeof(home_igni_skill_ud_t));
                for (uint32_t s = 0u; s < (uint32_t)(sizeof(k_skills) / sizeof(k_skills[0])); s++) {
                    char tip_buf[96];
                    char url_buf[192];
                    snprintf(tip_buf, sizeof(tip_buf), "Open skills/%s/SKILL.md on GitHub", k_skills[s]);
                    snprintf(url_buf, sizeof(url_buf),
                             "https://github.com/stonebreak-labs/igni/blob/main/skills/%s/SKILL.md", k_skills[s]);
                    if (suds) {
                        suds[s].app   = app;
                        suds[s].skill = k_skills[s];
                    }
                    ig_node_t skill_link = site_home_mount_ext_link(
                        ctx, k_skills[s], tip_buf, url_buf, IG_BTN_SURFACE, true,
                        home_igni_open_skill_, suds ? &suds[s] : NULL);
                    if (app && app->tooltips) {
                        ig_tooltip_attach(app->tooltips, skill_link, tip_buf);
                    }
                }
            }

            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.55f), .wrap = true,
                            .align_y = IG_CENTER, .w = ig_pct(100.0f) },
                .role   = IG_A11Y_ROLE_GROUP, .a11y_label = "Supported AI coding agents",
            }) {
                for (uint32_t i = 0u; i < HOME_IGNI_AGENT_COUNT; i++) {
                    ig_node_t chip = IG_NODE_NULL;
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(2.15f), .h = ig_rem(2.15f),
                                    .min_w = ig_rem(2.15f), .min_h = ig_rem(2.15f),
                                    .no_shrink = true, .align_x = IG_CENTER, .align_y = IG_CENTER },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                        .role   = IG_A11Y_ROLE_IMAGE, .a11y_label = k_agents[i],
                    }) {
                        chip = ig_builder_parent(ctx);
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_rem(1.22f), .h = ig_rem(1.22f), .no_shrink = true },
                        }) {
                            ig_node_t wrap = ig_builder_parent(ctx);
                            ig_node_set_pointer_events(ctx, wrap, IG_PE_NONE);

                            ig_layout_in_t vli = ig_layout_in_default();
                            vli.pos     = IG_POS_ABSOLUTE;
                            vli.inset_x = ig_px(0.0f);
                            vli.inset_y = ig_px(0.0f);
                            vli.width   = ig_pct(100.0f);
                            vli.height  = ig_pct(100.0f);

                            ig_node_t va = ig_node_create(ctx, IG_NODE_VECTOR);
                            ig_node_append(ctx, wrap, va);
                            ig_node_set_layout(ctx, va, &vli);
                            ig_node_set_pointer_events(ctx, va, IG_PE_NONE);
                            rt->vec_a[i] = va;

                            if (i == 1u || i == 5u || i == 6u || i == 7u) {
                                ig_node_t vb = ig_node_create(ctx, IG_NODE_VECTOR);
                                ig_node_append(ctx, wrap, vb);
                                ig_node_set_layout(ctx, vb, &vli);
                                ig_node_set_pointer_events(ctx, vb, IG_PE_NONE);
                                rt->vec_b[i] = vb;
                            } else {
                                rt->vec_b[i] = IG_NODE_NULL;
                            }
                        }
                    }
                    rt->chips[i] = chip;
                    if (!ig_node_is_null(chip)) {
                        home_igni_agent_hover_ud_t *hud =
                            (home_igni_agent_hover_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(home_igni_agent_hover_ud_t));
                        if (hud) {
                            hud->rt  = rt;
                            hud->idx = (int32_t)i;
                            ig_node_on(ctx, chip, IG_EV_POINTER_ENTER, false, home_igni_agent_on_enter_, hud);
                            ig_node_on(ctx, chip, IG_EV_POINTER_LEAVE, false, home_igni_agent_on_leave_, hud);
                        }
                        if (app && app->tooltips) {
                            ig_tooltip_attach(app->tooltips, chip, k_agents[i]);
                        }
                    }
                }
            }
        }
    }

    (void)ig_effect_create(ctx, home_igni_agents_sync_, rt);
    return card_node;
}

#endif /* IGNI_FLAGSHIP_SITE_HOME_AGENTS_H */
