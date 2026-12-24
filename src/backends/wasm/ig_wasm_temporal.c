/*
 * Igni v0.4.0 — Opt-In Freestanding WebAssembly Temporal Wall-Clock Bundle
 * Archived into build/wasm/libigni_wasm_os.a: ONLY extracted by wasm-ld when the app
 * calls ig_temporal_* / ig_date_* / IG_DATE_PICKER APIs, guaranteeing 0 B overhead in
 * minimal apps such as site/igni_hello.wasm.
 */

#include <stdbool.h>
#include <stdint.h>

/* Imported JS Host Wall-Clock Functions (site/igni_host.js) */
extern double  ig_wasm_js_wall_clock_ms(void);
extern int32_t ig_wasm_js_tz_offset_min(void);

static bool wasm_now_wall_clock(void *ud, int64_t *out_epoch_ms, int32_t *out_utc_offset_min) {
    (void)ud;
    if (out_epoch_ms) *out_epoch_ms = (int64_t)ig_wasm_js_wall_clock_ms();
    if (out_utc_offset_min) *out_utc_offset_min = ig_wasm_js_tz_offset_min();
    return true;
}

#define IG_TEMPORAL_FALLBACK_WALL_CLOCK wasm_now_wall_clock
#include "../../core/ig_temporal.c"
