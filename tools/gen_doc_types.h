/*
 * tools/gen_doc_types.h — Pure-C11 Public Header Parser for Struct Fields, Enums & Callbacks
 *
 * Included by tools/gen_doc_blob.c at build time to pack 100% of public C11 structs,
 * enums, and callback typedefs from include/igni/core/ into build/igni_doc_blob_z.h
 * so `igni doc show <type>` eliminates raw SDK header fishing with 0 B WASM growth.
 */
#ifndef IGNI_GEN_DOC_TYPES_H
#define IGNI_GEN_DOC_TYPES_H

#include <ctype.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GDT_MAX_TYPES   512u
#define GDT_MAX_MEMBERS 8192u

typedef struct {
    char     name[80];
    char     header[64];
    char     signature[256];
    uint32_t member_start;
    uint32_t member_count;
    uint32_t kind; /* 0 = struct, 1 = enum, 2 = callback */
} gdt_type_t;

typedef struct {
    char name[80];
    char type_or_val[128];
    char doc[160];
} gdt_member_t;

typedef struct {
    gdt_type_t   types[GDT_MAX_TYPES];
    uint32_t     type_count;
    gdt_member_t members[GDT_MAX_MEMBERS];
    uint32_t     member_count;
} gdt_db_t;

static void gdt_collapse_ws(const char *src, size_t slen, char *dst, size_t cap) {
    size_t w = 0u;
    bool sp = true;
    for (size_t i = 0u; i < slen && w + 1u < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isspace(c)) {
            if (!sp) { dst[w++] = ' '; sp = true; }
        } else {
            dst[w++] = (char)c;
            sp = false;
        }
    }
    while (w > 0u && dst[w - 1u] == ' ') w--;
    dst[w] = '\0';
}

static const char *gdt_skip_stmt(const char *p) {
    int bd = 0;
    while (*p) {
        if (p[0] == '/' && p[1] == '*') {
            const char *e = strstr(p + 2, "*/");
            if (!e) return p + strlen(p);
            p = e + 2;
            continue;
        }
        if (p[0] == '/' && p[1] == '/') {
            const char *nl = strchr(p + 2, '\n');
            if (!nl) return p + strlen(p);
            p = nl + 1;
            continue;
        }
        if (*p == '{') bd++;
        else if (*p == '}' && bd > 0) bd--;
        else if (*p == ';' && bd == 0) return p + 1;
        p++;
    }
    return p;
}

static bool gdt_has_type(const gdt_db_t *db, const char *name) {
    for (uint32_t i = 0u; i < db->type_count; i++) {
        if (strcmp(db->types[i].name, name) == 0) return true;
    }
    return false;
}

static void gdt_extract_inline_comment(const char *p, const char *lim, char *out, size_t cap) {
    out[0] = '\0';
    while (p < lim && (*p == ' ' || *p == '\t')) p++;
    if (p + 1 < lim && p[0] == '/' && p[1] == '*') {
        const char *cs = p + 2;
        const char *ce = strstr(cs, "*/");
        if (ce && ce <= lim) gdt_collapse_ws(cs, (size_t)(ce - cs), out, cap);
    } else if (p + 1 < lim && p[0] == '/' && p[1] == '/') {
        const char *cs = p + 2;
        const char *nl = cs;
        while (nl < lim && *nl != '\n' && *nl != '\r') nl++;
        gdt_collapse_ws(cs, (size_t)(nl - cs), out, cap);
    }
}

static void gdt_parse_struct_members(gdt_db_t *db, const char *lb, const char *rb) {
    const char *p = lb + 1;
    while (p < rb && db->member_count < GDT_MAX_MEMBERS) {
        while (p < rb && isspace((unsigned char)*p)) p++;
        if (p >= rb) break;
        if (p + 1 < rb && p[0] == '/' && p[1] == '*') {
            const char *ce = strstr(p + 2, "*/");
            p = (ce && ce < rb) ? (ce + 2) : rb;
            continue;
        }
        if (p + 1 < rb && p[0] == '/' && p[1] == '/') {
            const char *nl = strchr(p + 2, '\n');
            p = (nl && nl < rb) ? (nl + 1) : rb;
            continue;
        }
        if (*p == '#') {
            while (p < rb && *p != '\n') p++;
            continue;
        }
        /* Find statement end ';' at nested brace depth 0 */
        const char *st = p;
        int bd = 0, pd = 0;
        while (p < rb) {
            if (p + 1 < rb && p[0] == '/' && p[1] == '*') {
                const char *ce = strstr(p + 2, "*/");
                p = (ce && ce < rb) ? (ce + 2) : rb;
                continue;
            }
            if (p + 1 < rb && p[0] == '/' && p[1] == '/') {
                const char *nl = strchr(p + 2, '\n');
                p = (nl && nl < rb) ? (nl + 1) : rb;
                continue;
            }
            if (*p == '{') bd++;
            else if (*p == '}' && bd > 0) bd--;
            else if (*p == '(') pd++;
            else if (*p == ')' && pd > 0) pd--;
            else if (*p == ';' && bd == 0 && pd == 0) break;
            p++;
        }
        if (p >= rb || *p != ';') break;
        const char *semi = p++;

        /* Grab optional same-line trailing comment */
        char doc[160] = "";
        const char *eol = semi + 1;
        while (eol < rb && *eol != '\n') eol++;
        gdt_extract_inline_comment(semi + 1, eol, doc, sizeof(doc));

        /* Collapse declaration without internal comments */
        char decl[512];
        size_t dl = 0u;
        bool prev_sp = true;
        for (const char *q = st; q < semi && dl + 1u < sizeof(decl); ) {
            if (q + 1 < semi && q[0] == '/' && q[1] == '*') {
                const char *ce = strstr(q + 2, "*/");
                q = (ce && ce < semi) ? (ce + 2) : semi;
                continue;
            }
            if (q + 1 < semi && q[0] == '/' && q[1] == '/') {
                const char *nl = strchr(q + 2, '\n');
                q = (nl && nl < semi) ? (nl + 1) : semi;
                continue;
            }
            if (isspace((unsigned char)*q)) {
                if (!prev_sp) { decl[dl++] = ' '; prev_sp = true; }
                q++;
            } else {
                decl[dl++] = *q++;
                prev_sp = false;
            }
        }
        while (dl > 0u && decl[dl - 1u] == ' ') dl--;
        decl[dl] = '\0';
        if (dl == 0u) continue;

        /* Skip nested struct/union anonymous bodies by recursing if no trailing name */
        if (strchr(decl, '{') != NULL) {
            const char *nb = strchr(st, '{');
            const char *ne = semi - 1;
            while (ne > st && isspace((unsigned char)*ne)) ne--;
            if (nb && nb < semi && *ne == '}') {
                gdt_parse_struct_members(db, nb, ne);
                continue;
            }
        }

        /* Function pointer field: ret (*name)(args...) */
        const char *fp_open = strstr(decl, "(*");
        if (fp_open) {
            const char *ns = fp_open + 2;
            while (*ns && isspace((unsigned char)*ns)) ns++;
            const char *ne = ns;
            while (*ne && (isalnum((unsigned char)*ne) || *ne == '_')) ne++;
            size_t nlen = (size_t)(ne - ns);
            if (nlen > 0u && nlen < sizeof(db->members[0].name)) {
                gdt_member_t *m = &db->members[db->member_count++];
                memset(m, 0, sizeof(*m));
                memcpy(m->name, ns, nlen);
                m->name[nlen] = '\0';
                snprintf(m->type_or_val, sizeof(m->type_or_val), "%.127s", decl);
                snprintf(m->doc, sizeof(m->doc), "%.159s", doc);
            }
            continue;
        }

        /* Standard field(s): type a, b[N]; (supports comma-separated declarators) */
        /* Find base type prefix before first declarator name */
        const char *first_comma = strchr(decl, ',');
        const char *seg_end = first_comma ? first_comma : (decl + dl);
        const char *arr_br = (const char *)memchr(decl, '[', (size_t)(seg_end - decl));
        const char *name_end = arr_br ? arr_br : seg_end;
        while (name_end > decl && isspace((unsigned char)name_end[-1])) name_end--;
        const char *name_start = name_end;
        while (name_start > decl && (isalnum((unsigned char)name_start[-1]) || name_start[-1] == '_')) name_start--;
        if (name_start == name_end) continue;

        /* Base type is everything before name_start (keep trailing '*' with base type for single decl) */
        char base_type[128];
        const char *bt_end = name_start;
        while (bt_end > decl && isspace((unsigned char)bt_end[-1])) bt_end--;
        if (first_comma) {
            while (bt_end > decl && (bt_end[-1] == '*' || isspace((unsigned char)bt_end[-1]))) bt_end--;
        }
        size_t btl = (size_t)(bt_end - decl);
        if (btl >= sizeof(base_type)) btl = sizeof(base_type) - 1u;
        memcpy(base_type, decl, btl);
        base_type[btl] = '\0';

        if (!first_comma) {
            gdt_member_t *m = &db->members[db->member_count++];
            memset(m, 0, sizeof(*m));
            size_t nl = (size_t)(name_end - name_start);
            if (nl >= sizeof(m->name)) nl = sizeof(m->name) - 1u;
            memcpy(m->name, name_start, nl);
            m->name[nl] = '\0';
            if (arr_br) {
                snprintf(m->type_or_val, sizeof(m->type_or_val), "%.96s%.30s", base_type, arr_br);
            } else {
                snprintf(m->type_or_val, sizeof(m->type_or_val), "%.127s", base_type);
            }
            snprintf(m->doc, sizeof(m->doc), "%.159s", doc);
        } else {
            const char *cur = name_start;
            while (cur < decl + dl && db->member_count < GDT_MAX_MEMBERS) {
                while (cur < decl + dl && (*cur == ',' || isspace((unsigned char)*cur))) cur++;
                if (cur >= decl + dl) break;
                const char *nxt = strchr(cur, ',');
                const char *se  = nxt ? nxt : (decl + dl);
                while (se > cur && isspace((unsigned char)se[-1])) se--;
                int ptrs = 0;
                while (cur < se && (*cur == '*' || isspace((unsigned char)*cur))) {
                    if (*cur == '*') ptrs++;
                    cur++;
                }
                const char *ab = (const char *)memchr(cur, '[', (size_t)(se - cur));
                const char *ne = ab ? ab : se;
                while (ne > cur && isspace((unsigned char)ne[-1])) ne--;
                size_t nl = (size_t)(ne - cur);
                if (nl > 0u) {
                    gdt_member_t *m = &db->members[db->member_count++];
                    memset(m, 0, sizeof(*m));
                    if (nl >= sizeof(m->name)) nl = sizeof(m->name) - 1u;
                    memcpy(m->name, cur, nl);
                    m->name[nl] = '\0';
                    snprintf(m->type_or_val, sizeof(m->type_or_val), "%.100s%s%.*s",
                             base_type, ptrs ? " *" : "", ab ? (int)(se - ab) : 0, ab ? ab : "");
                    snprintf(m->doc, sizeof(m->doc), "%.159s", doc);
                }
                cur = nxt ? (nxt + 1) : se;
            }
        }
    }
}

static void gdt_parse_enum_members(gdt_db_t *db, const char *lb, const char *rb) {
    const char *p = lb + 1;
    while (p < rb && db->member_count < GDT_MAX_MEMBERS) {
        while (p < rb && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= rb) break;
        if (p + 1 < rb && p[0] == '/' && p[1] == '*') {
            const char *ce = strstr(p + 2, "*/");
            p = (ce && ce < rb) ? (ce + 2) : rb;
            continue;
        }
        if (p + 1 < rb && p[0] == '/' && p[1] == '/') {
            const char *nl = strchr(p + 2, '\n');
            p = (nl && nl < rb) ? (nl + 1) : rb;
            continue;
        }
        if (!isalpha((unsigned char)*p) && *p != '_') { p++; continue; }
        const char *ns = p;
        while (p < rb && (isalnum((unsigned char)*p) || *p == '_')) p++;
        size_t nlen = (size_t)(p - ns);
        char ename[80];
        if (nlen >= sizeof(ename)) nlen = sizeof(ename) - 1u;
        memcpy(ename, ns, nlen);
        ename[nlen] = '\0';

        while (p < rb && (*p == ' ' || *p == '\t')) p++;
        char val[128] = "";
        if (p < rb && *p == '=') {
            p++;
            const char *vs = p;
            int pd = 0;
            while (p < rb && !(*p == ',' && pd == 0) && *p != '\n') {
                if (p + 1 < rb && p[0] == '/' && (p[1] == '*' || p[1] == '/')) break;
                if (*p == '(') pd++;
                else if (*p == ')' && pd > 0) pd--;
                p++;
            }
            gdt_collapse_ws(vs, (size_t)(p - vs), val, sizeof(val));
        }
        while (p < rb && (*p == ' ' || *p == '\t' || *p == ',')) p++;
        char doc[160] = "";
        const char *eol = p;
        while (eol < rb && *eol != '\n') eol++;
        gdt_extract_inline_comment(p, eol, doc, sizeof(doc));
        while (p < rb && *p != ',' && *p != '\n') p++;

        gdt_member_t *m = &db->members[db->member_count++];
        memset(m, 0, sizeof(*m));
        snprintf(m->name, sizeof(m->name), "%s", ename);
        snprintf(m->type_or_val, sizeof(m->type_or_val), "%s", val);
        snprintf(m->doc, sizeof(m->doc), "%s", doc);
    }
}

static void gdt_scan_header(gdt_db_t *db, const char *full_path, const char *hdr_inc) {
    FILE *fp = fopen(full_path, "rb");
    if (!fp) return;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return; }
    long sz = ftell(fp);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(fp); return; }
    rewind(fp);
    char *src = (char *)malloc((size_t)sz + 1u);
    if (!src) { fclose(fp); return; }
    size_t rd = fread(src, 1u, (size_t)sz, fp);
    fclose(fp);
    src[rd] = '\0';

    const char *p = src;
    int brace_depth = 0;
    while (*p && db->type_count < GDT_MAX_TYPES) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        if (p[0] == '/' && p[1] == '*') {
            const char *ce = strstr(p + 2, "*/");
            p = ce ? (ce + 2) : (p + strlen(p));
            continue;
        }
        if (p[0] == '/' && p[1] == '/') {
            const char *nl = strchr(p + 2, '\n');
            p = nl ? (nl + 1) : (p + strlen(p));
            continue;
        }
        if (*p == '#') {
            while (*p) {
                if (*p == '\\' && p[1] == '\n') { p += 2; continue; }
                if (*p == '\n') { p++; break; }
                p++;
            }
            continue;
        }
        if (strncmp(p, "extern \"C\"", 10) == 0) {
            const char *b = strchr(p, '{');
            p = b ? (b + 1) : (p + 10);
            continue;
        }
        if (*p == '{') { brace_depth++; p++; continue; }
        if (*p == '}') { if (brace_depth > 0) brace_depth--; p++; continue; }
        if (brace_depth > 0) { p++; continue; }

        /* Standalone `enum { ... };` optionally followed by `typedef uint8_t ig_*_t;` */
        if (strncmp(p, "enum", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == '{')) {
            const char *st = p;
            p = gdt_skip_stmt(p);
            const char *lb = (const char *)memchr(st, '{', (size_t)(p - st));
            const char *rb = lb ? (const char *)memchr(lb, '}', (size_t)(p - lb)) : NULL;
            const char *q = p;
            while (*q && isspace((unsigned char)*q)) q++;
            if (lb && rb && strncmp(q, "typedef", 7) == 0 && isspace((unsigned char)q[7])) {
                const char *semi = strchr(q, ';');
                if (semi && semi - q < 96) {
                    const char *te = semi - 1;
                    while (te > q && isspace((unsigned char)*te)) te--;
                    const char *ts = te + 1;
                    while (te > q && (isalnum((unsigned char)te[-1]) || te[-1] == '_')) te--;
                    size_t tl = (size_t)(ts - te);
                    if (tl > 3u && tl < 80u && strncmp(te, "ig_", 3) == 0) {
                        char tname[80];
                        memcpy(tname, te, tl); tname[tl] = '\0';
                        if (!gdt_has_type(db, tname)) {
                            gdt_type_t *t = &db->types[db->type_count++];
                            memset(t, 0, sizeof(*t));
                            snprintf(t->name, sizeof(t->name), "%s", tname);
                            snprintf(t->header, sizeof(t->header), "%s", hdr_inc);
                            snprintf(t->signature, sizeof(t->signature), "typedef enum %s", tname);
                            t->kind = 1u;
                            t->member_start = db->member_count;
                            gdt_parse_enum_members(db, lb, rb);
                            t->member_count = db->member_count - t->member_start;
                        }
                    }
                }
            }
            continue;
        }

        if (strncmp(p, "typedef", 7) == 0 && isspace((unsigned char)p[7])) {
            const char *st = p;
            p = gdt_skip_stmt(p);
            const char *end = p - 1;
            while (end > st && (*end == ';' || isspace((unsigned char)*end))) end--;

            /* Callback typedef: typedef ret (*ig_*_fn)(...); */
            if (end > st && *end == ')') {
                const char *fp_p = strstr(st, "(*");
                if (fp_p && fp_p < end) {
                    const char *ns = fp_p + 2;
                    while (ns < end && isspace((unsigned char)*ns)) ns++;
                    const char *ne = ns;
                    while (ne < end && (isalnum((unsigned char)*ne) || *ne == '_')) ne++;
                    size_t nl = (size_t)(ne - ns);
                    if (nl > 3u && nl < 80u && strncmp(ns, "ig_", 3) == 0) {
                        char tname[80];
                        memcpy(tname, ns, nl); tname[nl] = '\0';
                        if (!gdt_has_type(db, tname)) {
                            gdt_type_t *t = &db->types[db->type_count++];
                            memset(t, 0, sizeof(*t));
                            snprintf(t->name, sizeof(t->name), "%s", tname);
                            snprintf(t->header, sizeof(t->header), "%s", hdr_inc);
                            gdt_collapse_ws(st, (size_t)(p - st), t->signature, sizeof(t->signature));
                            t->kind = 2u;
                        }
                    }
                }
                continue;
            }

            if (end <= st || !(isalnum((unsigned char)*end) || *end == '_')) continue;
            const char *ne = end + 1;
            while (end > st && (isalnum((unsigned char)end[-1]) || end[-1] == '_')) end--;
            size_t nl = (size_t)(ne - end);
            if (nl <= 3u || nl >= 80u || strncmp(end, "ig_", 3) != 0) continue;
            char tname[80];
            memcpy(tname, end, nl); tname[nl] = '\0';
            if (gdt_has_type(db, tname)) continue;

            const char *lb = (const char *)memchr(st, '{', (size_t)(end - st));
            const char *rb = NULL;
            if (lb) {
                /* Find matching closing '}' for the outermost '{' */
                int bd = 0;
                for (const char *q = lb; q < end; q++) {
                    if (*q == '{') bd++;
                    else if (*q == '}') { if (--bd == 0) { rb = q; break; } }
                }
            }
            bool is_enum   = (strstr(st, "enum") != NULL && strstr(st, "enum") < st + 16);
            bool is_struct = (strstr(st, "struct") != NULL && strstr(st, "struct") < st + 16);
            if (lb && rb && (is_struct || is_enum)) {
                gdt_type_t *t = &db->types[db->type_count++];
                memset(t, 0, sizeof(*t));
                snprintf(t->name, sizeof(t->name), "%s", tname);
                snprintf(t->header, sizeof(t->header), "%s", hdr_inc);
                snprintf(t->signature, sizeof(t->signature), "typedef %s %s",
                         is_enum ? "enum" : "struct", tname);
                t->kind = is_enum ? 1u : 0u;
                t->member_start = db->member_count;
                if (is_enum) gdt_parse_enum_members(db, lb, rb);
                else         gdt_parse_struct_members(db, lb, rb);
                t->member_count = db->member_count - t->member_start;
            }
            continue;
        }
        p++;
    }
    free(src);
}

static int gdt_cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void gdt_collect_all(gdt_db_t *db) {
    memset(db, 0, sizeof(*db));
    DIR *dp = opendir("include/igni/core");
    if (!dp) return;
    char *names[128];
    size_t n = 0u;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL && n < 128u) {
        size_t l = strlen(de->d_name);
        if (l > 2u && strcmp(de->d_name + l - 2u, ".h") == 0) {
            names[n] = (char *)malloc(l + 1u);
            if (names[n]) { memcpy(names[n], de->d_name, l + 1u); n++; }
        }
    }
    closedir(dp);
    if (n > 1u) qsort(names, n, sizeof(names[0]), gdt_cmp_str);
    for (size_t i = 0u; i < n; i++) {
        char path[256], inc[96];
        snprintf(path, sizeof(path), "include/igni/core/%s", names[i]);
        snprintf(inc,  sizeof(inc),  "%s", names[i]);
        gdt_scan_header(db, path, inc);
        free(names[i]);
    }
    gdt_scan_header(db, "include/igni/igni.h", "igni.h");
    gdt_scan_header(db, "include/igni/backends/ig_asset_load.h", "backends/ig_asset_load.h");
}

#endif /* IGNI_GEN_DOC_TYPES_H */
