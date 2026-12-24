/*
 * src/workbench/ig_workbench_ui.c — Pure-ISO-C11 Shared Workbench UI Unity Unit
 *
 * Single translation unit compiling the modular workbench sub-headers below.
 * ZERO OS, POSIX, Wayland, Vulkan, font, or filesystem headers.
 * Compiles cleanly under gcc, clang, static musl-gcc, ASan+UBSan+LSan,
 * and freestanding clang --target=wasm32 -nostdlib.
 */

#include "wb_internal.h"
#include "wb_comments.h"
#include "wb_json.h"
#include "wb_comments_ui.h"
#include "wb_ab_diff.h"
#include "wb_ab_ui.h"
#include "wb_shaders.h"
#include "wb_stage.h"
#include "wb_mount.h"
#include "wb_api.h"
#include "wb_ctl.h"
