#include <stdio.h>
#include <string.h>

/*
 * bin/ignite-ui-schema — Machine-Readable v1.0 JSON Design System, Theme, Audit & 35-Component Catalog
 *
 * Emits strict RFC 8259 JSON for AI coding agents, IDEs, and automated tooling.
 * Split into ISO C11 <= 4095-byte chunks so even strict -Wpedantic compilers stay happy.
 */

static const char *const k_schema_parts[] = {
    "{\n"
    "  \"name\": \"ignite-ui\",\n"
    "  \"version\": \"1.0.0\",\n"
    "  \"architecture\": \"DOD Retained SoA Scene Graph + SolidJS-Inspired Fine-Grained Signals\",\n"
    "  \"language\": \"ISO C11\",\n"
    "  \"authoring_model\": \"100% pure .c files (zero templating DSL, zero external codegen, zero Python)\",\n"
    "  \"backends\": [\"wayland+vulkan\", \"vulkan-headless\", \"wasm+webgpu\", \"wasm+webgl2\"],\n"
    "  \"handles\": [\"iui_node_t\", \"iui_scope_t\", \"iui_sig_t\", \"iui_effect_t\", \"iui_win_t\", \"iui_doc_t\", \"iui_timer_t\", \"iui_anim_t\"],\n"
    "  \"reactivity\": {\n"
    "    \"primitives\": [\"iui_sig_*\", \"iui_memo_*\", \"iui_effect_create\", \"IUI_BATCH\", \"IUI_UNTRACK\", \"iui_scope_create\", \"iui_on_cleanup\", \"iui_provide\", \"iui_use_context\"],\n"
    "    \"control_flow\": [\"IUI_SHOW\", \"IUI_SWITCH\", \"IUI_MATCH\", \"IUI_FOR\", \"iui_virtual_list_create\"],\n"
    "    \"bindings\": [\"iui_bind_text\", \"iui_bind_bg_color\", \"iui_bind_fg_color\", \"iui_bind_opacity\", \"iui_bind_translate_x\", \"iui_bind_translate_y\", \"iui_bind_scale\", \"iui_bind_rotate\", \"iui_bind_visible\"],\n"
    "    \"safety\": [\"32-bit generational handles (20-bit index + 12-bit gen)\", \"scope-owned auto-cancelling event listeners\", \"LIFO on_cleanup disposal\", \"paint-only 0-layout signal mutations\"]\n"
    "  },\n"
    "  \"layout\": {\n"
    "    \"modes\": [\"IUI_DISPLAY_FLEX\", \"IUI_DISPLAY_GRID\", \"IUI_DISPLAY_NONE\"],\n"
    "    \"positioning\": [\"IUI_POS_RELATIVE\", \"IUI_POS_ABSOLUTE\", \"IUI_POS_ANCHORED\"],\n"
    "    \"units\": [\"iui_rem\", \"iui_px\", \"iui_pct\", \"iui_fr\", \"iui_grow\", \"iui_fit\", \"iui_minmax\"],\n"
    "    \"breakpoints_rem\": {\"XS\": \"<24\", \"SM\": \"24..34\", \"MD\": \"34..48\", \"LG\": \"48..64\", \"XL\": \">=64\"},\n"
    "    \"scroll\": \"144Hz smooth damped zero-layout scroll + draggable pill scrollbars + 220ms anti-hijack latch\"\n"
    "  },\n"
    "  \"typography_rendering\": {\n"
    "    \"hinting\": \"FT_LOAD_TARGET_LIGHT vertical-only + FreeType stem darkening\",\n"
    "    \"subpixel_positioning\": \"4-phase fractional horizontal placement (0.00, 0.25, 0.50, 0.75 px), OLED-safe grayscale\",\n"
    "    \"luminance_calibration\": \"Continuous CIE L* dual-envelope foreground coverage curve across Vulkan, WebGPU WGSL & WebGL2\",\n"
    "    \"post_fx\": [\"4x MSAA\", \"RGBA16F linear light\", \"analytical erf SDF shadows\", \"Dual Kawase backdrop blur\", \"2D vector tessellation\", \"blue-noise dithered gradients\"]\n"
    "  },\n"
    "  \"text_engine\": {\n"
    "    \"storage\": \"Dynamic growable UTF-8 gap buffer + incremental line-offset index\",\n"
    "    \"features\": [\"utf8_nav\", \"word_line_selection\", \"ime_preedit\", \"clipboard\", \"coalesced_undo_redo\", \"c11_syntax_highlighter\", \"selectable_static_text\"],\n"
    "    \"widgets\": [\"IUI_TEXTFIELD\", \"IUI_CODE_EDITOR\", \"iui_build_code_block\"]\n"
    "  },\n",

    "  \"theme_presets\": [\n"
    "    {\"id\": \"IUI_PRESET_IGNITE_CARBON\", \"name\": \"Ignite Carbon\", \"mode\": \"dark\", \"base\": \"#09090b\", \"card\": \"#131318\", \"accent\": \"#f05d2e\", \"description\": \"True neutral carbon obsidian with Ignite Ember accent\"},\n"
    "    {\"id\": \"IUI_PRESET_STUDIO_INDIGO\", \"name\": \"Studio Indigo\", \"mode\": \"dark\", \"base\": \"#0b0c10\", \"card\": \"#13151d\", \"accent\": \"#818cf8\", \"description\": \"Refined cool graphite with crisp Indigo accent\"},\n"
    "    {\"id\": \"IUI_PRESET_ALABASTER_LIGHT\", \"name\": \"Alabaster Light\", \"mode\": \"light\", \"base\": \"#f6f6f8\", \"card\": \"#ffffff\", \"accent\": \"#b93810\", \"description\": \"Pure daylight porcelain surfaces with deep Ember accent\"},\n"
    "    {\"id\": \"IUI_PRESET_WARM_PAPER\", \"name\": \"Warm Paper\", \"mode\": \"light\", \"base\": \"#f5f2eb\", \"card\": \"#fffdf9\", \"accent\": \"#b43e14\", \"description\": \"Editorial warm ivory surfaces with terracotta ink\"}\n"
    "  ],\n"
    "  \"component_count\": 35,\n"
    "  \"components\": {\n"
    "    \"containers\": [\"IUI_BOX\", \"IUI_ROW\", \"IUI_COL\", \"IUI_GRID\", \"IUI_SCROLL\", \"IUI_CARD\", \"IUI_ACCORDION\", \"iui_build_split_pane\"],\n"
    "    \"controls\": [\"IUI_BUTTON\", \"IUI_ICON_BUTTON\", \"IUI_BADGE\", \"IUI_CHIP_FLOW\", \"IUI_CHECKBOX\", \"IUI_TOGGLE_SWITCH\", \"IUI_RADIO_GROUP\", \"IUI_SLIDER\", \"IUI_SLIDER_V\", \"IUI_TABS\", \"IUI_SEGMENTED\", \"IUI_SELECT\", \"IUI_PROGRESS_BAR\", \"IUI_PROGRESS_RING\", \"IUI_BREADCRUMBS\"],\n"
    "    \"text\": [\"IUI_TEXTFIELD\", \"IUI_CODE_EDITOR\", \"iui_build_code_block\"],\n"
    "    \"data\": [\"IUI_KV_ROW\", \"IUI_TABLE\", \"IUI_SPARKLINE\", \"iui_build_vlist\", \"IUI_TREE\", \"IUI_DND_LIST\"],\n"
    "    \"overlays_nav\": [\"IUI_MODAL\", \"IUI_DRAWER\", \"IUI_POPOVER\", \"iui_context_menu_create\", \"iui_tooltip_mgr_create\", \"iui_toast_mgr_create\", \"iui_palette_create\", \"iui_hints_create\", \"iui_inspector_create\"]\n"
    "  },\n",

    "  \"catalog\": [\n"
    "    {\"name\": \"Button\", \"macro\": \"IUI_BUTTON\", \"category\": \"Controls\", \"wiki_slug\": \"buttons\", \"role\": \"button\", \"summary\": \"6 semantic variants with WCAG auto-ink and tactile hover/press micro-states\"},\n"
    "    {\"name\": \"Icon Button\", \"macro\": \"IUI_ICON_BUTTON\", \"category\": \"Controls\", \"wiki_slug\": \"buttons\", \"role\": \"button\", \"summary\": \"Square icon action enforcing WCAG 2.5.8 target sizing and mandatory a11y_label\"},\n"
    "    {\"name\": \"Badge\", \"macro\": \"IUI_BADGE\", \"category\": \"Controls\", \"wiki_slug\": \"buttons\", \"role\": \"text\", \"summary\": \"Semantic tone pill supporting static text or reactive string signals\"},\n"
    "    {\"name\": \"Spring Checkbox\", \"macro\": \"IUI_CHECKBOX\", \"category\": \"Selection\", \"wiki_slug\": \"selection\", \"role\": \"checkbox\", \"summary\": \"144Hz spring-animated checkbox bound to a bool signal with 0 layout work\"},\n"
    "    {\"name\": \"Toggle Switch\", \"macro\": \"IUI_TOGGLE_SWITCH\", \"category\": \"Selection\", \"wiki_slug\": \"selection\", \"role\": \"switch\", \"summary\": \"Physical thumb-slide toggle with optional sublabel and keyboard activation\"},\n"
    "    {\"name\": \"Radio Group\", \"macro\": \"IUI_RADIO_GROUP\", \"category\": \"Selection\", \"wiki_slug\": \"selection\", \"role\": \"radio\", \"summary\": \"Exclusive horizontal or vertical radio list bound to an i32 signal\"},\n"
    "    {\"name\": \"Segmented Control\", \"macro\": \"IUI_SEGMENTED\", \"category\": \"Selection\", \"wiki_slug\": \"selection\", \"role\": \"tablist\", \"summary\": \"Compact multi-option pill bar with arrow-key focus navigation\"},\n"
    "    {\"name\": \"Select Dropdown\", \"macro\": \"IUI_SELECT\", \"category\": \"Selection\", \"wiki_slug\": \"selection\", \"role\": \"combobox\", \"summary\": \"Accessible combobox popup with viewport flip-clamping and keyboard cycling\"},\n"
    "    {\"name\": \"Horizontal Slider\", \"macro\": \"IUI_SLIDER\", \"category\": \"Range\", \"wiki_slug\": \"sliders\", \"role\": \"slider\", \"summary\": \"Pointer-captured & keyboard-stepped float slider bound to f32 signal\"},\n"
    "    {\"name\": \"Vertical Slider\", \"macro\": \"IUI_SLIDER_V\", \"category\": \"Range\", \"wiki_slug\": \"sliders\", \"role\": \"slider\", \"summary\": \"Vertical EQ-ready fader with Up/Down stepping bound to f32 signal\"},\n"
    "    {\"name\": \"Progress Bar\", \"macro\": \"IUI_PROGRESS_BAR\", \"category\": \"Range\", \"wiki_slug\": \"sliders\", \"role\": \"progressbar\", \"summary\": \"Smooth linear progress meter updating cleanly from any f32 signal\"},\n"
    "    {\"name\": \"Progress Ring\", \"macro\": \"IUI_PROGRESS_RING\", \"category\": \"Range\", \"wiki_slug\": \"sliders\", \"role\": \"progressbar\", \"summary\": \"4x MSAA analytical 2D vector arc gauge at any DPI scale\"},\n"
    "    {\"name\": \"TextField\", \"macro\": \"IUI_TEXTFIELD\", \"category\": \"Text & Code\", \"wiki_slug\": \"text-inputs\", \"role\": \"textbox\", \"summary\": \"Single-line UTF-8 gap-buffer input with 2px SDF caret, IME & clipboard\"},\n"
    "    {\"name\": \"Code Editor\", \"macro\": \"IUI_CODE_EDITOR\", \"category\": \"Text & Code\", \"wiki_slug\": \"text-inputs\", \"role\": \"textbox\", \"summary\": \"Virtualized multiline C11 syntax-highlighted editor with undo/redo & line numbers\"},\n"
    "    {\"name\": \"Code Block\", \"macro\": \"iui_build_code_block\", \"category\": \"Text & Code\", \"wiki_slug\": \"text-inputs\", \"role\": \"region\", \"summary\": \"Drag-selectable copyable syntax-highlighted code block with WCAG AA+ tokens\"},\n"
    "    {\"name\": \"Tabs\", \"macro\": \"IUI_TABS\", \"category\": \"Layout & Nav\", \"wiki_slug\": \"layout-nav\", \"role\": \"tablist\", \"summary\": \"ARIA tab bar driving IUI_SWITCH scopes cleanly on selection\"},\n"
    "    {\"name\": \"Breadcrumbs\", \"macro\": \"IUI_BREADCRUMBS\", \"category\": \"Layout & Nav\", \"wiki_slug\": \"layout-nav\", \"role\": \"region\", \"summary\": \"Interactive hierarchical path strip with click callbacks per segment\"},\n"
    "    {\"name\": \"Accordion\", \"macro\": \"IUI_ACCORDION\", \"category\": \"Layout & Nav\", \"wiki_slug\": \"layout-nav\", \"role\": \"region\", \"summary\": \"Collapsible disclosure panel with scope-owned body disposal\"},\n",

    "    {\"name\": \"Chip Flow\", \"macro\": \"IUI_CHIP_FLOW\", \"category\": \"Layout & Nav\", \"wiki_slug\": \"layout-nav\", \"role\": \"group\", \"summary\": \"Flex-wrapping filter pill strip with zero horizontal overflow\"},\n"
    "    {\"name\": \"Split Pane\", \"macro\": \"iui_build_split_pane\", \"category\": \"Layout & Nav\", \"wiki_slug\": \"layout-nav\", \"role\": \"separator\", \"summary\": \"Draggable H/V split divider with EW/NS resize cursor and double-click reset\"},\n"
    "    {\"name\": \"Scroll Container\", \"macro\": \"IUI_SCROLL\", \"category\": \"Layout & Nav\", \"wiki_slug\": \"layout-nav\", \"role\": \"region\", \"summary\": \"144Hz smooth-damped zero-layout scroll viewport with pill scrollbars\"},\n"
    "    {\"name\": \"Key-Value Row\", \"macro\": \"IUI_KV_ROW\", \"category\": \"Data Views\", \"wiki_slug\": \"data-views\", \"role\": \"row\", \"summary\": \"Aligned telemetry label/value row with optional reactive value_sig\"},\n"
    "    {\"name\": \"Sortable Table\", \"macro\": \"IUI_TABLE\", \"category\": \"Data Views\", \"wiki_slug\": \"data-views\", \"role\": \"table\", \"summary\": \"Weighted multi-column table with asc/desc sorting and row selection\"},\n"
    "    {\"name\": \"Vector Sparkline\", \"macro\": \"IUI_SPARKLINE\", \"category\": \"Data Views\", \"wiki_slug\": \"data-views\", \"role\": \"image\", \"summary\": \"Full-width normalized-viewBox 2D vector area chart driven by version_sig\"},\n"
    "    {\"name\": \"100k Virtual List\", \"macro\": \"iui_build_vlist\", \"category\": \"Data Views\", \"wiki_slug\": \"data-views\", \"role\": \"list\", \"summary\": \"O(visible) virtualized viewport handling 100,000+ rows at 2.72 us/frame\"},\n"
    "    {\"name\": \"Tree & DnD List\", \"macro\": \"IUI_TREE / IUI_DND_LIST\", \"category\": \"Data Views\", \"wiki_slug\": \"data-views\", \"role\": \"tree\", \"summary\": \"Collapsible virtualized hierarchical tree view + drag-and-drop reorderable list\"},\n"
    "    {\"name\": \"Frosted Modal\", \"macro\": \"IUI_MODAL\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"dialog\", \"summary\": \"Focus-trapped Kawase frosted dialog with Escape and scrim dismissal\"},\n"
    "    {\"name\": \"Side Drawer\", \"macro\": \"IUI_DRAWER\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"dialog\", \"summary\": \"Contextual left/right frosted drawer with smooth slide and Escape dismissal\"},\n"
    "    {\"name\": \"Anchored Popover\", \"macro\": \"IUI_POPOVER\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"dialog\", \"summary\": \"Node-anchored floating popover with automatic viewport flip-clamping\"},\n"
    "    {\"name\": \"Context Menu\", \"macro\": \"iui_context_menu_create\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"menu\", \"summary\": \"Multi-level cascading context menu with submenus, icons & shortcut hints\"},\n"
    "    {\"name\": \"Tooltip\", \"macro\": \"iui_tooltip_mgr_create\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"tooltip\", \"summary\": \"Viewport-clamped hover and focus tooltip manager\"},\n"
    "    {\"name\": \"Toast\", \"macro\": \"iui_toast_mgr_create\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"alert\", \"summary\": \"Auto-dismissing tone-coded notification stack with ALERT role\"},\n"
    "    {\"name\": \"Command Palette\", \"macro\": \"iui_palette_create\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"dialog\", \"summary\": \"Fuzzy-search Ctrl+K global launcher indexing routes, docs & actions\"},\n"
    "    {\"name\": \"Vimium Hints\", \"macro\": \"iui_hints_create\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"region\", \"summary\": \"Keyboard-only Ctrl+J interactive hint overlay for mouse-free navigation\"},\n"
    "    {\"name\": \"Element Inspector\", \"macro\": \"iui_inspector_create\", \"category\": \"Overlays\", \"wiki_slug\": \"overlays-nav\", \"role\": \"dialog\", \"summary\": \"Live Ctrl+Shift+I box-model, layout & WCAG contrast overlay inspector\"}\n"
    "  ],\n",

    "  \"audit_rule_count\": 10,\n"
    "  \"audit_rules\": [\n"
    "    {\"code\": \"OVERFLOW_X\", \"category\": \"geometry\", \"description\": \"Element extends beyond window horizontal viewport bounds\"},\n"
    "    {\"code\": \"CHILD_OVERFLOW_X\", \"category\": \"geometry\", \"description\": \"Child extends past non-scrollable parent horizontal bounds\"},\n"
    "    {\"code\": \"CHILD_OVERFLOW_Y\", \"category\": \"geometry\", \"description\": \"Child extends past non-scrollable parent vertical bounds\"},\n"
    "    {\"code\": \"TEXT_OVERFLOW\", \"category\": \"typography\", \"description\": \"Measured text width or wrapped height overflows its allocated text box\"},\n"
    "    {\"code\": \"SIBLING_OVERLAP\", \"category\": \"geometry\", \"description\": \"Two flow-positioned siblings intersect with > 2px overlap\"},\n"
    "    {\"code\": \"CONTRAST_LOW\", \"category\": \"wcag\", \"description\": \"Linearized IEC 61966-2-1 contrast ratio below WCAG 2.2 AA floor (4.5:1 / 3.0:1)\"},\n"
    "    {\"code\": \"HIT_TARGET_SMALL\", \"category\": \"wcag\", \"description\": \"Interactive focusable control smaller than WCAG 2.5.8 24x24 px floor\"},\n"
    "    {\"code\": \"A11Y_LABEL_EMPTY\", \"category\": \"wcag\", \"description\": \"Interactive control lacks accessible name or text label\"},\n"
    "    {\"code\": \"ARTWORK_DIMMED\", \"category\": \"visual\", \"description\": \"Image/artwork rendered with tint.a < 0.90 without explicit dim flag\"},\n"
    "    {\"code\": \"FOCUS_OUT_OF_VIEW\", \"category\": \"wcag\", \"description\": \"Currently focused element lies outside visible viewport bounds\"}\n"
    "  ],\n"
    "  \"cli_flags\": [\"--size WxH\", \"--font-size N\", \"--dark\", \"--light\", \"--theme dark|light\", \"--dpi S\", \"--route HASH\", \"--headless\", \"--audit-json\", \"--dump-tree\", \"--render-png PATH\", \"--ctl-sock PATH\"],\n"
    "  \"tools\": [\"ignite-ui-lint\", \"ignite-ui-verify\", \"ignite-ui-schema\", \"ignite-ui-workbench\", \"ignite-ui-ctl\"]\n"
    "}\n"
};

int main(int argc, char **argv) {
    if (argc > 1 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
        fprintf(stderr, "Usage: ignite-ui-schema\nPrints the Ignite UI v1.0 machine-readable JSON catalog to stdout.\n");
        return 0;
    }
    size_t n = sizeof(k_schema_parts) / sizeof(k_schema_parts[0]);
    for (size_t i = 0u; i < n; i++) {
        fputs(k_schema_parts[i], stdout);
    }
    return 0;
}
