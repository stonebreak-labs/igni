#include <igni/igni.h>
#ifndef IGNI_VERSION_TAG
#define IGNI_VERSION_TAG "v" IGNI_VERSION_STRING
#endif

/* Freestanding wasm32 core smoke test exported entrypoints */

static ig_ctx_t *g_ctx = NULL;
static ig_win_t  g_win = { 0u };
static ig_sig_t  g_cnt = { 0u };

__attribute__((export_name("ig_wasm_core_init")))
uint32_t ig_wasm_core_init(float w, float h) {
    g_ctx = ig_ctx_create();
    if (!g_ctx) return 0u;
    g_win = ig_win_create(g_ctx, "WASM Core", w, h, 1.0f);
    g_cnt = ig_sig_i32(g_ctx, 1);

    IG_MOUNT(g_ctx, ig_win_root(g_ctx, g_win)) {
        IG_CARD(&(ig_card_t){ .title = "Igni " IGNI_VERSION_TAG, .badge = "WASM32" }) {
            IG_TEXT("Pure ISO C11 DOD Retained Core", &(ig_text_t){ .role = IG_TYPE_BODY });
        }
    }
    ig_layout_solve(g_ctx, g_win);
    return ig_node_alive_count(g_ctx);
}

__attribute__((export_name("ig_wasm_core_step")))
uint32_t ig_wasm_core_step(float dt_sec) {
    if (!g_ctx) return 0u;
    ig_anim_tick(g_ctx, dt_sec);
    ig_sig_set_i32(g_ctx, g_cnt, ig_sig_get_i32(g_ctx, g_cnt) + 1);
    ig_layout_solve(g_ctx, g_win);
    return (uint32_t)ig_sig_get_i32(g_ctx, g_cnt);
}
