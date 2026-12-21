#!/bin/sh
# usage: qemu.sh disk.img [extra qemu args]   (OVMF UEFI, serial on stdio)
img=$1; shift
cp -n /usr/share/OVMF/OVMF_VARS_4M.fd /tmp/openvilklen_vars.fd 2>/dev/null
exec qemu-system-x86_64 -machine q35 -m 512 -nodefaults -vga std \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -drive if=pflash,format=raw,file=/tmp/openvilklen_vars.fd \
  -drive format=raw,file="$img" -serial stdio "$@"
