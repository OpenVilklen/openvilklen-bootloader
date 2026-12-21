#pragma once
#include <platform.h>

/* Read-only ISO9660 (+ Rock Ridge / Joliet names). The ISO itself is reached through a
 * callback, so it can live inside a file on any filesystem the platform can read. */
typedef bool (*IsoRead)(void *ctx, uint64_t off, uint32_t len, void *dst);

typedef struct {
    IsoRead  rd;
    void    *ctx;
    uint32_t root_lba, root_size;         /* primary descriptor (ISO names + Rock Ridge) */
    uint32_t jroot_lba, jroot_size;       /* Joliet supplementary descriptor, 0 if absent */
    char     label[33];                   /* volume id, e.g. "Ubuntu 24.04 amd64" */
} Iso;

typedef struct { uint32_t lba, size; bool dir; } IsoFile;

bool iso_mount(Iso *iso, IsoRead rd, void *ctx);
bool iso_open(Iso *iso, const char *path, IsoFile *f);
bool iso_read(Iso *iso, const IsoFile *f, uint32_t off, uint32_t len, void *dst);

/* copies src to dst replacing ${iso} (path of the ISO file) and ${label} (volume id) */
void iso_expand(char *dst, size_t cap, const char *src, const char *iso_path, const char *label);
