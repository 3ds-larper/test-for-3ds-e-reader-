#ifndef BOOK_H
#define BOOK_H
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

typedef struct {
    char    *name;      /* zip: entry path inside archive; dir: file name */
    uint32_t off;       /* zip: local header offset */
    uint32_t csize, usize;
    uint16_t method;    /* zip: 0 stored, 8 deflate */
} BookEntry;

typedef struct {
    int        is_zip;
    FILE      *fp;      /* zip only */
    char       path[512];
    BookEntry *e;
    int        count;
} Book;

/* Opens a .cbz/.zip file or a folder of images. Returns 0 on success, else fills err. */
int  book_open(Book *b, const char *path, char *err, size_t errlen);
void book_close(Book *b);
/* Reads the raw (still-encoded) image file for page idx. Caller frees *out. */
int  book_load_raw(Book *b, int idx, uint8_t **out, size_t *len, char *err, size_t errlen);

int  is_image_name(const char *name);
int  is_archive_name(const char *name);
int  natural_cmp(const char *a, const char *b);
const char *path_basename(const char *path);
void path_join(char *out, size_t outsz, const char *dir, const char *name);

#endif
