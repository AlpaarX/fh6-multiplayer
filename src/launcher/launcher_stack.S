.intel_syntax noprefix
.text
.global ___chkstk_ms
___chkstk_ms:
    push rcx
    push rax
    lea rcx, [rsp+24]
    cmp rax, 4096
    jb .last
.probe:
    sub rcx, 4096
    test byte ptr [rcx], al
    sub rax, 4096
    cmp rax, 4096
    jae .probe
.last:
    sub rcx, rax
    test byte ptr [rcx], al
    pop rax
    pop rcx
    ret
