# langs/lisp_tcl.g — True Multisyntax Flagship Grammar compiled by peg.svm!
# Mixes 4 distinct syntaxes cleanly in ONE source file:
#   1. Static toolchain meta-statements: needs ..., passive ..., import ...
#   2. Embedded C0 blocks:  c0 { int gcd(int a, int b) { ... } }
#   3. Pure Lisp functions: (defn fib (n) ...) and inline (...) expressions
#   4. Tcl commands & verbatim balanced blocks: proc, set, puts, if/else, while, prose { ... }

start   = ws {  JMP lrt_start\n} *decl *fn_def
          {fn_main:\n CALL lrt_enter\n@C} *tcl_stmt { PUSH 0 CALL lrt_leave\n RET\n} !. ;

# 1. Static toolchain meta-statements (NO '; @needs:' comment scraping!)
decl    = 'needs' hsp1 decl_val nl {# meta needs: $0\n}
        / 'passive' hsp1 decl_val nl {# meta passive: $0\n}
        / 'import' hsp1 decl_val nl {# meta import: $0\n} ;
decl_val = < *( ![ \t\r\n;#] . / +[ \t] ![ \t\r\n;#] . ) > ;

# 2. Functions written in Lisp (defn ...), Tcl (proc ...), OR embedded C0 (c0 { ... })!
fn_def  = '(' ws 'defn' sp < ident > ws {@Cfn_$0:\n CALL lrt_enter\n}
          '(' ws *( < ident > ws {# @D\n} ) ')' ws { PUSH @N CALL lrt_store_args\n}
          lisp_body ')' ws { CALL lrt_leave\n RET\n}
        / 'proc' hsp1 < ident > hsp1 {@Cfn_$0:\n CALL lrt_enter\n}
          '(' ws *( < ident > ws {# @D\n} ) ')' hsp { PUSH @N CALL lrt_store_args\n}
          '{' ws *tcl_stmt '}' ws { PUSH 0 CALL lrt_leave\n RET\n}
        / 'c0' hsp1 '{' ws +c0_fn '}' ws ;

# Embedded C0 inside c0 { ... }
c0_fn   = 'int' sp < c0_id > ws {@Cfn_$0:\n CALL lrt_enter\n}
          '(' ws ?c0_params ')' ws { PUSH @N CALL lrt_store_args\n}
          c0_blk { PUSH 0 CALL lrt_leave\n RET\n} ;
c0_params = c0_param *( ',' ws c0_param ) ;
c0_param  = 'int' sp < c0_id > ws {# @D\n} ;
c0_blk    = '{' ws {@B} *c0_stmt '}' ws {@X} ;
c0_stmt   = 'int' sp < c0_id > ws { PUSH @D\n} '=' ws c0_expr ';' ws { SWAP CALL lrt_set\n}
          / 'if' ws '(' ws c0_expr ')' ws { JZ $1\n} c0_stmt
            ( 'else' sp { JMP $2\n$1:\n} c0_stmt {$2:\n} / {$1:\n} )
          / 'while' ws '(' ws {$1:\n} c0_expr ')' ws { JZ $2\n} c0_stmt { JMP $1\n$2:\n}
          / 'return' sp c0_expr ';' ws { CALL lrt_leave\n RET\n}
          / c0_blk
          / < c0_id > ws '=' ws !'=' { PUSH @R\n} c0_expr ';' ws { SWAP CALL lrt_set\n}
          / c0_expr ';' ws { DROP\n} ;
c0_expr   = c0_rel *( '==' ws c0_rel { EQ\n} / '!=' ws c0_rel { EQ PUSH 0 EQ\n} ) ;
c0_rel    = c0_add *( '<=' ws c0_add { SWAP LT PUSH 0 EQ\n} / '>=' ws c0_add { LT PUSH 0 EQ\n}
                    / '<' ws c0_add { LT\n} / '>' ws c0_add { SWAP LT\n} ) ;
c0_add    = c0_mul *( '+' ws c0_mul { ADD\n} / '-' ws c0_mul { SUB\n} ) ;
c0_mul    = c0_un *( '*' ws c0_un { MUL\n} / '/' ws c0_un { DIV\n} / '%' ws c0_un { MOD\n} ) ;
c0_un     = '-' ws c0_un { PUSH 0 SWAP SUB\n} / c0_prim ;
c0_prim   = '(' ws c0_expr ')' ws
          / < c0_id > ws '(' ws { PUSH fn_$0 TOR\n} ?c0_args ')' ws { FROMR ICALL\n}
          / < +[0-9] > ws { PUSH $0\n}
          / < c0_id > ws { PUSH @R CALL lrt_get\n} ;
c0_args   = c0_expr *( ',' ws c0_expr ) ;
c0_id     = !c0_kw [a-zA-Z_] *[a-zA-Z0-9_] ;
c0_kw     = ( 'int' / 'if' / 'else' / 'while' / 'return' ) ![a-zA-Z0-9_] ;

# 3. Tcl command statements (newline or ';' terminated, zero outer parens!)
tcl_stmt = 'set' hsp1 < ident > hsp1 { PUSH @D\n} val nl { SWAP CALL lrt_set\n}
         / 'puts' hsp1 '"' < *( '\\' . / !'"' . ) > '"' nl {@P PUSH 10 PUSH 1 SYS DROP\n}
         / 'puts' hsp1 val nl { CALL lrt_print DROP\n}
         / 'prose' hsp1 '{' < raw_body > '}' ws {@V}
         / 'if' hsp1 val hsp '{' ws { JZ $1\n} *tcl_stmt '}' ws
           ( 'else' hsp1 '{' ws { JMP $2\n$1:\n} *tcl_stmt '}' ws {$2:\n} / {$1:\n} )
         / 'while' hsp1 {$1:\n} val hsp '{' ws { JZ $2\n} *tcl_stmt '}' ws { JMP $1\n$2:\n}
         / 'return' hsp1 val nl { CALL lrt_leave\n RET\n}
         / '(' ws lisp_form ')' ws { DROP\n} ;

raw_body = *( '{' raw_body '}' / !'}' . ) ;

val     = '(' ws lisp_form ')' hsp
        / '$' < ident > hsp { PUSH @R CALL lrt_get\n}
        / < ?'-' +[0-9] > hsp { PUSH $0\n} ;

# 4. Pure Lisp S-expressions
lisp_body = lisp_expr *( { DROP\n} lisp_expr ) ;
lisp_expr = '(' ws lisp_form ')' ws
          / < ?'-' +[0-9] > ws { PUSH $0\n}
          / < ident > ws { PUSH @R CALL lrt_get\n} ;

lisp_form = 'if' sp lisp_expr { JZ $1\n} lisp_expr { JMP $2\n$1:\n} lisp_expr {$2:\n}
          / 'let' sp {@B} '(' ws *( '(' ws < ident > ws { PUSH @D\n} lisp_expr { SWAP CALL lrt_set\n} ')' ws ) ')' ws lisp_body {@X}
          / 'set!' sp < ident > ws { PUSH @R\n} lisp_expr { DUP TOR SWAP CALL lrt_set FROMR\n}
          / 'do' sp lisp_body
          / 'print' sp lisp_expr { CALL lrt_print\n}
          / '+' sp lisp_expr lisp_expr { ADD\n}
          / '-' sp lisp_expr lisp_expr { SUB\n}
          / '*' sp lisp_expr lisp_expr { MUL\n}
          / '/' sp lisp_expr lisp_expr { DIV\n}
          / '%' sp lisp_expr lisp_expr { MOD\n}
          / '<' sp lisp_expr lisp_expr { LT\n}
          / '=' sp lisp_expr lisp_expr { EQ\n}
          / '>' sp lisp_expr lisp_expr { SWAP LT\n}
          / < ident > ws { PUSH fn_$0 TOR\n} *lisp_expr { FROMR ICALL\n} ;

ident   = [a-zA-Z_] *[a-zA-Z0-9_] ;
sp      = ![a-zA-Z0-9_] ws ;
hsp     = *[ \t] ;
hsp1    = +[ \t] ;
nl      = *[ \t] ( '\r' ?'\n' / '\n' / ';' / '#' *( !'\n' . ) ?'\n' / !. ) ws ;
ws      = *( [ \t\r\n] / '#' *( !'\n' . ) ?'\n' ) ;
