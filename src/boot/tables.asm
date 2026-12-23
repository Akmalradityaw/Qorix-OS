bits 32
section .text

global gdt_flush
gdt_flush:
    mov eax, [esp + 4]
    lgdt [eax]
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    jmp 0x08:.flush
.flush:
    ret

global idt_flush
idt_flush:
    mov eax, [esp + 4]
    lidt [eax]
    ret

global tss_flush
tss_flush:
    mov ax, 0x28          ; TSS selector di GDT entry 5
    ltr ax
    ret

extern timer_irq_handler
extern keyboard_handler
extern syscall_handler
extern kernel_return_esp

global isr_default_stub
isr_default_stub:
    cli
    hlt
    iret

global irq0_stub
irq0_stub:
    pusha
    push ds
    push es
    push fs
    push gs

    mov ax, 0x10            ; Kernel data selector
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    push esp                ; arg1: ESP task saat ini (menunjuk slot gs)
    call timer_irq_handler  ; return: ESP task berikutnya di EAX
    mov esp, eax            ; pindah stack

    pop gs
    pop fs
    pop es
    pop ds
    popa
    iret

global irq1_stub
irq1_stub:
    pusha
    call keyboard_handler
    popa
    iret

extern serial_irq_handler
global irq4_stub

irq4_stub:
    pusha
    call serial_irq_handler
    popa
    iret

global isr_syscall_stub
isr_syscall_stub:
    push ds
    push es
    push fs
    push gs
    pusha

    push edx              ; arg4: a3
    push ecx              ; arg3: a2
    push ebx              ; arg2: a1
    push eax              ; arg1: syscall number

    mov ax, 0x10          ; pindah ke kernel data segment
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    call syscall_handler
    add esp, 16

    mov [esp + 28], eax   ; simpan return value ke slot eax di pusha

    popa
    pop gs
    pop fs
    pop es
    pop ds
    iret

global enter_usermode
enter_usermode:
    mov eax, [esp + 4]    ; entry point fungsi user
    mov ecx, [esp + 8]    ; user stack top

    push ebp
    push ebx
    push esi
    push edi
    mov [kernel_return_esp], esp

    mov bx, 0x23          ; user data selector (0x20 | RPL 3)
    mov ds, bx
    mov es, bx
    mov fs, bx
    mov gs, bx

    push 0x23             ; SS
    push ecx              ; ESP
    pushfd                ; EFLAGS
    pop edx
    or edx, 0x200         ; aktifkan interrupt (IF)
    push edx
    push 0x1B             ; CS (user code: 0x18 | RPL 3)
    push eax              ; EIP
    iret

global usermode_return
usermode_return:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov esp, [kernel_return_esp]
    pop edi
    pop esi
    pop ebx
    pop ebp
    sti
    ret

extern page_fault_handler
global isr_pf_stub

isr_pf_stub:
    ; Error code sudah ada di [esp] (di-push otomatis oleh CPU)
    pusha
    push dword [esp + 32]   ; Teruskan error code sebagai argumen
    call page_fault_handler
    add esp, 4
    popa
    add esp, 4              ; Buang error code sebelum iret
    iret

extern exception_handler

%macro ISR_NOERRCODE 1
global isr%1
isr%1:
    push dword 0            ; Dummy error code agar layout stack seragam
    push dword %1           ; Nomor vektor exception
    jmp isr_common_stub
%endmacro

%macro ISR_ERRCODE 1
global isr%1
isr%1:
    push dword %1           ; Error code sudah di-push oleh CPU
    jmp isr_common_stub
%endmacro

isr_common_stub:
    pusha
    push dword [esp + 44]   ; cs
    push dword [esp + 40]   ; err_code (offset +4 setelah push cs)
    push dword [esp + 40]   ; vector   (offset +8 setelah push cs & err_code)
    call exception_handler
    add esp, 12
    popa
    add esp, 8              ; Buang vector dan error code
    iret

ISR_NOERRCODE 0
ISR_NOERRCODE 1
ISR_NOERRCODE 2
ISR_NOERRCODE 3
ISR_NOERRCODE 4
ISR_NOERRCODE 5
ISR_NOERRCODE 6
ISR_NOERRCODE 7
ISR_ERRCODE   8
ISR_NOERRCODE 9
ISR_ERRCODE   10
ISR_ERRCODE   11
ISR_ERRCODE   12
ISR_ERRCODE   13
; Vector 14 tetap memakai isr_pf_stub yang sudah ada
ISR_NOERRCODE 15
ISR_NOERRCODE 16
ISR_ERRCODE   17
ISR_NOERRCODE 18
ISR_NOERRCODE 19
ISR_NOERRCODE 20
ISR_NOERRCODE 21
ISR_NOERRCODE 22
ISR_NOERRCODE 23
ISR_NOERRCODE 24
ISR_NOERRCODE 25
ISR_NOERRCODE 26
ISR_NOERRCODE 27
ISR_NOERRCODE 28
ISR_NOERRCODE 29
ISR_NOERRCODE 30
ISR_NOERRCODE 31
