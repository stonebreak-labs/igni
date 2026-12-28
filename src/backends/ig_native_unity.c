/*
 * Igni v0.5.0 — Single-TU Native Linux Wayland + Vulkan Backend Unity Build
 *
 * Compiles all 10 generated Wayland protocol stubs, HarfBuzz/FreeType text atlas,
 * Vulkan renderer, Wayland window/layer/session-lock host, Linux OS plumbing,
 * and opt-in PNG/JPEG/WebP + SVG/Fontconfig asset loaders in ONE translation unit.
 *
 * Compile with -ffunction-sections -fdata-sections so -Wl,--gc-sections strips
 * any unused optional subsystem cleanly. Define IG_NATIVE_NO_OS and/or
 * IG_NATIVE_NO_ASSETS for minimal release binaries without libpng/libjpeg/libwebp.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

/* Generated Wayland client protocol stubs (under build/protocols/) */
#include "xdg-shell-protocol.c"
#include "viewporter-protocol.c"
#include "fractional-scale-v1-protocol.c"
#include "cursor-shape-v1-protocol.c"
#include "tablet-unstable-v2-protocol.c"
#include "text-input-unstable-v3-protocol.c"
#include "xdg-decoration-unstable-v1-protocol.c"
#include "wlr-layer-shell-unstable-v1-protocol.c"
#include "ext-session-lock-v1-protocol.c"
#include "linux-dmabuf-v1-protocol.c"

/* Vulkan + HarfBuzz/FreeType text atlas + Wayland host */
#include "vulkan/ig_text_atlas.c"
#include "vulkan/ig_vk.c"
#include "wayland/ig_wayland.c"

#ifndef IG_NATIVE_NO_OS
#include "wayland/ig_linux_os.c"
#endif

/* Asset loaders (ig_image_load.c, ig_asset_svg*.c, ig_asset_font.c) live in
 * src/backends/ig_asset_unity.c so asset-only callers never pull Wayland/Vulkan. */
