# langs/lisp.g — Shimu-style S-expression Lisp compiled by peg.svm -> shivm/0!
# Zero Translucent Floor: Lisp's actual parser and compiler live here as a peer grammar.

start   = ws {  JMP lrt_start\n} +top !. ;

top     = '(' ws 'defn' sp < ident > ws {@Cfn_$0:\n CALL lrt_enter\n}
          '(' ws *( < ident > ws {# @D\n} ) ')' ws { PUSH @N CALL lrt_store_args\n}
          body ')' ws { CALL lrt_leave\n RET\n} ;

body    = expr *( { DROP\n} expr ) ;

expr    = '(' ws form ')' ws
        / < ?'-' +[0-9] > ws { PUSH $0\n}
        / < ident > ws { PUSH @R CALL lrt_get\n} ;

form    = 'if' sp expr { JZ $1\n} expr { JMP $2\n$1:\n} expr {$2:\n}
        / 'let' sp {@B} '(' ws *( '(' ws < ident > ws { PUSH @D\n} expr { SWAP CALL lrt_set\n} ')' ws ) ')' ws body {@X}
        / 'set!' sp < ident > ws { PUSH @R\n} expr { DUP TOR SWAP CALL lrt_set FROMR\n}
        / 'while' sp {$1:\n} expr { JZ $2\n} body { DROP JMP $1\n$2:\n PUSH 0\n}
        / 'do' sp body
        / 'not' sp expr { PUSH 0 EQ\n}
        / 'and' sp expr { DUP JZ $1\n DROP\n} expr {$1:\n}
        / 'or' sp expr { DUP JZ $1\n JMP $2\n$1:\n DROP\n} expr {$2:\n}
        / 'rd8' sp expr { LD8\n}
        / 'wr8' sp expr expr { ST8 PUSH 0\n}
        / 'rd32' sp expr { LD32\n}
        / 'wr32' sp expr expr { ST32 PUSH 0\n}
        / 'getc' sp { PUSH 0 SYS\n}
        / 'putc' sp expr { PUSH 1 SYS\n}
        / 'read-file' sp expr expr expr expr { PUSH 3 SYS\n}
        / 'write-file' sp expr expr expr expr { PUSH 4 SYS\n}
        / 'arg' sp expr expr expr { PUSH 5 SYS\n}
        / 'mem-size' sp { PUSH 6 SYS\n}
        / 'mem-grow' sp expr { PUSH 7 SYS\n}
        / 'print' sp expr { CALL lrt_print\n}
        / 'puts' sp '"' < *( '\\' . / !'"' . ) > '"' ws {@P PUSH 10 PUSH 1 SYS DROP PUSH 0\n}
        / '+' sp expr expr { ADD\n}
        / '-' sp expr expr { SUB\n}
        / '*' sp expr expr { MUL\n}
        / '/' sp expr expr { DIV\n}
        / '%' sp expr expr { MOD\n}
        / '&' sp expr expr { BAND\n}
        / '|' sp expr expr { BOR\n}
        / '^' sp expr expr { BXOR\n}
        / '<<' sp expr expr { SHL\n}
        / '>>' sp expr expr { SHR\n}
        / '<' sp expr expr { LT\n}
        / '=' sp expr expr { EQ\n}
        / '>' sp expr expr { SWAP LT\n}
        / < ident > ws { PUSH fn_$0 TOR\n} *expr { FROMR ICALL\n} ;

ident   = !kw [a-zA-Z_] *[a-zA-Z0-9_\-!?] ;
kw      = ( 'defn' / 'if' / 'let' / 'set!' / 'while' / 'do' / 'not' / 'and' / 'or'
          / 'rd8' / 'wr8' / 'rd32' / 'wr32' / 'getc' / 'putc'
          / 'read-file' / 'write-file' / 'arg' / 'mem-size' / 'mem-grow' / 'print' / 'puts' ) ![a-zA-Z0-9_\-!?] ;
sp      = ![a-zA-Z0-9_\-!?] ws ;
ws      = *( [ \t\r\n] / ';' *( !'\n' . ) ?'\n' ) ;
