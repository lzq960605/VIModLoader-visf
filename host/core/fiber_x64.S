#if defined(__APPLE__)
#define SYM(x) _##x
#else
#define SYM(x) x
#endif

    .intel_syntax noprefix
    .text
    .globl SYM(vp_fiber_switch)
    .p2align 4
SYM(vp_fiber_switch):
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15
    mov [rdi], rsp
    mov rsp, rsi
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

#if !defined(__APPLE__)
    .section .note.GNU-stack,"",@progbits
#endif
