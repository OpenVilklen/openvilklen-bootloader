#include "boot.h"
#include "iso9660.h"

#define MAX_VOLS 16
static EFI_HANDLE vols[MAX_VOLS];
static int nvols;

/* volume 0 is always the one we were started from */
void volumes_init(EFI_HANDLE boot_device) {
    EFI_HANDLE *h = NULL; UINTN n = 0;
    nvols = 0;
    vols[nvols++] = boot_device;
    if (EFI_ERROR(BS->LocateHandleBuffer(ByProtocol, &gSimpleFsGuid, NULL, &n, &h))) return;
    for (UINTN i = 0; i < n && nvols < MAX_VOLS; i++)
        if (h[i] != boot_device) vols[nvols++] = h[i];
    BS->FreePool(h);
}
int volumes_count(void) { return nvols; }

static EFI_STATUS open_root(int vol, EFI_FILE_PROTOCOL **root) {
    if (vol < 0 || vol >= nvols) return EFI_NOT_FOUND;
    EFI_SIMPLE_FS *fs = NULL;
    EFI_STATUS s = BS->HandleProtocol(vols[vol], &gSimpleFsGuid, (void **)&fs);
    if (EFI_ERROR(s)) return s;
    return fs->OpenVolume(fs, root);
}

static EFI_STATUS open_file(int vol, const char *path, EFI_FILE_PROTOCOL **root, EFI_FILE_PROTOCOL **file) {
    CHAR16 p[512];
    EFI_STATUS s = open_root(vol, root);
    if (EFI_ERROR(s)) return s;
    utf8_to_ucs2(path, p, 512, true);
    s = (*root)->Open(*root, file, p, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(s)) (*root)->Close(*root);
    return s;
}

bool file_exists(int vol, const char *path) {
    EFI_FILE_PROTOCOL *r, *f;
    if (EFI_ERROR(open_file(vol, path, &r, &f))) return false;
    f->Close(f); r->Close(r);
    return true;
}

EFI_STATUS file_read(int vol, const char *path, void **out, UINTN *out_size) {
    EFI_FILE_PROTOCOL *root, *f;
    EFI_STATUS s = open_file(vol, path, &root, &f);
    if (EFI_ERROR(s)) return s;

    UINTN isz = 512; EFI_FILE_INFO *info = xalloc(isz);
    if (!info) { s = EFI_OUT_OF_RESOURCES; goto done; }
    s = f->GetInfo(f, &gFileInfoGuid, &isz, info);
    if (s == EFI_BUFFER_TOO_SMALL) { xfree(info); info = xalloc(isz); s = info ? f->GetInfo(f, &gFileInfoGuid, &isz, info) : EFI_OUT_OF_RESOURCES; }
    if (EFI_ERROR(s)) goto done;
    if (info->Attribute & EFI_FILE_DIRECTORY) { s = EFI_LOAD_ERROR; goto done; }

    UINTN size = info->FileSize;
    uint8_t *buf = xalloc(size + 1);
    if (!buf) { s = EFI_OUT_OF_RESOURCES; goto done; }
    UINTN got = 0;
    while (got < size) {
        UINTN chunk = size - got; if (chunk > (4u << 20)) chunk = 4u << 20;
        s = f->Read(f, &chunk, buf + got);
        if (EFI_ERROR(s)) { xfree(buf); goto done; }
        if (chunk == 0) break;
        got += chunk;
    }
    *out = buf; *out_size = got; s = EFI_SUCCESS;
done:
    xfree(info);
    f->Close(f); root->Close(root);
    return s;
}

/* ---- device path of a file on a volume (so the image knows where it came from) ---- */
static size_t dp_len(const EFI_DEVICE_PATH *dp) {      /* length without the end node */
    size_t n = 0;
    while (!(dp->Type == DP_END_TYPE && dp->SubType == DP_END_ENTIRE)) {
        size_t l = dp->Length[0] | (dp->Length[1] << 8);
        if (l < 4) break;
        n += l; dp = (const EFI_DEVICE_PATH *)((const uint8_t *)dp + l);
    }
    return n;
}
static EFI_DEVICE_PATH *file_device_path(int vol, const char *path) {
    EFI_DEVICE_PATH *base = NULL;
    if (EFI_ERROR(BS->HandleProtocol(vols[vol], &gDevicePathGuid, (void **)&base)) || !base) return NULL;
    CHAR16 *w = xalloc(sizeof(CHAR16) * 512);
    if (!w) return NULL;
    size_t chars = utf8_to_ucs2(path, w, 512, true);
    size_t blen = dp_len(base), nlen = 4 + (chars + 1) * 2;
    uint8_t *r = xalloc(blen + nlen + 4);
    if (r) {
        memcpy(r, base, blen);
        r[blen] = DP_MEDIA_TYPE; r[blen + 1] = DP_MEDIA_FILE;
        r[blen + 2] = nlen & 0xff; r[blen + 3] = nlen >> 8;
        memcpy(r + blen + 4, w, (chars + 1) * 2);
        r[blen + nlen] = DP_END_TYPE; r[blen + nlen + 1] = DP_END_ENTIRE; r[blen + nlen + 2] = 4; r[blen + nlen + 3] = 0;
    }
    xfree(w);
    return (EFI_DEVICE_PATH *)r;
}

/* ---- initrd delivery: LINUX_EFI_INITRD_MEDIA_GUID + LoadFile2 (Linux >= 5.7) ---- */
typedef struct { EFI_LOAD_FILE2 proto; void *data; UINTN size; } InitrdProto;
#pragma pack(push, 1)
typedef struct { EFI_DEVICE_PATH vendor; EFI_GUID guid; EFI_DEVICE_PATH end; } InitrdDevicePath;
#pragma pack(pop)

static EFI_STATUS EFIAPI initrd_load_file(EFI_LOAD_FILE2 *This, EFI_DEVICE_PATH *path, BOOLEAN boot_policy, UINTN *size, void *buf) {
    (void)path;
    InitrdProto *ip = (InitrdProto *)This;
    if (!size || boot_policy) return EFI_UNSUPPORTED;
    if (!buf || *size < ip->size) { *size = ip->size; return EFI_BUFFER_TOO_SMALL; }
    memcpy(buf, ip->data, ip->size);
    *size = ip->size;
    return EFI_SUCCESS;
}

static EFI_STATUS load_initrds(const Entry *e, void **blob, UINTN *total) {
    void *bufs[MAX_INITRD]; UINTN sizes[MAX_INITRD];
    UINTN sum = 0; int got = 0; EFI_STATUS s = EFI_SUCCESS;
    for (int i = 0; i < e->ninitrd; i++) {
        kprint("  loading initrd %s\n", e->initrd[i].path);
        s = file_read(e->initrd[i].vol, e->initrd[i].path, &bufs[i], &sizes[i]);
        if (EFI_ERROR(s)) { kprint("  cannot read initrd '%s': %s\n", e->initrd[i].path, efi_strerror(s)); break; }
        got++; sum += (sizes[i] + 3) & ~3ULL;      /* keep each cpio archive 4-byte aligned */
    }
    uint8_t *all = NULL;
    if (!EFI_ERROR(s)) {
        all = xalloc(sum);
        if (!all) s = EFI_OUT_OF_RESOURCES;
        else { UINTN off = 0; for (int i = 0; i < got; i++) { memcpy(all + off, bufs[i], sizes[i]); off += (sizes[i] + 3) & ~3ULL; } }
    }
    for (int i = 0; i < got; i++) xfree(bufs[i]);
    *blob = all; *total = sum;
    return s;
}

/* Runs an image that is either on disk (dp only) or already in memory (buf/bufsize, dp = where it came from). */
static EFI_STATUS run_image(EFI_DEVICE_PATH *dp, void *buf, UINTN bufsize, const char *name,
                            const char *cmdline, void *initrd, UINTN initrd_size) {
    EFI_STATUS s;
    kprint("  loading %s\n", name);
    EFI_HANDLE img = NULL;
    s = BS->LoadImage(false, IMG, dp, buf, bufsize, &img);
    if (EFI_ERROR(s)) { kprint("  LoadImage failed: %s\n", efi_strerror(s)); return s; }

    EFI_LOADED_IMAGE *li = NULL;
    BS->HandleProtocol(img, &gLoadedImageGuid, (void **)&li);
    CHAR16 *opts = NULL;
    if (li && cmdline && *cmdline) {
        size_t cap = kstrlen(cmdline) + 1;
        opts = xalloc(cap * sizeof(CHAR16));
        if (opts) { utf8_to_ucs2(cmdline, opts, cap, false); li->LoadOptions = opts; li->LoadOptionsSize = (UINT32)(cap * sizeof(CHAR16)); }
    }

    InitrdProto ip = { { initrd_load_file }, initrd, initrd_size };
    InitrdDevicePath idp = { { DP_MEDIA_TYPE, DP_MEDIA_VENDOR, { 20, 0 } }, gLinuxInitrdMediaGuid,
                             { DP_END_TYPE, DP_END_ENTIRE, { 4, 0 } } };
    EFI_HANDLE ih = NULL; bool inst = false;
    if (initrd) {
        if (!EFI_ERROR(BS->InstallProtocolInterface(&ih, &gDevicePathGuid, 0, &idp.vendor)) &&
            !EFI_ERROR(BS->InstallProtocolInterface(&ih, &gLoadFile2Guid, 0, &ip.proto))) inst = true;
        else { kprint("  cannot publish initrd to the kernel\n"); BS->UnloadImage(img); xfree(opts); return EFI_OUT_OF_RESOURCES; }
    }

    kprint("  starting...\n");
    UINTN exit_size = 0; CHAR16 *exit_data = NULL;
    s = BS->StartImage(img, &exit_size, &exit_data);

    /* we only get here if the image returned (kernel failed, or an EFI app exited) */
    if (inst) {
        BS->UninstallProtocolInterface(ih, &gLoadFile2Guid, &ip.proto);
        BS->UninstallProtocolInterface(ih, &gDevicePathGuid, &idp.vendor);
    }
    BS->UnloadImage(img);
    xfree(opts);
    return s;
}

static EFI_STATUS start(const Entry *e, const char *cmdline, bool with_initrd) {
    EFI_STATUS s;
    EFI_DEVICE_PATH *dp = file_device_path(e->image.vol, e->image.path);
    if (!dp) { kprint("  cannot build device path for %s\n", e->image.path); return EFI_NOT_FOUND; }
    void *initrd = NULL; UINTN initrd_size = 0;
    if (with_initrd && e->ninitrd) {
        s = load_initrds(e, &initrd, &initrd_size);
        if (EFI_ERROR(s)) { xfree(dp); return s; }
    }
    s = run_image(dp, NULL, 0, e->image.path, cmdline, initrd, initrd_size);
    xfree(dp); xfree(initrd);
    return s;
}

/* ---- kernel + initrd stored inside an .iso file ---- */
typedef struct { EFI_FILE_PROTOCOL *root, *f; } IsoSrc;
static bool iso_rd(void *ctx, uint64_t off, uint32_t len, void *dst) {
    IsoSrc *s = ctx; uint8_t *d = dst;
    if (EFI_ERROR(s->f->SetPosition(s->f, off))) return false;
    while (len) {
        UINTN n = len > (4u << 20) ? (4u << 20) : len;
        if (EFI_ERROR(s->f->Read(s->f, &n, d)) || n == 0) return false;
        d += n; len -= (uint32_t)n;
    }
    return true;
}

static EFI_STATUS start_iso(const Entry *e, const char *cmdline) {
    static Iso iso;
    IsoSrc src; EFI_STATUS s = open_file(e->iso.vol, e->iso.path, &src.root, &src.f);
    if (EFI_ERROR(s)) { kprint("  cannot open ISO %s: %s\n", e->iso.path, efi_strerror(s)); return s; }
    void *kbuf = NULL, *initrd = NULL; UINTN initrd_size = 0; EFI_DEVICE_PATH *dp = NULL;
    IsoFile k, ir[MAX_INITRD];

    if (!iso_mount(&iso, iso_rd, &src)) { kprint("  %s is not a valid ISO9660 image\n", e->iso.path); s = EFI_LOAD_ERROR; goto out; }
    kprint("  ISO volume: %s\n", iso.label);
    if (!iso_open(&iso, e->image.path, &k) || k.dir) { kprint("  kernel '%s' not found in the ISO\n", e->image.path); s = EFI_NOT_FOUND; goto out; }
    for (int i = 0; i < e->ninitrd; i++) {
        if (!iso_open(&iso, e->initrd[i].path, &ir[i]) || ir[i].dir) { kprint("  initrd '%s' not found in the ISO\n", e->initrd[i].path); s = EFI_NOT_FOUND; goto out; }
        initrd_size += (ir[i].size + 3) & ~3u;
    }
    kbuf = xalloc(k.size);
    if (!kbuf) { s = EFI_OUT_OF_RESOURCES; goto out; }
    if (!iso_read(&iso, &k, 0, k.size, kbuf)) { kprint("  error reading the kernel from the ISO\n"); s = EFI_DEVICE_ERROR; goto out; }
    if (initrd_size) {
        initrd = xalloc(initrd_size);
        if (!initrd) { s = EFI_OUT_OF_RESOURCES; goto out; }
        UINTN off = 0;
        for (int i = 0; i < e->ninitrd; i++) {
            kprint("  loading initrd %s\n", e->initrd[i].path);
            if (!iso_read(&iso, &ir[i], 0, ir[i].size, (uint8_t *)initrd + off)) { kprint("  error reading the initrd\n"); s = EFI_DEVICE_ERROR; goto out; }
            off += (ir[i].size + 3) & ~3u;
        }
    }
    dp = file_device_path(e->iso.vol, e->iso.path);
    char exp[CMDLINE_MAX];
    iso_expand(exp, sizeof exp, cmdline ? cmdline : "", e->iso.path, iso.label);
    s = run_image(dp, kbuf, k.size, e->image.path, exp, initrd, initrd_size);
out:
    xfree(dp); xfree(kbuf); xfree(initrd);
    src.f->Close(src.f); src.root->Close(src.root);
    return s;
}

EFI_STATUS boot_entry(const Entry *e, const char *cmdline) {
    if (e->proto == PROTO_ISO) return start_iso(e, cmdline);
    return start(e, cmdline, e->proto == PROTO_LINUX);
}

/* ---- auto-detection of other operating systems / boot managers ---- */
static const struct { const char *path; const char *name; } known[] = {
    { "/EFI/Microsoft/Boot/bootmgfw.efi", "Windows Boot Manager" },
    { "/EFI/ubuntu/shimx64.efi",          "Ubuntu (shim)" },
    { "/EFI/fedora/shimx64.efi",          "Fedora (shim)" },
    { "/EFI/debian/shimx64.efi",          "Debian (shim)" },
    { "/EFI/systemd/systemd-bootx64.efi", "systemd-boot" },
    { "/EFI/grub/grubx64.efi",            "GRUB" },
    { "/EFI/refind/refind_x64.efi",       "rEFInd" },
};

void discover_entries(Config *cfg) {
    char *label;
    for (int v = 0; v < nvols; v++) {
        for (unsigned k = 0; k < sizeof known / sizeof known[0]; k++) {
            if (cfg->n >= MAX_ENTRIES) return;
            bool dup = false;
            for (int i = 0; i < cfg->n; i++)
                if (cfg->entries[i].proto == PROTO_EFI && cfg->entries[i].image.vol == v && kstreq_ci(cfg->entries[i].image.path, known[k].path)) dup = true;
            if (dup || !file_exists(v, known[k].path)) continue;
            label = xalloc(64);
            if (!label) return;
            if (nvols > 1) ksnprintf(label, 64, "%s [fs%d]", known[k].name, v); else ksnprintf(label, 64, "%s", known[k].name);
            Entry *e = &cfg->entries[cfg->n++];
            memset(e, 0, sizeof *e);
            e->name = label; e->proto = PROTO_EFI; e->image.vol = v; e->image.path = known[k].path; e->autodetected = true;
        }
        if (v > 0 && cfg->n < MAX_ENTRIES && file_exists(v, "/EFI/BOOT/BOOTX64.EFI")) {   /* removable media / other ESP */
            label = xalloc(64);
            if (!label) return;
            ksnprintf(label, 64, "EFI fallback loader [fs%d]", v);
            Entry *e = &cfg->entries[cfg->n++];
            memset(e, 0, sizeof *e);
            e->name = label; e->proto = PROTO_EFI; e->image.vol = v; e->image.path = "/EFI/BOOT/BOOTX64.EFI"; e->autodetected = true;
        }
    }
}
