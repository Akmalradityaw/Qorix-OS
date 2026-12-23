bits 32
org 0

start:
    call .base
.base:
    pop esi
    sub esi, .base

    lea ebx, [esi + msg]
    mov eax, 1              ; SYS_WRITE
    int 0x80

    ; Sengaja melanggar isolasi: menulis langsung ke VGA buffer (Ring 0 only)
    mov eax, 0x000B8000
    mov byte [eax], 'X'

    ; Tidak akan pernah tercapai jika isolasi MMU bekerja
    mov eax, 3              ; SYS_EXIT
    xor ebx, ebx
    int 0x80

msg:
    db "  [fault.bin] Mencoba menulis ke VGA 0xB8000 dari Ring 3...", 10, 0
