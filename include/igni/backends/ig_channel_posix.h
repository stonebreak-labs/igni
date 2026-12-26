#ifndef IGNI_CHANNEL_POSIX_H
#define IGNI_CHANNEL_POSIX_H

/* ==================== Native Non-Blocking POSIX Socket/FD Adapter ====================
 * Opt-in header-only POSIX adapter for `ig_channel_t` (0 bytes in `libigni_core.a`
 * and freestanding WASM). Supports:
 * - Non-blocking `AF_UNIX` sockets (`ig_channel_posix_attach_unix`)
 * - Existing FDs / `socketpair()` (`ig_channel_posix_attach_fd`)
 * - Queued partial-write TX buffer (`EAGAIN`/`EWOULDBLOCK` safe, `MSG_NOSIGNAL`)
 * - Event-loop integration via `ig_channel_posix_fd(ch)`, `ig_channel_posix_poll_events(ch)`,
 *   and `ig_channel_posix_pump(ch)` (3 lines with `ig_wl_backend_add_fd` / `watch_fd`)
 * - Trace file loader (`ig_channel_replay_load_file`) and zero-branch fallback
 *   (`ig_channel_posix_connect_or_replay`) eliminating `if (demo_mode)` app codepaths.
 */

#include "../core/ig_channel.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IG_CHAN_POSIX_MAX_TX_BYTES    (4u * 1024u * 1024u)
#define IG_CHAN_POSIX_MAX_TRACE_BYTES (16u * 1024u * 1024u)

typedef struct {
    int      fd;
    bool     take_ownership;
    bool     is_unix_path;
    bool     connecting;
    bool     connected;
    bool    *pump_alive;
    char    *sock_path;
    uint8_t *tx_buf;
    size_t   tx_head;
    size_t   tx_len;
    size_t   tx_cap;
} ig_chan_posix_t;

static inline bool ig_chan_posix_set_nonblock_(int fd, bool set_cloexec) {
    if (fd < 0) return false;
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) < 0) return false;
    if (set_cloexec) {
        int fdf = fcntl(fd, F_GETFD, 0);
        if (fdf >= 0) (void)fcntl(fd, F_SETFD, fdf | FD_CLOEXEC);
    }
    return true;
}

static inline int ig_chan_posix_open_unix_(const char *sock_path, bool *out_in_progress) {
    if (out_in_progress) *out_in_progress = false;
    if (!sock_path || !sock_path[0]) return -1;

    struct sockaddr_un addr;
    size_t plen = strlen(sock_path);
    if (plen >= sizeof(addr.sun_path)) return -1;

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (!ig_chan_posix_set_nonblock_(fd, true)) {
        close(fd);
        return -1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, sock_path, plen + 1u);

    int rc = connect(fd, (struct sockaddr *)&addr, (socklen_t)sizeof(addr));
    if (rc == 0) return fd;
    if (errno == EINPROGRESS) {
        if (out_in_progress) *out_in_progress = true;
        return fd;
    }
    close(fd);
    return -1;
}

static inline void ig_chan_posix_close_fd_(ig_chan_posix_t *p) {
    if (!p) return;
    if (p->fd >= 0 && (p->take_ownership || p->is_unix_path)) {
        close(p->fd);
    }
    p->fd         = -1;
    p->connecting = false;
    p->connected  = false;
    p->tx_head    = 0u;
    p->tx_len     = 0u;
}

static inline bool ig_chan_posix_flush_tx_(ig_channel_t *ch, ig_chan_posix_t *p, bool *out_activity) {
    if (!p || p->fd < 0 || !p->connected) return false;
    while (p->tx_len > 0u) {
        ssize_t w;
#ifdef MSG_NOSIGNAL
        w = send(p->fd, p->tx_buf + p->tx_head, p->tx_len, MSG_NOSIGNAL);
        if (w < 0 && errno == ENOTSOCK) {
            w = write(p->fd, p->tx_buf + p->tx_head, p->tx_len);
        }
#else
        w = write(p->fd, p->tx_buf + p->tx_head, p->tx_len);
#endif
        if (w > 0) {
            p->tx_head += (size_t)w;
            p->tx_len  -= (size_t)w;
            if (p->tx_len == 0u) p->tx_head = 0u;
            if (out_activity) *out_activity = true;
            continue;
        }
        if (w < 0 && errno == EINTR) continue;
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return true;
        ig_chan_posix_close_fd_(p);
        ig_channel_notify_disconnect(ch, "Socket write failed");
        return false;
    }
    return true;
}

static inline bool ig_chan_posix_tp_connect_(ig_channel_t *ch, void *tp_ud) {
    ig_chan_posix_t *p = (ig_chan_posix_t *)tp_ud;
    if (!ch || !p) return false;

    if (p->fd >= 0) {
        if (!p->connecting) {
            p->connected = true;
            ig_channel_notify_open(ch);
        }
        return true;
    }

    if (!p->is_unix_path || !p->sock_path || !p->sock_path[0]) return false;

    bool in_prog = false;
    int fd = ig_chan_posix_open_unix_(p->sock_path, &in_prog);
    if (fd < 0) return false;

    p->fd             = fd;
    p->take_ownership = true;
    p->connecting     = in_prog;
    p->connected      = !in_prog;
    if (p->connected) {
        ig_channel_notify_open(ch);
    }
    return true;
}

static inline bool ig_chan_posix_tp_send_(ig_channel_t *ch, const char *bytes, size_t len, void *tp_ud) {
    ig_chan_posix_t *p = (ig_chan_posix_t *)tp_ud;
    if (!ch || !p || p->fd < 0 || (!p->connected && !p->connecting)) return false;
    if (!bytes || len == 0u) return true;

    if (p->tx_len + len > IG_CHAN_POSIX_MAX_TX_BYTES) return false;
    if (p->tx_len == 0u) p->tx_head = 0u;

    if (p->tx_head > 0u && p->tx_head + p->tx_len + len > p->tx_cap) {
        memmove(p->tx_buf, p->tx_buf + p->tx_head, p->tx_len);
        p->tx_head = 0u;
    }
    if (p->tx_head + p->tx_len + len > p->tx_cap) {
        size_t ncap = p->tx_cap ? p->tx_cap : 4096u;
        while (ncap < p->tx_head + p->tx_len + len) ncap *= 2u;
        uint8_t *nb = (uint8_t *)realloc(p->tx_buf, ncap);
        if (!nb) return false;
        p->tx_buf = nb;
        p->tx_cap = ncap;
    }
    memcpy(p->tx_buf + p->tx_head + p->tx_len, bytes, len);
    p->tx_len += len;

    if (p->connected) {
        return ig_chan_posix_flush_tx_(ch, p, NULL);
    }
    return true;
}

static inline void ig_chan_posix_tp_close_(ig_channel_t *ch, void *tp_ud) {
    (void)ch;
    ig_chan_posix_t *p = (ig_chan_posix_t *)tp_ud;
    ig_chan_posix_close_fd_(p);
}

static inline void ig_chan_posix_tp_destroy_(void *tp_ud) {
    ig_chan_posix_t *p = (ig_chan_posix_t *)tp_ud;
    if (!p) return;
    if (p->pump_alive) {
        *p->pump_alive = false;
        p->pump_alive  = NULL;
    }
    ig_chan_posix_close_fd_(p);
    free(p->sock_path);
    free(p->tx_buf);
    free(p);
}

static inline ig_chan_posix_t *ig_chan_posix_get_(const ig_channel_t *ch) {
    if (!ch || ig_channel_transport_tag(ch) != IG_CHAN_TP_TAG_POSIX) return NULL;
    return (ig_chan_posix_t *)ig_channel_transport_ud(ch);
}

static inline bool ig_channel_posix_attach_unix(ig_channel_t *ch, const char *sock_path) {
    if (!ch || !sock_path || !sock_path[0]) return false;
    ig_chan_posix_t *p = (ig_chan_posix_t *)calloc(1u, sizeof(*p));
    if (!p) return false;
    size_t plen = strlen(sock_path);
    p->sock_path = (char *)malloc(plen + 1u);
    if (!p->sock_path) {
        free(p);
        return false;
    }
    memcpy(p->sock_path, sock_path, plen + 1u);
    p->fd             = -1;
    p->take_ownership = true;
    p->is_unix_path   = true;

    ig_channel_transport_t tp;
    memset(&tp, 0, sizeof(tp));
    tp.connect       = ig_chan_posix_tp_connect_;
    tp.send_raw      = ig_chan_posix_tp_send_;
    tp.close         = ig_chan_posix_tp_close_;
    tp.destroy       = ig_chan_posix_tp_destroy_;
    tp.tp_ud         = p;
    tp.transport_tag = IG_CHAN_TP_TAG_POSIX;

    if (!ig_channel_set_transport(ch, &tp)) {
        ig_chan_posix_tp_destroy_(p);
        return false;
    }
    return true;
}

static inline bool ig_channel_posix_attach_fd(ig_channel_t *ch, int fd, bool take_ownership) {
    if (!ch || fd < 0) return false;
    if (!ig_chan_posix_set_nonblock_(fd, take_ownership)) return false;

    ig_chan_posix_t *p = (ig_chan_posix_t *)calloc(1u, sizeof(*p));
    if (!p) return false;
    p->fd             = fd;
    p->take_ownership = take_ownership;
    p->is_unix_path   = false;

    ig_channel_transport_t tp;
    memset(&tp, 0, sizeof(tp));
    tp.connect       = ig_chan_posix_tp_connect_;
    tp.send_raw      = ig_chan_posix_tp_send_;
    tp.close         = ig_chan_posix_tp_close_;
    tp.destroy       = ig_chan_posix_tp_destroy_;
    tp.tp_ud         = p;
    tp.transport_tag = IG_CHAN_TP_TAG_POSIX;

    if (!ig_channel_set_transport(ch, &tp)) {
        p->take_ownership = false;
        ig_chan_posix_tp_destroy_(p);
        return false;
    }
    return true;
}

static inline int ig_channel_posix_fd(const ig_channel_t *ch) {
    ig_chan_posix_t *p = ig_chan_posix_get_(ch);
    return p ? p->fd : -1;
}

static inline short ig_channel_posix_poll_events(const ig_channel_t *ch) {
    ig_chan_posix_t *p = ig_chan_posix_get_(ch);
    if (!p || p->fd < 0) return 0;
    short ev = POLLIN;
    if (p->connecting || p->tx_len > 0u) ev |= POLLOUT;
    return ev;
}

static inline bool ig_channel_posix_pump(ig_channel_t *ch) {
    ig_chan_posix_t *p = ig_chan_posix_get_(ch);
    if (!p || p->fd < 0) return false;

    struct pollfd pfd;
    pfd.fd      = p->fd;
    pfd.events  = ig_channel_posix_poll_events(ch);
    pfd.revents = 0;

    int prc = poll(&pfd, 1, 0);
    if (prc <= 0) return false;

    bool alive = true;
    bool *prev_alive = p->pump_alive;
    p->pump_alive = &alive;

    bool activity = false;

    if (p->connecting && (pfd.revents & (POLLOUT | POLLERR | POLLHUP))) {
        int so_err = 0;
        socklen_t slen = (socklen_t)sizeof(so_err);
        if (getsockopt(p->fd, SOL_SOCKET, SO_ERROR, &so_err, &slen) < 0 || so_err != 0) {
            ig_chan_posix_close_fd_(p);
            ig_channel_notify_disconnect(ch, "Async connect failed");
            if (!alive) {
                if (prev_alive) *prev_alive = false;
                return true;
            }
            p->pump_alive = prev_alive;
            return true;
        }
        p->connecting = false;
        p->connected  = true;
        activity      = true;
        ig_channel_notify_open(ch);
        if (!alive) {
            if (prev_alive) *prev_alive = false;
            return true;
        }
        if (p->fd < 0) {
            p->pump_alive = prev_alive;
            return true;
        }
    }

    if (p->connected && p->tx_len > 0u && (pfd.revents & POLLOUT)) {
        bool ok = ig_chan_posix_flush_tx_(ch, p, &activity);
        if (!alive) {
            if (prev_alive) *prev_alive = false;
            return true;
        }
        if (!ok || p->fd < 0) {
            p->pump_alive = prev_alive;
            return true;
        }
    }

    if (p->connected && (pfd.revents & POLLIN)) {
        char buf[4096];
        for (;;) {
            ssize_t n = read(p->fd, buf, sizeof(buf));
            if (n > 0) {
                activity = true;
                ig_channel_feed_rx(ch, buf, (size_t)n);
                if (!alive) {
                    if (prev_alive) *prev_alive = false;
                    return true;
                }
                if (p->fd < 0) {
                    p->pump_alive = prev_alive;
                    return true;
                }
                continue;
            }
            if (n == 0) {
                ig_chan_posix_close_fd_(p);
                ig_channel_notify_disconnect(ch, "Peer closed connection");
                if (!alive) {
                    if (prev_alive) *prev_alive = false;
                    return true;
                }
                p->pump_alive = prev_alive;
                return true;
            }
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            ig_chan_posix_close_fd_(p);
            ig_channel_notify_disconnect(ch, "Socket read failed");
            if (!alive) {
                if (prev_alive) *prev_alive = false;
                return true;
            }
            p->pump_alive = prev_alive;
            return true;
        }
    }

    if ((pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) && p->fd >= 0) {
        ig_chan_posix_close_fd_(p);
        ig_channel_notify_disconnect(ch, "Socket hangup");
        if (!alive) {
            if (prev_alive) *prev_alive = false;
            return true;
        }
        p->pump_alive = prev_alive;
        return true;
    }

    p->pump_alive = prev_alive;
    return activity;
}

static inline bool ig_channel_replay_load_file(ig_channel_t *ch, const char *path,
                                               const ig_chaos_cfg_t *chaos_cfg) {
    if (!ch || !path || !path[0]) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;

    size_t cap = 4096u;
    size_t len = 0u;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        fclose(fp);
        return false;
    }

    bool ok = true;
    for (;;) {
        if (len + 4096u > cap) {
            if (cap >= IG_CHAN_POSIX_MAX_TRACE_BYTES) { ok = false; break; }
            size_t ncap = cap * 2u;
            if (ncap > IG_CHAN_POSIX_MAX_TRACE_BYTES) ncap = IG_CHAN_POSIX_MAX_TRACE_BYTES;
            char *nb = (char *)realloc(buf, ncap);
            if (!nb) { ok = false; break; }
            buf = nb;
            cap = ncap;
        }
        size_t avail = cap - len;
        size_t got = fread(buf + len, 1u, avail, fp);
        len += got;
        if (got < avail) {
            if (ferror(fp)) ok = false;
            break;
        }
    }
    fclose(fp);

    bool attached = false;
    if (ok) {
        attached = ig_channel_attach_replay_mem(ch, buf, len, chaos_cfg);
    }
    free(buf);
    return attached;
}

/* Connects live to `sock_path` when reachable; otherwise seamlessly runs the exact same
 * client callbacks over `fallback_trace_mem` + `chaos_cfg` (zero `if (demo_mode)` in apps). */
static inline bool ig_channel_posix_connect_or_replay(ig_channel_t *ch, const char *sock_path,
                                                      const char *fallback_trace_mem,
                                                      size_t fallback_len,
                                                      const ig_chaos_cfg_t *chaos_cfg) {
    if (!ch) return false;
    if (sock_path && sock_path[0]) {
        bool in_prog = false;
        int fd = ig_chan_posix_open_unix_(sock_path, &in_prog);
        if (fd >= 0) {
            ig_chan_posix_t *p = (ig_chan_posix_t *)calloc(1u, sizeof(*p));
            size_t plen = strlen(sock_path);
            char *sp = p ? (char *)malloc(plen + 1u) : NULL;
            if (!p || !sp) {
                free(sp);
                free(p);
                close(fd);
                return false;
            }
            memcpy(sp, sock_path, plen + 1u);
            p->fd             = fd;
            p->take_ownership = true;
            p->is_unix_path   = true;
            p->connecting     = in_prog;
            p->connected      = !in_prog;
            p->sock_path      = sp;

            ig_channel_transport_t tp;
            memset(&tp, 0, sizeof(tp));
            tp.connect       = ig_chan_posix_tp_connect_;
            tp.send_raw      = ig_chan_posix_tp_send_;
            tp.close         = ig_chan_posix_tp_close_;
            tp.destroy       = ig_chan_posix_tp_destroy_;
            tp.tp_ud         = p;
            tp.transport_tag = IG_CHAN_TP_TAG_POSIX;

            if (!ig_channel_set_transport(ch, &tp)) {
                ig_chan_posix_tp_destroy_(p);
                return false;
            }
            return ig_channel_connect(ch);
        }
    }

    if (!ig_channel_attach_replay_mem(ch, fallback_trace_mem, fallback_len, chaos_cfg)) {
        return false;
    }
    return ig_channel_connect(ch);
}

#ifdef __cplusplus
}
#endif

#endif /* IGNI_CHANNEL_POSIX_H */
