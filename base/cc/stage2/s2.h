/* ============================================================================
 * base/cc/stage2/s2.h — Clean-Room Multi-Target C99 Compiler (Stage-2)
 *
 * Written in strict portable C89 so shimu's self-hosted Stage-1 C89 compiler
 * compiles it directly with zero host gcc/clang/as/ld/internet.
 *
 * Architecture:
 *   C99 Preprocessor -> Lexer -> Type System -> Parser -> 28-Opcode Stack IR
 *     -> x86_64 Backend (SysV AMD64 + Win64 MS-ABI)
 *     -> AArch64 Backend (Linux AAPCS64 + Darwin AAPCS64)
 *     -> WASM32 Backend (ILP32, or 64-bit long with --long64)
 *     -> Direct Binary Emitters:
 *          linux-x86_64   (Dynamic/Static ELF64, libc.so.6, zero ld/crt1.o)
 *          linux-arm64    (Dynamic/Static ELF64, libc.so.6, zero ld/crt1.o)
 *          macos-arm64    (PIE Mach-O 64 + dyld bind + SHA-256 LC_CODE_SIGNATURE)
 *          windows-x86_64 (PE32+ .exe multi-DLL IAT, zero MSVC/MinGW/link.exe)
 *          wasm32         (WASI Preview 1 command, or zero-import reactor)
 * ============================================================================ */

#ifndef S2_H
#define S2_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(__wasm__) || defined(__shivm__)
typedef long long          s2_i64;
typedef unsigned long long s2_u64;
#else
typedef long               s2_i64;
typedef unsigned long      s2_u64;
#endif
#define S2_U64_C(hi, lo) ((((s2_u64)(hi)) << 32) | ((s2_u64)(lo)))

/* ---- Targets ------------------------------------------------------------- */

#define TGT_LINUX_X64   0
#define TGT_LINUX_ARM64 1
#define TGT_MACOS_ARM64 2
#define TGT_WIN_X64     3
#define TGT_WASM32      4
#define TGT_SHIVM       5

/* ---- Arena & Dynamic Buffers --------------------------------------------- */

typedef struct S2Buf {
  unsigned char *d;
  long len;
  long cap;
} S2Buf;

/* ---- Preprocessor Structures --------------------------------------------- */

/* The preprocessor puts this byte before a macro name that C99 6.10.3.4p2 does not
 * expand again. The lexer skips the byte. */
#define S2_PP_PAINT 1

typedef struct S2Macro {
  char  *name;
  char  *body;
  char **params;
  int    nparams;     /* -1 = object-like, >=0 = function-like */
  int    is_vararg;   /* 1 if last param is ... */
  int    defined;
} S2Macro;

/* ---- Token Kinds --------------------------------------------------------- */

enum {
  S2TK_EOF = 0,
  S2TK_IDENT = 256,
  S2TK_INT,
  S2TK_UINT,
  S2TK_LONG,
  S2TK_ULONG,
  S2TK_FLOAT,
  S2TK_DOUBLE,
  S2TK_STR,
  /* Multi-char operators */
  S2TK_EQ, S2TK_NE, S2TK_LE, S2TK_GE,
  S2TK_AND, S2TK_OR,
  S2TK_SHL, S2TK_SHR,
  S2TK_INC, S2TK_DEC, S2TK_ARROW,
  S2TK_ADDEQ, S2TK_SUBEQ, S2TK_MULEQ, S2TK_DIVEQ, S2TK_MODEQ,
  S2TK_ANDEQ, S2TK_OREQ, S2TK_XOREQ, S2TK_SHLEQ, S2TK_SHREQ,
  S2TK_ELLIPSIS,
  /* Keywords */
  S2KW_VOID, S2KW_CHAR, S2KW_SHORT, S2KW_INT, S2KW_LONG,
  S2KW_SIGNED, S2KW_UNSIGNED, S2KW_FLOAT, S2KW_DOUBLE, S2KW_BOOL,
  S2KW_STRUCT, S2KW_UNION, S2KW_ENUM, S2KW_TYPEDEF,
  S2KW_EXTERN, S2KW_STATIC, S2KW_AUTO, S2KW_REGISTER,
  S2KW_CONST, S2KW_VOLATILE, S2KW_RESTRICT, S2KW_INLINE,
  S2KW_IF, S2KW_ELSE, S2KW_WHILE, S2KW_FOR, S2KW_DO,
  S2KW_SWITCH, S2KW_CASE, S2KW_DEFAULT,
  S2KW_BREAK, S2KW_CONTINUE, S2KW_RETURN, S2KW_GOTO,
  S2KW_SIZEOF, S2KW_OFFSETOF,
  S2KW_ATTR, S2KW_ASM, S2KW_EXTENSION,
  S2KW_VA_START, S2KW_VA_ARG, S2KW_VA_COPY, S2KW_VA_END,
  S2KW_BSWAP32, S2KW_BSWAP64
};

typedef struct S2Tok {
  int     kind;
  char   *sval;
  long    slen;
  s2_u64  ival;
  s2_u64  fbits;
  char   *file;
  long    line;
} S2Tok;

/* ---- C99 Type System ----------------------------------------------------- */

enum {
  TY_VOID = 0,
  TY_BOOL,
  TY_CHAR,
  TY_UCHAR,
  TY_SHORT,
  TY_USHORT,
  TY_INT,
  TY_UINT,
  TY_LONG,
  TY_ULONG,
  TY_FLOAT,
  TY_DOUBLE,
  TY_PTR,
  TY_ARRAY,
  TY_STRUCT,
  TY_UNION,
  TY_FUNC
};

typedef struct S2Type S2Type;
typedef struct S2Field S2Field;
typedef struct S2Param S2Param;

struct S2Field {
  char    *name;
  S2Type  *type;
  long     off;
  int      bit_off;    /* >= 0 if bitfield */
  int      bit_w;      /* > 0 if bitfield */
  S2Field *next;
};

struct S2Param {
  char    *name;
  S2Type  *type;
  S2Param *next;
};

struct S2Type {
  int      kind;
  long     size;
  long     align;
  S2Type  *base;        /* PTR pointee, ARRAY elem, FUNC return */
  long     arr_len;     /* -1 = incomplete [] */
  char    *tag;         /* STRUCT/UNION tag name */
  S2Field *fields;
  int      is_complete;
  int      is_defining; /* 1 while the parser reads the { member list } */
  S2Param *params;
  int      nparams;
  int      is_vararg;
  int      is_oldstyle;
};

/* ---- Symbols & Globals --------------------------------------------------- */

typedef struct S2Local {
  char   *name;
  S2Type *type;
  long    off;        /* negative offset from FP */
  int     scope;
  int     is_static;
  long    static_gid; /* if is_static, global table index */
} S2Local;

typedef struct S2Global {
  char   *name;
  S2Type *type;
  int     is_func;
  int     is_static;
  int     is_extern;
  int     is_implicit; /* 1 = only calls without a prototype know this function */
  int     tu_ended;    /* 1 = the translation unit that made this entry has ended */
  int     is_defined;  /* 0=decl only, 1=tentative/bss, 2=defined */
  int     is_bss;
  long    off;         /* offset in text (func), data, or bss */
  long    size;
  int     fn_idx;      /* index in G_FUNCS if is_func && defined */
  int     imp_idx;     /* dynamic import index if undefined extern */
  char   *dll_hint;    /* optional Win64 DLL name */
} S2Global;

typedef struct S2Typedef {
  char   *name;
  S2Type *type;
  int     scope;
} S2Typedef;

typedef struct S2EnumVal {
  char   *name;
  s2_i64  val;
  int     scope;
} S2EnumVal;

typedef struct S2Tag {
  char   *name;
  S2Type *type;
  int     scope;
} S2Tag;

/* ---- Stack-Machine IR ---------------------------------------------------- */

enum {
  IR_NOP = 0,
  IR_LABEL,      /* a = label_id */
  IR_IMM,        /* V0 = (u64)a */
  IR_LEA_LOCAL,  /* V0 = FP + a (signed) */
  IR_SAVE_LOCAL, /* *(i64*)(FP + a) = V0 (preserves V0, stack untouched) */
  IR_LEA_GLOBAL, /* V0 = &global[a] + b */
  IR_LEA_RO,     /* V0 = &rodata[a] */
  IR_LEA_FUNC,   /* V0 = &func_global[a] */
  IR_LOAD,       /* V0 = *(tykind a *)V0 */
  IR_STORE,      /* *(tykind a *)pop(V1) = V0 (leaves V0) */
  IR_MEMCPY,     /* memcpy(pop(V1), V0, a bytes), leaves V1 in V0 */
  IR_ZERO,       /* memset(V0, 0, a bytes), leaves V0 */
  IR_PUSH,       /* push V0 */
  IR_POP_V1,     /* pop -> V1 */
  IR_BINOP,      /* V0 = pop(V1) (op a) V0, tykind b */
  IR_UNOP,       /* V0 = (op a) V0, tykind b */
  IR_CAST,       /* V0 = cast(V0, from=a, to=b) */
  IR_JMP,        /* jmp label a */
  IR_JZ,         /* if (!V0) jmp label a; b = is_float */
  IR_JNZ,        /* if (V0)  jmp label a; b = is_float */
  IR_CALL,       /* call global a, sig_id b */
  IR_CALL_IND,   /* call *(stack fn ptr), sig_id a */
  IR_RET,        /* return V0, ret_tykind a */
  IR_VA_START,   /* init va_list at addr V0; a = n_gp_named, b = n_fp_named */
  IR_VA_COPY,    /* va_copy(dst=pop(V1), src=V0) */
  IR_VA_ARG,     /* V0 = va_arg(ap_addr=V0, tykind=a) */
  IR_BF_LOAD,    /* V0 = extract_bf(V0, bit_off=a, bit_w=b, signed=c) */
  IR_BF_STORE    /* insert_bf(addr=pop(V1), val=V0, bit_off=a, bit_w=b, storage_ty=c) */
};

/* IR_UNOP sub-opcodes */
enum {
  UOP_NEG = 1,
  UOP_BITNOT,
  UOP_LNOT,
  UOP_BSWAP32,
  UOP_BSWAP64
};

/* Call argument ABI classes */
#define ARG_GP  0
#define ARG_FLT 1
#define ARG_DBL 2

typedef struct S2CallSig {
  int nargs;
  int nfixed;     /* number of fixed params (-1 if non-vararg / unknown) */
  int is_vararg;
  int ret_kind;   /* TY_* */
  int arg_off;    /* offset into G_ARG_KINDS */
} S2CallSig;

typedef struct S2Op {
  int    op;
  s2_i64 a;
  s2_i64 b;
  s2_i64 c;
} S2Op;

typedef struct S2Func {
  long    gid;
  char   *name;
  S2Type *type;
  long    frame_sz;
  int     nparams;
  long   *param_offs;
  int    *param_kinds; /* TY_* */
  int     is_vararg;
  int     n_gp_named;
  int     n_fp_named;
  int     nlabels;
  S2Op   *ops;
  long    nops;
  long    cops;
  long    text_off;    /* filled by backend */
  int     reachable;   /* marked by collect_imports() reachability BFS */
  int     is_rt;       /* 1 if defined by built-in weak runtime (never exported!) */
} S2Func;

/* ---- Relocations & Dynamic Imports --------------------------------------- */

#define RSEC_TEXT 0
#define RSEC_DATA 1

#define RK_ABS64     0  /* x64 abs64 (or data pointer) */
#define RK_REL32     1  /* x64 call/jmp rel32 */
#define RK_RIP32     2  /* x64 rip-relative disp32 */
#define RK_A64_BL26  3  /* arm64 bl imm26 */
#define RK_A64_ADRP  4  /* arm64 adrp+add pair (8 bytes) */
#define RK_A64_GOT   5  /* arm64 adrp+ldr pair loading GOT slot (8 bytes) */
#define RK_ABS32     6  /* wasm32 abs32 data pointer or function table index */

#define RT_DATA   0
#define RT_BSS    1
#define RT_TEXT   2
#define RT_GLOB   3
#define RT_RODATA 4
#define RT_GOT    5     /* target = imp_idx * 8 in GOT/IAT */

typedef struct S2Reloc {
  int    sec;
  long   off;
  int    kind;
  int    tsec;
  long   sym_id;
  s2_i64 addend;
} S2Reloc;

typedef struct S2Import {
  char *name;
  int   is_func;
  long  gid;
  long  thunk_off; /* offset in .text of jump stub (for functions) */
  char *dll;       /* Win64 DLL name */
  int   dll_idx;
  int   ord_in_dll;
} S2Import;

/* ---- Globals Declared in s2_main.c --------------------------------------- */

extern int   G_TARGET;
extern int   G_STATIC;
extern int   G_REACTOR;
extern int   G_WASM_LONG64;
extern int   G_WEAK_DEFS;
extern int   G_HAD_ERR;
extern char  G_ERR_MSG[512];
extern int   G_INC_DEPTH;
extern char *G_ERR_FILE;
extern long  G_ERR_LINE;
extern int   G_PACK_ALIGN;
extern int   G_PACK_STACK[32];
extern int   G_PACK_SP;

extern char  *G_INC_DIRS[64];
extern int    G_NINC_DIRS;
extern char  *G_LIBS[32];
extern int    G_NLIBS;

extern S2Tok *G_TOKS;
extern long   G_NTOKS;
extern long   G_CTOKS;
extern long   G_POS;

extern S2Type *S2T_VOID, *S2T_BOOL, *S2T_CHAR, *S2T_UCHAR, *S2T_SHORT, *S2T_USHORT;
extern S2Type *S2T_INT, *S2T_UINT, *S2T_LONG, *S2T_ULONG, *S2T_FLOAT, *S2T_DOUBLE;
extern S2Type *S2T_CHAR_PTR, *S2T_VOID_PTR;
extern S2Type *S2T_SIZE, *S2T_PTRDIFF;

extern S2Global *G_GLOBS;
extern long      G_NGLOBS;
extern long      G_CGLOBS;

extern S2Func *G_FUNCS;
extern long    G_NFUNCS;
extern long    G_CFUNCS;

extern S2CallSig *G_CALL_SIGS;
extern long       G_NCALL_SIGS;
extern long       G_CCALL_SIGS;

extern unsigned char *G_ARG_KINDS;
extern long           G_NARG_KINDS;
extern long           G_CARG_KINDS;

extern S2Buf  G_TEXT;
extern S2Buf  G_DATA;
extern S2Buf  G_RODATA;
extern long   G_BSS_LEN;

extern S2Reloc *G_RELS;
extern long     G_NRELS;
extern long     G_CRELS;

extern S2Import *G_IMPS;
extern long      G_NIMPS;
extern long      G_CIMPS;

extern long G_ENTRY_OFF;

/* ---- Common Utility Prototypes (s2_main.c) ------------------------------- */

void *s2_alloc(long sz);
void *s2_realloc(void *p, long sz);
void  s2_free(void *p);
void  s2_free_all(void);
void  s2_reset_state(void);
int   s2_ptr_size(void);
int   s2_long_size(void);
char *s2_strdup(const char *s);
char *s2_strndup(const char *s, long n);

void s2_die(const char *msg);
void s2_die2(const char *a, const char *b);
void s2_die_at(const char *file, long line, const char *msg);
#ifdef S2_EMBEDDED
const char *s2_lookup_builtin_hdr(const char *name);
#endif

void buf_init(S2Buf *b);
void buf_b(S2Buf *b, int v);
void buf_n(S2Buf *b, const void *p, long n);
void buf_s(S2Buf *b, const char *s);
void buf_u16(S2Buf *b, unsigned long v);
void buf_u32(S2Buf *b, unsigned long v);
void buf_u64(S2Buf *b, s2_u64 v);
void buf_be32(S2Buf *b, unsigned long v);
void buf_be64(S2Buf *b, s2_u64 v);
void buf_zero(S2Buf *b, long n);
void buf_align(S2Buf *b, long al);
void patch_u32(S2Buf *b, long off, unsigned long v);
void patch_u64(S2Buf *b, long off, s2_u64 v);

char *s2_read_file(const char *path, long *out_len);
void  s2_write_file(const char *path, const unsigned char *data, long len, int exec_mode);

/* ---- Preprocessor (s2_pp.c) ---------------------------------------------- */

void  pp_init(void);
void  pp_reset_macros(void);
void  pp_define_cli(const char *arg);
void  pp_undef_cli(const char *name);
void  pp_define_target_macros(void);
#ifndef S2_EMBEDDED
void  pp_process_file(const char *path, S2Buf *out);
#endif
void  pp_process_string(const char *src, long len, const char *fname, S2Buf *out);

/* ---- Lexer (s2_lex.c) ---------------------------------------------------- */

void  lex_reset(void);
void  lex_all(const char *src, long len, const char *fname);
s2_u64 s2_char_const(const char *s, long len, long *ip, int is_wide);
s2_u64 s2_parse_double_bits(const char *s, long len);
s2_u64 s2_double_to_float_bits(s2_u64 dbits);

/* ---- Type System & Tables (s2_type.c) ------------------------------------ */

void    type_init(void);
void    type_reset_tables(void);
void    type_reset_tu(void);
S2Type *ty_new(int kind);
S2Type *ty_ptr(S2Type *base);
S2Type *ty_array(S2Type *base, long len);
S2Type *ty_func(S2Type *ret);
int     ty_is_int(S2Type *t);
int     ty_is_flt(S2Type *t);
int     ty_is_num(S2Type *t);
int     ty_is_ptr(S2Type *t);
int     ty_is_scalar(S2Type *t);
int     ty_is_unsigned(S2Type *t);
int     ty_is_agg(S2Type *t);
long    ty_size(S2Type *t);
long    ty_align(S2Type *t);
S2Type *ty_decay(S2Type *t);
S2Type *ty_usual_arith(S2Type *a, S2Type *b);
S2Field *ty_find_field(S2Type *t, const char *name, long *out_off);

void     scope_push(void);
void     scope_pop(void);
int      scope_depth(void);
void     add_typedef(const char *name, S2Type *t);
S2Type  *find_typedef(const char *name);
void     add_enum_val(const char *name, s2_i64 v);
int      find_enum_val(const char *name, s2_i64 *out_v);
void     add_tag(const char *name, S2Type *t);
S2Type  *find_tag(const char *name);
S2Type  *find_tag_cur(const char *name);
S2Local *add_local(const char *name, S2Type *t, long off);
S2Local *find_local(const char *name);
void     reset_locals(void);

long add_global(const char *name, S2Type *t, int is_static, int is_extern);
long declare_func(const char *name, S2Type *t, int is_static, int is_extern);
long declare_implicit_func(const char *name);
long find_global(const char *name);
long alloc_bss(long sz, long al);
long intern_str(const char *s, long slen);

/* ---- Parser -> IR (s2_parse.c) ------------------------------------------- */

void parse_reset(void);
void parse_translation_unit(void);

/* ---- Reloc & Import Helpers (s2_main.c) ---------------------------------- */

void s2_hide_tu_statics(void);
void add_reloc(int sec, long off, int kind, int tsec, long sym_id, s2_i64 addend);
long s2_ensure_extern_func(const char *name);
long get_or_add_import(long gid);
void collect_imports(void);

/* ---- Backends ------------------------------------------------------------ */

void emit_x64_all(void);
void emit_arm64_all(void);
void emit_wasm32_buf(S2Buf *out);
void s2_load_wasm_rt(void);
void s2_append_core_rt(S2Buf *src);
int  s2_prog_defines(const char *name);
void emit_shivm_buf(S2Buf *out);
void write_shivm(const char *out_path);
void s2_load_shivm_rt(void);
#ifdef S2_EMBEDDED
int  s2_compile_wasm32_inproc(const char *src, long slen, int reactor, int long64,
                              const char **def_keys, const char **def_vals, int ndefs,
                              unsigned char **out_buf, long *out_len,
                              char *err_buf, long err_cap);
#endif

/* ---- Binary Emitters ----------------------------------------------------- */

void write_elf64(const char *out_path);
void write_macho64(const char *out_path);
void write_pe64(const char *out_path);
void write_wasm32(const char *out_path);

#endif /* S2_H */
