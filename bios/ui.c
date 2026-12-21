#include "ui.h"
#include "bios.h"

#define A_NORMAL 0x07
#define A_TITLE  0x1F
#define A_BOX    0x0B
#define A_SEL    0x70
#define A_DIM    0x03
#define A_KEY    0x0E

static void at(int x, int y, uint8_t attr, const char *fmt, ...) {
    char b[256]; va_list ap; va_start(ap, fmt); kvsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    const uint8_t *p = (const uint8_t *)b;
    while (*p) {
        uint32_t c = *p;
        if (c < 0x80) p++;
        else if ((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
            c = ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3;
            switch (c) {                                         /* UTF-8 box drawing -> CP437 */
            case 0x250C: c = 0xDA; break; case 0x2500: c = 0xC4; break; case 0x2510: c = 0xBF; break;
            case 0x2502: c = 0xB3; break; case 0x2514: c = 0xC0; break; case 0x2518: c = 0xD9; break;
            case 0x25B2: c = 0x1E; break; case 0x25BC: c = 0x1F; break; default: c = '?';
            }
        } else { c = '?'; p++; while ((*p & 0xC0) == 0x80) p++; }
        vga_put(x++, y, attr, (uint8_t)c);
    }
}

static bool edit_line(char *buf, size_t cap, int x, int y, int width) {
    size_t len = kstrlen(buf), pos = len, view = 0;
    for (;;) {
        if (pos < view) view = pos;
        if (pos >= view + (size_t)width - 1) view = pos - width + 2;
        at(x, y, A_NORMAL, "%-*.*s", width, width, buf + view);
        vga_cursor(x + (int)(pos - view), y, true);
        int k = key_wait(), sc = k >> 8, ch = k & 0xFF;
        if (ch == '\r') { vga_cursor(0, 0, false); return true; }
        if (sc == 0x01) { vga_cursor(0, 0, false); return false; }
        if (sc == 0x4B && pos) pos--;
        else if (sc == 0x4D && pos < len) pos++;
        else if (sc == 0x47) pos = 0;
        else if (sc == 0x4F) pos = len;
        else if (sc == 0x53 && pos < len) { memmove(buf + pos, buf + pos + 1, len - pos); len--; }
        else if (ch == 8 && pos) { memmove(buf + pos - 1, buf + pos, len - pos + 1); pos--; len--; }
        else if (ch >= 32 && ch < 127 && len + 1 < cap) { memmove(buf + pos + 1, buf + pos, len - pos + 1); buf[pos++] = (char)ch; len++; }
    }
}

static const char *proto_name(const Entry *e) { return e->proto == PROTO_LINUX ? "Linux" : e->proto == PROTO_ISO ? "ISO" : "Chain"; }

static void draw(Config *cfg, int sel, int top, int vis, int x0, int bw, int remaining, bool counting) {
    int y0 = 4;
    at(0, 1, A_TITLE, "%-*s", COLS, "");
    at(2, 1, A_TITLE, "%s", cfg->title);
    at(COLS - 25, 1, A_TITLE, "OpenVilklen 1.0 (BIOS)");
    at(x0, y0 - 1, A_BOX, "┌"); for (int i = 1; i < bw - 1; i++) at(x0 + i, y0 - 1, A_BOX, "─"); at(x0 + bw - 1, y0 - 1, A_BOX, "┐");
    for (int r = 0; r < vis; r++) {
        int i = top + r;
        at(x0, y0 + r, A_BOX, "│"); at(x0 + bw - 1, y0 + r, A_BOX, "│");
        if (i < cfg->n) {
            const Entry *e = &cfg->entries[i];
            uint8_t a = (i == sel) ? A_SEL : A_NORMAL;
            at(x0 + 1, y0 + r, a, " %-*.*s", bw - 12, bw - 12, e->name);
            at(x0 + bw - 11, y0 + r, i == sel ? A_SEL : A_DIM, "%8s  ", proto_name(e));
        } else at(x0 + 1, y0 + r, A_NORMAL, "%-*s", bw - 2, "");
    }
    at(x0, y0 + vis, A_BOX, "└"); for (int i = 1; i < bw - 1; i++) at(x0 + i, y0 + vis, A_BOX, "─"); at(x0 + bw - 1, y0 + vis, A_BOX, "┘");
    if (top > 0) at(x0 + bw - 3, y0 - 1, A_BOX, "▲");
    if (top + vis < cfg->n) at(x0 + bw - 3, y0 + vis, A_BOX, "▼");

    int iy = y0 + vis + 2; const Entry *e = &cfg->entries[sel];
    for (int k = 0; k < 3; k++) at(x0, iy + k, A_DIM, "%-*s", bw, "");
    if (e->proto == PROTO_ISO) {
        at(x0, iy, A_DIM, "iso    : %.*s", bw - 10, e->iso.path);
        at(x0, iy + 1, A_DIM, "kernel : %.*s (inside the ISO)", bw - 30, e->image.path);
        if (e->cmdline && *e->cmdline) at(x0, iy + 2, A_DIM, "cmdline: %.*s", bw - 10, e->cmdline);
    } else if (e->proto == PROTO_LINUX) {
        at(x0, iy, A_DIM, "kernel : %.*s", bw - 10, e->image.path);
        if (e->ninitrd) at(x0, iy + 1, A_DIM, "initrd : %.*s%s", bw - 18, e->initrd[0].path, e->ninitrd > 1 ? " (+more)" : "");
        if (e->cmdline && *e->cmdline) at(x0, iy + 2, A_DIM, "cmdline: %.*s", bw - 10, e->cmdline);
    } else {
        at(x0, iy, A_DIM, "chainload: drive %s partition %d", e->drive ? "set" : "boot", e->partition);
    }
    int fy = ROWS - 3;
    at(x0, fy, A_NORMAL, "%-*s", COLS - x0, "");
    at(x0, fy, A_KEY, "Up/Down"); at(x0 + 7, fy, A_NORMAL, " select  ");
    at(x0 + 16, fy, A_KEY, "Enter"); at(x0 + 21, fy, A_NORMAL, " boot  ");
    int cx = x0 + 28;
    if (cfg->editor) { at(cx, fy, A_KEY, "e"); at(cx + 1, fy, A_NORMAL, " edit  "); cx += 8; }
    at(cx, fy, A_KEY, "r"); at(cx + 1, fy, A_NORMAL, " reboot");
    at(x0, fy + 1, A_NORMAL, "%-*s", COLS - x0, "");
    if (counting) at(x0, fy + 1, A_NORMAL, "Booting '%.*s' in %d s - press any key to stop", 36, cfg->entries[cfg->def].name, remaining);
}

UiResult ui_menu(Config *cfg, bool *stop_timeout) {
    UiResult res; memset(&res, 0, sizeof res);
    int sel = cfg->def;
    if (cfg->timeout == 0 && !*stop_timeout) { res.act = ACT_BOOT; res.index = sel; return res; }
    int vis = cfg->n < ROWS - 13 ? cfg->n : ROWS - 13; if (vis < 1) vis = 1;
    int bw = 72, x0 = (COLS - bw) / 2, top = 0;
    bool counting = cfg->timeout > 0 && !*stop_timeout; int remaining = cfg->timeout;

    tty_color(A_NORMAL); tty_clear(); vga_cursor(0, 0, false);
    for (;;) {
        if (sel < top) top = sel;
        if (sel >= top + vis) top = sel - vis + 1;
        draw(cfg, sel, top, vis, x0, bw, remaining, counting);

        int k = -1;
        for (int i = 0; i < 50 && k < 0; i++) { k = key_poll(); if (k < 0) sleep_ms(20); }
        if (k < 0) {
            if (counting && --remaining <= 0) { res.act = ACT_BOOT; res.index = cfg->def; return res; }
            continue;
        }
        if (counting) { counting = false; *stop_timeout = true; }
        int sc = k >> 8, ch = k & 0xFF;
        if (sc == 0x48 && sel > 0) sel--;
        else if (sc == 0x50 && sel < cfg->n - 1) sel++;
        else if (sc == 0x47) sel = 0;
        else if (sc == 0x4F) sel = cfg->n - 1;
        else if (sc == 0x49) sel = sel > vis ? sel - vis : 0;
        else if (sc == 0x51) sel = sel + vis < cfg->n ? sel + vis : cfg->n - 1;
        else if (ch == '\r') { res.act = ACT_BOOT; res.index = sel; return res; }
        else if (ch >= '1' && ch <= '9' && ch - '1' < cfg->n) sel = ch - '1';
        else if (ch == 'r' || ch == 'R') { res.act = ACT_REBOOT; return res; }
        else if ((ch == 'e' || ch == 'E') && cfg->editor && cfg->entries[sel].proto != PROTO_BIOS) {
            const Entry *e = &cfg->entries[sel];
            ksnprintf(res.cmdline, sizeof res.cmdline, "%s", e->cmdline ? e->cmdline : "");
            int y = ROWS - 6;
            at(x0, y - 1, A_KEY, "Edit command line  (Enter = boot with it, Esc = cancel)");
            at(x0, y, A_BOX, "> ");
            if (edit_line(res.cmdline, sizeof res.cmdline, x0 + 2, y, bw - 3)) { res.act = ACT_BOOT; res.index = sel; return res; }
            res.cmdline[0] = 0;
            at(x0, y - 1, A_NORMAL, "%-*s", bw, ""); at(x0, y, A_NORMAL, "%-*s", bw, "");
        }
    }
}
