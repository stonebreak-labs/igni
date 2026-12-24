/*
 * igni init — Pure-C11 Project Scaffolder
 *
 * Scaffolds a ready-to-compile pure-.c Igni project using unified
 * ig_app_run(), ig_scope_alloc(), and C11 _Generic typed signals.
 *
 * Usage:
 *   igni init <hello|dashboard|editor> <dir> [--igni-dir <path>] [--json]
 *   igni init <app-name> [--template hello|dashboard|editor]
 *             [--out <dir>] [--igni-dir <path>] [--json]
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
    int n = snprintf(tmp, sizeof(tmp), "%s", path);
    if (n < 0 || (size_t)n >= sizeof(tmp)) return false;
    size_t len = (size_t)n;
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

static void init_json_escape_fputs(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', fp); fputc((int)*p, fp); }
        else if (*p == '\n')         fputs("\\n", fp);
        else if (*p == '\r')         fputs("\\r", fp);
        else if (*p == '\t')         fputs("\\t", fp);
        else if (*p < 0x20u)         fprintf(fp, "\\u%04x", (unsigned)*p);
        else                         fputc((int)*p, fp);
    }
    fputc('"', fp);
}

static bool is_valid_app_name(const char *s) {
    if (!s || !s[0] || s[0] == '-') return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (!isalnum(*p) && *p != '_' && *p != '-') return false;
    }
    return true;
}

static bool is_safe_make_path(const char *s) {
    if (!s || !s[0]) return false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        if (c < 0x20u || c == 0x7fu) return false;
        if (strchr("$`\"'\\;|&<>()*?[]#", (int)c) != NULL) return false;
    }
    return true;
}

static void init_emit_error(bool json, const char *msg) {
    if (json) {
        fputs("{\"ok\":false,\"error\":", stdout);
        init_json_escape_fputs(stdout, msg);
        fputs("}\n", stdout);
    } else {
        fprintf(stderr, "igni init: %s\n", msg);
    }
}

static void write_on_theme(FILE *fp) {
    fputs("\nstatic void on_theme(ig_ev_t *ev, void *ud) {\n"
          "    (void)ud;\n"
          "    ig_theme_toggle(ev->ctx);\n"
          "}\n\n", fp);
}

static void write_app_footer(FILE *fp, const char *app_name, const char *title_sfx,
                             int default_w, int default_h) {
    fprintf(fp,
        "\nint main(int argc, char **argv) {\n"
        "    ig_app_desc_t desc = {\n"
        "        .title     = \"%s%s\",\n"
        "        .app_id    = \"%s\",\n"
        "        .default_w = %d.0f,\n"
        "        .default_h = %d.0f,\n"
        "        .on_mount  = mount_app,\n"
        "    };\n"
        "    return ig_app_run(&desc, argc, argv);\n"
        "}\n",
        app_name, title_sfx ? title_sfx : "", app_name, default_w, default_h);
}

static void write_hello_main(FILE *fp, const char *app_name) {
    fputs(
        "#include <igni/igni.h>\n"
        "\n"
        "typedef struct {\n"
        "    ig_win_t      win;\n"
        "    ig_sig_i32_t  count;\n"
        "    ig_sig_f32_t  energy;\n"
        "    ig_sig_bool_t turbo;\n"
        "    ig_sig_str_t  summary_txt;\n"
        "    ig_sig_str_t  inc_label;\n"
        "} app_state_t;\n"
        "\n"
        "static void compute_summary(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
        "    app_state_t *s = (app_state_t *)ud;\n"
        "    ig_str_fmt(out, \"Clicks: %d  |  Energy: %d%%  |  %s\",\n"
        "                (int)ig_get(ctx, s->count),\n"
        "                (int)(ig_get(ctx, s->energy) * 100.0f),\n"
        "                ig_get(ctx, s->turbo) ? \"144Hz Springs\" : \"Calm\");\n"
        "}\n"
        "\n"
        "static void compute_inc_label(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
        "    app_state_t *s = (app_state_t *)ud;\n"
        "    ig_str_fmt(out, \"Increment (%d)\", (int)ig_get(ctx, s->count));\n"
        "}\n"
        "\n"
        "static void on_inc(ig_ev_t *ev, void *ud) {\n"
        "    app_state_t *s = (app_state_t *)ud;\n"
        "    ig_set(ev->ctx, s->count, ig_get(ev->ctx, s->count) + 1);\n"
        "    ig_toast_push(ig_win_toasts(ev->ctx, s->win), \"Counter updated\", IG_TONE_SUCCESS, 1500u);\n"
        "}\n", fp);
    write_on_theme(fp);
    fprintf(fp,
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    app_state_t *s = (app_state_t *)ig_scope_alloc(ctx, sizeof(app_state_t));\n"
        "    if (!s) return;\n"
        "    s->win         = win;\n"
        "    s->count       = ig_tsig_i32(ctx, 1);\n"
        "    s->energy      = ig_tsig_f32(ctx, 0.72f);\n"
        "    s->turbo       = ig_tsig_bool(ctx, true);\n"
        "    s->summary_txt = ig_tmemo_str(ctx, compute_summary, s);\n"
        "    s->inc_label   = ig_tmemo_str(ctx, compute_inc_label, s);\n"
        "    (void)ig_win_inspector(ctx, win);\n"
        "\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,\n"
        "                        .pad = ig_pad_rem(1.0f), .scroll_y = true, .auto_gutter = true },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"%s\",\n"
        "        }) {\n"
        "            IG_CARD(&(ig_card_t){\n"
        "                .title = \"%s\", .badge = \"" IGNI_VERSION_TAG "\",\n"
        "                .max_w = ig_rem(32.0f), .elev = IG_ELEV_2,\n"
        "            }) {\n"
        "                IG_TEXT_BIND(s->summary_txt.sig, &(ig_text_t){ .role = IG_TYPE_H3, .wrap = true });\n"
        "                IG_SLIDER(&(ig_slider_t){ .label = \"Energy\", .value = s->energy.sig });\n"
        "                IG_TOGGLE_SWITCH(&(ig_switch_t){\n"
        "                    .label = \"Turbo Springs\", .sublabel = \"144Hz GPU transforms\", .checked = s->turbo.sig,\n"
        "                });\n"
        "                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .wrap = true }) {\n"
        "                    IG_BUTTON(&(ig_btn_t){\n"
        "                        .label_sig = s->inc_label.sig, .a11y_label = \"Increment\",\n"
        "                        .icon = IG_ICON_PLUS, .variant = IG_BTN_SOLID,\n"
        "                        .on_click = on_inc, .ud = s,\n"
        "                    });\n"
        "                    IG_BUTTON(&(ig_btn_t){\n"
        "                        .label = \"Toggle Theme\", .icon = IG_ICON_SUN_MOON,\n"
        "                        .variant = IG_BTN_SURFACE, .on_click = on_theme,\n"
        "                    });\n"
        "                }\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n",
        app_name, app_name);
    write_app_footer(fp, app_name, "", 640, 480);
}

static void write_dashboard_main(FILE *fp, const char *app_name) {
    fputs(
        "#include <igni/igni.h>\n"
        "\n"
        "typedef struct {\n"
        "    ig_win_t     win;\n"
        "    ig_sig_i32_t tab;\n"
        "    ig_sig_f32_t cpu_load;\n"
        "    ig_sig_f32_t mem_load;\n"
        "    ig_sig_i32_t sample_ver;\n"
        "    ig_sig_str_t cpu_txt;\n"
        "    ig_sig_str_t mem_txt;\n"
        "    float        samples[16];\n"
        "} dash_state_t;\n"
        "\n"
        "static void fmt_cpu(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    ig_str_fmt(out, \"%d%%\", (int)(ig_get(ctx, s->cpu_load) * 100.0f));\n"
        "}\n"
        "\n"
        "static void fmt_mem(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    ig_str_fmt(out, \"%d%%\", (int)(ig_get(ctx, s->mem_load) * 100.0f));\n"
        "}\n"
        "\n"
        "static void on_sample(ig_ev_t *ev, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    int32_t v = ig_get(ev->ctx, s->sample_ver) + 1;\n"
        "    float next_cpu = 0.25f + (float)((v * 17) % 60) * 0.01f;\n"
        "    float next_mem = 0.40f + (float)((v * 11) % 45) * 0.01f;\n"
        "    for (int i = 0; i < 15; i++) s->samples[i] = s->samples[i + 1];\n"
        "    s->samples[15] = next_cpu;\n"
        "    IG_BATCH(ev->ctx) {\n"
        "        ig_set(ev->ctx, s->cpu_load, next_cpu);\n"
        "        ig_set(ev->ctx, s->mem_load, next_mem);\n"
        "        ig_set(ev->ctx, s->sample_ver, v);\n"
        "    }\n"
        "}\n", fp);
    write_on_theme(fp);
    fprintf(fp,
        "static void mount_overview(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    IG_MOUNT(ctx, parent) {\n"
        "        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true }) {\n"
        "            IG_GRID(&(ig_grid_t){ .cols = \"repeat(auto-fit, minmax(13rem, 1fr))\", .gap = ig_rem(0.75f) }) {\n"
        "                IG_CARD(&(ig_card_t){ .title = \"CPU Load\", .elev = IG_ELEV_1 }) {\n"
        "                    IG_TEXT_BIND(s->cpu_txt.sig, &(ig_text_t){ .role = IG_TYPE_H2 });\n"
        "                    IG_PROGRESS_BAR(&(ig_progress_t){ .label = \"Utilization\", .value = s->cpu_load.sig, .tone = IG_TONE_ACCENT });\n"
        "                }\n"
        "                IG_CARD(&(ig_card_t){ .title = \"Memory\", .elev = IG_ELEV_1 }) {\n"
        "                    IG_TEXT_BIND(s->mem_txt.sig, &(ig_text_t){ .role = IG_TYPE_H2 });\n"
        "                    IG_PROGRESS_BAR(&(ig_progress_t){ .label = \"Resident\", .value = s->mem_load.sig, .tone = IG_TONE_SUCCESS });\n"
        "                }\n"
        "                IG_CARD(&(ig_card_t){ .title = \"Throughput\", .elev = IG_ELEV_1 }) {\n"
        "                    IG_SPARKLINE(&(ig_sparkline_t){\n"
        "                        .samples = s->samples, .count = 16u, .version_sig = s->sample_ver.sig,\n"
        "                        .area_fill = true, .w = ig_pct(100.0f), .h = ig_rem(4.0f),\n"
        "                        .a11y_label = \"CPU trend sparkline\",\n"
        "                    });\n"
        "                }\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "static void mount_details(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    dash_state_t *s = (dash_state_t *)ud;\n"
        "    IG_MOUNT(ctx, parent) {\n"
        "        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true }) {\n"
        "            IG_CARD(&(ig_card_t){ .title = \"System Telemetry\", .elev = IG_ELEV_1 }) {\n"
        "                IG_KV_ROW(&(ig_kv_row_t){ .key = \"CPU\", .value_sig = s->cpu_txt.sig, .tone = IG_TONE_ACCENT });\n"
        "                IG_KV_ROW(&(ig_kv_row_t){ .key = \"Memory\", .value_sig = s->mem_txt.sig, .tone = IG_TONE_SUCCESS });\n"
        "                IG_KV_ROW(&(ig_kv_row_t){ .key = \"Engine\", .value = \"Igni " IGNI_VERSION_TAG "\" });\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    dash_state_t *s = (dash_state_t *)ig_scope_alloc(ctx, sizeof(dash_state_t));\n"
        "    if (!s) return;\n"
        "    s->win        = win;\n"
        "    s->tab        = ig_tsig_i32(ctx, 0);\n"
        "    s->cpu_load   = ig_tsig_f32(ctx, 0.38f);\n"
        "    s->mem_load   = ig_tsig_f32(ctx, 0.54f);\n"
        "    s->sample_ver = ig_tsig_i32(ctx, 1);\n"
        "    s->cpu_txt    = ig_tmemo_str(ctx, fmt_cpu, s);\n"
        "    s->mem_txt    = ig_tmemo_str(ctx, fmt_mem, s);\n"
        "    for (int i = 0; i < 16; i++) s->samples[i] = 0.25f + (float)(i %% 5) * 0.12f;\n"
        "    (void)ig_win_inspector(ctx, win);\n"
        "\n"
        "    static const char *const k_tabs[] = { \"Overview\", \"Details\" };\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.75f),\n"
        "                        .pad = ig_pad_rem(1.0f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"%s dashboard\",\n"
        "        }) {\n"
        "            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.5f) }) {\n"
        "                IG_TEXT(\"%s\", &(ig_text_t){ .role = IG_TYPE_H2, .overflow = IG_TEXT_ELLIPSIS });\n"
        "                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {\n"
        "                    IG_BUTTON(&(ig_btn_t){ .label = \"Sample\", .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID, .on_click = on_sample, .ud = s });\n"
        "                    IG_BUTTON(&(ig_btn_t){ .label = \"Theme\", .icon = IG_ICON_SUN_MOON, .variant = IG_BTN_SURFACE, .on_click = on_theme });\n"
        "                }\n"
        "            }\n"
        "            IG_TABS(&(ig_tabs_t){ .labels = k_tabs, .count = 2u, .active = s->tab.sig, .a11y_label = \"Dashboard tabs\" });\n"
        "            IG_SWITCH(s->tab.sig) {\n"
        "                IG_MATCH(0, mount_overview, s);\n"
        "                IG_MATCH(1, mount_details,  s);\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n",
        app_name, app_name);
    write_app_footer(fp, app_name, " — Dashboard", 960, 640);
}

static void write_editor_main(FILE *fp, const char *app_name) {
    fputs(
        "#include <igni/igni.h>\n"
        "#include <stdio.h>\n"
        "\n"
        "typedef struct {\n"
        "    ig_win_t     win;\n"
        "    ig_doc_t     doc;\n"
        "    ig_sig_f32_t split_ratio;\n"
        "    ig_sig_str_t stats_txt;\n"
        "} editor_state_t;\n"
        "\n"
        "static void update_stats(ig_ctx_t *ctx, editor_state_t *s) {\n"
        "    char buf[96];\n"
        "    snprintf(buf, sizeof(buf), \"Lines: %u  |  Bytes: %u\",\n"
        "             ig_doc_line_count(ctx, s->doc), ig_doc_len(ctx, s->doc));\n"
        "    ig_set(ctx, s->stats_txt, buf);\n"
        "}\n"
        "\n"
        "static void on_doc_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {\n"
        "    (void)doc;\n"
        "    update_stats(ctx, (editor_state_t *)ud);\n"
        "}\n"
        "\n"
        "static void on_undo(ig_ev_t *ev, void *ud) {\n"
        "    editor_state_t *s = (editor_state_t *)ud;\n"
        "    if (ig_doc_undo(ev->ctx, s->doc)) update_stats(ev->ctx, s);\n"
        "}\n"
        "\n"
        "static void on_redo(ig_ev_t *ev, void *ud) {\n"
        "    editor_state_t *s = (editor_state_t *)ud;\n"
        "    if (ig_doc_redo(ev->ctx, s->doc)) update_stats(ev->ctx, s);\n"
        "}\n", fp);
    write_on_theme(fp);
    fprintf(fp,
        "static void mount_kv(ig_ctx_t *ctx, const char *k, const char *v, ig_sig_t vsig, ig_color_tok_t fg) {\n"
        "    IG_MOUNT(ctx, ig_builder_parent(ctx)) {\n"
        "        IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN, .wrap = true, .gap = ig_rem(0.4f) }) {\n"
        "            IG_TEXT(k, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS });\n"
        "            if (v) IG_TEXT(v, &(ig_text_t){ .fg_tok = fg, .overflow = IG_TEXT_ELLIPSIS });\n"
        "            else   IG_TEXT_BIND(vsig, &(ig_text_t){ .fg_tok = fg, .overflow = IG_TEXT_ELLIPSIS });\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "static void mount_doc_info(ig_ctx_t *ctx, editor_state_t *s, bool fill_pane) {\n"
        "    IG_MOUNT(ctx, ig_builder_parent(ctx)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .fill = fill_pane, .w = ig_pct(100.0f), .dir = IG_DIR_COL, .gap = ig_rem(0.45f),\n"
        "                        .pad = ig_pad_rem(0.75f), .scroll_y = fill_pane, .auto_gutter = fill_pane },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,\n"
        "                        .radius_rem = 0.5f, .elev = IG_ELEV_1, .inner_rim = 0.145f },\n"
        "        }) {\n"
        "            IG_TEXT(\"Document\", &(ig_text_t){ .role = IG_TYPE_H3, .overflow = IG_TEXT_ELLIPSIS });\n"
        "            mount_kv(ctx, \"File\", \"main.c\", IG_SIG_NULL, IG_TOK_FG_PRIMARY);\n"
        "            mount_kv(ctx, \"Buffer\", NULL, s->stats_txt.sig, IG_TOK_ACCENT);\n"
        "        }\n"
        "    }\n"
        "}\n"
        "\n"
        "static void mount_code_ed(ig_ctx_t *ctx, editor_state_t *s, const char *label) {\n"
        "    IG_MOUNT(ctx, ig_builder_parent(ctx)) {\n"
        "        IG_CODE_EDITOR(&(ig_editor_t){\n"
        "            .doc = s->doc, .lang = IG_LANG_C11, .line_numbers = true,\n"
        "            .fill = true, .a11y_label = label, .on_change = on_doc_change, .ud = s,\n"
        "        });\n"
        "    }\n"
        "}\n"
        "\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    editor_state_t *s = (editor_state_t *)ig_scope_alloc(ctx, sizeof(editor_state_t));\n"
        "    if (!s) return;\n"
        "    s->win         = win;\n"
        "    s->split_ratio = ig_tsig_f32(ctx, 0.28f);\n"
        "    s->stats_txt   = ig_tsig_str(ctx, \"Lines: 1  |  Bytes: 0\");\n"
        "    s->doc         = ig_doc_create(ctx,\n"
        "        \"#include <igni/igni.h>\\n\\n\"\n"
        "        \"/* Pure ISO C11 Gap-Buffer Code Editor */\\n\"\n"
        "        \"int add(int a, int b) {\\n    return a + b;\\n}\\n\");\n"
        "    update_stats(ctx, s);\n"
        "    (void)ig_win_inspector(ctx, win);\n"
        "\n"
        "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "        IG_BOX(&(ig_box_t){\n"
        "            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.6f), .pad = ig_pad_rem(0.75f) },\n"
        "            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },\n"
        "            .role   = IG_A11Y_ROLE_REGION, .a11y_label = \"%s editor\",\n"
        "        }) {\n"
        "            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.5f) }) {\n"
        "                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_y = IG_CENTER }) {\n"
        "                    IG_TEXT(\"%s\", &(ig_text_t){ .role = IG_TYPE_H3, .overflow = IG_TEXT_ELLIPSIS });\n"
        "                    IG_BADGE(&(ig_badge_t){ .text = \"C11\", .tone = IG_TONE_ACCENT });\n"
        "                }\n"
        "                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.4f), .wrap = true }) {\n"
        "                    IG_BUTTON(&(ig_btn_t){ .label = \"Undo\", .variant = IG_BTN_SURFACE, .on_click = on_undo, .ud = s });\n"
        "                    IG_BUTTON(&(ig_btn_t){ .label = \"Redo\", .variant = IG_BTN_SURFACE, .on_click = on_redo, .ud = s });\n"
        "                    IG_BUTTON(&(ig_btn_t){ .label = \"Theme\", .icon = IG_ICON_SUN_MOON, .variant = IG_BTN_GHOST, .on_click = on_theme });\n"
        "                }\n"
        "            }\n"
        "            IG_BOX(&(ig_box_t){ .layout = { .fill = true, .dir = IG_DIR_COL, .show_from_bp = IG_FROM_BP(IG_BP_MD) } }) {\n"
        "                ig_split_nodes_t sp = IG_SPLIT_PANE(&(ig_split_pane_t){\n"
        "                    .ratio = s->split_ratio.sig, .min_ratio = 0.20f, .max_ratio = 0.45f,\n"
        "                    .fill = true, .a11y_label = \"Workspace split\",\n"
        "                });\n"
        "                IG_INTO(sp.pane_a) { mount_doc_info(ctx, s, true); }\n"
        "                IG_INTO(sp.pane_b) { mount_code_ed(ctx, s, \"C11 source editor\"); }\n"
        "            }\n"
        "            IG_BOX(&(ig_box_t){ .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.55f), .show_until_bp = IG_UNTIL_BP(IG_BP_SM) } }) {\n"
        "                mount_doc_info(ctx, s, false);\n"
        "                mount_code_ed(ctx, s, \"Compact C11 source editor\");\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n",
        app_name, app_name);
    write_app_footer(fp, app_name, " — Code Editor", 960, 640);
}

static void write_makefile(FILE *fp, const char *app_name, const char *igni_dir) {
    fprintf(fp,
        "# Igni " IGNI_VERSION_TAG " Project — %s\n"
        "CC         ?= gcc\n"
        "CLANG      ?= clang\n"
        "PKG_CONF   ?= pkg-config\n"
        "IGNI_DIR   ?= %s\n"
        "IGNI_BIN   ?= $(shell [ -x \"$(IGNI_DIR)/bin/igni\" ] && echo \"$(IGNI_DIR)/bin/igni\" || command -v igni 2>/dev/null || echo igni)\n"
        "WASM_LD    ?= $(shell command -v wasm-ld || { S=$$(rustc --print sysroot 2>/dev/null); [ -x \"$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld\" ] && echo \"$$S/lib/rustlib/x86_64-unknown-linux-gnu/bin/rust-lld -flavor wasm\"; })\n"
        "\n"
        "APP        := %s\n"
        "STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes\n"
        "WL_PKGS    := wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng\n"
        "WL_CFLAGS  := $(shell $(PKG_CONF) --cflags $(WL_PKGS) 2>/dev/null)\n"
        "WL_LIBS    := $(shell $(PKG_CONF) --libs $(WL_PKGS) 2>/dev/null) -lm -ldl\n"
        "\n"
        "HAS_IGNI_PC := $(shell $(PKG_CONF) --exists igni 2>/dev/null && echo 1 || echo 0)\n"
        "ifeq ($(HAS_IGNI_PC),1)\n"
        "IGNI_CFLAGS := $(shell $(PKG_CONF) --cflags igni)\n"
        "IGNI_LIBS   := $(shell $(PKG_CONF) --libs igni)\n"
        "else ifneq ($(wildcard $(IGNI_DIR)/lib/libigni.a),)\n"
        "IGNI_CFLAGS := -I$(IGNI_DIR)/include -I$(IGNI_DIR)/include/igni/core $(WL_CFLAGS)\n"
        "IGNI_LIBS   := $(IGNI_DIR)/lib/libigni.a $(WL_LIBS)\n"
        "else\n"
        "IGNI_CFLAGS := -I$(IGNI_DIR)/include -I$(IGNI_DIR)/include/igni/core $(WL_CFLAGS)\n"
        "IGNI_LIBS   := $(IGNI_DIR)/build/libigni_native.a $(IGNI_DIR)/build/libigni_core.a $(WL_LIBS)\n"
        "endif\n"
        "\n"
        "HAS_CLANG_LLD := $(shell echo 'int main(void){return 0;}' | $(CLANG) -x c - -Oz -flto -fuse-ld=lld -Wl,--icf=safe -mllvm -enable-machine-outliner -Wl,-mllvm,-enable-machine-outliner -o /dev/null 2>/dev/null && echo 1 || echo 0)\n"
        "ifeq ($(HAS_CLANG_LLD),1)\n"
        "REL_CC      := $(CLANG)\n"
        "REL_FLAGS   := -Oz -flto -ffunction-sections -fdata-sections -fvisibility=hidden \\\n"
        "               -fno-asynchronous-unwind-tables -fno-unwind-tables -fmerge-all-constants \\\n"
        "               -mllvm -enable-machine-outliner -DIG_NO_CTL\n"
        "REL_LDFLAGS := -Oz -flto -fuse-ld=lld -Wl,--gc-sections -Wl,--as-needed -Wl,--build-id=none \\\n"
        "               -Wl,--icf=safe -Wl,-mllvm,-enable-machine-outliner -s\n"
        "else\n"
        "REL_CC      := $(CC)\n"
        "REL_FLAGS   := -Oz -flto=auto -ffunction-sections -fdata-sections -fvisibility=hidden \\\n"
        "               -fno-asynchronous-unwind-tables -fno-unwind-tables -fmerge-all-constants -DIG_NO_CTL\n"
        "REL_LDFLAGS := -Oz -flto=auto -Wl,--gc-sections -Wl,--as-needed -Wl,--build-id=none -s\n"
        "endif\n"
        "WASM_CFLAGS := --target=wasm32 -std=c11 -Oz -flto -ffunction-sections -fdata-sections \\\n"
        "               -fmerge-all-constants -nostdlib -fno-builtin -ffreestanding $(STRICT_C11)\n"
        "WASM_OPT_FLAGS := -Oz --enable-bulk-memory --enable-sign-ext --enable-nontrapping-float-to-int \\\n"
        "                  --enable-mutable-globals --enable-multivalue --enable-reference-types\n"
        "IGNI_WASM_DIR := $(if $(wildcard $(IGNI_DIR)/share/igni/wasm/wasm_core_unity.o),$(IGNI_DIR)/share/igni/wasm,$(if $(wildcard $(IGNI_DIR)/build/wasm/wasm_core_unity.o),$(IGNI_DIR)/build/wasm,))\n"
        "IGNI_WASM_INC := $(firstword $(wildcard $(IGNI_DIR)/share/igni/wasm/wasm_libc $(IGNI_DIR)/include/igni/backends/wasm/wasm_libc $(IGNI_DIR)/src/backends/wasm/wasm_libc))\n"
        "IGNI_HOST_JS  := $(firstword $(wildcard $(IGNI_DIR)/share/igni/wasm/igni_host.js $(IGNI_DIR)/site/igni_host.js))\n"
        "IGNI_SHADERS  := $(firstword $(wildcard $(IGNI_DIR)/share/igni/wasm/shaders $(IGNI_DIR)/shaders))\n"
        "\n"
        ".PHONY: all release wasm lint verify audit clean\n"
        "\n"
        "all: $(APP)\n"
        "\n"
        "$(APP): main.c\n"
        "\t$(CC) $(STRICT_C11) -O2 -g $(IGNI_CFLAGS) main.c -o $@ $(IGNI_LIBS)\n"
        "\n"
        "release: $(APP)-release\n"
        "\n"
        "$(APP)-release: main.c\n"
        "\t$(REL_CC) $(STRICT_C11) $(REL_FLAGS) $(IGNI_CFLAGS) main.c $(REL_LDFLAGS) -o $@ $(IGNI_LIBS)\n"
        "\n"
        "wasm: $(APP).wasm\n"
        "\t@if [ -n \"$(IGNI_HOST_JS)\" ]; then cp -f \"$(IGNI_HOST_JS)\" ./igni_host.js; fi\n"
        "\t@if [ -n \"$(IGNI_SHADERS)\" ]; then mkdir -p shaders/webgpu shaders/webgl2 && cp -f \"$(IGNI_SHADERS)\"/webgpu/*.wgsl shaders/webgpu/ && cp -f \"$(IGNI_SHADERS)\"/webgl2/*.vert \"$(IGNI_SHADERS)\"/webgl2/*.frag shaders/webgl2/; fi\n"
        "\n"
        "$(APP).wasm: main.c\n"
        "\t@test -n \"$(WASM_LD)\" || { echo \"ERROR: wasm-ld / rust-lld not found\"; exit 1; }\n"
        "\t@test -n \"$(IGNI_WASM_DIR)\" || { echo \"ERROR: Igni WASM objects missing in $(IGNI_DIR)/share/igni/wasm or build/wasm\"; exit 1; }\n"
        "\t$(CLANG) $(WASM_CFLAGS) $(if $(IGNI_WASM_INC),-I$(IGNI_WASM_INC)) \\\n"
        "\t\t-I$(IGNI_DIR)/include -I$(IGNI_DIR)/include/igni/core -c main.c -o $(APP).wasm.o\n"
        "\t$(WASM_LD) --no-entry --export-dynamic --allow-undefined --gc-sections --strip-all \\\n"
        "\t\t--compress-relocations --merge-data-segments -O2 --lto-O2 \\\n"
        "\t\t-z stack-size=1048576 --initial-memory=25165824 --max-memory=67108864 \\\n"
        "\t\t$(IGNI_WASM_DIR)/wasm_libc.o $(IGNI_WASM_DIR)/wasm_core_unity.o \\\n"
        "\t\t$(IGNI_WASM_DIR)/wasm_backend.o $(APP).wasm.o $(wildcard $(IGNI_WASM_DIR)/libigni_wasm_os.a) -o $@\n"
        "\t@if command -v wasm-opt >/dev/null 2>&1; then wasm-opt $(WASM_OPT_FLAGS) \"$@\" -o \"$@.opt\" && mv \"$@.opt\" \"$@\"; fi\n"
        "\n"
        "lint:\n"
        "\t$(IGNI_BIN) lint --json main.c\n"
        "\n"
        "verify: $(APP)\n"
        "\t$(IGNI_BIN) verify --bin ./$(APP) --view \"default:\" \\\n"
        "\t\t--viewports 310x620,450x540,760x620,1280x760 --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light\n"
        "\n"
        "audit: $(APP)\n"
        "\t$(IGNI_BIN) audit --bin ./$(APP) --size 1280x760 --json\n"
        "\n"
        "clean:\n"
        "\trm -rf $(APP) $(APP)-release $(APP).wasm $(APP).wasm.o igni_host.js shaders\n",
        app_name, igni_dir, app_name);
}

static void write_index_html(FILE *fp, const char *app_name) {
    fprintf(fp,
        "<!DOCTYPE html>\n"
        "<html lang=\"en\">\n"
        "<head>\n"
        "  <meta charset=\"utf-8\" />\n"
        "  <meta name=\"viewport\" content=\"width=device-width, initial-scale=1, viewport-fit=cover\" />\n"
        "  <title>%s — Igni</title>\n"
        "  <link rel=\"modulepreload\" href=\"./igni_host.js\" />\n"
        "  <link rel=\"preload\" href=\"./%s.wasm\" as=\"fetch\" crossorigin fetchpriority=\"high\" />\n"
        "  <link rel=\"icon\" href=\"data:,\" />\n"
        "  <style>\n"
        "    * { box-sizing: border-box; margin: 0; padding: 0; }\n"
        "    html, body { width: 100%%; height: 100%%; height: 100dvh; overflow: hidden; overscroll-behavior: none; background: #0b0e13; }\n"
        "    #igni-main { position: fixed; inset: 0; width: 100%%; height: 100%%; overflow: hidden; }\n"
        "    #igni-canvas { display: block; width: 100%%; height: 100%%; outline: none; touch-action: none; }\n"
        "    .ig-a11y-overlay { position: fixed; inset: 0; width: 100%%; height: 100%%; pointer-events: none; overflow: hidden; margin: 0; padding: 0; border: 0; }\n"
        "    #igni-status { position: fixed; right: 12px; bottom: 10px; font: 500 12px/1 system-ui, sans-serif; color: #f1f3fa; background: #191c21; border: 1px solid rgba(255,255,255,0.12); padding: 6px 10px; border-radius: 6px; pointer-events: none; transition: opacity 0.25s ease; }\n"
        "    #igni-status.ready { opacity: 0; visibility: hidden; }\n"
        "  </style>\n"
        "</head>\n"
        "<body>\n"
        "  <main id=\"igni-main\" aria-label=\"%s\">\n"
        "    <canvas id=\"igni-canvas\" tabindex=\"0\" aria-label=\"%s interactive canvas\" aria-owns=\"ig-a11y-root\"></canvas>\n"
        "    <div id=\"ig-a11y-root\" class=\"ig-a11y-overlay\"></div>\n"
        "    <div id=\"igni-status\" role=\"status\" aria-live=\"polite\">Loading %s…</div>\n"
        "  </main>\n"
        "  <script type=\"module\">\n"
        "    import { mountIgni } from \"./igni_host.js\";\n"
        "    const canvas = document.getElementById(\"igni-canvas\");\n"
        "    const status = document.getElementById(\"igni-status\");\n"
        "    try {\n"
        "      const app = await mountIgni(canvas, { wasmUrl: \"./%s.wasm\", shadersUrl: \"./shaders\" });\n"
        "      status.textContent = `%s · Igni · ${app.renderer}`;\n"
        "      status.classList.add(\"ready\");\n"
        "    } catch (err) {\n"
        "      status.textContent = `Boot failed: ${err.message}`;\n"
        "      console.error(err);\n"
        "    }\n"
        "  </script>\n"
        "</body>\n"
        "</html>\n",
        app_name, app_name, app_name, app_name, app_name, app_name, app_name);
}

static bool has_igni_headers(const char *prefix) {
    char p[640];
    snprintf(p, sizeof(p), "%.500s/include/igni/igni.h", prefix);
    return access(p, R_OK) == 0;
}

static void detect_igni_prefix(char *out, size_t cap) {
    char exe[512];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1u);
    if (n > 0) {
        exe[n] = '\0';
        /* Walk up from <prefix>/bin/igni or <prefix>/bin/musl/igni */
        for (int up = 0; up < 3; up++) {
            char *slash = strrchr(exe, '/');
            if (!slash || slash == exe) break;
            *slash = '\0';
            if (has_igni_headers(exe)) {
                snprintf(out, cap, "%s", exe);
                return;
            }
        }
    }
    char cwd[512] = ".";
    if (!getcwd(cwd, sizeof(cwd))) snprintf(cwd, sizeof(cwd), ".");
    snprintf(out, cap, "%s", cwd);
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
        unsigned char c = (unsigned char)*p;
        if (isalnum(c) || c == '_' || (c == '-' && pos > 0u)) out[pos++] = (char)c;
        else out[pos++] = '_';
    }
    out[pos] = '\0';
    if (!is_valid_app_name(out)) {
        snprintf(out, cap, "%s", (fallback && is_valid_app_name(fallback)) ? fallback : "app");
    }
}

int igni_cmd_init(int argc, char **argv) {
    const char *pos[2]     = { NULL, NULL };
    int         npos       = 0;
    const char *tmpl       = "hello";
    bool        tmpl_set   = false;
    const char *out_dir    = NULL;
    const char *igni_dir = NULL;
    bool        json       = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--template") == 0 && i + 1 < argc) {
            tmpl = argv[++i];
            tmpl_set = true;
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_dir = argv[++i];
        } else if (strcmp(argv[i], "--igni-dir") == 0 && i + 1 < argc) {
            igni_dir = argv[++i];
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage:\n"
                   "  igni init <hello|dashboard|editor> <dir> [--igni-dir <path>] [--json]\n"
                   "  igni init <app-name> [--template hello|dashboard|editor] "
                   "[--out <dir>] [--igni-dir <path>] [--json]\n");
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
    } else if (npos == 1 && tmpl_set && !out_dir && strchr(pos[0], '/') != NULL) {
        out_dir = pos[0];
        derive_app_name_from_dir(out_dir, tmpl, derived_name, sizeof(derived_name));
        app_name = derived_name;
    } else if (npos >= 1) {
        app_name = pos[0];
        if (npos == 2 && !out_dir) out_dir = pos[1];
    }

    if (!app_name || !app_name[0]) {
        init_emit_error(json, "<hello|dashboard|editor> <dir> or <app-name> is required");
        return 2;
    }
    if (!is_known_template(tmpl)) {
        init_emit_error(json, "unknown template (expected hello|dashboard|editor)");
        return 2;
    }
    if (!is_valid_app_name(app_name)) {
        init_emit_error(json, "invalid app name (allowed: [A-Za-z0-9_-])");
        return 2;
    }
    char detected_igni[512];
    if (igni_dir) {
        if (!is_safe_make_path(igni_dir)) {
            init_emit_error(json, "invalid --igni-dir (contains forbidden Make/shell metacharacters or control characters)");
            return 2;
        }
        int id_n = snprintf(detected_igni, sizeof(detected_igni), "%s", igni_dir);
        if (id_n < 0 || (size_t)id_n >= sizeof(detected_igni)) {
            init_emit_error(json, "--igni-dir path too long");
            return 2;
        }
    } else {
        detect_igni_prefix(detected_igni, sizeof(detected_igni));
        if (!is_safe_make_path(detected_igni)) {
            init_emit_error(json, "detected Igni path contains forbidden Make/shell metacharacters or control characters");
            return 2;
        }
    }

    char target_dir[512];
    int td_n = (out_dir && out_dir[0])
        ? snprintf(target_dir, sizeof(target_dir), "%s", out_dir)
        : snprintf(target_dir, sizeof(target_dir), "./%s", app_name);
    if (td_n < 0 || (size_t)td_n >= sizeof(target_dir)) {
        init_emit_error(json, "target directory path too long");
        return 2;
    }

    if (!mkdir_p(target_dir)) {
        init_emit_error(json, "failed to create target directory");
        return 1;
    }

    char main_path[sizeof(target_dir) + 64u];
    char mk_path[sizeof(target_dir) + 64u];
    char html_path[sizeof(target_dir) + 64u];
    char gi_path[sizeof(target_dir) + 64u];
    int n_main = snprintf(main_path, sizeof(main_path), "%s/main.c", target_dir);
    int n_mk   = snprintf(mk_path,   sizeof(mk_path),   "%s/Makefile", target_dir);
    int n_html = snprintf(html_path, sizeof(html_path), "%s/index.html", target_dir);
    int n_gi   = snprintf(gi_path,   sizeof(gi_path),   "%s/.gitignore", target_dir);
    if (n_main < 0 || (size_t)n_main >= sizeof(main_path) ||
        n_mk   < 0 || (size_t)n_mk   >= sizeof(mk_path)   ||
        n_html < 0 || (size_t)n_html >= sizeof(html_path) ||
        n_gi   < 0 || (size_t)n_gi   >= sizeof(gi_path)) {
        init_emit_error(json, "target file path too long");
        return 2;
    }

    FILE *fm = fopen(main_path, "wb");
    if (!fm) {
        init_emit_error(json, "failed to open main.c for writing");
        return 1;
    }
    if (strcmp(tmpl, "dashboard") == 0)   write_dashboard_main(fm, app_name);
    else if (strcmp(tmpl, "editor") == 0) write_editor_main(fm, app_name);
    else                                  write_hello_main(fm, app_name);
    fclose(fm);

    FILE *fmk = fopen(mk_path, "wb");
    if (!fmk) {
        init_emit_error(json, "failed to open Makefile for writing");
        return 1;
    }
    write_makefile(fmk, app_name, detected_igni);
    fclose(fmk);

    FILE *fhtml = fopen(html_path, "wb");
    if (!fhtml) {
        init_emit_error(json, "failed to open index.html for writing");
        return 1;
    }
    write_index_html(fhtml, app_name);
    fclose(fhtml);

    FILE *fgi = fopen(gi_path, "wb");
    bool gi_ok = false;
    if (fgi) {
        fprintf(fgi, "%s\n%s-release\n%s.wasm\n%s.wasm.o\nigni_host.js\nshaders/\n*.o\n",
                app_name, app_name, app_name, app_name);
        gi_ok = (fclose(fgi) == 0);
    }
    if (!gi_ok) {
        init_emit_error(json, "failed to write .gitignore");
        return 1;
    }

    if (json) {
        const char *kv[4][2] = {
            { "app", app_name }, { "template", tmpl },
            { "dir", target_dir }, { "igni_dir", detected_igni },
        };
        fputs("{\"ok\":true", stdout);
        for (int i = 0; i < 4; i++) {
            fprintf(stdout, ",\"%s\":", kv[i][0]);
            init_json_escape_fputs(stdout, kv[i][1]);
        }
        fputs(",\"files\":[\"main.c\",\"Makefile\",\"index.html\",\".gitignore\"]}\n", stdout);
    } else {
        printf("Scaffolded Igni " IGNI_VERSION_TAG " project '%s' (%s) in %s\n"
               "  Next: cd %s && make && make lint && make audit\n",
               app_name, tmpl, target_dir, target_dir);
    }
    return 0;
}
