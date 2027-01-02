/* @doc-c-module C99 Multi-OS Native Windowing & Input | Zero-library raw Wayland (wl_shm + xdg_shell + wl_seat/pointer/keyboard), raw X11 (+ .Xauthority + PutImage), macOS Cocoa/AppKit (pure C99 dlopen + objc_msgSend), Windows Win32 GDI, localhost Web canvas, 24-bit ANSI TTY + SGR mouse, and headless backends. */
/* ---- Gary Oldman "EVERYONE!" Cross-Platform Display & Input Layer -------- */

enum {
  GFX_BK_NONE     = 0,
  GFX_BK_HEADLESS = 1,
  GFX_BK_TTY      = 2,
  GFX_BK_WEB      = 3,
  GFX_BK_X11      = 4,
  GFX_BK_WAYLAND  = 5,
  GFX_BK_COCOA    = 6,
  GFX_BK_WIN32    = 7,
  GFX_BK_BROWSER  = 8
};

typedef struct {
  int used;
  int id;
  int backend;
  int w;
  int h;
  int scale;
  int drag_h;
  int close_right_w;
  char title[256];

  /* Event ring buffer */
  GfxEvent evq[GFX_EVQ_CAP];
  uz ev_h;
  uz ev_t;

  /* Shared pointer / modifier state */
  int mx;
  int my;
  int mbuttons;
  int mod_ctrl;
  int mod_alt;
  int mod_shift;

  /* Last presented frame (headless / web / resize redraw) */
  u32 *last_px;
  int last_w;
  int last_h;
  u8 *last_bmp;
  uz last_bmp_len;
  u32 frame_seq;

  /* TTY backend state */
  int tty_active;
  int tty_draw_w;
  int tty_draw_h;

#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
  /* Web localhost HTTP server state */
  int web_lfd;
  int web_port;
  char web_url[128];

  /* Raw X11 wire protocol state */
  int x11_fd;
  u32 x11_rid_base;
  u32 x11_root;
  u32 x11_wid;
  u32 x11_gc;
  u32 x11_atom_proto;
  u32 x11_atom_del;
  u8  x11_depth;
  u32 x11_max_req;
  u8  x11_rx[16384];
  uz  x11_rx_len;

  /* Raw Wayland wire protocol state */
  int wl_fd;
  u32 wl_next_id;
  u32 wl_id_reg;
  u32 wl_id_comp;
  u32 wl_id_shm;
  u32 wl_id_wm;
  u32 wl_id_seat;
  u32 wl_id_deco_mgr;
  u32 wl_id_surf;
  u32 wl_id_xdg_surf;
  u32 wl_id_top;
  u32 wl_id_deco;
  u32 wl_id_ptr;
  u32 wl_id_kbd;
  u32 wl_id_pool;
  u32 wl_id_buf[2];
  int wl_cur_buf;
  u8 *wl_shm_map;
  uz  wl_shm_size;
  int wl_shm_w;
  int wl_shm_h;
  int wl_configured;
  int wl_pending_w;
  int wl_pending_h;
  u32 wl_id_cur_surf;
  u32 wl_id_cur_pool;
  u32 wl_id_cur_buf;
  u8 *wl_cur_map;
  uz  wl_cur_size;
  u8  wl_rx[16384];
  uz  wl_rx_len;
#endif

#if defined(__APPLE__)
  void *mac_app;
  void *mac_win;
  void *mac_view;
  void *mac_cs;
#endif

#if defined(_WIN32)
  HWND w32_hwnd;
  HDC  w32_hdc;
  int  w32_closed;
#endif
} GfxWin;

static GfxWin g_gfx_wins[GFX_MAX_WINS];
static int g_gfx_next_win_id = 1;
static int g_gfx_atexit_reg = 0;

static cstr gfx_backend_name_c(int bk) {
  switch (bk) {
    case GFX_BK_WAYLAND:  return "wayland";
    case GFX_BK_X11:      return "x11";
    case GFX_BK_COCOA:    return "cocoa";
    case GFX_BK_WIN32:    return "win32";
    case GFX_BK_WEB:      return "web";
    case GFX_BK_TTY:      return "tty";
    case GFX_BK_BROWSER:  return "browser";
    case GFX_BK_HEADLESS: return "headless";
    default:              return "none";
  }
}

#if defined(__wasm__) || defined(__shivm__)
#if defined(__wasm__)
__attribute__((import_module("shimu"), import_name("present")))
extern void shimu_host_present(int win_id, const u8 *rgba, int w, int h);
#endif

static u8 *g_wasm_rgba = NULL;
static uz  g_wasm_rgba_cap = 0;
static int g_wasm_fb_w = 0;
static int g_wasm_fb_h = 0;
static u32 g_wasm_fb_seq = 0;

static void gfx_wasm_present_c(GfxWin *win, GfxFb *fb) {
  uz npix = (uz)fb->w * (uz)fb->h;
  uz nbytes = npix * 4u;
  if (nbytes > g_wasm_rgba_cap) {
    u8 *nb = (u8 *)realloc(g_wasm_rgba, nbytes ? nbytes : 4u);
    if (!nb) return;
    g_wasm_rgba = nb;
    g_wasm_rgba_cap = nbytes;
  }
  u32 *dst = (u32 *)g_wasm_rgba;
  const u32 *src = fb->px;
  for (uz i = 0; i < npix; i++) dst[i] = __builtin_bswap32(src[i]);
  g_wasm_fb_w = fb->w;
  g_wasm_fb_h = fb->h;
  g_wasm_fb_seq++;
  shimu_host_present(win->id, g_wasm_rgba, fb->w, fb->h);
}
#endif

static void gfx_evq_push_c(GfxWin *win, const GfxEvent *e) {
  if (!win || !e) return;
  if (win->ev_h != win->ev_t && e->kind == 1) {
    uz prev = (win->ev_t + GFX_EVQ_CAP - 1u) % GFX_EVQ_CAP;
    uz qlen = (win->ev_t + GFX_EVQ_CAP - win->ev_h) % GFX_EVQ_CAP;
    GfxEvent *pe = &win->evq[prev];
    if (pe->kind == 1 && STREQ(e->action, pe->action) && e->buttons == pe->buttons) {
      if (STREQ(e->action, "move") || (STREQ(e->action, "drag") && qlen >= 4u)) {
        *pe = *e;
        return;
      }
    }
  }
  uz next = (win->ev_t + 1u) % GFX_EVQ_CAP;
  if (next == win->ev_h) win->ev_h = (win->ev_h + 1u) % GFX_EVQ_CAP; /* drop oldest */
  win->evq[win->ev_t] = *e;
  win->ev_t = next;
}

static int gfx_evq_pop_c(GfxWin *win, GfxEvent *out) {
  if (!win || win->ev_h == win->ev_t) return 0;
  *out = win->evq[win->ev_h];
  win->ev_h = (win->ev_h + 1u) % GFX_EVQ_CAP;
  return 1;
}

static void gfx_store_last_frame_c(GfxWin *win, GfxFb *fb, int make_bmp) {
  uz n = (uz)fb->w * (uz)fb->h;
  if (!win->last_px || win->last_w != fb->w || win->last_h != fb->h) {
    free(win->last_px);
    win->last_px = (u32 *)xcalloc(n ? n : 1u, sizeof(u32));
    win->last_w = fb->w;
    win->last_h = fb->h;
  }
  memcpy(win->last_px, fb->px, n * sizeof(u32));
  win->frame_seq++;
  if (make_bmp) {
    free(win->last_bmp);
    win->last_bmp = gfx_encode_bmp_raw_c(fb, &win->last_bmp_len);
  }
}

/* ==========================================================================
 * 1. POSIX Helpers: Raw Wayland Wire Protocol (ZERO libwayland-client!)
 * ========================================================================== */
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)

static void gfx_put_u16le(u8 *p, u16 v) { p[0] = (u8)(v & 0xFFu); p[1] = (u8)(v >> 8); }
static void gfx_put_u32le(u8 *p, u32 v) {
  p[0] = (u8)(v & 0xFFu); p[1] = (u8)((v >> 8) & 0xFFu);
  p[2] = (u8)((v >> 16) & 0xFFu); p[3] = (u8)((v >> 24) & 0xFFu);
}
static u16 gfx_get_u16le(const u8 *p) { return (u16)p[0] | (u16)((u16)p[1] << 8); }
static u32 gfx_get_u32le(const u8 *p) {
  return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static int gfx_write_all_fd(int fd, const u8 *buf, uz len) {
  uz off = 0;
  while (off < len) {
    ssize_t w = write(fd, buf + off, len - off);
    if (w < 0) {
      if (errno == EINTR) continue;
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
        struct pollfd pfd; pfd.fd = fd; pfd.events = POLLOUT; pfd.revents = 0;
        if (poll(&pfd, 1, 2000) <= 0) return 0;
        continue;
      }
      return 0;
    }
    if (w == 0) return 0;
    off += (uz)w;
  }
  return 1;
}

#if !defined(__APPLE__)
static int32_t gfx_get_i32le(const u8 *p) { return (int32_t)gfx_get_u32le(p); }

static int gfx_wayland_sock_path(char *out, uz outsz) {
  cstr wd = getenv("WAYLAND_DISPLAY");
  if (!wd || !*wd) return 0;
  if (wd[0] == '/') {
    snprintf(out, outsz, "%s", wd);
    return 1;
  }
  cstr xr = getenv("XDG_RUNTIME_DIR");
  if (!xr || !*xr) return 0;
  snprintf(out, outsz, "%s/%s", xr, wd);
  return 1;
}

static int gfx_wayland_available_c(void) {
  char path[512];
  struct stat st;
  if (!gfx_wayland_sock_path(path, sizeof(path))) return 0;
  if (stat(path, &st) != 0) return 0;
  return S_ISSOCK(st.st_mode) ? 1 : 0;
}

static int wl_send_msg_fd(int sock, const u8 *msg, uz len, int pass_fd) {
  if (pass_fd < 0) return gfx_write_all_fd(sock, msg, len);
  struct msghdr mh;
  struct iovec iov;
  union {
    char buf[CMSG_SPACE(sizeof(int))];
    struct cmsghdr align;
  } cbuf;
  memset(&mh, 0, sizeof(mh));
  memset(&cbuf, 0, sizeof(cbuf));
  iov.iov_base = (void *)msg;
  iov.iov_len = len;
  mh.msg_iov = &iov;
  mh.msg_iovlen = 1;
  mh.msg_control = cbuf.buf;
  mh.msg_controllen = sizeof(cbuf.buf);
  struct cmsghdr *cm = CMSG_FIRSTHDR(&mh);
  cm->cmsg_level = SOL_SOCKET;
  cm->cmsg_type = SCM_RIGHTS;
  cm->cmsg_len = CMSG_LEN(sizeof(int));
  memcpy(CMSG_DATA(cm), &pass_fd, sizeof(int));
  mh.msg_controllen = cm->cmsg_len;
  for (;;) {
    ssize_t w = sendmsg(sock, &mh, 0);
    if (w < 0) {
      if (errno == EINTR) continue;
      return 0;
    }
    if ((uz)w < len) return gfx_write_all_fd(sock, msg + w, len - (uz)w);
    return 1;
  }
}

static int wl_send_words(int sock, u32 obj, u16 op, const u32 *words, uz nw, int pass_fd) {
  u8 buf[256];
  uz len = 8u + nw * 4u;
  if (len > sizeof(buf)) return 0;
  gfx_put_u32le(buf + 0, obj);
  gfx_put_u32le(buf + 4, ((u32)len << 16) | (u32)op);
  for (uz i = 0; i < nw; i++) gfx_put_u32le(buf + 8u + i * 4u, words[i]);
  return wl_send_msg_fd(sock, buf, len, pass_fd);
}

static int wl_send_str(int sock, u32 obj, u16 op, cstr s) {
  u8 buf[512];
  uz slen = strlen(s) + 1u;
  uz pad = (slen + 3u) & ~3u;
  uz len = 8u + 4u + pad;
  if (len > sizeof(buf)) { slen = 480u; pad = 480u; len = 8u + 4u + pad; }
  memset(buf, 0, len);
  gfx_put_u32le(buf + 0, obj);
  gfx_put_u32le(buf + 4, ((u32)len << 16) | (u32)op);
  gfx_put_u32le(buf + 8, (u32)slen);
  memcpy(buf + 12, s, slen - 1u);
  return gfx_write_all_fd(sock, buf, len);
}

static int wl_send_bind(int sock, u32 reg_id, u32 global_name, cstr iface, u32 ver, u32 new_id) {
  u8 buf[256];
  uz slen = strlen(iface) + 1u;
  uz pad = (slen + 3u) & ~3u;
  uz len = 8u + 4u + 4u + pad + 4u + 4u;
  if (len > sizeof(buf)) return 0;
  memset(buf, 0, len);
  gfx_put_u32le(buf + 0, reg_id);
  gfx_put_u32le(buf + 4, ((u32)len << 16) | 0u); /* opcode 0 = wl_registry.bind */
  gfx_put_u32le(buf + 8, global_name);
  gfx_put_u32le(buf + 12, (u32)slen);
  memcpy(buf + 16, iface, slen);
  gfx_put_u32le(buf + 16 + pad, ver);
  gfx_put_u32le(buf + 20 + pad, new_id);
  return gfx_write_all_fd(sock, buf, len);
}

static int wl_create_shm_buffers(GfxWin *win, int w, int h) {
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  /* Destroy previous buffers/pool if resizing */
  if (win->wl_id_buf[0]) {
    wl_send_words(win->wl_fd, win->wl_id_buf[0], 0, NULL, 0, -1);
    win->wl_id_buf[0] = 0;
  }
  if (win->wl_id_buf[1]) {
    wl_send_words(win->wl_fd, win->wl_id_buf[1], 0, NULL, 0, -1);
    win->wl_id_buf[1] = 0;
  }
  if (win->wl_id_pool) {
    wl_send_words(win->wl_fd, win->wl_id_pool, 1, NULL, 0, -1); /* wl_shm_pool.destroy = opcode 1 */
    win->wl_id_pool = 0;
  }
  if (win->wl_shm_map && win->wl_shm_size > 0) {
    munmap(win->wl_shm_map, win->wl_shm_size);
    win->wl_shm_map = NULL;
    win->wl_shm_size = 0;
  }

  uz stride = (uz)w * 4u;
  uz one_sz = stride * (uz)h;
  uz tot_sz = one_sz * 2u; /* double-buffered */

  char tmpl[512];
  cstr xr = getenv("XDG_RUNTIME_DIR");
  if (xr && *xr) snprintf(tmpl, sizeof(tmpl), "%s/shimu-wl-XXXXXX", xr);
  else snprintf(tmpl, sizeof(tmpl), "/tmp/shimu-wl-XXXXXX");
  int sfd = mkstemp(tmpl);
  if (sfd < 0) return 0;
  unlink(tmpl);
  if (ftruncate(sfd, (off_t)tot_sz) != 0) { close(sfd); return 0; }
  void *map = mmap(NULL, tot_sz, PROT_READ | PROT_WRITE, MAP_SHARED, sfd, 0);
  if (map == MAP_FAILED) { close(sfd); return 0; }
  memset(map, 0, tot_sz);

  win->wl_id_pool = win->wl_next_id++;
  u32 pwords[2] = { win->wl_id_pool, (u32)tot_sz };
  int ok = wl_send_words(win->wl_fd, win->wl_id_shm, 0, pwords, 2, sfd);
  close(sfd);
  if (!ok) { munmap(map, tot_sz); return 0; }

  for (int b = 0; b < 2; b++) {
    win->wl_id_buf[b] = win->wl_next_id++;
    u32 bwords[6] = {
      win->wl_id_buf[b],
      (u32)((uz)b * one_sz),
      (u32)w,
      (u32)h,
      (u32)stride,
      1u /* WL_SHM_FORMAT_XRGB8888 */
    };
    if (!wl_send_words(win->wl_fd, win->wl_id_pool, 0, bwords, 6, -1)) {
      munmap(map, tot_sz);
      return 0;
    }
  }
  win->wl_shm_map = (u8 *)map;
  win->wl_shm_size = tot_sz;
  win->wl_shm_w = w;
  win->wl_shm_h = h;
  win->wl_cur_buf = 0;
  return 1;
}

static void wl_create_cursor(GfxWin *win) {
  static const char *const art[16] = {
    "X...............",
    "XX..............",
    "XOX.............",
    "XOOX............",
    "XOOOX...........",
    "XOOOOX..........",
    "XOOOOOX.........",
    "XOOOOOOX........",
    "XOOOOOOOX.......",
    "XOOOOOOOOX......",
    "XOOOOOXXXXX.....",
    "XOOXOOX.........",
    "XOX.XOOX........",
    "XX..XOOX........",
    "X....XOOX.......",
    "......XX........"
  };
  uz sz = 16u * 16u * 4u;
  char tmpl[512];
  cstr xr = getenv("XDG_RUNTIME_DIR");
  if (xr && *xr) snprintf(tmpl, sizeof(tmpl), "%s/shimu-cur-XXXXXX", xr);
  else snprintf(tmpl, sizeof(tmpl), "/tmp/shimu-cur-XXXXXX");
  int sfd = mkstemp(tmpl);
  if (sfd < 0) return;
  unlink(tmpl);
  if (ftruncate(sfd, (off_t)sz) != 0) { close(sfd); return; }
  void *map = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, sfd, 0);
  if (map == MAP_FAILED) { close(sfd); return; }
  u32 *px = (u32 *)map;
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 16; x++) {
      char ch = art[y][x];
      px[y * 16 + x] = (ch == 'X') ? 0xFFFFFFFFu : (ch == 'O') ? 0xFF111111u : 0x00000000u;
    }
  }
  win->wl_id_cur_surf = win->wl_next_id++;
  wl_send_words(win->wl_fd, win->wl_id_comp, 0u, &win->wl_id_cur_surf, 1, -1);
  win->wl_id_cur_pool = win->wl_next_id++;
  u32 pw[2] = { win->wl_id_cur_pool, (u32)sz };
  int ok = wl_send_words(win->wl_fd, win->wl_id_shm, 0u, pw, 2, sfd);
  close(sfd);
  if (!ok) { munmap(map, sz); win->wl_id_cur_surf = 0; return; }
  win->wl_id_cur_buf = win->wl_next_id++;
  u32 bw[6] = { win->wl_id_cur_buf, 0u, 16u, 16u, 64u, 0u /* WL_SHM_FORMAT_ARGB8888 */ };
  wl_send_words(win->wl_fd, win->wl_id_cur_pool, 0u, bw, 6, -1);
  u32 aw[3] = { win->wl_id_cur_buf, 0u, 0u };
  u32 dw[4] = { 0u, 0u, 16u, 16u };
  wl_send_words(win->wl_fd, win->wl_id_cur_surf, 1u, aw, 3, -1);
  wl_send_words(win->wl_fd, win->wl_id_cur_surf, 2u, dw, 4, -1);
  wl_send_words(win->wl_fd, win->wl_id_cur_surf, 6u, NULL, 0, -1);
  win->wl_cur_map = (u8 *)map;
  win->wl_cur_size = sz;
}

static int wl_recv_drain(GfxWin *win, int timeout_ms, u32 wait_cb_id, int *cb_done) {
  if (win->wl_fd < 0) return 0;
  struct pollfd pfd;
  pfd.fd = win->wl_fd;
  pfd.events = POLLIN;
  pfd.revents = 0;
  int pr = poll(&pfd, 1, timeout_ms);
  if (pr <= 0) return 0;
  if (pfd.revents & (POLLHUP | POLLERR)) {
    GfxEvent ev; memset(&ev, 0, sizeof(ev)); ev.kind = 4;
    gfx_evq_push_c(win, &ev);
    return 1;
  }
  if (pfd.revents & POLLIN) {
    struct msghdr mh;
    struct iovec iov;
    union {
      char buf[CMSG_SPACE(sizeof(int) * 8)];
      struct cmsghdr align;
    } cbuf;
    memset(&mh, 0, sizeof(mh));
    iov.iov_base = win->wl_rx + win->wl_rx_len;
    iov.iov_len = sizeof(win->wl_rx) - win->wl_rx_len;
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = cbuf.buf;
    mh.msg_controllen = sizeof(cbuf.buf);
    ssize_t r = recvmsg(win->wl_fd, &mh, MSG_DONTWAIT);
    /* Close any SCM_RIGHTS fds (e.g. wl_keyboard.keymap) immediately to prevent fd leaks */
    for (struct cmsghdr *cm = CMSG_FIRSTHDR(&mh); cm != NULL; cm = CMSG_NXTHDR(&mh, cm)) {
      if (cm->cmsg_level == SOL_SOCKET && cm->cmsg_type == SCM_RIGHTS) {
        uz nfds = (cm->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        const u8 *dp = CMSG_DATA(cm);
        for (uz i = 0; i < nfds; i++) {
          int rfd = -1;
          memcpy(&rfd, dp + i * sizeof(int), sizeof(int));
          if (rfd >= 0) close(rfd);
        }
      }
    }
    if (r == 0) {
      GfxEvent ev; memset(&ev, 0, sizeof(ev)); ev.kind = 4;
      gfx_evq_push_c(win, &ev);
      return 1;
    }
    if (r > 0) win->wl_rx_len += (uz)r;
  }

  uz off = 0;
  while (off + 8u <= win->wl_rx_len) {
    u32 obj = gfx_get_u32le(win->wl_rx + off);
    u32 hdr = gfx_get_u32le(win->wl_rx + off + 4u);
    u16 op = (u16)(hdr & 0xFFFFu);
    u16 sz = (u16)(hdr >> 16);
    if (sz < 8u) break;
    if (off + (uz)sz > win->wl_rx_len) break;
    const u8 *pl = win->wl_rx + off + 8u;
    uz plen = (uz)sz - 8u;

    if (obj == wait_cb_id && wait_cb_id != 0 && op == 0) {
      if (cb_done) *cb_done = 1;
    } else if (obj == win->wl_id_reg && op == 0 && plen >= 12u) {
      /* wl_registry.global(name, interface, version) */
      u32 gname = gfx_get_u32le(pl + 0);
      u32 slen = gfx_get_u32le(pl + 4);
      uz pad = (slen + 3u) & ~3u;
      if (slen > 0 && 8u + pad + 4u <= plen) {
        cstr iface = (cstr)(pl + 8);
        u32 ver = gfx_get_u32le(pl + 8 + pad);
        if (STREQ(iface, "wl_compositor") && !win->wl_id_comp) {
          win->wl_id_comp = win->wl_next_id++;
          wl_send_bind(win->wl_fd, win->wl_id_reg, gname, iface, ver < 4u ? ver : 4u, win->wl_id_comp);
        } else if (STREQ(iface, "wl_shm") && !win->wl_id_shm) {
          win->wl_id_shm = win->wl_next_id++;
          wl_send_bind(win->wl_fd, win->wl_id_reg, gname, iface, 1u, win->wl_id_shm);
        } else if (STREQ(iface, "xdg_wm_base") && !win->wl_id_wm) {
          win->wl_id_wm = win->wl_next_id++;
          wl_send_bind(win->wl_fd, win->wl_id_reg, gname, iface, ver < 2u ? ver : 2u, win->wl_id_wm);
        } else if (STREQ(iface, "wl_seat") && !win->wl_id_seat) {
          win->wl_id_seat = win->wl_next_id++;
          wl_send_bind(win->wl_fd, win->wl_id_reg, gname, iface, ver < 5u ? ver : 5u, win->wl_id_seat);
        } else if (STREQ(iface, "zxdg_decoration_manager_v1") && !win->wl_id_deco_mgr) {
          win->wl_id_deco_mgr = win->wl_next_id++;
          wl_send_bind(win->wl_fd, win->wl_id_reg, gname, iface, 1u, win->wl_id_deco_mgr);
        }
      }
    } else if (obj == win->wl_id_wm && op == 0 && plen >= 4u) {
      /* xdg_wm_base.ping(serial) -> pong(serial) */
      u32 serial = gfx_get_u32le(pl);
      wl_send_words(win->wl_fd, win->wl_id_wm, 3, &serial, 1, -1);
    } else if (obj == win->wl_id_xdg_surf && op == 0 && plen >= 4u) {
      /* xdg_surface.configure(serial) -> ack_configure(serial) */
      u32 serial = gfx_get_u32le(pl);
      wl_send_words(win->wl_fd, win->wl_id_xdg_surf, 4, &serial, 1, -1);
      win->wl_configured = 1;
      if (win->wl_pending_w > 0 && win->wl_pending_h > 0 &&
          (win->wl_pending_w != win->w || win->wl_pending_h != win->h)) {
        win->w = win->wl_pending_w;
        win->h = win->wl_pending_h;
        GfxEvent ev; memset(&ev, 0, sizeof(ev));
        ev.kind = 3; ev.w = win->w; ev.h = win->h;
        gfx_evq_push_c(win, &ev);
      }
      {
        u32 gw[4] = { 0u, 0u, (u32)win->w, (u32)win->h };
        wl_send_words(win->wl_fd, win->wl_id_xdg_surf, 3u, gw, 4, -1);
      }
      win->wl_pending_w = 0; win->wl_pending_h = 0;
    } else if (obj == win->wl_id_top && op == 0 && plen >= 8u) {
      /* xdg_toplevel.configure(width, height, states) */
      int nw = (int)gfx_get_i32le(pl + 0);
      int nh = (int)gfx_get_i32le(pl + 4);
      if (nw > 0 && nh > 0) { win->wl_pending_w = nw; win->wl_pending_h = nh; }
    } else if (obj == win->wl_id_top && op == 1) {
      /* xdg_toplevel.close */
      GfxEvent ev; memset(&ev, 0, sizeof(ev)); ev.kind = 4;
      gfx_evq_push_c(win, &ev);
    } else if (obj == win->wl_id_seat && op == 0 && plen >= 4u) {
      /* wl_seat.capabilities */
      u32 caps = gfx_get_u32le(pl);
      if ((caps & 1u) && !win->wl_id_ptr) {
        win->wl_id_ptr = win->wl_next_id++;
        wl_send_words(win->wl_fd, win->wl_id_seat, 0, &win->wl_id_ptr, 1, -1);
      }
      if ((caps & 2u) && !win->wl_id_kbd) {
        win->wl_id_kbd = win->wl_next_id++;
        wl_send_words(win->wl_fd, win->wl_id_seat, 1, &win->wl_id_kbd, 1, -1);
      }
    } else if (obj == win->wl_id_ptr) {
      if (op == 0 && plen >= 16u) { /* enter */
        u32 enter_serial = gfx_get_u32le(pl + 0);
        win->mx = gfx_get_i32le(pl + 8) >> 8;
        win->my = gfx_get_i32le(pl + 12) >> 8;
        if (win->wl_id_cur_surf) {
          u32 cw[4] = { enter_serial, win->wl_id_cur_surf, 0u, 0u };
          wl_send_words(win->wl_fd, win->wl_id_ptr, 0u, cw, 4, -1);
        }
      } else if (op == 2 && plen >= 12u) { /* motion */
        win->mx = gfx_get_i32le(pl + 4) >> 8;
        win->my = gfx_get_i32le(pl + 8) >> 8;
        GfxEvent ev; memset(&ev, 0, sizeof(ev));
        ev.kind = 1;
        snprintf(ev.action, sizeof(ev.action), "%s", win->mbuttons ? "drag" : "move");
        ev.buttons = win->mbuttons;
        ev.x = win->mx / win->scale; ev.y = win->my / win->scale;
        ev.ctrl = win->mod_ctrl; ev.alt = win->mod_alt; ev.shift = win->mod_shift;
        gfx_evq_push_c(win, &ev);
      } else if (op == 3 && plen >= 16u) { /* button */
        u32 serial = gfx_get_u32le(pl + 0);
        u32 btn = gfx_get_u32le(pl + 8);
        u32 st  = gfx_get_u32le(pl + 12);
        int b = (btn == 272u) ? 1 : (btn == 274u) ? 2 : (btn == 273u) ? 3 : 0;
        if (b == 1 && st == 1u && win->wl_id_seat && win->wl_id_top) {
          if (!win->wl_id_deco_mgr) {
            int in_close = (win->drag_h > 0 && win->my >= 0 && win->my < win->drag_h &&
                            win->mx >= win->w - win->close_right_w);
            if (!in_close) {
              u32 edges = 0u;
              if (win->mx >= 0 && win->mx < 5) edges |= 4u;
              else if (win->mx >= win->w - 5 && win->mx < win->w) edges |= 8u;
              if (win->my >= win->h - 5 && win->my < win->h) edges |= 2u;
              if (edges != 0u) {
                u32 rw[3] = { win->wl_id_seat, serial, edges };
                wl_send_words(win->wl_fd, win->wl_id_top, 6u, rw, 3, -1);
                b = 0;
              } else if ((win->drag_h > 0 && win->my >= 0 && win->my < win->drag_h) || win->mod_alt) {
                u32 mw[2] = { win->wl_id_seat, serial };
                wl_send_words(win->wl_fd, win->wl_id_top, 5u, mw, 2, -1);
                b = 0;
              }
            }
          } else if (win->mod_alt) {
            u32 mw[2] = { win->wl_id_seat, serial };
            wl_send_words(win->wl_fd, win->wl_id_top, 5u, mw, 2, -1);
            b = 0;
          }
        }
        if (b > 0) {
          int bit = 1 << (b - 1);
          if (st) win->mbuttons |= bit; else win->mbuttons &= ~bit;
          GfxEvent ev; memset(&ev, 0, sizeof(ev));
          ev.kind = 1;
          snprintf(ev.action, sizeof(ev.action), "%s", st ? "down" : "up");
          ev.button = b; ev.buttons = win->mbuttons;
          ev.x = win->mx / win->scale; ev.y = win->my / win->scale;
          ev.ctrl = win->mod_ctrl; ev.alt = win->mod_alt; ev.shift = win->mod_shift;
          gfx_evq_push_c(win, &ev);
        }
      } else if (op == 4 && plen >= 12u) { /* axis (scroll wheel) */
        u32 axis = gfx_get_u32le(pl + 4);
        int32_t val = gfx_get_i32le(pl + 8);
        if (axis == 0u && val != 0) {
          GfxEvent ev; memset(&ev, 0, sizeof(ev));
          ev.kind = 1;
          snprintf(ev.action, sizeof(ev.action), "%s", val < 0 ? "wheel-up" : "wheel-down");
          ev.buttons = win->mbuttons;
          ev.x = win->mx / win->scale; ev.y = win->my / win->scale;
          ev.ctrl = win->mod_ctrl; ev.alt = win->mod_alt; ev.shift = win->mod_shift;
          gfx_evq_push_c(win, &ev);
        }
      }
    } else if (obj == win->wl_id_kbd) {
      if (op == 3 && plen >= 16u) { /* key */
        u32 kc = gfx_get_u32le(pl + 8);
        u32 st = gfx_get_u32le(pl + 12);
        GfxEvent ev; memset(&ev, 0, sizeof(ev));
        ev.kind = 2;
        snprintf(ev.action, sizeof(ev.action), "%s", st == 1u ? "down" : (st == 2u ? "repeat" : "up"));
        gfx_evdev_to_key_c(kc, win->mod_shift, ev.key, sizeof(ev.key), ev.text, sizeof(ev.text), &ev.code);
        ev.ctrl = win->mod_ctrl; ev.alt = win->mod_alt; ev.shift = win->mod_shift;
        gfx_evq_push_c(win, &ev);
      } else if (op == 4 && plen >= 20u) { /* modifiers */
        u32 dep = gfx_get_u32le(pl + 4);
        win->mod_shift = (dep & 1u) ? 1 : 0;
        win->mod_ctrl  = (dep & 4u) ? 1 : 0;
        win->mod_alt   = (dep & 8u) ? 1 : 0;
      }
    }
    off += (uz)sz;
  }
  if (off > 0) {
    memmove(win->wl_rx, win->wl_rx + off, win->wl_rx_len - off);
    win->wl_rx_len -= off;
  }
  return 1;
}

static int gfx_wayland_open_c(GfxWin *win) {
  char spath[512];
  if (!gfx_wayland_sock_path(spath, sizeof(spath))) return 0;
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return 0;
  struct sockaddr_un sa;
  memset(&sa, 0, sizeof(sa));
  sa.sun_family = AF_UNIX;
  if (strlen(spath) >= sizeof(sa.sun_path)) { close(fd); return 0; }
  snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", spath);
  if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) { close(fd); return 0; }

  win->wl_fd = fd;
  win->wl_next_id = 2u;
  win->wl_id_reg = win->wl_next_id++;
  u32 cb1 = win->wl_next_id++;
  if (!wl_send_words(fd, 1u, 1u, &win->wl_id_reg, 1, -1) ||
      !wl_send_words(fd, 1u, 0u, &cb1, 1, -1)) {
    close(fd); win->wl_fd = -1; return 0;
  }

  /* Roundtrip #1: discover globals */
  int done = 0;
  i64 t0 = tty_now_mono_ms_c();
  while (!done && tty_now_mono_ms_c() - t0 < 2000) {
    wl_recv_drain(win, 50, cb1, &done);
  }
  if (!win->wl_id_comp || !win->wl_id_shm || !win->wl_id_wm) {
    close(fd); win->wl_fd = -1; return 0;
  }

  /* Create surface + xdg_surface + xdg_toplevel */
  win->wl_id_surf = win->wl_next_id++;
  wl_send_words(fd, win->wl_id_comp, 0u, &win->wl_id_surf, 1, -1);

  win->wl_id_xdg_surf = win->wl_next_id++;
  {
    u32 w2[2] = { win->wl_id_xdg_surf, win->wl_id_surf };
    wl_send_words(fd, win->wl_id_wm, 2u, w2, 2, -1);
  }

  win->wl_id_top = win->wl_next_id++;
  wl_send_words(fd, win->wl_id_xdg_surf, 1u, &win->wl_id_top, 1, -1);
  wl_send_str(fd, win->wl_id_top, 2u, win->title);
  wl_send_str(fd, win->wl_id_top, 3u, "shimu");

  /* Request server-side window decorations if compositor supports zxdg_decoration_manager_v1 */
  if (win->wl_id_deco_mgr) {
    win->wl_id_deco = win->wl_next_id++;
    u32 d2[2] = { win->wl_id_deco, win->wl_id_top };
    wl_send_words(fd, win->wl_id_deco_mgr, 1u, d2, 2, -1);
    u32 mode = 2u; /* SERVER_SIDE */
    wl_send_words(fd, win->wl_id_deco, 2u, &mode, 1, -1);
  }

  /* Initial empty commit (xdg-shell requires configure before attaching first buffer) */
  wl_send_words(fd, win->wl_id_surf, 6u, NULL, 0, -1);
  u32 cb2 = win->wl_next_id++;
  wl_send_words(fd, 1u, 0u, &cb2, 1, -1);
  done = 0;
  t0 = tty_now_mono_ms_c();
  while ((!win->wl_configured || !done) && tty_now_mono_ms_c() - t0 < 2000) {
    wl_recv_drain(win, 50, cb2, &done);
  }

  if (!wl_create_shm_buffers(win, win->w, win->h)) {
    close(fd); win->wl_fd = -1; return 0;
  }
  wl_create_cursor(win);
  /* Attach initial clean dark buffer so compositor maps the window immediately */
  {
    u32 aw[3] = { win->wl_id_buf[0], 0u, 0u };
    u32 dw[4] = { 0u, 0u, (u32)win->w, (u32)win->h };
    wl_send_words(fd, win->wl_id_surf, 1u, aw, 3, -1);
    wl_send_words(fd, win->wl_id_surf, 2u, dw, 4, -1);
    wl_send_words(fd, win->wl_id_surf, 6u, NULL, 0, -1);
  }
  return 1;
}

static void gfx_wayland_present_c(GfxWin *win, GfxFb *fb) {
  if (win->wl_fd < 0) return;
  int sc = win->scale > 1 ? win->scale : 1;
  int pw = fb->w * sc, ph = fb->h * sc;
  if (pw != win->wl_shm_w || ph != win->wl_shm_h) {
    if (!wl_create_shm_buffers(win, pw, ph)) return;
    win->w = pw; win->h = ph;
    u32 gw[4] = { 0u, 0u, (u32)pw, (u32)ph };
    wl_send_words(win->wl_fd, win->wl_id_xdg_surf, 3u, gw, 4, -1);
  }
  int slot = win->wl_cur_buf;
  win->wl_cur_buf ^= 1;
  uz one_sz = (uz)pw * (uz)ph * 4u;
  u8 *dst = win->wl_shm_map + (uz)slot * one_sz;
  if (sc == 1) {
    uz n = (uz)fb->w * (uz)fb->h;
    for (uz i = 0; i < n; i++) {
      u32 c = fb->px[i]; /* 0xRRGGBBAA -> XRGB8888 LE bytes [B, G, R, 0xFF] */
      dst[i * 4u + 0u] = (u8)((c >> 8) & 0xFFu);
      dst[i * 4u + 1u] = (u8)((c >> 16) & 0xFFu);
      dst[i * 4u + 2u] = (u8)((c >> 24) & 0xFFu);
      dst[i * 4u + 3u] = 0xFFu;
    }
  } else {
    uz row_bytes = (uz)pw * 4u;
    for (int y = 0; y < fb->h; y++) {
      const u32 *srow = fb->px + (uz)y * (uz)fb->w;
      u8 *drow = dst + (uz)(y * sc) * row_bytes;
      u8 *p = drow;
      for (int x = 0; x < fb->w; x++) {
        u32 c = srow[x];
        u8 b0 = (u8)((c >> 8) & 0xFFu), b1 = (u8)((c >> 16) & 0xFFu), b2 = (u8)((c >> 24) & 0xFFu);
        for (int k = 0; k < sc; k++) { p[0] = b0; p[1] = b1; p[2] = b2; p[3] = 0xFFu; p += 4; }
      }
      for (int r = 1; r < sc; r++) memcpy(drow + (uz)r * row_bytes, drow, row_bytes);
    }
  }
  u32 aw[3] = { win->wl_id_buf[slot], 0u, 0u };
  u32 dw[4] = { 0u, 0u, (u32)pw, (u32)ph };
  wl_send_words(win->wl_fd, win->wl_id_surf, 1u, aw, 3, -1);
  wl_send_words(win->wl_fd, win->wl_id_surf, 2u, dw, 4, -1);
  wl_send_words(win->wl_fd, win->wl_id_surf, 6u, NULL, 0, -1);
  wl_recv_drain(win, 0, 0, NULL);
}

static void gfx_wayland_close_c(GfxWin *win) {
  if (win->wl_cur_map && win->wl_cur_size > 0) {
    munmap(win->wl_cur_map, win->wl_cur_size);
    win->wl_cur_map = NULL;
    win->wl_cur_size = 0;
  }
  if (win->wl_shm_map && win->wl_shm_size > 0) {
    munmap(win->wl_shm_map, win->wl_shm_size);
    win->wl_shm_map = NULL;
    win->wl_shm_size = 0;
  }
  if (win->wl_fd >= 0) { close(win->wl_fd); win->wl_fd = -1; }
}
#endif /* !defined(__APPLE__) */

/* ==========================================================================
 * 2. Raw X11 Wire Protocol + .Xauthority MIT-MAGIC-COOKIE-1 (ZERO libX11!)
 * ========================================================================== */
static int gfx_x11_parse_display(char *host_out, uz hsz, int *dnum_out) {
  cstr d = getenv("DISPLAY");
  if (!d || !*d) return 0;
  cstr col = strrchr(d, ':');
  if (!col) return 0;
  uz hlen = (uz)(col - d);
  if (hlen >= hsz) hlen = hsz - 1u;
  memcpy(host_out, d, hlen);
  host_out[hlen] = '\0';
  *dnum_out = atoi(col + 1);
  return (*dnum_out >= 0) ? 1 : 0;
}

static int gfx_x11_available_c(void) {
  char host[128];
  int dnum = 0;
  if (!gfx_x11_parse_display(host, sizeof(host), &dnum)) return 0;
  if (!host[0] || STREQ(host, "unix")) {
    char sp[128];
    struct stat st;
    snprintf(sp, sizeof(sp), "/tmp/.X11-unix/X%d", dnum);
    return (stat(sp, &st) == 0 && S_ISSOCK(st.st_mode)) ? 1 : 0;
  }
  return 1;
}

static int gfx_x11_read_xauth(int dnum, char *name_out, uz nsz, u8 *data_out, uz *dlen_out) {
  char path[512];
  cstr xa = getenv("XAUTHORITY");
  if (xa && *xa) snprintf(path, sizeof(path), "%s", xa);
  else {
    cstr home = getenv("HOME");
    if (!home || !*home) return 0;
    snprintf(path, sizeof(path), "%s/.Xauthority", home);
  }
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  char dstr[32];
  snprintf(dstr, sizeof(dstr), "%d", dnum);
  int found = 0;
  for (;;) {
    u8 hdr[2];
    if (fread(hdr, 1, 2, f) != 2) break;
    u16 family = (u16)(((u16)hdr[0] << 8) | hdr[1]);
    u16 alen = 0, nlen = 0, mnlen = 0, mdlen = 0;
    u8 abuf[256], nbuf[64], mnbuf[64], mdbuf[128];
    if (fread(hdr, 1, 2, f) != 2) break;
    alen = (u16)(((u16)hdr[0] << 8) | hdr[1]);
    if (alen > sizeof(abuf)) { fseek(f, alen, SEEK_CUR); } else if (alen && fread(abuf, 1, alen, f) != alen) break;
    if (fread(hdr, 1, 2, f) != 2) break;
    nlen = (u16)(((u16)hdr[0] << 8) | hdr[1]);
    if (nlen >= sizeof(nbuf) || (nlen && fread(nbuf, 1, nlen, f) != nlen)) break;
    nbuf[nlen] = '\0';
    if (fread(hdr, 1, 2, f) != 2) break;
    mnlen = (u16)(((u16)hdr[0] << 8) | hdr[1]);
    if (mnlen >= sizeof(mnbuf) || (mnlen && fread(mnbuf, 1, mnlen, f) != mnlen)) break;
    mnbuf[mnlen] = '\0';
    if (fread(hdr, 1, 2, f) != 2) break;
    mdlen = (u16)(((u16)hdr[0] << 8) | hdr[1]);
    if (mdlen > sizeof(mdbuf) || (mdlen && fread(mdbuf, 1, mdlen, f) != mdlen)) break;
    (void)family;
    if ((nlen == 0 || STREQ((cstr)nbuf, dstr)) && STREQ((cstr)mnbuf, "MIT-MAGIC-COOKIE-1") && mdlen <= *dlen_out) {
      snprintf(name_out, nsz, "%s", (cstr)mnbuf);
      memcpy(data_out, mdbuf, mdlen);
      *dlen_out = mdlen;
      found = 1;
      break;
    }
  }
  fclose(f);
  return found;
}

static int gfx_read_exact_fd(int fd, u8 *buf, uz len, int timeout_ms) {
  uz off = 0;
  while (off < len) {
    struct pollfd pfd; pfd.fd = fd; pfd.events = POLLIN; pfd.revents = 0;
    if (poll(&pfd, 1, timeout_ms) <= 0) return 0;
    ssize_t r = read(fd, buf + off, len - off);
    if (r <= 0) {
      if (r < 0 && errno == EINTR) continue;
      return 0;
    }
    off += (uz)r;
  }
  return 1;
}

static u32 x11_intern_atom(int fd, cstr name) {
  uz nlen = strlen(name);
  uz pad = (nlen + 3u) & ~3u;
  u8 req[128];
  uz rlen = 8u + pad;
  if (rlen > sizeof(req)) return 0;
  memset(req, 0, rlen);
  req[0] = 16u; /* InternAtom */
  req[1] = 0u;  /* only_if_exists = false */
  gfx_put_u16le(req + 2, (u16)(rlen / 4u));
  gfx_put_u16le(req + 4, (u16)nlen);
  memcpy(req + 8, name, nlen);
  if (!gfx_write_all_fd(fd, req, rlen)) return 0;
  u8 rep[32];
  for (int tries = 0; tries < 16; tries++) {
    if (!gfx_read_exact_fd(fd, rep, 32, 1500)) return 0;
    if (rep[0] == 1u) return gfx_get_u32le(rep + 8);
  }
  return 0;
}

static void x11_change_prop_str(int fd, u32 wid, u32 prop, u32 type, cstr val) {
  uz nlen = strlen(val);
  uz pad = (nlen + 3u) & ~3u;
  u8 req[512];
  uz rlen = 24u + pad;
  if (rlen > sizeof(req)) return;
  memset(req, 0, rlen);
  req[0] = 18u; /* ChangeProperty */
  req[1] = 0u;  /* Replace */
  gfx_put_u16le(req + 2, (u16)(rlen / 4u));
  gfx_put_u32le(req + 4, wid);
  gfx_put_u32le(req + 8, prop);
  gfx_put_u32le(req + 12, type);
  req[16] = 8u; /* format 8-bit */
  gfx_put_u32le(req + 20, (u32)nlen);
  memcpy(req + 24, val, nlen);
  gfx_write_all_fd(fd, req, rlen);
}

static int gfx_x11_open_c(GfxWin *win) {
  char host[128];
  int dnum = 0;
  if (!gfx_x11_parse_display(host, sizeof(host), &dnum)) return 0;
  int fd = -1;
  if (!host[0] || STREQ(host, "unix")) {
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return 0;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof(sa.sun_path), "/tmp/.X11-unix/X%d", dnum);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) { close(fd); return 0; }
  } else {
    struct addrinfo hints, *res = NULL;
    char port_s[16];
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    snprintf(port_s, sizeof(port_s), "%d", 6000 + dnum);
    if (getaddrinfo(host, port_s, &hints, &res) != 0 || !res) return 0;
    fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (fd < 0 || connect(fd, res->ai_addr, res->ai_addrlen) != 0) {
      if (fd >= 0) close(fd);
      freeaddrinfo(res);
      return 0;
    }
    freeaddrinfo(res);
  }

  /* X11 connection setup + MIT-MAGIC-COOKIE-1 */
  char aname[64]; u8 adata[64]; uz alen = sizeof(adata);
  int has_auth = gfx_x11_read_xauth(dnum, aname, sizeof(aname), adata, &alen);
  uz an_len = has_auth ? strlen(aname) : 0u;
  uz ad_len = has_auth ? alen : 0u;
  uz an_pad = (an_len + 3u) & ~3u;
  uz ad_pad = (ad_len + 3u) & ~3u;
  u8 setup[256];
  uz slen = 12u + an_pad + ad_pad;
  memset(setup, 0, slen);
  setup[0] = 'l'; /* little-endian */
  gfx_put_u16le(setup + 2, 11u);
  gfx_put_u16le(setup + 4, 0u);
  gfx_put_u16le(setup + 6, (u16)an_len);
  gfx_put_u16le(setup + 8, (u16)ad_len);
  if (has_auth) {
    memcpy(setup + 12, aname, an_len);
    memcpy(setup + 12 + an_pad, adata, ad_len);
  }
  if (!gfx_write_all_fd(fd, setup, slen)) { close(fd); return 0; }

  u8 rhdr[8];
  if (!gfx_read_exact_fd(fd, rhdr, 8, 2000) || rhdr[0] != 1u) { close(fd); return 0; }
  uz add_bytes = (uz)gfx_get_u16le(rhdr + 6) * 4u;
  u8 *rbody = (u8 *)xcalloc(add_bytes ? add_bytes : 1u, 1);
  if (add_bytes > 0 && !gfx_read_exact_fd(fd, rbody, add_bytes, 2000)) {
    free(rbody); close(fd); return 0;
  }
  if (add_bytes < 32u) { free(rbody); close(fd); return 0; }
  u32 rid_base = gfx_get_u32le(rbody + 4);
  u16 max_req  = gfx_get_u16le(rbody + 12);
  u16 vlen     = gfx_get_u16le(rbody + 16);
  u8  nfmt     = rbody[21];
  uz  scr_off  = 32u + (((uz)vlen + 3u) & ~3u) + (uz)nfmt * 8u;
  if (scr_off + 40u > add_bytes) { free(rbody); close(fd); return 0; }
  u32 root_win = gfx_get_u32le(rbody + scr_off + 0);
  u32 root_vis = gfx_get_u32le(rbody + scr_off + 32);
  u8  root_dep = rbody[scr_off + 38];
  free(rbody);

  win->x11_fd = fd;
  win->x11_rid_base = rid_base;
  win->x11_root = root_win;
  win->x11_wid = rid_base | 1u;
  win->x11_gc  = rid_base | 2u;
  win->x11_depth = root_dep ? root_dep : 24u;
  win->x11_max_req = max_req ? (u32)max_req : 16384u;

  /* CreateWindow (opcode 1) with CWBackPixel (0x2) + CWEventMask (0x800) */
  u8 cw[40];
  memset(cw, 0, sizeof(cw));
  cw[0] = 1u;
  cw[1] = win->x11_depth;
  gfx_put_u16le(cw + 2, 10u); /* 40 bytes = 10 words */
  gfx_put_u32le(cw + 4, win->x11_wid);
  gfx_put_u32le(cw + 8, win->x11_root);
  gfx_put_u16le(cw + 12, 100u); /* x */
  gfx_put_u16le(cw + 14, 100u); /* y */
  gfx_put_u16le(cw + 16, (u16)win->w);
  gfx_put_u16le(cw + 18, (u16)win->h);
  gfx_put_u16le(cw + 20, 0u);   /* border */
  gfx_put_u16le(cw + 22, 1u);   /* InputOutput */
  gfx_put_u32le(cw + 24, root_vis);
  gfx_put_u32le(cw + 28, 0x00000802u); /* CWBackPixel | CWEventMask */
  gfx_put_u32le(cw + 32, 0x00181818u); /* back pixel */
  /* KeyPress|KeyRelease|ButtonPress|ButtonRelease|PointerMotion|Exposure|StructureNotify */
  gfx_put_u32le(cw + 36, 0x0002804Fu);
  gfx_write_all_fd(fd, cw, sizeof(cw));

  /* CreateGC (opcode 55) */
  u8 cg[16];
  memset(cg, 0, sizeof(cg));
  cg[0] = 55u;
  gfx_put_u16le(cg + 2, 4u);
  gfx_put_u32le(cg + 4, win->x11_gc);
  gfx_put_u32le(cg + 8, win->x11_wid);
  gfx_put_u32le(cg + 12, 0u);
  gfx_write_all_fd(fd, cg, sizeof(cg));

  /* Set WM_NAME (atom 39 = WM_NAME, atom 31 = STRING) and WM_DELETE_WINDOW */
  x11_change_prop_str(fd, win->x11_wid, 39u, 31u, win->title);
  win->x11_atom_proto = x11_intern_atom(fd, "WM_PROTOCOLS");
  win->x11_atom_del   = x11_intern_atom(fd, "WM_DELETE_WINDOW");
  if (win->x11_atom_proto && win->x11_atom_del) {
    u8 cp[28];
    memset(cp, 0, sizeof(cp));
    cp[0] = 18u; cp[1] = 0u;
    gfx_put_u16le(cp + 2, 7u);
    gfx_put_u32le(cp + 4, win->x11_wid);
    gfx_put_u32le(cp + 8, win->x11_atom_proto);
    gfx_put_u32le(cp + 12, 4u); /* XA_ATOM */
    cp[16] = 32u;
    gfx_put_u32le(cp + 20, 1u);
    gfx_put_u32le(cp + 24, win->x11_atom_del);
    gfx_write_all_fd(fd, cp, sizeof(cp));
  }

  /* MapWindow (opcode 8) */
  u8 mw[8];
  mw[0] = 8u; mw[1] = 0u;
  gfx_put_u16le(mw + 2, 2u);
  gfx_put_u32le(mw + 4, win->x11_wid);
  gfx_write_all_fd(fd, mw, sizeof(mw));
  return 1;
}

static void gfx_x11_present_c(GfxWin *win, GfxFb *fb) {
  if (win->x11_fd < 0 || fb->w <= 0 || fb->h <= 0) return;
  int sc = win->scale > 1 ? win->scale : 1;
  int pw = fb->w * sc, ph = fb->h * sc;
  uz row_bytes = (uz)pw * 4u;
  uz max_bytes = (uz)win->x11_max_req * 4u;
  if (max_bytes > 240000u) max_bytes = 240000u;
  if (max_bytes < row_bytes + 24u) max_bytes = row_bytes + 24u;
  int strip_h = (int)((max_bytes - 24u) / row_bytes);
  if (strip_h < 1) strip_h = 1;
  u8 *pkt = (u8 *)xcalloc(24u + (uz)strip_h * row_bytes, 1);
  for (int y0 = 0; y0 < ph; y0 += strip_h) {
    int h = ph - y0;
    if (h > strip_h) h = strip_h;
    uz plen = 24u + (uz)h * row_bytes;
    pkt[0] = 72u; /* PutImage */
    pkt[1] = 2u;  /* ZPixmap */
    gfx_put_u16le(pkt + 2, (u16)(plen / 4u));
    gfx_put_u32le(pkt + 4, win->x11_wid);
    gfx_put_u32le(pkt + 8, win->x11_gc);
    gfx_put_u16le(pkt + 12, (u16)pw);
    gfx_put_u16le(pkt + 14, (u16)h);
    gfx_put_u16le(pkt + 16, 0u);
    gfx_put_u16le(pkt + 18, (u16)y0);
    pkt[20] = 0u;
    pkt[21] = win->x11_depth;
    pkt[22] = 0u; pkt[23] = 0u;
    u8 *dst = pkt + 24u;
    for (int ry = 0; ry < h; ry++) {
      const u32 *src = fb->px + (uz)((y0 + ry) / sc) * (uz)fb->w;
      for (int rx = 0; rx < fb->w; rx++) {
        u32 c = src[rx];
        u8 b0 = (u8)((c >> 8) & 0xFFu), b1 = (u8)((c >> 16) & 0xFFu), b2 = (u8)((c >> 24) & 0xFFu);
        for (int k = 0; k < sc; k++) { dst[0] = b0; dst[1] = b1; dst[2] = b2; dst[3] = 0xFFu; dst += 4; }
      }
    }
    gfx_write_all_fd(win->x11_fd, pkt, plen);
  }
  free(pkt);
}

static void gfx_x11_drain_c(GfxWin *win, int timeout_ms) {
  if (win->x11_fd < 0) return;
  struct pollfd pfd; pfd.fd = win->x11_fd; pfd.events = POLLIN; pfd.revents = 0;
  int pr = poll(&pfd, 1, timeout_ms);
  if (pr <= 0) return;
  if (pfd.revents & (POLLHUP | POLLERR)) {
    GfxEvent ev; memset(&ev, 0, sizeof(ev)); ev.kind = 4;
    gfx_evq_push_c(win, &ev);
    return;
  }
  if (pfd.revents & POLLIN) {
    ssize_t r = recv(win->x11_fd, win->x11_rx + win->x11_rx_len, sizeof(win->x11_rx) - win->x11_rx_len, MSG_DONTWAIT);
    if (r == 0) {
      GfxEvent ev; memset(&ev, 0, sizeof(ev)); ev.kind = 4;
      gfx_evq_push_c(win, &ev);
      return;
    }
    if (r > 0) win->x11_rx_len += (uz)r;
  }
  uz off = 0;
  while (off + 32u <= win->x11_rx_len) {
    const u8 *e = win->x11_rx + off;
    u8 et = e[0] & 0x7Fu;
    if (et == 2u || et == 3u) { /* KeyPress / KeyRelease */
      u32 kc = (u32)e[1];
      u16 st = gfx_get_u16le(e + 28);
      int sh = (st & 1u) ? 1 : 0;
      int ct = (st & 4u) ? 1 : 0;
      int al = (st & 8u) ? 1 : 0;
      GfxEvent ev; memset(&ev, 0, sizeof(ev));
      ev.kind = 2;
      snprintf(ev.action, sizeof(ev.action), "%s", et == 2u ? "down" : "up");
      gfx_evdev_to_key_c(kc >= 8u ? kc - 8u : kc, sh, ev.key, sizeof(ev.key), ev.text, sizeof(ev.text), &ev.code);
      ev.ctrl = ct; ev.alt = al; ev.shift = sh;
      gfx_evq_push_c(win, &ev);
    } else if (et == 4u || et == 5u) { /* ButtonPress / ButtonRelease */
      u8 btn = e[1];
      int x = (int)(int16_t)gfx_get_u16le(e + 24);
      int y = (int)(int16_t)gfx_get_u16le(e + 26);
      u16 st = gfx_get_u16le(e + 28);
      win->mx = x; win->my = y;
      GfxEvent ev; memset(&ev, 0, sizeof(ev));
      ev.kind = 1; ev.x = x / win->scale; ev.y = y / win->scale;
      ev.shift = (st & 1u) ? 1 : 0; ev.ctrl = (st & 4u) ? 1 : 0; ev.alt = (st & 8u) ? 1 : 0;
      if (btn == 4u || btn == 5u) {
        if (et == 4u) {
          snprintf(ev.action, sizeof(ev.action), "%s", btn == 4u ? "wheel-up" : "wheel-down");
          ev.buttons = win->mbuttons;
          gfx_evq_push_c(win, &ev);
        }
      } else if (btn >= 1u && btn <= 3u) {
        int bit = 1 << (btn - 1);
        if (et == 4u) win->mbuttons |= bit; else win->mbuttons &= ~bit;
        snprintf(ev.action, sizeof(ev.action), "%s", et == 4u ? "down" : "up");
        ev.button = (int)btn; ev.buttons = win->mbuttons;
        gfx_evq_push_c(win, &ev);
      }
    } else if (et == 6u) { /* MotionNotify */
      int x = (int)(int16_t)gfx_get_u16le(e + 24);
      int y = (int)(int16_t)gfx_get_u16le(e + 26);
      u16 st = gfx_get_u16le(e + 28);
      win->mx = x; win->my = y;
      GfxEvent ev; memset(&ev, 0, sizeof(ev));
      ev.kind = 1; ev.x = x / win->scale; ev.y = y / win->scale; ev.buttons = win->mbuttons;
      snprintf(ev.action, sizeof(ev.action), "%s", win->mbuttons ? "drag" : "move");
      ev.shift = (st & 1u) ? 1 : 0; ev.ctrl = (st & 4u) ? 1 : 0; ev.alt = (st & 8u) ? 1 : 0;
      gfx_evq_push_c(win, &ev);
    } else if (et == 22u) { /* ConfigureNotify */
      int nw = (int)gfx_get_u16le(e + 20);
      int nh = (int)gfx_get_u16le(e + 22);
      if (nw > 0 && nh > 0 && (nw != win->w || nh != win->h)) {
        win->w = nw; win->h = nh;
        GfxEvent ev; memset(&ev, 0, sizeof(ev));
        ev.kind = 3; ev.w = nw; ev.h = nh;
        gfx_evq_push_c(win, &ev);
      }
    } else if (et == 33u) { /* ClientMessage */
      u32 a0 = gfx_get_u32le(e + 12);
      if (a0 == win->x11_atom_del) {
        GfxEvent ev; memset(&ev, 0, sizeof(ev)); ev.kind = 4;
        gfx_evq_push_c(win, &ev);
      }
    }
    off += 32u;
  }
  if (off > 0) {
    memmove(win->x11_rx, win->x11_rx + off, win->x11_rx_len - off);
    win->x11_rx_len -= off;
  }
}

static void gfx_x11_close_c(GfxWin *win) {
  if (win->x11_fd >= 0) { close(win->x11_fd); win->x11_fd = -1; }
}

/* ==========================================================================
 * 3. Universal Localhost Web Window Backend (Works on EVERY OS!)
 * ========================================================================== */
static int gfx_web_open_c(GfxWin *win, int auto_launch) {
  int lfd = socket(AF_INET, SOCK_STREAM, 0);
  if (lfd < 0) return 0;
  int one = 1;
  setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  struct sockaddr_in sa;
  memset(&sa, 0, sizeof(sa));
  sa.sin_family = AF_INET;
  sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  sa.sin_port = 0;
  if (bind(lfd, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(lfd, 8) != 0) {
    close(lfd); return 0;
  }
  socklen_t slen = sizeof(sa);
  if (getsockname(lfd, (struct sockaddr *)&sa, &slen) != 0) { close(lfd); return 0; }
  win->web_lfd = lfd;
  win->web_port = (int)ntohs(sa.sin_port);
  snprintf(win->web_url, sizeof(win->web_url), "http://127.0.0.1:%d/", win->web_port);

  /* Initialize a blank dark BMP frame */
  GfxFb tmp; memset(&tmp, 0, sizeof(tmp));
  tmp.w = win->w; tmp.h = win->h;
  tmp.px = (u32 *)xcalloc((uz)win->w * (uz)win->h, sizeof(u32));
  for (uz i = 0; i < (uz)win->w * (uz)win->h; i++) tmp.px[i] = 0x181818FFu;
  gfx_store_last_frame_c(win, &tmp, 1);
  free(tmp.px);

  if (auto_launch) {
    pid_t pid = fork();
    if (pid == 0) {
      int devn = open("/dev/null", O_RDWR);
      if (devn >= 0) { dup2(devn, 0); dup2(devn, 1); dup2(devn, 2); close(devn); }
      char app_arg[160];
      snprintf(app_arg, sizeof(app_arg), "--app=%s", win->web_url);
      static cstr apps[] = { "chromium", "chromium-browser", "google-chrome", "brave-browser", "microsoft-edge", NULL };
      for (int i = 0; apps[i]; i++) execlp(apps[i], apps[i], app_arg, (char *)NULL);
#if defined(__APPLE__)
      execlp("open", "open", win->web_url, (char *)NULL);
#else
      execlp("xdg-open", "xdg-open", win->web_url, (char *)NULL);
#endif
      _exit(0);
    }
  }
  return 1;
}

static void gfx_web_serve_once_c(GfxWin *win, int timeout_ms) {
  if (win->web_lfd < 0) return;
  struct pollfd pfd; pfd.fd = win->web_lfd; pfd.events = POLLIN; pfd.revents = 0;
  if (poll(&pfd, 1, timeout_ms) <= 0 || !(pfd.revents & POLLIN)) return;
  int cfd = accept(win->web_lfd, NULL, NULL);
  if (cfd < 0) return;

  char req[8192];
  uz rlen = 0;
  struct pollfd cp; cp.fd = cfd; cp.events = POLLIN; cp.revents = 0;
  if (poll(&cp, 1, 200) > 0) {
    ssize_t r = read(cfd, req, sizeof(req) - 1u);
    if (r > 0) rlen = (uz)r;
  }
  req[rlen] = '\0';

  if (strncmp(req, "GET /frame.bmp", 14) == 0) {
    char hdr[256];
    int hl = snprintf(hdr, sizeof(hdr),
      "HTTP/1.1 200 OK\r\nContent-Type: image/bmp\r\nCache-Control: no-store\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
      win->last_bmp_len);
    gfx_write_all_fd(cfd, (const u8 *)hdr, (uz)hl);
    if (win->last_bmp && win->last_bmp_len > 0) gfx_write_all_fd(cfd, win->last_bmp, win->last_bmp_len);
  } else if (strncmp(req, "GET /meta", 9) == 0) {
    SB(js);
    sb_s(&js, "{\"seq\":"); gfx_sb_i64(&js, (i64)win->frame_seq);
    sb_s(&js, ",\"w\":"); gfx_sb_i64(&js, win->w);
    sb_s(&js, ",\"h\":"); gfx_sb_i64(&js, win->h);
    sb_s(&js, ",\"title\":"); sb_push_json_str(&js, win->title, strlen(win->title));
    sb_s(&js, "}");
    char hdr[256];
    int hl = snprintf(hdr, sizeof(hdr),
      "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
      js.len);
    gfx_write_all_fd(cfd, (const u8 *)hdr, (uz)hl);
    gfx_write_all_fd(cfd, (const u8 *)js.data, js.len);
    free(js.data);
  } else if (strncmp(req, "POST /event", 11) == 0) {
    cstr body = strstr(req, "\r\n\r\n");
    if (body) {
      body += 4;
      Val *evv = json_parse_str(body, strlen(body));
      if (!g_err && evv) {
        GfxEvent ge;
        if (gfx_val_to_event_c(evv, &ge)) gfx_evq_push_c(win, &ge);
      }
      g_err = 0; free(g_err_msg); g_err_msg = NULL;
    }
    cstr ok = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
    gfx_write_all_fd(cfd, (const u8 *)ok, strlen(ok));
  } else {
    SB(pg);
    sb_s(&pg, "<!doctype html><meta charset=utf-8><title>");
    sb_s(&pg, win->title);
    sb_s(&pg, "</title><style>html,body{margin:0;height:100%;background:#111;display:flex;align-items:center;justify-content:center;overflow:hidden}"
              "canvas{image-rendering:pixelated;box-shadow:0 8px 30px rgba(0,0,0,.6);outline:none;cursor:default}</style>"
              "<canvas id=c tabindex=0 width=");
    gfx_sb_i64(&pg, win->w); sb_s(&pg, " height="); gfx_sb_i64(&pg, win->h);
    sb_s(&pg, "></canvas><script>"
              "const c=document.getElementById('c'),x=c.getContext('2d');c.focus();"
              "let seq=-1,btns=0;"
              "function send(e){fetch('/event',{method:'POST',body:JSON.stringify(e)}).catch(()=>{});}"
              "function pos(e){const r=c.getBoundingClientRect();return [Math.floor((e.clientX-r.left)*c.width/r.width),Math.floor((e.clientY-r.top)*c.height/r.height)];}"
              "c.oncontextmenu=e=>e.preventDefault();"
              "c.onmousedown=e=>{const [px,py]=pos(e);const b=e.button===0?1:e.button===1?2:3;btns|=(1<<(b-1));send({type:'mouse',action:'down',button:b,buttons:btns,x:px,y:py,ctrl:e.ctrlKey,alt:e.altKey,shift:e.shiftKey});};"
              "window.onmouseup=e=>{if(!btns)return;const [px,py]=pos(e);const b=e.button===0?1:e.button===1?2:3;btns&=~(1<<(b-1));send({type:'mouse',action:'up',button:b,buttons:btns,x:px,y:py,ctrl:e.ctrlKey,alt:e.altKey,shift:e.shiftKey});};"
              "c.onmousemove=e=>{const [px,py]=pos(e);send({type:'mouse',action:btns?'drag':'move',button:0,buttons:btns,x:px,y:py,ctrl:e.ctrlKey,alt:e.altKey,shift:e.shiftKey});};"
              "c.onwheel=e=>{e.preventDefault();const [px,py]=pos(e);send({type:'mouse',action:e.deltaY<0?'wheel-up':'wheel-down',button:0,buttons:btns,x:px,y:py,ctrl:e.ctrlKey,alt:e.altKey,shift:e.shiftKey});};"
              "function kname(k){const m={Enter:'enter',Escape:'escape',' ':'space',Tab:'tab',Backspace:'backspace',Delete:'delete',ArrowUp:'up',ArrowDown:'down',ArrowLeft:'left',ArrowRight:'right',Home:'home',End:'end'};return m[k]||k;}"
              "window.onkeydown=e=>{const kn=kname(e.key);send({type:'key',action:e.repeat?'repeat':'down',key:kn,text:e.key.length===1?e.key:'',code:e.key.length===1?e.key.charCodeAt(0):0,ctrl:e.ctrlKey,alt:e.altKey,shift:e.shiftKey});};"
              "window.onkeyup=e=>{const kn=kname(e.key);send({type:'key',action:'up',key:kn,text:e.key.length===1?e.key:'',code:e.key.length===1?e.key.charCodeAt(0):0,ctrl:e.ctrlKey,alt:e.altKey,shift:e.shiftKey});};"
              "window.onbeforeunload=()=>navigator.sendBeacon('/event',JSON.stringify({type:'close'}));"
              "async function tick(){try{const m=await(await fetch('/meta')).json();if(m.title&&document.title!==m.title)document.title=m.title;if(m.seq!==seq){seq=m.seq;if(c.width!==m.w)c.width=m.w;if(c.height!==m.h)c.height=m.h;const im=new Image();im.onload=()=>x.drawImage(im,0,0);im.src='/frame.bmp?s='+seq;}}catch(e){}setTimeout(tick,30);}tick();"
              "</script>");
    char hdr[256];
    int hl = snprintf(hdr, sizeof(hdr),
      "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
      pg.len);
    gfx_write_all_fd(cfd, (const u8 *)hdr, (uz)hl);
    gfx_write_all_fd(cfd, (const u8 *)pg.data, pg.len);
    free(pg.data);
  }
  close(cfd);
}

static void gfx_web_close_c(GfxWin *win) {
  if (win->web_lfd >= 0) { close(win->web_lfd); win->web_lfd = -1; }
}
#endif /* !defined(_WIN32) */

/* ==========================================================================
 * 4. macOS Cocoa / AppKit (Pure C99 dlopen + objc_msgSend, ZERO -framework!)
 * ========================================================================== */
#if defined(__APPLE__) && !defined(__SHIMU_STAGE2__)
typedef struct { double x; double y; } MacPt;
typedef struct { double w; double h; } MacSz;
typedef struct { MacPt origin; MacSz size; } MacRect;

typedef void *(*MacGetClsFn)(const char *);
typedef void *(*MacSelFn)(const char *);
typedef void *(*MacMsg0Fn)(void *, void *);
typedef void *(*MacMsg1Fn)(void *, void *, void *);
typedef void  (*MacMsgBoolFn)(void *, void *, signed char);
typedef void  (*MacMsgIntFn)(void *, void *, long);
typedef unsigned long (*MacMsgRetULongFn)(void *, void *);
typedef signed char (*MacMsgRetBoolFn)(void *, void *);
typedef double (*MacMsgRetDblFn)(void *, void *);
typedef MacPt (*MacMsgRetPtFn)(void *, void *);
typedef void *(*MacInitWinFn)(void *, void *, MacRect, unsigned long, unsigned long, signed char);
typedef void *(*MacInitImgFn)(void *, void *, void *, MacSz);
typedef void *(*MacNextEvFn)(void *, void *, unsigned long, void *, void *, signed char);
typedef void *(*MacStrFn)(void *, void *, const char *);
typedef const char *(*MacUtf8Fn)(void *, void *);
typedef uint32_t (*MacMainDispFn)(void);
typedef void *(*MacCsRgbFn)(void);
typedef void *(*MacDpCreateFn)(void *, const void *, size_t, void *);
typedef void *(*MacCgImgCreateFn)(size_t, size_t, size_t, size_t, size_t, void *, uint32_t, void *, const double *, int, int);
typedef void  (*MacCfRelFn)(void *);

static struct {
  int init;
  int ok;
  MacGetClsFn get_cls;
  MacSelFn sel;
  void *msg_sym;
  MacMainDispFn main_disp;
  MacCsRgbFn cs_rgb;
  MacDpCreateFn dp_create;
  MacCgImgCreateFn cg_img_create;
  MacCfRelFn cf_rel;
} g_mac_gfx;

static void mac_load_sym(void *h, const char *name, void *dst, size_t sz) {
  void *p = dlsym(h, name);
  memcpy(dst, &p, sz);
}

static int gfx_cocoa_init_syms(void) {
  if (g_mac_gfx.init) return g_mac_gfx.ok;
  g_mac_gfx.init = 1;
  void *h_objc = dlopen("/usr/lib/libobjc.A.dylib", RTLD_LAZY);
  void *h_app  = dlopen("/System/Library/Frameworks/AppKit.framework/AppKit", RTLD_LAZY);
  void *h_cg   = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", RTLD_LAZY);
  if (!h_objc || !h_app || !h_cg) return 0;
  mac_load_sym(h_objc, "objc_getClass", &g_mac_gfx.get_cls, sizeof(g_mac_gfx.get_cls));
  mac_load_sym(h_objc, "sel_registerName", &g_mac_gfx.sel, sizeof(g_mac_gfx.sel));
  g_mac_gfx.msg_sym = dlsym(h_objc, "objc_msgSend");
  mac_load_sym(h_cg, "CGMainDisplayID", &g_mac_gfx.main_disp, sizeof(g_mac_gfx.main_disp));
  mac_load_sym(h_cg, "CGColorSpaceCreateDeviceRGB", &g_mac_gfx.cs_rgb, sizeof(g_mac_gfx.cs_rgb));
  mac_load_sym(h_cg, "CGDataProviderCreateWithData", &g_mac_gfx.dp_create, sizeof(g_mac_gfx.dp_create));
  mac_load_sym(h_cg, "CGImageCreate", &g_mac_gfx.cg_img_create, sizeof(g_mac_gfx.cg_img_create));
  mac_load_sym(h_cg, "CFRelease", &g_mac_gfx.cf_rel, sizeof(g_mac_gfx.cf_rel));
  if (!g_mac_gfx.get_cls || !g_mac_gfx.sel || !g_mac_gfx.msg_sym ||
      !g_mac_gfx.main_disp || !g_mac_gfx.cs_rgb || !g_mac_gfx.dp_create || !g_mac_gfx.cg_img_create)
    return 0;
  g_mac_gfx.ok = 1;
  return 1;
}

static int gfx_cocoa_available_c(void) {
  if (!gfx_cocoa_init_syms()) return 0;
  return g_mac_gfx.main_disp() != 0u ? 1 : 0;
}

static void *mac_nsstr(cstr s) {
  MacStrFn fn; memcpy(&fn, &g_mac_gfx.msg_sym, sizeof(fn));
  return fn(g_mac_gfx.get_cls("NSString"), g_mac_gfx.sel("stringWithUTF8String:"), s ? s : "");
}

static int gfx_cocoa_open_c(GfxWin *win) {
  if (!gfx_cocoa_available_c()) return 0;
  MacMsg0Fn m0; memcpy(&m0, &g_mac_gfx.msg_sym, sizeof(m0));
  MacMsg1Fn m1; memcpy(&m1, &g_mac_gfx.msg_sym, sizeof(m1));
  MacMsgIntFn mi; memcpy(&mi, &g_mac_gfx.msg_sym, sizeof(mi));
  MacMsgBoolFn mb; memcpy(&mb, &g_mac_gfx.msg_sym, sizeof(mb));
  MacInitWinFn iw; memcpy(&iw, &g_mac_gfx.msg_sym, sizeof(iw));

  void *app = m0(g_mac_gfx.get_cls("NSApplication"), g_mac_gfx.sel("sharedApplication"));
  if (!app) return 0;
  mi(app, g_mac_gfx.sel("setActivationPolicy:"), 0); /* Regular app */
  MacRect rect = { { 100.0, 100.0 }, { (double)win->w, (double)win->h } };
  void *wobj = m0(g_mac_gfx.get_cls("NSWindow"), g_mac_gfx.sel("alloc"));
  /* styleMask: Titled(1)|Closable(2)|Miniaturizable(4)|Resizable(8) = 15, backing: Buffered = 2 */
  wobj = iw(wobj, g_mac_gfx.sel("initWithContentRect:styleMask:backing:defer:"), rect, 15UL, 2UL, 0);
  if (!wobj) return 0;
  mb(wobj, g_mac_gfx.sel("setReleasedWhenClosed:"), 0);
  mb(wobj, g_mac_gfx.sel("setAcceptsMouseMovedEvents:"), 1);
  m1(wobj, g_mac_gfx.sel("setTitle:"), mac_nsstr(win->title));

  void *iv = m0(m0(g_mac_gfx.get_cls("NSImageView"), g_mac_gfx.sel("alloc")), g_mac_gfx.sel("init"));
  m1(wobj, g_mac_gfx.sel("setContentView:"), iv);
  m1(wobj, g_mac_gfx.sel("makeKeyAndOrderFront:"), NULL);
  mb(app, g_mac_gfx.sel("activateIgnoringOtherApps:"), 1);

  win->mac_app  = app;
  win->mac_win  = wobj;
  win->mac_view = iv;
  win->mac_cs   = g_mac_gfx.cs_rgb();
  return 1;
}

static void gfx_cocoa_present_c(GfxWin *win, GfxFb *fb) {
  if (!win->mac_view || !win->mac_cs) return;
  uz n = (uz)fb->w * (uz)fb->h;
  u8 *rgba = (u8 *)xcalloc(n * 4u, 1);
  for (uz i = 0; i < n; i++) {
    u32 c = fb->px[i];
    rgba[i * 4 + 0] = (u8)((c >> 24) & 0xFFu);
    rgba[i * 4 + 1] = (u8)((c >> 16) & 0xFFu);
    rgba[i * 4 + 2] = (u8)((c >> 8) & 0xFFu);
    rgba[i * 4 + 3] = 0xFFu;
  }
  void *dp = g_mac_gfx.dp_create(NULL, rgba, n * 4u, NULL);
  void *cg = g_mac_gfx.cg_img_create((size_t)fb->w, (size_t)fb->h, 8, 32, (size_t)fb->w * 4u,
                                     win->mac_cs, 1u /* kCGImageAlphaPremultipliedLast */, dp, NULL, 0, 0);
  MacMsg0Fn m0; memcpy(&m0, &g_mac_gfx.msg_sym, sizeof(m0));
  MacMsg1Fn m1; memcpy(&m1, &g_mac_gfx.msg_sym, sizeof(m1));
  MacInitImgFn ii; memcpy(&ii, &g_mac_gfx.msg_sym, sizeof(ii));
  MacSz sz = { (double)fb->w, (double)fb->h };
  void *nsimg = ii(m0(g_mac_gfx.get_cls("NSImage"), g_mac_gfx.sel("alloc")),
                   g_mac_gfx.sel("initWithCGImage:size:"), cg, sz);
  m1(win->mac_view, g_mac_gfx.sel("setImage:"), nsimg);
  m0(nsimg, g_mac_gfx.sel("release"));
  if (cg && g_mac_gfx.cf_rel) g_mac_gfx.cf_rel(cg);
  if (dp && g_mac_gfx.cf_rel) g_mac_gfx.cf_rel(dp);
  free(rgba);
}

static void gfx_cocoa_drain_c(GfxWin *win, int timeout_ms) {
  if (!win->mac_app || !win->mac_win) return;
  MacMsg0Fn m0; memcpy(&m0, &g_mac_gfx.msg_sym, sizeof(m0));
  MacMsg1Fn m1; memcpy(&m1, &g_mac_gfx.msg_sym, sizeof(m1));
  MacMsgRetBoolFn mrb; memcpy(&mrb, &g_mac_gfx.msg_sym, sizeof(mrb));
  MacMsgRetULongFn mru; memcpy(&mru, &g_mac_gfx.msg_sym, sizeof(mru));
  MacMsgRetPtFn mrp; memcpy(&mrp, &g_mac_gfx.msg_sym, sizeof(mrp));
  MacMsgRetDblFn mrd; memcpy(&mrd, &g_mac_gfx.msg_sym, sizeof(mrd));
  MacNextEvFn mne; memcpy(&mne, &g_mac_gfx.msg_sym, sizeof(mne));
  MacUtf8Fn mu8; memcpy(&mu8, &g_mac_gfx.msg_sym, sizeof(mu8));

  if (!mrb(win->mac_win, g_mac_gfx.sel("isVisible"))) {
    GfxEvent ev; memset(&ev, 0, sizeof(ev)); ev.kind = 4;
    gfx_evq_push_c(win, &ev);
    return;
  }
  void *mode = mac_nsstr("kCFRunLoopDefaultMode");
  void *until = m0(g_mac_gfx.get_cls("NSDate"), g_mac_gfx.sel("distantPast"));
  (void)timeout_ms;
  for (int k = 0; k < 64; k++) {
    void *ne = mne(win->mac_app, g_mac_gfx.sel("nextEventMatchingMask:untilDate:inMode:dequeue:"),
                   0xFFFFFFFFFFFFFFFFUL, until, mode, 1);
    if (!ne) break;
    unsigned long et = mru(ne, g_mac_gfx.sel("type"));
    unsigned long mf = mru(ne, g_mac_gfx.sel("modifierFlags"));
    int sh = (mf & (1UL << 17)) ? 1 : 0;
    int ct = (mf & (1UL << 18)) ? 1 : 0;
    int al = (mf & (1UL << 19)) ? 1 : 0;
    if (et == 1 || et == 2 || et == 3 || et == 4 || et == 5 || et == 6 || et == 7 || et == 22 || et == 25 || et == 26) {
      MacPt pt = mrp(ne, g_mac_gfx.sel("locationInWindow"));
      int px = (int)pt.x;
      int py = win->h - 1 - (int)pt.y;
      win->mx = px; win->my = py;
      GfxEvent ev; memset(&ev, 0, sizeof(ev));
      ev.kind = 1; ev.x = px; ev.y = py; ev.ctrl = ct; ev.alt = al; ev.shift = sh;
      if (et == 1 || et == 3 || et == 25) {
        int b = (et == 1) ? 1 : (et == 3 ? 3 : 2);
        win->mbuttons |= (1 << (b - 1));
        snprintf(ev.action, sizeof(ev.action), "down"); ev.button = b;
      } else if (et == 2 || et == 4 || et == 26) {
        int b = (et == 2) ? 1 : (et == 4 ? 3 : 2);
        win->mbuttons &= ~(1 << (b - 1));
        snprintf(ev.action, sizeof(ev.action), "up"); ev.button = b;
      } else if (et == 22) {
        double dy = mrd(ne, g_mac_gfx.sel("scrollingDeltaY"));
        snprintf(ev.action, sizeof(ev.action), "%s", dy >= 0.0 ? "wheel-up" : "wheel-down");
      } else {
        snprintf(ev.action, sizeof(ev.action), "%s", win->mbuttons ? "drag" : "move");
      }
      ev.buttons = win->mbuttons;
      gfx_evq_push_c(win, &ev);
    } else if (et == 10 || et == 11) { /* keyDown / keyUp */
      void *cs = m0(ne, g_mac_gfx.sel("characters"));
      const char *u8s = cs ? mu8(cs, g_mac_gfx.sel("UTF8String")) : "";
      GfxEvent ev; memset(&ev, 0, sizeof(ev));
      ev.kind = 2; snprintf(ev.action, sizeof(ev.action), "%s", et == 10 ? "down" : "up");
      ev.ctrl = ct; ev.alt = al; ev.shift = sh;
      if (u8s && u8s[0]) {
        u8 c0 = (u8)u8s[0];
        if (c0 == 13) snprintf(ev.key, sizeof(ev.key), "enter");
        else if (c0 == 27) snprintf(ev.key, sizeof(ev.key), "escape");
        else if (c0 == 9)  snprintf(ev.key, sizeof(ev.key), "tab");
        else if (c0 == 127 || c0 == 8) snprintf(ev.key, sizeof(ev.key), "backspace");
        else if (c0 == 32) { snprintf(ev.key, sizeof(ev.key), "space"); snprintf(ev.text, sizeof(ev.text), " "); ev.code = 32; }
        else if (c0 >= 33 && c0 <= 126) { snprintf(ev.key, sizeof(ev.key), "%c", (char)c0); snprintf(ev.text, sizeof(ev.text), "%c", (char)c0); ev.code = c0; }
        else snprintf(ev.key, sizeof(ev.key), "key-%u", (unsigned)c0);
      }
      gfx_evq_push_c(win, &ev);
    }
    m1(win->mac_app, g_mac_gfx.sel("sendEvent:"), ne);
  }
}

static void gfx_cocoa_close_c(GfxWin *win) {
  if (win->mac_win) {
    MacMsg0Fn m0; memcpy(&m0, &g_mac_gfx.msg_sym, sizeof(m0));
    m0(win->mac_win, g_mac_gfx.sel("close"));
    win->mac_win = NULL;
  }
  if (win->mac_cs && g_mac_gfx.cf_rel) { g_mac_gfx.cf_rel(win->mac_cs); win->mac_cs = NULL; }
}
#elif defined(__APPLE__)
/* Stage-2 C99 subset does not pass/return Objective-C structs (NSRect/CGPoint) by value. */
static int gfx_cocoa_available_c(void) { return 0; }
static int gfx_cocoa_open_c(GfxWin *win) { (void)win; return 0; }
static void gfx_cocoa_present_c(GfxWin *win, GfxFb *fb) { (void)win; (void)fb; }
static void gfx_cocoa_drain_c(GfxWin *win, int timeout_ms) { (void)win; (void)timeout_ms; }
static void gfx_cocoa_close_c(GfxWin *win) { (void)win; }
#endif /* defined(__APPLE__) */

/* ==========================================================================
 * 5. Windows Win32 GDI Backend (#if defined(_WIN32))
 * ========================================================================== */
#if defined(_WIN32)
static GfxWin *g_w32_active = NULL;
static LRESULT CALLBACK gfx_w32_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  GfxWin *win = g_w32_active;
  if (msg == WM_CLOSE || msg == WM_DESTROY) {
    if (win) {
      win->w32_closed = 1;
      GfxEvent ev; memset(&ev, 0, sizeof(ev)); ev.kind = 4;
      gfx_evq_push_c(win, &ev);
    }
    return 0;
  }
  if (win && (msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ||
              msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP || msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP || msg == WM_MOUSEWHEEL)) {
    GfxEvent ev; memset(&ev, 0, sizeof(ev));
    ev.kind = 1;
    ev.x = (int)(short)(lp & 0xFFFF);
    ev.y = (int)(short)((lp >> 16) & 0xFFFF);
    win->mx = ev.x; win->my = ev.y;
    if (msg == WM_LBUTTONDOWN) { win->mbuttons |= 1; ev.button = 1; snprintf(ev.action, sizeof(ev.action), "down"); }
    else if (msg == WM_LBUTTONUP) { win->mbuttons &= ~1; ev.button = 1; snprintf(ev.action, sizeof(ev.action), "up"); }
    else if (msg == WM_MBUTTONDOWN) { win->mbuttons |= 2; ev.button = 2; snprintf(ev.action, sizeof(ev.action), "down"); }
    else if (msg == WM_MBUTTONUP) { win->mbuttons &= ~2; ev.button = 2; snprintf(ev.action, sizeof(ev.action), "up"); }
    else if (msg == WM_RBUTTONDOWN) { win->mbuttons |= 4; ev.button = 3; snprintf(ev.action, sizeof(ev.action), "down"); }
    else if (msg == WM_RBUTTONUP) { win->mbuttons &= ~4; ev.button = 3; snprintf(ev.action, sizeof(ev.action), "up"); }
    else if (msg == WM_MOUSEWHEEL) { short d = (short)HIWORD(wp); snprintf(ev.action, sizeof(ev.action), "%s", d >= 0 ? "wheel-up" : "wheel-down"); }
    else snprintf(ev.action, sizeof(ev.action), "%s", win->mbuttons ? "drag" : "move");
    ev.buttons = win->mbuttons;
    gfx_evq_push_c(win, &ev);
    return 0;
  }
  if (win && (msg == WM_KEYDOWN || msg == WM_KEYUP)) {
    GfxEvent ev; memset(&ev, 0, sizeof(ev));
    ev.kind = 2; snprintf(ev.action, sizeof(ev.action), "%s", msg == WM_KEYDOWN ? "down" : "up");
    if (wp == VK_RETURN) snprintf(ev.key, sizeof(ev.key), "enter");
    else if (wp == VK_ESCAPE) snprintf(ev.key, sizeof(ev.key), "escape");
    else if (wp == VK_SPACE) { snprintf(ev.key, sizeof(ev.key), "space"); snprintf(ev.text, sizeof(ev.text), " "); ev.code = 32; }
    else if (wp == VK_BACK) snprintf(ev.key, sizeof(ev.key), "backspace");
    else if (wp == VK_TAB) snprintf(ev.key, sizeof(ev.key), "tab");
    else if (wp == VK_UP) snprintf(ev.key, sizeof(ev.key), "up");
    else if (wp == VK_DOWN) snprintf(ev.key, sizeof(ev.key), "down");
    else if (wp == VK_LEFT) snprintf(ev.key, sizeof(ev.key), "left");
    else if (wp == VK_RIGHT) snprintf(ev.key, sizeof(ev.key), "right");
    else if (wp >= 32 && wp <= 126) { snprintf(ev.key, sizeof(ev.key), "%c", (char)tolower((int)wp)); snprintf(ev.text, sizeof(ev.text), "%c", (char)tolower((int)wp)); ev.code = (i64)tolower((int)wp); }
    else snprintf(ev.key, sizeof(ev.key), "vk-%u", (unsigned)wp);
    gfx_evq_push_c(win, &ev);
    return 0;
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

static int gfx_win32_open_c(GfxWin *win) {
  WNDCLASSA wc; memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = gfx_w32_wndproc;
  wc.hInstance = GetModuleHandleA(NULL);
  wc.lpszClassName = "ShimuGfxClass";
  RegisterClassA(&wc);
  RECT r = { 0, 0, win->w, win->h };
  AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
  g_w32_active = win;
  win->w32_hwnd = CreateWindowExA(0, "ShimuGfxClass", win->title, WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                  CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                                  NULL, NULL, wc.hInstance, NULL);
  if (!win->w32_hwnd) return 0;
  win->w32_hdc = GetDC(win->w32_hwnd);
  return 1;
}

static void gfx_win32_present_c(GfxWin *win, GfxFb *fb) {
  if (!win->w32_hdc) return;
  BITMAPINFO bi; memset(&bi, 0, sizeof(bi));
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = fb->w;
  bi.bmiHeader.biHeight = -fb->h; /* top-down */
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  uz n = (uz)fb->w * (uz)fb->h;
  u8 *bgra = (u8 *)xcalloc(n * 4u, 1);
  for (uz i = 0; i < n; i++) {
    u32 c = fb->px[i];
    bgra[i * 4 + 0] = (u8)((c >> 8) & 0xFFu);
    bgra[i * 4 + 1] = (u8)((c >> 16) & 0xFFu);
    bgra[i * 4 + 2] = (u8)((c >> 24) & 0xFFu);
    bgra[i * 4 + 3] = 0xFFu;
  }
  StretchDIBits(win->w32_hdc, 0, 0, win->w, win->h, 0, 0, fb->w, fb->h, bgra, &bi, DIB_RGB_COLORS, SRCCOPY);
  free(bgra);
}

static void gfx_win32_drain_c(GfxWin *win) {
  MSG m;
  while (PeekMessageA(&m, win->w32_hwnd, 0, 0, PM_REMOVE)) {
    TranslateMessage(&m);
    DispatchMessageA(&m);
  }
}

static void gfx_win32_close_c(GfxWin *win) {
  if (win->w32_hwnd) {
    if (win->w32_hdc) { ReleaseDC(win->w32_hwnd, win->w32_hdc); win->w32_hdc = NULL; }
    DestroyWindow(win->w32_hwnd);
    win->w32_hwnd = NULL;
  }
}
#endif

/* ==========================================================================
 * 6. Terminal Truecolor Half-Block + SGR Mouse Backend (Works over SSH!)
 * ========================================================================== */
static int gfx_tty_open_c(GfxWin *win) {
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
  if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) return 0;
  if (g_tty_raw_depth == 0) {
    if (tcgetattr(STDIN_FILENO, &g_tty_saved) == 0) {
      g_tty_has_saved = 1;
      struct termios raw = g_tty_saved;
      raw.c_iflag &= (tcflag_t)~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
      raw.c_lflag &= (tcflag_t)~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
      raw.c_cflag &= (tcflag_t)~(CSIZE | PARENB);
      raw.c_cflag |= CS8;
      raw.c_cc[VMIN] = 0;
      raw.c_cc[VTIME] = 0;
      (void)tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }
    g_tty_seq_alt = 1; g_tty_seq_cursor = 1; g_tty_seq_kitty = 1; g_tty_seq_mouse = 1;
    tty_emit_raw_str_c("\x1b[?1049h\x1b[?25l\x1b[>3u\x1b[?1000h\x1b[?1002h\x1b[?1006h\x1b[2J\x1b[H");
    if (!g_tty_atexit_reg) { atexit(tty_raw_atexit_c); g_tty_atexit_reg = 1; }
    tty_raw_install_sigs_c();
  }
  g_tty_raw_depth++;
  win->tty_active = 1;
  {
    char tb[320];
    snprintf(tb, sizeof(tb), "\x1b]0;%s\x07", win->title);
    tty_emit_raw_str_c(tb);
  }
  return 1;
#else
  (void)win;
  return 0;
#endif
}

static void gfx_tty_present_c(GfxWin *win, GfxFb *fb) {
  int cols = 80, rows = 24;
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
  struct winsize ws;
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
    cols = (int)ws.ws_col;
    rows = (int)ws.ws_row;
  }
#endif
  win->tty_draw_w = fb->w < cols ? fb->w : cols;
  win->tty_draw_h = fb->h < rows * 2 ? fb->h : rows * 2;
  uz alen = 0;
  char *ansi = gfx_encode_ansi_c(fb, cols, rows, &alen);
  tty_emit_raw_str_c("\x1b[H");
  if (ansi && alen > 0) tty_emit_raw_str_c(ansi);
  free(ansi);
}

static void gfx_tty_drain_c(GfxWin *win, int timeout_ms, Env *env) {
  Val *ev = tty_read_event_c((i64)timeout_ms, env);
  if (!ev || ev->type != T_MAP) return;
  int f = 0;
  Val *tv = mget(ev, "type", &f);
  if (!f || tv->type != T_STR) return;
  if (STREQ(tv->u.str.s, "timeout")) return;
  if (STREQ(tv->u.str.s, "eof")) {
    GfxEvent ge; memset(&ge, 0, sizeof(ge)); ge.kind = 4;
    gfx_evq_push_c(win, &ge);
    return;
  }
  if (STREQ(tv->u.str.s, "mouse")) {
    GfxEvent ge; memset(&ge, 0, sizeof(ge));
    ge.kind = 1;
    Val *av = mget(ev, "action", &f);
    snprintf(ge.action, sizeof(ge.action), "%s", (f && av->type == T_STR) ? av->u.str.s : "move");
    Val *bv = mget(ev, "button", &f);
    int b = (f && bv->type == T_INT) ? (int)bv->u.i : 0;
    ge.button = (b >= 1 && b <= 3) ? b : 0;
    if (STREQ(ge.action, "down") && ge.button > 0) win->mbuttons |= (1 << (ge.button - 1));
    else if (STREQ(ge.action, "up") && ge.button > 0) win->mbuttons &= ~(1 << (ge.button - 1));
    ge.buttons = win->mbuttons;
    Val *xv = mget(ev, "x", &f); int cx = (f && xv->type == T_INT) ? (int)xv->u.i - 1 : 0;
    Val *yv = mget(ev, "y", &f); int cy = (f && yv->type == T_INT) ? (int)yv->u.i - 1 : 0;
    int dw = win->tty_draw_w > 0 ? win->tty_draw_w : win->w;
    int dh = win->tty_draw_h > 0 ? win->tty_draw_h : win->h;
    ge.x = dw > 0 ? (int)(((i64)cx * (i64)win->w) / (i64)dw) : cx;
    ge.y = dh > 0 ? (int)(((i64)(cy * 2) * (i64)win->h) / (i64)dh) : cy * 2;
    if (ge.x < 0) ge.x = 0;
    if (ge.x >= win->w) ge.x = win->w - 1;
    if (ge.y < 0) ge.y = 0;
    if (ge.y >= win->h) ge.y = win->h - 1;
    Val *mv;
    mv = mget(ev, "ctrl", &f);  if (f) ge.ctrl = is_truthy(mv);
    mv = mget(ev, "alt", &f);   if (f) ge.alt = is_truthy(mv);
    mv = mget(ev, "shift", &f); if (f) ge.shift = is_truthy(mv);
    gfx_evq_push_c(win, &ge);
  } else {
    GfxEvent ge; memset(&ge, 0, sizeof(ge));
    ge.kind = 2;
    snprintf(ge.action, sizeof(ge.action), "%s", tv->u.str.s);
    Val *kv = mget(ev, "key", &f);
    if (f && kv->type == T_STR) snprintf(ge.key, sizeof(ge.key), "%s", kv->u.str.s);
    Val *cv = mget(ev, "code", &f);
    ge.code = (f && cv->type == T_INT) ? cv->u.i : 0;
    if (ge.code >= 32 && ge.code <= 126) snprintf(ge.text, sizeof(ge.text), "%c", (char)ge.code);
    Val *mv;
    mv = mget(ev, "ctrl", &f);  if (f) ge.ctrl = is_truthy(mv);
    mv = mget(ev, "alt", &f);   if (f) ge.alt = is_truthy(mv);
    mv = mget(ev, "shift", &f); if (f) ge.shift = is_truthy(mv);
    if (ge.ctrl && STREQ(ge.key, "c") && STREQ(ge.action, "down")) {
      GfxEvent ce; memset(&ce, 0, sizeof(ce)); ce.kind = 4;
      gfx_evq_push_c(win, &ce);
    } else {
      gfx_evq_push_c(win, &ge);
    }
  }
}

static void gfx_tty_close_c(GfxWin *win) {
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
  if (win->tty_active) {
    win->tty_active = 0;
    if (g_tty_raw_depth > 0) {
      g_tty_raw_depth--;
      if (g_tty_raw_depth == 0) {
        tty_raw_restore_os_c(g_tty_seq_kitty, g_tty_seq_alt, g_tty_seq_cursor, g_tty_seq_mouse);
        tty_raw_restore_sigs_c();
        g_tty_seq_kitty = g_tty_seq_alt = g_tty_seq_cursor = g_tty_seq_mouse = 0;
      }
    }
  }
#else
  (void)win;
#endif
}

/* ==========================================================================
 * 7. Window Lifecycle, Backends Discovery & Unified Cleanup
 * ========================================================================== */
static void gfx_close_win_internal_c(GfxWin *win) {
  if (!win || !win->used) return;
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__) && !defined(__shivm__)
  if (win->backend == GFX_BK_WAYLAND) gfx_wayland_close_c(win);
#endif
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
  if (win->backend == GFX_BK_X11) gfx_x11_close_c(win);
  else if (win->backend == GFX_BK_WEB) gfx_web_close_c(win);
#endif
#if defined(__APPLE__)
  if (win->backend == GFX_BK_COCOA) gfx_cocoa_close_c(win);
#endif
#if defined(_WIN32)
  if (win->backend == GFX_BK_WIN32) gfx_win32_close_c(win);
#endif
  if (win->backend == GFX_BK_TTY) gfx_tty_close_c(win);
  free(win->last_px);  win->last_px = NULL;
  free(win->last_bmp); win->last_bmp = NULL;
  win->last_bmp_len = 0;
  win->used = 0;
}

static void gfx_atexit_cleanup_c(void) {
  for (int i = 0; i < GFX_MAX_WINS; i++) {
    if (g_gfx_wins[i].used) gfx_close_win_internal_c(&g_gfx_wins[i]);
  }
}

static GfxWin *gfx_get_win_c(cstr fn, Val *v) {
  if (!v || v->type != T_MAP) { rerr("%s: expected window handle map", fn); return NULL; }
  int f = 0;
  Val *idv = mget(v, "id", &f);
  if (!f || idv->type != T_INT) { rerr("%s: invalid window handle", fn); return NULL; }
  i64 id = idv->u.i;
  for (int i = 0; i < GFX_MAX_WINS; i++) {
    if (g_gfx_wins[i].used && g_gfx_wins[i].id == id) return &g_gfx_wins[i];
  }
  rerr("%s: window #%lld not found or closed", fn, id);
  return NULL;
}

static cstr gfx_detect_default_backend_c(void) {
#if defined(__wasm__)
  return "browser";
#elif defined(__shivm__)
  return "headless";
#elif defined(_WIN32)
  return "win32";
#elif defined(__APPLE__)
  if (gfx_cocoa_available_c()) return "cocoa";
  if (gfx_x11_available_c()) return "x11";
  if (isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)) return "tty";
  return "headless";
#else
  if (gfx_wayland_available_c()) return "wayland";
  if (gfx_x11_available_c()) return "x11";
  if (isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)) return "tty";
  return "headless";
#endif
}

/* ==========================================================================
 * 8. Builtin Dispatcher: call_builtin_gfx_c
 * ========================================================================== */
static Val *call_builtin_gfx_c(cstr name, Val **args, uz argc, Env *env) {
  (void)env;

  FN("gfx/backends") {
    CHK_AC(0, 0);
    Val *m = mkm();
#if defined(__wasm__) || defined(__shivm__)
    mput(m, "wayland",  V_FALSE);
    mput(m, "x11",      V_FALSE);
    mput(m, "cocoa",    V_FALSE);
    mput(m, "win32",    V_FALSE);
    mput(m, "web",      V_FALSE);
    mput(m, "tty",      V_FALSE);
    mput(m, "browser",  V_TRUE);
#elif defined(_WIN32)
    mput(m, "wayland",  V_FALSE);
    mput(m, "x11",      V_FALSE);
    mput(m, "cocoa",    V_FALSE);
    mput(m, "win32",    V_TRUE);
    mput(m, "web",      V_FALSE);
    mput(m, "tty",      V_FALSE);
    mput(m, "browser",  V_FALSE);
#elif defined(__APPLE__)
    mput(m, "wayland",  V_FALSE);
    mput(m, "x11",      mk_bool(gfx_x11_available_c()));
    mput(m, "cocoa",    mk_bool(gfx_cocoa_available_c()));
    mput(m, "win32",    V_FALSE);
    mput(m, "web",      V_TRUE);
    mput(m, "tty",      mk_bool(isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)));
    mput(m, "browser",  V_FALSE);
#else
    mput(m, "wayland",  mk_bool(gfx_wayland_available_c()));
    mput(m, "x11",      mk_bool(gfx_x11_available_c()));
    mput(m, "cocoa",    V_FALSE);
    mput(m, "win32",    V_FALSE);
    mput(m, "web",      V_TRUE);
    mput(m, "tty",      mk_bool(isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)));
    mput(m, "browser",  V_FALSE);
#endif
    mput(m, "headless", V_TRUE);
    mputs(m, "default", gfx_detect_default_backend_c());
    return m;
  }

  FN("gfx/fb") {
    CHK_AC(2, 3);
    EXP_T(0, T_INT); EXP_T(1, T_INT);
    i64 w = args[0]->u.i, h = args[1]->u.i;
    if (w < 1 || h < 1 || w > GFX_MAX_DIM || h > GFX_MAX_DIM || (u64)w * (u64)h > GFX_MAX_PIXELS)
      RERR("gfx/fb: invalid dimensions %lldx%lld", w, h);
    u32 col = 0x000000FFu;
    if (argc == 3 && !gfx_parse_color_c(args[2], &col))
      RERR("gfx/fb: invalid color");
    int slot = -1;
    for (int i = 0; i < GFX_MAX_FBS; i++) {
      if (!g_gfx_fbs[i].used) { slot = i; break; }
    }
    if (slot < 0) RERR("gfx/fb: max open framebuffers (%d) reached", GFX_MAX_FBS);
    GfxFb *fb = &g_gfx_fbs[slot];
    uz npix = (uz)w * (uz)h;
    fb->px = (u32 *)xcalloc(npix, sizeof(u32));
    for (uz i = 0; i < npix; i++) fb->px[i] = col;
    fb->used = 1;
    fb->id = g_gfx_next_fb_id++;
    fb->w = (int)w;
    fb->h = (int)h;
    Val *m = mkm();
    mputi(m, "id", fb->id);
    mputi(m, "w", fb->w);
    mputi(m, "h", fb->h);
    return m;
  }

  FN("gfx/fb-free") {
    CHK_AC(1, 1);
    if (args[0]->type != T_MAP) RERR("gfx/fb-free: expected framebuffer handle");
    int f = 0; Val *idv = mget(args[0], "id", &f);
    if (!f || idv->type != T_INT) RERR("gfx/fb-free: invalid framebuffer handle");
    i64 id = idv->u.i;
    for (int i = 0; i < GFX_MAX_FBS; i++) {
      if (g_gfx_fbs[i].used && g_gfx_fbs[i].id == id) {
        free(g_gfx_fbs[i].px);
        g_gfx_fbs[i].px = NULL;
        g_gfx_fbs[i].used = 0;
        break;
      }
    }
    return V_TRUE;
  }

  FN("gfx/clear") {
    CHK_AC(2, 2);
    GfxFb *fb = gfx_get_fb_c("gfx/clear", args[0]); CHK_ERR();
    u32 col = 0;
    if (!gfx_parse_color_c(args[1], &col)) RERR("gfx/clear: invalid color");
    uz npix = (uz)fb->w * (uz)fb->h;
    for (uz i = 0; i < npix; i++) fb->px[i] = col;
    return args[0];
  }

  FN("gfx/pixel") {
    CHK_AC(4, 4);
    GfxFb *fb = gfx_get_fb_c("gfx/pixel", args[0]); CHK_ERR();
    EXP_T(1, T_INT); EXP_T(2, T_INT);
    u32 col = 0;
    if (!gfx_parse_color_c(args[3], &col)) RERR("gfx/pixel: invalid color");
    gfx_put_px_c(fb, (int)args[1]->u.i, (int)args[2]->u.i, col);
    return args[0];
  }

  FN("gfx/get-pixel") {
    CHK_AC(3, 3);
    GfxFb *fb = gfx_get_fb_c("gfx/get-pixel", args[0]); CHK_ERR();
    EXP_T(1, T_INT); EXP_T(2, T_INT);
    int x = (int)args[1]->u.i, y = (int)args[2]->u.i;
    if (x < 0 || y < 0 || x >= fb->w || y >= fb->h) return mki(0);
    return mki((i64)fb->px[(uz)y * (uz)fb->w + (uz)x]);
  }

  FN("gfx/rect") {
    CHK_AC(6, 7);
    GfxFb *fb = gfx_get_fb_c("gfx/rect", args[0]); CHK_ERR();
    EXP_T(1, T_INT); EXP_T(2, T_INT); EXP_T(3, T_INT); EXP_T(4, T_INT);
    u32 col = 0;
    if (!gfx_parse_color_c(args[5], &col)) RERR("gfx/rect: invalid color");
    int fill = (argc == 7) ? is_truthy(args[6]) : 1;
    if (fill) gfx_fill_rect_c(fb, (int)args[1]->u.i, (int)args[2]->u.i, (int)args[3]->u.i, (int)args[4]->u.i, col);
    else      gfx_stroke_rect_c(fb, (int)args[1]->u.i, (int)args[2]->u.i, (int)args[3]->u.i, (int)args[4]->u.i, col);
    return args[0];
  }

  FN("gfx/line") {
    CHK_AC(6, 7);
    GfxFb *fb = gfx_get_fb_c("gfx/line", args[0]); CHK_ERR();
    EXP_T(1, T_INT); EXP_T(2, T_INT); EXP_T(3, T_INT); EXP_T(4, T_INT);
    u32 col = 0;
    if (!gfx_parse_color_c(args[5], &col)) RERR("gfx/line: invalid color");
    int thick = 1;
    if (argc == 7) { EXP_T(6, T_INT); thick = (int)args[6]->u.i; }
    gfx_draw_line_c(fb, (int)args[1]->u.i, (int)args[2]->u.i, (int)args[3]->u.i, (int)args[4]->u.i, col, thick);
    return args[0];
  }

  FN("gfx/circle") {
    CHK_AC(5, 6);
    GfxFb *fb = gfx_get_fb_c("gfx/circle", args[0]); CHK_ERR();
    EXP_T(1, T_INT); EXP_T(2, T_INT); EXP_T(3, T_INT);
    u32 col = 0;
    if (!gfx_parse_color_c(args[4], &col)) RERR("gfx/circle: invalid color");
    int fill = (argc == 6) ? is_truthy(args[5]) : 1;
    gfx_draw_circle_c(fb, (int)args[1]->u.i, (int)args[2]->u.i, (int)args[3]->u.i, col, fill);
    return args[0];
  }

  FN("gfx/ellipse") {
    CHK_AC(6, 7);
    GfxFb *fb = gfx_get_fb_c("gfx/ellipse", args[0]); CHK_ERR();
    EXP_T(1, T_INT); EXP_T(2, T_INT); EXP_T(3, T_INT); EXP_T(4, T_INT);
    u32 col = 0;
    if (!gfx_parse_color_c(args[5], &col)) RERR("gfx/ellipse: invalid color");
    int fill = (argc == 7) ? is_truthy(args[6]) : 1;
    gfx_draw_ellipse_c(fb, (int)args[1]->u.i, (int)args[2]->u.i, (int)args[3]->u.i, (int)args[4]->u.i, col, fill);
    return args[0];
  }

  FN("gfx/poly") {
    CHK_AC(3, 4);
    GfxFb *fb = gfx_get_fb_c("gfx/poly", args[0]); CHK_ERR();
    EXP_T(1, T_LIST);
    u32 col = 0;
    if (!gfx_parse_color_c(args[2], &col)) RERR("gfx/poly: invalid color");
    int fill = (argc == 4) ? is_truthy(args[3]) : 1;
    uz n = LL(args[1]);
    if (n > 0) {
      int *xs = (int *)xcalloc(n, sizeof(int));
      int *ys = (int *)xcalloc(n, sizeof(int));
      for (uz i = 0; i < n; i++) {
        Val *pt = LI(args[1], i);
        if (pt->type != T_LIST || LL(pt) < 2 || LI(pt, 0)->type != T_INT || LI(pt, 1)->type != T_INT) {
          free(xs); free(ys);
          RERR("gfx/poly: each point must be a (x y) int pair");
        }
        xs[i] = (int)LI(pt, 0)->u.i;
        ys[i] = (int)LI(pt, 1)->u.i;
      }
      gfx_draw_poly_c(fb, xs, ys, n, col, fill);
      free(xs); free(ys);
    }
    return args[0];
  }

  FN("gfx/text") {
    CHK_AC(5, 7);
    GfxFb *fb = gfx_get_fb_c("gfx/text", args[0]); CHK_ERR();
    EXP_T(1, T_INT); EXP_T(2, T_INT); EXP_T(3, T_STR);
    u32 col = 0;
    if (!gfx_parse_color_c(args[4], &col)) RERR("gfx/text: invalid color");
    int scale = 1, fid = 0;
    if (argc >= 6 && args[5]->type != T_NIL) { EXP_T(5, T_INT); scale = (int)args[5]->u.i; }
    if (argc == 7 && args[6]->type != T_NIL) {
      EXP_T(6, T_STR);
      fid = gfx_parse_font_c(args[6]->u.str.s);
      if (fid < 0) RERR("gfx/text: unknown font '%s' (expected 8x8, 5x7, sans, or 8x16)", args[6]->u.str.s);
    }
    gfx_draw_text_c(fb, (int)args[1]->u.i, (int)args[2]->u.i, args[3]->u.str.s, args[3]->u.str.len, col, scale, fid);
    return args[0];
  }

  FN("gfx/text-size") {
    CHK_AC(1, 3);
    EXP_T(0, T_STR);
    int scale = 1, fid = 0;
    if (argc >= 2 && args[1]->type != T_NIL) { EXP_T(1, T_INT); scale = (int)args[1]->u.i; }
    if (argc == 3 && args[2]->type != T_NIL) {
      EXP_T(2, T_STR);
      fid = gfx_parse_font_c(args[2]->u.str.s);
      if (fid < 0) RERR("gfx/text-size: unknown font '%s' (expected 8x8, 5x7, sans, or 8x16)", args[2]->u.str.s);
    }
    int tw = 0, th = 0;
    gfx_text_size_c(args[0]->u.str.s, args[0]->u.str.len, scale, fid, &tw, &th);
    Val *m = mkm();
    mput(m, "w", mki((i64)tw));
    mput(m, "h", mki((i64)th));
    return m;
  }

  FN("gfx/blit") {
    CHK_AC(4, 5);
    GfxFb *dst = gfx_get_fb_c("gfx/blit", args[0]); CHK_ERR();
    GfxFb *src = gfx_get_fb_c("gfx/blit", args[1]); CHK_ERR();
    EXP_T(2, T_INT); EXP_T(3, T_INT);
    int sx = 0, sy = 0, sw = src->w, sh = src->h, scale = 1;
    if (argc == 5 && args[4]->type != T_NIL) {
      EXP_T(4, T_MAP);
      int f = 0; Val *v;
      v = mget(args[4], "sx", &f);    if (f && v->type == T_INT) sx = (int)v->u.i;
      v = mget(args[4], "sy", &f);    if (f && v->type == T_INT) sy = (int)v->u.i;
      v = mget(args[4], "sw", &f);    if (f && v->type == T_INT) sw = (int)v->u.i;
      v = mget(args[4], "sh", &f);    if (f && v->type == T_INT) sh = (int)v->u.i;
      v = mget(args[4], "scale", &f); if (f && v->type == T_INT) scale = (int)v->u.i;
    }
    gfx_blit_c(dst, src, (int)args[2]->u.i, (int)args[3]->u.i, sx, sy, sw, sh, scale);
    return args[0];
  }

  FN("gfx/blit-indexed") {
    CHK_AC(2, 3);
    GfxFb *fb = gfx_get_fb_c("gfx/blit-indexed", args[0]); CHK_ERR();
    uz npix = (uz)fb->w * (uz)fb->h;
    int inline_pal = (argc == 2 || args[2]->type == T_NIL);
    u8 *file_buf = NULL;
    uz file_got = 0;
    Val *pixl = NULL;
    uz plen = 0;
    if (args[1]->type == T_STR) {
      if (!require_cap("fs-read")) return V_NIL;
      cstr p = args[1]->u.str.s;
      if (!require_fs_root_c(p, 1)) return V_NIL;
      struct stat st;
      if (args[1]->u.str.len == 0 || stat(p, &st) != 0 || S_ISDIR(st.st_mode))
        RERR("gfx/blit-indexed: cannot read '%s'", p);
      uz need = inline_pal ? (npix + 768u) : npix;
      FILE *f = fopen_eintr_c(p, "rb", env);
      if (!f) { if (g_err) return V_NIL; RERR("gfx/blit-indexed: cannot read '%s'", p); }
      file_buf = (u8 *)malloc(need > 0 ? need : 1u);
      if (!file_buf) { fclose(f); RERR("gfx/blit-indexed: out of memory"); }
      file_got = fread(file_buf, 1, need, f);
      fclose(f);
      plen = file_got;
    } else if (args[1]->type == T_LIST) {
      pixl = args[1];
      plen = LL(pixl);
    } else {
      RERR("gfx/blit-indexed: expected byte list or file path str");
    }
    u32 pal[256];
    memset(pal, 0, sizeof(pal));
    if (inline_pal) {
      if (plen < npix + 768u) {
        free(file_buf);
        RERR("gfx/blit-indexed: expected pixels+768-byte RGB palette when palette is nil");
      }
      if (file_buf) {
        const u8 *pb = file_buf + npix;
        for (uz i = 0; i < 256u; i++) {
          pal[i] = ((u32)pb[i * 3u] << 24) | ((u32)pb[i * 3u + 1u] << 16) | ((u32)pb[i * 3u + 2u] << 8) | 0xFFu;
        }
      } else if (pixl->u.list.raw_bytes) {
        const u8 *pb = pixl->u.list.raw_bytes + npix;
        for (uz i = 0; i < 256u; i++) {
          pal[i] = ((u32)pb[i * 3u] << 24) | ((u32)pb[i * 3u + 1u] << 16) | ((u32)pb[i * 3u + 2u] << 8) | 0xFFu;
        }
      } else {
        for (uz i = 0; i < 256u; i++) {
          Val *vr = pixl->u.list.items[npix + i * 3u + 0u];
          Val *vg = pixl->u.list.items[npix + i * 3u + 1u];
          Val *vb = pixl->u.list.items[npix + i * 3u + 2u];
          u32 r = (vr->type == T_INT) ? ((u32)vr->u.i & 0xFFu) : 0u;
          u32 g = (vg->type == T_INT) ? ((u32)vg->u.i & 0xFFu) : 0u;
          u32 b = (vb->type == T_INT) ? ((u32)vb->u.i & 0xFFu) : 0u;
          pal[i] = (r << 24) | (g << 16) | (b << 8) | 0xFFu;
        }
      }
    } else {
      if (args[2]->type != T_LIST) { free(file_buf); EXP_T(2, T_LIST); }
      Val *pl = args[2];
      uz pn = LL(pl);
      if (pn == 768u) {
        if (pl->u.list.raw_bytes) {
          const u8 *pb = pl->u.list.raw_bytes;
          for (uz i = 0; i < 256u; i++) {
            pal[i] = ((u32)pb[i * 3u] << 24) | ((u32)pb[i * 3u + 1u] << 16) | ((u32)pb[i * 3u + 2u] << 8) | 0xFFu;
          }
        } else {
          for (uz i = 0; i < 256u; i++) {
            Val *vr = pl->u.list.items[i * 3u + 0u];
            Val *vg = pl->u.list.items[i * 3u + 1u];
            Val *vb = pl->u.list.items[i * 3u + 2u];
            u32 r = (vr->type == T_INT) ? ((u32)vr->u.i & 0xFFu) : 0u;
            u32 g = (vg->type == T_INT) ? ((u32)vg->u.i & 0xFFu) : 0u;
            u32 b = (vb->type == T_INT) ? ((u32)vb->u.i & 0xFFu) : 0u;
            pal[i] = (r << 24) | (g << 16) | (b << 8) | 0xFFu;
          }
        }
      } else {
        uz lim = pn < 256u ? pn : 256u;
        for (uz i = 0; i < lim; i++) {
          if (!gfx_parse_color_c(LI(pl, i), &pal[i])) {
            free(file_buf);
            RERR("gfx/blit-indexed: invalid palette color at index %zu", i);
          }
        }
      }
    }
    uz lim = plen < npix ? plen : npix;
    if (file_buf) {
      for (uz i = 0; i < lim; i++) fb->px[i] = pal[file_buf[i]];
      free(file_buf);
    } else if (pixl->u.list.raw_bytes) {
      const u8 *rb = pixl->u.list.raw_bytes;
      for (uz i = 0; i < lim; i++) fb->px[i] = pal[rb[i]];
    } else {
      for (uz i = 0; i < lim; i++) {
        Val *pv = pixl->u.list.items[i];
        u32 idx = (pv->type == T_INT) ? ((u32)pv->u.i & 0xFFu) : 0u;
        fb->px[i] = pal[idx];
      }
    }
    return args[0];
  }

  FN("gfx/blit-rgb") {
    CHK_AC(2, 2);
    GfxFb *fb = gfx_get_fb_c("gfx/blit-rgb", args[0]); CHK_ERR();
    uz npix = (uz)fb->w * (uz)fb->h;
    uz need = npix * 3u;
    if (args[1]->type == T_LIST) {
      Val *bl = args[1];
      uz blen = LL(bl);
      uz lim = blen / 3u;
      if (lim > npix) lim = npix;
      if (bl->u.list.raw_bytes) {
        const u8 *rb = bl->u.list.raw_bytes;
        for (uz i = 0; i < lim; i++) {
          fb->px[i] = ((u32)rb[i * 3u] << 24) | ((u32)rb[i * 3u + 1u] << 16) | ((u32)rb[i * 3u + 2u] << 8) | 0xFFu;
        }
      } else {
        for (uz i = 0; i < lim; i++) {
          Val *vr = bl->u.list.items[i * 3u + 0u];
          Val *vg = bl->u.list.items[i * 3u + 1u];
          Val *vb = bl->u.list.items[i * 3u + 2u];
          if (vr->type != T_INT || vg->type != T_INT || vb->type != T_INT)
            RERR("gfx/blit-rgb: expected int byte in list");
          u32 r = (u32)vr->u.i & 0xFFu;
          u32 g = (u32)vg->u.i & 0xFFu;
          u32 b = (u32)vb->u.i & 0xFFu;
          fb->px[i] = (r << 24) | (g << 16) | (b << 8) | 0xFFu;
        }
      }
      return args[0];
    }
    if (args[1]->type == T_STR) {
      if (!require_cap("fs-read")) return V_NIL;
      cstr p = args[1]->u.str.s;
      if (!require_fs_root_c(p, 1)) return V_NIL;
      struct stat st;
      if (args[1]->u.str.len == 0 || stat(p, &st) != 0 || S_ISDIR(st.st_mode))
        RERR("gfx/blit-rgb: cannot read '%s'", p);
      FILE *f = fopen_eintr_c(p, "rb", env);
      if (!f) { if (g_err) return V_NIL; RERR("gfx/blit-rgb: cannot read '%s'", p); }
      u8 *buf = (u8 *)malloc(need);
      if (!buf) { fclose(f); RERR("gfx/blit-rgb: out of memory"); }
      uz got = fread(buf, 1, need, f);
      fclose(f);
      uz lim = got / 3u;
      for (uz i = 0; i < lim; i++) {
        u32 r = (u32)buf[i * 3u + 0u];
        u32 g = (u32)buf[i * 3u + 1u];
        u32 b = (u32)buf[i * 3u + 2u];
        fb->px[i] = (r << 24) | (g << 16) | (b << 8) | 0xFFu;
      }
      free(buf);
      return args[0];
    }
    RERR("gfx/blit-rgb: expected RGB byte-list or file path string");
  }

  FN("gfx/to-bmp") {
    CHK_AC(1, 1);
    GfxFb *fb = gfx_get_fb_c("gfx/to-bmp", args[0]); CHK_ERR();
    uz blen = 0;
    u8 *b = gfx_encode_bmp_raw_c(fb, &blen);
    Val *out = mkl();
    for (uz i = 0; i < blen; i++) lpush(out, mki((i64)b[i]));
    free(b);
    return out;
  }

  FN("gfx/to-ppm") {
    CHK_AC(1, 1);
    GfxFb *fb = gfx_get_fb_c("gfx/to-ppm", args[0]); CHK_ERR();
    char hdr[64];
    int hl = snprintf(hdr, sizeof(hdr), "P6\n%d %d\n255\n", fb->w, fb->h);
    Val *out = mkl();
    for (int i = 0; i < hl; i++) lpush(out, mki((i64)(u8)hdr[i]));
    uz npix = (uz)fb->w * (uz)fb->h;
    for (uz i = 0; i < npix; i++) {
      u32 c = fb->px[i];
      lpush(out, mki((i64)((c >> 24) & 0xFFu)));
      lpush(out, mki((i64)((c >> 16) & 0xFFu)));
      lpush(out, mki((i64)((c >> 8) & 0xFFu)));
    }
    return out;
  }

  FN("gfx/to-ansi") {
    CHK_AC(1, 2);
    GfxFb *fb = gfx_get_fb_c("gfx/to-ansi", args[0]); CHK_ERR();
    int mw = 0, mh = 0;
    if (argc == 2 && args[1]->type != T_NIL) {
      EXP_T(1, T_MAP);
      int f = 0; Val *v;
      v = mget(args[1], "max_w", &f); if (f && v->type == T_INT) mw = (int)v->u.i;
      v = mget(args[1], "max_h", &f); if (f && v->type == T_INT) mh = (int)v->u.i;
    }
    uz alen = 0;
    char *s = gfx_encode_ansi_c(fb, mw, mh, &alen);
    Val *r = mks(s); (void)alen;
    free(s);
    return r;
  }

  /* ---- Live Cross-Platform Window & Input Builtins [cap: gui] ---- */
  FN("gfx/open") {
    if (!require_cap("gui")) return V_NIL;
    CHK_AC(2, 3);
    EXP_T(0, T_INT); EXP_T(1, T_INT);
    i64 w = args[0]->u.i, h = args[1]->u.i;
    if (w < 1 || h < 1 || w > GFX_MAX_DIM || h > GFX_MAX_DIM)
      RERR("gfx/open: invalid window size %lldx%lld", w, h);
    cstr title = "shimu";
    cstr req_bk = "auto";
    int auto_launch = 1;
    int drag_h = 0;
    int close_right_w = 24;
    int scale = 1;
    if (argc == 3 && args[2]->type != T_NIL) {
      EXP_T(2, T_MAP);
      int f = 0; Val *v;
      v = mget(args[2], "title", &f);         if (f && v->type == T_STR) title = v->u.str.s;
      v = mget(args[2], "backend", &f);       if (f && v->type == T_STR) req_bk = v->u.str.s;
      v = mget(args[2], "launch", &f);        if (f) auto_launch = is_truthy(v);
      v = mget(args[2], "titlebar_h", &f);    if (f && v->type == T_INT && v->u.i >= 0) drag_h = (int)v->u.i;
      v = mget(args[2], "close_right_w", &f); if (f && v->type == T_INT && v->u.i >= 0) close_right_w = (int)v->u.i;
      v = mget(args[2], "scale", &f);         if (f && v->type == T_INT && v->u.i >= 1 && v->u.i <= 8) scale = (int)v->u.i;
    }
    if (w * scale > GFX_MAX_DIM || h * scale > GFX_MAX_DIM)
      RERR("gfx/open: scaled window size %lldx%lld exceeds limit", w * scale, h * scale);
    int slot = -1;
    for (int i = 0; i < GFX_MAX_WINS; i++) {
      if (!g_gfx_wins[i].used) { slot = i; break; }
    }
    if (slot < 0) RERR("gfx/open: max open windows (%d) reached", GFX_MAX_WINS);
    GfxWin *win = &g_gfx_wins[slot];
    memset(win, 0, sizeof(*win));
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
    win->wl_fd = -1; win->x11_fd = -1; win->web_lfd = -1;
#endif
    win->used = 1;
    win->id = g_gfx_next_win_id++;
    win->w = (int)w * scale;
    win->h = (int)h * scale;
    win->scale = scale;
    win->drag_h = drag_h * scale;
    win->close_right_w = close_right_w * scale;
    snprintf(win->title, sizeof(win->title), "%s", title);
    if (!g_gfx_atexit_reg) { atexit(gfx_atexit_cleanup_c); g_gfx_atexit_reg = 1; }

    int ok = 0;
    if (STREQ(req_bk, "headless")) {
      win->backend = GFX_BK_HEADLESS; ok = 1;
    } else if (STREQ(req_bk, "browser")) {
#if defined(__wasm__) || defined(__shivm__)
      win->backend = GFX_BK_BROWSER; ok = 1;
#endif
    } else if (STREQ(req_bk, "tty")) {
      win->backend = GFX_BK_TTY; ok = gfx_tty_open_c(win);
    } else if (STREQ(req_bk, "web")) {
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
      win->backend = GFX_BK_WEB; ok = gfx_web_open_c(win, auto_launch);
#endif
    } else if (STREQ(req_bk, "wayland")) {
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__) && !defined(__shivm__)
      win->backend = GFX_BK_WAYLAND; ok = gfx_wayland_open_c(win);
#endif
    } else if (STREQ(req_bk, "x11")) {
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
      win->backend = GFX_BK_X11; ok = gfx_x11_open_c(win);
#endif
    } else if (STREQ(req_bk, "cocoa")) {
#if defined(__APPLE__)
      win->backend = GFX_BK_COCOA; ok = gfx_cocoa_open_c(win);
#endif
    } else if (STREQ(req_bk, "win32")) {
#if defined(_WIN32)
      win->backend = GFX_BK_WIN32; ok = gfx_win32_open_c(win);
#endif
    } else if (STREQ(req_bk, "auto")) {
      /* Auto fallback cascade: native OS / browser -> X11 -> TTY -> headless */
#if defined(__wasm__)
      win->backend = GFX_BK_BROWSER; ok = 1;
#elif defined(__shivm__)
      if (STREQ(CAP_OS, "web")) { win->backend = GFX_BK_BROWSER; ok = 1; }
      else { win->backend = GFX_BK_HEADLESS; ok = 1; }
#elif defined(_WIN32)
      if (!ok && gfx_win32_open_c(win)) { win->backend = GFX_BK_WIN32; ok = 1; }
#elif defined(__APPLE__)
      if (!ok && gfx_cocoa_open_c(win)) { win->backend = GFX_BK_COCOA; ok = 1; }
      if (!ok && gfx_x11_open_c(win))   { win->backend = GFX_BK_X11;   ok = 1; }
#else
      if (!ok && gfx_wayland_available_c() && gfx_wayland_open_c(win)) { win->backend = GFX_BK_WAYLAND; ok = 1; }
      if (!ok && gfx_x11_open_c(win))     { win->backend = GFX_BK_X11;     ok = 1; }
#endif
      if (!ok && gfx_tty_open_c(win))     { win->backend = GFX_BK_TTY;     ok = 1; }
      if (!ok)                            { win->backend = GFX_BK_HEADLESS; ok = 1; }
    } else {
      win->used = 0;
      RERR("gfx/open: unknown backend '%s'", req_bk);
    }
    if (!ok) {
      gfx_close_win_internal_c(win);
      RERR("gfx/open: failed to open backend '%s'", req_bk);
    }

    Val *m = mkm();
    mputi(m, "id", win->id);
    mputs(m, "backend", gfx_backend_name_c(win->backend));
    mputi(m, "w", win->w / win->scale);
    mputi(m, "h", win->h / win->scale);
    mputi(m, "scale", win->scale);
    mputs(m, "title", win->title);
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
    if (win->backend == GFX_BK_WEB) {
      mputs(m, "url", win->web_url);
      mputi(m, "port", win->web_port);
    }
#endif
    return m;
  }

  FN("gfx/present") {
    if (!require_cap("gui")) return V_NIL;
    CHK_AC(2, 2);
    GfxWin *win = gfx_get_win_c("gfx/present", args[0]); CHK_ERR();
    GfxFb *fb   = gfx_get_fb_c("gfx/present", args[1]);  CHK_ERR();
#if defined(__wasm__) || defined(__shivm__)
    if (win->backend == GFX_BK_BROWSER) {
      gfx_wasm_present_c(win, fb);
      return V_TRUE;
    }
#endif
    gfx_store_last_frame_c(win, fb, win->backend == GFX_BK_WEB);
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__) && !defined(__shivm__)
    if (win->backend == GFX_BK_WAYLAND) gfx_wayland_present_c(win, fb);
#endif
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
    if (win->backend == GFX_BK_X11) gfx_x11_present_c(win, fb);
    else if (win->backend == GFX_BK_WEB) gfx_web_serve_once_c(win, 0);
#endif
#if defined(__APPLE__)
    if (win->backend == GFX_BK_COCOA) gfx_cocoa_present_c(win, fb);
#endif
#if defined(_WIN32)
    if (win->backend == GFX_BK_WIN32) gfx_win32_present_c(win, fb);
#endif
    if (win->backend == GFX_BK_TTY) gfx_tty_present_c(win, fb);
    return V_TRUE;
  }

  FN("gfx/poll-event") {
    if (!require_cap("gui")) return V_NIL;
    CHK_AC(1, 2);
    GfxWin *win = gfx_get_win_c("gfx/poll-event", args[0]); CHK_ERR();
    i64 timeout_ms = 0;
    if (argc == 2) { EXP_T(1, T_INT); timeout_ms = args[1]->u.i; }
    GfxEvent ev;
    if (gfx_evq_pop_c(win, &ev)) return gfx_event_to_val_c(&ev);

    i64 start = tty_now_mono_ms_c();
    for (;;) {
      int rem = 0;
      if (timeout_ms < 0) rem = 25;
      else {
        i64 el = tty_now_mono_ms_c() - start;
        if (el >= timeout_ms) rem = 0;
        else { i64 d = timeout_ms - el; rem = (d > 25) ? 25 : (int)d; }
      }
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__) && !defined(__shivm__)
      if (win->backend == GFX_BK_WAYLAND) wl_recv_drain(win, rem, 0, NULL);
#endif
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
      if (win->backend == GFX_BK_X11) gfx_x11_drain_c(win, rem);
      else if (win->backend == GFX_BK_WEB) gfx_web_serve_once_c(win, rem);
#endif
#if defined(__APPLE__)
      if (win->backend == GFX_BK_COCOA) {
        gfx_cocoa_drain_c(win, rem);
        if (win->ev_h == win->ev_t && rem > 0) {
          struct timespec ts; ts.tv_sec = 0; ts.tv_nsec = (long)rem * 1000000L;
          nanosleep(&ts, NULL);
        }
      }
#endif
#if defined(_WIN32)
      if (win->backend == GFX_BK_WIN32) {
        gfx_win32_drain_c(win);
        if (win->ev_h == win->ev_t && rem > 0) Sleep((DWORD)rem);
      }
#endif
      if (win->backend == GFX_BK_TTY) gfx_tty_drain_c(win, rem, env);
      if (gfx_evq_pop_c(win, &ev)) return gfx_event_to_val_c(&ev);
      if (win->backend == GFX_BK_HEADLESS) return V_NIL;
      if (timeout_ms == 0) return V_NIL;
      if (timeout_ms > 0 && tty_now_mono_ms_c() - start >= timeout_ms) return V_NIL;
    }
  }

  FN("gfx/push-event") {
    if (!require_cap("gui")) return V_NIL;
    CHK_AC(2, 2);
    GfxWin *win = gfx_get_win_c("gfx/push-event", args[0]); CHK_ERR();
    GfxEvent ev;
    if (!gfx_val_to_event_c(args[1], &ev))
      RERR("gfx/push-event: expected event map with type mouse|key|resize|close");
    gfx_evq_push_c(win, &ev);
    return V_TRUE;
  }

  FN("gfx/set-title") {
    if (!require_cap("gui")) return V_NIL;
    CHK_AC(2, 2);
    GfxWin *win = gfx_get_win_c("gfx/set-title", args[0]); CHK_ERR();
    EXP_T(1, T_STR);
    snprintf(win->title, sizeof(win->title), "%s", args[1]->u.str.s);
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__) && !defined(__shivm__)
    if (win->backend == GFX_BK_WAYLAND && win->wl_fd >= 0 && win->wl_id_top) {
      wl_send_str(win->wl_fd, win->wl_id_top, 2u, win->title);
    }
#endif
#if !defined(_WIN32) && !defined(__wasm__) && !defined(__shivm__)
    if (win->backend == GFX_BK_X11 && win->x11_fd >= 0) {
      x11_change_prop_str(win->x11_fd, win->x11_wid, 39u, 31u, win->title);
    }
#endif
#if defined(__APPLE__) && !defined(__SHIMU_STAGE2__)
    if (win->backend == GFX_BK_COCOA && win->mac_win) {
      MacMsg1Fn m1; memcpy(&m1, &g_mac_gfx.msg_sym, sizeof(m1));
      m1(win->mac_win, g_mac_gfx.sel("setTitle:"), mac_nsstr(win->title));
    }
#endif
#if defined(_WIN32)
    if (win->backend == GFX_BK_WIN32 && win->w32_hwnd) SetWindowTextA(win->w32_hwnd, win->title);
#endif
    if (win->backend == GFX_BK_TTY && win->tty_active) {
      char tb[320]; snprintf(tb, sizeof(tb), "\x1b]0;%s\x07", win->title);
      tty_emit_raw_str_c(tb);
    }
    return V_TRUE;
  }

  FN("gfx/close") {
    if (!require_cap("gui")) return V_NIL;
    CHK_AC(1, 1);
    if (args[0]->type != T_MAP) RERR("gfx/close: expected window handle");
    int f = 0; Val *idv = mget(args[0], "id", &f);
    if (!f || idv->type != T_INT) RERR("gfx/close: invalid window handle");
    i64 id = idv->u.i;
    for (int i = 0; i < GFX_MAX_WINS; i++) {
      if (g_gfx_wins[i].used && g_gfx_wins[i].id == id) {
        gfx_close_win_internal_c(&g_gfx_wins[i]);
        break;
      }
    }
    return V_TRUE;
  }

  FN("gfx/loop") {
    if (!require_cap("gui")) return V_NIL;
    CHK_AC(3, 3);
    GfxWin *win = gfx_get_win_c("gfx/loop", args[0]); CHK_ERR();
    EXP_T(1, T_INT);
    i64 fps = args[1]->u.i;
    if (fps < 1 || fps > 240) RERR("gfx/loop: fps must be 1..240");
    Val *fn = args[2];
    if (fn->type != T_FN && fn->type != T_PRIM) RERR("gfx/loop: expected callable step function");
    i64 frame_ms = 1000 / fps;
    if (frame_ms < 1) frame_ms = 1;
    i64 frame = 0;
    while (win->used) {
      i64 t0 = tty_now_mono_ms_c();
      Val *fa = mki(frame);
      g_gc_inhibit--;
      Val *rv = callv(fn, &fa, 1, env);
      g_gc_inhibit++;
      if (g_err || g_ctrl) return V_NIL;
      frame++;
      int keep = is_truthy(rv) && win->used;
      g_gc_inhibit--;
      gc_maybe_collect_c();
      g_gc_inhibit++;
      if (!keep) break;
      if (win->backend != GFX_BK_HEADLESS) {
        i64 el = tty_now_mono_ms_c() - t0;
        i64 rem = frame_ms - el;
        if (rem > 0) {
#if defined(_WIN32)
          Sleep((DWORD)rem);
#else
          struct timespec ts;
          ts.tv_sec = (time_t)(rem / 1000);
          ts.tv_nsec = (long)((rem % 1000) * 1000000L);
          nanosleep(&ts, NULL);
#endif
        }
      }
    }
    return mki(frame);
  }

  return V_UNHANDLED;
}
