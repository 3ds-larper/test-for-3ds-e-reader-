#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#include <stddef.h>

#define SCR_H  240
#define TOP_W  400
#define BOT_W  320

typedef uint32_t Color;            /* 0xRRGGBB */
#define RGB(r,g,b) (((Color)(r) << 16) | ((Color)(g) << 8) | (Color)(b))

/* A 3DS screen framebuffer: BGR8, stored column-major, bottom-to-top. */
typedef struct { uint8_t *fb; int w; } Screen;

/* Row-major RGB888 image. */
typedef struct { const uint8_t *px; int w, h; } Image;

void gfx_fill(Screen *s, int x, int y, int w, int h, Color c);
/* Draw text (ASCII only; other bytes shown as '?'). Truncates with "..." after max_chars cells.
   Returns the x position after the last glyph. */
int  gfx_text_n(Screen *s, int x, int y, int scale, Color c, const char *str, int max_chars);
int  gfx_text(Screen *s, int x, int y, int scale, Color c, const char *str);
int  gfx_text_width(int scale, int nchars);
/* Copy a window of img into a rectangle of the screen; outside the image = bg.
   Screen pixel (dst_x0+i, dst_y0+j) shows image pixel (src_x0+i, src_y0+j). */
void gfx_blit_view(Screen *s, const Image *img, int src_x0, int src_y0,
                   int dst_x0, int dst_y0, int dst_w, int dst_h, Color bg);
#endif
