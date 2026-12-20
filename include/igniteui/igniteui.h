#ifndef IGNITE_UI_H
#define IGNITE_UI_H

/*
 * Ignite UI (libigniteui) — OS- and GPU-agnostic core umbrella header.
 *
 * Platform and rendering backends live under backends/ (e.g.
 * "backends/wayland/iui_wayland.h", "backends/vulkan/iui_vk.h",
 * "backends/wasm/iui_wasm.h") and are included only by platform runners.
 */

#include "core/iui_types.h"
#include "core/iui_theme.h"
#include "core/iui_color.h"
#include "core/iui_anim.h"
#include "core/iui_draw.h"
#include "core/iui_clay.h"
#include "core/iui_input.h"
#include "core/iui_nav.h"
#include "core/iui_state.h"
#include "core/iui_tokens.h"
#include "core/iui_widgets.h"
#include "core/iui_containers.h"
#include "core/iui_overlays.h"
#include "core/iui_controls.h"
#include "core/iui_data.h"
#include "core/iui_layer3.h"
#include "core/iui_audit.h"
#include "core/iui_app.h"

#endif /* IGNITE_UI_H */
