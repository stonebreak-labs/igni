/*
 * tests/test_wasm_alloc.c — Pure-C11 Stress & Correctness Test for WASM Boundary-Tag Allocator
 *
 * Directly tests src/backends/wasm/wasm_libc.c splitting, O(1) bidirectional coalescing,
 * in-place realloc shrink/expand, 16-byte alignment, zero fragmentation runaway across
 * 15,000 mixed-size churn cycles, and full contiguous reclamation.
 */
#define IUI_WASM_ALLOC_UNIT_TEST 1
#include "../src/backends/wasm/wasm_libc.c"

#include <limits.h>
#include <math.h>
#include <stdio.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

static uint32_t g_rng = 0x9e3779b9u;
static uint32_t xorshift32(void) {
    uint32_t x = g_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_rng = x;
    return x;
}

static void fill_pattern(uint8_t *p, size_t n, uint8_t tag) {
    for (size_t i = 0u; i < n; i++) p[i] = (uint8_t)(tag ^ (uint8_t)(i * 31u + 7u));
}

static bool check_pattern(const uint8_t *p, size_t n, uint8_t tag) {
    for (size_t i = 0u; i < n; i++) {
        if (p[i] != (uint8_t)(tag ^ (uint8_t)(i * 31u + 7u))) return false;
    }
    return true;
}

int qsort_big_rec_cmp(const void *a, const void *b) {
    int32_t ka = *(const int32_t *)a;
    int32_t kb = *(const int32_t *)b;
    return (ka > kb) - (ka < kb);
}

int main(void) {
    /* 1. Alignment & basic alloc/free across edge sizes */
    const size_t edge_sizes[] = { 0u, 1u, 3u, 7u, 15u, 16u, 17u, 24u, 31u, 32u, 48u, 64u, 127u, 128u, 4096u, 65536u, 524288u };
    void *ptrs[sizeof(edge_sizes) / sizeof(edge_sizes[0])];
    bool all_aligned = true;
    for (size_t i = 0u; i < sizeof(edge_sizes) / sizeof(edge_sizes[0]); i++) {
        ptrs[i] = iui_wasm_test_malloc(edge_sizes[i]);
        if (!ptrs[i] || (((uintptr_t)ptrs[i]) & 15u) != 0u) all_aligned = false;
        if (ptrs[i] && edge_sizes[i] > 0u) fill_pattern((uint8_t *)ptrs[i], edge_sizes[i], (uint8_t)(i + 1u));
    }
    CHECK(all_aligned, "all edge-size allocations non-NULL and 16-byte aligned");
    bool all_intact = true;
    for (size_t i = 0u; i < sizeof(edge_sizes) / sizeof(edge_sizes[0]); i++) {
        if (edge_sizes[i] > 0u && !check_pattern((const uint8_t *)ptrs[i], edge_sizes[i], (uint8_t)(i + 1u))) {
            all_intact = false;
        }
        iui_wasm_test_free(ptrs[i]);
    }
    CHECK(all_intact, "all edge-size allocation payloads preserved with zero overlap");
    CHECK(iui_wasm_heap_used_bytes() == 0u, "heap used returns to 0 after freeing all edge blocks");

    /* 2. Splitting test: tiny alloc must NOT consume a huge freed block */
    void *big = iui_wasm_test_malloc(4u * 1024u * 1024u);
    CHECK(big != NULL, "allocate 4 MiB block");
    iui_wasm_test_free(big);
    void *tiny = iui_wasm_test_malloc(16u);
    void *big2 = iui_wasm_test_malloc(7u * 1024u * 1024u);
    CHECK(tiny != NULL && big2 != NULL, "splitting lets 7 MiB succeed right after 16-byte alloc from 8 MiB arena");
    iui_wasm_test_free(tiny);
    iui_wasm_test_free(big2);
    CHECK(iui_wasm_heap_used_bytes() == 0u, "splitting test frees back to 0");

    /* 3. Bidirectional coalescing in all 4 neighbor free orders */
    for (int order = 0; order < 4; order++) {
        void *a = iui_wasm_test_malloc(2u * 1024u * 1024u);
        void *b = iui_wasm_test_malloc(2u * 1024u * 1024u);
        void *c = iui_wasm_test_malloc(2u * 1024u * 1024u);
        CHECK(a && b && c, "allocate 3 x 2 MiB blocks for coalescing order test");
        if (order == 0)      { iui_wasm_test_free(a); iui_wasm_test_free(c); iui_wasm_test_free(b); }
        else if (order == 1) { iui_wasm_test_free(c); iui_wasm_test_free(a); iui_wasm_test_free(b); }
        else if (order == 2) { iui_wasm_test_free(b); iui_wasm_test_free(a); iui_wasm_test_free(c); }
        else                 { iui_wasm_test_free(b); iui_wasm_test_free(c); iui_wasm_test_free(a); }
        void *merged = iui_wasm_test_malloc(7800u * 1024u);
        CHECK(merged != NULL, "bidirectional coalescing restores full contiguous 7.8 MiB block");
        iui_wasm_test_free(merged);
    }

    /* 4. In-place realloc shrink & expand */
    uint8_t *r = (uint8_t *)iui_wasm_test_malloc(65536u);
    void *guard = iui_wasm_test_malloc(64u);
    CHECK(r != NULL && guard != NULL, "allocate realloc test blocks");
    fill_pattern(r, 65536u, 0x5Au);
    uint8_t *r_shrunk = (uint8_t *)iui_wasm_test_realloc(r, 1024u);
    CHECK(r_shrunk == r && check_pattern(r_shrunk, 1024u, 0x5Au), "realloc shrink stays in-place and preserves data");
    size_t used_after_shrink = iui_wasm_heap_used_bytes();
    CHECK(used_after_shrink < 4096u, "realloc shrink releases excess tail back to free list");
    uint8_t *r_grown = (uint8_t *)iui_wasm_test_realloc(r_shrunk, 32768u);
    CHECK(r_grown == r_shrunk && check_pattern(r_grown, 1024u, 0x5Au), "realloc expand merges adjacent freed tail in-place");
    iui_wasm_test_free(r_grown);
    iui_wasm_test_free(guard);
    CHECK(iui_wasm_heap_used_bytes() == 0u, "realloc test frees back to 0");

    /* 5. calloc zero-initialization check */
    uint8_t *z = (uint8_t *)iui_wasm_test_calloc(512u, 16u);
    bool all_zero = (z != NULL);
    for (size_t i = 0u; all_zero && i < 512u * 16u; i++) {
        if (z[i] != 0u) all_zero = false;
    }
    CHECK(all_zero, "calloc returns zeroed memory even from reused dirty blocks");
    iui_wasm_test_free(z);

    /* 6. 15,000 mixed-size alloc / free / realloc churn cycles (simulating rapid resize + route churn) */
    enum { SLOTS = 256 };
    typedef struct { uint8_t *ptr; size_t sz; uint8_t tag; } slot_t;
    slot_t slots[SLOTS];
    memset(slots, 0, sizeof(slots));

    bool churn_ok = true;
    uint32_t oom_before = iui_wasm_heap_oom_count_raw();
    for (int iter = 0; iter < 15000; iter++) {
        uint32_t idx = xorshift32() % SLOTS;
        uint32_t op  = xorshift32() % 10u;

        if (!slots[idx].ptr) {
            /* Skew toward realistic UI sizes (16B..16KB) with periodic larger 32..64KB buffers */
            uint32_t pick = xorshift32() % 100u;
            size_t sz = (pick < 55u) ? (size_t)(16u + (xorshift32() % 240u))
                      : (pick < 88u) ? (size_t)(256u + (xorshift32() % 4096u))
                      : (pick < 98u) ? (size_t)(4096u + (xorshift32() % 20480u))
                      :                (size_t)(24576u + (xorshift32() % 40960u));
            uint8_t *p = (op == 0u) ? (uint8_t *)iui_wasm_test_calloc(1u, sz)
                                    : (uint8_t *)iui_wasm_test_malloc(sz);
            if (!p || (((uintptr_t)p) & 15u) != 0u) { churn_ok = false; break; }
            uint8_t tag = (uint8_t)((iter + 1) & 0xFF);
            fill_pattern(p, sz, tag);
            slots[idx].ptr = p;
            slots[idx].sz  = sz;
            slots[idx].tag = tag;
        } else if (op < 5u) {
            /* Verify intact payload and free */
            if (!check_pattern(slots[idx].ptr, slots[idx].sz, slots[idx].tag)) { churn_ok = false; break; }
            iui_wasm_test_free(slots[idx].ptr);
            slots[idx].ptr = NULL;
            slots[idx].sz  = 0u;
        } else {
            /* Verify intact payload and realloc (grow or shrink) */
            if (!check_pattern(slots[idx].ptr, slots[idx].sz, slots[idx].tag)) { churn_ok = false; break; }
            size_t new_sz = (op < 8u) ? (size_t)(16u + (xorshift32() % 8192u))
                                      : (size_t)(8192u + (xorshift32() % 32768u));
            size_t check_n = new_sz < slots[idx].sz ? new_sz : slots[idx].sz;
            uint8_t *np = (uint8_t *)iui_wasm_test_realloc(slots[idx].ptr, new_sz);
            if (!np || (((uintptr_t)np) & 15u) != 0u) { churn_ok = false; break; }
            if (!check_pattern(np, check_n, slots[idx].tag)) { churn_ok = false; break; }
            uint8_t tag = (uint8_t)((iter * 7 + 3) & 0xFF);
            fill_pattern(np, new_sz, tag);
            slots[idx].ptr = np;
            slots[idx].sz  = new_sz;
            slots[idx].tag = tag;
        }
    }
    for (int i = 0; i < SLOTS; i++) {
        if (slots[i].ptr) {
            if (!check_pattern(slots[i].ptr, slots[i].sz, slots[i].tag)) churn_ok = false;
            iui_wasm_test_free(slots[i].ptr);
        }
    }
    CHECK(churn_ok, "15,000 mixed-size alloc/free/realloc churn cycles with 0 corruption and 0 OOM");
    CHECK(iui_wasm_heap_oom_count_raw() == oom_before, "0 OOM events during 15,000-cycle churn");
    CHECK(iui_wasm_heap_used_bytes() == 0u, "heap used returns to exact 0 after 15,000-cycle churn");

    /* Final proof of 100% coalescing with zero fragmentation leftover */
    void *full_reclaim = iui_wasm_test_malloc(WASM_HEAP_SIZE - 128u);
    CHECK(full_reclaim != NULL, "entire 8 MiB arena reclaimed as 1 contiguous block after 15,000 churn cycles");
    iui_wasm_test_free(full_reclaim);

    /* 7. fmodf NaN / Inf / 0 / huge-quotient safety (zero WASM i32.trunc traps) */
    {
        float r_nan  = iui_wasm_test_fmodf(NAN, 3.0f);
        float r_inf  = iui_wasm_test_fmodf(INFINITY, 3.0f);
        float r_zero = iui_wasm_test_fmodf(5.0f, 0.0f);
        float r_yinf = iui_wasm_test_fmodf(5.5f, INFINITY);
        float r_norm = iui_wasm_test_fmodf(7.5f, 2.0f);
        float r_neg  = iui_wasm_test_fmodf(-7.5f, 2.0f);
        float r_huge = iui_wasm_test_fmodf(1.0e20f, 3.0f);
        CHECK(isnan(r_nan) && isnan(r_inf) && isnan(r_zero), "fmodf(NaN/Inf/0) returns NaN without trapping");
        CHECK(r_yinf == 5.5f, "fmodf(x, Inf) returns x");
        CHECK(fabsf(r_norm - 1.5f) < 1e-5f && fabsf(r_neg - (-1.5f)) < 1e-5f, "fmodf normal +/- values exact");
        CHECK(isfinite(r_huge), "fmodf(1e20f, 3.0f) stays finite without i32 overflow trap");
    }

    /* 8. snprintf NaN / Inf / large double / LLONG_MIN / trailing '%' safety */
    {
        char buf[64];
        iui_wasm_test_snprintf(buf, sizeof(buf), "%f", (double)NAN);
        CHECK(strcmp(buf, "nan") == 0, "snprintf('%f', NAN) -> 'nan'");
        iui_wasm_test_snprintf(buf, sizeof(buf), "%f", (double)INFINITY);
        CHECK(strcmp(buf, "inf") == 0, "snprintf('%f', +INF) -> 'inf'");
        iui_wasm_test_snprintf(buf, sizeof(buf), "%f", -(double)INFINITY);
        CHECK(strcmp(buf, "-inf") == 0, "snprintf('%f', -INF) -> '-inf'");
        iui_wasm_test_snprintf(buf, sizeof(buf), "%.2f", 1.5e20);
        CHECK(strcmp(buf, "1.50e+20") == 0, "snprintf('%.2f', 1.5e20) avoids i64 truncation trap");
        iui_wasm_test_snprintf(buf, sizeof(buf), "%lld", (long long)LLONG_MIN);
        CHECK(strcmp(buf, "-9223372036854775808") == 0, "snprintf('%lld', LLONG_MIN) has zero UB");
        iui_wasm_test_snprintf(buf, sizeof(buf), "hello %");
        CHECK(strcmp(buf, "hello ") == 0, "snprintf trailing '%' does not read past NUL");
        iui_wasm_test_snprintf(buf, sizeof(buf), "x=%0");
        CHECK(strcmp(buf, "x=") == 0, "snprintf truncated '%0' does not read past NUL");
    }

    /* 9. In-place O(N log N) qsort on structs strictly larger than 256 bytes */
    {
        typedef struct {
            int32_t key;
            uint8_t payload[296];
        } big_rec_t;
        _Static_assert(sizeof(big_rec_t) == 300u, "big_rec_t must exceed 256 bytes");
        big_rec_t arr[64];
        for (int i = 0; i < 64; i++) {
            arr[i].key = (int32_t)((i * 37 + 13) % 64) - 32;
            uint8_t tag = (uint8_t)(arr[i].key + 64);
            for (size_t b = 0u; b < sizeof(arr[i].payload); b++) {
                arr[i].payload[b] = (uint8_t)(tag ^ (uint8_t)b);
            }
        }
        /* Local comparator via file-scope? No, define simple helper or static inline? Wait: use static func below? */
        /* Checked via qsort_big_rec_cmp defined at file scope. */
        extern int qsort_big_rec_cmp(const void *a, const void *b);
        iui_wasm_test_qsort(arr, 64u, sizeof(big_rec_t), qsort_big_rec_cmp);
        bool sorted = true;
        bool intact = true;
        for (int i = 0; i < 64; i++) {
            if (i > 0 && arr[i - 1].key > arr[i].key) sorted = false;
            uint8_t tag = (uint8_t)(arr[i].key + 64);
            for (size_t b = 0u; b < sizeof(arr[i].payload); b++) {
                if (arr[i].payload[b] != (uint8_t)(tag ^ (uint8_t)b)) intact = false;
            }
        }
        CHECK(sorted && intact, "qsort sorts 64 x 300B (>256B) structs in-place with 100% intact payload");
    }

    /* 10. Contiguous wasm_memory_grow segment coalescing (both free tail & allocated-then-freed tail) */
    {
        static uint8_t ext_segs[256u * 1024u] __attribute__((aligned(16)));
        /* Saturate the initial 8 MiB arena so allocations must come from the newly added segments */
        void *pin_main = iui_wasm_test_malloc(WASM_HEAP_SIZE - 128u);
        CHECK(pin_main != NULL, "pin initial 8 MiB arena for contiguous segment coalescing test");

        /* Add two adjacent 128 KiB segments: they must coalesce into one 256 KiB free block */
        iui_wasm_test_add_segment(ext_segs, 128u * 1024u);
        iui_wasm_test_add_segment(ext_segs + 128u * 1024u, 128u * 1024u);
        void *span = iui_wasm_test_malloc(200u * 1024u);
        CHECK(span != NULL, "200 KiB alloc succeeds across two coalesced contiguous 128 KiB segments");
        iui_wasm_test_free(span);
        iui_wasm_test_free(pin_main);
    }

    printf("test_wasm_alloc: %d passed, %d failed (high_water=%zu KB / %zu KB)\n",
           g_pass, g_fail, iui_wasm_heap_high_water_bytes() / 1024u, iui_wasm_heap_cap_bytes() / 1024u);
    return g_fail == 0 ? 0 : 1;
}
