/*
 * Igni v0.5.0 — Single-TU Pure-C11 Unified CLI Unity Build (`bin/igni` & `bin/musl/igni`)
 *
 * Compiles all 15 CLI subcommands, shared TOON/JSON/file utilities, RFC 1951 DEFLATE
 * encoder, minipng codec, and GLSL 450 transpiler (under IGNI_HEADLESS_ONLY) in ONE
 * translation unit for faster builds, tighter static musl size, and zero cross-TU drift.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#if !defined(IGNI_CLI_PART) || IGNI_CLI_PART == 1
#include "ig_deflate.c"
#include "ig_minipng.c"
#include "igni_lint.c"
#include "igni_verify.c"
#include "igni_audit.c"
#include "igni_check.c"
#endif

#if !defined(IGNI_CLI_PART) || IGNI_CLI_PART == 2
#include "igni_tool_util.c"
#ifdef IGNI_HEADLESS_ONLY
#define IGNI_SHADER_TRANSPILE_ONLY
#include "../src/core/ig_shader_transpile.c"
#endif
#include "igni_init.c"
#include "igni_build.c"
#include "igni_shader.c"
#include "igni_ctl.c"
#include "igni_doc.c"
#include "igni_schema.c"
#include "igni_doctor.c"
#include "igni_learn.c"
#include "igni_index.c"
#ifndef IGNI_HEADLESS_ONLY
#include "igni_workbench.c"
#endif
#include "igni.c"
#endif
