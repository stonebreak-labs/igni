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
#include "ig_minipng.h"
#include "igni_init_blob_z.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool path_is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool path_exists(const char *path) {
    struct stat st;
    return lstat(path, &st) == 0;
}

static bool mkdir_p(const char *path) {
    char tmp[512];
    int n = snprintf(tmp, sizeof(tmp), "%s", path);
    if (n < 0 || (size_t)n >= sizeof(tmp)) return false;
    size_t len = (size_t)n;
    while (len > 1u && tmp[len - 1u] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && (errno != EEXIST || !path_is_dir(tmp))) return false;
            *p = '/';
        }
    }
    return (mkdir(tmp, 0755) == 0 || (errno == EEXIST && path_is_dir(tmp)));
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

char *igni_blob_inflate(const unsigned int **out_offs) {
    char *buf = (char *)malloc(IGNI_INIT_BLOB_RAW_SIZE);
    if (!buf) return NULL;
    size_t out_len = 0u;
    if (!ig_minipng_inflate_raw(k_igni_init_blob_z, IGNI_INIT_BLOB_Z_SIZE,
                                (uint8_t *)buf, IGNI_INIT_BLOB_RAW_SIZE, &out_len) ||
        out_len != IGNI_INIT_BLOB_RAW_SIZE) {
        free(buf);
        return NULL;
    }
    if (out_offs) *out_offs = k_igni_init_tmpl_off;
    return buf;
}

static void write_expanded_str(FILE *fp, const char *p,
                               const char *app_name, const char *igni_dir) {
    while (*p) {
        if (*p == '@') {
            if (strncmp(p, "@APP@", 5) == 0) {
                fputs(app_name, fp);
                p += 5;
                continue;
            }
            if (strncmp(p, "@IGNI_DIR@", 10) == 0) {
                fputs(igni_dir ? igni_dir : "", fp);
                p += 10;
                continue;
            }
            if (strncmp(p, "@VER@", 5) == 0) {
                fputs(IGNI_VERSION_TAG, fp);
                p += 5;
                continue;
            }
        }
        fputc(*p++, fp);
    }
}

static void write_expanded_tmpl(FILE *fp, const char *blob, int idx,
                                const char *app_name, const char *igni_dir) {
    write_expanded_str(fp, blob + k_igni_init_tmpl_off[idx], app_name, igni_dir);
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
    return s && (strcmp(s, "hello") == 0 || strcmp(s, "dashboard") == 0 ||
                 strcmp(s, "editor") == 0 || igni_doc_is_blueprint(s));
}

static bool write_extra_file(const char *target_dir, const char *rel_path,
                             const char *content, const char *app_name, const char *igni_dir) {
    char full[768];
    int n = snprintf(full, sizeof(full), "%s/%s", target_dir, rel_path);
    if (n < 0 || (size_t)n >= sizeof(full)) return false;
    char parent[768];
    snprintf(parent, sizeof(parent), "%s", full);
    char *slash = strrchr(parent, '/');
    if (slash && slash > parent) {
        *slash = '\0';
        if (!mkdir_p(parent)) return false;
    }
    FILE *fp = fopen(full, "wb");
    if (!fp) return false;
    write_expanded_str(fp, content, app_name, igni_dir);
    bool err = ferror(fp) != 0;
    return (fclose(fp) == 0) && !err;
}

static bool check_no_overwrite(const char *main_path, const char *mk_path,
                               const char *html_path, const char *gi_path,
                               const char *extra_full, const char *extra_rel,
                               bool json) {
    const char *paths[5] = { main_path, mk_path, html_path, gi_path, extra_full };
    const char *names[5] = { "main.c", "Makefile", "index.html", ".gitignore", extra_rel };
    for (int i = 0; i < 5; i++) {
        if (paths[i] && paths[i][0] && path_exists(paths[i])) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "target file '%s' already exists (pass --force to overwrite)",
                     names[i] ? names[i] : paths[i]);
            init_emit_error(json, msg);
            return false;
        }
    }
    return true;
}

static int write_scaffold_files(const char *target_dir, const char *app_name,
                                const char *tmpl, bool canonical, bool is_bp,
                                bool force, const char *detected_igni, bool json) {
    char main_path[640], mk_path[640], html_path[640], gi_path[640], extra_path[768];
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

    char *bp_main = NULL, *bp_extra_path = NULL, *bp_extra_src = NULL;
    if (is_bp && !igni_doc_copy_blueprint(tmpl, &bp_main, &bp_extra_path, &bp_extra_src)) {
        init_emit_error(json, "failed to load embedded blueprint");
        return 1;
    }

    bool has_extra = (bp_extra_path && bp_extra_path[0] && bp_extra_src && bp_extra_src[0]);
    extra_path[0] = '\0';
    if (has_extra) {
        int n_ex = snprintf(extra_path, sizeof(extra_path), "%s/%s", target_dir, bp_extra_path);
        if (n_ex < 0 || (size_t)n_ex >= sizeof(extra_path)) {
            free(bp_main); free(bp_extra_path); free(bp_extra_src);
            init_emit_error(json, "companion blueprint file path too long");
            return 2;
        }
    }

    if (!force && !check_no_overwrite(main_path, mk_path, html_path, gi_path,
                                      has_extra ? extra_path : NULL, bp_extra_path, json)) {
        free(bp_main); free(bp_extra_path); free(bp_extra_src);
        return 1;
    }

    char *tmpl_blob = igni_blob_inflate(NULL);
    if (!tmpl_blob) {
        free(bp_main); free(bp_extra_path); free(bp_extra_src);
        init_emit_error(json, "failed to inflate embedded project templates");
        return 1;
    }

    FILE *fm = fopen(main_path, "wb");
    if (!fm) {
        free(tmpl_blob); free(bp_main); free(bp_extra_path); free(bp_extra_src);
        init_emit_error(json, "failed to open main.c for writing");
        return 1;
    }
    if (is_bp) {
        write_expanded_str(fm, bp_main, app_name, detected_igni);
    } else {
        int main_idx = (strcmp(tmpl, "dashboard") == 0) ? 1
                     : (strcmp(tmpl, "editor") == 0)    ? 2
                     : (canonical ? 13 : 0);
        write_expanded_tmpl(fm, tmpl_blob, main_idx, app_name, detected_igni);
    }
    bool fm_err = ferror(fm) != 0;
    if (fclose(fm) != 0 || fm_err) {
        free(tmpl_blob); free(bp_main); free(bp_extra_path); free(bp_extra_src);
        init_emit_error(json, "failed to write main.c");
        return 1;
    }

    bool wrote_extra = false;
    if (has_extra) {
        if (!write_extra_file(target_dir, bp_extra_path, bp_extra_src, app_name, detected_igni)) {
            free(tmpl_blob); free(bp_main); free(bp_extra_path); free(bp_extra_src);
            init_emit_error(json, "failed to write companion blueprint file");
            return 1;
        }
        wrote_extra = true;
    }

    FILE *fmk = fopen(mk_path, "wb");
    FILE *fhtml = fmk ? fopen(html_path, "wb") : NULL;
    if (!fmk || !fhtml) {
        if (fmk) fclose(fmk);
        if (fhtml) fclose(fhtml);
        free(tmpl_blob); free(bp_main); free(bp_extra_path); free(bp_extra_src);
        init_emit_error(json, "failed to open Makefile or index.html for writing");
        return 1;
    }
    write_expanded_tmpl(fmk, tmpl_blob, 3, app_name, detected_igni);
    write_expanded_tmpl(fhtml, tmpl_blob, 4, app_name, detected_igni);
    bool fmk_err = ferror(fmk) != 0;
    bool fhtml_err = ferror(fhtml) != 0;
    bool mk_ok = (fclose(fmk) == 0) && !fmk_err;
    bool html_ok = (fclose(fhtml) == 0) && !fhtml_err;
    free(tmpl_blob);
    if (!mk_ok || !html_ok) {
        free(bp_main); free(bp_extra_path); free(bp_extra_src);
        init_emit_error(json, "failed to write Makefile or index.html");
        return 1;
    }

    FILE *fgi = fopen(gi_path, "wb");
    bool gi_ok = false;
    if (fgi) {
        fprintf(fgi,
                "%s\n%s-release\n%s.wasm\n%s.wasm.o\n"
                "igni_host.js\nigni_webgpu.js\nigni_webgl2.js\nigni_web_os.js\n"
                "shaders/webgpu/\nshaders/webgl2/\nbuild/\n*.o\n",
                app_name, app_name, app_name, app_name);
        bool gi_err = ferror(fgi) != 0;
        gi_ok = (fclose(fgi) == 0) && !gi_err;
    }
    if (!gi_ok) {
        free(bp_main); free(bp_extra_path); free(bp_extra_src);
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
        if (is_bp) {
            fputs(",\"blueprint\":", stdout);
            init_json_escape_fputs(stdout, tmpl);
        }
        fprintf(stdout, ",\"syntax\":\"%s\"", canonical ? "canonical" : "short");
        fputs(",\"files\":[\"main.c\",\"Makefile\",\"index.html\",\".gitignore\"", stdout);
        if (wrote_extra) {
            fputc(',', stdout);
            init_json_escape_fputs(stdout, bp_extra_path);
        }
        fputs("]}\n", stdout);
    } else {
        printf("Scaffolded Igni " IGNI_VERSION_TAG " project '%s' (%s) in %s\n"
               "  Next: igni check %s --stress-text\n",
               app_name, tmpl, target_dir, target_dir);
    }
    free(bp_main); free(bp_extra_path); free(bp_extra_src);
    return 0;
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
    bool        bp_req     = false;
    bool        canonical  = false;
    bool        force      = false;
    const char *out_dir    = NULL;
    const char *igni_dir   = NULL;
    bool        json       = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) json = true;
    }

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--template") == 0) {
            if (i + 1 >= argc) { init_emit_error(json, "--template requires a value"); return 2; }
            tmpl = argv[++i];
            tmpl_set = true;
        } else if (strcmp(argv[i], "--blueprint") == 0 || strcmp(argv[i], "-b") == 0) {
            if (i + 1 >= argc) { init_emit_error(json, "--blueprint requires a value"); return 2; }
            tmpl = argv[++i];
            tmpl_set = true;
            bp_req = true;
        } else if (strcmp(argv[i], "--canonical") == 0 || strcmp(argv[i], "--long-names") == 0) {
            canonical = true;
        } else if (strcmp(argv[i], "--force") == 0 || strcmp(argv[i], "-f") == 0) {
            force = true;
        } else if (strcmp(argv[i], "--out") == 0) {
            if (i + 1 >= argc) { init_emit_error(json, "--out requires a value"); return 2; }
            out_dir = argv[++i];
        } else if (strcmp(argv[i], "--igni-dir") == 0) {
            if (i + 1 >= argc) { init_emit_error(json, "--igni-dir requires a value"); return 2; }
            igni_dir = argv[++i];
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage:\n"
                   "  igni init <dir|app-name> [--blueprint <name>] [--canonical] [--force] [--igni-dir <path>] [--json]\n"
                   "  igni init <hello|dashboard|editor> <dir> [--canonical] [--force] [--igni-dir <path>] [--json]\n"
                   "  igni init <app-name> [--template hello|dashboard|editor] [--out <dir>] [--force] [--json]\n"
                   "Blueprints: ide-inspector, media-shader, utility-popout, data-saas, ai-workstation\n"
                   "Default syntax: <igni/short.h> (use --canonical or --long-names for <igni/igni.h> on 'hello').\n");
            return 0;
        } else if (argv[i][0] == '-') {
            char msg[160];
            snprintf(msg, sizeof(msg), "unknown option '%s'", argv[i]);
            init_emit_error(json, msg);
            return 2;
        } else if (npos < 2) {
            pos[npos++] = argv[i];
        } else {
            init_emit_error(json, "too many positional arguments");
            return 2;
        }
    }

    char derived_name[128] = "";
    const char *app_name = NULL;
    if (npos == 2 && !tmpl_set && is_known_template(pos[0])) {
        tmpl = pos[0];
        if (!out_dir) out_dir = pos[1];
        derive_app_name_from_dir(out_dir, tmpl, derived_name, sizeof(derived_name));
        app_name = derived_name;
    } else if (npos == 1 && !out_dir && strchr(pos[0], '/') != NULL) {
        out_dir = pos[0];
        derive_app_name_from_dir(out_dir, tmpl, derived_name, sizeof(derived_name));
        app_name = derived_name;
    } else if (npos >= 1) {
        app_name = pos[0];
        if (npos == 2 && !out_dir) out_dir = pos[1];
    }

    if (!app_name || !app_name[0]) {
        init_emit_error(json, "<dir|app-name> or <template> <dir> is required");
        return 2;
    }
    bool is_bp = igni_doc_is_blueprint(tmpl);
    if (bp_req && !is_bp) {
        init_emit_error(json, "unknown blueprint (expected ide-inspector|media-shader|utility-popout|data-saas|ai-workstation)");
        return 2;
    }
    if (!is_known_template(tmpl)) {
        init_emit_error(json, "unknown template (expected hello|dashboard|editor or a blueprint name)");
        return 2;
    }
    if (canonical && strcmp(tmpl, "hello") != 0) {
        init_emit_error(json, "--canonical is only supported for the starter 'hello' template");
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
    return write_scaffold_files(target_dir, app_name, tmpl, canonical, is_bp, force, detected_igni, json);
}
