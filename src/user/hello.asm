bits 32
org 0

start:
    call .get_eip
.get_eip:
    pop ebx
    add ebx, (msg - .get_eip)

    mov eax, 1              ; SYS_WRITE
    int 0x80

    mov eax, 3              ; SYS_EXIT
    xor ebx, ebx
    int 0x80

msg:
    db "  [DiskFS -> Ring 3] hello.bin berhasil dieksekusi!", 10, 0
