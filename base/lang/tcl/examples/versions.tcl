# Tcl 8.5 vs 8.6 vs 9.0 Version Compatibility Demo
puts [format "Tcl %s (patchlevel %s) on %s" [info tclversion] [info patchlevel] $tcl_platform(engine)]

# TIP 114: leading-zero octal (010 == 8 in Tcl 8.5/8.6; 010 == 10 in Tcl 9.0!)
puts "expr {010 + 1} = [expr {010 + 1}]"

# lmap introduced in Tcl 8.6 (fails in 8.5)
if {[catch {set squares [lmap x {1 2 3 4 5} {expr {$x * $x}}]} err]} {
    puts "lmap: UNAVAILABLE ($err)"
} else {
    puts "lmap squares: $squares"
}

# lseq introduced in Tcl 9.0 (TIP 629)
if {[catch {set seq [lseq 1 5]} err]} {
    puts "lseq: UNAVAILABLE ($err)"
} else {
    puts "lseq 1..5: $seq"
}
