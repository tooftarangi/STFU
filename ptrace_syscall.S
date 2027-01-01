/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Use the SDK's libkernel syscall site and preserve the kernel error flag. */
.text
.global stfu_ptrace_syscall
.hidden stfu_ptrace_syscall
.type stfu_ptrace_syscall,@function
stfu_ptrace_syscall:
    mov %rcx, %r8
    mov %rdx, %rcx
    mov %rsi, %rdx
    mov %rdi, %rsi
    mov $26, %edi
    sub $8, %rsp
    call __crt_syscall
    lea 8(%rsp), %rsp
    jnc 1f
    neg %rax
1:  ret
.size stfu_ptrace_syscall,.-stfu_ptrace_syscall
.section .note.GNU-stack,"",@progbits
