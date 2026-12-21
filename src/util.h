#pragma once
#include "efi.h"

extern EFI_SYSTEM_TABLE *ST;
extern EFI_BOOT_SERVICES *BS;
extern EFI_HANDLE IMG;

/* libc-ish */
void  *memcpy(void *d, const void *s, size_t n);
void  *memmove(void *d, const void *s, size_t n);
void  *memset(void *d, int c, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
size_t kstrlen(const char *s);
int    kstrcmp(const char *a, const char *b);
bool   kstreq_ci(const char *a, const char *b);
char  *kstrdup(const char *s);
char  *ktrim(char *s);                       /* trims in place, returns new start */

/* memory */
void  *xalloc(size_t n);                     /* zeroed pool memory, NULL on failure */
void   xfree(void *p);

/* formatting / console */
int    kvsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int    ksnprintf(char *buf, size_t cap, const char *fmt, ...);
void   kprint(const char *fmt, ...);
void   out_str(const char *utf8);

/* text conversion */
size_t utf8_to_ucs2(const char *s, CHAR16 *out, size_t max, bool fix_slashes);
const char *efi_strerror(EFI_STATUS s);
