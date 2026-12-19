#include "book.h"
#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "stb_image.h"   /* for stbi_zlib_decode_noheader_buffer (raw deflate) */

#define MAX_RAW_BYTES (48u * 1024u * 1024u)
#define MAX_CD_BYTES  (16u * 1024u * 1024u)

static void seterr(char *err, size_t n, const char *msg) {
    if (err && n) { strncpy(err, msg, n - 1); err[n - 1] = 0; }
}

/* ---------- small helpers ---------- */

static int has_ext(const char *name, const char *const *exts) {
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    for (int i = 0; exts[i]; i++) {
        const char *a = dot + 1, *b = exts[i];
        while (*a && *b && tolower((unsigned char)*a) == *b) { a++; b++; }
        if (!*a && !*b) return 1;
    }
    return 0;
}
int is_image_name(const char *name) {
    static const char *const ex[] = { "jpg", "jpeg", "png", "bmp", NULL };
    return has_ext(name, ex);
}
int is_archive_name(const char *name) {
    static const char *const ex[] = { "cbz", "zip", NULL };
    return has_ext(name, ex);
}

const char *path_basename(const char *path) {
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

void path_join(char *out, size_t outsz, const char *dir, const char *name) {
    size_t n = strlen(dir);
    if (n && dir[n - 1] == '/') snprintf(out, outsz, "%s%s", dir, name);
    else snprintf(out, outsz, "%s/%s", dir, name);
}

int natural_cmp(const char *a, const char *b) {
    const char *oa = a, *ob = b;
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            const char *za = a, *zb = b;
            while (*za == '0') za++;
            while (*zb == '0') zb++;
            const char *ea = za, *eb = zb;
            while (isdigit((unsigned char)*ea)) ea++;
            while (isdigit((unsigned char)*eb)) eb++;
            size_t la = (size_t)(ea - za), lb = (size_t)(eb - zb);
            if (la != lb) return la < lb ? -1 : 1;
            int c = memcmp(za, zb, la);
            if (c) return c < 0 ? -1 : 1;
            while (isdigit((unsigned char)*a)) a++;
            while (isdigit((unsigned char)*b)) b++;
        } else {
            int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
            if (ca != cb) return ca < cb ? -1 : 1;
            a++; b++;
        }
    }
    if (*a) return 1;
    if (*b) return -1;
    return strcmp(oa, ob);
}

static int entry_cmp(const void *x, const void *y) {
    return natural_cmp(((const BookEntry *)x)->name, ((const BookEntry *)y)->name);
}

static int add_entry(Book *b, int *cap, const char *name, size_t nlen,
                     uint32_t off, uint32_t cs, uint32_t us, uint16_t method) {
    if (b->count == *cap) {
        int nc = *cap ? *cap * 2 : 64;
        BookEntry *ne = (BookEntry *)realloc(b->e, sizeof(BookEntry) * (size_t)nc);
        if (!ne) return -1;
        b->e = ne; *cap = nc;
    }
    char *copy = (char *)malloc(nlen + 1);
    if (!copy) return -1;
    memcpy(copy, name, nlen);
    copy[nlen] = 0;
    BookEntry *en = &b->e[b->count++];
    en->name = copy; en->off = off; en->csize = cs; en->usize = us; en->method = method;
    return 0;
}

static inline uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* ---------- ZIP / CBZ ---------- */

static int open_zip(Book *b, char *err, size_t el) {
    b->fp = fopen(b->path, "rb");
    if (!b->fp) { seterr(err, el, "Cannot open file"); return -1; }
    fseek(b->fp, 0, SEEK_END);
    long fsize = ftell(b->fp);
    if (fsize < 22) { seterr(err, el, "Not a zip file"); return -1; }

    long tail = fsize < 65557 ? fsize : 65557;
    uint8_t *buf = (uint8_t *)malloc((size_t)tail);
    if (!buf) { seterr(err, el, "Out of memory"); return -1; }
    fseek(b->fp, fsize - tail, SEEK_SET);
    if (fread(buf, 1, (size_t)tail, b->fp) != (size_t)tail) { free(buf); seterr(err, el, "Read error"); return -1; }

    long eocd = -1;
    for (long i = tail - 22; i >= 0; i--)
        if (buf[i] == 0x50 && buf[i + 1] == 0x4b && buf[i + 2] == 0x05 && buf[i + 3] == 0x06) { eocd = i; break; }
    if (eocd < 0) { free(buf); seterr(err, el, "Not a zip file (no directory)"); return -1; }

    uint32_t total = rd16(buf + eocd + 10);
    uint32_t cd_size = rd32(buf + eocd + 12);
    uint32_t cd_off = rd32(buf + eocd + 16);
    free(buf);
    if (total == 0xFFFF || cd_size == 0xFFFFFFFFu || cd_off == 0xFFFFFFFFu) {
        seterr(err, el, "Zip64 archives are not supported"); return -1;
    }
    if (cd_size > MAX_CD_BYTES || (long)cd_off + (long)cd_size > fsize) {
        seterr(err, el, "Corrupt zip directory"); return -1;
    }

    uint8_t *cd = (uint8_t *)malloc(cd_size ? cd_size : 1);
    if (!cd) { seterr(err, el, "Out of memory"); return -1; }
    fseek(b->fp, (long)cd_off, SEEK_SET);
    if (fread(cd, 1, cd_size, b->fp) != cd_size) { free(cd); seterr(err, el, "Read error"); return -1; }

    int cap = 0;
    const uint8_t *p = cd, *end = cd + cd_size;
    for (uint32_t i = 0; i < total; i++) {
        if (p + 46 > end || rd32(p) != 0x02014b50u) break;
        uint16_t flags = rd16(p + 8), method = rd16(p + 10);
        uint32_t cs = rd32(p + 20), us = rd32(p + 24);
        uint16_t nl = rd16(p + 28), xl = rd16(p + 30), cl = rd16(p + 32);
        uint32_t lho = rd32(p + 42);
        if (p + 46 + nl > end) break;
        const char *name = (const char *)(p + 46);
        char tmp[512];
        size_t nn = nl < sizeof tmp - 1 ? nl : sizeof tmp - 1;
        memcpy(tmp, name, nn); tmp[nn] = 0;

        const char *base = path_basename(tmp);
        int ok = !(flags & 1)                       /* not encrypted */
              && (method == 0 || method == 8)
              && nn > 0 && tmp[nn - 1] != '/'
              && base[0] != '.'                     /* skips ._resource files */
              && strncmp(tmp, "__MACOSX/", 9) != 0
              && is_image_name(tmp)
              && us <= MAX_RAW_BYTES;
        if (ok && add_entry(b, &cap, tmp, nn, lho, cs, us, method) != 0) {
            free(cd); seterr(err, el, "Out of memory"); return -1;
        }
        p += 46 + nl + xl + cl;
    }
    free(cd);
    if (b->count == 0) { seterr(err, el, "No JPG/PNG/BMP pages in archive"); return -1; }
    qsort(b->e, (size_t)b->count, sizeof(BookEntry), entry_cmp);
    b->is_zip = 1;
    return 0;
}

static int load_zip(Book *b, BookEntry *e, uint8_t **out, size_t *len, char *err, size_t el) {
    uint8_t hdr[30];
    if (fseek(b->fp, (long)e->off, SEEK_SET) != 0 || fread(hdr, 1, 30, b->fp) != 30
        || rd32(hdr) != 0x04034b50u) { seterr(err, el, "Bad zip entry"); return -1; }
    long data_off = (long)e->off + 30 + rd16(hdr + 26) + rd16(hdr + 28);
    uint8_t *cbuf = (uint8_t *)malloc(e->csize ? e->csize : 1);
    if (!cbuf) { seterr(err, el, "Out of memory"); return -1; }
    if (fseek(b->fp, data_off, SEEK_SET) != 0 || fread(cbuf, 1, e->csize, b->fp) != e->csize) {
        free(cbuf); seterr(err, el, "Read error"); return -1;
    }
    if (e->method == 0) { *out = cbuf; *len = e->csize; return 0; }

    uint8_t *obuf = (uint8_t *)malloc(e->usize ? e->usize : 1);
    if (!obuf) { free(cbuf); seterr(err, el, "Out of memory"); return -1; }
    int n = stbi_zlib_decode_noheader_buffer((char *)obuf, (int)e->usize, (const char *)cbuf, (int)e->csize);
    free(cbuf);
    if (n < 0) { free(obuf); seterr(err, el, "Decompression failed"); return -1; }
    *out = obuf; *len = (size_t)n;
    return 0;
}

/* ---------- folder of images ---------- */

static int open_dir(Book *b, char *err, size_t el) {
    DIR *d = opendir(b->path);
    if (!d) { seterr(err, el, "Cannot open folder"); return -1; }
    int cap = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.' || !is_image_name(de->d_name)) continue;
        char full[768]; path_join(full, sizeof full, b->path, de->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (add_entry(b, &cap, de->d_name, strlen(de->d_name), 0, (uint32_t)st.st_size, (uint32_t)st.st_size, 0) != 0) {
            closedir(d); seterr(err, el, "Out of memory"); return -1;
        }
    }
    closedir(d);
    if (b->count == 0) { seterr(err, el, "No JPG/PNG/BMP images in folder"); return -1; }
    qsort(b->e, (size_t)b->count, sizeof(BookEntry), entry_cmp);
    b->is_zip = 0;
    return 0;
}

static int load_file(Book *b, BookEntry *e, uint8_t **out, size_t *len, char *err, size_t el) {
    char full[768]; path_join(full, sizeof full, b->path, e->name);
    FILE *f = fopen(full, "rb");
    if (!f) { seterr(err, el, "Cannot open image"); return -1; }
    if (e->usize > MAX_RAW_BYTES) { fclose(f); seterr(err, el, "Image file too large"); return -1; }
    uint8_t *buf = (uint8_t *)malloc(e->usize ? e->usize : 1);
    if (!buf) { fclose(f); seterr(err, el, "Out of memory"); return -1; }
    size_t n = fread(buf, 1, e->usize, f);
    fclose(f);
    if (n != e->usize) { free(buf); seterr(err, el, "Read error"); return -1; }
    *out = buf; *len = n;
    return 0;
}

/* ---------- public API ---------- */

int book_open(Book *b, const char *path, char *err, size_t el) {
    memset(b, 0, sizeof *b);
    strncpy(b->path, path, sizeof b->path - 1);
    struct stat st;
    if (stat(path, &st) != 0) { seterr(err, el, "Path not found"); return -1; }
    int rc = S_ISDIR(st.st_mode) ? open_dir(b, err, el) : open_zip(b, err, el);
    if (rc != 0) { book_close(b); return -1; }
    return 0;
}

void book_close(Book *b) {
    if (b->fp) fclose(b->fp);
    for (int i = 0; i < b->count; i++) free(b->e[i].name);
    free(b->e);
    memset(b, 0, sizeof *b);
}

int book_load_raw(Book *b, int idx, uint8_t **out, size_t *len, char *err, size_t el) {
    if (idx < 0 || idx >= b->count) { seterr(err, el, "Page out of range"); return -1; }
    return b->is_zip ? load_zip(b, &b->e[idx], out, len, err, el)
                     : load_file(b, &b->e[idx], out, len, err, el);
}
