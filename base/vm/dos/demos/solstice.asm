; ============================================================================
; solstice.asm — SOLSTICE (MS-DOS Mode 13h 4K Intro)
;
; Real-mode 16-bit MS-DOS VGA Mode 13h intro with 4-voice AdLib FM music:
;   Part 0: Midnight starfield, twilight aurora ribbons, gentle sine scroller
;   Part 1: Velvety twilight plasma with hardware VGA DAC palette drift
;   Part 2: Atmospheric glacier tunnel with depth fog
;   Part 3: Midnight embers & quiet sign-off
;
; Assemble: shimu base/vm/dos/asm86.shimu base/vm/dos/demos/solstice.asm -o base/vm/dos/demos/solstice.com
; Run:      shimu base/vm/dos/dos.shimu base/vm/dos/demos/solstice.com
; ============================================================================

org 0x100

start:
    cld
    mov ax, 0x0013              ; VGA Mode 13h (320x200x256)
    int 0x10
    xor ax, ax                  ; Init DOS Mouse driver (INT 33h)
    int 0x33

    ; Initialize 72 drifting night stars
    mov di, stars_x
    mov si, stars_y
    mov bx, stars_spd
    mov cx, 72
    mov dx, 0x3971
.init_stars:
    mov ax, dx
    imul ax, 25173
    add ax, 13849
    mov dx, ax
    push dx
    xor dx, dx
    mov bp, 320
    div bp
    mov [di], dx
    pop dx
    mov ax, dx
    imul ax, 25173
    add ax, 13849
    mov dx, ax
    push dx
    xor dx, dx
    mov bp, 194
    div bp
    add dx, 3
    mov [si], dl
    pop dx
    mov al, dl
    and al, 3
    cmp al, 0
    jne short .sp_ok
    mov al, 1
.sp_ok:
    mov [bx], al
    add di, 2
    inc si
    inc bx
    loop .init_stars

    ; Configure 4 AdLib FM voices (ports 0x388/0x389)
    mov al, 0xE0                ; Ch 0: Warm 2-op FM bell lead
    mov ah, 0
    call opl_write
    mov al, 0xE1                ; Ch 1: Soft shimmer arpeggio
    mov ah, 1
    call opl_write
    mov al, 0xE2                ; Ch 2: Deep warm saw bass
    mov ah, 2
    call opl_write
    mov al, 0xE3                ; Ch 3: Soft brush percussion
    mov ah, 3
    call opl_write

    mov byte [cur_part], 0
    mov word [part_timer], 0
    call setup_part_palette

; ============================================================================
; MAIN 60 FPS LOOP
; ============================================================================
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

    inc word [frame_cnt]
    inc word [part_timer]

    ; Read mouse (INT 33h AX=3)
    mov ax, 3
    int 0x33
    shr cx, 1
    mov [mouse_x], cx
    mov [mouse_y], dx
    mov [mouse_btn], bx

    call music_tick

    ; Keyboard poll (8042 FIFO: Esc exits, Space/Arrows skip part)
.key_drain:
    in al, 0x64
    test al, 1
    jz .key_done
    in al, 0x60
    cmp al, 1
    je exit_demo
    cmp al, 57
    je .next_part
    cmp al, 77
    je .next_part
    cmp al, 75
    je .prev_part
    jmp .key_drain

.next_part:
    mov al, [cur_part]
    inc al
    and al, 3
    mov [cur_part], al
    mov word [part_timer], 0
    call setup_part_palette
    jmp .key_drain

.prev_part:
    mov al, [cur_part]
    dec al
    and al, 3
    mov [cur_part], al
    mov word [part_timer], 0
    call setup_part_palette
    jmp .key_drain

.key_done:
    cmp word [part_timer], 540  ; ~9 seconds per part
    jb .run_part
    mov word [part_timer], 0
    mov al, [cur_part]
    inc al
    and al, 3
    mov [cur_part], al
    call setup_part_palette

.run_part:
    mov al, [cur_part]
    cmp al, 0
    je .do_p0
    cmp al, 1
    je .do_p1
    cmp al, 2
    je .do_p2
    call render_part3_embers
    jmp main_loop
.do_p0:
    call render_part0_aurora
    jmp main_loop
.do_p1:
    call render_part1_plasma
    jmp main_loop
.do_p2:
    call render_part2_tunnel
    jmp main_loop

exit_demo:
    mov al, 0xB0
    xor ah, ah
    call opl_write
    mov al, 0xB1
    xor ah, ah
    call opl_write
    mov al, 0xB2
    xor ah, ah
    call opl_write
    mov al, 0xB3
    xor ah, ah
    call opl_write
    mov ax, 0x0003
    int 0x10
    mov ax, 0x4C00
    int 0x21

; ============================================================================
; 4-VOICE ADLIB FM MUSIC ENGINE (A-minor nocturnal synth melody)
; ============================================================================
opl_write:
    push dx
    mov dx, 0x388
    out dx, al
    inc dx
    mov al, ah
    out dx, al
    pop dx
    ret

; SI = note_idx (1..12, 0=rest), BL = ch (0..3), BH = block (1..6), CL = atten|perc
trigger_voice:
    push ax
    push bx
    push si
    cmp si, 0
    je .tv_off
    mov al, 0x40
    add al, bl
    mov ah, cl
    call opl_write
    shl si, 1
    mov dx, [si + note_fnum]
    mov al, 0xA0
    add al, bl
    mov ah, dl
    call opl_write
    mov ah, bh
    shl ah, 2
    or ah, 0x20
    or ah, dh
    mov al, 0xB0
    add al, bl
    call opl_write
    pop si
    pop bx
    pop ax
    ret
.tv_off:
    mov al, 0xB0
    add al, bl
    xor ah, ah
    call opl_write
    pop si
    pop bx
    pop ax
    ret

music_tick:
    cmp byte [beat_pulse], 0
    je short .bp_ok
    dec byte [beat_pulse]
.bp_ok:
    ; Gentle shimmering chord arpeggio on Ch 1 (every 4 frames — dreamy, never harsh)
    mov ax, [frame_cnt]
    and al, 3
    jnz .skip_arp
    mov bl, [arp_phase]
    inc bl
    cmp bl, 3
    jb short .arp_ok
    xor bl, bl
.arp_ok:
    mov [arp_phase], bl
    mov al, [song_step]
    shr al, 3
    and al, 7
    mov ah, 3
    mul ah
    xor bh, bh
    add ax, bx
    mov si, ax
    movzx si, byte [si + chord_arps]
    mov bl, 1
    mov bh, 4
    mov cl, 0xBA                ; Soft background shimmer
    call trigger_voice
.skip_arp:
    dec byte [tick_div]
    jnz .music_done
    mov byte [tick_div], 9      ; ~100 BPM nocturnal pulse

    movzx bx, byte [song_step]

    ; Ch 0: Singing warm FM lead melody
    movzx si, byte [bx + pat_lead]
    cmp si, 255                 ; hold note
    je .lead_done
    push bx
    mov bl, 0
    mov bh, 4
    mov cl, 0x90
    call trigger_voice
    pop bx
.lead_done:

    ; Ch 2: Deep sustained saw bass (re-triggers gently on chord pulses)
    movzx si, byte [bx + pat_bass]
    cmp si, 255
    je .bass_done
    push bx
    mov bl, 2
    mov bh, 2
    mov cl, 0x96
    call trigger_voice
    pop bx
.bass_done:

    ; Ch 3: Soft warm downbeat pulse & quiet hi-hat tick
    mov al, [bx + pat_drum]
    cmp al, 0
    je .drum_done
    cmp al, 1
    je .drum_kick
    cmp al, 2
    je .drum_snare
    push bx
    mov si, 11
    mov bl, 3
    mov bh, 6
    mov cl, 0xB6                ; Very soft tick
    call trigger_voice
    pop bx
    jmp .drum_done
.drum_kick:
    mov byte [beat_pulse], 8
    push bx
    mov si, 1
    mov bl, 3
    mov bh, 1
    mov cl, 0x9A
    call trigger_voice
    pop bx
    jmp .drum_done
.drum_snare:
    mov byte [beat_pulse], 4
    push bx
    mov si, 6
    mov bl, 3
    mov bh, 4
    mov cl, 0xA6
    call trigger_voice
    pop bx
.drum_done:
    mov al, [song_step]
    inc al
    and al, 63
    mov [song_step], al
.music_done:
    ret

; ============================================================================
; CURATED ATMOSPHERIC VGA DAC PALETTES (PORTS 0x3C8 / 0x3C9)
; ============================================================================
setup_part_palette:
    mov ax, 0xA000
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, 32000
    rep stosw

    mov al, [cur_part]
    cmp al, 3
    je .pal_embers
    cmp al, 1
    je .pal_velvet
    cmp al, 2
    je .pal_glacier

    ; ---- Part 0 Palette: Midnight Sky + 3 Silky Aurora Ribbons + Ice Scroller ----
    mov dx, 0x3C8
    xor al, al
    out dx, al
    inc dx
    ; 0..15: Deep midnight sky gradient (#030510 -> soft starlight indigo)
    xor cx, cx
.p0_sky:
    mov al, cl
    shr al, 2
    add al, 1
    out dx, al
    mov al, cl
    shr al, 1
    add al, 2
    out dx, al
    mov al, cl
    add al, 6
    cmp al, 63
    jbe short .p0_sb
    mov al, 63
.p0_sb:
    out dx, al
    inc cl
    cmp cl, 16
    jb .p0_sky

    ; 16..47: Ribbon 1 (Deep teal -> silky aurora mint -> luminous ice)
    xor cx, cx
.p0_r1:
    mov al, cl
    shr al, 1
    add al, 4
    out dx, al
    mov al, cl
    add al, cl
    cmp al, 58
    jbe short .r1g
    mov al, 58
.r1g:
    out dx, al
    mov al, cl
    add al, 24
    cmp al, 62
    jbe short .r1b
    mov al, 62
.r1b:
    out dx, al
    inc cx
    cmp cx, 32
    jb .p0_r1

    ; 48..79: Ribbon 2 (Deep indigo -> orchid violet -> soft rose)
    xor cx, cx
.p0_r2:
    mov al, cl
    add al, 16
    cmp al, 60
    jbe short .r2r
    mov al, 60
.r2r:
    out dx, al
    mov al, cl
    shr al, 1
    add al, 8
    out dx, al
    mov al, cl
    add al, 26
    cmp al, 62
    jbe short .r2b
    mov al, 62
.r2b:
    out dx, al
    inc cx
    cmp cx, 32
    jb .p0_r2

    ; 80..111: Ribbon 3 (Deep plum -> warm rose -> pale gold)
    xor cx, cx
.p0_r3:
    mov al, cl
    add al, 24
    cmp al, 63
    jbe short .r3r
    mov al, 63
.r3r:
    out dx, al
    mov al, cl
    add al, 10
    cmp al, 54
    jbe short .r3g
    mov al, 54
.r3g:
    out dx, al
    mov al, cl
    shr al, 1
    add al, 14
    out dx, al
    inc cx
    cmp cx, 32
    jb .p0_r3

    ; 112..175: Ice-blue to warm silver gradient for scroller glyphs
    xor cx, cx
.p0_ice:
    mov al, cl
    shr al, 1
    add al, 22
    cmp al, 63
    jbe short .ir
    mov al, 63
.ir:
    out dx, al
    mov al, cl
    shr al, 1
    add al, 30
    cmp al, 63
    jbe short .ig
    mov al, 63
.ig:
    out dx, al
    mov al, 60
    out dx, al
    inc cx
    cmp cx, 64
    jb .p0_ice

    ; 253: dim silver star, 254: warm pale gold, 255: crisp starlight white
    mov dx, 0x3C8
    mov al, 253
    out dx, al
    inc dx
    mov al, 36
    out dx, al
    mov al, 42
    out dx, al
    mov al, 56
    out dx, al
    mov al, 62
    out dx, al
    mov al, 52
    out dx, al
    mov al, 34
    out dx, al
    mov al, 62
    out dx, al
    mov al, 63
    out dx, al
    mov al, 63
    out dx, al
    ret

.pal_velvet:
    call cycle_velvet_palette
    ret

.pal_glacier:
    ; ---- Part 2 Palette: Obsidian -> Deep Midnight Teal -> Glacier Cyan -> Moonlit Silver ----
    mov dx, 0x3C8
    xor al, al
    out dx, al
    xor cx, cx
.pg_loop:
    mov ax, cx
    mul ax
    shr ax, 10
    cmp al, 58
    jbe short .pgr
    mov al, 58
.pgr:
    mov dx, 0x3C9
    out dx, al
    mov ax, cx
    mov bx, 48
    mul bx
    shr ax, 8
    cmp al, 60
    jbe short .pgg
    mov al, 60
.pgg:
    mov dx, 0x3C9
    out dx, al
    mov ax, cx
    mov bx, 58
    mul bx
    shr ax, 8
    add al, 4
    cmp al, 63
    jbe short .pgb
    mov al, 63
.pgb:
    mov dx, 0x3C9
    out dx, al
    inc cx
    cmp cx, 256
    jb .pg_loop
    ret

.pal_embers:
    ; ---- Part 3 Palette: Midnight Charcoal -> Deep Burgundy -> Amber Ember -> Warm Cream ----
    mov dx, 0x3C8
    xor al, al
    out dx, al
    inc dx
    xor cx, cx
.pe_loop:
    ; R ramps smoothly 0..63 over 0..95
    mov ax, cx
    mov bx, 63
    mul bx
    mov bx, 96
    xor dx, dx
    div bx
    cmp ax, 63
    jbe short .per
    mov ax, 63
.per:
    mov dx, 0x3C9
    out dx, al
    ; G ramps softly after 72 (deep crimson shadows, golden-amber core)
    mov ax, cx
    sub ax, 72
    jae short .peg1
    xor ax, ax
.peg1:
    shr ax, 1
    cmp ax, 58
    jbe short .peg2
    mov ax, 58
.peg2:
    out dx, al
    ; B warms to soft cream only at brightest white-hot tips (>168)
    mov ax, cx
    sub ax, 168
    jae short .peb1
    xor ax, ax
.peb1:
    shr ax, 1
    cmp ax, 48
    jbe short .peb2
    mov ax, 48
.peb2:
    out dx, al
    inc cx
    cmp cx, 256
    jb .pe_loop
    ret

; ============================================================================
; ROM FONT DRAWING (F000:FA6E)
; ============================================================================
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

; draw_char_2x: AL = char, CX = X, DX = Y, BL = base ice color (112..175)
draw_char_2x:
    push ax
    push bx
    push cx
    push dx
    push si
    push di
    cmp cx, 304
    jg .c2_done
    cmp cx, 0
    jl .c2_done
    cmp dx, 182
    jg .c2_done
    cmp dx, 0
    jl .c2_done
    push ax
    mov ax, dx
    imul ax, 320
    add ax, cx
    mov di, ax
    pop ax
    xor ah, ah
    shl ax, 3
    add ax, 0xFA6E
    mov si, ax
    push ds
    mov ax, 0xF000
    mov ds, ax
    mov bh, 8
.c2_row:
    lodsb
    mov ah, al
    push cx
    mov cx, 8
.c2_col:
    test ah, 0x80
    jz short .c2_skip
    ; Subtle dark shadow + luminous ice-silver glyph!
    mov byte [es:di+322], 0
    mov [es:di], bl
    mov [es:di+1], bl
    mov [es:di+320], bl
    mov [es:di+321], bl
.c2_skip:
    shl ah, 1
    add di, 2
    loop .c2_col
    pop cx
    add di, 624
    add bl, 5                   ; Silky top-to-bottom silver sheen
    dec bh
    jnz .c2_row
    pop ds
.c2_done:
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    ret

; ============================================================================
; PART 0: MIDNIGHT SKY, 3 SILKY AURORA RIBBONS, STARFIELD & SINE SCROLLER
; ============================================================================
render_part0_aurora:
    mov ax, 0xA000
    mov es, ax

    ; 1. Deep midnight sky gradient (top darker #030510 -> subtle horizon glow)
    xor di, di
    mov dx, 0
.sky_y:
    mov ax, dx
    shr ax, 4                   ; 0..12
    mov ah, al
    mov cx, 160
    rep stosw
    inc dx
    cmp dx, 200
    jb .sky_y

    ; 2. 72 drifting parallax night stars
    mov si, stars_x
    mov di, stars_y
    mov bx, stars_spd
    mov cx, 72
.star_loop:
    mov ax, [si]
    movzx dx, byte [bx]
    sub ax, dx
    jns short .st_ok
    add ax, 319
.st_ok:
    mov [si], ax
    push bx
    push dx
    movzx bx, byte [di]
    imul bx, 320
    add bx, ax
    pop dx
    mov al, 13
    cmp dl, 2
    jb short .st_col
    mov al, 253
    cmp dl, 3
    jb short .st_col
    mov al, 255
.st_col:
    mov [es:bx], al
    pop bx
    add si, 2
    inc di
    inc bx
    loop .star_loop

    ; 3. 3 Silky Twilight Aurora Ribbons (smooth 24-scanline cosine-shaded bands!)
    mov cx, 0
.rib_loop:
    push cx
    mov ax, [frame_cnt]
    mov dx, cx
    shl dx, 6                   ; phase spacing 64
    add ax, dx
    mov bx, [mouse_y]
    shr bx, 1
    add ax, bx
    and ax, 255
    mov bx, ax
    movzx ax, byte [bx + sintab]
    shr ax, 2                   ; 0..63
    add ax, 52                  ; graceful mid-sky arc (y = 52..115)
    imul ax, 320
    mov di, ax

    ; Base palette bank: 16 (aurora teal), 48 (orchid violet), 80 (warm rose-gold)
    mov bx, cx
    shl bx, 5
    add bx, 16

    mov si, 0
.rib_scan:
    mov al, bl
    add al, [si + rib_shade]
    mov ah, al
    push cx
    mov cx, 160
    rep stosw
    pop cx
    inc si
    cmp si, 24
    jb .rib_scan
    pop cx
    inc cx
    cmp cx, 3
    jb .rib_loop

    ; 4. Understated, crisp centered title: S O L S T I C E  /  s h i m u
    mov si, str_title
    mov di, 5860                ; y=18, x=100 (15 chars * 8 = 120px, dead center!)
    mov dl, 255
    call draw_str_1x
    mov si, str_by
    mov di, 10684               ; y=33, x=124 (9 chars * 8 = 72px, dead center!)
    mov dl, 254
    call draw_str_1x

    ; 5. Graceful 2x Moonlit Ice-Silver Sine-Wave Scroller
    mov ax, [frame_cnt]
    shl ax, 1
    mov dx, ax
    shr dx, 4
    mov cx, ax
    and cx, 15
    neg cx
    mov bp, 21
.scr_loop:
    push dx
    mov ax, dx
    xor dx, dx
    mov bx, SCROLL_LEN
    div bx
    mov si, dx
    mov al, [si + scroll_msg]
    mov bx, [frame_cnt]
    shl bx, 1
    add bx, cx
    and bx, 255
    movzx dx, byte [bx + sintab]
    shr dx, 3                   ; gentle 0..31 wave amplitude
    add dx, 146
    mov bl, 120                 ; clean moonlit ice-to-silver vertical sheen
    call draw_char_2x
    pop dx
    inc dx
    add cx, 16
    dec bp
    jnz .scr_loop
    ret

; ============================================================================
; PART 1: VELVETY TWILIGHT PLASMA (INDIGO / VIOLET / CORAL / PEACH)
; ============================================================================
cycle_velvet_palette:
    mov dx, 0x3C8
    xor al, al
    out dx, al
    mov si, [frame_cnt]
    xor cx, cx
.vp_loop:
    ; Deep twilight velvet palette: midnight obsidian -> royal indigo -> orchid -> warm rose -> pale gold
    ; R: quadratic curve 2..62 (deep dark troughs, radiant rose/gold crests!)
    mov bx, cx
    add bx, si
    and bx, 255
    movzx ax, byte [bx + sintab]
    mul ax
    shr ax, 10                  ; 0..63 smooth velvet curve
    cmp al, 60
    jbe short .vpr
    mov al, 60
.vpr:
    add al, 2
    mov dx, 0x3C9
    out dx, al
    ; G: phased +28 quadratic curve 2..48 (warm peach/gold highlights, zero garish green)
    mov bx, cx
    add bx, si
    add bx, 28
    and bx, 255
    movzx ax, byte [bx + sintab]
    mul ax
    shr ax, 10                  ; 0..63
    mov bx, 46
    mul bx
    shr ax, 6                   ; 0..46
    add al, 2
    mov dx, 0x3C9
    out dx, al
    ; B: phased +64 smooth 8..63 (lush midnight indigo troughs -> moonlit orchid/cream peaks)
    mov bx, cx
    add bx, si
    add bx, 64
    and bx, 255
    movzx ax, byte [bx + sintab]
    mov bx, 54
    mul bx
    shr ax, 8
    add al, 8
    mov dx, 0x3C9
    out dx, al
    inc cx
    cmp cx, 256
    jb .vp_loop
    ret

render_part1_plasma:
    call cycle_velvet_palette
    mov ax, 0xA000
    mov es, ax
    xor di, di

    mov ax, [frame_cnt]
    shl ax, 1
    mov [tmp_t1], al
    shr ax, 1
    mov [tmp_t2], al

    mov bp, 0                   ; y = 0..99 (2x2 smooth blocks)
.py_loop:
    ; Term Y1: 3*y + t1 + mouse_y
    mov ax, bp
    add ax, bp
    add ax, bp
    add al, [tmp_t1]
    mov bl, [mouse_y]
    shr bl, 1
    add al, bl
    xor bh, bh
    mov bl, al
    mov dl, [bx + sintab]

    ; Term Y2: 4*y - t2
    mov ax, bp
    shl ax, 2
    sub al, [tmp_t2]
    mov bl, al
    mov dh, [bx + sintab]

    mov cl, [tmp_t1]
    mov al, [mouse_x]
    shr al, 1
    add cl, al
    mov si, 0
.px_loop:
    ; Term X1: 3*x + t2
    mov ax, si
    add ax, si
    add ax, si
    add al, [tmp_t2]
    mov bl, al
    mov al, [bx + sintab]
    shr al, 2                   ; 0..63 (4 smooth terms -> sum 0..252, ZERO wrap seams!)

    ; Term XY: 2*(x + y) + t1 + mouse_x
    mov bx, si
    add bx, bp
    shl bx, 1
    add bl, cl
    xor bh, bh
    mov ah, [bx + sintab]
    shr ah, 2                   ; 0..63
    add al, ah

    mov ah, dl
    shr ah, 2                   ; 0..63
    add al, ah
    mov ah, dh
    shr ah, 2                   ; 0..63
    add al, ah

    mov ah, al
    mov [es:di], ax
    mov [es:di+320], ax
    add di, 2
    inc si
    cmp si, 160
    jb .px_loop
    add di, 320
    inc bp
    cmp bp, 100
    jb .py_loop
    ret

; ============================================================================
; PART 2: ATMOSPHERIC GLACIER TUNNEL WITH DISTANCE FOG
; ============================================================================
render_part2_tunnel:
    mov ax, 0xA000
    mov es, ax
    xor di, di

    ; Gentle mouse-steered vanishing point
    mov ax, [mouse_x]
    shr ax, 1
    cmp ax, 24
    jae short .vx1
    mov ax, 24
.vx1:
    cmp ax, 136
    jbe short .vx2
    mov ax, 136
.vx2:
    mov [tun_cx], ax

    mov ax, [mouse_y]
    shr ax, 1
    cmp ax, 18
    jae short .vy1
    mov ax, 18
.vy1:
    cmp ax, 82
    jbe short .vy2
    mov ax, 82
.vy2:
    mov [tun_cy], ax

    mov ax, [frame_cnt]
    shl ax, 1
    add ax, [frame_cnt]         ; smooth 3px/frame glide forward
    mov [tmp_t1], al
    mov al, [beat_pulse]
    shl al, 1
    mov [tmp_t2], al

    mov bp, 0
.ty_loop:
    mov ax, bp
    sub ax, [tun_cy]
    mov [tun_dy], ax
    jns short .ady_ok
    neg ax
.ady_ok:
    mov [tun_ady], ax

    mov si, 0
.tx_loop:
    mov ax, si
    sub ax, [tun_cx]
    mov cx, ax
    jns short .adx_ok
    neg ax
.adx_ok:
    mov bx, [tun_ady]
    push ax
    push bx
    ; Seamless continuous 0..255 atan2(dy, dx):
    ; First compute first-quadrant angle 0..63:
    ;   if adx >= ady: ang = (ady * 32) / adx        (0..31)
    ;   else:          ang = 63 - (adx * 32) / ady   (32..63)
    cmp ax, bx
    jae short .ang_xdom
    shl ax, 5
    or bx, bx
    jz short .ang_z
    xor dx, dx
    div bx
    mov dl, 63
    sub dl, al
    mov al, dl
    jmp short .ang_quad
.ang_xdom:
    or ax, ax
    jz short .ang_z
    push ax
    mov ax, bx
    shl ax, 5
    pop bx
    xor dx, dx
    div bx
    jmp short .ang_quad
.ang_z:
    xor al, al
.ang_quad:
    ; Map Q0 (0..63) continuously around all 4 quadrants (0..255)
    test word [tun_dy], 0x8000
    jnz short .q_neg_y
    test cx, cx
    jns short .q_done           ; Q0: dx>=0, dy>=0 -> ang (0..63)
    mov dl, 127
    sub dl, al
    mov al, dl                  ; Q1: dx<0,  dy>=0 -> 127 - ang (64..127)
    jmp short .q_done
.q_neg_y:
    test cx, cx
    js short .q_q2
    mov dl, 255
    sub dl, al
    mov al, dl                  ; Q3: dx>=0, dy<0 -> 255 - ang (192..255)
    jmp short .q_done
.q_q2:
    add al, 128                 ; Q2: dx<0,  dy<0 -> 128 + ang (128..191)
.q_done:
    mov dl, al
    pop bx
    pop ax

    ; Radial distance (fast octagonal Euclidean approx: max + min/2)
    cmp ax, bx
    jae short .d_max
    xchg ax, bx
.d_max:
    shr bx, 1
    add bx, ax
    inc bx
    cmp bx, 127
    jbe short .d_cl
    mov bx, 127
.d_cl:
    ; Depth u = inv_tab[dist]*8 + zoom_t (sweeping perspective rings!)
    mov al, [bx + inv_tab]
    mov ah, al
    shl al, 3
    add al, [tmp_t1]
    ; Graceful spiral vortex twist: angle + depth_twist + rotation
    add dl, ah
    add dl, [frame_cnt]
    ; Luminous crystalline rings + 6 spiral flutes (full 0..255 dynamic range!)
    push bx
    movzx bx, al
    mov al, [bx + sintab]
    shr al, 1                   ; 0..127 luminous depth rings
    mov ah, al
    shr ah, 2                   ; +0..31 -> 0..158
    add al, ah
    movzx bx, dl
    add bl, dl                  ; 2*v
    add bl, dl                  ; 3*v
    shl bl, 1                   ; 6*v -> 6 seamless twisting glacier flutes!
    mov ah, [bx + sintab]
    shr ah, 1                   ; 0..127
    mov cl, ah
    shr cl, 2
    sub ah, cl                  ; 0..95 crisp flute highlights
    add al, ah                  ; 0..253!
    pop bx

    ; Atmospheric depth fog: deep midnight core -> radiant glacier walls!
    mov cx, bx
    shl cx, 2
    add cx, bx                  ; dist * 5
    cmp cx, 255
    jbe short .fog_ok
    mov cx, 255
.fog_ok:
    xor ah, ah
    mul cl
    shr ax, 8
    add al, [tmp_t2]            ; gentle beat shimmer
    jnc short .t_col
    mov al, 255
.t_col:
    cmp bx, 5
    ja short .t_vis
    xor al, al
.t_vis:
    mov ah, al
    mov [es:di], ax
    mov [es:di+320], ax
    add di, 2
    inc si
    cmp si, 160
    jb .tx_loop
    add di, 320
    inc bp
    cmp bp, 100
    jb .ty_loop
    ret

; ============================================================================
; PART 3: MIDNIGHT EMBERS & QUIET SIGN-OFF
; ============================================================================
render_part3_embers:
    mov ax, 0xA000
    mov es, ax

    ; Organic flickering bottom coals
    mov di, 63360
    mov cx, 640
    mov bp, [rng_seed]
.f_seed:
    mov ax, bp
    imul ax, 25173
    add ax, 13849
    mov bp, ax
    mov al, ah
    test al, 0x40
    jnz short .f_hot
    and al, 0x4F
    jmp short .f_put
.f_hot:
    or al, 0xD0
.f_put:
    mov [es:di], al
    inc di
    loop .f_seed
    mov [rng_seed], bp

    ; Interactive ember sparks when left mouse button is held in lower region
    test word [mouse_btn], 1
    jz .f_nomouse
    mov cx, [mouse_x]
    mov dx, [mouse_y]
    cmp dx, 193
    jae .f_nomouse
    cmp dx, 76
    jbe .f_nomouse
    mov ax, dx
    imul ax, 320
    add ax, cx
    mov di, ax
    mov al, 250
    mov [es:di], al
    mov [es:di+1], al
    mov [es:di+320], al
    mov [es:di+321], al
    mov [es:di-2], al
    mov [es:di+2], al
    mov [es:di-320], al
    mov [es:di+640], al
.f_nomouse:

    ; Propagate flames upward ONLY across lower rows (y=58..197 -> offset 18560..63359)
    ; leaving a clean velvety night sky above y=58 for the crisp sign-off!
    mov di, 18560
    mov cx, 44800
.f_burn:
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
    jz short .f_cool
    test di, 1
    jz short .f_cool
    dec al
.f_cool:
    mov [es:di], al
    inc di
    loop .f_burn

    ; Clean dark night sky for top 58 rows
    xor di, di
    xor ax, ax
    mov cx, 9280                ; 58 * 320 / 2
    rep stosw

    ; Quiet, crisp, understated sign-off floating above the embers
    mov si, str_title
    mov di, 6820                ; y=21, x=100
    mov dl, 250
    call draw_str_1x
    mov si, str_by
    mov di, 11636               ; y=36, x=116
    mov dl, 160
    call draw_str_1x
    ret

; ============================================================================
; DATA TABLES
; ============================================================================
frame_cnt:  dw 0
part_timer: dw 0
cur_part:   db 0
beat_pulse: db 0
tick_div:   db 1
song_step:  db 0
arp_phase:  db 0
mouse_x:    dw 160
mouse_y:    dw 100
mouse_btn:  dw 0
rng_seed:   dw 0x5A3C
tmp_t1:     db 0
tmp_t2:     db 0
tun_cx:     dw 80
tun_cy:     dw 50
tun_dy:     dw 0
tun_ady:    dw 0

; 24-scanline silky cosine ribbon shading (0..31..0)
rib_shade:
    db 0, 2, 5, 9, 13, 18, 22, 26, 29, 30, 31, 31
    db 31, 31, 30, 29, 26, 22, 18, 13, 9, 5, 2, 0

; OPL2 F-Num table (A..E+)
note_fnum:
    dw 0, 290, 325, 345, 387, 434, 460, 517, 580, 651, 690, 774, 869

; 8-bar progression: Am -> F -> C -> G -> Dm -> Am -> F -> E
chord_arps:
    db 1, 3, 5      ; Am
    db 6, 8, 10     ; F
    db 3, 5, 7      ; C
    db 7, 9, 11     ; G
    db 4, 6, 8      ; Dm
    db 1, 3, 5      ; Am
    db 6, 8, 10     ; F
    db 5, 7, 9      ; Em

; Haunting, breathing nocturnal lead melody (255 = sustain, 0 = rest)
pat_lead:
    db 8, 255, 255, 10, 12, 255, 10, 8,     6, 255, 255, 8, 10, 255, 8, 255
    db 10, 255, 255, 12, 11, 255, 10, 8,    7, 255, 255, 9, 11, 255, 255, 0
    db 11, 255, 10, 8, 11, 255, 10, 255,    8, 255, 12, 255, 10, 255, 8, 255
    db 10, 255, 8, 6, 8, 255, 10, 255,      9, 255, 255, 7, 5, 255, 255, 0

; Grounded nocturnal bassline (255 = hold)
pat_bass:
    db 1, 255, 255, 255, 1, 255, 8, 255,    6, 255, 255, 255, 6, 255, 6, 255
    db 3, 255, 255, 255, 3, 255, 3, 255,    7, 255, 255, 255, 7, 255, 7, 255
    db 4, 255, 255, 255, 4, 255, 4, 255,    1, 255, 255, 255, 1, 255, 8, 255
    db 6, 255, 255, 255, 6, 255, 6, 255,    5, 255, 255, 255, 5, 255, 5, 255

; Subtle pulse percussion (1=soft kick, 2=soft snare, 3=light tick)
pat_drum:
    db 1, 0, 3, 0, 2, 0, 3, 0,  1, 0, 3, 0, 2, 0, 3, 0
    db 1, 0, 3, 0, 2, 0, 3, 0,  1, 0, 3, 0, 2, 0, 3, 3
    db 1, 0, 3, 0, 2, 0, 3, 0,  1, 0, 3, 0, 2, 0, 3, 0
    db 1, 0, 3, 0, 2, 0, 3, 0,  1, 0, 2, 0, 2, 0, 3, 0

; Exact period-256 cosine table (0..255, seamless wrap 255->0)
sintab:
    db 255,255,255,255,254,254,254,253,253,252,251,250,250,249,248,246
    db 245,244,243,241,240,238,237,235,234,232,230,228,226,224,222,220
    db 218,215,213,211,208,206,203,201,198,196,193,190,188,185,182,179
    db 176,173,170,167,165,162,158,155,152,149,146,143,140,137,134,131
    db 128,124,121,118,115,112,109,106,103,100, 97, 93, 90, 88, 85, 82
    db  79, 76, 73, 70, 67, 65, 62, 59, 57, 54, 52, 49, 47, 44, 42, 40
    db  37, 35, 33, 31, 29, 27, 25, 23, 21, 20, 18, 17, 15, 14, 12, 11
    db  10,  9,  7,  6,  5,  5,  4,  3,  2,  2,  1,  1,  1,  0,  0,  0
    db   0,  0,  0,  0,  1,  1,  1,  2,  2,  3,  4,  5,  5,  6,  7,  9
    db  10, 11, 12, 14, 15, 17, 18, 20, 21, 23, 25, 27, 29, 31, 33, 35
    db  37, 40, 42, 44, 47, 49, 52, 54, 57, 59, 62, 65, 67, 70, 73, 76
    db  79, 82, 85, 88, 90, 93, 97,100,103,106,109,112,115,118,121,124
    db 127,131,134,137,140,143,146,149,152,155,158,162,165,167,170,173
    db 176,179,182,185,188,190,193,196,198,201,203,206,208,211,213,215
    db 218,220,222,224,226,228,230,232,234,235,237,238,240,241,243,244
    db 245,246,248,249,250,250,251,252,253,253,254,254,254,255,255,255

; 128-byte reciprocal table for perspective tunnel depth
inv_tab:
    db 255,255,255,255,255,204,170,146,128,113,102, 93, 85, 78, 73, 68
    db  64, 60, 56, 53, 51, 48, 46, 44, 42, 40, 39, 37, 36, 35, 34, 33
    db  32, 31, 30, 29, 28, 27, 26, 26, 25, 24, 24, 23, 23, 22, 22, 21
    db  21, 20, 20, 20, 19, 19, 18, 18, 18, 17, 17, 17, 17, 16, 16, 16
    db  16, 15, 15, 15, 15, 14, 14, 14, 14, 14, 13, 13, 13, 13, 13, 12
    db  12, 12, 12, 12, 12, 12, 11, 11, 11, 11, 11, 11, 11, 11, 10, 10
    db  10, 10, 10, 10, 10, 10, 10,  9,  9,  9,  9,  9,  9,  9,  9,  9
    db   9,  9,  9,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8

str_title: db "S O L S T I C E", 0
str_by:    db "s h i m u", 0

SCROLL_LEN equ 234
scroll_msg:
    db "        solstice  ...  a quiet winter intro by shimu  ...  "
    db "four voices of fm and a glowing crt in midnight silence  ...  "
    db "greetings to the late night coders, the pixel pushers, and everyone "
    db "still watching the stars drift past  ...     "

stars_x:   times 72 dw 0
stars_y:   times 72 db 0
stars_spd: times 72 db 1
