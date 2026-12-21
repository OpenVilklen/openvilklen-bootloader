#include "iso9660.h"

static uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

bool iso_mount(Iso *iso, IsoRead rd, void *ctx) {
    static uint8_t d[2048];
    iso->rd = rd; iso->ctx = ctx;
    iso->root_lba = iso->root_size = iso->jroot_lba = iso->jroot_size = 0;
    iso->label[0] = 0;
    for (uint32_t sec = 16; sec < 48; sec++) {
        if (!rd(ctx, (uint64_t)sec * 2048, 2048, d)) return false;
        if (memcmp(d + 1, "CD001", 5) != 0) return false;
        if (d[0] == 255) break;
        if (d[0] == 1 && !iso->root_lba) {                            /* primary volume descriptor */
            iso->root_lba = le32(d + 156 + 2); iso->root_size = le32(d + 156 + 10);
            int n = 32; while (n && d[40 + n - 1] == ' ') n--;
            memcpy(iso->label, d + 40, n); iso->label[n] = 0;
        } else if (d[0] == 2 && d[88] == '%' && d[89] == '/' && (d[90] == '@' || d[90] == 'C' || d[90] == 'E')) {
            iso->jroot_lba = le32(d + 156 + 2); iso->jroot_size = le32(d + 156 + 10);
        }
    }
    return iso->root_lba != 0;
}

/* build the visible name of a directory record into out (max 255); returns length */
static int rec_name(const uint8_t *r, bool joliet, char *out) {
    int nlen = r[32], n = 0; const uint8_t *nm = r + 33;
    if (joliet) {
        for (int i = 0; i + 1 < nlen && n < 255; i += 2) out[n++] = nm[i] == 0 ? (char)nm[i + 1] : '?';
    } else {
        const uint8_t *su = nm + nlen + ((nlen & 1) ? 0 : 1), *end = r + r[0];   /* system use area (Rock Ridge) */
        bool rr = false;
        while (su + 4 <= end) {
            uint8_t l = su[2];
            if (l < 4 || su + l > end) break;
            if (su[0] == 'N' && su[1] == 'M') {
                if (su[4] & 0x06) { n = 0; out[n++] = '.'; if (su[4] & 0x04) out[n++] = '.'; rr = true; break; }
                for (int i = 5; i < l && n < 255; i++) out[n++] = (char)su[i];
                rr = true;
                if (!(su[4] & 1)) break;                                         /* CONTINUE flag clear: name complete */
            }
            su += l;
        }
        if (!rr) {                                                               /* plain ISO name: drop ";1" and a trailing '.' */
            for (int i = 0; i < nlen && nm[i] != ';' && n < 255; i++) out[n++] = (char)nm[i];
            if (n > 1 && out[n - 1] == '.') n--;
        }
    }
    if (joliet) { for (int i = 0; i < n; i++) if (out[i] == ';') { n = i; break; } }
    out[n] = 0;
    return n;
}

static bool dir_find(Iso *iso, uint32_t lba, uint32_t size, bool joliet, const char *name, IsoFile *out) {
    static uint8_t sec[2048];
    char nm[256];
    for (uint32_t off = 0; off < size; off += 2048) {
        if (!iso->rd(iso->ctx, (uint64_t)lba * 2048 + off, 2048, sec)) return false;
        uint32_t p = 0;
        while (p < 2048) {
            const uint8_t *r = sec + p;
            if (r[0] == 0 || p + r[0] > 2048) break;                              /* padding up to the next sector */
            p += r[0];
            if (r[32] == 1 && (r[33] == 0 || r[33] == 1)) continue;               /* "." and ".." */
            rec_name(r, joliet, nm);
            if (kstreq_ci(nm, name)) {
                out->lba = le32(r + 2); out->size = le32(r + 10); out->dir = (r[25] & 2) != 0;
                return true;
            }
        }
    }
    return false;
}

static bool walk(Iso *iso, uint32_t lba, uint32_t size, bool joliet, const char *path, IsoFile *f) {
    char comp[256];
    while (*path == '/') path++;
    if (!*path) return false;
    for (;;) {
        int n = 0;
        while (*path && *path != '/' && n < 255) comp[n++] = *path++;
        comp[n] = 0;
        while (*path == '/') path++;
        if (!dir_find(iso, lba, size, joliet, comp, f)) return false;
        if (!*path) return true;
        if (!f->dir) return false;
        lba = f->lba; size = f->size;
    }
}

bool iso_open(Iso *iso, const char *path, IsoFile *f) {
    if (walk(iso, iso->root_lba, iso->root_size, false, path, f)) return true;
    return iso->jroot_lba && walk(iso, iso->jroot_lba, iso->jroot_size, true, path, f);
}

bool iso_read(Iso *iso, const IsoFile *f, uint32_t off, uint32_t len, void *dst) {
    if (off > f->size || len > f->size - off) return false;
    return iso->rd(iso->ctx, (uint64_t)f->lba * 2048 + off, len, dst);
}

void iso_expand(char *dst, size_t cap, const char *src, const char *iso_path, const char *label) {
    size_t n = 0;
    while (*src && n + 1 < cap) {
        const char *rep = NULL; size_t skip = 0;
        if (src[0] == '$' && src[1] == '{') {
            if (!memcmp(src, "${iso}", 6)) { rep = iso_path; skip = 6; }
            else if (!memcmp(src, "${label}", 8)) { rep = label; skip = 8; }
        }
        if (rep) { while (*rep && n + 1 < cap) dst[n++] = *rep++; src += skip; }
        else dst[n++] = *src++;
    }
    dst[n] = 0;
}
