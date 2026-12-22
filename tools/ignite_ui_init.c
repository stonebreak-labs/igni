/*
 * igni init — Pure-C11 Project Scaffolder
 *
 * Scaffolds a ready-to-compile pure-.c Ignite UI project using unified
 * iui_app_run(), iui_scope_alloc(), and C11 _Generic typed signals.
 *
 * Usage:
 *   igni init <hello|dashboard|editor> <dir> [--ignite-dir <path>] [--json]
 *   igni init <app-name> [--template hello|dashboard|editor]
 *             [--out <dir>] [--ignite-dir <path>] [--json]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool mkdir_p(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1u && tmp[len - 1u] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return false;
            *p = '/';
        }
    }
    return (mkdir(tmp, 0755) == 0 || errno == EEXIST);
}

static bool write_text(const char *path, const char *content) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    size_t len = strlen(content);
    bool ok = (fwrite(content, 1u, len, fp) == len);
    if (fclose(fp) != 0) ok = false;
    return ok;
}

static void write_hello_main(FILE *fp, const char *app_name) {
    fprintf(fp,
        "#include <igniteui/igniteui.h>\n"
        "\n"
        "typedef struct {\n"
        "    iui_win_t      win;\n"
        "    iui_sig_i32_t  count;\n"
        "    iui_sig_f32_t  energy;\n"
        "    iui_sig_bool_t turbo;\n"
        "    iui_sig_str_t  summary_txt;\n"
        "    iui_sig_str_t  inc_label;\n"
        "} app_state_t;\n"
        "\n"
        "static void compute_summary(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
        "    app_state_t *s = (app_state_t *)ud;\n"
        "    iui_str_fmt(out, \"Clicks: %%d  |  Energy: %%d%%%%  |  %%s\",\n"
        "                (int)iui_get(ctx, s->count),\n"
        "                (int)(iui_get(ctx, s->energy) * 100.0f),\n"
        "                iui_get(ctx, s->turbo) ? \"144Hz Springs\" : \"Calm\");\n"
        "}\n"
        "\n"
        "static void compute_inc_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
        "    app_state_t *s = (app_state_t *)ud;\n"
        "    iui_str_fmt(out, \"Increment (%%d)\", (int)iui_get(ctx, s->count));\n"
        "}\n"
        "\n"
        "static void on_inc(iui_ev_t *ev, void *ud) {\n"
        "    app_state_t *s = (app_state_t *)ud;\n"
        "    iui_set(ev->ctx, s->count, iui_get(ev->ctx, s->count) + 1);\n"
        "    iui_toast_push(iui_win_toasts(ev->ctx, s->win), \"Counter updated\", IUI_TONE_SUCCESS, 1500u);\n"
        "}\n"
        "\n"
        "static void on_theme(iui_ev_t *ev, void *ud) {\n"
        "    (void)ud;\n"
        "    iui_theme_toggle(ev->ctx);\n"
        "}\n"
        "\n"
        "static void mount_app(iui_ctx_t *ctx, iui_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    app_state_t *s = (app_state_t *)iui_scope_alloc(ctx, sizeof(app_state_t));\n"
        "    if (!s) return;\n"
        "    s->win         = win;\n"
        "    s->count       = iui_tsig_i32(ctx, 1);\n"
        "    s->energy      = iui_tsig_f32(ctx, 0.72f);\n"
        "    s->turbo       = iui_tsig_bool(ctx, true);\n"
        "    s->summary_txt = iui_tmemo_str(ctx, compute_summary, s);\n"
        "    s->inc_label   = iui_tmemo_str(ctx, compute_inc_label, s);\n"
        "    (void)iui_win_inspector(ctx, win);\n"
        "\n"
        "    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {\n"
        "        IUI_BOX(&(iui_box_t){\n"
        "            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER,\n"
        "                        .pad = iui_pad_rem(1.0f), .scroll_y = true, .auto_gutter = true },\n"
        "            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },\n"
        "            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = \"%s\",\n"
        "        }) {\n"
        "            IUI_CARD(&(iui_card_t){\n"
        "                .title = \"%s\", .badge = \"" IGNITE_UI_VERSION_TAG "\",\n"
        "                .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2,\n"
        "            }) {\n"
        "                IUI_TEXT_BIND(s->summary_txt.sig, &(iui_text_t){ .role = IUI_TYPE_H3, .wrap = true });\n"
        "                IUI_SLIDER(&(iui_slider_t){ .label = \"Energy\", .value = s->energy.sig });\n"
        "                IUI_TOGGLE_SWITCH(&(iui_switch_t){\n"
        "                    .label = \"Turbo Springs\", .sublabel = \"144Hz GPU transforms\", .checked = s->turbo.sig,\n"
        "                });\n"
        "                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true }) {\n"
        "                    IUI_BUTTON(&(iui_btn_t){\n"
        "                        .label_sig = s->inc_label.sig, .a11y_label = \"Increment\",\n"
        "                        .icon = IUI_ICON_PLUS, .variant = IUI_BTN_SOLID,\n"
        "                        .on_click = on_inc, .ud = s,\n"
        "                    });\n"
        "                    IUI_BUTTON(&(iui_btn_t){\n"
        "                        .label = \"Toggle Theme\", .icon = IUI_ICON_SUN_MOON,\n"
        "                        .variant = IUI_BTN_SURFACE, .on_click = on_theme,\n"
        "                    });\n"
        "                }\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "int main(int argc, char **argv) {\n"
        "    iui_app_desc_t desc = {\n"
        "        .title     = \"%s\",\n"
        "        .app_id    = \"%s\",\n"
        "        .default_w = 640.0f,\n"
        "        .default_h = 480.0f,\n"
        "        .on_mount  = mount_app,\n"
        "    };\n"
        "    return iui_app_run(&desc, argc, argv);\n"
        "}\n",
        app_name, app_name, app_name, app_name);
}

static void write_dashboard_main(FILE *fp, const char *app_name) {
    fprintf(fp,
        "#include <igniteui/igniteui.h>\n"
        "\n"
        "typedef struct {\n"
        "    iui_win_t     win;\n"
        "    iui_sig_i32_t tab;\n"
        "    iui_sig_f32_t cpu_load;\n"
        "    iui_sig_f32_t mem_load;\n"
        "    iui_sig_i32_t sample_ver;\n"
        "    iui_sig_str_t cpu_txt;\n"
        "    iui_sig_str_t mem_txt;\n"
        "    float         samples[16];\n"
        "} dash_state_t;\n"
        "\n"
        "static void fmt_cpu(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    iui_str_fmt(out, \"%%d%%%%\", (int)(iui_get(ctx, s->cpu_load) * 100.0f));\n"
        "}\n"
        "\n"
        "static void fmt_mem(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    iui_str_fmt(out, \"%%d%%%%\", (int)(iui_get(ctx, s->mem_load) * 100.0f));\n"
        "}\n"
        "\n"
        "static void on_sample(iui_ev_t *ev, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    int32_t v = iui_get(ev->ctx, s->sample_ver) + 1;\n"
        "    float next_cpu = 0.25f + (float)((v * 17) %% 60) * 0.01f;\n"
        "    float next_mem = 0.40f + (float)((v * 11) %% 45) * 0.01f;\n"
        "    for (int i = 0; i < 15; i++) s->samples[i] = s->samples[i + 1];\n"
        "    s->samples[15] = next_cpu;\n"
        "    IUI_BATCH(ev->ctx) {\n"
        "        iui_set(ev->ctx, s->cpu_load, next_cpu);\n"
        "        iui_set(ev->ctx, s->mem_load, next_mem);\n"
        "        iui_set(ev->ctx, s->sample_ver, v);\n"
        "    }\n"
        "}\n"
        "\n"
        "static void on_theme(iui_ev_t *ev, void *ud) {\n"
        "    (void)ud;\n"
        "    iui_theme_toggle(ev->ctx);\n"
        "}\n"
        "\n"
        "static void mount_overview(iui_ctx_t *ctx, iui_node_t parent, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    IUI_MOUNT(ctx, parent) {\n"
        "        IUI_COL(&(iui_col_t){ .w = iui_pct(100.0f), .gap = iui_rem(0.75f) }) {\n"
        "            IUI_GRID(&(iui_grid_t){\n"
        "                .cols = \"repeat(auto-fit, minmax(13rem, 1fr))\",\n"
        "                .gap  = iui_rem(0.75f),\n"
        "            }) {\n"
        "                IUI_CARD(&(iui_card_t){ .title = \"CPU Load\", .elev = IUI_ELEV_1 }) {\n"
        "                    IUI_TEXT_BIND(s->cpu_txt.sig, &(iui_text_t){ .role = IUI_TYPE_H2 });\n"
        "                    IUI_PROGRESS_BAR(&(iui_progress_t){ .label = \"Utilization\", .value = s->cpu_load.sig, .tone = IUI_TONE_ACCENT });\n"
        "                }\n"
        "                IUI_CARD(&(iui_card_t){ .title = \"Memory\", .elev = IUI_ELEV_1 }) {\n"
        "                    IUI_TEXT_BIND(s->mem_txt.sig, &(iui_text_t){ .role = IUI_TYPE_H2 });\n"
        "                    IUI_PROGRESS_BAR(&(iui_progress_t){ .label = \"Resident\", .value = s->mem_load.sig, .tone = IUI_TONE_SUCCESS });\n"
        "                }\n"
        "                IUI_CARD(&(iui_card_t){ .title = \"Throughput\", .elev = IUI_ELEV_1 }) {\n"
        "                    IUI_SPARKLINE(&(iui_sparkline_t){\n"
        "                        .samples = s->samples, .count = 16u, .version_sig = s->sample_ver.sig,\n"
        "                        .area_fill = true, .w = iui_pct(100.0f), .h = iui_rem(4.0f),\n"
        "                        .a11y_label = \"CPU trend sparkline\",\n"
        "                    });\n"
        "                }\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "static void mount_details(iui_ctx_t *ctx, iui_node_t parent, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    IUI_MOUNT(ctx, parent) {\n"
        "        IUI_CARD(&(iui_card_t){ .title = \"System Telemetry\", .elev = IUI_ELEV_1 }) {\n"
        "            IUI_KV_ROW(&(iui_kv_row_t){ .key = \"CPU\", .value_sig = s->cpu_txt.sig, .tone = IUI_TONE_ACCENT });\n"
        "            IUI_KV_ROW(&(iui_kv_row_t){ .key = \"Memory\", .value_sig = s->mem_txt.sig, .tone = IUI_TONE_SUCCESS });\n"
        "            IUI_KV_ROW(&(iui_kv_row_t){ .key = \"Engine\", .value = \"Ignite UI " IGNITE_UI_VERSION_TAG "\" });\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "static void mount_app(iui_ctx_t *ctx, iui_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    dash_state_t *s = (dash_state_t *)iui_scope_alloc(ctx, sizeof(dash_state_t));\n"
        "    if (!s) return;\n"
        "    s->win        = win;\n"
        "    s->tab        = iui_tsig_i32(ctx, 0);\n"
        "    s->cpu_load   = iui_tsig_f32(ctx, 0.38f);\n"
        "    s->mem_load   = iui_tsig_f32(ctx, 0.54f);\n"
        "    s->sample_ver = iui_tsig_i32(ctx, 1);\n"
        "    s->cpu_txt    = iui_tmemo_str(ctx, fmt_cpu, s);\n"
        "    s->mem_txt    = iui_tmemo_str(ctx, fmt_mem, s);\n"
        "    for (int i = 0; i < 16; i++) s->samples[i] = 0.25f + (float)(i %% 5) * 0.12f;\n"
        "    (void)iui_win_inspector(ctx, win);\n"
        "\n"
        "    static const char *const k_tabs[] = { \"Overview\", \"Details\" };\n"
        "    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {\n"
        "        IUI_BOX(&(iui_box_t){\n"
        "            .layout = { .fill = true, .dir = IUI_DIR_COL, .gap = iui_rem(0.75f),\n"
        "                        .pad = iui_pad_rem(1.0f), .scroll_y = true, .auto_gutter = true },\n"
        "            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },\n"
        "            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = \"%s dashboard\",\n"
        "        }) {\n"
        "            IUI_ROW(&(iui_row_t){ .w = iui_pct(100.0f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .gap = iui_rem(0.5f) }) {\n"
        "                IUI_TEXT(\"%s\", &(iui_text_t){ .role = IUI_TYPE_H2 });\n"
        "                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {\n"
        "                    IUI_BUTTON(&(iui_btn_t){ .label = \"Sample\", .icon = IUI_ICON_ZAP, .variant = IUI_BTN_SOLID, .on_click = on_sample, .ud = s });\n"
        "                    IUI_BUTTON(&(iui_btn_t){ .label = \"Theme\", .icon = IUI_ICON_SUN_MOON, .variant = IUI_BTN_SURFACE, .on_click = on_theme });\n"
        "                }\n"
        "            }\n"
        "            IUI_TABS(&(iui_tabs_t){ .labels = k_tabs, .count = 2u, .active = s->tab.sig, .a11y_label = \"Dashboard tabs\" });\n"
        "            IUI_SWITCH(s->tab.sig) {\n"
        "                IUI_MATCH(0, mount_overview, s);\n"
        "                IUI_MATCH(1, mount_details,  s);\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "int main(int argc, char **argv) {\n"
        "    iui_app_desc_t desc = {\n"
        "        .title     = \"%s — Dashboard\",\n"
        "        .app_id    = \"%s\",\n"
        "        .default_w = 960.0f,\n"
        "        .default_h = 640.0f,\n"
        "        .on_mount  = mount_app,\n"
        "    };\n"
        "    return iui_app_run(&desc, argc, argv);\n"
        "}\n",
        app_name, app_name, app_name, app_name);
}

static void write_editor_main(FILE *fp, const char *app_name) {
    fprintf(fp,
        "#include <igniteui/igniteui.h>\n"
        "#include <stdio.h>\n"
        "\n"
        "typedef struct {\n"
        "    iui_win_t     win;\n"
        "    iui_doc_t     doc;\n"
        "    iui_sig_f32_t split_ratio;\n"
        "    iui_sig_str_t stats_txt;\n"
        "} editor_state_t;\n"
        "\n"
        "static void update_stats(iui_ctx_t *ctx, editor_state_t *s) {\n"
        "    char buf[96];\n"
        "    snprintf(buf, sizeof(buf), \"Lines: %%u  |  Bytes: %%u\",\n"
        "             iui_doc_line_count(ctx, s->doc),\n"
        "             iui_doc_len(ctx, s->doc));\n"
        "    iui_set(ctx, s->stats_txt, buf);\n"
        "}\n"
        "\n"
        "static void on_doc_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {\n"
        "    (void)doc;\n"
        "    update_stats(ctx, (editor_state_t *)ud);\n"
        "}\n"
        "\n"
        "static void on_undo(iui_ev_t *ev, void *ud) {\n"
        "    editor_state_t *s = (editor_state_t *)ud;\n"
        "    if (iui_doc_undo(ev->ctx, s->doc)) update_stats(ev->ctx, s);\n"
        "}\n"
        "\n"
        "static void on_redo(iui_ev_t *ev, void *ud) {\n"
        "    editor_state_t *s = (editor_state_t *)ud;\n"
        "    if (iui_doc_redo(ev->ctx, s->doc)) update_stats(ev->ctx, s);\n"
        "}\n"
        "\n"
        "static void on_theme(iui_ev_t *ev, void *ud) {\n"
        "    (void)ud;\n"
        "    iui_theme_toggle(ev->ctx);\n"
        "}\n"
        "\n"
        "static void mount_app(iui_ctx_t *ctx, iui_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    editor_state_t *s = (editor_state_t *)iui_scope_alloc(ctx, sizeof(editor_state_t));\n"
        "    if (!s) return;\n"
        "    s->win         = win;\n"
        "    s->split_ratio = iui_tsig_f32(ctx, 0.28f);\n"
        "    s->stats_txt   = iui_tsig_str(ctx, \"Lines: 1  |  Bytes: 0\");\n"
        "    s->doc         = iui_doc_create(ctx,\n"
        "        \"#include <igniteui/igniteui.h>\\n\"\n"
        "        \"\\n\"\n"
        "        \"/* Pure ISO C11 Gap-Buffer Code Editor */\\n\"\n"
        "        \"int add(int a, int b) {\\n\"\n"
        "        \"    return a + b;\\n\"\n"
        "        \"}\\n\");\n"
        "    update_stats(ctx, s);\n"
        "    (void)iui_win_inspector(ctx, win);\n"
        "\n"
        "    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {\n"
        "        IUI_BOX(&(iui_box_t){\n"
        "            .layout = { .fill = true, .dir = IUI_DIR_COL, .gap = iui_rem(0.6f), .pad = iui_pad_rem(0.75f) },\n"
        "            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },\n"
        "            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = \"%s editor\",\n"
        "        }) {\n"
        "            IUI_ROW(&(iui_row_t){ .w = iui_pct(100.0f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .gap = iui_rem(0.5f) }) {\n"
        "                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .align_y = IUI_CENTER }) {\n"
        "                    IUI_TEXT(\"%s\", &(iui_text_t){ .role = IUI_TYPE_H3 });\n"
        "                    IUI_BADGE(&(iui_badge_t){ .text = \"C11\", .tone = IUI_TONE_ACCENT });\n"
        "                }\n"
        "                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.4f), .wrap = true }) {\n"
        "                    IUI_BUTTON(&(iui_btn_t){ .label = \"Undo\", .variant = IUI_BTN_SURFACE, .on_click = on_undo, .ud = s });\n"
        "                    IUI_BUTTON(&(iui_btn_t){ .label = \"Redo\", .variant = IUI_BTN_SURFACE, .on_click = on_redo, .ud = s });\n"
        "                    IUI_BUTTON(&(iui_btn_t){ .label = \"Theme\", .icon = IUI_ICON_SUN_MOON, .variant = IUI_BTN_GHOST, .on_click = on_theme });\n"
        "                }\n"
        "            }\n"
        "            iui_split_nodes_t sp = IUI_SPLIT_PANE(&(iui_split_pane_t){\n"
        "                .vertical = false, .ratio = s->split_ratio.sig,\n"
        "                .min_ratio = 0.20f, .max_ratio = 0.45f,\n"
        "                .fill = true, .a11y_label = \"Workspace split\",\n"
        "            });\n"
        "            IUI_INTO(sp.pane_a) {\n"
        "                IUI_BOX(&(iui_box_t){\n"
        "                    .layout = { .fill = true, .dir = IUI_DIR_COL, .gap = iui_rem(0.45f), .pad = iui_pad_rem(0.75f),\n"
        "                                .scroll_y = true, .auto_gutter = true },\n"
        "                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,\n"
        "                                .border_w = 1.0f, .radius_rem = 0.5f },\n"
        "                }) {\n"
        "                    IUI_TEXT(\"Document\", &(iui_text_t){ .role = IUI_TYPE_H3 });\n"
        "                    IUI_KV_ROW(&(iui_kv_row_t){ .key = \"File\", .value = \"main.c\" });\n"
        "                    IUI_KV_ROW(&(iui_kv_row_t){ .key = \"Buffer\", .value_sig = s->stats_txt.sig, .tone = IUI_TONE_ACCENT });\n"
        "                }\n"
        "            }\n"
        "            IUI_INTO(sp.pane_b) {\n"
        "                IUI_CODE_EDITOR(&(iui_editor_t){\n"
        "                    .doc = s->doc, .lang = IUI_LANG_C11, .line_numbers = true,\n"
        "                    .fill = true, .a11y_label = \"C11 source editor\",\n"
        "                    .on_change = on_doc_change, .ud = s,\n"
        "                });\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "int main(int argc, char **argv) {\n"
        "    iui_app_desc_t desc = {\n"
        "        .title     = \"%s — Code Editor\",\n"
        "        .app_id    = \"%s\",\n"
        "        .default_w = 960.0f,\n"
        "        .default_h = 640.0f,\n"
        "        .on_mount  = mount_app,\n"
        "    };\n"
        "    return iui_app_run(&desc, argc, argv);\n"
        "}\n",
        app_name, app_name, app_name, app_name);
}

static void write_makefile(FILE *fp, const char *app_name, const char *ignite_dir) {
    fprintf(fp,
        "# Ignite UI " IGNITE_UI_VERSION_TAG " Project — %s\n"
        "CC         ?= gcc\n"
        "CLANG      ?= clang\n"
        "PKG_CONF   ?= pkg-config\n"
        "IGNITE_DIR ?= %s\n"
        "WASM_LD    ?= $(shell command -v wasm-ld || { S=$$(rustc --print sysroot 2>/dev/null); [ -x \"$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld\" ] && echo \"$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld -flavor wasm\"; })\n"
        "\n"
        "APP        := %s\n"
        "STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes\n"
        "WL_PKGS    := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng\n"
        "WL_CFLAGS  := $(shell $(PKG_CONF) --cflags $(WL_PKGS) 2>/dev/null)\n"
        "WL_LIBS    := $(shell $(PKG_CONF) --libs $(WL_PKGS) 2>/dev/null) -lm\n"
        "\n"
        ".PHONY: all wasm lint verify audit clean\n"
        "\n"
        "all: $(APP)\n"
        "\n"
        "$(APP): main.c\n"
        "\t$(CC) $(STRICT_C11) -O2 -g -I$(IGNITE_DIR)/include -I$(IGNITE_DIR)/include/igniteui/core \\\n"
        "\t\t$(WL_CFLAGS) main.c $(IGNITE_DIR)/build/libigniteui_native.a $(IGNITE_DIR)/build/libigniteui_core.a \\\n"
        "\t\t-o $@ $(WL_LIBS)\n"
        "\n"
        "wasm: $(APP).wasm\n"
        "\n"
        "$(APP).wasm: main.c\n"
        "\t@test -n \"$(WASM_LD)\" || { echo \"ERROR: wasm-ld / rust-lld not found\"; exit 1; }\n"
        "\t$(CLANG) --target=wasm32 -std=c11 -Os -nostdlib -fno-builtin -ffreestanding \\\n"
        "\t\t$(STRICT_C11) -I$(IGNITE_DIR)/src/backends/wasm/wasm_libc \\\n"
        "\t\t-I$(IGNITE_DIR)/include -I$(IGNITE_DIR)/include/igniteui/core -c main.c -o $(APP).wasm.o\n"
        "\t$(WASM_LD) --no-entry --export-dynamic --allow-undefined --gc-sections --strip-all \\\n"
        "\t\t-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \\\n"
        "\t\t$(IGNITE_DIR)/build/wasm/wasm_libc.o $(IGNITE_DIR)/build/wasm/wasm_core_unity.o \\\n"
        "\t\t$(IGNITE_DIR)/build/wasm/wasm_backend.o $(APP).wasm.o -o $@\n"
        "\n"
        "lint:\n"
        "\t$(IGNITE_DIR)/bin/igni lint --json main.c\n"
        "\n"
        "verify: $(APP)\n"
        "\t$(IGNITE_DIR)/bin/igni verify --bin ./$(APP) --view \"default:\" \\\n"
        "\t\t--viewports 310x620,450x540,760x620,1280x760 --fonts 12,16,20 --themes dark,light\n"
        "\n"
        "audit: $(APP)\n"
        "\t$(IGNITE_DIR)/bin/igni audit --bin ./$(APP) --size 1280x760 --json\n"
        "\n"
        "clean:\n"
        "\trm -f $(APP) $(APP).wasm $(APP).wasm.o\n",
        app_name, ignite_dir, app_name);
}

static bool is_known_template(const char *s) {
    return s && (strcmp(s, "hello") == 0 || strcmp(s, "dashboard") == 0 || strcmp(s, "editor") == 0);
}

static void derive_app_name_from_dir(const char *dir, const char *fallback, char *out, size_t cap) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", dir ? dir : "");
    size_t len = strlen(tmp);
    while (len > 1u && tmp[len - 1u] == '/') tmp[--len] = '\0';
    const char *base = strrchr(tmp, '/');
    base = base ? base + 1 : tmp;
    size_t pos = 0u;
    for (const char *p = base; *p && pos + 1u < cap; p++) {
        if (isalnum((unsigned char)*p) || *p == '_' || *p == '-') out[pos++] = *p;
        else out[pos++] = '_';
    }
    out[pos] = '\0';
    if (pos == 0u || strcmp(out, ".") == 0 || strcmp(out, "..") == 0) {
        snprintf(out, cap, "%s", fallback ? fallback : "app");
    }
}

int igni_cmd_init(int argc, char **argv) {
    const char *pos[2]     = { NULL, NULL };
    int         npos       = 0;
    const char *tmpl       = "hello";
    bool        tmpl_set   = false;
    const char *out_dir    = NULL;
    const char *ignite_dir = NULL;
    bool        json       = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--template") == 0 && i + 1 < argc) {
            tmpl = argv[++i];
            tmpl_set = true;
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_dir = argv[++i];
        } else if (strcmp(argv[i], "--ignite-dir") == 0 && i + 1 < argc) {
            ignite_dir = argv[++i];
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage:\n"
                   "  igni init <hello|dashboard|editor> <dir> [--ignite-dir <path>] [--json]\n"
                   "  igni init <app-name> [--template hello|dashboard|editor] "
                   "[--out <dir>] [--ignite-dir <path>] [--json]\n");
            return 0;
        } else if (argv[i][0] != '-' && npos < 2) {
            pos[npos++] = argv[i];
        }
    }

    char derived_name[128] = "";
    const char *app_name = NULL;
    if (npos == 2 && !tmpl_set && is_known_template(pos[0])) {
        tmpl = pos[0];
        if (!out_dir) out_dir = pos[1];
        derive_app_name_from_dir(out_dir, tmpl, derived_name, sizeof(derived_name));
        app_name = derived_name;
    } else if (npos >= 1) {
        app_name = pos[0];
        if (npos == 2 && !out_dir) out_dir = pos[1];
    }

    if (!app_name || !app_name[0]) {
        fprintf(stderr, "igni init: <hello|dashboard|editor> <dir> or <app-name> is required\n");
        return 2;
    }
    if (!is_known_template(tmpl)) {
        fprintf(stderr, "igni init: unknown template '%s' (expected hello|dashboard|editor)\n", tmpl);
        return 2;
    }

    char cwd[512] = ".";
    if (!getcwd(cwd, sizeof(cwd))) snprintf(cwd, sizeof(cwd), ".");

    char detected_ignite[512];
    if (ignite_dir && ignite_dir[0]) {
        snprintf(detected_ignite, sizeof(detected_ignite), "%s", ignite_dir);
    } else {
        snprintf(detected_ignite, sizeof(detected_ignite), "%s", cwd);
    }

    char target_dir[512];
    if (out_dir && out_dir[0]) {
        snprintf(target_dir, sizeof(target_dir), "%s", out_dir);
    } else {
        snprintf(target_dir, sizeof(target_dir), "./%s", app_name);
    }

    if (!mkdir_p(target_dir)) {
        fprintf(stderr, "igni init: failed to create directory '%s': %s\n",
                target_dir, strerror(errno));
        return 1;
    }

    char main_path[640], mk_path[640], gi_path[640];
    snprintf(main_path, sizeof(main_path), "%.500s/main.c", target_dir);
    snprintf(mk_path,   sizeof(mk_path),   "%.500s/Makefile", target_dir);
    snprintf(gi_path,   sizeof(gi_path),   "%.500s/.gitignore", target_dir);

    FILE *fm = fopen(main_path, "wb");
    if (!fm) {
        fprintf(stderr, "igni init: failed to open %s\n", main_path);
        return 1;
    }
    if (strcmp(tmpl, "dashboard") == 0)   write_dashboard_main(fm, app_name);
    else if (strcmp(tmpl, "editor") == 0) write_editor_main(fm, app_name);
    else                                  write_hello_main(fm, app_name);
    fclose(fm);

    FILE *fmk = fopen(mk_path, "wb");
    if (!fmk) {
        fprintf(stderr, "igni init: failed to open %s\n", mk_path);
        return 1;
    }
    write_makefile(fmk, app_name, detected_ignite);
    fclose(fmk);

    char gi_content[512];
    snprintf(gi_content, sizeof(gi_content), "%.120s\n%.120s.wasm\n%.120s.wasm.o\n*.o\n", app_name, app_name, app_name);
    if (!write_text(gi_path, gi_content)) {
        fprintf(stderr, "igni init: failed to write %s\n", gi_path);
        return 1;
    }

    if (json) {
        printf("{\"ok\":true,\"app\":\"%s\",\"template\":\"%s\",\"dir\":\"%s\",\"ignite_dir\":\"%s\","
               "\"files\":[\"main.c\",\"Makefile\",\".gitignore\"]}\n",
               app_name, tmpl, target_dir, detected_ignite);
    } else {
        printf("Scaffolded Ignite UI " IGNITE_UI_VERSION_TAG " project '%s' (%s) in %s\n"
               "  Next: cd %s && make && make lint && make audit\n",
               app_name, tmpl, target_dir, target_dir);
    }
    return 0;
}
