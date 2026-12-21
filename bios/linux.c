/* Linux x86 boot protocol (real-mode entry, protocol >= 2.06) and BIOS chainloading. */
#include "linux.h"
#include "fat.h"
#include "iso9660.h"

#define SETUP_ADDR   0x90000u
#define CMDLINE_ADDR 0x99000u
#define HEAP_END     0x8E00u        /* heap_end_ptr: setup heap ends at SETUP+0x9000 (= CMDLINE_ADDR) */

static uint16_t h16(const uint8_t *h, int o) { return h[o] | (h[o + 1] << 8); }
static uint32_t h32(const uint8_t *h, int o) { return h16(h, o) | ((uint32_t)h16(h, o + 2) << 16); }
static void put16(uint8_t *h, int o, uint16_t v) { h[o] = v; h[o + 1] = v >> 8; }
static void put32(uint8_t *h, int o, uint32_t v) { put16(h, o, v & 0xFFFF); put16(h, o + 2, v >> 16); }

/* A file is either on the FAT partition, or (protocol iso) inside an .iso file that sits on it. */
typedef struct { FatFile fat; IsoFile iso; uint32_t size; bool dir; } Src;
static bool use_iso;
static Iso iso_ctx;
static FatFile iso_file;
static bool iso_rd_cb(void *ctx, uint64_t off, uint32_t len, void *dst) { (void)ctx; return fat_read_range(&iso_file, (uint32_t)off, len, dst); }
static bool src_open(const char *path, Src *s) {
    if (use_iso) { if (!iso_open(&iso_ctx, path, &s->iso)) return false; s->size = s->iso.size; s->dir = s->iso.dir; }
    else { if (!fat_open(path, &s->fat)) return false; s->size = s->fat.size; s->dir = s->fat.dir; }
    return true;
}
static bool src_read(const Src *s, uint32_t off, uint32_t len, void *dst) {
    return use_iso ? iso_read(&iso_ctx, &s->iso, off, len, dst) : fat_read_range(&s->fat, off, len, dst);
}

bool boot_linux(const Entry *e, const char *cmdline) {
    Src k; uint8_t hdr[1024];
    static char cmd_exp[CMDLINE_MAX];
    use_iso = (e->proto == PROTO_ISO);
    if (use_iso) {
        if (!fat_open(e->iso.path, &iso_file) || iso_file.dir) { tty_print("  ISO not found: %s\n", e->iso.path); return false; }
        if (!iso_mount(&iso_ctx, iso_rd_cb, NULL)) { tty_print("  %s is not a valid ISO9660 image\n", e->iso.path); return false; }
        tty_print("  ISO volume: %s\n", iso_ctx.label);
        iso_expand(cmd_exp, sizeof cmd_exp, cmdline ? cmdline : "", e->iso.path, iso_ctx.label);
        cmdline = cmd_exp;
    }
    tty_print("  loading %s\n", e->image.path);
    if (!src_open(e->image.path, &k) || k.dir) { tty_print("  kernel not found: %s\n", e->image.path); return false; }
    if (k.size < 4096 || !src_read(&k, 0, 1024, hdr)) { tty_print("  cannot read kernel\n"); return false; }
    if (memcmp(hdr + 0x202, "HdrS", 4) != 0 || h16(hdr, 0x206) < 0x0206) { tty_print("  not a Linux bzImage (boot protocol >= 2.06 needed)\n"); return false; }
    if (!(hdr[0x211] & 1)) { tty_print("  zImage (low-loaded) kernels are not supported\n"); return false; }

    uint32_t setup_sects = hdr[0x1F1] ? hdr[0x1F1] : 4;
    uint32_t setup_bytes = (setup_sects + 1) * 512;
    if (setup_bytes > 0x8E00 || setup_bytes >= k.size) { tty_print("  bad kernel header\n"); return false; }
    uint32_t pm_size = k.size - setup_bytes, init_size = h32(hdr, 0x260);
    uint32_t align = h32(hdr, 0x230) ? h32(hdr, 0x230) : 0x100000;
    uint32_t load = 0x100000;
    if (hdr[0x234] && h32(hdr, 0x258)) load = h32(hdr, 0x258);
    if (hdr[0x234]) load = (load + align - 1) & ~(align - 1);
    uint32_t kend = load + (init_size > pm_size ? init_size : pm_size);

    /* ---- initrd size + placement ---- */
    Src ir[MAX_INITRD]; uint32_t total = 0;
    for (int i = 0; i < e->ninitrd; i++) {
        tty_print("  loading initrd %s\n", e->initrd[i].path);
        if (!src_open(e->initrd[i].path, &ir[i]) || ir[i].dir) { tty_print("  initrd not found: %s\n", e->initrd[i].path); return false; }
        total += (ir[i].size + 3) & ~3u;
    }
    uint32_t initrd_at = 0;
    if (total) {
        static e820_t map[64];
        int n = e820_get(map, 64);
        uint32_t max = h32(hdr, 0x22C) ? h32(hdr, 0x22C) : 0x37FFFFFF;
        for (int i = 0; i < n; i++) {
            if (map[i].type != 1 || map[i].base >= 0x100000000ULL) continue;
            uint64_t end = map[i].base + map[i].len;
            if (end > 0x100000000ULL) end = 0x100000000ULL;
            if (end > (uint64_t)max + 1) end = (uint64_t)max + 1;
            if (end < total) continue;
            uint32_t cand = (uint32_t)(end - total) & ~0xFFFu;
            if (cand >= map[i].base && cand >= kend && cand > initrd_at) initrd_at = cand;
        }
        if (!initrd_at) { tty_print("  not enough memory for the initrd\n"); return false; }
        uint32_t off = 0;
        for (int i = 0; i < e->ninitrd; i++) {
            if (!src_read(&ir[i], 0, ir[i].size, (void *)(initrd_at + off))) { tty_print("  error reading initrd\n"); return false; }
            off += (ir[i].size + 3) & ~3u;
        }
    }

    /* ---- kernel ---- */
    if (!src_read(&k, 0, setup_bytes, (void *)SETUP_ADDR) ||
        !src_read(&k, setup_bytes, pm_size, (void *)load)) { tty_print("  error reading kernel\n"); return false; }

    uint8_t *s = (uint8_t *)SETUP_ADDR;
    s[0x210] = 0xFF;                               /* type_of_loader: unregistered */
    s[0x211] = (s[0x211] | 0x80) & ~0x20;          /* CAN_USE_HEAP, use our segments */
    put16(s, 0x224, HEAP_END);
    put16(s, 0x1FA, 0xFFFF);                       /* vid_mode: normal */
    put32(s, 0x214, load);                         /* code32_start */
    put32(s, 0x218, initrd_at);
    put32(s, 0x21C, total);
    put32(s, 0x228, CMDLINE_ADDR);
    size_t cl = cmdline ? kstrlen(cmdline) : 0, lim = h32(hdr, 0x238); if (!lim || lim > 2047) lim = 2047;
    if (cl > lim) cl = lim;
    memcpy((void *)CMDLINE_ADDR, cmdline ? cmdline : "", cl);
    ((char *)CMDLINE_ADDR)[cl] = 0;

    tty_print("  starting kernel (setup at 0x%x, kernel at 0x%x, initrd %u KiB at 0x%x)\n", SETUP_ADDR, load, total / 1024, initrd_at);
    enter_linux(SETUP_ADDR >> 4);
    return false;
}

bool boot_chain(const Entry *e, uint8_t boot_drive) {
    uint8_t drv = e->drive ? (uint8_t)e->drive : boot_drive;
    uint32_t lba = 0;
    if (e->partition) {
        uint8_t mbr[512];
        if (e->partition > 4 || !disk_read(drv, 0, 1, mbr)) { tty_print("  cannot read the partition table\n"); return false; }
        const uint8_t *p = mbr + 446 + (e->partition - 1) * 16;
        lba = p[8] | (p[9] << 8) | (p[10] << 16) | ((uint32_t)p[11] << 24);
        if (!lba) { tty_print("  partition %d is empty\n", e->partition); return false; }
    }
    tty_print("  chainloading drive 0x%x, sector %u\n", drv, lba);
    if (!disk_read(drv, lba, 1, (void *)0x7C00)) { tty_print("  disk read error\n"); return false; }
    if (((uint8_t *)0x7C00)[510] != 0x55 || ((uint8_t *)0x7C00)[511] != 0xAA) { tty_print("  no boot signature in that sector\n"); return false; }
    enter_chain(drv);
    return false;
}
