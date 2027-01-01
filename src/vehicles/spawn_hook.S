.intel_syntax noprefix
.text
.global spawn_hook_start, spawn_hook_end, spawn_resume, spawn_active
.global spawn_context
.extern spawn_tick
spawn_hook_start:
    pushfq
    push rax
    push rcx
    push rdx
    push r8
    push r9
    push r10
    push r11
    # Function entry RSP is 8 mod 16. Eight pushes preserve that remainder.
    sub rsp, 0x98
    movdqu [rsp+0x20], xmm0
    movdqu [rsp+0x30], xmm1
    movdqu [rsp+0x40], xmm2
    movdqu [rsp+0x50], xmm3
    movdqu [rsp+0x60], xmm4
    movdqu [rsp+0x70], xmm5
    lock inc dword ptr [rip+spawn_active]
    mov rdx, rcx
    lea rcx, [rip+spawn_context]
    call spawn_tick
    lock dec dword ptr [rip+spawn_active]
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
    pop rax
    popfq
    mov [rsp+0x18], rbx
    jmp qword ptr [rip+spawn_resume]

# This is linked after the C code by the linker script. Shared suspend/guard
# helpers expect active at the same offset as the movement hook (4132).
.section .spawn_control,"aw"
.balign 4096
spawn_resume: .quad 0
.zero 28
spawn_active: .long 0
.zero 216
spawn_context: .zero 1280
spawn_hook_end:
