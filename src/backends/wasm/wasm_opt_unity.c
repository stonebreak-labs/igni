/*
 * Igni v0.5.0 — Single-TU Optional WASM Core & OS Unity Archive Member
 *
 * Archived into build/wasm/libigni_wasm_os.a and build/wasm/sdk/libigni_wasm_os.a.
 * Compiled with -ffunction-sections -fdata-sections so wasm-ld --gc-sections
 * dead-code-strips every unreferenced widget/subsystem to 0 B in minimal apps
 * (e.g. site/igni_hello.wasm) while replacing 40 separate .o compilations with 1 TU.
 */

#include "ig_wasm_temporal.c"
#include "../../core/ig_keymap.c"
#include "../../core/ig_collections.c"
#include "../../core/ig_vgrid.c"
#include "../../core/ig_agent.c"
#include "../../core/ig_agent_ui.c"
#include "../../core/ig_interactive.c"
#include "../../core/ig_canvas.c"
#include "../../core/ig_canvas_viewport.c"
#include "../../core/ig_comp_listitem.c"
#include "../../core/ig_comp_dnd.c"
#include "../../core/ig_comp_arctext.c"
#include "../../core/ig_gesture.c"
#include "../../core/ig_smooth.c"
#include "../../core/ig_channel.c"
#include "../../core/ig_action.c"
#include "../../core/ig_store.c"
#include "../../core/ig_audit.c"
#include "../../core/ig_a11y_query.c"
#include "../../core/ig_shader_transpile.c"
#include "../../core/ig_shader_playground.c"
#include "../../core/ig_datagrid.c"
#include "../../core/ig_resource.c"
#include "../../core/ig_image.c"
#include "../../core/ig_history.c"
#include "../../core/ig_inflate.c"
#include "../../core/ig_shader_inspect.c"
#include "../../core/ig_ab_host.c"
#include "../../core/ig_comp_hints.c"
#include "../../core/ig_comp_inspector.c"
#include "../../core/ig_find.c"
#include "../../core/ig_comp_forms.c"
#include "../../core/ig_comp_number.c"
#include "../../core/ig_comp_datepicker.c"
#include "../../core/ig_comp_menubar.c"
#include "../../core/ig_comp_colorpicker.c"
#include "../../core/ig_comp_avatar.c"
#include "../../core/ig_comp_chart.c"
#include "../../core/ig_comp_hovercard.c"
