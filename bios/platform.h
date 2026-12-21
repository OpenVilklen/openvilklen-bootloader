#pragma once
/* Platform layer for the legacy-BIOS build (32-bit protected mode, no libc). */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

void  *memcpy(void *d, const void *s, size_t n);
void  *memmove(void *d, const void *s, size_t n);
void  *memset(void *d, int c, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
size_t kstrlen(const char *s);
int    kstrcmp(const char *a, const char *b);
bool   kstreq_ci(const char *a, const char *b);
char  *ktrim(char *s);
int    kvsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int    ksnprintf(char *buf, size_t cap, const char *fmt, ...);
