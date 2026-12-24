#ifndef IGNI_FLAGSHIP_SITE_STUDIO_AI_H
#define IGNI_FLAGSHIP_SITE_STUDIO_AI_H

#include "site_state.h"
#include "site_studio_demos.h"

/* ==================== Studio Workbench State, Pins, Step Log & Freeform AI ==================== */

#define STUDIO_LOG_MAX      14u
#define STUDIO_PIN_MAX       4u
#define STUDIO_PROMPT_CHIPS  4u

typedef enum {
    STUDIO_AI_OP_SERVER      = 1u,
    STUDIO_AI_OP_WEBGPU_LOAD = 2u,
    STUDIO_AI_OP_WEBGPU_GEN  = 3u,
    STUDIO_AI_OP_CANCEL      = 4u
} studio_ai_op_t;

typedef enum {
    STUDIO_AI_EV_STATUS       = 1u,
    STUDIO_AI_EV_WEBGPU_READY = 2u,
    STUDIO_AI_EV_CODE         = 3u,
    STUDIO_AI_EV_ERROR        = 4u
} studio_ai_ev_t;

typedef struct {
    uint32_t ms;
    char     tag[20];
    char     msg[160];
} studio_log_entry_t;

typedef struct {
    uint32_t id;
    bool     active;
    bool     resolved;
    char     author[24];
    char     target[48];
    char     text[144];
    char     resolution[160];
} studio_pin_t;

static const char *const k_studio_prompt_chip_labels[STUDIO_PROMPT_CHIPS] = {
    "CPU Thermal Meter",
    "3-Card Pricing Grid",
    "Audio Mixer",
    "Deploy Checklist",
};

static const char *const k_studio_prompt_chip_texts[STUDIO_PROMPT_CHIPS] = {
    "Build a CPU thermal meter card with a temperature slider, warning badge above 80C, progress bar, and Reset button.",
    "Create a responsive 3-card pricing tier grid (Starter, Pro, Team) with feature badges and a plan selection signal.",
    "Make a 3-channel audio mixer card (Master, Music, Voice sliders) with a Mute All toggle and formatted dB readout.",
    "Build a compact deploy checklist card with 3 checkboxes, a live completion progress bar, and a Ship Release button.",
};

static const char *const k_studio_webgpu_models[2] = {
    "Qwen2.5-Coder-1.5B-Instruct-q4f16_1-MLC",
    "SmolLM2-1.7B-Instruct-q4f16_1-MLC",
};

static const char *const k_studio_webgpu_labels[2] = {
    "Qwen2.5-Coder 1.5B (WebGPU)",
    "SmolLM2 1.7B (WebGPU)",
};

typedef struct studio_wb {
    /* Top-level mode & Workbench panel signals */
    ig_sig_t mode_sig;            /* i32: 0 = Guided AI Demos, 1 = Try Your Own Prompt */
    ig_sig_t right_tab_sig;       /* i32: 0 = Audit, 1 = A/B Review, 2 = Review Pins, 3 = Inspector */
    ig_sig_t top_status_badge;    /* str: e.g. "28 ms · 0 issues" */
    ig_sig_t top_status_tone;     /* i32: ig_tone_t */

    /* Guided AI Demo Runner state */
    ig_sig_t demo_idx_sig;        /* i32: 0..3 */
    ig_sig_t demo_status_sig;     /* str: "Step 4/4 · Complete" */
    ig_sig_t demo_status_tone;    /* i32: ig_tone_t */
    ig_sig_t demo_paused_sig;     /* bool */
    ig_sig_t demo_pause_lbl;      /* str: "Pause" / "Resume" */
    ig_sig_t demo_desc_sig;       /* str */
    ig_timer_t demo_timer;
    uint32_t demo_step;
    uint32_t demo_total_steps;
    bool     demo_running;
    bool     demo_paused;
    double   demo_t0_ms;

    /* Live Agent Step Log */
    studio_log_entry_t log_items[STUDIO_LOG_MAX];
    uint32_t           log_count;
    ig_sig_t           log_text_sig; /* str: formatted live step log */
    ig_sig_t           log_badge_sig;

    /* Inline Review Pins */
    studio_pin_t pins[STUDIO_PIN_MAX];
    uint32_t     pin_count;
    uint32_t     pin_next_id;
    ig_sig_t     pins_rev_sig;    /* i32: bumps when pins change -> updates stage badges & Pins tab */
    ig_sig_t     pins_badge_sig;  /* str: e.g. "2 open pins" / "All resolved" */
    ig_sig_t     pins_tone_sig;   /* i32: ig_tone_t */

    /* A/B Review State */
    ig_sig_t ab_variant_sig;      /* i32: 0 = Original, 1 = Option A, 2 = Option B */
    ig_sig_t ab_rev_sig;          /* i32: bumps when diff/winner updates */
    ig_sig_t ab_summary_sig;      /* str: "+18 / -4 lines · Option A" */
    bool     ab_ready;
    bool     ab_winner_applied;
    int32_t  ab_applied_variant;
    bool     ab_syncing;

    /* Live Scene Inspector */
    ig_sig_t insp_text_sig;       /* str: formatted live subtree tree + layout delta */
    ig_sig_t insp_metrics_sig;    /* str: "Nodes: N · Layout delta: 0" */

    /* Compile & Audit last metrics (for top status pill & Auto-Fix) */
    bool     last_compile_ok;
    double   last_compile_ms;
    uint32_t last_audit_issues;
    char     last_compile_err[1024];
    char     last_audit_err[1024];

    /* Freeform AI Mode ("Try Your Own Prompt") */
    ig_sig_t ai_backend_sig;      /* i32: 0 = Local Server (Ollama/llama.cpp), 1 = In-Browser WebGPU */
    ig_sig_t ai_webgpu_model_sig; /* i32: 0 = Qwen2.5-Coder 1.5B, 1 = SmolLM2 1.7B */
    ig_doc_t ai_prompt_doc;
    ig_doc_t ai_endpoint_doc;
    ig_doc_t ai_model_doc;
    ig_sig_t ai_status_sig;       /* str */
    ig_sig_t ai_status_tone;      /* i32: ig_tone_t */
    ig_sig_t ai_progress_sig;     /* f32: [0..1] */
    ig_sig_t ai_show_progress;    /* bool */
    ig_sig_t ai_can_autofix_sig;  /* bool */
    ig_sig_t ai_busy_sig;         /* bool */
    ig_sig_t ai_webgpu_ready_sig; /* bool */
    bool     ai_busy;
    bool     ai_webgpu_ready;
    bool     ai_webgpu_loading;
    double   ai_req_t0_ms;
} studio_wb_t;

static inline studio_wb_t *studio_wb_get(const site_app_t *app) {
    return app ? (studio_wb_t *)app->studio_wb : NULL;
}

/* ==================== Live Agent Step Log Helpers ==================== */

static inline void studio_log_sync(ig_ctx_t *ctx, studio_wb_t *wb) {
    if (!ctx || !wb) return;
    ig_str_buf_t b;
    ig_str_buf_init(&b, ig_alloc_default());
    if (wb->log_count == 0u) {
        ig_str_buf_append_cstr(&b, "Ready. Pick a Guided AI Demo above or edit studio.c and press Ctrl+Enter.");
    } else {
        for (uint32_t i = 0u; i < wb->log_count; i++) {
            const studio_log_entry_t *e = &wb->log_items[i];
            char line[224];
            snprintf(line, sizeof(line), "[%4u ms] %-10s %s%s",
                     (unsigned)e->ms, e->tag, e->msg,
                     (i + 1u < wb->log_count) ? "\n" : "");
            ig_str_buf_append_cstr(&b, line);
        }
    }
    char badge[32];
    snprintf(badge, sizeof(badge), "%u %s", (unsigned)wb->log_count,
             wb->log_count == 1u ? "step" : "steps");
    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, wb->log_text_sig, ig_str_buf_cstr(&b));
        ig_sig_set_str(ctx, wb->log_badge_sig, badge);
    }
    ig_str_buf_free(&b);
}

static inline void studio_log_clear(ig_ctx_t *ctx, studio_wb_t *wb) {
    if (!ctx || !wb) return;
    wb->log_count  = 0u;
    wb->demo_t0_ms = site_now_ms_f64(ctx);
    studio_log_sync(ctx, wb);
}

static inline void studio_log_add(ig_ctx_t *ctx, studio_wb_t *wb,
                                  const char *tag, const char *msg) {
    if (!ctx || !wb || !msg) return;
    if (wb->log_count >= STUDIO_LOG_MAX) {
        memmove(&wb->log_items[0], &wb->log_items[1],
                (STUDIO_LOG_MAX - 1u) * sizeof(wb->log_items[0]));
        wb->log_count = STUDIO_LOG_MAX - 1u;
    }
    studio_log_entry_t *e = &wb->log_items[wb->log_count++];
    double now = site_now_ms_f64(ctx);
    double dt = (wb->demo_t0_ms > 0.0 && now >= wb->demo_t0_ms) ? (now - wb->demo_t0_ms) : 0.0;
    if (dt > 999999.0) dt = 999999.0;
    e->ms = (uint32_t)(dt + 0.5);
    snprintf(e->tag, sizeof(e->tag), "%.18s", tag ? tag : "step");
    snprintf(e->msg, sizeof(e->msg), "%.155s", msg);
    studio_log_sync(ctx, wb);
}

/* ==================== Inline Review Pins Helpers ==================== */

static inline uint32_t studio_pins_open_count(const studio_wb_t *wb) {
    if (!wb) return 0u;
    uint32_t open = 0u;
    for (uint32_t i = 0u; i < wb->pin_count; i++) {
        if (wb->pins[i].active && !wb->pins[i].resolved) open++;
    }
    return open;
}

static inline void studio_pins_sync(ig_ctx_t *ctx, studio_wb_t *wb) {
    if (!ctx || !wb) return;
    uint32_t open = studio_pins_open_count(wb);
    char badge[40];
    ig_tone_t tone = IG_TONE_DEFAULT;
    if (wb->pin_count == 0u) {
        snprintf(badge, sizeof(badge), "0 pins");
        tone = IG_TONE_DEFAULT;
    } else if (open > 0u) {
        snprintf(badge, sizeof(badge), "%u open %s", (unsigned)open, open == 1u ? "pin" : "pins");
        tone = IG_TONE_WARNING;
    } else {
        snprintf(badge, sizeof(badge), "%u resolved", (unsigned)wb->pin_count);
        tone = IG_TONE_SUCCESS;
    }
    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, wb->pins_badge_sig, badge);
        ig_sig_set_i32(ctx, wb->pins_tone_sig, (int32_t)tone);
        ig_sig_set_i32(ctx, wb->pins_rev_sig, ig_sig_get_i32(ctx, wb->pins_rev_sig) + 1);
    }
}

static inline void studio_pins_clear(ig_ctx_t *ctx, studio_wb_t *wb) {
    if (!ctx || !wb) return;
    memset(wb->pins, 0, sizeof(wb->pins));
    wb->pin_count = 0u;
    studio_pins_sync(ctx, wb);
}

static inline uint32_t studio_pins_add(ig_ctx_t *ctx, studio_wb_t *wb,
                                       const char *author, const char *target,
                                       const char *text) {
    if (!ctx || !wb || wb->pin_count >= STUDIO_PIN_MAX) return 0u;
    studio_pin_t *p = &wb->pins[wb->pin_count++];
    memset(p, 0, sizeof(*p));
    p->id       = ++wb->pin_next_id;
    p->active   = true;
    p->resolved = false;
    snprintf(p->author, sizeof(p->author), "%s", author ? author : "Reviewer");
    snprintf(p->target, sizeof(p->target), "%s", target ? target : "Preview Stage");
    snprintf(p->text,   sizeof(p->text),   "%s", text ? text : "");
    studio_pins_sync(ctx, wb);
    return p->id;
}

static inline void studio_pins_resolve_idx(ig_ctx_t *ctx, studio_wb_t *wb,
                                           uint32_t idx, const char *note) {
    if (!ctx || !wb || idx >= wb->pin_count) return;
    wb->pins[idx].resolved = true;
    snprintf(wb->pins[idx].resolution, sizeof(wb->pins[idx].resolution), "%s",
             note ? note : "Resolved and verified.");
    studio_pins_sync(ctx, wb);
}

static inline void studio_pins_toggle_idx(ig_ctx_t *ctx, studio_wb_t *wb, uint32_t idx) {
    if (!ctx || !wb || idx >= wb->pin_count) return;
    wb->pins[idx].resolved = !wb->pins[idx].resolved;
    if (wb->pins[idx].resolved && !wb->pins[idx].resolution[0]) {
        snprintf(wb->pins[idx].resolution, sizeof(wb->pins[idx].resolution),
                 "Marked resolved in Workbench Studio.");
    }
    studio_pins_sync(ctx, wb);
}

/* ==================== Live Retained Scene-Graph Inspector Walker ==================== */

static inline const char *studio_node_kind_name_(ig_node_kind_t t) {
    switch (t) {
        case IG_NODE_BOX:    return "BOX";
        case IG_NODE_TEXT:   return "TEXT";
        case IG_NODE_VECTOR: return "VECTOR";
        case IG_NODE_IMAGE:  return "IMAGE";
        case IG_NODE_SHADER: return "SHADER";
        default:             return "NODE";
    }
}

static inline void studio_walk_inspector_(const ig_ctx_t *ctx, ig_node_t n, uint32_t depth,
                                          uint32_t *lines_left, ig_str_buf_t *out) {
    if (!ctx || !ig_node_is_alive(ctx, n) || *lines_left == 0u) return;
    ig_rect_t r = ig_node_rect(ctx, n);
    ig_str_buf_t lbl;
    ig_str_buf_init(&lbl, ig_alloc_default());
    (void)ig_a11y_effective_label(ctx, n, &lbl);
    const char *lname = ig_str_buf_cstr(&lbl);

    char indent[24];
    uint32_t ind = depth * 2u;
    if (ind > 16u) ind = 16u;
    memset(indent, ' ', ind);
    indent[ind] = '\0';

    char line[192];
    if (lname && lname[0]) {
        snprintf(line, sizeof(line), "%s%-6s #%u  %.0fx%.0f  \"%.48s\"\n",
                 indent, studio_node_kind_name_(ig_node_kind(ctx, n)),
                 (unsigned)(n.raw & 0xFFFFu), (double)r.w, (double)r.h, lname);
    } else {
        snprintf(line, sizeof(line), "%s%-6s #%u  %.0fx%.0f\n",
                 indent, studio_node_kind_name_(ig_node_kind(ctx, n)),
                 (unsigned)(n.raw & 0xFFFFu), (double)r.w, (double)r.h);
    }
    ig_str_buf_append_cstr(out, line);
    ig_str_buf_free(&lbl);
    (*lines_left)--;

    ig_node_t ch = ig_node_first_child(ctx, n);
    while (!ig_node_is_null(ch) && *lines_left > 0u) {
        studio_walk_inspector_(ctx, ch, depth + 1u, lines_left, out);
        ch = ig_node_next_sibling(ctx, ch);
    }
}

static inline void studio_refresh_inspector(ig_ctx_t *ctx, site_app_t *app) {
    studio_wb_t *wb = studio_wb_get(app);
    if (!ctx || !app || !wb) return;
    uint32_t nodes = site_studio_count_subtree_nodes(ctx, app->studio_preview_root);
    uint64_t lp_now = ig_layout_stats(ctx).layout_pass_count;
    uint64_t lp_delta = (lp_now >= app->studio_layout_base) ? (lp_now - app->studio_layout_base) : 0u;

    char met[128];
    snprintf(met, sizeof(met), "Retained nodes: %u  |  Layout passes since mount: %llu",
             (unsigned)nodes, (unsigned long long)lp_delta);

    ig_str_buf_t tree;
    ig_str_buf_init(&tree, ig_alloc_default());
    if (nodes == 0u) {
        ig_str_buf_append_cstr(&tree, "Stage empty — click Run (Ctrl+Enter) to inspect compiled nodes.");
    } else {
        uint32_t budget = 24u;
        ig_node_t ch = ig_node_first_child(ctx, app->studio_preview_root);
        while (!ig_node_is_null(ch) && budget > 0u) {
            studio_walk_inspector_(ctx, ch, 0u, &budget, &tree);
            ch = ig_node_next_sibling(ctx, ch);
        }
        if (budget == 0u) {
            ig_str_buf_append_cstr(&tree, "... (truncated to first 24 retained nodes)");
        }
    }
    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, wb->insp_metrics_sig, met);
        ig_sig_set_str(ctx, wb->insp_text_sig, ig_str_buf_cstr(&tree));
    }
    ig_str_buf_free(&tree);
}

/* ==================== Top Status Pill Sync ==================== */

static inline void studio_sync_top_status(ig_ctx_t *ctx, studio_wb_t *wb) {
    if (!ctx || !wb) return;
    char pill[64];
    ig_tone_t tone = IG_TONE_SUCCESS;
    bool can_fix = false;
    if (!wb->last_compile_ok) {
        snprintf(pill, sizeof(pill), "Build error · %.0f ms", wb->last_compile_ms);
        tone = IG_TONE_DANGER;
        can_fix = true;
    } else if (wb->last_audit_issues > 0u) {
        snprintf(pill, sizeof(pill), "%.0f ms · %u %s",
                 wb->last_compile_ms, (unsigned)wb->last_audit_issues,
                 wb->last_audit_issues == 1u ? "issue" : "issues");
        tone = IG_TONE_WARNING;
        can_fix = true;
    } else {
        snprintf(pill, sizeof(pill), "%.0f ms · 0 issues", wb->last_compile_ms);
        tone = IG_TONE_SUCCESS;
        can_fix = false;
    }
    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, wb->top_status_badge, pill);
        ig_sig_set_i32(ctx, wb->top_status_tone, (int32_t)tone);
        ig_sig_set_bool(ctx, wb->ai_can_autofix_sig, can_fix);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_AI_H */
