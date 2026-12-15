/* @doc-c-module C99 Clocks, Binary Stdio & Authenticated Crypto | Millisecond/monotonic clocks, NUL-safe binary stdio, CSPRNG bytes, RFC 5869 HKDF-SHA256, RFC 8439 ChaCha20-Poly1305 AEAD, and RFC 8032 Ed25519 keygen/signing. */
/* ---- Release 067 Builtins: Clocks, Binary Stdio & Complete Crypto Suite ---- */

static int csprng_fill_c(u8 *buf, uz n, Env *env) {
  if (n == 0) return 1;
  FILE *f = fopen_eintr_c("/dev/urandom", "rb", env);
  if (!f) return 0;
  uz got = 0;
  while (got < n) {
    if (env && g_sig_any) {
      dispatch_pending_signals_c(env);
      if (g_err) { fclose(f); return 0; }
    }
    errno = 0;
    uz r = fread(buf + got, 1, n - got, f);
    int r_errno = errno;
    got += r;
    if (got < n) {
      if (ferror(f) && r_errno == EINTR) { clearerr(f); continue; }
      fclose(f);
      return 0;
    }
  }
  fclose(f);
  return 1;
}

static void hmac_sha256_raw_c(const u8 *key, uz klen, const u8 *msg, uz mlen, u8 out[32]) {
  u8 kblk[64]; memset(kblk, 0, sizeof(kblk));
  if (klen > 64) sha256_raw_c(key, klen, kblk);
  else if (klen > 0) memcpy(kblk, key, klen);
  u8 *ibuf = (u8 *)malloc(64 + mlen);
  if (!ibuf) abort();
  for (uz i = 0; i < 64; i++) ibuf[i] = (u8)(kblk[i] ^ 0x36u);
  if (mlen > 0) memcpy(ibuf + 64, msg, mlen);
  u8 inner[32];
  sha256_raw_c(ibuf, 64 + mlen, inner);
  free(ibuf);
  u8 obuf[96];
  for (uz i = 0; i < 64; i++) obuf[i] = (u8)(kblk[i] ^ 0x5cu);
  memcpy(obuf + 64, inner, 32);
  sha256_raw_c(obuf, 96, out);
}

/* ---- RFC 8439 ChaCha20-Poly1305 AEAD ---- */
static u32 cc20_le32(const u8 *p) {
  return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}
static void cc20_put_le32(u8 *p, u32 v) {
  p[0] = (u8)(v & 0xffu); p[1] = (u8)((v >> 8) & 0xffu);
  p[2] = (u8)((v >> 16) & 0xffu); p[3] = (u8)((v >> 24) & 0xffu);
}
static u32 cc20_rotl32(u32 v, unsigned n) {
  return (v << n) | (v >> (32u - n));
}
#define CC20_QR(s, a, b, c, d) do { \
  s[a] += s[b]; s[d] = cc20_rotl32(s[d] ^ s[a], 16); \
  s[c] += s[d]; s[b] = cc20_rotl32(s[b] ^ s[c], 12); \
  s[a] += s[b]; s[d] = cc20_rotl32(s[d] ^ s[a], 8);  \
  s[c] += s[d]; s[b] = cc20_rotl32(s[b] ^ s[c], 7);  \
} while (0)

static void cc20_block_c(const u8 key[32], u32 ctr, const u8 nonce[12], u8 out[64]) {
  u32 st[16], wk[16];
  st[0] = 0x61707865u; st[1] = 0x3320646eu; st[2] = 0x79622d32u; st[3] = 0x6b206574u;
  for (int i = 0; i < 8; i++) st[4 + i] = cc20_le32(key + i * 4);
  st[12] = ctr;
  st[13] = cc20_le32(nonce + 0);
  st[14] = cc20_le32(nonce + 4);
  st[15] = cc20_le32(nonce + 8);
  memcpy(wk, st, sizeof(st));
  for (int i = 0; i < 10; i++) {
    CC20_QR(wk, 0, 4,  8, 12); CC20_QR(wk, 1, 5,  9, 13);
    CC20_QR(wk, 2, 6, 10, 14); CC20_QR(wk, 3, 7, 11, 15);
    CC20_QR(wk, 0, 5, 10, 15); CC20_QR(wk, 1, 6, 11, 12);
    CC20_QR(wk, 2, 7,  8, 13); CC20_QR(wk, 3, 4,  9, 14);
  }
  for (int i = 0; i < 16; i++) cc20_put_le32(out + i * 4, wk[i] + st[i]);
}
#undef CC20_QR

static void cc20_xor_c(const u8 key[32], u32 ctr, const u8 nonce[12], const u8 *in, u8 *out, uz len) {
  u8 ks[64];
  uz pos = 0;
  while (pos < len) {
    cc20_block_c(key, ctr++, nonce, ks);
    uz chunk = len - pos;
    if (chunk > 64) chunk = 64;
    for (uz i = 0; i < chunk; i++) out[pos + i] = (u8)(in[pos + i] ^ ks[i]);
    pos += chunk;
  }
}

typedef struct {
  u32 r[5], s[4], h[5], pad[4];
} Poly1305Ctx;

static void poly1305_init_c(Poly1305Ctx *ctx, const u8 otk[32]) {
  ctx->r[0] = (cc20_le32(otk + 0)) & 0x3ffffffu;
  ctx->r[1] = (cc20_le32(otk + 3) >> 2) & 0x3ffff03u;
  ctx->r[2] = (cc20_le32(otk + 6) >> 4) & 0x3ffc0ffu;
  ctx->r[3] = (cc20_le32(otk + 9) >> 6) & 0x3f03fffu;
  ctx->r[4] = (cc20_le32(otk + 12) >> 8) & 0x00fffffu;
  ctx->s[0] = ctx->r[1] * 5u;
  ctx->s[1] = ctx->r[2] * 5u;
  ctx->s[2] = ctx->r[3] * 5u;
  ctx->s[3] = ctx->r[4] * 5u;
  for (int i = 0; i < 5; i++) ctx->h[i] = 0;
  for (int i = 0; i < 4; i++) ctx->pad[i] = cc20_le32(otk + 16 + i * 4);
}

static void poly1305_block_c(Poly1305Ctx *ctx, const u8 *blk, uz blen) {
  u8 t[17]; memset(t, 0, sizeof(t));
  if (blen > 0) memcpy(t, blk, blen);
  t[blen] = 1u;
  u64 h0 = (u64)ctx->h[0] + (cc20_le32(t + 0) & 0x3ffffffu);
  u64 h1 = (u64)ctx->h[1] + ((cc20_le32(t + 3) >> 2) & 0x3ffffffu);
  u64 h2 = (u64)ctx->h[2] + ((cc20_le32(t + 6) >> 4) & 0x3ffffffu);
  u64 h3 = (u64)ctx->h[3] + ((cc20_le32(t + 9) >> 6) & 0x3ffffffu);
  u64 h4 = (u64)ctx->h[4] + ((cc20_le32(t + 12) >> 8) | ((u32)t[16] << 24));
  u64 r0 = ctx->r[0], r1 = ctx->r[1], r2 = ctx->r[2], r3 = ctx->r[3], r4 = ctx->r[4];
  u64 s1 = ctx->s[0], s2 = ctx->s[1], s3 = ctx->s[2], s4 = ctx->s[3];
  u64 d0 = h0 * r0 + h1 * s4 + h2 * s3 + h3 * s2 + h4 * s1;
  u64 d1 = h0 * r1 + h1 * r0 + h2 * s4 + h3 * s3 + h4 * s2;
  u64 d2 = h0 * r2 + h1 * r1 + h2 * r0 + h3 * s4 + h4 * s3;
  u64 d3 = h0 * r3 + h1 * r2 + h2 * r1 + h3 * r0 + h4 * s4;
  u64 d4 = h0 * r4 + h1 * r3 + h2 * r2 + h3 * r1 + h4 * r0;
  u64 c;
  c = d0 >> 26; ctx->h[0] = (u32)(d0 & 0x3ffffffu); d1 += c;
  c = d1 >> 26; ctx->h[1] = (u32)(d1 & 0x3ffffffu); d2 += c;
  c = d2 >> 26; ctx->h[2] = (u32)(d2 & 0x3ffffffu); d3 += c;
  c = d3 >> 26; ctx->h[3] = (u32)(d3 & 0x3ffffffu); d4 += c;
  c = d4 >> 26; ctx->h[4] = (u32)(d4 & 0x3ffffffu);
  u64 nh0 = (u64)ctx->h[0] + c * 5u;
  c = nh0 >> 26; ctx->h[0] = (u32)(nh0 & 0x3ffffffu);
  ctx->h[1] = (u32)(ctx->h[1] + c);
}

static void poly1305_update_padded_c(Poly1305Ctx *ctx, const u8 *data, uz len) {
  uz pos = 0;
  while (pos + 16 <= len) { poly1305_block_c(ctx, data + pos, 16); pos += 16; }
  if (pos < len) {
    u8 z[16]; memset(z, 0, sizeof(z));
    memcpy(z, data + pos, len - pos);
    poly1305_block_c(ctx, z, 16);
  }
}

static void poly1305_finish_c(Poly1305Ctx *ctx, u8 tag[16]) {
  u32 h0 = ctx->h[0], h1 = ctx->h[1], h2 = ctx->h[2], h3 = ctx->h[3], h4 = ctx->h[4];
  u32 c;
  c = h1 >> 26; h1 &= 0x3ffffffu; h2 += c;
  c = h2 >> 26; h2 &= 0x3ffffffu; h3 += c;
  c = h3 >> 26; h3 &= 0x3ffffffu; h4 += c;
  c = h4 >> 26; h4 &= 0x3ffffffu; h0 += c * 5u;
  c = h0 >> 26; h0 &= 0x3ffffffu; h1 += c;

  u32 g0 = h0 + 5u; c = g0 >> 26; g0 &= 0x3ffffffu;
  u32 g1 = h1 + c;  c = g1 >> 26; g1 &= 0x3ffffffu;
  u32 g2 = h2 + c;  c = g2 >> 26; g2 &= 0x3ffffffu;
  u32 g3 = h3 + c;  c = g3 >> 26; g3 &= 0x3ffffffu;
  u32 g4 = h4 + c - (1u << 26);

  u32 mask = (g4 >> 31) - 1u;
  g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask;
  mask = ~mask;
  h0 = (h0 & mask) | g0; h1 = (h1 & mask) | g1;
  h2 = (h2 & mask) | g2; h3 = (h3 & mask) | g3; h4 = (h4 & mask) | g4;

  u64 f0 = ((u64)(h0 | (h1 << 26))) + (u64)ctx->pad[0];
  u64 f1 = ((u64)((h1 >> 6) | (h2 << 20))) + (u64)ctx->pad[1] + (f0 >> 32);
  u64 f2 = ((u64)((h2 >> 12) | (h3 << 14))) + (u64)ctx->pad[2] + (f1 >> 32);
  u64 f3 = ((u64)((h3 >> 18) | (h4 << 8))) + (u64)ctx->pad[3] + (f2 >> 32);
  cc20_put_le32(tag + 0, (u32)f0);
  cc20_put_le32(tag + 4, (u32)f1);
  cc20_put_le32(tag + 8, (u32)f2);
  cc20_put_le32(tag + 12, (u32)f3);
}

static void aead_poly1305_tag_c(const u8 key[32], const u8 nonce[12],
                                const u8 *aad, uz alen, const u8 *ct, uz clen, u8 tag[16]) {
  u8 otk[64];
  cc20_block_c(key, 0u, nonce, otk);
  Poly1305Ctx ctx;
  poly1305_init_c(&ctx, otk);
  if (alen > 0) poly1305_update_padded_c(&ctx, aad, alen);
  if (clen > 0) poly1305_update_padded_c(&ctx, ct, clen);
  u8 lens[16];
  u64 al = (u64)alen, cl = (u64)clen;
  for (int i = 0; i < 8; i++) {
    lens[i] = (u8)((al >> (i * 8)) & 0xffu);
    lens[8 + i] = (u8)((cl >> (i * 8)) & 0xffu);
  }
  poly1305_block_c(&ctx, lens, 16);
  poly1305_finish_c(&ctx, tag);
}

/* ---- RFC 8032 Ed25519 Keygen & Signing (reusing 29d_builtins_polyglot.c curve math) ---- */
static void fe_inv_c(fe16 o, const fe16 z) {
  fe16 t; fe_copy(t, z);
  for (int i = 253; i >= 0; i--) {
    fe_sq(t, t);
    if (i != 2 && i != 4) fe_mul(t, t, z);
  }
  fe_copy(o, t);
}

static void ge_pack_c(u8 out[32], const GePt *p) {
  fe16 zi, x, y;
  fe_inv_c(zi, p->z);
  fe_mul(x, p->x, zi);
  fe_mul(y, p->y, zi);
  fe_pack(out, y);
  u8 xb[32]; fe_pack(xb, x);
  out[31] |= (u8)((xb[0] & 1u) << 7);
}

static void ed_sc_muladd_c(u8 out[32], const u8 a[32], const u8 b[32], const u8 c[32]) {
  u64 prod[64]; memset(prod, 0, sizeof(prod));
  for (int i = 0; i < 32; i++) prod[i] = (u64)c[i];
  for (int i = 0; i < 32; i++) {
    for (int j = 0; j < 32; j++) {
      prod[i + j] += (u64)a[i] * (u64)b[j];
    }
  }
  u8 raw64[64];
  u64 carry = 0;
  for (int i = 0; i < 64; i++) {
    u64 v = prod[i] + carry;
    raw64[i] = (u8)(v & 0xffu);
    carry = v >> 8;
  }
  ed_sc_reduce64_c(out, raw64);
}

static void ed25519_pubkey_from_seed_c(const u8 seed[32], u8 pub[32], u8 clamped_a[32], u8 prefix[32]) {
  u8 h[64];
  sha512_raw_c(seed, 32, h);
  h[0] &= 248u; h[31] &= 127u; h[31] |= 64u;
  if (clamped_a) memcpy(clamped_a, h, 32);
  if (prefix) memcpy(prefix, h + 32, 32);
  GePt B, A;
  fe_copy(B.x, ED_BX); fe_copy(B.y, ED_BY); fe_one(B.z); fe_mul(B.t, B.x, B.y);
  ge_scalarmult_c(&A, &B, h);
  ge_pack_c(pub, &A);
}

static void ed25519_sign_c(const u8 seed[32], const u8 *msg, uz mlen, u8 sig[64]) {
  u8 pub[32], a[32], pfx[32];
  ed25519_pubkey_from_seed_c(seed, pub, a, pfx);
  u8 *rbuf = (u8 *)malloc(32 + mlen);
  if (!rbuf) abort();
  memcpy(rbuf, pfx, 32);
  if (mlen > 0) memcpy(rbuf + 32, msg, mlen);
  u8 rdig[64], rsc[32];
  sha512_raw_c(rbuf, 32 + mlen, rdig);
  free(rbuf);
  ed_sc_reduce64_c(rsc, rdig);

  GePt B, R;
  fe_copy(B.x, ED_BX); fe_copy(B.y, ED_BY); fe_one(B.z); fe_mul(B.t, B.x, B.y);
  ge_scalarmult_c(&R, &B, rsc);
  ge_pack_c(sig, &R);

  u8 *hbuf = (u8 *)malloc(64 + mlen);
  if (!hbuf) abort();
  memcpy(hbuf, sig, 32);
  memcpy(hbuf + 32, pub, 32);
  if (mlen > 0) memcpy(hbuf + 64, msg, mlen);
  u8 hdig[64], ksc[32];
  sha512_raw_c(hbuf, 64 + mlen, hdig);
  free(hbuf);
  ed_sc_reduce64_c(ksc, hdig);

  ed_sc_muladd_c(sig + 32, ksc, a, rsc);
}

static Val *call_builtin_crypto_io_c(cstr name, Val **args, uz argc, Env *env) {
  /* ---- High-Resolution & Monotonic Clocks (core) ---- */
  FN("sys/time-ms") {
    CHK_AC(0, 0);
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return mki((i64)time(NULL) * 1000LL);
    return mki((i64)ts.tv_sec * 1000LL + (i64)(ts.tv_nsec / 1000000L));
  }
  FN("sys/mono-ms") {
    CHK_AC(0, 0);
    return mki(mono_now_ms());
  }

  /* ---- NUL-Safe Binary Stdio (core) ---- */
  FN("io/read-stdin-bytes") {
    CHK_AC(0, 1);
    i64 limit = 16777216LL;
    if (argc == 1) {
      EXP_T(0, T_INT);
      if (A0I < 0 || A0I > 16777216LL) RERR("io/read-stdin-bytes: max-bytes must be 0..16777216");
      limit = A0I;
    }
    u8 *rbuf = NULL;
    uz rlen = 0, rcap = 0;
    u8 buf[4096];
    i64 total = 0;
    for (;;) {
      if (g_sig_any) {
        dispatch_pending_signals_c(env);
        if (g_err) { free(rbuf); return V_NIL; }
      }
      uz want = sizeof(buf);
      if (total <= limit && (i64)want > (limit - total + 1)) want = (uz)(limit - total + 1);
      errno = 0;
      uz r = fread(buf, 1, want, stdin);
      int r_errno = errno;
      if (r > 0) {
        if (total + (i64)r > limit) { free(rbuf); RERR("io/read-stdin-bytes: input exceeds limit (%lld bytes)", limit); }
        if (rlen + r > rcap) {
          uz nc = rcap ? rcap * 2 : 4096;
          while (nc < rlen + r) nc *= 2;
          rbuf = (u8 *)xrealloc(rbuf, nc);
          rcap = nc;
        }
        memcpy(rbuf + rlen, buf, r);
        rlen += r;
        total += (i64)r;
      }
      if (r < want) {
        if (ferror(stdin) && r_errno == EINTR) { clearerr(stdin); continue; }
        if (ferror(stdin)) { free(rbuf); RERR("io/read-stdin-bytes: read failed"); }
        break;
      }
    }
    return mkl_bytes_take_c(rbuf, rlen, rcap);
  }
  if (IS("io/write-stdout-bytes") || IS("io/write-stderr-bytes")) {
    int is_err = IS("io/write-stderr-bytes");
    FILE *stream = is_err ? stderr : stdout;
    CHK_AC(1, 1); EXP_T(0, T_LIST);
    if (!is_err && g_json_out) RERR("io/write-stdout-bytes: cannot write raw binary stdout in --json mode");
    uz n = 0;
    u8 *buf = val_list_to_bytes_c(name, args[0], &n);
    if (!buf) return V_NIL;
    uz pos = 0;
    int ok = 1;
#if !defined(_WIN32)
    void (*old_pipe)(int) = signal(SIGPIPE, SIG_IGN);
#endif
    while (pos < n) {
      errno = 0;
      uz w = fwrite(buf + pos, 1, n - pos, stream);
      int w_errno = errno;
      pos += w;
      if (pos < n) {
        if (ferror(stream) && w_errno == EINTR) { clearerr(stream); continue; }
        ok = 0; break;
      }
    }
    if (ok && fflush(stream) != 0) ok = 0;
#if !defined(_WIN32)
    if (old_pipe != SIG_ERR) signal(SIGPIPE, old_pipe);
#endif
    free(buf);
    if (!ok) { clearerr(stream); RERR("%s: write failed", name); }
    return mki((i64)n);
  }

  /* ---- OS CSPRNG, HKDF-SHA256, ChaCha20-Poly1305 AEAD & Ed25519 Sign ---- */
  FN("crypto/random-bytes") {
    REQ1(T_INT);
    if (A0I < 0 || A0I > 65536LL) RERR("crypto/random-bytes: length must be 0..65536");
    uz n = (uz)A0I;
    if (n == 0) return mkl();
    u8 *buf = (u8 *)malloc(n);
    if (!buf) abort();
    if (!csprng_fill_c(buf, n, env)) {
      free(buf);
      if (g_err) return V_NIL;
      RERR("crypto/random-bytes: CSPRNG unavailable");
    }
    Val *out = bytes_to_val_list_c(buf, n);
    free(buf);
    return out;
  }
  FN("crypto/hkdf-sha256") {
    CHK_AC(4, 4);
    if (!require_cap("crypto-hash")) return V_NIL;
    EXP_T(0, T_LIST); EXP_T(1, T_LIST); EXP_T(2, T_LIST); EXP_T(3, T_INT);
    if (args[3]->u.i < 0 || args[3]->u.i > 8160LL) RERR("crypto/hkdf-sha256: length must be 0..8160");
    uz ikm_n = 0, salt_n = 0, info_n = 0, out_n = (uz)args[3]->u.i;
    u8 *ikm = val_list_to_bytes_c("crypto/hkdf-sha256", args[0], &ikm_n);
    if (!ikm) return V_NIL;
    u8 *salt = val_list_to_bytes_c("crypto/hkdf-sha256", args[1], &salt_n);
    if (!salt) { free(ikm); return V_NIL; }
    u8 *info = val_list_to_bytes_c("crypto/hkdf-sha256", args[2], &info_n);
    if (!info) { free(ikm); free(salt); return V_NIL; }
    if (out_n == 0) { free(ikm); free(salt); free(info); return mkl(); }

    u8 zsalt[32]; memset(zsalt, 0, sizeof(zsalt));
    u8 prk[32];
    hmac_sha256_raw_c(salt_n > 0 ? salt : zsalt, salt_n > 0 ? salt_n : 32, ikm, ikm_n, prk);
    u8 *okm = (u8 *)malloc(out_n);
    u8 *tbuf = (u8 *)malloc(32 + info_n + 1);
    if (!okm || !tbuf) abort();
    u8 prev[32]; uz prev_n = 0, written = 0;
    u8 ctr = 1;
    while (written < out_n) {
      if (prev_n > 0) memcpy(tbuf, prev, prev_n);
      if (info_n > 0) memcpy(tbuf + prev_n, info, info_n);
      tbuf[prev_n + info_n] = ctr++;
      hmac_sha256_raw_c(prk, 32, tbuf, prev_n + info_n + 1, prev);
      prev_n = 32;
      uz take = out_n - written;
      if (take > 32) take = 32;
      memcpy(okm + written, prev, take);
      written += take;
    }
    Val *res = bytes_to_val_list_c(okm, out_n);
    free(tbuf); free(okm); free(ikm); free(salt); free(info);
    return res;
  }
  FN("crypto/pbkdf2-sha256") {
    CHK_AC(4, 4);
    if (!require_cap("crypto-hash")) return V_NIL;
    EXP_T(2, T_INT); EXP_T(3, T_INT);
    i64 iters = args[2]->u.i, dk_len = args[3]->u.i;
    if (iters < 1 || iters > 1000000LL) RERR("crypto/pbkdf2-sha256: iterations must be 1..1000000");
    if (dk_len < 0 || dk_len > 8160LL) RERR("crypto/pbkdf2-sha256: length must be 0..8160");
    uz pass_n = 0, salt_n = 0;
    u8 *pass_owned = NULL, *salt_owned = NULL;
    const u8 *pass_p = NULL, *salt_p = NULL;
    if (args[0]->type == T_STR) { pass_p = (const u8 *)A0S; pass_n = A0SL; }
    else if (args[0]->type == T_LIST) {
      pass_owned = val_list_to_bytes_c("crypto/pbkdf2-sha256", args[0], &pass_n);
      if (!pass_owned) return V_NIL;
      pass_p = pass_owned;
    } else RERR("crypto/pbkdf2-sha256: password must be byte list or str");
    if (args[1]->type == T_STR) { salt_p = (const u8 *)A1S; salt_n = A1SL; }
    else if (args[1]->type == T_LIST) {
      salt_owned = val_list_to_bytes_c("crypto/pbkdf2-sha256", args[1], &salt_n);
      if (!salt_owned) { free(pass_owned); return V_NIL; }
      salt_p = salt_owned;
    } else { free(pass_owned); RERR("crypto/pbkdf2-sha256: salt must be byte list or str"); }
    if (dk_len == 0) { free(pass_owned); free(salt_owned); return mkl(); }
    u8 *dk = (u8 *)malloc((uz)dk_len);
    u8 *sb = (u8 *)malloc(salt_n + 4u);
    if (!dk || !sb) abort();
    if (salt_n > 0) memcpy(sb, salt_p, salt_n);
    uz written = 0;
    u32 blk = 1;
    while (written < (uz)dk_len) {
      sb[salt_n + 0] = (u8)((blk >> 24) & 0xFFu);
      sb[salt_n + 1] = (u8)((blk >> 16) & 0xFFu);
      sb[salt_n + 2] = (u8)((blk >> 8) & 0xFFu);
      sb[salt_n + 3] = (u8)(blk & 0xFFu);
      u8 u[32], t[32];
      hmac_sha256_raw_c(pass_p, pass_n, sb, salt_n + 4u, u);
      memcpy(t, u, 32);
      for (i64 c = 1; c < iters; c++) {
        hmac_sha256_raw_c(pass_p, pass_n, u, 32, u);
        for (int k = 0; k < 32; k++) t[k] ^= u[k];
      }
      uz take = (uz)dk_len - written;
      if (take > 32) take = 32;
      memcpy(dk + written, t, take);
      written += take;
      blk++;
    }
    Val *res = bytes_to_val_list_c(dk, (uz)dk_len);
    free(sb); free(dk); free(pass_owned); free(salt_owned);
    return res;
  }
  if (IS("crypto/aead-encrypt") || IS("crypto/aead-decrypt")) {
    int enc = (name[12] == 'e');
    CHK_AC(3, 4);
    EXP_T(0, T_LIST); EXP_T(1, T_LIST); EXP_T(2, T_LIST);
    if (argc == 4) EXP_T(3, T_LIST);
    uz kn = 0, nn = 0, dn = 0, an = 0;
    u8 *key = val_list_to_bytes_c(name, args[0], &kn);
    if (!key) return V_NIL;
    u8 *nonce = val_list_to_bytes_c(name, args[1], &nn);
    if (!nonce) { free(key); return V_NIL; }
    u8 *data = val_list_to_bytes_c(name, args[2], &dn);
    if (!data) { free(key); free(nonce); return V_NIL; }
    u8 *aad = NULL;
    if (argc == 4) {
      aad = val_list_to_bytes_c(name, args[3], &an);
      if (!aad) { free(key); free(nonce); free(data); return V_NIL; }
    }
    if (kn != 32) { free(key); free(nonce); free(data); free(aad); RERR("%s: key must be 32 bytes", name); }
    if (nn != 12) { free(key); free(nonce); free(data); free(aad); RERR("%s: nonce must be 12 bytes", name); }
    uz max_dn = enc ? 16777216u : (16777216u + 16u);
    if (dn > max_dn || an > 16777216u) {
      free(key); free(nonce); free(data); free(aad);
      RERR("%s: input exceeds 16 MiB limit", name);
    }
    if (enc) {
      u8 *out = (u8 *)malloc(dn + 16);
      if (!out) abort();
      if (dn > 0) cc20_xor_c(key, 1u, nonce, data, out, dn);
      aead_poly1305_tag_c(key, nonce, aad, an, out, dn, out + dn);
      Val *res = bytes_to_val_list_c(out, dn + 16);
      free(out); free(key); free(nonce); free(data); free(aad);
      return res;
    } else {
      if (dn < 16) { free(key); free(nonce); free(data); free(aad); RERR("crypto/aead-decrypt: authentication failed"); }
      uz clen = dn - 16;
      u8 expect_tag[16];
      aead_poly1305_tag_c(key, nonce, aad, an, data, clen, expect_tag);
      u8 diff = 0;
      for (int i = 0; i < 16; i++) diff |= (u8)(expect_tag[i] ^ data[clen + (uz)i]);
      if (diff != 0) {
        free(key); free(nonce); free(data); free(aad);
        RERR("crypto/aead-decrypt: authentication failed");
      }
      u8 *pt = clen > 0 ? (u8 *)malloc(clen) : NULL;
      if (clen > 0 && !pt) abort();
      if (clen > 0) cc20_xor_c(key, 1u, nonce, data, pt, clen);
      Val *res = clen > 0 ? bytes_to_val_list_c(pt, clen) : mkl();
      free(pt); free(key); free(nonce); free(data); free(aad);
      return res;
    }
  }
  FN("crypto/ed25519-keypair") {
    CHK_AC(0, 1);
    u8 seed[32], pub[32];
    if (argc == 1) {
      EXP_T(0, T_LIST);
      uz sn = 0;
      u8 *sb = val_list_to_bytes_c("crypto/ed25519-keypair", args[0], &sn);
      if (!sb) return V_NIL;
      if (sn != 32) { free(sb); RERR("crypto/ed25519-keypair: seed must be 32 bytes"); }
      memcpy(seed, sb, 32);
      free(sb);
    } else {
      if (!csprng_fill_c(seed, 32, env)) {
        if (g_err) return V_NIL;
        RERR("crypto/ed25519-keypair: CSPRNG unavailable");
      }
    }
    ed25519_pubkey_from_seed_c(seed, pub, NULL, NULL);
    Val *m = mkm();
    mput(m, "seed", bytes_to_val_list_c(seed, 32));
    mput(m, "public", bytes_to_val_list_c(pub, 32));
    return m;
  }
  FN("crypto/ed25519-sign") {
    CHK_AC(2, 2);
    EXP_T(0, T_LIST); EXP_T(1, T_LIST);
    uz sn = 0, mn = 0;
    u8 *sb = val_list_to_bytes_c("crypto/ed25519-sign", args[0], &sn);
    if (!sb) return V_NIL;
    u8 *mb = val_list_to_bytes_c("crypto/ed25519-sign", args[1], &mn);
    if (!mb) { free(sb); return V_NIL; }
    if (sn != 32) { free(sb); free(mb); RERR("crypto/ed25519-sign: seed must be 32 bytes"); }
    u8 sig[64];
    ed25519_sign_c(sb, mb, mn, sig);
    free(sb); free(mb);
    return bytes_to_val_list_c(sig, 64);
  }

  return V_UNHANDLED;
}
