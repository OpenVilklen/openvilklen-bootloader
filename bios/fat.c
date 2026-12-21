/* Read-only FAT12/16/32 driver (512-byte sectors) with long file name support. */
#include "fat.h"

static uint8_t  drv, fat_type, spc;
static uint32_t lba0, fat_lba, root_lba, root_sectors, data_lba, root_cluster, nclusters;

static uint8_t  secbuf[512];
static uint32_t secbuf_lba = 0xFFFFFFFFu;
static uint8_t  stage[64 * 512];

#define EOC 0xFFFFFFFFu
static uint16_t le16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return le16(p) | ((uint32_t)le16(p + 2) << 16); }

static bool read_sector(uint32_t lba) {
    if (lba == secbuf_lba) return true;
    if (!disk_read(drv, lba, 1, secbuf)) { secbuf_lba = 0xFFFFFFFFu; return false; }
    secbuf_lba = lba;
    return true;
}

bool fat_mount(uint8_t drive, uint32_t part_lba) {
    drv = drive; lba0 = part_lba; secbuf_lba = 0xFFFFFFFFu;
    if (!read_sector(lba0)) return false;
    const uint8_t *p = secbuf;
    if (p[510] != 0x55 || p[511] != 0xAA || le16(p + 11) != 512 || !p[13]) return false;
    spc = p[13];
    uint32_t rsvd = le16(p + 14), nfats = p[16], rootent = le16(p + 17);
    uint32_t tot = le16(p + 19) ? le16(p + 19) : le32(p + 32);
    uint32_t fatsz = le16(p + 22) ? le16(p + 22) : le32(p + 36);
    root_cluster = le32(p + 44);
    root_sectors = (rootent * 32 + 511) / 512;
    fat_lba = lba0 + rsvd;
    root_lba = fat_lba + nfats * fatsz;
    data_lba = root_lba + root_sectors;
    nclusters = (tot - (rsvd + nfats * fatsz + root_sectors)) / spc;
    fat_type = nclusters < 4085 ? 12 : nclusters < 65525 ? 16 : 32;
    if (fat_type != 32) root_cluster = 0;
    return true;
}

static uint32_t cluster_lba(uint32_t c) { return data_lba + (c - 2) * spc; }

static uint32_t fat_next(uint32_t c) {
    uint32_t v;
    if (fat_type == 32) {
        if (!read_sector(fat_lba + (c * 4) / 512)) return EOC;
        v = le32(secbuf + (c * 4) % 512) & 0x0FFFFFFF;
        return v >= 0x0FFFFFF8 || v < 2 ? EOC : v;
    }
    if (fat_type == 16) {
        if (!read_sector(fat_lba + (c * 2) / 512)) return EOC;
        v = le16(secbuf + (c * 2) % 512);
        return v >= 0xFFF8 || v < 2 ? EOC : v;
    }
    uint32_t off = c + c / 2; uint8_t b0, b1;
    if (!read_sector(fat_lba + off / 512)) return EOC;
    b0 = secbuf[off % 512];
    if (!read_sector(fat_lba + (off + 1) / 512)) return EOC;
    b1 = secbuf[(off + 1) % 512];
    v = b0 | (b1 << 8);
    v = (c & 1) ? v >> 4 : v & 0xFFF;
    return v >= 0xFF8 || v < 2 ? EOC : v;
}

static uint8_t sfn_sum(const uint8_t *p) {
    uint8_t s = 0;
    for (int i = 0; i < 11; i++) s = (uint8_t)(((s & 1) << 7) + (s >> 1) + p[i]);
    return s;
}

static bool dir_find(uint32_t dir_cluster, const char *name, FatFile *out) {
    char lfn[262]; bool have = false; uint8_t sum = 0;
    uint32_t c = dir_cluster;
    for (;;) {
        uint32_t lba, nsec;
        if (c == 0) { lba = root_lba; nsec = root_sectors; }
        else { if (c == EOC) return false; lba = cluster_lba(c); nsec = spc; }
        for (uint32_t s = 0; s < nsec; s++) {
            if (!read_sector(lba + s)) return false;
            for (int e = 0; e < 16; e++) {
                const uint8_t *p = secbuf + e * 32;
                if (p[0] == 0) return false;
                if (p[0] == 0xE5) { have = false; continue; }
                uint8_t attr = p[11];
                if (attr == 0x0F) {                              /* long-name fragment */
                    if (p[0] & 0x40) { memset(lfn, 0, sizeof lfn); have = true; sum = p[13]; }
                    int idx = ((p[0] & 0x1F) - 1) * 13;
                    static const uint8_t off[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
                    for (int k = 0; k < 13 && idx + k < 255; k++) {
                        uint16_t ch = le16(p + off[k]);
                        if (ch == 0 || ch == 0xFFFF) break;
                        lfn[idx + k] = ch < 0x80 ? (char)ch : '?';
                    }
                    continue;
                }
                if (attr & 0x08) { have = false; continue; }      /* volume label */
                bool match = have && sum == sfn_sum(p) && kstreq_ci(lfn, name);
                if (!match) {
                    char sfn[13]; int k = 0;
                    for (int i = 0; i < 8 && p[i] != ' '; i++) sfn[k++] = (char)p[i];
                    if (p[8] != ' ') { sfn[k++] = '.'; for (int i = 8; i < 11 && p[i] != ' '; i++) sfn[k++] = (char)p[i]; }
                    sfn[k] = 0;
                    match = kstreq_ci(sfn, name);
                }
                have = false;
                if (match) {
                    out->cluster = le16(p + 26) | (fat_type == 32 ? (uint32_t)le16(p + 20) << 16 : 0);
                    out->size = le32(p + 28);
                    out->dir = (attr & 0x10) != 0;
                    if (out->cluster == 0 && out->dir) out->cluster = root_cluster;
                    return true;
                }
            }
        }
        if (dir_cluster == 0) return false;                      /* fixed root directory ends here */
        c = fat_next(c);
    }
}

bool fat_open(const char *path, FatFile *f) {
    uint32_t cur = root_cluster;                                  /* 0 for the FAT12/16 fixed root */
    char comp[256];
    while (*path == '/') path++;
    if (!*path) return false;
    for (;;) {
        int n = 0;
        while (*path && *path != '/' && n < 255) comp[n++] = *path++;
        comp[n] = 0;
        while (*path == '/') path++;
        if (!dir_find(cur, comp, f)) return false;
        if (!*path) return true;
        if (!f->dir) return false;
        cur = f->cluster;
    }
}

bool fat_read_range(const FatFile *f, uint32_t off, uint32_t len, void *dst) {
    if (off > f->size || len > f->size - off) return false;
    uint32_t cb = spc * 512u, c = f->cluster;
    for (uint32_t i = off / cb; i; i--) { c = fat_next(c); if (c == EOC) return false; }
    uint32_t in = off % cb;
    uint8_t *d = dst;
    while (len) {
        if (c == EOC) return false;
        uint32_t first = c, last = c, run = 1, n;
        for (;;) {                                                /* coalesce physically contiguous clusters */
            n = fat_next(last);
            if (n == last + 1 && (run + 1) * spc <= 64) { last = n; run++; } else break;
        }
        uint32_t avail = run * cb - in, take = len < avail ? len : avail;
        uint32_t sec = in / 512, nsec = (in + take - 1) / 512 - sec + 1, lba = cluster_lba(first) + sec, inoff = in % 512;
        uint32_t left = take;
        while (nsec) {
            uint32_t chunk = nsec > 64 ? 64 : nsec;
            uint32_t bytes = chunk * 512 - inoff; if (bytes > left) bytes = left;
            if (inoff == 0 && bytes == chunk * 512) { if (!disk_read(drv, lba, chunk, d)) return false; }
            else { if (!disk_read(drv, lba, chunk, stage)) return false; memcpy(d, stage + inoff, bytes); }
            d += bytes; left -= bytes; lba += chunk; nsec -= chunk; inoff = 0;
        }
        len -= take; in = 0; c = n;
    }
    return true;
}
