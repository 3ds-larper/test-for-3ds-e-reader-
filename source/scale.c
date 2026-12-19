#include "scale.h"
#include <stdlib.h>

uint8_t *scale_rgb(const uint8_t *src, int sw, int sh, int dw, int dh, int smooth) {
    if (!src || sw < 1 || sh < 1 || dw < 1 || dh < 1) return NULL;
    uint8_t *dst = (uint8_t *)malloc((size_t)dw * dh * 3);
    if (!dst) return NULL;

    int *xs = (int *)malloc(sizeof(int) * (size_t)(dw + 1));
    int *ys = (int *)malloc(sizeof(int) * (size_t)(dh + 1));
    if (!xs || !ys) { free(xs); free(ys); free(dst); return NULL; }
    for (int i = 0; i <= dw; i++) xs[i] = (int)(((int64_t)i * sw) / dw);
    for (int i = 0; i <= dh; i++) ys[i] = (int)(((int64_t)i * sh) / dh);

    int shrinking = smooth && (dw < sw || dh < sh);
    if (!shrinking) {
        /* nearest neighbour, sampling at pixel centres */
        for (int y = 0; y < dh; y++) {
            int sy = (int)((((int64_t)y * 2 + 1) * sh) / ((int64_t)dh * 2));
            if (sy >= sh) sy = sh - 1;
            const uint8_t *row = src + (size_t)sy * sw * 3;
            uint8_t *out = dst + (size_t)y * dw * 3;
            for (int x = 0; x < dw; x++) {
                int sx = (int)((((int64_t)x * 2 + 1) * sw) / ((int64_t)dw * 2));
                if (sx >= sw) sx = sw - 1;
                const uint8_t *p = row + (size_t)sx * 3;
                out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
                out += 3;
            }
        }
        free(xs); free(ys);
        return dst;
    }

    /* area average: accumulate source rows into one row of sums per destination row */
    uint32_t *acc = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)dw * 3);
    if (!acc) { free(xs); free(ys); free(dst); return NULL; }
    for (int y = 0; y < dh; y++) {
        int y0 = ys[y], y1 = ys[y + 1];
        if (y1 <= y0) y1 = y0 + 1;
        if (y1 > sh) { y1 = sh; if (y0 >= sh) y0 = sh - 1; }
        for (int i = 0; i < dw * 3; i++) acc[i] = 0;
        for (int sy = y0; sy < y1; sy++) {
            const uint8_t *row = src + (size_t)sy * sw * 3;
            for (int x = 0; x < dw; x++) {
                int x0 = xs[x], x1 = xs[x + 1];
                if (x1 <= x0) x1 = x0 + 1;
                if (x1 > sw) { x1 = sw; if (x0 >= sw) x0 = sw - 1; }
                const uint8_t *p = row + (size_t)x0 * 3;
                uint32_t r = 0, g = 0, b = 0;
                for (int sx = x0; sx < x1; sx++, p += 3) { r += p[0]; g += p[1]; b += p[2]; }
                acc[x * 3] += r; acc[x * 3 + 1] += g; acc[x * 3 + 2] += b;
            }
        }
        uint8_t *out = dst + (size_t)y * dw * 3;
        for (int x = 0; x < dw; x++) {
            int x0 = xs[x], x1 = xs[x + 1];
            if (x1 <= x0) x1 = x0 + 1;
            if (x1 > sw) { x1 = sw; if (x0 >= sw) x0 = sw - 1; }
            uint32_t cnt = (uint32_t)(x1 - x0) * (uint32_t)(y1 - y0);
            out[x * 3]     = (uint8_t)(acc[x * 3] / cnt);
            out[x * 3 + 1] = (uint8_t)(acc[x * 3 + 1] / cnt);
            out[x * 3 + 2] = (uint8_t)(acc[x * 3 + 2] / cnt);
        }
    }
    free(acc); free(xs); free(ys);
    return dst;
}
