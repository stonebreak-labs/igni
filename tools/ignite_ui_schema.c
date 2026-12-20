#include <stdio.h>
#include <string.h>

/*
 * bin/ignite-ui-schema — Machine-Readable v1.0 JSON Design System & Component Catalog
 */

static const char k_schema_json[] =
"{\n"
"  \"name\": \"ignite-ui\",\n"
"  \"version\": \"1.0.0\",\n"
"  \"architecture\": \"DOD Retained SoA Scene Graph + SolidJS-Inspired Fine-Grained Signals\",\n"
"  \"language\": \"ISO C11\",\n"
"  \"backends\": [\"wayland+vulkan\", \"vulkan-headless\", \"wasm+webgpu\", \"wasm+webgl2\"],\n"
"  \"handles\": [\"iui_node_t\", \"iui_scope_t\", \"iui_sig_t\", \"iui_effect_t\", \"iui_win_t\", \"iui_doc_t\", \"iui_timer_t\", \"iui_anim_t\"],\n"
"  \"reactivity\": {\n"
"    \"primitives\": [\"iui_sig_*\", \"iui_memo_*\", \"iui_effect_create\", \"IUI_BATCH\", \"IUI_UNTRACK\", \"iui_scope_create\", \"iui_on_cleanup\", \"iui_provide\", \"iui_use_context\"],\n"
"    \"control_flow\": [\"IUI_SHOW\", \"IUI_SWITCH\", \"IUI_MATCH\", \"IUI_FOR\", \"iui_virtual_list_create\"],\n"
"    \"bindings\": [\"iui_bind_text\", \"iui_bind_bg_color\", \"iui_bind_fg_color\", \"iui_bind_opacity\", \"iui_bind_translate_x\", \"iui_bind_translate_y\", \"iui_bind_scale\", \"iui_bind_rotate\", \"iui_bind_visible\"]\n"
"  },\n"
"  \"layout\": {\n"
"    \"modes\": [\"IUI_DISPLAY_FLEX\", \"IUI_DISPLAY_GRID\", \"IUI_DISPLAY_NONE\"],\n"
"    \"positioning\": [\"IUI_POS_RELATIVE\", \"IUI_POS_ABSOLUTE\", \"IUI_POS_ANCHORED\"],\n"
"    \"units\": [\"iui_rem\", \"iui_px\", \"iui_pct\", \"iui_fr\", \"iui_grow\", \"iui_fit\", \"iui_minmax\"],\n"
"    \"breakpoints_rem\": {\"XS\": \"<24\", \"SM\": \"24..34\", \"MD\": \"34..48\", \"LG\": \"48..64\", \"XL\": \">=64\"}\n"
"  },\n"
"  \"text_engine\": {\n"
"    \"storage\": \"Dynamic growable UTF-8 gap buffer + incremental line-offset index\",\n"
"    \"features\": [\"utf8_nav\", \"word_line_selection\", \"ime_preedit\", \"clipboard\", \"coalesced_undo_redo\", \"c11_syntax_highlighter\", \"selectable_static_text\"],\n"
"    \"widgets\": [\"IUI_TEXTFIELD\", \"IUI_CODE_EDITOR\", \"iui_build_code_block\"]\n"
"  },\n"
"  \"components\": {\n"
"    \"containers\": [\"IUI_BOX\", \"IUI_ROW\", \"IUI_COL\", \"IUI_GRID\", \"IUI_SCROLL\", \"IUI_CARD\", \"IUI_ACCORDION\", \"iui_build_split_pane\"],\n"
"    \"controls\": [\"IUI_BUTTON\", \"IUI_ICON_BUTTON\", \"IUI_BADGE\", \"IUI_CHIP_FLOW\", \"IUI_CHECKBOX\", \"IUI_TOGGLE_SWITCH\", \"IUI_RADIO_GROUP\", \"IUI_SLIDER\", \"IUI_SLIDER_V\", \"IUI_TABS\", \"IUI_SEGMENTED\", \"IUI_SELECT\", \"IUI_PROGRESS_BAR\", \"IUI_PROGRESS_RING\", \"IUI_BREADCRUMBS\"],\n"
"    \"data\": [\"IUI_KV_ROW\", \"IUI_TABLE\", \"IUI_SPARKLINE\", \"iui_build_vlist\", \"IUI_TREE\", \"IUI_DND_LIST\"],\n"
"    \"overlays_nav\": [\"IUI_MODAL\", \"IUI_DRAWER\", \"IUI_POPOVER\", \"iui_context_menu_create\", \"iui_tooltip_mgr_create\", \"iui_toast_mgr_create\", \"iui_palette_create\", \"iui_hints_create\", \"iui_inspector_create\"]\n"
"  },\n"
"  \"cli_flags\": [\"--size WxH\", \"--font-size N\", \"--dark\", \"--light\", \"--theme dark|light\", \"--dpi S\", \"--headless\", \"--audit-json\", \"--dump-tree\", \"--render-png PATH\", \"--ctl-sock PATH\"],\n"
"  \"audit_rules\": [\"OVERFLOW_X\", \"CONTRAST_LOW\", \"HIT_TARGET_SMALL\", \"A11Y_LABEL_EMPTY\", \"ARTWORK_DIMMED\", \"FOCUS_OUT_OF_VIEW\"],\n"
"  \"tools\": [\"ignite-ui-lint\", \"ignite-ui-verify\", \"ignite-ui-schema\", \"ignite-ui-workbench\", \"ignite-ui-ctl\"]\n"
"}\n";

int main(int argc, char **argv) {
    if (argc > 1 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
        fprintf(stderr, "Usage: ignite-ui-schema\nPrints the Ignite UI v1.0 JSON catalog to stdout.\n");
        return 0;
    }
    fputs(k_schema_json, stdout);
    return 0;
}
