#ifndef IGNI_FLAGSHIP_SITE_COPY_EXTRA_H
#define IGNI_FLAGSHIP_SITE_COPY_EXTRA_H

/* ==================== 4. AI & Agent Component Wiki Data ==================== */

static const char *const k_sc_ai_chips[3] = {
    "Build a telemetry card",
    "Audit responsive layout",
    "Create a status badge",
};

static const char *const k_sc_ai_snippets[3] = {
    "/* Generated reactive telemetry card */\n"
    "CARD(.title = \"Frame Budget\", .elev = IG_ELEV_1) {\n"
    "    KV_ROW(.key = \"Layout\", .value = \"0 passes\", .tone = IG_TONE_SUCCESS);\n"
    "    PROGRESS_BAR(.label = \"GPU Load\", .value = load_sig, .tone = IG_TONE_ACCENT);\n"
    "}\n",
    "/* Responsive breakpoint layout verified across XS..XL */\n"
    "GRID(.cols = \"repeat(auto-fit, minmax(14rem, 1fr))\", .gap = rem(0.75f)) {\n"
    "    CARD(.title = \"Primary\", .elev = IG_ELEV_1) {\n"
    "        TEXT(\"Wraps cleanly at 310px and 200% zoom.\", .wrap = true);\n"
    "    }\n"
    "}\n",
    "/* Paint-only reactive status badge (0 layout passes on update) */\n"
    "ig_sig_str_t status = ig_tsig_str(ctx, \"Connected\");\n"
    "BADGE(.label_sig = status.sig, .tone = IG_TONE_SUCCESS);\n",
};

static const char *const k_sc_ai_titles[3] = {
    "telemetry_card.c",
    "responsive_grid.c",
    "status_badge.c",
};

static const char *const k_sc_ai_step0_chunks[3][6] = {
    {
        "data: {\"choices\":[{\"delta\":{\"content\":\"Planning a reactive telemetry card \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"with zero-layout signal updates. \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"Generating C11 code and verifying WCAG contrast...\"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"\\n```json\\n[{\\\"name\\\":\\\"generate_widget\\\",\\\"arguments\\\":{\\\"kind\\\":\\\"0\\\"}},{\\\"name\\\":\\\"run_wcag_audit\\\",\\\"arguments\\\":{\\\"route\\\":\\\"telemetry\\\"}}]\\n```\"}}]}\n\n",
        "data: [DONE]\n\n",
        NULL
    },
    {
        "data: {\"choices\":[{\"delta\":{\"content\":\"Checking rem breakpoints from 310px XS tiles \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"up to wide desktop viewports. \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"Generating an auto-fit CSS Grid snippet and running audit...\"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"\\n```json\\n[{\\\"name\\\":\\\"generate_widget\\\",\\\"arguments\\\":{\\\"kind\\\":\\\"1\\\"}},{\\\"name\\\":\\\"run_wcag_audit\\\",\\\"arguments\\\":{\\\"route\\\":\\\"grid\\\"}}]\\n```\"}}]}\n\n",
        "data: [DONE]\n\n",
        NULL
    },
    {
        "data: {\"choices\":[{\"delta\":{\"content\":\"Creating a paint-only status badge bound \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"directly to a typed ig_sig_str_t. \"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"Writing the C11 snippet and verifying contrast...\"}}]}\n\n",
        "data: {\"choices\":[{\"delta\":{\"content\":\"\\n```json\\n[{\\\"name\\\":\\\"generate_widget\\\",\\\"arguments\\\":{\\\"kind\\\":\\\"2\\\"}},{\\\"name\\\":\\\"run_wcag_audit\\\",\\\"arguments\\\":{\\\"route\\\":\\\"badge\\\"}}]\\n```\"}}]}\n\n",
        "data: [DONE]\n\n",
        NULL
    },
};

static const char *const k_sc_ai_step1_chunks[5] = {
    "data: {\"choices\":[{\"delta\":{\"content\":\"Done. Both tools completed in order: \"}}]}\n\n",
    "data: {\"choices\":[{\"delta\":{\"content\":\"click the code step row above to expand or copy the C11 snippet, \"}}]}\n\n",
    "data: {\"choices\":[{\"delta\":{\"content\":\"and notice the WCAG audit confirmed 0 defects across Dark and Light presets.\"}}]}\n\n",
    "data: [DONE]\n\n",
    NULL
};

static const site_comp_prop_t k_sc_ai_thread_props[9] = {
    { "agent",              "ig_agent_t *",      "required",         "Live scope-owned agent backing turns, prose signals, and tool steps." },
    { "assistant_label",    "const char *",      "\"Agent\"",        "Header label rendered above each assistant turn." },
    { "assistant_icon",     "ig_icon_t",         "IG_ICON_SPARKLES", "Vector icon rendered beside assistant_label." },
    { "empty_title",        "const char *",      "NULL",             "Heading displayed when turn_count == 0." },
    { "empty_desc",         "const char *",      "NULL",             "Supporting copy shown in the empty state." },
    { "chips / chip_count", "const char*const*", "NULL / 0",         "Quick-prompt action buttons shown in the empty state." },
    { "on_chip_click",      "callback",          "NULL",             "Invoked with (ctx, chip_idx, label, ud) when a prompt chip is clicked." },
    { "no_pin_bottom",      "bool",              "false",            "false keeps post-layout pin-to-bottom active until the reader scrolls up." },
    { "code_lang",          "ig_lang_t",         "IG_LANG_C11",      "Syntax highlighting language passed to child IG_TOOL_STEP drawers." },
};

static const site_comp_prop_t k_sc_ai_step_props[8] = {
    { "state / state_sig",   "ig_agent_step_state_t", "ACTIVE",       "Static or reactive i32 state: ACTIVE, DONE, WARN, or ERROR." },
    { "label / label_sig",   "const char * / str",    "\"Tool step\"","Single-line ellipsizing step description with automatic tooltip." },
    { "metric / metric_sig", "const char * / str",    "NULL",         "Right-aligned monospace metric badge (e.g. \"0 issues\", \"42 ms\")." },
    { "code_title",          "const char *",          "\"code\"",     "Header title shown inside the collapsible code drawer." },
    { "code / code_sig",     "const char * / str",    "NULL",         "Static or live-streaming source code displayed in the drawer." },
    { "expanded / _sig",     "bool / bool sig",       "false",        "Controls drawer disclosure state; clicking or Enter/Space toggles." },
    { "streaming_sig",       "ig_sig_t (bool)",       "IG_SIG_NULL",  "true renders a pin-to-bottom live stream box; false renders IG_CODE_BLOCK." },
    { "lang",                "ig_lang_t",             "IG_LANG_C11",  "Syntax highlighting language when the final code block is shown." },
};

static const site_comp_prop_t k_sc_ai_composer_props[9] = {
    { "agent",               "ig_agent_t *", "NULL",                   "Auto-binds busy_sig, tok_rate_sig, ig_agent_send, and ig_agent_cancel." },
    { "doc",                 "ig_doc_t",     "auto-created",           "Optional caller-owned gap-buffer document; scope-owned if omitted." },
    { "placeholder",         "const char *", "\"Message the agent...\"","Hint copy displayed inside the soft-wrapping IG_TEXTAREA." },
    { "send_label / stop",   "const char *", "\"Send\" / \"Stop\"",    "Button text swapped reactively when busy_sig flips." },
    { "min_rows / max_rows", "uint32_t",     "2u / 5u",                "Auto-grow row bounds before internal vertical scrolling activates." },
    { "hide_tok_rate",       "bool",         "false",                  "Hides the fixed-box paint-only tok/s readout in the footer row." },
    { "mount_banner_slot",   "ig_mount_fn",  "NULL",                   "Optional contextual banner mounted directly above the composer card." },
    { "mount_left_slot",     "ig_mount_fn",  "NULL",                   "Optional footer accessory slot on the left (e.g. model picker or reset)." },
    { "on_send / on_cancel", "callbacks",    "agent methods",          "Optional overrides when custom pre-processing or transport routing is needed." },
};

static const site_comp_prop_t k_sc_ai_agent_props[9] = {
    { "ig_agent_create",      "ig_agent_t *",   "scope-owned",  "Creates an agent bound to the active ig_scope_t (auto-cancels and frees on dispose)." },
    { "send_request",         "transport fn",   "required",     "Pluggable HTTP/fetch/mock callback receiving OpenAI JSON body + monotonic req_token." },
    { "cancel_request",       "cancel fn",      "NULL",         "Aborts any in-flight transport request when ig_agent_cancel() or scope dispose runs." },
    { "tools / tool_count",   "ig_agent_tool_t*","NULL / 0",    "Registered pure-C11 tools with JSON Schema parameters and execute callbacks." },
    { "ig_agent_send",        "bool",           "starts turn",  "Appends user + assistant turns, serializes history, and invokes send_request." },
    { "ig_agent_feed_sse",    "void",           "1B..64KB",     "Feeds arbitrary SSE, NDJSON, or JSON byte slices; suppresses inline tool envelopes." },
    { "ig_agent_feed_eof",    "void",           "ends step",    "Finalizes stream, dispatches native or inline tool calls, or completes the turn." },
    { "ig_agent_tool_finish", "void",           "re-entrant",   "Appends role:\"tool\" result JSON and advances the multi-step tool loop." },
    { "ig_agent_add_step",    "uint32_t",       "timeline row", "Adds a reactive IG_TOOL_STEP row with optional expandable code drawer to a turn." },
};

static const char *const k_sc_ai_ref_codes[4] = {
    "CHAT_THREAD(\n"
    "    .agent           = app->agent,\n"
    "    .assistant_label = \"Igni Agent\",\n"
    "    .empty_title     = \"Ask the agent\",\n"
    "    .chips           = k_prompts, .chip_count = 3u,\n"
    "    .on_chip_click   = on_prompt_chip, .ud = app,\n"
    "    .h               = grow(1.0f),\n"
    ");",

    "TOOL_STEP(\n"
    "    .state_sig    = step_state.sig,\n"
    "    .label        = \"patch_file(main.c)\",\n"
    "    .metric       = \"+14 / -2\",\n"
    "    .code_title   = \"main.c\",\n"
    "    .code_sig     = step_code.sig,\n"
    "    .expanded_sig = step_open.sig,\n"
    "    .lang         = IG_LANG_C11,\n"
    ");",

    "CHAT_COMPOSER(\n"
    "    .agent           = app->agent,\n"
    "    .placeholder     = \"Describe a UI change...\",\n"
    "    .min_rows        = 2u, .max_rows = 5u,\n"
    "    .mount_left_slot = mount_model_picker,\n"
    "    .ud              = app,\n"
    ");",

    "ig_agent_tool_t tools[1] = {\n"
    "    { .name = \"audit_ui\", .description = \"Run WCAG audit\", .execute = on_audit, .ud = app },\n"
    "};\n"
    "ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){\n"
    "    .system_prompt  = \"You are a concise C11 UI engineer.\",\n"
    "    .endpoint       = \"http://localhost:11434/v1/chat/completions\",\n"
    "    .model          = \"qwen2.5-coder:7b\",\n"
    "    .tools          = tools, .tool_count = 1u,\n"
    "    .send_request   = host_post_sse,\n"
    "    .cancel_request = host_abort_sse,\n"
    "    .ud             = app,\n"
    "});"
};

/* ==================== 5. Benchmarks Tables & Footnotes ==================== */

static const char *const k_sc_bench_mr[12 * 3] = {
    "100,000-Node Scene Mount",    IG_BENCH_MOUNT_MS_STR,   "Builds 100,000 UI nodes in " IG_BENCH_MOUNT_RAM_STR " RAM (" IG_BENCH_MOUNT_BYTES_NODE_STR "/node)",
    "100,000-Node Initial Layout", IG_BENCH_LAYOUT_MS_STR,  "Solves full Flexbox and CSS Grid geometry from scratch",
    "Single-Branch Layout Update", IG_BENCH_SUBTREE_MS_STR, "Only recalculates the " IG_BENCH_SUBTREE_VISITS_STR " changed nodes out of 100,000",
    "Paint-Only Signal Update",    IG_BENCH_PAINT_NS_STR,   "Changing a color, opacity, or slider skips layout completely (0 layout passes)",
    "100,000-Row Virtual Scroll",  IG_BENCH_VSCROLL_US_STR, "Scrolls 100,000 rows while mounting only ~" IG_BENCH_VSCROLL_MOUNTED_STR " visible rows",
    "Render Plan Compile",         IG_BENCH_RENDER_PLAN_US_STR, "Cached vectors and culling keep CPU frame prep under 0.01 ms",
    "Core Engine",                 IG_BENCH_CORE_WASM_BR_STR " Brotli", "Headless pure-C11 core (zero OS/GPU deps)",
    "Hello App (Tree-Shaken)",     IG_BENCH_HELLO_WASM_BR_STR " Brotli / " IG_BENCH_HELLO_LINUX_STR, "C linker strips unused widgets automatically",
    "Showcase First Load (All " IG_BENCH_COMPONENT_COUNT_STR " Widgets)", IG_BENCH_SITE_WASM_BR_STR " Brotli + " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " chunks", "Full-framework shell for live Studio + " IG_BENCH_SITE_CHUNK_COUNT_STR " lazy route chunks",
    "Showcase Native (Linux)",     IG_BENCH_SITE_LINUX_STR, "Single self-contained Wayland+Vulkan binary",
    "Idle Discrete GPU Memory",    "0 MiB",                  "Zero discrete GPU memory used while idle on hybrid laptops",
    "Dark <-> Light Roundtrip",    "0.0000%",                "Dark -> Light -> Dark restores every pixel bit-identically",
};

static const char *const k_sc_bench_tr[6 * 4] = {
    "Cold Toolchain Build / Install",
    IG_BENCH_IGNI_BUILD_CELL_STR,
    "npm install + Playwright browsers: 30-90 s (400+ MB)",
    "~50-100x faster, ~1,500x smaller",

    "Design-System & Hygiene Lint",
    IG_BENCH_LINT_CELL_STR,
    "ESLint + TypeScript check: 2-12 s",
    "~150-900x faster",

    "Offline API Docs & Schema Query",
    IG_BENCH_DOC_SCHEMA_CELL_STR,
    "Browser docs or MCP server startup: 1-5 s",
    "~500-2,500x faster, 100% offline",

    "Responsive + WCAG Layout Matrix",
    IG_BENCH_VERIFY_CELL_STR,
    "Headless browser visual & a11y matrix: 30-180 s",
    "~30-160x faster, warm worker pool",

    IG_BENCH_EXPLORE_ROUTES_STR "-Route Stateful Audit + Diff",
    IG_BENCH_AUDIT_CELL_STR,
    "Playwright + axe-core E2E suite: 45-180 s",
    "~7-28x faster, zero test scripts",

    "Live UI Hot-Reload",
    IG_BENCH_WB_RELOAD_CELL_STR,
    "Storybook / Vite / Cargo rebuild: 2-15 s",
    "Instant route-preserving reload",
};

static const char *const k_sc_bench_cr[7 * 4] = {
    "Public C11 Headers",
    "Core scene, signal, layout, text, component, and backend ABI headers (include/igni/)",
    "0 (ISO C11)",
    IG_BENCH_LOC_HEADERS_STR,

    "Pure ISO C11 Core",
    "Retained scene graph, signals, Flexbox/Grid, events, text editor, " IG_BENCH_COMPONENT_COUNT_STR " components, 2D vectors, WCAG auditor",
    "0 (ISO C11)",
    IG_BENCH_LOC_CORE_STR,

    "Native Linux Backend",
    "Direct Wayland multi-window & popup client, Vulkan 4x MSAA renderer, FreeType/HarfBuzz text atlas",
    "System libs",
    IG_BENCH_LOC_NATIVE_STR,

    "Browser WASM Backend",
    "Freestanding wasm32 glue, minimal libc, WebGPU/WebGL2 browser host, and WAI-ARIA bridge",
    "0",
    IG_BENCH_LOC_WASM_STR,

    "GPU Shaders (3 Targets)",
    "Analytical SDF shadows, Kawase blur, 2D vectors, and custom canvases in GLSL 450, WGSL, and GLSL ES 3.00",
    "0",
    IG_BENCH_LOC_SHADERS_STR,

    "Framework Total",
    "Complete engine, both native & browser backends, and all three GPU shader targets",
    "0 in core",
    IG_BENCH_LOC_FRAMEWORK_STR,

    "igni CLI Toolchain (tools/)",
    "Single unified pure-C11 binary (" IG_BENCH_TOOL_COUNT_STR " subcommands): index, init, build, run, workbench, check, lint, verify, audit, ctl, doc, doctor, schema, shader, learn",
    "0 (" IG_BENCH_IGNI_MUSL_STR " static musl)",
    IG_BENCH_LOC_TOOLS_STR,
};

static const char *const k_sc_bench_copy[15] = {
    /* 0: header subtext */
    "Measured directly from our C11 benchmark binary, stripped native Linux builds, and WebAssembly builds \xE2\x80\x94 plus live stress tests and honest peer framework comparisons.",
    /* 1: toolchain intro */
    "One " IG_BENCH_IGNI_MUSL_STR " static C11 binary (igni) packs all " IG_BENCH_TOOL_COUNT_STR
    " subcommands \xE2\x80\x94 replacing hundreds of megabytes of indexers, bundlers, Playwright, Storybook, and axe-core with "
    "igni index (" IG_BENCH_INDEX_MS_STR "), igni build (" IG_BENCH_BUILD_HELLO_STR "), igni workbench --live (" IG_BENCH_WB_RELOAD_MS_STR " .so swap), and 1-command igni check --stress-text (" IG_BENCH_CHECK_S_STR ") straight on native metal.",
    /* 2: toolchain footnote */
    "Igni CLI timings are measured live on Linux x86_64 (" IG_BENCH_DATE_UTC "). "
    "Typical Stack ranges reflect standard ecosystem times for Playwright, ESLint, Vite, Storybook, and Cargo.",
    /* 3: codebase intro */
    "The entire framework\xE2\x80\x94" "core engine, native Linux and WebAssembly backends, and all three GPU shader targets\xE2\x80\x94"
    "is " IG_BENCH_LOC_FRAMEWORK_STR " lines with zero external core dependencies. "
    "The core itself is " IG_BENCH_LOC_CORE_STR " lines, small enough for one engineer to read in a day.",
    /* 4: codebase footnote */
    "Framework and unified igni CLI combined total " IG_BENCH_LOC_COMBINED_STR
    " lines across headers, core, backends, shaders, web host, and CLI tools (excluding example apps and tests). "
    "Measured " IG_BENCH_DATE_UTC ".",
    /* 5: accordion measurement details */
    "Core Engine: " IG_BENCH_CORE_WASM_BR_STR " Brotli. Tree-shaken Hello: " IG_BENCH_HELLO_WASM_BR_STR " Brotli (" IG_BENCH_HELLO_WEB_TOTAL_BR_STR
    " with host + shaders) / " IG_BENCH_HELLO_LINUX_STR " Linux. Full-framework Showcase: " IG_BENCH_SITE_WASM_BR_STR
    " Brotli first load exporting all " IG_BENCH_COMPONENT_COUNT_STR " widgets for live Studio + " IG_BENCH_SITE_CHUNK_COUNT_STR
    " lazy route chunks (" IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " Brotli each) / " IG_BENCH_SITE_LINUX_STR
    " single Linux binary. Optional cc.wasm (" IG_BENCH_STUDIO_TOTAL_BR_STR " Brotli) loads only on Compile & Run. Measured " IG_BENCH_DATE_UTC ".",
    /* 6: suite footnote */
    "Linux x86_64 median of 3 (" IG_BENCH_DATE_UTC "). Hello is tree-shaken (" IG_BENCH_HELLO_WASM_BR_STR " br / " IG_BENCH_HELLO_LINUX_STR
    "); Showcase exports all " IG_BENCH_COMPONENT_COUNT_STR " widgets for live Studio (" IG_BENCH_SITE_WASM_BR_STR " br first load + "
    IG_BENCH_SITE_CHUNK_COUNT_STR " lazy chunks " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " br; "
    IG_BENCH_SITE_LINUX_STR " Linux).",
    /* 7..14: v0.5.0 SDK cards & live runner copy */
    "Consumer SDK Release Builds (igni build --release)",
    "Cross-module FatLTO + dead-code stripping via libigni_release.a \xE2\x80\x94 unused widgets, layout modes, and dev overlays strip to 0 B.",
    "WebAssembly SIMD128, Bulk-Memory & Binaryen",
    "Freestanding wasm32 compiled with native memory.copy/fill, 128-bit SIMD (~3x faster render-plan prep), and wasm-opt -Oz --converge.",
    "Drives a live mounted node through 10,000 signal updates and measures ig_layout_solve() directly on your machine.",
    "Scroll 100,000 rows while Igni mounts only the ~20 rows currently on screen.",
    "Ready - click 'Run 10,000-Signal Reactive Flush' to benchmark live.",
    "Ready - click 'Mount & Dispose 1,000 Retained Nodes' to measure SoA pools."
};

/* ==================== 6. Home Hero, CLI Catalog, Craft & AI Agent Copy ==================== */

static const site_title_body_t k_sc_home_cli_loops[3] = {
    {
        "Blueprints & Static C11 Analysis",
        "`igni init --blueprint` scaffolds ready-to-run `<igni/short.h>` apps, while `igni index` runs single-pass C11 static analysis (`map`, `outline`, `refs`, `callers`/`callees`, `signals`, `includes`) straight from disk with zero daemon.",
    },
    {
        "Fast Builds & Detached Studio",
        "`igni build` compiles native Linux and freestanding WebAssembly in " IG_BENCH_BUILD_HELLO_STR ", while `igni workbench --detach` hot-reloads views in " IG_BENCH_WB_RELOAD_MS_STR " with live breakpoints, review pins, a live `PERF` cycle badge, and A/B diffs.",
    },
    {
        "One-Command Perf & WCAG Gate",
        "`igni check` runs build, strict lint (including build-time effect-cycle & hover-alpha checks), hostile text wrapping, runtime hover-flash/idle-wakeup/thrash gates, auto-discovered `refs/<app>` visual diffs, and multi-route WCAG audits in " IG_BENCH_CHECK_S_STR ".",
    },
};

static const char *const k_sc_home_copy[36] = {
    /* 0: hero H1 */
    "Modern UI. Native speed. Zero deps.",
    /* 1: hero body */
    "Everything a modern UI stack needs in one pure-C11 library and static CLI: "
    "reactive components, Flexbox & Grid, GPU shaders, live hot-reload, automated verification, "
    "and WCAG 2.2 AA auditing \xE2\x80\x94 shipping native desktop and WebAssembly with zero runtime.",
    /* 2: agent prompt */
    "Read https://igni.stonebreak.dev/llms.txt, then help me build and verify a pure-C11 Igni app "
    "using igni index, igni build, igni workbench --live, and igni check.",
    /* 3: CLI section intro */
    "Compiles from scratch in " IG_BENCH_IGNI_BUILD_S_STR
    " into one static, zero-dependency " IG_BENCH_IGNI_MUSL_STR
    " binary \xE2\x80\x94 replacing separate indexers, bundlers, Storybook, linters, Playwright, and axe-core with zero Node and zero Python. "
    "Index projects in milliseconds, build and hot-reload views in place, and verify every route and overlay in one command.",
    /* 4: Quickstart shell snippet */
    "igni init my_app --blueprint ide-inspector && igni index my_app\n"
    "igni index signals my_app && igni workbench my_app --detach\n"
    "igni check my_app --stress-text --screenshots-dir /tmp/chk",
    /* 5: Craft section intro */
    "Every surface, glyph, and signal update is built from first principles for 144 Hz clarity on desktop and browser GPUs alike.",
    /* 6: Craft card 1 */
    "Stepped tonal tiers, curved top specular rims, analytical drop shadows, and frosted blur composite in linear light so overlays stay crisp over live scrolling content.",
    /* 7: Craft card 2 */
    "Spacing-locked four-phase glyphs automatically choose 3x linear-light RGB/BGR subpixel AA on standard-DPI LCDs and pure 0-LSB grayscale on OLED, HiDPI, and translucent surfaces with identical wrapping and stroke weight.",
    /* 8: Craft card 3 */
    "Views mount once into flat C arrays. Updating a color, slider, opacity, or theme touches only the bound leaf node and skips layout completely, while closing a view frees its entire scope in one sweep.",
    /* 9: AI agents card subtext */
    "All " IG_BENCH_TOOL_COUNT_STR " igni commands return compact TOON (`--json` opt-in) offline in milliseconds and ship with "
    IG_BENCH_SKILL_COUNT_STR " built-in Agent Skills \xE2\x80\x94 so coding agents analyze C11 call graphs and signal flow, build cleanly, and verify every route in Workbench or CI without guessing.",
    /* 10..13: Blackhole stage a11y */
    "Jump to Beat 1: Igni footprints in focus",
    "Jump to Beat 2: Native toolkits GPUI and Qt 6",
    "Jump to Beat 3: Electron gravity well",
    "Jump to Beat 4: node_modules black hole singularity",
    /* 14..20: Blackhole row names */
    "Hello App \xC2\xB7 WASM",
    "Hello App \xC2\xB7 Linux",
    "Showcase Shell \xC2\xB7 WASM",
    "Showcase App \xC2\xB7 Linux",
    "GPUI \xC2\xB7 Rust",
    "Qt 6 \xC2\xB7 C++ / QML",
    "Electron \xC2\xB7 Chromium",
    /* 21..27: Blackhole row badges */
    "tree-shaken \xC2\xB7 " IG_BENCH_HELLO_WASM_BR_STR " br",
    "tree-shaken \xC2\xB7 Wayland+Vulkan",
    IG_BENCH_SITE_WASM_BR_STR " br + " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " chunks",
    "single native binary",
    "Rust + Blade",
    "",
    "",
    /* 28..35: Blackhole debris labels */
    "node_modules/",
    "500+ MB",
    "1,428 pkgs",
    "webpack",
    "is-odd",
    "chromium.bin",
    "v8_snapshot.blob",
    "babel-core"
};

/* ==================== 7. Docs Demos, Icon Names & Music Player Lyrics ==================== */

static const char *const k_sc_docs_cmds[4] = {
    "igni index my_app && igni index refs .portal_root my_app",
    "igni build my_app && igni build my_app --wasm --release",
    "igni workbench my_app --live",
    "igni check my_app --stress-text",
};

static const char *const k_sc_docs_descs[4] = {
    "Maps files, routes, and shaders (" IG_BENCH_INDEX_MS_STR "), then runs pure-C11 static analysis (`outline`, `refs`, `callers`/`callees`, `signals`, `includes`) straight from disk with zero daemon.",
    "Compiles native Linux binaries (" IG_BENCH_BUILD_HELLO_STR ") and freestanding WebAssembly, discovering local C files, compiling shaders, and splitting lazy route chunks automatically.",
    "Opens a native Workbench studio with " IG_BENCH_WB_RELOAD_MS_STR " .so hot-reload, live PERF cycle badge, responsive breakpoints, Element Inspector, and side-by-side A/B variant comparison.",
    "Builds, runs strict lint (" IG_BENCH_LINT_MS_STR "), stress-tests text wrapping, audits WCAG + runtime perf smells, auto-diffs against refs/<app>, and saves contact_sheet.png (" IG_BENCH_CHECK_S_STR ").",
};

static const char *const k_sc_docs_br[4 * 4] = {
    "Core Engine",         "Headless pure C11",        "Zero OS/GPU deps",   IG_BENCH_CORE_WASM_BR_STR " br (" IG_BENCH_CORE_WASM_RAW_STR " raw)",
    "Hello (Tree-Shaken)", "Wayland+Vulkan / WebGPU",  "System / Browser",   IG_BENCH_HELLO_WASM_BR_STR " br / " IG_BENCH_HELLO_LINUX_STR " Linux",
    "Multi-Route Web",     "ROUTER + " IG_BENCH_SITE_CHUNK_COUNT_STR " lazy chunks", "All " IG_BENCH_COMPONENT_COUNT_STR " widgets", IG_BENCH_SITE_WASM_BR_STR " br + " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " chunks",
    "Static igni CLI",     "Headless static musl",     "Zero runtime deps",  IG_BENCH_IGNI_MUSL_STR " (all " IG_BENCH_TOOL_COUNT_STR " tools)",
};

static const char *const k_sc_docs_srcs[2] = {
    "#include <igni/short.h>\n"
    "MOUNT_WIN(ctx, win) {\n"
    "    SLIDER(.label = \"Gain\", .value = s->gain.sig);\n"
    "    DIVIDER();\n"
    "    ROW(.w = pct(100), .align_x = IG_SPACE_BETWEEN) {\n"
    "        TOGGLE(.label = \"Live\", .checked = s->live.sig);\n"
    "        BUTTON(.label = \"Reset 50%\", .on_click = on_reset);\n"
    "    }\n"
    "}",

    "#include <igni/igni.h>\n"
    "IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
    "    IG_SLIDER(&(ig_slider_t){ .label = \"Gain\", .value = s->gain.sig });\n"
    "    IG_ROW(&(ig_row_t){ .w = ig_pct(100), .align_x = IG_SPACE_BETWEEN }) {\n"
    "        IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = \"Live\", .checked = s->live.sig });\n"
    "        IG_BUTTON(&(ig_btn_t){ .label = \"Reset 50%\", .on_click = on_reset });\n"
    "    }\n"
    "}"
};

static const char *const k_sc_icon_names[70] = {
    "IG_ICON_PLUS", "IG_ICON_MINUS", "IG_ICON_CLOSE", "IG_ICON_CHECK",
    "IG_ICON_CHEVRON_RIGHT", "IG_ICON_CHEVRON_DOWN", "IG_ICON_SEARCH", "IG_ICON_SETTINGS",
    "IG_ICON_SUN_MOON", "IG_ICON_PLAY", "IG_ICON_PAUSE", "IG_ICON_FOLDER",
    "IG_ICON_FILE", "IG_ICON_CODE", "IG_ICON_INFO", "IG_ICON_WARNING",
    "IG_ICON_ERROR", "IG_ICON_SUN", "IG_ICON_MOON", "IG_ICON_TERMINAL",
    "IG_ICON_SLIDERS", "IG_ICON_LAYERS", "IG_ICON_SPARKLES", "IG_ICON_COPY",
    "IG_ICON_WINDOW", "IG_ICON_MENU", "IG_ICON_CHEVRON_UP", "IG_ICON_CHEVRON_LEFT",
    "IG_ICON_ARROW_RIGHT", "IG_ICON_EXTERNAL_LINK", "IG_ICON_EYE", "IG_ICON_ZAP",
    "IG_ICON_MESSAGE", "IG_ICON_STOP", "IG_ICON_SKIP_PREV", "IG_ICON_SKIP_NEXT",
    "IG_ICON_SHUFFLE", "IG_ICON_REPEAT", "IG_ICON_REPEAT_ONE", "IG_ICON_VOLUME",
    "IG_ICON_VOLUME_LOW", "IG_ICON_VOLUME_MUTE", "IG_ICON_RADIO", "IG_ICON_QUEUE",
    "IG_ICON_LYRICS", "IG_ICON_EQUALIZER", "IG_ICON_MIC", "IG_ICON_MIC_OFF",
    "IG_ICON_HEART", "IG_ICON_HEART_FILL", "IG_ICON_THUMB_UP", "IG_ICON_STAR",
    "IG_ICON_PIN", "IG_ICON_MORE_HORIZ", "IG_ICON_MORE_VERT", "IG_ICON_MAXIMIZE",
    "IG_ICON_MINIMIZE", "IG_ICON_GLOBE", "IG_ICON_CALENDAR", "IG_ICON_CLOCK",
    "IG_ICON_CLOUD", "IG_ICON_WIFI", "IG_ICON_BLUETOOTH", "IG_ICON_BATTERY",
    "IG_ICON_CPU",
    "IG_ICON_THUMB_UP_FILL", "IG_ICON_THUMB_DOWN", "IG_ICON_THUMB_DOWN_FILL",
    "IG_ICON_STAR_FILL", "IG_ICON_PIN_FILL"
};

static const char *const k_sc_swamp_lyrics[5][5] = {
    {
        "0:24  Rain traces copper along the highway glass",
        "0:58  Headlights split the sodium mist in two",
        "1:54  Linear light holds steady at one-forty-four",
        "2:42  Sub-bass settles beneath the quiet city grid",
        "3:36  Everything slows until only the skyline hums"
    },
    {
        "0:18  Warm tape hiss blooms through the dark console",
        "1:04  Concentric amber grooves catch the desk lamp",
        "1:52  Brass chords lean softly into the room",
        "2:55  A steady pendulum holds the nocturnal pulse",
        "4:10  Vinyl crackle fades into midnight silence"
    },
    {
        "0:15  Clear harmonic rings ripple across deep water",
        "0:52  Cello harmonics echo off frosted panels",
        "1:38  Teal caustics drift over slate and stone",
        "2:24  Every overtone breathes without a single clip",
        "3:18  Still surface mirrors the winter sky"
    },
    {
        "0:20  Sharp ruby beams refract through the prism",
        "1:02  Clockwork percussion locks to the vblank edge",
        "1:48  Low synth arpeggios climb in clean fifths",
        "2:38  Zero jitter between the kick and the shimmer",
        "3:44  Final chord resolves into obsidian calm"
    },
    {
        "0:22  Striped coral sun rests on the vector grid",
        "1:08  Warm chorus pads stretch toward the coast",
        "1:56  Arpeggiated chrome glints across the horizon",
        "2:50  Distant thunder rolls behind the skyline",
        "4:02  Amber afterglow lingers past midnight"
    }
};

static const char *const k_sc_cw_copy[52] = {
    /* 0..5: Component Wiki overview */
    "Build Your Own Components",
    "Create reusable widgets and layout wrappers in plain C that share the same named-option ergonomics, reactive signals, and automatic theming as Igni's " IG_BENCH_COMPONENT_COUNT_STR " built-in controls.",
    "Package any group of elements behind a plain C options struct with sensible defaults and clean named arguments.",
    "Build reusable panels, toolbars, and frames that wrap any children nested inside a caller's block.",
    "Attach tooltips, click handlers, context menus, or scoped accent colors to any widget without bloating its options.",
    "Filter all " IG_BENCH_COMPONENT_COUNT_STR " retained components by keyword or category, then click any card for live playgrounds and C11 API docs.",
    /* 6..14: Text inputs, textarea & sticky demo copy */
    "Click anywhere to place the cursor, type, select words, or press Clear.",
    "Supports double-click word select, triple-click line select, drag select, clipboard, and coalesced Undo/Redo.",
    "Compact terminal strip with built-in shell syntax highlighting, horizontal scroll, and one-click copy feedback.",
    "igni verify --bin ./bin/igni-site --view default: --fonts 12,16,20",
    "Click the copy icon on the right to copy the command to your clipboard.",
    "Read-only syntax-highlighted block supporting drag selection and Ctrl+C.",
    "/* Drag-select any line and press Ctrl+C */\n"
    "ig_audit_report_t rep;\n"
    "ig_audit_report_init(&rep, ig_alloc_default());\n"
    "bool ok = ig_audit_window(ctx, win, &rep);",
    "Proportional UTF-8 gap-buffer input growing smoothly from 3 to 6 rows before scrolling. Press Ctrl+Enter to submit.",
    "Scroll inside the container below \xE2\x80\x94 each header pins to the top and pushes smoothly upward when the next section arrives (0 extra scroll layout passes).",
    /* 15..17: Sticky section titles */
    "Section A \xE2\x80\x94 Retained Core Engine",
    "Section B \xE2\x80\x94 Linear GPU Pipeline",
    "Section C \xE2\x80\x94 Native DevTools & CLI",
    /* 18..29: Sticky section items (3 x 4) */
    "SoA generational handles (ig_node_t / ig_scope_t)",
    "3-state diamond-glitch-free reactive signals & memos",
    "Flexbox, Flex-Wrap & W3C iterative minmax CSS Grid",
    "Capture -> Target -> Bubble live-geometry event router",
    "Linear RGBA16F compositing with OLED 4-phase CIE L*",
    "Analytical single-quad erf SDF shadows & inner top rims",
    "Pooled Dual Kawase frosted backdrop blur & 2D vectors",
    "Single-source GLSL 450 shaders -> SPIR-V, WGSL & WebGL2",
    "igni index: pure-C11 static analysis (refs, callers, signals, includes)",
    "igni build: sub-second -O0 native, --mod & --wasm builds",
    "igni workbench --live: " IG_BENCH_WB_RELOAD_MS_STR " .so hot-reload & A/B diffs",
    "igni check --stress-text: 1-shot audit + contact sheet",
    /* 30..31: Layout & Nav subtitles */
    "IG_NAV_MENU renders inline tabs on wide screens and swaps automatically to an accessible Hamburger popover below collapse_rem.",
    "Tabs feature a built-in gliding active indicator and Accordions expand smoothly while snapping cleanly under reduced motion.",
    /* 32..47: Component playgrounds, shaders, AI, manifesto & home playground copy */
    "Single-source GLSL 450 compiled at build time into SPIR-V, WebGPU WGSL, and WebGL2 via igni shader compile. Click the canvas or toggle Play/Pause and sliders to update u_params with 0 layout passes.",
    "Edit single-source GLSL 450 and press Compile & Run (or Ctrl+Enter). Compiles in-memory to WebGPU WGSL & WebGL2 in WASM and to SPIR-V via glslc natively; sliders update u_params[0].xyz with 0 layout passes.",
    "Click a quick-prompt chip or send any message. A scope-owned ig_timer drips OpenAI SSE chunks and an inline JSON tool call into ig_agent_feed_sse() with zero external server.",
    "Pick a quick prompt below or type in the composer to watch mid-stream tool-call suppression, chronological tool steps, and expandable C11 code drawers.",
    "Hover any row to reveal trailing actions with 0 layout shift, right-click for a keymap-generated context menu, or press F2 / double-click the inline rename bar.",
    "Auto-fits columns at min_col_rem = 9.5rem while mounting only O(visible) cell scopes. Supports Click, Ctrl+Click, Shift+Click range, Ctrl+A, and 2D Arrow keys.",
    "Drag Rise (rem) or pick a preset to bend shaped UTF-8 glyphs along an exact circular arc across Vulkan, WebGPU, and WebGL2.",
    "IG_ALIGN_BASELINE locks mixed-scale runs onto one typographic baseline; OpenType .tabular_nums stops proportional counters from jittering.",
    "Latin  \xC2\xB7  \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E  \xC2\xB7  \xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4  \xC2\xB7  \xD0\x9A\xD0\xB8\xD1\x80\xD0\xB8\xD0\xBB\xD0\xBB\xD0\xB8\xD1\x86\xD0\xB0  \xC2\xB7  \xF0\x9F\x94\xA5 \xE2\x9A\xA1 \xF0\x9F\x8E\xA8 \xF0\x9F\xA7\xAD",
    "Backticked tokens render at 88% optical scale with reserved pill insets. Click any linked chip below to inspect its signature.",
    "Click any column header to sort ascending/descending, drag header dividers to resize columns, or jump straight to row #50,000 / #100,000 with O(visible) pooled rows.",
    "Streams shadows, gradients, cubic Bezier cables, dashed active paths, shaped text, and hit regions straight into ig_render_plan_t with 0 per-frame heap allocations.",
    "Pill-circle transport controls with reactive icon_sig / active_sig plus a custom 24x24 .on_paint_vec prism scaled cleanly via IG_STROKE_VIEWBOX.",
    "Label-less inline scrub rail with .buffered_sig fill, .a11y_label decoupling, and user-only .on_input / .on_commit callbacks.",
    "Executes ig_audit_window() right now on the live page you are reading. Checks overflow, clipped text, overlapping siblings, hit targets, and contrast.",
    "A real C11 compiler runs locally right here \xE2\x80\x94 edit the code below to compile and hot-swap live GPU UI in milliseconds, with zero server.",
    "Patched studio.c for all %u open review %s with responsive wrapping and live status progress, verified 0 WCAG issues at XS, and resolved every pin in the Workbench.",
    "Applied semantic Stonebreak tokens and >= 24px wrapping controls; live stage audit now reports 0 WCAG issues across XS and Full widths.",
    "Trigger every frosted overlay, cascading menu, toast, tooltip, and keyboard nav overlay directly below.",
    "Tab cycles strictly inside this frosted dialog. Press Escape or click Close Modal to restore focus."
};

#endif /* IGNI_FLAGSHIP_SITE_COPY_EXTRA_H */
