#ifndef SETTINGS_H
#define SETTINGS_H
#include <stddef.h>

typedef struct {
    int rtl;      /* 1 = right-to-left (manga), 0 = left-to-right */
    int dual;     /* 1 = image spans both screens, 0 = top screen only */
    int smooth;   /* 1 = smooth downscale, 0 = fast nearest */
    int speed;    /* scroll speed 1..5 */
} Settings;

extern Settings g_set;
extern char g_data_dir[256];   /* where settings/progress are stored */
extern char g_last_path[512];  /* last opened book ("Continue reading") */

void settings_init(const char *data_dir);   /* creates the folder and loads files */
void settings_save(void);

/* Reading progress, remembered per book path (most recent 200 books). */
int  progress_get(const char *path, int *page);
void progress_set(const char *path, int page);
void progress_save(void);

#endif
