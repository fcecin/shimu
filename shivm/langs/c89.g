# langs/c89.g — Systems C89-subset Compiler Grammar compiled by peg.svm -> shivm/0!
# Supports: int functions, locals, if/else, while, for, return, full C operator precedence
# (||, &&, |, ^, &, ==/!=/</<=/</>, <</>>, +/-, */%, unary -/!),
# plus raw linear-memory & host I/O intrinsics (rd8/wr8/rd32/wr32/getc/putc/errc/read_file/write_file/arg/mem_size/print/exit)
# — strong enough to compile a complete shivm/0 VM written in C (shivm-inside-shivm Ouroboros)!

start   = ws {  JMP lrt_start\n} +fn_def !. ;

fn_def  = 'int' sp < ident > ws {@Cfn_$0:\n CALL lrt_enter\n}
          '(' ws ?param_list ')' ws { PUSH @N CALL lrt_store_args\n}
          block { PUSH 0 CALL lrt_leave\n RET\n} ;

param_list = param *( ',' ws param ) ;
param      = 'int' sp < ident > ws {# @D\n} ;

block   = '{' ws {@B} *stmt '}' ws {@X} ;

stmt    = 'int' sp < ident > ws { PUSH @D\n}
          ( '=' ws expr ';' ws { SWAP CALL lrt_set\n}
          / ';' ws { PUSH 0 SWAP CALL lrt_set\n} )
        / 'if' ws '(' ws expr ')' ws { JZ $1\n} stmt
          ( 'else' sp { JMP $2\n$1:\n} stmt {$2:\n} / {$1:\n} )
        / 'while' ws '(' ws {$1:\n} expr ')' ws { JZ $2\n} stmt { JMP $1\n$2:\n}
        / 'for' ws '(' ws {@B} for_init ';' ws for_loop {@X}
        / 'return' sp expr ';' ws { CALL lrt_leave\n RET\n}
        / block
        / < ident > ws '=' ws !'=' { PUSH @R\n} expr ';' ws { SWAP CALL lrt_set\n}
        / expr ';' ws { DROP\n} ;

expr    = lor ;
lor     = land ( '||' ws { DUP JZ $1\n DROP PUSH 1 JMP $2\n$1:\n DROP\n} lor { PUSH 0 EQ PUSH 0 EQ\n$2:\n} / {} ) ;
land    = bor  ( '&&' ws { DUP JZ $1\n DROP\n} land { PUSH 0 EQ PUSH 0 EQ JMP $2\n$1:\n DROP PUSH 0\n$2:\n} / {} ) ;
bor     = bxor *( '|' !'|' ws bxor { BOR\n} ) ;
bxor    = band *( '^' ws band { BXOR\n} ) ;
band    = eq   *( '&' !'&' ws eq { BAND\n} ) ;
eq      = rel  *( '==' ws rel { EQ\n}
                / '!=' ws rel { EQ PUSH 0 EQ\n} ) ;
rel     = shift *( '<=' ws shift { SWAP LT PUSH 0 EQ\n}
                 / '>=' ws shift { LT PUSH 0 EQ\n}
                 / '<' !'<' ws shift { LT\n}
                 / '>' !'>' ws shift { SWAP LT\n} ) ;
shift   = add *( '<<' ws add { SHL\n}
               / '>>' ws add { SHR\n} ) ;
add     = mul *( '+' ws mul { ADD\n}
               / '-' ws mul { SUB\n} ) ;
mul     = unary *( '*' ws unary { MUL\n}
                 / '/' ws unary { DIV\n}
                 / '%' ws unary { MOD\n} ) ;
unary   = '-' ws unary { PUSH 0 SWAP SUB\n}
        / '!' ws unary { PUSH 0 EQ\n}
        / primary ;

primary = '(' ws expr ')' ws
        / 'rd8'  ws '(' ws expr ')' ws { LD8\n}
        / 'wr8'  ws '(' ws expr ',' ws expr ')' ws { ST8 PUSH 0\n}
        / 'rd32' ws '(' ws expr ')' ws { LD32\n}
        / 'wr32' ws '(' ws expr ',' ws expr ')' ws { ST32 PUSH 0\n}
        / 'getc' ws '(' ws ')' ws { PUSH 0 SYS\n}
        / 'putc' ws '(' ws expr ')' ws { PUSH 1 SYS\n}
        / 'errc' ws '(' ws expr ')' ws { PUSH 2 SYS\n}
        / 'read_file'  ws '(' ws expr ',' ws expr ',' ws expr ',' ws expr ')' ws { PUSH 3 SYS\n}
        / 'write_file' ws '(' ws expr ',' ws expr ',' ws expr ',' ws expr ')' ws { PUSH 4 SYS\n}
        / 'arg'  ws '(' ws expr ',' ws expr ',' ws expr ')' ws { PUSH 5 SYS\n}
        / 'mem_size' ws '(' ws ')' ws { PUSH 6 SYS\n}
        / 'mem_grow' ws '(' ws expr ')' ws { PUSH 7 SYS\n}
        / 'print' ws '(' ws expr ')' ws { CALL lrt_print\n}
        / 'exit'  ws '(' ws expr ')' ws { HALT\n}
        / < ident > ws '(' ws { PUSH fn_$0 TOR\n} ?arg_list ')' ws { FROMR ICALL\n}
        / < +[0-9] > ws { PUSH $0\n}
        / '\'' < ( '\\' . / !'\'' . ) > '\'' ws { PUSH @O\n}
        / < ident > ws { PUSH @R CALL lrt_get\n} ;

for_init = 'int' sp < ident > ws { PUSH @D\n} '=' ws expr { SWAP CALL lrt_set\n}
         / < ident > ws '=' ws !'=' { PUSH @R\n} expr { SWAP CALL lrt_set\n}
         / {} ;
for_loop = {$1:\n} for_cond ';' ws { JZ $2\n} for_rest { JMP $1\n$2:\n} ;
for_cond = expr / { PUSH 1\n} ;
for_rest = { JMP $2\n$1:\n} for_step ')' ws { RET\n$2:\n} stmt { CALL $1\n} ;
for_step = < ident > ws '=' ws !'=' { PUSH @R\n} expr { SWAP CALL lrt_set\n}
         / expr { DROP\n}
         / {} ;

arg_list = expr *( ',' ws expr ) ;

ident   = !kw [a-zA-Z_] *[a-zA-Z0-9_] ;
kw      = ( 'int' / 'if' / 'else' / 'while' / 'for' / 'return' / 'rd8' / 'wr8' / 'rd32' / 'wr32'
          / 'getc' / 'putc' / 'errc' / 'read_file' / 'write_file' / 'arg' / 'mem_size' / 'mem_grow'
          / 'print' / 'exit' ) ![a-zA-Z0-9_] ;
sp      = ![a-zA-Z0-9_] ws ;
ws      = *( [ \t\r\n] / '//' *( !'\n' . ) ?'\n' ) ;
