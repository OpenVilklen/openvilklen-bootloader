#pragma once
#include "bios.h"

typedef struct { uint32_t cluster, size; bool dir; } FatFile;

bool fat_mount(uint8_t drive, uint32_t part_lba);
bool fat_open(const char *path, FatFile *f);                                  /* "/dir/file", case-insensitive, LFN aware */
bool fat_read_range(const FatFile *f, uint32_t off, uint32_t len, void *dst);
