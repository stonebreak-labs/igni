/*
 * src/core/ig_collections.c — O(1) Multi-Selection Controller & Keyed Struct-Slice FOR
 *
 * Pure ISO C11, scope-owned, zero OS/GPU headers.
 * Open-addressing hash index guarantees O(1) contains/toggle/insert at 100k+ items.
 * Isolated unit: dead-code-stripped to 0 B when unused.
 */
#include "ig_internal.h"
#include "ig_collections.h"

#include <string.h>

/* ==================== O(1) Hash-Indexed Multi-Selection Controller ==================== */

#define IG_SEL_HT_TOMBSTONE 0xFFFFFFFFu

typedef struct {
    uint64_t key;
    uint32_t pos_plus1; /* 0 = empty, >0 = keys[] idx + 1, IG_SEL_HT_TOMBSTONE = deleted */
} ig_sel_ht_slot_t;

struct ig_selection {
    ig_alloc_t          alloc;
    ig_ctx_t           *ctx;
    ig_selection_mode_t mode;
    uint64_t           *keys;
    uint32_t            count;
    uint32_t            cap;
    ig_sel_ht_slot_t   *ht;
    uint32_t            ht_cap;
    uint32_t            ht_used;
    int32_t             anchor_index;
    int32_t             focus_index;
    uint64_t            primary_key;
    int32_t             version;
    ig_sig_t            version_sig;
    ig_sig_t            count_sig;
    ig_sig_t            primary_key_sig;
};

static uint32_t sel_hash_u64(uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return (uint32_t)x;
}

static void sel_cleanup(void *ud) {
    ig_selection_t *sel = (ig_selection_t *)ud;
    if (!sel) return;
    ig_alloc_t a = sel->alloc;
    ig_mem_free(&a, sel->keys);
    ig_mem_free(&a, sel->ht);
    ig_mem_free(&a, sel);
}

static bool sel_ht_rehash(ig_selection_t *sel, uint32_t min_items) {
    uint32_t ncap = 32u;
    uint32_t target = min_items * 2u + 8u;
    while (ncap < target && ncap < (1u << 28)) ncap *= 2u;
    ig_sel_ht_slot_t *nht = (ig_sel_ht_slot_t *)ig_mem_calloc(&sel->alloc, ncap,
                                                               sizeof(ig_sel_ht_slot_t));
    if (!nht) return false;
    uint32_t mask = ncap - 1u;
    for (uint32_t i = 0u; i < sel->count; i++) {
        uint64_t k = sel->keys[i];
        uint32_t h = sel_hash_u64(k) & mask;
        while (nht[h].pos_plus1 != 0u) h = (h + 1u) & mask;
        nht[h].key       = k;
        nht[h].pos_plus1 = i + 1u;
    }
    ig_mem_free(&sel->alloc, sel->ht);
    sel->ht      = nht;
    sel->ht_cap  = ncap;
    sel->ht_used = sel->count;
    return true;
}

static void sel_clear_storage(ig_selection_t *sel) {
    if (sel->ht && sel->ht_used > 0u) {
        memset(sel->ht, 0, (size_t)sel->ht_cap * sizeof(ig_sel_ht_slot_t));
    }
    sel->count   = 0u;
    sel->ht_used = 0u;
}

static bool sel_reserve(ig_selection_t *sel, uint32_t want_items) {
    if (want_items > sel->cap) {
        uint32_t ncap = sel->cap ? sel->cap : 16u;
        while (ncap < want_items) ncap *= 2u;
        uint64_t *nk = (uint64_t *)ig_mem_realloc(&sel->alloc, sel->keys,
                                                  (size_t)ncap * sizeof(uint64_t));
        if (!nk) return false;
        sel->keys = nk;
        sel->cap  = ncap;
    }
    if (sel->ht_cap == 0u || (want_items * 2u + 8u) > sel->ht_cap) {
        if (!sel_ht_rehash(sel, want_items)) return false;
    }
    return true;
}

static bool sel_find_slot(const ig_selection_t *sel, uint64_t key,
                          uint32_t *out_pos, uint32_t *out_hslot) {
    if (!sel || sel->count == 0u || !sel->ht || sel->ht_cap == 0u) return false;
    uint32_t mask = sel->ht_cap - 1u;
    uint32_t h    = sel_hash_u64(key) & mask;
    for (;;) {
        uint32_t p1 = sel->ht[h].pos_plus1;
        if (p1 == 0u) return false;
        if (p1 != IG_SEL_HT_TOMBSTONE && sel->ht[h].key == key) {
            if (out_pos)   *out_pos   = p1 - 1u;
            if (out_hslot) *out_hslot = h;
            return true;
        }
        h = (h + 1u) & mask;
    }
}

static bool sel_push_unique(ig_selection_t *sel, uint64_t key) {
    if (sel->ht_cap == 0u || (sel->ht_used + 1u) * 2u >= sel->ht_cap) {
        if (!sel_ht_rehash(sel, sel->count + 16u)) return false;
    }
    uint32_t mask       = sel->ht_cap - 1u;
    uint32_t h          = sel_hash_u64(key) & mask;
    uint32_t first_tomb = IG_INVALID_IDX;
    for (;;) {
        uint32_t p1 = sel->ht[h].pos_plus1;
        if (p1 == 0u) break;
        if (p1 == IG_SEL_HT_TOMBSTONE) {
            if (first_tomb == IG_INVALID_IDX) first_tomb = h;
        } else if (sel->ht[h].key == key) {
            return false;
        }
        h = (h + 1u) & mask;
    }
    if (sel->count >= sel->cap) {
        uint32_t ncap = sel->cap ? sel->cap * 2u : 16u;
        uint64_t *nk = (uint64_t *)ig_mem_realloc(&sel->alloc, sel->keys,
                                                  (size_t)ncap * sizeof(uint64_t));
        if (!nk) return false;
        sel->keys = nk;
        sel->cap  = ncap;
    }
    uint32_t pos = sel->count++;
    sel->keys[pos] = key;
    uint32_t ins = (first_tomb != IG_INVALID_IDX) ? first_tomb : h;
    if (first_tomb == IG_INVALID_IDX) sel->ht_used++;
    sel->ht[ins].key       = key;
    sel->ht[ins].pos_plus1 = pos + 1u;
    return true;
}

static void sel_sync_signals(ig_selection_t *sel) {
    if (!sel || !sel->ctx) return;
    sel->version++;
    IG_BATCH(sel->ctx) {
        ig_sig_set_i32(sel->ctx, sel->count_sig, (int32_t)sel->count);
        ig_sig_set_i32(sel->ctx, sel->primary_key_sig,
                       sel->count > 0u ? (int32_t)(uint32_t)sel->primary_key : 0);
        ig_sig_set_i32(sel->ctx, sel->version_sig, sel->version);
    }
}

ig_selection_t *ig_selection_create(ig_ctx_t *ctx, ig_selection_mode_t mode) {
    if (!ctx) return NULL;
    ig_selection_t *sel = (ig_selection_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_selection_t));
    if (!sel) return NULL;
    sel->alloc           = ctx->alloc;
    sel->ctx             = ctx;
    sel->mode            = mode;
    sel->anchor_index    = -1;
    sel->focus_index     = -1;
    sel->version_sig     = ig_sig_i32(ctx, 0);
    sel->count_sig       = ig_sig_i32(ctx, 0);
    sel->primary_key_sig = ig_sig_i32(ctx, 0);
    ig_on_cleanup(ctx, sel_cleanup, sel);
    return sel;
}

ig_sig_t ig_selection_version_sig(const ig_selection_t *sel) {
    return sel ? sel->version_sig : IG_SIG_NULL;
}

ig_sig_t ig_selection_count_sig(const ig_selection_t *sel) {
    return sel ? sel->count_sig : IG_SIG_NULL;
}

ig_sig_t ig_selection_primary_key_sig(const ig_selection_t *sel) {
    return sel ? sel->primary_key_sig : IG_SIG_NULL;
}

ig_selection_mode_t ig_selection_mode(const ig_selection_t *sel) {
    return sel ? sel->mode : IG_SEL_SINGLE;
}

bool ig_selection_contains(const ig_selection_t *sel, uint64_t key) {
    return sel_find_slot(sel, key, NULL, NULL);
}

uint32_t ig_selection_count(const ig_selection_t *sel) {
    return sel ? sel->count : 0u;
}

uint64_t ig_selection_key_at(const ig_selection_t *sel, uint32_t pos) {
    return (sel && pos < sel->count) ? sel->keys[pos] : 0u;
}

uint64_t ig_selection_primary_key(const ig_selection_t *sel) {
    return (sel && sel->count > 0u) ? sel->primary_key : 0u;
}

int32_t ig_selection_anchor_index(const ig_selection_t *sel) {
    return sel ? sel->anchor_index : -1;
}

int32_t ig_selection_focus_index(const ig_selection_t *sel) {
    return sel ? sel->focus_index : -1;
}

void ig_selection_clear(ig_selection_t *sel) {
    if (!sel) return;
    if (sel->count == 0u && sel->anchor_index < 0 && sel->focus_index < 0) return;
    sel_clear_storage(sel);
    sel->anchor_index = -1;
    sel->focus_index  = -1;
    sel->primary_key  = 0u;
    sel_sync_signals(sel);
}

void ig_selection_select_one(ig_selection_t *sel, uint32_t index, uint64_t key) {
    if (!sel) return;
    sel_clear_storage(sel);
    (void)sel_push_unique(sel, key);
    sel->anchor_index = (int32_t)index;
    sel->focus_index  = (int32_t)index;
    sel->primary_key  = key;
    sel_sync_signals(sel);
}

void ig_selection_toggle(ig_selection_t *sel, uint32_t index, uint64_t key) {
    if (!sel) return;
    if (sel->mode == IG_SEL_SINGLE) {
        if (sel->count == 1u && sel->keys[0] == key) {
            ig_selection_clear(sel);
        } else {
            ig_selection_select_one(sel, index, key);
        }
        return;
    }
    uint32_t pos = 0u, hslot = 0u;
    if (sel_find_slot(sel, key, &pos, &hslot)) {
        sel->ht[hslot].pos_plus1 = IG_SEL_HT_TOMBSTONE;
        uint32_t last = sel->count - 1u;
        if (pos != last) {
            uint64_t moved = sel->keys[last];
            sel->keys[pos] = moved;
            uint32_t moved_hs = 0u;
            if (sel_find_slot(sel, moved, NULL, &moved_hs)) {
                sel->ht[moved_hs].pos_plus1 = pos + 1u;
            }
        }
        sel->count--;
        if (sel->ht_used > sel->count * 2u + 32u) {
            (void)sel_ht_rehash(sel, sel->count + 16u);
        }
        if (sel->primary_key == key) {
            sel->primary_key = sel->count > 0u ? sel->keys[sel->count - 1u] : 0u;
        }
    } else {
        (void)sel_push_unique(sel, key);
        sel->primary_key = key;
    }
    sel->anchor_index = (int32_t)index;
    sel->focus_index  = (int32_t)index;
    sel_sync_signals(sel);
}

void ig_selection_select_all(ig_selection_t *sel, uint32_t total_count,
                             ig_sel_key_fn key_at, void *ud) {
    if (!sel) return;
    if (total_count == 0u) {
        ig_selection_clear(sel);
        return;
    }
    if (sel->mode == IG_SEL_SINGLE) {
        uint64_t k0 = key_at ? key_at(0u, ud) : 0u;
        ig_selection_select_one(sel, 0u, k0);
        return;
    }
    sel_clear_storage(sel);
    if (!sel_reserve(sel, total_count)) return;
    for (uint32_t i = 0u; i < total_count; i++) {
        uint64_t k = key_at ? key_at(i, ud) : (uint64_t)i;
        (void)sel_push_unique(sel, k);
    }
    sel->anchor_index = 0;
    sel->focus_index  = (int32_t)(total_count - 1u);
    sel->primary_key  = sel->count > 0u ? sel->keys[sel->count - 1u] : 0u;
    sel_sync_signals(sel);
}

static void sel_select_range(ig_selection_t *sel, uint32_t from_idx, uint32_t to_idx,
                             uint32_t total_count, ig_sel_key_fn key_at, void *ud,
                             bool additive) {
    if (!sel || total_count == 0u) return;
    if (from_idx >= total_count) from_idx = total_count - 1u;
    if (to_idx >= total_count)   to_idx   = total_count - 1u;
    uint32_t lo = from_idx < to_idx ? from_idx : to_idx;
    uint32_t hi = from_idx > to_idx ? from_idx : to_idx;
    uint32_t span = hi - lo + 1u;

    if (!additive) sel_clear_storage(sel);
    if (!sel_reserve(sel, sel->count + span)) return;
    for (uint32_t i = lo; i <= hi; i++) {
        uint64_t k = key_at ? key_at(i, ud) : (uint64_t)i;
        (void)sel_push_unique(sel, k);
    }
    sel->anchor_index = (int32_t)from_idx;
    sel->focus_index  = (int32_t)to_idx;
    sel->primary_key  = key_at ? key_at(to_idx, ud) : (uint64_t)to_idx;
    sel_sync_signals(sel);
}

void ig_selection_handle_click(ig_selection_t *sel, uint32_t index, uint64_t key,
                               uint32_t total_count, ig_sel_key_fn key_at,
                               void *ud, uint32_t mods) {
    if (!sel) return;
    bool has_cmd   = (mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u;
    bool has_shift = (mods & IG_MOD_SHIFT) != 0u;

    if (sel->mode == IG_SEL_SINGLE || (!has_cmd && !has_shift)) {
        ig_selection_select_one(sel, index, key);
        return;
    }
    if (has_shift && total_count > 0u) {
        uint32_t anchor = (sel->anchor_index >= 0 && (uint32_t)sel->anchor_index < total_count)
                        ? (uint32_t)sel->anchor_index : index;
        sel_select_range(sel, anchor, index, total_count, key_at, ud, has_cmd);
        return;
    }
    if (has_cmd) {
        ig_selection_toggle(sel, index, key);
    }
}

bool ig_selection_handle_key(ig_selection_t *sel, uint32_t key, uint32_t mods,
                             uint32_t total_count, ig_sel_key_fn key_at, void *ud) {
    if (!sel) return false;
    bool has_cmd   = (mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u;
    bool has_alt   = (mods & IG_MOD_ALT) != 0u;
    bool has_shift = (mods & IG_MOD_SHIFT) != 0u;

    if (key == IG_KEY_ESCAPE && !has_cmd && !has_alt) {
        if (sel->count == 0u) return false;
        ig_selection_clear(sel);
        return true;
    }

    /* Guard !has_shift so Ctrl+Shift+A (e.g. Workbench A/B) is never hijacked */
    if (has_cmd && !has_alt && !has_shift && key >= IG_KEY_CHAR) {
        uint32_t ch = key - IG_KEY_CHAR;
        if (ch == 'a' || ch == 'A') {
            if (sel->mode == IG_SEL_MULTI && total_count > 0u) {
                ig_selection_select_all(sel, total_count, key_at, ud);
                return true;
            }
            return false;
        }
    }

    if (total_count == 0u || has_cmd || has_alt) return false;

    int32_t cur = sel->focus_index;
    int32_t nxt = cur;
    if (key == IG_KEY_DOWN)           nxt = (cur < 0) ? 0 : (cur + 1);
    else if (key == IG_KEY_UP)        nxt = (cur < 0) ? (int32_t)(total_count - 1u) : (cur - 1);
    else if (key == IG_KEY_HOME)      nxt = 0;
    else if (key == IG_KEY_END)       nxt = (int32_t)(total_count - 1u);
    else if (key == IG_KEY_PAGE_DOWN) nxt = (cur < 0 ? 0 : cur) + 10;
    else if (key == IG_KEY_PAGE_UP)   nxt = (cur < 0 ? 0 : cur) - 10;
    else return false;

    if (nxt < 0) nxt = 0;
    if ((uint32_t)nxt >= total_count) nxt = (int32_t)(total_count - 1u);

    if (has_shift && sel->mode == IG_SEL_MULTI) {
        uint32_t anchor = (sel->anchor_index >= 0 && (uint32_t)sel->anchor_index < total_count)
                        ? (uint32_t)sel->anchor_index
                        : (uint32_t)(cur >= 0 ? cur : nxt);
        sel_select_range(sel, anchor, (uint32_t)nxt, total_count, key_at, ud, false);
    } else {
        uint64_t nk = key_at ? key_at((uint32_t)nxt, ud) : (uint64_t)nxt;
        ig_selection_select_one(sel, (uint32_t)nxt, nk);
    }
    return true;
}

/* ==================== Keyed Struct-Slice Helper (IG_FOR_SLICE) ==================== */

struct ig_for_slice_rt {
    ig_sig_t          list_sig;
    ig_slice_items_fn items_fn;
    size_t            elem_stride;
    uint32_t          key_offset;
    bool              index_keys;
    ig_slice_key_fn   key_fn;
    ig_slice_mount_fn mount_item;
    void             *ud;
    bool              row_fill_w;
    const void       *cur_items;
    uint32_t          cur_count;
};

static uint32_t slice_for_count(const void *list_ptr, void *ud) {
    (void)list_ptr;
    ig_for_slice_ctx_t *rt = (ig_for_slice_ctx_t *)ud;
    if (!rt || !rt->items_fn) return 0u;
    uint32_t n = 0u;
    rt->cur_items = rt->items_fn(rt->ud, &n);
    rt->cur_count = rt->cur_items ? n : 0u;
    return rt->cur_count;
}

static uint64_t slice_for_key(const void *list_ptr, uint32_t index, void *ud) {
    (void)list_ptr;
    ig_for_slice_ctx_t *rt = (ig_for_slice_ctx_t *)ud;
    if (!rt || !rt->cur_items || index >= rt->cur_count || rt->elem_stride == 0u) {
        return (uint64_t)index;
    }
    const uint8_t *elem = (const uint8_t *)rt->cur_items + (size_t)index * rt->elem_stride;
    if (rt->key_fn) {
        return rt->key_fn(elem, index, rt->ud);
    }
    if (!rt->index_keys &&
        rt->elem_stride >= sizeof(uint64_t) &&
        (size_t)rt->key_offset + sizeof(uint64_t) <= rt->elem_stride) {
        uint64_t k = 0u;
        memcpy(&k, elem + rt->key_offset, sizeof(uint64_t));
        return k;
    }
    return (uint64_t)index;
}

static void slice_for_mount(ig_ctx_t *ctx, ig_node_t row_wrapper, uint64_t key,
                            ig_sig_t index_sig, void *ud) {
    ig_for_slice_ctx_t *rt = (ig_for_slice_ctx_t *)ud;
    if (!ctx || !rt || !rt->mount_item) return;

    if (rt->row_fill_w) {
        ig_layout_in_t rli = *ig_node_get_layout(ctx, row_wrapper);
        rli.width = ig_pct(100.0f);
        ig_node_set_layout(ctx, row_wrapper, &rli);
    }

    ig_node_t saved_last = ctx->build_last;
    ig_builder_push(ctx, row_wrapper);
    rt->mount_item(ctx, key, index_sig, rt, ig_scope_current(ctx), rt->ud);
    ig_builder_pop(ctx);
    ctx->build_last = saved_last;
}

const void *ig_for_slice_get(ig_ctx_t *ctx, const ig_for_slice_ctx_t *slice, ig_sig_t index_sig) {
    if (!ctx || !slice || !slice->items_fn || slice->elem_stride == 0u) return NULL;
    /* Track both list_sig and index_sig so memos/effects recompute on realloc/insert/reorder */
    if (!ig_sig_is_null(slice->list_sig)) {
        (void)ig_sig_get_ptr(ctx, slice->list_sig);
    }
    int32_t raw_idx = ig_sig_get_i32(ctx, index_sig);
    if (raw_idx < 0) return NULL;
    uint32_t count = 0u;
    const void *base = slice->items_fn(slice->ud, &count);
    if (!base || (uint32_t)raw_idx >= count) return NULL;
    return (const uint8_t *)base + (size_t)(uint32_t)raw_idx * slice->elem_stride;
}

ig_node_t ig_for_slice(ig_ctx_t *ctx, ig_node_t parent, const ig_for_slice_t *spec) {
    if (!ctx || !spec) return IG_NODE_NULL;
    ig_for_slice_ctx_t *rt = (ig_for_slice_ctx_t *)ig_scope_alloc(ctx, sizeof(ig_for_slice_ctx_t));
    if (!rt) return IG_NODE_NULL;

    ig_flex_dir_t dir = spec->dir ? spec->dir : IG_DIR_COL;
    rt->list_sig    = spec->list_sig;
    rt->items_fn    = spec->items_fn;
    rt->elem_stride = spec->elem_stride;
    rt->key_offset  = spec->key_offset;
    rt->index_keys  = spec->index_keys;
    rt->key_fn      = spec->key_fn;
    rt->mount_item  = spec->mount_item;
    rt->ud          = spec->ud;
    rt->row_fill_w  = (dir == IG_DIR_COL || dir == IG_DIR_COL_REV);

    ig_node_t host = ig_for(ctx, parent, spec->list_sig,
                            slice_for_count, slice_for_key, slice_for_mount, rt);
    if (!ig_node_is_null(host)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, host);
        li.dir   = dir;
        li.wrap  = spec->wrap;
        li.pad   = spec->pad;
        li.gap_x = spec->gap;
        li.gap_y = spec->gap;
        if (rt->row_fill_w) li.width = ig_pct(100.0f);
        ig_node_set_layout(ctx, host, &li);
        ctx->build_last = host;
    }
    return host;
}
