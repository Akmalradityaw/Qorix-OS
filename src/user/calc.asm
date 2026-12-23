bits 32
org 0x00400000

; shortcut: parser hanya bilangan unsigned tanpa tanda minus di argumen
; (angka negatif -> Usage) dan satu operator tanpa kurung / urutan prioritas;
; upgrade path: parser bertanda + evaluator ekspresi bertingkat

; Header QRX1 (16 byte)
header:
    dd 0x31585251               ; magic "QRX1"
    dd (entry - code_start)     ; entry_off
    dd (code_end - code_start)  ; code_size
    dd 0                        ; bss_size

code_start:
entry:
    ; Ambil argumen dari kernel: SYS_GETARGS (eax=12, ebx=buf, ecx=max)
    mov eax, 12
    mov ebx, arg_buf
    mov ecx, 64
    int 0x80
    test eax, eax
    jle .usage

    ; Parse operand 1 (esi = cursor)
    mov esi, arg_buf
    call skip_spaces
    call parse_uint
    mov [num1], eax

    ; Parse operator (+, -, *, /)
    call skip_spaces
    lodsb
    mov [op], al

    ; Parse operand 2
    call skip_spaces
    call parse_uint
    mov [num2], eax

    mov eax, [num1]
    mov ebx, [num2]
    mov cl, [op]

    cmp cl, '+'
    je .do_add
    cmp cl, '-'
    je .do_sub
    cmp cl, '*'
    je .do_mul
    cmp cl, '/'
    je .do_div
    jmp .usage

.do_add:
    add eax, ebx
    jmp .print_res
.do_sub:
    sub eax, ebx
    jmp .print_res
.do_mul:
    imul eax, ebx
    jmp .print_res
.do_div:
    test ebx, ebx
    jz .div_zero
    xor edx, edx
    div ebx
    jmp .print_res

.print_res:
    push eax
    mov eax, 1
    mov ebx, msg_res
    int 0x80
    pop eax
    call print_int
    mov eax, 1
    mov ebx, msg_nl
    int 0x80
    mov eax, 3                  ; SYS_EXIT(0)
    xor ebx, ebx
    int 0x80

.div_zero:
    mov eax, 1
    mov ebx, msg_div0
    int 0x80
    mov eax, 3
    mov ebx, 1
    int 0x80

.usage:
    mov eax, 1
    mov ebx, msg_usage
    int 0x80
    mov eax, 3
    mov ebx, 1
    int 0x80

skip_spaces:
.lp:
    cmp byte [esi], ' '
    jne .done
    inc esi
    jmp .lp
.done:
    ret

parse_uint:
    xor eax, eax
.lp:
    movzx edx, byte [esi]
    cmp dl, '0'
    jb .done
    cmp dl, '9'
    ja .done
    sub dl, '0'
    imul eax, 10
    add eax, edx
    inc esi
    jmp .lp
.done:
    ret

print_int:
    test eax, eax
    jns .pos
    push eax
    mov eax, 1
    mov ebx, msg_minus
    int 0x80
    pop eax
    neg eax
.pos:
    mov edi, num_buf + 11
    mov byte [edi], 0
    mov ecx, 10
.loop:
    dec edi
    xor edx, edx
    div ecx
    add dl, '0'
    mov [edi], dl
    test eax, eax
    jnz .loop
    mov eax, 1
    mov ebx, edi
    int 0x80
    ret

msg_res:    db "  Hasil: ", 0
msg_nl:     db 10, 0
msg_minus:  db "-", 0
msg_div0:   db "  Error: pembagian dengan nol.", 10, 0
msg_usage:  db "  Usage: exec calc.bin <angka1> <+|-|*|/> <angka2>", 10, 0

num1:       dd 0
num2:       dd 0
op:         db 0
num_buf:    times 12 db 0
arg_buf:    times 64 db 0
code_end:
