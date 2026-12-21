<h1 align="center">OpenVilklen</h1>

<p align="center">A small, fast boot manager for x86 PCs. UEFI and legacy BIOS, written in C from scratch.</p>


### What is OpenVilklen?

OpenVilklen is a lightweight boot manager and bootloader for x86 / x86_64 PCs. One configuration
file drives both firmware types: the **UEFI** build is a single ~24 KiB `BOOTX64.EFI`, and the
**BIOS** build is a 440-byte MBR stage plus a ~15 KiB second stage. It has no third-party
dependencies and no libc: everything, including the FAT and ISO9660 drivers, is in this repository.

It was written to be read. Each part (firmware glue, filesystems, config parser, menu, boot
protocols) lives in its own short file, so the project doubles as a way to learn how bootloaders work.

<p align="center">
  <img src="docs/screenshots/uefi-menu.png" alt="OpenVilklen boot menu (UEFI)" width="48%"/>
  <img src="docs/screenshots/bios-menu.png" alt="OpenVilklen boot menu (BIOS)" width="48%"/>
</p>

### Supported firmware

* UEFI x86_64
* Legacy BIOS (x86), via a protected-mode second stage
* One MBR disk can boot in **both** modes (see `tools/mkdisk_mbr.sh`)

### Supported boot protocols

| Protocol | UEFI | BIOS | Notes |
|---|---|---|---|
| `linux` | yes | yes | bzImage + any number of initrds, editable command line |
| `iso` | yes | yes | kernel and initrd read from inside an `.iso` file; `${iso}` / `${label}` expand in the command line |
| `efi` | yes | no | chainload any EFI application |
| `bios` | no | yes | chainload the boot sector of a partition or disk |

Other operating systems are detected automatically on UEFI: Windows Boot Manager, GRUB,
systemd-boot, rEFInd and the shim loaders of common distributions.

### Supported partitioning schemes

* MBR (BIOS and UEFI)
* GPT (UEFI; BIOS needs a BIOS-boot partition and `--stage2-lba` / `--partition-lba`)

### Supported filesystems

* FAT12 / FAT16 / FAT32, with long file names
* ISO9660 with Rock Ridge and Joliet names (inside an `.iso` file)

Anything else the UEFI firmware itself can read is reachable through `fsN:/path` on UEFI.

### Menu

Arrow keys / Home / End / PgUp / PgDn / number keys to select, Enter to boot, `e` to edit the
kernel command line, `f` for firmware setup (UEFI), `r` to reboot, `s` to power off (UEFI),
countdown with any-key-to-cancel.

## Building the bootloader

Prerequisites: `make`, `clang` + `lld` (UEFI), `gcc` + `nasm` + GNU `ld` (BIOS), `python3`.

```bash
sudo apt install make clang lld gcc nasm python3
make all bios
```

The results are in `build/`:

* `BOOTX64.EFI`: the UEFI loader
* `openvilklen-stage1.bin`, `openvilklen-stage2.bin`: the BIOS loader

## Installing OpenVilklen

**UEFI.** Copy `BOOTX64.EFI` to `EFI/BOOT/BOOTX64.EFI` on a FAT32 partition (a USB stick works), put the
configuration at `EFI/openvilklen/openvilklen.conf`, then boot from it. Secure Boot must be off: the
loader is not signed. For an installed system:

```bash
sudo mount /dev/sdXN /mnt                      # the EFI System Partition
sudo tools/install.sh /mnt --efibootmgr /dev/sdX N
```

**BIOS (MBR disks).**

```bash
sudo dd if=/dev/sdX of=mbr-backup.bin bs=512 count=1     # keep a backup
sudo python3 tools/biosinstall.py /dev/sdX
```

This writes stage1 into the first 440 bytes of the MBR (the partition table is untouched) and
stage2 into the sectors after it. The kernel, initrds and configuration go on the active (or first)
FAT partition.

Both installers write to disks. Check the device name twice.

## Usage

See [docs/USAGE.md](docs/USAGE.md) for the configuration file reference, and
[conf/openvilklen.conf](conf/openvilklen.conf) for a commented example.

## Testing

`tools/test.sh /path/to/vmlinuz` builds everything and boots a real kernel with an initramfs under
QEMU, using OVMF for UEFI and SeaBIOS for BIOS: a GPT disk, an MBR disk in both firmware modes, and
an ISO in both firmware modes.

```bash
sudo apt install qemu-system-x86 ovmf mtools dosfstools gdisk fdisk cpio busybox-static xorriso
tools/test.sh /boot/vmlinuz-$(uname -r)
```

## Project layout

| Path | What it does |
|---|---|
| `src/` | UEFI front end: `efi.h` (the UEFI definitions used), `boot.c` (files, Linux/EFI/ISO boot), `ui.c`, `main.c` |
| `bios/` | BIOS front end: `stage1.asm` (MBR), `entry.asm` (real/protected mode switching), `fat.c`, `linux.c`, `ui.c`, `main.c` |
| `common/` | Code shared by both: `config.c` (config parser), `iso9660.c` |
| `conf/` | Example and test configurations |
| `tools/` | Installers, disk-image builders, QEMU test harness |
| `docs/` | Usage reference and screenshots |

## Status and limitations

* x86 / x86_64 only. No Multiboot, no graphical menu, no TPM measurements yet.
* Tested in QEMU (OVMF and SeaBIOS) with a Linux 6.8 kernel. Not yet tested on real hardware or with
  Windows chainloading. Try it on a USB stick or a virtual machine first.
* The kernel must live on a FAT partition (ext4 support is planned).
* An ISO stored on FAT32 must be smaller than 4 GiB. Windows ISOs are not supported.
* The UEFI loader is not signed, so Secure Boot has to be disabled.

## License

* Gnu General Public License Version 3.0.
