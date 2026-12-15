; fire256.asm — 253-Byte Mode 13h VGA Fire + Mouse Sparks (.COM)
; Assemble: shimu base/vm/dos/asm86.shimu base/vm/dos/demos/fire256.asm -o base/vm/dos/demos/fire256.com

org 0x100

start:
    mov ax, 0x0013          ; VGA Mode 13h (320x200x256)
    int 0x10
    mov ax, 0xA000
    mov es, ax

    ; Program 256-color blazing fire palette via VGA DAC ports 0x3C8/0x3C9
    xor ax, ax
    mov dx, 0x3C8
    out dx, al
    inc dx                  ; DX = 0x3C9
    xor cx, cx
.pal:
    ; R = min(63, cx)
    mov al, cl
    cmp al, 63
    jbe short .r_ok
    mov al, 63
.r_ok:
    out dx, al
    ; G = clamp(cx - 64, 0..63)
    mov al, cl
    sub al, 64
    jae short .g_pos
    xor al, al
.g_pos:
    cmp al, 63
    jbe short .g_ok
    mov al, 63
.g_ok:
    out dx, al
    ; B = clamp((cx - 128) >> 1, 0..63)
    mov al, cl
    sub al, 128
    jae short .b_pos
    xor al, al
.b_pos:
    shr al, 1
    cmp al, 63
    jbe short .b_ok
    mov al, 63
.b_ok:
    out dx, al
    inc cl
    jnz short .pal

    mov bp, 0x5A3C          ; PRNG seed in BP

frame:
    ; Wait for VGA vertical retrace (port 0x3DA bit 3)
    mov dx, 0x3DA
.vs1:
    in al, dx
    test al, 8
    jnz short .vs1
.vs2:
    in al, dx
    test al, 8
    jz short .vs2

    ; Seed hot embers along bottom two rows (y=198..199 -> offset 63360..63999)
    mov di, 63360
    mov cx, 640
.seed:
    mov ax, bp
    imul ax, 25173
    add ax, 13849
    mov bp, ax
    mov al, ah
    or al, 0x90
    mov [es:di], al
    inc di
    loop .seed

    ; Interactive DOS Mouse (INT 33h AX=3): throw fireballs wherever cursor moves!
    mov ax, 3
    int 0x33
    shr cx, 1               ; CX = x (0..319), DX = y (0..199)
    cmp dx, 195
    jae short .no_spark
    cmp dx, 4
    jbe short .no_spark
    mov ax, dx
    imul ax, 320
    add ax, cx
    mov di, ax
    mov al, 250
    mov [es:di], al
    mov [es:di+1], al
    mov [es:di+320], al
    mov [es:di+321], al
    test bx, 1              ; Left button held -> BIG fireball!
    jz short .no_spark
    mov [es:di-1], al
    mov [es:di+2], al
    mov [es:di-320], al
    mov [es:di+640], al
.no_spark:

    ; Classic cellular heat rise & cooling across 0..63359
    xor di, di
    mov cx, 63360
.burn:
    xor ax, ax
    mov al, [es:di+319]
    xor bx, bx
    mov bl, [es:di+320]
    add ax, bx
    mov bl, [es:di+321]
    add ax, bx
    mov bl, [es:di+640]
    add ax, bx
    shr ax, 2
    or al, al
    jz short .cool
    dec al
.cool:
    mov [es:di], al
    inc di
    loop .burn

    ; Check Esc key on XT keyboard port 0x60
    in al, 0x60
    cmp al, 1
    jne frame

    mov ax, 0x0003
    int 0x10
    ret
