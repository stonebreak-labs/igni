#ifndef IGNITE_UI_COLOR_H
#define IGNITE_UI_COLOR_H

#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Pure-math 12-hue-family dominant vibrant color extraction from straight
 * RGBA8 image pixels. Returns false for achromatic/monochrome images so
 * callers cleanly fall back to theme accent.
 */
bool iui_color_extract_rgba(const uint8_t *rgba, uint32_t w, uint32_t h,
                            iui_rgba_t *out_dominant, iui_rgba_t *out_vivid);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_COLOR_H */
