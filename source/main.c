/* MangaReader 3DS - entry point. Software-rendered, so no GPU/shader code is needed. */
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "browser.h"
#include "gfx.h"
#include "input.h"
#include "reader.h"
#include "settings.h"

/* Give nearly all RAM to the normal heap (image buffers); only a small linear heap
   is needed for the screen framebuffers. The libctru default would cap the heap at 24 MB. */
u32 __ctru_linear_heap_size = 6 * 1024 * 1024;

#define DATA_DIR "sdmc:/3ds/MangaReader3DS"
#define LIBRARY_DIR "sdmc:/manga"

typedef enum { ST_BROWSER, ST_SETTINGS, ST_READER } State;

static uint32_t map_keys(u32 k) {
    uint32_t o = 0;
    if (k & KEY_A) o |= K_A;
    if (k & KEY_B) o |= K_B;
    if (k & KEY_X) o |= K_X;
    if (k & KEY_Y) o |= K_Y;
    if (k & KEY_L) o |= K_L;
    if (k & KEY_R) o |= K_R;
    if (k & KEY_START) o |= K_START;
    if (k & KEY_SELECT) o |= K_SELECT;
    if (k & KEY_DUP) o |= K_UP;
    if (k & KEY_DDOWN) o |= K_DOWN;
    if (k & KEY_DLEFT) o |= K_LEFT;
    if (k & KEY_DRIGHT) o |= K_RIGHT;
    return o;
}

int main(void) {
    gfxInit(GSP_BGR8_OES, GSP_BGR8_OES, false);
    /* Single buffered: we only redraw when something changed. */
    gfxSetDoubleBuffering(GFX_TOP, false);
    gfxSetDoubleBuffering(GFX_BOTTOM, false);

    settings_init(DATA_DIR);
    mkdir(LIBRARY_DIR, 0777);
    reader_set_budget(envGetHeapSize());

    static Browser br;
    static Reader rd;
    SettingsUI sui;
    char start[512];
    {   /* start in the library folder if it exists, else the SD root */
        struct stat st;
        snprintf(start, sizeof start, "%s", (stat(LIBRARY_DIR, &st) == 0) ? LIBRARY_DIR : "sdmc:/");
    }
    browser_init(&br, start);
    settingsui_init(&sui);

    State state = ST_BROWSER;
    int last_tx = 0, last_ty = 0, first = 1;
    char path[512];

    while (aptMainLoop()) {
        hidScanInput();
        u32 kd = hidKeysDown(), kh = hidKeysHeld(), ku = hidKeysUp(), kr = hidKeysDownRepeat();
        Input in;
        memset(&in, 0, sizeof in);
        in.down = map_keys(kd); in.held = map_keys(kh); in.repeat = map_keys(kr);
        /* circle pad also moves through menus (kept out of 'down'/'held' so the reader doesn't double-scroll) */
        if (kr & KEY_CPAD_UP) in.repeat |= K_UP;
        if (kr & KEY_CPAD_DOWN) in.repeat |= K_DOWN;
        touchPosition tp; hidTouchRead(&tp);
        if (kh & KEY_TOUCH) { last_tx = tp.px; last_ty = tp.py; in.touching = 1; }
        if (kd & KEY_TOUCH) { last_tx = tp.px; last_ty = tp.py; }
        in.tx = last_tx; in.ty = last_ty;
        in.touch_down = (kd & KEY_TOUCH) != 0;
        in.touch_up = (ku & KEY_TOUCH) != 0;
        circlePosition cp; hidCircleRead(&cp);
        in.cx = cp.dx; in.cy = cp.dy;

        Screen top = { gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL), TOP_W };
        Screen bot = { gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL), BOT_W };
        int redraw = first; first = 0;

        if (state == ST_BROWSER) {
            BrAction a = browser_update(&br, &in, path, sizeof path);
            if (a == BR_EXIT) break;
            if (a == BR_SETTINGS) { state = ST_SETTINGS; settingsui_init(&sui); redraw = 1; }
            if (a == BR_OPEN) {
                char err[128] = "";
                if (reader_open(&rd, path, err, sizeof err) == 0) { state = ST_READER; redraw = 1; }
                else { snprintf(br.msg, sizeof br.msg, "%s", err); br.dirty = 1; }
            }
            if (br.dirty || redraw) { browser_draw(&br, &top, &bot); redraw = 1; }
        } else if (state == ST_SETTINGS) {
            if (settingsui_update(&sui, &in)) { state = ST_BROWSER; br.dirty = 1; browser_draw(&br, &top, &bot); redraw = 1; }
            else if (sui.dirty || redraw) { settingsui_draw(&sui, &top, &bot); redraw = 1; }
        } else {
            if (reader_update(&rd, &in)) {
                reader_close(&rd);
                state = ST_BROWSER; br.dirty = 1;
                browser_scan(&br);       /* refresh progress tags etc. */
                browser_draw(&br, &top, &bot); redraw = 1;
            } else if (rd.dirty) { reader_draw(&rd, &top, &bot); redraw = 1; }
        }

        if (redraw) { gfxFlushBuffers(); gfxSwapBuffers(); }
        gspWaitForVBlank();
    }

    if (rd.open) reader_close(&rd);
    settings_save();
    progress_save();
    browser_free(&br);
    gfxExit();
    return 0;
}
