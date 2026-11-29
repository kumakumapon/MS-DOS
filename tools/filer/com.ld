OUTPUT_FORMAT(elf32-i386)
ENTRY(_start)
SECTIONS {
 . = 0x100;
 .text : { *(.start) *(.text*) }
 .rodata : { *(.rodata*) }
 .data : { *(.data*) }
 __bss_start = .;
 .bss : { *(.bss*) *(COMMON) }
 __bss_end = .;
 ASSERT(__bss_end < __com_memory_end - 0x3000, "COM must leave at least 12 KiB of stack")
 /DISCARD/ : { *(.eh_frame) *(.comment) *(.note*) }
}
