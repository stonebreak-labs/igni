#ifndef IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H
#define IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H

#include "site_state.h"
#include "site_benchmarks_data.h"

#include "site_manifesto_widgets.h"

/* ── Breakout Visual (Ch 06): Sleek 5-Row Monospace `igni` Command Strip (56rem) ── */
static void manifesto_build_igni_strip(ig_ctx_t *ctx) {
    ig_ctx_t *_ig_ctx = ctx;
    typedef struct {
        const char *cmd;
        const char *desc;
        const char *timing;
    } igni_row_t;

    static const igni_row_t k_rows[5] = {
        { "igni index",
          "Live pure-C11 codebase map, outlines, routes, shaders & UI labels (zero cache)",
          "< 15 ms" },
        { "igni build",
          "Sub-second -O0 unity native, .so modules & auto-chunked WASM (chunks/*.c, shaders/*.frag)",
          "< 1 s" },
        { "igni workbench",
          "Zero-config live .so & GLSL shader hot-reload studio with Inspector, pins & A/B diffs",
          "< 2 ms" },
        { "igni check",
          "1-shot gate: build + --strict-hygiene lint + --stress-text verify + --explore + 1 contact sheet",
          IG_BENCH_AUDIT_EXPLORE_S_STR },
        { "igni ctl",
          "Playwright-grade live window automation, touch swipes, assertions & PNG diffs over a socket",
          "< 1 ms" },
    };

    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f, .backdrop_blur = 20.0f },
    }) {
        /* Header strip */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .gap = ig_rem(0.50f), .wrap = true, .w = ig_pct(100.0f),
                        .pad = ig_pad_xy_rem(0.95f, 0.65f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED },
        }) {
            IG_TEXT("IGNI CLI \xC2\xB7 UNIFIED TERMINAL LOOP", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });
            IG_TEXT(IG_BENCH_IGNI_MUSL_STR " static musl \xC2\xB7 " IG_BENCH_TOOL_COUNT_STR " subcommands \xC2\xB7 doc/schema " IG_BENCH_DOC_MS_STR,
                     &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true });
        }

        for (int r = 0; r < 5; r++) {
            manifesto_build_divider(ctx);
            /* Desktop & tablet (>= MD): sleek 3-column single row */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.85f),
                            .pad = ig_pad_xy_rem(0.95f, 0.65f), .w = ig_pct(100.0f),
                            .show_from_bp = IG_FROM_BP(IG_BP_MD) },
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(9.6f), .no_shrink = true },
                }) {
                    IG_TEXT(k_rows[r].cmd, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_grow(1.0f) },
                }) {
                    IG_TEXT(k_rows[r].desc, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .wrap = true, .selectable = true,
                    });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .min_w = ig_rem(4.8f), .pad = ig_pad_xy_rem(0.50f, 0.16f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.40f },
                }) {
                    IG_TEXT(k_rows[r].timing, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true,
                    });
                }
            }
            /* Compact & mobile (<= SM): 2-line stacked row, live on font zoom & resize */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.28f),
                            .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f),
                            .show_until_bp = IG_UNTIL_BP(IG_BP_SM) },
            }) {
                IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                      .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT(k_rows[r].cmd, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true,
                    });
                    IG_BOX(&(ig_box_t){
                        .layout = { .pad = ig_pad_xy_rem(0.45f, 0.14f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.40f },
                    }) {
                        IG_TEXT(k_rows[r].timing, &(ig_text_t){
                            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG,
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true,
                        });
                    }
                }
                IG_TEXT(k_rows[r].desc, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .wrap = true, .selectable = true,
                });
            }
        }
    }
}

/* ── Breakout Visual (Ch 07): Shipping Today vs. Next on the Roadmap Strip (56rem) ── */
static void manifesto_build_status_strip(ig_ctx_t *ctx, ig_bp_t bp) {
    ig_ctx_t *_ig_ctx = ctx;
    static const char *const k_shipped[5] = {
        "Linux Wayland + Vulkan and freestanding WebAssembly (WebGPU + WebGL2) with GPU raster images & OS portals",
        "Zero-bundler lazy WASM chunks (chunks/*.c + auto wasm_exports.rsp) and single-source igni shader compilation",
        IG_BENCH_COMPONENT_COUNT_STR " retained components, growable UTF-8 editor, 2D vectors, and custom GPU shaders",
        IG_BENCH_AUDIT_RULE_COUNT_STR " deterministic WCAG 2.2 AA and geometric audit rules built into the runtime",
        "Unified igni CLI (" IG_BENCH_TOOL_COUNT_STR " subcommands in a single " IG_BENCH_IGNI_MUSL_STR " static musl binary: index, build, workbench, check)",
    };
    static const char *const k_next[4] = {
        "Direct native macOS (Cocoa + Metal) and Windows (Win32 + D3D12 / Vulkan) backends",
        "Native OS screen-reader bridges (Linux AT-SPI2, Windows UIA, macOS NSAccessibility)",
        "Built-in i18n, BiDi/RTL layout mirroring, CJK/emoji typography, and centralized copy catalogs",
        "Optional local-AI semantic audit pass (igni audit --semantic) for the 1.0 WCAG 2.2 AA gate",
    };

    IG_GRID(&(ig_grid_t){
        .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
        .gap  = ig_rem(0.75f),
    }) {
        /* Left card: Shipping in current release */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(1.00f, 0.90f),
                        .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_y = IG_STRETCH },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_px(3.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f },
            }) {}
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_grow(1.0f) }) {
                IG_TEXT("Shipping in " IGNI_VERSION_TAG, &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                });
                for (int si = 0; si < 5; si++) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_START, .w = ig_pct(100.0f) }) {
                        IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){
                            .size_rem = 0.82f, .fg_tok = IG_TOK_SUCCESS_FG,
                        });
                        IG_BOX(&(ig_box_t){ .layout = { .w = ig_grow(1.0f) } }) {
                            IG_TEXT(k_shipped[si], &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .wrap = true, .selectable = true,
                            });
                        }
                    }
                }
            }
        }

        /* Right card: Next release status */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(1.00f, 0.90f),
                        .gap = ig_rem(0.50f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f },
        }) {
            IG_TEXT("Next on the Roadmap", &(ig_text_t){
                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            for (int ni = 0; ni < 4; ni++) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_START, .w = ig_pct(100.0f) }) {
                    IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                        .size_rem = 0.82f, .fg_tok = IG_TOK_FG_TERTIARY,
                    });
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_grow(1.0f) } }) {
                        IG_TEXT(k_next[ni], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .wrap = true, .selectable = true,
                        });
                    }
                }
            }
        }
    }
}

/* ── Compact Responsive 2-Column Sources Cited Grid (56rem, collapses to 1-col on narrow mobile) ── */
static void manifesto_build_sources_grid(ig_ctx_t *ctx, site_app_t *app,
                                         manifesto_cite_rt_t *cite_rt, ig_bp_t bp) {
    ig_ctx_t *_ig_ctx = ctx;
    IG_COL(&(ig_col_t){ .gap = ig_rem(0.85f), .w = ig_pct(100.0f) }) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
            IG_TEXT("REFERENCES \xC2\xB7 CITATIONS", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });
            ig_node_t pa_h = IG_TEXT("Sources Cited in This Essay", &(ig_text_t){
                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            ig_a11y_set_role(ctx, pa_h, IG_A11Y_ROLE_HEADING);
            ig_a11y_set_heading_level(ctx, pa_h, 2u);
        }

        manifesto_src_ud_t *src_uds = (manifesto_src_ud_t *)ig_scope_calloc(
            ctx, MANIFESTO_REF_COUNT, sizeof(manifesto_src_ud_t));

        IG_GRID(&(ig_grid_t){
            .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(22rem, 1fr))",
            .gap  = ig_rem(0.65f),
        }) {
            for (uint32_t r = 0u; r < MANIFESTO_REF_COUNT; r++) {
                manifesto_src_ud_t *su = src_uds ? &src_uds[r] : NULL;
                if (su) {
                    su->app   = app;
                    su->label = k_manifesto_refs[r].title;
                    su->url   = k_manifesto_refs[r].url;
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.40f),
                                .pad = ig_pad_xy_rem(0.85f, 0.72f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f },
                }) {
                    if (cite_rt) cite_rt->ref_cards[r] = ig_builder_parent(ctx);

                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                          .gap = ig_rem(0.40f), .wrap = true, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                        .pad = ig_pad_xy_rem(0.44f, 0.14f), .no_shrink = true },
                            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED,
                                        .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.75f },
                        }) {
                            if (cite_rt) cite_rt->ref_badges[r] = ig_builder_parent(ctx);
                            ig_node_t bt = IG_TEXT(k_manifesto_refs[r].sym, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true,
                            });
                            if (cite_rt) cite_rt->ref_badge_txts[r] = bt;
                            {
                                ig_text_span_t bsp;
                                memset(&bsp, 0, sizeof(bsp));
                                bsp.start  = 0u;
                                bsp.len    = (uint32_t)strlen(k_manifesto_refs[r].sym);
                                bsp.fg_tok = IG_TOK_ACCENT_FG;
                                bsp.bold   = true;
                                ig_node_set_text_spans(ctx, bt, &bsp, 1u);
                            }
                        }
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER }) {
                            char open_a11y[128];
                            char copy_a11y[128];
                            snprintf(open_a11y, sizeof(open_a11y), "Open %s", k_manifesto_refs[r].title);
                            snprintf(copy_a11y, sizeof(copy_a11y), "Copy URL for %s", k_manifesto_refs[r].title);
                            ig_node_t obtn = IG_BUTTON(&(ig_btn_t){
                                .label      = "Open",
                                .a11y_label = open_a11y,
                                .href       = k_manifesto_refs[r].url,
                                .icon       = IG_ICON_ARROW_RIGHT,
                                .variant    = IG_BTN_TINTED,
                                .on_click   = manifesto_on_open_source,
                                .ud         = su,
                            });
                            if (cite_rt) cite_rt->ref_open_btns[r] = obtn;
                            IG_ICON_BUTTON(&(ig_icon_btn_t){
                                .icon       = IG_ICON_COPY,
                                .a11y_label = copy_a11y,
                                .tooltip    = "Copy URL",
                                .variant    = IG_BTN_GHOST,
                                .on_click   = manifesto_on_copy_source,
                                .ud         = su,
                            });
                        }
                    }

                    IG_TEXT(k_manifesto_refs[r].title, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                        .wrap = true, .selectable = true,
                    });
                    IG_TEXT(k_manifesto_refs[r].note, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .wrap = true, .selectable = true,
                    });
                }
            }
        }

        if (cite_rt) {
            ig_effect_create(ctx, manifesto_cite_sync, cite_rt);
        }
    }
}

static void manifesto_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->manifesto_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);
    app->man_pipe_mode       = ig_sig_i32(ctx, 0);
    app->man_audit_runs      = ig_sig_i32(ctx, 0);
    app->man_audit_nodes     = ig_sig_str(ctx, "--");
    app->man_audit_overflows = ig_sig_str(ctx, "--");
    app->man_audit_text_ov   = ig_sig_str(ctx, "--");
    app->man_audit_overlaps  = ig_sig_str(ctx, "--");
    app->man_audit_contrast  = ig_sig_str(ctx, "--");
    app->man_audit_targets   = ig_sig_str(ctx, "--");
    app->man_audit_summary   = ig_sig_str(ctx, "Click Run Live Audit to inspect every node on this page.");
    app->man_audit_json      = ig_sig_str(ctx, "{\"status\":\"ready\",\"hint\":\"Click Run Live Audit above\"}");
    ig_scope_pop(ctx);
    app->manifesto_inited = true;
}

static void manifesto_mount_early_chapters(ig_ctx_t *ctx, site_app_t *app,
                                           manifesto_pipe_rt_t *pipe_rt,
                                           manifesto_cite_rt_t *cite_rt,
                                           ig_bp_t bp, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
                    /* ── HERO & STONEBREAK LABS PULL-QUOTE (44rem editorial track) ── */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.95f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                    }) {
                        IG_TEXT("MANIFESTO \xC2\xB7 STONEBREAK LABS",
                                 &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                        ig_node_t title = IG_TEXT(
                            "Why We Built a UI Framework in Plain C11",
                            &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        ig_a11y_set_role(ctx, title, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, title, 1u);

                        (void)manifesto_build_cited_text(ctx, cite_rt,
                            "Building fast desktop software today usually forces a bad trade-off. "
                            "Electron gives you modern layout and reactivity, then ships an entire browser and burns "
                            "hundreds of megabytes of RAM just to draw a small utility. "
                            "Established native toolkits like Qt and GTK drag in decades of accumulated tech debt, "
                            "sprawling dependencies, and layers of legacy glue before you paint your first screen. "
                            "Even newer systems-language toolkits trade one stack for another: hundreds of transitive "
                            "packages, multi-megabyte binaries, and slow rebuild loops.");

                        /* Crisp Pull-Quote Callout with 3px left accent stripe */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .gap = ig_rem(0.95f),
                                        .pad = ig_pad_xy_rem(1.05f, 0.95f), .align_y = IG_STRETCH },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                        .inner_rim = 0.14f, .backdrop_blur = 20.0f },
                        }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_px(3.0f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f },
                            }) {}
                            IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_grow(1.0f) }) {
                                IG_TEXT(
                                    "\"Handmade shouldn't take years, modern shouldn't be bloated, strict shouldn't be slow, and AI shouldn't be slop.\"",
                                    &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                                IG_TEXT(
                                    "Stonebreak Labs \xC2\xB7 Igni brings fine-grained reactivity, GPU rendering, and automated verification down to plain C11.",
                                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                            }
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 01: STACK COLLAPSE & WHY NATIVE WINS ── */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.75f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                    }) {
                        manifesto_build_chapter_head(ctx, app, "stack-collapse",
                            "01 \xC2\xB7 STACK COLLAPSE & WHY NATIVE WINS",
                            "Native is going to eat the stack again");
                        (void)manifesto_build_cited_text(ctx, cite_rt,
                            "Web stacks did not win desktop software because HTML, JavaScript bundlers, and 150 MB "
                            "browser runtimes were ideal engineering. They won because instant URL delivery beat installers, "
                            "and maintaining separate Win32, Cocoa, GTK, and web codebases cost more than the Electron overhead. "
                            "Today, that trade-off is shifting:");

                        /* 4-row evidence card with uniform IG_TOK_ACCENT_FG left bars */
                        static const char *const k_sc_titles[4] = {
                            "Ahead-of-time native collapse",
                            "Compiled native over the wire",
                            "Native clients over sockets",
                            "GPU-native desktop craft",
                        };
                        static const char *const k_sc_bodies[4] = {
                            "Bun 1.5 \xC2\xA7" "1 compiles JS and TypeScript straight to native executables, cutting real production tool CPU and memory by roughly 40%.",
                            "Figma \xC2\xA7" "2 and Adobe Photoshop on the Web \xC2\xA7" "3 proved real C++ engines can ship directly into browser tabs via WebAssembly and GPU rendering.",
                            "Phoenix LiveView Native \xC2\xA7" "4 pioneered pushing lightweight UI updates over the wire to real native views instead of sluggish WebViews.",
                            "Native GPU-accelerated tools like Ghostty \xC2\xA7" "5 consistently beat Electron on input latency, memory usage, and frame pacing.",
                        };
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.60f),
                                        .pad = ig_pad_xy_rem(0.95f, 0.85f), .w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                        .inner_rim = 0.14f },
                        }) {
                            for (int bi = 0; bi < 4; bi++) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_STRETCH,
                                                .gap = ig_rem(0.65f), .w = ig_pct(100.0f) },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_px(2.0f), .min_h = ig_rem(1.1f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f },
                                    }) {}
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.14f), .w = ig_grow(1.0f) }) {
                                        IG_TEXT(k_sc_titles[bi], &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        (void)manifesto_build_cited_text_ex(ctx, cite_rt, k_sc_bodies[bi],
                                                                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                                    }
                                }
                            }
                        }

                        (void)manifesto_build_cited_text(ctx, cite_rt,
                            "WebAssembly turns the browser into a zero-install target for compiled native code, and better "
                            "tooling lowers the cost of targeting real platform APIs directly. When one plain C11 codebase "
                            "renders at 144 Hz on Vulkan and ships over HTTP in kilobytes of WebAssembly and WebGPU, "
                            "the heavy JavaScript stack in between is no longer necessary.");
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 02: REACTIVITY & MEMORY (+ Interactive Pipeline Diagram Breakout) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.25f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "reactivity-memory",
                                "02 \xC2\xB7 REACTIVITY & MEMORY",
                                "Fine-grained signals fit flat C memory naturally");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "SolidJS \xC2\xA7" "6 proved that you never need to re-run component trees on every keystroke. "
                                "Mount views once, then wire reactive signals straight to the exact leaf properties that depend on them. "
                                "In C11, that model pairs naturally with Mike Acton's data-oriented Struct-of-Arrays layout \xC2\xA7" "7 "
                                "and the Handmade ethos of explicit, predictable memory \xC2\xA7" "8. "
                                "Every node, signal, and scope lives in a flat array addressed by a 32-bit generational handle. "
                                "When a view closes, its scope frees all child nodes, listeners, timers, and allocations in one sweep. "
                                "Stale callbacks cannot crash a live window.");
                        }

                        manifesto_build_pipeline_card(ctx, app, pipe_rt, bp, compact);
                    }
}

static void manifesto_mount_middle_chapters(ig_ctx_t *ctx, site_app_t *app,
                                            manifesto_cite_rt_t *cite_rt, ig_bp_t bp) {
    ig_ctx_t *_ig_ctx = ctx;
                    /* ── CHAPTER 03: C11 VS. RUST & GPUI (+ 2-Col Comparison Breakout) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.15f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "c11-vs-rust-gpui",
                                "03 \xC2\xB7 C11 VS. RUST & GPUI",
                                "Why C11 instead of Rust and GPUI?");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "GPUI \xC2\xA7" "9 and Zed proved that a native GPU-first UI can match browser ergonomics while "
                                "running far faster than Electron. We respect that work enormously. GPUI leads Igni today "
                                "on cross-platform maturity across macOS, Windows, and Linux. Igni takes a different bet "
                                "in plain ISO C11: zero crate bloat, instant rebuilds, a universal C ABI, and fine-grained leaf "
                                "signals that skip layout altogether. The entire framework (retained core, Wayland and Vulkan "
                                "backend, freestanding WebAssembly host, and all three GPU shader targets) measures "
                                IG_BENCH_LOC_FRAMEWORK_STR " lines with zero external core dependencies. The pure-C11 core is "
                                IG_BENCH_LOC_CORE_STR " lines. One engineer can read it in a day.");
                        }

                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .w = ig_pct(100.0f) }) {
                            IG_GRID(&(ig_grid_t){
                                .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
                                .gap  = ig_rem(0.75f),
                            }) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                .gap = ig_rem(0.35f), .w = ig_pct(100.0f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                .inner_rim = 0.14f },
                                }) {
                                    IG_TEXT("Where GPUI leads today", &(ig_text_t){
                                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                    });
                                    IG_TEXT(
                                        "Battle-tested daily inside Zed across macOS, Windows, and Linux, with mature native OS integration and a rich Rust ecosystem.",
                                        &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                }
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_y = IG_STRETCH },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                .inner_rim = 0.14f },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_px(3.0f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f },
                                    }) {}
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_grow(1.0f) }) {
                                        IG_TEXT("Why Igni bets on C11", &(ig_text_t){
                                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                                        });
                                        IG_TEXT(
                                            IG_BENCH_CORE_WASM_RAW_STR " freestanding WebAssembly core (" IG_BENCH_CORE_WASM_BR_STR
                                            " Brotli), ~0.5 ms shared-library hot-reloading, direct C ABI for any language, and 0-layout leaf signals.",
                                            &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                    }
                                }
                            }
                            {
                                static const struct { const char *title; const char *body; } k_c11_xp[3] = {
                                    {
                                        "Every OS speaks C",
                                        "Linux, Windows, macOS, mobile, embedded targets, and freestanding WebAssembly all run C natively with no runtime VM or bridge layer.",
                                    },
                                    {
                                        "Flat ABI for any language",
                                        "A plain C11 ABI lets teams call Igni directly from Rust, Zig, C++, Odin, Swift, or Python without wrapper runtimes or ecosystem lock-in.",
                                    },
                                    {
                                        "Toolchains that last decades",
                                        "Standard C11 compiles in milliseconds across x86_64, arm64, RISC-V, and wasm32 without edition churn or breaking package trees.",
                                    },
                                };
                                IG_GRID(&(ig_grid_t){
                                    .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                                    .gap  = ig_rem(0.75f),
                                }) {
                                    for (uint32_t xi = 0u; xi < 3u; xi++) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                        .gap = ig_rem(0.35f), .w = ig_pct(100.0f) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                        .inner_rim = 0.14f },
                                        }) {
                                            IG_TEXT(k_c11_xp[xi].title, &(ig_text_t){
                                                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                            });
                                            IG_TEXT(k_c11_xp[xi].body, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                            });
                                        }
                                    }
                                }
                            }
                            IG_ROW(&(ig_row_t){ .align_x = IG_START, .w = ig_pct(100.0f) }) {
                                IG_BUTTON(&(ig_btn_t){
                                    .label      = "Inspect full codebase breakdown",
                                    .a11y_label = "Inspect full codebase breakdown in Benchmarks",
                                    .href       = "#/benchmarks",
                                    .icon       = IG_ICON_ARROW_RIGHT,
                                    .variant    = IG_BTN_GHOST,
                                    .on_click   = manifesto_on_go_bench,
                                    .ud         = app,
                                });
                            }
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 04: PLAIN .C OVER UI LANGUAGES (+ Distinct GPU Math Beat) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.15f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "plain-c",
                                "04 \xC2\xB7 PLAIN .C OVER UI LANGUAGES",
                                "Plain .c files beat custom UI languages");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "Every custom UI language or template preprocessor adds friction. You inherit extra build "
                                "steps, opaque compiler errors, broken debuggers, and another dialect for both engineers "
                                "and coding agents to misread. Igni keeps every screen, component, and reactive binding "
                                "in plain ISO C11 using designated initializers and a handful of small macros. Your compiler "
                                "type-checks every prop, your debugger steps straight into layout code, and every standard "
                                "C tool works out of the box.");
                        }

                        /* Distinct visual sub-beat: Direct Math over Heavy Rendering Stacks (56rem) */
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.25f),
                                            .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                            }) {
                                IG_TEXT("DIRECT MATH OVER HEAVY RENDERING STACKS", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                                });
                                IG_TEXT(
                                    "The GPU renderer follows the same principle: skip multi-pass shadow atlases and fragile subpixel hacks, and handle depth and typography directly in two focused passes.",
                                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                            }

                            IG_GRID(&(ig_grid_t){
                                .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
                                .gap  = ig_rem(0.75f),
                            }) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_y = IG_STRETCH },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                .inner_rim = 0.14f },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_px(2.0f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f },
                                    }) {}
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_grow(1.0f) }) {
                                        IG_TEXT("Single-Quad Analytical Shadows", &(ig_text_t){
                                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        (void)manifesto_build_cited_text_ex(ctx, cite_rt,
                                            "Evan Wallace's closed-form Gaussian integral \xC2\xA7" "10 evaluates smooth rounded-rectangle drop shadows in a single fragment pass. Zero offscreen blur targets and zero shadow atlas memory.",
                                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                                    }
                                }

                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(1.00f, 0.85f),
                                                .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_y = IG_STRETCH },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                                .inner_rim = 0.14f },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_px(2.0f), .no_shrink = true },
                                        .style  = { .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f },
                                    }) {}
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_grow(1.0f) }) {
                                        IG_TEXT("OLED-Safe Grayscale Text", &(ig_text_t){
                                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        (void)manifesto_build_cited_text_ex(ctx, cite_rt,
                                            "FreeType vertical-only hinting and native stem darkening \xC2\xA7" "11 pair with 4-phase horizontal positioning and linear-light coverage calibration. Text stays crisp on QD-OLED and WOLED panels with zero RGB fringing.",
                                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                                    }
                                }
                            }
                        }
                    }
}

static void manifesto_mount_late_chapters(ig_ctx_t *ctx, site_app_t *app,
                                          manifesto_cite_rt_t *cite_rt,
                                          ig_bp_t bp, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
                    /* ── CHAPTER 05: BUILT-IN VERIFICATION (+ Live Self-Auditor & verify_window.c) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.25f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "verification",
                                "05 \xC2\xB7 BUILT-IN VERIFICATION",
                                "The build should catch visual bugs before users do");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "Calling software \"safe\" when it leaks VRAM, clips labels, drops frames, or ships "
                                "unreadable low-contrast text misses the point. Borrowing from SQLite's testing discipline "
                                "\xC2\xA7" "12 and TigerBeetle's TigerStyle budgets \xC2\xA7" "13, verification belongs inside "
                                "the build itself. W3C WCAG 2.2 and axe-core \xC2\xA7" "14 showed accessibility can be checked "
                                "mechanically. Because Igni owns its layout solver and color tokens, the runtime runs "
                                IG_BENCH_AUDIT_RULE_COUNT_STR " deterministic WCAG 2.2 AA and geometric checks on any live "
                                "window in under a millisecond and outputs exact coordinates and contrast ratios as JSON.");
                        }

                        manifesto_build_audit_section(ctx, app, bp);
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 06: AGENT-NATIVE CLI TOOLING (+ 5-Row Monospace igni Strip) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.20f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        ig_router_set_anchor(ctx, ig_builder_parent(ctx), "agent-tooling");
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "agent-tooling",
                                "06 \xC2\xB7 AGENT-NATIVE CLI TOOLING",
                                "Built for humans and AI agents from the terminal up");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "As diffusion language models \xC2\xA7" "17, custom inference silicon \xC2\xA7" "18, "
                                "and faster local models push code generation into thousands of tokens per second, "
                                "an agent can write an entire UI component in a fraction of a second. If compiling, "
                                "bundling, and booting a headless browser test harness still takes 10 to 30 seconds, "
                                "the UI toolchain becomes the bottleneck and fast models spend most of their time waiting.");
                            (void)manifesto_build_cited_text(ctx, cite_rt,
                                "Both Armin Ronacher \xC2\xA7" "15 and Anthropic's agent engineering team \xC2\xA7" "16 "
                                "noted that composable CLI tools beat heavy GUI wrappers and bloated MCP plumbing on token "
                                "cost, speed, and reliability: text in, JSON out, self-describing via --help, and scriptable "
                                "from any shell. Igni packs all " IG_BENCH_TOOL_COUNT_STR " commands into one " IG_BENCH_IGNI_MUSL_STR
                                " static executable (igni) built around the Golden 3-Command Agent Loop: orient in < 15 ms with "
                                "igni index, build or live-reload in igni build / igni workbench --live (< 2 ms .so swap, "
                                "live A/B diffs, inline pins), and gate every route and overlay with igni check --stress-text "
                                "and one labeled contact_sheet.png.");
                        }

                        manifesto_build_igni_strip(ctx);
                    }

                    manifesto_build_divider(ctx);

                    /* ── CHAPTER 07: HONEST RELEASE STATUS & CLOSING SIGN-OFF ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.15f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.50f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            manifesto_build_chapter_head(ctx, app, "status",
                                "07 \xC2\xB7 WHERE " IGNI_VERSION_TAG " STANDS",
                                "Where " IGNI_VERSION_TAG " stands today, and what comes next");
                        }

                        manifesto_build_status_strip(ctx, bp);

                        /* Crisp 2-sentence closing manifesto sign-off (44rem editorial track) */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            IG_TEXT(
                                "Fast, readable, accessible software does not need hundreds of megabytes of runtime overhead. Plain C11, direct GPU rendering, and build-time checks are enough to ship native desktop and web apps from one codebase.",
                                &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                            IG_TEXT(
                                "Stonebreak Labs \xC2\xB7 Igni " IGNI_VERSION_TAG,
                                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                        }
                    }

                    manifesto_build_divider(ctx);

                    /* ── COMPACT 2-COLUMN SOURCES CITED GRID (56rem) ── */
                    manifesto_build_sources_grid(ctx, app, cite_rt, bp);

                    /* ── NEXT STEPS FOOTER ── */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .wrap = true, .w = ig_pct(100.0f) }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Components" : "Explore Component Wiki",
                            .a11y_label = "Explore Component Wiki",
                            .href = "#/components",
                            .icon = IG_ICON_LAYERS,
                            .variant = IG_BTN_SOLID, .on_click = manifesto_on_go_comp, .ud = app,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Docs Wiki" : "Read Documentation",
                            .a11y_label = "Read Documentation Wiki",
                            .href = "#/docs",
                            .icon = IG_ICON_ARROW_RIGHT,
                            .variant = IG_BTN_TINTED, .on_click = manifesto_on_go_docs, .ud = app,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = compact ? "Benchmarks" : "Measured Benchmarks",
                            .a11y_label = "View Verified Benchmarks",
                            .href = "#/benchmarks",
                            .icon = IG_ICON_ZAP,
                            .variant = IG_BTN_SURFACE, .on_click = manifesto_on_go_bench, .ud = app,
                        });
                    }
}

static void manifesto_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    manifesto_ensure_init(ctx, app);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    ig_bp_t bp = ig_breakpoint(ig_ctx_tokens(ctx), win_w);
    bool compact = (bp <= IG_BP_MD);
    ig_len_t ch_gap = (bp <= IG_BP_SM) ? ig_rem(1.05f) : ig_rem(1.35f); /* 2.70rem rhythm across dividers */

    manifesto_pipe_rt_t *pipe_rt = (manifesto_pipe_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(manifesto_pipe_rt_t));
    if (pipe_rt) {
        pipe_rt->app         = app;
        pipe_rt->pulse_sig   = ig_sig_f32(ctx, -1.0f);
        pipe_rt->pulse_timer = IG_TIMER_NULL;
    }

    manifesto_cite_rt_t *cite_rt = (manifesto_cite_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(manifesto_cite_rt_t));
    if (cite_rt) {
        cite_rt->app        = app;
        cite_rt->active_ref = ig_sig_i32(ctx, -1);
    }

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = (bp <= IG_BP_SM) ? ig_pad_trbl_rem(0.95f, 0.95f, 2.00f, 0.45f)
                                     : ig_pad_trbl_rem(2.00f, 1.25f, 3.25f, 1.25f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.5f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                /* 56rem visual breakout stage with centered 44rem editorial prose tracks inside */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ch_gap, .align_x = IG_CENTER,
                                .w = ig_pct(100.0f), .max_w = ig_rem(56.0f) },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Manifesto",
                }) {
                    manifesto_mount_early_chapters(ctx, app, pipe_rt, cite_rt, bp, compact);
                    manifesto_build_divider(ctx);
                    manifesto_mount_middle_chapters(ctx, app, cite_rt, bp);
                    manifesto_build_divider(ctx);
                    manifesto_mount_late_chapters(ctx, app, cite_rt, bp, compact);
                }
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H */
