#ifndef IGNI_SHADER_TRANSPILE_H
#define IGNI_SHADER_TRANSPILE_H

#include "ig_shader.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Pure ISO C11 GLSL 450 Transpiler ====================
 * In-memory lexer, recursive-descent AST parser, semantic/portability checker
 * (SH001..SH010), minified WebGPU WGSL emitter, and minified WebGL2 GLSL ES 3.00
 * emitter for Igni's locked 512-byte std140 fragment shader ABI.
 *
 * Zero OS, POSIX, file I/O, Vulkan, or Wayland dependencies.
 * Compiles cleanly under gcc, clang, static musl-gcc, ASan/UBSan/LSan,
 * and freestanding wasm32 (-nostdlib).
 */

typedef struct {
    uint32_t line, col;
    bool     is_warning;
    char     code[16];
    char     message[256];
    char     hint[256];
} ig_shader_diag_t;

typedef struct {
    bool              ok;
    char             *wgsl;        /* malloc'd minified WGSL (NULL on error) */
    size_t            wgsl_len;
    char             *webgl2;      /* malloc'd minified GLSL ES 3.00 (NULL on error) */
    size_t            webgl2_len;
    ig_shader_diag_t *diags;
    uint32_t          diag_count;
    uint32_t          error_count;
    uint32_t          warning_count;
} ig_shader_transpile_result_t;

/* Parse, check portability (SH001..SH010), and optionally emit minified WGSL & WebGL2 ES 3.00. */
bool ig_shader_transpile_glsl(const char *src, size_t src_len,
                              const char *filename,
                              bool emit_backends,
                              ig_shader_transpile_result_t *out);

void ig_shader_transpile_result_free(ig_shader_transpile_result_t *res);

/* Register a custom fragment shader from canonical GLSL 450 source when precompiled
 * backend payloads are absent (transpiles on demand to WGSL + WebGL2 ES 3.00 and
 * deduplicates by name to avoid redundant re-transpilation on remounts). */
ig_shader_t ig_shader_register_glsl(ig_ctx_t *ctx, const ig_shader_desc_t *desc,
                                    char *err_buf, size_t err_cap);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_SHADER_TRANSPILE_H */
