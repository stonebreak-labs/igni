#include <stdio.h>
#include <string.h>

/*
 * bin/ignite-ui-schema — Machine-Readable JSON Design System & Widget Catalog
 *
 * Lets AI agents and IDE tooling discover every Ignite UI component, token,
 * responsive breakpoint, focus role, and verification CLI without guessing.
 */

static const char k_schema_json[] =
"{\n"
"  \"name\": \"ignite-ui\",\n"
"  \"version\": \"0.3.0\",\n"
"  \"language\": \"C11\",\n"
"  \"backends\": [\"wayland+vulkan\", \"wasm+webgpu\", \"wasm+webgl2\"],\n"
"  \"units\": {\n"
"    \"base\": \"rem (10..28px WCAG 1.4.4 200%)\",\n"
"    \"helpers\": [\"iui_rem\", \"iui_em\", \"iui_clamp_rem\", \"iui_pct\", \"iui_breakpoint\", \"iui_grid_layout\"],\n"
"    \"breakpoints_rem\": {\"XS\": \"<24\", \"SM\": \"24..34\", \"MD\": \"34..48\", \"LG\": \"48..64\", \"XL\": \">=64\"}\n"
"  },\n"
"  \"tones\": [\"IUI_TONE_DEFAULT\", \"IUI_TONE_ACCENT\", \"IUI_TONE_SUCCESS\", \"IUI_TONE_WARNING\", \"IUI_TONE_DANGER\", \"IUI_TONE_MUTED\"],\n"
"  \"app_runner\": {\n"
"    \"entry\": \"iui_app_run(&desc, argc, argv)\",\n"
"    \"hooks\": [\"iui_use_bool\", \"iui_use_int\", \"iui_use_float\", \"iui_use_spring\"],\n"
"    \"dnd\": [\"iui_dnd_source\", \"iui_dnd_target\", \"iui_dnd_emit_ghost\"],\n"
"    \"shortcuts\": {\"palette\": \"Ctrl+K / :\", \"hints\": \"f / Ctrl+J / Alt+F\", \"inspector\": \"Ctrl+Shift+I\"}\n"
"  },\n"
"  \"components\": {\n"
"    \"layer0_leaf\": [\"iui_w_button\", \"iui_w_icon_button\", \"iui_w_chip_flow\", \"iui_w_artwork\", \"iui_w_badge\", \"iui_w_list_row\", \"iui_w_textfield\", \"iui_w_toggle_row\", \"iui_w_toast_overlay\", \"iui_w_tooltip_overlay\", \"iui_w_palette_overlay\"],\n"
"    \"layer1_containers\": [\"IUI_CARD\", \"IUI_SCROLL_AREA\", \"IUI_ACCORDION\", \"IUI_MODAL\", \"IUI_DRAWER\", \"iui_w_section_header\", \"iui_w_divider\", \"iui_w_progress\", \"iui_w_empty_state\"],\n"
"    \"layer2_controls_data\": [\"iui_w_slider_h\", \"iui_w_slider_v\", \"iui_w_tabs\", \"iui_w_segmented\", \"iui_w_select\", \"iui_w_kv_row\", \"iui_w_table_header\", \"iui_w_table_row\", \"iui_w_sparkline\"],\n"
"    \"layer3_gpui_parity\": [\"iui_w_checkbox\", \"iui_w_switch\", \"iui_w_radio_group\", \"iui_split_solve\", \"iui_w_split_handle\", \"iui_vlist_compute\", \"iui_w_tree\", \"iui_w_context_menu\", \"iui_w_textarea\", \"iui_w_breadcrumbs\", \"iui_popover_begin\"]\n"
"  },\n"
"  \"audit_rules\": [\"OVERFLOW_X\", \"TEXT_OVERFLOW\", \"TEXT_COLLISION\", \"CONTRAST_LOW\", \"HIT_TARGET_SMALL\", \"A11Y_LABEL_EMPTY\", \"ARTWORK_DIMMED\", \"SCISSOR_UNBALANCED\", \"DUPLICATE_ID\", \"SCOPE_UNBALANCED\"],\n"
"  \"tools\": [\"ignite-ui-lint\", \"ignite-ui-verify\", \"ignite-ui-schema\", \"ignite-ui-workbench\", \"ignite-ui-ctl\"]\n"
"}\n";

int main(int argc, char **argv) {
    if (argc > 1 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
        fprintf(stderr, "Usage: ignite-ui-schema\nPrints the Ignite UI JSON catalog to stdout.\n");
        return 0;
    }
    fputs(k_schema_json, stdout);
    return 0;
}
