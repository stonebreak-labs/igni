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

/* Shared inflated template/schema text blob (owned by tools/igni_init.c; caller frees). */
char *igni_blob_inflate(const unsigned int **out_offs);

/* Shared contact-sheet raster & JSON primitives (owned by tools/igni_audit.c; zero duplication). */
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
void ig_tool_json_str(const char *s);
const char *ig_tool_json_skip_str(const char *p);
int ig_tool_json_parse_str(const char *p, char *out, unsigned long cap);
const char *ig_tool_json_find_key(const char *start, const char *end, const char *key);

/* Blueprint lookup & extraction from the compressed offline docs blob (owned by tools/igni_doc.c). */
bool  igni_doc_is_blueprint(const char *name);
bool  igni_doc_copy_blueprint(const char *name, char **out_main,
                              char **out_extra_path, char **out_extra_src);

#endif /* IGNI_CMDS_H */
