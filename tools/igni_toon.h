/*
 * tools/igni_toon.h — Zero-Alloc Pure-C11 TOON (Token-Oriented Object Notation) Emitter
 *
 * Compact default CLI output format (`text/toon`) achieving >= 3.5x token reduction
 * versus JSON while remaining lossless, deterministic, and directly human/agent-readable.
 * Implemented once in tools/igni_tool_util.c to minimize static `bin/musl/igni` footprint.
 */
#ifndef IGNI_TOON_H
#define IGNI_TOON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    FILE *fp;
    int   saved_fd;
    bool  active;
} ig_toon_cap_t;

void ig_toon_fstr(FILE *fp, const char *s);
bool ig_toon_from_json(FILE *fp, const char *json);
void ig_toon_cap_begin(ig_toon_cap_t *c, bool want_toon);
void ig_toon_cap_end(ig_toon_cap_t *c);

#endif /* IGNI_TOON_H */
