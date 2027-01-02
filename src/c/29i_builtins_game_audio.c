/* @doc-c-module C99 Real-Time Game Input & Sound Synthesizer | Non-canonical raw terminal mode with Kitty/VT100/SGR-mouse keydown/repeat/keyup events, pure-core fixed-point PCM synthesizer, MML sequencer, mixer, WAV codec, and explicit audio playback capability. */
/* ---- Batch B: Non-Canonical Game Input & Pure-Core Sound Synth ----------- */

/* ---- Zero-Library Streaming PCM Audio Backends --------------------------- */
#define AUDIO_MAX_STREAMS 8
#define AUDIO_RING_BUFS   4
#define AUDIO_RING_BYTES  16384u

enum {
  AUDIO_BK_HEADLESS  = 0,
  AUDIO_BK_PIPE      = 1,
  AUDIO_BK_COREAUDIO = 2,
  AUDIO_BK_WINMM     = 3
};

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
} MacASBD;

typedef struct {
  uint32_t mAudioDataBytesCapacity;
  void    *mAudioData;
  uint32_t mAudioDataByteSize;
  void    *mUserData;
  uint32_t mPacketDescriptionCapacity;
  void    *mPacketDescriptions;
  uint32_t mPacketDescriptionCount;
} MacAQBuf;

typedef void (*MacAQCb)(void *, void *, void *);
typedef int32_t (*MacAQNewOutFn)(const MacASBD *, MacAQCb, void *, void *, void *, uint32_t, void **);
typedef int32_t (*MacAQAllocFn)(void *, uint32_t, void **);
typedef int32_t (*MacAQEnqFn)(void *, void *, uint32_t, const void *);
typedef int32_t (*MacAQStartFn)(void *, const void *);
typedef int32_t (*MacAQStopFn)(void *, uint8_t);
typedef int32_t (*MacAQDispFn)(void *, uint8_t);

static struct {
  int init;
  int ok;
  MacAQNewOutFn new_out;
  MacAQAllocFn  alloc_buf;
  MacAQEnqFn    enq_buf;
  MacAQStartFn  start;
  MacAQStopFn   stop;
  MacAQDispFn   dispose;
} g_mac_aud;

static int audio_mac_init_syms_c(void) {
  if (g_mac_aud.init) return g_mac_aud.ok;
  g_mac_aud.init = 1;
  void *h = dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox", RTLD_LAZY);
  if (!h) return 0;
  void *s1 = dlsym(h, "AudioQueueNewOutput");
  void *s2 = dlsym(h, "AudioQueueAllocateBuffer");
  void *s3 = dlsym(h, "AudioQueueEnqueueBuffer");
  void *s4 = dlsym(h, "AudioQueueStart");
  void *s5 = dlsym(h, "AudioQueueStop");
  void *s6 = dlsym(h, "AudioQueueDispose");
  if (!s1 || !s2 || !s3 || !s4 || !s5 || !s6) return 0;
  memcpy(&g_mac_aud.new_out,   &s1, sizeof(s1));
  memcpy(&g_mac_aud.alloc_buf, &s2, sizeof(s2));
  memcpy(&g_mac_aud.enq_buf,   &s3, sizeof(s3));
  memcpy(&g_mac_aud.start,     &s4, sizeof(s4));
  memcpy(&g_mac_aud.stop,      &s5, sizeof(s5));
  memcpy(&g_mac_aud.dispose,   &s6, sizeof(s6));
  g_mac_aud.ok = 1;
  return 1;
}

static void audio_mac_cb_c(void *ud, void *aq, void *buf) {
  (void)ud; (void)aq;
  MacAQBuf *b = (MacAQBuf *)buf;
  if (b && b->mUserData) *((volatile int *)b->mUserData) = 0;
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
} WinWaveFmtEx;
#pragma pack(pop)

typedef struct WinWaveHdr_s {
  char *lpData;
  DWORD dwBufferLength;
  DWORD dwBytesRecorded;
  uintptr_t dwUser;
  DWORD dwFlags;
  DWORD dwLoops;
  struct WinWaveHdr_s *lpNext;
  uintptr_t reserved;
} WinWaveHdr;

typedef UINT (WINAPI *WinWOOpenFn)(void **, UINT, const void *, uintptr_t, uintptr_t, DWORD);
typedef UINT (WINAPI *WinWOPrepFn)(void *, void *, UINT);
typedef UINT (WINAPI *WinWOWriteFn)(void *, void *, UINT);
typedef UINT (WINAPI *WinWOUnprepFn)(void *, void *, UINT);
typedef UINT (WINAPI *WinWOResetFn)(void *);
typedef UINT (WINAPI *WinWOCloseFn)(void *);

static struct {
  int init;
  int ok;
  WinWOOpenFn   open;
  WinWOPrepFn   prep;
  WinWOWriteFn  write;
  WinWOUnprepFn unprep;
  WinWOResetFn  reset;
  WinWOCloseFn  close;
} g_win_aud;

static int audio_win_init_syms_c(void) {
  if (g_win_aud.init) return g_win_aud.ok;
  g_win_aud.init = 1;
  HMODULE h = LoadLibraryA("winmm.dll");
  if (!h) return 0;
  FARPROC s1 = GetProcAddress(h, "waveOutOpen");
  FARPROC s2 = GetProcAddress(h, "waveOutPrepareHeader");
  FARPROC s3 = GetProcAddress(h, "waveOutWrite");
  FARPROC s4 = GetProcAddress(h, "waveOutUnprepareHeader");
  FARPROC s5 = GetProcAddress(h, "waveOutReset");
  FARPROC s6 = GetProcAddress(h, "waveOutClose");
  if (!s1 || !s2 || !s3 || !s4 || !s5 || !s6) return 0;
  memcpy(&g_win_aud.open,   &s1, sizeof(s1));
  memcpy(&g_win_aud.prep,   &s2, sizeof(s2));
  memcpy(&g_win_aud.write,  &s3, sizeof(s3));
  memcpy(&g_win_aud.unprep, &s4, sizeof(s4));
  memcpy(&g_win_aud.reset,  &s5, sizeof(s5));
  memcpy(&g_win_aud.close,  &s6, sizeof(s6));
  g_win_aud.ok = 1;
  return 1;
}
#endif

typedef struct {
  int in_use;
  int id;
  int rate;
  int channels;
  int backend;
  i64 samples_written;
  i64 peak;
#if !defined(_WIN32) && !defined(__APPLE__)
  FILE *pipe_fp;
#endif
#if defined(__APPLE__)
  void *mac_aq;
  void *mac_bufs[AUDIO_RING_BUFS];
  volatile int mac_busy[AUDIO_RING_BUFS];
  int mac_next;
  int mac_started;
#endif
#if defined(_WIN32)
  void *win_hwo;
  WinWaveHdr win_hdrs[AUDIO_RING_BUFS];
  u8 *win_bufs[AUDIO_RING_BUFS];
  int win_caps[AUDIO_RING_BUFS];
  int win_used[AUDIO_RING_BUFS];
  int win_next;
#endif
} AudioStream;

static AudioStream g_aud_streams[AUDIO_MAX_STREAMS];
static int g_aud_next_id = 1;
static int g_aud_atexit_reg = 0;

static cstr audio_bk_name_c(int bk) {
  switch (bk) {
    case AUDIO_BK_PIPE:      return "pipe";
    case AUDIO_BK_COREAUDIO: return "coreaudio";
    case AUDIO_BK_WINMM:     return "winmm";
    default:                 return "headless";
  }
}

static int audio_has_pipe_c(void) {
#if !defined(_WIN32) && !defined(__APPLE__)
  return cmd_exists("paplay") || cmd_exists("pw-cat") || cmd_exists("aplay");
#else
  return 0;
#endif
}

static void audio_stream_close_slot_c(AudioStream *st) {
  if (!st || !st->in_use) return;
#if !defined(_WIN32) && !defined(__APPLE__)
  if (st->backend == AUDIO_BK_PIPE && st->pipe_fp) {
    fflush(st->pipe_fp);
    pclose(st->pipe_fp);
    st->pipe_fp = NULL;
  }
#endif
#if defined(__APPLE__)
  if (st->backend == AUDIO_BK_COREAUDIO && st->mac_aq) {
    if (st->mac_started) g_mac_aud.stop(st->mac_aq, 0);
    g_mac_aud.dispose(st->mac_aq, 1);
    st->mac_aq = NULL;
    st->mac_started = 0;
  }
#endif
#if defined(_WIN32)
  if (st->backend == AUDIO_BK_WINMM && st->win_hwo) {
    g_win_aud.reset(st->win_hwo);
    for (int i = 0; i < AUDIO_RING_BUFS; i++) {
      if (st->win_used[i]) {
        g_win_aud.unprep(st->win_hwo, &st->win_hdrs[i], (UINT)sizeof(WinWaveHdr));
        st->win_used[i] = 0;
      }
      free(st->win_bufs[i]);
      st->win_bufs[i] = NULL;
      st->win_caps[i] = 0;
    }
    g_win_aud.close(st->win_hwo);
    st->win_hwo = NULL;
  }
#endif
  st->in_use = 0;
}

static void audio_atexit_c(void) {
  for (int i = 0; i < AUDIO_MAX_STREAMS; i++) {
    if (g_aud_streams[i].in_use) audio_stream_close_slot_c(&g_aud_streams[i]);
  }
}

static Val *audio_backends_val_c(void) {
  int has_pipe = audio_has_pipe_c();
  int has_ca = 0;
  int has_wm = 0;
#if defined(__APPLE__)
  has_ca = audio_mac_init_syms_c();
#endif
#if defined(_WIN32)
  has_wm = audio_win_init_syms_c();
#endif
  cstr def = "headless";
  if (has_wm) def = "winmm";
  else if (has_ca) def = "coreaudio";
  else if (has_pipe) def = "pipe";
  Val *m = mkm();
  mput(m, "pipe",      has_pipe ? V_TRUE : V_FALSE);
  mput(m, "coreaudio", has_ca ? V_TRUE : V_FALSE);
  mput(m, "winmm",     has_wm ? V_TRUE : V_FALSE);
  mput(m, "webaudio",  V_FALSE);
  mput(m, "headless",  V_TRUE);
  mput(m, "default",   mks(def));
  return m;
}

static int audio_open_os_c(AudioStream *st, int bk) {
  if (bk == AUDIO_BK_HEADLESS) { st->backend = AUDIO_BK_HEADLESS; return 1; }
#if !defined(_WIN32) && !defined(__APPLE__)
  if (bk == AUDIO_BK_PIPE) {
    char cmd[256];
    signal(SIGPIPE, SIG_IGN);
    if (cmd_exists("paplay")) {
      snprintf(cmd, sizeof(cmd),
               "exec paplay --raw --rate=%d --channels=%d --format=s16le --latency-msec=40 2>/dev/null",
               st->rate, st->channels);
    } else if (cmd_exists("pw-cat")) {
      snprintf(cmd, sizeof(cmd),
               "exec pw-cat -p --raw --rate %d --channels %d --format s16 - 2>/dev/null",
               st->rate, st->channels);
    } else if (cmd_exists("aplay")) {
      snprintf(cmd, sizeof(cmd),
               "exec aplay -q -f S16_LE -r %d -c %d -t raw - 2>/dev/null",
               st->rate, st->channels);
    } else {
      return 0;
    }
    st->pipe_fp = popen(cmd, "w");
    if (!st->pipe_fp) return 0;
    st->backend = AUDIO_BK_PIPE;
    return 1;
  }
#endif
#if defined(__APPLE__)
  if (bk == AUDIO_BK_COREAUDIO) {
    if (!audio_mac_init_syms_c()) return 0;
    MacASBD fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.mSampleRate       = (double)st->rate;
    fmt.mFormatID         = 0x6C70636Du; /* 'lpcm' */
    fmt.mFormatFlags      = 12u;         /* signed integer | packed */
    fmt.mBytesPerPacket   = (uint32_t)(st->channels * 2);
    fmt.mFramesPerPacket  = 1u;
    fmt.mBytesPerFrame    = (uint32_t)(st->channels * 2);
    fmt.mChannelsPerFrame = (uint32_t)st->channels;
    fmt.mBitsPerChannel   = 16u;
    void *aq = NULL;
    if (g_mac_aud.new_out(&fmt, audio_mac_cb_c, st, NULL, NULL, 0u, &aq) != 0 || !aq) return 0;
    for (int i = 0; i < AUDIO_RING_BUFS; i++) {
      st->mac_busy[i] = 0;
      st->mac_bufs[i] = NULL;
      if (g_mac_aud.alloc_buf(aq, AUDIO_RING_BYTES, &st->mac_bufs[i]) != 0 || !st->mac_bufs[i]) {
        g_mac_aud.dispose(aq, 1);
        return 0;
      }
      ((MacAQBuf *)st->mac_bufs[i])->mUserData = (void *)&st->mac_busy[i];
    }
    st->mac_aq = aq;
    st->mac_next = 0;
    st->mac_started = 0;
    st->backend = AUDIO_BK_COREAUDIO;
    return 1;
  }
#endif
#if defined(_WIN32)
  if (bk == AUDIO_BK_WINMM) {
    if (!audio_win_init_syms_c()) return 0;
    WinWaveFmtEx wfx;
    memset(&wfx, 0, sizeof(wfx));
    wfx.wFormatTag      = 1u; /* WAVE_FORMAT_PCM */
    wfx.nChannels       = (WORD)st->channels;
    wfx.nSamplesPerSec  = (DWORD)st->rate;
    wfx.nBlockAlign     = (WORD)(st->channels * 2);
    wfx.nAvgBytesPerSec = (DWORD)(st->rate * st->channels * 2);
    wfx.wBitsPerSample  = 16u;
    void *hwo = NULL;
    if (g_win_aud.open(&hwo, 0xFFFFFFFFu, &wfx, 0, 0, 0) != 0 || !hwo) return 0;
    st->win_hwo = hwo;
    st->win_next = 0;
    for (int i = 0; i < AUDIO_RING_BUFS; i++) {
      memset(&st->win_hdrs[i], 0, sizeof(WinWaveHdr));
      st->win_bufs[i] = NULL;
      st->win_caps[i] = 0;
      st->win_used[i] = 0;
    }
    st->backend = AUDIO_BK_WINMM;
    return 1;
  }
#endif
  return 0;
}

static AudioStream *audio_find_stream_c(cstr fn, Val *handle) {
  int f = 0;
  Val *idv = mget(handle, "id", &f);
  if (!f || idv->type != T_INT) { rerr("%s: invalid audio stream handle", fn); return NULL; }
  for (int i = 0; i < AUDIO_MAX_STREAMS; i++) {
    if (g_aud_streams[i].in_use && (i64)g_aud_streams[i].id == idv->u.i) return &g_aud_streams[i];
  }
  rerr("%s: audio stream is closed or unknown", fn);
  return NULL;
}

static void audio_write_raw_c(AudioStream *st, const u8 *pcm, uz nbytes) {
  if (!st || !pcm || nbytes < 2u) return;
  uz nsamp = nbytes / 2u;
  for (uz i = 0; i < nsamp; i++) {
    int16_t s = (int16_t)((uint16_t)pcm[i * 2u] | ((uint16_t)pcm[i * 2u + 1u] << 8));
    i64 av = (s < 0) ? -(i64)s : (i64)s;
    if (av > st->peak) st->peak = av;
  }
  st->samples_written += (i64)nsamp;
  if (st->backend == AUDIO_BK_HEADLESS) return;
#if !defined(_WIN32) && !defined(__APPLE__)
  if (st->backend == AUDIO_BK_PIPE && st->pipe_fp) {
    if (fwrite(pcm, 1, nsamp * 2u, st->pipe_fp) != nsamp * 2u || fflush(st->pipe_fp) != 0) {
      pclose(st->pipe_fp);
      st->pipe_fp = NULL;
    }
  }
#endif
#if defined(__APPLE__)
  if (st->backend == AUDIO_BK_COREAUDIO && st->mac_aq) {
    uz off = 0, total = nsamp * 2u;
    while (off < total) {
      uz chunk = total - off;
      if (chunk > AUDIO_RING_BYTES) chunk = AUDIO_RING_BYTES;
      int idx = st->mac_next;
      int spins = 0;
      while (st->mac_busy[idx] && spins < 200) {
        struct timespec ts; ts.tv_sec = 0; ts.tv_nsec = 2000000L;
        nanosleep(&ts, NULL);
        spins++;
      }
      if (st->mac_busy[idx]) break;
      MacAQBuf *b = (MacAQBuf *)st->mac_bufs[idx];
      memcpy(b->mAudioData, pcm + off, chunk);
      b->mAudioDataByteSize = (uint32_t)chunk;
      st->mac_busy[idx] = 1;
      if (g_mac_aud.enq_buf(st->mac_aq, b, 0u, NULL) != 0) {
        st->mac_busy[idx] = 0;
        break;
      }
      if (!st->mac_started) {
        if (g_mac_aud.start(st->mac_aq, NULL) == 0) st->mac_started = 1;
      }
      st->mac_next = (idx + 1) % AUDIO_RING_BUFS;
      off += chunk;
    }
  }
#endif
#if defined(_WIN32)
  if (st->backend == AUDIO_BK_WINMM && st->win_hwo) {
    uz off = 0, total = nsamp * 2u;
    while (off < total) {
      uz chunk = total - off;
      if (chunk > AUDIO_RING_BYTES) chunk = AUDIO_RING_BYTES;
      int idx = st->win_next;
      if (st->win_used[idx]) {
        int spins = 0;
        while ((st->win_hdrs[idx].dwFlags & 1u) == 0u && spins < 200) { Sleep(2); spins++; }
        if ((st->win_hdrs[idx].dwFlags & 1u) == 0u) break;
        g_win_aud.unprep(st->win_hwo, &st->win_hdrs[idx], (UINT)sizeof(WinWaveHdr));
        st->win_used[idx] = 0;
      }
      if ((int)chunk > st->win_caps[idx]) {
        u8 *nb = (u8 *)realloc(st->win_bufs[idx], chunk);
        if (!nb) break;
        st->win_bufs[idx] = nb;
        st->win_caps[idx] = (int)chunk;
      }
      memcpy(st->win_bufs[idx], pcm + off, chunk);
      memset(&st->win_hdrs[idx], 0, sizeof(WinWaveHdr));
      st->win_hdrs[idx].lpData = (char *)st->win_bufs[idx];
      st->win_hdrs[idx].dwBufferLength = (DWORD)chunk;
      if (g_win_aud.prep(st->win_hwo, &st->win_hdrs[idx], (UINT)sizeof(WinWaveHdr)) != 0) break;
      if (g_win_aud.write(st->win_hwo, &st->win_hdrs[idx], (UINT)sizeof(WinWaveHdr)) != 0) {
        g_win_aud.unprep(st->win_hwo, &st->win_hdrs[idx], (UINT)sizeof(WinWaveHdr));
        break;
      }
      st->win_used[idx] = 1;
      st->win_next = (idx + 1) % AUDIO_RING_BUFS;
      off += chunk;
    }
  }
#endif
}

static Val *audio_stream_open_c(Val *opts) {
  int rate = 22050, channels = 1;
  cstr req_bk = "auto";
  if (opts && opts->type == T_MAP) {
    int f = 0; Val *v = mget(opts, "rate", &f);
    if (f) {
      if (v->type != T_INT || v->u.i < 8000 || v->u.i > 48000)
        RERR("audio/open: rate must be int 8000..48000");
      rate = (int)v->u.i;
    }
    v = mget(opts, "channels", &f);
    if (f) {
      if (v->type != T_INT || (v->u.i != 1 && v->u.i != 2))
        RERR("audio/open: channels must be 1 or 2");
      channels = (int)v->u.i;
    }
    v = mget(opts, "backend", &f);
    if (f) {
      if (v->type != T_STR) RERR("audio/open: backend must be string");
      req_bk = SS(v);
    }
  }
  int slot = -1;
  for (int i = 0; i < AUDIO_MAX_STREAMS; i++) {
    if (!g_aud_streams[i].in_use) { slot = i; break; }
  }
  if (slot < 0) RERR("audio/open: too many open audio streams (max 8)");
  if (!g_aud_atexit_reg) { atexit(audio_atexit_c); g_aud_atexit_reg = 1; }
  AudioStream *st = &g_aud_streams[slot];
  memset(st, 0, sizeof(*st));
  st->id = g_aud_next_id++;
  st->rate = rate;
  st->channels = channels;
  int ok = 0;
  if (STREQ(req_bk, "headless")) ok = audio_open_os_c(st, AUDIO_BK_HEADLESS);
  else if (STREQ(req_bk, "pipe")) ok = audio_open_os_c(st, AUDIO_BK_PIPE);
  else if (STREQ(req_bk, "coreaudio")) ok = audio_open_os_c(st, AUDIO_BK_COREAUDIO);
  else if (STREQ(req_bk, "winmm")) ok = audio_open_os_c(st, AUDIO_BK_WINMM);
  else if (STREQ(req_bk, "auto")) {
#if defined(_WIN32)
    ok = audio_open_os_c(st, AUDIO_BK_WINMM);
#elif defined(__APPLE__)
    ok = audio_open_os_c(st, AUDIO_BK_COREAUDIO);
#else
    ok = audio_open_os_c(st, AUDIO_BK_PIPE);
#endif
    if (!ok) ok = audio_open_os_c(st, AUDIO_BK_HEADLESS);
  } else {
    RERR("audio/open: unknown backend: %s", req_bk);
  }
  if (!ok) RERR("audio/open: backend unavailable: %s", req_bk);
  st->in_use = 1;
  Val *m = mkm();
  mputi(m, "id", st->id);
  mputi(m, "rate", st->rate);
  mputi(m, "channels", st->channels);
  mput(m, "backend", mks(audio_bk_name_c(st->backend)));
  return m;
}

static Val *audio_stream_write_samples_c(Val *handle, Val *samples) {
  AudioStream *st = audio_find_stream_c("audio/write", handle);
  if (!st) return V_NIL;
  uz n = LL(samples);
  if (n == 0u) return mki(0);
  if (n > 2646000u) RERR("audio/write: exceeds 2646000 sample limit");
  u8 *pcm = (u8 *)malloc(n * 2u);
  if (!pcm) RERR("audio/write: out of memory");
  for (uz i = 0; i < n; i++) {
    Val *el = LI(samples, i);
    if (el->type != T_INT || el->u.i < -32768 || el->u.i > 32767) {
      free(pcm);
      RERR("audio/write: sample must be int -32768..32767");
    }
    uint16_t u = (uint16_t)(int16_t)el->u.i;
    pcm[i * 2u]      = (u8)(u & 0xFFu);
    pcm[i * 2u + 1u] = (u8)((u >> 8) & 0xFFu);
  }
  audio_write_raw_c(st, pcm, n * 2u);
  free(pcm);
  return mki((i64)n);
}

static Val *audio_stream_write_pcm_c(Val *handle, Val *bytes) {
  AudioStream *st = audio_find_stream_c("audio/write-pcm", handle);
  if (!st) return V_NIL;
  uz n = 0;
  u8 *pcm = val_list_to_bytes_c("audio/write-pcm", bytes, &n);
  if (!pcm) return V_NIL;
  if ((n & 1u) != 0u) { free(pcm); RERR("audio/write-pcm: s16le byte list must have even length"); }
  if (n > 5292000u) { free(pcm); RERR("audio/write-pcm: exceeds 5292000 byte limit"); }
  audio_write_raw_c(st, pcm, n);
  free(pcm);
  return mki((i64)(n / 2u));
}

static Val *audio_stream_close_c(Val *handle) {
  AudioStream *st = audio_find_stream_c("audio/close", handle);
  if (!st) return V_NIL;
  i64 ns = st->samples_written;
  i64 pk = st->peak;
  cstr bk = audio_bk_name_c(st->backend);
  audio_stream_close_slot_c(st);
  Val *m = mkm();
  mputi(m, "samples", ns);
  mputi(m, "peak", pk);
  mput(m, "backend", mks(bk));
  return m;
}

/* ---- Raw Terminal & Event Queue State ------------------------------------ */
#define TTY_Q_CAP   4096
#define TTY_HELD_MAX 8

typedef struct {
  int active;
  char key[32];
  i64 code;
  int ctrl;
  int alt;
  int shift;
  i64 deadline_ms;
} TtyHeldKey;

static u8  g_tty_q[TTY_Q_CAP];
static uz  g_tty_qh = 0;
static uz  g_tty_qt = 0;
static int g_tty_eof = 0;
static int g_tty_raw_depth = 0;
static i64 g_tty_release_ms = 120;
static int g_tty_seq_kitty = 0;
static int g_tty_seq_alt = 0;
static int g_tty_seq_cursor = 0;
static int g_tty_seq_mouse = 0;
static int g_tty_atexit_reg = 0;
static TtyHeldKey g_tty_held[TTY_HELD_MAX];

#if !defined(_WIN32)
static int g_tty_has_saved = 0;
static struct termios g_tty_saved;
static int g_tty_sig_owned[3] = {0, 0, 0};
static struct sigaction g_tty_sig_prev[3];
#endif

static void tty_emit_raw_str_c(cstr s) {
  if (!s || !*s) return;
  uz n = strlen(s), off = 0;
  while (off < n) {
    ssize_t w = write(STDOUT_FILENO, s + off, n - off);
    if (w < 0) {
      if (errno == EINTR) continue;
      break;
    }
    off += (uz)w;
  }
}

static void tty_raw_restore_os_c(int kitty, int alt, int cursor, int mouse) {
  if (isatty(STDOUT_FILENO)) {
    if (mouse)  tty_emit_raw_str_c("\x1b[?1006l\x1b[?1002l\x1b[?1000l");
    if (kitty)  tty_emit_raw_str_c("\x1b[<u");
    if (cursor) tty_emit_raw_str_c("\x1b[?25h");
    if (alt)    tty_emit_raw_str_c("\x1b[?1049l");
  }
#if !defined(_WIN32)
  if (g_tty_has_saved && isatty(STDIN_FILENO)) {
    (void)tcsetattr(STDIN_FILENO, TCSANOW, &g_tty_saved);
  }
  g_tty_has_saved = 0;
#endif
}

#if !defined(_WIN32)
static void tty_raw_sig_handler_c(int sig) {
  if (g_tty_raw_depth > 0) {
    tty_raw_restore_os_c(g_tty_seq_kitty, g_tty_seq_alt, g_tty_seq_cursor, g_tty_seq_mouse);
    g_tty_raw_depth = 0;
  }
  signal(sig, SIG_DFL);
  raise(sig);
}

static void tty_raw_install_sigs_c(void) {
  static const int sigs[3] = { SIGINT, SIGTERM, SIGHUP };
  for (int k = 0; k < 3; k++) {
    g_tty_sig_owned[k] = 0;
    if (g_sig_handlers[k] != NULL) continue;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = tty_raw_sig_handler_c;
    sigemptyset(&sa.sa_mask);
    if (sigaction(sigs[k], &sa, &g_tty_sig_prev[k]) == 0) {
      g_tty_sig_owned[k] = 1;
    }
  }
}

static void tty_raw_restore_sigs_c(void) {
  static const int sigs[3] = { SIGINT, SIGTERM, SIGHUP };
  for (int k = 0; k < 3; k++) {
    if (g_tty_sig_owned[k]) {
      if (g_sig_handlers[k] == NULL) {
        (void)sigaction(sigs[k], &g_tty_sig_prev[k], NULL);
      }
      g_tty_sig_owned[k] = 0;
    }
  }
}
#endif

static void tty_raw_atexit_c(void) {
  if (g_tty_raw_depth > 0) {
    tty_raw_restore_os_c(g_tty_seq_kitty, g_tty_seq_alt, g_tty_seq_cursor, g_tty_seq_mouse);
    g_tty_raw_depth = 0;
  }
}

static i64 tty_now_mono_ms_c(void) {
  struct timespec ts;
#if defined(CLOCK_MONOTONIC)
  if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
    return (i64)ts.tv_sec * 1000LL + (i64)(ts.tv_nsec / 1000000L);
#endif
  if (clock_gettime(CLOCK_REALTIME, &ts) == 0)
    return (i64)ts.tv_sec * 1000LL + (i64)(ts.tv_nsec / 1000000L);
  return (i64)time(NULL) * 1000LL;
}

static uz tty_q_len_c(void) {
  return g_tty_qt >= g_tty_qh ? (g_tty_qt - g_tty_qh) : 0;
}

static void tty_q_compact_c(void) {
  uz n = tty_q_len_c();
  if (n == 0) { g_tty_qh = g_tty_qt = 0; return; }
  if (g_tty_qh > 0) {
    memmove(g_tty_q, g_tty_q + g_tty_qh, n);
    g_tty_qh = 0;
    g_tty_qt = n;
  }
}

static u8 tty_q_peek_c(uz idx) { return g_tty_q[g_tty_qh + idx]; }

static u8 tty_q_pop_c(void) {
  u8 b = g_tty_q[g_tty_qh++];
  if (g_tty_qh == g_tty_qt) g_tty_qh = g_tty_qt = 0;
  return b;
}

static void tty_q_drop_c(uz n) {
  g_tty_qh += n;
  if (g_tty_qh >= g_tty_qt) g_tty_qh = g_tty_qt = 0;
}

/* Fill stdin queue waiting up to wait_ms (-1 = forever, 0 = non-blocking).
 * Returns: 1 got bytes, 0 timeout, -1 EOF, -2 error/trap error. */
static int tty_q_fill_c(i64 wait_ms, Env *env) {
  if (g_tty_eof) return -1;
  tty_q_compact_c();
  if (g_tty_qt >= TTY_Q_CAP) return 1;
  i64 start = (wait_ms > 0) ? tty_now_mono_ms_c() : 0;
  for (;;) {
    if (g_sig_any) {
      dispatch_pending_signals_c(env);
      if (g_err) return -2;
    }
    int pto = -1;
    if (wait_ms == 0) pto = 0;
    else if (wait_ms > 0) {
      i64 rem = wait_ms - (tty_now_mono_ms_c() - start);
      if (rem <= 0) return 0;
      pto = (rem > 50) ? 50 : (int)rem;
    } else {
      pto = 50;
    }
    struct pollfd pfd;
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int pr = poll(&pfd, 1, pto);
    if (pr < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    if (pr == 0) {
      if (wait_ms == 0) return 0;
      if (wait_ms > 0 && (tty_now_mono_ms_c() - start) >= wait_ms) return 0;
      continue;
    }
    if (pfd.revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) {
      uz space = TTY_Q_CAP - g_tty_qt;
      if (space > 128) space = 128;
      ssize_t r = read(STDIN_FILENO, g_tty_q + g_tty_qt, space);
      if (r > 0) { g_tty_qt += (uz)r; return 1; }
      if (r == 0) { g_tty_eof = 1; return -1; }
      if (errno == EINTR) continue;
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
        if (wait_ms == 0) return 0;
        continue;
      }
      g_tty_eof = 1;
      return -1;
    }
  }
}

static Val *tty_mk_key_ev_c(cstr ev_type, cstr key, i64 code, int ctrl, int alt, int shift, cstr proto) {
  Val *m = mkm();
  mputs(m, "type", ev_type);
  mputs(m, "key", key);
  mputi(m, "code", code);
  mput(m, "ctrl", ctrl ? V_TRUE : V_FALSE);
  mput(m, "alt", alt ? V_TRUE : V_FALSE);
  mput(m, "shift", shift ? V_TRUE : V_FALSE);
  mputs(m, "protocol", proto);
  return m;
}

static void tty_held_clear_c(void) {
  memset(g_tty_held, 0, sizeof(g_tty_held));
}

/* Returns ms until earliest held key expires, or -1 if none held. */
static i64 tty_held_next_ms_c(i64 now) {
  i64 best = -1;
  for (int i = 0; i < TTY_HELD_MAX; i++) {
    if (!g_tty_held[i].active) continue;
    i64 rem = g_tty_held[i].deadline_ms - now;
    if (rem < 0) rem = 0;
    if (best < 0 || rem < best) best = rem;
  }
  return best;
}

static Val *tty_held_pop_expired_c(i64 now, int force_any) {
  int best_i = -1;
  for (int i = 0; i < TTY_HELD_MAX; i++) {
    if (!g_tty_held[i].active) continue;
    if (!force_any && g_tty_held[i].deadline_ms > now) continue;
    if (best_i < 0 || g_tty_held[i].deadline_ms < g_tty_held[best_i].deadline_ms) best_i = i;
  }
  if (best_i < 0) return NULL;
  TtyHeldKey hk = g_tty_held[best_i];
  g_tty_held[best_i].active = 0;
  return tty_mk_key_ev_c("up", hk.key, hk.code, hk.ctrl, hk.alt, hk.shift, "synth");
}

/* Track a VT keypress; returns "repeat" if already held, else "down". */
static cstr tty_held_touch_c(cstr key, i64 code, int ctrl, int alt, int shift) {
  i64 dl = tty_now_mono_ms_c() + g_tty_release_ms;
  int free_i = -1, oldest_i = 0;
  for (int i = 0; i < TTY_HELD_MAX; i++) {
    if (g_tty_held[i].active) {
      if (STREQ(g_tty_held[i].key, key) && g_tty_held[i].ctrl == ctrl &&
          g_tty_held[i].alt == alt && g_tty_held[i].shift == shift) {
        g_tty_held[i].deadline_ms = dl;
        return "repeat";
      }
      if (g_tty_held[i].deadline_ms < g_tty_held[oldest_i].deadline_ms) oldest_i = i;
    } else if (free_i < 0) {
      free_i = i;
    }
  }
  int slot = (free_i >= 0) ? free_i : oldest_i;
  g_tty_held[slot].active = 1;
  snprintf(g_tty_held[slot].key, sizeof(g_tty_held[slot].key), "%s", key);
  g_tty_held[slot].code = code;
  g_tty_held[slot].ctrl = ctrl;
  g_tty_held[slot].alt = alt;
  g_tty_held[slot].shift = shift;
  g_tty_held[slot].deadline_ms = dl;
  return "down";
}

static void tty_cp_to_name_c(i64 cp, char *out, uz outsz) {
  switch (cp) {
  case 9:     snprintf(out, outsz, "tab"); return;
  case 13:    snprintf(out, outsz, "enter"); return;
  case 27:    snprintf(out, outsz, "escape"); return;
  case 32:    snprintf(out, outsz, "space"); return;
  case 127:   snprintf(out, outsz, "backspace"); return;
  case 57358: snprintf(out, outsz, "caps-lock"); return;
  case 57414: snprintf(out, outsz, "kp-enter"); return;
  case 57417: snprintf(out, outsz, "left"); return;
  case 57418: snprintf(out, outsz, "right"); return;
  case 57419: snprintf(out, outsz, "up"); return;
  case 57420: snprintf(out, outsz, "down"); return;
  case 57421: snprintf(out, outsz, "page-up"); return;
  case 57422: snprintf(out, outsz, "page-down"); return;
  case 57423: snprintf(out, outsz, "home"); return;
  case 57424: snprintf(out, outsz, "end"); return;
  case 57425: snprintf(out, outsz, "insert"); return;
  case 57426: snprintf(out, outsz, "delete"); return;
  case 57441: snprintf(out, outsz, "left-shift"); return;
  case 57442: snprintf(out, outsz, "left-ctrl"); return;
  case 57443: snprintf(out, outsz, "left-alt"); return;
  case 57444: snprintf(out, outsz, "left-super"); return;
  case 57447: snprintf(out, outsz, "right-shift"); return;
  case 57448: snprintf(out, outsz, "right-ctrl"); return;
  case 57449: snprintf(out, outsz, "right-alt"); return;
  case 57450: snprintf(out, outsz, "right-super"); return;
  default: break;
  }
  if (cp >= 57376 && cp <= 57398) { snprintf(out, outsz, "f%lld", (cp - 57376) + 13); return; }
  if (cp >= 57399 && cp <= 57408) { snprintf(out, outsz, "kp-%lld", cp - 57399); return; }
  if (cp >= 33 && cp <= 126) { out[0] = (char)cp; out[1] = '\0'; return; }
  if (cp >= 128 && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF)) {
    u32 u = (u32)cp;
    if (u < 0x800 && outsz >= 3) {
      out[0] = (char)(0xC0 | (u >> 6)); out[1] = (char)(0x80 | (u & 0x3F)); out[2] = '\0'; return;
    } else if (u < 0x10000 && outsz >= 4) {
      out[0] = (char)(0xE0 | (u >> 12)); out[1] = (char)(0x80 | ((u >> 6) & 0x3F));
      out[2] = (char)(0x80 | (u & 0x3F)); out[3] = '\0'; return;
    } else if (outsz >= 5) {
      out[0] = (char)(0xF0 | (u >> 18)); out[1] = (char)(0x80 | ((u >> 12) & 0x3F));
      out[2] = (char)(0x80 | ((u >> 6) & 0x3F)); out[3] = (char)(0x80 | (u & 0x3F)); out[4] = '\0'; return;
    }
  }
  snprintf(out, outsz, "key-%lld", cp);
}

static i64 tty_parse_dec_prefix_c(cstr s, uz len, i64 cap, int *got_out) {
  i64 v = 0;
  int got = 0;
  for (uz i = 0; i < len && s[i] >= '0' && s[i] <= '9'; i++) {
    got = 1;
    if (v <= cap) {
      v = v * 10 + (s[i] - '0');
      if (v > cap) v = cap;
    }
  }
  if (got_out) *got_out = got;
  return v;
}

static void tty_parse_mod_ev_c(cstr s, uz len, int *ctrl, int *alt, int *shift, int *ev_out, int *has_ev) {
  *ctrl = 0; *alt = 0; *shift = 0; *ev_out = 1; *has_ev = 0;
  if (len == 0) return;
  /* Strip optional 3rd CSI parameter (;text-as-codepoints) */
  for (uz k = 0; k < len; k++) { if (s[k] == ';') { len = k; break; } }
  uz col = len;
  for (uz k = 0; k < len; k++) { if (s[k] == ':') { col = k; break; } }
  int got_m = 0;
  i64 mod = tty_parse_dec_prefix_c(s, col, 9999999LL, &got_m);
  if (got_m && mod >= 1) {
    i64 m = mod - 1;
    *shift = (m & 1) ? 1 : 0;
    *alt   = (m & 2) ? 1 : 0;
    *ctrl  = (m & 4) ? 1 : 0;
  }
  if (col < len) {
    int got_e = 0;
    i64 ev = tty_parse_dec_prefix_c(s + col + 1, len - col - 1, 999LL, &got_e);
    if (got_e && ev >= 1 && ev <= 3) {
      *ev_out = (int)ev;
      *has_ev = 1;
    }
  }
}

static Val *tty_parse_csi_c(const u8 *seq, uz slen, u8 fin) {
  /* SGR Mouse: CSI < b;x;y M|m */
  if (slen > 0 && seq[0] == '<' && (fin == 'M' || fin == 'm')) {
    i64 vals[3] = {0, 0, 0};
    uz pos = 1;
    for (int vi = 0; vi < 3 && pos <= slen; vi++) {
      uz end = pos;
      while (end < slen && seq[end] != ';') end++;
      int g = 0;
      vals[vi] = tty_parse_dec_prefix_c((cstr)(seq + pos), end - pos, 9999999LL, &g);
      if (end >= slen) break;
      pos = end + 1;
    }
    i64 b = vals[0], x = vals[1], y = vals[2];
    int shift = (b & 4) ? 1 : 0;
    int alt   = (b & 8) ? 1 : 0;
    int ctrl  = (b & 16) ? 1 : 0;
    cstr act = "down";
    i64 btn = ((b & 3) == 3) ? 0 : ((b & 3) + 1);
    if (b & 64) {
      act = (b & 1) ? "wheel-down" : "wheel-up";
      btn = (b & 1) ? 5 : 4;
    } else if (fin == 'm') {
      act = "up";
    } else if (b & 32) {
      act = "drag";
    }
    Val *m = mkm();
    mputs(m, "type", "mouse");
    mputs(m, "action", act);
    mputi(m, "button", btn);
    mputi(m, "x", x);
    mputi(m, "y", y);
    mput(m, "ctrl", ctrl ? V_TRUE : V_FALSE);
    mput(m, "alt", alt ? V_TRUE : V_FALSE);
    mput(m, "shift", shift ? V_TRUE : V_FALSE);
    mputs(m, "protocol", "sgr");
    return m;
  }

  /* Split CSI params on ';' -> p0, p1 (rest) */
  cstr p0 = (cstr)seq, p1 = NULL;
  uz l0 = slen, l1 = 0;
  for (uz i = 0; i < slen; i++) {
    if (seq[i] == ';') { l0 = i; p1 = (cstr)(seq + i + 1); l1 = slen - i - 1; break; }
  }
  /* Parse primary integer before optional ':' in p0 */
  uz c0 = l0;
  for (uz i = 0; i < l0; i++) { if (p0[i] == ':') { c0 = i; break; } }
  int has_n0 = 0;
  i64 n0 = tty_parse_dec_prefix_c(p0, c0, 99999999LL, &has_n0);
  int ctrl = 0, alt = 0, shift = 0, ev_num = 1, has_ev = 0;
  if (p1) tty_parse_mod_ev_c(p1, l1, &ctrl, &alt, &shift, &ev_num, &has_ev);

  /* Kitty Keyboard Protocol: CSI <cp>[:...] [; <mod>[:<ev>]] u */
  if (fin == 'u' && has_n0) {
    char kname[32];
    tty_cp_to_name_c(n0, kname, sizeof(kname));
    cstr evs = (ev_num == 3) ? "up" : ((ev_num == 2) ? "repeat" : "down");
    return tty_mk_key_ev_c(evs, kname, n0, ctrl, alt, shift, "kitty");
  }

  cstr kname = NULL;
  if (fin == 'A') kname = "up";
  else if (fin == 'B') kname = "down";
  else if (fin == 'C') kname = "right";
  else if (fin == 'D') kname = "left";
  else if (fin == 'E') kname = "begin";
  else if (fin == 'F') kname = "end";
  else if (fin == 'H') kname = "home";
  else if (fin == 'P') kname = "f1";
  else if (fin == 'Q') kname = "f2";
  else if (fin == 'R') kname = "f3";
  else if (fin == 'S') kname = "f4";
  else if (fin == 'Z') { kname = "tab"; shift = 1; }
  else if (fin == '~' && has_n0) {
    switch (n0) {
    case 1: case 7: kname = "home"; break;
    case 2: kname = "insert"; break;
    case 3: kname = "delete"; break;
    case 4: case 8: kname = "end"; break;
    case 5: kname = "page-up"; break;
    case 6: kname = "page-down"; break;
    case 11: kname = "f1"; break;
    case 12: kname = "f2"; break;
    case 13: kname = "f3"; break;
    case 14: kname = "f4"; break;
    case 15: kname = "f5"; break;
    case 17: kname = "f6"; break;
    case 18: kname = "f7"; break;
    case 19: kname = "f8"; break;
    case 20: kname = "f9"; break;
    case 21: kname = "f10"; break;
    case 23: kname = "f11"; break;
    case 24: kname = "f12"; break;
    default: break;
    }
  }
  if (!kname) kname = "unknown";
  if (has_ev) {
    cstr evs = (ev_num == 3) ? "up" : ((ev_num == 2) ? "repeat" : "down");
    return tty_mk_key_ev_c(evs, kname, 0, ctrl, alt, shift, "kitty");
  }
  cstr evs = tty_held_touch_c(kname, 0, ctrl, alt, shift);
  return tty_mk_key_ev_c(evs, kname, 0, ctrl, alt, shift, "vt");
}

static Val *tty_parse_byte_c(u8 b, int alt) {
  char kb[16];
  cstr k = kb;
  i64 code = (i64)b;
  int ctrl = 0, shift = 0;
  if (b == 0) { k = "space"; ctrl = 1; code = 32; }
  else if (b == 9) { k = "tab"; }
  else if (b == 10 || b == 13) { k = "enter"; code = 13; }
  else if (b == 8 || b == 127) { k = "backspace"; code = 127; }
  else if (b == 27) { k = "escape"; }
  else if (b >= 1 && b <= 26) {
    kb[0] = (char)('a' + (b - 1)); kb[1] = '\0'; ctrl = 1; code = (i64)kb[0];
  } else if (b == 32) { k = "space"; }
  else if (b >= 33 && b <= 126) {
    kb[0] = (char)b; kb[1] = '\0';
    if (b >= 'A' && b <= 'Z') shift = 1;
  } else {
    snprintf(kb, sizeof(kb), "byte-%u", (unsigned)b);
  }
  cstr evs = tty_held_touch_c(k, code, ctrl, alt, shift);
  return tty_mk_key_ev_c(evs, k, code, ctrl, alt, shift, "vt");
}

static Val *tty_read_event_c(i64 timeout_ms, Env *env) {
  i64 start = (timeout_ms > 0) ? tty_now_mono_ms_c() : 0;
  for (;;) {
    i64 now = tty_now_mono_ms_c();
    /* 1. Drain immediately-available input bytes BEFORE flushing expired synthetic VT key-ups */
    if (tty_q_len_c() == 0 && !g_tty_eof) {
      int fr0 = tty_q_fill_c(0, env);
      if (fr0 == -2) return V_NIL;
    }
    if (tty_q_len_c() == 0) {
      Val *sup = tty_held_pop_expired_c(now, 0);
      if (sup) return sup;
    }

    /* 2. If queue is empty, poll up to min(remaining_timeout, next_synth_up) */
    if (tty_q_len_c() == 0) {
      if (g_tty_eof) {
        Val *fup = tty_held_pop_expired_c(now, 1);
        if (fup) return fup;
        return tty_mk_key_ev_c("eof", "", 0, 0, 0, 0, "none");
      }
      i64 hrem = tty_held_next_ms_c(now);
      i64 wms = -1;
      if (timeout_ms == 0) {
        wms = 0;
      } else if (timeout_ms > 0) {
        i64 rem = timeout_ms - (now - start);
        if (rem <= 0) return tty_mk_key_ev_c("timeout", "", 0, 0, 0, 0, "none");
        wms = (hrem >= 0 && hrem < rem) ? hrem : rem;
      } else {
        wms = hrem; /* -1 if no held keys, else wait until earliest synthetic release */
      }
      int fr = tty_q_fill_c(wms, env);
      if (fr == -2) return V_NIL;
      if (fr == -1) {
        Val *fup = tty_held_pop_expired_c(tty_now_mono_ms_c(), 1);
        if (fup) return fup;
        return tty_mk_key_ev_c("eof", "", 0, 0, 0, 0, "none");
      }
      if (fr == 0) {
        Val *eup = tty_held_pop_expired_c(tty_now_mono_ms_c(), 0);
        if (eup) return eup;
        if (timeout_ms == 0 || (timeout_ms > 0 && (tty_now_mono_ms_c() - start) >= timeout_ms))
          return tty_mk_key_ev_c("timeout", "", 0, 0, 0, 0, "none");
        continue;
      }
    }

    /* 3. Parse next event from g_tty_q */
    u8 b0 = tty_q_pop_c();
    if (b0 == 27) {
      if (tty_q_len_c() == 0 && !g_tty_eof) {
        int fr = tty_q_fill_c((timeout_ms == 0) ? 0 : 25, env);
        if (fr == -2) return V_NIL;
      }
      if (tty_q_len_c() == 0) {
        cstr evs = tty_held_touch_c("escape", 27, 0, 0, 0);
        return tty_mk_key_ev_c(evs, "escape", 27, 0, 0, 0, "vt");
      }
      u8 b1 = tty_q_peek_c(0);
      if (b1 == '[') {
        tty_q_pop_c();
        u8 seq[64]; uz slen = 0; u8 fin = 0;
        for (;;) {
          if (tty_q_len_c() == 0 && !g_tty_eof) {
            int fr = tty_q_fill_c(25, env);
            if (fr == -2) return V_NIL;
            if (fr <= 0) break;
          }
          if (tty_q_len_c() == 0) break;
          u8 c = tty_q_pop_c();
          if (c >= 0x40 && c <= 0x7E) { fin = c; break; }
          if (slen < sizeof(seq) - 1) seq[slen++] = c;
          else break;
        }
        if (fin) return tty_parse_csi_c(seq, slen, fin);
        cstr evs = tty_held_touch_c("escape", 27, 0, 0, 0);
        return tty_mk_key_ev_c(evs, "escape", 27, 0, 0, 0, "vt");
      }
      if (b1 == 'O') {
        tty_q_pop_c();
        if (tty_q_len_c() == 0 && !g_tty_eof) {
          int fr = tty_q_fill_c(25, env);
          if (fr == -2) return V_NIL;
        }
        if (tty_q_len_c() > 0) {
          u8 c = tty_q_pop_c();
          cstr kn = NULL;
          if (c == 'P') kn = "f1";
          else if (c == 'Q') kn = "f2";
          else if (c == 'R') kn = "f3";
          else if (c == 'S') kn = "f4";
          else if (c == 'A') kn = "up";
          else if (c == 'B') kn = "down";
          else if (c == 'C') kn = "right";
          else if (c == 'D') kn = "left";
          else if (c == 'H') kn = "home";
          else if (c == 'F') kn = "end";
          if (kn) {
            cstr evs = tty_held_touch_c(kn, 0, 0, 0, 0);
            return tty_mk_key_ev_c(evs, kn, 0, 0, 0, 0, "vt");
          }
        }
        cstr evs = tty_held_touch_c("escape", 27, 0, 0, 0);
        return tty_mk_key_ev_c(evs, "escape", 27, 0, 0, 0, "vt");
      }
      /* Alt + single byte */
      u8 ch = tty_q_pop_c();
      return tty_parse_byte_c(ch, 1);
    }

    /* UTF-8 multi-byte printable key */
    if (b0 >= 0xC2 && b0 <= 0xF4) {
      uz need = (b0 < 0xE0) ? 2 : ((b0 < 0xF0) ? 3 : 4);
      while (tty_q_len_c() < need - 1 && !g_tty_eof) {
        int fr = tty_q_fill_c(25, env);
        if (fr == -2) return V_NIL;
        if (fr <= 0) break;
      }
      if (tty_q_len_c() >= need - 1) {
        u8 ub[5]; ub[0] = b0;
        int ok = 1;
        for (uz k = 1; k < need; k++) {
          ub[k] = tty_q_peek_c(k - 1);
          if ((ub[k] & 0xC0) != 0x80) { ok = 0; break; }
        }
        if (ok) {
          i64 cp = 0;
          if (need == 2) cp = ((i64)(ub[0] & 0x1F) << 6) | (ub[1] & 0x3F);
          else if (need == 3) cp = ((i64)(ub[0] & 0x0F) << 12) | ((i64)(ub[1] & 0x3F) << 6) | (ub[2] & 0x3F);
          else cp = ((i64)(ub[0] & 0x07) << 18) | ((i64)(ub[1] & 0x3F) << 12) | ((i64)(ub[2] & 0x3F) << 6) | (ub[3] & 0x3F);
          int valid = ((need == 2 && cp >= 0x80) ||
                       (need == 3 && cp >= 0x800 && !(cp >= 0xD800 && cp <= 0xDFFF)) ||
                       (need == 4 && cp >= 0x10000 && cp <= 0x10FFFF));
          if (valid) {
            tty_q_drop_c(need - 1);
            ub[need] = '\0';
            cstr evs = tty_held_touch_c((cstr)ub, cp, 0, 0, 0);
            return tty_mk_key_ev_c(evs, (cstr)ub, cp, 0, 0, 0, "vt");
          }
        }
      }
    }
    return tty_parse_byte_c(b0, 0);
  }
}

/* ---- Pure-Core Sound Synthesizer Tables & DSP ---------------------------- */
#define AUDIO_MAX_SAMPLES 2646000LL

static const i64 AUDIO_MIDI_MHZ[128] = {
  8176, 8662, 9177, 9723, 10301, 10913, 11562, 12250,
  12978, 13750, 14568, 15434, 16352, 17324, 18354, 19445,
  20602, 21827, 23125, 24500, 25957, 27500, 29135, 30868,
  32703, 34648, 36708, 38891, 41203, 43654, 46249, 48999,
  51913, 55000, 58270, 61735, 65406, 69296, 73416, 77782,
  82407, 87307, 92499, 97999, 103826, 110000, 116541, 123471,
  130813, 138591, 146832, 155563, 164814, 174614, 184997, 195998,
  207652, 220000, 233082, 246942, 261626, 277183, 293665, 311127,
  329628, 349228, 369994, 391995, 415305, 440000, 466164, 493883,
  523251, 554365, 587330, 622254, 659255, 698456, 739989, 783991,
  830609, 880000, 932328, 987767, 1046502, 1108731, 1174659, 1244508,
  1318510, 1396913, 1479978, 1567982, 1661219, 1760000, 1864655, 1975533,
  2093005, 2217461, 2349318, 2489016, 2637020, 2793826, 2959955, 3135963,
  3322438, 3520000, 3729310, 3951066, 4186009, 4434922, 4698636, 4978032,
  5274041, 5587652, 5919911, 6271927, 6644875, 7040000, 7458620, 7902133,
  8372018, 8869844, 9397273, 9956063, 10548082, 11175303, 11839822, 12543854
};

static const i64 AUDIO_SINE65[65] = {
  0, 804, 1608, 2410, 3212, 4011, 4808, 5602, 6393, 7179, 7962, 8739, 9512,
  10278, 11039, 11793, 12539, 13279, 14010, 14732, 15446, 16151, 16846, 17530, 18204, 18868,
  19519, 20159, 20787, 21403, 22005, 22594, 23170, 23731, 24279, 24811, 25329, 25832, 26319,
  26790, 27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956, 30273, 30571, 30852, 31113,
  31356, 31580, 31785, 31971, 32137, 32285, 32412, 32521, 32609, 32678, 32728, 32757, 32767
};

static i64 audio_sine256_c(u32 idx) {
  idx &= 255U;
  if (idx <= 64U) return AUDIO_SINE65[idx];
  if (idx <= 128U) return AUDIO_SINE65[128U - idx];
  if (idx <= 192U) return -AUDIO_SINE65[idx - 128U];
  return -AUDIO_SINE65[256U - idx];
}

static int audio_parse_note_c(cstr caller, Val *v, i64 *out_mhz) {
  if (v->type == T_INT) {
    if (v->u.i < 0 || v->u.i > 127) {
      rerr("%s: MIDI note must be 0..127", caller);
      return 0;
    }
    *out_mhz = AUDIO_MIDI_MHZ[v->u.i];
    return 1;
  }
  if (v->type != T_STR) {
    rerr("%s: expected note str or MIDI int 0..127", caller);
    return 0;
  }
  cstr s = SS(v);
  uz len = SL(v);
  if (len < 2 || len > 5) { rerr("%s: invalid note '%s'", caller, s); return 0; }
  char ltr = s[0];
  if (ltr >= 'a' && ltr <= 'g') ltr = (char)(ltr - 32);
  int semi = -1;
  switch (ltr) {
  case 'C': semi = 0; break;
  case 'D': semi = 2; break;
  case 'E': semi = 4; break;
  case 'F': semi = 5; break;
  case 'G': semi = 7; break;
  case 'A': semi = 9; break;
  case 'B': semi = 11; break;
  default: rerr("%s: invalid note '%s'", caller, s); return 0;
  }
  uz pos = 1;
  if (pos < len && (s[pos] == '#' || s[pos] == 'b')) {
    semi += (s[pos] == '#') ? 1 : -1;
    pos++;
  }
  if (pos >= len) { rerr("%s: invalid note '%s'", caller, s); return 0; }
  uz rlen = len - pos;
  i64 oct = 0;
  if (rlen == 2 && s[pos] == '-' && s[pos + 1] == '1') {
    oct = -1;
  } else if (rlen == 1 && s[pos] >= '0' && s[pos] <= '9') {
    oct = (i64)(s[pos] - '0');
  } else {
    rerr("%s: invalid note '%s'", caller, s);
    return 0;
  }
  i64 midi = (oct + 1) * 12 + semi;
  if (midi < 0 || midi > 127) {
    rerr("%s: note out of MIDI range (0..127)", caller);
    return 0;
  }
  *out_mhz = AUDIO_MIDI_MHZ[midi];
  return 1;
}

typedef struct {
  int wave; /* 0=sine, 1=square, 2=triangle, 3=saw, 4=noise */
  i64 freq_mhz;
  i64 duration_ms;
  i64 sample_rate;
  i64 amp;
  i64 attack_ms;
  i64 decay_ms;
  i64 sustain;
  i64 release_ms;
  u32 seed;
} AudioSynthSpec;

static int audio_parse_wave_c(cstr caller, cstr ws, int *out_w) {
  if (STREQ(ws, "sine"))     { *out_w = 0; return 1; }
  if (STREQ(ws, "square"))   { *out_w = 1; return 1; }
  if (STREQ(ws, "triangle")) { *out_w = 2; return 1; }
  if (STREQ(ws, "saw"))      { *out_w = 3; return 1; }
  if (STREQ(ws, "noise"))    { *out_w = 4; return 1; }
  rerr("%s: unknown wave '%s' (expected sine|square|triangle|saw|noise)", caller, ws);
  return 0;
}

static int audio_parse_spec_c(cstr caller, Val *m, AudioSynthSpec *sp, int is_seq) {
  sp->wave = 0;
  sp->freq_mhz = 440000;
  sp->duration_ms = is_seq ? 150 : 250;
  sp->sample_rate = 22050;
  sp->amp = 500;
  sp->attack_ms = 5;
  sp->decay_ms = 20;
  sp->sustain = 700;
  sp->release_ms = 20;
  sp->seed = 1U;
  if (!m) return 1;
  int f = 0;
  Val *v = mget(m, "wave", &f);
  if (f) {
    if (!expect_t(caller, v, T_STR)) return 0;
    if (!audio_parse_wave_c(caller, SS(v), &sp->wave)) return 0;
  }
  v = mget(m, "sample_rate", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    if (v->u.i < 8000 || v->u.i > 48000) { rerr("%s: sample_rate must be 8000..48000", caller); return 0; }
    sp->sample_rate = v->u.i;
  }
  if (is_seq) {
    v = mget(m, "tempo", &f);
    if (f) {
      if (!expect_t(caller, v, T_INT)) return 0;
      if (v->u.i < 20 || v->u.i > 600) { rerr("%s: tempo must be 20..600 BPM", caller); return 0; }
      sp->duration_ms = 60000LL / v->u.i;
    }
  }
  v = mget(m, "duration_ms", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    if (v->u.i < 1 || v->u.i > 60000) { rerr("%s: duration_ms must be 1..60000", caller); return 0; }
    sp->duration_ms = v->u.i;
  }
  v = mget(m, "freq_mhz", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    if (v->u.i < 1 || v->u.i > 20000000) { rerr("%s: freq_mhz must be 1..20000000", caller); return 0; }
    sp->freq_mhz = v->u.i;
  } else {
    v = mget(m, "freq_hz", &f);
    if (f) {
      if (!expect_t(caller, v, T_INT)) return 0;
      if (v->u.i < 1 || v->u.i > 20000) { rerr("%s: freq_hz must be 1..20000", caller); return 0; }
      sp->freq_mhz = v->u.i * 1000LL;
    } else {
      v = mget(m, "note", &f);
      if (f) {
        if (!audio_parse_note_c(caller, v, &sp->freq_mhz)) return 0;
      }
    }
  }
  v = mget(m, "amp", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    if (v->u.i < 0 || v->u.i > 1000) { rerr("%s: amp must be 0..1000", caller); return 0; }
    sp->amp = v->u.i;
  }
  v = mget(m, "attack_ms", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    if (v->u.i < 0 || v->u.i > 60000) { rerr("%s: attack_ms must be 0..60000", caller); return 0; }
    sp->attack_ms = v->u.i;
  }
  v = mget(m, "decay_ms", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    if (v->u.i < 0 || v->u.i > 60000) { rerr("%s: decay_ms must be 0..60000", caller); return 0; }
    sp->decay_ms = v->u.i;
  }
  v = mget(m, "sustain", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    if (v->u.i < 0 || v->u.i > 1000) { rerr("%s: sustain must be 0..1000", caller); return 0; }
    sp->sustain = v->u.i;
  }
  v = mget(m, "release_ms", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    if (v->u.i < 0 || v->u.i > 60000) { rerr("%s: release_ms must be 0..60000", caller); return 0; }
    sp->release_ms = v->u.i;
  }
  v = mget(m, "seed", &f);
  if (f) {
    if (!expect_t(caller, v, T_INT)) return 0;
    sp->seed = (u32)((u64)v->u.i & 0xFFFFFFFFULL);
  }
  return 1;
}

static void audio_synth_append_c(const AudioSynthSpec *sp, Val *out) {
  i64 n = (sp->sample_rate * sp->duration_ms) / 1000LL;
  if (n <= 0) return;
  i64 att_n = (sp->sample_rate * sp->attack_ms) / 1000LL;
  i64 dec_n = (sp->sample_rate * sp->decay_ms) / 1000LL;
  i64 rel_n = (sp->sample_rate * sp->release_ms) / 1000LL;
  if (rel_n > n) rel_n = n;
  i64 rel_start = n - rel_n;
  u32 ph = 0U;
  u32 step = (u32)(((u64)sp->freq_mhz * 1073741824ULL) / ((u64)sp->sample_rate * 250ULL));
  u32 rng = sp->seed ? sp->seed : 2463534242U;
  for (i64 i = 0; i < n; i++) {
    i64 e;
    if (att_n > 0 && i < att_n) {
      e = (i * 1000LL) / att_n;
    } else if (dec_n > 0 && i < att_n + dec_n) {
      e = 1000LL - ((i - att_n) * (1000LL - sp->sustain)) / dec_n;
    } else {
      e = sp->sustain;
    }
    if (rel_n > 0 && i >= rel_start) {
      e = (e * (n - i)) / rel_n;
    }
    i64 raw = 0;
    if (sp->wave == 0) {
      u32 idx = (ph >> 24) & 255U;
      u32 frac = (ph >> 16) & 255U;
      i64 y0 = audio_sine256_c(idx);
      i64 y1 = audio_sine256_c((idx + 1U) & 255U);
      i64 d = y1 - y0;
      if (d >= 0) raw = y0 + (i64)(((u64)d * (u64)frac) >> 8);
      else        raw = y0 - (i64)(((u64)(-d) * (u64)frac) >> 8);
    } else if (sp->wave == 1) {
      raw = ((ph >> 31) & 1U) ? -32767 : 32767;
    } else if (sp->wave == 2) {
      i64 q = (i64)((ph >> 16) & 65535U);
      raw = (q < 32768) ? (q * 2 - 32767) : (98301 - q * 2);
      if (raw > 32767) raw = 32767;
      if (raw < -32767) raw = -32767;
    } else if (sp->wave == 3) {
      raw = (i64)((ph >> 16) & 65535U) - 32768;
    } else {
      rng ^= (rng << 13);
      rng ^= (rng >> 17);
      rng ^= (rng << 5);
      raw = (i64)(rng & 65535U) - 32768;
    }
    ph += step;
    int neg = (raw < 0);
    i64 a = neg ? -raw : raw;
    i64 m = (((a * e) / 1000LL) * sp->amp) / 1000LL;
    i64 s = neg ? -m : m;
    if (s > 32767) s = 32767;
    if (s < -32768) s = -32768;
    lpush(out, mki(s));
  }
}

static u16 audio_le16_c(const u8 *p) { return (u16)((u16)p[0] | ((u16)p[1] << 8)); }
static u32 audio_le32_c(const u8 *p) {
  return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static Val *call_builtin_game_audio(cstr name, Val **args, uz argc, Env *env) {
  /* ---- Real-Time Non-Canonical Game Input (core) ---- */
  FN("tty/with-raw") {
    CHK_AC(1, 2);
    Val *opts = NULL, *thunk = NULL;
    if (argc == 1) {
      thunk = args[0];
    } else {
      EXP_T(0, T_MAP);
      opts = args[0];
      thunk = args[1];
    }
    if (thunk->type != T_FN && thunk->type != T_PRIM)
      RERR("tty/with-raw: expected callable thunk");
    int opt_kitty = 1, opt_alt = 0, opt_cursor = 0, opt_mouse = 0;
    i64 opt_rel = g_tty_release_ms;
    if (opts) {
      int f = 0;
      Val *v = mget(opts, "kitty", &f);
      if (f) { if (!expect_t("tty/with-raw kitty", v, T_BOOL)) return V_NIL; opt_kitty = v->u.b ? 1 : 0; }
      v = mget(opts, "alt_screen", &f);
      if (f) { if (!expect_t("tty/with-raw alt_screen", v, T_BOOL)) return V_NIL; opt_alt = v->u.b ? 1 : 0; }
      v = mget(opts, "hide_cursor", &f);
      if (f) { if (!expect_t("tty/with-raw hide_cursor", v, T_BOOL)) return V_NIL; opt_cursor = v->u.b ? 1 : 0; }
      v = mget(opts, "mouse", &f);
      if (f) { if (!expect_t("tty/with-raw mouse", v, T_BOOL)) return V_NIL; opt_mouse = v->u.b ? 1 : 0; }
      v = mget(opts, "release_ms", &f);
      if (f) {
        if (!expect_t("tty/with-raw release_ms", v, T_INT)) return V_NIL;
        if (v->u.i < 10 || v->u.i > 5000) RERR("tty/with-raw: release_ms must be 10..5000");
        opt_rel = v->u.i;
      }
    }
    i64 prev_rel = g_tty_release_ms;
    int prev_depth = g_tty_raw_depth;
    g_tty_release_ms = opt_rel;
    if (prev_depth == 0) {
      if (!g_tty_atexit_reg) { atexit(tty_raw_atexit_c); g_tty_atexit_reg = 1; }
      g_tty_seq_kitty = opt_kitty;
      g_tty_seq_alt = opt_alt;
      g_tty_seq_cursor = opt_cursor;
      g_tty_seq_mouse = opt_mouse;
#if !defined(_WIN32)
      if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &g_tty_saved) == 0) {
        g_tty_has_saved = 1;
        struct termios raw = g_tty_saved;
        raw.c_lflag &= (tcflag_t)~(ICANON | ECHO | IEXTEN | ISIG);
        raw.c_iflag &= (tcflag_t)~(IXON | ICRNL);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        (void)tcsetattr(STDIN_FILENO, TCSANOW, &raw);
      }
      tty_raw_install_sigs_c();
#endif
      if (isatty(STDOUT_FILENO)) {
        if (opt_alt)    tty_emit_raw_str_c("\x1b[?1049h");
        if (opt_cursor) tty_emit_raw_str_c("\x1b[?25l");
        if (opt_kitty)  tty_emit_raw_str_c("\x1b[>11u");
        if (opt_mouse)  tty_emit_raw_str_c("\x1b[?1000h\x1b[?1002h\x1b[?1006h");
      }
    }
    g_tty_raw_depth++;
    Val *res = callv(thunk, NULL, 0, env);
    g_tty_raw_depth--;
    g_tty_release_ms = prev_rel;
    if (prev_depth == 0) {
      tty_raw_restore_os_c(opt_kitty, opt_alt, opt_cursor, opt_mouse);
#if !defined(_WIN32)
      tty_raw_restore_sigs_c();
#endif
      tty_held_clear_c();
    }
    return g_err ? V_NIL : res;
  }
  FN("tty/read-event") {
    CHK_AC(0, 1);
    i64 to_ms = -1;
    if (argc == 1) {
      EXP_T(0, T_INT);
      if (A0I < -1 || A0I > 86400000LL) RERR("tty/read-event: timeout-ms must be -1..86400000");
      to_ms = A0I;
    }
    return tty_read_event_c(to_ms, env);
  }
  FN("tty/read-key") {
    CHK_AC(0, 1);
    i64 to_ms = -1;
    if (argc == 1) {
      EXP_T(0, T_INT);
      if (A0I < -1 || A0I > 86400000LL) RERR("tty/read-key: timeout-ms must be -1..86400000");
      to_ms = A0I;
    }
    i64 start = (to_ms > 0) ? tty_now_mono_ms_c() : 0;
    for (;;) {
      i64 rem = to_ms;
      if (to_ms > 0) {
        rem = to_ms - (tty_now_mono_ms_c() - start);
        if (rem <= 0) return V_NIL;
      }
      Val *ev = tty_read_event_c(rem, env);
      CHK_ERR();
      int ft = 0, fk = 0;
      Val *tv = mget(ev, "type", &ft);
      Val *kv = mget(ev, "key", &fk);
      if (!ft || tv->type != T_STR) return V_NIL;
      cstr ts = SS(tv);
      if (STREQ(ts, "down") || STREQ(ts, "repeat")) return (fk ? kv : mks(""));
      if (STREQ(ts, "timeout") || STREQ(ts, "eof")) return V_NIL;
    }
  }

  /* ---- Pure-Core Sound Synthesizer & WAV Codec (core) ---- */
  FN("audio/note->hz") {
    CHK_AC(1, 1);
    i64 mhz = 0;
    if (!audio_parse_note_c("audio/note->hz", args[0], &mhz)) return V_NIL;
    return mki(mhz);
  }
  FN("audio/synth") {
    CHK_AC(1, 1); EXP_T(0, T_MAP);
    AudioSynthSpec sp;
    if (!audio_parse_spec_c("audio/synth", args[0], &sp, 0)) return V_NIL;
    i64 n = (sp.sample_rate * sp.duration_ms) / 1000LL;
    if (n > AUDIO_MAX_SAMPLES) RERR("audio/synth: output exceeds 2646000 sample limit");
    Val *out = mkl();
    audio_synth_append_c(&sp, out);
    return out;
  }
  FN("audio/seq") {
    CHK_AC(1, 2); EXP_T(0, T_STR);
    Val *opts = NULL;
    if (argc == 2) { EXP_T(1, T_MAP); opts = args[1]; }
    AudioSynthSpec base;
    if (!audio_parse_spec_c("audio/seq", opts, &base, 1)) return V_NIL;
    /* Pass 1: validate all tokens & total sample cap before allocating/synthesizing samples */
    {
      cstr vp = A0S;
      i64 vtot = 0;
      while (*vp) {
        while (*vp == ' ' || *vp == '\t' || *vp == '\r' || *vp == '\n') vp++;
        if (!*vp) break;
        cstr tok = vp;
        while (*vp && *vp != ' ' && *vp != '\t' && *vp != '\r' && *vp != '\n') vp++;
        uz tlen = (uz)(vp - tok);
        cstr col = (cstr)memchr(tok, ':', tlen);
        uz nlen = col ? (uz)(col - tok) : tlen;
        i64 dur = base.duration_ms;
        if (col) {
          uz dlen = tlen - nlen - 1;
          if (dlen == 0 || !parse_int_exact(col + 1, dlen, &dur) || dur < 1 || dur > 60000)
            RERR("audio/seq: invalid step duration in '%.*s'", (int)tlen, tok);
        }
        i64 ns = (base.sample_rate * dur) / 1000LL;
        if (vtot + ns > AUDIO_MAX_SAMPLES) RERR("audio/seq: output exceeds 2646000 sample limit");
        vtot += ns;
        if (!(nlen == 1 && (tok[0] == 'R' || tok[0] == 'r' || tok[0] == '-'))) {
          Val *nv = mk_str_n(tok, nlen);
          i64 tmp_f = 0;
          if (!audio_parse_note_c("audio/seq", nv, &tmp_f)) return V_NIL;
        }
      }
    }
    Val *out = mkl();
    cstr p = A0S;
    i64 total = 0;
    while (*p) {
      while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
      if (!*p) break;
      cstr tok = p;
      while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
      uz tlen = (uz)(p - tok);
      cstr col = (cstr)memchr(tok, ':', tlen);
      uz nlen = col ? (uz)(col - tok) : tlen;
      i64 dur = base.duration_ms;
      if (col) {
        uz dlen = tlen - nlen - 1;
        if (dlen == 0 || !parse_int_exact(col + 1, dlen, &dur) || dur < 1 || dur > 60000)
          RERR("audio/seq: invalid step duration in '%.*s'", (int)tlen, tok);
      }
      i64 ns = (base.sample_rate * dur) / 1000LL;
      if (total + ns > AUDIO_MAX_SAMPLES) RERR("audio/seq: output exceeds 2646000 sample limit");
      total += ns;
      if (nlen == 1 && (tok[0] == 'R' || tok[0] == 'r' || tok[0] == '-')) {
        for (i64 k = 0; k < ns; k++) lpush(out, mki(0));
      } else {
        Val *nv = mk_str_n(tok, nlen);
        AudioSynthSpec step = base;
        step.duration_ms = dur;
        if (!audio_parse_note_c("audio/seq", nv, &step.freq_mhz)) return V_NIL;
        audio_synth_append_c(&step, out);
      }
    }
    return out;
  }
  FN("audio/mix") {
    CHK_AC(1, 2); EXP_T(0, T_LIST);
    i64 gain = 1000;
    if (argc == 2) {
      EXP_T(1, T_INT);
      if (A1I < 0 || A1I > 10000) RERR("audio/mix: gain must be 0..10000");
      gain = A1I;
    }
    uz nt = LL(args[0]);
    if (nt > 64) RERR("audio/mix: too many tracks (limit: 64)");
    if (nt == 0) return mkl();
    uz max_len = 0;
    for (uz t = 0; t < nt; t++) {
      Val *tr = LI(args[0], t);
      if (tr->type != T_LIST) RERR("audio/mix: track %zu must be a list", t);
      if (LL(tr) > (uz)AUDIO_MAX_SAMPLES) RERR("audio/mix: track exceeds 2646000 sample limit");
      if (LL(tr) > max_len) max_len = LL(tr);
      for (uz i = 0; i < LL(tr); i++) {
        Val *el = LI(tr, i);
        if (el->type != T_INT || el->u.i < -32768 || el->u.i > 32767)
          RERR("audio/mix: sample must be int -32768..32767");
      }
    }
    Val *out = mkl();
    for (uz i = 0; i < max_len; i++) {
      i64 acc = 0;
      for (uz t = 0; t < nt; t++) {
        Val *tr = LI(args[0], t);
        if (i < LL(tr)) acc += LI(tr, i)->u.i;
      }
      int neg = (acc < 0);
      i64 a = neg ? -acc : acc;
      i64 m = (a * gain) / 1000LL;
      i64 s = neg ? -m : m;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      lpush(out, mki(s));
    }
    return out;
  }
  FN("audio/wav-encode") {
    CHK_AC(1, 2); EXP_T(0, T_LIST);
    i64 sr = 22050;
    if (argc == 2) {
      EXP_T(1, T_INT);
      if (A1I < 8000 || A1I > 48000) RERR("audio/wav-encode: sample_rate must be 8000..48000");
      sr = A1I;
    }
    uz ns = LL(args[0]);
    if ((i64)ns > AUDIO_MAX_SAMPLES) RERR("audio/wav-encode: exceeds 2646000 sample limit");
    u32 data_sz = (u32)(ns * 2u);
    u32 riff_sz = 36u + data_sz;
    u32 byte_rate = (u32)(sr * 2LL);
    u8 *buf = (u8 *)malloc(44u + (uz)data_sz);
    if (!buf) abort();
    memcpy(buf + 0, "RIFF", 4);
    buf[4]  = (u8)(riff_sz & 0xFF); buf[5]  = (u8)((riff_sz >> 8) & 0xFF);
    buf[6]  = (u8)((riff_sz >> 16) & 0xFF); buf[7] = (u8)((riff_sz >> 24) & 0xFF);
    memcpy(buf + 8, "WAVEfmt ", 8);
    buf[16] = 16; buf[17] = 0; buf[18] = 0; buf[19] = 0; /* fmt chunk size */
    buf[20] = 1;  buf[21] = 0; /* PCM format */
    buf[22] = 1;  buf[23] = 0; /* mono */
    buf[24] = (u8)(sr & 0xFF); buf[25] = (u8)((sr >> 8) & 0xFF);
    buf[26] = (u8)((sr >> 16) & 0xFF); buf[27] = (u8)((sr >> 24) & 0xFF);
    buf[28] = (u8)(byte_rate & 0xFF); buf[29] = (u8)((byte_rate >> 8) & 0xFF);
    buf[30] = (u8)((byte_rate >> 16) & 0xFF); buf[31] = (u8)((byte_rate >> 24) & 0xFF);
    buf[32] = 2;  buf[33] = 0; /* block align */
    buf[34] = 16; buf[35] = 0; /* bits per sample */
    memcpy(buf + 36, "data", 4);
    buf[40] = (u8)(data_sz & 0xFF); buf[41] = (u8)((data_sz >> 8) & 0xFF);
    buf[42] = (u8)((data_sz >> 16) & 0xFF); buf[43] = (u8)((data_sz >> 24) & 0xFF);
    for (uz i = 0; i < ns; i++) {
      Val *el = LI(args[0], i);
      if (el->type != T_INT || el->u.i < -32768 || el->u.i > 32767) {
        free(buf);
        RERR("audio/wav-encode: sample must be int -32768..32767");
      }
      u16 u = (u16)(el->u.i & 0xFFFF);
      buf[44u + i * 2u]     = (u8)(u & 0xFF);
      buf[44u + i * 2u + 1] = (u8)((u >> 8) & 0xFF);
    }
    Val *res = bytes_to_val_list_c(buf, 44u + (uz)data_sz);
    free(buf);
    return res;
  }
  FN("audio/wav-decode") {
    CHK_AC(1, 1); EXP_T(0, T_LIST);
    uz n = 0;
    u8 *b = val_list_to_bytes_c("audio/wav-decode", args[0], &n);
    if (!b) return V_NIL;
    if (n > 16777216u) { free(b); RERR("audio/wav-decode: input exceeds 16 MiB limit"); }
    if (n < 44u || memcmp(b, "RIFF", 4) != 0 || memcmp(b + 8, "WAVE", 4) != 0) {
      free(b); RERR("audio/wav-decode: invalid RIFF/WAVE header");
    }
    int has_fmt = 0, has_data = 0;
    u16 fmt = 0, ch = 0, bits = 0;
    u32 sr = 0, data_off = 0, data_sz = 0;
    uz pos = 12u;
    while (pos + 8u <= n) {
      u32 csz = audio_le32_c(b + pos + 4u);
      if ((uz)csz > n - pos - 8u) { free(b); RERR("audio/wav-decode: truncated WAV chunk"); }
      if (memcmp(b + pos, "fmt ", 4) == 0 && !has_fmt) {
        if (csz < 16u) { free(b); RERR("audio/wav-decode: invalid fmt chunk"); }
        fmt  = audio_le16_c(b + pos + 8u);
        ch   = audio_le16_c(b + pos + 10u);
        sr   = audio_le32_c(b + pos + 12u);
        bits = audio_le16_c(b + pos + 22u);
        has_fmt = 1;
      } else if (memcmp(b + pos, "data", 4) == 0 && !has_data) {
        data_off = (u32)(pos + 8u);
        data_sz = csz;
        has_data = 1;
      }
      if (has_fmt && has_data) break;
      uz step = 8u + (uz)csz;
      if ((csz & 1u) && step < n - pos) step++;
      pos += step;
    }
    if (!has_fmt || !has_data) { free(b); RERR("audio/wav-decode: missing fmt or data chunk"); }
    if (fmt != 1u || bits != 16u || ch < 1u || ch > 2u || sr == 0u || (data_sz % ((u32)ch * 2u)) != 0u) {
      free(b); RERR("audio/wav-decode: unsupported WAV format (requires 16-bit PCM, 1-2 channels)");
    }
    uz ns = (uz)(data_sz / 2u);
    if ((i64)ns > AUDIO_MAX_SAMPLES) { free(b); RERR("audio/wav-decode: exceeds 2646000 sample limit"); }
    Val *sl = mkl();
    for (uz i = 0; i < ns; i++) {
      u16 u = audio_le16_c(b + data_off + i * 2u);
      i64 sv = (u >= 32768u) ? ((i64)u - 65536LL) : (i64)u;
      lpush(sl, mki(sv));
    }
    free(b);
    Val *m = mkm();
    mputi(m, "sample_rate", (i64)sr);
    mputi(m, "channels", (i64)ch);
    mputi(m, "bits", (i64)bits);
    mput(m, "samples", sl);
    return m;
  }

  /* ---- Explicit Audio Playback Capability (cap: audio) ---- */
  FN("audio/play") {
    CHK_AC(1, 2);
    if (!require_cap("audio")) return V_NIL;
    EXP_T(0, T_LIST);
    int is_async = 0;
    if (argc == 2 && args[1]->type != T_NIL) {
      EXP_T(1, T_MAP);
      int f = 0;
      Val *av = mget(args[1], "async", &f);
      if (f) {
        if (!expect_t("audio/play async", av, T_BOOL)) return V_NIL;
        is_async = av->u.b ? 1 : 0;
      }
    }
    uz n = 0;
    u8 *b = val_list_to_bytes_c("audio/play", args[0], &n);
    if (!b) return V_NIL;
    if (n > 16777216u) { free(b); RERR("audio/play: input exceeds 16 MiB limit"); }
    if (n < 44u || memcmp(b, "RIFF", 4) != 0 || memcmp(b + 8, "WAVE", 4) != 0) {
      free(b); RERR("audio/play: invalid RIFF/WAVE bytes");
    }
    char tdir[PATH_MAX], wpath[PATH_MAX + 16];
    if (mk_priv_tmpdir_c("shimu_aud_", tdir, sizeof(tdir)) != 0) {
      free(b); RERR("audio/play: cannot create temp dir");
    }
    snprintf(wpath, sizeof(wpath), "%s/clip.wav", tdir);
    FILE *f = fopen(wpath, "wb");
    if (!f) { free(b); rm_rf(tdir); RERR("audio/play: cannot write temp wav"); }
    int wok = (fwrite(b, 1, n, f) == n);
    if (fclose(f) != 0) wok = 0;
    free(b);
    if (!wok) { rm_rf(tdir); RERR("audio/play: cannot write temp wav"); }
    char *av_buf[8];
    int av_ok = 1;
    if (STREQ(CAP_AUDIO, "pw-play")) {
      av_buf[0] = "pw-play"; av_buf[1] = "--"; av_buf[2] = wpath; av_buf[3] = NULL;
    } else if (STREQ(CAP_AUDIO, "paplay")) {
      av_buf[0] = "paplay"; av_buf[1] = "--"; av_buf[2] = wpath; av_buf[3] = NULL;
    } else if (STREQ(CAP_AUDIO, "aplay")) {
      av_buf[0] = "aplay"; av_buf[1] = "-q"; av_buf[2] = "--"; av_buf[3] = wpath; av_buf[4] = NULL;
    } else if (STREQ(CAP_AUDIO, "afplay")) {
      av_buf[0] = "afplay"; av_buf[1] = "--"; av_buf[2] = wpath; av_buf[3] = NULL;
    } else if (STREQ(CAP_AUDIO, "ffplay")) {
      av_buf[0] = "ffplay"; av_buf[1] = "-nodisp"; av_buf[2] = "-autoexit";
      av_buf[3] = "-loglevel"; av_buf[4] = "quiet"; av_buf[5] = "--"; av_buf[6] = wpath; av_buf[7] = NULL;
    } else if (STREQ(CAP_AUDIO, "powershell")) {
      av_buf[0] = "powershell"; av_buf[1] = "-NoProfile"; av_buf[2] = "-Command";
      av_buf[3] = "(New-Object Media.SoundPlayer $args[0]).PlaySync()"; av_buf[4] = wpath; av_buf[5] = NULL;
    } else {
      av_ok = 0;
    }
    if (!av_ok) {
      rm_rf(tdir);
      RERR("audio/play: no audio playback backend available");
    }
    if (is_async) {
      pid_t p1 = fork();
      if (p1 < 0) { rm_rf(tdir); RERR("audio/play: fork failed"); }
      if (p1 == 0) {
        async_close_all_fds_in_fork_c();
        pid_t p2 = fork();
        if (p2 == 0) {
          int dn = open("/dev/null", O_RDWR);
          if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); if (dn > 2) close(dn); }
          int crc = 0;
          char *co = run_argv(av_buf, NULL, 0, &crc, NULL);
          free(co);
          rm_rf(tdir);
          _exit(0);
        }
        _exit(0);
      }
      int st = 0;
      while (waitpid(p1, &st, 0) < 0 && errno == EINTR) {}
      return V_TRUE;
    }
    int rc = 1;
    char *out = run_argv(av_buf, NULL, 0, &rc, NULL);
    rm_rf(tdir);
    if (rc != 0) {
      strip_trailing_nl(out);
      Val *e = rerr("audio/play: %s", (out && *out) ? out : "playback failed");
      free(out);
      return e;
    }
    free(out);
    return V_TRUE;
  }

  /* ---- Zero-Library Real-Time Streaming PCM Audio (Linux/macOS/Win32/Headless) ---- */
  FN("audio/backends") {
    CHK_AC(0, 0);
    return audio_backends_val_c();
  }
  FN("audio/open") {
    CHK_AC(0, 1);
    if (!require_cap("audio")) return V_NIL;
    Val *opts = (argc == 1) ? args[0] : NULL;
    if (opts && opts->type != T_MAP && opts->type != T_NIL)
      RERR("audio/open: expected options map or nil");
    return audio_stream_open_c(opts);
  }
  FN("audio/write") {
    CHK_AC(2, 2);
    if (!require_cap("audio")) return V_NIL;
    EXP_T(0, T_MAP);
    EXP_T(1, T_LIST);
    return audio_stream_write_samples_c(args[0], args[1]);
  }
  FN("audio/write-pcm") {
    CHK_AC(2, 2);
    if (!require_cap("audio")) return V_NIL;
    EXP_T(0, T_MAP);
    EXP_T(1, T_LIST);
    return audio_stream_write_pcm_c(args[0], args[1]);
  }
  FN("audio/close") {
    CHK_AC(1, 1);
    if (!require_cap("audio")) return V_NIL;
    EXP_T(0, T_MAP);
    return audio_stream_close_c(args[0]);
  }

  return V_UNHANDLED;
}
