#include <igniteui/igniteui.h>
#ifndef IGNITE_UI_VERSION_TAG
#define IGNITE_UI_VERSION_TAG "v" IGNITE_UI_VERSION_STRING
#endif

/* Freestanding wasm32 core smoke test exported entrypoints */

static iui_ctx_t *g_ctx = NULL;
static iui_win_t  g_win = { 0u };
static iui_sig_t  g_cnt = { 0u };

__attribute__((export_name("iui_wasm_core_init")))
uint32_t iui_wasm_core_init(float w, float h) {
    g_ctx = iui_ctx_create();
    if (!g_ctx) return 0u;
    g_win = iui_win_create(g_ctx, "WASM Core", w, h, 1.0f);
    g_cnt = iui_sig_i32(g_ctx, 1);

    IUI_MOUNT(g_ctx, iui_win_root(g_ctx, g_win)) {
        IUI_CARD(&(iui_card_t){ .title = "Ignite UI " IGNITE_UI_VERSION_TAG, .badge = "WASM32" }) {
            IUI_TEXT("Pure ISO C11 DOD Retained Core", &(iui_text_t){ .role = IUI_TYPE_BODY });
        }
    }
    iui_layout_solve(g_ctx, g_win);
    return iui_node_alive_count(g_ctx);
}

__attribute__((export_name("iui_wasm_core_step")))
uint32_t iui_wasm_core_step(float dt_sec) {
    if (!g_ctx) return 0u;
    iui_anim_tick(g_ctx, dt_sec);
    iui_sig_set_i32(g_ctx, g_cnt, iui_sig_get_i32(g_ctx, g_cnt) + 1);
    iui_layout_solve(g_ctx, g_win);
    return (uint32_t)iui_sig_get_i32(g_ctx, g_cnt);
}
