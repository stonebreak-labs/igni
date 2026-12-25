#ifndef IGNI_KEYMAP_H
#define IGNI_KEYMAP_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_components.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Unified Scoped Keymap & Command Registry (Pure ISO C11) ====================
 * Declare commands + portable keyboard chords ONCE in a scope-owned ig_keymap_t and
 * project them into hotkeys, tooltips, context menus, and the Ctrl+K Command Palette.
 * Lives in isolated src/core/ig_keymap.c: dead-code-stripped to 0 B when unused.
 */

typedef void (*ig_cmd_exec_fn)(ig_ctx_t *ctx, uint32_t id, void *ud);

typedef struct {
    uint32_t       id;           /* Required non-zero command ID (0 = menu separator) */
    const char    *category;     /* Optional palette category, e.g. "File", "View" */
    const char    *label;        /* Required human label, e.g. "Save Document" */
    const char    *chord;        /* Optional portable chord, e.g. "Ctrl+S", "Ctrl+Shift+P", "Alt+Up", "F2", "W", "?" */
    ig_icon_t      icon;         /* Optional vector icon for menus */
    ig_sig_t       disabled_sig; /* Optional reactive bool signal disabling command when true */
    bool           disabled;     /* Static disabled flag (false = enabled) */
    ig_cmd_exec_fn on_exec;      /* Callback invoked when executed via hotkey, menu, palette, or API */
    void          *ud;           /* User data forwarded to on_exec */
} ig_cmd_spec_t;

typedef struct ig_keymap ig_keymap_t;

/* Scope-owned keymap bound to a window (auto-disposed when current ig_scope_t disposes) */
ig_keymap_t *ig_keymap_create(ig_ctx_t *ctx, ig_win_t win);

/* Lazy per-window keymap service (auto-created on first call, auto-disposed with window) */
ig_keymap_t *ig_win_keymap(ig_ctx_t *ctx, ig_win_t win);

/* Register or replace a command by non-zero id (strings copied internally) */
bool         ig_keymap_add(ig_keymap_t *km, const ig_cmd_spec_t *spec);
bool         ig_keymap_remove(ig_keymap_t *km, uint32_t cmd_id);
void         ig_keymap_clear(ig_keymap_t *km);
uint32_t     ig_keymap_count(const ig_keymap_t *km);

/* Programmatically execute a command if present and enabled */
bool         ig_keymap_exec(ig_keymap_t *km, uint32_t cmd_id);

/* Parse a portable chord string into (ig_key_t / IG_KEY_CHAR+c, IG_MOD_* mask) */
bool         ig_keymap_parse_chord(const char *chord, uint32_t *out_key, uint32_t *out_mods);

/* Single-source-of-truth projections */
void         ig_keymap_sync_palette(ig_keymap_t *km);
const char  *ig_keymap_format_tooltip(const ig_keymap_t *km, uint32_t cmd_id, char *out, size_t cap);
uint32_t     ig_keymap_build_menu(ig_keymap_t *km, const uint32_t *cmd_ids, uint32_t count,
                                  ig_menu_item_t *out_items, uint32_t cap);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_KEYMAP_H */
