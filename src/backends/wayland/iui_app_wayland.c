#define _GNU_SOURCE
#include <igniteui/igniteui.h>
#include <igniteui/backends/wayland/iui_wayland.h>
#include <igniteui/backends/vulkan/iui_vk.h>

#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "xdg-shell-client-protocol.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static volatile sig_atomic_t g_iui_sig_quit = 0;
static void iui_app_sig_handler(int sig) { (void)sig; g_iui_sig_quit = 1; }

typedef struct {
    iui_app_t          app;
    iui_wl_host_t      wl;
    iui_vk_t           vk;
    iui_text_atlas_t   atlas;
    iui_text_measurer_t measurer;
    bool               headless;
    bool               configured;
    bool               want_resize;
    uint32_t           pending_w;
    uint32_t           pending_h;
    float              frac_scale;

    struct wl_surface                  *surf;
    struct xdg_surface                 *xdg_surf;
    struct xdg_toplevel                *xdg_top;
    struct wp_viewport                 *viewport;
    struct wp_fractional_scale_v1      *frac_obj;
    struct wl_callback                 *frame_cb;

    int                ctl_fd;
    char               ctl_path[256];
} iui_wl_runner_t;

/* ==================== Control Socket Helpers (Live CLI Driver) ==================== */

static int ctl_server_open(const char *path) {
    if (!path || !path[0]) return -1;
    unlink(path);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(fd, 8) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void runner_render_frame(iui_wl_runner_t *rn, const char *png_out) {
    uint32_t pw = (uint32_t)fmaxf(1.0f, roundf(rn->app.in.width * rn->app.in.scale));
    uint32_t ph = (uint32_t)fmaxf(1.0f, roundf(rn->app.in.height * rn->app.in.scale));
    if (pw != rn->vk.width || ph != rn->vk.height) {
        iui_vk_create_targets(&rn->vk, pw, ph);
    }
    iui_vk_begin_batch(&rn->vk);
    iui_renderer_t r = iui_vk_renderer(&rn->vk, &rn->atlas, pw, ph);
    double now = iui_now_ms();
    iui_app_step_frame(&rn->app, &r, now);
    rn->app.last_quad_count = rn->vk.bg_quad_count + rn->vk.fg_quad_count + rn->vk.top_quad_count;
    float clear_rgba[4] = {
        rn->app.theme.bg_dark.r,
        rn->app.theme.bg_dark.g,
        rn->app.theme.bg_dark.b,
        rn->app.desc.transparent ? 0.0f : 1.0f,
    };
    iui_vk_render(&rn->vk, &rn->atlas, rn->app.in.scale, (float)(now / 1000.0),
                  clear_rgba, png_out);
}

static bool parse_key_spec(const char *spec, iui_key_event_t *ev) {
    memset(ev, 0, sizeof(*ev));
    ev->pressed = true;
    char copy[128];
    snprintf(copy, sizeof(copy), "%s", spec ? spec : "");
    char *tok = copy;
    char *last = copy;
    while (tok && *tok) {
        char *plus = strchr(tok, '+');
        if (plus) *plus = '\0';
        for (char *p = tok; *p; p++) *p = (char)tolower((unsigned char)*p);
        if (strcmp(tok, "ctrl") == 0)       ev->mods |= IUI_MOD_CTRL;
        else if (strcmp(tok, "shift") == 0) ev->mods |= IUI_MOD_SHIFT;
        else if (strcmp(tok, "alt") == 0)   ev->mods |= IUI_MOD_ALT;
        else if (strcmp(tok, "super") == 0) ev->mods |= IUI_MOD_SUPER;
        else last = tok;
        tok = plus ? (plus + 1) : NULL;
    }
    if (strcmp(last, "tab") == 0)         ev->key = IUI_KEY_TAB;
    else if (strcmp(last, "enter") == 0)  ev->key = IUI_KEY_ENTER;
    else if (strcmp(last, "space") == 0) { ev->key = IUI_KEY_SPACE; ev->text[0] = ' '; ev->text_len = 1; }
    else if (strcmp(last, "esc") == 0 || strcmp(last, "escape") == 0) ev->key = IUI_KEY_ESC;
    else if (strcmp(last, "backspace") == 0) ev->key = IUI_KEY_BACKSPACE;
    else if (strcmp(last, "delete") == 0) ev->key = IUI_KEY_DELETE;
    else if (strcmp(last, "left") == 0)   ev->key = IUI_KEY_LEFT;
    else if (strcmp(last, "right") == 0)  ev->key = IUI_KEY_RIGHT;
    else if (strcmp(last, "up") == 0)     ev->key = IUI_KEY_UP;
    else if (strcmp(last, "down") == 0)   ev->key = IUI_KEY_DOWN;
    else if (strcmp(last, "home") == 0)   ev->key = IUI_KEY_HOME;
    else if (strcmp(last, "end") == 0)    ev->key = IUI_KEY_END;
    else if (strlen(last) == 1 && last[0] >= 'a' && last[0] <= 'z') {
        ev->key = (iui_key_t)(IUI_KEY_A + (last[0] - 'a'));
        if ((ev->mods & (IUI_MOD_CTRL | IUI_MOD_ALT | IUI_MOD_SUPER)) == 0u) {
            ev->text[0] = (ev->mods & IUI_MOD_SHIFT) ? (char)toupper((unsigned char)last[0]) : last[0];
            ev->text_len = 1;
        }
    } else if (strlen(last) == 1 && last[0] >= '0' && last[0] <= '9') {
        ev->key = (iui_key_t)(IUI_KEY_0 + (last[0] - '0'));
        if ((ev->mods & (IUI_MOD_CTRL | IUI_MOD_ALT | IUI_MOD_SUPER)) == 0u) {
            ev->text[0] = last[0];
            ev->text_len = 1;
        }
    } else if (strcmp(last, ":") == 0) {
        ev->key = IUI_KEY_SEMICOLON;
        ev->mods |= IUI_MOD_SHIFT;
        ev->text[0] = ':';
        ev->text_len = 1;
    } else {
        return false;
    }
    return true;
}

static void ctl_handle_line(iui_wl_runner_t *rn, int cfd, const char *line) {
    char cmd[64] = { 0 };
    if (sscanf(line, "%63s", cmd) != 1) return;
    FILE *fp = fdopen(dup(cfd), "w");
    if (!fp) return;

    if (strcmp(cmd, "ping") == 0) {
        fprintf(fp, "{\"ok\":true}\n");
    } else if (strcmp(cmd, "state") == 0) {
        fprintf(fp,
            "{\"ok\":true,\"width\":%.0f,\"height\":%.0f,\"scale\":%.2f,"
            "\"dark\":%s,\"font_size\":%u,\"cmds\":%u,\"quads\":%u,"
            "\"focused_id\":%u,\"focus_count\":%u,\"inspector\":%s}\n",
            rn->app.in.width, rn->app.in.height, rn->app.in.scale,
            rn->app.theme.is_dark ? "true" : "false",
            (unsigned)rn->app.theme.base_font_px,
            rn->app.last_cmd_count, rn->app.last_quad_count,
            rn->app.focus.focused_id, rn->app.focus.item_count,
            rn->app.ui.inspector.enabled ? "true" : "false");
    } else if (strcmp(cmd, "tree") == 0) {
        runner_render_frame(rn, NULL);
        iui_audit_dump_tree_json(&rn->app.focus, rn->app.in.width, rn->app.in.height, fp);
    } else if (strcmp(cmd, "audit") == 0) {
        runner_render_frame(rn, NULL);
        iui_audit_report_t rep;
        iui_app_audit_last_frame(&rn->app, &rep);
        iui_audit_print_json(&rep, rn->app.in.width, rn->app.in.height,
                             rn->app.theme.base_font_px, rn->app.theme.is_dark, fp);
    } else if (strcmp(cmd, "inspect") == 0) {
        runner_render_frame(rn, NULL);
        char jb[1024];
        iui_app_inspector_json(&rn->app, jb, sizeof(jb));
        fputs(jb, fp);
    } else if (strcmp(cmd, "hover") == 0) {
        float x = 0, y = 0;
        if (sscanf(line, "%*s %f %f", &x, &y) == 2) {
            iui_app_on_pointer_motion(&rn->app, x, y);
            runner_render_frame(rn, NULL);
            fprintf(fp, "{\"ok\":true,\"x\":%.1f,\"y\":%.1f}\n", x, y);
        } else {
            fprintf(fp, "{\"ok\":false,\"error\":\"usage: hover x y\"}\n");
        }
    } else if (strcmp(cmd, "click") == 0 || strcmp(cmd, "rclick") == 0 || strcmp(cmd, "dblclick") == 0) {
        float x = 0, y = 0;
        if (sscanf(line, "%*s %f %f", &x, &y) == 2) {
            uint32_t btn = (strcmp(cmd, "rclick") == 0) ? 2u : 0u;
            int clicks = (strcmp(cmd, "dblclick") == 0) ? 2 : 1;
            double t = iui_now_ms();
            for (int c = 0; c < clicks; c++) {
                iui_app_on_pointer_motion(&rn->app, x, y);
                runner_render_frame(rn, NULL);
                iui_app_on_pointer_button(&rn->app, btn, true, t + c * 80.0);
                runner_render_frame(rn, NULL);
                iui_app_on_pointer_button(&rn->app, btn, false, t + c * 80.0 + 30.0);
                runner_render_frame(rn, NULL);
            }
            fprintf(fp, "{\"ok\":true,\"x\":%.1f,\"y\":%.1f}\n", x, y);
        } else {
            fprintf(fp, "{\"ok\":false,\"error\":\"usage: click x y\"}\n");
        }
    } else if (strcmp(cmd, "click-label") == 0) {
        const char *needle = line + strlen(cmd);
        while (*needle == ' ') needle++;
        char q[128];
        snprintf(q, sizeof(q), "%s", needle);
        size_t ql = strlen(q);
        while (ql > 0 && (q[ql - 1] == '\n' || q[ql - 1] == '\r')) q[--ql] = '\0';
        runner_render_frame(rn, NULL);
        const iui_focus_item_t *hit = NULL;
        for (uint32_t i = 0; i < rn->app.focus.item_count; i++) {
            if (strcasestr(rn->app.focus.items[i].label, q) != NULL) {
                hit = &rn->app.focus.items[i];
                break;
            }
        }
        if (hit) {
            float cx = hit->x + hit->w * 0.5f;
            float cy = hit->y + hit->h * 0.5f;
            double t = iui_now_ms();
            iui_app_on_pointer_motion(&rn->app, cx, cy);
            runner_render_frame(rn, NULL);
            iui_app_on_pointer_button(&rn->app, 0u, true, t);
            runner_render_frame(rn, NULL);
            iui_app_on_pointer_button(&rn->app, 0u, false, t + 20.0);
            runner_render_frame(rn, NULL);
            fprintf(fp, "{\"ok\":true,\"id\":%u,\"label\":\"%s\",\"x\":%.1f,\"y\":%.1f}\n",
                    hit->id, hit->label, cx, cy);
        } else {
            fprintf(fp, "{\"ok\":false,\"error\":\"label not found\",\"query\":\"%s\"}\n", q);
        }
    } else if (strcmp(cmd, "drag") == 0) {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        int steps = 8;
        if (sscanf(line, "%*s %f %f %f %f %d", &x0, &y0, &x1, &y1, &steps) >= 4) {
            if (steps < 2) steps = 2;
            if (steps > 60) steps = 60;
            double t = iui_now_ms();
            iui_app_on_pointer_motion(&rn->app, x0, y0);
            runner_render_frame(rn, NULL);
            iui_app_on_pointer_button(&rn->app, 0u, true, t);
            runner_render_frame(rn, NULL);
            for (int s = 1; s <= steps; s++) {
                float u = (float)s / (float)steps;
                iui_app_on_pointer_motion(&rn->app, x0 + (x1 - x0) * u, y0 + (y1 - y0) * u);
                runner_render_frame(rn, NULL);
            }
            iui_app_on_pointer_button(&rn->app, 0u, false, t + 100.0);
            runner_render_frame(rn, NULL);
            fprintf(fp, "{\"ok\":true}\n");
        } else {
            fprintf(fp, "{\"ok\":false,\"error\":\"usage: drag x0 y0 x1 y1 [steps]\"}\n");
        }
    } else if (strcmp(cmd, "scroll") == 0) {
        float x = 0, y = 0, dx = 0, dy = 0;
        if (sscanf(line, "%*s %f %f %f %f", &x, &y, &dx, &dy) == 4) {
            iui_app_on_pointer_motion(&rn->app, x, y);
            iui_app_on_scroll(&rn->app, dx, dy);
            runner_render_frame(rn, NULL);
            runner_render_frame(rn, NULL);
            fprintf(fp, "{\"ok\":true}\n");
        } else {
            fprintf(fp, "{\"ok\":false,\"error\":\"usage: scroll x y dx dy\"}\n");
        }
    } else if (strcmp(cmd, "key") == 0) {
        char spec[128] = { 0 };
        if (sscanf(line, "%*s %127s", spec) == 1) {
            iui_key_event_t ev;
            if (parse_key_spec(spec, &ev)) {
                iui_app_on_key(&rn->app, &ev, iui_now_ms());
                runner_render_frame(rn, NULL);
                runner_render_frame(rn, NULL);
                fprintf(fp, "{\"ok\":true,\"focused_id\":%u}\n", rn->app.focus.focused_id);
            } else {
                fprintf(fp, "{\"ok\":false,\"error\":\"unknown key\",\"spec\":\"%s\"}\n", spec);
            }
        }
    } else if (strcmp(cmd, "type") == 0) {
        const char *txt = line + strlen(cmd);
        if (*txt == ' ') txt++;
        size_t tl = strlen(txt);
        while (tl > 0 && (txt[tl - 1] == '\n' || txt[tl - 1] == '\r')) tl--;
        double t = iui_now_ms();
        for (size_t i = 0; i < tl; i++) {
            iui_key_event_t ev;
            memset(&ev, 0, sizeof(ev));
            ev.pressed = true;
            ev.text[0] = txt[i];
            ev.text_len = 1;
            if (txt[i] == ' ') ev.key = IUI_KEY_SPACE;
            else if (txt[i] == '\n') ev.key = IUI_KEY_ENTER;
            else if (txt[i] >= 'a' && txt[i] <= 'z') ev.key = (iui_key_t)(IUI_KEY_A + (txt[i] - 'a'));
            else if (txt[i] >= 'A' && txt[i] <= 'Z') { ev.key = (iui_key_t)(IUI_KEY_A + (txt[i] - 'A')); ev.mods = IUI_MOD_SHIFT; }
            else if (txt[i] >= '0' && txt[i] <= '9') ev.key = (iui_key_t)(IUI_KEY_0 + (txt[i] - '0'));
            iui_app_on_key(&rn->app, &ev, t + (double)i);
        }
        runner_render_frame(rn, NULL);
        runner_render_frame(rn, NULL);
        fprintf(fp, "{\"ok\":true,\"typed\":%zu}\n", tl);
    } else if (strcmp(cmd, "resize") == 0) {
        float w = 0, h = 0;
        if (sscanf(line, "%*s %f %f", &w, &h) == 2 && w >= 120.0f && h >= 120.0f) {
            iui_app_on_resize(&rn->app, w, h, rn->app.in.scale);
            runner_render_frame(rn, NULL);
            runner_render_frame(rn, NULL);
            fprintf(fp, "{\"ok\":true,\"width\":%.0f,\"height\":%.0f}\n", w, h);
        } else {
            fprintf(fp, "{\"ok\":false,\"error\":\"usage: resize w h\"}\n");
        }
    } else if (strcmp(cmd, "theme") == 0) {
        char mode[32] = { 0 };
        if (sscanf(line, "%*s %31s", mode) == 1) {
            iui_app_set_dark(&rn->app, strcmp(mode, "light") != 0);
            runner_render_frame(rn, NULL);
            fprintf(fp, "{\"ok\":true,\"dark\":%s}\n", rn->app.theme.is_dark ? "true" : "false");
        }
    } else if (strcmp(cmd, "font") == 0) {
        int px = 14;
        if (sscanf(line, "%*s %d", &px) == 1) {
            iui_app_set_font_size(&rn->app, (uint16_t)px);
            runner_render_frame(rn, NULL);
            fprintf(fp, "{\"ok\":true,\"font_size\":%u}\n", (unsigned)rn->app.theme.base_font_px);
        }
    } else if (strcmp(cmd, "screenshot") == 0) {
        char path[256] = { 0 };
        if (sscanf(line, "%*s %255s", path) == 1) {
            if (rn->headless) {
                runner_render_frame(rn, path);
                fprintf(fp, "{\"ok\":true,\"path\":\"%s\"}\n", path);
            } else {
                fprintf(fp, "{\"ok\":false,\"error\":\"screenshot requires --headless mode\"}\n");
            }
        }
    } else if (strcmp(cmd, "quit") == 0) {
        rn->app.running = false;
        fprintf(fp, "{\"ok\":true}\n");
    } else {
        fprintf(fp, "{\"ok\":false,\"error\":\"unknown command\",\"cmd\":\"%s\"}\n", cmd);
    }

    fflush(fp);
    fclose(fp);
}

static void ctl_poll_accept(iui_wl_runner_t *rn) {
    if (rn->ctl_fd < 0) return;
    for (;;) {
        int cfd = accept4(rn->ctl_fd, NULL, NULL, SOCK_CLOEXEC);
        if (cfd < 0) break;
        char buf[1024];
        ssize_t n = read(cfd, buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            ctl_handle_line(rn, cfd, buf);
        }
        close(cfd);
    }
}

/* ==================== Wayland Callbacks ==================== */

static void wl_on_ptr_enter(void *ud, struct wl_surface *s, float x, float y) {
    (void)s;
    iui_wl_runner_t *rn = (iui_wl_runner_t *)ud;
    iui_app_on_pointer_motion(&rn->app, x, y);
}

static void wl_on_ptr_motion(void *ud, float x, float y) {
    iui_wl_runner_t *rn = (iui_wl_runner_t *)ud;
    iui_app_on_pointer_motion(&rn->app, x, y);
}

static void wl_on_ptr_button(void *ud, uint32_t btn, bool pressed) {
    iui_wl_runner_t *rn = (iui_wl_runner_t *)ud;
    uint32_t idx = (btn == BTN_LEFT) ? 0u : ((btn == BTN_RIGHT) ? 2u : 1u);
    iui_app_on_pointer_button(&rn->app, idx, pressed, iui_now_ms());
}

static void wl_on_ptr_axis(void *ud, uint32_t axis, float value) {
    iui_wl_runner_t *rn = (iui_wl_runner_t *)ud;
    if (axis == 0u) iui_app_on_scroll(&rn->app, 0.0f, -value * 2.5f);
    else            iui_app_on_scroll(&rn->app, -value * 2.5f, 0.0f);
}

static void wl_on_key_event(void *ud, const iui_key_event_t *ev) {
    iui_wl_runner_t *rn = (iui_wl_runner_t *)ud;
    iui_app_on_key(&rn->app, ev, iui_now_ms());
}

static void xdg_surf_configure(void *ud, struct xdg_surface *xs, uint32_t serial) {
    iui_wl_runner_t *rn = (iui_wl_runner_t *)ud;
    xdg_surface_ack_configure(xs, serial);
    rn->configured = true;
    if (rn->want_resize && rn->pending_w >= 120u && rn->pending_h >= 120u) {
        iui_app_on_resize(&rn->app, (float)rn->pending_w, (float)rn->pending_h, rn->frac_scale);
        rn->want_resize = false;
    }
    rn->app.in.need_redraw = true;
}

static const struct xdg_surface_listener k_xdg_surf_l = { .configure = xdg_surf_configure };

static void xdg_top_configure(void *ud, struct xdg_toplevel *xt, int32_t w, int32_t h, struct wl_array *st) {
    (void)xt; (void)st;
    iui_wl_runner_t *rn = (iui_wl_runner_t *)ud;
    if (w > 0 && h > 0) {
        rn->pending_w = (uint32_t)w;
        rn->pending_h = (uint32_t)h;
        rn->want_resize = true;
    }
}

static void xdg_top_close(void *ud, struct xdg_toplevel *xt) {
    (void)xt;
    ((iui_wl_runner_t *)ud)->app.running = false;
}

static const struct xdg_toplevel_listener k_xdg_top_l = {
    .configure = xdg_top_configure,
    .close     = xdg_top_close,
};

static void frac_scale_cb(void *ud, struct wp_fractional_scale_v1 *fs, uint32_t scale120) {
    (void)fs;
    iui_wl_runner_t *rn = (iui_wl_runner_t *)ud;
    float sc = (float)scale120 / 120.0f;
    if (sc < 0.5f) sc = 1.0f;
    rn->frac_scale = sc;
    iui_app_on_resize(&rn->app, rn->app.in.width, rn->app.in.height, sc);
}

static const struct wp_fractional_scale_v1_listener k_frac_l = {
    .preferred_scale = frac_scale_cb,
};

/* ==================== Public Entry Point ==================== */

int iui_app_run(const iui_app_desc_t *desc, int argc, char **argv) {
    if (!desc) return 1;
    iui_wl_runner_t *rn = (iui_wl_runner_t *)calloc(1, sizeof(*rn));
    if (!rn) return 1;
    rn->ctl_fd = -1;
    rn->frac_scale = 1.0f;

    iui_cli_opts_t cli;
    iui_cli_parse(&cli, argc, argv);

    bool force_headless = false;
    const char *ctl_sock = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0) {
            force_headless = true;
        } else if (strcmp(argv[i], "--ctl-sock") == 0 && i + 1 < argc) {
            ctl_sock = argv[++i];
        }
    }

    bool one_shot = (cli.audit_layout || cli.audit_json || cli.dump_tree || cli.render_png != NULL);
    rn->headless = one_shot || force_headless;

    uint32_t init_w = cli.width  > 0u ? cli.width  : (desc->width  ? desc->width  : 960u);
    uint32_t init_h = cli.height > 0u ? cli.height : (desc->height ? desc->height : 640u);

    if (!iui_text_atlas_init(&rn->atlas)) {
        fprintf(stderr, "[ignite-ui] failed to initialize FreeType/HarfBuzz text atlas\n");
        free(rn);
        return 1;
    }
    rn->measurer = iui_text_atlas_measurer(&rn->atlas);

    if (!iui_app_core_init(&rn->app, desc, &rn->measurer, (float)init_w, (float)init_h, 1.0f)) {
        iui_text_atlas_destroy(&rn->atlas);
        free(rn);
        return 1;
    }
    rn->app.cli = cli;
    iui_cli_apply_theme(&rn->app.theme, &cli);
    rn->app.theme_dirty = true;

    signal(SIGINT, iui_app_sig_handler);
    signal(SIGTERM, iui_app_sig_handler);
    signal(SIGPIPE, SIG_IGN);

    if (ctl_sock) {
        rn->ctl_fd = ctl_server_open(ctl_sock);
        snprintf(rn->ctl_path, sizeof(rn->ctl_path), "%s", ctl_sock);
    }

    if (rn->headless) {
        if (!iui_vk_init_ex(&rn->vk, NULL, NULL, true, init_w, init_h,
                            desc->app_id ? desc->app_id : "ignite-ui")) {
            fprintf(stderr, "[ignite-ui] failed to initialize headless Vulkan\n");
            iui_app_core_destroy(&rn->app);
            iui_text_atlas_destroy(&rn->atlas);
            free(rn);
            return 1;
        }
        iui_vk_set_text_atlas(&rn->vk, &rn->atlas);

        /* Two settled frames so Clay bounding boxes & focus geometries stabilize */
        runner_render_frame(rn, NULL);
        runner_render_frame(rn, cli.render_png);

        int rc = 0;
        if (cli.dump_tree) {
            iui_audit_dump_tree_json(&rn->app.focus, rn->app.in.width, rn->app.in.height, stdout);
        }
        if (cli.audit_layout || cli.audit_json) {
            iui_audit_report_t rep;
            iui_app_audit_last_frame(&rn->app, &rep);
            if (cli.audit_json) {
                iui_audit_print_json(&rep, rn->app.in.width, rn->app.in.height,
                                     rn->app.theme.base_font_px, rn->app.theme.is_dark, stdout);
            } else {
                iui_audit_print_text(&rep, stdout);
            }
            if (rep.issue_count > 0u) rc = 1;
        }

        /* Persistent interactive headless control loop when --headless --ctl-sock is used */
        if (force_headless && rn->ctl_fd >= 0 && !one_shot) {
            while (rn->app.running && !g_iui_sig_quit) {
                struct pollfd pfd = { .fd = rn->ctl_fd, .events = POLLIN };
                if (poll(&pfd, 1, 100) > 0 && (pfd.revents & POLLIN)) {
                    ctl_poll_accept(rn);
                }
            }
        }

        if (rn->ctl_fd >= 0) { close(rn->ctl_fd); unlink(rn->ctl_path); }
        iui_vk_destroy(&rn->vk);
        iui_app_core_destroy(&rn->app);
        iui_text_atlas_destroy(&rn->atlas);
        free(rn);
        return rc;
    }

    /* Live Wayland + Vulkan windowing */
    iui_wl_callbacks_t cbs = {
        .on_ptr_enter  = wl_on_ptr_enter,
        .on_ptr_motion = wl_on_ptr_motion,
        .on_ptr_button = wl_on_ptr_button,
        .on_ptr_axis   = wl_on_ptr_axis,
        .on_key_event  = wl_on_key_event,
    };
    if (!iui_wl_host_connect(&rn->wl, &cbs, rn)) {
        fprintf(stderr, "[ignite-ui] failed to connect to Wayland display\n");
        iui_app_core_destroy(&rn->app);
        iui_text_atlas_destroy(&rn->atlas);
        free(rn);
        return 1;
    }
    rn->app.clip = iui_wl_host_clipboard_ops(&rn->wl);

    rn->surf = wl_compositor_create_surface(rn->wl.comp);
    rn->xdg_surf = xdg_wm_base_get_xdg_surface(rn->wl.xdg_base, rn->surf);
    xdg_surface_add_listener(rn->xdg_surf, &k_xdg_surf_l, rn);
    rn->xdg_top = xdg_surface_get_toplevel(rn->xdg_surf);
    xdg_toplevel_add_listener(rn->xdg_top, &k_xdg_top_l, rn);
    xdg_toplevel_set_title(rn->xdg_top, desc->title ? desc->title : "Ignite UI");
    xdg_toplevel_set_app_id(rn->xdg_top, desc->app_id ? desc->app_id : "ignite-ui");
    xdg_toplevel_set_min_size(rn->xdg_top, (int32_t)rn->app.desc.min_width, (int32_t)rn->app.desc.min_height);
    if (rn->wl.viewporter) {
        rn->viewport = wp_viewporter_get_viewport(rn->wl.viewporter, rn->surf);
    }
    if (rn->wl.frac_mgr) {
        rn->frac_obj = wp_fractional_scale_manager_v1_get_fractional_scale(rn->wl.frac_mgr, rn->surf);
        wp_fractional_scale_v1_add_listener(rn->frac_obj, &k_frac_l, rn);
    }
    wl_surface_commit(rn->surf);
    wl_display_roundtrip(rn->wl.dpy);

    uint32_t phys_w = (uint32_t)fmaxf(1.0f, roundf(rn->app.in.width * rn->app.in.scale));
    uint32_t phys_h = (uint32_t)fmaxf(1.0f, roundf(rn->app.in.height * rn->app.in.scale));
    if (!iui_vk_init_ex(&rn->vk, rn->wl.dpy, rn->surf, false, phys_w, phys_h,
                        desc->app_id ? desc->app_id : "ignite-ui")) {
        fprintf(stderr, "[ignite-ui] failed to initialize Vulkan swapchain\n");
        iui_wl_host_destroy(&rn->wl);
        iui_app_core_destroy(&rn->app);
        iui_text_atlas_destroy(&rn->atlas);
        free(rn);
        return 1;
    }
    iui_vk_set_text_atlas(&rn->vk, &rn->atlas);

    while (rn->app.running && !g_iui_sig_quit) {
        while (wl_display_prepare_read(rn->wl.dpy) != 0) {
            wl_display_dispatch_pending(rn->wl.dpy);
        }
        wl_display_flush(rn->wl.dpy);

        struct pollfd pfds[3];
        int nfds = 0;
        pfds[nfds++] = (struct pollfd){ .fd = wl_display_get_fd(rn->wl.dpy), .events = POLLIN };
        int rep_fd = iui_wl_host_repeat_fd(&rn->wl);
        int rep_idx = -1, ctl_idx = -1;
        if (rep_fd >= 0) { rep_idx = nfds; pfds[nfds++] = (struct pollfd){ .fd = rep_fd, .events = POLLIN }; }
        if (rn->ctl_fd >= 0) { ctl_idx = nfds; pfds[nfds++] = (struct pollfd){ .fd = rn->ctl_fd, .events = POLLIN }; }

        int timeout_ms = rn->app.in.need_redraw ? 8 : -1;
        int pr = poll(pfds, (nfds_t)nfds, timeout_ms);
        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            wl_display_read_events(rn->wl.dpy);
            wl_display_dispatch_pending(rn->wl.dpy);
        } else {
            wl_display_cancel_read(rn->wl.dpy);
        }
        if (rep_idx >= 0 && pr > 0 && (pfds[rep_idx].revents & POLLIN)) {
            iui_wl_host_handle_repeat(&rn->wl);
        }
        if (ctl_idx >= 0 && pr > 0 && (pfds[ctl_idx].revents & POLLIN)) {
            ctl_poll_accept(rn);
        }

        if (rn->configured && rn->app.in.need_redraw) {
            if (rn->viewport) {
                wp_viewport_set_destination(rn->viewport,
                                            (int32_t)roundf(rn->app.in.width),
                                            (int32_t)roundf(rn->app.in.height));
            }
            runner_render_frame(rn, NULL);
            iui_wl_host_apply_cursor(&rn->wl, rn->app.in.want_cursor);
            wl_display_flush(rn->wl.dpy);
        }
    }

    if (rn->ctl_fd >= 0) { close(rn->ctl_fd); unlink(rn->ctl_path); }
    iui_vk_destroy(&rn->vk);
    if (rn->frac_obj) wp_fractional_scale_v1_destroy(rn->frac_obj);
    if (rn->viewport) wp_viewport_destroy(rn->viewport);
    if (rn->xdg_top) xdg_toplevel_destroy(rn->xdg_top);
    if (rn->xdg_surf) xdg_surface_destroy(rn->xdg_surf);
    if (rn->surf) wl_surface_destroy(rn->surf);
    iui_wl_host_destroy(&rn->wl);
    iui_app_core_destroy(&rn->app);
    iui_text_atlas_destroy(&rn->atlas);
    free(rn);
    return 0;
}
