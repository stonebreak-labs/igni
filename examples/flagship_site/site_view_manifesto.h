#ifndef IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H
#define IGNITE_FLAGSHIP_SITE_VIEW_MANIFESTO_H

#include "site_state.h"

/* ==================== Section 2: Agent-Native Manifesto (#/manifesto) ==================== */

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

    /* 5 pipeline nodes + connecting arrows in normalized 604x112 viewBox */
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

/* ── Live Interactive Self-Audit Handler (Works identically in Vulkan & WASM!) ── */
static void manifesto_on_run_audit(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_ctx_t  *ctx = ev->ctx;
    if (!app || !ctx) return;

    /* Ensure layout rects are 100% current before auditing */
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
    bool compact = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_SM);

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(0.75f, 0.95f, 1.5f, 0.45f)
                           : iui_pad_trbl_rem(1.5f, 1.15f, 2.5f, 1.15f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(1.5f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(1.65f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(58.0f) },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Agent-Native Manifesto",
                }) {
                    /* ── 1. HEADER & CORE THESIS ── */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                            IUI_BADGE(&(iui_badge_t){ .text = "MANIFESTO", .tone = IUI_TONE_ACCENT });
                            IUI_BADGE(&(iui_badge_t){ .text = "AGENT-NATIVE", .tone = IUI_TONE_SUCCESS });
                            IUI_BADGE(&(iui_badge_t){ .text = "PURE ISO C11", .tone = IUI_TONE_DEFAULT });
                        }
                        iui_node_t title = IUI_TEXT(
                            "Built for Humans at 144Hz. Built for Coding Agents by Construction.",
                            &(iui_text_t){ .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                        iui_a11y_set_role(ctx, title, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, title, 1u);

                        IUI_TEXT(
                            "Modern UI engineering forces two broken trade-offs: ship a 150 MB Chromium VM to get ergonomic reactivity "
                            "and CSS Grid, or fight pointer-chasing C++ widget trees and fragile DSLs where both humans and autonomous "
                            "coding agents ship silent overflows, broken contrast, and dangling callbacks. Ignite UI v1.0 refuses both.",
                            &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                    }

                    /* ── 2. PULL QUOTE ── */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(1.20f, 0.95f),
                                    .gap = iui_rem(0.40f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_BORDER_STRONG,
                                    .border_w = 1.0f, .radius_rem = 0.65f },
                    }) {
                        IUI_TEXT(
                            "\"Components mount once. Signals mutate leaves with zero layout work. And every overflow, "
                            "contrast failure, or leaked listener is blocked mechanically before a human ever opens a window.\"",
                            &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                        IUI_TEXT("Verified on main: 64 KB core WASM  -  35.5 ns flush  -  756/756 ruthless overflow & WCAG matrix",
                                 &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                    }

                    /* ── 3. LIVE INTERACTIVE SELF-AUDIT DEMO (Vulkan + WASM!) ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Live Self-Verification: Run the Ruthless WCAG & Overflow Auditor Right Now",
                        .subtitle = "Executes iui_audit_window(ctx, win, &rep) live on THIS running window (identical in Vulkan & WASM) and serializes the real JSON report.",
                        .badge    = "Live Auditor",
                        .tone     = IUI_TONE_SUCCESS,
                        .elev     = IUI_ELEV_2,
                        .gap      = iui_rem(0.85f),
                    }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true }) {
                            IUI_BUTTON(&(iui_btn_t){
                                .label = compact ? "Run Live Audit" : "Run Live WCAG & Overflow Audit",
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

                        /* 6 Reactive Live Audit Metric Cards (3x2 balanced grid on desktop) */
                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(14.5rem, 1fr))",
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
                                "Nodes Audited",
                                "Overflow Issues",
                                "Text Overflows",
                                "Sibling Overlaps",
                                "WCAG Contrast Errors",
                                "Hit-Target Failures",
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

                        /* Live Scrollable JSON Preview */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                        .pad = iui_pad_xy_rem(0.85f, 0.65f), .gap = iui_rem(0.25f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.50f },
                        }) {
                            IUI_TEXT("LIVE --audit-json OUTPUT", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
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

                    /* ── 4. CENTERPIECE PILLAR: AGENT-NATIVE & AI SAFETY BY DEFAULT ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Centerpiece Pillar: Agent-Native & AI Safety by Default",
                        .subtitle = "Why existing UI frameworks trip up autonomous coding agents — and how Ignite UI solves every failure mode mechanically.",
                        .badge    = "AI-Era Architecture",
                        .tone     = IUI_TONE_ACCENT,
                        .elev     = IUI_ELEV_2,
                        .gap      = iui_rem(0.85f),
                    }) {
                        IUI_TEXT(
                            "Autonomous coding agents struggle with mainstream UI stacks for four predictable reasons: custom templating DSLs "
                            "invite syntax hallucinations, raw pixel dimensions break silently at narrow viewports or 200% zoom, clipped text "
                            "and overlapping siblings pass build steps unnoticed, and stale event callbacks corrupt memory when routes unmount. "
                            "Ignite UI replaces hopeful prose prompts with deterministic C11 verification gates:",
                            &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });

                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(22rem, 1fr))",
                            .gap  = iui_rem(0.75f),
                        }) {
                            static const char *const k_ag_titles[4] = {
                                "1. Strict C11 + Zero-Allowlist Lint",
                                "2. Scope-Owned Safety by Construction",
                                "3. Ruthless Geometric & WCAG Auditor",
                                "4. Closed-Loop Agent Tooling",
                            };
                            static const char *const k_ag_badges[4] = {
                                "ignite-ui-lint", "Zero UAF", "756/756 Matrix", "Schema + Ctl"
                            };
                            static const char *const k_ag_bodies[4] = {
                                "Zero templating DSLs or codegen to hallucinate. Pure ISO C11 designated initializers compile in milliseconds under -Wall -Wextra -Werror, while ignite-ui-lint mechanically blocks raw pixel magic numbers, unscaled breakpoints, raw color literals, and OS header leaks.",
                                "32-bit generational handles (20-bit slot + 12-bit generation) and scope-owned event listeners (scopes.first_listener[]) cancel every listener before running on_cleanup. An agent literally cannot leak window-root listeners or trigger stale widget use-after-free.",
                                "Built directly into libigniteui_core: --audit-json detects OVERFLOW_X, CHILD_OVERFLOW_X / Y, TEXT_OVERFLOW, SIBLING_OVERLAP, CONTRAST_LOW, HIT_TARGET_SMALL, and A11Y_LABEL_EMPTY across 756 viewport x font x theme permutations in seconds via ignite-ui-verify.",
                                "Complete pure-C11 agent feedback loop: ignite-ui-schema emits exact JSON API schemas, ignite-ui-workbench hot-reloads .so UIs in <1 ms, Ctrl+Shift+I inspects live boxes, and ignite-ui-ctl drives clicks/keys/scrolls with 0.0000% pixel-diff and anti-flicker frame hashes.",
                            };
                            for (int a = 0; a < 4; a++) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.90f), .gap = iui_rem(0.45f), .w = iui_pct(100.0f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.60f },
                                }) {
                                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                                        IUI_TEXT(k_ag_titles[a], &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                                        IUI_BADGE(&(iui_badge_t){ .text = k_ag_badges[a], .tone = (a == 2) ? IUI_TONE_SUCCESS : IUI_TONE_ACCENT });
                                    }
                                    IUI_TEXT(k_ag_bodies[a], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                                }
                            }
                        }
                    }

                    /* ── 5. CUSTOM 2D VECTOR PIPELINE DIAGRAM ── */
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
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(9.5rem, 1fr))",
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
                                    IUI_TEXT(k_stages[i], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                                    IUI_TEXT(k_sub[i],    &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                                }
                            }
                        }
                    }

                    /* ── 6. THREE FOUNDATIONAL SYSTEMS PILLARS ── */
                    static const char *const k_ch_title[3] = {
                        "1. Pure ISO C11, Zero Runtime VM (64 KB Core WASM)",
                        "2. SolidJS-Style Fine-Grained Reactivity Without a DOM",
                        "3. OLED-Native Hardware-First Optical Craft"
                    };
                    static const char *const k_ch_body[3] = {
                        "This entire site — landing page, manifesto, 35-component wiki, searchable docs, benchmarks, and 100k-row Studio IDE — compiles straight from pure ISO C11 (.c and .h files) under gcc, clang, static musl-gcc single-TU unity builds, and freestanding clang --target=wasm32 -nostdlib (64 KB core). Zero external runtime VMs, zero templating syntax, zero Python in any build or test.",
                        "Virtual DOM frameworks re-execute component trees on every keystroke; pointer-based widget toolkits risk dangling callbacks whenever a view unmounts. Ignite UI mounts every component once into flat SoA pools indexed by 32-bit generational handles, tracks signals automatically inside glitch-free memos/effects, and updates paint & scroll at 144Hz with 0 layout passes and 0% idle CPU.",
                        "Subpixel RGB LCD tricks produce ugly red/green color fringing on modern QD-OLED and WOLED monitors. Ignite UI renders pure grayscale 4-phase subpixel-positioned FreeType glyphs with continuous CIE L* luminance calibration — delivering uniform stroke weight across dark and light themes with zero fringing, 4x hardware MSAA vectors, Dual Kawase frosted blur, and 0 MiB idle dGPU VRAM."
                    };
                    for (int i = 0; i < 3; i++) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                            iui_node_t ch = IUI_TEXT(k_ch_title[i], &(iui_text_t){ .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                            iui_a11y_set_role(ctx, ch, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, ch, 2u);
                            IUI_TEXT(k_ch_body[i], &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                        }
                    }

                    /* ── 7. COPYABLE PURE-C11 SNIPPET ── */
                    site_build_code_card(ctx, app, "manifesto/agent_safe_audit.c",
                        "/* Self-verify any live window in pure ISO C11 (Vulkan OR WASM) */\n"
                        "static bool verify_ui_frame(iui_ctx_t *ctx, iui_win_t win) {\n"
                        "    iui_layout_solve(ctx, win);\n"
                        "    iui_audit_report_t rep;\n"
                        "    iui_audit_report_init(&rep, iui_alloc_default());\n"
                        "    bool clean = iui_audit_window(ctx, win, &rep);\n"
                        "    /* Checks OVERFLOW_X, CHILD_OVERFLOW_X/Y, TEXT_OVERFLOW,\n"
                        "       SIBLING_OVERLAP, CONTRAST_LOW & HIT_TARGET_SMALL */\n"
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
                            .label = compact ? "Benchmarks" : "Verified Benchmarks",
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
