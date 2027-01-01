.intel_syntax noprefix
.text
.global fixture_invoke, fixture_return
# Windows ABI: RCX points to a fixture context. Preserve its nonvolatile regs.
fixture_invoke:
    push rsi
    push rdi
    # Hook is a mid-function jump target with RSP mod 16 == 0. The indirect
    # call below must create that exact alignment, unlike a normal ABI call.
    sub rsp, 0x20
    mov rsi, rcx
    mov rdi, [rsi]
    movdqu xmm0, [rsi+0x20]
    movdqu xmm1, [rsi+0x30]
    movdqu xmm2, [rsi+0x40]
    movdqu xmm3, [rsi+0x50]
    movdqu xmm4, [rsi+0x60]
    movdqu xmm5, [rsi+0x70]
    xor eax, eax
    stc
    mov rax, 0x11
    mov rcx, 0x22
    mov rdx, 0x33
    mov r8, 0x44
    mov r9, 0x55
    mov r10, 0x66
    mov r11, 0x77
    pushfq
    pop qword ptr [rsi+0x10]
    mov [rsi+0x18], rsp
    call qword ptr [rsi+8]
    mov [rsi+0x80], rax
    mov [rsi+0x88], rcx
    mov [rsi+0x90], rdx
    mov [rsi+0x98], r8
    mov [rsi+0xa0], r9
    mov [rsi+0xa8], r10
    mov [rsi+0xb0], r11
    pushfq
    pop qword ptr [rsi+0xb8]
    mov [rsi+0xc0], rsp
    movdqu [rsi+0xd0], xmm0
    movdqu [rsi+0xe0], xmm1
    movdqu [rsi+0xf0], xmm2
    movdqu [rsi+0x100], xmm3
    movdqu [rsi+0x110], xmm4
    movdqu [rsi+0x120], xmm5
    add rsp, 0x20
    pop rdi
    pop rsi
    ret
fixture_return:
    ret
