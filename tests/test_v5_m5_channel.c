#include "ig_internal.h"
#include "igni/backends/ig_channel_posix.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int g_tests_passed = 0;

#define TEST_ASSERT(cond) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            exit(1); \
        } \
    } while (0)

/* ==================== 1. Hot-Slab Size Invariant ==================== */

static void test_hot_slab_sizes(void) {
    TEST_ASSERT(sizeof(ig_layout_hot_t) == 64u);
    TEST_ASSERT(sizeof(ig_style_hot_t) == 40u);
    g_tests_passed++;
}

/* ==================== 2. POSIX socketpair Duplex + Out-of-Order RPC ==================== */

typedef struct {
    int      events;
    char     last_event[256];
    int      replies;
    uint64_t reply_order[8];
    char     reply_bodies[8][256];
    int      errors;
    uint64_t err_ids[8];
    char     err_msgs[8][128];
    int      state_changes;
    ig_chan_state_t last_state;
} rec_t;

static void rec_on_event(ig_ctx_t *ctx, ig_channel_t *ch, const char *frame, size_t len, void *ud) {
    (void)ctx; (void)ch;
    rec_t *r = (rec_t *)ud;
    r->events++;
    size_t cp = len < sizeof(r->last_event) - 1u ? len : sizeof(r->last_event) - 1u;
    memcpy(r->last_event, frame, cp);
    r->last_event[cp] = '\0';
}

static void rec_on_state(ig_ctx_t *ctx, ig_channel_t *ch, ig_chan_state_t st, const char *reason, void *ud) {
    (void)ctx; (void)ch; (void)reason;
    rec_t *r = (rec_t *)ud;
    r->state_changes++;
    r->last_state = st;
}

static void rec_on_reply(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                         const char *frame, size_t len, void *ud) {
    (void)ctx; (void)ch;
    rec_t *r = (rec_t *)ud;
    int idx = r->replies++;
    if (idx < 8) {
        r->reply_order[idx] = req_id;
        size_t cp = len < sizeof(r->reply_bodies[idx]) - 1u ? len : sizeof(r->reply_bodies[idx]) - 1u;
        memcpy(r->reply_bodies[idx], frame, cp);
        r->reply_bodies[idx][cp] = '\0';
    }
}

static void rec_on_err(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                       const char *err_msg, void *ud) {
    (void)ctx; (void)ch;
    rec_t *r = (rec_t *)ud;
    int idx = r->errors++;
    if (idx < 8) {
        r->err_ids[idx] = req_id;
        size_t n = err_msg ? strlen(err_msg) : 0u;
        if (n >= sizeof(r->err_msgs[idx])) n = sizeof(r->err_msgs[idx]) - 1u;
        if (n > 0u) memcpy(r->err_msgs[idx], err_msg, n);
        r->err_msgs[idx][n] = '\0';
    }
}

static void test_posix_socketpair_duplex(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    TEST_ASSERT(ctx != NULL);

    int sv[2] = { -1, -1 };
    TEST_ASSERT(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);

    rec_t rec;
    memset(&rec, 0, sizeof(rec));
    ig_channel_desc_t d;
    memset(&d, 0, sizeof(d));
    d.framing           = IG_CHAN_NDJSON;
    d.no_auto_reconnect = true;
    d.on_event          = rec_on_event;
    d.on_state          = rec_on_state;
    d.ud                = &rec;

    ig_channel_t *ch = ig_channel_create(ctx, &d);
    TEST_ASSERT(ch != NULL);
    TEST_ASSERT(ig_channel_posix_attach_fd(ch, sv[0], true));
    TEST_ASSERT(ig_channel_posix_fd(ch) == sv[0]);
    TEST_ASSERT(ig_channel_connect(ch));
    TEST_ASSERT(ig_channel_is_connected(ch));
    TEST_ASSERT(ig_sig_get_bool(ctx, ig_channel_connected_sig(ch)) == true);
    TEST_ASSERT(ig_sig_get_i32(ctx, ig_channel_state_sig(ch)) == (int32_t)IG_CHAN_CONNECTED);

    uint64_t id1 = ig_channel_request(ch, "browse", "{\"q\":\"ambient\"}", 3000u,
                                      rec_on_reply, rec_on_err, &rec);
    const char *raw2 = "{\"id\":2,\"op\":\"queue_add\",\"track\":\"t99\"}";
    uint64_t id2 = ig_channel_request_raw(ch, 2u, raw2, strlen(raw2), 3000u,
                                          rec_on_reply, rec_on_err, &rec);
    uint64_t id3 = ig_channel_request(ch, "fail_rpc", NULL, 3000u,
                                      rec_on_reply, rec_on_err, &rec);
    TEST_ASSERT(id1 == 1u && id2 == 2u && id3 == 3u);
    TEST_ASSERT(ig_channel_inflight_count(ch) == 3u);

    /* Read outbound frames on peer end of socketpair */
    char peer_rx[1024];
    ssize_t got = read(sv[1], peer_rx, sizeof(peer_rx) - 1u);
    TEST_ASSERT(got > 0);
    peer_rx[got] = '\0';
    TEST_ASSERT(strstr(peer_rx, "\"op\":\"browse\"") != NULL);
    TEST_ASSERT(strstr(peer_rx, "\"op\":\"queue_add\"") != NULL);
    TEST_ASSERT(strstr(peer_rx, "\"op\":\"fail_rpc\"") != NULL);

    /* Peer replies OUT-OF-ORDER (id2, then broadcast with nested "id":1, then id1, then id3 error) */
    const char *wire =
        "{\"id\":2,\"ok\":true,\"pos\":4}\n"
        "{\"event\":\"track\",\"track\":{\"id\":1,\"title\":\"Nested\"}}\n"
        "{\"id\":1,\"ok\":true,\"items\":[\"a\",\"b\"]}\n"
        "{\"id\":3,\"error\":{\"code\":-32000,\"message\":\"Rate limited\"}}\n";
    ssize_t w = write(sv[1], wire, strlen(wire));
    TEST_ASSERT(w == (ssize_t)strlen(wire));

    TEST_ASSERT((ig_channel_posix_poll_events(ch) & POLLIN) != 0);
    TEST_ASSERT(ig_channel_posix_pump(ch));
    TEST_ASSERT(ig_channel_inflight_count(ch) == 0u);
    TEST_ASSERT(rec.replies == 2);
    TEST_ASSERT(rec.reply_order[0] == 2u);
    TEST_ASSERT(rec.reply_order[1] == 1u);
    TEST_ASSERT(strstr(rec.reply_bodies[1], "\"items\":[\"a\",\"b\"]") != NULL);
    TEST_ASSERT(rec.events == 1);
    TEST_ASSERT(strstr(rec.last_event, "\"Nested\"") != NULL);
    TEST_ASSERT(rec.errors == 1);
    TEST_ASSERT(rec.err_ids[0] == 3u);
    TEST_ASSERT(strcmp(rec.err_msgs[0], "Rate limited") == 0);

    /* Close peer and verify disconnect transition */
    close(sv[1]);
    TEST_ASSERT(ig_channel_posix_pump(ch));
    TEST_ASSERT(!ig_channel_is_connected(ch));
    TEST_ASSERT(ig_sig_get_bool(ctx, ig_channel_connected_sig(ch)) == false);

    ig_channel_destroy(ch);
    ig_ctx_destroy(ctx);
    g_tests_passed++;
}

/* ==================== 3. 1-Byte Fragmentation, Coalescing, SSE & Re-Entrant Destroy ==================== */

typedef struct {
    int count;
    int destroy_on_count;
} reent_t;

static void reent_on_event(ig_ctx_t *ctx, ig_channel_t *ch, const char *frame, size_t len, void *ud) {
    (void)ctx; (void)frame; (void)len;
    reent_t *rt = (reent_t *)ud;
    rt->count++;
    if (rt->count == rt->destroy_on_count) {
        ig_channel_destroy(ch);
    }
}

static void test_fragmentation_sse_and_reentrancy(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    rec_t rec;
    memset(&rec, 0, sizeof(rec));

    ig_channel_desc_t d;
    memset(&d, 0, sizeof(d));
    d.framing         = IG_CHAN_NDJSON;
    d.max_frame_bytes = 64u;
    d.on_event        = rec_on_event;
    d.ud              = &rec;

    ig_channel_t *ch = ig_channel_create(ctx, &d);
    /* 1-byte-at-a-time with CRLF */
    const char *frag = "{\"event\":\"one\"}\r\n{\"event\":\"two\"}\n";
    for (size_t i = 0u; i < strlen(frag); i++) {
        ig_channel_feed_rx(ch, frag + i, 1u);
    }
    TEST_ASSERT(rec.events == 2);
    TEST_ASSERT(strcmp(rec.last_event, "{\"event\":\"two\"}") == 0);

    /* Oversized line (> 64 bytes) discarded safely, followed by valid coalesced lines */
    const char *over =
        "{\"event\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"}\n"
        "{\"event\":\"after_overflow_1\"}\n"
        "{\"event\":\"after_overflow_2\"}\n";
    ig_channel_feed_rx(ch, over, strlen(over));
    TEST_ASSERT(rec.events == 4);
    TEST_ASSERT(strcmp(rec.last_event, "{\"event\":\"after_overflow_2\"}") == 0);
    ig_channel_destroy(ch);

    /* SSE framing 1-byte-at-a-time */
    memset(&rec, 0, sizeof(rec));
    d.framing         = IG_CHAN_SSE;
    d.max_frame_bytes = 4096u;
    ch = ig_channel_create(ctx, &d);
    const char *sse = ": keepalive\nevent: token\ndata: hello\ndata: world\n\ndata: done\r\n\r\n";
    for (size_t i = 0u; i < strlen(sse); i++) {
        ig_channel_feed_rx(ch, sse + i, 1u);
    }
    TEST_ASSERT(rec.events == 2);
    TEST_ASSERT(strcmp(rec.last_event, "done") == 0);
    ig_channel_destroy(ch);

    /* Re-entrant ig_channel_destroy inside on_event while more coalesced lines remain */
    reent_t rt = { 0, 1 };
    d.framing  = IG_CHAN_NDJSON;
    d.on_event = reent_on_event;
    d.ud       = &rt;
    ch = ig_channel_create(ctx, &d);
    const char *multi = "{\"event\":\"first\"}\n{\"event\":\"second\"}\n{\"event\":\"third\"}\n";
    ig_channel_feed_rx(ch, multi, strlen(multi));
    TEST_ASSERT(rt.count == 1);

    ig_ctx_destroy(ctx);
    g_tests_passed++;
}

/* ==================== 4. Per-Request Timeout & Exponential Reconnect Backoff ==================== */

typedef struct {
    int  connect_calls;
    int  fail_until;
    bool open_on_connect;
} mock_tp_t;

static bool mock_tp_connect(ig_channel_t *ch, void *ud) {
    mock_tp_t *m = (mock_tp_t *)ud;
    m->connect_calls++;
    if (m->connect_calls <= m->fail_until) return false;
    if (m->open_on_connect) ig_channel_notify_open(ch);
    return true;
}

static bool mock_tp_send(ig_channel_t *ch, const char *b, size_t l, void *ud) {
    (void)ch; (void)b; (void)l; (void)ud;
    return true;
}

static void test_timeout_and_reconnect_backoff(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_timers_tick(ctx, 1000u);

    rec_t rec;
    memset(&rec, 0, sizeof(rec));
    ig_channel_desc_t d;
    memset(&d, 0, sizeof(d));
    d.reconnect_min_ms = 250u;
    d.reconnect_max_ms = 1000u;
    d.on_event         = rec_on_event;
    d.on_state         = rec_on_state;
    d.ud               = &rec;

    mock_tp_t mtp = { 0, 0, true };
    ig_channel_transport_t tp;
    memset(&tp, 0, sizeof(tp));
    tp.connect  = mock_tp_connect;
    tp.send_raw = mock_tp_send;
    tp.tp_ud    = &mtp;

    ig_channel_t *ch = ig_channel_create(ctx, &d);
    TEST_ASSERT(ig_channel_set_transport(ch, &tp));
    TEST_ASSERT(ig_channel_connect(ch));
    TEST_ASSERT(ig_channel_is_connected(ch));

    /* Timeout test: 250 ms */
    uint64_t rid = ig_channel_request(ch, "slow_op", NULL, 250u, rec_on_reply, rec_on_err, &rec);
    TEST_ASSERT(rid == 1u);
    ig_timers_tick(ctx, 1200u);
    TEST_ASSERT(rec.errors == 0 && ig_channel_inflight_count(ch) == 1u);
    ig_timers_tick(ctx, 1255u);
    TEST_ASSERT(rec.errors == 1 && ig_channel_inflight_count(ch) == 0u);
    TEST_ASSERT(strcmp(rec.err_msgs[0], "Request timed out") == 0);

    /* Late reply after timeout must be dropped cleanly, not misrouted to on_event */
    const char *late = "{\"id\":1,\"ok\":true}\n";
    ig_channel_feed_rx(ch, late, strlen(late));
    TEST_ASSERT(rec.events == 0 && rec.replies == 0);

    /* Disconnect + exponential backoff: 250 -> 500 -> 1000 -> 1000 (clamped) */
    mtp.connect_calls = 0;
    mtp.fail_until    = 3; /* fail attempts 1, 2, 3; succeed on attempt 4 */
    uint64_t inflight_id = ig_channel_request(ch, "dropped", NULL, 5000u,
                                              rec_on_reply, rec_on_err, &rec);
    TEST_ASSERT(inflight_id == 2u);
    ig_channel_notify_disconnect(ch, "EOF");
    TEST_ASSERT(rec.errors == 2 && rec.err_ids[1] == 2u);
    TEST_ASSERT(ig_channel_state(ch) == IG_CHAN_RECONNECTING);
    TEST_ASSERT(ig_channel_reconnect_attempts(ch) == 1u);

    /* Scheduled at 1255 + 250 = 1505 */
    ig_timers_tick(ctx, 1504u);
    TEST_ASSERT(mtp.connect_calls == 0);
    ig_timers_tick(ctx, 1505u);
    TEST_ASSERT(mtp.connect_calls == 1 && ig_channel_reconnect_attempts(ch) == 2u);

    /* Next scheduled at 1505 + 500 = 2005 */
    ig_timers_tick(ctx, 2004u);
    TEST_ASSERT(mtp.connect_calls == 1);
    ig_timers_tick(ctx, 2005u);
    TEST_ASSERT(mtp.connect_calls == 2 && ig_channel_reconnect_attempts(ch) == 3u);

    /* Next scheduled at 2005 + 1000 = 3005 (clamped to reconnect_max_ms = 1000) */
    ig_timers_tick(ctx, 3004u);
    TEST_ASSERT(mtp.connect_calls == 2);
    ig_timers_tick(ctx, 3005u);
    TEST_ASSERT(mtp.connect_calls == 3 && ig_channel_reconnect_attempts(ch) == 4u);

    /* Attempt 4 at 3005 + 1000 = 4005 succeeds! */
    ig_timers_tick(ctx, 4005u);
    TEST_ASSERT(mtp.connect_calls == 4);
    TEST_ASSERT(ig_channel_is_connected(ch));
    TEST_ASSERT(ig_channel_reconnect_attempts(ch) == 0u);

    ig_channel_destroy(ch);
    ig_ctx_destroy(ctx);
    g_tests_passed++;
}

/* ==================== 5. Recorded-Trace Replay, Chaos Engine & Scope Disposal ==================== */

static const char k_trace_script[] =
    "{\"trace\":\"connect\",\"frame\":{\"event\":\"engine\",\"ready\":true}}\n"
    "{\"trace\":\"connect\",\"frame\":{\"event\":\"player\",\"playing\":true}}\n"
    "{\"trace\":\"match\",\"contains\":\"\\\"op\\\":\\\"browse\\\"\",\"reply\":{\"ok\":true,\"items\":[\"track1\",\"track2\"]}}\n"
    "{\"trace\":\"match\",\"op\":\"like\",\"ok\":false,\"error\":\"Already liked\"}\n"
    "{\"trace\":\"stream\",\"interval_ms\":33,\"frame\":{\"event\":\"viz\",\"frame\":1}}\n"
    "{\"trace\":\"stream\",\"interval_ms\":33,\"frame\":{\"event\":\"viz\",\"frame\":2}}\n"
    "{\"trace\":\"stream\",\"interval_ms\":33,\"frame\":{\"event\":\"viz\",\"frame\":3}}\n";

typedef struct {
    int      connect_events;
    int      viz_events;
    int      viz_seq[16];
    int      replies;
    uint64_t reply_ids[8];
    uint64_t reply_times[8];
    char     reply_bodies[8][256];
    int      errors;
    uint64_t err_ids[8];
    char     err_msgs[8][128];
    uint64_t cur_ms;
} replay_rec_t;

static void rp_on_event(ig_ctx_t *ctx, ig_channel_t *ch, const char *frame, size_t len, void *ud) {
    (void)ctx; (void)ch; (void)len;
    replay_rec_t *r = (replay_rec_t *)ud;
    if (strstr(frame, "\"event\":\"viz\"")) {
        int fnum = 0;
        if (strstr(frame, "\"frame\":1")) fnum = 1;
        else if (strstr(frame, "\"frame\":2")) fnum = 2;
        else if (strstr(frame, "\"frame\":3")) fnum = 3;
        if (r->viz_events < 16) r->viz_seq[r->viz_events] = fnum;
        r->viz_events++;
    } else {
        r->connect_events++;
    }
}

static void rp_on_reply(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                        const char *frame, size_t len, void *ud) {
    (void)ctx; (void)ch;
    replay_rec_t *r = (replay_rec_t *)ud;
    int idx = r->replies++;
    if (idx < 8) {
        r->reply_ids[idx]   = req_id;
        r->reply_times[idx] = r->cur_ms;
        size_t cp = len < sizeof(r->reply_bodies[idx]) - 1u ? len : sizeof(r->reply_bodies[idx]) - 1u;
        memcpy(r->reply_bodies[idx], frame, cp);
        r->reply_bodies[idx][cp] = '\0';
    }
}

static void rp_on_err(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                      const char *err_msg, void *ud) {
    (void)ctx; (void)ch;
    replay_rec_t *r = (replay_rec_t *)ud;
    int idx = r->errors++;
    if (idx < 8) {
        r->err_ids[idx] = req_id;
        size_t n = err_msg ? strlen(err_msg) : 0u;
        if (n >= sizeof(r->err_msgs[idx])) n = sizeof(r->err_msgs[idx]) - 1u;
        if (n > 0u) memcpy(r->err_msgs[idx], err_msg, n);
        r->err_msgs[idx][n] = '\0';
    }
}

static void test_replay_chaos_and_scope_disposal(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_timers_tick(ctx, 1000u);

    ig_chaos_cfg_t chaos;
    memset(&chaos, 0, sizeof(chaos));
    chaos.enabled            = true;
    chaos.latency_min_ms     = 200u;
    chaos.latency_max_ms     = 400u;
    chaos.jitter_ms          = 0u;
    chaos.stream_interval_ms = 33u;
    chaos.fail_every_n       = 3u;
    chaos.reorder_pairs      = true;
    chaos.seed               = 1337u;

    /* Set context-wide chaos and verify replay inherits it when chaos_cfg == NULL */
    ig_ctx_set_chaos(ctx, &chaos);
    TEST_ASSERT(ig_ctx_get_chaos(ctx)->enabled == true);
    TEST_ASSERT(ig_ctx_get_chaos(ctx)->fail_every_n == 3u);

    replay_rec_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.cur_ms = 1000u;

    ig_scope_t sub = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sub);

    ig_channel_desc_t d;
    memset(&d, 0, sizeof(d));
    d.on_event = rp_on_event;
    d.ud       = &rec;

    ig_channel_t *ch = ig_channel_create(ctx, &d);
    TEST_ASSERT(ig_channel_attach_replay_mem(ch, k_trace_script, strlen(k_trace_script), NULL));
    TEST_ASSERT(ig_channel_connect(ch));
    TEST_ASSERT(ig_channel_is_connected(ch));
    TEST_ASSERT(rec.connect_events == 2); /* engine + player snapshots delivered immediately */

    /* Overlapping pair: req1 & req2 -> reorder_pairs MUST deliver req2 BEFORE req1 in [200..400ms] */
    uint64_t r1 = ig_channel_request(ch, "browse", "{\"q\":\"a\"}", 2000u, rp_on_reply, rp_on_err, &rec);
    uint64_t r2 = ig_channel_request(ch, "browse", "{\"q\":\"b\"}", 2000u, rp_on_reply, rp_on_err, &rec);
    TEST_ASSERT(r1 == 1u && r2 == 2u);

    /* Advance 190ms -> neither RPC should have resolved yet, but 30Hz stream should have ticked ~5 times */
    for (uint64_t t = 1010u; t <= 1190u; t += 10u) {
        rec.cur_ms = t;
        ig_timers_tick(ctx, t);
    }
    TEST_ASSERT(rec.replies == 0);
    TEST_ASSERT(rec.viz_events >= 5);
    TEST_ASSERT(rec.viz_seq[0] == 1 && rec.viz_seq[1] == 2 && rec.viz_seq[2] == 3 && rec.viz_seq[3] == 1);

    /* Advance to 1450ms -> both replies resolve, with req2 strictly BEFORE req1 */
    for (uint64_t t = 1200u; t <= 1450u; t += 5u) {
        rec.cur_ms = t;
        ig_timers_tick(ctx, t);
    }
    TEST_ASSERT(rec.replies == 2);
    TEST_ASSERT(rec.reply_ids[0] == 2u && rec.reply_ids[1] == 1u);
    TEST_ASSERT(rec.reply_times[0] >= 1200u && rec.reply_times[0] <= 1420u);
    TEST_ASSERT(rec.reply_times[1] > rec.reply_times[0] && rec.reply_times[1] <= 1420u);
    TEST_ASSERT(strstr(rec.reply_bodies[0], "\"id\":2") != NULL);
    TEST_ASSERT(strstr(rec.reply_bodies[1], "\"id\":1") != NULL);

    /* 3rd request triggers deterministic fail_every_n == 3 */
    uint64_t r3 = ig_channel_request(ch, "browse", "{\"q\":\"c\"}", 2000u, rp_on_reply, rp_on_err, &rec);
    TEST_ASSERT(r3 == 3u);
    /* 4th request has no explicit match rule -> default fallback {"id":4,"ok":true} */
    uint64_t r4 = ig_channel_request(ch, "ping", NULL, 2000u, rp_on_reply, rp_on_err, &rec);
    TEST_ASSERT(r4 == 4u);
    /* 5th request matches "op":"like" explicit error rule */
    uint64_t r5 = ig_channel_request(ch, "like", NULL, 2000u, rp_on_reply, rp_on_err, &rec);
    TEST_ASSERT(r5 == 5u);

    for (uint64_t t = 1460u; t <= 2000u; t += 10u) {
        rec.cur_ms = t;
        ig_timers_tick(ctx, t);
    }
    TEST_ASSERT(rec.errors == 2);
    TEST_ASSERT(rec.replies == 3);
    bool saw_chaos_err = (strcmp(rec.err_msgs[0], "Chaos injected failure") == 0) ||
                         (strcmp(rec.err_msgs[1], "Chaos injected failure") == 0);
    bool saw_like_err  = (strcmp(rec.err_msgs[0], "Already liked") == 0) ||
                         (strcmp(rec.err_msgs[1], "Already liked") == 0);
    TEST_ASSERT(saw_chaos_err && saw_like_err);

    /* Queue another in-flight RPC and dispose owning scope mid-flight -> 0 callbacks, 0 timers, 0 UAF */
    int prev_replies = rec.replies;
    int prev_errors  = rec.errors;
    int prev_viz     = rec.viz_events;
    uint64_t r6 = ig_channel_request(ch, "browse", NULL, 2000u, rp_on_reply, rp_on_err, &rec);
    TEST_ASSERT(r6 == 6u);

    ig_scope_pop(ctx);
    ig_scope_dispose(ctx, sub);
    TEST_ASSERT(ig_timer_active_count(ctx) == 0u);

    ig_timers_tick(ctx, 8000u);
    TEST_ASSERT(rec.replies == prev_replies);
    TEST_ASSERT(rec.errors  == prev_errors);
    TEST_ASSERT(rec.viz_events == prev_viz);

    ig_ctx_set_chaos(ctx, NULL);
    ig_ctx_destroy(ctx);
    g_tests_passed++;
}

/* ==================== 6. POSIX connect_or_replay & Replay File Loader ==================== */

static void test_posix_connect_or_replay(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_timers_tick(ctx, 100u);

    /* Case A: Live Unix listening socket -> connects over real POSIX socket */
    char sock_path[128];
    snprintf(sock_path, sizeof(sock_path), "/tmp/ig_chan_test_%d.sock", (int)getpid());
    unlink(sock_path);

    int lfd = socket(AF_UNIX, SOCK_STREAM, 0);
    TEST_ASSERT(lfd >= 0);
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    size_t plen = strlen(sock_path);
    TEST_ASSERT(plen < sizeof(addr.sun_path));
    memcpy(addr.sun_path, sock_path, plen + 1u);
    TEST_ASSERT(bind(lfd, (struct sockaddr *)&addr, (socklen_t)sizeof(addr)) == 0);
    TEST_ASSERT(listen(lfd, 4) == 0);

    rec_t live_rec;
    memset(&live_rec, 0, sizeof(live_rec));
    ig_channel_desc_t d;
    memset(&d, 0, sizeof(d));
    d.no_auto_reconnect = true;
    d.on_event          = rec_on_event;
    d.ud                = &live_rec;

    ig_channel_t *live_ch = ig_channel_create(ctx, &d);
    TEST_ASSERT(ig_channel_posix_connect_or_replay(live_ch, sock_path,
                                                   k_trace_script, strlen(k_trace_script), NULL));
    TEST_ASSERT(ig_channel_transport_tag(live_ch) == IG_CHAN_TP_TAG_POSIX);
    TEST_ASSERT(ig_channel_posix_fd(live_ch) >= 0);

    int cfd = accept(lfd, NULL, NULL);
    TEST_ASSERT(cfd >= 0);
    ig_channel_posix_pump(live_ch);
    TEST_ASSERT(ig_channel_is_connected(live_ch));

    uint64_t lid = ig_channel_request(live_ch, "browse", NULL, 2000u,
                                      rec_on_reply, rec_on_err, &live_rec);
    TEST_ASSERT(lid == 1u);
    char srv_buf[256];
    ssize_t sr = read(cfd, srv_buf, sizeof(srv_buf) - 1u);
    TEST_ASSERT(sr > 0);
    const char *srv_rep = "{\"id\":1,\"ok\":true,\"source\":\"live_unix\"}\n";
    TEST_ASSERT(write(cfd, srv_rep, strlen(srv_rep)) == (ssize_t)strlen(srv_rep));

    TEST_ASSERT(ig_channel_posix_pump(live_ch));
    TEST_ASSERT(live_rec.replies == 1);
    TEST_ASSERT(strstr(live_rec.reply_bodies[0], "\"live_unix\"") != NULL);

    close(cfd);
    close(lfd);
    unlink(sock_path);
    ig_channel_destroy(live_ch);

    /* Case B: Absent Unix socket -> seamlessly falls back to recorded trace (0 demo_mode branches!) */
    rec_t fb_rec;
    memset(&fb_rec, 0, sizeof(fb_rec));
    d.ud = &fb_rec;

    ig_channel_t *fb_ch = ig_channel_create(ctx, &d);
    TEST_ASSERT(ig_channel_posix_connect_or_replay(fb_ch, sock_path,
                                                   k_trace_script, strlen(k_trace_script), NULL));
    TEST_ASSERT(ig_channel_transport_tag(fb_ch) == IG_CHAN_TP_TAG_REPLAY);
    TEST_ASSERT(ig_channel_posix_fd(fb_ch) == -1);
    TEST_ASSERT(ig_channel_is_connected(fb_ch));
    TEST_ASSERT(fb_rec.events == 2); /* connect snapshots */

    uint64_t fid = ig_channel_request(fb_ch, "browse", NULL, 2000u,
                                      rec_on_reply, rec_on_err, &fb_rec);
    TEST_ASSERT(fid == 1u);
    ig_timers_tick(ctx, 100u);
    TEST_ASSERT(fb_rec.replies == 1);
    TEST_ASSERT(strstr(fb_rec.reply_bodies[0], "\"track1\"") != NULL);
    ig_channel_destroy(fb_ch);

    /* Case C: ig_channel_replay_load_file */
    char trace_path[128];
    snprintf(trace_path, sizeof(trace_path), "/tmp/ig_chan_trace_%d.ndjson", (int)getpid());
    FILE *tfp = fopen(trace_path, "wb");
    TEST_ASSERT(tfp != NULL);
    TEST_ASSERT(fwrite(k_trace_script, 1u, strlen(k_trace_script), tfp) == strlen(k_trace_script));
    fclose(tfp);

    memset(&fb_rec, 0, sizeof(fb_rec));
    ig_channel_t *file_ch = ig_channel_create(ctx, &d);
    TEST_ASSERT(ig_channel_replay_load_file(file_ch, trace_path, NULL));
    TEST_ASSERT(ig_channel_connect(file_ch));
    TEST_ASSERT(fb_rec.events == 2);
    unlink(trace_path);
    ig_channel_destroy(file_ch);

    ig_ctx_destroy(ctx);
    g_tests_passed++;
}

/* ==================== 7. Re-Entrant Destroy, Disconnect Ordering & Non-Owning FD ==================== */

typedef struct {
    ig_ctx_t   *ctx;
    ig_scope_t  scope;
    int         event_count;
    int         state_count;
    int         err_count;
    bool        err_saw_disconnected;
    bool        destroy_on_event;
    bool        destroy_on_eof_state;
    bool        destroy_on_err;
    bool        replace_tp_on_open;
} reent_ctx_t;

static void reent_ev_cb(ig_ctx_t *ctx, ig_channel_t *ch, const char *frame, size_t len, void *ud) {
    (void)ctx; (void)frame; (void)len;
    reent_ctx_t *rc = (reent_ctx_t *)ud;
    rc->event_count++;
    if (rc->destroy_on_event) {
        if (!ig_scope_is_null(rc->scope)) ig_scope_dispose(rc->ctx, rc->scope);
        else ig_channel_destroy(ch);
    }
}

static void reent_st_cb(ig_ctx_t *ctx, ig_channel_t *ch, ig_chan_state_t st, const char *reason, void *ud) {
    (void)ctx; (void)reason;
    reent_ctx_t *rc = (reent_ctx_t *)ud;
    rc->state_count++;
    if (rc->destroy_on_eof_state && (st == IG_CHAN_DISCONNECTED || st == IG_CHAN_RECONNECTING)) {
        ig_channel_destroy(ch);
    } else if (rc->replace_tp_on_open && st == IG_CHAN_CONNECTED) {
        ig_channel_set_transport(ch, NULL);
    }
}

static void reent_err_cb(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id, const char *err_msg, void *ud) {
    (void)ctx; (void)req_id; (void)err_msg;
    reent_ctx_t *rc = (reent_ctx_t *)ud;
    rc->err_count++;
    rc->err_saw_disconnected = !ig_channel_is_connected(ch);
    if (rc->destroy_on_err) ig_channel_destroy(ch);
}

static void test_reentrant_destroy_and_non_owning_fd(void) {
    ig_ctx_t *ctx = ig_ctx_create();

    /* 7a: Scope disposal inside ig_channel_posix_pump while coalesced frames remain */
    {
        int sv[2] = { -1, -1 };
        TEST_ASSERT(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
        ig_scope_t sub = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sub);
        reent_ctx_t rc;
        memset(&rc, 0, sizeof(rc));
        rc.ctx = ctx; rc.scope = sub; rc.destroy_on_event = true;
        ig_channel_desc_t d;
        memset(&d, 0, sizeof(d));
        d.no_auto_reconnect = true; d.on_event = reent_ev_cb; d.ud = &rc;
        ig_channel_t *ch = ig_channel_create(ctx, &d);
        ig_scope_pop(ctx);
        TEST_ASSERT(ig_channel_posix_attach_fd(ch, sv[0], true));
        TEST_ASSERT(ig_channel_connect(ch));
        const char *two = "{\"event\":\"a\"}\n{\"event\":\"b\"}\n";
        TEST_ASSERT(write(sv[1], two, strlen(two)) == (ssize_t)strlen(two));
        TEST_ASSERT(ig_channel_posix_pump(ch));
        TEST_ASSERT(rc.event_count == 1);
        close(sv[1]);
    }

    /* 7b: Destroy inside ig_channel_posix_pump on peer EOF + non-owning FD clears p->fd */
    {
        int sv[2] = { -1, -1 };
        TEST_ASSERT(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
        reent_ctx_t rc;
        memset(&rc, 0, sizeof(rc));
        rc.ctx = ctx; rc.destroy_on_eof_state = true;
        ig_channel_desc_t d;
        memset(&d, 0, sizeof(d));
        d.no_auto_reconnect = true; d.on_state = reent_st_cb; d.ud = &rc;
        ig_channel_t *ch = ig_channel_create(ctx, &d);
        TEST_ASSERT(ig_channel_posix_attach_fd(ch, sv[0], true));
        TEST_ASSERT(ig_channel_connect(ch));
        close(sv[1]);
        TEST_ASSERT(ig_channel_posix_pump(ch));
        TEST_ASSERT(rc.state_count >= 2);

        /* Non-owning FD: must stop polling (fd == -1, poll_events == 0) WITHOUT closing caller FD */
        TEST_ASSERT(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
        memset(&rc, 0, sizeof(rc));
        d.on_state = NULL; d.ud = NULL;
        ch = ig_channel_create(ctx, &d);
        TEST_ASSERT(ig_channel_posix_attach_fd(ch, sv[0], false));
        TEST_ASSERT(ig_channel_connect(ch));
        close(sv[1]);
        TEST_ASSERT(ig_channel_posix_pump(ch));
        TEST_ASSERT(ig_channel_posix_fd(ch) == -1);
        TEST_ASSERT(ig_channel_posix_poll_events(ch) == 0);
        ig_channel_destroy(ch);
        TEST_ASSERT(close(sv[0]) == 0); /* still open for caller */
    }

    /* 7c: ig_channel_request on dead peer socket -> EPIPE/MSG_NOSIGNAL, state=disconnected, destroy in on_error */
    {
        int sv[2] = { -1, -1 };
        TEST_ASSERT(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
        reent_ctx_t rc;
        memset(&rc, 0, sizeof(rc));
        rc.ctx = ctx; rc.destroy_on_err = true;
        ig_channel_desc_t d;
        memset(&d, 0, sizeof(d));
        d.no_auto_reconnect = true;
        ig_channel_t *ch = ig_channel_create(ctx, &d);
        TEST_ASSERT(ig_channel_posix_attach_fd(ch, sv[0], true));
        TEST_ASSERT(ig_channel_connect(ch));
        close(sv[1]);
        uint64_t rid = ig_channel_request(ch, "write_dead", NULL, 1000u, NULL, reent_err_cb, &rc);
        TEST_ASSERT(rid == 0u);
        TEST_ASSERT(rc.err_count == 1);
        TEST_ASSERT(rc.err_saw_disconnected == true);
    }

    /* 7d: Re-entrant destroy and transport swap inside ch_replay_tp_connect */
    {
        reent_ctx_t rc;
        memset(&rc, 0, sizeof(rc));
        rc.ctx = ctx; rc.destroy_on_event = true;
        ig_channel_desc_t d;
        memset(&d, 0, sizeof(d));
        d.on_event = reent_ev_cb; d.ud = &rc;
        ig_channel_t *ch = ig_channel_create(ctx, &d);
        TEST_ASSERT(ig_channel_attach_replay_mem(ch, k_trace_script, strlen(k_trace_script), NULL));
        TEST_ASSERT(ig_channel_connect(ch));
        TEST_ASSERT(rc.event_count == 1);
        TEST_ASSERT(ig_timer_active_count(ctx) == 0u);

        memset(&rc, 0, sizeof(rc));
        rc.ctx = ctx; rc.replace_tp_on_open = true;
        d.on_event = NULL; d.on_state = reent_st_cb; d.ud = &rc;
        ch = ig_channel_create(ctx, &d);
        TEST_ASSERT(ig_channel_attach_replay_mem(ch, k_trace_script, strlen(k_trace_script), NULL));
        TEST_ASSERT(ig_channel_connect(ch));
        TEST_ASSERT(ig_channel_transport_tag(ch) == IG_CHAN_TP_TAG_NONE);
        ig_channel_destroy(ch);
    }

    ig_ctx_destroy(ctx);
    g_tests_passed++;
}

/* ==================== 8. >= 64 KiB Replay Payload & Multi-Chunk NDJSON/SSE Overflow ==================== */

typedef struct {
    int    replies;
    size_t reply_len;
    char  *reply_copy;
    int    events;
    char   ev_list[4][128];
} large_rec_t;

static void large_on_reply(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                           const char *frame, size_t len, void *ud) {
    (void)ctx; (void)ch; (void)req_id;
    large_rec_t *lr = (large_rec_t *)ud;
    lr->replies++;
    lr->reply_len = len;
    free(lr->reply_copy);
    lr->reply_copy = (char *)malloc(len + 1u);
    TEST_ASSERT(lr->reply_copy != NULL);
    memcpy(lr->reply_copy, frame, len + 1u);
}

static void large_on_event(ig_ctx_t *ctx, ig_channel_t *ch, const char *frame, size_t len, void *ud) {
    (void)ctx; (void)ch;
    large_rec_t *lr = (large_rec_t *)ud;
    if (lr->events < 4) {
        size_t cp = len < sizeof(lr->ev_list[0]) - 1u ? len : sizeof(lr->ev_list[0]) - 1u;
        memcpy(lr->ev_list[lr->events], frame, cp);
        lr->ev_list[lr->events][cp] = '\0';
    }
    lr->events++;
}

static void test_large_replay_and_overflow_discard(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_timers_tick(ctx, 500u);

    /* 8a: >= 64 KiB replay JSON with top-level "id" rewrite + nested "data":{"id":999} + escapes */
    const size_t blob_len = 66000u;
    size_t trace_cap = blob_len + 512u;
    char *trace = (char *)malloc(trace_cap);
    TEST_ASSERT(trace != NULL);
    int head = snprintf(trace, trace_cap,
        "{\"trace\":\"match\",\"op\":\"big\",\"reply\":{\"id\":123,"
        "\"data\":{\"id\":999,\"escaped\":\"a\\\"b\\\\c\"},\"blob\":\"");
    TEST_ASSERT(head > 0);
    memset(trace + head, 'Z', blob_len);
    int tail = snprintf(trace + head + blob_len, trace_cap - (size_t)head - blob_len, "\"}}\n");
    TEST_ASSERT(tail > 0);
    size_t trace_len = (size_t)head + blob_len + (size_t)tail;

    large_rec_t lr;
    memset(&lr, 0, sizeof(lr));
    ig_channel_desc_t d;
    memset(&d, 0, sizeof(d));
    d.on_event = large_on_event;
    d.ud       = &lr;

    ig_channel_t *ch = ig_channel_create(ctx, &d);
    TEST_ASSERT(ig_channel_attach_replay_mem(ch, trace, trace_len, NULL));
    TEST_ASSERT(ig_channel_connect(ch));
    const char *req42 = "{\"id\":42,\"op\":\"big\"}\n";
    TEST_ASSERT(ig_channel_request_raw(ch, 42u, req42, strlen(req42), 2000u,
                                       large_on_reply, NULL, &lr) == 42u);
    ig_timers_tick(ctx, 500u);
    TEST_ASSERT(lr.replies == 1);
    TEST_ASSERT(lr.reply_len > 65536u);
    TEST_ASSERT(strncmp(lr.reply_copy, "{\"id\":42,", 9u) == 0);
    TEST_ASSERT(strstr(lr.reply_copy, "\"data\":{\"id\":999,\"escaped\":\"a\\\"b\\\\c\"}") != NULL);
    free(lr.reply_copy);
    lr.reply_copy = NULL;
    free(trace);
    ig_channel_destroy(ch);

    /* 8b: Multi-chunk split oversized NDJSON line discard */
    memset(&lr, 0, sizeof(lr));
    d.framing         = IG_CHAN_NDJSON;
    d.max_frame_bytes = 32u;
    ch = ig_channel_create(ctx, &d);
    const char *c1 = "{\"event\":\"0123456789";
    const char *c2 = "01234567890123456789";
    const char *c3 = "0123456789\"}\n{\"event\":\"ok_ndjson\"}\n";
    ig_channel_feed_rx(ch, c1, strlen(c1));
    ig_channel_feed_rx(ch, c2, strlen(c2));
    ig_channel_feed_rx(ch, c3, strlen(c3));
    TEST_ASSERT(lr.events == 1);
    TEST_ASSERT(strcmp(lr.ev_list[0], "{\"event\":\"ok_ndjson\"}") == 0);
    ig_channel_destroy(ch);

    /* 8c: Multi-line & multi-chunk SSE overflow must discard entire event until blank line */
    memset(&lr, 0, sizeof(lr));
    d.framing         = IG_CHAN_SSE;
    d.max_frame_bytes = 32u;
    ch = ig_channel_create(ctx, &d);
    const char *sse_ov =
        "data: 01234567890123456789\n"
        "data: abcdefghijklmnopqrst\n"
        "data: tail_must_drop\n"
        "\n"
        "data: clean_after_multi\n\n"
        "data: 01234567890123456789";
    const char *sse_ov2 =
        "01234567890123456789\n"
        "data: drop_after_long_line\n"
        "\n"
        "data: clean_after_long\n\n";
    ig_channel_feed_rx(ch, sse_ov, strlen(sse_ov));
    ig_channel_feed_rx(ch, sse_ov2, strlen(sse_ov2));
    TEST_ASSERT(lr.events == 2);
    TEST_ASSERT(strcmp(lr.ev_list[0], "clean_after_multi") == 0);
    TEST_ASSERT(strcmp(lr.ev_list[1], "clean_after_long") == 0);
    ig_channel_destroy(ch);

    ig_ctx_destroy(ctx);
    g_tests_passed++;
}

/* ==================== 9. POSIX Partial-Write EAGAIN Queueing & POLLOUT Drain ==================== */

static void test_posix_partial_write_pollout(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    int sv[2] = { -1, -1 };
    TEST_ASSERT(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    int small_buf = 4096;
    (void)setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &small_buf, (socklen_t)sizeof(small_buf));
    (void)setsockopt(sv[1], SOL_SOCKET, SO_RCVBUF, &small_buf, (socklen_t)sizeof(small_buf));
    TEST_ASSERT(ig_chan_posix_set_nonblock_(sv[1], false));

    ig_channel_desc_t d;
    memset(&d, 0, sizeof(d));
    d.framing           = IG_CHAN_RAW_CHUNKS;
    d.no_auto_reconnect = true;
    ig_channel_t *ch = ig_channel_create(ctx, &d);
    TEST_ASSERT(ig_channel_posix_attach_fd(ch, sv[0], true));
    TEST_ASSERT(ig_channel_connect(ch));

    /* Fill kernel socket buffers until TX ring queues bytes and exposes POLLOUT */
    const size_t chunk_sz = 32768u;
    char *payload = (char *)malloc(chunk_sz);
    TEST_ASSERT(payload != NULL);
    memset(payload, 'P', chunk_sz);

    size_t total_sent = 0u;
    bool hit_pollout = false;
    for (int i = 0; i < 64; i++) {
        TEST_ASSERT(ig_channel_send(ch, payload, chunk_sz));
        total_sent += chunk_sz;
        if ((ig_channel_posix_poll_events(ch) & POLLOUT) != 0) {
            hit_pollout = true;
            break;
        }
    }
    TEST_ASSERT(hit_pollout);

    /* Interleave peer reads and ig_channel_posix_pump() until TX ring drains completely */
    char rx_tmp[8192];
    size_t total_recv = 0u;
    for (int iter = 0; iter < 4096 && total_recv < total_sent; iter++) {
        for (;;) {
            ssize_t n = read(sv[1], rx_tmp, sizeof(rx_tmp));
            if (n > 0) {
                for (ssize_t k = 0; k < n; k++) TEST_ASSERT(rx_tmp[k] == 'P');
                total_recv += (size_t)n;
                continue;
            }
            break;
        }
        (void)ig_channel_posix_pump(ch);
    }
    TEST_ASSERT(total_recv == total_sent);
    TEST_ASSERT((ig_channel_posix_poll_events(ch) & POLLOUT) == 0);

    free(payload);
    close(sv[1]);
    ig_channel_destroy(ch);
    ig_ctx_destroy(ctx);
    g_tests_passed++;
}

int main(void) {
    test_hot_slab_sizes();
    test_posix_socketpair_duplex();
    test_fragmentation_sse_and_reentrancy();
    test_timeout_and_reconnect_backoff();
    test_replay_chaos_and_scope_disposal();
    test_posix_connect_or_replay();
    test_reentrant_destroy_and_non_owning_fd();
    test_large_replay_and_overflow_discard();
    test_posix_partial_write_pollout();
    printf("test_v5_m5_channel: ALL %d SUITES PASSED\n", g_tests_passed);
    return 0;
}
