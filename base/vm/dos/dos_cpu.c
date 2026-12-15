/* ============================================================================
 * base/vm/dos/dos_cpu.c — Compact Real-Mode 8086/186 MS-DOS .COM Machine
 *
 * Zero external libraries (strict ISO C99). Compiled on demand by base/vm/dos/dos.shimu
 * so real 16-bit x86 MS-DOS .COM demoscene intros run at full 60 FPS on shimu's
 * cross-platform gfx display stack (Wayland, X11, Cocoa, Win32, Web, SSH TTY).
 *
 * Emulates:
 *   - 1 MiB flat real-mode memory + PSP at CS:0000, .COM loaded at CS:0100
 *   - 8086/186 + key 386 near-Jcc/IMUL/MOVZX/MOVSX + SALC (0xD6)
 *   - VGA Mode 13h (320x200x256 @ 0xA000:0000) & Mode 03h (80x25 text @ 0xB800)
 *   - Hardware VGA DAC ports 0x3C7/0x3C8/0x3C9 & vertical retrace port 0x3DA
 *   - 8x8 IBM VGA ROM font at F000:FA6E (0xFFA6E)
 *   - XT Keyboard port 0x60 + BIOS INT 16h + MS-DOS Mouse INT 33h + DOS INT 21h
 *   - Live 22050 Hz PCM audio from PC Speaker (0x42/0x61) + 4-ch AdLib (0x388/0x389)
 * ============================================================================ */

#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#include <signal.h>
#include <time.h>
#if defined(__APPLE__)
#include <dlfcn.h>
#endif
#endif

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;

/* ---- Flags bits ---- */
#define FL_CF 0x0001u
#define FL_PF 0x0004u
#define FL_AF 0x0010u
#define FL_ZF 0x0040u
#define FL_SF 0x0080u
#define FL_TF 0x0100u
#define FL_IF 0x0200u
#define FL_DF 0x0400u
#define FL_OF 0x0800u

/* ---- Registers ---- */
enum { R_AX=0, R_CX=1, R_DX=2, R_BX=3, R_SP=4, R_BP=5, R_SI=6, R_DI=7 };
enum { S_ES=0, S_CS=1, S_SS=2, S_DS=3 };

/* ---- 8x8 IBM VGA ROM BIOS Font (ASCII 0x20..0x7E) ---- */
static const u8 ROM_FONT_8X8[96][8] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' ' */
  {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00}, /* ! */
  {0x36,0x36,0x14,0x00,0x00,0x00,0x00,0x00}, /* " */
  {0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00}, /* # */
  {0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00}, /* $ */
  {0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00}, /* % */
  {0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00}, /* & */
  {0x06,0x06,0x03,0x00,0x00,0x00,0x00,0x00}, /* ' */
  {0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00}, /* ( */
  {0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00}, /* ) */
  {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, /* * */
  {0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00,0x00}, /* + */
  {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x06}, /* , */
  {0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x00}, /* - */
  {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00}, /* . */
  {0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00}, /* / */
  {0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00}, /* 0 */
  {0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00}, /* 1 */
  {0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00}, /* 2 */
  {0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00}, /* 3 */
  {0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00}, /* 4 */
  {0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00}, /* 5 */
  {0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00}, /* 6 */
  {0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00}, /* 7 */
  {0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00}, /* 8 */
  {0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00}, /* 9 */
  {0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x00}, /* : */
  {0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x06}, /* ; */
  {0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00}, /* < */
  {0x00,0x00,0x3F,0x00,0x00,0x3F,0x00,0x00}, /* = */
  {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00}, /* > */
  {0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00}, /* ? */
  {0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00}, /* @ */
  {0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00}, /* A */
  {0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00}, /* B */
  {0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00}, /* C */
  {0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00}, /* D */
  {0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00}, /* E */
  {0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00}, /* F */
  {0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00}, /* G */
  {0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00}, /* H */
  {0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* I */
  {0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00}, /* J */
  {0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00}, /* K */
  {0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00}, /* L */
  {0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00}, /* M */
  {0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00}, /* N */
  {0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00}, /* O */
  {0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00}, /* P */
  {0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00}, /* Q */
  {0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00}, /* R */
  {0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00}, /* S */
  {0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* T */
  {0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00}, /* U */
  {0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00}, /* V */
  {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, /* W */
  {0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00}, /* X */
  {0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00}, /* Y */
  {0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00}, /* Z */
  {0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00}, /* [ */
  {0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00}, /* \ */
  {0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00}, /* ] */
  {0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00}, /* ^ */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF}, /* _ */
  {0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00}, /* ` */
  {0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00}, /* a */
  {0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00}, /* b */
  {0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00}, /* c */
  {0x38,0x30,0x30,0x3E,0x33,0x33,0x6E,0x00}, /* d */
  {0x00,0x00,0x1E,0x33,0x3F,0x03,0x1E,0x00}, /* e */
  {0x1C,0x36,0x06,0x0F,0x06,0x06,0x0F,0x00}, /* f */
  {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F}, /* g */
  {0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00}, /* h */
  {0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00}, /* i */
  {0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E}, /* j */
  {0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00}, /* k */
  {0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* l */
  {0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00}, /* m */
  {0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00}, /* n */
  {0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00}, /* o */
  {0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F}, /* p */
  {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78}, /* q */
  {0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00}, /* r */
  {0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00}, /* s */
  {0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00}, /* t */
  {0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00}, /* u */
  {0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00}, /* v */
  {0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00}, /* w */
  {0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00}, /* x */
  {0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F}, /* y */
  {0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00}, /* z */
  {0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00}, /* { */
  {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00}, /* | */
  {0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00}, /* } */
  {0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00}, /* ~ */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}  /* DEL */
};

/* Reverse bits of each font row (IBM BIOS ROM font has MSB = leftmost pixel!) */
static u8 bitrev8(u8 b) {
  u8 r = 0;
  for (int i = 0; i < 8; i++) {
    if (b & (1u << i)) r |= (u8)(1u << (7 - i));
  }
  return r;
}

typedef struct {
  double phase;
  double freq;
  double env;
  int    on;
  int    wave;      /* 0=FM/lead, 1=pulse, 2=saw, 3=noise */
  int    atten;     /* 0..63 */
  int    perc;      /* 1=decay envelope */
  u16    fnum;
  u8     block;
} SynthCh;

typedef struct {
  u8  mem[0x110000];
  u16 r[8];
  u16 rh[8];           /* high 16 bits of 386 32-bit EAX..EDI (66h prefix) */
  u16 s[4];
  u16 ip;
  u16 flags;

  int halted;
  int exit_code;
  int video_mode;      /* 0x03 text, 0x13 320x200x256 */
  int cur_x, cur_y;

  /* VGA DAC palette (256 * 3 RGB bytes 0..255) */
  u8  pal[768];
  int dac_widx, dac_wcomp;
  int dac_ridx, dac_rcomp;
  int vsync_phase;
  int vsync_hit;
  u32 frame_num;
  u32 tick_accum;      /* exact 18.2065 Hz BIOS tick accumulator at 60 FPS */
  u32 step_cnt;

  /* DOS INT 21h AH=0Ah buffered line input state */
  int line_active;
  u32 line_addr;
  int line_max;
  int line_len;

  /* Keyboard (authentic 8042 scancode FIFO + BIOS INT 16h queue) */
  u8  port60;
  u8  sc_fifo[64];
  int sch, sct;
  u16 keyq[32];
  int kh, kt;
  u8  key_down[128];
  u8  ext_pending;
  u16 cur_start_ip;

  /* Mouse (INT 33h) */
  int mouse_x, mouse_y;
  int mouse_buttons;
  int mouse_dx, mouse_dy;

  /* PIT / PC Speaker */
  u16 pit2_div;
  int pit2_latch;
  u8  pit2_access; /* 1=lo only, 2=hi only, 3=lo/hi */
  u8  port61;
  double spk_phase;

  /* AdLib / OPL2 4-voice synth (ports 0x388/0x389) */
  u8  opl_reg;
  u8  opl_status;
  u8  opl_timer_ctrl;
  SynthCh ch[4];
  u32 noise_lfsr;
  int audio_enabled;
  const char *audio_backend;
  uint64_t audio_samples;
  uint64_t audio_nonzero;
  int audio_peak;
  FILE *pcm_dump_fp;
#if !defined(_WIN32) && !defined(__APPLE__)
  FILE *audio_pipe;
  int audio_lin_idx;
#endif
#if defined(__APPLE__)
  void *mac_aq;
  void *mac_bufs[4];
  int mac_busy[4];
  int mac_next;
  int mac_started;
#endif
#if defined(_WIN32)
  void *win_hwo;
  void *win_hdr_mem;
  u8   *win_bufs[4];
  int   win_used[4];
  int   win_next;
#endif

  /* Text stdout capture for non-graphical tests */
  char con_out[4096];
  size_t con_len;
} DosVM;

static DosVM vm;

/* ---- Standard 256-color IBM VGA Default Palette (Mode 13h DAC) ---- */
static void vga_set_dac6(int idx, u8 r6, u8 g6, u8 b6) {
  vm.pal[idx*3+0] = (u8)((r6 << 2) | (r6 >> 4));
  vm.pal[idx*3+1] = (u8)((g6 << 2) | (g6 >> 4));
  vm.pal[idx*3+2] = (u8)((b6 << 2) | (b6 >> 4));
}

static void vga_init_palette(void) {
  static const u8 ega16[16][3] = {
    {0,0,0},{0,0,42},{0,42,0},{0,42,42},{42,0,0},{42,0,42},{42,21,0},{42,42,42},
    {21,21,21},{21,21,63},{21,63,21},{21,63,63},{63,21,21},{63,21,63},{63,63,21},{63,63,63}
  };
  static const u8 gray16[16] = { 0,5,8,11,14,17,20,24,28,32,36,40,45,50,56,63 };
  /* Authentic IBM VGA 24-hue wheel in 0..4 units (blue->magenta->red->yellow->green->cyan) */
  static const u8 hue24[24][3] = {
    {0,0,4},{1,0,4},{2,0,4},{3,0,4},{4,0,4},{4,0,3},{4,0,2},{4,0,1},
    {4,0,0},{4,1,0},{4,2,0},{4,3,0},{4,4,0},{3,4,0},{2,4,0},{1,4,0},
    {0,4,0},{0,4,1},{0,4,2},{0,4,3},{0,4,4},{0,3,4},{0,2,4},{0,1,4}
  };
  /* 3 brightness bands x 3 saturation levels (min, max) in 6-bit VGA DAC units */
  static const u8 bands[3][3][2] = {
    { {0,63}, {31,63}, {45,63} }, /* indices 32..103  (bright) */
    { {0,28}, {14,28}, {20,28} }, /* indices 104..175 (medium) */
    { {0,16}, { 8,16}, {11,16} }  /* indices 176..247 (dark)   */
  };
  memset(vm.pal, 0, sizeof(vm.pal));
  for (int i = 0; i < 16; i++) vga_set_dac6(i, ega16[i][0], ega16[i][1], ega16[i][2]);
  for (int i = 0; i < 16; i++) vga_set_dac6(16 + i, gray16[i], gray16[i], gray16[i]);
  int idx = 32;
  for (int b = 0; b < 3; b++) {
    for (int s = 0; s < 3; s++) {
      int lo = bands[b][s][0], hi = bands[b][s][1], span = hi - lo;
      for (int h = 0; h < 24; h++) {
        u8 r6 = (u8)(lo + (hue24[h][0] * span + 2) / 4);
        u8 g6 = (u8)(lo + (hue24[h][1] * span + 2) / 4);
        u8 b6 = (u8)(lo + (hue24[h][2] * span + 2) / 4);
        vga_set_dac6(idx++, r6, g6, b6);
      }
    }
  }
  /* Indices 248..255 remain black (0,0,0), matching authentic IBM VGA BIOS */
}

static void init_rom_font(void) {
  /* Load standard 8x8 BIOS ROM font into F000:FA6E (physical 0xFFA6E) */
  u32 base = 0xFFA6Eu;
  memset(vm.mem + base, 0, 128u * 8u);
  for (int c = 32; c < 127; c++) {
    for (int row = 0; row < 8; row++) {
      vm.mem[base + (u32)c * 8u + (u32)row] = bitrev8(ROM_FONT_8X8[c - 32][row]);
    }
  }
}

static inline u32 seg_off(u16 seg, u16 off) {
  return (((u32)seg << 4) + (u32)off) & 0xFFFFFu;
}
static inline u8  rd8(u32 a)  { return vm.mem[a & 0xFFFFFu]; }
static inline u16 rd16(u32 a) { return (u16)(rd8(a) | ((u16)rd8(a + 1u) << 8)); }
static inline u32 rd32(u32 a) { return (u32)rd16(a) | ((u32)rd16(a + 2u) << 16); }
static inline void wr8(u32 a, u8 v)   { vm.mem[a & 0xFFFFFu] = v; }
static inline void wr16(u32 a, u16 v) { wr8(a, (u8)(v & 0xFFu)); wr8(a + 1u, (u8)(v >> 8)); }
static inline void wr32(u32 a, u32 v) { wr16(a, (u16)(v & 0xFFFFu)); wr16(a + 2u, (u16)(v >> 16)); }

static inline u8  get_r8(int i)  { return (i < 4) ? (u8)(vm.r[i] & 0xFFu) : (u8)(vm.r[i - 4] >> 8); }
static inline void set_r8(int i, u8 v) {
  if (i < 4) vm.r[i] = (u16)((vm.r[i] & 0xFF00u) | v);
  else       vm.r[i - 4] = (u16)((vm.r[i - 4] & 0x00FFu) | ((u16)v << 8));
}
static inline u32 get_r32(int i) { return ((u32)vm.rh[i] << 16) | (u32)vm.r[i]; }
static inline void set_r32(int i, u32 v) { vm.r[i] = (u16)(v & 0xFFFFu); vm.rh[i] = (u16)(v >> 16); }

static inline u8  fetch8(void)  { u8 v = rd8(seg_off(vm.s[S_CS], vm.ip)); vm.ip = (u16)(vm.ip + 1u); return v; }
static inline u16 fetch16(void) { u8 lo = fetch8(); u8 hi = fetch8(); return (u16)(lo | ((u16)hi << 8)); }
static inline u32 fetch32(void) { u16 lo = fetch16(); u16 hi = fetch16(); return (u32)lo | ((u32)hi << 16); }

static inline void push32(u32 v) { vm.r[R_SP] = (u16)(vm.r[R_SP] - 4u); wr32(seg_off(vm.s[S_SS], vm.r[R_SP]), v); }
static inline u32  pop32(void)   { u32 v = rd32(seg_off(vm.s[S_SS], vm.r[R_SP])); vm.r[R_SP] = (u16)(vm.r[R_SP] + 4u); return v; }

static inline void push16(u16 v) { vm.r[R_SP] = (u16)(vm.r[R_SP] - 2u); wr16(seg_off(vm.s[S_SS], vm.r[R_SP]), v); }
static inline u16  pop16(void)   { u16 v = rd16(seg_off(vm.s[S_SS], vm.r[R_SP])); vm.r[R_SP] = (u16)(vm.r[R_SP] + 2u); return v; }

static const u8 PARITY_TBL[256] = {
  1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,
  0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,
  0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,
  1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,
  0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,
  1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,
  1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1,0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,
  0,1,1,0,1,0,0,1,1,0,0,1,0,1,1,0,1,0,0,1,0,1,1,0,0,1,1,0,1,0,0,1
};

static inline void set_szp8(u8 v) {
  vm.flags = (u16)((vm.flags & ~(FL_SF | FL_ZF | FL_PF)) |
             ((v & 0x80u) ? FL_SF : 0u) |
             (v == 0 ? FL_ZF : 0u) |
             (PARITY_TBL[v] ? FL_PF : 0u));
}
static inline void set_szp16(u16 v) {
  vm.flags = (u16)((vm.flags & ~(FL_SF | FL_ZF | FL_PF)) |
             ((v & 0x8000u) ? FL_SF : 0u) |
             (v == 0 ? FL_ZF : 0u) |
             (PARITY_TBL[v & 0xFFu] ? FL_PF : 0u));
}

static u8 alu8(int op, u8 a, u8 b) {
  u32 r = 0; u8 c = (vm.flags & FL_CF) ? 1u : 0u;
  switch (op) {
    case 0: r = (u32)a + b; break;
    case 1: r = (u32)(a | b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp8((u8)r); return (u8)r;
    case 2: r = (u32)a + b + c; break;
    case 3: r = (u32)a - b - c; break;
    case 4: r = (u32)(a & b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp8((u8)r); return (u8)r;
    case 5: case 7: r = (u32)a - b; break;
    case 6: r = (u32)(a ^ b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp8((u8)r); return (u8)r;
  }
  u8 res = (u8)(r & 0xFFu);
  int is_sub = (op == 3 || op == 5 || op == 7);
  u16 cf = (r > 0xFFu) ? FL_CF : 0u;
  u16 of = is_sub ? ((((a ^ b) & (a ^ res)) & 0x80u) ? FL_OF : 0u)
                  : (((~(a ^ b) & (a ^ res)) & 0x80u) ? FL_OF : 0u);
  u16 af = (((a ^ b ^ res) & 0x10u) ? FL_AF : 0u);
  vm.flags = (u16)((vm.flags & ~(FL_CF | FL_OF | FL_AF)) | cf | of | af);
  set_szp8(res);
  return (op == 7) ? a : res;
}

static u16 alu16(int op, u16 a, u16 b) {
  u32 r = 0; u32 c = (vm.flags & FL_CF) ? 1u : 0u;
  switch (op) {
    case 0: r = (u32)a + b; break;
    case 1: r = (u32)(a | b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp16((u16)r); return (u16)r;
    case 2: r = (u32)a + b + c; break;
    case 3: r = (u32)a - b - c; break;
    case 4: r = (u32)(a & b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp16((u16)r); return (u16)r;
    case 5: case 7: r = (u32)a - b; break;
    case 6: r = (u32)(a ^ b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp16((u16)r); return (u16)r;
  }
  u16 res = (u16)(r & 0xFFFFu);
  int is_sub = (op == 3 || op == 5 || op == 7);
  u16 cf = (r > 0xFFFFu) ? FL_CF : 0u;
  u16 of = is_sub ? ((((a ^ b) & (a ^ res)) & 0x8000u) ? FL_OF : 0u)
                  : (((~(a ^ b) & (a ^ res)) & 0x8000u) ? FL_OF : 0u);
  u16 af = (((a ^ b ^ res) & 0x10u) ? FL_AF : 0u);
  vm.flags = (u16)((vm.flags & ~(FL_CF | FL_OF | FL_AF)) | cf | of | af);
  set_szp16(res);
  return (op == 7) ? a : res;
}

static void set_szp32(u32 v) {
  u8 lo = (u8)(v & 0xFFu);
  int p = 0; for (int i = 0; i < 8; i++) p ^= (lo >> i) & 1;
  vm.flags = (u16)((vm.flags & ~(FL_ZF | FL_SF | FL_PF))
    | (v == 0u ? FL_ZF : 0u)
    | ((v & 0x80000000u) ? FL_SF : 0u)
    | (p == 0 ? FL_PF : 0u));
}

static u32 alu32(int op, u32 a, u32 b) {
  uint64_t r = 0; uint64_t c = (vm.flags & FL_CF) ? 1u : 0u;
  switch (op) {
    case 0: r = (uint64_t)a + b; break;
    case 1: r = (uint64_t)(a | b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp32((u32)r); return (u32)r;
    case 2: r = (uint64_t)a + b + c; break;
    case 3: r = (uint64_t)a - b - c; break;
    case 4: r = (uint64_t)(a & b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp32((u32)r); return (u32)r;
    case 5: case 7: r = (uint64_t)a - b; break;
    case 6: r = (uint64_t)(a ^ b); vm.flags &= (u16)~(FL_CF | FL_OF | FL_AF); set_szp32((u32)r); return (u32)r;
  }
  u32 res = (u32)(r & 0xFFFFFFFFu);
  int is_sub = (op == 3 || op == 5 || op == 7);
  u16 cf = (r > 0xFFFFFFFFULL) ? FL_CF : 0u;
  u16 of = is_sub ? ((((a ^ b) & (a ^ res)) & 0x80000000u) ? FL_OF : 0u)
                  : (((~(a ^ b) & (a ^ res)) & 0x80000000u) ? FL_OF : 0u);
  u16 af = (((a ^ b ^ res) & 0x10u) ? FL_AF : 0u);
  vm.flags = (u16)((vm.flags & ~(FL_CF | FL_OF | FL_AF)) | cf | of | af);
  set_szp32(res);
  return (op == 7) ? a : res;
}

static u32 shift32(int op, u32 v, int cnt) {
  cnt &= 31;
  if (cnt == 0) return v;
  u32 orig = v;
  u32 cf = (vm.flags & FL_CF) ? 1u : 0u;
  for (int i = 0; i < cnt; i++) {
    switch (op) {
      case 0: cf = (v >> 31) & 1u; v = (v << 1) | cf; break;
      case 1: cf = v & 1u; v = (v >> 1) | (cf << 31); break;
      case 2: { u32 nc = (v >> 31) & 1u; v = (v << 1) | cf; cf = nc; break; }
      case 3: { u32 nc = v & 1u; v = (v >> 1) | (cf << 31); cf = nc; break; }
      case 4: case 6: cf = (v >> 31) & 1u; v = v << 1; break;
      case 5: cf = v & 1u; v = v >> 1; break;
      case 7: cf = v & 1u; v = (u32)((s32)v >> 1); break;
    }
  }
  vm.flags = (u16)((vm.flags & ~FL_CF) | (cf ? FL_CF : 0u));
  if (cnt == 1) {
    u32 of = 0u;
    switch (op) {
      case 0: case 2: case 4: case 6: of = ((v >> 31) & 1u) ^ cf; break;
      case 1: case 3: of = ((v >> 31) & 1u) ^ ((v >> 30) & 1u); break;
      case 5: of = (orig >> 31) & 1u; break;
      case 7: of = 0u; break;
    }
    vm.flags = (u16)((vm.flags & ~FL_OF) | (of ? FL_OF : 0u));
  }
  if (op >= 4) set_szp32(v);
  return v;
}

static u8 shift8(int op, u8 v, int cnt) {
  cnt &= 31;
  if (cnt == 0) return v;
  u8 orig = v;
  u8 cf = (vm.flags & FL_CF) ? 1u : 0u;
  for (int i = 0; i < cnt; i++) {
    switch (op) {
      case 0: cf = (v >> 7) & 1u; v = (u8)((v << 1) | cf); break; /* ROL */
      case 1: cf = v & 1u; v = (u8)((v >> 1) | (cf << 7)); break; /* ROR */
      case 2: { u8 nc = (v >> 7) & 1u; v = (u8)((v << 1) | cf); cf = nc; break; } /* RCL */
      case 3: { u8 nc = v & 1u; v = (u8)((v >> 1) | (cf << 7)); cf = nc; break; } /* RCR */
      case 4: case 6: cf = (v >> 7) & 1u; v = (u8)(v << 1); break; /* SHL */
      case 5: cf = v & 1u; v = (u8)(v >> 1); break; /* SHR */
      case 7: cf = v & 1u; v = (u8)((s8)v >> 1); break; /* SAR */
    }
  }
  vm.flags = (u16)((vm.flags & ~FL_CF) | (cf ? FL_CF : 0u));
  if (cnt == 1) {
    u8 of = 0u;
    switch (op) {
      case 0: case 2: case 4: case 6: of = ((v >> 7) & 1u) ^ cf; break;
      case 1: case 3: of = ((v >> 7) & 1u) ^ ((v >> 6) & 1u); break;
      case 5: of = (orig >> 7) & 1u; break;
      case 7: of = 0u; break;
    }
    vm.flags = (u16)((vm.flags & ~FL_OF) | (of ? FL_OF : 0u));
  }
  if (op >= 4) set_szp8(v);
  return v;
}

static u16 shift16(int op, u16 v, int cnt) {
  cnt &= 31;
  if (cnt == 0) return v;
  u16 orig = v;
  u16 cf = (vm.flags & FL_CF) ? 1u : 0u;
  for (int i = 0; i < cnt; i++) {
    switch (op) {
      case 0: cf = (v >> 15) & 1u; v = (u16)((v << 1) | cf); break;
      case 1: cf = v & 1u; v = (u16)((v >> 1) | (cf << 15)); break;
      case 2: { u16 nc = (v >> 15) & 1u; v = (u16)((v << 1) | cf); cf = nc; break; }
      case 3: { u16 nc = v & 1u; v = (u16)((v >> 1) | (cf << 15)); cf = nc; break; }
      case 4: case 6: cf = (v >> 15) & 1u; v = (u16)(v << 1); break;
      case 5: cf = v & 1u; v = (u16)(v >> 1); break;
      case 7: cf = v & 1u; v = (u16)((s16)v >> 1); break;
    }
  }
  vm.flags = (u16)((vm.flags & ~FL_CF) | (cf ? FL_CF : 0u));
  if (cnt == 1) {
    u16 of = 0u;
    switch (op) {
      case 0: case 2: case 4: case 6: of = ((v >> 15) & 1u) ^ cf; break;
      case 1: case 3: of = ((v >> 15) & 1u) ^ ((v >> 14) & 1u); break;
      case 5: of = (orig >> 15) & 1u; break;
      case 7: of = 0u; break;
    }
    vm.flags = (u16)((vm.flags & ~FL_OF) | (of ? FL_OF : 0u));
  }
  if (op >= 4) set_szp16(v);
  return v;
}

static int cond_met(int cc) {
  int cf = (vm.flags & FL_CF) != 0;
  int pf = (vm.flags & FL_PF) != 0;
  int zf = (vm.flags & FL_ZF) != 0;
  int sf = (vm.flags & FL_SF) != 0;
  int of = (vm.flags & FL_OF) != 0;
  switch (cc & 15) {
    case 0:  return of;
    case 1:  return !of;
    case 2:  return cf;
    case 3:  return !cf;
    case 4:  return zf;
    case 5:  return !zf;
    case 6:  return cf || zf;
    case 7:  return !cf && !zf;
    case 8:  return sf;
    case 9:  return !sf;
    case 10: return pf;
    case 11: return !pf;
    case 12: return sf != of;
    case 13: return sf == of;
    case 14: return zf || (sf != of);
    case 15: return !zf && (sf == of);
  }
  return 0;
}

typedef struct {
  int is_mem;
  u32 addr;
  int reg;
  int rm;
} ModRM;

static ModRM decode_modrm(int seg_ovr) {
  u8 b = fetch8();
  int mod = (b >> 6) & 3;
  int reg = (b >> 3) & 7;
  int rm  = b & 7;
  ModRM m;
  m.reg = reg; m.rm = rm; m.addr = 0;
  if (mod == 3) { m.is_mem = 0; return m; }
  m.is_mem = 1;
  u16 off = 0;
  int def_seg = S_DS;
  if (mod == 0 && rm == 6) {
    off = fetch16();
  } else {
    switch (rm) {
      case 0: off = (u16)(vm.r[R_BX] + vm.r[R_SI]); break;
      case 1: off = (u16)(vm.r[R_BX] + vm.r[R_DI]); break;
      case 2: off = (u16)(vm.r[R_BP] + vm.r[R_SI]); def_seg = S_SS; break;
      case 3: off = (u16)(vm.r[R_BP] + vm.r[R_DI]); def_seg = S_SS; break;
      case 4: off = vm.r[R_SI]; break;
      case 5: off = vm.r[R_DI]; break;
      case 6: off = vm.r[R_BP]; def_seg = S_SS; break;
      case 7: off = vm.r[R_BX]; break;
    }
    if (mod == 1) off = (u16)(off + (s16)(s8)fetch8());
    else if (mod == 2) off = (u16)(off + fetch16());
  }
  int seg = (seg_ovr >= 0) ? seg_ovr : def_seg;
  m.addr = seg_off(vm.s[seg], off);
  return m;
}

static inline u8  rm_rd8(const ModRM *m)  { return m->is_mem ? rd8(m->addr)  : get_r8(m->rm); }
static inline u16 rm_rd16(const ModRM *m) { return m->is_mem ? rd16(m->addr) : vm.r[m->rm]; }
static inline u32 rm_rd32(const ModRM *m) { return m->is_mem ? rd32(m->addr) : get_r32(m->rm); }
static inline void rm_wr8(const ModRM *m, u8 v)   { if (m->is_mem) wr8(m->addr, v);  else set_r8(m->rm, v); }
static inline void rm_wr16(const ModRM *m, u16 v) { if (m->is_mem) wr16(m->addr, v); else vm.r[m->rm] = v; }
static inline void rm_wr32(const ModRM *m, u32 v) { if (m->is_mem) wr32(m->addr, v); else set_r32(m->rm, v); }

/* ---- Console text putchar (updates Mode 03h 0xB800 / Mode 13h 0xA0000 + con_out) ---- */
static void con_newline(void) {
  vm.cur_x = 0; vm.cur_y++;
  if (vm.cur_y >= 25) {
    if (vm.video_mode == 0x13) {
      memmove(vm.mem + 0xA0000, vm.mem + 0xA0000 + 320 * 8, 64000u - 320u * 8u);
      memset(vm.mem + 0xA0000 + 64000u - 320u * 8u, 0, 320u * 8u);
    } else {
      memmove(vm.mem + 0xB8000, vm.mem + 0xB8000 + 160, 24u * 160u);
      for (int x = 0; x < 80; x++) {
        vm.mem[0xB8000 + 24 * 160 + x * 2] = ' ';
        vm.mem[0xB8000 + 24 * 160 + x * 2 + 1] = 0x07;
      }
    }
    vm.cur_y = 24;
  }
}

static void con_draw_mode13_glyph(int col, int row, u8 ch, u8 color) {
  if (col < 0 || col >= 40 || row < 0 || row >= 25) return;
  u32 fbase = 0xFFA6Eu + (u32)(ch & 127u) * 8u;
  int px0 = col * 8, py0 = row * 8;
  for (int gy = 0; gy < 8; gy++) {
    u8 bits = vm.mem[fbase + (u32)gy];
    u32 row_off = 0xA0000u + (u32)((py0 + gy) * 320 + px0);
    for (int gx = 0; gx < 8; gx++) {
      vm.mem[row_off + (u32)gx] = (bits & (1u << (7 - gx))) ? color : 0u;
    }
  }
}

static void con_putc_col(u8 ch, u8 color) {
  int max_cols = (vm.video_mode == 0x13) ? 40 : 80;
  if (ch == '\r') { vm.cur_x = 0; return; }
  if (ch == '\n') {
    if (vm.con_len + 1 < sizeof(vm.con_out)) vm.con_out[vm.con_len++] = '\n';
    con_newline();
    return;
  }
  if (ch == '\b') {
    if (vm.cur_x > 0) vm.cur_x--;
    return;
  }
  if (ch == '\t') {
    int spaces = 8 - (vm.cur_x & 7);
    for (int s = 0; s < spaces; s++) con_putc_col(' ', color);
    return;
  }
  if (ch == '\a') return;
  if (vm.con_len + 1 < sizeof(vm.con_out)) vm.con_out[vm.con_len++] = (char)ch;
  if (vm.video_mode == 0x13) {
    con_draw_mode13_glyph(vm.cur_x, vm.cur_y, ch, color);
  } else {
    u32 pos = 0xB8000u + (u32)(vm.cur_y * 80 + vm.cur_x) * 2u;
    vm.mem[pos] = ch;
    vm.mem[pos + 1u] = color;
  }
  vm.cur_x++;
  if (vm.cur_x >= max_cols) con_newline();
}

static void con_putc(u8 ch) { con_putc_col(ch, 0x07u); }

/* ---- Port I/O: VGA DAC, VSync, Keyboard, PC Speaker, AdLib OPL2 ---- */
static void opl_update_freq(int idx) {
  SynthCh *c = &vm.ch[idx];
  /* Classic OPL2 frequency formula: fnum * 49716 / 2^(20 - block) */
  double denom = (double)(1u << (20 - (c->block & 7)));
  c->freq = ((double)c->fnum * 49716.0) / denom;
  if (c->freq < 20.0) c->freq = 20.0;
  if (c->freq > 10000.0) c->freq = 10000.0;
}

static u8 port_in8(u16 port) {
  if (port == 0x3DAu) {
    /* Authentic VGA retrace toggle: 0 -> 1 rising edge marks end-of-frame */
    if (vm.vsync_phase) {
      vm.vsync_phase = 0;
      return 0x00u;
    }
    vm.vsync_phase = 1;
    vm.vsync_hit = 1;
    return 0x09u;
  }
  if (port == 0x3C9u) {
    u8 v = vm.pal[vm.dac_ridx * 3 + vm.dac_rcomp] >> 2;
    vm.dac_rcomp++;
    if (vm.dac_rcomp >= 3) { vm.dac_rcomp = 0; vm.dac_ridx = (vm.dac_ridx + 1) & 255; }
    return v;
  }
  if (port == 0x60u) {
    if (vm.sch != vm.sct) {
      vm.port60 = vm.sc_fifo[vm.sch];
      vm.sch = (vm.sch + 1) & 63;
    }
    return vm.port60;
  }
  if (port == 0x61u) {
    /* Toggle DRAM refresh bit 4; oscillate PIT channel 2 square-wave output on bit 5 (reload 0 = 65536) */
    vm.port61 ^= 0x10u;
    if (vm.port61 & 0x01u) {
      u32 div = (vm.pit2_div == 0u) ? 65536u : (u32)vm.pit2_div;
      u32 half = (div > 1u) ? (div >> 1) : 1u;
      if ((vm.step_cnt % div) < half) vm.port61 |= 0x20u;
      else vm.port61 &= (u8)~0x20u;
    } else {
      vm.port61 &= (u8)~0x20u;
    }
    return (u8)(vm.port61 & 0x3Fu);
  }
  if (port == 0x64u) return (vm.sch != vm.sct) ? 0x01u : 0x00u;
  if (port == 0x40u) return (u8)(((vm.frame_num * 17u) + (vm.step_cnt >> 3)) & 0xFFu);
  if (port == 0x388u) return vm.opl_status;
  return 0xFFu;
}

static void port_out8(u16 port, u8 val) {
  if (port == 0x3C8u) { vm.dac_widx = val; vm.dac_wcomp = 0; return; }
  if (port == 0x3C7u) { vm.dac_ridx = val; vm.dac_rcomp = 0; return; }
  if (port == 0x3C9u) {
    u8 c6 = val & 63u;
    vm.pal[vm.dac_widx * 3 + vm.dac_wcomp] = (u8)((c6 << 2) | (c6 >> 4));
    vm.dac_wcomp++;
    if (vm.dac_wcomp >= 3) { vm.dac_wcomp = 0; vm.dac_widx = (vm.dac_widx + 1) & 255; }
    return;
  }
  if (port == 0x43u) {
    if ((val & 0xC0u) == 0x80u) {
      u8 acc = (val >> 4) & 3u;
      if (acc != 0u) { vm.pit2_access = acc; vm.pit2_latch = 0; }
    }
    return;
  }
  if (port == 0x42u) {
    if (vm.pit2_access == 1u) {
      vm.pit2_div = (u16)val;
    } else if (vm.pit2_access == 2u) {
      vm.pit2_div = (u16)((u16)val << 8);
    } else if (vm.pit2_latch == 0) {
      vm.pit2_div = (u16)((vm.pit2_div & 0xFF00u) | val);
      vm.pit2_latch = 1;
    } else {
      vm.pit2_div = (u16)((vm.pit2_div & 0x00FFu) | ((u16)val << 8));
      vm.pit2_latch = 0;
    }
    return;
  }
  if (port == 0x61u) { vm.port61 = (u8)((vm.port61 & 0xF0u) | (val & 0x0Fu)); return; }
  if (port == 0x388u) { vm.opl_reg = val; return; }
  if (port == 0x389u) {
    u8 r = vm.opl_reg;
    if (r == 0x04u) {
      /* Standard AdLib OPL2 timer control (enables authentic AdLib detection via port 388h) */
      if (val & 0x80u) {
        vm.opl_status = 0x00u;
      } else {
        vm.opl_timer_ctrl = val;
        if ((val & 0x01u) && !(val & 0x40u)) vm.opl_status |= 0xC0u;
        if ((val & 0x02u) && !(val & 0x20u)) vm.opl_status |= 0xA0u;
      }
      return;
    }
    if (r >= 0xA0u && r <= 0xA3u) {
      int ch = r - 0xA0;
      vm.ch[ch].fnum = (u16)((vm.ch[ch].fnum & 0x0300u) | val);
      opl_update_freq(ch);
    } else if (r >= 0xB0u && r <= 0xB3u) {
      int ch = r - 0xB0;
      int was_on = vm.ch[ch].on;
      vm.ch[ch].fnum = (u16)((vm.ch[ch].fnum & 0x00FFu) | (((u16)(val & 3u)) << 8));
      vm.ch[ch].block = (val >> 2) & 7u;
      vm.ch[ch].on = (val & 0x20u) ? 1 : 0;
      opl_update_freq(ch);
      if (vm.ch[ch].on && (!was_on || vm.ch[ch].perc)) vm.ch[ch].env = 1.0;
    } else if (r >= 0x40u && r <= 0x43u) {
      int ch = r - 0x40;
      vm.ch[ch].atten = val & 63;
      vm.ch[ch].perc = (val & 0x80u) ? 1 : 0;
    } else if (r >= 0xE0u && r <= 0xE3u) {
      int ch = r - 0xE0;
      vm.ch[ch].wave = val & 3;
    }
    return;
  }
}

/* ---- BIOS & MS-DOS Software Interrupts ---- */
static void handle_int(u8 num) {
  u8 ah = (u8)(vm.r[R_AX] >> 8);
  u8 al = (u8)(vm.r[R_AX] & 0xFFu);
  if (num == 0x10u) { /* Video BIOS */
    if (ah == 0x00u) {
      int preserve = (al & 0x80u) != 0u;
      vm.video_mode = al & 0x7F;
      vm.mem[0x0449] = (u8)vm.video_mode;
      vm.cur_x = 0; vm.cur_y = 0;
      if (vm.video_mode == 0x13) {
        if (!preserve) memset(vm.mem + 0xA0000, 0, 64000u);
        vga_init_palette();
      } else {
        vga_init_palette();
        if (!preserve) {
          for (int i = 0; i < 80 * 25; i++) {
            vm.mem[0xB8000 + i * 2] = ' ';
            vm.mem[0xB8000 + i * 2 + 1] = 0x07;
          }
        }
      }
    } else if (ah == 0x02u) {
      int maxc = (vm.video_mode == 0x13) ? 39 : 79;
      vm.cur_y = (int)(vm.r[R_DX] >> 8);
      vm.cur_x = (int)(vm.r[R_DX] & 0xFFu);
      if (vm.cur_x > maxc) vm.cur_x = maxc;
      if (vm.cur_y >= 25) vm.cur_y = 24;
    } else if (ah == 0x03u) {
      vm.r[R_DX] = (u16)(((u16)vm.cur_y << 8) | (u16)vm.cur_x);
      vm.r[R_CX] = 0x0607u;
    } else if (ah == 0x06u || ah == 0x07u) {
      /* Scroll window up (06h) or down (07h); AL=0 clears window with attribute BH */
      int lines = al;
      u8 attr = (u8)(vm.r[R_BX] >> 8);
      int r1 = (int)(vm.r[R_CX] >> 8), c1 = (int)(vm.r[R_CX] & 0xFFu);
      int r2 = (int)(vm.r[R_DX] >> 8), c2 = (int)(vm.r[R_DX] & 0xFFu);
      if (r1 < 0) r1 = 0;
      if (r2 > 24) r2 = 24;
      if (c1 < 0) c1 = 0;
      if (c2 > 79) c2 = 79;
      if (r1 <= r2 && c1 <= c2) {
        if (lines == 0 || lines >= (r2 - r1 + 1)) {
          for (int r = r1; r <= r2; r++)
            for (int c = c1; c <= c2; c++) {
              u32 a = 0xB8000u + (u32)(r * 80 + c) * 2u;
              vm.mem[a] = ' '; vm.mem[a + 1u] = attr;
            }
        } else if (ah == 0x06u) {
          for (int r = r1; r <= r2 - lines; r++)
            for (int c = c1; c <= c2; c++) {
              u32 dst = 0xB8000u + (u32)(r * 80 + c) * 2u;
              u32 src = 0xB8000u + (u32)((r + lines) * 80 + c) * 2u;
              vm.mem[dst] = vm.mem[src]; vm.mem[dst + 1u] = vm.mem[src + 1u];
            }
          for (int r = r2 - lines + 1; r <= r2; r++)
            for (int c = c1; c <= c2; c++) {
              u32 a = 0xB8000u + (u32)(r * 80 + c) * 2u;
              vm.mem[a] = ' '; vm.mem[a + 1u] = attr;
            }
        } else {
          for (int r = r2; r >= r1 + lines; r--)
            for (int c = c1; c <= c2; c++) {
              u32 dst = 0xB8000u + (u32)(r * 80 + c) * 2u;
              u32 src = 0xB8000u + (u32)((r - lines) * 80 + c) * 2u;
              vm.mem[dst] = vm.mem[src]; vm.mem[dst + 1u] = vm.mem[src + 1u];
            }
          for (int r = r1; r < r1 + lines; r++)
            for (int c = c1; c <= c2; c++) {
              u32 a = 0xB8000u + (u32)(r * 80 + c) * 2u;
              vm.mem[a] = ' '; vm.mem[a + 1u] = attr;
            }
        }
      }
    } else if (ah == 0x09u || ah == 0x0Au) {
      int cnt = vm.r[R_CX];
      u8 attr = (u8)(vm.r[R_BX] & 0xFFu);
      int pos = vm.cur_y * 80 + vm.cur_x;
      for (int i = 0; i < cnt && pos + i < 80 * 25; i++) {
        u32 a = 0xB8000u + (u32)(pos + i) * 2u;
        vm.mem[a] = al;
        if (ah == 0x09u) vm.mem[a + 1u] = attr;
      }
    } else if (ah == 0x0Cu) {
      int x = vm.r[R_CX], y = vm.r[R_DX];
      if (vm.video_mode == 0x13 && x >= 0 && x < 320 && y >= 0 && y < 200)
        vm.mem[0xA0000u + (u32)(y * 320 + x)] = al;
    } else if (ah == 0x0Eu) {
      u8 col = (vm.video_mode == 0x13) ? (u8)((vm.r[R_BX] & 0xFFu) ? (vm.r[R_BX] & 0xFFu) : 15u) : 0x07u;
      con_putc_col(al, col);
    } else if (ah == 0x0Fu) {
      u8 cols = (vm.video_mode == 0x13) ? 40u : 80u;
      vm.r[R_AX] = (u16)(((u16)cols << 8) | (u8)vm.video_mode);
      vm.r[R_BX] &= 0x00FFu; /* BH = active page 0; preserve BL */
    } else if (vm.r[R_AX] == 0x1A00u) {
      /* VGA Display Combination Code: VGA with color analog display */
      vm.r[R_AX] = 0x1A1Au;
      vm.r[R_BX] = 0x0008u;
    } else if (vm.r[R_AX] == 0x1130u) {
      /* Return BIOS 8x8 ROM font pointer F000:FA6E */
      vm.s[S_ES] = 0xF000u;
      vm.r[R_BP] = 0xFA6Eu;
      vm.r[R_CX] = 8u;
      vm.r[R_DX] = (u16)((vm.r[R_DX] & 0xFF00u) | 24u);
    } else if (vm.r[R_AX] == 0x1010u) {
      int idx = vm.r[R_BX] & 255;
      u8 r6 = (u8)((vm.r[R_DX] >> 8) & 63u);
      u8 g6 = (u8)((vm.r[R_CX] >> 8) & 63u);
      u8 b6 = (u8)(vm.r[R_CX] & 63u);
      vm.pal[idx*3+0] = (u8)((r6 << 2) | (r6 >> 4));
      vm.pal[idx*3+1] = (u8)((g6 << 2) | (g6 >> 4));
      vm.pal[idx*3+2] = (u8)((b6 << 2) | (b6 >> 4));
    } else if (vm.r[R_AX] == 0x1012u) {
      int start = vm.r[R_BX] & 255;
      int cnt = vm.r[R_CX];
      u32 addr = seg_off(vm.s[S_ES], vm.r[R_DX]);
      for (int i = 0; i < cnt && start + i < 256; i++) {
        u8 r6 = rd8(addr + (u32)i * 3u + 0u) & 63u;
        u8 g6 = rd8(addr + (u32)i * 3u + 1u) & 63u;
        u8 b6 = rd8(addr + (u32)i * 3u + 2u) & 63u;
        vm.pal[(start+i)*3+0] = (u8)((r6 << 2) | (r6 >> 4));
        vm.pal[(start+i)*3+1] = (u8)((g6 << 2) | (g6 >> 4));
        vm.pal[(start+i)*3+2] = (u8)((b6 << 2) | (b6 >> 4));
      }
    }
    return;
  }
  if (num == 0x16u) { /* Keyboard BIOS */
    if (ah == 0x00u || ah == 0x10u) {
      if (vm.kh != vm.kt) {
        vm.r[R_AX] = vm.keyq[vm.kh];
        vm.kh = (vm.kh + 1) & 31;
      } else {
        /* Wait for next frame's key event */
        vm.ip = vm.cur_start_ip;
        vm.vsync_hit = 1;
      }
    } else if (ah == 0x01u || ah == 0x11u) {
      if (vm.kh != vm.kt) {
        vm.r[R_AX] = vm.keyq[vm.kh];
        vm.flags &= (u16)~FL_ZF;
      } else {
        vm.flags |= FL_ZF;
      }
    } else if (ah == 0x02u) {
      set_r8(0, vm.mem[0x0417]);
    }
    return;
  }
  if (num == 0x1Au) { /* Timer BIOS */
    if (ah == 0x00u) {
      u32 ticks = rd16(0x046Cu) | ((u32)rd16(0x046Eu) << 16);
      vm.r[R_DX] = (u16)(ticks & 0xFFFFu);
      vm.r[R_CX] = (u16)(ticks >> 16);
      set_r8(0, 0);
    }
    return;
  }
  if (num == 0x20u) { vm.halted = 1; vm.exit_code = 0; return; }
  if (num == 0x21u) { /* MS-DOS */
    if (ah == 0x00u || ah == 0x4Cu) {
      vm.halted = 1;
      vm.exit_code = (ah == 0x4Cu) ? al : 0;
    } else if (ah == 0x02u) {
      con_putc((u8)(vm.r[R_DX] & 0xFFu));
      set_r8(0, (u8)(vm.r[R_DX] & 0xFFu));
    } else if (ah == 0x06u) {
      u8 dl = (u8)(vm.r[R_DX] & 0xFFu);
      if (dl == 0xFFu) {
        if (vm.ext_pending != 0u) {
          set_r8(0, vm.ext_pending);
          vm.ext_pending = 0u;
          vm.flags &= (u16)~FL_ZF;
        } else if (vm.kh != vm.kt) {
          u16 kw = vm.keyq[vm.kh];
          vm.kh = (vm.kh + 1) & 31;
          u8 ch = (u8)(kw & 0xFFu);
          if (ch == 0u && (kw >> 8) != 0u) vm.ext_pending = (u8)(kw >> 8);
          set_r8(0, ch);
          vm.flags &= (u16)~FL_ZF;
        } else {
          set_r8(0, 0);
          vm.flags |= FL_ZF;
        }
      } else {
        con_putc(dl);
      }
    } else if (ah == 0x01u || ah == 0x07u || ah == 0x08u) {
      if (vm.ext_pending != 0u) {
        u8 ch = vm.ext_pending;
        vm.ext_pending = 0u;
        set_r8(0, ch);
        if (ah == 0x01u) con_putc(ch);
      } else if (vm.kh != vm.kt) {
        u16 kw = vm.keyq[vm.kh];
        vm.kh = (vm.kh + 1) & 31;
        u8 ch = (u8)(kw & 0xFFu);
        if (ch == 0u && (kw >> 8) != 0u) vm.ext_pending = (u8)(kw >> 8);
        set_r8(0, ch);
        if (ah == 0x01u && ch != 0u) con_putc(ch);
      } else {
        vm.ip = vm.cur_start_ip;
        vm.vsync_hit = 1;
      }
    } else if (ah == 0x0Cu) {
      /* Flush keyboard buffer and optionally invoke input function AL (01h/06h/07h/08h) */
      vm.kh = vm.kt;
      vm.ext_pending = 0u;
      if (al == 0x01u || al == 0x06u || al == 0x07u || al == 0x08u || al == 0x0Au) {
        vm.r[R_AX] = (u16)(((u16)al << 8) | (u16)al);
        handle_int(0x21u);
      }
    } else if (ah == 0x0Au) {
      /* Buffered keyboard line input: DS:DX -> [max_len, actual_len, chars..., 0x0D] */
      u32 buf = seg_off(vm.s[S_DS], vm.r[R_DX]);
      int max_len = (int)rd8(buf);
      if (max_len == 0) return;
      if (!vm.line_active || vm.line_addr != buf) {
        vm.line_active = 1;
        vm.line_addr = buf;
        vm.line_max = max_len;
        vm.line_len = 0;
      }
      int done = 0;
      while (vm.kh != vm.kt) {
        u16 kw = vm.keyq[vm.kh];
        vm.kh = (vm.kh + 1) & 31;
        u8 ch = (u8)(kw & 0xFFu);
        if (ch == 0u) continue; /* skip extended keys */
        if (ch == '\r' || ch == '\n') {
          wr8(buf + 1u, (u8)vm.line_len);
          wr8(buf + 2u + (u32)vm.line_len, 0x0Du);
          con_putc('\r');
          vm.line_active = 0;
          done = 1;
          break;
        }
        if (ch == '\b' || ch == 0x7Fu) {
          if (vm.line_len > 0) {
            vm.line_len--;
            con_putc('\b'); con_putc(' '); con_putc('\b');
          }
          continue;
        }
        if (vm.line_len < vm.line_max - 1) {
          wr8(buf + 2u + (u32)vm.line_len, ch);
          vm.line_len++;
          con_putc(ch);
        }
      }
      if (!done) {
        vm.ip = vm.cur_start_ip;
        vm.vsync_hit = 1;
      }
    } else if (ah == 0x09u) {
      u16 off = vm.r[R_DX];
      for (int guard = 0; guard < 4096; guard++) {
        u8 ch = rd8(seg_off(vm.s[S_DS], off));
        if (ch == '$') break;
        con_putc(ch);
        off = (u16)(off + 1u);
      }
    } else if (ah == 0x0Bu) {
      set_r8(0, (vm.kh != vm.kt || vm.ext_pending != 0u) ? 0xFFu : 0x00u);
    } else if (ah == 0x2Cu) {
      u32 cs = (vm.frame_num * 100u) / 60u;
      vm.r[R_CX] = (u16)((19u << 8) | ((cs / 6000u) % 60u));
      vm.r[R_DX] = (u16)((((cs / 100u) % 60u) << 8) | (cs % 100u));
    } else if (ah == 0x30u) {
      vm.r[R_AX] = 0x0005u; /* DOS 5.0 */
    } else if (ah == 0x40u) {
      /* Write to handle (1=stdout, 2=stderr) */
      u16 h = vm.r[R_BX];
      u16 cnt = vm.r[R_CX];
      if (h == 1u || h == 2u) {
        u16 off = vm.r[R_DX];
        for (u16 i = 0; i < cnt; i++) con_putc(rd8(seg_off(vm.s[S_DS], (u16)(off + i))));
        vm.r[R_AX] = cnt;
        vm.flags &= (u16)~FL_CF;
      } else {
        vm.r[R_AX] = 6u; /* invalid handle */
        vm.flags |= FL_CF;
      }
    } else if (ah == 0x4Au) {
      /* Resize memory block: succeed */
      vm.flags &= (u16)~FL_CF;
    }
    return;
  }
  if (num == 0x33u) { /* MS-DOS Mouse Driver */
    u16 fn = vm.r[R_AX];
    if (fn == 0x0000u) {
      vm.r[R_AX] = 0xFFFFu; vm.r[R_BX] = 3u;
    } else if (fn == 0x0003u) {
      /* Authentic MS-DOS Mode 13h INT 33h convention: CX = x*2 (0..638), DX = y (0..199) */
      int mx = vm.mouse_x; if (mx < 0) mx = 0; if (mx > 319) mx = 319;
      int my = vm.mouse_y; if (my < 0) my = 0; if (my > 199) my = 199;
      vm.r[R_BX] = (u16)vm.mouse_buttons;
      vm.r[R_CX] = (u16)(mx * 2);
      vm.r[R_DX] = (u16)my;
    } else if (fn == 0x0004u) {
      vm.mouse_x = (int)(vm.r[R_CX] / 2u);
      vm.mouse_y = (int)vm.r[R_DX];
    } else if (fn == 0x000Bu) {
      vm.r[R_CX] = (u16)(s16)vm.mouse_dx;
      vm.r[R_DX] = (u16)(s16)vm.mouse_dy;
      vm.mouse_dx = 0; vm.mouse_dy = 0;
    }
    return;
  }
}

/* ---- Execute 1 x86-16 instruction (budget-aware for REP loops) ---- */
static void cpu_step(int *ran_ptr, int budget) {
  u16 start_ip = vm.ip;
  vm.cur_start_ip = start_ip;
  int seg_ovr = -1;
  int rep = 0; /* 1=REPNE, 2=REP/REPE */
  int op32 = 0; /* 386 66h operand-size override */
  u8 op = 0;
  for (int pfx = 0; pfx < 8; pfx++) {
    op = fetch8();
    if      (op == 0x26u) seg_ovr = S_ES;
    else if (op == 0x2Eu) seg_ovr = S_CS;
    else if (op == 0x36u) seg_ovr = S_SS;
    else if (op == 0x3Eu) seg_ovr = S_DS;
    else if (op == 0xF2u) rep = 1;
    else if (op == 0xF3u) rep = 2;
    else if (op == 0x66u) op32 = 1;
    else if (op == 0xF0u || op == 0x64u || op == 0x65u || op == 0x67u) { /* ignore prefix */ }
    else break;
  }

  /* 00..3F: ALU ops & segment push/pop & DAA/DAS/AAA/AAS */
  if (op < 0x40u) {
    int col = op & 7;
    int alu = (op >> 3) & 7;
    if (col == 0) { ModRM m = decode_modrm(seg_ovr); rm_wr8(&m, alu8(alu, rm_rd8(&m), get_r8(m.reg))); return; }
    if (col == 1) { ModRM m = decode_modrm(seg_ovr); if (op32) rm_wr32(&m, alu32(alu, rm_rd32(&m), get_r32(m.reg))); else rm_wr16(&m, alu16(alu, rm_rd16(&m), vm.r[m.reg])); return; }
    if (col == 2) { ModRM m = decode_modrm(seg_ovr); set_r8(m.reg, alu8(alu, get_r8(m.reg), rm_rd8(&m))); return; }
    if (col == 3) { ModRM m = decode_modrm(seg_ovr); if (op32) set_r32(m.reg, alu32(alu, get_r32(m.reg), rm_rd32(&m))); else vm.r[m.reg] = alu16(alu, vm.r[m.reg], rm_rd16(&m)); return; }
    if (col == 4) { u8 imm = fetch8(); set_r8(0, alu8(alu, get_r8(0), imm)); return; }
    if (col == 5) { if (op32) { u32 imm = fetch32(); set_r32(R_AX, alu32(alu, get_r32(R_AX), imm)); } else { u16 imm = fetch16(); vm.r[R_AX] = alu16(alu, vm.r[R_AX], imm); } return; }
    if (op == 0x06u) { push16(vm.s[S_ES]); return; }
    if (op == 0x07u) { vm.s[S_ES] = pop16(); return; }
    if (op == 0x0Eu) { push16(vm.s[S_CS]); return; }
    if (op == 0x16u) { push16(vm.s[S_SS]); return; }
    if (op == 0x17u) { vm.s[S_SS] = pop16(); return; }
    if (op == 0x1Eu) { push16(vm.s[S_DS]); return; }
    if (op == 0x1Fu) { vm.s[S_DS] = pop16(); return; }
    if (op == 0x27u || op == 0x2Fu) { /* DAA / DAS */
      u8 al = get_r8(0), old_al = al;
      int old_cf = (vm.flags & FL_CF) != 0, old_af = (vm.flags & FL_AF) != 0;
      vm.flags &= (u16)~(FL_CF | FL_AF);
      if (((al & 0x0Fu) > 9u) || old_af) {
        int tmp = (op == 0x27u) ? ((int)al + 6) : ((int)al - 6);
        al = (u8)tmp;
        if (old_cf || tmp < 0 || tmp > 0xFF) vm.flags |= FL_CF;
        vm.flags |= FL_AF;
      }
      if (old_al > 0x99u || old_cf) {
        al = (op == 0x27u) ? (u8)(al + 0x60u) : (u8)(al - 0x60u);
        vm.flags |= FL_CF;
      }
      set_r8(0, al);
      set_szp8(al);
      return;
    }
    if (op == 0x37u || op == 0x3Fu) { /* AAA / AAS */
      u8 al = get_r8(0), ah = get_r8(4);
      if (((al & 0x0Fu) > 9u) || (vm.flags & FL_AF)) {
        al = (op == 0x37u) ? (u8)(al + 6u) : (u8)(al - 6u);
        ah = (op == 0x37u) ? (u8)(ah + 1u) : (u8)(ah - 1u);
        vm.flags |= (FL_CF | FL_AF);
      } else {
        vm.flags &= (u16)~(FL_CF | FL_AF);
      }
      set_r8(0, (u8)(al & 0x0Fu));
      set_r8(4, ah);
      return;
    }
    if (op == 0x0Fu) {
      /* 2-byte 386 extensions: near Jcc, IMUL r16,rm16, MOVZX, MOVSX */
      u8 op2 = fetch8();
      if (op2 >= 0x80u && op2 <= 0x8Fu) {
        if (op32) {
          s32 rel = (s32)fetch32();
          if (cond_met(op2 & 15)) vm.ip = (u16)((u32)vm.ip + (u32)rel);
        } else {
          s16 rel = (s16)fetch16();
          if (cond_met(op2 & 15)) vm.ip = (u16)(vm.ip + rel);
        }
        return;
      }
      if (op2 == 0xAFu) {
        ModRM m = decode_modrm(seg_ovr);
        if (op32) {
          int64_t res = (int64_t)(s32)get_r32(m.reg) * (int64_t)(s32)rm_rd32(&m);
          set_r32(m.reg, (u32)res);
          int ov = (res != (int64_t)(s32)res);
          vm.flags = (u16)((vm.flags & ~(FL_CF | FL_OF)) | (ov ? (FL_CF | FL_OF) : 0u));
        } else {
          s32 res = (s32)(s16)vm.r[m.reg] * (s32)(s16)rm_rd16(&m);
          vm.r[m.reg] = (u16)res;
          int ov = (res < -32768 || res > 32767);
          vm.flags = (u16)((vm.flags & ~(FL_CF | FL_OF)) | (ov ? (FL_CF | FL_OF) : 0u));
        }
        return;
      }
      if (op2 == 0xB6u) { ModRM m = decode_modrm(seg_ovr); if (op32) set_r32(m.reg, (u32)rm_rd8(&m)); else vm.r[m.reg] = (u16)rm_rd8(&m); return; }
      if (op2 == 0xB7u) { ModRM m = decode_modrm(seg_ovr); if (op32) set_r32(m.reg, (u32)rm_rd16(&m)); else vm.r[m.reg] = rm_rd16(&m); return; }
      if (op2 == 0xBEu) { ModRM m = decode_modrm(seg_ovr); if (op32) set_r32(m.reg, (u32)(s32)(s8)rm_rd8(&m)); else vm.r[m.reg] = (u16)(s16)(s8)rm_rd8(&m); return; }
      if (op2 == 0xBFu) { ModRM m = decode_modrm(seg_ovr); if (op32) set_r32(m.reg, (u32)(s32)(s16)rm_rd16(&m)); else vm.r[m.reg] = rm_rd16(&m); return; }
      if (op2 >= 0x90u && op2 <= 0x9Fu) { ModRM m = decode_modrm(seg_ovr); rm_wr8(&m, cond_met(op2 & 15) ? 1u : 0u); return; }
      return;
    }
    return;
  }

  /* 40..4F: INC / DEC r16/r32 (preserve CF!) */
  if (op >= 0x40u && op <= 0x47u) {
    u16 cf = vm.flags & FL_CF;
    if (op32) set_r32(op & 7, alu32(0, get_r32(op & 7), 1u));
    else vm.r[op & 7] = alu16(0, vm.r[op & 7], 1u);
    vm.flags = (u16)((vm.flags & ~FL_CF) | cf);
    return;
  }
  if (op >= 0x48u && op <= 0x4Fu) {
    u16 cf = vm.flags & FL_CF;
    if (op32) set_r32(op & 7, alu32(5, get_r32(op & 7), 1u));
    else vm.r[op & 7] = alu16(5, vm.r[op & 7], 1u);
    vm.flags = (u16)((vm.flags & ~FL_CF) | cf);
    return;
  }

  /* 50..5F: PUSH / POP r16/r32 */
  if (op >= 0x50u && op <= 0x57u) { if (op32) push32(get_r32(op & 7)); else push16(vm.r[op & 7]); return; }
  if (op >= 0x58u && op <= 0x5Fu) { if (op32) set_r32(op & 7, pop32()); else vm.r[op & 7] = pop16(); return; }

  /* 60..6F: 186/386 PUSHA/PUSHAD, POPA/POPAD, PUSH imm, IMUL imm */
  if (op == 0x60u) {
    if (op32) {
      u32 esp0 = get_r32(R_SP);
      push32(get_r32(R_AX)); push32(get_r32(R_CX)); push32(get_r32(R_DX)); push32(get_r32(R_BX));
      push32(esp0); push32(get_r32(R_BP)); push32(get_r32(R_SI)); push32(get_r32(R_DI));
    } else {
      u16 sp0 = vm.r[R_SP];
      push16(vm.r[R_AX]); push16(vm.r[R_CX]); push16(vm.r[R_DX]); push16(vm.r[R_BX]);
      push16(sp0); push16(vm.r[R_BP]); push16(vm.r[R_SI]); push16(vm.r[R_DI]);
    }
    return;
  }
  if (op == 0x61u) {
    if (op32) {
      set_r32(R_DI, pop32()); set_r32(R_SI, pop32()); set_r32(R_BP, pop32()); (void)pop32();
      set_r32(R_BX, pop32()); set_r32(R_DX, pop32()); set_r32(R_CX, pop32()); set_r32(R_AX, pop32());
    } else {
      vm.r[R_DI] = pop16(); vm.r[R_SI] = pop16(); vm.r[R_BP] = pop16(); (void)pop16();
      vm.r[R_BX] = pop16(); vm.r[R_DX] = pop16(); vm.r[R_CX] = pop16(); vm.r[R_AX] = pop16();
    }
    return;
  }
  if (op == 0x68u) { if (op32) push32(fetch32()); else push16(fetch16()); return; }
  if (op == 0x6Au) { s8 imm = (s8)fetch8(); if (op32) push32((u32)(s32)imm); else push16((u16)(s16)imm); return; }
  if (op == 0x69u || op == 0x6Bu) {
    ModRM m = decode_modrm(seg_ovr);
    if (op32) {
      s32 imm = (op == 0x69u) ? (s32)fetch32() : (s32)(s8)fetch8();
      int64_t res = (int64_t)(s32)rm_rd32(&m) * (int64_t)imm;
      set_r32(m.reg, (u32)res);
      int ov = (res < -2147483648LL || res > 2147483647LL);
      vm.flags = (u16)((vm.flags & ~(FL_CF | FL_OF)) | (ov ? (FL_CF | FL_OF) : 0u));
    } else {
      s16 imm = (op == 0x69u) ? (s16)fetch16() : (s16)(s8)fetch8();
      s32 res = (s32)(s16)rm_rd16(&m) * (s32)imm;
      vm.r[m.reg] = (u16)res;
      int ov = (res < -32768 || res > 32767);
      vm.flags = (u16)((vm.flags & ~(FL_CF | FL_OF)) | (ov ? (FL_CF | FL_OF) : 0u));
    }
    return;
  }
  if (op >= 0x6Cu && op <= 0x6Fu) { /* INSB/INSW/OUTSB/OUTSW */
    int step = (vm.flags & FL_DF) ? -1 : 1;
    int sseg = (seg_ovr >= 0) ? seg_ovr : S_DS;
    int w = (op & 1);
    int delta = w ? step * 2 : step;
    u16 port = vm.r[R_DX];
    u32 count = rep ? vm.r[R_CX] : 1u;
    while (count > 0u) {
      if (op == 0x6Cu) { wr8(seg_off(vm.s[S_ES], vm.r[R_DI]), port_in8(port)); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0x6Du) { u16 v = (u16)(port_in8(port) | ((u16)port_in8((u16)(port + 1u)) << 8)); wr16(seg_off(vm.s[S_ES], vm.r[R_DI]), v); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0x6Eu) { port_out8(port, rd8(seg_off(vm.s[sseg], vm.r[R_SI]))); vm.r[R_SI] = (u16)(vm.r[R_SI] + delta); }
      else { u16 v = rd16(seg_off(vm.s[sseg], vm.r[R_SI])); port_out8(port, (u8)(v & 0xFFu)); port_out8((u16)(port + 1u), (u8)(v >> 8)); vm.r[R_SI] = (u16)(vm.r[R_SI] + delta); }
      count--;
      if (rep) vm.r[R_CX] = (u16)count;
      if (rep && count > 0u) {
        (*ran_ptr)++; vm.step_cnt++;
        if (*ran_ptr >= budget) { vm.ip = start_ip; return; }
      }
    }
    return;
  }

  /* 70..7F: Short Jcc */
  if (op >= 0x70u && op <= 0x7Fu) {
    s8 rel = (s8)fetch8();
    if (cond_met(op & 15)) vm.ip = (u16)(vm.ip + (s16)rel);
    return;
  }

  /* 80..8F */
  if (op == 0x80u || op == 0x82u) { ModRM m = decode_modrm(seg_ovr); u8 imm = fetch8(); rm_wr8(&m, alu8(m.reg, rm_rd8(&m), imm)); return; }
  if (op == 0x81u) { ModRM m = decode_modrm(seg_ovr); if (op32) { u32 imm = fetch32(); rm_wr32(&m, alu32(m.reg, rm_rd32(&m), imm)); } else { u16 imm = fetch16(); rm_wr16(&m, alu16(m.reg, rm_rd16(&m), imm)); } return; }
  if (op == 0x83u) { ModRM m = decode_modrm(seg_ovr); s8 imm8 = (s8)fetch8(); if (op32) rm_wr32(&m, alu32(m.reg, rm_rd32(&m), (u32)(s32)imm8)); else rm_wr16(&m, alu16(m.reg, rm_rd16(&m), (u16)(s16)imm8)); return; }
  if (op == 0x84u) { ModRM m = decode_modrm(seg_ovr); (void)alu8(4, rm_rd8(&m), get_r8(m.reg)); return; }
  if (op == 0x85u) { ModRM m = decode_modrm(seg_ovr); if (op32) (void)alu32(4, rm_rd32(&m), get_r32(m.reg)); else (void)alu16(4, rm_rd16(&m), vm.r[m.reg]); return; }
  if (op == 0x86u) { ModRM m = decode_modrm(seg_ovr); u8 t = rm_rd8(&m); rm_wr8(&m, get_r8(m.reg)); set_r8(m.reg, t); return; }
  if (op == 0x87u) { ModRM m = decode_modrm(seg_ovr); if (op32) { u32 t = rm_rd32(&m); rm_wr32(&m, get_r32(m.reg)); set_r32(m.reg, t); } else { u16 t = rm_rd16(&m); rm_wr16(&m, vm.r[m.reg]); vm.r[m.reg] = t; } return; }
  if (op == 0x88u) { ModRM m = decode_modrm(seg_ovr); rm_wr8(&m, get_r8(m.reg)); return; }
  if (op == 0x89u) { ModRM m = decode_modrm(seg_ovr); if (op32) rm_wr32(&m, get_r32(m.reg)); else rm_wr16(&m, vm.r[m.reg]); return; }
  if (op == 0x8Au) { ModRM m = decode_modrm(seg_ovr); set_r8(m.reg, rm_rd8(&m)); return; }
  if (op == 0x8Bu) { ModRM m = decode_modrm(seg_ovr); if (op32) set_r32(m.reg, rm_rd32(&m)); else vm.r[m.reg] = rm_rd16(&m); return; }
  if (op == 0x8Cu) { ModRM m = decode_modrm(seg_ovr); rm_wr16(&m, vm.s[m.reg & 3]); return; }
  if (op == 0x8Du) { /* LEA */
    u8 b = fetch8(); int mod = (b >> 6) & 3; int reg = (b >> 3) & 7; int rm = b & 7;
    u16 off = 0;
    if (mod == 0 && rm == 6) off = fetch16();
    else {
      switch (rm) {
        case 0: off = (u16)(vm.r[R_BX] + vm.r[R_SI]); break;
        case 1: off = (u16)(vm.r[R_BX] + vm.r[R_DI]); break;
        case 2: off = (u16)(vm.r[R_BP] + vm.r[R_SI]); break;
        case 3: off = (u16)(vm.r[R_BP] + vm.r[R_DI]); break;
        case 4: off = vm.r[R_SI]; break; case 5: off = vm.r[R_DI]; break;
        case 6: off = vm.r[R_BP]; break; case 7: off = vm.r[R_BX]; break;
      }
      if (mod == 1) off = (u16)(off + (s16)(s8)fetch8());
      else if (mod == 2) off = (u16)(off + fetch16());
    }
    if (op32) set_r32(reg, (u32)off);
    else vm.r[reg] = off;
    return;
  }
  if (op == 0x8Eu) { ModRM m = decode_modrm(seg_ovr); vm.s[m.reg & 3] = rm_rd16(&m); return; }
  if (op == 0x8Fu) { ModRM m = decode_modrm(seg_ovr); if (op32) rm_wr32(&m, pop32()); else rm_wr16(&m, pop16()); return; }

  /* 90..9F: NOP/XCHG AX/EAX, CBW/CWDE, CWD/CDQ, PUSHF/PUSHFD, POPF/POPFD, SAHF, LAHF */
  if (op >= 0x90u && op <= 0x97u) { if (op32) { u32 t = get_r32(R_AX); set_r32(R_AX, get_r32(op & 7)); set_r32(op & 7, t); } else { u16 t = vm.r[R_AX]; vm.r[R_AX] = vm.r[op & 7]; vm.r[op & 7] = t; } return; }
  if (op == 0x98u) { if (op32) set_r32(R_AX, (u32)(s32)(s16)vm.r[R_AX]); else vm.r[R_AX] = (u16)(s16)(s8)(vm.r[R_AX] & 0xFFu); return; }
  if (op == 0x99u) { if (op32) set_r32(R_DX, (get_r32(R_AX) & 0x80000000u) ? 0xFFFFFFFFu : 0u); else vm.r[R_DX] = (vm.r[R_AX] & 0x8000u) ? 0xFFFFu : 0x0000u; return; }
  if (op == 0x9Au) { u16 nip = fetch16(); u16 ncs = fetch16(); push16(vm.s[S_CS]); push16(vm.ip); vm.s[S_CS] = ncs; vm.ip = nip; return; }
  if (op == 0x9Cu) { if (op32) push32((u32)(vm.flags | 0x0002u)); else push16((u16)(vm.flags | 0x0002u)); return; }
  if (op == 0x9Du) { if (op32) vm.flags = (u16)((pop32() & 0xFFFFu) | 0x0002u); else vm.flags = (u16)(pop16() | 0x0002u); return; }
  if (op == 0x9Eu) { vm.flags = (u16)((vm.flags & 0xFF00u) | ((vm.r[R_AX] >> 8) & 0xD5u) | 0x02u); return; }
  if (op == 0x9Fu) { set_r8(4, (u8)((vm.flags & 0xD5u) | 0x02u)); return; }

  /* A0..AF: Direct mem MOV, String ops (16-bit & 386 66h 32-bit), TEST AL/AX/EAX */
  if (op >= 0xA0u && op <= 0xA3u) {
    u16 off = fetch16();
    u32 a = seg_off(vm.s[seg_ovr >= 0 ? seg_ovr : S_DS], off);
    if (op == 0xA0u) set_r8(0, rd8(a));
    else if (op == 0xA1u) { if (op32) set_r32(R_AX, rd32(a)); else vm.r[R_AX] = rd16(a); }
    else if (op == 0xA2u) wr8(a, get_r8(0));
    else { if (op32) wr32(a, get_r32(R_AX)); else wr16(a, vm.r[R_AX]); }
    return;
  }
  if (op == 0xA8u) { (void)alu8(4, get_r8(0), fetch8()); return; }
  if (op == 0xA9u) { if (op32) (void)alu32(4, get_r32(R_AX), fetch32()); else (void)alu16(4, vm.r[R_AX], fetch16()); return; }
  if (op == 0xA4u || op == 0xA5u || op == 0xA6u || op == 0xA7u ||
      op == 0xAAu || op == 0xABu || op == 0xACu || op == 0xADu || op == 0xAEu || op == 0xAFu) {
    int step = (vm.flags & FL_DF) ? -1 : 1;
    int sseg = (seg_ovr >= 0) ? seg_ovr : S_DS;
    int w = (op & 1);
    int delta = w ? (op32 ? step * 4 : step * 2) : step;
    u32 count = rep ? vm.r[R_CX] : 1u;
    while (count > 0u) {
      if (op == 0xA4u) { wr8(seg_off(vm.s[S_ES], vm.r[R_DI]), rd8(seg_off(vm.s[sseg], vm.r[R_SI]))); vm.r[R_SI] = (u16)(vm.r[R_SI] + delta); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0xA5u) { if (op32) wr32(seg_off(vm.s[S_ES], vm.r[R_DI]), rd32(seg_off(vm.s[sseg], vm.r[R_SI]))); else wr16(seg_off(vm.s[S_ES], vm.r[R_DI]), rd16(seg_off(vm.s[sseg], vm.r[R_SI]))); vm.r[R_SI] = (u16)(vm.r[R_SI] + delta); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0xAAu) { wr8(seg_off(vm.s[S_ES], vm.r[R_DI]), get_r8(0)); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0xABu) { if (op32) wr32(seg_off(vm.s[S_ES], vm.r[R_DI]), get_r32(R_AX)); else wr16(seg_off(vm.s[S_ES], vm.r[R_DI]), vm.r[R_AX]); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0xACu) { set_r8(0, rd8(seg_off(vm.s[sseg], vm.r[R_SI]))); vm.r[R_SI] = (u16)(vm.r[R_SI] + delta); }
      else if (op == 0xADu) { if (op32) set_r32(R_AX, rd32(seg_off(vm.s[sseg], vm.r[R_SI]))); else vm.r[R_AX] = rd16(seg_off(vm.s[sseg], vm.r[R_SI])); vm.r[R_SI] = (u16)(vm.r[R_SI] + delta); }
      else if (op == 0xA6u) { (void)alu8(7, rd8(seg_off(vm.s[sseg], vm.r[R_SI])), rd8(seg_off(vm.s[S_ES], vm.r[R_DI]))); vm.r[R_SI] = (u16)(vm.r[R_SI] + delta); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0xA7u) { if (op32) (void)alu32(7, rd32(seg_off(vm.s[sseg], vm.r[R_SI])), rd32(seg_off(vm.s[S_ES], vm.r[R_DI]))); else (void)alu16(7, rd16(seg_off(vm.s[sseg], vm.r[R_SI])), rd16(seg_off(vm.s[S_ES], vm.r[R_DI]))); vm.r[R_SI] = (u16)(vm.r[R_SI] + delta); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0xAEu) { (void)alu8(7, get_r8(0), rd8(seg_off(vm.s[S_ES], vm.r[R_DI]))); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      else if (op == 0xAFu) { if (op32) (void)alu32(7, get_r32(R_AX), rd32(seg_off(vm.s[S_ES], vm.r[R_DI]))); else (void)alu16(7, vm.r[R_AX], rd16(seg_off(vm.s[S_ES], vm.r[R_DI]))); vm.r[R_DI] = (u16)(vm.r[R_DI] + delta); }
      count--;
      if (rep) vm.r[R_CX] = (u16)count;
      if (rep && (op == 0xA6u || op == 0xA7u || op == 0xAEu || op == 0xAFu)) {
        int zf = (vm.flags & FL_ZF) != 0;
        if ((rep == 2 && !zf) || (rep == 1 && zf)) break;
      }
      if (rep && count > 0u) {
        (*ran_ptr)++; vm.step_cnt++;
        if (*ran_ptr >= budget) { vm.ip = start_ip; return; }
      }
    }
    return;
  }

  /* B0..BF: MOV reg, imm (8/16/32) */
  if (op >= 0xB0u && op <= 0xB7u) { set_r8(op & 7, fetch8()); return; }
  if (op >= 0xB8u && op <= 0xBFu) { if (op32) set_r32(op & 7, fetch32()); else vm.r[op & 7] = fetch16(); return; }

  /* C0..CF */
  if (op == 0xC0u) { ModRM m = decode_modrm(seg_ovr); u8 c = fetch8(); rm_wr8(&m, shift8(m.reg, rm_rd8(&m), c)); return; }
  if (op == 0xC1u) { ModRM m = decode_modrm(seg_ovr); u8 c = fetch8(); if (op32) rm_wr32(&m, shift32(m.reg, rm_rd32(&m), c)); else rm_wr16(&m, shift16(m.reg, rm_rd16(&m), c)); return; }
  if (op == 0xC2u) { u16 n = fetch16(); vm.ip = op32 ? (u16)(pop32() & 0xFFFFu) : pop16(); vm.r[R_SP] = (u16)(vm.r[R_SP] + n); return; }
  if (op == 0xC3u) { vm.ip = op32 ? (u16)(pop32() & 0xFFFFu) : pop16(); return; }
  if (op == 0xC4u || op == 0xC5u) { /* LES / LDS */
    ModRM m = decode_modrm(seg_ovr);
    vm.r[m.reg] = rd16(m.addr);
    vm.s[op == 0xC4u ? S_ES : S_DS] = rd16(m.addr + 2u);
    return;
  }
  if (op == 0xC6u) { ModRM m = decode_modrm(seg_ovr); rm_wr8(&m, fetch8()); return; }
  if (op == 0xC7u) { ModRM m = decode_modrm(seg_ovr); if (op32) rm_wr32(&m, fetch32()); else rm_wr16(&m, fetch16()); return; }
  if (op == 0xC8u) { u16 sz = fetch16(); (void)fetch8(); push16(vm.r[R_BP]); vm.r[R_BP] = vm.r[R_SP]; vm.r[R_SP] = (u16)(vm.r[R_SP] - sz); return; }
  if (op == 0xC9u) { vm.r[R_SP] = vm.r[R_BP]; vm.r[R_BP] = pop16(); return; }
  if (op == 0xCAu) { u16 n = fetch16(); vm.ip = pop16(); vm.s[S_CS] = pop16(); vm.r[R_SP] = (u16)(vm.r[R_SP] + n); return; }
  if (op == 0xCBu) { vm.ip = pop16(); vm.s[S_CS] = pop16(); return; }
  if (op == 0xCCu) { handle_int(3u); return; }
  if (op == 0xCDu) { u8 iv = fetch8(); handle_int(iv); return; }
  if (op == 0xCFu) { vm.ip = pop16(); vm.s[S_CS] = pop16(); vm.flags = (u16)(pop16() | 0x0002u); return; }

  /* D0..DF: Shifts, SALC, XLAT */
  if (op == 0xD0u) { ModRM m = decode_modrm(seg_ovr); rm_wr8(&m, shift8(m.reg, rm_rd8(&m), 1)); return; }
  if (op == 0xD1u) { ModRM m = decode_modrm(seg_ovr); if (op32) rm_wr32(&m, shift32(m.reg, rm_rd32(&m), 1)); else rm_wr16(&m, shift16(m.reg, rm_rd16(&m), 1)); return; }
  if (op == 0xD2u) { ModRM m = decode_modrm(seg_ovr); rm_wr8(&m, shift8(m.reg, rm_rd8(&m), get_r8(1))); return; }
  if (op == 0xD3u) { ModRM m = decode_modrm(seg_ovr); if (op32) rm_wr32(&m, shift32(m.reg, rm_rd32(&m), get_r8(1))); else rm_wr16(&m, shift16(m.reg, rm_rd16(&m), get_r8(1))); return; }
  if (op == 0xD4u) { /* AAM (dividing by 0 triggers INT 0 / Divide overflow just like DIV) */
    u8 base = fetch8();
    if (base == 0u) {
      u16 ip0 = rd16(0u), cs0 = rd16(2u);
      if ((ip0 | cs0) != 0u) { push16((u16)(vm.flags | 0x0002u)); push16(vm.s[S_CS]); push16(vm.ip); vm.flags &= (u16)~FL_IF; vm.s[S_CS] = cs0; vm.ip = ip0; }
      else { const char *msg = "Divide overflow\r\n"; while (*msg) con_putc((u8)*msg++); vm.halted = 1; vm.exit_code = 1; }
      return;
    }
    u8 al = get_r8(0);
    set_r8(4, (u8)(al / base));
    set_r8(0, (u8)(al % base));
    set_szp8(get_r8(0));
    return;
  }
  if (op == 0xD5u) { u8 base = fetch8(); u8 res = (u8)((get_r8(4) * base + get_r8(0)) & 0xFFu); set_r8(0, res); set_r8(4, 0u); set_szp8(res); return; } /* AAD */
  if (op == 0xD6u) { set_r8(0, (vm.flags & FL_CF) ? 0xFFu : 0x00u); return; } /* SALC */
  if (op == 0xD7u) { set_r8(0, rd8(seg_off(vm.s[seg_ovr >= 0 ? seg_ovr : S_DS], (u16)(vm.r[R_BX] + get_r8(0))))); return; }
  if (op >= 0xD8u && op <= 0xDFu) { (void)decode_modrm(seg_ovr); return; } /* x87 FPU escape: consume ModRM safely */

  /* E0..EF: LOOP, JCXZ, IN/OUT, CALL/JMP */
  if (op >= 0xE0u && op <= 0xE2u) {
    s8 rel = (s8)fetch8();
    vm.r[R_CX] = (u16)(vm.r[R_CX] - 1u);
    int zf = (vm.flags & FL_ZF) != 0;
    if (vm.r[R_CX] != 0u && (op == 0xE2u || (op == 0xE1u && zf) || (op == 0xE0u && !zf)))
      vm.ip = (u16)(vm.ip + (s16)rel);
    return;
  }
  if (op == 0xE3u) { s8 rel = (s8)fetch8(); if (vm.r[R_CX] == 0u) vm.ip = (u16)(vm.ip + (s16)rel); return; }
  if (op == 0xE4u) { set_r8(0, port_in8(fetch8())); return; }
  if (op == 0xE5u) { u8 p = fetch8(); vm.r[R_AX] = (u16)(port_in8(p) | ((u16)port_in8((u16)(p + 1u)) << 8)); return; }
  if (op == 0xE6u) { port_out8(fetch8(), get_r8(0)); return; }
  if (op == 0xE7u) { u8 p = fetch8(); port_out8(p, get_r8(0)); port_out8((u16)(p + 1u), get_r8(4)); return; }
  if (op == 0xE8u) {
    if (op32) { s32 rel = (s32)fetch32(); push32((u32)vm.ip); vm.ip = (u16)((u32)vm.ip + (u32)rel); }
    else { s16 rel = (s16)fetch16(); push16(vm.ip); vm.ip = (u16)(vm.ip + rel); }
    return;
  }
  if (op == 0xE9u) {
    if (op32) { s32 rel = (s32)fetch32(); vm.ip = (u16)((u32)vm.ip + (u32)rel); }
    else { s16 rel = (s16)fetch16(); vm.ip = (u16)(vm.ip + rel); }
    return;
  }
  if (op == 0xEAu) { u16 nip = fetch16(); u16 ncs = fetch16(); vm.ip = nip; vm.s[S_CS] = ncs; return; }
  if (op == 0xEBu) { s8 rel = (s8)fetch8(); vm.ip = (u16)(vm.ip + (s16)rel); return; }
  if (op == 0xECu) { set_r8(0, port_in8(vm.r[R_DX])); return; }
  if (op == 0xEDu) { u16 p = vm.r[R_DX]; vm.r[R_AX] = (u16)(port_in8(p) | ((u16)port_in8((u16)(p + 1u)) << 8)); return; }
  if (op == 0xEEu) { port_out8(vm.r[R_DX], get_r8(0)); return; }
  if (op == 0xEFu) { u16 p = vm.r[R_DX]; port_out8(p, get_r8(0)); port_out8((u16)(p + 1u), get_r8(4)); return; }

  /* F0..FF */
  if (op == 0xF4u) { vm.vsync_hit = 1; return; } /* HLT -> pause until next frame */
  if (op == 0xF5u) { vm.flags ^= FL_CF; return; }
  if (op == 0xF8u) { vm.flags &= (u16)~FL_CF; return; }
  if (op == 0xF9u) { vm.flags |= FL_CF; return; }
  if (op == 0xFAu) { vm.flags &= (u16)~FL_IF; return; }
  if (op == 0xFBu) { vm.flags |= FL_IF; return; }
  if (op == 0xFCu) { vm.flags &= (u16)~FL_DF; return; }
  if (op == 0xFDu) { vm.flags |= FL_DF; return; }

  if (op == 0xF6u) {
    ModRM m = decode_modrm(seg_ovr);
    u8 v = rm_rd8(&m);
    switch (m.reg) {
      case 0: case 1: (void)alu8(4, v, fetch8()); break;
      case 2: rm_wr8(&m, (u8)~v); break;
      case 3: rm_wr8(&m, alu8(5, 0u, v)); break;
      case 4: { u16 res = (u16)get_r8(0) * (u16)v; vm.r[R_AX] = res; vm.flags = (u16)((vm.flags & ~(FL_CF|FL_OF)) | ((res >> 8) ? (FL_CF|FL_OF) : 0u)); break; }
      case 5: { s16 res = (s16)(s8)get_r8(0) * (s16)(s8)v; vm.r[R_AX] = (u16)res; int ov = (res != (s16)(s8)res); vm.flags = (u16)((vm.flags & ~(FL_CF|FL_OF)) | (ov ? (FL_CF|FL_OF) : 0u)); break; }
      case 6: {
        int err = (v == 0);
        if (!err) {
          u16 q = vm.r[R_AX] / v, r = vm.r[R_AX] % v;
          if (q <= 0xFFu) { set_r8(0, (u8)q); set_r8(4, (u8)r); }
          else err = 1;
        }
        if (err) {
          u16 ip0 = rd16(0u), cs0 = rd16(2u);
          if ((ip0 | cs0) != 0u) { push16(vm.flags); push16(vm.s[S_CS]); push16(vm.ip); vm.flags &= (u16)~FL_IF; vm.s[S_CS] = cs0; vm.ip = ip0; }
          else { const char *msg = "Divide overflow\r\n"; while (*msg) con_putc((u8)*msg++); vm.halted = 1; vm.exit_code = 1; }
        }
        break;
      }
      case 7: {
        int err = (v == 0);
        if (!err) {
          int num = (int)(s16)vm.r[R_AX], den = (int)(s8)v;
          int q = num / den, r = num % den;
          if (q >= -128 && q <= 127) { set_r8(0, (u8)(s8)q); set_r8(4, (u8)(s8)r); }
          else err = 1;
        }
        if (err) {
          u16 ip0 = rd16(0u), cs0 = rd16(2u);
          if ((ip0 | cs0) != 0u) { push16(vm.flags); push16(vm.s[S_CS]); push16(vm.ip); vm.flags &= (u16)~FL_IF; vm.s[S_CS] = cs0; vm.ip = ip0; }
          else { const char *msg = "Divide overflow\r\n"; while (*msg) con_putc((u8)*msg++); vm.halted = 1; vm.exit_code = 1; }
        }
        break;
      }
    }
    return;
  }
  if (op == 0xF7u) {
    ModRM m = decode_modrm(seg_ovr);
    if (op32) {
      u32 v = rm_rd32(&m);
      switch (m.reg) {
        case 0: case 1: (void)alu32(4, v, fetch32()); break;
        case 2: rm_wr32(&m, ~v); break;
        case 3: rm_wr32(&m, alu32(5, 0u, v)); break;
        case 4: { uint64_t res = (uint64_t)get_r32(R_AX) * (uint64_t)v; set_r32(R_AX, (u32)res); set_r32(R_DX, (u32)(res >> 32)); vm.flags = (u16)((vm.flags & ~(FL_CF|FL_OF)) | ((res >> 32) ? (FL_CF|FL_OF) : 0u)); break; }
        case 5: { int64_t res = (int64_t)(s32)get_r32(R_AX) * (int64_t)(s32)v; set_r32(R_AX, (u32)res); set_r32(R_DX, (u32)((uint64_t)res >> 32)); int ov = (res != (int64_t)(s32)res); vm.flags = (u16)((vm.flags & ~(FL_CF|FL_OF)) | (ov ? (FL_CF|FL_OF) : 0u)); break; }
        case 6: {
          int err = (v == 0u);
          if (!err) {
            uint64_t num = ((uint64_t)get_r32(R_DX) << 32) | (uint64_t)get_r32(R_AX);
            uint64_t q = num / v, r = num % v;
            if (q <= 0xFFFFFFFFULL) { set_r32(R_AX, (u32)q); set_r32(R_DX, (u32)r); }
            else err = 1;
          }
          if (err) {
            u16 ip0 = rd16(0u), cs0 = rd16(2u);
            if ((ip0 | cs0) != 0u) { push16(vm.flags); push16(vm.s[S_CS]); push16(vm.ip); vm.flags &= (u16)~FL_IF; vm.s[S_CS] = cs0; vm.ip = ip0; }
            else { const char *msg = "Divide overflow\r\n"; while (*msg) con_putc((u8)*msg++); vm.halted = 1; vm.exit_code = 1; }
          }
          break;
        }
        case 7: {
          int err = (v == 0u);
          if (!err) {
            int64_t num = (int64_t)(((uint64_t)get_r32(R_DX) << 32) | (uint64_t)get_r32(R_AX));
            int64_t den = (int64_t)(s32)v;
            if (den == -1 && num == (-9223372036854775807LL - 1LL)) err = 1;
            else {
              int64_t q = num / den, r = num % den;
              if (q >= -2147483648LL && q <= 2147483647LL) { set_r32(R_AX, (u32)(s32)q); set_r32(R_DX, (u32)(s32)r); }
              else err = 1;
            }
          }
          if (err) {
            u16 ip0 = rd16(0u), cs0 = rd16(2u);
            if ((ip0 | cs0) != 0u) { push16(vm.flags); push16(vm.s[S_CS]); push16(vm.ip); vm.flags &= (u16)~FL_IF; vm.s[S_CS] = cs0; vm.ip = ip0; }
            else { const char *msg = "Divide overflow\r\n"; while (*msg) con_putc((u8)*msg++); vm.halted = 1; vm.exit_code = 1; }
          }
          break;
        }
      }
      return;
    }
    u16 v = rm_rd16(&m);
    switch (m.reg) {
      case 0: case 1: (void)alu16(4, v, fetch16()); break;
      case 2: rm_wr16(&m, (u16)~v); break;
      case 3: rm_wr16(&m, alu16(5, 0u, v)); break;
      case 4: { u32 res = (u32)vm.r[R_AX] * (u32)v; vm.r[R_AX] = (u16)res; vm.r[R_DX] = (u16)(res >> 16); vm.flags = (u16)((vm.flags & ~(FL_CF|FL_OF)) | (vm.r[R_DX] ? (FL_CF|FL_OF) : 0u)); break; }
      case 5: { s32 res = (s32)(s16)vm.r[R_AX] * (s32)(s16)v; vm.r[R_AX] = (u16)res; vm.r[R_DX] = (u16)(res >> 16); int ov = (res != (s32)(s16)res); vm.flags = (u16)((vm.flags & ~(FL_CF|FL_OF)) | (ov ? (FL_CF|FL_OF) : 0u)); break; }
      case 6: {
        int err = (v == 0);
        if (!err) {
          u32 num = ((u32)vm.r[R_DX] << 16) | vm.r[R_AX];
          u32 q = num / v, r = num % v;
          if (q <= 0xFFFFu) { vm.r[R_AX] = (u16)q; vm.r[R_DX] = (u16)r; }
          else err = 1;
        }
        if (err) {
          u16 ip0 = rd16(0u), cs0 = rd16(2u);
          if ((ip0 | cs0) != 0u) { push16(vm.flags); push16(vm.s[S_CS]); push16(vm.ip); vm.flags &= (u16)~FL_IF; vm.s[S_CS] = cs0; vm.ip = ip0; }
          else { const char *msg = "Divide overflow\r\n"; while (*msg) con_putc((u8)*msg++); vm.halted = 1; vm.exit_code = 1; }
        }
        break;
      }
      case 7: {
        int err = (v == 0);
        if (!err) {
          int64_t num = (int64_t)(s32)(((u32)vm.r[R_DX] << 16) | vm.r[R_AX]);
          int64_t den = (int64_t)(s16)v;
          int64_t q = num / den, r = num % den;
          if (q >= -32768 && q <= 32767) { vm.r[R_AX] = (u16)(s16)q; vm.r[R_DX] = (u16)(s16)r; }
          else err = 1;
        }
        if (err) {
          u16 ip0 = rd16(0u), cs0 = rd16(2u);
          if ((ip0 | cs0) != 0u) { push16(vm.flags); push16(vm.s[S_CS]); push16(vm.ip); vm.flags &= (u16)~FL_IF; vm.s[S_CS] = cs0; vm.ip = ip0; }
          else { const char *msg = "Divide overflow\r\n"; while (*msg) con_putc((u8)*msg++); vm.halted = 1; vm.exit_code = 1; }
        }
        break;
      }
    }
    return;
  }
  if (op == 0xFEu) {
    ModRM m = decode_modrm(seg_ovr);
    u16 cf = vm.flags & FL_CF;
    if (m.reg == 0) rm_wr8(&m, alu8(0, rm_rd8(&m), 1u));
    else if (m.reg == 1) rm_wr8(&m, alu8(5, rm_rd8(&m), 1u));
    vm.flags = (u16)((vm.flags & ~FL_CF) | cf);
    return;
  }
  if (op == 0xFFu) {
    ModRM m = decode_modrm(seg_ovr);
    if (m.reg == 0 || m.reg == 1) {
      u16 cf = vm.flags & FL_CF;
      if (op32) rm_wr32(&m, alu32(m.reg == 0 ? 0 : 5, rm_rd32(&m), 1u));
      else rm_wr16(&m, alu16(m.reg == 0 ? 0 : 5, rm_rd16(&m), 1u));
      vm.flags = (u16)((vm.flags & ~FL_CF) | cf);
    } else if (m.reg == 2) {
      if (op32) { u32 tgt = rm_rd32(&m); push32((u32)vm.ip); vm.ip = (u16)(tgt & 0xFFFFu); }
      else { u16 tgt = rm_rd16(&m); push16(vm.ip); vm.ip = tgt; }
    }
    else if (m.reg == 3 && m.is_mem) { u16 nip = rd16(m.addr); u16 ncs = rd16(m.addr + 2u); push16(vm.s[S_CS]); push16(vm.ip); vm.s[S_CS] = ncs; vm.ip = nip; }
    else if (m.reg == 4) { vm.ip = op32 ? (u16)(rm_rd32(&m) & 0xFFFFu) : rm_rd16(&m); }
    else if (m.reg == 5 && m.is_mem) { vm.ip = rd16(m.addr); vm.s[S_CS] = rd16(m.addr + 2u); }
    else if (m.reg == 6) { if (op32) push32(rm_rd32(&m)); else push16(rm_rd16(&m)); }
    return;
  }
}

/* ---- Cross-OS Zero-Library Audio Synthesizer (22050 Hz 16-bit PCM) ---- */
#if defined(__APPLE__)
typedef struct {
  double   mSampleRate;
  uint32_t mFormatID;
  uint32_t mFormatFlags;
  uint32_t mBytesPerPacket;
  uint32_t mFramesPerPacket;
  uint32_t mBytesPerFrame;
  uint32_t mChannelsPerFrame;
  uint32_t mBitsPerChannel;
  uint32_t mReserved;
} DosMacASBD;

typedef struct {
  uint32_t mAudioDataBytesCapacity;
  void    *mAudioData;
  uint32_t mAudioDataByteSize;
  void    *mUserData;
  uint32_t mPacketDescriptionCapacity;
  void    *mPacketDescriptions;
  uint32_t mPacketDescriptionCount;
} DosMacAQBuf;

typedef void (*DosMacAQCb)(void *, void *, void *);
typedef int32_t (*DosMacAQNewOut)(const DosMacASBD *, DosMacAQCb, void *, void *, void *, uint32_t, void **);
typedef int32_t (*DosMacAQAlloc)(void *, uint32_t, void **);
typedef int32_t (*DosMacAQEnq)(void *, void *, uint32_t, const void *);
typedef int32_t (*DosMacAQStart)(void *, const void *);
typedef int32_t (*DosMacAQStop)(void *, uint8_t);
typedef int32_t (*DosMacAQDisp)(void *, uint8_t);

static struct {
  int init, ok;
  DosMacAQNewOut new_out;
  DosMacAQAlloc  alloc_buf;
  DosMacAQEnq    enq_buf;
  DosMacAQStart  start;
  DosMacAQStop   stop;
  DosMacAQDisp   dispose;
} g_dos_mac_aud;

static int dos_mac_aud_init(void) {
  if (g_dos_mac_aud.init) return g_dos_mac_aud.ok;
  g_dos_mac_aud.init = 1;
  void *h = dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox", RTLD_LAZY);
  if (!h) return 0;
  void *s1 = dlsym(h, "AudioQueueNewOutput");
  void *s2 = dlsym(h, "AudioQueueAllocateBuffer");
  void *s3 = dlsym(h, "AudioQueueEnqueueBuffer");
  void *s4 = dlsym(h, "AudioQueueStart");
  void *s5 = dlsym(h, "AudioQueueStop");
  void *s6 = dlsym(h, "AudioQueueDispose");
  if (!s1 || !s2 || !s3 || !s4 || !s5 || !s6) return 0;
  memcpy(&g_dos_mac_aud.new_out,   &s1, sizeof(s1));
  memcpy(&g_dos_mac_aud.alloc_buf, &s2, sizeof(s2));
  memcpy(&g_dos_mac_aud.enq_buf,   &s3, sizeof(s3));
  memcpy(&g_dos_mac_aud.start,     &s4, sizeof(s4));
  memcpy(&g_dos_mac_aud.stop,      &s5, sizeof(s5));
  memcpy(&g_dos_mac_aud.dispose,   &s6, sizeof(s6));
  g_dos_mac_aud.ok = 1;
  return 1;
}

static void dos_mac_aq_cb(void *ud, void *aq, void *buf) {
  (void)ud; (void)aq;
  DosMacAQBuf *b = (DosMacAQBuf *)buf;
  if (b && b->mUserData) __atomic_store_n((int *)b->mUserData, 0, __ATOMIC_RELEASE);
}
#endif

#if defined(_WIN32)
#pragma pack(push, 1)
typedef struct {
  WORD  wFormatTag;
  WORD  nChannels;
  DWORD nSamplesPerSec;
  DWORD nAvgBytesPerSec;
  WORD  nBlockAlign;
  WORD  wBitsPerSample;
  WORD  cbSize;
} DosWinWaveFmt;
#pragma pack(pop)

typedef struct DosWinWaveHdr_s {
  char *lpData;
  DWORD dwBufferLength;
  DWORD dwBytesRecorded;
  uintptr_t dwUser;
  DWORD dwFlags;
  DWORD dwLoops;
  struct DosWinWaveHdr_s *lpNext;
  uintptr_t reserved;
} DosWinWaveHdr;

typedef UINT (WINAPI *DosWinWOOpen)(void **, UINT, const void *, uintptr_t, uintptr_t, DWORD);
typedef UINT (WINAPI *DosWinWOPrep)(void *, void *, UINT);
typedef UINT (WINAPI *DosWinWOWrite)(void *, void *, UINT);
typedef UINT (WINAPI *DosWinWOUnprep)(void *, void *, UINT);
typedef UINT (WINAPI *DosWinWOReset)(void *);
typedef UINT (WINAPI *DosWinWOClose)(void *);

static struct {
  int init, ok;
  DosWinWOOpen   open;
  DosWinWOPrep   prep;
  DosWinWOWrite  write;
  DosWinWOUnprep unprep;
  DosWinWOReset  reset;
  DosWinWOClose  close;
} g_dos_win_aud;

static int dos_win_aud_init(void) {
  if (g_dos_win_aud.init) return g_dos_win_aud.ok;
  g_dos_win_aud.init = 1;
  HMODULE h = LoadLibraryA("winmm.dll");
  if (!h) return 0;
  FARPROC s1 = GetProcAddress(h, "waveOutOpen");
  FARPROC s2 = GetProcAddress(h, "waveOutPrepareHeader");
  FARPROC s3 = GetProcAddress(h, "waveOutWrite");
  FARPROC s4 = GetProcAddress(h, "waveOutUnprepareHeader");
  FARPROC s5 = GetProcAddress(h, "waveOutReset");
  FARPROC s6 = GetProcAddress(h, "waveOutClose");
  if (!s1 || !s2 || !s3 || !s4 || !s5 || !s6) return 0;
  memcpy(&g_dos_win_aud.open,   &s1, sizeof(s1));
  memcpy(&g_dos_win_aud.prep,   &s2, sizeof(s2));
  memcpy(&g_dos_win_aud.write,  &s3, sizeof(s3));
  memcpy(&g_dos_win_aud.unprep, &s4, sizeof(s4));
  memcpy(&g_dos_win_aud.reset,  &s5, sizeof(s5));
  memcpy(&g_dos_win_aud.close,  &s6, sizeof(s6));
  g_dos_win_aud.ok = 1;
  return 1;
}
#endif

static int audio_probe_os(const char **out_name) {
#if defined(__APPLE__)
  *out_name = "coreaudio";
  return dos_mac_aud_init();
#elif defined(_WIN32)
  *out_name = "winmm";
  return dos_win_aud_init();
#else
  static const char *const bins[] = { "paplay", "pw-cat", "aplay", NULL };
  for (int i = 0; bins[i]; i++) {
    char chk[128];
    snprintf(chk, sizeof(chk), "command -v %s >/dev/null 2>&1", bins[i]);
    if (system(chk) == 0) { *out_name = bins[i]; return 1; }
  }
  *out_name = "headless";
  return 1;
#endif
}

#if !defined(_WIN32) && !defined(__APPLE__)
static const char *const g_dos_lin_bins[] = { "paplay", "pw-cat", "aplay", NULL };
static const char *const g_dos_lin_cmds[] = {
  "exec paplay --raw --rate=22050 --channels=1 --format=s16le --latency-msec=40 >/dev/null 2>&1",
  "exec pw-cat -p --raw --rate=22050 --channels=1 --format=s16 - >/dev/null 2>&1",
  "exec aplay -q -f S16_LE -r 22050 -c 1 -B 50000 >/dev/null 2>&1",
  NULL
};

static int dos_linux_audio_try_from(int start_idx) {
  for (int i = start_idx; g_dos_lin_bins[i]; i++) {
    char chk[128];
    snprintf(chk, sizeof(chk), "command -v %s >/dev/null 2>&1", g_dos_lin_bins[i]);
    if (system(chk) == 0) {
      vm.audio_pipe = popen(g_dos_lin_cmds[i], "w");
      if (vm.audio_pipe) {
        vm.audio_lin_idx = i;
        vm.audio_enabled = 1;
        vm.audio_backend = g_dos_lin_bins[i];
        return 1;
      }
    }
  }
  vm.audio_pipe = NULL;
  vm.audio_enabled = 0;
  vm.audio_backend = "none";
  return 0;
}
#endif

static void audio_open(void) {
  vm.audio_backend = "headless";
#if defined(__APPLE__)
  if (!dos_mac_aud_init()) return;
  DosMacASBD fmt;
  memset(&fmt, 0, sizeof(fmt));
  fmt.mSampleRate = 22050.0;
  fmt.mFormatID = 0x6C70636Du; /* 'lpcm' */
  fmt.mFormatFlags = 12u;      /* signed int | packed */
  fmt.mBytesPerPacket = 2u;
  fmt.mFramesPerPacket = 1u;
  fmt.mBytesPerFrame = 2u;
  fmt.mChannelsPerFrame = 1u;
  fmt.mBitsPerChannel = 16u;
  void *aq = NULL;
  if (g_dos_mac_aud.new_out(&fmt, dos_mac_aq_cb, &vm, NULL, NULL, 0u, &aq) != 0 || !aq) return;
  for (int i = 0; i < 4; i++) {
    vm.mac_busy[i] = 0;
    vm.mac_bufs[i] = NULL;
    if (g_dos_mac_aud.alloc_buf(aq, 2048u, &vm.mac_bufs[i]) != 0 || !vm.mac_bufs[i]) {
      g_dos_mac_aud.dispose(aq, 1);
      return;
    }
    ((DosMacAQBuf *)vm.mac_bufs[i])->mUserData = (void *)&vm.mac_busy[i];
  }
  vm.mac_aq = aq;
  vm.mac_next = 0;
  vm.mac_started = 0;
  vm.audio_enabled = 1;
  vm.audio_backend = "coreaudio";
#elif defined(_WIN32)
  if (!dos_win_aud_init()) return;
  DosWinWaveFmt wfx;
  memset(&wfx, 0, sizeof(wfx));
  wfx.wFormatTag = 1u;
  wfx.nChannels = 1u;
  wfx.nSamplesPerSec = 22050u;
  wfx.nBlockAlign = 2u;
  wfx.nAvgBytesPerSec = 44100u;
  wfx.wBitsPerSample = 16u;
  void *hwo = NULL;
  if (g_dos_win_aud.open(&hwo, 0xFFFFFFFFu, &wfx, 0, 0, 0) != 0 || !hwo) return;
  vm.win_hdr_mem = calloc(4u, sizeof(DosWinWaveHdr));
  if (!vm.win_hdr_mem) { g_dos_win_aud.close(hwo); return; }
  for (int i = 0; i < 4; i++) {
    vm.win_bufs[i] = (u8 *)calloc(1u, 2048u);
    vm.win_used[i] = 0;
  }
  vm.win_hwo = hwo;
  vm.win_next = 0;
  vm.audio_enabled = 1;
  vm.audio_backend = "winmm";
#else
  signal(SIGPIPE, SIG_IGN);
  dos_linux_audio_try_from(0);
#endif
}

static void audio_close(void) {
#if defined(__APPLE__)
  if (vm.mac_aq) {
    if (vm.mac_started) g_dos_mac_aud.stop(vm.mac_aq, 1);
    g_dos_mac_aud.dispose(vm.mac_aq, 1);
    vm.mac_aq = NULL;
    vm.mac_started = 0;
  }
#elif defined(_WIN32)
  if (vm.win_hwo) {
    DosWinWaveHdr *hdrs = (DosWinWaveHdr *)vm.win_hdr_mem;
    g_dos_win_aud.reset(vm.win_hwo);
    for (int i = 0; i < 4; i++) {
      if (vm.win_used[i] && hdrs) {
        g_dos_win_aud.unprep(vm.win_hwo, &hdrs[i], (UINT)sizeof(DosWinWaveHdr));
        vm.win_used[i] = 0;
      }
      free(vm.win_bufs[i]);
      vm.win_bufs[i] = NULL;
    }
    g_dos_win_aud.close(vm.win_hwo);
    vm.win_hwo = NULL;
    free(vm.win_hdr_mem);
    vm.win_hdr_mem = NULL;
  }
#else
  if (vm.audio_pipe) {
    pclose(vm.audio_pipe);
    vm.audio_pipe = NULL;
  }
#endif
  if (vm.pcm_dump_fp) {
    fclose(vm.pcm_dump_fp);
    vm.pcm_dump_fp = NULL;
  }
  vm.audio_enabled = 0;
}

/* Parabolic sine approximation in [-1, 1] for phase in [0, 1) — zero libm! */
static double fast_sin_unit(double p) {
  p -= (double)(int)p;
  if (p < 0.0) p += 1.0;
  double x = (p < 0.5) ? (p * 4.0 - 1.0) : (3.0 - p * 4.0);
  double s = 1.0 - x * x;
  return (p < 0.5) ? s : -s;
}

static void audio_emit_frame(void) {
  enum { MAX_SAMPLES = 368 }; /* 22050 / 60 = 367.5 -> alternate 367 and 368 for zero drift */
  int nsamples = (vm.frame_num & 1u) ? 368 : 367;
  s16 buf[MAX_SAMPLES];
  const double sr = 22050.0;
  u32 eff_div = (vm.pit2_div == 0u) ? 65536u : (u32)vm.pit2_div;
  int spk_on = ((vm.port61 & 3u) == 3u && eff_div > 18u);
  double spk_inc = spk_on ? (1193182.0 / (double)eff_div) / sr : 0.0;

  for (int i = 0; i < nsamples; i++) {
    double mix = 0.0;
    if (spk_on) {
      vm.spk_phase += spk_inc;
      if (vm.spk_phase >= 1.0) vm.spk_phase -= (double)(int)vm.spk_phase;
      mix += (vm.spk_phase < 0.5 ? 0.16 : -0.16);
    }
    for (int c = 0; c < 4; c++) {
      SynthCh *ch = &vm.ch[c];
      if (!ch->on && ch->env <= 0.002) continue;
      double amp = (1.0 - (double)ch->atten / 63.0) * 0.24 * ch->env;
      if (amp < 0.0) amp = 0.0;
      ch->phase += ch->freq / sr;
      if (ch->phase >= 1.0) ch->phase -= (double)(int)ch->phase;
      double s = 0.0;
      if (ch->wave == 0) {
        double mod = 0.14 * fast_sin_unit(ch->phase * 2.0);
        s = fast_sin_unit(ch->phase + mod);
      } else if (ch->wave == 1) {
        s = (ch->phase < 0.25) ? 0.85 : -0.85;
      } else if (ch->wave == 2) {
        s = 1.6 * ch->phase - 0.8;
      } else {
        if ((i & 3) == 0) {
          u32 bit = ((vm.noise_lfsr >> 0) ^ (vm.noise_lfsr >> 1)) & 1u;
          vm.noise_lfsr = (vm.noise_lfsr >> 1) | (bit << 14);
        }
        s = (vm.noise_lfsr & 1u) ? 0.8 : -0.8;
      }
      mix += s * amp;
      if (ch->perc || !ch->on) ch->env *= (ch->wave == 3 ? 0.9985 : 0.9994);
    }
    if (mix > 0.95) mix = 0.95;
    if (mix < -0.95) mix = -0.95;
    s16 sv = (s16)(mix * 28000.0);
    buf[i] = sv;
    int av = (sv < 0) ? -sv : sv;
    if (av > vm.audio_peak) vm.audio_peak = av;
    if (av > 0) vm.audio_nonzero++;
  }
  vm.audio_samples += (uint64_t)nsamples;

  if (vm.pcm_dump_fp) {
    fwrite(buf, sizeof(s16), (size_t)nsamples, vm.pcm_dump_fp);
    fflush(vm.pcm_dump_fp);
  }
  if (!vm.audio_enabled) return;

#if defined(__APPLE__)
  if (vm.mac_aq) {
    int idx = vm.mac_next;
    int spins = 0;
    while (__atomic_load_n(&vm.mac_busy[idx], __ATOMIC_ACQUIRE) && spins < 40) {
      struct timespec ts; ts.tv_sec = 0; ts.tv_nsec = 1000000L;
      nanosleep(&ts, NULL);
      spins++;
    }
    if (!__atomic_load_n(&vm.mac_busy[idx], __ATOMIC_ACQUIRE)) {
      DosMacAQBuf *b = (DosMacAQBuf *)vm.mac_bufs[idx];
      size_t nbytes = (size_t)nsamples * sizeof(s16);
      memcpy(b->mAudioData, buf, nbytes);
      b->mAudioDataByteSize = (uint32_t)nbytes;
      __atomic_store_n(&vm.mac_busy[idx], 1, __ATOMIC_RELEASE);
      if (g_dos_mac_aud.enq_buf(vm.mac_aq, b, 0u, NULL) == 0) {
        if (!vm.mac_started) {
          if (g_dos_mac_aud.start(vm.mac_aq, NULL) == 0) vm.mac_started = 1;
        }
        vm.mac_next = (idx + 1) & 3;
      } else {
        __atomic_store_n(&vm.mac_busy[idx], 0, __ATOMIC_RELEASE);
      }
    }
  }
#elif defined(_WIN32)
  if (vm.win_hwo && vm.win_hdr_mem) {
    DosWinWaveHdr *hdrs = (DosWinWaveHdr *)vm.win_hdr_mem;
    int idx = vm.win_next;
    if (vm.win_used[idx]) {
      int spins = 0;
      while ((hdrs[idx].dwFlags & 1u) == 0u && spins < 40) { Sleep(1); spins++; }
      if ((hdrs[idx].dwFlags & 1u) != 0u) {
        g_dos_win_aud.unprep(vm.win_hwo, &hdrs[idx], (UINT)sizeof(DosWinWaveHdr));
        vm.win_used[idx] = 0;
      }
    }
    if (!vm.win_used[idx] && vm.win_bufs[idx]) {
      size_t nbytes = (size_t)nsamples * sizeof(s16);
      memcpy(vm.win_bufs[idx], buf, nbytes);
      memset(&hdrs[idx], 0, sizeof(DosWinWaveHdr));
      hdrs[idx].lpData = (char *)vm.win_bufs[idx];
      hdrs[idx].dwBufferLength = (DWORD)nbytes;
      if (g_dos_win_aud.prep(vm.win_hwo, &hdrs[idx], (UINT)sizeof(DosWinWaveHdr)) == 0 &&
          g_dos_win_aud.write(vm.win_hwo, &hdrs[idx], (UINT)sizeof(DosWinWaveHdr)) == 0) {
        vm.win_used[idx] = 1;
        vm.win_next = (idx + 1) & 3;
      }
    }
  }
#else
  if (vm.audio_pipe) {
    if (fwrite(buf, sizeof(s16), (size_t)nsamples, vm.audio_pipe) != (size_t)nsamples || fflush(vm.audio_pipe) != 0) {
      pclose(vm.audio_pipe);
      vm.audio_pipe = NULL;
      vm.audio_enabled = 0;
      if (dos_linux_audio_try_from(vm.audio_lin_idx + 1) && vm.audio_pipe) {
        if (fwrite(buf, sizeof(s16), (size_t)nsamples, vm.audio_pipe) != (size_t)nsamples || fflush(vm.audio_pipe) != 0) {
          pclose(vm.audio_pipe);
          vm.audio_pipe = NULL;
          vm.audio_enabled = 0;
          vm.audio_backend = "none";
        }
      }
    }
  }
#endif
}

/* ---- Render VGA framebuffer (Mode 13h or Mode 03h text) -> 64768-byte file ---- */
static int write_frame_file(const char *path) {
  static u8 out[64000 + 768];
  if (vm.video_mode == 0x13) {
    memcpy(out, vm.mem + 0xA0000, 64000u);
  } else {
    /* Render 80x25 color text (0xB8000) cleanly into 320x200 (40x25 crisp 8x8 or scaled 80x25 4x8!) */
    memset(out, 0, 64000u);
    for (int row = 0; row < 25; row++) {
      for (int col = 0; col < 80; col++) {
        u8 ch = vm.mem[0xB8000 + (row * 80 + col) * 2];
        u8 at = vm.mem[0xB8000 + (row * 80 + col) * 2 + 1];
        u8 fg = at & 0x0Fu;
        u8 bg = (at >> 4) & 0x0Fu;
        const u8 *glyph = (ch >= 32 && ch < 127) ? ROM_FONT_8X8[ch - 32] : ROM_FONT_8X8[0];
        for (int gy = 0; gy < 8; gy++) {
          u8 bits = glyph[gy];
          int py = row * 8 + gy;
          for (int gx = 0; gx < 4; gx++) {
            int on = ((bits >> (gx * 2)) & 3u) != 0;
            out[py * 320 + col * 4 + gx] = on ? fg : bg;
          }
        }
      }
    }
  }
  memcpy(out + 64000, vm.pal, 768u);
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  size_t nw = fwrite(out, 1, sizeof(out), f);
  int rc = fclose(f);
  return (nw == sizeof(out) && rc == 0) ? 1 : 0;
}

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "--probe-audio") == 0) {
    const char *bk = "headless";
    int ok = audio_probe_os(&bk);
    printf("AUDIO_PROBE %s %d\n", bk, ok);
    return ok ? 0 : 1;
  }
  if (argc < 3) {
    fprintf(stderr, "Usage: dos_cpu <program.com> <fb_out.bin> [--audio] [--dump-pcm <out.pcm>]\n");
    return 1;
  }
  const char *com_path = argv[1];
  const char *fb_path  = argv[2];
  int use_audio = 0;
  const char *pcm_path = NULL;
  for (int i = 3; i < argc; i++) {
    if (strcmp(argv[i], "--audio") == 0) use_audio = 1;
    else if (strcmp(argv[i], "--dump-pcm") == 0 && i + 1 < argc) pcm_path = argv[++i];
  }

  memset(&vm, 0, sizeof(vm));
  vm.audio_backend = "headless";
  vm.noise_lfsr = 0x5A3Cu;
  vm.video_mode = 0x03;
  vm.mem[0x0449] = 0x03u;
  vm.mouse_x = 160;
  vm.mouse_y = 100;
  vga_init_palette();
  init_rom_font();
  /* Blank 80x25 text buffer */
  for (int i = 0; i < 80 * 25; i++) { vm.mem[0xB8000 + i * 2] = ' '; vm.mem[0xB8000 + i * 2 + 1] = 0x07; }

  FILE *f = fopen(com_path, "rb");
  if (!f) { fprintf(stderr, "dos_cpu: cannot open %s\n", com_path); return 1; }
  size_t nread = fread(vm.mem + 0x10100, 1, 65280u, f);
  int extra_byte = fgetc(f);
  fclose(f);
  if (nread == 0) { fprintf(stderr, "dos_cpu: empty .COM file %s\n", com_path); return 1; }
  if (nread >= 2 && vm.mem[0x10100] == 'M' && vm.mem[0x10101] == 'Z') {
    fprintf(stderr, "dos_cpu: %s is an MZ .EXE executable (only flat .COM binaries are supported)\n", com_path);
    return 1;
  }
  if (extra_byte != EOF) {
    fprintf(stderr, "dos_cpu: %s exceeds 65280-byte .COM size limit\n", com_path);
    return 1;
  }

  /* Authentic MS-DOS .COM PSP & register initialization (supports classic les bp,[bx] sizecoding!) */
  vm.s[S_CS] = vm.s[S_DS] = vm.s[S_ES] = vm.s[S_SS] = 0x1000u;
  vm.ip = 0x0100u;
  vm.r[R_CX] = 0x00FFu;
  vm.r[R_DX] = 0x1000u;
  vm.r[R_SP] = 0xFFFEu;
  vm.r[R_BP] = 0x091Cu;
  vm.r[R_SI] = 0x0100u;
  vm.r[R_DI] = 0xFFFEu;
  vm.flags = (u16)(FL_IF | 0x0002u);
  vm.pit2_access = 3u;
  vm.mem[0x10000] = 0xCDu; /* INT 20h at CS:0000 */
  vm.mem[0x10001] = 0x20u;
  vm.mem[0x10002] = 0xFFu; /* PSP:0002 top of memory = 9FFFh */
  vm.mem[0x10003] = 0x9Fu;
  vm.mem[0x10080] = 0x00u; /* Empty DOS command tail */
  vm.mem[0x10081] = 0x0Du;
  wr16(seg_off(0x1000u, 0xFFFEu), 0x0000u); /* RET at top-level jumps to INT 20h */

  if (pcm_path) vm.pcm_dump_fp = fopen(pcm_path, "wb");
  if (use_audio) audio_open();

  char line[256];
  while (fgets(line, sizeof(line), stdin)) {
    if (line[0] == 'Q') break;
    if (line[0] == 'K') {
      int sc = 0, asc = 0, dn = 0;
      if (sscanf(line + 1, "%d %d %d", &sc, &asc, &dn) == 3) {
        if (sc > 0 && sc < 128) {
          u8 code = (u8)(dn ? sc : (sc | 0x80));
          vm.key_down[sc] = dn ? 1 : 0;
          /* Update BIOS shift/ctrl/alt flags at BDA 0x0417 */
          u8 bda = 0;
          if (vm.key_down[54]) bda |= 0x01u; /* Right Shift */
          if (vm.key_down[42]) bda |= 0x02u; /* Left Shift */
          if (vm.key_down[29]) bda |= 0x04u; /* Ctrl */
          if (vm.key_down[56]) bda |= 0x08u; /* Alt */
          vm.mem[0x0417] = bda;
          vm.port60 = code;
          int snxt = (vm.sct + 1) & 63;
          if (snxt != vm.sch) { vm.sc_fifo[vm.sct] = code; vm.sct = snxt; }
          /* Never push pure modifier keys (Shift/Ctrl/Alt) into BIOS INT 16h keyq */
          int is_mod = (sc == 29 || sc == 42 || sc == 54 || sc == 56);
          if (dn && !is_mod) {
            if ((bda & 0x03u) && asc >= 'a' && asc <= 'z') asc = asc - 'a' + 'A';
            int nxt = (vm.kt + 1) & 31;
            if (nxt != vm.kh) {
              vm.keyq[vm.kt] = (u16)(((u16)(sc & 0xFF) << 8) | (u16)(asc & 0xFF));
              vm.kt = nxt;
            }
          }
        }
      }
    } else if (line[0] == 'M') {
      int mx = 0, my = 0, mb = 0;
      if (sscanf(line + 1, "%d %d %d", &mx, &my, &mb) == 3) {
        vm.mouse_dx += mx - vm.mouse_x;
        vm.mouse_dy += my - vm.mouse_y;
        vm.mouse_x = mx; vm.mouse_y = my; vm.mouse_buttons = mb;
      }
    } else if (line[0] == 'S') {
      int budget = 250000;
      sscanf(line + 1, "%d", &budget);
      if (budget < 1000) budget = 1000;
      vm.vsync_hit = 0;
      vm.vsync_phase = 1; /* First 0x3DA poll sees 0 (end of retrace), second sees 1 (start of next retrace -> vsync_hit) */
      vm.frame_num++;
      /* Exact 18.2065 Hz BIOS tick pacing at 60 FPS (1193182 / 65536 = 18.2065 Hz) */
      vm.tick_accum += 182065u;
      while (vm.tick_accum >= 600000u) {
        vm.tick_accum -= 600000u;
        u32 ticks = (rd16(0x046Cu) | ((u32)rd16(0x046Eu) << 16)) + 1u;
        if (ticks >= 0x1800B0u) { ticks = 0u; wr8(0x0470u, 1u); }
        wr16(0x046Cu, (u16)(ticks & 0xFFFFu));
        wr16(0x046Eu, (u16)(ticks >> 16));
      }
      int ran = 0;
      while (ran < budget && !vm.halted && !vm.vsync_hit) {
        cpu_step(&ran, budget);
        ran++;
        vm.step_cnt++;
      }
      if (!write_frame_file(fb_path)) {
        printf("ERR frame_write_failed\n");
        fflush(stdout);
      } else {
        audio_emit_frame();
        int aon = ((vm.port61 & 3u) == 3u) || vm.ch[0].on || vm.ch[1].on || vm.ch[2].on || vm.ch[3].on;
        printf("F %d %d %d %d %d\n", vm.video_mode, vm.halted, vm.exit_code, ran, aon);
        fflush(stdout);
      }
    } else if (line[0] == 'A') {
      printf("A %lu %d %lu %s\n",
             (unsigned long)vm.audio_samples,
             vm.audio_peak,
             (unsigned long)vm.audio_nonzero,
             vm.audio_backend ? vm.audio_backend : "headless");
      fflush(stdout);
    } else if (line[0] == 'T') {
      /* Dump captured DOS console text (single line, clean printable ASCII escaping) */
      printf("T ");
      for (size_t i = 0; i < vm.con_len; i++) {
        unsigned char c = (unsigned char)vm.con_out[i];
        if (c == '\\') printf("\\\\");
        else if (c == '\n') printf("\\n");
        else if (c == '\r') { /* omit CR */ }
        else if (c == '\t' || (c >= 0x20u && c <= 0x7Eu)) putchar((int)c);
        else printf("\\x%02X", (unsigned)c);
      }
      putchar('\n');
      fflush(stdout);
    }
  }
  audio_close();
  return 0;
}
