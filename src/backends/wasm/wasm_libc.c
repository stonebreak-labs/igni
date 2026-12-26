#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Freestanding minimal libc + math for Igni wasm32 (-nostdlib).
 * Zero Emscripten overhead; 16-byte-aligned segregated boundary-tag allocator
 * with splitting, O(1) bidirectional coalescing, in-place realloc, and
 * seamless wasm_memory_grow fallback within --max-memory.
 */

#ifndef WASM_HEAP_SIZE
#define WASM_HEAP_SIZE (8u * 1024u * 1024u)
#endif

#define WASM_BLK_USED       1u
#define WASM_BLK_PREV_FREE  2u
#define WASM_BLK_LAST       4u
#define WASM_BLK_SIZE_MASK (~15u)
#define WASM_BLK_HDR_SIZE   16u
#define WASM_FREE_BUCKETS   12u

typedef struct {
    uint32_t size_flags;
    uint32_t _pad[3];
} wasm_blk_t;

typedef struct wasm_free_links {
    struct wasm_free_links *prev;
    struct wasm_free_links *next;
} wasm_free_links_t;

_Static_assert(sizeof(wasm_blk_t) == WASM_BLK_HDR_SIZE, "wasm_blk_t must be 16 bytes");

#define WASM_MIN_BLK_SIZE \
    ((uint32_t)((WASM_BLK_HDR_SIZE + sizeof(wasm_free_links_t) + sizeof(uint32_t) + 15u) & ~(size_t)15u))

static uint8_t            g_wasm_heap[WASM_HEAP_SIZE] __attribute__((aligned(16)));
static bool               g_wasm_heap_inited = false;
static wasm_free_links_t *g_wasm_buckets[WASM_FREE_BUCKETS];
static uint32_t           g_wasm_bucket_mask = 0u;
static size_t             g_wasm_heap_used = 0u;
static size_t             g_wasm_heap_high = 0u;
static size_t             g_wasm_heap_cap  = 0u;
static uint32_t           g_wasm_heap_oom  = 0u;
static wasm_blk_t        *g_wasm_tail_blk  = NULL;
static uint8_t           *g_wasm_last_seg_end = NULL;

static inline void wasm_track_tail(wasm_blk_t *blk, uint32_t sz) {
    if (g_wasm_last_seg_end && ((uint8_t *)blk + sz) == g_wasm_last_seg_end) {
        g_wasm_tail_blk = blk;
    }
}

static inline wasm_free_links_t *wasm_blk_links(wasm_blk_t *blk) {
    return (wasm_free_links_t *)((uint8_t *)blk + WASM_BLK_HDR_SIZE);
}

static inline wasm_blk_t *wasm_links_blk(wasm_free_links_t *ln) {
    return (wasm_blk_t *)((uint8_t *)ln - WASM_BLK_HDR_SIZE);
}

static inline void wasm_blk_write_footer(wasm_blk_t *blk, uint32_t sz) {
    *(uint32_t *)((uint8_t *)blk + sz - sizeof(uint32_t)) = sz;
}

static inline uint32_t wasm_blk_prev_size(const wasm_blk_t *blk) {
    return ((const uint32_t *)blk)[-1];
}

static uint32_t wasm_bucket_for(uint32_t sz) {
    uint32_t b = 0u;
    uint32_t cap = 32u;
    while (b + 1u < WASM_FREE_BUCKETS && sz > cap) {
        cap <<= 1;
        b++;
    }
    return b;
}

static void wasm_fl_insert(wasm_blk_t *blk) {
    uint32_t sz = blk->size_flags & WASM_BLK_SIZE_MASK;
    uint32_t b = wasm_bucket_for(sz);
    wasm_free_links_t *ln = wasm_blk_links(blk);
    wasm_free_links_t *head = g_wasm_buckets[b];
    ln->prev = NULL;
    ln->next = head;
    if (head) head->prev = ln;
    g_wasm_buckets[b] = ln;
    g_wasm_bucket_mask |= (1u << b);
}

static void wasm_fl_remove(wasm_blk_t *blk) {
    uint32_t sz = blk->size_flags & WASM_BLK_SIZE_MASK;
    uint32_t b = wasm_bucket_for(sz);
    wasm_free_links_t *ln = wasm_blk_links(blk);
    if (ln->prev) ln->prev->next = ln->next;
    else          g_wasm_buckets[b] = ln->next;
    if (ln->next) ln->next->prev = ln->prev;
    ln->prev = NULL;
    ln->next = NULL;
    if (!g_wasm_buckets[b]) {
        g_wasm_bucket_mask &= ~(1u << b);
    }
}

static void wasm_heap_add_segment(uint8_t *base, uint32_t seg_size) {
    uintptr_t addr = (uintptr_t)base;
    uintptr_t aligned = (addr + 15u) & ~(uintptr_t)15u;
    uint32_t shift = (uint32_t)(aligned - addr);
    if (seg_size <= shift) return;
    uint32_t usable = (seg_size - shift) & WASM_BLK_SIZE_MASK;
    if (usable < WASM_MIN_BLK_SIZE) return;

    /* Coalesce contiguous segments (e.g. consecutive wasm_memory_grow calls) seamlessly. */
    if (g_wasm_tail_blk != NULL && (uint8_t *)aligned == g_wasm_last_seg_end) {
        uint32_t tail_sz = g_wasm_tail_blk->size_flags & WASM_BLK_SIZE_MASK;
        if (!(g_wasm_tail_blk->size_flags & WASM_BLK_USED) &&
            tail_sz <= 0x7FFFFFF0u - usable) {
            wasm_fl_remove(g_wasm_tail_blk);
            uint32_t merged_sz = tail_sz + usable;
            g_wasm_tail_blk->size_flags = merged_sz | WASM_BLK_LAST;
            wasm_blk_write_footer(g_wasm_tail_blk, merged_sz);
            wasm_fl_insert(g_wasm_tail_blk);
            g_wasm_last_seg_end += usable;
            g_wasm_heap_cap += usable;
            return;
        }
        /* Tail block is currently allocated: clear its LAST flag so freeing it coalesces forward. */
        g_wasm_tail_blk->size_flags &= ~WASM_BLK_LAST;
    }

    wasm_blk_t *blk = (wasm_blk_t *)aligned;
    blk->size_flags = usable | WASM_BLK_LAST;
    wasm_blk_write_footer(blk, usable);
    wasm_fl_insert(blk);
    g_wasm_tail_blk = blk;
    g_wasm_last_seg_end = (uint8_t *)blk + usable;
    g_wasm_heap_cap += usable;
}

static void wasm_heap_ensure_init(void) {
    if (g_wasm_heap_inited) return;
    g_wasm_heap_inited = true;
    wasm_heap_add_segment(g_wasm_heap, WASM_HEAP_SIZE);
}

static wasm_blk_t *wasm_fl_find_fit(uint32_t need) {
    uint32_t b = wasm_bucket_for(need);
    /* Scan target bucket for best fit (capped for small buckets, full scan for top bucket). */
    wasm_free_links_t *best_ln = NULL;
    uint32_t best_sz = 0xFFFFFFFFu;
    uint32_t limit = (b + 1u == WASM_FREE_BUCKETS) ? 0xFFFFFFFFu : 24u;
    uint32_t steps = 0u;
    for (wasm_free_links_t *cur = g_wasm_buckets[b]; cur && steps < limit; cur = cur->next, steps++) {
        uint32_t sz = wasm_links_blk(cur)->size_flags & WASM_BLK_SIZE_MASK;
        if (sz >= need && sz < best_sz) {
            best_sz = sz;
            best_ln = cur;
            if (sz == need) break;
        }
    }
    if (best_ln) return wasm_links_blk(best_ln);

    /* Any non-empty strictly larger bucket has blocks guaranteed >= need (except top bucket if b == top). */
    uint32_t higher_mask = g_wasm_bucket_mask & ~((1u << (b + 1u)) - 1u);
    if (higher_mask != 0u) {
        uint32_t hb = b + 1u;
        while (hb < WASM_FREE_BUCKETS && !(higher_mask & (1u << hb))) hb++;
        if (hb < WASM_FREE_BUCKETS && g_wasm_buckets[hb]) {
            /* Pick best of first 8 candidates in higher bucket to keep splitting tight. */
            wasm_free_links_t *hbest = g_wasm_buckets[hb];
            uint32_t hbest_sz = wasm_links_blk(hbest)->size_flags & WASM_BLK_SIZE_MASK;
            uint32_t hs = 0u;
            for (wasm_free_links_t *cur = hbest->next; cur && hs < 8u; cur = cur->next, hs++) {
                uint32_t sz = wasm_links_blk(cur)->size_flags & WASM_BLK_SIZE_MASK;
                if (sz >= need && sz < hbest_sz) {
                    hbest_sz = sz;
                    hbest = cur;
                }
            }
            return wasm_links_blk(hbest);
        }
    }
    return NULL;
}

#ifdef __wasm__
static bool wasm_heap_grow(uint32_t min_bytes) {
    uint32_t grow_bytes = min_bytes + 65536u;
    if (grow_bytes < (1024u * 1024u)) grow_bytes = 1024u * 1024u;
    uint32_t pages = (grow_bytes + 65535u) >> 16;
    size_t old_pages = __builtin_wasm_memory_grow(0, pages);
    if (old_pages == (size_t)-1) return false;
    uint8_t *seg = (uint8_t *)(old_pages << 16);
    wasm_heap_add_segment(seg, pages << 16);
    return true;
}
#endif

size_t ig_wasm_heap_used_bytes(void) {
    wasm_heap_ensure_init();
    return g_wasm_heap_used;
}

size_t ig_wasm_heap_high_water_bytes(void) {
    wasm_heap_ensure_init();
    return g_wasm_heap_high;
}

size_t ig_wasm_heap_cap_bytes(void) {
    wasm_heap_ensure_init();
    return g_wasm_heap_cap;
}

uint32_t ig_wasm_heap_oom_count_raw(void) {
    return g_wasm_heap_oom;
}

#ifdef IG_WASM_ALLOC_UNIT_TEST
#define WASM_MALLOC  ig_wasm_test_malloc
#define WASM_CALLOC  ig_wasm_test_calloc
#define WASM_FREE    ig_wasm_test_free
#define WASM_REALLOC ig_wasm_test_realloc
#else
#define WASM_MALLOC  malloc
#define WASM_CALLOC  calloc
#define WASM_FREE    free
#define WASM_REALLOC realloc
#endif

void *WASM_MALLOC(size_t n) {
    wasm_heap_ensure_init();
    if (n > (size_t)0x30000000u) {
        g_wasm_heap_oom++;
        return NULL;
    }
    uint32_t need = (uint32_t)((n + WASM_BLK_HDR_SIZE + 15u) & ~(size_t)15u);
    if (need < WASM_MIN_BLK_SIZE) need = WASM_MIN_BLK_SIZE;

    wasm_blk_t *blk = wasm_fl_find_fit(need);
#ifdef __wasm__
    if (!blk && wasm_heap_grow(need)) {
        blk = wasm_fl_find_fit(need);
    }
#endif
    if (!blk) {
        g_wasm_heap_oom++;
        return NULL;
    }

    wasm_fl_remove(blk);
    uint32_t blk_sz = blk->size_flags & WASM_BLK_SIZE_MASK;
    uint32_t is_last = blk->size_flags & WASM_BLK_LAST;

    if (blk_sz - need >= WASM_MIN_BLK_SIZE) {
        uint32_t rem_sz = blk_sz - need;
        wasm_blk_t *rem = (wasm_blk_t *)((uint8_t *)blk + need);
        rem->size_flags = rem_sz | is_last;
        wasm_blk_write_footer(rem, rem_sz);
        if (!is_last) {
            wasm_blk_t *after = (wasm_blk_t *)((uint8_t *)rem + rem_sz);
            after->size_flags |= WASM_BLK_PREV_FREE;
        }
        wasm_fl_insert(rem);
        if (is_last) wasm_track_tail(rem, rem_sz);
        blk->size_flags = need | WASM_BLK_USED;
        blk_sz = need;
    } else {
        blk->size_flags = blk_sz | WASM_BLK_USED | is_last;
        if (!is_last) {
            wasm_blk_t *after = (wasm_blk_t *)((uint8_t *)blk + blk_sz);
            after->size_flags &= ~WASM_BLK_PREV_FREE;
        }
    }

    g_wasm_heap_used += blk_sz;
    if (g_wasm_heap_used > g_wasm_heap_high) g_wasm_heap_high = g_wasm_heap_used;
    return (void *)((uint8_t *)blk + WASM_BLK_HDR_SIZE);
}

void *WASM_CALLOC(size_t nmemb, size_t size) {
    if (nmemb != 0u && size > ((size_t)0x30000000u / nmemb)) {
        g_wasm_heap_oom++;
        return NULL;
    }
    size_t tot = nmemb * size;
    void *p = WASM_MALLOC(tot);
    if (p) memset(p, 0, tot);
    return p;
}

void WASM_FREE(void *ptr) {
    if (!ptr) return;
    wasm_blk_t *blk = (wasm_blk_t *)((uint8_t *)ptr - WASM_BLK_HDR_SIZE);
    if (!(blk->size_flags & WASM_BLK_USED)) return; /* guard double-free */

    uint32_t sz        = blk->size_flags & WASM_BLK_SIZE_MASK;
    uint32_t is_last   = blk->size_flags & WASM_BLK_LAST;
    uint32_t prev_free = blk->size_flags & WASM_BLK_PREV_FREE;
    g_wasm_heap_used -= sz;

    if (!is_last) {
        wasm_blk_t *next = (wasm_blk_t *)((uint8_t *)blk + sz);
        if (!(next->size_flags & WASM_BLK_USED)) {
            wasm_fl_remove(next);
            sz += (next->size_flags & WASM_BLK_SIZE_MASK);
            is_last = next->size_flags & WASM_BLK_LAST;
        }
    }

    if (prev_free) {
        uint32_t prev_sz = wasm_blk_prev_size(blk);
        wasm_blk_t *prev = (wasm_blk_t *)((uint8_t *)blk - prev_sz);
        wasm_fl_remove(prev);
        blk = prev;
        sz += prev_sz;
    }

    blk->size_flags = sz | is_last;
    wasm_blk_write_footer(blk, sz);
    if (!is_last) {
        wasm_blk_t *after = (wasm_blk_t *)((uint8_t *)blk + sz);
        after->size_flags |= WASM_BLK_PREV_FREE;
    } else {
        wasm_track_tail(blk, sz);
    }
    wasm_fl_insert(blk);
}

void *WASM_REALLOC(void *ptr, size_t n) {
    if (!ptr) return WASM_MALLOC(n);
    if (n == 0u) { WASM_FREE(ptr); return NULL; }
    if (n > (size_t)0x30000000u) {
        g_wasm_heap_oom++;
        return NULL;
    }

    wasm_blk_t *blk = (wasm_blk_t *)((uint8_t *)ptr - WASM_BLK_HDR_SIZE);
    uint32_t cur_sz    = blk->size_flags & WASM_BLK_SIZE_MASK;
    uint32_t is_last   = blk->size_flags & WASM_BLK_LAST;
    uint32_t prev_free = blk->size_flags & WASM_BLK_PREV_FREE;
    uint32_t need      = (uint32_t)((n + WASM_BLK_HDR_SIZE + 15u) & ~(size_t)15u);
    if (need < WASM_MIN_BLK_SIZE) need = WASM_MIN_BLK_SIZE;

    /* Shrink / fit in place, splitting off excess tail if >= WASM_MIN_BLK_SIZE */
    if (cur_sz >= need) {
        if (cur_sz - need >= WASM_MIN_BLK_SIZE) {
            uint32_t rem_sz = cur_sz - need;
            uint32_t rem_last = is_last;
            wasm_blk_t *rem = (wasm_blk_t *)((uint8_t *)blk + need);
            if (!rem_last) {
                wasm_blk_t *next = (wasm_blk_t *)((uint8_t *)blk + cur_sz);
                if (!(next->size_flags & WASM_BLK_USED)) {
                    wasm_fl_remove(next);
                    rem_sz += (next->size_flags & WASM_BLK_SIZE_MASK);
                    rem_last = next->size_flags & WASM_BLK_LAST;
                }
            }
            blk->size_flags = need | WASM_BLK_USED | prev_free;
            rem->size_flags = rem_sz | rem_last;
            wasm_blk_write_footer(rem, rem_sz);
            if (!rem_last) {
                wasm_blk_t *after = (wasm_blk_t *)((uint8_t *)rem + rem_sz);
                after->size_flags |= WASM_BLK_PREV_FREE;
            } else {
                wasm_track_tail(rem, rem_sz);
            }
            wasm_fl_insert(rem);
            g_wasm_heap_used -= (cur_sz - need);
        }
        return ptr;
    }

    /* Expand in place into adjacent free next block if large enough */
    if (!is_last) {
        wasm_blk_t *next = (wasm_blk_t *)((uint8_t *)blk + cur_sz);
        if (!(next->size_flags & WASM_BLK_USED)) {
            uint32_t next_sz = next->size_flags & WASM_BLK_SIZE_MASK;
            uint32_t comb_sz = cur_sz + next_sz;
            if (comb_sz >= need) {
                wasm_fl_remove(next);
                uint32_t next_last = next->size_flags & WASM_BLK_LAST;
                if (comb_sz - need >= WASM_MIN_BLK_SIZE) {
                    uint32_t rem_sz = comb_sz - need;
                    wasm_blk_t *rem = (wasm_blk_t *)((uint8_t *)blk + need);
                    rem->size_flags = rem_sz | next_last;
                    wasm_blk_write_footer(rem, rem_sz);
                    if (!next_last) {
                        wasm_blk_t *after = (wasm_blk_t *)((uint8_t *)rem + rem_sz);
                        after->size_flags |= WASM_BLK_PREV_FREE;
                    } else {
                        wasm_track_tail(rem, rem_sz);
                    }
                    wasm_fl_insert(rem);
                    blk->size_flags = need | WASM_BLK_USED | prev_free;
                    g_wasm_heap_used += (need - cur_sz);
                } else {
                    blk->size_flags = comb_sz | WASM_BLK_USED | prev_free | next_last;
                    if (!next_last) {
                        wasm_blk_t *after = (wasm_blk_t *)((uint8_t *)blk + comb_sz);
                        after->size_flags &= ~WASM_BLK_PREV_FREE;
                    } else {
                        wasm_track_tail(blk, comb_sz);
                    }
                    g_wasm_heap_used += next_sz;
                }
                if (g_wasm_heap_used > g_wasm_heap_high) g_wasm_heap_high = g_wasm_heap_used;
                return ptr;
            }
        }
    }

    /* Fallback: allocate fresh block, copy old payload, free old block */
    void *p = WASM_MALLOC(n);
    if (p) {
        size_t old_payload = (size_t)(cur_sz - WASM_BLK_HDR_SIZE);
        memcpy(p, ptr, old_payload < n ? old_payload : n);
        WASM_FREE(ptr);
    }
    return p;
}

static void wasm_swap_bytes(uint8_t *a, uint8_t *b, size_t size) {
    uint8_t buf[64];
    while (size > 0u) {
        size_t chunk = size < sizeof(buf) ? size : sizeof(buf);
        memcpy(buf, a, chunk);
        memcpy(a, b, chunk);
        memcpy(b, buf, chunk);
        a += chunk;
        b += chunk;
        size -= chunk;
    }
}

static void wasm_sift_down(uint8_t *arr, size_t start, size_t end, size_t size,
                           int (*cmp)(const void *, const void *)) {
    size_t root = start;
    for (;;) {
        size_t child = root * 2u + 1u;
        if (child > end) break;
        size_t swap_idx = root;
        if (cmp(arr + swap_idx * size, arr + child * size) < 0) swap_idx = child;
        if (child + 1u <= end && cmp(arr + swap_idx * size, arr + (child + 1u) * size) < 0) {
            swap_idx = child + 1u;
        }
        if (swap_idx == root) break;
        wasm_swap_bytes(arr + root * size, arr + swap_idx * size, size);
        root = swap_idx;
    }
}

static void wasm_qsort_impl(void *base, size_t nmemb, size_t size,
                            int (*cmp)(const void *, const void *)) {
    if (!base || !cmp || nmemb < 2u || size == 0u) return;
    uint8_t *arr = (uint8_t *)base;
    /* In-place O(N log N) heapsort supporting arbitrary element sizes with O(1) stack. */
    size_t start = nmemb / 2u;
    while (start > 0u) {
        start--;
        wasm_sift_down(arr, start, nmemb - 1u, size, cmp);
    }
    size_t end = nmemb - 1u;
    while (end > 0u) {
        wasm_swap_bytes(arr, arr + end * size, size);
        end--;
        wasm_sift_down(arr, 0u, end, size, cmp);
    }
}

static float wasm_fmodf_impl(float x, float y) {
    if (__builtin_isnan(x) || __builtin_isnan(y) || __builtin_isinf(x) || y == 0.0f) {
        return __builtin_nanf("");
    }
    if (__builtin_isinf(y)) return x;
    float q = __builtin_truncf(x / y);
    if (!__builtin_isfinite(q)) return x;
    return x - y * q;
}

static void emit_ch(char *buf, size_t cap, size_t *pos, char c) {
    if (buf && cap > 0u && *pos + 1u < cap) buf[*pos] = c;
    (*pos)++;
}

static void emit_str_n(char *buf, size_t cap, size_t *pos, const char *s,
                       int width, int prec, bool zero_pad, bool left_align) {
    if (!s) s = "(null)";
    size_t sl = strlen(s);
    if (prec >= 0 && (size_t)prec < sl) sl = (size_t)prec;
    int pad = width - (int)sl;
    if (!left_align) {
        while (pad-- > 0) emit_ch(buf, cap, pos, zero_pad ? '0' : ' ');
    }
    for (size_t i = 0; i < sl; i++) emit_ch(buf, cap, pos, s[i]);
    if (left_align) {
        while (pad-- > 0) emit_ch(buf, cap, pos, ' ');
    }
}

static void emit_uint(char *buf, size_t cap, size_t *pos, unsigned long long v, int base,
                      bool upper, int width, bool zero_pad, bool neg) {
    char tmp[32];
    int n = 0;
    const char *digs = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (v == 0u) tmp[n++] = '0';
    else { while (v > 0u && n < 31) { tmp[n++] = digs[v % (unsigned)base]; v /= (unsigned)base; } }
    int total = n + (neg ? 1 : 0);
    if (neg && zero_pad) emit_ch(buf, cap, pos, '-');
    while (total < width) { emit_ch(buf, cap, pos, zero_pad ? '0' : ' '); total++; }
    if (neg && !zero_pad) emit_ch(buf, cap, pos, '-');
    while (n > 0) emit_ch(buf, cap, pos, tmp[--n]);
}

static void emit_double(char *buf, size_t cap, size_t *pos, double v, int width, int prec, bool zero_pad) {
    if (__builtin_isnan(v)) {
        emit_str_n(buf, cap, pos, "nan", width, -1, false, false);
        return;
    }
    if (__builtin_isinf(v)) {
        emit_str_n(buf, cap, pos, v < 0.0 ? "-inf" : "inf", width, -1, false, false);
        return;
    }
    if (prec < 0) prec = 2;
    if (prec > 6) prec = 6;
    bool neg = false;
    if (v < 0.0) { neg = true; v = -v; }

    /* Guard against unsigned long long truncation overflow (WASM i64.trunc trap!) */
    if (v >= 1.0e12) {
        int exp10 = 0;
        double m = v;
        while (m >= 10.0 && exp10 < 309) { m *= 0.1; exp10++; }
        double mult = 1.0;
        for (int i = 0; i < prec; i++) mult *= 10.0;
        unsigned long long scaled = (unsigned long long)(m * mult + 0.5);
        unsigned long long imult = (unsigned long long)mult;
        unsigned long long ipart = scaled / imult;
        unsigned long long fpart = scaled % imult;
        if (ipart >= 10ull) { ipart = 1ull; fpart = 0ull; exp10++; }
        char num[64];
        size_t np = 0u;
        emit_uint(num, sizeof(num), &np, ipart, 10, false, 0, false, neg);
        if (prec > 0) {
            emit_ch(num, sizeof(num), &np, '.');
            emit_uint(num, sizeof(num), &np, fpart, 10, false, prec, true, false);
        }
        emit_ch(num, sizeof(num), &np, 'e');
        emit_ch(num, sizeof(num), &np, '+');
        emit_uint(num, sizeof(num), &np, (unsigned long long)exp10, 10, false, 2, true, false);
        if (np >= sizeof(num)) np = sizeof(num) - 1u;
        num[np] = '\0';
        emit_str_n(buf, cap, pos, num, width, -1, zero_pad, false);
        return;
    }

    double mult = 1.0;
    for (int i = 0; i < prec; i++) mult *= 10.0;
    unsigned long long imult = (unsigned long long)mult;
    unsigned long long scaled = (unsigned long long)(v * mult + 0.5);
    unsigned long long ipart = scaled / imult;
    unsigned long long fpart = scaled % imult;

    char num[64];
    size_t np = 0u;
    emit_uint(num, sizeof(num), &np, ipart, 10, false, 0, false, neg);
    if (prec > 0) {
        emit_ch(num, sizeof(num), &np, '.');
        emit_uint(num, sizeof(num), &np, fpart, 10, false, prec, true, false);
    }
    if (np >= sizeof(num)) np = sizeof(num) - 1u;
    num[np] = '\0';
    emit_str_n(buf, cap, pos, num, width, -1, zero_pad, false);
}

static int wasm_vsnprintf_impl(char *buf, size_t cap, const char *fmt, va_list ap) {
    size_t pos = 0u;
    for (const char *p = fmt; p && *p; p++) {
        if (*p != '%') { emit_ch(buf, cap, &pos, *p); continue; }
        p++;
        if (!*p) break; /* guard trailing '%' without reading past NUL */
        if (*p == '%') { emit_ch(buf, cap, &pos, '%'); continue; }
        bool zero_pad = false;
        bool left_align = false;
        while (*p == '-' || *p == '0' || *p == '+' || *p == ' ') {
            if (*p == '-') left_align = true;
            else if (*p == '0') zero_pad = true;
            p++;
        }
        if (left_align) zero_pad = false;
        int width = 0;
        while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
        int prec = -1;
        if (*p == '.') {
            p++;
            prec = 0;
            if (*p == '*') { prec = va_arg(ap, int); p++; }
            else { while (*p >= '0' && *p <= '9') { prec = prec * 10 + (*p - '0'); p++; } }
        }
        int is_long = 0;
        if (*p == 'z') { p++; }
        while (*p == 'l') { is_long++; p++; }
        if (!*p) break; /* guard truncated format specifier at end of string */
        switch (*p) {
            case 's': {
                const char *s = va_arg(ap, const char *);
                emit_str_n(buf, cap, &pos, s, width, prec, false, left_align);
                break;
            }
            case 'c': {
                char ch = (char)va_arg(ap, int);
                emit_ch(buf, cap, &pos, ch);
                break;
            }
            case 'd': case 'i': {
                long long v = (is_long >= 2) ? va_arg(ap, long long)
                            : (is_long == 1) ? (long long)va_arg(ap, long)
                            : (long long)va_arg(ap, int);
                bool neg = v < 0;
                /* Avoid signed overflow UB on LLONG_MIN via unsigned negation */
                unsigned long long uv = neg ? (0ull - (unsigned long long)v) : (unsigned long long)v;
                emit_uint(buf, cap, &pos, uv, 10, false, width, zero_pad, neg);
                break;
            }
            case 'u': case 'x': case 'X': {
                unsigned long long uv = (is_long >= 2) ? va_arg(ap, unsigned long long)
                                      : (is_long == 1) ? (unsigned long long)va_arg(ap, unsigned long)
                                      : (unsigned long long)va_arg(ap, unsigned int);
                int base = (*p == 'u') ? 10 : 16;
                emit_uint(buf, cap, &pos, uv, base, *p == 'X', width, zero_pad, false);
                break;
            }
            case 'f': case 'g': {
                double d = va_arg(ap, double);
                emit_double(buf, cap, &pos, d, width, prec, zero_pad);
                break;
            }
            default:
                emit_ch(buf, cap, &pos, *p);
                break;
        }
    }
    if (buf && cap > 0u) buf[pos < cap ? pos : cap - 1u] = '\0';
    return (int)pos;
}

#ifdef IG_WASM_ALLOC_UNIT_TEST
void ig_wasm_test_add_segment(uint8_t *base, uint32_t seg_size) {
    wasm_heap_ensure_init();
    wasm_heap_add_segment(base, seg_size);
}
void ig_wasm_test_qsort(void *base, size_t nmemb, size_t size,
                         int (*cmp)(const void *, const void *)) {
    wasm_qsort_impl(base, nmemb, size, cmp);
}
float ig_wasm_test_fmodf(float x, float y) {
    return wasm_fmodf_impl(x, y);
}
int ig_wasm_test_snprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = wasm_vsnprintf_impl(buf, cap, fmt, ap);
    va_end(ap);
    return n;
}
#endif

#ifndef IG_WASM_ALLOC_UNIT_TEST

int abs(int x) { return x < 0 ? -x : x; }

char *getenv(const char *name) { (void)name; return NULL; }

void *memcpy(void *dst, const void *src, size_t n) {
#if defined(__wasm_bulk_memory__)
    return __builtin_memcpy(dst, src, n);
#else
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
#endif
}

void *memmove(void *dst, const void *src, size_t n) {
#if defined(__wasm_bulk_memory__)
    return __builtin_memmove(dst, src, n);
#else
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        for (size_t i = 0; i < n; i++) d[i] = s[i];
    } else if (d > s) {
        for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
    }
    return dst;
#endif
}

void *memset(void *dst, int c, size_t n) {
#if defined(__wasm_bulk_memory__)
    return __builtin_memset(dst, c, n);
#else
    uint8_t *d = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) d[i] = (uint8_t)c;
    return dst;
#endif
}

void *memchr(const void *s, int c, size_t n) {
    const uint8_t *p = (const uint8_t *)s;
    for (size_t i = 0; i < n; i++) {
        if (p[i] == (uint8_t)c) return (void *)(p + i);
    }
    return NULL;
}

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    }
    return 0;
}

size_t strlen(const char *s) {
    if (!s) return 0u;
    size_t n = 0u;
    while (s[n]) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i] || !a[i]) return (int)(unsigned char)a[i] - (int)(unsigned char)b[i];
    }
    return 0;
}

char *strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return c == 0 ? (char *)s : NULL;
}

char *strstr(const char *hay, const char *needle) {
    if (!*needle) return (char *)hay;
    size_t nl = strlen(needle);
    for (; *hay; hay++) {
        if (*hay == *needle && strncmp(hay, needle, nl) == 0) return (char *)hay;
    }
    return NULL;
}

int atoi(const char *s) {
    if (!s) return 0;
    while (isspace((unsigned char)*s)) s++;
    int sign = 1;
    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') s++;
    int v = 0;
    while (isdigit((unsigned char)*s)) { v = v * 10 + (*s - '0'); s++; }
    return v * sign;
}

unsigned long strtoul(const char *s, char **endptr, int base) {
    const char *p = s;
    while (isspace((unsigned char)*p)) p++;
    if (base == 16 && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    if (base == 0) {
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
        else base = 10;
    }
    unsigned long v = 0;
    const char *start = p;
    while (*p) {
        int d = -1;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'f') d = 10 + (*p - 'a');
        else if (*p >= 'A' && *p <= 'F') d = 10 + (*p - 'A');
        if (d < 0 || d >= base) break;
        v = v * (unsigned long)base + (unsigned long)d;
        p++;
    }
    if (endptr) *endptr = (char *)(p == start ? s : p);
    return v;
}

void qsort(void *base, size_t nmemb, size_t size, int (*cmp)(const void *, const void *)) {
    wasm_qsort_impl(base, nmemb, size, cmp);
}

/* ==================== Math Functions (Imported from JS Math / Inline) ==================== */

extern float  ig_wasm_sinf(float x);
extern float  ig_wasm_cosf(float x);
extern float  ig_wasm_atan2f(float y, float x);
extern float  ig_wasm_expf(float x);
extern float  ig_wasm_powf(float x, float y);

float roundf(float x) {
    if (__builtin_isnan(x) || __builtin_isinf(x)) return x;
    return x >= 0.0f ? __builtin_floorf(x + 0.5f) : __builtin_ceilf(x - 0.5f);
}
float fmodf(float x, float y) { return wasm_fmodf_impl(x, y); }
float sinf(float x) { return ig_wasm_sinf(x); }
float cosf(float x) { return ig_wasm_cosf(x); }
float atan2f(float y, float x) { return ig_wasm_atan2f(y, x); }
float expf(float x) { return ig_wasm_expf(x); }
float powf(float x, float y) { return ig_wasm_powf(x, y); }
double floor(double x) { return __builtin_floor(x); }
double fabs(double x) { return __builtin_fabs(x); }

/* ==================== Compact vsnprintf / snprintf / FILE Buffer ==================== */

struct ig_wasm_file {
    char  *buf;
    size_t cap;
    size_t len;
};

static struct ig_wasm_file g_stdout_file = { NULL, 0, 0 };
static struct ig_wasm_file g_stderr_file = { NULL, 0, 0 };
FILE *stdout = &g_stdout_file;
FILE *stderr = &g_stderr_file;

void ig_wasm_file_bind(FILE *fp, char *buf, size_t cap) {
    if (!fp) return;
    fp->buf = buf;
    fp->cap = cap;
    fp->len = 0u;
    if (buf && cap > 0u) buf[0] = '\0';
}

size_t ig_wasm_file_len(const FILE *fp) {
    return fp ? fp->len : 0u;
}

int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    return wasm_vsnprintf_impl(buf, cap, fmt, ap);
}

int snprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
    return n;
}

int fputs(const char *s, FILE *fp) {
    if (!fp || !fp->buf || !s) return 0;
    while (*s && fp->len + 1u < fp->cap) fp->buf[fp->len++] = *s++;
    if (fp->cap > 0u) fp->buf[fp->len] = '\0';
    return 0;
}

int fputc(int c, FILE *fp) {
    if (!fp || !fp->buf) return c;
    if (fp->len + 1u < fp->cap) {
        fp->buf[fp->len++] = (char)c;
        fp->buf[fp->len] = '\0';
    }
    return c;
}

int fprintf(FILE *fp, const char *fmt, ...) {
    if (!fp || !fp->buf || fp->len + 1u >= fp->cap) return 0;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(fp->buf + fp->len, fp->cap - fp->len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        fp->len += (size_t)n;
        if (fp->len >= fp->cap) fp->len = fp->cap - 1u;
    }
    return n;
}

int sscanf(const char *str, const char *fmt, ...) {
    (void)str; (void)fmt;
    return 0;
}

#endif /* !IG_WASM_ALLOC_UNIT_TEST */
