; OpenVilklen stage2 entry: real mode -> 32-bit protected mode, plus the helpers that
; go back to real mode (BIOS calls, Linux real-mode entry, chainload).
; Everything here must live below 64 KiB (linker puts .text.entry first at 0x8000).
;
; Low-memory scratch (free conventional memory):
;   0x7000  bios_regs_t (36 bytes)   0x7040 saved esp   0x7044 real-mode IDT desc
;   0x7050  caller regs pointer    real-mode stack grows down from 0x6F00
section .text.entry
bits 16

REGS      equ 0x7000
SAVED_ESP equ 0x7040
RM_IDT    equ 0x7044
REGS_PTR  equ 0x7050

global _start, fs_lba_patch, boot_drive_var, bios_int, enter_linux, enter_chain
extern stage2_main, __bss_start, __bss_end

_start:
    jmp short real_start
    nop
    nop
    db 'MNR2'                   ; +4  magic
fs_lba_patch: dd 0              ; +8  LBA of the FAT partition (0 = autodetect), patched by the installer
boot_drive_var: db 0            ; +12

real_start:
    cli
    cld
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x6F00
    mov [boot_drive_var], dl
    mov word [RM_IDT], 0x03FF
    mov dword [RM_IDT+2], 0
    in al, 0x92                 ; fast A20
    test al, 2
    jnz .a20
    or al, 2
    and al, 0xFE
    out 0x92, al
.a20:
    lgdt [gdt_desc]
    mov eax, cr0
    or al, 1
    mov cr0, eax
    jmp dword 0x08:pm_entry

bits 32
pm_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x80000
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    xor eax, eax
    cld
    rep stosb
    call stage2_main
.hang:
    cli
    hlt
    jmp .hang

; void bios_int(uint8_t n, bios_regs_t *r)
bios_int:
    push ebp
    mov ebp, esp
    pushad
    cli
    mov esi, [ebp+12]
    mov [REGS_PTR], esi
    mov edi, REGS
    mov ecx, 9
    cld
    rep movsd
    mov al, [ebp+8]
    mov [int_insn+1], al
    mov [SAVED_ESP], esp
    jmp 0x18:rm16_entry

bits 16
rm16_entry:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:rm_start
rm_start:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov sp, 0x6F00
    lidt [RM_IDT]
    mov ebx, [REGS+4]
    mov ecx, [REGS+8]
    mov edx, [REGS+12]
    mov esi, [REGS+16]
    mov edi, [REGS+20]
    mov ebp, [REGS+24]
    mov es, [REGS+30]
    push word [REGS+28]
    mov eax, [REGS]
    pop ds
    sti
int_insn:
    int 0x00
    pushfd
    cli
    cld
    push eax
    xor ax, ax
    mov ds, ax
    pop eax
    mov [REGS], eax
    mov [REGS+4], ebx
    mov [REGS+8], ecx
    mov [REGS+12], edx
    mov [REGS+16], esi
    mov [REGS+20], edi
    mov [REGS+24], ebp
    mov ax, es
    mov [REGS+30], ax
    pop dword [REGS+32]
    lgdt [gdt_desc]
    mov eax, cr0
    or al, 1
    mov cr0, eax
    jmp dword 0x08:pm_back

bits 32
pm_back:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, [SAVED_ESP]
    mov edi, [REGS_PTR]
    mov esi, REGS
    mov ecx, 9
    cld
    rep movsd
    popad
    pop ebp
    ret

; void enter_linux(uint32_t seg)   seg = real-mode segment of the kernel setup code (0x9000)
enter_linux:
    mov ebx, [esp+4]
    cli
    jmp 0x18:rm_linux
bits 16
rm_linux:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:rm_linux2
rm_linux2:
    xor ax, ax
    mov ds, ax
    lidt [RM_IDT]
    mov ax, bx
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov sp, 0x8FF0
    add bx, 0x20
    push bx
    push word 0
    retf                        ; -> seg+0x20 : 0000  (kernel real-mode entry)

; void enter_chain(uint32_t drive)   boot sector already sits at 0x7C00
bits 32
enter_chain:
    mov edx, [esp+4]
    cli
    jmp 0x18:rm_chain
bits 16
rm_chain:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:rm_chain2
rm_chain2:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov sp, 0x7C00
    lidt [RM_IDT]
    sti
    jmp 0x0000:0x7C00

align 8
gdt:
    dq 0
    dq 0x00CF9A000000FFFF       ; 0x08 code32
    dq 0x00CF92000000FFFF       ; 0x10 data32
    dq 0x00009A000000FFFF       ; 0x18 code16
    dq 0x000092000000FFFF       ; 0x20 data16
gdt_end:
gdt_desc:
    dw gdt_end - gdt - 1
    dd gdt
