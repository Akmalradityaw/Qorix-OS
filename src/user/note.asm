bits 32
org 0

start:
    call .base
.base:
    pop esi
    sub esi, .base

    ; Header
    lea ebx, [esi + msg_title]
    mov eax, 1              ; SYS_WRITE
    int 0x80

    ; Input nama file
    lea ebx, [esi + msg_name]
    mov eax, 1
    int 0x80

    lea edi, [esi + name_buf]
    mov edx, 30
    call .read_line

    ; Input isi file
    lea ebx, [esi + msg_body]
    mov eax, 1
    int 0x80

    lea edi, [esi + body_buf]
    mov edx, 250
    call .read_line
    mov ebp, ecx            ; Simpan panjang isi file

    ; Simpan ke DiskFS via SYS_WRITE_FILE
    lea ebx, [esi + name_buf]
    lea ecx, [esi + body_buf]
    mov edx, ebp
    mov eax, 8              ; SYS_WRITE_FILE
    int 0x80

    cmp eax, 0
    jl .save_fail

    lea ebx, [esi + msg_ok]
    mov eax, 1
    int 0x80
    jmp .show_list

.save_fail:
    lea ebx, [esi + msg_fail]
    mov eax, 1
    int 0x80

.show_list:
    lea ebx, [esi + msg_list]
    mov eax, 1
    int 0x80

    mov eax, 10             ; SYS_LIST_FILES
    int 0x80

    lea ebx, [esi + msg_exit]
    mov eax, 1
    int 0x80

    mov eax, 4              ; Tunggu tombol sebelum keluar
    int 0x80

    mov eax, 3              ; SYS_EXIT
    xor ebx, ebx
    int 0x80

; Subrutin baca baris: EDI = buffer, EDX = max panjang, output ECX = panjang
.read_line:
    xor ecx, ecx
.rl_loop:
    mov eax, 4              ; SYS_GETCHAR
    int 0x80

    cmp al, 10              ; Enter
    je .rl_done
    cmp al, 8               ; Backspace
    je .rl_bs

    cmp ecx, edx
    jge .rl_loop

    mov [edi + ecx], al
    inc ecx

    movzx ebx, al
    mov eax, 7              ; SYS_PUTCHAR
    int 0x80
    jmp .rl_loop

.rl_bs:
    cmp ecx, 0
    je .rl_loop
    dec ecx
    mov ebx, 8
    mov eax, 7
    int 0x80
    jmp .rl_loop

.rl_done:
    mov byte [edi + ecx], 0
    mov ebx, 10             ; '\n'
    mov eax, 7
    int 0x80
    ret

msg_title: db "  [Qorix Note - Ring 3 File Writer]", 10, 0
msg_name:  db "  Nama file : ", 0
msg_body:  db "  Isi pesan : ", 0
msg_ok:    db "  Berhasil disimpan ke DiskFS!", 10, 0
msg_fail:  db "  Gagal menyimpan file.", 10, 0
msg_list:  db "  Daftar file saat ini:", 10, 0
msg_exit:  db "  Tekan sembarang tombol untuk kembali...", 10, 0

name_buf:  times 32 db 0
body_buf:  times 256 db 0
