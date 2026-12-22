#ifndef IGNITE_FLAGSHIP_SITE_COMPONENTS_DATA_H
#define IGNITE_FLAGSHIP_SITE_COMPONENTS_DATA_H

#include "site_state.h"
#include "site_benchmarks_data.h"

/* ==================== Searchable 40-Component Retained Catalog ==================== */

static const site_comp_catalog_item_t g_comp_catalog[SITE_COMP_CATALOG_MAX] = {
    /* Controls (Page 1: buttons) */
    { "Button",            "Controls",      1u, "6 Variants", "SOLID, TINTED, SURFACE, OUTLINE, GHOST & DANGER with WCAG auto-ink.",          IUI_ICON_ZAP },
    { "Icon Button",       "Controls",      1u, "WCAG 2.5.8", "Square icon-only action button with mandatory accessible label & tooltip.",    IUI_ICON_SPARKLES },
    { "Badge",             "Controls",      1u, "6 Tones",    "Semantic status pill with optional reactive string signal binding.",           IUI_ICON_CHECK },
    /* Selection (Page 2: selection) */
    { "Spring Checkbox",   "Selection",     2u, "144Hz",      "Animated checkmark bound to a bool signal; zero layout work on toggle.",       IUI_ICON_CHECK },
    { "Toggle Switch",     "Selection",     2u, "Spring",     "Physical thumb-slide toggle with optional sublabel and Space/Enter activation.", IUI_ICON_SLIDERS },
    { "Radio Group",       "Selection",     2u, "Exclusive",  "Horizontal or vertical radio options bound to an i32 reactive index signal.",  IUI_ICON_PLAY },
    { "Segmented Control", "Selection",     2u, "Pill Bar",   "Compact multi-option toggle bar with WCAG focus ring and arrow navigation.",   IUI_ICON_LAYERS },
    { "Select Dropdown",   "Selection",     2u, "Escaping",   "Accessible combobox popup with flip-clamping and keyboard item cycling.",      IUI_ICON_CHEVRON_DOWN },
    /* Sliders & Progress (Page 3: sliders) */
    { "Horizontal Slider", "Range",         3u, "Pointer+KB", "Slim pill rail, tactile circular knob, live value readout, and arrow stepping.", IUI_ICON_SLIDERS },
    { "Vertical Slider",   "Range",         3u, "Fader",      "Vertical rail and circular thumb with Up/Down stepping bound to an f32 signal.", IUI_ICON_SLIDERS },
    { "Progress Bar",      "Range",         3u, "0 Layout",   "Smooth linear progress meter updating fill width in paint-only path.",         IUI_ICON_ARROW_RIGHT },
    { "Progress Ring",     "Range",         3u, "4x MSAA",    "Analytical 2D vector arc gauge tessellated smoothly at any DPI scale.",        IUI_ICON_SPARKLES },
    /* Text Inputs, Prose & TextArea (Pages 4..6: text-inputs, prose, textarea) */
    { "TextField",         "Text & Code",   4u, "Gap Buffer", "Single-line UTF-8 input with 2px analytical SDF caret, IME & clipboard.",      IUI_ICON_SEARCH },
    { "Code Editor",       "Text & Code",   4u, "C11 Syntax", "Virtualized multiline gap-buffer editor with soft line wrap (.wrap), .compact (IUI_TYPE_CODE_SM), .flush embedding, line numbers & undo/redo.", IUI_ICON_CODE },
    { "Code Block",        "Text & Code",   4u, "Selectable", "Drag-selectable syntax-highlighted C11/JSON/Shell block with Copy button.",  IUI_ICON_TERMINAL },
    { "Shell Command",     "Text & Code",   4u, "Copy+Sh",    "Compact terminal strip with shell syntax highlighting and one-click copy.",  IUI_ICON_TERMINAL },
    { "Prose",             "Text & Code",   5u, "88% Chips",  "Inline backtick code-chip prose with 88% optical scale, reserved pill insets & Quick-Doc links.", IUI_ICON_FILE },
    { "TextArea",          "Text & Code",   6u, "Soft-Wrap",  "Soft-wrapping proportional multi-line text area backed by growable UTF-8 gap-buffer iui_doc_t.", IUI_ICON_CODE },
    /* Layout & Navigation (Page 7: layout-nav) */
    { "Responsive Nav Menu","Layout & Nav", 7u, "Hamburger",  "Single-row inline nav tabs that swap cleanly to an accessible Hamburger menu below collapse_rem.", IUI_ICON_MENU },
    { "Tabs",              "Layout & Nav",  7u, "ARIA Tabs",  "Active-indicator tab bar switching IUI_SWITCH scopes cleanly on selection.",   IUI_ICON_LAYERS },
    { "Breadcrumbs",       "Layout & Nav",  7u, "Path Trail", "Interactive hierarchical path strip with click callbacks per segment.",        IUI_ICON_CHEVRON_RIGHT },
    { "Accordion",         "Layout & Nav",  7u, "Scope-Safe", "Collapsible disclosure panel backed by a bool signal and clean scope swap.",   IUI_ICON_CHEVRON_DOWN },
    { "Chip Flow",         "Layout & Nav",  7u, "Flex-Wrap",  "Variable-count wrapping filter pill strip with zero horizontal overflow.",     IUI_ICON_MENU },
    { "Split Pane",        "Layout & Nav",  7u, "H & V Drag", "Draggable horizontal/vertical divider with double-click ratio reset.",         IUI_ICON_WINDOW },
    { "Scroll Container",  "Layout & Nav",  7u, "0 Layout",   "144Hz smooth-damped viewport with pill scrollbars and anti-hijack latch.",     IUI_ICON_LAYERS },
    /* Data Views (Page 8: data-views) */
    { "Key-Value Row",     "Data Views",    8u, "Telemetry",  "Aligned label/value row with optional reactive value_sig and tone styling.",   IUI_ICON_FILE },
    { "Sortable Table",    "Data Views",    8u, "Sort+Sel",   "Weighted multi-column data table with clickable asc/desc column sorting.",     IUI_ICON_MENU },
    { "Vector Sparkline",  "Data Views",    8u, "ViewBox",    "Full-width normalized-viewBox 2D vector area chart driven by version_sig.",    IUI_ICON_ZAP },
    { "100k Virtual List", "Data Views",    8u, "O(visible)", "100,000-row virtualized viewport mounting only visible rows at " IUI_BENCH_VSCROLL_US_STR ".", IUI_ICON_TERMINAL },
    { "Tree & DnD List",   "Data Views",    8u, "Interactive","Collapsible hierarchical tree view + drag-and-drop reorderable list.",         IUI_ICON_FOLDER },
    /* Overlays & Universal Nav (Page 9: overlays-nav) */
    { "Frosted Modal",     "Overlays",      9u, "Focus Trap", "Focus-trapped frosted backdrop dialog with Escape & scrim dismissal.",         IUI_ICON_WINDOW },
    { "Side Drawer",       "Overlays",      9u, "Slide-In",   "Contextual left/right frosted drawer with Kawase blur and smooth slide.",      IUI_ICON_LAYERS },
    { "Anchored Popover",  "Overlays",      9u, "Auto-Flip",  "Node-anchored floating popover that flip-clamps cleanly inside viewport.",     IUI_ICON_SPARKLES },
    { "Context Menu",      "Overlays",      9u, "Cascading",  "Multi-level cascading menu with submenus, icons, and shortcut hints.",         IUI_ICON_MENU },
    { "Tooltip",           "Overlays",      9u, "450ms Delay","Viewport-clamped hover tooltip with 450 ms desktop delay and keyboard support.", IUI_ICON_EYE },
    { "Toast",             "Overlays",      9u, "Alert",      "Auto-dismissing tone-coded notification stack with IUI_A11Y_ROLE_ALERT.",      IUI_ICON_ZAP },
    { "Command Palette",   "Overlays",      9u, "Ctrl+K",     "Fuzzy-search global command launcher indexing routes, docs & actions.",        IUI_ICON_SEARCH },
    { "Vimium Hints",      "Overlays",      9u, "Ctrl+J",     "Keyboard-only link/button hint overlay for zero-mouse navigation.",            IUI_ICON_ZAP },
    { "Element Inspector", "Overlays",      9u, "Ctrl+Shift+I","Live interactive box-model, layout & WCAG contrast inspector overlay.",       IUI_ICON_EYE },
    /* Custom GPU Shaders (Page 10: shader-canvas) */
    { "Shader Canvas",     "GPU Shaders",  10u, "SPIR-V+WGSL", "First-class custom fragment shader surface (512B UBO, 0-layout, 144Hz/0% idle).", IUI_ICON_SPARKLES },
};

/* ==================== Per-Page API Options Tables ==================== */

static const site_comp_prop_t g_props_buttons[] = {
    { "label",      "const char *",      "NULL",            "Visible button text (also used as default a11y label)." },
    { "a11y_label", "const char *",      "label",           "Explicit accessibility name; required for IUI_ICON_BUTTON." },
    { "variant",    "iui_btn_variant_t", "IUI_BTN_SURFACE", "SOLID, TINTED, SURFACE, OUTLINE, GHOST, or DANGER." },
    { "icon",       "iui_icon_t",        "IUI_ICON_NONE",   "Optional crisp 2D vector icon rendered beside the label." },
    { "disabled",   "bool",              "false",           "Blocks pointer/keyboard activation and sets A11Y_DISABLED." },
    { "on_click",   "iui_ev_fn",         "NULL",            "Scope-owned click & Space/Enter handler (auto-unregistered)." },
    { "tone",       "iui_tone_t",        "IUI_TONE_DEFAULT","Badge semantic tone: DEFAULT, ACCENT, SUCCESS, WARNING, DANGER, MUTED." },
};

static const site_comp_prop_t g_props_selection[] = {
    { "checked",    "iui_sig_t (bool)",  "required",        "Reactive boolean signal bound to Checkbox or Toggle Switch." },
    { "selected",   "iui_sig_t (i32)",   "required",        "Reactive 0-based index signal for Radio Group or Select." },
    { "active",     "iui_sig_t (i32)",   "required",        "Reactive 0-based index signal for Segmented Control." },
    { "options",    "const char *const*","required",        "Array of option labels rendered by Radio Group or Select." },
    { "horizontal", "bool",              "false",           "Lays out Radio Group in a wrapping horizontal row." },
    { "on_change",  "callback",          "NULL",            "Optional notification fired immediately after signal write." },
};

static const site_comp_prop_t g_props_sliders[] = {
    { "value",      "iui_sig_t (f32)",   "required",        "Shared reactive float signal synced across sliders & meters." },
    { "min_val",    "float",             "0.0f",            "Minimum numeric value for Slider H / Slider V." },
    { "max_val",    "float",             "1.0f",            "Maximum numeric value (defaults to 1.0f if <= min_val)." },
    { "step",       "float",             "0.05f",           "Increment applied on keyboard Arrow key presses." },
    { "tone",       "iui_tone_t",        "IUI_TONE_ACCENT", "Semantic fill color for Progress Bar and Progress Ring." },
    { "size_rem",   "float",             "3.5f",            "Diameter of the analytical vector Progress Ring in rem." },
};

static const site_comp_prop_t g_props_text[] = {
    { "doc",         "iui_doc_t",          "auto-created",    "Generational UTF-8 gap-buffer document handle (unlimited size)." },
    { "value_sig",   "iui_sig_t (str)",    "IUI_SIG_NULL",    "Optional bidirectional string signal for TextField." },
    { "placeholder", "const char *",       "NULL",            "Muted hint text displayed when TextField is empty." },
    { "lang",        "iui_lang_t",         "IUI_LANG_NONE",   "IUI_LANG_C11, IUI_LANG_JSON, or IUI_LANG_SH WCAG AA+ highlighting." },
    { "line_numbers","bool",               "false",           "Renders aligned monospace gutter in Code Editor." },
    { "wrap",        "bool",               "false",           "Soft-wraps long lines to editor width with blank continuation gutters, zero horizontal scrollbar & accurate caret/selection hit-testing." },
    { "compact",     "bool",               "false",           "Compact IDE density using IUI_TYPE_CODE_SM (0.785rem), 1.38x line height & slim 2-digit gutter." },
    { "flush",       "bool",               "false",           "Zero-radius transparent background for seamless edge-to-edge embedding inside parent cards." },
    { "on_change",   "iui_text_change_fn", "NULL",            "Fires whenever text, undo, redo, or paste modifies the doc." },
};

static const site_comp_prop_t g_props_prose[] = {
    { "text",           "const char *",             "required",              "Plain UTF-8 prose; backticked `code` spans render as 88% optical pills." },
    { "role",           "iui_type_role_t",          "IUI_TYPE_BODY",         "Typographic role controlling base font size and line-height." },
    { "fg_tok",         "iui_color_tok_t",          "IUI_TOK_FG_SECONDARY",  "Semantic foreground color token resolved atomically per theme." },
    { "wrap / no_wrap", "bool",                     "wrap=true",             "Prose wraps by default; set .no_wrap = true for single-line spans." },
    { "selectable",     "bool",                     "true",                  "Drag-selectable by default; set .non_selectable = true to disable." },
    { "resolve_link",   "iui_prose_link_resolve_fn","NULL",                  "Optional resolver returning non-zero link_id for clickable Quick-Doc chips." },
    { "on_link_click",  "iui_span_click_fn",        "NULL",                  "Callback invoked when the reader clicks a resolved code-chip link." },
    { "a11y_label",     "const char *",             "NULL",                  "Optional explicit accessible name override." },
};

static const site_comp_prop_t g_props_textarea[] = {
    { "doc",            "iui_doc_t",                "auto-created",          "Optional UTF-8 gap-buffer handle; auto-created & scope-owned if NULL." },
    { "value_sig",      "iui_sig_t (str)",          "IUI_SIG_NULL",          "Optional bidirectional UTF-8 string signal synced on edit." },
    { "placeholder",    "const char *",             "NULL",                  "Hint text shown when the document is empty." },
    { "a11y_label",     "const char *",             "required",              "Accessible label announced by screen readers and igni ctl locators." },
    { "min_rows",       "uint32_t",                 "3u",                    "Minimum visible soft-wrapped text rows." },
    { "max_rows",       "uint32_t",                 "6u",                    "Maximum auto-grow rows before switching to smooth vertical scroll." },
    { "monospace",      "bool",                     "false",                 "false = proportional body font, true = monospace font." },
    { "submit_on_enter","bool",                     "false",                 "true: Enter submits & Shift+Enter inserts newline; false: Ctrl+Enter submits." },
    { "on_change",      "iui_text_change_fn",       "NULL",                  "Callback fired on insert, delete, paste, undo, or redo." },
    { "on_submit",      "iui_text_change_fn",       "NULL",                  "Callback fired on Enter (submit_on_enter=true) or Ctrl+Enter." },
};

static const site_comp_prop_t g_props_layout[] = {
    { "items",          "const iui_nav_item_t *","required",      "Navigation entries (label, icon, optional shortcut, on_select) for IUI_NAV_MENU." },
    { "collapse_rem",   "float",                "0 (uses bp)",    "Exact rem threshold below which IUI_NAV_MENU swaps to Hamburger (e.g. 72.0f)." },
    { "show_from_bp",   "iui_bp_rule_t",        "IUI_BP_ANY",     "IUI_FROM_BP(bp) / IUI_UNTIL_BP(bp) / IUI_BELOW_BP(bp) declarative responsive rules." },
    { "labels",         "const char *const*",   "required",       "Array of labels for Tabs or Chip Flow." },
    { "active",         "iui_sig_t (i32)",      "required",       "Reactive active index for Nav Menu / Tabs / Chip Flow." },
    { "open",           "iui_sig_t (bool)",     "auto-created",   "Reactive disclosure state for IUI_ACCORDION." },
    { "ratio",          "iui_sig_t (f32)",      "0.5f",           "Reactive split ratio clamped within [min_ratio..max_ratio]." },
    { "scroll_y",       "bool",                 "true",           "Enables 144Hz smooth scrolling with zero layout passes." },
};

static const site_comp_prop_t g_props_data[] = {
    { "cols",       "iui_table_col_t *", "required",        "Column titles, flex grow weights, and sortable flags." },
    { "sort_col",   "iui_sig_t (i32)",   "IUI_SIG_NULL",    "Reactive sorted column index (-1 = unsorted)." },
    { "samples",    "const float *",     "required",        "Sample buffer rendered via normalized-viewBox 2D vector path." },
    { "version_sig","iui_sig_t (i32)",   "IUI_SIG_NULL",    "Bump this signal to re-tessellate Sparkline in-place." },
    { "total_count","iui_sig_t (i32)",   "required",        "Virtual row count (tested to 100,000+ rows at " IUI_BENCH_VSCROLL_US_STR ")." },
    { "on_reorder", "callback",          "NULL",            "Fired with (from_idx, to_idx) after DnD drop completes." },
};

static const site_comp_prop_t g_props_overlays[] = {
    { "open",       "iui_sig_t (bool)",  "required",        "Reactive visibility signal for Modal, Drawer, or Popover." },
    { "anchor",     "iui_node_t",        "required",        "Target node handle for flip-clamped Popover / Context Menu." },
    { "dismiss_scrim","bool",            "true",            "Clicking backdrop scrim closes Modal or Drawer cleanly." },
    { "from_left",  "bool",              "false",           "Slides Drawer from left edge instead of right edge." },
    { "duration_ms","uint64_t",          "2000u",           "Auto-dismiss lifetime for iui_toast_push() notifications." },
    { "shortcuts",  "global chords",     "built-in",        "Ctrl+K Palette, Ctrl+J Vimium Hints, Ctrl+Shift+I Inspector." },
};

static const site_comp_prop_t g_props_shader_canvas[] = {
    { "shader",         "iui_shader_t",   "required",        "Generational handle from iui_shader_register() (SPIR-V, WGSL & GLSL ES 3.00)." },
    { "w / h",          "iui_len_t",      "auto",            "Canvas dimensions in rem, pct, or px; auto-fills 100% when IUI_POS_ABSOLUTE." },
    { "radius / _rem",  "float",          "0.0f",            "Rounded-rect SDF corner radius passed to u_radii in physical pixels." },
    { "position",       "iui_pos_mode_t", "IUI_POS_RELATIVE","Use IUI_POS_ABSOLUTE for full-bleed ambient backdrops behind frosted chrome." },
    { "animate_sig",    "iui_sig_t",      "IUI_SIG_NULL",    "Bool signal gating display-rate frame ticks (false -> 0% idle CPU)." },
    { "on_frame",       "iui_frame_cb_t", "NULL",            "Scope-owned display-rate callback (wl_surface_frame / rAF) with clamped dt." },
    { "initial_params", "const float *",  "NULL",            "Up to 96 custom floats (24 x vec4 u_params) updated paint-only (0 layout)." },
    { "decorative",     "bool",           "false",           "Marks ambient backdrops IUI_A11Y_STATE_HIDDEN + IUI_PE_NONE; on_click makes button." },
};

/* ==================== 11 Dedicated Component Wiki Pages ==================== */

static const site_comp_page_t g_comp_pages[SITE_COMP_COUNT] = {
    /* 0: overview */
    {
        .slug         = "overview",
        .category     = "Catalog",
        .title        = "Component Wiki",
        .short_label  = "Overview (" IUI_BENCH_COMPONENT_COUNT_STR ")",
        .subtitle     = IUI_BENCH_COMPONENT_COUNT_STR " retained C11 components with interactive playgrounds, copyable examples, API tables, and keyboard/contrast contracts.",
        .badge        = IUI_BENCH_COMPONENT_COUNT_STR " Retained",
        .overview     = "Every Ignite UI component mounts once into flat node pools, binds directly to reactive signals, "
                        "removes its own listeners when its scope closes, and enforces readable contrast and keyboard access automatically.",
        .code_title   = "components/overview_mount.c",
        .code_snippet =
            "/* Mount once using C11 _Generic typed signals */\n"
            "iui_sig_f32_t gain = iui_tsig_f32(ctx, 0.72f);\n"
            "IUI_CARD(&(iui_card_t){ .title = \"Controls\", .elev = IUI_ELEV_1 }) {\n"
            "    IUI_SLIDER(&(iui_slider_t){ .label = \"Gain\", .value = gain.sig });\n"
            "    IUI_PROGRESS_RING(&(iui_progress_ring_t){ .label = \"Load\", .value = gain.sig });\n"
            "    IUI_BUTTON(&(iui_btn_t){\n"
            "        .label = \"Apply\", .icon = IUI_ICON_ZAP,\n"
            "        .variant = IUI_BTN_SOLID, .on_click = on_apply, .ud = app,\n"
            "    });\n"
            "}",
        .kb_contract  = "Tab / Shift+Tab traverses all controls in strict visual reading order. Ctrl+K opens Command Palette, Ctrl+J toggles Vimium Hints, and Ctrl+Shift+I toggles the live Element Inspector.",
        .wcag_contract= "All " IUI_BENCH_COMPONENT_COUNT_STR " components satisfy WCAG 2.2 AA+: >= 4.5:1 text contrast (linearized IEC 61966-2-1), >= 24x24 px interactive hit targets, visible 2px keyboard focus rings, and non-empty accessible labels.",
        .props        = NULL,
        .prop_count   = 0u,
    },
    /* 1: buttons */
    {
        .slug         = "buttons",
        .category     = "Controls",
        .title        = "Buttons, Icon Buttons & Badges",
        .short_label  = "Buttons & Badges",
        .subtitle     = "Six semantic button variants, square icon actions with mandatory labels, and reactive status badges.",
        .badge        = "6 Variants",
        .overview     = "IUI_BUTTON computes foreground ink automatically via iui_wcag_on_color() across every theme preset. "
                        "IUI_ICON_BUTTON enforces WCAG 2.5.8 minimum target sizing and accessible naming, while IUI_BADGE binds directly to static or reactive strings.",
        .code_title   = "components/buttons_example.c",
        .code_snippet =
            "IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true }) {\n"
            "    IUI_BUTTON(&(iui_btn_t){\n"
            "        .label = \"Publish\", .icon = IUI_ICON_ZAP,\n"
            "        .variant = IUI_BTN_SOLID, .on_click = on_publish, .ud = app,\n"
            "    });\n"
            "    IUI_ICON_BUTTON(&(iui_icon_btn_t){\n"
            "        .icon = IUI_ICON_COPY, .a11y_label = \"Copy snippet\",\n"
            "        .variant = IUI_BTN_SURFACE, .on_click = on_copy, .ud = app,\n"
            "    });\n"
            "    IUI_BADGE(&(iui_badge_t){ .text = \"ISO C11\", .tone = IUI_TONE_SUCCESS });\n"
            "}",
        .kb_contract  = "Tab focuses button; Enter or Space triggers on_click. Disabled buttons are skipped during keyboard activation and expose IUI_A11Y_STATE_DISABLED.",
        .wcag_contract= "Solid/Danger ink uses exact linear luminance crossover (L ~ 0.19) for >= 4.5:1 contrast. Icon buttons enforce >= 24x24 px hit area and require a11y_label.",
        .props        = g_props_buttons,
        .prop_count   = (uint32_t)(sizeof(g_props_buttons) / sizeof(g_props_buttons[0])),
    },
    /* 2: selection */
    {
        .slug         = "selection",
        .category     = "Controls",
        .title        = "Selection Controls",
        .short_label  = "Selection Controls",
        .subtitle     = "Spring Checkbox, Spring Toggle Switch, Radio Group, Segmented Control, and Accessible Select Dropdown.",
        .badge        = "0 Layout",
        .overview     = "Every selection widget reads and writes a typed iui_sig_t directly. Flipping a checkbox, sliding a spring toggle, "
                        "or picking a segmented option updates bound GPU surfaces and derived memos with zero layout passes.",
        .code_title   = "components/selection_example.c",
        .code_snippet =
            "static const char *const k_modes[3] = { \"Vulkan\", \"WebGPU\", \"Static musl\" };\n"
            "IUI_CHECKBOX(&(iui_checkbox_t){ .label = \"4x MSAA Vectors\", .checked = msaa_sig });\n"
            "IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = \"OLED Grayscale\", .checked = oled_sig });\n"
            "IUI_RADIO_GROUP(&(iui_radio_group_t){\n"
            "    .options = k_modes, .count = 3u, .selected = mode_sig, .horizontal = true,\n"
            "});\n"
            "IUI_SEGMENTED(&(iui_segmented_t){ .labels = k_modes, .count = 3u, .active = seg_sig });\n"
            "IUI_SELECT(&(iui_select_t){\n"
            "    .label = \"Target\", .options = k_modes, .count = 3u, .selected = sel_sig,\n"
            "});",
        .kb_contract  = "Space/Enter toggles Checkbox & Switch; Left/Right or Up/Down navigates Radio Group and Segmented Control; Enter/Space opens Select popup and Escape dismisses it.",
        .wcag_contract= "Exposes CHECKBOX, SWITCH, RADIO, TAB, and COMBOBOX roles with live CHECKED, SELECTED, and EXPANDED accessibility state flags.",
        .props        = g_props_selection,
        .prop_count   = (uint32_t)(sizeof(g_props_selection) / sizeof(g_props_selection[0])),
    },
    /* 3: sliders */
    {
        .slug         = "sliders",
        .category     = "Controls",
        .title        = "Sliders & Progress Meters",
        .short_label  = "Sliders & Progress",
        .subtitle     = "Horizontal Slider, Vertical Slider, Progress Bar, and Analytical Vector Progress Ring bound to one shared float signal.",
        .badge        = "144Hz Sync",
        .overview     = "Because Ignite UI binds widgets straight to a single reactive f32 signal, dragging either slider smoothly drives "
                        "the opposite orientation slider, the linear progress bar, and the 4x MSAA vector ring in lockstep at 144Hz.",
        .code_title   = "components/sliders_example.c",
        .code_snippet =
            "iui_sig_f32_t level = iui_tsig_f32(ctx, 0.68f);\n"
            "IUI_SLIDER(&(iui_slider_t){ .label = \"Master Gain\", .value = level.sig, .step = 0.05f });\n"
            "IUI_SLIDER_V(&(iui_slider_v_t){ .label = \"Fader\", .value = level.sig, .h = iui_rem(8.0f) });\n"
            "IUI_PROGRESS_BAR(&(iui_progress_t){\n"
            "    .label = \"Output\", .value = level.sig, .tone = IUI_TONE_ACCENT,\n"
            "});\n"
            "IUI_PROGRESS_RING(&(iui_progress_ring_t){\n"
            "    .label = \"Ring\", .value = level.sig, .size_rem = 4.2f,\n"
            "});",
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
        .overview     = "Powered by iui_doc_t — a growable UTF-8 gap buffer (no 4 KB cap) with incremental line indexing, mouse drag/word/line "
                        "selection, 2px analytical SDF caret (zero '|' string hacks), IME preedit underline, clipboard, and coalesced Undo/Redo. "
                        "IUI_CODE_EDITOR supports .wrap = true (soft line wrapping with blank continuation gutters and zero horizontal scrollbar), "
                        ".compact = true (IUI_TYPE_CODE_SM 0.785rem density, 1.38x line height, slim 2-digit gutter), and .flush = true (zero-radius edge-to-edge card embedding).",
        .code_title   = "components/text_inputs_example.c",
        .code_snippet =
            "IUI_TEXTFIELD(&(iui_textfield_t){\n"
            "    .doc = field_doc, .value_sig = query.sig,\n"
            "    .placeholder = \"Filter components...\", .a11y_label = \"Search input\",\n"
            "});\n"
            "IUI_CODE_EDITOR(&(iui_editor_t){\n"
            "    .doc = src_doc, .lang = IUI_LANG_C11, .line_numbers = true,\n"
            "    .wrap = true, .compact = true, .flush = true,\n"
            "    .w = iui_pct(100.0f), .h = iui_rem(11.0f), .a11y_label = \"C11 editor\",\n"
            "});\n"
            "IUI_CODE_BLOCK(&(iui_code_block_t){\n"
            "    .title = \"snippet.c\", .code = src, .lang = IUI_LANG_C11,\n"
            "    .copy_button = true, .show_copy_toast = true,\n"
            "});\n"
            "IUI_SHELL_CMD(&(iui_shell_cmd_t){\n"
            "    .cmd = \"igni verify --bin ./app --view default:\",\n"
            "    .desc = \"Run parallel viewport & WCAG verification matrix.\",\n"
            "});",
        .kb_contract  = "Arrows, Ctrl+Left/Right word jump, Shift+Arrows selection, Home/End, Ctrl+A/C/X/V, Ctrl+Z/Y undo/redo, double-click word & triple-click line select. Single-key app shortcuts auto-suppress while focused.",
        .wcag_contract= "All C11 syntax token colors are calibrated per theme to >= 4.5:1 contrast. Crisp 2px SDF caret renders on physical pixel boundaries with zero color fringing.",
        .props        = g_props_text,
        .prop_count   = (uint32_t)(sizeof(g_props_text) / sizeof(g_props_text[0])),
    },
    /* 5: prose */
    {
        .slug         = "prose",
        .category     = "Text & Code",
        .title        = "Prose (Inline Code Chips)",
        .short_label  = "Prose (IUI_PROSE)",
        .subtitle     = "Proportional UTF-8 prose with 88% optical inline backtick code chips, reserved pill insets, and clickable Quick-Doc links.",
        .badge        = "88% Chips",
        .overview     = "IUI_PROSE parses inline `backtick` tokens in pure C11 with zero templating DSL, rendering monospace chips at 88% optical scale "
                        "(iui_span_font_px) with reserved inner padding plus outer breathing gaps (iui_span_pill_insets) so adjacent punctuation "
                        "never collides with pill edges. Optional resolve_link / on_link_click callbacks wire clickable API Quick-Doc popovers.",
        .code_title   = "components/prose_example.c",
        .code_snippet =
            "IUI_PROSE(&(iui_prose_t){\n"
            "    .text          = \"Call `iui_scope_alloc()` inside `on_mount()` for zero-leak state.\",\n"
            "    .role          = IUI_TYPE_BODY,\n"
            "    .fg_tok        = IUI_TOK_FG_SECONDARY,\n"
            "    .resolve_link  = resolve_api_symbol,\n"
            "    .on_link_click = open_quick_doc,\n"
            "    .ud            = app,\n"
            "});",
        .kb_contract  = "Drag-selectable and copyable by default (Ctrl+C). Clickable code chips expose pointer cursor and invoke on_link_click with their resolved link_id.",
        .wcag_contract= "iui_audit_window() checks every inline code-chip span for >= 4.5:1 WCAG AA contrast against its pill background across all Dark and Light presets.",
        .props        = g_props_prose,
        .prop_count   = (uint32_t)(sizeof(g_props_prose) / sizeof(g_props_prose[0])),
    },
    /* 6: textarea */
    {
        .slug         = "textarea",
        .category     = "Text & Code",
        .title        = "TextArea (Soft-Wrapping Multi-Line Input)",
        .short_label  = "TextArea (IUI_TEXTAREA)",
        .subtitle     = "Proportional multi-line soft-wrapping text area backed by growable UTF-8 gap-buffer iui_doc_t.",
        .badge        = "Soft-Wrap",
        .overview     = "IUI_TEXTAREA provides soft-wrapping multi-line text editing for comments, notes, and prompts without fixed 4 KB caps. "
                        "It grows smoothly between min_rows and max_rows before scrolling, shares iui_doc_t undo/redo, clipboard, IME preedit, "
                        "and crisp 2px physical-pixel SDF carets, and auto-owns its document when .doc is omitted.",
        .code_title   = "components/textarea_example.c",
        .code_snippet =
            "IUI_TEXTAREA(&(iui_textarea_t){\n"
            "    .value_sig       = note_sig.sig,\n"
            "    .placeholder     = \"Write review feedback...\",\n"
            "    .a11y_label      = \"Review comment\",\n"
            "    .min_rows        = 3u,\n"
            "    .max_rows        = 6u,\n"
            "    .submit_on_enter = true,\n"
            "    .on_submit       = on_post_comment,\n"
            "    .ud              = app,\n"
            "});",
        .kb_contract  = "Arrows, Shift+Arrows, Ctrl+Left/Right word jump, Home/End, Ctrl+A/C/X/V, Ctrl+Z/Y undo/redo. Enter submits and Shift+Enter inserts a newline when submit_on_enter=true; otherwise Enter inserts a newline and Ctrl+Enter submits.",
        .wcag_contract= "Exposes IUI_A11Y_ROLE_TEXTBOX with required a11y_label, visible 2px focus ring, >= 4.5:1 text contrast, and physical-pixel caret alignment at 1.0x/1.25x/1.5x DPI.",
        .props        = g_props_textarea,
        .prop_count   = (uint32_t)(sizeof(g_props_textarea) / sizeof(g_props_textarea[0])),
    },
    /* 7: layout-nav */
    {
        .slug         = "layout-nav",
        .category     = "Layout",
        .title        = "Layout & Navigation",
        .short_label  = "Layout & Nav",
        .subtitle     = "Responsive Hamburger Nav Menu, Declarative Breakpoints, Tabs, Breadcrumbs, Accordions, Chip Flow, Split Panes & Scroll.",
        .badge        = "Flex + Grid",
        .overview     = "Built directly atop Ignite UI's owned DOD Flexbox, Flex-Wrap, and CSS Grid solver. Declarative breakpoint rules "
                        "(IUI_FROM_BP / IUI_UNTIL_BP / IUI_BELOW_BP) and IUI_NAV_MENU adapt live across 310px..2560px viewports and 100%..200% zoom.",
        .code_title   = "components/layout_nav_example.c",
        .code_snippet =
            "IUI_NAV_MENU(&(iui_nav_menu_spec_t){\n"
            "    .items = nav_items, .item_count = 4u, .active_sig = tab_sig,\n"
            "    .collapse_rem = 58.0f, .show_active_pill = true,\n"
            "});\n"
            "IUI_BADGE(&(iui_badge_t){ .text = \"MD+\", .show_from_bp = IUI_FROM_BP(IUI_BP_MD) });\n"
            "IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .stack_below_bp = IUI_BELOW_BP(IUI_BP_MD) }) { ... }\n"
            "IUI_TABS(&(iui_tabs_t){ .labels = tabs, .count = 3u, .active = tab_sig });\n"
            "IUI_BREADCRUMBS(&(iui_breadcrumbs_t){ .items = crumbs, .count = 3u, .on_click = on_crumb });\n"
            "IUI_ACCORDION(&(iui_accordion_t){ .title = \"Details\", .open = acc_sig }) {\n"
            "    IUI_TEXT(\"Scope-owned disclosure body.\", &(iui_text_t){ .wrap = true });\n"
            "}",
        .kb_contract  = "IUI_NAV_MENU supports Enter/Space/Down to open Hamburger menu, Up/Down/Home/End inside menu, Escape to close & restore focus, and non-modal Tab-out. Left/Right moves between Tabs.",
        .wcag_contract= "Breakpoint-hidden nodes are excluded from layout, painting, hit-testing, Tab traversal, and ARIA so zero hidden focus traps can ever exist.",
        .props        = g_props_layout,
        .prop_count   = (uint32_t)(sizeof(g_props_layout) / sizeof(g_props_layout[0])),
    },
    /* 8: data-views */
    {
        .slug         = "data-views",
        .category     = "Data",
        .title        = "Data Views & Virtualization",
        .short_label  = "Data Views",
        .subtitle     = "Key-Value Rows, Sortable Data Table, Vector Sparkline, 100k Virtual List, Collapsible Tree, and DnD Reorderable List.",
        .badge        = "100k Rows",
        .overview     = "Handle massive telemetry streams without dropping a frame at 144Hz. iui_build_vlist mounts only O(visible) row scopes "
                        "(" IUI_BENCH_VSCROLL_US_STR " scroll), while Sparklines render crisp normalized-viewBox 2D vectors and Tables sort live in pure C11.",
        .code_title   = "components/data_views_example.c",
        .code_snippet =
            "IUI_KV_ROW(&(iui_kv_row_t){ .key = \"Core WASM\", .value = \"" IUI_BENCH_CORE_WASM_RAW_STR " (" IUI_BENCH_CORE_WASM_BR_STR " br)\", .tone = IUI_TONE_SUCCESS });\n"
            "IUI_TABLE(&(iui_table_t){\n"
            "    .cols = cols, .col_count = 3u, .cells = cells, .row_count = 4u,\n"
            "    .sort_col = sort_sig, .sort_asc = asc_sig, .selected_row = sel_sig,\n"
            "});\n"
            "IUI_SPARKLINE(&(iui_sparkline_t){\n"
            "    .samples = ring, .count = 16u, .version_sig = ver_sig, .area_fill = true,\n"
            "});\n"
            "iui_build_vlist(ctx, &(iui_vlist_t){ .total_count = count_100k, .mount_row = mount_row });",
        .kb_contract  = "Click or Enter on sortable Table headers toggles sort direction; Up/Down navigates Virtual List and Tree rows; Space/Enter expands Tree branches; drag reorders DnD items.",
        .wcag_contract= "Data tables wrap cleanly in horizontal scroll viewports on narrow screens so cells never clip or overlap at 310px @ 20px font.",
        .props        = g_props_data,
        .prop_count   = (uint32_t)(sizeof(g_props_data) / sizeof(g_props_data[0])),
    },
    /* 9: overlays-nav */
    {
        .slug         = "overlays-nav",
        .category     = "Overlays",
        .title        = "Overlays & Universal Navigation",
        .short_label  = "Overlays & Nav",
        .subtitle     = "Frosted Modal, Side Drawer, Anchored Popover, Cascading Context Menu, Tooltips, Toasts, Command Palette, Vimium Hints & Inspector.",
        .badge        = "Focus Trap",
        .overview     = "Every overlay is rendered in a top-level layer with Dual Kawase frosted backdrop blur, analytical erf drop shadows, "
                        "viewport flip-clamping, Escape dismissal hierarchy, and deterministic scope cleanup.",
        .code_title   = "components/overlays_example.c",
        .code_snippet =
            "IUI_MODAL(&(iui_modal_t){ .title = \"Confirm Action\", .open = modal.sig }) {\n"
            "    IUI_TEXT(\"Focus is trapped inside until Escape or Close.\", &(iui_text_t){ .wrap = true });\n"
            "    IUI_BUTTON(&(iui_btn_t){ .label = \"Close\", .variant = IUI_BTN_SOLID, .on_click = close_fn });\n"
            "}\n"
            "IUI_DRAWER(&(iui_drawer_t){ .title = \"Inspector Drawer\", .open = drawer.sig }) { /* ... */ }\n"
            "IUI_POPOVER(&(iui_popover_t){ .anchor = btn_node, .open = pop.sig }) { /* ... */ }\n"
            "iui_toast_push(iui_win_toasts(ctx, win), \"Saved cleanly\", IUI_TONE_SUCCESS, 2000u);",
        .kb_contract  = "Escape follows strict dismissal hierarchy (Hints/Palette -> Context Menu -> Modal -> Drawer -> Popover). Tab traps strictly inside open Modals and restores focus on close.",
        .wcag_contract= "Tooltips and Popovers clamp inside viewport margins automatically; Modals expose IUI_A11Y_ROLE_DIALOG + IUI_A11Y_STATE_MODAL; Toasts expose IUI_A11Y_ROLE_ALERT.",
        .props        = g_props_overlays,
        .prop_count   = (uint32_t)(sizeof(g_props_overlays) / sizeof(g_props_overlays[0])),
    },
    /* 10: shader-canvas */
    {
        .slug         = "shader-canvas",
        .category     = "GPU Shaders",
        .title        = "Shader Canvas (Custom GPU Shaders)",
        .short_label  = "Shader Canvas",
        .subtitle     = "First-class custom fragment shaders running in 4x MSAA linear RGBA16F across Vulkan SPIR-V, WebGPU WGSL, and WebGL2 GLSL ES 3.00.",
        .badge        = "144Hz / 0% Idle",
        .overview     = "IUI_SHADER_CANVAS mounts any custom fragment shader directly into the retained scene graph in exact Z-order with "
                        "Dual Kawase glass, rounded-rect clipping, and 2D affine layers. Uniforms use a locked 512-byte std140 block "
                        "(8 standard vec4s + 24 custom vec4s = 96 floats) updated paint-only via iui_shader_canvas_set_params() with "
                        "layout_passes_delta == 0. Display-rate pacing via iui_on_frame() arms Wayland wl_surface_frame or Browser rAF "
                        "only while active_sig is true and prefers-reduced-motion is false, sleeping at 0% idle CPU when paused.",
        .code_title   = "components/shader_canvas_example.c",
        .code_snippet =
            "iui_shader_t sh = iui_shader_register(ctx, &(iui_shader_desc_t){\n"
            "    .name             = \"app.audio_viz\",\n"
            "    .spirv_words      = k_viz_spv,\n"
            "    .spirv_word_count = sizeof(k_viz_spv) / 4u,\n"
            "    .wgsl_src         = k_viz_wgsl,\n"
            "    .glsl_es300_src   = k_viz_webgl2,\n"
            "});\n"
            "\n"
            "iui_node_t cv = IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){\n"
            "    .shader      = sh,\n"
            "    .w           = iui_pct(100.0f), .h = iui_rem(14.0f),\n"
            "    .radius_rem  = 0.75f,\n"
            "    .animate_sig = playing_sig,\n"
            "    .on_frame    = on_viz_frame, .on_frame_ud = viz_state,\n"
            "    .a11y_label  = \"Live GPU audio visualizer\",\n"
            "});\n"
            "/* Inside on_viz_frame: paint-only update (layout_passes_delta == 0!) */\n"
            "iui_shader_canvas_set_params(ctx, cv, params_96f, 96u);",
        .kb_contract  = "Decorative canvases (decorative = true) are skipped in Tab order and pointer-transparent (IUI_PE_NONE). Interactive canvases with on_click expose IUI_A11Y_ROLE_BUTTON, focus ring, and Enter/Space activation.",
        .wcag_contract= "iui_ctx_has_active_frame_cbs() automatically respects prefers-reduced-motion (iui_theme_reduced_motion), pausing display-rate callbacks cleanly. Ambient backdrops must keep foreground text contrast >= 4.5:1 across all Dark and Light presets.",
        .props        = g_props_shader_canvas,
        .prop_count   = (uint32_t)(sizeof(g_props_shader_canvas) / sizeof(g_props_shader_canvas[0])),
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

#endif /* IGNITE_FLAGSHIP_SITE_COMPONENTS_DATA_H */
