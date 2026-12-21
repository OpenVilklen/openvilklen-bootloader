#!/bin/sh
# Builds a tiny test initramfs (busybox) that prints a marker and powers off.
set -e
out=${1:-build/initrd.img}; w=$(mktemp -d)
mkdir -p $w/bin $w/proc $w/sys $w/dev
cp /usr/bin/busybox $w/bin/busybox
for t in sh mount echo cat poweroff sleep; do ln -s busybox $w/bin/$t; done
cat > $w/init <<'INIT'
#!/bin/sh
mount -t proc none /proc; mount -t sysfs none /sys
echo "=== OPENVILKLEN-TEST: kernel booted, initrd OK ==="
echo "cmdline: $(cat /proc/cmdline)"
poweroff -f
INIT
chmod +x $w/init
(cd $w && find . | cpio -o -H newc --quiet | gzip -9) > "$out"
rm -rf $w; echo "initrd: $out"
