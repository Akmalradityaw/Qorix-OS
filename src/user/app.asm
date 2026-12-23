bits 32
org 0

start:
    call .base
.base:
    pop esi
    sub esi, .base          ; ESI = alamat load aktual (position-independent)

    ; Cetak header
    lea ebx, [esi + msg_title]
    mov eax, 1              ; SYS_WRITE
    int 0x80

    ; Baca readme.txt via SYS_READ
    lea ebx, [esi + file_name]
    lea ecx, [esi + file_buf]
    mov edx, 127
    mov eax, 6              ; SYS_READ
    int 0x80

    cmp eax, 0
    jl .skip_file

    lea ebx, [esi + msg_file]
    mov eax, 1
    int 0x80

    lea ebx, [esi + file_buf]
    mov eax, 1
    int 0x80

    mov ebx, 10             ; '\n'
    mov eax, 7              ; SYS_PUTCHAR
    int 0x80

.skip_file:
    ; Prompt input nama
    lea ebx, [esi + msg_prompt]
    mov eax, 1
    int 0x80

    lea edi, [esi + name_buf]
    xor ecx, ecx            ; panjang input

.read_loop:
    mov eax, 4              ; SYS_GETCHAR
    int 0x80

    cmp al, 10              ; Enter
    je .done_input

    cmp al, 8               ; Backspace
    je .handle_bs

    cmp ecx, 30
    jge .read_loop

    mov [edi + ecx], al
    inc ecx

    movzx ebx, al
    mov eax, 7              ; SYS_PUTCHAR
    int 0x80
    jmp .read_loop

.handle_bs:
    cmp ecx, 0
    je .read_loop
    dec ecx
    mov ebx, 8
    mov eax, 7
    int 0x80
    jmp .read_loop

.done_input:
    mov byte [edi + ecx], 0

    mov ebx, 10
    mov eax, 7
    int 0x80

    lea ebx, [esi + msg_hi]
    mov eax, 1
    int 0x80

    lea ebx, [esi + name_buf]
    mov eax, 1
    int 0x80

    lea ebx, [esi + msg_bye]
    mov eax, 1
    int 0x80

    mov eax, 4              ; Tunggu tombol sebelum keluar
    int 0x80

    mov eax, 3              ; SYS_EXIT
    xor ebx, ebx
    int 0x80

msg_title:  db "  [Qorix Ring 3 App v2.0]", 10, 0
msg_file:   db "  readme.txt: ", 0
msg_prompt: db "  Masukkan nama: ", 0
msg_hi:     db "  Halo, ", 0
msg_bye:    db "! Tekan sembarang tombol untuk keluar...", 10, 0
file_name:  db "readme.txt", 0
name_buf:   times 32 db 0
file_buf:   times 128 db 0
