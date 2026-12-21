.text
.global _start
_start:
    andl $-16, %esp
    call main
    movl %eax, %ebx
    movl $252, %eax
    int $0x80
1:  jmp 1b
.section .note.GNU-stack,"",@progbits
