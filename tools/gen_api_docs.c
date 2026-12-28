/*
 * tools/gen_api_docs.c — Pure ISO C11 Auto-Generated API Reference Extractor
 *
 * Parses public headers under include/igni/core/, igni.h, and short.h to emit
 * examples/flagship_site/site_api_data.h with exact C11 signatures, parameters,
 * header paths, categories, chapter links, descriptions, and related symbols.
 *
 * Zero Python, zero external dependencies, <200 ms compile, <5 ms runtime.
 *
 * Usage:
 *   bin/gen_api_docs [--root <dir>] [--out <path>] [--check]
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SYMS      2048
#define MAX_PARAMS    6
#define MAX_SIG_LEN   384
#define MAX_DESC_LEN  280
#define MAX_NAME_LEN  80
#define MAX_TYPE_LEN  80
#define MAX_HDR_LEN   80

typedef enum {
    KIND_FUNC  = 0,
    KIND_MACRO = 1,
    KIND_TYPE  = 2
} api_kind_t;

typedef struct {
    char name[MAX_NAME_LEN];
    char type[MAX_TYPE_LEN];
    char desc[160];
} api_param_t;

typedef struct {
    char       name[MAX_NAME_LEN];
    api_kind_t kind;
    char       category[32];
    int        cat_order;
    char       header[MAX_HDR_LEN];
    char       header_file[48];
    char       chapter_slug[32];
    char       signature[MAX_SIG_LEN];
    char       summary[MAX_DESC_LEN];
    int        param_count;
    api_param_t params[MAX_PARAMS];
    int        related[3];
} api_sym_t;

static api_sym_t g_syms[MAX_SYMS];
static int       g_sym_count = 0;

#include "gen_api_docs_catalog.h"

/* ==================== Category & Chapter Mapping ==================== */

static int category_order(const char *cat) {
    if (strcmp(cat, "Core & Scene") == 0) return 0;
    if (strcmp(cat, "Signals")      == 0) return 1;
    if (strcmp(cat, "Layout")       == 0) return 2;
    if (strcmp(cat, "Components")   == 0) return 3;
    if (strcmp(cat, "Text")         == 0) return 4;
    if (strcmp(cat, "Rendering")    == 0) return 5;
    if (strcmp(cat, "AI & Agent")   == 0) return 6;
    return 7; /* App & Events */
}

static void default_cat_and_chapter(const char *hdr_file, const char **out_cat, const char **out_chap) {
    if (strcmp(hdr_file, "ig_types.h") == 0 || strcmp(hdr_file, "ig_scene.h") == 0 ||
        strcmp(hdr_file, "ig_temporal.h") == 0) {
        *out_cat = "Core & Scene"; *out_chap = "architecture";
    } else if (strcmp(hdr_file, "ig_signal.h") == 0) {
        *out_cat = "Signals"; *out_chap = "signals";
    } else if (strcmp(hdr_file, "ig_store.h") == 0) {
        *out_cat = "Signals"; *out_chap = "state-management";
    } else if (strcmp(hdr_file, "ig_resource.h") == 0 || strcmp(hdr_file, "ig_action.h") == 0) {
        *out_cat = "Signals"; *out_chap = "async-data";
    } else if (strcmp(hdr_file, "ig_channel.h") == 0 || strcmp(hdr_file, "ig_json.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "async-data";
    } else if (strcmp(hdr_file, "ig_collections.h") == 0) {
        *out_cat = "Signals"; *out_chap = "control-flow";
    } else if (strcmp(hdr_file, "ig_layout.h") == 0) {
        *out_cat = "Layout"; *out_chap = "layout";
    } else if (strcmp(hdr_file, "ig_builder.h") == 0 || strcmp(hdr_file, "ig_components.h") == 0 ||
               strcmp(hdr_file, "ig_datagrid.h") == 0 || strcmp(hdr_file, "ig_widgets_v4.h") == 0 ||
               strcmp(hdr_file, "ig_listitem.h") == 0) {
        *out_cat = "Components"; *out_chap = "components";
    } else if (strcmp(hdr_file, "ig_doc.h") == 0 || strcmp(hdr_file, "ig_arctext.h") == 0) {
        *out_cat = "Text"; *out_chap = "text-engine";
    } else if (strcmp(hdr_file, "ig_canvas.h") == 0 || strcmp(hdr_file, "ig_anim.h") == 0 ||
               strcmp(hdr_file, "ig_smooth.h") == 0) {
        *out_cat = "Rendering"; *out_chap = "canvas-motion";
    } else if (strcmp(hdr_file, "ig_theme.h") == 0 || strcmp(hdr_file, "ig_vector.h") == 0 ||
               strcmp(hdr_file, "ig_shader.h") == 0 || strcmp(hdr_file, "ig_shader_transpile.h") == 0 ||
               strcmp(hdr_file, "ig_render_plan.h") == 0 ||
               strcmp(hdr_file, "ig_image.h") == 0) {
        *out_cat = "Rendering"; *out_chap = "rendering";
    } else if (strcmp(hdr_file, "ig_agent.h") == 0) {
        *out_cat = "AI & Agent"; *out_chap = "components";
    } else if (strcmp(hdr_file, "ig_keymap.h") == 0 || strcmp(hdr_file, "ig_find.h") == 0 ||
               strcmp(hdr_file, "ig_gesture.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "components";
    } else if (strcmp(hdr_file, "ig_router.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "routing";
    } else if (strcmp(hdr_file, "ig_a11y.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "wcag";
    } else if (strcmp(hdr_file, "ig_backend.h") == 0 || strcmp(hdr_file, "ig_os.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "backends";
    } else if (strcmp(hdr_file, "ig_trace.h") == 0 || strcmp(hdr_file, "ig_workbench.h") == 0) {
        *out_cat = "App & Events"; *out_chap = "igni-cli";
    } else if (strcmp(hdr_file, "short.h") == 0) {
        *out_cat = "Components"; *out_chap = "short-syntax";
    } else {
        *out_cat = "App & Events"; *out_chap = "quick-start";
    }
}

/* ==================== String & Parameter Helpers ==================== */

static void trim_ws(char *s) {
    size_t len = strlen(s);
    while (len > 0u && isspace((unsigned char)s[len - 1u])) s[--len] = '\0';
    size_t st = 0u;
    while (s[st] && isspace((unsigned char)s[st])) st++;
    if (st > 0u) memmove(s, s + st, len - st + 1u);
}

static void collapse_ws(const char *src, char *dst, size_t cap) {
    size_t j = 0u;
    bool prev_sp = true;
    for (size_t i = 0u; src[i] && j + 1u < cap; i++) {
        if (isspace((unsigned char)src[i])) {
            if (!prev_sp) { dst[j++] = ' '; prev_sp = true; }
        } else {
            dst[j++] = src[i];
            prev_sp = false;
        }
    }
    while (j > 0u && dst[j - 1u] == ' ') j--;
    dst[j] = '\0';
}

#include "gen_api_docs_params.h"

static bool sym_exists(const char *name) {
    for (int i = 0; i < g_sym_count; i++) {
        if (strcmp(g_syms[i].name, name) == 0) return true;
    }
    return false;
}

static bool is_clean_doc_comment(const char *c) {
    if (!c || strlen(c) < 18u) return false;
    if (strstr(c, "====") != NULL || strstr(c, "----") != NULL) return false;
    if (strstr(c, "Layout:") != NULL && strlen(c) > 200u) return false;
    return true;
}

static void register_symbol(const char *name, api_kind_t kind, const char *hdr_file,
                            const char *signature, const char *plist, const char *doc_comment) {
    if (!name || !name[0] || g_sym_count >= MAX_SYMS) return;
    const curated_meta_t *cm = find_curated(name);
    if (!cm) return;
    if (sym_exists(name)) return;

    api_sym_t *s = &g_syms[g_sym_count++];
    memset(s, 0, sizeof(*s));
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->kind = kind;
    snprintf(s->header_file, sizeof(s->header_file), "%s", hdr_file);
    if (strcmp(hdr_file, "igni.h") == 0) {
        snprintf(s->header, sizeof(s->header), "<igni/igni.h>");
    } else if (strcmp(hdr_file, "short.h") == 0) {
        snprintf(s->header, sizeof(s->header), "<igni/short.h>");
    } else if (strncmp(hdr_file, "backends/", 9u) == 0) {
        snprintf(s->header, sizeof(s->header), "<igni/%s>", hdr_file);
    } else {
        snprintf(s->header, sizeof(s->header), "<igni/core/%s>", hdr_file);
    }

    const char *cat = NULL;
    const char *chap = NULL;
    default_cat_and_chapter(hdr_file, &cat, &chap);
    if (cm->cat_override)     cat  = cm->cat_override;
    if (cm->chapter_override) chap = cm->chapter_override;
    snprintf(s->category, sizeof(s->category), "%s", cat);
    s->cat_order = category_order(cat);
    snprintf(s->chapter_slug, sizeof(s->chapter_slug), "%s", chap);

    snprintf(s->signature, sizeof(s->signature), "%s", signature);

    char hdr_copy[MAX_HDR_LEN];
    snprintf(hdr_copy, sizeof(hdr_copy), "%s", s->header);
    /* Prefer crisp curated summary (never broken comment fragments), falling back to clean header doc */
    if (cm->fallback_desc && cm->fallback_desc[0]) {
        snprintf(s->summary, sizeof(s->summary), "%s", cm->fallback_desc);
    } else if (is_clean_doc_comment(doc_comment)) {
        snprintf(s->summary, sizeof(s->summary), "%s", doc_comment);
    } else {
        snprintf(s->summary, sizeof(s->summary), "Public Igni C11 symbol declared in %s.", hdr_copy);
    }

    if (kind == KIND_FUNC || kind == KIND_MACRO) {
        parse_param_list(s, plist);
    }
    s->related[0] = -1;
    s->related[1] = -1;
    s->related[2] = -1;
}

#include "gen_api_docs_parse.h"

/* ==================== Sorting & Related-Symbol Linking ==================== */

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static int cmp_syms(const void *a, const void *b) {
    const api_sym_t *sa = (const api_sym_t *)a;
    const api_sym_t *sb = (const api_sym_t *)b;
    if (sa->cat_order != sb->cat_order) return sa->cat_order - sb->cat_order;
    return strcmp(sa->name, sb->name);
}

static int prefix_match_score(const char *a, const char *b) {
    int score = 0;
    while (a[score] && b[score] && a[score] == b[score]) score++;
    return score;
}

static int find_sym_idx(const char *name) {
    if (!name) return -1;
    for (int i = 0; i < g_sym_count; i++) {
        if (strcmp(g_syms[i].name, name) == 0) return i;
    }
    return -1;
}

static void link_related_symbols(void) {
    static const struct { const char *short_name; const char *canon_a; const char *canon_b; } k_short_links[] = {
        { "MOUNT",            "IG_MOUNT",             "MOUNT_WIN" },
        { "MOUNT_WIN",        "IG_MOUNT",             "ig_win_root" },
        { "INTO",             "IG_INTO",              "MOUNT" },
        { "STATE",            "ig_scope_calloc",      "ig_scope_alloc" },
        { "DIVIDER",          "IG_BOX",               "BOX" },
        { "SPACER",           "IG_SPACER",            "ROW" },
        { "APP_MAIN",         "ig_app_run",           "ig_app_desc_t" },
        { "BOX",              "IG_BOX",               "ROW" },
        { "ROW",              "IG_ROW",               "COL" },
        { "COL",              "IG_COL",               "ROW" },
        { "GRID",             "IG_GRID",              "BOX" },
        { "SCROLL",           "IG_SCROLL",            "BOX" },
        { "CARD",             "IG_CARD",              "BOX" },
        { "ACCORDION",        "IG_ACCORDION",         "CARD" },
        { "MODAL",            "IG_MODAL",             "DRAWER" },
        { "DRAWER",           "IG_DRAWER",            "MODAL" },
        { "POPOVER",          "IG_POPOVER",           "MODAL" },
        { "TEXT",             "IG_TEXT",              "TEXT_BIND" },
        { "TEXT_BIND",        "IG_TEXT_BIND",         "TEXT" },
        { "PROSE",            "IG_PROSE",             "TEXT" },
        { "ICON",             "IG_ICON",              "ICON_BUTTON" },
        { "IMAGE",            "IG_IMAGE",             "ICON" },
        { "BUTTON",           "IG_BUTTON",            "ICON_BUTTON" },
        { "ICON_BUTTON",      "IG_ICON_BUTTON",       "BUTTON" },
        { "BADGE",            "IG_BADGE",             "CARD" },
        { "CHIP_FLOW",        "IG_CHIP_FLOW",         "BADGE" },
        { "CHECKBOX",         "IG_CHECKBOX",          "TOGGLE" },
        { "TOGGLE_SWITCH",    "IG_TOGGLE_SWITCH",     "TOGGLE" },
        { "TOGGLE",           "IG_TOGGLE_SWITCH",     "SLIDER" },
        { "RADIO_GROUP",      "IG_RADIO_GROUP",       "SEGMENTED" },
        { "SLIDER",           "IG_SLIDER",            "SLIDER_V" },
        { "SLIDER_V",         "IG_SLIDER_V",          "SLIDER" },
        { "TABS",             "IG_TABS",              "SEGMENTED" },
        { "SEGMENTED",        "IG_SEGMENTED",         "TABS" },
        { "SELECT",           "IG_SELECT",            "POPOVER" },
        { "PROGRESS_BAR",     "IG_PROGRESS_BAR",      "PROGRESS_RING" },
        { "PROGRESS_RING",    "IG_PROGRESS_RING",     "PROGRESS_BAR" },
        { "BREADCRUMBS",      "IG_BREADCRUMBS",       "NAV_MENU" },
        { "NAV_MENU",         "IG_NAV_MENU",          "TABS" },
        { "TEXTFIELD",        "IG_TEXTFIELD",         "TEXTAREA" },
        { "TEXTAREA",         "IG_TEXTAREA",          "TEXTFIELD" },
        { "CODE_EDITOR",      "IG_CODE_EDITOR",       "CODE_BLOCK" },
        { "CODE_BLOCK",       "IG_CODE_BLOCK",        "SHELL_CMD" },
        { "SHELL_CMD",        "IG_SHELL_CMD",         "CODE_BLOCK" },
        { "SPLIT_PANE",       "IG_SPLIT_PANE",        "SCROLL" },
        { "KV_ROW",           "IG_KV_ROW",            "TABLE" },
        { "TABLE",            "IG_TABLE",             "VLIST" },
        { "SPARKLINE",        "IG_SPARKLINE",         "TABLE" },
        { "SHADER_CANVAS",       "IG_SHADER_CANVAS",        "ig_shader_register" },
        { "SHADER_CANVAS_IN",    "IG_SHADER_CANVAS_IN",     "SHADER_CANVAS" },
        { "SHADER_PLAYGROUND",   "IG_SHADER_PLAYGROUND",    "SHADER_CANVAS" },
        { "SHADER_PLAYGROUND_IN","IG_SHADER_PLAYGROUND_IN", "SHADER_PLAYGROUND" },
        { "VLIST",            "IG_VLIST",             "FOR" },
        { "TREE",             "IG_TREE",              "DND_LIST" },
        { "DND_LIST",         "IG_DND_LIST",          "TREE" },
        { "SHOW",             "IG_SHOW",              "SWITCH" },
        { "REACTIVE_SLOT",    "IG_REACTIVE_SLOT",     "SHOW" },
        { "SWITCH",           "IG_SWITCH",            "MATCH" },
        { "MATCH",            "IG_MATCH",             "MATCH_DEFAULT" },
        { "MATCH_DEFAULT",    "IG_MATCH_DEFAULT",     "SWITCH" },
        { "FOR",              "IG_FOR",               "VLIST" },
        { "BATCH",            "IG_BATCH",             "UNTRACK" },
        { "UNTRACK",          "IG_UNTRACK",           "BATCH" },
        { "FROM_BP",          "IG_FROM_BP",           "UNTIL_BP" },
        { "UNTIL_BP",         "IG_UNTIL_BP",          "FROM_BP" },
        { "BELOW_BP",         "IG_BELOW_BP",          "FROM_BP" },
        { "rem",              "ig_rem",               "pad_rem" },
        { "px",               "ig_px",                "rem" },
        { "pct",              "ig_pct",               "rem" },
        { "fr",               "ig_fr",                "rem" },
        { "grow",             "ig_grow",              "pct" },
        { "fit",              "ig_fit",               "grow" },
        { "pad_rem",          "ig_pad_rem",           "pad_xy_rem" },
        { "pad_xy_rem",       "ig_pad_xy_rem",        "pad_trbl_rem" },
        { "pad_trbl_rem",     "ig_pad_trbl_rem",      "pad_rem" },
        { "DATA_GRID",        "IG_DATA_GRID",         "TABLE" },
        { "SKELETON",         "IG_SKELETON",          "SPINNER" },
        { "SPINNER",          "IG_SPINNER",           "SKELETON" },
        { "ALERT",            "IG_ALERT",             "EMPTY_STATE" },
        { "EMPTY_STATE",      "IG_EMPTY_STATE",       "ALERT" },
        { "FORM_FIELD",       "IG_FORM_FIELD",        "TEXTFIELD" },
        { "COMBOBOX",         "IG_COMBOBOX",          "SELECT" },
        { "NUMBER_INPUT",     "IG_NUMBER_INPUT",      "SLIDER" },
        { "DATE_PICKER",      "IG_DATE_PICKER",       "ig_date_format_iso" },
        { "MENU_BAR",         "IG_MENU_BAR",          "NAV_MENU" },
        { "COLOR_PICKER",     "IG_COLOR_PICKER",      "POPOVER" },
        { "AVATAR",           "IG_AVATAR",            "IMAGE" },
        { "CHART",            "IG_CHART",             "SPARKLINE" },
        { "TOOL_STEP",        "IG_TOOL_STEP",         "ig_agent_add_step" },
        { "CHAT_THREAD",      "IG_CHAT_THREAD",       "ig_agent_create" },
        { "CHAT_COMPOSER",    "IG_CHAT_COMPOSER",     "CHAT_THREAD" },
        { "TEXT_SIG",         "IG_TEXT_SIG",          "TEXT_BIND" },
        { "FOR_SLICE",        "IG_FOR_SLICE",         "SLICE_AT" },
        { "SLICE_AT",         "IG_SLICE_AT",          "FOR_SLICE" },
        { "VGRID",            "IG_VGRID",             "VLIST" },
        { "LIST_ITEM",        "IG_LIST_ITEM",         "ig_selection_create" },
        { "INLINE_EDIT",      "IG_INLINE_EDIT",       "TEXTFIELD" },
        { "CANVAS_2D",        "IG_CANVAS_2D",         "ig_viewport_2d_init" },
    };
    const int n_sl = (int)(sizeof(k_short_links) / sizeof(k_short_links[0]));

    for (int i = 0; i < g_sym_count; i++) {
        int picked = 0;
        /* Seed canonical counterpart links first for <igni/short.h> aliases */
        for (int s = 0; s < n_sl && picked < 3; s++) {
            if (strcmp(g_syms[i].name, k_short_links[s].short_name) == 0) {
                int idx_a = find_sym_idx(k_short_links[s].canon_a);
                int idx_b = find_sym_idx(k_short_links[s].canon_b);
                if (idx_a >= 0 && idx_a != i && picked < 3) g_syms[i].related[picked++] = idx_a;
                if (idx_b >= 0 && idx_b != i && idx_b != idx_a && picked < 3) g_syms[i].related[picked++] = idx_b;
                break;
            }
        }
        /* Pass 1: strongest shared prefix in same header */
        for (int pass = 0; pass < 2 && picked < 3; pass++) {
            int best_idx = -1;
            int best_score = -1;
            for (int k = 0; k < 3 && picked < 3; k++) {
                best_idx = -1;
                best_score = -1;
                for (int j = 0; j < g_sym_count; j++) {
                    if (j == i) continue;
                    bool dup = false;
                    for (int p = 0; p < picked; p++) {
                        if (g_syms[i].related[p] == j) { dup = true; break; }
                    }
                    if (dup) continue;

                    bool same_hdr = (strcmp(g_syms[i].header_file, g_syms[j].header_file) == 0);
                    bool same_cat = (strcmp(g_syms[i].category, g_syms[j].category) == 0);
                    if (pass == 0 && !same_hdr) continue;
                    if (pass == 1 && !same_cat) continue;

                    int sc = prefix_match_score(g_syms[i].name, g_syms[j].name);
                    if (strcmp(g_syms[i].chapter_slug, g_syms[j].chapter_slug) == 0) sc += 4;
                    if (same_hdr) sc += 3;
                    if (sc > best_score) {
                        best_score = sc;
                        best_idx = j;
                    }
                }
                if (best_idx >= 0) {
                    g_syms[i].related[picked++] = best_idx;
                } else {
                    break;
                }
            }
        }
    }
}

/* ==================== C11 Code Generation ==================== */

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} out_buf_t;

static void ob_append(out_buf_t *b, const char *s, size_t n) {
    if (b->len + n + 1u > b->cap) {
        size_t ncap = b->cap ? b->cap * 2u : 65536u;
        while (ncap < b->len + n + 1u) ncap *= 2u;
        char *nb = (char *)realloc(b->data, ncap);
        if (!nb) return;
        b->data = nb;
        b->cap = ncap;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void ob_cstr(out_buf_t *b, const char *s) {
    ob_append(b, s, strlen(s));
}

static void ob_c_escaped(out_buf_t *b, const char *s) {
    ob_append(b, "\"", 1u);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p == '"')       ob_append(b, "\\\"", 2u);
            else if (*p == '\\') ob_append(b, "\\\\", 2u);
            else if (*p == '\n') ob_append(b, "\\n",  2u);
            else if (*p == '\r') continue;
            else if (*p == '\t') ob_append(b, " ",    1u);
            else {
                char c = (char)*p;
                ob_append(b, &c, 1u);
            }
        }
    }
    ob_append(b, "\"", 1u);
}

static void emit_header(out_buf_t *ob) {
    char line[512];
    ob_cstr(ob,
        "/* ig-lint-ok: generated data */\n"
        "/* AUTO-GENERATED by bin/gen_api_docs from include/igni/core/ headers — DO NOT EDIT BY HAND.\n"
        " * Regenerate with: make update-api-docs\n"
        " */\n"
        "#ifndef IGNI_FLAGSHIP_SITE_API_DATA_H\n"
        "#define IGNI_FLAGSHIP_SITE_API_DATA_H\n\n"
        "#include <stdint.h>\n\n"
        "typedef enum {\n"
        "    SITE_API_FUNC  = 0,\n"
        "    SITE_API_MACRO = 1,\n"
        "    SITE_API_TYPE  = 2\n"
        "} site_api_kind_t;\n\n"
        "typedef struct {\n"
        "    const char *name;\n"
        "    const char *type;\n"
        "    const char *desc;\n"
        "} site_api_param_t;\n\n"
        "typedef struct {\n"
        "    const char      *name;\n"
        "    site_api_kind_t  kind;\n"
        "    const char      *category;\n"
        "    const char      *header;\n"
        "    const char      *chapter_slug;\n"
        "    const char      *signature;\n"
        "    const char      *summary;\n"
        "    uint8_t          param_count;\n"
        "    site_api_param_t params[6];\n"
        "    int16_t          related[3];\n"
        "} site_api_sym_t;\n\n");

    snprintf(line, sizeof(line), "#define SITE_API_SYM_COUNT %uu\n\n", (unsigned)g_sym_count);
    ob_cstr(ob, line);
    ob_cstr(ob, "static const site_api_sym_t k_site_api_syms[SITE_API_SYM_COUNT] = {\n");

    for (int i = 0; i < g_sym_count; i++) {
        const api_sym_t *s = &g_syms[i];
        const char *kstr = (s->kind == KIND_MACRO) ? "SITE_API_MACRO"
                         : (s->kind == KIND_TYPE)  ? "SITE_API_TYPE"
                         : "SITE_API_FUNC";
        snprintf(line, sizeof(line), "    /* %03d */ {\n", i);
        ob_cstr(ob, line);
        ob_cstr(ob, "        .name = ");         ob_c_escaped(ob, s->name);         ob_cstr(ob, ",\n");
        snprintf(line, sizeof(line), "        .kind = %s,\n", kstr);
        ob_cstr(ob, line);
        ob_cstr(ob, "        .category = ");     ob_c_escaped(ob, s->category);     ob_cstr(ob, ",\n");
        ob_cstr(ob, "        .header = ");       ob_c_escaped(ob, s->header);       ob_cstr(ob, ",\n");
        ob_cstr(ob, "        .chapter_slug = "); ob_c_escaped(ob, s->chapter_slug); ob_cstr(ob, ",\n");
        ob_cstr(ob, "        .signature = ");    ob_c_escaped(ob, s->signature);    ob_cstr(ob, ",\n");
        ob_cstr(ob, "        .summary = ");      ob_c_escaped(ob, s->summary);      ob_cstr(ob, ",\n");
        snprintf(line, sizeof(line), "        .param_count = %uu,\n", (unsigned)s->param_count);
        ob_cstr(ob, line);
        if (s->param_count > 0) {
            ob_cstr(ob, "        .params = {\n");
            for (int p = 0; p < s->param_count; p++) {
                ob_cstr(ob, "            { ");
                ob_c_escaped(ob, s->params[p].name); ob_cstr(ob, ", ");
                ob_c_escaped(ob, s->params[p].type); ob_cstr(ob, ", ");
                ob_c_escaped(ob, s->params[p].desc);
                ob_cstr(ob, " },\n");
            }
            ob_cstr(ob, "        },\n");
        }
        snprintf(line, sizeof(line), "        .related = { %d, %d, %d },\n",
                 s->related[0], s->related[1], s->related[2]);
        ob_cstr(ob, line);
        ob_cstr(ob, "    },\n");
    }

    ob_cstr(ob, "};\n\n#endif /* IGNI_FLAGSHIP_SITE_API_DATA_H */\n");
}

int main(int argc, char **argv) {
    const char *root = ".";
    const char *out_path = "examples/flagship_site/site_api_data.h";
    bool check_only = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root = argv[++i];
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "--check") == 0) {
            check_only = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: gen_api_docs [--root <dir>] [--out <path>] [--check]\n");
            return 0;
        }
    }

    char core_dir[512];
    snprintf(core_dir, sizeof(core_dir), "%s/include/igni/core", root);
    DIR *d = opendir(core_dir);
    if (!d) {
        fprintf(stderr, "gen_api_docs: cannot open %s\n", core_dir);
        return 1;
    }

    char *hdr_names[64];
    int hdr_count = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && hdr_count < 64) {
        size_t nl = strlen(ent->d_name);
        if (nl < 3u || strcmp(ent->d_name + nl - 2u, ".h") != 0) continue;
        hdr_names[hdr_count++] = strdup(ent->d_name);
    }
    closedir(d);

    qsort(hdr_names, (size_t)hdr_count, sizeof(char *), cmp_str_ptr);

    char top_hdr[512];
    snprintf(top_hdr, sizeof(top_hdr), "%s/include/igni/igni.h", root);
    parse_header_file(top_hdr, "igni.h");

    char short_hdr[512];
    snprintf(short_hdr, sizeof(short_hdr), "%s/include/igni/short.h", root);
    parse_header_file(short_hdr, "short.h");

    for (int i = 0; i < hdr_count; i++) {
        char fpath[768];
        snprintf(fpath, sizeof(fpath), "%s/%s", core_dir, hdr_names[i]);
        parse_header_file(fpath, hdr_names[i]);
        free(hdr_names[i]);
    }

    static const char *const k_backend_hdrs[3] = {
        "ig_channel_posix.h", "ig_image_load.h", "ig_asset_load.h"
    };
    for (size_t i = 0u; i < 3u; i++) {
        char fpath[768], htag[80];
        snprintf(fpath, sizeof(fpath), "%s/include/igni/backends/%s", root, k_backend_hdrs[i]);
        snprintf(htag, sizeof(htag), "backends/%s", k_backend_hdrs[i]);
        parse_header_file(fpath, htag);
    }

    /* Verify every curated symbol was actually found in headers (zero phantom docs!) */
    int missing = 0;
    for (int i = 0; i < k_curated_count; i++) {
        if (!sym_exists(k_curated[i].name)) {
            fprintf(stderr, "gen_api_docs: curated symbol '%s' not found in headers!\n", k_curated[i].name);
            missing++;
        }
    }
    if (missing > 0) {
        fprintf(stderr, "gen_api_docs: %d curated symbol(s) missing from headers\n", missing);
        return 1;
    }

    qsort(g_syms, (size_t)g_sym_count, sizeof(api_sym_t), cmp_syms);
    link_related_symbols();

    out_buf_t ob = { NULL, 0u, 0u };
    emit_header(&ob);
    if (!ob.data) {
        fprintf(stderr, "gen_api_docs: out of memory\n");
        return 1;
    }

    if (check_only) {
        size_t ex_len = 0u;
        char *existing = read_whole_file(out_path, &ex_len);
        bool match = (existing != NULL && ex_len == ob.len && memcmp(existing, ob.data, ob.len) == 0);
        free(existing);
        free(ob.data);
        if (!match) {
            fprintf(stderr, "gen_api_docs: %s is out of date with headers (run `make update-api-docs`)\n", out_path);
            return 1;
        }
        printf("gen_api_docs: %s is up to date (%d symbols)\n", out_path, g_sym_count);
        return 0;
    }

    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        fprintf(stderr, "gen_api_docs: cannot write %s\n", out_path);
        free(ob.data);
        return 1;
    }
    fwrite(ob.data, 1u, ob.len, fp);
    fclose(fp);
    printf("gen_api_docs: wrote %s (%d symbols, %zu bytes)\n", out_path, g_sym_count, ob.len);
    free(ob.data);
    return 0;
}
