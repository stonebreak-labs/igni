#ifndef IGNI_FLAGSHIP_SITE_COMPONENTS_DATA_H
#define IGNI_FLAGSHIP_SITE_COMPONENTS_DATA_H

#include "site_state.h"
#include "site_benchmarks_data.h"

#undef SITE_COMP_COUNT
#define SITE_COMP_COUNT        18u
#undef SITE_COMP_CATALOG_MAX
#define SITE_COMP_CATALOG_MAX  66u

/* ==================== Searchable 66-Component Retained Catalog ==================== */

static const site_comp_catalog_item_t g_comp_catalog[SITE_COMP_CATALOG_MAX] = {
    /* Controls & Forms (Pages 1, 2, 3, 13) */
    { "Button",             "Controls & Forms",       1u, "6 Variants",   "6 variants with tactile elevation by default or zero-elevation .flat = true for dense toolbars/HUDs.", IG_ICON_ZAP },
    { "Icon Button",        "Controls & Forms",       1u, "WCAG 2.5.8",   "Square or circular icon button with tactile or .flat zero-elevation depth & mandatory a11y label.",    IG_ICON_SPARKLES },
    { "Badge",              "Controls & Forms",       1u, "6 Tones",      "Semantic status pill (subtle rim by default or .flat = true zero-elevation tone hairline).",           IG_ICON_CHECK },
    { "Spring Checkbox",    "Controls & Forms",       2u, "144Hz",        "Animated checkmark bound to a bool signal; zero layout work on toggle.",       IG_ICON_CHECK },
    { "Toggle Switch",      "Controls & Forms",       2u, "Spring",       "Physical thumb-slide toggle with optional sublabel and Space/Enter activation.", IG_ICON_SLIDERS },
    { "Radio Group",        "Controls & Forms",       2u, "Exclusive",    "Horizontal or vertical radio options bound to an i32 reactive index signal.",  IG_ICON_PLAY },
    { "Segmented Control",  "Controls & Forms",       2u, "Pill Bar",     "Compact multi-option toggle bar with WCAG focus ring and arrow navigation.",   IG_ICON_LAYERS },
    { "Select Dropdown",    "Controls & Forms",       2u, "Escaping",     "Accessible combobox popup with flip-clamping and keyboard item cycling.",      IG_ICON_CHEVRON_DOWN },
    { "Horizontal Slider",  "Controls & Forms",       3u, "Pointer+KB",   "Slim pill rail, tactile circular knob, live value readout, and arrow stepping.", IG_ICON_SLIDERS },
    { "Vertical Slider",    "Controls & Forms",       3u, "Fader",        "Vertical rail and circular thumb with Up/Down stepping bound to an f32 signal.", IG_ICON_SLIDERS },
    { "Progress Bar",       "Controls & Forms",       3u, "0 Layout",     "Smooth linear progress meter updating fill width in paint-only path.",         IG_ICON_ARROW_RIGHT },
    { "Progress Ring",      "Controls & Forms",       3u, "4x MSAA",      "Analytical 2D vector arc gauge tessellated smoothly at any DPI scale.",        IG_ICON_SPARKLES },
    /* Text & Code (Pages 4..6: text-inputs, prose, textarea) */
    { "TextField",          "Text & Code",            4u, "Gap Buffer",   "Single-line UTF-8 input with 2px analytical SDF caret, IME & clipboard.",      IG_ICON_SEARCH },
    { "Code Editor",        "Text & Code",            4u, "C11 Syntax",   "Virtualized multiline gap-buffer editor with soft line wrap (.wrap), .compact (IG_TYPE_CODE_SM), .flush embedding, line numbers & undo/redo.", IG_ICON_CODE },
    { "Code Block",         "Text & Code",            4u, "Selectable",   "Drag-selectable syntax-highlighted C11/JSON/Shell block with Copy button.",  IG_ICON_TERMINAL },
    { "Shell Command",      "Text & Code",            4u, "Copy+Sh",      "Compact terminal strip with shell syntax highlighting and one-click copy.",  IG_ICON_TERMINAL },
    { "Prose",              "Text & Code",            5u, "88% Chips",    "Inline backtick code-chip prose with 88% optical scale, reserved pill insets & Quick-Doc links.", IG_ICON_FILE },
    { "Arc Text",           "Text & Code",            5u, "ARC_TEXT",     "Opt-in curved/arched UTF-8 text (IG_ARC_TEXT) placing shaped glyphs along a circular arc (rise_rem) with WCAG audit.", IG_ICON_SPARKLES },
    { "TextArea",           "Text & Code",            6u, "Soft-Wrap",    "Soft-wrapping proportional multi-line text area backed by growable UTF-8 gap-buffer ig_doc_t.", IG_ICON_CODE },
    /* Layout & Overlays (Pages 7 & 9: layout-nav, overlays-nav) */
    { "Router",             "Layout & Overlays",      7u, "Hash+Hist",    "Declarative :param & #anchor router with Back/Forward history and lazy WASM route chunks.", IG_ICON_ARROW_RIGHT },
    { "Responsive Nav Menu","Layout & Overlays",      7u, "Hamburger",    "Single-row inline nav tabs that swap cleanly to an accessible Hamburger menu below collapse_rem.", IG_ICON_MENU },
    { "Tabs",               "Layout & Overlays",      7u, "ARIA Tabs",    "Active-indicator tab bar switching SWITCH scopes cleanly on selection.",   IG_ICON_LAYERS },
    { "Breadcrumbs",        "Layout & Overlays",      7u, "Path Trail",   "Interactive hierarchical path strip with click callbacks per segment.",        IG_ICON_CHEVRON_RIGHT },
    { "Accordion",          "Layout & Overlays",      7u, "Scope-Safe",   "Collapsible disclosure panel backed by a bool signal and clean scope swap.",   IG_ICON_CHEVRON_DOWN },
    { "Chip Flow",          "Layout & Overlays",      7u, "Flex-Wrap",    "Variable-count wrapping filter pill strip with zero horizontal overflow.",     IG_ICON_MENU },
    { "Split Pane",         "Layout & Overlays",      7u, "H & V Drag",   "Draggable horizontal/vertical divider with double-click ratio reset.",         IG_ICON_WINDOW },
    { "Scroll Container",   "Layout & Overlays",      7u, "0 Layout",     "144Hz smooth-damped viewport with pill scrollbars, sticky headers & anti-hijack latch.", IG_ICON_LAYERS },
    /* Lists, Tables & Grids (Pages 8, 12, 16) */
    { "Key-Value Row",      "Lists, Tables & Grids",  8u, "Telemetry",    "Aligned label/value row with optional reactive value_sig and tone styling.",   IG_ICON_FILE },
    { "Sortable Table",     "Lists, Tables & Grids",  8u, "Sort+Sel",     "Weighted multi-column data table with clickable asc/desc column sorting.",     IG_ICON_MENU },
    { "Vector Sparkline",   "Lists, Tables & Grids",  8u, "ViewBox",      "Full-width normalized-viewBox 2D vector area chart driven by version_sig.",    IG_ICON_ZAP },
    { "100k Virtual List",  "Lists, Tables & Grids",  8u, "O(visible)",   "100,000-row virtualized viewport mounting only visible rows at " IG_BENCH_VSCROLL_US_STR ".", IG_ICON_TERMINAL },
    { "Tree & DnD List",    "Lists, Tables & Grids",  8u, "Interactive",  "Collapsible hierarchical tree view + drag-and-drop reorderable list.",         IG_ICON_FOLDER },
    /* Overlays & Universal Nav (Page 9: overlays-nav) */
    { "Frosted Modal",      "Layout & Overlays",      9u, "Focus Trap",   "Focus-trapped frosted backdrop dialog with Escape & scrim dismissal.",         IG_ICON_WINDOW },
    { "Side Drawer",        "Layout & Overlays",      9u, "Slide-In",     "Contextual left/right frosted drawer with Kawase blur and smooth slide.",      IG_ICON_LAYERS },
    { "Anchored Popover",   "Layout & Overlays",      9u, "Expand-First", "Expand-first, edge-only-scrolling anchored popover with IG_CENTER align, frameless & .frosted glass.", IG_ICON_SPARKLES },
    { "Hover Card",         "Layout & Overlays",      9u, "420ms Card",   "Delayed 420 ms hover preview card anchored to any trigger with .frosted glass, suppress_sig & Escape.", IG_ICON_EYE },
    { "Context Menu",       "Layout & Overlays",      9u, "Cascading",    "Multi-level cascading menu with submenus, icons, and shortcut hints.",         IG_ICON_MENU },
    { "Tooltip",            "Layout & Overlays",      9u, "450ms Delay",  "Viewport-clamped hover tooltip with 450 ms desktop delay and keyboard support.", IG_ICON_EYE },
    { "Toast",              "Layout & Overlays",      9u, "Alert",        "Auto-dismissing tone-coded notification stack with IG_A11Y_ROLE_ALERT.",      IG_ICON_ZAP },
    { "Command Palette",    "Layout & Overlays",      9u, "Ctrl+K",       "Fuzzy-search global command launcher indexing routes, docs & actions.",        IG_ICON_SEARCH },
    { "Vimium Hints",       "Layout & Overlays",      9u, "f / Ctrl+J",   "Prefix-free home-row-outward 1-letter hint badges with non-occluding placement.", IG_ICON_ZAP },
    { "Element Inspector",  "Layout & Overlays",      9u, "Ctrl+Shift+I", "Live interactive box-model, layout & WCAG contrast inspector overlay.",       IG_ICON_EYE },
    /* Canvas, Media & Shaders (Pages 10, 11, 14, 17) */
    { "Shader Canvas",      "Canvas, Media & Shaders", 10u, "SPIR-V+WGSL","First-class custom fragment shader surface (512B UBO, 0-layout, 144Hz/0% idle).", IG_ICON_SPARKLES },
    { "Shader Playground",  "Canvas, Media & Shaders", 11u, "Live GLSL",  "Interactive GLSL 450 editor, in-memory WGSL/WebGL2 transpiler, inline diagnostics & split/external preview.", IG_ICON_CODE },
    /* DataGrid & Loading States (Page 12: data-async) */
    { "DataGrid",           "Lists, Tables & Grids",  12u, "100k Grid",   "100,000-row virtualized data grid with sortable headers, drag-resizable columns & zero-churn pooled rows.", IG_ICON_LAYERS },
    { "Skeleton",           "Lists, Tables & Grids",  12u, "GPU Shimmer", "World-space GPU diagonal IG_BG_SHIMMER rect/text/circle placeholders across VK/WGSL/WebGL2; freezes under reduced motion.", IG_ICON_LAYERS },
    { "Spinner",            "Lists, Tables & Grids",  12u, "4x MSAA",     "Analytical 2D vector arc spinner with accessible status role and zero-CPU pause gating.", IG_ICON_SPARKLES },
    { "Alert",              "Lists, Tables & Grids",  12u, "Live Region", "Tone-coded Info/Success/Warning/Error banner with assertive/polite live regions and dismiss button.", IG_ICON_WARNING },
    { "EmptyState",         "Lists, Tables & Grids",  12u, "Action CTA",  "Centered icon medallion, heading, explanation, and optional primary action/retry button.", IG_ICON_SEARCH },
    { "ResourceView",       "Lists, Tables & Grids",  12u, "SWR + View",  "Declarative IG_RESOURCE_VIEW wiring GPU shimmer skeletons, keyed SWR cache_cap, 2px refresh bar, .transition & retry banners.", IG_ICON_ZAP },
    /* Forms & Pickers (Page 13: forms-pickers) */
    { "FormField",          "Controls & Forms",       13u, "Validation",  "Accessible input wrapper pairing bound label, required mark, helper copy & reactive inline error.", IG_ICON_CHECK },
    { "Combobox",           "Controls & Forms",       13u, "Multi+Filter","Searchable single- and multi-select dropdown with live substring filtering & removable chips.", IG_ICON_SEARCH },
    { "NumberInput",        "Controls & Forms",       13u, "Drag Scrub",  "Numeric input with unit suffix, +/- steppers, Shift 10x stepping & horizontal drag-to-scrub.", IG_ICON_SLIDERS },
    { "DatePicker",         "Controls & Forms",       13u, "Temporal",    "Pure-C11 Temporal calendar popover for single dates, inclusive ranges, Today jump & HH:MM time.", IG_ICON_WINDOW },
    { "ColorPicker",        "Controls & Forms",       13u, "HSV + Hex",   "Interactive 2D HSV plane, Hue/Alpha sliders, #RRGGBB hex editor, and curated swatch palette.", IG_ICON_SPARKLES },
    /* Media, Chrome & Charts (Page 14: desktop-media) */
    { "MenuBar",            "Canvas, Media & Shaders", 14u, "Hover Switch","Desktop/IDE horizontal menu bar (File | Edit | View) with hover-switch, checkables & shortcuts.", IG_ICON_MENU },
    { "Image",              "Canvas, Media & Shaders", 14u, "GPU + Blur", "Direct-to-metal GPU texture surface with Contain/Cover/Fill fit, rounded clips & blurred backdrops.", IG_ICON_EYE },
    { "Avatar",             "Canvas, Media & Shaders", 14u, "Fallback+Dot","Circular or rounded-square avatar with GPU image, WCAG initials/icon fallback & status dot.", IG_ICON_MESSAGE },
    { "Chart",              "Canvas, Media & Shaders", 14u, "Multi-Series","Multi-series 4x MSAA line, area, and bar vector chart with gridlines, legend & hover crosshair.", IG_ICON_ZAP },
    /* AI & Agent (Page 15: ai-chat) */
    { "Chat Thread",        "AI & Agent",             15u, "Zero-Flicker","Pin-to-bottom conversation thread with streaming prose, quick-prompt chips & tool timelines (IG_CHAT_THREAD).", IG_ICON_MESSAGE },
    { "Tool Step",          "AI & Agent",             15u, "Code Drawer", "Stepped tonal tool execution row with reactive status icons, metrics & collapsible code drawer (IG_TOOL_STEP).", IG_ICON_ZAP },
    { "Chat Composer",      "AI & Agent",             15u, "Send/Stop",   "Fixed-height prompt composer with Send/Stop toggle, tok/s readout & accessory slots (IG_CHAT_COMPOSER).", IG_ICON_SPARKLES },
    /* Lists, Inline Edit, 2D Virtual Grid & Canvas2D (Pages 16..17: v0.5.0-M1/M2) */
    { "ListItem",           "Lists, Tables & Grids",  16u, "Multi-Slot",  "Multi-slot IG_LIST_ITEM row with leading icon/image, auto-ellipsized title/subtitle, meta & hover-reveal actions.", IG_ICON_LAYERS },
    { "InlineEdit",         "Text & Code",            16u, "F2 / DblClick","Click-to-rename IG_INLINE_EDIT activating on double-click, Enter, or F2 with Enter commit and Escape revert.", IG_ICON_CODE },
    { "VGrid",              "Lists, Tables & Grids",  16u, "100k 2D Grid","Virtualized 2D responsive IG_VGRID mounting O(visible) auto-fit cells with ig_selection_t & 2D arrow navigation.", IG_ICON_LAYERS },
    { "Canvas2D",           "Canvas, Media & Shaders", 17u, "Pan + Zoom", "Immediate-inside-retained IG_CANVAS_2D zero-alloc 2D painter with hit regions & ig_viewport_2d_t pan/zoom camera.", IG_ICON_SPARKLES },
};

/* ==================== Per-Page API Options Tables ==================== */

static const site_comp_prop_t g_props_buttons[] = {
    { "label / a11y_label", "const char *",      "NULL",            "Visible text and explicit accessible name (required on ICON_BUTTON)." },
    { "variant",            "ig_btn_variant_t",  "IG_BTN_SURFACE",  "SOLID, TINTED, SURFACE, OUTLINE, GHOST, or DANGER." },
    { "shape",              "ig_btn_shape_t",    "IG_BTN_RECT",     "IG_BTN_RECT (rounded rect) or IG_BTN_CIRCLE (pill circle)." },
    { "size_rem / icon_rem","float",             "auto (~52%)",     "Explicit button box diameter and optical 24x24 icon scale in rem." },
    { "icon / icon_sig",    "ig_icon_t / i32",   "IG_ICON_NONE",    "One of 70 crisp built-in 24x24 vector icons or reactive icon signal." },
    { "on_paint_vec",       "ig_vec_paint_fn",   "NULL",            "Custom 24x24 vector icon painter scaled via IG_STROKE_VIEWBOX." },
    { "active_sig",         "ig_sig_t (bool)",   "IG_SIG_NULL",     "Paint-only active/pressed toggle highlight (0 layout passes)." },
    { "disabled / _sig",    "bool / bool sig",   "false",           "Blocks pointer/keyboard activation and publishes A11Y_DISABLED." },
    { "on_click",           "ig_ev_fn",          "NULL",            "Scope-owned click & Space/Enter handler (auto-unregistered)." },
    { "tone / tone_sig",    "ig_tone_t / i32",   "IG_TONE_DEFAULT", "Semantic tone (DEFAULT, ACCENT, SUCCESS, WARNING, DANGER, MUTED); ACCENT on SOLID paints accent fill." },
    { "flat",               "bool",              "false",           "Zero-elevation surface: strips drop shadow/rim/sheen; on IG_BTN_GHOST active toggles stays transparent with crisp colored/filled silhouette (no boxy circle)." },
    { "action",             "ig_action_t *",     "NULL",            "Scope-owned single-flight async mutation binding busy state, optimistic rollback & keyed toasts." },
    { "stop_click_propagation","bool",           "false",           "Stops click bubbling to parent clickable rows/cards so inline row actions work cleanly." },
};

static const site_comp_prop_t g_props_selection[] = {
    { "checked",    "ig_sig_t (bool)",  "required",        "Reactive boolean signal bound to Checkbox or Toggle Switch." },
    { "selected",   "ig_sig_t (i32)",   "required",        "Reactive 0-based index signal for Radio Group or Select." },
    { "active",     "ig_sig_t (i32)",   "required",        "Reactive 0-based index signal for Segmented Control." },
    { "options",    "const char *const*","required",        "Array of option labels rendered by Radio Group or Select." },
    { "horizontal", "bool",              "false",           "Lays out Radio Group in a wrapping horizontal row." },
    { "on_change",  "callback",          "NULL",            "Optional notification fired immediately after signal write." },
};

static const site_comp_prop_t g_props_sliders[] = {
    { "value",         "ig_sig_t (f32)",      "required",           "Shared reactive float signal synced across sliders & meters." },
    { "variant",       "ig_slider_variant_t", "IG_SLIDER_DEFAULT",  "IG_SLIDER_DEFAULT (form slider) or IG_SLIDER_SLIM (media scrub bar)." },
    { "buffered_sig",  "ig_sig_t (f32)",      "IG_SIG_NULL",        "Optional secondary buffer-progress fill signal in [min..max]." },
    { "a11y_label",    "const char *",        "label",              "Accessible name decoupled from visible .label for label-less bars." },
    { "on_input",      "void(*)(ctx,f32,ud)", "NULL",               "User-only live scrub preview callback (ignores model-to-view writes)." },
    { "on_commit",     "void(*)(ctx,f32,ud)", "NULL",               "User-only commit callback fired on pointer release or keyboard step." },
    { "min_val / max", "float",               "0.0f / 1.0f",        "Inclusive numeric range for Slider H / Slider V." },
    { "step",          "float",               "0.05f",              "Increment applied on keyboard Arrow key presses." },
    { "tone / size",   "ig_tone_t / float",   "ACCENT / 3.5rem",    "Semantic fill tone and analytical Progress Ring diameter." },
};

static const site_comp_prop_t g_props_text[] = {
    { "doc",         "ig_doc_t",          "auto-created",    "Generational UTF-8 gap-buffer document handle (unlimited size)." },
    { "value_sig",   "ig_sig_t (str)",    "IG_SIG_NULL",    "Optional bidirectional string signal for TextField." },
    { "placeholder", "const char *",       "NULL",            "Muted hint text displayed when TextField is empty." },
    { "lang",        "ig_lang_t",         "IG_LANG_NONE",   "IG_LANG_C11, IG_LANG_JSON, or IG_LANG_SH WCAG AA+ highlighting." },
    { "line_numbers","bool",               "false",           "Renders aligned monospace gutter in Code Editor." },
    { "wrap",        "bool",               "false",           "Soft-wraps long lines to editor width with blank continuation gutters, zero horizontal scrollbar & accurate caret/selection hit-testing." },
    { "compact",     "bool",               "false",           "Compact IDE density using IG_TYPE_CODE_SM (0.785rem), 1.38x line height & slim 2-digit gutter." },
    { "flush",       "bool",               "false",           "Zero-radius transparent background for seamless edge-to-edge embedding inside parent cards." },
    { "on_change",   "ig_text_change_fn", "NULL",            "Fires whenever text, undo, redo, or paste modifies the doc." },
};

static const site_comp_prop_t g_props_prose[] = {
    { "text / text_sig",    "const char * / str sig", "required",              "Plain UTF-8 prose (`code` chips at 88% scale) or static/reactive ARC_TEXT string." },
    { "rise_rem / _sig",    "float / f32 sig",        "0.0f",                  "ARC_TEXT curve height in rem: >0 arches upward, <0 smiles downward, 0 = flat." },
    { "role",               "ig_type_role_t",         "IG_TYPE_BODY",          "Typographic role controlling base font size and line-height." },
    { "weight",             "ig_font_weight_t",       "IG_WEIGHT_AUTO",        "Explicit variable-font weight override: REGULAR (400), MEDIUM, SEMIBOLD, BOLD (700)." },
    { "tabular_nums",       "bool",                   "false",                 "OpenType tnum / tabular-nums fixed-width proportional digits for jitter-free counters." },
    { "letter_spacing_em",  "float",                  "0.0f",                  "Extra tracking per glyph cluster in em (clamped [-0.25..1.0]) on TEXT & ARC_TEXT." },
    { "align_y (ROW)",      "ig_align_t",             "IG_START",              "Set IG_ALIGN_BASELINE (IG_BASELINE) on ROW to align mixed-scale text & badges." },
    { "fg_tok / fg_sig",    "ig_color_tok_t / rgba",  "IG_TOK_FG_PRIMARY",     "Semantic foreground token or paint-only reactive RGBA signal (0 layout passes)." },
    { "wrap / no_wrap",     "bool",                   "wrap=true",             "Prose wraps by default with core overflow-wrap: break-word; no_wrap disables." },
    { "selectable",         "bool",                   "true",                  "Drag-selectable by default on PROSE; set .non_selectable = true to disable." },
    { "resolve_link",       "ig_prose_link_resolve_fn","NULL",                 "Optional resolver returning non-zero link_id for clickable Quick-Doc chips." },
    { "on_link_click",      "ig_span_click_fn",       "NULL",                  "Callback invoked when the reader clicks a resolved code-chip link." },
};

static const site_comp_prop_t g_props_textarea[] = {
    { "doc",            "ig_doc_t",                "auto-created",          "Optional UTF-8 gap-buffer handle; auto-created & scope-owned if NULL." },
    { "value_sig",      "ig_sig_t (str)",          "IG_SIG_NULL",          "Optional bidirectional UTF-8 string signal synced on edit." },
    { "placeholder",    "const char *",             "NULL",                  "Hint text shown when the document is empty." },
    { "a11y_label",     "const char *",             "required",              "Accessible label announced by screen readers and igni ctl locators." },
    { "min_rows",       "uint32_t",                 "3u",                    "Minimum visible soft-wrapped text rows." },
    { "max_rows",       "uint32_t",                 "6u",                    "Maximum auto-grow rows before switching to smooth vertical scroll." },
    { "monospace",      "bool",                     "false",                 "false = proportional body font, true = monospace font." },
    { "submit_on_enter","bool",                     "false",                 "true: Enter submits & Shift+Enter inserts newline; false: Ctrl+Enter submits." },
    { "on_change",      "ig_text_change_fn",       "NULL",                  "Callback fired on insert, delete, paste, undo, or redo." },
    { "on_submit",      "ig_text_change_fn",       "NULL",                  "Callback fired on Enter (submit_on_enter=true) or Ctrl+Enter." },
};

static const site_comp_prop_t g_props_layout[] = {
    { "routes / mode",  "ig_route_t* / mode",   "IG_ROUTE_HASH",   "Route table (:param, optional .chunk) & Hash (#/) or History (/) mode for ROUTER." },
    { "pos / inset",    "ig_pos_mode_t / edges","IG_POS_RELATIVE", "Declarative RELATIVE, ABSOLUTE, or IG_POS_STICKY scroll headers + 4-sided insets." },
    { "items",          "const ig_nav_item_t *","required",        "Navigation entries (label, icon, optional shortcut, on_select) for NAV_MENU." },
    { "collapse_rem",   "float",                "0 (uses bp)",     "Exact rem threshold below which NAV_MENU swaps to Hamburger (e.g. 58.0f)." },
    { "show_from_bp",   "ig_bp_rule_t",         "IG_BP_ANY",       "FROM_BP(bp) / UNTIL_BP(bp) / BELOW_BP(bp) declarative responsive rules." },
    { "labels / active","char** / i32 sig",     "required",        "Labels and reactive active index for gliding Tabs / Segmented / Chip Flow." },
    { "open",           "ig_sig_t (bool)",      "auto-created",    "Reactive disclosure state for smooth-expanding ACCORDION." },
    { "ratio",          "ig_sig_t (f32)",       "0.5f",            "Reactive split ratio clamped within [min_ratio..max_ratio]." },
    { "scroll_y",       "bool",                 "true",            "Enables 144Hz smooth scrolling with sticky headers and 0 layout passes." },
    { "hover_bg_tok",   "ig_color_tok_t",       "IG_TOK_NONE",     "Opaque hover step (use IG_TOK_SURFACE_CARD_HOVER on opaque cards for zero grey flash)." },
    { "hover_lift_px",  "float",                "0.0f",            "Subtle GPU translateY lift on hover (e.g. 1.5-2.0 px) with 0 layout passes." },
    { "press_scale",    "float",                "0.0f",            "Tactile GPU scale on active press (e.g. 0.985f) with 0 layout passes." },
    { "enter_trans",    "ig_trans_t",           "IG_TRANS_NONE",   "Declarative mount transition (IG_TRANS_FADE, FADE_UP, SCALE_FADE); calm-motion safe." },
    { "on_wheel_step",  "ig_wheel_step_fn",     "NULL",            "Normalized notched/touchpad wheel step callback (+1/-1) for volume/scrub strips." },
    { "show_on_parent_hover","bool",            "false",           "Fades child overlay on parent hover with safe IG_PE_NONE when hidden (no mouseleave thrash)." },
};

static const site_comp_prop_t g_props_data[] = {
    { "cols / sort_col","ig_table_col_t*/i32",  "required / -1",   "Sortable column specs and reactive sort column index (-1 = unsorted)." },
    { "samples / ver",  "const float* / i32",   "required",        "Sparkline samples and version_sig for in-place re-tessellation." },
    { "total_count",    "ig_sig_t (i32)",       "required",        "Virtual row count (tested to 100,000+ rows at " IG_BENCH_VSCROLL_US_STR ")." },
    { "mount_row",      "custom row cb",        "NULL (strings)",  "64-bit keyed custom-row DND_LIST builder receiving (key, index_sig, drag_handle)." },
    { "count_fn/key_fn","u32/u64 callbacks",    "NULL",            "Dynamic item count and stable 64-bit key lookup for keyed DND_LIST." },
    { "label_fn",       "const char*(*)(u32)",  "NULL",            "Accessible row label and bounded portal-clamped drag-preview pill text." },
    { "on_move_item",   "void(*)(ctx,u32,u32)", "NULL",            "Fired with (from_idx, to_idx) on pointer drop or Alt+Up/Alt+Down reorder." },
    { "handle_only",    "bool",                 "false",           "When true, starts DND_LIST drag only from the provided drag_handle node." },
};

static const site_comp_prop_t g_props_overlays[] = {
    { "open",       "ig_sig_t (bool)",  "required",        "Reactive visibility signal for Modal, Drawer, or Popover." },
    { "anchor",     "ig_node_t",        "required",        "Target node handle for flip-clamped Popover / Context Menu." },
    { "dismiss_scrim","bool",            "true",            "Clicking backdrop scrim closes Modal or Drawer cleanly." },
    { "from_left",  "bool",              "false",           "Slides Drawer from left edge instead of right edge." },
    { "frosted",    "bool",              "false",           "Tier-2 optical crystal frosted glass (24px backdrop blur + bevel rim) on Popover & Hover Card." },
    { "duration_ms","uint64_t",          "2000u",           "Auto-dismiss lifetime for ig_toast_push() notifications." },
    { "ig_on_escape","ig_escape_fn",     "scope-owned",     "LIFO scope-owned Escape unwind hook running before Popover/Modal dismissal." },
    { "shortcuts",  "global chords",     "built-in",        "Ctrl+K Palette, Ctrl+J Home-Row Non-Occluding Vimium Hints, Ctrl+Shift+I Inspector." },
};

static const site_comp_prop_t g_props_shader_canvas[] = {
    { "shader",              "ig_shader_t",   "required",        "Generational handle returned by ig_shader_register() (SPIR-V, WGSL & GLSL ES 3.00)." },
    { "w / h",               "ig_len_t",      "auto",            "Canvas dimensions in rem, pct, or px; auto-fills 100% when position is IG_POS_ABSOLUTE." },
    { "radius / _rem",       "float",         "0.0f",            "Rounded-rect SDF corner radius passed to u_radii in physical pixels." },
    { "opacity",             "float",         "1.0f",            "Canvas opacity in [0..1] passed to u_flags.x (values <= 0 default to 1.0f)." },
    { "position",            "ig_pos_mode_t", "IG_POS_RELATIVE", "Use IG_POS_ABSOLUTE with inset_* and z_index for full-bleed backdrops behind frosted chrome." },
    { "animate_sig",         "ig_sig_t",      "IG_SIG_NULL",     "Bool signal gating per-canvas local clock & on_frame ticks (false -> frozen, 0% idle CPU)." },
    { "on_frame",            "ig_frame_cb_t", "NULL",            "Scope-owned display-rate callback (wl_surface_frame / rAF) with clamped dt_sec." },
    { "initial_params",      "const float *", "NULL",            "Up to 96 initial floats (24 x vec4 u_params) uploaded before first frame (0 layout)." },
    { "decorative",          "bool",          "false",           "Marks ambient backdrops hidden from screen readers & pointer-transparent (IG_PE_NONE)." },
    { "on_click",            "ig_ev_fn",      "NULL",            "Makes canvas interactive (IG_A11Y_ROLE_BUTTON, focus ring, Enter/Space activation)." },
    { "a11y_label",          "const char *",  "NULL",            "Accessible label announced by screen readers and igni ctl locators when non-decorative." },
    { "image / image_b",     "ig_image_t",    "0 (1x1 white)",   "Primary u_image (binding 1) and secondary u_image_b (binding 2) textures + _sig / set_image_b()." },
};

static const site_comp_prop_t g_props_shader_playground[] = {
    { "title / subtitle",          "const char *",  "\"Shader Playground\"", "Optional header title and subtitle shown in the playground toolbar." },
    { "shader_name",               "const char *",  "\"app.playground\"",    "Base registry name; auto-suffixed .live if matching initial_shader so Reset stays clean." },
    { "initial_src",               "const char *",  "NULL",                  "Initial GLSL 450 source loaded into CODE_EDITOR and restored on Reset." },
    { "doc",                       "ig_doc_t",      "IG_DOC_NULL",           "Optional caller-owned ig_doc_t reused across drawer close/reopen without destroying it." },
    { "initial_shader",            "ig_shader_t",   "IG_SHADER_NULL",        "Optional precompiled shader for instant frame-1 render and lossless Reset." },
    { "external_canvas",           "ig_node_t",     "IG_NODE_NULL",          "Existing SHADER_CANVAS node to live-patch from a drawer or side panel." },
    { "editor_only / _EDITOR",     "bool / macro",  "false",                 "Omit internal preview; use SHADER_PLAYGROUND_EDITOR to dead-code-strip SPLIT_PANE in WASM." },
    { "frameless / stacked",       "bool",          "false",                 "frameless strips outer card chrome; stacked forces preview-above-editor layout." },
    { "header_extra / hide_title", "cb / bool",     "NULL / false",          "Mount host actions (e.g. Wide/Close) into the single toolbar row and optionally hide title." },
    { "persist_shader_on_unmount", "bool",          "false",                 "Keep compiled live shader attached to external_canvas after a SHOW drawer closes." },
    { "animate_sig / param_sigs",  "ig_sig_t",      "IG_SIG_NULL",           "Bind play/pause bool signal and up to 4 f32 sliders directly to u_params[0].xyzw (0 layout)." },
    { "auto_compile / on_compile", "bool / cb",     "false / NULL",          "Compile initial_src on mount; override compiler or use built-in WGSL/WebGL2 + glslc SPIR-V." },
};

static const site_comp_prop_t g_props_data_async[] = {
    { "cols / col_count",    "ig_data_grid_col_t *", "required",        "Column headers, initial rem/flex widths, alignment, sortable & resizable flags." },
    { "row_count / _sig",    "uint32_t / i32 sig",   "0",               "Total virtual row count (scales O(visible) to 100,000+ pooled rows)." },
    { "resizable_cols",      "bool",                 "false",           "Enables interactive EW-resize handles on column headers with min/max rem clamps." },
    { "sort_col / sort_asc", "i32 / bool sig",       "auto-created",    "Reactive sort column index (-1 = unsorted) and ascending/descending flag." },
    { "get_cell_text",       "callback",             "NULL",            "Zero-allocation cell formatter (or use on_bind_row for signal-bound cells)." },
    { "kind / lines",        "ig_skeleton_kind_t",   "RECT / 3",        "Skeleton shape (RECT, TEXT, CIRCLE) rendered with world-space GPU IG_BG_SHIMMER sweep." },
    { "active_sig",          "ig_sig_t (bool)",      "IG_SIG_NULL",     "Gates Skeleton GPU shimmer and Spinner rotation (false pauses at 0% idle CPU)." },
    { "tone / dismissible",  "ig_alert_tone_t",      "INFO / false",    "Alert severity (INFO, SUCCESS, WARNING, ERROR) and optional WCAG close button." },
    { "action_label",        "const char *",         "NULL",            "Optional primary CTA/Retry button mounted inside EmptyState." },
    { "resource / mount_ready","ig_resource_t* / fn","required",        "Resource handle (with optional keyed SWR cache_cap & revalidate_on_hit) and ready callback." },
    { "transition",          "ig_trans_t",           "IG_TRANS_NONE",   "Declarative ready-content transition (e.g. IG_TRANS_FADE_UP); adds 2px hairline shimmer bar while refreshing." },
    { "action (buttons/menu)","ig_action_t *",       "NULL",            "Scope-owned async mutation binding single-flight busy state, optimistic rollback & keyed toasts." },
};

static const site_comp_prop_t g_props_forms_pickers[] = {
    { "label / helper",      "const char *",         "NULL",            "Bound FormField label and resting helper copy shown when no error is active." },
    { "error / error_sig",   "const char * / str",   "NULL",            "Static or reactive inline validation error replacing helper copy." },
    { "options / multi",     "const char *const*",   "required / false","Combobox option list and single-select vs. removable-chip multi-select mode." },
    { "unit / step",         "const char * / float", "NULL / 1.0f",     "NumberInput suffix badge (drag handle) and Arrow/stepper increment (Shift = 10x)." },
    { "min_val / max_val",   "float",                "unclamped",       "Inclusive numeric bounds enforced on typing, stepping, and drag-scrubbing." },
    { "range_mode",          "bool",                 "false",           "DatePicker inclusive ig_date_range_t selection (start..end) using pure-C11 Temporal." },
    { "show_time",           "bool",                 "false",           "Displays HH:MM time selector alongside the DatePicker calendar popover." },
    { "color / show_alpha",  "rgba sig / bool",      "required / false","Bidirectional ig_rgba_t ColorPicker signal plus optional Alpha slider & #RRGGBBAA." },
    { "swatches",            "const ig_rgba_t *",    "8 curated",       "Optional custom palette swatches rendered beneath the HSV plane and hex field." },
};

static const site_comp_prop_t g_props_desktop_media[] = {
    { "menus / menu_count",  "ig_menubar_menu_t *",  "required",        "Top-level MenuBar menus (File, Edit, View) with items, checkables & shortcut hints." },
    { "fit / radius_rem",    "ig_image_fit_t / f32", "CONTAIN / 0",     "GPU Image aspect fit (CONTAIN, COVER, FILL) and anti-aliased rounded corner clip." },
    { "blur_px / saturation","float / float",        "0.0f / 1.0f",     "Hardware mip-assisted Gaussian blur radius and color saturation for image backdrops." },
    { "image_sig",           "ig_sig_t (i32)",       "IG_SIG_NULL",     "Reactive ig_image_t handle signal for zero-layout swaps (URL loads hit built-in decoded RGBA LRU)." },
    { "name / initials",     "const char *",         "NULL",            "Avatar auto-extracts 1-2 uppercase initials with WCAG ink when no GPU image is set." },
    { "status / status_sig", "ig_avatar_status_t",   "NONE",            "Online, Busy, Away, or Offline presence dot with reactive signal binding." },
    { "series / mode",       "ig_chart_series_t *",  "LINE",            "1..8 data series rendered as 4x MSAA LINE, AREA, or grouped BAR vector geometry." },
    { "y_unit / version_sig","const char * / i32",   "NULL",            "Axis & hover crosshair tooltip unit suffix plus zero-churn sample update trigger." },
};

static const site_comp_prop_t g_props_ai_chat[] = {
    { "agent",              "ig_agent_t *",         "required",        "Scope-owned transport-agnostic OpenAI SSE and tool-call controller bound to thread and composer." },
    { "send_request",       "ig_agent_transport_fn","required",        "Host transport callback receiving OpenAI JSON body and monotonic req_token (HTTP, fetch, or mock)." },
    { "tools / tool_count", "ig_agent_tool_t *",    "NULL / 0",        "Registered C11 tools with JSON Schema parameters executed sequentially from native or inline calls." },
    { "assistant_label",    "const char *",         "\"Agent\"",       "Header label shown above assistant turns inside IG_CHAT_THREAD." },
    { "chips / on_chip_click","const char*const*",  "NULL",            "Quick-prompt action buttons shown in IG_CHAT_THREAD when turn_count == 0." },
    { "no_pin_bottom",      "bool",                 "false",           "false keeps post-layout auto-scroll pinned until the reader manually scrolls upward." },
    { "state / state_sig",  "ig_agent_step_state_t","ACTIVE",          "Static or reactive IG_TOOL_STEP state: ACTIVE, DONE, WARN, or ERROR." },
    { "code / code_sig",    "const char * / str",   "NULL",            "Optional static or live-streaming code payload rendered inside an IG_TOOL_STEP drawer." },
    { "expanded / _sig",    "bool / bool sig",      "false",           "Controls IG_TOOL_STEP code drawer visibility (Click or Enter/Space toggles)." },
    { "streaming_sig",      "ig_sig_t (bool)",      "IG_SIG_NULL",     "Switches IG_TOOL_STEP drawer between pin-to-bottom live stream text and IG_CODE_BLOCK." },
    { "min_rows / max_rows","uint32_t",             "2u / 5u",         "Auto-grow row range for the soft-wrapping IG_TEXTAREA inside IG_CHAT_COMPOSER." },
    { "mount_left_slot",    "ig_mount_fn",          "NULL",            "Optional footer accessory slot on the left of IG_CHAT_COMPOSER (e.g. model picker or reset)." },
};

static const site_comp_prop_t g_props_lists_collections[] = {
    { "leading_icon/image", "ig_icon_t/ig_image_t", "NONE",          "Leading slot for IG_LIST_ITEM (icon, reactive icon_sig, GPU image, or mount_leading)." },
    { "title / subtitle",   "const char* / str sig","NULL",          "Auto-ellipsized body slots (min_w = 0) with optional wrap_title + max_lines clamping." },
    { "meta / trailing",    "str / ig_list_slot_fn","NULL",          "Right-aligned shrink-0 meta text and hover/focus-within trailing actions (.trailing_on_hover)." },
    { "selection / key",    "ig_selection_t* / u64","NULL / 0",      "Multi-selection controller (single, Ctrl toggle, Shift range, Ctrl+A) shared with VGRID." },
    { "menu_items",         "ig_menu_item_t*",      "NULL",          "Deep-cloned right-click & Shift+F10 context menu items (auto-built via ig_keymap_t)." },
    { "value_sig",          "ig_sig_t (str)",       "IG_SIG_NULL",   "Bidirectional text signal for IG_INLINE_EDIT click/F2/Enter rename." },
    { "on_commit / cancel", "inline edit cbs",      "NULL",          "Fires on Enter/blur commit (rejecting empty unless allow_empty) or Escape revert." },
    { "total_count",        "ig_sig_t (i32)",       "required",      "Reactive total item count for 100k+ IG_VGRID 2D virtualized grids." },
    { "min_col_rem",        "float",                "11.0f",         "Minimum auto-fit column width in rem recomputed live on resize." },
    { "mount_cell",         "ig_virt_mount_row_fn", "required",      "Mounts O(visible) cell scopes inside pooled IG_VGRID containers." },
};

static const site_comp_prop_t g_props_canvas_2d[] = {
    { "on_paint",           "ig_canvas_paint_fn",   "required",      "Immediate 2D draw callback (ig_painter_t*): shadows, gradients, Beziers, arcs, text & images." },
    { "on_hit",             "ig_canvas_hit_fn",     "NULL",          "Receives top-most hit_id registered via ig_paint_hit_rect() / ig_paint_hit_circle()." },
    { "viewport",           "ig_viewport_2d_t *",   "NULL",          "Optional infinite pan/zoom camera controller (drag-pan, cursor-anchored wheel & pinch zoom)." },
    { "watch_sig",          "ig_sig_t",             "IG_SIG_NULL",   "Reactive signal triggering paint-only canvas repaints (0 layout passes)." },
    { "animate_sig",        "ig_sig_t (bool)",      "IG_SIG_NULL",   "Optional bool signal gating display-rate repainting (false -> 0% idle CPU)." },
    { "w / h / radius_rem", "ig_len_t / float",     "auto / 0",      "Retained layout dimensions in rem/pct and rounded clip corner radius." },
    { "bg_tok / border_tok","ig_color_tok_t",       "IG_TOK_NONE",   "Semantic theme surface and border tokens resolved atomically on theme switch." },
    { "no_clip",            "bool",                 "false",         "Canvas clips to bounds by default; set true to allow painting beyond bounds." },
    { "a11y_label",         "const char *",         "NULL",          "Accessible name announced by screen readers and igni ctl locators." },
};

/* ==================== 18 Dedicated Component Wiki Pages ==================== */

static const site_comp_page_t g_comp_pages[SITE_COMP_COUNT] = {
    /* 0: overview */
    {
        .slug         = "overview",
        .category     = "Catalog",
        .title        = "Component Wiki",
        .short_label  = "Overview (" IG_BENCH_COMPONENT_COUNT_STR ")",
        .subtitle     = IG_BENCH_COMPONENT_COUNT_STR " retained C11 components with interactive playgrounds, copyable examples, API tables, and keyboard/contrast contracts.",
        .badge        = IG_BENCH_COMPONENT_COUNT_STR " Retained",
        .overview     = "Every Igni component mounts once into flat node pools, binds directly to reactive signals, "
                        "removes its own listeners when its scope closes, and enforces readable contrast and keyboard access automatically.",
        .code_title   = "components/overview_mount.c",
        .code_snippet =
            "/* Mount once using C11 _Generic typed signals */\n"
            "ig_sig_f32_t gain = ig_tsig_f32(ctx, 0.72f);\n"
            "CARD(.title = \"Controls\", .elev = IG_ELEV_1) {\n"
            "    SLIDER(.label = \"Gain\", .value = gain.sig);\n"
            "    PROGRESS_RING(.label = \"Load\", .value = gain.sig);\n"
            "    BUTTON(.label = \"Apply\", .icon = IG_ICON_ZAP,\n"
            "           .variant = IG_BTN_SOLID, .on_click = on_apply, .ud = app);\n"
            "}",
        .kb_contract  = "Tab / Shift+Tab traverses all controls in strict visual reading order. Ctrl+K opens Command Palette, Ctrl+J toggles Vimium Hints, and Ctrl+Shift+I toggles the live Element Inspector.",
        .wcag_contract= "All " IG_BENCH_COMPONENT_COUNT_STR " components satisfy WCAG 2.2 AA+: >= 4.5:1 text contrast (linearized IEC 61966-2-1), >= 24x24 px interactive hit targets, visible 2px keyboard focus rings, and non-empty accessible labels.",
        .props        = NULL,
        .prop_count   = 0u,
    },
    /* 1: buttons */
    {
        .slug         = "buttons",
        .category     = "Controls & Forms",
        .title        = "Buttons, Icon Buttons & Badges",
        .short_label  = "Buttons & Badges",
        .subtitle     = "Six semantic button variants, circular & custom-vector icon buttons, 70 built-in 24x24 icons, and reactive badges.",
        .badge        = "70 Icons",
        .overview     = "BUTTON computes foreground ink automatically via ig_wcag_on_color() across every theme preset. "
                        "By default, filled buttons carry Stonebreak tactile elevation (IG_ELEV_1 drop shadow, top specular rim & gloss sheen) and badges carry a subtle top rim; "
                        "pass .flat = true on BUTTON, ICON_BUTTON, or BADGE for a zero-elevation surface (no shadow/rim/sheen, crisp hairline border on TINTED/active controls & badges) suited to dense toolbars and status strips. "
                        "ICON_BUTTON also supports .shape = IG_BTN_CIRCLE, .size_rem / .icon_rem, custom 24x24 .on_paint_vec callbacks, and 70 built-in vector icons (including paired filled feedback icons HEART/HEART_FILL, PIN/PIN_FILL, THUMB_UP/THUMB_UP_FILL, THUMB_DOWN/THUMB_DOWN_FILL, STAR/STAR_FILL).",
        .code_title   = "components/buttons_example.c",
        .code_snippet =
            "ROW(.gap = rem(0.5f), .wrap = true) {\n"
            "    BUTTON(.label = \"Publish\", .icon = IG_ICON_ZAP,\n"
            "           .variant = IG_BTN_SOLID, .on_click = on_publish, .ud = app);\n"
            "    ICON_BUTTON(.icon_sig = play_icon.sig, .shape = IG_BTN_CIRCLE, .size_rem = 2.4f,\n"
            "                .a11y_label = \"Play or pause\", .variant = IG_BTN_SOLID, .on_click = on_play);\n"
            "    ICON_BUTTON(.on_paint_vec = paint_crystal_mark, .shape = IG_BTN_CIRCLE,\n"
            "                .a11y_label = \"Custom vector action\", .variant = IG_BTN_TINTED, .on_click = on_vec);\n"
            "    BADGE(.text = \"ISO C11\", .tone = IG_TONE_SUCCESS);\n"
            "}",
        .kb_contract  = "Tab focuses button; Enter or Space triggers on_click. Disabled buttons are skipped during keyboard activation and exposed as disabled to assistive tech.",
        .wcag_contract= "Solid/Danger ink uses exact linear luminance crossover (L ~ 0.19) for >= 4.5:1 contrast. Icon buttons enforce >= 24x24 px hit area and require a11y_label.",
        .props        = g_props_buttons,
        .prop_count   = (uint32_t)(sizeof(g_props_buttons) / sizeof(g_props_buttons[0])),
    },
    /* 2: selection */
    {
        .slug         = "selection",
        .category     = "Controls & Forms",
        .title        = "Selection Controls",
        .short_label  = "Selection Controls",
        .subtitle     = "Spring Checkbox, Spring Toggle Switch, Radio Group, Segmented Control, and Accessible Select Dropdown.",
        .badge        = "0 Layout",
        .overview     = "Every selection widget reads and writes a typed ig_sig_t directly. Flipping a checkbox, sliding a spring toggle, "
                        "or picking a segmented option updates bound GPU surfaces and derived memos with zero layout passes.",
        .code_title   = "components/selection_example.c",
        .code_snippet =
            "static const char *const k_modes[3] = { \"Vulkan\", \"WebGPU\", \"Static musl\" };\n"
            "CHECKBOX(.label = \"4x MSAA Vectors\", .checked = msaa_sig);\n"
            "TOGGLE(.label = \"OLED Grayscale\", .checked = oled_sig);\n"
            "RADIO_GROUP(.options = k_modes, .count = 3u, .selected = mode_sig, .horizontal = true);\n"
            "SEGMENTED(.labels = k_modes, .count = 3u, .active = seg_sig);\n"
            "SELECT(.label = \"Target\", .options = k_modes, .count = 3u, .selected = sel_sig);",
        .kb_contract  = "Space/Enter toggles Checkbox & Switch; Left/Right or Up/Down navigates Radio Group and Segmented Control; Enter/Space opens Select popup and Escape dismisses it.",
        .wcag_contract= "Exposes CHECKBOX, SWITCH, RADIO, TAB, and COMBOBOX roles with live CHECKED, SELECTED, and EXPANDED accessibility state flags.",
        .props        = g_props_selection,
        .prop_count   = (uint32_t)(sizeof(g_props_selection) / sizeof(g_props_selection[0])),
    },
    /* 3: sliders */
    {
        .slug         = "sliders",
        .category     = "Controls & Forms",
        .title        = "Sliders & Progress Meters",
        .short_label  = "Sliders & Progress",
        .subtitle     = "Horizontal, Vertical & Slim Media Scrub Sliders, buffered progress rails, and Analytical Vector Progress Rings.",
        .badge        = "Slim + Buffer",
        .overview     = "Bind widgets straight to a reactive f32 signal for 144Hz lockstep updates with zero layout passes. "
                        "IG_SLIDER_SLIM adds sleek label-less media scrub bars with hover-expanding thumbs, .buffered_sig secondary fills, "
                        "and user-only .on_input / .on_commit callbacks that prevent 60Hz seek feedback loops.",
        .code_title   = "components/sliders_example.c",
        .code_snippet =
            "ig_sig_f32_t pos = ig_tsig_f32(ctx, 74.0f);\n"
            "ig_sig_f32_t buf = ig_tsig_f32(ctx, 168.0f);\n"
            "SLIDER(.variant = IG_SLIDER_SLIM, .a11y_label = \"Track timeline\",\n"
            "       .value = pos.sig, .buffered_sig = buf.sig, .min_val = 0.0f, .max_val = 240.0f,\n"
            "       .on_input = on_scrub_preview, .on_commit = on_seek_commit, .ud = app);\n"
            "PROGRESS_BAR(.label = \"Output\", .value = level.sig, .tone = IG_TONE_ACCENT);\n"
            "PROGRESS_RING(.label = \"Ring\", .value = level.sig, .size_rem = 4.2f);",
        .kb_contract  = "Horizontal Slider responds to Left/Right, PageUp/PageDown, Home/End. Vertical Slider responds to Up/Down, Home/End. Dragging captures pointer until release.",
        .wcag_contract= "Publishes SLIDER and PROGRESSBAR roles with live numeric value_num, value_min, and value_max ranges plus >= 3:1 track/indicator contrast.",
        .props        = g_props_sliders,
        .prop_count   = (uint32_t)(sizeof(g_props_sliders) / sizeof(g_props_sliders[0])),
    },
    /* 4: text-inputs */
    {
        .slug         = "text-inputs",
        .category     = "Text & Code",
        .title        = "Text Inputs & Code Editor",
        .short_label  = "Text & Code Editor",
        .subtitle     = "Single-line TextField, multiline C11 Syntax-Highlighted Code Editor, and selectable copyable Code Blocks.",
        .badge        = "Gap Buffer",
        .overview     = "Powered by ig_doc_t — a growable UTF-8 gap buffer (no 4 KB cap) with incremental line indexing, mouse drag/word/line "
                        "selection, 2px analytical SDF caret (zero '|' string hacks), IME preedit underline, clipboard, and coalesced Undo/Redo. "
                        "CODE_EDITOR supports .wrap = true (soft line wrapping with blank continuation gutters and zero horizontal scrollbar), "
                        ".compact = true (IG_TYPE_CODE_SM 0.785rem density, 1.38x line height, slim 2-digit gutter), and .flush = true (zero-radius edge-to-edge card embedding).",
        .code_title   = "components/text_inputs_example.c",
        .code_snippet =
            "TEXTFIELD(.doc = field_doc, .value_sig = query.sig,\n"
            "          .placeholder = \"Filter components...\", .a11y_label = \"Search input\");\n"
            "CODE_EDITOR(.doc = src_doc, .lang = IG_LANG_C11, .line_numbers = true,\n"
            "            .wrap = true, .compact = true, .flush = true,\n"
            "            .w = pct(100.0f), .h = rem(11.0f), .a11y_label = \"C11 editor\");\n"
            "CODE_BLOCK(.title = \"snippet.c\", .code = src, .lang = IG_LANG_C11,\n"
            "           .copy_button = true, .show_copy_toast = true);\n"
            "SHELL_CMD(.cmd = \"igni verify --bin ./app --view default:\",\n"
            "          .desc = \"Run parallel viewport & WCAG verification matrix.\");",
        .kb_contract  = "Arrows, Ctrl+Left/Right word jump, Shift+Arrows selection, Home/End, Ctrl+A/C/X/V, Ctrl+Z/Y undo/redo, double-click word & triple-click line select. Single-key app shortcuts auto-suppress while focused.",
        .wcag_contract= "All C11 syntax token colors are calibrated per theme to >= 4.5:1 contrast. Crisp 2px SDF caret renders on physical pixel boundaries with zero color fringing.",
        .props        = g_props_text,
        .prop_count   = (uint32_t)(sizeof(g_props_text) / sizeof(g_props_text[0])),
    },
    /* 5: prose */
    {
        .slug         = "prose",
        .category     = "Text & Code",
        .title        = "Prose, Arched Text & Editorial Typography",
        .short_label  = "Prose & ArcText",
        .subtitle     = "Inline 88% code-chip prose (PROSE), curved/arched text (IG_ARC_TEXT / ARC_TEXT), IG_ALIGN_BASELINE rows, tabular numerals, variable weights, tracking, and multi-script Color Emoji.",
        .badge        = "Prose + ArcText",
        .overview     = "PROSE renders backticked tokens at 88% optical scale (ig_span_font_px) with reserved pill insets (ig_span_pill_insets) and clickable Quick-Doc links. "
                        "ARC_TEXT (IG_ARC_TEXT) places shaped UTF-8 glyphs along a circular arc driven by rise_rem or a reactive rise_rem_sig (dead-code-stripping to 0 B when unused). "
                        "Pair both with IG_ALIGN_BASELINE mixed-scale rows, OpenType .tabular_nums, .letter_spacing_em tracking, .weight overrides, and multi-font fallback + RGBA8 Color Emoji.",
        .code_title   = "components/editorial_typography_example.c",
        .code_snippet =
            "/* 1. Curved / Arched Text (IG_ARC_TEXT / ARC_TEXT) with reactive rise_rem_sig */\n"
            "ARC_TEXT(.text = \"STONEBREAK EDITORIAL\", .rise_rem_sig = rise.sig,\n"
            "         .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .letter_spacing_em = 0.04f);\n"
            "\n"
            "/* 2. Cross-axis baseline alignment + tabular numerals + weight & tracking */\n"
            "ROW(.align_y = IG_ALIGN_BASELINE, .gap = rem(0.45f), .wrap = true) {\n"
            "    TEXT(\"144\", .role = IG_TYPE_DISPLAY, .weight = IG_WEIGHT_BOLD, .tabular_nums = true);\n"
            "    TEXT(\"Hz\",  .role = IG_TYPE_H2, .fg_tok = IG_TOK_ACCENT_FG, .weight = IG_WEIGHT_SEMIBOLD);\n"
            "    TEXT(\"TRACKED\", .role = IG_TYPE_SMALL, .letter_spacing_em = 0.12f);\n"
            "}\n"
            "\n"
            "/* 3. Inline 88% code-chip prose with clickable Quick-Doc links */\n"
            "PROSE(.text = \"Call `ig_scope_alloc()` inside `on_mount()` for zero-leak state.\",\n"
            "      .role = IG_TYPE_BODY, .resolve_link = resolve_api_symbol, .on_link_click = open_doc);",
        .kb_contract  = "PROSE is drag-selectable and copyable (Ctrl+C) with clickable code chips; ARC_TEXT exposes its full UTF-8 string (or .a11y_label) and optional .heading_level to screen readers and igni ctl locators.",
        .wcag_contract= "ig_audit_window() verifies >= 4.5:1 WCAG AA contrast on every inline PROSE pill span and ARC_TEXT glyph run across all Dark and Light presets, and audits exact rotated ARC_TEXT bounds for overflow.",
        .props        = g_props_prose,
        .prop_count   = (uint32_t)(sizeof(g_props_prose) / sizeof(g_props_prose[0])),
    },
    /* 6: textarea */
    {
        .slug         = "textarea",
        .category     = "Text & Code",
        .title        = "TextArea (Soft-Wrapping Multi-Line Input)",
        .short_label  = "TextArea",
        .subtitle     = "Proportional multi-line soft-wrapping text area backed by growable UTF-8 gap-buffer ig_doc_t.",
        .badge        = "Soft-Wrap",
        .overview     = "TEXTAREA provides soft-wrapping multi-line text editing for comments, notes, and prompts without fixed 4 KB caps. "
                        "It grows smoothly between min_rows and max_rows before scrolling, shares ig_doc_t undo/redo, clipboard, IME preedit, "
                        "and crisp 2px physical-pixel SDF carets, and auto-owns its document when .doc is omitted.",
        .code_title   = "components/textarea_example.c",
        .code_snippet =
            "TEXTAREA(.value_sig       = note_sig.sig,\n"
            "         .placeholder     = \"Write review feedback...\",\n"
            "         .a11y_label      = \"Review comment\",\n"
            "         .min_rows        = 3u,\n"
            "         .max_rows        = 6u,\n"
            "         .submit_on_enter = true,\n"
            "         .on_submit       = on_post_comment,\n"
            "         .ud              = app);",
        .kb_contract  = "Arrows, Shift+Arrows, Ctrl+Left/Right word jump, Home/End, Ctrl+A/C/X/V, Ctrl+Z/Y undo/redo. Enter submits and Shift+Enter inserts a newline when submit_on_enter=true; otherwise Enter inserts a newline and Ctrl+Enter submits.",
        .wcag_contract= "Exposes IG_A11Y_ROLE_TEXTBOX with required a11y_label, visible 2px focus ring, >= 4.5:1 text contrast, and physical-pixel caret alignment at 1.0x/1.25x/1.5x DPI.",
        .props        = g_props_textarea,
        .prop_count   = (uint32_t)(sizeof(g_props_textarea) / sizeof(g_props_textarea[0])),
    },
    /* 7: layout-nav */
    {
        .slug         = "layout-nav",
        .category     = "Layout & Overlays",
        .title        = "Layout & Navigation",
        .short_label  = "Layout & Nav",
        .subtitle     = "Declarative Router, Responsive Hamburger Nav Menu, Declarative Breakpoints, Tabs, Breadcrumbs, Accordions, Chip Flow, Split Panes & Scroll.",
        .badge        = "Flex + Grid",
        .overview     = "Built directly atop Igni's owned DOD Flexbox, Flex-Wrap, and CSS Grid solver with flattened BOX/ROW/COL specs (zero nested .layout/.style sub-structs) and first-class custom COMPONENT/CONTAINER builders. ROUTER handles Hash/History routes, "
                        ":param matching, and lazy WASM chunks; IG_POS_STICKY pins scroll section headers at 0 extra layout passes; "
                        "and TABS, SEGMENTED, and ACCORDION ship with built-in gliding indicator and disclosure motion that snaps cleanly under prefers-reduced-motion.",
        .code_title   = "components/layout_nav_example.c",
        .code_snippet =
            "SCROLL(.scroll_y = true, .h = rem(12.0f)) {\n"
            "    BOX(.pos = IG_POS_STICKY, .inset = { .top = px(0.0f) }, .w = pct(100.0f),\n"
            "        .bg_tok = IG_TOK_SURFACE_ELEVATED) {\n"
            "        TEXT(\"Pinned Section Header\", .role = IG_TYPE_H3);\n"
            "    }\n"
            "}\n"
            "NAV_MENU(.items = nav_items, .item_count = 4u, .active_sig = tab_sig,\n"
            "         .collapse_rem = 58.0f, .show_active_pill = true);\n"
            "TABS(.labels = tabs, .count = 3u, .active = tab_sig);\n"
            "ACCORDION(.title = \"Details\", .open = acc_sig) { TEXT(\"Smooth disclosure\", .wrap = true); }",
        .kb_contract  = "NAV_MENU supports Enter/Space/Down to open Hamburger menu, Up/Down/Home/End inside menu, Escape to close & restore focus, and non-modal Tab-out. Left/Right moves between Tabs.",
        .wcag_contract= "Breakpoint-hidden nodes are excluded from layout, painting, hit-testing, Tab traversal, and ARIA so zero hidden focus traps can ever exist.",
        .props        = g_props_layout,
        .prop_count   = (uint32_t)(sizeof(g_props_layout) / sizeof(g_props_layout[0])),
    },
    /* 8: data-views */
    {
        .slug         = "data-views",
        .category     = "Lists, Tables & Grids",
        .title        = "Tables, Trees & Reorderable Lists",
        .short_label  = "Tables & Trees",
        .subtitle     = "Key-Value Rows, Sortable Data Table, Vector Sparkline, 100k Virtual List, Collapsible Tree, and DnD Reorderable List.",
        .badge        = "100k Rows",
        .overview     = "Handle massive telemetry streams without dropping a frame at 144Hz. VLIST mounts only O(visible) row scopes "
                        "(" IG_BENCH_VSCROLL_US_STR " scroll), Sparklines render crisp normalized-viewBox 2D vectors, and DND_LIST supports "
                        "64-bit keyed custom rows with zero-layout transform neighbor shifting, portal-clamped ghost pills, and Alt+Up/Alt+Down keyboard reorder.",
        .code_title   = "components/data_views_example.c",
        .code_snippet =
            "KV_ROW(.key = \"Core WASM\", .value = \"" IG_BENCH_CORE_WASM_RAW_STR " (" IG_BENCH_CORE_WASM_BR_STR " br)\", .tone = IG_TONE_SUCCESS);\n"
            "VLIST(.total_count = count_100k, .mount_row = mount_row);\n"
            "DND_LIST(.list_sig = order_ver.sig, .count_fn = get_count, .key_fn = get_key,\n"
            "         .label_fn = get_label, .mount_row = mount_pipeline_row,\n"
            "         .on_move_item = on_move_pipeline, .a11y_label = \"Pipeline stages\", .ud = app);",
        .kb_contract  = "Click or Enter on sortable Table headers toggles sort direction; Up/Down navigates Virtual List and Tree rows; Space/Enter expands Tree branches; drag or Alt+Up/Alt+Down reorders keyed DND_LIST rows (WCAG 2.5.7).",
        .wcag_contract= "Data tables wrap cleanly in horizontal scroll viewports on narrow screens so cells never clip or overlap at 310px @ 20px font.",
        .props        = g_props_data,
        .prop_count   = (uint32_t)(sizeof(g_props_data) / sizeof(g_props_data[0])),
    },
    /* 9: overlays-nav */
    {
        .slug         = "overlays-nav",
        .category     = "Layout & Overlays",
        .title        = "Overlays & Universal Navigation",
        .short_label  = "Overlays & Nav",
        .subtitle     = "Frosted Modal, Side Drawer, Anchored Popover, Cascading Context Menu, Tooltips, Toasts, Command Palette, Vimium Hints & Inspector.",
        .badge        = "Focus Trap",
        .overview     = "Every overlay is rendered in a top-level layer with Dual Kawase frosted backdrop blur, analytical erf drop shadows, "
                        "viewport flip-clamping, Escape dismissal hierarchy, and deterministic scope cleanup.",
        .code_title   = "components/overlays_example.c",
        .code_snippet =
            "MODAL(.title = \"Confirm Action\", .open = modal.sig) {\n"
            "    TEXT(\"Focus is trapped inside until Escape or Close.\", .wrap = true);\n"
            "    BUTTON(.label = \"Close\", .variant = IG_BTN_SOLID, .on_click = close_fn);\n"
            "}\n"
            "DRAWER(.title = \"Inspector Drawer\", .open = drawer.sig) { /* ... */ }\n"
            "HOVER_CARD(.anchor = btn_node, .align = IG_CENTER, .delay_ms = 420, .frosted = true, .suppress_sig = pop.sig) { /* ... */ }\n"
            "POPOVER(.anchor = btn_node, .align = IG_CENTER, .open = pop.sig, .frosted = true) {\n"
            "    ig_on_escape(ctx, win, on_unwind_inner_drawer, app); /* LIFO before popover closes */\n"
            "}\n"
            "ig_toast_push(ig_win_toasts(ctx, win), \"Saved cleanly\", IG_TONE_SUCCESS, 2000u);",
        .kb_contract  = "Escape follows strict dismissal hierarchy (Hints/Palette -> Context Menu -> scope-owned ig_on_escape unwind -> Modal -> Drawer -> Popover). Tab traps strictly inside open Modals and restores focus on close.",
        .wcag_contract= "Tooltips and Popovers clamp inside viewport margins automatically; Modals expose IG_A11Y_ROLE_DIALOG + IG_A11Y_STATE_MODAL; Toasts expose IG_A11Y_ROLE_ALERT.",
        .props        = g_props_overlays,
        .prop_count   = (uint32_t)(sizeof(g_props_overlays) / sizeof(g_props_overlays[0])),
    },
    /* 10: shader-canvas */
    {
        .slug         = "shader-canvas",
        .category     = "Canvas, Media & Shaders",
        .title        = "Shader Canvas",
        .short_label  = "Shader Canvas",
        .subtitle     = "Mount pre-compiled single-source GLSL 450 fragment shaders in exact retained scene Z-order with rounded clipping and 0% idle CPU.",
        .badge        = "144Hz / 0% Idle",
        .overview     = "Author one portable GLSL 450 fragment shader, lint and compile all GPU targets (Vulkan SPIR-V, WebGPU WGSL, and WebGL2) into one header with igni shader, and mount it via SHADER_CANVAS. Bind optional primary u_image (binding 1) and secondary u_image_b (binding 2, ig_shader_canvas_set_image_b) textures for GPU crossfades or LUTs, push up to 96 custom floats in paint-only path (0 layout passes), and pause automatically at 0% idle CPU.",
        .code_title   = "components/shader_canvas_example.c",
        .code_snippet =
            "/* Single-source GLSL 450 -> SPIR-V + WGSL + WebGL2 with optional u_image + u_image_b */\n"
            "ig_shader_t sh = ig_shader_register(ctx, &desc);\n"
            "s->canvas = SHADER_CANVAS(\n"
            "    .shader      = sh,\n"
            "    .image       = tex_a,            /* binding = 1: u_image */\n"
            "    .image_b     = tex_b,            /* binding = 2: u_image_b */\n"
            "    .w           = pct(100.0f), .h = rem(14.0f), .radius_rem = 0.75f,\n"
            "    .animate_sig = s->playing.sig,   /* false -> frozen, 0% idle CPU */\n"
            "    .on_frame    = on_viz_frame, .on_frame_ud = s,\n"
            "    .a11y_label  = \"Live GPU shader surface\",\n"
            ");\n"
            "/* Paint-only swap of u_image_b or u_params (0 layout passes) */\n"
            "ig_shader_canvas_set_image_b(ctx, s->canvas, next_tex_b);\n"
            "ig_shader_canvas_set_params(ctx, s->canvas, params, 4u);",
        .kb_contract  = "Decorative canvases (decorative = true) are skipped in Tab order and pointer-transparent (IG_PE_NONE). Interactive canvases with on_click expose IG_A11Y_ROLE_BUTTON, visible 2px focus ring, and Enter/Space activation.",
        .wcag_contract= "Display-rate frame subscriptions automatically respect prefers-reduced-motion, pausing animations cleanly. Ambient backdrops must keep foreground text contrast >= 4.5:1 across all Dark and Light presets.",
        .props        = g_props_shader_canvas,
        .prop_count   = (uint32_t)(sizeof(g_props_shader_canvas) / sizeof(g_props_shader_canvas[0])),
    },
    /* 11: shader-playground */
    {
        .slug         = "shader-playground",
        .category     = "Canvas, Media & Shaders",
        .title        = "Shader Playground",
        .short_label  = "Shader Playground",
        .subtitle     = "Drop-in live GLSL 450 editor, in-memory WGSL/WebGL2 & native SPIR-V compiler, inline line:col diagnostics, and split-pane or drawer-hosted preview.",
        .badge        = "Live GLSL",
        .overview     = "Embed a full interactive GLSL 450 authoring studio inside any card, tab, or workbench with responsive split-pane preview, Play/Pause, Copy, Reset, Ctrl+Enter compilation, and inline SH001..SH010 diagnostics. For frosted drawers or modals that live-patch an existing hero SHADER_CANVAS, use the editor-only variant to omit the internal preview and strip SPLIT_PANE from WASM while keeping edits across close/reopen.",
        .code_title   = "components/shader_playground_example.c",
        .code_snippet =
            "/* 1. Standalone split-pane SHADER_PLAYGROUND (responsive preview + slider uniforms) */\n"
            "SHADER_PLAYGROUND(\n"
            "    .title        = \"Energy Waves (GLSL 450)\",\n"
            "    .shader_name  = \"app.energy_waves\",\n"
            "    .initial_src  = k_my_glsl,\n"
            "    .animate_sig  = playing.sig,\n"
            "    .param_sigs   = { speed.sig, freq.sig, glow.sig },\n"
            "    .param_count  = 3u,\n"
            "    .frameless    = true,\n"
            "    .auto_compile = true,\n"
            ");\n"
            "\n"
            "/* 2. Frameless SHADER_PLAYGROUND_EDITOR inside a custom frosted SHOW drawer\n"
            " *    (dead-code-strips SPLIT_PANE in WASM, shares one toolbar row, keeps edits on close) */\n"
            "SHOW(drawer_open.sig, mount_hero_drawer, NULL, app);\n"
            "\n"
            "static void mount_hero_drawer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
            "    app_t *app = (app_t *)ud;\n"
            "    MOUNT(ctx, parent) {\n"
            "        BOX(.dir = IG_DIR_COL, .w = rem(28.0f), .h = pct(100.0f), .pad = pad_rem(0.75f),\n"
            "            .bg_tok = IG_TOK_SURFACE_POPOVER, .backdrop_blur = 20.0f, .elev = IG_ELEV_3) {\n"
            "            SHADER_PLAYGROUND_EDITOR(\n"
            "                .shader_name               = \"app.hero\",      /* auto-suffixed .live for safe Reset */\n"
            "                .initial_src               = k_hero_glsl,\n"
            "                .doc                       = app->hero_doc,   /* caller-owned: survives close/reopen */\n"
            "                .initial_shader            = app->hero_sh,\n"
            "                .external_canvas           = app->hero_cv,    /* live-patches full-bleed hero */\n"
            "                .animate_sig               = app->playing.sig,\n"
            "                .frameless                 = true,\n"
            "                .hide_title                = true,\n"
            "                .header_extra              = mount_wide_close_btns,\n"
            "                .header_extra_ud           = app,\n"
            "                .persist_shader_on_unmount = true,\n"
            "                .h                         = grow(1.0f),\n"
            "            );\n"
            "        }\n"
            "    }\n"
            "}",
        .kb_contract  = "Ctrl+Enter compiles and applies GLSL changes immediately. Tab cycles toolbar actions (Play/Pause, Copy, Reset, Compile & Run) and the GLSL editor; Escape exits editor focus cleanly.",
        .wcag_contract= "Inline SH001..SH010 diagnostics announce exact line:col errors with >= 4.5:1 contrast across all 4 Dark & Light presets. Play/Pause defaults to paused (0% idle CPU) and honors prefers-reduced-motion.",
        .props        = g_props_shader_playground,
        .prop_count   = (uint32_t)(sizeof(g_props_shader_playground) / sizeof(g_props_shader_playground[0])),
    },
    /* 12: data-async */
    {
        .slug         = "data-async",
        .category     = "Lists, Tables & Grids",
        .title        = "DataGrid & Loading States",
        .short_label  = "DataGrid & Loading States",
        .subtitle     = "100k-row virtualized DataGrid paired with declarative ResourceView, optimistic Action mutations, Skeleton, Spinner, Alert, and EmptyState.",
        .badge        = "100k Grid",
        .overview     = "DATA_GRID reuses a fixed pool of visible rows so scrolling across 100,000+ records and sorting or resizing columns causes zero node churn. Wrap transport-agnostic ig_resource_t data in one RESOURCE_VIEW call to automate skeletons, empty states, and retryable error banners, and attach scope-owned ACTION handles directly onto buttons and menu items for single-flight optimistic mutations.",
        .code_title   = "components/data_async_example.c",
        .code_snippet =
            "/* 1. Declarative async view + debounced input + single-flight optimistic ACTION */\n"
            "TEXTFIELD(.value_sig = query.sig, .debounce_ms = 200u, .on_change = on_search, .ud = app);\n"
            "ig_action_t *save = ACTION(ctx, .policy = IG_ACT_DROP_WHILE_PENDING,\n"
            "                           .optimistic = on_opt, .run = on_save, .rollback = on_rb,\n"
            "                           .toast_done = \"Saved\", .ud = app);\n"
            "BUTTON(.label = \"Save\", .variant = IG_BTN_SOLID, .action = save);\n"
            "\n"
            "RESOURCE_VIEW(.resource = fleet_res, .mount_ready = mount_grid,\n"
            "              .transition = IG_TRANS_FADE_UP,\n"
            "              .empty_title = \"No matching services\", .ud = app);\n"
            "\n"
            "/* 2. 100k-row DataGrid + standalone loading/status primitives */\n"
            "DATA_GRID(.cols = k_cols, .col_count = 4u, .row_count = 100000u,\n"
            "          .resizable_cols = true, .h = rem(15.0f),\n"
            "          .get_cell_text = fmt_row_cell, .ud = app);\n"
            "SKELETON(.kind = IG_SKELETON_TEXT, .lines = 3u, .active_sig = loading.sig);\n"
            "SPINNER(.label = \"Syncing cluster...\", .active_sig = loading.sig);\n"
            "ALERT(.tone = IG_ALERT_WARNING, .title = \"High p99 latency\",\n"
            "      .description = \"eu-central exceeded 45 ms target.\", .dismissible = true);",
        .kb_contract  = "DataGrid supports Up/Down, PageUp/PageDown, Home/End row navigation, Enter/Space row activation, and Enter/Space on sortable column headers. Dismissible Alert close buttons and EmptyState actions are fully Tab-reachable.",
        .wcag_contract= "DataGrid exposes grid, row, and column header semantics, Skeleton and Spinner freeze calmly under prefers-reduced-motion, Alert publishes assertive/polite live regions with >= 4.5:1 text contrast, and dismiss buttons enforce >= 24x24 px hit targets.",
        .props        = g_props_data_async,
        .prop_count   = (uint32_t)(sizeof(g_props_data_async) / sizeof(g_props_data_async[0])),
    },
    /* 13: forms-pickers */
    {
        .slug         = "forms-pickers",
        .category     = "Controls & Forms",
        .title        = "Forms & Pickers",
        .short_label  = "Forms & Pickers",
        .subtitle     = "FormField inline validation, searchable Single/Multi Combobox, drag-to-scrub NumberInput, Temporal DatePicker, and HSV ColorPicker.",
        .badge        = "5 Inputs",
        .overview     = "Every v0.4.0 input primitive binds directly to typed signals with zero boilerplate: FormField links labels and reactive errors, Combobox filters options live with removable chips, NumberInput drags horizontally to scrub values with units, DatePicker runs pure-C11 Temporal calendar math, and ColorPicker edits HSV/RGB/Hex in real time.",
        .code_title   = "components/forms_pickers_example.c",
        .code_snippet =
            "FORM_FIELD(.label = \"Workspace Slug\", .required = true,\n"
            "           .helper = \"Lowercase letters, digits, and hyphens.\",\n"
            "           .error_sig = slug_err.sig) {\n"
            "    TEXTFIELD(.value_sig = slug.sig, .placeholder = \"stonebreak-ui\",\n"
            "              .a11y_label = \"Workspace slug\");\n"
            "}\n"
            "COMBOBOX(.label = \"Features\", .options = k_feats, .count = 6u,\n"
            "         .multi = true, .initial_mask = 0x5u);\n"
            "NUMBER_INPUT(.label = \"Blur Radius\", .unit = \"px\", .value = blur.sig,\n"
            "             .min_val = 0.0f, .max_val = 48.0f, .step = 1.0f);\n"
            "DATE_PICKER(.label = \"Release Window\", .range_mode = true,\n"
            "            .initial = ig_plain_date(2026, 6, 10),\n"
            "            .initial_end = ig_plain_date(2026, 6, 24));\n"
            "COLOR_PICKER(.label = \"Accent Tint\", .color = accent_rgba.sig);",
        .kb_contract  = "Combobox filters as you type with Up/Down/Enter/Escape and Backspace chip removal. NumberInput supports Up/Down (Shift = 10x), Home/End, and horizontal label/unit drag-scrubbing. DatePicker navigates days with Arrows, PageUp/PageDown for months, and Escape to close. ColorPicker sliders and swatches respond to Arrows and Enter/Space.",
        .wcag_contract= "FormField propagates required and error semantics to child controls; Combobox, DatePicker, and ColorPicker popovers clamp strictly inside the nearest portal root (ig_node_is_portal_root) with >= 4.5:1 contrast and 2px focus rings.",
        .props        = g_props_forms_pickers,
        .prop_count   = (uint32_t)(sizeof(g_props_forms_pickers) / sizeof(g_props_forms_pickers[0])),
    },
    /* 14: desktop-media */
    {
        .slug         = "desktop-media",
        .category     = "Canvas, Media & Shaders",
        .title        = "Media, Chrome & Charts",
        .short_label  = "Media, Chrome & Charts",
        .subtitle     = "Hover-switch MenuBar, direct-to-metal GPU Image with blurred backdrops, Avatar with fallback & status dot, and multi-series vector Chart.",
        .badge        = "GPU + 4x MSAA",
        .overview     = "Build full desktop workstations and media apps in pure C11: MenuBar delivers File/Edit/View hover-switching with checkable items, Image renders hardware GPU textures with Contain/Cover/Fill fit, blurred tinted backdrops, and declarative .url / .url_sig context-LRU async loading (.placeholder_skeleton, .fallback_icon, .accent_out_sig), Avatar falls back cleanly to WCAG initials or icons, and Chart plots multi-series 4x MSAA line/area/bar graphs with hover crosshairs.",
        .code_title   = "components/desktop_media_example.c",
        .code_snippet =
            "MENU_BAR(.menus = k_menus, .menu_count = 3u);\n"
            "\n"
            "/* Hardware GPU texture with Cover fit, rounded clip & mip-assisted blur backdrop */\n"
            "ig_image_t art = ig_image_create_rgba8(ctx, pixels, 128u, 128u,\n"
            "                                       IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP);\n"
            "ig_image_own_in_scope(ctx, art);\n"
            "IMAGE(art, .w = pct(100.0f), .h = rem(10.0f), .fit = IG_FIT_COVER,\n"
            "      .radius_rem = 0.65f, .blur_px = 18.0f, .saturation = 1.2f,\n"
            "      .alt = \"Blurred ambient album artwork\");\n"
            "\n"
            "AVATAR(.image = portrait, .name = \"Ada Lovelace\",\n"
            "       .size = IG_AVATAR_LG, .status = IG_AVATAR_STATUS_ONLINE);\n"
            "CHART(.title = \"Frame Time (ms)\", .series = k_series, .series_count = 3u,\n"
            "      .x_labels = k_ticks, .x_label_count = 8u,\n"
            "      .mode = IG_CHART_AREA, .y_unit = \"ms\", .h = rem(13.0f));",
        .kb_contract  = "MenuBar opens with Click, Enter, Space, or Down; Left/Right switches top-level menus (hover switches seamlessly while open), Up/Down moves items, and Escape closes and restores focus. Chart and Image expose descriptive accessible names.",
        .wcag_contract= "Avatar auto-computes >= 4.5:1 ink on initials badges via ig_wcag_on_color(). Blurred Image backdrops keep foreground overlays >= 4.5:1 across Dark and Light themes. Chart series use theme-calibrated high-contrast strokes and legible hover tooltips.",
        .props        = g_props_desktop_media,
        .prop_count   = (uint32_t)(sizeof(g_props_desktop_media) / sizeof(g_props_desktop_media[0])),
    },
    /* 15: ai-chat */
    {
        .slug         = "ai-chat",
        .category     = "AI & Agent",
        .title        = "AI & Agent",
        .short_label  = "AI & Agent",
        .subtitle     = "Transport-agnostic OpenAI SSE + tool-calling controller (ig_agent_t) paired with IG_CHAT_THREAD, IG_TOOL_STEP, and IG_CHAT_COMPOSER.",
        .badge        = "Pure C11 SSE",
        .overview     = "Build local or remote AI assistants in pure ISO C11 with zero HTTP, TLS, or OS headers in core. ig_agent_t parses byte-granular SSE, NDJSON, and single-JSON responses, suppresses inline tool-call envelopes mid-stream, and dispatches native or inline tool calls sequentially. IG_CHAT_THREAD stays pinned to the bottom without scroll lag, IG_TOOL_STEP shows chronological tool timelines with collapsible code drawers, and IG_CHAT_COMPOSER keeps a fixed-height Send/Stop footer with paint-only tok/s readouts.",
        .code_title   = "components/ai_agent_example.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "static void tool_audit(ig_ctx_t *ctx, ig_agent_t *ag, const char *call_id,\n"
            "                       const char *args_json, void *ud) {\n"
            "    (void)args_json; (void)ud;\n"
            "    uint32_t ti = ig_agent_turn_count(ag) - 1u;\n"
            "    ig_agent_add_step(ctx, ag, ti, IG_AGENT_STEP_DONE,\n"
            "                      \"ig_audit_window\", \"0 issues\", NULL, NULL);\n"
            "    ig_agent_tool_finish(ctx, ag, call_id, \"{\\\"ok\\\":true,\\\"issues\\\":0}\");\n"
            "}\n"
            "\n"
            "/* 1. Create scope-owned agent with pluggable transport (HTTP, fetch, or mock SSE) */\n"
            "ig_agent_tool_t tools[1] = {\n"
            "    { .name = \"audit_ui\", .description = \"Run WCAG audit\", .execute = tool_audit, .ud = app },\n"
            "};\n"
            "ig_agent_t *ag = ig_agent_create(ctx, &(ig_agent_desc_t){\n"
            "    .system_prompt  = \"You are a concise C11 UI engineer.\",\n"
            "    .endpoint       = \"http://localhost:11434/v1/chat/completions\",\n"
            "    .model          = \"qwen2.5-coder:7b\",\n"
            "    .tools          = tools, .tool_count = 1u,\n"
            "    .send_request   = host_post_sse,\n"
            "    .cancel_request = host_abort_sse,\n"
            "    .ud             = app,\n"
            "});\n"
            "\n"
            "/* 2. Mount thread, tool step timeline, and fixed-height composer */\n"
            "COL(.w = pct(100.0f), .h = grow(1.0f), .gap = rem(0.65f)) {\n"
            "    CHAT_THREAD(.agent = ag, .assistant_label = \"Igni Agent\",\n"
            "                .empty_title = \"Ask the agent\", .h = grow(1.0f));\n"
            "    CHAT_COMPOSER(.agent = ag, .placeholder = \"Message the agent...\");\n"
            "}",
        .kb_contract  = "Enter submits in IG_CHAT_COMPOSER while Shift+Enter inserts a newline. Clicking or pressing Enter/Space on any IG_TOOL_STEP row with attached code toggles its drawer. Quick-prompt chips, Send/Stop, and copy buttons follow visual Tab order.",
        .wcag_contract= "IG_CHAT_THREAD exposes a labeled scroll region; IG_TOOL_STEP exposes STATUS for passive rows and focusable BUTTON with >= 24x24 px height for expandable code drawers; IG_CHAT_COMPOSER keeps Send/Stop and tok/s readouts >= 4.5:1 across all Dark and Light presets with 0 layout jitter.",
        .props        = g_props_ai_chat,
        .prop_count   = (uint32_t)(sizeof(g_props_ai_chat) / sizeof(g_props_ai_chat[0])),
    },
    /* 16: lists-collections */
    {
        .slug         = "lists-collections",
        .category     = "Lists, Tables & Grids",
        .title        = "List Items, Inline Edit & 2D Virtual Grid",
        .short_label  = "Lists & 2D Card Grid",
        .subtitle     = "Multi-slot LIST_ITEM rows with hover-reveal actions, F2/double-click INLINE_EDIT, scoped ig_keymap_t, and 100k-item 2D responsive VGRID.",
        .badge        = "100k 2D Grid",
        .overview     = "LIST_ITEM composes leading icons/images, auto-ellipsized title/subtitle body columns (min_w = 0), meta text, hover-reveal trailing actions (0 layout shift), and deep-cloned context menus. Pair it with ig_list_store_t + FOR_STORE (IG_STORE_AT / IG_ROW_AT) for zero-remount keyed row reconciliation, INLINE_EDIT for in-place click/F2 renaming, ig_keymap_t for single-source shortcuts, and VGRID + ig_selection_t for O(visible) 100,000-card responsive grids.",
        .code_title   = "components/lists_vgrid_example.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "ig_selection_t *sel = ig_selection_create(ctx, IG_SEL_MULTI);\n"
            "LIST_ITEM(.leading_icon = IG_ICON_LAYERS, .title_sig = name.sig,\n"
            "          .subtitle = \"SoA scene pool\", .meta = \"64 B\",\n"
            "          .mount_trailing = mount_row_actions, .trailing_on_hover = true,\n"
            "          .selection = sel, .item_key = 101u, .menu_items = row_menu, .menu_count = 3u);\n"
            "INLINE_EDIT(.value_sig = name.sig, .a11y_label = \"Rename item\",\n"
            "            .on_commit = on_rename_commit, .ud = app);\n"
            "VGRID(.total_count = total_100k.sig, .selection = sel,\n"
            "      .min_col_rem = 9.5f, .row_height_rem = 6.2f, .h = rem(18.0f),\n"
            "      .mount_cell = mount_asset_card, .a11y_label = \"100k asset grid\", .ud = app);",
        .kb_contract  = "LIST_ITEM supports Click, Ctrl+Click toggle, Shift+Click range, Enter/Space, and Shift+F10 context menus; hover-reveal actions appear on focus-within too. INLINE_EDIT activates on F2, Enter, or double-click, commits on Enter/blur, and reverts on Escape. VGRID supports 2D Arrow keys, Home/End, PageUp/PageDown, and Ctrl+A.",
        .wcag_contract= "Every row and trailing action preserves >= 24x24 px hit targets and >= 4.5:1 text contrast across Dark and Light themes. Ellipsized titles attach automatic full-text tooltips, and VGRID mounts only O(visible) cells so keyboard and ARIA traversal stay instant.",
        .props        = g_props_lists_collections,
        .prop_count   = (uint32_t)(sizeof(g_props_lists_collections) / sizeof(g_props_lists_collections[0])),
    },
    /* 17: canvas-2d */
    {
        .slug         = "canvas-2d",
        .category     = "Canvas, Media & Shaders",
        .title        = "Canvas2D Painter & Pan/Zoom Viewport",
        .short_label  = "2D Canvas",
        .subtitle     = "Immediate-inside-retained 2D vector/text/image painter (IG_CANVAS_2D) with zero-alloc hit regions and infinite ig_viewport_2d_t pan/zoom.",
        .badge        = "0-Alloc 2D",
        .overview     = "Mount CANVAS_2D once as a retained layout node and stream immediate 2D draw calls (shadows, rounded rects, gradients, lines, cubic Beziers, dashed strokes, arcs, shaped text, GPU images, and hit regions) directly into ig_render_plan_t with zero per-frame heap allocations. Attach ig_viewport_2d_t for drag-pan, cursor-anchored wheel zoom, pinch zoom, and fit-to-bounds across Vulkan, WebGPU, and WebGL2.",
        .code_title   = "components/canvas_2d_example.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "static void paint_graph(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {\n"
            "    const ig_tokens_t *tk = ig_ctx_tokens(ctx);\n"
            "    graph_rt_t *rt = (graph_rt_t *)ud;\n"
            "    ig_paint_save(p);\n"
            "    ig_paint_apply_viewport(p, &rt->vp);\n"
            "    ig_paint_cubic_bezier(p, p0, c1, c2, p1, 2.2f, tk->accent);\n"
            "    ig_paint_round_rect(p, card, ig_radii_all(8.0f), tk->surface_card, 1.5f, tk->accent, 0.14f);\n"
            "    ig_paint_text(p, \"Signal Graph\", pos, IG_ALIGN_START, IG_TYPE_H3, IG_FONT_WEIGHT_SEMIBOLD, tk->fg_primary);\n"
            "    ig_paint_hit_rect(p, 1u, card, IG_CURSOR_POINTER, \"Click to inspect Signal Graph\");\n"
            "    ig_paint_restore(p);\n"
            "}\n"
            "\n"
            "ig_viewport_2d_init(&rt->vp, 0.35f, 3.0f);\n"
            "CANVAS_2D(.w = pct(100.0f), .h = rem(20.0f), .radius_rem = 0.65f, .bg_tok = IG_TOK_SURFACE_BASE,\n"
            "          .viewport = &rt->vp, .watch_sig = rt->watch.sig, .on_paint = paint_graph,\n"
            "          .on_hit = on_node_hit, .a11y_label = \"Interactive signal graph canvas\", .ud = rt);",
        .kb_contract  = "Canvas toolbar buttons (Zoom In/Out, Fit Graph, Reset View) are full Tab-navigable controls with Enter/Space activation. Pointer drag pans the camera, mouse wheel zooms around the cursor, and hit regions dispatch hover tooltips and click events in top-most z-order.",
        .wcag_contract= "Drawn node titles and metadata resolve live theme tokens (fg_primary / fg_secondary over surface_card) for >= 4.5:1 contrast across all Dark and Light presets. Canvas exposes a descriptive a11y_label and updates with 0 layout passes.",
        .props        = g_props_canvas_2d,
        .prop_count   = (uint32_t)(sizeof(g_props_canvas_2d) / sizeof(g_props_canvas_2d[0])),
    },
};

static const site_comp_page_t *site_get_comp_page(uint32_t idx) {
    if (idx >= SITE_COMP_COUNT) idx = 0u;
    return &g_comp_pages[idx];
}

static const site_comp_catalog_item_t *site_get_comp_catalog(uint32_t *out_count) {
    if (out_count) *out_count = SITE_COMP_CATALOG_MAX;
    return g_comp_catalog;
}

#endif /* IGNI_FLAGSHIP_SITE_COMPONENTS_DATA_H */
