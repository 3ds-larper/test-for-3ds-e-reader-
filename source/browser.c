#include "browser.h"
#include "book.h"
#include "settings.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define ROW_H 18
#define ROWS 12
#define LIST_Y 22
#define COL_BG RGB(18, 18, 22)

static int item_cmp(const void *a, const void *b) {
    const Item *x = (const Item *)a, *y = (const Item *)b;
    if (x->kind != y->kind) return x->kind - y->kind;
    return natural_cmp(x->name, y->name);
}

static void clear_items(Browser *b) {
    for (int i = 0; i < b->count; i++) free(b->items[i].name);
    free(b->items);
    b->items = NULL; b->count = 0;
}

static int push(Item **arr, int *n, int *cap, const char *name, int kind) {
    if (*n == *cap) {
        int nc = *cap ? *cap * 2 : 64;
        Item *na = (Item *)realloc(*arr, sizeof(Item) * (size_t)nc);
        if (!na) return -1;
        *arr = na; *cap = nc;
    }
    char *c = (char *)malloc(strlen(name) + 1);
    if (!c) return -1;
    strcpy(c, name);
    (*arr)[*n].name = c; (*arr)[*n].kind = kind; (*n)++;
    return 0;
}

static int is_root(const char *p) { return !strcmp(p, "sdmc:/") || !strcmp(p, "sdmc:"); }

void browser_init(Browser *b, const char *start_dir) {
    memset(b, 0, sizeof *b);
    snprintf(b->cwd, sizeof b->cwd, "%s", start_dir);
    browser_scan(b);
}

void browser_free(Browser *b) { clear_items(b); }

void browser_scan(Browser *b) {
    clear_items(b);
    b->sel = b->top = 0;
    int cap = 0, has_images = 0;

    DIR *d = opendir(b->cwd);
    if (!d) {
        snprintf(b->msg, sizeof b->msg, "Cannot open %.120s", b->cwd);
        if (!is_root(b->cwd)) { snprintf(b->cwd, sizeof b->cwd, "sdmc:/"); d = opendir(b->cwd); }
    }
    if (!is_root(b->cwd)) push(&b->items, &b->count, &cap, "..", KIND_UP);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && b->count < 4000) {
            if (de->d_name[0] == '.') continue;
            int isdir = 0;
            if (de->d_type == DT_DIR) isdir = 1;
            else if (de->d_type != DT_REG) {
                char full[768]; struct stat st;
                path_join(full, sizeof full, b->cwd, de->d_name);
                if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) isdir = 1;
            }
            if (isdir) push(&b->items, &b->count, &cap, de->d_name, KIND_DIR);
            else if (is_archive_name(de->d_name)) push(&b->items, &b->count, &cap, de->d_name, KIND_ARCHIVE);
            else if (is_image_name(de->d_name)) has_images = 1;
        }
        closedir(d);
    }
    if (has_images) push(&b->items, &b->count, &cap, "[Read this folder]", KIND_BOOKDIR);
    if (b->count > 1) qsort(b->items, (size_t)b->count, sizeof(Item), item_cmp);

    if (b->from[0]) {
        for (int i = 0; i < b->count; i++)
            if (!strcmp(b->items[i].name, b->from)) { b->sel = i; break; }
        b->from[0] = 0;
    }
    if (b->sel >= ROWS) b->top = b->sel - ROWS / 2;
    b->dirty = 1;
}

static void go_up(Browser *b) {
    if (is_root(b->cwd)) return;
    char *s = strrchr(b->cwd, '/');
    snprintf(b->from, sizeof b->from, "%s", s ? s + 1 : "");
    if (s && s > b->cwd && *(s - 1) != ':') *s = 0;
    else snprintf(b->cwd, sizeof b->cwd, "sdmc:/");
    if (strlen(b->cwd) < 6) snprintf(b->cwd, sizeof b->cwd, "sdmc:/");
    b->msg[0] = 0;
    browser_scan(b);
}

static void clamp_sel(Browser *b) {
    if (b->sel >= b->count) b->sel = b->count - 1;
    if (b->sel < 0) b->sel = 0;
    if (b->sel < b->top) b->top = b->sel;
    if (b->sel >= b->top + ROWS) b->top = b->sel - ROWS + 1;
    if (b->top < 0) b->top = 0;
}

static BrAction activate(Browser *b, char *out, size_t outsz) {
    if (b->count == 0) return BR_NONE;
    Item *it = &b->items[b->sel];
    b->msg[0] = 0;
    switch (it->kind) {
    case KIND_UP: go_up(b); return BR_NONE;
    case KIND_DIR: {
        char np[768]; path_join(np, sizeof np, b->cwd, it->name);
        if (strlen(np) >= sizeof b->cwd) { snprintf(b->msg, sizeof b->msg, "Path too long"); b->dirty = 1; return BR_NONE; }
        snprintf(b->cwd, sizeof b->cwd, "%.511s", np);
        browser_scan(b);
        return BR_NONE;
    }
    case KIND_BOOKDIR:
        snprintf(out, outsz, "%s", b->cwd);
        return BR_OPEN;
    default:
        path_join(out, outsz, b->cwd, it->name);
        return BR_OPEN;
    }
}

BrAction browser_update(Browser *b, const Input *in, char *out, size_t outsz) {
    if (in->down & K_START) return BR_EXIT;
    if (in->down & K_X) return BR_SETTINGS;
    if (in->down & K_Y) {
        struct stat st;
        if (g_last_path[0] && stat(g_last_path, &st) == 0) { snprintf(out, outsz, "%s", g_last_path); return BR_OPEN; }
        snprintf(b->msg, sizeof b->msg, "Nothing to continue yet");
        b->dirty = 1;
        return BR_NONE;
    }
    int old = b->sel;
    if (in->repeat & K_DOWN) b->sel++;
    if (in->repeat & K_UP) b->sel--;
    if (in->repeat & K_R) b->sel += ROWS - 1;
    if (in->repeat & K_L) b->sel -= ROWS - 1;
    if (b->count) clamp_sel(b);
    if (old != b->sel) b->dirty = 1;

    if (in->down & K_B) { go_up(b); return BR_NONE; }
    if (in->down & K_A) return activate(b, out, outsz);

    if (in->touch_down) { b->t_active = 1; b->t_sx = in->tx; b->t_sy = in->ty; }
    if (b->t_active && in->touch_up) {
        b->t_active = 0;
        int dx = in->tx - b->t_sx, dy = in->ty - b->t_sy;
        if (dx > -8 && dx < 8 && dy > -8 && dy < 8 && in->ty >= LIST_Y) {
            int row = (in->ty - LIST_Y) / ROW_H;
            int idx = b->top + row;
            if (row < ROWS && idx < b->count) {
                if (idx == b->sel) return activate(b, out, outsz);
                b->sel = idx; b->dirty = 1;
            }
        }
    }
    return BR_NONE;
}

void browser_draw(Browser *b, Screen *top, Screen *bot) {
    const Color WHITE = RGB(255, 255, 255), GREY = RGB(150, 155, 170), ACC = RGB(236, 72, 90);
    gfx_fill(top, 0, 0, TOP_W, SCR_H, COL_BG);
    gfx_fill(bot, 0, 0, BOT_W, SCR_H, COL_BG);

    gfx_text(top, 12, 12, 3, ACC, "MangaReader");
    gfx_text(top, 12, 40, 2, WHITE, "for 3DS");
    gfx_text(top, 12, 68, 1, GREY, "Folder:");
    gfx_text_n(top, 12, 80, 1, WHITE, b->cwd, 64);
    gfx_text(top, 12, 104, 1, WHITE, "A  open        B  go up        X  settings");
    gfx_text(top, 12, 118, 1, WHITE, "L/R  jump      START  exit app");
    char line[300] = "Y  continue: (none)";
    if (g_last_path[0]) {
        int pg = 0; progress_get(g_last_path, &pg);
        snprintf(line, sizeof line, "Y  continue: %.34s (p.%d)", path_basename(g_last_path), pg + 1);
    }
    gfx_text_n(top, 12, 132, 1, RGB(120, 220, 140), line, 64);
    gfx_text(top, 12, 160, 1, GREY, "Put .cbz / .zip files or image folders on your");
    gfx_text(top, 12, 172, 1, GREY, "SD card, e.g. in  /manga/ . JPG, PNG, BMP pages.");
    if (b->msg[0]) gfx_text_n(top, 12, 200, 1, RGB(255, 120, 120), b->msg, 64);

    gfx_text(bot, 6, 6, 1, GREY, b->count ? "Select a manga or folder:" : "Empty folder");
    for (int row = 0; row < ROWS; row++) {
        int idx = b->top + row;
        if (idx >= b->count) break;
        int y = LIST_Y + row * ROW_H;
        Item *it = &b->items[idx];
        if (idx == b->sel) gfx_fill(bot, 0, y - 1, BOT_W, ROW_H, RGB(60, 40, 52));
        char label[300]; Color col = WHITE; int maxc = 26;
        switch (it->kind) {
        case KIND_UP: snprintf(label, sizeof label, ".. (up)"); col = GREY; break;
        case KIND_BOOKDIR: snprintf(label, sizeof label, "%s", it->name); col = RGB(120, 220, 140); break;
        case KIND_DIR: snprintf(label, sizeof label, "%s/", it->name); col = RGB(255, 214, 102); break;
        default: {
            char full[768]; int pg;
            path_join(full, sizeof full, b->cwd, it->name);
            if (progress_get(full, &pg)) { snprintf(label, sizeof label, "%s", it->name); maxc = 21; }
            else snprintf(label, sizeof label, "%s", it->name);
        }}
        gfx_text_n(bot, 4, y + 1, 2, col, label, maxc);
        if (it->kind == KIND_ARCHIVE) {
            char full[768]; int pg;
            path_join(full, sizeof full, b->cwd, it->name);
            if (progress_get(full, &pg)) {
                char t[16]; snprintf(t, sizeof t, "p%d", pg + 1);
                gfx_text(bot, BOT_W - 6 - gfx_text_width(1, (int)strlen(t)), y + 5, 1, RGB(120, 220, 140), t);
            }
        }
    }
    if (b->count > ROWS) {                       /* scroll bar */
        int h = SCR_H - LIST_Y;
        int bh = h * ROWS / b->count; if (bh < 8) bh = 8;
        int by = LIST_Y + (h - bh) * b->top / (b->count - ROWS);
        gfx_fill(bot, BOT_W - 3, by, 3, bh, RGB(90, 95, 110));
    }
    b->dirty = 0;
}

/* ---------------- settings screen ---------------- */

#define NSET 4
void settingsui_init(SettingsUI *s) { s->sel = 0; s->dirty = 1; }

static void change(int which, int dir) {
    switch (which) {
    case 0: g_set.rtl = !g_set.rtl; break;
    case 1: g_set.dual = !g_set.dual; break;
    case 2: g_set.smooth = !g_set.smooth; break;
    case 3: g_set.speed += dir; if (g_set.speed < 1) g_set.speed = 1; if (g_set.speed > 5) g_set.speed = 5; break;
    }
}

int settingsui_update(SettingsUI *s, const Input *in) {
    if (in->down & (K_B | K_START)) { settings_save(); return 1; }
    if (in->repeat & K_DOWN) { s->sel = (s->sel + 1) % NSET; s->dirty = 1; }
    if (in->repeat & K_UP) { s->sel = (s->sel + NSET - 1) % NSET; s->dirty = 1; }
    if (in->down & (K_A | K_RIGHT)) { change(s->sel, +1); s->dirty = 1; }
    if (in->down & K_LEFT) { change(s->sel, -1); s->dirty = 1; }
    if (in->touch_up && in->ty >= 40) {
        int row = (in->ty - 40) / 36;
        if (row >= 0 && row < NSET) { s->sel = row; change(row, +1); s->dirty = 1; }
    }
    return 0;
}

void settingsui_draw(SettingsUI *s, Screen *top, Screen *bot) {
    const Color WHITE = RGB(255, 255, 255), GREY = RGB(150, 155, 170), ACC = RGB(236, 72, 90);
    gfx_fill(top, 0, 0, TOP_W, SCR_H, COL_BG);
    gfx_fill(bot, 0, 0, BOT_W, SCR_H, COL_BG);
    gfx_text(top, 12, 12, 3, ACC, "Settings");
    gfx_text(top, 12, 60, 1, WHITE, "Up/Down  choose      A / Left / Right  change");
    gfx_text(top, 12, 74, 1, WHITE, "B  save and go back");
    gfx_text(top, 12, 110, 1, GREY, "Reading direction decides which side taps and");
    gfx_text(top, 12, 122, 1, GREY, "the L/R buttons go forward. Manga = right to left.");
    gfx_text(top, 12, 146, 1, GREY, "Smooth scaling keeps small text readable but is");
    gfx_text(top, 12, 158, 1, GREY, "slower; Fast is rougher but quicker to load.");

    char v[64];
    const char *names[NSET] = { "Reading direction", "Screen layout", "Scaling", "Scroll speed" };
    for (int i = 0; i < NSET; i++) {
        switch (i) {
        case 0: snprintf(v, sizeof v, "%s", g_set.rtl ? "Right to left (manga)" : "Left to right"); break;
        case 1: snprintf(v, sizeof v, "%s", g_set.dual ? "Both screens" : "Top screen only"); break;
        case 2: snprintf(v, sizeof v, "%s", g_set.smooth ? "Smooth" : "Fast"); break;
        default: snprintf(v, sizeof v, "%d / 5", g_set.speed); break;
        }
        int y = 40 + i * 36;
        if (i == s->sel) gfx_fill(bot, 0, y - 4, BOT_W, 34, RGB(60, 40, 52));
        gfx_text(bot, 8, y, 1, GREY, names[i]);
        gfx_text_n(bot, 8, y + 12, 2, WHITE, v, 26);
    }
    s->dirty = 0;
}
