/*
 * Igni v0.4.0 — WASM Base Core Unity TU (excludes opt-in ig_os.c, which is bundled
 * with src/backends/wasm/ig_wasm_os.c inside libigni_wasm_os.a so apps that never
 * call OS plumbing APIs dead-code-strip both core + WASM OS glue to 0 bytes).
 */

#include "../../core/ig_types.c"
#include "../../core/ig_theme.c"
#include "../../core/ig_scene.c"
#include "../../core/ig_signal.c"
#include "../../core/ig_layout.c"
#include "../../core/ig_event.c"
#include "../../core/ig_anim.c"
#include "../../core/ig_async.c"
#include "../../core/ig_a11y.c"
#include "../../core/ig_vector.c"
#include "../../core/ig_render_plan.c"
#include "../../core/ig_builder.c"
#include "../../core/ig_doc.c"
#include "../../core/ig_shader.c"
#include "../../core/ig_shader_transpile.c"
#include "../../core/ig_components.c"
#include "../../core/ig_datagrid.c"
#include "../../core/ig_resource.c"
#include "../../core/ig_find.c"
#include "../../core/ig_shader_playground.c"
#include "../../core/ig_router.c"
#include "../../core/ig_image.c"
#ifndef __wasm__
#include "../../core/ig_keymap.c"
#include "../../core/ig_collections.c"
#include "../../core/ig_vgrid.c"
#include "../../core/ig_interactive.c"
#include "../../core/ig_temporal.c"
#include "../../core/ig_widgets_v4.c"
#include "../../core/ig_agent.c"
#include "../../core/ig_agent_ui.c"
#include "../../core/ig_canvas.c"
#include "../../core/ig_canvas_viewport.c"
#endif
#include "../../core/ig_trace.c"
