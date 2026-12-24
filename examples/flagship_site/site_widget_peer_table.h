#ifndef IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H
#define IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H

#include "site_state.h"
#include "site_benchmarks_data.h"

/* ==================== Interactive 8-Peer Comparison Table ==================== */
/* Order: Native GPU -> Classic Native -> Cross-Platform -> Web */
#define SITE_PEER_COUNT 8u

typedef struct {
    const char *pill;
    const char *header;
    const char *a11y_label;
} site_peer_meta_t;

static const site_peer_meta_t k_site_peer_meta[SITE_PEER_COUNT] = {
    { "GPUI",    "GPUI (Rust)",            "Compare Igni against GPUI" },
    { "Qt 6",    "Qt 6 (C++)",             "Compare Igni against Qt 6" },
    { "GTK 4",   "GTK 4 (C)",              "Compare Igni against GTK 4" },
    { "COSMIC",  "COSMIC / Iced (Rust)",   "Compare Igni against COSMIC / Iced" },
    { "Tauri",   "Tauri (Rust + WebView)", "Compare Igni against Tauri" },
    { "Flutter", "Flutter (Dart)",         "Compare Igni against Flutter" },
    { "React",   "React (JS)",             "Compare Igni against React" },
    { "SolidJS", "SolidJS (JS)",           "Compare Igni against SolidJS" },
};

static void site_peer_mount_table(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t peer = ig_sig_get_i32(ctx, app->bench_peer_idx);
    if (peer < 0 || (uint32_t)peer >= SITE_PEER_COUNT) peer = 0;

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
    static const char *const k_rows_gtk4[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_HELLO_LINUX_STR " native Linux hello (" IG_BENCH_SITE_LINUX_STR " full site), " IG_BENCH_HELLO_WASM_RAW_STR " browser WASM",
        "C with GObject/GLib, Pango, Cairo, Graphene, and GSK (~20-40 MB shared-library runtime stack)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines \xE2\x80\x94 readable in a day)",
        "~700k+ lines across GTK 4 alone, plus GLib, Pango, Cairo, and GDK platform layers",

        "How updates work",
        "Mount-once flat arrays with fine-grained signals; paint updates skip layout",
        "GObject signals, property bindings, and XML/Blueprint UI definitions styled with CSS",

        "Layout & styling",
        "Built-in Flexbox, Flex-Wrap, and CSS Grid in rem with 4 WCAG-checked palettes",
        "GtkLayoutManager widgets and a desktop CSS styling engine with Adwaita themes",

        "Where it runs today",
        "Linux (Wayland + Vulkan) and freestanding browser WebAssembly from one .c file",
        "Linux-first native desktop (Wayland/X11), plus Windows and macOS; no native freestanding WASM target",

        "Testing & accessibility",
        "Built-in " IG_BENCH_AUDIT_RULE_COUNT_STR "-rule overflow/WCAG auditor and 1 static igni CLI (" IG_BENCH_TOOL_COUNT_STR " subcommands) with multi-DPI verification",
        "AT-SPI bridge with separate GTK Inspector and Dogtail tooling; no built-in automated WCAG/multi-DPI CLI gate",

        "Where GTK 4 is ahead",
        IGNI_VERSION_TAG " is young and focused on standalone tools rather than a full desktop suite",
        "Decades of Linux desktop maturity, GNOME/libadwaita integration, Pango text shaping, and language bindings",
    };
    static const char *const k_rows_cosmic[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_HELLO_LINUX_STR " native Linux hello, " IG_BENCH_HELLO_WASM_RAW_STR " browser WASM; sub-second C rebuilds",
        "Rust + Iced (libcosmic) with wgpu/tiny-skia (~15-30 MB native binaries and multi-second Rust rebuilds)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines \xE2\x80\x94 readable in a day)",
        "Tens of thousands of lines across Iced and libcosmic plus a large wgpu/Cargo crate graph",

        "How updates work",
        "Mount-once nodes with fine-grained leaf signals; paint updates skip layout completely",
        "Elm-style MVU message passing that rebuilds and diffs widget trees on state changes",

        "Layout & styling",
        "Built-in Flexbox, Flex-Wrap, and CSS Grid in rem with stepped tonal glass and SDF shadows",
        "Iced Flexbox/Grid containers with COSMIC desktop theme tokens and Wayland shell integration",

        "Where it runs today",
        "Linux (Wayland + Vulkan) and zero-bundler lazy WASM chunks sharing one memory/table",
        "Linux desktop (System76 COSMIC Wayland), plus macOS/Windows; Iced web backend ships separately without zero-bundler shared-memory WASM chunks",

        "Testing & accessibility",
        "Built-in " IG_BENCH_AUDIT_RULE_COUNT_STR "-rule overflow/WCAG auditor, hot-reload Workbench, and 1 static " IG_BENCH_IGNI_MUSL_STR " CLI",
        "Cargo tests and AccessKit bridges with separate external testing and visual/a11y tooling",

        "Where COSMIC / Iced is ahead",
        IGNI_VERSION_TAG " is a standalone UI library rather than a full desktop environment",
        "Full System76 desktop ecosystem, Rust memory safety, native cosmic-text shaping, and cross-OS wgpu reach",
    };
    static const char *const k_rows_tauri[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_HELLO_LINUX_STR " native Linux hello, " IG_BENCH_HELLO_WASM_RAW_STR " WASM \xE2\x80\x94 zero browser engine or JS runtime",
        "Rust backend + OS WebView (WebKitGTK / WebView2 / WKWebView) + HTML/CSS/JS (~3-8 MB on disk, but still pays WebView RAM and startup)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines \xE2\x80\x94 readable in a day)",
        "Rust Tauri/WRY/TAO crates plus a JS bundler, node_modules graph, and the OS browser engine",

        "How updates work",
        "Direct in-process C11 signals updating flat scene arrays in " IG_BENCH_PAINT_NS_STR " with zero serialization",
        "Frontend JS framework talking to Rust backend commands over IPC serialization",

        "Layout & styling",
        "Identical owned C Flexbox/Grid and GPU shaders across Linux Vulkan and browser WASM",
        "Full browser HTML/CSS engine, with rendering and CSS/font drift across WebKitGTK, WebView2, and WKWebView",

        "Where it runs today",
        "Linux (Wayland + Vulkan) and freestanding browser WebAssembly with 0% idle CPU",
        "macOS, Windows, Linux, iOS, and Android using each platform's built-in system WebView",

        "Testing & accessibility",
        "One " IG_BENCH_IGNI_MUSL_STR " static igni CLI replaces Node, Storybook, Playwright, and axe-core",
        "Web frontend requires a separate Storybook, Playwright/WebDriver, and axe-core stack",

        "Where Tauri is ahead",
        IGNI_VERSION_TAG " targets native GPU desktop and WASM without an HTML/DOM stack",
        "Instant access to the web/npm ecosystem, small cross-platform installers, and Rust OS plugins",
    };
    static const char *const k_rows_flutter[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_HELLO_LINUX_STR " native Linux hello, " IG_BENCH_HELLO_WASM_BR_STR " Brotli (" IG_BENCH_HELLO_WASM_RAW_STR " raw) browser WASM",
        "Dart VM/GC + Impeller/Skia GPU engine (~15-25 MB native binaries and ~2-4 MB CanvasKit/SkWasm web payloads)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines \xE2\x80\x94 readable in a day)",
        "Multi-hundred-MB SDK spanning the Dart VM, C++ Impeller/Skia engine, and millions of framework lines",

        "How updates work",
        "Mount-once scene nodes with fine-grained signals; paint updates skip layout and tree diffing",
        "Immutable widget-tree rebuilds reconciled against retained Element and RenderObject trees in Dart",

        "Layout & styling",
        "Owned Flexbox, Flex-Wrap, and CSS Grid in rem with 4 WCAG-checked palettes and custom GLSL shaders",
        "Constraint-based RenderBox layout with Material/Cupertino widget suites and custom shaders",

        "Where it runs today",
        "Linux (Wayland + Vulkan) and lightweight freestanding WebAssembly from one .c file",
        "iOS, Android, macOS, Windows, Linux, and Web from a single Dart codebase",

        "Testing & accessibility",
        "Single " IG_BENCH_IGNI_MUSL_STR " static igni CLI with built-in " IG_BENCH_AUDIT_RULE_COUNT_STR "-rule WCAG/overflow auditing and < 2 ms hot-reload",
        "Separate Flutter DevTools, integration_test runners, and Semantics tree inside the multi-hundred-MB SDK",

        "Where Flutter is ahead",
        IGNI_VERSION_TAG " focuses on lean native desktop tools and tiny WASM apps in pure C",
        "Mature mobile + desktop + web reach, rich pub.dev widget ecosystem, and built-in internationalization",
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

    const char *const *k_all_rows[SITE_PEER_COUNT] = {
        k_rows_gpui, k_rows_qt, k_rows_gtk4, k_rows_cosmic,
        k_rows_tauri, k_rows_flutter, k_rows_react, k_rows_solid,
    };
    const char *const *cells = k_all_rows[peer];

    ig_table_col_t cols[3] = {
        { "Capability",                    0.90f, false },
        { "Igni " IGNI_VERSION_TAG,        1.45f, false },
        { k_site_peer_meta[peer].header,   1.45f, false },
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
                        IG_TEXT(k_site_peer_meta[peer].header, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .overflow = IG_TEXT_ELLIPSIS,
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

typedef struct site_peer_bar_rt site_peer_bar_rt_t;

typedef struct {
    site_peer_bar_rt_t *rt;
    int32_t             idx;
} site_peer_pill_ud_t;

struct site_peer_bar_rt {
    site_app_t          *app;
    ig_node_t            pills[SITE_PEER_COUNT];
    ig_node_t            lbls[SITE_PEER_COUNT];
    site_peer_pill_ud_t  items[SITE_PEER_COUNT];
    int32_t              hovered_idx;
};

static void site_peer_pill_apply(ig_ctx_t *ctx, site_peer_bar_rt_t *rt, int32_t idx, int32_t active) {
    if (!ctx || !rt || idx < 0 || (uint32_t)idx >= SITE_PEER_COUNT) return;
    if (!ig_node_is_alive(ctx, rt->pills[idx])) return;
    bool sel = (idx == active);
    bool hov = (!sel && idx == rt->hovered_idx);
    ig_style_t st = *ig_node_get_style(ctx, rt->pills[idx]);
    st.bg_kind       = IG_BG_SOLID;
    st.bg_tok        = sel ? IG_TOK_SURFACE_TINTED
                           : (hov ? IG_TOK_SURFACE_HIGHEST : IG_TOK_SURFACE_ELEVATED);
    st.border_tok    = IG_TOK_NONE;
    st.border_w      = 0.0f;
    st.elev          = sel ? IG_ELEV_1 : IG_ELEV_0;
    st.inner_rim     = sel ? 0.18f : (hov ? 0.14f : 0.095f);
    st.tactile_sheen = sel;
    ig_node_set_style(ctx, rt->pills[idx], &st);
    if (ig_node_is_alive(ctx, rt->lbls[idx])) {
        ig_node_set_fg_tok(ctx, rt->lbls[idx],
                           sel ? IG_TOK_ACCENT_FG
                               : (hov ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY));
    }
}

static void site_peer_bar_sync(ig_ctx_t *ctx, void *ud) {
    site_peer_bar_rt_t *rt = (site_peer_bar_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    int32_t cur = ig_sig_get_i32(ctx, rt->app->bench_peer_idx);
    if (cur < 0 || (uint32_t)cur >= SITE_PEER_COUNT) cur = 0;
    for (uint32_t i = 0u; i < SITE_PEER_COUNT; i++) {
        bool sel = ((int32_t)i == cur);
        if (ig_node_is_alive(ctx, rt->pills[i])) {
            ig_a11y_set_states(ctx, rt->pills[i], IG_A11Y_STATE_SELECTED, sel);
            ig_a11y_set_states(ctx, rt->pills[i], IG_A11Y_STATE_ROVING_SKIP, !sel);
        }
        site_peer_pill_apply(ctx, rt, (int32_t)i, cur);
    }
}

static void site_peer_pill_select(ig_ctx_t *ctx, site_peer_bar_rt_t *rt, int32_t idx, bool move_focus) {
    if (!ctx || !rt || !rt->app || idx < 0 || (uint32_t)idx >= SITE_PEER_COUNT) return;
    ig_sig_set_i32(ctx, rt->app->bench_peer_idx, idx);
    if (move_focus && ig_node_is_alive(ctx, rt->pills[idx])) {
        ig_focus_set(ctx, rt->pills[idx]);
    }
}

static void site_peer_pill_on_click(ig_ev_t *ev, void *ud) {
    site_peer_pill_ud_t *it = (site_peer_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !it || !it->rt) return;
    site_peer_pill_select(ev->ctx, it->rt, it->idx, false);
}

static void site_peer_pill_on_key(ig_ev_t *ev, void *ud) {
    site_peer_pill_ud_t *it = (site_peer_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !it || !it->rt) return;
    int32_t nxt = it->idx;
    if (ev->key == IG_KEY_RIGHT || ev->key == IG_KEY_DOWN) {
        nxt = (it->idx + 1) % (int32_t)SITE_PEER_COUNT;
    } else if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_UP) {
        nxt = (it->idx + (int32_t)SITE_PEER_COUNT - 1) % (int32_t)SITE_PEER_COUNT;
    } else if (ev->key == IG_KEY_HOME) {
        nxt = 0;
    } else if (ev->key == IG_KEY_END) {
        nxt = (int32_t)SITE_PEER_COUNT - 1;
    } else if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        ev->prevent_default = true;
        site_peer_pill_select(ev->ctx, it->rt, it->idx, false);
        return;
    } else {
        return;
    }
    ev->prevent_default = true;
    site_peer_pill_select(ev->ctx, it->rt, nxt, true);
}

static void site_peer_pill_on_enter(ig_ev_t *ev, void *ud) {
    site_peer_pill_ud_t *it = (site_peer_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !it || !it->rt || !it->rt->app) return;
    it->rt->hovered_idx = it->idx;
    int32_t cur = ig_sig_get_i32(ev->ctx, it->rt->app->bench_peer_idx);
    if (cur < 0 || (uint32_t)cur >= SITE_PEER_COUNT) cur = 0;
    site_peer_pill_apply(ev->ctx, it->rt, it->idx, cur);
}

static void site_peer_pill_on_leave(ig_ev_t *ev, void *ud) {
    site_peer_pill_ud_t *it = (site_peer_pill_ud_t *)ud;
    if (!ev || !ev->ctx || !it || !it->rt || !it->rt->app) return;
    if (it->rt->hovered_idx == it->idx) it->rt->hovered_idx = -1;
    int32_t cur = ig_sig_get_i32(ev->ctx, it->rt->app->bench_peer_idx);
    if (cur < 0 || (uint32_t)cur >= SITE_PEER_COUNT) cur = 0;
    site_peer_pill_apply(ev->ctx, it->rt, it->idx, cur);
}

static void site_mount_peer_comparison(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    ig_ctx_t *_ig_ctx = ctx;

    site_peer_bar_rt_t *rt = (site_peer_bar_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(site_peer_bar_rt_t));
    if (rt) {
        rt->app         = app;
        rt->hovered_idx = -1;
    }

    IG_COL(&(ig_col_t){ .gap = ig_rem(0.85f), .w = ig_pct(100.0f) }) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.25f), .w = ig_pct(100.0f) }) {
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
        IG_ROW(&(ig_row_t){
            .gap = ig_rem(0.35f), .align_y = IG_CENTER,
            .wrap = true, .w = ig_pct(100.0f),
        }) {
            ig_node_t bar = ig_builder_parent(ctx);
            ig_a11y_set_role(ctx, bar, IG_A11Y_ROLE_TABLIST);
            ig_a11y_set_label(ctx, bar, "Compare Igni against peer framework");
            for (uint32_t i = 0u; i < SITE_PEER_COUNT; i++) {
                ig_node_t pill = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .pad = ig_pad_xy_rem(0.75f, 0.34f),
                                .min_w = ig_rem(2.35f), .min_h = ig_rem(2.15f),
                                .cursor = IG_CURSOR_POINTER },
                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 9.0f, .inner_rim = 0.095f },
                    .role   = IG_A11Y_ROLE_TAB,
                    .a11y_label = k_site_peer_meta[i].a11y_label,
                });
                ig_a11y_set_states(ctx, pill, IG_A11Y_STATE_FOCUSABLE, true);
                ig_node_t lbl = IG_NODE_NULL;
                IG_INTO(pill) {
                    lbl = IG_TEXT(k_site_peer_meta[i].pill, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                    });
                }
                if (rt) {
                    rt->pills[i]     = pill;
                    rt->lbls[i]      = lbl;
                    rt->items[i].rt  = rt;
                    rt->items[i].idx = (int32_t)i;
                    ig_node_on(ctx, pill, IG_EV_CLICK,         false, site_peer_pill_on_click, &rt->items[i]);
                    ig_node_on(ctx, pill, IG_EV_KEY_DOWN,      false, site_peer_pill_on_key,   &rt->items[i]);
                    ig_node_on(ctx, pill, IG_EV_POINTER_ENTER, false, site_peer_pill_on_enter, &rt->items[i]);
                    ig_node_on(ctx, pill, IG_EV_POINTER_LEAVE, false, site_peer_pill_on_leave, &rt->items[i]);
                }
            }
        }
        if (rt) {
            ig_effect_create(ctx, site_peer_bar_sync, rt);
        }
        IG_REACTIVE_SLOT(app->bench_peer_idx, site_peer_mount_table, app);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_WIDGET_PEER_TABLE_H */
