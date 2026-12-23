#ifndef IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H
#define IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H

#include "site_state.h"
#include "site_benchmarks_data.h"

/* ==================== Interactive Peer Comparison Table (GPUI / Qt 6 / React / SolidJS) ==================== */

static void site_peer_mount_table(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t peer = ig_sig_get_i32(ctx, app->bench_peer_idx);
    if (peer < 0 || peer > 3) peer = 0;

    static const char *const k_peer_names[4] = { "GPUI (Rust)", "Qt 6 (C++)", "React (JS)", "SolidJS (JS)" };
    static const char *const k_rows_gpui[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_HELLO_LINUX_STR " native Linux hello (" IG_BENCH_SITE_LINUX_STR " full site), " IG_BENCH_HELLO_WASM_RAW_STR " browser WASM",
        "Rust native binary (~15-25+ MB stripped release binary)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines \xE2\x80\x94 readable in a day)",
        "~120k+ lines of Rust inside Zed plus hundreds of Cargo crate dependencies",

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
        "Built-in layout overflow & " IG_BENCH_AUDIT_RULE_COUNT_STR "-rule WCAG auditor plus 1 static igni CLI (" IG_BENCH_TOOL_COUNT_STR " subcommands)",
        "Cargo test harness with platform accessibility bridges",

        "Where GPUI is ahead",
        IGNI_VERSION_TAG " is Linux + WASM only so far; macOS and Windows come next",
        "Ships on macOS and Windows today with Rust's type system and Zed battle-testing",
    };
    static const char *const k_rows_qt[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_HELLO_LINUX_STR " native Linux hello, " IG_BENCH_HELLO_WASM_RAW_STR " browser WASM, no code generator",
        "C++ with moc preprocessor and QML JavaScript engine (25+ MB runtime)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines \xE2\x80\x94 readable in a day)",
        "Millions of lines of C++ across qtbase, qtdeclarative, and platform plugins",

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
        "Runtime overflow, portal containment, inline-span contrast, and focus checks in core",
        "QTest, Squish, and mature OS screen-reader integrations",

        "Where Qt 6 is ahead",
        "Early " IGNI_VERSION_TAG " focused on lean desktop tools and small web builds",
        "Decades of widgets, mobile platforms, internationalization, and multimedia",
    };
    static const char *const k_rows_react[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11 compiling to " IG_BENCH_HELLO_LINUX_STR " native Linux or " IG_BENCH_HELLO_WASM_RAW_STR " browser WASM",
        "JavaScript / TypeScript running inside a browser or Electron (~150 MB)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines \xE2\x80\x94 readable in a day)",
        "~300k+ lines of JS/Flow across React packages plus a multi-million-line browser/Electron runtime",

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
        "Zero-browser, zero-Python igni CLI verifies viewports, fractional DPI, contrast, and roundtrips",
        "Playwright, Jest, and axe-core through Node and browser automation",

        "Where React is ahead",
        "Focused on native-speed apps and self-contained tools in C",
        "Massive ecosystem, server rendering, rich web APIs, and instant hiring pool",
    };
    static const char *const k_rows_solid[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_CORE_WASM_RAW_STR " core WASM (" IG_BENCH_CORE_WASM_BR_STR " Brotli), compiles native & web",
        "JavaScript / TypeScript (~7 KB runtime) running on the browser DOM",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines \xE2\x80\x94 readable in a day)",
        "Small JS core (~15k lines), delegating layout, text, and GPU rendering to the browser engine",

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
        "Built-in overflow, portal containment, sibling overlap, and WCAG contrast checks",
        "Native browser accessibility tree plus Playwright / Vitest",

        "Where SolidJS is ahead",
        "Trades the browser DOM for native GPU rendering and tiny C binaries",
        "Direct HTML/CSS/ARIA compatibility, JSX ergonomics, and zero WASM boundary",
    };

    const char *const *cells = k_rows_gpui;
    if (peer == 1) cells = k_rows_qt;
    else if (peer == 2) cells = k_rows_react;
    else if (peer == 3) cells = k_rows_solid;

    ig_table_col_t cols[3] = {
        { "Capability",                0.90f, false },
        { "Igni " IGNI_VERSION_TAG,    1.45f, false },
        { k_peer_names[peer],          1.45f, false },
    };

    IG_MOUNT(ctx, parent) {
        /* Declarative breakpoint swap: stacked cards on XS/SM (<= 34rem), 3-column table on MD+ */
        IG_COL(&(ig_col_t){
            .gap = ig_rem(0.55f), .w = ig_pct(100.0f),
            .show_until_bp = IG_UNTIL_BP(IG_BP_SM),
        }) {
            for (uint32_t r = 0u; r < 7u; r++) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.95f, 0.75f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.145f },
                }) {
                    IG_TEXT(cells[r * 3u + 0u], &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f), .w = ig_pct(100.0f) }) {
                        IG_TEXT("Igni " IGNI_VERSION_TAG, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                        });
                        IG_TEXT(cells[r * 3u + 1u], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f), .w = ig_pct(100.0f) }) {
                        IG_TEXT(k_peer_names[peer], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        });
                        IG_TEXT(cells[r * 3u + 2u], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                        });
                    }
                }
            }
        }
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true,
                        .show_from_bp = IG_FROM_BP(IG_BP_MD) },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(28.0f) },
            }) {
                ig_node_t tbl = IG_TABLE(&(ig_table_t){
                    .cols       = cols,
                    .col_count  = 3u,
                    .cells      = cells,
                    .row_count  = 7u,
                    .a11y_label = "Framework comparison table",
                });
                ig_node_t inner = ig_node_first_child(ctx, tbl);
                ig_node_t hrow  = !ig_node_is_null(inner) ? ig_node_first_child(ctx, inner) : IG_NODE_NULL;
                ig_node_t hc0   = !ig_node_is_null(hrow)  ? ig_node_first_child(ctx, hrow)  : IG_NODE_NULL;
                ig_node_t hc1   = !ig_node_is_null(hc0)   ? ig_node_next_sibling(ctx, hc0)  : IG_NODE_NULL;
                ig_node_t htxt1 = !ig_node_is_null(hc1)   ? ig_node_first_child(ctx, hc1)   : IG_NODE_NULL;
                if (!ig_node_is_null(htxt1)) {
                    ig_node_set_fg_tok(ctx, htxt1, IG_TOK_ACCENT_FG);
                }
            }
        }
    }
}

static void site_mount_peer_comparison(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    ig_ctx_t *_ig_ctx = ctx;
    static const char *const k_peer_opts[4] = { "vs. GPUI", "vs. Qt 6", "vs. React", "vs. SolidJS" };

    IG_COL(&(ig_col_t){ .gap = ig_rem(0.95f), .w = ig_pct(100.0f) }) {
        IG_ROW(&(ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_END,
            .gap = ig_rem(0.85f), .wrap = true, .w = ig_pct(100.0f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.25f) }) {
                IG_TEXT("ARCHITECTURE BENCHMARKS", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true,
                });
                ig_node_t h2 = IG_TEXT("How Igni Compares", &(ig_text_t){
                    .role = IG_TYPE_H2,
                    .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                ig_a11y_set_heading_level(ctx, h2, 2u);
            }
            IG_SEGMENTED(&(ig_segmented_t){
                .labels = k_peer_opts, .count = 4u,
                .active = app->bench_peer_idx,
                .a11y_label = "Compare Igni against peer framework",
            });
        }
        IG_REACTIVE_SLOT(app->bench_peer_idx, site_peer_mount_table, app);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H */
