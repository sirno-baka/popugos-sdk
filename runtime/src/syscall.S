.section .text
.global felix_rt_syscall6
.type felix_rt_syscall6,@function
felix_rt_syscall6:
    push %ebp
    push %edi
    push %esi
    push %ebx
    mov 20(%esp), %eax
    mov 24(%esp), %ebx
    mov 28(%esp), %ecx
    mov 32(%esp), %edx
    mov 36(%esp), %esi
    mov 40(%esp), %edi
    mov 44(%esp), %ebp
    int $0x80
    pop %ebx
    pop %esi
    pop %edi
    pop %ebp
    ret
.size felix_rt_syscall6, .-felix_rt_syscall6

.global popug_signal_entry
.type popug_signal_entry,@function
popug_signal_entry:
    pushf
    pusha
    push 40(%esp)
    call popug_signal_dispatch
    add $4, %esp
    popa
    popf
    ret $4
.size popug_signal_entry, .-popug_signal_entry
.section .note.GNU-stack,"",@progbits
