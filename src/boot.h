#pragma once
#include "config.h"

void       volumes_init(EFI_HANDLE boot_device);
int        volumes_count(void);
bool       file_exists(int vol, const char *path);
EFI_STATUS file_read(int vol, const char *path, void **buf, UINTN *size);   /* buffer is NUL-terminated */
void       discover_entries(Config *cfg);
EFI_STATUS boot_entry(const Entry *e, const char *cmdline);               /* returns only on failure/exit */
