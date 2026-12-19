#include "settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

Settings g_set = { 1, 1, 1, 3 };
char g_data_dir[256] = "";
char g_last_path[512] = "";

#define MAX_PROGRESS 200
typedef struct { char path[512]; int page; } Prog;
static Prog g_prog[MAX_PROGRESS];
static int g_nprog = 0;

static void file_path(char *out, size_t n, const char *name) {
    snprintf(out, n, "%s/%s", g_data_dir, name);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void settings_init(const char *data_dir) {
    strncpy(g_data_dir, data_dir, sizeof g_data_dir - 1);
    char parent[256];
    strncpy(parent, g_data_dir, sizeof parent - 1); parent[sizeof parent - 1] = 0;
    char *slash = strrchr(parent, '/');
    if (slash) { *slash = 0; mkdir(parent, 0777); }
    mkdir(g_data_dir, 0777);

    char p[320], line[640];
    file_path(p, sizeof p, "settings.cfg");
    FILE *f = fopen(p, "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq = 0;
            const char *k = line, *v = eq + 1;
            if (!strcmp(k, "rtl")) g_set.rtl = clampi(atoi(v), 0, 1);
            else if (!strcmp(k, "dual")) g_set.dual = clampi(atoi(v), 0, 1);
            else if (!strcmp(k, "smooth")) g_set.smooth = clampi(atoi(v), 0, 1);
            else if (!strcmp(k, "speed")) g_set.speed = clampi(atoi(v), 1, 5);
            else if (!strcmp(k, "last")) { strncpy(g_last_path, v, sizeof g_last_path - 1); g_last_path[sizeof g_last_path - 1] = 0; }
        }
        fclose(f);
    }

    file_path(p, sizeof p, "progress.txt");
    f = fopen(p, "r");
    g_nprog = 0;
    if (f) {
        while (g_nprog < MAX_PROGRESS && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\r\n")] = 0;
            char *tab = strchr(line, '\t');
            if (!tab) continue;
            *tab = 0;
            g_prog[g_nprog].page = atoi(line);
            strncpy(g_prog[g_nprog].path, tab + 1, sizeof g_prog[0].path - 1);
            g_prog[g_nprog].path[sizeof g_prog[0].path - 1] = 0;
            g_nprog++;
        }
        fclose(f);
    }
}

void settings_save(void) {
    if (!g_data_dir[0]) return;
    char p[320];
    file_path(p, sizeof p, "settings.cfg");
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "rtl=%d\ndual=%d\nsmooth=%d\nspeed=%d\nlast=%s\n",
            g_set.rtl, g_set.dual, g_set.smooth, g_set.speed, g_last_path);
    fclose(f);
}

int progress_get(const char *path, int *page) {
    for (int i = 0; i < g_nprog; i++)
        if (!strcmp(g_prog[i].path, path)) { if (page) *page = g_prog[i].page; return 1; }
    return 0;
}

void progress_set(const char *path, int page) {
    int i = 0;
    for (; i < g_nprog; i++) if (!strcmp(g_prog[i].path, path)) break;
    if (i == g_nprog) {                     /* new entry: insert at front */
        if (g_nprog < MAX_PROGRESS) g_nprog++;
        i = g_nprog - 1;
    }
    for (; i > 0; i--) g_prog[i] = g_prog[i - 1];   /* move to front (most recent first) */
    strncpy(g_prog[0].path, path, sizeof g_prog[0].path - 1);
    g_prog[0].path[sizeof g_prog[0].path - 1] = 0;
    g_prog[0].page = page;
}

void progress_save(void) {
    if (!g_data_dir[0]) return;
    char p[320];
    file_path(p, sizeof p, "progress.txt");
    FILE *f = fopen(p, "w");
    if (!f) return;
    for (int i = 0; i < g_nprog; i++) fprintf(f, "%d\t%s\n", g_prog[i].page, g_prog[i].path);
    fclose(f);
}
