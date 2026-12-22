#include "igni_cmds.h"
#include "../examples/flagship_site/site_benchmarks_data.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * igni schema — Machine-Readable Queryable JSON Design System & 40-Component Catalog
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

static const schema_comp_t k_catalog[40] = {
    { "Button",            "IUI_BUTTON",              "Controls",     "buttons",      "button",      "6 semantic variants with WCAG auto-ink, reactive label_sig/tone_sig/disabled_sig & tactile states" },
    { "Icon Button",       "IUI_ICON_BUTTON",         "Controls",     "buttons",      "button",      "Square icon action enforcing WCAG 2.5.8 target sizing and mandatory a11y_label" },
    { "Badge",             "IUI_BADGE",               "Controls",     "buttons",      "text",        "Semantic tone pill supporting static text or reactive label_sig/tone_sig bindings" },
    { "Spring Checkbox",   "IUI_CHECKBOX",            "Selection",    "selection",    "checkbox",    "144Hz spring-animated checkbox bound to a bool signal with 0 layout work" },
    { "Toggle Switch",     "IUI_TOGGLE_SWITCH",       "Selection",    "selection",    "switch",      "Physical thumb-slide toggle with optional sublabel and keyboard activation" },
    { "Radio Group",       "IUI_RADIO_GROUP",         "Selection",    "selection",    "radio",       "Exclusive horizontal or vertical radio list bound to an i32 signal" },
    { "Segmented Control", "IUI_SEGMENTED",           "Selection",    "selection",    "tablist",     "Compact multi-option pill bar with arrow-key focus navigation" },
    { "Select Dropdown",   "IUI_SELECT",              "Selection",    "selection",    "combobox",    "Accessible combobox popup with viewport flip-clamping and keyboard cycling" },
    { "Horizontal Slider", "IUI_SLIDER",              "Range",        "sliders",      "slider",      "Pointer-captured & keyboard-stepped float slider bound to f32 signal" },
    { "Vertical Slider",   "IUI_SLIDER_V",            "Range",        "sliders",      "slider",      "Vertical EQ-ready fader with Up/Down stepping bound to f32 signal" },
    { "Progress Bar",      "IUI_PROGRESS_BAR",        "Range",        "sliders",      "progressbar", "Smooth linear progress meter updating cleanly from any f32 signal" },
    { "Progress Ring",     "IUI_PROGRESS_RING",       "Range",        "sliders",      "progressbar", "4x MSAA analytical 2D vector arc gauge at any DPI scale" },
    { "TextField",         "IUI_TEXTFIELD",           "Text & Code",  "text-inputs",  "textbox",     "Single-line UTF-8 gap-buffer input with 2px SDF caret, IME & clipboard" },
    { "TextArea",          "IUI_TEXTAREA",            "Text & Code",  "textarea",     "textbox",     "Soft-wrapping proportional multi-line text area backed by growable UTF-8 gap-buffer iui_doc_t with auto-grow rows & submit-on-enter" },
    { "Code Editor",       "IUI_CODE_EDITOR",         "Text & Code",  "text-inputs",  "textbox",     "Virtualized multiline syntax-highlighted editor (C11/JSON/Shell/pluggable) with soft line wrap (.wrap, blank continuation gutters), .compact (IUI_TYPE_CODE_SM), .flush card embedding & undo/redo" },
    { "Code Block",        "IUI_CODE_BLOCK",          "Text & Code",  "text-inputs",  "region",      "Drag-selectable copyable syntax-highlighted code block with WCAG AA+ tokens" },
    { "Shell Command",     "IUI_SHELL_CMD",           "Text & Code",  "text-inputs",  "region",      "Compact terminal strip with shell syntax highlighting, horizontal scroll & one-click copy" },
    { "Prose",             "IUI_PROSE",               "Text & Code",  "prose",        "text",        "Inline backtick code-chip prose with 88% optical scale, reserved pill insets, clickable Quick-Doc links & per-span WCAG contrast audit" },
    { "Responsive Nav Menu","IUI_NAV_MENU",           "Layout & Nav", "layout-nav",   "menu",        "Single-row inline nav bar that swaps cleanly to an accessible Hamburger popover below collapse_rem or breakpoint" },
    { "Tabs",              "IUI_TABS",                "Layout & Nav", "layout-nav",   "tablist",     "ARIA tab bar driving IUI_SWITCH scopes cleanly on selection" },
    { "Breadcrumbs",       "IUI_BREADCRUMBS",         "Layout & Nav", "layout-nav",   "region",      "Interactive hierarchical path strip with click callbacks per segment" },
    { "Accordion",         "IUI_ACCORDION",           "Layout & Nav", "layout-nav",   "region",      "Collapsible disclosure panel with scope-owned body disposal" },
    { "Chip Flow",         "IUI_CHIP_FLOW",           "Layout & Nav", "layout-nav",   "group",       "Flex-wrapping filter pill strip with zero horizontal overflow" },
    { "Split Pane",        "IUI_SPLIT_PANE",          "Layout & Nav", "layout-nav",   "separator",   "Draggable H/V split divider with EW/NS resize cursor and double-click reset" },
    { "Scroll Container",  "IUI_SCROLL",              "Layout & Nav", "layout-nav",   "region",      "144Hz smooth-damped zero-layout scroll viewport with auto_gutter pill scrollbars" },
    { "Key-Value Row",     "IUI_KV_ROW",              "Data Views",   "data-views",   "row",         "Aligned telemetry label/value row with optional reactive value_sig" },
    { "Sortable Table",    "IUI_TABLE",               "Data Views",   "data-views",   "table",       "Weighted multi-column table with asc/desc sorting and row selection" },
    { "Vector Sparkline",  "IUI_SPARKLINE",           "Data Views",   "data-views",   "image",       "Full-width normalized-viewBox 2D vector area chart driven by version_sig" },
    { "100k Virtual List", "IUI_VLIST",               "Data Views",   "data-views",   "list",        "O(visible) virtualized viewport handling 100,000+ rows at " IUI_BENCH_VSCROLL_US_STR },
    { "Tree & DnD List",   "IUI_TREE / IUI_DND_LIST", "Data Views",   "data-views",   "tree",        "Collapsible virtualized hierarchical tree view + drag-and-drop reorderable list" },
    { "Frosted Modal",     "IUI_MODAL",               "Overlays",     "overlays-nav", "dialog",      "Focus-trapped Kawase frosted dialog with Escape and scrim dismissal" },
    { "Side Drawer",       "IUI_DRAWER",              "Overlays",     "overlays-nav", "dialog",      "Contextual left/right frosted drawer with smooth slide and Escape dismissal" },
    { "Anchored Popover",  "IUI_POPOVER",             "Overlays",     "overlays-nav", "dialog",      "Node-anchored floating popover with automatic viewport flip-clamping" },
    { "Context Menu",      "iui_win_menu",            "Overlays",     "overlays-nav", "menu",        "Multi-level cascading context menu with submenus, icons & shortcut hints" },
    { "Tooltip",           "iui_win_tooltips",        "Overlays",     "overlays-nav", "tooltip",     "Viewport-clamped hover and focus tooltip manager (auto-wired for IUI_TEXT_ELLIPSIS)" },
    { "Toast",             "iui_win_toasts",          "Overlays",     "overlays-nav", "alert",       "Auto-dismissing tone-coded notification stack with ALERT role" },
    { "Command Palette",   "iui_win_palette",         "Overlays",     "overlays-nav", "dialog",      "Fuzzy-search Ctrl+K global launcher indexing routes, docs & actions" },
    { "Vimium Hints",      "iui_win_hints",           "Overlays",     "overlays-nav", "region",      "Keyboard-only Ctrl+J interactive hint overlay for mouse-free navigation" },
    { "Element Inspector", "iui_win_inspector",       "Overlays",     "overlays-nav", "dialog",      "Live Ctrl+Shift+I box-model, layout & WCAG contrast overlay inspector" },
    { "Shader Canvas",     "IUI_SHADER_CANVAS",       "GPU Shaders",  "shader-canvas","image",       "First-class custom fragment shader surface (512B std140 UBO, 4x MSAA RGBA16F, Vulkan SPIR-V / WebGPU WGSL / WebGL2, 0-layout paint updates, display-rate iui_on_frame / 0% idle CPU)" }
};

static const char *const k_tokens_json =
    "{\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"color_tokens\": [\n"
    "    \"IUI_TOK_SURFACE_BASE\", \"IUI_TOK_SURFACE_CARD\", \"IUI_TOK_SURFACE_ELEVATED\",\n"
    "    \"IUI_TOK_SURFACE_POPOVER\", \"IUI_TOK_SURFACE_HOVER\", \"IUI_TOK_SURFACE_TINTED\",\n"
    "    \"IUI_TOK_SURFACE_SCRIM\", \"IUI_TOK_FG_PRIMARY\", \"IUI_TOK_FG_SECONDARY\",\n"
    "    \"IUI_TOK_FG_TERTIARY\", \"IUI_TOK_BORDER_SUBTLE\", \"IUI_TOK_BORDER_STRONG\",\n"
    "    \"IUI_TOK_ACCENT\", \"IUI_TOK_ACCENT_FG\", \"IUI_TOK_ACCENT_ON\",\n"
    "    \"IUI_TOK_SUCCESS_FG\", \"IUI_TOK_WARNING_FG\", \"IUI_TOK_WARNING_BG\", \"IUI_TOK_WARNING_ON\",\n"
    "    \"IUI_TOK_DANGER_FG\", \"IUI_TOK_DANGER_BG\", \"IUI_TOK_DANGER_ON\", \"IUI_TOK_FOCUS_RING\"\n"
    "  ],\n"
    "  \"type_roles\": [\"IUI_TYPE_DISPLAY\", \"IUI_TYPE_H1\", \"IUI_TYPE_H2\", \"IUI_TYPE_H3\", \"IUI_TYPE_BODY\", \"IUI_TYPE_SMALL\", \"IUI_TYPE_CODE\", \"IUI_TYPE_CODE_SM\"],\n"
    "  \"tones\": [\"IUI_TONE_DEFAULT\", \"IUI_TONE_ACCENT\", \"IUI_TONE_SUCCESS\", \"IUI_TONE_WARNING\", \"IUI_TONE_DANGER\", \"IUI_TONE_MUTED\"],\n"
    "  \"breakpoints_rem\": {\"XS\": \"<24\", \"SM\": \"24..34\", \"MD\": \"34..48\", \"LG\": \"48..64\", \"XL\": \">=64\"},\n"
    "  \"theme_presets\": [\n"
    "    {\"id\": \"IUI_PRESET_STONEBREAK_DARK\", \"alias\": \"IUI_PRESET_IGNITE_CARBON\", \"name\": \"Stonebreak Dark\", \"mode\": \"dark\", \"base\": \"#0b0e13\", \"card\": \"#191c21\", \"elevated\": \"#272a2f\", \"accent\": \"#00a3d9\", \"description\": \"Basalt Obsidian with Electric Cyan & Molten Amber accents (default dark)\"},\n"
    "    {\"id\": \"IUI_PRESET_STUDIO_INDIGO\", \"name\": \"Studio Indigo\", \"mode\": \"dark\", \"base\": \"#0b0c10\", \"card\": \"#13151d\", \"elevated\": \"#1b1e29\", \"accent\": \"#818cf8\", \"description\": \"Refined cool graphite with crisp Indigo accent\"},\n"
    "    {\"id\": \"IUI_PRESET_STONEBREAK_LIGHT\", \"alias\": \"IUI_PRESET_ALABASTER_LIGHT\", \"name\": \"Stonebreak Light\", \"mode\": \"light\", \"base\": \"#f8f9ff\", \"card\": \"#ffffff\", \"elevated\": \"#e6e8ef\", \"accent\": \"#006689\", \"description\": \"Cool Alabaster surfaces with Deep Cyan & Burnt Amber accents (default light)\"},\n"
    "    {\"id\": \"IUI_PRESET_WARM_PAPER\", \"name\": \"Warm Paper\", \"mode\": \"light\", \"base\": \"#f5f2eb\", \"card\": \"#fffdf9\", \"elevated\": \"#ede8de\", \"accent\": \"#b43e14\", \"description\": \"Editorial warm ivory surfaces with terracotta ink\"}\n"
    "  ]\n"
    "}\n";

static const char *const k_audit_rules_json =
    "{\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"audit_rule_count\": 15,\n"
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
    "    {\"code\": \"DUPLICATE_LABEL\", \"category\": \"wcag\", \"description\": \"Duplicate identical interactive sibling label in same container without disambiguation (WCAG 2.4.6)\"}\n"
    "  ]\n"
    "}\n";

static const char *const k_cli_json =
    "{\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"cli\": \"igni\",\n"
    "  \"cli_flags\": [\"--size WxH\", \"--font-size N\", \"--zoom F\", \"--reduced-motion\", \"--dark\", \"--light\", \"--theme dark|light\", \"--dpi S\", \"--route HASH\", \"--headless\", \"--audit-json\", \"--dump-tree\", \"--trace-json\", \"--render-png PATH\", \"--ctl-sock PATH\"],\n"
    "  \"tool_count\": 10,\n"
    "  \"tools\": [\n"
    "    {\"name\": \"igni init\", \"summary\": \"Pure-.c project scaffolder (<hello|dashboard|editor> <dir>)\"},\n"
    "    {\"name\": \"igni lint\", \"summary\": \"Token-aware multi-line C11 static design-system & core-isolation linter (--json)\"},\n"
    "    {\"name\": \"igni verify\", \"summary\": \"Parallel multi-core matrix auditor across views x viewports x fractional DPI (--dpi) x fonts x themes (--wcag-200, --json) plus pure-C11 Native-vs-Browser mechanical parity gate (--wasm <site_dir>, --browser auto|chromium|zen|all, --settled-hash, --max-rect-delta, --max-mae, --no-zoom-out, --require-webgpu, --require-zen)\"},\n"
    "    {\"name\": \"igni audit\", \"summary\": \"1-command multi-route headless audit + Dark<->Light roundtrip + anti-flicker + --explore zero-script stateful WCAG 2.2 AA UI explorer\"},\n"
    "    {\"name\": \"igni ctl\", \"summary\": \"Playwright-grade pure-C11 live driver & one-command headless runner (run, dpi, locators, hover-label, move-sweep, drag-label, touch-down/move/up/cancel, touch-tap, touch-swipe, wait, screenshot-node, screenshot-full, comments, assertions, trace, PNG diff/filmstrip)\"},\n"
    "    {\"name\": \"igni workbench\", \"summary\": \"Primary igni workbench-first live hot-reload co-development studio (<2ms .so reloads, inotify auto-rebuild, breakpoint/zoom/theme toggles, Element Inspector, inline review comments & live --ctl-sock collaboration)\"},\n"
    "    {\"name\": \"igni doc\", \"summary\": \"<2ms terminal reference for docs, all 40 components & all 4 agent skills (list, api, show, search, skills)\"},\n"
    "    {\"name\": \"igni schema\", \"summary\": \"Queryable RFC 8259 JSON schema & 40-component catalog (--component, --tokens, --cli, --audit-rules, --compact)\"},\n"
    "    {\"name\": \"igni doctor\", \"summary\": \"Local toolchain diagnostics, --check-drift zero-Clay/zero-drift auditor & Web-Shell structural hygiene checks (100dvh, visualViewport, overscroll-behavior, physPx text parity, Thin-Host touch law)\"},\n"
    "    {\"name\": \"igni learn\", \"summary\": \"Failure-to-guardrail JSONL ledger (ingest, propose) generating SKILL.md & test proposals\"}\n"
    "  ]\n"
    "}\n";

static const char *const k_full_head_parts[] = {
    "{\n"
    "  \"name\": \"ignite-ui\",\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"architecture\": \"DOD Retained SoA Scene Graph + SolidJS-Inspired Fine-Grained Signals\",\n"
    "  \"language\": \"ISO C11\",\n"
    "  \"authoring_model\": \"100% pure .c files (zero templating DSL, zero external codegen, zero Python)\",\n"
    "  \"backends\": [\"wayland+vulkan\", \"vulkan-headless\", \"wasm+webgpu\", \"wasm+webgl2\"],\n"
    "  \"handles\": [\"iui_node_t\", \"iui_scope_t\", \"iui_sig_t\", \"iui_effect_t\", \"iui_win_t\", \"iui_doc_t\", \"iui_timer_t\", \"iui_anim_t\"],\n"
    "  \"dx_ergonomics\": {\n"
    "    \"entry_point\": \"iui_app_run\",\n"
    "    \"scope_memory\": [\"iui_scope_alloc\", \"iui_scope_calloc\"],\n"
    "    \"typed_signals\": [\"iui_tsig_bool\", \"iui_tsig_i32\", \"iui_tsig_f32\", \"iui_tsig_str\", \"iui_tsig_rgba\", \"iui_tmemo_*\", \"iui_get\", \"iui_set\"],\n"
    "    \"reactive_slots\": [\"IUI_REACTIVE_SLOT\", \"IUI_SHOW\", \"IUI_SWITCH\", \"IUI_MATCH\", \"IUI_FOR\"],\n"
    "    \"lazy_window_services\": [\"iui_win_toasts\", \"iui_win_tooltips\", \"iui_win_palette\", \"iui_win_menu\", \"iui_win_hints\", \"iui_win_inspector\"],\n"
    "    \"layout_text_polish\": [\"IUI_TEXT_ELLIPSIS\", \"auto_gutter\", \"IUI_CODE_BLOCK\", \"IUI_SHELL_CMD\", \"IUI_PROSE\", \"IUI_TEXTAREA\", \"IUI_SPLIT_PANE\", \"IUI_VLIST\", \"iui_syntax_register_lang\", \"IUI_LANG_JSON\", \"IUI_LANG_SH\"],\n"
    "    \"causal_trace\": [\"iui_trace_set_enabled\", \"iui_trace_clear\", \"iui_trace_write_json\", \"--trace-json\"]\n"
    "  },\n"
    "  \"reactivity\": {\n"
    "    \"primitives\": [\"iui_sig_*\", \"iui_tsig_*\", \"iui_memo_*\", \"iui_effect_create\", \"IUI_BATCH\", \"IUI_UNTRACK\", \"iui_scope_create\", \"iui_scope_alloc\", \"iui_on_cleanup\", \"iui_provide\", \"iui_use_context\"],\n"
    "    \"control_flow\": [\"IUI_SHOW\", \"IUI_REACTIVE_SLOT\", \"IUI_SWITCH\", \"IUI_MATCH\", \"IUI_FOR\", \"IUI_VLIST\"],\n"
    "    \"bindings\": [\"iui_bind_text\", \"iui_bind_bg_color\", \"iui_bind_fg_color\", \"iui_bind_opacity\", \"iui_bind_translate_x\", \"iui_bind_translate_y\", \"iui_bind_scale\", \"iui_bind_rotate\", \"iui_bind_visible\"],\n"
    "    \"safety\": [\"32-bit generational handles (20-bit index + 12-bit gen)\", \"scope-owned auto-cancelling event listeners\", \"scope-owned iui_scope_alloc\", \"LIFO on_cleanup disposal\", \"paint-only 0-layout signal mutations\"]\n"
    "  },\n"
    "  \"layout\": {\n"
    "    \"modes\": [\"IUI_DISPLAY_FLEX\", \"IUI_DISPLAY_GRID\", \"IUI_DISPLAY_NONE\"],\n"
    "    \"positioning\": [\"IUI_POS_RELATIVE\", \"IUI_POS_ABSOLUTE\", \"IUI_POS_ANCHORED\"],\n"
    "    \"units\": [\"iui_rem\", \"iui_px\", \"iui_pct\", \"iui_fr\", \"iui_grow\", \"iui_fit\", \"iui_minmax\"],\n"
    "    \"breakpoints_rem\": {\"XS\": \"<24\", \"SM\": \"24..34\", \"MD\": \"34..48\", \"LG\": \"48..64\", \"XL\": \">=64\"},\n"
    "    \"breakpoint_rules\": [\"show_from_bp\", \"show_until_bp\", \"stack_below_bp\", \"IUI_FROM_BP\", \"IUI_UNTIL_BP\", \"IUI_BELOW_BP\", \"iui_win_bp_signal\", \"iui_win_width_rem\", \"iui_node_set_bp_scope_width\"],\n"
    "    \"portal_containment\": [\"iui_node_set_portal_root\", \"iui_node_is_portal_root\", \"portal_root\"],\n"
    "    \"touch_input\": [\"iui_input_touch_down\", \"iui_input_touch_move\", \"iui_input_touch_up\", \"iui_input_touch_cancel\"],\n"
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
    "    \"features\": [\"utf8_nav\", \"word_line_selection\", \"ime_preedit\", \"clipboard\", \"coalesced_undo_redo\", \"c11_syntax_highlighter\", \"json_syntax_highlighter\", \"sh_syntax_highlighter\", \"iui_syntax_register_lang\", \"selectable_static_text\", \"IUI_TEXT_ELLIPSIS\", \"inline_code_chips_88pct\", \"soft_wrap_textarea\", \"soft_wrap_code_editor\", \"compact_code_editor\", \"flush_code_editor\", \"IUI_TYPE_CODE_SM\"],\n"
    "    \"widgets\": [\"IUI_TEXTFIELD\", \"IUI_TEXTAREA\", \"IUI_CODE_EDITOR\", \"IUI_CODE_BLOCK\", \"IUI_SHELL_CMD\", \"IUI_PROSE\"]\n"
    "  },\n",

    "  \"theme_presets\": [\n"
    "    {\"id\": \"IUI_PRESET_STONEBREAK_DARK\", \"alias\": \"IUI_PRESET_IGNITE_CARBON\", \"name\": \"Stonebreak Dark\", \"mode\": \"dark\", \"base\": \"#0b0e13\", \"card\": \"#191c21\", \"elevated\": \"#272a2f\", \"accent\": \"#00a3d9\", \"description\": \"Basalt Obsidian with Electric Cyan & Molten Amber accents (default dark)\"},\n"
    "    {\"id\": \"IUI_PRESET_STUDIO_INDIGO\", \"name\": \"Studio Indigo\", \"mode\": \"dark\", \"base\": \"#0b0c10\", \"card\": \"#13151d\", \"elevated\": \"#1b1e29\", \"accent\": \"#818cf8\", \"description\": \"Refined cool graphite with crisp Indigo accent\"},\n"
    "    {\"id\": \"IUI_PRESET_STONEBREAK_LIGHT\", \"alias\": \"IUI_PRESET_ALABASTER_LIGHT\", \"name\": \"Stonebreak Light\", \"mode\": \"light\", \"base\": \"#f8f9ff\", \"card\": \"#ffffff\", \"elevated\": \"#e6e8ef\", \"accent\": \"#006689\", \"description\": \"Cool Alabaster surfaces with Deep Cyan & Burnt Amber accents (default light)\"},\n"
    "    {\"id\": \"IUI_PRESET_WARM_PAPER\", \"name\": \"Warm Paper\", \"mode\": \"light\", \"base\": \"#f5f2eb\", \"card\": \"#fffdf9\", \"elevated\": \"#ede8de\", \"accent\": \"#b43e14\", \"description\": \"Editorial warm ivory surfaces with terracotta ink\"}\n"
    "  ],\n"
    "  \"component_count\": 40,\n"
    "  \"components\": {\n"
    "    \"containers\": [\"IUI_BOX\", \"IUI_ROW\", \"IUI_COL\", \"IUI_GRID\", \"IUI_SCROLL\", \"IUI_CARD\", \"IUI_ACCORDION\", \"IUI_SPLIT_PANE\"],\n"
    "    \"controls\": [\"IUI_BUTTON\", \"IUI_ICON_BUTTON\", \"IUI_BADGE\", \"IUI_CHIP_FLOW\", \"IUI_CHECKBOX\", \"IUI_TOGGLE_SWITCH\", \"IUI_RADIO_GROUP\", \"IUI_SLIDER\", \"IUI_SLIDER_V\", \"IUI_NAV_MENU\", \"IUI_TABS\", \"IUI_SEGMENTED\", \"IUI_SELECT\", \"IUI_PROGRESS_BAR\", \"IUI_PROGRESS_RING\", \"IUI_BREADCRUMBS\"],\n"
    "    \"text\": [\"IUI_TEXTFIELD\", \"IUI_TEXTAREA\", \"IUI_CODE_EDITOR\", \"IUI_CODE_BLOCK\", \"IUI_SHELL_CMD\", \"IUI_PROSE\"],\n"
    "    \"data\": [\"IUI_KV_ROW\", \"IUI_TABLE\", \"IUI_SPARKLINE\", \"IUI_VLIST\", \"IUI_TREE\", \"IUI_DND_LIST\"],\n"
    "    \"overlays_nav\": [\"IUI_MODAL\", \"IUI_DRAWER\", \"IUI_POPOVER\", \"iui_win_menu\", \"iui_win_tooltips\", \"iui_win_toasts\", \"iui_win_palette\", \"iui_win_hints\", \"iui_win_inspector\"],\n"
    "    \"gpu_shaders\": [\"IUI_SHADER_CANVAS\", \"iui_shader_register\", \"iui_shader_canvas_set_params\", \"iui_on_frame\"]\n"
    "  },\n"
    "  \"catalog\": [\n"
};

static const char *const k_full_tail =
    "  ],\n"
    "  \"audit_rule_count\": 15,\n"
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
    "    {\"code\": \"DUPLICATE_LABEL\", \"category\": \"wcag\", \"description\": \"Duplicate identical interactive sibling label in same container without disambiguation (WCAG 2.4.6)\"}\n"
    "  ],\n"
    "  \"cli\": \"igni\",\n"
    "  \"cli_flags\": [\"--size WxH\", \"--font-size N\", \"--zoom F\", \"--reduced-motion\", \"--dark\", \"--light\", \"--theme dark|light\", \"--dpi S\", \"--route HASH\", \"--headless\", \"--audit-json\", \"--dump-tree\", \"--trace-json\", \"--render-png PATH\", \"--ctl-sock PATH\"],\n"
    "  \"tools\": [\"igni init\", \"igni lint\", \"igni verify\", \"igni audit\", \"igni ctl\", \"igni workbench\", \"igni doc\", \"igni schema\", \"igni doctor\", \"igni learn\"]\n"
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
    return false;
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
                   "Prints the Ignite UI " IGNITE_UI_VERSION_TAG " machine-readable JSON catalog to stdout.\n");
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
        int matches[64];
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
