#include "igni_cmds.h"
#include "../examples/flagship_site/site_benchmarks_data.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * igni schema — Machine-Readable Queryable JSON Design System & 42-Component Catalog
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

static const schema_comp_t k_catalog[42] = {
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
    { "Shader Playground", "IG_SHADER_PLAYGROUND",   "GPU Shaders",  "shader-playground", "region",      "Interactive live GLSL 450 shader playground (or lean IG_SHADER_PLAYGROUND_EDITOR drawer variant) with syntax-highlighted editor, in-memory WGSL/WebGL2 transpiler, native SPIR-V hook, inline line:col diagnostics, responsive split/stacked preview & external_canvas mode" }
};



static const char *const k_full_head_parts[] = {
    "{\n"
    "  \"name\": \"igni\",\n"
    "  \"version\": \"" IGNI_VERSION "\",\n"
    "  \"architecture\": \"DOD Retained SoA Scene Graph + SolidJS-Inspired Fine-Grained Signals\",\n"
    "  \"language\": \"ISO C11\",\n"
    "  \"authoring_model\": \"100% pure .c files (zero templating DSL, zero external codegen, zero Python)\",\n"
    "  \"backends\": [\"wayland+vulkan\", \"vulkan-headless\", \"wasm+webgpu\", \"wasm+webgl2\"],\n"
    "  \"handles\": [\"ig_node_t\", \"ig_scope_t\", \"ig_sig_t\", \"ig_effect_t\", \"ig_win_t\", \"ig_doc_t\", \"ig_timer_t\", \"ig_anim_t\"],\n"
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
    "  },\n"
};

static const char *const k_full_mid =
    ",\n"
    "  \"component_count\": 42,\n"
    "  \"components\": {\n"
    "    \"containers\": [\"IG_BOX\", \"IG_ROW\", \"IG_COL\", \"IG_GRID\", \"IG_SCROLL\", \"IG_CARD\", \"IG_ACCORDION\", \"IG_SPLIT_PANE\"],\n"
    "    \"controls\": [\"IG_BUTTON\", \"IG_ICON_BUTTON\", \"IG_BADGE\", \"IG_CHIP_FLOW\", \"IG_CHECKBOX\", \"IG_TOGGLE_SWITCH\", \"IG_RADIO_GROUP\", \"IG_SLIDER\", \"IG_SLIDER_V\", \"IG_ROUTER\", \"IG_NAV_MENU\", \"IG_TABS\", \"IG_SEGMENTED\", \"IG_SELECT\", \"IG_PROGRESS_BAR\", \"IG_PROGRESS_RING\", \"IG_BREADCRUMBS\"],\n"
    "    \"text\": [\"IG_TEXTFIELD\", \"IG_TEXTAREA\", \"IG_CODE_EDITOR\", \"IG_CODE_BLOCK\", \"IG_SHELL_CMD\", \"IG_PROSE\"],\n"
    "    \"data\": [\"IG_KV_ROW\", \"IG_TABLE\", \"IG_SPARKLINE\", \"IG_VLIST\", \"IG_TREE\", \"IG_DND_LIST\"],\n"
    "    \"overlays_nav\": [\"IG_MODAL\", \"IG_DRAWER\", \"IG_POPOVER\", \"ig_win_menu\", \"ig_win_tooltips\", \"ig_win_toasts\", \"ig_win_palette\", \"ig_win_hints\", \"ig_win_inspector\"],\n"
    "    \"gpu_shaders\": [\"IG_SHADER_CANVAS\", \"IG_SHADER_PLAYGROUND\", \"IG_SHADER_PLAYGROUND_EDITOR\", \"ig_shader_register\", \"ig_shader_transpile_glsl\", \"ig_shader_canvas_set_params\", \"ig_on_frame\"]\n"
    "  },\n"
    "  \"catalog\": [\n";

static const char *const k_full_tail =
    ",\n"
    "  \"cli\": \"igni\",\n"
    "  \"cli_flags\": [\"--size WxH\", \"--font-size N\", \"--zoom F\", \"--reduced-motion\", \"--dark\", \"--light\", \"--theme dark|light\", \"--dpi S\", \"--route HASH\", \"--headless\", \"--audit-json\", \"--dump-tree\", \"--trace-json\", \"--render-png PATH\", \"--ctl-sock PATH\"],\n"
    "  \"tools\": [\"igni init\", \"igni build\", \"igni run\", \"igni lint\", \"igni shader\", \"igni verify\", \"igni audit\", \"igni ctl\", \"igni workbench\", \"igni doc\", \"igni schema\", \"igni doctor\", \"igni learn\"]\n"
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
                   "Prints the Igni " IGNI_VERSION_TAG " machine-readable JSON catalog to stdout.\n");
            return 0;
        }
    }

    if (only_tokens || only_cli || only_audit) {
        const unsigned int *offs = NULL;
        char *blob = igni_blob_inflate(&offs);
        if (!blob || !offs) return 1;
        if (only_tokens) {
            emit_text(blob + offs[7], compact);
            emit_text(blob + offs[5], compact);
            emit_text("\n}\n", compact);
        } else if (only_cli) {
            emit_text(blob + offs[8], compact);
        } else {
            emit_text("{\n  \"version\": \"" IGNI_VERSION "\",\n", compact);
            emit_text(blob + offs[6], compact);
            emit_text("\n}\n", compact);
        }
        free(blob);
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

    const unsigned int *offs = NULL;
    char *blob = igni_blob_inflate(&offs);
    if (!blob || !offs) return 1;
    size_t nh = sizeof(k_full_head_parts) / sizeof(k_full_head_parts[0]);
    for (size_t i = 0u; i < nh; i++) {
        emit_text(k_full_head_parts[i], compact);
    }
    emit_text(blob + offs[5], compact);
    emit_text(k_full_mid, compact);
    for (int i = 0; i < n_cat; i++) {
        emit_comp_item(&k_catalog[i], (i + 1 < n_cat), compact);
    }
    emit_text("  ],\n", compact);
    emit_text(blob + offs[6], compact);
    emit_text(k_full_tail, compact);
    free(blob);
    if (compact) putchar('\n');
    return 0;
}
