#include "ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Core-First Find-in-Page Service (Ctrl+F / Cmd+F) ====================
 * 100% pure ISO C11, zero OS/GPU/POSIX/font/image headers.
 * Self-contained translation unit: apps that never call `ig_win_find()` dead-code-strip
 * this entire subsystem to 0 bytes with zero per-node overhead in hot SoA slabs.
 */

#define IG_FIND_MAX_MATCHES  65536u
#define IG_FIND_MAX_SOURCES  32u

typedef struct {
    uint32_t         id;
    bool             active;
    ig_find_source_t src;
} ig_find_src_slot_t;

typedef struct {
    uint32_t node_raw;
    uint32_t first_idx;
    uint32_t count;
} ig_find_node_range_t;

typedef struct {
    ig_node_t node;
    ig_doc_t  doc;
    int32_t   ver;
} ig_find_doc_watch_t;

struct ig_find {
    ig_alloc_t            alloc;
    ig_ctx_t             *ctx;
    ig_win_t              win;
    ig_node_t             win_root;
    ig_node_t             portal_root;
    struct ig_find       *next;

    /* Floating frosted crystal-glass Find bar nodes */
    ig_node_t             overlay_root;
    ig_node_t             card;
    ig_node_t             input_node;
    ig_node_t             counter_node;
    ig_node_t             case_btn;
    ig_node_t             case_lbl;
    ig_node_t             prev_btn;
    ig_node_t             next_btn;
    ig_node_t             close_btn;
    ig_doc_t              query_doc;

    uint32_t              key_lid;
    bool                  open;
    bool                  ovl_counted;
    bool                  case_sensitive;
    bool                  syncing_query;
    bool                  has_doc_matches;
    ig_node_t             restore_focus;

    /* Current query string */
    char                 *query;
    uint32_t              query_len;
    uint32_t              query_cap;

    /* Compact flat match array (0 B per-node SoA overhead) */
    ig_find_match_t      *matches;
    uint32_t              match_count;
    uint32_t              match_cap;
    int32_t               active_idx;

    /* Sorted per-node index for O(log N) lookup in ig_render_plan_compile */
    ig_find_node_range_t *node_ranges;
    uint32_t              node_range_count;
    uint32_t              node_range_cap;

    /* Watched doc-backed editors for automatic live re-indexing on edits */
    ig_find_doc_watch_t  *doc_watches;
    uint32_t              doc_watch_count;
    uint32_t              doc_watch_cap;

    /* Optional external/virtualized search sources (e.g. IG_VLIST) */
    ig_find_src_slot_t    sources[IG_FIND_MAX_SOURCES];
    uint32_t              next_source_id;

    /* Scene mutation fingerprint for zero-cost change detection */
    uint32_t              indexed_alive_count;
    uint32_t              indexed_node_count;
    uint64_t              indexed_layout_passes;
    uint32_t              indexed_source_gen;
    uint32_t              source_gen;

    /* Reusable scratch buffer for doc text extraction */
    ig_str_buf_t          scratch_buf;
};

/* ==================== Forward Declarations ==================== */

static void find_reindex_internal(ig_find_t *f, bool preserve_active, bool scroll_to_active);
static void find_scroll_to_match(ig_find_t *f, const ig_find_match_t *m);
static void find_update_counter(ig_find_t *f, bool paint_only);
static void find_mark_node_paint(ig_ctx_t *ctx, ig_node_t node);

/* ==================== Overlay & Portal Helpers ==================== */

static ig_find_t *find_for_win(const ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx || ig_win_is_null(win)) return NULL;
    for (ig_find_t *cur = (ig_find_t *)ctx->find_head; cur; cur = cur->next) {
        if (ig_win_eq(cur->win, win)) return cur;
    }
    return NULL;
}

static ig_find_t *find_for_widx(const ig_ctx_t *ctx, uint32_t widx) {
    if (!ctx || widx >= ctx->wins.count || !ctx->wins.alive[widx]) return NULL;
    ig_win_t win = { ig_handle_make(widx, ctx->wins.generation[widx]) };
    return find_for_win(ctx, win);
}

static ig_node_t find_portal_root(const ig_ctx_t *ctx, ig_node_t start, ig_node_t fallback) {
    ig_node_t cur = start;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_is_portal_root(ctx, cur)) return cur;
        cur = ig_node_parent(ctx, cur);
    }
    return fallback;
}

static bool find_node_is_descendant(const ig_ctx_t *ctx, ig_node_t node, ig_node_t anc) {
    ig_node_t cur = node;
    uint32_t guard = 0u;
    while (!ig_node_is_null(cur) && guard++ < 256u) {
        if (ig_node_eq(cur, anc)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

static void find_ovl_set_open(ig_ctx_t *ctx, bool *counted, bool open) {
    if (!ctx || !counted) return;
    if (open && !*counted) {
        ctx->overlay_open[IG_OVL_FIND]++;
        *counted = true;
    } else if (!open && *counted) {
        if (ctx->overlay_open[IG_OVL_FIND] > 0u) ctx->overlay_open[IG_OVL_FIND]--;
        *counted = false;
    }
}

static bool find_ovl_higher_open(const ig_ctx_t *ctx) {
    if (!ctx) return false;
    for (uint32_t i = 0u; i < (uint32_t)IG_OVL_FIND; i++) {
        if (ctx->overlay_open[i] > 0u) return true;
    }
    return false;
}

static uint8_t find_role_weight(ig_type_role_t role) {
    switch (role) {
        case IG_TYPE_DISPLAY:
        case IG_TYPE_H1: return 3u;
        case IG_TYPE_H2: return 2u;
        case IG_TYPE_H3: return 1u;
        default:         return 0u;
    }
}

static float find_weight_scale(uint8_t wt, bool mono) {
    if (mono || wt == 0u) return 1.0f;
    if (wt >= 3u) return 1.06f;
    if (wt == 2u) return 1.04f;
    return 1.02f;
}

static float find_measure_run_exact(const ig_ctx_t *ctx, const char *s, size_t len,
                                    float fpx, bool mono, uint8_t wt) {
    if (!s || len == 0u) return 0.0f;
    if (wt == 0u || mono) {
        return ig_measure_advance_px(ctx, s, len, fpx, mono);
    }
    if (ctx && ctx->measure_text_w) {
        float w = ctx->measure_text_w(s, len, fpx, mono, wt, false, 1e6f, ctx->measure_text_ud).x;
        return w > 1.0f ? (w - 1.0f) : w;
    }
    return ig_measure_advance_px(ctx, s, len, fpx, mono) * find_weight_scale(wt, mono);
}

static const ig_text_span_t *find_span_at(const ig_text_span_t *spans, uint32_t span_count,
                                          uint32_t pos, uint32_t limit, uint32_t *out_end) {
    uint32_t next_start = limit;
    for (uint32_t si = 0u; si < span_count; si++) {
        uint32_t s0 = spans[si].start;
        uint32_t s1 = s0 + spans[si].len;
        if (s1 <= s0) continue;
        if (pos >= s0 && pos < s1) {
            *out_end = (s1 < limit) ? s1 : limit;
            return &spans[si];
        }
        if (s0 > pos && s0 < next_start) next_start = s0;
    }
    *out_end = next_start;
    return NULL;
}

/* Exact spanned text measurement matching ig_layout.c / Vulkan / WASM (including inline code pills) */
static float find_measure_spanned_range(const ig_ctx_t *ctx, const char *txt,
                                        const ig_text_span_t *spans, uint32_t span_count,
                                        float fpx, bool base_mono, uint8_t base_wt,
                                        uint32_t r0, uint32_t r1) {
    float total = 0.0f;
    uint32_t p = r0;
    while (p < r1) {
        uint32_t run_end = r1;
        const ig_text_span_t *sp = find_span_at(spans, span_count, p, r1, &run_end);
        bool rmono = base_mono || (sp != NULL && sp->monospace);
        uint8_t rwt = (sp != NULL && sp->bold) ? 3u : base_wt;
        float rfpx = ig_span_font_px(sp, fpx, base_mono);
        ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
        total += ins.left_outer + ins.left_inner
               + find_measure_run_exact(ctx, txt + p, (size_t)(run_end - p), rfpx, rmono, rwt)
               + ins.right_inner + ins.right_outer;
        p = run_end;
    }
    return total;
}

/* ==================== Node Range Index (O(log N) Lookup) ==================== */

static void find_build_node_ranges(ig_find_t *f) {
    f->node_range_count = 0u;
    if (f->match_count == 0u) return;

    /* Matches are appended grouped per-node during scene walk; collect runs then sort by node_raw */
    uint32_t i = 0u;
    while (i < f->match_count) {
        uint32_t raw = f->matches[i].node.raw;
        uint32_t j = i + 1u;
        while (j < f->match_count && f->matches[j].node.raw == raw) j++;

        if (raw != 0u) {
            if (f->node_range_count >= f->node_range_cap) {
                uint32_t ncap = f->node_range_cap ? (f->node_range_cap * 2u) : 32u;
                ig_find_node_range_t *nr = (ig_find_node_range_t *)ig_mem_realloc(
                    &f->alloc, f->node_ranges, (size_t)ncap * sizeof(ig_find_node_range_t));
                if (!nr) return;
                f->node_ranges    = nr;
                f->node_range_cap = ncap;
            }
            f->node_ranges[f->node_range_count++] = (ig_find_node_range_t){ raw, i, j - i };
        }
        i = j;
    }

    /* Insertion sort by node_raw (small/nearly-monotonic, 0 extra allocs, pure C11) */
    for (uint32_t a = 1u; a < f->node_range_count; a++) {
        ig_find_node_range_t key = f->node_ranges[a];
        uint32_t b = a;
        while (b > 0u && f->node_ranges[b - 1u].node_raw > key.node_raw) {
            f->node_ranges[b] = f->node_ranges[b - 1u];
            b--;
        }
        f->node_ranges[b] = key;
    }
}

static bool find_lookup_node_range(const ig_find_t *f, uint32_t node_raw,
                                   uint32_t *out_first, uint32_t *out_count) {
    if (!f || f->node_range_count == 0u || node_raw == 0u) return false;
    uint32_t lo = 0u, hi = f->node_range_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        uint32_t r = f->node_ranges[mid].node_raw;
        if (r < node_raw) lo = mid + 1u;
        else hi = mid;
    }
    if (lo >= f->node_range_count || f->node_ranges[lo].node_raw != node_raw) return false;
    if (out_first) *out_first = f->node_ranges[lo].first_idx;
    if (out_count) *out_count = f->node_ranges[lo].count;
    return true;
}

/* ==================== UTF-8 Safe Substring Search Engine ==================== */

static inline uint8_t find_fold_ascii(uint8_t c) {
    return (c >= 'A' && c <= 'Z') ? (uint8_t)(c + 32u) : c;
}

static bool find_push_match(ig_find_t *f, ig_node_t node, uint32_t start_byte,
                            uint32_t end_byte, uint32_t line_idx, uint32_t source_id) {
    if (!f || f->match_count >= IG_FIND_MAX_MATCHES) return false;
    if (f->match_count >= f->match_cap) {
        uint32_t ncap = f->match_cap ? (f->match_cap * 2u) : 64u;
        if (ncap > IG_FIND_MAX_MATCHES) ncap = IG_FIND_MAX_MATCHES;
        ig_find_match_t *nm = (ig_find_match_t *)ig_mem_realloc(
            &f->alloc, f->matches, (size_t)ncap * sizeof(ig_find_match_t));
        if (!nm) return false;
        f->matches   = nm;
        f->match_cap = ncap;
    }
    f->matches[f->match_count++] = (ig_find_match_t){
        .node       = node,
        .start_byte = start_byte,
        .end_byte   = end_byte,
        .line_idx   = line_idx,
        .source_id  = source_id,
    };
    return true;
}

static void find_push_doc_watch(ig_find_t *f, ig_node_t node, ig_doc_t doc, int32_t ver) {
    if (!f) return;
    if (f->doc_watch_count >= f->doc_watch_cap) {
        uint32_t ncap = f->doc_watch_cap ? (f->doc_watch_cap * 2u) : 8u;
        ig_find_doc_watch_t *nw = (ig_find_doc_watch_t *)ig_mem_realloc(
            &f->alloc, f->doc_watches, (size_t)ncap * sizeof(ig_find_doc_watch_t));
        if (!nw) return;
        f->doc_watches   = nw;
        f->doc_watch_cap = ncap;
    }
    f->doc_watches[f->doc_watch_count++] = (ig_find_doc_watch_t){ node, doc, ver };
}

static uint32_t find_search_text(ig_find_t *f, ig_node_t node, const char *hay, uint32_t hlen) {
    if (!hay || hlen == 0u || !f->query || f->query_len == 0u || f->query_len > hlen) return 0u;
    const uint8_t *h = (const uint8_t *)hay;
    const uint8_t *q = (const uint8_t *)f->query;
    uint32_t qlen = f->query_len;
    bool cs = f->case_sensitive;
    uint8_t q0 = cs ? q[0] : find_fold_ascii(q[0]);

    uint32_t found = 0u;
    uint32_t line_idx = 0u;
    uint32_t limit = hlen - qlen;
    uint32_t i = 0u;
    while (i <= limit) {
        uint8_t c = cs ? h[i] : find_fold_ascii(h[i]);
        if (c == q0) {
            bool ok = true;
            if (cs) {
                ok = (qlen == 1u) || (memcmp(h + i + 1u, q + 1u, (size_t)(qlen - 1u)) == 0);
            } else {
                for (uint32_t j = 1u; j < qlen; j++) {
                    if (find_fold_ascii(h[i + j]) != find_fold_ascii(q[j])) {
                        ok = false;
                        break;
                    }
                }
            }
            if (ok) {
                if (!find_push_match(f, node, i, i + qlen, line_idx, 0u)) break;
                found++;
                for (uint32_t k = 0u; k < qlen; k++) {
                    if (h[i + k] == '\n') line_idx++;
                }
                i += qlen;
                continue;
            }
        }
        if (h[i] == '\n') line_idx++;
        i++;
    }
    return found;
}

static int32_t find_doc_ver(const ig_ctx_t *ctx, ig_doc_t doc) {
    ig_sig_t vs = ig_doc_version_sig(ctx, doc);
    uint32_t sidx = 0u;
    if (!ig_sig_resolve(ctx, vs, &sidx)) return 0;
    return ctx->sigs.val_i32[sidx];
}

static void find_walk_subtree(ig_find_t *f, uint32_t idx, uint32_t depth) {
    ig_ctx_t *ctx = f->ctx;
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx] || depth > 128u) return;

    ig_node_t h = ig_node_from_idx(ctx, idx);
    if (ig_node_eq(h, f->overlay_root)) return;
    if (ig_node_is_display_hidden(ctx, idx)) return;
    if (ctx->nodes.style_hot[idx].opacity <= 0.001f) return;
    if ((ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) != 0u) return;

    /* Check ig_doc_t-backed text editors (IG_TEXTFIELD, IG_TEXTAREA, IG_CODE_EDITOR) first */
    if (ig_node_a11y_role(ctx, idx) == IG_A11Y_ROLE_TEXTBOX) {
        ig_doc_t doc = ig_node_get_doc(ctx, h);
        if (!ig_doc_is_null(doc)) {
            int32_t dver = find_doc_ver(ctx, doc);
            find_push_doc_watch(f, h, doc, dver);
            if (ig_doc_get_text(ctx, doc, &f->scratch_buf) && f->scratch_buf.len > 0u) {
                uint32_t n = find_search_text(f, h, f->scratch_buf.data, (uint32_t)f->scratch_buf.len);
                if (n > 0u) f->has_doc_matches = true;
            }
            /* Skip internal child text/gutter/placeholder nodes to avoid double counting */
            return;
        }
    }

    if (ctx->nodes.kind[idx] == IG_NODE_TEXT) {
        const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
        if (cn && cn->text && cn->text_len > 0u) {
            (void)find_search_text(f, h, cn->text, cn->text_len);
        }
        return;
    }

    for (uint32_t c = ctx->nodes.first_child[idx];
         c != IG_INVALID_IDX;
         c = ctx->nodes.next_sib[c]) {
        find_walk_subtree(f, c, depth + 1u);
    }
}

typedef struct {
    ig_find_t *find;
    uint32_t   source_id;
} ig_find_emit_ctx_t;

static void find_source_emit_cb(ig_find_t *find, ig_node_t host_node,
                                uint32_t start_byte, uint32_t end_byte,
                                uint32_t item_or_line_idx, void *emit_ud) {
    ig_find_emit_ctx_t *ec = (ig_find_emit_ctx_t *)emit_ud;
    if (!find || !ec || end_byte <= start_byte) return;
    (void)find_push_match(find, host_node, start_byte, end_byte, item_or_line_idx, ec->source_id);
}

/* ==================== Highlight Emission (Render Plan Hook) ==================== */

static void find_emit_range_quads(ig_ctx_t *ctx, ig_render_plan_t *plan,
                                  uint32_t idx, ig_node_t h,
                                  const ig_node_content_t *cn,
                                  const ig_layout_out_t *lo,
                                  uint32_t slo, uint32_t shi, bool is_active) {
    if (!cn || cn->text_len == 0u || shi <= slo) return;
    if (slo >= cn->text_len) return;
    if (shi > cn->text_len) shi = cn->text_len;

    float fpx = ig_tok_font_px(&ctx->tokens, cn->type_role);
    bool mono = cn->monospace || ig_type_role_is_mono(cn->type_role);
    uint8_t wt = find_role_weight(cn->type_role);
    float line_h = ceilf(fpx * 1.38f);
    float max_w = lo->rect.w > 1.0f ? lo->rect.w : 1e6f;

    /* Warm amber tint for matches; brighter electric-cyan + crisp rim for the active match */
    ig_rgba_t fill_col = is_active
        ? ig_rgba_a(ctx->tokens.accent, ctx->tokens.is_dark ? 0.46f : 0.36f)
        : ig_rgba_a(ctx->tokens.warning_bg, ctx->tokens.is_dark ? 0.34f : 0.28f);
    float bd_w = is_active ? 1.0f : 0.0f;
    ig_rgba_t bd_col = is_active
        ? ig_rgba_a(ctx->tokens.accent_fg, ctx->tokens.is_dark ? 0.85f : 0.78f)
        : ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);

    if (cn->spans && cn->span_count > 0u) {
        /* Exact spanned word-wrap matching ig_layout.c / Vulkan / WASM (IG_PROSE inline pills) */
        float ly = lo->rect.y;
        uint32_t pos = 0u;
        while (pos < cn->text_len) {
            if (cn->text[pos] == '\n') {
                ly += line_h;
                pos++;
                continue;
            }
            uint32_t ls = pos, le = pos;
            if (!cn->wrap) {
                while (pos < cn->text_len && cn->text[pos] != '\n') pos++;
                le = pos;
                if (le > ls && cn->text[le - 1u] == '\r') le--;
            } else {
                while (pos < cn->text_len && cn->text[pos] == ' ') pos++;
                ls = pos;
                le = pos;
                float line_w = 0.0f, pending_sp_w = 0.0f;
                while (pos < cn->text_len && cn->text[pos] != '\n') {
                    if (cn->text[pos] == ' ') {
                        uint32_t sp0 = pos;
                        while (pos < cn->text_len && cn->text[pos] == ' ') pos++;
                        if (line_w > 0.0f) {
                            pending_sp_w += find_measure_spanned_range(
                                ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, sp0, pos);
                        }
                        continue;
                    }
                    uint32_t ws = pos;
                    while (pos < cn->text_len && cn->text[pos] != ' ' && cn->text[pos] != '\n') pos++;
                    float ww = find_measure_spanned_range(
                        ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, ws, pos);
                    float need = line_w + pending_sp_w + ww;
                    if (line_w > 0.0f && max_w > fpx * 1.5f && need > max_w + 0.5f) {
                        pos = ws;
                        break;
                    }
                    line_w = need;
                    pending_sp_w = 0.0f;
                    le = pos;
                }
            }

            if (shi > ls && slo < le) {
                uint32_t r0 = slo > ls ? slo : ls;
                uint32_t r1 = shi < le ? shi : le;
                float align_dx = 0.0f;
                if (cn->text_align != 0u && le > ls) {
                    float lw = find_measure_spanned_range(
                        ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, ls, le);
                    if (cn->text_align == (uint8_t)IG_TEXT_CENTER) {
                        align_dx = fmaxf(0.0f, (lo->rect.w - lw) * 0.5f);
                    } else if (cn->text_align == (uint8_t)IG_TEXT_RIGHT) {
                        align_dx = fmaxf(0.0f, lo->rect.w - lw);
                    }
                }
                float x0 = (r0 > ls)
                    ? find_measure_spanned_range(ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, ls, r0)
                    : 0.0f;
                float x1 = (r1 > ls)
                    ? find_measure_spanned_range(ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, ls, r1)
                    : 0.0f;
                if (x1 > x0 + 0.5f) {
                    ig_rect_t qr = { lo->rect.x + align_dx + x0, ly, x1 - x0, line_h };
                    ig_render_plan_push_highlight_rect(plan, h, qr, 3.0f, fill_col, bd_w, bd_col);
                }
            }
            ly += line_h;
            if (pos < cn->text_len && cn->text[pos] == '\n') pos++;
        }
        (void)idx;
        return;
    }

    /* Plain / wrapped IG_NODE_TEXT (matches ig_render_plan.c sel_anchor/sel_cursor loop 1:1) */
    float space_w = find_measure_run_exact(ctx, " ", 1u, fpx, mono, wt);
    float ly = lo->rect.y;
    uint32_t i = 0u;
    while (i < cn->text_len) {
        uint32_t ls = i, le = i;
        if (cn->text[i] == '\n') {
            i++;
        } else if (!cn->wrap) {
            while (i < cn->text_len && cn->text[i] != '\n') i++;
            le = i;
            if (i < cn->text_len && cn->text[i] == '\n') i++;
        } else {
            float cur_w = 0.0f;
            while (i < cn->text_len && cn->text[i] != '\n') {
                uint32_t ws = i;
                while (i < cn->text_len && cn->text[i] != ' ' && cn->text[i] != '\n') i++;
                uint32_t wl = i - ws;
                float ww = wl > 0u ? find_measure_run_exact(ctx, cn->text + ws, wl, fpx, mono, wt) : 0.0f;
                if (cur_w > 0.0f && cur_w + ww > max_w + 1.5f) { i = ws; break; }
                cur_w += ww;
                le = i;
                if (i < cn->text_len && cn->text[i] == ' ') { cur_w += space_w; i++; }
            }
            if (i < cn->text_len && cn->text[i] == '\n') i++;
        }

        if (shi > ls && slo < le) {
            uint32_t r0 = slo > ls ? (slo - ls) : 0u;
            uint32_t r1 = shi < le ? (shi - ls) : (le - ls);
            float align_dx = 0.0f;
            if (cn->text_align != 0u && le > ls) {
                float lw = find_measure_run_exact(ctx, cn->text + ls, le - ls, fpx, mono, wt);
                if (cn->text_align == (uint8_t)IG_TEXT_CENTER) {
                    align_dx = fmaxf(0.0f, (lo->rect.w - lw) * 0.5f);
                } else if (cn->text_align == (uint8_t)IG_TEXT_RIGHT) {
                    align_dx = fmaxf(0.0f, lo->rect.w - lw);
                }
            }
            float x0 = r0 > 0u ? find_measure_run_exact(ctx, cn->text + ls, r0, fpx, mono, wt) : 0.0f;
            float x1 = r1 > 0u ? find_measure_run_exact(ctx, cn->text + ls, r1, fpx, mono, wt) : 0.0f;
            if (x1 > x0 + 0.5f) {
                ig_rect_t qr = { lo->rect.x + align_dx + x0, ly, x1 - x0, line_h };
                ig_render_plan_push_highlight_rect(plan, h, qr, 3.0f, fill_col, bd_w, bd_col);
            }
        }
        ly += line_h;
    }
}

static void ig_find_emit_highlights_hook(ig_ctx_t *ctx, uint32_t idx, ig_render_plan_t *plan) {
    if (!ctx || !plan || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return;
    uint16_t widx = ctx->nodes.window_idx[idx];
    if (widx == IG_INVALID_WIN_IDX) return;
    ig_find_t *f = find_for_widx(ctx, (uint32_t)widx);
    if (!f || !f->open || f->match_count == 0u) return;

    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    if (!cn || cn->text_len == 0u) return;

    ig_node_t h = ig_node_from_idx(ctx, idx);
    uint32_t first = 0u, cnt = 0u;

    /* 1. Direct match on IG_NODE_TEXT (plain, wrapped, IG_PROSE spans, headings, tables, buttons) */
    if (find_lookup_node_range(f, h.raw, &first, &cnt)) {
        for (uint32_t k = 0u; k < cnt; k++) {
            uint32_t mi = first + k;
            const ig_find_match_t *m = &f->matches[mi];
            bool active = (f->active_idx >= 0 && (uint32_t)f->active_idx == mi);
            find_emit_range_quads(ctx, plan, idx, h, cn, lo, m->start_byte, m->end_byte, active);
        }
        return;
    }

    /* 2. Internal visual-line IG_NODE_TEXT inside a doc-backed editor (TextField / TextArea / CodeEditor) */
    if (!f->has_doc_matches) return;
    uint64_t uid = ig_node_user_id(ctx, h);
    if ((uid >> 63) != 0u) {
        /* Tagged visual row node (IG_CODE_EDITOR sl->code_txt or IG_TEXTAREA sl->txt_node) */
        uint32_t row_doc_start = (uint32_t)(uid & 0xFFFFFFFFu);
        uint32_t row_doc_end = row_doc_start + cn->text_len;
        uint32_t anc = ctx->nodes.parent[idx];
        for (uint32_t hop = 0u; hop < 3u && anc != IG_INVALID_IDX; hop++) {
            if (ig_node_a11y_role(ctx, anc) == IG_A11Y_ROLE_TEXTBOX) {
                ig_node_t ed_h = ig_node_from_idx(ctx, anc);
                if (find_lookup_node_range(f, ed_h.raw, &first, &cnt)) {
                    for (uint32_t k = 0u; k < cnt; k++) {
                        uint32_t mi = first + k;
                        const ig_find_match_t *m = &f->matches[mi];
                        if (m->end_byte <= row_doc_start || m->start_byte >= row_doc_end) continue;
                        uint32_t l0 = m->start_byte > row_doc_start ? (m->start_byte - row_doc_start) : 0u;
                        uint32_t l1 = m->end_byte < row_doc_end ? (m->end_byte - row_doc_start) : cn->text_len;
                        bool active = (f->active_idx >= 0 && (uint32_t)f->active_idx == mi);
                        find_emit_range_quads(ctx, plan, idx, h, cn, lo, l0, l1, active);
                    }
                }
                return;
            }
            anc = ctx->nodes.parent[anc];
        }
    } else {
        /* IG_TEXTFIELD direct child text_node (doc byte offset 0) */
        uint32_t pidx = ctx->nodes.parent[idx];
        if (pidx != IG_INVALID_IDX && ig_node_a11y_role(ctx, pidx) == IG_A11Y_ROLE_TEXTBOX) {
            ig_node_t ed_h = ig_node_from_idx(ctx, pidx);
            if (find_lookup_node_range(f, ed_h.raw, &first, &cnt)) {
                for (uint32_t k = 0u; k < cnt; k++) {
                    uint32_t mi = first + k;
                    const ig_find_match_t *m = &f->matches[mi];
                    bool active = (f->active_idx >= 0 && (uint32_t)f->active_idx == mi);
                    find_emit_range_quads(ctx, plan, idx, h, cn, lo, m->start_byte, m->end_byte, active);
                }
            }
        }
    }
}

/* ==================== Live Scene Mutation Detection ==================== */

static bool find_needs_reindex(const ig_find_t *f) {
    if (!f || !f->open || f->query_len == 0u) return false;
    const ig_ctx_t *ctx = f->ctx;
    if (ctx->nodes.alive_count != f->indexed_alive_count ||
        ctx->nodes.count != f->indexed_node_count ||
        ctx->layout_stats.layout_pass_count != f->indexed_layout_passes ||
        f->source_gen != f->indexed_source_gen) {
        return true;
    }
    for (uint32_t i = 0u; i < f->doc_watch_count; i++) {
        if (!ig_node_is_alive(ctx, f->doc_watches[i].node) ||
            !ig_doc_is_alive(ctx, f->doc_watches[i].doc)) {
            return true;
        }
        int32_t cur_v = find_doc_ver(ctx, f->doc_watches[i].doc);
        if (cur_v != f->doc_watches[i].ver) return true;
    }
    for (uint32_t i = 0u; i < f->node_range_count; i++) {
        ig_node_t h = { f->node_ranges[i].node_raw };
        uint32_t nidx = 0u;
        if (!ig_node_resolve(ctx, h, &nidx) || ig_node_is_display_hidden(ctx, nidx)) {
            return true;
        }
    }
    return false;
}

static void ig_find_pre_compile_hook(ig_ctx_t *ctx, ig_win_t win) {
    ig_find_t *f = find_for_win(ctx, win);
    if (!f || !f->open) return;
    if (find_needs_reindex(f)) {
        find_reindex_internal(f, true, false);
    }
}

static bool ig_find_has_win_hook(const ig_ctx_t *ctx, ig_win_t win) {
    return find_for_win(ctx, win) != NULL;
}

static bool ig_find_is_open_win_hook(const ig_ctx_t *ctx, ig_win_t win) {
    ig_find_t *f = find_for_win(ctx, win);
    return f != NULL && f->open;
}

/* ==================== Exact Match Geometry & Nested Scroll-to-Match ==================== */

static bool find_compute_text_match_rect(const ig_ctx_t *ctx, uint32_t idx,
                                         uint32_t slo, uint32_t shi, ig_rect_t *out_rect) {
    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    if (!cn || cn->text_len == 0u || !out_rect) return false;
    if (slo >= cn->text_len) slo = cn->text_len > 0u ? (cn->text_len - 1u) : 0u;
    if (shi > cn->text_len) shi = cn->text_len;
    if (shi <= slo) shi = slo < cn->text_len ? (slo + 1u) : slo;

    float fpx = ig_tok_font_px(&ctx->tokens, cn->type_role);
    bool mono = cn->monospace || ig_type_role_is_mono(cn->type_role);
    uint8_t wt = find_role_weight(cn->type_role);
    float line_h = ceilf(fpx * 1.38f);
    float max_w = lo->rect.w > 1.0f ? lo->rect.w : 1e6f;

    if (cn->spans && cn->span_count > 0u) {
        float ly = lo->rect.y;
        uint32_t pos = 0u;
        while (pos < cn->text_len) {
            if (cn->text[pos] == '\n') { ly += line_h; pos++; continue; }
            uint32_t ls = pos, le = pos;
            if (!cn->wrap) {
                while (pos < cn->text_len && cn->text[pos] != '\n') pos++;
                le = pos;
                if (le > ls && cn->text[le - 1u] == '\r') le--;
            } else {
                while (pos < cn->text_len && cn->text[pos] == ' ') pos++;
                ls = pos; le = pos;
                float line_w = 0.0f, pending_sp_w = 0.0f;
                while (pos < cn->text_len && cn->text[pos] != '\n') {
                    if (cn->text[pos] == ' ') {
                        uint32_t sp0 = pos;
                        while (pos < cn->text_len && cn->text[pos] == ' ') pos++;
                        if (line_w > 0.0f) {
                            pending_sp_w += find_measure_spanned_range(
                                ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, sp0, pos);
                        }
                        continue;
                    }
                    uint32_t ws = pos;
                    while (pos < cn->text_len && cn->text[pos] != ' ' && cn->text[pos] != '\n') pos++;
                    float ww = find_measure_spanned_range(
                        ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, ws, pos);
                    float need = line_w + pending_sp_w + ww;
                    if (line_w > 0.0f && max_w > fpx * 1.5f && need > max_w + 0.5f) {
                        pos = ws;
                        break;
                    }
                    line_w = need;
                    pending_sp_w = 0.0f;
                    le = pos;
                }
            }
            if (shi > ls && slo < le) {
                uint32_t r0 = slo > ls ? slo : ls;
                uint32_t r1 = shi < le ? shi : le;
                float x0 = (r0 > ls)
                    ? find_measure_spanned_range(ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, ls, r0)
                    : 0.0f;
                float x1 = (r1 > ls)
                    ? find_measure_spanned_range(ctx, cn->text, cn->spans, cn->span_count, fpx, mono, wt, ls, r1)
                    : 0.0f;
                *out_rect = (ig_rect_t){ lo->rect.x + x0, ly, fmaxf(8.0f, x1 - x0), line_h };
                return true;
            }
            ly += line_h;
            if (pos < cn->text_len && cn->text[pos] == '\n') pos++;
        }
        *out_rect = lo->rect;
        return true;
    }

    float space_w = find_measure_run_exact(ctx, " ", 1u, fpx, mono, wt);
    float ly = lo->rect.y;
    uint32_t i = 0u;
    while (i < cn->text_len) {
        uint32_t ls = i, le = i;
        if (cn->text[i] == '\n') {
            i++;
        } else if (!cn->wrap) {
            while (i < cn->text_len && cn->text[i] != '\n') i++;
            le = i;
            if (i < cn->text_len && cn->text[i] == '\n') i++;
        } else {
            float cur_w = 0.0f;
            while (i < cn->text_len && cn->text[i] != '\n') {
                uint32_t ws = i;
                while (i < cn->text_len && cn->text[i] != ' ' && cn->text[i] != '\n') i++;
                uint32_t wl = i - ws;
                float ww = wl > 0u ? find_measure_run_exact(ctx, cn->text + ws, wl, fpx, mono, wt) : 0.0f;
                if (cur_w > 0.0f && cur_w + ww > max_w + 1.5f) { i = ws; break; }
                cur_w += ww;
                le = i;
                if (i < cn->text_len && cn->text[i] == ' ') { cur_w += space_w; i++; }
            }
            if (i < cn->text_len && cn->text[i] == '\n') i++;
        }
        if (shi > ls && slo < le) {
            uint32_t r0 = slo > ls ? (slo - ls) : 0u;
            uint32_t r1 = shi < le ? (shi - ls) : (le - ls);
            float x0 = r0 > 0u ? find_measure_run_exact(ctx, cn->text + ls, r0, fpx, mono, wt) : 0.0f;
            float x1 = r1 > 0u ? find_measure_run_exact(ctx, cn->text + ls, r1, fpx, mono, wt) : 0.0f;
            *out_rect = (ig_rect_t){ lo->rect.x + x0, ly, fmaxf(8.0f, x1 - x0), line_h };
            return true;
        }
        ly += line_h;
    }
    *out_rect = lo->rect;
    return true;
}

static void find_scroll_ancestors_to_rect(ig_ctx_t *ctx, uint32_t start_anc, ig_rect_t target_rect) {
    uint32_t anc = start_anc;
    int guard = 0;
    while (anc != IG_INVALID_IDX && guard++ < 128) {
        const ig_layout_hot_t *ali = &ctx->nodes.layout_hot[anc];
        const ig_layout_out_t *alo = &ctx->nodes.layout_out[anc];
        if (ali->flags & (IG_LH_SCROLL_Y | IG_LH_SCROLL_X)) {
            ig_rect_t sr = alo->rect;
            if (sr.w > 0.5f && sr.h > 0.5f) {
                float old_sx = alo->scroll_x;
                float old_sy = alo->scroll_y;
                float nx = old_sx;
                float ny = old_sy;

                if ((ali->flags & IG_LH_SCROLL_Y) && alo->content_h > sr.h + 0.5f) {
                    float pad_top = fminf(sr.h * 0.25f, 48.0f);
                    float pad_bot = fminf(sr.h * 0.18f, 24.0f);
                    if (target_rect.y < sr.y + pad_top ||
                        (target_rect.y + target_rect.h) > sr.y + sr.h - pad_bot) {
                        /* Center cleanly around 42% viewport height (safely clear of top-right Find bar) */
                        float desired_y = sr.y + sr.h * 0.42f - target_rect.h * 0.5f;
                        if (desired_y < sr.y + 12.0f) desired_y = sr.y + 12.0f;
                        ny = old_sy + (target_rect.y - desired_y);
                    }
                }
                if ((ali->flags & IG_LH_SCROLL_X) && alo->content_w > sr.w + 0.5f) {
                    float pad_x = fminf(sr.w * 0.15f, 24.0f);
                    if (target_rect.x < sr.x + pad_x ||
                        (target_rect.x + target_rect.w) > sr.x + sr.w - pad_x) {
                        float desired_x = sr.x + sr.w * 0.35f - target_rect.w * 0.5f;
                        if (desired_x < sr.x + 12.0f) desired_x = sr.x + 12.0f;
                        nx = old_sx + (target_rect.x - desired_x);
                    }
                }
                (void)ig_scroll_apply_offset(ctx, anc, nx, ny, true);
                float ddx = ctx->nodes.layout_out[anc].scroll_x - old_sx;
                float ddy = ctx->nodes.layout_out[anc].scroll_y - old_sy;
                target_rect.x -= ddx;
                target_rect.y -= ddy;
            }
        }
        anc = ctx->nodes.parent[anc];
    }
}

static void find_scroll_editor_internal(ig_ctx_t *ctx, uint32_t ed_idx,
                                        const ig_find_match_t *m, ig_rect_t *out_vis_rect) {
    ig_node_t ed_h = ig_node_from_idx(ctx, ed_idx);
    const ig_layout_hot_t *eli = &ctx->nodes.layout_hot[ed_idx];
    const ig_layout_out_t *elo = &ctx->nodes.layout_out[ed_idx];
    ig_doc_t doc = ig_node_get_doc(ctx, ed_h);
    if (ig_doc_is_null(doc)) {
        *out_vis_rect = elo->rect;
        return;
    }

    float fpx = ctx->tokens.fs_code > 1.0f ? ctx->tokens.fs_code : 13.0f;
    float line_h = ceilf(fpx * 1.42f);
    float nx = elo->scroll_x;
    float ny = elo->scroll_y;
    float rel_y = 0.0f;

    /* 1. Vertical scroll for IG_CODE_EDITOR / IG_TEXTAREA */
    if ((eli->flags & IG_LH_SCROLL_Y) && elo->content_h > elo->rect.h + 0.5f) {
        bool found_row = false;
        /* Check if a tagged visual-row child already holds this byte offset (e.g. IG_TEXTAREA) */
        uint32_t c0 = ctx->nodes.first_child[ed_idx];
        if (c0 != IG_INVALID_IDX) {
            for (uint32_t sc = ctx->nodes.first_child[c0];
                 sc != IG_INVALID_IDX;
                 sc = ctx->nodes.next_sib[sc]) {
                if (ctx->nodes.kind[sc] != IG_NODE_TEXT) continue;
                ig_node_t sh = ig_node_from_idx(ctx, sc);
                uint64_t uid = ig_node_user_id(ctx, sh);
                if ((uid >> 63) == 0u) continue;
                uint32_t b0 = (uint32_t)(uid & 0xFFFFFFFFu);
                const ig_node_content_t *scn = ig_node_content_ro(ctx, sc);
                uint32_t b1 = b0 + (scn ? scn->text_len : 0u);
                if (m->start_byte >= b0 && m->start_byte <= b1) {
                    const ig_layout_out_t *slo = &ctx->nodes.layout_out[sc];
                    float cur_y = slo->rect.y;
                    if (cur_y < elo->rect.y + 8.0f || (cur_y + slo->rect.h) > elo->rect.y + elo->rect.h - 8.0f) {
                        float desired = elo->rect.y + elo->rect.h * 0.40f - slo->rect.h * 0.5f;
                        ny = elo->scroll_y + (cur_y - desired);
                    }
                    rel_y = (slo->rect.y - elo->rect.y) - (ny - elo->scroll_y);
                    found_row = true;
                    break;
                }
            }
        }
        if (!found_row) {
            /* Virtualized IG_CODE_EDITOR: jump directly to line_idx */
            uint32_t total_lines = ig_doc_line_count(ctx, doc);
            if (total_lines > 0u) {
                float est_lh = elo->content_h / (float)total_lines;
                if (est_lh >= 10.0f && est_lh <= 64.0f) line_h = est_lh;
            }
            float target_y = (float)m->line_idx * line_h;
            if (target_y < elo->scroll_y + 8.0f ||
                target_y + line_h > elo->scroll_y + elo->rect.h - 8.0f) {
                ny = target_y - elo->rect.h * 0.40f + line_h * 0.5f;
            }
            rel_y = target_y - ny;
        }
    }

    /* 2. Horizontal scroll for IG_TEXTFIELD / non-wrapping IG_CODE_EDITOR */
    if ((eli->flags & IG_LH_SCROLL_X) && elo->content_w > elo->rect.w + 0.5f) {
        ig_str_buf_t lb;
        ig_str_buf_init(&lb, ctx->alloc);
        uint32_t ls = 0u, le = 0u;
        ig_doc_line_range(ctx, doc, m->line_idx, &ls, &le);
        if (ig_doc_line_copy(ctx, doc, m->line_idx, &lb)) {
            uint32_t col = m->start_byte > ls ? (m->start_byte - ls) : 0u;
            if (col > lb.len) col = (uint32_t)lb.len;
            float x_off = ig_measure_advance_px(ctx, lb.data, col, fpx, true);
            if (x_off < elo->scroll_x + 16.0f || x_off > elo->scroll_x + elo->rect.w - 48.0f) {
                nx = x_off - elo->rect.w * 0.35f;
            }
        }
        ig_str_buf_free(&lb);
    }

    (void)ig_scroll_apply_offset(ctx, ed_idx, nx, ny, true);
    float vy = ig_clampf(rel_y, 0.0f, elo->rect.h > line_h ? (elo->rect.h - line_h) : 0.0f);
    *out_vis_rect = (ig_rect_t){ elo->rect.x, elo->rect.y + vy, elo->rect.w, line_h };
}

static void find_scroll_to_match(ig_find_t *f, const ig_find_match_t *m) {
    if (!f || !m) return;
    ig_ctx_t *ctx = f->ctx;

    /* 1. External/virtualized source reveal hook */
    if (m->source_id != 0u) {
        for (uint32_t i = 0u; i < IG_FIND_MAX_SOURCES; i++) {
            if (f->sources[i].active && f->sources[i].id == m->source_id) {
                if (f->sources[i].src.reveal) {
                    f->sources[i].src.reveal(ctx, m, f->sources[i].src.ud);
                }
                break;
            }
        }
    }

    uint32_t midx = 0u;
    if (!ig_node_resolve(ctx, m->node, &midx)) return;

    ig_rect_t target_rect = ctx->nodes.layout_out[midx].rect;
    if (ctx->nodes.kind[midx] == IG_NODE_TEXT) {
        (void)find_compute_text_match_rect(ctx, midx, m->start_byte, m->end_byte, &target_rect);
    } else if (ig_node_a11y_role(ctx, midx) == IG_A11Y_ROLE_TEXTBOX &&
               !ig_doc_is_null(ig_node_get_doc(ctx, m->node))) {
        find_scroll_editor_internal(ctx, midx, m, &target_rect);
    }

    find_scroll_ancestors_to_rect(ctx, ctx->nodes.parent[midx], target_rect);
}

/* ==================== Paint-Only Repaint & Counter Sync ==================== */

static void find_mark_node_paint(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || !ig_node_is_alive(ctx, node)) return;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

static void find_mark_all_matched_paint(ig_find_t *f) {
    if (!f) return;
    for (uint32_t i = 0u; i < f->node_range_count; i++) {
        ig_node_t h = { f->node_ranges[i].node_raw };
        find_mark_node_paint(f->ctx, h);
    }
    /* Ensure root knows paint subtree is dirty even if matches are inside editors */
    if (ig_node_is_alive(f->ctx, f->win_root)) {
        ig_node_mark_dirty(f->ctx, f->win_root, IG_DIRTY_PAINT);
    }
}

static void find_update_counter(ig_find_t *f, bool paint_only) {
    if (!f || !ig_node_is_alive(f->ctx, f->counter_node)) return;
    char buf[48];
    ig_color_tok_t fg = IG_TOK_FG_SECONDARY;
    if (f->query_len == 0u) {
        buf[0] = '\0';
    } else if (f->match_count == 0u) {
        snprintf(buf, sizeof(buf), "No matches");
        fg = IG_TOK_WARNING_FG;
    } else {
        uint32_t cur = (f->active_idx >= 0 && (uint32_t)f->active_idx < f->match_count)
                     ? ((uint32_t)f->active_idx + 1u) : 1u;
        snprintf(buf, sizeof(buf), "%u of %u", cur, f->match_count);
    }

    uint32_t cidx = 0u;
    if (ig_node_resolve(f->ctx, f->counter_node, &cidx)) {
        ig_node_content_t *cn = ig_node_content_mut_if(f->ctx, cidx);
        if (cn) cn->fg_tok = fg;
    }
    if (paint_only) {
        ig_node_set_text_n_paint_only(f->ctx, f->counter_node, buf, strlen(buf));
    } else {
        ig_node_set_text_n(f->ctx, f->counter_node, buf, strlen(buf));
    }
}

static void find_sync_case_btn(ig_find_t *f) {
    if (!f) return;
    uint32_t bidx = 0u;
    if (ig_node_resolve(f->ctx, f->case_btn, &bidx)) {
        ig_style_hot_t *sh = &f->ctx->nodes.style_hot[bidx];
        if (f->case_sensitive) {
            sh->bg_kind    = (uint8_t)IG_BG_SOLID;
            sh->bg_tok     = (uint8_t)IG_TOK_SURFACE_TINTED;
            sh->border_w   = 1.0f;
            sh->border_tok = (uint8_t)IG_TOK_ACCENT_FG;
        } else {
            sh->bg_kind    = (uint8_t)IG_BG_NONE;
            sh->bg_tok     = (uint8_t)IG_TOK_NONE;
            sh->border_w   = 0.0f;
            sh->border_tok = (uint8_t)IG_TOK_NONE;
        }
        ig_node_mark_dirty(f->ctx, f->case_btn, IG_DIRTY_PAINT);
        ig_a11y_set_states(f->ctx, f->case_btn, IG_A11Y_STATE_PRESSED, f->case_sensitive);
    }
    uint32_t lidx = 0u;
    if (ig_node_resolve(f->ctx, f->case_lbl, &lidx)) {
        ig_node_content_t *cn = ig_node_content_mut_if(f->ctx, lidx);
        if (cn) cn->fg_tok = f->case_sensitive ? IG_TOK_ACCENT_FG : IG_TOK_FG_SECONDARY;
        ig_node_mark_dirty(f->ctx, f->case_lbl, IG_DIRTY_PAINT);
    }
}

static void find_reindex_internal(ig_find_t *f, bool preserve_active, bool scroll_to_active) {
    if (!f) return;
    ig_ctx_t *ctx = f->ctx;

    ig_find_match_t prev_active;
    bool had_prev = preserve_active && f->active_idx >= 0 && (uint32_t)f->active_idx < f->match_count;
    if (had_prev) prev_active = f->matches[f->active_idx];

    /* Repaint previously matched nodes so stale highlights disappear immediately */
    find_mark_all_matched_paint(f);

    f->match_count      = 0u;
    f->node_range_count = 0u;
    f->doc_watch_count  = 0u;
    f->has_doc_matches  = false;
    f->active_idx       = -1;

    if (f->query_len > 0u) {
        ig_node_t root = ig_node_is_alive(ctx, f->portal_root)
                       ? f->portal_root : ig_win_root(ctx, f->win);
        uint32_t ridx = 0u;
        if (ig_node_resolve(ctx, root, &ridx)) {
            find_walk_subtree(f, ridx, 0u);
        }

        for (uint32_t i = 0u; i < IG_FIND_MAX_SOURCES; i++) {
            if (!f->sources[i].active || !f->sources[i].src.search) continue;
            ig_find_emit_ctx_t ec = { f, f->sources[i].id };
            f->sources[i].src.search(ctx, f->query, f->query_len, f->case_sensitive,
                                     find_source_emit_cb, &ec, f->sources[i].src.ud);
        }

        find_build_node_ranges(f);
        if (f->match_count > 0u) {
            f->active_idx = 0;
            if (had_prev) {
                for (uint32_t i = 0u; i < f->match_count; i++) {
                    if (ig_node_eq(f->matches[i].node, prev_active.node) &&
                        f->matches[i].start_byte == prev_active.start_byte &&
                        f->matches[i].source_id == prev_active.source_id) {
                        f->active_idx = (int32_t)i;
                        break;
                    }
                }
            }
        }
    }

    f->indexed_alive_count   = ctx->nodes.alive_count;
    f->indexed_node_count    = ctx->nodes.count;
    f->indexed_layout_passes = ctx->layout_stats.layout_pass_count;
    f->indexed_source_gen    = f->source_gen;

    find_update_counter(f, true);
    find_mark_all_matched_paint(f);

    if (scroll_to_active && f->active_idx >= 0 && (uint32_t)f->active_idx < f->match_count) {
        find_scroll_to_match(f, &f->matches[f->active_idx]);
    }
}

static void find_store_query(ig_find_t *f, const char *s, uint32_t len) {
    if (!f) return;
    if (len + 1u > f->query_cap) {
        uint32_t ncap = f->query_cap ? (f->query_cap * 2u) : 64u;
        while (ncap < len + 1u) ncap *= 2u;
        char *nq = (char *)ig_mem_realloc(&f->alloc, f->query, ncap);
        if (!nq) return;
        f->query     = nq;
        f->query_cap = ncap;
    }
    if (len > 0u && s) memcpy(f->query, s, len);
    f->query[len] = '\0';
    f->query_len  = len;
}

/* ==================== UI & Keyboard Event Callbacks ==================== */

static void find_on_query_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    ig_find_t *f = (ig_find_t *)ud;
    if (!f || f->syncing_query) return;
    ig_str_buf_t sb;
    ig_str_buf_init(&sb, ctx->alloc);
    (void)ig_doc_get_text(ctx, doc, &sb);
    find_store_query(f, ig_str_buf_cstr(&sb), (uint32_t)sb.len);
    ig_str_buf_free(&sb);
    if (f->open) {
        find_reindex_internal(f, false, true);
    }
}

static void find_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ig_find_t *f = (ig_find_t *)ud;
    if (f && f->open) ig_find_next(f);
}

static void find_on_case_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_find_t *f = (ig_find_t *)ud;
    if (f) ig_find_set_case_sensitive(f, !f->case_sensitive);
}

static void find_on_prev_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_find_t *f = (ig_find_t *)ud;
    if (f) ig_find_prev(f);
}

static void find_on_next_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_find_t *f = (ig_find_t *)ud;
    if (f) ig_find_next(f);
}

static void find_on_close_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_find_t *f = (ig_find_t *)ud;
    if (f) ig_find_close(f);
}

static void find_key_cap(ig_ev_t *ev, void *ud) {
    ig_find_t *f = (ig_find_t *)ud;
    if (!f || !ev) return;

    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    bool mod_cmd = (ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u;
    bool no_alt  = (ev->mods & IG_MOD_ALT) == 0u;
    bool shift   = (ev->mods & IG_MOD_SHIFT) != 0u;

    /* Ctrl+F / Cmd+F opens Find bar (or refocuses & selects existing query text on repeat) */
    if (mod_cmd && no_alt && !shift && ch == 'f') {
        ig_find_open(f);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (!f->open) return;
    if (find_ovl_higher_open(ev->ctx)) return;

    if (ev->key == IG_KEY_ESCAPE) {
        ig_find_close(f);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    if (ev->key == IG_KEY_F3 || (mod_cmd && no_alt && ch == 'g')) {
        if (shift) ig_find_prev(f);
        else       ig_find_next(f);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }

    /* Enter / Shift+Enter inside the Find query input steps Next / Previous match */
    if (ev->key == IG_KEY_ENTER && ig_node_eq(ig_focus_get(ev->ctx), f->input_node)) {
        if (shift) ig_find_prev(f);
        else       ig_find_next(f);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        return;
    }
}

/* ==================== Cleanup & Destruction ==================== */

static void find_cleanup(void *ud) {
    ig_find_t *f = (ig_find_t *)ud;
    if (!f) return;

    ig_ctx_t *ctx = f->ctx;
    find_ovl_set_open(ctx, &f->ovl_counted, false);

    if (ctx) {
        /* Unlink from context's active Find list */
        ig_find_t **pp = (ig_find_t **)&ctx->find_head;
        while (*pp) {
            if (*pp == f) {
                *pp = f->next;
                break;
            }
            pp = &(*pp)->next;
        }
        if (ctx->find_head == NULL) {
            ctx->find_pre_compile     = NULL;
            ctx->find_emit_highlights = NULL;
            ctx->find_has_win         = NULL;
            ctx->find_is_open_win     = NULL;
        }
        if (g_ig_find_hooks_registered > 0u) g_ig_find_hooks_registered--;

        if (f->key_lid && ig_node_is_alive(ctx, f->win_root)) {
            ig_node_off(ctx, f->win_root, f->key_lid);
        }
        if (ig_node_is_alive(ctx, f->overlay_root)) {
            ig_node_destroy(ctx, f->overlay_root);
        }
        if (!ig_doc_is_null(f->query_doc)) {
            ig_doc_destroy(ctx, f->query_doc);
        }
    }

    ig_alloc_t a = f->alloc;
    ig_str_buf_free(&f->scratch_buf);
    ig_mem_free(&a, f->query);
    ig_mem_free(&a, f->matches);
    ig_mem_free(&a, f->node_ranges);
    ig_mem_free(&a, f->doc_watches);
    ig_mem_free(&a, f);
}

/* ==================== Construction & Lazy Service Entry ==================== */

static void find_build_overlay(ig_find_t *f, ig_node_t proot) {
    if (!f || !f->ctx || !ig_node_is_alive(f->ctx, proot)) return;
    ig_ctx_t *ctx = f->ctx;

    /* Non-blocking top-right portal-contained anchor wrapper */
    f->overlay_root = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, f->overlay_root);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display     = f->open ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
        li.pos         = IG_POS_ABSOLUTE;
        li.inset_x     = ig_px(0.0f);
        li.inset_y     = ig_px(0.0f);
        li.width       = ig_pct(100.0f);
        li.height      = ig_pct(100.0f);
        li.dir         = IG_DIR_COL;
        li.justify     = IG_START;
        li.align_items = IG_END;
        li.pad         = ig_pad_rem(0.50f);
        ig_node_set_layout(ctx, f->overlay_root, &li);

        ig_style_t st = ig_style_default();
        st.z_index        = 760;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, f->overlay_root, &st);
    }

    IG_MOUNT(ctx, f->overlay_root) {
        /* Stonebreak Core frosted crystal-glass floating card (responsive down to 310px tiles) */
        f->card = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir     = IG_DIR_ROW,
                .wrap    = true,
                .align_y = IG_CENTER,
                .gap     = ig_rem(0.30f),
                .pad     = ig_pad_xy_rem(0.55f, 0.40f),
                .w       = ig_pct(100.0f),
                .max_w   = ig_rem(27.5f),
            },
            .style = {
                .bg_tok        = IG_TOK_SURFACE_POPOVER,
                .border_tok    = IG_TOK_NONE,
                .border_w      = 0.0f,
                .radius_rem    = 0.65f,
                .elev          = IG_ELEV_2,
                .inner_rim     = 0.155f,
                .backdrop_blur = 20.0f,
                .glass_crystal = true,
            },
            .role       = IG_A11Y_ROLE_REGION,
            .a11y_label = "Find in page",
        });

        ig_builder_push(ctx, f->card);

        /* Search icon + query TextField group */
        ig_node_t input_group = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir     = IG_DIR_ROW,
                .align_y = IG_CENTER,
                .gap     = ig_rem(0.35f),
                .w       = ig_grow(1.0f),
                .min_w   = ig_rem(8.0f),
                .max_w   = ig_pct(100.0f),
            },
        });
        {
            uint32_t gidx = 0u;
            if (ig_node_resolve(ctx, input_group, &gidx)) {
                ctx->nodes.layout_hot[gidx].flex_grow   = 1.0f;
                ctx->nodes.layout_hot[gidx].flex_shrink = 1.0f;
                ig_layout_ext_t *glx = ig_node_layout_ext_ensure(ctx, gidx);
                if (glx) glx->flex_basis = ig_rem(8.0f);
            }
        }
        ig_builder_push(ctx, input_group);
        ig_build_icon(ctx, IG_ICON_SEARCH, &(ig_icon_spec_t){
            .size_rem = 0.90f,
            .fg_tok   = IG_TOK_FG_TERTIARY,
        });
        f->input_node = ig_build_textfield(ctx, &(ig_textfield_t){
            .doc         = f->query_doc,
            .placeholder = "Find in page...",
            .a11y_label  = "Find in page query",
            .w           = ig_grow(1.0f),
            .on_change   = find_on_query_change,
            .on_submit   = find_on_submit,
            .ud          = f,
        });
        {
            uint32_t iidx = 0u;
            if (ig_node_resolve(ctx, f->input_node, &iidx)) {
                ctx->nodes.layout_hot[iidx].flex_grow   = 1.0f;
                ctx->nodes.layout_hot[iidx].flex_shrink = 1.0f;
                ig_layout_ext_t *ilx = ig_node_layout_ext_ensure(ctx, iidx);
                if (ilx) {
                    ilx->min_w = ig_px(0.0f);
                    ilx->min_h = ig_rem(2.05f);
                }
            }
        }
        ig_builder_pop(ctx); /* input_group */

        /* Fixed-width paint-only match counter -> 0 layout passes on Next/Prev! */
        f->counter_node = ig_build_text(ctx, "", &(ig_text_t){
            .role           = IG_TYPE_SMALL,
            .fg_tok         = IG_TOK_FG_SECONDARY,
            .align          = IG_TEXT_RIGHT,
            .overflow       = IG_TEXT_ELLIPSIS,
            .no_shrink      = true,
            .non_selectable = true,
        });
        {
            uint32_t cidx = 0u;
            if (ig_node_resolve(ctx, f->counter_node, &cidx)) {
                ig_lh_set_w(&ctx->nodes.layout_hot[cidx], ig_rem(5.4f));
                ig_node_content_t *cn = ig_node_content_mut_if(ctx, cidx);
                if (cn) cn->fixed_box = true;
            }
        }

        /* Case-sensitive ("Aa") toggle button (>= 24x24px at 12px+ font!) */
        f->case_btn = ig_build_box(ctx, &(ig_box_t){
            .layout = {
                .dir       = IG_DIR_ROW,
                .align_x   = IG_CENTER,
                .align_y   = IG_CENTER,
                .pad       = ig_pad_xy_rem(0.35f, 0.25f),
                .min_w     = ig_rem(2.05f),
                .min_h     = ig_rem(2.05f),
                .no_shrink = true,
                .cursor    = IG_CURSOR_POINTER,
            },
            .style = {
                .radius_rem = 0.35f,
            },
            .role       = IG_A11Y_ROLE_BUTTON,
            .a11y_label = "Match case",
        });
        ig_a11y_set_states(ctx, f->case_btn, IG_A11Y_STATE_FOCUSABLE, true);
        ig_builder_push(ctx, f->case_btn);
        f->case_lbl = ig_build_text(ctx, "Aa", &(ig_text_t){
            .role           = IG_TYPE_SMALL,
            .fg_tok         = IG_TOK_FG_SECONDARY,
            .no_shrink      = true,
            .non_selectable = true,
        });
        ig_builder_pop(ctx);
        ig_node_on(ctx, f->case_btn, IG_EV_CLICK, false, find_on_case_click, f);

        /* Previous match button */
        f->prev_btn = ig_build_icon_button(ctx, &(ig_icon_btn_t){
            .icon       = IG_ICON_CHEVRON_UP,
            .a11y_label = "Previous match",
            .variant    = IG_BTN_GHOST,
            .on_click   = find_on_prev_click,
            .ud         = f,
        });
        {
            uint32_t pidx = 0u;
            if (ig_node_resolve(ctx, f->prev_btn, &pidx)) {
                ig_lh_set_pad(&ctx->nodes.layout_hot[pidx], ig_pad_rem(0.35f));
                ig_layout_ext_t *plx = ig_node_layout_ext_ensure(ctx, pidx);
                if (plx) { plx->min_w = ig_rem(2.05f); plx->min_h = ig_rem(2.05f); }
            }
        }

        /* Next match button */
        f->next_btn = ig_build_icon_button(ctx, &(ig_icon_btn_t){
            .icon       = IG_ICON_CHEVRON_DOWN,
            .a11y_label = "Next match",
            .variant    = IG_BTN_GHOST,
            .on_click   = find_on_next_click,
            .ud         = f,
        });
        {
            uint32_t nidx = 0u;
            if (ig_node_resolve(ctx, f->next_btn, &nidx)) {
                ig_lh_set_pad(&ctx->nodes.layout_hot[nidx], ig_pad_rem(0.35f));
                ig_layout_ext_t *nlx = ig_node_layout_ext_ensure(ctx, nidx);
                if (nlx) { nlx->min_w = ig_rem(2.05f); nlx->min_h = ig_rem(2.05f); }
            }
        }

        /* Close button */
        f->close_btn = ig_build_icon_button(ctx, &(ig_icon_btn_t){
            .icon       = IG_ICON_CLOSE,
            .a11y_label = "Close find bar",
            .variant    = IG_BTN_GHOST,
            .on_click   = find_on_close_click,
            .ud         = f,
        });
        {
            uint32_t xidx = 0u;
            if (ig_node_resolve(ctx, f->close_btn, &xidx)) {
                ig_lh_set_pad(&ctx->nodes.layout_hot[xidx], ig_pad_rem(0.35f));
                ig_layout_ext_t *xlx = ig_node_layout_ext_ensure(ctx, xidx);
                if (xlx) { xlx->min_w = ig_rem(2.05f); xlx->min_h = ig_rem(2.05f); }
            }
        }

        ig_builder_pop(ctx); /* card */
    }

    find_sync_case_btn(f);
    if (f->open) find_update_counter(f, false);
}

static bool find_ensure_overlay(ig_find_t *f, ig_node_t target_proot) {
    if (!f || !f->ctx) return false;
    ig_ctx_t *ctx = f->ctx;
    if (!ig_node_is_alive(ctx, target_proot)) {
        target_proot = ig_node_is_alive(ctx, f->portal_root) ? f->portal_root : f->win_root;
    }
    if (!ig_node_is_alive(ctx, target_proot)) return false;

    if (!ig_node_is_alive(ctx, f->overlay_root)) {
        uint32_t widx = 0u;
        ig_scope_t sc = ctx->root_scope;
        if (ig_win_resolve(ctx, f->win, &widx)) {
            if (ig_scope_is_null(ctx->wins.svc_scope[widx]) ||
                !ig_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
                ctx->wins.svc_scope[widx] = ig_scope_create(ctx, ctx->root_scope);
            }
            sc = ctx->wins.svc_scope[widx];
        }
        ig_node_t saved_last = ctx->build_last;
        ig_scope_push(ctx, sc);
        f->portal_root = target_proot;
        find_build_overlay(f, target_proot);
        ig_scope_pop(ctx);
        ctx->build_last = saved_last;
        return ig_node_is_alive(ctx, f->overlay_root);
    }

    if (!ig_node_eq(f->portal_root, target_proot) ||
        !ig_node_eq(ig_node_parent(ctx, f->overlay_root), target_proot)) {
        ig_node_append(ctx, target_proot, f->overlay_root);
        f->portal_root = target_proot;
    }
    return true;
}

static ig_find_t *ig_find_create_internal(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_node_t proot = find_portal_root(ctx, ig_builder_parent(ctx), wroot);
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;

    ig_find_t *f = (ig_find_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_find_t));
    if (!f) return NULL;
    f->alloc          = ctx->alloc;
    f->ctx            = ctx;
    f->win            = win;
    f->win_root       = wroot;
    f->portal_root    = proot;
    f->active_idx     = -1;
    f->next_source_id = 1u;
    f->query_doc      = ig_doc_create(ctx, "");
    ig_str_buf_init(&f->scratch_buf, ctx->alloc);
    find_store_query(f, "", 0u);

    find_build_overlay(f, proot);

    f->key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true, find_key_cap, f);
    ig_on_cleanup(ctx, find_cleanup, f);

    /* Link onto context & install optional render/backend hooks */
    f->next                   = (ig_find_t *)ctx->find_head;
    ctx->find_head            = f;
    ctx->find_pre_compile     = ig_find_pre_compile_hook;
    ctx->find_emit_highlights = ig_find_emit_highlights_hook;
    ctx->find_has_win         = ig_find_has_win_hook;
    ctx->find_is_open_win     = ig_find_is_open_win_hook;
    g_ig_find_hooks_registered++;
    return f;
}

ig_find_t *ig_win_find(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;

    ig_find_t *existing = find_for_win(ctx, win);
    if (existing) {
        ig_node_t bpar = ig_builder_parent(ctx);
        ig_node_t target_proot = IG_NODE_NULL;
        if (!ig_node_is_null(bpar)) {
            target_proot = find_portal_root(ctx, bpar, wroot);
            if (!ig_node_is_alive(ctx, target_proot)) target_proot = wroot;
        } else {
            target_proot = ig_node_is_alive(ctx, existing->portal_root) ? existing->portal_root : wroot;
        }
        (void)find_ensure_overlay(existing, target_proot);
        return existing;
    }

    if (ig_scope_is_null(ctx->wins.svc_scope[widx]) ||
        !ig_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        ctx->wins.svc_scope[widx] = ig_scope_create(ctx, ctx->root_scope);
    }
    ig_scope_t sc = ctx->wins.svc_scope[widx];
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_find_t *svc = ig_find_create_internal(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    return svc;
}

ig_find_t *ig_win_find_peek(const ig_ctx_t *ctx, ig_win_t win) {
    return find_for_win(ctx, win);
}

/* ==================== Public Find Control API ==================== */

void ig_find_open(ig_find_t *find) {
    if (!find) return;
    ig_ctx_t *ctx = find->ctx;
    if (!find_ensure_overlay(find, find->portal_root)) return;
    bool was_open = find->open;
    if (!was_open) {
        ig_node_t cur_focus = ig_focus_get(ctx);
        if (!ig_node_is_null(cur_focus) &&
            !find_node_is_descendant(ctx, cur_focus, find->overlay_root)) {
            find->restore_focus = cur_focus;
        } else {
            find->restore_focus = IG_NODE_NULL;
        }
        find->open = true;
        find_ovl_set_open(ctx, &find->ovl_counted, true);
        ig_node_set_display(ctx, find->overlay_root, IG_DISPLAY_FLEX);
    }

    ig_focus_set(ctx, find->input_node);
    if (find->query_len > 0u) {
        ig_doc_select_all(ctx, find->query_doc);
        if (!was_open || find_needs_reindex(find)) {
            find_reindex_internal(find, was_open, !was_open);
        }
    } else {
        find_update_counter(find, true);
    }
}

void ig_find_close(ig_find_t *find) {
    if (!find || !find->open) return;
    ig_ctx_t *ctx = find->ctx;

    /* Repaint matched nodes before hiding so all highlights vanish on the very next compile */
    find_mark_all_matched_paint(find);
    find->open = false;
    find_ovl_set_open(ctx, &find->ovl_counted, false);
    ig_node_set_display(ctx, find->overlay_root, IG_DISPLAY_NONE);

    /* Clear cached match highlights while preserving query_doc text for next Ctrl+F */
    find->match_count      = 0u;
    find->node_range_count = 0u;
    find->doc_watch_count  = 0u;
    find->has_doc_matches  = false;
    find->active_idx       = -1;

    /* Restore keyboard focus to the node focused before opening Find */
    ig_node_t restore = find->restore_focus;
    find->restore_focus = IG_NODE_NULL;
    if (!ig_node_is_null(restore) && ig_node_is_alive(ctx, restore) &&
        !find_node_is_descendant(ctx, restore, find->overlay_root)) {
        ig_focus_set(ctx, restore);
    } else if (find_node_is_descendant(ctx, ig_focus_get(ctx), find->overlay_root)) {
        ig_focus_clear(ctx);
    }
}

bool ig_find_is_open(const ig_find_t *find) {
    return find ? find->open : false;
}

void ig_find_set_query(ig_find_t *find, const char *query) {
    if (!find) return;
    const char *q = query ? query : "";
    uint32_t len = (uint32_t)strlen(q);
    find_store_query(find, q, len);

    find->syncing_query = true;
    ig_doc_set_text(find->ctx, find->query_doc, q, len);
    find->syncing_query = false;

    if (find->open) {
        find_reindex_internal(find, false, true);
    }
}

const char *ig_find_query(const ig_find_t *find) {
    return (find && find->query) ? find->query : "";
}

void ig_find_set_case_sensitive(ig_find_t *find, bool case_sensitive) {
    if (!find || find->case_sensitive == case_sensitive) return;
    find->case_sensitive = case_sensitive;
    find_sync_case_btn(find);
    if (find->open) {
        find_reindex_internal(find, true, true);
    }
}

bool ig_find_case_sensitive(const ig_find_t *find) {
    return find ? find->case_sensitive : false;
}

static void find_step_match(ig_find_t *find, int32_t delta) {
    if (!find || !find->open) return;
    if (find_needs_reindex(find)) {
        find_reindex_internal(find, true, false);
    }
    if (find->match_count == 0u) {
        find->active_idx = -1;
        find_update_counter(find, true);
        return;
    }

    int32_t prev_idx = find->active_idx;
    if (prev_idx < 0 || (uint32_t)prev_idx >= find->match_count) {
        find->active_idx = (delta >= 0) ? 0 : (int32_t)(find->match_count - 1u);
    } else {
        int32_t n = (int32_t)find->match_count;
        find->active_idx = (prev_idx + delta + n) % n;
    }

    /* Paint-only invalidation (0 layout passes!) on old & new match nodes + counter */
    if (prev_idx >= 0 && (uint32_t)prev_idx < find->match_count) {
        find_mark_node_paint(find->ctx, find->matches[prev_idx].node);
    }
    find_mark_node_paint(find->ctx, find->matches[find->active_idx].node);
    if (ig_node_is_alive(find->ctx, find->win_root)) {
        ig_node_mark_dirty(find->ctx, find->win_root, IG_DIRTY_PAINT);
    }
    find_update_counter(find, true);
    find_scroll_to_match(find, &find->matches[find->active_idx]);
}

void ig_find_next(ig_find_t *find) { find_step_match(find, 1); }
void ig_find_prev(ig_find_t *find) { find_step_match(find, -1); }

void ig_find_reindex(ig_find_t *find) {
    if (!find || !find->open) return;
    find_reindex_internal(find, true, false);
}

uint32_t ig_find_match_count(const ig_find_t *find) {
    return find ? find->match_count : 0u;
}

int32_t ig_find_active_index(const ig_find_t *find) {
    if (!find || find->match_count == 0u) return -1;
    return find->active_idx;
}

bool ig_find_get_match(const ig_find_t *find, uint32_t index, ig_find_match_t *out_match) {
    if (!find || index >= find->match_count) return false;
    if (out_match) *out_match = find->matches[index];
    return true;
}

uint32_t ig_find_register_source(ig_find_t *find, const ig_find_source_t *source) {
    if (!find || !source || !source->search) return 0u;
    for (uint32_t i = 0u; i < IG_FIND_MAX_SOURCES; i++) {
        if (!find->sources[i].active) {
            uint32_t id = find->next_source_id++;
            if (id == 0u) id = find->next_source_id++;
            find->sources[i].id     = id;
            find->sources[i].active = true;
            find->sources[i].src    = *source;
            find->source_gen++;
            if (find->open && find->query_len > 0u) {
                find_reindex_internal(find, true, false);
            }
            return id;
        }
    }
    return 0u;
}

void ig_find_unregister_source(ig_find_t *find, uint32_t source_id) {
    if (!find || source_id == 0u) return;
    for (uint32_t i = 0u; i < IG_FIND_MAX_SOURCES; i++) {
        if (find->sources[i].active && find->sources[i].id == source_id) {
            memset(&find->sources[i], 0, sizeof(find->sources[i]));
            find->source_gen++;
            if (find->open && find->query_len > 0u) {
                find_reindex_internal(find, true, false);
            }
            return;
        }
    }
}
