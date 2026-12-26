/*
 * src/core/ig_shader_playground.c — Reusable Live GLSL 450 Shader Playground (Component #42)
 *
 * Pure ISO C11 design-system component combining:
 *   - Syntax-highlighted GLSL 450 IG_CODE_EDITOR (with Ctrl+Enter compile chord)
 *   - Live in-memory GLSL 450 -> WGSL + WebGL2 transpiler + optional native SPIR-V backend hook
 *   - Standalone responsive Split-Pane / Stacked preview OR editor-only mode driving an external_canvas
 *   - Inline line:col SH001..SH010 diagnostics banner with fix hints
 *   - Scope-owned lifecycle cleanup (0 leaks under ASan+LSan, 0 B when dead-code stripped)
 *
 * Zero OS, POSIX, Vulkan, Wayland, or file I/O headers.
 */
#include <igni/igni.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *pg_strdup(const ig_alloc_t *a, const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *copy = (char *)ig_mem_calloc(a, 1u, n + 1u);
    if (!copy) return NULL;
    memcpy(copy, s, n + 1u);
    return copy;
}

static const char *const k_pg_default_glsl =
    "#version 450\n"
    "\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px;\n"
    "    vec4 u_clip_rect;\n"
    "    vec4 u_clip_radii;\n"
    "    vec4 u_radii;\n"
    "    vec4 u_time_dpi;\n"
    "    vec4 u_flags;\n"
    "    vec4 u_theme_bg;\n"
    "    vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "\n"
    "float sd_rbox(vec2 p, vec2 b, vec4 r) {\n"
    "    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y)\n"
    "                            : ((p.y > 0.0) ? r.w : r.x);\n"
    "    rad = min(rad, min(b.x, b.y));\n"
    "    vec2 q = abs(p) - b + vec2(rad);\n"
    "    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "    vec2 clip_c = 0.5 * (u_clip_rect.xy + u_clip_rect.zw);\n"
    "    vec2 clip_h = max(0.5 * (u_clip_rect.zw - u_clip_rect.xy), vec2(0.0));\n"
    "    float m_clip = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_screen_px - clip_c, clip_h, u_clip_radii));\n"
    "    vec2 sz = max(u_rect_px.zw, vec2(1.0));\n"
    "    float m_own = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_local_px - 0.5 * sz, 0.5 * sz, u_radii));\n"
    "    float mask = m_clip * m_own * clamp(u_flags.x, 0.0, 1.0);\n"
    "    if (mask <= 0.001) discard;\n"
    "\n"
    "    float tm = u_time_dpi.x;\n"
    "    vec2 p = v_uv - vec2(0.5 + 0.14 * sin(tm * 0.8), 0.5 + 0.10 * cos(tm * 0.6));\n"
    "    float glow = exp(-dot(p, p) * 6.5);\n"
    "    vec3 col = mix(u_theme_bg.rgb * 0.12, u_theme_accent.rgb, clamp(glow * 0.65, 0.0, 1.0));\n"
    "    out_color = vec4(col * mask, mask);\n"
    "}\n";

typedef struct {
    ig_ctx_t             *ctx;
    ig_alloc_t            alloc;
    ig_scope_t            owner_scope;
    char                 *initial_src_copy;
    char                  shader_name[96];
    ig_doc_t              doc;
    ig_node_t             root_node;
    ig_node_t             canvas_wide;
    ig_node_t             canvas_narrow;
    ig_node_t             external_canvas;
    ig_shader_t           initial_shader;
    ig_shader_t           active_shader;
    ig_shader_t           owned_shader;
    ig_sig_t              animate_sig;
    ig_sig_t              param_sigs[4];
    uint32_t              param_count;
    ig_sig_t              play_label_sig;
    ig_sig_t              play_tone_sig;
    ig_sig_t              status_label_sig;
    ig_sig_t              status_tone_sig;
    ig_sig_t              has_error_sig;
    ig_sig_t              err_code_sig;
    ig_sig_t              err_msg_sig;
    ig_sig_t              err_hint_sig;
    ig_sig_t              has_hint_sig;
    ig_shader_compile_fn  on_compile;
    void                 *on_compile_ud;
    void                (*on_status)(ig_ctx_t *ctx, bool ok, const char *err_code,
                                     const char *err_msg, void *ud);
    void                 *on_status_ud;
    bool                  auto_compile;
    bool                  owns_doc;
    bool                  persist_shader_on_unmount;
} ig_pg_state_t;

static bool pg_is_alive(const ig_ctx_t *ctx, ig_scope_t owner_scope, ig_node_t root_node) {
    if (!ctx || !ig_scope_is_alive(ctx, owner_scope)) return false;
    if (!ig_node_is_null(root_node) && !ig_node_is_alive(ctx, root_node)) return false;
    return true;
}

static void pg_push_params(ig_ctx_t *ctx, ig_pg_state_t *st) {
    if (!ctx || !st) return;
    ig_scope_t owner_scope = st->owner_scope;
    ig_node_t  root_node   = st->root_node;
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    uint32_t n = st->param_count > 4u ? 4u : st->param_count;
    if (n == 0u) return;
    ig_sig_t sigs[4];
    for (uint32_t i = 0u; i < n; i++) sigs[i] = st->param_sigs[i];
    float vals[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (uint32_t i = 0u; i < n; i++) {
        if (!ig_sig_is_null(sigs[i])) {
            vals[i] = ig_sig_get_f32(ctx, sigs[i]);
            if (!pg_is_alive(ctx, owner_scope, root_node)) return;
        }
    }
    if (!ig_node_is_null(st->external_canvas) && ig_node_is_alive(ctx, st->external_canvas)) {
        ig_shader_canvas_set_params(ctx, st->external_canvas, vals, n);
    }
    if (!ig_node_is_null(st->canvas_wide) && ig_node_is_alive(ctx, st->canvas_wide)) {
        ig_shader_canvas_set_params(ctx, st->canvas_wide, vals, n);
    }
    if (!ig_node_is_null(st->canvas_narrow) && ig_node_is_alive(ctx, st->canvas_narrow)) {
        ig_shader_canvas_set_params(ctx, st->canvas_narrow, vals, n);
    }
}

static void pg_sync_params_effect(ig_ctx_t *ctx, void *ud) {
    ig_pg_state_t *st = (ig_pg_state_t *)ud;
    pg_push_params(ctx, st);
}

static void pg_bind_shader_targets(ig_pg_state_t *st, ig_shader_t sh) {
    if (!st || !st->ctx) return;
    ig_ctx_t *ctx = st->ctx;
    if (!ig_node_is_null(st->external_canvas) && ig_node_is_alive(ctx, st->external_canvas)) {
        ig_shader_canvas_set_shader(ctx, st->external_canvas, sh);
    }
    if (!ig_node_is_null(st->canvas_wide) && ig_node_is_alive(ctx, st->canvas_wide)) {
        ig_shader_canvas_set_shader(ctx, st->canvas_wide, sh);
    }
    if (!ig_node_is_null(st->canvas_narrow) && ig_node_is_alive(ctx, st->canvas_narrow)) {
        ig_shader_canvas_set_shader(ctx, st->canvas_narrow, sh);
    }
    pg_push_params(ctx, st);
}

static void pg_set_error(ig_pg_state_t *st, const char *code,
                         const char *msg, const char *hint) {
    if (!st || !st->ctx) return;
    ig_ctx_t  *ctx         = st->ctx;
    ig_scope_t owner_scope = st->owner_scope;
    ig_node_t  root_node   = st->root_node;
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    void (*on_status)(ig_ctx_t *, bool, const char *, const char *, void *) = st->on_status;
    void *on_status_ud = st->on_status_ud;
    const char *ec = (code && code[0]) ? code : "ERROR";
    const char *em = (msg && msg[0])   ? msg  : "Shader compilation failed";
    ig_batch_begin(ctx);
    ig_sig_set_str(ctx, st->err_code_sig, ec);
    ig_sig_set_str(ctx, st->err_msg_sig,  em);
    ig_sig_set_str(ctx, st->err_hint_sig, (hint && hint[0]) ? hint : "");
    ig_sig_set_bool(ctx, st->has_hint_sig, hint && hint[0] != '\0');
    ig_sig_set_bool(ctx, st->has_error_sig, true);
    ig_sig_set_str(ctx, st->status_label_sig, "Error");
    ig_sig_set_i32(ctx, st->status_tone_sig, (int32_t)IG_TONE_DANGER);
    ig_batch_end(ctx);
    if (on_status && pg_is_alive(ctx, owner_scope, root_node)) {
        on_status(ctx, false, ec, em, on_status_ud);
    }
}

static bool pg_compile_now(ig_pg_state_t *st) {
    if (!st || !st->ctx) return false;
    ig_ctx_t  *ctx         = st->ctx;
    ig_scope_t owner_scope = st->owner_scope;
    ig_node_t  root_node   = st->root_node;
    if (!pg_is_alive(ctx, owner_scope, root_node) || !ig_doc_is_alive(ctx, st->doc)) return false;

    ig_shader_compile_fn on_compile    = st->on_compile;
    void                *on_compile_ud = st->on_compile_ud;
    void (*on_status)(ig_ctx_t *, bool, const char *, const char *, void *) = st->on_status;
    void                *on_status_ud  = st->on_status_ud;

    ig_str_buf_t src_buf;
    ig_str_buf_init(&src_buf, st->alloc);
    if (!ig_doc_get_text(ctx, st->doc, &src_buf)) {
        ig_str_buf_free(&src_buf);
        pg_set_error(st, "SH000", "Unable to read shader source from editor", "");
        return false;
    }

    const char *src     = src_buf.data ? src_buf.data : "";
    size_t      src_len = src_buf.len;
    double      t0      = ig_now_ms_f64(ctx);

    ig_shader_desc_t desc;
    memset(&desc, 0, sizeof(desc));
    char err_buf[512];
    err_buf[0] = '\0';

    ig_shader_transpile_result_t tres;
    memset(&tres, 0, sizeof(tres));
    uint32_t *spv_words      = NULL;
    uint32_t  spv_word_count = 0u;
    bool      used_builtin   = false;

    if (on_compile) {
        bool ok = on_compile(ctx, src, src_len, &desc, err_buf, sizeof(err_buf), on_compile_ud);
        if (!pg_is_alive(ctx, owner_scope, root_node)) {
            ig_str_buf_free(&src_buf);
            return false;
        }
        if (!ok) {
            ig_str_buf_free(&src_buf);
            pg_set_error(st, "COMPILE", err_buf[0] ? err_buf : "Custom shader compiler returned an error", "");
            return false;
        }
        if (!desc.name || !desc.name[0]) desc.name = st->shader_name;
    } else {
        used_builtin = true;
        bool ok = ig_shader_transpile_glsl(src, src_len, "playground.frag", true, &tres);
        if (!ok || tres.error_count > 0u) {
            char code_loc[48];
            const char *msg  = "GLSL 450 compilation error";
            const char *hint = "";
            if (tres.diags && tres.diag_count > 0u) {
                const ig_shader_diag_t *d = &tres.diags[0];
                for (uint32_t i = 0u; i < tres.diag_count; i++) {
                    if (!tres.diags[i].is_warning) { d = &tres.diags[i]; break; }
                }
                snprintf(code_loc, sizeof(code_loc), "%s %u:%u", d->code, (unsigned)d->line, (unsigned)d->col);
                msg  = d->message;
                hint = d->hint;
            } else {
                snprintf(code_loc, sizeof(code_loc), "SH004");
            }
            pg_set_error(st, code_loc, msg, hint);
            ig_shader_transpile_result_free(&tres);
            ig_str_buf_free(&src_buf);
            return false;
        }

#if !defined(__wasm__)
        const ig_backend_vtable_t *be = ig_ctx_backend(ctx);
        if (be && be->compile_glsl_spv) {
            bool spv_ok = be->compile_glsl_spv(be->ud, src, src_len, &spv_words, &spv_word_count,
                                               err_buf, sizeof(err_buf));
            if (!pg_is_alive(ctx, owner_scope, root_node)) {
                free(spv_words);
                ig_shader_transpile_result_free(&tres);
                ig_str_buf_free(&src_buf);
                return false;
            }
            if (!spv_ok) {
                pg_set_error(st, "SH021",
                             err_buf[0] ? err_buf : "Native SPIR-V compilation failed",
                             "Fix the GLSL 450 error reported by glslc.");
                free(spv_words);
                ig_shader_transpile_result_free(&tres);
                ig_str_buf_free(&src_buf);
                return false;
            }
        }
#endif

        desc.name             = st->shader_name;
        desc.spirv_words      = spv_words;
        desc.spirv_word_count = spv_word_count;
        desc.wgsl_src         = tres.wgsl;
        desc.glsl_es300_src   = tres.webgl2;
    }

    ig_shader_t sh = ig_shader_register(ctx, &desc);
    if (used_builtin) {
        free(spv_words);
        ig_shader_transpile_result_free(&tres);
    }
    ig_str_buf_free(&src_buf);

    if (!pg_is_alive(ctx, owner_scope, root_node)) {
        return false;
    }

    if (ig_shader_is_null(sh)) {
        pg_set_error(st, "SH000", "Failed to register compiled shader", "");
        return false;
    }

    if (!ig_shader_is_null(st->owned_shader) &&
        st->owned_shader.raw != sh.raw &&
        st->owned_shader.raw != st->initial_shader.raw) {
        ig_shader_unregister(ctx, st->owned_shader);
    }
    st->owned_shader  = sh;
    st->active_shader = sh;
    pg_bind_shader_targets(st, sh);
    if (!pg_is_alive(ctx, owner_scope, root_node)) {
        return false;
    }

    double elapsed_ms = ig_now_ms_f64(ctx) - t0;
    if (elapsed_ms < 0.0) elapsed_ms = 0.0;
    char status_buf[48];
    snprintf(status_buf, sizeof(status_buf), "Compiled in %.1f ms", elapsed_ms);

    ig_batch_begin(ctx);
    ig_sig_set_bool(ctx, st->has_error_sig, false);
    ig_sig_set_bool(ctx, st->has_hint_sig, false);
    ig_sig_set_str(ctx, st->status_label_sig, status_buf);
    ig_sig_set_i32(ctx, st->status_tone_sig, (int32_t)IG_TONE_SUCCESS);
    ig_batch_end(ctx);
    if (on_status && pg_is_alive(ctx, owner_scope, root_node)) {
        on_status(ctx, true, "", "", on_status_ud);
    }
    return true;
}

static void pg_sync_play_label(ig_ctx_t *ctx, void *ud) {
    ig_pg_state_t *st = (ig_pg_state_t *)ud;
    if (!st || ig_sig_is_null(st->animate_sig)) return;
    ig_scope_t owner_scope = st->owner_scope;
    ig_node_t  root_node   = st->root_node;
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    bool playing = ig_sig_get_bool(ctx, st->animate_sig);
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    ig_batch_begin(ctx);
    ig_sig_set_str(ctx, st->play_label_sig, playing ? "Pause" : "Play");
    ig_sig_set_i32(ctx, st->play_tone_sig,
                   (int32_t)(playing ? IG_TONE_ACCENT : IG_TONE_DEFAULT));
    ig_batch_end(ctx);
}

static void pg_on_play_click(ig_ev_t *ev, void *ud) {
    ig_pg_state_t *st = (ig_pg_state_t *)ud;
    if (!st || !ev || !ev->ctx) return;
    ig_ctx_t  *ctx         = ev->ctx;
    ig_scope_t owner_scope = st->owner_scope;
    ig_node_t  root_node   = st->root_node;
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    ig_sig_t anim_sig = st->animate_sig;
    bool cur = ig_sig_get_bool(ctx, anim_sig);
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    ig_sig_set_bool(ctx, anim_sig, !cur);
}

static void pg_on_compile_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_pg_state_t *st = (ig_pg_state_t *)ud;
    if (st) (void)pg_compile_now(st);
}

static void pg_on_reset_click(ig_ev_t *ev, void *ud) {
    ig_pg_state_t *st = (ig_pg_state_t *)ud;
    if (!st || !ev || !ev->ctx) return;
    ig_ctx_t  *ctx         = ev->ctx;
    ig_scope_t owner_scope = st->owner_scope;
    ig_node_t  root_node   = st->root_node;
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    void (*on_status)(ig_ctx_t *, bool, const char *, const char *, void *) = st->on_status;
    void *on_status_ud = st->on_status_ud;

    const char *orig = st->initial_src_copy ? st->initial_src_copy : k_pg_default_glsl;
    (void)ig_doc_set_text(ctx, st->doc, orig, strlen(orig));
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    ig_doc_set_cursor(ctx, st->doc, 0u, false);

    if (!ig_shader_is_null(st->initial_shader) && ig_shader_is_alive(ctx, st->initial_shader)) {
        st->active_shader = st->initial_shader;
        pg_bind_shader_targets(st, st->initial_shader);
        if (!pg_is_alive(ctx, owner_scope, root_node)) return;
        ig_batch_begin(ctx);
        ig_sig_set_bool(ctx, st->has_error_sig, false);
        ig_sig_set_bool(ctx, st->has_hint_sig, false);
        ig_sig_set_str(ctx, st->status_label_sig, "Ready");
        ig_sig_set_i32(ctx, st->status_tone_sig, (int32_t)IG_TONE_DEFAULT);
        ig_batch_end(ctx);
        if (on_status && pg_is_alive(ctx, owner_scope, root_node)) {
            on_status(ctx, true, "", "", on_status_ud);
        }
    } else if (st->auto_compile) {
        (void)pg_compile_now(st);
    } else {
        ig_batch_begin(ctx);
        ig_sig_set_bool(ctx, st->has_error_sig, false);
        ig_sig_set_bool(ctx, st->has_hint_sig, false);
        ig_sig_set_str(ctx, st->status_label_sig, "Ready");
        ig_sig_set_i32(ctx, st->status_tone_sig, (int32_t)IG_TONE_DEFAULT);
        ig_batch_end(ctx);
        if (on_status && pg_is_alive(ctx, owner_scope, root_node)) {
            on_status(ctx, true, "", "", on_status_ud);
        }
    }
}

static void pg_on_copy_click(ig_ev_t *ev, void *ud) {
    ig_pg_state_t *st = (ig_pg_state_t *)ud;
    if (!st || !ev || !ev->ctx) return;
    ig_ctx_t  *ctx         = ev->ctx;
    ig_scope_t owner_scope = st->owner_scope;
    ig_node_t  root_node   = st->root_node;
    if (!pg_is_alive(ctx, owner_scope, root_node)) return;
    ig_str_buf_t sb;
    ig_str_buf_init(&sb, st->alloc);
    if (ig_doc_get_text(ctx, st->doc, &sb)) {
        ig_clipboard_set(ctx, sb.data ? sb.data : "", sb.len);
        if (pg_is_alive(ctx, owner_scope, root_node)) {
            ig_batch_begin(ctx);
            ig_sig_set_str(ctx, st->status_label_sig, "Copied");
            ig_sig_set_i32(ctx, st->status_tone_sig, (int32_t)IG_TONE_ACCENT);
            ig_batch_end(ctx);
        }
    }
    ig_str_buf_free(&sb);
}

static void pg_editor_key_cb(ig_ev_t *ev, void *ud) {
    ig_pg_state_t *st = (ig_pg_state_t *)ud;
    if (!st || !ev) return;
    if (ev->key == IG_KEY_ENTER && (ev->mods & IG_MOD_CTRL) != 0u) {
        (void)pg_compile_now(st);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void pg_cleanup(void *ud) {
    ig_pg_state_t *st = (ig_pg_state_t *)ud;
    if (!st) return;
    ig_ctx_t *ctx = st->ctx;
    if (ctx) {
        if (!st->persist_shader_on_unmount) {
            if (!ig_node_is_null(st->external_canvas) && ig_node_is_alive(ctx, st->external_canvas) &&
                !ig_shader_is_null(st->initial_shader) && ig_shader_is_alive(ctx, st->initial_shader) &&
                st->active_shader.raw != st->initial_shader.raw) {
                ig_shader_canvas_set_shader(ctx, st->external_canvas, st->initial_shader);
            }
            if (!ig_shader_is_null(st->owned_shader) &&
                st->owned_shader.raw != st->initial_shader.raw) {
                ig_shader_unregister(ctx, st->owned_shader);
            }
        }
        if (st->owns_doc && !ig_doc_is_null(st->doc)) {
            ig_doc_destroy(ctx, st->doc);
        }
    }
    ig_mem_free(&st->alloc, st->initial_src_copy);
    st->initial_src_copy = NULL;
}

static ig_node_t pg_mount_editor(ig_ctx_t *ctx, ig_pg_state_t *st, ig_len_t h_len, bool fill_h) {
    ig_node_t ed = ig_build_code_editor(ctx, &(ig_editor_t){
        .doc          = st->doc,
        .lang         = IG_LANG_C11,
        .line_numbers = true,
        .compact      = true,
        .flush        = true,
        .wrap         = true,
        .a11y_label   = "Shader GLSL source editor",
        .w            = ig_pct(100.0f),
        .h            = h_len,
        .fill         = fill_h,
    });
    if (!ig_node_is_null(ed)) {
        (void)ig_node_on(ctx, ed, IG_EV_KEY_DOWN, true, pg_editor_key_cb, st);
    }
    return ed;
}

static ig_pg_state_t *pg_begin_build(ig_ctx_t *ctx, ig_node_t parent,
                                     const ig_shader_playground_t *spec,
                                     bool *out_pushed_parent,
                                     bool *out_has_explicit_h) {
    if (!ctx) return NULL;

    ig_pg_state_t *st = (ig_pg_state_t *)ig_scope_calloc(ctx, 1u, sizeof(ig_pg_state_t));
    if (!st) return NULL;
    st->ctx                       = ctx;
    st->alloc                     = ig_alloc_default();
    st->owner_scope               = ig_scope_current(ctx);
    st->initial_shader            = spec ? spec->initial_shader : IG_SHADER_NULL;
    st->active_shader             = st->initial_shader;
    st->owned_shader              = IG_SHADER_NULL;
    st->external_canvas           = spec ? spec->external_canvas : IG_NODE_NULL;
    st->on_compile                = spec ? spec->on_compile : NULL;
    st->on_compile_ud             = spec ? spec->on_compile_ud : NULL;
    st->on_status                 = spec ? spec->on_status : NULL;
    st->on_status_ud              = spec ? spec->on_status_ud : NULL;
    st->auto_compile              = spec ? spec->auto_compile : false;
    st->persist_shader_on_unmount = spec ? spec->persist_shader_on_unmount : false;
    if (spec && spec->param_count > 0u) {
        uint32_t pc = spec->param_count > 4u ? 4u : spec->param_count;
        st->param_count = pc;
        for (uint32_t i = 0u; i < pc; i++) st->param_sigs[i] = spec->param_sigs[i];
    }

    const char *base_name = (spec && spec->shader_name && spec->shader_name[0])
                            ? spec->shader_name : "app.playground";
    const ig_shader_desc_t *init_desc = (!ig_shader_is_null(st->initial_shader))
                                        ? ig_shader_get_desc(ctx, st->initial_shader) : NULL;
    if (init_desc && init_desc->name && init_desc->name[0] &&
        strcmp(base_name, init_desc->name) == 0) {
        snprintf(st->shader_name, sizeof(st->shader_name), "%.90s.live", base_name);
    } else {
        snprintf(st->shader_name, sizeof(st->shader_name), "%s", base_name);
    }

    const char *init_src = (spec && spec->initial_src && spec->initial_src[0])
                           ? spec->initial_src
                           : ((init_desc && init_desc->glsl450_src && init_desc->glsl450_src[0])
                              ? init_desc->glsl450_src
                              : k_pg_default_glsl);
    st->initial_src_copy = pg_strdup(&st->alloc, init_src);
    ig_on_cleanup(ctx, pg_cleanup, st);
    if (spec && !ig_doc_is_null(spec->doc) && ig_doc_is_alive(ctx, spec->doc)) {
        st->doc      = spec->doc;
        st->owns_doc = false;
    } else {
        st->doc      = ig_doc_create(ctx, init_src);
        st->owns_doc = true;
    }
    if (ig_doc_is_null(st->doc)) {
        st->owns_doc = false;
        ig_mem_free(&st->alloc, st->initial_src_copy);
        st->initial_src_copy = NULL;
        return NULL;
    }

    ig_scope_t owner_scope = st->owner_scope;
    st->animate_sig = (spec && !ig_sig_is_null(spec->animate_sig))
                      ? spec->animate_sig : ig_sig_bool(ctx, true);
    bool init_playing = ig_sig_get_bool(ctx, st->animate_sig);
    if (!pg_is_alive(ctx, owner_scope, IG_NODE_NULL)) {
        return NULL;
    }
    st->play_label_sig   = ig_sig_str(ctx, init_playing ? "Pause" : "Play");
    st->play_tone_sig    = ig_sig_i32(ctx, (int32_t)(init_playing ? IG_TONE_ACCENT : IG_TONE_DEFAULT));
    st->status_label_sig = ig_sig_str(ctx, "Ready");
    st->status_tone_sig  = ig_sig_i32(ctx, (int32_t)IG_TONE_DEFAULT);
    st->has_error_sig    = ig_sig_bool(ctx, false);
    st->has_hint_sig     = ig_sig_bool(ctx, false);
    st->err_code_sig     = ig_sig_str(ctx, "");
    st->err_msg_sig      = ig_sig_str(ctx, "");
    st->err_hint_sig     = ig_sig_str(ctx, "");

    ig_effect_create(ctx, pg_sync_play_label, st);
    if (!pg_is_alive(ctx, owner_scope, IG_NODE_NULL)) {
        return NULL;
    }

    bool     has_explicit_h = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO);
    ig_len_t root_w         = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f);
    ig_len_t root_h         = has_explicit_h ? spec->h : ig_fit();
    float    rad_rem        = (spec && spec->radius_rem > 0.0f) ? spec->radius_rem : 0.75f;
    bool     frameless      = spec ? spec->frameless : false;
    bool     hide_header    = spec ? spec->hide_header : false;
    bool     hide_title     = spec ? spec->hide_title : false;
    const char *title       = (spec && spec->title && spec->title[0]) ? spec->title : "Shader Playground";
    const char *subtitle    = (spec && spec->subtitle && spec->subtitle[0]) ? spec->subtitle : NULL;
    const char *a11y        = (spec && spec->a11y_label && spec->a11y_label[0]) ? spec->a11y_label : title;

    bool pushed_parent = false;
    if (!ig_node_is_null(parent) && parent.raw != ig_builder_parent(ctx).raw) {
        ig_builder_push(ctx, parent);
        pushed_parent = true;
    }

    ig_node_t root = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir           = IG_DIR_COL,
            .gap           = ig_rem(0.65f),
            .pad           = frameless ? ig_pad_rem(0.0f) : ig_pad_rem(0.85f),
            .w             = root_w,
            .h             = root_h,
            .clip_overflow = !frameless,
        },
        .style = {
            .bg_tok     = frameless ? IG_TOK_NONE : IG_TOK_SURFACE_CARD,
            .radius_rem = frameless ? 0.0f : rad_rem,
            .inner_rim  = frameless ? 0.0f : 0.145f,
        },
        .role       = IG_A11Y_ROLE_REGION,
        .a11y_label = a11y,
    });
    st->root_node = root;
    if (ig_node_is_null(root)) {
        if (pushed_parent) ig_builder_pop(ctx);
        return NULL;
    }

    ig_builder_push(ctx, root);

    /* 1. Responsive Toolbar Header (optional via hide_header) */
    if (!hide_header) {
        ig_node_t hdr = ig_build_row(ctx, &(ig_row_t){
            .align_x = IG_SPACE_BETWEEN,
            .align_y = IG_CENTER,
            .gap     = ig_rem(0.50f),
            .wrap    = true,
            .w       = ig_pct(100.0f),
        });
        if (!ig_node_is_null(hdr)) {
            ig_builder_push(ctx, hdr);

            ig_node_t left = ig_build_row(ctx, &(ig_row_t){
                .align_y = IG_CENTER,
                .gap     = ig_rem(0.50f),
                .wrap    = true,
            });
            if (!ig_node_is_null(left)) {
                ig_builder_push(ctx, left);
                if (!hide_title) {
                    ig_build_text(ctx, title, &(ig_text_t){
                        .role   = frameless ? IG_TYPE_BODY : IG_TYPE_H3,
                        .fg_tok = IG_TOK_FG_PRIMARY,
                        .wrap   = true,
                    });
                }
                ig_build_badge(ctx, &(ig_badge_t){
                    .label_sig = st->status_label_sig,
                    .tone_sig  = st->status_tone_sig,
                });
                ig_builder_pop(ctx);
            }

            ig_node_t actions = ig_build_row(ctx, &(ig_row_t){
                .align_y = IG_CENTER,
                .gap     = ig_rem(0.35f),
                .wrap    = true,
            });
            if (!ig_node_is_null(actions)) {
                ig_builder_push(ctx, actions);
                ig_node_t play_btn = ig_build_button(ctx, &(ig_btn_t){
                    .label_sig  = st->play_label_sig,
                    .tone_sig   = st->play_tone_sig,
                    .a11y_label = "Toggle shader animation",
                    .variant    = IG_BTN_SURFACE,
                    .on_click   = pg_on_play_click,
                    .ud         = st,
                });
                if (!ig_node_is_null(play_btn) && ig_node_is_alive(ctx, play_btn)) {
                    ig_layout_in_t pli = *ig_node_get_layout(ctx, play_btn);
                    pli.min_w = ig_rem(4.6f);
                    ig_node_set_layout(ctx, play_btn, &pli);
                }
                ig_build_button(ctx, &(ig_btn_t){
                    .label    = "Copy",
                    .variant  = IG_BTN_SURFACE,
                    .on_click = pg_on_copy_click,
                    .ud       = st,
                });
                ig_build_button(ctx, &(ig_btn_t){
                    .label    = "Reset",
                    .variant  = IG_BTN_SURFACE,
                    .on_click = pg_on_reset_click,
                    .ud       = st,
                });
                ig_build_button(ctx, &(ig_btn_t){
                    .label    = "Compile & Run",
                    .variant  = IG_BTN_SOLID,
                    .on_click = pg_on_compile_click,
                    .ud       = st,
                });
                if (spec && spec->header_extra) {
                    ig_node_t root_node = root;
                    spec->header_extra(ctx, actions, spec->header_extra_ud);
                    if (!pg_is_alive(ctx, owner_scope, root_node)) {
                        ig_builder_pop(ctx); /* actions */
                        ig_builder_pop(ctx); /* hdr */
                        ig_builder_pop(ctx); /* root */
                        if (pushed_parent) ig_builder_pop(ctx);
                        return NULL;
                    }
                }
                ig_builder_pop(ctx);
            }

            ig_builder_pop(ctx);
        }

        if (subtitle) {
            ig_build_text(ctx, subtitle, &(ig_text_t){
                .role   = IG_TYPE_SMALL,
                .fg_tok = IG_TOK_FG_SECONDARY,
                .wrap   = true,
            });
        }
    }

    /* 2. Inline Line:Col Diagnostic Banner (visible only on compile error) */
    ig_node_t diag_box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_COL,
            .gap = ig_rem(0.25f),
            .pad = ig_pad_xy_rem(0.65f, 0.50f),
            .w   = ig_pct(100.0f),
        },
        .style = {
            .bg_tok      = IG_TOK_SURFACE_ELEVATED,
            .radius_rem  = 0.45f,
            .inner_rim   = 0.08f,
            .visible_sig = st->has_error_sig,
        },
        .role        = IG_A11Y_ROLE_ALERT,
        .a11y_label  = "Shader compilation diagnostics",
    });
    if (!ig_node_is_null(diag_box)) {
        ig_builder_push(ctx, diag_box);
        ig_node_t diag_hdr = ig_build_row(ctx, &(ig_row_t){
            .align_y = IG_CENTER,
            .gap     = ig_rem(0.45f),
            .wrap    = true,
            .w       = ig_pct(100.0f),
        });
        if (!ig_node_is_null(diag_hdr)) {
            ig_builder_push(ctx, diag_hdr);
            ig_build_badge(ctx, &(ig_badge_t){
                .label_sig = st->err_code_sig,
                .tone      = IG_TONE_DANGER,
            });
            ig_build_text_bind(ctx, st->err_msg_sig, &(ig_text_t){
                .role   = IG_TYPE_SMALL,
                .fg_tok = IG_TOK_DANGER_FG,
                .wrap   = true,
            });
            ig_builder_pop(ctx);
        }
        ig_node_t hint_wrap = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
            .style  = { .visible_sig = st->has_hint_sig },
        });
        if (!ig_node_is_null(hint_wrap)) {
            ig_builder_push(ctx, hint_wrap);
            ig_build_text_bind(ctx, st->err_hint_sig, &(ig_text_t){
                .role   = IG_TYPE_SMALL,
                .fg_tok = IG_TOK_FG_SECONDARY,
                .wrap   = true,
            });
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);
    }

    *out_pushed_parent  = pushed_parent;
    *out_has_explicit_h = has_explicit_h;
    return st;
}

static void pg_mount_editor_body(ig_ctx_t *ctx, ig_pg_state_t *st,
                                 const ig_shader_playground_t *spec,
                                 bool has_explicit_h) {
    ig_node_t ed_wrap = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir           = IG_DIR_COL,
            .w             = ig_pct(100.0f),
            .h             = has_explicit_h ? ig_grow(1.0f) : ig_rem(16.0f),
            .min_h         = ig_rem(8.0f),
            .clip_overflow = true,
        },
        .style = {
            .bg_tok     = IG_TOK_SURFACE_BASE,
            .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w   = 1.0f,
            .radius_rem = 0.45f,
            .inner_rim  = 0.06f,
        },
    });
    if (!ig_node_is_null(ed_wrap)) {
        ig_builder_push(ctx, ed_wrap);
        (void)pg_mount_editor(ctx, st, ig_grow(1.0f), true);
        ig_builder_pop(ctx);
    }
    if (spec && spec->on_frame) {
        (void)ig_on_frame(ctx, st->animate_sig, spec->on_frame, spec->on_frame_ud);
    }
}

static ig_node_t pg_finish_build(ig_ctx_t *ctx, ig_pg_state_t *st, bool pushed_parent) {
    ig_builder_pop(ctx);
    if (pushed_parent) ig_builder_pop(ctx);

    ig_scope_t owner_scope = st->owner_scope;
    ig_node_t  root_node   = st->root_node;
    if (!pg_is_alive(ctx, owner_scope, root_node)) {
        return IG_NODE_NULL;
    }

    if (st->auto_compile && ig_shader_is_null(st->initial_shader)) {
        (void)pg_compile_now(st);
        if (!pg_is_alive(ctx, owner_scope, root_node)) {
            return IG_NODE_NULL;
        }
    } else if (!ig_shader_is_null(st->initial_shader)) {
        if (st->persist_shader_on_unmount && !ig_node_is_null(st->external_canvas)) {
            if (!ig_node_is_null(st->canvas_wide) && ig_node_is_alive(ctx, st->canvas_wide)) {
                ig_shader_canvas_set_shader(ctx, st->canvas_wide, st->initial_shader);
            }
            if (!ig_node_is_null(st->canvas_narrow) && ig_node_is_alive(ctx, st->canvas_narrow)) {
                ig_shader_canvas_set_shader(ctx, st->canvas_narrow, st->initial_shader);
            }
            pg_push_params(ctx, st);
        } else {
            pg_bind_shader_targets(st, st->initial_shader);
        }
        if (!pg_is_alive(ctx, owner_scope, root_node)) {
            return IG_NODE_NULL;
        }
    }
    if (st->param_count > 0u) {
        ig_effect_create(ctx, pg_sync_params_effect, st);
    }

    return pg_is_alive(ctx, owner_scope, root_node) ? root_node : IG_NODE_NULL;
}

ig_node_t ig_build_shader_playground_editor(ig_ctx_t *ctx, ig_node_t parent,
                                            const ig_shader_playground_t *spec) {
    bool pushed_parent  = false;
    bool has_explicit_h = false;
    ig_pg_state_t *st = pg_begin_build(ctx, parent, spec, &pushed_parent, &has_explicit_h);
    if (!st) return IG_NODE_NULL;

    pg_mount_editor_body(ctx, st, spec, has_explicit_h);
    return pg_finish_build(ctx, st, pushed_parent);
}

ig_node_t ig_build_shader_playground(ig_ctx_t *ctx, ig_node_t parent,
                                     const ig_shader_playground_t *spec) {
    bool pushed_parent  = false;
    bool has_explicit_h = false;
    ig_pg_state_t *st = pg_begin_build(ctx, parent, spec, &pushed_parent, &has_explicit_h);
    if (!st) return IG_NODE_NULL;

    bool  editor_only = spec ? spec->editor_only : false;
    bool  stacked     = spec ? spec->stacked : false;
    float split_ratio = (spec && spec->split_ratio > 0.15f && spec->split_ratio < 0.85f)
                        ? spec->split_ratio : 0.48f;

    /* 3. Workspace Body: Editor-Only OR Stacked OR Responsive Split-Pane (>= LG) + Stacked (<= MD) */
    ig_sig_t canvas_clock_sig = (spec && spec->on_frame) ? IG_SIG_NULL : st->animate_sig;
    if (editor_only) {
        pg_mount_editor_body(ctx, st, spec, has_explicit_h);
    } else {
        if (!stacked) {
            /* Wide viewports (>= IG_BP_LG): draggable horizontal IG_SPLIT_PANE */
            ig_node_t wide_wrap = ig_build_box(ctx, &(ig_box_t){
                .layout = {
                    .dir          = IG_DIR_COL,
                    .w            = ig_pct(100.0f),
                    .h            = has_explicit_h ? ig_grow(1.0f) : ig_rem(20.0f),
                    .min_h        = ig_rem(10.0f),
                    .show_from_bp = IG_FROM_BP(IG_BP_LG),
                },
            });
            if (!ig_node_is_null(wide_wrap)) {
                ig_builder_push(ctx, wide_wrap);
                ig_sig_t ratio_sig = ig_sig_f32(ctx, split_ratio);
                ig_split_nodes_t sp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                    .vertical      = false,
                    .ratio         = ratio_sig,
                    .default_ratio = split_ratio,
                    .min_ratio     = 0.25f,
                    .max_ratio     = 0.75f,
                    .w             = ig_pct(100.0f),
                    .h             = ig_pct(100.0f),
                    .fill          = true,
                    .a11y_label    = "Shader editor and preview split divider",
                });
                if (!ig_node_is_null(sp.pane_a)) {
                    ig_builder_push(ctx, sp.pane_a);
                    ig_node_t ed_card = ig_build_box(ctx, &(ig_box_t){
                        .layout = {
                            .dir           = IG_DIR_COL,
                            .w             = ig_pct(100.0f),
                            .h             = ig_pct(100.0f),
                            .clip_overflow = true,
                        },
                        .style = {
                            .bg_tok     = IG_TOK_SURFACE_BASE,
                            .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w   = 1.0f,
                            .radius_rem = 0.45f,
                            .inner_rim  = 0.06f,
                        },
                    });
                    if (!ig_node_is_null(ed_card)) {
                        ig_builder_push(ctx, ed_card);
                        (void)pg_mount_editor(ctx, st, ig_grow(1.0f), true);
                        ig_builder_pop(ctx);
                    }
                    ig_builder_pop(ctx);
                }
                if (!ig_node_is_null(sp.pane_b)) {
                    ig_builder_push(ctx, sp.pane_b);
                    ig_node_t cv_card = ig_build_box(ctx, &(ig_box_t){
                        .layout = {
                            .dir           = IG_DIR_COL,
                            .w             = ig_pct(100.0f),
                            .h             = ig_pct(100.0f),
                            .clip_overflow = true,
                        },
                        .style = {
                            .bg_tok     = IG_TOK_SURFACE_BASE,
                            .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w   = 1.0f,
                            .radius_rem = 0.45f,
                            .inner_rim  = 0.06f,
                        },
                    });
                    if (!ig_node_is_null(cv_card)) {
                        st->canvas_wide = ig_build_shader_canvas(ctx, cv_card, &(ig_shader_canvas_spec_t){
                            .shader      = st->active_shader,
                            .w           = ig_pct(100.0f),
                            .h           = ig_pct(100.0f),
                            .radius_rem  = 0.45f,
                            .animate_sig = canvas_clock_sig,
                            .a11y_label  = "Live shader preview",
                        });
                    }
                    ig_builder_pop(ctx);
                }
                ig_builder_pop(ctx);
            }
        }

        /* Compact viewports (<= IG_BP_MD, incl. 310x620) OR forced stacked mode: cleanly stacked column */
        ig_node_t narrow_wrap = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir           = IG_DIR_COL,
                .gap           = ig_rem(0.60f),
                .w             = ig_pct(100.0f),
                .h             = has_explicit_h ? ig_grow(1.0f) : ig_fit(),
                .scroll_y      = has_explicit_h,
                .auto_gutter   = has_explicit_h,
                .show_until_bp = stacked ? IG_BP_ANY : IG_UNTIL_BP(IG_BP_MD),
            },
        });
        if (!ig_node_is_null(narrow_wrap)) {
            ig_builder_push(ctx, narrow_wrap);

            ig_node_t cv_card = ig_build_box(ctx, &(ig_box_t){
                .layout = {
                    .dir           = IG_DIR_COL,
                    .w             = ig_pct(100.0f),
                    .h             = has_explicit_h ? ig_grow(0.42f) : ig_rem(10.0f),
                    .min_h         = ig_rem(5.0f),
                    .clip_overflow = true,
                },
                .style = {
                    .bg_tok     = IG_TOK_SURFACE_BASE,
                    .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w   = 1.0f,
                    .radius_rem = 0.45f,
                    .inner_rim  = 0.06f,
                },
            });
            if (!ig_node_is_null(cv_card)) {
                st->canvas_narrow = ig_build_shader_canvas(ctx, cv_card, &(ig_shader_canvas_spec_t){
                    .shader      = st->active_shader,
                    .w           = ig_pct(100.0f),
                    .h           = ig_pct(100.0f),
                    .radius_rem  = 0.45f,
                    .animate_sig = canvas_clock_sig,
                    .a11y_label  = "Live shader preview",
                });
            }

            ig_node_t ed_card = ig_build_box(ctx, &(ig_box_t){
                .layout = {
                    .dir           = IG_DIR_COL,
                    .w             = ig_pct(100.0f),
                    .h             = has_explicit_h ? ig_grow(0.58f) : ig_rem(13.0f),
                    .min_h         = ig_rem(6.0f),
                    .clip_overflow = true,
                },
                .style = {
                    .bg_tok     = IG_TOK_SURFACE_BASE,
                    .border_tok = IG_TOK_BORDER_SUBTLE,
                    .border_w   = 1.0f,
                    .radius_rem = 0.45f,
                    .inner_rim  = 0.06f,
                },
            });
            if (!ig_node_is_null(ed_card)) {
                ig_builder_push(ctx, ed_card);
                (void)pg_mount_editor(ctx, st, ig_grow(1.0f), true);
                ig_builder_pop(ctx);
            }

            ig_builder_pop(ctx);
        }

        /* Optional caller custom frame callback (default local clock is already attached to canvas) */
        if (spec && spec->on_frame) {
            (void)ig_on_frame(ctx, st->animate_sig, spec->on_frame, spec->on_frame_ud);
        }
    }

    return pg_finish_build(ctx, st, pushed_parent);
}
