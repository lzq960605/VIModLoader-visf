    .intel_syntax noprefix

    .set HEAD_DBG_ENTER, 56
    .set HEAD_DBG_BODY, 72

    .data
    .hidden g_tramp
    .globl g_tramp
    .p2align 3
g_tramp:
    .quad 0

    .text
    .hidden vp_hook_stub
    .globl vp_hook_stub
    .type vp_hook_stub,@function
vp_hook_stub:
    push rbp
    mov rbp, rsp
    and rsp, -16
    mov rsi, qword ptr [rip + g_tramp]
    call vp_blob_tick
    mov rsp, rbp
    pop rbp
    ret
    .size vp_hook_stub, .-vp_hook_stub

    .hidden vp_asm_stub
    .globl vp_asm_stub
    .type vp_asm_stub,@function
vp_asm_stub:
    push rbp
    mov rbp, rsp
    and rsp, -16
    lock inc qword ptr [rip + g_head + HEAD_DBG_ENTER]
    call qword ptr [rip + g_tramp]
    lock inc qword ptr [rip + g_head + HEAD_DBG_BODY]
    mov rsp, rbp
    pop rbp
    ret
    .size vp_asm_stub, .-vp_asm_stub

    .data
    .hidden g_frame_tramp
    .globl g_frame_tramp
    .p2align 3
g_frame_tramp:
    .quad 0
    .text
    .hidden vp_frame_stub
    .globl vp_frame_stub
    .type vp_frame_stub,@function
vp_frame_stub:
    push rbp
    mov rbp, rsp
    and rsp, -16
    call qword ptr [rip + g_frame_tramp]
    push rax
    push rdx
    call vp_blob_frame
    pop rdx
    pop rax
    mov rsp, rbp
    pop rbp
    ret
    .size vp_frame_stub, .-vp_frame_stub

    .set HEAD_TURN_REAL, 432
    .bss
    .hidden vp_turn_due
    .globl vp_turn_due
vp_turn_due:
    .byte 0
    .text
    .hidden vp_turn_stub
    .globl vp_turn_stub
    .type vp_turn_stub,@function
vp_turn_stub:
    cmp byte ptr [rip + vp_turn_due], 0
    je 1f
    push rbp
    mov rbp, rsp
    push rdi
    push rsi
    push rdx
    push rcx
    push r8
    push r9
    and rsp, -16
    call vp_blob_turn
    lea rsp, [rbp - 48]
    pop r9
    pop r8
    pop rcx
    pop rdx
    pop rsi
    pop rdi
    pop rbp
1:
    jmp qword ptr [rip + g_head + HEAD_TURN_REAL]
    .size vp_turn_stub, .-vp_turn_stub

    .hidden vp_logo_stub
    .globl vp_logo_stub
    .type vp_logo_stub,@function
vp_logo_stub:
    mov rdx, r15
    mov rcx, qword ptr [rsp]
    jmp vp_blob_measure
    .size vp_logo_stub, .-vp_logo_stub

    .set WATCH_SIZE, 32
    .set WATCH_ORIGINAL, 24
    .macro WATCH_STUB n
    .hidden vp_watch_stub_\n
    .globl vp_watch_stub_\n
    .type vp_watch_stub_\n,@function
vp_watch_stub_\n:
    mov r11d, \n
    jmp vp_watch_common
    .size vp_watch_stub_\n, .-vp_watch_stub_\n
    .endm
    WATCH_STUB 0
    WATCH_STUB 1
    WATCH_STUB 2
    WATCH_STUB 3
    WATCH_STUB 4
    WATCH_STUB 5
    WATCH_STUB 6
    WATCH_STUB 7
    WATCH_STUB 8
    WATCH_STUB 9
    WATCH_STUB 10
    WATCH_STUB 11
    WATCH_STUB 12
    WATCH_STUB 13
    WATCH_STUB 14
    WATCH_STUB 15

    .type vp_watch_common,@function
vp_watch_common:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    and rsp, -16
    mov rbx, rdi
    mov r12d, r11d
    imul r11d, r11d, WATCH_SIZE
    add r11, qword ptr [rip + g_watches]
    call qword ptr [r11 + WATCH_ORIGINAL]
    push rax
    push rax
    mov edi, r12d
    mov rsi, rbx
    call vp_blob_watch
    pop rax
    pop rax
    mov rbx, qword ptr [rbp - 8]
    mov r12, qword ptr [rbp - 16]
    mov rsp, rbp
    pop rbp
    ret
    .size vp_watch_common, .-vp_watch_common
    .data
    .hidden g_watches
    .globl g_watches
    .p2align 3
g_watches:
    .quad 0
    .text

    .section .note.GNU-stack,"",@progbits
