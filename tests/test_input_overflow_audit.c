#define _POSIX_C_SOURCE 200809L

#include <igni/igni.h>

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_pass++; \
    } else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

/* Deterministic monospace-like measurer: 8.0 px per UTF-8 codepoint at 14 px font */
static float test_adv_px(const char *s, size_t len, float font_px, bool mono, void *ud) {
    (void)mono; (void)ud;
    if (!s || len == 0u) return 0.0f;
    float cp_w = (font_px > 1.0f ? font_px : 14.0f) * 0.5714286f;
    size_t cps = 0u;
    for (size_t i = 0u; i < len; i++) {
        if (((uint8_t)s[i] & 0xC0u) != 0x80u) cps++;
    }
    return (float)cps * cp_w;
}

static ig_vec2_t test_measure_w(const char *s, size_t len, float font_px,
                                bool mono, uint8_t weight, bool wrap, float max_w, void *ud) {
    (void)weight; (void)wrap; (void)max_w;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float line_h = ceilf(fpx * 1.38f);
    if (!s || len == 0u) {
        ig_vec2_t z = { 0.0f, line_h };
        return z;
    }
    float max_lw = 0.0f;
    uint32_t lines = 1u;
    size_t ls = 0u;
    for (size_t i = 0u; i <= len; i++) {
        if (i == len || s[i] == '\n') {
            float lw = test_adv_px(s + ls, i - ls, fpx, mono, ud);
            if (lw > max_lw) max_lw = lw;
            if (i < len) lines++;
            ls = i + 1u;
        }
    }
    ig_vec2_t out = { ceilf(max_lw + 1.0f), (float)lines * line_h };
    return out;
}

static ig_ctx_t *make_ctx(float font_px) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.measure_text_w  = test_measure_w;
    vt.measure_advance = test_adv_px;
    ig_ctx_set_backend(ctx, &vt);
    ig_theme_set_base_font(ctx, font_px);
    return ctx;
}

static uint32_t count_audit_code(const ig_audit_report_t *rep, ig_audit_code_t code) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == code) n++;
    }
    return n;
}

/* 1. Exact reproducer: 16 rem IG_TEXTFIELD with 45-char placeholder */
static void test_textfield_placeholder_reproducer(void) {
    ig_ctx_t *ctx = make_ctx(14.0f);
    ig_win_t win = ig_win_create(ctx, "tf-ph-repro", 640.0f, 320.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    IG_MOUNT(ctx, root) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            IG_TEXTFIELD(&(ig_textfield_t){
                .placeholder = "Search symbols, components, or error codes...",
                .a11y_label  = "Search symbols",
                .w           = ig_rem(16.0f),
            });
        }
    }

    ig_layout_solve(ctx, win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
          "16rem TextField with 45-char placeholder fails ig_audit_window with TEXT_OVERFLOW");
    ig_audit_report_free(&rep);

    ig_audit_report_t srep;
    ig_audit_report_init(&srep, ig_alloc_default());
    (void)ig_audit_stress_text_window(ctx, win, &srep);
    CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
          "16rem TextField with 45-char placeholder fails ig_audit_stress_text_window with TEXT_OVERFLOW");
    ig_audit_report_free(&srep);

    ig_ctx_destroy(ctx);
}

/* 2. Fitting placeholder passes; enabled non-empty 180-char TextField scrolls cleanly */
static void test_textfield_fitting_and_scrollable_value(void) {
    ig_ctx_t *ctx = make_ctx(14.0f);
    ig_win_t win = ig_win_create(ctx, "tf-fit-scroll", 640.0f, 360.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    static const char k_long_val[] =
        "https://stonebreak.dev/orgs/stonebreak-labs/repos/igni/blob/main/src/core/ig_a11y.c"
        "#deterministic-input-and-placeholder-overflow-auditing-180-characters-user-typed-document-value";
    ig_doc_t doc = ig_doc_create(ctx, k_long_val);

    IG_MOUNT(ctx, root) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            IG_TEXTFIELD(&(ig_textfield_t){
                .placeholder = "Search symbols...",
                .a11y_label  = "Search symbols",
                .w           = ig_rem(16.0f),
            });
            IG_TEXTFIELD(&(ig_textfield_t){
                .doc         = doc,
                .placeholder = "URL...",
                .a11y_label  = "Repository URL",
                .w           = ig_rem(16.0f),
            });
        }
    }

    ig_layout_solve(ctx, win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
          "Fitting placeholder + scrollable 180-char enabled TextField pass ig_audit_window");
    ig_audit_report_free(&rep);

    ig_audit_report_t srep;
    ig_audit_report_init(&srep, ig_alloc_default());
    (void)ig_audit_stress_text_window(ctx, win, &srep);
    CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
          "Fitting placeholder + scrollable 180-char enabled TextField pass stress-text");
    ig_audit_report_free(&srep);

    ig_doc_destroy(ctx, doc);
    ig_ctx_destroy(ctx);
}

/* 3. Vertically clipped IG_TEXTFIELD fails TEXT_OVERFLOW despite IG_LH_SCROLL_X */
static void test_textfield_vertical_overflow(void) {
    ig_ctx_t *ctx = make_ctx(16.0f);
    ig_win_t win = ig_win_create(ctx, "tf-vert", 640.0f, 320.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_doc_t doc = ig_doc_create(ctx, "Hello world");
    ig_node_t tf_empty = IG_NODE_NULL;
    ig_node_t tf_val   = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            tf_empty = IG_TEXTFIELD(&(ig_textfield_t){
                .placeholder = "Short",
                .a11y_label  = "Crushed empty input",
                .w           = ig_rem(16.0f),
            });
            tf_val = IG_TEXTFIELD(&(ig_textfield_t){
                .doc         = doc,
                .placeholder = "Short",
                .a11y_label  = "Crushed value input",
                .w           = ig_rem(16.0f),
            });
        }
    }

    ig_layout_in_t li = *ig_node_get_layout(ctx, tf_empty);
    li.height = ig_px(14.0f);
    li.min_h  = ig_px(14.0f);
    li.max_h  = ig_px(14.0f);
    ig_node_set_layout(ctx, tf_empty, &li);

    li = *ig_node_get_layout(ctx, tf_val);
    li.height = ig_px(14.0f);
    li.min_h  = ig_px(14.0f);
    li.max_h  = ig_px(14.0f);
    ig_node_set_layout(ctx, tf_val, &li);

    ig_layout_solve(ctx, win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 2u,
          "Both empty & non-empty 14px-tall TextFields at 16px font fail TEXT_OVERFLOW despite SCROLL_X");
    ig_audit_report_free(&rep);

    ig_doc_destroy(ctx, doc);
    ig_ctx_destroy(ctx);
}

/* 4. Disabled IG_TEXTFIELD with clipped value fails; fitting disabled value passes */
static void test_disabled_textfield_overflow(void) {
    /* 4a. Clipped disabled TextField value */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "tf-dis-bad", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_doc_t doc = ig_doc_create(ctx, "https://disabled-endpoint.stonebreak.dev/v1/cluster/nodes");

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc        = doc,
                    .a11y_label = "Disabled endpoint",
                    .w          = ig_rem(16.0f),
                    .disabled   = true,
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Disabled TextField with clipped value fails ig_audit_window with TEXT_OVERFLOW");
        ig_audit_report_free(&rep);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Disabled TextField with clipped value fails stress-text with TEXT_OVERFLOW");
        ig_audit_report_free(&srep);

        ig_doc_destroy(ctx, doc);
        ig_ctx_destroy(ctx);
    }

    /* 4b. Fitting disabled TextField value passes even under stress-text */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "tf-dis-ok", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_doc_t doc = ig_doc_create(ctx, "Read-only");

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc        = doc,
                    .a11y_label = "Disabled status",
                    .w          = ig_rem(16.0f),
                    .disabled   = true,
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
              "Disabled TextField with fitting static value passes stress-text");
        ig_audit_report_free(&srep);

        ig_doc_destroy(ctx, doc);
        ig_ctx_destroy(ctx);
    }
}

/* 5. IG_COMBOBOX clipped placeholder fails; concise placeholder passes */
static void test_combobox_placeholder_overflow(void) {
    static const char *const k_opts[] = { "Vulkan", "WebGPU", "WebGL2" };

    /* 5a. Clipped placeholder */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "cb-bad", 640.0f, 280.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t sel = ig_sig_i32(ctx, -1);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_COMBOBOX(&(ig_combobox_t){
                    .label       = "Backend",
                    .placeholder = "Select one or more hardware target profiles...",
                    .options     = k_opts,
                    .count       = 3u,
                    .selected    = sel,
                    .w           = ig_rem(12.0f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Clipped Combobox placeholder fails ig_audit_window with TEXT_OVERFLOW");
        ig_audit_report_free(&rep);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Clipped Combobox placeholder fails stress-text with TEXT_OVERFLOW");
        ig_audit_report_free(&srep);

        ig_ctx_destroy(ctx);
    }

    /* 5b. Fitting placeholder */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "cb-ok", 640.0f, 280.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t sel = ig_sig_i32(ctx, -1);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_COMBOBOX(&(ig_combobox_t){
                    .label       = "Backend",
                    .placeholder = "Pick target...",
                    .options     = k_opts,
                    .count       = 3u,
                    .selected    = sel,
                    .w           = ig_rem(16.0f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
              "Fitting Combobox placeholder passes stress-text");
        ig_audit_report_free(&srep);

        ig_ctx_destroy(ctx);
    }
}

/* 6. IG_TEXTAREA vertical placeholder overflow fails; fitting placeholder (including below fold) passes */
static void test_textarea_placeholder_overflow(void) {
    /* 6a. Vertically clipped multi-line placeholder */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "ta-bad", 640.0f, 320.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_TEXTAREA(&(ig_textarea_t){
                    .placeholder = "Enter a detailed architecture description covering constraints, invariants, performance budgets, and acceptance criteria...",
                    .a11y_label  = "Description",
                    .w           = ig_rem(12.0f),
                    .min_rows    = 2u,
                    .max_rows    = 4u,
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Vertically clipped TextArea placeholder fails ig_audit_window with TEXT_OVERFLOW");
        ig_audit_report_free(&rep);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Vertically clipped TextArea placeholder fails stress-text with TEXT_OVERFLOW");
        ig_audit_report_free(&srep);

        ig_ctx_destroy(ctx);
    }

    /* 6b. Fitting placeholder inside a vertically scrolled page below win_h */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "ta-ok-below-fold", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        IG_MOUNT(ctx, root) {
            IG_SCROLL(&(ig_scroll_t){ .w = ig_pct(100.0f), .h = ig_pct(100.0f) }) {
                IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(25.0f), .no_shrink = true } }) {}
                    IG_TEXTAREA(&(ig_textarea_t){
                        .placeholder = "Write a note...",
                        .a11y_label  = "Note",
                        .w           = ig_rem(16.0f),
                        .min_rows    = 2u,
                        .max_rows    = 4u,
                    });
                }
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
              "Fitting TextArea placeholder below scroll fold passes stress-text (no false positive)");
        ig_audit_report_free(&srep);

        ig_ctx_destroy(ctx);
    }
}

/* 7. IG_NUMBER_INPUT, IG_DATE_PICKER, IG_INLINE_EDIT & IG_SELECT */
static void test_pickers_and_inline_edit_overflow(void) {
    /* 7a. Clipped IG_NUMBER_INPUT value */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "num-bad", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t val = ig_sig_f32(ctx, 123456.78f);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_NUMBER_INPUT(&(ig_number_input_t){
                    .label     = "Clock",
                    .value     = val,
                    .precision = 2,
                    .w         = ig_rem(7.0f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        uint32_t ov = count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) +
                      count_audit_code(&rep, IG_AUDIT_CHILD_OVERFLOW_X);
        CHECK(ov >= 1u, "Narrow NumberInput with clipped value fails TEXT_OVERFLOW or CHILD_OVERFLOW_X");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 7b. Clipped IG_DATE_PICKER value */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "dp-bad", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_DATE_PICKER(&(ig_date_picker_t){
                    .label   = "Release",
                    .initial = ig_plain_date(2026, 6, 15),
                    .today   = ig_plain_date(2026, 6, 15),
                    .w       = ig_rem(7.5f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        uint32_t ov = count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) +
                      count_audit_code(&rep, IG_AUDIT_CHILD_OVERFLOW_X);
        CHECK(ov >= 1u, "Narrow DatePicker with clipped ISO date fails TEXT_OVERFLOW or CHILD_OVERFLOW_X");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 7c. Clipped IG_INLINE_EDIT placeholder */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "ie-bad", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_INLINE_EDIT(&(ig_inline_edit_t){
                    .initial_text = "",
                    .placeholder  = "Click to rename this long resource identifier...",
                    .a11y_label   = "Resource name",
                    .w            = ig_rem(9.0f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Clipped InlineEdit placeholder fails TEXT_OVERFLOW");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 7d. Fitting pickers + IG_SELECT with long option (ellipsized + auto-tooltip) pass */
    {
        static const char *const k_sel_opts[] = {
            "Very long selectable option label ellipsized cleanly with hover tooltip",
            "Short"
        };
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "pickers-ok", 640.0f, 360.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t val = ig_sig_f32(ctx, 123.5f);
        ig_sig_t sel = ig_sig_i32(ctx, 0);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                IG_NUMBER_INPUT(&(ig_number_input_t){
                    .label = "Clock", .value = val, .precision = 1, .w = ig_rem(14.0f),
                });
                IG_DATE_PICKER(&(ig_date_picker_t){
                    .label = "Release", .initial = ig_plain_date(2026, 6, 15),
                    .today = ig_plain_date(2026, 6, 15), .w = ig_rem(14.0f),
                });
                IG_SELECT(&(ig_select_t){
                    .label = "Target", .options = k_sel_opts, .count = 2u,
                    .selected = sel, .w = ig_rem(12.0f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
              "Fitting NumberInput, DatePicker & ellipsized Select pass stress-text");
        ig_audit_report_free(&srep);
        ig_ctx_destroy(ctx);
    }
}

/* 8. Defect 1: vertically crushed non-empty IG_TEXTFIELD inside outer IG_SCROLL */
static void test_vertical_overflow_inside_outer_scroll(void) {
    ig_ctx_t *ctx = make_ctx(16.0f);
    ig_win_t win = ig_win_create(ctx, "tf-vert-scroll", 640.0f, 320.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    ig_doc_t doc = ig_doc_create(ctx, "Non-empty value");
    ig_node_t tf = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_SCROLL(&(ig_scroll_t){ .w = ig_pct(100.0f), .h = ig_pct(100.0f) }) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                tf = IG_TEXTFIELD(&(ig_textfield_t){
                    .doc        = doc,
                    .a11y_label = "Scrolled vertical crush",
                    .w          = ig_rem(16.0f),
                });
            }
        }
    }
    ig_layout_in_t li = *ig_node_get_layout(ctx, tf);
    li.height = ig_px(14.0f);
    li.min_h  = ig_px(14.0f);
    li.max_h  = ig_px(14.0f);
    ig_node_set_layout(ctx, tf, &li);

    ig_layout_solve(ctx, win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
          "Vertically crushed non-empty TextField inside outer IG_SCROLL fails TEXT_OVERFLOW");
    ig_audit_report_free(&rep);

    ig_doc_destroy(ctx, doc);
    ig_ctx_destroy(ctx);
}

/* 9. Defect 2: zero-width collapsed input text & non-scrolling outer clip ancestor */
static void test_zero_width_collapsed_and_nonscroll_clip(void) {
    /* 9a. Zero-width collapsed IG_NUMBER_INPUT (chrome consumes all width -> val_txt rect.w <= 0.5px) */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "num-zero-w", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t val = ig_sig_f32(ctx, 42.0f);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_NUMBER_INPUT(&(ig_number_input_t){
                    .label = "Freq", .value = val, .unit = "MHz", .w = ig_rem(5.2f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Zero-width collapsed NumberInput value fails TEXT_OVERFLOW despite rect.w <= 0.5px");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 9b. Zero-width collapsed IG_COMBOBOX placeholder (chevron + padding consume all width) */
    {
        static const char *const k_opts[] = { "Vulkan", "WebGPU" };
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "cb-zero-w", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t sel = ig_sig_i32(ctx, -1);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_COMBOBOX(&(ig_combobox_t){
                    .label = "GPU", .placeholder = "Pick...", .options = k_opts,
                    .count = 2u, .selected = sel, .w = ig_rem(2.4f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "Zero-width collapsed Combobox placeholder fails TEXT_OVERFLOW despite rect.w <= 0.5px");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 9c. Non-scrolling CLIP_OVERFLOW ancestor narrower than TextField clips placeholder */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "tf-outer-clip", 640.0f, 240.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(8.0f), .clip_overflow = true },
                }) {
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .placeholder = "Search symbols...",
                        .a11y_label  = "Outer clipped search",
                        .w           = ig_rem(16.0f),
                    });
                }
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) >= 1u,
              "TextField placeholder clipped by narrower non-scrolling ancestor fails TEXT_OVERFLOW");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }
}

/* 10. IG_COLOR_PICKER hex overflow, IG_COMBOBOX multi-chips/single-selected & non-empty IG_TEXTAREA */
static void test_color_picker_combobox_modes_and_textarea_nonempty(void) {
    /* 10a. IG_COLOR_PICKER fitting default vs. crushed hex input */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "cp-ok", 640.0f, 480.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t col = ig_sig_rgba(ctx, ig_rgba(0.0f, 0.64f, 0.85f, 1.0f));

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_COLOR_PICKER(&(ig_color_picker_t){
                    .label = "Accent", .color = col, .show_alpha = true, .w = ig_rem(18.0f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
              "Fitting ColorPicker (#RRGGBBAA) passes stress-text");
        ig_audit_report_free(&srep);
        ig_ctx_destroy(ctx);
    }
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "cp-bad", 640.0f, 480.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t col = ig_sig_rgba(ctx, ig_rgba(0.0f, 0.64f, 0.85f, 1.0f));

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_COLOR_PICKER(&(ig_color_picker_t){
                    .label = "Accent", .color = col, .show_alpha = true, .w = ig_rem(5.0f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        uint32_t ov = count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) +
                      count_audit_code(&rep, IG_AUDIT_CHILD_OVERFLOW_X);
        CHECK(ov >= 1u, "Crushed ColorPicker (#RRGGBBAA) fails TEXT_OVERFLOW or CHILD_OVERFLOW_X");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 10b. IG_COMBOBOX multi-select chips + placeholder & single-select long option */
    {
        static const char *const k_opts[] = {
            "Extremely Long Single-Select Hardware Pipeline Target Name",
            "Vulkan 1.3",
            "WebGPU"
        };
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "cb-modes", 640.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t sel = ig_sig_i32(ctx, 0);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                IG_COMBOBOX(&(ig_combobox_t){
                    .label = "Single", .placeholder = "Pick...", .options = k_opts,
                    .count = 3u, .selected = sel, .w = ig_rem(14.0f),
                });
                IG_COMBOBOX(&(ig_combobox_t){
                    .label = "Multi", .placeholder = "Add feature...", .options = k_opts,
                    .count = 3u, .multi = true, .initial_mask = 0x6ULL, .w = ig_rem(16.0f),
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
              "Combobox single-select long option + multi-select chips with fitting placeholder pass stress-text");
        ig_audit_report_free(&srep);
        ig_ctx_destroy(ctx);
    }

    /* 10c. Non-empty IG_TEXTAREA passes audit & stress-text */
    {
        ig_ctx_t *ctx = make_ctx(14.0f);
        ig_win_t win = ig_win_create(ctx, "ta-nonempty", 640.0f, 360.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_doc_t doc = ig_doc_create(ctx, "Line 1\nLine 2\nLine 3\nLine 4\nLine 5\nLine 6");

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_TEXTAREA(&(ig_textarea_t){
                    .doc         = doc,
                    .placeholder = "Write a note...",
                    .a11y_label  = "Notes editor",
                    .w           = ig_rem(16.0f),
                    .min_rows    = 2u,
                    .max_rows    = 4u,
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
              "Non-empty multi-line scrollable TextArea passes ig_audit_window");
        ig_audit_report_free(&rep);

        ig_audit_report_t srep;
        ig_audit_report_init(&srep, ig_alloc_default());
        (void)ig_audit_stress_text_window(ctx, win, &srep);
        CHECK(count_audit_code(&srep, IG_AUDIT_TEXT_OVERFLOW) == 0u,
              "Non-empty multi-line scrollable TextArea passes stress-text");
        ig_audit_report_free(&srep);

        ig_doc_destroy(ctx, doc);
        ig_ctx_destroy(ctx);
    }
}

/* 11. Defect 3: built-in ig_win_find & ig_win_palette at 310x620 with 20px font */
static void test_builtin_find_and_palette_narrow_20px(void) {
    /* 11a. ig_win_find open at 310x620 @ 20px font */
    {
        ig_ctx_t *ctx = make_ctx(20.0f);
        ig_win_t win = ig_win_create(ctx, "find-narrow", 310.0f, 620.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Searchable document body", &(ig_text_t){ .wrap = true });
            }
        }
        ig_find_t *f = ig_win_find(ctx, win);
        ig_find_open(f);
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(rep.count == 0u, "Built-in ig_win_find open at 310x620 @ 20px font passes ig_audit_window with 0 defects");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 11b. ig_win_palette open at 310x620 @ 20px font */
    {
        ig_ctx_t *ctx = make_ctx(20.0f);
        ig_win_t win = ig_win_create(ctx, "pal-narrow", 310.0f, 620.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Palette host", &(ig_text_t){ .wrap = true });
            }
        }
        ig_palette_t *p = ig_win_palette(ctx, win);
        ig_palette_add_cmd(p, 1u, "Nav", "Home", "Ctrl+H", NULL, NULL);
        ig_palette_open(p);
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(rep.count == 0u, "Built-in ig_win_palette open at 310x620 @ 20px font passes ig_audit_window with 0 defects");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }
}

/* 12. End-to-end headless `./bin/igni check --stress-text --json` gate */
static int run_cmd_capture(const char *const argv[], char *out, size_t out_cap) {
    if (out && out_cap > 0u) out[0] = '\0';
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t used = 0u;
    for (;;) {
        char buf[512];
        ssize_t n = read(pfd[0], buf, sizeof(buf));
        if (n <= 0) break;
        if (out && used + 1u < out_cap) {
            size_t take = (size_t)n;
            if (used + take >= out_cap) take = out_cap - 1u - used;
            memcpy(out + used, buf, take);
            used += take;
            out[used] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static void write_file_str(const char *path, const char *s) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(s, 1u, strlen(s), f);
    fclose(f);
}

static void test_cli_igni_check_reproducer(void) {
    if (access("./bin/igni", X_OK) != 0 || access("./build/libigni.a", R_OK) != 0) {
        return;
    }
    char dir[128];
    snprintf(dir, sizeof(dir), "/tmp/ig_input_ov_cli_%ld", (long)getpid());
    (void)mkdir(dir, 0755);

    char src[192];
    snprintf(src, sizeof(src), "%s/main.c", dir);

    static const char k_bad_app[] =
        "#include <igni/short.h>\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    MOUNT_WIN(ctx, win) {\n"
        "        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {\n"
        "            TEXTFIELD(.placeholder = \"Search symbols, components, or error codes...\",\n"
        "                      .a11y_label = \"Search symbols\", .w = rem(16.0f));\n"
        "        }\n"
        "    }\n"
        "}\n"
        "APP_MAIN(.title = \"Input Overflow Repro\", .default_w = 640.0f, .default_h = 320.0f, .on_mount = mount_app)\n";

    static const char k_good_app[] =
        "#include <igni/short.h>\n"
        "static void mount_app(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
        "    (void)ud;\n"
        "    MOUNT_WIN(ctx, win) {\n"
        "        COL(.pad = pad_rem(1.0f), .gap = rem(0.75f), .w = pct(100.0f)) {\n"
        "            BOX(.layout = { .w = pct(100.0f), .max_w = rem(16.0f) }) {\n"
        "                TEXTFIELD(.placeholder = \"Search symbols...\",\n"
        "                          .a11y_label = \"Search symbols\", .w = pct(100.0f));\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "APP_MAIN(.title = \"Input Overflow Fixed\", .default_w = 640.0f, .default_h = 320.0f, .on_mount = mount_app)\n";

    char out[16384];
    write_file_str(src, k_bad_app);
    const char *argv_chk[] = { "./bin/igni", "check", dir, "--stress-text", "--json", NULL };
    int rc_bad = run_cmd_capture(argv_chk, out, sizeof(out));
    CHECK(rc_bad != 0, "igni check --stress-text exits non-zero on 16rem clipped placeholder");
    if (strstr(out, "TEXT_OVERFLOW") == NULL) fprintf(stderr, "BAD_OUT: %s\n", out);
    CHECK(strstr(out, "TEXT_OVERFLOW") != NULL,
          "igni check --stress-text JSON reports TEXT_OVERFLOW for clipped placeholder");

    write_file_str(src, k_good_app);
    int rc_good = run_cmd_capture(argv_chk, out, sizeof(out));
    if (rc_good != 0) fprintf(stderr, "GOOD_OUT: %s\n", out);
    CHECK(rc_good == 0, "igni check --stress-text exits 0 after fixing placeholder");
    CHECK(strstr(out, "\"ok\":true") != NULL,
          "igni check --stress-text JSON reports ok:true after fixing placeholder");

    char bin[192], dep[192];
    snprintf(bin, sizeof(bin), "%s/ig_input_ov_cli_%ld", dir, (long)getpid());
    snprintf(dep, sizeof(dep), "%s/ig_input_ov_cli_%ld.d", dir, (long)getpid());
    (void)unlink(bin);
    (void)unlink(dep);
    (void)unlink(src);
    (void)rmdir(dir);
}

int main(void) {
    test_textfield_placeholder_reproducer();
    test_textfield_fitting_and_scrollable_value();
    test_textfield_vertical_overflow();
    test_disabled_textfield_overflow();
    test_combobox_placeholder_overflow();
    test_textarea_placeholder_overflow();
    test_pickers_and_inline_edit_overflow();
    test_vertical_overflow_inside_outer_scroll();
    test_zero_width_collapsed_and_nonscroll_clip();
    test_color_picker_combobox_modes_and_textarea_nonempty();
    test_builtin_find_and_palette_narrow_20px();
    test_cli_igni_check_reproducer();
    printf("test_input_overflow_audit: %d/%d assertions passed (failures=%d)\n",
           g_pass, g_pass + g_fail, g_fail);
    return g_fail == 0 ? 0 : 1;
}
