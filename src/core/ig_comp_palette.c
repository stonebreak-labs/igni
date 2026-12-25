#include "ig_comp_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 28. Fuzzy Command Palette (Ctrl+K / ':') ==================== */

typedef struct {
    uint32_t           id;
    char              *category;
    char              *label;
    char              *shortcut;
    ig_palette_cmd_fn fn;
    void              *ud;
} ig_pal_cmd_t;

typedef struct {
    uint32_t cmd_idx;
    int      score;
} ig_pal_match_t;

#define IG_PAL_MAX_ROWS 8u

struct ig_palette {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_win_t        win;
    ig_node_t       win_root;
    ig_node_t       portal_root;
    ig_node_t       scrim;
    ig_node_t       card;
    ig_node_t       results_list;
    ig_node_t       input_node;
    ig_doc_t        query_doc;
    ig_node_t       row_nodes[IG_PAL_MAX_ROWS];
    ig_node_t       row_cats[IG_PAL_MAX_ROWS];
    ig_node_t       row_lbls[IG_PAL_MAX_ROWS];
    ig_node_t       row_keys[IG_PAL_MAX_ROWS];
    ig_node_t       empty_row;
    uint32_t         key_lid;

    ig_pal_cmd_t   *cmds;
    uint32_t         cmd_count;
    uint32_t         cmd_cap;
    ig_pal_match_t *matches;
    uint32_t         match_count;
    uint32_t         match_cap;
    int32_t          selected;
    uint32_t         scroll_off;
    uint32_t         refilter_gen;
    bool             open;
    bool             trapped;
    bool             ovl_counted;
};

typedef struct {
    ig_alloc_t    alloc;
    ig_palette_t *pal;
    uint32_t       row;
} ig_pal_row_ud_t;

static int fuzzy_substr_pos_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return -1;
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t i = 0u;
        while (i < nlen && h[i] &&
               tolower((unsigned char)h[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return (int)(h - hay);
    }
    return -1;
}

static int fuzzy_subseq_score(const char *query, const char *hay, bool is_label) {
    size_t qlen = strlen(query);
    const char *q = query;
    const char *h = hay;
    int score = 0;
    int streak = 0;
    int max_streak = 0;
    int first_hit = -1;
    int last_hit = -1;
    int word_starts = 0;
    while (*q && *h) {
        if (tolower((unsigned char)*q) == tolower((unsigned char)*h)) {
            int pos = (int)(h - hay);
            if (first_hit < 0) first_hit = pos;
            last_hit = pos;
            streak++;
            if (streak > max_streak) max_streak = streak;
            score += 12 + streak * 6;
            if (h == hay || h[-1] == ' ' || h[-1] == '-' || h[-1] == '/') {
                score += 14;
                word_starts++;
            }
            q++;
        } else {
            streak = 0;
        }
        h++;
    }
    if (*q != '\0') return -1;
    int span = (last_hit >= first_hit) ? (last_hit - first_hit + 1) : 0;
    int gaps = span - (int)qlen;
    /* Reject sparse scattered 1-char coincidences across unrelated words */
    if (!is_label && max_streak < 2) return -1;
    if (qlen >= 4u && max_streak < 2 && gaps > (int)qlen) return -1;
    if (max_streak < 2 && span > (int)qlen * 2 + 2 && word_starts < (int)qlen) return -1;
    score -= gaps * 4;
    if (score < 1) score = 1;
    if (score > 220) score = 220;
    return score;
}

static int fuzzy_score(const char *query, const char *cat, const char *lbl) {
    if (!query || !query[0]) return 100;
    const char *cstr = cat ? cat : "";
    const char *lstr = lbl ? lbl : "";
    size_t qlen = strlen(query);
    size_t llen = strlen(lstr);

    /* Tier 1: Direct exact / prefix / word-start / contiguous substring match on label */
    int lpos = fuzzy_substr_pos_ci(lstr, query);
    if (lpos >= 0) {
        if (lpos == 0 && qlen == llen) return 1200;
        int sc = 700;
        if (lpos == 0) sc += 250;
        else if (lstr[lpos - 1] == ' ' || lstr[lpos - 1] == '-' || lstr[lpos - 1] == '/') sc += 150;
        sc -= lpos * 2;
        if (sc < 420) sc = 420;
        return sc;
    }

    /* Tier 2: Contiguous substring match on category */
    int cpos = fuzzy_substr_pos_ci(cstr, query);
    if (cpos >= 0) {
        int sc = 360 + (cpos == 0 ? 40 : 0) - cpos * 2;
        return sc > 240 ? sc : 240;
    }

    /* Tier 3: Compact subsequence match inside label first (e.g. "mgc" -> "Run Magic Command") */
    int lsub = fuzzy_subseq_score(query, lstr, true);
    if (lsub >= 0) return lsub;

    /* Tier 4: Multi-word query across category + label (only if query has space or tight contiguous match) */
    if (strchr(query, ' ') != NULL) {
        char hay[256];
        snprintf(hay, sizeof(hay), "%s %s", cstr, lstr);
        return fuzzy_subseq_score(query, hay, false);
    }
    return -1;
}

static void pal_sync_rows(ig_palette_t *p) {
    if (!p) return;
    if (p->selected < 0) p->selected = 0;
    if (p->match_count == 0u) {
        p->selected   = 0;
        p->scroll_off = 0u;
    } else {
        if ((uint32_t)p->selected >= p->match_count) p->selected = (int32_t)p->match_count - 1;
        uint32_t sel_u = (uint32_t)p->selected;
        if (sel_u < p->scroll_off) p->scroll_off = sel_u;
        if (sel_u >= p->scroll_off + IG_PAL_MAX_ROWS) p->scroll_off = sel_u - IG_PAL_MAX_ROWS + 1u;
        if (p->match_count <= IG_PAL_MAX_ROWS) p->scroll_off = 0u;
        else if (p->scroll_off + IG_PAL_MAX_ROWS > p->match_count) p->scroll_off = p->match_count - IG_PAL_MAX_ROWS;
    }

    for (uint32_t r = 0u; r < IG_PAL_MAX_ROWS; r++) {
        uint32_t mi = p->scroll_off + r;
        if (mi < p->match_count) {
            const ig_pal_cmd_t *c = &p->cmds[p->matches[mi].cmd_idx];
            bool sel = ((int32_t)mi == p->selected);
            ig_node_set_display(p->ctx, p->row_nodes[r], IG_DISPLAY_FLEX);
            {
                ig_style_t rst = *ig_node_get_style(p->ctx, p->row_nodes[r]);
                rst.bg_kind    = sel ? IG_BG_SOLID : IG_BG_NONE;
                rst.bg_tok     = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
                rst.border_w   = sel ? 1.0f : 0.0f;
                rst.border_tok = sel ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
                rst.inner_rim  = sel ? 0.14f : 0.0f;
                ig_node_set_style(p->ctx, p->row_nodes[r], &rst);
            }
            ig_a11y_set_states(p->ctx, p->row_nodes[r], IG_A11Y_STATE_SELECTED, sel);
            ig_a11y_set_label(p->ctx, p->row_nodes[r], c->label ? c->label : "Command");
            ig_node_set_text(p->ctx, p->row_cats[r], c->category ? c->category : "");
            ig_node_set_text(p->ctx, p->row_lbls[r], c->label ? c->label : "");
            ig_node_set_text(p->ctx, p->row_keys[r], c->shortcut ? c->shortcut : "");
            ig_color_tok_t mt = sel ? IG_TOK_ACCENT_FG : IG_TOK_FG_TERTIARY;
            ig_node_set_text_style(p->ctx, p->row_cats[r], IG_TYPE_SMALL, mt, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text_style(p->ctx, p->row_lbls[r], IG_TYPE_BODY,  IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
            ig_node_set_text_style(p->ctx, p->row_keys[r], IG_TYPE_SMALL, mt, ig_rgba(0, 0, 0, 0), false);
        } else {
            ig_node_set_display(p->ctx, p->row_nodes[r], IG_DISPLAY_NONE);
        }
    }
    if (!ig_node_is_null(p->empty_row)) {
        ig_node_set_display(p->ctx, p->empty_row,
                             p->match_count == 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
}

static void pal_update_matches(ig_palette_t *p) {
    ig_str_buf_t qb;
    ig_str_buf_init(&qb, p->alloc);
    (void)ig_doc_get_text(p->ctx, p->query_doc, &qb);
    const char *q = ig_str_buf_cstr(&qb);

    if (p->cmd_count > p->match_cap) {
        ig_pal_match_t *nm = (ig_pal_match_t *)ig_mem_realloc(&p->alloc, p->matches,
                                                                 (size_t)p->cmd_count * sizeof(ig_pal_match_t));
        if (nm) { p->matches = nm; p->match_cap = p->cmd_count; }
    }
    p->match_count = 0u;
    for (uint32_t i = 0u; i < p->cmd_count && p->match_count < p->match_cap; i++) {
        int sc = fuzzy_score(q, p->cmds[i].category, p->cmds[i].label);
        if (sc >= 0) {
            p->matches[p->match_count].cmd_idx = i;
            p->matches[p->match_count].score   = sc;
            p->match_count++;
        }
    }
    /* Sort descending by score */
    for (uint32_t i = 1u; i < p->match_count; i++) {
        ig_pal_match_t key = p->matches[i];
        uint32_t j = i;
        while (j > 0u && p->matches[j - 1u].score < key.score) {
            p->matches[j] = p->matches[j - 1u];
            j--;
        }
        p->matches[j] = key;
    }
    p->refilter_gen++;
    pal_sync_rows(p);
    ig_str_buf_free(&qb);
}

static void pal_row_enter(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_pal_row_ud_t *ru = (ig_pal_row_ud_t *)ud;
    if (!ru || !ru->pal) return;
    uint32_t mi = ru->pal->scroll_off + ru->row;
    if (mi < ru->pal->match_count && ru->pal->selected != (int32_t)mi) {
        ru->pal->selected = (int32_t)mi;
        pal_sync_rows(ru->pal);
    }
}

static void pal_execute_row(ig_palette_t *p, uint32_t row_idx) {
    if (row_idx >= p->match_count) return;
    ig_ctx_t *ctx = p->ctx;
    ig_pal_cmd_t c = p->cmds[p->matches[row_idx].cmd_idx];
    ig_palette_close(p);
    if (c.fn) c.fn(ctx, c.id, c.ud);
}

static void pal_on_query_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ig_palette_t *p = (ig_palette_t *)ud;
    p->selected = 0;
    pal_update_matches(p);
}

static void pal_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ig_palette_t *p = (ig_palette_t *)ud;
    if (p->match_count > 0u) pal_execute_row(p, (uint32_t)p->selected);
}

static void pal_row_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_pal_row_ud_t *ru = (ig_pal_row_ud_t *)ud;
    pal_execute_row(ru->pal, ru->pal->scroll_off + ru->row);
}

static void pal_row_ud_free(void *ud) {
    ig_pal_row_ud_t *ru = (ig_pal_row_ud_t *)ud;
    if (!ru) return;
    ig_alloc_t a = ru->alloc;
    ig_mem_free(&a, ru);
}

static void pal_scrim_down(ig_ev_t *ev, void *ud) {
    ig_palette_t *p = (ig_palette_t *)ud;
    if (ig_node_eq(ev->target, p->scrim)) ig_palette_close(p);
}

static void pal_key_cap(ig_ev_t *ev, void *ud) {
    ig_palette_t *p = (ig_palette_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    uint32_t sflags = ig_ctx_shortcut_flags(ev->ctx);
    if ((ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u && (ev->mods & IG_MOD_ALT) == 0u && ch == 'k') {
        if (p->open) ig_palette_close(p);
        else         ig_palette_open(p);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!p->open && !(sflags & IG_SHORTCUT_DISABLE_BARE_KEYS) &&
        ch == ':' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u &&
        !ig_focus_is_text_input(ev->ctx) &&
        !ig_comp_ovl_higher_open(ev->ctx, IG_OVL_COUNT)) {
        ig_palette_open(p);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!p->open) return;
    if (ig_comp_ovl_higher_open(ev->ctx, IG_OVL_PALETTE)) return;

    if (ev->key == IG_KEY_ESCAPE) {
        ig_palette_close(p);
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IG_KEY_DOWN ||
               (ev->key == IG_KEY_TAB && (ev->mods & IG_MOD_SHIFT) == 0u)) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (p->match_count > 0u) {
            p->selected = (p->selected + 1) % (int32_t)p->match_count;
            pal_sync_rows(p);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    } else if (ev->key == IG_KEY_UP ||
               (ev->key == IG_KEY_TAB && (ev->mods & IG_MOD_SHIFT) != 0u)) {
        ig_focus_enter_keyboard_mode(ev->ctx);
        if (p->match_count > 0u) {
            p->selected = (p->selected - 1 + (int32_t)p->match_count) % (int32_t)p->match_count;
            pal_sync_rows(p);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void pal_cleanup(void *ud) {
    ig_palette_t *p = (ig_palette_t *)ud;
    if (!p) return;
    ig_comp_ovl_set_open(p->ctx, IG_OVL_PALETTE, &p->ovl_counted, false);
    if (p->ctx) {
        for (uint32_t i = 0u; i < p->ctx->wins.count; i++) {
            if (p->ctx->wins.svc_palette[i] == p) p->ctx->wins.svc_palette[i] = NULL;
        }
    }
    if (p->trapped) { ig_focus_trap_pop_node(p->ctx, p->card, true); p->trapped = false; }
    if (p->key_lid && ig_node_is_alive(p->ctx, p->win_root)) ig_node_off(p->ctx, p->win_root, p->key_lid);
    if (ig_node_is_alive(p->ctx, p->scrim)) ig_node_destroy(p->ctx, p->scrim);
    if (!ig_doc_is_null(p->query_doc)) ig_doc_destroy(p->ctx, p->query_doc);
    ig_alloc_t a = p->alloc;
    for (uint32_t i = 0u; i < p->cmd_count; i++) {
        ig_mem_free(&a, p->cmds[i].category);
        ig_mem_free(&a, p->cmds[i].label);
        ig_mem_free(&a, p->cmds[i].shortcut);
    }
    ig_mem_free(&a, p->cmds);
    ig_mem_free(&a, p->matches);
    ig_mem_free(&a, p);
}

ig_palette_t *ig_palette_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_node_t proot = ig_comp_find_portal_root(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    ig_palette_t *p = (ig_palette_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_palette_t));
    if (!p) return NULL;
    p->alloc       = ctx->alloc;
    p->ctx         = ctx;
    p->win         = win;
    p->win_root    = wroot;
    p->portal_root = proot;
    p->query_doc   = ig_doc_create(ctx, "");

    p->scrim = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, p->scrim);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display     = IG_DISPLAY_NONE;
        li.pos         = IG_POS_ABSOLUTE;
        li.inset_x     = ig_px(0.0f);
        li.inset_y     = ig_px(0.0f);
        li.width       = ig_pct(100.0f);
        li.height      = ig_pct(100.0f);
        li.dir         = IG_DIR_COL;
        li.align_items = IG_CENTER;
        li.pad         = ig_pad_trbl_rem(4.0f, 1.0f, 1.0f, 1.0f);
        ig_node_set_layout(ctx, p->scrim, &li);
        ig_style_t st = ig_style_default();
        st.bg_kind = IG_BG_SOLID;
        st.bg_tok  = IG_TOK_SURFACE_SCRIM;
        st.z_index = 800;
        ig_node_set_style(ctx, p->scrim, &st);
    }

    IG_MOUNT(ctx, p->scrim) {
        p->card = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.45f),
                        .w = ig_pct(100.0f), .max_w = ig_rem(34.0f), .max_h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.85f, .elev = IG_ELEV_3,
                        .inner_rim = 0.155f, .backdrop_blur = 20.0f },
            .role   = IG_A11Y_ROLE_DIALOG, .a11y_label = "Command Palette",
        });
        ig_a11y_set_states(ctx, p->card, IG_A11Y_STATE_MODAL, true);
        ig_builder_push(ctx, p->card);

        /* Recessed search bar row at top */
        ig_node_t search_bar = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
                        .pad = ig_pad_xy_rem(0.25f, 0.0f), .w = ig_pct(100.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE, .border_w = 0.0f },
        });
        ig_builder_push(ctx, search_bar);
        ig_build_icon(ctx, IG_ICON_SEARCH, &(ig_icon_spec_t){
            .size_rem = 0.95f, .fg_tok = IG_TOK_FG_TERTIARY,
        });
        p->input_node = ig_build_textfield(ctx, &(ig_textfield_t){
            .doc = p->query_doc, .placeholder = "Type a command...", .a11y_label = "Command palette search",
            .w = ig_grow(1.0f),
            .on_change = pal_on_query_change, .on_submit = pal_on_submit, .ud = p,
        });
        {
            uint32_t iidx = 0u;
            if (ig_node_resolve(ctx, p->input_node, &iidx)) {
                ctx->nodes.layout_hot[iidx].flex_grow   = 1.0f;
                ctx->nodes.layout_hot[iidx].flex_shrink = 1.0f;
                ig_layout_ext_t *ilx = ig_node_layout_ext_ensure(ctx, iidx);
                if (ilx) ilx->min_w = ig_px(0.0f);
                ctx->nodes.style_hot[iidx].border_w   = 0.0f;
                ctx->nodes.style_hot[iidx].border_tok = (uint8_t)IG_TOK_NONE;
            }
        }
        ig_builder_pop(ctx);

        ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        });

        p->results_list = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.18f), .w = ig_pct(100.0f),
                        .h = ig_auto(), .min_h = ig_px(0.0f), .max_h = ig_rem(22.0f),
                        .flex_shrink = 1.0f, .flex_shrink_set = true,
                        .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
        });
        ig_builder_push(ctx, p->results_list);
        for (uint32_t r = 0u; r < IG_PAL_MAX_ROWS; r++) {
            p->row_nodes[r] = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.65f),
                            .pad = ig_pad_xy_rem(0.70f, 0.42f), .w = ig_pct(100.0f),
                            .min_h = ig_rem(2.35f), .no_shrink = true },
                .style  = { .radius_rem = 0.48f },
                .role   = IG_A11Y_ROLE_MENUITEM, .a11y_label = "Command",
            });
            uint32_t ridx = 0u;
            if (ig_node_resolve(ctx, p->row_nodes[r], &ridx)) ctx->nodes.style_hot[ridx].cursor = (uint8_t)IG_CURSOR_POINTER;
            ig_builder_push(ctx, p->row_nodes[r]);
            p->row_cats[r] = ig_build_text(ctx, "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .no_shrink = true, .non_selectable = true });
            p->row_lbls[r] = ig_build_text(ctx, "", &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
            {
                uint32_t lidx = 0u;
                if (ig_node_resolve(ctx, p->row_lbls[r], &lidx)) {
                    ctx->nodes.layout_hot[lidx].flex_shrink = 1.0f;
                    ig_layout_ext_t *llx = ig_node_layout_ext_ensure(ctx, lidx);
                    if (llx) llx->min_w = ig_px(0.0f);
                }
            }
            ig_build_spacer(ctx);
            p->row_keys[r] = ig_build_text(ctx, "", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .no_shrink = true, .non_selectable = true });
            ig_builder_pop(ctx);

            ig_pal_row_ud_t *ru = (ig_pal_row_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_pal_row_ud_t));
            if (ru) {
                ru->alloc = ctx->alloc; ru->pal = p; ru->row = r;
                ig_on_cleanup(ctx, pal_row_ud_free, ru);
                ig_node_on(ctx, p->row_nodes[r], IG_EV_POINTER_ENTER, false, pal_row_enter, ru);
                ig_node_on(ctx, p->row_nodes[r], IG_EV_CLICK,         false, pal_row_click, ru);
            }
        }
        p->empty_row = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.75f, 0.85f), .w = ig_pct(100.0f), .no_shrink = true },
        });
        ig_builder_push(ctx, p->empty_row);
        ig_build_text(ctx, "No matching commands", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true,
        });
        ig_builder_pop(ctx);
        ig_node_set_display(ctx, p->empty_row, IG_DISPLAY_NONE);
        ig_builder_pop(ctx); /* results_list */
        ig_builder_pop(ctx); /* card */
    }

    p->key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true, pal_key_cap, p);
    ig_node_on(ctx, p->scrim, IG_EV_POINTER_DOWN, false, pal_scrim_down, p);
    ig_on_cleanup(ctx, pal_cleanup, p);
    return p;
}

void ig_palette_add_cmd(ig_palette_t *pal, uint32_t id, const char *category,
                         const char *label, const char *shortcut,
                         ig_palette_cmd_fn fn, void *ud) {
    if (!pal || !label) return;
    if (pal->cmd_count >= pal->cmd_cap) {
        uint32_t ncap = pal->cmd_cap ? pal->cmd_cap * 2u : 16u;
        ig_pal_cmd_t *nc = (ig_pal_cmd_t *)ig_mem_realloc(&pal->alloc, pal->cmds, (size_t)ncap * sizeof(ig_pal_cmd_t));
        if (!nc) return;
        pal->cmds    = nc;
        pal->cmd_cap = ncap;
    }
    ig_pal_cmd_t *c = &pal->cmds[pal->cmd_count++];
    c->id       = id;
    c->category = ig_strdup_alloc(&pal->alloc, category ? category : "Command");
    c->label    = ig_strdup_alloc(&pal->alloc, label);
    c->shortcut = ig_strdup_alloc(&pal->alloc, shortcut ? shortcut : "");
    c->fn       = fn;
    c->ud       = ud;
}

void ig_palette_clear_cmds(ig_palette_t *pal) {
    if (!pal) return;
    for (uint32_t i = 0u; i < pal->cmd_count; i++) {
        ig_mem_free(&pal->alloc, pal->cmds[i].category);
        ig_mem_free(&pal->alloc, pal->cmds[i].label);
        ig_mem_free(&pal->alloc, pal->cmds[i].shortcut);
    }
    pal->cmd_count   = 0u;
    pal->match_count = 0u;
    pal->selected    = 0;
    if (pal->open) pal_update_matches(pal);
}

void ig_palette_remove_by_ud(ig_palette_t *pal, ig_palette_cmd_fn fn, void *ud) {
    if (!pal || !fn) return;
    uint32_t w = 0u;
    bool removed = false;
    for (uint32_t i = 0u; i < pal->cmd_count; i++) {
        if (pal->cmds[i].fn == fn && pal->cmds[i].ud == ud) {
            ig_mem_free(&pal->alloc, pal->cmds[i].category);
            ig_mem_free(&pal->alloc, pal->cmds[i].label);
            ig_mem_free(&pal->alloc, pal->cmds[i].shortcut);
            removed = true;
        } else {
            if (w != i) pal->cmds[w] = pal->cmds[i];
            w++;
        }
    }
    if (!removed) return;
    pal->cmd_count = w;
    if (pal->selected >= (int32_t)w) pal->selected = w > 0u ? (int32_t)(w - 1u) : 0;
    if (pal->open) {
        pal_update_matches(pal);
    } else if (pal->match_count > w) {
        pal->match_count = w;
    }
}

void ig_palette_open(ig_palette_t *pal) {
    if (!pal || pal->open) return;
    pal->open     = true;
    pal->selected = 0;
    ig_comp_ovl_set_open(pal->ctx, IG_OVL_PALETTE, &pal->ovl_counted, true);
    ig_doc_set_text(pal->ctx, pal->query_doc, "", 0u);
    ig_node_set_display(pal->ctx, pal->scrim, IG_DISPLAY_FLEX);
    if (!pal->trapped) {
        ig_focus_trap_push(pal->ctx, pal->card, ig_focus_get(pal->ctx));
        pal->trapped = true;
    }
    ig_focus_set(pal->ctx, pal->input_node);
    pal_update_matches(pal);
}

void ig_palette_close(ig_palette_t *pal) {
    if (!pal || !pal->open) return;
    pal->open = false;
    ig_comp_ovl_set_open(pal->ctx, IG_OVL_PALETTE, &pal->ovl_counted, false);
    ig_node_set_display(pal->ctx, pal->scrim, IG_DISPLAY_NONE);
    if (pal->trapped) {
        pal->trapped = false;
        ig_focus_trap_pop_node(pal->ctx, pal->card, true);
    }
}

bool ig_palette_is_open(const ig_palette_t *pal) { return pal ? pal->open : false; }
uint32_t ig_palette_match_count(const ig_palette_t *pal) { return pal ? pal->match_count : 0u; }

void ig_palette_set_query(ig_palette_t *pal, const char *query) {
    if (!pal) return;
    const char *q = query ? query : "";
    ig_doc_set_text(pal->ctx, pal->query_doc, q, strlen(q));
    pal->selected = 0;
    pal_update_matches(pal);
}


ig_palette_t *ig_win_palette(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_palette[widx]) {
        ig_palette_t *p = (ig_palette_t *)ctx->wins.svc_palette[widx];
        ig_node_t proot = ig_comp_resolve_builder_portal_root(ctx, p->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            p->portal_root = proot;
            if (ig_node_is_alive(ctx, p->scrim) && !ig_node_eq(ig_node_parent(ctx, p->scrim), proot)) {
                ig_node_append(ctx, proot, p->scrim);
            }
        }
        return p;
    }
    ig_scope_t sc = ig_comp_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_palette_t *svc = ig_palette_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_palette[widx] = svc;
    return svc;
}

/* ==================== 29. Vimium Hint Overlay (f / Ctrl+J) ==================== */

#define IG_HINTS_MAX 81u

typedef struct {
    ig_node_t target;
    ig_node_t badge;
    ig_rect_t vis_rect;
    char       keys[4];
} ig_hint_entry_t;

struct ig_hints {
    ig_alloc_t      alloc;
    ig_ctx_t       *ctx;
    ig_win_t        win;
    ig_node_t       win_root;
    ig_node_t       portal_root;
    ig_node_t       layer;
    uint32_t         key_lid;
    ig_hint_entry_t entries[IG_HINTS_MAX];
    uint32_t         count;
    char             typed[4];
    uint32_t         typed_len;
    bool             open;
    bool             ovl_counted;
};

static void hints_collect_rec(ig_hints_t *h, uint32_t idx, ig_rect_t win_r) {
    const ig_nodes_soa_t *n = &h->ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(h->ctx, idx)) return;
    uint32_t ast = ig_node_a11y_states(h->ctx, idx);
    if (ast & IG_A11Y_STATE_HIDDEN) return;
    ig_node_t nh = ig_node_from_idx(h->ctx, idx);
    if (ig_node_eq(nh, h->layer)) return;

    if ((ast & IG_A11Y_STATE_FOCUSABLE) &&
        !(ast & IG_A11Y_STATE_DISABLED) &&
        h->count < IG_HINTS_MAX) {
        ig_rect_t vis = ig_rect_intersect(n->layout_out[idx].rect, n->layout_out[idx].clip_rect);
        vis = ig_rect_intersect(vis, win_r);
        if (vis.w >= 4.0f && vis.h >= 4.0f) {
            h->entries[h->count].target   = nh;
            h->entries[h->count].vis_rect = vis;
            h->count++;
        }
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        hints_collect_rec(h, c, win_r);
    }
}

static void hints_rebuild_badges(ig_hints_t *h) {
    static const char k_home[] = "asdfghjkl";
    ig_node_clear_children(h->ctx, h->layer);
    h->count     = 0u;
    h->typed[0]  = '\0';
    h->typed_len = 0u;

    ig_node_t proot = ig_node_is_alive(h->ctx, h->portal_root) ? h->portal_root : h->win_root;
    if (ig_node_is_alive(h->ctx, h->layer) && ig_node_is_alive(h->ctx, proot) &&
        !ig_node_eq(ig_node_parent(h->ctx, h->layer), proot)) {
        ig_node_append(h->ctx, proot, h->layer);
    }
    ig_rect_t bounds = ig_comp_portal_bounds(h->ctx, h->win, proot);

    ig_node_t scope = ig_focus_trap_current(h->ctx);
    if (ig_node_is_null(scope)) scope = proot;
    uint32_t ridx = 0u;
    if (ig_node_resolve(h->ctx, scope, &ridx)) hints_collect_rec(h, ridx, bounds);

    float rem = (h->ctx->tokens.rem_px > 1.0f) ? h->ctx->tokens.rem_px : 14.0f;
    bool two_char = (h->count > 9u);
    float est_bw = ceilf(rem * (two_char ? 1.95f : 1.45f));
    float est_bh = ceilf(rem * 1.45f);
    for (uint32_t i = 0u; i < h->count; i++) {
        if (!two_char) {
            h->entries[i].keys[0] = k_home[i % 9u];
            h->entries[i].keys[1] = '\0';
        } else {
            h->entries[i].keys[0] = k_home[(i / 9u) % 9u];
            h->entries[i].keys[1] = k_home[i % 9u];
            h->entries[i].keys[2] = '\0';
        }
        ig_rect_t vr = h->entries[i].vis_rect;
        float bx = ig_clampf(vr.x - bounds.x, 2.0f, fmaxf(2.0f, bounds.w - est_bw - 2.0f));
        float by = ig_clampf(vr.y - bounds.y, 2.0f, fmaxf(2.0f, bounds.h - est_bh - 2.0f));
        ig_node_t b = ig_node_create(h->ctx, IG_NODE_BOX);
        ig_node_append(h->ctx, h->layer, b);
        {
            ig_layout_in_t li = ig_layout_in_default();
            li.pos     = IG_POS_ABSOLUTE;
            li.inset_x = ig_px(bx);
            li.inset_y = ig_px(by);
            li.pad     = ig_pad_xy_rem(0.35f, 0.1f);
            ig_node_set_layout(h->ctx, b, &li);
            ig_style_t st = ig_style_default();
            st.bg_kind        = IG_BG_SOLID;
            st.bg_tok         = IG_TOK_ACCENT;
            st.radius         = ig_radii_all(h->ctx->tokens.rad_sm);
            st.elev           = IG_ELEV_2;
            st.inner_rim      = 0.18f;
            st.pointer_events = IG_PE_NONE;
            ig_node_set_style(h->ctx, b, &st);
        }
        IG_MOUNT(h->ctx, b) {
            ig_build_text(h->ctx, h->entries[i].keys, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_ON, .monospace = true, .non_selectable = true,
            });
        }
        h->entries[i].badge = b;
    }
}

static void hints_key_cap(ig_ev_t *ev, void *ud) {
    ig_hints_t *h = (ig_hints_t *)ud;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    uint32_t sflags = ig_ctx_shortcut_flags(ev->ctx);
    if (!(sflags & IG_SHORTCUT_DISABLE_CTRL_J) &&
        (ev->mods & IG_MOD_CTRL) != 0u && ch == 'j') {
        ig_hints_toggle(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!h->open && !(sflags & IG_SHORTCUT_DISABLE_BARE_KEYS) &&
        ch == 'f' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u &&
        !ig_focus_is_text_input(ev->ctx) &&
        !ig_comp_ovl_higher_open(ev->ctx, IG_OVL_COUNT)) {
        ig_hints_open(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (!h->open) return;

    if (ev->key == IG_KEY_ESCAPE) {
        ig_hints_close(h);
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ev->key == IG_KEY_BACKSPACE && h->typed_len > 0u) {
        h->typed[--h->typed_len] = '\0';
        for (uint32_t i = 0u; i < h->count; i++) {
            bool match = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            ig_node_set_display(h->ctx, h->entries[i].badge, match ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
        return;
    }
    if (ch >= 'a' && ch <= 'z' && (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT)) == 0u) {
        if (h->typed_len < 2u) {
            h->typed[h->typed_len++] = (char)ch;
            h->typed[h->typed_len]   = '\0';
        }
        uint32_t matches = 0u;
        int32_t  exact   = -1;
        for (uint32_t i = 0u; i < h->count; i++) {
            bool pref = (strncmp(h->entries[i].keys, h->typed, h->typed_len) == 0);
            ig_node_set_display(h->ctx, h->entries[i].badge, pref ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            if (pref) matches++;
            if (strcmp(h->entries[i].keys, h->typed) == 0) exact = (int32_t)i;
        }
        if (exact >= 0) {
            ig_node_t tgt = h->entries[exact].target;
            ig_hints_close(h);
            if (ig_node_is_alive(h->ctx, tgt)) {
                ig_focus_enter_keyboard_mode(h->ctx);
                ig_focus_set(h->ctx, tgt);
                ig_a11y_info_t info;
                if (ig_a11y_get_info(h->ctx, tgt, &info) && info.role != IG_A11Y_ROLE_TEXTBOX) {
                    ig_ev_t clk;
                    memset(&clk, 0, sizeof(clk));
                    clk.win         = h->win;
                    clk.type        = IG_EV_CLICK;
                    clk.target      = tgt;
                    clk.click_count = 1u;
                    clk.time_ms     = ev->time_ms;
                    ig_event_dispatch(h->ctx, &clk);
                }
            }
        } else if (matches == 0u) {
            ig_hints_close(h);
        }
        ev->stop_propagation = true; ev->prevent_default = true;
    }
}

static void hints_cleanup(void *ud) {
    ig_hints_t *h = (ig_hints_t *)ud;
    if (!h) return;
    ig_comp_ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, false);
    if (h->ctx) {
        for (uint32_t i = 0u; i < h->ctx->wins.count; i++) {
            if (h->ctx->wins.svc_hints[i] == h) h->ctx->wins.svc_hints[i] = NULL;
        }
    }
    if (h->key_lid && ig_node_is_alive(h->ctx, h->win_root)) ig_node_off(h->ctx, h->win_root, h->key_lid);
    if (ig_node_is_alive(h->ctx, h->layer)) ig_node_destroy(h->ctx, h->layer);
    ig_alloc_t a = h->alloc;
    ig_mem_free(&a, h);
}

ig_hints_t *ig_hints_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx) return NULL;
    ig_node_t wroot = ig_win_root(ctx, win);
    if (ig_node_is_null(wroot)) return NULL;
    ig_node_t proot = ig_comp_find_portal_root(ctx, ig_builder_parent(ctx));
    if (!ig_node_is_alive(ctx, proot)) proot = wroot;
    ig_hints_t *h = (ig_hints_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_hints_t));
    if (!h) return NULL;
    h->alloc       = ctx->alloc;
    h->ctx         = ctx;
    h->win         = win;
    h->win_root    = wroot;
    h->portal_root = proot;
    h->layer       = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, proot, h->layer);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.display = IG_DISPLAY_NONE;
        li.pos     = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(0.0f);
        li.inset_y = ig_px(0.0f);
        li.width   = ig_pct(100.0f);
        li.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, h->layer, &li);
        ig_style_t st = ig_style_default();
        st.z_index        = 940;
        st.pointer_events = IG_PE_NONE;
        ig_node_set_style(ctx, h->layer, &st);
    }
    h->key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true, hints_key_cap, h);
    ig_on_cleanup(ctx, hints_cleanup, h);
    return h;
}

void ig_hints_open(ig_hints_t *h) {
    if (!h) return;
    h->open = true;
    ig_focus_enter_keyboard_mode(h->ctx);
    ig_comp_ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, true);
    hints_rebuild_badges(h);
    ig_node_set_display(h->ctx, h->layer, IG_DISPLAY_FLEX);
}

void ig_hints_close(ig_hints_t *h) {
    if (!h) return;
    h->open = false;
    ig_comp_ovl_set_open(h->ctx, IG_OVL_HINTS, &h->ovl_counted, false);
    h->typed_len = 0u;
    h->typed[0]  = '\0';
    ig_node_set_display(h->ctx, h->layer, IG_DISPLAY_NONE);
}

void ig_hints_toggle(ig_hints_t *h) {
    if (!h) return;
    if (h->open) ig_hints_close(h);
    else         ig_hints_open(h);
}

bool ig_hints_is_open(const ig_hints_t *h) { return h ? h->open : false; }
uint32_t ig_hints_count(const ig_hints_t *h) { return h ? h->count : 0u; }
const char *ig_hints_key_for_index(const ig_hints_t *h, uint32_t idx) {
    return (h && idx < h->count) ? h->entries[idx].keys : "";
}


ig_hints_t *ig_win_hints(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    if (ctx->wins.svc_hints[widx]) {
        ig_hints_t *h = (ig_hints_t *)ctx->wins.svc_hints[widx];
        ig_node_t proot = ig_comp_resolve_builder_portal_root(ctx, h->win_root);
        if (!ig_node_is_null(proot) && ig_node_is_alive(ctx, proot)) {
            h->portal_root = proot;
            if (ig_node_is_alive(ctx, h->layer) && !ig_node_eq(ig_node_parent(ctx, h->layer), proot)) {
                ig_node_append(ctx, proot, h->layer);
            }
        }
        return h;
    }
    ig_scope_t sc = ig_comp_win_ensure_svc_scope(ctx, widx);
    ig_node_t saved_last = ctx->build_last;
    ig_scope_push(ctx, sc);
    ig_hints_t *svc = ig_hints_create(ctx, win);
    ig_scope_pop(ctx);
    ctx->build_last = saved_last;
    ctx->wins.svc_hints[widx] = svc;
    return svc;
}
