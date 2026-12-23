#ifndef SITE_NOCTURNE_H
#define SITE_NOCTURNE_H

#include <igni/igni.h>
#include <string.h>
#include "shaders/nocturne_hero.h"

/* Calm golden-ratio phase for balanced, deterministic static initial renders */
#define SITE_NOCTURNE_INIT_SEC 1.618

static inline ig_shader_t site_nocturne_register(ig_ctx_t *ctx) {
    ig_shader_desc_t desc = ig_shader_desc_nocturne_hero("igni.nocturne_hero");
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
