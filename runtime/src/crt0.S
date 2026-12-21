.section .text
.global _start
.type _start,@function
_start:
    mov (%esp), %eax
    lea 4(%esp), %ecx
    lea 4(%ecx,%eax,4), %edx
    and $-16, %esp
    sub $4, %esp
    push %edx
    push %ecx
    push %eax
    call felix_rt_c_start
    ud2
.global _init
_init: ret
.global _fini
_fini: ret
.section .note.GNU-stack,"",@progbits
