/*
 * igni doc — <2ms Pure-C11 Terminal Documentation, Component & Skill Reference
 *
 * Compiled directly against examples/flagship_site/site_docs_data.h and
 * examples/flagship_site/site_components_data.h (single source of truth)
 * plus live discovery of skills/<name>/SKILL.md.
 *
 * Usage:
 *   igni doc list [--json]
 *   igni doc api [--category <cat>] [--json]
 *   igni doc show <topic|symbol|component|skill> [--json]
 *   igni doc search <query> [--json]
 *   igni doc skills [--json]
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Provide minimal data-only types so site_*_data.h compile cleanly standalone */
#include <igniteui/core/iui_types.h>
#include <igniteui/core/iui_vector.h>

#define IGNITE_FLAGSHIP_SITE_STATE_H
#define SITE_COMP_COUNT        9u
#define SITE_COMP_CATALOG_MAX  38u
#define SITE_DOC_COUNT         9u
#define SITE_STUDIO_FILE_COUNT 5u

typedef struct {
    const char *name;
    const char *type;
    const char *def_val;
    const char *desc;
} site_comp_prop_t;

typedef struct {
    const char *name;
    const char *category;
    uint32_t    page_idx;
    const char *badge;
    const char *summary;
    iui_icon_t  icon;
} site_comp_catalog_item_t;

typedef struct {
    const char             *slug;
    const char             *category;
    const char             *title;
    const char             *short_label;
    const char             *subtitle;
    const char             *badge;
    const char             *overview;
    const char             *code_title;
    const char             *code_snippet;
    const char             *kb_contract;
    const char             *wcag_contract;
    const site_comp_prop_t *props;
    uint32_t                prop_count;
} site_comp_page_t;

typedef struct {
    const char *slug;
    const char *section;
    const char *title;
    const char *subtitle;
    const char *badge;
    const char *lead;
    const char *body_a;
    const char *heading_b;
    const char *body_b;
    const char *code_title;
    const char *code_snippet;
    const char *demo_title;
    const char *demo_caption;
} site_doc_page_t;

typedef struct {
    uint32_t    id;
    const char *name;
    const char *path;
    const char *badge;
    const char *source;
} site_studio_file_t;

#include "../examples/flagship_site/site_docs_data.h"
#include "../examples/flagship_site/site_api_data.h"
#include "../examples/flagship_site/site_components_data.h"

static const char *api_kind_name(site_api_kind_t k) {
    switch (k) {
        case SITE_API_MACRO: return "macro";
        case SITE_API_TYPE:  return "type";
        default:             return "function";
    }
}

/* ==================== JSON & Case-Insensitive Helpers ==================== */

static void json_str(const char *s) {
    putchar('"');
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            switch (*p) {
                case '"':  fputs("\\\"", stdout); break;
                case '\\': fputs("\\\\", stdout); break;
                case '\b': fputs("\\b", stdout);  break;
                case '\f': fputs("\\f", stdout);  break;
                case '\n': fputs("\\n", stdout);  break;
                case '\r': fputs("\\r", stdout);  break;
                case '\t': fputs("\\t", stdout);  break;
                default:
                    if (*p < 0x20u) printf("\\u%04x", (unsigned)*p);
                    else            putchar((int)*p);
                    break;
            }
        }
    }
    putchar('"');
}

static bool str_ieq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool str_icontains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

/* ==================== Live Skills Discovery ==================== */

#define MAX_SKILLS 32

typedef struct {
    char  name[128];
    char  description[512];
    char  path[512];
    char *content;
} skill_entry_t;

static skill_entry_t g_skills[MAX_SKILLS];
static int           g_skill_count = 0;

static char *read_whole_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 2 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1u, (size_t)sz, fp);
    buf[rd] = '\0';
    fclose(fp);
    if (out_len) *out_len = rd;
    return buf;
}

static void parse_skill_frontmatter(const char *text, const char *fallback_name,
                                    char *name_out, size_t name_cap,
                                    char *desc_out, size_t desc_cap) {
    snprintf(name_out, name_cap, "%.*s", (int)(name_cap > 0u ? name_cap - 1u : 0u), fallback_name);
    desc_out[0] = '\0';
    if (!text || strncmp(text, "---", 3) != 0) return;
    const char *p = strchr(text + 3, '\n');
    if (!p) return;
    p++;
    bool in_desc = false;
    size_t dpos = 0u;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        while (len > 0u && (p[len - 1u] == '\r')) len--;
        if (len == 3u && strncmp(p, "---", 3) == 0) break;

        if (strncmp(p, "name:", 5) == 0) {
            in_desc = false;
            const char *v = p + 5;
            size_t vl = len - 5u;
            while (vl > 0u && isspace((unsigned char)*v)) { v++; vl--; }
            if (vl > 0u) {
                size_t cp = vl < name_cap - 1u ? vl : name_cap - 1u;
                memcpy(name_out, v, cp);
                name_out[cp] = '\0';
            }
        } else if (strncmp(p, "description:", 12) == 0) {
            const char *v = p + 12;
            size_t vl = len - 12u;
            while (vl > 0u && isspace((unsigned char)*v)) { v++; vl--; }
            if (vl > 0u && v[0] != '>' && v[0] != '|') {
                size_t cp = vl < desc_cap - 1u ? vl : desc_cap - 1u;
                memcpy(desc_out, v, cp);
                desc_out[cp] = '\0';
                dpos = cp;
            }
            in_desc = true;
        } else if (in_desc && (len > 0u && (p[0] == ' ' || p[0] == '\t'))) {
            const char *v = p;
            size_t vl = len;
            while (vl > 0u && isspace((unsigned char)*v)) { v++; vl--; }
            if (vl > 0u && dpos + 2u < desc_cap) {
                if (dpos > 0u) desc_out[dpos++] = ' ';
                size_t cp = vl < desc_cap - 1u - dpos ? vl : desc_cap - 1u - dpos;
                memcpy(desc_out + dpos, v, cp);
                dpos += cp;
                desc_out[dpos] = '\0';
            }
        } else {
            in_desc = false;
        }
        if (!nl) break;
        p = nl + 1;
    }
}

static bool dir_exists(const char *path) {
    struct stat st;
    return path && path[0] && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int cmp_skills(const void *a, const void *b) {
    const skill_entry_t *sa = (const skill_entry_t *)a;
    const skill_entry_t *sb = (const skill_entry_t *)b;
    return strcmp(sa->name, sb->name);
}

static void load_skills(const char *argv0) {
    char skills_dir[512] = "";
    const char *env_dir = getenv("IGNITE_UI_SKILLS_DIR");
    if (env_dir && dir_exists(env_dir)) {
        snprintf(skills_dir, sizeof(skills_dir), "%s", env_dir);
    } else if (dir_exists("skills")) {
        snprintf(skills_dir, sizeof(skills_dir), "skills");
    } else {
        char exe[512];
        ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1u);
        if (n > 0) {
            exe[n] = '\0';
        } else if (argv0) {
            snprintf(exe, sizeof(exe), "%s", argv0);
        } else {
            exe[0] = '\0';
        }
        char *slash = strrchr(exe, '/');
        if (slash) {
            *slash = '\0';
            char cand[600];
            snprintf(cand, sizeof(cand), "%.480s/../skills", exe);
            if (dir_exists(cand)) {
                snprintf(skills_dir, sizeof(skills_dir), "%.511s", cand);
            } else {
                snprintf(cand, sizeof(cand), "%.480s/../../skills", exe);
                if (dir_exists(cand)) {
                    snprintf(skills_dir, sizeof(skills_dir), "%.511s", cand);
                } else {
                    snprintf(cand, sizeof(cand), "%.480s/../share/ignite-ui/skills", exe);
                    if (dir_exists(cand)) snprintf(skills_dir, sizeof(skills_dir), "%.511s", cand);
                }
            }
        }
    }
    if (!skills_dir[0]) return;

    DIR *d = opendir(skills_dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && g_skill_count < MAX_SKILLS) {
        if (ent->d_name[0] == '.') continue;
        char spath[768];
        snprintf(spath, sizeof(spath), "%.460s/%.200s/SKILL.md", skills_dir, ent->d_name);
        size_t len = 0u;
        char *content = read_whole_file(spath, &len);
        if (!content) continue;
        skill_entry_t *se = &g_skills[g_skill_count++];
        snprintf(se->path, sizeof(se->path), "%.511s", spath);
        se->content = content;
        parse_skill_frontmatter(content, ent->d_name,
                                se->name, sizeof(se->name),
                                se->description, sizeof(se->description));
    }
    closedir(d);
    if (g_skill_count > 1) {
        qsort(g_skills, (size_t)g_skill_count, sizeof(skill_entry_t), cmp_skills);
    }
}

static void free_skills(void) {
    for (int i = 0; i < g_skill_count; i++) {
        free(g_skills[i].content);
        g_skills[i].content = NULL;
    }
    g_skill_count = 0;
}

/* ==================== Subcommands ==================== */

static int cmd_list(bool json) {
    uint32_t cat_n = 0u;
    const site_comp_catalog_item_t *cat = site_get_comp_catalog(&cat_n);
    /* Reference site_get_studio_file cleanly to avoid -Wunused-function */
    const site_studio_file_t *sf0 = site_get_studio_file(0u);
    (void)sf0;

    if (json) {
        printf("{\"ok\":true,\"version\":\"0.1.0\",\"docs\":[");
        for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
            const site_doc_page_t *p = site_get_doc_page(i);
            if (i > 0u) putchar(',');
            printf("{\"slug\":"); json_str(p->slug);
            printf(",\"section\":"); json_str(p->section);
            printf(",\"title\":"); json_str(p->title);
            printf(",\"badge\":"); json_str(p->badge);
            putchar('}');
        }
        printf("],\"component_pages\":[");
        for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
            const site_comp_page_t *p = site_get_comp_page(i);
            if (i > 0u) putchar(',');
            printf("{\"slug\":"); json_str(p->slug);
            printf(",\"category\":"); json_str(p->category);
            printf(",\"title\":"); json_str(p->title);
            printf(",\"badge\":"); json_str(p->badge);
            putchar('}');
        }
        printf("],\"components\":[");
        for (uint32_t i = 0u; i < cat_n; i++) {
            const site_comp_page_t *pg = site_get_comp_page(cat[i].page_idx);
            if (i > 0u) putchar(',');
            printf("{\"name\":"); json_str(cat[i].name);
            printf(",\"category\":"); json_str(cat[i].category);
            printf(",\"page\":"); json_str(pg->slug);
            printf(",\"badge\":"); json_str(cat[i].badge);
            printf(",\"summary\":"); json_str(cat[i].summary);
            putchar('}');
        }
        printf("],\"api_symbol_count\":%u,\"skills\":[", (unsigned)SITE_API_SYM_COUNT);
        for (int i = 0; i < g_skill_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"name\":"); json_str(g_skills[i].name);
            printf(",\"description\":"); json_str(g_skills[i].description);
            printf(",\"path\":"); json_str(g_skills[i].path);
            putchar('}');
        }
        printf("]}\n");
        return 0;
    }

    printf("Ignite UI v0.1.0 Documentation Index\n\n");
    printf("Guides (%u):\n", SITE_DOC_COUNT);
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *p = site_get_doc_page(i);
        printf("  %-18s  [%s] %s\n", p->slug, p->section, p->title);
    }
    printf("\nComponent Wiki Pages (%u pages, %u components):\n", SITE_COMP_COUNT, cat_n);
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        const site_comp_page_t *p = site_get_comp_page(i);
        printf("  %-18s  [%s] %s\n", p->slug, p->category, p->title);
    }
    printf("\nC11 API Reference (%u auto-generated symbols — run `igni doc api`)\n", (unsigned)SITE_API_SYM_COUNT);
    printf("\nAgent Skills (%d):\n", g_skill_count);
    for (int i = 0; i < g_skill_count; i++) {
        printf("  %-22s  %s\n", g_skills[i].name, g_skills[i].path);
    }
    printf("\nTip: run `igni doc show <slug|symbol|component|skill>`, `igni doc api`, or `igni doc search <query>`.\n");
    return 0;
}

static void print_api_sym(const site_api_sym_t *s, bool json) {
    if (json) {
        printf("{\"ok\":true,\"kind\":\"api\",\"symbol_kind\":"); json_str(api_kind_name(s->kind));
        printf(",\"name\":"); json_str(s->name);
        printf(",\"category\":"); json_str(s->category);
        printf(",\"header\":"); json_str(s->header);
        printf(",\"chapter\":"); json_str(s->chapter_slug);
        printf(",\"signature\":"); json_str(s->signature);
        printf(",\"summary\":"); json_str(s->summary);
        printf(",\"params\":[");
        for (uint8_t i = 0u; i < s->param_count; i++) {
            if (i > 0u) putchar(',');
            printf("{\"name\":"); json_str(s->params[i].name);
            printf(",\"type\":"); json_str(s->params[i].type);
            printf(",\"description\":"); json_str(s->params[i].desc);
            putchar('}');
        }
        printf("],\"related\":[");
        bool first_rel = true;
        for (int r = 0; r < 3; r++) {
            int16_t ri = s->related[r];
            if (ri >= 0 && (uint32_t)ri < SITE_API_SYM_COUNT) {
                if (!first_rel) putchar(',');
                json_str(k_site_api_syms[ri].name);
                first_rel = false;
            }
        }
        printf("]}\n");
        return;
    }

    printf("# %s [%s | %s]\n", s->name, api_kind_name(s->kind), s->category);
    printf("Header:  %s\n", s->header);
    printf("Guide:   #/docs/%s\n\n", s->chapter_slug);
    printf("```c\n%s\n```\n\n%s\n", s->signature, s->summary);
    if (s->param_count > 0u) {
        printf("\n## Parameters\n");
        for (uint8_t i = 0u; i < s->param_count; i++) {
            printf("  %-18s %-24s %s\n",
                   s->params[i].name, s->params[i].type, s->params[i].desc);
        }
    }
    bool any_rel = false;
    for (int r = 0; r < 3; r++) {
        if (s->related[r] >= 0 && (uint32_t)s->related[r] < SITE_API_SYM_COUNT) { any_rel = true; break; }
    }
    if (any_rel) {
        printf("\nRelated:");
        for (int r = 0; r < 3; r++) {
            int16_t ri = s->related[r];
            if (ri >= 0 && (uint32_t)ri < SITE_API_SYM_COUNT) {
                printf(" %s", k_site_api_syms[ri].name);
            }
        }
        putchar('\n');
    }
}

static int cmd_api(const char *cat_filter, bool json) {
    uint32_t matched = 0u;
    if (json) {
        printf("{\"ok\":true,\"version\":\"0.1.0\",\"total\":%u,\"symbols\":[",
               (unsigned)SITE_API_SYM_COUNT);
        for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
            const site_api_sym_t *s = &k_site_api_syms[i];
            if (cat_filter && cat_filter[0] && !str_icontains(s->category, cat_filter)) continue;
            if (matched > 0u) putchar(',');
            printf("{\"name\":"); json_str(s->name);
            printf(",\"kind\":"); json_str(api_kind_name(s->kind));
            printf(",\"category\":"); json_str(s->category);
            printf(",\"header\":"); json_str(s->header);
            printf(",\"chapter\":"); json_str(s->chapter_slug);
            printf(",\"signature\":"); json_str(s->signature);
            printf(",\"summary\":"); json_str(s->summary);
            putchar('}');
            matched++;
        }
        printf("],\"count\":%u}\n", (unsigned)matched);
        return 0;
    }

    printf("Ignite UI v0.1.0 C11 API Reference (%u symbols, auto-generated from core headers)\n",
           (unsigned)SITE_API_SYM_COUNT);
    const char *prev_cat = NULL;
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        const site_api_sym_t *s = &k_site_api_syms[i];
        if (cat_filter && cat_filter[0] && !str_icontains(s->category, cat_filter)) continue;
        if (!prev_cat || strcmp(prev_cat, s->category) != 0) {
            prev_cat = s->category;
            printf("\n[%s]\n", s->category);
        }
        printf("  %-28s %-8s %s\n", s->name, api_kind_name(s->kind), s->header);
        matched++;
    }
    if (matched == 0u) {
        printf("\nNo symbols matched category '%s'.\n", cat_filter ? cat_filter : "");
    } else {
        printf("\nTip: run `igni doc show <symbol>` (e.g. `igni doc show iui_scope_alloc`).\n");
    }
    return 0;
}

static int cmd_skills(bool json) {
    if (json) {
        printf("{\"ok\":true,\"count\":%d,\"skills\":[", g_skill_count);
        for (int i = 0; i < g_skill_count; i++) {
            if (i > 0) putchar(',');
            printf("{\"name\":"); json_str(g_skills[i].name);
            printf(",\"description\":"); json_str(g_skills[i].description);
            printf(",\"path\":"); json_str(g_skills[i].path);
            putchar('}');
        }
        printf("]}\n");
        return 0;
    }
    printf("Ignite UI v0.1.0 Agent Skills (%d):\n", g_skill_count);
    for (int i = 0; i < g_skill_count; i++) {
        printf("  %s\n    Path: %s\n    Desc: %s\n",
               g_skills[i].name, g_skills[i].path, g_skills[i].description);
    }
    return 0;
}

static void print_comp_page(const site_comp_page_t *p, const site_comp_catalog_item_t *matched, bool json) {
    if (json) {
        printf("{\"ok\":true,\"kind\":\"component_page\",\"slug\":"); json_str(p->slug);
        if (matched) {
            printf(",\"matched_component\":"); json_str(matched->name);
            printf(",\"matched_summary\":"); json_str(matched->summary);
        }
        printf(",\"category\":"); json_str(p->category);
        printf(",\"title\":"); json_str(p->title);
        printf(",\"subtitle\":"); json_str(p->subtitle);
        printf(",\"overview\":"); json_str(p->overview);
        printf(",\"code_title\":"); json_str(p->code_title);
        printf(",\"code_snippet\":"); json_str(p->code_snippet);
        printf(",\"kb_contract\":"); json_str(p->kb_contract);
        printf(",\"wcag_contract\":"); json_str(p->wcag_contract);
        printf(",\"props\":[");
        for (uint32_t i = 0u; i < p->prop_count; i++) {
            if (i > 0u) putchar(',');
            printf("{\"name\":"); json_str(p->props[i].name);
            printf(",\"type\":"); json_str(p->props[i].type);
            printf(",\"default\":"); json_str(p->props[i].def_val);
            printf(",\"description\":"); json_str(p->props[i].desc);
            putchar('}');
        }
        printf("]}\n");
        return;
    }

    if (matched) {
        printf("[%s] %s — %s\n", matched->category, matched->name, matched->summary);
        printf("Wiki page: %s\n\n", p->slug);
    }
    printf("# %s (%s)\n%s\n\n%s\n", p->title, p->slug, p->subtitle, p->overview);
    if (p->prop_count > 0u) {
        printf("\n## Options\n");
        for (uint32_t i = 0u; i < p->prop_count; i++) {
            printf("  .%-14s %-18s (default: %-14s) %s\n",
                   p->props[i].name, p->props[i].type, p->props[i].def_val, p->props[i].desc);
        }
    }
    if (p->code_snippet && p->code_snippet[0]) {
        printf("\n## Example (%s)\n```c\n%s\n```\n", p->code_title ? p->code_title : "example.c", p->code_snippet);
    }
    if (p->kb_contract && p->kb_contract[0]) printf("\nKeyboard: %s\n", p->kb_contract);
    if (p->wcag_contract && p->wcag_contract[0]) printf("WCAG:     %s\n", p->wcag_contract);
}

static int cmd_show(const char *topic, bool json) {
    /* 1. Exact doc page slug */
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *p = site_get_doc_page(i);
        if (str_ieq(p->slug, topic) || str_ieq(p->title, topic)) {
            if (json) {
                printf("{\"ok\":true,\"kind\":\"doc\",\"slug\":"); json_str(p->slug);
                printf(",\"section\":"); json_str(p->section);
                printf(",\"title\":"); json_str(p->title);
                printf(",\"subtitle\":"); json_str(p->subtitle);
                printf(",\"lead\":"); json_str(p->lead);
                printf(",\"body_a\":"); json_str(p->body_a);
                printf(",\"heading_b\":"); json_str(p->heading_b);
                printf(",\"body_b\":"); json_str(p->body_b);
                printf(",\"code_title\":"); json_str(p->code_title);
                printf(",\"code_snippet\":"); json_str(p->code_snippet);
                printf("}\n");
            } else {
                printf("# %s [%s]\n%s\n\n%s\n\n%s\n\n## %s\n%s\n",
                       p->title, p->section, p->subtitle, p->lead, p->body_a, p->heading_b, p->body_b);
                if (p->code_snippet && p->code_snippet[0]) {
                    printf("\n## Example (%s)\n```c\n%s\n```\n",
                           p->code_title ? p->code_title : "example.c", p->code_snippet);
                }
            }
            return 0;
        }
    }

    /* 1b. Exact C11 API symbol match (strip optional trailing "()") */
    {
        char sym_q[128];
        snprintf(sym_q, sizeof(sym_q), "%s", topic);
        size_t slen = strlen(sym_q);
        if (slen >= 2u && sym_q[slen - 2u] == '(' && sym_q[slen - 1u] == ')') {
            sym_q[slen - 2u] = '\0';
        }
        for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
            if (str_ieq(k_site_api_syms[i].name, sym_q)) {
                print_api_sym(&k_site_api_syms[i], json);
                return 0;
            }
        }
    }

    /* 2. Exact component page slug */
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        const site_comp_page_t *p = site_get_comp_page(i);
        if (str_ieq(p->slug, topic) || str_ieq(p->title, topic) || str_ieq(p->short_label, topic)) {
            print_comp_page(p, NULL, json);
            return 0;
        }
    }

    /* 3. Individual component name (exact or substring) */
    uint32_t cat_n = 0u;
    const site_comp_catalog_item_t *cat = site_get_comp_catalog(&cat_n);
    for (uint32_t i = 0u; i < cat_n; i++) {
        if (str_ieq(cat[i].name, topic)) {
            print_comp_page(site_get_comp_page(cat[i].page_idx), &cat[i], json);
            return 0;
        }
    }

    /* 4. Skill name (exact or short suffix like 'craft', 'testing', 'components', 'backends') */
    for (int i = 0; i < g_skill_count; i++) {
        char short_name[128];
        snprintf(short_name, sizeof(short_name), "ignite-ui-%s", topic);
        if (str_ieq(g_skills[i].name, topic) || str_ieq(g_skills[i].name, short_name)) {
            if (json) {
                printf("{\"ok\":true,\"kind\":\"skill\",\"name\":"); json_str(g_skills[i].name);
                printf(",\"description\":"); json_str(g_skills[i].description);
                printf(",\"path\":"); json_str(g_skills[i].path);
                printf(",\"content\":"); json_str(g_skills[i].content);
                printf("}\n");
            } else {
                fputs(g_skills[i].content, stdout);
            }
            return 0;
        }
    }

    /* 5. Substring fallback across API symbols & components */
    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        if (str_icontains(k_site_api_syms[i].name, topic)) {
            print_api_sym(&k_site_api_syms[i], json);
            return 0;
        }
    }
    for (uint32_t i = 0u; i < cat_n; i++) {
        if (str_icontains(cat[i].name, topic)) {
            print_comp_page(site_get_comp_page(cat[i].page_idx), &cat[i], json);
            return 0;
        }
    }

    if (json) {
        printf("{\"ok\":false,\"error\":\"topic not found\",\"topic\":");
        json_str(topic);
        printf("}\n");
    } else {
        fprintf(stderr, "igni doc: topic '%s' not found (run `igni doc list`).\n", topic);
    }
    return 1;
}

static int cmd_search(const char *query, bool json) {
    uint32_t cat_n = 0u;
    const site_comp_catalog_item_t *cat = site_get_comp_catalog(&cat_n);
    int hits = 0;

    if (json) {
        printf("{\"ok\":true,\"query\":"); json_str(query);
        printf(",\"results\":[");
    }

    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *p = site_get_doc_page(i);
        if (str_icontains(p->slug, query) || str_icontains(p->title, query) ||
            str_icontains(p->subtitle, query) || str_icontains(p->lead, query) ||
            str_icontains(p->body_a, query) || str_icontains(p->body_b, query) ||
            str_icontains(p->code_snippet, query)) {
            if (json) {
                if (hits > 0) putchar(',');
                printf("{\"kind\":\"doc\",\"id\":"); json_str(p->slug);
                printf(",\"title\":"); json_str(p->title);
                printf(",\"summary\":"); json_str(p->subtitle);
                putchar('}');
            } else {
                printf("[doc]       %-20s  %s\n", p->slug, p->title);
            }
            hits++;
        }
    }

    for (uint32_t i = 0u; i < cat_n; i++) {
        const site_comp_page_t *pg = site_get_comp_page(cat[i].page_idx);
        if (str_icontains(cat[i].name, query) || str_icontains(cat[i].category, query) ||
            str_icontains(cat[i].summary, query) || str_icontains(pg->slug, query)) {
            if (json) {
                if (hits > 0) putchar(',');
                printf("{\"kind\":\"component\",\"id\":"); json_str(cat[i].name);
                printf(",\"page\":"); json_str(pg->slug);
                printf(",\"title\":"); json_str(cat[i].name);
                printf(",\"summary\":"); json_str(cat[i].summary);
                putchar('}');
            } else {
                printf("[component] %-20s  (%s) %s\n", cat[i].name, pg->slug, cat[i].summary);
            }
            hits++;
        }
    }

    for (uint32_t i = 0u; i < SITE_API_SYM_COUNT; i++) {
        const site_api_sym_t *s = &k_site_api_syms[i];
        if (str_icontains(s->name, query) || str_icontains(s->category, query) ||
            str_icontains(s->header, query) || str_icontains(s->signature, query) ||
            str_icontains(s->summary, query)) {
            if (json) {
                if (hits > 0) putchar(',');
                printf("{\"kind\":\"api\",\"symbol_kind\":"); json_str(api_kind_name(s->kind));
                printf(",\"id\":"); json_str(s->name);
                printf(",\"header\":"); json_str(s->header);
                printf(",\"chapter\":"); json_str(s->chapter_slug);
                printf(",\"signature\":"); json_str(s->signature);
                printf(",\"summary\":"); json_str(s->summary);
                putchar('}');
            } else {
                printf("[api]       %-24s  (%s) %s\n", s->name, s->header, s->summary);
            }
            hits++;
        }
    }

    for (int i = 0; i < g_skill_count; i++) {
        if (str_icontains(g_skills[i].name, query) ||
            str_icontains(g_skills[i].description, query) ||
            str_icontains(g_skills[i].content, query)) {
            if (json) {
                if (hits > 0) putchar(',');
                printf("{\"kind\":\"skill\",\"id\":"); json_str(g_skills[i].name);
                printf(",\"title\":"); json_str(g_skills[i].name);
                printf(",\"summary\":"); json_str(g_skills[i].description);
                putchar('}');
            } else {
                printf("[skill]     %-20s  %s\n", g_skills[i].name, g_skills[i].description);
            }
            hits++;
        }
    }

    if (json) {
        printf("],\"count\":%d}\n", hits);
    } else if (hits == 0) {
        printf("No matches for '%s'.\n", query);
    }
    return 0;
}

int igni_cmd_doc(int argc, char **argv) {
    g_skill_count = 0;
    bool json = false;
    const char *pos[4] = { NULL, NULL, NULL, NULL };
    int npos = 0;

    const char *cat_filter = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "--category") == 0 && i + 1 < argc) {
            cat_filter = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage:\n"
                   "  igni doc list [--json]\n"
                   "  igni doc api [--category <cat>] [--json]\n"
                   "  igni doc show <topic|symbol|component|skill> [--json]\n"
                   "  igni doc search <query> [--json]\n"
                   "  igni doc skills [--json]\n");
            return 0;
        } else if (npos < 4) {
            pos[npos++] = argv[i];
        }
    }

    load_skills(argc > 0 ? argv[0] : NULL);

    int rc = 0;
    if (npos == 0 || strcmp(pos[0], "list") == 0) {
        rc = cmd_list(json);
    } else if (strcmp(pos[0], "api") == 0) {
        rc = cmd_api(cat_filter ? cat_filter : (npos >= 2 ? pos[1] : NULL), json);
    } else if (strcmp(pos[0], "skills") == 0) {
        rc = cmd_skills(json);
    } else if (strcmp(pos[0], "show") == 0) {
        if (npos < 2) {
            fprintf(stderr, "igni doc show: missing <topic|component|skill>\n");
            rc = 2;
        } else {
            rc = cmd_show(pos[1], json);
        }
    } else if (strcmp(pos[0], "search") == 0) {
        if (npos < 2) {
            fprintf(stderr, "igni doc search: missing <query>\n");
            rc = 2;
        } else {
            rc = cmd_search(pos[1], json);
        }
    } else {
        /* Shorthand: `igni doc <topic>` == `igni doc show <topic>` */
        rc = cmd_show(pos[0], json);
    }

    free_skills();
    return rc;
}
