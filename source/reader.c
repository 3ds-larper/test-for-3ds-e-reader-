#include "reader.h"
#include "scale.h"
#include "settings.h"
#include "stb_image.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int ZOOMS[] = { 100, 125, 150, 200, 250, 300, 400 };
#define NZOOM ((int)(sizeof ZOOMS / sizeof ZOOMS[0]))
#define OVERLAY_FRAMES 150
#define BG RGB(18, 18, 22)

/* Memory limits (set from the real heap size at startup). */
static long g_src_max_px = 4500000L;      /* decoded source pixels */
static long g_scaled_max = 9L * 1024 * 1024;

void reader_set_budget(unsigned long heap) {
    long px = (long)(heap / 9UL);
    if (px < 1500000L) px = 1500000L;
    if (px > 16000000L) px = 16000000L;
    g_src_max_px = px;
    g_scaled_max = (long)(heap / 5UL);
}

static int view_w(void) { return g_set.dual ? 320 : 400; }
static int view_h(void) { return g_set.dual ? 480 : 240; }

static void toast(Reader *r, const char *msg) {
    snprintf(r->toast, sizeof r->toast, "%s", msg);
    r->overlay = OVERLAY_FRAMES; r->dirty = 1;
}

static void clamp_pan(Reader *r) {
    int vw = view_w(), vh = view_h();
    if (r->dw <= vw) r->px = (r->dw - vw) / 2;
    else { if (r->px < 0) r->px = 0; if (r->px > r->dw - vw) r->px = r->dw - vw; }
    if (r->dh <= vh) r->py = 0;
    else { if (r->py < 0) r->py = 0; if (r->py > r->dh - vh) r->py = r->dh - vh; }
}

static void free_page(Reader *r) {
    free(r->src); free(r->scaled);
    r->src = r->scaled = NULL;
    r->sw = r->sh = r->dw = r->dh = 0;
}

static void set_err(Reader *r, const char *msg) {
    snprintf(r->err, sizeof r->err, "%s", msg);
    r->has_err = 1;
}

/* Build the display-size copy of the page for the current zoom. */
static int rebuild_scaled(Reader *r) {
    free(r->scaled); r->scaled = NULL;
    long dw = (long)view_w() * ZOOMS[r->zoom] / 100;
    long dh = (long)r->sh * dw / r->sw;
    if (dh < 1) dh = 1;
    while (dw * dh * 3 > g_scaled_max && dw > 64) {
        dw = dw * 9 / 10;
        dh = (long)r->sh * dw / r->sw;
        if (dh < 1) dh = 1;
    }
    r->scaled = scale_rgb(r->src, r->sw, r->sh, (int)dw, (int)dh, g_set.smooth);
    if (!r->scaled) { r->dw = r->dh = 0; set_err(r, "Out of memory while scaling"); return -1; }
    r->dw = (int)dw; r->dh = (int)dh;
    return 0;
}

static void load_page(Reader *r) {
    int idx = r->pending;
    r->pending = -1;
    free_page(r);
    r->has_err = 0;
    r->page = idx;
    progress_set(r->book.path, idx);

    uint8_t *raw = NULL; size_t len = 0; char e[96];
    if (book_load_raw(&r->book, idx, &raw, &len, e, sizeof e) != 0) { set_err(r, e); return; }

    int w = 0, h = 0, n = 0;
    if (!stbi_info_from_memory(raw, (int)len, &w, &h, &n)) {
        free(raw); set_err(r, "Unsupported or corrupt image"); return;
    }
    if ((long)w * h > g_src_max_px) {
        free(raw);
        char m[96]; snprintf(m, sizeof m, "Image too large (%dx%d). Resize pages to ~1600px tall.", w, h);
        set_err(r, m); return;
    }
    uint8_t *pix = stbi_load_from_memory(raw, (int)len, &w, &h, &n, 3);
    free(raw);
    if (!pix) {
        const char *why = stbi_failure_reason();
        set_err(r, why ? why : "Decode failed"); return;
    }
    r->src = pix; r->sw = w; r->sh = h;
    if (rebuild_scaled(r) != 0) { free_page(r); return; }
    r->px = g_set.rtl ? INT_MAX / 2 : 0;
    r->py = r->pending_bottom ? INT_MAX / 2 : 0;
    clamp_pan(r);
}

static void request_page(Reader *r, int idx, int to_bottom) {
    if (idx < 0) { toast(r, "First page"); return; }
    if (idx >= r->book.count) { toast(r, "Last page"); return; }
    r->pending = idx; r->pending_bottom = to_bottom;
    r->loading = 1; r->dirty = 1;
}

static void change_zoom(Reader *r, int delta) {
    int nz = r->zoom + delta;
    if (nz < 0 || nz >= NZOOM || !r->src) return;
    int ow = r->dw ? r->dw : 1, oh = r->dh ? r->dh : 1;
    long cx = (long)r->px + view_w() / 2, cy = (long)r->py + view_h() / 2;
    r->zoom = nz;
    if (rebuild_scaled(r) != 0) { free_page(r); return; }
    r->px = (int)(cx * r->dw / ow) - view_w() / 2;
    r->py = (int)(cy * r->dh / oh) - view_h() / 2;
    clamp_pan(r);
    r->overlay = OVERLAY_FRAMES; r->dirty = 1;
}

int reader_open(Reader *r, const char *path, char *err, size_t errlen) {
    memset(r, 0, sizeof *r);
    r->pending = -1;
    if (book_open(&r->book, path, err, errlen) != 0) return -1;
    r->open = 1;
    int start = 0;
    if (progress_get(path, &start)) { if (start < 0) start = 0; if (start >= r->book.count) start = r->book.count - 1; }
    snprintf(g_last_path, sizeof g_last_path, "%s", path);
    settings_save();
    request_page(r, start, 0);
    return 0;
}

void reader_close(Reader *r) {
    if (!r->open) return;
    free_page(r);
    book_close(&r->book);
    r->open = 0;
    progress_save();
}

static void next_page(Reader *r) { request_page(r, r->page + 1, 0); }
static void prev_page(Reader *r) { request_page(r, r->page - 1, 0); }

int reader_update(Reader *r, const Input *in) {
    if (r->loading == 2 && r->pending >= 0) {  /* the "Loading" frame has been shown */
        load_page(r);
        r->loading = 0; r->dirty = 1; r->overlay = OVERLAY_FRAMES;
        return 0;
    }
    if (r->overlay > 0 && --r->overlay == 0) r->dirty = 1;
    if (r->loading) return 0;

    if (in->down & K_START) return 1;

    int rtl = g_set.rtl;
    if (in->down & K_R) { if (rtl) prev_page(r); else next_page(r); }
    if (in->down & K_L) { if (rtl) next_page(r); else prev_page(r); }
    if (in->down & K_A) next_page(r);
    if (in->down & K_B) prev_page(r);
    if (in->down & K_X) change_zoom(r, +1);
    if (in->down & K_Y) change_zoom(r, -1);
    if (in->down & K_SELECT) {
        g_set.dual = !g_set.dual;
        settings_save();
        if (r->src) {
            if (rebuild_scaled(r) != 0) free_page(r);
            else { r->px = rtl ? INT_MAX / 2 : 0; r->py = 0; clamp_pan(r); }
        }
        toast(r, g_set.dual ? "Dual screen" : "Top screen only");
    }
    if (r->loading) return 0;

    if (r->src) {
        int vh = view_h();
        int at_bottom = r->dh <= vh || r->py >= r->dh - vh;
        int at_top = r->py <= 0;
        int step = 6 + g_set.speed * 3;
        int dx = 0, dy = 0;

        if ((in->down & K_DOWN) && at_bottom) { next_page(r); return 0; }
        if ((in->down & K_UP) && at_top) { request_page(r, r->page - 1, 1); return 0; }
        if (in->held & K_DOWN) dy += step;
        if (in->held & K_UP) dy -= step;
        if (in->held & K_RIGHT) dx += step;
        if (in->held & K_LEFT) dx -= step;
        if (in->cx > 20 || in->cx < -20) dx += in->cx * (2 + g_set.speed) / 40;
        if (in->cy > 20 || in->cy < -20) dy -= in->cy * (2 + g_set.speed) / 40;
        if (dx || dy) {
            int ox = r->px, oy = r->py;
            r->px += dx; r->py += dy;
            clamp_pan(r);
            if (ox != r->px || oy != r->py) r->dirty = 1;
        }
    }

    /* touch: drag to pan, tap left/right third to turn pages */
    if (in->touch_down) {
        r->t_active = 1; r->t_sx = in->tx; r->t_lx = in->tx; r->t_ly = in->ty;
        r->t_moved = 0; r->t_frames = 0;
    }
    if (r->t_active && in->touching) {
        int dx = in->tx - r->t_lx, dy = in->ty - r->t_ly;
        if (dx || dy) {
            r->t_moved += abs(dx) + abs(dy);
            if (r->src) {
                int ox = r->px, oy = r->py;
                r->px -= dx; r->py -= dy;
                clamp_pan(r);
                if (ox != r->px || oy != r->py) r->dirty = 1;
            }
            r->t_lx = in->tx; r->t_ly = in->ty;
        }
        r->t_frames++;
    }
    if (r->t_active && in->touch_up) {
        r->t_active = 0;
        if (r->t_moved < 10 && r->t_frames < 30) {
            if (r->t_sx < 107)      { if (rtl) next_page(r); else prev_page(r); }
            else if (r->t_sx > 213) { if (rtl) prev_page(r); else next_page(r); }
            else { r->overlay = OVERLAY_FRAMES; r->dirty = 1; }
        }
    }
    return 0;
}

static void draw_centered(Screen *s, int y, int scale, Color c, const char *t, int maxc) {
    int n = (int)strlen(t); if (n > maxc) n = maxc;
    int x = (s->w - gfx_text_width(scale, n)) / 2;
    if (x < 0) x = 0;
    gfx_text_n(s, x, y, scale, c, t, maxc);
}

static void draw_overlay(Reader *r, Screen *top) {
    char a[48];
    snprintf(a, sizeof a, "%d/%d", r->page + 1, r->book.count);
    int w = gfx_text_width(1, (int)strlen(a)) + 6;
    gfx_fill(top, 0, 0, w, 12, RGB(0, 0, 0));
    gfx_text(top, 3, 2, 1, RGB(255, 255, 255), a);
    int line = 12;
    if (r->src) {
        snprintf(a, sizeof a, "%d%%", ZOOMS[r->zoom]);
        gfx_fill(top, 0, line, gfx_text_width(1, (int)strlen(a)) + 6, 12, RGB(0, 0, 0));
        gfx_text(top, 3, line + 2, 1, RGB(200, 200, 200), a);
        line += 12;
    }
    if (r->toast[0]) {
        gfx_fill(top, 0, line, gfx_text_width(1, (int)strlen(r->toast)) + 6, 12, RGB(0, 0, 0));
        gfx_text(top, 3, line + 2, 1, RGB(255, 220, 90), r->toast);
    }
}

void reader_draw(Reader *r, Screen *top, Screen *bot) {
    gfx_fill(top, 0, 0, top->w, SCR_H, BG);
    gfx_fill(bot, 0, 0, bot->w, SCR_H, BG);

    if (r->loading) {
        char m[64]; snprintf(m, sizeof m, "Loading page %d / %d ...", r->pending + 1, r->book.count);
        draw_centered(top, 112, 2, RGB(255, 255, 255), m, 30);
        r->loading = 2;      /* now safe to decode on the next update */
        r->dirty = 0;
        return;
    }
    if (!r->src || !r->scaled) {
        draw_centered(top, 70, 2, RGB(255, 110, 110), "Cannot show this page", 30);
        draw_centered(top, 110, 1, RGB(230, 230, 230), r->has_err ? r->err : "Unknown error", 64);
        draw_centered(top, 140, 1, RGB(160, 160, 160), "L/R or A/B: other page   START: back", 64);
        draw_overlay(r, top);
        r->dirty = 0;
        return;
    }
    Image img = { r->scaled, r->dw, r->dh };
    if (g_set.dual) {
        gfx_blit_view(top, &img, r->px - 40, r->py, 0, 0, 400, 240, BG);
        gfx_blit_view(bot, &img, r->px, r->py + 240, 0, 0, 320, 240, BG);
    } else {
        gfx_blit_view(top, &img, r->px, r->py, 0, 0, 400, 240, BG);
        const char *name = path_basename(r->book.path);
        char m[64];
        gfx_text_n(bot, 8, 8, 2, RGB(255, 255, 255), name, 26);
        snprintf(m, sizeof m, "Page %d / %d   Zoom %d%%", r->page + 1, r->book.count, ZOOMS[r->zoom]);
        gfx_text(bot, 8, 34, 1, RGB(200, 200, 200), m);
        gfx_fill(bot, 8, 52, 304, 6, RGB(50, 50, 60));
        gfx_fill(bot, 8, 52, 304 * (r->page + 1) / r->book.count, 6, RGB(236, 72, 90));
        static const char *const help[] = {
            "Circle pad/D-pad : scroll", "L / R           : turn page",
            "A / B           : next / prev", "X / Y           : zoom in / out",
            "SELECT          : dual / single", "Touch drag       : pan",
            "Tap left/right  : turn page", "START           : back to list" };
        for (int i = 0; i < 8; i++) gfx_text(bot, 8, 72 + i * 14, 1, RGB(160, 170, 190), help[i]);
    }
    if (r->overlay > 0) draw_overlay(r, top);
    r->toast[0] = r->overlay > 0 ? r->toast[0] : 0;
    r->dirty = 0;
}
