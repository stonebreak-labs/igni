#ifndef IGNI_FLAGSHIP_SITE_STUDIO_AI_H
#define IGNI_FLAGSHIP_SITE_STUDIO_AI_H

#include "site_state.h"
#include "site_studio_demos.h"
#include <igni/workbench/ig_workbench.h>
#include <stdlib.h>

/* ==================== Agentic UI Studio — Unified Token Streamer & Harness State ==================== */

#define STUDIO_MAX_TURNS      16u
#define STUDIO_PROMPT_CHIPS    4u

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
    STUDIO_AI_EV_ERROR        = 4u,
    STUDIO_AI_EV_DELTA        = 5u
} studio_ai_ev_t;

typedef enum {
    STUDIO_ROLE_USER  = 0,
    STUDIO_ROLE_AGENT = 1
} studio_turn_role_t;

typedef enum {
    STUDIO_RATE_120     = 0,
    STUDIO_RATE_1K      = 1,
    STUDIO_RATE_10K     = 2,
    STUDIO_RATE_INSTANT = 3
} studio_rate_preset_t;

typedef enum {
    STUDIO_CTX_NONE     = 0,
    STUDIO_CTX_PINS     = 1,
    STUDIO_CTX_AB_BAKE  = 2,
    STUDIO_CTX_AUTOFIX  = 3
} studio_ctx_kind_t;

static const char *const k_studio_rate_labels[4] = {
    "120", "1k", "10k", "Instant"
};

static const char *const k_studio_prompt_chip_labels[STUDIO_PROMPT_CHIPS] = {
    "Thermal Meter",
    "Pricing Grid",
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
    "Qwen2.5-Coder 1.5B",
    "SmolLM2 1.7B",
};

typedef struct {
    studio_turn_role_t role;
    ig_sig_t           text_sig;
    ig_sig_t           tool_badge_sig;
    ig_sig_t           tool_tone_sig;
    ig_sig_t           code_open_sig;
    bool               has_tool;
    bool               has_code;
    char               tool_label[64];
    char               code_title[48];
    const char        *code_static;
    char              *code_owned;
    int32_t            guided_step_idx; /* >= 0 for guided checkpoint jumps, -1 otherwise */
} studio_turn_t;

typedef struct {
    bool                 streaming;
    bool                 is_live_sse;
    uint32_t             turn_idx;
    const char          *script_src;
    size_t               script_len;
    size_t               script_pos;
    ig_str_buf_t         script_buf;
    ig_str_buf_t         buf;
    double               t0_ms;
    double               last_ms;
    double               token_accum;
    double               tokens_emitted;
    double               last_frame_ms;
    double               measured_tok_s;
    studio_step_action_t pending_action;
} studio_streamer_t;

typedef struct studio_wb {
    site_app_t      *app;
    ig_ctx_t        *ctx;
    ig_wb_t         *real_wb;
    ig_node_t        stage_root;
    bool             prev_ab_enabled;
    uint32_t         reload_gen;
    uint32_t         pin_ids[4];
    uint32_t         pin_id_count;

    /* Layout & Responsive 2-Pane / Mobile 2-Tab State */
    ig_sig_t         compact_sig;          /* bool: true when < LG */
    ig_sig_t         mobile_tab_sig;       /* i32: 0 = Agent, 1 = Workbench */
    ig_sig_t         mobile_wb_label_sig;  /* str: "Workbench", "Workbench · 2 pins", ... */
    ig_sig_t         split_ratio_sig;      /* f32: default 0.34f */
    ig_node_t        studio_root;
    ig_node_t        mobile_bar;
    ig_node_t        split_pane_a;
    ig_node_t        split_handle;
    ig_node_t        split_pane_b;
    ig_node_t        chat_scroll;
    bool             chat_pinned_bottom;
    bool             wb_stage_updated;

    /* Session & Guided Playback State */
    ig_sig_t         session_sig;          /* i32: 0..3 */
    ig_sig_t         is_guided_sig;        /* bool: session < 3 */
    ig_sig_t         playing_sig;          /* bool */
    ig_sig_t         play_label_sig;       /* str: "Play" / "Pause" */
    ig_sig_t         rate_sig;             /* i32: studio_rate_preset_t */
    ig_sig_t         stream_active_sig;    /* bool: drives ig_on_frame -> 0% idle CPU */
    ig_sig_t         telemetry_sig;        /* str: e.g. "10,120 tok/s · 0.4 ms" */
    ig_sig_t         telemetry_tone_sig;   /* i32: ig_tone_t */
    ig_timer_t       step_timer;
    ig_frame_sub_t   frame_sub;
    uint32_t         guided_step;
    bool             guided_paused;
    bool             guided_auto;

    /* Chat Turns */
    studio_turn_t    turns[STUDIO_MAX_TURNS];
    uint32_t         turn_count;
    ig_sig_t         turns_rev_sig;        /* i32: mounts newly appended turns only */
    studio_streamer_t streamer;

    /* Current Compiled C11 Source (for Reload & AI context; zero permanent editor!) */
    ig_str_buf_t     current_src;
    bool             compile_pending_audit;
    bool             compile_pending_bp_check;
    bool             compile_pending_ab_open;
    bool             compile_pending_drop_pins;
    bool             compile_pending_pins_fix;
    uint32_t         compile_turn_idx;

    /* Bidirectional Workbench Context Pill */
    studio_ctx_kind_t ctx_kind;
    ig_sig_t         ctx_visible_sig;      /* bool */
    ig_sig_t         ctx_label_sig;        /* str */
    ig_sig_t         ctx_btn_label_sig;    /* str */
    ig_sig_t         ctx_tone_sig;         /* i32 */
    uint32_t         wb_open_pins;
    uint32_t         wb_total_pins;
    int32_t          wb_ab_selected;
    int32_t          wb_ab_picked;
    bool             wb_ab_baked;
    bool             last_compile_ok;
    double           last_compile_ms;
    uint32_t         last_audit_issues;
    char             last_compile_err[1024];
    char             last_audit_err[1024];

    /* Composer & Clean Model Picker Popover */
    ig_doc_t         prompt_doc;
    ig_doc_t         endpoint_doc;
    ig_doc_t         model_doc;
    ig_sig_t         model_pop_open;       /* bool */
    ig_node_t        model_pop_anchor;
    ig_sig_t         model_btn_label;      /* str */
    ig_sig_t         ai_backend_sig;       /* i32: 0 = Local Server, 1 = WebGPU */
    ig_sig_t         ai_webgpu_model_sig;  /* i32: 0..1 */
    ig_sig_t         ai_status_sig;        /* str */
    ig_sig_t         ai_status_tone;       /* i32 */
    ig_sig_t         ai_progress_sig;      /* f32 */
    ig_sig_t         ai_show_progress;     /* bool */
    ig_sig_t         ai_busy_sig;          /* bool */
    ig_sig_t         ai_send_label_sig;    /* str: "Send" / "Stop" */
    ig_sig_t         ai_webgpu_ready_sig;  /* bool */
    bool             ai_busy;
    bool             ai_webgpu_ready;
    bool             ai_webgpu_loading;
} studio_wb_t;

static inline studio_wb_t *studio_wb_get(const site_app_t *app) {
    return app ? (studio_wb_t *)app->studio_wb : NULL;
}

static inline double studio_rate_target_tok_s(int32_t preset) {
    switch (preset) {
        case STUDIO_RATE_120:     return 120.0;
        case STUDIO_RATE_1K:      return 1000.0;
        case STUDIO_RATE_10K:     return 10000.0;
        case STUDIO_RATE_INSTANT: return 1e9;
        default:                  return 120.0;
    }
}

static inline void studio_format_tok_rate(double tok_s, double frame_ms, bool is_sse,
                                          char *out, size_t cap) {
    if (!out || cap == 0u) return;
    if (tok_s < 0.0) tok_s = 0.0;
    uint32_t t = (uint32_t)(tok_s + 0.5);
    if (t >= 1000u) {
        if (is_sse) {
            snprintf(out, cap, "%u,%03u tok/s \xC2\xB7 SSE", (unsigned)(t / 1000u), (unsigned)(t % 1000u));
        } else {
            snprintf(out, cap, "%u,%03u tok/s \xC2\xB7 %.1f ms",
                     (unsigned)(t / 1000u), (unsigned)(t % 1000u), frame_ms);
        }
    } else {
        if (is_sse) {
            snprintf(out, cap, "%u tok/s \xC2\xB7 SSE", (unsigned)t);
        } else {
            snprintf(out, cap, "%u tok/s \xC2\xB7 %.1f ms", (unsigned)t, frame_ms);
        }
    }
}

static inline void studio_turns_clear(studio_wb_t *st) {
    if (!st) return;
    for (uint32_t i = 0u; i < st->turn_count; i++) {
        free(st->turns[i].code_owned);
        st->turns[i].code_owned = NULL;
    }
    st->turn_count = 0u;
    if (st->ctx && !ig_sig_is_null(st->turns_rev_sig)) {
        ig_sig_set_i32(st->ctx, st->turns_rev_sig, ig_sig_get_i32(st->ctx, st->turns_rev_sig) + 1);
    }
}

static inline uint32_t studio_turn_append(studio_wb_t *st, studio_turn_role_t role,
                                          const char *initial_text,
                                          const char *tool_label,
                                          const char *code_title,
                                          const char *code_static,
                                          const char *code_copy,
                                          int32_t guided_step_idx) {
    if (!st || !st->ctx) return 0u;
    if (st->turn_count >= STUDIO_MAX_TURNS) {
        /* Drop oldest turn cleanly while keeping signals alive */
        free(st->turns[0].code_owned);
        ig_sig_t reuse_txt   = st->turns[0].text_sig;
        ig_sig_t reuse_tbg   = st->turns[0].tool_badge_sig;
        ig_sig_t reuse_ttn   = st->turns[0].tool_tone_sig;
        ig_sig_t reuse_copen = st->turns[0].code_open_sig;
        memmove(&st->turns[0], &st->turns[1], (STUDIO_MAX_TURNS - 1u) * sizeof(st->turns[0]));
        st->turn_count = STUDIO_MAX_TURNS - 1u;
        memset(&st->turns[st->turn_count], 0, sizeof(st->turns[0]));
        st->turns[st->turn_count].text_sig       = reuse_txt;
        st->turns[st->turn_count].tool_badge_sig = reuse_tbg;
        st->turns[st->turn_count].tool_tone_sig  = reuse_ttn;
        st->turns[st->turn_count].code_open_sig  = reuse_copen;
        if (st->streamer.turn_idx > 0u) st->streamer.turn_idx--;
        if (st->compile_turn_idx > 0u)  st->compile_turn_idx--;
    }
    uint32_t idx = st->turn_count++;
    studio_turn_t *t = &st->turns[idx];
    ig_sig_t prev_txt   = t->text_sig;
    ig_sig_t prev_tbg   = t->tool_badge_sig;
    ig_sig_t prev_ttn   = t->tool_tone_sig;
    ig_sig_t prev_copen = t->code_open_sig;
    free(t->code_owned);
    memset(t, 0, sizeof(*t));
    t->role            = role;
    t->guided_step_idx = guided_step_idx;
    t->text_sig        = !ig_sig_is_null(prev_txt)   ? prev_txt   : ig_sig_str(st->ctx, "");
    t->tool_badge_sig  = !ig_sig_is_null(prev_tbg)   ? prev_tbg   : ig_sig_str(st->ctx, "");
    t->tool_tone_sig   = !ig_sig_is_null(prev_ttn)   ? prev_ttn   : ig_sig_i32(st->ctx, (int32_t)IG_TONE_DEFAULT);
    t->code_open_sig   = !ig_sig_is_null(prev_copen) ? prev_copen : ig_sig_bool(st->ctx, false);

    if (tool_label && tool_label[0]) {
        t->has_tool = true;
        snprintf(t->tool_label, sizeof(t->tool_label), "%s", tool_label);
    }
    if (code_title && code_title[0]) {
        snprintf(t->code_title, sizeof(t->code_title), "%s", code_title);
    } else {
        snprintf(t->code_title, sizeof(t->code_title), "studio.c");
    }
    if (code_static && code_static[0]) {
        t->has_code    = true;
        t->code_static = code_static;
    } else if (code_copy && code_copy[0]) {
        size_t clen = strlen(code_copy);
        t->code_owned = (char *)malloc(clen + 1u);
        if (t->code_owned) {
            memcpy(t->code_owned, code_copy, clen + 1u);
            t->has_code = true;
        }
    }

    IG_BATCH(st->ctx) {
        ig_sig_set_str(st->ctx, t->text_sig, initial_text ? initial_text : "");
        ig_sig_set_str(st->ctx, t->tool_badge_sig, t->has_tool ? t->tool_label : "");
        ig_sig_set_i32(st->ctx, t->tool_tone_sig, (int32_t)IG_TONE_ACCENT);
        ig_sig_set_bool(st->ctx, t->code_open_sig, false);
        ig_sig_set_i32(st->ctx, st->turns_rev_sig, ig_sig_get_i32(st->ctx, st->turns_rev_sig) + 1);
    }
    return idx;
}

static inline void studio_turn_set_code_owned(studio_wb_t *st, uint32_t idx,
                                              const char *title, const char *code) {
    if (!st || !st->ctx || idx >= st->turn_count || !code || !code[0]) return;
    studio_turn_t *t = &st->turns[idx];
    free(t->code_owned);
    t->code_owned  = NULL;
    t->code_static = NULL;
    size_t clen = strlen(code);
    t->code_owned = (char *)malloc(clen + 1u);
    if (!t->code_owned) return;
    memcpy(t->code_owned, code, clen + 1u);
    t->has_code = true;
    t->has_tool = true;
    snprintf(t->code_title, sizeof(t->code_title), "%s", (title && title[0]) ? title : "studio.c");
    if (!t->tool_label[0]) snprintf(t->tool_label, sizeof(t->tool_label), "Edit studio.c");
    IG_BATCH(st->ctx) {
        ig_sig_set_str(st->ctx, t->tool_badge_sig, t->tool_label);
        ig_sig_set_i32(st->ctx, st->turns_rev_sig, ig_sig_get_i32(st->ctx, st->turns_rev_sig) + 1);
    }
}

static inline const char *studio_turn_code_str(const studio_turn_t *t) {
    if (!t || !t->has_code) return NULL;
    return t->code_owned ? t->code_owned : t->code_static;
}

/* ==================== Mobile Tab & Bidirectional Context Pill Sync ==================== */

static inline void studio_sync_context_and_mobile(studio_wb_t *st) {
    if (!st || !st->ctx) return;

    /* 1. Mobile Workbench tab status badge */
    char m_lbl[48];
    if (st->wb_open_pins > 0u) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 %u %s",
                 (unsigned)st->wb_open_pins, st->wb_open_pins == 1u ? "pin" : "pins");
    } else if (st->real_wb && ig_ab_count(st->ctx) > 0u) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 A/B");
    } else if (st->wb_stage_updated) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 Updated");
    } else {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench");
    }

    /* 2. Bidirectional context pill above chat composer */
    studio_ctx_kind_t kind = STUDIO_CTX_NONE;
    char pill[96] = "";
    const char *btn_lbl = "Send to Agent";
    ig_tone_t tone = IG_TONE_ACCENT;

    if (st->wb_open_pins > 0u) {
        kind = STUDIO_CTX_PINS;
        snprintf(pill, sizeof(pill), "%u open %s",
                 (unsigned)st->wb_open_pins, st->wb_open_pins == 1u ? "pin" : "pins");
        btn_lbl = "Send to Agent";
        tone = IG_TONE_WARNING;
    } else if (st->real_wb && ig_ab_count(st->ctx) > 0u && !st->wb_ab_baked) {
        kind = STUDIO_CTX_AB_BAKE;
        int32_t opt = (st->wb_ab_picked >= 0) ? st->wb_ab_picked : st->wb_ab_selected;
        const char *oname = (opt == 1) ? "Option A" : (opt == 2 ? "Option B" : "Original");
        if (st->wb_ab_picked >= 0) {
            snprintf(pill, sizeof(pill), "Picked %s", oname);
            tone = IG_TONE_SUCCESS;
        } else {
            snprintf(pill, sizeof(pill), "A/B: %s", oname);
            tone = IG_TONE_ACCENT;
        }
        btn_lbl = "Bake Winner";
    } else if (!st->last_compile_ok || st->last_audit_issues > 0u) {
        kind = STUDIO_CTX_AUTOFIX;
        if (!st->last_compile_ok) {
            snprintf(pill, sizeof(pill), "Build error");
            tone = IG_TONE_DANGER;
        } else {
            snprintf(pill, sizeof(pill), "%u WCAG %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            tone = IG_TONE_WARNING;
        }
        btn_lbl = "Auto-Fix";
    }

    st->ctx_kind = kind;
    IG_BATCH(st->ctx) {
        ig_sig_set_str(st->ctx, st->mobile_wb_label_sig, m_lbl);
        ig_sig_set_bool(st->ctx, st->ctx_visible_sig, kind != STUDIO_CTX_NONE);
        ig_sig_set_str(st->ctx, st->ctx_label_sig, pill);
        ig_sig_set_str(st->ctx, st->ctx_btn_label_sig, btn_lbl);
        ig_sig_set_i32(st->ctx, st->ctx_tone_sig, (int32_t)tone);
    }
}

static inline void studio_sync_model_btn_label(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    int32_t backend = ig_sig_get_i32(st->ctx, st->ai_backend_sig);
    char lbl[72];
    if (backend == 1) {
        int32_t wm = ig_sig_get_i32(st->ctx, st->ai_webgpu_model_sig);
        if (wm < 0 || wm > 1) wm = 0;
        snprintf(lbl, sizeof(lbl), "WebGPU \xC2\xB7 %s",
                 wm == 0 ? "Qwen 1.5B" : "SmolLM2");
    } else {
        ig_str_buf_t mb;
        ig_str_buf_init(&mb, ig_alloc_default());
        const char *ms = "qwen2.5";
        if (ig_doc_is_alive(st->ctx, st->model_doc) && ig_doc_get_text(st->ctx, st->model_doc, &mb)) {
            const char *s = ig_str_buf_cstr(&mb);
            if (s && s[0]) ms = s;
        }
        /* Truncate long unbroken model tags cleanly for narrow mobile widths at 20px font */
        char short_m[14];
        size_t mi = 0u;
        while (ms[mi] && ms[mi] != ':' && ms[mi] != '-' && mi + 1u < sizeof(short_m)) {
            short_m[mi] = ms[mi];
            mi++;
        }
        short_m[mi] = '\0';
        snprintf(lbl, sizeof(lbl), "Model: %s", short_m[0] ? short_m : "local");
        ig_str_buf_free(&mb);
    }
    ig_sig_set_str(st->ctx, st->model_btn_label, lbl);
}

/* ==================== + New Chat Response Tool-Action Parser ==================== */

typedef struct {
    bool       has_code;
    bool       set_bp;
    ig_wb_bp_t bp;
    bool       open_ab;
    bool       resolve_pins;
    bool       set_theme;
    bool       theme_dark;
} studio_parsed_actions_t;

static inline void studio_parse_ai_response(const char *raw, ig_str_buf_t *out_prose,
                                            ig_str_buf_t *out_code, studio_parsed_actions_t *act) {
    memset(act, 0, sizeof(*act));
    if (!raw) return;

    /* 1. Extract optional fenced C11 code block */
    const char *fence_start = strstr(raw, "```");
    const char *code_begin  = NULL;
    const char *code_end    = NULL;
    if (fence_start) {
        const char *nl = strchr(fence_start + 3, '\n');
        if (nl) {
            code_begin = nl + 1;
            code_end   = strstr(code_begin, "```");
        }
    }

    if (code_begin && code_end && code_end > code_begin) {
        size_t clen = (size_t)(code_end - code_begin);
        while (clen > 0u && (code_begin[clen - 1u] == '\n' || code_begin[clen - 1u] == '\r')) clen--;
        if (clen > 0u) {
            if (!strstr(code_begin, "#include") || (size_t)(strstr(code_begin, "#include") - code_begin) >= clen) {
                ig_str_buf_append_cstr(out_code, "#include <igni/short.h>\n\n");
            }
            ig_str_buf_append(out_code, code_begin, clen);
            act->has_code = (strstr(ig_str_buf_cstr(out_code), "on_mount") != NULL);
        }
        /* Keep concise prose outside the fence */
        size_t pre = (size_t)(fence_start - raw);
        while (pre > 0u && (raw[pre - 1u] == '\n' || raw[pre - 1u] == ' ')) pre--;
        if (pre > 0u) ig_str_buf_append(out_prose, raw, pre);
        const char *after = code_end + 3;
        while (*after == '\n' || *after == '\r' || *after == ' ') after++;
        if (*after) {
            if (out_prose->len > 0u) ig_str_buf_append_cstr(out_prose, "\n\n");
            ig_str_buf_append_cstr(out_prose, after);
        }
    } else if (strstr(raw, "void on_mount")) {
        if (!strstr(raw, "#include")) ig_str_buf_append_cstr(out_code, "#include <igni/short.h>\n\n");
        ig_str_buf_append_cstr(out_code, raw);
        act->has_code = true;
        ig_str_buf_append_cstr(out_prose, "Generated pure C11 UI code and compiled it live into the Workbench stage.");
    } else {
        ig_str_buf_append_cstr(out_prose, raw);
    }

    /* 2. Parse optional Workbench tool directives */
    if (site_str_icontains(raw, "set_breakpoint=xs") || site_str_icontains(raw, "\"breakpoint\":\"xs\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_XS;
    } else if (site_str_icontains(raw, "set_breakpoint=sm") || site_str_icontains(raw, "\"breakpoint\":\"sm\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_SM;
    } else if (site_str_icontains(raw, "set_breakpoint=md") || site_str_icontains(raw, "\"breakpoint\":\"md\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_MD;
    } else if (site_str_icontains(raw, "set_breakpoint=lg") || site_str_icontains(raw, "\"breakpoint\":\"lg\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_LG;
    } else if (site_str_icontains(raw, "set_breakpoint=full") || site_str_icontains(raw, "\"breakpoint\":\"full\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_FULL;
    }
    if (site_str_icontains(raw, "open_ab_review"))  act->open_ab      = true;
    if (site_str_icontains(raw, "resolve_pins"))    act->resolve_pins = true;
    if (site_str_icontains(raw, "switch_theme=light")) {
        act->set_theme = true; act->theme_dark = false;
    } else if (site_str_icontains(raw, "switch_theme=dark")) {
        act->set_theme = true; act->theme_dark = true;
    }
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_AI_H */
