#ifndef SITE_SCALE_BLACKHOLE_H
#define SITE_SCALE_BLACKHOLE_H

#include <igni/igni.h>
#include "site_benchmarks_data.h"
#include <string.h>

/* Backend-guarded shader payloads: WGSL/GLSL ES 3.00 only on __wasm__, SPIR-V only on native. */
#ifdef __wasm__
#include "shaders/scale_blackhole_web.h"
#else
static const uint32_t k_scale_blackhole_frag_spv[] =
#include "shaders/scale_blackhole.frag.spv.h"
;
#endif

/* Deterministic initial plasma swirl phase for static rest / screenshot repeatability */
#define SITE_BH_INIT_SWIRL_SEC 2.40f
#define SITE_BH_PARAM_FLOATS   20u

static inline ig_shader_t site_scale_blackhole_register(ig_ctx_t *ctx) {
    ig_shader_desc_t desc = {
        .name             = "igni.scale_blackhole",
#ifdef __wasm__
        .spirv_words      = NULL,
        .spirv_word_count = 0u,
        .wgsl_src         = k_scale_blackhole_wgsl,
        .glsl_es300_src   = k_scale_blackhole_webgl2,
#else
        .spirv_words      = k_scale_blackhole_frag_spv,
        .spirv_word_count = (uint32_t)(sizeof(k_scale_blackhole_frag_spv) / sizeof(k_scale_blackhole_frag_spv[0])),
        .wgsl_src         = NULL,
        .glsl_es300_src   = NULL,
#endif
    };
    return ig_shader_register(ctx, &desc);
}

static inline void site_scale_blackhole_pack_params(const ig_ctx_t *ctx,
                                                    float progress,
                                                    float swirl_time,
                                                    float bh_uv_x,
                                                    float bh_uv_y,
                                                    float elec_uv_x,
                                                    float elec_uv_y,
                                                    float grid_alpha,
                                                    float exit_dim,
                                                    float out_params[SITE_BH_PARAM_FLOATS]) {
    memset(out_params, 0, sizeof(float) * SITE_BH_PARAM_FLOATS);
    const ig_theme_t  *th  = ctx ? ig_ctx_theme(ctx)  : NULL;
    const ig_tokens_t *tok = ctx ? ig_ctx_tokens(ctx) : NULL;
    bool is_dark = th ? th->is_dark : true;
    bool reduced = ctx ? ig_theme_reduced_motion(ctx) : false;

    out_params[0] = (progress < 0.0f) ? 0.0f : ((progress > 1.0f) ? 1.0f : progress);
    out_params[1] = swirl_time;
    out_params[2] = is_dark ? 1.0f : 0.0f;
    out_params[3] = reduced ? 1.0f : 0.0f;

    out_params[4] = bh_uv_x;
    out_params[5] = bh_uv_y;
    out_params[6] = elec_uv_x;
    out_params[7] = elec_uv_y;

    float rem_px = tok ? tok->rem_px : 14.0f;
    if (tok) {
        out_params[8]  = tok->accent.r;
        out_params[9]  = tok->accent.g;
        out_params[10] = tok->accent.b;
        out_params[11] = tok->warning_fg.r;
        out_params[12] = tok->warning_fg.g;
        out_params[13] = tok->warning_fg.b;
    }
    out_params[14] = (grid_alpha < 0.0f) ? 0.0f : ((grid_alpha > 1.0f) ? 1.0f : grid_alpha);
    out_params[15] = rem_px * 3.0f;
    out_params[16] = (exit_dim < 0.50f) ? 0.50f : ((exit_dim > 1.0f) ? 1.0f : exit_dim);
}

#endif /* SITE_SCALE_BLACKHOLE_H */
