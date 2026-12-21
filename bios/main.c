#include "bios.h"
#include "fat.h"
#include "ui.h"
#include "linux.h"

static Config cfg;
static char conf_buf[65536 + 1];
static const char *conf_paths[] = { "/EFI/openvilklen/openvilklen.conf", "/openvilklen.conf", "/boot/openvilklen.conf", "/EFI/BOOT/openvilklen.conf" };

static bool is_fat_type(uint8_t t) {
    switch (t) { case 0x01: case 0x04: case 0x06: case 0x0B: case 0x0C: case 0x0E: case 0x14: case 0x16: case 0x1B: case 0x1C: case 0x1E: case 0xEF: return true; }
    return false;
}

static void die(const char *msg) {
    tty_color(0x0C); tty_print("\nOpenVilklen: %s\n", msg);
    tty_color(0x07); tty_print("Press any key to reboot.\n");
    key_wait(); reboot();
}

void stage2_main(void) {
    uint8_t drive = boot_drive_var;
    vga_init();

    /* which partition holds /EFI/openvilklen and the kernels? installer-patched value, else active/first FAT in the MBR */
    uint32_t part = fs_lba_patch;
    if (!part) {
        uint8_t mbr[512];
        if (!disk_read(drive, 0, 1, mbr)) die("cannot read the partition table");
        for (int pass = 0; pass < 2 && !part; pass++)
            for (int i = 0; i < 4 && !part; i++) {
                const uint8_t *p = mbr + 446 + i * 16;
                if (!is_fat_type(p[4]) || (pass == 0 && p[0] != 0x80)) continue;
                part = p[8] | (p[9] << 8) | (p[10] << 16) | ((uint32_t)p[11] << 24);
            }
        if (!part) die("no FAT partition found (GPT disks need: biosinstall.py --partition-lba N)");
    }
    if (!fat_mount(drive, part)) die("cannot mount the FAT partition");

    FatFile f; bool have = false;
    for (unsigned i = 0; i < sizeof conf_paths / sizeof conf_paths[0] && !have; i++)
        if (fat_open(conf_paths[i], &f) && !f.dir && f.size <= 65536 && fat_read_range(&f, 0, f.size, conf_buf)) { conf_buf[f.size] = 0; have = true; }
    if (!have) die("openvilklen.conf not found (looked in /EFI/openvilklen, /boot, /)");
    int problems = config_parse(conf_buf, &cfg);
    config_drop(&cfg, PROTO_EFI);                         /* UEFI-only entries */
    if (cfg.n == 0) die("openvilklen.conf has no entries for BIOS boot");
    if (problems) { tty_print("openvilklen.conf: %d line(s) ignored\n", problems); sleep_ms(1500); }

    bool stop_timeout = false;
    for (;;) {
        UiResult r = ui_menu(&cfg, &stop_timeout);
        if (r.act == ACT_REBOOT) reboot();
        const Entry *e = &cfg.entries[r.index];
        tty_color(0x07); tty_clear(); vga_cursor(0, 0, false);
        tty_print("Booting %s ...\n", e->name);
        if (e->proto == PROTO_LINUX || e->proto == PROTO_ISO) boot_linux(e, r.cmdline[0] ? r.cmdline : e->cmdline);
        else boot_chain(e, drive);
        tty_color(0x0C); tty_print("\nBoot failed. Press any key to return to the menu.\n");
        key_wait();
        stop_timeout = true;
    }
}
