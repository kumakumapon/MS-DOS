/* Position-independent guest code at 0900:0000. Never return a host
 * address or handle. KX checks ownership, bounds and per-VM quotas. */
.section .rodata
.code16
.global guest_memory,guest_memory_end
guest_memory:
    jmp ems_entry
    .org guest_memory+4
    jmp xms_entry
    .org guest_memory+10
    .ascii "EMMXXXX0"
kx_call:
    mov ax,0xd389
    int 0x2f
    ret
ems_entry:
    pushad
    mov bp,sp
    mov byte ptr [bp+29],0
    cmp ah,0x40
    je ems_done
    cmp ah,0x46
    jne 1f
    mov byte ptr [bp+28],0x40
    jmp ems_done
1:  cmp ah,0x41
    jne 1f
    mov cx,0xc000
    jmp ems_count
1:  cmp ah,0x47
    jb 1f
    cmp ah,0x48
    ja 1f
    movzx bx,ah
    sub bx,0x47-13
    jmp map_call
1:  mov bx,15
    cmp ax,0x5000
    je 6f
    cmp ax,0x5001
    jne 1f
    mov bx,22
6:  movzx ecx,cx
    jmp map_call
1:  mov bx,[bp+16]
    cmp ah,0x44
    jne 1f
    movzx edi,al
    movzx ecx,bx
    mov bx,8
map_call:
    call kx_call
    jc ems_error
    jmp ems_done
1:  cmp ah,0x43
    jne 2f
    movzx ecx,bx
    shl ecx,4
    mov bx,7
    call kx_call
    jc ems_space
    mov [bp+20],dx
    jmp ems_done
2:  cmp ah,0x45
    jne 3f
    mov bx,0x102
    call kx_call
    jc ems_invalid
    jmp ems_done
3:  cmp ah,0x4c
    jne 4f
    mov bx,0x106
    call kx_call
    jc ems_invalid
    shr cx,4
    jmp ems_count
4:  cmp ah,0x42
    jne 5f
    mov bx,5
    call kx_call
    neg cx
    add cx,8192
    shr cx,4
    mov word ptr [bp+20],512
    jmp ems_count
5:  cmp ax,0x5700
    je ems_move
    cmp ah,0x4b
    jne ems_bad
    mov bx,11
    call kx_call
    mov cx,di
ems_count:
    mov [bp+16],cx
ems_done:
    popad
    iret
ems_bad:
    mov al,0x84
    jmp ems_error
ems_space:
    mov al,0x88
    jmp ems_error
ems_invalid:
    mov al,0x83
ems_error:
    mov [bp+29],al
    jmp ems_done
/* LIM 4.0 move region, one conventional and one expanded operand.
 * The monitor still checks PSP, token, block extent and guest range. */
ems_move:
    cmp si,0xffee
    ja ems_bad
    push es
    mov ecx,[si]
    mov bx,0x103
    mov di,si
    cmp byte ptr [si+4],1
    je 1f
    mov bx,0x104
    add di,7
    sub si,7
1:  cmp byte ptr [di+4],1
    jne 2f
    cmp byte ptr [si+11],0
    jne 2f
    mov dx,[di+5]
    movzx eax,word ptr [di+9]
    shl eax,14
    movzx edi,word ptr [di+7]
    cmp di,16384
    jae 2f
    add eax,edi
    les di,[si+14]
    mov esi,eax
    call kx_call
    pop es
    jc ems_invalid
    jmp ems_done
2:  pop es
    jmp ems_bad
xms_entry:
    push es
    pushad
    mov bp,sp
    mov word ptr [bp+28],1
    test ah,ah
    jnz 1f
    mov word ptr [bp+28],0x200
    mov word ptr [bp+16],0x200
    mov dx,1
    jmp xms_dx
1:  cmp ah,1
    jne 1f
    mov bx,17
    jmp region_call
1:  cmp ah,2
    jne 1f
    mov bx,19
    jmp region_call
1:  cmp ah,16
    jne 1f
    mov bx,18
    call kx_call
    jnc umb_ok
    cmp al,8
    jne umb_error
    mov al,0xb1
    xor cx,cx
umb_error:
    mov [bp+20],cx
    jmp xms_error
umb_ok:
    mov [bp+16],si
    mov [bp+20],cx
    jmp xms_done
1:  cmp ah,17
    jne 1f
    mov bx,20
region_call:
    call kx_call
    jnc xms_done
    cmp al,8
    jne xms_error
    mov al,0x90
    jmp xms_error
1:  cmp ah,3
    jb 1f
    cmp ah,7
    ja 1f
    movzx ecx,ah
    mov bx,21
    call kx_call
    cmp bx,7
    jne xms_done
    mov byte ptr [bp+16],0
    mov [bp+28],cx
    jmp xms_done
1:  cmp ah,8
    jne 2f
    mov bx,5
    call kx_call
    mov dx,8192
    sub dx,cx
    mov [bp+28],dx
    mov byte ptr [bp+16],0
    jmp xms_dx
2:  cmp ah,9
    jne 3f
    movzx ecx,dx
    mov bx,1
    call kx_call
    jc xms_space
    jmp xms_dx
3:  cmp ah,10
    jne 4f
    mov bx,2
    call kx_call
    jnc xms_done
    cmp al,0xab
    je xms_error
    jmp xms_invalid
4:  cmp ah,12
    jne 4f
    mov bx,9
    call kx_call
    jc xms_error
    mov [bp+16],cx
    jmp xms_dx
4:  cmp ah,13
    jne 4f
    mov bx,10
    call kx_call
    jc xms_error
    jmp xms_done
4:  cmp ah,15
    jne 4f
    movzx ecx,bx
    mov bx,16
    call kx_call
    jnc xms_done
    cmp al,0xa0
    jb xms_space
    jmp xms_error
4:  cmp ah,14
    jne 5f
    mov bx,12
    call kx_call
    jc xms_invalid
    mov [bp+20],cx
    mov [bp+17],dl
    mov bx,5
    call kx_call
    mov ax,8
    sub ax,dx
    mov [bp+16],al
    jmp xms_done
5:  cmp ah,11
    jne xms_bad
    cmp si,0xfff0
    ja xms_bounds
    mov ecx,[si]
    test cl,1
    jnz xms_bounds
    mov dx,[si+4]
    test dx,dx
    jz 6f
    cmp word ptr [si+10],0
    jne xms_bad
    les di,[si+12]
    mov esi,[si+6]
    mov bx,3
    jmp 7f
6:  mov dx,[si+10]
    les di,[si+6]
    mov esi,[si+12]
    mov bx,4
7:  call kx_call
    jc xms_bounds
    jmp xms_done
xms_dx:
    mov [bp+20],dx
xms_done:
    popad
    pop es
    retf
xms_bad:
    mov al,0x80
    jmp xms_error
xms_bounds:
    mov al,0xa7
    jmp xms_error
xms_space:
    mov al,0xa0
    jmp xms_error
xms_invalid:
    mov al,0xa2
xms_error:
    mov [bp+16],al
    mov word ptr [bp+28],0
    jmp xms_done
guest_memory_end:
