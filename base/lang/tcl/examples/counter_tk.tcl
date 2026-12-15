# Classic 1995 Tcl/Tk Counter App via shimu
package require Tk

wm title . "shimu Tcl/Tk Counter"
set count 0

label .hdr -text "John Ousterhout's Tk (1991) — Running on shimu"
label .lbl -text "Count: 0"
frame .row
button .row.inc -text "Increment (+1)" -command {
    incr count
    .lbl configure -text "Count: $count"
}
button .row.rst -text "Reset" -command {
    set count 0
    .lbl configure -text "Count: 0"
}
entry .note
.note insert 0 "Everything is a string."

canvas .c -width 360 -height 130 -bg "#f4f4ee"
.c create rectangle 14 14 346 116 -fill "#e6eef8" -outline "#1a4d8f" -width 2
.c create oval 36 32 116 98 -fill "#ffcc4d" -outline "#8f5a00" -width 2
.c create line 130 65 320 65 -fill "#1a4d8f" -width 3
.c create text 225 52 -text "Tk Canvas -> Vector SVG" -fill "#111111"

pack .hdr .lbl .row .note .c
pack .row.inc .row.rst

# Invoke the button twice right inside Tcl to prove live state updates!
.row.inc invoke
.row.inc invoke
puts "Final label text: [.lbl cget -text]"
