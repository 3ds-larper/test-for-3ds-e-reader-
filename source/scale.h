#ifndef SCALE_H
#define SCALE_H
#include <stdint.h>
/* Resample an RGB888 image to dw x dh. Returns malloc'd buffer (caller frees) or NULL.
   smooth=1: area-average when shrinking (sharp text), smooth=0: nearest neighbour. */
uint8_t *scale_rgb(const uint8_t *src, int sw, int sh, int dw, int dh, int smooth);
#endif
