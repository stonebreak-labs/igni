#include "iui_app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const char *app_role_str(iui_focus_role_t r) {
    switch (r) {
        case IUI_ROLE_BUTTON:    return "button";
        case IUI_ROLE_TOGGLE:    return "toggle";
        case IUI_ROLE_TAB:       return "tab";
        case IUI_ROLE_SLIDER_H:  return "slider_h";
        case IUI_ROLE_SLIDER_V:  return "slider_v";
        case IUI_ROLE_LIST_ROW:  return "listitem";
        case IUI_ROLE_TEXTFIELD: return "textbox";
        case IUI_ROLE_ACCORDION: return "accordion";
        case IUI_ROLE_SELECT:    return "combobox";
        case IUI_ROLE_TABLE_ROW: return "row";
        case IUI_ROLE_CHECKBOX:  return "checkbox";
        case IUI_ROLE_RADIO:     return "radio";
        case IUI_ROLE_SWITCH:    return "switch";
        case IUI_ROLE_SPLITTER:  return "separator";
        case IUI_ROLE_TREE_ROW:  return "treeitem";
        case IUI_ROLE_MENU_ITEM: return "menuitem";
        case IUI_ROLE_TEXTAREA:  return "textarea";
        default:                 return "element";
    }
}

bool iui_app_core_init(iui_app_t *app, const iui_app_desc_t *desc,
                       const iui_text_measurer_t *measurer,
                       float init_w, float init_h, float scale) {
    if (!app || !desc) return false;
    memset(app, 0, sizeof(*app));
    app->desc = *desc;
    if (app->desc.width == 0u) app->desc.width = 960u;
    if (app->desc.height == 0u) app->desc.height = 640u;
    if (app->desc.min_width == 0u) app->desc.min_width = 300u;
    if (app->desc.min_height == 0u) app->desc.min_height = 240u;

    iui_theme_init_defaults(&app->theme, true);
    iui_tokens_build(&app->tok, &app->theme, NULL);
    iui_focus_init(&app->focus);
    iui_hints_init(&app->hints);
    iui_palette_init(&app->palette);
    iui_ui_state_init(&app->ui);

    app->measurer = measurer;
    app->mctx.measurer = measurer;
    app->mctx.scale = scale > 0.25f ? scale : 1.0f;

    float w = init_w > 1.0f ? init_w : (float)app->desc.width;
    float h = init_h > 1.0f ? init_h : (float)app->desc.height;
    if (!iui_clay_surface_init(&app->clay, w, h, &app->mctx)) {
        return false;
    }

    app->in.width = w;
    app->in.height = h;
    app->in.scale = app->mctx.scale;
    app->in.need_redraw = true;
    app->running = true;
    app->theme_dirty = true;

    if (app->desc.on_init) {
        app->desc.on_init(app);
    }
    return true;
}

void iui_app_core_destroy(iui_app_t *app) {
    if (!app) return;
    if (app->desc.on_destroy) {
        app->desc.on_destroy(app);
    }
    iui_clay_surface_destroy(&app->clay);
    app->running = false;
}

void iui_app_set_dark(iui_app_t *app, bool is_dark) {
    if (!app) return;
    iui_cli_opts_t tmp = { 0 };
    tmp.theme_mode = is_dark ? 1 : 2;
    tmp.font_size = app->theme.base_font_px;
    iui_cli_apply_theme(&app->theme, &tmp);
    app->theme_dirty = true;
    app->in.need_redraw = true;
}

void iui_app_set_font_size(iui_app_t *app, uint16_t px) {
    if (!app) return;
    if (px < 10u) px = 10u;
    if (px > 28u) px = 28u;
    iui_theme_recompute_scale(&app->theme, px, 0, 0, 0, 0, 0);
    app->theme_dirty = true;
    app->in.need_redraw = true;
}

void iui_app_set_accent(iui_app_t *app, iui_rgba_t accent) {
    if (!app) return;
    app->custom_accent = true;
    app->accent_override = accent;
    app->theme_dirty = true;
    app->in.need_redraw = true;
}

void iui_app_toast(iui_app_t *app, const char *msg, double duration_ms) {
    if (!app || !msg) return;
    double now = app->last_frame_ms > 0.0 ? app->last_frame_ms : iui_now_ms();
    iui_toast_show(&app->toast, msg, now, duration_ms);
    app->in.need_redraw = true;
}

void iui_app_on_resize(iui_app_t *app, float w, float h, float scale) {
    if (!app) return;
    if (w > 1.0f) app->in.width = w;
    if (h > 1.0f) app->in.height = h;
    if (scale > 0.25f) {
        app->in.scale = scale;
        app->mctx.scale = scale;
    }
    app->in.need_redraw = true;
}

void iui_app_on_pointer_motion(iui_app_t *app, float x, float y) {
    if (!app) return;
    app->in.ptr_x = x;
    app->in.ptr_y = y;
    app->in.need_redraw = true;
}

void iui_app_on_pointer_button(iui_app_t *app, uint32_t button_idx, bool pressed, double now_ms) {
    if (!app) return;
    if (button_idx == 0u) { /* Left button */
        if (pressed) {
            /* If Element Picker is active, clicking pins/unpins the inspected widget */
            if (app->ui.inspector.enabled && app->ui.inspector.elem_id != 0u) {
                app->ui.inspector.pinned = !app->ui.inspector.pinned;
                app->in.need_redraw = true;
                return;
            }
            float dx = app->in.ptr_x - app->in.last_click_x;
            float dy = app->in.ptr_y - app->in.last_click_y;
            bool dbl = (now_ms - app->in.last_click_ms < 360.0) && (dx * dx + dy * dy <= 36.0f);
            app->in.ptr_double_clicked = dbl;
            app->in.last_click_ms = dbl ? 0.0 : now_ms;
            app->in.last_click_x = app->in.ptr_x;
            app->in.last_click_y = app->in.ptr_y;
            app->in.ptr_down = true;
            app->in.ptr_pressed = true;
            iui_focus_on_pointer_down(&app->focus);
        } else {
            app->in.ptr_down = false;
            app->in.ptr_released = true;
        }
    } else if (button_idx == 2u || button_idx == 1u) { /* Right button (2 = web/standard, 1 = alt) */
        if (pressed) {
            app->in.ptr_right_down = true;
            app->in.ptr_right_pressed = true;
        } else {
            app->in.ptr_right_down = false;
            app->in.ptr_right_released = true;
        }
    }
    app->in.need_redraw = true;
}

void iui_app_on_scroll(iui_app_t *app, float dx, float dy) {
    if (!app) return;
    app->in.scroll_dx += dx;
    app->in.scroll_dy += dy;
    app->in.need_redraw = true;
}

bool iui_app_on_key(iui_app_t *app, const iui_key_event_t *ev, double now_ms) {
    if (!app || !ev || !ev->pressed) return false;
    bool ctrl  = (ev->mods & IUI_MOD_CTRL) != 0u;
    bool shift = (ev->mods & IUI_MOD_SHIFT) != 0u;
    bool alt   = (ev->mods & IUI_MOD_ALT) != 0u;
    bool in_tf = iui_focus_active_is_textfield(&app->focus);

    /* 1. Built-in Interactive Element Picker / Inspector (Ctrl+Shift+I) */
    if (ctrl && shift && !alt && ev->key == IUI_KEY_I && !ev->is_repeat) {
        app->ui.inspector.enabled = !app->ui.inspector.enabled;
        app->ui.inspector.pinned = false;
        app->in.need_redraw = true;
        return true;
    }
    if (app->ui.inspector.enabled && ev->key == IUI_KEY_ESC) {
        app->ui.inspector.enabled = false;
        app->ui.inspector.pinned = false;
        app->in.need_redraw = true;
        return true;
    }

    /* 2. Active Command Palette */
    if (app->palette.open) {
        uint32_t exec_id = 0u;
        if (iui_palette_handle_key(&app->palette, &app->focus, ev,
                                   app->clip.set_text ? &app->clip : NULL,
                                   now_ms, &exec_id)) {
            if (exec_id != 0u && app->desc.on_palette_cmd) {
                app->desc.on_palette_cmd(app, exec_id);
            }
            app->in.need_redraw = true;
            return true;
        }
    }

    /* 3. Active Vimium Hints */
    if (app->hints.active) {
        if (iui_hints_handle_key(&app->hints, &app->focus, ev)) {
            app->in.need_redraw = true;
            return true;
        }
    }

    /* 4. Universal triggers: Command Palette (Ctrl+K / ':') & Hints ('f' / Ctrl+J / Alt+F) */
    if (app->palette.cmd_count > 0u && iui_is_palette_trigger(ev, in_tf)) {
        iui_palette_open(&app->palette, &app->focus);
        app->in.need_redraw = true;
        return true;
    }
    if (iui_is_hints_trigger(ev, in_tf)) {
        if (iui_hints_open(&app->hints, &app->focus)) {
            app->in.need_redraw = true;
            return true;
        }
    }

    /* 5. Application custom key handler */
    if (app->desc.on_key && app->desc.on_key(app, ev)) {
        app->in.need_redraw = true;
        return true;
    }

    /* 6. Standard WCAG keyboard focus manager */
    if (iui_focus_handle_key(&app->focus, ev)) {
        app->in.need_redraw = true;
        return true;
    }

    return false;
}

static void app_update_inspector(iui_app_t *app) {
    iui_inspector_t *ins = &app->ui.inspector;
    if (!ins->enabled || ins->pinned) return;
    float px = app->in.ptr_x;
    float py = app->in.ptr_y;
    const iui_focus_item_t *best = NULL;
    float best_area = 1e18f;
    for (uint32_t i = 0; i < app->focus.item_count; i++) {
        const iui_focus_item_t *it = &app->focus.items[i];
        if (px >= it->x && px <= it->x + it->w && py >= it->y && py <= it->y + it->h) {
            float area = it->w * it->h;
            if (area < best_area && area > 1.0f) {
                best_area = area;
                best = it;
            }
        }
    }
    if (best) {
        ins->elem_id = best->id;
        ins->x = best->x;
        ins->y = best->y;
        ins->w = best->w;
        ins->h = best->h;
        ins->contrast = iui_wcag_contrast(app->tok.fg_primary, app->tok.surface_card);
        snprintf(ins->role, sizeof(ins->role), "%s", app_role_str(best->role));
        snprintf(ins->label, sizeof(ins->label), "%s", best->label);
        snprintf(ins->value, sizeof(ins->value), "%s", best->value);
        snprintf(ins->token_hint, sizeof(ins->token_hint),
                 "rem=%.0fpx rad=%.0fpx contrast=%.1f:1",
                 app->tok.rem, best->radius, ins->contrast);
    } else {
        ins->elem_id = 0u;
    }
}

static void app_emit_inspector_overlay(const iui_app_t *app, const iui_renderer_t *r) {
    const iui_inspector_t *ins = &app->ui.inspector;
    if (!ins->enabled || !r) return;
    float scale = app->in.scale > 0.25f ? app->in.scale : 1.0f;
    float full_clip[4] = { 0.0f, 0.0f, (float)r->width, (float)r->height };
    iui_renderer_begin_top_layer(r);

    iui_rgba_t hi_col = ins->pinned ? app->tok.success_fg : app->tok.accent_fg;
    if (ins->elem_id != 0u && ins->w > 0.5f && ins->h > 0.5f) {
        iui_emit_rounded_rect(r, true, scale, ins->x, ins->y, ins->w, ins->h,
                              app->tok.rad_sm, 2.0f,
                              iui_rgba_a(hi_col, 0.14f), hi_col, full_clip);
    }

    /* Floating inspector HUD pill */
    char line1[192], line2[256];
    if (ins->elem_id != 0u) {
        snprintf(line1, sizeof(line1), "%s[%.24s] \"%.48s\"  #%u",
                 ins->pinned ? "PINNED " : "INSPECT ", ins->role, ins->label, ins->elem_id);
        snprintf(line2, sizeof(line2), "%d,%d %dx%d  val=\"%.32s\"  %.80s",
                 (int)ins->x, (int)ins->y, (int)ins->w, (int)ins->h,
                 ins->value, ins->token_hint);
    } else {
        snprintf(line1, sizeof(line1), "IGNITE INSPECTOR (Ctrl+Shift+I)");
        snprintf(line2, sizeof(line2), "Hover any widget to inspect; click to pin");
    }

    float w1 = 0, h1 = 0, w2 = 0, h2 = 0;
    iui_measure_text_px(app->measurer, IUI_FONT_SEMIBOLD, app->theme.fs_small, scale, line1, &w1, &h1);
    iui_measure_text_px(app->measurer, IUI_FONT_REGULAR, app->theme.fs_caption, scale, line2, &w2, &h2);
    float bw = fmaxf(w1, w2) + 20.0f;
    float bh = h1 + h2 + 16.0f;
    float bx = 10.0f;
    float by = app->in.height - bh - 10.0f;
    if (ins->elem_id != 0u && ins->y > app->in.height * 0.55f) by = 10.0f;
    if (bx + bw > app->in.width - 10.0f) bw = fmaxf(140.0f, app->in.width - 20.0f);

    iui_emit_rounded_rect(r, true, scale, bx, by, bw, bh,
                          app->tok.rad_md, 1.5f,
                          app->tok.surface_popover, hi_col, full_clip);
    iui_emit_text_quads(r, scale, bx + 10.0f, by + 6.0f, bw - 20.0f, h1,
                        IUI_FONT_SEMIBOLD, (float)app->theme.fs_small,
                        hi_col, full_clip, line1, (int32_t)strlen(line1));
    iui_emit_text_quads(r, scale, bx + 10.0f, by + 8.0f + h1, bw - 20.0f, h2,
                        IUI_FONT_REGULAR, (float)app->theme.fs_caption,
                        app->tok.fg_secondary, full_clip, line2, (int32_t)strlen(line2));
}

bool iui_app_step_frame(iui_app_t *app, const iui_renderer_t *r, double now_ms) {
    if (!app || !app->clay.ctx) return false;
    if (app->theme_dirty) {
        iui_tokens_build(&app->tok, &app->theme,
                         app->custom_accent ? &app->accent_override : NULL);
        app->theme_dirty = false;
    }

    float dt = 0.0f;
    if (app->last_frame_ms > 0.0 && now_ms > app->last_frame_ms) {
        dt = (float)((now_ms - app->last_frame_ms) / 1000.0);
        if (dt > 0.05f) dt = 0.05f;
    }
    app->last_frame_ms = now_ms;

    iui_clay_surface_use(&app->clay);
    Clay_SetLayoutDimensions((Clay_Dimensions){ app->in.width, app->in.height });
    Clay_SetPointerState((Clay_Vector2){ app->in.ptr_x, app->in.ptr_y }, app->in.ptr_down);
    Clay_UpdateScrollContainers(false, (Clay_Vector2){ app->in.scroll_dx, app->in.scroll_dy },
                                dt > 0.0f ? dt : (1.0f / 60.0f));
    app->in.scroll_dx = 0.0f;
    app->in.scroll_dy = 0.0f;

    iui_ctx_t ctx = {
        .theme    = &app->theme,
        .tok      = &app->tok,
        .in       = &app->in,
        .focus    = &app->focus,
        .measurer = app->measurer,
        .arena    = &app->arena,
        .tip      = &app->tip,
        .draw     = &app->draw,
        .ui       = &app->ui,
    };

    iui_frame_begin(&ctx, dt);
    Clay_BeginLayout();

    if (app->desc.on_frame) {
        app->desc.on_frame(app, &ctx, app->in.width, app->in.height);
    }

    /* Universal framework overlays: Command Palette, Tooltip, Toast */
    if (app->palette.open) {
        uint32_t exec_id = 0u;
        iui_w_palette_overlay(&ctx, &app->palette,
                              app->in.width, app->in.height, &exec_id);
        if (exec_id != 0u && app->desc.on_palette_cmd) {
            app->desc.on_palette_cmd(app, exec_id);
        }
    }
    if (!app->palette.open && !app->ui.menu.open && !app->ui.inspector.enabled) {
        iui_w_tooltip_overlay(&ctx, app->in.width, app->in.height, app->in.width);
    }
    iui_w_toast_overlay(&ctx, &app->toast, app->in.width, app->in.height,
                        app->tok.space_lg, now_ms);

    app->last_cmds = Clay_EndLayout(dt > 0.0f ? dt : (1.0f / 60.0f));
    app->last_cmd_count = (uint32_t)app->last_cmds.length;

    bool animating = iui_frame_end(&ctx);
    if (iui_toast_is_visible(&app->toast, now_ms)) animating = true;
    app_update_inspector(app);
    if (app->ui.inspector.enabled) app->in.want_cursor = IUI_CURSOR_CROSSHAIR;

    if (r) {
        float scale = app->in.scale > 0.25f ? app->in.scale : 1.0f;
        iui_compile_opts_t copts = {
            .first_rect_is_bg = true,
            .auto_scrollbars  = true,
            .theme            = &app->theme,
            .draw_pool        = &app->draw,
        };
        iui_compile_clay_ex(r, scale, app->last_cmds, &copts);
        iui_focus_emit_ring(&app->focus, r, scale, app->tok.focus_ring, app->tok.focus_halo);
        if (app->hints.active) {
            iui_hints_emit_overlay(&app->hints, r, app->measurer, scale,
                                   app->in.width, app->in.height,
                                   app->tok.accent, app->tok.accent_on,
                                   app->tok.surface_popover, app->tok.fg_primary,
                                   app->tok.border_strong);
        }
        if (app->ui.dnd.dragging) {
            iui_dnd_emit_ghost(&app->ui.dnd, &app->in, r, app->measurer, scale,
                               (float)app->theme.fs_small,
                               app->tok.surface_popover, app->tok.fg_primary,
                               app->tok.accent_fg);
        }
        app_emit_inspector_overlay(app, r);
    }

    /* Consume one-shot pointer edges cleanly (prevents double-firing on next frame) */
    app->in.ptr_pressed = false;
    app->in.ptr_released = false;
    app->in.ptr_right_pressed = false;
    app->in.ptr_right_released = false;
    app->in.ptr_double_clicked = false;
    app->in.need_redraw = animating;
    return animating;
}

void iui_app_audit_last_frame(const iui_app_t *app, iui_audit_report_t *out) {
    if (!app || !out) return;
    iui_audit_frame(app->last_cmds, &app->focus, &app->draw, app->measurer,
                    &app->theme, app->in.width, app->in.height,
                    app->in.scale > 0.25f ? app->in.scale : 1.0f, out);
    iui_audit_check_ui_state(&app->ui, out);
}

int iui_app_inspector_json(const iui_app_t *app, char *buf, size_t cap) {
    if (!app || !buf || cap == 0u) return 0;
    const iui_inspector_t *ins = &app->ui.inspector;
    return snprintf(buf, cap,
        "{\"enabled\":%s,\"pinned\":%s,\"id\":%u,\"role\":\"%s\","
        "\"label\":\"%s\",\"value\":\"%s\",\"x\":%.1f,\"y\":%.1f,"
        "\"w\":%.1f,\"h\":%.1f,\"contrast\":%.2f,\"tokens\":\"%s\"}\n",
        ins->enabled ? "true" : "false",
        ins->pinned ? "true" : "false",
        ins->elem_id, ins->role, ins->label, ins->value,
        ins->x, ins->y, ins->w, ins->h, ins->contrast, ins->token_hint);
}
