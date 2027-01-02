# langs/c0.g — Clean C0 Compiler Grammar compiled by peg.svm -> shivm/0!
# Compiles real C0 (int functions, locals, if/else, while, return, print, precedence)
# directly to shivm/0 bytecode — zero C compiler anywhere in the loop!

start   = ws {  JMP lrt_start\n} +fn_def !. ;

fn_def  = 'int' sp < ident > ws {@Cfn_$0:\n CALL lrt_enter\n}
          '(' ws ?param_list ')' ws { PUSH @N CALL lrt_store_args\n}
          block { PUSH 0 CALL lrt_leave\n RET\n} ;

param_list = param *( ',' ws param ) ;
param      = 'int' sp < ident > ws {# @D\n} ;

block   = '{' ws {@B} *stmt '}' ws {@X} ;

stmt    = 'int' sp < ident > ws { PUSH @D\n} '=' ws expr ';' ws { SWAP CALL lrt_set\n}
        / 'if' ws '(' ws expr ')' ws { JZ $1\n} stmt
          ( 'else' sp { JMP $2\n$1:\n} stmt {$2:\n} / {$1:\n} )
        / 'while' ws '(' ws {$1:\n} expr ')' ws { JZ $2\n} stmt { JMP $1\n$2:\n}
        / 'return' sp expr ';' ws { CALL lrt_leave\n RET\n}
        / 'print' ws '(' ws expr ')' ws ';' ws { CALL lrt_print DROP\n}
        / block
        / < ident > ws '=' ws !'=' { PUSH @R\n} expr ';' ws { SWAP CALL lrt_set\n}
        / expr ';' ws { DROP\n} ;

expr    = eq ;
eq      = rel *( '==' ws rel { EQ\n}
               / '!=' ws rel { EQ PUSH 0 EQ\n} ) ;
rel     = add *( '<=' ws add { SWAP LT PUSH 0 EQ\n}
               / '>=' ws add { LT PUSH 0 EQ\n}
               / '<' ws add { LT\n}
               / '>' ws add { SWAP LT\n} ) ;

add     = mul *( '+' ws mul { ADD\n}
               / '-' ws mul { SUB\n} ) ;

mul     = unary *( '*' ws unary { MUL\n}
                 / '/' ws unary { DIV\n}
                 / '%' ws unary { MOD\n} ) ;

unary   = '-' ws unary { PUSH 0 SWAP SUB\n}
        / primary ;

primary = '(' ws expr ')' ws
        / < ident > ws '(' ws { PUSH fn_$0 TOR\n} ?arg_list ')' ws { FROMR ICALL\n}
        / < +[0-9] > ws { PUSH $0\n}
        / < ident > ws { PUSH @R CALL lrt_get\n} ;

arg_list = expr *( ',' ws expr ) ;

ident   = !kw [a-zA-Z_] *[a-zA-Z0-9_] ;
kw      = ( 'int' / 'if' / 'else' / 'while' / 'return' / 'print' ) ![a-zA-Z0-9_] ;
sp      = ![a-zA-Z0-9_] ws ;
ws      = *( [ \t\r\n] / '//' *( !'\n' . ) ?'\n' ) ;
