#ifndef IGNI_FLAGSHIP_SITE_COMP_PG_SHADERS_H
#define IGNI_FLAGSHIP_SITE_COMP_PG_SHADERS_H

/* ==================== Component Wiki Playgrounds: Pages 10..11 ====================
 *   Page 10 (shader-canvas)     : Pre-Compiled 3-Mode Shader Canvas + Dual-Texture (u_image + u_image_b) Crossfade
 *   Page 11 (shader-playground) : Live Editable GLSL 450 Shader Playground (Chunk-Local WASM)
 */

#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT)
static const char k_cw_dual_tex_glsl[] =
    "#version 450\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
    "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "layout(set = 0, binding = 1) uniform sampler2D u_image;\n"
    "layout(set = 0, binding = 2) uniform sampler2D u_image_b;\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "float rrect_sdf(vec2 p, vec2 hs, vec4 r) {\n"
    "    vec2 rr = (p.x > 0.0) ? r.yz : r.xw;\n"
    "    float rad = (p.y > 0.0) ? rr.y : rr.x;\n"
    "    vec2 q = abs(p) - hs + vec2(rad, rad);\n"
    "    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0, 0.0))) - rad;\n"
    "}\n"
    "void main() {\n"
    "    vec2 hs = 0.5 * u_rect_px.zw;\n"
    "    float d_own = rrect_sdf(v_local_px - hs, hs, u_radii);\n"
    "    float mask = 1.0 - smoothstep(-0.75, 0.75, d_own);\n"
    "    vec2 chs = 0.5 * (u_clip_rect.zw - u_clip_rect.xy);\n"
    "    vec2 cc  = 0.5 * (u_clip_rect.xy + u_clip_rect.zw);\n"
    "    float d_clip = rrect_sdf(v_screen_px - cc, chs, u_clip_radii);\n"
    "    mask *= 1.0 - smoothstep(-0.75, 0.75, d_clip);\n"
    "    vec4 a = texture(u_image, v_uv);\n"
    "    vec4 b = texture(u_image_b, v_uv);\n"
    "    float mix_t = clamp(u_params[0].x, 0.0, 1.0);\n"
    "    float sweep = smoothstep(mix_t - 0.18, mix_t + 0.18, 1.0 - v_uv.x);\n"
    "    float w = clamp(mix(mix_t, sweep, 0.45), 0.0, 1.0);\n"
    "    vec3 rgb = mix(a.rgb, b.rgb, w);\n"
    "    float alpha = clamp(u_flags.x, 0.0, 1.0) * mask;\n"
    "    out_color = vec4(rgb * alpha, alpha);\n"
    "}\n";

typedef struct {
    ig_node_t  canvas;
    ig_image_t tex_a;
    ig_image_t tex_b_pool[4];
    int32_t    tex_b_idx;
    ig_sig_t   mix_sig;
    ig_sig_t   status_sig;
} cw_dual_tex_rt_t;

static ig_shader_t cw_register_dual_tex_shader(ig_ctx_t *ctx) {
    ig_shader_t existing = ig_shader_find(ctx, "site.cw.dual_tex_xfade");
    if (!ig_shader_is_null(existing)) return existing;

    ig_shader_desc_t desc;
    memset(&desc, 0, sizeof(desc));
    desc.name        = "site.cw.dual_tex_xfade";
    desc.glsl450_src = k_cw_dual_tex_glsl;
#if !defined(__wasm__)
    uint32_t *spv_words = NULL;
    uint32_t  spv_count = 0u;
    const ig_backend_vtable_t *be = ig_ctx_backend(ctx);
    if (be && be->compile_glsl_spv) {
        char err[256];
        if (be->compile_glsl_spv(be->ud, k_cw_dual_tex_glsl, strlen(k_cw_dual_tex_glsl),
                                 &spv_words, &spv_count, err, sizeof(err))) {
            desc.spirv_words      = spv_words;
            desc.spirv_word_count = spv_count;
        }
    }
#endif
    ig_shader_t sh = ig_shader_register_glsl(ctx, &desc, NULL, 0u);
#if !defined(__wasm__)
    if (spv_words) {
        ig_alloc_t a = ig_alloc_default();
        ig_mem_free(&a, spv_words);
    }
#endif
    return sh;
}

static void cw_dual_tex_sync(ig_ctx_t *ctx, void *ud) {
    static const char *const k_b_names[4] = {
        "Amber Vinyl", "Deep Oceanic", "Crimson Prism", "Sunset Synthwave"
    };
    cw_dual_tex_rt_t *rt = (cw_dual_tex_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->canvas)) return;
    float t = ig_clampf(ig_sig_get_f32(ctx, rt->mix_sig), 0.0f, 1.0f);
    float p[4] = { t, 0.0f, 0.0f, 1.0f };
    ig_shader_canvas_set_params(ctx, rt->canvas, p, 4u);
    IG_UNTRACK(ctx) {
        ig_sig_fmt(ctx, rt->status_sig,
                   "u_image: Nocturnal Skyline  <->  u_image_b: %s  |  Crossfade: %d%% (0 layout passes)",
                   k_b_names[rt->tex_b_idx & 3], (int)(t * 100.0f + 0.5f));
    }
}

static void cw_dual_tex_swap_b(ig_ev_t *ev, void *ud) {
    cw_dual_tex_rt_t *rt = (cw_dual_tex_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->canvas)) return;
    rt->tex_b_idx = (rt->tex_b_idx + 1) & 3;
    ig_shader_canvas_set_image_b(ev->ctx, rt->canvas, rt->tex_b_pool[rt->tex_b_idx]);
    cw_dual_tex_sync(ev->ctx, rt);
}

static void cw_mount_pg_dual_tex_card(ig_ctx_t *ctx, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    ig_shader_t sh = cw_register_dual_tex_shader(ctx);
    if (ig_shader_is_null(sh)) return;

    cw_dual_tex_rt_t *rt = (cw_dual_tex_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_dual_tex_rt_t));
    if (!rt) return;
    rt->tex_a         = site_art_create_album_cover(ctx, 0);
    rt->tex_b_pool[0] = site_art_create_album_cover(ctx, 1);
    rt->tex_b_pool[1] = site_art_create_album_cover(ctx, 2);
    rt->tex_b_pool[2] = site_art_create_album_cover(ctx, 3);
    rt->tex_b_pool[3] = site_art_create_album_cover(ctx, 4);
    rt->tex_b_idx     = 3;
    rt->mix_sig       = ig_sig_f32(ctx, 0.45f);
    rt->status_sig    = ig_sig_str(ctx, "u_image: Nocturnal Skyline  <->  u_image_b: Sunset Synthwave  |  Crossfade: 45% (0 layout passes)");

    IG_CARD(&(ig_card_t){
        .title    = "Dual-Texture GPU Crossfade (u_image + u_image_b)",
        .subtitle = "Binds two scope-owned ig_image_t textures at bindings 1 & 2 and blends them in linear light with 0 layout passes.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.70f),
    }) {
        float init_p[4] = { 0.45f, 0.0f, 0.0f, 1.0f };
        rt->canvas = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
            .shader              = sh,
            .image               = rt->tex_a,
            .image_b             = rt->tex_b_pool[rt->tex_b_idx],
            .w                   = ig_pct(100.0f),
            .h                   = ig_rem(compact ? 8.5f : 10.5f),
            .radius_rem          = 0.60f,
            .initial_params      = init_p,
            .initial_param_count = 4u,
            .a11y_label          = "Dual-texture GPU crossfade shader preview",
        });
        if (compact) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                    IG_TEXT("Mix", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .no_shrink = true });
                    IG_SLIDER(&(ig_slider_t){
                        .variant    = IG_SLIDER_SLIM,
                        .a11y_label = "Dual-texture crossfade mix",
                        .value      = rt->mix_sig,
                        .min_val    = 0.0f,
                        .max_val    = 1.0f,
                        .step       = 0.05f,
                        .w          = ig_grow(1.0f),
                    });
                }
                IG_BUTTON(&(ig_btn_t){
                    .label = "Swap Texture B", .icon = IG_ICON_LAYERS, .variant = IG_BTN_SURFACE,
                    .on_click = cw_dual_tex_swap_b, .ud = rt,
                });
            }
        } else {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                IG_TEXT("Mix", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .no_shrink = true });
                IG_SLIDER(&(ig_slider_t){
                    .variant    = IG_SLIDER_SLIM,
                    .a11y_label = "Dual-texture crossfade mix",
                    .value      = rt->mix_sig,
                    .min_val    = 0.0f,
                    .max_val    = 1.0f,
                    .step       = 0.05f,
                    .w          = ig_grow(1.0f),
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Swap Texture B", .icon = IG_ICON_LAYERS, .variant = IG_BTN_SURFACE,
                    .on_click = cw_dual_tex_swap_b, .ud = rt,
                });
            }
        }
        IG_TEXT_BIND(rt->status_sig, &(ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
        });
    }
    ig_effect_create(ctx, cw_dual_tex_sync, rt);
}
#endif

/* ── Page 10 (Shader Canvas) ── */
static void cw_mount_pg_shader_canvas(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    static const char *const k_sh_modes[3] = { "Spectrum", "Waveform", "Radial" };
    ig_shader_t sh = site_music_viz_register(ctx);
    cw_sh_rt_t *srt = (cw_sh_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_sh_rt_t));
    if (srt) {
        srt->app         = app;
        srt->layout_base = ig_layout_stats(ctx).layout_pass_count;
        site_viz_init_frozen_pose(&srt->sim, 0, ig_sig_get_f32(ctx, app->cw_sh_intensity));
    }

    IG_CARD(&(ig_card_t){
        .title    = "Live Pre-Compiled Shader Canvas",
        .subtitle = "Single-source GLSL 450 compiled at build time into SPIR-V, WebGPU WGSL, and WebGL2 via igni shader compile. Click the canvas or toggle Play/Pause and sliders to update u_params with 0 layout passes.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.75f),
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(0.75f, 0.50f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.45f },
        }) {
            ig_node_t st_host = ig_builder_parent(ctx);
            ig_node_t *st_ud = (ig_node_t *)ig_scope_alloc(ctx, sizeof(ig_node_t));
            if (st_ud) {
                *st_ud = st_host;
                ig_effect_create(ctx, cw_recessed_bg_sync, st_ud);
            }
            IG_TEXT_BIND(app->cw_sh_status, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
            });
        }

        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_TABS(&(ig_tabs_t){
                .labels = k_sh_modes, .count = 3u, .active = app->cw_sh_mode,
                .a11y_label = "Shader Canvas visualizer mode",
            });
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_rem(11.2f), .no_shrink = true } }) {
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label = "Play / Pause",
                    .checked = app->cw_sh_playing,
                });
            }
        }

        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_rem(compact ? 11.5f : 14.0f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1 },
        }) {
            float init_p[IG_SHADER_MAX_PARAMS];
            site_viz_pack_params(srt ? &srt->sim : NULL,
                                 ig_sig_get_i32(ctx, app->cw_sh_mode), true,
                                 0.50f, ig_sig_get_f32(ctx, app->cw_sh_intensity),
                                 false, ig_rgba(0, 0, 0, 0), 0.96f, 0.22f, init_p);
            ig_node_t cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader              = sh,
                .w                   = ig_pct(100.0f),
                .h                   = ig_pct(100.0f),
                .radius_rem          = 0.65f,
                .animate_sig         = app->cw_sh_playing,
                .on_frame            = cw_sh_on_frame,
                .on_frame_ud         = srt,
                .initial_params      = init_p,
                .initial_param_count = IG_SHADER_MAX_PARAMS,
                .a11y_label          = "Live GPU Shader Canvas preview (click to cycle Spectrum, Waveform, Radial)",
                .on_click            = cw_sh_on_cycle,
                .on_click_ud         = app,
            });
            if (srt) {
                srt->canvas = cv;
                (void)ig_effect_create(ctx, cw_sh_sync_effect, srt);
            }
        }

        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(11.5rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_SLIDER(&(ig_slider_t){
                .label = "Speed", .value = app->cw_sh_speed,
                .min_val = 0.25f, .max_val = 2.50f, .step = 0.05f,
            });
            IG_SLIDER(&(ig_slider_t){
                .label = "Frequency", .value = app->cw_sh_freq,
                .min_val = 0.50f, .max_val = 2.50f, .step = 0.05f,
            });
            IG_SLIDER(&(ig_slider_t){
                .label = "Glow", .value = app->cw_sh_intensity,
                .min_val = 0.40f, .max_val = 1.60f, .step = 0.05f,
            });
        }
    }

#if !defined(IG_WASM_CHUNK_SHADER_PG) && !defined(IG_WASM_CHUNK_AI_CHAT)
    cw_mount_pg_dual_tex_card(ctx, compact);
#endif
}

/* ── Page 11 (Shader Playground) ── */
static void cw_mount_pg_shader_playground(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_SHADER_PG)
    ig_ctx_t *_ig_ctx = ctx;
    ig_sig_t freq_sig = ig_sig_f32(ctx, 2.20f);
    ig_sig_t glow_sig = ig_sig_f32(ctx, 1.05f);

    ig_shader_set_dynamic_scale(ctx, true, 60.0f, 0.50f);
    ig_on_cleanup(ctx, cw_shader_drs_cleanup, ctx);

    IG_CARD(&(ig_card_t){
        .title    = "Live GLSL 450 Shader Playground",
        .subtitle = "Edit single-source GLSL 450 and press Compile & Run (or Ctrl+Enter). Compiles in-memory to WebGPU WGSL & WebGL2 in WASM and to SPIR-V via glslc natively; sliders update u_params[0].xyz with 0 layout passes.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.75f),
    }) {
        ig_shader_desc_t pg_desc = ig_shader_desc_playground_waves("site.cw.shader_playground");
        ig_shader_t pg_sh = ig_shader_register_glsl(ctx, &pg_desc, NULL, 0u);
        (void)IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
            .title          = "Stonebreak Energy Waves (GLSL 450)",
            .shader_name    = "site.cw.shader_playground",
            .initial_shader = pg_sh,
            .animate_sig    = app->cw_pg_playing,
            .param_sigs     = { app->cw_pg_speed, freq_sig, glow_sig },
            .param_count    = 3u,
            .frameless      = true,
            .w              = ig_pct(100.0f),
            .radius_rem     = 0.65f,
            .a11y_label     = "Live GLSL 450 shader playground",
        });

        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(11.5rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_SLIDER(&(ig_slider_t){
                .label = "Speed", .value = app->cw_pg_speed,
                .min_val = 0.25f, .max_val = 2.50f, .step = 0.05f,
            });
            IG_SLIDER(&(ig_slider_t){
                .label = "Frequency", .value = freq_sig,
                .min_val = 1.00f, .max_val = 5.00f, .step = 0.10f,
            });
            IG_SLIDER(&(ig_slider_t){
                .label = "Glow", .value = glow_sig,
                .min_val = 0.30f, .max_val = 1.80f, .step = 0.05f,
            });
        }
    }
#else
    (void)ctx; (void)app;
#endif
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_PG_SHADERS_H */
