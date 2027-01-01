/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Position-independent ShellUI read filter. Data starts at +0x100. */
.text
.balign 16
.global quiet_stub, quiet_stub_end
.hidden quiet_stub, quiet_stub_end
quiet_stub:
.Lagain:
    push %rdi
    push %rsi
    push %rdx
    call *quiet_raw(%rip)
    pop %rdx
    pop %rsi
    pop %rdi
    cmp $0xc30, %rax
    jl 1f
    cmp $0x10000, %rdx
    jne 1f
    cmp quiet_fd(%rip), %edi
    jne 1f
    cmpl $0, quiet_hide(%rip)
    je 1f
    jmp .Lagain
1:  ret
.org quiet_stub+0x100, 0
quiet_hide: .long 0
quiet_fd: .long -1
quiet_raw: .quad 0
    .ascii "ps5quiet"
    .byte 0
quiet_stub_end:
.section .note.GNU-stack,"",@progbits
