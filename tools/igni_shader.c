/*
 * tools/igni_shader.c — Pure-C11 Single-Source Fragment Shader Linter,
 *                       Transpiler (GLSL 450 -> WGSL + WebGL2 ES 3.00 + SPIR-V),
 *                       Minifier, and RFC 1951 DEFLATE C11 Header Packer.
 *
 * Subcommands:
 *   igni shader init <out.frag>
 *   igni shader check [--json] <files...>
 *   igni shader compile [--json] <in.frag> --out <out.h> --prefix <NAME> [--no-spv] [--no-deflate]
 *
 * Delegates in-memory lexing, AST parsing, semantic/portability checking (SH001..SH010),
 * and WGSL / WebGL2 emission to the shared pure-ISO-C11 core transpiler
 * (`include/igni/core/ig_shader_transpile.h` / `src/core/ig_shader_transpile.c`).
 * Direct fork/exec of `glslc -Os` for Vulkan SPIR-V (zero /bin/sh).
 */
#define _POSIX_C_SOURCE 200809L

#include "igni_cmds.h"
#include "ig_deflate.h"
#include "ig_minipng.h"
#include <igni/core/ig_shader_transpile.h>

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* ==================== Minimal Dynamic String Buffer (for glslc stderr) ==================== */

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} sh_sb_t;

static void sb_init(sh_sb_t *sb, size_t cap) {
    if (cap < 256u) cap = 256u;
    sb->data = (char *)malloc(cap);
    sb->len  = 0u;
    sb->cap  = sb->data ? cap : 0u;
    if (sb->data) sb->data[0] = '\0';
}

static void sb_free(sh_sb_t *sb) {
    free(sb->data);
    sb->data = NULL;
    sb->len  = 0u;
    sb->cap  = 0u;
}

static void sb_putn(sh_sb_t *sb, const char *s, size_t n) {
    if (!s || n == 0u) return;
    if (sb->len + n + 1u > sb->cap) {
        size_t ncap = sb->cap ? sb->cap : 256u;
        while (ncap < sb->len + n + 1u) ncap *= 2u;
        char *nd = (char *)realloc(sb->data, ncap);
        if (!nd) return;
        sb->data = nd;
        sb->cap  = ncap;
    }
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

/* ==================== CLI Diagnostic Collector & Printers ==================== */

typedef struct {
    const char *file;
    int         line;
    int         col;
    bool        is_warn;
    char        code[16];
    char        message[256];
    char        hint[256];
} sh_diag_t;

typedef struct {
    sh_diag_t *items;
    size_t     count;
    size_t     cap;
    size_t     errors;
    size_t     warnings;
} sh_diags_t;

static void diags_init(sh_diags_t *d) {
    memset(d, 0, sizeof(*d));
}

static void diags_free(sh_diags_t *d) {
    free(d->items);
    memset(d, 0, sizeof(*d));
}

static void diag_add(sh_diags_t *d, const char *file, int line, int col,
                     bool is_warn, const char *code,
                     const char *msg, const char *hint) {
    if (d->count >= 128u) return;
    if (d->count >= d->cap) {
        size_t ncap = d->cap ? d->cap * 2u : 16u;
        sh_diag_t *ni = (sh_diag_t *)realloc(d->items, ncap * sizeof(sh_diag_t));
        if (!ni) return;
        d->items = ni;
        d->cap   = ncap;
    }
    sh_diag_t *it = &d->items[d->count++];
    memset(it, 0, sizeof(*it));
    it->file    = file ? file : "<input>";
    it->line    = line > 0 ? line : 1;
    it->col     = col > 0 ? col : 1;
    it->is_warn = is_warn;
    snprintf(it->code, sizeof(it->code), "%s", code ? code : "SH000");
    snprintf(it->message, sizeof(it->message), "%s", msg ? msg : "shader error");
    snprintf(it->hint, sizeof(it->hint), "%s", hint ? hint : "");
    if (is_warn) d->warnings++;
    else         d->errors++;
}

static void diags_append_transpile(sh_diags_t *d, const char *file,
                                   const ig_shader_transpile_result_t *res) {
    if (!d || !res || !res->diags) return;
    for (uint32_t i = 0u; i < res->diag_count; i++) {
        const ig_shader_diag_t *it = &res->diags[i];
        diag_add(d, file, (int)it->line, (int)it->col, it->is_warning,
                 it->code, it->message, it->hint);
    }
}

static void json_escape_fputs(FILE *fp, const char *s) {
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

static void diags_print_human(const sh_diags_t *d, FILE *fp) {
    for (size_t i = 0u; i < d->count; i++) {
        const sh_diag_t *it = &d->items[i];
        fprintf(fp, "%s:%d:%d: %s [%s]: %s\n",
                it->file, it->line, it->col,
                it->is_warn ? "warning" : "error",
                it->code, it->message);
        if (it->hint[0]) {
            fprintf(fp, "  hint: %s\n", it->hint);
        }
    }
}

static void diags_print_json_array(const sh_diags_t *d, FILE *fp) {
    fputc('[', fp);
    for (size_t i = 0u; i < d->count; i++) {
        const sh_diag_t *it = &d->items[i];
        if (i > 0u) fputc(',', fp);
        fputs("{\"file\":", fp);
        json_escape_fputs(fp, it->file);
        fprintf(fp, ",\"line\":%d,\"col\":%d,\"severity\":", it->line, it->col);
        json_escape_fputs(fp, it->is_warn ? "warning" : "error");
        fputs(",\"code\":", fp);
        json_escape_fputs(fp, it->code);
        fputs(",\"message\":", fp);
        json_escape_fputs(fp, it->message);
        fputs(",\"hint\":", fp);
        json_escape_fputs(fp, it->hint);
        fputc('}', fp);
    }
    fputc(']', fp);
}

/* ==================== File I/O & Direct fork/exec glslc ==================== */

static uint8_t *read_whole_file(const char *path, size_t *out_len) {
    if (out_len) *out_len = 0u;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 32L * 1024L * 1024L) { fclose(fp); return NULL; }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = (sz > 0) ? fread(buf, 1u, (size_t)sz, fp) : 0u;
    fclose(fp);
    if (rd != (size_t)sz) { free(buf); return NULL; }
    buf[rd] = '\0';
    if (out_len) *out_len = rd;
    return buf;
}

static bool compile_spirv_glslc(const char *in_path, uint8_t **out_bytes, size_t *out_len,
                                sh_diags_t *diags) {
    *out_bytes = NULL;
    *out_len   = 0u;
    char tmp_spv[] = "/tmp/igni-shader-XXXXXX";
    int tmp_fd = mkstemp(tmp_spv);
    if (tmp_fd < 0) {
        diag_add(diags, in_path, 1, 1, false, "SH020", "failed to create temporary SPIR-V file via mkstemp()", strerror(errno));
        return false;
    }
    close(tmp_fd);

    int err_pipe[2] = { -1, -1 };
    if (pipe(err_pipe) != 0) {
        unlink(tmp_spv);
        diag_add(diags, in_path, 1, 1, false, "SH020", "failed to create pipe for `glslc`", "");
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(err_pipe[0]); close(err_pipe[1]);
        unlink(tmp_spv);
        diag_add(diags, in_path, 1, 1, false, "SH020", "failed to fork `glslc`", "");
        return false;
    }
    if (pid == 0) {
        close(err_pipe[0]);
        dup2(err_pipe[1], STDERR_FILENO);
        dup2(err_pipe[1], STDOUT_FILENO);
        close(err_pipe[1]);
        const char *glslc = getenv("GLSLC");
        if (!glslc || !glslc[0]) glslc = "glslc";
        char safe_in[1024];
        const char *glslc_in = in_path;
        if (in_path && in_path[0] == '-') {
            snprintf(safe_in, sizeof(safe_in), "./%s", in_path);
            glslc_in = safe_in;
        }
        char *const argv_exec[] = {
            (char *)glslc, "-Os", "-fshader-stage=frag", (char *)glslc_in, "-o", tmp_spv, NULL
        };
        execvp(glslc, argv_exec);
        _exit(127);
    }

    close(err_pipe[1]);
    sh_sb_t err_sb;
    sb_init(&err_sb, 512u);
    char rbuf[512];
    for (;;) {
        ssize_t r = read(err_pipe[0], rbuf, sizeof(rbuf));
        if (r > 0) sb_putn(&err_sb, rbuf, (size_t)r);
        else if (r == 0 || errno != EINTR) break;
    }
    close(err_pipe[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    int code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;

    if (code == 127) {
        unlink(tmp_spv);
        sb_free(&err_sb);
        diag_add(diags, in_path, 1, 1, false, "SH020",
                 "`glslc` not found in PATH",
                 "Install `shaderc`/`glslc` for Vulkan SPIR-V output, or pass `--no-spv` for WebGPU/WebGL2-only output.");
        return false;
    }
    if (code != 0) {
        unlink(tmp_spv);
        char msg[240];
        snprintf(msg, sizeof(msg), "glslc failed (exit %d): %s", code,
                 (err_sb.data && err_sb.len > 0u) ? err_sb.data : "unknown error");
        for (char *q = msg; *q; q++) if (*q == '\n' || *q == '\r') *q = ' ';
        diag_add(diags, in_path, 1, 1, false, "SH021", msg,
                 "Fix the GLSL 450 error reported by `glslc`.");
        sb_free(&err_sb);
        return false;
    }
    sb_free(&err_sb);

    size_t spv_len = 0u;
    uint8_t *spv = read_whole_file(tmp_spv, &spv_len);
    unlink(tmp_spv);
    if (!spv || spv_len < 20u || (spv_len & 3u) != 0u) {
        free(spv);
        diag_add(diags, in_path, 1, 1, false, "SH021", "glslc produced invalid SPIR-V output", "");
        return false;
    }
    *out_bytes = spv;
    *out_len   = spv_len;
    return true;
}

/* ==================== Header Emission Helpers ==================== */

static void emit_hex_bytes(FILE *fp, const char *decl_ty, const char *sym,
                           const uint8_t *data, size_t len, bool nul_term) {
    size_t total = len + (nul_term ? 1u : 0u);
    fprintf(fp, "static const %s %s[%zuu] = {\n", decl_ty, sym, total);
    for (size_t i = 0u; i < total; i++) {
        uint8_t b = (i < len) ? data[i] : 0u;
        if ((i % 16u) == 0u) fputs("    ", fp);
        fprintf(fp, "0x%02x", b);
        if (i + 1u < total) fputc(',', fp);
        if ((i % 16u) == 15u || i + 1u == total) fputc('\n', fp);
    }
    fputs("};\n", fp);
}

static void emit_u8_array(FILE *fp, const char *sym, const uint8_t *data, size_t len) {
    emit_hex_bytes(fp, "uint8_t", sym, data, len, false);
}

static void emit_cstr_bytes(FILE *fp, const char *sym, const char *str, size_t len) {
    emit_hex_bytes(fp, "char", sym, (const uint8_t *)str, len, true);
}

static void emit_spv_words(FILE *fp, const char *sym, const uint8_t *data, size_t len) {
    size_t words = len / 4u;
    fprintf(fp, "static const uint32_t %s[%zuu] = {\n", sym, words);
    for (size_t i = 0u; i < words; i++) {
        const uint8_t *p = data + i * 4u;
        uint32_t w = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        if ((i % 8u) == 0u) fputs("    ", fp);
        fprintf(fp, "0x%08xu", w);
        if (i + 1u < words) fputc(',', fp);
        if ((i % 8u) == 7u || i + 1u == words) fputc('\n', fp);
    }
    fputs("};\n", fp);
}

static bool deflate_and_verify(const uint8_t *raw, size_t raw_len,
                               uint8_t **out_z, size_t *out_zlen) {
    *out_z = NULL; *out_zlen = 0u;
    if (!raw || raw_len == 0u) return false;
    size_t zlen = 0u;
    uint8_t *z = ig_deflate_raw(raw, raw_len, &zlen);
    if (!z || zlen == 0u) { free(z); return false; }

    uint8_t *chk = (uint8_t *)malloc(raw_len);
    if (!chk) { free(z); return false; }
    size_t chk_len = 0u;
    bool ok = ig_minipng_inflate_raw(z, zlen, chk, raw_len, &chk_len) &&
              chk_len == raw_len && memcmp(raw, chk, raw_len) == 0;
    free(chk);
    if (!ok) { free(z); return false; }
    *out_z = z;
    *out_zlen = zlen;
    return true;
}

static void sanitize_comment_str(const char *in, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    size_t o = 0u;
    if (in) {
        for (size_t i = 0u; in[i] && o + 1u < cap; i++) {
            unsigned char c = (unsigned char)in[i];
            if (c == '\n' || c == '\r' || c < 0x20u || c == 0x7Fu) {
                out[o++] = ' ';
            } else if (c == '/' && o > 0u && out[o - 1u] == '*') {
                out[o++] = ' ';
                if (o + 1u < cap) out[o++] = '/';
            } else {
                out[o++] = (char)c;
            }
        }
    }
    out[o] = '\0';
}

static void sanitize_ident(const char *in, char *out, size_t cap, bool upper) {
    size_t o = 0u;
    for (size_t i = 0u; in[i] && o + 1u < cap; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '_') {
            out[o++] = (char)(upper ? toupper(c) : tolower(c));
        } else {
            out[o++] = '_';
        }
    }
    if (o == 0u && cap > 1u) out[o++] = 's';
    out[o] = '\0';
}

/* ==================== Subcommand: `igni shader init` ==================== */

static const char *const k_shader_template =
    "#version 450\n"
    "\n"
    "/*\n"
    " * Igni IG_SHADER_CANVAS Fragment Shader (Single-Source GLSL 450)\n"
    " * Compile for Vulkan SPIR-V + WebGPU WGSL + WebGL2 GLSL ES 3.00:\n"
    " *   igni shader check <this_file.frag>\n"
    " *   igni shader compile <this_file.frag> --out build/shaders/my_fx.h --prefix my_fx\n"
    " *\n"
    " * Fixed 512-byte (32 x vec4, std140) UBO contract across all 3 GPU backends:\n"
    " *   u_rect_px      : (x, y, w, h) physical pixels of this canvas\n"
    " *   u_clip_rect    : (x0, y0, x1, y1) ancestor clip bounds in physical px\n"
    " *   u_clip_radii   : (tl, tr, br, bl) ancestor clip corner radii\n"
    " *   u_radii        : (tl, tr, br, bl) canvas own corner radii\n"
    " *   u_time_dpi     : (time_sec, dt_sec, dpi_scale, is_dark)\n"
    " *   u_flags        : (opacity, reduced_motion, pointer_local_x, pointer_local_y)\n"
    " *   u_theme_bg     : theme SURFACE_BASE sRGB RGBA\n"
    " *   u_theme_accent : theme ACCENT sRGB RGBA\n"
    " *   u_params[24]   : 96 app-supplied floats via ig_shader_canvas_set_params()\n"
    " */\n"
    "\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px;\n"
    "    vec4 u_clip_rect;\n"
    "    vec4 u_clip_radii;\n"
    "    vec4 u_radii;\n"
    "    vec4 u_time_dpi;\n"
    "    vec4 u_flags;\n"
    "    vec4 u_theme_bg;\n"
    "    vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "\n"
    "layout(location = 0) out vec4 out_color;\n"
    "\n"
    "float srgb_to_lin_1(float c) {\n"
    "    c = clamp(c, 0.0, 1.0);\n"
    "    return (c <= 0.04045) ? (c / 12.92) : pow((c + 0.055) / 1.055, 2.4);\n"
    "}\n"
    "\n"
    "vec3 srgb_to_lin(vec3 c) {\n"
    "    return vec3(srgb_to_lin_1(c.r), srgb_to_lin_1(c.g), srgb_to_lin_1(c.b));\n"
    "}\n"
    "\n"
    "float sd_rbox(vec2 p, vec2 b, vec4 r) {\n"
    "    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y)\n"
    "                            : ((p.y > 0.0) ? r.w : r.x);\n"
    "    rad = min(rad, min(b.x, b.y));\n"
    "    vec2 q = abs(p) - b + vec2(rad);\n"
    "    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "    /* Ancestor clip + own rounded-rect anti-aliased mask */\n"
    "    vec2 clip_c = 0.5 * (u_clip_rect.xy + u_clip_rect.zw);\n"
    "    vec2 clip_h = max(0.5 * (u_clip_rect.zw - u_clip_rect.xy), vec2(0.0));\n"
    "    float m_clip = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_screen_px - clip_c, clip_h, u_clip_radii));\n"
    "\n"
    "    vec2 sz = max(u_rect_px.zw, vec2(1.0));\n"
    "    float m_own = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_local_px - 0.5 * sz, 0.5 * sz, u_radii));\n"
    "    float mask = m_clip * m_own * clamp(u_flags.x, 0.0, 1.0);\n"
    "    if (mask <= 0.001) discard;\n"
    "\n"
    "    float tm = u_time_dpi.x;\n"
    "    float intensity = (u_params[0].x > 0.001) ? clamp(u_params[0].x, 0.0, 1.5) : 1.0;\n"
    "    bool is_dark = (u_time_dpi.w > 0.5);\n"
    "\n"
    "    vec3 bg_lin  = srgb_to_lin(u_theme_bg.rgb);\n"
    "    vec3 acc_lin = srgb_to_lin(u_theme_accent.rgb);\n"
    "\n"
    "    vec2 p = v_uv - vec2(0.5 + 0.12 * sin(tm * 0.7), 0.5 + 0.10 * cos(tm * 0.5));\n"
    "    float glow = exp(-dot(p, p) * 6.5) * intensity;\n"
    "    vec3 col = is_dark ? (bg_lin + acc_lin * glow * 0.28)\n"
    "                       : mix(bg_lin, acc_lin, clamp(glow * 0.24, 0.0, 0.45));\n"
    "\n"
    "    /* Output premultiplied linear-light RGBA16F */\n"
    "    out_color = vec4(col * mask, mask);\n"
    "}\n";

static int cmd_shader_init(int argc, char **argv) {
    const char *out_path = NULL;
    bool force = false;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--force") == 0 || strcmp(argv[i], "-f") == 0) force = true;
        else if (argv[i][0] != '-') out_path = argv[i];
    }
    if (!out_path) {
        fprintf(stderr, "Usage: igni shader init <out.frag> [--force]\n");
        return 2;
    }
    if (!force && access(out_path, F_OK) == 0) {
        fprintf(stderr, "igni shader init: '%s' already exists (pass --force to overwrite)\n", out_path);
        return 1;
    }
    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        fprintf(stderr, "igni shader init: cannot write '%s': %s\n", out_path, strerror(errno));
        return 1;
    }
    fputs(k_shader_template, fp);
    fclose(fp);
    printf("Created portable Igni GLSL 450 shader template: %s\n"
           "Next steps:\n"
           "  1. Lint:    igni shader check %s\n"
           "  2. Compile: igni shader compile %s --out build/shaders/my_fx.h --prefix my_fx\n",
           out_path, out_path, out_path);
    return 0;
}

/* ==================== Subcommand: `igni shader check` ==================== */

static int cmd_shader_check(int argc, char **argv) {
    bool json = false;
    const char *files[128];
    int nfiles = 0;
    bool end_opts = false;
    for (int i = 0; i < argc; i++) {
        if (!end_opts && argv[i][0] == '-') {
            if (strcmp(argv[i], "--") == 0) end_opts = true;
            else if (strcmp(argv[i], "--json") == 0) json = true;
        } else if (nfiles < 128) {
            files[nfiles++] = argv[i];
        }
    }
    if (nfiles == 0) {
        fprintf(stderr, "Usage: igni shader check [--json] <files...>\n");
        return 2;
    }

    sh_diags_t diags;
    diags_init(&diags);

    for (int fi = 0; fi < nfiles; fi++) {
        size_t slen = 0u;
        uint8_t *raw = read_whole_file(files[fi], &slen);
        if (!raw) {
            diag_add(&diags, files[fi], 1, 1, false, "SH000", "cannot read input shader file", "");
            continue;
        }
        ig_shader_transpile_result_t tres;
        (void)ig_shader_transpile_glsl((const char *)raw, slen, files[fi], false, &tres);
        diags_append_transpile(&diags, files[fi], &tres);
        ig_shader_transpile_result_free(&tres);
        free(raw);
    }

    bool ok = (diags.errors == 0u);
    if (json) {
        printf("{\"ok\":%s,\"files\":%d,\"errors\":%zu,\"warnings\":%zu,\"diagnostics\":",
               ok ? "true" : "false", nfiles, diags.errors, diags.warnings);
        diags_print_json_array(&diags, stdout);
        printf("}\n");
    } else {
        if (diags.count > 0u) diags_print_human(&diags, stderr);
        if (ok) {
            printf("igni shader check: %d file%s OK (0 errors, %zu warning%s)\n",
                   nfiles, nfiles == 1 ? "" : "s",
                   diags.warnings, diags.warnings == 1u ? "" : "s");
        }
    }

    diags_free(&diags);
    return ok ? 0 : 1;
}

/* ==================== Subcommand: `igni shader compile` ==================== */

static int cmd_shader_compile(int argc, char **argv) {
    const char *in_path  = NULL;
    const char *out_path = NULL;
    const char *prefix   = NULL;
    bool json           = false;
    bool no_spv         = false;
    bool no_deflate     = false;
    bool deflate_wasm   = false; /* Default: DEFLATE SPIR-V for native, plain minified WGSL/WebGL2 for Brotli-served WASM */
    bool embed_source   = false;
    bool wasm_from_glsl = false;

    bool end_opts = false;
    for (int i = 0; i < argc; i++) {
        if (!end_opts && argv[i][0] == '-') {
            if (strcmp(argv[i], "--") == 0)                        end_opts = true;
            else if (strcmp(argv[i], "--json") == 0)               json = true;
            else if (strcmp(argv[i], "--no-spv") == 0)             no_spv = true;
            else if (strcmp(argv[i], "--no-deflate") == 0)         no_deflate = true;
            else if (strcmp(argv[i], "--deflate-wasm") == 0)       deflate_wasm = true;
            else if (strcmp(argv[i], "--deflate-native-only") == 0) deflate_wasm = false;
            else if (strcmp(argv[i], "--embed-source") == 0)       embed_source = true;
            else if (strcmp(argv[i], "--wasm-from-glsl") == 0)     { wasm_from_glsl = true; embed_source = true; }
            else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc)    out_path = argv[++i];
            else if (strcmp(argv[i], "--prefix") == 0 && i + 1 < argc) prefix   = argv[++i];
        } else {
            in_path = argv[i];
        }
    }

    if (!in_path || !out_path || !prefix) {
        fprintf(stderr, "Usage: igni shader compile [--json] <in.frag> --out <out.h> --prefix <NAME> [--no-spv] [--deflate-wasm] [--no-deflate] [--embed-source] [--wasm-from-glsl]\n");
        return 2;
    }

    sh_diags_t diags;
    diags_init(&diags);

    ig_shader_transpile_result_t tres;
    memset(&tres, 0, sizeof(tres));
    uint8_t *raw = NULL, *spv_raw = NULL, *wgsl_z = NULL, *gl2_z = NULL, *spv_z = NULL;
    size_t   src_len = 0u, spv_raw_len = 0u, wgsl_zlen = 0u, gl2_zlen = 0u, spv_zlen = 0u;
    bool     use_wgsl_z = false, use_gl2_z = false, use_spv_z = false;
    int      rc = 1;

    raw = read_whole_file(in_path, &src_len);
    if (!raw) {
        diag_add(&diags, in_path, 1, 1, false, "SH000", "cannot read input shader file", "");
        goto fail;
    }

    bool transpiled = ig_shader_transpile_glsl((const char *)raw, src_len, in_path, true, &tres);
    diags_append_transpile(&diags, in_path, &tres);
    if (!transpiled || diags.errors > 0u || !tres.wgsl || !tres.webgl2) goto fail;

    /* Compile Vulkan SPIR-V via direct fork/exec glslc -Os */
    if (!no_spv) {
        compile_spirv_glslc(in_path, &spv_raw, &spv_raw_len, &diags);
    }
    if (diags.errors > 0u) goto fail;

    /* DEFLATE compress & roundtrip-verify */
    if (!no_deflate) {
        if (deflate_wasm && !wasm_from_glsl) {
            if (deflate_and_verify((const uint8_t *)tres.wgsl, tres.wgsl_len, &wgsl_z, &wgsl_zlen) &&
                wgsl_zlen < tres.wgsl_len) {
                use_wgsl_z = true;
            }
            if (deflate_and_verify((const uint8_t *)tres.webgl2, tres.webgl2_len, &gl2_z, &gl2_zlen) &&
                gl2_zlen < tres.webgl2_len) {
                use_gl2_z = true;
            }
        }
        if (spv_raw && spv_raw_len > 0u &&
            deflate_and_verify(spv_raw, spv_raw_len, &spv_z, &spv_zlen) &&
            spv_zlen < spv_raw_len) {
            use_spv_z = true;
        }
    }

    char pfx_lo[96], pfx_hi[96];
    sanitize_ident(prefix, pfx_lo, sizeof(pfx_lo), false);
    sanitize_ident(prefix, pfx_hi, sizeof(pfx_hi), true);

    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        diag_add(&diags, out_path, 1, 1, false, "SH022", "cannot open output header for writing", strerror(errno));
        goto fail;
    }

    size_t wgsl_out_sz = wasm_from_glsl ? 0u : (use_wgsl_z ? wgsl_zlen : (tres.wgsl_len + 1u));
    size_t gl2_out_sz  = wasm_from_glsl ? 0u : (use_gl2_z  ? gl2_zlen  : (tres.webgl2_len + 1u));
    size_t spv_out_sz  = spv_raw ? (use_spv_z ? spv_zlen : spv_raw_len) : 0u;

    char safe_banner_in[512];
    sanitize_comment_str(in_path, safe_banner_in, sizeof(safe_banner_in));
    fprintf(fp,
            "/* AUTO-GENERATED by `igni shader compile` from %s — DO NOT EDIT. */\n"
            "#ifndef IGNI_SHADER_%s_H\n"
            "#define IGNI_SHADER_%s_H\n\n"
            "#include <igni/core/ig_shader.h>\n\n",
            safe_banner_in, pfx_hi, pfx_hi);

    char sym[160];
    if (embed_source) {
        fprintf(fp, "/* Canonical GLSL 450 source: %zu B */\n", src_len);
        snprintf(sym, sizeof(sym), "k_%s_glsl450", pfx_lo);
        emit_cstr_bytes(fp, sym, (const char *)raw, src_len);
        fputc('\n', fp);
    }

    fputs("#ifdef __wasm__\n", fp);
    if (wasm_from_glsl) {
        fprintf(fp, "/* WASM single-source mode (--wasm-from-glsl): transpile k_%s_glsl450 via ig_shader_register_glsl() */\n", pfx_lo);
    } else {
        if (use_wgsl_z) {
            fprintf(fp, "/* WebGPU WGSL: min %zu B -> DEFLATE %zu B */\n", tres.wgsl_len, wgsl_zlen);
            snprintf(sym, sizeof(sym), "k_%s_wgsl_z", pfx_lo);
            emit_u8_array(fp, sym, wgsl_z, wgsl_zlen);
            fprintf(fp, "#define K_%s_WGSL_RAW_SIZE %zuu\n\n", pfx_hi, tres.wgsl_len);
        } else {
            fprintf(fp, "/* WebGPU WGSL: raw minified %zu B */\n", tres.wgsl_len);
            snprintf(sym, sizeof(sym), "k_%s_wgsl", pfx_lo);
            emit_cstr_bytes(fp, sym, tres.wgsl, tres.wgsl_len);
            fputc('\n', fp);
        }

        if (use_gl2_z) {
            fprintf(fp, "/* WebGL2 GLSL ES 3.00: min %zu B -> DEFLATE %zu B */\n", tres.webgl2_len, gl2_zlen);
            snprintf(sym, sizeof(sym), "k_%s_webgl2_z", pfx_lo);
            emit_u8_array(fp, sym, gl2_z, gl2_zlen);
            fprintf(fp, "#define K_%s_WEBGL2_RAW_SIZE %zuu\n", pfx_hi, tres.webgl2_len);
        } else {
            fprintf(fp, "/* WebGL2 GLSL ES 3.00: raw minified %zu B */\n", tres.webgl2_len);
            snprintf(sym, sizeof(sym), "k_%s_webgl2", pfx_lo);
            emit_cstr_bytes(fp, sym, tres.webgl2, tres.webgl2_len);
        }
    }

    fputs("#else\n", fp);
    if (spv_raw && spv_raw_len > 0u) {
        if (use_spv_z) {
            fprintf(fp, "/* Vulkan SPIR-V: raw %zu B -> DEFLATE %zu B */\n", spv_raw_len, spv_zlen);
            snprintf(sym, sizeof(sym), "k_%s_spv_z", pfx_lo);
            emit_u8_array(fp, sym, spv_z, spv_zlen);
            fprintf(fp, "#define K_%s_SPV_RAW_SIZE %zuu\n", pfx_hi, spv_raw_len);
        } else {
            fprintf(fp, "/* Vulkan SPIR-V: raw %zu B */\n", spv_raw_len);
            snprintf(sym, sizeof(sym), "k_%s_spv", pfx_lo);
            emit_spv_words(fp, sym, spv_raw, spv_raw_len);
        }
    } else {
        fputs("/* Vulkan SPIR-V skipped (--no-spv) */\n", fp);
    }
    fputs("#endif\n\n", fp);

    fprintf(fp,
            "static inline ig_shader_desc_t ig_shader_desc_%s(const char *name) {\n"
            "    ig_shader_desc_t d = {\n"
            "        .name = name,\n",
            pfx_lo);
    if (embed_source && !wasm_from_glsl) {
        fprintf(fp, "        .glsl450_src         = k_%s_glsl450,\n", pfx_lo);
    }
    fputs("#ifdef __wasm__\n", fp);
    if (wasm_from_glsl) {
        fprintf(fp, "        .glsl450_src         = k_%s_glsl450,\n", pfx_lo);
    } else {
        if (use_wgsl_z) {
            fprintf(fp,
                    "        .wgsl_deflate        = k_%s_wgsl_z,\n"
                    "        .wgsl_deflate_size   = (uint32_t)sizeof(k_%s_wgsl_z),\n"
                    "        .wgsl_raw_size       = K_%s_WGSL_RAW_SIZE,\n",
                    pfx_lo, pfx_lo, pfx_hi);
        } else {
            fprintf(fp, "        .wgsl_src            = k_%s_wgsl,\n", pfx_lo);
        }
        if (use_gl2_z) {
            fprintf(fp,
                    "        .webgl2_deflate      = k_%s_webgl2_z,\n"
                    "        .webgl2_deflate_size = (uint32_t)sizeof(k_%s_webgl2_z),\n"
                    "        .webgl2_raw_size     = K_%s_WEBGL2_RAW_SIZE,\n",
                    pfx_lo, pfx_lo, pfx_hi);
        } else {
            fprintf(fp, "        .glsl_es300_src      = k_%s_webgl2,\n", pfx_lo);
        }
    }
    fputs("#else\n", fp);
    if (wasm_from_glsl) {
        fprintf(fp, "        .glsl450_src         = k_%s_glsl450,\n", pfx_lo);
    }
    if (spv_raw && spv_raw_len > 0u) {
        if (use_spv_z) {
            fprintf(fp,
                    "        .spv_deflate         = k_%s_spv_z,\n"
                    "        .spv_deflate_size    = (uint32_t)sizeof(k_%s_spv_z),\n"
                    "        .spv_raw_size        = K_%s_SPV_RAW_SIZE,\n",
                    pfx_lo, pfx_lo, pfx_hi);
        } else {
            fprintf(fp,
                    "        .spirv_words         = k_%s_spv,\n"
                    "        .spirv_word_count    = (uint32_t)(sizeof(k_%s_spv) / sizeof(k_%s_spv[0])),\n",
                    pfx_lo, pfx_lo, pfx_lo);
        }
    }
    fprintf(fp,
            "#endif\n"
            "    };\n"
            "    return d;\n"
            "}\n\n"
            "#endif /* IGNI_SHADER_%s_H */\n",
            pfx_hi);
    fclose(fp);

    if (json) {
        printf("{\"ok\":true,\"input\":"); json_escape_fputs(stdout, in_path);
        printf(",\"out\":"); json_escape_fputs(stdout, out_path);
        printf(",\"prefix\":"); json_escape_fputs(stdout, pfx_lo);
        printf(",\"source_bytes\":%zu,\"embed_source\":%s,\"wasm_from_glsl\":%s,"
               "\"wgsl\":{\"min_bytes\":%zu,\"packed_bytes\":%zu,\"deflate\":%s},"
               "\"webgl2\":{\"min_bytes\":%zu,\"packed_bytes\":%zu,\"deflate\":%s},"
               "\"spirv\":{\"skipped\":%s,\"raw_bytes\":%zu,\"packed_bytes\":%zu,\"deflate\":%s},"
               "\"diagnostics\":[]}\n",
               src_len,
               embed_source ? "true" : "false",
               wasm_from_glsl ? "true" : "false",
               tres.wgsl_len, wgsl_out_sz, use_wgsl_z ? "true" : "false",
               tres.webgl2_len, gl2_out_sz, use_gl2_z ? "true" : "false",
               no_spv ? "true" : "false", spv_raw_len, spv_out_sz, use_spv_z ? "true" : "false");
    } else {
        printf("igni shader compile: %s -> %s\n", in_path, out_path);
        if (wasm_from_glsl) {
            printf("  GLSL450: %5zu B embedded (--wasm-from-glsl; validated WGSL %zu B / WebGL2 %zu B)\n",
                   src_len, tres.wgsl_len, tres.webgl2_len);
        } else {
            if (embed_source) {
                printf("  GLSL450: %5zu B embedded\n", src_len);
            }
            printf("  WGSL   : %5zu B min -> %5zu B %s\n"
                   "  WebGL2 : %5zu B min -> %5zu B %s\n",
                   tres.wgsl_len, wgsl_out_sz, use_wgsl_z ? "DEFLATE" : "raw",
                   tres.webgl2_len, gl2_out_sz, use_gl2_z ? "DEFLATE" : "raw");
        }
        if (!no_spv) {
            printf("  SPIR-V : %5zu B raw -> %5zu B %s\n",
                   spv_raw_len, spv_out_sz, use_spv_z ? "DEFLATE" : "raw");
        }
    }

    rc = 0;
    goto done;
fail:
    if (json) {
        fputs("{\"ok\":false,\"input\":", stdout); json_escape_fputs(stdout, in_path);
        fputs(",\"diagnostics\":", stdout); diags_print_json_array(&diags, stdout);
        fputs("}\n", stdout);
    } else {
        diags_print_human(&diags, stderr);
    }
done:
    free(wgsl_z); free(gl2_z); free(spv_z); free(spv_raw);
    ig_shader_transpile_result_free(&tres);
    free(raw); diags_free(&diags);
    return rc;
}

/* ==================== Help & Dispatch ==================== */

static void print_shader_help(void) {
    fputs("igni shader — Single-Source GLSL 450 -> SPIR-V / WGSL / WebGL2 Compiler & Packer\n\n"
          "Usage:\n"
          "  igni shader init <out.frag> [--force]\n"
          "  igni shader check [--json] <files...>\n"
          "  igni shader compile [--json] <in.frag> --out <out.h> --prefix <NAME>\n"
          "                      [--no-spv] [--deflate-wasm] [--no-deflate]\n"
          "                      [--embed-source] [--wasm-from-glsl]\n\n"
          "Portable ABI:\n"
          "  UBO (std140,set=0,binding=0): u_rect_px, u_clip_rect, u_clip_radii, u_radii,\n"
          "    u_time_dpi, u_flags, u_theme_bg, u_theme_accent, u_params[24]\n"
          "  Inputs (0..2): v_uv, v_local_px, v_screen_px (vec2)  |  Output (0): out_color (vec4)\n"
          "  Rules: explicit float literals (1.0), no samplers/SSBOs/double/#define/recursion,\n"
          "         hoist fwidth/dFdx/dFdy outside non-uniform branches.\n", stdout);
}

int igni_cmd_shader(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0 ||
        strcmp(argv[1], "help") == 0) {
        print_shader_help();
        return 0;
    }
    const char *sub = argv[1];
    if (strcmp(sub, "init") == 0)    return cmd_shader_init(argc - 2, argv + 2);
    if (strcmp(sub, "check") == 0)   return cmd_shader_check(argc - 2, argv + 2);
    if (strcmp(sub, "compile") == 0) return cmd_shader_compile(argc - 2, argv + 2);

    fprintf(stderr, "igni shader: unknown subcommand '%s' (expected init, check, or compile; run `igni shader --help`)\n", sub);
    return 2;
}

#ifdef IGNI_SHADER_STANDALONE
int main(int argc, char **argv) {
    return igni_cmd_shader(argc, argv);
}
#endif
