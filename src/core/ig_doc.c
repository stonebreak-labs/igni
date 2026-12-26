#include "ig_doc_internal.h"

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

static void ig_doc_shutdown_ctx(ig_ctx_t *ctx) {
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
    g_ig_doc_hooks_registered = 1u;
    g_ig_textbox_registered   = 1u;
    ctx->doc_shutdown_fn      = ig_doc_shutdown_ctx;
    ctx->doc_is_alive_fn      = ig_doc_is_alive;
    ctx->doc_set_preedit_fn   = ig_doc_set_preedit;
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


#include "ig_doc_ops.h"
