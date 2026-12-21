#!/usr/bin/env python3
"""Install OpenVilklen's BIOS stage1/stage2 onto a disk image or device (MBR partition table).

  biosinstall.py DISK [--stage2-lba N] [--partition-lba N] [--build DIR]

stage1 goes into the first 440 bytes of the MBR (partition table and disk signature are kept).
stage2 is written at --stage2-lba (default 1; it must end before the first partition starts).
--partition-lba pins the FAT partition holding openvilklen.conf and the kernels; without it OpenVilklen
uses the active (or first) FAT partition of the MBR at boot time."""
import argparse, os, struct, sys

ap = argparse.ArgumentParser()
ap.add_argument("disk")
ap.add_argument("--stage2-lba", type=int, default=1)
ap.add_argument("--partition-lba", type=int, default=0)
ap.add_argument("--build", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build"))
a = ap.parse_args()

s1 = bytearray(open(os.path.join(a.build, "openvilklen-stage1.bin"), "rb").read())
s2 = bytearray(open(os.path.join(a.build, "openvilklen-stage2.bin"), "rb").read())
assert len(s1) == 440 and s2[4:8] == b"MNR2", "bad stage files - run 'make bios'"
nsec = (len(s2) + 511) // 512
s2 += b"\0" * (nsec * 512 - len(s2))
struct.pack_into("<I", s1, 0x1A8, a.stage2_lba)            # stage1: where stage2 lives
struct.pack_into("<I", s2, 8, a.partition_lba)             # stage2: FAT partition LBA (0 = autodetect)

with open(a.disk, "r+b") as d:
    d.seek(446); table = d.read(66)
    if table[64:66] != b"\x55\xaa":
        sys.exit("error: no MBR signature on %s - create an MBR partition table first" % a.disk)
    for i in range(4):
        start = struct.unpack_from("<I", table, i * 16 + 8)[0]
        if table[i * 16 + 4] and start and a.stage2_lba + nsec > start:
            sys.exit("error: stage2 (%d sectors at LBA %d) would overwrite partition %d (starts at %d)" % (nsec, a.stage2_lba, i + 1, start))
    d.seek(a.stage2_lba * 512); d.write(s2)
    d.seek(0); d.write(s1)
print("installed: stage1 -> MBR, stage2 -> LBA %d (%d sectors)%s" % (a.stage2_lba, nsec,
      ", FAT partition LBA %d" % a.partition_lba if a.partition_lba else ""))
