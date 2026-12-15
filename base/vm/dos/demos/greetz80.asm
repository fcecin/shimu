; greetz80.asm — Classic 80x25 DOS Text-Mode NFO (.COM)
; Assemble: shimu base/vm/dos/asm86.shimu base/vm/dos/demos/greetz80.asm -o base/vm/dos/demos/greetz80.com

org 0x100

start:
    mov ah, 0x09
    mov dx, banner
    int 0x21

    ; Color header rows directly in 0xB800:0000
    mov ax, 0xB800
    mov es, ax
    mov di, 1
    mov cx, 80
.top_attr:
    mov byte [es:di], 0x1F
    add di, 2
    loop .top_attr

    mov di, 161
    mov cx, 80
.sub_attr:
    mov byte [es:di], 0x0B
    add di, 2
    loop .sub_attr

    mov ax, 0x4C00
    int 0x21

banner:
    db "  ============================================================================  ", 13, 10
    db "  S O L S T I C E   //   S H I M U                                              ", 13, 10
    db 13, 10
    db "  code & music : shimu                                                          ", 13, 10
    db "  requirements : 80186+, vga mode 13h, adlib fm                                 ", 13, 10
    db "  run          : dos.shimu solstice.com                                         ", 13, 10
    db "$"
