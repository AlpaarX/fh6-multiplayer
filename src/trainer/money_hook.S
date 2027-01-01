.intel_syntax noprefix
.text
.global money_start,money_end,money_resume,money_active,money_request,money_value
.global money_target,money_context,money_deadline,money_sequence,money_applied,money_ring
money_start:
    pushfq
    push rax
    push r8
    push r9
    push r10
    lock inc dword ptr [rip+money_active]
    # The getter pushed RDI and reserved 32 bytes. This is its caller's RDI.
    mov r9, [rsp+0x48]
    cmp rdi, [rip+money_target]
    jne capture
    cmp r9, [rip+money_context]
    jne capture
    cmp dword ptr [rip+money_request], 1
    jne capture
    rdtsc
    shl rdx, 32
    or rax, rdx
    cmp rax, [rip+money_deadline]
    ja expired
    mov eax, [rip+money_value]
    # This point is inside the native field's decrypt/reencrypt lock.
    mov [rdi], eax
    mov [rip+money_applied], eax
    mov dword ptr [rip+money_request], 2
    jmp capture
expired:
    mov dword ptr [rip+money_request], 3
capture:
    mov r8, 1
    lock xadd [rip+money_sequence], r8
    mov rax, r8
    inc rax
    and r8, 255
    shl r8, 5
    lea r10, [rip+money_ring]
    add r10, r8
    mov qword ptr [r10], 0
    mov [r10+8], rdi
    mov [r10+16], r9
    mov r8d, [rdi]
    mov [r10+24], r8d
    mov [r10], rax
    lock dec dword ptr [rip+money_active]
    pop r10
    pop r9
    pop r8
    pop rax
    popfq
    mov rcx, [rdi+8]
    xor edx, edx
    jmp qword ptr [rip+money_resume]
.section .control,"aw"
.balign 4096
money_resume: .quad 0
.zero 28
money_active: .long 0
.zero 4
money_request: .long 0
money_value: .long 0
.zero 4
money_target: .quad 0
money_context: .quad 0
money_deadline: .quad 0
money_sequence: .quad 0
money_applied: .long 0
.zero 4004
money_ring: .zero 8192
money_end:
