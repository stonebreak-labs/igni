#ifndef IGNI_CHANNEL_H
#define IGNI_CHANNEL_H

#include "ig_types.h"
#include "ig_signal.h"
#include "ig_async.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Transport-Agnostic Wire Channel & Chaos Replay (Pure ISO C11) ====================
 * Pure freestanding ISO C11 duplex RPC and stream framing (`ig_channel_t`) with:
 * - ZERO OS, POSIX, socket, file, or `<stdio.h>` headers in core
 * - NDJSON (`\n`), SSE (blank-line `data:`), and raw-chunk framing across arbitrarily fragmented reads
 * - Top-level `"id"` RPC correlation, per-request timeouts, and exponential reconnect backoff via timers
 * - Deterministic recorded-trace replay (`ig_channel_attach_replay_mem`) and network chaos injection
 *   (`latency_min_ms..latency_max_ms`, `jitter_ms`, `fail_every_n`, `reorder_pairs`, `30 Hz` streams)
 * - Scope-owned lifecycle (`ig_scope_t`) with 0 UAF / 0 leaks on unmount mid-flight
 * - Dead-code strips to 0 B when unused.
 */

typedef struct ig_channel ig_channel_t;

typedef enum {
    IG_CHAN_NDJSON     = 0, /* Newline-delimited JSON lines ('\n', strips optional '\r') */
    IG_CHAN_SSE        = 1, /* Server-Sent Events (blank-line delimited data: frames) */
    IG_CHAN_RAW_CHUNKS = 2  /* Raw byte chunks passed through directly */
} ig_chan_framing_t;

typedef enum {
    IG_CHAN_DISCONNECTED = 0,
    IG_CHAN_CONNECTING,
    IG_CHAN_CONNECTED,
    IG_CHAN_RECONNECTING,
    IG_CHAN_CLOSED
} ig_chan_state_t;

/* Built-in transport tags (custom transports may use 0 or any unique tag) */
#define IG_CHAN_TP_TAG_NONE   0u
#define IG_CHAN_TP_TAG_REPLAY 0x52504C59u /* 'RPLY' */
#define IG_CHAN_TP_TAG_POSIX  0x504F5358u /* 'POSX' */
#define IG_CHAN_TP_TAG_WASM   0x5741534Du /* 'WASM' */

/* Default limits */
#define IG_CHAN_DEFAULT_MAX_FRAME_BYTES 262144u /* 256 KiB */
#define IG_CHAN_DEFAULT_TIMEOUT_MS      5000u
#define IG_CHAN_DEFAULT_RECONNECT_MIN   250u
#define IG_CHAN_DEFAULT_RECONNECT_MAX   4000u

/* -------------------- Callbacks & Transport Vtable -------------------- */

typedef void (*ig_chan_event_fn)(ig_ctx_t *ctx, ig_channel_t *ch,
                                 const char *frame, size_t len, void *ud);

typedef void (*ig_chan_reply_fn)(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                                 const char *frame, size_t len, void *ud);

typedef void (*ig_chan_err_fn)(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                               const char *err_msg, void *ud);

typedef void (*ig_chan_state_fn)(ig_ctx_t *ctx, ig_channel_t *ch,
                                 ig_chan_state_t state, const char *reason, void *ud);

typedef struct {
    bool    (*connect)(ig_channel_t *ch, void *tp_ud);
    bool    (*send_raw)(ig_channel_t *ch, const char *bytes, size_t len, void *tp_ud);
    void    (*close)(ig_channel_t *ch, void *tp_ud);
    void    (*destroy)(void *tp_ud);
    void     *tp_ud;
    uint32_t  transport_tag; /* optional adapter tag (IG_CHAN_TP_TAG_*) */
} ig_channel_transport_t;

typedef struct {
    ig_chan_framing_t framing;            /* default IG_CHAN_NDJSON */
    uint32_t          max_frame_bytes;    /* 0 -> 256 KiB */
    uint32_t          default_timeout_ms; /* 0 -> 5000 ms */
    uint32_t          reconnect_min_ms;   /* 0 -> 250 ms */
    uint32_t          reconnect_max_ms;   /* 0 -> 4000 ms */
    bool              no_auto_reconnect;  /* false = exponential backoff reconnect on disconnect */
    ig_chan_event_fn  on_event;           /* unsolicited broadcasts, SSE frames, or raw chunks */
    ig_chan_state_fn  on_state;           /* optional connection state callback */
    void             *ud;
} ig_channel_desc_t;

/* -------------------- Deterministic Network Chaos Configuration -------------------- */

typedef struct {
    bool     enabled;
    uint32_t latency_min_ms;     /* minimum RPC reply delay (e.g. 180) */
    uint32_t latency_max_ms;     /* maximum RPC reply delay (e.g. 480) */
    uint32_t jitter_ms;          /* additional bounded deterministic jitter (e.g. 90) */
    uint32_t stream_interval_ms; /* override replay stream tick interval (e.g. 33 for 30 Hz) */
    uint32_t fail_every_n;       /* 0 = off; N > 0 = deterministically fail every Nth request */
    bool     reorder_pairs;      /* swap completion order of back-to-back overlapping requests */
    uint32_t seed;               /* deterministic xorshift32 PRNG seed (0 -> default constant) */
} ig_chaos_cfg_t;

/* Context-wide chaos hook (inherited by replay channels and chaos-wrapped channels) */
void                  ig_ctx_set_chaos(ig_ctx_t *ctx, const ig_chaos_cfg_t *cfg);
const ig_chaos_cfg_t *ig_ctx_get_chaos(const ig_ctx_t *ctx);

/* -------------------- Channel Lifecycle & Transport Wiring -------------------- */

/* Creates a scope-owned channel (auto-closed and freed when the active ig_scope_t disposes). */
ig_channel_t *ig_channel_create(ig_ctx_t *ctx, const ig_channel_desc_t *desc);

/* Manually closes and destroys a channel (safe even if scope-owned or called from a callback). */
void          ig_channel_destroy(ig_channel_t *ch);

/* Replaces the active transport (cleanly closes/destroys any prior transport). */
bool          ig_channel_set_transport(ig_channel_t *ch, const ig_channel_transport_t *tp);

/* Initiates transport connection (transitions to CONNECTING; transport calls notify_open). */
bool          ig_channel_connect(ig_channel_t *ch);

/* Permanently closes the channel, cancels timers and pending RPCs, and suppresses reconnects. */
void          ig_channel_close(ig_channel_t *ch);

/* Optional per-channel chaos configuration (overrides context-wide chaos when enabled). */
void          ig_channel_enable_chaos(ig_channel_t *ch, const ig_chaos_cfg_t *cfg);

/* -------------------- Transport Inbound Hooks -------------------- */

/* Feeds raw bytes from a transport into the channel framer (safe across 1-byte or coalesced reads). */
void          ig_channel_feed_rx(ig_channel_t *ch, const char *bytes, size_t len);

/* Notifies the channel that the underlying transport connection is open and ready. */
void          ig_channel_notify_open(ig_channel_t *ch);

/* Notifies the channel that the transport disconnected (fails in-flight RPCs & schedules backoff). */
void          ig_channel_notify_disconnect(ig_channel_t *ch, const char *err_msg);

/* -------------------- Outbound Messaging & Correlated RPC -------------------- */

/* Sends an outbound frame (auto-appends '\n' in IG_CHAN_NDJSON when missing). */
bool          ig_channel_send(ig_channel_t *ch, const char *payload, size_t len);

/* Mints a monotonic non-zero request ID for custom wire formatting with ig_channel_request_raw(). */
uint64_t      ig_channel_next_req_id(ig_channel_t *ch);

/* Formats `{"id":N,"op":"<op_or_method>",...}` and registers a correlated RPC with timeout. */
uint64_t      ig_channel_request(ig_channel_t *ch, const char *op_or_method,
                                 const char *params_json, uint32_t timeout_ms,
                                 ig_chan_reply_fn on_reply, ig_chan_err_fn on_error, void *ud);

/* Sends a pre-formatted JSON request line with explicit `req_id` and registers correlation/timeout. */
uint64_t      ig_channel_request_raw(ig_channel_t *ch, uint64_t req_id,
                                     const char *json_line, size_t len, uint32_t timeout_ms,
                                     ig_chan_reply_fn on_reply, ig_chan_err_fn on_error, void *ud);

/* Cancels an in-flight RPC (suppresses reply/error callbacks and cancels its timeout timer). */
bool          ig_channel_cancel_request(ig_channel_t *ch, uint64_t req_id);

/* -------------------- Reactive State & Introspection -------------------- */

ig_sig_t        ig_channel_state_sig(const ig_channel_t *ch);      /* i32 (ig_chan_state_t) */
ig_sig_t        ig_channel_connected_sig(const ig_channel_t *ch);  /* bool */
ig_chan_state_t ig_channel_state(const ig_channel_t *ch);
bool            ig_channel_is_connected(const ig_channel_t *ch);
uint32_t        ig_channel_inflight_count(const ig_channel_t *ch);
uint32_t        ig_channel_reconnect_attempts(const ig_channel_t *ch);
ig_ctx_t       *ig_channel_ctx(const ig_channel_t *ch);
void           *ig_channel_transport_ud(const ig_channel_t *ch);
uint32_t        ig_channel_transport_tag(const ig_channel_t *ch);

/* -------------------- Deterministic Recorded-Trace & Chaos Replay Transport -------------------- */

/* Attaches a pure-C11 in-memory NDJSON trace replay transport supporting:
 *   {"trace":"connect","frame":{...}}
 *   {"trace":"match","contains":"...","reply":{...}}  (or "ok":false,"error":"...")
 *   {"trace":"stream","interval_ms":33,"frame":{...}}
 * Inherits context chaos via ig_ctx_get_chaos() when `chaos_cfg` is NULL or disabled.
 */
bool          ig_channel_attach_replay_mem(ig_channel_t *ch, const char *trace_ndjson,
                                           size_t trace_len, const ig_chaos_cfg_t *chaos_cfg);

/* Convenience wrapper for NUL-terminated NDJSON trace strings. */
bool          ig_channel_attach_replay(ig_channel_t *ch, const char *trace_ndjson,
                                       const ig_chaos_cfg_t *chaos_cfg);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_CHANNEL_H */
