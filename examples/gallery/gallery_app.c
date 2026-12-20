#include "gallery_app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum {
    GAL_SEC_OVERVIEW = 0,
    GAL_SEC_CONTROLS = 1,
    GAL_SEC_DATA     = 2,
    GAL_SEC_LAYOUT   = 3,
    GAL_SEC_OVERLAYS = 4,
    GAL_SEC_DOCS     = 5,
    GAL_SEC_COUNT    = 6,
};

enum {
    CMD_THEME_TOGGLE = 1,
    CMD_FONT_12      = 2,
    CMD_FONT_14      = 3,
    CMD_FONT_16      = 4,
    CMD_FONT_20      = 5,
    CMD_OPEN_MODAL   = 6,
    CMD_OPEN_DRAWER  = 7,
    CMD_INSPECTOR    = 8,
    CMD_SEC_BASE     = 100,
    CMD_CTX_DUPLICATE = 201,
    CMD_CTX_PIN       = 202,
    CMD_CTX_EXPORT_PNG = 203,
    CMD_CTX_EXPORT_JSON = 204,
    CMD_CTX_RESET     = 205,
};

#define GAL_DND_TASK_KIND 0x5441534Bu

typedef struct {
    int             active_sec;
    float           sidebar_ratio;
    float           inner_split_ratio;
    int             font_choice;

    /* Controls tab state */
    bool            chk_a11y;
    bool            chk_gpu;
    bool            sw_calm;
    bool            sw_telemetry;
    int             radio_backend;
    int             select_gpu;
    float           slider_blur;
    float           slider_gain;
    iui_textfield_t tf_search;
    iui_textarea_t  ta_code;

    /* Data & Tree tab state */
    iui_tree_node_t tree_nodes[16];
    uint32_t        tree_count;
    int32_t         tree_sel;
    int32_t         vlist_sel;
    int             table_sel;
    float           spark_samples[48];
    uint32_t        frame_tick;

    /* Drag-and-Drop tasks & Context Menu */
    char            tasks[5][48];
    int             task_count;
    int             ctx_target;

    /* Overlays tab state */
    bool            modal_open;
    bool            drawer_open;
    bool            popover_open;
    float           pop_x, pop_y;
    bool            acc_open[3];
    int             crumb_depth;
} gallery_state_t;

static gallery_state_t g_gal;

static const char *const k_sec_names[GAL_SEC_COUNT] = {
    "Overview", "Controls", "Data & Tree", "Splits & DnD", "Overlays", "Docs"
};

static const char *const k_sec_short[GAL_SEC_COUNT] = {
    "Home", "UI", "Data", "DnD", "Pop", "Docs"
};

static void gal_init_tree(gallery_state_t *s) {
    static const iui_tree_node_t k_nodes[] = {
        { 1, -1, 0, true,  true,  NULL, "ignite-ui",             "repo" },
        { 2,  0, 1, true,  true,  NULL, "include/igniteui",      "hdr"  },
        { 3,  1, 2, false, false, NULL, "igniteui.h",            "API"  },
        { 4,  1, 2, false, false, NULL, "core/iui_app.h",        "app"  },
        { 5,  1, 2, false, false, NULL, "core/iui_layer3.h",     "L3"   },
        { 6,  0, 1, true,  true,  NULL, "src/core",              "C11"  },
        { 7,  5, 2, false, false, NULL, "iui_state.c",           "DOD"  },
        { 8,  5, 2, false, false, NULL, "iui_layer3.c",          "L3"   },
        { 9,  5, 2, false, false, NULL, "iui_audit.c",           "WCAG" },
        { 10, 0, 1, true,  false, NULL, "src/backends",          "GPU"  },
        { 11, 9, 2, false, false, NULL, "wayland/iui_wayland.c", "WL"   },
        { 12, 9, 2, false, false, NULL, "vulkan/iui_vk.c",       "VK"   },
        { 13, 9, 2, false, false, NULL, "wasm/iui_wasm.c",       "WASM" },
        { 14, 0, 1, false, false, NULL, "DESIGN-SYSTEM.md",      "spec" },
    };
    s->tree_count = (uint32_t)(sizeof(k_nodes) / sizeof(k_nodes[0]));
    memcpy(s->tree_nodes, k_nodes, sizeof(k_nodes));
    s->tree_sel = 3;
}

static void gal_on_init(iui_app_t *app) {
    gallery_state_t *s = &g_gal;
    memset(s, 0, sizeof(*s));
    s->active_sec = GAL_SEC_OVERVIEW;
    s->sidebar_ratio = 0.25f;
    s->inner_split_ratio = 0.50f;
    s->font_choice = 1;
    s->chk_a11y = true;
    s->chk_gpu = true;
    s->sw_telemetry = true;
    s->radio_backend = 0;
    s->select_gpu = 0;
    s->slider_blur = 0.68f;
    s->slider_gain = 0.25f;
    s->vlist_sel = 42;
    s->table_sel = 0;
    s->acc_open[0] = true;
    s->crumb_depth = 4;

    iui_textfield_init(&s->tf_search, "Filter components or type anything...");
    iui_textarea_init(&s->ta_code, "Write pure C11 UI code here...");
    iui_textarea_set_text(&s->ta_code,
        "/* 30-line cross-platform Ignite UI app */\n"
        "IUI_CARD(ctx, CLAY_ID(\"Hero\"), &(iui_card_opts_t){ .title = \"IGNITE\" }) {\n"
        "    iui_w_switch(ctx, CLAY_ID(\"Sw\"), \"Spring Physics\", &on, NULL);\n"
        "}");

    gal_init_tree(s);
    for (int i = 0; i < 48; i++) {
        s->spark_samples[i] = 5.2f + 1.8f * sinf((float)i * 0.34f) + 0.6f * cosf((float)i * 0.71f);
    }

    s->task_count = 5;
    snprintf(s->tasks[0], sizeof(s->tasks[0]), "1. Split standalone ignite-ui");
    snprintf(s->tasks[1], sizeof(s->tasks[1]), "2. Build Layer 3 GPUI widgets");
    snprintf(s->tasks[2], sizeof(s->tasks[2]), "3. Ship .so Hot-Reload Workbench");
    snprintf(s->tasks[3], sizeof(s->tasks[3]), "4. Build WebGPU / WebGL2 WASM");
    snprintf(s->tasks[4], sizeof(s->tasks[4]), "5. Launch Steam Island on v0.3");

    iui_palette_clear_cmds(&app->palette);
    iui_palette_add_cmd(&app->palette, CMD_THEME_TOGGLE, "Theme", "Toggle Dark / Light Theme", "Ctrl+T", false);
    iui_palette_add_cmd(&app->palette, CMD_FONT_12, "Scale", "Font Size: 12 px (Compact)", "", false);
    iui_palette_add_cmd(&app->palette, CMD_FONT_14, "Scale", "Font Size: 14 px (Default)", "", false);
    iui_palette_add_cmd(&app->palette, CMD_FONT_16, "Scale", "Font Size: 16 px (Comfort)", "", false);
    iui_palette_add_cmd(&app->palette, CMD_FONT_20, "Scale", "Font Size: 20 px (WCAG 1.4.4)", "", false);
    iui_palette_add_cmd(&app->palette, CMD_OPEN_MODAL, "Overlay", "Open Focus-Trapped Modal", "", false);
    iui_palette_add_cmd(&app->palette, CMD_OPEN_DRAWER, "Overlay", "Open Side Drawer", "", false);
    iui_palette_add_cmd(&app->palette, CMD_INSPECTOR, "DevTools", "Toggle Element Inspector", "Ctrl+Shift+I", false);
    for (int i = 0; i < GAL_SEC_COUNT; i++) {
        char lbl[64];
        snprintf(lbl, sizeof(lbl), "Go to %s", k_sec_names[i]);
        iui_palette_add_cmd(&app->palette, (uint32_t)(CMD_SEC_BASE + i), "Navigate", lbl, "", false);
    }
}

static void gal_on_palette_cmd(iui_app_t *app, uint32_t cmd) {
    gallery_state_t *s = &g_gal;
    if (cmd == CMD_THEME_TOGGLE) {
        iui_app_set_dark(app, !app->theme.is_dark);
        iui_app_toast(app, app->theme.is_dark ? "Switched to Dark theme" : "Switched to Light theme", 1500.0);
    } else if (cmd == CMD_FONT_12) { s->font_choice = 0; iui_app_set_font_size(app, 12); }
    else if (cmd == CMD_FONT_14)   { s->font_choice = 1; iui_app_set_font_size(app, 14); }
    else if (cmd == CMD_FONT_16)   { s->font_choice = 2; iui_app_set_font_size(app, 16); }
    else if (cmd == CMD_FONT_20)   { s->font_choice = 3; iui_app_set_font_size(app, 20); }
    else if (cmd == CMD_OPEN_MODAL)  { s->active_sec = GAL_SEC_OVERLAYS; s->modal_open = true; }
    else if (cmd == CMD_OPEN_DRAWER) { s->active_sec = GAL_SEC_OVERLAYS; s->drawer_open = true; }
    else if (cmd == CMD_INSPECTOR) {
        app->ui.inspector.enabled = !app->ui.inspector.enabled;
        iui_app_toast(app, app->ui.inspector.enabled ? "Element Inspector ON" : "Element Inspector OFF", 1400.0);
    } else if (cmd >= CMD_SEC_BASE && cmd < CMD_SEC_BASE + GAL_SEC_COUNT) {
        s->active_sec = (int)(cmd - CMD_SEC_BASE);
    }
}

static const iui_menu_item_t k_export_sub[] = {
    { .cmd_id = CMD_CTX_EXPORT_PNG,  .label = "Export PNG Snapshot" },
    { .cmd_id = CMD_CTX_EXPORT_JSON, .label = "Export Audit JSON" },
};

static const iui_menu_item_t k_ctx_menu[] = {
    { .cmd_id = CMD_CTX_PIN,       .label = "Move to Top",    .shortcut = "Home" },
    { .cmd_id = CMD_CTX_DUPLICATE, .label = "Announce Item",  .shortcut = "Enter" },
    { .label = "Export", .submenu = k_export_sub, .submenu_count = 2 },
    { .separator = true },
    { .cmd_id = CMD_CTX_RESET,     .label = "Reset Order",    .tone = IUI_TONE_DANGER },
};

static const iui_select_option_t k_gpu_opts[] = {
    { .label = "Auto Topology", .sublabel = "iGPU desktop + dGPU gaming" },
    { .label = "Vulkan SDF",    .sublabel = "Native 144Hz Wayland" },
    { .label = "WebGPU",        .sublabel = "WGSL browser pipeline" },
    { .label = "WebGL2",        .sublabel = "Universal GLSL ES 3.00" },
};

static bool gal_on_key(iui_app_t *app, const iui_key_event_t *ev) {
    gallery_state_t *s = &g_gal;
    double now = app->last_frame_ms > 0.0 ? app->last_frame_ms : iui_now_ms();
    const iui_clipboard_ops_t *clip = app->clip.set_text ? &app->clip : NULL;

    if (app->ui.menu.open) {
        uint32_t cid = 0u;
        if (iui_context_menu_handle_key(&app->ui, ev, k_ctx_menu, 5u, &cid)) {
            if (cid != 0u) iui_app_toast(app, "Context menu command executed", 1500.0);
            return true;
        }
    }
    if (app->ui.open_popup_id != 0u) {
        int committed = -1;
        if (iui_select_handle_key(&app->ui, &app->focus, ev, 4u, &committed)) {
            if (committed >= 0) s->select_gpu = committed;
            return true;
        }
    }
    if (s->tf_search.focused && iui_textfield_handle_key(&s->tf_search, ev, clip, now)) {
        return true;
    }
    if (s->ta_code.focused && iui_textarea_handle_key(&s->ta_code, ev, clip, now)) {
        return true;
    }
    if ((ev->mods & IUI_MOD_CTRL) && ev->key == IUI_KEY_T && !ev->is_repeat) {
        gal_on_palette_cmd(app, CMD_THEME_TOGGLE);
        return true;
    }
    if (ev->key == IUI_KEY_ESC) {
        if (s->modal_open) { s->modal_open = false; return true; }
        if (s->drawer_open) { s->drawer_open = false; return true; }
        if (s->popover_open) { s->popover_open = false; return true; }
    }
    return false;
}

static void render_overview(iui_app_t *app, iui_ctx_t *ctx, float col_w) {
    gallery_state_t *s = &g_gal;
    const iui_tokens_t *tok = ctx->tok;
    const iui_theme_t *th = ctx->theme;
    float inner_w = fmaxf(iui_rem(tok, 10.0f), col_w - tok->space_lg * 2.0f);

    IUI_CARD(ctx, CLAY_ID("OvHero"), &(iui_card_opts_t){
        .variant = IUI_CARD_TINTED, .tone = IUI_TONE_ACCENT,
        .title = "IGNITE UI v0.3", .badge = "Pure C11 + SDF", .badge_tone = IUI_TONE_ACCENT,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        CLAY_TEXT(iui_str("Cross-platform immediate+retained C11 UI framework targeting 144Hz native Wayland+Vulkan and freestanding WebAssembly (WebGPU + WebGL2 fallback) with WCAG 2.2 AA+ enforcement."),
                  CLAY_TEXT_CONFIG({
                      .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_body,
                      .textColor = iui_clay_color(tok->fg_primary),
                      .wrapMode = CLAY_TEXT_WRAP_WORDS,
                  }));

        static const char *const chips[4] = { "Zero Heap Churn", "WCAG 2.2 AA+", "144Hz Springs", "WASM + Vulkan" };
        iui_chip_item_t citems[4];
        for (int i = 0; i < 4; i++) {
            citems[i] = (iui_chip_item_t){
                .label = chips[i],
                .variant = (i == 0) ? IUI_BTN_SOLID : IUI_BTN_SURFACE,
                .active = (i == 0),
            };
        }
        int clicked_chip = iui_w_chip_flow(ctx, 1000, citems, 4u, inner_w, inner_w, 4u);
        if (clicked_chip >= 0) {
            iui_app_toast(app, chips[clicked_chip], 1300.0);
        }
    }

    IUI_CARD(ctx, CLAY_ID("OvThemeCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_ELEVATED, .title = "LIVE DESIGN TOKENS",
        .badge = "200% Scale", .badge_tone = IUI_TONE_SUCCESS,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        const char *font_lbls[] = { "12px", "14px", "16px", "20px" };
        static const uint16_t font_vals[] = { 12, 14, 16, 20 };
        if (th->base_font_px <= 12u) s->font_choice = 0;
        else if (th->base_font_px <= 14u) s->font_choice = 1;
        else if (th->base_font_px <= 16u) s->font_choice = 2;
        else s->font_choice = 3;
        iui_segmented_opts_t fso = { .label = "Root rem size", .grow_equal = true, .tone = IUI_TONE_ACCENT };
        if (iui_w_segmented(ctx, CLAY_ID("OvFontSeg"), font_lbls, 4u, &s->font_choice, &fso)) {
            iui_app_set_font_size(app, font_vals[s->font_choice]);
        }

        const char *mode_lbls[] = { "Dark", "Light" };
        int theme_idx = th->is_dark ? 0 : 1;
        iui_segmented_opts_t tso = { .label = "Color scheme", .grow_equal = true, .tone = IUI_TONE_ACCENT };
        if (iui_w_segmented(ctx, CLAY_ID("OvThemeSeg"), mode_lbls, 2u, &theme_idx, &tso)) {
            iui_app_set_dark(app, theme_idx == 0);
        }

        iui_w_divider(ctx, CLAY_ID("OvDiv1"), false, IUI_TONE_DEFAULT);
        float c_pri = iui_wcag_contrast(tok->fg_primary, tok->surface_card);
        float c_acc = iui_wcag_contrast(tok->accent_fg, tok->surface_card);
        char b1[48], b2[48], b3[48];
        snprintf(b1, sizeof(b1), "%.1f : 1", c_pri);
        snprintf(b2, sizeof(b2), "%.1f : 1", c_acc);
        snprintf(b3, sizeof(b3), "%.0f px", tok->rem);
        float kv_w = fminf(iui_rem(tok, 9.0f), inner_w * 0.45f);
        iui_w_kv_row(ctx, CLAY_ID("KvPri"), "Primary Contrast", b1, IUI_TONE_SUCCESS, kv_w);
        iui_w_kv_row(ctx, CLAY_ID("KvAcc"), "Accent Contrast",  b2, IUI_TONE_ACCENT,  kv_w);
        iui_w_kv_row(ctx, CLAY_ID("KvRem"), "Active 1rem Unit", b3, IUI_TONE_DEFAULT, kv_w);
    }

    IUI_CARD(ctx, CLAY_ID("OvTones"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "BUTTON VARIANTS",
        .badge = "WCAG AA+", .badge_tone = IUI_TONE_DEFAULT,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        uint32_t cols = 2u;
        float cw = 0.0f;
        iui_grid_layout(tok, inner_w, 7.5f, tok->space_sm, 1u, 4u, &cols, &cw);
        static const iui_btn_variant_t vars[4] = { IUI_BTN_SOLID, IUI_BTN_TINTED, IUI_BTN_SURFACE, IUI_BTN_DANGER };
        static const char *const tnames[4] = { "Solid", "Tinted", "Surface", "Danger" };
        for (uint32_t r = 0; r < 4u; r += cols) {
            CLAY_AUTO_ID({
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                            .layoutDirection = CLAY_LEFT_TO_RIGHT, .childGap = (uint16_t)tok->space_sm },
            }) {
                for (uint32_t c = 0; c < cols && (r + c) < 4u; c++) {
                    uint32_t idx = r + c;
                    if (iui_w_button(ctx, CLAY_IDI("OvToneBtn", idx), NULL, iui_str(tnames[idx]),
                                     vars[idx], false, true, tnames[idx])) {
                        iui_app_toast(app, tnames[idx], 1100.0);
                    }
                }
            }
        }
    }
}

static void render_controls(iui_app_t *app, iui_ctx_t *ctx, float col_w) {
    gallery_state_t *s = &g_gal;
    const iui_tokens_t *tok = ctx->tok;

    IUI_CARD(ctx, CLAY_ID("CtlInputs"), &(iui_card_opts_t){
        .variant = IUI_CARD_ELEVATED, .title = "TEXT & SELECTION",
        .badge = "UTF-8 + Undo", .badge_tone = IUI_TONE_ACCENT,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        if (iui_w_textfield(ctx, CLAY_ID("CtlSearch"), &s->tf_search, true, NULL, "Search components")) {
            s->tf_search.focused = true;
            s->ta_code.focused = false;
        }

        iui_select_opts_t selo = {
            .label = "Graphics Pipeline", .placeholder = "Choose backend...",
            .win_w = app->in.width, .win_h = app->in.height, .grow_x = true,
        };
        if (iui_w_select(ctx, CLAY_ID("CtlSelect"), k_gpu_opts, 4u, &s->select_gpu, &selo)) {
            iui_app_toast(app, k_gpu_opts[s->select_gpu].label, 1400.0);
        }

        iui_textarea_opts_t tao = {
            .label = "Live C11 Snippet",
            .height_px = iui_rem(tok, 8.0f), .line_numbers = true,
        };
        iui_w_textarea(ctx, CLAY_ID("CtlTextArea"), &s->ta_code, &tao);
    }

    IUI_CARD(ctx, CLAY_ID("CtlToggles"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "LAYER 3 CONTROLS",
        .badge = "144Hz Springs", .badge_tone = IUI_TONE_SUCCESS,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        iui_check_opts_t co1 = { .sublabel = "Enforce >= 4.5:1 contrast & 24px targets", .grow_x = true };
        iui_w_checkbox(ctx, CLAY_ID("ChkA11y"), "WCAG 2.2 AA+ Guardrails", &s->chk_a11y, &co1);
        iui_check_opts_t co2 = { .sublabel = "Pin UI tools to integrated GPU (0 MiB dGPU)", .grow_x = true, .tone = IUI_TONE_SUCCESS };
        iui_w_checkbox(ctx, CLAY_ID("ChkGpu"), "Hybrid iGPU Pinning", &s->chk_gpu, &co2);

        iui_w_divider(ctx, CLAY_ID("CtlDiv1"), false, IUI_TONE_DEFAULT);
        iui_check_opts_t sw1 = { .sublabel = "Respect reduced-motion preference", .grow_x = true };
        if (iui_w_switch(ctx, CLAY_ID("SwCalm"), "Calm Motion", &s->sw_calm, &sw1)) {
            app->ui.calm_motion = s->sw_calm;
        }
        iui_check_opts_t sw2 = { .sublabel = "Animate live frametime sparkline", .grow_x = true, .tone = IUI_TONE_SUCCESS };
        iui_w_switch(ctx, CLAY_ID("SwTel"), "Live Telemetry Stream", &s->sw_telemetry, &sw2);

        iui_w_divider(ctx, CLAY_ID("CtlDiv2"), false, IUI_TONE_DEFAULT);
        const char *rad_lbls[] = { "Auto", "Vulkan", "WebGPU", "WebGL2" };
        iui_radio_opts_t ro = { .group_label = "Render Target", .horizontal = (iui_breakpoint(tok, col_w) >= IUI_BP_MD) };
        iui_w_radio_group(ctx, CLAY_ID("CtlRadio"), rad_lbls, 4u, &s->radio_backend, &ro);
    }

    IUI_CARD(ctx, CLAY_ID("CtlSliders"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "SLIDERS & PROGRESS",
        .badge = "Keyboard Ready", .badge_tone = IUI_TONE_DEFAULT,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        iui_slider_opts_t s1 = { .min = 0.0f, .max = 1.0f, .label = "Optical Glass Blur", .tone = IUI_TONE_ACCENT };
        iui_w_slider_h(ctx, CLAY_ID("SldBlur"), &s->slider_blur, &s1);
        iui_slider_opts_t s2 = { .min = 0.0f, .max = 1.0f, .label = "Specular Rim Intensity", .tone = IUI_TONE_SUCCESS };
        iui_w_slider_h(ctx, CLAY_ID("SldGain"), &s->slider_gain, &s2);
        iui_progress_opts_t po = { .label = "Shader Compilation Progress", .tone = IUI_TONE_ACCENT };
        iui_w_progress(ctx, CLAY_ID("CtlProg"), s->slider_blur, &po);
    }
}

static void render_data(iui_app_t *app, iui_ctx_t *ctx, float col_w) {
    gallery_state_t *s = &g_gal;
    const iui_tokens_t *tok = ctx->tok;
    const iui_theme_t *th = ctx->theme;
    float inner_w = fmaxf(iui_rem(tok, 10.0f), col_w - tok->space_lg * 2.0f);

    if (s->sw_telemetry && !app->ui.calm_motion) {
        s->frame_tick++;
        if ((s->frame_tick % 6u) == 0u) {
            memmove(&s->spark_samples[0], &s->spark_samples[1], sizeof(float) * 47u);
            s->spark_samples[47] = 5.4f + 1.6f * sinf((float)s->frame_tick * 0.09f);
        }
    }

    IUI_CARD(ctx, CLAY_ID("DataSparkCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_ELEVATED, .fixed_w_only = true, .width_px = col_w,
    }) {
        char val_txt[32];
        snprintf(val_txt, sizeof(val_txt), "%.2f ms", s->spark_samples[47]);
        iui_sparkline_opts_t spo = {
            .label = "FRAME TIME TELEMETRY",
            .value_text = val_txt,
            .tone = IUI_TONE_ACCENT,
            .height_px = iui_rem(tok, 4.2f),
        };
        iui_w_sparkline(ctx, CLAY_ID("DataSpark"), s->spark_samples, 48u, &spo);
    }

    IUI_CARD(ctx, CLAY_ID("DataTreeCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "COLLAPSIBLE TREE VIEW",
        .badge = "Left/Right", .badge_tone = IUI_TONE_ACCENT,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        iui_tree_opts_t to = {
            .avail_w = inner_w,
            .viewport_h = iui_rem(tok, 11.5f),
            .a11y_label = "Repository file tree",
        };
        if (iui_w_tree(ctx, CLAY_ID("DataTree"), s->tree_nodes, s->tree_count, &s->tree_sel, &to)) {
            if (s->tree_sel >= 0 && (uint32_t)s->tree_sel < s->tree_count) {
                iui_app_toast(app, s->tree_nodes[s->tree_sel].label, 1200.0);
            }
        }
    }

    IUI_CARD(ctx, CLAY_ID("DataVlistCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "10,000-ROW VIRTUALIZED LIST",
        .badge = "O(visible)", .badge_tone = IUI_TONE_SUCCESS,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        float vh = iui_rem(tok, 11.0f);
        float rh = tok->row_sm;
        Clay_ElementId vl_id = CLAY_ID("DataVlistScroll");
        iui_vlist_slice_t sl = iui_vlist_compute(vl_id, 10000u, rh, vh, 2u);
        uint16_t gut = (uint16_t)tok->gutter_sb;
        uint32_t prev_scroll = ctx->scroll_id;

        CLAY(vl_id, {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(vh) },
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                .padding = { 0, gut, 0, 0 },
            },
            .clip = { .vertical = true, .childOffset = Clay_GetScrollOffset() },
        }) {
            ctx->scroll_id = vl_id.id;
            iui_vlist_spacer(CLAY_ID("VlTop"), sl.top_pad_px);
            for (uint32_t i = sl.first_idx; i < sl.last_idx; i++) {
                char row_lbl[64], row_val[32];
                snprintf(row_lbl, sizeof(row_lbl), "Entity #%05u", i);
                snprintf(row_val, sizeof(row_val), "%.1f us", 1.2f + (float)(i % 9u) * 0.3f);
                bool active = (s->vlist_sel == (int32_t)i);
                Clay_ElementId rid = CLAY_IDI("VlRow", i);
                bool hov = Clay_PointerOver(rid);
                bool kact = ctx->focus && iui_focus_consume_activate(ctx->focus, rid.id);
                if ((hov && ctx->in && ctx->in->ptr_pressed) || kact) {
                    s->vlist_sel = (int32_t)i;
                    if (ctx->in) ctx->in->need_redraw = true;
                }
                if (hov && ctx->in) ctx->in->want_cursor = IUI_CURSOR_POINTER;
                iui_rgba_t bg = active ? tok->surface_tinted
                              : (hov ? tok->surface_hover : (iui_rgba_t){ 0, 0, 0, 0 }); /* iui-lint-ok: idle transparent */
                CLAY(rid, {
                    .layout = {
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(rh) },
                        .layoutDirection = CLAY_LEFT_TO_RIGHT,
                        .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, 0, 0 },
                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
                    },
                    .backgroundColor = iui_clay_color(bg),
                    .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
                }) {
                    CLAY_TEXT(iui_dup(ctx->arena, row_lbl),
                              IUI_TEXT_LINE(active ? IUI_FONT_SEMIBOLD : IUI_FONT_REGULAR,
                                            th->fs_small, active ? tok->accent_fg : tok->fg_primary));
                    CLAY_AUTO_ID({ .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {} /* iui-lint-ok: flex spacer */
                    CLAY_TEXT(iui_dup(ctx->arena, row_val),
                              IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_caption, tok->fg_tertiary));
                }
                if (ctx->focus) {
                    iui_focus_register(ctx->focus, rid.id, IUI_ROLE_LIST_ROW,
                                       vl_id.id, ctx->scope, tok->rad_sm, row_lbl);
                }
            }
            iui_vlist_spacer(CLAY_ID("VlBot"), sl.bot_pad_px);
        }
        ctx->scroll_id = prev_scroll;
    }

    IUI_CARD(ctx, CLAY_ID("DataTblCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "FRAMEWORK FOOTPRINT",
        .fixed_w_only = true, .width_px = col_w,
    }) {
        static const iui_table_col_t cols[3] = {
            { .header = "Framework", .width_frac = 0.42f },
            { .header = "Binary",    .width_frac = 0.29f, .align_right = true },
            { .header = "dGPU VRAM", .width_frac = 0.29f, .align_right = true },
        };
        static const char *const rows[3][3] = {
            { "Ignite UI (C11)", "~290 KiB",  "0 MiB"    },
            { "GPUI (Rust)",     "~35 MiB",   "~180 MiB" },
            { "Qt / QML",        "~120 MiB",  "~240 MiB" },
        };
        iui_w_table_header(ctx, CLAY_ID("BenchHdr"), cols, 3u);
        for (int i = 0; i < 3; i++) {
            if (iui_w_table_row(ctx, CLAY_IDI("BenchRow", (uint32_t)i), cols, rows[i], 3u,
                                inner_w, s->table_sel == i, (i & 1) != 0, rows[i][0])) {
                s->table_sel = i;
            }
        }
    }
}

static void render_layout_dnd(iui_app_t *app, iui_ctx_t *ctx, float col_w) {
    gallery_state_t *s = &g_gal;
    const iui_tokens_t *tok = ctx->tok;
    const iui_theme_t *th = ctx->theme;
    float inner_w = fmaxf(iui_rem(tok, 10.0f), col_w - tok->space_lg * 2.0f);

    IUI_CARD(ctx, CLAY_ID("SplitCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_ELEVATED, .title = "RESIZABLE SPLIT PANE",
        .badge = "Drag / Arrows", .badge_tone = IUI_TONE_ACCENT,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        float a_w = 0, b_w = 0, h_w = 0;
        iui_split_opts_t spo = {
            .vertical = false, .min_ratio = 0.25f, .max_ratio = 0.75f,
            .default_ratio = 0.50f, .avail_span = inner_w, .label = "Demo split pane divider",
        };
        iui_split_solve(ctx, CLAY_ID("DemoSplitHandle"), &s->inner_split_ratio, &spo, &a_w, &b_w, &h_w);

        CLAY_AUTO_ID({
            .layout = {
                .sizing = { CLAY_SIZING_FIXED(inner_w), CLAY_SIZING_FIXED(iui_rem(tok, 6.5f)) },
                .layoutDirection = CLAY_LEFT_TO_RIGHT,
            },
        }) {
            CLAY(CLAY_ID("SplitPaneA"), {
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(a_w), CLAY_SIZING_GROW(0) },
                    .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_sm },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = (uint16_t)tok->space_xs,
                },
                .backgroundColor = iui_clay_color(tok->surface_elevated),
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = iui_clay_color(tok->border_subtle) },
            }) {
                CLAY_TEXT(iui_fmt(ctx->arena, "Pane A (%d%%)", (int)roundf(s->inner_split_ratio * 100.0f)),
                          IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_small, tok->accent_fg));
                CLAY_TEXT(iui_str("Drag divider or use arrows."),
                          CLAY_TEXT_CONFIG({ .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_caption,
                                             .textColor = iui_clay_color(tok->fg_secondary),
                                             .wrapMode = CLAY_TEXT_WRAP_WORDS }));
            }
            iui_w_split_handle(ctx, CLAY_ID("DemoSplitHandle"), false, s->inner_split_ratio, "Demo split divider");
            CLAY(CLAY_ID("SplitPaneB"), {
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(b_w), CLAY_SIZING_GROW(0) },
                    .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_sm },
                    .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = (uint16_t)tok->space_xs,
                },
                .backgroundColor = iui_clay_color(tok->surface_elevated),
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
                .border = { .width = CLAY_BORDER_OUTSIDE(1), .color = iui_clay_color(tok->border_subtle) },
            }) {
                CLAY_TEXT(iui_fmt(ctx->arena, "Pane B (%d%%)", 100 - (int)roundf(s->inner_split_ratio * 100.0f)),
                          IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_small, tok->fg_primary));
                CLAY_TEXT(iui_str("Double-click to reset."),
                          CLAY_TEXT_CONFIG({ .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_caption,
                                             .textColor = iui_clay_color(tok->fg_secondary),
                                             .wrapMode = CLAY_TEXT_WRAP_WORDS }));
            }
        }
    }

    IUI_CARD(ctx, CLAY_ID("DndCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "DRAG & DROP + CONTEXT MENU",
        .badge = "Right-Click", .badge_tone = IUI_TONE_SUCCESS,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        for (int i = 0; i < s->task_count; i++) {
            Clay_ElementId tid = CLAY_IDI("TaskRow", (uint32_t)i);
            bool hov = Clay_PointerOver(tid);
            bool dragging_me = iui_dnd_source(&app->ui.dnd, ctx->in, tid.id, hov,
                                              GAL_DND_TASK_KIND, i, s->tasks[i]);
            bool drop_hov = false;
            int32_t from_idx = -1;
            if (iui_dnd_target(&app->ui.dnd, tid.id, hov, GAL_DND_TASK_KIND, &from_idx, &drop_hov)) {
                if (from_idx >= 0 && from_idx < s->task_count && from_idx != i) {
                    char moved[48];
                    memcpy(moved, s->tasks[from_idx], sizeof(moved));
                    if (from_idx < i) {
                        for (int k = from_idx; k < i; k++) memcpy(s->tasks[k], s->tasks[k + 1], sizeof(moved));
                    } else {
                        for (int k = from_idx; k > i; k--) memcpy(s->tasks[k], s->tasks[k - 1], sizeof(moved));
                    }
                    memcpy(s->tasks[i], moved, sizeof(moved));
                    iui_app_toast(app, "Reordered item via Drag & Drop", 1300.0);
                }
            }
            if (hov && ctx->in && ctx->in->ptr_right_pressed) {
                s->ctx_target = i;
                iui_menu_open(&app->ui.menu, CLAY_ID("TaskCtxMenu").id, ctx->in->ptr_x, ctx->in->ptr_y);
            }
            if (hov && ctx->in && !app->ui.dnd.dragging) ctx->in->want_cursor = IUI_CURSOR_GRAB;

            iui_rgba_t bg = dragging_me ? tok->surface_tinted
                          : (hov ? tok->surface_hover : tok->surface_elevated);
            iui_rgba_t brd = drop_hov ? tok->accent_fg : tok->border_subtle;
            char ell[64];
            iui_ellipsize_px(ell, sizeof(ell), s->tasks[i], ctx->measurer, IUI_FONT_REGULAR,
                             th->fs_body, ctx->in ? ctx->in->scale : 1.0f,
                             fmaxf(iui_rem(tok, 8.0f), inner_w - iui_rem(tok, 3.0f)));
            CLAY(tid, {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(tok->row_md) },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                    .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, 0, 0 },
                    .childGap = (uint16_t)tok->space_sm,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
                },
                .backgroundColor = iui_clay_color(bg),
                .cornerRadius = CLAY_CORNER_RADIUS(tok->rad_sm),
                .border = { .width = CLAY_BORDER_OUTSIDE(drop_hov ? 2 : 1), .color = iui_clay_color(brd) },
            }) {
                CLAY_TEXT(iui_str("::"), IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_small, tok->fg_tertiary));
                CLAY_TEXT(iui_dup(ctx->arena, ell),
                          IUI_TEXT_LINE(IUI_FONT_REGULAR, th->fs_body, tok->fg_primary));
            }
        }

        if (iui_w_button(ctx, CLAY_ID("BtnOpenCtx"), NULL, iui_str("Open Context Menu"),
                         IUI_BTN_SURFACE, false, false, "Open cascading context menu")) {
            Clay_ElementData ed = Clay_GetElementData(CLAY_ID("BtnOpenCtx"));
            float mx = ed.found ? ed.boundingBox.x : app->in.ptr_x;
            float my = ed.found ? (ed.boundingBox.y + ed.boundingBox.height + 4.0f) : app->in.ptr_y;
            iui_menu_open(&app->ui.menu, CLAY_ID("TaskCtxMenu").id, mx, my);
        }
    }
}

static void render_overlays(iui_app_t *app, iui_ctx_t *ctx, float col_w) {
    gallery_state_t *s = &g_gal;
    const iui_tokens_t *tok = ctx->tok;
    const iui_theme_t *th = ctx->theme;
    float inner_w = fmaxf(iui_rem(tok, 10.0f), col_w - tok->space_lg * 2.0f);

    IUI_CARD(ctx, CLAY_ID("OvlCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_ELEVATED, .title = "OVERLAYS & DEVTOOLS",
        .badge = "Focus-Trapped", .badge_tone = IUI_TONE_ACCENT,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        const char *crumbs[4] = { "Ogre", "Ignite", "UI", "Overlays" };
        int cidx = iui_w_breadcrumbs(ctx, CLAY_ID("OvlCrumbs"), crumbs, (uint32_t)s->crumb_depth);
        if (cidx >= 0) {
            s->crumb_depth = cidx + 1;
            if (s->crumb_depth < 1) s->crumb_depth = 1;
        }

        iui_chip_item_t acts[5] = {
            { .label = "Modal",     .variant = IUI_BTN_SOLID },
            { .label = "Drawer",    .variant = IUI_BTN_SURFACE },
            { .label = "Popover",   .variant = IUI_BTN_SURFACE },
            { .label = "Palette",   .variant = IUI_BTN_TINTED },
            { .label = "Inspector", .variant = IUI_BTN_TINTED, .active = app->ui.inspector.enabled },
        };
        int act = iui_w_chip_flow(ctx, 2000, acts, 5u, inner_w, inner_w, 3u);
        if (act == 0) s->modal_open = true;
        else if (act == 1) s->drawer_open = true;
        else if (act == 2) {
            s->pop_x = app->in.ptr_x > 20.0f ? app->in.ptr_x : (app->in.width * 0.4f);
            s->pop_y = app->in.ptr_y > 20.0f ? (app->in.ptr_y + 12.0f) : (app->in.height * 0.35f);
            s->popover_open = !s->popover_open;
        } else if (act == 3) {
            iui_palette_open(&app->palette, &app->focus);
        } else if (act == 4) {
            app->ui.inspector.enabled = !app->ui.inspector.enabled;
        }
    }

    IUI_CARD(ctx, CLAY_ID("OvlAccCard"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "ACCORDIONS",
        .fixed_w_only = true, .width_px = col_w,
    }) {
        IUI_ACCORDION(ctx, CLAY_ID("Acc1"), &s->acc_open[0], &(iui_accordion_opts_t){
            .title = "Keyboard Shortcuts", .badge = "WCAG", .badge_tone = IUI_TONE_ACCENT,
        }) {
            CLAY_TEXT(iui_str("Tab / Shift+Tab: Focus cycle  |  Ctrl+K or ':': Command Palette  |  f or Ctrl+J: Vimium Hints  |  Ctrl+Shift+I: Element Inspector"),
                      CLAY_TEXT_CONFIG({ .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_small,
                                         .textColor = iui_clay_color(tok->fg_secondary),
                                         .wrapMode = CLAY_TEXT_WRAP_WORDS }));
        }
        IUI_ACCORDION(ctx, CLAY_ID("Acc2"), &s->acc_open[1], &(iui_accordion_opts_t){
            .title = "Zero-Churn DOD Pools", .badge = "144Hz", .badge_tone = IUI_TONE_SUCCESS,
        }) {
            CLAY_TEXT(iui_str("Every quad, text glyph, spring slot, undo snapshot, and focus entry lives in pre-allocated static arenas—zero malloc/free per frame."),
                      CLAY_TEXT_CONFIG({ .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_small,
                                         .textColor = iui_clay_color(tok->fg_secondary),
                                         .wrapMode = CLAY_TEXT_WRAP_WORDS }));
        }
    }
}

static void render_docs(iui_app_t *app, iui_ctx_t *ctx, float col_w) {
    (void)app;
    const iui_tokens_t *tok = ctx->tok;
    const iui_theme_t *th = ctx->theme;
    float inner_w = fmaxf(iui_rem(tok, 10.0f), col_w - tok->space_lg * 2.0f);
    float kv_w = fminf(iui_rem(tok, 14.0f), inner_w * 0.55f);

    IUI_CARD(ctx, CLAY_ID("DocArch"), &(iui_card_opts_t){
        .variant = IUI_CARD_TINTED, .tone = IUI_TONE_ACCENT,
        .title = "ARCHITECTURE", .badge = "ISO C11", .badge_tone = IUI_TONE_ACCENT,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        CLAY_TEXT(iui_str("Ignite UI splits cleanly into libigniteui_core.a (pure ISO C11 with zero OS, GPU, font, or HTTP headers) and pluggable platform backends: native Linux Wayland+Vulkan SDF and freestanding WebAssembly (WebGPU WGSL primary with automatic WebGL2 GLSL ES 3.00 fallback)."),
                  CLAY_TEXT_CONFIG({ .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_body,
                                     .textColor = iui_clay_color(tok->fg_primary),
                                     .wrapMode = CLAY_TEXT_WRAP_WORDS }));
    }

    IUI_CARD(ctx, CLAY_ID("DocTools"), &(iui_card_opts_t){
        .variant = IUI_CARD_DEFAULT, .title = "AGENT-NATIVE DEVTOOLS",
        .badge = "Zero Python", .badge_tone = IUI_TONE_SUCCESS,
        .fixed_w_only = true, .width_px = col_w,
    }) {
        iui_w_kv_row(ctx, CLAY_ID("DocT1"), "ignite-ui-lint",      "Static WCAG/Clay linter",   IUI_TONE_SUCCESS, kv_w);
        iui_w_kv_row(ctx, CLAY_ID("DocT2"), "ignite-ui-verify",    "Multi-viewport matrix",     IUI_TONE_ACCENT,  kv_w);
        iui_w_kv_row(ctx, CLAY_ID("DocT3"), "ignite-ui-workbench", ".so hot-reload sandbox",    IUI_TONE_ACCENT,  kv_w);
        iui_w_kv_row(ctx, CLAY_ID("DocT4"), "ignite-ui-ctl",       "CLI driver + pixel diff",   IUI_TONE_SUCCESS, kv_w);
        iui_w_kv_row(ctx, CLAY_ID("DocT5"), "ignite-ui-schema",    "JSON widget catalog",       IUI_TONE_DEFAULT, kv_w);
    }
}

static void gal_on_frame(iui_app_t *app, iui_ctx_t *ctx, float w, float h) {
    gallery_state_t *s = &g_gal;
    const iui_tokens_t *tok = ctx->tok;
    const iui_theme_t *th = ctx->theme;
    iui_bp_t bp = iui_breakpoint(tok, w);
    bool show_sidebar = (bp >= IUI_BP_MD);
    uint16_t pad = (uint16_t)tok->space_sm;
    float header_h = tok->btn_md + tok->space_sm * 2.0f;
    float body_h = fmaxf(iui_rem(tok, 10.0f), h - header_h);

    CLAY(CLAY_ID("GalRoot"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(w), CLAY_SIZING_FIXED(h) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .backgroundColor = iui_clay_color(tok->surface_base),
    }) {
        CLAY(CLAY_ID("GalHeader"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(header_h) },
                .layoutDirection = CLAY_LEFT_TO_RIGHT,
                .padding = { (uint16_t)tok->space_md, (uint16_t)tok->space_md, pad, pad },
                .childGap = (uint16_t)tok->space_sm,
                .childAlignment = { .y = CLAY_ALIGN_Y_CENTER },
            },
            .backgroundColor = iui_clay_color(tok->surface_card),
            .border = { .width = { .bottom = 1 }, .color = iui_clay_color(tok->border_subtle) },
        }) {
            CLAY_TEXT(iui_str("IGNITE UI"), IUI_TEXT_LINE(IUI_FONT_BOLD, th->fs_heading, tok->accent_fg));
            if (bp >= IUI_BP_SM) {
                iui_w_badge(ctx, CLAY_ID("GalVerBadge"), "v0.3",
                            iui_tone_bg(th, tok, IUI_TONE_ACCENT), tok->accent_fg, th->fs_caption, true);
            }
            CLAY_AUTO_ID({ .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1) } } }) {} /* iui-lint-ok: flex spacer */
            if (bp >= IUI_BP_MD) {
                if (iui_w_button(ctx, CLAY_ID("HdrPalBtn"), NULL, iui_str("Palette (Ctrl+K)"),
                                 IUI_BTN_GHOST, false, false, "Open Fuzzy Command Palette")) {
                    iui_palette_open(&app->palette, &app->focus);
                }
            }
            if (iui_w_button(ctx, CLAY_ID("HdrThemeBtn"), NULL,
                             iui_str(th->is_dark ? "Light" : "Dark"),
                             IUI_BTN_SURFACE, false, false, "Toggle Dark / Light Theme (Ctrl+T)")) {
                gal_on_palette_cmd(app, CMD_THEME_TOGGLE);
            }
        }

        if (!show_sidebar) {
            CLAY(CLAY_ID("GalMobTabs"), {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                    .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_xs, (uint16_t)tok->space_xs },
                },
            }) {
                iui_chip_item_t nav_chips[GAL_SEC_COUNT];
                for (int i = 0; i < GAL_SEC_COUNT; i++) {
                    nav_chips[i] = (iui_chip_item_t){
                        .label = (bp == IUI_BP_XS) ? k_sec_short[i] : k_sec_names[i],
                        .tooltip = k_sec_names[i],
                        .variant = (s->active_sec == i) ? IUI_BTN_SOLID : IUI_BTN_GHOST,
                        .active = (s->active_sec == i),
                    };
                }
                int picked = iui_w_chip_flow(ctx, 3000, nav_chips, GAL_SEC_COUNT,
                                             w - tok->space_md, iui_rem(tok, 10.0f), 2u);
                if (picked >= 0) s->active_sec = picked;
            }
            float tab_est = (bp == IUI_BP_XS) ? (tok->btn_sm * 2.0f + tok->space_md) : (tok->btn_sm + tok->space_md);
            body_h = fmaxf(iui_rem(tok, 8.0f), body_h - tab_est);
        }

        if (show_sidebar) {
            float side_w = 0, main_w = 0, h_w = 0;
            iui_split_opts_t spo = {
                .vertical = false, .min_ratio = 0.20f, .max_ratio = 0.38f,
                .default_ratio = 0.25f, .avail_span = w, .label = "Navigation sidebar splitter",
            };
            iui_split_solve(ctx, CLAY_ID("GalSideSplit"), &s->sidebar_ratio, &spo, &side_w, &main_w, &h_w);

            CLAY(CLAY_ID("GalSplitRow"), {
                .layout = {
                    .sizing = { CLAY_SIZING_FIXED(w), CLAY_SIZING_FIXED(body_h) },
                    .layoutDirection = CLAY_LEFT_TO_RIGHT,
                },
            }) {
                CLAY(CLAY_ID("GalSidebar"), {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIXED(side_w), CLAY_SIZING_GROW(0) },
                        .layoutDirection = CLAY_TOP_TO_BOTTOM,
                        .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_sm },
                        .childGap = (uint16_t)tok->space_2xs,
                    },
                    .backgroundColor = iui_clay_color(tok->surface_card),
                }) {
                    CLAY_TEXT(iui_str("COMPONENTS"), IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_caption, tok->fg_tertiary));
                    for (int i = 0; i < GAL_SEC_COUNT; i++) {
                        if (iui_w_button(ctx, CLAY_IDI("NavSec", (uint32_t)i), NULL, iui_str(k_sec_names[i]),
                                         (s->active_sec == i) ? IUI_BTN_SOLID : IUI_BTN_GHOST,
                                         (s->active_sec == i), true, k_sec_names[i])) {
                            s->active_sec = i;
                        }
                    }
                }

                iui_w_split_handle(ctx, CLAY_ID("GalSideSplit"), false, s->sidebar_ratio, "Sidebar splitter");

                float col_w = fminf(fmaxf(iui_rem(tok, 14.0f), main_w - tok->gutter_sb - tok->space_lg * 2.0f),
                                    iui_rem(tok, 46.0f));
                CLAY(CLAY_ID("GalMainWrap"), {
                    .layout = {
                        .sizing = { CLAY_SIZING_FIXED(main_w), CLAY_SIZING_GROW(0) },
                        .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    },
                }) {
                    IUI_SCROLL_AREA(ctx, CLAY_ID("GalMainScroll"), &(iui_scroll_opts_t){
                        .vertical = true, .max_height_px = body_h, .gap_rem = 0.75f,
                    }) {
                        CLAY_AUTO_ID({
                            .layout = {
                                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                                .layoutDirection = CLAY_TOP_TO_BOTTOM,
                                .padding = { (uint16_t)tok->space_md, (uint16_t)tok->space_md, (uint16_t)tok->space_md, (uint16_t)tok->space_lg },
                                .childGap = (uint16_t)tok->space_md,
                                .childAlignment = { .x = CLAY_ALIGN_X_CENTER },
                            },
                        }) {
                            if (s->active_sec == GAL_SEC_OVERVIEW)      render_overview(app, ctx, col_w);
                            else if (s->active_sec == GAL_SEC_CONTROLS) render_controls(app, ctx, col_w);
                            else if (s->active_sec == GAL_SEC_DATA)     render_data(app, ctx, col_w);
                            else if (s->active_sec == GAL_SEC_LAYOUT)   render_layout_dnd(app, ctx, col_w);
                            else if (s->active_sec == GAL_SEC_OVERLAYS) render_overlays(app, ctx, col_w);
                            else                                        render_docs(app, ctx, col_w);
                        }
                    }
                }
            }
        } else {
            float col_w = fmaxf(iui_rem(tok, 12.0f), w - tok->gutter_sb - tok->space_md * 2.0f);
            IUI_SCROLL_AREA(ctx, CLAY_ID("GalMobScroll"), &(iui_scroll_opts_t){
                .vertical = true, .max_height_px = body_h, .gap_rem = 0.50f,
            }) {
                CLAY_AUTO_ID({
                    .layout = {
                        .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                        .layoutDirection = CLAY_TOP_TO_BOTTOM,
                        .padding = { (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_sm, (uint16_t)tok->space_lg },
                        .childGap = (uint16_t)tok->space_sm,
                        .childAlignment = { .x = CLAY_ALIGN_X_CENTER },
                    },
                }) {
                    if (s->active_sec == GAL_SEC_OVERVIEW)      render_overview(app, ctx, col_w);
                    else if (s->active_sec == GAL_SEC_CONTROLS) render_controls(app, ctx, col_w);
                    else if (s->active_sec == GAL_SEC_DATA)     render_data(app, ctx, col_w);
                    else if (s->active_sec == GAL_SEC_LAYOUT)   render_layout_dnd(app, ctx, col_w);
                    else if (s->active_sec == GAL_SEC_OVERLAYS) render_overlays(app, ctx, col_w);
                    else                                        render_docs(app, ctx, col_w);
                }
            }
        }

        uint32_t mcmd = iui_w_context_menu(ctx, CLAY_ID("TaskCtxMenu").id, k_ctx_menu, 5u, w, h);
        if (mcmd == CMD_CTX_PIN && s->ctx_target > 0 && s->ctx_target < s->task_count) {
            char tmp[48];
            memcpy(tmp, s->tasks[s->ctx_target], sizeof(tmp));
            for (int k = s->ctx_target; k > 0; k--) memcpy(s->tasks[k], s->tasks[k - 1], sizeof(tmp));
            memcpy(s->tasks[0], tmp, sizeof(tmp));
            iui_app_toast(app, "Moved item to top", 1300.0);
        } else if (mcmd == CMD_CTX_RESET) {
            gal_on_init(app);
            s->active_sec = GAL_SEC_LAYOUT;
            iui_app_toast(app, "Task order reset", 1300.0);
        } else if (mcmd != 0u) {
            iui_app_toast(app, "Context menu action triggered", 1300.0);
        }

        bool pop_dismissed = false;
        if (iui_popover_begin(ctx, CLAY_ID("GalPopover"), s->popover_open,
                              s->pop_x, s->pop_y, iui_rem(tok, 17.0f), w, h, &pop_dismissed)) {
            CLAY_TEXT(iui_str("Anchored Popover"), IUI_TEXT_LINE(IUI_FONT_SEMIBOLD, th->fs_body, tok->fg_primary));
            CLAY_TEXT(iui_str("Viewport-clamped floating surface. Click outside or press Esc to dismiss."),
                      CLAY_TEXT_CONFIG({ .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_small,
                                         .textColor = iui_clay_color(tok->fg_secondary),
                                         .wrapMode = CLAY_TEXT_WRAP_WORDS }));
            iui_popover_end(ctx);
        }
        if (pop_dismissed) s->popover_open = false;

        IUI_MODAL(ctx, CLAY_ID("GalModal"), &s->modal_open, &(iui_modal_opts_t){
            .title = "Ignite UI Modal", .subtitle = "WCAG 2.1.2 Focus Trap",
            .win_w = w, .win_h = h, .max_w_rem = 26.0f,
        }) {
            CLAY_TEXT(iui_str("Tab focus is trapped cleanly inside this dialog, and pressing Esc or clicking the backdrop restores focus to the trigger button."),
                      CLAY_TEXT_CONFIG({ .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_body,
                                         .textColor = iui_clay_color(tok->fg_primary),
                                         .wrapMode = CLAY_TEXT_WRAP_WORDS }));
            if (iui_w_button(ctx, CLAY_ID("GalModalOk"), NULL, iui_str("Got it"),
                             IUI_BTN_SOLID, false, true, "Dismiss modal")) {
                s->modal_open = false;
            }
        }

        IUI_DRAWER(ctx, CLAY_ID("GalDrawer"), &s->drawer_open, &(iui_drawer_opts_t){
            .title = "Inspector Drawer", .subtitle = "Live Layout Telemetry",
            .side = IUI_DRAWER_RIGHT, .win_w = w, .win_h = h, .size_rem = 20.0f,
        }) {
            CLAY_TEXT(iui_str("Responsive slide-over drawer with safe outer .floating + inner .clip scroll separation."),
                      CLAY_TEXT_CONFIG({ .fontId = IUI_FONT_REGULAR, .fontSize = th->fs_body,
                                         .textColor = iui_clay_color(tok->fg_primary),
                                         .wrapMode = CLAY_TEXT_WRAP_WORDS }));
            iui_w_kv_row(ctx, CLAY_ID("DrwK1"), "Active Breakpoint",
                         bp == IUI_BP_XS ? "XS" : bp == IUI_BP_SM ? "SM" : bp == IUI_BP_MD ? "MD" : bp == IUI_BP_LG ? "LG" : "XL",
                         IUI_TONE_ACCENT, iui_rem(tok, 8.0f));
            iui_w_kv_row(ctx, CLAY_ID("DrwK2"), "Focus Items", iui_fmt(ctx->arena, "%u", app->focus.item_count).chars,
                         IUI_TONE_SUCCESS, iui_rem(tok, 8.0f));
        }
    }
}

void ignite_gallery_make_desc(iui_app_desc_t *out_desc) {
    if (!out_desc) return;
    memset(out_desc, 0, sizeof(*out_desc));
    out_desc->title          = "Ignite UI — Interactive Docs & Component Gallery";
    out_desc->app_id         = "ignite-ui-gallery";
    out_desc->width          = 1120u;
    out_desc->height         = 740u;
    out_desc->min_width      = 300u;
    out_desc->min_height     = 320u;
    out_desc->on_init        = gal_on_init;
    out_desc->on_frame       = gal_on_frame;
    out_desc->on_key         = gal_on_key;
    out_desc->on_palette_cmd = gal_on_palette_cmd;
}
