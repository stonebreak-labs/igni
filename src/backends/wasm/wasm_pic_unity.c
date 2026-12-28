/*
 * Igni v0.5.0 — Single-TU -fPIC Optional WASM Chunk Archive Member
 *
 * Archived into build/wasm/libigni_wasm_pic.a and build/wasm/sdk/libigni_wasm_pic.a
 * for lazy-loaded WASM route chunks (chunks). Compiled with -fPIC
 * -fvisibility=hidden -ffunction-sections -fdata-sections so each chunk pulls in
 * only the widgets it references, replacing 39 separate .o compilations with 1 TU.
 */

#include "../../core/ig_keymap.c"
#include "../../core/ig_collections.c"
#include "../../core/ig_vgrid.c"
#include "../../core/ig_psig.c"
#include "../../core/ig_datagrid.c"
#include "../../core/ig_resource.c"
#include "../../core/ig_temporal.c"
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
#include "../../core/ig_action.c"
#include "../../core/ig_shader_transpile.c"
#include "../../core/ig_shader_playground.c"
#include "../../core/ig_channel.c"
#include "../../core/ig_audit.c"
#include "../../core/ig_a11y_query.c"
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
#include "../../workbench/ig_workbench_ui.c"
