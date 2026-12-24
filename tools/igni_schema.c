#include "igni_cmds.h"
#include "../examples/flagship_site/site_benchmarks_data.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * igni schema — Machine-Readable Queryable JSON Design System & 56-Component Catalog
 *
 * Emits strict RFC 8259 JSON for AI coding agents, IDEs, and automated tooling.
 *
 * Usage:
 *   igni schema [--compact|--json]
 *   igni schema --component <name|slug|macro> [--compact]
 *   igni schema --tokens [--compact]
 *   igni schema --cli [--compact]
 *   igni schema --audit-rules [--compact]
 */

typedef struct {
    const char *name;
    const char *macro;
    const char *category;
    const char *wiki_slug;
    const char *role;
    const char *summary;
} schema_comp_t;

static const schema_comp_t k_catalog[56] = {
    { "Button",            "IG_BUTTON",              "Controls",     "buttons",      "button",      "6 semantic variants with WCAG auto-ink, reactive label_sig/tone_sig/disabled_sig & tactile states" },
    { "Icon Button",       "IG_ICON_BUTTON",         "Controls",     "buttons",      "button",      "Square icon action enforcing WCAG 2.5.8 target sizing and mandatory a11y_label" },
    { "Badge",             "IG_BADGE",               "Controls",     "buttons",      "text",        "Semantic tone pill supporting static text or reactive label_sig/tone_sig bindings" },
    { "Spring Checkbox",   "IG_CHECKBOX",            "Selection",    "selection",    "checkbox",    "144Hz spring-animated checkbox bound to a bool signal with 0 layout work" },
    { "Toggle Switch",     "IG_TOGGLE_SWITCH",       "Selection",    "selection",    "switch",      "Physical thumb-slide toggle with optional sublabel and keyboard activation" },
    { "Radio Group",       "IG_RADIO_GROUP",         "Selection",    "selection",    "radio",       "Exclusive horizontal or vertical radio list bound to an i32 signal" },
    { "Segmented Control", "IG_SEGMENTED",           "Selection",    "selection",    "tablist",     "Compact multi-option pill bar with arrow-key focus navigation" },
    { "Select Dropdown",   "IG_SELECT",              "Selection",    "selection",    "combobox",    "Accessible combobox popup with viewport flip-clamping and keyboard cycling" },
    { "Horizontal Slider", "IG_SLIDER",              "Range",        "sliders",      "slider",      "Pointer-captured & keyboard-stepped float slider bound to f32 signal" },
    { "Vertical Slider",   "IG_SLIDER_V",            "Range",        "sliders",      "slider",      "Vertical EQ-ready fader with Up/Down stepping bound to f32 signal" },
    { "Progress Bar",      "IG_PROGRESS_BAR",        "Range",        "sliders",      "progressbar", "Smooth linear progress meter updating cleanly from any f32 signal" },
    { "Progress Ring",     "IG_PROGRESS_RING",       "Range",        "sliders",      "progressbar", "4x MSAA analytical 2D vector arc gauge at any DPI scale" },
    { "TextField",         "IG_TEXTFIELD",           "Text & Code",  "text-inputs",  "textbox",     "Single-line UTF-8 gap-buffer input with 2px SDF caret, IME & clipboard" },
    { "TextArea",          "IG_TEXTAREA",            "Text & Code",  "textarea",     "textbox",     "Soft-wrapping proportional multi-line text area backed by growable UTF-8 gap-buffer ig_doc_t with auto-grow rows & submit-on-enter" },
    { "Code Editor",       "IG_CODE_EDITOR",         "Text & Code",  "text-inputs",  "textbox",     "Virtualized multiline syntax-highlighted editor (C11/JSON/Shell/pluggable) with soft line wrap (.wrap, blank continuation gutters), .compact (IG_TYPE_CODE_SM), .flush card embedding & undo/redo" },
    { "Code Block",        "IG_CODE_BLOCK",          "Text & Code",  "text-inputs",  "region",      "Drag-selectable copyable syntax-highlighted code block with WCAG AA+ tokens" },
    { "Shell Command",     "IG_SHELL_CMD",           "Text & Code",  "text-inputs",  "region",      "Compact terminal strip with shell syntax highlighting, horizontal scroll & one-click copy" },
    { "Prose",             "IG_PROSE",               "Text & Code",  "prose",        "text",        "Inline backtick code-chip prose with 88% optical scale, reserved pill insets, clickable Quick-Doc links & per-span WCAG contrast audit" },
    { "Router",            "IG_ROUTER",              "Layout & Nav", "layout-nav",   "region",      "Declarative Hash/History router with :param matching, #anchor scroll, Back/Forward history & lazy shared-memory WASM chunks" },
    { "Responsive Nav Menu","IG_NAV_MENU",           "Layout & Nav", "layout-nav",   "menu",        "Single-row inline nav bar that swaps cleanly to an accessible Hamburger popover below collapse_rem or breakpoint" },
    { "Tabs",              "IG_TABS",                "Layout & Nav", "layout-nav",   "tablist",     "ARIA tab bar driving IG_SWITCH scopes cleanly on selection" },
    { "Breadcrumbs",       "IG_BREADCRUMBS",         "Layout & Nav", "layout-nav",   "region",      "Interactive hierarchical path strip with click callbacks per segment" },
    { "Accordion",         "IG_ACCORDION",           "Layout & Nav", "layout-nav",   "region",      "Collapsible disclosure panel with scope-owned body disposal" },
    { "Chip Flow",         "IG_CHIP_FLOW",           "Layout & Nav", "layout-nav",   "group",       "Flex-wrapping filter pill strip with zero horizontal overflow" },
    { "Split Pane",        "IG_SPLIT_PANE",          "Layout & Nav", "layout-nav",   "separator",   "Draggable H/V split divider with EW/NS resize cursor and double-click reset" },
    { "Scroll Container",  "IG_SCROLL",              "Layout & Nav", "layout-nav",   "region",      "144Hz smooth-damped zero-layout scroll viewport with auto_gutter pill scrollbars" },
    { "Key-Value Row",     "IG_KV_ROW",              "Data Views",   "data-views",   "row",         "Aligned telemetry label/value row with optional reactive value_sig" },
    { "Sortable Table",    "IG_TABLE",               "Data Views",   "data-views",   "table",       "Weighted multi-column table with asc/desc sorting and row selection" },
    { "Vector Sparkline",  "IG_SPARKLINE",           "Data Views",   "data-views",   "image",       "Full-width normalized-viewBox 2D vector area chart driven by version_sig" },
    { "100k Virtual List", "IG_VLIST",               "Data Views",   "data-views",   "list",        "O(visible) virtualized viewport handling 100,000+ rows at " IG_BENCH_VSCROLL_US_STR },
    { "Tree & DnD List",   "IG_TREE / IG_DND_LIST", "Data Views",   "data-views",   "tree",        "Collapsible virtualized hierarchical tree view + drag-and-drop reorderable list" },
    { "Frosted Modal",     "IG_MODAL",               "Overlays",     "overlays-nav", "dialog",      "Focus-trapped Kawase frosted dialog with Escape and scrim dismissal" },
    { "Side Drawer",       "IG_DRAWER",              "Overlays",     "overlays-nav", "dialog",      "Contextual left/right frosted drawer with smooth slide and Escape dismissal" },
    { "Anchored Popover",  "IG_POPOVER",             "Overlays",     "overlays-nav", "dialog",      "Node-anchored floating popover with automatic viewport flip-clamping" },
    { "Context Menu",      "ig_win_menu",            "Overlays",     "overlays-nav", "menu",        "Multi-level cascading context menu with submenus, icons & shortcut hints" },
    { "Tooltip",           "ig_win_tooltips",        "Overlays",     "overlays-nav", "tooltip",     "Viewport-clamped hover and focus tooltip manager (auto-wired for IG_TEXT_ELLIPSIS)" },
    { "Toast",             "ig_win_toasts",          "Overlays",     "overlays-nav", "alert",       "Auto-dismissing tone-coded notification stack with ALERT role" },
    { "Command Palette",   "ig_win_palette",         "Overlays",     "overlays-nav", "dialog",      "Fuzzy-search Ctrl+K global launcher indexing routes, docs & actions" },
    { "Vimium Hints",      "ig_win_hints",           "Overlays",     "overlays-nav", "region",      "Keyboard-only Ctrl+J interactive hint overlay for mouse-free navigation" },
    { "Element Inspector", "ig_win_inspector",       "Overlays",     "overlays-nav", "dialog",      "Live Ctrl+Shift+I box-model, layout & WCAG contrast overlay inspector" },
    { "Shader Canvas",     "IG_SHADER_CANVAS",       "GPU Shaders",  "shader-canvas",     "image",       "First-class custom fragment shader surface (512B std140 UBO, 4x MSAA RGBA16F, Vulkan SPIR-V / WebGPU WGSL / WebGL2, 0-layout paint updates, display-rate ig_on_frame / 0% idle CPU)" },
    { "Shader Playground", "IG_SHADER_PLAYGROUND",   "GPU Shaders",  "shader-playground", "region",      "Interactive live GLSL 450 shader playground (or lean IG_SHADER_PLAYGROUND_EDITOR drawer variant) with syntax-highlighted editor, in-memory WGSL/WebGL2 transpiler, native SPIR-V hook, inline line:col diagnostics, responsive split/stacked preview & external_canvas mode" },
    { "DataGrid",          "IG_DATA_GRID",           "Data Views",   "data-grid",         "grid",        "O(visible) virtualized 100k-row data grid with sticky sortable headers, drag & Alt+Arrow column resizing, horizontal scroll, cell ellipsis tooltips & WCAG keyboard navigation" },
    { "Skeleton",          "IG_SKELETON",            "Feedback",     "feedback",          "none",        "Paint-only loading placeholder (text, rect, circle) that defaults to decorative a11y hiding and freezes calmly under prefers-reduced-motion" },
    { "Spinner",           "IG_SPINNER",             "Feedback",     "feedback",          "status",      "4x MSAA vector arc loading indicator with polite STATUS live-region semantics and reduced-motion freeze" },
    { "Alert",             "IG_ALERT",               "Feedback",     "feedback",          "alert",       "Inline semantic status banner (Info/Success polite STATUS, Warning/Error assertive ALERT) with icon, wrapping copy & optional dismiss" },
    { "Empty State",       "IG_EMPTY_STATE",         "Feedback",     "feedback",          "region",      "Centered zero-data guidance panel with icon medallion, title, description & primary/secondary action buttons" },
    { "Form Field",        "IG_FORM_FIELD",          "Forms",        "forms",             "group",       "Accessible form wrapper pairing label, required marker, input control, helper text & icon-backed ALERT validation error (WCAG 3.3.1-3.3.3)" },
    { "Combobox",          "IG_COMBOBOX",            "Forms",        "forms",             "combobox",    "Filterable single/multi-select autocomplete with removable token chips, portal-contained popover, arrow navigation & Esc focus restore" },
    { "Number Input",      "IG_NUMBER_INPUT",        "Forms",        "forms",             "spinbutton",  "Numeric input with >=24x24px +/- stepper buttons, Up/Down keyboard stepping, optional unit badge & single-pointer drag-to-scrub (WCAG 2.5.7)" },
    { "Date Picker",       "IG_DATE_PICKER",         "Forms",        "forms",             "dialog",      "Pure-C11 civil-calendar date/time picker built on ig_temporal with >=24x24px day cells, non-color-only today/selected rings, Esc focus restore & portal clamping" },
    { "Menu Bar",          "IG_MENU_BAR",            "Layout & Nav", "menu-bar",          "menubar",     "Desktop horizontal menu bar (File/Edit/View) with hover-scrub switching, shortcut hints, checkable/disabled items, portal containment & Esc/Tab dismissal" },
    { "Color Picker",      "IG_COLOR_PICKER",        "Forms",        "color-picker",      "dialog",      "HSV/Hex/Alpha color picker with dual-ring >=3:1 high-contrast thumbs, keyboard sliders, swatches & portal-contained popover" },
    { "GPU Image",         "IG_IMAGE",               "Media",        "media",             "image",       "Hardware-accelerated GPU RGBA8/external texture node with contain/cover/fill fit, aspect ratio, mipmaps & WCAG 1.1.1 alt/decorative enforcement" },
    { "Avatar",            "IG_AVATAR",              "Media",        "media",             "image",       "Circular user avatar supporting GPU images, deterministic initials, icon fallback, presence status dot & WCAG 1.1.1 alt/decorative semantics" },
    { "Chart",             "IG_CHART",               "Data Views",   "charts",            "image",       "4x MSAA multi-series Line, Area, Bar & Pie vector chart with WCAG >=3:1 auto-adapted series colors, interactive legend & hover/keyboard numeric readouts" }
};

static const char *const k_tokens_json =
    "{\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"color_tokens\": [\n"
    "    \"IG_TOK_SURFACE_BASE\", \"IG_TOK_SURFACE_CARD\", \"IG_TOK_SURFACE_ELEVATED\",\n"
    "    \"IG_TOK_SURFACE_HIGHEST\", \"IG_TOK_SURFACE_POPOVER\", \"IG_TOK_SURFACE_HOVER\", \"IG_TOK_SURFACE_TINTED\",\n"
    "    \"IG_TOK_SURFACE_SCRIM\", \"IG_TOK_FG_PRIMARY\", \"IG_TOK_FG_SECONDARY\",\n"
    "    \"IG_TOK_FG_TERTIARY\", \"IG_TOK_BORDER_SUBTLE\", \"IG_TOK_BORDER_STRONG\",\n"
    "    \"IG_TOK_ACCENT\", \"IG_TOK_ACCENT_FG\", \"IG_TOK_ACCENT_ON\",\n"
    "    \"IG_TOK_SUCCESS_FG\", \"IG_TOK_WARNING_FG\", \"IG_TOK_WARNING_BG\", \"IG_TOK_WARNING_ON\",\n"
    "    \"IG_TOK_DANGER_FG\", \"IG_TOK_DANGER_BG\", \"IG_TOK_DANGER_ON\", \"IG_TOK_FOCUS_RING\"\n"
    "  ],\n"
    "  \"type_roles\": [\"IG_TYPE_DISPLAY\", \"IG_TYPE_H1\", \"IG_TYPE_H2\", \"IG_TYPE_H3\", \"IG_TYPE_BODY\", \"IG_TYPE_SMALL\", \"IG_TYPE_CODE\", \"IG_TYPE_CODE_SM\"],\n"
    "  \"tones\": [\"IG_TONE_DEFAULT\", \"IG_TONE_ACCENT\", \"IG_TONE_SUCCESS\", \"IG_TONE_WARNING\", \"IG_TONE_DANGER\", \"IG_TONE_MUTED\"],\n"
    "  \"breakpoints_rem\": {\"XS\": \"<24\", \"SM\": \"24..34\", \"MD\": \"34..48\", \"LG\": \"48..64\", \"XL\": \">=64\"},\n"
    "  \"theme_presets\": [\n"
    "    {\"id\": \"IG_PRESET_STONEBREAK_DARK\", \"name\": \"Stonebreak Dark\", \"mode\": \"dark\", \"base\": \"#0b0e13\", \"card\": \"#191c21\", \"elevated\": \"#272a2f\", \"accent\": \"#00a3d9\", \"description\": \"Basalt Obsidian with Electric Cyan & Molten Amber accents (default dark)\"},\n"
    "    {\"id\": \"IG_PRESET_STUDIO_INDIGO\", \"name\": \"Studio Indigo\", \"mode\": \"dark\", \"base\": \"#0b0c10\", \"card\": \"#13151d\", \"elevated\": \"#1b1e29\", \"accent\": \"#818cf8\", \"description\": \"Refined cool graphite with crisp Indigo accent\"},\n"
    "    {\"id\": \"IG_PRESET_STONEBREAK_LIGHT\", \"alias\": \"IG_PRESET_ALABASTER_LIGHT\", \"name\": \"Stonebreak Light\", \"mode\": \"light\", \"base\": \"#f8f9ff\", \"card\": \"#ffffff\", \"elevated\": \"#e6e8ef\", \"accent\": \"#006689\", \"description\": \"Cool Alabaster surfaces with Deep Cyan & Burnt Amber accents (default light)\"},\n"
    "    {\"id\": \"IG_PRESET_WARM_PAPER\", \"name\": \"Warm Paper\", \"mode\": \"light\", \"base\": \"#f5f2eb\", \"card\": \"#fffdf9\", \"elevated\": \"#ede8de\", \"accent\": \"#b43e14\", \"description\": \"Editorial warm ivory surfaces with terracotta ink\"}\n"
    "  ]\n"
    "}\n";

static const char *const k_audit_rules_json =
    "{\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"audit_rule_count\": 20,\n"
    "  \"audit_rules\": [\n"
    "    {\"code\": \"OVERFLOW_X\", \"category\": \"geometry\", \"description\": \"Element extends beyond window horizontal viewport bounds\"},\n"
    "    {\"code\": \"CHILD_OVERFLOW_X\", \"category\": \"geometry\", \"description\": \"Child extends past non-scrollable parent horizontal bounds\"},\n"
    "    {\"code\": \"CHILD_OVERFLOW_Y\", \"category\": \"geometry\", \"description\": \"Child extends past non-scrollable parent vertical bounds\"},\n"
    "    {\"code\": \"TEXT_OVERFLOW\", \"category\": \"typography\", \"description\": \"Measured text width or wrapped height overflows its allocated text box\"},\n"
    "    {\"code\": \"SIBLING_OVERLAP\", \"category\": \"geometry\", \"description\": \"Two flow-positioned siblings intersect with > 2px overlap\"},\n"
    "    {\"code\": \"CONTRAST_LOW\", \"category\": \"wcag\", \"description\": \"Linearized IEC 61966-2-1 contrast ratio below WCAG 2.2 AA floor (4.5:1 / 3.0:1)\"},\n"
    "    {\"code\": \"HIT_TARGET_SMALL\", \"category\": \"wcag\", \"description\": \"Interactive focusable control smaller than WCAG 2.5.8 24x24 px floor\"},\n"
    "    {\"code\": \"A11Y_LABEL_EMPTY\", \"category\": \"wcag\", \"description\": \"Interactive or form control lacks programmatic accessible label (WCAG 3.3.2 / 4.1.2)\"},\n"
    "    {\"code\": \"ARTWORK_DIMMED\", \"category\": \"visual\", \"description\": \"Image/artwork rendered with tint.a < 0.90 without explicit dim flag\"},\n"
    "    {\"code\": \"FOCUS_OUT_OF_VIEW\", \"category\": \"wcag\", \"description\": \"Currently focused element lies outside visible viewport bounds\"},\n"
    "    {\"code\": \"NON_TEXT_CONTRAST\", \"category\": \"wcag\", \"description\": \"Interactive control border/fill or icon contrast below WCAG 1.4.11 3.0:1 floor\"},\n"
    "    {\"code\": \"FOCUS_RING_CONTRAST\", \"category\": \"wcag\", \"description\": \"Keyboard focus ring contrast against resolved background below WCAG 2.4.13 3.0:1 floor\"},\n"
    "    {\"code\": \"FOCUS_OBSCURED\", \"category\": \"wcag\", \"description\": \"Focused control completely covered by unrelated higher-z bar or overlay (WCAG 2.4.11)\"},\n"
    "    {\"code\": \"HEADING_ORDER\", \"category\": \"wcag\", \"description\": \"Empty heading text or dramatic heading level skip (WCAG 1.3.1 / 2.4.6)\"},\n"
    "    {\"code\": \"DUPLICATE_LABEL\", \"category\": \"wcag\", \"description\": \"Duplicate identical interactive sibling label in same container without disambiguation (WCAG 2.4.6)\"},\n"
    "    {\"code\": \"SURFACE_UNSEPARATED\", \"category\": \"design-system\", \"description\": \"Distinct surface container or inline text pill blends into its resolved ancestor background without CIE L* >= 3.0 tonal step, elevation shadow, visible border, or Light-mode light_perim\"},\n"
    "    {\"code\": \"CARD_CRAFT\", \"category\": \"design-system\", \"description\": \"Resting SURFACE_CARD violates Stonebreak Core discipline (boxy BORDER_SUBTLE stroke, missing inner_rim, or divergent sibling card radii/rims)\"},\n"
    "    {\"code\": \"THEME_LADDER\", \"category\": \"design-system\", \"description\": \"Resolved ig_tokens_t surface ladder breaks monotonic CIE L* steps, popover/card separation, or strictly darker recessed bg_dark\"},\n"
    "    {\"code\": \"FORM_LABEL_UNBOUND\", \"category\": \"wcag\", \"description\": \"IG_FORM_FIELD label is not programmatically linked to an interactive descendant control (WCAG 1.3.1 / 3.3.2)\"},\n"
    "    {\"code\": \"IMAGE_ALT_MISSING\", \"category\": \"wcag\", \"description\": \"Visible non-decorative image or avatar lacks accessible alt text (WCAG 1.1.1)\"}\n"
    "  ]\n"
    "}\n";

static const char *const k_cli_json =
    "{\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"cli\": \"igni\",\n"
    "  \"cli_flags\": [\"--size WxH\", \"--font-size N\", \"--zoom F\", \"--reduced-motion\", \"--dark\", \"--light\", \"--theme dark|light\", \"--dpi S\", \"--route HASH\", \"--headless\", \"--audit-json\", \"--dump-tree\", \"--trace-json\", \"--render-png PATH\", \"--ctl-sock PATH\"],\n"
    "  \"tool_count\": 11,\n"
    "  \"tools\": [\n"
    "    {\"name\": \"igni init\", \"summary\": \"Pure-.c project scaffolder (<hello|dashboard|editor> <dir>)\"},\n"
    "    {\"name\": \"igni lint\", \"summary\": \"Token-aware multi-line C11 static design-system & core-isolation linter (--json)\"},\n"
    "    {\"name\": \"igni shader\", \"summary\": \"Single-source GLSL 450 fragment shader scaffolder, portable-subset linter, WGSL/WebGL2/SPIR-V transpiler, minifier & DEFLATE C11 header packer (init, check, compile, --json)\"},\n"
    "    {\"name\": \"igni verify\", \"summary\": \"Parallel multi-core matrix auditor across views x viewports x fractional DPI (--dpi) x fonts x themes (--wcag-200, --json) plus pure-C11 Native-vs-Browser mechanical parity gate (--wasm <site_dir>, --routes, --browser auto|chromium|zen|all, --settled-hash, --max-rect-delta, --max-mae, --max-region-mae, --no-zoom-out, --require-webgpu, --require-zen)\"},\n"
    "    {\"name\": \"igni audit\", \"summary\": \"1-command multi-route headless audit + Dark<->Light roundtrip + anti-flicker + --explore zero-script stateful WCAG 2.2 AA UI explorer\"},\n"
    "    {\"name\": \"igni ctl\", \"summary\": \"Playwright-grade pure-C11 live driver & one-command headless runner (run, dpi, route, locators, hover-label, move-sweep, drag-label, touch-down/move/up/cancel, touch-tap, touch-swipe, wait, screenshot-node, screenshot-full, comments, ab, ab-select, ab-pick, ab-clear, assertions, trace, PNG diff/filmstrip)\"},\n"
    "    {\"name\": \"igni workbench\", \"summary\": \"Primary igni workbench-first live hot-reload co-development studio (<2ms .so reloads, --shader live GLSL 450 playground, inotify auto-rebuild, breakpoint/zoom/theme toggles, Element Inspector, inline review comments, native A/B review & live --ctl-sock collaboration)\"},\n"
    "    {\"name\": \"igni doc\", \"summary\": \"<2ms terminal reference for docs, components & all 5 agent skills (list, api, show, search, skills)\"},\n"
    "    {\"name\": \"igni schema\", \"summary\": \"Queryable RFC 8259 JSON schema & 56-component catalog (--component, --tokens, --cli, --audit-rules, --compact)\"},\n"
    "    {\"name\": \"igni doctor\", \"summary\": \"Local toolchain diagnostics, --check-drift zero-Clay/zero-drift auditor, --check-wasm-chunks binary chunk contract checker & Web-Shell structural hygiene checks (100dvh, visualViewport, overscroll-behavior, physPx text parity, Thin-Host touch law)\"},\n"
    "    {\"name\": \"igni learn\", \"summary\": \"Failure-to-guardrail JSONL ledger (ingest, propose) generating SKILL.md & test proposals\"}\n"
    "  ]\n"
    "}\n";

static const char *const k_full_head_parts[] = {
    "{\n"
    "  \"name\": \"igni\",\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"architecture\": \"DOD Retained SoA Scene Graph + SolidJS-Inspired Fine-Grained Signals\",\n"
    "  \"language\": \"ISO C11\",\n"
    "  \"authoring_model\": \"100% pure .c files (zero templating DSL, zero external codegen, zero Python)\",\n"
    "  \"backends\": [\"wayland+vulkan\", \"vulkan-headless\", \"wasm+webgpu\", \"wasm+webgl2\"],\n"
    "  \"handles\": [\"ig_node_t\", \"ig_scope_t\", \"ig_sig_t\", \"ig_effect_t\", \"ig_win_t\", \"ig_doc_t\", \"ig_timer_t\", \"ig_anim_t\", \"ig_shader_t\", \"ig_image_t\", \"ig_resource_t\", \"ig_prefs_t\", \"ig_tray_t\"],\n"
    "  \"dx_ergonomics\": {\n"
    "    \"entry_point\": \"ig_app_run\",\n"
    "    \"scope_memory\": [\"ig_scope_alloc\", \"ig_scope_calloc\"],\n"
    "    \"typed_signals\": [\"ig_tsig_bool\", \"ig_tsig_i32\", \"ig_tsig_f32\", \"ig_tsig_str\", \"ig_tsig_rgba\", \"ig_tmemo_*\", \"ig_get\", \"ig_set\"],\n"
    "    \"reactive_slots\": [\"IG_REACTIVE_SLOT\", \"IG_SHOW\", \"IG_SWITCH\", \"IG_MATCH\", \"IG_FOR\"],\n"
    "    \"lazy_window_services\": [\"ig_win_toasts\", \"ig_win_tooltips\", \"ig_win_palette\", \"ig_win_menu\", \"ig_win_hints\", \"ig_win_inspector\"],\n"
    "    \"layout_text_polish\": [\"IG_TEXT_ELLIPSIS\", \"auto_gutter\", \"IG_CODE_BLOCK\", \"IG_SHELL_CMD\", \"IG_PROSE\", \"IG_TEXTAREA\", \"IG_SPLIT_PANE\", \"IG_VLIST\", \"ig_syntax_register_lang\", \"IG_LANG_JSON\", \"IG_LANG_SH\"],\n"
    "    \"causal_trace\": [\"ig_trace_set_enabled\", \"ig_trace_clear\", \"ig_trace_write_json\", \"--trace-json\"]\n"
    "  },\n"
    "  \"reactivity\": {\n"
    "    \"primitives\": [\"ig_sig_*\", \"ig_tsig_*\", \"ig_memo_*\", \"ig_effect_create\", \"IG_BATCH\", \"IG_UNTRACK\", \"ig_scope_create\", \"ig_scope_alloc\", \"ig_on_cleanup\", \"ig_provide\", \"ig_use_context\"],\n"
    "    \"control_flow\": [\"IG_SHOW\", \"IG_REACTIVE_SLOT\", \"IG_SWITCH\", \"IG_MATCH\", \"IG_FOR\", \"IG_VLIST\"],\n"
    "    \"bindings\": [\"ig_bind_text\", \"ig_bind_bg_color\", \"ig_bind_fg_color\", \"ig_bind_opacity\", \"ig_bind_translate_x\", \"ig_bind_translate_y\", \"ig_bind_scale\", \"ig_bind_rotate\", \"ig_bind_visible\"],\n"
    "    \"safety\": [\"32-bit generational handles (20-bit index + 12-bit gen)\", \"scope-owned auto-cancelling event listeners\", \"scope-owned ig_scope_alloc\", \"LIFO on_cleanup disposal\", \"paint-only 0-layout signal mutations\"]\n"
    "  },\n"
    "  \"layout\": {\n"
    "    \"modes\": [\"IG_DISPLAY_FLEX\", \"IG_DISPLAY_GRID\", \"IG_DISPLAY_NONE\"],\n"
    "    \"positioning\": [\"IG_POS_RELATIVE\", \"IG_POS_ABSOLUTE\", \"IG_POS_ANCHORED\"],\n"
    "    \"units\": [\"ig_rem\", \"ig_px\", \"ig_pct\", \"ig_fr\", \"ig_grow\", \"ig_fit\", \"ig_minmax\"],\n"
    "    \"breakpoints_rem\": {\"XS\": \"<24\", \"SM\": \"24..34\", \"MD\": \"34..48\", \"LG\": \"48..64\", \"XL\": \">=64\"},\n"
    "    \"breakpoint_rules\": [\"show_from_bp\", \"show_until_bp\", \"stack_below_bp\", \"IG_FROM_BP\", \"IG_UNTIL_BP\", \"IG_BELOW_BP\", \"ig_win_bp_signal\", \"ig_win_width_rem\", \"ig_node_set_bp_scope_width\"],\n"
    "    \"portal_containment\": [\"ig_node_set_portal_root\", \"ig_node_is_portal_root\", \"portal_root\"],\n"
    "    \"touch_input\": [\"ig_input_touch_down\", \"ig_input_touch_move\", \"ig_input_touch_up\", \"ig_input_touch_cancel\"],\n"
    "    \"scroll\": \"144Hz smooth damped zero-layout scroll + native core touch drag/fling momentum + auto_gutter pill scrollbars + 220ms anti-hijack latch\"\n"
    "  },\n"
    "  \"typography_rendering\": {\n"
    "    \"hinting\": \"FT_LOAD_TARGET_LIGHT vertical-only + FreeType stem darkening\",\n"
    "    \"subpixel_positioning\": \"4-phase fractional horizontal placement (0.00, 0.25, 0.50, 0.75 px), OLED-safe grayscale\",\n"
    "    \"physical_pixel_parity\": \"Exact phys_px = max(8, round(logical_px * scale)) measurement & rasterization across Vulkan & WASM; 88% optical inline code chips with reserved pill insets\",\n"
    "    \"luminance_calibration\": \"Continuous CIE L* dual-envelope foreground coverage curve across Vulkan, WebGPU WGSL & WebGL2\",\n"
    "    \"post_fx\": [\"4x MSAA\", \"RGBA16F linear light\", \"analytical erf SDF shadows\", \"Dual Kawase backdrop blur\", \"2D vector tessellation\", \"blue-noise dithered gradients\"]\n"
    "  },\n"
    "  \"text_engine\": {\n"
    "    \"storage\": \"Dynamic growable UTF-8 gap buffer + incremental line-offset index\",\n"
    "    \"features\": [\"utf8_nav\", \"word_line_selection\", \"ime_preedit\", \"clipboard\", \"coalesced_undo_redo\", \"c11_syntax_highlighter\", \"json_syntax_highlighter\", \"sh_syntax_highlighter\", \"ig_syntax_register_lang\", \"selectable_static_text\", \"IG_TEXT_ELLIPSIS\", \"inline_code_chips_88pct\", \"soft_wrap_textarea\", \"soft_wrap_code_editor\", \"compact_code_editor\", \"flush_code_editor\", \"IG_TYPE_CODE_SM\"],\n"
    "    \"widgets\": [\"IG_TEXTFIELD\", \"IG_TEXTAREA\", \"IG_CODE_EDITOR\", \"IG_CODE_BLOCK\", \"IG_SHELL_CMD\", \"IG_PROSE\"]\n"
    "  },\n",

    "  \"theme_presets\": [\n"
    "    {\"id\": \"IG_PRESET_STONEBREAK_DARK\", \"name\": \"Stonebreak Dark\", \"mode\": \"dark\", \"base\": \"#0b0e13\", \"card\": \"#191c21\", \"elevated\": \"#272a2f\", \"accent\": \"#00a3d9\", \"description\": \"Basalt Obsidian with Electric Cyan & Molten Amber accents (default dark)\"},\n"
    "    {\"id\": \"IG_PRESET_STUDIO_INDIGO\", \"name\": \"Studio Indigo\", \"mode\": \"dark\", \"base\": \"#0b0c10\", \"card\": \"#13151d\", \"elevated\": \"#1b1e29\", \"accent\": \"#818cf8\", \"description\": \"Refined cool graphite with crisp Indigo accent\"},\n"
    "    {\"id\": \"IG_PRESET_STONEBREAK_LIGHT\", \"alias\": \"IG_PRESET_ALABASTER_LIGHT\", \"name\": \"Stonebreak Light\", \"mode\": \"light\", \"base\": \"#f8f9ff\", \"card\": \"#ffffff\", \"elevated\": \"#e6e8ef\", \"accent\": \"#006689\", \"description\": \"Cool Alabaster surfaces with Deep Cyan & Burnt Amber accents (default light)\"},\n"
    "    {\"id\": \"IG_PRESET_WARM_PAPER\", \"name\": \"Warm Paper\", \"mode\": \"light\", \"base\": \"#f5f2eb\", \"card\": \"#fffdf9\", \"elevated\": \"#ede8de\", \"accent\": \"#b43e14\", \"description\": \"Editorial warm ivory surfaces with terracotta ink\"}\n"
    "  ],\n"
    "  \"v0_4_subsystems\": {\n"
    "    \"temporal\": [\"ig_plain_date_t\", \"ig_plain_time_t\", \"ig_plain_datetime_t\", \"ig_instant_t\", \"ig_duration_t\", \"ig_date_from_epoch_days\", \"ig_date_add_days\", \"ig_date_add_months\", \"ig_date_format_iso\", \"ig_date_parse_iso\", \"ig_temporal_today\", \"ig_temporal_now\"],\n"
    "    \"gpu_images\": [\"ig_image_t\", \"ig_image_create_rgba8\", \"ig_image_update_rgba8\", \"ig_image_create_external\", \"ig_image_destroy\", \"ig_image_own_in_scope\", \"ig_image_compute_fit\", \"ig_shader_canvas_set_image\"],\n"
    "    \"async_resource\": [\"ig_resource_t\", \"ig_resource_create\", \"ig_resource_state_sig\", \"ig_resource_loading_sig\", \"ig_resource_error_sig\", \"ig_resource_version_sig\", \"ig_resource_refetch\", \"ig_resource_resolve\", \"ig_resource_reject\"],\n"
    "    \"os_plumbing\": [\"ig_os_capabilities\", \"ig_os_file_open\", \"ig_os_file_save\", \"ig_os_on_file_drop\", \"ig_win_set_decoration\", \"ig_win_set_maximized\", \"ig_win_set_fullscreen\", \"ig_os_notify\", \"ig_os_tray_create\", \"ig_os_open_url\", \"ig_prefs_open\", \"ig_prefs_flush\"]\n"
    "  },\n"
    "  \"component_count\": 56,\n"
    "  \"components\": {\n"
    "    \"containers\": [\"IG_BOX\", \"IG_ROW\", \"IG_COL\", \"IG_GRID\", \"IG_SCROLL\", \"IG_CARD\", \"IG_ACCORDION\", \"IG_SPLIT_PANE\"],\n"
    "    \"controls\": [\"IG_BUTTON\", \"IG_ICON_BUTTON\", \"IG_BADGE\", \"IG_CHIP_FLOW\", \"IG_CHECKBOX\", \"IG_TOGGLE_SWITCH\", \"IG_RADIO_GROUP\", \"IG_SLIDER\", \"IG_SLIDER_V\", \"IG_ROUTER\", \"IG_NAV_MENU\", \"IG_MENU_BAR\", \"IG_TABS\", \"IG_SEGMENTED\", \"IG_SELECT\", \"IG_PROGRESS_BAR\", \"IG_PROGRESS_RING\", \"IG_BREADCRUMBS\"],\n"
    "    \"forms\": [\"IG_FORM_FIELD\", \"IG_COMBOBOX\", \"IG_NUMBER_INPUT\", \"IG_DATE_PICKER\", \"IG_COLOR_PICKER\"],\n"
    "    \"feedback\": [\"IG_SKELETON\", \"IG_SPINNER\", \"IG_ALERT\", \"IG_EMPTY_STATE\"],\n"
    "    \"media\": [\"IG_IMAGE\", \"IG_AVATAR\"],\n"
    "    \"text\": [\"IG_TEXTFIELD\", \"IG_TEXTAREA\", \"IG_CODE_EDITOR\", \"IG_CODE_BLOCK\", \"IG_SHELL_CMD\", \"IG_PROSE\"],\n"
    "    \"data\": [\"IG_KV_ROW\", \"IG_TABLE\", \"IG_DATA_GRID\", \"IG_SPARKLINE\", \"IG_CHART\", \"IG_VLIST\", \"IG_TREE\", \"IG_DND_LIST\"],\n"
    "    \"overlays_nav\": [\"IG_MODAL\", \"IG_DRAWER\", \"IG_POPOVER\", \"ig_win_menu\", \"ig_win_tooltips\", \"ig_win_toasts\", \"ig_win_palette\", \"ig_win_hints\", \"ig_win_inspector\"],\n"
    "    \"gpu_shaders\": [\"IG_SHADER_CANVAS\", \"IG_SHADER_PLAYGROUND\", \"IG_SHADER_PLAYGROUND_EDITOR\", \"ig_shader_register\", \"ig_shader_transpile_glsl\", \"ig_shader_canvas_set_params\", \"ig_on_frame\"]\n"
    "  },\n"
    "  \"catalog\": [\n"
};

static const char *const k_full_tail =
    "  ],\n"
    "  \"audit_rule_count\": 20,\n"
    "  \"audit_rules\": [\n"
    "    {\"code\": \"OVERFLOW_X\", \"category\": \"geometry\", \"description\": \"Element extends beyond window horizontal viewport bounds\"},\n"
    "    {\"code\": \"CHILD_OVERFLOW_X\", \"category\": \"geometry\", \"description\": \"Child extends past non-scrollable parent horizontal bounds\"},\n"
    "    {\"code\": \"CHILD_OVERFLOW_Y\", \"category\": \"geometry\", \"description\": \"Child extends past non-scrollable parent vertical bounds\"},\n"
    "    {\"code\": \"TEXT_OVERFLOW\", \"category\": \"typography\", \"description\": \"Measured text width or wrapped height overflows its allocated text box\"},\n"
    "    {\"code\": \"SIBLING_OVERLAP\", \"category\": \"geometry\", \"description\": \"Two flow-positioned siblings intersect with > 2px overlap\"},\n"
    "    {\"code\": \"CONTRAST_LOW\", \"category\": \"wcag\", \"description\": \"Linearized IEC 61966-2-1 contrast ratio below WCAG 2.2 AA floor (4.5:1 / 3.0:1)\"},\n"
    "    {\"code\": \"HIT_TARGET_SMALL\", \"category\": \"wcag\", \"description\": \"Interactive focusable control smaller than WCAG 2.5.8 24x24 px floor\"},\n"
    "    {\"code\": \"A11Y_LABEL_EMPTY\", \"category\": \"wcag\", \"description\": \"Interactive or form control lacks programmatic accessible label (WCAG 3.3.2 / 4.1.2)\"},\n"
    "    {\"code\": \"ARTWORK_DIMMED\", \"category\": \"visual\", \"description\": \"Image/artwork rendered with tint.a < 0.90 without explicit dim flag\"},\n"
    "    {\"code\": \"FOCUS_OUT_OF_VIEW\", \"category\": \"wcag\", \"description\": \"Currently focused element lies outside visible viewport bounds\"},\n"
    "    {\"code\": \"NON_TEXT_CONTRAST\", \"category\": \"wcag\", \"description\": \"Interactive control border/fill or icon contrast below WCAG 1.4.11 3.0:1 floor\"},\n"
    "    {\"code\": \"FOCUS_RING_CONTRAST\", \"category\": \"wcag\", \"description\": \"Keyboard focus ring contrast against resolved background below WCAG 2.4.13 3.0:1 floor\"},\n"
    "    {\"code\": \"FOCUS_OBSCURED\", \"category\": \"wcag\", \"description\": \"Focused control completely covered by unrelated higher-z bar or overlay (WCAG 2.4.11)\"},\n"
    "    {\"code\": \"HEADING_ORDER\", \"category\": \"wcag\", \"description\": \"Empty heading text or dramatic heading level skip (WCAG 1.3.1 / 2.4.6)\"},\n"
    "    {\"code\": \"DUPLICATE_LABEL\", \"category\": \"wcag\", \"description\": \"Duplicate identical interactive sibling label in same container without disambiguation (WCAG 2.4.6)\"},\n"
    "    {\"code\": \"SURFACE_UNSEPARATED\", \"category\": \"design-system\", \"description\": \"Distinct surface container or inline text pill blends into its resolved ancestor background without CIE L* >= 3.0 tonal step, elevation shadow, visible border, or Light-mode light_perim\"},\n"
    "    {\"code\": \"CARD_CRAFT\", \"category\": \"design-system\", \"description\": \"Resting SURFACE_CARD violates Stonebreak Core discipline (boxy BORDER_SUBTLE stroke, missing inner_rim, or divergent sibling card radii/rims)\"},\n"
    "    {\"code\": \"THEME_LADDER\", \"category\": \"design-system\", \"description\": \"Resolved ig_tokens_t surface ladder breaks monotonic CIE L* steps, popover/card separation, or strictly darker recessed bg_dark\"},\n"
    "    {\"code\": \"FORM_LABEL_UNBOUND\", \"category\": \"wcag\", \"description\": \"IG_FORM_FIELD label is not programmatically linked to an interactive descendant control (WCAG 1.3.1 / 3.3.2)\"},\n"
    "    {\"code\": \"IMAGE_ALT_MISSING\", \"category\": \"wcag\", \"description\": \"Visible non-decorative image or avatar lacks accessible alt text (WCAG 1.1.1)\"}\n"
    "  ],\n"
    "  \"cli\": \"igni\",\n"
    "  \"cli_flags\": [\"--size WxH\", \"--font-size N\", \"--zoom F\", \"--reduced-motion\", \"--dark\", \"--light\", \"--theme dark|light\", \"--dpi S\", \"--route HASH\", \"--headless\", \"--audit-json\", \"--dump-tree\", \"--trace-json\", \"--render-png PATH\", \"--ctl-sock PATH\"],\n"
    "  \"tools\": [\"igni init\", \"igni lint\", \"igni shader\", \"igni verify\", \"igni audit\", \"igni ctl\", \"igni workbench\", \"igni doc\", \"igni schema\", \"igni doctor\", \"igni learn\"]\n"
    "}\n";

static bool str_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    /* Also match ignoring spaces, underscores, and hyphens (e.g. DatePicker -> Date Picker) */
    char hnorm[256], nnorm[128];
    size_t hl = 0u, nl = 0u;
    for (const char *p = hay; *p && hl + 1u < sizeof(hnorm); p++) {
        if (*p != ' ' && *p != '_' && *p != '-') hnorm[hl++] = (char)tolower((unsigned char)*p);
    }
    hnorm[hl] = '\0';
    for (const char *p = needle; *p && nl + 1u < sizeof(nnorm); p++) {
        if (*p != ' ' && *p != '_' && *p != '-') nnorm[nl++] = (char)tolower((unsigned char)*p);
    }
    nnorm[nl] = '\0';
    return nl > 0u && strstr(hnorm, nnorm) != NULL;
}

static void emit_text(const char *s, bool compact) {
    if (!compact) {
        fputs(s, stdout);
        return;
    }
    bool in_str = false;
    bool esc = false;
    for (const char *p = s; *p; p++) {
        if (in_str) {
            putchar(*p);
            if (esc) esc = false;
            else if (*p == '\\') esc = true;
            else if (*p == '"') in_str = false;
        } else {
            if (*p == '"') {
                in_str = true;
                putchar(*p);
            } else if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
                putchar(*p);
            }
        }
    }
}

static void emit_comp_item(const schema_comp_t *c, bool comma, bool compact) {
    char buf[768];
    snprintf(buf, sizeof(buf),
             "    {\"name\": \"%s\", \"macro\": \"%s\", \"category\": \"%s\", \"wiki_slug\": \"%s\", \"role\": \"%s\", \"summary\": \"%s\"}%s\n",
             c->name, c->macro, c->category, c->wiki_slug, c->role, c->summary,
             comma ? "," : "");
    emit_text(buf, compact);
}

int igni_cmd_schema(int argc, char **argv) {
    bool compact = false;
    bool only_tokens = false;
    bool only_cli = false;
    bool only_audit = false;
    const char *comp_q = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--compact") == 0) {
            compact = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            /* Default output is already strict RFC 8259 JSON */
        } else if (strcmp(argv[i], "--tokens") == 0) {
            only_tokens = true;
        } else if (strcmp(argv[i], "--cli") == 0) {
            only_cli = true;
        } else if (strcmp(argv[i], "--audit-rules") == 0) {
            only_audit = true;
        } else if (strcmp(argv[i], "--component") == 0 && i + 1 < argc) {
            comp_q = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni schema [--compact|--json] [--tokens|--cli|--audit-rules|--component <name>]\n"
                   "Prints the Igni " IGNI_VERSION_TAG " machine-readable JSON catalog to stdout.\n");
            return 0;
        }
    }

    if (only_tokens) {
        emit_text(k_tokens_json, compact);
        if (compact) putchar('\n');
        return 0;
    }
    if (only_cli) {
        emit_text(k_cli_json, compact);
        if (compact) putchar('\n');
        return 0;
    }
    if (only_audit) {
        emit_text(k_audit_rules_json, compact);
        if (compact) putchar('\n');
        return 0;
    }
    const int n_cat = (int)(sizeof(k_catalog) / sizeof(k_catalog[0]));
    if (comp_q) {
        int matches[128];
        int nm = 0;
        for (int i = 0; i < n_cat; i++) {
            if (str_icontains(k_catalog[i].name, comp_q) ||
                str_icontains(k_catalog[i].wiki_slug, comp_q) ||
                str_icontains(k_catalog[i].macro, comp_q) ||
                str_icontains(k_catalog[i].category, comp_q)) {
                matches[nm++] = i;
            }
        }
        char hdr[256];
        snprintf(hdr, sizeof(hdr),
                 "{\n  \"ok\": %s,\n  \"version\": \"" IGNI_VERSION "\",\n  \"query\": \"%s\",\n  \"count\": %d,\n  \"components\": [\n",
                 nm > 0 ? "true" : "false", comp_q, nm);
        emit_text(hdr, compact);
        for (int i = 0; i < nm; i++) {
            emit_comp_item(&k_catalog[matches[i]], (i + 1 < nm), compact);
        }
        emit_text("  ]\n}\n", compact);
        if (compact) putchar('\n');
        return nm > 0 ? 0 : 1;
    }

    size_t nh = sizeof(k_full_head_parts) / sizeof(k_full_head_parts[0]);
    for (size_t i = 0u; i < nh; i++) {
        emit_text(k_full_head_parts[i], compact);
    }
    for (int i = 0; i < n_cat; i++) {
        emit_comp_item(&k_catalog[i], (i + 1 < n_cat), compact);
    }
    emit_text(k_full_tail, compact);
    if (compact) putchar('\n');
    return 0;
}
