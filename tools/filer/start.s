.code16gcc
.ifndef COM_MEMORY_PARAGRAPHS
.set COM_MEMORY_PARAGRAPHS, 0x1000
.endif
.global __com_memory_end
.set __com_memory_end, COM_MEMORY_PARAGRAPHS * 16
.section .start,"ax"
.global _start
_start:
    cld
    cli
    mov %cs,%ax
    mov %ax,%ds
    mov %ax,%es
    mov %ax,%ss
    movzwl %sp,%esp
    sti
    mov 2,%bx
    sub %ax,%bx
    cmp $COM_MEMORY_PARAGRAPHS,%bx
    jb failed
    mov $(__com_memory_end - 16),%esp
    # A COM receives the largest free block; release memory for child EXECs.
    mov $0x4a00,%ax
    mov $COM_MEMORY_PARAGRAPHS,%bx
    int $0x21
    jc failed
    mov $__bss_start,%edi
    mov $__bss_end,%ecx
    sub %edi,%ecx
    xor %eax,%eax
    rep stosb
    call main
    mov $0x4c,%ah
    int $0x21
failed:
    mov $0x4c08,%ax
    int $0x21
.section .note.GNU-stack,"",@progbits
