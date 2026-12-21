#!/bin/sh
# usage: mkdisk.sh disk.img BOOTX64.EFI openvilklen.conf [file...]   (extra files go to the ESP root; "src=name" renames)
set -e
img=$1; efi=$2; conf=$3; shift 3
rm -f "$img"; truncate -s 128M "$img"
sgdisk -o -n1:2048:0 -t1:ef00 -c1:ESP "$img" >/dev/null
mkfs.vfat -F 32 -n OPENVILKLEN --offset 2048 "$img" 130000 >/dev/null
M="-i $img@@1048576"
mmd $M ::/EFI ::/EFI/BOOT ::/EFI/openvilklen
mcopy $M "$efi" ::/EFI/BOOT/BOOTX64.EFI
mcopy $M "$efi" ::/EFI/openvilklen/openvilklenx64.efi
mcopy $M "$conf" ::/EFI/openvilklen/openvilklen.conf
for f in "$@"; do          # "src" or "src=name-on-esp"
    case "$f" in *=*) d=$(dirname "${f#*=}"); [ "$d" = . ] || mmd $M "::/$d" 2>/dev/null || true; mcopy $M "${f%%=*}" "::/${f#*=}";; *) mcopy $M "$f" ::/;; esac
done
echo "disk: $img"
