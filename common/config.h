#pragma once
#include <platform.h>

#define MAX_ENTRIES 32
#define MAX_INITRD  8
#define CMDLINE_MAX 2048

typedef enum { PROTO_LINUX, PROTO_EFI, PROTO_BIOS, PROTO_ISO } Proto;   /* PROTO_BIOS = legacy BIOS chainload, PROTO_ISO = kernel+initrd inside an ISO file */

/* "boot():/path" or "fsN:/path" -> volume index + path */
typedef struct { int vol; const char *path; } FileRef;

typedef struct {
    const char *name;
    Proto       proto;
    FileRef     image;                 /* kernel or EFI application */
    const char *cmdline;               /* may be NULL */
    FileRef     initrd[MAX_INITRD];
    int         ninitrd;
    bool        autodetected;
    FileRef     iso;                   /* protocol iso: the .iso file (image/initrd paths are inside it) */
    int         partition;             /* protocol bios: MBR partition 1-4 (0 = whole disk) */
    int         drive;                 /* protocol bios: BIOS drive number, 0 = boot drive */
} Entry;

typedef struct {
    const char *title;
    int         timeout;               /* seconds; 0 = boot now; -1 = wait forever */
    int         def;                   /* 0-based default entry */
    bool        editor;                /* allow editing the command line */
    Entry       entries[MAX_ENTRIES];
    int         n;
} Config;

/* Parses text in place (it is modified). Returns number of problems found. */
int  config_parse(char *text, Config *cfg);
FileRef config_fileref(const char *v);
void config_drop(Config *cfg, Proto p);     /* remove entries this firmware cannot run */
