#ifndef IGNI_DOC_H
#define IGNI_DOC_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Real Text & Document Engine (Pure ISO C11) ====================
 * Dynamic growable UTF-8 Gap Buffer (no 4 KB cap — supports megabyte documents cleanly),
 * incremental O(log L) line-offset index, full UTF-8 cursor/selection engine,
 * IME preedit composition, clipboard Cut/Copy/Paste, coalesced Undo/Redo,
 * and built-in pure-C11 syntax highlighting with WCAG 2.2 AA+ token contrast.
 */

enum {
    IG_LANG_NONE = 0,
    IG_LANG_C11,
    IG_LANG_JSON,
    IG_LANG_SH
};
typedef uint8_t ig_lang_t;

typedef struct {
    uint32_t line;      /* 0-based line index */
    uint32_t col_bytes; /* byte offset from line start */
    uint32_t col_chars; /* UTF-8 codepoint column from line start */
} ig_doc_loc_t;

/* Lifecycle (documents are tracked by generational ig_doc_t handle) */
ig_doc_t ig_doc_create(ig_ctx_t *ctx, const char *initial_utf8);
/* Scope-owned document: automatically destroyed when active mount scope disposes (0 leaks) */
ig_doc_t ig_doc_create_in_scope(ig_ctx_t *ctx, const char *initial_utf8);
static inline ig_doc_t ig_doc_create_scoped(ig_ctx_t *ctx, const char *initial_utf8) {
    return ig_doc_create_in_scope(ctx, initial_utf8);
}
void      ig_doc_destroy(ig_ctx_t *ctx, ig_doc_t doc);
bool      ig_doc_is_alive(const ig_ctx_t *ctx, ig_doc_t doc);

/* Reactive version signal (i32) — bumps whenever content, cursor, selection, or preedit changes */
ig_sig_t ig_doc_version_sig(const ig_ctx_t *ctx, ig_doc_t doc);

/* Content queries & bulk edits */
uint32_t  ig_doc_len(const ig_ctx_t *ctx, ig_doc_t doc);
uint32_t  ig_doc_line_count(const ig_ctx_t *ctx, ig_doc_t doc);
bool      ig_doc_set_text(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, size_t len);
bool      ig_doc_get_text(const ig_ctx_t *ctx, ig_doc_t doc, ig_str_buf_t *out);
uint32_t  ig_doc_copy_range(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t start, uint32_t len,
                             char *out_buf, uint32_t out_cap);

/* Line index queries */
bool          ig_doc_line_range(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t line,
                                 uint32_t *out_start, uint32_t *out_end);
bool          ig_doc_line_copy(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t line, ig_str_buf_t *out);
ig_doc_loc_t ig_doc_pos_to_loc(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t byte_pos);
uint32_t      ig_doc_loc_to_pos(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t line, uint32_t col_chars);

/* Direct edits (with coalesced undo recording) */
bool ig_doc_insert(ig_ctx_t *ctx, ig_doc_t doc, uint32_t pos, const char *utf8, uint32_t len, uint64_t time_ms);
bool ig_doc_delete(ig_ctx_t *ctx, ig_doc_t doc, uint32_t pos, uint32_t len, uint64_t time_ms);
bool ig_doc_insert_at_cursor(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, uint32_t len, uint64_t time_ms);
bool ig_doc_backspace(ig_ctx_t *ctx, ig_doc_t doc, bool word, uint64_t time_ms);
bool ig_doc_delete_forward(ig_ctx_t *ctx, ig_doc_t doc, bool word, uint64_t time_ms);
bool ig_doc_delete_surrounding(ig_ctx_t *ctx, ig_doc_t doc,
                               uint32_t before_bytes, uint32_t after_bytes, uint64_t time_ms);

/* Cursor & Selection Engine */
uint32_t ig_doc_cursor(const ig_ctx_t *ctx, ig_doc_t doc);
uint32_t ig_doc_anchor(const ig_ctx_t *ctx, ig_doc_t doc);
bool     ig_doc_has_selection(const ig_ctx_t *ctx, ig_doc_t doc);
void     ig_doc_get_selection(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t *out_lo, uint32_t *out_hi);
void     ig_doc_set_cursor(ig_ctx_t *ctx, ig_doc_t doc, uint32_t pos, bool extend_sel);
void     ig_doc_move_left(ig_ctx_t *ctx, ig_doc_t doc, bool word, bool extend_sel);
void     ig_doc_move_right(ig_ctx_t *ctx, ig_doc_t doc, bool word, bool extend_sel);
void     ig_doc_move_home(ig_ctx_t *ctx, ig_doc_t doc, bool doc_start, bool extend_sel);
void     ig_doc_move_end(ig_ctx_t *ctx, ig_doc_t doc, bool doc_end, bool extend_sel);
void     ig_doc_move_up(ig_ctx_t *ctx, ig_doc_t doc, bool extend_sel);
void     ig_doc_move_down(ig_ctx_t *ctx, ig_doc_t doc, bool extend_sel);
void     ig_doc_select_all(ig_ctx_t *ctx, ig_doc_t doc);
void     ig_doc_select_word_at(ig_ctx_t *ctx, ig_doc_t doc, uint32_t byte_pos);
void     ig_doc_select_line_at(ig_ctx_t *ctx, ig_doc_t doc, uint32_t byte_pos);

/* IME Preedit Composition */
void        ig_doc_set_preedit(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, uint32_t cursor_byte);
void        ig_doc_clear_preedit(ig_ctx_t *ctx, ig_doc_t doc);
bool        ig_doc_commit_preedit(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, uint64_t time_ms);
const char *ig_doc_preedit(const ig_ctx_t *ctx, ig_doc_t doc, uint32_t *out_cursor);

/* Clipboard Cut / Copy / Paste (uses backend vtable or portable core fallback) */
bool ig_doc_copy(ig_ctx_t *ctx, ig_doc_t doc);
bool ig_doc_cut(ig_ctx_t *ctx, ig_doc_t doc, uint64_t time_ms);
bool ig_doc_paste(ig_ctx_t *ctx, ig_doc_t doc, uint64_t time_ms);

/* Coalesced Growable Undo / Redo */
bool     ig_doc_undo(ig_ctx_t *ctx, ig_doc_t doc);
bool     ig_doc_redo(ig_ctx_t *ctx, ig_doc_t doc);
bool     ig_doc_can_undo(const ig_ctx_t *ctx, ig_doc_t doc);
bool     ig_doc_can_redo(const ig_ctx_t *ctx, ig_doc_t doc);
uint32_t ig_doc_undo_depth(const ig_ctx_t *ctx, ig_doc_t doc);

/* Pluggable Pure-C11 Syntax Highlighter (WCAG 2.2 AA+ token colors for Dark & Light themes)
 * Built-in languages: "c11" (IG_LANG_C11), "json" (IG_LANG_JSON),
 * and "sh" / "bash" / "shell" / "zsh" (IG_LANG_SH).
 * Register additional languages cleanly via ig_syntax_register_lang().
 */
typedef uint32_t (*ig_syntax_fn)(const ig_tokens_t *tok,
                                  const char *line, uint32_t len,
                                  bool in_block_state, bool *out_in_block_state,
                                  ig_text_span_t *out_spans, uint32_t max_spans,
                                  void *ud);

bool     ig_syntax_register_lang(const char *name, ig_syntax_fn fn, void *ud);
uint32_t ig_syntax_highlight_line(const ig_tokens_t *tok, ig_lang_t lang,
                                   const char *line, uint32_t len,
                                   bool in_block_comment, bool *out_in_block_comment,
                                   ig_text_span_t *out_spans, uint32_t max_spans);
uint32_t ig_syntax_highlight_line_by_name(const ig_tokens_t *tok, const char *lang_name,
                                           const char *line, uint32_t len,
                                           bool in_block_state, bool *out_in_block_state,
                                           ig_text_span_t *out_spans, uint32_t max_spans);

/* ==================== Retained TextField & Code Editor Builders ==================== */

typedef void (*ig_text_change_fn)(ig_ctx_t *ctx, ig_doc_t doc, void *ud);

typedef struct {
    ig_doc_t          doc;          /* optional; auto-created if IG_DOC_NULL */
    ig_sig_t          value_sig;    /* optional bidirectional str signal */
    const char        *placeholder;
    const char        *a11y_label;
    ig_len_t          w;
    bool               monospace;
    bool               disabled;
    ig_text_change_fn on_change;
    ig_text_change_fn on_submit;    /* invoked on Enter */
    uint32_t          debounce_ms;  /* 0 = synchronous on_change; >0 = coalesce on_change via scope timer */
    void              *ud;
} ig_textfield_t;

typedef struct {
    ig_doc_t          doc;          /* optional; auto-created if IG_DOC_NULL */
    ig_lang_t         lang;
    const char        *lang_name;    /* optional registered language name (e.g. "json", "rust") */
    bool               line_numbers;
    bool               read_only;
    bool               compact;      /* IDE-dense code scale (IG_TYPE_CODE_SM), tighter line height & slimmer gutter */
    bool               flush;        /* radius=0, transparent bg for seamless embedding inside parent cards */
    bool               wrap;         /* soft-wrap long lines to editor width; continuation rows leave the line-number gutter blank */
    const char        *a11y_label;
    ig_len_t          w;
    ig_len_t          h;
    bool               fill;
    ig_text_change_fn on_change;
    void              *ud;
} ig_editor_t;

ig_node_t ig_build_textfield(ig_ctx_t *ctx, const ig_textfield_t *spec);
ig_node_t ig_build_code_editor(ig_ctx_t *ctx, const ig_editor_t *spec);

/* Query the ig_doc_t attached to a TextField or Code Editor node (for tooling/tests) */
ig_doc_t  ig_node_get_doc(const ig_ctx_t *ctx, ig_node_t node);

#define IG_TEXTFIELD(...)   ig_build_textfield(_ig_ctx, (__VA_ARGS__))
#define IG_CODE_EDITOR(...) ig_build_code_editor(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_DOC_H */
