#ifndef BROWSER_H
#define BROWSER_H
#include "gfx.h"
#include "input.h"

typedef enum { KIND_UP = 0, KIND_BOOKDIR = 1, KIND_DIR = 2, KIND_ARCHIVE = 3 } ItemKind;
typedef struct { char *name; int kind; } Item;

typedef struct {
    char cwd[512];
    Item *items; int count;
    int sel, top;
    char from[256];     /* folder we just left (to re-select it) */
    char msg[160];
    int dirty;
    int t_sx, t_sy, t_active;
} Browser;

typedef enum { BR_NONE, BR_OPEN, BR_SETTINGS, BR_EXIT } BrAction;

void browser_init(Browser *b, const char *start_dir);
void browser_free(Browser *b);
void browser_scan(Browser *b);
BrAction browser_update(Browser *b, const Input *in, char *out_path, size_t outsz);
void browser_draw(Browser *b, Screen *top, Screen *bot);

/* Settings screen */
typedef struct { int sel; int dirty; } SettingsUI;
void settingsui_init(SettingsUI *s);
int  settingsui_update(SettingsUI *s, const Input *in);   /* 1 = leave */
void settingsui_draw(SettingsUI *s, Screen *top, Screen *bot);

#endif
