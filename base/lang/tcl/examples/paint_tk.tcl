# Classic 1995 Tcl/Tk Interactive Paint — Live on shimu/Tcl/Tk
#
# Run live on Wayland / X11 / macOS Cocoa / Windows Win32 / Web / SSH TTY:
#   shimu base/lang/tcl/wish.shimu base/lang/tcl/examples/paint_tk.tcl
#   shimu base/lang/tcl/wish.shimu --backend tty base/lang/tcl/examples/paint_tk.tcl
#   shimu base/lang/tcl/wish.shimu --backend web base/lang/tcl/examples/paint_tk.tcl

package require Tk

wm title . "Tcl/Tk 8.6 Paint — shimu/Tcl/Tk"

set color "#1a4d8f"
set brush 6
set strokes 0
set last_x -1
set last_y -1
set status "Drag on canvas to paint | Color: #1a4d8f | Size: 6"

proc update_status {} {
    global color brush strokes status
    set status "Strokes: $strokes | Color: $color | Size: $brush"
}

proc set_color {c} {
    global color
    set color $c
    update_status
}

proc on_brush {val} {
    global brush
    set brush $val
    update_status
}

proc paint_down {x y} {
    global color brush strokes last_x last_y
    set r [expr {$brush / 2}]
    if {$r < 1} { set r 1 }
    .c create oval [expr {$x - $r}] [expr {$y - $r}] [expr {$x + $r}] [expr {$y + $r}] -fill $color -outline $color
    set last_x $x
    set last_y $y
    incr strokes
    update_status
}

proc paint_drag {x y} {
    global color brush strokes last_x last_y
    if {$last_x >= 0 && [expr {abs($x - $last_x) + abs($y - $last_y)}] < 2} {
        return
    }
    set r [expr {$brush / 2}]
    if {$r < 1} { set r 1 }
    if {$last_x >= 0} {
        .c create line $last_x $last_y $x $y -fill $color -width $brush
    }
    if {$brush >= 4} {
        .c create oval [expr {$x - $r}] [expr {$y - $r}] [expr {$x + $r}] [expr {$y + $r}] -fill $color -outline $color
    }
    set last_x $x
    set last_y $y
    incr strokes
    update_status
}

proc paint_up {} {
    global last_x last_y
    set last_x -1
    set last_y -1
}

proc clear_canvas {} {
    global strokes last_x last_y
    .c delete all
    set strokes 0
    set last_x -1
    set last_y -1
    update_status
}

# Toolbar: 1995 beveled Motif palette buttons
frame .bar -relief groove
button .bar.blk -text "Ink"   -bg "#222222" -fg "#ffffff" -command { set_color "#222222" }
button .bar.blu -text "Blue"  -bg "#1a4d8f" -fg "#ffffff" -command { set_color "#1a4d8f" }
button .bar.red -text "Red"   -bg "#c62828" -fg "#ffffff" -command { set_color "#c62828" }
button .bar.grn -text "Green" -bg "#2e7d32" -fg "#ffffff" -command { set_color "#2e7d32" }
button .bar.gld -text "Gold"  -bg "#e6a800" -fg "#111111" -command { set_color "#e6a800" }
button .bar.ers -text "Erase" -bg "#ffffff" -fg "#111111" -command { set_color "#ffffff" }
button .bar.clr -text "Clear" -command { clear_canvas }
button .bar.q   -text "Quit"  -command { destroy . }
pack .bar.blk .bar.blu .bar.red .bar.grn .bar.gld .bar.ers .bar.clr .bar.q -side left -padx 3 -pady 3

# Brush size control row
frame .ctrl -relief flat
label .ctrl.lbl -text "Brush:"
scale .ctrl.sz -from 2 -to 20 -variable brush -command on_brush
pack .ctrl.lbl .ctrl.sz -side left -padx 4 -pady 2

# Interactive Tcl/Tk Canvas
canvas .c -width 430 -height 240 -bg "#ffffff"
.c create rectangle 10 10 420 42 -fill "#eef3fa" -outline "#1a4d8f"
.c create text 22 22 -text "Tcl/Tk Live Canvas — Click & Drag Anywhere!" -fill "#1a4d8f"

bind .c <Button-1> { paint_down %x %y }
bind .c <B1-Motion> { paint_drag %x %y }
bind .c <ButtonRelease-1> { paint_up }
bind . <Escape> { destroy . }

label .st -textvariable status

pack .bar .ctrl .c .st -padx 4 -pady 3
