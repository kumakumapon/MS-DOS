/* Original V86 diagnostic. Only actual guest OUT/IN and private CPU stores. */
.intel_syntax noprefix
.code16
.section .text
.global _start
_start:
    cmp BYTE PTR [0x80],0
    je first
    cmp BYTE PTR [0x82],'0'
    jne variant
    mov BYTE PTR skipfont,1
variant:
    /* Optional profile probe. Require both standard APIs to see 4 MiB
     * before drawing the ready pattern. */
    cmp BYTE PTR [0x82],'4'
    jne other_variant
    mov ah,0x42
    int 0x67
    test ah,ah
    jnz fault
    cmp bx,256
    jne fault
    cmp dx,256
    jne fault
    mov ax,0x4310
    int 0x2f
    mov WORD PTR xms_api,bx
    mov WORD PTR xms_api+2,es
    mov ah,8
    call DWORD PTR xms_api
    cmp ax,4096
    jne fault
    cmp dx,4096
    jne fault
    jmp first
other_variant:
    cmp BYTE PTR [0x82],'2'
    jne first
    mov BYTE PTR pattern,0x42
first:
    mov dx,OFFSET banner
    mov ah,9
    int 0x21
    mov ax,0xa000
    mov es,ax
    xor di,di
    mov ax,32
    mov cx,2000
    rep stosw
    mov di,0x2000
    mov ax,0xe1
    mov cx,2000
    rep stosw
    mov WORD PTR es:[0],0xa156
    mov WORD PTR es:[2],0xa156
    mov WORD PTR es:[160],0xa5
    mov WORD PTR es:[160+0x2000],0xf1
    cmp BYTE PTR skipfont,1
    je wait
    mov dx,0xa1
    mov al,0x21
    out dx,al
    mov dx,0xa3
    mov al,0x56
    out dx,al
    xor bx,bx
font:
    mov dx,0xa5
    mov ax,bx
    out dx,al
    mov dx,0xa9
    mov al,BYTE PTR pattern
    out dx,al
    inc bx
    cmp bx,48
    jne font
    mov dx,0x68
    mov al,1
    out dx,al
wait:
    mov ah,8
    int 0x21
    cmp al,'q'
    je done
    cmp al,'f'
    je fault
    cmp al,'c'
    je cursor
    cmp al,'a'
    je analog
    cmp al,'g'
    je graphics
    cmp al,'r'
    je grcg
    cmp al,'e'
    je egc
    cmp al,'4'
    je forty
    cmp al,'8'
    je eighty
    cmp al,'t'
    je textmode
    cmp al,'n'
    jne wait
    mov dx,0x68
    xor al,al
    out dx,al
    jmp wait
cursor:
    xor BYTE PTR raster,0x80
    jmp character
analog:
    mov dx,0x6a
    mov al,1
    out dx,al
    mov dx,0xa8
    out dx,al
    mov dx,0xaa
    mov al,12
    out dx,al
    mov dx,0xac
    mov al,3
    out dx,al
    mov dx,0xae
    mov al,6
    out dx,al
    jmp wait
graphics:
    mov ax,0xa800
    mov es,ax
    mov ax,0xaaaa
    call fill
    mov ax,0xb000
    mov es,ax
    mov ax,0xcccc
    call fill
    mov ax,0xb800
    mov es,ax
    mov ax,0xf0f0
    call fill
    mov ax,0xe000
    mov es,ax
    mov ax,0xff00
    call fill
    mov dx,0x62
    mov al,12
    out dx,al
    mov dx,0xa2
    mov al,13
    out dx,al
    /* Exercise the GDC command FIFO, CURS/MASK and bounded word WDAT. */
    mov al,0x49
    out dx,al
    mov dx,0xa0
    xor al,al
    out dx,al
    out dx,al
    out dx,al
    mov dx,0xa2
    mov al,0x20
    out dx,al
    mov dx,0xa0
    mov al,0xff
    out dx,al
    out dx,al
    /* Real IN keeps the upper EAX bytes and reports FIFO empty. */
    mov eax,0x12345600
    in al,dx
    test al,4
    jz fault
    and eax,0xffffff00
    cmp eax,0x12345600
    jne fault
    jmp wait
fill:
    xor di,di
    mov cx,16384
    rep stosw
    ret
grcg:
    mov bx,OFFSET ucw
    mov ax,0x4300
    int 0x18
    jc fault
    mov ax,0xa800
    mov es,ax
    mov al,0x80
    out 0x7c,al
    mov al,0xff
    out 0x7e,al
    xor al,al
    out 0x7e,al
    not al
    out 0x7e,al
    not al
    out 0x7e,al
    xor di,di
    mov cx,2
    cld
    rep stosw
    cmp di,4
    jne fault
    test cx,cx
    jne fault
    mov ax,WORD PTR es:[0]
    cmp ax,0xffff
    jne fault
    xor bx,bx
    mov dh,BYTE PTR es:[bx+1]
    cmp dh,0xff
    jne fault
    mov al,0xc0
    out 0x7c,al
    xor al,al
    out 0x7e,al
    not al
    out 0x7e,al
    out 0x7e,al
    not al
    out 0x7e,al
    mov WORD PTR es:[0],0x0f0f
    xor al,al
    out 0x7c,al
    jmp wait
egc:
    mov ax,0xa800
    mov es,ax
    mov al,7
    out 0x6a,al
    mov al,5
    out 0x6a,al
    mov al,6
    out 0x6a,al
    mov al,0x80
    out 0x7c,al
    mov dx,0x4a0
    mov ax,0xfff0
    out dx,ax
    mov dx,0x4a4
    mov ax,0x0c0f      /* NOT CPU source */
    out dx,ax
    mov dx,0x4a8
    mov ax,0x00ff
    out dx,ax
    mov ax,0xaaaa
    mov WORD PTR es:[0],ax
    mov ax,0xff00
    out dx,ax
    mov ax,0x5555
    mov WORD PTR es:[0],ax
    /* Copy the high four pixels of byte zero into the low four of byte two. */
    mov ax,0xffff
    out dx,ax
    mov dx,0x4a4
    mov ax,0x08f0
    out dx,ax
    mov dx,0x4ac
    mov ax,0x40
    out dx,ax
    mov dx,0x4ae
    mov ax,3
    out dx,ax
    xor si,si
    mov di,2
    es movsw
    cmp si,2
    jne fault
    cmp di,4
    jne fault
    mov dx,0x4ac
    mov ax,0xc0
    out dx,ax
    mov dx,0x4ae
    mov ax,7
    out dx,ax
    xor si,si
    es movsw
    mov dx,0x4ac
    xor ax,ax
    out dx,ax
    mov dx,0x4ae
    mov ax,15
    out dx,ax
    xor al,al
    out 0x7c,al
    mov al,7
    out 0x6a,al
    mov al,4
    out 0x6a,al
    mov al,6
    out 0x6a,al
    mov bx,OFFSET line_ucw
    mov cx,0xf000
    mov ax,0x4500
    int 0x18
    jc fault
    jmp wait
line_ucw:
    .byte 7,0,0,0,0,0,0,0
    .word 56,0,8,line_bits
line_bits: .byte 0xff
textmode:
    mov dx,0xa2
    mov al,12
    out dx,al
    mov dx,0x62
    mov al,13
    out dx,al
    jmp wait
forty:
    mov BYTE PTR sync+1,38
    and BYTE PTR raster,0x80
    or BYTE PTR raster,0x13
    mov BYTE PTR pitch,40
    jmp mode
eighty:
    mov BYTE PTR sync+1,78
    and BYTE PTR raster,0x80
    or BYTE PTR raster,0x0f
    mov BYTE PTR pitch,80
mode:
    mov dx,0x62
    mov al,14
    out dx,al
    mov si,OFFSET sync
    mov cx,8
    mov dx,0x60
modebyte:
    lodsb
    out dx,al
    loop modebyte
    mov dx,0x62
    mov al,0x47
    out dx,al
    mov dx,0x60
    mov al,BYTE PTR pitch
    out dx,al
    mov dx,0x62
character:
    mov dx,0x62
    mov al,0x4b
    out dx,al
    mov dx,0x60
    mov al,BYTE PTR raster
    out dx,al
    xor al,al
    out dx,al
    out dx,al
    jmp wait
fault:
    mov dx,0xa2
    out dx,eax
done:
    mov ax,0x4c00
    int 0x21
ucw: .byte 0,0,0,0,0x67,0x45,0x23,0x01
xms_api: .long 0
pattern: .byte 0x81
skipfont: .byte 0
pitch: .byte 80
raster: .byte 0x8f
sync: .byte 0,78,0,0,0,0,0x90,1
banner: .ascii "KVTERM READY: g graphics, r GRCG, e EGC, t text, 4/8 modes, n normal, f fault, q quit\r\n$"
