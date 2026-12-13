/*
 * dvr_prompt — signal-loss DVR recovery prompt and replay bar.
 *
 * Launched automatically by analog_view (via quickkey_launch_dvr) when DVR recovery is enabled and
 * signal is lost after a live picture, or manually from the quick bar. In suggestion mode it offers
 * to replay the last 5, 10 or 15 seconds from the frozen in-RAM ring buffer and closes by itself if
 * live video returns. Once replay starts, the bar switches to playback controls (window switch,
 * pause/resume, and Back to return to live).
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tg_ui.h"
#include "tg_analog_contract.h"
#include "tgc.h"

#define POLL_MS 200

#define TILES 5
#define TILE_W 210
#define TILE_H 132
#define GAP 14
#define SEP 34
#define PAD 18
#define VALUE_DROP 10
#define BAR_W (TILES * TILE_W + (TILES - 1) * GAP + SEP + 2 * PAD)
#define BAR_H (TILE_H + 2 * PAD)
#define BAR_X ((TG_UI_W - BAR_W) / 2)
#define BAR_Y (TG_UI_H - BAR_H - 36)

#define C_BAR      0xd8101214u
#define C_BAR_EDGE 0x40ffffffu
#define C_TILE     0xff1c1f23u
#define C_TILE_ON  0xff2c3137u
#define C_FOCUS    0xffffffffu
#define C_CAPTION  0xff8e969du
#define C_VALUE    0xffffffffu
#define C_DIM      0xff5d656cu
#define C_PENDING  0xffffb020u
#define C_GOOD     0xff3ec46du

enum { T_5S, T_10S, T_15S, T_ACTION, T_INFO };
static const int WIN_SECS[3] = { 5, 10, 15 };

typedef struct {
    int has_status;
    int video;
    int dvr_cap;
    int dvr_secs;
    int dvr_replay;
    int dvr_paused;
} state_t;

static char g_dir[TGC_PATH_MAX], g_status[TGC_PATH_MAX], g_cmd[TGC_PATH_MAX];

static const char *kv_find(const char *text, const char *key)
{
    const size_t n = strlen(key);
    for (const char *p = text; p && *p;) {
        const char *eol = strchr(p, '\n');
        const size_t len = eol ? (size_t)(eol - p) : strlen(p);
        if (len > n && !memcmp(p, key, n) && p[n] == '=') return p + n + 1;
        p = eol ? eol + 1 : NULL;
    }
    return NULL;
}

static int kv_int(const char *text, const char *key, int dflt)
{
    const char *v = kv_find(text, key);
    return v ? atoi(v) : dflt;
}

static void load_status(state_t *s)
{
    char t[512];
    s->has_status = tgc_read(g_status, t, sizeof t) >= 0 && !strncmp(t, "state=viewing", 13);
    if (!s->has_status) {
        s->video = 0;
        s->dvr_cap = 0;
        s->dvr_secs = 0;
        s->dvr_replay = 0;
        s->dvr_paused = 0;
        return;
    }
    s->video = kv_int(t, "video", 0);
    s->dvr_cap = kv_int(t, "dvr_cap", 0);
    s->dvr_secs = kv_int(t, "dvr_secs", 0);
    s->dvr_replay = kv_int(t, "dvr_replay", 0);
    s->dvr_paused = kv_int(t, "dvr_paused", 0);
}

static void send_cmd(const char *line)
{
    tgc_write_atomic(g_cmd, line, strlen(line), 0644);
}

static int tile_x(int i) { return BAR_X + PAD + i * (TILE_W + GAP) + (i >= T_INFO ? SEP : 0); }

static void draw_tile(tg_ui *ui, int i, int focused, const char *caption, const char *value,
                      uint32_t value_color)
{
    const int x = tile_x(i), y = BAR_Y + PAD;
    tg_ui_rect(ui, x, y, TILE_W, TILE_H, 18, focused ? C_TILE_ON : C_TILE);
    if (focused) tg_ui_outline(ui, x, y, TILE_W, TILE_H, 18, 3, C_FOCUS);
    const int cw = tg_ui_text_width(ui, TG_FONT_SMALL, caption);
    tg_ui_text(ui, TG_FONT_SMALL, x + (TILE_W - cw) / 2, y + 14, caption, C_CAPTION);
    const int vw = tg_ui_text_width(ui, TG_FONT_TITLE, value);
    const int vh = tg_ui_line_height(ui, TG_FONT_TITLE);
    const int vx = x + (TILE_W - vw) / 2;
    const int vy = y + 16 + (TILE_H - 16 - vh) / 2 + VALUE_DROP;
    tg_ui_text(ui, TG_FONT_TITLE, vx, vy, value, value_color);
}

static void draw(tg_ui *ui, const state_t *s, int focus, int replaying, int active_secs, int paused)
{
    uint32_t *px = tg_ui_pixels(ui);
    for (int y = BAR_Y; y < BAR_Y + BAR_H; y++) memset(px + (size_t)y * TG_UI_W + BAR_X, 0, BAR_W * 4);
    tg_ui_rect(ui, BAR_X, BAR_Y, BAR_W, BAR_H, 28, C_BAR);
    tg_ui_outline(ui, BAR_X, BAR_Y, BAR_W, BAR_H, 28, 1, C_BAR_EDGE);
    const int sep = tile_x(T_INFO) - SEP / 2 - GAP / 2;
    tg_ui_rect(ui, sep - 1, BAR_Y + PAD + 18, 2, TILE_H - 36, 1, C_BAR_EDGE);

    for (int i = 0; i < 3; i++) {
        char val[16];
        snprintf(val, sizeof val, "%d s", WIN_SECS[i]);
        const int avail = s->dvr_cap >= WIN_SECS[i] && s->dvr_secs > 0;
        const int is_active = replaying && active_secs == WIN_SECS[i];
        const uint32_t col = is_active ? C_GOOD : avail ? C_VALUE : C_DIM;
        draw_tile(ui, i, focus == i, replaying ? "WINDOW" : "REPLAY", val, col);
    }

    if (replaying) {
        draw_tile(ui, T_ACTION, focus == T_ACTION, "PLAYBACK", paused ? "Play" : "Pause",
                  paused ? C_PENDING : C_VALUE);
        char cap[32], val[16];
        snprintf(cap, sizeof cap, paused ? "PAUSED · %ds" : "REPLAY · %ds", active_secs);
        snprintf(val, sizeof val, "BACK=Live");
        draw_tile(ui, T_INFO, 0, cap, val, paused ? C_PENDING : C_GOOD);
    } else {
        draw_tile(ui, T_ACTION, focus == T_ACTION, "CANCEL", "Dismiss", C_VALUE);
        char val[16];
        snprintf(val, sizeof val, "%d s", s->dvr_secs);
        draw_tile(ui, T_INFO, 0, "SIGNAL LOST", val, C_PENDING);
    }
    tg_ui_present(ui);
}

static int default_focus(const state_t *s)
{
    if (s->dvr_cap >= 15) return T_15S;
    if (s->dvr_cap >= 10) return T_10S;
    return T_5S;
}

int main(int argc, char **argv)
{
    const int manual = argc > 1 && !strcmp(argv[1], "--manual");
    tgc_path(g_dir, sizeof g_dir, TG_PATH_ANALOG_DIR);
    tgc_join(g_status, sizeof g_status, g_dir, "analog.status");
    tgc_join(g_cmd, sizeof g_cmd, g_dir, TG_DVR_CMD_FILE);

    state_t s = { 0 };
    load_status(&s);
    if (!s.has_status || s.dvr_cap <= 0 || s.dvr_secs <= 0) return 0;

    tg_ui *ui = tg_ui_open_popup_at("analog", BAR_X, BAR_Y, BAR_W, BAR_H);
    if (!ui) return 1;
    tg_ui_key_sounds(ui);

    int focus = default_focus(&s);
    int replaying = 0, active_secs = 0, paused = 0;
    int64_t last_key = tgc_mono_ms();
    draw(ui, &s, focus, replaying, active_secs, paused);

    for (;;) {
        const int k = tg_ui_key(ui, POLL_MS);
        const int64_t now = tgc_mono_ms();
        if (k == TG_UI_EXIT || k == TG_UI_BACK) break;
        if (k != TG_UI_NONE) last_key = now;

        int close_after = 0;
        switch (k) {
        case TG_UI_LEFT:
            if (focus > T_5S) focus--;
            break;
        case TG_UI_RIGHT:
            if (focus < T_ACTION) focus++;
            break;
        case TG_UI_OK:
            if (focus >= T_5S && focus <= T_15S) {
                const int w = WIN_SECS[focus];
                if (s.dvr_cap >= w && s.dvr_secs > 0) {
                    char line[32];
                    snprintf(line, sizeof line, "replay %d\n", w);
                    send_cmd(line);
                    replaying = 1;
                    active_secs = w;
                    paused = 0;
                    focus = T_ACTION;
                }
            } else if (focus == T_ACTION) {
                if (replaying) {
                    send_cmd("pause\n");
                    paused = !paused;
                } else {
                    close_after = 1;
                }
            }
            break;
        }
        if (close_after) break;

        load_status(&s);
        if (!s.has_status) break;
        /* In automatic signal-loss suggestion mode, close immediately if live video returns */
        if (!replaying && !manual && s.video) break;
        if (!replaying && now - last_key > TG_DVR_PROMPT_IDLE_MS) break;
        draw(ui, &s, focus, replaying, active_secs, paused);
    }

    if (replaying) send_cmd("stop\n");
    tg_ui_close(ui);
    return 0;
}
