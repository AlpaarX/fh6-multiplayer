.intel_syntax noprefix
.text
.global money_fixture_call,money_fixture_resume
money_fixture_call:
    push rdi
    sub rsp,32
    mov rdi,rdx
    call getter
    add rsp,32
    pop rdi
    ret
getter:
    mov [rsp+8],rbx
    push rdi
    sub rsp,32
    mov rdi,rcx
    jmp r8
money_fixture_resume:
    mov eax,[rdi]
    mov rbx,[rsp+48]
    add rsp,32
    pop rdi
    ret
