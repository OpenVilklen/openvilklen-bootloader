#!/bin/sh
# Builds an MBR disk (FAT32 partition, type EF, active) that boots in BOTH BIOS and UEFI.
# usage: mkdisk_mbr.sh disk.img BOOTX64.EFI openvilklen.conf [file | src=name ...]
set -e
img=$1; efi=$2; conf=$3; shift 3
here=$(dirname "$0")
rm -f "$img"; truncate -s 128M "$img"
printf 'label: dos\nstart=2048, type=ef, bootable\n' | sfdisk -q "$img"
mkfs.vfat -F 32 -n OPENVILKLEN --offset 2048 "$img" 130000 >/dev/null 2>&1
M="-i $img@@1048576"
mmd $M ::/EFI ::/EFI/BOOT ::/EFI/openvilklen
mcopy $M "$efi" ::/EFI/BOOT/BOOTX64.EFI
mcopy $M "$efi" ::/EFI/openvilklen/openvilklenx64.efi
mcopy $M "$conf" ::/EFI/openvilklen/openvilklen.conf
for f in "$@"; do case "$f" in *=*) d=$(dirname "${f#*=}"); [ "$d" = . ] || mmd $M "::/$d" 2>/dev/null || true; mcopy $M "${f%%=*}" "::/${f#*=}";; *) mcopy $M "$f" ::/;; esac; done
python3 "$here/biosinstall.py" "$img"
