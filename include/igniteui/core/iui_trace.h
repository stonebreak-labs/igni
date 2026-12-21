#ifndef IGNITE_UI_TRACE_H
#define IGNITE_UI_TRACE_H

#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Causal Signal / Layout / Render Trace Ring Buffer ====================
 * Pure ISO C11 optional diagnostic ring buffer recording:
 *   signal_write -> node_dirty -> layout_solve -> render_compile
 * Zero memory allocation and zero overhead (single bool check) when disabled.
 */

typedef enum {
    IUI_TRACE_SIGNAL_WRITE = 0,
    IUI_TRACE_NODE_DIRTY,
    IUI_TRACE_LAYOUT_SOLVE,
    IUI_TRACE_RENDER_COMPILE
} iui_trace_kind_t;

typedef struct {
    uint64_t         seq;
    iui_trace_kind_t kind;
    uint32_t         handle_raw; /* sig / node / win handle raw bits */
    uint32_t         a;          /* sig val_kind | dirty mask | layout visits | cmd_count */
    uint32_t         b;          /* sig sub_count | 0 | cache_hits | 0 */
    uint64_t         c;          /* sig version | 0 | layout pass_count | compile_count */
} iui_trace_ev_t;

void        iui_trace_set_enabled(iui_ctx_t *ctx, bool enabled);
bool        iui_trace_is_enabled(const iui_ctx_t *ctx);
void        iui_trace_clear(iui_ctx_t *ctx);
uint32_t    iui_trace_count(const iui_ctx_t *ctx);
uint64_t    iui_trace_total(const iui_ctx_t *ctx);
bool        iui_trace_get(const iui_ctx_t *ctx, uint32_t index, iui_trace_ev_t *out);
const char *iui_trace_kind_name(iui_trace_kind_t kind);
bool        iui_trace_write_json(const iui_ctx_t *ctx, iui_str_buf_t *out);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_TRACE_H */
