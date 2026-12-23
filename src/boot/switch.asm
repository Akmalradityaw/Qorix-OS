bits 32
section .text

global switch_to_task
switch_to_task:
    push ebp
    push ebx
    push esi
    push edi

    mov eax, [esp + 20]   ; arg1: pointer old_esp (4 reg + return addr = 20)
    mov edx, [esp + 24]   ; arg2: nilai new_esp
    mov [eax], esp        ; simpan ESP task lama
    mov esp, edx          ; pindah ke stack task baru

    pop edi
    pop esi
    pop ebx
    pop ebp
    ret
