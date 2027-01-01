/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Position-independent ShellUI read filter. Data starts at +0x100. */
#include "filter-state.h"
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
    cmp $STFU_FD_LIMIT, %edi
    jae 1f
    lea quiet_fds(%rip), %r11
    bt %edi, (%r11)
    jnc 1f
    cmpl $0, quiet_hide(%rip)
    je 1f
    jmp .Lagain
1:  ret
.org quiet_stub+STFU_STATE_OFFSET, 0
quiet_hide: .long 0
quiet_count: .long 0
quiet_raw: .quad 0
    .ascii "stfufds2"
    .byte 0
.org quiet_stub+STFU_BITMAP_OFFSET, 0
quiet_fds: .zero STFU_FD_LIMIT/8
quiet_stub_end:
.section .note.GNU-stack,"",@progbits
