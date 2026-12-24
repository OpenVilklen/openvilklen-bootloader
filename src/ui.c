#include "ui.h"

static int cols = 80, rows = 25;

#define A_NORMAL  ATTR(CLR_LGRAY, CLR_BLACK)
#define A_TITLE   ATTR(CLR_WHITE, CLR_BLUE)
#define A_BOX     ATTR(CLR_LCYAN, CLR_BLACK)
#define A_SEL     ATTR(CLR_BLACK, CLR_LGRAY)
#define A_DIM     ATTR(CLR_CYAN, CLR_BLACK)
#define A_KEY     ATTR(CLR_YELLOW, CLR_BLACK)
#define A_ERR     ATTR(CLR_LRED, CLR_BLACK)

static void at(int x, int y, UINTN attr, const char *fmt, ...) {
    char b[512]; va_list ap; va_start(ap, fmt);
    kvsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    ST->ConOut->SetCursorPosition(ST->ConOut, x, y);
    ST->ConOut->SetAttribute(ST->ConOut, attr);
    out_str(b);
}

void ui_clear(UINTN attr) {
    ST->ConOut->SetAttribute(ST->ConOut, attr);
    ST->ConOut->ClearScreen(ST->ConOut);
}

void ui_init(void) {
    EFI_SIMPLE_TEXT_OUTPUT *o = ST->ConOut;
    UINTN best = 0, bc = 80, br = 25;
    for (int m = 0; m < o->Mode->MaxMode; m++) {              /* pick the biggest text mode */
        UINTN c, r;
        if (EFI_ERROR(o->QueryMode(o, m, &c, &r))) continue;
        if (c * r > bc * br) { best = m; bc = c; br = r; }
    }
    if (bc * br > 80 * 25 && !EFI_ERROR(o->SetMode(o, best))) { cols = (int)bc; rows = (int)br; }
    else { UINTN c = 80, r = 25; o->QueryMode(o, o->Mode->Mode, &c, &r); cols = (int)c; rows = (int)r; }
    o->EnableCursor(o, false);
    ui_clear(A_NORMAL);
}

void ui_wait_key(void) {
    UINTN idx; EFI_INPUT_KEY k;
    ST->ConIn->Reset(ST->ConIn, false);
    BS->WaitForEvent(1, &ST->ConIn->WaitForKey, &idx);
    ST->ConIn->ReadKeyStroke(ST->ConIn, &k);
}

/* ---- single-line editor (used for the kernel command line) ---- */
static bool edit_line(char *buf, size_t cap, int x, int y, int width) {
    size_t len = kstrlen(buf), pos = len, view = 0;
    EFI_SIMPLE_TEXT_OUTPUT *o = ST->ConOut;
    for (;;) {
        if (pos < view) view = pos;
        if (pos >= view + (size_t)width - 1) view = pos - width + 2;
        at(x, y, A_NORMAL, "%-*.*s", width, width, buf + view);
        o->SetCursorPosition(o, x + (int)(pos - view), y);
        o->EnableCursor(o, true);

        UINTN idx; EFI_INPUT_KEY k;
        BS->WaitForEvent(1, &ST->ConIn->WaitForKey, &idx);
        if (EFI_ERROR(ST->ConIn->ReadKeyStroke(ST->ConIn, &k))) continue;

        if (k.UnicodeChar == '\r') { o->EnableCursor(o, false); return true; }
        if (k.ScanCode == SCAN_ESC) { o->EnableCursor(o, false); return false; }
        if (k.ScanCode == SCAN_LEFT && pos) pos--;
        else if (k.ScanCode == SCAN_RIGHT && pos < len) pos++;
        else if (k.ScanCode == SCAN_HOME) pos = 0;
        else if (k.ScanCode == SCAN_END) pos = len;
        else if (k.ScanCode == SCAN_DELETE && pos < len) { memmove(buf + pos, buf + pos + 1, len - pos); len--; }
        else if (k.UnicodeChar == 8 && pos) { memmove(buf + pos - 1, buf + pos, len - pos + 1); pos--; len--; }
        else if (k.UnicodeChar >= 32 && k.UnicodeChar < 127 && len + 1 < cap) {
            memmove(buf + pos + 1, buf + pos, len - pos + 1);
            buf[pos++] = (char)k.UnicodeChar; len++;
        }
    }
}

/* ---- Vilklen branding: enabled when the config title starts with "Vilklen" ---- */
typedef struct { UINT32 ver, w, h, fmt, mask[4], per_line; } GopInfo;
typedef struct { UINT32 max, mode; GopInfo *info; } GopMode;
typedef struct Gop Gop;
struct Gop {
    void *query, *set;
    EFI_STATUS (EFIAPI *blt)(Gop *, void *buf, UINTN op, UINTN sx, UINTN sy, UINTN dx, UINTN dy, UINTN w, UINTN h, UINTN delta);
    GopMode *mode;
};

static bool branded(const Config *cfg) { return !memcmp(cfg->title, "Vilklen", 7); }

/* One stroke of the V: a slanted bar, filled row by row (pixels are 0x00RRGGBB). */
static void bar(Gop *g, UINT32 color, int x, int y, int w, int h, int slant) {
    for (int r = 0; r < h; r++)
        g->blt(g, &color, 0 /* fill */, 0, 0, x + slant * r / h, y + r, w, 1, 0);
}

static void draw_logo(void) {
    EFI_GUID id = { 0x9042a9de, 0x23dc, 0x4a38, { 0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a } };
    Gop *g = NULL;
    if (EFI_ERROR(BS->LocateProtocol(&id, NULL, (void **)&g)) || !g) return;
    int u = (int)g->mode->info->h / 100;          /* scale with the screen */
    int cx = (int)g->mode->info->w / 2, y = 3 * u;
    bar(g, 0x0035a854, cx - 9 * u, y, 5 * u, 15 * u, 7 * u);
    bar(g, 0x008fe3a5, cx + 4 * u, y, 5 * u, 15 * u, -7 * u);
}

/* ---- menu ---- */
static const char *proto_name(const Entry *e) { return e->proto == PROTO_LINUX ? "Linux" : e->proto == PROTO_ISO ? "ISO" : "EFI"; }

static void draw(Config *cfg, int sel, int top, int vis, int x0, int bw, int remaining, bool counting) {
    bool brand = branded(cfg);
    UINTN bx = brand ? ATTR(CLR_LGREEN, CLR_BLACK) : A_BOX;
    int y0 = brand ? rows / 4 + 3 : 4;
    if (brand) {
        at((cols - (int)kstrlen(cfg->title)) / 2, rows / 4, ATTR(CLR_LGREEN, CLR_BLACK), "%s", cfg->title);
    } else {
        at(0, 1, A_TITLE, "%-*s", cols - 1, "");
        at(2, 1, A_TITLE, "%s", cfg->title);
        at(cols - 18, 1, A_TITLE, "OpenVilklen 1.0");
    }

    at(x0, y0 - 1, bx, "┌"); for (int i = 1; i < bw - 1; i++) at(x0 + i, y0 - 1, bx, "─");
    at(x0 + bw - 1, y0 - 1, bx, "┐");
    for (int r = 0; r < vis; r++) {
        int i = top + r;
        at(x0, y0 + r, bx, "│");
        at(x0 + bw - 1, y0 + r, bx, "│");
        if (i < cfg->n) {
            const Entry *e = &cfg->entries[i];
            UINTN a = (i == sel) ? (brand ? ATTR(CLR_WHITE, CLR_GREEN) : A_SEL) : A_NORMAL;
            at(x0 + 1, y0 + r, a, " %-*.*s", bw - 12, bw - 12, e->name);
            at(x0 + bw - 11, y0 + r, i == sel ? a : A_DIM, "%8s  ", proto_name(e));
        } else at(x0 + 1, y0 + r, A_NORMAL, "%-*s", bw - 2, "");
    }
    at(x0, y0 + vis, bx, "└"); for (int i = 1; i < bw - 1; i++) at(x0 + i, y0 + vis, bx, "─");
    at(x0 + bw - 1, y0 + vis, bx, "┘");
    if (top > 0)              at(x0 + bw - 3, y0 - 1, bx, "▲");
    if (top + vis < cfg->n)   at(x0 + bw - 3, y0 + vis, bx, "▼");

    /* details of the selected entry */
    int iy = y0 + vis + 2, iw = bw;
    const Entry *e = &cfg->entries[sel];
    at(x0, iy,     A_DIM, "%-*s", iw, ""); at(x0, iy + 1, A_DIM, "%-*s", iw, ""); at(x0, iy + 2, A_DIM, "%-*s", iw, "");
    if (e->proto == PROTO_ISO) {
        at(x0, iy,     A_DIM, "iso    : fs%d:%.*s", e->iso.vol, iw - 14, e->iso.path);
        at(x0, iy + 1, A_DIM, "kernel : %.*s (inside the ISO)", iw - 30, e->image.path);
    } else
    at(x0, iy,     A_DIM, "%s: fs%d:%.*s", e->proto == PROTO_LINUX ? "kernel " : "image  ", e->image.vol, iw - 14, e->image.path);
    if (e->proto == PROTO_LINUX && e->ninitrd) at(x0, iy + 1, A_DIM, "initrd : %.*s%s", iw - 16, e->initrd[0].path, e->ninitrd > 1 ? " (+more)" : "");
    if (e->cmdline && *e->cmdline) at(x0, iy + 2, A_DIM, "cmdline: %.*s", iw - 10, e->cmdline);

    /* footer */
    int fy = rows - 3;
    at(x0, fy, A_NORMAL, "%-*s", cols - x0 - 1, "");
    at(x0, fy, A_KEY, "Up/Down"); at(x0 + 7, fy, A_NORMAL, " select  ");
    at(x0 + 16, fy, A_KEY, "Enter"); at(x0 + 21, fy, A_NORMAL, " boot  ");
    int cx = x0 + 28;
    if (cfg->editor) { at(cx, fy, A_KEY, "e"); at(cx + 1, fy, A_NORMAL, " edit  "); cx += 8; }
    at(cx, fy, A_KEY, "f"); at(cx + 1, fy, A_NORMAL, " firmware  ");
    at(cx + 12, fy, A_KEY, "r"); at(cx + 13, fy, A_NORMAL, " reboot  ");
    at(cx + 22, fy, A_KEY, "s"); at(cx + 23, fy, A_NORMAL, " shutdown");
    at(x0, fy + 1, A_NORMAL, "%-*s", cols - x0 - 1, "");
    if (counting) at(x0, fy + 1, A_NORMAL, "Booting '%.*s' in %d s - press any key to stop", 40, cfg->entries[cfg->def].name, remaining);
}

UiResult ui_menu(Config *cfg, bool *stop_timeout) {
    UiResult res; memset(&res, 0, sizeof res);
    int sel = cfg->def;

    if (cfg->timeout == 0 && !*stop_timeout) { res.act = ACT_BOOT; res.index = sel; return res; }

    int top_rows = branded(cfg) ? rows / 4 + 12 : 13;
    int vis = cfg->n < rows - top_rows ? cfg->n : rows - top_rows; if (vis < 3) vis = cfg->n < 3 ? cfg->n : 3;
    int bw = cols - 8; if (bw > 76) bw = 76; if (bw < 40) bw = cols - 2;
    int x0 = (cols - bw) / 2, top = 0;

    EFI_EVENT timer = NULL; bool counting = false; int remaining = cfg->timeout;
    if (cfg->timeout > 0 && !*stop_timeout && !EFI_ERROR(BS->CreateEvent(EVT_TIMER, TPL_APPLICATION, NULL, NULL, &timer))) {
        BS->SetTimer(timer, TimerPeriodic, 10000000ULL);
        counting = true;
    }

    ui_clear(A_NORMAL);
    if (branded(cfg)) draw_logo();
    for (;;) {
        if (sel < top) top = sel;
        if (sel >= top + vis) top = sel - vis + 1;
        draw(cfg, sel, top, vis, x0, bw, remaining, counting);

        EFI_EVENT evs[2] = { ST->ConIn->WaitForKey, timer };
        UINTN idx = 0;
        BS->WaitForEvent(counting ? 2 : 1, evs, &idx);

        if (counting && idx == 1) {
            if (--remaining <= 0) { res.act = ACT_BOOT; res.index = cfg->def; break; }
            continue;
        }
        EFI_INPUT_KEY k;
        if (EFI_ERROR(ST->ConIn->ReadKeyStroke(ST->ConIn, &k))) continue;
        if (counting) { counting = false; *stop_timeout = true; BS->SetTimer(timer, TimerCancel, 0); }

        if (k.ScanCode == SCAN_UP && sel > 0) sel--;
        else if (k.ScanCode == SCAN_DOWN && sel < cfg->n - 1) sel++;
        else if (k.ScanCode == SCAN_HOME) sel = 0;
        else if (k.ScanCode == SCAN_END) sel = cfg->n - 1;
        else if (k.ScanCode == SCAN_PGUP) sel = sel > vis ? sel - vis : 0;
        else if (k.ScanCode == SCAN_PGDN) sel = sel + vis < cfg->n ? sel + vis : cfg->n - 1;
        else if (k.UnicodeChar == '\r') { res.act = ACT_BOOT; res.index = sel; break; }
        else if (k.UnicodeChar >= '1' && k.UnicodeChar <= '9' && k.UnicodeChar - '1' < cfg->n) sel = k.UnicodeChar - '1';
        else if (k.UnicodeChar == 'f' || k.UnicodeChar == 'F') { res.act = ACT_FIRMWARE; break; }
        else if (k.UnicodeChar == 'r' || k.UnicodeChar == 'R') { res.act = ACT_REBOOT; break; }
        else if (k.UnicodeChar == 's' || k.UnicodeChar == 'S') { res.act = ACT_SHUTDOWN; break; }
        else if ((k.UnicodeChar == 'e' || k.UnicodeChar == 'E') && cfg->editor) {
            const Entry *e = &cfg->entries[sel];
            ksnprintf(res.cmdline, sizeof res.cmdline, "%s", e->cmdline ? e->cmdline : "");
            int y = rows - 6;
            at(x0, y - 1, A_KEY, "Edit command line  (Enter = boot with it, Esc = cancel)");
            at(x0, y, A_BOX, "> ");
            if (edit_line(res.cmdline, sizeof res.cmdline, x0 + 2, y, bw - 3)) { res.act = ACT_BOOT; res.index = sel; res.cmdline[sizeof res.cmdline - 1] = 0; break; }
            res.cmdline[0] = 0;
            at(x0, y - 1, A_NORMAL, "%-*s", bw, ""); at(x0, y, A_NORMAL, "%-*s", bw, "");
        }
    }
    if (timer) { BS->SetTimer(timer, TimerCancel, 0); BS->CloseEvent(timer); }
    return res;
}
