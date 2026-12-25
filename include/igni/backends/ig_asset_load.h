#ifndef IGNI_ASSET_LOAD_H
#define IGNI_ASSET_LOAD_H

#include "../core/ig_types.h"
#include "../core/ig_image.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Opt-In Native Theme-Aware SVG & Fontconfig Loader ====================
 * Strictly outside pure ISO C11 libigni_core (0 bytes in libigni_core.a and freestanding WASM).
 * Compiled as independent archive members inside libigni_native.a / libigni.a so apps that
 * do not call ig_svg_* or ig_font_* link +0 bytes.
 */

/* Color adaptation strategy for SVG rasterization onto Igni surfaces */
typedef enum {
    /* Keep original SVG fills/strokes; `currentColor` resolves to `tint` (or surface ink if tint.a == 0). */
    IG_SVG_COLOR_PRESERVE    = 0,
    /* Replace all non-transparent pixel RGB with `tint.rgb`, scaling alpha by `tint.a`. */
    IG_SVG_COLOR_MONOCHROME  = 1,
    /* Preserve genuinely chromatic multi-hue brand logos (chroma > 0.18), while automatically
     * adapting dark-ink monochrome SVGs on Dark surfaces and light-ink monochrome SVGs on
     * Light surfaces to `tint` (or active theme `fg_primary` in ig_svg_load_*). */
    IG_SVG_COLOR_THEME_ADAPT = 2
} ig_svg_color_mode_t;

/* Maximum safe SVG raster dimension per axis (bounded to <= 16 MiB RGBA8 output) */
#define IG_SVG_MAX_DIM        2048u
/* Maximum safe SVG file size loaded by ig_svg_load_file (4 MiB) */
#define IG_SVG_MAX_FILE_BYTES (4u * 1024u * 1024u)

/* Pure-C11 zero-dependency SVG rasterizer producing tight-packed straight RGBA8 pixels
 * (target_w * target_h * 4 bytes). Free `*out_rgba8` with `ig_svg_free_rgba8()`.
 */
bool ig_svg_rasterize_rgba8(const char *svg_utf8, size_t svg_len,
                            uint32_t target_w, uint32_t target_h,
                            ig_svg_color_mode_t mode, ig_rgba_t tint,
                            bool is_dark_surface, uint8_t **out_rgba8);

/* Release an RGBA8 buffer allocated by `ig_svg_rasterize_rgba8()`. Safe on NULL. */
void ig_svg_free_rgba8(uint8_t *rgba8);

/* Rasterize an in-memory SVG document directly into a GPU `ig_image_t` texture.
 * Uses `ig_ctx_tokens(ctx)` to resolve dark/light surface state and default `fg_primary`
 * ink when `tint.a <= 0.0f`. Returns IG_IMAGE_NULL on parse/bounds failure.
 */
ig_image_t ig_svg_load_mem(ig_ctx_t *ctx, const char *svg_utf8, size_t svg_len,
                           uint32_t target_w, uint32_t target_h,
                           ig_svg_color_mode_t mode, ig_rgba_t tint);

/* Load and rasterize an SVG file from disk (`O_CLOEXEC`, hard-capped <= 4 MiB). */
ig_image_t ig_svg_load_file(ig_ctx_t *ctx, const char *path,
                            uint32_t target_w, uint32_t target_h,
                            ig_svg_color_mode_t mode, ig_rgba_t tint);

/* ==================== Native Fontconfig Glyph & PUA Coverage Probing ==================== */

/* Returns true if `family_or_null` (or default system sans-serif when NULL/empty) covers
 * Unicode `codepoint`. Concrete family names are verified against the matched font's
 * FC_FAMILY so Fontconfig fallback substitutions do not produce false positives.
 */
bool ig_font_has_codepoint(const char *family_or_null, uint32_t codepoint);

/* Returns true if `family_or_null` covers every codepoint in `codepoints[0..count-1]`. */
bool ig_font_has_codepoints(const char *family_or_null,
                            const uint32_t *codepoints, uint32_t count);

/* Probes `candidates[0..candidate_count-1]` in order and writes the first font family that
 * covers all `required_cps[0..cp_count-1]` into `out_family` (NUL-terminated).
 */
bool ig_font_pick_covering_family(const char *const *candidates, uint32_t candidate_count,
                                  const uint32_t *required_cps, uint32_t cp_count,
                                  char *out_family, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_ASSET_LOAD_H */
