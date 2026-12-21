#include "platform.h"

void *memcpy(void *d, const void *s, size_t n) {
    void *r = d;
    __asm__ volatile("cld; rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    return r;
}
void *memmove(void *d, const void *s, size_t n) {
    uint8_t *dd = d; const uint8_t *ss = s;
    if (dd == ss || n == 0) return d;
    if (dd < ss || dd >= ss + n) return memcpy(d, s, n);
    dd += n - 1; ss += n - 1;
    __asm__ volatile("std; rep movsb; cld" : "+D"(dd), "+S"(ss), "+c"(n) : : "memory");
    return d;
}
void *memset(void *d, int c, size_t n) {
    void *r = d;
    __asm__ volatile("cld; rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory");
    return r;
}
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = a, *y = b;
    for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
size_t kstrlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int kstrcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (uint8_t)*a - (uint8_t)*b; }
static char lower(char c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
bool kstreq_ci(const char *a, const char *b) {
    while (*a && lower(*a) == lower(*b)) { a++; b++; }
    return *a == 0 && *b == 0;
}
char *ktrim(char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    size_t n = kstrlen(s);
    while (n && (s[n-1] == ' ' || s[n-1] == '\t' || s[n-1] == '\r' || s[n-1] == '\n')) s[--n] = 0;
    return s;
}

int kvsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    size_t n = 0;
#define PUT(ch) do { if (n + 1 < cap) buf[n] = (char)(ch); n++; } while (0)
    for (; *fmt; fmt++) {
        if (*fmt != '%') { PUT(*fmt); continue; }
        fmt++;
        bool left = false, zero = false; int width = 0, prec = -1;
        for (;; fmt++) { if (*fmt == '-') left = true; else if (*fmt == '0') zero = true; else break; }
        if (*fmt == '*') { width = va_arg(ap, int); fmt++; }
        else while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') {
            fmt++; prec = 0;
            if (*fmt == '*') { prec = va_arg(ap, int); fmt++; }
            else while (*fmt >= '0' && *fmt <= '9') prec = prec * 10 + (*fmt++ - '0');
        }
        while (*fmt == 'l') fmt++;
        char tmp[16]; const char *s = tmp; size_t len = 0;
        switch (*fmt) {
        case 's': s = va_arg(ap, const char *); if (!s) s = "(null)"; len = kstrlen(s); if (prec >= 0 && (size_t)prec < len) len = prec; break;
        case 'c': tmp[0] = (char)va_arg(ap, int); len = 1; break;
        case '%': tmp[0] = '%'; len = 1; break;
        case 'd': case 'u': case 'x': case 'X': case 'p': {
            uint32_t v; bool neg = false; unsigned base = (*fmt == 'd' || *fmt == 'u') ? 10 : 16;
            if (*fmt == 'd') { int sv = va_arg(ap, int); if (sv < 0) { neg = true; v = (uint32_t)-sv; } else v = sv; }
            else v = va_arg(ap, uint32_t);
            char rev[12]; int k = 0; const char *dig = (*fmt == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
            do { rev[k++] = dig[v % base]; v /= base; } while (v);
            size_t t = 0; if (neg) tmp[t++] = '-'; while (k) tmp[t++] = rev[--k];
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
    va_list ap; va_start(ap, fmt); int r = kvsnprintf(buf, cap, fmt, ap); va_end(ap); return r;
}
