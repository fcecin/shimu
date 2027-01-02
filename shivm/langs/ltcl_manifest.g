# langs/ltcl_manifest.g — Static Toolchain Manifest Extractor compiled by peg.svm!
# Parses the exact header declarations (`needs`, `passive`, `import`) from any .ltcl file
# and emits a runnable shivm program that prints ONLY the static manifest — zero body execution,
# zero hardcoded C comment scrapers!

start   = ws {  JMP lrt_start\nfn_main:\n CALL lrt_enter\n@C}
          *decl rest { PUSH 0 CALL lrt_leave\n RET\n} !. ;

decl    = 'needs' hsp1 decl_val nl   { PUSH 110 PUSH 1 SYS DROP PUSH 101 PUSH 1 SYS DROP PUSH 101 PUSH 1 SYS DROP PUSH 100 PUSH 1 SYS DROP PUSH 115 PUSH 1 SYS DROP PUSH 58 PUSH 1 SYS DROP PUSH 32 PUSH 1 SYS DROP @V PUSH 10 PUSH 1 SYS DROP\n}
        / 'passive' hsp1 decl_val nl { PUSH 112 PUSH 1 SYS DROP PUSH 97 PUSH 1 SYS DROP PUSH 115 PUSH 1 SYS DROP PUSH 115 PUSH 1 SYS DROP PUSH 105 PUSH 1 SYS DROP PUSH 118 PUSH 1 SYS DROP PUSH 101 PUSH 1 SYS DROP PUSH 58 PUSH 1 SYS DROP PUSH 32 PUSH 1 SYS DROP @V PUSH 10 PUSH 1 SYS DROP\n}
        / 'import' hsp1 decl_val nl  { PUSH 105 PUSH 1 SYS DROP PUSH 109 PUSH 1 SYS DROP PUSH 112 PUSH 1 SYS DROP PUSH 111 PUSH 1 SYS DROP PUSH 114 PUSH 1 SYS DROP PUSH 116 PUSH 1 SYS DROP PUSH 58 PUSH 1 SYS DROP PUSH 32 PUSH 1 SYS DROP @V PUSH 10 PUSH 1 SYS DROP\n} ;

decl_val = < *( ![ \t\r\n;#] . / +[ \t] ![ \t\r\n;#] . ) > ;
rest    = *( . ) ;
hsp1    = +[ \t] ;
nl      = *[ \t] ( '\r' ?'\n' / '\n' / ';' / '#' *( !'\n' . ) ?'\n' / !. ) ws ;
ws      = *( [ \t\r\n] / '#' *( !'\n' . ) ?'\n' ) ;
