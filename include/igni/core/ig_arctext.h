#ifndef IGNI_ARCTEXT_H
#define IGNI_ARCTEXT_H

#include "ig_types.h"
#include "ig_theme.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_a11y.h"
#include "ig_builder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Opt-In Curved / Arched Text Primitive ====================
 * 100% pure ISO C11 (zero OS, POSIX, Wayland, Vulkan, WebGPU, or font headers).
 * Places UTF-8 grapheme clusters along an exact circular arc (or flat baseline when
 * |rise_rem| ~= 0) using standard rotated glyph layers in ig_render_plan_t across
 * Native Vulkan, WebGPU WGSL, and WebGL2 GLSL ES 3.00.
 * Zero hot_slab bloat and 0 bytes linked into apps that do not call ig_build_arc_text().
 */

typedef struct {
    const char    *text;              /* static initial UTF-8 text (ignored when text_sig is non-null) */
    ig_sig_t       text_sig;          /* optional reactive UTF-8 string signal */
    float          rise_rem;          /* >0 arches upward at center; <0 smiles downward; 0 = flat baseline */
    ig_sig_t       rise_rem_sig;      /* optional reactive f32 signal overriding rise_rem */
    ig_type_role_t role;              /* typographic role (0 = IG_TYPE_BODY) */
    ig_color_tok_t fg_tok;            /* semantic ink token (default IG_TOK_FG_PRIMARY when unset) */
    ig_rgba_t      fg_color;          /* explicit ink RGBA when fg_tok == IG_TOK_NONE */
    ig_sig_t       fg_sig;            /* optional reactive rgba signal -> paint-only (0 layout passes!) */
    float          letter_spacing_em; /* optional extra tracking in em (default 0.0f) */
    bool           monospace;         /* force monospace face */
    ig_len_t       w;                 /* optional explicit width (AUTO = tight rotated-glyph AABB) */
    const char    *a11y_label;        /* accessible name (defaults to full UTF-8 string) */
    uint8_t        heading_level;     /* 1..6 (0 = none): exposes IG_A11Y_ROLE_HEADING + level */
} ig_arc_text_t;

ig_node_t ig_build_arc_text(ig_ctx_t *ctx, const ig_arc_text_t *spec);

#define IG_ARC_TEXT(...) ig_build_arc_text(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_ARCTEXT_H */
