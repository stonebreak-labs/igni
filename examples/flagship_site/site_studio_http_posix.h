#ifndef IGNI_FLAGSHIP_SITE_STUDIO_HTTP_POSIX_H
#define IGNI_FLAGSHIP_SITE_STUDIO_HTTP_POSIX_H

#ifndef __wasm__

#include "site_state.h"

#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

/* ==================== Zero-Dependency Native POSIX Streaming HTTP/1.1 Transport ==================== */

typedef struct {
    uint32_t token;
    uint32_t kind;
    uint32_t len;
    char     data[1];
} studio_http_msg_t;

typedef struct {
    ig_ctx_t *ctx;
    uint32_t  token;
    char     *endpoint;
    char     *body;
    size_t    body_len;
    int       sock_fd;
    bool      cancelled;
    uint32_t  refs;
} studio_http_req_t;

static pthread_mutex_t        g_studio_http_mu     = PTHREAD_MUTEX_INITIALIZER;
static site_studio_http_ev_fn g_studio_http_cb     = NULL;
static void                  *g_studio_http_ud     = NULL;
static studio_http_req_t     *g_studio_http_active = NULL;

static void studio_http_req_unref_locked(studio_http_req_t *req) {
    if (!req || req->refs == 0u) return;
    req->refs--;
    if (req->refs == 0u) {
        free(req->endpoint);
        free(req->body);
        free(req);
    }
}

static void studio_http_async_deliver(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)ctx; (void)ud;
    studio_http_msg_t *msg = (studio_http_msg_t *)payload;
    if (!msg) return;
    pthread_mutex_lock(&g_studio_http_mu);
    site_studio_http_ev_fn cb = g_studio_http_cb;
    void *cb_ud               = g_studio_http_ud;
    pthread_mutex_unlock(&g_studio_http_mu);
    if (cb) cb(msg->token, msg->kind, msg->data, msg->len, cb_ud);
    free(msg);
}

static void studio_http_emit(studio_http_req_t *req, uint32_t kind, const char *data, size_t len) {
    studio_http_msg_t *msg = (studio_http_msg_t *)malloc(sizeof(studio_http_msg_t) + len);
    if (!msg) return;
    msg->token = req->token;
    msg->kind  = kind;
    msg->len   = (uint32_t)len;
    if (data && len > 0u) memcpy(msg->data, data, len);
    msg->data[len] = '\0';

    pthread_mutex_lock(&g_studio_http_mu);
    bool ok = false;
    if (!req->cancelled && g_studio_http_cb && req->ctx) {
        ok = ig_async_post(req->ctx, studio_http_async_deliver, msg, NULL);
    }
    pthread_mutex_unlock(&g_studio_http_mu);
    if (!ok) free(msg);
}

static bool studio_http_parse_url(const char *url, char *host, size_t hcap,
                                  char *port, size_t pcap, char *path, size_t path_cap) {
    if (!url || strncmp(url, "http://", 7u) != 0) return false;
    const char *p = url + 7;
    const char *slash = strchr(p, '/');
    const char *hend = slash ? slash : (p + strlen(p));
    if (hend <= p) return false;

    const char *hstart = p;
    const char *colon = NULL;
    if (*p == '[') {
        const char *rb = memchr(p, ']', (size_t)(hend - p));
        if (!rb) return false;
        hstart = p + 1;
        size_t hl = (size_t)(rb - hstart);
        if (hl == 0u || hl >= hcap) return false;
        memcpy(host, hstart, hl);
        host[hl] = '\0';
        if (rb + 1 < hend && rb[1] == ':') colon = rb + 1;
    } else {
        colon = memchr(p, ':', (size_t)(hend - p));
        const char *hstop = colon ? colon : hend;
        size_t hl = (size_t)(hstop - hstart);
        if (hl == 0u || hl >= hcap) return false;
        memcpy(host, hstart, hl);
        host[hl] = '\0';
    }
    if (colon && colon + 1 < hend) {
        size_t pl = (size_t)(hend - (colon + 1));
        if (pl == 0u || pl >= pcap) return false;
        memcpy(port, colon + 1, pl);
        port[pl] = '\0';
    } else {
        snprintf(port, pcap, "80");
    }
    snprintf(path, path_cap, "%s", (slash && *slash) ? slash : "/");
    return true;
}

static bool studio_http_hdr_is_chunked(const char *hdr, size_t hlen) {
    for (size_t i = 0u; i + 18u <= hlen; i++) {
        if (tolower((unsigned char)hdr[i]) == 't' &&
            tolower((unsigned char)hdr[i + 1u]) == 'r') {
            const char *nl = memchr(hdr + i, '\n', hlen - i);
            size_t ll = nl ? (size_t)(nl - (hdr + i)) : (hlen - i);
            if (ll > 18u) {
                char line[128];
                size_t n = ll < sizeof(line) - 1u ? ll : sizeof(line) - 1u;
                for (size_t k = 0u; k < n; k++) line[k] = (char)tolower((unsigned char)hdr[i + k]);
                line[n] = '\0';
                if (strncmp(line, "transfer-encoding:", 18u) == 0 && strstr(line + 18, "chunked")) {
                    return true;
                }
            }
        }
    }
    return false;
}

typedef struct {
    int    state; /* 0=size_line, 1=data, 2=cr, 3=lf, 4=done */
    size_t rem;
    char   line[64];
    size_t line_len;
} studio_http_chunk_dec_t;

static bool studio_http_chunked_feed(studio_http_chunk_dec_t *d, studio_http_req_t *req,
                                     const char *buf, size_t len) {
    size_t pos = 0u;
    while (pos < len && d->state != 4) {
        if (d->state == 0) {
            char c = buf[pos++];
            if (c == '\n') {
                d->line[d->line_len] = '\0';
                char *ep = NULL;
                unsigned long long sz = strtoull(d->line, &ep, 16);
                d->line_len = 0u;
                if (ep == d->line) { d->state = 4; return true; }
                d->rem = (size_t)sz;
                d->state = (d->rem == 0u) ? 4 : 1;
            } else if (c != '\r' && d->line_len + 1u < sizeof(d->line)) {
                d->line[d->line_len++] = c;
            }
        } else if (d->state == 1) {
            size_t take = (len - pos < d->rem) ? (len - pos) : d->rem;
            if (take > 0u) studio_http_emit(req, SITE_HTTP_EV_CHUNK, buf + pos, take);
            pos    += take;
            d->rem -= take;
            if (d->rem == 0u) d->state = 2;
        } else if (d->state == 2) {
            char c = buf[pos++];
            d->state = (c == '\n') ? 0 : 3;
        } else {
            pos++;
            d->state = 0;
        }
    }
    return d->state == 4;
}

static bool studio_http_send_all(int fd, const char *buf, size_t len) {
    size_t off = 0u;
    while (off < len) {
        ssize_t n = send(fd, buf + off, len - off, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        off += (size_t)n;
    }
    return true;
}

static void *studio_http_worker(void *arg) {
    studio_http_req_t *req = (studio_http_req_t *)arg;
    char host[256], port[16], path[512];
    if (!studio_http_parse_url(req->endpoint, host, sizeof(host), port, sizeof(port), path, sizeof(path))) {
        const char *msg =
            "Native Studio HTTP transport supports plain http:// endpoints (e.g. "
            "http://localhost:11434/v1/chat/completions for Ollama or llama.cpp). "
            "For HTTPS, plug in a TLS transport callback on ig_agent_desc_t.";
        studio_http_emit(req, SITE_HTTP_EV_ERROR, msg, strlen(msg));
        goto done;
    }

    struct addrinfo hints, *res = NULL, *ai = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &res) != 0 || !res) {
        char err[320];
        snprintf(err, sizeof(err), "Could not resolve host '%s' for %s.", host, req->endpoint);
        studio_http_emit(req, SITE_HTTP_EV_ERROR, err, strlen(err));
        goto done;
    }

    int fd = -1;
    for (ai = res; ai != NULL; ai = ai->ai_next) {
        int s = socket(ai->ai_family, ai->ai_socktype | SOCK_CLOEXEC, ai->ai_protocol);
        if (s < 0) continue;
        struct timeval rtv = { .tv_sec = 60, .tv_usec = 0 };
        struct timeval stv = { .tv_sec = 15, .tv_usec = 0 };
        (void)setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &rtv, sizeof(rtv));
        (void)setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &stv, sizeof(stv));

        pthread_mutex_lock(&g_studio_http_mu);
        bool dead = req->cancelled;
        if (!dead) req->sock_fd = s;
        pthread_mutex_unlock(&g_studio_http_mu);
        if (dead) { close(s); break; }

        if (connect(s, ai->ai_addr, ai->ai_addrlen) == 0) {
            fd = s;
            break;
        }
        pthread_mutex_lock(&g_studio_http_mu);
        if (req->sock_fd == s) req->sock_fd = -1;
        pthread_mutex_unlock(&g_studio_http_mu);
        close(s);
    }
    freeaddrinfo(res);

    if (fd < 0) {
        char err[384];
        snprintf(err, sizeof(err),
                 "Could not reach %s. Start Ollama (ollama serve) or llama.cpp locally.",
                 req->endpoint);
        studio_http_emit(req, SITE_HTTP_EV_ERROR, err, strlen(err));
        goto done;
    }

    char req_hdr[1024];
    int hlen = snprintf(req_hdr, sizeof(req_hdr),
                        "POST %s HTTP/1.1\r\n"
                        "Host: %s:%s\r\n"
                        "Content-Type: application/json\r\n"
                        "Accept: text/event-stream, application/json\r\n"
                        "Content-Length: %zu\r\n"
                        "Connection: close\r\n\r\n",
                        path, host, port, req->body_len);
    if (hlen <= 0 || (size_t)hlen >= sizeof(req_hdr) ||
        !studio_http_send_all(fd, req_hdr, (size_t)hlen) ||
        (req->body_len > 0u && !studio_http_send_all(fd, req->body, req->body_len))) {
        const char *err = "Failed to send HTTP request to local AI server.";
        studio_http_emit(req, SITE_HTTP_EV_ERROR, err, strlen(err));
        goto close_fd;
    }

    char hbuf[8192];
    size_t hused = 0u;
    const char *body_start = NULL;
    while (hused + 1u < sizeof(hbuf)) {
        ssize_t n = recv(fd, hbuf + hused, sizeof(hbuf) - 1u - hused, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        hused += (size_t)n;
        hbuf[hused] = '\0';
        const char *sep = strstr(hbuf, "\r\n\r\n");
        if (sep) { body_start = sep + 4; break; }
    }
    if (!body_start) {
        const char *err = "Local AI server closed connection before sending HTTP headers.";
        studio_http_emit(req, SITE_HTTP_EV_ERROR, err, strlen(err));
        goto close_fd;
    }

    int status = 0;
    const char *sp = strchr(hbuf, ' ');
    if (sp) status = atoi(sp + 1);
    size_t hdr_bytes = (size_t)(body_start - hbuf);
    size_t rem_len   = hused - hdr_bytes;

    if (status < 200 || status >= 300) {
        char err[512];
        size_t sn = rem_len < 360u ? rem_len : 360u;
        snprintf(err, sizeof(err), "HTTP %d from %s: %.*s",
                 status, req->endpoint, (int)sn, body_start);
        studio_http_emit(req, SITE_HTTP_EV_ERROR, err, strlen(err));
        goto close_fd;
    }

    bool chunked = studio_http_hdr_is_chunked(hbuf, hdr_bytes);
    studio_http_chunk_dec_t cdec;
    memset(&cdec, 0, sizeof(cdec));
    bool finished = false;
    if (rem_len > 0u) {
        if (chunked) finished = studio_http_chunked_feed(&cdec, req, body_start, rem_len);
        else         studio_http_emit(req, SITE_HTTP_EV_CHUNK, body_start, rem_len);
    }

    char rbuf[4096];
    while (!finished) {
        ssize_t n = recv(fd, rbuf, sizeof(rbuf), 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        if (chunked) finished = studio_http_chunked_feed(&cdec, req, rbuf, (size_t)n);
        else         studio_http_emit(req, SITE_HTTP_EV_CHUNK, rbuf, (size_t)n);
    }
    studio_http_emit(req, SITE_HTTP_EV_EOF, "", 0u);

close_fd:
    pthread_mutex_lock(&g_studio_http_mu);
    if (req->sock_fd == fd) req->sock_fd = -1;
    pthread_mutex_unlock(&g_studio_http_mu);
    close(fd);

done:
    pthread_mutex_lock(&g_studio_http_mu);
    if (g_studio_http_active == req) {
        g_studio_http_active = NULL;
        studio_http_req_unref_locked(req);
    }
    studio_http_req_unref_locked(req);
    pthread_mutex_unlock(&g_studio_http_mu);
    return NULL;
}

static void site_studio_http_posix_cancel(uint32_t token) {
    pthread_mutex_lock(&g_studio_http_mu);
    studio_http_req_t *cur = g_studio_http_active;
    if (cur && (token == 0u || cur->token == token)) {
        cur->cancelled = true;
        if (cur->sock_fd >= 0) (void)shutdown(cur->sock_fd, SHUT_RDWR);
        g_studio_http_active = NULL;
        studio_http_req_unref_locked(cur);
    }
    pthread_mutex_unlock(&g_studio_http_mu);
}

static void site_studio_http_posix_register(site_studio_http_ev_fn cb, void *ud) {
    pthread_mutex_lock(&g_studio_http_mu);
    g_studio_http_cb = cb;
    g_studio_http_ud = ud;
    if (!cb && g_studio_http_active) {
        studio_http_req_t *cur = g_studio_http_active;
        cur->cancelled = true;
        if (cur->sock_fd >= 0) (void)shutdown(cur->sock_fd, SHUT_RDWR);
        g_studio_http_active = NULL;
        studio_http_req_unref_locked(cur);
    }
    pthread_mutex_unlock(&g_studio_http_mu);
}

static void site_studio_http_posix_post(ig_ctx_t *ctx, uint32_t token,
                                        const char *endpoint, uint32_t ep_len,
                                        const char *body_json, uint32_t body_len) {
    site_studio_http_posix_cancel(0u);
    studio_http_req_t *req = (studio_http_req_t *)calloc(1u, sizeof(*req));
    if (!req) return;
    req->ctx      = ctx;
    req->token    = token;
    req->sock_fd  = -1;
    req->endpoint = (char *)malloc((size_t)ep_len + 1u);
    req->body     = (char *)malloc((size_t)body_len + 1u);
    if (!req->endpoint || !req->body) {
        free(req->endpoint);
        free(req->body);
        free(req);
        return;
    }
    memcpy(req->endpoint, endpoint ? endpoint : "", ep_len);
    req->endpoint[ep_len] = '\0';
    if (body_json && body_len > 0u) memcpy(req->body, body_json, body_len);
    req->body[body_len] = '\0';
    req->body_len = body_len;

    pthread_mutex_lock(&g_studio_http_mu);
    req->refs = 2u; /* active slot + worker thread */
    g_studio_http_active = req;
    pthread_mutex_unlock(&g_studio_http_mu);

    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, studio_http_worker, req) != 0) {
        pthread_attr_destroy(&attr);
        studio_http_emit(req, SITE_HTTP_EV_ERROR, "Failed to spawn HTTP worker thread.", 35u);
        pthread_mutex_lock(&g_studio_http_mu);
        if (g_studio_http_active == req) {
            g_studio_http_active = NULL;
            studio_http_req_unref_locked(req);
        }
        studio_http_req_unref_locked(req);
        pthread_mutex_unlock(&g_studio_http_mu);
        return;
    }
    pthread_attr_destroy(&attr);
}

#endif /* !__wasm__ */
#endif /* IGNI_FLAGSHIP_SITE_STUDIO_HTTP_POSIX_H */
