# OpenVilklen usage

## Where the configuration lives

OpenVilklen reads the first of these files that exists, on the partition it was started from:

1. `/EFI/openvilklen/openvilklen.conf`
2. `/openvilklen.conf`
3. `/boot/openvilklen.conf`
4. `/EFI/BOOT/openvilklen.conf`

The same file works for UEFI and BIOS. Entries a firmware cannot run are hidden (`efi` entries on
BIOS, `bios` entries on UEFI).

## Syntax

Lines starting with `#` are comments. `key: value` lines before the first entry are global options.
A line starting with `/` begins a new boot entry and gives its name. Keys are case-insensitive.

## Global options

| Key | Default | Meaning |
|---|---|---|
| `title` | `OpenVilklen Boot Manager` | text shown in the menu header |
| `timeout` | `5` | seconds before the default entry boots; `0` boots immediately; `no` waits forever |
| `default` | `1` | 1-based entry number, or an entry name |
| `editor` | `yes` | allow editing the command line with `e` |

## Entry options

| Key | Used by | Meaning |
|---|---|---|
| `protocol` | all | `linux`, `iso`, `efi` (alias `chainload`) or `bios` (alias `chain`) |
| `kernel` (aliases `path`, `kernel_path`, `image`) | linux, iso, efi | the kernel or EFI application; for `iso` the path is inside the ISO |
| `initrd` (alias `module_path`) | linux, iso | initial ramdisk; repeat the key for several (up to 8) |
| `cmdline` (alias `options`) | linux, iso, efi | kernel command line (EFI load options for `efi`) |
| `iso` | iso | path of the `.iso` file on the FAT partition |
| `partition` | bios | MBR partition 1-4 whose boot sector to run; omit for the disk's MBR |
| `drive` | bios | BIOS drive number such as `0x80`; default is the boot drive |

### Paths

`boot():/path` and a bare `/path` both mean "this partition". On UEFI, `fsN:/path` selects another
volume (`fs0` is the one OpenVilklen started from). Matching is case-insensitive and long file names
work.

### Command-line variables (protocol `iso`)

* `${iso}` expands to the path of the ISO file, for example `/isos/ubuntu.iso`
* `${label}` expands to the ISO's volume label; quote it if it can contain spaces

## Examples

```
timeout: 5
default: 1

/Arch Linux
    protocol: linux
    kernel:   boot():/arch/vmlinuz-linux
    initrd:   boot():/arch/initramfs-linux.img
    cmdline:  root=UUID=xxxxxxxx rw quiet

/Ubuntu live ISO
    protocol: iso
    iso:      boot():/isos/ubuntu.iso
    kernel:   /casper/vmlinuz
    initrd:   /casper/initrd
    cmdline:  boot=casper iso-scan/filename=${iso} quiet splash

/Windows (BIOS)
    protocol:  bios
    partition: 2

/UEFI shell
    protocol: efi
    path:     boot():/EFI/tools/shell.efi
```

## Command-line editing

Press `e` on a Linux or ISO entry. Enter boots with the edited line, Esc cancels. Left, Right, Home,
End, Delete and Backspace work as expected. The change applies to that boot only.
