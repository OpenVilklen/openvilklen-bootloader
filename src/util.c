#include "util.h"

EFI_SYSTEM_TABLE *ST;
EFI_BOOT_SERVICES *BS;
EFI_HANDLE IMG;

EFI_GUID gLoadedImageGuid = {0x5B1B31A1, 0x9562, 0x11d2, {0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
EFI_GUID gSimpleFsGuid    = {0x964E5B22, 0x6459, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
EFI_GUID gDevicePathGuid  = {0x09576E91, 0x6D3F, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
EFI_GUID gFileInfoGuid    = {0x09576E92, 0x6D3F, 0x11D2, {0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}};
EFI_GUID gLoadFile2Guid   = {0x4006C0C1, 0xFCB3, 0x403E, {0x99, 0x6D, 0x4A, 0x6C, 0x87, 0x24, 0xE0, 0x6D}};
EFI_GUID gLinuxInitrdMediaGuid = {0x5568E427, 0x68FC, 0x4F3D, {0xAC, 0x74, 0xCA, 0x55, 0x52, 0x31, 0xCC, 0x68}};
EFI_GUID gGlobalVariableGuid   = {0x8BE4DF61, 0x93CA, 0x11D2, {0xAA, 0x0D, 0x00, 0xE0, 0x98, 0x03, 0x2B, 0x8C}};

/* ---- compiler support (we link with -nostdlib) ---- */
__asm__(".globl __chkstk\n__chkstk:\n\tret\n");   /* UEFI gives us a big stack; skip probing */

void *memcpy(void *d, const void *s, size_t n) {
    void *r = d;
    __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    return r;
}
void *memmove(void *d, const void *s, size_t n) {
    uint8_t *dd = d; const uint8_t *ss = s;
    if (dd == ss || n == 0) return d;
    if (dd < ss || dd >= ss + n) return memcpy(d, s, n);
    dd += n - 1; ss += n - 1;
    __asm__ volatile("std\n\trep movsb\n\tcld" : "+D"(dd), "+S"(ss), "+c"(n) : : "memory");
    return d;
}
void *memset(void *d, int c, size_t n) {
    void *r = d;
    __asm__ volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory");
    return r;
}
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = a, *y = b;
    for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

size_t kstrlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int kstrcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}
static char lower(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
bool kstreq_ci(const char *a, const char *b) {
    while (*a && lower(*a) == lower(*b)) { a++; b++; }
    return *a == 0 && *b == 0;
}
char *kstrdup(const char *s) {
    size_t n = kstrlen(s) + 1;
    char *p = xalloc(n);
    if (p) memcpy(p, s, n);
    return p;
}
char *ktrim(char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    size_t n = kstrlen(s);
    while (n && (s[n-1] == ' ' || s[n-1] == '\t' || s[n-1] == '\r' || s[n-1] == '\n')) s[--n] = 0;
    return s;
}

/* ---- memory ---- */
void *xalloc(size_t n) {
    void *p = NULL;
    if (EFI_ERROR(BS->AllocatePool(EfiLoaderData, n ? n : 1, &p))) return NULL;
    memset(p, 0, n ? n : 1);
    return p;
}
void xfree(void *p) { if (p) BS->FreePool(p); }

/* ---- UTF-8 -> UCS-2 ---- */
size_t utf8_to_ucs2(const char *s, CHAR16 *out, size_t max, bool fix_slashes) {
    size_t n = 0;
    const uint8_t *p = (const uint8_t *)s;
    while (*p && n + 1 < max) {
        uint32_t c = *p;
        if (c < 0x80) { p++; }
        else if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { c = ((c & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
        else if ((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
            c = ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3;
        } else { c = '?'; p++; while ((*p & 0xC0) == 0x80) p++; }
        if (fix_slashes && c == '/') c = '\\';
        out[n++] = (CHAR16)c;
    }
    out[n] = 0;
    return n;
}

/* ---- printf ---- */
int kvsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    size_t n = 0;
#define PUT(ch) do { if (n + 1 < cap) buf[n] = (char)(ch); n++; } while (0)
    for (; *fmt; fmt++) {
        if (*fmt != '%') { PUT(*fmt); continue; }
        fmt++;
        bool left = false, zero = false;
        int width = 0, prec = -1, lng = 0;
        for (;; fmt++) { if (*fmt == '-') left = true; else if (*fmt == '0') zero = true; else break; }
        if (*fmt == '*') { width = va_arg(ap, int); fmt++; }
        else while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') {
            fmt++; prec = 0;
            if (*fmt == '*') { prec = va_arg(ap, int); fmt++; }
            else while (*fmt >= '0' && *fmt <= '9') prec = prec * 10 + (*fmt++ - '0');
        }
        while (*fmt == 'l') { lng++; fmt++; }

        char tmp[68]; const char *s = tmp; size_t len = 0;
        char wbuf[256];
        switch (*fmt) {
        case 's':
            s = va_arg(ap, const char *); if (!s) s = "(null)";
            len = kstrlen(s); if (prec >= 0 && (size_t)prec < len) len = prec;
            break;
        case 'S': {
            CHAR16 *w = va_arg(ap, CHAR16 *); size_t k = 0;
            if (!w) { s = "(null)"; len = 6; break; }
            for (; *w && k + 4 < sizeof wbuf; w++) {
                uint32_t c = *w;
                if (c < 0x80) wbuf[k++] = (char)c;
                else if (c < 0x800) { wbuf[k++] = 0xC0 | (c >> 6); wbuf[k++] = 0x80 | (c & 0x3F); }
                else { wbuf[k++] = 0xE0 | (c >> 12); wbuf[k++] = 0x80 | ((c >> 6) & 0x3F); wbuf[k++] = 0x80 | (c & 0x3F); }
            }
            s = wbuf; len = k; break;
        }
        case 'c': tmp[0] = (char)va_arg(ap, int); len = 1; break;
        case '%': tmp[0] = '%'; len = 1; break;
        case 'd': case 'u': case 'x': case 'X': case 'p': {
            uint64_t v; bool neg = false;
            unsigned base = (*fmt == 'x' || *fmt == 'X' || *fmt == 'p') ? 16 : 10;
            if (*fmt == 'p') v = (uint64_t)(uintptr_t)va_arg(ap, void *);
            else if (*fmt == 'd') {
                int64_t sv = lng ? va_arg(ap, int64_t) : va_arg(ap, int);
                if (sv < 0) { neg = true; v = (uint64_t)-sv; } else v = sv;
            } else v = lng ? va_arg(ap, uint64_t) : va_arg(ap, unsigned);
            char rev[24]; int k = 0;
            const char *dig = (*fmt == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
            do { rev[k++] = dig[v % base]; v /= base; } while (v);
            size_t t = 0;
            if (neg) tmp[t++] = '-';
            while (k) tmp[t++] = rev[--k];
            len = t; break;
        }
        default: tmp[0] = '%'; tmp[1] = *fmt; len = 2; if (!*fmt) fmt--; break;
        }
        size_t pad = (width > 0 && (size_t)width > len) ? (size_t)width - len : 0;
        if (!left) for (size_t i = 0; i < pad; i++) PUT(zero ? '0' : ' ');
        for (size_t i = 0; i < len; i++) PUT(s[i]);
        if (left) for (size_t i = 0; i < pad; i++) PUT(' ');
    }
    if (cap) buf[n < cap ? n : cap - 1] = 0;
#undef PUT
    return (int)n;
}
int ksnprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = kvsnprintf(buf, cap, fmt, ap);
    va_end(ap); return r;
}

void out_str(const char *s) {
    CHAR16 b[256]; size_t k = 0;
    const uint8_t *p = (const uint8_t *)s;
    while (*p) {
        uint32_t c = *p;
        if (c < 0x80) p++;
        else if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { c = ((c & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
        else if ((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
            c = ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3;
        } else { c = '?'; p++; while ((*p & 0xC0) == 0x80) p++; }
        if (c == '\n') b[k++] = '\r';
        b[k++] = (CHAR16)c;
        if (k >= 250) { b[k] = 0; ST->ConOut->OutputString(ST->ConOut, b); k = 0; }
    }
    b[k] = 0;
    if (k) ST->ConOut->OutputString(ST->ConOut, b);
}
void kprint(const char *fmt, ...) {
    char buf[1024]; va_list ap; va_start(ap, fmt);
    kvsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    out_str(buf);
}

const char *efi_strerror(EFI_STATUS s) {
    switch (s) {
    case EFI_SUCCESS: return "success";
    case EFI_LOAD_ERROR: return "load error";
    case EFI_INVALID_PARAMETER: return "invalid parameter";
    case EFI_UNSUPPORTED: return "unsupported";
    case EFI_BAD_BUFFER_SIZE: return "bad buffer size";
    case EFI_BUFFER_TOO_SMALL: return "buffer too small";
    case EFI_NOT_READY: return "not ready";
    case EFI_DEVICE_ERROR: return "device error";
    case EFI_OUT_OF_RESOURCES: return "out of resources";
    case EFI_NOT_FOUND: return "not found";
    case EFI_ABORTED: return "aborted";
    case EFI_SECURITY_VIOLATION: return "security violation (Secure Boot rejected the image)";
    default: return "unknown error";
    }
}
