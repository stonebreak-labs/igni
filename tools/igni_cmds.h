/*
 * tools/igni_cmds.h — Unified Pure-C11 `igni` CLI Subcommand Entrypoints
 *
 * Single executable (`bin/igni`, plus static zero-dependency `bin/musl/igni`)
 * consolidating all 15 Igni developer, indexing, shader, verification & agent-native tools.
 */
#ifndef IGNI_CMDS_H
#define IGNI_CMDS_H

#include <stdint.h>
#include "../include/igni/core/ig_version.h"

#define IGNI_VERSION IGNI_VERSION_STRING

int igni_cmd_index(int argc, char **argv);
int igni_cmd_init(int argc, char **argv);
int igni_cmd_build(int argc, char **argv);
int igni_cmd_run(int argc, char **argv);
int igni_cmd_workbench(int argc, char **argv);
int igni_cmd_check(int argc, char **argv);
int igni_cmd_lint(int argc, char **argv);
int igni_cmd_shader(int argc, char **argv);
int igni_cmd_verify(int argc, char **argv);
int igni_cmd_audit(int argc, char **argv);
int igni_cmd_ctl(int argc, char **argv);
int igni_cmd_doc(int argc, char **argv);
int igni_cmd_schema(int argc, char **argv);
int igni_cmd_doctor(int argc, char **argv);
int igni_cmd_learn(int argc, char **argv);

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

static inline double ig_tool_strtod(const char *s, char **endptr) {
    if (!s) { if (endptr) *endptr = NULL; return 0.0; }
    const char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    bool neg = false;
    if (*p == '-') { neg = true; p++; }
    else if (*p == '+') { p++; }
    double val = 0.0;
    bool has_digit = false;
    while (*p >= '0' && *p <= '9') {
        val = val * 10.0 + (double)(*p - '0');
        has_digit = true;
        p++;
    }
    if (*p == '.') {
        p++;
        double frac = 0.1;
        while (*p >= '0' && *p <= '9') {
            val += (double)(*p - '0') * frac;
            frac *= 0.1;
            has_digit = true;
            p++;
        }
    }
    if (!has_digit) {
        if (endptr) *endptr = (char *)s;
        return 0.0;
    }
    if (*p == 'e' || *p == 'E') {
        const char *ep = p + 1;
        bool eneg = false;
        if (*ep == '-') { eneg = true; ep++; }
        else if (*ep == '+') { ep++; }
        if (*ep >= '0' && *ep <= '9') {
            int expv = 0;
            while (*ep >= '0' && *ep <= '9') {
                if (expv < 308) expv = expv * 10 + (*ep - '0');
                ep++;
            }
            double mul = 1.0, b = eneg ? 0.1 : 10.0;
            while (expv > 0) {
                if (expv & 1) mul *= b;
                b *= b;
                expv >>= 1;
            }
            val *= mul;
            p = ep;
        }
    }
    if (endptr) *endptr = (char *)p;
    return neg ? -val : val;
}

/* Shared inflated template/schema text blob (owned by tools/igni_doc.c; caller frees). */
char *igni_blob_inflate(const unsigned int **out_offs);
void  igni_print_blob_tmpl(int idx);

/* Shared contact-sheet raster primitives (owned by tools/igni_audit.c; zero duplication). */
void ig_cs_fill_rect(uint8_t *dst, uint32_t w, uint32_t h,
                     int rx, int ry, int rw, int rh,
                     uint8_t r, uint8_t g, uint8_t b);
void ig_cs_draw_dot(uint8_t *dst, uint32_t w, uint32_t h,
                    int cx, int cy, int rad,
                    uint8_t r, uint8_t g, uint8_t b);
void ig_cs_draw_text(uint8_t *dst, uint32_t w, uint32_t h,
                     int x, int y, int scale, int max_px,
                     const char *text, uint8_t r, uint8_t g, uint8_t b);
void ig_cs_blit_downscale(uint8_t *dst, uint32_t dw, uint32_t dh,
                          int dx0, int dy0, uint32_t tw, uint32_t th,
                          const uint8_t *src, uint32_t sw, uint32_t sh);

/* Shared CLI utilities & RFC 8259 JSON primitives (owned by tools/igni_tool_util.c). */
void ig_tool_json_fstr(FILE *fp, const char *s);
void ig_tool_json_str(const char *s);
static inline void json_str(const char *s) { ig_tool_json_str(s); }
const char *ig_tool_json_skip_str(const char *p);
int ig_tool_json_parse_str(const char *p, char *out, unsigned long cap);
const char *ig_tool_json_find_key(const char *start, const char *end, const char *key);
double ig_tool_now_ms(void);
void ig_tool_sleep_ms(int ms);
uint8_t *ig_tool_read_file(const char *path, size_t max_bytes, size_t *out_len);
bool ig_tool_find_in_path(const char *exe, char *out, size_t cap);
bool ig_tool_str_icontains(const char *hay, const char *needle);
int ig_tool_split_csv(const char *csv, char out[][128], int max_n);
typedef struct {
    char  **items;
    size_t  count;
    size_t  cap;
} ig_tool_strvec_t;
void ig_tool_sv_free(ig_tool_strvec_t *v);
bool ig_tool_sv_push(ig_tool_strvec_t *v, const char *s);
void ig_tool_collect_c_sources(const char *dir, ig_tool_strvec_t *out, int depth);

/* Blueprint lookup & extraction from the compressed offline docs blob (owned by tools/igni_doc.c). */
bool  igni_doc_is_blueprint(const char *name);
bool  igni_doc_copy_blueprint(const char *name, char **out_main,
                              char **out_extra_path, char **out_extra_src);

#endif /* IGNI_CMDS_H */
