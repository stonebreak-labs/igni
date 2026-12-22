#ifndef IGNI_TRACE_H
#define IGNI_TRACE_H

#include "ig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Causal Signal / Layout / Render Trace Ring Buffer ====================
 * Pure ISO C11 optional diagnostic ring buffer recording:
 *   signal_write -> node_dirty -> layout_solve -> render_compile
 * Zero memory allocation and zero overhead (single bool check) when disabled.
 */

typedef enum {
    IG_TRACE_SIGNAL_WRITE = 0,
    IG_TRACE_NODE_DIRTY,
    IG_TRACE_LAYOUT_SOLVE,
    IG_TRACE_RENDER_COMPILE
} ig_trace_kind_t;

typedef struct {
    uint64_t         seq;
    ig_trace_kind_t kind;
    uint32_t         handle_raw; /* sig / node / win handle raw bits */
    uint32_t         a;          /* sig val_kind | dirty mask | layout visits | cmd_count */
    uint32_t         b;          /* sig sub_count | 0 | cache_hits | 0 */
    uint64_t         c;          /* sig version | 0 | layout pass_count | compile_count */
} ig_trace_ev_t;

void        ig_trace_set_enabled(ig_ctx_t *ctx, bool enabled);
bool        ig_trace_is_enabled(const ig_ctx_t *ctx);
void        ig_trace_clear(ig_ctx_t *ctx);
uint32_t    ig_trace_count(const ig_ctx_t *ctx);
uint64_t    ig_trace_total(const ig_ctx_t *ctx);
bool        ig_trace_get(const ig_ctx_t *ctx, uint32_t index, ig_trace_ev_t *out);
const char *ig_trace_kind_name(ig_trace_kind_t kind);
bool        ig_trace_write_json(const ig_ctx_t *ctx, ig_str_buf_t *out);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_TRACE_H */
