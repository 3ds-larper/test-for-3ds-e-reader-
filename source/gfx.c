#include "gfx.h"
#include "font5x7.h"
#include <string.h>

static inline uint8_t *px_at(Screen *s, int x, int y) {
    return s->fb + ((size_t)x * SCR_H + (size_t)(SCR_H - 1 - y)) * 3;
}

void gfx_fill(Screen *s, int x, int y, int w, int h, Color c) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > s->w ? s->w : x + w;
    int y1 = y + h > SCR_H ? SCR_H : y + h;
    uint8_t b = c & 0xFF, g = (c >> 8) & 0xFF, r = (c >> 16) & 0xFF;
    for (int xx = x0; xx < x1; xx++)
        for (int yy = y0; yy < y1; yy++) {
            uint8_t *p = px_at(s, xx, yy);
            p[0] = b; p[1] = g; p[2] = r;
        }
}

int gfx_text_width(int scale, int nchars) { return nchars * 6 * scale; }

/* Reduce arbitrary bytes (UTF-8 etc.) to printable ASCII. */
static int sanitize(const char *in, char *out, int outsz) {
    int n = 0;
    for (; *in && n < outsz - 1; in++) {
        unsigned char ch = (unsigned char)*in;
        if (ch < 0x20 || ch == 0x7F) continue;
        if (ch < 0x7F) out[n++] = (char)ch;
        else if ((ch & 0xC0) == 0x80) continue;   /* UTF-8 continuation byte */
        else out[n++] = '?';
    }
    out[n] = 0;
    return n;
}

static void glyph(Screen *s, int x, int y, int scale, Color c, char ch) {
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *g = font5x7[ch - 32];
    for (int col = 0; col < 5; col++)
        for (int row = 0; row < 8; row++)
            if (g[col] & (1 << row))
                gfx_fill(s, x + col * scale, y + row * scale, scale, scale, c);
}

int gfx_text_n(Screen *s, int x, int y, int scale, Color c, const char *str, int max_chars) {
    char buf[512];
    int n = sanitize(str, buf, sizeof buf);
    if (max_chars < 1) return x;
    if (n > max_chars) {
        if (max_chars > 3) { memcpy(buf + max_chars - 3, "...", 4); n = max_chars; }
        else { buf[max_chars] = 0; n = max_chars; }
    }
    for (int i = 0; i < n; i++, x += 6 * scale)
        if (buf[i] != ' ') glyph(s, x, y, scale, c, buf[i]);
    return x;
}

int gfx_text(Screen *s, int x, int y, int scale, Color c, const char *str) {
    return gfx_text_n(s, x, y, scale, c, str, 500);
}

void gfx_blit_view(Screen *s, const Image *img, int src_x0, int src_y0,
                   int dst_x0, int dst_y0, int dst_w, int dst_h, Color bg) {
    uint8_t bb = bg & 0xFF, bgc = (bg >> 8) & 0xFF, br = (bg >> 16) & 0xFF;
    int x0 = dst_x0 < 0 ? 0 : dst_x0;
    int y0 = dst_y0 < 0 ? 0 : dst_y0;
    int x1 = dst_x0 + dst_w > s->w ? s->w : dst_x0 + dst_w;
    int y1 = dst_y0 + dst_h > SCR_H ? SCR_H : dst_y0 + dst_h;
    for (int dx = x0; dx < x1; dx++) {
        int sx = src_x0 + (dx - dst_x0);
        int col_ok = img && img->px && sx >= 0 && sx < img->w;
        uint8_t *col = s->fb + (size_t)dx * SCR_H * 3;
        for (int dy = y0; dy < y1; dy++) {
            int sy = src_y0 + (dy - dst_y0);
            uint8_t *p = col + (size_t)(SCR_H - 1 - dy) * 3;
            if (col_ok && sy >= 0 && sy < img->h) {
                const uint8_t *q = img->px + ((size_t)sy * img->w + sx) * 3;
                p[0] = q[2]; p[1] = q[1]; p[2] = q[0];
            } else {
                p[0] = bb; p[1] = bgc; p[2] = br;
            }
        }
    }
}
