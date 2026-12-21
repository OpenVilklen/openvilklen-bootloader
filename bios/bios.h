#pragma once
#include "platform.h"

typedef struct {
    uint32_t eax, ebx, ecx, edx, esi, edi, ebp;
    uint16_t ds, es;
    uint32_t eflags;
} bios_regs_t;

void bios_int(uint8_t n, bios_regs_t *r);       /* entry.asm: runs a real-mode BIOS interrupt */
void enter_linux(uint32_t seg);                 /* entry.asm: never returns */
void enter_chain(uint32_t drive);               /* entry.asm: never returns */
extern volatile uint8_t boot_drive_var;
extern uint32_t fs_lba_patch;

#define BOUNCE_ADDR 0x20000u                    /* 64 KiB below 1 MiB for INT 13h transfers */

/* disk */
bool disk_read(uint8_t drive, uint32_t lba, uint32_t count, void *dst);   /* count <= 64 */

/* console (VGA text mode 80x25) */
#define COLS 80
#define ROWS 25
void vga_init(void);
void vga_put(int x, int y, uint8_t attr, uint8_t ch);
void vga_cursor(int x, int y, bool show);
void tty_print(const char *fmt, ...);           /* scrolling teletype output at the cursor */
void tty_clear(void);
void tty_color(uint8_t attr);

/* keyboard / time */
int  key_poll(void);                            /* -1 or (scan << 8) | ascii */
int  key_wait(void);
void sleep_ms(uint32_t ms);
void reboot(void);

/* memory map */
typedef struct { uint64_t base, len; uint32_t type; } e820_t;
int  e820_get(e820_t *out, int max);
