#ifndef IGNITE_FLAGSHIP_SITE_VIEW_HOME_H
#define IGNITE_FLAGSHIP_SITE_VIEW_HOME_H

#include "site_state.h"

/* ==================== Section 1: Flagship Landing Page (#/) ==================== */

static void home_compute_derived(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t c = iui_sig_get_i32(ctx, app->home_clicks);
    float   g = iui_sig_get_f32(ctx, app->home_gain);
    bool    gl = iui_sig_get_bool(ctx, app->home_glow);
    int32_t pct = (int32_t)(g * 100.0f + 0.5f);
    int32_t power = (int32_t)((float)c * (1.0f + g * 2.0f) + 0.5f);
    iui_str_fmt(out, "Signal=%d  -  Gain=%d%%  -  Derived Power=%d  -  Glow=%s",
                (int)c, (int)pct, (int)power, gl ? "ON" : "OFF");
}

static void home_compute_proof(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t paints = iui_sig_get_i32(ctx, app->home_paint_ops);
    uint64_t lp = iui_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= app->home_layout_base) ? (lp - app->home_layout_base) : 0u;
    iui_str_fmt(out, "Paint-only reactive updates: %d   -   Layout passes delta: %llu",
                (int)paints, (unsigned long long)delta);
}

static void home_on_boost(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base = iui_layout_stats(ev->ctx).layout_pass_count;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_i32(ev->ctx, app->home_clicks, iui_sig_get_i32(ev->ctx, app->home_clicks) + 1);
        iui_sig_set_i32(ev->ctx, app->home_paint_ops, iui_sig_get_i32(ev->ctx, app->home_paint_ops) + 1);
    }
    if (iui_node_is_alive(ev->ctx, app->home_spring_card)) {
        app->home_spring_rot = (app->home_spring_rot > 0.0f) ? -0.045f : 0.045f;
        iui_spring_node(ev->ctx, app->home_spring_card, IUI_ANIM_PROP_ROT_RAD,
                        app->home_spring_rot, iui_spring_snappy());
    }
}

static void home_on_reset(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base = iui_layout_stats(ev->ctx).layout_pass_count;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_i32(ev->ctx, app->home_clicks, 1);
        iui_sig_set_f32(ev->ctx, app->home_gain, 0.72f);
        iui_sig_set_bool(ev->ctx, app->home_glow, true);
        iui_sig_set_i32(ev->ctx, app->home_paint_ops, iui_sig_get_i32(ev->ctx, app->home_paint_ops) + 1);
    }
    if (iui_node_is_alive(ev->ctx, app->home_spring_card)) {
        app->home_spring_rot = 0.0f;
        iui_spring_node(ev->ctx, app->home_spring_card, IUI_ANIM_PROP_ROT_RAD,
                        0.0f, iui_spring_snappy());
    }
}

static void home_on_glow_change(iui_ctx_t *ctx, bool checked, void *ud) {
    (void)checked;
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base = iui_layout_stats(ctx).layout_pass_count;
    iui_sig_set_i32(ctx, app->home_paint_ops, iui_sig_get_i32(ctx, app->home_paint_ops) + 1);
}

static void home_on_go_comp(iui_ev_t *ev, void *ud)      { (void)ev; site_navigate_comp((site_app_t *)ud, 0); }
static void home_on_go_docs(iui_ev_t *ev, void *ud)      { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, 0); }
static void home_on_go_studio(iui_ev_t *ev, void *ud)    { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void home_on_go_manifesto(iui_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }
static void home_on_go_bench(iui_ev_t *ev, void *ud)     { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_BENCHMARKS, -1); }

typedef struct {
    site_app_t *app;
    iui_node_t  meter_card;
} home_glow_rt_t;

static void home_glow_free(void *ud) {
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, ud);
}

static void home_glow_sync(iui_ctx_t *ctx, void *ud) {
    home_glow_rt_t *rt = (home_glow_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    bool  gl = iui_sig_get_bool(ctx, rt->app->home_glow);
    float g  = iui_sig_get_f32(ctx, rt->app->home_gain);
    if (!iui_node_is_alive(ctx, rt->meter_card)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float tint = tok->is_dark ? (0.06f + g * 0.10f) : (0.03f + g * 0.04f);
    iui_rgba_t bg = gl ? iui_rgba_mix(tok->surface_card, tok->accent, tint)
                       : tok->surface_card;
    /* Paint-only bg mutation: 0 layout passes! */
    iui_node_set_bg_color(ctx, rt->meter_card, bg);
}

static void home_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base = iui_layout_stats(ctx).layout_pass_count;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    iui_bp_t bp = iui_breakpoint(iui_ctx_tokens(ctx), win_w);
    bool compact = (bp <= IUI_BP_SM);

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(0.55f, 0.95f, 1.5f, 0.35f)
                           : iui_pad_trbl_rem(1.25f, 1.15f, 2.5f, 1.15f),
        }) {
            /* Centered editorial canvas (capped at 70rem on ultrawide displays) */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(compact ? 1.1f : 2.0f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(compact ? 1.1f : 2.0f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(70.0f) },
                }) {
                    /* ── 1. EDITORIAL HERO STAGE (Multi-Stop Gradient + Dual Kawase Frosted Glass) ── */
                    iui_node_t hero_stage = IUI_NODE_NULL;
                    iui_node_t hero_glass = IUI_NODE_NULL;
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                    .pad = iui_pad_rem(compact ? 0.25f : 1.25f), .align_x = IUI_CENTER },
                        .style  = { .radius_rem = 1.0f, .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
                        .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Hero",
                    }) {
                        hero_stage = iui_builder_parent(ctx);
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                        .pad = compact ? iui_pad_xy_rem(0.50f, 0.70f)
                                                       : iui_pad_xy_rem(1.65f, 1.55f),
                                        .gap = iui_rem(compact ? 0.75f : 1.0f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.80f, .elev = IUI_ELEV_3,
                                        .backdrop_blur = 20.0f },
                        }) {
                            hero_glass = iui_builder_parent(ctx);
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER, .wrap = true }) {
                                IUI_BADGE(&(iui_badge_t){ .text = "IGNITE UI v1.0", .tone = IUI_TONE_ACCENT });
                                IUI_BADGE(&(iui_badge_t){ .text = "AGENT-NATIVE", .tone = IUI_TONE_SUCCESS });
                                IUI_BADGE(&(iui_badge_t){ .text = "PURE ISO C11", .tone = IUI_TONE_DEFAULT });
                            }

                            iui_node_t h_title = IUI_TEXT(
                                "Native 144Hz GPU UI. Agent-Safe by Construction. 64 KB Core.",
                                &(iui_text_t){ .role = compact ? IUI_TYPE_H1 : IUI_TYPE_DISPLAY,
                                               .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                            iui_a11y_set_role(ctx, h_title, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, h_title, 1u);

                            IUI_TEXT(
                                "A Data-Oriented Retained UI Framework in pure ISO C11: SolidJS-style fine-grained signals without a DOM, "
                                "scope-owned memory safety, OLED-native grayscale CIE L* typography, 4x MSAA Post-FX, and built-in "
                                "ruthless geometric + WCAG 2.2 AA+ self-auditing across Wayland+Vulkan and freestanding WebAssembly.",
                                &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });

                            /* Primary CTAs */
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true, .align_y = IUI_CENTER }) {
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Component Wiki", .icon = IUI_ICON_LAYERS,
                                    .variant = IUI_BTN_SOLID, .on_click = home_on_go_comp, .ud = app,
                                });
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = compact ? "Manifesto" : "Agent-Native Manifesto",
                                    .a11y_label = "Read Agent-Native Manifesto & Live Self-Auditor",
                                    .icon = IUI_ICON_CHECK,
                                    .variant = IUI_BTN_TINTED, .on_click = home_on_go_manifesto, .ud = app,
                                });
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Studio IDE", .icon = IUI_ICON_TERMINAL,
                                    .variant = IUI_BTN_SURFACE, .on_click = home_on_go_studio, .ud = app,
                                });
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Read Docs", .icon = IUI_ICON_ARROW_RIGHT,
                                    .variant = IUI_BTN_OUTLINE, .on_click = home_on_go_docs, .ud = app,
                                });
                            }

                            /* 6 Real Verified Proof Metric Tiles */
                            IUI_GRID(&(iui_grid_t){
                                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(9.8rem, 1fr))",
                                .gap  = iui_rem(0.60f),
                            }) {
                                static const char *const k_vals[6] = {
                                    "64 KB", "35 ns", "0 Passes", "0 MiB", "OLED L*", "756/756"
                                };
                                static const char *const k_lbls[6] = {
                                    "Core WASM Binary", "Signal Flush", "Paint-Only Layout",
                                    "Idle dGPU VRAM", "4-Phase Grayscale", "Overflow & WCAG Gate"
                                };
                                for (uint32_t m = 0u; m < 6u; m++) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.75f, 0.55f),
                                                    .gap = iui_rem(0.15f) },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                    .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                    .border_w = 1.0f, .radius_rem = 0.55f },
                                    }) {
                                        IUI_TEXT(k_vals[m], &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_ACCENT_FG });
                                        IUI_TEXT(k_lbls[m], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                    }
                                }
                            }
                        }
                    }
                    site_bind_glass_stage(ctx, hero_stage, hero_glass, 32.0f, false);

                    /* ── 2. FOUR ARCHITECTURAL PILLARS (Agent-Native Centerpiece!) ── */
                    IUI_GRID(&(iui_grid_t){
                        .cols = compact ? "1fr" : "repeat(auto-fit, minmax(15.5rem, 1fr))",
                        .gap  = iui_rem(0.85f),
                    }) {
                        static const char *const k_pt[4] = {
                            "Pure ISO C11, Zero VM",
                            "Solid-Style Reactivity",
                            "OLED-Native Optical Craft",
                            "Agent-Native & AI Safe"
                        };
                        static const char *const k_pb[4] = {
                            "64 KB Core", "0 Layout", "4x MSAA", "756/756 Gate"
                        };
                        static const char *const k_pd[4] = {
                            "Zero runtime VMs, zero templating DSL hallucinations, static musl unity build & freestanding wasm32 in milliseconds.",
                            "Mount-once components, 32-bit generational handles, scope-owned event listeners preventing UAF, 0 layout on paint & scroll.",
                            "4-phase subpixel-positioned grayscale FreeType with CIE L* luminance calibration (zero OLED RGB fringing) + Dual Kawase blur.",
                            "Zero-allowlist ignite-ui-lint, built-in ruthless overflow + WCAG auditor (--audit-json), ignite-ui-schema & semantic ignite-ui-ctl.",
                        };
                        for (int p = 0; p < 4; p++) {
                            IUI_CARD(&(iui_card_t){
                                .title = k_pt[p],
                                .badge = k_pb[p],
                                .tone  = (p == 3) ? IUI_TONE_SUCCESS : IUI_TONE_ACCENT,
                                .elev  = (p == 3) ? IUI_ELEV_2 : IUI_ELEV_1,
                                .gap   = iui_rem(0.50f),
                            }) {
                                IUI_TEXT(k_pd[p], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                                if (p == 3) {
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Run Live Self-Audit", .a11y_label = "Open Manifesto and run live WCAG and overflow audit",
                                        .icon = IUI_ICON_CHECK, .variant = IUI_BTN_TINTED,
                                        .on_click = home_on_go_manifesto, .ud = app,
                                    });
                                }
                            }
                        }
                    }

                    /* ── 3. LIVE INTERACTIVE REACTIVITY PROOF (0 Layout Passes Live!) ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Live Proof: Fine-Grained Signals with Zero Layout Work",
                        .subtitle = "Click Boost Signal, flip Glow, or drag Gain. Only the bound leaf updates — watch Layout Passes Delta stay at 0.",
                        .badge    = "Live Engine",
                        .elev     = IUI_ELEV_2,
                        .gap      = iui_rem(0.85f),
                    }) {
                        iui_node_t meter_box = IUI_NODE_NULL;
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(1.0f, 0.85f),
                                        .gap = iui_rem(0.35f), .w = iui_pct(100.0f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.60f },
                        }) {
                            meter_box = iui_builder_parent(ctx);
                            IUI_TEXT_BIND(app->home_derived_txt,
                                          &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                            IUI_TEXT_BIND(app->home_proof_txt,
                                          &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true });
                        }
                        {
                            iui_alloc_t al = iui_alloc_default();
                            home_glow_rt_t *grt = (home_glow_rt_t *)iui_mem_calloc(&al, 1u, sizeof(home_glow_rt_t));
                            if (grt) {
                                grt->app = app;
                                grt->meter_card = meter_box;
                                iui_on_cleanup(ctx, home_glow_free, grt);
                                iui_effect_create(ctx, home_glow_sync, grt);
                            }
                        }

                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                            .gap  = iui_rem(0.85f),
                        }) {
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f) }) {
                                IUI_SLIDER(&(iui_slider_t){
                                    .label = "Reactive Gain", .value = app->home_gain,
                                    .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
                                });
                                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                                    .label = "Accent Surface Glow",
                                    .sublabel = "Mutates card color via paint-only signal binding",
                                    .checked = app->home_glow,
                                    .on_change = home_on_glow_change, .ud = app,
                                });
                            }
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .align_y = IUI_CENTER }) {
                                IUI_PROGRESS_BAR(&(iui_progress_t){
                                    .label = "Signal Energy", .value = app->home_gain,
                                    .tone = IUI_TONE_ACCENT, .w = iui_pct(100.0f),
                                });
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true }) {
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Boost Signal (+1)", .icon = IUI_ICON_ZAP,
                                        .variant = IUI_BTN_SOLID, .on_click = home_on_boost, .ud = app,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Reset", .icon = IUI_ICON_MINUS,
                                        .variant = IUI_BTN_SURFACE, .on_click = home_on_reset, .ud = app,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Stress Bench", .icon = IUI_ICON_PLAY,
                                        .variant = IUI_BTN_OUTLINE, .on_click = home_on_go_bench, .ud = app,
                                    });
                                }
                            }
                        }
                    }

                    /* ── 4. FRAMEWORK COMPARISON MATRIX (Scroll-X safe on 310px!) ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "How Ignite UI v1.0 Compares",
                        .subtitle = "Honest architectural comparison against native GPU frameworks and reactive web engines.",
                        .badge    = "Peer Matrix",
                        .elev     = IUI_ELEV_1,
                        .gap      = iui_rem(0.75f),
                    }) {
                        iui_node_t tbl_sc = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .w = iui_pct(100.0f) },
                        });
                        iui_layout_in_t tli = *iui_node_get_layout(ctx, tbl_sc);
                        tli.scroll_x = true;
                        tli.clip_overflow = true;
                        iui_node_set_layout(ctx, tbl_sc, &tli);

                        IUI_INTO(tbl_sc) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_pct(100.0f), .min_w = iui_rem(48.0f) },
                            }) {
                                static const iui_table_col_t k_cols[6] = {
                                    { "Capability",    1.35f, false },
                                    { "Ignite UI v1",  1.30f, false },
                                    { "GPUI",          1.10f, false },
                                    { "Qt 6",          1.05f, false },
                                    { "React",         1.05f, false },
                                    { "SolidJS",       1.05f, false },
                                };
                                static const char *const k_cells[8 * 6] = {
                                    "Language / VM",  "Pure ISO C11 (0 VM)",  "Rust native",          "C++ / QML VM",         "JS/TS + Browser VM",   "JS/TS + Browser VM",
                                    "Core Footprint", "64 KB freestanding",   "Multi-MB native",      "25+ MB runtime",       "45 KB + Chromium",     "7 KB + Chromium",
                                    "Reactivity",     "Fine-grained signals", "Entity observers",     "MOC signals/slots",    "Virtual DOM diff",     "Fine-grained signals",
                                    "Layout Engine",  "Owned Flex/Wrap/Grid", "Taffy Flex/Grid",      "QLayout / Quick",      "Browser CSS",          "Browser CSS",
                                    "Typography/FX",  "OLED L* + 4x MSAA",    "Metal/Vulkan SDF",     "RHI / SceneGraph",     "Browser compositor",   "Browser compositor",
                                    "Agent Safety",   "Built-in Lint+Audit",  "Manual tests",         "Manual QTest",         "External Playwright",  "External Playwright",
                                    "A11y Gate",      "Built-in 756/756 AA+", "OS native bridges",    "Qt Accessibility",     "Manual ARIA/axe",      "Manual ARIA/axe",
                                    "Authoring",      "100% Pure .c files",   "Rust builder chain",   "QML DSL + moc",        "JSX transpiler",       "JSX compiler",
                                };
                                IUI_TABLE(&(iui_table_t){
                                    .cols       = k_cols,
                                    .col_count  = 6u,
                                    .cells      = k_cells,
                                    .row_count  = 8u,
                                    .a11y_label = "Framework comparison matrix",
                                });
                            }
                        }
                    }

                    /* ── 5. OPTICAL & POST-FX SHOWCASE STRIP ── */
                    IUI_GRID(&(iui_grid_t){
                        .cols = compact ? "1fr" : "repeat(auto-fit, minmax(18rem, 1fr))",
                        .gap  = iui_rem(0.85f),
                    }) {
                        /* Card A: Frosted Kawase Blur + Analytical erf Shadow */
                        IUI_CARD(&(iui_card_t){
                            .title = "Linear-Light Post-FX",
                            .badge = "4x MSAA",
                            .elev  = IUI_ELEV_1,
                            .gap   = iui_rem(0.65f),
                        }) {
                            iui_node_t stg = IUI_NODE_NULL, gls = IUI_NODE_NULL;
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_pct(100.0f), .min_h = iui_rem(7.5f),
                                            .pad = iui_pad_rem(0.75f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                                .style  = { .radius_rem = 0.65f },
                            }) {
                                stg = iui_builder_parent(ctx);
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .w = iui_pct(90.0f), .pad = iui_pad_xy_rem(0.85f, 0.55f),
                                                .gap = iui_rem(0.20f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.55f, .elev = IUI_ELEV_3,
                                                .backdrop_blur = 18.0f },
                                }) {
                                    gls = iui_builder_parent(ctx);
                                    IUI_TEXT("Dual Kawase Frosted Glass",
                                             &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                                    IUI_TEXT("Single-quad erf shadow + OLED L* typography",
                                             &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                }
                            }
                            site_bind_glass_stage(ctx, stg, gls, 135.0f, true);
                        }

                        /* Card B: Built-in Crisp 2D Vector Icon Library */
                        IUI_CARD(&(iui_card_t){
                            .title = "2D Vector Icons",
                            .badge = "32 Built-In",
                            .elev  = IUI_ELEV_1,
                            .gap   = iui_rem(0.65f),
                        }) {
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true, .w = iui_pct(100.0f) }) {
                                static const iui_icon_t k_ic[16] = {
                                    IUI_ICON_SPARKLES, IUI_ICON_ZAP, IUI_ICON_LAYERS, IUI_ICON_CODE,
                                    IUI_ICON_TERMINAL, IUI_ICON_SLIDERS, IUI_ICON_SEARCH, IUI_ICON_SUN_MOON,
                                    IUI_ICON_FOLDER, IUI_ICON_FILE, IUI_ICON_PLAY, IUI_ICON_CHECK,
                                    IUI_ICON_COPY, IUI_ICON_EYE, IUI_ICON_WINDOW, IUI_ICON_SETTINGS
                                };
                                for (uint32_t k = 0u; k < 16u; k++) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .w = iui_rem(2.0f), .h = iui_rem(2.0f),
                                                    .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                    .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                    .border_w = 1.0f, .radius_rem = 0.45f },
                                    }) {
                                        IUI_ICON(k_ic[k], &(iui_icon_spec_t){
                                            .size_rem = 1.05f,
                                            .fg_tok = (k < 2u) ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_PRIMARY,
                                        });
                                    }
                                }
                            }
                            IUI_TEXT("Ear-clipped Bezier fills + AA round-cap strokes tessellated in pure C11.",
                                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }

                        /* Card C: 144Hz GPU Spring Micro-Interaction */
                        IUI_CARD(&(iui_card_t){
                            .title = "144Hz GPU Springs",
                            .badge = "Affine Layer",
                            .elev  = IUI_ELEV_1,
                            .gap   = iui_rem(0.65f),
                        }) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                            .pad = iui_pad_xy_rem(0.95f, 0.75f), .w = iui_pct(100.0f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_BORDER_STRONG,
                                            .border_w = 1.0f, .radius_rem = 0.60f, .elev = IUI_ELEV_2 },
                            }) {
                                app->home_spring_card = iui_builder_parent(ctx);
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER }) {
                                    site_build_brand_emblem(ctx, 1.85f, false);
                                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f) }) {
                                        IUI_TEXT("Spring Transform", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                                        IUI_TEXT("Paint-only GPU matrix", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                    }
                                }
                            }
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Impulse Spring", .icon = IUI_ICON_SPARKLES,
                                .variant = IUI_BTN_SURFACE, .on_click = home_on_boost, .ud = app,
                            });
                        }
                    }
                }
            }
        }
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_HOME_H */
