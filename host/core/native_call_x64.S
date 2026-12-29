#if defined(__APPLE__)
#define SYM(x) _##x
#else
#define SYM(x) x
#endif

    .intel_syntax noprefix
    .text

    .globl SYM(vp_native_call_raw)
    .p2align 4
SYM(vp_native_call_raw):
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp, -16

    mov rbx, rdi
    mov r12, rsi
    mov r13, rdx
    mov r14, rcx
    mov r15, r8

    mov rdi, r13
    call r14

    mov rdi, r12
    call rbx
    mov rbx, rax

    mov rdi, r13
    call r15

    mov rax, rbx
    lea rsp, [rbp-40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

    .globl SYM(vp_invoke_aligned)
    .p2align 4
SYM(vp_invoke_aligned):
    push rbp
    mov rbp, rsp
    and rsp, -16
    mov rax, rdi
    mov rdi, rsi
    call rax
    mov rsp, rbp
    pop rbp
    ret

#if !defined(__APPLE__)
    .section .note.GNU-stack,"",@progbits
#endif
