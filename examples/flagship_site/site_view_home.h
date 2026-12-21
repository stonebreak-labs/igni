#ifndef IGNITE_FLAGSHIP_SITE_VIEW_HOME_H
#define IGNITE_FLAGSHIP_SITE_VIEW_HOME_H

#include "site_state.h"

/* ==================== Section 1: Flagship Landing Page (#/) ==================== */

typedef struct {
    iui_node_t stage;
    iui_node_t vec_grid;
    iui_node_t vec_accent;
    iui_node_t vec_chroma;
    iui_node_t glass;
} home_glass_demo_rt_t;

static void home_glass_demo_sync(iui_ctx_t *ctx, void *ud) {
    home_glass_demo_rt_t *rt = (home_glass_demo_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt) return;
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    /* 1. Crisp diagonal grid + horizontal reference bars behind the frosted glass */
    if (iui_node_is_alive(ctx, rt->vec_grid)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        for (int s = -2; s <= 10; s++) {
            float x0 = (float)s * 36.0f;
            iui_path_move_to(&p, x0, 180.0f);
            iui_path_line_to(&p, x0 + 100.0f, 0.0f);
        }
        iui_path_move_to(&p, 0.0f, 54.0f);  iui_path_line_to(&p, 360.0f, 54.0f);
        iui_path_move_to(&p, 0.0f, 126.0f); iui_path_line_to(&p, 360.0f, 126.0f);
        iui_node_set_vector(ctx, rt->vec_grid, p.cmds, p.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.24f : 0.20f), 1.6f);
        iui_node_set_vector_viewbox(ctx, rt->vec_grid, 360.0f, 180.0f);
        iui_path_free(&p);
    }

    /* 2. Bold accent orb, diamond, and vertical pill crossing directly behind the glass card */
    if (iui_node_is_alive(ctx, rt->vec_accent)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        iui_path_circle(&p, 82.0f, 84.0f, 44.0f);
        iui_path_move_to(&p, 182.0f, 22.0f);
        iui_path_line_to(&p, 232.0f, 90.0f);
        iui_path_line_to(&p, 182.0f, 158.0f);
        iui_path_line_to(&p, 132.0f, 90.0f);
        iui_path_close(&p);
        iui_path_rounded_rect(&p, 256.0f, 14.0f, 18.0f, 152.0f, 9.0f);
        iui_node_set_vector(ctx, rt->vec_accent, p.cmds, p.count,
                            iui_rgba_a(th->accent, th->is_dark ? 0.88f : 0.72f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.60f : 0.38f), 2.0f);
        iui_node_set_vector_viewbox(ctx, rt->vec_accent, 360.0f, 180.0f);
        iui_path_free(&p);
    }

    /* 3. Contrasting emerald & amber shapes straddling the glass perimeter */
    if (iui_node_is_alive(ctx, rt->vec_chroma)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        iui_path_circle(&p, 294.0f, 102.0f, 38.0f);
        iui_path_rounded_rect(&p, 38.0f, 114.0f, 128.0f, 18.0f, 9.0f);
        iui_path_circle(&p, 38.0f, 36.0f, 16.0f);
        iui_path_rounded_rect(&p, 294.0f, 20.0f, 46.0f, 30.0f, 8.0f);
        iui_node_set_vector(ctx, rt->vec_chroma, p.cmds, p.count,
                            iui_rgba_a(th->green, th->is_dark ? 0.84f : 0.68f),
                            iui_rgba_a(th->amber, th->is_dark ? 0.92f : 0.80f), 2.2f);
        iui_node_set_vector_viewbox(ctx, rt->vec_chroma, 360.0f, 180.0f);
        iui_path_free(&p);
    }

    if (iui_node_is_alive(ctx, rt->stage)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->stage);
        st.bg_kind         = IUI_BG_RADIAL_GRAD;
        st.grad_angle_deg  = 135.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (iui_grad_stop_t){
            iui_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.66f : 0.32f), 0.0f
        };
        st.grad_stops[1]   = (iui_grad_stop_t){
            iui_rgba_mix(th->bg_card, th->purple, th->is_dark ? 0.40f : 0.18f), 0.56f
        };
        st.grad_stops[2]   = (iui_grad_stop_t){
            iui_rgba_mix(tok->surface_base, th->bg_card, th->is_dark ? 0.35f : 0.72f), 1.0f
        };
        iui_node_set_style(ctx, rt->stage, &st);
    }
    if (iui_node_is_alive(ctx, rt->glass)) {
        iui_style_t cs = *iui_node_get_style(ctx, rt->glass);
        cs.bg_kind          = IUI_BG_SOLID;
        cs.bg_tok           = IUI_TOK_NONE;
        cs.bg_color         = iui_rgba_a(tok->surface_base, th->is_dark ? 0.56f : 0.62f);
        cs.border_tok       = IUI_TOK_NONE;
        cs.border_color     = iui_rgba_a(tok->fg_primary, th->is_dark ? 0.26f : 0.20f);
        cs.border_w         = 1.25f;
        cs.elev             = IUI_ELEV_3;
        cs.backdrop_blur_px = 20.0f;
        iui_node_set_style(ctx, rt->glass, &cs);
    }
}

static void home_compute_meta(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float   rad  = iui_sig_get_f32(ctx, app->home_radius);
    float   op   = iui_sig_get_f32(ctx, app->home_opacity);
    int32_t elev = iui_sig_get_i32(ctx, app->home_elev);
    bool    acc  = iui_sig_get_bool(ctx, app->home_accent);
    static const char *const k_elev_names[3] = { "Flat", "Raised", "Floating" };
    const char *ename = (elev >= 0 && elev < 3) ? k_elev_names[elev] : "Floating";
    iui_str_fmt(out, "Radius %.0fpx  -  Opacity %d%%  -  %s",
                (double)rad, (int)(op * 100.0f + 0.5f), ename);
    (void)acc;
}

static void home_compute_proof(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ops = iui_sig_get_i32(ctx, app->home_paint_ops);
    uint64_t lp = iui_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (ops > 0 && lp >= app->home_layout_base) ? (lp - app->home_layout_base) : 0u;
    iui_str_fmt(out, "%d property %s  |  %llu layout %s  |  Only the preview card repainted",
                (int)ops, (ops == 1) ? "write" : "writes",
                (unsigned long long)delta, (delta == 1u) ? "pass" : "passes");
}

static void home_on_reset(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool will_sync = (fabsf(iui_sig_get_f32(ev->ctx, app->home_radius) - 12.0f) > 1e-4f) ||
                     (fabsf(iui_sig_get_f32(ev->ctx, app->home_opacity) - 1.0f) > 1e-4f) ||
                     (iui_sig_get_i32(ev->ctx, app->home_elev) != 2) ||
                     (!iui_sig_get_bool(ev->ctx, app->home_accent));
    app->home_resetting   = will_sync;
    app->home_layout_base = iui_layout_stats(ev->ctx).layout_pass_count;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->home_radius, 12.0f);
        iui_sig_set_f32(ev->ctx, app->home_opacity, 1.0f);
        iui_sig_set_i32(ev->ctx, app->home_elev, 2);
        iui_sig_set_bool(ev->ctx, app->home_accent, true);
        iui_sig_set_i32(ev->ctx, app->home_paint_ops, 0);
    }
}

static void home_on_go_comp(iui_ev_t *ev, void *ud)      { (void)ev; site_navigate_comp((site_app_t *)ud, 0); }
static void home_on_go_examples(iui_ev_t *ev, void *ud)  { (void)ev; site_navigate_example((site_app_t *)ud, 0); }
static void home_on_go_docs(iui_ev_t *ev, void *ud)      { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, 0); }
static void home_on_go_studio(iui_ev_t *ev, void *ud)    { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void home_on_go_manifesto(iui_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }

typedef struct {
    site_app_t *app;
    int32_t     ex_idx;
} home_ex_link_ud_t;

static void home_on_open_ex(iui_ev_t *ev, void *ud) {
    (void)ev;
    home_ex_link_ud_t *lu = (home_ex_link_ud_t *)ud;
    if (!lu || !lu->app) return;
    site_navigate_example(lu->app, lu->ex_idx);
}

static void home_on_open_ex_key(iui_ev_t *ev, void *ud) {
    home_ex_link_ud_t *lu = (home_ex_link_ud_t *)ud;
    if (!lu || !lu->app) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        site_navigate_example(lu->app, lu->ex_idx);
        ev->prevent_default = true;
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  preview_card;
    iui_node_t  preview_dot;
    iui_node_t  preview_meta_node;
    iui_sig_t   badge_tone_sig;
    bool        initialized;
    float       last_rad;
    float       last_op;
    int32_t     last_elev;
    bool        last_acc;
} home_preview_rt_t;

static void home_preview_free(void *ud) {
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, ud);
}

static void home_preview_sync(iui_ctx_t *ctx, void *ud) {
    home_preview_rt_t *rt = (home_preview_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    float   rad  = iui_sig_get_f32(ctx, rt->app->home_radius);
    float   op   = iui_sig_get_f32(ctx, rt->app->home_opacity);
    int32_t elev = iui_sig_get_i32(ctx, rt->app->home_elev);
    bool    acc  = iui_sig_get_bool(ctx, rt->app->home_accent);

    if (!rt->initialized) {
        rt->initialized = true;
        rt->last_rad    = rad;
        rt->last_op     = op;
        rt->last_elev   = elev;
        rt->last_acc    = acc;
    } else {
        bool changed = (fabsf(rad - rt->last_rad) > 1e-4f) ||
                       (fabsf(op - rt->last_op) > 1e-4f) ||
                       (elev != rt->last_elev) || (acc != rt->last_acc);
        rt->last_rad  = rad;
        rt->last_op   = op;
        rt->last_elev = elev;
        rt->last_acc  = acc;
        if (rt->app->home_resetting) {
            rt->app->home_resetting   = false;
            rt->app->home_layout_base = iui_layout_stats(ctx).layout_pass_count;
        } else if (changed) {
            IUI_UNTRACK(ctx) {
                int32_t cur_ops = iui_sig_get_i32(ctx, rt->app->home_paint_ops);
                if (cur_ops == 0) {
                    rt->app->home_layout_base = iui_layout_stats(ctx).layout_pass_count;
                }
                iui_sig_set_i32(ctx, rt->app->home_paint_ops, cur_ops + 1);
            }
        }
    }

    if (!iui_node_is_alive(ctx, rt->preview_card)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;

    iui_style_t st = *iui_node_get_style(ctx, rt->preview_card);
    st.radius     = iui_radii_all(rad);
    st.opacity    = iui_clampf(op, 0.35f, 1.0f);
    st.elev       = (elev <= 0) ? IUI_ELEV_0 : ((elev == 1) ? IUI_ELEV_1 : IUI_ELEV_3);
    st.bg_kind    = IUI_BG_SOLID;
    st.bg_tok     = IUI_TOK_NONE;
    st.bg_color   = acc ? iui_rgba_mix(tok->surface_card, tok->accent, tok->is_dark ? 0.14f : 0.08f)
                        : tok->surface_card;
    st.border_tok = acc ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE;
    st.border_w   = acc ? 2.0f : 1.0f;
    /* Pure paint-only mutation on the preview card: 0 layout passes! */
    iui_node_set_style(ctx, rt->preview_card, &st);

    if (iui_node_is_alive(ctx, rt->preview_dot)) {
        iui_node_set_bg_tok(ctx, rt->preview_dot, acc ? IUI_TOK_ACCENT : IUI_TOK_FG_TERTIARY);
    }
    if (iui_node_is_alive(ctx, rt->preview_meta_node)) {
        iui_node_set_fg_tok(ctx, rt->preview_meta_node, acc ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_SECONDARY);
    }
    if (!iui_sig_is_null(rt->badge_tone_sig)) {
        IUI_UNTRACK(ctx) {
            iui_sig_set_i32(ctx, rt->badge_tone_sig,
                            (int32_t)(acc ? IUI_TONE_ACCENT : IUI_TONE_MUTED));
        }
    }
}

/* ── Clean, Spacious 3-Column Interactive Peer Comparison Table ── */

static void home_mount_peer_table(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t peer = iui_sig_get_i32(ctx, app->home_peer_idx);
    if (peer < 0 || peer > 3) peer = 0;

    static const char *const k_peer_names[4] = { "GPUI", "Qt 6", "React", "SolidJS" };
    static const char *const k_rows_gpui[6 * 3] = {
        "Language & footprint",
        "Pure ISO C11, 313 KB native Linux hello (637 KB full site), 203 KB browser WASM",
        "Rust native binary (~15-25+ MB stripped release binary)",

        "How updates work",
        "Mount-once nodes with fine-grained signals; paint updates skip layout",
        "Entity observers and immediate-style element trees per frame",

        "Layout & styling",
        "Built-in Flexbox, Flex-Wrap, and CSS Grid sized in rem",
        "Taffy Flexbox and Grid with Tailwind-style builder chains",

        "Where it runs today",
        "Linux (Wayland + Vulkan) and browser WebAssembly (WebGPU / WebGL2)",
        "macOS, Linux, and Windows native GPU backends",

        "Testing & accessibility",
        "Built-in layout overflow and WCAG contrast auditor plus 10 C11 CLIs",
        "Cargo test harness with platform accessibility bridges",

        "Where GPUI is ahead",
        "v0.1.0 is Linux + WASM only so far; macOS and Windows come next",
        "Ships on macOS and Windows today with Rust's type system and Zed battle-testing",
    };
    static const char *const k_rows_qt[6 * 3] = {
        "Language & footprint",
        "Pure ISO C11, 313 KB native Linux hello, 203 KB browser WASM, no code generator",
        "C++ with moc preprocessor and QML JavaScript engine (25+ MB runtime)",

        "How updates work",
        "Fine-grained signals wired directly to leaf properties in flat arrays",
        "QObject signals/slots and QML property bindings on heap objects",

        "Layout & styling",
        "Owned Flexbox, Flex-Wrap, and CSS Grid with 4 WCAG-checked palettes",
        "QLayout and Qt Quick anchors, styling via QSS or custom QML themes",

        "Where it runs today",
        "Linux (Wayland + Vulkan) and browser WebAssembly from one .c file",
        "Desktop (Linux, macOS, Windows), mobile (iOS, Android), and embedded",

        "Testing & accessibility",
        "Runtime geometric overflow, overlap, and contrast checks built into core",
        "QTest, Squish, and mature OS screen-reader integrations",

        "Where Qt 6 is ahead",
        "Early v0.1.0 focused on lean desktop tools and small web builds",
        "Decades of widgets, mobile platforms, internationalization, and multimedia",
    };
    static const char *const k_rows_react[6 * 3] = {
        "Language & footprint",
        "Pure ISO C11 compiling to 313 KB native Linux or 203 KB browser WASM",
        "JavaScript / TypeScript running inside a browser or Electron (~150 MB)",

        "How updates work",
        "Components mount once; signals update only the changed leaf node",
        "Component functions re-run on state change and reconcile a Virtual DOM",

        "Layout & styling",
        "Owned Flexbox and CSS Grid in C with single-pass GPU shadows and blur",
        "Full browser CSS engine, DOM layout, and external CSS toolchains",

        "Where it runs today",
        "Native Linux Wayland + Vulkan and browser WebAssembly",
        "Every web browser, plus mobile via React Native and desktop via Electron",

        "Testing & accessibility",
        "Zero-Python native CLIs verify layout, contrast, and pixel roundtrips",
        "Playwright, Jest, and axe-core through Node and browser automation",

        "Where React is ahead",
        "Focused on native-speed apps and self-contained tools in C",
        "Massive ecosystem, server rendering, rich web APIs, and instant hiring pool",
    };
    static const char *const k_rows_solid[6 * 3] = {
        "Language & footprint",
        "Pure ISO C11 with zero external runtime; compiles native and WASM",
        "JavaScript / TypeScript (~7 KB runtime) running on the browser DOM",

        "How updates work",
        "Same SolidJS mental model: mount once, track signals, flush without glitches",
        "Fine-grained signals, memos, and effects updating real DOM nodes directly",

        "Layout & styling",
        "Owned C Flexbox/Grid plus custom Vulkan / WebGPU shaders and 2D vectors",
        "Browser CSS layout, HTML elements, and standard web styling",

        "Where it runs today",
        "Native Linux desktop (0% idle CPU) and browser WebAssembly",
        "All web browsers, plus server rendering through SolidStart",

        "Testing & accessibility",
        "Built-in geometric overflow, sibling overlap, and WCAG contrast checks",
        "Native browser accessibility tree plus Playwright / Vitest",

        "Where SolidJS is ahead",
        "Trades the browser DOM for native GPU rendering and tiny C binaries",
        "Direct HTML/CSS/ARIA compatibility, JSX ergonomics, and zero WASM boundary",
    };

    const char *const *cells = k_rows_gpui;
    if (peer == 1) cells = k_rows_qt;
    else if (peer == 2) cells = k_rows_react;
    else if (peer == 3) cells = k_rows_solid;

    iui_table_col_t cols[3] = {
        { "Area",               0.90f, false },
        { "Ignite UI v0.1.0",   1.45f, false },
        { k_peer_names[peer],   1.45f, false },
    };

    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    bool narrow = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_SM);

    IUI_MOUNT(ctx, parent) {
        if (narrow) {
            /* Stacked comparison cards on mobile (< 34rem): zero horizontal clipping or dead gap */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.55f), .w = iui_pct(100.0f) }) {
                for (uint32_t r = 0u; r < 6u; r++) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.35f),
                                    .pad = iui_pad_xy_rem(0.75f, 0.60f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.50f },
                    }) {
                        IUI_TEXT(cells[r * 3u + 0u], &(iui_text_t){
                            .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT("Ignite UI v0.1.0", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                            });
                            IUI_TEXT(cells[r * 3u + 1u], &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                        }
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT(k_peer_names[peer], &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                            });
                            IUI_TEXT(cells[r * 3u + 2u], &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                            });
                        }
                    }
                }
            }
        } else {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true },
            }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_pct(100.0f), .min_w = iui_rem(28.0f) },
                }) {
                    IUI_TABLE(&(iui_table_t){
                        .cols       = cols,
                        .col_count  = 3u,
                        .cells      = cells,
                        .row_count  = 6u,
                        .a11y_label = "Framework comparison table",
                    });
                }
            }
        }
    }
}

static void home_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base = iui_layout_stats(ctx).layout_pass_count;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    iui_bp_t bp = iui_breakpoint(iui_ctx_tokens(ctx), win_w);
    bool compact = (bp <= IUI_BP_SM);

    static const char *const k_elev_opts[3] = { "Flat", "Raised", "Floating" };
    static const char *const k_peer_opts[4] = { "vs. GPUI", "vs. Qt 6", "vs. React", "vs. SolidJS" };

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(0.55f, 0.95f, 1.5f, 0.35f)
                           : iui_pad_trbl_rem(1.35f, 1.15f, 2.5f, 1.15f),
        }) {
            /* Centered editorial canvas (capped at 68rem on wide monitors) */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(compact ? 1.25f : 2.1f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(compact ? 1.25f : 2.1f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(68.0f) },
                }) {
                    /* ── 1. CALM HERO STAGE ── */
                    iui_node_t hero_stage = IUI_NODE_NULL;
                    iui_node_t hero_glass = IUI_NODE_NULL;
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                    .pad = iui_pad_rem(compact ? 0.25f : 1.10f), .align_x = IUI_CENTER },
                        .style  = { .radius_rem = 1.0f, .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
                        .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Hero",
                    }) {
                        hero_stage = iui_builder_parent(ctx);
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                        .pad = compact ? iui_pad_xy_rem(0.65f, 0.85f)
                                                       : iui_pad_xy_rem(1.85f, 1.75f),
                                        .gap = iui_rem(compact ? 0.75f : 0.95f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.80f, .elev = IUI_ELEV_3,
                                        .backdrop_blur = 20.0f },
                        }) {
                            hero_glass = iui_builder_parent(ctx);
                            IUI_TEXT("STONEBREAK LABS  -  v0.1.0  -  PURE C11",
                                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });

                            iui_node_t h_title = IUI_TEXT(
                                "Fast native desktop and web UIs, written in plain C.",
                                &(iui_text_t){ .role = compact ? IUI_TYPE_H1 : IUI_TYPE_DISPLAY,
                                               .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                            iui_a11y_set_role(ctx, h_title, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, h_title, 1u);

                            IUI_TEXT(
                                "Ignite UI is a retained UI library written in standard C11 with no runtime virtual machine, "
                                "no templating language, and no external code generator. You build a view once, wire controls "
                                "to fine-grained signals, and compile the exact same .c file to native Linux (Wayland + Vulkan) "
                                "or browser WebAssembly.",
                                &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });

                            /* Primary CTAs */
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true, .align_y = IUI_CENTER }) {
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Component Wiki", .icon = IUI_ICON_LAYERS,
                                    .variant = IUI_BTN_SOLID, .on_click = home_on_go_comp, .ud = app,
                                });
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Docs & CLI", .a11y_label = "Read documentation and CLI reference",
                                    .icon = IUI_ICON_ARROW_RIGHT,
                                    .variant = IUI_BTN_TINTED, .on_click = home_on_go_docs, .ud = app,
                                });
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Live C11 Studio", .a11y_label = "Open live in-browser and native C11 Compiler Studio",
                                    .icon = IUI_ICON_TERMINAL,
                                    .variant = IUI_BTN_SURFACE, .on_click = home_on_go_studio, .ud = app,
                                });
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Why C11?", .a11y_label = "Read engineering manifesto",
                                    .variant = IUI_BTN_GHOST, .on_click = home_on_go_manifesto, .ud = app,
                                });
                            }
                        }
                    }
                    site_bind_glass_stage(ctx, hero_stage, hero_glass, 32.0f, false);

                    /* ── 2. LIVE REACTIVE CARD PLAYGROUND ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Try Fine-Grained Updates Live",
                        .subtitle = "Adjust corners, opacity, shadow elevation, or accent highlight. Visual property changes skip layout and repaint only the preview card.",
                        .elev     = IUI_ELEV_2,
                        .gap      = iui_rem(1.0f),
                    }) {
                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(17.5rem, 1fr))",
                            .gap  = iui_rem(1.15f),
                        }) {
                            /* Left: Live Preview Stage */
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                                iui_node_t preview_card = IUI_NODE_NULL;
                                iui_node_t preview_dot  = IUI_NODE_NULL;
                                iui_node_t preview_meta_node = IUI_NODE_NULL;
                                iui_sig_t  badge_tone_sig = iui_sig_i32(ctx, (int32_t)IUI_TONE_ACCENT);

                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                                .pad = iui_pad_rem(compact ? 0.90f : 1.45f),
                                                .w = iui_pct(100.0f), .min_h = iui_rem(13.5f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.70f },
                                }) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.65f),
                                                    .pad = iui_pad_xy_rem(1.15f, 1.0f),
                                                    .w = iui_pct(100.0f), .max_w = iui_rem(24.0f) },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD,
                                                    .border_tok = IUI_TOK_ACCENT,
                                                    .border_w = 2.0f, .radius_rem = 0.75f,
                                                    .elev = IUI_ELEV_3 },
                                    }) {
                                        preview_card = iui_builder_parent(ctx);

                                        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.5f), .wrap = true, .w = iui_pct(100.0f) }) {
                                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER }) {
                                                IUI_BOX(&(iui_box_t){
                                                    .layout = { .w = iui_rem(0.65f), .h = iui_rem(0.65f), .no_shrink = true },
                                                    .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.35f },
                                                }) {
                                                    preview_dot = iui_builder_parent(ctx);
                                                }
                                                IUI_TEXT("Preview Surface", &(iui_text_t){
                                                    .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                                });
                                            }
                                            IUI_BADGE(&(iui_badge_t){ .text = "144 Hz", .tone_sig = badge_tone_sig });
                                        }

                                        IUI_TEXT(
                                            "Mounted once when this page opened. Every slider drag or toggle writes straight to this card's style record.",
                                            &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });

                                        preview_meta_node = IUI_TEXT_BIND(app->home_preview_meta, &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                            .wrap = true, .fixed_box = true,
                                        });
                                    }
                                }

                                {
                                    iui_alloc_t al = iui_alloc_default();
                                    home_preview_rt_t *prt = (home_preview_rt_t *)iui_mem_calloc(&al, 1u, sizeof(home_preview_rt_t));
                                    if (prt) {
                                        prt->app               = app;
                                        prt->preview_card      = preview_card;
                                        prt->preview_dot       = preview_dot;
                                        prt->preview_meta_node = preview_meta_node;
                                        prt->badge_tone_sig    = badge_tone_sig;
                                        iui_on_cleanup(ctx, home_preview_free, prt);
                                        iui_effect_create(ctx, home_preview_sync, prt);
                                    }
                                }
                            }

                            /* Right: Tactile Controls */
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.85f), .w = iui_pct(100.0f) }) {
                                IUI_SLIDER(&(iui_slider_t){
                                    .label = "Corner Radius", .value = app->home_radius,
                                    .min_val = 0.0f, .max_val = 24.0f, .step = 1.0f,
                                });
                                IUI_SLIDER(&(iui_slider_t){
                                    .label = "Opacity", .value = app->home_opacity,
                                    .min_val = 0.35f, .max_val = 1.0f, .step = 0.05f,
                                });
                                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                                    IUI_TEXT("Elevation", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
                                    IUI_SEGMENTED(&(iui_segmented_t){
                                        .labels = k_elev_opts, .count = 3u,
                                        .active = app->home_elev, .a11y_label = "Card elevation",
                                    });
                                }
                                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                                    .label = "Accent Highlight",
                                    .sublabel = "Tint surface and switch border to the active accent color",
                                    .checked = app->home_accent,
                                });
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .wrap = true }) {
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Reset", .a11y_label = "Reset preview card controls",
                                        .variant = IUI_BTN_SURFACE, .on_click = home_on_reset, .ud = app,
                                    });
                                }
                            }
                        }

                        /* Full-width subtle telemetry footer strip (paint-only fixed_box -> 0 layout passes!) */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL,
                                        .pad = iui_pad_xy_rem(0.85f, 0.50f), .w = iui_pct(100.0f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.45f },
                        }) {
                            IUI_TEXT_BIND(app->home_proof_txt, &(iui_text_t){
                                .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_SECONDARY,
                                .wrap = true, .fixed_box = true,
                            });
                        }
                    }

                    /* ── 3. HONEST INTERACTIVE PEER COMPARISON (Clean 3-Column Table) ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "How Ignite UI Compares",
                        .subtitle = "Pick a peer framework to compare language footprint, update model, platform reach, and where each tool is ahead today.",
                        .elev     = IUI_ELEV_1,
                        .gap      = iui_rem(0.85f),
                    }) {
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_peer_opts, .count = 4u,
                            .active = app->home_peer_idx,
                            .a11y_label = "Compare Ignite UI against peer framework",
                        });
                        IUI_REACTIVE_SLOT(app->home_peer_idx, home_mount_peer_table, app);
                    }

                    /* ── 3b. BUILT WITH IGNITE UI — REAL APP SHOWCASE TEASER STRIP ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Built With Ignite UI",
                        .subtitle = "Explore five dense, interactive desktop applications running identically in native Linux and browser WebAssembly.",
                        .elev     = IUI_ELEV_1,
                        .gap      = iui_rem(0.75f),
                    }) {
                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(11.5rem, 1fr))",
                            .gap  = iui_rem(0.65f),
                        }) {
                            static const char *const k_ex_blurb[SITE_EX_COUNT] = {
                                "Waveform scrubber, vector cover art & 3-band EQ",
                                "Interactive vector DAG router & node inspector",
                                "8-core CPU gauges, sparklines & process table",
                                "Split-pane UTF-8 gap-buffer editor & search",
                                "Vector cover grid & slide-in Proton launch drawer",
                            };
                            for (uint32_t ei = 0u; ei < SITE_EX_COUNT; ei++) {
                                const site_ex_page_t *ep = site_get_ex_page(ei);
                                home_ex_link_ud_t *lu = (home_ex_link_ud_t *)iui_scope_alloc(ctx, sizeof(home_ex_link_ud_t));
                                if (!lu) continue;
                                lu->app    = app;
                                lu->ex_idx = (int32_t)ei;

                                char a11y[96];
                                snprintf(a11y, sizeof(a11y), "Launch %s interactive app example", ep->title);

                                iui_node_t tile = iui_build_box(ctx, &(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.32f),
                                                .pad = iui_pad_xy_rem(0.65f, 0.60f), .w = iui_pct(100.0f),
                                                .min_h = iui_rem(5.6f), .cursor = IUI_CURSOR_POINTER },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                .border_tok = IUI_TOK_BORDER_STRONG,
                                                .border_w = 1.0f, .radius_rem = 0.55f },
                                    .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y,
                                });
                                IUI_INTO(tile) {
                                    IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                                          .gap = iui_rem(0.28f), .w = iui_pct(100.0f) }) {
                                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                                            IUI_ICON(ep->icon, &(iui_icon_spec_t){ .size_rem = 0.90f, .fg_tok = IUI_TOK_ACCENT_FG });
                                            IUI_TEXT(ep->title, &(iui_text_t){
                                                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS,
                                            });
                                        }
                                        IUI_ICON(IUI_ICON_ARROW_RIGHT, &(iui_icon_spec_t){ .size_rem = 0.80f, .fg_tok = IUI_TOK_FG_SECONDARY });
                                    }
                                    IUI_TEXT(k_ex_blurb[ei], &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                    });
                                }
                                iui_a11y_set_states(ctx, tile, IUI_A11Y_STATE_FOCUSABLE, true);
                                iui_node_on(ctx, tile, IUI_EV_CLICK,    false, home_on_open_ex,     lu);
                                iui_node_on(ctx, tile, IUI_EV_KEY_DOWN, false, home_on_open_ex_key, lu);
                            }
                        }
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .wrap = true }) {
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Open Examples Showcase", .a11y_label = "Open full real app examples showcase",
                                .icon = IUI_ICON_ARROW_RIGHT, .variant = IUI_BTN_TINTED,
                                .on_click = home_on_go_examples, .ud = app,
                            });
                        }
                    }

                    /* ── 4. THREE CONCRETE CRAFT PILLARS ── */
                    IUI_GRID(&(iui_grid_t){
                        .cols = compact ? "1fr" : "repeat(auto-fit, minmax(18rem, 1fr))",
                        .gap  = iui_rem(0.90f),
                    }) {
                        IUI_CARD(&(iui_card_t){
                            .title = "Frosted Glass & Shadows",
                            .elev  = IUI_ELEV_1,
                            .gap   = iui_rem(0.65f),
                        }) {
                            iui_node_t stg = IUI_NODE_NULL, gls = IUI_NODE_NULL;
                            iui_node_t vgrid = IUI_NODE_NULL, vacc = IUI_NODE_NULL, vchr = IUI_NODE_NULL;
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_pct(100.0f), .min_h = iui_rem(10.5f),
                                            .pad = iui_pad_xy_rem(1.05f, 1.40f),
                                            .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                            .clip_overflow = true },
                                .style  = { .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.65f },
                            }) {
                                stg = iui_builder_parent(ctx);

                                iui_layout_in_t vli = iui_layout_in_default();
                                vli.pos     = IUI_POS_ABSOLUTE;
                                vli.inset_x = iui_px(0.0f);
                                vli.inset_y = iui_px(0.0f);
                                vli.width   = iui_pct(100.0f);
                                vli.height  = iui_pct(100.0f);

                                vgrid = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, stg, vgrid);
                                iui_node_set_layout(ctx, vgrid, &vli);
                                iui_node_set_pointer_events(ctx, vgrid, IUI_PE_NONE);

                                vacc = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, stg, vacc);
                                iui_node_set_layout(ctx, vacc, &vli);
                                iui_node_set_pointer_events(ctx, vacc, IUI_PE_NONE);

                                vchr = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, stg, vchr);
                                iui_node_set_layout(ctx, vchr, &vli);
                                iui_node_set_pointer_events(ctx, vchr, IUI_PE_NONE);

                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .w = iui_pct(86.0f),
                                                .pad = iui_pad_xy_rem(0.95f, 0.72f),
                                                .gap = iui_rem(0.22f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_STRONG,
                                                .border_w = 1.25f, .radius_rem = 0.60f, .elev = IUI_ELEV_3,
                                                .backdrop_blur = 20.0f },
                                }) {
                                    gls = iui_builder_parent(ctx);
                                    IUI_TEXT("Layered Surfaces",
                                             &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                                    IUI_TEXT("Kawase backdrop blur & analytical drop shadows over crisp geometry.",
                                             &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                }
                            }
                            {
                                home_glass_demo_rt_t *grt = (home_glass_demo_rt_t *)iui_scope_calloc(
                                    ctx, 1u, sizeof(home_glass_demo_rt_t));
                                if (grt) {
                                    grt->stage      = stg;
                                    grt->vec_grid   = vgrid;
                                    grt->vec_accent = vacc;
                                    grt->vec_chroma = vchr;
                                    grt->glass      = gls;
                                    iui_effect_create(ctx, home_glass_demo_sync, grt);
                                }
                            }
                            IUI_TEXT(
                                "Single-pass analytical drop shadows and multi-pass Kawase backdrop blur composite in linear light so frosted overlays stay crisp over live scrolling content.",
                                &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }

                        IUI_CARD(&(iui_card_t){
                            .title = "Crisp Text on OLED Displays",
                            .elev  = IUI_ELEV_1,
                            .gap   = iui_rem(0.65f),
                        }) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.90f, 0.75f),
                                            .gap = iui_rem(0.25f), .w = iui_pct(100.0f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                            .border_tok = IUI_TOK_BORDER_SUBTLE,
                                            .border_w = 1.0f, .radius_rem = 0.55f },
                            }) {
                                IUI_TEXT("The quick brown fox jumps over 0123456789.",
                                         &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                                IUI_TEXT("iui_set(ctx, state->opacity, 0.85f);",
                                         &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true, .wrap = true });
                            }
                            IUI_TEXT(
                                "Pure grayscale rendering avoids the red and green fringes subpixel text leaves on modern OLED monitors, while matching stroke weight cleanly across dark and light themes.",
                                &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }

                        IUI_CARD(&(iui_card_t){
                            .title = "Built-In Vector Icons",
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
                            IUI_TEXT(
                                "32 resolution-independent icons drawn straight from C path commands — no icon font files or sprite sheets to bundle.",
                                &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }

                    /* ── 5. DEVELOPER & VERIFICATION CLI TOOLS ── */
                    IUI_CARD(&(iui_card_t){
                        .title    = "Command-Line Tools Built In",
                        .subtitle = "Every scaffold, doc lookup, layout check, and live test runs as a small compiled C binary — no Python scripts or browser plugins required.",
                        .elev     = IUI_ELEV_1,
                        .gap      = iui_rem(0.85f),
                    }) {
                        IUI_GRID(&(iui_grid_t){
                            .cols = "repeat(auto-fit, minmax(22rem, 1fr))",
                            .gap  = iui_rem(0.55f),
                        }) {
                            static const char *const k_cli_cmd[10] = {
                                "ignite-ui-init hello my_app",
                                "ignite-ui-doc show IUI_GRID",
                                "ignite-ui-lint --json src/*.c",
                                "ignite-ui-verify --bin ./app ...",
                                "ignite-ui-audit --bin ./app --json",
                                "ignite-ui-ctl run --bin ./app",
                                "ignite-ui-doctor --check-drift",
                                "ignite-ui-workbench --module mod.so",
                                "ignite-ui-schema --compact",
                                "ignite-ui-learn",
                            };
                            static const char *const k_cli_desc[10] = {
                                "Create a starter hello, dashboard, or editor project",
                                "Read offline API docs and craft guides in <2 ms",
                                "Catch raw pixel constants, hard-coded colors, and OS leaks",
                                "Test every screen across sizes, font scales, and themes",
                                "Check layout, contrast, theme roundtrip, and frame stability",
                                "Drive a running window over a Unix socket and diff PNGs",
                                "Verify your compiler toolchain and catch doc/header drift",
                                "Hot-reload UI modules (.so) as you save in your editor",
                                "Export a JSON catalog of all 36 widgets and audit rules",
                                "Turn failed audits into reusable lint guardrails (ingest / propose)",
                            };
                            for (uint32_t i = 0u; i < 10u; i++) {
                                IUI_SHELL_CMD(&(iui_shell_cmd_t){
                                    .cmd             = k_cli_cmd[i],
                                    .desc            = k_cli_desc[i],
                                    .show_copy_toast = true,
                                });
                            }
                        }

                        site_build_code_card_lang(ctx, app, "Quick Verification Loop",
                            "# Scaffold, build, lint, test across viewports, and audit\n"
                            "ignite-ui-init dashboard my_dash && make -C my_dash\n"
                            "ignite-ui-lint --json my_dash/main.c\n"
                            "ignite-ui-verify --bin ./my_dash/app --view default: \\\n"
                            "  --viewports 310x620,450x540,760x620,1040x700,1280x760 --fonts 12,16,20 --themes dark,light\n"
                            "ignite-ui-audit --bin ./my_dash/app --size 1280x760 --json",
                            "sh");
                    }
                }
            }
        }
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_HOME_H */
