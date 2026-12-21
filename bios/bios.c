#include "bios.h"

#define DAP_ADDR  ((volatile uint8_t *)0x7100)
#define E820_BUF  0x7200u

bool disk_read(uint8_t drive, uint32_t lba, uint32_t count, void *dst) {
    for (int tries = 0; tries < 3; tries++) {
        volatile uint8_t *d = DAP_ADDR;
        memset((void *)d, 0, 16);
        d[0] = 0x10;
        *(volatile uint16_t *)(d + 2) = (uint16_t)count;
        *(volatile uint16_t *)(d + 4) = 0;                    /* offset  */
        *(volatile uint16_t *)(d + 6) = BOUNCE_ADDR >> 4;     /* segment */
        *(volatile uint32_t *)(d + 8) = lba;
        bios_regs_t r; memset(&r, 0, sizeof r);
        r.eax = 0x4200; r.edx = drive; r.esi = (uint32_t)(uintptr_t)DAP_ADDR;
        bios_int(0x13, &r);
        if (!(r.eflags & 1)) { memcpy(dst, (void *)BOUNCE_ADDR, count * 512); return true; }
        memset(&r, 0, sizeof r); r.edx = drive; bios_int(0x13, &r);   /* reset and retry */
    }
    return false;
}

/* ---- VGA text console ---- */
static volatile uint16_t *const vga = (volatile uint16_t *)0xB8000;
static int tx, ty; static uint8_t tattr = 0x07;

void vga_put(int x, int y, uint8_t attr, uint8_t ch) {
    if (x < 0 || y < 0 || x >= COLS || y >= ROWS) return;
    vga[y * COLS + x] = (uint16_t)(attr << 8) | ch;
}
void vga_cursor(int x, int y, bool show) {
    bios_regs_t r; memset(&r, 0, sizeof r);
    r.eax = 0x0200; r.ebx = 0; r.edx = (y << 8) | x; bios_int(0x10, &r);
    memset(&r, 0, sizeof r);
    r.eax = 0x0100; r.ecx = show ? 0x0607 : 0x2000; bios_int(0x10, &r);
}
void vga_init(void) {
    bios_regs_t r; memset(&r, 0, sizeof r);
    r.eax = 0x0003; bios_int(0x10, &r);                       /* 80x25 colour text */
    vga_cursor(0, 0, false);
    tx = ty = 0;
}
void tty_clear(void) {
    for (int i = 0; i < COLS * ROWS; i++) vga[i] = (uint16_t)(tattr << 8) | ' ';
    tx = ty = 0;
}
void tty_color(uint8_t attr) { tattr = attr; }
static void tty_putc(char c) {
    if (c == '\n') { tx = 0; ty++; }
    else if (c == '\r') tx = 0;
    else { vga_put(tx, ty, tattr, (uint8_t)c); if (++tx >= COLS) { tx = 0; ty++; } }
    if (ty >= ROWS) {
        for (int i = 0; i < COLS * (ROWS - 1); i++) vga[i] = vga[i + COLS];
        for (int i = 0; i < COLS; i++) vga[COLS * (ROWS - 1) + i] = (uint16_t)(tattr << 8) | ' ';
        ty = ROWS - 1;
    }
}
void tty_print(const char *fmt, ...) {
    char b[512]; va_list ap; va_start(ap, fmt); kvsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    for (char *p = b; *p; p++) tty_putc(*p);
}

/* ---- keyboard / time ---- */
int key_poll(void) {
    bios_regs_t r; memset(&r, 0, sizeof r);
    r.eax = 0x0100; bios_int(0x16, &r);
    if (r.eflags & 0x40) return -1;                           /* ZF = no key */
    memset(&r, 0, sizeof r); r.eax = 0x0000; bios_int(0x16, &r);
    return (int)(r.eax & 0xFFFF);
}
int key_wait(void) { int k; while ((k = key_poll()) < 0) sleep_ms(10); return k; }
void sleep_ms(uint32_t ms) {
    bios_regs_t r; memset(&r, 0, sizeof r);
    uint32_t us = ms * 1000;
    r.eax = 0x8600; r.ecx = us >> 16; r.edx = us & 0xFFFF;
    bios_int(0x15, &r);
    if (r.eflags & 1) for (volatile uint32_t i = 0; i < ms * 20000; i++) ;   /* no wait service: crude delay */
}
void reboot(void) {
    for (int i = 0; i < 100000; i++) if (!(({ uint8_t s; __asm__ volatile("inb $0x64,%0" : "=a"(s)); s; }) & 2)) break;
    __asm__ volatile("outb %0,$0x64" : : "a"((uint8_t)0xFE));
    for (;;) __asm__ volatile("hlt");
}

/* ---- E820 ---- */
int e820_get(e820_t *out, int max) {
    int n = 0; uint32_t cont = 0;
    do {
        bios_regs_t r; memset(&r, 0, sizeof r);
        memset((void *)E820_BUF, 0, 24);
        r.eax = 0xE820; r.ebx = cont; r.ecx = 24; r.edx = 0x534D4150; r.edi = E820_BUF;
        bios_int(0x15, &r);
        if ((r.eflags & 1) || r.eax != 0x534D4150) break;
        if (r.ecx >= 20 && n < max) {
            memcpy(&out[n].base, (void *)E820_BUF, 8);
            memcpy(&out[n].len, (void *)(E820_BUF + 8), 8);
            memcpy(&out[n].type, (void *)(E820_BUF + 16), 4);
            n++;
        }
        cont = r.ebx;
    } while (cont);
    return n;
}
