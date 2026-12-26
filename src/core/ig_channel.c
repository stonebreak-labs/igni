#include "ig_internal.h"

#include <string.h>

#include "ig_channel_json.h"

/* ==================== Internal Channel & Replay Data Structures ==================== */

typedef struct ig_chan_guard {
    ig_channel_t *ch;
    ig_alloc_t    alloc;
} ig_chan_guard_t;

typedef struct ig_chan_req {
    ig_channel_t       *ch;
    uint64_t            req_id;
    ig_chan_reply_fn    on_reply;
    ig_chan_err_fn      on_error;
    void               *ud;
    ig_timer_t          timer;
    struct ig_chan_req *prev;
    struct ig_chan_req *next;
} ig_chan_req_t;

typedef struct ig_chan_delayed {
    ig_channel_t           *ch;
    char                   *frame;
    size_t                  len;
    uint64_t                fire_at_ms;
    ig_timer_t              timer;
    bool                    direct_dispatch;
    struct ig_chan_delayed *prev;
    struct ig_chan_delayed *next;
} ig_chan_delayed_t;

typedef struct {
    char    *contains;
    size_t   contains_len;
    char    *reply;
    size_t   reply_len;
    char    *error_msg;
    bool     ok_false;
    bool     has_delay_ms;
    uint32_t delay_ms;
} ig_chan_match_rule_t;

typedef struct {
    char  *frame;
    size_t len;
} ig_chan_frame_buf_t;

typedef struct {
    ig_alloc_t            alloc;
    ig_channel_t         *ch;
    ig_chaos_cfg_t        chaos;
    ig_chan_frame_buf_t  *connect_frames;
    uint32_t              connect_count;
    ig_chan_match_rule_t *rules;
    uint32_t              rule_count;
    ig_chan_frame_buf_t  *stream_frames;
    uint32_t              stream_count;
    uint32_t              stream_interval_ms;
    uint32_t              stream_idx;
    ig_timer_t            stream_timer;
    bool                  connected;
} ig_chan_replay_t;

struct ig_channel {
    ig_alloc_t             alloc;
    ig_ctx_t              *ctx;
    ig_scope_t             owner_scope;
    ig_chan_guard_t       *guard;

    ig_chan_framing_t      framing;
    uint32_t               max_frame_bytes;
    uint32_t               default_timeout_ms;
    uint32_t               reconnect_min_ms;
    uint32_t               reconnect_max_ms;
    bool                   no_auto_reconnect;
    ig_chan_event_fn       on_event;
    ig_chan_state_fn       on_state;
    void                  *ud;

    ig_channel_transport_t tp;
    bool                   has_transport;
    ig_chan_replay_t      *replay;

    ig_chan_state_t        state;
    ig_sig_t               state_sig;
    ig_sig_t               connected_sig;

    uint64_t               next_req_id;
    uint32_t               inflight_count;
    ig_chan_req_t         *req_head;
    ig_chan_req_t         *req_tail;

    ig_timer_t             reconnect_timer;
    uint32_t               reconnect_attempts;

    ig_str_buf_t           rx_buf;
    ig_str_buf_t           sse_data;
    bool                   rx_overflow;
    bool                   sse_overflow;

    bool                   has_chaos_override;
    ig_chaos_cfg_t         chaos_override;
    uint32_t               chaos_rng;
    uint32_t               chaos_req_count;
    ig_chan_delayed_t     *delayed_head;
    ig_chan_delayed_t     *delayed_tail;
    ig_chan_delayed_t     *chaos_pair_first;

    uint32_t               dispatch_depth;
    bool                   disposed;
    bool                   pending_destroy;
};

/* ==================== Forward Declarations ==================== */

static void ch_dispatch_frame(ig_channel_t *ch, const char *frame, size_t len, bool bypass_chaos);
static void ch_free_self(ig_channel_t *ch);

/* ==================== Context-Wide Chaos Hooks ==================== */

void ig_ctx_set_chaos(ig_ctx_t *ctx, const ig_chaos_cfg_t *cfg) {
    if (!ctx) return;
    if (cfg) ctx->chaos_cfg = *cfg;
    else memset(&ctx->chaos_cfg, 0, sizeof(ctx->chaos_cfg));
}

const ig_chaos_cfg_t *ig_ctx_get_chaos(const ig_ctx_t *ctx) {
    return ctx ? &ctx->chaos_cfg : NULL;
}

static const ig_chaos_cfg_t *ch_effective_chaos(const ig_channel_t *ch) {
    if (!ch) return NULL;
    if (ch->has_chaos_override) return &ch->chaos_override;
    if (ch->replay && ch->replay->chaos.enabled) return &ch->replay->chaos;
    if (ch->ctx && ch->ctx->chaos_cfg.enabled) return &ch->ctx->chaos_cfg;
    return NULL;
}

/* ==================== Scope-Safe Timer & State Helpers ==================== */

static ig_timer_t ch_timer_create(ig_channel_t *ch, uint64_t delay_ms, bool repeating,
                                  ig_timer_fn fn, void *ud) {
    if (!ch || !ch->ctx) return IG_TIMER_NULL;
    bool pushed = false;
    if (!ig_scope_is_null(ch->owner_scope) && ig_scope_is_alive(ch->ctx, ch->owner_scope)) {
        ig_scope_push(ch->ctx, ch->owner_scope);
        pushed = true;
    }
    ig_timer_t t = repeating ? ig_timer_every(ch->ctx, delay_ms, fn, ud)
                             : ig_timer_after(ch->ctx, delay_ms, fn, ud);
    if (pushed) ig_scope_pop(ch->ctx);
    return t;
}

static void ch_enter_dispatch(ig_channel_t *ch) {
    if (ch) ch->dispatch_depth++;
}

static void ch_leave_dispatch(ig_channel_t *ch) {
    if (!ch) return;
    if (ch->dispatch_depth > 0u) ch->dispatch_depth--;
    if (ch->dispatch_depth == 0u && ch->pending_destroy) ch_free_self(ch);
}

static void ch_set_state(ig_channel_t *ch, ig_chan_state_t next, const char *reason) {
    if (!ch) return;
    if (ch->state == next && (!reason || !reason[0])) return;
    ch->state = next;
    if (ch->ctx && !ch->disposed) {
        if (ig_sig_is_alive(ch->ctx, ch->state_sig)) {
            ig_sig_set_i32(ch->ctx, ch->state_sig, (int32_t)next);
        }
        if (ig_sig_is_alive(ch->ctx, ch->connected_sig)) {
            ig_sig_set_bool(ch->ctx, ch->connected_sig, next == IG_CHAN_CONNECTED);
        }
        if (ch->on_state) {
            ch->on_state(ch->ctx, ch, next, reason ? reason : "", ch->ud);
        }
    }
}

/* ==================== In-Flight RPC List Management ==================== */

static void ch_req_unlink(ig_channel_t *ch, ig_chan_req_t *r) {
    if (r->prev) r->prev->next = r->next;
    else ch->req_head = r->next;
    if (r->next) r->next->prev = r->prev;
    else ch->req_tail = r->prev;
    r->prev = NULL;
    r->next = NULL;
    if (ch->inflight_count > 0u) ch->inflight_count--;
}

static ig_chan_req_t *ch_req_find(ig_channel_t *ch, uint64_t req_id) {
    for (ig_chan_req_t *r = ch->req_head; r != NULL; r = r->next) {
        if (r->req_id == req_id) return r;
    }
    return NULL;
}

static void ch_cancel_all_reqs(ig_channel_t *ch, bool notify_err, const char *err_msg) {
    while (ch->req_head) {
        ig_chan_req_t *r = ch->req_head;
        ch_req_unlink(ch, r);
        if (!ig_timer_is_null(r->timer) && ch->ctx) {
            ig_timer_cancel(ch->ctx, r->timer);
            r->timer = IG_TIMER_NULL;
        }
        ig_chan_err_fn on_err = r->on_error;
        uint64_t rid = r->req_id;
        void *rud = r->ud;
        ig_mem_free(&ch->alloc, r);
        if (notify_err && on_err && !ch->disposed) {
            on_err(ch->ctx, ch, rid, err_msg ? err_msg : "Disconnected", rud);
        }
    }
}

static void ch_on_req_timeout(ig_ctx_t *ctx, void *ud) {
    ig_chan_req_t *r = (ig_chan_req_t *)ud;
    if (!r || !r->ch) return;
    ig_channel_t *ch = r->ch;
    r->timer = IG_TIMER_NULL;
    ch_req_unlink(ch, r);
    ig_chan_err_fn on_err = r->on_error;
    uint64_t rid = r->req_id;
    void *rud = r->ud;
    ig_mem_free(&ch->alloc, r);
    if (ch->disposed) return;
    ch_enter_dispatch(ch);
    if (on_err) on_err(ctx, ch, rid, "Request timed out", rud);
    ch_leave_dispatch(ch);
}

/* ==================== Chaos Delayed Delivery Queue ==================== */

static void ch_delayed_unlink(ig_channel_t *ch, ig_chan_delayed_t *d) {
    if (ch->chaos_pair_first == d) ch->chaos_pair_first = NULL;
    if (d->prev) d->prev->next = d->next;
    else ch->delayed_head = d->next;
    if (d->next) d->next->prev = d->prev;
    else ch->delayed_tail = d->prev;
    d->prev = NULL;
    d->next = NULL;
}

static void ch_cancel_all_delayed(ig_channel_t *ch) {
    while (ch->delayed_head) {
        ig_chan_delayed_t *d = ch->delayed_head;
        ch_delayed_unlink(ch, d);
        if (!ig_timer_is_null(d->timer) && ch->ctx) {
            ig_timer_cancel(ch->ctx, d->timer);
            d->timer = IG_TIMER_NULL;
        }
        ig_mem_free(&ch->alloc, d->frame);
        ig_mem_free(&ch->alloc, d);
    }
    ch->chaos_pair_first = NULL;
}

static void ch_on_delayed_fire(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    ig_chan_delayed_t *d = (ig_chan_delayed_t *)ud;
    if (!d || !d->ch) return;
    ig_channel_t *ch = d->ch;
    d->timer = IG_TIMER_NULL;
    ch_delayed_unlink(ch, d);

    char *frame = d->frame;
    size_t flen = d->len;
    bool direct = d->direct_dispatch;
    ig_alloc_t alloc = ch->alloc;
    ig_mem_free(&alloc, d);

    if (!ch->disposed && ch->state != IG_CHAN_CLOSED) {
        ch_enter_dispatch(ch);
        if (direct) ch_dispatch_frame(ch, frame, flen, true);
        else ig_channel_feed_rx(ch, frame, flen);
        ch_leave_dispatch(ch);
    }
    ig_mem_free(&alloc, frame);
}

static bool ch_schedule_delayed(ig_channel_t *ch, const char *frame, size_t len,
                                uint32_t explicit_delay_ms, bool has_explicit_delay,
                                bool direct_dispatch, bool allow_reorder) {
    if (!ch || !ch->ctx || ch->disposed) return false;
    const ig_chaos_cfg_t *cfg = ch_effective_chaos(ch);
    uint64_t now = ch->ctx->now_ms;
    uint32_t delay_ms = 0u;

    if (has_explicit_delay) {
        delay_ms = explicit_delay_ms;
    } else if (cfg && cfg->enabled) {
        if (ch->chaos_rng == 0u) ch->chaos_rng = cfg->seed ? cfg->seed : 0x9E3779B9u;
        uint32_t lo = cfg->latency_min_ms;
        uint32_t hi = (cfg->latency_max_ms >= lo) ? cfg->latency_max_ms : lo;
        delay_ms = lo;
        if (hi > lo) delay_ms += ch_xorshift32(&ch->chaos_rng) % (hi - lo + 1u);
        if (cfg->jitter_ms > 0u) delay_ms += ch_xorshift32(&ch->chaos_rng) % (cfg->jitter_ms + 1u);
    }

    ig_chan_delayed_t *item = (ig_chan_delayed_t *)ig_mem_calloc(&ch->alloc, 1u, sizeof(*item));
    if (!item) return false;
    item->frame = (char *)ig_mem_realloc(&ch->alloc, NULL, len + 1u);
    if (!item->frame) {
        ig_mem_free(&ch->alloc, item);
        return false;
    }
    if (len > 0u) memcpy(item->frame, frame, len);
    item->frame[len] = '\0';
    item->len = len;
    item->ch = ch;
    item->direct_dispatch = direct_dispatch;
    item->fire_at_ms = now + (uint64_t)delay_ms;

    if (allow_reorder && cfg && cfg->enabled && cfg->reorder_pairs) {
        if (!ch->chaos_pair_first) {
            ch->chaos_pair_first = item;
        } else {
            ig_chan_delayed_t *first = ch->chaos_pair_first;
            ch->chaos_pair_first = NULL;
            if (item->fire_at_ms >= first->fire_at_ms) {
                uint64_t lo_ts = now + (uint64_t)cfg->latency_min_ms;
                uint64_t new_t2 = (first->fire_at_ms >= lo_ts + 10u) ? (first->fire_at_ms - 10u) : lo_ts;
                uint64_t new_t1 = (first->fire_at_ms > new_t2) ? first->fire_at_ms : (new_t2 + 10u);
                if (new_t1 != first->fire_at_ms) {
                    if (!ig_timer_is_null(first->timer)) ig_timer_cancel(ch->ctx, first->timer);
                    first->fire_at_ms = new_t1;
                    uint64_t d1 = (new_t1 > now) ? (new_t1 - now) : 1u;
                    first->timer = ch_timer_create(ch, d1, false, ch_on_delayed_fire, first);
                }
                item->fire_at_ms = new_t2;
                delay_ms = (new_t2 > now) ? (uint32_t)(new_t2 - now) : 0u;
            }
        }
    }

    item->prev = ch->delayed_tail;
    if (ch->delayed_tail) ch->delayed_tail->next = item;
    else ch->delayed_head = item;
    ch->delayed_tail = item;

    item->timer = ch_timer_create(ch, (uint64_t)delay_ms, false, ch_on_delayed_fire, item);
    if (ig_timer_is_null(item->timer)) {
        ch_delayed_unlink(ch, item);
        ig_mem_free(&ch->alloc, item->frame);
        ig_mem_free(&ch->alloc, item);
        return false;
    }
    return true;
}

/* ==================== Frame Dispatch & RPC Correlation ==================== */

static bool ch_extract_reply_error(const char *frame, size_t len, ig_str_buf_t *out_err) {
    size_t vs = 0u, ve = 0u;
    bool is_err = false;
    ig_str_buf_clear(out_err);

    if (ch_json_find_top(frame, len, "ok", &vs, &ve) &&
        (ve - vs) == 5u && memcmp(frame + vs, "false", 5u) == 0) {
        is_err = true;
    }
    if (ch_json_find_top(frame, len, "error", &vs, &ve)) {
        size_t elen = ve - vs;
        bool is_null  = (elen == 4u && memcmp(frame + vs, "null", 4u) == 0);
        bool is_false = (elen == 5u && memcmp(frame + vs, "false", 5u) == 0);
        bool is_empty = (elen == 2u && memcmp(frame + vs, "\"\"", 2u) == 0);
        if (!is_null && !is_false && !is_empty) {
            is_err = true;
            if (frame[vs] == '"') {
                ch_json_unescape(frame + vs, elen, out_err);
            } else if (frame[vs] == '{') {
                size_t ms = 0u, me = 0u;
                if (ch_json_find_top(frame + vs, elen, "message", &ms, &me) &&
                    frame[vs + ms] == '"') {
                    ch_json_unescape(frame + vs + ms, me - ms, out_err);
                } else {
                    ig_str_buf_set(out_err, frame + vs, elen);
                }
            } else {
                ig_str_buf_set(out_err, frame + vs, elen);
            }
        }
    }
    if (is_err && out_err->len == 0u) {
        if (ch_json_find_top(frame, len, "message", &vs, &ve) && frame[vs] == '"') {
            ch_json_unescape(frame + vs, ve - vs, out_err);
        }
        if (out_err->len == 0u) ig_str_buf_set_cstr(out_err, "Request failed");
    }
    return is_err;
}

static void ch_dispatch_frame(ig_channel_t *ch, const char *frame, size_t len, bool bypass_chaos) {
    if (!ch || ch->disposed) return;

    if (ch->framing == IG_CHAN_NDJSON) {
        size_t id_s = 0u, id_e = 0u;
        uint64_t req_id = 0u;
        if (ch_json_find_top(frame, len, "id", &id_s, &id_e) &&
            ch_parse_u64(frame + id_s, id_e - id_s, &req_id) && req_id > 0u) {
            ig_chan_req_t *r = ch_req_find(ch, req_id);
            if (r) {
                const ig_chaos_cfg_t *cfg = ch_effective_chaos(ch);
                if (!bypass_chaos && !ch->replay && cfg && cfg->enabled) {
                    uint32_t seq = ++ch->chaos_req_count;
                    if (cfg->fail_every_n > 0u && (seq % cfg->fail_every_n) == 0u) {
                        ig_str_buf_t eb;
                        ig_str_buf_init(&eb, ch->alloc);
                        ig_str_buf_append_cstr(&eb, "{\"id\":");
                        ch_append_u64(&eb, req_id);
                        ig_str_buf_append_cstr(&eb, ",\"ok\":false,\"error\":\"Chaos injected failure\"}");
                        ch_schedule_delayed(ch, ig_str_buf_cstr(&eb), eb.len, 0u, false, true, true);
                        ig_str_buf_free(&eb);
                    } else {
                        ch_schedule_delayed(ch, frame, len, 0u, false, true, true);
                    }
                    return;
                }

                ch_req_unlink(ch, r);
                if (!ig_timer_is_null(r->timer) && ch->ctx) {
                    ig_timer_cancel(ch->ctx, r->timer);
                    r->timer = IG_TIMER_NULL;
                }
                ig_chan_reply_fn on_reply = r->on_reply;
                ig_chan_err_fn   on_err   = r->on_error;
                void            *rud      = r->ud;
                ig_mem_free(&ch->alloc, r);

                ig_str_buf_t err_buf;
                ig_str_buf_init(&err_buf, ch->alloc);
                bool is_err = ch_extract_reply_error(frame, len, &err_buf);
                if (is_err) {
                    if (on_err) on_err(ch->ctx, ch, req_id, ig_str_buf_cstr(&err_buf), rud);
                } else {
                    if (on_reply) on_reply(ch->ctx, ch, req_id, frame, len, rud);
                }
                ig_str_buf_free(&err_buf);
                return;
            }
            size_t es = 0u, ee = 0u;
            if (!ch_json_find_top(frame, len, "event", &es, &ee)) return;
        }
    }

    if (ch->on_event && !ch->disposed) {
        ch->on_event(ch->ctx, ch, frame, len, ch->ud);
    }
}

static void ch_handle_sse_line(ig_channel_t *ch, const char *line, size_t len) {
    if (len == 0u) {
        if (ch->sse_overflow) {
            ch->sse_overflow = false;
            ig_str_buf_clear(&ch->sse_data);
            return;
        }
        if (ch->sse_data.data && ch->sse_data.len > 0u) {
            size_t dlen = ch->sse_data.len;
            char *copy = (char *)ig_mem_realloc(&ch->alloc, NULL, dlen + 1u);
            if (copy) {
                memcpy(copy, ch->sse_data.data, dlen);
                copy[dlen] = '\0';
                ig_str_buf_clear(&ch->sse_data);
                ig_alloc_t alloc = ch->alloc;
                ch_dispatch_frame(ch, copy, dlen, false);
                ig_mem_free(&alloc, copy);
            } else {
                ig_str_buf_clear(&ch->sse_data);
            }
        }
        return;
    }
    if (ch->sse_overflow || line[0] == ':') return;
    if (len >= 5u && memcmp(line, "data:", 5u) == 0) {
        const char *p = line + 5u;
        size_t plen = len - 5u;
        if (plen > 0u && p[0] == ' ') { p++; plen--; }
        size_t sep = (ch->sse_data.len > 0u) ? 1u : 0u;
        if (ch->sse_data.len + sep + plen > (size_t)ch->max_frame_bytes) {
            ch->sse_overflow = true;
            ig_str_buf_clear(&ch->sse_data);
            return;
        }
        if (sep > 0u) ig_str_buf_append(&ch->sse_data, "\n", 1u);
        ig_str_buf_append(&ch->sse_data, p, plen);
    }
}

static void ch_dispatch_buffered_line(ig_channel_t *ch, const char *data, size_t len, bool is_sse) {
    char stack_buf[512];
    char *copy = stack_buf;
    if (len >= sizeof(stack_buf)) {
        copy = (char *)ig_mem_realloc(&ch->alloc, NULL, len + 1u);
        if (!copy) return;
    }
    if (len > 0u) memcpy(copy, data, len);
    copy[len] = '\0';

    ig_alloc_t alloc = ch->alloc;
    if (is_sse) ch_handle_sse_line(ch, copy, len);
    else ch_dispatch_frame(ch, copy, len, false);
    if (copy != stack_buf) ig_mem_free(&alloc, copy);
}

void ig_channel_feed_rx(ig_channel_t *ch, const char *bytes, size_t len) {
    if (!ch || ch->disposed || !bytes || len == 0u) return;
    ch_enter_dispatch(ch);

    if (ch->framing == IG_CHAN_RAW_CHUNKS) {
        ch_dispatch_buffered_line(ch, bytes, len, false);
        ch_leave_dispatch(ch);
        return;
    }

    size_t pos = 0u;
    while (pos < len && !ch->disposed) {
        const char *nl = (const char *)memchr(bytes + pos, '\n', len - pos);
        if (!nl) {
            size_t rem = len - pos;
            if (!ch->rx_overflow) {
                if (ch->rx_buf.len + rem > (size_t)ch->max_frame_bytes) {
                    ch->rx_overflow = true;
                    ig_str_buf_clear(&ch->rx_buf);
                    if (ch->framing == IG_CHAN_SSE) {
                        ch->sse_overflow = true;
                        ig_str_buf_clear(&ch->sse_data);
                    }
                } else {
                    ig_str_buf_append(&ch->rx_buf, bytes + pos, rem);
                }
            }
            break;
        }

        size_t seg_len = (size_t)(nl - (bytes + pos));
        if (ch->rx_overflow) {
            ch->rx_overflow = false;
            ig_str_buf_clear(&ch->rx_buf);
            pos += seg_len + 1u;
            continue;
        }
        if (ch->rx_buf.len + seg_len > (size_t)ch->max_frame_bytes) {
            ig_str_buf_clear(&ch->rx_buf);
            if (ch->framing == IG_CHAN_SSE) {
                ch->sse_overflow = true;
                ig_str_buf_clear(&ch->sse_data);
            }
            pos += seg_len + 1u;
            continue;
        }
        if (seg_len > 0u) ig_str_buf_append(&ch->rx_buf, bytes + pos, seg_len);
        pos += seg_len + 1u;

        size_t line_len = ch->rx_buf.len;
        if (line_len > 0u && ch->rx_buf.data[line_len - 1u] == '\r') {
            line_len--;
            ch->rx_buf.data[line_len] = '\0';
            ch->rx_buf.len = line_len;
        }

        if (ch->framing == IG_CHAN_SSE) {
            const char *src = ch->rx_buf.data ? ch->rx_buf.data : "";
            char stack_tmp[512];
            char *lcopy = (line_len < sizeof(stack_tmp)) ? stack_tmp
                        : (char *)ig_mem_realloc(&ch->alloc, NULL, line_len + 1u);
            if (lcopy) {
                if (line_len > 0u) memcpy(lcopy, src, line_len);
                lcopy[line_len] = '\0';
                ig_str_buf_clear(&ch->rx_buf);
                ig_alloc_t alloc = ch->alloc;
                ch_handle_sse_line(ch, lcopy, line_len);
                if (lcopy != stack_tmp) ig_mem_free(&alloc, lcopy);
            } else {
                ig_str_buf_clear(&ch->rx_buf);
            }
        } else if (line_len > 0u) {
            char stack_tmp[512];
            char *lcopy = (line_len < sizeof(stack_tmp)) ? stack_tmp
                        : (char *)ig_mem_realloc(&ch->alloc, NULL, line_len + 1u);
            if (lcopy) {
                memcpy(lcopy, ch->rx_buf.data, line_len);
                lcopy[line_len] = '\0';
                ig_str_buf_clear(&ch->rx_buf);
                ig_alloc_t alloc = ch->alloc;
                ch_dispatch_frame(ch, lcopy, line_len, false);
                if (lcopy != stack_tmp) ig_mem_free(&alloc, lcopy);
            } else {
                ig_str_buf_clear(&ch->rx_buf);
            }
        } else {
            ig_str_buf_clear(&ch->rx_buf);
        }
    }

    ch_leave_dispatch(ch);
}

/* ==================== Connection Lifecycle & Reconnect Backoff ==================== */

static void ch_on_reconnect_timer(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    ig_channel_t *ch = (ig_channel_t *)ud;
    if (!ch) return;
    ch->reconnect_timer = IG_TIMER_NULL;
    if (ch->disposed || ch->state == IG_CHAN_CLOSED) return;
    ch_enter_dispatch(ch);
    ig_channel_connect(ch);
    ch_leave_dispatch(ch);
}

static void ch_schedule_reconnect(ig_channel_t *ch, const char *reason) {
    if (!ch || ch->disposed || ch->state == IG_CHAN_CLOSED) return;
    if (ch->no_auto_reconnect || !ch->has_transport || !ch->tp.connect) {
        ch_set_state(ch, IG_CHAN_DISCONNECTED, reason);
        return;
    }
    uint32_t shift = ch->reconnect_attempts < 16u ? ch->reconnect_attempts : 16u;
    uint64_t delay = (uint64_t)ch->reconnect_min_ms << shift;
    if (delay > (uint64_t)ch->reconnect_max_ms) delay = (uint64_t)ch->reconnect_max_ms;
    if (delay < (uint64_t)ch->reconnect_min_ms) delay = (uint64_t)ch->reconnect_min_ms;
    ch->reconnect_attempts++;
    ch_set_state(ch, IG_CHAN_RECONNECTING, reason);
    if (!ig_timer_is_null(ch->reconnect_timer) && ch->ctx) {
        ig_timer_cancel(ch->ctx, ch->reconnect_timer);
    }
    ch->reconnect_timer = ch_timer_create(ch, delay, false, ch_on_reconnect_timer, ch);
}

void ig_channel_notify_open(ig_channel_t *ch) {
    if (!ch || ch->disposed || ch->state == IG_CHAN_CLOSED) return;
    ch->reconnect_attempts = 0u;
    if (!ig_timer_is_null(ch->reconnect_timer) && ch->ctx) {
        ig_timer_cancel(ch->ctx, ch->reconnect_timer);
        ch->reconnect_timer = IG_TIMER_NULL;
    }
    ch_enter_dispatch(ch);
    ch_set_state(ch, IG_CHAN_CONNECTED, "");
    ch_leave_dispatch(ch);
}

void ig_channel_notify_disconnect(ig_channel_t *ch, const char *err_msg) {
    if (!ch || ch->disposed || ch->state == IG_CHAN_CLOSED) return;
    const char *reason = (err_msg && err_msg[0]) ? err_msg : "Disconnected";
    ch_enter_dispatch(ch);
    ig_str_buf_clear(&ch->rx_buf);
    ig_str_buf_clear(&ch->sse_data);
    ch->rx_overflow  = false;
    ch->sse_overflow = false;
    ch_cancel_all_delayed(ch);
    ch_schedule_reconnect(ch, reason);
    if (!ch->disposed) {
        ch_cancel_all_reqs(ch, true, reason);
    }
    ch_leave_dispatch(ch);
}

/* ==================== Lifecycle: Create, Transport, Connect, Close, Destroy ==================== */

static void ch_teardown_transport(ig_channel_t *ch) {
    if (!ch || !ch->has_transport) return;
    ig_channel_transport_t tp = ch->tp;
    memset(&ch->tp, 0, sizeof(ch->tp));
    ch->has_transport = false;
    ch->replay = NULL;
    if (tp.close) tp.close(ch, tp.tp_ud);
    if (tp.destroy) tp.destroy(tp.tp_ud);
}

static void ch_close_internal(ig_channel_t *ch, bool permanent) {
    if (!ch) return;
    if (permanent) ch->state = IG_CHAN_CLOSED;
    if (!ig_timer_is_null(ch->reconnect_timer) && ch->ctx) {
        ig_timer_cancel(ch->ctx, ch->reconnect_timer);
        ch->reconnect_timer = IG_TIMER_NULL;
    }
    ch_cancel_all_delayed(ch);
    ch_cancel_all_reqs(ch, false, NULL);
    ig_str_buf_clear(&ch->rx_buf);
    ig_str_buf_clear(&ch->sse_data);
    ch->rx_overflow  = false;
    ch->sse_overflow = false;
    if (ch->has_transport && ch->tp.close) ch->tp.close(ch, ch->tp.tp_ud);
    if (permanent && !ch->disposed) ch_set_state(ch, IG_CHAN_CLOSED, "Closed");
}

static void ch_free_self(ig_channel_t *ch) {
    if (!ch) return;
    ig_alloc_t alloc = ch->alloc;
    ig_str_buf_free(&ch->rx_buf);
    ig_str_buf_free(&ch->sse_data);
    ig_mem_free(&alloc, ch);
}

static void ch_destroy_now(ig_channel_t *ch) {
    if (!ch || ch->disposed) return;
    ch->disposed = true;
    if (ch->guard) {
        ch->guard->ch = NULL;
        ch->guard = NULL;
    }
    ch_close_internal(ch, true);
    ch_teardown_transport(ch);
    if (ch->dispatch_depth > 0u) ch->pending_destroy = true;
    else ch_free_self(ch);
}

static void ch_scope_cleanup(void *ud) {
    ig_chan_guard_t *g = (ig_chan_guard_t *)ud;
    if (!g) return;
    ig_channel_t *ch = g->ch;
    ig_alloc_t alloc = g->alloc;
    if (ch) ch->guard = NULL;
    ig_mem_free(&alloc, g);
    if (ch) ch_destroy_now(ch);
}

ig_channel_t *ig_channel_create(ig_ctx_t *ctx, const ig_channel_desc_t *desc) {
    if (!ctx) return NULL;
    ig_channel_t *ch = (ig_channel_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(*ch));
    if (!ch) return NULL;

    ch->alloc              = ctx->alloc;
    ch->ctx                = ctx;
    ch->owner_scope        = ig_scope_current(ctx);
    ch->framing            = desc ? desc->framing : IG_CHAN_NDJSON;
    ch->max_frame_bytes    = (desc && desc->max_frame_bytes > 0u)
                             ? desc->max_frame_bytes : IG_CHAN_DEFAULT_MAX_FRAME_BYTES;
    ch->default_timeout_ms = (desc && desc->default_timeout_ms > 0u)
                             ? desc->default_timeout_ms : IG_CHAN_DEFAULT_TIMEOUT_MS;
    ch->reconnect_min_ms   = (desc && desc->reconnect_min_ms > 0u)
                             ? desc->reconnect_min_ms : IG_CHAN_DEFAULT_RECONNECT_MIN;
    ch->reconnect_max_ms   = (desc && desc->reconnect_max_ms > 0u)
                             ? desc->reconnect_max_ms : IG_CHAN_DEFAULT_RECONNECT_MAX;
    if (ch->reconnect_max_ms < ch->reconnect_min_ms) ch->reconnect_max_ms = ch->reconnect_min_ms;
    ch->no_auto_reconnect  = desc ? desc->no_auto_reconnect : false;
    ch->on_event           = desc ? desc->on_event : NULL;
    ch->on_state           = desc ? desc->on_state : NULL;
    ch->ud                 = desc ? desc->ud : NULL;
    ch->state              = IG_CHAN_DISCONNECTED;
    ch->state_sig          = ig_sig_i32(ctx, (int32_t)IG_CHAN_DISCONNECTED);
    ch->connected_sig      = ig_sig_bool(ctx, false);

    ig_str_buf_init(&ch->rx_buf, ch->alloc);
    ig_str_buf_init(&ch->sse_data, ch->alloc);

    if (!ig_scope_is_null(ch->owner_scope)) {
        ig_chan_guard_t *g = (ig_chan_guard_t *)ig_mem_calloc(&ch->alloc, 1u, sizeof(*g));
        if (g) {
            g->ch = ch;
            g->alloc = ch->alloc;
            ch->guard = g;
            ig_on_cleanup(ctx, ch_scope_cleanup, g);
        }
    }
    return ch;
}

void ig_channel_destroy(ig_channel_t *ch) {
    ch_destroy_now(ch);
}

bool ig_channel_set_transport(ig_channel_t *ch, const ig_channel_transport_t *tp) {
    if (!ch || ch->disposed) return false;
    ch_cancel_all_delayed(ch);
    ch_cancel_all_reqs(ch, false, NULL);
    if (!ig_timer_is_null(ch->reconnect_timer) && ch->ctx) {
        ig_timer_cancel(ch->ctx, ch->reconnect_timer);
        ch->reconnect_timer = IG_TIMER_NULL;
    }
    ch_teardown_transport(ch);
    if (tp) {
        ch->tp = *tp;
        ch->has_transport = true;
    }
    ch->reconnect_attempts = 0u;
    if (ch->state != IG_CHAN_DISCONNECTED) ch_set_state(ch, IG_CHAN_DISCONNECTED, "");
    return true;
}

bool ig_channel_connect(ig_channel_t *ch) {
    if (!ch || ch->disposed || !ch->has_transport || !ch->tp.connect) return false;
    if (ch->state == IG_CHAN_CLOSED) ch->state = IG_CHAN_DISCONNECTED;
    if (!ig_timer_is_null(ch->reconnect_timer) && ch->ctx) {
        ig_timer_cancel(ch->ctx, ch->reconnect_timer);
        ch->reconnect_timer = IG_TIMER_NULL;
    }
    ch_enter_dispatch(ch);
    ch_set_state(ch, IG_CHAN_CONNECTING, "");
    bool ok = ch->tp.connect(ch, ch->tp.tp_ud);
    if (!ok && !ch->disposed && ch->state == IG_CHAN_CONNECTING) {
        ch_schedule_reconnect(ch, "Connect failed");
    }
    ch_leave_dispatch(ch);
    return ok;
}

void ig_channel_close(ig_channel_t *ch) {
    if (!ch || ch->disposed) return;
    ch_enter_dispatch(ch);
    ch_close_internal(ch, true);
    ch_leave_dispatch(ch);
}

void ig_channel_enable_chaos(ig_channel_t *ch, const ig_chaos_cfg_t *cfg) {
    if (!ch) return;
    if (cfg && cfg->enabled) {
        ch->chaos_override = *cfg;
        ch->has_chaos_override = true;
        ch->chaos_rng = cfg->seed ? cfg->seed : 0x9E3779B9u;
        ch->chaos_req_count = 0u;
    } else {
        ch->has_chaos_override = false;
        memset(&ch->chaos_override, 0, sizeof(ch->chaos_override));
    }
}

/* ==================== Outbound Send & Correlated RPC ==================== */

bool ig_channel_send(ig_channel_t *ch, const char *payload, size_t len) {
    if (!ch || ch->disposed || !ch->has_transport || !ch->tp.send_raw || !payload || len == 0u) {
        return false;
    }
    if (ch->framing == IG_CHAN_NDJSON && payload[len - 1u] != '\n') {
        ig_str_buf_t tmp;
        ig_str_buf_init(&tmp, ch->alloc);
        if (!ig_str_buf_reserve(&tmp, len + 2u) ||
            !ig_str_buf_append(&tmp, payload, len) ||
            !ig_str_buf_append(&tmp, "\n", 1u)) {
            ig_str_buf_free(&tmp);
            return false;
        }
        bool ok = ch->tp.send_raw(ch, ig_str_buf_cstr(&tmp), tmp.len, ch->tp.tp_ud);
        ig_str_buf_free(&tmp);
        return ok;
    }
    return ch->tp.send_raw(ch, payload, len, ch->tp.tp_ud);
}

uint64_t ig_channel_next_req_id(ig_channel_t *ch) {
    if (!ch) return 0u;
    return ++ch->next_req_id;
}

uint64_t ig_channel_request_raw(ig_channel_t *ch, uint64_t req_id,
                                const char *json_line, size_t len, uint32_t timeout_ms,
                                ig_chan_reply_fn on_reply, ig_chan_err_fn on_error, void *ud) {
    if (!ch || ch->disposed || !json_line || len == 0u || !ch->has_transport || !ch->tp.send_raw) {
        return 0u;
    }
    if (req_id == 0u) req_id = ig_channel_next_req_id(ch);
    else if (req_id > ch->next_req_id) ch->next_req_id = req_id;

    ig_chan_req_t *r = (ig_chan_req_t *)ig_mem_calloc(&ch->alloc, 1u, sizeof(*r));
    if (!r) return 0u;
    r->ch       = ch;
    r->req_id   = req_id;
    r->on_reply = on_reply;
    r->on_error = on_error;
    r->ud       = ud;

    r->prev = ch->req_tail;
    if (ch->req_tail) ch->req_tail->next = r;
    else ch->req_head = r;
    ch->req_tail = r;
    ch->inflight_count++;

    uint32_t eff_to = (timeout_ms > 0u) ? timeout_ms : ch->default_timeout_ms;
    if (eff_to > 0u) {
        r->timer = ch_timer_create(ch, (uint64_t)eff_to, false, ch_on_req_timeout, r);
    }

    ch_enter_dispatch(ch);
    bool sent = ig_channel_send(ch, json_line, len);
    if (!sent) {
        if (!ch->disposed && ch_req_find(ch, req_id) == r) {
            ch_req_unlink(ch, r);
            if (!ig_timer_is_null(r->timer) && ch->ctx) ig_timer_cancel(ch->ctx, r->timer);
            ig_mem_free(&ch->alloc, r);
        }
        ch_leave_dispatch(ch);
        return 0u;
    }
    ch_leave_dispatch(ch);
    return req_id;
}

uint64_t ig_channel_request(ig_channel_t *ch, const char *op_or_method,
                            const char *params_json, uint32_t timeout_ms,
                            ig_chan_reply_fn on_reply, ig_chan_err_fn on_error, void *ud) {
    if (!ch || !op_or_method || !op_or_method[0]) return 0u;
    uint64_t req_id = ig_channel_next_req_id(ch);

    ig_str_buf_t line;
    ig_str_buf_init(&line, ch->alloc);
    bool ok = ig_str_buf_append_cstr(&line, "{\"id\":") &&
              ch_append_u64(&line, req_id) &&
              ig_str_buf_append_cstr(&line, ",\"op\":") &&
              ch_json_append_escaped(&line, op_or_method, strlen(op_or_method));
    if (ok && params_json && params_json[0]) {
        ok = ig_str_buf_append_cstr(&line, ",\"params\":") &&
             ig_str_buf_append_cstr(&line, params_json);
    }
    if (ok) ok = ig_str_buf_append_cstr(&line, "}\n");
    if (!ok) {
        ig_str_buf_free(&line);
        return 0u;
    }

    uint64_t out = ig_channel_request_raw(ch, req_id, ig_str_buf_cstr(&line), line.len,
                                          timeout_ms, on_reply, on_error, ud);
    ig_str_buf_free(&line);
    return out;
}

bool ig_channel_cancel_request(ig_channel_t *ch, uint64_t req_id) {
    if (!ch || req_id == 0u) return false;
    ig_chan_req_t *r = ch_req_find(ch, req_id);
    if (!r) return false;
    ch_req_unlink(ch, r);
    if (!ig_timer_is_null(r->timer) && ch->ctx) ig_timer_cancel(ch->ctx, r->timer);
    ig_mem_free(&ch->alloc, r);
    return true;
}

/* ==================== Reactive State & Introspection ==================== */

ig_sig_t        ig_channel_state_sig(const ig_channel_t *ch)          { return ch ? ch->state_sig : IG_SIG_NULL; }
ig_sig_t        ig_channel_connected_sig(const ig_channel_t *ch)      { return ch ? ch->connected_sig : IG_SIG_NULL; }
ig_chan_state_t ig_channel_state(const ig_channel_t *ch)              { return ch ? ch->state : IG_CHAN_CLOSED; }
bool            ig_channel_is_connected(const ig_channel_t *ch)       { return ch && ch->state == IG_CHAN_CONNECTED; }
uint32_t        ig_channel_inflight_count(const ig_channel_t *ch)     { return ch ? ch->inflight_count : 0u; }
uint32_t        ig_channel_reconnect_attempts(const ig_channel_t *ch) { return ch ? ch->reconnect_attempts : 0u; }
ig_ctx_t       *ig_channel_ctx(const ig_channel_t *ch)                { return ch ? ch->ctx : NULL; }
void           *ig_channel_transport_ud(const ig_channel_t *ch)       { return (ch && ch->has_transport) ? ch->tp.tp_ud : NULL; }
uint32_t        ig_channel_transport_tag(const ig_channel_t *ch)      { return (ch && ch->has_transport) ? ch->tp.transport_tag : 0u; }

#include "ig_channel_replay.h"
