/*
 * Igni v0.5.0 — Single-TU Native Asset Loaders Unity Translation Unit
 *
 * Compiles image decode (PNG/JPEG/WebP), theme-aware SVG rasterization, and
 * Fontconfig PUA font discovery in 1 TU so libigni_native.a keeps Wayland/Vulkan
 * cleanly decoupled from asset-only callers (and minimal apps that never decode
 * images drop libpng/libjpeg/libwebp/fontconfig at archive granularity).
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "ig_asset_svg_geom.c"
#include "ig_asset_svg_parse.c"
#include "ig_asset_svg_raster.c"
#include "ig_asset_svg.c"
#include "ig_asset_font.c"
