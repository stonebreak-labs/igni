#ifndef SITE_NOCTURNE_H
#define SITE_NOCTURNE_H

#include <igni/igni.h>
#include <string.h>

/* Backend-guarded shader payloads: WGSL/GLSL ES 3.00 only on __wasm__, SPIR-V only on native. */
#ifdef __wasm__
#include "shaders/nocturne_hero_web.h"
#else
static const uint32_t k_nocturne_hero_frag_spv[] =
#include "shaders/nocturne_hero.frag.spv.h"
;
#endif

/* Calm golden-ratio phase for balanced, deterministic static initial renders */
#define SITE_NOCTURNE_INIT_SEC 1.618

static inline ig_shader_t site_nocturne_register(ig_ctx_t *ctx) {
    ig_shader_desc_t desc = {
        .name             = "igni.nocturne_hero",
#ifdef __wasm__
        .spirv_words      = NULL,
        .spirv_word_count = 0u,
        .wgsl_src         = k_nocturne_hero_wgsl,
        .glsl_es300_src   = k_nocturne_hero_webgl2,
#else
        .spirv_words      = k_nocturne_hero_frag_spv,
        .spirv_word_count = (uint32_t)(sizeof(k_nocturne_hero_frag_spv) / sizeof(k_nocturne_hero_frag_spv[0])),
        .wgsl_src         = NULL,
        .glsl_es300_src   = NULL,
#endif
    };
    return ig_shader_register(ctx, &desc);
}

/* Pack theme-adaptive Nocturne uniforms (derived strictly from semantic ig_theme_t tokens) */
static inline void site_nocturne_pack_params(const ig_ctx_t *ctx,
                                             double time_sec,
                                             float intensity,
                                             bool topbar_strip,
                                             float out_params[8]) {
    memset(out_params, 0, sizeof(float) * 8u);
    const ig_theme_t *th = ig_ctx_theme(ctx);
    ig_rgba_t acc2 = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (th) {
        acc2 = ig_rgba_mix(th->purple, th->green, th->is_dark ? 0.35f : 0.20f);
        if (ig_theme_get_preset(ctx) == IG_PRESET_STUDIO_INDIGO) {
            acc2 = ig_rgba_mix(th->green, th->accent, 0.35f);
        } else if (ig_theme_get_preset(ctx) == IG_PRESET_STONEBREAK_DARK) {
            acc2 = th->amber;
        }
    }
    out_params[0] = (float)time_sec;
    out_params[1] = intensity;
    out_params[2] = acc2.r;
    out_params[3] = acc2.g;
    out_params[4] = acc2.b;
    out_params[5] = topbar_strip ? 1.0f : 0.0f;
    out_params[6] = 0.0f;
    out_params[7] = 0.0f;
}

#endif /* SITE_NOCTURNE_H */
