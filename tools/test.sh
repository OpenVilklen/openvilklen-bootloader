#!/bin/sh
# End-to-end tests: UEFI (GPT disk) and one MBR disk booted in both BIOS and UEFI mode.
# usage: tools/test.sh /path/to/vmlinuz
set -e; cd "$(dirname "$0")/.."
K=$1; [ -f "$K" ] || { echo "usage: $0 /path/to/vmlinuz"; exit 2; }
make -s all bios 2>&1 | grep -E "error|warning" || true
sh tools/mkinitrd.sh build/initrd.img >/dev/null
ok() { sed 's/\x1b\[[0-9;]*[A-Za-z]//g' "$1" | grep -aq "OPENVILKLEN-TEST: kernel booted, initrd OK"; }
chk() { if ok "$1"; then echo "PASS: $2"; else echo "FAIL: $2"; FAILED=1; fi; }

sh tools/mkdisk.sh build/disk.img build/BOOTX64.EFI conf/test.conf "$K=vmlinuz" build/initrd.img >/dev/null 2>&1
python3 tools/qtest.py build/disk.img build/e2e_uefi 60 >/dev/null 2>&1 || true
chk build/e2e_uefi.serial2 "UEFI  (GPT disk)   -> Linux + initrd"

sed 's/^timeout: no/timeout: 2/' conf/hybrid.conf > build/hybrid_t.conf
sh tools/mkdisk_mbr.sh build/hyb.img build/BOOTX64.EFI build/hybrid_t.conf "$K=vmlinuz-6.8.0-155-generic" build/initrd.img >/dev/null 2>&1
QFW=bios python3 tools/qtest.py build/hyb.img build/e2e_bios 60 >/dev/null 2>&1 || true
chk build/e2e_bios.serial2 "BIOS  (MBR disk)   -> Linux + initrd"
python3 tools/qtest.py build/hyb.img build/e2e_hyb_uefi 60 >/dev/null 2>&1 || true
chk build/e2e_hyb_uefi.serial2 "UEFI  (same MBR disk) -> Linux + initrd"

# ISO boot: kernel + initrd exist ONLY inside /isos/test.iso on the FAT partition
mkdir -p build/isoroot/casper; cp "$K" build/isoroot/casper/vmlinuz; cp build/initrd.img build/isoroot/casper/initrd
xorriso -as mkisofs -quiet -R -J -V "TEST LIVE" -o build/test.iso build/isoroot >/dev/null 2>&1
sh tools/mkdisk_mbr.sh build/iso.img build/BOOTX64.EFI conf/iso-test.conf build/test.iso=isos/test.iso >/dev/null 2>&1
isochk() { if ok "$1" && sed 's/\x1b\[[0-9;]*[A-Za-z]//g' "$1" | grep -aq "iso-scan/filename=/isos/test.iso isolabel=TEST LIVE"; then echo "PASS: $2"; else echo "FAIL: $2"; FAILED=1; fi; }
QFW=bios python3 tools/qtest.py build/iso.img build/e2e_iso_bios 60 >/dev/null 2>&1 || true
isochk build/e2e_iso_bios.serial2 "BIOS  ISO (kernel+initrd inside .iso, cmdline expanded)"
python3 tools/qtest.py build/iso.img build/e2e_iso_uefi 60 >/dev/null 2>&1 || true
isochk build/e2e_iso_uefi.serial2 "UEFI  ISO (kernel+initrd inside .iso, cmdline expanded)"
[ -z "$FAILED" ] || exit 1
