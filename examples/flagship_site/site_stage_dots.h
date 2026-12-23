#ifndef SITE_STAGE_DOTS_H
#define SITE_STAGE_DOTS_H

#include <igni/igni.h>
#include "shaders/stage_dots.h"

static inline ig_shader_t site_stage_dots_register(ig_ctx_t *ctx) {
    ig_shader_desc_t desc = ig_shader_desc_stage_dots("igni.stage_dots");
    return ig_shader_register(ctx, &desc);
}

#endif /* SITE_STAGE_DOTS_H */
