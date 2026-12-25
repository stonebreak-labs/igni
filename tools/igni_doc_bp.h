/*
 * tools/igni_doc_bp.h — Blueprint Display, Search & Init Extraction Helpers for `igni doc`
 *
 * Included by tools/igni_doc.c to keep igni_doc.c <= 1,000 lines while sharing one
 * DEFLATE-compressed blueprint catalog between `igni doc` and `igni init --blueprint`.
 */
#ifndef IGNI_DOC_BP_H
#define IGNI_DOC_BP_H

static bool is_blueprint_slug(const char *slug) {
    return slug && strncmp(slug, "blueprint/", 10u) == 0 && slug[10] != '\0';
}

static const char *blueprint_short_name(const char *slug) {
    return is_blueprint_slug(slug) ? (slug + 10) : (slug ? slug : "");
}

static void bp_default_app_ident(const char *bp_name, char *out, size_t cap) {
    size_t pos = 0u;
    for (const char *p = bp_name ? bp_name : "app"; *p && pos + 1u < cap; p++) {
        unsigned char c = (unsigned char)*p;
        out[pos++] = (c == '-') ? '_' : (char)c;
    }
    out[pos] = '\0';
    if (pos == 0u && cap > 3u) memcpy(out, "app", 4u);
}

static char *bp_expand_app_placeholder(const char *src, const char *app_name) {
    if (!src) return NULL;
    size_t alen = strlen(app_name);
    size_t cap  = strlen(src) + 128u;
    char *out   = (char *)malloc(cap);
    if (!out) return NULL;
    size_t len = 0u;
    for (const char *p = src; *p; ) {
        const char *ins = p;
        size_t      ilen = 1u;
        if (*p == '@' && strncmp(p, "@APP@", 5u) == 0) {
            ins = app_name; ilen = alen; p += 5;
        } else {
            p++;
        }
        if (len + ilen + 1u > cap) {
            while (len + ilen + 1u > cap) cap *= 2u;
            char *nb = (char *)realloc(out, cap);
            if (!nb) { free(out); return NULL; }
            out = nb;
        }
        memcpy(out + len, ins, ilen);
        len += ilen;
    }
    out[len] = '\0';
    return out;
}

static void print_blueprint_page(const ig_doc_rec_t *p, bool json) {
    const char *slug  = blob_str(p->slug);
    const char *bname = blueprint_short_name(slug);
    const char *tit   = blob_str(p->title);
    const char *sub   = blob_str(p->subtitle);
    const char *arch  = blob_str(p->lead);
    const char *resp  = blob_str(p->body_a);
    const char *hb    = blob_str(p->heading_b);
    const char *idiom = blob_str(p->body_b);
    const char *ct    = blob_str(p->code_title);
    const char *cs    = blob_str(p->code_snippet);
    const char *epath = blob_str(p->demo_title);
    const char *esrc  = blob_str(p->demo_caption);

    char app_ident[64];
    bp_default_app_ident(bname, app_ident, sizeof(app_ident));
    char *expanded = bp_expand_app_placeholder(cs ? cs : "", app_ident);
    const char *code_out = expanded ? expanded : (cs ? cs : "");

    if (json) {
        printf("{\"ok\":true");
        json_kv("kind",         "blueprint", true);
        json_kv("slug",         slug,        true);
        json_kv("name",         bname,       true);
        json_kv("title",        tit,         true);
        json_kv("subtitle",     sub,         true);
        json_kv("architecture", arch,        true);
        json_kv("responsive",   resp,        true);
        json_kv("idioms",       idiom,       true);
        json_kv("code_title",   ct,          true);
        json_kv("code_snippet", code_out,    true);
        if (epath && epath[0] && esrc && esrc[0]) {
            json_kv("extra_file",   epath, true);
            json_kv("extra_source", esrc,  true);
        }
        printf("}\n");
    } else {
        printf("# %s [%s]\n%s\n\n", tit, slug, sub);
        printf("## Architecture\n%s\n\n%s\n\n", arch, resp);
        printf("## %s\n%s\n\n", hb ? hb : "Key v0.5.0 Idioms", idiom);
        printf("## Scaffold\n```sh\nigni init my_%s --blueprint %s\nigni check my_%s --stress-text\n```\n",
               app_ident, bname, app_ident);
        printf("\n## Complete Source (%s)\n```c\n%s```\n", ct ? ct : "main.c", code_out);
        if (epath && epath[0] && esrc && esrc[0]) {
            printf("\n## Companion Shader (%s)\n```glsl\n%s```\n", epath, esrc);
        }
    }
    free(expanded);
}

static const ig_doc_rec_t *find_blueprint_rec(const char *name) {
    if (!name || !name[0] || !g_store.hdr) return NULL;
    char full[96];
    if (strncmp(name, "blueprint/", 10u) == 0) {
        snprintf(full, sizeof(full), "%s", name);
    } else {
        snprintf(full, sizeof(full), "blueprint/%s", name);
    }
    for (uint32_t i = 0u; i < g_store.hdr->doc_count; i++) {
        const ig_doc_rec_t *p = &g_store.docs[i];
        const char *slug = blob_str(p->slug);
        if (is_blueprint_slug(slug) && str_ieq(slug, full)) return p;
    }
    return NULL;
}

bool igni_doc_is_blueprint(const char *name) {
    if (!name || !name[0]) return false;
    bool loaded_here = (g_store.hdr == NULL);
    if (loaded_here && !doc_store_load()) return false;
    bool found = (find_blueprint_rec(name) != NULL);
    if (loaded_here) doc_store_free();
    return found;
}

bool igni_doc_copy_blueprint(const char *name, char **out_main,
                             char **out_extra_path, char **out_extra_src) {
    if (out_main) *out_main = NULL;
    if (out_extra_path) *out_extra_path = NULL;
    if (out_extra_src) *out_extra_src = NULL;
    if (!name || !name[0]) return false;

    bool loaded_here = (g_store.hdr == NULL);
    if (loaded_here && !doc_store_load()) return false;

    const ig_doc_rec_t *p = find_blueprint_rec(name);
    bool ok = false;
    if (p) {
        const char *src   = blob_str(p->code_snippet);
        const char *epath = blob_str(p->demo_title);
        const char *esrc  = blob_str(p->demo_caption);
        if (src && out_main) {
            size_t n = strlen(src) + 1u;
            *out_main = (char *)malloc(n);
            if (*out_main) memcpy(*out_main, src, n);
        }
        if (epath && epath[0] && esrc && esrc[0]) {
            if (out_extra_path) {
                size_t n = strlen(epath) + 1u;
                *out_extra_path = (char *)malloc(n);
                if (*out_extra_path) memcpy(*out_extra_path, epath, n);
            }
            if (out_extra_src) {
                size_t n = strlen(esrc) + 1u;
                *out_extra_src = (char *)malloc(n);
                if (*out_extra_src) memcpy(*out_extra_src, esrc, n);
            }
        }
        ok = (!out_main || *out_main != NULL);
    }
    if (loaded_here) doc_store_free();
    return ok;
}

#endif /* IGNI_DOC_BP_H */
