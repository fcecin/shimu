# peg/peg.g — Self-Hosted Ontogenic Grammar Seed for shivm/0!
# Compiles ANY .g grammar (including itself!) into shivm/0 assembly (.sva).
#
# Directive shortcuts inside { ... } actions:
#   $0 = captured text   $1, $2 = fresh unique rule labels
#   @C = sym_clear   @D = sym_def   @R = sym_ref   @N = nloc
#   @P = puts ($0)   @S = caplen
#   @L = gen_lit     @K = gen_cls   @A = gen_act

start    = ws {  JMP rt_main\n} +rule !. ;
rule     = < ident > ws '=' ws {r_$0:\n CALL rt_enter\n} alt ';' ws { CALL rt_leave\n RET\n} ;
alt      = { CALL rt_save\n} seq ( '/' ws { DUP JZ $1\n CALL rt_drop\n JMP $2\n$1:\n DROP\n CALL rt_restore\n} alt {$2:\n} / { CALL rt_drop\n} ) ;
seq      = { CALL rt_save\n} prefix ( !seq_end { DUP JZ $1\n DROP\n} seq { DUP JZ $1\n CALL rt_drop\n JMP $2\n$1:\n CALL rt_restore\n$2:\n} / { CALL rt_drop\n} ) ;
seq_end  = ';' / '/' / ')' / '>' / !. ;
prefix   = '*' ws {$1:\n} atom { JZ $2\n JMP $1\n$2:\n PUSH 1\n}
         / '+' ws { PUSH 0\n$1:\n} atom { JZ $2\n DROP\n PUSH 1\n JMP $1\n$2:\n}
         / '?' ws atom { DROP\n PUSH 1\n}
         / '!' ws { CALL rt_save\n} atom { CALL rt_restore\n PUSH 0\n EQ\n}
         / atom ;
atom     = '(' ws alt ')' ws
         / '<' ws { CALL rt_cap_begin\n} alt '>' ws { CALL rt_cap_end\n}
         / '\'' < *( '\\' . / !'\'' . ) > '\'' ws {@L}
         / '[' < *( '\\' . / !']' . ) > ']' ws {@K}
         / '{' < act_body > '}' ws {@A}
         / '.' ws { CALL rt_any\n}
         / < ident > ws !'=' { CALL r_$0\n} ;
act_body = *( '\\' . / '{' act_body '}' / !'}' . ) ;
ident    = [a-zA-Z_] *[a-zA-Z0-9_] ;
ws       = *( [ \t\r\n] / '#' *( !'\n' . ) ?'\n' ) ;
