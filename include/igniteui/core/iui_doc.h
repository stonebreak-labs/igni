#ifndef IGNITE_UI_DOC_H
#define IGNITE_UI_DOC_H

#include "iui_types.h"
#include "iui_scene.h"
#include "iui_signal.h"
#include "iui_event.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Real Text & Document Engine (Pure ISO C11) ====================
 * Dynamic growable UTF-8 Gap Buffer (no 4 KB cap — supports megabyte documents cleanly),
 * incremental O(log L) line-offset index, full UTF-8 cursor/selection engine,
 * IME preedit composition, clipboard Cut/Copy/Paste, coalesced Undo/Redo,
 * and built-in pure-C11 syntax highlighting with WCAG 2.2 AA+ token contrast.
 */

typedef enum {
    IUI_LANG_NONE = 0,
    IUI_LANG_C11,
    IUI_LANG_JSON,
    IUI_LANG_SH
} iui_lang_t;

typedef struct {
    uint32_t line;      /* 0-based line index */
    uint32_t col_bytes; /* byte offset from line start */
    uint32_t col_chars; /* UTF-8 codepoint column from line start */
} iui_doc_loc_t;

/* Lifecycle (documents are tracked by generational iui_doc_t handle) */
iui_doc_t iui_doc_create(iui_ctx_t *ctx, const char *initial_utf8);
void      iui_doc_destroy(iui_ctx_t *ctx, iui_doc_t doc);
bool      iui_doc_is_alive(const iui_ctx_t *ctx, iui_doc_t doc);

/* Reactive version signal (i32) — bumps whenever content, cursor, selection, or preedit changes */
iui_sig_t iui_doc_version_sig(const iui_ctx_t *ctx, iui_doc_t doc);

/* Content queries & bulk edits */
uint32_t  iui_doc_len(const iui_ctx_t *ctx, iui_doc_t doc);
uint32_t  iui_doc_line_count(const iui_ctx_t *ctx, iui_doc_t doc);
bool      iui_doc_set_text(iui_ctx_t *ctx, iui_doc_t doc, const char *utf8, size_t len);
bool      iui_doc_get_text(const iui_ctx_t *ctx, iui_doc_t doc, iui_str_buf_t *out);
uint32_t  iui_doc_copy_range(const iui_ctx_t *ctx, iui_doc_t doc, uint32_t start, uint32_t len,
                             char *out_buf, uint32_t out_cap);

/* Line index queries */
bool          iui_doc_line_range(const iui_ctx_t *ctx, iui_doc_t doc, uint32_t line,
                                 uint32_t *out_start, uint32_t *out_end);
bool          iui_doc_line_copy(const iui_ctx_t *ctx, iui_doc_t doc, uint32_t line, iui_str_buf_t *out);
iui_doc_loc_t iui_doc_pos_to_loc(const iui_ctx_t *ctx, iui_doc_t doc, uint32_t byte_pos);
uint32_t      iui_doc_loc_to_pos(const iui_ctx_t *ctx, iui_doc_t doc, uint32_t line, uint32_t col_chars);

/* Direct edits (with coalesced undo recording) */
bool iui_doc_insert(iui_ctx_t *ctx, iui_doc_t doc, uint32_t pos, const char *utf8, uint32_t len, uint64_t time_ms);
bool iui_doc_delete(iui_ctx_t *ctx, iui_doc_t doc, uint32_t pos, uint32_t len, uint64_t time_ms);
bool iui_doc_insert_at_cursor(iui_ctx_t *ctx, iui_doc_t doc, const char *utf8, uint32_t len, uint64_t time_ms);
bool iui_doc_backspace(iui_ctx_t *ctx, iui_doc_t doc, bool word, uint64_t time_ms);
bool iui_doc_delete_forward(iui_ctx_t *ctx, iui_doc_t doc, bool word, uint64_t time_ms);

/* Cursor & Selection Engine */
uint32_t iui_doc_cursor(const iui_ctx_t *ctx, iui_doc_t doc);
uint32_t iui_doc_anchor(const iui_ctx_t *ctx, iui_doc_t doc);
bool     iui_doc_has_selection(const iui_ctx_t *ctx, iui_doc_t doc);
void     iui_doc_get_selection(const iui_ctx_t *ctx, iui_doc_t doc, uint32_t *out_lo, uint32_t *out_hi);
void     iui_doc_set_cursor(iui_ctx_t *ctx, iui_doc_t doc, uint32_t pos, bool extend_sel);
void     iui_doc_move_left(iui_ctx_t *ctx, iui_doc_t doc, bool word, bool extend_sel);
void     iui_doc_move_right(iui_ctx_t *ctx, iui_doc_t doc, bool word, bool extend_sel);
void     iui_doc_move_home(iui_ctx_t *ctx, iui_doc_t doc, bool doc_start, bool extend_sel);
void     iui_doc_move_end(iui_ctx_t *ctx, iui_doc_t doc, bool doc_end, bool extend_sel);
void     iui_doc_move_up(iui_ctx_t *ctx, iui_doc_t doc, bool extend_sel);
void     iui_doc_move_down(iui_ctx_t *ctx, iui_doc_t doc, bool extend_sel);
void     iui_doc_select_all(iui_ctx_t *ctx, iui_doc_t doc);
void     iui_doc_select_word_at(iui_ctx_t *ctx, iui_doc_t doc, uint32_t byte_pos);
void     iui_doc_select_line_at(iui_ctx_t *ctx, iui_doc_t doc, uint32_t byte_pos);

/* IME Preedit Composition */
void        iui_doc_set_preedit(iui_ctx_t *ctx, iui_doc_t doc, const char *utf8, uint32_t cursor_byte);
void        iui_doc_clear_preedit(iui_ctx_t *ctx, iui_doc_t doc);
bool        iui_doc_commit_preedit(iui_ctx_t *ctx, iui_doc_t doc, const char *utf8, uint64_t time_ms);
const char *iui_doc_preedit(const iui_ctx_t *ctx, iui_doc_t doc, uint32_t *out_cursor);

/* Clipboard Cut / Copy / Paste (uses backend vtable or portable core fallback) */
bool iui_doc_copy(iui_ctx_t *ctx, iui_doc_t doc);
bool iui_doc_cut(iui_ctx_t *ctx, iui_doc_t doc, uint64_t time_ms);
bool iui_doc_paste(iui_ctx_t *ctx, iui_doc_t doc, uint64_t time_ms);

/* Coalesced Growable Undo / Redo */
bool     iui_doc_undo(iui_ctx_t *ctx, iui_doc_t doc);
bool     iui_doc_redo(iui_ctx_t *ctx, iui_doc_t doc);
bool     iui_doc_can_undo(const iui_ctx_t *ctx, iui_doc_t doc);
bool     iui_doc_can_redo(const iui_ctx_t *ctx, iui_doc_t doc);
uint32_t iui_doc_undo_depth(const iui_ctx_t *ctx, iui_doc_t doc);

/* Pluggable Pure-C11 Syntax Highlighter (WCAG 2.2 AA+ token colors for Dark & Light themes)
 * Built-in languages: "c11" (IUI_LANG_C11), "json" (IUI_LANG_JSON),
 * and "sh" / "bash" / "shell" / "zsh" (IUI_LANG_SH).
 * Register additional languages cleanly via iui_syntax_register_lang().
 */
typedef uint32_t (*iui_syntax_fn)(const iui_tokens_t *tok,
                                  const char *line, uint32_t len,
                                  bool in_block_state, bool *out_in_block_state,
                                  iui_text_span_t *out_spans, uint32_t max_spans,
                                  void *ud);

bool     iui_syntax_register_lang(const char *name, iui_syntax_fn fn, void *ud);
uint32_t iui_syntax_highlight_line(const iui_tokens_t *tok, iui_lang_t lang,
                                   const char *line, uint32_t len,
                                   bool in_block_comment, bool *out_in_block_comment,
                                   iui_text_span_t *out_spans, uint32_t max_spans);
uint32_t iui_syntax_highlight_line_by_name(const iui_tokens_t *tok, const char *lang_name,
                                           const char *line, uint32_t len,
                                           bool in_block_state, bool *out_in_block_state,
                                           iui_text_span_t *out_spans, uint32_t max_spans);

/* ==================== Retained TextField & Code Editor Builders ==================== */

typedef void (*iui_text_change_fn)(iui_ctx_t *ctx, iui_doc_t doc, void *ud);

typedef struct {
    iui_doc_t          doc;          /* optional; auto-created if IUI_DOC_NULL */
    iui_sig_t          value_sig;    /* optional bidirectional str signal */
    const char        *placeholder;
    const char        *a11y_label;
    iui_len_t          w;
    bool               monospace;
    bool               disabled;
    iui_text_change_fn on_change;
    iui_text_change_fn on_submit;    /* invoked on Enter */
    void              *ud;
} iui_textfield_t;

typedef struct {
    iui_doc_t          doc;          /* optional; auto-created if IUI_DOC_NULL */
    iui_lang_t         lang;
    const char        *lang_name;    /* optional registered language name (e.g. "json", "rust") */
    bool               line_numbers;
    bool               read_only;
    bool               compact;      /* IDE-dense code scale (IUI_TYPE_CODE_SM), tighter line height & slimmer gutter */
    bool               flush;        /* radius=0, transparent bg for seamless embedding inside parent cards */
    bool               wrap;         /* soft-wrap long lines to editor width; continuation rows leave the line-number gutter blank */
    const char        *a11y_label;
    iui_len_t          w;
    iui_len_t          h;
    bool               fill;
    iui_text_change_fn on_change;
    void              *ud;
} iui_editor_t;

iui_node_t iui_build_textfield(iui_ctx_t *ctx, const iui_textfield_t *spec);
iui_node_t iui_build_code_editor(iui_ctx_t *ctx, const iui_editor_t *spec);

/* Query the iui_doc_t attached to a TextField or Code Editor node (for tooling/tests) */
iui_doc_t  iui_node_get_doc(const iui_ctx_t *ctx, iui_node_t node);

#define IUI_TEXTFIELD(...)   iui_build_textfield(_iui_ctx, (__VA_ARGS__))
#define IUI_CODE_EDITOR(...) iui_build_code_editor(_iui_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_DOC_H */
