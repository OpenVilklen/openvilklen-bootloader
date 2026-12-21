#include "boot.h"
#include "ui.h"

static Config cfg;
static const char *conf_paths[] = { "/EFI/openvilklen/openvilklen.conf", "/openvilklen.conf", "/boot/openvilklen.conf", "/EFI/BOOT/openvilklen.conf" };

static void firmware_setup(void) {
    UINT64 v = 0; UINTN sz = sizeof v; UINT32 attr = 0;
    ST->RuntimeServices->GetVariable(L"OsIndications", &gGlobalVariableGuid, &attr, &sz, &v);
    v |= 1;                                              /* EFI_OS_INDICATIONS_BOOT_TO_FW_UI */
    ST->RuntimeServices->SetVariable(L"OsIndications", &gGlobalVariableGuid, 7, sizeof v, &v);
    ST->RuntimeServices->ResetSystem(EFI_RESET_COLD, 0, 0, NULL);
}

EFI_STATUS efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st) {
    ST = st; BS = st->BootServices; IMG = image;
    BS->SetWatchdogTimer(0, 0, 0, NULL);                 /* firmware would reset us after 5 minutes */

    EFI_LOADED_IMAGE *li = NULL;
    BS->HandleProtocol(image, &gLoadedImageGuid, (void **)&li);
    volumes_init(li ? li->DeviceHandle : NULL);

    /* configuration */
    char *text = NULL; UINTN tsz = 0; int problems = 0; bool have_conf = false;
    for (unsigned i = 0; i < sizeof conf_paths / sizeof conf_paths[0] && !have_conf; i++)
        if (!EFI_ERROR(file_read(0, conf_paths[i], (void **)&text, &tsz))) have_conf = true;
    if (have_conf) problems = config_parse(text, &cfg);
    else { cfg.title = "OpenVilklen Boot Manager"; cfg.timeout = 5; cfg.editor = true; }
    config_drop(&cfg, PROTO_BIOS);                       /* legacy-BIOS chainload entries make no sense here */
    discover_entries(&cfg);

    ui_init();
    if (cfg.n == 0) {
        ui_clear(ATTR(CLR_LGRAY, CLR_BLACK));
        kprint("OpenVilklen: no boot entries.\n\n%s\n\nPress f for firmware setup, r to reboot, any other key for the shell.\n",
               have_conf ? "openvilklen.conf has no valid entries." : "openvilklen.conf not found (looked in /EFI/openvilklen/, /boot/, /).");
        UINTN idx; EFI_INPUT_KEY k;
        BS->WaitForEvent(1, &ST->ConIn->WaitForKey, &idx); ST->ConIn->ReadKeyStroke(ST->ConIn, &k);
        if (k.UnicodeChar == 'f') firmware_setup();
        if (k.UnicodeChar == 'r') ST->RuntimeServices->ResetSystem(EFI_RESET_COLD, 0, 0, NULL);
        return EFI_NOT_FOUND;
    }
    if (problems) { kprint("openvilklen.conf: %d line(s) ignored\n", problems); BS->Stall(1500000); }

    bool stop_timeout = false;
    for (;;) {
        UiResult r = ui_menu(&cfg, &stop_timeout);
        switch (r.act) {
        case ACT_FIRMWARE: firmware_setup(); break;
        case ACT_REBOOT:   ST->RuntimeServices->ResetSystem(EFI_RESET_COLD, 0, 0, NULL); break;
        case ACT_SHUTDOWN: ST->RuntimeServices->ResetSystem(EFI_RESET_SHUTDOWN, 0, 0, NULL); break;
        case ACT_BOOT: {
            const Entry *e = &cfg.entries[r.index];
            ui_clear(ATTR(CLR_LGRAY, CLR_BLACK));
            kprint("Booting %s ...\n", e->name);
            EFI_STATUS s = boot_entry(e, r.cmdline[0] ? r.cmdline : e->cmdline);
            ST->ConOut->SetAttribute(ST->ConOut, ATTR(CLR_LRED, CLR_BLACK));
            kprint("\nBoot failed or returned: %s (0x%lx)\nPress any key to return to the menu.\n", efi_strerror(s), (uint64_t)s);
            ui_wait_key();
            stop_timeout = true;
            break;
        }
        }
    }
}
