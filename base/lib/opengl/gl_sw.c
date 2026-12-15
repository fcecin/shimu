/* ============================================================================
 * base/lib/opengl/gl_sw.c — Zero-Library Software OpenGL 1.1 + GLU + GLUT Pipeline
 *
 * Strict ISO C99, ZERO -lm, ZERO libGL, ZERO Mesa, ZERO EGL, ZERO Vulkan.
 * Implements immediate-mode OpenGL 1.1 (glBegin/glEnd, 4x4 matrix stacks,
 * gluPerspective, glOrtho, gluLookAt, near-plane clipping, 32-bit Z-buffer,
 * Gouraud shading, Blinn-Phong directional lighting, perspective-correct
 * texture mapping with alpha-cutout for 2D sprites, linear fog, wireframe,
 * and procedural GLUT solids including the Utah Teapot).
 *
 * Outputs Bayer 4x4 ordered-dithered 6x7x6 RGB indexed frames (W*H + 768 bytes)
 * directly consumable by shimu's (gfx/blit-indexed) at 60 FPS across Wayland,
 * X11, Cocoa, Win32, Web, SSH TTY, and Headless.
 * ============================================================================ */

#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "gl_vk.h"

typedef uint8_t  u8;
typedef uint32_t u32;

/* ---- Zero-libm math helpers (accurate to ~1e-6) ---- */
#define GL_PI 3.14159265358979323846f

static float gl_fabs(float x) { return x < 0.0f ? -x : x; }
static int gl_isfinite(float x) { return (x == x) && ((x - x) == 0.0f); }

static float gl_sqrt(float x) {
  if (!(x > 0.0f)) return 0.0f;
  /* IEEE-754 exponent-halving initial guess + 4 Newton-Raphson iterations */
  uint32_t bits = 0;
  memcpy(&bits, &x, sizeof(bits));
  bits = (bits >> 1) + 0x1FC00000u;
  float g = 1.0f;
  memcpy(&g, &bits, sizeof(g));
  for (int i = 0; i < 4; i++) g = 0.5f * (g + x / g);
  return g;
}

static float gl_sin_d(double xd) {
  if (!(xd == xd) || xd > 1e15 || xd < -1e15) return 0.0f;
  const double tp = 6.28318530717958647692;
  const double pi = 3.14159265358979323846;
  /* Overflow-safe double range reduction into [-pi/2, pi/2] */
  double q = (xd >= 0.0) ? (double)(int64_t)(xd / tp + 0.5) : (double)(int64_t)(xd / tp - 0.5);
  xd -= q * tp;
  if (xd > pi * 0.5) xd = pi - xd;
  else if (xd < -pi * 0.5) xd = -pi - xd;
  double x2 = xd * xd;
  /* Degree-11 Taylor series: max error < 6e-8 across [-pi/2, pi/2], cos(0) == 1.0f exact */
  double s = xd * (1.0 - x2 * (1.0 / 6.0 - x2 * (1.0 / 120.0 - x2 * (1.0 / 5040.0 - x2 * (1.0 / 362880.0 - x2 * (1.0 / 39916800.0))))));
  if (s > 1.0) s = 1.0;
  if (s < -1.0) s = -1.0;
  return (float)s;
}

static float gl_sin(float x) { return gl_sin_d((double)x); }
static float gl_cos(float x) { return gl_sin_d((double)x + 1.57079632679489661923); }
static float gl_tan(float x) { float c = gl_cos(x); return gl_fabs(c) < 1e-6f ? 1e6f : gl_sin(x) / c; }
static float gl_clamp01(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }

/* ---- OpenGL Constants ---- */
enum {
  PRIM_POINTS = 0, PRIM_LINES = 1, PRIM_LINE_STRIP = 2, PRIM_LINE_LOOP = 3,
  PRIM_TRIANGLES = 4, PRIM_TRI_STRIP = 5, PRIM_TRI_FAN = 6, PRIM_QUADS = 7, PRIM_QUAD_STRIP = 8
};

#define MAX_TEX   32
#define MAX_VTX   4096
#define MV_DEPTH  32
#define PR_DEPTH  8

typedef struct { float m[16]; } Mat4; /* Column-major OpenGL convention */

typedef struct {
  float x, y, z, w;    /* Clip / screen coords */
  float r, g, b, a;    /* Vertex color */
  float u, v;          /* Texture coords */
  float eye_z;         /* Eye-space depth for fog */
} Vtx;

typedef struct {
  int w, h;
  u8 *rgba;
} Tex2D;

static struct {
  int fb_w, fb_h;
  u8  *col_rgb; /* 3 bytes per pixel (R,G,B) */
  float *zbuf;
  u8  *out_idx; /* W*H + 768 bytes */
  u8  pal[768];

  /* Clear & state */
  float clear_r, clear_g, clear_b;
  int en_depth, en_cull, en_light, en_tex, en_fog, en_blend, wireframe;
  int mat_mode; /* 0 = MODELVIEW, 1 = PROJECTION */
  Mat4 mv[MV_DEPTH]; int mv_top;
  Mat4 pr[PR_DEPTH]; int pr_top;

  /* Light 0 & Fog */
  float ldir[3];       /* normalized light direction */
  float lamb, ldiff, lspec;
  float fog_r, fog_g, fog_b, fog_start, fog_end;

  /* Current vertex attributes */
  float cur_r, cur_g, cur_b, cur_a;
  float cur_nx, cur_ny, cur_nz;
  float cur_u, cur_v;

  /* Immediate mode assembly */
  int in_begin, prim_mode;
  Vtx vbuf[MAX_VTX];
  int vcnt;

  /* Textures */
  Tex2D tex[MAX_TEX];
  int bound_tex;

  /* Hardware Vulkan GPU acceleration & True-Color RGB24 mode */
  int vk_avail;
  int use_vk;
  int out_rgb24;
} G;

/* ---- Matrix Math (Column-Major OpenGL 1.1) ---- */
static Mat4 mat_id(void) {
  Mat4 r; memset(&r, 0, sizeof(r));
  r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
  return r;
}

static Mat4 mat_mul(Mat4 a, Mat4 b) {
  Mat4 r;
  for (int col = 0; col < 4; col++) {
    for (int row = 0; row < 4; row++) {
      r.m[col * 4 + row] =
        a.m[0 * 4 + row] * b.m[col * 4 + 0] +
        a.m[1 * 4 + row] * b.m[col * 4 + 1] +
        a.m[2 * 4 + row] * b.m[col * 4 + 2] +
        a.m[3 * 4 + row] * b.m[col * 4 + 3];
    }
  }
  return r;
}

static Mat4 *cur_mat(void) { return G.mat_mode == 0 ? &G.mv[G.mv_top] : &G.pr[G.pr_top]; }

static void gl_mul_cur(Mat4 t) { Mat4 *c = cur_mat(); *c = mat_mul(*c, t); }

static void gl_translatef(float x, float y, float z) {
  Mat4 t = mat_id(); t.m[12] = x; t.m[13] = y; t.m[14] = z; gl_mul_cur(t);
}

static void gl_scalef(float x, float y, float z) {
  Mat4 t = mat_id(); t.m[0] = x; t.m[5] = y; t.m[10] = z; gl_mul_cur(t);
}

static void gl_rotatef(float deg, float x, float y, float z) {
  float len = gl_sqrt(x * x + y * y + z * z);
  if (len < 1e-6f) return;
  x /= len; y /= len; z /= len;
  float rad = deg * (GL_PI / 180.0f);
  float c = gl_cos(rad), s = gl_sin(rad), ic = 1.0f - c;
  Mat4 t = mat_id();
  t.m[0] = x*x*ic + c;     t.m[4] = x*y*ic - z*s;   t.m[8]  = x*z*ic + y*s;
  t.m[1] = y*x*ic + z*s;   t.m[5] = y*y*ic + c;     t.m[9]  = y*z*ic - x*s;
  t.m[2] = z*x*ic - y*s;   t.m[6] = z*y*ic + x*s;   t.m[10] = z*z*ic + c;
  gl_mul_cur(t);
}

static void gl_ortho(float l, float r, float b, float t, float n, float f) {
  if (!(gl_fabs(r - l) >= 1e-7f) || !(gl_fabs(t - b) >= 1e-7f) || !(gl_fabs(f - n) >= 1e-7f)) return;
  if (!gl_isfinite(l) || !gl_isfinite(r) || !gl_isfinite(b) || !gl_isfinite(t) || !gl_isfinite(n) || !gl_isfinite(f)) return;
  Mat4 m = mat_id();
  m.m[0]  = 2.0f / (r - l);
  m.m[5]  = 2.0f / (t - b);
  m.m[10] = -2.0f / (f - n);
  m.m[12] = -(r + l) / (r - l);
  m.m[13] = -(t + b) / (t - b);
  m.m[14] = -(f + n) / (f - n);
  gl_mul_cur(m);
}

static void glu_perspective(float fovy_deg, float aspect, float znear, float zfar) {
  if (!(fovy_deg > 0.1f && fovy_deg < 179.9f) || !(gl_fabs(aspect) >= 1e-6f) ||
      !(znear > 0.0f) || !(zfar > 0.0f) || !(gl_fabs(znear - zfar) >= 1e-7f)) return;
  if (!gl_isfinite(aspect) || !gl_isfinite(znear) || !gl_isfinite(zfar)) return;
  float tn = gl_tan(fovy_deg * 0.5f * (GL_PI / 180.0f));
  if (!(gl_fabs(tn) >= 1e-6f)) return;
  float f = 1.0f / tn;
  Mat4 m; memset(&m, 0, sizeof(m));
  m.m[0]  = f / aspect;
  m.m[5]  = f;
  m.m[10] = (zfar + znear) / (znear - zfar);
  m.m[11] = -1.0f;
  m.m[14] = (2.0f * zfar * znear) / (znear - zfar);
  gl_mul_cur(m);
}

static void glu_lookat(float ex, float ey, float ez, float cx, float cy, float cz, float ux, float uy, float uz) {
  float fx = cx - ex, fy = cy - ey, fz = cz - ez;
  float fl = gl_sqrt(fx*fx + fy*fy + fz*fz); if (fl < 1e-6f) fl = 1.0f;
  fx /= fl; fy /= fl; fz /= fl;
  float sx = fy*uz - fz*uy, sy = fz*ux - fx*uz, sz = fx*uy - fy*ux;
  float sl = gl_sqrt(sx*sx + sy*sy + sz*sz); if (sl < 1e-6f) sl = 1.0f;
  sx /= sl; sy /= sl; sz /= sl;
  float rx = sy*fz - sz*fy, ry = sz*fx - sx*fz, rz = sx*fy - sy*fx;
  Mat4 m = mat_id();
  m.m[0] = sx; m.m[4] = sy; m.m[8]  = sz;
  m.m[1] = rx; m.m[5] = ry; m.m[9]  = rz;
  m.m[2] = -fx; m.m[6] = -fy; m.m[10] = -fz;
  gl_mul_cur(m);
  gl_translatef(-ex, -ey, -ez);
}

/* ---- Bayer 4x4 Ordered Dithering into 6x7x6 RGB Palette (252 + 4 grays) ---- */
static void init_rgb_palette(void) {
  int idx = 0;
  for (int r = 0; r < 6; r++) {
    for (int g = 0; g < 7; g++) {
      for (int b = 0; b < 6; b++) {
        G.pal[idx * 3 + 0] = (u8)((r * 255) / 5);
        G.pal[idx * 3 + 1] = (u8)((g * 255) / 6);
        G.pal[idx * 3 + 2] = (u8)((b * 255) / 5);
        idx++;
      }
    }
  }
  for (int k = 0; k < 4; k++) {
    u8 gv = (u8)(k * 85);
    G.pal[(252 + k) * 3 + 0] = gv;
    G.pal[(252 + k) * 3 + 1] = gv;
    G.pal[(252 + k) * 3 + 2] = gv;
  }
}

static const int BAYER4[16] = {
   0,  8,  2, 10,
  12,  4, 14,  6,
   3, 11,  1,  9,
  15,  7, 13,  5
};

static int write_indexed_frame(const char *path) {
  int w = G.fb_w, h = G.fb_h;
  for (int y = 0; y < h; y++) {
    int by = (y & 3) << 2;
    for (int x = 0; x < w; x++) {
      int p = (y * w + x) * 3;
      int d = BAYER4[by | (x & 3)] - 8; /* -8..+7 */
      int r = (int)G.col_rgb[p + 0] + d * 3;
      int g = (int)G.col_rgb[p + 1] + d * 2;
      int b = (int)G.col_rgb[p + 2] + d * 3;
      if (r < 0) r = 0;
      if (r > 255) r = 255;
      if (g < 0) g = 0;
      if (g > 255) g = 255;
      if (b < 0) b = 0;
      if (b > 255) b = 255;
      int ri = (r * 5 + 127) / 255;
      int gi = (g * 6 + 127) / 255;
      int bi = (b * 5 + 127) / 255;
      G.out_idx[y * w + x] = (u8)((ri * 7 + gi) * 6 + bi);
    }
  }
  size_t total = (size_t)w * (size_t)h + 768u;
  memcpy(G.out_idx + (size_t)w * (size_t)h, G.pal, 768u);
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  size_t nw = fwrite(G.out_idx, 1, total, f);
  int rc = fclose(f);
  return (nw == total && rc == 0) ? 1 : 0;
}

/* ---- Pixel Write with Z-buffer, Fog & Alpha Blend ---- */
static void put_frag(int x, int y, float z, float r, float g, float b, float a, float ez) {
  if (x < 0 || x >= G.fb_w || y < 0 || y >= G.fb_h) return;
  if (!gl_isfinite(z)) return;
  int idx = y * G.fb_w + x;
  if (G.en_depth) {
    if (!(z <= G.zbuf[idx])) return;
    G.zbuf[idx] = z;
  }
  if (G.en_fog && G.fog_end > G.fog_start) {
    float dist = ez < 0.0f ? -ez : ez;
    float f = gl_clamp01((dist - G.fog_start) / (G.fog_end - G.fog_start));
    r = r * (1.0f - f) + G.fog_r * f;
    g = g * (1.0f - f) + G.fog_g * f;
    b = b * (1.0f - f) + G.fog_b * f;
  }
  u8 *dst = &G.col_rgb[idx * 3];
  if (G.en_blend && a < 0.99f) {
    float ia = 1.0f - a;
    r = r * a + ((float)dst[0] / 255.0f) * ia;
    g = g * a + ((float)dst[1] / 255.0f) * ia;
    b = b * a + ((float)dst[2] / 255.0f) * ia;
  }
  dst[0] = (u8)(gl_clamp01(r) * 255.0f + 0.5f);
  dst[1] = (u8)(gl_clamp01(g) * 255.0f + 0.5f);
  dst[2] = (u8)(gl_clamp01(b) * 255.0f + 0.5f);
}

/* ---- Bresenham 3D Z-buffered Line ---- */
static void draw_line_ndc(Vtx a, Vtx b) {
  if (!gl_isfinite(a.x) || !gl_isfinite(a.y) || !gl_isfinite(a.z) ||
      !gl_isfinite(b.x) || !gl_isfinite(b.y) || !gl_isfinite(b.z)) return;
  float x0 = (a.x * 0.5f + 0.5f) * (float)(G.fb_w - 1);
  float y0 = (0.5f - a.y * 0.5f) * (float)(G.fb_h - 1);
  float x1 = (b.x * 0.5f + 0.5f) * (float)(G.fb_w - 1);
  float y1 = (0.5f - b.y * 0.5f) * (float)(G.fb_h - 1);
  if (!gl_isfinite(x0) || !gl_isfinite(y0) || !gl_isfinite(x1) || !gl_isfinite(y1)) return;
  float dx = x1 - x0, dy = y1 - y0;
  float steps = gl_fabs(dx) > gl_fabs(dy) ? gl_fabs(dx) : gl_fabs(dy);
  if (!gl_isfinite(steps)) return;
  if (steps > 2048.0f) steps = 2048.0f;
  int n = (int)steps;
  if (n < 1) n = 1;
  for (int i = 0; i <= n; i++) {
    float t = (float)i / (float)n;
    float fx = x0 + dx * t + 0.5f;
    float fy = y0 + dy * t + 0.5f;
    if (!(fx >= -1.0f && fx <= (float)(G.fb_w + 1) && fy >= -1.0f && fy <= (float)(G.fb_h + 1))) continue;
    int px = (int)fx;
    int py = (int)fy;
    float raw_z = a.z + (b.z - a.z) * t;
    if (raw_z < -1.0f || raw_z > 1.0f) continue;
    float z = raw_z - 0.0005f;
    float r = a.r + (b.r - a.r) * t;
    float g = a.g + (b.g - a.g) * t;
    float bl = a.b + (b.b - a.b) * t;
    float al = a.a + (b.a - a.a) * t;
    float ez = a.eye_z + (b.eye_z - a.eye_z) * t;
    put_frag(px, py, z, r, g, bl, al, ez);
  }
}

/* ---- Rasterize Clipped Triangle (Gouraud + Perspective-Correct Texture + Z) ---- */
static void raster_tri_clip(Vtx c0, Vtx c1, Vtx c2) {
  /* Divide by w (with 1/w stored in w for perspective-correct interpolation!) */
  Vtx v[3]; v[0] = c0; v[1] = c1; v[2] = c2;
  for (int i = 0; i < 3; i++) {
    if (!gl_isfinite(v[i].x) || !gl_isfinite(v[i].y) || !gl_isfinite(v[i].z) || !gl_isfinite(v[i].w)) return;
    float invw = (gl_fabs(v[i].w) < 1e-6f) ? 1.0f : (1.0f / v[i].w);
    v[i].x = (v[i].x * invw * 0.5f + 0.5f) * (float)G.fb_w;
    v[i].y = (0.5f - v[i].y * invw * 0.5f) * (float)G.fb_h;
    v[i].z = v[i].z * invw;
    v[i].w = invw;
    v[i].u *= invw;
    v[i].v *= invw;
    if (!gl_isfinite(v[i].x) || !gl_isfinite(v[i].y) || !gl_isfinite(v[i].z)) return;
  }

  float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y);
  if (!(gl_fabs(area) >= 0.25f) || !gl_isfinite(area)) return;
  /* Note: screen Y goes down, so CCW in OpenGL has area < 0 */
  if (G.en_cull && !(area <= 0.0f)) return;

  /* Canonicalize to CCW-on-screen (area < 0) so the top-left fill rule prevents shared-edge seams */
  if (area > 0.0f) {
    Vtx tmp = v[1]; v[1] = v[2]; v[2] = tmp;
    area = -area;
  }

  float minx = v[0].x; if (v[1].x < minx) minx = v[1].x; if (v[2].x < minx) minx = v[2].x;
  float maxx = v[0].x; if (v[1].x > maxx) maxx = v[1].x; if (v[2].x > maxx) maxx = v[2].x;
  float miny = v[0].y; if (v[1].y < miny) miny = v[1].y; if (v[2].y < miny) miny = v[2].y;
  float maxy = v[0].y; if (v[1].y > maxy) maxy = v[1].y; if (v[2].y > maxy) maxy = v[2].y;

  /* Guard NaN/huge coords BEFORE float->int conversion (prevents C99 UB / ARM INT_MAX+1 overflow) */
  if (!(minx == minx && maxx == maxx && miny == miny && maxy == maxy)) return;
  if (maxx < 0.0f || maxy < 0.0f || minx >= (float)G.fb_w || miny >= (float)G.fb_h) return;
  if (minx < 0.0f) minx = 0.0f;
  if (miny < 0.0f) miny = 0.0f;
  if (maxx > (float)(G.fb_w - 1)) maxx = (float)(G.fb_w - 1);
  if (maxy > (float)(G.fb_h - 1)) maxy = (float)(G.fb_h - 1);

  int ix0 = (int)minx;
  int iy0 = (int)miny;
  int ix1 = (int)maxx + 1; if (ix1 >= G.fb_w) ix1 = G.fb_w - 1;
  int iy1 = (int)maxy + 1; if (iy1 >= G.fb_h) iy1 = G.fb_h - 1;

  float inv_pos_area = -1.0f / area;
  int tl0 = (v[2].y > v[1].y) || (v[2].y == v[1].y && v[2].x < v[1].x);
  int tl1 = (v[0].y > v[2].y) || (v[0].y == v[2].y && v[0].x < v[2].x);
  int tl2 = (v[1].y > v[0].y) || (v[1].y == v[0].y && v[1].x < v[0].x);
  Tex2D *tx = (G.en_tex && G.bound_tex >= 0 && G.bound_tex < MAX_TEX && G.tex[G.bound_tex].rgba)
              ? &G.tex[G.bound_tex] : NULL;

  for (int py = iy0; py <= iy1; py++) {
    float fy = (float)py + 0.5f;
    for (int px = ix0; px <= ix1; px++) {
      float fx = (float)px + 0.5f;
      float e0 = (v[2].x - fx) * (v[1].y - fy) - (v[1].x - fx) * (v[2].y - fy);
      float e1 = (v[0].x - fx) * (v[2].y - fy) - (v[2].x - fx) * (v[0].y - fy);
      float e2 = (v[1].x - fx) * (v[0].y - fy) - (v[0].x - fx) * (v[1].y - fy);
      if (tl0 ? !(e0 >= 0.0f) : !(e0 > 0.0f)) continue;
      if (tl1 ? !(e1 >= 0.0f) : !(e1 > 0.0f)) continue;
      if (tl2 ? !(e2 >= 0.0f) : !(e2 > 0.0f)) continue;
      float w0 = e0 * inv_pos_area;
      float w1 = e1 * inv_pos_area;
      float w2 = e2 * inv_pos_area;

      float z = w0 * v[0].z + w1 * v[1].z + w2 * v[2].z;
      if (!(z >= -1.0f && z <= 1.0f)) continue;
      if (G.en_depth && !(z <= G.zbuf[py * G.fb_w + px])) continue;

      float r = w0 * v[0].r + w1 * v[1].r + w2 * v[2].r;
      float g = w0 * v[0].g + w1 * v[1].g + w2 * v[2].g;
      float b = w0 * v[0].b + w1 * v[1].b + w2 * v[2].b;
      float a = w0 * v[0].a + w1 * v[1].a + w2 * v[2].a;
      float ez = w0 * v[0].eye_z + w1 * v[1].eye_z + w2 * v[2].eye_z;

      if (tx) {
        float iw = w0 * v[0].w + w1 * v[1].w + w2 * v[2].w;
        float tu = (w0 * v[0].u + w1 * v[1].u + w2 * v[2].u) / (gl_fabs(iw) < 1e-6f ? 1.0f : iw);
        float tv = (w0 * v[0].v + w1 * v[1].v + w2 * v[2].v) / (gl_fabs(iw) < 1e-6f ? 1.0f : iw);
        if (!gl_isfinite(tu) || tu > 1e7f || tu < -1e7f) tu = 0.0f;
        if (!gl_isfinite(tv) || tv > 1e7f || tv < -1e7f) tv = 0.0f;
        tu -= (float)(int)tu; if (tu < 0.0f) tu += 1.0f;
        tv -= (float)(int)tv; if (tv < 0.0f) tv += 1.0f;
        int ux = (int)(tu * (float)tx->w) % tx->w; if (ux < 0) ux += tx->w;
        int vy = (int)(tv * (float)tx->h) % tx->h; if (vy < 0) vy += tx->h;
        const u8 *tp = &tx->rgba[(vy * tx->w + ux) * 4];
        if (tp[3] < 128) continue; /* crisp alpha cutout for 2D sprites! */
        r *= (float)tp[0] / 255.0f;
        g *= (float)tp[1] / 255.0f;
        b *= (float)tp[2] / 255.0f;
        a *= (float)tp[3] / 255.0f;
      }
      put_frag(px, py, z, r, g, b, a, ez);
    }
  }
}

/* Near-plane clip (z + w >= 0) so camera-crossing triangles never explode */
static Vtx lerp_vtx(Vtx a, Vtx b, float t) {
  Vtx o;
  o.x = a.x + (b.x - a.x) * t; o.y = a.y + (b.y - a.y) * t;
  o.z = a.z + (b.z - a.z) * t; o.w = a.w + (b.w - a.w) * t;
  o.r = a.r + (b.r - a.r) * t; o.g = a.g + (b.g - a.g) * t;
  o.b = a.b + (b.b - a.b) * t; o.a = a.a + (b.a - a.a) * t;
  o.u = a.u + (b.u - a.u) * t; o.v = a.v + (b.v - a.v) * t;
  o.eye_z = a.eye_z + (b.eye_z - a.eye_z) * t;
  return o;
}

static int write_rgb24_frame(const char *path) {
  size_t total = (size_t)G.fb_w * (size_t)G.fb_h * 3u;
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  size_t nw = fwrite(G.col_rgb, 1, total, f);
  int rc = fclose(f);
  return (nw == total && rc == 0) ? 1 : 0;
}

static VkGlVtx vtx_to_vk(Vtx v) {
  VkGlVtx o;
  o.x = v.x; o.y = v.y; o.z = v.z; o.w = v.w;
  o.r = v.r; o.g = v.g; o.b = v.b; o.a = v.a;
  o.u = v.u; o.v = v.v; o.eye_z = v.eye_z; o.pad = 0.0f;
  return o;
}

static VkGlPush cur_vk_push(void) {
  VkGlPush pc;
  pc.fog_r = G.fog_r; pc.fog_g = G.fog_g; pc.fog_b = G.fog_b;
  pc.en_fog = (G.en_fog && G.fog_end > G.fog_start) ? 1.0f : 0.0f;
  pc.fog_start = G.fog_start;
  pc.fog_inv = (G.fog_end > G.fog_start) ? (1.0f / (G.fog_end - G.fog_start)) : 0.0f;
  pc.pad0 = 0.0f; pc.pad1 = 0.0f;
  return pc;
}

static int cur_vk_tri_pipe(int allow_cull) {
  return (G.en_depth ? 4 : 0) | (G.en_blend ? 2 : 0) | ((allow_cull && G.en_cull) ? 1 : 0);
}

static int cur_vk_line_pipe(void) {
  return 8 | (G.en_depth ? 2 : 0) | (G.en_blend ? 1 : 0);
}

static int clip_tri_is_front(Vtx a, Vtx b, Vtx c) {
  float det = a.x * (b.y * c.w - b.w * c.y)
            - a.y * (b.x * c.w - b.w * c.x)
            + a.w * (b.x * c.y - b.y * c.x);
  return det > 0.0f;
}

static void submit_line(Vtx a, Vtx b);

static int wireframe_culled(Vtx v0, Vtx v1, Vtx v2) {
  if (!G.en_cull) return 0;
  if (v0.w > 0.0f && v1.w > 0.0f && v2.w > 0.0f) return !clip_tri_is_front(v0, v1, v2);
  Vtx in[3]; in[0] = v0; in[1] = v1; in[2] = v2;
  Vtx out[4]; int nout = 0;
  for (int i = 0; i < 3; i++) {
    Vtx a = in[i], b = in[(i + 1) % 3];
    float da = a.z + a.w, db = b.z + b.w;
    int ia = (da >= 0.0f), ib = (db >= 0.0f);
    if (ia && nout < 4) out[nout++] = a;
    if (ia != ib && nout < 4) out[nout++] = lerp_vtx(a, b, da / (da - db));
  }
  if (nout < 3) return 1;
  if (clip_tri_is_front(out[0], out[1], out[2])) return 0;
  if (nout == 4 && clip_tri_is_front(out[0], out[2], out[3])) return 0;
  return 1;
}

static void submit_tri(Vtx v0, Vtx v1, Vtx v2) {
  if (G.use_vk && VK.ready) {
    VkGlPush pc = cur_vk_push();
    int tslot = (G.en_tex && G.bound_tex >= 0 && G.bound_tex < MAX_TEX && G.tex[G.bound_tex].rgba) ? G.bound_tex : 32;
    if (G.wireframe) {
      if (wireframe_culled(v0, v1, v2)) return;
      VkGlVtx lv[6];
      lv[0] = vtx_to_vk(v0); lv[1] = vtx_to_vk(v1);
      lv[2] = vtx_to_vk(v1); lv[3] = vtx_to_vk(v2);
      lv[4] = vtx_to_vk(v2); lv[5] = vtx_to_vk(v0);
      gl_vk_push_verts(lv, 6, cur_vk_line_pipe(), 32, &pc);
    } else {
      int pidx = cur_vk_tri_pipe(1);
      VkGlVtx tv[3];
      tv[0] = vtx_to_vk(v0); tv[1] = vtx_to_vk(v1); tv[2] = vtx_to_vk(v2);
      gl_vk_push_verts(tv, 3, pidx, tslot, &pc);
    }
    return;
  }
  if (G.wireframe) {
    if (wireframe_culled(v0, v1, v2)) return;
    submit_line(v0, v1);
    submit_line(v1, v2);
    submit_line(v2, v0);
    return;
  }
  Vtx in[3]; in[0] = v0; in[1] = v1; in[2] = v2;
  Vtx out[4]; int nout = 0;
  for (int i = 0; i < 3; i++) {
    Vtx a = in[i], b = in[(i + 1) % 3];
    float da = a.z + a.w, db = b.z + b.w;
    int ia = (da >= 0.0f), ib = (db >= 0.0f);
    if (ia && nout < 4) out[nout++] = a;
    if (ia != ib && nout < 4) {
      float t = da / (da - db);
      out[nout++] = lerp_vtx(a, b, t);
    }
  }
  if (nout == 3) raster_tri_clip(out[0], out[1], out[2]);
  else if (nout == 4) {
    raster_tri_clip(out[0], out[1], out[2]);
    raster_tri_clip(out[0], out[2], out[3]);
  }
}

/* ---- Transform Vertex + Blinn-Phong Directional Lighting ---- */
static Vtx transform_vertex(float x, float y, float z) {
  const float *mv = G.mv[G.mv_top].m;
  const float *pr = G.pr[G.pr_top].m;
  float ex = mv[0]*x + mv[4]*y + mv[8]*z  + mv[12];
  float ey = mv[1]*x + mv[5]*y + mv[9]*z  + mv[13];
  float ez = mv[2]*x + mv[6]*y + mv[10]*z + mv[14];
  float ew = mv[3]*x + mv[7]*y + mv[11]*z + mv[15];

  Vtx out;
  out.x = pr[0]*ex + pr[4]*ey + pr[8]*ez  + pr[12]*ew;
  out.y = pr[1]*ex + pr[5]*ey + pr[9]*ez  + pr[13]*ew;
  out.z = pr[2]*ex + pr[6]*ey + pr[10]*ez + pr[14]*ew;
  out.w = pr[3]*ex + pr[7]*ey + pr[11]*ez + pr[15]*ew;
  out.eye_z = ez;
  out.u = G.cur_u; out.v = G.cur_v;
  out.a = G.cur_a;

  if (G.en_light) {
    /* Transform normal by inverse-transpose of upper-left 3x3 of modelview (exact under non-uniform scale!) */
    float m00 = mv[0], m01 = mv[4], m02 = mv[8];
    float m10 = mv[1], m11 = mv[5], m12 = mv[9];
    float m20 = mv[2], m21 = mv[6], m22 = mv[10];
    float c00 =  (m11*m22 - m12*m21), c01 = -(m10*m22 - m12*m20), c02 =  (m10*m21 - m11*m20);
    float c10 = -(m01*m22 - m02*m21), c11 =  (m00*m22 - m02*m20), c12 = -(m00*m21 - m01*m20);
    float c20 =  (m01*m12 - m02*m11), c21 = -(m00*m12 - m02*m10), c22 =  (m00*m11 - m01*m10);
    float det = m00*c00 + m01*c01 + m02*c02;
    float nx, ny, nz;
    if (gl_fabs(det) > 1e-12f) {
      float id = 1.0f / det;
      nx = (c00*G.cur_nx + c01*G.cur_ny + c02*G.cur_nz) * id;
      ny = (c10*G.cur_nx + c11*G.cur_ny + c12*G.cur_nz) * id;
      nz = (c20*G.cur_nx + c21*G.cur_ny + c22*G.cur_nz) * id;
    } else {
      nx = m00*G.cur_nx + m01*G.cur_ny + m02*G.cur_nz;
      ny = m10*G.cur_nx + m11*G.cur_ny + m12*G.cur_nz;
      nz = m20*G.cur_nx + m21*G.cur_ny + m22*G.cur_nz;
    }
    float nl = gl_sqrt(nx*nx + ny*ny + nz*nz);
    if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; }
    float ndl = nx * G.ldir[0] + ny * G.ldir[1] + nz * G.ldir[2];
    float spec = 0.0f;
    if (ndl > 0.0f) {
      /* Blinn-Phong half-vector specular (eye view along +Z in eye space; gated on N.L > 0) */
      float hx = G.ldir[0], hy = G.ldir[1], hz = G.ldir[2] + 1.0f;
      float hl = gl_sqrt(hx*hx + hy*hy + hz*hz);
      if (hl > 1e-6f) { hx /= hl; hy /= hl; hz /= hl; }
      float ndh = nx * hx + ny * hy + nz * hz;
      if (ndh > 0.0f) {
        float sp = ndh * ndh; sp = sp * sp; sp = sp * sp; sp = sp * sp; /* pow16 */
        spec = G.lspec * sp;
      }
    } else {
      ndl = 0.0f;
    }
    float lit = G.lamb + G.ldiff * ndl;
    out.r = gl_clamp01(G.cur_r * lit + spec);
    out.g = gl_clamp01(G.cur_g * lit + spec);
    out.b = gl_clamp01(G.cur_b * lit + spec);
  } else {
    out.r = G.cur_r; out.g = G.cur_g; out.b = G.cur_b;
  }
  return out;
}

static void emit_vertex(float x, float y, float z) {
  if (!G.in_begin || G.vcnt >= MAX_VTX) return;
  G.vbuf[G.vcnt++] = transform_vertex(x, y, z);
}

static void submit_line(Vtx a, Vtx b) {
  if (G.use_vk && VK.ready) {
    VkGlPush pc = cur_vk_push();
    VkGlVtx lv[2]; lv[0] = vtx_to_vk(a); lv[1] = vtx_to_vk(b);
    gl_vk_push_verts(lv, 2, cur_vk_line_pipe(), 32, &pc);
    return;
  }
  /* 6-plane homogeneous clip-space Liang-Barsky clip (matches Vulkan hardware frustum clipping) */
  float da[6] = { a.w + a.x, a.w - a.x, a.w + a.y, a.w - a.y, a.w + a.z, a.w - a.z };
  float db[6] = { b.w + b.x, b.w - b.x, b.w + b.y, b.w - b.y, b.w + b.z, b.w - b.z };
  float t0 = 0.0f, t1 = 1.0f;
  for (int p = 0; p < 6; p++) {
    if (da[p] < 0.0f && db[p] < 0.0f) return;
    if (da[p] < 0.0f) {
      float t = da[p] / (da[p] - db[p]);
      if (t > t0) t0 = t;
    } else if (db[p] < 0.0f) {
      float t = da[p] / (da[p] - db[p]);
      if (t < t1) t1 = t;
    }
    if (t0 > t1) return;
  }
  Vtx ca = (t0 > 0.0f) ? lerp_vtx(a, b, t0) : a;
  Vtx cb = (t1 < 1.0f) ? lerp_vtx(a, b, t1) : b;
  if (ca.w <= 1e-5f || cb.w <= 1e-5f) return;
  ca.x /= ca.w; ca.y /= ca.w; ca.z /= ca.w;
  cb.x /= cb.w; cb.y /= cb.w; cb.z /= cb.w;
  draw_line_ndc(ca, cb);
}

static void flush_primitive(void) {
  int n = G.vcnt;
  if (G.prim_mode == PRIM_TRIANGLES) {
    for (int i = 0; i + 2 < n; i += 3) submit_tri(G.vbuf[i], G.vbuf[i+1], G.vbuf[i+2]);
  } else if (G.prim_mode == PRIM_QUADS) {
    for (int i = 0; i + 3 < n; i += 4) {
      submit_tri(G.vbuf[i], G.vbuf[i+1], G.vbuf[i+2]);
      submit_tri(G.vbuf[i], G.vbuf[i+2], G.vbuf[i+3]);
    }
  } else if (G.prim_mode == PRIM_TRI_STRIP) {
    for (int i = 0; i + 2 < n; i++) {
      if (i & 1) submit_tri(G.vbuf[i+1], G.vbuf[i], G.vbuf[i+2]);
      else       submit_tri(G.vbuf[i], G.vbuf[i+1], G.vbuf[i+2]);
    }
  } else if (G.prim_mode == PRIM_TRI_FAN) {
    for (int i = 1; i + 1 < n; i++) submit_tri(G.vbuf[0], G.vbuf[i], G.vbuf[i+1]);
  } else if (G.prim_mode == PRIM_QUAD_STRIP) {
    for (int i = 0; i + 3 < n; i += 2) {
      submit_tri(G.vbuf[i], G.vbuf[i+1], G.vbuf[i+3]);
      submit_tri(G.vbuf[i], G.vbuf[i+3], G.vbuf[i+2]);
    }
  } else if (G.prim_mode == PRIM_LINES) {
    for (int i = 0; i + 1 < n; i += 2) submit_line(G.vbuf[i], G.vbuf[i+1]);
  } else if (G.prim_mode == PRIM_LINE_STRIP || G.prim_mode == PRIM_LINE_LOOP) {
    for (int i = 0; i + 1 < n; i++) submit_line(G.vbuf[i], G.vbuf[i+1]);
    if (G.prim_mode == PRIM_LINE_LOOP && n >= 2) submit_line(G.vbuf[n-1], G.vbuf[0]);
  } else if (G.prim_mode == PRIM_POINTS) {
    for (int i = 0; i < n; i++) {
      Vtx a = G.vbuf[i];
      if (G.use_vk && VK.ready) {
        VkGlPush pc = cur_vk_push();
        float dx = (2.0f / (float)G.fb_w) * a.w;
        float dy = (2.0f / (float)G.fb_h) * a.w;
        VkGlVtx p0 = vtx_to_vk(a), p1 = p0, p2 = p0, p3 = p0;
        p0.x -= dx * 0.5f; p0.y -= dy * 0.5f;
        p1.x += dx * 0.5f; p1.y -= dy * 0.5f;
        p2.x += dx * 0.5f; p2.y += dy * 0.5f;
        p3.x -= dx * 0.5f; p3.y += dy * 0.5f;
        VkGlVtx qv[6]; qv[0] = p0; qv[1] = p1; qv[2] = p2; qv[3] = p0; qv[4] = p2; qv[5] = p3;
        gl_vk_push_verts(qv, 6, cur_vk_tri_pipe(0), 32, &pc);
      } else if (gl_isfinite(a.x) && gl_isfinite(a.y) && gl_isfinite(a.z) && gl_isfinite(a.w) && a.w > 0.01f) {
        float nz = a.z / a.w;
        float fx = (a.x / a.w * 0.5f + 0.5f) * (float)G.fb_w;
        float fy = (0.5f - a.y / a.w * 0.5f) * (float)G.fb_h;
        if (nz >= -1.0f && nz <= 1.0f && fx >= 0.0f && fx < (float)G.fb_w && fy >= 0.0f && fy < (float)G.fb_h)
          put_frag((int)fx, (int)fy, nz, a.r, a.g, a.b, a.a, a.eye_z);
      }
    }
  }
  G.vcnt = 0;
  G.in_begin = 0;
}

/* ---- Built-in Classic GLUT Solids (Cube, Sphere, Torus, Utah Teapot!) ---- */
static void draw_cube(float sz) {
  float h = sz * 0.5f;
  static const float faces[6][4][3] = {
    {{-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1}}, /* +Z */
    {{ 1,-1,-1},{-1,-1,-1},{-1, 1,-1},{ 1, 1,-1}}, /* -Z */
    {{ 1,-1, 1},{ 1,-1,-1},{ 1, 1,-1},{ 1, 1, 1}}, /* +X */
    {{-1,-1,-1},{-1,-1, 1},{-1, 1, 1},{-1, 1,-1}}, /* -X */
    {{-1, 1, 1},{ 1, 1, 1},{ 1, 1,-1},{-1, 1,-1}}, /* +Y */
    {{-1,-1,-1},{ 1,-1,-1},{ 1,-1, 1},{-1,-1, 1}}  /* -Y */
  };
  static const float norms[6][3] = {
    {0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}
  };
  static const float uvs[4][2] = {{0,1},{1,1},{1,0},{0,0}};
  for (int f = 0; f < 6; f++) {
    G.in_begin = 1; G.prim_mode = PRIM_QUADS; G.vcnt = 0;
    G.cur_nx = norms[f][0]; G.cur_ny = norms[f][1]; G.cur_nz = norms[f][2];
    for (int k = 0; k < 4; k++) {
      G.cur_u = uvs[k][0]; G.cur_v = uvs[k][1];
      emit_vertex(faces[f][k][0] * h, faces[f][k][1] * h, faces[f][k][2] * h);
    }
    flush_primitive();
  }
}

static void draw_sphere(float rad, int slices, int stacks) {
  if (slices < 6) slices = 6;
  if (slices > 28) slices = 28;
  if (stacks < 4) stacks = 4;
  if (stacks > 18) stacks = 18;
  for (int i = 0; i < stacks; i++) {
    float v0 = (float)i / (float)stacks;
    float v1 = (float)(i + 1) / (float)stacks;
    float p0 = -GL_PI * 0.5f + GL_PI * v0;
    float p1 = -GL_PI * 0.5f + GL_PI * v1;
    float cp0 = gl_cos(p0), sp0 = gl_sin(p0);
    float cp1 = gl_cos(p1), sp1 = gl_sin(p1);
    for (int j = 0; j < slices; j++) {
      float u0 = (float)j / (float)slices;
      float u1 = (float)(j + 1) / (float)slices;
      float t0 = 2.0f * GL_PI * u0;
      float t1 = 2.0f * GL_PI * u1;
      float ct0 = gl_cos(t0), st0 = gl_sin(t0);
      float ct1 = gl_cos(t1), st1 = gl_sin(t1);
      G.in_begin = 1; G.prim_mode = PRIM_QUADS; G.vcnt = 0;
      /* CCW outward winding */
      G.cur_u = u1; G.cur_v = 1.0f - v0;
      G.cur_nx = cp0*ct1; G.cur_ny = sp0; G.cur_nz = cp0*st1; emit_vertex(rad*G.cur_nx, rad*G.cur_ny, rad*G.cur_nz);
      G.cur_u = u0; G.cur_v = 1.0f - v0;
      G.cur_nx = cp0*ct0; G.cur_ny = sp0; G.cur_nz = cp0*st0; emit_vertex(rad*G.cur_nx, rad*G.cur_ny, rad*G.cur_nz);
      G.cur_u = u0; G.cur_v = 1.0f - v1;
      G.cur_nx = cp1*ct0; G.cur_ny = sp1; G.cur_nz = cp1*st0; emit_vertex(rad*G.cur_nx, rad*G.cur_ny, rad*G.cur_nz);
      G.cur_u = u1; G.cur_v = 1.0f - v1;
      G.cur_nx = cp1*ct1; G.cur_ny = sp1; G.cur_nz = cp1*st1; emit_vertex(rad*G.cur_nx, rad*G.cur_ny, rad*G.cur_nz);
      flush_primitive();
    }
  }
}

static void draw_torus(float ir, float orad, int sides, int rings) {
  if (sides < 6) sides = 6;
  if (sides > 20) sides = 20;
  if (rings < 8) rings = 8;
  if (rings > 28) rings = 28;
  for (int i = 0; i < rings; i++) {
    float u0 = (float)i / (float)rings;
    float u1 = (float)(i + 1) / (float)rings;
    float a0 = 2.0f * GL_PI * u0;
    float a1 = 2.0f * GL_PI * u1;
    float ca0 = gl_cos(a0), sa0 = gl_sin(a0);
    float ca1 = gl_cos(a1), sa1 = gl_sin(a1);
    for (int j = 0; j < sides; j++) {
      float v0 = (float)j / (float)sides;
      float v1 = (float)(j + 1) / (float)sides;
      float b0 = 2.0f * GL_PI * v0;
      float b1 = 2.0f * GL_PI * v1;
      float cb0 = gl_cos(b0), sb0 = gl_sin(b0);
      float cb1 = gl_cos(b1), sb1 = gl_sin(b1);
      float r0 = orad + ir * cb0, r1 = orad + ir * cb1;
      G.in_begin = 1; G.prim_mode = PRIM_QUADS; G.vcnt = 0;
      /* CCW outward winding */
      G.cur_u = u1; G.cur_v = v0;
      G.cur_nx = cb0*ca1; G.cur_ny = sb0; G.cur_nz = cb0*sa1; emit_vertex(r0*ca1, ir*sb0, r0*sa1);
      G.cur_u = u0; G.cur_v = v0;
      G.cur_nx = cb0*ca0; G.cur_ny = sb0; G.cur_nz = cb0*sa0; emit_vertex(r0*ca0, ir*sb0, r0*sa0);
      G.cur_u = u0; G.cur_v = v1;
      G.cur_nx = cb1*ca0; G.cur_ny = sb1; G.cur_nz = cb1*sa0; emit_vertex(r1*ca0, ir*sb1, r1*sa0);
      G.cur_u = u1; G.cur_v = v1;
      G.cur_nx = cb1*ca1; G.cur_ny = sb1; G.cur_nz = cb1*sa1; emit_vertex(r1*ca1, ir*sb1, r1*sa1);
      flush_primitive();
    }
  }
}

/* Iconic Silicon Graphics / Martin Newell Utah Teapot (lathed body + lid + smooth spout + handle!) */
static void draw_tube(const float pts[][3], const float rads[], int npts, int segs, float sc) {
  float nnx[16], nny[16];
  if (npts > 16) npts = 16;
  for (int i = 0; i < npts; i++) {
    int p = i > 0 ? i - 1 : 0;
    int q = i + 1 < npts ? i + 1 : npts - 1;
    float tx = pts[q][0] - pts[p][0];
    float ty = pts[q][1] - pts[p][1];
    float tl = gl_sqrt(tx*tx + ty*ty);
    if (tl < 1e-5f) tl = 1.0f;
    nnx[i] = -ty / tl;
    nny[i] =  tx / tl;
  }
  for (int i = 0; i + 1 < npts; i++) {
    float p0x = pts[i][0]*sc,   p0y = pts[i][1]*sc,   p0z = pts[i][2]*sc;
    float p1x = pts[i+1][0]*sc, p1y = pts[i+1][1]*sc, p1z = pts[i+1][2]*sc;
    float r0 = rads[i] * sc, r1 = rads[i+1] * sc;
    float nx0 = nnx[i], ny0 = nny[i];
    float nx1 = nnx[i+1], ny1 = nny[i+1];
    for (int s = 0; s < segs; s++) {
      float a0 = 2.0f * GL_PI * (float)s / (float)segs;
      float a1 = 2.0f * GL_PI * (float)(s + 1) / (float)segs;
      float c0 = gl_cos(a0), s0 = gl_sin(a0), c1 = gl_cos(a1), s1 = gl_sin(a1);
      G.in_begin = 1; G.prim_mode = PRIM_QUADS; G.vcnt = 0;
      G.cur_nx = nx0*c0; G.cur_ny = ny0*c0; G.cur_nz = s0;
      emit_vertex(p0x + nx0*c0*r0, p0y + ny0*c0*r0, p0z + s0*r0);
      G.cur_nx = nx0*c1; G.cur_ny = ny0*c1; G.cur_nz = s1;
      emit_vertex(p0x + nx0*c1*r0, p0y + ny0*c1*r0, p0z + s1*r0);
      G.cur_nx = nx1*c1; G.cur_ny = ny1*c1; G.cur_nz = s1;
      emit_vertex(p1x + nx1*c1*r1, p1y + ny1*c1*r1, p1z + s1*r1);
      G.cur_nx = nx1*c0; G.cur_ny = ny1*c0; G.cur_nz = s0;
      emit_vertex(p1x + nx1*c0*r1, p1y + ny1*c0*r1, p1z + s0*r1);
      flush_primitive();
    }
  }
}

static void draw_teapot(float sc) {
  /* 1. Classic Newell Teapot Body + Rim + Domed Lid + Knob profile (r, y) */
  static const float prof[][2] = {
    {0.00f, -0.52f}, {0.48f, -0.52f}, {0.68f, -0.40f}, {0.82f, -0.18f},
    {0.84f,  0.04f}, {0.74f,  0.26f}, {0.58f,  0.42f}, {0.62f,  0.47f},
    {0.52f,  0.49f}, {0.40f,  0.57f}, {0.18f,  0.63f}, {0.06f,  0.66f},
    {0.15f,  0.73f}, {0.13f,  0.80f}, {0.00f,  0.83f}
  };
  const int np = 15, segs = 24;
  float pnr[15], pny[15];
  for (int i = 0; i < np; i++) {
    int prev = i > 0 ? i - 1 : 0;
    int next = i + 1 < np ? i + 1 : np - 1;
    float dr = prof[next][0] - prof[prev][0];
    float dy = prof[next][1] - prof[prev][1];
    float nl = gl_sqrt(dr*dr + dy*dy);
    if (nl < 1e-5f) nl = 1.0f;
    pnr[i] = dy / nl;
    pny[i] = -dr / nl;
  }
  pnr[0] = 0.0f; pny[0] = -1.0f;
  pnr[np - 1] = 0.0f; pny[np - 1] = 1.0f;

  for (int i = 0; i + 1 < np; i++) {
    float r0 = prof[i][0]*sc, y0 = prof[i][1]*sc;
    float r1 = prof[i+1][0]*sc, y1 = prof[i+1][1]*sc;
    float v0 = (float)i / (float)(np - 1);
    float v1 = (float)(i + 1) / (float)(np - 1);
    for (int s = 0; s < segs; s++) {
      float u0 = (float)s / (float)segs;
      float u1 = (float)(s + 1) / (float)segs;
      float a0 = 2.0f * GL_PI * u0;
      float a1 = 2.0f * GL_PI * u1;
      float c0 = gl_cos(a0), s0 = gl_sin(a0), c1 = gl_cos(a1), s1 = gl_sin(a1);
      G.in_begin = 1; G.prim_mode = PRIM_QUADS; G.vcnt = 0;
      /* CCW outward winding with smooth vertex normals */
      G.cur_u = u1; G.cur_v = v0;
      G.cur_nx = pnr[i]*c1;   G.cur_ny = pny[i];   G.cur_nz = pnr[i]*s1;   emit_vertex(r0*c1, y0, r0*s1);
      G.cur_u = u0; G.cur_v = v0;
      G.cur_nx = pnr[i]*c0;   G.cur_ny = pny[i];   G.cur_nz = pnr[i]*s0;   emit_vertex(r0*c0, y0, r0*s0);
      G.cur_u = u0; G.cur_v = v1;
      G.cur_nx = pnr[i+1]*c0; G.cur_ny = pny[i+1]; G.cur_nz = pnr[i+1]*s0; emit_vertex(r1*c0, y1, r1*s0);
      G.cur_u = u1; G.cur_v = v1;
      G.cur_nx = pnr[i+1]*c1; G.cur_ny = pny[i+1]; G.cur_nz = pnr[i+1]*s1; emit_vertex(r1*c1, y1, r1*s1);
      flush_primitive();
    }
  }
  /* 2. Graceful S-curved Spout (+X side) */
  static const float spout_pts[8][3] = {
    {0.66f, -0.24f, 0.0f}, {0.86f, -0.20f, 0.0f}, {1.02f, -0.08f, 0.0f},
    {1.12f,  0.08f, 0.0f}, {1.19f,  0.24f, 0.0f}, {1.26f,  0.36f, 0.0f},
    {1.34f,  0.42f, 0.0f}, {1.41f,  0.44f, 0.0f}
  };
  static const float spout_rad[8] = { 0.19f, 0.16f, 0.13f, 0.105f, 0.088f, 0.074f, 0.064f, 0.056f };
  draw_tube(spout_pts, spout_rad, 8, 12, sc);

  /* 3. Graceful Continuous Curved Handle (-X side) */
  static const float handle_pts[11][3] = {
    {-0.56f,  0.34f, 0.0f}, {-0.78f,  0.39f, 0.0f}, {-0.98f,  0.36f, 0.0f},
    {-1.12f,  0.24f, 0.0f}, {-1.19f,  0.08f, 0.0f}, {-1.17f, -0.09f, 0.0f},
    {-1.08f, -0.22f, 0.0f}, {-0.94f, -0.30f, 0.0f}, {-0.78f, -0.31f, 0.0f},
    {-0.64f, -0.28f, 0.0f}, {-0.54f, -0.24f, 0.0f}
  };
  static const float handle_rad[11] = {
    0.082f, 0.076f, 0.074f, 0.074f, 0.074f, 0.074f, 0.074f, 0.074f, 0.074f, 0.076f, 0.082f
  };
  draw_tube(handle_pts, handle_rad, 11, 10, sc);
}

/* ---- Procedural Built-in Textures (Checkerboard, Marble, Sprite) ---- */
static void make_checker_tex(int id, int sz, int r1, int g1, int b1, int r2, int g2, int b2) {
  if (id < 0 || id >= MAX_TEX) return;
  if (sz < 8) sz = 8;
  if (sz > 128) sz = 128;
  free(G.tex[id].rgba);
  G.tex[id].w = sz; G.tex[id].h = sz;
  G.tex[id].rgba = (u8 *)malloc((size_t)sz * (size_t)sz * 4u);
  if (!G.tex[id].rgba) return;
  int step = sz / 8; if (step < 1) step = 1;
  for (int y = 0; y < sz; y++) {
    for (int x = 0; x < sz; x++) {
      int k = ((x / step) ^ (y / step)) & 1;
      u8 *p = &G.tex[id].rgba[(y * sz + x) * 4];
      p[0] = (u8)(k ? r1 : r2); p[1] = (u8)(k ? g1 : g2); p[2] = (u8)(k ? b1 : b2); p[3] = 255;
    }
  }
  if (VK.ready) gl_vk_upload_tex(id, sz, sz, G.tex[id].rgba);
}

static void make_raw_tex(int id, int w, int h, const char *hex) {
  if (id < 0 || id >= MAX_TEX || w < 1 || h < 1 || w > 128 || h > 128) return;
  free(G.tex[id].rgba);
  G.tex[id].w = w; G.tex[id].h = h;
  G.tex[id].rgba = (u8 *)calloc((size_t)w * (size_t)h * 4u, 1u);
  if (!G.tex[id].rgba) return;
  size_t need = (size_t)w * (size_t)h * 4u;
  size_t hlen = strlen(hex);
  for (size_t i = 0; i < need && i * 2 + 1 < hlen; i++) {
    int hi = hex[i*2], lo = hex[i*2+1];
    hi = (hi >= '0' && hi <= '9') ? (hi - '0') : ((hi >= 'a' && hi <= 'f') ? (hi - 'a' + 10) : ((hi >= 'A' && hi <= 'F') ? (hi - 'A' + 10) : 0));
    lo = (lo >= '0' && lo <= '9') ? (lo - '0') : ((lo >= 'a' && lo <= 'f') ? (lo - 'a' + 10) : ((lo >= 'A' && lo <= 'F') ? (lo - 'A' + 10) : 0));
    G.tex[id].rgba[i] = (u8)((hi << 4) | lo);
  }
  if (VK.ready) gl_vk_upload_tex(id, w, h, G.tex[id].rgba);
}

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "--probe-gpu") == 0) {
    const char *pref = (argc >= 3) ? argv[2] : getenv("SHIMU_GL_GPU");
    if (gl_vk_init(64, 64, pref)) {
      printf("GPU_PROBE vk 1 %s\n", VK.dev_name);
      gl_vk_shutdown();
    } else {
      printf("GPU_PROBE sw 0 C99 Software\n");
    }
    return 0;
  }
  if (argc < 4) {
    fprintf(stderr, "Usage: gl_sw <w> <h> <fb_out.bin> [--rgb24] [--gpu auto|sw|vk|<substr>]\n");
    return 1;
  }
  int w = atoi(argv[1]), h = atoi(argv[2]);
  const char *fb_path = argv[3];
  int out_rgb24 = 0;
  const char *gpu_mode = "auto";
  for (int ai = 4; ai < argc; ai++) {
    if (strcmp(argv[ai], "--rgb24") == 0) out_rgb24 = 1;
    else if (strcmp(argv[ai], "--gpu") == 0 && ai + 1 < argc) gpu_mode = argv[++ai];
  }
  if (w < 16 || w > 1280 || h < 16 || h > 960) {
    fprintf(stderr, "gl_sw: invalid dimensions %dx%d\n", w, h);
    return 1;
  }

  memset(&G, 0, sizeof(G));
  G.fb_w = w; G.fb_h = h;
  G.out_rgb24 = out_rgb24;
  G.col_rgb = (u8 *)calloc((size_t)w * (size_t)h * 3u, 1u);
  G.zbuf    = (float *)malloc((size_t)w * (size_t)h * sizeof(float));
  G.out_idx = (u8 *)malloc((size_t)w * (size_t)h + 768u);
  if (!G.col_rgb || !G.zbuf || !G.out_idx) {
    fprintf(stderr, "gl_sw: out of memory allocating framebuffers\n");
    free(G.col_rgb); free(G.zbuf); free(G.out_idx);
    return 1;
  }
  for (int i = 0; i < w * h; i++) G.zbuf[i] = 1e9f;
  init_rgb_palette();

  if (strcmp(gpu_mode, "sw") != 0) {
    const char *pref = (strcmp(gpu_mode, "auto") == 0 || strcmp(gpu_mode, "vk") == 0)
                       ? getenv("SHIMU_GL_GPU") : gpu_mode;
    if (gl_vk_init(w, h, pref)) {
      G.vk_avail = 1;
      G.use_vk = 1;
    }
  }

  G.mv[0] = mat_id(); G.pr[0] = mat_id();
  G.cur_r = G.cur_g = G.cur_b = G.cur_a = 1.0f;
  G.cur_nz = 1.0f;
  G.ldir[0] = 0.577f; G.ldir[1] = 0.577f; G.ldir[2] = 0.577f;
  G.lamb = 0.22f; G.ldiff = 0.78f; G.lspec = 0.45f;
  G.fog_start = 4.0f; G.fog_end = 14.0f;
  G.bound_tex = -1;

  /* Dynamic line reader (up to 512 KiB) so full 128x128 TRAW hex textures never truncate! */
  size_t line_cap = 16384u;
  char *line = (char *)malloc(line_cap);
  if (!line) {
    gl_vk_shutdown();
    free(G.col_rgb); free(G.zbuf); free(G.out_idx);
    return 1;
  }
  for (;;) {
    size_t llen = 0;
    int eof = 0;
    int overflow = 0;
    for (;;) {
      int ch = fgetc(stdin);
      if (ch == EOF) { eof = 1; break; }
      if (overflow) {
        if (ch == '\n') break;
        continue;
      }
      if (llen + 2u >= line_cap) {
        if (line_cap < 524288u) {
          size_t ncap = line_cap * 2u;
          char *nl = (char *)realloc(line, ncap);
          if (!nl) { overflow = 1; if (ch == '\n') break; continue; }
          line = nl; line_cap = ncap;
        } else {
          overflow = 1;
          if (ch == '\n') break;
          continue; /* drain oversized line and skip truncated command */
        }
      }
      line[llen++] = (char)ch;
      if (ch == '\n') break;
    }
    if (eof && llen == 0u) break;
    if (overflow) continue;
    line[llen] = '\0';
    char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0' || *p == '\n' || *p == '\r' || *p == '#') continue;

    if (p[0] == 'Q') break;
    else if (strncmp(p, "INFO", 4) == 0) {
      printf("INFO %d %d %s\n", G.vk_avail, (G.use_vk && VK.ready) ? 1 : 0, (G.vk_avail && VK.ready) ? VK.dev_name : "C99 Software");
      fflush(stdout);
    } else if (strncmp(p, "MODE ", 5) == 0) {
      int want_vk = atoi(p + 5);
      int new_vk = (want_vk && G.vk_avail && VK.ready) ? 1 : 0;
      if (new_vk != G.use_vk) {
        VK.vtx_cnt = 0;
        VK.batch_cnt = 0;
        G.use_vk = new_vk;
      }
    } else if (strncmp(p, "SWAP", 4) == 0) {
      int ok = 1;
      if (G.use_vk && VK.ready) {
        if (!gl_vk_finish_frame(G.col_rgb)) { G.use_vk = 0; ok = 0; }
      }
      if (ok) {
        ok = G.out_rgb24 ? write_rgb24_frame(fb_path) : write_indexed_frame(fb_path);
      }
      printf(ok ? "OK %d\n" : "ERR %d\n", (G.use_vk && VK.ready) ? 1 : 0);
      fflush(stdout);
    } else if (strncmp(p, "CLRC ", 5) == 0) {
      sscanf(p + 5, "%f %f %f", &G.clear_r, &G.clear_g, &G.clear_b);
    } else if (strncmp(p, "CLR ", 4) == 0) {
      int mask = atoi(p + 4);
      if (G.use_vk && VK.ready) {
        gl_vk_clear(mask, G.clear_r, G.clear_g, G.clear_b);
      } else {
        if (mask & 1) {
          u8 cr = (u8)(gl_clamp01(G.clear_r) * 255.0f);
          u8 cg = (u8)(gl_clamp01(G.clear_g) * 255.0f);
          u8 cb = (u8)(gl_clamp01(G.clear_b) * 255.0f);
          for (int i = 0; i < w * h; i++) {
            G.col_rgb[i*3] = cr; G.col_rgb[i*3+1] = cg; G.col_rgb[i*3+2] = cb;
          }
        }
        if (mask & 2) {
          for (int i = 0; i < w * h; i++) G.zbuf[i] = 1e9f;
        }
      }
    } else if (strncmp(p, "MMODE ", 6) == 0) { G.mat_mode = atoi(p + 6) ? 1 : 0; }
    else if (strncmp(p, "ID", 2) == 0) { *cur_mat() = mat_id(); }
    else if (strncmp(p, "PUSH", 4) == 0) {
      if (G.mat_mode == 0 && G.mv_top + 1 < MV_DEPTH) { G.mv[G.mv_top + 1] = G.mv[G.mv_top]; G.mv_top++; }
      else if (G.mat_mode == 1 && G.pr_top + 1 < PR_DEPTH) { G.pr[G.pr_top + 1] = G.pr[G.pr_top]; G.pr_top++; }
    } else if (strncmp(p, "POP", 3) == 0) {
      if (G.mat_mode == 0 && G.mv_top > 0) G.mv_top--;
      else if (G.mat_mode == 1 && G.pr_top > 0) G.pr_top--;
    } else if (strncmp(p, "TR ", 3) == 0) {
      float x, y, z; if (sscanf(p + 3, "%f %f %f", &x, &y, &z) == 3) gl_translatef(x, y, z);
    } else if (strncmp(p, "SC ", 3) == 0) {
      float x, y, z; if (sscanf(p + 3, "%f %f %f", &x, &y, &z) == 3) gl_scalef(x, y, z);
    } else if (strncmp(p, "ROT ", 4) == 0) {
      float d, x, y, z; if (sscanf(p + 4, "%f %f %f %f", &d, &x, &y, &z) == 4) gl_rotatef(d, x, y, z);
    } else if (strncmp(p, "ORTHO ", 6) == 0) {
      float l, r, b, t, n, f; if (sscanf(p + 6, "%f %f %f %f %f %f", &l, &r, &b, &t, &n, &f) == 6) gl_ortho(l, r, b, t, n, f);
    } else if (strncmp(p, "PERSP ", 6) == 0) {
      float fv, as, zn, zf; if (sscanf(p + 6, "%f %f %f %f", &fv, &as, &zn, &zf) == 4) glu_perspective(fv, as, zn, zf);
    } else if (strncmp(p, "LOOK ", 5) == 0) {
      float ex, ey, ez, cx, cy, cz, ux, uy, uz;
      if (sscanf(p + 5, "%f %f %f %f %f %f %f %f %f", &ex, &ey, &ez, &cx, &cy, &cz, &ux, &uy, &uz) == 9)
        glu_lookat(ex, ey, ez, cx, cy, cz, ux, uy, uz);
    } else if (strncmp(p, "EN ", 3) == 0) {
      int cap = 0, on = 0; sscanf(p + 3, "%d %d", &cap, &on);
      if (cap == 1) G.en_depth = on;
      else if (cap == 2) G.en_cull = on;
      else if (cap == 3) G.en_light = on;
      else if (cap == 4) G.en_tex = on;
      else if (cap == 5) G.en_fog = on;
      else if (cap == 6) G.en_blend = on;
      else if (cap == 7) G.wireframe = on;
    } else if (strncmp(p, "LIGHT ", 6) == 0) {
      float lx, ly, lz, am, df, sp;
      if (sscanf(p + 6, "%f %f %f %f %f %f", &lx, &ly, &lz, &am, &df, &sp) == 6) {
        float ll = gl_sqrt(lx*lx + ly*ly + lz*lz); if (ll < 1e-6f) ll = 1.0f;
        G.ldir[0] = lx/ll; G.ldir[1] = ly/ll; G.ldir[2] = lz/ll;
        G.lamb = am; G.ldiff = df; G.lspec = sp;
      }
    } else if (strncmp(p, "FOG ", 4) == 0) {
      sscanf(p + 4, "%f %f %f %f %f", &G.fog_r, &G.fog_g, &G.fog_b, &G.fog_start, &G.fog_end);
    } else if (strncmp(p, "BIND ", 5) == 0) { G.bound_tex = atoi(p + 5); }
    else if (strncmp(p, "TCHK ", 5) == 0) {
      int id, sz, r1, g1, b1, r2, g2, b2;
      if (sscanf(p + 5, "%d %d %d %d %d %d %d %d", &id, &sz, &r1, &g1, &b1, &r2, &g2, &b2) == 8)
        make_checker_tex(id, sz, r1, g1, b1, r2, g2, b2);
    } else if (strncmp(p, "TRAW ", 5) == 0) {
      int id, tw, th, nch = 0;
      if (sscanf(p + 5, "%d %d %d %n", &id, &tw, &th, &nch) == 3 && nch > 0)
        make_raw_tex(id, tw, th, p + 5 + nch);
    } else if (strncmp(p, "BEG ", 4) == 0) { G.in_begin = 1; G.prim_mode = atoi(p + 4); G.vcnt = 0; }
    else if (strncmp(p, "END", 3) == 0) { flush_primitive(); }
    else if (p[0] == 'C' && p[1] == ' ') {
      float a = 1.0f;
      if (sscanf(p + 2, "%f %f %f %f", &G.cur_r, &G.cur_g, &G.cur_b, &a) >= 3) G.cur_a = a;
    } else if (p[0] == 'N' && p[1] == ' ') {
      sscanf(p + 2, "%f %f %f", &G.cur_nx, &G.cur_ny, &G.cur_nz);
    } else if (p[0] == 'T' && p[1] == ' ') {
      sscanf(p + 2, "%f %f", &G.cur_u, &G.cur_v);
    } else if (p[0] == 'V' && p[1] == ' ') {
      float x = 0.0f, y = 0.0f, z = 0.0f;
      sscanf(p + 2, "%f %f %f", &x, &y, &z);
      emit_vertex(x, y, z);
    } else if (strncmp(p, "CUBE ", 5) == 0) {
      float sz = 1.0f; sscanf(p + 5, "%f", &sz); draw_cube(sz);
    } else if (strncmp(p, "SPHERE ", 7) == 0) {
      float rad = 1.0f; int sl = 16, st = 10; sscanf(p + 7, "%f %d %d", &rad, &sl, &st); draw_sphere(rad, sl, st);
    } else if (strncmp(p, "TORUS ", 6) == 0) {
      float ir = 0.2f, orad = 0.8f; int sd = 10, rg = 18; sscanf(p + 6, "%f %f %d %d", &ir, &orad, &sd, &rg); draw_torus(ir, orad, sd, rg);
    } else if (strncmp(p, "TEAPOT ", 7) == 0) {
      float sc = 1.0f; sscanf(p + 7, "%f", &sc); draw_teapot(sc);
    }
  }

  free(line);
  gl_vk_shutdown();
  for (int i = 0; i < MAX_TEX; i++) free(G.tex[i].rgba);
  free(G.col_rgb); free(G.zbuf); free(G.out_idx);
  return 0;
}
