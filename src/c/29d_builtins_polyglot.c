/* @doc-c-module C99 Bundled Assets, c/run, SHA-512 & Ed25519 | Virtual bundle asset reader, cached native C99 snippet runner (c/run), FIPS 180-4 SHA-512, and RFC 8032 Ed25519 signature verification. */
/* ---- Axis 6B Polyglot Superpowers: Bundled Assets, c/run, SHA-512 & RFC 8032 Ed25519 ---- */

/* ---- Pure C99 FIPS 180-4 SHA-512 ---- */
static const u64 SHA512_K[80] = {
  UINT64_C(0x428a2f98d728ae22), UINT64_C(0x7137449123ef65cd), UINT64_C(0xb5c0fbcfec4d3b2f), UINT64_C(0xe9b5dba58189dbbc),
  UINT64_C(0x3956c25bf348b538), UINT64_C(0x59f111f1b605d019), UINT64_C(0x923f82a4af194f9b), UINT64_C(0xab1c5ed5da6d8118),
  UINT64_C(0xd807aa98a3030242), UINT64_C(0x12835b0145706fbe), UINT64_C(0x243185be4ee4b28c), UINT64_C(0x550c7dc3d5ffb4e2),
  UINT64_C(0x72be5d74f27b896f), UINT64_C(0x80deb1fe3b1696b1), UINT64_C(0x9bdc06a725c71235), UINT64_C(0xc19bf174cf692694),
  UINT64_C(0xe49b69c19ef14ad2), UINT64_C(0xefbe4786384f25e3), UINT64_C(0x0fc19dc68b8cd5b5), UINT64_C(0x240ca1cc77ac9c65),
  UINT64_C(0x2de92c6f592b0275), UINT64_C(0x4a7484aa6ea6e483), UINT64_C(0x5cb0a9dcbd41fbd4), UINT64_C(0x76f988da831153b5),
  UINT64_C(0x983e5152ee66dfab), UINT64_C(0xa831c66d2db43210), UINT64_C(0xb00327c898fb213f), UINT64_C(0xbf597fc7beef0ee4),
  UINT64_C(0xc6e00bf33da88fc2), UINT64_C(0xd5a79147930aa725), UINT64_C(0x06ca6351e003826f), UINT64_C(0x142929670a0e6e70),
  UINT64_C(0x27b70a8546d22ffc), UINT64_C(0x2e1b21385c26c926), UINT64_C(0x4d2c6dfc5ac42aed), UINT64_C(0x53380d139d95b3df),
  UINT64_C(0x650a73548baf63de), UINT64_C(0x766a0abb3c77b2a8), UINT64_C(0x81c2c92e47edaee6), UINT64_C(0x92722c851482353b),
  UINT64_C(0xa2bfe8a14cf10364), UINT64_C(0xa81a664bbc423001), UINT64_C(0xc24b8b70d0f89791), UINT64_C(0xc76c51a30654be30),
  UINT64_C(0xd192e819d6ef5218), UINT64_C(0xd69906245565a910), UINT64_C(0xf40e35855771202a), UINT64_C(0x106aa07032bbd1b8),
  UINT64_C(0x19a4c116b8d2d0c8), UINT64_C(0x1e376c085141ab53), UINT64_C(0x2748774cdf8eeb99), UINT64_C(0x34b0bcb5e19b48a8),
  UINT64_C(0x391c0cb3c5c95a63), UINT64_C(0x4ed8aa4ae3418acb), UINT64_C(0x5b9cca4f7763e373), UINT64_C(0x682e6ff3d6b2b8a3),
  UINT64_C(0x748f82ee5defb2fc), UINT64_C(0x78a5636f43172f60), UINT64_C(0x84c87814a1f0ab72), UINT64_C(0x8cc702081a6439ec),
  UINT64_C(0x90befffa23631e28), UINT64_C(0xa4506cebde82bde9), UINT64_C(0xbef9a3f7b2c67915), UINT64_C(0xc67178f2e372532b),
  UINT64_C(0xca273eceea26619c), UINT64_C(0xd186b8c721c0c207), UINT64_C(0xeada7dd6cde0eb1e), UINT64_C(0xf57d4f7fee6ed178),
  UINT64_C(0x06f067aa72176fba), UINT64_C(0x0a637dc5a2c898a6), UINT64_C(0x113f9804bef90dae), UINT64_C(0x1b710b35131c471b),
  UINT64_C(0x28db77f523047d84), UINT64_C(0x32caab7b40c72493), UINT64_C(0x3c9ebe0a15c9bebc), UINT64_C(0x431d67c49c100d4c),
  UINT64_C(0x4cc5d4becb3e42b6), UINT64_C(0x597f299cfc657e2a), UINT64_C(0x5fcb6fab3ad6faec), UINT64_C(0x6c44198c4a475817)
};

static u64 rotr64_c(u64 x, unsigned n) { return (x >> n) | (x << (64U - n)); }

static void sha512_block_c(u64 st[8], const u8 blk[128]) {
  u64 w[80];
  for (int i = 0; i < 16; i++) {
    w[i] = ((u64)blk[i * 8] << 56) | ((u64)blk[i * 8 + 1] << 48) |
           ((u64)blk[i * 8 + 2] << 40) | ((u64)blk[i * 8 + 3] << 32) |
           ((u64)blk[i * 8 + 4] << 24) | ((u64)blk[i * 8 + 5] << 16) |
           ((u64)blk[i * 8 + 6] << 8) | (u64)blk[i * 8 + 7];
  }
  for (int i = 16; i < 80; i++) {
    u64 s0 = rotr64_c(w[i - 15], 1) ^ rotr64_c(w[i - 15], 8) ^ (w[i - 15] >> 7);
    u64 s1 = rotr64_c(w[i - 2], 19) ^ rotr64_c(w[i - 2], 61) ^ (w[i - 2] >> 6);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  u64 a = st[0], b = st[1], c = st[2], d = st[3];
  u64 e = st[4], f = st[5], g = st[6], h = st[7];
  for (int i = 0; i < 80; i++) {
    u64 S1 = rotr64_c(e, 14) ^ rotr64_c(e, 18) ^ rotr64_c(e, 41);
    u64 ch = (e & f) ^ ((~e) & g);
    u64 t1 = h + S1 + ch + SHA512_K[i] + w[i];
    u64 S0 = rotr64_c(a, 28) ^ rotr64_c(a, 34) ^ rotr64_c(a, 39);
    u64 maj = (a & b) ^ (a & c) ^ (b & c);
    u64 t2 = S0 + maj;
    h = g; g = f; f = e; e = d + t1;
    d = c; c = b; b = a; a = t1 + t2;
  }
  st[0] += a; st[1] += b; st[2] += c; st[3] += d;
  st[4] += e; st[5] += f; st[6] += g; st[7] += h;
}

static void sha512_raw_c(const u8 *data, uz len, u8 out[64]) {
  u64 st[8] = {
    UINT64_C(0x6a09e667f3bcc908), UINT64_C(0xbb67ae8584caa73b),
    UINT64_C(0x3c6ef372fe94f82b), UINT64_C(0xa54ff53a5f1d36f1),
    UINT64_C(0x510e527fade682d1), UINT64_C(0x9b05688c2b3e6c1f),
    UINT64_C(0x1f83d9abfb41bd6b), UINT64_C(0x5be0cd19137e2179)
  };
  uz pos = 0;
  while (pos + 128 <= len) { sha512_block_c(st, data + pos); pos += 128; }
  u8 blk[128]; memset(blk, 0, sizeof(blk));
  uz rem = len - pos;
  if (rem) memcpy(blk, data + pos, rem);
  blk[rem] = 0x80;
  if (rem >= 112) { sha512_block_c(st, blk); memset(blk, 0, sizeof(blk)); }
  u64 bit_lo = (u64)len << 3;
  u64 bit_hi = (u64)len >> 61;
  for (int i = 0; i < 8; i++) blk[112 + i] = (u8)((bit_hi >> (56 - i * 8)) & 0xffU);
  for (int i = 0; i < 8; i++) blk[120 + i] = (u8)((bit_lo >> (56 - i * 8)) & 0xffU);
  sha512_block_c(st, blk);
  for (int i = 0; i < 8; i++) {
    for (int j = 0; j < 8; j++) out[i * 8 + j] = (u8)((st[i] >> (56 - j * 8)) & 0xffU);
  }
}

/* ---- Pure C99 RFC 8032 Ed25519 Signature Verification ---- */
typedef i64 fe16[16];

static const fe16 ED_D  = {0x78a3,0x1359,0x4dca,0x75eb,0xd8ab,0x4141,0x0a4d,0x0070,0xe898,0x7779,0x4079,0x8cc7,0xfe73,0x2b6f,0x6cee,0x5203};
static const fe16 ED_D2 = {0xf159,0x26b2,0x9b94,0xebd6,0xb156,0x8283,0x149a,0x00e0,0xd130,0xeef3,0x80f2,0x198e,0xfce7,0x56df,0xd9dc,0x2406};
static const fe16 ED_I  = {0xa0b0,0x4a0e,0x1b27,0xc4ee,0xe478,0xad2f,0x1806,0x2f43,0xd7a7,0x3dfb,0x0099,0x2b4d,0xdf0b,0x4fc1,0x2480,0x2b83};
static const fe16 ED_BX = {0xd51a,0x8f25,0x2d60,0xc956,0xa7b2,0x9525,0xc760,0x692c,0xdc5c,0xfdd6,0xe231,0xc0a4,0x53fe,0xcd6e,0x36d3,0x2169};
static const fe16 ED_BY = {0x6658,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666,0x6666};
static const u8 ED_L[32] = {
  0xed,0xd3,0xf5,0x5c,0x1a,0x63,0x12,0x58,0xd6,0x9c,0xf7,0xa2,0xde,0xf9,0xde,0x14,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0x10
};

static void fe_zero(fe16 o) { for (int i = 0; i < 16; i++) o[i] = 0; }
static void fe_one(fe16 o) { fe_zero(o); o[0] = 1; }
static void fe_copy(fe16 o, const fe16 a) { for (int i = 0; i < 16; i++) o[i] = a[i]; }
static void fe_add(fe16 o, const fe16 a, const fe16 b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
static void fe_sub(fe16 o, const fe16 a, const fe16 b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }

static void fe_car(fe16 o) {
  for (int i = 0; i < 16; i++) {
    i64 c = (o[i] >= 0) ? (o[i] / 65536LL) : -(((-o[i]) + 65535LL) / 65536LL);
    o[i] -= c * 65536LL;
    if (i < 15) o[i + 1] += c;
    else o[0] += 38LL * c;
  }
}

static void fe_mul(fe16 o, const fe16 a, const fe16 b) {
  i64 t[31];
  for (int i = 0; i < 31; i++) t[i] = 0;
  for (int i = 0; i < 16; i++)
    for (int j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
  for (int i = 0; i < 15; i++) t[i] += 38LL * t[i + 16];
  for (int i = 0; i < 16; i++) o[i] = t[i];
  fe_car(o); fe_car(o);
}

static void fe_sq(fe16 o, const fe16 a) { fe_mul(o, a, a); }

static void fe_pack(u8 out[32], const fe16 n) {
  fe16 t, m;
  fe_copy(t, n);
  fe_car(t); fe_car(t); fe_car(t);
  for (int j = 0; j < 2; j++) {
    m[0] = t[0] - 0xffed;
    for (int i = 1; i < 15; i++) {
      i64 brw = (m[i - 1] < 0) ? 1 : 0;
      m[i - 1] &= 0xffff;
      m[i] = t[i] - 0xffff - brw;
    }
    i64 brw14 = (m[14] < 0) ? 1 : 0;
    m[14] &= 0xffff;
    m[15] = t[15] - 0x7fff - brw14;
    if (m[15] >= 0) fe_copy(t, m);
  }
  for (int i = 0; i < 16; i++) {
    out[2 * i] = (u8)(t[i] & 0xff);
    out[2 * i + 1] = (u8)((t[i] >> 8) & 0xff);
  }
}

static int fe_is_zero(const fe16 a) {
  u8 b[32]; fe_pack(b, a);
  u8 d = 0;
  for (int i = 0; i < 32; i++) d |= b[i];
  return d == 0;
}

static void fe_pow22523(fe16 o, const fe16 z) {
  fe16 t; fe_copy(t, z);
  for (int a = 250; a >= 0; a--) {
    fe_sq(t, t);
    if (a != 1) fe_mul(t, t, z);
  }
  fe_copy(o, t);
}

typedef struct { fe16 x, y, z, t; } GePt;

static int ge_unpack_c(GePt *p, const u8 s[32]) {
  /* Reject non-canonical y >= 2^255 - 19 */
  if ((s[31] & 0x7f) == 0x7f) {
    int all_ff = 1;
    for (int i = 1; i <= 30; i++) if (s[i] != 0xff) { all_ff = 0; break; }
    if (all_ff && s[0] >= 0xed) return 0;
  }
  for (int i = 0; i < 16; i++) p->y[i] = (i64)s[2 * i] | ((i64)s[2 * i + 1] << 8);
  p->y[15] &= 0x7fff;
  fe_one(p->z);

  fe16 y2, u, v, v3, uv3, uv7, x, x2, vx2, chk, z0;
  fe_sq(y2, p->y);
  fe_sub(u, y2, p->z);           /* u = y^2 - 1 */
  fe_mul(v, y2, ED_D);
  fe_add(v, v, p->z);            /* v = d*y^2 + 1 */
  fe_sq(v3, v); fe_mul(v3, v3, v);
  fe_mul(uv3, u, v3);            /* u * v^3 */
  fe_sq(uv7, v3); fe_mul(uv7, uv7, v); fe_mul(uv7, uv7, u); /* u * v^7 */
  fe_pow22523(x, uv7);
  fe_mul(x, x, uv3);

  fe_sq(x2, x); fe_mul(vx2, v, x2);
  fe_sub(chk, vx2, u);
  if (!fe_is_zero(chk)) {
    fe_add(chk, vx2, u);
    if (!fe_is_zero(chk)) return 0;
    fe_mul(x, x, ED_I);
  }
  u8 xb[32]; fe_pack(xb, x);
  int sign = (s[31] >> 7) & 1;
  int x_zero = 1;
  for (int i = 0; i < 32; i++) if (xb[i]) { x_zero = 0; break; }
  if (x_zero) {
    if (sign) return 0;
  } else if ((xb[0] & 1) != sign) {
    fe_zero(z0); fe_sub(x, z0, x);
  }
  fe_copy(p->x, x);
  fe_mul(p->t, p->x, p->y);
  return 1;
}

static void ge_add_c(GePt *p, const GePt *q) {
  fe16 a, b, c, d, e, f, g, h, t;
  fe_sub(a, p->y, p->x); fe_sub(t, q->y, q->x); fe_mul(a, a, t);
  fe_add(b, p->x, p->y); fe_add(t, q->x, q->y); fe_mul(b, b, t);
  fe_mul(c, p->t, q->t); fe_mul(c, c, ED_D2);
  fe_mul(d, p->z, q->z); fe_add(d, d, d);
  fe_sub(e, b, a); fe_sub(f, d, c); fe_add(g, d, c); fe_add(h, b, a);
  fe_mul(p->x, e, f); fe_mul(p->y, g, h); fe_mul(p->z, f, g); fe_mul(p->t, e, h);
}

static void ge_scalarmult_c(GePt *out, const GePt *base, const u8 sc[32]) {
  GePt cur = *base;
  fe_zero(out->x); fe_one(out->y); fe_one(out->z); fe_zero(out->t);
  for (int bit = 0; bit < 256; bit++) {
    if ((sc[bit >> 3] >> (bit & 7)) & 1) ge_add_c(out, &cur);
    ge_add_c(&cur, &cur);
  }
}

static void ed_sc_reduce64_c(u8 out[32], const u8 in[64]) {
  u8 acc[33]; memset(acc, 0, sizeof(acc));
  for (int bit = 511; bit >= 0; bit--) {
    unsigned carry = (unsigned)((in[bit >> 3] >> (bit & 7)) & 1);
    for (int i = 0; i < 33; i++) {
      unsigned v = ((unsigned)acc[i] << 1) | carry;
      acc[i] = (u8)(v & 0xffU);
      carry = v >> 8;
    }
    int ge = (acc[32] != 0);
    if (!ge) {
      ge = 1;
      for (int i = 31; i >= 0; i--) {
        if (acc[i] != ED_L[i]) { ge = (acc[i] > ED_L[i]); break; }
      }
    }
    if (ge) {
      int brw = 0;
      for (int i = 0; i < 32; i++) {
        int df = (int)acc[i] - (int)ED_L[i] - brw;
        if (df < 0) { df += 256; brw = 1; } else brw = 0;
        acc[i] = (u8)df;
      }
      acc[32] = (u8)(acc[32] - brw);
    }
  }
  memcpy(out, acc, 32);
}

static int ed25519_verify_c(const u8 pk[32], const u8 *msg, uz mlen, const u8 sig[64]) {
  /* Reject S >= L */
  int ge_l = 1;
  for (int i = 31; i >= 0; i--) {
    if (sig[32 + i] != ED_L[i]) { ge_l = (sig[32 + i] > ED_L[i]); break; }
  }
  if (ge_l) return 0;
  GePt A, R, B, P, Q;
  if (!ge_unpack_c(&A, pk)) return 0;
  if (!ge_unpack_c(&R, sig)) return 0;
  u8 *hbuf = (u8 *)malloc(64 + mlen);
  if (!hbuf) abort();
  memcpy(hbuf, sig, 32);
  memcpy(hbuf + 32, pk, 32);
  if (mlen) memcpy(hbuf + 64, msg, mlen);
  u8 hdig[64], hred[32];
  sha512_raw_c(hbuf, 64 + mlen, hdig);
  free(hbuf);
  ed_sc_reduce64_c(hred, hdig);

  fe_copy(B.x, ED_BX); fe_copy(B.y, ED_BY); fe_one(B.z); fe_mul(B.t, B.x, B.y);
  ge_scalarmult_c(&P, &B, sig + 32);
  ge_scalarmult_c(&Q, &A, hred);
  ge_add_c(&Q, &R);

  fe16 lhs, rhs, diff;
  fe_mul(lhs, P.x, Q.z); fe_mul(rhs, Q.x, P.z); fe_sub(diff, lhs, rhs);
  if (!fe_is_zero(diff)) return 0;
  fe_mul(lhs, P.y, Q.z); fe_mul(rhs, Q.y, P.z); fe_sub(diff, lhs, rhs);
  return fe_is_zero(diff);
}

static Val *call_builtin_polyglot(cstr name, Val **args, uz argc, Env *env) {
  (void)env;
  /* ---- Bundled Virtual Assets (pure-core) ---- */
  FN("self/assets") {
    CHK_AC(0, 0);
    Val *out = mkl();
#ifdef SHIMU_HAS_BUNDLED_ASSETS
    for (uz i = 0; i < SHIMU_BUNDLED_ASSET_COUNT; i++) lpush(out, mks(SHIMU_BUNDLED_ASSETS[i].name));
#endif
    return out;
  }
  FN("self/asset-read-bytes") {
    REQ1(T_STR);
#ifdef SHIMU_HAS_BUNDLED_ASSETS
    for (uz i = 0; i < SHIMU_BUNDLED_ASSET_COUNT; i++) {
      if (STREQ(SHIMU_BUNDLED_ASSETS[i].name, A0S)) {
        return bytes_to_val_list_c(SHIMU_BUNDLED_ASSETS[i].data, SHIMU_BUNDLED_ASSETS[i].len);
      }
    }
#endif
    RERR("self/asset-read-bytes: asset not found '%s'", A0S);
  }
  FN("self/asset-read") {
    REQ1(T_STR);
#ifdef SHIMU_HAS_BUNDLED_ASSETS
    for (uz i = 0; i < SHIMU_BUNDLED_ASSET_COUNT; i++) {
      if (STREQ(SHIMU_BUNDLED_ASSETS[i].name, A0S)) {
        const u8 *d = SHIMU_BUNDLED_ASSETS[i].data;
        uz n = SHIMU_BUNDLED_ASSETS[i].len;
        if (n && memchr(d, 0, n)) RERR("self/asset-read: asset contains NUL byte");
        return mk_str_n((cstr)d, n);
      }
    }
#endif
    RERR("self/asset-read: asset not found '%s'", A0S);
  }

  /* ---- Cached Inline C Execution (caps: c-compiler, exec, fs-write) ---- */
  FN("c/run") {
    CHK_AC(1, 2);
    if (!require_cap("c-compiler") || !require_cap("exec") || !require_cap("fs-write")) return V_NIL;
    EXP_T(0, T_STR);
    Val *arg_list = NULL, *cflags_list = NULL, *proc_opts = NULL;
    if (argc == 2) {
      EXP_T(1, T_MAP);
      int f = 0;
      Val *v = mget(args[1], "args", &f);
      if (f) {
        if (!expect_t("c/run args", v, T_LIST)) return V_NIL;
        FOR(i, LL(v)) if (!expect_t("c/run args item", LI(v, i), T_STR)) return V_NIL;
        arg_list = v;
      }
      v = mget(args[1], "cflags", &f);
      if (f) {
        if (!expect_t("c/run cflags", v, T_LIST)) return V_NIL;
        FOR(i, LL(v)) if (!expect_t("c/run cflags item", LI(v, i), T_STR)) return V_NIL;
        cflags_list = v;
      }
      proc_opts = mkm();
      static cstr pkeys[] = {"stdin", "cwd", "env", "timeout_ms", NULL};
      for (int k = 0; pkeys[k]; k++) {
        v = mget(args[1], pkeys[k], &f);
        if (f) mput(proc_opts, pkeys[k], v);
      }
    }
    SB(ksb);
    char klenb[32];
    snprintf(klenb, sizeof(klenb), "C%zu:", strlen(CAP_CC));
    sb_s(&ksb, klenb); sb_s(&ksb, CAP_CC);
    if (cflags_list) {
      snprintf(klenb, sizeof(klenb), "|N%zu", LL(cflags_list));
      sb_s(&ksb, klenb);
      FOR(i, LL(cflags_list)) {
        Val *fe = LI(cflags_list, i);
        snprintf(klenb, sizeof(klenb), "|F%zu:", SL(fe));
        sb_s(&ksb, klenb); sb_n(&ksb, SS(fe), SL(fe));
      }
    } else {
      sb_s(&ksb, "|N1|F3:-O2");
    }
    snprintf(klenb, sizeof(klenb), "|S%zu:", A0SL);
    sb_s(&ksb, klenb); sb_n(&ksb, A0S, A0SL);
    u8 dig[32]; sha256_raw_c((const u8 *)ksb.data, ksb.len, dig);
    free(ksb.data);
    char kh[25];
    for (int i = 0; i < 12; i++) snprintf(kh + i * 2, 3, "%02x", dig[i]);
    kh[24] = '\0';
    cstr tb = getenv("TMPDIR");
    if (!tb || !*tb) tb = "/tmp";
    char rtb[PATH_MAX];
    cstr base_tb = realpath(tb, rtb) ? rtb : tb;
    uz tbl = strlen(base_tb);
    while (tbl > 1 && base_tb[tbl - 1] == '/') tbl--;
    char cdir[PATH_MAX + 64], bpath[PATH_MAX + 128];
    if (tbl == 1 && base_tb[0] == '/')
      snprintf(cdir, sizeof(cdir), "/shimu_ccache_%lu", (unsigned long)geteuid());
    else
      snprintf(cdir, sizeof(cdir), "%.*s/shimu_ccache_%lu", (int)tbl, base_tb, (unsigned long)geteuid());
    struct stat cst;
    if (lstat(cdir, &cst) == 0) {
      if (!S_ISDIR(cst.st_mode) || S_ISLNK(cst.st_mode) || cst.st_uid != geteuid())
        RERR("c/run: unsafe cache dir '%s'", cdir);
      if ((cst.st_mode & 0022) != 0) {
        if (chmod(cdir, 0700) != 0 || lstat(cdir, &cst) != 0 || (cst.st_mode & 0022) != 0)
          RERR("c/run: unsafe cache dir permissions '%s'", cdir);
      }
    } else {
      if (mkdir(cdir, 0700) != 0 && errno != EEXIST) {
        if (mkdir_p(cdir) != 0) RERR("c/run: cannot create cache dir '%s'", cdir);
        chmod(cdir, 0700);
      }
      if (lstat(cdir, &cst) != 0 || !S_ISDIR(cst.st_mode) || S_ISLNK(cst.st_mode) || cst.st_uid != geteuid() || (cst.st_mode & 0022) != 0)
        RERR("c/run: unsafe cache dir '%s'", cdir);
    }
    char rcdir[PATH_MAX];
    if (realpath(cdir, rcdir)) snprintf(cdir, sizeof(cdir), "%s", rcdir);
    snprintf(bpath, sizeof(bpath), "%s/c_%s%s", cdir, kh, STREQ(CAP_OS, "windows") ? ".exe" : "");
    struct stat bst;
    int cached = (lstat(bpath, &bst) == 0 && S_ISREG(bst.st_mode) && !S_ISLNK(bst.st_mode) && bst.st_uid == geteuid() && access(bpath, X_OK) == 0);
    if (!cached) {
      if (lstat(bpath, &bst) == 0 && S_ISLNK(bst.st_mode)) unlink(bpath);
      char cpath[PATH_MAX + 128], tpath[PATH_MAX + 128];
      snprintf(cpath, sizeof(cpath), "%s/c_%s_%ld.c", cdir, kh, (long)getpid());
      snprintf(tpath, sizeof(tpath), "%s/c_%s_%ld.tmp%s", cdir, kh, (long)getpid(), STREQ(CAP_OS, "windows") ? ".exe" : "");
      FILE *cf = fopen(cpath, "wb");
      if (!cf) RERR("c/run: cannot write temp C file");
      if (A0SL) fwrite(A0S, 1, A0SL, cf);
      fclose(cf);
      uz cf_n = cflags_list ? LL(cflags_list) : 1;
      char **cc_argv = (char **)malloc((cf_n + 7) * sizeof(char *));
      if (!cc_argv) abort();
      uz ai = 0;
      cc_argv[ai++] = (char *)CAP_CC;
      if (CAP_CC_IS_ZIG) cc_argv[ai++] = "cc";
      if (cflags_list) { FOR(i, cf_n) cc_argv[ai++] = (char *)SS(LI(cflags_list, i)); }
      else cc_argv[ai++] = "-O2";
      cc_argv[ai++] = cpath;
      cc_argv[ai++] = "-o";
      cc_argv[ai++] = tpath;
      cc_argv[ai++] = "-lm";
      cc_argv[ai] = NULL;
      const char *cc_env[3];
      cc_env[0] = "TMPDIR"; cc_env[1] = cdir; cc_env[2] = NULL;
      int rc = 0;
      char *cout = run_argv_env(cc_argv, cc_env, NULL, 0, &rc, NULL);
      free(cc_argv);
      unlink(cpath);
      if (rc != 0) {
        unlink(tpath);
        Val *e = rerr("c/run: compile failed: %s", cout);
        free(cout);
        return e;
      }
      free(cout);
      if (rename(tpath, bpath) != 0) {
        unlink(tpath);
        RERR("c/run: cannot publish cached binary");
      }
    }
    Val *run_av = mkl();
    lpush(run_av, mks(bpath));
    if (arg_list) { FOR(i, LL(arg_list)) lpush(run_av, LI(arg_list, i)); }
    Val *res = run_proc_c(run_av, proc_opts);
    CHK_ERR();
    mput(res, "cached", cached ? V_TRUE : V_FALSE);
    return res;
  }

  /* ---- SHA-512 (cap: crypto-hash) ---- */
  FN("hash/sha512") {
    if (!req1_cap(name, "crypto-hash", args, argc, T_STR)) return V_NIL;
    u8 dig[64]; sha512_raw_c((const u8 *)A0S, A0SL, dig);
    char hex[129];
    for (int i = 0; i < 64; i++) snprintf(hex + i * 2, 3, "%02x", dig[i]);
    hex[128] = '\0';
    return mks(hex);
  }
  FN("hash/sha512-bytes") {
    if (!req1_cap(name, "crypto-hash", args, argc, T_LIST)) return V_NIL;
    uz n = 0;
    u8 *buf = val_list_to_bytes_c("hash/sha512-bytes", args[0], &n);
    if (!buf) return V_NIL;
    u8 dig[64]; sha512_raw_c(buf, n, dig);
    free(buf);
    char hex[129];
    for (int i = 0; i < 64; i++) snprintf(hex + i * 2, 3, "%02x", dig[i]);
    hex[128] = '\0';
    return mks(hex);
  }
  FN("hash/hmac-sha512") {
    CHK_AC(2, 2);
    if (!require_cap("crypto-hash")) return V_NIL;
    EXP_T(0, T_STR); EXP_T(1, T_STR);
    u8 kblk[128];
    memset(kblk, 0, sizeof(kblk));
    if (A0SL > 128u) {
      sha512_raw_c((const u8 *)A0S, A0SL, kblk);
    } else if (A0SL > 0) {
      memcpy(kblk, A0S, A0SL);
    }
    u8 *inner = (u8 *)malloc(128u + A1SL);
    if (!inner) abort();
    for (uz i = 0; i < 128u; i++) inner[i] = (u8)(kblk[i] ^ 0x36u);
    if (A1SL > 0) memcpy(inner + 128u, A1S, A1SL);
    u8 idig[64];
    sha512_raw_c(inner, 128u + A1SL, idig);
    free(inner);
    u8 outer[128 + 64];
    for (uz i = 0; i < 128u; i++) outer[i] = (u8)(kblk[i] ^ 0x5cu);
    memcpy(outer + 128u, idig, 64u);
    u8 dig[64];
    sha512_raw_c(outer, 192u, dig);
    char hex[129];
    for (int i = 0; i < 64; i++) snprintf(hex + i * 2, 3, "%02x", dig[i]);
    hex[128] = '\0';
    return mks(hex);
  }

  /* ---- Pure-Core RFC 8032 Ed25519 Signature Verification ---- */
  FN("crypto/ed25519-verify?") {
    CHK_AC(3, 3);
    EXP_T(0, T_LIST); EXP_T(1, T_LIST); EXP_T(2, T_LIST);
    uz pkn = 0, msgn = 0, sign = 0;
    u8 *pk = val_list_to_bytes_c("crypto/ed25519-verify?", args[0], &pkn);
    if (!pk) return V_NIL;
    u8 *msg = val_list_to_bytes_c("crypto/ed25519-verify?", args[1], &msgn);
    if (!msg) { free(pk); return V_NIL; }
    u8 *sig = val_list_to_bytes_c("crypto/ed25519-verify?", args[2], &sign);
    if (!sig) { free(pk); free(msg); return V_NIL; }
    if (pkn != 32) { free(pk); free(msg); free(sig); RERR("crypto/ed25519-verify?: pubkey must be 32 bytes"); }
    if (sign != 64) { free(pk); free(msg); free(sig); RERR("crypto/ed25519-verify?: signature must be 64 bytes"); }
    int ok = ed25519_verify_c(pk, msg, msgn, sig);
    free(pk); free(msg); free(sig);
    return ok ? V_TRUE : V_FALSE;
  }

  return V_UNHANDLED;
}
