#ifndef IGNI_FLAGSHIP_SITE_VIEW_HOME_H
#define IGNI_FLAGSHIP_SITE_VIEW_HOME_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "../../tools/igni_cli_catalog.h"
#include "site_stonebreak_bg.h"
#include "site_home_playground.h"
#include "site_widget_blackhole.h"
#include "site_home_agents.h"

#include "site_home_craft.h"

static void home_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base     = ig_layout_stats(ctx).layout_pass_count;
    app->home_play_host_scope = ig_scope_current(ctx);
    ig_on_cleanup(ctx, home_unmount_cleanup, app);

    ig_sig_set_str(ctx, app->home_play_status, "Live");
    ig_sig_set_i32(ctx, app->home_play_tone, (int32_t)IG_TONE_ACCENT);
    ig_bp_t bp   = ig_node_breakpoint(ctx, parent);
    bool compact = (bp <= IG_BP_SM);

    home_bp_rt_t *bp_rt = (home_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_bp_rt_t));
    if (bp_rt) {
        bp_rt->app        = app;
        bp_rt->is_compact = compact;
    }

    IG_MOUNT(ctx, parent) {
        ig_node_t home_scroll_node = IG_NODE_NULL;
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = ig_pad_trbl_rem(0.0f, 0.0f, compact ? 2.0f : 3.25f, 0.0f),
        }) {
            home_scroll_node = ig_builder_parent(ctx);
            if (bp_rt) bp_rt->scroll_node = home_scroll_node;

            IG_COL(&(ig_col_t){ .gap = ig_rem(compact ? 1.85f : 2.85f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                if (bp_rt) bp_rt->outer_col = ig_builder_parent(ctx);

                /* ── TOP PADDED SECTION GROUP: 1. Hero + 2. Try Pure C11 Live ── */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                .gap = ig_rem(compact ? 2.0f : 3.25f),
                                .w = ig_pct(100.0f),
                                .pad = compact ? ig_pad_trbl_rem(1.0f, 0.55f, 0.0f, 0.55f)
                                               : ig_pad_trbl_rem(2.0f, 1.50f, 0.0f, 1.50f) },
                }) {
                    if (bp_rt) bp_rt->top_pad_col = ig_builder_parent(ctx);

                    /* ── 1. CENTERED FLOATING FROSTED HERO CARD ── */
                    home_hero_rt_t *hero_rt = (home_hero_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_hero_rt_t));
                    if (hero_rt) hero_rt->app = app;

                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                    .w = ig_pct(100.0f), .max_w = ig_rem(66.0f),
                                    .pad = compact ? ig_pad_xy_rem(1.10f, 1.45f)
                                                   : ig_pad_trbl_rem(2.30f, 3.00f, 1.85f, 3.00f),
                                    .gap = ig_rem(compact ? 0.95f : 1.25f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 1.0f, .elev = IG_ELEV_2,
                                    .inner_rim = 0.16f,
                                    .backdrop_blur = 28.0f, .glass_crystal = false },
                        .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Hero",
                    }) {
                        if (hero_rt) hero_rt->hero_glass = ig_builder_parent(ctx);
                        if (bp_rt)   bp_rt->hero_glass   = ig_builder_parent(ctx);

                        /* Centered Liquid-Glass Eyebrow Pill + Subtle Motion Toggle */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                        .gap = ig_rem(compact ? 0.26f : 0.40f),
                                        .pad = compact ? ig_pad_trbl_rem(0.18f, 0.25f, 0.18f, 0.52f)
                                                       : ig_pad_trbl_rem(0.22f, 0.35f, 0.22f, 0.72f),
                                        .max_w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 9.0f, .elev = IG_ELEV_1,
                                        .inner_rim = 0.18f, .tactile_sheen = true },
                        }) {
                            if (bp_rt) bp_rt->eyebrow_pill = ig_builder_parent(ctx);
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_rem(0.42f), .h = ig_rem(0.42f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                            }) {}
                            ig_node_t sb_link = IG_BUTTON(&(ig_btn_t){
                                .a11y_label = "Visit Stonebreak Labs (stonebreak.dev)",
                                .href       = "https://stonebreak.dev",
                                .variant    = IG_BTN_GHOST,
                                .tone       = IG_TONE_ACCENT,
                                .on_click   = home_on_open_stonebreak,
                                .ud         = app,
                            });
                            if (bp_rt) bp_rt->sb_link = sb_link;
                            {
                                ig_layout_in_t sbli = *ig_node_get_layout(ctx, sb_link);
                                sbli.pad           = ig_pad_xy_rem(compact ? 0.30f : 0.42f, 0.12f);
                                sbli.gap_x         = ig_rem(0.28f);
                                sbli.align_items   = IG_CENTER;
                                sbli.min_w         = ig_rem(2.05f);
                                sbli.min_h         = ig_rem(2.05f);
                                sbli.clip_overflow = true;
                                ig_node_set_layout(ctx, sb_link, &sbli);
                                ig_style_t sbst = *ig_node_get_style(ctx, sb_link);
                                sbst.radius = ig_radii_all(99.0f);
                                ig_node_set_style(ctx, sb_link, &sbst);
                                IG_INTO(sb_link) {
                                    IG_TEXT("STONEBREAK LABS", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                        .monospace = true, .align = IG_TEXT_CENTER,
                                        .non_selectable = true,
                                        .show_from_bp = IG_FROM_BP(IG_BP_MD),
                                    });
                                    IG_TEXT("STONEBREAK", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                        .monospace = true, .align = IG_TEXT_CENTER,
                                        .non_selectable = true, .overflow = IG_TEXT_ELLIPSIS,
                                        .show_until_bp = IG_UNTIL_BP(IG_BP_SM),
                                    });
                                    IG_ICON(IG_ICON_EXTERNAL_LINK, &(ig_icon_spec_t){
                                        .size_rem = 0.76f, .fg_tok = IG_TOK_ACCENT_FG,
                                    });
                                }
                            }
                            if (app->tooltips) {
                                ig_tooltip_attach(app->tooltips, sb_link,
                                                   "Visit Stonebreak Labs (stonebreak.dev)");
                            }
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_px(1.0f), .h = ig_rem(0.75f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.85f },
                            }) {}
                            IG_TEXT(IGNI_VERSION_TAG, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                .monospace = true, .align = IG_TEXT_CENTER,
                                .no_shrink = true,
                            });
                            ig_node_t mbtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                                .icon       = IG_ICON_PAUSE,
                                .a11y_label = "Pause ambient backdrop drift",
                                .tooltip    = "Pause or resume ambient backdrop drift (0% idle CPU when paused)",
                                .variant    = IG_BTN_GHOST,
                                .on_click   = home_bg_on_toggle,
                                .ud         = app,
                            });
                            {
                                ig_layout_in_t mli = *ig_node_get_layout(ctx, mbtn);
                                mli.pad         = ig_pad_rem(0.24f);
                                mli.min_w       = ig_rem(2.05f);
                                mli.min_h       = ig_rem(2.05f);
                                mli.flex_shrink = 0.0f;
                                ig_node_set_layout(ctx, mbtn, &mli);
                                ig_style_t mst = *ig_node_get_style(ctx, mbtn);
                                mst.radius = ig_radii_all(99.0f);
                                ig_node_set_style(ctx, mbtn, &mst);
                            }
                            if (hero_rt) hero_rt->motion_btn = mbtn;
                            if (app->tooltips) {
                                ig_tooltip_attach(app->tooltips, mbtn,
                                                   "Toggle gentle ambient backdrop drift (0% idle CPU when paused)");
                            }
                        }

                        /* Centered Giant Display Headline + 3-Beat Stonebreak Payoff Line */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                        .gap = ig_rem(compact ? 0.35f : 0.50f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(58.0f) },
                        }) {
                            if (bp_rt) bp_rt->hero_title_col = ig_builder_parent(ctx);

                            ig_node_t h_title_lg = IG_TEXT(
                                k_home_hero_h1,
                                &(ig_text_t){ .role = IG_TYPE_DISPLAY, .fg_tok = IG_TOK_FG_PRIMARY,
                                               .wrap = true, .align = IG_TEXT_CENTER,
                                               .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                            ig_a11y_set_role(ctx, h_title_lg, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, h_title_lg, 1u);

                            ig_node_t h_title_sm = IG_TEXT(
                                k_home_hero_h1,
                                &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY,
                                               .wrap = true, .align = IG_TEXT_CENTER,
                                               .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
                            ig_a11y_set_role(ctx, h_title_sm, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, h_title_sm, 1u);

                            static const char k_sub_p0[] = "Compiles in ";
                            static const char k_sub_w1[] = "milliseconds";
                            static const char k_sub_p1[] = ", updates in ";
                            static const char k_sub_w2[] = "nanoseconds";
                            static const char k_sub_p2[] = ", ships ";
                            static const char k_sub_w3[] = "smaller than a JPEG.";
                            static const char k_sub_full[] =
                                "Compiles in milliseconds, updates in nanoseconds, ships smaller than a JPEG.";
                            static const ig_text_span_t k_sub_spans[3] = {
                                { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u),
                                  .len    = (uint32_t)(sizeof(k_sub_w1) - 1u),
                                  .fg_tok = IG_TOK_ACCENT_FG },
                                { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u + sizeof(k_sub_w1) - 1u +
                                                       sizeof(k_sub_p1) - 1u),
                                  .len    = (uint32_t)(sizeof(k_sub_w2) - 1u),
                                  .fg_tok = IG_TOK_ACCENT_FG },
                                { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u + sizeof(k_sub_w1) - 1u +
                                                       sizeof(k_sub_p1) - 1u + sizeof(k_sub_w2) - 1u +
                                                       sizeof(k_sub_p2) - 1u),
                                  .len    = (uint32_t)(sizeof(k_sub_w3) - 1u),
                                  .fg_tok = IG_TOK_WARNING_FG },
                            };

                            ig_node_t h_sub_lg = IG_TEXT(
                                k_sub_full,
                                &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY,
                                               .wrap = true, .align = IG_TEXT_CENTER,
                                               .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                            ig_node_set_text_spans(ctx, h_sub_lg, k_sub_spans, 3u);

                            ig_node_t h_sub_sm = IG_TEXT(
                                k_sub_full,
                                &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY,
                                               .wrap = true, .align = IG_TEXT_CENTER,
                                               .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
                            ig_node_set_text_spans(ctx, h_sub_sm, k_sub_spans, 3u);
                        }

                        /* Centered Concise Pitch Paragraph */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            IG_TEXT(
                                k_home_hero_body,
                                &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                                               .wrap = true, .align = IG_TEXT_CENTER, .selectable = true });
                        }

                        /* Centered CTA Row */
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER }) {
                            ig_node_t studio_cta = IG_BUTTON(&(ig_btn_t){
                                .label = "Try Live C11 Studio",
                                .a11y_label = "Try Live C11 Studio",
                                .href = "#/studio",
                                .variant = IG_BTN_SOLID, .on_click = home_on_go_studio, .ud = app,
                            });
                            ig_router_wire_prefetch(ctx, studio_cta, "/studio");

                            ig_node_t docs_cta = IG_BUTTON(&(ig_btn_t){
                                .label = "Read the Docs",
                                .a11y_label = "Read the Docs",
                                .href = "#/docs",
                                .variant = IG_BTN_SURFACE, .on_click = home_on_go_docs, .ud = app,
                            });
                            ig_router_wire_prefetch(ctx, docs_cta, "/docs");

                            ig_node_t why_link = ig_build_box(ctx, &(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .align_x = IG_STRETCH, .align_y = IG_CENTER,
                                            .gap = ig_rem(0.12f),
                                            .pad = ig_pad_xy_rem(0.55f, 0.32f),
                                            .min_h = ig_rem(2.15f), .cursor = IG_CURSOR_POINTER },
                                .style  = { .radius_rem = 0.35f },
                                .role   = IG_A11Y_ROLE_LINK,
                                .a11y_label = "Why C11? Read engineering manifesto",
                            });
                            IG_INTO(why_link) {
                                IG_TEXT("Why C11? \xE2\x86\x92", &(ig_text_t){
                                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true,
                                });
                                IG_BOX(&(ig_box_t){
                                    .layout = { .w = ig_auto(), .h = ig_px(1.0f) },
                                    .style  = { .bg_tok = IG_TOK_ACCENT_FG, .opacity = 0.45f },
                                }) {}
                            }
                            ig_a11y_set_href(ctx, why_link, "#/manifesto");
                            ig_a11y_set_states(ctx, why_link, IG_A11Y_STATE_FOCUSABLE, true);
                            ig_node_on(ctx, why_link, IG_EV_CLICK,         false, home_on_go_manifesto, app);
                            ig_node_on(ctx, why_link, IG_EV_POINTER_ENTER, false, home_on_link_enter,   NULL);
                            ig_node_on(ctx, why_link, IG_EV_POINTER_LEAVE, false, home_on_link_leave,   NULL);
                            ig_router_wire_prefetch(ctx, why_link, "/manifesto");
                        }

                        /* Separated Dogfood Proof Footer + Interactive Built-In C11 Inspector Pill */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f),
                                        .pad = ig_pad_trbl_rem(0.45f, 0.0f, 0.0f, 0.0f),
                                        .gap = ig_rem(0.85f) },
                        }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                            }) {}

                            IG_ROW(&(ig_row_t){
                                .gap = ig_rem(0.65f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f),
                            }) {
                                IG_TEXT("Yes, even this website is pure C.", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .align = IG_TEXT_CENTER,
                                });
                                ig_node_t insp_pill = ig_build_box(ctx, &(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                                .gap = ig_rem(0.38f),
                                                .pad = ig_pad_xy_rem(0.75f, 0.28f),
                                                .min_h = ig_rem(2.05f), .cursor = IG_CURSOR_POINTER, .no_shrink = true },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 9.0f,
                                                .inner_rim = 0.14f, .tactile_sheen = true },
                                    .role   = IG_A11Y_ROLE_BUTTON,
                                    .a11y_label = "Inspect this page with built-in C11 Element Inspector",
                                });
                                IG_INTO(insp_pill) {
                                    IG_ICON(IG_ICON_LAYERS, &(ig_icon_spec_t){
                                        .size_rem = 0.82f, .fg_tok = IG_TOK_ACCENT_FG,
                                    });
                                    IG_TEXT("Inspect live", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                                    });
                                }
                                ig_a11y_set_states(ctx, insp_pill, IG_A11Y_STATE_FOCUSABLE, true);
                                ig_node_on(ctx, insp_pill, IG_EV_CLICK,         false, home_on_inspect_live, app);
                                ig_node_on(ctx, insp_pill, IG_EV_KEY_DOWN,      false, home_on_inspect_key,  app);
                                ig_node_on(ctx, insp_pill, IG_EV_POINTER_ENTER, false, home_on_pill_enter,   NULL);
                                ig_node_on(ctx, insp_pill, IG_EV_POINTER_LEAVE, false, home_on_pill_leave,   NULL);
                            }
                        }
                    }
                    if (hero_rt) {
                        ig_effect_create(ctx, home_hero_sync_effect, hero_rt);
                    }

                    /* ── 2. TRY PURE C11 LIVE (Modular Inline Compiler Playground) ── */
                    site_home_mount_playground(ctx, app, parent, compact, bp_rt ? &bp_rt->section_h2[0] : NULL);

                    /* ── 3. CRAFT & ARCHITECTURE PILLARS (Calm Breather Before Scale Runway) ── */
                    home_mount_craft_section(ctx, bp_rt, compact);

                    /* ── 4. EDITORIAL LEAD-IN BEAT ABOVE BLACK HOLE RUNWAY ── */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .gap = ig_rem(0.45f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(44.0f),
                                    .pad = ig_pad_trbl_rem(0.55f, 0.0f, 0.15f, 0.0f) },
                    }) {
                        IG_TEXT("WHY COLLAPSE THE STACK", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                            .monospace = true, .align = IG_TEXT_CENTER, .wrap = true,
                        });
                        ig_node_t lh = IG_TEXT("Before You Ship a Single Button", &(ig_text_t){
                            .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                            .fg_tok = IG_TOK_FG_PRIMARY, .align = IG_TEXT_CENTER, .wrap = true,
                        });
                        ig_a11y_set_role(ctx, lh, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, lh, 2u);
                        IG_TEXT(
                            "Modern desktop and web apps haul tens of megabytes of runtime, bundlers, and dependencies onto every user's machine. "
                            "Scroll down to feel what changes when the entire stack is pure C11.",
                            &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                                           .align = IG_TEXT_CENTER, .wrap = true });
                    }
                }

                /* ── 5. FULL-BLEED BLACK HOLE SCALE VISUAL (Home Exclusive, Zero Duplication) ── */
                site_mount_blackhole_runway(ctx, app, home_scroll_node, compact);

                /* ── BOTTOM PADDED EDITORIAL BODY: 6. CLI/AI -> 7. Next-Steps CTA -> 8. Footer ── */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .w = ig_pct(100.0f),
                                .pad = compact ? ig_pad_xy_rem(0.55f, 0.0f) : ig_pad_xy_rem(1.50f, 0.0f) },
                }) {
                    if (bp_rt) bp_rt->bottom_pad_col = ig_builder_parent(ctx);

                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(compact ? 2.0f : 3.25f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(66.0f) },
                    }) {
                        if (bp_rt) bp_rt->editorial_col = ig_builder_parent(ctx);

                        /* ── 5. UNIFIED CLI & AI AGENT WORKFLOW (Deduplicated Highlight + Deep Links) ── */
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.95f), .w = ig_pct(100.0f) }) {
                            IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                                IG_TEXT("UNIFIED CLI & AI WORKFLOW", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                                });
                                ig_node_t h2 = IG_TEXT("One Binary for Humans & Fast AI", &(ig_text_t){
                                    .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                    .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                });
                                if (bp_rt) bp_rt->section_h2[2] = h2;
                                ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                                ig_a11y_set_heading_level(ctx, h2, 2u);
                                IG_TEXT(
                                    "Compiles from scratch in " IG_BENCH_IGNI_BUILD_S_STR
                                    " into one static, zero-dependency " IG_BENCH_IGNI_MUSL_STR
                                    " binary \xE2\x80\x94 replacing your bundler, Storybook, linter, Playwright, and axe-core with zero Node and zero Python. "
                                    "Instant sub-2 ms reloads and sub-second verification keep humans in flow and never bottleneck AI agents generating code at thousands of tokens per second.",
                                    &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            }

                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.00f),
                                            .pad = ig_pad_rem(compact ? 1.0f : 1.35f), .w = ig_pct(100.0f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                                            .inner_rim = 0.145f,
                                            .backdrop_blur = 20.0f },
                                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Unified igni CLI showcase",
                            }) {
                                if (bp_rt) bp_rt->cli_card = ig_builder_parent(ctx);

                                IG_ROW(&(ig_row_t){
                                    .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                    .wrap = true, .gap = ig_rem(0.65f),
                                }) {
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_y = IG_CENTER, .wrap = true }) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .w = ig_rem(2.15f), .h = ig_rem(2.15f), .no_shrink = true,
                                                        .align_x = IG_CENTER, .align_y = IG_CENTER },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f },
                                        }) {
                                            IG_ICON(IG_ICON_TERMINAL, &(ig_icon_spec_t){
                                                .size_rem = 1.05f, .fg_tok = IG_TOK_ACCENT_FG,
                                            });
                                        }
                                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f) }) {
                                            IG_TEXT("igni", &(ig_text_t){
                                                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                                            });
                                            IG_TEXT(IG_BENCH_TOOL_COUNT_STR " subcommands in one static C11 executable", &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                            });
                                        }
                                    }
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true, .align_y = IG_CENTER }) {
                                        IG_BADGE(&(ig_badge_t){ .text = IG_BENCH_IGNI_MUSL_STR " static", .tone = IG_TONE_ACCENT });
                                        IG_BADGE(&(ig_badge_t){ .text = "0 deps", .tone = IG_TONE_SUCCESS });
                                        IG_BADGE(&(ig_badge_t){ .text = IG_BENCH_IGNI_BUILD_S_STR " build", .tone = IG_TONE_WARNING });
                                    }
                                }

                                /* Compact Single-Source Subcommand Pill Strip (hover any pill for summary) */
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.38f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                                    #define HOME_CLI_CMD_(name, usage, cli_sum, site_sum)  "igni " #name,
                                    #define HOME_CLI_DESC_(name, usage, cli_sum, site_sum) (site_sum),
                                    static const char *const k_igni_cmd[] = {
                                        IG_CLI_COMMANDS(HOME_CLI_CMD_)
                                    };
                                    static const char *const k_igni_desc[] = {
                                        IG_CLI_COMMANDS(HOME_CLI_DESC_)
                                    };
                                    #undef HOME_CLI_CMD_
                                    #undef HOME_CLI_DESC_
                                    _Static_assert(sizeof(k_igni_cmd) / sizeof(k_igni_cmd[0]) == IG_BENCH_TOOL_COUNT,
                                                   "k_igni_cmd must stay in sync with IG_BENCH_TOOL_COUNT");
                                    _Static_assert(sizeof(k_igni_desc) / sizeof(k_igni_desc[0]) == IG_BENCH_TOOL_COUNT,
                                                   "k_igni_desc must stay in sync with IG_BENCH_TOOL_COUNT");
                                    for (uint32_t i = 0u; i < (uint32_t)IG_BENCH_TOOL_COUNT; i++) {
                                        ig_node_t pill = ig_build_box(ctx, &(ig_box_t){
                                            .layout = { .pad = ig_pad_xy_rem(0.52f, 0.24f), .max_w = ig_pct(100.0f) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                                        .border_w = 1.0f, .radius_rem = 0.40f },
                                        });
                                        IG_INTO(pill) {
                                            IG_TEXT(k_igni_cmd[i], &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                                                .monospace = true,
                                            });
                                        }
                                        if (app->tooltips) {
                                            ig_tooltip_attach(app->tooltips, pill, k_igni_desc[i]);
                                        }
                                    }
                                }

                                /* 3 Focused Daily-Loop Highlights (Rich IG_PROSE Chips + Accent Metrics) */
                                IG_GRID(&(ig_grid_t){
                                    .cols = "repeat(auto-fit, minmax(15.5rem, 1fr))",
                                    .gap  = ig_rem(0.65f),
                                }) {
                                    static const struct {
                                        const char    *title;
                                        const char    *metric;
                                        ig_color_tok_t metric_tok;
                                        const char    *body;
                                    } k_cli_loops[3] = {
                                        {
                                            "Live Studio",
                                            "< 2 ms reload",
                                            IG_TOK_ACCENT_FG,
                                            "`igni workbench` hot-reloads `.so` modules in place while keeping your active route, breakpoint toggles, inline pins, and live A/B diffs.",
                                        },
                                        {
                                            "Mechanical QA",
                                            "0.0000% drift",
                                            IG_TOK_SUCCESS_FG,
                                            "`igni lint`, `igni verify`, and `igni audit` check viewports, fractional DPI, contrast, overlap, and theme roundtrips in milliseconds with JSON output.",
                                        },
                                        {
                                            "Docs & Shaders",
                                            "1 GLSL \xE2\x86\x92 3 GPUs",
                                            IG_TOK_WARNING_FG,
                                            "`igni doc` and `igni schema` answer API lookups offline, while `igni shader` compiles one GLSL 450 file into Vulkan, WebGPU, and WebGL2.",
                                        },
                                    };
                                    for (uint32_t li = 0u; li < 3u; li++) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.42f),
                                                        .pad = ig_pad_xy_rem(0.90f, 0.78f), .w = ig_pct(100.0f) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                                                        .border_w = 0.0f, .radius_rem = 0.50f,
                                                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                        }) {
                                            IG_ROW(&(ig_row_t){
                                                .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                                .gap = ig_rem(0.35f), .wrap = true, .w = ig_pct(100.0f),
                                            }) {
                                                IG_TEXT(k_cli_loops[li].title, &(ig_text_t){
                                                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                                });
                                                IG_TEXT(k_cli_loops[li].metric, &(ig_text_t){
                                                    .role = IG_TYPE_CODE_SM, .fg_tok = k_cli_loops[li].metric_tok,
                                                    .monospace = true, .wrap = true,
                                                });
                                            }
                                            IG_PROSE(&(ig_prose_t){
                                                .text   = k_cli_loops[li].body,
                                                .role   = IG_TYPE_SMALL,
                                                .fg_tok = IG_TOK_FG_SECONDARY,
                                            });
                                        }
                                    }
                                }

                                /* Built for AI Coding Agents + 5 Bundled Skills + 10 Vector Marks */
                                {
                                    ig_node_t ac = site_home_mount_igni_agents(ctx, app, ig_builder_parent(ctx), compact);
                                    if (bp_rt) bp_rt->agents_card = ac;
                                }

                                site_build_code_card_lang(ctx, app, "Quickstart",
                                    "igni init dashboard my_app && make -C my_app\n"
                                    "igni audit --bin ./my_app/my_app --explore --json",
                                    "sh");

                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                                    ig_node_t cli_docs_btn = IG_BUTTON(&(ig_btn_t){
                                        .label      = "Read CLI & Agent Docs",
                                        .a11y_label = "Read CLI and Agent Workflow documentation",
                                        .href       = "#/docs/igni-cli",
                                        .icon       = IG_ICON_ARROW_RIGHT,
                                        .variant    = IG_BTN_TINTED,
                                        .on_click   = home_on_go_docs_cli,
                                        .ud         = app,
                                    });
                                    ig_router_wire_prefetch(ctx, cli_docs_btn, "/docs/igni-cli");

                                    ig_node_t cli_man_btn = IG_BUTTON(&(ig_btn_t){
                                        .label      = "Why Agent-Native Tooling",
                                        .a11y_label = "Read Engineering Manifesto on Agent-Native Tooling",
                                        .href       = "#/manifesto#agent-tooling",
                                        .icon       = IG_ICON_INFO,
                                        .variant    = IG_BTN_GHOST,
                                        .on_click   = home_on_go_manifesto_agents,
                                        .ud         = app,
                                    });
                                    ig_router_wire_prefetch(ctx, cli_man_btn, "/manifesto#agent-tooling");
                                }
                            }
                        }

                        /* ── 6. NEXT-STEPS CTA ("KEEP EXPLORING") ── */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.25f),
                                        .pad = ig_pad_rem(compact ? 1.10f : 1.65f),
                                        .w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.85f, .elev = IG_ELEV_2,
                                        .inner_rim = 0.145f, .backdrop_blur = 20.0f },
                            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Keep exploring Igni",
                        }) {
                            if (bp_rt) bp_rt->cta_card = ig_builder_parent(ctx);

                            IG_ROW(&(ig_row_t){
                                .align_x = IG_SPACE_BETWEEN, .align_y = IG_END,
                                .gap = ig_rem(0.95f), .wrap = true, .w = ig_pct(100.0f),
                            }) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.28f),
                                                .max_w = ig_rem(36.0f),
                                                .flex_shrink_set = true, .flex_shrink = 1.0f },
                                }) {
                                    IG_TEXT("KEEP EXPLORING", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                                    });
                                    ig_node_t h2 = IG_TEXT("See What Pure C11 Can Do", &(ig_text_t){
                                        .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                        .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                    });
                                    if (bp_rt) bp_rt->section_h2[3] = h2;
                                    ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                                    ig_a11y_set_heading_level(ctx, h2, 2u);
                                    IG_TEXT(
                                        "Read the engineering rationale, test every retained widget live, or run the full stress suite right inside this window.",
                                        &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                }

                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .wrap = true, .align_y = IG_CENTER }) {
                                    ig_node_t cta_studio = IG_BUTTON(&(ig_btn_t){
                                        .label      = "Launch Full Studio",
                                        .a11y_label = "Launch Full C11 Studio from Next Steps",
                                        .href       = "#/studio",
                                        .icon       = IG_ICON_TERMINAL,
                                        .variant    = IG_BTN_SOLID,
                                        .on_click   = home_on_go_studio,
                                        .ud         = app,
                                    });
                                    ig_router_wire_prefetch(ctx, cta_studio, "/studio");

                                    ig_node_t cta_man = IG_BUTTON(&(ig_btn_t){
                                        .label      = "Read the Manifesto",
                                        .a11y_label = "Read the Engineering Manifesto",
                                        .href       = "#/manifesto",
                                        .icon       = IG_ICON_ARROW_RIGHT,
                                        .variant    = IG_BTN_SURFACE,
                                        .on_click   = home_on_go_manifesto,
                                        .ud         = app,
                                    });
                                    ig_router_wire_prefetch(ctx, cta_man, "/manifesto");
                                }
                            }

                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.75f },
                            }) {}

                            IG_GRID(&(ig_grid_t){
                                .cols = "repeat(auto-fit, minmax(15.5rem, 1fr))",
                                .gap  = ig_rem(0.75f),
                            }) {
                                static const struct {
                                    const char *title;
                                    const char *desc;
                                    const char *a11y;
                                    const char *path;
                                    ig_icon_t   icon;
                                } k_next_cards[3] = {
                                    {
                                        "Explore " IG_BENCH_COMPONENT_COUNT_STR " Components",
                                        "Live playgrounds, keyboard contracts, and copyable pure-C11 snippets for every built-in widget.",
                                        "Explore " IG_BENCH_COMPONENT_COUNT_STR " Retained Components",
                                        "/components",
                                        IG_ICON_LAYERS,
                                    },
                                    {
                                        "Read the Docs",
                                        IG_BENCH_DOC_CHAPTER_COUNT_STR "-chapter handbook and " IG_BENCH_API_SYM_COUNT_STR "-symbol C11 API reference from quick start to WebAssembly.",
                                        "Read the " IG_BENCH_DOC_CHAPTER_COUNT_STR "-Chapter Docs Handbook",
                                        "/docs",
                                        IG_ICON_FILE,
                                    },
                                    {
                                        "See Live Benchmarks",
                                        "Live " IG_BENCH_PAINT_NS_STR " signal updates, 100k-row stress tests, and honest peer comparisons against GPUI, Qt 6, React, and SolidJS.",
                                        "See Live Benchmarks and Peer Comparisons",
                                        "/benchmarks",
                                        IG_ICON_ZAP,
                                    },
                                };
                                home_dest_ud_t *duds = (home_dest_ud_t *)ig_scope_calloc(ctx, 3u, sizeof(home_dest_ud_t));
                                for (uint32_t ci = 0u; ci < 3u; ci++) {
                                    if (duds) {
                                        duds[ci].app  = app;
                                        duds[ci].path = k_next_cards[ci].path;
                                    }
                                    ig_node_t tile = ig_build_box(ctx, &(ig_box_t){
                                        .layout = { .dir = IG_DIR_COL, .align_y = IG_SPACE_BETWEEN,
                                                    .gap = ig_rem(0.55f),
                                                    .pad = ig_pad_xy_rem(1.00f, 0.90f),
                                                    .w = ig_pct(100.0f), .min_h = ig_rem(6.5f),
                                                    .cursor = IG_CURSOR_POINTER },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.60f,
                                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                        .role   = IG_A11Y_ROLE_LINK,
                                        .a11y_label = k_next_cards[ci].a11y,
                                    });
                                    IG_INTO(tile) {
                                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                                            IG_ROW(&(ig_row_t){
                                                .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                                .gap = ig_rem(0.45f), .w = ig_pct(100.0f),
                                            }) {
                                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .w = ig_grow(1.0f) }) {
                                                    IG_ICON(k_next_cards[ci].icon, &(ig_icon_spec_t){
                                                        .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG,
                                                    });
                                                    IG_BOX(&(ig_box_t){
                                                        .layout = { .w = ig_grow(1.0f) },
                                                    }) {
                                                        IG_TEXT(k_next_cards[ci].title, &(ig_text_t){
                                                            .role = compact ? IG_TYPE_BODY : IG_TYPE_H3,
                                                            .fg_tok = IG_TOK_FG_PRIMARY,
                                                            .wrap = true, .non_selectable = true,
                                                        });
                                                    }
                                                }
                                                IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                                                    .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
                                                });
                                            }
                                            IG_TEXT(k_next_cards[ci].desc, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                                .wrap = true, .non_selectable = true,
                                            });
                                        }
                                    }
                                    {
                                        char tile_href[48];
                                        snprintf(tile_href, sizeof(tile_href), "#%s", k_next_cards[ci].path);
                                        ig_a11y_set_href(ctx, tile, tile_href);
                                    }
                                    ig_a11y_set_states(ctx, tile, IG_A11Y_STATE_FOCUSABLE, true);
                                    if (duds) {
                                        ig_node_on(ctx, tile, IG_EV_CLICK,         false, home_on_dest_click, &duds[ci]);
                                    }
                                    ig_node_on(ctx, tile, IG_EV_POINTER_ENTER, false, home_on_pill_enter, NULL);
                                    ig_node_on(ctx, tile, IG_EV_POINTER_LEAVE, false, home_on_pill_leave, NULL);
                                    ig_router_wire_prefetch(ctx, tile, k_next_cards[ci].path);
                                }
                            }
                        }

                        /* ── 7. QUIET MINIMAL FOOTER ── */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                        .gap = ig_rem(0.85f), .w = ig_pct(100.0f),
                                        .pad = ig_pad_trbl_rem(0.50f, 0.0f, 0.25f, 0.0f) },
                            .role   = IG_A11Y_ROLE_CONTENTINFO, .a11y_label = "Site Footer",
                        }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                            }) {}

                            IG_ROW(&(ig_row_t){
                                .gap = ig_rem(compact ? 0.55f : 0.90f),
                                .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f),
                            }) {
                                if (bp_rt) bp_rt->footer_row = ig_builder_parent(ctx);
                                IG_TEXT("\xC2\xA9 2026 Stonebreak Labs", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                    .wrap = true, .align = IG_TEXT_CENTER,
                                });

                                home_mount_ext_link(ctx, app, "stonebreak.dev", "Visit stonebreak.dev",
                                                    "https://stonebreak.dev", home_on_open_stonebreak);

                                IG_TEXT("MIT License", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                    .align = IG_TEXT_CENTER,
                                });

                                home_mount_ext_link(ctx, app, "GitHub", "Open Igni on GitHub",
                                                    "https://github.com/stonebreak-labs/igni", home_on_open_github);
                            }
                        }
                    }
                }
            }
        }
    }

    if (bp_rt) {
        (void)ig_effect_create(ctx, home_bp_sync_effect, bp_rt);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_HOME_H */
