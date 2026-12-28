#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "ig_text_atlas.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <fontconfig/fontconfig.h>
#include FT_DRIVER_H
#include FT_LCD_FILTER_H
#include FT_MODULE_H
#include <hb-ot.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

bool ig_vk_default_cache_dir(char *out, size_t cap) {
    if (!out || cap == 0u) return false;
    const char *xdg = getenv("XDG_CACHE_HOME");
    if (xdg && xdg[0] != '\0') {
        snprintf(out, cap, "%s/igni", xdg);
        return true;
    }
    const char *home = getenv("HOME");
    if (!home || home[0] == '\0') return false;
    char p1[512];
    snprintf(p1, sizeof(p1), "%s/.cache", home);
    (void)mkdir(p1, 0755);
    snprintf(out, cap, "%s/.cache/igni", home);
    return true;
}

/* ==================== Desktop Font & Size Discovery (Resolves ISS-001) ==================== */

/* Parse "Adwaita Sans 11" or "'Inter SemiBold 10.5'" -> family="Adwaita Sans", pt_size=11.0 */
static bool parse_desktop_font_spec(const char *raw, char *out_family, size_t fam_cap, float *out_pt) {
    if (!raw || !raw[0]) return false;
    char buf[256];
    size_t n = strlen(raw);
    if (n >= sizeof(buf)) n = sizeof(buf) - 1u;
    memcpy(buf, raw, n);
    buf[n] = '\0';

    /* Strip surrounding whitespace and single/double quotes */
    char *s = buf;
    while (*s && (isspace((unsigned char)*s) || *s == '\'' || *s == '"')) s++;
    size_t len = strlen(s);
    while (len > 0u && (isspace((unsigned char)s[len - 1u]) || s[len - 1u] == '\'' || s[len - 1u] == '"')) {
        s[--len] = '\0';
    }
    if (len == 0u) return false;

    /* Extract trailing numeric point size if present */
    float pt = 0.0f;
    char *end = s + len;
    char *p = end;
    while (p > s && (isdigit((unsigned char)p[-1]) || p[-1] == '.')) p--;
    if (p < end && p > s && isspace((unsigned char)p[-1])) {
        pt = (float)strtod(p, NULL);
        while (p > s && isspace((unsigned char)p[-1])) p--;
        *p = '\0';
    }

    /* Trim trailing style words like "Regular" / "Medium" / "Book" so we get the base family */
    static const char *k_trim[] = { " Regular", " Book", " Normal", " Medium", " SemiBold", " Bold" };
    for (size_t i = 0u; i < sizeof(k_trim) / sizeof(k_trim[0]); i++) {
        size_t sl = strlen(s);
        size_t tl = strlen(k_trim[i]);
        if (sl > tl && strcmp(s + sl - tl, k_trim[i]) == 0) {
            s[sl - tl] = '\0';
            break;
        }
    }

    if (out_family && fam_cap > 0u && s[0] != '\0') {
        size_t slen = strlen(s);
        if (slen >= fam_cap) slen = fam_cap - 1u;
        memcpy(out_family, s, slen);
        out_family[slen] = '\0';
    }
    if (out_pt && pt >= 6.0f && pt <= 32.0f) {
        *out_pt = pt;
    }
    return s[0] != '\0';
}

/* Direct fork/execvp read of `gsettings list-recursively <schema>` (single subprocess,
 * zero /bin/sh, async-signal-safe child, 250ms bounded timeout). */
static bool query_gsettings_schema(const char *schema, char *out, size_t cap) {
    if (!schema || !out || cap == 0u) return false;
    out[0] = '\0';
    int fds[2];
    if (pipe(fds) != 0) return false;
    (void)fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(fds[1], F_SETFD, FD_CLOEXEC);

    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]); close(fds[1]);
        return false;
    }
    if (pid == 0) {
        close(fds[0]);
        (void)dup2(fds[1], STDOUT_FILENO);
        close(fds[1]);
        /* Async-signal-safe stderr silencing (never fopen() after fork) */
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            (void)dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        char *const argv[] = { "gsettings", "list-recursively", (char *)schema, NULL };
        execvp("gsettings", argv);
        _exit(127);
    }
    close(fds[1]);
    struct timespec ts0;
    clock_gettime(CLOCK_MONOTONIC, &ts0);
    int64_t deadline_ms = (int64_t)ts0.tv_sec * 1000 + ts0.tv_nsec / 1000000 + 250;
    size_t total = 0u;
    bool timed_out = false;
    char drain[512];
    for (;;) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        int64_t now_ms = (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
        int rem_ms = (int)(deadline_ms - now_ms);
        if (rem_ms <= 0) { timed_out = true; break; }
        struct pollfd pfd = { .fd = fds[0], .events = POLLIN };
        int pr = poll(&pfd, 1, rem_ms);
        if (pr < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (pr == 0) { timed_out = true; break; }
        if (pfd.revents & (POLLIN | POLLHUP)) {
            ssize_t r;
            if (total + 1u < cap) {
                r = read(fds[0], out + total, cap - 1u - total);
                if (r < 0 && errno == EINTR) continue;
                if (r <= 0) break;
                total += (size_t)r;
            } else {
                r = read(fds[0], drain, sizeof(drain));
                if (r < 0 && errno == EINTR) continue;
                if (r <= 0) break;
            }
        } else {
            break;
        }
    }
    out[total] = '\0';
    close(fds[0]);
    if (timed_out) {
        (void)kill(pid, SIGKILL);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return !timed_out && WIFEXITED(st) && WEXITSTATUS(st) == 0 && total > 0u;
}

uint32_t ig_text_atlas_parse_gsettings_interface(const char *output,
                                                 char *out_sans_fam, size_t sans_cap,
                                                 float *out_pt_size,
                                                 char *out_mono_fam, size_t mono_cap,
                                                 float *out_text_scale) {
    if (!output) return 0u;
    static const char k_schema[] = "org.gnome.desktop.interface";
    const size_t k_schema_len = sizeof(k_schema) - 1u;
    uint32_t got = 0u;

    const char *p = output;
    while (*p != '\0') {
        const char *line = p;
        while (*p != '\0' && *p != '\n') p++;
        const char *line_end = p;
        if (*p == '\n') p++;

        while (line_end > line &&
               (line_end[-1] == '\r' || line_end[-1] == ' ' || line_end[-1] == '\t')) {
            line_end--;
        }
        while (line < line_end && (*line == ' ' || *line == '\t')) line++;
        if (line >= line_end) continue;

        /* Token 1: exact schema match */
        const char *s0 = line;
        while (line < line_end && *line != ' ' && *line != '\t') line++;
        if ((size_t)(line - s0) != k_schema_len || memcmp(s0, k_schema, k_schema_len) != 0) {
            continue;
        }

        const char *ws1 = line;
        while (line < line_end && (*line == ' ' || *line == '\t')) line++;
        if (line == ws1 || line >= line_end) continue;

        /* Token 2: exact key match */
        const char *k0 = line;
        while (line < line_end && *line != ' ' && *line != '\t') line++;
        size_t klen = (size_t)(line - k0);
        if (klen == 0u) continue;

        const char *ws2 = line;
        while (line < line_end && (*line == ' ' || *line == '\t')) line++;
        if (line == ws2 || line >= line_end) continue;

        size_t vlen = (size_t)(line_end - line);
        char val[256];
        if (vlen >= sizeof(val)) vlen = sizeof(val) - 1u;
        memcpy(val, line, vlen);
        val[vlen] = '\0';

        if (klen == 9u && memcmp(k0, "font-name", 9u) == 0) {
            if (parse_desktop_font_spec(val, out_sans_fam, sans_cap, out_pt_size)) {
                got |= IG_GSETTINGS_GOT_SANS;
            }
        } else if (klen == 19u && memcmp(k0, "monospace-font-name", 19u) == 0) {
            float dummy_pt = 0.0f;
            if (parse_desktop_font_spec(val, out_mono_fam, mono_cap, &dummy_pt)) {
                got |= IG_GSETTINGS_GOT_MONO;
            }
        } else if (klen == 19u && memcmp(k0, "text-scaling-factor", 19u) == 0) {
            char *endp = NULL;
            double ts = strtod(val, &endp);
            if (endp != val) {
                while (*endp == ' ' || *endp == '\t') endp++;
                if (*endp == '\0' && isfinite(ts) && ts >= 0.75 && ts <= 2.5) {
                    if (out_text_scale) *out_text_scale = (float)ts;
                    got |= IG_GSETTINGS_GOT_TEXT_SCALE;
                }
            }
        }
    }
    return got;
}

static bool query_gtk_settings_ini(const char *rel_path, char *out, size_t cap) {
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    char path[512];
    if (xdg && xdg[0]) snprintf(path, sizeof(path), "%s/%s", xdg, rel_path);
    else if (home && home[0]) snprintf(path, sizeof(path), "%s/.config/%s", home, rel_path);
    else return false;

    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool found = false;
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (strncmp(p, "gtk-font-name", 13) == 0) {
            char *eq = strchr(p, '=');
            if (eq && out && cap > 0u) {
                const char *val = eq + 1;
                size_t vlen = strlen(val);
                if (vlen >= cap) vlen = cap - 1u;
                memcpy(out, val, vlen);
                out[vlen] = '\0';
                found = true;
                break;
            }
        }
    }
    fclose(f);
    return found;
}

static void discover_desktop_typography(char *sans_fam, size_t sans_cap,
                                        char *mono_fam, size_t mono_cap,
                                        float *out_base_px) {
    snprintf(sans_fam, sans_cap, "%s", "sans-serif");
    snprintf(mono_fam, mono_cap, "%s", "monospace");
    float pt_size = 10.5f; /* ~14px fallback */
    float text_scale = 1.0f;

    bool got_sans = false;
    char gs_buf[16384];
    if (query_gsettings_schema("org.gnome.desktop.interface", gs_buf, sizeof(gs_buf))) {
        uint32_t mask = ig_text_atlas_parse_gsettings_interface(
            gs_buf, sans_fam, sans_cap, &pt_size, mono_fam, mono_cap, &text_scale);
        got_sans = (mask & IG_GSETTINGS_GOT_SANS) != 0u;
    }

    char raw[256];
    if (!got_sans && query_gtk_settings_ini("gtk-4.0/settings.ini", raw, sizeof(raw))) {
        got_sans = parse_desktop_font_spec(raw, sans_fam, sans_cap, &pt_size);
    }
    if (!got_sans && query_gtk_settings_ini("gtk-3.0/settings.ini", raw, sizeof(raw))) {
        got_sans = parse_desktop_font_spec(raw, sans_fam, sans_cap, &pt_size);
    }

    /* Convert desktop point size (at 96 CSS DPI: px = pt * 96 / 72) * text_scaling_factor */
    float px = roundf(pt_size * (96.0f / 72.0f) * text_scale);
    if (px < 12.0f) px = 12.0f;
    if (px > 28.0f) px = 28.0f;
    *out_base_px = px;
}

static bool resolve_fc_font(const char *family, int fc_weight, bool want_mono,
                            char *out_path, size_t path_cap, bool *out_is_prop) {
    char pat_str[256];
    snprintf(pat_str, sizeof(pat_str), "%s:weight=%d", family, fc_weight);
    FcPattern *pat = FcNameParse((const FcChar8 *)pat_str);
    if (!pat) return false;
    FcConfigSubstitute(NULL, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res;
    FcPattern *match = FcFontMatch(NULL, pat, &res);
    bool ok = false;
    if (match) {
        FcChar8 *file = NULL;
        int spacing = FC_PROPORTIONAL;
        (void)FcPatternGetInteger(match, FC_SPACING, 0, &spacing);
        if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
            snprintf(out_path, path_cap, "%s", (const char *)file);
            if (out_is_prop) *out_is_prop = (spacing == FC_PROPORTIONAL);
            ok = true;
        }
        FcPatternDestroy(match);
    }
    FcPatternDestroy(pat);

    /* Fallback to generic sans-serif / monospace if requested family failed */
    if (!ok) {
        const char *fb = want_mono ? "monospace" : "sans-serif";
        if (strcmp(family, fb) != 0) {
            return resolve_fc_font(fb, fc_weight, want_mono, out_path, path_cap, out_is_prop);
        }
    }
    return ok;
}

/* Apply variable font 'wght' axis (e.g. AdwaitaSans-Regular.ttf) for crisp 400/500/600/700 weights */
static void apply_var_font_weight(FT_Library ft, FT_Face face, float wght_val) {
    if (!face || !FT_HAS_MULTIPLE_MASTERS(face)) return;
    FT_MM_Var *mm = NULL;
    if (FT_Get_MM_Var(face, &mm) != 0 || !mm) return;
    if (mm->num_axis > 0u && mm->num_axis <= 16u) {
        FT_Fixed coords[16];
        for (FT_UInt i = 0u; i < mm->num_axis; i++) {
            coords[i] = mm->axis[i].def;
            if (mm->axis[i].tag == FT_MAKE_TAG('w', 'g', 'h', 't')) {
                FT_Fixed want = (FT_Fixed)(wght_val * 65536.0f);
                if (want < mm->axis[i].minimum) want = mm->axis[i].minimum;
                if (want > mm->axis[i].maximum) want = mm->axis[i].maximum;
                coords[i] = want;
            }
        }
        (void)FT_Set_Var_Design_Coordinates(face, mm->num_axis, coords);
    }
    FT_Done_MM_Var(ft, mm);
}

#include "ig_text_fallback.h"

/* ==================== Init / Shutdown ==================== */

bool ig_text_atlas_init_ex(ig_text_atlas_t *a,
                            const char *cache_dir_or_null,
                            const char *extra_watch_path_or_null) {
    (void)cache_dir_or_null;
    (void)extra_watch_path_or_null;
    if (!a) return false;
    memset(a, 0, sizeof(*a));
    a->measure_dpi_scale = 1.0f;

    if (FT_Init_FreeType(&a->ft) != 0) return false;
    (void)FT_Library_SetLcdFilter(a->ft, FT_LCD_FILTER_DEFAULT);

    /* Enable FreeType native stem darkening for linear-light RGBA16F grayscale OLED
     * rendering (autofitter + CFF/Type1/CID). Tuned moderate darkening preserves crisp
     * thin stems on light backgrounds without bloating light-on-dark strokes. */
    {
        FT_Bool no_dark = 0;
        FT_Int darken_params[8] = {
             500, 260,
            1000, 180,
            1667, 100,
            2333,   0
        };
        (void)FT_Property_Set(a->ft, "autofitter", "no-stem-darkening", &no_dark);
        (void)FT_Property_Set(a->ft, "autofitter", "darkening-parameters", darken_params);
        (void)FT_Property_Set(a->ft, "cff", "no-stem-darkening", &no_dark);
        (void)FT_Property_Set(a->ft, "cff", "darkening-parameters", darken_params);
        (void)FT_Property_Set(a->ft, "type1", "no-stem-darkening", &no_dark);
        (void)FT_Property_Set(a->ft, "type1", "darkening-parameters", darken_params);
        (void)FT_Property_Set(a->ft, "t1cid", "no-stem-darkening", &no_dark);
        (void)FT_Property_Set(a->ft, "t1cid", "darkening-parameters", darken_params);
    }

    discover_desktop_typography(a->sans_family, sizeof(a->sans_family),
                                a->mono_family, sizeof(a->mono_family),
                                &a->desktop_base_font_px);

    FcInit();
    static const int   k_fc_weights[4]  = { FC_WEIGHT_REGULAR, FC_WEIGHT_MEDIUM, FC_WEIGHT_SEMIBOLD, FC_WEIGHT_BOLD };
    static const float k_var_weights[4] = { 400.0f, 500.0f, 600.0f, 700.0f };

    bool is_prop = true;
    for (uint32_t w = 0u; w < 4u; w++) {
        bool p = true;
        (void)resolve_fc_font(a->sans_family, k_fc_weights[w], false,
                              a->font_paths[w], sizeof(a->font_paths[w]), &p);
        if (w == 0u) is_prop = p;
        (void)resolve_fc_font(a->mono_family, k_fc_weights[w], true,
                              a->font_paths[4u + w], sizeof(a->font_paths[4u + w]), NULL);
    }
    a->sans_is_proportional = is_prop;

    /* Open independent FT_Face per slot so variable-font wght coordinates stay distinct */
    for (uint32_t i = 0u; i < IG_ATLAS_MAX_FONTS; i++) {
        const char *path = a->font_paths[i];
        if (path[0] == '\0' && i > 0u) path = a->font_paths[i >= 4u ? 4u : 0u];
        if (path[0] == '\0' && i >= 4u) path = a->font_paths[0];

        if (path[0] == '\0' || FT_New_Face(a->ft, path, 0, &a->faces[i]) != 0) {
            return false;
        }
        apply_var_font_weight(a->ft, a->faces[i], k_var_weights[i & 3u]);
        FT_Set_Pixel_Sizes(a->faces[i], 0, 15);
        a->cur_px[i] = 15u;
        a->hb_fonts[i] = hb_ft_font_create_referenced(a->faces[i]);
        /* Use deterministic OpenType table shaping (zero hb_ft variable-font cache drift) */
        hb_ot_font_set_funcs(a->hb_fonts[i]);
        if (FT_HAS_MULTIPLE_MASTERS(a->faces[i])) {
            hb_variation_t wvar = { HB_TAG('w', 'g', 'h', 't'), k_var_weights[i & 3u] };
            hb_font_set_variations(a->hb_fonts[i], &wvar, 1u);
        }
        hb_font_set_scale(a->hb_fonts[i], 15 * 64, 15 * 64);
    }

    if (a->faces[0] && a->faces[0]->units_per_EM > 0 && a->faces[0]->ascender > 0) {
        float upm = (float)a->faces[0]->units_per_EM;
        a->sans_ascent_em  = (float)a->faces[0]->ascender / upm;
        a->sans_descent_em = a->faces[0]->descender < 0 ? ((float)(-a->faces[0]->descender) / upm) : 0.20f;
    }
    if (a->faces[4] && a->faces[4]->units_per_EM > 0 && a->faces[4]->ascender > 0) {
        float upm = (float)a->faces[4]->units_per_EM;
        a->mono_ascent_em  = (float)a->faces[4]->ascender / upm;
        a->mono_descent_em = a->faces[4]->descender < 0 ? ((float)(-a->faces[4]->descender) / upm) : 0.20f;
    }

    a->hb_buf      = hb_buffer_create();
    a->pixels      = (uint8_t *)calloc((size_t)IG_ATLAS_W * (size_t)IG_ATLAS_H, 1u);
    a->shape_cache = (ig_shaped_run_t *)calloc(IG_ATLAS_SHAPE_CACHE_SLOTS, sizeof(ig_shaped_run_t));
    a->pen_x       = 2;
    a->pen_y       = 2;
    a->row_h       = 2;
    a->dirty       = true;
    a->dirty_y0    = 0;
    a->dirty_y1    = 4;
    return a->pixels != NULL && a->shape_cache != NULL;
}

bool ig_text_atlas_init(ig_text_atlas_t *a) {
    return ig_text_atlas_init_ex(a, NULL, NULL);
}

void ig_text_atlas_destroy(ig_text_atlas_t *a) {
    if (!a) return;
    if (a->shape_cache) {
        for (uint32_t i = 0u; i < IG_ATLAS_SHAPE_CACHE_SLOTS; i++) {
            free(a->shape_cache[i].text);
            free(a->shape_cache[i].glyphs);
        }
        free(a->shape_cache);
    }
    free(a->shape_scratch.text);
    free(a->shape_scratch.glyphs);
    if (a->hb_buf) hb_buffer_destroy(a->hb_buf);
    ig_fb_destroy_all(a);
    for (uint32_t i = 0u; i < IG_ATLAS_MAX_FONTS; i++) {
        if (a->hb_fonts[i]) hb_font_destroy(a->hb_fonts[i]);
        if (a->faces[i])    FT_Done_Face(a->faces[i]);
    }
    if (a->ft) FT_Done_FreeType(a->ft);
    free(a->pixels);
    memset(a, 0, sizeof(*a));
}

/* ==================== Glyph Rasterization & Cache ==================== */

void ig_text_atlas_set_size(ig_text_atlas_t *a, uint16_t font_id, uint16_t px_size) {
    if (!a) return;
    if (font_id >= IG_ATLAS_TOTAL_FONTS) font_id = 0u;
    ig_fb_set_size(a, font_id, px_size);
}

static uint32_t glyph_hash(uint16_t font_id, uint16_t px_size, uint32_t glyph_idx,
                           uint8_t phase, bool lcd_subpixel) {
    uint32_t h = ((uint32_t)font_id * 0x9e3779b1u) ^ ((uint32_t)px_size << 18) ^
                 ((uint32_t)((phase & 3u) | (lcd_subpixel ? 4u : 0u)) << 15) ^ glyph_idx;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h & (IG_ATLAS_MAX_GLYPHS - 1u);
}

static void atlas_reset_shelf(ig_text_atlas_t *a) {
    memset(a->pixels, 0, (size_t)IG_ATLAS_W * (size_t)IG_ATLAS_H);
    memset(a->table, 0, sizeof(a->table));
    a->glyph_count = 0u;
    a->reset_gen++;
    a->pen_x = 2;
    a->pen_y = 2;
    a->row_h = 2;
    a->dirty = true;
    a->dirty_y0 = 0;
    a->dirty_y1 = IG_ATLAS_H;
    if (a->color_pixels) {
        memset(a->color_pixels, 0, (size_t)IG_COLOR_ATLAS_W * (size_t)IG_COLOR_ATLAS_H * 4u);
        a->color_glyph_count = 0u;
        a->color_reset_gen++;
        a->color_pen_x = 2;
        a->color_pen_y = 2;
        a->color_row_h = 2;
        a->color_dirty = true;
        a->color_dirty_y0 = 0;
        a->color_dirty_y1 = IG_COLOR_ATLAS_H;
    }
}

const ig_atlas_glyph_t *ig_text_atlas_get_ex(ig_text_atlas_t *a, uint16_t font_id,
                                              uint16_t px_size, uint32_t glyph_idx,
                                              uint8_t phase, bool lcd_subpixel) {
    if (!a) return NULL;
    if (font_id >= IG_ATLAS_TOTAL_FONTS) font_id = 0u;
    if (px_size < 8u) px_size = 8u;
    if (px_size > 128u) px_size = 128u;
    bool color_face = ig_fb_is_color_id(a, font_id);
    phase = color_face ? 0u : (uint8_t)(phase & 3u);
    if (color_face) lcd_subpixel = false;

    for (int attempt = 0; attempt < 2; attempt++) {
        uint32_t slot = glyph_hash(font_id, px_size, glyph_idx, phase, lcd_subpixel);
        for (uint32_t probe = 0u; probe < IG_ATLAS_MAX_GLYPHS; probe++) {
            uint32_t idx = (slot + probe) & (IG_ATLAS_MAX_GLYPHS - 1u);
            ig_atlas_glyph_t *g = &a->table[idx];
            if (g->used) {
                if (g->font_id == font_id && g->px_size == px_size &&
                    g->glyph_idx == glyph_idx && g->phase == phase &&
                    g->is_lcd == lcd_subpixel) {
                    return g;
                }
                continue;
            }
            if (a->glyph_count * 4u >= IG_ATLAS_MAX_GLYPHS * 3u) {
                atlas_reset_shelf(a);
                break; /* retry once on clean shelf */
            }
            if (color_face) {
                bool color_retry = false;
                if (ig_fb_try_raster_color(a, font_id, px_size, glyph_idx, g, &color_retry)) {
                    if (color_retry) break; /* retry once on clean shelf */
                    g->atlas_x = 0u;
                    g->atlas_y = 0u;
                    g->is_lcd  = false;
                    return g;
                }
            }
            ig_text_atlas_set_size(a, font_id, px_size);
            FT_Face face = ig_fb_face_for_id(a, font_id);
            if (!face) return NULL;
            /* Spacing-locked vertical-only hinting + 4-phase quarter-pixel X shift for BOTH
             * grayscale (FT_LOAD_TARGET_LIGHT) and 3x LCD (FT_LOAD_TARGET_LCD, FreeType's
             * Y-only-hinted light variant -> 100% identical horizontal advances & kerning). */
            FT_Vector delta = { (FT_Pos)phase * 16, 0 };
            FT_Set_Transform(face, NULL, &delta);
            FT_Int32 load_flags = FT_LOAD_NO_BITMAP |
                                  (lcd_subpixel ? FT_LOAD_TARGET_LCD : FT_LOAD_TARGET_LIGHT);
            FT_Render_Mode render_mode = lcd_subpixel ? FT_RENDER_MODE_LCD : FT_RENDER_MODE_LIGHT;
            FT_Error ft_err = FT_Load_Glyph(face, glyph_idx, load_flags);
            if (ft_err == 0 && face->glyph->format != FT_GLYPH_FORMAT_BITMAP) {
                ft_err = FT_Render_Glyph(face->glyph, render_mode);
            }
            FT_Set_Transform(face, NULL, NULL);
            if (ft_err != 0) {
                return NULL;
            }
            FT_GlyphSlot gs = face->glyph;
            bool got_lcd = lcd_subpixel && (gs->bitmap.pixel_mode == FT_PIXEL_MODE_LCD) && (gs->bitmap.width >= 3u);
            int gh = (int)gs->bitmap.rows;
            int gw = got_lcd ? (int)(gs->bitmap.width / 3u) : (int)gs->bitmap.width;
            int byte_w = lcd_subpixel ? (gw * 3) : gw;

            if (byte_w > 0 && gh > 0) {
                if (byte_w + 4 >= IG_ATLAS_W || gh + 4 >= IG_ATLAS_H) {
                    return NULL;
                }
                if (a->pen_x + byte_w + 2 >= IG_ATLAS_W) {
                    a->pen_x = 2;
                    a->pen_y += a->row_h + 2;
                    a->row_h = 2;
                }
                if (a->pen_y + gh + 2 >= IG_ATLAS_H) {
                    atlas_reset_shelf(a);
                    break; /* retry once on clean shelf */
                }
                int ax = a->pen_x;
                int ay = a->pen_y;
                if (gs->bitmap.buffer) {
                    int pitch = gs->bitmap.pitch;
                    size_t stride = (size_t)(pitch >= 0 ? pitch : -pitch);
                    const uint8_t *src_base = (pitch >= 0)
                        ? gs->bitmap.buffer
                        : (gs->bitmap.buffer + (size_t)(gh - 1) * stride);
                    for (int r = 0; r < gh; r++) {
                        const uint8_t *src_row = (pitch >= 0)
                            ? (src_base + (size_t)r * stride)
                            : (src_base - (size_t)r * stride);
                        uint8_t *dst_row = a->pixels + (size_t)(ay + r) * (size_t)IG_ATLAS_W + (size_t)ax;
                        if (!lcd_subpixel || got_lcd) {
                            memcpy(dst_row, src_row, (size_t)byte_w);
                        } else {
                            /* Fallback bitmap-only gray/mono strike: expand to neutral [v,v,v] RGB triples */
                            for (int c = 0; c < gw; c++) {
                                uint8_t v = (gs->bitmap.pixel_mode == FT_PIXEL_MODE_MONO)
                                          ? ((src_row[c >> 3] & (0x80u >> (c & 7))) ? 255u : 0u)
                                          : src_row[c];
                                dst_row[c * 3 + 0] = v;
                                dst_row[c * 3 + 1] = v;
                                dst_row[c * 3 + 2] = v;
                            }
                        }
                    }
                }
                g->atlas_x = (uint16_t)ax;
                g->atlas_y = (uint16_t)ay;
                g->u0 = (float)ax / (float)IG_ATLAS_W;
                g->v0 = (float)ay / (float)IG_ATLAS_H;
                g->u1 = (float)(ax + byte_w) / (float)IG_ATLAS_W;
                g->v1 = (float)(ay + gh) / (float)IG_ATLAS_H;
                a->pen_x += byte_w + 2;
                if (gh > a->row_h) a->row_h = gh;
                if (ay < a->dirty_y0) a->dirty_y0 = ay;
                if (ay + gh > a->dirty_y1) a->dirty_y1 = ay + gh;
                a->dirty = true;
            } else {
                g->atlas_x = 0u;
                g->atlas_y = 0u;
                g->u0 = g->v0 = g->u1 = g->v1 = 0.0f;
            }
            g->font_id   = font_id;
            g->px_size   = px_size;
            g->glyph_idx = glyph_idx;
            g->bearing_x = (int16_t)gs->bitmap_left;
            g->bearing_y = (int16_t)gs->bitmap_top;
            g->w         = (uint16_t)gw;
            g->h         = (uint16_t)gh;
            g->phase     = phase;
            g->is_lcd    = lcd_subpixel;
            g->is_color  = false;
            g->used      = true;
            a->glyph_count++;
            return g;
        }
    }
    return NULL;
}

const ig_atlas_glyph_t *ig_text_atlas_get(ig_text_atlas_t *a, uint16_t font_id,
                                            uint16_t px_size, uint32_t glyph_idx,
                                            uint8_t phase) {
    return ig_text_atlas_get_ex(a, font_id, px_size, glyph_idx, phase, false);
}

/* ==================== HarfBuzz Shaped-Run Cache & Measurement (v1.0) ==================== */

static float atlas_clamp_ls_em(float em) {
    if (!isfinite(em) || fabsf(em) < 1e-5f) return 0.0f;
    if (em < -0.25f) return -0.25f;
    if (em >  1.0f)  return  1.0f;
    return em;
}

static uint64_t shape_run_hash(uint16_t font_id, uint16_t px_size, uint8_t flags,
                               const char *str, size_t len) {
    uint64_t h = UINT64_C(14695981039346656037);
    h ^= (uint64_t)font_id; h *= UINT64_C(1099511628211);
    h ^= (uint64_t)px_size; h *= UINT64_C(1099511628211);
    h ^= (uint64_t)flags;   h *= UINT64_C(1099511628211);
    for (size_t i = 0u; i < len; i++) {
        h ^= (uint8_t)str[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}

static bool shape_run_ensure_glyph_cap(ig_shaped_run_t *dst, uint32_t need) {
    if (need <= dst->glyph_cap) return true;
    uint32_t ncap = dst->glyph_cap ? dst->glyph_cap : 16u;
    while (ncap < need) ncap *= 2u;
    ig_shaped_glyph_t *ng = (ig_shaped_glyph_t *)realloc(dst->glyphs, (size_t)ncap * sizeof(ig_shaped_glyph_t));
    if (!ng) return false;
    dst->glyphs = ng;
    dst->glyph_cap = ncap;
    return true;
}

static bool shape_run_fill(ig_text_atlas_t *a, ig_shaped_run_t *dst,
                           uint64_t h, uint16_t font_id, uint16_t px_size, uint8_t flags,
                           const char *str, size_t len, bool save_text) {
    if (save_text) {
        if ((uint32_t)len > dst->text_cap) {
            uint32_t ncap = (uint32_t)len;
            if (ncap < 32u) ncap = 32u;
            char *nt = (char *)realloc(dst->text, ncap);
            if (!nt) return false;
            dst->text = nt;
            dst->text_cap = ncap;
        }
        memcpy(dst->text, str, len);
    }

    /* Zero-overhead pure-ASCII fast path (99%+ of UI runs skip UTF-8 fallback segmentation) */
    bool ascii_only = true;
    for (size_t i = 0u; i < len; i++) {
        if ((uint8_t)str[i] >= 0x80u) { ascii_only = false; break; }
    }

    ig_fb_subrun_t stack_runs[64];
    ig_fb_subrun_t *runs = stack_runs;
    uint32_t n_runs = 0u;
    if (ascii_only) {
        stack_runs[0].start   = 0u;
        stack_runs[0].end     = (uint32_t)len;
        stack_runs[0].font_id = font_id;
        n_runs = 1u;
    } else {
        uint32_t max_runs = 64u;
        if (len > 64u) {
            max_runs = (uint32_t)(len > 1024u ? 1024u : len);
            runs = (ig_fb_subrun_t *)malloc((size_t)max_runs * sizeof(ig_fb_subrun_t));
            if (!runs) { runs = stack_runs; max_runs = 64u; }
        }
        n_runs = ig_fb_segment_runs(a, font_id, str, len, runs, max_runs);
    }

    uint32_t total_glyphs = 0u;
    float adv = 0.0f;
    uint32_t clusters = 0u;

    for (uint32_t r = 0u; r < n_runs; r++) {
        uint16_t fid = runs[r].font_id;
        ig_text_atlas_set_size(a, fid, px_size);
        hb_font_t *hbf = ig_fb_hb_for_id(a, fid);
        if (!hbf) continue;

        hb_buffer_clear_contents(a->hb_buf);
        hb_buffer_add_utf8(a->hb_buf, str, (int)len,
                           (unsigned int)runs[r].start,
                           (int)(runs[r].end - runs[r].start));
        hb_buffer_guess_segment_properties(a->hb_buf);
        if ((flags & IG_TEXT_MEAS_TABULAR_NUMS) && fid < IG_ATLAS_MAX_FONTS) {
            const hb_feature_t feat_tnum = { HB_TAG('t', 'n', 'u', 'm'), 1u, 0u, (unsigned int)-1 };
            hb_shape(hbf, a->hb_buf, &feat_tnum, 1u);
        } else {
            hb_shape(hbf, a->hb_buf, NULL, 0u);
        }

        unsigned int count = 0u;
        hb_glyph_info_t *info = hb_buffer_get_glyph_infos(a->hb_buf, &count);
        hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(a->hb_buf, &count);
        if (count == 0u) continue;

        if (!shape_run_ensure_glyph_cap(dst, total_glyphs + count)) {
            if (runs != stack_runs) free(runs);
            return false;
        }

        bool is_col = ig_fb_is_color_id(a, fid);
        float pscale = ig_fb_uses_ot_funcs(a, fid) ? 1.0f : ig_fb_bitmap_scale_for_id(a, fid);
        for (unsigned int i = 0u; i < count; i++) {
            uint32_t oi = total_glyphs++;
            int32_t xoff = (pscale != 1.0f) ? (int32_t)lroundf((float)pos[i].x_offset * pscale) : pos[i].x_offset;
            int32_t yoff = (pscale != 1.0f) ? (int32_t)lroundf((float)pos[i].y_offset * pscale) : pos[i].y_offset;
            int32_t xadv = (pscale != 1.0f) ? (int32_t)lroundf((float)pos[i].x_advance * pscale) : pos[i].x_advance;
            dst->glyphs[oi].codepoint = info[i].codepoint;
            dst->glyphs[oi].cluster   = info[i].cluster;
            dst->glyphs[oi].x_offset  = xoff;
            dst->glyphs[oi].y_offset  = yoff;
            dst->glyphs[oi].x_advance = xadv;
            dst->glyphs[oi].font_id   = fid;
            dst->glyphs[oi].flags     = is_col ? (uint16_t)IG_SHAPED_GLYPH_COLOR : 0u;
            adv += (float)xadv / 64.0f;
            if (oi == 0u || dst->glyphs[oi].cluster != dst->glyphs[oi - 1u].cluster) clusters++;
        }
    }

    if (runs != stack_runs) free(runs);

    dst->hash           = h;
    dst->font_id        = font_id;
    dst->px_size        = px_size;
    dst->flags          = flags;
    dst->text_len       = (uint32_t)len;
    dst->glyph_count    = total_glyphs;
    dst->cluster_count  = clusters;
    dst->total_adv_phys = adv;
    dst->last_use       = ++a->shape_tick;
    dst->used           = true;
    return true;
}

const ig_shaped_run_t *ig_text_atlas_shape_run_ex(ig_text_atlas_t *a, uint16_t font_id,
                                                  uint16_t px_size, uint8_t flags,
                                                  const char *str, size_t len) {
    if (!a || !str || len == 0u) return NULL;
    if (font_id >= IG_ATLAS_MAX_FONTS) font_id = 0u;
    if (px_size < 8u) px_size = 8u;
    if (px_size > 128u) px_size = 128u;

    if (!a->shape_cache || len > IG_ATLAS_SHAPE_MAX_TEXT) {
        return shape_run_fill(a, &a->shape_scratch, 0u, font_id, px_size, flags, str, len, false)
             ? &a->shape_scratch : NULL;
    }

    uint64_t h = shape_run_hash(font_id, px_size, flags, str, len);
    uint32_t base = (uint32_t)(h & (IG_ATLAS_SHAPE_CACHE_SLOTS - 1u)) & ~3u;
    uint32_t lru_idx = base;
    uint64_t lru_tick = UINT64_MAX;

    for (uint32_t w = 0u; w < 4u; w++) {
        uint32_t idx = base + w;
        ig_shaped_run_t *e = &a->shape_cache[idx];
        if (e->used) {
            if (e->hash == h && e->font_id == font_id && e->px_size == px_size &&
                e->flags == flags && e->text_len == (uint32_t)len && memcmp(e->text, str, len) == 0) {
                e->last_use = ++a->shape_tick;
                return e;
            }
            if (e->last_use < lru_tick) {
                lru_tick = e->last_use;
                lru_idx  = idx;
            }
        } else {
            lru_idx  = idx;
            lru_tick = 0u;
            break;
        }
    }

    ig_shaped_run_t *slot = &a->shape_cache[lru_idx];
    return shape_run_fill(a, slot, h, font_id, px_size, flags, str, len, true) ? slot : NULL;
}

const ig_shaped_run_t *ig_text_atlas_shape_run(ig_text_atlas_t *a, uint16_t font_id,
                                                 uint16_t px_size, const char *str, size_t len) {
    return ig_text_atlas_shape_run_ex(a, font_id, px_size, 0u, str, len);
}

float ig_text_atlas_measure_run_ex(ig_text_atlas_t *a, uint16_t font_id, float logical_px,
                                   float scale, uint8_t flags, float letter_spacing_em,
                                   const char *str, size_t len) {
    if (!a || !str || len == 0u) return 0.0f;
    if (font_id >= IG_ATLAS_MAX_FONTS) font_id = 0u;
    if (scale < 0.5f) scale = 1.0f;
    uint16_t phys_px = (uint16_t)lroundf(logical_px * scale);
    if (phys_px < 8u) phys_px = 8u;
    if (phys_px > 128u) phys_px = 128u;

    const ig_shaped_run_t *run = ig_text_atlas_shape_run_ex(a, font_id, phys_px, flags, str, len);
    if (!run) return 0.0f;
    float adv_phys = run->total_adv_phys;
    float ls_em = atlas_clamp_ls_em(letter_spacing_em);
    if (ls_em != 0.0f && run->cluster_count > 1u) {
        adv_phys += (ls_em * (float)phys_px) * (float)(run->cluster_count - 1u);
        if (adv_phys < 0.0f) adv_phys = 0.0f;
    }
    return adv_phys / scale;
}

float ig_text_atlas_measure_run(ig_text_atlas_t *a, uint16_t font_id, float logical_px,
                                 float scale, const char *str, size_t len) {
    return ig_text_atlas_measure_run_ex(a, font_id, logical_px, scale, 0u, 0.0f, str, len);
}

ig_vec2_t ig_text_atlas_measure_v1_ex(const char *text, size_t len, float font_px,
                                      const ig_text_meas_opts_t *opts, float max_w, void *ud) {
    ig_text_atlas_t *a = (ig_text_atlas_t *)ud;
    bool monospace  = opts ? opts->monospace : false;
    uint8_t weight  = opts ? opts->weight : 0u;
    uint8_t raw_fl  = opts ? opts->flags : 0u;
    uint8_t flags   = (uint8_t)(raw_fl & IG_TEXT_MEAS_TABULAR_NUMS);
    bool exact_adv  = (raw_fl & IG_TEXT_MEAS_EXACT_ADVANCE) != 0u;
    bool wrap       = opts ? opts->wrap : false;
    float ls_em     = opts ? atlas_clamp_ls_em(opts->letter_spacing_em) : 0.0f;

    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float line_h = ceilf(fpx * 1.38f);
    if (!a || !text || len == 0u) {
        ig_vec2_t out = { 0.0f, line_h };
        return out;
    }

    uint16_t slot = ig_text_atlas_slot(monospace, weight);
    float sc = a->measure_dpi_scale >= 0.5f ? a->measure_dpi_scale : 1.0f;
    uint16_t phys_px = (uint16_t)lroundf(fpx * sc);
    if (phys_px < 8u) phys_px = 8u;
    if (phys_px > 128u) phys_px = 128u;
    float ls_log = (ls_em != 0.0f) ? ((ls_em * (float)phys_px) / sc) : 0.0f;
    float space_w = ig_text_atlas_measure_run_ex(a, slot, fpx, sc, flags, 0.0f, " ", 1u);

    float max_line_w = 0.0f;
    float cur_w = 0.0f;
    uint32_t pending_spaces = 0u;
    uint32_t lines = 1u;

    size_t i = 0u;
    while (i < len) {
        if (text[i] == '\n') {
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = 0.0f;
            pending_spaces = 0u;
            lines++;
            i++;
            continue;
        }
        if (wrap && max_w > fpx * 1.5f) {
            if (text[i] == ' ') {
                if (cur_w > 0.0f) pending_spaces++;
                i++;
                continue;
            }
            size_t ws = i;
            while (i < len && text[i] != ' ' && text[i] != '\n') i++;
            size_t wlen = i - ws;
            float ww = (wlen > 0u) ? ig_text_atlas_measure_run_ex(a, slot, fpx, sc, flags, ls_em, text + ws, wlen) : 0.0f;
            float sp_track = (cur_w > 0.0f && pending_spaces > 0u) ? ((float)(pending_spaces + 1u) * ls_log) : 0.0f;
            float need = fmaxf(0.0f, cur_w + (float)pending_spaces * space_w + sp_track + ww);
            if (cur_w > 0.0f && need > max_w + 0.25f) {
                if (cur_w > max_line_w) max_line_w = cur_w;
                cur_w = ww;
                lines++;
            } else {
                cur_w = need;
            }
            pending_spaces = 0u;
        } else {
            size_t ls = i;
            while (i < len && text[i] != '\n') i++;
            float lw = ig_text_atlas_measure_run_ex(a, slot, fpx, sc, flags, ls_em, text + ls, i - ls);
            cur_w += lw;
        }
    }
    if (cur_w > max_line_w) max_line_w = cur_w;
    float out_w = exact_adv ? max_line_w : (wrap ? ceilf(max_line_w) : ceilf(max_line_w + 1.0f));
    ig_vec2_t out = { out_w, (float)lines * line_h };
    return out;
}

ig_vec2_t ig_text_atlas_measure_v1_w(const char *text, size_t len, float font_px,
                                       bool monospace, uint8_t weight, bool wrap,
                                       float max_w, void *ud) {
    ig_text_meas_opts_t opts = {
        .weight = weight,
        .flags = 0u,
        .letter_spacing_em = 0.0f,
        .monospace = monospace,
        .wrap = wrap,
    };
    return ig_text_atlas_measure_v1_ex(text, len, font_px, &opts, max_w, ud);
}

ig_vec2_t ig_text_atlas_measure_v1(const char *text, size_t len, float font_px,
                                     bool monospace, bool wrap, float max_w, void *ud) {
    uint8_t est_wt = 0u;
    if (!monospace) {
        if (font_px >= 30.0f)      est_wt = 3u;
        else if (font_px >= 25.0f) est_wt = 2u;
        else if (font_px >= 21.0f) est_wt = 1u;
    }
    return ig_text_atlas_measure_v1_w(text, len, font_px, monospace, est_wt, wrap, max_w, ud);
}
