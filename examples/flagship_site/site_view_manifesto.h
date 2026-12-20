#ifndef IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H
#define IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H

#include "site_state.h"

/* ==================== Section 2: Architectural Manifesto (#/manifesto) ==================== */

typedef struct {
    iui_node_t vec_node;
} manifesto_diag_rt_t;

static void manifesto_diag_free(void *ud) {
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, ud);
}

/* Crisp custom 2D vector pipeline flow diagram rendered natively via iui_path_t */
static void manifesto_diag_sync(iui_ctx_t *ctx, void *ud) {
    manifesto_diag_rt_t *rt = (manifesto_diag_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt || !iui_node_is_alive(ctx, rt->vec_node)) return;

    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_path_t p;
    iui_path_init(&p, iui_alloc_default());

    /* 5 pipeline nodes + connecting arrows in normalized 600x120 viewBox */
    static const float bx[5] = { 12.0f, 134.0f, 256.0f, 378.0f, 500.0f };
    for (int i = 0; i < 5; i++) {
        iui_path_rounded_rect(&p, bx[i], 28.0f, 92.0f, 64.0f, 10.0f);
        if (i < 4) {
            float x0 = bx[i] + 92.0f;
            float x1 = bx[i + 1];
            float my = 60.0f;
            iui_path_move_to(&p, x0 + 3.0f, my);
            iui_path_line_to(&p, x1 - 4.0f, my);
            iui_path_move_to(&p, x1 - 10.0f, my - 5.0f);
            iui_path_line_to(&p, x1 - 4.0f, my);
            iui_path_line_to(&p, x1 - 10.0f, my + 5.0f);
        }
    }
    /* Paint-only bypass arc from Signal Graph (box 1) directly to Render Plan (box 3) */
    iui_path_move_to(&p, bx[1] + 46.0f, 28.0f);
    iui_path_quad_to(&p, bx[2] + 46.0f, 2.0f, bx[3] + 46.0f, 28.0f);
    /* Bypass arrow head */
    iui_path_move_to(&p, bx[3] + 41.0f, 21.0f);
    iui_path_line_to(&p, bx[3] + 46.0f, 28.0f);
    iui_path_line_to(&p, bx[3] + 51.0f, 21.0f);

    iui_node_set_vector(ctx, rt->vec_node, p.cmds, p.count,
                        iui_rgba_a(tok->accent, tok->is_dark ? 0.14f : 0.10f),
                        tok->accent_fg, 1.85f);
    iui_node_set_vector_viewbox(ctx, rt->vec_node, 604.0f, 112.0f);
    iui_path_free(&p);
}

static void manifesto_on_go_docs(iui_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, 0); }
static void manifesto_on_go_bench(iui_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_BENCHMARKS, -1); }

static void manifesto_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_SM);

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(0.75f, 0.70f, 1.5f, 0.45f)
                           : iui_pad_trbl_rem(1.5f, 1.1f, 2.5f, 1.1f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(1.5f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(1.65f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(54.0f) },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Architectural Manifesto",
                }) {
                    /* Header */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true }) {
                            IUI_BADGE(&(iui_badge_t){ .text = "MANIFESTO", .tone = IUI_TONE_ACCENT });
                            IUI_BADGE(&(iui_badge_t){ .text = "FIRST PRINCIPLES", .tone = IUI_TONE_DEFAULT });
                        }
                        iui_node_t title = IUI_TEXT(
                            "Why Pure ISO C11 + Data-Oriented Signals Beats Virtual DOMs and Pointer Trees.",
                            &(iui_text_t){ .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                        iui_a11y_set_role(ctx, title, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, title, 1u);

                        IUI_TEXT(
                            "Modern UI development asks engineers to pick their poison: ship a 150 MB Chromium runtime to get "
                            "ergonomic reactivity and CSS Grid, or fight pointer-chasing C++ object hierarchies and brittle "
                            "immediate-mode layout ceilings to stay native. Ignite UI v1.0 refuses that trade-off.",
                            &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                    }

                    /* Pull Quote (drag-selectable) */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(1.25f, 1.0f),
                                    .gap = iui_rem(0.45f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_BORDER_STRONG,
                                    .border_w = 1.0f, .radius_rem = 0.65f },
                    }) {
                        IUI_TEXT(
                            "\"Components are mount-once setup functions, never render loops. When a single signal changes, only that exact GPU primitive should wake up.\"",
                            &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                        IUI_TEXT("Core invariant of Ignite UI v1.0  -  verified: 35.5 ns flush, 0 layout passes on paint-only updates",
                                 &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                    }

                    /* Custom 2D Vector Pipeline Diagram */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Three-Phase Reactive & Optical Pipeline",
                        .subtitle = "Paint-only signals bypass the layout solver completely (top arc), jumping straight to the 256-byte GPU stream.",
                        .badge    = "2D Vector",
                        .elev     = IUI_ELEV_1,
                        .gap      = iui_rem(0.65f),
                    }) {
                        iui_node_t vn = iui_node_create(ctx, IUI_NODE_VECTOR);
                        iui_node_append(ctx, iui_builder_parent(ctx), vn);
                        iui_layout_in_t vli = iui_layout_in_default();
                        vli.width  = iui_pct(100.0f);
                        vli.height = iui_rem(6.5f);
                        iui_node_set_layout(ctx, vn, &vli);
                        {
                            iui_alloc_t a = iui_alloc_default();
                            manifesto_diag_rt_t *rt = (manifesto_diag_rt_t *)iui_mem_calloc(&a, 1u, sizeof(manifesto_diag_rt_t));
                            if (rt) {
                                rt->vec_node = vn;
                                iui_on_cleanup(ctx, manifesto_diag_free, rt);
                                iui_effect_create(ctx, manifesto_diag_sync, rt);
                            }
                        }
                        IUI_GRID(&(iui_grid_t){
                            .cols = "repeat(auto-fit, minmax(8.5rem, 1fr))",
                            .gap  = iui_rem(0.45f),
                        }) {
                            static const char *const k_stages[5] = {
                                "1. OS Input", "2. Signal Graph", "3. Dirty Layout", "4. Render Plan", "5. 4x MSAA GPU"
                            };
                            static const char *const k_sub[5] = {
                                "Capture->Bubble", "35ns topological", "0 passes if paint", "256B std430", "Vulkan / WGSL"
                            };
                            for (int i = 0; i < 5; i++) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.55f, 0.45f), .gap = iui_rem(0.10f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.45f },
                                }) {
                                    IUI_TEXT(k_stages[i], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });
                                    IUI_TEXT(k_sub[i],    &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                                }
                            }
                        }
                    }

                    /* 5 Editorial Pillars */
                    static const char *const k_ch_title[5] = {
                        "1. Zero Pointer-Chasing, Zero Dangling Callbacks",
                        "2. SolidJS Fine-Grained Reactivity Without a JS Runtime",
                        "3. Owned Flexbox, Flex-Wrap & CSS Grid with First-Class rem",
                        "4. First-Principles Linear-Light Optical Craft",
                        "5. 100% Pure .c Files — Zero Templating DSL, Zero Codegen"
                    };
                    static const char *const k_ch_body[5] = {
                        "Object-oriented widget trees scatter tiny heap objects across RAM and invite use-after-free bugs when callbacks outlive panels. Ignite UI stores every node, scope, signal, effect, and document in growable contiguous Struct-of-Arrays pools indexed by 32-bit generational handles (20-bit slot + 12-bit generation). Disposing a reactive scope cleans up every owned node, listener, timer, and memo in O(k).",
                        "Virtual DOM frameworks re-execute component functions and diff trees on every keystroke. Ignite UI adapts SolidJS's insight cleanly to C11: signals automatically track reads inside memos and effects, flush topologically with zero diamond glitches, and drive GPU properties like opacity, transforms, and scroll offsets with 0 layout work and 0% idle CPU.",
                        "Immediate-mode wrappers struggle with responsive grids, multi-line wrapping, and 100k-row virtual scrolling. Ignite UI's owned DOD layout engine implements Flexbox, Flex-Wrap, W3C iterative minmax CSS Grid, anchored flip-clamping, and per-node measurement caching — visiting just 3 nodes (0.08 ms) when a leaf mutates inside a 100,000-node tree.",
                        "Flat sRGB blending muddies typography, bands gradients, and creates uneven corner halos. Ignite UI composites directly into 4x MSAA RGBA16F linear light with physically calibrated glyph gamma, single-quad analytical erf drop shadows, pooled Dual Kawase frosted blur, anti-aliased rounded clipping, and 2D Laplacian blue-noise dithering across Vulkan, WebGPU, and WebGL2.",
                        "Every single screen you are looking at right now — this manifesto, the searchable docs wiki, the 100k-row telemetry Studio IDE — compiles straight from standard ISO C11 (.c and .h files) under gcc, clang, static musl-gcc, and freestanding clang --target=wasm32 -nostdlib. No preprocessor magic, no hidden VM, and zero Python in the build or test pipeline."
                    };
                    for (int i = 0; i < 5; i++) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                            iui_node_t ch = IUI_TEXT(k_ch_title[i], &(iui_text_t){ .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                            iui_a11y_set_role(ctx, ch, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, ch, 2u);
                            IUI_TEXT(k_ch_body[i], &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                        }
                    }

                    /* Copyable C11 comparison snippet */
                    site_build_code_card(ctx, app, "manifesto/mount_once_pattern.c",
                        "/* Mount once: parent tree NEVER re-executes when telemetry streams at 144Hz */\n"
                        "static void mount_panel(iui_ctx_t *ctx, iui_node_t root, telemetry_t *t) {\n"
                        "    IUI_MOUNT(ctx, root) {\n"
                        "        IUI_GRID(&(iui_grid_t){ .cols = \"16rem 1fr\", .gap = iui_rem(1.0f), .fill = true }) {\n"
                        "            IUI_SHOW(t->sidebar_open, mount_sidebar, NULL, t);\n"
                        "            IUI_CARD(&(iui_card_t){ .title = \"Live Telemetry\", .elev = IUI_ELEV_2 }) {\n"
                        "                IUI_TEXT_BIND(t->fps_memo, &(iui_text_t){ .role = IUI_TYPE_H2 });\n"
                        "                IUI_SPARKLINE(&(iui_sparkline_t){\n"
                        "                    .samples = t->ring, .count = 64u, .version_sig = t->tick_sig,\n"
                        "                });\n"
                        "            }\n"
                        "        }\n"
                        "    }\n"
                        "}");

                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.65f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Docs Wiki" : "Explore Documentation Wiki",
                            .a11y_label = "Explore Documentation Wiki",
                            .icon = IUI_ICON_ARROW_RIGHT,
                            .variant = IUI_BTN_SOLID, .on_click = manifesto_on_go_docs, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Benchmarks" : "View Verified Benchmarks",
                            .a11y_label = "View Verified Benchmarks",
                            .icon = IUI_ICON_ZAP,
                            .variant = IUI_BTN_SURFACE, .on_click = manifesto_on_go_bench, .ud = app,
                        });
                    }
                }
            }
        }
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H */
