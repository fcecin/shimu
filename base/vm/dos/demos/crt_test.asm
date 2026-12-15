; ============================================================================
; crt_test.asm — VGA Mode 13h Input, Clickability & Multi-Key Test (.COM)
;
; Specifically built to stress-test GNOME/Wayland input latency, clickability,
; simultaneous multi-key scancodes (8042 FIFO), and pixel crispness via a real
; 16-bit MS-DOS .COM binary:
;   - Mouse (INT 33h): Aim crosshair, LEFT-CLICK to pop moving neon target,
;                      RIGHT-CLICK/DRAG to paint crisp glowing trails
;   - Keyboard (0x60): Arrows / WASD fly pixel starfighter (multi-key held!),
;                      SPACE fires laser bolts, C clears trails, ESC quits
;
; Assemble: shimu base/vm/dos/asm86.shimu base/vm/dos/demos/crt_test.asm -o base/vm/dos/demos/crt_test.com
; ============================================================================

org 0x100

start:
    cld
    mov ax, 0x0013
    int 0x10
    xor ax, ax
    int 0x33

    ; Configure crisp neon CRT palette
    mov dx, 0x3C8
    xor al, al
    out dx, al
    inc dx
    ; 0: deep CRT midnight (#050814)
    mov al, 2
    out dx, al
    mov al, 3
    out dx, al
    mov al, 8
    out dx, al
    ; 1: grid dark blue
    mov al, 6
    out dx, al
    mov al, 12
    out dx, al
    mov al, 26
    out dx, al
    ; 2: crisp cyan (player ship & crosshair)
    mov al, 10
    out dx, al
    mov al, 60
    out dx, al
    mov al, 63
    out dx, al
    ; 3: hot neon magenta (moving target)
    mov al, 63
    out dx, al
    mov al, 12
    out dx, al
    mov al, 52
    out dx, al
    ; 4: bright laser gold
    mov al, 63
    out dx, al
    mov al, 58
    out dx, al
    mov al, 10
    out dx, al
    ; 5: neon green (HUD / hit flash)
    mov al, 14
    out dx, al
    mov al, 63
    out dx, al
    mov al, 24
    out dx, al
    ; 6: pure white
    mov al, 63
    out dx, al
    mov al, 63
    out dx, al
    mov al, 63
    out dx, al
    ; 7: fiery orange (right-click paint trail)
    mov al, 63
    out dx, al
    mov al, 34
    out dx, al
    mov al, 8
    out dx, al

    ; Configure AdLib Ch 0 (SFX laser/hit chime)
    mov al, 0xE0
    mov ah, 1
    call opl_wr

    ; Clear persistent trail buffer (160x100 packed or direct small list? Use 64-entry ring!)
    mov word [trail_cnt], 0

main_loop:
    mov dx, 0x3DA
.vs1:
    in al, dx
    test al, 8
    jnz short .vs1
.vs2:
    in al, dx
    test al, 8
    jz short .vs2

    inc word [fcount]

    ; 1. Drain 8042 keyboard scancode FIFO for crisp multi-key state!
.kloop:
    in al, 0x64
    test al, 1
    jz .kdone
    in al, 0x60
    cmp al, 1                   ; Esc -> exit
    je done_exit
    ; Check make vs break (bit 7 = release)
    mov bl, al
    and bl, 0x7F
    test al, 0x80
    jnz .k_up
    ; Key DOWN
    cmp bl, 72                  ; Up
    je .u_dn
    cmp bl, 17                  ; W
    je .u_dn
    cmp bl, 80                  ; Down
    je .d_dn
    cmp bl, 31                  ; S
    je .d_dn
    cmp bl, 75                  ; Left
    je .l_dn
    cmp bl, 30                  ; A
    je .l_dn
    cmp bl, 77                  ; Right
    je .r_dn
    cmp bl, 32                  ; D
    je .r_dn
    cmp bl, 57                  ; Space -> fire!
    je .sp_dn
    cmp bl, 46                  ; C -> clear trails
    je .clr_tr
    jmp .kloop
.u_dn: mov byte [k_up], 1
       jmp .kloop
.d_dn: mov byte [k_dn], 1
       jmp .kloop
.l_dn: mov byte [k_lt], 1
       jmp .kloop
.r_dn: mov byte [k_rt], 1
       jmp .kloop
.sp_dn:
    mov byte [k_sp], 1
    ; Spawn laser bolt from ship nose
    cmp byte [bolt_on], 0
    jne .kloop
    mov byte [bolt_on], 1
    mov ax, [ship_x]
    mov [bolt_x], ax
    mov ax, [ship_y]
    sub ax, 6
    mov [bolt_y], ax
    mov si, 690                 ; High pew tone
    call play_sfx
    jmp .kloop
.clr_tr:
    mov word [trail_cnt], 0
    jmp .kloop

.k_up:
    cmp bl, 72
    je .u_up
    cmp bl, 17
    je .u_up
    cmp bl, 80
    je .d_up
    cmp bl, 31
    je .d_up
    cmp bl, 75
    je .l_up
    cmp bl, 30
    je .l_up
    cmp bl, 77
    je .r_up
    cmp bl, 32
    je .r_up
    cmp bl, 57
    je .sp_up
    jmp .kloop
.u_up: mov byte [k_up], 0
       jmp .kloop
.d_up: mov byte [k_dn], 0
       jmp .kloop
.l_up: mov byte [k_lt], 0
       jmp .kloop
.r_up: mov byte [k_rt], 0
       jmp .kloop
.sp_up: mov byte [k_sp], 0
        jmp .kloop
.kdone:

    ; 2. Update ship position from simultaneous held keys (3px/frame!)
    cmp byte [k_lt], 0
    je short .m1
    sub word [ship_x], 3
    cmp word [ship_x], 10
    jge short .m1
    mov word [ship_x], 10
.m1:
    cmp byte [k_rt], 0
    je short .m2
    add word [ship_x], 3
    cmp word [ship_x], 309
    jle short .m2
    mov word [ship_x], 309
.m2:
    cmp byte [k_up], 0
    je short .m3
    sub word [ship_y], 3
    cmp word [ship_y], 24
    jge short .m3
    mov word [ship_y], 24
.m3:
    cmp byte [k_dn], 0
    je short .m4
    add word [ship_y], 3
    cmp word [ship_y], 190
    jle short .m4
    mov word [ship_y], 190
.m4:

    ; 3. Read DOS Mouse (INT 33h AX=3)
    mov ax, 3
    int 0x33
    shr cx, 1
    mov [mx], cx
    mov [my], dx
    mov [mb], bx

    ; Left-click edge check -> test hit on moving neon target!
    test bx, 1
    jz .l_rel
    cmp byte [prev_l], 0
    jne .l_done
    mov byte [prev_l], 1
    ; Check |mx - tgt_x| <= 12 && |my - tgt_y| <= 12
    mov ax, cx
    sub ax, [tgt_x]
    jns short .dxp
    neg ax
.dxp:
    cmp ax, 14
    ja .miss_click
    mov ax, dx
    sub ax, [tgt_y]
    jns short .dyp
    neg ax
.dyp:
    cmp ax, 14
    ja .miss_click
    call on_target_hit
    jmp .l_done
.miss_click:
    mov si, 290                 ; Soft click feedback
    call play_sfx
    jmp .l_done
.l_rel:
    mov byte [prev_l], 0
.l_done:

    ; Right-button held -> append pixel dot to persistent trail ring (up to 256 dots!)
    test word [mb], 2
    jz .no_trail
    mov bx, [trail_cnt]
    and bx, 255
    shl bx, 2
    mov ax, [mx]
    mov [bx + trails], ax
    mov ax, [my]
    mov [bx + trails + 2], ax
    inc word [trail_cnt]
.no_trail:

    ; 4. Move bouncing neon target + update laser bolt
    mov ax, [tgt_x]
    add ax, [tgt_vx]
    cmp ax, 16
    jg short .tx1
    neg word [tgt_vx]
    mov ax, 16
.tx1:
    cmp ax, 303
    jl short .tx2
    neg word [tgt_vx]
    mov ax, 303
.tx2:
    mov [tgt_x], ax

    mov ax, [tgt_y]
    add ax, [tgt_vy]
    cmp ax, 28
    jg short .ty1
    neg word [tgt_vy]
    mov ax, 28
.ty1:
    cmp ax, 184
    jl short .ty2
    neg word [tgt_vy]
    mov ax, 184
.ty2:
    mov [tgt_y], ax

    ; Move laser bolt upward & check target collision!
    cmp byte [bolt_on], 0
    je .bolt_done
    sub word [bolt_y], 6
    cmp word [bolt_y], 18
    jg short .b_chk
    mov byte [bolt_on], 0
    jmp .bolt_done
.b_chk:
    mov ax, [bolt_x]
    sub ax, [tgt_x]
    jns short .bdx
    neg ax
.bdx:
    cmp ax, 12
    ja .bolt_done
    mov ax, [bolt_y]
    sub ax, [tgt_y]
    jns short .bdy
    neg ax
.bdy:
    cmp ax, 12
    ja .bolt_done
    mov byte [bolt_on], 0
    call on_target_hit
.bolt_done:

    ; Decay hit flash & SFX timer
    cmp byte [flash_t], 0
    je short .fl_ok
    dec byte [flash_t]
.fl_ok:
    cmp byte [sfx_t], 0
    je short .sf_ok
    dec byte [sfx_t]
    jnz short .sf_ok
    mov al, 0xB0
    xor ah, ah
    call opl_wr
.sf_ok:

    ; ========================================================================
    ; RENDER CRISP 320x200 MODE 13h FRAME
    ; ========================================================================
    mov ax, 0xA000
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, 32000
    rep stosw

    ; Subtle 32px CRT grid (color 1)
    mov dx, 32
.gh_loop:
    mov ax, dx
    imul ax, 320
    mov di, ax
    mov ax, 0x0101
    mov cx, 160
    rep stosw
    add dx, 32
    cmp dx, 200
    jb .gh_loop

    ; Smooth 60 FPS frame-pacing ticker bar along y=198 (visual jitter detector!)
    mov ax, [fcount]
    shl ax, 2
    xor dx, dx
    mov bx, 312
    div bx                      ; DX = 0..311
    mov di, 63360
    add di, dx
    mov ax, 0x0505
    mov cx, 4
    rep stosw

    ; Draw persistent right-click paint trails (color 7)
    mov cx, [trail_cnt]
    cmp cx, 256
    jbe short .tr_ok
    mov cx, 256
.tr_ok:
    jcxz .tr_done
    xor bx, bx
.tr_loop:
    mov ax, [bx + trails + 2]
    cmp ax, 198
    jae short .tr_nxt
    imul ax, 320
    add ax, [bx + trails]
    mov di, ax
    mov byte [es:di], 7
    mov byte [es:di+1], 7
    mov byte [es:di+320], 7
    mov byte [es:di+321], 7
.tr_nxt:
    add bx, 4
    loop .tr_loop
.tr_done:

    ; Draw bouncing neon target box (16x16, flashes green on hit!)
    mov dl, 3
    cmp byte [flash_t], 0
    je short .tg_c
    mov dl, 5
.tg_c:
    mov ax, [tgt_y]
    sub ax, 8
    mov bx, [tgt_x]
    sub bx, 8
    mov cx, 16
    mov si, 16
    call draw_box

    ; Draw inner target bullseye
    mov ax, [tgt_y]
    sub ax, 3
    mov bx, [tgt_x]
    sub bx, 3
    mov cx, 6
    mov si, 6
    mov dl, 6
    call draw_box

    ; Draw player pixel starfighter (cyan + gold wings!)
    mov ax, [ship_y]
    sub ax, 5
    mov bx, [ship_x]
    sub bx, 2
    mov cx, 5
    mov si, 10
    mov dl, 2
    call draw_box
    mov ax, [ship_y]
    mov bx, [ship_x]
    sub bx, 8
    mov cx, 17
    mov si, 4
    mov dl, 4
    call draw_box

    ; Draw laser bolt if active
    cmp byte [bolt_on], 0
    je short .no_bdraw
    mov ax, [bolt_y]
    mov bx, [bolt_x]
    mov cx, 2
    mov si, 8
    mov dl, 4
    call draw_box
.no_bdraw:

    ; Draw crisp pixel crosshair at DOS Mouse (mx, my)
    mov ax, [my]
    imul ax, 320
    add ax, [mx]
    mov di, ax
    mov dl, 6
    test word [mb], 1
    jz short .ch_c
    mov dl, 5
.ch_c:
    cmp word [mx], 5
    jb short .ch_v
    cmp word [mx], 314
    ja short .ch_v
    mov [es:di-5], dl
    mov [es:di-4], dl
    mov [es:di-3], dl
    mov [es:di+3], dl
    mov [es:di+4], dl
    mov [es:di+5], dl
.ch_v:
    cmp word [my], 5
    jb short .ch_done
    cmp word [my], 194
    ja short .ch_done
    mov [es:di-1600], dl
    mov [es:di-1280], dl
    mov [es:di-960], dl
    mov [es:di+960], dl
    mov [es:di+1280], dl
    mov [es:di+1600], dl
.ch_done:

    ; Draw top HUD bar (y=0..15) with live HITS & Key/Mouse indicators
    xor di, di
    mov ax, 0x0101
    mov cx, 2560                ; 16 rows * 320 / 2
    rep stosw
    mov si, hud_txt
    mov di, 1284                ; y=4, x=4
    mov dl, 6
    call draw_str_1x
    ; Print 2-digit hits count at x=60, y=4
    mov ax, [hits]
    xor dx, dx
    mov bx, 10
    div bx                      ; AL=tens, DL=ones
    add al, '0'
    mov [hits_buf], al
    add dl, '0'
    mov [hits_buf+1], dl
    mov si, hits_buf
    mov di, 1324                ; y=4, x=44 (clean gap before WASD!)
    mov dl, 5
    call draw_str_1x

    ; Live held-key status lamps (U D L R SP L-BTN R-BTN) at right side of HUD!
    mov dl, 2
    cmp byte [k_up], 0
    je short .lu
    mov ax, 4
    mov bx, 232
    mov cx, 8
    mov si, 8
    call draw_box
.lu:
    cmp byte [k_dn], 0
    je short .ld
    mov ax, 4
    mov bx, 244
    mov cx, 8
    mov si, 8
    call draw_box
.ld:
    cmp byte [k_lt], 0
    je short .ll
    mov ax, 4
    mov bx, 256
    mov cx, 8
    mov si, 8
    call draw_box
.ll:
    cmp byte [k_rt], 0
    je short .lr
    mov ax, 4
    mov bx, 268
    mov cx, 8
    mov si, 8
    call draw_box
.lr:
    mov dl, 4
    cmp byte [k_sp], 0
    je short .lsp
    mov ax, 4
    mov bx, 280
    mov cx, 8
    mov si, 8
    call draw_box
.lsp:
    mov dl, 5
    test word [mb], 1
    jz short .lmb
    mov ax, 4
    mov bx, 294
    mov cx, 8
    mov si, 8
    call draw_box
.lmb:
    mov dl, 7
    test word [mb], 2
    jz short .rmb
    mov ax, 4
    mov bx, 306
    mov cx, 8
    mov si, 8
    call draw_box
.rmb:
    jmp main_loop

done_exit:
    mov al, 0xB0
    xor ah, ah
    call opl_wr
    mov ax, 0x0003
    int 0x10
    mov ax, 0x4C00
    int 0x21

; ---- Helper routines ----
on_target_hit:
    inc word [hits]
    mov byte [flash_t], 10
    mov si, 869                 ; Bright victory chime!
    call play_sfx
    ; Bounce target to new position using simple PRNG
    mov ax, [rng]
    imul ax, 25173
    add ax, 13849
    mov [rng], ax
    xor dx, dx
    mov bx, 260
    div bx
    add dx, 30
    mov [tgt_x], dx
    mov ax, [rng]
    imul ax, 25173
    add ax, 13849
    mov [rng], ax
    xor dx, dx
    mov bx, 130
    div bx
    add dx, 36
    mov [tgt_y], dx
    ret

opl_wr:
    push dx
    mov dx, 0x388
    out dx, al
    inc dx
    mov al, ah
    out dx, al
    pop dx
    ret

play_sfx:
    push ax
    push dx
    mov al, 0x40
    mov ah, 0x86
    call opl_wr
    mov dx, si
    mov al, 0xA0
    mov ah, dl
    call opl_wr
    mov al, 0xB0
    mov ah, 0x30
    or ah, dh
    call opl_wr
    mov byte [sfx_t], 6
    pop dx
    pop ax
    ret

; draw_box: AX=y, BX=x, CX=w, SI=h, DL=color
draw_box:
    push ax
    push bx
    push cx
    push dx
    push si
    push di
    imul ax, 320
    add ax, bx
    mov di, ax
.by:
    push cx
    push di
    mov al, dl
    rep stosb
    pop di
    pop cx
    add di, 320
    dec si
    jnz .by
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    ret

draw_str_1x:
    push ax
    push bx
    push cx
    push dx
    push si
    push di
.ch_loop:
    lodsb
    or al, al
    jz .done
    push si
    push di
    xor ah, ah
    shl ax, 3
    add ax, 0xFA6E
    mov si, ax
    push ds
    mov ax, 0xF000
    mov ds, ax
    mov cx, 8
.row_loop:
    lodsb
    mov ah, al
    mov bx, 8
.col_loop:
    test ah, 0x80
    jz short .skip_px
    mov [es:di], dl
.skip_px:
    shl ah, 1
    inc di
    dec bx
    jnz .col_loop
    add di, 312
    loop .row_loop
    pop ds
    pop di
    pop si
    add di, 8
    jmp .ch_loop
.done:
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    ret

; ---- State ----
fcount:    dw 0
hits:      dw 0
flash_t:   db 0
sfx_t:     db 0
rng:       dw 0x1994
ship_x:    dw 160
ship_y:    dw 168
tgt_x:     dw 160
tgt_y:     dw 72
tgt_vx:    dw 2
tgt_vy:    dw 1
bolt_on:   db 0
bolt_x:    dw 0
bolt_y:    dw 0
mx:        dw 160
my:        dw 100
mb:        dw 0
prev_l:    db 0
k_up:      db 0
k_dn:      db 0
k_lt:      db 0
k_rt:      db 0
k_sp:      db 0
hud_txt:   db "HITS:    WASD/SPC+CLK", 0
hits_buf:  db "00", 0
trail_cnt: dw 0
trails:    times 512 dw 0
