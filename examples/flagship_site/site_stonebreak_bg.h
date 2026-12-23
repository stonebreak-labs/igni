#ifndef SITE_STONEBREAK_BG_H
#define SITE_STONEBREAK_BG_H

#include <igni/igni.h>
#include <string.h>
#include "shaders/stonebreak_bg.h"

#define SITE_STONEBREAK_BG_INIT_SEC 0.0

static inline ig_shader_t site_stonebreak_bg_register(ig_ctx_t *ctx) {
    ig_shader_desc_t desc = ig_shader_desc_stonebreak_bg("igni.stonebreak_bg");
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
