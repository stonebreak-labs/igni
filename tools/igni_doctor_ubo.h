#ifndef IGNI_DOCTOR_UBO_H
#define IGNI_DOCTOR_UBO_H

/*
 * tools/igni_doctor_ubo.h — IgShaderUbo Field, Byte-Size & Dual-Sampler Drift Gate
 *
 * Included by tools/igni_doctor.c to mechanically verify that:
 *   1. include/igni/core/ig_shader.h preserves the locked 512-byte (32 x vec4)
 *      IgShaderUbo contract and contiguous field-slot comments.
 *   2. src/core/ig_shader_transpile.c and tools/igni_shader.c accept/emit the
 *      exact same IgShaderUbo fields and order as include/igni/core/ig_shader.h.
 *   3. skills/igni-shaders/SKILL.md documents the exact byte size, exact
 *      IgShaderUbo vec4 fields/order/array length, and dual u_image + u_image_b
 *      sampler bindings (binding = 1 and binding = 2).
 */

#define SH_UBO_MAX_FIELDS 16u

typedef struct {
    char     name[64];
    uint32_t array_len; /* 0 for scalar vec4, >0 for vec4[N] */
    int      line;
} sh_ubo_field_t;

static bool sh_parse_ident(const char **pp, char *out, size_t cap) {
    const char *p = *pp;
    while (*p == ' ' || *p == '\t') p++;
    if (!(*p == '_' || isalpha((unsigned char)*p))) return false;
    size_t n = 0u;
    while (*p && (isalnum((unsigned char)*p) || *p == '_')) {
        if (n + 1u < cap) out[n++] = *p;
        p++;
    }
    out[n] = '\0';
    *pp = p;
    return n > 0u;
}

static bool sh_parse_header_contract(const char *hdr_txt,
                                     uint32_t *std_vec4s_out,
                                     uint32_t *param_vec4s_out,
                                     uint32_t *ubo_bytes_out,
                                     sh_ubo_field_t fields[SH_UBO_MAX_FIELDS],
                                     uint32_t *field_count_out) {
    uint32_t std_v = 0u, param_v = 0u;
    bool has_std   = doc_parse_define_u32(hdr_txt, "IG_SHADER_STD_VEC4S", &std_v);
    bool has_param = doc_parse_define_u32(hdr_txt, "IG_SHADER_PARAM_VEC4S", &param_v);
    if (!has_std || !has_param || std_v == 0u || param_v == 0u || std_v + 1u > SH_UBO_MAX_FIELDS) {
        add_drift("include/igni/core/ig_shader.h", 0, "SHADER_UBO_DRIFT",
                  "Missing or invalid IG_SHADER_STD_VEC4S / IG_SHADER_PARAM_VEC4S macros");
        return false;
    }

    uint32_t total_v   = std_v + param_v;
    uint32_t ubo_bytes = total_v * 16u;
    *std_vec4s_out   = std_v;
    *param_vec4s_out = param_v;
    *ubo_bytes_out   = ubo_bytes;

    if (ubo_bytes != 512u || strstr(hdr_txt, "IG_SHADER_UBO_BYTES") == NULL) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "IgShaderUbo contract drifted from locked 512-byte ABI (computed %u bytes = %u x vec4)",
                 (unsigned)ubo_bytes, (unsigned)total_v);
        add_drift("include/igni/core/ig_shader.h", 0, "SHADER_UBO_DRIFT", msg);
    }

    char sz_pat[32];
    snprintf(sz_pat, sizeof(sz_pat), "%u-byte", (unsigned)ubo_bytes);
    if (strstr(hdr_txt, sz_pat) == NULL) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "include/igni/core/ig_shader.h header comment missing '%s' size contract", sz_pat);
        add_drift("include/igni/core/ig_shader.h", 0, "SHADER_UBO_DRIFT", msg);
    }

    bool seen_slot[SH_UBO_MAX_FIELDS];
    memset(seen_slot, 0, sizeof(seen_slot));
    memset(fields, 0, SH_UBO_MAX_FIELDS * sizeof(sh_ubo_field_t));

    const char *p = hdr_txt;
    int lno = 0;
    while (*p) {
        lno++;
        const char *eol = strchr(p, '\n');
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        char line[512];
        size_t cp = llen < sizeof(line) - 1u ? llen : sizeof(line) - 1u;
        memcpy(line, p, cp);
        line[cp] = '\0';

        const char *s = line;
        while (*s == ' ' || *s == '\t' || *s == '*') s++;
        if (isdigit((unsigned char)*s)) {
            char *end1 = NULL;
            unsigned long idx = strtoul(s, &end1, 10);
            if (end1 && end1 > s && *end1 == ':' && idx < (unsigned long)std_v) {
                const char *np = end1 + 1;
                char name[64];
                if (sh_parse_ident(&np, name, sizeof(name))) {
                    snprintf(fields[idx].name, sizeof(fields[idx].name), "%s", name);
                    fields[idx].array_len = 0u;
                    fields[idx].line      = lno;
                    seen_slot[idx]        = true;
                }
            } else if (end1 && end1 > s && end1[0] == '.' && end1[1] == '.') {
                char *end2 = NULL;
                unsigned long hi = strtoul(end1 + 2, &end2, 10);
                if (end2 && *end2 == ':' && idx == (unsigned long)std_v &&
                    hi == (unsigned long)(total_v - 1u)) {
                    const char *np = end2 + 1;
                    char name[64];
                    if (sh_parse_ident(&np, name, sizeof(name))) {
                        uint32_t arr_len = param_v;
                        if (*np == '[') {
                            unsigned long lo_i = 0u, hi_i = 0u;
                            if (sscanf(np, "[%lu..%lu]", &lo_i, &hi_i) == 2 && lo_i == 0u) {
                                arr_len = (uint32_t)(hi_i + 1u);
                            }
                        }
                        snprintf(fields[std_v].name, sizeof(fields[std_v].name), "%s", name);
                        fields[std_v].array_len = arr_len;
                        fields[std_v].line      = lno;
                        seen_slot[std_v]        = true;
                    }
                }
            }
        }
        p = eol ? (eol + 1) : (p + llen);
    }

    uint32_t need = std_v + 1u;
    bool all_found = true;
    for (uint32_t i = 0u; i < need; i++) {
        if (!seen_slot[i]) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "include/igni/core/ig_shader.h missing UBO slot %u field comment", (unsigned)i);
            add_drift("include/igni/core/ig_shader.h", 0, "SHADER_UBO_DRIFT", msg);
            all_found = false;
        }
    }
    if (seen_slot[std_v] && fields[std_v].array_len != param_v) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "include/igni/core/ig_shader.h array field '%.60s' comment count (%u) != IG_SHADER_PARAM_VEC4S (%u)",
                 fields[std_v].name, (unsigned)fields[std_v].array_len, (unsigned)param_v);
        add_drift("include/igni/core/ig_shader.h", fields[std_v].line, "SHADER_UBO_DRIFT", msg);
    }
    *field_count_out = all_found ? need : 0u;
    return all_found;
}

static void sh_check_transpiler_table(const char *txt,
                                      const char *table_name,
                                      const sh_ubo_field_t *hdr_fields,
                                      uint32_t field_count) {
    char pat[64];
    snprintf(pat, sizeof(pat), "%s[", table_name);

    const char *p = txt;
    int tables = 0;
    while ((p = strstr(p, pat)) != NULL) {
        int lno = line_number_at(txt, p);
        const char *rb = strchr(p, ']');
        if (!rb) break;
        const char *eq = rb + 1;
        while (*eq == ' ' || *eq == '\t' || *eq == '\n' || *eq == '\r') eq++;
        if (*eq != '=') {
            p = rb + 1;
            continue;
        }
        const char *brace = strchr(eq, '{');
        const char *end   = brace ? strchr(brace, '}') : NULL;
        if (!brace || !end) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "Transpiler %s[] initializer is missing closing '}'", table_name);
            add_drift("src/core/ig_shader_transpile.c", lno, "SHADER_UBO_DRIFT", msg);
            tables++;
            break;
        }
        tables++;

        uint32_t got = 0u;
        const char *q = brace + 1;
        while (q < end) {
            const char *qs = strchr(q, '"');
            if (!qs || qs >= end) break;
            const char *qe = strchr(qs + 1, '"');
            if (!qe || qe >= end) break;
            size_t n = (size_t)(qe - (qs + 1));
            char name[64];
            if (n >= sizeof(name)) n = sizeof(name) - 1u;
            memcpy(name, qs + 1, n);
            name[n] = '\0';
            if (got < field_count && strcmp(name, hdr_fields[got].name) != 0) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Transpiler %s[%u] = '%.60s' drifts from ig_shader.h ('%.60s')",
                         table_name, (unsigned)got, name, hdr_fields[got].name);
                add_drift("src/core/ig_shader_transpile.c", lno, "SHADER_UBO_DRIFT", msg);
            }
            got++;
            q = qe + 1;
        }
        if (got != field_count) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "Transpiler %s count (%u) != ig_shader.h (%u)",
                     table_name, (unsigned)got, (unsigned)field_count);
            add_drift("src/core/ig_shader_transpile.c", lno, "SHADER_UBO_DRIFT", msg);
        }
        p = end + 1;
    }

    if (tables == 0) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Transpiler missing %s[] IgShaderUbo table", table_name);
        add_drift("src/core/ig_shader_transpile.c", 0, "SHADER_UBO_DRIFT", msg);
    }
}

static void sh_check_transpiler_ubo(const char *root,
                                    const sh_ubo_field_t *hdr_fields,
                                    uint32_t field_count) {
    char path[512];
    snprintf(path, sizeof(path), "%s/src/core/ig_shader_transpile.c", root);
    char *txt = read_file_text(path);
    if (!txt) return;

    sh_check_transpiler_table(txt, "k_ubo_fields", hdr_fields, field_count);
    sh_check_transpiler_table(txt, "k_ubo_names",  hdr_fields, field_count);

    if (strstr(txt, "\"u_image\"") == NULL || strstr(txt, "\"u_image_b\"") == NULL) {
        add_drift("src/core/ig_shader_transpile.c", 0, "SHADER_UBO_DRIFT",
                  "Transpiler missing u_image / u_image_b dual-sampler declarations");
    }
    free(txt);
}

static void sh_check_cli_template_ubo(const char *root,
                                      const sh_ubo_field_t *hdr_fields,
                                      uint32_t field_count,
                                      uint32_t param_vec4s) {
    char path[512];
    snprintf(path, sizeof(path), "%s/tools/igni_shader.c", root);
    char *txt = read_file_text(path);
    if (!txt) return;

    const char *ubo = strstr(txt, "uniform IgShaderUbo {");
    if (!ubo) {
        add_drift("tools/igni_shader.c", 0, "SHADER_UBO_DRIFT",
                  "k_shader_template missing `uniform IgShaderUbo { ... };` declaration");
        free(txt);
        return;
    }
    const char *end = strstr(ubo, "};");
    if (!end) {
        add_drift("tools/igni_shader.c", line_number_at(txt, ubo), "SHADER_UBO_DRIFT",
                  "k_shader_template `uniform IgShaderUbo {` is missing closing `};`");
        free(txt);
        return;
    }

    uint32_t got = 0u;
    const char *q = ubo;
    while ((q = strstr(q, "vec4 ")) != NULL && q < end) {
        int lno = line_number_at(txt, q);
        q += 5;
        char name[64];
        if (!sh_parse_ident(&q, name, sizeof(name))) continue;
        uint32_t arr_len = 0u;
        if (*q == '[') arr_len = (uint32_t)strtoul(q + 1, NULL, 10);
        if (got < field_count) {
            if (strcmp(name, hdr_fields[got].name) != 0) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "igni shader init template UBO slot %u is '%.60s' (ig_shader.h expects '%.60s')",
                         (unsigned)got, name, hdr_fields[got].name);
                add_drift("tools/igni_shader.c", lno, "SHADER_UBO_DRIFT", msg);
            }
            uint32_t want_arr = (got + 1u == field_count) ? param_vec4s : 0u;
            if (arr_len != want_arr) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "igni shader init template field '%.60s' array len %u != expected %u",
                         name, (unsigned)arr_len, (unsigned)want_arr);
                add_drift("tools/igni_shader.c", lno, "SHADER_UBO_DRIFT", msg);
            }
        }
        got++;
    }
    if (got != field_count) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "igni shader init template UBO has %u vec4 fields (ig_shader.h expects %u)",
                 (unsigned)got, (unsigned)field_count);
        add_drift("tools/igni_shader.c", line_number_at(txt, ubo), "SHADER_UBO_DRIFT", msg);
    }
    free(txt);
}

static void sh_check_skill_byte_size(const char *skill_txt, const char *sec_start,
                                     const char *sec_end, uint32_t ubo_bytes) {
    bool saw_exact = false;
    const char *p = sec_start;
    while (p < sec_end) {
        const char *eol = strchr(p, '\n');
        if (!eol || eol > sec_end) eol = sec_end;
        size_t llen = (size_t)(eol - p);
        char line[1024];
        size_t cp = llen < sizeof(line) - 1u ? llen : sizeof(line) - 1u;
        memcpy(line, p, cp);
        line[cp] = '\0';

        bool is_ubo_line = (strstr(line, "IgShaderUbo") != NULL ||
                            strstr(line, "std140") != NULL ||
                            strstr(line, "Uniform Block") != NULL);
        if (is_ubo_line) {
            const char *s = line;
            while (*s) {
                if (isdigit((unsigned char)*s)) {
                    char *ep = NULL;
                    unsigned long v = strtoul(s, &ep, 10);
                    if (ep && ep > s &&
                        (strncmp(ep, "-byte", 5u) == 0 ||
                         strncmp(ep, " byte", 5u) == 0 ||
                         (ep[0] == ' ' && ep[1] == 'B' && !isalnum((unsigned char)ep[2])))) {
                        if (v == (unsigned long)ubo_bytes) {
                            saw_exact = true;
                        } else {
                            char msg[256];
                            snprintf(msg, sizeof(msg),
                                     "skills/igni-shaders/SKILL.md documents %lu-byte IgShaderUbo (ig_shader.h defines %u bytes)",
                                     v, (unsigned)ubo_bytes);
                            add_drift("skills/igni-shaders/SKILL.md",
                                      line_number_at(skill_txt, p), "SHADER_UBO_DRIFT", msg);
                        }
                    }
                    s = ep ? ep : (s + 1);
                } else {
                    s++;
                }
            }
        }
        p = (eol < sec_end && *eol == '\n') ? (eol + 1) : sec_end;
    }
    if (!saw_exact) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "skills/igni-shaders/SKILL.md missing '%u-byte' / '%u B' IgShaderUbo size contract",
                 (unsigned)ubo_bytes, (unsigned)ubo_bytes);
        add_drift("skills/igni-shaders/SKILL.md", line_number_at(skill_txt, sec_start),
                  "SHADER_UBO_DRIFT", msg);
    }
}

static void sh_check_skill_ubo_and_samplers(const char *root,
                                            const sh_ubo_field_t *hdr_fields,
                                            uint32_t field_count,
                                            uint32_t param_vec4s,
                                            uint32_t ubo_bytes) {
    char path[512];
    snprintf(path, sizeof(path), "%s/skills/igni-shaders/SKILL.md", root);
    char *txt = read_file_text(path);
    if (!txt) return;

    const char *sec = strstr(txt, "## 2.");
    if (!sec) sec = strstr(txt, "IgShaderUbo");
    if (!sec) sec = txt;
    const char *ubo_end = strstr(sec, "Optional Bound GPU Textures");
    if (!ubo_end) ubo_end = strstr(sec, "Inputs & Output");
    if (!ubo_end) ubo_end = strstr(sec + 1, "\n## ");
    if (!ubo_end) ubo_end = txt + strlen(txt);

    sh_check_skill_byte_size(txt, sec, ubo_end, ubo_bytes);

    sh_ubo_field_t doc_fields[SH_UBO_MAX_FIELDS];
    uint32_t doc_count = 0u;
    const char *p = sec;
    while (p < ubo_end && doc_count < SH_UBO_MAX_FIELDS) {
        const char *m = strstr(p, "`vec4 ");
        if (!m || m >= ubo_end) break;
        int lno = line_number_at(txt, m);
        const char *q = m + 6;
        char name[64];
        if (sh_parse_ident(&q, name, sizeof(name))) {
            uint32_t arr_len = 0u;
            if (*q == '[') arr_len = (uint32_t)strtoul(q + 1, NULL, 10);
            snprintf(doc_fields[doc_count].name, sizeof(doc_fields[doc_count].name), "%s", name);
            doc_fields[doc_count].array_len = arr_len;
            doc_fields[doc_count].line      = lno;
            doc_count++;
        }
        p = m + 6;
    }

    uint32_t cmp_n = doc_count < field_count ? doc_count : field_count;
    for (uint32_t i = 0u; i < cmp_n; i++) {
        if (strcmp(doc_fields[i].name, hdr_fields[i].name) != 0) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "skills/igni-shaders/SKILL.md IgShaderUbo slot %u documents '%.60s' (ig_shader.h defines '%.60s')",
                     (unsigned)i, doc_fields[i].name, hdr_fields[i].name);
            add_drift("skills/igni-shaders/SKILL.md", doc_fields[i].line, "SHADER_UBO_DRIFT", msg);
        }
        uint32_t want_arr = (i + 1u == field_count) ? param_vec4s : 0u;
        if (doc_fields[i].array_len != want_arr) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "skills/igni-shaders/SKILL.md field '%.60s' array length %u != ig_shader.h (%u)",
                     doc_fields[i].name, (unsigned)doc_fields[i].array_len, (unsigned)want_arr);
            add_drift("skills/igni-shaders/SKILL.md", doc_fields[i].line, "SHADER_UBO_DRIFT", msg);
        }
    }
    if (doc_count != field_count) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "skills/igni-shaders/SKILL.md documents %u IgShaderUbo vec4 fields (ig_shader.h defines %u)",
                 (unsigned)doc_count, (unsigned)field_count);
        add_drift("skills/igni-shaders/SKILL.md", line_number_at(txt, sec), "SHADER_UBO_DRIFT", msg);
    }

    static const char *const k_sampler_reqs[4] = {
        "binding = 1) uniform sampler2D u_image",
        "binding = 2) uniform sampler2D u_image_b",
        "ig_shader_canvas_set_image(",
        "ig_shader_canvas_set_image_b("
    };
    for (size_t i = 0u; i < sizeof(k_sampler_reqs) / sizeof(k_sampler_reqs[0]); i++) {
        if (strstr(txt, k_sampler_reqs[i]) == NULL) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "skills/igni-shaders/SKILL.md missing dual-sampler contract '%s'",
                     k_sampler_reqs[i]);
            add_drift("skills/igni-shaders/SKILL.md", 0, "SHADER_UBO_DRIFT", msg);
        }
    }
    free(txt);
}

static void check_shader_ubo_drift(const char *root) {
    char hdr_p[512];
    snprintf(hdr_p, sizeof(hdr_p), "%s/include/igni/core/ig_shader.h", root);
    char *hdr_txt = read_file_text(hdr_p);
    if (!hdr_txt) return;

    uint32_t std_v = 0u, param_v = 0u, ubo_bytes = 0u, field_count = 0u;
    sh_ubo_field_t hdr_fields[SH_UBO_MAX_FIELDS];
    if (sh_parse_header_contract(hdr_txt, &std_v, &param_v, &ubo_bytes, hdr_fields, &field_count)) {
        sh_check_transpiler_ubo(root, hdr_fields, field_count);
        sh_check_cli_template_ubo(root, hdr_fields, field_count, param_v);
        sh_check_skill_ubo_and_samplers(root, hdr_fields, field_count, param_v, ubo_bytes);
    }
    free(hdr_txt);
}

#endif /* IGNI_DOCTOR_UBO_H */
