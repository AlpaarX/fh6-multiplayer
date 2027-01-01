.intel_syntax noprefix
.text
.global move_hook_start, move_hook_end, move_control
.global move_resume, move_setter, move_interface_vtable
.global move_receiver, move_state, move_active, move_hits
.global move_delta, move_before, move_after
.global air_enabled, air_lock, air_deadline, air_expired
.global air_mode
.global air_target, air_basis, air_zero, air_linear_setter
.global air_angular_setter, air_orientation_setter, air_frames
.global air_command_basis
move_hook_start:
    pushfq
    push rax
    push rcx
    push rdx
    push r8
    push r9
    push r10
    push r11
    sub rsp, 0x90
    movdqu [rsp+0x20], xmm0
    movdqu [rsp+0x30], xmm1
    movdqu [rsp+0x40], xmm2
    movdqu [rsp+0x50], xmm3
    movdqu [rsp+0x60], xmm4
    movdqu [rsp+0x70], xmm5
    lock inc dword ptr [rip+move_active]
    cmp rdi, [rip+move_receiver]
    jne hook_done
    mov rax, [rip+move_interface_vtable]
    cmp [rdi+0x570], rax
    jne hook_done
    lock inc qword ptr [rip+move_hits]
    cmp dword ptr [rip+air_mode], 1
    jne single_move
    cmp dword ptr [rip+air_enabled], 1
    je air_update
    jmp hook_done
single_move:
    mov eax, 1
    mov ecx, 2
    lock cmpxchg dword ptr [rip+move_state], ecx
    jne hook_done
    movdqu xmm0, [rdi+0x40]
    movdqu [rip+move_before], xmm0
    mov r10d, [rdi+0x4c]
    addps xmm0, [rip+move_delta]
    movdqu [rsp+0x80], xmm0
    mov [rsp+0x8c], r10d
    lea rcx, [rdi+0x570]
    lea rdx, [rsp+0x80]
    call qword ptr [rip+move_setter]
    movdqu xmm0, [rdi+0x40]
    movdqu [rip+move_after], xmm0
    mov dword ptr [rip+move_state], 3
    jmp hook_done
air_update:
    xor eax, eax
    mov ecx, 1
    lock cmpxchg dword ptr [rip+air_lock], ecx
    jne hook_done
    # Invariant TSC lease is refreshed by the host. A dead host cannot leave
    # the car hovering indefinitely. RAX/RDX are saved by the common prologue.
    rdtsc
    shl rdx, 32
    or rax, rdx
    cmp rax, [rip+air_deadline]
    jae air_lease_expired
    mov eax, 1
    mov ecx, 2
    lock cmpxchg dword ptr [rip+move_state], ecx
    jne air_apply_hold
    movdqu xmm0, [rip+move_delta]
    movdqu [rip+air_target], xmm0
    # Position and orientation are published under the same command handshake.
    movdqu xmm0, [rip+air_command_basis]
    movdqu [rip+air_basis], xmm0
    movdqu xmm0, [rip+air_command_basis+16]
    movdqu [rip+air_basis+16], xmm0
    movdqu xmm0, [rip+air_command_basis+32]
    movdqu [rip+air_basis+32], xmm0
air_apply_hold:
    movdqu xmm0, [rdi+0x40]
    movdqu [rip+move_before], xmm0
    movdqu xmm0, [rip+air_target]
    movdqu [rsp+0x80], xmm0
    mov eax, [rdi+0x4c]
    mov [rsp+0x8c], eax
    lea rcx, [rdi+0x570]
    lea rdx, [rip+air_zero]
    call qword ptr [rip+air_linear_setter]
    lea rcx, [rdi+0x570]
    lea rdx, [rip+air_zero]
    call qword ptr [rip+air_angular_setter]
    lea rcx, [rdi+0x570]
    lea rdx, [rip+air_basis]
    call qword ptr [rip+air_orientation_setter]
    lea rcx, [rdi+0x570]
    lea rdx, [rsp+0x80]
    call qword ptr [rip+move_setter]
    movdqu xmm0, [rdi+0x40]
    movdqu [rip+move_after], xmm0
    lock inc qword ptr [rip+air_frames]
    # Pending producers wait until all native setters have returned.
    cmp dword ptr [rip+move_state], 2
    jne air_unlock
    mov dword ptr [rip+move_state], 3
    jmp air_unlock
air_lease_expired:
    mov dword ptr [rip+air_enabled], 0
    mov dword ptr [rip+air_expired], 1
    mov dword ptr [rip+move_state], 0
air_unlock:
    mov dword ptr [rip+air_lock], 0
hook_done:
    lock dec dword ptr [rip+move_active]
    movdqu xmm0, [rsp+0x20]
    movdqu xmm1, [rsp+0x30]
    movdqu xmm2, [rsp+0x40]
    movdqu xmm3, [rsp+0x50]
    movdqu xmm4, [rsp+0x60]
    movdqu xmm5, [rsp+0x70]
    add rsp, 0x90
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdx
    pop rcx
    pop rax
    popfq
    # Replay the complete five-byte instruction displaced by the jump.
    movss xmm1, [rdi+0x24]
    jmp qword ptr [rip+move_resume]
    .balign 4096, 0x90
move_control:
move_resume: .quad 0
move_setter: .quad 0
move_interface_vtable: .quad 0
move_receiver: .quad 0
# state: 0 idle/cancelled, 1 pending, 2 executing, 3 complete.
move_state: .long 0
move_active: .long 0
move_hits: .quad 0
move_delta: .float 0, 0, 0, 0
move_before: .float 0, 0, 0, 0
move_after: .float 0, 0, 0, 0
air_enabled: .long 0
air_lock: .long 0
air_deadline: .quad 0
air_expired: .long 0
air_mode: .long 0
    .balign 16, 0
air_target: .float 0, 0, 0, 0
air_basis: .float 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
air_zero: .float 0, 0, 0, 0
air_linear_setter: .quad 0
air_angular_setter: .quad 0
air_orientation_setter: .quad 0
air_frames: .quad 0
    .balign 16, 0
air_command_basis: .float 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
move_hook_end:
