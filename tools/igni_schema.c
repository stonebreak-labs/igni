#include "igni_cmds.h"
#include "../examples/flagship_site/site_benchmarks_data.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * igni schema — Machine-Readable Queryable JSON Design System & 56-Component Catalog
 *
 * Emits strict RFC 8259 JSON for AI coding agents, IDEs, and automated tooling.
 *
 * Usage:
 *   igni schema [--compact|--json]
 *   igni schema --component <name|slug|macro> [--compact]
 *   igni schema --tokens [--compact]
 *   igni schema --cli [--compact]
 *   igni schema --audit-rules [--compact]
 */

typedef struct {
    const char *name;
    const char *macro;
    const char *category;
    const char *wiki_slug;
    const char *role;
    const char *summary;
} schema_comp_t;

static int parse_catalog_tsv(char *tsv, schema_comp_t *out, int cap) {
    int n = 0;
    char *p = tsv;
    while (p && *p && n < cap) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        char *f[6] = { p, NULL, NULL, NULL, NULL, NULL };
        int fi = 1;
        for (char *q = p; *q && fi < 6; q++) {
            if (*q == '\t') { *q = '\0'; f[fi++] = q + 1; }
        }
        if (fi == 6 && f[0][0]) {
            out[n].name      = f[0];
            out[n].macro     = f[1];
            out[n].category  = f[2];
            out[n].wiki_slug = f[3];
            out[n].role      = f[4];
            out[n].summary   = f[5];
            n++;
        }
        p = nl ? (nl + 1) : NULL;
    }
    return n;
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
    /* Also match ignoring spaces, underscores, and hyphens (e.g. DatePicker -> Date Picker) */
    char hnorm[256], nnorm[128];
    size_t hl = 0u, nl = 0u;
    for (const char *p = hay; *p && hl + 1u < sizeof(hnorm); p++) {
        if (*p != ' ' && *p != '_' && *p != '-') hnorm[hl++] = (char)tolower((unsigned char)*p);
    }
    hnorm[hl] = '\0';
    for (const char *p = needle; *p && nl + 1u < sizeof(nnorm); p++) {
        if (*p != ' ' && *p != '_' && *p != '-') nnorm[nl++] = (char)tolower((unsigned char)*p);
    }
    nnorm[nl] = '\0';
    return nl > 0u && strstr(hnorm, nnorm) != NULL;
}

static void emit_text(const char *s, bool compact) {
    if (!compact) {
        fputs(s, stdout);
        return;
    }
    bool in_str = false;
    bool esc = false;
    for (const char *p = s; *p; p++) {
        if (in_str) {
            putchar(*p);
            if (esc) esc = false;
            else if (*p == '\\') esc = true;
            else if (*p == '"') in_str = false;
        } else {
            if (*p == '"') {
                in_str = true;
                putchar(*p);
            } else if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
                putchar(*p);
            }
        }
    }
}

static void emit_comp_item(const schema_comp_t *c, bool comma, bool compact) {
    char buf[768];
    snprintf(buf, sizeof(buf),
             "    {\"name\": \"%s\", \"macro\": \"%s\", \"category\": \"%s\", \"wiki_slug\": \"%s\", \"role\": \"%s\", \"summary\": \"%s\"}%s\n",
             c->name, c->macro, c->category, c->wiki_slug, c->role, c->summary,
             comma ? "," : "");
    emit_text(buf, compact);
}

int igni_cmd_schema(int argc, char **argv) {
    bool compact = false;
    bool only_tokens = false;
    bool only_cli = false;
    bool only_audit = false;
    const char *comp_q = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--compact") == 0) {
            compact = true;
        } else if (strcmp(argv[i], "--json") == 0) {
            /* Default output is already strict RFC 8259 JSON */
        } else if (strcmp(argv[i], "--tokens") == 0) {
            only_tokens = true;
        } else if (strcmp(argv[i], "--cli") == 0) {
            only_cli = true;
        } else if (strcmp(argv[i], "--audit-rules") == 0) {
            only_audit = true;
        } else if (strcmp(argv[i], "--component") == 0 && i + 1 < argc) {
            comp_q = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: igni schema [--compact|--json] [--tokens|--cli|--audit-rules|--component <name>]\n"
                   "Prints the Igni " IGNI_VERSION_TAG " machine-readable JSON catalog to stdout.\n");
            return 0;
        }
    }

    const unsigned int *offs = NULL;
    char *blob = igni_blob_inflate(&offs);
    if (!blob || !offs) return 1;

    if (only_tokens || only_cli || only_audit) {
        if (only_tokens) {
            emit_text(blob + offs[7], compact);
            emit_text(blob + offs[5], compact);
            emit_text("\n}\n", compact);
        } else if (only_cli) {
            emit_text(blob + offs[8], compact);
        } else {
            emit_text("{\n  \"version\": \"" IGNI_VERSION "\",\n", compact);
            emit_text(blob + offs[6], compact);
            emit_text("\n}\n", compact);
        }
        free(blob);
        if (compact) putchar('\n');
        return 0;
    }

    schema_comp_t catalog[128];
    const int n_cat = parse_catalog_tsv(blob + offs[12], catalog, 128);
    if (comp_q) {
        int matches[128];
        int nm = 0;
        for (int i = 0; i < n_cat; i++) {
            if (str_icontains(catalog[i].name, comp_q) ||
                str_icontains(catalog[i].wiki_slug, comp_q) ||
                str_icontains(catalog[i].macro, comp_q) ||
                str_icontains(catalog[i].category, comp_q)) {
                matches[nm++] = i;
            }
        }
        char hdr[256];
        snprintf(hdr, sizeof(hdr),
                 "{\n  \"ok\": %s,\n  \"version\": \"" IGNI_VERSION "\",\n  \"query\": \"%s\",\n  \"count\": %d,\n  \"components\": [\n",
                 nm > 0 ? "true" : "false", comp_q, nm);
        emit_text(hdr, compact);
        for (int i = 0; i < nm; i++) {
            emit_comp_item(&catalog[matches[i]], (i + 1 < nm), compact);
        }
        emit_text("  ]\n}\n", compact);
        free(blob);
        if (compact) putchar('\n');
        return nm > 0 ? 0 : 1;
    }

    emit_text(blob + offs[9], compact);
    emit_text(blob + offs[5], compact);
    emit_text(blob + offs[10], compact);
    for (int i = 0; i < n_cat; i++) {
        emit_comp_item(&catalog[i], (i + 1 < n_cat), compact);
    }
    emit_text("  ],\n", compact);
    emit_text(blob + offs[6], compact);
    emit_text(blob + offs[11], compact);
    free(blob);
    if (compact) putchar('\n');
    return 0;
}
