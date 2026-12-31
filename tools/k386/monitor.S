.intel_syntax noprefix
.code16gcc
.section .text
.global _start,pm_run
_start:
    cld
    cli
    mov ax,cs
    mov ds,ax
    mov ss,ax
    mov esp,0xeff0
    sti
    /* MZ entry ES is the PSP. The allocation includes PSP + monitor segment. */
    mov bx,0x1110
    mov ah,0x4a
    int 0x21
    jc unavailable
    mov ax,ds
    mov es,ax
    xor eax,eax
    mov edi,OFFSET __bss_start
    mov ecx,OFFSET __bss_end
    sub ecx,edi
    rep stosb
    smsw ax
    test al,1
    jnz unavailable
    in al,2
    test al,1
    jz unavailable
    mov ax,0xd386
    xor bx,bx
    int 0x2f
    cmp ax,0x386d
    je already
    call monitor_init
    test eax,eax
    jz unavailable
    mov ax,0x352f
    int 0x21
    mov WORD PTR old_int,bx
    mov WORD PTR old_int+2,es
    mov dx,OFFSET api
    mov ax,0x252f
    int 0x21
    mov dx,OFFSET pass_text
    mov ah,9
    int 0x21
    mov dx,0x1110
    mov ax,0x3100
    int 0x21
already:
    mov ax,0x4c00
    int 0x21
unavailable:
    mov dx,OFFSET busy_text
    mov ah,9
    int 0x21
    mov ax,0x4c01
    int 0x21
api:
    cmp ax,0xd38b
    jne text_api
    test bx,bx
    jnz dispatch_extended
    mov ax,cs
    mov es,ax
    mov di,OFFSET k386_extended
    mov ax,0x38bd
    iretw
text_api:
    cmp ax,0xd38a
    jne diagnostic_api
    test bx,bx
    jnz chain
    mov ax,cs
    mov es,ax
    mov di,OFFSET transfer
    mov ax,0x38ad
    iretw
diagnostic_api:
    cmp ax,0xd388
    jne resource_api
    test bx,bx
    jnz chain
    mov ax,cs
    mov es,ax
    mov di,OFFSET k386_diagnostics
    mov ax,0x388d
    iretw
resource_api:
    cmp ax,0xd387
    jne legacy_api
    test bx,bx
    jnz chain
    mov ax,cs
    mov es,ax
    mov di,OFFSET k386_resources
    mov ax,0x387d
    iretw
legacy_api:
    cmp ax,0xd386
    jne chain
    test bx,bx
    jnz dispatch
    mov ax,cs
    mov es,ax
    mov di,OFFSET k386_mailbox
    mov ax,0x386d
    iretw
chain:
    .byte 0x2e,0xff,0x2e
    .word old_int
dispatch_extended:
    cmp WORD PTR cs:k386_extended+14,0
    jne api_busy
    mov WORD PTR cs:extended_call,1
    jmp dispatch_common
dispatch:
    cmp WORD PTR cs:k386_extended+14,0
    jne api_busy
    mov WORD PTR cs:extended_call,0
    jmp dispatch_common
api_busy:
    mov WORD PTR cs:k386_mailbox+14,5
    iretw
dispatch_common:
    cld
    pushad
    pushw ds
    pushw es
    pushw fs
    pushw gs
    mov WORD PTR cs:caller_ss,ss
    mov DWORD PTR cs:caller_esp,esp
    mov ax,cs
    mov ss,ax
    mov ds,ax
    mov es,ax
    mov esp,0xeff0
    sti
    cmp WORD PTR extended_call,0
    je dispatch_legacy_call
    call api_dispatch_extended
    jmp dispatch_return
dispatch_legacy_call:
    call api_dispatch
dispatch_return:
    cli
    mov ss,WORD PTR caller_ss
    mov esp,DWORD PTR caller_esp
    popw gs
    popw fs
    popw es
    popw ds
    popad
    iretw
pm_run:
    pushad
    pushfd
    pop DWORD PTR saved_flags
    cli
    mov DWORD PTR real_esp,esp
    mov ax,cs
    mov WORD PTR real_jump+3,ax
    movzx eax,ax
    shl eax,4
    mov DWORD PTR monitor_base,eax
    mov edx,eax
    mov WORD PTR gdt+8+2,ax
    mov WORD PTR gdt+16+2,ax
    mov WORD PTR gdt+32+2,ax
    mov WORD PTR gdt+40+2,ax
    mov WORD PTR gdt+56+2,ax
    shr eax,16
    mov BYTE PTR gdt+8+4,al
    mov BYTE PTR gdt+16+4,al
    mov BYTE PTR gdt+32+4,al
    mov BYTE PTR gdt+40+4,al
    mov BYTE PTR gdt+56+4,al
    add BYTE PTR gdt+8+4,0x40
    add BYTE PTR gdt+16+4,0x40
    add edx,OFFSET tss+0x400000
    mov WORD PTR gdt+48+2,dx
    shr edx,16
    mov BYTE PTR gdt+48+4,dl
    mov eax,DWORD PTR monitor_base
    add eax,OFFSET gdt
    mov DWORD PTR gdtr+2,eax
    mov eax,DWORD PTR monitor_base
    add eax,OFFSET idt
    mov DWORD PTR idtr+2,eax
    sgdt saved_gdtr
    sidt saved_idtr
    mov eax,cr0
    mov DWORD PTR saved_cr0,eax
    mov eax,cr3
    mov DWORD PTR saved_cr3,eax
    lgdt gdtr
    lidt idtr
    mov eax,cr0
    or eax,15 /* PE, MP, EM, TS: x87/SIMD context is not yet virtualized. */
    mov cr0,eax
    .byte 0x66,0xea
    .long pm_start
    .word 56
.code32
pm_start:
    push 2
    popfd /* Real-mode BIOS flags may contain NT/IOPL; never inherit them. */
    mov ax,40 /* Low transition data, before paging. */
    mov ds,ax
    mov ss,ax
    mov es,ax
    mov ax,24
    mov fs,ax
    mov ebx,DWORD PTR selected
    mov eax,DWORD PTR page_directory[ebx*4]
    mov cr3,eax
    mov eax,cr0
    or eax,0x80000000
    mov cr0,eax
    .byte 0xea
    .long high_start
    .word 8
high_start:
    mov ax,16
    mov ds,ax
    mov ss,ax
    mov esp,0x10ff0
    mov es,ax
    add DWORD PTR gdtr+2,0x400000
    add DWORD PTR idtr+2,0x400000
    lgdt gdtr
    lidt idtr
    mov DWORD PTR tss+4,0x10ff0
    mov WORD PTR tss+8,16
    mov WORD PTR tss+102,104
    mov BYTE PTR gdt+53,0x89
    mov ax,48
    ltr ax
    call kernel_map /* Guest conventional RAM replaces the low aliases. */
    /* Existing host IRQ0 must be masked. Own a bounded one-shot quantum. */
    in al,2
    mov BYTE PTR old_mask,al
    mov al,0xfe
    out 2,al
    mov al,0x30
    out 0x77,al
    xor al,al
    out 0x71,al
    mov al,0x10
    out 0x71,al
    call kernel_deliver
    test eax,eax
    jnz leave_pm
    mov eax,DWORD PTR selected
    imul eax,256
    add eax,OFFSET sessions
    /* All 19 saved words share the architectural interrupt-frame layout. */
    push DWORD PTR [eax+72]
    push DWORD PTR [eax+68]
    push DWORD PTR [eax+64]
    push DWORD PTR [eax+60]
    push DWORD PTR [eax+56]
    push DWORD PTR [eax+52]
    push DWORD PTR [eax+48]
    push DWORD PTR [eax+44]
    push DWORD PTR [eax+40]
    push DWORD PTR [eax+28]
    push DWORD PTR [eax+24]
    push DWORD PTR [eax+20]
    push DWORD PTR [eax+16]
    push 0
    push DWORD PTR [eax+8]
    push DWORD PTR [eax+4]
    push DWORD PTR [eax]
    popad
    iretd
irq_or_double:
    test DWORD PTR [esp+8],0x20000
    jz double_fault
    push 0
    push 32
    jmp exception
double_fault:
    push 8
    jmp exception
ud_gate:
    push 0
    push 6
    jmp exception
gp_gate:
    push 13
    jmp exception
pf_gate:
    push 14
    jmp exception
/* Cover every architectural exception, not just the bring-up cases. */
.macro EXCEPTION_STUB number, has_error=0
vector_\number:
.if !\has_error
    push 0
.endif
    push \number
    jmp exception
.endm
EXCEPTION_STUB 0,0
EXCEPTION_STUB 1,0
EXCEPTION_STUB 2,0
EXCEPTION_STUB 3,0
EXCEPTION_STUB 4,0
EXCEPTION_STUB 5,0
EXCEPTION_STUB 7,0
EXCEPTION_STUB 9,0
EXCEPTION_STUB 10,1
EXCEPTION_STUB 11,1
EXCEPTION_STUB 12,1
EXCEPTION_STUB 15,0
EXCEPTION_STUB 16,0
EXCEPTION_STUB 17,1
EXCEPTION_STUB 18,0
EXCEPTION_STUB 19,0
EXCEPTION_STUB 20,0
EXCEPTION_STUB 21,0
EXCEPTION_STUB 22,0
EXCEPTION_STUB 23,0
EXCEPTION_STUB 24,0
EXCEPTION_STUB 25,0
EXCEPTION_STUB 26,0
EXCEPTION_STUB 27,0
EXCEPTION_STUB 28,0
EXCEPTION_STUB 29,0
EXCEPTION_STUB 30,0
EXCEPTION_STUB 31,0
exception:
    cld /* VM may set DF; C/string copies always require a forward direction. */
    pushad
    mov ax,16
    mov ds,ax
    mov es,ax
    mov ax,24
    mov fs,ax
    push esp
    call kernel_trap
    add esp,4
    test eax,eax
    jnz leave_pm
    popad
    add esp,8
    iretd
leave_pm:
    cli
    mov esp,0x10ff0
    call kernel_finish
    call kernel_unmap /* Restore the low transition identity mapping. */
    mov al,BYTE PTR old_mask
    out 2,al
    mov al,0x60
    out 0,al
    .byte 0xea
    .long low_leave
    .word 56
low_leave:
    mov ax,40
    mov ds,ax
    mov es,ax
    mov ss,ax
    /* Descriptor-table registers contain linear addresses too. Restore the
       physical aliases before disabling paging and loading the 16-bit CS. */
    sub DWORD PTR gdtr+2,0x400000
    sub DWORD PTR idtr+2,0x400000
    lgdt gdtr
    lidt idtr
    mov eax,cr0
    and eax,0x7fffffff
    mov cr0,eax
    mov eax,DWORD PTR saved_cr3
    mov cr3,eax
    .byte 0xea
    .long pm16
    .word 32
.code16gcc
pm16:
    mov ax,40
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov eax,DWORD PTR saved_cr0
    mov cr0,eax
real_jump:
    .byte 0xea
    .word real_return
    .word 0
real_return:
    mov ax,cs
    mov ds,ax
    mov es,ax
    mov ss,ax
    mov esp,DWORD PTR real_esp
    lidt saved_idtr
    lgdt saved_gdtr
    push DWORD PTR saved_flags
    popfd
    popad
    ret
.section .data
.align 8
gdt:
    .quad 0
    .word 0xffff,0
    .byte 0,0x9a,0x40,0
    /* High data/stack selector spans 68 KiB, including ESP above 64 KiB. */
    .word 0x0fff,0
    .byte 0,0x92,0x41,0
    .word 0xffff,0
    .byte 0,0x92,0xcf,0
    .word 0xffff,0
    .byte 0,0x9a,0,0
    .word 0xffff,0
    .byte 0,0x92,0,0
    .word 103,0
    .byte 0,0x89,0,0
    .word 0xffff,0
    .byte 0,0x9a,0x40,0
gdtr: .word 63
    .long 0
idtr: .word 32*8-1
    .long 0
saved_idtr: .word 0
    .long 0
saved_gdtr: .word 0
    .long 0
saved_flags: .long 0
real_esp: .long 0
old_mask: .byte 0
caller_ss: .word 0
caller_esp: .long 0
old_int: .word 0,0
.align 8
idt:
    .word vector_0,8
    .byte 0,0x8e
    .word 0
    .word vector_1,8
    .byte 0,0x8e
    .word 0
    .word vector_2,8
    .byte 0,0x8e
    .word 0
    .word vector_3,8
    .byte 0,0x8e
    .word 0
    .word vector_4,8
    .byte 0,0x8e
    .word 0
    .word vector_5,8
    .byte 0,0x8e
    .word 0
    .word ud_gate,8
    .byte 0,0x8e
    .word 0
    .word vector_7,8
    .byte 0,0x8e
    .word 0
    .word irq_or_double,8
    .byte 0,0x8e
    .word 0
    .word vector_9,8
    .byte 0,0x8e
    .word 0
    .word vector_10,8
    .byte 0,0x8e
    .word 0
    .word vector_11,8
    .byte 0,0x8e
    .word 0
    .word vector_12,8
    .byte 0,0x8e
    .word 0
    .word gp_gate,8
    .byte 0,0x8e
    .word 0
    .word pf_gate,8
    .byte 0,0x8e
    .word 0
    .word vector_15,8
    .byte 0,0x8e
    .word 0
    .word vector_16,8
    .byte 0,0x8e
    .word 0
    .word vector_17,8
    .byte 0,0x8e
    .word 0
    .word vector_18,8
    .byte 0,0x8e
    .word 0
    .word vector_19,8
    .byte 0,0x8e
    .word 0
    .word vector_20,8
    .byte 0,0x8e
    .word 0
    .word vector_21,8
    .byte 0,0x8e
    .word 0
    .word vector_22,8
    .byte 0,0x8e
    .word 0
    .word vector_23,8
    .byte 0,0x8e
    .word 0
    .word vector_24,8
    .byte 0,0x8e
    .word 0
    .word vector_25,8
    .byte 0,0x8e
    .word 0
    .word vector_26,8
    .byte 0,0x8e
    .word 0
    .word vector_27,8
    .byte 0,0x8e
    .word 0
    .word vector_28,8
    .byte 0,0x8e
    .word 0
    .word vector_29,8
    .byte 0,0x8e
    .word 0
    .word vector_30,8
    .byte 0,0x8e
    .word 0
    .word vector_31,8
    .byte 0,0x8e
    .word 0
pass_text: .asciz "K386 resident: experimental V86 COM sessions; read-only files\r\n$"
busy_text: .asciz "K386 unavailable: XMS required; protected-mode/timer owner must be absent\r\n$"
.section .bss
.align 16
tss: .space 104
.section .note.GNU-stack,"",@progbits

.section .data
extended_call: .word 0

.include "guest-memory.inc"
