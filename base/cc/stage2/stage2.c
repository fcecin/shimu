/* ============================================================================
 * base/cc/stage2/stage2.c — Unity Entry Point for Stage-2 C99 Compiler
 *
 * Compiles cleanly in one shot with:
 *   - shimu Stage-1 C89 compiler (zero GCC!):
 *       stage1 -I base/cc/stage1/sysroot base/cc/stage1/s1_libc.c base/cc/stage2/stage2.c -o stage2
 *   - Stage-2 itself (self-hosting fixpoint!):
 *       stage2 -I base/cc/stage2/sysroot base/cc/stage2/stage2.c -o stage2_gen2
 *   - Host GCC/Clang:
 *       cc -std=c89 -O2 -Wall base/cc/stage2/stage2.c -o stage2
 * ============================================================================ */

#include "s2.h"
#include "s2_pp.c"
#include "s2_lex.c"
#include "s2_type.c"
#include "s2_parse.c"
#include "s2_x64.c"
#include "s2_arm64.c"
#include "s2_elf.c"
#include "s2_macho.c"
#include "s2_pe.c"
#include "s2_wasm.c"
#include "s2_wasi_rt.c"
#include "s2_shivm_rt.c"
#include "s2_shivm.c"
#include "s2_main.c"
