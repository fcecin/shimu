/* @doc-c-module C99 2D Pixel Framebuffer, Font & Rasterizer | Pure-core RGBA software framebuffer pool, CSS/int/named color parser with alpha blending, 2D primitives (pixel, rect, Bresenham line, midpoint circle/ellipse, scanline polygon, scaled blit), built-in 8x8 ASCII bitmap font, BMP/PPM/24-bit ANSI half-block encoders, and unified input event queue. */
/* ---- Pure-Core 2D Graphics Engine (100% sh==C bit-exact) ----------------- */
#define GFX_MAX_FBS     64
#define GFX_MAX_DIM     4096
#define GFX_MAX_PIXELS  (4096u * 2160u)
#define GFX_MAX_WINS    16
#define GFX_EVQ_CAP     512

typedef struct {
  int used;
  int id;
  int w;
  int h;
  u32 *px; /* packed 0xRRGGBBAA */
} GfxFb;

typedef struct {
  int kind;   /* 1=mouse, 2=key, 3=resize, 4=close */
  char action[16]; /* down|up|move|drag|wheel-up|wheel-down|repeat */
  int button; /* 0=none, 1=left, 2=middle, 3=right */
  int buttons; /* bitmask 1=L, 2=M, 4=R */
  int x;
  int y;
  int w;
  int h;
  char key[32];
  char text[16];
  i64 code;
  int ctrl;
  int alt;
  int shift;
} GfxEvent;

static GfxFb g_gfx_fbs[GFX_MAX_FBS];
static int g_gfx_next_fb_id = 1;

static void gfx_sb_i64(StrBuf *sb, i64 v) {
  char b[32];
  snprintf(b, sizeof(b), "%lld", v);
  sb_s(sb, b);
}

/* Public-domain 8x8 ASCII bitmap font (ASCII 32..126, bit 0 = leftmost pixel) */
static const u8 GFX_FONT_8X8[95][8] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 32 ' ' */
  {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00}, /* 33 '!' */
  {0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00}, /* 34 '"' */
  {0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00}, /* 35 '#' */
  {0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00}, /* 36 '$' */
  {0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00}, /* 37 '%' */
  {0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00}, /* 38 '&' */
  {0x18,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}, /* 39 ''' */
  {0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00}, /* 40 '(' */
  {0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00}, /* 41 ')' */
  {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, /* 42 '*' */
  {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, /* 43 '+' */
  {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x0C}, /* 44 ',' */
  {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, /* 45 '-' */
  {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, /* 46 '.' */
  {0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00}, /* 47 '/' */
  {0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00}, /* 48 '0' */
  {0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00}, /* 49 '1' */
  {0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00}, /* 50 '2' */
  {0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00}, /* 51 '3' */
  {0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00}, /* 52 '4' */
  {0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00}, /* 53 '5' */
  {0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00}, /* 54 '6' */
  {0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00}, /* 55 '7' */
  {0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00}, /* 56 '8' */
  {0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00}, /* 57 '9' */
  {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x00}, /* 58 ':' */
  {0x00,0x18,0x18,0x00,0x00,0x18,0x18,0x0C}, /* 59 ';' */
  {0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00}, /* 60 '<' */
  {0x00,0x00,0x7E,0x00,0x00,0x7E,0x00,0x00}, /* 61 '=' */
  {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00}, /* 62 '>' */
  {0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00}, /* 63 '?' */
  {0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00}, /* 64 '@' */
  {0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00}, /* 65 'A' */
  {0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00}, /* 66 'B' */
  {0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00}, /* 67 'C' */
  {0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00}, /* 68 'D' */
  {0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00}, /* 69 'E' */
  {0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00}, /* 70 'F' */
  {0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00}, /* 71 'G' */
  {0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00}, /* 72 'H' */
  {0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* 73 'I' */
  {0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00}, /* 74 'J' */
  {0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00}, /* 75 'K' */
  {0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00}, /* 76 'L' */
  {0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00}, /* 77 'M' */
  {0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00}, /* 78 'N' */
  {0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00}, /* 79 'O' */
  {0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00}, /* 80 'P' */
  {0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00}, /* 81 'Q' */
  {0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00}, /* 82 'R' */
  {0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00}, /* 83 'S' */
  {0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* 84 'T' */
  {0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00}, /* 85 'U' */
  {0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00}, /* 86 'V' */
  {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}, /* 87 'W' */
  {0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00}, /* 88 'X' */
  {0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00}, /* 89 'Y' */
  {0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00}, /* 90 'Z' */
  {0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00}, /* 91 '[' */
  {0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00}, /* 92 '\' */
  {0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00}, /* 93 ']' */
  {0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00}, /* 94 '^' */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF}, /* 95 '_' */
  {0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00}, /* 96 '`' */
  {0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00}, /* 97 'a' */
  {0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00}, /* 98 'b' */
  {0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00}, /* 99 'c' */
  {0x38,0x30,0x30,0x3E,0x33,0x33,0x6E,0x00}, /* 100 'd' */
  {0x00,0x00,0x1E,0x33,0x3F,0x03,0x1E,0x00}, /* 101 'e' */
  {0x1C,0x36,0x06,0x0F,0x06,0x06,0x0F,0x00}, /* 102 'f' */
  {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F}, /* 103 'g' */
  {0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00}, /* 104 'h' */
  {0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00}, /* 105 'i' */
  {0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E}, /* 106 'j' */
  {0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00}, /* 107 'k' */
  {0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, /* 108 'l' */
  {0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00}, /* 109 'm' */
  {0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00}, /* 110 'n' */
  {0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00}, /* 111 'o' */
  {0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F}, /* 112 'p' */
  {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78}, /* 113 'q' */
  {0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00}, /* 114 'r' */
  {0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00}, /* 115 's' */
  {0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00}, /* 116 't' */
  {0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00}, /* 117 'u' */
  {0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00}, /* 118 'v' */
  {0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00}, /* 119 'w' */
  {0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00}, /* 120 'x' */
  {0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F}, /* 121 'y' */
  {0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00}, /* 122 'z' */
  {0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00}, /* 123 '{' */
  {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00}, /* 124 '|' */
  {0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00}, /* 125 '}' */
  {0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00}  /* 126 '~' */
};

/* Original 5x8 ASCII bitmap font (ASCII 32..126, bit 0 = leftmost, row 7 = descender) */
static const u8 GFX_FONT_5X8[95][8] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 32   */
  {0x04,0x04,0x04,0x04,0x04,0x00,0x04,0x00}, /* 33 ! */
  {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00,0x00}, /* 34 " */
  {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00,0x00}, /* 35 # */
  {0x04,0x1E,0x05,0x0E,0x14,0x0F,0x04,0x00}, /* 36 $ */
  {0x13,0x0B,0x04,0x02,0x19,0x18,0x00,0x00}, /* 37 % */
  {0x06,0x09,0x06,0x15,0x09,0x09,0x0E,0x00}, /* 38 & */
  {0x04,0x04,0x02,0x00,0x00,0x00,0x00,0x00}, /* 39 ' */
  {0x08,0x04,0x02,0x02,0x02,0x04,0x08,0x00}, /* 40 ( */
  {0x02,0x04,0x08,0x08,0x08,0x04,0x02,0x00}, /* 41 ) */
  {0x00,0x0A,0x0E,0x1F,0x0E,0x0A,0x00,0x00}, /* 42 star-slash */
  {0x00,0x04,0x04,0x1F,0x04,0x04,0x00,0x00}, /* 43 + */
  {0x00,0x00,0x00,0x00,0x00,0x04,0x04,0x02}, /* 44 , */
  {0x00,0x00,0x00,0x0F,0x00,0x00,0x00,0x00}, /* 45 - */
  {0x00,0x00,0x00,0x00,0x00,0x04,0x04,0x00}, /* 46 . */
  {0x10,0x08,0x08,0x04,0x02,0x02,0x01,0x00}, /* 47 / */
  {0x0E,0x19,0x15,0x15,0x13,0x11,0x0E,0x00}, /* 48 0 */
  {0x04,0x06,0x04,0x04,0x04,0x04,0x0E,0x00}, /* 49 1 */
  {0x0E,0x11,0x10,0x0C,0x02,0x01,0x1F,0x00}, /* 50 2 */
  {0x0E,0x11,0x10,0x0C,0x10,0x11,0x0E,0x00}, /* 51 3 */
  {0x08,0x0C,0x0A,0x09,0x1F,0x08,0x08,0x00}, /* 52 4 */
  {0x1F,0x01,0x0F,0x10,0x10,0x11,0x0E,0x00}, /* 53 5 */
  {0x0E,0x01,0x0F,0x11,0x11,0x11,0x0E,0x00}, /* 54 6 */
  {0x1F,0x10,0x08,0x04,0x02,0x02,0x02,0x00}, /* 55 7 */
  {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E,0x00}, /* 56 8 */
  {0x0E,0x11,0x11,0x1E,0x10,0x08,0x0E,0x00}, /* 57 9 */
  {0x00,0x04,0x04,0x00,0x04,0x04,0x00,0x00}, /* 58 : */
  {0x00,0x04,0x04,0x00,0x04,0x04,0x02,0x00}, /* 59 ; */
  {0x08,0x04,0x02,0x01,0x02,0x04,0x08,0x00}, /* 60 < */
  {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00,0x00}, /* 61 = */
  {0x02,0x04,0x08,0x10,0x08,0x04,0x02,0x00}, /* 62 > */
  {0x0E,0x11,0x10,0x0C,0x04,0x00,0x04,0x00}, /* 63 ? */
  {0x0E,0x11,0x1D,0x15,0x1D,0x01,0x0E,0x00}, /* 64 @ */
  {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11,0x00}, /* 65 A */
  {0x0F,0x11,0x11,0x0F,0x11,0x11,0x0F,0x00}, /* 66 B */
  {0x0E,0x11,0x01,0x01,0x01,0x11,0x0E,0x00}, /* 67 C */
  {0x07,0x09,0x11,0x11,0x11,0x09,0x07,0x00}, /* 68 D */
  {0x1F,0x01,0x01,0x0F,0x01,0x01,0x1F,0x00}, /* 69 E */
  {0x1F,0x01,0x01,0x0F,0x01,0x01,0x01,0x00}, /* 70 F */
  {0x0E,0x11,0x01,0x1D,0x11,0x11,0x0E,0x00}, /* 71 G */
  {0x11,0x11,0x11,0x1F,0x11,0x11,0x11,0x00}, /* 72 H */
  {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E,0x00}, /* 73 I */
  {0x1C,0x08,0x08,0x08,0x09,0x09,0x06,0x00}, /* 74 J */
  {0x11,0x09,0x05,0x03,0x05,0x09,0x11,0x00}, /* 75 K */
  {0x01,0x01,0x01,0x01,0x01,0x01,0x1F,0x00}, /* 76 L */
  {0x11,0x1B,0x15,0x15,0x11,0x11,0x11,0x00}, /* 77 M */
  {0x11,0x13,0x15,0x19,0x11,0x11,0x11,0x00}, /* 78 N */
  {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E,0x00}, /* 79 O */
  {0x0F,0x11,0x11,0x0F,0x01,0x01,0x01,0x00}, /* 80 P */
  {0x0E,0x11,0x11,0x11,0x15,0x09,0x0E,0x10}, /* 81 Q */
  {0x0F,0x11,0x11,0x0F,0x05,0x09,0x11,0x00}, /* 82 R */
  {0x0E,0x11,0x01,0x0E,0x10,0x11,0x0E,0x00}, /* 83 S */
  {0x1F,0x04,0x04,0x04,0x04,0x04,0x04,0x00}, /* 84 T */
  {0x11,0x11,0x11,0x11,0x11,0x11,0x0E,0x00}, /* 85 U */
  {0x11,0x11,0x11,0x11,0x11,0x0A,0x04,0x00}, /* 86 V */
  {0x11,0x11,0x11,0x15,0x15,0x1B,0x11,0x00}, /* 87 W */
  {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11,0x00}, /* 88 X */
  {0x11,0x11,0x0A,0x04,0x04,0x04,0x04,0x00}, /* 89 Y */
  {0x1F,0x10,0x08,0x04,0x02,0x01,0x1F,0x00}, /* 90 Z */
  {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E,0x00}, /* 91 [ */
  {0x01,0x02,0x02,0x04,0x08,0x08,0x10,0x00}, /* 92 backslash */
  {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E,0x00}, /* 93 ] */
  {0x04,0x0A,0x11,0x00,0x00,0x00,0x00,0x00}, /* 94 ^ */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x1F,0x00}, /* 95 _ */
  {0x02,0x04,0x00,0x00,0x00,0x00,0x00,0x00}, /* 96 ` */
  {0x00,0x00,0x0E,0x10,0x1E,0x11,0x1E,0x00}, /* 97 a */
  {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F,0x00}, /* 98 b */
  {0x00,0x00,0x0E,0x01,0x01,0x11,0x0E,0x00}, /* 99 c */
  {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E,0x00}, /* 100 d */
  {0x00,0x00,0x0E,0x11,0x1F,0x01,0x0E,0x00}, /* 101 e */
  {0x0C,0x02,0x0F,0x02,0x02,0x02,0x02,0x00}, /* 102 f */
  {0x00,0x00,0x1E,0x11,0x11,0x1E,0x10,0x0E}, /* 103 g */
  {0x01,0x01,0x0F,0x11,0x11,0x11,0x11,0x00}, /* 104 h */
  {0x04,0x00,0x04,0x04,0x04,0x04,0x04,0x00}, /* 105 i */
  {0x08,0x00,0x08,0x08,0x08,0x09,0x09,0x06}, /* 106 j */
  {0x01,0x01,0x09,0x05,0x03,0x05,0x09,0x00}, /* 107 k */
  {0x04,0x04,0x04,0x04,0x04,0x04,0x0C,0x00}, /* 108 l */
  {0x00,0x00,0x0B,0x15,0x15,0x15,0x11,0x00}, /* 109 m */
  {0x00,0x00,0x0F,0x11,0x11,0x11,0x11,0x00}, /* 110 n */
  {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E,0x00}, /* 111 o */
  {0x00,0x00,0x0F,0x11,0x11,0x0F,0x01,0x01}, /* 112 p */
  {0x00,0x00,0x1E,0x11,0x11,0x1E,0x10,0x10}, /* 113 q */
  {0x00,0x00,0x0D,0x13,0x01,0x01,0x01,0x00}, /* 114 r */
  {0x00,0x00,0x1E,0x01,0x0E,0x10,0x0F,0x00}, /* 115 s */
  {0x02,0x02,0x0F,0x02,0x02,0x12,0x0C,0x00}, /* 116 t */
  {0x00,0x00,0x11,0x11,0x11,0x11,0x1E,0x00}, /* 117 u */
  {0x00,0x00,0x11,0x11,0x11,0x0A,0x04,0x00}, /* 118 v */
  {0x00,0x00,0x11,0x15,0x15,0x15,0x0A,0x00}, /* 119 w */
  {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11,0x00}, /* 120 x */
  {0x00,0x00,0x11,0x11,0x11,0x1E,0x10,0x0E}, /* 121 y */
  {0x00,0x00,0x1F,0x08,0x04,0x02,0x1F,0x00}, /* 122 z */
  {0x0C,0x02,0x02,0x01,0x02,0x02,0x0C,0x00}, /* 123 { */
  {0x04,0x04,0x04,0x04,0x04,0x04,0x04,0x00}, /* 124 | */
  {0x06,0x08,0x08,0x10,0x08,0x08,0x06,0x00}, /* 125 } */
  {0x02,0x15,0x08,0x00,0x00,0x00,0x00,0x00}, /* 126 ~ */
};

static int gfx_hex_nib_c(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

/* Parse color Val (int 0xRRGGBB/0xRRGGBBAA or CSS hex "#RGB"/"#RRGGBB"/"#RRGGBBAA" or named) -> packed 0xRRGGBBAA */
static int gfx_parse_color_c(Val *v, u32 *out) {
  if (!v) { *out = 0x000000FFu; return 1; }
  if (v->type == T_INT) {
    u64 uv = (u64)v->u.i;
    if (uv <= 0xFFFFFFu) {
      *out = (u32)((uv << 8) | 0xFFu);
    } else {
      *out = (u32)(uv & 0xFFFFFFFFu);
    }
    return 1;
  }
  if (v->type == T_STR) {
    cstr s = v->u.str.s;
    uz n = v->u.str.len;
    if (n > 0 && s[0] == '#') {
      cstr h = s + 1;
      uz hn = n - 1;
      if (hn == 3 || hn == 4) {
        int r = gfx_hex_nib_c(h[0]), g = gfx_hex_nib_c(h[1]), b = gfx_hex_nib_c(h[2]);
        int a = (hn == 4) ? gfx_hex_nib_c(h[3]) : 15;
        if (r < 0 || g < 0 || b < 0 || a < 0) return 0;
        *out = ((u32)(r * 17) << 24) | ((u32)(g * 17) << 16) | ((u32)(b * 17) << 8) | (u32)(a * 17);
        return 1;
      }
      if (hn == 6 || hn == 8) {
        u32 acc = 0;
        for (uz i = 0; i < hn; i++) {
          int d = gfx_hex_nib_c(h[i]);
          if (d < 0) return 0;
          acc = (acc << 4) | (u32)d;
        }
        *out = (hn == 6) ? ((acc << 8) | 0xFFu) : acc;
        return 1;
      }
      return 0;
    }
    /* Case-insensitive named colors */
    char low[32];
    if (n >= sizeof(low)) return 0;
    for (uz i = 0; i < n; i++) low[i] = (char)tolower((unsigned char)s[i]);
    low[n] = '\0';
    if (STREQ(low, "transparent") || STREQ(low, "none")) { *out = 0x00000000u; return 1; }
    if (STREQ(low, "black"))   { *out = 0x000000FFu; return 1; }
    if (STREQ(low, "white"))   { *out = 0xFFFFFFFFu; return 1; }
    if (STREQ(low, "red"))     { *out = 0xFF0000FFu; return 1; }
    if (STREQ(low, "green"))   { *out = 0x008000FFu; return 1; }
    if (STREQ(low, "lime"))    { *out = 0x00FF00FFu; return 1; }
    if (STREQ(low, "blue"))    { *out = 0x0000FFFFu; return 1; }
    if (STREQ(low, "yellow"))  { *out = 0xFFFF00FFu; return 1; }
    if (STREQ(low, "cyan"))    { *out = 0x00FFFFFFu; return 1; }
    if (STREQ(low, "magenta")) { *out = 0xFF00FFFFu; return 1; }
    if (STREQ(low, "gray") || STREQ(low, "grey")) { *out = 0x808080FFu; return 1; }
    if (STREQ(low, "silver"))  { *out = 0xC0C0C0FFu; return 1; }
    if (STREQ(low, "tkgray") || STREQ(low, "tk-gray")) { *out = 0xD9D9D9FFu; return 1; }
    if (STREQ(low, "navy"))    { *out = 0x000080FFu; return 1; }
    if (STREQ(low, "orange"))  { *out = 0xFFA500FFu; return 1; }
    if (STREQ(low, "purple"))  { *out = 0x800080FFu; return 1; }
    return 0;
  }
  return 0;
}

static GfxFb *gfx_get_fb_c(cstr fn, Val *v) {
  if (!v || v->type != T_MAP) { rerr("%s: expected framebuffer handle map", fn); return NULL; }
  int f = 0;
  Val *idv = mget(v, "id", &f);
  if (!f || idv->type != T_INT) { rerr("%s: invalid framebuffer handle", fn); return NULL; }
  i64 id = idv->u.i;
  for (int i = 0; i < GFX_MAX_FBS; i++) {
    if (g_gfx_fbs[i].used && (i64)g_gfx_fbs[i].id == id) return &g_gfx_fbs[i];
  }
  rerr("%s: framebuffer #%lld not found or freed", fn, id);
  return NULL;
}

static u32 gfx_blend_px_c(u32 dst, u32 src) {
  u32 sa = src & 0xFFu;
  if (sa == 255u) return src;
  if (sa == 0u) return dst;
  u32 ia = 255u - sa;
  u32 sr = (src >> 24) & 0xFFu, sg = (src >> 16) & 0xFFu, sb = (src >> 8) & 0xFFu;
  u32 dr = (dst >> 24) & 0xFFu, dg = (dst >> 16) & 0xFFu, db = (dst >> 8) & 0xFFu, da = dst & 0xFFu;
  u32 rr = (sr * sa + dr * ia) / 255u;
  u32 rg = (sg * sa + dg * ia) / 255u;
  u32 rb = (sb * sa + db * ia) / 255u;
  u32 ra = sa + (da * ia) / 255u;
  if (ra > 255u) ra = 255u;
  return (rr << 24) | (rg << 16) | (rb << 8) | ra;
}

static void gfx_put_px_c(GfxFb *fb, int x, int y, u32 col) {
  if (x < 0 || y < 0 || x >= fb->w || y >= fb->h) return;
  uz idx = (uz)y * (uz)fb->w + (uz)x;
  fb->px[idx] = gfx_blend_px_c(fb->px[idx], col);
}

static void gfx_fill_rect_c(GfxFb *fb, int x, int y, int w, int h, u32 col) {
  if (w <= 0 || h <= 0) return;
  int x0 = x < 0 ? 0 : x;
  int y0 = y < 0 ? 0 : y;
  int x1 = x + w; if (x1 > fb->w) x1 = fb->w;
  int y1 = y + h; if (y1 > fb->h) y1 = fb->h;
  if (x0 >= x1 || y0 >= y1) return;
  if ((col & 0xFFu) == 255u) {
    for (int ry = y0; ry < y1; ry++) {
      u32 *row = fb->px + (uz)ry * (uz)fb->w;
      for (int rx = x0; rx < x1; rx++) row[rx] = col;
    }
  } else {
    for (int ry = y0; ry < y1; ry++) {
      u32 *row = fb->px + (uz)ry * (uz)fb->w;
      for (int rx = x0; rx < x1; rx++) row[rx] = gfx_blend_px_c(row[rx], col);
    }
  }
}

static void gfx_stroke_rect_c(GfxFb *fb, int x, int y, int w, int h, u32 col) {
  if (w <= 0 || h <= 0) return;
  gfx_fill_rect_c(fb, x, y, w, 1, col);
  if (h > 1) gfx_fill_rect_c(fb, x, y + h - 1, w, 1, col);
  if (h > 2) {
    gfx_fill_rect_c(fb, x, y + 1, 1, h - 2, col);
    if (w > 1) gfx_fill_rect_c(fb, x + w - 1, y + 1, 1, h - 2, col);
  }
}

static void gfx_draw_line_c(GfxFb *fb, int x0, int y0, int x1, int y1, u32 col, int thick) {
  if (thick < 1) thick = 1;
  int dx = x1 - x0; if (dx < 0) dx = -dx;
  int dy = y1 - y0; if (dy < 0) dy = -dy;
  int sx = x0 < x1 ? 1 : -1;
  int sy = y0 < y1 ? 1 : -1;
  int err = dx - dy;
  int half = thick / 2;
  for (;;) {
    if (thick == 1) gfx_put_px_c(fb, x0, y0, col);
    else gfx_fill_rect_c(fb, x0 - half, y0 - half, thick, thick, col);
    if (x0 == x1 && y0 == y1) break;
    int e2 = err * 2;
    if (e2 > -dy) { err -= dy; x0 += sx; }
    if (e2 < dx)  { err += dx; y0 += sy; }
  }
}

static void gfx_draw_circle_c(GfxFb *fb, int cx, int cy, int r, u32 col, int fill) {
  if (r < 0) return;
  if (r == 0) { gfx_put_px_c(fb, cx, cy, col); return; }
  if (fill) {
    i64 r2 = (i64)r * (i64)r;
    for (int dy = -r; dy <= r; dy++) {
      i64 dy2 = (i64)dy * (i64)dy;
      int dx = 0;
      while ((i64)(dx + 1) * (i64)(dx + 1) + dy2 <= r2) dx++;
      gfx_fill_rect_c(fb, cx - dx, cy + dy, dx * 2 + 1, 1, col);
    }
  } else {
    int x = r, y = 0, d = 1 - r;
    while (x >= y) {
      gfx_put_px_c(fb, cx + x, cy + y, col);
      gfx_put_px_c(fb, cx + y, cy + x, col);
      gfx_put_px_c(fb, cx - y, cy + x, col);
      gfx_put_px_c(fb, cx - x, cy + y, col);
      gfx_put_px_c(fb, cx - x, cy - y, col);
      gfx_put_px_c(fb, cx - y, cy - x, col);
      gfx_put_px_c(fb, cx + y, cy - x, col);
      gfx_put_px_c(fb, cx + x, cy - y, col);
      y++;
      if (d < 0) d += 2 * y + 1;
      else { x--; d += 2 * (y - x) + 1; }
    }
  }
}

static void gfx_draw_ellipse_c(GfxFb *fb, int cx, int cy, int rx, int ry, u32 col, int fill) {
  if (rx < 0 || ry < 0) return;
  if (rx == 0 && ry == 0) { gfx_put_px_c(fb, cx, cy, col); return; }
  if (rx == 0) { gfx_fill_rect_c(fb, cx, cy - ry, 1, ry * 2 + 1, col); return; }
  if (ry == 0) { gfx_fill_rect_c(fb, cx - rx, cy, rx * 2 + 1, 1, col); return; }
  i64 rx2 = (i64)rx * (i64)rx;
  i64 ry2 = (i64)ry * (i64)ry;
  i64 lim = rx2 * ry2;
  if (fill) {
    for (int dy = -ry; dy <= ry; dy++) {
      i64 term_y = (i64)dy * (i64)dy * rx2;
      int dx = 0;
      while ((i64)(dx + 1) * (i64)(dx + 1) * ry2 + term_y <= lim) dx++;
      gfx_fill_rect_c(fb, cx - dx, cy + dy, dx * 2 + 1, 1, col);
    }
  } else {
    int prev_dx = -1;
    for (int dy = -ry; dy <= ry; dy++) {
      i64 term_y = (i64)dy * (i64)dy * rx2;
      int dx = 0;
      while ((i64)(dx + 1) * (i64)(dx + 1) * ry2 + term_y <= lim) dx++;
      if (dy == -ry || dy == ry) {
        gfx_fill_rect_c(fb, cx - dx, cy + dy, dx * 2 + 1, 1, col);
      } else {
        int lo = dx, hi = prev_dx >= 0 ? prev_dx : dx;
        if (lo > hi) { int t = lo; lo = hi; hi = t; }
        gfx_fill_rect_c(fb, cx - hi, cy + dy, hi - lo + 1, 1, col);
        gfx_fill_rect_c(fb, cx + lo, cy + dy, hi - lo + 1, 1, col);
      }
      prev_dx = dx;
    }
  }
}

static void gfx_draw_poly_c(GfxFb *fb, const int *xs, const int *ys, uz n, u32 col, int fill) {
  if (n < 2) return;
  if (!fill || n < 3) {
    for (uz i = 0; i < n; i++) {
      uz j = (i + 1) % n;
      gfx_draw_line_c(fb, xs[i], ys[i], xs[j], ys[j], col, 1);
    }
    return;
  }
  int min_y = ys[0], max_y = ys[0];
  for (uz i = 1; i < n; i++) {
    if (ys[i] < min_y) min_y = ys[i];
    if (ys[i] > max_y) max_y = ys[i];
  }
  if (min_y < 0) min_y = 0;
  if (max_y >= fb->h) max_y = fb->h - 1;
  int *nodes = (int *)xcalloc(n + 2, sizeof(int));
  for (int y = min_y; y <= max_y; y++) {
    uz cnt = 0;
    for (uz i = 0, j = n - 1; i < n; j = i++) {
      int yi = ys[i], yj = ys[j];
      if ((yi < y && yj >= y) || (yj < y && yi >= y)) {
        i64 num = (i64)(y - yi) * (i64)(xs[j] - xs[i]);
        int den = yj - yi;
        nodes[cnt++] = xs[i] + (int)(num / den);
      }
    }
    /* Insertion sort intersections */
    for (uz i = 1; i < cnt; i++) {
      int key = nodes[i];
      uz k = i;
      while (k > 0 && nodes[k - 1] > key) { nodes[k] = nodes[k - 1]; k--; }
      nodes[k] = key;
    }
    for (uz i = 0; i + 1 < cnt; i += 2) {
      int x0 = nodes[i], x1 = nodes[i + 1];
      if (x1 >= x0) gfx_fill_rect_c(fb, x0, y, x1 - x0 + 1, 1, col);
    }
  }
  free(nodes);
}

static int gfx_parse_font_c(cstr name) {
  if (!name || strcmp(name, "8x8") == 0) return 0;
  if (strcmp(name, "5x7") == 0) return 1;
  if (strcmp(name, "sans") == 0) return 2;
  if (strcmp(name, "8x16") == 0) return 3;
  return -1;
}

static void gfx_font5_bounds_c(int gi, int *lo_out, int *hi_out) {
  int lo = 5, hi = -1;
  for (int r = 0; r < 8; r++) {
    u8 b = GFX_FONT_5X8[gi][r];
    if (!b) continue;
    for (int ci = 0; ci < 5; ci++) {
      if ((b >> ci) & 1u) {
        if (ci < lo) lo = ci;
        if (ci > hi) hi = ci;
      }
    }
  }
  *lo_out = lo; *hi_out = hi;
}

static void gfx_text_size_c(cstr text, uz tlen, int scale, int fid, int *w_out, int *h_out) {
  if (scale < 1) scale = 1;
  if (scale > 16) scale = 16;
  int lh = (fid == 3 ? 16 : (fid == 2 ? 9 : 8)) * scale;
  int tabw = (fid == 1 ? 24 : (fid == 2 ? 16 : 32)) * scale;
  int cx = 0, maxw = 0, lines = 1;
  for (uz i = 0; i < tlen; i++) {
    u8 ch = (u8)text[i];
    if (ch == '\n') { if (cx > maxw) maxw = cx; cx = 0; lines++; continue; }
    if (ch == '\r') continue;
    if (ch == '\t') { cx += tabw; continue; }
    if (ch < 32 || ch > 126) ch = '?';
    if (fid == 0 || fid == 3) cx += 8 * scale;
    else if (fid == 1) cx += 6 * scale;
    else {
      if (ch == 32) cx += 3 * scale;
      else {
        int lo = 5, hi = -1;
        gfx_font5_bounds_c(ch - 32, &lo, &hi);
        cx += (hi < lo ? 3 : (hi - lo + 2)) * scale;
      }
    }
  }
  if (cx > maxw) maxw = cx;
  *w_out = maxw;
  *h_out = lines * lh;
}

static void gfx_draw_text_c(GfxFb *fb, int x, int y, cstr text, uz tlen, u32 col, int scale, int fid) {
  if (scale < 1) scale = 1;
  if (scale > 16) scale = 16;
  int cx = x, cy = y;
  int lh = (fid == 3 ? 16 : (fid == 2 ? 9 : 8)) * scale;
  int tabw = (fid == 1 ? 24 : (fid == 2 ? 16 : 32)) * scale;
  for (uz i = 0; i < tlen; i++) {
    u8 ch = (u8)text[i];
    if (ch == '\n') { cx = x; cy += lh; continue; }
    if (ch == '\r') continue;
    if (ch == '\t') { cx += tabw; continue; }
    if (ch < 32 || ch > 126) ch = '?';
    int gi = ch - 32;
    if (fid == 0) {
      const u8 *g = GFX_FONT_8X8[gi];
      for (int row = 0; row < 8; row++) {
        u8 bits = g[row];
        if (!bits) continue;
        for (int col_i = 0; col_i < 8; col_i++) {
          if ((bits >> col_i) & 1u) {
            if (scale == 1) gfx_put_px_c(fb, cx + col_i, cy + row, col);
            else gfx_fill_rect_c(fb, cx + col_i * scale, cy + row * scale, scale, scale, col);
          }
        }
      }
      cx += 8 * scale;
    } else if (fid == 1) {
      const u8 *g = GFX_FONT_5X8[gi];
      for (int row = 0; row < 8; row++) {
        u8 bits = g[row];
        if (!bits) continue;
        for (int col_i = 0; col_i < 5; col_i++) {
          if ((bits >> col_i) & 1u) {
            if (scale == 1) gfx_put_px_c(fb, cx + col_i, cy + row, col);
            else gfx_fill_rect_c(fb, cx + col_i * scale, cy + row * scale, scale, scale, col);
          }
        }
      }
      cx += 6 * scale;
    } else if (fid == 2) {
      if (ch == 32) { cx += 3 * scale; continue; }
      int lo = 5, hi = -1;
      gfx_font5_bounds_c(gi, &lo, &hi);
      if (hi < lo) { cx += 3 * scale; continue; }
      const u8 *g = GFX_FONT_5X8[gi];
      for (int row = 0; row < 8; row++) {
        u8 bits = g[row];
        if (!bits) continue;
        for (int col_i = lo; col_i <= hi; col_i++) {
          if ((bits >> col_i) & 1u) {
            int dx = col_i - lo;
            if (scale == 1) gfx_put_px_c(fb, cx + dx, cy + row, col);
            else gfx_fill_rect_c(fb, cx + dx * scale, cy + row * scale, scale, scale, col);
          }
        }
      }
      cx += (hi - lo + 2) * scale;
    } else {
      const u8 *g = GFX_FONT_8X8[gi];
      for (int row = 0; row < 8; row++) {
        u8 bits = g[row];
        if (!bits) continue;
        u8 bn = (row < 7) ? g[row + 1] : 0u;
        int py0 = cy + (1 + row * 2) * scale;
        for (int col_i = 0; col_i < 8; col_i++) {
          if ((bits >> col_i) & 1u) {
            int px0 = cx + col_i * scale;
            if (scale == 1) gfx_put_px_c(fb, px0, py0, col);
            else gfx_fill_rect_c(fb, px0, py0, scale, scale, col);
            int left = (col_i > 0) ? (int)((bits >> (col_i - 1)) & 1u) : 0;
            int right = (col_i < 7) ? (int)((bits >> (col_i + 1)) & 1u) : 0;
            int below = (int)((bn >> col_i) & 1u);
            if (below || !(left && right)) {
              if (scale == 1) gfx_put_px_c(fb, px0, py0 + 1, col);
              else gfx_fill_rect_c(fb, px0, py0 + scale, scale, scale, col);
            }
          }
        }
      }
      cx += 8 * scale;
    }
  }
}

static void gfx_blit_c(GfxFb *dst, GfxFb *src, int dx, int dy, int sx, int sy, int sw, int sh, int scale) {
  if (scale < 1) scale = 1;
  if (scale > 32) scale = 32;
  if (sx < 0) { sw += sx; dx -= sx * scale; sx = 0; }
  if (sy < 0) { sh += sy; dy -= sy * scale; sy = 0; }
  if (sx + sw > src->w) sw = src->w - sx;
  if (sy + sh > src->h) sh = src->h - sy;
  if (sw <= 0 || sh <= 0) return;
  for (int y = 0; y < sh; y++) {
    const u32 *srow = src->px + (uz)(sy + y) * (uz)src->w + (uz)sx;
    for (int x = 0; x < sw; x++) {
      u32 c = srow[x];
      if ((c & 0xFFu) == 0u) continue;
      if (scale == 1) gfx_put_px_c(dst, dx + x, dy + y, c);
      else gfx_fill_rect_c(dst, dx + x * scale, dy + y * scale, scale, scale, c);
    }
  }
}

/* Encode framebuffer to 24-bit uncompressed BMP (returns malloc'd buffer) */
static u8 *gfx_encode_bmp_raw_c(GfxFb *fb, uz *out_len) {
  uz row_bytes = (uz)fb->w * 3u;
  uz row_pad = (4u - (row_bytes & 3u)) & 3u;
  uz stride = row_bytes + row_pad;
  uz img_sz = stride * (uz)fb->h;
  uz tot = 54u + img_sz;
  u8 *b = (u8 *)xcalloc(tot, 1);
  /* BITMAPFILEHEADER (14 bytes) */
  b[0] = 'B'; b[1] = 'M';
  b[2] = (u8)(tot & 0xFFu); b[3] = (u8)((tot >> 8) & 0xFFu);
  b[4] = (u8)((tot >> 16) & 0xFFu); b[5] = (u8)((tot >> 24) & 0xFFu);
  b[10] = 54u;
  /* BITMAPINFOHEADER (40 bytes) */
  b[14] = 40u;
  u32 uw = (u32)fb->w, uh = (u32)fb->h;
  b[18] = (u8)(uw & 0xFFu); b[19] = (u8)((uw >> 8) & 0xFFu);
  b[20] = (u8)((uw >> 16) & 0xFFu); b[21] = (u8)((uw >> 24) & 0xFFu);
  b[22] = (u8)(uh & 0xFFu); b[23] = (u8)((uh >> 8) & 0xFFu);
  b[24] = (u8)((uh >> 16) & 0xFFu); b[25] = (u8)((uh >> 24) & 0xFFu);
  b[26] = 1u;  /* planes */
  b[28] = 24u; /* bpp */
  b[34] = (u8)(img_sz & 0xFFu); b[35] = (u8)((img_sz >> 8) & 0xFFu);
  b[36] = (u8)((img_sz >> 16) & 0xFFu); b[37] = (u8)((img_sz >> 24) & 0xFFu);
  /* Bottom-up BGR rows */
  for (int y = 0; y < fb->h; y++) {
    const u32 *src = fb->px + (uz)(fb->h - 1 - y) * (uz)fb->w;
    u8 *dst = b + 54u + (uz)y * stride;
    for (int x = 0; x < fb->w; x++) {
      u32 c = src[x];
      dst[x * 3 + 0] = (u8)((c >> 8) & 0xFFu);  /* B */
      dst[x * 3 + 1] = (u8)((c >> 16) & 0xFFu); /* G */
      dst[x * 3 + 2] = (u8)((c >> 24) & 0xFFu); /* R */
    }
  }
  *out_len = tot;
  return b;
}

static char *gfx_encode_ansi_c(GfxFb *fb, int max_w, int max_h, uz *out_len) {
  int tw = fb->w, th = fb->h;
  if (max_w > 0 && tw > max_w) tw = max_w;
  if (max_h > 0 && th > max_h * 2) th = max_h * 2;
  if (tw < 1) tw = 1;
  if (th < 1) th = 1;
  SB(sb);
  for (int y = 0; y < th; y += 2) {
    int sy0 = (int)(((i64)y * (i64)fb->h) / (i64)th);
    int sy1 = (y + 1 < th) ? (int)(((i64)(y + 1) * (i64)fb->h) / (i64)th) : -1;
    if (sy0 >= fb->h) sy0 = fb->h - 1;
    if (sy1 >= fb->h) sy1 = fb->h - 1;
    u32 last_t = 0x12345678u, last_b = 0x87654321u;
    int have_last = 0;
    for (int x = 0; x < tw; x++) {
      int sx = (int)(((i64)x * (i64)fb->w) / (i64)tw);
      if (sx >= fb->w) sx = fb->w - 1;
      u32 ct = fb->px[(uz)sy0 * (uz)fb->w + (uz)sx] & 0xFFFFFF00u;
      u32 cb = (sy1 >= 0) ? (fb->px[(uz)sy1 * (uz)fb->w + (uz)sx] & 0xFFFFFF00u) : 0u;
      if (!have_last || ct != last_t || cb != last_b) {
        char esc[48];
        if (sy1 >= 0) {
          snprintf(esc, sizeof(esc), "\x1b[38;2;%u;%u;%u;48;2;%u;%u;%um",
                   (unsigned)((ct >> 24) & 0xFFu), (unsigned)((ct >> 16) & 0xFFu), (unsigned)((ct >> 8) & 0xFFu),
                   (unsigned)((cb >> 24) & 0xFFu), (unsigned)((cb >> 16) & 0xFFu), (unsigned)((cb >> 8) & 0xFFu));
        } else {
          snprintf(esc, sizeof(esc), "\x1b[38;2;%u;%u;%u;49m",
                   (unsigned)((ct >> 24) & 0xFFu), (unsigned)((ct >> 16) & 0xFFu), (unsigned)((ct >> 8) & 0xFFu));
        }
        sb_s(&sb, esc);
        last_t = ct; last_b = cb; have_last = 1;
      }
      sb_n(&sb, "\xe2\x96\x80", 3); /* UTF-8 U+2580 UPPER HALF BLOCK */
    }
    sb_s(&sb, "\x1b[0m");
    if (y + 2 < th) sb_c(&sb, '\n');
  }
  *out_len = sb.len;
  return sb_take(&sb);
}

/* Linux evdev keycode -> unified shimu key name + printable ASCII */
static void gfx_evdev_to_key_c(u32 ev, int shift, char *key_out, uz ksz, char *txt_out, uz tsz, i64 *code_out) {
  static const char *const k_lo = "\0\0""1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./";
  static const char *const k_hi = "\0\0!@#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:\"~\0|ZXCVBNM<>?";
  key_out[0] = '\0'; txt_out[0] = '\0'; *code_out = 0;
  if (ev == 1)   { snprintf(key_out, ksz, "escape"); return; }
  if (ev == 14)  { snprintf(key_out, ksz, "backspace"); return; }
  if (ev == 15)  { snprintf(key_out, ksz, "tab"); return; }
  if (ev == 28 || ev == 96) { snprintf(key_out, ksz, "enter"); return; }
  if (ev == 57)  { snprintf(key_out, ksz, "space"); snprintf(txt_out, tsz, " "); *code_out = 32; return; }
  if (ev == 103) { snprintf(key_out, ksz, "up"); return; }
  if (ev == 108) { snprintf(key_out, ksz, "down"); return; }
  if (ev == 105) { snprintf(key_out, ksz, "left"); return; }
  if (ev == 106) { snprintf(key_out, ksz, "right"); return; }
  if (ev == 102) { snprintf(key_out, ksz, "home"); return; }
  if (ev == 107) { snprintf(key_out, ksz, "end"); return; }
  if (ev == 104) { snprintf(key_out, ksz, "page-up"); return; }
  if (ev == 109) { snprintf(key_out, ksz, "page-down"); return; }
  if (ev == 110) { snprintf(key_out, ksz, "insert"); return; }
  if (ev == 111) { snprintf(key_out, ksz, "delete"); return; }
  if (ev >= 59 && ev <= 68) { snprintf(key_out, ksz, "f%u", (unsigned)(ev - 58)); return; }
  if (ev == 87)  { snprintf(key_out, ksz, "f11"); return; }
  if (ev == 88)  { snprintf(key_out, ksz, "f12"); return; }
  if (ev == 42 || ev == 54) { snprintf(key_out, ksz, "shift"); return; }
  if (ev == 29 || ev == 97) { snprintf(key_out, ksz, "ctrl"); return; }
  if (ev == 56 || ev == 100) { snprintf(key_out, ksz, "alt"); return; }
  if (ev < 54) {
    char ch = shift ? k_hi[ev] : k_lo[ev];
    if (ch) {
      snprintf(key_out, ksz, "%c", ch);
      snprintf(txt_out, tsz, "%c", ch);
      *code_out = (i64)(unsigned char)ch;
      return;
    }
  }
  snprintf(key_out, ksz, "key-%u", (unsigned)ev);
}

static Val *gfx_event_to_val_c(const GfxEvent *e) {
  Val *m = mkm();
  if (e->kind == 1) {
    mputs(m, "type", "mouse");
    mputs(m, "action", e->action[0] ? e->action : "move");
    mputi(m, "button", e->button);
    mputi(m, "buttons", e->buttons);
    mputi(m, "x", e->x);
    mputi(m, "y", e->y);
    mput(m, "ctrl", mk_bool(e->ctrl));
    mput(m, "alt", mk_bool(e->alt));
    mput(m, "shift", mk_bool(e->shift));
  } else if (e->kind == 2) {
    mputs(m, "type", "key");
    mputs(m, "action", e->action[0] ? e->action : "down");
    mputs(m, "key", e->key);
    mputs(m, "text", e->text);
    mputi(m, "code", e->code);
    mput(m, "ctrl", mk_bool(e->ctrl));
    mput(m, "alt", mk_bool(e->alt));
    mput(m, "shift", mk_bool(e->shift));
  } else if (e->kind == 3) {
    mputs(m, "type", "resize");
    mputi(m, "w", e->w);
    mputi(m, "h", e->h);
  } else {
    mputs(m, "type", "close");
  }
  return m;
}

static int gfx_val_to_event_c(Val *m, GfxEvent *e) {
  memset(e, 0, sizeof(*e));
  if (!m || m->type != T_MAP) return 0;
  int f = 0;
  Val *tv = mget(m, "type", &f);
  if (!f || tv->type != T_STR) return 0;
  if (STREQ(tv->u.str.s, "mouse")) {
    e->kind = 1;
    Val *av = mget(m, "action", &f);
    snprintf(e->action, sizeof(e->action), "%s", (f && av->type == T_STR) ? av->u.str.s : "move");
    Val *v;
    v = mget(m, "button", &f);  if (f && v->type == T_INT) e->button = (int)v->u.i;
    v = mget(m, "buttons", &f); if (f && v->type == T_INT) e->buttons = (int)v->u.i;
    v = mget(m, "x", &f);       if (f && v->type == T_INT) e->x = (int)v->u.i;
    v = mget(m, "y", &f);       if (f && v->type == T_INT) e->y = (int)v->u.i;
    v = mget(m, "ctrl", &f);    if (f) e->ctrl = is_truthy(v);
    v = mget(m, "alt", &f);     if (f) e->alt = is_truthy(v);
    v = mget(m, "shift", &f);   if (f) e->shift = is_truthy(v);
    return 1;
  }
  if (STREQ(tv->u.str.s, "key")) {
    e->kind = 2;
    Val *av = mget(m, "action", &f);
    snprintf(e->action, sizeof(e->action), "%s", (f && av->type == T_STR) ? av->u.str.s : "down");
    Val *kv = mget(m, "key", &f);
    if (f && kv->type == T_STR) snprintf(e->key, sizeof(e->key), "%s", kv->u.str.s);
    Val *txv = mget(m, "text", &f);
    if (f && txv->type == T_STR) snprintf(e->text, sizeof(e->text), "%s", txv->u.str.s);
    else if (e->key[0] && !e->key[1]) { e->text[0] = e->key[0]; e->text[1] = '\0'; }
    Val *cv = mget(m, "code", &f);
    if (f && cv->type == T_INT) e->code = cv->u.i;
    else if (e->text[0]) e->code = (i64)(unsigned char)e->text[0];
    Val *v;
    v = mget(m, "ctrl", &f);  if (f) e->ctrl = is_truthy(v);
    v = mget(m, "alt", &f);   if (f) e->alt = is_truthy(v);
    v = mget(m, "shift", &f); if (f) e->shift = is_truthy(v);
    return 1;
  }
  if (STREQ(tv->u.str.s, "resize")) {
    e->kind = 3;
    Val *wv = mget(m, "w", &f); if (f && wv->type == T_INT) e->w = (int)wv->u.i;
    Val *hv = mget(m, "h", &f); if (f && hv->type == T_INT) e->h = (int)hv->u.i;
    return 1;
  }
  if (STREQ(tv->u.str.s, "close")) {
    e->kind = 4;
    return 1;
  }
  return 0;
}
