#ifndef IGNI_FLAGSHIP_SITE_COMP_PLAYGROUND_H
#define IGNI_FLAGSHIP_SITE_COMP_PLAYGROUND_H

/* ── Page 11 (Shader Playground): Live Stonebreak GLSL 450 Shader ── */
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_SHADER_PG)
static void cw_shader_drs_cleanup(void *ud) {
    ig_ctx_t *ctx = (ig_ctx_t *)ud;
    if (ctx) ig_shader_set_dynamic_scale(ctx, false, 60.0f, 0.50f);
}

#include "shaders/playground_waves.h"
#endif

#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT) && !defined(IG_WASM_CHUNK_V5_COMP)
#include "site_comp_pg_controls.h"
#endif
#include "site_comp_pg_text_layout.h"
#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT) && !defined(IG_WASM_CHUNK_V5_COMP)
#include "site_comp_pg_data_overlays.h"
#else
#include "site_comp_pg_shaders.h"
#endif
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_V5_COMP)
#include "site_comp_v5_lists.h"
#include "site_comp_v5_canvas.h"
#endif

/* ── Mount the Live Interactive Playground for Component Page `idx` ── */
static SITE_NOINLINE void cw_mount_playground(ig_ctx_t *ctx, site_app_t *app, uint32_t idx, bool compact) {
    switch (idx) {
#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT) && !defined(IG_WASM_CHUNK_V5_COMP)
        case 0u:  cw_mount_pg_overview(ctx, app, compact);                  break;
        case 1u:  cw_mount_pg_buttons(ctx, app, compact);                   break;
        case 2u:  cw_mount_pg_selection(ctx, app, compact);                 break;
        case 3u:  cw_mount_pg_sliders(ctx, app, compact);                   break;
        case 4u:  cw_mount_pg_text_inputs(ctx, app, compact);               break;
        case 6u:  cw_mount_pg_textarea(ctx, app, compact);                  break;
        case 7u:  cw_mount_pg_layout_nav(ctx, app, compact);                break;
        case 8u:  cw_mount_pg_data_views(ctx, app, compact);                break;
        case 9u:  cw_mount_pg_overlays(ctx, app, compact);                  break;
        case 10u: cw_mount_pg_shader_canvas(ctx, app, compact);             break;
        case 12u: cw_mount_playground_data_async(ctx, app, compact);        break;
        case 14u: cw_mount_playground_desktop_media(ctx, app, compact);     break;
#endif
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_V5_COMP)
        case 5u:  cw_mount_pg_prose(ctx, app, compact);                     break;
        case 13u: cw_mount_playground_forms_pickers(ctx, app, compact);     break;
        case 16u: cw_mount_playground_lists_collections(ctx, app, compact); break;
        case 17u: cw_mount_playground_canvas_2d(ctx, app, compact);         break;
#endif
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_SHADER_PG)
        case 11u: cw_mount_pg_shader_playground(ctx, app, compact);         break;
#endif
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_AI_CHAT)
        case 15u: cw_mount_playground_ai(ctx, app, compact);                break;
#endif
        default:                                                            break;
    }
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_PLAYGROUND_H */
