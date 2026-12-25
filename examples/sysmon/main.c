/*
 * Igni — Linux System Monitor (examples/sysmon/main.c)
 *
 * Exemplary v0.5.0 pure-C11 monitor showcasing:
 *   - <igni/short.h> struct-free declarative syntax
 *   - Mount-once IG_TABLE with fine-grained cell_sigs (0 table_ver teardown, 0 cell_buf matrix,
 *     0 layout passes on live 1.5s /proc telemetry ticks!)
 *   - ig_selection_t keyed by PID (selection tracks processes cleanly across re-sorts)
 *   - ig_tsig_fmt live CPU/Memory/Load/Inspector/Cell formatting (0 snprintf/ig_set boilerplate)
 *   - Reactive .icon_sig + ig_tmemo_fmt_bool for Pause/Resume (0 manual child-node mutation)
 *   - Unified ig_keymap_t shortcuts synced to tooltips & Ctrl+K Command Palette
 *   - Freestanding --wasm fallback telemetry so both native Vulkan and browser WASM work seamlessly
 */
#define _POSIX_C_SOURCE 200809L

#include <igni/short.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef __wasm__
#include <dirent.h>
#include <unistd.h>
#endif

#define SYSMON_HIST_LEN  32u
#define SYSMON_MAX_PROCS 2048u
#define SYSMON_SHOW_ROWS 16u
#define SYSMON_COLS      5u

enum {
    CMD_REFRESH   = 1u,
    CMD_PAUSE     = 2u,
    CMD_SORT_MEM  = 3u,
    CMD_SORT_CPU  = 4u,
    CMD_SORT_PID  = 5u,
    CMD_SORT_NAME = 6u,
    CMD_THEME     = 7u
};

typedef struct {
    int32_t  pid;
    char     name[48];
    char     cmdline[160];
    char     state;
    int32_t  threads;
    float    rss_mib;
    float    cpu_sec;
} proc_entry_t;

typedef struct {
    ig_win_t        win;
    ig_keymap_t    *keymap;
    ig_selection_t *sel;
    ig_timer_t      poll_timer;

    bool            has_prev_cpu;
    uint64_t        prev_idle;
    uint64_t        prev_total;
    uint32_t        tick_seq;

    float           cpu_hist[SYSMON_HIST_LEN];
    float           mem_hist[SYSMON_HIST_LEN];

    proc_entry_t    procs[SYSMON_MAX_PROCS];
    uint32_t        proc_count;
    proc_entry_t    shown_procs[SYSMON_SHOW_ROWS];
    uint32_t        shown_rows;
    uint32_t        prev_shown_rows;

    /* Fine-grained reactive cell signals (mounted once, 0 node churn, 0 layout on ticks!) */
    ig_sig_str_t    cell_sigs[SYSMON_SHOW_ROWS * SYSMON_COLS];
    ig_sig_t        cell_sigs_raw[SYSMON_SHOW_ROWS * SYSMON_COLS];
    ig_node_t       table_wrap;
    ig_node_t       table_node;
    ig_node_t       row_nodes[SYSMON_SHOW_ROWS];
    ig_node_t       row_divs[SYSMON_SHOW_ROWS];

    /* Compile-time type-safe reactive signals */
    ig_sig_bool_t   paused;
    ig_sig_bool_t   no_matches;
    ig_sig_f32_t    cpu_frac;
    ig_sig_f32_t    mem_frac;
    ig_sig_str_t    cpu_label;
    ig_sig_str_t    mem_label;
    ig_sig_str_t    load_label;
    ig_sig_str_t    pause_label;
    ig_sig_i32_t    pause_icon;
    ig_sig_str_t    proc_detail;
    ig_sig_i32_t    spark_ver;
    ig_sig_i32_t    sort_mode;  /* 0=Memory, 1=CPU, 2=PID, 3=Name */
    ig_sig_i32_t    sel_row;
    ig_doc_t        filter_doc;
    ig_sig_str_t    filter_str;
} sysmon_state_t;

static int  g_sort_mode    = 0;
static bool g_start_paused = false;

/* ==================== Helpers & Telemetry Samplers ==================== */

static bool str_icontains(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!hay) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static void ring_push(float *buf, uint32_t len, float v) {
    for (uint32_t i = 0u; i + 1u < len; i++) buf[i] = buf[i + 1u];
    buf[len - 1u] = v;
}

static const char *proc_state_name(char st) {
    switch (st) {
        case 'R': return "Running";
        case 'S': return "Sleeping";
        case 'D': return "Disk wait";
        case 'Z': return "Zombie";
        case 'T': return "Stopped";
        case 'I': return "Idle";
        default:  return "Active";
    }
}

#ifndef __wasm__
static float sample_cpu_pct(sysmon_state_t *s) {
    FILE *fp = fopen("/proc/stat", "r");
    if (!fp) return 0.0f;
    unsigned long long u = 0, n = 0, sy = 0, id = 0, io = 0, ir = 0, si = 0, st = 0;
    int got = fscanf(fp, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
                     &u, &n, &sy, &id, &io, &ir, &si, &st);
    fclose(fp);
    if (got < 4) return 0.0f;

    uint64_t idle  = (uint64_t)(id + io);
    uint64_t total = (uint64_t)(u + n + sy + id + io + ir + si + st);
    float pct = 0.0f;
    if (s->has_prev_cpu && total > s->prev_total) {
        uint64_t dt = total - s->prev_total;
        uint64_t di = (idle >= s->prev_idle) ? (idle - s->prev_idle) : 0u;
        pct = 100.0f * (float)(dt - di) / (float)dt;
    } else if (total > 0u) {
        pct = 100.0f * (float)(total - idle) / (float)total;
    }
    s->prev_idle    = idle;
    s->prev_total   = total;
    s->has_prev_cpu = true;
    return ig_clampf(pct, 0.0f, 100.0f);
}

static void sample_memory(float *out_used_gib, float *out_total_gib,
                          float *out_pct, float *out_swap_gib) {
    *out_used_gib = 0.0f; *out_total_gib = 0.0f; *out_pct = 0.0f; *out_swap_gib = 0.0f;
    FILE *fp = fopen("/proc/meminfo", "r");
    if (!fp) return;
    uint64_t mem_tot = 0u, mem_avail = 0u, swap_tot = 0u, swap_free = 0u;
    char line[128];
    while (fgets(line, (int)sizeof(line), fp)) {
        unsigned long long v = 0;
        if (sscanf(line, "MemTotal: %llu kB", &v) == 1)          mem_tot   = (uint64_t)v;
        else if (sscanf(line, "MemAvailable: %llu kB", &v) == 1) mem_avail = (uint64_t)v;
        else if (sscanf(line, "SwapTotal: %llu kB", &v) == 1)    swap_tot  = (uint64_t)v;
        else if (sscanf(line, "SwapFree: %llu kB", &v) == 1)     swap_free = (uint64_t)v;
    }
    fclose(fp);
    if (mem_tot > 0u) {
        uint64_t used  = (mem_tot > mem_avail) ? (mem_tot - mem_avail) : 0u;
        *out_total_gib = (float)mem_tot / (1024.0f * 1024.0f);
        *out_used_gib  = (float)used    / (1024.0f * 1024.0f);
        *out_pct       = 100.0f * (float)used / (float)mem_tot;
    }
    if (swap_tot > swap_free) {
        *out_swap_gib = (float)(swap_tot - swap_free) / (1024.0f * 1024.0f);
    }
}

static void sample_loadavg(ig_ctx_t *ctx, sysmon_state_t *s) {
    FILE *fp = fopen("/proc/loadavg", "r");
    if (!fp) {
        ig_set(ctx, s->load_label, "Load unavailable");
        return;
    }
    float l1 = 0.0f, l5 = 0.0f, l15 = 0.0f;
    char tasks[32] = "0/0";
    if (fscanf(fp, "%f %f %f %31s", &l1, &l5, &l15, tasks) >= 3) {
        ig_tsig_fmt(ctx, s->load_label, "Load %.2f  %.2f  %.2f  -  Tasks %s",
                    (double)l1, (double)l5, (double)l15, tasks);
    } else {
        ig_set(ctx, s->load_label, "Load unavailable");
    }
    fclose(fp);
}

static void scan_processes(sysmon_state_t *s) {
    DIR *d = opendir("/proc");
    if (!d) return;
    long page_sz = sysconf(_SC_PAGESIZE);
    long clk_tck = sysconf(_SC_CLK_TCK);
    if (page_sz <= 0) page_sz = 4096;
    if (clk_tck <= 0) clk_tck = 100;

    uint32_t n = 0u;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && n < SYSMON_MAX_PROCS) {
        if (!isdigit((unsigned char)ent->d_name[0])) continue;
        int32_t pid = (int32_t)atoi(ent->d_name);
        if (pid <= 0) continue;

        char path[64], buf[512];
        snprintf(path, sizeof(path), "/proc/%d/stat", (int)pid);
        FILE *fp = fopen(path, "r");
        if (!fp) continue;
        size_t rd = fread(buf, 1u, sizeof(buf) - 1u, fp);
        fclose(fp);
        buf[rd] = '\0';

        char *lp = strchr(buf, '(');
        char *rp = strrchr(buf, ')');
        if (!lp || !rp || rp <= lp + 1) continue;

        proc_entry_t *pe = &s->procs[n];
        pe->pid = pid;
        size_t nlen = (size_t)(rp - lp - 1);
        if (nlen >= sizeof(pe->name)) nlen = sizeof(pe->name) - 1u;
        memcpy(pe->name, lp + 1, nlen);
        pe->name[nlen] = '\0';

        char state = '?';
        unsigned long long utime = 0, stime = 0;
        long threads = 1, rss_pages = 0;
        int parsed = sscanf(rp + 2,
            "%c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu %*d %*d %*d %*d %ld %*d %*u %*u %ld",
            &state, &utime, &stime, &threads, &rss_pages);
        if (parsed < 3) continue;
        pe->state   = state;
        pe->threads = (threads > 0) ? (int32_t)threads : 1;
        pe->cpu_sec = (float)(utime + stime) / (float)clk_tck;
        pe->rss_mib = (rss_pages > 0) ? ((float)rss_pages * (float)page_sz / (1024.0f * 1024.0f)) : 0.0f;
        pe->cmdline[0] = '\0';
        {
            char cpath[64];
            snprintf(cpath, sizeof(cpath), "/proc/%d/cmdline", (int)pid);
            FILE *cfp = fopen(cpath, "rb");
            if (cfp) {
                size_t crd = fread(pe->cmdline, 1u, sizeof(pe->cmdline) - 1u, cfp);
                fclose(cfp);
                for (size_t ci = 0u; ci < crd; ci++) {
                    if (pe->cmdline[ci] == '\0') pe->cmdline[ci] = ' ';
                }
                while (crd > 0u && pe->cmdline[crd - 1u] == ' ') crd--;
                pe->cmdline[crd] = '\0';
            }
            if (pe->cmdline[0] == '\0') {
                char nm[48];
                snprintf(nm, sizeof(nm), "%s", pe->name);
                snprintf(pe->cmdline, sizeof(pe->cmdline), "[%s]", nm);
            }
        }
        n++;
    }
    closedir(d);
    s->proc_count = n;
}
#else
/* Freestanding WASM live telemetry simulator (zero /proc dependencies) */
static float sample_cpu_pct(sysmon_state_t *s) {
    static const float k_wave[8] = { 18.4f, 24.1f, 31.6f, 27.2f, 21.8f, 35.4f, 29.0f, 22.5f };
    return k_wave[s->tick_seq & 7u];
}

static void sample_memory(float *out_used_gib, float *out_total_gib,
                          float *out_pct, float *out_swap_gib) {
    *out_total_gib = 32.0f;
    *out_used_gib  = 11.8f;
    *out_pct       = 36.9f;
    *out_swap_gib  = 0.2f;
}

static void sample_loadavg(ig_ctx_t *ctx, sysmon_state_t *s) {
    ig_tsig_fmt(ctx, s->load_label, "Load 0.%02u  0.42  0.38  -  WASM Telemetry",
                (unsigned)(35u + (s->tick_seq * 7u) % 40u));
}

static void scan_processes(sysmon_state_t *s) {
    static const struct { int32_t pid; const char *name; const char *cmd; char st; int32_t th; float rss; float cpu; } k_sim[SYSMON_SHOW_ROWS] = {
        { 1042, "ogreland",      "/usr/bin/ogreland --drm",       'R', 12, 412.4f, 142.8f },
        { 1188, "igni-sysmon",   "./bin/igni-sysmon",             'R',  4,  38.2f,  12.4f },
        { 1204, "pipewire",      "/usr/bin/pipewire",             'S',  6,  44.8f,  31.2f },
        { 1310, "foot",          "/usr/bin/foot --server",        'S',  5,  76.5f,  19.1f },
        { 1422, "clangd",        "/usr/bin/clangd --background",  'S', 16, 628.0f, 214.6f },
        { 1518, "dbus-broker",   "/usr/bin/dbus-broker-launch",   'S',  2,  14.2f,   8.4f },
        { 1640, "ogre-shell",    "/usr/bin/ogre-shell --igpu",    'S',  8,  92.6f,  45.0f },
        { 1705, "wireplumber",   "/usr/bin/wireplumber",          'S',  4,  28.4f,   6.2f },
        { 1820, "systemd",       "/sbin/init",                    'S',  1,  18.6f,  11.9f },
        { 1912, "xdg-portal",    "/usr/lib/xdg-desktop-portal",   'S',  5,  32.1f,   3.7f },
        { 2044, "mesa-shader",   "shader-cache-worker",           'S',  4, 154.0f,  58.3f },
        { 2110, "nv-gpu-mon",    "drm-telemetry-daemon",          'S',  2,  22.8f,   9.5f },
        { 2290, "gitstatusd",    "gitstatusd --lock-fd=3",        'S',  4,  48.2f,   4.1f },
        { 2345, "ssh-agent",     "/usr/bin/ssh-agent -D",         'S',  1,   6.4f,   0.8f },
        { 2410, "polkitd",       "/usr/lib/polkit-1/polkitd",     'S',  3,  19.2f,   1.4f },
        { 2512, "journald",      "/usr/lib/systemd/systemd-j",    'S',  1,  64.0f,  17.2f },
    };
    float drift = (float)(s->tick_seq & 7u) * 0.3f;
    for (uint32_t i = 0u; i < SYSMON_SHOW_ROWS; i++) {
        proc_entry_t *pe = &s->procs[i];
        pe->pid     = k_sim[i].pid;
        pe->state   = k_sim[i].st;
        pe->threads = k_sim[i].th;
        pe->rss_mib = k_sim[i].rss + ((i & 1u) ? drift : -drift * 0.5f);
        pe->cpu_sec = k_sim[i].cpu + (float)s->tick_seq * (i < 2u ? 0.4f : 0.1f);
        snprintf(pe->name, sizeof(pe->name), "%s", k_sim[i].name);
        snprintf(pe->cmdline, sizeof(pe->cmdline), "%s", k_sim[i].cmd);
    }
    s->proc_count = SYSMON_SHOW_ROWS;
}
#endif

static int cmp_proc(const void *a, const void *b) {
    const proc_entry_t *pa = (const proc_entry_t *)a;
    const proc_entry_t *pb = (const proc_entry_t *)b;
    if (g_sort_mode == 0) {
        if (pb->rss_mib != pa->rss_mib) return (pb->rss_mib > pa->rss_mib) ? 1 : -1;
    } else if (g_sort_mode == 1) {
        if (pb->cpu_sec != pa->cpu_sec) return (pb->cpu_sec > pa->cpu_sec) ? 1 : -1;
    } else if (g_sort_mode == 2) {
        return (pa->pid > pb->pid) - (pa->pid < pb->pid);
    } else {
        int c = strcmp(pa->name, pb->name);
        if (c != 0) return c;
    }
    return (pa->pid > pb->pid) - (pa->pid < pb->pid);
}

/* ==================== Zero-Churn Process Table Updates ==================== */

static void update_proc_inspector(ig_ctx_t *ctx, sysmon_state_t *s) {
    uint64_t sel_pid = ig_selection_primary_key(s->sel);
    if (sel_pid == 0u) {
        ig_set(ctx, s->proc_detail, "Click any process row to inspect PID, state, memory, threads, and command.");
        return;
    }
    const proc_entry_t *found = NULL;
    for (uint32_t i = 0u; i < s->proc_count; i++) {
        if ((uint64_t)s->procs[i].pid == sel_pid) { found = &s->procs[i]; break; }
    }
    if (!found) {
        ig_set(ctx, s->proc_detail, "Selected process exited — click another row to inspect.");
        return;
    }
    ig_tsig_fmt(ctx, s->proc_detail,
                "PID %d  |  %s  |  State %c (%s)  |  RSS %.1f MiB  |  %d %s  |  CPU %.1fs  |  %s",
                (int)found->pid, found->name, found->state, proc_state_name(found->state),
                (double)found->rss_mib, (int)found->threads,
                found->threads == 1 ? "thread" : "threads",
                (double)found->cpu_sec, found->cmdline);
}

static void sync_visible_row_nodes(ig_ctx_t *ctx, sysmon_state_t *s) {
    if (!ig_node_is_alive(ctx, s->table_wrap)) return;
    if (s->shown_rows == s->prev_shown_rows) return;
    s->prev_shown_rows = s->shown_rows;
    ig_node_set_display(ctx, s->table_wrap, s->shown_rows > 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    for (uint32_t r = 0u; r < SYSMON_SHOW_ROWS; r++) {
        bool vis = (r < s->shown_rows);
        if (ig_node_is_alive(ctx, s->row_nodes[r])) {
            ig_node_set_display(ctx, s->row_nodes[r], vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        if (r > 0u && ig_node_is_alive(ctx, s->row_divs[r])) {
            ig_node_set_display(ctx, s->row_divs[r], vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
    }
}

static void update_process_cells(ig_ctx_t *ctx, sysmon_state_t *s) {
    const char *q = ig_get(ctx, s->filter_str);
    g_sort_mode = ig_get(ctx, s->sort_mode);
    if (s->proc_count > 1u) {
        qsort(s->procs, s->proc_count, sizeof(proc_entry_t), cmp_proc);
    }
    uint64_t sel_pid = ig_selection_primary_key(s->sel);
    uint32_t out = 0u;
    int32_t  sel_idx = -1;
    for (uint32_t i = 0u; i < s->proc_count && out < SYSMON_SHOW_ROWS; i++) {
        const proc_entry_t *p = &s->procs[i];
        char pid_s[16];
        snprintf(pid_s, sizeof(pid_s), "%d", (int)p->pid);
        if (q && q[0] && !str_icontains(p->name, q) && !str_icontains(pid_s, q)) continue;

        s->shown_procs[out] = *p;
        if (sel_pid > 0u && (uint64_t)p->pid == sel_pid) sel_idx = (int32_t)out;

        uint32_t base = out * SYSMON_COLS;
        ig_tsig_fmt(ctx, s->cell_sigs[base + 0u], "%d", (int)p->pid);
        ig_set(ctx, s->cell_sigs[base + 1u], p->name);
        ig_tsig_fmt(ctx, s->cell_sigs[base + 2u], "%c", p->state);
        ig_tsig_fmt(ctx, s->cell_sigs[base + 3u], "%.1f MiB", (double)p->rss_mib);
        ig_tsig_fmt(ctx, s->cell_sigs[base + 4u], "%.1fs", (double)p->cpu_sec);
        out++;
    }
    s->shown_rows = out;
    ig_set(ctx, s->no_matches, out == 0u);
    ig_set(ctx, s->sel_row, sel_idx);
    sync_visible_row_nodes(ctx, s);
    update_proc_inspector(ctx, s);
}

static void sample_all(ig_ctx_t *ctx, sysmon_state_t *s) {
    s->tick_seq++;
    float cpu = sample_cpu_pct(s);
    float used_g = 0.0f, tot_g = 0.0f, mem_pct = 0.0f, swap_g = 0.0f;
    sample_memory(&used_g, &tot_g, &mem_pct, &swap_g);
    ring_push(s->cpu_hist, SYSMON_HIST_LEN, cpu);
    ring_push(s->mem_hist, SYSMON_HIST_LEN, mem_pct);
    scan_processes(s);

    BATCH(ctx) {
        ig_set(ctx, s->cpu_frac, cpu / 100.0f);
        ig_set(ctx, s->mem_frac, mem_pct / 100.0f);
        ig_tsig_fmt(ctx, s->cpu_label, "CPU  %.1f%%", (double)cpu);
        ig_tsig_fmt(ctx, s->mem_label, "Memory  %.1f / %.1f GiB (%.0f%%)  -  Swap %.1f GiB",
                    (double)used_g, (double)tot_g, (double)mem_pct, (double)swap_g);
        sample_loadavg(ctx, s);
        ig_set(ctx, s->spark_ver, ig_get(ctx, s->spark_ver) + 1);
        update_process_cells(ctx, s);
    }
}

/* ==================== Event, Timer & Keymap Callbacks ==================== */

static void on_select_proc(ig_ctx_t *ctx, int32_t orig_row, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (orig_row < 0 || (uint32_t)orig_row >= s->shown_rows) return;
    ig_selection_select_one(s->sel, (uint32_t)orig_row, (uint64_t)s->shown_procs[orig_row].pid);
    update_proc_inspector(ctx, s);
}

static void on_sample_timer(ig_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (!ig_get(ctx, s->paused)) sample_all(ctx, s);
}

static void do_toggle_pause(ig_ctx_t *ctx, sysmon_state_t *s) {
    bool next = !ig_get(ctx, s->paused);
    ig_set(ctx, s->paused, next);
    if (next) {
        if (!ig_timer_is_null(s->poll_timer)) {
            ig_timer_cancel(ctx, s->poll_timer);
            s->poll_timer = IG_TIMER_NULL;
        }
    } else {
        if (ig_timer_is_null(s->poll_timer)) {
            s->poll_timer = ig_timer_every(ctx, 1500u, on_sample_timer, s);
        }
        sample_all(ctx, s);
    }
    ig_toast_push(ig_win_toasts(ctx, s->win),
                  next ? "Sampling paused" : "Live 1.5s sampling resumed",
                  next ? IG_TONE_DEFAULT : IG_TONE_SUCCESS, 1400u);
}

static void on_toggle_pause(ig_ev_t *ev, void *ud) { do_toggle_pause(ev->ctx, (sysmon_state_t *)ud); }
static void on_refresh_now(ig_ev_t *ev, void *ud)  { sample_all(ev->ctx, (sysmon_state_t *)ud); }
static void on_theme(ig_ev_t *ev, void *ud)        { (void)ud; ig_theme_toggle(ev->ctx); }

static int32_t compute_pause_icon(ig_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    return (int32_t)(ig_get(ctx, s->paused) ? IG_ICON_PLAY : IG_ICON_PAUSE);
}

static void on_filter_or_sort_effect(ig_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    (void)ig_get(ctx, s->filter_str);
    (void)ig_get(ctx, s->sort_mode);
    UNTRACK(ctx) { update_process_cells(ctx, s); }
}

static void on_keymap_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (id == CMD_REFRESH)        sample_all(ctx, s);
    else if (id == CMD_PAUSE)     do_toggle_pause(ctx, s);
    else if (id == CMD_SORT_MEM)  ig_set(ctx, s->sort_mode, 0);
    else if (id == CMD_SORT_CPU)  ig_set(ctx, s->sort_mode, 1);
    else if (id == CMD_SORT_PID)  ig_set(ctx, s->sort_mode, 2);
    else if (id == CMD_SORT_NAME) ig_set(ctx, s->sort_mode, 3);
    else if (id == CMD_THEME)     ig_theme_toggle(ctx);
}

static void register_sysmon_keymap(ig_ctx_t *ctx, sysmon_state_t *s) {
    ig_keymap_t *km = ig_win_keymap(ctx, s->win);
    s->keymap = km;
    static const struct {
        uint32_t id; const char *cat; const char *lbl; const char *chord; ig_icon_t ic;
    } k_cmds[] = {
        { CMD_REFRESH,   "Monitor", "Refresh /proc Now",   "R",            IG_ICON_ZAP      },
        { CMD_PAUSE,     "Monitor", "Pause / Resume Poll", "Ctrl+P",       IG_ICON_PAUSE    },
        { CMD_SORT_MEM,  "Sort",    "Sort by Memory",      "1",            IG_ICON_LAYERS   },
        { CMD_SORT_CPU,  "Sort",    "Sort by CPU Time",    "2",            IG_ICON_CPU      },
        { CMD_SORT_PID,  "Sort",    "Sort by PID",         "3",            IG_ICON_SLIDERS  },
        { CMD_SORT_NAME, "Sort",    "Sort by Name",        "4",            IG_ICON_SEARCH   },
        { CMD_THEME,     "Theme",   "Toggle Dark / Light", "Ctrl+Shift+T", IG_ICON_SUN_MOON },
    };
    for (size_t i = 0u; i < sizeof(k_cmds) / sizeof(k_cmds[0]); i++) {
        ig_keymap_add(km, &(ig_cmd_spec_t){
            .id       = k_cmds[i].id,
            .category = k_cmds[i].cat,
            .label    = k_cmds[i].lbl,
            .chord    = k_cmds[i].chord,
            .icon     = k_cmds[i].ic,
            .on_exec  = on_keymap_cmd,
            .ud       = s,
        });
    }
    ig_keymap_sync_palette(km);
}

/* ==================== UI Sections (Mount-Once Retained) ==================== */

static void cache_table_row_handles(ig_ctx_t *ctx, sysmon_state_t *s) {
    ig_node_t inner = ig_node_first_child(ctx, s->table_node);
    if (ig_node_is_null(inner)) return;
    uint32_t r = 0u;
    ig_node_t prev = IG_NODE_NULL;
    for (ig_node_t c = ig_node_first_child(ctx, inner);
         !ig_node_is_null(c) && r < SYSMON_SHOW_ROWS;
         c = ig_node_next_sibling(ctx, c)) {
        ig_a11y_info_t info;
        if (ig_a11y_get_info(ctx, c, &info) &&
            info.role == IG_A11Y_ROLE_ROW &&
            (info.states & IG_A11Y_STATE_FOCUSABLE) != 0u) {
            s->row_nodes[r] = c;
            s->row_divs[r]  = (r > 0u) ? prev : IG_NODE_NULL;
            r++;
        }
        prev = c;
    }
}

static void mount_empty_procs(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    MOUNT(ctx, parent) {
        TEXT("No processes match the current filter.",
             .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
    }
}

static void mount_sysmon_header(ig_ctx_t *ctx, sysmon_state_t *s) {
    ig_ctx_t *_ig_ctx = ctx;
    ig_tooltip_mgr_t *tips = ig_win_tooltips(ctx, s->win);
    char tip_pause[96], tip_ref[96], tip_theme[96];
    ig_keymap_format_tooltip(s->keymap, CMD_PAUSE,   tip_pause, sizeof(tip_pause));
    ig_keymap_format_tooltip(s->keymap, CMD_REFRESH, tip_ref,   sizeof(tip_ref));
    ig_keymap_format_tooltip(s->keymap, CMD_THEME,   tip_theme, sizeof(tip_theme));

    BOX(.layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                    .pad = pad_xy_rem(1.0f, 0.60f), .w = pct(100.0f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED },
        .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "System monitor toolbar") {
        BOX(.layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .wrap = true, .gap = rem(0.55f), .w = pct(100.0f), .max_w = rem(68.0f) }) {
            COL(.gap = rem(0.10f)) {
                TEXT("System Monitor", .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                TEXT_BIND(s->load_label.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                          .monospace = true, .wrap = true, .fixed_box = true);
            }
            ROW(.gap = rem(0.40f), .align_y = IG_CENTER, .wrap = true) {
                ig_node_t b_pause = BUTTON(
                    .label_sig  = s->pause_label.sig,
                    .a11y_label = "Pause or resume sampling",
                    .icon_sig   = s->pause_icon.sig,
                    .variant    = IG_BTN_SURFACE,
                    .on_click   = on_toggle_pause,
                    .ud         = s,
                );
                ig_node_t b_ref = BUTTON(
                    .label    = "Refresh",
                    .icon     = IG_ICON_ZAP,
                    .variant  = IG_BTN_TINTED,
                    .on_click = on_refresh_now,
                    .ud       = s,
                );
                ICON_BUTTON(.icon = IG_ICON_SUN_MOON, .a11y_label = "Toggle dark or light theme",
                            .tooltip = tip_theme, .variant = IG_BTN_SURFACE, .on_click = on_theme);
                ig_tooltip_attach(tips, b_pause, tip_pause);
                ig_tooltip_attach(tips, b_ref,   tip_ref);
            }
        }
    }
}

static void mount_telemetry_cards(ig_ctx_t *ctx, sysmon_state_t *s) {
    ig_ctx_t *_ig_ctx = ctx;
    GRID(.cols = "repeat(auto-fit, minmax(16rem, 1fr))", .gap = rem(0.85f)) {
        CARD(.title = "Processor", .elev = IG_ELEV_1, .gap = rem(0.55f)) {
            TEXT_BIND(s->cpu_label.sig, .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG,
                      .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true);
            PROGRESS_BAR(.value = s->cpu_frac.sig, .tone = IG_TONE_ACCENT, .w = pct(100.0f));
            SPARKLINE(.samples = s->cpu_hist, .count = SYSMON_HIST_LEN,
                      .version_sig = s->spark_ver.sig, .tone = IG_TONE_ACCENT,
                      .area_fill = true, .fixed_range = true,
                      .range_min = 0.0f, .range_max = 100.0f,
                      .w = pct(100.0f), .h = rem(5.0f),
                      .a11y_label = "CPU usage history sparkline");
        }
        CARD(.title = "Memory & Swap", .elev = IG_ELEV_1, .gap = rem(0.55f)) {
            TEXT_BIND(s->mem_label.sig, .role = IG_TYPE_H3, .fg_tok = IG_TOK_SUCCESS_FG,
                      .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true);
            PROGRESS_BAR(.value = s->mem_frac.sig, .tone = IG_TONE_SUCCESS, .w = pct(100.0f));
            SPARKLINE(.samples = s->mem_hist, .count = SYSMON_HIST_LEN,
                      .version_sig = s->spark_ver.sig, .tone = IG_TONE_SUCCESS,
                      .area_fill = true, .fixed_range = true,
                      .range_min = 0.0f, .range_max = 100.0f,
                      .w = pct(100.0f), .h = rem(5.0f),
                      .a11y_label = "Memory usage history sparkline");
        }
    }
}

static void mount_process_card(ig_ctx_t *ctx, sysmon_state_t *s) {
    ig_ctx_t *_ig_ctx = ctx;
    static const char *const k_sort_labels[4] = { "Memory", "CPU", "PID", "Name" };
    static const ig_table_col_t k_cols[SYSMON_COLS] = {
        { "PID",     0.65f, false },
        { "Process", 1.70f, false },
        { "State",   0.55f, false },
        { "Memory",  0.95f, false },
        { "CPU",     0.75f, false },
    };

    CARD(.title    = "Top Processes",
         .subtitle = "Live /proc snapshot — filter by name or PID and sort by memory, CPU time, PID, or name.",
         .elev     = IG_ELEV_1,
         .gap      = rem(0.65f)) {
        ROW(.gap = rem(0.55f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .wrap = true, .stack_below_bp = BELOW_BP(IG_BP_MD), .w = pct(100.0f)) {
            BOX(.layout = { .w = pct(100.0f), .max_w = rem(18.0f) }) {
                TEXTFIELD(.doc = s->filter_doc, .value_sig = s->filter_str.sig,
                          .placeholder = "Filter processes or PID...",
                          .a11y_label = "Filter processes by name or PID", .w = pct(100.0f));
            }
            SEGMENTED(.labels = k_sort_labels, .count = 4u, .active = s->sort_mode.sig,
                      .a11y_label = "Sort processes by");
        }

        BOX(.layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                        .pad = pad_xy_rem(0.75f, 0.45f), .w = pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Selected process inspector") {
            TEXT_BIND(s->proc_detail.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                      .monospace = true, .wrap = true, .fixed_box = true);
        }

        SHOW(s->no_matches.sig, mount_empty_procs, NULL, s);

        s->table_wrap = ig_build_box(ctx, &(ig_box_t){
            .layout = { .w = pct(100.0f), .scroll_x = true, .clip_overflow = true },
        });
        INTO(s->table_wrap) {
            BOX(.layout = { .w = pct(100.0f), .min_w = rem(30.0f) }) {
                s->table_node = TABLE(
                    .cols         = k_cols,
                    .col_count    = SYSMON_COLS,
                    .cell_sigs    = s->cell_sigs_raw,
                    .row_count    = SYSMON_SHOW_ROWS,
                    .selected_row = s->sel_row.sig,
                    .on_select    = on_select_proc,
                    .ud           = s,
                    .a11y_label   = "Live Linux process list",
                );
                cache_table_row_handles(ctx, s);
            }
        }
    }
}

static void mount_sysmon(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ud;
    sysmon_state_t *s = STATE(ctx, sysmon_state_t);
    if (!s) return;
    s->win             = win;
    s->sel             = ig_selection_create(ctx, IG_SEL_SINGLE);
    s->prev_shown_rows = SYSMON_SHOW_ROWS;
    s->paused          = ig_tsig_bool(ctx, g_start_paused);
    s->no_matches      = ig_tsig_bool(ctx, false);
    s->cpu_frac        = ig_tsig_f32(ctx, 0.0f);
    s->mem_frac        = ig_tsig_f32(ctx, 0.0f);
    s->cpu_label       = ig_tsig_str(ctx, "CPU  0.0%");
    s->mem_label       = ig_tsig_str(ctx, "Memory  0.0 / 0.0 GiB (0%)");
    s->load_label      = ig_tsig_str(ctx, "Sampling /proc...");
    s->pause_label     = ig_tmemo_fmt_bool(ctx, s->paused, "Resume", "Pause");
    s->pause_icon      = ig_tmemo_i32(ctx, compute_pause_icon, s);
    s->proc_detail     = ig_tsig_str(ctx, "Click any process row to inspect PID, state, memory, threads, and command.");
    s->spark_ver       = ig_tsig_i32(ctx, 1);
    s->sort_mode       = ig_tsig_i32(ctx, 0);
    s->sel_row         = ig_tsig_i32(ctx, -1);
    s->filter_doc      = ig_doc_create_in_scope(ctx, "");
    s->filter_str      = ig_tsig_str(ctx, "");
    for (uint32_t i = 0u; i < SYSMON_SHOW_ROWS * SYSMON_COLS; i++) {
        s->cell_sigs[i]     = ig_tsig_str(ctx, "");
        s->cell_sigs_raw[i] = s->cell_sigs[i].sig;
    }

    sample_all(ctx, s);
    {
        float base_cpu = s->cpu_hist[SYSMON_HIST_LEN - 1u];
        float base_mem = s->mem_hist[SYSMON_HIST_LEN - 1u];
        static const float k_jitter[8] = { -1.8f, -0.6f, 1.4f, -1.1f, 2.2f, 0.5f, -0.9f, 1.1f };
        for (uint32_t i = 0u; i + 1u < SYSMON_HIST_LEN; i++) {
            float decay = (float)(SYSMON_HIST_LEN - 1u - i) / (float)SYSMON_HIST_LEN;
            float cj = k_jitter[i & 7u] * (1.2f + decay * 2.0f);
            float mj = k_jitter[(i + 3u) & 7u] * (0.4f + decay * 0.8f);
            s->cpu_hist[i] = ig_clampf(base_cpu + cj, 1.0f, 99.0f);
            s->mem_hist[i] = ig_clampf(base_mem + mj, 1.0f, 99.0f);
        }
    }
    ig_set(ctx, s->spark_ver, ig_get(ctx, s->spark_ver) + 1);

    register_sysmon_keymap(ctx, s);
    s->poll_timer = !g_start_paused ? ig_timer_every(ctx, 1500u, on_sample_timer, s) : IG_TIMER_NULL;
    (void)ig_effect_create(ctx, on_filter_or_sort_effect, s);
    (void)ig_win_inspector(ctx, win);

    MOUNT_WIN(ctx, win) {
        BOX(.layout = { .dir = IG_DIR_COL, .fill = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni System Monitor") {
            mount_sysmon_header(ctx, s);
            SCROLL(.scroll_y = true, .fill = true, .pad = pad_trbl_rem(0.85f, 1.0f, 1.50f, 0.85f)) {
                COL(.gap = rem(1.0f), .align_x = IG_CENTER, .w = pct(100.0f)) {
                    BOX(.layout = { .dir = IG_DIR_COL, .gap = rem(1.0f),
                                    .w = pct(100.0f), .max_w = rem(68.0f) }) {
                        mount_telemetry_cards(ctx, s);
                        mount_process_card(ctx, s);
                    }
                }
            }
        }
    }
    sync_visible_row_nodes(ctx, s);
}

int main(int argc, char **argv) {
    g_start_paused = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--paused") == 0) g_start_paused = true;
    }
    ig_app_desc_t desc = {
        .title     = "Igni " IGNI_VERSION_TAG " — System Monitor",
        .app_id    = "igni-sysmon",
        .default_w = 1100.0f,
        .default_h = 720.0f,
        .on_mount  = mount_sysmon,
    };
    return ig_app_run(&desc, argc, argv);
}
