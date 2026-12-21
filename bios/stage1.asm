; OpenVilklen stage1 - lives in the first 440 bytes of the MBR (partition table untouched).
; Loads stage2 with INT 13h extensions (LBA) to 0000:8000 and jumps to it with DL = boot drive.
bits 16
org 0x7C00
%ifndef STAGE2_SECTORS
%define STAGE2_SECTORS 1
%endif

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    mov [drive], dl
    mov ah, 0x41                ; EDD installation check
    mov bx, 0x55AA
    int 0x13
    jc .err
    cmp bx, 0xAA55
    jne .err
    mov si, dap
    mov dl, [drive]
    mov ah, 0x42                ; extended read
    int 0x13
    jc .err
    mov dl, [drive]
    jmp 0x0000:0x8000
.err:
    mov si, msg
.p: lodsb
    test al, al
    jz .h
    mov ah, 0x0E
    mov bx, 7
    int 0x10
    jmp .p
.h: cli
    hlt
    jmp .h

msg db 'OpenVilklen: cannot load stage2', 0

times 0x1A0-($-$$) db 0
dap:    db 0x10, 0
        dw STAGE2_SECTORS
        dw 0x8000, 0x0000
        dd 1, 0                 ; stage2 LBA at file offset 0x1A8 (patched by the installer)
drive:  db 0
times 440-($-$$) db 0
