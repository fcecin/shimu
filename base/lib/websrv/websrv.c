/*
 * base/lib/websrv/websrv.c — Shared event-driven HTTP + RFC 6455 WebSocket +
 * streaming upload bridge and portable background-detach helper for shimu.
 *
 * Powers both base/lib/wui/ (widget UI) and base/lib/webapp/ (full HTML/CSS/JS
 * local apps & brokered untrusted app frames).
 *
 * Zero external libraries. Strict ISO C99 (-Wall -Wextra -Wpedantic -Werror -std=c99).
 *
 * Server mode stdin commands:
 *   PUSH <json>                                         broadcast WS text frame
 *   SEND <cid> <json>                                   unicast WS text frame
 *   POLICY <id> <csp>                                   define/update named CSP header
 *   PREFIX_POLICY <prefix> <id> [public]                attach policy to prefix (incl. 404s)
 *   ASSET <path> <mime> [policy=<id>] [public] <b64>    serve in-memory asset at any path
 *   ASSET <path> -                                      remove in-memory asset
 *   SYNC <tag>                                          barrier -> prints SYNCED <tag>
 *   STOP | QUIT                                         exit immediately (ignores grace_ms)
 *
 * Server mode stdout events:
 *   READY <port>
 *   SYNCED <tag>
 *   OPEN <cid>
 *   MSG <cid> <payload>
 *   CLOSE <cid> <open_ws_count>
 *   IDLE
 *
 * Detach helper mode:
 *   websrv --detach --log <path> [--ready-file <path> | --no-wait] [--timeout-ms 30000] -- <cmd> [args...]
 *
 * Security invariants:
 *   - Port-scoped cookie name `shimu_<port>` (HttpOnly; SameSite=Strict; Path=/).
 *   - Single-use /auth?t=<tok> ticket by default (re-hitting /auth with a valid
 *     session cookie still succeeds for same-browser reopens; unauthenticated
 *     replay returns 403). Optional --reusable-auth for legacy query-token callers.
 *   - Host header validated against loopback host:port (blocks DNS rebinding).
 *   - Origin header on /ws and /upload strictly required and validated (rejects
 *     missing Origin and Origin: null).
 *   - Per-asset CSP policies and prefix-scoped 404 CSP policies (supports opaque
 *     sandboxed app frames at /a/<token>/ with CORS for public assets).
 *   - Cache-Control: no-store on all responses.
 *   - Self-pipe SIGINT/SIGTERM wakeup (<5ms clean shutdown).
 *   - Exits immediately when stdin closes (no orphan server processes).
 */

#if !defined(_WIN32)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#endif

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#  ifndef _WIN32_WINNT
#    define _WIN32_WINNT 0x0600
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#  include <wincrypt.h>
#  include <io.h>
#  include <fcntl.h>
#  include <sys/stat.h>
   typedef SOCKET sock_t;
#  define INVALID_SOCK INVALID_SOCKET
#  define sock_close(s) closesocket(s)
#  define poll_fn WSAPoll
   typedef WSAPOLLFD pollfd_t;
#  ifndef S_ISREG
#    define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#  endif
#else
#  include <arpa/inet.h>
#  include <fcntl.h>
#  include <netinet/in.h>
#  include <poll.h>
#  include <sys/socket.h>
#  include <sys/stat.h>
#  include <sys/wait.h>
#  include <unistd.h>
   typedef int sock_t;
#  define INVALID_SOCK (-1)
#  define sock_close(s) close(s)
#  define poll_fn poll
   typedef struct pollfd pollfd_t;
#endif

/* ---- Limits & Constants ------------------------------------------------ */

#define WEBSRV_MAX_INBUF      (16u * 1024u * 1024u)
#define WEBSRV_MAX_OUTBUF     (8u  * 1024u * 1024u)
#define WEBSRV_MAX_WS_FRAME   (8u  * 1024u * 1024u)
#define WEBSRV_MAX_HTTP_HDR   (64u * 1024u)
#define WEBSRV_MAX_STDIN_LINE (96u * 1024u * 1024u)
#define WEBSRV_MAX_ASSET_MEM  (64u * 1024u * 1024u)
#define WEBSRV_MAX_POLICIES   64u
#define WEBSRV_MAX_PREFIX_POL 64u
#define WEBSRV_MAX_CSP_LEN    4096u
#define WEBSRV_MAX_CONNS      128u
#define WEBSRV_HTTP_IDLE_MS   30000

#define WS_OP_CONT   0x0u
#define WS_OP_TEXT   0x1u
#define WS_OP_BINARY 0x2u
#define WS_OP_CLOSE  0x8u
#define WS_OP_PING   0x9u
#define WS_OP_PONG   0xAu

/* ---- Signal Wakeup State ----------------------------------------------- */

static volatile sig_atomic_t g_sig_num = 0;

#if defined(_WIN32)
static sock_t g_win_wake_rx = INVALID_SOCK;
static sock_t g_win_wake_tx = INVALID_SOCK;
static struct sockaddr_in g_win_wake_addr;

static BOOL WINAPI win_ctrl_handler(DWORD ctrl_type) {
  (void)ctrl_type;
  g_sig_num = SIGINT;
  if (g_win_wake_tx != INVALID_SOCK) {
    char b = 'x';
    (void)sendto(g_win_wake_tx, &b, 1, 0,
                 (const struct sockaddr *)&g_win_wake_addr,
                 (int)sizeof(g_win_wake_addr));
  }
  return TRUE;
}

static void init_sig_wake(void) {
  int alen = (int)sizeof(g_win_wake_addr);
  u_long nb = 1;
  g_win_wake_rx = socket(AF_INET, SOCK_DGRAM, 0);
  g_win_wake_tx = socket(AF_INET, SOCK_DGRAM, 0);
  if (g_win_wake_rx != INVALID_SOCK && g_win_wake_tx != INVALID_SOCK) {
    memset(&g_win_wake_addr, 0, sizeof(g_win_wake_addr));
    g_win_wake_addr.sin_family = AF_INET;
    g_win_wake_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    g_win_wake_addr.sin_port = 0;
    if (bind(g_win_wake_rx, (struct sockaddr *)&g_win_wake_addr, sizeof(g_win_wake_addr)) == 0 &&
        getsockname(g_win_wake_rx, (struct sockaddr *)&g_win_wake_addr, &alen) == 0) {
      ioctlsocket(g_win_wake_rx, FIONBIO, &nb);
      ioctlsocket(g_win_wake_tx, FIONBIO, &nb);
    } else {
      sock_close(g_win_wake_rx); g_win_wake_rx = INVALID_SOCK;
      sock_close(g_win_wake_tx); g_win_wake_tx = INVALID_SOCK;
    }
  }
  SetConsoleCtrlHandler(win_ctrl_handler, TRUE);
}

static void cleanup_sig_wake(void) {
  if (g_win_wake_rx != INVALID_SOCK) { sock_close(g_win_wake_rx); g_win_wake_rx = INVALID_SOCK; }
  if (g_win_wake_tx != INVALID_SOCK) { sock_close(g_win_wake_tx); g_win_wake_tx = INVALID_SOCK; }
}
#else
static int g_sig_pipe[2] = { -1, -1 };
static volatile sig_atomic_t g_chld_hit = 0;

static void posix_sig_handler(int signo) {
  int saved = errno;
  char b = (char)(signo & 0x7F);
  if (signo == SIGCHLD) {
    g_chld_hit = 1;
  } else {
    g_sig_num = signo;
  }
  if (g_sig_pipe[1] >= 0) {
    ssize_t r = write(g_sig_pipe[1], &b, 1u);
    (void)r;
  }
  errno = saved;
}

static int init_sig_wake(int with_sigchld) {
  struct sigaction sa;
  int fl;
  if (pipe(g_sig_pipe) != 0) return 0;
  fl = fcntl(g_sig_pipe[0], F_GETFL, 0);
  if (fl >= 0) (void)fcntl(g_sig_pipe[0], F_SETFL, fl | O_NONBLOCK);
  fl = fcntl(g_sig_pipe[1], F_GETFL, 0);
  if (fl >= 0) (void)fcntl(g_sig_pipe[1], F_SETFL, fl | O_NONBLOCK);
  (void)fcntl(g_sig_pipe[0], F_SETFD, FD_CLOEXEC);
  (void)fcntl(g_sig_pipe[1], F_SETFD, FD_CLOEXEC);

  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = posix_sig_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = 0; /* intentionally no SA_RESTART so poll() wakes immediately */
  (void)sigaction(SIGINT, &sa, NULL);
  (void)sigaction(SIGTERM, &sa, NULL);
  if (with_sigchld) {
    (void)sigaction(SIGCHLD, &sa, NULL);
  }
  return 1;
}

static void drain_sig_pipe(void) {
  char tmp[64];
  if (g_sig_pipe[0] < 0) return;
  while (read(g_sig_pipe[0], tmp, sizeof(tmp)) > 0) {}
}

static void cleanup_sig_wake(void) {
  if (g_sig_pipe[0] >= 0) { close(g_sig_pipe[0]); g_sig_pipe[0] = -1; }
  if (g_sig_pipe[1] >= 0) { close(g_sig_pipe[1]); g_sig_pipe[1] = -1; }
}
#endif

/* ---- Growable Byte Buffer ---------------------------------------------- */

typedef struct {
  unsigned char *data;
  size_t len;
  size_t cap;
} Buf;

static void buf_init(Buf *b) {
  b->data = NULL;
  b->len = 0;
  b->cap = 0;
}

static void buf_free(Buf *b) {
  free(b->data);
  b->data = NULL;
  b->len = 0;
  b->cap = 0;
}

static int buf_reserve(Buf *b, size_t extra) {
  size_t need, ncap;
  unsigned char *p;
  if (extra > SIZE_MAX - b->len - 1u) return 0;
  need = b->len + extra + 1u;
  if (need <= b->cap) return 1;
  ncap = b->cap ? b->cap : 256u;
  while (ncap < need) {
    if (ncap > SIZE_MAX / 2u) { ncap = need; break; }
    ncap *= 2u;
  }
  p = (unsigned char *)realloc(b->data, ncap);
  if (!p) return 0;
  b->data = p;
  b->cap = ncap;
  return 1;
}

static int buf_append(Buf *b, const void *src, size_t n) {
  if (n == 0) return 1;
  if (!buf_reserve(b, n)) return 0;
  memcpy(b->data + b->len, src, n);
  b->len += n;
  b->data[b->len] = '\0';
  return 1;
}

static void buf_consume(Buf *b, size_t n) {
  if (n >= b->len) {
    b->len = 0;
    if (b->data) b->data[0] = '\0';
    return;
  }
  memmove(b->data, b->data + n, b->len - n);
  b->len -= n;
  b->data[b->len] = '\0';
}

/* ---- Time, Random & Small Utilities ------------------------------------ */

static int64_t now_ms(void) {
#if defined(_WIN32)
  return (int64_t)GetTickCount64();
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000 + (int64_t)(ts.tv_nsec / 1000000);
#endif
}

static int gen_random_hex16(char out[33]) {
  static const char HEX[17] = "0123456789abcdef";
  unsigned char rnd[16];
  int ok = 0;
  size_t i;
#if defined(_WIN32)
  HCRYPTPROV hprov = 0;
  if (CryptAcquireContextA(&hprov, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
    if (CryptGenRandom(hprov, 16, rnd)) ok = 1;
    CryptReleaseContext(hprov, 0);
  }
#else
  int fd = open("/dev/urandom", O_RDONLY);
  if (fd >= 0) {
    size_t got = 0;
    while (got < 16u) {
      ssize_t n = read(fd, rnd + got, 16u - got);
      if (n <= 0) {
        if (n < 0 && errno == EINTR) continue;
        break;
      }
      got += (size_t)n;
    }
    close(fd);
    if (got == 16u) ok = 1;
  }
#endif
  if (!ok) return 0;
  for (i = 0; i < 16u; i++) {
    out[i * 2u]     = HEX[(rnd[i] >> 4) & 0x0Fu];
    out[i * 2u + 1] = HEX[rnd[i] & 0x0Fu];
  }
  out[32] = '\0';
  return 1;
}

static int ct_eq(const char *a, size_t alen, const char *b, size_t blen) {
  size_t i;
  unsigned char diff = 0;
  if (alen != blen) return 0;
  for (i = 0; i < alen; i++) {
    diff |= (unsigned char)(a[i] ^ b[i]);
  }
  return diff == 0;
}

static int ci_eq_n(const char *a, size_t alen, const char *b) {
  size_t i;
  size_t blen = strlen(b);
  if (alen != blen) return 0;
  for (i = 0; i < alen; i++) {
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
  }
  return 1;
}

static int ci_contains(const char *hay, size_t hlen, const char *needle) {
  size_t nlen = strlen(needle);
  size_t i, j;
  if (nlen == 0) return 1;
  if (nlen > hlen) return 0;
  for (i = 0; i + nlen <= hlen; i++) {
    int ok = 1;
    for (j = 0; j < nlen; j++) {
      if (tolower((unsigned char)hay[i + j]) != tolower((unsigned char)needle[j])) {
        ok = 0;
        break;
      }
    }
    if (ok) return 1;
  }
  return 0;
}

static void set_nonblock_sock(sock_t fd) {
#if defined(_WIN32)
  u_long mode = 1;
  ioctlsocket(fd, FIONBIO, &mode);
#else
  int fl = fcntl(fd, F_GETFL, 0);
  if (fl >= 0) (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
#endif
}

static char *dup_str(const char *s, size_t n) {
  char *p = (char *)malloc(n + 1u);
  if (!p) return NULL;
  if (n > 0) memcpy(p, s, n);
  p[n] = '\0';
  return p;
}

/* ---- SHA-1 (RFC 3174 / RFC 6455 WebSocket Handshake) ------------------- */

static uint32_t rol32(uint32_t v, unsigned n) {
  return (v << n) | (v >> (32u - n));
}

static void sha1_block(uint32_t h[5], const unsigned char blk[64]) {
  uint32_t w[80], a, b, c, d, e, f, k, tmp;
  int i;
  for (i = 0; i < 16; i++) {
    w[i] = ((uint32_t)blk[i * 4] << 24) |
           ((uint32_t)blk[i * 4 + 1] << 16) |
           ((uint32_t)blk[i * 4 + 2] << 8) |
           ((uint32_t)blk[i * 4 + 3]);
  }
  for (i = 16; i < 80; i++) {
    w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  }
  a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
  for (i = 0; i < 80; i++) {
    if (i < 20) {
      f = (b & c) | ((~b) & d);
      k = 0x5A827999u;
    } else if (i < 40) {
      f = b ^ c ^ d;
      k = 0x6ED9EBA1u;
    } else if (i < 60) {
      f = (b & c) | (b & d) | (c & d);
      k = 0x8F1BBCDCu;
    } else {
      f = b ^ c ^ d;
      k = 0xCA62C1D6u;
    }
    tmp = rol32(a, 5) + f + e + k + w[i];
    e = d; d = c; c = rol32(b, 30); b = a; a = tmp;
  }
  h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

static void sha1_compute(const unsigned char *data, size_t len, unsigned char out[20]) {
  uint32_t h[5] = {
    0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u
  };
  unsigned char pad[128];
  size_t full = (len / 64u) * 64u;
  size_t rem = len - full;
  size_t i, pad_len;
  uint64_t bit_len = (uint64_t)len * 8u;

  for (i = 0; i < full; i += 64u) sha1_block(h, data + i);
  memset(pad, 0, sizeof(pad));
  if (rem > 0) memcpy(pad, data + full, rem);
  pad[rem] = 0x80u;
  pad_len = (rem < 56u) ? 64u : 128u;
  for (i = 0; i < 8u; i++) {
    pad[pad_len - 1u - i] = (unsigned char)((bit_len >> (i * 8u)) & 0xFFu);
  }
  sha1_block(h, pad);
  if (pad_len == 128u) sha1_block(h, pad + 64u);
  for (i = 0; i < 5u; i++) {
    out[i * 4u + 0u] = (unsigned char)((h[i] >> 24) & 0xFFu);
    out[i * 4u + 1u] = (unsigned char)((h[i] >> 16) & 0xFFu);
    out[i * 4u + 2u] = (unsigned char)((h[i] >> 8)  & 0xFFu);
    out[i * 4u + 3u] = (unsigned char)(h[i] & 0xFFu);
  }
}

/* ---- Base64 Encode & Decode -------------------------------------------- */

static const char B64_ENC[65] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t b64_encode(const unsigned char *in, size_t len, char *out) {
  size_t i = 0, o = 0;
  while (i + 3u <= len) {
    uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1u] << 8) | in[i + 2u];
    out[o++] = B64_ENC[(v >> 18) & 63u];
    out[o++] = B64_ENC[(v >> 12) & 63u];
    out[o++] = B64_ENC[(v >> 6)  & 63u];
    out[o++] = B64_ENC[v & 63u];
    i += 3u;
  }
  if (i < len) {
    uint32_t v = (uint32_t)in[i] << 16;
    if (i + 1u < len) v |= (uint32_t)in[i + 1u] << 8;
    out[o++] = B64_ENC[(v >> 18) & 63u];
    out[o++] = B64_ENC[(v >> 12) & 63u];
    out[o++] = (i + 1u < len) ? B64_ENC[(v >> 6) & 63u] : '=';
    out[o++] = '=';
  }
  out[o] = '\0';
  return o;
}

static int b64_val(unsigned char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

static unsigned char *b64_decode(const char *s, size_t slen, size_t *out_len) {
  unsigned char *out;
  size_t i = 0, o = 0;
  uint32_t acc = 0;
  int bits = 0;
  out = (unsigned char *)malloc((slen * 3u) / 4u + 4u);
  if (!out) return NULL;
  for (i = 0; i < slen; i++) {
    unsigned char c = (unsigned char)s[i];
    int v;
    if (c == '=' || isspace(c)) continue;
    v = b64_val(c);
    if (v < 0) { free(out); return NULL; }
    acc = (acc << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[o++] = (unsigned char)((acc >> bits) & 0xFFu);
    }
  }
  *out_len = o;
  return out;
}

static void ws_accept_key(const char *key, size_t key_len, char out[32]) {
  static const char MAGIC[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  unsigned char digest[20];
  size_t mlen = sizeof(MAGIC) - 1u;
  unsigned char *buf = (unsigned char *)malloc(key_len + mlen);
  if (!buf) { out[0] = '\0'; return; }
  memcpy(buf, key, key_len);
  memcpy(buf + key_len, MAGIC, mlen);
  sha1_compute(buf, key_len + mlen, digest);
  free(buf);
  b64_encode(digest, 20u, out);
}

/* ---- Named CSP Policies & Prefix Policies ------------------------------ */

typedef struct {
  char *id;
  char *csp;
} Policy;

typedef struct {
  char *prefix;
  char *policy_id;
  int is_public;
} PrefixPolicy;

typedef struct {
  Policy items[WEBSRV_MAX_POLICIES];
  size_t count;
  PrefixPolicy prefixes[WEBSRV_MAX_PREFIX_POL];
  size_t prefix_count;
} PolicyTable;

static void policies_init(PolicyTable *pt) {
  memset(pt, 0, sizeof(*pt));
}

static void policies_free(PolicyTable *pt) {
  size_t i;
  for (i = 0; i < pt->count; i++) {
    free(pt->items[i].id);
    free(pt->items[i].csp);
  }
  for (i = 0; i < pt->prefix_count; i++) {
    free(pt->prefixes[i].prefix);
    free(pt->prefixes[i].policy_id);
  }
  memset(pt, 0, sizeof(*pt));
}

static int valid_policy_id(const char *id, size_t len) {
  size_t i;
  if (!id || len == 0 || len > 64u) return 0;
  for (i = 0; i < len; i++) {
    unsigned char ch = (unsigned char)id[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'))
      return 0;
  }
  return 1;
}

static int valid_csp_value(const char *csp, size_t len) {
  size_t i;
  if (!csp || len == 0 || len > WEBSRV_MAX_CSP_LEN) return 0;
  for (i = 0; i < len; i++) {
    unsigned char ch = (unsigned char)csp[i];
    if (ch < 0x20u || ch > 0x7Eu) return 0;
  }
  return 1;
}

static const char *policies_find(const PolicyTable *pt, const char *id) {
  size_t i;
  if (!id || id[0] == '\0') return NULL;
  for (i = 0; i < pt->count; i++) {
    if (strcmp(pt->items[i].id, id) == 0) return pt->items[i].csp;
  }
  return NULL;
}

static void policies_set(PolicyTable *pt, const char *id, size_t id_len,
                         const char *csp, size_t csp_len) {
  size_t i;
  char *nid, *ncsp;
  if (!valid_policy_id(id, id_len) || !valid_csp_value(csp, csp_len)) return;
  for (i = 0; i < pt->count; i++) {
    if (strlen(pt->items[i].id) == id_len && memcmp(pt->items[i].id, id, id_len) == 0) {
      ncsp = dup_str(csp, csp_len);
      if (!ncsp) return;
      free(pt->items[i].csp);
      pt->items[i].csp = ncsp;
      return;
    }
  }
  if (pt->count >= WEBSRV_MAX_POLICIES) return;
  nid = dup_str(id, id_len);
  ncsp = dup_str(csp, csp_len);
  if (!nid || !ncsp) { free(nid); free(ncsp); return; }
  pt->items[pt->count].id = nid;
  pt->items[pt->count].csp = ncsp;
  pt->count++;
}

static void policies_set_prefix(PolicyTable *pt, const char *prefix, size_t plen,
                                const char *pid, size_t pid_len, int is_public) {
  size_t i;
  char *np, *nid;
  if (!prefix || plen == 0 || plen > 256u || prefix[0] != '/') return;
  if (!valid_policy_id(pid, pid_len)) return;
  for (i = 0; i < plen; i++) {
    unsigned char ch = (unsigned char)prefix[i];
    if (ch <= 0x20u || ch == 0x7Fu) return;
  }
  for (i = 0; i < pt->prefix_count; i++) {
    if (strlen(pt->prefixes[i].prefix) == plen &&
        memcmp(pt->prefixes[i].prefix, prefix, plen) == 0) {
      nid = dup_str(pid, pid_len);
      if (!nid) return;
      free(pt->prefixes[i].policy_id);
      pt->prefixes[i].policy_id = nid;
      pt->prefixes[i].is_public = is_public;
      return;
    }
  }
  if (pt->prefix_count >= WEBSRV_MAX_PREFIX_POL) return;
  np = dup_str(prefix, plen);
  nid = dup_str(pid, pid_len);
  if (!np || !nid) { free(np); free(nid); return; }
  pt->prefixes[pt->prefix_count].prefix = np;
  pt->prefixes[pt->prefix_count].policy_id = nid;
  pt->prefixes[pt->prefix_count].is_public = is_public;
  pt->prefix_count++;
}

static const PrefixPolicy *policies_match_prefix(const PolicyTable *pt, const char *path) {
  const PrefixPolicy *best = NULL;
  size_t best_len = 0;
  size_t i;
  for (i = 0; i < pt->prefix_count; i++) {
    size_t plen = strlen(pt->prefixes[i].prefix);
    if (plen > best_len && strncmp(path, pt->prefixes[i].prefix, plen) == 0) {
      best = &pt->prefixes[i];
      best_len = plen;
    }
  }
  return best;
}

/* ---- Dynamic In-Memory Asset Table (any non-reserved path) ------------- */

typedef struct {
  char *path;
  char *mime;
  char *policy_id;
  int is_public;
  unsigned char *data;
  size_t len;
} Asset;

typedef struct {
  Asset *items;
  size_t count;
  size_t cap;
  size_t total_bytes;
} AssetTable;

static void assets_init(AssetTable *t) {
  t->items = NULL;
  t->count = 0;
  t->cap = 0;
  t->total_bytes = 0;
}

static void assets_free(AssetTable *t) {
  size_t i;
  for (i = 0; i < t->count; i++) {
    free(t->items[i].path);
    free(t->items[i].mime);
    free(t->items[i].policy_id);
    free(t->items[i].data);
  }
  free(t->items);
  t->items = NULL;
  t->count = 0;
  t->cap = 0;
  t->total_bytes = 0;
}

static int valid_asset_path(const char *p) {
  const char *q;
  size_t len = 0;
  if (!p || p[0] != '/') return 0;
  if (strcmp(p, "/ws") == 0 || strcmp(p, "/auth") == 0 || strcmp(p, "/upload") == 0)
    return 0;
  if (strstr(p, "..") != NULL || strchr(p, '\\') != NULL) return 0;
  for (q = p; *q; q++) {
    unsigned char ch = (unsigned char)*q;
    if (ch <= 0x20u || ch == 0x7Fu) return 0;
    if (++len > 512u) return 0;
  }
  return 1;
}

static int valid_mime(const char *m) {
  size_t len = 0;
  const char *q;
  if (!m || m[0] == '\0') return 0;
  for (q = m; *q; q++) {
    unsigned char ch = (unsigned char)*q;
    if (ch <= 0x20u || ch == 0x7Fu) return 0;
    if (++len > 256u) return 0;
  }
  return 1;
}

static const Asset *assets_find(const AssetTable *t, const char *path) {
  size_t i;
  for (i = 0; i < t->count; i++) {
    if (strcmp(t->items[i].path, path) == 0) return &t->items[i];
  }
  return NULL;
}

static void assets_remove(AssetTable *t, const char *path) {
  size_t i;
  for (i = 0; i < t->count; i++) {
    if (strcmp(t->items[i].path, path) == 0) {
      t->total_bytes -= t->items[i].len;
      free(t->items[i].path);
      free(t->items[i].mime);
      free(t->items[i].policy_id);
      free(t->items[i].data);
      if (i + 1u < t->count) {
        t->items[i] = t->items[t->count - 1u];
      }
      t->count--;
      return;
    }
  }
}

static void assets_set(AssetTable *t, const char *path, const char *mime,
                       const char *policy_id, int is_public,
                       unsigned char *data, size_t len) {
  size_t i;
  char *mp, *pp, *polp = NULL;
  if (!valid_asset_path(path) || !valid_mime(mime)) { free(data); return; }
  if (policy_id && policy_id[0] != '\0') {
    if (!valid_policy_id(policy_id, strlen(policy_id))) { free(data); return; }
    polp = dup_str(policy_id, strlen(policy_id));
    if (!polp) { free(data); return; }
  }
  for (i = 0; i < t->count; i++) {
    if (strcmp(t->items[i].path, path) == 0) {
      size_t base_total = t->total_bytes - t->items[i].len;
      if (len > WEBSRV_MAX_ASSET_MEM - base_total) { free(polp); free(data); return; }
      mp = dup_str(mime, strlen(mime));
      if (!mp) { free(polp); free(data); return; }
      free(t->items[i].mime);
      free(t->items[i].policy_id);
      free(t->items[i].data);
      t->items[i].mime = mp;
      t->items[i].policy_id = polp;
      t->items[i].is_public = is_public;
      t->items[i].data = data;
      t->items[i].len = len;
      t->total_bytes = base_total + len;
      return;
    }
  }
  if (len > WEBSRV_MAX_ASSET_MEM - t->total_bytes) { free(polp); free(data); return; }
  if (t->count == t->cap) {
    size_t ncap = t->cap ? t->cap * 2u : 16u;
    Asset *ni = (Asset *)realloc(t->items, ncap * sizeof(Asset));
    if (!ni) { free(polp); free(data); return; }
    t->items = ni;
    t->cap = ncap;
  }
  pp = dup_str(path, strlen(path));
  mp = dup_str(mime, strlen(mime));
  if (!pp || !mp) { free(pp); free(mp); free(polp); free(data); return; }
  t->items[t->count].path = pp;
  t->items[t->count].mime = mp;
  t->items[t->count].policy_id = polp;
  t->items[t->count].is_public = is_public;
  t->items[t->count].data = data;
  t->items[t->count].len = len;
  t->count++;
  t->total_bytes += len;
}

/* ---- Connections & Server State ---------------------------------------- */

typedef struct {
  sock_t fd;
  int cid;
  int is_ws;
  int want_close;
  int64_t last_io_ms;
  Buf inbuf;
  Buf outbuf;
  Buf frag;
  unsigned char frag_op;
  /* Active streaming HTTP POST /upload state (NULL when idle) */
  FILE *upload_fp;
  uint64_t upload_rem;
  uint64_t upload_total;
  char upload_path[1024];
  char upload_name[256];
  char upload_mime[128];
} Conn;

typedef struct {
  const char *root_dir;
  const char *root_policy;
  const char *upload_dir;
  const char *host;
  const char *token;
  char cookie_name[32];
  char cookie_secret[260];
  int reusable_auth;
  int auth_used;
  int port;
  int grace_ms;
  int first_ms;
  int keep_alive;
  uint64_t max_upload_bytes;
  int quit_req;
  int saw_client;
  int idle_sent;
  int64_t started_ms;
  int64_t zero_since_ms;
  int next_cid;
  unsigned long next_upload_seq;
  int ws_count;
  sock_t listen_fd;
  Conn **conns;
  size_t conn_count;
  size_t conn_cap;
  AssetTable assets;
  PolicyTable policies;
  Buf stdin_buf;
  int stdin_eof;
#if defined(_WIN32)
  sock_t stdin_sock;
#endif
} Server;

static void conn_destroy(Conn *c) {
  if (!c) return;
  if (c->upload_fp) {
    fclose(c->upload_fp);
    c->upload_fp = NULL;
    if (c->upload_path[0] != '\0') (void)remove(c->upload_path);
  }
  if (c->fd != INVALID_SOCK) sock_close(c->fd);
  buf_free(&c->inbuf);
  buf_free(&c->outbuf);
  buf_free(&c->frag);
  free(c);
}

static void server_close_conn_at(Server *srv, size_t idx) {
  Conn *c = srv->conns[idx];
  int was_ws = c->is_ws;
  int cid = c->cid;
  conn_destroy(c);
  if (idx + 1u < srv->conn_count) {
    srv->conns[idx] = srv->conns[srv->conn_count - 1u];
  }
  srv->conn_count--;
  if (was_ws) {
    srv->ws_count--;
    if (srv->ws_count < 0) srv->ws_count = 0;
    if (!srv->quit_req && !g_sig_num) {
      printf("CLOSE %d %d\n", cid, srv->ws_count);
      fflush(stdout);
    }
    if (srv->ws_count == 0 && srv->saw_client) {
      srv->zero_since_ms = now_ms();
    }
  }
}

static int ws_queue_frame(Conn *c, unsigned char op, const void *payload, size_t len) {
  unsigned char hdr[10];
  size_t hlen = 2u;
  hdr[0] = (unsigned char)(0x80u | (op & 0x0Fu));
  if (len < 126u) {
    hdr[1] = (unsigned char)len;
  } else if (len <= 0xFFFFu) {
    hdr[1] = 126u;
    hdr[2] = (unsigned char)((len >> 8) & 0xFFu);
    hdr[3] = (unsigned char)(len & 0xFFu);
    hlen = 4u;
  } else {
    uint64_t ulen = (uint64_t)len;
    int i;
    hdr[1] = 127u;
    for (i = 0; i < 8; i++) {
      hdr[2 + i] = (unsigned char)((ulen >> ((7 - i) * 8)) & 0xFFu);
    }
    hlen = 10u;
  }
  if (!buf_append(&c->outbuf, hdr, hlen)) return 0;
  if (len > 0 && !buf_append(&c->outbuf, payload, len)) return 0;
  return 1;
}

static int flush_conn(Conn *c) {
  while (c->outbuf.len > 0) {
#if defined(_WIN32)
    int n = send(c->fd, (const char *)c->outbuf.data,
                 (int)(c->outbuf.len > 65536u ? 65536u : c->outbuf.len), 0);
    if (n > 0) {
      buf_consume(&c->outbuf, (size_t)n);
    } else if (n == SOCKET_ERROR) {
      int err = WSAGetLastError();
      if (err == WSAEWOULDBLOCK) break;
      return 0;
    } else {
      break;
    }
#else
    int flags = 0;
#  ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#  endif
    ssize_t n = send(c->fd, c->outbuf.data, c->outbuf.len, flags);
    if (n > 0) {
      buf_consume(&c->outbuf, (size_t)n);
    } else if (n < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK) break;
      if (errno == EINTR) continue;
      return 0;
    } else {
      break;
    }
#endif
  }
  return 1;
}

static void server_flush_all(Server *srv) {
  size_t i = 0;
  while (i < srv->conn_count) {
    size_t max_out = srv->conns[i]->is_ws ? WEBSRV_MAX_OUTBUF : (WEBSRV_MAX_ASSET_MEM + 1024u * 1024u);
    if (!flush_conn(srv->conns[i]) ||
        srv->conns[i]->outbuf.len > max_out ||
        (srv->conns[i]->want_close && srv->conns[i]->outbuf.len == 0)) {
      server_close_conn_at(srv, i);
    } else {
      i++;
    }
  }
}

/* ---- HTTP Parsing, Security & Static/Asset Serving --------------------- */

static const char *content_type_for(const char *path) {
  const char *dot = strrchr(path, '.');
  if (!dot) return "application/octet-stream";
  dot++;
  if (ci_eq_n(dot, strlen(dot), "html") || ci_eq_n(dot, strlen(dot), "htm"))
    return "text/html; charset=utf-8";
  if (ci_eq_n(dot, strlen(dot), "js") || ci_eq_n(dot, strlen(dot), "mjs"))
    return "application/javascript; charset=utf-8";
  if (ci_eq_n(dot, strlen(dot), "css"))   return "text/css; charset=utf-8";
  if (ci_eq_n(dot, strlen(dot), "json"))  return "application/json; charset=utf-8";
  if (ci_eq_n(dot, strlen(dot), "svg"))   return "image/svg+xml";
  if (ci_eq_n(dot, strlen(dot), "png"))   return "image/png";
  if (ci_eq_n(dot, strlen(dot), "jpg") || ci_eq_n(dot, strlen(dot), "jpeg"))
    return "image/jpeg";
  if (ci_eq_n(dot, strlen(dot), "bmp"))   return "image/bmp";
  if (ci_eq_n(dot, strlen(dot), "gif"))   return "image/gif";
  if (ci_eq_n(dot, strlen(dot), "webp"))  return "image/webp";
  if (ci_eq_n(dot, strlen(dot), "wav"))   return "audio/wav";
  if (ci_eq_n(dot, strlen(dot), "wasm"))  return "application/wasm";
  if (ci_eq_n(dot, strlen(dot), "woff2")) return "font/woff2";
  if (ci_eq_n(dot, strlen(dot), "woff"))  return "font/woff";
  if (ci_eq_n(dot, strlen(dot), "ttf"))   return "font/ttf";
  if (ci_eq_n(dot, strlen(dot), "ico"))   return "image/x-icon";
  if (ci_eq_n(dot, strlen(dot), "txt"))   return "text/plain; charset=utf-8";
  return "application/octet-stream";
}

#define BUF_APPEND_LIT(b, lit) buf_append((b), (lit), sizeof(lit) - 1u)
#define WEBSRV_FALLBACK_CSP "sandbox; default-src 'none'"

static const char *resolve_policy_csp(const PolicyTable *pt, const char *policy_id) {
  const char *csp = policies_find(pt, policy_id);
  return csp ? csp : WEBSRV_FALLBACK_CSP;
}

static void queue_http_error_ex(Conn *c, int code, const char *reason,
                                const char *csp, int is_public) {
  Buf hdr;
  char line[256];
  char body[128];
  int blen = snprintf(body, sizeof(body), "%d %s\n", code, reason);
  int n;
  if (blen < 0) blen = 0;
  if ((size_t)blen >= sizeof(body)) blen = (int)(sizeof(body) - 1u);
  buf_init(&hdr);
  n = snprintf(line, sizeof(line),
    "HTTP/1.1 %d %s\r\n"
    "Content-Type: text/plain; charset=utf-8\r\n"
    "Content-Length: %d\r\n"
    "X-Content-Type-Options: nosniff\r\n"
    "Referrer-Policy: no-referrer\r\n"
    "Cache-Control: no-store\r\n",
    code, reason, blen);
  if (n > 0) buf_append(&hdr, line, (size_t)n);
  if (is_public) {
    BUF_APPEND_LIT(&hdr, "Access-Control-Allow-Origin: *\r\n"
                         "Cross-Origin-Resource-Policy: cross-origin\r\n");
  }
  if (csp && csp[0] != '\0') {
    BUF_APPEND_LIT(&hdr, "Content-Security-Policy: ");
    buf_append(&hdr, csp, strlen(csp));
    BUF_APPEND_LIT(&hdr, "\r\n");
  }
  BUF_APPEND_LIT(&hdr, "Connection: close\r\n\r\n");
  if (hdr.len > 0) buf_append(&c->outbuf, hdr.data, hdr.len);
  if (blen > 0) buf_append(&c->outbuf, body, (size_t)blen);
  buf_free(&hdr);
  c->want_close = 1;
}

static void queue_http_error(Conn *c, int code, const char *reason) {
  queue_http_error_ex(c, code, reason, NULL, 0);
}

static int check_host_header(const Server *srv, const char *host_hdr, size_t hlen) {
  char exp1[128], exp2[128];
  if (!host_hdr || hlen == 0) return 1; /* tolerate HTTP/1.0 without Host */
  if (strcmp(srv->host, "0.0.0.0") == 0) return 1;
  snprintf(exp1, sizeof(exp1), "%s:%d", srv->host, srv->port);
  snprintf(exp2, sizeof(exp2), "localhost:%d", srv->port);
  if (ci_eq_n(host_hdr, hlen, exp1)) return 1;
  if (ci_eq_n(host_hdr, hlen, exp2)) return 1;
  if (strcmp(srv->host, "127.0.0.1") == 0) {
    char exp3[128];
    snprintf(exp3, sizeof(exp3), "[::1]:%d", srv->port);
    if (ci_eq_n(host_hdr, hlen, exp3)) return 1;
  }
  return 0;
}

/* Strictly require a non-empty, non-"null", loopback Origin on /ws and /upload. */
static int check_origin_strict(const Server *srv, const char *orig, size_t olen,
                               const char *host_hdr, size_t hlen) {
  char exp1[160], exp2[160];
  if (!orig || olen == 0) return 0;
  if (ci_eq_n(orig, olen, "null")) return 0;
  if (strcmp(srv->host, "0.0.0.0") == 0) {
    if (!host_hdr || hlen == 0 || hlen > 140u) return 0;
    snprintf(exp1, sizeof(exp1), "http://%.*s", (int)hlen, host_hdr);
    return ci_eq_n(orig, olen, exp1);
  }
  snprintf(exp1, sizeof(exp1), "http://%s:%d", srv->host, srv->port);
  snprintf(exp2, sizeof(exp2), "http://localhost:%d", srv->port);
  if (ci_eq_n(orig, olen, exp1)) return 1;
  if (ci_eq_n(orig, olen, exp2)) return 1;
  if (strcmp(srv->host, "127.0.0.1") == 0) {
    char exp3[160];
    snprintf(exp3, sizeof(exp3), "http://[::1]:%d", srv->port);
    if (ci_eq_n(orig, olen, exp3)) return 1;
  }
  return 0;
}

static int extract_query_param(const char *query, const char *name,
                               const char **val_out, size_t *vlen_out) {
  size_t nlen = strlen(name);
  const char *p = query;
  if (!p) return 0;
  while (*p) {
    const char *amp = strchr(p, '&');
    size_t seg_len = amp ? (size_t)(amp - p) : strlen(p);
    if (seg_len > nlen && strncmp(p, name, nlen) == 0 && p[nlen] == '=') {
      *val_out = p + nlen + 1u;
      *vlen_out = seg_len - nlen - 1u;
      return 1;
    }
    if (!amp) break;
    p = amp + 1u;
  }
  return 0;
}

static int cookie_has_secret(const Server *srv, const char *cookie, size_t clen) {
  size_t nlen = strlen(srv->cookie_name);
  size_t slen = strlen(srv->cookie_secret);
  const char *p, *end;
  if (!cookie || clen == 0 || nlen == 0 || slen == 0) return 0;
  p = cookie;
  end = cookie + clen;
  while (p < end) {
    const char *semi;
    while (p < end && (*p == ' ' || *p == '\t' || *p == ';')) p++;
    semi = (const char *)memchr(p, ';', (size_t)(end - p));
    if (!semi) semi = end;
    if ((size_t)(semi - p) > nlen &&
        memcmp(p, srv->cookie_name, nlen) == 0 &&
        p[nlen] == '=') {
      const char *v = p + nlen + 1u;
      const char *ve = semi;
      while (ve > v && (ve[-1] == ' ' || ve[-1] == '\t')) ve--;
      if (ct_eq(v, (size_t)(ve - v), srv->cookie_secret, slen)) return 1;
    }
    p = (semi < end) ? semi + 1u : end;
  }
  return 0;
}

static int check_auth(const Server *srv, const char *query,
                      const char *cookie, size_t clen) {
  const char *qv = NULL;
  size_t qlen = 0;
  size_t tlen = strlen(srv->token);
  if (tlen == 0) return 0;
  if (cookie_has_secret(srv, cookie, clen)) return 1;
  if (srv->reusable_auth &&
      extract_query_param(query, "t", &qv, &qlen) &&
      ct_eq(qv, qlen, srv->token, tlen)) {
    return 1;
  }
  return 0;
}

static unsigned char *slurp_file(const char *path, size_t *len_out) {
  struct stat st;
  FILE *f;
  unsigned char *buf;
  size_t n;
  *len_out = 0;
  if (stat(path, &st) != 0) return NULL;
  if (!S_ISREG(st.st_mode)) return NULL;
  if (st.st_size < 0 || (uint64_t)st.st_size > WEBSRV_MAX_ASSET_MEM) return NULL;
  f = fopen(path, "rb");
  if (!f) return NULL;
  buf = (unsigned char *)malloc((size_t)st.st_size + 1u);
  if (!buf) { fclose(f); return NULL; }
  n = (st.st_size > 0) ? fread(buf, 1u, (size_t)st.st_size, f) : 0u;
  fclose(f);
  buf[n] = '\0';
  *len_out = n;
  return buf;
}

static int hex_nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static void sanitize_filename(const char *raw, size_t rlen,
                              const char *fallback, char *out, size_t out_cap) {
  size_t i = 0, o = 0;
  if (!out_cap) return;
  if (raw && rlen > 0) {
    while (i < rlen && o + 1u < out_cap) {
      unsigned char ch = (unsigned char)raw[i++];
      if (ch == '%' && i + 1u < rlen) {
        int hi = hex_nibble(raw[i]);
        int lo = hex_nibble(raw[i + 1u]);
        if (hi >= 0 && lo >= 0) {
          ch = (unsigned char)((hi << 4) | lo);
          i += 2u;
        }
      } else if (ch == '+') {
        ch = ' ';
      }
      if (ch == '/' || ch == '\\') { o = 0; continue; }
      if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-') {
        if (o == 0 && ch == '.') continue;
        out[o++] = (char)ch;
      } else if (o > 0 && out[o - 1u] != '_') {
        out[o++] = '_';
      }
    }
  }
  while (o > 0 && (out[o - 1u] == '.' || out[o - 1u] == '_')) o--;
  out[o] = '\0';
  if (o == 0) {
    strncpy(out, fallback, out_cap - 1u);
    out[out_cap - 1u] = '\0';
  }
}

static void json_append_escaped(Buf *b, const char *s) {
  const unsigned char *p = (const unsigned char *)s;
  buf_append(b, "\"", 1u);
  while (*p) {
    unsigned char ch = *p++;
    if (ch == '"' || ch == '\\') {
      char esc[2];
      esc[0] = '\\'; esc[1] = (char)ch;
      buf_append(b, esc, 2u);
    } else if (ch == '\n') { buf_append(b, "\\n", 2u);
    } else if (ch == '\r') { buf_append(b, "\\r", 2u);
    } else if (ch == '\t') { buf_append(b, "\\t", 2u);
    } else if (ch < 0x20u) {
      char u[8];
      int n = snprintf(u, sizeof(u), "\\u%04x", (unsigned)ch);
      if (n > 0) buf_append(b, u, (size_t)n);
    } else {
      buf_append(b, &ch, 1u);
    }
  }
  buf_append(b, "\"", 1u);
}

static void finish_upload(Conn *c) {
  Buf body;
  char hdr[512];
  char num[64];
  int hlen, nlen;
  if (c->upload_fp) {
    int rc = fclose(c->upload_fp);
    c->upload_fp = NULL;
    if (rc != 0) {
      if (c->upload_path[0] != '\0') { (void)remove(c->upload_path); c->upload_path[0] = '\0'; }
      queue_http_error(c, 500, "Upload Flush Failed");
      return;
    }
  }
  buf_init(&body);
  BUF_APPEND_LIT(&body, "{\"ok\":true,\"path\":");
  json_append_escaped(&body, c->upload_path);
  BUF_APPEND_LIT(&body, ",\"name\":");
  json_append_escaped(&body, c->upload_name);
  nlen = snprintf(num, sizeof(num), ",\"size\":%lu,\"type\":", (unsigned long)c->upload_total);
  if (nlen > 0) buf_append(&body, num, (size_t)nlen);
  json_append_escaped(&body, c->upload_mime);
  BUF_APPEND_LIT(&body, "}");

  hlen = snprintf(hdr, sizeof(hdr),
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: application/json; charset=utf-8\r\n"
    "Content-Length: %lu\r\n"
    "X-Content-Type-Options: nosniff\r\n"
    "Referrer-Policy: no-referrer\r\n"
    "Cache-Control: no-store\r\n"
    "Connection: keep-alive\r\n\r\n",
    (unsigned long)body.len);
  if (hlen > 0) buf_append(&c->outbuf, hdr, (size_t)hlen);
  if (body.len > 0) buf_append(&c->outbuf, body.data, body.len);
  buf_free(&body);
  c->upload_path[0] = '\0';
}

static int drain_upload_bytes(Conn *c, const void *data, size_t len, size_t *consumed_out) {
  size_t take = len;
  if ((uint64_t)take > c->upload_rem) take = (size_t)c->upload_rem;
  if (take > 0) {
    if (fwrite(data, 1u, take, c->upload_fp) != take) {
      fclose(c->upload_fp);
      c->upload_fp = NULL;
      if (c->upload_path[0] != '\0') (void)remove(c->upload_path);
      queue_http_error(c, 500, "Upload Write Failed");
      return 0;
    }
    c->upload_rem -= (uint64_t)take;
  }
  *consumed_out = take;
  if (c->upload_rem == 0) {
    finish_upload(c);
  }
  return 1;
}

static const Asset *lookup_asset_for_path(const Server *srv, const char *path_clean) {
  const Asset *as = assets_find(&srv->assets, path_clean);
  if (as) return as;
  {
    size_t plen = strlen(path_clean);
    if (plen > 0 && path_clean[plen - 1u] == '/' && plen + 10u < 600u) {
      char idx_path[640];
      memcpy(idx_path, path_clean, plen);
      memcpy(idx_path + plen, "index.html", 11u);
      as = assets_find(&srv->assets, idx_path);
      if (as) return as;
    }
  }
  return NULL;
}

static void queue_asset_response(const Server *srv, Conn *c, const Asset *as,
                                 const char *path_clean, const char *query,
                                 const char *method) {
  const char *qdl = NULL;
  size_t qdl_len = 0;
  const char *csp = NULL;
  const PrefixPolicy *pp = policies_match_prefix(&srv->policies, path_clean);
  int is_pub = as->is_public || (pp && pp->is_public);
  Buf resp;
  char line[512];
  int n;

  if (as->policy_id && as->policy_id[0] != '\0') {
    csp = resolve_policy_csp(&srv->policies, as->policy_id);
  } else if (pp) {
    csp = resolve_policy_csp(&srv->policies, pp->policy_id);
  }

  buf_init(&resp);
  n = snprintf(line, sizeof(line),
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: %s\r\n"
    "Content-Length: %lu\r\n",
    as->mime, (unsigned long)as->len);
  if (n > 0) buf_append(&resp, line, (size_t)n);

  if (strncmp(path_clean, "/asset/", 7) == 0 &&
      extract_query_param(query, "download", &qdl, &qdl_len) && qdl_len > 0) {
    char safe_def[220];
    char dl_name[220];
    const char *base = strrchr(path_clean, '/');
    const char *def_nm = (base && base[1]) ? (base + 1) : "download.bin";
    sanitize_filename(def_nm, strlen(def_nm), "download.bin", safe_def, sizeof(safe_def));
    if ((qdl_len == 1u && qdl[0] == '1') || ci_eq_n(qdl, qdl_len, "true")) {
      strncpy(dl_name, safe_def, sizeof(dl_name) - 1u);
      dl_name[sizeof(dl_name) - 1u] = '\0';
    } else {
      sanitize_filename(qdl, qdl_len, safe_def, dl_name, sizeof(dl_name));
    }
    n = snprintf(line, sizeof(line),
      "Content-Disposition: attachment; filename=\"%s\"\r\n", dl_name);
    if (n > 0) buf_append(&resp, line, (size_t)n);
  }

  BUF_APPEND_LIT(&resp, "X-Content-Type-Options: nosniff\r\n");
  BUF_APPEND_LIT(&resp, "Referrer-Policy: no-referrer\r\n");
  BUF_APPEND_LIT(&resp, "Cache-Control: no-store\r\n");

  if (is_pub) {
    BUF_APPEND_LIT(&resp, "Access-Control-Allow-Origin: *\r\n");
    BUF_APPEND_LIT(&resp, "Cross-Origin-Resource-Policy: cross-origin\r\n");
  }
  if (csp && csp[0] != '\0') {
    BUF_APPEND_LIT(&resp, "Content-Security-Policy: ");
    buf_append(&resp, csp, strlen(csp));
    BUF_APPEND_LIT(&resp, "\r\n");
  } else if (strncmp(path_clean, "/asset/", 7) == 0) {
    BUF_APPEND_LIT(&resp, "X-Frame-Options: SAMEORIGIN\r\n");
  } else {
    BUF_APPEND_LIT(&resp, "X-Frame-Options: DENY\r\n");
  }
  BUF_APPEND_LIT(&resp, "Connection: keep-alive\r\n\r\n");

  if (resp.len > 0) buf_append(&c->outbuf, resp.data, resp.len);
  if (strcmp(method, "GET") == 0 && as->len > 0) {
    buf_append(&c->outbuf, as->data, as->len);
  }
  buf_free(&resp);
}

/* Forward decl */
static int process_ws(Server *srv, Conn *c);

typedef struct {
  char method[16];
  char path_clean[2048];
  const char *query;
  char wskey[128];
  size_t wskey_len;
  char clen[32];
  char ctype[128];
  int host_ok;
  int origin_ok;
  int cookie_ok;
  int auth_ok;
  int wants_ws;
} HttpHead;

/* Route handler return codes for process_http:
 *   0 = close connection, 1 = return 1 (wait/done), 2 = continue pipelined loop. */
static int parse_http_head(Server *srv, Conn *c, HttpHead *req) {
  unsigned char *sep = NULL;
  size_t i, hdr_len;
  const char *p, *end, *nl;
  char raw_target[2048];
  const char *hdr_host = NULL; size_t hdr_host_len = 0;
  const char *hdr_origin = NULL; size_t hdr_origin_len = 0;
  const char *hdr_cookie = NULL; size_t hdr_cookie_len = 0;
  const char *hdr_upgrade = NULL; size_t hdr_upgrade_len = 0;
  const char *hdr_conn = NULL; size_t hdr_conn_len = 0;
  const char *hdr_wskey = NULL; size_t hdr_wskey_len = 0;
  const char *hdr_clen = NULL; size_t hdr_clen_len = 0;
  const char *hdr_ctype = NULL; size_t hdr_ctype_len = 0;
  char *qmark;

  if (c->inbuf.len >= 4u) {
    for (i = 0; i + 3u < c->inbuf.len; i++) {
      if (c->inbuf.data[i] == '\r' && c->inbuf.data[i + 1u] == '\n' &&
          c->inbuf.data[i + 2u] == '\r' && c->inbuf.data[i + 3u] == '\n') {
        sep = c->inbuf.data + i;
        break;
      }
    }
  }
  if (!sep) {
    if (c->inbuf.len > WEBSRV_MAX_HTTP_HDR) return 0;
    return 1;
  }
  /* Prevent unbounded outbuf growth from pipelined requests. */
  if (c->outbuf.len > WEBSRV_MAX_OUTBUF) return 0;

  hdr_len = (size_t)(sep - c->inbuf.data);
  p = (const char *)c->inbuf.data;
  end = p + hdr_len;

  if (memchr(p, '\0', hdr_len) != NULL) {
    buf_consume(&c->inbuf, hdr_len + 4u);
    queue_http_error(c, 400, "Bad Request");
    return 1;
  }

  nl = (const char *)memchr(p, '\r', (size_t)(end - p));
  if (!nl) nl = end;
  {
    const char *sp1 = (const char *)memchr(p, ' ', (size_t)(nl - p));
    const char *sp2 = sp1 ? (const char *)memchr(sp1 + 1, ' ', (size_t)(nl - (sp1 + 1))) : NULL;
    size_t mlen, tlen;
    if (!sp1 || !sp2) {
      buf_consume(&c->inbuf, hdr_len + 4u);
      queue_http_error(c, 400, "Bad Request");
      return 1;
    }
    mlen = (size_t)(sp1 - p);
    tlen = (size_t)(sp2 - (sp1 + 1));
    if (mlen == 0 || mlen >= sizeof(req->method) || tlen == 0 || tlen >= sizeof(raw_target)) {
      buf_consume(&c->inbuf, hdr_len + 4u);
      queue_http_error(c, 400, "Bad Request");
      return 1;
    }
    memcpy(req->method, p, mlen); req->method[mlen] = '\0';
    memcpy(raw_target, sp1 + 1, tlen); raw_target[tlen] = '\0';
  }

  p = (nl + 2 <= end) ? (nl + 2) : end;
  while (p < end) {
    const char *colon;
    const char *k, *v, *ve;
    size_t klen, vlen;
    nl = (const char *)memchr(p, '\r', (size_t)(end - p));
    if (!nl) nl = end;
    colon = (const char *)memchr(p, ':', (size_t)(nl - p));
    if (colon) {
      k = p;
      klen = (size_t)(colon - p);
      while (klen > 0 && (k[klen - 1] == ' ' || k[klen - 1] == '\t')) klen--;
      v = colon + 1;
      ve = nl;
      while (v < ve && (*v == ' ' || *v == '\t')) v++;
      while (ve > v && (ve[-1] == ' ' || ve[-1] == '\t')) ve--;
      vlen = (size_t)(ve - v);
      if (ci_eq_n(k, klen, "host")) { hdr_host = v; hdr_host_len = vlen; }
      else if (ci_eq_n(k, klen, "origin")) { hdr_origin = v; hdr_origin_len = vlen; }
      else if (ci_eq_n(k, klen, "cookie")) { hdr_cookie = v; hdr_cookie_len = vlen; }
      else if (ci_eq_n(k, klen, "upgrade")) { hdr_upgrade = v; hdr_upgrade_len = vlen; }
      else if (ci_eq_n(k, klen, "connection")) { hdr_conn = v; hdr_conn_len = vlen; }
      else if (ci_eq_n(k, klen, "sec-websocket-key")) { hdr_wskey = v; hdr_wskey_len = vlen; }
      else if (ci_eq_n(k, klen, "content-length")) { hdr_clen = v; hdr_clen_len = vlen; }
      else if (ci_eq_n(k, klen, "content-type")) { hdr_ctype = v; hdr_ctype_len = vlen; }
    }
    p = (nl + 2 <= end) ? (nl + 2) : end;
  }

  req->host_ok = check_host_header(srv, hdr_host, hdr_host_len);
  req->origin_ok = check_origin_strict(srv, hdr_origin, hdr_origin_len, hdr_host, hdr_host_len);
  req->cookie_ok = cookie_has_secret(srv, hdr_cookie, hdr_cookie_len);

  req->wskey_len = 0;
  if (hdr_wskey && hdr_wskey_len > 0 && hdr_wskey_len < sizeof(req->wskey)) {
    memcpy(req->wskey, hdr_wskey, hdr_wskey_len);
    req->wskey[hdr_wskey_len] = '\0';
    req->wskey_len = hdr_wskey_len;
  } else {
    req->wskey[0] = '\0';
  }
  if (hdr_clen && hdr_clen_len > 0 && hdr_clen_len < sizeof(req->clen)) {
    memcpy(req->clen, hdr_clen, hdr_clen_len);
    req->clen[hdr_clen_len] = '\0';
  } else {
    req->clen[0] = '\0';
  }
  if (hdr_ctype && hdr_ctype_len > 0 && hdr_ctype_len < sizeof(req->ctype)) {
    memcpy(req->ctype, hdr_ctype, hdr_ctype_len);
    req->ctype[hdr_ctype_len] = '\0';
  } else {
    strncpy(req->ctype, "application/octet-stream", sizeof(req->ctype) - 1u);
    req->ctype[sizeof(req->ctype) - 1u] = '\0';
  }

  req->wants_ws = (hdr_upgrade && ci_contains(hdr_upgrade, hdr_upgrade_len, "websocket") &&
                   hdr_conn && ci_contains(hdr_conn, hdr_conn_len, "upgrade"));

  strncpy(req->path_clean, raw_target, sizeof(req->path_clean) - 1u);
  req->path_clean[sizeof(req->path_clean) - 1u] = '\0';
  req->query = NULL;
  qmark = strchr(req->path_clean, '?');
  if (qmark) { *qmark = '\0'; req->query = qmark + 1; }

  req->auth_ok = check_auth(srv, req->query, hdr_cookie, hdr_cookie_len);
  buf_consume(&c->inbuf, hdr_len + 4u);
  return 2;
}

/* /auth?t=<token> sets port-scoped HttpOnly SameSite=Strict cookie & redirects to / */
static int handle_http_auth(Server *srv, Conn *c, const HttpHead *req) {
  const char *qv = NULL;
  size_t qlen = 0;
  int tok_match;
  if (strcmp(req->method, "GET") != 0) {
    queue_http_error(c, 405, "Method Not Allowed");
    return 1;
  }
  tok_match = (srv->token[0] == '\0') ||
              (extract_query_param(req->query, "t", &qv, &qlen) &&
               ct_eq(qv, qlen, srv->token, strlen(srv->token)));
  /* Already-authenticated browser re-hitting /auth always succeeds. */
  if (req->cookie_ok) {
    char resp[512];
    int rlen = snprintf(resp, sizeof(resp),
      "HTTP/1.1 302 Found\r\n"
      "Location: /\r\n"
      "Cache-Control: no-store\r\n"
      "Content-Length: 0\r\n"
      "Connection: keep-alive\r\n\r\n");
    if (rlen > 0 && (size_t)rlen < sizeof(resp)) {
      buf_append(&c->outbuf, resp, (size_t)rlen);
    }
    return 2;
  }
  if (!tok_match || (!srv->reusable_auth && srv->auth_used)) {
    queue_http_error(c, 403, "Forbidden");
    return 1;
  }
  srv->auth_used = 1;
  {
    char resp[1024];
    int rlen = snprintf(resp, sizeof(resp),
      "HTTP/1.1 302 Found\r\n"
      "Location: /\r\n"
      "Set-Cookie: %s=%s; HttpOnly; SameSite=Strict; Path=/\r\n"
      "Cache-Control: no-store\r\n"
      "Content-Length: 0\r\n"
      "Connection: keep-alive\r\n\r\n",
      srv->cookie_name, srv->cookie_secret);
    if (rlen > 0 && (size_t)rlen < sizeof(resp)) {
      buf_append(&c->outbuf, resp, (size_t)rlen);
    } else {
      queue_http_error(c, 500, "Header Overflow");
      return 1;
    }
  }
  return 2;
}

static int handle_http_ws_upgrade(Server *srv, Conn *c, const HttpHead *req) {
  char accept[32];
  char resp[512];
  int rlen;
  if (!req->origin_ok) {
    queue_http_error(c, 403, "Forbidden Origin");
    return 1;
  }
  if (req->wskey_len == 0) {
    queue_http_error(c, 400, "Missing Sec-WebSocket-Key");
    return 1;
  }
  ws_accept_key(req->wskey, req->wskey_len, accept);
  rlen = snprintf(resp, sizeof(resp),
    "HTTP/1.1 101 Switching Protocols\r\n"
    "Upgrade: websocket\r\n"
    "Connection: Upgrade\r\n"
    "Sec-WebSocket-Accept: %s\r\n\r\n",
    accept);
  if (rlen > 0 && (size_t)rlen < sizeof(resp)) {
    buf_append(&c->outbuf, resp, (size_t)rlen);
  } else {
    queue_http_error(c, 500, "Header Overflow");
    return 1;
  }
  c->is_ws = 1;
  c->cid = ++srv->next_cid;
  srv->ws_count++;
  srv->saw_client = 1;
  srv->zero_since_ms = 0;
  srv->idle_sent = 0;
  printf("OPEN %d\n", c->cid);
  fflush(stdout);
  return process_ws(srv, c);
}

/* Streaming raw binary file upload: POST /upload?name=<filename> */
static int handle_http_upload(Server *srv, Conn *c, const HttpHead *req) {
  const char *qn = NULL;
  size_t qnlen = 0;
  char *ep = NULL;
  unsigned long long clen_val = 0;
  int tries = 0;
  if (!req->origin_ok) {
    queue_http_error(c, 403, "Forbidden Origin");
    return 1;
  }
  if (!srv->upload_dir || srv->upload_dir[0] == '\0') {
    queue_http_error(c, 403, "Uploads Disabled");
    return 1;
  }
  if (req->clen[0] == '\0' || !isdigit((unsigned char)req->clen[0])) {
    queue_http_error(c, 411, "Length Required");
    return 1;
  }
  clen_val = strtoull(req->clen, &ep, 10);
  if (!ep || *ep != '\0') {
    queue_http_error(c, 400, "Invalid Content-Length");
    return 1;
  }
  if ((uint64_t)clen_val > srv->max_upload_bytes) {
    queue_http_error(c, 413, "Payload Too Large");
    return 1;
  }
  (void)extract_query_param(req->query, "name", &qn, &qnlen);
  sanitize_filename(qn, qnlen, "upload.bin", c->upload_name, sizeof(c->upload_name));
  strncpy(c->upload_mime, req->ctype, sizeof(c->upload_mime) - 1u);
  c->upload_mime[sizeof(c->upload_mime) - 1u] = '\0';
  c->upload_fp = NULL;
  while (tries < 1000) {
    srv->next_upload_seq++;
    if (snprintf(c->upload_path, sizeof(c->upload_path), "%s/up_%lu_%s",
                 srv->upload_dir, srv->next_upload_seq, c->upload_name) >= (int)sizeof(c->upload_path)) {
      c->upload_path[0] = '\0';
      queue_http_error(c, 500, "Upload Path Too Long");
      return 1;
    }
#if defined(_WIN32)
    {
      int ufd = _open(c->upload_path, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _S_IREAD | _S_IWRITE);
      if (ufd >= 0) {
        c->upload_fp = _fdopen(ufd, "wb");
        if (!c->upload_fp) { _close(ufd); (void)remove(c->upload_path); }
        break;
      }
      if (errno != EEXIST) break;
    }
#else
    {
      int ufd = open(c->upload_path, O_CREAT | O_EXCL | O_WRONLY, 0600);
      if (ufd >= 0) {
        c->upload_fp = fdopen(ufd, "wb");
        if (!c->upload_fp) { close(ufd); (void)remove(c->upload_path); }
        break;
      }
      if (errno != EEXIST) break;
    }
#endif
    tries++;
  }
  if (!c->upload_fp) {
    c->upload_path[0] = '\0';
    queue_http_error(c, 500, "Failed To Create Upload File");
    return 1;
  }
  c->upload_total = (uint64_t)clen_val;
  c->upload_rem = (uint64_t)clen_val;
  if (c->upload_rem == 0) {
    finish_upload(c);
    return c->want_close ? 1 : 2;
  }
  if (c->inbuf.len > 0) {
    size_t used = 0;
    if (!drain_upload_bytes(c, c->inbuf.data, c->inbuf.len, &used)) return 1;
    buf_consume(&c->inbuf, used);
  }
  return (c->upload_fp || c->want_close) ? 1 : 2;
}

static int handle_http_static_file(Server *srv, Conn *c, const HttpHead *req) {
  const char *rel = (strcmp(req->path_clean, "/") == 0) ? "/index.html" : req->path_clean;
  char fs_path[4096];
  unsigned char *body;
  size_t blen = 0;
  const char *csp = NULL;
  const PrefixPolicy *pp = policies_match_prefix(&srv->policies, req->path_clean);
  Buf resp;
  char line[512];
  int n;
  if (rel[0] != '/' || strstr(rel, "..") != NULL || strchr(rel, '\\') != NULL) {
    queue_http_error(c, 403, "Forbidden");
    return 1;
  }
  if (snprintf(fs_path, sizeof(fs_path), "%s%s", srv->root_dir, rel) >= (int)sizeof(fs_path)) {
    queue_http_error(c, 414, "URI Too Long");
    return 1;
  }
  body = slurp_file(fs_path, &blen);
  if (!body) {
    if (pp) csp = resolve_policy_csp(&srv->policies, pp->policy_id);
    queue_http_error_ex(c, 404, "Not Found", csp, pp ? pp->is_public : 0);
    return 1;
  }
  if (pp) {
    csp = resolve_policy_csp(&srv->policies, pp->policy_id);
  } else if (srv->root_policy) {
    csp = resolve_policy_csp(&srv->policies, srv->root_policy);
  }

  buf_init(&resp);
  n = snprintf(line, sizeof(line),
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: %s\r\n"
    "Content-Length: %lu\r\n"
    "X-Content-Type-Options: nosniff\r\n"
    "Referrer-Policy: no-referrer\r\n"
    "Cache-Control: no-store\r\n",
    content_type_for(fs_path), (unsigned long)blen);
  if (n > 0) buf_append(&resp, line, (size_t)n);
  if (csp && csp[0] != '\0') {
    BUF_APPEND_LIT(&resp, "Content-Security-Policy: ");
    buf_append(&resp, csp, strlen(csp));
    BUF_APPEND_LIT(&resp, "\r\n");
  } else {
    BUF_APPEND_LIT(&resp, "X-Frame-Options: DENY\r\n");
  }
  BUF_APPEND_LIT(&resp, "Connection: keep-alive\r\n\r\n");
  if (resp.len > 0) buf_append(&c->outbuf, resp.data, resp.len);
  if (strcmp(req->method, "GET") == 0 && blen > 0) {
    buf_append(&c->outbuf, body, blen);
  }
  buf_free(&resp);
  free(body);
  return 2;
}

static int process_http(Server *srv, Conn *c) {
  for (;;) {
    HttpHead req;
    int pr = parse_http_head(srv, c, &req);
    if (pr != 2) return pr;

    if (!req.host_ok) {
      queue_http_error(c, 403, "Forbidden Host");
      return 1;
    }

    if (strcmp(req.path_clean, "/auth") == 0) {
      int ar = handle_http_auth(srv, c, &req);
      if (ar == 2) continue;
      return ar;
    }

    /* Check for public in-memory assets or public prefix (no cookie needed) */
    if (strcmp(req.method, "GET") == 0 || strcmp(req.method, "HEAD") == 0) {
      const Asset *pub_as = lookup_asset_for_path(srv, req.path_clean);
      const PrefixPolicy *pp = policies_match_prefix(&srv->policies, req.path_clean);
      if (pub_as && (pub_as->is_public || (pp && pp->is_public))) {
        queue_asset_response(srv, c, pub_as, req.path_clean, req.query, req.method);
        continue;
      }
      if (!pub_as && pp && pp->is_public) {
        /* Public sandboxed prefix 404 MUST still carry its sandbox CSP (fail-closed)! */
        queue_http_error_ex(c, 404, "Not Found", resolve_policy_csp(&srv->policies, pp->policy_id), 1);
        return 1;
      }
    }

    /* All other routes require session auth. */
    if (!req.auth_ok) {
      queue_http_error(c, 403, "Forbidden");
      return 1;
    }

    if (req.wants_ws && strcmp(req.path_clean, "/ws") == 0) {
      return handle_http_ws_upgrade(srv, c, &req);
    }

    if (strcmp(req.method, "POST") == 0 && strcmp(req.path_clean, "/upload") == 0) {
      int ur = handle_http_upload(srv, c, &req);
      if (ur == 2) continue;
      return ur;
    }

    if (strcmp(req.method, "GET") != 0 && strcmp(req.method, "HEAD") != 0) {
      queue_http_error(c, 405, "Method Not Allowed");
      return 1;
    }

    /* Authenticated in-memory assets (any non-reserved path) */
    {
      const Asset *as = lookup_asset_for_path(srv, req.path_clean);
      if (as) {
        queue_asset_response(srv, c, as, req.path_clean, req.query, req.method);
        continue;
      }
    }

    /* Dynamic /asset/ miss -> 404 (never fall through to disk root_dir) */
    if (strncmp(req.path_clean, "/asset/", 7) == 0) {
      queue_http_error(c, 404, "Not Found");
      return 1;
    }

    /* Static file from root_dir (if configured) */
    if (srv->root_dir && srv->root_dir[0] != '\0') {
      int sr = handle_http_static_file(srv, c, &req);
      if (sr == 2) continue;
      return sr;
    }

    /* Fallback 404 with prefix policy if any */
    {
      const PrefixPolicy *pp = policies_match_prefix(&srv->policies, req.path_clean);
      const char *csp = pp ? resolve_policy_csp(&srv->policies, pp->policy_id) : NULL;
      queue_http_error_ex(c, 404, "Not Found", csp, pp ? pp->is_public : 0);
      return 1;
    }
  }
}

/* ---- RFC 6455 WebSocket Frame Processing ------------------------------- */

static void emit_ws_msg(int cid, const unsigned char *data, size_t len) {
  size_t i;
  printf("MSG %d ", cid);
  for (i = 0; i < len; i++) {
    unsigned char ch = data[i];
    if (ch == '\n' || ch == '\r' || ch == '\0') ch = ' ';
    putchar((int)ch);
  }
  putchar('\n');
  fflush(stdout);
}

static int process_ws(Server *srv, Conn *c) {
  (void)srv;
  for (;;) {
    const unsigned char *p;
    int fin, masked;
    unsigned char opcode;
    uint64_t plen;
    size_t off = 2u;
    unsigned char mask[4];
    unsigned char *payload = NULL;
    size_t i;

    if (c->inbuf.len < 2u) return 1;
    p = c->inbuf.data;
    if ((p[0] & 0x70u) != 0) return 0;
    fin = (p[0] & 0x80u) != 0;
    opcode = (unsigned char)(p[0] & 0x0Fu);
    masked = (p[1] & 0x80u) != 0;
    plen = (uint64_t)(p[1] & 0x7Fu);

    if (plen == 126u) {
      if (c->inbuf.len < off + 2u) return 1;
      plen = ((uint64_t)p[off] << 8) | (uint64_t)p[off + 1u];
      off += 2u;
    } else if (plen == 127u) {
      int k;
      if (c->inbuf.len < off + 8u) return 1;
      plen = 0;
      for (k = 0; k < 8; k++) plen = (plen << 8) | (uint64_t)p[off + (size_t)k];
      off += 8u;
    }

    if (!masked) return 0;
    if (plen > WEBSRV_MAX_WS_FRAME) return 0;
    if (c->inbuf.len < off + 4u + (size_t)plen) return 1;

    memcpy(mask, p + off, 4u);
    off += 4u;

    if (plen > 0) {
      payload = (unsigned char *)malloc((size_t)plen);
      if (!payload) return 0;
      for (i = 0; i < (size_t)plen; i++) {
        payload[i] = (unsigned char)(p[off + i] ^ mask[i & 3u]);
      }
    }
    buf_consume(&c->inbuf, off + (size_t)plen);

    switch (opcode) {
      case WS_OP_TEXT:
      case WS_OP_BINARY:
      case WS_OP_CONT:
        if (opcode == WS_OP_CONT) {
          if (c->frag_op == 0) { free(payload); return 0; }
          if (c->frag.len + (size_t)plen > WEBSRV_MAX_WS_FRAME) { free(payload); return 0; }
          if (plen > 0 && !buf_append(&c->frag, payload, (size_t)plen)) { free(payload); return 0; }
        } else {
          if (c->frag_op != 0) { free(payload); return 0; }
          c->frag.len = 0;
          c->frag_op = opcode;
          if (plen > 0 && !buf_append(&c->frag, payload, (size_t)plen)) { free(payload); return 0; }
        }
        free(payload);
        if (fin) {
          if (c->frag_op == WS_OP_TEXT) {
            emit_ws_msg(c->cid, c->frag.data ? c->frag.data : (const unsigned char *)"", c->frag.len);
          }
          c->frag.len = 0;
          c->frag_op = 0;
        }
        break;
      case WS_OP_PING:
        if (!fin || plen > 125u) { free(payload); return 0; }
        ws_queue_frame(c, WS_OP_PONG, payload ? payload : (const unsigned char *)"", (size_t)plen);
        free(payload);
        break;
      case WS_OP_PONG:
        if (!fin || plen > 125u) { free(payload); return 0; }
        free(payload);
        break;
      case WS_OP_CLOSE:
        if (!fin || plen > 125u) { free(payload); return 0; }
        ws_queue_frame(c, WS_OP_CLOSE, payload ? payload : (const unsigned char *)"", (size_t)plen);
        free(payload);
        c->want_close = 1;
        return 1;
      default:
        free(payload);
        return 0;
    }
  }
}

/* ---- Stdin Command Processing ------------------------------------------ */

static void handle_stdin_line(Server *srv, const char *line, size_t len) {
  while (len > 0 && (line[len - 1u] == '\r' || line[len - 1u] == '\n')) len--;
  if (len == 0) return;

  if ((len == 4u && memcmp(line, "QUIT", 4u) == 0) ||
      (len == 4u && memcmp(line, "STOP", 4u) == 0)) {
    srv->quit_req = 1;
    return;
  }

  if (len > 5u && memcmp(line, "SYNC ", 5u) == 0) {
    printf("SYNCED %.*s\n", (int)(len - 5u), line + 5u);
    fflush(stdout);
    return;
  }

  if (len > 7u && memcmp(line, "POLICY ", 7u) == 0) {
    const char *p = line + 7u;
    const char *end = line + len;
    const char *sp = (const char *)memchr(p, ' ', (size_t)(end - p));
    if (!sp || sp == p || sp + 1 >= end) return;
    policies_set(&srv->policies, p, (size_t)(sp - p), sp + 1, (size_t)(end - (sp + 1)));
    return;
  }

  if (len > 14u && memcmp(line, "PREFIX_POLICY ", 14u) == 0) {
    const char *p = line + 14u;
    const char *end = line + len;
    const char *sp1 = (const char *)memchr(p, ' ', (size_t)(end - p));
    const char *sp2;
    int is_pub = 0;
    const char *pid;
    size_t pid_len;
    if (!sp1 || sp1 == p || sp1 + 1 >= end) return;
    pid = sp1 + 1;
    sp2 = (const char *)memchr(pid, ' ', (size_t)(end - pid));
    if (sp2) {
      pid_len = (size_t)(sp2 - pid);
      if ((size_t)(end - (sp2 + 1)) == 6u && memcmp(sp2 + 1, "public", 6u) == 0) {
        is_pub = 1;
      }
    } else {
      pid_len = (size_t)(end - pid);
    }
    policies_set_prefix(&srv->policies, p, (size_t)(sp1 - p), pid, pid_len, is_pub);
    return;
  }

  if (len > 5u && memcmp(line, "PUSH ", 5u) == 0) {
    const char *payload = line + 5u;
    size_t plen = len - 5u;
    size_t i;
    for (i = 0; i < srv->conn_count; i++) {
      Conn *c = srv->conns[i];
      if (c->is_ws && !c->want_close) {
        ws_queue_frame(c, WS_OP_TEXT, payload, plen);
      }
    }
    return;
  }

  if (len > 5u && memcmp(line, "SEND ", 5u) == 0) {
    const char *p = line + 5u;
    const char *sp = (const char *)memchr(p, ' ', len - 5u);
    int cid;
    size_t i;
    if (!sp) return;
    cid = atoi(p);
    p = sp + 1;
    for (i = 0; i < srv->conn_count; i++) {
      Conn *c = srv->conns[i];
      if (c->is_ws && !c->want_close && c->cid == cid) {
        ws_queue_frame(c, WS_OP_TEXT, p, (size_t)((line + len) - p));
        break;
      }
    }
    return;
  }

  if (len > 6u && memcmp(line, "ASSET ", 6u) == 0) {
    const char *p = line + 6u;
    const char *end = line + len;
    const char *sp1 = (const char *)memchr(p, ' ', (size_t)(end - p));
    const char *sp2;
    char *apath;
    char *mime;
    char pol_id[80];
    int is_pub = 0;
    pol_id[0] = '\0';
    if (!sp1) return;
    apath = dup_str(p, (size_t)(sp1 - p));
    if (!apath) return;
    p = sp1 + 1;
    sp2 = (const char *)memchr(p, ' ', (size_t)(end - p));
    if (!sp2) {
      if ((size_t)(end - p) == 1u && p[0] == '-') assets_remove(&srv->assets, apath);
      free(apath);
      return;
    }
    mime = dup_str(p, (size_t)(sp2 - p));
    if (!mime) { free(apath); return; }
    if (strcmp(mime, "-") == 0) {
      assets_remove(&srv->assets, apath);
      free(mime);
      free(apath);
      return;
    }
    p = sp2 + 1;
    /* Parse optional tokens before <b64>: policy=<id> and/or public (must be followed by space) */
    while (p < end) {
      const char *nsp = (const char *)memchr(p, ' ', (size_t)(end - p));
      size_t tok_len;
      if (!nsp) break;
      tok_len = (size_t)(nsp - p);
      if (tok_len > 7u && memcmp(p, "policy=", 7u) == 0 && tok_len - 7u < sizeof(pol_id)) {
        memcpy(pol_id, p + 7u, tok_len - 7u);
        pol_id[tok_len - 7u] = '\0';
        p = nsp + 1;
      } else if (tok_len == 6u && memcmp(p, "public", 6u) == 0) {
        is_pub = 1;
        p = nsp + 1;
      } else {
        break;
      }
    }
    {
      size_t blen = (size_t)(end - p);
      size_t dlen = 0;
      unsigned char *dec;
      if (blen == 0) {
        dec = (unsigned char *)malloc(1u);
        if (dec) dec[0] = '\0';
      } else {
        dec = b64_decode(p, blen, &dlen);
      }
      if (dec) {
        assets_set(&srv->assets, apath, mime, pol_id[0] ? pol_id : NULL, is_pub, dec, dlen);
      }
    }
    free(mime);
    free(apath);
    return;
  }
}

static void drain_stdin_lines(Server *srv) {
  while (srv->stdin_buf.len > 0) {
    unsigned char *nl = (unsigned char *)memchr(srv->stdin_buf.data, '\n', srv->stdin_buf.len);
    size_t l;
    if (!nl) break;
    l = (size_t)(nl - srv->stdin_buf.data);
    handle_stdin_line(srv, (const char *)srv->stdin_buf.data, l);
    buf_consume(&srv->stdin_buf, l + 1u);
    if (srv->quit_req) break;
  }
}

#if defined(_WIN32)
typedef struct {
  sock_t write_sock;
} WinStdinArgs;

static DWORD WINAPI win_stdin_thread(LPVOID arg) {
  WinStdinArgs *wa = (WinStdinArgs *)arg;
  char tmp[16384];
  for (;;) {
    int n = _read(0, tmp, (unsigned)sizeof(tmp));
    if (n <= 0) break;
    {
      int off = 0;
      while (off < n) {
        int s = send(wa->write_sock, tmp + off, n - off, 0);
        if (s <= 0) { sock_close(wa->write_sock); free(wa); return 0; }
        off += s;
      }
    }
  }
  sock_close(wa->write_sock);
  free(wa);
  return 0;
}

static sock_t win_start_stdin_bridge(void) {
  sock_t srv_fd, cli_fd, acc_fd;
  struct sockaddr_in addr;
  int alen = (int)sizeof(addr);
  WinStdinArgs *wa;
  HANDLE th;

  srv_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (srv_fd == INVALID_SOCK) return INVALID_SOCK;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  if (bind(srv_fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
      getsockname(srv_fd, (struct sockaddr *)&addr, &alen) != 0 ||
      listen(srv_fd, 1) != 0) {
    sock_close(srv_fd);
    return INVALID_SOCK;
  }
  cli_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (cli_fd == INVALID_SOCK ||
      connect(cli_fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
    if (cli_fd != INVALID_SOCK) sock_close(cli_fd);
    sock_close(srv_fd);
    return INVALID_SOCK;
  }
  acc_fd = accept(srv_fd, NULL, NULL);
  sock_close(srv_fd);
  if (acc_fd == INVALID_SOCK) { sock_close(cli_fd); return INVALID_SOCK; }
  set_nonblock_sock(acc_fd);
  wa = (WinStdinArgs *)malloc(sizeof(WinStdinArgs));
  if (!wa) { sock_close(cli_fd); sock_close(acc_fd); return INVALID_SOCK; }
  wa->write_sock = cli_fd;
  th = CreateThread(NULL, 0, win_stdin_thread, wa, 0, NULL);
  if (!th) { sock_close(cli_fd); sock_close(acc_fd); free(wa); return INVALID_SOCK; }
  CloseHandle(th);
  return acc_fd;
}
#endif

static void on_stdin_readable(Server *srv) {
  char tmp[16384];
  for (;;) {
    int got = 0;
#if defined(_WIN32)
    int n = recv(srv->stdin_sock, tmp, (int)sizeof(tmp), 0);
    if (n > 0) {
      got = n;
    } else if (n == 0) {
      srv->stdin_eof = 1;
      break;
    } else {
      if (WSAGetLastError() == WSAEWOULDBLOCK) break;
      srv->stdin_eof = 1;
      break;
    }
#else
    ssize_t n = read(STDIN_FILENO, tmp, sizeof(tmp));
    if (n > 0) {
      got = (int)n;
    } else if (n == 0) {
      srv->stdin_eof = 1;
      break;
    } else {
      if (errno == EAGAIN || errno == EWOULDBLOCK) break;
      if (errno == EINTR) continue;
      srv->stdin_eof = 1;
      break;
    }
#endif
    if (srv->stdin_buf.len + (size_t)got > WEBSRV_MAX_STDIN_LINE) { srv->quit_req = 1; return; }
    if (!buf_append(&srv->stdin_buf, tmp, (size_t)got)) { srv->quit_req = 1; return; }
    drain_stdin_lines(srv);
    if (srv->quit_req) return;
    if ((size_t)got < sizeof(tmp)) break;
  }
  drain_stdin_lines(srv);
  if (srv->stdin_eof) srv->quit_req = 1;
}

/* ---- Accept & Connection Read ------------------------------------------ */

static void accept_conns(Server *srv) {
  for (;;) {
    sock_t fd;
    Conn *c;
    if (srv->conn_count >= WEBSRV_MAX_CONNS) {
      fd = accept(srv->listen_fd, NULL, NULL);
      if (fd == INVALID_SOCK) break;
      sock_close(fd);
      continue;
    }
    fd = accept(srv->listen_fd, NULL, NULL);
    if (fd == INVALID_SOCK) {
#if defined(_WIN32)
      if (WSAGetLastError() == WSAEWOULDBLOCK) break;
#else
      if (errno == EAGAIN || errno == EWOULDBLOCK) break;
      if (errno == EINTR) continue;
      if (errno == EMFILE || errno == ENFILE) break;
#endif
      break;
    }
    set_nonblock_sock(fd);
    c = (Conn *)calloc(1u, sizeof(Conn));
    if (!c) { sock_close(fd); break; }
    c->fd = fd;
    c->last_io_ms = now_ms();
    buf_init(&c->inbuf);
    buf_init(&c->outbuf);
    buf_init(&c->frag);
    if (srv->conn_count == srv->conn_cap) {
      size_t ncap = srv->conn_cap ? srv->conn_cap * 2u : 16u;
      Conn **nc = (Conn **)realloc(srv->conns, ncap * sizeof(Conn *));
      if (!nc) { conn_destroy(c); break; }
      srv->conns = nc;
      srv->conn_cap = ncap;
    }
    srv->conns[srv->conn_count++] = c;
  }
}

static int on_conn_readable(Server *srv, Conn *c) {
  char tmp[32768];
  size_t got = 0;
  int eof = 0;
  /* Do ONE recv per poll wakeup so HTTP uploads open upload_fp immediately and no peer starves. */
#if defined(_WIN32)
  {
    int n = recv(c->fd, tmp, (int)sizeof(tmp), 0);
    if (n > 0) got = (size_t)n;
    else if (n == 0) eof = 1;
    else if (WSAGetLastError() != WSAEWOULDBLOCK) return 0;
  }
#else
  for (;;) {
    ssize_t n = recv(c->fd, tmp, sizeof(tmp), 0);
    if (n > 0) { got = (size_t)n; break; }
    if (n == 0) { eof = 1; break; }
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
    return 0;
  }
#endif
  if (got > 0) {
    if (c->upload_fp) {
      size_t used = 0;
      if (!drain_upload_bytes(c, tmp, got, &used)) return 1;
      if (used < got) {
        size_t rem = got - used;
        if (c->inbuf.len + rem > WEBSRV_MAX_INBUF) return 0;
        if (!buf_append(&c->inbuf, tmp + used, rem)) return 0;
      }
    } else {
      if (c->inbuf.len + got > WEBSRV_MAX_INBUF) return 0;
      if (!buf_append(&c->inbuf, tmp, got)) return 0;
    }
  }
  if (!c->upload_fp && c->inbuf.len > 0) {
    if (!(c->is_ws ? process_ws(srv, c) : process_http(srv, c))) return 0;
  }
  if (eof) {
    if (c->upload_fp) return 0;
    if (c->outbuf.len > 0) {
      c->want_close = 1;
      return 1;
    }
    return 0;
  }
  return 1;
}

/* ---- Portable Background Detach Mode (--detach) ------------------------ */

static void dump_file_to_stderr(const char *path) {
  FILE *f = fopen(path, "rb");
  char buf[4096];
  size_t total = 0, n;
  if (!f) return;
  while (total < 65536u && (n = fread(buf, 1u, sizeof(buf), f)) > 0) {
    (void)fwrite(buf, 1u, n, stderr);
    total += n;
  }
  fclose(f);
  fflush(stderr);
}

static int try_read_ready_file(const char *path, char *out, size_t out_cap) {
  struct stat st;
  FILE *f;
  size_t n;
  if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return 0;
  f = fopen(path, "rb");
  if (!f) return 0;
  n = fread(out, 1u, out_cap - 1u, f);
  fclose(f);
  out[n] = '\0';
  return n > 0;
}

static int emit_ready_if_present(const char *ready_file, char *ready_buf, size_t ready_cap) {
  size_t rlen;
  if (!try_read_ready_file(ready_file, ready_buf, ready_cap)) return 0;
  (void)remove(ready_file);
  fputs(ready_buf, stdout);
  rlen = strlen(ready_buf);
  if (rlen == 0 || ready_buf[rlen - 1u] != '\n') putchar('\n');
  fflush(stdout);
  return 1;
}

#if !defined(_WIN32)
static void kill_detach_child_group(pid_t pid) {
  int st = 0;
  int reaped = 0;
  int64_t kdl = now_ms() + 35;
  if (kill(-pid, SIGTERM) < 0) (void)kill(pid, SIGTERM);
  while (now_ms() < kdl) {
    if (waitpid(pid, &st, WNOHANG) == pid) { reaped = 1; break; }
    { struct timespec ts; ts.tv_sec = 0; ts.tv_nsec = 5000000L; nanosleep(&ts, NULL); }
  }
  (void)kill(-pid, SIGKILL);
  if (!reaped) {
    (void)kill(pid, SIGKILL);
    (void)waitpid(pid, &st, 0);
  }
}
#endif

static int run_detach_mode(int argc, char **argv) {
  const char *ready_file = NULL;
  const char *log_file = NULL;
  int timeout_ms = 30000;
  int no_wait = 0;
  int cmd_idx = -1;
  int i;
  char ready_buf[4096];

  for (i = 2; i < argc; i++) {
    if (strcmp(argv[i], "--") == 0) {
      cmd_idx = i + 1;
      break;
    } else if (strcmp(argv[i], "--ready-file") == 0 && i + 1 < argc) {
      ready_file = argv[++i];
    } else if (strcmp(argv[i], "--log") == 0 && i + 1 < argc) {
      log_file = argv[++i];
    } else if (strcmp(argv[i], "--no-wait") == 0) {
      no_wait = 1;
    } else if (strcmp(argv[i], "--timeout-ms") == 0 && i + 1 < argc) {
      timeout_ms = atoi(argv[++i]);
      if (timeout_ms < 500) timeout_ms = 500;
      if (timeout_ms > 300000) timeout_ms = 300000;
    } else {
      fprintf(stderr, "websrv --detach: unknown arg '%s'\n", argv[i]);
      return 2;
    }
  }
  if ((!no_wait && !ready_file) || !log_file || cmd_idx < 0 || cmd_idx >= argc) {
    fprintf(stderr, "usage: websrv --detach [--ready-file <path> | --no-wait] --log <path> [--timeout-ms 30000] -- <cmd> [args...]\n");
    return 2;
  }

  if (ready_file) (void)remove(ready_file);

#if defined(_WIN32)
  {
    SECURITY_ATTRIBUTES sa;
    HANDLE hNull, hLog;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    Buf cmdline;
    int64_t deadline = now_ms() + (int64_t)timeout_ms;
    DWORD exit_code = 1;
    int j;

    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    hNull = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    hLog = CreateFileA(log_file, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hNull == INVALID_HANDLE_VALUE || hLog == INVALID_HANDLE_VALUE) {
      if (hNull != INVALID_HANDLE_VALUE) CloseHandle(hNull);
      if (hLog != INVALID_HANDLE_VALUE) CloseHandle(hLog);
      fprintf(stderr, "websrv --detach: failed to open log/NUL\n");
      return 1;
    }

    buf_init(&cmdline);
    for (j = cmd_idx; j < argc; j++) {
      const char *s = argv[j];
      size_t bs = 0;
      if (j > cmd_idx) buf_append(&cmdline, " ", 1u);
      buf_append(&cmdline, "\"", 1u);
      while (*s) {
        if (*s == '\\') {
          bs++;
        } else if (*s == '"') {
          size_t k;
          for (k = 0; k < bs * 2u + 1u; k++) buf_append(&cmdline, "\\", 1u);
          buf_append(&cmdline, "\"", 1u);
          bs = 0;
        } else {
          size_t k;
          for (k = 0; k < bs; k++) buf_append(&cmdline, "\\", 1u);
          bs = 0;
          buf_append(&cmdline, s, 1u);
        }
        s++;
      }
      {
        size_t k;
        for (k = 0; k < bs * 2u; k++) buf_append(&cmdline, "\\", 1u);
      }
      buf_append(&cmdline, "\"", 1u);
    }

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = hNull;
    si.hStdOutput = hLog;
    si.hStdError = hLog;
    memset(&pi, 0, sizeof(pi));

    if (!CreateProcessA(NULL, (LPSTR)cmdline.data, NULL, NULL, TRUE,
                        DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW,
                        NULL, NULL, &si, &pi)) {
      buf_free(&cmdline);
      CloseHandle(hNull);
      CloseHandle(hLog);
      fprintf(stderr, "websrv --detach: CreateProcess failed\n");
      return 1;
    }
    buf_free(&cmdline);
    CloseHandle(hNull);
    CloseHandle(hLog);
    CloseHandle(pi.hThread);

    if (no_wait) {
      printf("PID %lu\n", (unsigned long)pi.dwProcessId);
      fflush(stdout);
      CloseHandle(pi.hProcess);
      return 0;
    }

    for (;;) {
      DWORD wr;
      if (emit_ready_if_present(ready_file, ready_buf, sizeof(ready_buf))) {
        CloseHandle(pi.hProcess);
        return 0;
      }
      wr = WaitForSingleObject(pi.hProcess, 5);
      if (wr == WAIT_OBJECT_0) {
        if (emit_ready_if_present(ready_file, ready_buf, sizeof(ready_buf))) {
          CloseHandle(pi.hProcess);
          return 0;
        }
        GetExitCodeProcess(pi.hProcess, &exit_code);
        CloseHandle(pi.hProcess);
        dump_file_to_stderr(log_file);
        (void)remove(log_file);
        return (int)exit_code;
      }
      if (now_ms() >= deadline) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 50);
        CloseHandle(pi.hProcess);
        (void)remove(ready_file);
        dump_file_to_stderr(log_file);
        fprintf(stderr, "websrv --detach: timed out waiting for app startup\n");
        return 1;
      }
    }
  }
#else
  {
    pid_t pid;
    int64_t deadline = now_ms() + (int64_t)timeout_ms;

    signal(SIGPIPE, SIG_IGN);
    if (!init_sig_wake(1)) {
      perror("websrv --detach: pipe");
      return 1;
    }

    pid = fork();
    if (pid < 0) {
      perror("websrv --detach: fork");
      cleanup_sig_wake();
      return 1;
    }
    if (pid == 0) {
      int devnull, logfd;
      signal(SIGINT, SIG_DFL);
      signal(SIGTERM, SIG_DFL);
      signal(SIGCHLD, SIG_DFL);
      signal(SIGPIPE, SIG_DFL);
      cleanup_sig_wake();
      (void)setsid();
      devnull = open("/dev/null", O_RDONLY);
      if (devnull >= 0) {
        if (devnull != STDIN_FILENO) { (void)dup2(devnull, STDIN_FILENO); close(devnull); }
      }
      logfd = open(log_file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
      if (logfd < 0) _exit(126);
      (void)dup2(logfd, STDOUT_FILENO);
      (void)dup2(logfd, STDERR_FILENO);
      if (logfd != STDOUT_FILENO && logfd != STDERR_FILENO) close(logfd);
      execvp(argv[cmd_idx], &argv[cmd_idx]);
      perror("websrv --detach: execvp");
      _exit(127);
    }

    if (no_wait) {
      printf("PID %ld\n", (long)pid);
      fflush(stdout);
      cleanup_sig_wake();
      return 0;
    }

    for (;;) {
      int st = 0;
      pid_t w;
      pollfd_t pfd;

      /* Always check SIGINT/SIGTERM before READY so Ctrl-C never reports success! */
      if (g_sig_num) {
        int sn = (int)g_sig_num;
        kill_detach_child_group(pid);
        (void)remove(ready_file);
        cleanup_sig_wake();
        return 128 + sn;
      }

      if (emit_ready_if_present(ready_file, ready_buf, sizeof(ready_buf))) {
        cleanup_sig_wake();
        return 0;
      }

      w = waitpid(pid, &st, WNOHANG);
      if (w == pid) {
        if (emit_ready_if_present(ready_file, ready_buf, sizeof(ready_buf))) {
          cleanup_sig_wake();
          return 0;
        }
        (void)kill(-pid, SIGTERM);
        (void)kill(-pid, SIGKILL);
        dump_file_to_stderr(log_file);
        (void)remove(log_file);
        (void)remove(ready_file);
        cleanup_sig_wake();
        if (WIFEXITED(st)) return WEXITSTATUS(st);
        if (WIFSIGNALED(st)) return 128 + WTERMSIG(st);
        return 1;
      }

      if (now_ms() >= deadline) {
        kill_detach_child_group(pid);
        dump_file_to_stderr(log_file);
        fprintf(stderr, "websrv --detach: timed out waiting for app startup\n");
        (void)remove(ready_file);
        cleanup_sig_wake();
        return 1;
      }

      pfd.fd = g_sig_pipe[0];
      pfd.events = POLLIN;
      pfd.revents = 0;
      (void)poll(&pfd, 1u, 5);
      if (pfd.revents & POLLIN) drain_sig_pipe();
    }
  }
#endif
}

/* ---- Main Event Loop --------------------------------------------------- */

static void server_reap_idle_http(Server *srv) {
  int64_t tnow = now_ms();
  size_t ci = srv->conn_count;
  while (ci > 0) {
    Conn *cc = srv->conns[--ci];
    if (!cc->is_ws && cc->last_io_ms > 0 && (tnow - cc->last_io_ms) >= WEBSRV_HTTP_IDLE_MS) {
      server_close_conn_at(srv, ci);
    }
  }
}

static int run_server(Server *srv) {
  struct sockaddr_in addr;
  int yes = 1;
  size_t i;
#if defined(_WIN32)
  int alen = (int)sizeof(addr);
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    fprintf(stderr, "websrv: WSAStartup failed\n");
    return 1;
  }
  init_sig_wake();
#else
  socklen_t alen = (socklen_t)sizeof(addr);
  signal(SIGPIPE, SIG_IGN);
  (void)init_sig_wake(0);
  {
    int fl = fcntl(STDIN_FILENO, F_GETFL, 0);
    if (fl >= 0) (void)fcntl(STDIN_FILENO, F_SETFL, fl | O_NONBLOCK);
  }
#endif

  srv->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (srv->listen_fd == INVALID_SOCK) {
    perror("websrv: socket");
    cleanup_sig_wake();
    return 1;
  }
#if defined(_WIN32) && defined(SO_EXCLUSIVEADDRUSE)
  (void)setsockopt(srv->listen_fd, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&yes, sizeof(yes));
#else
  (void)setsockopt(srv->listen_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof(yes));
#endif

  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons((uint16_t)srv->port);
  if (inet_pton(AF_INET, srv->host, &addr.sin_addr) != 1) {
    fprintf(stderr, "websrv: invalid host '%s'\n", srv->host);
    sock_close(srv->listen_fd);
    cleanup_sig_wake();
    return 1;
  }
  if (bind(srv->listen_fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
    perror("websrv: bind");
    sock_close(srv->listen_fd);
    cleanup_sig_wake();
    return 1;
  }
  if (getsockname(srv->listen_fd, (struct sockaddr *)&addr, &alen) != 0) {
    perror("websrv: getsockname");
    sock_close(srv->listen_fd);
    cleanup_sig_wake();
    return 1;
  }
  srv->port = (int)ntohs(addr.sin_port);
  snprintf(srv->cookie_name, sizeof(srv->cookie_name), "shimu_%d", srv->port);
  if (srv->reusable_auth) {
    strncpy(srv->cookie_secret, srv->token, sizeof(srv->cookie_secret) - 1u);
    srv->cookie_secret[sizeof(srv->cookie_secret) - 1u] = '\0';
  } else {
    if (!gen_random_hex16(srv->cookie_secret)) {
      fprintf(stderr, "websrv: OS CSPRNG unavailable\n");
      sock_close(srv->listen_fd);
      cleanup_sig_wake();
      return 1;
    }
  }

  if (listen(srv->listen_fd, 32) != 0) {
    perror("websrv: listen");
    sock_close(srv->listen_fd);
    cleanup_sig_wake();
    return 1;
  }
  set_nonblock_sock(srv->listen_fd);

#if defined(_WIN32)
  srv->stdin_sock = win_start_stdin_bridge();
  if (srv->stdin_sock == INVALID_SOCK) {
    fprintf(stderr, "websrv: failed to start stdin bridge\n");
    sock_close(srv->listen_fd);
    cleanup_sig_wake();
    return 1;
  }
#endif

  srv->started_ms = now_ms();
  printf("READY %d\n", srv->port);
  fflush(stdout);

  while (!srv->quit_req && !g_sig_num) {
    size_t base_fds = 2u;
#if defined(_WIN32)
    int has_wake = (g_win_wake_rx != INVALID_SOCK);
#else
    int has_wake = (g_sig_pipe[0] >= 0);
#endif
    size_t nfds;
    pollfd_t *pfds;
    int timeout = -1;
    int rc;

    if (has_wake) base_fds = 3u;
    nfds = base_fds + srv->conn_count;
    pfds = (pollfd_t *)malloc(nfds * sizeof(pollfd_t));
    if (!pfds) break;

    pfds[0].fd = srv->listen_fd;
    pfds[0].events = POLLIN;
    pfds[0].revents = 0;

#if defined(_WIN32)
    pfds[1].fd = srv->stdin_sock;
#else
    pfds[1].fd = STDIN_FILENO;
#endif
    pfds[1].events = POLLIN;
    pfds[1].revents = 0;

    if (has_wake) {
#if defined(_WIN32)
      pfds[2].fd = g_win_wake_rx;
#else
      pfds[2].fd = g_sig_pipe[0];
#endif
      pfds[2].events = POLLIN;
      pfds[2].revents = 0;
    }

    for (i = 0; i < srv->conn_count; i++) {
      short ev = 0;
      if (!srv->conns[i]->want_close) ev |= POLLIN;
      if (srv->conns[i]->outbuf.len > 0) ev |= POLLOUT;
      pfds[base_fds + i].fd = srv->conns[i]->fd;
      pfds[base_fds + i].events = ev;
      pfds[base_fds + i].revents = 0;
    }

    if (!srv->keep_alive && !srv->idle_sent) {
      if (srv->saw_client && srv->ws_count == 0) {
        int64_t elapsed = now_ms() - srv->zero_since_ms;
        int64_t rem = (int64_t)srv->grace_ms - elapsed;
        timeout = (rem <= 0) ? 0 : (rem > 1000 ? 1000 : (int)rem);
      } else if (!srv->saw_client && srv->first_ms > 0) {
        int64_t elapsed = now_ms() - srv->started_ms;
        int64_t rem = (int64_t)srv->first_ms - elapsed;
        timeout = (rem <= 0) ? 0 : (rem > 1000 ? 1000 : (int)rem);
      }
    }

    if ((srv->ws_count < 0 || srv->conn_count > (size_t)srv->ws_count) && (timeout < 0 || timeout > 5000)) {
      timeout = 5000;
    }

    rc = poll_fn(pfds, (unsigned long)nfds, timeout);
    if (rc < 0) {
      free(pfds);
#if !defined(_WIN32)
      if (errno == EINTR) continue;
#endif
      break;
    }

    if (g_sig_num) {
      free(pfds);
      break;
    }
    if (has_wake && (pfds[2].revents & POLLIN)) {
#if !defined(_WIN32)
      drain_sig_pipe();
#endif
      if (g_sig_num) { free(pfds); break; }
    }

    {
      int listen_ready = (pfds[0].revents & POLLIN) != 0;
      if (pfds[1].revents & (POLLIN | POLLHUP | POLLERR)) on_stdin_readable(srv);

      /* Dispatch existing sockets BEFORE closing/accepting so newly accepted FDs never match stale pfds slots,
       * and a request arriving right at the 30s idle boundary is still served cleanly. */
      for (i = base_fds; i < nfds && !srv->quit_req && !g_sig_num; i++) {
        short rev = pfds[i].revents;
        sock_t fd = pfds[i].fd;
        size_t j;
        if (rev == 0) continue;
        for (j = 0; j < srv->conn_count; j++) {
          if (srv->conns[j]->fd == fd) {
            Conn *c = srv->conns[j];
            if (rev & (POLLERR | POLLNVAL)) {
              server_close_conn_at(srv, j);
            } else {
              int alive = 1;
              if (!c->want_close && (rev & (POLLIN | POLLHUP))) { c->last_io_ms = now_ms(); alive = on_conn_readable(srv, c); }
              if (alive && (rev & POLLOUT)) { c->last_io_ms = now_ms(); alive = flush_conn(c); }
              if (!alive || (c->want_close && c->outbuf.len == 0)) {
                server_close_conn_at(srv, j);
              }
            }
            break;
          }
        }
      }

      free(pfds);
      server_flush_all(srv);

      /* Reap idle non-WebSocket HTTP connections BEFORE accept_conns() so expired slots never block fresh requests */
      server_reap_idle_http(srv);

      if (listen_ready && !srv->quit_req && !g_sig_num) accept_conns(srv);
    }

    if (!srv->keep_alive && !srv->idle_sent && !srv->quit_req && !g_sig_num) {
      if (srv->saw_client && srv->ws_count == 0) {
        if (now_ms() - srv->zero_since_ms >= (int64_t)srv->grace_ms) {
          srv->idle_sent = 1;
          printf("IDLE\n");
          fflush(stdout);
        }
      } else if (!srv->saw_client && srv->first_ms > 0) {
        if (now_ms() - srv->started_ms >= (int64_t)srv->first_ms) {
          srv->idle_sent = 1;
          printf("IDLE\n");
          fflush(stdout);
        }
      }
    }
  }

  /* Fast graceful WS close: queue one CLOSE frame per tab, flush once non-blocking, then exit. */
  for (i = 0; i < srv->conn_count; i++) {
    Conn *c = srv->conns[i];
    if (c->is_ws && !c->want_close) {
      unsigned char code[2] = { 0x03u, 0xE9u }; /* 1001 Going Away */
      (void)ws_queue_frame(c, WS_OP_CLOSE, code, 2u);
      (void)flush_conn(c);
    }
  }

  while (srv->conn_count > 0) server_close_conn_at(srv, srv->conn_count - 1u);
  free(srv->conns);
  assets_free(&srv->assets);
  policies_free(&srv->policies);
  buf_free(&srv->stdin_buf);
  sock_close(srv->listen_fd);
  cleanup_sig_wake();
#if defined(_WIN32)
  if (srv->stdin_sock != INVALID_SOCK) sock_close(srv->stdin_sock);
  WSACleanup();
#endif
  return g_sig_num ? (128 + (int)g_sig_num) : 0;
}

int main(int argc, char **argv) {
  Server srv;
  int i;

  if (argc >= 2 && strcmp(argv[1], "--detach") == 0) {
    return run_detach_mode(argc, argv);
  }

  memset(&srv, 0, sizeof(srv));
  srv.host = "127.0.0.1";
  srv.port = 0;
  srv.grace_ms = 2000;
  srv.first_ms = 0;
  srv.max_upload_bytes = 64u * 1024u * 1024u;
  srv.listen_fd = INVALID_SOCK;
  assets_init(&srv.assets);
  policies_init(&srv.policies);
  buf_init(&srv.stdin_buf);
#if defined(_WIN32)
  srv.stdin_sock = INVALID_SOCK;
#endif

  int token_stdin = 0;
  char stdin_tok_buf[300];
  stdin_tok_buf[0] = '\0';

  for (i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
      srv.root_dir = argv[++i];
    } else if (strcmp(argv[i], "--root-policy") == 0 && i + 1 < argc) {
      srv.root_policy = argv[++i];
    } else if (strcmp(argv[i], "--upload-dir") == 0 && i + 1 < argc) {
      srv.upload_dir = argv[++i];
    } else if (strcmp(argv[i], "--max-upload-mb") == 0 && i + 1 < argc) {
      long mb = atol(argv[++i]);
      if (mb < 1) mb = 1;
      if (mb > 1024) mb = 1024;
      srv.max_upload_bytes = (uint64_t)mb * 1024u * 1024u;
    } else if (strcmp(argv[i], "--token") == 0 && i + 1 < argc) {
      srv.token = argv[++i];
    } else if (strcmp(argv[i], "--token-stdin") == 0) {
      token_stdin = 1;
    } else if (strcmp(argv[i], "--reusable-auth") == 0) {
      srv.reusable_auth = 1;
    } else if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) {
      srv.host = argv[++i];
    } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
      srv.port = atoi(argv[++i]);
    } else if (strcmp(argv[i], "--grace-ms") == 0 && i + 1 < argc) {
      srv.grace_ms = atoi(argv[++i]);
      if (srv.grace_ms < 0) srv.grace_ms = 0;
    } else if (strcmp(argv[i], "--first-ms") == 0 && i + 1 < argc) {
      srv.first_ms = atoi(argv[++i]);
      if (srv.first_ms < 0) srv.first_ms = 0;
    } else if (strcmp(argv[i], "--keep-alive") == 0) {
      srv.keep_alive = 1;
    } else {
      fprintf(stderr, "websrv: unknown arg '%s'\n", argv[i]);
      return 2;
    }
  }

  if (token_stdin) {
    /* Read first line unbuffered ("TOKEN <tok>\n" or "<tok>\n") so stdio never reads ahead of STDIN_FILENO. */
    size_t pos = 0;
    for (;;) {
      char cbyte = 0;
#if defined(_WIN32)
      int nr = _read(0, &cbyte, 1u);
#else
      ssize_t nr = read(STDIN_FILENO, &cbyte, 1u);
      if (nr < 0 && errno == EINTR) continue;
#endif
      if (nr <= 0) break;
      if (cbyte == '\n') break;
      if (cbyte == '\r') continue;
      if (pos + 1u < sizeof(stdin_tok_buf)) stdin_tok_buf[pos++] = cbyte;
    }
    stdin_tok_buf[pos] = '\0';
    if (pos > 6u && memcmp(stdin_tok_buf, "TOKEN ", 6u) == 0) {
      srv.token = stdin_tok_buf + 6u;
    } else if (pos > 0) {
      srv.token = stdin_tok_buf;
    }
  }

  if (!srv.token || !*srv.token) {
    fprintf(stderr,
      "usage: websrv (--token <tok> | --token-stdin) [--root <web_dir>] [--root-policy <id>] [--upload-dir <dir>]\n"
      "              [--max-upload-mb 64] [--host 127.0.0.1] [--port 0] [--grace-ms 2000] [--first-ms 0]\n"
      "              [--keep-alive] [--reusable-auth]\n"
      "       websrv --detach --log <path> [--ready-file <path> | --no-wait] [--timeout-ms 30000] -- <cmd> [args...]\n");
    return 2;
  }
  {
    const char *tp;
    size_t tlen = 0;
    for (tp = srv.token; *tp; tp++) {
      unsigned char ch = (unsigned char)*tp;
      if (ch <= 0x20u || ch == 0x7Fu || ch == ';' || ch == '"' || ch == '\'' || ++tlen > 256u) {
        fprintf(stderr, "websrv: invalid token characters or length\n");
        return 2;
      }
    }
  }

  return run_server(&srv);
}
