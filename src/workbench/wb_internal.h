#include <igni/workbench/ig_workbench.h>
#include <igni/short.h>

#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Igni Shared Pure-ISO-C11 Workbench UI Module
 *
 * ZERO OS, POSIX, Wayland, Vulkan, font, or filesystem headers.
 * Compiles cleanly under gcc, clang, static musl-gcc, ASan+UBSan+LSan,
 * and freestanding clang --target=wasm32 -nostdlib.
 */

#if defined(__GNUC__) || defined(__clang__)
#define WB_NOINLINE __attribute__((noinline))
#else
#define WB_NOINLINE
#endif

#define WB_DIFF_MAX_OUTLINES 24u
#define WB_DIFF_MAX_TEXTS     4u
#define WB_DIFF_MAX_WORDS    96u
#define WB_DIFF_MAX_SPANS   128u
#define WB_SNAP_MAX_NODES  1024u
#define WB_MAX_SLOTS         16u

typedef struct {
    uint32_t id;
    char     route[128];
    bool     dark;
    float    win_w;
    float    win_h;
    float    font_px;
    char     target_kind[24];
    char     target_role[32];
    char     target_label[128];
    float    target_rect[4];
    float    rel_x;
    float    rel_y;
    float    stage_x;
    float    stage_y;
    char     text[512];
    char     reply[512];
    bool     resolved;
    char     snapshot_path[256];
    char     ab_id[64];
    int32_t  ab_option_idx; /* -1 for normal comments */
    char     ab_option_label[64];
    char     shader_name[64];
} wb_comment_t;

typedef enum {
    WB_DIFF_NONE      = 0,
    WB_DIFF_MODIFIED  = 1, /* text or style changed -> Cyan */
    WB_DIFF_ADDED     = 2, /* new node not in Baseline -> Green */
    WB_DIFF_MOVED     = 3, /* geometry delta > 2px -> Amber */
    WB_DIFF_SPOTLIGHT = 4  /* Original target spotlight -> Cyan */
} wb_diff_kind_t;

typedef struct {
    char    id[64];
    int32_t selected_idx;
    int32_t picked_idx;
    char    picked_label[64];
} wb_ab_saved_t;

typedef struct {
    ig_node_t node;
    uint64_t  path_hash;
    uint64_t  parent_hash;
    uint32_t  parent_snap_idx;
    uint8_t   kind;
    uint8_t   role;
    bool      has_chrome;
    float     cx, cy, w, h;
    uint64_t  style_hash;
    uint64_t  text_hash;
    char      text[256];
} wb_snap_node_t;

typedef struct {
    wb_snap_node_t *nodes;
    uint32_t        count;
    uint32_t        cap;
} wb_snap_list_t;

typedef struct {
    ig_node_t      target_node;
    ig_node_t      box_node;
    wb_diff_kind_t kind;
    float          last_x, last_y, last_w, last_h;
    bool           last_vis;
} wb_diff_outline_t;

typedef struct {
    char old_text[256];
    char new_text[256];
} wb_text_diff_t;

typedef struct {
    uint32_t  comment_id;
    ig_node_t node;
    ig_node_t anchor_node;
    bool      anchor_resolved;
    uint32_t  resolve_gen;
    float     last_x;
    float     last_y;
    bool      last_vis;
} wb_pin_view_t;

struct ig_wb {
    ig_wb_config_t cfg;
    bool           owned_by_scope;
    bool           mounted;
    uint32_t       slot_idx;
    uint32_t       slot_gen;

    ig_ctx_t      *ctx;
    ig_win_t       win;
    ig_node_t      mount_parent;
    ig_node_t      root_box;
    ig_scope_t     ui_scope;

    ig_node_t      toolbar_node;
    ig_node_t      stage_wrap;
    ig_node_t      stage_node;
    ig_node_t      stage_content;
    ig_sig_t       status_sig;
    ig_sig_t       perf_warn_sig;
    ig_node_t      perf_badge;
    uint32_t       perf_last_cycles;
    ig_sig_t       has_err_sig;
    ig_sig_t       err_txt_sig;
    ig_sig_t       bp_sig;
    ig_sig_t       zoom_sig;
    ig_sig_t       insp_label_sig;
    ig_node_t      insp_btn;
    bool           syncing_zoom;
    float          stage_zoom;
    uint32_t       reload_gen;
    ig_inspector_t *inspector;

    /* Inline Visual Review Comments */
    wb_comment_t  *comments;
    uint32_t       comment_count;
    uint32_t       comment_cap;
    uint32_t       next_comment_id;
    wb_pin_view_t *pin_views;
    uint32_t       pin_view_count;
    uint32_t       pin_view_cap;

    bool           comment_mode;
    bool           composer_open;
    bool           drawer_open;
    bool           show_resolved;
    uint32_t       active_thread_id;
    char           last_route[128];

    ig_sig_t       comment_mode_sig;
    ig_sig_t       comment_label_sig;
    ig_sig_t       pins_label_sig;
    ig_sig_t       composer_ctx_sig;
    ig_node_t      comment_btn;
    ig_node_t      pins_btn;

    ig_node_t      comment_overlay;
    ig_node_t      pins_layer;
    ig_node_t      comment_hl_box;
    ig_node_t      comment_hl_tag;
    ig_node_t      comment_hl_tag_txt;
    ig_node_t      draft_pin;
    ig_node_t      composer_box;
    ig_node_t      composer_tf;
    ig_doc_t       composer_doc;
    ig_node_t      thread_box;
    ig_node_t      thread_body;
    ig_node_t      drawer_box;
    ig_node_t      drawer_body;
    ig_scope_t     pins_scope;
    ig_scope_t     thread_scope;
    ig_scope_t     drawer_scope;
    ig_node_t      comment_hovered;

    wb_comment_t   draft_meta;
    float          draft_click_x;
    float          draft_click_y;
    float          drawer_last_x;
    float          drawer_last_y;
    float          drawer_last_w;
    float          drawer_last_max_h;
    bool           drawer_last_open;

    /* Live scroll & route/subtree pin synchronization */
    ig_node_t      scroll_watch_nodes[32];
    uint32_t       scroll_watch_count;
    uint32_t       tree_change_gen;
    uint32_t       pending_jump_cid;
    uint8_t        pins_need_sync_frames;
    bool           pin_sync_posted;
    bool           pin_sync_force_rebuild;
    bool           pin_sync_needs_layout;
    bool           in_layout_cb;

    /* Native Workbench A/B Review Mode */
    wb_ab_saved_t  ab_saved[IG_AB_MAX_ITEMS];
    uint32_t       ab_saved_count;
    int32_t        ab_saved_active_idx;
    bool           ab_saved_applied;
    int32_t        drawer_tab; /* 0 = Review, 1 = Pins, 2 = Shaders */
    int32_t        drawer_tab_map[3];
    uint32_t       drawer_tab_count;
    ig_sig_t       drawer_tab_sig;
    ig_sig_t       review_label_sig;
    ig_node_t      review_btn;

    /* Module Shaders Studio Tab */
    ig_sig_t       shaders_label_sig;
    ig_node_t      shaders_btn;
    uint32_t       shaders_last_count;
    int32_t        sh_selected_idx;
    bool           sh_isolated;
    char           sh_isolated_name[64];
    ig_sig_t       sh_stage_mode_sig;
    ig_sig_t       sh_animate_sig;
    ig_node_t      sh_iso_wrap;
    ig_scope_t     sh_iso_scope;
    ig_node_t      sh_iso_canvas;
    ig_sig_t       sh_drs_en_sig;
    ig_sig_t       sh_drs_scale_sig;
    ig_sig_t       sh_param_sigs[8];
    float          sh_param_defaults[8];
    uint32_t       sh_param_loaded_id;
    ig_doc_t       sh_editor_doc;
    char           sh_editor_src_path[256];
    char           sh_orig_glsl[16384];
    bool           sh_peeking_orig;
    bool           sh_syncing_ui;
    char           sh_diag_summary[160];
    char           sh_diag_lines[4][192];
    uint32_t       sh_diag_count;
    bool           sh_diag_ok;

    bool           ab_auto_opened;
    char           ab_last_first_id[64];
    bool           ab_peeking;
    bool           ab_pin_tag_mode;
    bool           reopen_review_after_pin;
    ig_sig_t       composer_ab_sig;
    ig_node_t      composer_ab_row;

    ig_node_t      diff_layer;
    ig_scope_t     diff_scope;
    wb_diff_outline_t diff_outlines[WB_DIFF_MAX_OUTLINES];
    uint32_t       diff_outline_count;
    wb_snap_list_t ab_base_snap;
    bool           ab_base_valid;
    char           ab_base_item_id[64];
    char           ab_base_route[128];
    int32_t        ab_base_stage_w;
    int32_t        ab_base_stage_h;
    int32_t        ab_base_rem_x10;
    bool           ab_base_dark;
    int32_t        ab_base_preset;
    uint32_t       ab_base_reload_gen;

    uint32_t       ab_diff_modified;
    uint32_t       ab_diff_added;
    uint32_t       ab_diff_moved;
    char           ab_diff_summary[128];
    wb_text_diff_t ab_text_diffs[WB_DIFF_MAX_TEXTS];
    uint32_t       ab_text_diff_count;
    bool           ab_sync_posted;
    bool           ab_sync_want_scroll;
    bool           ab_sync_want_diff;
    bool           ab_sync_want_drawer;
};

typedef struct {
    ig_wb_t  *wb;
    uint32_t  comment_id;
} wb_comment_cb_ud_t;

typedef struct {
    ig_wb_t  *wb;
    uint32_t  item_idx;
    int32_t   option_idx;
} wb_ab_opt_cb_ud_t;

typedef struct {
    ig_wb_t *wb;
    int32_t  shader_idx;
} wb_sh_sel_ud_t;

/* Generational slot table for UAF-free / leak-free ig_async_post handles */
static ig_wb_t  *g_wb_slots[WB_MAX_SLOTS];
static uint32_t  g_wb_gens[WB_MAX_SLOTS];

static void wb_slot_register(ig_wb_t *wb) {
    wb->slot_idx = WB_MAX_SLOTS;
    wb->slot_gen = 0u;
    for (uint32_t i = 0u; i < WB_MAX_SLOTS; i++) {
        if (!g_wb_slots[i]) {
            g_wb_gens[i] = (g_wb_gens[i] + 1u) & 0x0FFFFFFFu;
            if (g_wb_gens[i] == 0u) g_wb_gens[i] = 1u;
            g_wb_slots[i] = wb;
            wb->slot_idx  = i;
            wb->slot_gen  = g_wb_gens[i];
            return;
        }
    }
}

static void wb_slot_unregister(ig_wb_t *wb) {
    if (!wb || wb->slot_idx >= WB_MAX_SLOTS) return;
    if (g_wb_slots[wb->slot_idx] == wb) {
        g_wb_slots[wb->slot_idx] = NULL;
        g_wb_gens[wb->slot_idx]  = (g_wb_gens[wb->slot_idx] + 1u) & 0x0FFFFFFFu;
    }
    wb->slot_idx = WB_MAX_SLOTS;
    wb->slot_gen = 0u;
}

static void *wb_slot_token(const ig_wb_t *wb) {
    if (!wb || wb->slot_idx >= WB_MAX_SLOTS || wb->slot_gen == 0u) return NULL;
    uintptr_t v = ((uintptr_t)wb->slot_gen << 4) | (uintptr_t)(wb->slot_idx & 0xFu);
    return (void *)v;
}

static ig_wb_t *wb_slot_resolve(void *tok) {
    uintptr_t v = (uintptr_t)tok;
    if (v == 0u) return NULL;
    uint32_t idx = (uint32_t)(v & 0xFu);
    uint32_t gen = (uint32_t)(v >> 4);
    if (idx >= WB_MAX_SLOTS || gen == 0u) return NULL;
    if (g_wb_gens[idx] != gen) return NULL;
    return g_wb_slots[idx];
}

/* ==================== Freestanding ISO C11 Helpers ==================== */

static bool wb_isxdigit(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static float wb_hypot(float dx, float dy) {
    return sqrtf(dx * dx + dy * dy);
}

static bool wb_parse_long(const char *s, long *out, const char **endptr) {
    if (!s) return false;
    const char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    bool neg = false;
    if (*p == '-') { neg = true; p++; }
    else if (*p == '+') { p++; }
    if (!isdigit((unsigned char)*p)) {
        if (endptr) *endptr = s;
        return false;
    }
    unsigned long acc = 0ul;
    while (isdigit((unsigned char)*p)) {
        acc = acc * 10ul + (unsigned long)(*p - '0');
        p++;
    }
    if (endptr) *endptr = p;
    if (out) *out = neg ? -(long)acc : (long)acc;
    return true;
}

static bool wb_parse_double(const char *s, double *out, const char **endptr) {
    if (!s) return false;
    const char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    bool neg = false;
    if (*p == '-') { neg = true; p++; }
    else if (*p == '+') { p++; }

    bool any_digit = false;
    double val = 0.0;
    while (isdigit((unsigned char)*p)) {
        any_digit = true;
        val = val * 10.0 + (double)(*p - '0');
        p++;
    }
    if (*p == '.') {
        p++;
        double scale = 0.1;
        while (isdigit((unsigned char)*p)) {
            any_digit = true;
            val += (double)(*p - '0') * scale;
            scale *= 0.1;
            p++;
        }
    }
    if (!any_digit) {
        if (endptr) *endptr = s;
        return false;
    }
    if (*p == 'e' || *p == 'E') {
        const char *esave = p;
        p++;
        bool eneg = false;
        if (*p == '-') { eneg = true; p++; }
        else if (*p == '+') { p++; }
        if (isdigit((unsigned char)*p)) {
            int expv = 0;
            while (isdigit((unsigned char)*p)) {
                if (expv < 300) expv = expv * 10 + (*p - '0');
                p++;
            }
            double mul = 1.0;
            for (int k = 0; k < expv; k++) mul *= 10.0;
            if (eneg) val /= mul;
            else      val *= mul;
        } else {
            p = esave;
        }
    }
    if (endptr) *endptr = p;
    if (out) *out = neg ? -val : val;
    return true;
}

/* Forward declarations */
static void wb_json_escape(ig_str_buf_t *out, const char *s);
static void wb_set_comment_mode(ig_wb_t *wb, bool enabled);
static void wb_comments_rebuild_pins(ig_wb_t *wb);
static void wb_comments_position_pins(ig_wb_t *wb);
static void wb_comments_rebuild_drawer(ig_wb_t *wb);
static void wb_comments_open_thread(ig_wb_t *wb, uint32_t id);
static void wb_comments_close_thread(ig_wb_t *wb);
static void wb_comments_close_composer(ig_wb_t *wb);
static void wb_comments_set_drawer_open(ig_wb_t *wb, bool open);
static void wb_comments_update_pins_badge(ig_wb_t *wb);
static void wb_comments_sync_route(ig_wb_t *wb, bool force_rebuild);
static void wb_schedule_pin_sync(ig_wb_t *wb, bool force_rebuild, bool needs_layout, uint32_t jump_cid);
static void wb_ab_load(ig_wb_t *wb);
static bool wb_ab_save(const ig_wb_t *wb);
static void wb_ab_apply_saved(ig_wb_t *wb);
static void wb_ab_update_review_pill(ig_wb_t *wb);
static void wb_ab_position_diff_outlines(ig_wb_t *wb);
static void wb_ab_compute_diff(ig_wb_t *wb);
static void wb_ab_set_diff_visible(ig_wb_t *wb, bool visible);
static void wb_ab_scroll_to_active(ig_wb_t *wb);
static void wb_ab_schedule_sync(ig_wb_t *wb, bool want_diff, bool want_scroll, bool want_drawer);
static void wb_ab_jump_to(ig_wb_t *wb, uint32_t item_idx, int32_t opt_idx_or_neg1, bool open_review);
static void wb_ab_end_peek(ig_wb_t *wb);
static void wb_ab_toggle_review_sidebar(ig_wb_t *wb);
static int32_t wb_ab_resolve_id_or_idx(const ig_ctx_t *ctx, const char *tok);
static uint32_t wb_visible_shader_count(const ig_wb_t *wb);
static void wb_shaders_update_pill(ig_wb_t *wb);
static void wb_shader_set_isolated(ig_wb_t *wb, int32_t idx_or_neg1);
static int32_t wb_shader_resolve_token(const ig_ctx_t *ctx, const char *tok);
static WB_NOINLINE void wb_render_review_tab(ig_wb_t *wb, float list_max_h);
static void wb_on_drawer_tab_change(ig_ctx_t *ctx, int32_t idx, void *ud);
static WB_NOINLINE void wb_render_shaders_tab(ig_wb_t *wb, float list_max_h);
static void wb_on_shaders_btn(ig_ev_t *ev, void *ud);

/* ==================== Host Notification & Coordinate Helpers ==================== */

static void wb_notify_comments_changed(ig_wb_t *wb) {
    if (!wb || !wb->cfg.ops.on_comments_changed) return;
    uint32_t open_n = ig_wb_comment_open_count(wb);
    wb->cfg.ops.on_comments_changed(wb, open_n, wb->comment_count, wb->cfg.ud);
}

static void wb_notify_ab_changed(ig_wb_t *wb, uint32_t item_idx) {
    if (!wb || !wb->ctx || !wb->cfg.ops.on_ab_changed) return;
    ig_ab_item_info_t info;
    if (ig_ab_item_info(wb->ctx, item_idx, &info)) {
        wb->cfg.ops.on_ab_changed(wb, item_idx, info.selected_idx, info.picked_idx, wb->cfg.ud);
    } else {
        wb->cfg.ops.on_ab_changed(wb, item_idx, -1, -1, wb->cfg.ud);
    }
}

static ig_rect_t wb_overlay_bounds(const ig_wb_t *wb) {
    ig_rect_t r = { 0.0f, 0.0f, 960.0f, 680.0f };
    if (!wb || !wb->ctx) return r;
    if (ig_node_is_alive(wb->ctx, wb->root_box)) {
        ig_rect_t rr = ig_node_rect(wb->ctx, wb->root_box);
        if (rr.w > 1.0f && rr.h > 1.0f) return rr;
    }
    if (!ig_win_is_null(wb->win)) {
        float ww = 960.0f, wh = 680.0f;
        ig_win_size(wb->ctx, wb->win, &ww, &wh);
        r.w = ww;
        r.h = wh;
    }
    return r;
}

static ig_rect_t wb_stage_to_screen_rect(const ig_wb_t *wb, ig_rect_t r) {
    if (!wb || !wb->ctx || !wb->cfg.embedded || fabsf(wb->stage_zoom - 1.0f) <= 0.005f) {
        return r;
    }
    if (!ig_node_is_alive(wb->ctx, wb->stage_content)) return r;
    ig_rect_t cr = ig_node_rect(wb->ctx, wb->stage_content);
    float z = wb->stage_zoom;
    ig_rect_t out;
    out.x = cr.x + (r.x - cr.x) * z;
    out.y = cr.y + (r.y - cr.y) * z;
    out.w = r.w * z;
    out.h = r.h * z;
    return out;
}

