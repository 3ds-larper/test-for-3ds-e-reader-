#ifndef READER_H
#define READER_H
#include "book.h"
#include "gfx.h"
#include "input.h"

typedef struct {
    Book book;
    int open;
    int page;              /* page currently shown (or failed to show) */
    int pending;           /* page requested, -1 if none */
    int pending_bottom;    /* when loaded, start at bottom edge */
    int loading;           /* 1 = requested, 2 = "Loading" drawn, decode next update */
    uint8_t *src; int sw, sh;        /* decoded page */
    uint8_t *scaled; int dw, dh;     /* page scaled for display */
    int zoom;              /* index into zoom table */
    int px, py;            /* top-left of viewport inside scaled image */
    int dirty;
    int overlay;           /* frames left to show page counter */
    char toast[48];
    int has_err;
    char err[128];
    /* touch tracking */
    int t_active, t_sx, t_lx, t_ly, t_moved, t_frames;
} Reader;

void reader_set_budget(unsigned long heap_bytes);
int  reader_open(Reader *r, const char *path, char *err, size_t errlen);
void reader_close(Reader *r);
/* returns 1 when the user wants to leave the reader */
int  reader_update(Reader *r, const Input *in);
void reader_draw(Reader *r, Screen *top, Screen *bot);

#endif
