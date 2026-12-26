#include "ig_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Internal Gap-Buffer Document Record ==================== */

typedef struct {
    bool     is_insert;
    uint32_t pos;
    char    *text;
    uint32_t len;
    uint32_t cur_before;
    uint32_t anc_before;
    uint32_t cur_after;
    uint32_t anc_after;
    uint64_t time_ms;
    uint32_t group_id;
} ig_undo_op_t;

struct ig_doc_rec {
    bool          alive;
    uint16_t      generation;

    /* Dynamic growable UTF-8 gap buffer (no fixed cap) */
    char         *buf;
    uint32_t      cap;
    uint32_t      gap_start;
    uint32_t      gap_end;

    /* Incremental line-offset index (line_starts[0] == 0, line_count >= 1) */
    uint32_t     *line_starts;
    uint32_t      line_count;
    uint32_t      line_cap;

    /* Cursor, selection & preferred column */
    uint32_t      cursor;
    uint32_t      anchor;
    bool          has_pref_col;
    uint32_t      pref_col_chars;

    /* IME preedit composition */
    ig_str_buf_t preedit;
    uint32_t      preedit_cursor;

    /* Coalesced growable Undo/Redo stack */
    ig_undo_op_t *undo_ops;
    uint32_t       undo_count;
    uint32_t       undo_cap;
    uint32_t       undo_top;
    uint32_t       next_group_id;

    /* Reactive version signal */
    ig_sig_t      version_sig;
};

/* ==================== Pool Lifecycle & Resolution ==================== */

void ig_doc_init_ctx(ig_ctx_t *ctx) {
    if (!ctx) return;
    memset(&ctx->docs, 0, sizeof(ctx->docs));
}

static void ig_doc_free_undo_tail(const ig_alloc_t *a, ig_doc_rec_t *d, uint32_t from_idx) {
    for (uint32_t i = from_idx; i < d->undo_count; i++) {
        ig_mem_free(a, d->undo_ops[i].text);
        d->undo_ops[i].text = NULL;
    }
    d->undo_count = from_idx;
}

static void ig_doc_free_record(const ig_alloc_t *a, ig_doc_rec_t *d) {
    if (!d) return;
    ig_doc_free_undo_tail(a, d, 0u);
    ig_mem_free(a, d->undo_ops);
    ig_mem_free(a, d->line_starts);
    ig_mem_free(a, d->buf);
    ig_str_buf_free(&d->preedit);
    d->undo_ops    = NULL;
    d->line_starts = NULL;
    d->buf         = NULL;
    d->cap         = 0u;
    d->gap_start   = 0u;
    d->gap_end     = 0u;
    d->line_count  = 0u;
    d->line_cap    = 0u;
    d->undo_cap    = 0u;
    d->undo_top    = 0u;
    d->alive       = false;
}

void ig_doc_shutdown_ctx(ig_ctx_t *ctx) {
    if (!ctx) return;
    const ig_alloc_t *a = &ctx->alloc;
    for (uint32_t i = 0u; i < ctx->docs.count; i++) {
        if (ctx->docs.items[i].alive) {
            ig_doc_free_record(a, &ctx->docs.items[i]);
        }
    }
    ig_mem_free(a, ctx->docs.items);
    ig_mem_free(a, ctx->docs.free_stack);
    memset(&ctx->docs, 0, sizeof(ctx->docs));
}

static ig_doc_rec_t *ig_doc_resolve(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t *out_idx) {
    if (!ctx || doc.raw == 0u) return NULL;
    uint32_t idx = ig_handle_idx(doc.raw);
    if (idx >= ctx->docs.count || !ctx->docs.items[idx].alive) return NULL;
    if (ctx->docs.items[idx].generation != ig_handle_gen(doc.raw)) return NULL;
    if (out_idx) *out_idx = idx;
    return &ctx->docs.items[idx];
}

static inline uint32_t doc_len_raw(const ig_doc_rec_t *d) {
    return d->cap - (d->gap_end - d->gap_start);
}

static inline uint8_t doc_byte_at(const ig_doc_rec_t *d, uint32_t pos) {
    if (pos < d->gap_start) return (uint8_t)d->buf[pos];
    return (uint8_t)d->buf[pos + (d->gap_end - d->gap_start)];
}

static void doc_bump_version(ig_ctx_t *ctx, ig_doc_rec_t *d) {
    if (!ctx || !d || ig_sig_is_null(d->version_sig)) return;
    int32_t v = ig_sig_get_i32(ctx, d->version_sig);
    ig_sig_set_i32(ctx, d->version_sig, v + 1);
}

/* ==================== Gap Buffer & Line Index Primitives ==================== */

static void doc_move_gap(ig_doc_rec_t *d, uint32_t pos) {
    uint32_t len = doc_len_raw(d);
    if (pos > len) pos = len;
    if (pos == d->gap_start) return;
    uint32_t gap = d->gap_end - d->gap_start;
    if (pos < d->gap_start) {
        uint32_t move_n = d->gap_start - pos;
        memmove(d->buf + d->gap_end - move_n, d->buf + pos, move_n);
        d->gap_start = pos;
        d->gap_end   = pos + gap;
    } else {
        uint32_t move_n = pos - d->gap_start;
        memmove(d->buf + d->gap_start, d->buf + d->gap_end, move_n);
        d->gap_start += move_n;
        d->gap_end   += move_n;
    }
}

static bool doc_reserve_gap(const ig_alloc_t *a, ig_doc_rec_t *d, uint32_t need_gap) {
    uint32_t cur_gap = d->gap_end - d->gap_start;
    if (cur_gap >= need_gap) return true;
    uint32_t len  = doc_len_raw(d);
    uint32_t ncap = d->cap ? d->cap : 256u;
    while (ncap - len < need_gap) {
        if (ncap > 0x40000000u) return false;
        ncap *= 2u;
    }
    char *nb = (char *)ig_mem_realloc(a, d->buf, (size_t)ncap);
    if (!nb) return false;
    uint32_t tail_len = d->cap - d->gap_end;
    if (tail_len > 0u) {
        memmove(nb + ncap - tail_len, nb + d->gap_end, tail_len);
    }
    d->buf     = nb;
    d->gap_end = ncap - tail_len;
    d->cap     = ncap;
    return true;
}

static bool doc_lines_reserve(const ig_alloc_t *a, ig_doc_rec_t *d, uint32_t need) {
    if (need <= d->line_cap) return true;
    uint32_t ncap = d->line_cap ? d->line_cap : 32u;
    while (ncap < need) ncap *= 2u;
    uint32_t *nl = (uint32_t *)ig_mem_realloc(a, d->line_starts, (size_t)ncap * sizeof(uint32_t));
    if (!nl) return false;
    d->line_starts = nl;
    d->line_cap    = ncap;
    return true;
}

static uint32_t doc_line_for_pos(const ig_doc_rec_t *d, uint32_t pos) {
    if (d->line_count <= 1u) return 0u;
    uint32_t lo = 0u, hi = d->line_count - 1u;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo + 1u) / 2u;
        if (d->line_starts[mid] <= pos) lo = mid;
        else                            hi = mid - 1u;
    }
    return lo;
}

static bool doc_rebuild_lines(const ig_alloc_t *a, ig_doc_rec_t *d) {
    if (!doc_lines_reserve(a, d, 16u)) return false;
    d->line_starts[0] = 0u;
    d->line_count     = 1u;
    uint32_t len = doc_len_raw(d);
    for (uint32_t i = 0u; i < len; i++) {
        if (doc_byte_at(d, i) == '\n') {
            if (!doc_lines_reserve(a, d, d->line_count + 1u)) return false;
            d->line_starts[d->line_count++] = i + 1u;
        }
    }
    return true;
}

static bool doc_apply_insert_raw(const ig_alloc_t *a, ig_doc_rec_t *d,
                                 uint32_t pos, const char *utf8, uint32_t len) {
    if (len == 0u) return true;
    uint32_t total = doc_len_raw(d);
    if (pos > total) pos = total;
    if (!doc_reserve_gap(a, d, len)) return false;
    doc_move_gap(d, pos);
    memcpy(d->buf + d->gap_start, utf8, len);
    d->gap_start += len;

    /* Incremental line-offset index update */
    uint32_t nl = 0u;
    for (uint32_t i = 0u; i < len; i++) {
        if (utf8[i] == '\n') nl++;
    }
    uint32_t line = doc_line_for_pos(d, pos);
    if (nl > 0u) {
        if (!doc_lines_reserve(a, d, d->line_count + nl)) return false;
        uint32_t tail = d->line_count - (line + 1u);
        if (tail > 0u) {
            memmove(d->line_starts + line + 1u + nl, d->line_starts + line + 1u,
                    (size_t)tail * sizeof(uint32_t));
        }
        d->line_count += nl;
        for (uint32_t i = line + 1u + nl; i < d->line_count; i++) {
            d->line_starts[i] += len;
        }
        uint32_t ins = line + 1u;
        for (uint32_t i = 0u; i < len; i++) {
            if (utf8[i] == '\n') d->line_starts[ins++] = pos + i + 1u;
        }
    } else {
        for (uint32_t i = line + 1u; i < d->line_count; i++) {
            d->line_starts[i] += len;
        }
    }
    return true;
}

static bool doc_apply_delete_raw(ig_doc_rec_t *d, uint32_t pos, uint32_t len) {
    uint32_t total = doc_len_raw(d);
    if (pos >= total || len == 0u) return true;
    if (pos + len > total) len = total - pos;

    uint32_t l0 = doc_line_for_pos(d, pos);
    uint32_t l1 = doc_line_for_pos(d, pos + len);
    uint32_t removed = l1 - l0;

    doc_move_gap(d, pos);
    d->gap_end += len;

    if (removed > 0u) {
        uint32_t tail = d->line_count - (l1 + 1u);
        if (tail > 0u) {
            memmove(d->line_starts + l0 + 1u, d->line_starts + l1 + 1u,
                    (size_t)tail * sizeof(uint32_t));
        }
        d->line_count -= removed;
    }
    for (uint32_t i = l0 + 1u; i < d->line_count; i++) {
        d->line_starts[i] -= len;
    }
    return true;
}

/* ==================== UTF-8 & Word Classification Helpers ==================== */

static inline bool is_utf8_cont(uint8_t b) {
    return (b & 0xC0u) == 0x80u;
}

static uint32_t doc_utf8_prev(const ig_doc_rec_t *d, uint32_t pos) {
    if (pos == 0u) return 0u;
    pos--;
    while (pos > 0u && is_utf8_cont(doc_byte_at(d, pos))) pos--;
    return pos;
}

static uint32_t doc_utf8_next(const ig_doc_rec_t *d, uint32_t pos) {
    uint32_t len = doc_len_raw(d);
    if (pos >= len) return len;
    pos++;
    while (pos < len && is_utf8_cont(doc_byte_at(d, pos))) pos++;
    return pos;
}

static bool is_word_byte(uint8_t b) {
    if (b >= 0x80u) return true;
    return isalnum((int)b) != 0 || b == '_';
}

static bool is_space_byte(uint8_t b) {
    return b == ' ' || b == '\t' || b == '\r';
}

static uint32_t doc_word_left(const ig_doc_rec_t *d, uint32_t pos) {
    if (pos == 0u) return 0u;
    pos = doc_utf8_prev(d, pos);
    while (pos > 0u && is_space_byte(doc_byte_at(d, pos))) {
        pos = doc_utf8_prev(d, pos);
    }
    if (doc_byte_at(d, pos) == '\n') return pos;
    bool w = is_word_byte(doc_byte_at(d, pos));
    while (pos > 0u) {
        uint32_t p = doc_utf8_prev(d, pos);
        uint8_t b = doc_byte_at(d, p);
        if (b == '\n' || is_space_byte(b) || is_word_byte(b) != w) break;
        pos = p;
    }
    return pos;
}

static uint32_t doc_word_right(const ig_doc_rec_t *d, uint32_t pos) {
    uint32_t len = doc_len_raw(d);
    if (pos >= len) return len;
    if (doc_byte_at(d, pos) == '\n') return doc_utf8_next(d, pos);
    if (is_space_byte(doc_byte_at(d, pos))) {
        while (pos < len && is_space_byte(doc_byte_at(d, pos))) pos = doc_utf8_next(d, pos);
        return pos;
    }
    bool w = is_word_byte(doc_byte_at(d, pos));
    while (pos < len) {
        uint8_t b = doc_byte_at(d, pos);
        if (b == '\n' || is_space_byte(b) || is_word_byte(b) != w) break;
        pos = doc_utf8_next(d, pos);
    }
    while (pos < len && is_space_byte(doc_byte_at(d, pos))) pos = doc_utf8_next(d, pos);
    return pos;
}

/* ==================== Undo / Redo Coalescing ==================== */

static void doc_push_undo(const ig_alloc_t *a, ig_doc_rec_t *d, bool is_insert,
                          uint32_t pos, const char *text, uint32_t len,
                          uint32_t cur_before, uint32_t anc_before,
                          uint32_t cur_after, uint32_t anc_after,
                          uint64_t time_ms, bool allow_coalesce) {
    if (len == 0u) return;
    /* Editing drops redo tail */
    if (d->undo_top < d->undo_count) {
        ig_doc_free_undo_tail(a, d, d->undo_top);
    }

    /* Coalesce consecutive typing or backspaces within 600ms */
    if (allow_coalesce && d->undo_top > 0u) {
        ig_undo_op_t *prev = &d->undo_ops[d->undo_top - 1u];
        bool recent = (time_ms >= prev->time_ms && (time_ms - prev->time_ms) <= 600u);
        bool single_no_nl = (len <= 4u && memchr(text, '\n', len) == NULL);
        if (recent && single_no_nl && prev->is_insert == is_insert) {
            if (is_insert && prev->pos + prev->len == pos) {
                char *nt = (char *)ig_mem_realloc(a, prev->text, (size_t)(prev->len + len));
                if (nt) {
                    memcpy(nt + prev->len, text, len);
                    prev->text      = nt;
                    prev->len      += len;
                    prev->cur_after = cur_after;
                    prev->anc_after = anc_after;
                    prev->time_ms   = time_ms;
                    return;
                }
            } else if (!is_insert && pos + len == prev->pos) {
                char *nt = (char *)ig_mem_realloc(a, prev->text, (size_t)(prev->len + len));
                if (nt) {
                    memmove(nt + len, nt, prev->len);
                    memcpy(nt, text, len);
                    prev->text      = nt;
                    prev->pos       = pos;
                    prev->len      += len;
                    prev->cur_after = cur_after;
                    prev->anc_after = anc_after;
                    prev->time_ms   = time_ms;
                    return;
                }
            }
        }
    }

    if (d->undo_count >= d->undo_cap) {
        uint32_t ncap = d->undo_cap ? d->undo_cap * 2u : 32u;
        ig_undo_op_t *no = (ig_undo_op_t *)ig_mem_realloc(a, d->undo_ops,
                                                             (size_t)ncap * sizeof(ig_undo_op_t));
        if (!no) return;
        d->undo_ops = no;
        d->undo_cap = ncap;
    }

    char *copy = (char *)ig_mem_realloc(a, NULL, (size_t)len);
    if (!copy) return;
    memcpy(copy, text, len);

    ig_undo_op_t *op = &d->undo_ops[d->undo_count++];
    op->is_insert  = is_insert;
    op->pos        = pos;
    op->text       = copy;
    op->len        = len;
    op->cur_before = cur_before;
    op->anc_before = anc_before;
    op->cur_after  = cur_after;
    op->anc_after  = anc_after;
    op->time_ms    = time_ms;
    op->group_id   = ++d->next_group_id;
    d->undo_top    = d->undo_count;
}

/* ==================== Public Document API ==================== */

ig_doc_t ig_doc_create(ig_ctx_t *ctx, const char *initial_utf8) {
    if (!ctx) return IG_DOC_NULL;
    uint32_t idx;
    if (ctx->docs.free_count > 0u) {
        idx = ctx->docs.free_stack[--ctx->docs.free_count];
    } else {
        if (ctx->docs.count >= ctx->docs.cap) {
            uint32_t ncap = ctx->docs.cap ? ctx->docs.cap * 2u : 16u;
            ig_doc_rec_t *ni = (ig_doc_rec_t *)ig_mem_realloc(
                &ctx->alloc, ctx->docs.items, (size_t)ncap * sizeof(ig_doc_rec_t));
            if (!ni) return IG_DOC_NULL;
            memset(ni + ctx->docs.cap, 0, (size_t)(ncap - ctx->docs.cap) * sizeof(ig_doc_rec_t));
            for (uint32_t i = ctx->docs.cap; i < ncap; i++) ni[i].generation = 1u;
            ctx->docs.items = ni;
            ctx->docs.cap   = ncap;
        }
        idx = ctx->docs.count++;
    }

    ig_doc_rec_t *d = &ctx->docs.items[idx];
    uint16_t gen = d->generation ? d->generation : 1u;
    memset(d, 0, sizeof(*d));
    d->alive       = true;
    d->generation  = gen;
    ig_str_buf_init(&d->preedit, ctx->alloc);

    size_t ilen = initial_utf8 ? strlen(initial_utf8) : 0u;
    uint32_t init_cap = 256u;
    while ((size_t)init_cap < ilen + 64u) init_cap *= 2u;
    d->buf = (char *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)init_cap);
    if (!d->buf) {
        d->alive = false;
        return IG_DOC_NULL;
    }
    d->cap       = init_cap;
    d->gap_start = (uint32_t)ilen;
    d->gap_end   = init_cap;
    if (ilen > 0u) memcpy(d->buf, initial_utf8, ilen);

    if (!doc_rebuild_lines(&ctx->alloc, d)) {
        ig_doc_free_record(&ctx->alloc, d);
        return IG_DOC_NULL;
    }

    /* Own version signal under root scope so doc survives across child scope swaps */
    ig_scope_push(ctx, ctx->root_scope);
    d->version_sig = ig_sig_i32(ctx, 1);
    ig_scope_pop(ctx);

    ctx->docs.alive_count++;
    ig_doc_t handle = { ig_handle_make(idx, gen) };
    return handle;
}

typedef struct {
    ig_ctx_t   *ctx;
    ig_doc_t    doc;
    ig_alloc_t  alloc;
} ig_doc_scoped_cleanup_t;

static void ig_doc_scoped_cleanup_fn(void *ud) {
    ig_doc_scoped_cleanup_t *c = (ig_doc_scoped_cleanup_t *)ud;
    if (!c) return;
    ig_ctx_t   *ctx = c->ctx;
    ig_doc_t    doc = c->doc;
    ig_alloc_t  a   = c->alloc;
    ig_mem_free(&a, c);
    if (ctx && ig_doc_is_alive(ctx, doc)) {
        ig_doc_destroy(ctx, doc);
    }
}

ig_doc_t ig_doc_create_in_scope(ig_ctx_t *ctx, const char *initial_utf8) {
    if (!ctx) return IG_DOC_NULL;
    ig_doc_t doc = ig_doc_create(ctx, initial_utf8);
    if (ig_doc_is_null(doc)) return doc;
    ig_doc_scoped_cleanup_t *c = (ig_doc_scoped_cleanup_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(*c));
    if (!c) {
        ig_doc_destroy(ctx, doc);
        return IG_DOC_NULL;
    }
    c->ctx   = ctx;
    c->doc   = doc;
    c->alloc = ctx->alloc;
    ig_on_cleanup(ctx, ig_doc_scoped_cleanup_fn, c);
    return doc;
}

void ig_doc_destroy(ig_ctx_t *ctx, ig_doc_t doc) {
    uint32_t idx = 0u;
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, &idx);
    if (!d) return;
    ig_sig_t vsig = d->version_sig;
    d->version_sig = IG_SIG_NULL;
    if (!ig_sig_is_null(vsig)) ig_sig_dispose(ctx, vsig);
    uint16_t next_gen = ig_gen_next(d->generation);
    ig_doc_free_record(&ctx->alloc, d);
    d->generation = next_gen;
    if (ctx->docs.alive_count > 0u) ctx->docs.alive_count--;

    if (ctx->docs.free_count >= ctx->docs.free_cap) {
        uint32_t ncap = ctx->docs.free_cap ? ctx->docs.free_cap * 2u : 16u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, ctx->docs.free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { ctx->docs.free_stack = nf; ctx->docs.free_cap = ncap; }
    }
    if (ctx->docs.free_count < ctx->docs.free_cap) {
        ctx->docs.free_stack[ctx->docs.free_count++] = idx;
    }
}

bool ig_doc_is_alive(const ig_ctx_t *ctx, ig_doc_t doc) {
    return ig_doc_resolve(ctx, doc, NULL) != NULL;
}

ig_sig_t ig_doc_version_sig(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? d->version_sig : IG_SIG_NULL;
}

uint32_t ig_doc_len(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? doc_len_raw(d) : 0u;
}

uint32_t ig_doc_line_count(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? d->line_count : 0u;
}

bool ig_doc_set_text(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, size_t len) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return false;
    if (!utf8) len = 0u;
    d->gap_start = 0u;
    d->gap_end   = d->cap;
    if (len > 0u) {
        if (!doc_reserve_gap(&ctx->alloc, d, (uint32_t)len)) return false;
        memcpy(d->buf, utf8, len);
        d->gap_start = (uint32_t)len;
    }
    if (!doc_rebuild_lines(&ctx->alloc, d)) return false;
    ig_doc_free_undo_tail(&ctx->alloc, d, 0u);
    d->undo_top       = 0u;
    d->cursor         = (uint32_t)len;
    d->anchor         = (uint32_t)len;
    d->has_pref_col   = false;
    ig_str_buf_clear(&d->preedit);
    d->preedit_cursor = 0u;
    doc_bump_version(ctx, d);
    return true;
}

uint32_t ig_doc_copy_range(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t start, uint32_t len,
                            char *out_buf, uint32_t out_cap) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || !out_buf || out_cap == 0u) return 0u;
    uint32_t total = doc_len_raw(d);
    if (start >= total) { out_buf[0] = '\0'; return 0u; }
    if (start + len > total) len = total - start;
    if (len >= out_cap) len = out_cap - 1u;

    uint32_t gap = d->gap_end - d->gap_start;
    if (start + len <= d->gap_start) {
        memcpy(out_buf, d->buf + start, len);
    } else if (start >= d->gap_start) {
        memcpy(out_buf, d->buf + start + gap, len);
    } else {
        uint32_t first = d->gap_start - start;
        memcpy(out_buf, d->buf + start, first);
        memcpy(out_buf + first, d->buf + d->gap_end, len - first);
    }
    out_buf[len] = '\0';
    return len;
}

bool ig_doc_get_text(const ig_ctx_t *ctx, ig_doc_t doc, ig_str_buf_t *out) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || !out) return false;
    uint32_t total = doc_len_raw(d);
    if (!ig_str_buf_reserve(out, (size_t)total + 1u)) return false;
    uint32_t n = ig_doc_copy_range(ctx, doc, 0u, total, out->data, total + 1u);
    out->len = n;
    return true;
}

bool ig_doc_line_range(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t line,
                        uint32_t *out_start, uint32_t *out_end) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || line >= d->line_count) return false;
    uint32_t s = d->line_starts[line];
    uint32_t e = (line + 1u < d->line_count) ? (d->line_starts[line + 1u] - 1u) : doc_len_raw(d);
    if (e > s && doc_byte_at(d, e - 1u) == '\r') e--;
    if (out_start) *out_start = s;
    if (out_end)   *out_end   = e;
    return true;
}

bool ig_doc_line_copy(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t line, ig_str_buf_t *out) {
    uint32_t s = 0u, e = 0u;
    if (!out || !ig_doc_line_range(ctx, doc, line, &s, &e)) return false;
    uint32_t len = e - s;
    if (!ig_str_buf_reserve(out, (size_t)len + 1u)) return false;
    uint32_t n = ig_doc_copy_range(ctx, doc, s, len, out->data, len + 1u);
    out->len = n;
    return true;
}

ig_doc_loc_t ig_doc_pos_to_loc(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t byte_pos) {
    ig_doc_loc_t loc = { 0u, 0u, 0u };
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return loc;
    uint32_t total = doc_len_raw(d);
    if (byte_pos > total) byte_pos = total;
    uint32_t line = doc_line_for_pos(d, byte_pos);
    uint32_t ls   = d->line_starts[line];
    uint32_t chars = 0u;
    for (uint32_t p = ls; p < byte_pos; p++) {
        if (!is_utf8_cont(doc_byte_at(d, p))) chars++;
    }
    loc.line      = line;
    loc.col_bytes = byte_pos - ls;
    loc.col_chars = chars;
    return loc;
}

uint32_t ig_doc_loc_to_pos(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t line, uint32_t col_chars) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || d->line_count == 0u) return 0u;
    if (line >= d->line_count) line = d->line_count - 1u;
    uint32_t s = 0u, e = 0u;
    ig_doc_line_range(ctx, doc, line, &s, &e);
    uint32_t p = s, ch = 0u;
    while (p < e && ch < col_chars) {
        p = doc_utf8_next(d, p);
        ch++;
    }
    return p;
}

/* ==================== Editing & Selection Operations ==================== */

bool ig_doc_insert(ig_ctx_t *ctx, ig_doc_t doc, uint32_t pos,
                    const char *utf8, uint32_t len, uint64_t time_ms) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || !utf8 || len == 0u) return false;
    uint32_t total = doc_len_raw(d);
    if (pos > total) pos = total;
    uint32_t cb = d->cursor, ab = d->anchor;
    if (!doc_apply_insert_raw(&ctx->alloc, d, pos, utf8, len)) return false;
    if (d->cursor >= pos) d->cursor += len;
    if (d->anchor >= pos) d->anchor += len;
    d->has_pref_col = false;
    doc_push_undo(&ctx->alloc, d, true, pos, utf8, len, cb, ab, d->cursor, d->anchor, time_ms, true);
    doc_bump_version(ctx, d);
    return true;
}

bool ig_doc_delete(ig_ctx_t *ctx, ig_doc_t doc, uint32_t pos, uint32_t len, uint64_t time_ms) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || len == 0u) return false;
    uint32_t total = doc_len_raw(d);
    if (pos >= total) return false;
    if (pos + len > total) len = total - pos;

    char *deleted = (char *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)len + 1u);
    if (!deleted) return false;
    ig_doc_copy_range(ctx, doc, pos, len, deleted, len + 1u);

    uint32_t cb = d->cursor, ab = d->anchor;
    doc_apply_delete_raw(d, pos, len);
    if (d->cursor > pos + len) d->cursor -= len;
    else if (d->cursor > pos)  d->cursor  = pos;
    if (d->anchor > pos + len) d->anchor -= len;
    else if (d->anchor > pos)  d->anchor  = pos;
    d->has_pref_col = false;

    doc_push_undo(&ctx->alloc, d, false, pos, deleted, len, cb, ab, d->cursor, d->anchor, time_ms, true);
    ig_mem_free(&ctx->alloc, deleted);
    doc_bump_version(ctx, d);
    return true;
}

static bool doc_delete_selection_internal(ig_ctx_t *ctx, ig_doc_t doc, ig_doc_rec_t *d,
                                          uint64_t time_ms, bool allow_coalesce) {
    if (d->cursor == d->anchor) return false;
    uint32_t lo = d->cursor < d->anchor ? d->cursor : d->anchor;
    uint32_t hi = d->cursor < d->anchor ? d->anchor : d->cursor;
    uint32_t len = hi - lo;

    char *deleted = (char *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)len + 1u);
    if (!deleted) return false;
    ig_doc_copy_range(ctx, doc, lo, len, deleted, len + 1u);
    uint32_t cb = d->cursor, ab = d->anchor;

    doc_apply_delete_raw(d, lo, len);
    d->cursor       = lo;
    d->anchor       = lo;
    d->has_pref_col = false;

    doc_push_undo(&ctx->alloc, d, false, lo, deleted, len, cb, ab, lo, lo, time_ms, allow_coalesce);
    ig_mem_free(&ctx->alloc, deleted);
    return true;
}

bool ig_doc_insert_at_cursor(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, uint32_t len, uint64_t time_ms) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || !utf8 || len == 0u) return false;
    bool had_sel = (d->cursor != d->anchor);
    uint32_t group = 0u;
    if (had_sel) {
        doc_delete_selection_internal(ctx, doc, d, time_ms, false);
        if (d->undo_top > 0u) group = d->undo_ops[d->undo_top - 1u].group_id;
    }
    uint32_t pos = d->cursor;
    uint32_t cb = d->cursor, ab = d->anchor;
    if (!doc_apply_insert_raw(&ctx->alloc, d, pos, utf8, len)) return false;
    d->cursor       = pos + len;
    d->anchor       = d->cursor;
    d->has_pref_col = false;
    doc_push_undo(&ctx->alloc, d, true, pos, utf8, len, cb, ab, d->cursor, d->anchor, time_ms, !had_sel);
    if (had_sel && group != 0u && d->undo_top > 0u) {
        d->undo_ops[d->undo_top - 1u].group_id = group;
    }
    doc_bump_version(ctx, d);
    return true;
}

bool ig_doc_backspace(ig_ctx_t *ctx, ig_doc_t doc, bool word, uint64_t time_ms) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return false;
    if (d->cursor != d->anchor) {
        doc_delete_selection_internal(ctx, doc, d, time_ms, false);
        doc_bump_version(ctx, d);
        return true;
    }
    if (d->cursor == 0u) return false;
    uint32_t prev = word ? doc_word_left(d, d->cursor) : doc_utf8_prev(d, d->cursor);
    return ig_doc_delete(ctx, doc, prev, d->cursor - prev, time_ms);
}

bool ig_doc_delete_forward(ig_ctx_t *ctx, ig_doc_t doc, bool word, uint64_t time_ms) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return false;
    if (d->cursor != d->anchor) {
        doc_delete_selection_internal(ctx, doc, d, time_ms, false);
        doc_bump_version(ctx, d);
        return true;
    }
    uint32_t total = doc_len_raw(d);
    if (d->cursor >= total) return false;
    uint32_t next = word ? doc_word_right(d, d->cursor) : doc_utf8_next(d, d->cursor);
    return ig_doc_delete(ctx, doc, d->cursor, next - d->cursor, time_ms);
}

bool ig_doc_delete_surrounding(ig_ctx_t *ctx, ig_doc_t doc,
                               uint32_t before_bytes, uint32_t after_bytes, uint64_t time_ms) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || (before_bytes == 0u && after_bytes == 0u)) return false;
    uint32_t total = doc_len_raw(d);
    uint32_t cur   = d->cursor <= total ? d->cursor : total;
    uint32_t start = (before_bytes >= cur) ? 0u : (cur - before_bytes);
    while (start > 0u && is_utf8_cont((uint8_t)doc_byte_at(d, start))) start--;
    uint32_t rem = total - cur;
    uint32_t end = (after_bytes >= rem) ? total : (cur + after_bytes);
    while (end < total && is_utf8_cont((uint8_t)doc_byte_at(d, end))) end++;
    if (end <= start) return false;
    return ig_doc_delete(ctx, doc, start, end - start, time_ms);
}

/* ==================== Cursor & Selection Navigation ==================== */

uint32_t ig_doc_cursor(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? d->cursor : 0u;
}

uint32_t ig_doc_anchor(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? d->anchor : 0u;
}

bool ig_doc_has_selection(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? (d->cursor != d->anchor) : false;
}

void ig_doc_get_selection(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t *out_lo, uint32_t *out_hi) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) { if (out_lo) *out_lo = 0u; if (out_hi) *out_hi = 0u; return; }
    uint32_t lo = d->cursor < d->anchor ? d->cursor : d->anchor;
    uint32_t hi = d->cursor < d->anchor ? d->anchor : d->cursor;
    if (out_lo) *out_lo = lo;
    if (out_hi) *out_hi = hi;
}

void ig_doc_set_cursor(ig_ctx_t *ctx, ig_doc_t doc, uint32_t pos, bool extend_sel) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    uint32_t total = doc_len_raw(d);
    if (pos > total) pos = total;
    while (pos > 0u && pos < total && is_utf8_cont(doc_byte_at(d, pos))) pos--;
    d->cursor = pos;
    if (!extend_sel) d->anchor = pos;
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
}

void ig_doc_move_left(ig_ctx_t *ctx, ig_doc_t doc, bool word, bool extend_sel) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    if (!extend_sel && d->cursor != d->anchor) {
        uint32_t lo = d->cursor < d->anchor ? d->cursor : d->anchor;
        d->cursor = lo;
        d->anchor = lo;
    } else {
        d->cursor = word ? doc_word_left(d, d->cursor) : doc_utf8_prev(d, d->cursor);
        if (!extend_sel) d->anchor = d->cursor;
    }
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
}

void ig_doc_move_right(ig_ctx_t *ctx, ig_doc_t doc, bool word, bool extend_sel) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    if (!extend_sel && d->cursor != d->anchor) {
        uint32_t hi = d->cursor > d->anchor ? d->cursor : d->anchor;
        d->cursor = hi;
        d->anchor = hi;
    } else {
        d->cursor = word ? doc_word_right(d, d->cursor) : doc_utf8_next(d, d->cursor);
        if (!extend_sel) d->anchor = d->cursor;
    }
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
}

void ig_doc_move_home(ig_ctx_t *ctx, ig_doc_t doc, bool doc_start, bool extend_sel) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    if (doc_start) {
        d->cursor = 0u;
    } else {
        uint32_t line = doc_line_for_pos(d, d->cursor);
        d->cursor = d->line_starts[line];
    }
    if (!extend_sel) d->anchor = d->cursor;
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
}

void ig_doc_move_end(ig_ctx_t *ctx, ig_doc_t doc, bool doc_end, bool extend_sel) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    if (doc_end) {
        d->cursor = doc_len_raw(d);
    } else {
        uint32_t line = doc_line_for_pos(d, d->cursor);
        uint32_t s = 0u, e = 0u;
        ig_doc_line_range(ctx, doc, line, &s, &e);
        d->cursor = e;
    }
    if (!extend_sel) d->anchor = d->cursor;
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
}

void ig_doc_move_up(ig_ctx_t *ctx, ig_doc_t doc, bool extend_sel) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, doc, d->cursor);
    if (!d->has_pref_col) {
        d->pref_col_chars = loc.col_chars;
        d->has_pref_col   = true;
    }
    if (loc.line == 0u) {
        d->cursor = 0u;
    } else {
        d->cursor = ig_doc_loc_to_pos(ctx, doc, loc.line - 1u, d->pref_col_chars);
    }
    if (!extend_sel) d->anchor = d->cursor;
    doc_bump_version(ctx, d);
}

void ig_doc_move_down(ig_ctx_t *ctx, ig_doc_t doc, bool extend_sel) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, doc, d->cursor);
    if (!d->has_pref_col) {
        d->pref_col_chars = loc.col_chars;
        d->has_pref_col   = true;
    }
    if (loc.line + 1u >= d->line_count) {
        d->cursor = doc_len_raw(d);
    } else {
        d->cursor = ig_doc_loc_to_pos(ctx, doc, loc.line + 1u, d->pref_col_chars);
    }
    if (!extend_sel) d->anchor = d->cursor;
    doc_bump_version(ctx, d);
}

void ig_doc_select_all(ig_ctx_t *ctx, ig_doc_t doc) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    d->anchor       = 0u;
    d->cursor       = doc_len_raw(d);
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
}

void ig_doc_select_word_at(ig_ctx_t *ctx, ig_doc_t doc, uint32_t byte_pos) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    uint32_t total = doc_len_raw(d);
    if (total == 0u) { d->anchor = d->cursor = 0u; return; }
    if (byte_pos >= total) byte_pos = doc_utf8_prev(d, total);
    while (byte_pos > 0u && is_utf8_cont(doc_byte_at(d, byte_pos))) byte_pos--;

    uint8_t b0 = doc_byte_at(d, byte_pos);
    if (b0 == '\n') {
        d->anchor = byte_pos;
        d->cursor = byte_pos;
        doc_bump_version(ctx, d);
        return;
    }
    bool w  = is_word_byte(b0);
    bool sp = is_space_byte(b0);
    uint32_t lo = byte_pos;
    while (lo > 0u) {
        uint32_t p = doc_utf8_prev(d, lo);
        uint8_t b = doc_byte_at(d, p);
        if (b == '\n' || is_word_byte(b) != w || is_space_byte(b) != sp) break;
        lo = p;
    }
    uint32_t hi = doc_utf8_next(d, byte_pos);
    while (hi < total) {
        uint8_t b = doc_byte_at(d, hi);
        if (b == '\n' || is_word_byte(b) != w || is_space_byte(b) != sp) break;
        hi = doc_utf8_next(d, hi);
    }
    d->anchor       = lo;
    d->cursor       = hi;
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
}

void ig_doc_select_line_at(ig_ctx_t *ctx, ig_doc_t doc, uint32_t byte_pos) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    uint32_t total = doc_len_raw(d);
    if (byte_pos > total) byte_pos = total;
    uint32_t line = doc_line_for_pos(d, byte_pos);
    uint32_t s = d->line_starts[line];
    uint32_t e = (line + 1u < d->line_count) ? d->line_starts[line + 1u] : total;
    d->anchor       = s;
    d->cursor       = e;
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
}

/* ==================== IME Preedit Composition ==================== */

void ig_doc_set_preedit(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, uint32_t cursor_byte) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return;
    if (utf8 && utf8[0]) {
        ig_str_buf_set_cstr(&d->preedit, utf8);
        d->preedit_cursor = cursor_byte <= d->preedit.len ? cursor_byte : (uint32_t)d->preedit.len;
    } else {
        ig_str_buf_clear(&d->preedit);
        d->preedit_cursor = 0u;
    }
    doc_bump_version(ctx, d);
}

void ig_doc_clear_preedit(ig_ctx_t *ctx, ig_doc_t doc) {
    ig_doc_set_preedit(ctx, doc, "", 0u);
}

bool ig_doc_commit_preedit(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, uint64_t time_ms) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) return false;
    ig_str_buf_clear(&d->preedit);
    d->preedit_cursor = 0u;
    if (utf8 && utf8[0]) {
        return ig_doc_insert_at_cursor(ctx, doc, utf8, (uint32_t)strlen(utf8), time_ms);
    }
    doc_bump_version(ctx, d);
    return true;
}

const char *ig_doc_preedit(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t *out_cursor) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d) { if (out_cursor) *out_cursor = 0u; return ""; }
    if (out_cursor) *out_cursor = d->preedit_cursor;
    return ig_str_buf_cstr(&d->preedit);
}

/* ==================== Clipboard Operations ==================== */

bool ig_doc_copy(ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || d->cursor == d->anchor) return false;
    uint32_t lo = d->cursor < d->anchor ? d->cursor : d->anchor;
    uint32_t hi = d->cursor < d->anchor ? d->anchor : d->cursor;
    uint32_t len = hi - lo;
    char *tmp = (char *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)len + 1u);
    if (!tmp) return false;
    uint32_t n = ig_doc_copy_range(ctx, doc, lo, len, tmp, len + 1u);
    ig_clipboard_set(ctx, tmp, n);
    ig_mem_free(&ctx->alloc, tmp);
    return n > 0u;
}

bool ig_doc_cut(ig_ctx_t *ctx, ig_doc_t doc, uint64_t time_ms) {
    if (!ig_doc_copy(ctx, doc)) return false;
    return ig_doc_backspace(ctx, doc, false, time_ms);
}

bool ig_doc_paste(ig_ctx_t *ctx, ig_doc_t doc, uint64_t time_ms) {
    if (!ig_doc_is_alive(ctx, doc)) return false;
    ig_str_buf_t clip;
    ig_str_buf_init(&clip, ctx->alloc);
    bool ok = ig_clipboard_get(ctx, &clip);
    if (ok && clip.len > 0u) {
        ok = ig_doc_insert_at_cursor(ctx, doc, clip.data, (uint32_t)clip.len, time_ms);
    } else {
        ok = false;
    }
    ig_str_buf_free(&clip);
    return ok;
}

/* ==================== Undo & Redo ==================== */

bool ig_doc_undo(ig_ctx_t *ctx, ig_doc_t doc) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || d->undo_top == 0u) return false;
    uint32_t grp = d->undo_ops[d->undo_top - 1u].group_id;
    while (d->undo_top > 0u && d->undo_ops[d->undo_top - 1u].group_id == grp) {
        ig_undo_op_t *op = &d->undo_ops[--d->undo_top];
        if (op->is_insert) {
            doc_apply_delete_raw(d, op->pos, op->len);
        } else {
            (void)doc_apply_insert_raw(&ctx->alloc, d, op->pos, op->text, op->len);
        }
        d->cursor = op->cur_before;
        d->anchor = op->anc_before;
    }
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
    return true;
}

bool ig_doc_redo(ig_ctx_t *ctx, ig_doc_t doc) {
    ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    if (!d || d->undo_top >= d->undo_count) return false;
    uint32_t grp = d->undo_ops[d->undo_top].group_id;
    while (d->undo_top < d->undo_count && d->undo_ops[d->undo_top].group_id == grp) {
        ig_undo_op_t *op = &d->undo_ops[d->undo_top++];
        if (op->is_insert) {
            (void)doc_apply_insert_raw(&ctx->alloc, d, op->pos, op->text, op->len);
        } else {
            doc_apply_delete_raw(d, op->pos, op->len);
        }
        d->cursor = op->cur_after;
        d->anchor = op->anc_after;
    }
    d->has_pref_col = false;
    doc_bump_version(ctx, d);
    return true;
}

bool ig_doc_can_undo(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? (d->undo_top > 0u) : false;
}

bool ig_doc_can_redo(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? (d->undo_top < d->undo_count) : false;
}

uint32_t ig_doc_undo_depth(const ig_ctx_t *ctx, ig_doc_t doc) {
    const ig_doc_rec_t *d = ig_doc_resolve(ctx, doc, NULL);
    return d ? d->undo_top : 0u;
}

/* ==================== Built-In Pure-C11 Syntax Highlighter ==================== */

static bool c11_is_keyword(const char *s, uint32_t len) {
    static const char *const k_kw[] = {
        "auto", "break", "case", "const", "continue", "default", "do", "else",
        "enum", "extern", "for", "goto", "if", "inline", "register", "restrict",
        "return", "sizeof", "static", "struct", "switch", "typedef", "union",
        "volatile", "while", "_Alignas", "_Alignof", "_Atomic", "_Bool",
        "_Complex", "_Generic", "_Imaginary", "_Noreturn", "_Static_assert",
        "_Thread_local", "true", "false", "NULL"
    };
    for (size_t i = 0u; i < sizeof(k_kw) / sizeof(k_kw[0]); i++) {
        if (strlen(k_kw[i]) == len && memcmp(k_kw[i], s, len) == 0) return true;
    }
    return false;
}

static bool c11_is_type(const char *s, uint32_t len) {
    static const char *const k_ty[] = {
        "void", "bool", "char", "short", "int", "long", "float", "double",
        "signed", "unsigned", "size_t", "ssize_t", "ptrdiff_t", "intptr_t",
        "uintptr_t", "int8_t", "int16_t", "int32_t", "int64_t",
        "uint8_t", "uint16_t", "uint32_t", "uint64_t"
    };
    for (size_t i = 0u; i < sizeof(k_ty) / sizeof(k_ty[0]); i++) {
        if (strlen(k_ty[i]) == len && memcmp(k_ty[i], s, len) == 0) return true;
    }
    if (len >= 3u && s[len - 2u] == '_' && s[len - 1u] == 't') return true;
    return false;
}

static void push_syn_span(ig_text_span_t *out, uint32_t *cnt, uint32_t max_spans,
                          uint32_t start, uint32_t len, ig_rgba_t color, bool bold, bool italic) {
    if (!out || !cnt || *cnt >= max_spans || len == 0u) return;
    ig_text_span_t *sp = &out[(*cnt)++];
    memset(sp, 0, sizeof(*sp));
    sp->start     = start;
    sp->len       = len;
    sp->fg_tok    = IG_TOK_NONE;
    sp->fg_color  = color;
    sp->bold      = bold;
    sp->italic    = italic;
    sp->monospace = true;
}

static uint32_t ig_syntax_c11_line(const ig_tokens_t *tok,
                                    const char *line, uint32_t len,
                                    bool in_block_comment, bool *out_in_block_comment,
                                    ig_text_span_t *out_spans, uint32_t max_spans, void *ud) {
    (void)ud;
    if (out_in_block_comment) *out_in_block_comment = in_block_comment;
    if (!line || len == 0u || !out_spans || max_spans == 0u) return 0u;

    /* WCAG 2.2 AA+ verified syntax token palette derived from active theme */
    bool dark = tok ? tok->is_dark : true;
    ig_rgba_t bg = tok ? (dark ? tok->surface_card : tok->surface_popover)
                        : ig_rgba_hex("#151a24", 1.0f);
    bg.a = 1.0f;

    /* Calm Stonebreak Core syntax palette (WCAG 2.2 AA+ >= 5.0:1 in Dark & Light) */
    ig_rgba_t c_kw   = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#e89d72", 1.0f) : ig_rgba_hex("#b45309", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_ty   = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#5cc8f5", 1.0f) : ig_rgba_hex("#0369a1", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_pp   = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#f2a879", 1.0f) : ig_rgba_hex("#b45309", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_str  = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#7dd3fc", 1.0f) : ig_rgba_hex("#0284c7", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_num  = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#f5bc89", 1.0f) : ig_rgba_hex("#9a3412", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_cmt  = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#7a8699", 1.0f) : ig_rgba_hex("#64748b", 1.0f), bg, NULL, 4.8f);
    ig_rgba_t c_punc = tok ? tok->fg_secondary : ig_rgba_hex("#cbd5e1", 1.0f);

    uint32_t cnt = 0u;
    uint32_t i   = 0u;

    /* Continue active multi-line block comment */
    if (in_block_comment) {
        uint32_t s = 0u;
        while (i + 1u < len && !(line[i] == '*' && line[i + 1u] == '/')) i++;
        if (i + 1u < len && line[i] == '*' && line[i + 1u] == '/') {
            i += 2u;
            in_block_comment = false;
        } else {
            i = len;
        }
        push_syn_span(out_spans, &cnt, max_spans, s, i - s, c_cmt, false, true);
    }

    /* Check leading preprocessor directive */
    uint32_t first_nb = i;
    while (first_nb < len && (line[first_nb] == ' ' || line[first_nb] == '\t')) first_nb++;
    if (!in_block_comment && first_nb < len && line[first_nb] == '#' && i == 0u) {
        i = first_nb;
        uint32_t ps = i++;
        while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_')) i++;
        push_syn_span(out_spans, &cnt, max_spans, ps, i - ps, c_pp, true, false);
        /* Highlight <header.h> on #include lines */
        while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
        if (i < len && line[i] == '<') {
            uint32_t hs = i++;
            while (i < len && line[i] != '>') i++;
            if (i < len) i++;
            push_syn_span(out_spans, &cnt, max_spans, hs, i - hs, c_str, false, false);
        }
    }

    while (i < len && cnt < max_spans) {
        char ch = line[i];
        if (ch == ' ' || ch == '\t' || ch == '\r') { i++; continue; }

        /* Line comment */
        if (ch == '/' && i + 1u < len && line[i + 1u] == '/') {
            push_syn_span(out_spans, &cnt, max_spans, i, len - i, c_cmt, false, true);
            break;
        }

        /* Block comment */
        if (ch == '/' && i + 1u < len && line[i + 1u] == '*') {
            uint32_t cs = i;
            i += 2u;
            bool closed = false;
            while (i + 1u < len) {
                if (line[i] == '*' && line[i + 1u] == '/') { i += 2u; closed = true; break; }
                i++;
            }
            if (!closed) { i = len; in_block_comment = true; }
            push_syn_span(out_spans, &cnt, max_spans, cs, i - cs, c_cmt, false, true);
            continue;
        }

        /* String or char literal */
        if (ch == '"' || ch == '\'') {
            uint32_t ss = i++;
            while (i < len) {
                if (line[i] == '\\' && i + 1u < len) { i += 2u; continue; }
                if (line[i] == ch) { i++; break; }
                i++;
            }
            push_syn_span(out_spans, &cnt, max_spans, ss, i - ss, c_str, false, false);
            continue;
        }

        /* Number literal */
        if (isdigit((unsigned char)ch) || (ch == '.' && i + 1u < len && isdigit((unsigned char)line[i + 1u]))) {
            uint32_t ns = i++;
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '.' || line[i] == '_')) i++;
            push_syn_span(out_spans, &cnt, max_spans, ns, i - ns, c_num, false, false);
            continue;
        }

        /* Identifier / Keyword / Type */
        if (isalpha((unsigned char)ch) || ch == '_') {
            uint32_t is = i++;
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_')) i++;
            uint32_t ilen = i - is;
            if (c11_is_keyword(line + is, ilen)) {
                push_syn_span(out_spans, &cnt, max_spans, is, ilen, c_kw, true, false);
            } else if (c11_is_type(line + is, ilen)) {
                push_syn_span(out_spans, &cnt, max_spans, is, ilen, c_ty, false, false);
            }
            continue;
        }

        /* Punctuation / Operator */
        uint32_t ps = i++;
        while (i < len && !isalnum((unsigned char)line[i]) && line[i] != '_' &&
               line[i] != ' ' && line[i] != '\t' && line[i] != '"' && line[i] != '\'' &&
               !(line[i] == '/' && i + 1u < len && (line[i + 1u] == '/' || line[i + 1u] == '*'))) {
            i++;
        }
        push_syn_span(out_spans, &cnt, max_spans, ps, i - ps, c_punc, false, false);
    }

    if (out_in_block_comment) *out_in_block_comment = in_block_comment;
    return cnt;
}

/* Built-in WCAG 2.2 AA+ JSON Syntax Highlighter */
static uint32_t ig_syntax_json_line(const ig_tokens_t *tok,
                                     const char *line, uint32_t len,
                                     bool in_block_state, bool *out_in_block_state,
                                     ig_text_span_t *out_spans, uint32_t max_spans, void *ud) {
    (void)ud;
    if (out_in_block_state) *out_in_block_state = in_block_state;
    if (!line || len == 0u || !out_spans || max_spans == 0u) return 0u;

    bool dark = tok ? tok->is_dark : true;
    ig_rgba_t bg = tok ? (dark ? tok->surface_card : tok->surface_popover)
                        : ig_rgba_hex("#151a24", 1.0f);
    bg.a = 1.0f;

    ig_rgba_t c_key  = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#5cc8f5", 1.0f) : ig_rgba_hex("#0369a1", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_str  = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#7dd3fc", 1.0f) : ig_rgba_hex("#0284c7", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_num  = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#f2a879", 1.0f) : ig_rgba_hex("#b45309", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_kw   = ig_wcag_adapt_fg(dark ? ig_rgba_hex("#e89d72", 1.0f) : ig_rgba_hex("#9a3412", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_punc = tok ? tok->fg_secondary : ig_rgba_hex("#cbd5e1", 1.0f);

    uint32_t cnt = 0u;
    uint32_t i   = 0u;
    while (i < len && cnt < max_spans) {
        char ch = line[i];
        if (ch == ' ' || ch == '\t' || ch == '\r') { i++; continue; }

        if (ch == '"') {
            uint32_t ss = i++;
            while (i < len) {
                if (line[i] == '\\' && i + 1u < len) { i += 2u; continue; }
                if (line[i] == '"') { i++; break; }
                i++;
            }
            /* Look ahead past whitespace for ':' -> JSON property key */
            uint32_t la = i;
            while (la < len && (line[la] == ' ' || line[la] == '\t')) la++;
            bool is_key = (la < len && line[la] == ':');
            push_syn_span(out_spans, &cnt, max_spans, ss, i - ss, is_key ? c_key : c_str, is_key, false);
            continue;
        }

        if (isdigit((unsigned char)ch) || (ch == '-' && i + 1u < len && isdigit((unsigned char)line[i + 1u]))) {
            uint32_t ns = i++;
            while (i < len && (isdigit((unsigned char)line[i]) || line[i] == '.' ||
                               line[i] == 'e' || line[i] == 'E' || line[i] == '+' || line[i] == '-')) {
                i++;
            }
            push_syn_span(out_spans, &cnt, max_spans, ns, i - ns, c_num, false, false);
            continue;
        }

        if (isalpha((unsigned char)ch)) {
            uint32_t is = i++;
            while (i < len && isalpha((unsigned char)line[i])) i++;
            uint32_t ilen = i - is;
            if ((ilen == 4u && (memcmp(line + is, "true", 4u) == 0 || memcmp(line + is, "null", 4u) == 0)) ||
                (ilen == 5u && memcmp(line + is, "false", 5u) == 0)) {
                push_syn_span(out_spans, &cnt, max_spans, is, ilen, c_kw, true, false);
            }
            continue;
        }

        uint32_t ps = i++;
        while (i < len && (line[i] == '{' || line[i] == '}' || line[i] == '[' ||
                           line[i] == ']' || line[i] == ':' || line[i] == ',')) {
            i++;
        }
        push_syn_span(out_spans, &cnt, max_spans, ps, i - ps, c_punc, false, false);
    }
    return cnt;
}

/* Built-in WCAG 2.2 AA+ Shell / Bash Syntax Highlighter ("sh", "bash", "shell", "zsh") */
static bool sh_is_op_char(char ch) {
    return ch == '&' || ch == '|' || ch == ';' || ch == '>' || ch == '<' ||
           ch == '\\' || ch == '=';
}

static uint32_t ig_syntax_sh_line(const ig_tokens_t *tok,
                                   const char *line, uint32_t len,
                                   bool in_block_state, bool *out_in_block_state,
                                   ig_text_span_t *out_spans, uint32_t max_spans, void *ud) {
    (void)ud;
    if (out_in_block_state) *out_in_block_state = in_block_state;
    if (!line || len == 0u || !out_spans || max_spans == 0u) return 0u;

    /* Adapt against the tighter surface so contrast stays >= 4.8:1 on base, card & recessed Light well */
    bool dark = tok ? tok->is_dark : true;
    ig_rgba_t bg = tok ? (dark ? tok->surface_card : tok->surface_popover)
                        : ig_rgba_hex("#151a24", 1.0f);
    bg.a = 1.0f;

    ig_rgba_t c_cmd = ig_wcag_adapt_fg(
        dark ? ig_rgba_hex("#f2a879", 1.0f) : ig_rgba_hex("#b45309", 1.0f),
        bg, NULL, 5.0f);
    ig_rgba_t c_flag = ig_wcag_adapt_fg(
        dark ? ig_rgba_hex("#5cc8f5", 1.0f) : ig_rgba_hex("#0369a1", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_str = ig_wcag_adapt_fg(
        dark ? ig_rgba_hex("#7dd3fc", 1.0f) : ig_rgba_hex("#0284c7", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_op = ig_wcag_adapt_fg(
        dark ? ig_rgba_hex("#cbd5e1", 1.0f) : ig_rgba_hex("#334155", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_var = ig_wcag_adapt_fg(
        dark ? ig_rgba_hex("#f5bc89", 1.0f) : ig_rgba_hex("#9a3412", 1.0f), bg, NULL, 5.0f);
    ig_rgba_t c_cmt = ig_wcag_adapt_fg(
        dark ? ig_rgba_hex("#7a8699", 1.0f) : ig_rgba_hex("#64748b", 1.0f), bg, NULL, 4.8f);
    ig_rgba_t c_prompt = tok ? tok->fg_tertiary : c_cmt;

    uint32_t cnt = 0u;
    uint32_t i   = 0u;

    /* Continue open multi-line single-quoted string from previous line */
    if (in_block_state) {
        uint32_t ss = 0u;
        while (i < len && line[i] != '\'') i++;
        if (i < len && line[i] == '\'') {
            i++;
            in_block_state = false;
        }
        push_syn_span(out_spans, &cnt, max_spans, ss, i - ss, c_str, false, false);
    }

    bool expect_cmd = !in_block_state;

    /* Leading shell prompt '$' followed by whitespace */
    if (!in_block_state) {
        uint32_t nb = i;
        while (nb < len && (line[nb] == ' ' || line[nb] == '\t')) nb++;
        if (nb < len && line[nb] == '$' &&
            (nb + 1u == len || line[nb + 1u] == ' ' || line[nb + 1u] == '\t')) {
            push_syn_span(out_spans, &cnt, max_spans, nb, 1u, c_prompt, false, false);
            i = nb + 1u;
        }
    }

    while (i < len && cnt < max_spans) {
        char ch = line[i];
        if (ch == ' ' || ch == '\t' || ch == '\r') { i++; continue; }

        /* Comment (# at start of token / line) */
        if (ch == '#') {
            push_syn_span(out_spans, &cnt, max_spans, i, len - i, c_cmt, false, true);
            break;
        }

        /* Double-quoted or single-quoted string */
        if (ch == '"' || ch == '\'') {
            uint32_t ss = i++;
            bool closed = false;
            while (i < len) {
                if (ch == '"' && line[i] == '\\' && i + 1u < len) { i += 2u; continue; }
                if (line[i] == ch) { i++; closed = true; break; }
                i++;
            }
            if (!closed && ch == '\'') in_block_state = true;
            push_syn_span(out_spans, &cnt, max_spans, ss, i - ss, c_str, false, false);
            expect_cmd = false;
            continue;
        }

        /* Variable expansion ($VAR, ${VAR}) */
        if (ch == '$' && i + 1u < len &&
            (isalpha((unsigned char)line[i + 1u]) || line[i + 1u] == '_' || line[i + 1u] == '{')) {
            uint32_t vs = i++;
            if (line[i] == '{') {
                while (i < len && line[i] != '}') i++;
                if (i < len) i++;
            } else {
                while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_')) i++;
            }
            push_syn_span(out_spans, &cnt, max_spans, vs, i - vs, c_var, false, false);
            expect_cmd = false;
            continue;
        }

        /* Shell operators (&&, ||, |, ;, >>, >, <, \, &, =) */
        if (sh_is_op_char(ch)) {
            uint32_t os = i;
            bool next_is_cmd = false;
            if ((ch == '&' || ch == '|') && i + 1u < len && line[i + 1u] == ch) {
                i += 2u;
                next_is_cmd = true;
            } else if ((ch == '>' || ch == '<') && i + 1u < len && line[i + 1u] == ch) {
                i += 2u;
            } else {
                i++;
                if (ch == '|' || ch == ';') next_is_cmd = true;
            }
            push_syn_span(out_spans, &cnt, max_spans, os, i - os, c_op, false, false);
            if (next_is_cmd) expect_cmd = true;
            continue;
        }

        /* Command-line flags (--foo, -j, -C) */
        if (ch == '-' && i + 1u < len && line[i + 1u] != ' ' && line[i + 1u] != '\t') {
            uint32_t fs = i++;
            while (i < len && line[i] != ' ' && line[i] != '\t' && line[i] != '\r' &&
                   !sh_is_op_char(line[i]) && line[i] != '"' && line[i] != '\'') {
                i++;
            }
            push_syn_span(out_spans, &cnt, max_spans, fs, i - fs, c_flag, false, false);
            expect_cmd = false;
            continue;
        }

        /* Regular word (binary/command name, env assignment, or argument) */
        uint32_t ws = i;
        while (i < len && line[i] != ' ' && line[i] != '\t' && line[i] != '\r' &&
               !sh_is_op_char(line[i]) && line[i] != '"' && line[i] != '\'') {
            i++;
        }
        if (i == ws) { i++; continue; }

        if (i < len && line[i] == '=' && expect_cmd) {
            /* Environment variable prefix: VAR=value cmd */
            push_syn_span(out_spans, &cnt, max_spans, ws, i - ws, c_var, false, false);
        } else if (expect_cmd) {
            push_syn_span(out_spans, &cnt, max_spans, ws, i - ws, c_cmd, true, false);
            expect_cmd = false;
        }
    }

    if (out_in_block_state) *out_in_block_state = in_block_state;
    return cnt;
}

#define IG_SYNTAX_MAX_LANGS 64u

typedef struct {
    char          name[32];
    ig_syntax_fn fn;
    void         *ud;
} ig_syntax_entry_t;

static ig_syntax_entry_t g_syntax_langs[IG_SYNTAX_MAX_LANGS];
static uint32_t           g_syntax_lang_count = 0u;

static bool syn_name_eq_ci(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

bool ig_syntax_register_lang(const char *name, ig_syntax_fn fn, void *ud) {
    if (!name || !name[0] || !fn) return false;
    for (uint32_t i = 0u; i < g_syntax_lang_count; i++) {
        if (syn_name_eq_ci(g_syntax_langs[i].name, name)) {
            g_syntax_langs[i].fn = fn;
            g_syntax_langs[i].ud = ud;
            return true;
        }
    }
    if (g_syntax_lang_count >= IG_SYNTAX_MAX_LANGS) return false;
    ig_syntax_entry_t *e = &g_syntax_langs[g_syntax_lang_count++];
    size_t n = strlen(name);
    if (n >= sizeof(e->name)) n = sizeof(e->name) - 1u;
    memcpy(e->name, name, n);
    e->name[n] = '\0';
    e->fn = fn;
    e->ud = ud;
    return true;
}

uint32_t ig_syntax_highlight_line_by_name(const ig_tokens_t *tok, const char *lang_name,
                                           const char *line, uint32_t len,
                                           bool in_block_state, bool *out_in_block_state,
                                           ig_text_span_t *out_spans, uint32_t max_spans) {
    if (out_in_block_state) *out_in_block_state = in_block_state;
    if (!lang_name || !lang_name[0] || !line || len == 0u || !out_spans || max_spans == 0u) return 0u;
    for (uint32_t i = 0u; i < g_syntax_lang_count; i++) {
        if (syn_name_eq_ci(g_syntax_langs[i].name, lang_name) && g_syntax_langs[i].fn) {
            return g_syntax_langs[i].fn(tok, line, len, in_block_state, out_in_block_state,
                                        out_spans, max_spans, g_syntax_langs[i].ud);
        }
    }
    if (syn_name_eq_ci(lang_name, "c11") || syn_name_eq_ci(lang_name, "c")) {
        return ig_syntax_c11_line(tok, line, len, in_block_state, out_in_block_state, out_spans, max_spans, NULL);
    }
    if (syn_name_eq_ci(lang_name, "json")) {
        return ig_syntax_json_line(tok, line, len, in_block_state, out_in_block_state, out_spans, max_spans, NULL);
    }
    if (syn_name_eq_ci(lang_name, "sh") || syn_name_eq_ci(lang_name, "bash") ||
        syn_name_eq_ci(lang_name, "shell") || syn_name_eq_ci(lang_name, "zsh")) {
        return ig_syntax_sh_line(tok, line, len, in_block_state, out_in_block_state, out_spans, max_spans, NULL);
    }
    return 0u;
}

uint32_t ig_syntax_highlight_line(const ig_tokens_t *tok, ig_lang_t lang,
                                   const char *line, uint32_t len,
                                   bool in_block_comment, bool *out_in_block_comment,
                                   ig_text_span_t *out_spans, uint32_t max_spans) {
    if (out_in_block_comment) *out_in_block_comment = in_block_comment;
    if (lang == IG_LANG_C11) {
        return ig_syntax_highlight_line_by_name(tok, "c11", line, len,
                                                 in_block_comment, out_in_block_comment, out_spans, max_spans);
    }
    if (lang == IG_LANG_JSON) {
        return ig_syntax_highlight_line_by_name(tok, "json", line, len,
                                                 in_block_comment, out_in_block_comment, out_spans, max_spans);
    }
    if (lang == IG_LANG_SH) {
        return ig_syntax_highlight_line_by_name(tok, "sh", line, len,
                                                 in_block_comment, out_in_block_comment, out_spans, max_spans);
    }
    return 0u;
}

/* ==================== Shared Text Measurement & Editing Helpers ==================== */

static float doc_measure_prefix(ig_ctx_t *ctx, const char *s, size_t len, float font_px, bool mono) {
    return ig_measure_advance_px(ctx, s, len, font_px, mono);
}

static uint32_t doc_x_to_line_offset(ig_ctx_t *ctx, const char *line, uint32_t line_len,
                                     float local_x, float font_px, bool mono) {
    if (local_x <= 0.0f || line_len == 0u) return 0u;
    uint32_t best_off = 0u;
    float best_dist = local_x;
    uint32_t i = 0u;
    while (i < line_len) {
        i++;
        while (i < line_len && is_utf8_cont((uint8_t)line[i])) i++;
        float w = doc_measure_prefix(ctx, line, i, font_px, mono);
        float d = fabsf(w - local_x);
        if (d < best_dist) {
            best_dist = d;
            best_off  = i;
        }
        if (w > local_x + font_px) break;
    }
    return best_off;
}

/* Common key-chord dispatcher shared by TextField and Code Editor */
static bool doc_handle_key_chord(ig_ctx_t *ctx, ig_doc_t doc, const ig_ev_t *ev,
                                 bool multiline, bool read_only, bool *out_mutated) {
    if (out_mutated) *out_mutated = false;
    bool shift   = (ev->mods & IG_MOD_SHIFT) != 0u;
    bool ctrl    = (ev->mods & IG_MOD_CTRL)  != 0u;
    bool alt     = (ev->mods & IG_MOD_ALT)   != 0u;
    bool super   = (ev->mods & IG_MOD_SUPER) != 0u;
    bool primary = ctrl || super;
    uint32_t k = ev->key;
    uint32_t ch = (k >= IG_KEY_CHAR) ? (k - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    if (primary && !alt) {
        if (ch == 'a') { ig_doc_select_all(ctx, doc); return true; }
        if (ch == 'c') { (void)ig_doc_copy(ctx, doc); return true; }
        if (ch == 'x' && !read_only) {
            if (ig_doc_cut(ctx, doc, ev->time_ms) && out_mutated) *out_mutated = true;
            return true;
        }
        if (ch == 'v' && !read_only) {
            if (ig_doc_paste(ctx, doc, ev->time_ms) && out_mutated) *out_mutated = true;
            return true;
        }
        if (ch == 'z' && !read_only) {
            bool ok = shift ? ig_doc_redo(ctx, doc) : ig_doc_undo(ctx, doc);
            if (ok && out_mutated) *out_mutated = true;
            return true;
        }
        if (ch == 'y' && !read_only) {
            if (ig_doc_redo(ctx, doc) && out_mutated) *out_mutated = true;
            return true;
        }
        if (multiline && !read_only && ch == ']') {
            uint32_t cur = ig_doc_cursor(ctx, doc);
            ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, doc, cur);
            uint32_t ls = 0u, le = 0u;
            if (ig_doc_line_range(ctx, doc, loc.line, &ls, &le)) {
                if (ig_doc_insert(ctx, doc, ls, "    ", 4u, ev->time_ms) && out_mutated) *out_mutated = true;
            }
            return true;
        }
        if (multiline && !read_only && ch == '[') {
            uint32_t cur = ig_doc_cursor(ctx, doc);
            ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, doc, cur);
            uint32_t ls = 0u, le = 0u;
            if (ig_doc_line_range(ctx, doc, loc.line, &ls, &le) && le > ls) {
                char lead[5];
                uint32_t max_rm = (le - ls) < 4u ? (le - ls) : 4u;
                uint32_t got = ig_doc_copy_range(ctx, doc, ls, max_rm, lead, sizeof(lead));
                uint32_t rm = 0u;
                if (got > 0u && lead[0] == '\t') {
                    rm = 1u;
                } else {
                    while (rm < got && lead[rm] == ' ') rm++;
                }
                if (rm > 0u && ig_doc_delete(ctx, doc, ls, rm, ev->time_ms) && out_mutated) *out_mutated = true;
            }
            return true;
        }
    }

    switch (k) {
        case IG_KEY_LEFT:
            if (super && !ctrl && !alt) ig_doc_move_home(ctx, doc, false, shift);
            else                        ig_doc_move_left(ctx, doc, ctrl || alt, shift);
            return true;
        case IG_KEY_RIGHT:
            if (super && !ctrl && !alt) ig_doc_move_end(ctx, doc, false, shift);
            else                        ig_doc_move_right(ctx, doc, ctrl || alt, shift);
            return true;
        case IG_KEY_HOME:
            ig_doc_move_home(ctx, doc, primary, shift);
            return true;
        case IG_KEY_END:
            ig_doc_move_end(ctx, doc, primary, shift);
            return true;
        case IG_KEY_UP:
            if (super && !ctrl && !alt) { ig_doc_move_home(ctx, doc, true, shift); return true; }
            if (multiline) { ig_doc_move_up(ctx, doc, shift); return true; }
            return false;
        case IG_KEY_DOWN:
            if (super && !ctrl && !alt) { ig_doc_move_end(ctx, doc, true, shift); return true; }
            if (multiline) { ig_doc_move_down(ctx, doc, shift); return true; }
            return false;
        case IG_KEY_PAGE_UP:
            if (multiline) {
                for (int i = 0; i < 12; i++) ig_doc_move_up(ctx, doc, shift);
                return true;
            }
            return false;
        case IG_KEY_PAGE_DOWN:
            if (multiline) {
                for (int i = 0; i < 12; i++) ig_doc_move_down(ctx, doc, shift);
                return true;
            }
            return false;
        case IG_KEY_BACKSPACE:
            if (!read_only && ig_doc_backspace(ctx, doc, ctrl || alt, ev->time_ms) && out_mutated) *out_mutated = true;
            return true;
        case IG_KEY_DELETE:
            if (!read_only && ig_doc_delete_forward(ctx, doc, ctrl || alt, ev->time_ms) && out_mutated) *out_mutated = true;
            return true;
        case IG_KEY_ENTER:
            if (multiline && !read_only) {
                if (ig_doc_insert_at_cursor(ctx, doc, "\n", 1u, ev->time_ms) && out_mutated) *out_mutated = true;
                return true;
            }
            return false;
        case IG_KEY_TAB:
            if (multiline && !read_only && !primary && !shift) {
                if (ig_doc_insert_at_cursor(ctx, doc, "    ", 4u, ev->time_ms) && out_mutated) *out_mutated = true;
                return true;
            }
            return false;
        default:
            return false;
    }
}

/* ==================== Retained Single-Line TextField ==================== */

typedef struct {
    ig_alloc_t        alloc;
    ig_ctx_t         *ctx;
    ig_node_t         box;
    ig_node_t         text_node;
    ig_node_t         sel_node;
    ig_node_t         caret_node;
    ig_doc_t          doc;
    bool               owns_doc;
    ig_sig_t          value_sig;
    char              *placeholder;
    bool               monospace;
    bool               disabled;
    bool               syncing_sig;
    bool               in_layout_sync;
    float              scroll_x;
    ig_text_change_fn on_change;
    ig_text_change_fn on_submit;
    ig_scope_t        owner_scope;
    uint32_t          debounce_ms;
    ig_timer_t        debounce_timer;
    bool              debounce_pending;
    void              *ud;
} ig_tf_rt_t;

static void ig_tf_debounce_fire(ig_ctx_t *ctx, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!ctx || !rt) return;
    rt->debounce_timer   = IG_TIMER_NULL;
    rt->debounce_pending = false;
    if (!ig_node_is_alive(ctx, rt->box) || !ig_doc_is_alive(ctx, rt->doc)) return;
    if (rt->on_change) rt->on_change(ctx, rt->doc, rt->ud);
}

static void ig_tf_flush_change(ig_ctx_t *ctx, ig_tf_rt_t *rt) {
    if (!ctx || !rt || !rt->debounce_pending) return;
    if (!ig_timer_is_null(rt->debounce_timer)) {
        ig_timer_cancel(ctx, rt->debounce_timer);
        rt->debounce_timer = IG_TIMER_NULL;
    }
    rt->debounce_pending = false;
    ig_node_t box        = rt->box;
    ig_doc_t doc         = rt->doc;
    ig_text_change_fn fn = rt->on_change;
    void *cb_ud          = rt->ud;
    if (fn && ig_node_is_alive(ctx, box) && ig_doc_is_alive(ctx, doc)) {
        fn(ctx, doc, cb_ud);
    }
}

static void ig_tf_cmenu_on_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!ctx || !rt) return;
    if (!ig_timer_is_null(rt->debounce_timer)) {
        ig_timer_cancel(ctx, rt->debounce_timer);
        rt->debounce_timer = IG_TIMER_NULL;
    }
    rt->debounce_pending = false;
    ig_text_change_fn fn = rt->on_change;
    void *cb_ud          = rt->ud;
    if (fn && ig_doc_is_alive(ctx, doc)) {
        fn(ctx, doc, cb_ud);
    }
}

static void ig_tf_emit_change(ig_ctx_t *ctx, ig_tf_rt_t *rt) {
    if (!ctx || !rt || !rt->on_change) return;
    if (rt->debounce_ms == 0u) {
        rt->on_change(ctx, rt->doc, rt->ud);
        return;
    }
    if (!ig_timer_is_null(rt->debounce_timer)) {
        ig_timer_cancel(ctx, rt->debounce_timer);
        rt->debounce_timer = IG_TIMER_NULL;
    }
    rt->debounce_pending = true;
    if (ig_scope_is_alive(ctx, rt->owner_scope)) {
        ig_scope_push(ctx, rt->owner_scope);
        rt->debounce_timer = ig_timer_after(ctx, (uint64_t)rt->debounce_ms, ig_tf_debounce_fire, rt);
        ig_scope_pop(ctx);
    } else {
        rt->debounce_timer = ig_timer_after(ctx, (uint64_t)rt->debounce_ms, ig_tf_debounce_fire, rt);
    }
}

static void ig_tf_cleanup(void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!rt) return;
    if (rt->ctx && rt->ctx->cmenu_doc_ud == rt) {
        rt->ctx->cmenu_doc_on_change = NULL;
        rt->ctx->cmenu_doc_ud        = NULL;
    }
    if (!ig_timer_is_null(rt->debounce_timer)) {
        ig_timer_cancel(rt->ctx, rt->debounce_timer);
        rt->debounce_timer = IG_TIMER_NULL;
    }
    rt->debounce_pending = false;
    if (rt->owns_doc && !ig_doc_is_null(rt->doc)) {
        ig_doc_destroy(rt->ctx, rt->doc);
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->placeholder);
    ig_mem_free(&a, rt);
}

static void ig_tf_sync_view(ig_ctx_t *ctx, ig_tf_rt_t *rt) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->box)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = rt->monospace ? tok->fs_code : tok->fs_body;

    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);

    uint32_t pre_cur = 0u;
    const char *pre = ig_doc_preedit(ctx, rt->doc, &pre_cur);
    size_t pre_len  = pre ? strlen(pre) : 0u;
    uint32_t cur    = ig_doc_cursor(ctx, rt->doc);
    uint32_t lo = 0u, hi = 0u;
    ig_doc_get_selection(ctx, rt->doc, &lo, &hi);
    bool focused = ig_node_eq(ig_focus_get(ctx), rt->box);
    {
        uint32_t bidx = 0u;
        if (ig_node_resolve(ctx, rt->box, &bidx)) {
            uint8_t want_bd = (uint8_t)(focused ? IG_TOK_ACCENT_FG : IG_TOK_BORDER_SUBTLE);
            float   want_bw = focused ? 1.5f : 1.0f;
            if (ctx->nodes.style_hot[bidx].border_tok != want_bd ||
                fabsf(ctx->nodes.style_hot[bidx].border_w - want_bw) > 0.01f) {
                ctx->nodes.style_hot[bidx].border_tok = want_bd;
                ctx->nodes.style_hot[bidx].border_w   = want_bw;
                ig_node_mark_dirty(ctx, rt->box, IG_DIRTY_PAINT);
            }
        }
    }

    /* Render placeholder when empty and no preedit; also measure total_w & caret_x on exact rendered string */
    float total_w = 0.0f;
    float caret_x = 0.0f;
    if (txt.len == 0u && pre_len == 0u) {
        const char *ph = rt->placeholder ? rt->placeholder : "";
        ig_node_set_text_style(ctx, rt->text_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text(ctx, rt->text_node, ph);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_PLACEHOLDER, true);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_INPUT_FIXED, false);
        ig_node_set_text_spans(ctx, rt->text_node, NULL, 0u);
    } else if (pre_len > 0u) {
        ig_str_buf_t vis;
        ig_str_buf_init(&vis, ctx->alloc);
        uint32_t ins = cur <= txt.len ? cur : (uint32_t)txt.len;
        if (ins > 0u) ig_str_buf_append(&vis, txt.data, ins);
        ig_str_buf_append(&vis, pre, pre_len);
        if (ins < txt.len) ig_str_buf_append(&vis, txt.data + ins, txt.len - ins);
        ig_node_set_text_style(ctx, rt->text_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_n(ctx, rt->text_node, vis.data, vis.len);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_PLACEHOLDER, false);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_INPUT_FIXED, rt->disabled);
        ig_text_span_t sp;
        memset(&sp, 0, sizeof(sp));
        sp.start     = ins;
        sp.len       = (uint32_t)pre_len;
        sp.fg_tok    = IG_TOK_ACCENT_FG;
        sp.underline = true;
        sp.monospace = rt->monospace;
        ig_node_set_text_spans(ctx, rt->text_node, &sp, 1u);
        uint32_t pre_adv = pre_cur <= pre_len ? pre_cur : (uint32_t)pre_len;
        total_w = doc_measure_prefix(ctx, vis.data, vis.len, fpx, rt->monospace);
        caret_x = doc_measure_prefix(ctx, vis.data, ins + pre_adv, fpx, rt->monospace);
        ig_str_buf_free(&vis);
    } else {
        ig_node_set_text_style(ctx, rt->text_node, rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
                                IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_n(ctx, rt->text_node, txt.data, txt.len);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_PLACEHOLDER, false);
        ig_node_set_text_dyn_flag(ctx, rt->text_node, IG_TEXT_DYN_INPUT_FIXED, rt->disabled);
        ig_node_set_text_spans(ctx, rt->text_node, NULL, 0u);
        total_w = doc_measure_prefix(ctx, txt.data, txt.len, fpx, rt->monospace);
        caret_x = (cur >= txt.len)
                ? total_w
                : doc_measure_prefix(ctx, txt.data, cur, fpx, rt->monospace);
    }

    float pad_x = tok->rem_px * 0.65f;
    ig_rect_t brect = ig_node_rect(ctx, rt->box);
    float box_w = brect.w;
    float box_h = brect.h;
    float caret_h = ceilf(fmaxf(fpx * 1.25f, tok->rem_px * 1.35f));
    float caret_y = (box_h > caret_h + 2.0f) ? floorf((box_h - caret_h) * 0.5f) : 4.0f;

    float sx = rt->scroll_x;
    {
        uint32_t bidx = 0u;
        if (ig_node_resolve(ctx, rt->box, &bidx)) {
            sx = ctx->nodes.layout_out[bidx].scroll_x;
        }
    }
    if (box_w > pad_x * 2.0f + 4.0f) {
        float inner_w     = box_w - pad_x * 2.0f;
        float caret_guard = 3.0f;
        float max_scroll  = total_w + caret_guard - inner_w;
        if (max_scroll < 0.0f) max_scroll = 0.0f;
        if (sx > max_scroll) sx = max_scroll;
        if (caret_x - sx > inner_w - caret_guard) {
            sx = caret_x - (inner_w - caret_guard);
        }
        if (caret_x - sx < 0.0f) {
            float peek = fminf(24.0f, inner_w * 0.2f);
            sx = caret_x > peek ? (caret_x - peek) : 0.0f;
        }
        if (sx > max_scroll) sx = max_scroll;
        if (sx < 0.0f)       sx = 0.0f;
    } else {
        sx = 0.0f;
    }
    rt->scroll_x = sx;
    ig_node_set_scroll(ctx, rt->box, sx, 0.0f);

    /* Selection highlight rect (vertically centered with half-leading text) */
    uint32_t sidx = 0u;
    if (ig_node_resolve(ctx, rt->sel_node, &sidx)) {
        if (focused && hi > lo) {
            float x0  = doc_measure_prefix(ctx, txt.data, lo, fpx, rt->monospace);
            float x1  = doc_measure_prefix(ctx, txt.data, hi, fpx, rt->monospace);
            float sx0 = pad_x + x0;
            float sx1 = pad_x + x1;
            ig_layout_hot_t *sli = &ctx->nodes.layout_hot[sidx];
            ig_layout_ext_t *slx = ig_node_layout_ext_ensure(ctx, sidx);
            sli->display = (uint8_t)IG_DISPLAY_FLEX;
            if (slx) {
                slx->inset_x = ig_px(sx0);
                slx->inset_y = ig_px(caret_y);
            }
            ig_lh_set_w(sli, ig_px(fmaxf(4.0f, sx1 - sx0)));
            ig_lh_set_h(sli, ig_px(caret_h));
            ig_node_mark_dirty(ctx, rt->sel_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        } else {
            ig_node_set_display(ctx, rt->sel_node, IG_DISPLAY_NONE);
        }
    }

    /* Crisp constant-width analytical SDF caret bar centered on exact character boundary */
    uint32_t cidx = 0u;
    if (ig_node_resolve(ctx, rt->caret_node, &cidx)) {
        if (focused && !rt->disabled) {
            ctx->ime_caret_node = rt->caret_node;
            float bx = pad_x + caret_x - 0.8f;
            if (bx < pad_x - 0.8f) bx = pad_x - 0.8f;
            ig_layout_hot_t *cli = &ctx->nodes.layout_hot[cidx];
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cidx);
            cli->display = (uint8_t)IG_DISPLAY_FLEX;
            if (clx) {
                clx->inset_x = ig_px(bx);
                clx->inset_y = ig_px(caret_y);
            }
            ig_lh_set_w(cli, ig_px(1.6f));
            ig_lh_set_h(cli, ig_px(caret_h));
            ig_node_mark_dirty(ctx, rt->caret_node, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        } else {
            ig_node_set_display(ctx, rt->caret_node, IG_DISPLAY_NONE);
        }
    }

    ig_a11y_set_value_str(ctx, rt->box, ig_str_buf_cstr(&txt));
    if (!ig_sig_is_null(rt->value_sig) && !rt->syncing_sig) {
        rt->syncing_sig = true;
        ig_sig_set_str(ctx, rt->value_sig, ig_str_buf_cstr(&txt));
        rt->syncing_sig = false;
    }
    ig_str_buf_free(&txt);
}

static void ig_tf_doc_effect(ig_ctx_t *ctx, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ig_tf_sync_view(ctx, rt);
}

static void ig_tf_sig_effect(ig_ctx_t *ctx, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (ig_sig_is_null(rt->value_sig)) return;
    const char *sv = ig_sig_get_str(ctx, rt->value_sig);
    if (rt->syncing_sig || !sv) return;
    ig_str_buf_t cur;
    ig_str_buf_init(&cur, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &cur);
    if (strcmp(ig_str_buf_cstr(&cur), sv) != 0) {
        rt->syncing_sig = true;
        ig_doc_set_text(ctx, rt->doc, sv, strlen(sv));
        rt->syncing_sig = false;
    }
    ig_str_buf_free(&cur);
}

static uint32_t ig_tf_hit_pos(ig_ctx_t *ctx, ig_tf_rt_t *rt, float world_x) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = rt->monospace ? tok->fs_code : tok->fs_body;
    ig_rect_t r = ig_node_rect(ctx, rt->box);
    float pad_x = tok->rem_px * 0.65f;
    float sx = rt->scroll_x;
    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, rt->box, &bidx)) {
        sx = ctx->nodes.layout_out[bidx].scroll_x;
    }
    float lx = (world_x - r.x) + sx - pad_x;
    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ctx->alloc);
    (void)ig_doc_get_text(ctx, rt->doc, &txt);
    uint32_t pos = doc_x_to_line_offset(ctx, txt.data, (uint32_t)txt.len, lx, fpx, rt->monospace);
    ig_str_buf_free(&txt);
    return pos;
}

static void ig_tf_on_down(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled || ev->button != 0u) return;
    ig_focus_set(ev->ctx, rt->box);
    ig_pointer_capture(ev->ctx, rt->box);
    uint32_t pos = ig_tf_hit_pos(ev->ctx, rt, ev->x);
    if (ev->click_count >= 3u)      ig_doc_select_all(ev->ctx, rt->doc);
    else if (ev->click_count == 2u) ig_doc_select_word_at(ev->ctx, rt->doc, pos);
    else                            ig_doc_set_cursor(ev->ctx, rt->doc, pos, (ev->mods & IG_MOD_SHIFT) != 0u);
    ev->stop_propagation = true;
}

static void ig_tf_on_move(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->box)) {
        uint32_t pos = ig_tf_hit_pos(ev->ctx, rt, ev->x);
        ig_doc_set_cursor(ev->ctx, rt->doc, pos, true);
    }
}

static void ig_tf_on_up(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->box)) {
        ig_pointer_release(ev->ctx);
    }
}

static void ig_tf_on_dbl(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    uint32_t pos = ig_tf_hit_pos(ev->ctx, rt, ev->x);
    ig_doc_select_word_at(ev->ctx, rt->doc, pos);
}

static void ig_tf_on_triple(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    ig_doc_select_all(ev->ctx, rt->doc);
}

static void ig_tf_on_key(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    if (ev->key == IG_KEY_ESCAPE) {
        ig_doc_clear_preedit(ev->ctx, rt->doc);
        ig_focus_clear(ev->ctx);
        ev->prevent_default = true;
        return;
    }
    if (ev->key == IG_KEY_ENTER) {
        ig_ctx_t *ctx        = ev->ctx;
        ig_node_t box        = rt->box;
        ig_doc_t doc         = rt->doc;
        ig_text_change_fn fn = rt->on_submit;
        void *cb_ud          = rt->ud;
        ig_tf_flush_change(ctx, rt);
        if (fn && ig_node_is_alive(ctx, box) && ig_doc_is_alive(ctx, doc)) {
            fn(ctx, doc, cb_ud);
        }
        ev->prevent_default = true;
        return;
    }
    bool mutated = false;
    if (doc_handle_key_chord(ev->ctx, rt->doc, ev, false, rt->disabled, &mutated)) {
        ev->prevent_default = true;
        if (mutated) ig_tf_emit_change(ev->ctx, rt);
    }
}

static void ig_tf_on_text(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled || !ev->text[0]) return;
    /* Strip newlines in single-line TextField using dynamic ig_str_buf_t (no 31-byte truncation!) */
    ig_str_buf_t clean;
    ig_str_buf_init(&clean, ev->ctx->alloc);
    for (size_t i = 0u; ev->text[i] != '\0'; i++) {
        if (ev->text[i] != '\n' && ev->text[i] != '\r') {
            (void)ig_str_buf_append(&clean, &ev->text[i], 1u);
        }
    }
    if (clean.len > 0u) {
        ig_doc_commit_preedit(ev->ctx, rt->doc, ig_str_buf_cstr(&clean), ev->time_ms);
        ig_tf_emit_change(ev->ctx, rt);
        ev->prevent_default = true;
    }
    ig_str_buf_free(&clean);
}

static void ig_tf_on_ime(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (rt->disabled) return;
    if (ev->type == IG_EV_IME_DELETE_SURROUNDING) {
        if (ig_doc_delete_surrounding(ev->ctx, rt->doc, ev->ime_del_before, ev->ime_del_after, ev->time_ms)) {
            ig_tf_emit_change(ev->ctx, rt);
        }
    } else {
        ig_doc_set_preedit(ev->ctx, rt->doc, ev->ime_preedit, ev->ime_cursor);
    }
    ev->prevent_default = true;
}

static void ig_tf_on_context_menu(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!rt || rt->disabled || ev->prevent_default) return;
    ig_focus_set(ev->ctx, rt->box);
    ig_text_change_fn cm_cb = rt->on_change ? ig_tf_cmenu_on_change : NULL;
    void *cm_ud             = rt->on_change ? (void *)rt : NULL;
    if (ig_default_context_menu_for_doc(ev->ctx, ev->win, ev->x, ev->y, rt->doc,
                                        rt->disabled, cm_cb, cm_ud)) {
        ev->prevent_default = true;
    }
}

static void ig_tf_on_focus_blur(ig_ev_t *ev, void *ud) {
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    ig_ctx_t *ctx  = ev->ctx;
    ig_node_t box  = rt->box;
    if (ev->type == IG_EV_BLUR) {
        ig_doc_clear_preedit(ctx, rt->doc);
        ig_tf_flush_change(ctx, rt);
        if (!ig_node_is_alive(ctx, box)) return;
    }
    ig_tf_sync_view(ctx, rt);
}

static void ig_tf_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node; (void)rect;
    ig_tf_rt_t *rt = (ig_tf_rt_t *)ud;
    if (!rt || rt->in_layout_sync) return;
    rt->in_layout_sync = true;
    ig_tf_sync_view(ctx, rt);
    rt->in_layout_sync = false;
}

ig_node_t ig_build_textfield(ig_ctx_t *ctx, const ig_textfield_t *spec) {
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .dir = IG_DIR_ROW, .align_y = IG_CENTER,
            .pad = ig_pad_xy_rem(0.65f, 0.35f),
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .min_h = ig_rem(2.35f),
        },
        .style = {
            .bg_tok = IG_TOK_SURFACE_BASE,
            .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f,
            .radius_rem = 0.35f,
            .opacity = (spec && spec->disabled) ? 0.55f : 1.0f,
        },
        .role = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label
                    : ((spec && spec->placeholder) ? spec->placeholder : "Text input"),
    });
    if (ig_node_is_null(box)) return box;

    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        ctx->nodes.layout_hot[bidx].flags |= (IG_LH_SCROLL_X | IG_LH_CLIP_OVERFLOW);
        ctx->nodes.style_hot[bidx].cursor         = (uint8_t)((spec && spec->disabled)
                                                  ? IG_CURSOR_NOT_ALLOWED : IG_CURSOR_TEXT);
    }
    ig_a11y_set_states(ctx, box, IG_A11Y_STATE_FOCUSABLE, !(spec && spec->disabled));
    if (spec && spec->disabled) ig_a11y_set_states(ctx, box, IG_A11Y_STATE_DISABLED, true);

    ig_tf_rt_t *rt = (ig_tf_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_tf_rt_t));
    if (!rt) return box;
    rt->alloc     = ctx->alloc;
    rt->ctx       = ctx;
    rt->box       = box;
    rt->value_sig = spec ? spec->value_sig : IG_SIG_NULL;
    rt->monospace = spec ? spec->monospace : false;
    rt->disabled  = spec ? spec->disabled  : false;
    rt->on_change      = spec ? spec->on_change   : NULL;
    rt->on_submit      = spec ? spec->on_submit   : NULL;
    rt->owner_scope    = ig_scope_current(ctx);
    rt->debounce_ms    = spec ? spec->debounce_ms : 0u;
    rt->debounce_timer = IG_TIMER_NULL;
    rt->ud             = spec ? spec->ud          : NULL;
    if (spec && spec->placeholder) rt->placeholder = ig_strdup_alloc(&ctx->alloc, spec->placeholder);

    if (spec && !ig_doc_is_null(spec->doc)) {
        rt->doc      = spec->doc;
        rt->owns_doc = false;
    } else {
        const char *init = (spec && !ig_sig_is_null(spec->value_sig))
                         ? ig_sig_get_str(ctx, spec->value_sig) : "";
        rt->doc      = ig_doc_create(ctx, init ? init : "");
        rt->owns_doc = true;
    }
    ig_node_set_user_id(ctx, box, (uint64_t)rt->doc.raw);

    ig_builder_push(ctx, box);

    /* Absolute selection highlight behind text */
    rt->sel_node = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, box, rt->sel_node);
    {
        ig_layout_in_t sli = ig_layout_in_default();
        sli.display = IG_DISPLAY_NONE;
        sli.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, rt->sel_node, &sli);
        ig_style_t sst = ig_style_default();
        sst.bg_kind        = IG_BG_SOLID;
        sst.bg_tok         = IG_TOK_SURFACE_TINTED;
        sst.radius         = ig_radii_all(3.0f);
        sst.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->sel_node, &sst);
    }

    rt->text_node = ig_build_text(ctx, "", &(ig_text_t){
        .role = rt->monospace ? IG_TYPE_CODE : IG_TYPE_BODY,
        .fg_tok = IG_TOK_FG_PRIMARY,
        .wrap = false,
        .monospace = rt->monospace,
    });
    ig_node_set_pointer_events(ctx, rt->text_node, IG_PE_NONE);
    {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, rt->text_node, &tidx)) {
            ig_layout_ext_t *tlx = ig_node_layout_ext_ensure(ctx, tidx);
            if (tlx) tlx->margin.right = ig_px(4.0f);
        }
    }

    /* Crisp 2px SDF caret bar */
    rt->caret_node = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, box, rt->caret_node);
    {
        ig_layout_in_t cli = ig_layout_in_default();
        cli.display = IG_DISPLAY_NONE;
        cli.pos     = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, rt->caret_node, &cli);
        ig_style_t cst = ig_style_default();
        cst.bg_kind        = IG_BG_SOLID;
        cst.bg_tok         = IG_TOK_ACCENT_FG;
        cst.radius         = ig_radii_all(0.0f);
        cst.z_index        = 5;
        cst.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->caret_node, &cst);
    }

    ig_builder_pop(ctx);

    ig_on_cleanup(ctx, ig_tf_cleanup, rt);
    ig_effect_create(ctx, ig_tf_doc_effect, rt);
    if (!ig_sig_is_null(rt->value_sig)) {
        ig_effect_create(ctx, ig_tf_sig_effect, rt);
    }

    ig_node_on(ctx, box, IG_EV_POINTER_DOWN, false, ig_tf_on_down,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_MOVE, false, ig_tf_on_move,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_UP,     false, ig_tf_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_POINTER_CANCEL, false, ig_tf_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_DBLCLICK,       false, ig_tf_on_dbl,        rt);
    ig_node_on(ctx, box, IG_EV_TRIPLECLICK,  false, ig_tf_on_triple,     rt);
    ig_node_on(ctx, box, IG_EV_KEY_DOWN,     false, ig_tf_on_key,        rt);
    ig_node_on(ctx, box, IG_EV_TEXT_INPUT,   false, ig_tf_on_text,       rt);
    ig_node_on(ctx, box, IG_EV_IME_PREEDIT,  false, ig_tf_on_ime,        rt);
    ig_node_on(ctx, box, IG_EV_IME_DELETE_SURROUNDING, false, ig_tf_on_ime, rt);
    ig_node_on(ctx, box, IG_EV_FOCUS,        false, ig_tf_on_focus_blur,   rt);
    ig_node_on(ctx, box, IG_EV_BLUR,         false, ig_tf_on_focus_blur,   rt);
    ig_node_on(ctx, box, IG_EV_CONTEXT_MENU, false, ig_tf_on_context_menu, rt);
    ig_node_on_layout(ctx, box, ig_tf_on_layout, rt);

    ctx->build_last = box;
    return box;
}

/* ==================== Virtualized Multiline Code Editor ==================== */

#define IG_ED_MAX_SLOTS 128u

typedef struct {
    ig_node_t row_box;
    ig_node_t gutter_txt;
    ig_node_t sel_box;
    ig_node_t code_txt;
} ig_ed_slot_t;

typedef struct {
    uint32_t line_idx;    /* 0-based logical line index */
    uint32_t byte_start;  /* byte offset within logical line */
    uint32_t byte_end;    /* exclusive byte offset within logical line */
    bool     is_first;    /* true for first visual row of logical line (shows gutter number) */
} ig_ed_vrow_t;

typedef struct {
    ig_alloc_t        alloc;
    ig_ctx_t         *ctx;
    ig_scope_t        owner_scope;
    ig_node_t         scroll_box;
    ig_node_t         spacer_box;
    ig_node_t         active_line_box;
    ig_node_t         caret_box;
    ig_ed_slot_t      slots[IG_ED_MAX_SLOTS];
    uint32_t           slot_count;

    ig_doc_t          doc;
    bool               owns_doc;
    ig_lang_t         lang;
    char               lang_name[32];
    bool               line_numbers;
    bool               read_only;
    bool               compact;
    bool               flush;
    bool               wrap;
    bool               tab_moves_focus;
    bool               has_synced;
    int32_t            last_doc_ver;
    float              last_fs_code;
    float              last_dpi;
    float              last_view_w;
    float              last_view_h;
    uint32_t           last_first_vrow;
    uint32_t           last_vis_count;

    /* Cached soft-wrap visual row table (used only when wrap == true) */
    ig_ed_vrow_t     *vrows;
    uint32_t           vrow_count;
    uint32_t           vrow_cap;
    uint64_t           wrap_doc_ver;
    float              wrap_avail_w;
    float              wrap_fpx;

    ig_text_change_fn on_change;
    void              *ud;
} ig_ed_rt_t;

static void ig_ed_cleanup(void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (!rt) return;
    if (rt->owns_doc && !ig_doc_is_null(rt->doc)) {
        ig_doc_destroy(rt->ctx, rt->doc);
    }
    ig_alloc_t a = rt->alloc;
    ig_mem_free(&a, rt->vrows);
    ig_mem_free(&a, rt);
}

static ig_type_role_t ed_font_role(const ig_ed_rt_t *rt) {
    return (rt && rt->compact) ? IG_TYPE_CODE_SM : IG_TYPE_CODE;
}

static float ed_font_px(const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    if (!tok) return (rt && rt->compact) ? 12.0f : 13.0f;
    return (rt && rt->compact) ? tok->fs_code_sm : tok->fs_code;
}

static float ed_line_height_raw(const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float fpx = ed_font_px(tok, rt);
    return ceilf(fpx * ((rt && rt->compact) ? 1.38f : 1.48f));
}

static float ed_pad_y_raw(const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float rem = tok ? tok->rem_px : 14.0f;
    return ceilf(rem * ((rt && rt->compact) ? 0.55f : 0.85f));
}

static float ed_line_height(const ig_ctx_t *ctx, const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float dpi = ig_node_dpi_scale(ctx, rt ? rt->scroll_box : IG_NODE_NULL);
    return ig_snap_phys_px(ed_line_height_raw(tok, rt), dpi);
}

static float ed_gutter_width(const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float rem = tok ? tok->rem_px : 14.0f;
    bool ln = rt ? rt->line_numbers : true;
    if (rt && rt->compact) {
        return ceilf(rem * (ln ? 3.15f : 0.95f));
    }
    return ceilf(rem * (ln ? 3.55f : 1.05f));
}

static float ed_pad_y(const ig_ctx_t *ctx, const ig_tokens_t *tok, const ig_ed_rt_t *rt) {
    float dpi = ig_node_dpi_scale(ctx, rt ? rt->scroll_box : IG_NODE_NULL);
    return ig_snap_phys_px(ed_pad_y_raw(tok, rt), dpi);
}

static float ed_row_y(float pad_y_phys, float lh_phys, float dpi, uint32_t vrow) {
    return (dpi >= 0.5f) ? ((pad_y_phys + (float)vrow * lh_phys) / dpi)
                         : (pad_y_phys + (float)vrow * lh_phys);
}

static void ed_compute_visible_window(const ig_ctx_t *ctx, uint32_t sidx,
                                      float pad_y, float line_h, uint32_t total_vrows,
                                      uint32_t *out_first, uint32_t *out_vis) {
    float raw_view_h = ctx->nodes.layout_out[sidx].rect.h;
    float view_h = raw_view_h;
    if (view_h < line_h * 4.0f) view_h = line_h * 16.0f;
    float scroll_y = ctx->nodes.layout_out[sidx].scroll_y;
    uint32_t first_vrow = (scroll_y > pad_y) ? (uint32_t)floorf((scroll_y - pad_y) / line_h) : 0u;
    if (first_vrow > 1u) first_vrow -= 1u;
    uint32_t vis_count = (uint32_t)ceilf(view_h / line_h) + 4u;
    if (vis_count > IG_ED_MAX_SLOTS) vis_count = IG_ED_MAX_SLOTS;
    if (first_vrow >= total_vrows) first_vrow = total_vrows - 1u;
    if (first_vrow + vis_count > total_vrows) vis_count = total_vrows - first_vrow;
    *out_first = first_vrow;
    *out_vis   = vis_count;
}

static bool ed_is_wrap_break_char(char ch) {
    return ch == ' ' || ch == '\t' || ch == ',' || ch == ';' ||
           ch == '(' || ch == '{'  || ch == ')' || ch == '=';
}

static float ed_wrap_avail_w(const ig_tokens_t *tok, float raw_view_w, float gut_w, float fpx) {
    if (raw_view_w <= 1.0f) return 0.0f;
    float sb_pad = fmaxf(16.0f, (tok ? tok->gutter_sb : 12.0f) + 4.0f);
    float pad_r  = 8.0f;
    return fmaxf(fpx * 8.0f, raw_view_w - gut_w - pad_r - sb_pad);
}

static bool ig_ed_push_vrow(ig_ed_rt_t *rt, uint32_t line_idx,
                             uint32_t b0, uint32_t b1, bool is_first) {
    if (rt->vrow_count >= rt->vrow_cap) {
        uint32_t ncap = rt->vrow_cap ? (rt->vrow_cap * 2u) : 64u;
        ig_ed_vrow_t *nv = (ig_ed_vrow_t *)ig_mem_realloc(
            &rt->alloc, rt->vrows, (size_t)ncap * sizeof(ig_ed_vrow_t));
        if (!nv) return false;
        rt->vrows    = nv;
        rt->vrow_cap = ncap;
    }
    ig_ed_vrow_t *vr = &rt->vrows[rt->vrow_count++];
    vr->line_idx   = line_idx;
    vr->byte_start = b0;
    vr->byte_end   = b1;
    vr->is_first   = is_first;
    return true;
}

static void ig_ed_rebuild_wrap(ig_ctx_t *ctx, ig_ed_rt_t *rt,
                                uint64_t doc_ver, float avail_w, float fpx) {
    if (!ctx || !rt || !rt->wrap) return;
    if (rt->vrow_count > 0u &&
        rt->wrap_doc_ver == doc_ver &&
        fabsf(rt->wrap_avail_w - avail_w) <= 0.5f &&
        fabsf(rt->wrap_fpx - fpx) <= 0.1f) {
        return;
    }

    rt->vrow_count = 0u;
    uint32_t total_lines = ig_doc_line_count(ctx, rt->doc);
    if (total_lines == 0u) total_lines = 1u;
    float eff_avail = (avail_w > 1.0f) ? avail_w : fmaxf(fpx * 48.0f, 320.0f);

    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);

    for (uint32_t li = 0u; li < total_lines; li++) {
        (void)ig_doc_line_copy(ctx, rt->doc, li, &lb);
        uint32_t len = (uint32_t)lb.len;
        if (len == 0u) {
            if (!ig_ed_push_vrow(rt, li, 0u, 0u, true)) break;
            continue;
        }
        if (doc_measure_prefix(ctx, lb.data, len, fpx, true) <= eff_avail + 0.5f) {
            if (!ig_ed_push_vrow(rt, li, 0u, len, true)) break;
            continue;
        }

        uint32_t pos = 0u;
        while (pos < len) {
            uint32_t rem = len - pos;
            const char *seg = lb.data + pos;
            if (doc_measure_prefix(ctx, seg, rem, fpx, true) <= eff_avail + 0.5f) {
                (void)ig_ed_push_vrow(rt, li, pos, len, pos == 0u);
                break;
            }

            /* Binary search max UTF-8 codepoint-aligned prefix that fits within eff_avail */
            uint32_t lo = 0u, hi = rem, best = 0u;
            while (lo <= hi) {
                uint32_t mid = lo + (hi - lo) / 2u;
                uint32_t aligned = mid;
                while (aligned > 0u && aligned < rem && is_utf8_cont((uint8_t)seg[aligned])) {
                    aligned--;
                }
                float w = (aligned > 0u) ? doc_measure_prefix(ctx, seg, aligned, fpx, true) : 0.0f;
                if (w <= eff_avail + 0.5f) {
                    best = aligned;
                    lo = mid + 1u;
                } else {
                    if (mid == 0u) break;
                    hi = mid - 1u;
                }
            }
            /* Guarantee >= 1 complete UTF-8 codepoint per visual row */
            if (best == 0u) {
                best = 1u;
                while (best < rem && is_utf8_cont((uint8_t)seg[best])) best++;
            }

            uint32_t seg_len = best;
            uint32_t min_break = best / 4u;
            for (uint32_t k = best; k > min_break; k--) {
                if (ed_is_wrap_break_char(seg[k - 1u])) {
                    seg_len = k;
                    break;
                }
            }
            if (!ig_ed_push_vrow(rt, li, pos, pos + seg_len, pos == 0u)) break;
            pos += seg_len;
        }
    }

    ig_str_buf_free(&lb);
    rt->wrap_doc_ver = doc_ver;
    rt->wrap_avail_w = avail_w;
    rt->wrap_fpx     = fpx;
}

static uint32_t ed_slice_spans(const ig_text_span_t *src, uint32_t src_count,
                               uint32_t b0, uint32_t b1,
                               ig_text_span_t *dst, uint32_t dst_cap) {
    uint32_t out = 0u;
    if (!src || !dst || b1 <= b0) return 0u;
    for (uint32_t i = 0u; i < src_count && out < dst_cap; i++) {
        uint32_t s0 = src[i].start;
        uint32_t s1 = s0 + src[i].len;
        if (s1 <= b0 || s0 >= b1) continue;
        uint32_t c0 = s0 > b0 ? s0 : b0;
        uint32_t c1 = s1 < b1 ? s1 : b1;
        if (c1 <= c0) continue;
        dst[out]       = src[i];
        dst[out].start = c0 - b0;
        dst[out].len   = c1 - c0;
        out++;
    }
    return out;
}

static uint32_t ed_find_caret_vrow(const ig_ed_rt_t *rt, uint32_t line_idx, uint32_t col_bytes,
                                   uint32_t *out_line_v0, uint32_t *out_line_v1) {
    if (!rt || !rt->wrap || rt->vrow_count == 0u) {
        if (out_line_v0) *out_line_v0 = line_idx;
        if (out_line_v1) *out_line_v1 = line_idx;
        return line_idx;
    }
    /* Binary search any vrow belonging to line_idx, then expand to [v0..v1] */
    uint32_t lo = 0u, hi = rt->vrow_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (rt->vrows[mid].line_idx < line_idx) lo = mid + 1u;
        else hi = mid;
    }
    uint32_t v0 = lo < rt->vrow_count ? lo : (rt->vrow_count - 1u);
    uint32_t v1 = v0;
    while (v1 + 1u < rt->vrow_count && rt->vrows[v1 + 1u].line_idx == line_idx) v1++;
    if (out_line_v0) *out_line_v0 = v0;
    if (out_line_v1) *out_line_v1 = v1;

    uint32_t caret_vi = v1;
    for (uint32_t vi = v0; vi <= v1; vi++) {
        if (col_bytes >= rt->vrows[vi].byte_start && col_bytes < rt->vrows[vi].byte_end) {
            caret_vi = vi;
            break;
        }
    }
    return caret_vi;
}

static bool ed_block_comment_before_line(ig_ctx_t *ctx, ig_doc_t doc, uint32_t target_line) {
    if (target_line == 0u) return false;
    /* Bounded fast scan backwards/forwards (up to 400 lines before target for 144Hz perf) */
    uint32_t start_line = target_line > 400u ? (target_line - 400u) : 0u;
    bool in_blk = false;
    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);
    for (uint32_t l = start_line; l < target_line; l++) {
        if (!ig_doc_line_copy(ctx, doc, l, &lb)) continue;
        const char *s = lb.data;
        uint32_t len = (uint32_t)lb.len;
        uint32_t i = 0u;
        while (i < len) {
            if (in_blk) {
                if (i + 1u < len && s[i] == '*' && s[i + 1u] == '/') { in_blk = false; i += 2u; continue; }
                i++;
            } else {
                if (s[i] == '"' || s[i] == '\'') {
                    char q = s[i++];
                    while (i < len) {
                        if (s[i] == '\\' && i + 1u < len) { i += 2u; continue; }
                        if (s[i] == q) { i++; break; }
                        i++;
                    }
                    continue;
                }
                if (i + 1u < len && s[i] == '/' && s[i + 1u] == '/') break;
                if (i + 1u < len && s[i] == '/' && s[i + 1u] == '*') { in_blk = true; i += 2u; continue; }
                i++;
            }
        }
    }
    ig_str_buf_free(&lb);
    return in_blk;
}

static void ig_ed_ensure_slots(ig_ctx_t *ctx, ig_ed_rt_t *rt, uint32_t want) {
    if (want > IG_ED_MAX_SLOTS) want = IG_ED_MAX_SLOTS;
    if (rt->slot_count >= want) return;
    /* Persistent pooled slot nodes MUST live in the editor's component scope,
     * NOT the transient re-running effect scope (which disposes on every re-run)! */
    bool pushed = false;
    if (!ig_scope_is_null(rt->owner_scope)) {
        ig_scope_push(ctx, rt->owner_scope);
        pushed = true;
    }
    while (rt->slot_count < want) {
        ig_ed_slot_t *sl = &rt->slots[rt->slot_count++];
        sl->row_box = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, rt->spacer_box, sl->row_box);
        {
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.dir     = IG_DIR_ROW;
            li.align_items = IG_CENTER;
            li.width   = ig_auto();
            li.min_w   = ig_pct(100.0f);
            li.display = IG_DISPLAY_NONE;
            ig_node_set_layout(ctx, sl->row_box, &li);
            ig_node_set_pointer_events(ctx, sl->row_box, IG_PE_NONE);
        }

        sl->sel_box = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, sl->row_box, sl->sel_box);
        {
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.display = IG_DISPLAY_NONE;
            ig_node_set_layout(ctx, sl->sel_box, &li);
            ig_style_t st = ig_style_default();
            st.bg_kind        = IG_BG_SOLID;
            st.bg_tok         = IG_TOK_SURFACE_TINTED;
            st.radius         = ig_radii_all(2.0f);
            st.pointer_events = IG_PE_NONE;
            ig_node_set_style(ctx, sl->sel_box, &st);
        }

        sl->gutter_txt = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_append(ctx, sl->row_box, sl->gutter_txt);
        ig_node_set_text_style(ctx, sl->gutter_txt, ed_font_role(rt), IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_selectable(ctx, sl->gutter_txt, false);
        ig_node_set_text_fixed_box(ctx, sl->gutter_txt, true);
        ig_node_set_pointer_events(ctx, sl->gutter_txt, IG_PE_NONE);
        {
            uint32_t gidx = 0u;
            if (ig_node_resolve(ctx, sl->gutter_txt, &gidx)) ctx->nodes.layout_hot[gidx].flex_shrink = 0.0f;
        }

        sl->code_txt = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_append(ctx, sl->row_box, sl->code_txt);
        ig_node_set_text_style(ctx, sl->code_txt, ed_font_role(rt), IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text_selectable(ctx, sl->code_txt, false);
        ig_node_set_text_fixed_box(ctx, sl->code_txt, true);
        ig_node_set_pointer_events(ctx, sl->code_txt, IG_PE_NONE);
        {
            uint32_t cidx = 0u;
            if (ig_node_resolve(ctx, sl->code_txt, &cidx)) ctx->nodes.layout_hot[cidx].flex_shrink = 0.0f;
        }
    }
    if (pushed) ig_scope_pop(ctx);
}

static void ig_ed_sync(ig_ctx_t *ctx, ig_ed_rt_t *rt, bool scroll_to_caret) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->scroll_box)) return;
    uint32_t sidx = 0u, spidx = 0u;
    if (!ig_node_resolve(ctx, rt->scroll_box, &sidx) ||
        !ig_node_resolve(ctx, rt->spacer_box, &spidx)) return;

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float dpi        = ig_node_dpi_scale(ctx, rt->scroll_box);
    float fpx        = ed_font_px(tok, rt);
    float raw_lh     = ed_line_height_raw(tok, rt);
    float raw_py     = ed_pad_y_raw(tok, rt);
    float lh_phys    = (dpi >= 0.5f) ? roundf(raw_lh * dpi) : raw_lh;
    float pad_y_phys = (dpi >= 0.5f) ? roundf(raw_py * dpi) : raw_py;
    float line_h     = (dpi >= 0.5f) ? (lh_phys / dpi) : lh_phys;
    float pad_y      = (dpi >= 0.5f) ? (pad_y_phys / dpi) : pad_y_phys;
    float gut_w      = ed_gutter_width(tok, rt);

    uint32_t total_lines = ig_doc_line_count(ctx, rt->doc);
    if (total_lines == 0u) total_lines = 1u;
    int32_t doc_ver = ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));

    float sb_pad = fmaxf(16.0f, tok->gutter_sb + 4.0f);
    float raw_view_w = ctx->nodes.layout_out[sidx].rect.w;
    float raw_view_h = ctx->nodes.layout_out[sidx].rect.h;
    bool needs_hscroll = false;
    float tot_w = 0.0f;
    uint32_t total_vrows = total_lines;

    if (rt->wrap) {
        float avail_w = ed_wrap_avail_w(tok, raw_view_w, gut_w, fpx);
        ig_ed_rebuild_wrap(ctx, rt, (uint64_t)(uint32_t)doc_ver, avail_w, fpx);
        total_vrows = rt->vrow_count > 0u ? rt->vrow_count : 1u;
        needs_hscroll = false;
    } else {
        /* Update spacer height & horizontal width so long lines scroll cleanly with auto_gutter */
        float max_line_w = 0.0f;
        ig_str_buf_t scan;
        ig_str_buf_init(&scan, ctx->alloc);
        uint32_t scan_n = total_lines < 256u ? total_lines : 256u;
        for (uint32_t li_s = 0u; li_s < scan_n; li_s++) {
            if (ig_doc_line_copy(ctx, rt->doc, li_s, &scan) && scan.len > 0u) {
                float lw = doc_measure_prefix(ctx, scan.data, (uint32_t)scan.len, fpx, true);
                if (lw > max_line_w) max_line_w = lw;
            }
        }
        ig_str_buf_free(&scan);
        float content_w_needed = gut_w + max_line_w + 16.0f;
        needs_hscroll = (max_line_w > 1.0f) &&
                        (raw_view_w > 1.0f ? (content_w_needed > raw_view_w - sb_pad) : true);
        tot_w = content_w_needed + sb_pad;
    }

    float h_sb = needs_hscroll ? sb_pad : 0.0f;
    float tot_h = ((dpi >= 0.5f)
                    ? ((pad_y_phys * 2.0f + (float)total_vrows * lh_phys) / dpi)
                    : (pad_y_phys * 2.0f + (float)total_vrows * lh_phys))
                + h_sb;
    ig_len_t want_w = needs_hscroll ? ig_px(tot_w) : ig_pct(100.0f);
    ig_layout_hot_t *spli = &ctx->nodes.layout_hot[spidx];
    const ig_layout_ext_t *splx_ro = ig_node_layout_ext_ro(ctx, spidx);
    if (spli->height_u != (uint8_t)IG_LEN_PX ||
        fabsf(spli->height_val - tot_h) > 0.01f ||
        spli->width_u != (uint8_t)ig_len_unit(want_w) ||
        fabsf(spli->width_val - ig_len_val(want_w)) > 0.5f ||
        !splx_ro || ig_len_unit(splx_ro->min_w) != IG_LEN_PCT ||
        fabsf(ig_len_val(splx_ro->min_w) - 100.0f) > 0.5f) {
        ig_lh_set_h(spli, ig_px(tot_h));
        ig_lh_set_w(spli, want_w);
        ig_layout_ext_t *splx = ig_node_layout_ext_ensure(ctx, spidx);
        if (splx) splx->min_w = ig_pct(100.0f);
        ig_node_mark_dirty(ctx, rt->spacer_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
    }

    uint32_t cur = ig_doc_cursor(ctx, rt->doc);
    ig_doc_loc_t cloc = ig_doc_pos_to_loc(ctx, rt->doc, cur);
    uint32_t act_v0 = cloc.line, act_v1 = cloc.line;
    uint32_t caret_vi = ed_find_caret_vrow(rt, cloc.line, cloc.col_bytes, &act_v0, &act_v1);
    uint32_t sel_lo = 0u, sel_hi = 0u;
    ig_doc_get_selection(ctx, rt->doc, &sel_lo, &sel_hi);
    bool focused = ig_node_eq(ig_focus_get(ctx), rt->scroll_box);
    {
        ig_style_hot_t *ssh = &ctx->nodes.style_hot[sidx];
        uint8_t want_bd = (uint8_t)(focused ? IG_TOK_ACCENT_FG : IG_TOK_NONE);
        float   want_bw = focused ? 1.5f : 0.0f;
        if (ssh->border_tok != want_bd || fabsf(ssh->border_w - want_bw) > 0.01f) {
            ssh->border_tok = want_bd;
            ssh->border_w   = want_bw;
            ig_node_mark_dirty(ctx, rt->scroll_box, IG_DIRTY_PAINT);
        }
    }

    {
        ig_layout_out_t *slo = &ctx->nodes.layout_out[sidx];
        float view_h   = (raw_view_h > 1.0f) ? raw_view_h : (line_h * 16.0f);
        float scroll_y = slo->scroll_y;
        float max_sy   = fmaxf(0.0f, tot_h - view_h);

        if (scroll_to_caret) {
            float eff_view_h = (view_h > h_sb + line_h) ? (view_h - h_sb) : view_h;
            float cy0 = ed_row_y(pad_y_phys, lh_phys, dpi, caret_vi);
            float cy1 = cy0 + line_h;
            if (cy0 < scroll_y) scroll_y = cy0;
            else if (cy1 > scroll_y + eff_view_h) scroll_y = cy1 - eff_view_h;
            if (rt->wrap || cloc.col_bytes == 0u) slo->scroll_x = 0.0f;
        }
        ig_node_set_scroll(ctx, rt->scroll_box, slo->scroll_x, ig_clampf(scroll_y, 0.0f, max_sy));
    }

    uint32_t first_vrow = 0u, vis_count = 0u;
    ed_compute_visible_window(ctx, sidx, pad_y, line_h, total_vrows, &first_vrow, &vis_count);

    ig_ed_ensure_slots(ctx, rt, vis_count);

    /* Active-line subtle highlight band (only shown while editor is focused) */
    uint32_t alidx = 0u;
    if (ig_node_resolve(ctx, rt->active_line_box, &alidx)) {
        ig_layout_hot_t *ali = &ctx->nodes.layout_hot[alidx];
        ig_layout_ext_t *alx = ig_node_layout_ext_ensure(ctx, alidx);
        uint8_t want_disp = focused ? (uint8_t)IG_DISPLAY_FLEX : (uint8_t)IG_DISPLAY_NONE;
        float want_iy = ed_row_y(pad_y_phys, lh_phys, dpi, act_v0);
        float want_ah = (dpi >= 0.5f)
                      ? (((float)(act_v1 - act_v0 + 1u) * lh_phys) / dpi)
                      : ((float)(act_v1 - act_v0 + 1u) * lh_phys);
        bool lchg = (ali->display != want_disp) ||
                    (focused && ((ali->width_u != (uint8_t)IG_LEN_PCT) || fabsf(ali->width_val - 100.0f) > 0.5f ||
                                 (ali->height_u != (uint8_t)IG_LEN_PX) || fabsf(ali->height_val - want_ah) > 0.01f ||
                                 (alx && (ig_len_unit(alx->inset_x) != IG_LEN_PX || fabsf(ig_len_val(alx->inset_x)) > 0.5f ||
                                          ig_len_unit(alx->inset_y) != IG_LEN_PX || fabsf(ig_len_val(alx->inset_y) - want_iy) > 0.01f))));
        if (lchg) {
            ali->display = want_disp;
            if (focused) {
                if (alx) {
                    alx->inset_x = ig_px(0.0f);
                    alx->inset_y = ig_px(want_iy);
                }
                ig_lh_set_w(ali, ig_pct(100.0f));
                ig_lh_set_h(ali, ig_px(want_ah));
            }
            ig_node_mark_dirty(ctx, rt->active_line_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
        }
    }

    uint32_t first_logical_line = (rt->wrap && rt->vrow_count > 0u)
                                ? rt->vrows[first_vrow].line_idx : first_vrow;
    bool in_blk = (rt->lang == IG_LANG_C11)
                ? ed_block_comment_before_line(ctx, rt->doc, first_logical_line) : false;

    uint32_t pre_cur = 0u;
    const char *pre = ig_doc_preedit(ctx, rt->doc, &pre_cur);
    size_t pre_len  = pre ? strlen(pre) : 0u;

    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);
    ig_text_span_t line_spans[96];
    ig_text_span_t row_spans[96];
    uint32_t cached_line = UINT32_MAX;
    uint32_t cached_ls = 0u, cached_le = 0u;
    uint32_t cached_span_cnt = 0u;

    for (uint32_t si = 0u; si < rt->slot_count; si++) {
        ig_ed_slot_t *sl = &rt->slots[si];
        if (si >= vis_count) {
            ig_node_set_display(ctx, sl->row_box, IG_DISPLAY_NONE);
            continue;
        }
        uint32_t vi = first_vrow + si;
        uint32_t line_i = vi;
        uint32_t b0 = 0u, b1 = 0u;
        bool is_first_vrow = true;
        bool is_last_vrow = true;
        if (rt->wrap && rt->vrow_count > 0u) {
            const ig_ed_vrow_t *vr = &rt->vrows[vi];
            line_i        = vr->line_idx;
            b0            = vr->byte_start;
            b1            = vr->byte_end;
            is_first_vrow = vr->is_first;
            is_last_vrow  = (vi + 1u >= rt->vrow_count) || (rt->vrows[vi + 1u].line_idx != line_i);
        }

        if (line_i != cached_line) {
            ig_doc_line_range(ctx, rt->doc, line_i, &cached_ls, &cached_le);
            (void)ig_doc_line_copy(ctx, rt->doc, line_i, &lb);
            cached_span_cnt = 0u;
            if (lb.len > 0u && rt->lang_name[0]) {
                cached_span_cnt = ig_syntax_highlight_line_by_name(tok, rt->lang_name, lb.data, (uint32_t)lb.len,
                                                                    in_blk, &in_blk, line_spans, 96u);
            } else if (lb.len > 0u && rt->lang != IG_LANG_NONE) {
                cached_span_cnt = ig_syntax_highlight_line(tok, rt->lang, lb.data, (uint32_t)lb.len,
                                                            in_blk, &in_blk, line_spans, 96u);
            }
            cached_line = line_i;
        }
        uint32_t ls = cached_ls;
        uint32_t le = cached_le;
        if (!rt->wrap) {
            b0 = 0u;
            b1 = (uint32_t)lb.len;
        } else {
            if (b0 > lb.len) b0 = (uint32_t)lb.len;
            if (b1 > lb.len) b1 = (uint32_t)lb.len;
            if (b1 < b0) b1 = b0;
        }
        uint32_t seg_len = b1 - b0;
        const char *seg_ptr = lb.data + b0;

        uint32_t ridx = 0u, gidx = 0u;
        if (ig_node_resolve(ctx, sl->row_box, &ridx)) {
            ig_layout_hot_t *rli = &ctx->nodes.layout_hot[ridx];
            ig_layout_ext_t *rlx = ig_node_layout_ext_ensure(ctx, ridx);
            float want_ry = ed_row_y(pad_y_phys, lh_phys, dpi, vi);
            bool rchg = (rli->display != (uint8_t)IG_DISPLAY_FLEX) ||
                        (rli->width_u != (uint8_t)IG_LEN_AUTO) ||
                        (rli->height_u != (uint8_t)IG_LEN_PX) || fabsf(rli->height_val - line_h) > 0.01f ||
                        (rlx && (ig_len_unit(rlx->inset_x) != IG_LEN_PX || fabsf(ig_len_val(rlx->inset_x)) > 0.5f ||
                                 ig_len_unit(rlx->inset_y) != IG_LEN_PX || fabsf(ig_len_val(rlx->inset_y) - want_ry) > 0.01f ||
                                 ig_len_unit(rlx->min_w) != IG_LEN_PCT || fabsf(ig_len_val(rlx->min_w) - 100.0f) > 0.5f));
            if (rchg) {
                rli->display = (uint8_t)IG_DISPLAY_FLEX;
                if (rlx) {
                    rlx->inset_x = ig_px(0.0f);
                    rlx->inset_y = ig_px(want_ry);
                    rlx->min_w   = ig_pct(100.0f);
                }
                ig_lh_set_w(rli, ig_auto());
                ig_lh_set_h(rli, ig_px(line_h));
                ig_node_mark_dirty(ctx, sl->row_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            }
        }
        if (ig_node_resolve(ctx, sl->gutter_txt, &gidx)) {
            ig_layout_hot_t *gli = &ctx->nodes.layout_hot[gidx];
            if (gli->display != (uint8_t)IG_DISPLAY_FLEX ||
                gli->width_u != (uint8_t)IG_LEN_PX || fabsf(gli->width_val - gut_w) > 0.5f) {
                ig_lh_set_w(gli, ig_px(gut_w));
                gli->display = (uint8_t)IG_DISPLAY_FLEX;
                ig_node_mark_dirty(ctx, sl->gutter_txt, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            }
            if (rt->line_numbers && is_first_vrow) {
                char num[20];
                if (rt->compact) {
                    if (total_lines < 100u)       snprintf(num, sizeof(num), "  %02u ", line_i + 1u);
                    else if (total_lines < 1000u) snprintf(num, sizeof(num), " %3u ", line_i + 1u);
                    else                          snprintf(num, sizeof(num), " %4u ", line_i + 1u);
                } else {
                    snprintf(num, sizeof(num), "%4u ", line_i + 1u);
                }
                ig_node_set_text_style(ctx, sl->gutter_txt, ed_font_role(rt),
                                        (line_i == cloc.line) ? IG_TOK_FG_PRIMARY : IG_TOK_FG_TERTIARY,
                                        ig_rgba(0, 0, 0, 0), false);
                ig_node_set_text(ctx, sl->gutter_txt, num);
            } else {
                ig_node_set_text(ctx, sl->gutter_txt, "");
            }
        }

        /* Per-visual-row selection highlight */
        uint32_t selidx = 0u;
        if (ig_node_resolve(ctx, sl->sel_box, &selidx)) {
            uint32_t row_ds = ls + b0;
            uint32_t row_de = ls + b1;
            bool row_sel = (sel_hi > sel_lo) && (sel_hi > row_ds) &&
                           (is_last_vrow ? (sel_lo <= row_de) : (sel_lo < row_de));
            if (row_sel) {
                uint32_t r0 = sel_lo > row_ds ? (sel_lo - row_ds) : 0u;
                uint32_t r1 = sel_hi < row_de ? (sel_hi - row_ds) : seg_len;
                float x0 = doc_measure_prefix(ctx, seg_ptr, r0, fpx, true);
                float x1 = doc_measure_prefix(ctx, seg_ptr, r1, fpx, true);
                if (is_last_vrow && sel_hi > le) x1 += fpx * 0.65f; /* include newline highlight */
                float sx0 = gut_w + x0;
                float sx1 = gut_w + x1;
                ig_layout_hot_t *sli = &ctx->nodes.layout_hot[selidx];
                ig_layout_ext_t *slx = ig_node_layout_ext_ensure(ctx, selidx);
                sli->display = (uint8_t)IG_DISPLAY_FLEX;
                if (slx) {
                    slx->inset_x = ig_px(sx0);
                    slx->inset_y = ig_px(1.0f);
                }
                ig_lh_set_w(sli, ig_px(fmaxf(6.0f, sx1 - sx0)));
                ig_lh_set_h(sli, ig_px(line_h - 2.0f));
                ig_node_mark_dirty(ctx, sl->sel_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            } else {
                ig_node_set_display(ctx, sl->sel_box, IG_DISPLAY_NONE);
            }
        }

        /* Syntax highlighting + optional IME preedit composition on caret visual row */
        if (vi == caret_vi && pre_len > 0u) {
            ig_str_buf_t vis;
            ig_str_buf_init(&vis, ctx->alloc);
            uint32_t ins = (cloc.col_bytes > b0) ? (cloc.col_bytes - b0) : 0u;
            if (ins > seg_len) ins = seg_len;
            if (ins > 0u) ig_str_buf_append(&vis, seg_ptr, ins);
            ig_str_buf_append(&vis, pre, pre_len);
            if (ins < seg_len) ig_str_buf_append(&vis, seg_ptr + ins, seg_len - ins);
            ig_node_set_text_n(ctx, sl->code_txt, vis.data, vis.len);
            ig_node_set_user_id(ctx, sl->code_txt,
                ((uint64_t)1u << 63) | ((uint64_t)(line_i & 0x7FFFFFFFu) << 32) | (uint64_t)(ls + b0));
            ig_text_span_t psp;
            memset(&psp, 0, sizeof(psp));
            psp.start     = ins;
            psp.len       = (uint32_t)pre_len;
            psp.fg_tok    = IG_TOK_ACCENT_FG;
            psp.underline = true;
            psp.monospace = true;
            ig_node_set_text_spans(ctx, sl->code_txt, &psp, 1u);
            ig_str_buf_free(&vis);
        } else {
            ig_node_set_text_n(ctx, sl->code_txt, seg_ptr, seg_len);
            ig_node_set_user_id(ctx, sl->code_txt,
                ((uint64_t)1u << 63) | ((uint64_t)(line_i & 0x7FFFFFFFu) << 32) | (uint64_t)(ls + b0));
            if (cached_span_cnt > 0u && seg_len > 0u) {
                if (rt->wrap) {
                    uint32_t rcnt = ed_slice_spans(line_spans, cached_span_cnt, b0, b1, row_spans, 96u);
                    ig_node_set_text_spans(ctx, sl->code_txt, rcnt > 0u ? row_spans : NULL, rcnt);
                } else {
                    ig_node_set_text_spans(ctx, sl->code_txt, line_spans, cached_span_cnt);
                }
            } else {
                ig_node_set_text_spans(ctx, sl->code_txt, NULL, 0u);
            }
        }
    }

    /* Crisp constant-width SDF caret bar (exact subpixel placement; backend snaps width cleanly) */
    uint32_t cidx = 0u;
    if (ig_node_resolve(ctx, rt->caret_box, &cidx)) {
        if (focused && !rt->read_only) {
            ctx->ime_caret_node = rt->caret_box;
            (void)ig_doc_line_copy(ctx, rt->doc, cloc.line, &lb);
            uint32_t cb0 = 0u, cb1 = (uint32_t)lb.len;
            if (rt->wrap && caret_vi < rt->vrow_count) {
                cb0 = rt->vrows[caret_vi].byte_start <= lb.len ? rt->vrows[caret_vi].byte_start : (uint32_t)lb.len;
                cb1 = rt->vrows[caret_vi].byte_end <= lb.len ? rt->vrows[caret_vi].byte_end : (uint32_t)lb.len;
                if (cb1 < cb0) cb1 = cb0;
            }
            uint32_t seg_col = (cloc.col_bytes > cb0) ? (cloc.col_bytes - cb0) : 0u;
            if (seg_col > (cb1 - cb0)) seg_col = cb1 - cb0;
            float cx = doc_measure_prefix(ctx, lb.data + cb0, seg_col, fpx, true);
            if (pre_len > 0u) {
                cx += doc_measure_prefix(ctx, pre, pre_cur <= pre_len ? pre_cur : pre_len, fpx, true);
            }
            float bx = gut_w + cx - 0.8f;
            if (bx < gut_w - 0.8f) bx = gut_w - 0.8f;
            ig_layout_hot_t *cli = &ctx->nodes.layout_hot[cidx];
            ig_layout_ext_t *clx = ig_node_layout_ext_ensure(ctx, cidx);
            float want_cy = ed_row_y(pad_y_phys, lh_phys, dpi, caret_vi) + 1.0f;
            float want_ch = line_h - 2.0f;
            bool cchg = (cli->display != (uint8_t)IG_DISPLAY_FLEX) ||
                        (cli->width_u != (uint8_t)IG_LEN_PX) || fabsf(cli->width_val - 1.6f) > 0.2f ||
                        (cli->height_u != (uint8_t)IG_LEN_PX) || fabsf(cli->height_val - want_ch) > 0.01f ||
                        (clx && (ig_len_unit(clx->inset_x) != IG_LEN_PX || fabsf(ig_len_val(clx->inset_x) - bx) > 0.5f ||
                                 ig_len_unit(clx->inset_y) != IG_LEN_PX || fabsf(ig_len_val(clx->inset_y) - want_cy) > 0.01f));
            if (cchg) {
                cli->display = (uint8_t)IG_DISPLAY_FLEX;
                if (clx) {
                    clx->inset_x = ig_px(bx);
                    clx->inset_y = ig_px(want_cy);
                }
                ig_lh_set_w(cli, ig_px(1.6f));
                ig_lh_set_h(cli, ig_px(want_ch));
                ig_node_mark_dirty(ctx, rt->caret_box, IG_DIRTY_LAYOUT | IG_DIRTY_PAINT);
            }
        } else {
            ig_node_set_display(ctx, rt->caret_box, IG_DISPLAY_NONE);
        }
    }

    rt->has_synced      = true;
    rt->last_doc_ver    = doc_ver;
    rt->last_fs_code    = fpx;
    rt->last_dpi        = dpi;
    rt->last_view_w     = raw_view_w;
    rt->last_view_h     = raw_view_h;
    rt->last_first_vrow = first_vrow;
    rt->last_vis_count  = vis_count;

    ig_str_buf_free(&lb);
}

static void ig_ed_rehighlight_only(ig_ctx_t *ctx, ig_ed_rt_t *rt) {
    if (!ctx || !rt || !rt->has_synced || rt->slot_count == 0u) return;
    if (rt->lang == IG_LANG_NONE && !rt->lang_name[0]) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    uint32_t total_lines = ig_doc_line_count(ctx, rt->doc);
    if (total_lines == 0u) return;

    uint32_t total_vrows = (rt->wrap && rt->vrow_count > 0u) ? rt->vrow_count : total_lines;
    uint32_t first_vrow = rt->last_first_vrow;
    uint32_t vis_count  = rt->last_vis_count;
    if (first_vrow >= total_vrows) return;
    if (vis_count > rt->slot_count) vis_count = rt->slot_count;
    if (first_vrow + vis_count > total_vrows) vis_count = total_vrows - first_vrow;

    uint32_t first_logical = (rt->wrap && rt->vrow_count > 0u)
                           ? rt->vrows[first_vrow].line_idx : first_vrow;
    bool in_blk = (rt->lang == IG_LANG_C11)
                ? ed_block_comment_before_line(ctx, rt->doc, first_logical) : false;
    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);
    ig_text_span_t line_spans[96];
    ig_text_span_t row_spans[96];
    uint32_t cached_line = UINT32_MAX;
    uint32_t cached_span_cnt = 0u;

    for (uint32_t si = 0u; si < vis_count; si++) {
        ig_ed_slot_t *sl = &rt->slots[si];
        uint32_t vi = first_vrow + si;
        uint32_t line_i = (rt->wrap && rt->vrow_count > 0u) ? rt->vrows[vi].line_idx : vi;
        if (line_i != cached_line) {
            (void)ig_doc_line_copy(ctx, rt->doc, line_i, &lb);
            cached_span_cnt = 0u;
            if (lb.len > 0u && rt->lang_name[0]) {
                cached_span_cnt = ig_syntax_highlight_line_by_name(tok, rt->lang_name, lb.data, (uint32_t)lb.len,
                                                                    in_blk, &in_blk, line_spans, 96u);
            } else if (lb.len > 0u && rt->lang != IG_LANG_NONE) {
                cached_span_cnt = ig_syntax_highlight_line(tok, rt->lang, lb.data, (uint32_t)lb.len,
                                                            in_blk, &in_blk, line_spans, 96u);
            }
            cached_line = line_i;
        }
        if (rt->wrap && rt->vrow_count > 0u) {
            uint32_t b0 = rt->vrows[vi].byte_start <= lb.len ? rt->vrows[vi].byte_start : (uint32_t)lb.len;
            uint32_t b1 = rt->vrows[vi].byte_end <= lb.len ? rt->vrows[vi].byte_end : (uint32_t)lb.len;
            if (cached_span_cnt > 0u && b1 > b0) {
                uint32_t rcnt = ed_slice_spans(line_spans, cached_span_cnt, b0, b1, row_spans, 96u);
                ig_node_set_text_spans(ctx, sl->code_txt, rcnt > 0u ? row_spans : NULL, rcnt);
            }
        } else if (cached_span_cnt > 0u) {
            ig_node_set_text_spans(ctx, sl->code_txt, line_spans, cached_span_cnt);
        }
    }
    ig_str_buf_free(&lb);
}

static void ig_ed_effect(ig_ctx_t *ctx, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    int32_t dv = ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx = ed_font_px(tok, rt);
    float dpi = ig_node_dpi_scale(ctx, rt->scroll_box);
    if (rt->has_synced && dv == rt->last_doc_ver &&
        fabsf(fpx - rt->last_fs_code) < 0.01f &&
        fabsf(dpi - rt->last_dpi) <= 0.005f) {
        ig_ed_rehighlight_only(ctx, rt);
        return;
    }
    ig_ed_sync(ctx, rt, true);
}

static uint32_t ig_ed_hit_pos(ig_ctx_t *ctx, ig_ed_rt_t *rt, float wx, float wy) {
    uint32_t sidx = 0u;
    if (!ig_node_resolve(ctx, rt->scroll_box, &sidx)) return 0u;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float fpx    = ed_font_px(tok, rt);
    float line_h = ed_line_height(ctx, tok, rt);
    float gut_w  = ed_gutter_width(tok, rt);
    float pad_y  = ed_pad_y(ctx, tok, rt);

    ig_rect_t r = ctx->nodes.layout_out[sidx].rect;
    float sy = ctx->nodes.layout_out[sidx].scroll_y;
    float sx = ctx->nodes.layout_out[sidx].scroll_x;
    float rel_y = (wy - r.y) + sy - pad_y;
    if (rt->wrap) {
        int32_t doc_ver = ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, rt->doc));
        float avail_w = ed_wrap_avail_w(tok, r.w, gut_w, fpx);
        ig_ed_rebuild_wrap(ctx, rt, (uint64_t)(uint32_t)doc_ver, avail_w, fpx);
        if (rt->vrow_count == 0u) return 0u;
        uint32_t vi = rel_y > 0.0f ? (uint32_t)floorf(rel_y / line_h) : 0u;
        if (vi >= rt->vrow_count) vi = rt->vrow_count - 1u;
        const ig_ed_vrow_t *vr = &rt->vrows[vi];
        uint32_t ls = 0u, le = 0u;
        ig_doc_line_range(ctx, rt->doc, vr->line_idx, &ls, &le);
        ig_str_buf_t lb;
        ig_str_buf_init(&lb, ctx->alloc);
        (void)ig_doc_line_copy(ctx, rt->doc, vr->line_idx, &lb);
        uint32_t b0 = vr->byte_start <= lb.len ? vr->byte_start : (uint32_t)lb.len;
        uint32_t b1 = vr->byte_end <= lb.len ? vr->byte_end : (uint32_t)lb.len;
        if (b1 < b0) b1 = b0;
        float rel_x = (wx - r.x) + sx - gut_w;
        uint32_t col = doc_x_to_line_offset(ctx, lb.data + b0, b1 - b0, rel_x, fpx, true);
        ig_str_buf_free(&lb);
        return ls + b0 + col;
    }

    uint32_t total_lines = ig_doc_line_count(ctx, rt->doc);
    uint32_t line = rel_y > 0.0f ? (uint32_t)floorf(rel_y / line_h) : 0u;
    if (line >= total_lines) line = total_lines > 0u ? (total_lines - 1u) : 0u;

    uint32_t ls = 0u, le = 0u;
    ig_doc_line_range(ctx, rt->doc, line, &ls, &le);
    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ctx->alloc);
    (void)ig_doc_line_copy(ctx, rt->doc, line, &lb);
    float rel_x = (wx - r.x) + sx - gut_w;
    uint32_t col = doc_x_to_line_offset(ctx, lb.data, (uint32_t)lb.len, rel_x, fpx, true);
    ig_str_buf_free(&lb);
    return ls + col;
}

static void ig_ed_on_down(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ev->button != 0u) return;
    ig_focus_set(ev->ctx, rt->scroll_box);
    ig_pointer_capture(ev->ctx, rt->scroll_box);
    uint32_t pos = ig_ed_hit_pos(ev->ctx, rt, ev->x, ev->y);
    if (ev->click_count >= 3u)      ig_doc_select_line_at(ev->ctx, rt->doc, pos);
    else if (ev->click_count == 2u) ig_doc_select_word_at(ev->ctx, rt->doc, pos);
    else                            ig_doc_set_cursor(ev->ctx, rt->doc, pos, (ev->mods & IG_MOD_SHIFT) != 0u);
    ev->stop_propagation = true;
}

static void ig_ed_on_move(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->scroll_box)) {
        uint32_t pos = ig_ed_hit_pos(ev->ctx, rt, ev->x, ev->y);
        ig_doc_set_cursor(ev->ctx, rt->doc, pos, true);
    }
}

static void ig_ed_on_up(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ig_node_eq(ig_pointer_captured_node(ev->ctx), rt->scroll_box)) {
        ig_pointer_release(ev->ctx);
    }
}

static void ig_ed_on_dbl(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    uint32_t pos = ig_ed_hit_pos(ev->ctx, rt, ev->x, ev->y);
    ig_doc_select_word_at(ev->ctx, rt->doc, pos);
}

static void ig_ed_on_triple(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    uint32_t pos = ig_ed_hit_pos(ev->ctx, rt, ev->x, ev->y);
    ig_doc_select_line_at(ev->ctx, rt->doc, pos);
}

static void ig_ed_on_scroll(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    uint32_t sidx = 0u;
    if (rt->has_synced && ig_node_resolve(ev->ctx, rt->scroll_box, &sidx)) {
        const ig_tokens_t *tok = ig_ctx_tokens(ev->ctx);
        float dpi = ig_node_dpi_scale(ev->ctx, rt->scroll_box);
        if (fabsf(dpi - rt->last_dpi) <= 0.005f) {
            float line_h = ed_line_height(ev->ctx, tok, rt);
            float pad_y  = ed_pad_y(ev->ctx, tok, rt);
            uint32_t total_lines = ig_doc_line_count(ev->ctx, rt->doc);
            if (total_lines == 0u) total_lines = 1u;
            uint32_t total_vrows = (rt->wrap && rt->vrow_count > 0u) ? rt->vrow_count : total_lines;
            uint32_t first_vrow = 0u, vis_count = 0u;
            ed_compute_visible_window(ev->ctx, sidx, pad_y, line_h, total_vrows,
                                      &first_vrow, &vis_count);
            if (first_vrow == rt->last_first_vrow && vis_count == rt->last_vis_count) {
                return; /* smooth sub-line scroll: 0 syntax re-highlighting, 0 layout dirtying */
            }
        }
    }
    ig_ed_sync(ev->ctx, rt, false);
}

static void ig_ed_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (!ctx || !rt || rect.h <= 0.0f) return;
    float dpi = ig_node_dpi_scale(ctx, rt->scroll_box);
    if (fabsf(dpi - rt->last_dpi) > 0.005f ||
        fabsf(rect.h - rt->last_view_h) > 0.5f ||
        fabsf(rect.w - rt->last_view_w) > (rt->wrap ? 1.0f : 8.0f)) {
        ig_ed_sync(ctx, rt, false);
    }
}

static void ig_ed_on_key(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ev->key == IG_KEY_ESCAPE) {
        const char *pre = ig_doc_preedit(ev->ctx, rt->doc, NULL);
        if (pre && pre[0] != '\0') {
            ig_doc_clear_preedit(ev->ctx, rt->doc);
            ev->prevent_default = true;
            return;
        }
        /* WCAG 2.1.2 No Keyboard Trap: Esc cleanly exits editor to next (or prev with Shift) focusable control */
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (ev->mods & IG_MOD_SHIFT) (void)ig_focus_prev(ev->ctx, ev->win);
        else                          (void)ig_focus_next(ev->ctx, ev->win);
        ev->prevent_default = true;
        return;
    }
    if ((ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u && ev->key >= IG_KEY_CHAR) {
        uint32_t ch = ev->key - IG_KEY_CHAR;
        if (ch == 'm' || ch == 'M') {
            rt->tab_moves_focus = !rt->tab_moves_focus;
            ev->prevent_default = true;
            return;
        }
    }
    if (ev->key == IG_KEY_TAB && rt->tab_moves_focus) {
        /* Allow default Tab focus navigation when Tab-moves-focus mode is toggled via Ctrl+M */
        return;
    }
    bool mutated = false;
    if (doc_handle_key_chord(ev->ctx, rt->doc, ev, true, rt->read_only, &mutated)) {
        ev->prevent_default = true;
        if (mutated && rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
    }
}

static void ig_ed_on_text(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (rt->read_only || !ev->text[0]) return;
    ig_doc_commit_preedit(ev->ctx, rt->doc, ev->text, ev->time_ms);
    if (rt->on_change) rt->on_change(ev->ctx, rt->doc, rt->ud);
    ev->prevent_default = true;
}

static void ig_ed_on_ime(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (rt->read_only) return;
    if (ev->type == IG_EV_IME_DELETE_SURROUNDING) {
        if (ig_doc_delete_surrounding(ev->ctx, rt->doc, ev->ime_del_before, ev->ime_del_after, ev->time_ms) &&
            rt->on_change) {
            rt->on_change(ev->ctx, rt->doc, rt->ud);
        }
    } else {
        ig_doc_set_preedit(ev->ctx, rt->doc, ev->ime_preedit, ev->ime_cursor);
    }
    ev->prevent_default = true;
}

static void ig_ed_on_context_menu(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (!rt || ev->prevent_default) return;
    ig_focus_set(ev->ctx, rt->scroll_box);
    if (ig_default_context_menu_for_doc(ev->ctx, ev->win, ev->x, ev->y, rt->doc,
                                        rt->read_only, rt->on_change, rt->ud)) {
        ev->prevent_default = true;
    }
}

static void ig_ed_on_focus_blur(ig_ev_t *ev, void *ud) {
    ig_ed_rt_t *rt = (ig_ed_rt_t *)ud;
    if (ev->type == IG_EV_BLUR) ig_doc_clear_preedit(ev->ctx, rt->doc);
    ig_ed_sync(ev->ctx, rt, false);
}

ig_node_t ig_build_code_editor(ig_ctx_t *ctx, const ig_editor_t *spec) {
    bool is_flush = (spec && spec->flush);
    bool is_wrap  = (spec && spec->wrap);
    ig_node_t box = ig_build_box(ctx, &(ig_box_t){
        .layout = {
            .fill  = spec ? spec->fill : false,
            .w     = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
            .h     = (spec && ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h
                   : ((spec && spec->fill) ? ig_grow(1.0f) : ig_rem(14.0f)),
            .min_h = ig_rem(6.0f),
        },
        .style = {
            .bg_tok     = is_flush ? IG_TOK_SURFACE_BASE : IG_TOK_SURFACE_CARD,
            .border_tok = IG_TOK_NONE,
            .border_w   = 0.0f,
            .radius_rem = is_flush ? 0.0f : 0.45f,
            .elev       = is_flush ? IG_ELEV_0 : IG_ELEV_1,
            .inner_rim  = is_flush ? 0.0f : 0.14f,
        },
        .role       = IG_A11Y_ROLE_TEXTBOX,
        .a11y_label = (spec && spec->a11y_label) ? spec->a11y_label : "Code editor",
    });
    if (ig_node_is_null(box)) return box;

    uint32_t bidx = 0u;
    if (ig_node_resolve(ctx, box, &bidx)) {
        uint8_t sflags = (uint8_t)(IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW | IG_LH_AUTO_GUTTER);
        if (!is_wrap) sflags |= (uint8_t)IG_LH_SCROLL_X;
        ctx->nodes.layout_hot[bidx].flags |= sflags;
        ctx->nodes.style_hot[bidx].cursor         = (uint8_t)IG_CURSOR_TEXT;
    }
    ig_a11y_set_states(ctx, box, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_description(ctx, box, "Tab moves focus (Ctrl+M toggles Tab indent, Ctrl+]/Ctrl+[ indents/outdents, Escape exits)");

    ig_ed_rt_t *rt = (ig_ed_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_ed_rt_t));
    if (!rt) return box;
    rt->alloc           = ctx->alloc;
    rt->ctx             = ctx;
    rt->owner_scope     = ig_scope_current(ctx);
    rt->scroll_box      = box;
    rt->lang            = spec ? spec->lang : IG_LANG_NONE;
    if (spec && spec->lang_name && spec->lang_name[0]) {
        snprintf(rt->lang_name, sizeof(rt->lang_name), "%s", spec->lang_name);
    }
    rt->line_numbers    = spec ? spec->line_numbers : true;
    rt->read_only       = spec ? spec->read_only : false;
    rt->compact         = spec ? spec->compact : false;
    rt->flush           = is_flush;
    rt->wrap            = is_wrap;
    rt->tab_moves_focus = true; /* WCAG 2.1.2 No Keyboard Trap: Tab/Shift+Tab move focus by default; Ctrl+M toggles Tab indent */
    rt->on_change       = spec ? spec->on_change : NULL;
    rt->ud              = spec ? spec->ud : NULL;

    if (spec && !ig_doc_is_null(spec->doc)) {
        rt->doc      = spec->doc;
        rt->owns_doc = false;
    } else {
        rt->doc      = ig_doc_create(ctx, "");
        rt->owns_doc = true;
    }
    ig_node_set_user_id(ctx, box, (uint64_t)rt->doc.raw);

    rt->spacer_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, box, rt->spacer_box);
    ig_node_set_pointer_events(ctx, rt->spacer_box, IG_PE_NONE);

    /* Active line highlight band */
    rt->active_line_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, rt->spacer_box, rt->active_line_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos     = IG_POS_ABSOLUTE;
        li.display = IG_DISPLAY_NONE;
        ig_node_set_layout(ctx, rt->active_line_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_tok         = IG_TOK_SURFACE_HOVER;
        st.opacity        = 0.42f;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->active_line_box, &st);
    }

    /* Crisp 2px SDF caret bar */
    rt->caret_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, rt->spacer_box, rt->caret_box);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos     = IG_POS_ABSOLUTE;
        li.display = IG_DISPLAY_NONE;
        ig_node_set_layout(ctx, rt->caret_box, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind        = IG_BG_SOLID;
        st.bg_tok         = IG_TOK_ACCENT_FG;
        st.radius         = ig_radii_all(0.0f);
        st.z_index        = 8;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, rt->caret_box, &st);
    }

    ig_on_cleanup(ctx, ig_ed_cleanup, rt);
    ig_effect_create(ctx, ig_ed_effect, rt);

    ig_node_on(ctx, box, IG_EV_POINTER_DOWN, false, ig_ed_on_down,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_MOVE, false, ig_ed_on_move,       rt);
    ig_node_on(ctx, box, IG_EV_POINTER_UP,     false, ig_ed_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_POINTER_CANCEL, false, ig_ed_on_up,         rt);
    ig_node_on(ctx, box, IG_EV_DBLCLICK,       false, ig_ed_on_dbl,        rt);
    ig_node_on(ctx, box, IG_EV_TRIPLECLICK,  false, ig_ed_on_triple,     rt);
    ig_node_on(ctx, box, IG_EV_SCROLL,       false, ig_ed_on_scroll,     rt);
    ig_node_on(ctx, box, IG_EV_KEY_DOWN,     false, ig_ed_on_key,        rt);
    ig_node_on(ctx, box, IG_EV_TEXT_INPUT,   false, ig_ed_on_text,       rt);
    ig_node_on(ctx, box, IG_EV_IME_PREEDIT,  false, ig_ed_on_ime,        rt);
    ig_node_on(ctx, box, IG_EV_IME_DELETE_SURROUNDING, false, ig_ed_on_ime, rt);
    ig_node_on(ctx, box, IG_EV_FOCUS,        false, ig_ed_on_focus_blur,   rt);
    ig_node_on(ctx, box, IG_EV_BLUR,         false, ig_ed_on_focus_blur,   rt);
    ig_node_on(ctx, box, IG_EV_CONTEXT_MENU, false, ig_ed_on_context_menu, rt);
    ig_node_on_layout(ctx, box, ig_ed_on_layout, rt);

    ctx->build_last = box;
    return box;
}

ig_doc_t ig_node_get_doc(const ig_ctx_t *ctx, ig_node_t node) {
    uint64_t uid = ig_node_user_id(ctx, node);
    if ((uid >> 63) != 0u) return IG_DOC_NULL;
    ig_doc_t d = { (uint32_t)uid };
    return ig_doc_is_alive(ctx, d) ? d : IG_DOC_NULL;
}
