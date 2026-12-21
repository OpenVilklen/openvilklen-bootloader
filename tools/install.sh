#!/bin/sh
# Installs OpenVilklen onto a mounted EFI System Partition.
#   sudo tools/install.sh /boot/efi [--removable] [--efibootmgr /dev/sdX 1]
set -e
esp=$1; shift || { echo "usage: $0 <esp-mountpoint> [--removable] [--efibootmgr <disk> <part#>]"; exit 1; }
here=$(dirname "$0")/..; efi=$here/build/BOOTX64.EFI
[ -f "$efi" ] || { echo "build first: make"; exit 1; }
mkdir -p "$esp/EFI/openvilklen"
cp "$efi" "$esp/EFI/openvilklen/openvilklenx64.efi"
[ -f "$esp/EFI/openvilklen/openvilklen.conf" ] || cp "$here/conf/openvilklen.conf" "$esp/EFI/openvilklen/openvilklen.conf"
echo "installed: $esp/EFI/openvilklen/openvilklenx64.efi  (config: $esp/EFI/openvilklen/openvilklen.conf)"
while [ $# -gt 0 ]; do case "$1" in
  --removable) mkdir -p "$esp/EFI/BOOT"; cp "$efi" "$esp/EFI/BOOT/BOOTX64.EFI"; echo "also copied to EFI/BOOT/BOOTX64.EFI (removable-media path)";;
  --efibootmgr) efibootmgr --create --disk "$2" --part "$3" --label "OpenVilklen" --loader '\EFI\openvilklen\openvilklenx64.efi'; shift 2;;
esac; shift; done
