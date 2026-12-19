/* Desktop test harness: runs the real reader/browser code against a fake 3DS framebuffer
   and writes PPM screenshots.  Build:  see tools/run_host_test.sh */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/browser.h"
#include "../source/reader.h"
#include "../source/settings.h"
#include "../source/book.h"
#include "../source/scale.h"

static uint8_t topfb[TOP_W * SCR_H * 3], botfb[BOT_W * SCR_H * 3];
static Screen top = { topfb, TOP_W }, bot = { botfb, BOT_W };

static void dump(const char *name) {      /* un-rotate both screens into one 400x490 PPM */
    char fn[256]; snprintf(fn, sizeof fn, "%s/%s.ppm", getenv("OUTDIR") ? getenv("OUTDIR") : ".", name);
    FILE *f = fopen(fn, "wb");
    int W = 400, H = 240 + 10 + 240;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint8_t rgb[3] = { 60, 0, 60 };
            const uint8_t *fb = NULL; int xx = x, yy = y;
            if (y < 240) fb = topfb;
            else if (y >= 250 && x >= 40 && x < 360) { fb = botfb; xx = x - 40; yy = y - 250; }
            if (fb) { const uint8_t *p = fb + ((size_t)xx * SCR_H + (SCR_H - 1 - yy)) * 3; rgb[0] = p[2]; rgb[1] = p[1]; rgb[2] = p[0]; }
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
}

static Input idle(void) { Input i; memset(&i, 0, sizeof i); return i; }
static void settle(Reader *r) {            /* run frames until nothing is loading */
    Input in = idle();
    for (int n = 0; n < 20; n++) {
        int ex = reader_update(r, &in); (void)ex;
        if (r->dirty) reader_draw(r, &top, &bot);
        if (!r->loading) break;
    }
}
static void press(Reader *r, uint32_t keys) {
    Input in = idle(); in.down = keys; in.held = keys; in.repeat = keys;
    reader_update(r, &in);
    if (r->dirty) reader_draw(r, &top, &bot);
    settle(r);
}
static void hold(Reader *r, uint32_t keys, int frames) {
    Input in = idle(); in.held = keys;
    for (int i = 0; i < frames; i++) { reader_update(r, &in); }
    if (r->dirty) reader_draw(r, &top, &bot);
}

int main(void) {
    const char *base = getenv("TESTDIR");
    char p[512], err[128];
    settings_init("/tmp/mrtest/data");
    g_set.rtl = 1; g_set.dual = 1; g_set.smooth = 1; g_set.speed = 3;
    reader_set_budget(48UL * 1024 * 1024);

    /* ---- natural sort + zip parsing ---- */
    assert(natural_cmp("page2.jpg", "page10.jpg") < 0);
    assert(natural_cmp("Page2.jpg", "page10.jpg") < 0);
    assert(natural_cmp("001.jpg", "1.jpg") != 0);
    assert(natural_cmp("a9", "a10") < 0 && natural_cmp("b1", "a99") > 0);

    snprintf(p, sizeof p, "%s/manga/test.cbz", base);
    Book bk;
    assert(book_open(&bk, p, err, sizeof err) == 0);
    printf("zip pages (%d):", bk.count);
    for (int i = 0; i < bk.count; i++) printf(" %s", bk.e[i].name);
    printf("\n");
    assert(bk.count == 5);                      /* junk + txt filtered out */
    assert(!strcmp(bk.e[1].name, "page1.jpg") && !strcmp(bk.e[4].name, "page10.jpg"));
    for (int i = 0; i < bk.count; i++) {       /* every page extracts (stored + deflate) */
        uint8_t *raw; size_t len;
        assert(book_load_raw(&bk, i, &raw, &len, err, sizeof err) == 0);
        assert(len == bk.e[i].usize); free(raw);
    }
    book_close(&bk);
    assert(book_open(&bk, "/etc/hostname", err, sizeof err) != 0);
    printf("non-zip rejected: \"%s\"\n", err);

    snprintf(p, sizeof p, "%s/folderbook", base);
    assert(book_open(&bk, p, err, sizeof err) == 0);
    printf("folder pages:"); for (int i = 0; i < bk.count; i++) printf(" %s", bk.e[i].name); printf("\n");
    assert(!strcmp(bk.e[2].name, "a10.jpg"));
    book_close(&bk);

    /* ---- reader ---- */
    Reader r;
    snprintf(p, sizeof p, "%s/manga/test.cbz", base);
    assert(reader_open(&r, p, err, sizeof err) == 0);
    reader_draw(&r, &top, &bot);               /* "Loading" frame */
    assert(r.loading == 2);
    dump("00_loading");
    settle(&r);
    assert(!r.src && r.has_err);
    printf("page0 (oversize) error: \"%s\"\n", r.err);
    dump("01_too_large_error");

    press(&r, K_A);                            /* -> page1.jpg, dual, RTL, fit width */
    assert(r.page == 1 && r.src && r.dw == 320);
    printf("page1: src %dx%d scaled %dx%d px=%d py=%d\n", r.sw, r.sh, r.dw, r.dh, r.px, r.py);
    dump("02_dual_fit_top");
    assert(r.dh == 480);                       /* 2:3 page fits both screens exactly: nothing to scroll */

    press(&r, K_X); press(&r, K_X);            /* zoom 150% */
    printf("zoom -> scaled %dx%d px=%d py=%d\n", r.dw, r.dh, r.px, r.py);
    assert(r.dw == 480);
    dump("04_zoom150");
    hold(&r, K_LEFT, 30);
    dump("05_zoom150_panned_left");
    press(&r, K_Y); press(&r, K_Y);
    assert(r.dw == 320);

    press(&r, K_X); press(&r, K_X);            /* back to 150% so there is something to scroll */
    hold(&r, K_DOWN, 20);
    assert(r.py > 0);
    printf("scrolled: py=%d (max %d)\n", r.py, r.dh - 480);
    dump("03_zoom150_scrolled");
    hold(&r, K_DOWN, 300);                     /* to the bottom edge */
    assert(r.py == r.dh - 480);
    int pg = r.page;
    press(&r, K_DOWN);                         /* at bottom + DOWN press = next page */
    assert(r.page == pg + 1);
    printf("flip forward: now page %d (%s)\n", r.page, r.book.e[r.page].name);
    press(&r, K_UP);                           /* at top + UP press = previous page, at its bottom */
    assert(r.page == pg && r.py > 0);
    printf("flip back: page %d, py=%d (bottom)\n", r.page, r.py);
    dump("06_flip_back_bottom");

    press(&r, K_L);                            /* RTL: L = next page */
    assert(r.page == pg + 1);
    press(&r, K_R);                            /* RTL: R = previous */
    assert(r.page == pg);

    Input t = idle(); t.touch_down = 1; t.touching = 1; t.tx = 300; t.ty = 120;   /* tap right third */
    reader_update(&r, &t);
    t = idle(); t.touch_up = 1; t.tx = 300; t.ty = 120; reader_update(&r, &t);
    settle(&r);
    assert(r.page == pg - 1);                  /* RTL: right = previous */
    printf("touch tap right (RTL) -> page %d\n", r.page);

    press(&r, K_A); press(&r, K_A); press(&r, K_A);          /* walk to page3.png */
    printf("page %d = %s (png)\n", r.page, r.book.e[r.page].name);
    dump("07_png_page");
    press(&r, K_A);
    printf("page %d = %s\n", r.page, r.book.e[r.page].name);
    press(&r, K_A);                            /* last page: toast */
    assert(r.page == 4);
    dump("08_last_page_toast");

    press(&r, K_SELECT);                       /* single screen mode */
    assert(!g_set.dual);
    dump("09_single_screen");
    press(&r, K_SELECT);
    assert(g_set.dual);

    assert(reader_update(&r, &(Input){ .down = K_START }) == 1);
    reader_close(&r);
    int sp = -1; snprintf(p, sizeof p, "%s/manga/test.cbz", base);
    assert(progress_get(p, &sp) && sp == 4);
    printf("progress saved: page %d\n", sp);

    /* re-open resumes where we left off */
    assert(reader_open(&r, p, err, sizeof err) == 0);
    settle(&r);
    assert(r.page == 4 && r.src);
    printf("resume ok: page %d\n", r.page);
    reader_close(&r);

    /* ---- browser ---- */
    static Browser b;
    snprintf(p, sizeof p, "%s", base);
    browser_init(&b, p);
    printf("browser items in %s:", b.cwd); for (int i = 0; i < b.count; i++) printf(" [%d]%s", b.items[i].kind, b.items[i].name); printf("\n");
    browser_draw(&b, &top, &bot); dump("10_browser_root");
    char out[512]; Input in = idle();
    in.down = in.repeat = K_DOWN; browser_update(&b, &in, out, sizeof out);   /* select manga/ */
    in = idle(); in.down = K_A;
    assert(browser_update(&b, &in, out, sizeof out) == BR_NONE);              /* entered manga/ */
    printf("cwd now %s, items:", b.cwd); for (int i = 0; i < b.count; i++) printf(" [%d]%s", b.items[i].kind, b.items[i].name); printf("\n");
    browser_draw(&b, &top, &bot); dump("11_browser_manga");
    in = idle(); in.down = in.repeat = K_DOWN; browser_update(&b, &in, out, sizeof out);
    in = idle(); in.down = K_A;
    assert(browser_update(&b, &in, out, sizeof out) == BR_OPEN);
    printf("browser opens: %s\n", out);
    in = idle(); in.down = K_B; browser_update(&b, &in, out, sizeof out);
    printf("after B: %s\n", b.cwd);
    SettingsUI su; settingsui_init(&su); settingsui_draw(&su, &top, &bot); dump("12_settings");
    browser_free(&b);
    printf("ALL HOST TESTS PASSED\n");
    return 0;
}
