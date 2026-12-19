#ifndef INPUT_H
#define INPUT_H
#include <stdint.h>

/* Platform-independent input snapshot (main.c fills it from libctru). */
enum {
    K_A = 1 << 0, K_B = 1 << 1, K_X = 1 << 2, K_Y = 1 << 3,
    K_L = 1 << 4, K_R = 1 << 5, K_START = 1 << 6, K_SELECT = 1 << 7,
    K_UP = 1 << 8, K_DOWN = 1 << 9, K_LEFT = 1 << 10, K_RIGHT = 1 << 11
};

typedef struct {
    uint32_t down;    /* newly pressed this frame */
    uint32_t held;    /* currently held */
    uint32_t repeat;  /* newly pressed or auto-repeating */
    int cx, cy;       /* circle pad, about -156..156, cy>0 = up */
    int touching;     /* finger currently on the touch screen */
    int tx, ty;       /* last known touch position */
    int touch_down;   /* touch started this frame */
    int touch_up;     /* touch ended this frame */
} Input;

#endif
