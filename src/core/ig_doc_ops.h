#ifndef IG_DOC_OPS_H
#define IG_DOC_OPS_H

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


static void ig_def_cmenu_doc_cut(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || ctx->cmenu_doc_read_only || !ig_doc_is_alive(ctx, ctx->cmenu_doc)) return;
    if (ig_doc_cut(ctx, ctx->cmenu_doc, (uint64_t)ig_now_ms_f64(ctx)) && ctx->cmenu_doc_on_change) {
        ctx->cmenu_doc_on_change(ctx, ctx->cmenu_doc, ctx->cmenu_doc_ud);
    }
}

static void ig_def_cmenu_doc_copy(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || !ig_doc_is_alive(ctx, ctx->cmenu_doc)) return;
    (void)ig_doc_copy(ctx, ctx->cmenu_doc);
}

static void ig_def_cmenu_doc_paste(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || ctx->cmenu_doc_read_only || !ig_doc_is_alive(ctx, ctx->cmenu_doc)) return;
    if (ig_doc_paste(ctx, ctx->cmenu_doc, (uint64_t)ig_now_ms_f64(ctx)) && ctx->cmenu_doc_on_change) {
        ctx->cmenu_doc_on_change(ctx, ctx->cmenu_doc, ctx->cmenu_doc_ud);
    }
}

static void ig_def_cmenu_doc_select_all(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    if (!ctx || !ig_doc_is_alive(ctx, ctx->cmenu_doc)) return;
    ig_doc_select_all(ctx, ctx->cmenu_doc);
}

bool ig_default_context_menu_for_doc(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                                     ig_doc_t doc, bool read_only,
                                     ig_text_change_fn on_change, void *ud) {
    if (!ctx || !ig_doc_is_alive(ctx, doc)) return false;
    ig_context_menu_t *menu = ig_win_menu(ctx, win);
    if (!menu) return false;
    ctx->cmenu_doc           = doc;
    ctx->cmenu_doc_read_only = read_only;
    ctx->cmenu_doc_on_change = on_change;
    ctx->cmenu_doc_ud        = ud;

    bool has_sel = ig_doc_has_selection(ctx, doc);
    bool has_txt = ig_doc_len(ctx, doc) > 0u;
    const ig_menu_item_t items[5] = {
        { .label = "Cut",        .shortcut = "Ctrl+X", .disabled = read_only || !has_sel, .on_select = ig_def_cmenu_doc_cut },
        { .label = "Copy",       .shortcut = "Ctrl+C", .disabled = !has_sel,              .on_select = ig_def_cmenu_doc_copy },
        { .label = "Paste",      .shortcut = "Ctrl+V", .disabled = read_only,             .on_select = ig_def_cmenu_doc_paste },
        { .separator = true },
        { .label = "Select All", .shortcut = "Ctrl+A", .disabled = !has_txt,              .on_select = ig_def_cmenu_doc_select_all },
    };
    ig_context_menu_open(menu, x, y, items, 5u);
    return ig_context_menu_is_open(menu);
}

#endif /* IG_DOC_OPS_H */
