/*
 * tests/test_wasm_alloc.c — Pure-C11 Stress & Correctness Test for WASM Boundary-Tag Allocator
 *
 * Directly tests src/backends/wasm/wasm_libc.c splitting, O(1) bidirectional coalescing,
 * in-place realloc shrink/expand, 16-byte alignment, zero fragmentation runaway across
 * 15,000 mixed-size churn cycles, and full contiguous reclamation.
 */
#define IUI_WASM_ALLOC_UNIT_TEST 1
#include "../src/backends/wasm/wasm_libc.c"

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

    printf("test_wasm_alloc: %d passed, %d failed (high_water=%zu KB / %zu KB)\n",
           g_pass, g_fail, iui_wasm_heap_high_water_bytes() / 1024u, iui_wasm_heap_cap_bytes() / 1024u);
    return g_fail == 0 ? 0 : 1;
}
