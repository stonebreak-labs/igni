#include <igni/igni.h>
#include <igni/core/ig_version.h>
#include <igni/backends/wasm/ig_wasm.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ig_wasm_imports.h"
#include "ig_wasm_a11y.h"
#include "ig_wasm_text.h"
#include "ig_wasm_render.h"
#include "ig_wasm_exports.h"

/* ==================== Routing, Frame Stepping & Buffer Exports ==================== */

__attribute__((export_name("ig_wasm_on_hash_change")))
void ig_wasm_on_hash_change(const char *ptr, uint32_t len) {
    g_last_resize_ms  = 0.0; /* route navigation syncs ARIA immediately */
    g_last_scroll_ms  = 0.0;
    g_a11y_force_sync = true;
    g_force_redraw    = true;
    uint32_t n = len < (uint32_t)(sizeof(g_current_hash) - 1u)
               ? len : (uint32_t)(sizeof(g_current_hash) - 1u);
    if (ptr && n > 0u) {
        memcpy(g_current_hash, ptr, n);
        g_current_hash[n] = '\0';
    } else {
        g_current_hash[0] = '#';
        g_current_hash[1] = '/';
        g_current_hash[2] = '\0';
    }
    if (g_ctx && g_app_desc.on_hash_change) {
        g_app_desc.on_hash_change(g_ctx, g_current_hash, g_app_desc.ud);
    } else if (g_ig_router_hooks_registered && g_ctx) {
        ig_ctx_router_dispatch_external(g_ctx, g_current_hash);
    }
}

__attribute__((export_name("ig_wasm_on_chunk_ready")))
void ig_wasm_on_chunk_ready(const char *chunk_ptr, uint32_t chunk_len, uint32_t entry_fn_idx) {
    if ((!g_ig_router_hooks_registered && !g_aux_chunk_registered) ||
        !g_ctx || !chunk_ptr || chunk_len == 0u || entry_fn_idx == 0u) return;
    char name[96];
    uint32_t n = chunk_len < (uint32_t)(sizeof(name) - 1u)
               ? chunk_len : (uint32_t)(sizeof(name) - 1u);
    memcpy(name, chunk_ptr, n);
    name[n] = '\0';
    g_last_resize_ms  = 0.0;
    g_last_scroll_ms  = 0.0;
    g_a11y_force_sync = true;
    g_force_redraw    = true;
    if (g_aux_chunk_registered && g_aux_chunk_cb && strcmp(name, g_aux_chunk_name) == 0) {
        ig_wasm_aux_chunk_fn cb = g_aux_chunk_cb;
        void *ud = g_aux_chunk_ud;
        g_aux_chunk_cb = NULL;
        g_aux_chunk_ud = NULL;
        g_aux_chunk_name[0] = '\0';
        cb(g_ctx, (uintptr_t)entry_fn_idx, ud);
        return;
    }
    if (g_ig_router_hooks_registered) {
        ig_ctx_router_dispatch_chunk_ready(g_ctx, name, (ig_mount_fn)(uintptr_t)entry_fn_idx);
    }
}

__attribute__((export_name("ig_wasm_router_chunk_at")))
uint32_t ig_wasm_router_chunk_at(uint32_t idx, uint32_t out_ptr, uint32_t out_cap) {
    if (!g_ig_router_hooks_registered || !g_ctx) return 0u;
    const char *chunk = ig_ctx_router_chunk_at(g_ctx, idx);
    if (!chunk || !chunk[0]) return 0u;
    size_t len = strlen(chunk);
    if (out_ptr != 0u && out_cap > 0u) {
        char *dst = (char *)(uintptr_t)out_ptr;
        size_t copy_n = len < (size_t)out_cap ? len : (size_t)out_cap;
        memcpy(dst, chunk, copy_n);
        if (copy_n < (size_t)out_cap) dst[copy_n] = '\0';
        return (uint32_t)copy_n;
    }
    return (uint32_t)len;
}

__attribute__((export_name("ig_wasm_on_chunk_error")))
void ig_wasm_on_chunk_error(const char *chunk_ptr, uint32_t chunk_len,
                            const char *err_ptr, uint32_t err_len) {
    if (!g_ig_router_hooks_registered || !g_ctx || !chunk_ptr || chunk_len == 0u) return;
    char name[96];
    uint32_t n = chunk_len < (uint32_t)(sizeof(name) - 1u)
               ? chunk_len : (uint32_t)(sizeof(name) - 1u);
    memcpy(name, chunk_ptr, n);
    name[n] = '\0';
    char msg[256];
    uint32_t en = (err_ptr && err_len > 0u)
                ? (err_len < (uint32_t)(sizeof(msg) - 1u) ? err_len : (uint32_t)(sizeof(msg) - 1u))
                : 0u;
    if (en > 0u) memcpy(msg, err_ptr, en);
    msg[en] = '\0';
    g_force_redraw = true;
    ig_ctx_router_dispatch_chunk_error(g_ctx, name, msg);
}

__attribute__((export_name("ig_wasm_step_frame")))
int ig_wasm_step_frame(double now_ms) {
    if (!g_ctx) {
        g_frame_dirty = false;
        return 0;
    }
    float dt = (float)((now_ms - g_last_ms) * 0.001);
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;
    g_last_ms = now_ms;

    (void)ig_async_drain(g_ctx);
    (void)ig_timers_tick(g_ctx, (uint64_t)now_ms);
    uint32_t nonscroll_before = ig_anim_active_count(g_ctx);
    bool anim = ig_anim_tick(g_ctx, dt);
    uint32_t nonscroll_after  = ig_anim_active_count(g_ctx);
    bool nonscroll_active     = (nonscroll_after > 0u);
    bool scroll_anim_active   = anim && !nonscroll_active;
    bool nonscroll_finished   = (g_prev_nonscroll_anim || nonscroll_before > 0u) && !nonscroll_active;
    bool scroll_anim_finished = g_prev_scroll_anim && !scroll_anim_active;
    g_prev_nonscroll_anim     = nonscroll_active;
    g_prev_scroll_anim        = scroll_anim_active;

    if (nonscroll_finished) {
        g_a11y_urgent_dirty = true;
        g_a11y_force_sync   = true;
    } else if (nonscroll_active &&
               (g_a11y_last_sync_ms <= 0.0 || (now_ms - g_a11y_last_sync_ms) >= 150.0)) {
        g_a11y_urgent_dirty = true;
    }
    if (scroll_anim_active) {
        g_a11y_scroll_dirty = true;
        g_last_scroll_ms    = now_ms;
    } else if (scroll_anim_finished) {
        g_a11y_scroll_dirty = true;
        if (g_last_scroll_ms <= 0.0) g_last_scroll_ms = now_ms;
    }
    if (g_ig_frame_subs_registered && ig_ctx_has_active_frame_cbs(g_ctx)) {
        ig_ctx_tick_frames(g_ctx, now_ms);
    }
    bool tick_more = g_app_desc.on_tick ? g_app_desc.on_tick(g_ctx, dt, g_app_desc.ud) : false;

    if (g_ig_image_hooks_registered && g_ig_image_drain_fn && ig_ctx_has_images(g_ctx)) {
        if (g_ig_image_drain_fn(g_ctx, wasm_sync_image_cb, NULL) > 0u) {
            g_force_redraw = true;
        }
    }

    ig_frame_begin(g_ctx);
    bool any_layout = false;
    bool any_compiled = false;
    bool force = g_force_redraw;
    g_force_redraw = false;
    uint32_t win_mask = 0u;
    for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
        if (!g_wins[i].active) continue;
        win_mask |= (1u << i);
        if (ig_layout_solve(g_ctx, g_wins[i].handle)) any_layout = true;
        if (ig_render_plan_compile(g_ctx, g_wins[i].handle, &g_wins[i].plan, force)) {
            any_compiled = true;
        }
    }
    ig_frame_end(g_ctx);

    {
        int cur_preset = (int)ig_theme_get_preset(g_ctx);
        if (cur_preset != g_last_synced_preset) {
            g_last_synced_preset = cur_preset;
            const ig_tokens_t *ctok = ig_ctx_tokens(g_ctx);
            ig_wasm_js_on_theme_change((uint32_t)cur_preset, (ctok && ctok->is_dark) ? 1u : 0u);
        }
    }

    /* Drain ALL pending A11y changes (no 64-item stall!) and sync hierarchical browser ARIA tree */
    bool any_struct_or_val = false;
    for (;;) {
        ig_a11y_change_t chgs[64];
        uint32_t nchg = ig_a11y_drain_changes(g_ctx, chgs, 64u);
        if (nchg == 0u) break;
        for (uint32_t i = 0u; i < nchg; i++) {
            if (chgs[i].kind != IG_A11Y_CHG_FOCUS) any_struct_or_val = true;
        }
    }
    uint32_t cur_focus = ig_focus_get(g_ctx).raw;
    uint32_t cur_kb    = ig_focus_is_keyboard_mode(g_ctx) ? 1u : 0u;
    bool must_sync_now     = !g_a11y_synced_once || g_a11y_force_sync || (win_mask != g_a11y_last_wins);
    bool resize_burst      = (g_last_resize_ms > 0.0 && (now_ms - g_last_resize_ms) < 150.0);
    bool touch_scroll_hold = g_touch_win_active || scroll_anim_active;
    bool scroll_burst      = touch_scroll_hold ||
                             (g_last_scroll_ms > 0.0 && (now_ms - g_last_scroll_ms) < WASM_A11Y_SCROLL_SETTLE_MS);
    /* Rate-limit layout-only ARIA DOM rebuilds during rapid hover/inspector/animation sweeps (~6 Hz max),
     * hold full ARIA DOM reconciliation while a finger is actively touching or scroll momentum is running,
     * and defer scroll-only ARIA DOM reconciliations until ~180 ms after scrolling settles,
     * while keeping initial/force/popup syncs and focus updates immediate. */
    bool layout_throttled = (!any_struct_or_val && g_a11y_last_sync_ms > 0.0 &&
                             (now_ms - g_a11y_last_sync_ms) < 150.0);
    if (any_layout || any_struct_or_val) {
        g_a11y_urgent_dirty = true;
    }
    bool urgent_ready = g_a11y_urgent_dirty && !resize_burst && !layout_throttled && !touch_scroll_hold;
    bool scroll_ready = g_a11y_scroll_dirty && !resize_burst && !scroll_burst;
    if (must_sync_now || urgent_ready || scroll_ready) {
        wasm_sync_a11y_tree(cur_focus);
        g_a11y_synced_once  = true;
        g_a11y_urgent_dirty = false;
        g_a11y_scroll_dirty = false;
        g_a11y_force_sync   = false;
        g_a11y_last_sync_ms = now_ms;
        g_a11y_last_wins    = win_mask;
        g_a11y_last_focus   = cur_focus;
        g_a11y_last_kb      = cur_kb;
        if (!resize_burst) g_last_resize_ms = 0.0;
        if (!scroll_burst) g_last_scroll_ms = 0.0;
    } else if (cur_focus != g_a11y_last_focus || cur_kb != g_a11y_last_kb) {
        ig_wasm_js_a11y_focus(cur_focus, cur_kb);
        g_a11y_last_focus = cur_focus;
        g_a11y_last_kb    = cur_kb;
    }

    if (any_compiled || force || g_op_count == 0u) {
        g_quad_count       = 0u;
        g_vec_vtx_count    = 0u;
        g_vec_idx_count    = 0u;
        g_op_count         = 0u;
        g_shader_ubo_count = 0u;

        const ig_tokens_t *tok = ig_ctx_tokens(g_ctx);
        float phys_w = floorf(g_vp_w * g_dpi + 0.5f);
        float phys_h = floorf(g_vp_h * g_dpi + 0.5f);

        wasm_blur_dirty_t bd;
        memset(&bd, 0, sizeof(bd));

        /* Render primary window first, then secondary windows, then popups on top */
        for (int pass = 0; pass < 3; pass++) {
            for (uint32_t i = 0u; i < WASM_MAX_WINS; i++) {
                if (!g_wins[i].active) continue;
                bool is_prim = ig_win_eq(g_wins[i].handle, g_primary_win);
                if (pass == 0 && !is_prim) continue;
                if (pass == 1 && (is_prim || g_wins[i].is_popup)) continue;
                if (pass == 2 && (is_prim || !g_wins[i].is_popup)) continue;
                wasm_flatten_win(&g_wins[i], phys_w, phys_h, g_dpi, tok->is_dark, &bd);
            }
        }

        g_clear_rgba[0] = tok->surface_base.r;
        g_clear_rgba[1] = tok->surface_base.g;
        g_clear_rgba[2] = tok->surface_base.b;
        g_clear_rgba[3] = 1.0f;
        g_frame_dirty   = true;
    } else {
        g_frame_dirty   = false;
    }
    return (anim || tick_more || (g_ig_frame_subs_registered && ig_ctx_has_active_frame_cbs(g_ctx))) ? 1 : 0;
}

__attribute__((export_name("ig_wasm_next_timer_ms")))
double ig_wasm_next_timer_ms(void) {
    if (!g_ctx) return -1.0;
    uint64_t next = ig_timers_next_wake_ms(g_ctx);
    double out = (next == UINT64_MAX) ? -1.0 : (double)next;
    if (!g_touch_win_active) {
        if (g_a11y_urgent_dirty) {
            double urgent_wake = 0.0;
            if (g_last_resize_ms > 0.0) {
                double rw = g_last_resize_ms + 160.0;
                if (rw > urgent_wake) urgent_wake = rw;
            }
            if (g_a11y_last_sync_ms > 0.0) {
                double lw = g_a11y_last_sync_ms + 160.0;
                if (lw > urgent_wake) urgent_wake = lw;
            }
            if (urgent_wake <= 0.0) {
                urgent_wake = g_last_ms > 0.0 ? g_last_ms + 16.0 : 16.0;
            }
            if (out < 0.0 || urgent_wake < out) out = urgent_wake;
        }
        if (g_a11y_scroll_dirty) {
            double wake_base = g_last_scroll_ms > 0.0 ? g_last_scroll_ms : g_last_ms;
            double scroll_wake = wake_base + WASM_A11Y_SCROLL_SETTLE_MS + 5.0;
            if (g_last_resize_ms > 0.0 && (g_last_resize_ms + 160.0) > scroll_wake) {
                scroll_wake = g_last_resize_ms + 160.0;
            }
            if (out < 0.0 || scroll_wake < out) out = scroll_wake;
        }
    }
    return out;
}

__attribute__((export_name("ig_wasm_wants_frame")))
int ig_wasm_wants_frame(void) {
    return (g_ig_frame_subs_registered && g_ctx && ig_ctx_has_active_frame_cbs(g_ctx)) ? 1 : 0;
}

__attribute__((export_name("ig_wasm_frame_dirty")))
int ig_wasm_frame_dirty(void) {
    return g_frame_dirty ? 1 : 0;
}

__attribute__((export_name("ig_wasm_tick")))
void ig_wasm_tick(double now_ms) {
    if (g_ig_frame_subs_registered && g_ctx && ig_ctx_has_active_frame_cbs(g_ctx)) {
        ig_ctx_tick_frames(g_ctx, now_ms);
    }
}

__attribute__((export_name("ig_wasm_report_frame_ms")))
void ig_wasm_report_frame_ms(float frame_ms) {
    if (g_ig_drs_registered && g_ctx) ig_ctx_report_frame_ms(g_ctx, frame_ms);
}

__attribute__((export_name("ig_wasm_shader_render_scale")))
float ig_wasm_shader_render_scale(void) {
    return (g_ig_shader_hooks_registered && g_ctx) ? ig_shader_render_scale(g_ctx) : 1.0f;
}

__attribute__((export_name("ig_wasm_drs_can_step_down")))
int ig_wasm_drs_can_step_down(void) {
    return (g_ig_drs_registered && g_ctx && ig_shader_dynamic_scale_can_step_down(g_ctx)) ? 1 : 0;
}

__attribute__((export_name("ig_wasm_shader_ubo_ptr")))
const float *ig_wasm_shader_ubo_ptr(void) { return g_shader_ubos; }

__attribute__((export_name("ig_wasm_shader_ubo_count")))
uint32_t ig_wasm_shader_ubo_count(void) { return g_shader_ubo_count; }

__attribute__((export_name("ig_wasm_shader_ver")))
uint32_t ig_wasm_shader_ver(uint32_t shader_id) {
    if (!g_ig_shader_hooks_registered || !g_ctx || shader_id == 0u) return 0u;
    ig_shader_t sh = { shader_id };
    return ig_shader_get_version(g_ctx, sh);
}

__attribute__((export_name("ig_wasm_shader_wgsl_ptr")))
const char *ig_wasm_shader_wgsl_ptr(uint32_t shader_id) {
    if (!g_ig_shader_hooks_registered || !g_ctx || shader_id == 0u) return NULL;
    ig_shader_t sh = { shader_id };
    const ig_shader_desc_t *d = ig_shader_get_desc(g_ctx, sh);
    return (d && d->wgsl_src) ? d->wgsl_src : NULL;
}

__attribute__((export_name("ig_wasm_shader_wgsl_len")))
uint32_t ig_wasm_shader_wgsl_len(uint32_t shader_id) {
    const char *s = ig_wasm_shader_wgsl_ptr(shader_id);
    return s ? (uint32_t)strlen(s) : 0u;
}

__attribute__((export_name("ig_wasm_shader_glsl_ptr")))
const char *ig_wasm_shader_glsl_ptr(uint32_t shader_id) {
    if (!g_ig_shader_hooks_registered || !g_ctx || shader_id == 0u) return NULL;
    ig_shader_t sh = { shader_id };
    const ig_shader_desc_t *d = ig_shader_get_desc(g_ctx, sh);
    return (d && d->glsl_es300_src) ? d->glsl_es300_src : NULL;
}

__attribute__((export_name("ig_wasm_shader_glsl_len")))
uint32_t ig_wasm_shader_glsl_len(uint32_t shader_id) {
    const char *s = ig_wasm_shader_glsl_ptr(shader_id);
    return s ? (uint32_t)strlen(s) : 0u;
}

__attribute__((export_name("ig_wasm_quads_ptr")))       const void *ig_wasm_quads_ptr(void)       { return g_quads; }
__attribute__((export_name("ig_wasm_quads_count")))     uint32_t    ig_wasm_quads_count(void)     { return g_quad_count; }
__attribute__((export_name("ig_wasm_vec_verts_ptr")))   const void *ig_wasm_vec_verts_ptr(void)   { return g_vec_verts; }
__attribute__((export_name("ig_wasm_vec_verts_count"))) uint32_t    ig_wasm_vec_verts_count(void) { return g_vec_vtx_count; }
__attribute__((export_name("ig_wasm_vec_idx_ptr")))     const void *ig_wasm_vec_idx_ptr(void)     { return g_vec_indices; }
__attribute__((export_name("ig_wasm_vec_idx_count")))   uint32_t    ig_wasm_vec_idx_count(void)   { return g_vec_idx_count; }
__attribute__((export_name("ig_wasm_ops_ptr")))         const void *ig_wasm_ops_ptr(void)         { return g_ops; }
__attribute__((export_name("ig_wasm_ops_count")))       uint32_t    ig_wasm_ops_count(void)       { return g_op_count; }
__attribute__((export_name("ig_wasm_clear_rgba_ptr")))  const float *ig_wasm_clear_rgba_ptr(void) { return g_clear_rgba; }
__attribute__((export_name("ig_wasm_scratch_ptr")))     char       *ig_wasm_scratch_ptr(void)     { return g_scratch; }
__attribute__((export_name("ig_wasm_cursor")))          uint32_t    ig_wasm_cursor(void) {
    if (!g_ctx) return (uint32_t)IG_CURSOR_DEFAULT;
    return (uint32_t)ig_effective_cursor(g_ctx);
}
__attribute__((export_name("ig_wasm_heap_used")))       uint32_t    ig_wasm_heap_used(void)       { return (uint32_t)ig_wasm_heap_used_bytes(); }
__attribute__((export_name("ig_wasm_heap_high_water"))) uint32_t    ig_wasm_heap_high_water(void) { return (uint32_t)ig_wasm_heap_high_water_bytes(); }
__attribute__((export_name("ig_wasm_heap_cap")))        uint32_t    ig_wasm_heap_cap(void)        { return (uint32_t)ig_wasm_heap_cap_bytes(); }
__attribute__((export_name("ig_wasm_heap_oom_count")))  uint32_t    ig_wasm_heap_oom_count(void)  { return ig_wasm_heap_oom_count_raw(); }
__attribute__((export_name("ig_wasm_text_cache_hits"))) uint32_t    ig_wasm_text_cache_hits(void) { return g_wcache_hits; }
__attribute__((export_name("ig_wasm_text_cache_misses"))) uint32_t  ig_wasm_text_cache_misses(void) { return g_wcache_misses; }
__attribute__((export_name("ig_wasm_version")))         const char *ig_wasm_version(void)         { return IGNI_VERSION_STRING; }
