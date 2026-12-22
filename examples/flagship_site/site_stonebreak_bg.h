#ifndef SITE_STONEBREAK_BG_H
#define SITE_STONEBREAK_BG_H

#include <igni/igni.h>
#include <string.h>

/* Backend-guarded shader payloads: WGSL/GLSL ES 3.00 only on __wasm__, SPIR-V only on native. */
#ifdef __wasm__
#include "shaders/stonebreak_bg_web.h"
#else
static const uint32_t k_stonebreak_bg_frag_spv[] =
#include "shaders/stonebreak_bg.frag.spv.h"
;
#endif

#define SITE_STONEBREAK_BG_INIT_SEC 0.0

static inline ig_shader_t site_stonebreak_bg_register(ig_ctx_t *ctx) {
    ig_shader_desc_t desc = {
        .name             = "igni.stonebreak_bg",
#ifdef __wasm__
        .spirv_words      = NULL,
        .spirv_word_count = 0u,
        .wgsl_src         = k_stonebreak_bg_wgsl,
        .glsl_es300_src   = k_stonebreak_bg_webgl2,
#else
        .spirv_words      = k_stonebreak_bg_frag_spv,
        .spirv_word_count = (uint32_t)(sizeof(k_stonebreak_bg_frag_spv) / sizeof(k_stonebreak_bg_frag_spv[0])),
        .wgsl_src         = NULL,
        .glsl_es300_src   = NULL,
#endif
    };
    return ig_shader_register(ctx, &desc);
}

static inline void site_stonebreak_bg_pack_params(const ig_ctx_t *ctx,
                                                  double time_sec,
                                                  float intensity,
                                                  float out_params[8]) {
    memset(out_params, 0, sizeof(float) * 8u);
    const ig_theme_t *th = ig_ctx_theme(ctx);
    ig_rgba_t acc2 = { 1.0f, 0.427f, 0.0f, 1.0f };
    if (th) {
        acc2 = th->amber;
        if (ig_theme_get_preset(ctx) == IG_PRESET_STUDIO_INDIGO) {
            acc2 = ig_rgba_mix(th->purple, th->green, 0.35f);
        }
    }
    out_params[0] = (float)time_sec;
    out_params[1] = intensity;
    out_params[2] = acc2.r;
    out_params[3] = acc2.g;
    out_params[4] = acc2.b;
    out_params[5] = 0.0f;
    out_params[6] = 0.0f;
    out_params[7] = 0.0f;
}

#endif /* SITE_STONEBREAK_BG_H */
