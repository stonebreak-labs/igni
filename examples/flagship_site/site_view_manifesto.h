#ifndef IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H
#define IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H

#include "site_state.h"

/* ==================== Section 2: Engineering Manifesto (#/manifesto) ==================== */

typedef struct {
    site_app_t *app;
    iui_node_t  bypass_vec;
    iui_node_t  bypass_txt;
    iui_node_t  stage_cards[5];
    iui_node_t  stage3_sub;
} manifesto_pipe_rt_t;

static void manifesto_pipe_free(void *ud) {
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, ud);
}

/* Interactive Architecture Diagram: stroke-only curved bypass arc + 5 real labeled stage cards */
static void manifesto_pipe_sync(iui_ctx_t *ctx, void *ud) {
    manifesto_pipe_rt_t *rt = (manifesto_pipe_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    int32_t mode = iui_sig_get_i32(ctx, rt->app->man_pipe_mode);
    bool paint_only = (mode == 0);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;

    /* 1. Stroke-only curved bypass arc connecting Signal Graph (stage 2) -> Render Plan (stage 4) */
    if (iui_node_is_alive(ctx, rt->bypass_vec)) {
        if (paint_only) {
            iui_path_t p;
            iui_path_init(&p, iui_alloc_default());

            /* Centers of stage 2 (~30% across) and stage 4 (~70% across) in 600x44 viewBox */
            iui_path_move_to(&p, 180.0f, 38.0f);
            iui_path_quad_to(&p, 300.0f, 4.0f, 420.0f, 38.0f);
            /* Tangent-aligned arrowhead at t=1 (incoming tangent u=(0.962, 0.273)) */
            iui_path_move_to(&p, 408.9f, 40.6f);
            iui_path_line_to(&p, 420.0f, 38.0f);
            iui_path_line_to(&p, 411.9f, 30.0f);

            /* Explicitly transparent fill + open subpaths never auto-fill */
            iui_node_set_vector(ctx, rt->bypass_vec, p.cmds, p.count,
                                iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), tok->accent_fg, 2.4f);
            iui_node_set_vector_viewbox(ctx, rt->bypass_vec, 600.0f, 44.0f);
            iui_node_set_opacity(ctx, rt->bypass_vec, 1.0f);
            iui_path_free(&p);
        } else {
            /* Hide bypass arc cleanly when Layout-Affecting Change is selected */
            iui_node_set_opacity(ctx, rt->bypass_vec, 0.0f);
        }
    }

    if (iui_node_is_alive(ctx, rt->bypass_txt)) {
        iui_node_set_text(ctx, rt->bypass_txt,
                          paint_only
                          ? "Skip layout -> paint only (0 layout passes)"
                          : "Layout needed -> runs dirty-subtree pass before painting");
        iui_node_set_text_style(ctx, rt->bypass_txt, IUI_TYPE_SMALL,
                                paint_only ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_SECONDARY,
                                iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), true);
    }

    /* 2. Highlight active stages and dim Stage 3 (Dirty Layout) when Paint-Only is selected */
    for (int i = 0; i < 5; i++) {
        if (!iui_node_is_alive(ctx, rt->stage_cards[i])) continue;
        iui_style_t st = *iui_node_get_style(ctx, rt->stage_cards[i]);
        if (i == 2) {
            st.opacity    = paint_only ? 0.62f : 1.0f;
            st.bg_kind    = IUI_BG_SOLID;
            st.bg_tok     = paint_only ? IUI_TOK_SURFACE_ELEVATED : IUI_TOK_SURFACE_TINTED;
            st.border_tok = paint_only ? IUI_TOK_BORDER_SUBTLE : IUI_TOK_ACCENT;
            st.border_w   = paint_only ? 1.0f : 2.0f;
        } else {
            bool is_endpoint = (i == 1 || i == 3) && paint_only;
            st.opacity    = 1.0f;
            st.bg_kind    = IUI_BG_SOLID;
            st.bg_tok     = is_endpoint ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;
            st.border_tok = is_endpoint ? IUI_TOK_ACCENT : IUI_TOK_BORDER_STRONG;
            st.border_w   = is_endpoint ? 1.5f : 1.0f;
        }
        iui_node_set_style(ctx, rt->stage_cards[i], &st);
    }

    if (iui_node_is_alive(ctx, rt->stage3_sub)) {
        iui_node_set_text(ctx, rt->stage3_sub,
                          paint_only ? "Skipped — 0 passes" : "Re-measures dirty subtree");
    }
}

/* ── Live Interactive Self-Audit Handler (Works identically in Vulkan & WASM!) ── */
static void manifesto_on_run_audit(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_ctx_t  *ctx = ev->ctx;
    if (!app || !ctx) return;

    (void)iui_layout_solve(ctx, app->win);

    double t0 = site_now_ms_f64(ctx);
    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    bool pass = iui_audit_window(ctx, app->win, &rep);
    double elapsed_ms = site_now_ms_f64(ctx) - t0;
    if (elapsed_ms < 0.001) elapsed_ms = 0.001;

    uint32_t c_overflow = 0u, c_text = 0u, c_overlap = 0u, c_contrast = 0u, c_target = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        switch (rep.issues[i].code) {
            case IUI_AUDIT_OVERFLOW_X:
            case IUI_AUDIT_CHILD_OVERFLOW_X:
            case IUI_AUDIT_CHILD_OVERFLOW_Y:
                c_overflow++;
                break;
            case IUI_AUDIT_TEXT_OVERFLOW:
                c_text++;
                break;
            case IUI_AUDIT_SIBLING_OVERLAP:
                c_overlap++;
                break;
            case IUI_AUDIT_CONTRAST_LOW:
                c_contrast++;
                break;
            case IUI_AUDIT_HIT_TARGET_SMALL:
            case IUI_AUDIT_A11Y_LABEL_EMPTY:
                c_target++;
                break;
            default:
                break;
        }
    }

    iui_str_buf_t jbuf;
    iui_str_buf_init(&jbuf, iui_alloc_default());
    (void)iui_audit_write_json(&rep, &jbuf);

    char b_nodes[32], b_ov[32], b_txt[32], b_ovl[32], b_cr[32], b_tgt[32], b_sum[192];
    snprintf(b_nodes, sizeof(b_nodes), "%u", rep.nodes_checked);
    snprintf(b_ov,    sizeof(b_ov),    "%u", c_overflow);
    snprintf(b_txt,   sizeof(b_txt),   "%u", c_text);
    snprintf(b_ovl,   sizeof(b_ovl),   "%u", c_overlap);
    snprintf(b_cr,    sizeof(b_cr),    "%u", c_contrast);
    snprintf(b_tgt,   sizeof(b_tgt),   "%u", c_target);
    int32_t run_no = iui_sig_get_i32(ctx, app->man_audit_runs) + 1;
    snprintf(b_sum, sizeof(b_sum),
             "Audit #%d %s in %.2f ms  -  %u nodes audited  -  %u issues detected",
             (int)run_no, pass ? "PASS" : "ISSUES FOUND", elapsed_ms,
             rep.nodes_checked, rep.count);

    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->man_audit_runs, run_no);
        iui_sig_set_str(ctx, app->man_audit_nodes, b_nodes);
        iui_sig_set_str(ctx, app->man_audit_overflows, b_ov);
        iui_sig_set_str(ctx, app->man_audit_text_ov, b_txt);
        iui_sig_set_str(ctx, app->man_audit_overlaps, b_ovl);
        iui_sig_set_str(ctx, app->man_audit_contrast, b_cr);
        iui_sig_set_str(ctx, app->man_audit_targets, b_tgt);
        iui_sig_set_str(ctx, app->man_audit_summary, b_sum);
        iui_sig_set_str(ctx, app->man_audit_json, iui_str_buf_cstr(&jbuf));
    }

    if (app->toasts) {
        char tmsg[96];
        snprintf(tmsg, sizeof(tmsg), "Live audit: %u nodes checked, %u issues (%.2f ms)",
                 rep.nodes_checked, rep.count, elapsed_ms);
        iui_toast_push(app->toasts, tmsg, pass ? IUI_TONE_SUCCESS : IUI_TONE_WARNING, 2200u);
    }

    iui_str_buf_free(&jbuf);
    iui_audit_report_free(&rep);
}

static void manifesto_on_copy_json(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    const char *js = iui_sig_get_str(ev->ctx, app->man_audit_json);
    if (js && js[0]) {
        iui_clipboard_set(ev->ctx, js, strlen(js));
        if (app->toasts) iui_toast_push(app->toasts, "Copied live audit JSON to clipboard", IUI_TONE_SUCCESS, 1800u);
    }
}

static void manifesto_on_go_comp(iui_ev_t *ev, void *ud)  { (void)ev; site_navigate_comp((site_app_t *)ud, 0); }
static void manifesto_on_go_docs(iui_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, 0); }
static void manifesto_on_go_bench(iui_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_BENCHMARKS, -1); }

static void manifesto_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    iui_bp_t bp = iui_breakpoint(iui_ctx_tokens(ctx), win_w);
    bool compact = (bp <= IUI_BP_MD);

    static const char *const k_pipe_modes[2] = { "Paint-Only Signal", "Layout-Affecting Change" };
    static const char *const k_pipe_modes_sm[2] = { "Paint-Only", "Layout Change" };

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = (bp <= IUI_BP_SM) ? iui_pad_trbl_rem(0.75f, 0.95f, 1.5f, 0.45f)
                                     : iui_pad_trbl_rem(1.5f, 1.15f, 2.5f, 1.15f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(1.5f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(1.75f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(58.0f) },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Manifesto",
                }) {
                    /* ── 1. ESSAY HEADER ── */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT("MANIFESTO  -  STONEBREAK LABS",
                                 &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                        iui_node_t title = IUI_TEXT(
                            "Why We Built a UI Framework in Plain C11",
                            &(iui_text_t){ .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                        iui_a11y_set_role(ctx, title, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, title, 1u);

                        IUI_TEXT(
                            "If you want to build a fast desktop application today, you usually choose between three compromises. "
                            "You can ship a full browser engine inside Electron to get Flexbox, CSS Grid, and pleasant reactivity — "
                            "paying hundreds of megabytes of RAM for a small utility. You can reach for Qt and C++, inheriting custom "
                            "preprocessors, templating languages, and pointer-heavy widget trees where closing a panel at the wrong moment "
                            "leaves a dangling callback behind. Or you can adopt a modern Rust GPU framework like GPUI — which proved "
                            "native GPU-first UI beats browser runtimes — at the cost of a Rust-only ecosystem, heavier compile times, "
                            "and Entity/Context handle plumbing.",
                            &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });

                        IUI_TEXT(
                            "Ignite UI exists to test a simpler hypothesis: that modern fine-grained reactivity, clean layout, "
                            "hardware-accelerated rendering, and automated layout verification belong together in a small, portable C11 library "
                            "with no virtual machine and no build-time code generator.",
                            &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                    }

                    /* ── 2. INTERACTIVE ARCHITECTURE PIPELINE DIAGRAM ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "How an Update Reaches the Screen",
                        .subtitle = "Toggle between a paint-only change (like color, opacity, or scroll) and a layout-affecting change (like inserting a row or resizing text).",
                        .elev     = IUI_ELEV_2,
                        .gap      = iui_rem(0.85f),
                    }) {
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = (bp <= IUI_BP_SM) ? k_pipe_modes_sm : k_pipe_modes, .count = 2u,
                            .active = app->man_pipe_mode,
                            .a11y_label = "Pipeline update mode",
                        });

                        iui_node_t bypass_vec = IUI_NODE_NULL;
                        iui_node_t bypass_txt = IUI_NODE_NULL;
                        iui_node_t stage_cards[5] = {
                            IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL
                        };
                        iui_node_t stage3_sub = IUI_NODE_NULL;

                        /* Bypass status label + clean stroke-only curved bypass arc on desktop */
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.20f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                            bypass_txt = IUI_TEXT("Skip layout -> paint only (0 layout passes)", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                            });
                            if (!compact) {
                                bypass_vec = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, iui_builder_parent(ctx), bypass_vec);
                                iui_layout_in_t vli = iui_layout_in_default();
                                vli.width  = iui_pct(100.0f);
                                vli.height = iui_rem(2.6f);
                                iui_node_set_layout(ctx, bypass_vec, &vli);
                            }
                        }

                        static const char *const k_stage_titles[5] = {
                            "1. Input", "2. Signal Graph", "3. Dirty Layout", "4. Render Plan", "5. GPU Frame"
                        };
                        static const char *const k_stage_subs[5] = {
                            "Hit-test & route",
                            "Notify bound leaves",
                            "Skipped — 0 passes",
                            "Pack GPU stream",
                            "Vulkan / WebGPU",
                        };

                        if (!compact) {
                            /* Unified horizontal pipeline with crisp stroke arrows between real labeled cards */
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                                for (int i = 0; i < 5; i++) {
                                    if (i > 0) {
                                        IUI_ICON(IUI_ICON_ARROW_RIGHT, &(iui_icon_spec_t){
                                            .size_rem = 0.90f, .fg_tok = IUI_TOK_FG_TERTIARY,
                                        });
                                    }
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.60f, 0.55f),
                                                    .gap = iui_rem(0.18f), .w = iui_grow(1.0f), .min_h = iui_rem(4.3f),
                                                    .align_y = IUI_CENTER },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                    .border_tok = IUI_TOK_BORDER_STRONG,
                                                    .border_w = 1.0f, .radius_rem = 0.50f },
                                    }) {
                                        stage_cards[i] = iui_builder_parent(ctx);
                                        IUI_TEXT(k_stage_titles[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        iui_node_t sub = IUI_TEXT(k_stage_subs[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                        });
                                        if (i == 2) stage3_sub = sub;
                                    }
                                }
                            }
                        } else {
                            /* Clean stacked grid on narrow windows so labels never crowd */
                            IUI_GRID(&(iui_grid_t){
                                .cols = (bp <= IUI_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(11rem, 1fr))",
                                .gap  = iui_rem(0.50f),
                            }) {
                                for (int i = 0; i < 5; i++) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.75f, 0.60f),
                                                    .gap = iui_rem(0.15f), .w = iui_pct(100.0f) },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                    .border_tok = IUI_TOK_BORDER_STRONG,
                                                    .border_w = 1.0f, .radius_rem = 0.50f },
                                    }) {
                                        stage_cards[i] = iui_builder_parent(ctx);
                                        IUI_TEXT(k_stage_titles[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                        });
                                        iui_node_t sub = IUI_TEXT(k_stage_subs[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                        });
                                        if (i == 2) stage3_sub = sub;
                                    }
                                }
                            }
                        }

                        {
                            iui_alloc_t a = iui_alloc_default();
                            manifesto_pipe_rt_t *rt = (manifesto_pipe_rt_t *)iui_mem_calloc(&a, 1u, sizeof(manifesto_pipe_rt_t));
                            if (rt) {
                                rt->app        = app;
                                rt->bypass_vec = bypass_vec;
                                rt->bypass_txt = bypass_txt;
                                rt->stage3_sub = stage3_sub;
                                for (int i = 0; i < 5; i++) rt->stage_cards[i] = stage_cards[i];
                                iui_on_cleanup(ctx, manifesto_pipe_free, rt);
                                iui_effect_create(ctx, manifesto_pipe_sync, rt);
                            }
                        }
                    }

                    /* ── 3. CORE ENGINEERING ESSAY ── */
                    static const char *const k_ch_title[5] = {
                        "1. Fine-grained signals fit flat C memory naturally",
                        "2. Why C11 instead of Rust and GPUI?",
                        "3. Plain .c files beat custom UI languages",
                        "4. Built-in layout and contrast checks help humans and agents alike",
                        "5. Honest status at v0.1.0"
                    };
                    static const char *const k_ch_body[5] = {
                        "SolidJS proved that you do not need to re-run component trees on every keystroke if you mount views once and connect reactive signals straight to the leaves that depend on them. In C11, that model gets even cleaner: every node, signal, and scope lives in a flat array addressed by a 32-bit generational handle. When a view closes, its scope frees all child nodes, listeners, timers, and allocations in one sweep — so stale callbacks cannot crash a live window.",
                        "GPUI and Zed proved that a native GPU-first UI can match browser ergonomics while running far faster than Electron, and GPUI is clearly ahead of Ignite UI today on cross-platform maturity across macOS, Windows, and Linux. Ignite UI makes a different bet in plain ISO C11 for three reasons: first, a direct C ABI with a tiny footprint (76 KB core in freestanding WebAssembly) embeds into C, C++, Zig, Rust, or browser targets without FFI wrappers or multi-megabyte binaries, and compiles in milliseconds for ~0.5 ms shared-library hot-reloading. Second, UI graphs are full of cross-references between focus, signals, overlays, and observers; 32-bit generational handles with scope-owned cleanup keep invalidation safe without Entity<T>/Context<T> borrow-checker plumbing. Third, leaf signals update colors, sliders, opacity, and themes with 0 layout passes instead of re-running view-level render closures on notify().",
                        "Every custom UI language or template preprocessor creates friction: extra build steps, opaque error messages, and another syntax for both engineers and coding agents to misread. Ignite UI keeps everything in plain ISO C11 using designated initializers and a handful of small macros. The compiler checks every field name and type in milliseconds, and the exact same source file builds with gcc, clang, static musl, or freestanding WebAssembly.",
                        "Visual bugs rarely crash a program — clipped labels, overlapping siblings, tiny click targets, and muddy low-contrast text usually slip straight into production unless someone inspects every screen size by hand. Because Ignite UI owns its layout solver and color tokens, the runtime itself can audit any live window in under a millisecond and report exact coordinates and contrast ratios as JSON. That gives both human reviewers and automated coding agents a deterministic feedback loop.",
                        "v0.1.0 is genuinely usable today on Linux (Wayland + Vulkan) and in the browser (WebGPU with WebGL2 fallback), including 35 components, a growable text editor, and 10 command-line tools. Native macOS and Windows backends, richer image decoders, full screen-reader bridges, and a long-term frozen C ABI are still ahead of us — and the backend vtable is designed so those can land without rewriting core."
                    };
                    for (int i = 0; i < 5; i++) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                            iui_node_t ch = IUI_TEXT(k_ch_title[i], &(iui_text_t){
                                .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                            iui_a11y_set_role(ctx, ch, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, ch, 2u);
                            IUI_TEXT(k_ch_body[i], &(iui_text_t){
                                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true,
                            });
                        }
                    }

                    /* ── 4. LIVE INTERACTIVE SELF-AUDIT DEMO (Vulkan + WASM!) ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Run the Built-In Auditor on This Window",
                        .subtitle = "Runs iui_audit_window() right now on the live page you are reading — checking overflow, clipped text, overlapping siblings, hit-target sizes, and contrast.",
                        .elev     = IUI_ELEV_2,
                        .gap      = iui_rem(0.85f),
                    }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true }) {
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Run Live Audit",
                                .a11y_label = "Run Live WCAG & Overflow Audit",
                                .icon = IUI_ICON_CHECK, .variant = IUI_BTN_SOLID,
                                .on_click = manifesto_on_run_audit, .ud = app,
                            });
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Copy Audit JSON", .a11y_label = "Copy live audit JSON",
                                .icon = IUI_ICON_COPY, .variant = IUI_BTN_SURFACE,
                                .on_click = manifesto_on_copy_json, .ud = app,
                            });
                        }

                        IUI_TEXT_BIND(app->man_audit_summary,
                                      &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true });

                        IUI_GRID(&(iui_grid_t){
                            .cols = (bp <= IUI_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(14.5rem, 1fr))",
                            .gap  = iui_rem(0.55f),
                        }) {
                            const iui_sig_t k_sigs[6] = {
                                app->man_audit_nodes,
                                app->man_audit_overflows,
                                app->man_audit_text_ov,
                                app->man_audit_overlaps,
                                app->man_audit_contrast,
                                app->man_audit_targets,
                            };
                            static const char *const k_lbls[6] = {
                                "Nodes Checked",
                                "Overflow Issues",
                                "Clipped Text",
                                "Overlapping Siblings",
                                "Contrast Failures",
                                "Small Hit Targets",
                            };
                            for (int m = 0; m < 6; m++) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.75f, 0.55f),
                                                .gap = iui_rem(0.15f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.50f },
                                }) {
                                    IUI_TEXT_BIND(k_sigs[m], &(iui_text_t){
                                        .role = IUI_TYPE_H2,
                                        .fg_tok = (m == 0) ? IUI_TOK_ACCENT_FG : IUI_TOK_SUCCESS_FG,
                                    });
                                    IUI_TEXT(k_lbls[m], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                }
                            }
                        }

                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                        .pad = iui_pad_xy_rem(0.85f, 0.65f), .gap = iui_rem(0.25f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.50f },
                        }) {
                            IUI_TEXT("LIVE AUDIT JSON", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                            iui_node_t jsc = iui_build_box(ctx, &(iui_box_t){
                                .layout = { .w = iui_pct(100.0f), .pad = iui_pad_trbl_rem(0.0f, 0.0f, 0.75f, 0.0f) },
                            });
                            iui_layout_in_t jli = *iui_node_get_layout(ctx, jsc);
                            jli.scroll_x = true;
                            jli.clip_overflow = true;
                            iui_node_set_layout(ctx, jsc, &jli);
                            IUI_INTO(jsc) {
                                IUI_TEXT_BIND(app->man_audit_json,
                                              &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY,
                                                             .monospace = true, .selectable = true });
                            }
                        }
                    }

                    /* ── 5. COPYABLE CODE EXAMPLE ── */
                    site_build_code_card(ctx, app, "manifesto/verify_window.c",
                        "/* Audit any live window in plain C11 (native Vulkan or WebAssembly) */\n"
                        "static bool verify_ui_frame(iui_ctx_t *ctx, iui_win_t win) {\n"
                        "    iui_layout_solve(ctx, win);\n"
                        "    iui_audit_report_t rep;\n"
                        "    iui_audit_report_init(&rep, iui_alloc_default());\n"
                        "    bool clean = iui_audit_window(ctx, win, &rep);\n"
                        "    /* Checks overflow, clipped text, overlapping siblings,\n"
                        "       WCAG contrast ratios, and minimum hit-target sizes */\n"
                        "    iui_audit_report_free(&rep);\n"
                        "    return clean;\n"
                        "}");

                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.60f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Components" : "Explore Component Wiki",
                            .a11y_label = "Explore Component Wiki",
                            .icon = IUI_ICON_LAYERS,
                            .variant = IUI_BTN_SOLID, .on_click = manifesto_on_go_comp, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Docs Wiki" : "Read Documentation",
                            .a11y_label = "Read Documentation Wiki",
                            .icon = IUI_ICON_ARROW_RIGHT,
                            .variant = IUI_BTN_TINTED, .on_click = manifesto_on_go_docs, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = compact ? "Benchmarks" : "Measured Benchmarks",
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
