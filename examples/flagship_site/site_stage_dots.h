#ifndef SITE_STAGE_DOTS_H
#define SITE_STAGE_DOTS_H

#include <igniteui/igniteui.h>

/* Backend-guarded shader payloads: WGSL/GLSL ES 3.00 only on __wasm__, SPIR-V only on native. */
#ifdef __wasm__
#include "shaders/stage_dots_web.h"
#else
static const uint32_t k_stage_dots_frag_spv[] =
#include "shaders/stage_dots.frag.spv.h"
;
#endif

static inline iui_shader_t site_stage_dots_register(iui_ctx_t *ctx) {
    iui_shader_desc_t desc = {
        .name             = "ignite.stage_dots",
#ifdef __wasm__
        .spirv_words      = NULL,
        .spirv_word_count = 0u,
        .wgsl_src         = k_stage_dots_wgsl,
        .glsl_es300_src   = k_stage_dots_webgl2,
#else
        .spirv_words      = k_stage_dots_frag_spv,
        .spirv_word_count = (uint32_t)(sizeof(k_stage_dots_frag_spv) / sizeof(k_stage_dots_frag_spv[0])),
        .wgsl_src         = NULL,
        .glsl_es300_src   = NULL,
#endif
    };
    return iui_shader_register(ctx, &desc);
}

#endif /* SITE_STAGE_DOTS_H */
