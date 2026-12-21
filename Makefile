CC      := clang
TARGET  := -target x86_64-unknown-windows
CFLAGS  := $(TARGET) -std=c11 -O2 -Wall -Wextra -ffreestanding -fno-builtin -fshort-wchar \
           -fno-stack-protector -mno-red-zone -fno-unwind-tables -fno-asynchronous-unwind-tables -Isrc -Icommon
LDFLAGS := $(TARGET) -nostdlib -fuse-ld=lld -Wl,-subsystem:efi_application -Wl,-entry:efi_main -Wl,-nodefaultlib

SRC := $(wildcard src/*.c) common/config.c common/iso9660.c
OBJ := $(patsubst %.c,build/%.o,$(notdir $(SRC)))
vpath %.c src common

all: build/BOOTX64.EFI

build/%.o: %.c $(wildcard src/*.h common/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

build/BOOTX64.EFI: $(OBJ)
	$(CC) $(LDFLAGS) $^ -o $@
	@ls -l $@ | awk '{print "  " $$5 " bytes  " $$9}'

clean:
	rm -rf build
.PHONY: all clean

# ---------------- legacy BIOS build (stage1 MBR + stage2) ----------------
BCFLAGS := -m32 -std=gnu11 -Os -Wall -Wextra -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
           -mno-sse -mno-mmx -fcf-protection=none -fno-asynchronous-unwind-tables -fno-builtin -Ibios -Icommon
BOBJ := $(patsubst bios/%.c,build/bios/%.o,$(wildcard bios/*.c)) build/bios/config.o build/bios/iso9660.o

bios: build/openvilklen-stage1.bin build/openvilklen-stage2.bin

build/bios/%.o: bios/%.c $(wildcard bios/*.h common/*.h)
	@mkdir -p build/bios
	gcc $(BCFLAGS) -c $< -o $@
build/bios/config.o: common/config.c $(wildcard bios/*.h common/*.h)
	@mkdir -p build/bios
	gcc $(BCFLAGS) -c $< -o $@
build/bios/iso9660.o: common/iso9660.c $(wildcard bios/*.h common/*.h)
	@mkdir -p build/bios
	gcc $(BCFLAGS) -c $< -o $@
build/bios/entry.o: bios/entry.asm
	@mkdir -p build/bios
	nasm -f elf32 $< -o $@
build/openvilklen-stage2.elf: build/bios/entry.o $(BOBJ) bios/linker.ld
	ld -m elf_i386 -z noexecstack --no-warn-rwx-segments -T bios/linker.ld -o $@ build/bios/entry.o $(BOBJ)
build/openvilklen-stage2.bin: build/openvilklen-stage2.elf
	objcopy -O binary $< $@
	@s=$$(( ($$(stat -c %s $@) + 511) / 512 )); echo "  stage2: $$(stat -c %s $@) bytes ($$s sectors)"; [ $$s -le 120 ] || { echo "stage2 too big"; exit 1; }
build/openvilklen-stage1.bin: build/openvilklen-stage2.bin bios/stage1.asm
	nasm -f bin -DSTAGE2_SECTORS=$$(( ($$(stat -c %s build/openvilklen-stage2.bin) + 511) / 512 )) bios/stage1.asm -o $@

.PHONY: bios
