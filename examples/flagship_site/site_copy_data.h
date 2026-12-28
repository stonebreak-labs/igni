#ifndef IGNI_FLAGSHIP_SITE_COPY_DATA_H
#define IGNI_FLAGSHIP_SITE_COPY_DATA_H

#include "site_benchmarks_data.h"
#include "../../tools/igni_cli_catalog.h"
#include <igni/core/ig_version.h>

#ifndef IGNI_SITE_COPY_TYPES_DEFINED
#define IGNI_SITE_COPY_TYPES_DEFINED

#define HOME_PLAY_PRESET_COUNT   4u
#define SITE_PEER_COUNT          8u
#define MANIFESTO_REF_COUNT      18u
#define MANIFESTO_IGNI_ROW_COUNT 7u

typedef struct {
    const char *pill;
    const char *header;
    const char *a11y_label;
} site_peer_meta_t;

typedef struct {
    const char *sym;
    const char *short_lbl;
    const char *title;
    const char *note;
    const char *url;
} manifesto_ref_t;

typedef struct {
    const char *cmd;
    const char *desc;
    const char *timing;
} site_man_igni_row_t;

typedef struct {
    const char *title;
    const char *body;
} site_title_body_t;

#endif /* IGNI_SITE_COPY_TYPES_DEFINED */

/* ==================== 1. Home Playground C11 Presets (4 files) ==================== */

static const char *const k_sc_home_play_src[HOME_PLAY_PRESET_COUNT] = {
    /* 0: pulse_card.c */
    "#include <igni/short.h>\n"
    "typedef struct { ig_sig_i32_t clicks; ig_sig_f32_t load; } demo_t;\n"
    "\n"
    "static void on_pulse(ig_ev_t *ev, void *ud) {\n"
    "  demo_t *s = ud;\n"
    "  ig_set(ev->ctx, s->clicks, ig_get(ev->ctx, s->clicks) + 1);\n"
    "}\n"
    "static void fmt_cnt(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "  ig_str_fmt(b, \"%d\", ig_get(c, ((demo_t *)u)->clicks));\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "  demo_t *s = STATE(ctx, demo_t);\n"
    "  s->clicks = ig_tsig_i32(ctx, 0);\n"
    "  s->load   = ig_tsig_f32(ctx, 0.64f);\n"
    "  MOUNT(ctx, root) {\n"
    "    SLIDER(.label = \"Target Load\", .value = s->load.sig);\n"
    "    DIVIDER();\n"
    "    ROW(.w = pct(100), .align_x = IG_SPACE_BETWEEN) {\n"
    "      COL() {\n"
    "        TEXT(\"PULSE COUNTER\", .role = IG_TYPE_SMALL);\n"
    "        TEXT_BIND(ig_memo_str(ctx, fmt_cnt, s),\n"
    "          .role = IG_TYPE_H1, .monospace = true);\n"
    "      }\n"
    "      BUTTON(.label = \"Pulse +1\", .icon = IG_ICON_ZAP,\n"
    "        .variant = IG_BTN_SOLID, .on_click = on_pulse, .ud = s);\n"
    "    }\n"
    "  }\n"
    "}",

    /* 1: live_signal.c */
    "#include <igni/short.h>\n"
    "typedef struct { ig_sig_f32_t load; } sig_t;\n"
    "\n"
    "static void on_boost(ig_ev_t *ev, void *ud) {\n"
    "  sig_t *s = ud;\n"
    "  float v = ig_get(ev->ctx, s->load) + 0.10f;\n"
    "  ig_set(ev->ctx, s->load, v > 1.0f ? 1.0f : v);\n"
    "}\n"
    "static void on_reset(ig_ev_t *ev, void *ud) {\n"
    "  ig_set(ev->ctx, ((sig_t *)ud)->load, 0.40f);\n"
    "}\n"
    "static void fmt_st(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "  float v = ig_get(c, ((sig_t *)u)->load);\n"
    "  ig_str_fmt(b, v >= 0.85f ? \"Peak\" : v >= 0.65f ? \"High\" : \"Nominal\");\n"
    "}\n"
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {\n"
    "  float v = ig_get(c, ((sig_t *)u)->load);\n"
    "  return v >= 0.85f ? IG_TONE_DANGER\n"
    "       : (v >= 0.65f ? IG_TONE_WARNING : IG_TONE_SUCCESS);\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "  sig_t *s = STATE(ctx, sig_t);\n"
    "  s->load = ig_tsig_f32(ctx, 0.40f);\n"
    "  MOUNT(ctx, root) {\n"
    "    ROW(.w = pct(100), .align_x = IG_SPACE_BETWEEN) {\n"
    "      TEXT(\"GPU Budget\", .role = IG_TYPE_SMALL);\n"
    "      BADGE(.label_sig = ig_memo_str(ctx, fmt_st, s),\n"
    "        .tone_sig = ig_memo_i32(ctx, calc_tone, s));\n"
    "    }\n"
    "    PROGRESS_BAR(.label = \"Frame Headroom\",\n"
    "      .value = s->load.sig, .tone = IG_TONE_ACCENT);\n"
    "    ROW(.gap = rem(0.5f), .wrap = true) {\n"
    "      BUTTON(.label = \"Boost +10%\",\n"
    "        .variant = IG_BTN_SOLID, .on_click = on_boost, .ud = s);\n"
    "      BUTTON(.label = \"Reset 40%\",\n"
    "        .variant = IG_BTN_SURFACE, .on_click = on_reset, .ud = s);\n"
    "    }\n"
    "  }\n"
    "}",

    /* 2: grid_metrics.c */
    "#include <igni/short.h>\n"
    "typedef struct { ig_sig_bool_t hi; ig_node_t cards[4]; } grid_t;\n"
    "\n"
    "static void sync_cards(ig_ctx_t *ctx, void *ud) {\n"
    "  grid_t *s = ud;\n"
    "  bool on = ig_get(ctx, s->hi);\n"
    "  for (int i = 0; i < 4; i++) {\n"
    "    ig_color_tok_t t = (on && (i == 0 || i == 3))\n"
    "      ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED;\n"
    "    ig_node_set_bg_tok(ctx, s->cards[i], t);\n"
    "  }\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "  grid_t *s = STATE(ctx, grid_t);\n"
    "  s->hi = ig_tsig_bool(ctx, true);\n"
    "  static const char *k[4] = { \"FPS\", \"VRAM\", \"CPU\", \"MSAA\" };\n"
    "  static const char *v[4] = { \"144 Hz\", \"0 MiB\", \"0%\", \"4x\" };\n"
    "  MOUNT(ctx, root) {\n"
    "    TOGGLE(.label = \"Highlight Active\", .checked = s->hi.sig);\n"
    "    GRID(.cols = \"1fr 1fr\", .gap = rem(0.55f)) {\n"
    "      for (int i = 0; i < 4; i++) {\n"
    "        BOX(.pad = pad_xy_rem(0.7f, 0.5f),\n"
    "            .bg_tok = IG_TOK_SURFACE_ELEVATED,\n"
    "                        .radius_rem = 0.45f) {\n"
    "          s->cards[i] = ig_builder_parent(ctx);\n"
    "          TEXT(k[i], .role = IG_TYPE_SMALL,\n"
    "            .monospace = true, .fg_tok = IG_TOK_FG_SECONDARY);\n"
    "          TEXT(v[i], .role = IG_TYPE_H3, .monospace = true);\n"
    "        }\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  ig_effect_create(ctx, sync_cards, s);\n"
    "}",

    /* 3: components.c */
    "#include <igni/short.h>\n"
    "typedef struct {\n"
    "  ig_sig_i32_t pings; ig_sig_f32_t headroom;\n"
    "  ig_sig_t ping_txt;  ig_sig_t load_txt; ig_sig_t load_tone;\n"
    "} comp_t;\n"
    "\n"
    "typedef struct {\n"
    "  const char *label; ig_sig_t val_sig; ig_sig_t tone_sig;\n"
    "} status_row_t;\n"
    "COMPONENT(build_status_row, status_row_t, ctx, sp) {\n"
    "  BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .align_x = IG_SPACE_BETWEEN,\n"
    "      .align_y = IG_CENTER, .pad = pad_xy_rem(0.70f, 0.45f), .min_h = rem(2.2f),\n"
    "      .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f,\n"
    "      .gap = rem(0.45f), .wrap = true) {\n"
    "    TEXT(sp->label ? sp->label : \"Metric\",\n"
    "         .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "    BADGE(.label_sig = sp->val_sig, .tone_sig = sp->tone_sig);\n"
    "  }\n"
    "}\n"
    "#define STATUS_ROW(...) CALL_COMPONENT(build_status_row, status_row_t, __VA_ARGS__)\n"
    "\n"
    "typedef struct { const char *title; const char *badge; } metric_panel_t;\n"
    "CONTAINER(build_metric_panel, metric_panel_t, ctx, sp) {\n"
    "  ig_node_t slot = IG_NODE_NULL;\n"
    "  BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f),\n"
    "      .gap = rem(0.55f), .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.55f) {\n"
    "    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN,\n"
    "        .align_y = IG_CENTER, .gap = rem(0.45f), .wrap = true) {\n"
    "      TEXT(sp->title ? sp->title : \"Panel\",\n"
    "           .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "      BADGE(.text = sp->badge ? sp->badge : \"ISO C11\", .tone = IG_TONE_ACCENT);\n"
    "    }\n"
    "    slot = ig_build_col(ctx, &(ig_col_t){ .w = pct(100.0f), .gap = rem(0.45f) });\n"
    "  }\n"
    "  return slot;\n"
    "}\n"
    "#define METRIC_PANEL(...) CALL_CONTAINER(build_metric_panel, metric_panel_t, __VA_ARGS__)\n"
    "\n"
    "static void on_ping(ig_ev_t *ev, void *ud) {\n"
    "  comp_t *s = (comp_t *)ud;\n"
    "  ig_set(ev->ctx, s->pings, ig_get(ev->ctx, s->pings) + 1);\n"
    "}\n"
    "static void on_reset(ig_ev_t *ev, void *ud) {\n"
    "  comp_t *s = (comp_t *)ud;\n"
    "  BATCH(ev->ctx) { ig_set(ev->ctx, s->pings, 1); ig_set(ev->ctx, s->headroom, 0.72f); }\n"
    "}\n"
    "static void fmt_pings(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "  ig_str_fmt(b, \"%d pings\", (int)ig_get(c, ((comp_t *)u)->pings));\n"
    "}\n"
    "static void fmt_load(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "  int p = (int)(ig_get(c, ((comp_t *)u)->headroom) * 100.0f + 0.5f);\n"
    "  ig_str_fmt(b, \"%d%% ready\", p);\n"
    "}\n"
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {\n"
    "  float v = ig_get(c, ((comp_t *)u)->headroom);\n"
    "  return v >= 0.70f ? (int32_t)IG_TONE_SUCCESS\n"
    "       : (v >= 0.35f ? (int32_t)IG_TONE_ACCENT : (int32_t)IG_TONE_WARNING);\n"
    "}\n"
    "static void mount_actions(ig_ctx_t *ctx, comp_t *s) {\n"
    "  VIEW(ctx) {\n"
    "    ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "      BUTTON(.label = \"Ping +1\", .icon = IG_ICON_ZAP,\n"
    "             .variant = IG_BTN_SOLID, .on_click = on_ping, .ud = s);\n"
    "      BUTTON(.label = \"Reset\", .variant = IG_BTN_SURFACE,\n"
    "             .on_click = on_reset, .ud = s);\n"
    "    }\n"
    "  }\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "  (void)win; (void)ud;\n"
    "  comp_t *s = STATE(ctx, comp_t);\n"
    "  s->pings     = ig_tsig_i32(ctx, 1);\n"
    "  s->headroom  = ig_tsig_f32(ctx, 0.72f);\n"
    "  s->ping_txt  = ig_memo_str(ctx, fmt_pings, s);\n"
    "  s->load_txt  = ig_memo_str(ctx, fmt_load, s);\n"
    "  s->load_tone = ig_memo_i32(ctx, calc_tone, s);\n"
    "  MOUNT(ctx, root) {\n"
    "    METRIC_PANEL(.title = \"Custom Components\", .badge = \"ISO C11\") {\n"
    "      ig_node_t r = STATUS_ROW(.label = \"Click Row\", .val_sig = s->ping_txt, .tone_sig = s->load_tone);\n"
    "      ig_node_set_tooltip(ctx, r, \"Decorated with ig_node_set_tooltip + ig_node_on_click\");\n"
    "      ig_node_on_click(ctx, r, on_ping, s);\n"
    "      ig_node_t h = STATUS_ROW(.label = \"Headroom\", .val_sig = s->load_txt, .tone_sig = s->load_tone);\n"
    "      ig_node_set_tooltip(ctx, h, \"Live memo updated with 0 layout passes\");\n"
    "      SLIDER(.label = \"GPU Headroom\", .value = s->headroom.sig,\n"
    "             .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f);\n"
    "      mount_actions(ctx, s);\n"
    "    }\n"
    "  }\n"
    "}"
};

/* ==================== 2. Interactive 8-Peer Comparison Table ==================== */

static const site_peer_meta_t k_sc_peer_meta[SITE_PEER_COUNT] = {
    { "GPUI",    "GPUI (Rust)",            "Compare Igni against GPUI" },
    { "Qt 6",    "Qt 6 (C++)",             "Compare Igni against Qt 6" },
    { "GTK 4",   "GTK 4 (C)",              "Compare Igni against GTK 4" },
    { "COSMIC",  "COSMIC / Iced (Rust)",   "Compare Igni against COSMIC / Iced" },
    { "Tauri",   "Tauri (Rust + WebView)", "Compare Igni against Tauri" },
    { "Flutter", "Flutter (Dart)",         "Compare Igni against Flutter" },
    { "React",   "React (JS)",             "Compare Igni against React" },
    { "SolidJS", "SolidJS (JS)",           "Compare Igni against SolidJS" },
};

static const char *const k_sc_peer_rows[SITE_PEER_COUNT][7 * 3] = {
    { /* GPUI */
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
    },
    { /* Qt 6 */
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
    },
    { /* GTK 4 */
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
    },
    { /* COSMIC / Iced */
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
    },
    { /* Tauri */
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
    },
    { /* Flutter */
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
        "Single " IG_BENCH_IGNI_MUSL_STR " static igni CLI with built-in " IG_BENCH_AUDIT_RULE_COUNT_STR "-rule WCAG/overflow auditing and " IG_BENCH_WB_RELOAD_MS_STR " hot-reload",
        "Separate Flutter DevTools, integration_test runners, and Semantics tree inside the multi-hundred-MB SDK",
        "Where Flutter is ahead",
        IGNI_VERSION_TAG " focuses on lean native desktop tools and tiny WASM apps in pure C",
        "Mature mobile + desktop + web reach, rich pub.dev widget ecosystem, and built-in internationalization",
    },
    { /* React */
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
    },
    { /* SolidJS */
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
    },
};

/* ==================== 3. Manifesto Citations, Strips & Editorial Prose ==================== */

static const manifesto_ref_t k_sc_manifesto_refs[MANIFESTO_REF_COUNT] = {
    { "\xC2\xA7" "1", "Bun 1.5 AOT", "Bun 1.5 \xE2\x80\x94 Native Ahead-of-Time Compilation",
      "Compiles JS and TypeScript straight to native machine code, cutting production tool CPU and memory ~40%.",
      "https://bun.sh/blog/bun-v1.5" },
    { "\xC2\xA7" "2", "Figma WASM", "Figma \xE2\x80\x94 WebAssembly Cut Load Time by 3x",
      "Bypasses the browser DOM with a C++ engine compiled to WebAssembly and GPU rendering.",
      "https://www.figma.com/blog/webassembly-cut-figmas-load-time-by-3x/" },
    { "\xC2\xA7" "3", "Photoshop on Web", "Chrome & Adobe \xE2\x80\x94 Photoshop on the Web",
      "Compiles Adobe's native C++ engine directly to WebAssembly, shipping native software over HTTP.",
      "https://web.dev/case-studies/ps-on-the-web" },
    { "\xC2\xA7" "4", "LiveView Native", "DockYard \xE2\x80\x94 Phoenix LiveView Native",
      "Pioneered native-over-the-wire updates driven directly to native clients instead of WebViews.",
      "https://native.live/" },
    { "\xC2\xA7" "5", "Ghostty", "Ghostty \xE2\x80\x94 GPU-Accelerated Terminal",
      "Shared systems-language core (libghostty) proving native GPU apps beat web wrappers on latency and craft.",
      "https://ghostty.org/" },
    { "\xC2\xA7" "6", "SolidJS", "SolidJS \xE2\x80\x94 Fine-Grained Reactivity",
      "Mount-once components and reactive signals that update exact leaves without virtual DOM diffing.",
      "https://www.solidjs.com/" },
    { "\xC2\xA7" "7", "Mike Acton \xE2\x80\x94 DOD", "Mike Acton \xE2\x80\x94 Data-Oriented Design (CppCon 2014)",
      "Struct-of-Arrays cache locality and designing software around real memory transformations.",
      "https://www.youtube.com/watch?v=rX0ItVEVjHc" },
    { "\xC2\xA7" "8", "Handmade Network", "Handmade Network Manifesto",
      "Hardware respect, explicit memory ownership, and rejecting unnecessary abstraction layers.",
      "https://handmade.network/manifesto" },
    { "\xC2\xA7" "9", "Zed / GPUI", "Zed / GPUI",
      "GPU-accelerated Rust UI framework proving native rendering beats browser runtimes.",
      "https://www.gpui.rs/" },
    { "\xC2\xA7" "10", "Evan Wallace \xE2\x80\x94 erf", "Evan Wallace \xE2\x80\x94 Fast Rounded Rectangle Shadows",
      "Closed-form analytical erf integral used for Igni's single-quad drop shadows.",
      "https://madebyevan.com/shaders/fast-rounded-rectangle-shadows/" },
    { "\xC2\xA7" "11", "FreeType Hinting", "FreeType \xE2\x80\x94 Text Rendering & Stem Darkening",
      "Vertical-only hinting, stem darkening, and grayscale text without OLED RGB fringing.",
      "https://freetype.org/freetype2/docs/hinting/text-rendering-general.html" },
    { "\xC2\xA7" "12", "SQLite Testing", "How SQLite Is Tested",
      "Treating exhaustive automated testing and deterministic fuzzing as core architecture.",
      "https://sqlite.org/testing.html" },
    { "\xC2\xA7" "13", "TigerStyle", "TigerBeetle \xE2\x80\x94 TigerStyle Engineering Guide",
      "Strict safety, performance, and simplicity budgets enforced directly in the build.",
      "https://github.com/tigerbeetle/tigerbeetle/blob/main/docs/TIGER_STYLE.md" },
    { "\xC2\xA7" "14", "W3C WCAG 2.2", "W3C WCAG 2.2 & Deque axe-core",
      "Linearized contrast ratios and automated accessibility rules pulled directly into core.",
      "https://www.w3.org/TR/WCAG22/" },
    { "\xC2\xA7" "15", "Armin Ronacher \xE2\x80\x94 CLIs", "Armin Ronacher \xE2\x80\x94 Tools: Code Is All You Need",
      "Why composable CLI tools outperform bloated MCP schemas on token cost, speed, and reliability.",
      "https://lucumr.pocoo.org/2025/7/3/tools/" },
    { "\xC2\xA7" "16", "Anthropic \xE2\x80\x94 Agent SDK", "Anthropic \xE2\x80\x94 Claude Agent SDK Engineering",
      "Why giving AI agents a terminal and native CLIs beats brittle GUI wrappers or custom API plumbing.",
      "https://www.anthropic.com/engineering/building-agents-with-the-claude-agent-sdk" },
    { "\xC2\xA7" "17", "Inception \xE2\x80\x94 Mercury", "Inception Labs \xE2\x80\x94 Mercury Diffusion LLMs",
      "Parallel diffusion language models generating 1,000+ tokens/sec on standard GPUs for real-time coding loops.",
      "https://www.inceptionlabs.ai/blog/introducing-mercury" },
    { "\xC2\xA7" "18", "Artificial Analysis", "Artificial Analysis \xE2\x80\x94 LLM Speed Leaderboard",
      "Independent throughput benchmarks tracking custom silicon and fast models pushing 1,000\xE2\x80\x93" "3,000+ tokens/sec.",
      "https://artificialanalysis.ai/leaderboards/models" },
};

static const site_man_igni_row_t k_sc_man_igni_rows[MANIFESTO_IGNI_ROW_COUNT] = {
    { "igni index",
      "Pure-C11 static map, outlines, semantic refs, call graphs, signal flow & #include graphs",
      IG_BENCH_INDEX_MS_STR },
    { "igni lint",
      "Token-aware design-system, build-time perf-smell & core isolation check (" IG_BENCH_LINT_FILES_STR " files)",
      IG_BENCH_LINT_MS_STR },
    { "igni check",
      "One-command build, strict lint, stress-text, dynamic perf-smell audit & contact sheet",
      IG_BENCH_CHECK_S_STR },
    { "igni verify",
      "Parallel viewport, font-size, Dark/Light WCAG & browser WASM parity matrix",
      IG_BENCH_VERIFY_FAST_S_STR },
    { "igni audit",
      "Stateful multi-route exploration, 0.0000% roundtrip diff, flicker & render-loop smell gates",
      IG_BENCH_AUDIT_EXPLORE_S_STR },
    { "igni ctl",
      "Playwright-grade live window automation, perf telemetry & filmstrips over a local socket",
      IG_BENCH_CTL_MS_STR },
    { "igni workbench",
      "Live inotify shared-library hot-reload studio with route preservation & live PERF badge",
      IG_BENCH_WB_RELOAD_MS_STR },
};

static const char *const k_sc_man_shipped[5] = {
    "Linux Wayland + Vulkan and freestanding WebAssembly (WebGPU + WebGL2)",
    "Direct-to-metal GPU images, single-source shaders, and lazy WebAssembly route chunks",
    IG_BENCH_COMPONENT_COUNT_STR " retained components, growable UTF-8 editor, 2D vectors, and native OS portals",
    IG_BENCH_AUDIT_RULE_COUNT_STR " deterministic WCAG 2.2 AA and geometric audit rules built into the runtime",
    "Unified igni CLI (" IG_BENCH_TOOL_COUNT_STR " subcommands in a single " IG_BENCH_IGNI_MUSL_STR " static musl binary)",
};

static const char *const k_sc_man_next[4] = {
    "Direct native macOS (Cocoa + Metal) and Windows (Win32 + D3D12 / Vulkan) backends",
    "Deterministic session replay, time-travel debugging, and a live signal/frame profiler",
    "Native OS screen-reader bridges (Linux AT-SPI2, Windows UIA, macOS NSAccessibility)",
    "Built-in i18n, BiDi/RTL layout mirroring, CJK/emoji typography, and centralized copy catalogs",
};

static const char *const k_sc_man_sc_titles[4] = {
    "Ahead-of-time native collapse",
    "Compiled native over the wire",
    "Native clients over sockets",
    "GPU-native desktop craft",
};

static const char *const k_sc_man_sc_bodies[4] = {
    "Bun 1.5 \xC2\xA7" "1 compiles JS and TypeScript straight to native executables, cutting real production tool CPU and memory by roughly 40%.",
    "Figma \xC2\xA7" "2 and Adobe Photoshop on the Web \xC2\xA7" "3 proved real C++ engines can ship directly into browser tabs via WebAssembly and GPU rendering.",
    "Phoenix LiveView Native \xC2\xA7" "4 pioneered pushing lightweight UI updates over the wire to real native views instead of sluggish WebViews.",
    "Native GPU-accelerated tools like Ghostty \xC2\xA7" "5 consistently beat Electron on input latency, memory usage, and frame pacing.",
};

static const site_title_body_t k_sc_man_c11_xp[3] = {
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

static const char *const k_sc_man_prose[18] = {
    /* 0: hero intro */
    "Building fast desktop software today usually forces a bad trade-off. "
    "Electron gives you modern layout and reactivity, then ships an entire browser and burns "
    "hundreds of megabytes of RAM just to draw a small utility. "
    "Established native toolkits like Qt and GTK drag in decades of accumulated tech debt, "
    "sprawling dependencies, and layers of legacy glue before you paint your first screen. "
    "Even newer systems-language toolkits trade one stack for another: hundreds of transitive "
    "packages, multi-megabyte binaries, and slow rebuild loops.",
    /* 1: pull quote */
    "\"Handmade shouldn't take years, modern shouldn't be bloated, strict shouldn't be slow, and AI shouldn't be slop.\"",
    /* 2: pull quote sub */
    "Stonebreak Labs \xC2\xB7 Igni brings fine-grained reactivity, GPU rendering, and automated verification down to plain C11.",
    /* 3: ch1 intro */
    "Web stacks did not win desktop software because HTML, JavaScript bundlers, and 150 MB "
    "browser runtimes were ideal engineering. They won because instant URL delivery beat installers, "
    "and maintaining separate Win32, Cocoa, GTK, and web codebases cost more than the Electron overhead. "
    "Today, that trade-off is shifting:",
    /* 4: ch1 outro */
    "WebAssembly turns the browser into a zero-install target for compiled native code, and better "
    "tooling lowers the cost of targeting real platform APIs directly. When one plain C11 codebase "
    "renders at 144 Hz on Vulkan and ships over HTTP in kilobytes of WebAssembly and WebGPU, "
    "the heavy JavaScript stack in between is no longer necessary.",
    /* 5: ch2 */
    "SolidJS \xC2\xA7" "6 proved that you never need to re-run component trees on every keystroke. "
    "Mount views once, then wire reactive signals straight to the exact leaf properties that depend on them. "
    "In C11, that model pairs naturally with Mike Acton's data-oriented Struct-of-Arrays layout \xC2\xA7" "7 "
    "and the Handmade ethos of explicit, predictable memory \xC2\xA7" "8. "
    "Every node, signal, and scope lives in a flat array addressed by a 32-bit generational handle. "
    "When a view closes, its scope frees all child nodes, listeners, timers, and allocations in one sweep. "
    "Stale callbacks cannot crash a live window.",
    /* 6: ch3 */
    "GPUI \xC2\xA7" "9 and Zed proved that a native GPU-first UI can match browser ergonomics while "
    "running far faster than Electron. We respect that work enormously. GPUI leads Igni today "
    "on cross-platform maturity across macOS, Windows, and Linux. Igni takes a different bet "
    "in plain ISO C11: zero crate bloat, instant rebuilds, a universal C ABI, and fine-grained leaf "
    "signals that skip layout altogether. The entire framework (retained core, Wayland and Vulkan "
    "backend, freestanding WebAssembly host, and all three GPU shader targets) measures "
    IG_BENCH_LOC_FRAMEWORK_STR " lines with zero external core dependencies. The pure-C11 core is "
    IG_BENCH_LOC_CORE_STR " lines. One engineer can read it in a day.",
    /* 7: ch3 gpui leads */
    "Battle-tested daily inside Zed across macOS, Windows, and Linux, with mature native OS integration and a rich Rust ecosystem.",
    /* 8: ch3 igni bets */
    IG_BENCH_CORE_WASM_RAW_STR " freestanding WebAssembly core (" IG_BENCH_CORE_WASM_BR_STR
    " Brotli), ~0.5 ms shared-library hot-reloading, direct C ABI for any language, and 0-layout leaf signals.",
    /* 9: ch4 */
    "Every custom UI language or template preprocessor adds friction. You inherit extra build "
    "steps, opaque compiler errors, broken debuggers, and another dialect for both engineers "
    "and coding agents to misread. Igni keeps every screen, component, and reactive binding "
    "in plain ISO C11 using designated initializers and a handful of small macros. Your compiler "
    "type-checks every prop, your debugger steps straight into layout code, and every standard "
    "C tool works out of the box.",
    /* 10: ch4 math intro */
    "The GPU renderer follows the same principle: skip multi-pass shadow atlases and fragile subpixel hacks, and handle depth and typography directly in two focused passes.",
    /* 11: ch4 shadows */
    "Evan Wallace's closed-form Gaussian integral \xC2\xA7" "10 evaluates smooth rounded-rectangle drop shadows in a single fragment pass. Zero offscreen blur targets and zero shadow atlas memory.",
    /* 12: ch4 text */
    "FreeType vertical-only hinting and native stem darkening \xC2\xA7" "11 pair with 4-phase horizontal positioning and linear-light coverage calibration. Text stays crisp on QD-OLED and WOLED panels with zero RGB fringing.",
    /* 13: ch5 */
    "Calling software \"safe\" when it leaks VRAM, clips labels, drops frames, or ships "
    "unreadable low-contrast text misses the point. Borrowing from SQLite's testing discipline "
    "\xC2\xA7" "12 and TigerBeetle's TigerStyle budgets \xC2\xA7" "13, verification belongs inside "
    "the build itself. W3C WCAG 2.2 and axe-core \xC2\xA7" "14 showed accessibility can be checked "
    "mechanically. Because Igni owns its layout solver and color tokens, the runtime runs "
    IG_BENCH_AUDIT_RULE_COUNT_STR " deterministic WCAG 2.2 AA and geometric checks on any live "
    "window in under a millisecond and outputs exact coordinates and contrast ratios as JSON.",
    /* 14: ch6 p1 */
    "As diffusion language models \xC2\xA7" "17, custom inference silicon \xC2\xA7" "18, "
    "and faster local models push code generation into thousands of tokens per second, "
    "an agent can write an entire UI component in a fraction of a second. If compiling, "
    "bundling, and booting a headless browser test harness still takes 10 to 30 seconds, "
    "the UI toolchain becomes the bottleneck and fast models spend most of their time waiting.",
    /* 15: ch6 p2 */
    "Both Armin Ronacher \xC2\xA7" "15 and Anthropic's agent engineering team \xC2\xA7" "16 "
    "noted that composable CLI tools beat heavy GUI wrappers and bloated MCP plumbing on token "
    "cost, speed, and reliability: text in, JSON out, self-describing via --help, and scriptable "
    "from any shell. Igni packs its entire toolchain into one " IG_BENCH_IGNI_MUSL_STR
    " static executable (igni) centered around igni workbench\xE2\x80\x94"
    "a live hot-reloading studio where humans and AI agents co-design in the same window with "
    "sub-2 ms reloads, live A/B scene-tree diffing, and inline review pins.",
    /* 16: ch7 closing */
    "Fast, readable, accessible software does not need hundreds of megabytes of runtime overhead. Plain C11, direct GPU rendering, and build-time checks are enough to ship native desktop and web apps from one codebase.",
    /* 17: verify_window.c */
    "/* Audit any live window in plain C11 (native Vulkan or WebAssembly) */\n"
    "static bool verify_ui_frame(ig_ctx_t *ctx, ig_win_t win) {\n"
    "    ig_layout_solve(ctx, win);\n"
    "    ig_audit_report_t rep;\n"
    "    ig_audit_report_init(&rep, ig_alloc_default());\n"
    "    bool clean = ig_audit_window(ctx, win, &rep);\n"
    "    /* Checks overflow, clipped text, overlapping siblings,\n"
    "       WCAG contrast ratios, and minimum hit-target sizes */\n"
    "    ig_audit_report_free(&rep);\n"
    "    return clean;\n"
    "}"
};

#define SC_HOME_CLI_CMD_(name, usage, cli_sum, site_sum)  "igni " #name,
#define SC_HOME_CLI_DESC_(name, usage, cli_sum, site_sum) (site_sum),
static const char *const k_sc_home_cli_cmd[IG_BENCH_TOOL_COUNT] = {
    IG_CLI_COMMANDS(SC_HOME_CLI_CMD_)
};
static const char *const k_sc_home_cli_desc[IG_BENCH_TOOL_COUNT] = {
    IG_CLI_COMMANDS(SC_HOME_CLI_DESC_)
};
#undef SC_HOME_CLI_CMD_
#undef SC_HOME_CLI_DESC_

#include "site_copy_extra.h"

#endif /* IGNI_FLAGSHIP_SITE_COPY_DATA_H */
