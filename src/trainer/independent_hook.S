.intel_syntax noprefix
.text
.global trainer_independent_start
.extern trainer_independent_tick
trainer_independent_start:
    pushfq
    push rax
    push rcx
    push rdx
    push r8
    push r9
    push r10
    push r11
    sub rsp, 0x98
    movdqu [rsp+0x20], xmm0
    movdqu [rsp+0x30], xmm1
    movdqu [rsp+0x40], xmm2
    movdqu [rsp+0x50], xmm3
    movdqu [rsp+0x60], xmm4
    movdqu [rsp+0x70], xmm5
    lock inc dword ptr [rip+trainer_independent_active]
    call qword ptr [rip+trainer_independent_resume]
    mov [rsp+0x80], rax
    lea rcx, [rip+trainer_independent_control]
    call trainer_independent_tick
    mov rax, [rsp+0x80]
    lock dec dword ptr [rip+trainer_independent_active]
    movdqu xmm0, [rsp+0x20]
    movdqu xmm1, [rsp+0x30]
    movdqu xmm2, [rsp+0x40]
    movdqu xmm3, [rsp+0x50]
    movdqu xmm4, [rsp+0x60]
    movdqu xmm5, [rsp+0x70]
    add rsp, 0x98
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdx
    pop rcx
    add rsp, 8
    popfq
    ret
.section .trainer_control,"aw"
.global trainer_independent_resume,trainer_independent_active,trainer_independent_control
trainer_independent_resume: .quad 0
trainer_independent_active: .long 0
.long 0
trainer_independent_control:
