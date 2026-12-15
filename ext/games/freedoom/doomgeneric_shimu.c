/*
 * doomgeneric_shimu.c — Zero-SDK shimu Video, Input & Audio Platform for doomgeneric
 *
 * Bridges upstream C doomgeneric (GPL-2.0) directly onto shimu's native gfx/*
 * and zero-header OS audio (Linux paplay/aplay, macOS CoreAudio via dlopen,
 * Windows winmm.dll via LoadLibraryA) — ZERO SDL, ZERO SDL_mixer, ZERO X11.
 *
 * Features:
 *   - 320x200 256-color CMAP256 framebuffer + 768-byte RGB24 palette (gfx/blit-indexed)
 *   - 16-channel stereo DMX digital SFX mixer (DS* WAD lumps, 3D panning + volume)
 *   - Standard MIDI (Format 0/1) & DMX MUS (via mus2mid) sequencer + 24-voice
 *     polyphonic FM & GM percussion synth mixed at 44100 Hz stereo S16LE
 *   - Automatic IWAD vs PWAD header sniffing (--wad <path> --default-iwad <iwad>)
 */

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#define DG_DUP    _dup
#define DG_DUP2   _dup2
#define DG_FDOPEN _fdopen
#else
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>
#include <time.h>
#include <sys/time.h>
#define DG_DUP    dup
#define DG_DUP2   dup2
#define DG_FDOPEN fdopen
#endif

#if defined(__APPLE__)
#include <dlfcn.h>
#endif

#include "doomgeneric.h"
#include "doomkeys.h"
#include "i_video.h"
#include "i_sound.h"
#include "w_wad.h"
#include "z_zone.h"
#include "memio.h"
#include "mus2mid.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Expected by i_sound.c I_BindSoundVariables when FEATURE_SOUND is defined */
int   use_libsamplerate = 0;
float libsamplerate_scale = 0.65f;

#define AUDIO_RATE     44100
#define MAX_SFX_CH     16
#define MAX_MIDI_VOICE 24
#define KEYQUEUE_SIZE  64

/* ---------------- Time & Framebuffer State ---------------- */
static unsigned short s_key_queue[KEYQUEUE_SIZE];
static unsigned int   s_kq_write = 0;
static unsigned int   s_kq_read  = 0;

static FILE       *g_ctrl          = NULL;
static const char *g_fb_path       = NULL;
static char        g_title[256]    = "Freedoom";
static int         g_fast_mode     = 0;
static int         g_want_audio    = 0;
static uint32_t    g_sim_ms        = 0;
static uint64_t    g_t0_ms         = 0;
static uint64_t    g_audio_last_ms = 0;
static int         g_audio_started = 0;
static uint64_t    g_audio_rem_num = 0; /* exact fractional samples numerator mod 1000 */
static int         g_frame_drawn   = 0;
static uint32_t    g_frame_count   = 0;

static uint64_t now_ms(void) {
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)(tv.tv_usec / 1000L);
#endif
}

/* ---------------- Zero-Header Cross-Platform Audio Output ---------------- */
static int         g_aud_open    = 0;
static const char *g_aud_backend = "headless";
static uint64_t    g_aud_samples = 0;
static uint64_t    g_aud_nonzero = 0;
static int         g_aud_peak    = 0;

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
} DgMacASBD;
typedef struct {
    uint32_t mAudioDataBytesCapacity;
    void    *mAudioData;
    uint32_t mAudioDataByteSize;
    void    *mUserData;
    uint32_t mPacketDescriptionCapacity;
    void    *mPacketDescriptions;
    uint32_t mPacketDescriptionCount;
} DgMacAQBuf;
typedef void (*DgMacAQCB)(void *, void *, void *);
typedef int32_t (*p_aq_new)(const DgMacASBD *, DgMacAQCB, void *, void *, void *, uint32_t, void **);
typedef int32_t (*p_aq_alloc)(void *, uint32_t, void **);
typedef int32_t (*p_aq_enq)(void *, void *, uint32_t, const void *);
typedef int32_t (*p_aq_start)(void *, const void *);
typedef int32_t (*p_aq_stop)(void *, uint8_t);
typedef int32_t (*p_aq_disp)(void *, uint8_t);
static struct {
    void *dl; p_aq_new new_out; p_aq_alloc alloc_buf; p_aq_enq enq;
    p_aq_start start; p_aq_stop stop; p_aq_disp dispose;
    void *aq; void *bufs[4]; int busy[4]; int next; int queued; int started;
} g_mac_aud;
static void dg_mac_cb(void *ud, void *aq, void *buf) {
    (void)ud; (void)aq;
    DgMacAQBuf *b = (DgMacAQBuf *)buf;
    if (b && b->mUserData) __atomic_store_n((int *)b->mUserData, 0, __ATOMIC_RELEASE);
}
#elif defined(_WIN32)
#pragma pack(push, 1)
typedef struct {
    uint16_t wFormatTag; uint16_t nChannels; uint32_t nSamplesPerSec;
    uint32_t nAvgBytesPerSec; uint16_t nBlockAlign; uint16_t wBitsPerSample; uint16_t cbSize;
} DgWinWaveFmt;
#pragma pack(pop)
typedef struct {
    char *lpData; uint32_t dwBufferLength; uint32_t dwBytesRecorded; uintptr_t dwUser;
    uint32_t dwFlags; uint32_t dwLoops; void *lpNext; uintptr_t reserved;
} DgWinWaveHdr;
typedef uint32_t (WINAPI *p_wo_open)(void **, uint32_t, const DgWinWaveFmt *, uintptr_t, uintptr_t, uint32_t);
typedef uint32_t (WINAPI *p_wo_prep)(void *, DgWinWaveHdr *, uint32_t);
typedef uint32_t (WINAPI *p_wo_write)(void *, DgWinWaveHdr *, uint32_t);
typedef uint32_t (WINAPI *p_wo_unprep)(void *, DgWinWaveHdr *, uint32_t);
typedef uint32_t (WINAPI *p_wo_reset)(void *);
typedef uint32_t (WINAPI *p_wo_close)(void *);
typedef uint32_t (WINAPI *p_time_period)(uint32_t);
static struct {
    HMODULE dll; p_wo_open open; p_wo_prep prep; p_wo_write write;
    p_wo_unprep unprep; p_wo_reset reset; p_wo_close close;
    p_time_period tbegin; p_time_period tend; int timer_set;
    void *hwo; DgWinWaveHdr hdrs[4]; uint8_t *bufs[4]; int used[4]; int next;
} g_win_aud;
#else
static int   g_aud_fd = -1;
static pid_t g_aud_pid = -1;
static int   g_aud_stalls = 0;
static int   g_linux_aud_idx = 0;
static const char *const g_linux_aud_bins[] = { "paplay", "aplay", NULL };

static void linux_audio_close_pipe(void) {
    if (g_aud_fd >= 0) { close(g_aud_fd); g_aud_fd = -1; }
    if (g_aud_pid > 0) {
        int st = 0;
        for (int k = 0; k < 5; k++) {
            if (waitpid(g_aud_pid, &st, WNOHANG) != 0) { g_aud_pid = -1; return; }
            usleep(10000);
        }
        kill(g_aud_pid, SIGTERM);
        for (int k = 0; k < 5; k++) {
            if (waitpid(g_aud_pid, &st, WNOHANG) != 0) { g_aud_pid = -1; return; }
            usleep(10000);
        }
        kill(g_aud_pid, SIGKILL);
        waitpid(g_aud_pid, &st, 0);
        g_aud_pid = -1;
    }
}

static int linux_audio_try_from(int start_idx) {
    static char *const paplay_argv[] = {
        "paplay", "--raw", "--rate=44100", "--channels=2", "--format=s16le", "--latency-msec=40", NULL
    };
    static char *const aplay_argv[] = {
        "aplay", "-q", "-B", "50000", "-f", "S16_LE", "-r", "44100", "-c", "2", "-t", "raw", "-", NULL
    };
    char *const *argvs[] = { paplay_argv, aplay_argv, NULL };

    for (int i = start_idx; g_linux_aud_bins[i]; i++) {
        char chk[128];
        snprintf(chk, sizeof(chk), "command -v %s >/dev/null 2>&1", g_linux_aud_bins[i]);
        if (system(chk) != 0) continue;
        int fds[2];
        if (pipe(fds) != 0) continue;
        pid_t pid = fork();
        if (pid < 0) { close(fds[0]); close(fds[1]); continue; }
        if (pid == 0) {
            close(fds[1]);
            dup2(fds[0], 0);
            if (fds[0] > 2) close(fds[0]);
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) {
                dup2(dn, 1);
                dup2(dn, 2);
                if (dn > 2) close(dn);
            }
            execvp(argvs[i][0], argvs[i]);
            _exit(127);
        }
        close(fds[0]);
        int fl = fcntl(fds[1], F_GETFL, 0);
        if (fl >= 0) fcntl(fds[1], F_SETFL, fl | O_NONBLOCK);
        int fdfl = fcntl(fds[1], F_GETFD, 0);
        if (fdfl >= 0) fcntl(fds[1], F_SETFD, fdfl | FD_CLOEXEC);
        g_aud_fd = fds[1];
        g_aud_pid = pid;
        g_aud_stalls = 0;
        g_linux_aud_idx = i;
        g_aud_open = 1;
        g_aud_backend = g_linux_aud_bins[i];
        return 1;
    }
    g_aud_fd = -1;
    g_aud_pid = -1;
    g_aud_open = 0;
    g_aud_backend = "none";
    return 0;
}
#endif

static void os_audio_write(const int16_t *pcm, int nframes);

static void os_audio_open(void) {
    g_aud_backend = "headless";
    g_aud_open = 0;
    if (!g_want_audio || g_fast_mode) return;
#if defined(__APPLE__)
    g_mac_aud.dl = dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox", RTLD_LAZY);
    if (!g_mac_aud.dl) return;
    g_mac_aud.new_out   = (p_aq_new)dlsym(g_mac_aud.dl, "AudioQueueNewOutput");
    g_mac_aud.alloc_buf = (p_aq_alloc)dlsym(g_mac_aud.dl, "AudioQueueAllocateBuffer");
    g_mac_aud.enq       = (p_aq_enq)dlsym(g_mac_aud.dl, "AudioQueueEnqueueBuffer");
    g_mac_aud.start     = (p_aq_start)dlsym(g_mac_aud.dl, "AudioQueueStart");
    g_mac_aud.stop      = (p_aq_stop)dlsym(g_mac_aud.dl, "AudioQueueStop");
    g_mac_aud.dispose   = (p_aq_disp)dlsym(g_mac_aud.dl, "AudioQueueDispose");
    if (!g_mac_aud.new_out || !g_mac_aud.alloc_buf || !g_mac_aud.enq ||
        !g_mac_aud.start || !g_mac_aud.stop || !g_mac_aud.dispose) {
        dlclose(g_mac_aud.dl); g_mac_aud.dl = NULL; return;
    }
    DgMacASBD fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.mSampleRate = (double)AUDIO_RATE;
    fmt.mFormatID = 0x6C70636Du; /* 'lpcm' */
    fmt.mFormatFlags = 12u;
    fmt.mBytesPerPacket = 4u;
    fmt.mFramesPerPacket = 1u;
    fmt.mBytesPerFrame = 4u;
    fmt.mChannelsPerFrame = 2u;
    fmt.mBitsPerChannel = 16u;
    if (g_mac_aud.new_out(&fmt, dg_mac_cb, NULL, NULL, NULL, 0u, &g_mac_aud.aq) != 0 || !g_mac_aud.aq) {
        dlclose(g_mac_aud.dl); g_mac_aud.dl = NULL; return;
    }
    for (int i = 0; i < 4; i++) {
        g_mac_aud.busy[i] = 0;
        if (g_mac_aud.alloc_buf(g_mac_aud.aq, 16384u, &g_mac_aud.bufs[i]) != 0 || !g_mac_aud.bufs[i]) {
            g_mac_aud.dispose(g_mac_aud.aq, 1); g_mac_aud.aq = NULL;
            dlclose(g_mac_aud.dl); g_mac_aud.dl = NULL; return;
        }
        ((DgMacAQBuf *)g_mac_aud.bufs[i])->mUserData = (void *)&g_mac_aud.busy[i];
    }
    g_mac_aud.queued = 0;
    g_mac_aud.started = 0;
    g_aud_open = 1;
    g_aud_backend = "coreaudio";
#elif defined(_WIN32)
    g_win_aud.dll = LoadLibraryA("winmm.dll");
    if (!g_win_aud.dll) return;
    g_win_aud.open   = (p_wo_open)GetProcAddress(g_win_aud.dll, "waveOutOpen");
    g_win_aud.prep   = (p_wo_prep)GetProcAddress(g_win_aud.dll, "waveOutPrepareHeader");
    g_win_aud.write  = (p_wo_write)GetProcAddress(g_win_aud.dll, "waveOutWrite");
    g_win_aud.unprep = (p_wo_unprep)GetProcAddress(g_win_aud.dll, "waveOutUnprepareHeader");
    g_win_aud.reset  = (p_wo_reset)GetProcAddress(g_win_aud.dll, "waveOutReset");
    g_win_aud.close  = (p_wo_close)GetProcAddress(g_win_aud.dll, "waveOutClose");
    g_win_aud.tbegin = (p_time_period)GetProcAddress(g_win_aud.dll, "timeBeginPeriod");
    g_win_aud.tend   = (p_time_period)GetProcAddress(g_win_aud.dll, "timeEndPeriod");
    if (g_win_aud.tbegin) { g_win_aud.tbegin(1); g_win_aud.timer_set = 1; }
    if (!g_win_aud.open || !g_win_aud.prep || !g_win_aud.write ||
        !g_win_aud.unprep || !g_win_aud.reset || !g_win_aud.close) {
        return;
    }
    DgWinWaveFmt wfx;
    memset(&wfx, 0, sizeof(wfx));
    wfx.wFormatTag = 1u; wfx.nChannels = 2u; wfx.nSamplesPerSec = AUDIO_RATE;
    wfx.nBlockAlign = 4u; wfx.nAvgBytesPerSec = AUDIO_RATE * 4u; wfx.wBitsPerSample = 16u;
    if (g_win_aud.open(&g_win_aud.hwo, 0xFFFFFFFFu, &wfx, 0, 0, 0) != 0 || !g_win_aud.hwo) return;
    for (int i = 0; i < 4; i++) {
        g_win_aud.bufs[i] = (uint8_t *)calloc(1u, 16384u);
        if (!g_win_aud.bufs[i]) {
            for (int j = 0; j < i; j++) { free(g_win_aud.bufs[j]); g_win_aud.bufs[j] = NULL; }
            g_win_aud.close(g_win_aud.hwo); g_win_aud.hwo = NULL;
            return;
        }
        g_win_aud.used[i] = 0;
    }
    g_aud_open = 1;
    g_aud_backend = "winmm";
    /* Prefill ~35ms of silence so waveOut doesn't starve on frame 1 */
    { static const int16_t sil[1536 * 2] = {0}; os_audio_write(sil, 1536); }
#else
    signal(SIGPIPE, SIG_IGN);
    if (linux_audio_try_from(0)) {
        /* Prefill ~35ms of silence to cushion initial jitter */
        static const int16_t sil[1536 * 2] = {0};
        os_audio_write(sil, 1536);
    }
#endif
}

static void os_audio_write(const int16_t *pcm, int nframes) {
    if (!g_aud_open || nframes <= 0) return;
    size_t nbytes = (size_t)nframes * 4u;
#if defined(__APPLE__)
    if (!g_mac_aud.aq) return;
    int idx = g_mac_aud.next;
    if (__atomic_load_n(&g_mac_aud.busy[idx], __ATOMIC_ACQUIRE)) return;
    DgMacAQBuf *b = (DgMacAQBuf *)g_mac_aud.bufs[idx];
    if (nbytes > b->mAudioDataBytesCapacity) nbytes = b->mAudioDataBytesCapacity;
    memcpy(b->mAudioData, pcm, nbytes);
    b->mAudioDataByteSize = (uint32_t)nbytes;
    __atomic_store_n(&g_mac_aud.busy[idx], 1, __ATOMIC_RELEASE);
    g_mac_aud.enq(g_mac_aud.aq, b, 0u, NULL);
    g_mac_aud.queued++;
    if (!g_mac_aud.started && g_mac_aud.queued >= 2) {
        g_mac_aud.start(g_mac_aud.aq, NULL);
        g_mac_aud.started = 1;
    }
    g_mac_aud.next = (idx + 1) & 3;
#elif defined(_WIN32)
    if (!g_win_aud.hwo) return;
    int idx = g_win_aud.next;
    DgWinWaveHdr *h = &g_win_aud.hdrs[idx];
    if (g_win_aud.used[idx] && !(h->dwFlags & 1u)) return; /* WHDR_DONE=1 */
    if (g_win_aud.used[idx]) { g_win_aud.unprep(g_win_aud.hwo, h, (uint32_t)sizeof(*h)); g_win_aud.used[idx] = 0; }
    if (nbytes > 16384u) nbytes = 16384u;
    memcpy(g_win_aud.bufs[idx], pcm, nbytes);
    memset(h, 0, sizeof(*h));
    h->lpData = (char *)g_win_aud.bufs[idx];
    h->dwBufferLength = (uint32_t)nbytes;
    g_win_aud.prep(g_win_aud.hwo, h, (uint32_t)sizeof(*h));
    g_win_aud.write(g_win_aud.hwo, h, (uint32_t)sizeof(*h));
    g_win_aud.used[idx] = 1;
    g_win_aud.next = (idx + 1) & 3;
#else
    if (g_aud_fd >= 0) {
        const uint8_t *ptr = (const uint8_t *)pcm;
        size_t rem = nbytes;
        int failed = 0;
        while (rem > 0) {
            ssize_t w = write(g_aud_fd, ptr, rem);
            if (w > 0) {
                ptr += (size_t)w;
                rem -= (size_t)w;
                g_aud_stalls = 0;
            } else if (w < 0 && errno == EINTR) {
                continue;
            } else if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                /* Never block video frame replies on a stalled/slow audio sink */
                g_aud_stalls++;
                if (g_aud_stalls >= 12) failed = 1;
                break;
            } else {
                failed = 1;
                break;
            }
        }
        if (failed) {
            linux_audio_close_pipe();
            g_aud_open = 0;
            /* Fallback to next Linux audio backend (e.g. paplay -> aplay) */
            if (linux_audio_try_from(g_linux_aud_idx + 1) && g_aud_fd >= 0) {
                ssize_t w2 = write(g_aud_fd, pcm, nbytes);
                if (w2 < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                    linux_audio_close_pipe();
                    g_aud_open = 0;
                    g_aud_backend = "none";
                }
            }
        }
    }
#endif
}

static void os_audio_close(void) {
#if defined(__APPLE__)
    if (g_mac_aud.aq) {
        if (g_mac_aud.started && g_mac_aud.stop) g_mac_aud.stop(g_mac_aud.aq, 1);
        if (g_mac_aud.dispose) g_mac_aud.dispose(g_mac_aud.aq, 1);
        g_mac_aud.aq = NULL; g_mac_aud.started = 0; g_mac_aud.queued = 0;
    }
    if (g_mac_aud.dl) { dlclose(g_mac_aud.dl); g_mac_aud.dl = NULL; }
#elif defined(_WIN32)
    if (g_win_aud.hwo) {
        if (g_win_aud.reset) g_win_aud.reset(g_win_aud.hwo);
        for (int i = 0; i < 4; i++) {
            if (g_win_aud.used[i] && g_win_aud.unprep)
                g_win_aud.unprep(g_win_aud.hwo, &g_win_aud.hdrs[i], (uint32_t)sizeof(DgWinWaveHdr));
            free(g_win_aud.bufs[i]); g_win_aud.bufs[i] = NULL; g_win_aud.used[i] = 0;
        }
        if (g_win_aud.close) g_win_aud.close(g_win_aud.hwo);
        g_win_aud.hwo = NULL;
    }
    if (g_win_aud.timer_set && g_win_aud.tend) { g_win_aud.tend(1); g_win_aud.timer_set = 0; }
    if (g_win_aud.dll) { FreeLibrary(g_win_aud.dll); g_win_aud.dll = NULL; }
#else
    linux_audio_close_pipe();
#endif
    g_aud_open = 0;
}

/* ---------------- 16-Channel Stereo DMX SFX Mixer ---------------- */
typedef struct {
    int            active;
    const uint8_t *samples;
    uint32_t       length;
    uint64_t       pos_fp;   /* 16.16 fixed point */
    uint32_t       step_fp;
    float          gain_l;
    float          gain_r;
} SfxChannel;

static SfxChannel g_sfx[MAX_SFX_CH];
static boolean    g_use_sfx_prefix = true;

static void sfx_set_gains(SfxChannel *c, int vol, int sep) {
    if (vol < 0) vol = 0;
    if (vol > 127) vol = 127;
    if (sep < 0) sep = 0;
    if (sep > 255) sep = 255;
    float norm_v = (float)vol / 127.0f;
    float rpan = (float)sep / 255.0f;
    float lpan = 1.0f - rpan;
    c->gain_l = norm_v * sqrtf(lpan * 1.6f);
    c->gain_r = norm_v * sqrtf(rpan * 1.6f);
}

static boolean dg_sfx_init(boolean use_sfx_prefix) {
    g_use_sfx_prefix = use_sfx_prefix;
    memset(g_sfx, 0, sizeof(g_sfx));
    return true;
}

static void dg_sfx_shutdown(void) {
    memset(g_sfx, 0, sizeof(g_sfx));
}

static int dg_sfx_lumpnum(sfxinfo_t *sfxinfo) {
    char namebuf[16];
    if (sfxinfo->link != NULL) sfxinfo = sfxinfo->link;
    if (g_use_sfx_prefix)
        snprintf(namebuf, sizeof(namebuf), "ds%s", sfxinfo->name);
    else
        snprintf(namebuf, sizeof(namebuf), "%s", sfxinfo->name);
    return W_CheckNumForName(namebuf);
}

static void dg_sfx_update(void) {}

static void dg_sfx_update_params(int channel, int vol, int sep) {
    if (channel < 0 || channel >= MAX_SFX_CH) return;
    if (!g_sfx[channel].active) return;
    sfx_set_gains(&g_sfx[channel], vol, sep);
}

static int dg_sfx_start(sfxinfo_t *sfxinfo, int channel, int vol, int sep) {
    if (channel < 0 || channel >= MAX_SFX_CH || !sfxinfo) return -1;
    int lump = sfxinfo->lumpnum;
    if (lump < 0) lump = dg_sfx_lumpnum(sfxinfo);
    if (lump < 0) return -1;
    int lump_len = W_LumpLength(lump);
    if (lump_len <= 8) return -1;
    const uint8_t *data = (const uint8_t *)W_CacheLumpNum(lump, PU_STATIC);
    if (!data) return -1;
    uint16_t fmt  = (uint16_t)(data[0] | (data[1] << 8));
    uint16_t rate = (uint16_t)(data[2] | (data[3] << 8));
    uint32_t cnt  = (uint32_t)data[4] | ((uint32_t)data[5] << 8) |
                    ((uint32_t)data[6] << 16) | ((uint32_t)data[7] << 24);
    if (fmt != 3 || rate < 1000 || rate > 96000) return -1;
    uint32_t avail = (uint32_t)(lump_len - 8);
    if (cnt > avail) cnt = avail;
    const uint8_t *pcm = data + 8;
    if (cnt > 32) { pcm += 16; cnt -= 32; }
    if (cnt == 0) return -1;
    SfxChannel *c = &g_sfx[channel];
    c->samples = pcm;
    c->length  = cnt;
    c->pos_fp  = 0;
    c->step_fp = (uint32_t)(((uint64_t)rate << 16) / (uint64_t)AUDIO_RATE);
    if (c->step_fp == 0) c->step_fp = 1;
    sfx_set_gains(c, vol, sep);
    c->active = 1;
    return channel;
}

static void dg_sfx_stop(int channel) {
    if (channel < 0 || channel >= MAX_SFX_CH) return;
    g_sfx[channel].active = 0;
}

static boolean dg_sfx_is_playing(int channel) {
    if (channel < 0 || channel >= MAX_SFX_CH) return false;
    return g_sfx[channel].active ? true : false;
}

static void dg_sfx_cache(sfxinfo_t *sounds, int num_sounds) {
    (void)sounds; (void)num_sounds;
}

static snddevice_t dg_sfx_devices[] = {
    SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER,
    SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32, SNDDEVICE_ADLIB, SNDDEVICE_PCSPEAKER
};

sound_module_t DG_sound_module = {
    dg_sfx_devices,
    (int)(sizeof(dg_sfx_devices) / sizeof(dg_sfx_devices[0])),
    dg_sfx_init,
    dg_sfx_shutdown,
    dg_sfx_lumpnum,
    dg_sfx_update,
    dg_sfx_update_params,
    dg_sfx_start,
    dg_sfx_stop,
    dg_sfx_is_playing,
    dg_sfx_cache
};

/* ---------------- Standard MIDI + MUS Sequencer & FM/Drum Synth ---------------- */
typedef struct {
    uint32_t tick;
    uint32_t seq;    /* monotonic original order for stable qsort */
    uint8_t  type;   /* 0=noteoff, 1=noteon, 2=prog, 3=cc, 4=pitch, 5=tempo */
    uint8_t  ch;
    uint8_t  d1;
    uint8_t  d2;
    uint32_t tempo;  /* microseconds per quarter note */
} MidiEv;

typedef struct {
    MidiEv  *events;
    int      count;
    int      cap;
    uint16_t division;
    uint32_t end_tick; /* End-of-Track tick so trailing rests loop cleanly */
} MidiSong;

typedef struct {
    int     active;
    int     is_drum;
    int     attacking;
    int     ch;
    int     note;
    int     prog;
    float   vel;
    float   freq;
    float   phase;
    float   mphase;
    float   env;
    int     released;
    float   attack_r;
    float   decay_r;
    float   sustain_lvl;
    float   release_r;
    float   mod_ratio;
    float   mod_idx;
} SynthVoice;

static MidiSong  *g_cur_song    = NULL;
static int        g_mus_playing = 0;
static int        g_mus_paused  = 0;
static int        g_mus_looping = 0;
static int        g_mus_vol     = 90; /* 0..127 */
static int        g_mus_ev_idx  = 0;
static double     g_mus_tick    = 0.0;
static double     g_mus_tpsec   = 240.0;
static uint8_t    g_ch_prog[16];
static uint8_t    g_ch_vol[16];
static uint8_t    g_ch_pan[16];
static float      g_ch_bend[16];
static SynthVoice g_voices[MAX_MIDI_VOICE];
static uint32_t   g_noise_rng   = 0x12345678u;

static float fast_noise(void) {
    uint32_t x = g_noise_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g_noise_rng = x;
    return ((float)(int32_t)x) * (1.0f / 2147483648.0f);
}

static void midi_reset_controllers(void) {
    for (int c = 0; c < 16; c++) {
        g_ch_prog[c] = 0;
        g_ch_vol[c]  = 100;
        g_ch_pan[c]  = 64;
        g_ch_bend[c] = 1.0f;
    }
}

static void midi_reset_channels(void) {
    memset(g_voices, 0, sizeof(g_voices));
    midi_reset_controllers();
}

static void midi_release_all_voices(void) {
    for (int i = 0; i < MAX_MIDI_VOICE; i++) {
        if (g_voices[i].active) g_voices[i].released = 1;
    }
}

static uint32_t rd_be16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }
static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint32_t rd_vlq(const uint8_t *buf, size_t len, size_t *pos) {
    uint32_t val = 0;
    for (int i = 0; i < 4 && *pos < len; i++) {
        uint8_t b = buf[(*pos)++];
        val = (val << 7) | (b & 0x7Fu);
        if (!(b & 0x80u)) break;
    }
    return val;
}

static void song_push(MidiSong *s, MidiEv ev) {
    if (s->count >= s->cap) {
        int ncap = s->cap ? s->cap * 2 : 1024;
        MidiEv *ne = (MidiEv *)realloc(s->events, (size_t)ncap * sizeof(MidiEv));
        if (!ne) return;
        s->events = ne; s->cap = ncap;
    }
    s->events[s->count++] = ev;
}

static int cmp_midiev(const void *a, const void *b) {
    const MidiEv *ea = (const MidiEv *)a;
    const MidiEv *eb = (const MidiEv *)b;
    if (ea->tick < eb->tick) return -1;
    if (ea->tick > eb->tick) return  1;
    /* Preserve exact track/stream order at equal ticks so CC 120/123 after Note On is never reordered */
    if (ea->seq < eb->seq) return -1;
    if (ea->seq > eb->seq) return  1;
    return 0;
}

static MidiSong *parse_midi_bytes(const uint8_t *buf, size_t len) {
    if (len < 14 || memcmp(buf, "MThd", 4) != 0) return NULL;
    uint32_t hdr_len = rd_be32(buf + 4);
    if (hdr_len > len - 8) return NULL;
    uint16_t ntracks = (uint16_t)rd_be16(buf + 10);
    uint16_t div     = (uint16_t)rd_be16(buf + 12);
    if (div == 0 || (div & 0x8000u)) div = 120;
    MidiSong *song = (MidiSong *)calloc(1, sizeof(MidiSong));
    if (!song) return NULL;
    song->division = div;

    uint32_t seq = 0;
    size_t pos = 8u + (size_t)hdr_len;
    for (int t = 0; t < ntracks && pos + 8 <= len; t++) {
        if (memcmp(buf + pos, "MTrk", 4) != 0) break;
        uint32_t tlen = rd_be32(buf + pos + 4);
        pos += 8;
        size_t tend = (tlen > len - pos) ? len : (pos + (size_t)tlen);
        uint32_t tick = 0;
        uint8_t running = 0;
        while (pos < tend) {
            tick += rd_vlq(buf, tend, &pos);
            if (tick > song->end_tick) song->end_tick = tick;
            if (pos >= tend) break;
            uint8_t st = buf[pos];
            if (st & 0x80u) {
                pos++;
                if (st < 0xF0u) running = st;
            } else {
                st = running;
                if (st < 0x80u) break; /* invalid running status */
            }
            if (st == 0xFFu) {
                if (pos >= tend) break;
                uint8_t mtype = buf[pos++];
                uint32_t mlen = rd_vlq(buf, tend, &pos);
                if (mtype == 0x51u && mlen == 3 && pos + 3 <= tend) {
                    uint32_t us = ((uint32_t)buf[pos] << 16) | ((uint32_t)buf[pos+1] << 8) | buf[pos+2];
                    if (us > 0) {
                        MidiEv ev = { tick, seq++, 5, 0, 0, 0, us };
                        song_push(song, ev);
                    }
                }
                if (mlen > tend - pos) pos = tend;
                else pos += mlen;
            } else if (st == 0xF0u || st == 0xF7u) {
                uint32_t slen = rd_vlq(buf, tend, &pos);
                if (slen > tend - pos) pos = tend;
                else pos += slen;
            } else if (st >= 0xF1u) {
                /* System common / realtime messages */
                if (st == 0xF2u) { if (pos + 2 <= tend) pos += 2; else pos = tend; }
                else if (st == 0xF1u || st == 0xF3u) { if (pos + 1 <= tend) pos += 1; else pos = tend; }
            } else {
                uint8_t cmd = st & 0xF0u;
                uint8_t ch  = st & 0x0Fu;
                if (cmd == 0xC0u || cmd == 0xD0u) {
                    if (pos >= tend) break;
                    uint8_t d1 = buf[pos++];
                    if (cmd == 0xC0u) {
                        MidiEv ev = { tick, seq++, 2, ch, d1, 0, 0 };
                        song_push(song, ev);
                    }
                } else {
                    if (pos + 2 > tend) break;
                    uint8_t d1 = buf[pos++];
                    uint8_t d2 = buf[pos++];
                    if (cmd == 0x80u || (cmd == 0x90u && d2 == 0)) {
                        MidiEv ev = { tick, seq++, 0, ch, d1, 0, 0 };
                        song_push(song, ev);
                    } else if (cmd == 0x90u) {
                        MidiEv ev = { tick, seq++, 1, ch, d1, d2, 0 };
                        song_push(song, ev);
                    } else if (cmd == 0xB0u) {
                        MidiEv ev = { tick, seq++, 3, ch, d1, d2, 0 };
                        song_push(song, ev);
                    } else if (cmd == 0xE0u) {
                        MidiEv ev = { tick, seq++, 4, ch, d1, d2, 0 };
                        song_push(song, ev);
                    }
                }
            }
        }
        pos = tend;
    }
    if (song->count > 1) qsort(song->events, (size_t)song->count, sizeof(MidiEv), cmp_midiev);
    return song;
}

static void synth_note_on(int ch, int note, int vel) {
    int slot = -1;
    float lowest_env = 1e9f;
    for (int i = 0; i < MAX_MIDI_VOICE; i++) {
        if (!g_voices[i].active) { slot = i; break; }
        if (g_voices[i].env < lowest_env) { lowest_env = g_voices[i].env; slot = i; }
    }
    if (slot < 0) return;
    SynthVoice *v = &g_voices[slot];
    memset(v, 0, sizeof(*v));
    v->active    = 1;
    v->attacking = 1;
    v->ch        = ch;
    v->note      = note;
    v->prog      = g_ch_prog[ch & 15];
    v->vel       = (float)vel / 127.0f;
    v->is_drum   = (ch == 9);
    if (v->is_drum) {
        v->env = 1.0f;
        v->attacking = 0;
        if (note == 35 || note == 36) {
            v->freq = 140.0f; v->decay_r = 12.0f;
        } else if (note == 38 || note == 40) {
            v->freq = 195.0f; v->decay_r = 14.0f;
        } else if (note == 42 || note == 44) {
            v->freq = 6000.0f; v->decay_r = 35.0f;
        } else if (note == 46 || note == 49 || note == 51 || note == 52 || note == 55 || note == 57) {
            v->freq = 5000.0f; v->decay_r = 5.0f;
        } else {
            v->freq = 90.0f + (float)(note % 16) * 14.0f; v->decay_r = 11.0f;
        }
    } else {
        v->freq = 440.0f * powf(2.0f, ((float)note - 69.0f) / 12.0f);
        int fam = v->prog / 8;
        v->attack_r = 140.0f;
        v->release_r = 9.0f;
        if (fam == 3) {
            v->mod_ratio = 2.0f; v->mod_idx = 3.2f; v->decay_r = 2.2f; v->sustain_lvl = 0.55f; v->release_r = 12.0f;
        } else if (fam == 4) {
            v->mod_ratio = 1.0f; v->mod_idx = 2.4f; v->decay_r = 3.5f; v->sustain_lvl = 0.45f; v->release_r = 14.0f;
        } else if (fam == 7 || fam == 10) {
            v->mod_ratio = 1.0f; v->mod_idx = 2.6f; v->decay_r = 2.5f; v->sustain_lvl = 0.65f; v->attack_r = 60.0f;
        } else if (fam == 5 || fam == 6 || fam == 11) {
            v->mod_ratio = 2.0f; v->mod_idx = 0.9f; v->decay_r = 1.2f; v->sustain_lvl = 0.75f; v->attack_r = 18.0f; v->release_r = 4.0f;
        } else if (fam == 2) {
            v->mod_ratio = 3.0f; v->mod_idx = 1.4f; v->decay_r = 1.0f; v->sustain_lvl = 0.85f; v->release_r = 15.0f;
        } else {
            v->mod_ratio = 2.0f; v->mod_idx = 1.6f; v->decay_r = 4.0f; v->sustain_lvl = 0.25f;
        }
    }
}

static void synth_note_off(int ch, int note) {
    for (int i = 0; i < MAX_MIDI_VOICE; i++) {
        if (g_voices[i].active && !g_voices[i].is_drum &&
            g_voices[i].ch == ch && g_voices[i].note == note) {
            g_voices[i].released = 1;
        }
    }
}

static void midi_advance(double dt_sec) {
    if (!g_mus_playing || g_mus_paused || !g_cur_song || g_cur_song->count == 0) return;
    g_mus_tick += dt_sec * g_mus_tpsec;
    while (g_mus_ev_idx < g_cur_song->count &&
           (double)g_cur_song->events[g_mus_ev_idx].tick <= g_mus_tick) {
        MidiEv ev = g_cur_song->events[g_mus_ev_idx++];
        switch (ev.type) {
            case 0: synth_note_off(ev.ch, ev.d1); break;
            case 1: synth_note_on(ev.ch, ev.d1, ev.d2); break;
            case 2: g_ch_prog[ev.ch & 15] = ev.d1; break;
            case 3:
                if (ev.d1 == 7) g_ch_vol[ev.ch & 15] = ev.d2;
                else if (ev.d1 == 10) g_ch_pan[ev.ch & 15] = ev.d2;
                else if (ev.d1 == 120) {
                    for (int i = 0; i < MAX_MIDI_VOICE; i++)
                        if (g_voices[i].ch == ev.ch) g_voices[i].active = 0;
                } else if (ev.d1 == 123) {
                    for (int i = 0; i < MAX_MIDI_VOICE; i++)
                        if (g_voices[i].active && g_voices[i].ch == ev.ch) g_voices[i].released = 1;
                } else if (ev.d1 == 121) {
                    g_ch_vol[ev.ch & 15] = 100;
                    g_ch_pan[ev.ch & 15] = 64;
                    g_ch_bend[ev.ch & 15] = 1.0f;
                }
                break;
            case 4: {
                int bend14 = ((int)ev.d2 << 7) | ev.d1;
                float semis = ((float)(bend14 - 8192) / 8192.0f) * 2.0f;
                g_ch_bend[ev.ch & 15] = powf(2.0f, semis / 12.0f);
                break;
            }
            case 5:
                if (ev.tempo > 0)
                    g_mus_tpsec = (double)g_cur_song->division * (1000000.0 / (double)ev.tempo);
                break;
        }
    }
    if (g_mus_ev_idx >= g_cur_song->count && g_mus_tick >= (double)g_cur_song->end_tick) {
        if (g_mus_looping) {
            double overshoot = g_mus_tick - (double)g_cur_song->end_tick;
            if (overshoot < 0.0 || overshoot > (double)g_cur_song->division * 4.0) overshoot = 0.0;
            g_mus_ev_idx = 0;
            g_mus_tick = overshoot;
            g_mus_tpsec = (double)g_cur_song->division * 2.0;
            midi_release_all_voices();
            midi_reset_controllers();
        } else {
            g_mus_playing = 0;
            midi_release_all_voices();
        }
    }
}

static boolean dg_mus_init(void) { midi_reset_channels(); return true; }
static void dg_mus_shutdown(void) { g_mus_playing = 0; g_cur_song = NULL; midi_reset_channels(); }
static void dg_mus_set_vol(int vol) {
    if (vol < 0) vol = 0;
    if (vol > 127) vol = 127;
    g_mus_vol = vol;
}
static void dg_mus_pause(void)  { g_mus_paused = 1; }
static void dg_mus_resume(void) { g_mus_paused = 0; }

static void *dg_mus_register(void *data, int len) {
    if (!data || len < 8) return NULL;
    const uint8_t *b = (const uint8_t *)data;
    if (memcmp(b, "MThd", 4) == 0) {
        return (void *)parse_midi_bytes(b, (size_t)len);
    }
    if (memcmp(b, "MUS\x1a", 4) == 0) {
        MEMFILE *in  = mem_fopen_read(data, (size_t)len);
        MEMFILE *out = mem_fopen_write();
        MidiSong *song = NULL;
        if (in && out && !mus2mid(in, out)) {
            void *mbuf = NULL; size_t mlen = 0;
            mem_get_buf(out, &mbuf, &mlen);
            if (mbuf && mlen > 14) song = parse_midi_bytes((const uint8_t *)mbuf, mlen);
        }
        if (in) mem_fclose(in);
        if (out) mem_fclose(out);
        return (void *)song;
    }
    return NULL;
}

static void dg_mus_unregister(void *handle) {
    MidiSong *s = (MidiSong *)handle;
    if (!s) return;
    if (g_cur_song == s) { g_cur_song = NULL; g_mus_playing = 0; midi_release_all_voices(); }
    free(s->events);
    free(s);
}

static void dg_mus_play(void *handle, boolean looping) {
    MidiSong *s = (MidiSong *)handle;
    g_cur_song = s;
    g_mus_looping = looping ? 1 : 0;
    g_mus_ev_idx = 0;
    g_mus_tick = 0.0;
    g_mus_tpsec = s ? ((double)s->division * 2.0) : 240.0;
    g_mus_paused = 0;
    midi_reset_channels();
    g_mus_playing = (s != NULL && s->count > 0) ? 1 : 0;
}

static void dg_mus_stop(void) { g_mus_playing = 0; midi_release_all_voices(); }
static boolean dg_mus_is_playing(void) { return g_mus_playing ? true : false; }
static void dg_mus_poll(void) {}

static snddevice_t dg_mus_devices[] = {
    SNDDEVICE_SB, SNDDEVICE_ADLIB, SNDDEVICE_GENMIDI, SNDDEVICE_GUS,
    SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32, SNDDEVICE_WAVEBLASTER
};

music_module_t DG_music_module = {
    dg_mus_devices,
    (int)(sizeof(dg_mus_devices) / sizeof(dg_mus_devices[0])),
    dg_mus_init,
    dg_mus_shutdown,
    dg_mus_set_vol,
    dg_mus_pause,
    dg_mus_resume,
    dg_mus_register,
    dg_mus_unregister,
    dg_mus_play,
    dg_mus_stop,
    dg_mus_is_playing,
    dg_mus_poll
};

static inline float soft_limit(float x) {
    if (x > 0.75f)  return  0.75f + 0.25f * tanhf((x - 0.75f) * 4.0f);
    if (x < -0.75f) return -0.75f - 0.25f * tanhf((-x - 0.75f) * 4.0f);
    return x;
}

/* ---------------- Master Stereo Audio Render Step ---------------- */
static void audio_mix_and_emit(int nframes) {
    static int16_t buf[4096 * 2];
    if (nframes <= 0) return;

    const float inv_sr = 1.0f / (float)AUDIO_RATE;
    const float two_pi = (float)(2.0 * M_PI);
    const float mus_master = ((float)g_mus_vol / 127.0f) * 0.22f;

    while (nframes > 0) {
        int chunk = nframes > 4096 ? 4096 : nframes;
        int pos = 0;
        while (pos < chunk) {
            int blk = chunk - pos;
            if (blk > 64) blk = 64;
            midi_advance((double)blk * (double)inv_sr);

            for (int i = 0; i < blk; i++) {
                float l = 0.0f, r = 0.0f;

                /* 1. Mix 16-channel DMX digital SFX */
                for (int c = 0; c < MAX_SFX_CH; c++) {
                    SfxChannel *sc = &g_sfx[c];
                    if (!sc->active) continue;
                    uint32_t idx = (uint32_t)(sc->pos_fp >> 16);
                    if (idx >= sc->length) { sc->active = 0; continue; }
                    float s0 = ((float)sc->samples[idx] - 128.0f) * (1.0f / 128.0f);
                    float s1 = (idx + 1 < sc->length)
                               ? (((float)sc->samples[idx + 1] - 128.0f) * (1.0f / 128.0f)) : s0;
                    float frac = (float)(sc->pos_fp & 0xFFFFu) * (1.0f / 65536.0f);
                    float smp = (s0 + (s1 - s0) * frac) * 0.65f;
                    l += smp * sc->gain_l;
                    r += smp * sc->gain_r;
                    sc->pos_fp += sc->step_fp;
                }

                /* 2. Always advance 24-voice FM + GM Drum envelopes (even when muted, to prevent burst!) */
                if (!g_mus_paused) {
                    for (int vi = 0; vi < MAX_MIDI_VOICE; vi++) {
                        SynthVoice *v = &g_voices[vi];
                        if (!v->active) continue;
                        float smp = 0.0f;
                        if (v->is_drum) {
                            v->env -= v->env * v->decay_r * inv_sr;
                            if (v->env < 0.002f) { v->active = 0; continue; }
                            if (mus_master > 0.001f) {
                                if (v->note == 35 || v->note == 36) {
                                    float f = 42.0f + (v->freq - 42.0f) * v->env;
                                    v->phase += two_pi * f * inv_sr;
                                    smp = sinf(v->phase) * v->env * 1.4f;
                                } else if (v->note == 38 || v->note == 40) {
                                    v->phase += two_pi * v->freq * inv_sr;
                                    smp = (sinf(v->phase) * 0.45f + fast_noise() * 0.75f) * v->env;
                                } else if (v->note == 42 || v->note == 44 || v->note == 46 ||
                                           v->note == 49 || v->note == 51 || v->note == 52 ||
                                           v->note == 55 || v->note == 57) {
                                    smp = fast_noise() * v->env * 0.55f;
                                } else {
                                    v->phase += two_pi * (v->freq * (0.5f + 0.5f * v->env)) * inv_sr;
                                    smp = sinf(v->phase) * v->env;
                                }
                                smp *= v->vel * ((float)g_ch_vol[9] / 127.0f) * mus_master * 1.15f;
                            }
                        } else {
                            if (v->released) {
                                v->env -= v->env * v->release_r * inv_sr;
                                if (v->env < 0.002f) { v->active = 0; continue; }
                            } else if (v->attacking) {
                                v->env += v->attack_r * inv_sr;
                                if (v->env >= 1.0f) { v->env = 1.0f; v->attacking = 0; }
                            } else {
                                v->env += (v->sustain_lvl - v->env) * v->decay_r * inv_sr;
                            }
                            if (mus_master > 0.001f) {
                                float f = v->freq * g_ch_bend[v->ch & 15];
                                v->phase  += two_pi * f * inv_sr;
                                v->mphase += two_pi * f * v->mod_ratio * inv_sr;
                                if (v->phase > two_pi)  v->phase  -= two_pi;
                                if (v->mphase > two_pi) v->mphase -= two_pi;
                                float mod = sinf(v->mphase) * v->mod_idx * (0.35f + 0.65f * v->env);
                                smp = sinf(v->phase + mod) * v->env * v->vel *
                                      ((float)g_ch_vol[v->ch & 15] / 127.0f) * mus_master;
                            }
                        }
                        if (mus_master > 0.001f) {
                            float pan = (float)g_ch_pan[v->ch & 15] / 127.0f;
                            l += smp * (1.0f - pan * 0.5f);
                            r += smp * (0.5f + pan * 0.5f);
                        }
                    }
                }

                /* Smooth C1 monotonic soft limiter -> S16LE */
                l = soft_limit(l);
                r = soft_limit(r);
                int32_t il = (int32_t)(l * 28000.0f);
                int32_t ir = (int32_t)(r * 28000.0f);
                if (il >  32767) il =  32767;
                if (il < -32768) il = -32768;
                if (ir >  32767) ir =  32767;
                if (ir < -32768) ir = -32768;
                int al = il < 0 ? -il : il;
                int ar = ir < 0 ? -ir : ir;
                if (al > g_aud_peak) g_aud_peak = al;
                if (ar > g_aud_peak) g_aud_peak = ar;
                if (al > 16 || ar > 16) g_aud_nonzero++;
                buf[(pos + i) * 2 + 0] = (int16_t)il;
                buf[(pos + i) * 2 + 1] = (int16_t)ir;
            }
            pos += blk;
        }
        g_aud_samples += (uint64_t)chunk;
        os_audio_write(buf, chunk);
        nframes -= chunk;
    }
}

/* ---------------- doomgeneric Platform Callbacks ---------------- */
static void push_key(int pressed, unsigned char key) {
    unsigned int next = (s_kq_write + 1u) % KEYQUEUE_SIZE;
    if (next == s_kq_read) return; /* guard against wrap-around dropping all queued events */
    s_key_queue[s_kq_write] = (unsigned short)(((pressed ? 1 : 0) << 8) | key);
    s_kq_write = next;
}

static int write_frame_file(void) {
    static uint8_t out[320 * 200 + 768];
    if (!g_fb_path || !DG_ScreenBuffer) return 1;
    memcpy(out, DG_ScreenBuffer, 320 * 200);
    for (int i = 0; i < 256; i++) {
        out[64000 + i * 3 + 0] = (uint8_t)colors[i].r;
        out[64000 + i * 3 + 1] = (uint8_t)colors[i].g;
        out[64000 + i * 3 + 2] = (uint8_t)colors[i].b;
    }
    FILE *f = fopen(g_fb_path, "wb");
    if (!f) {
        fprintf(stderr, "doomgeneric_shimu: failed to write framebuffer %s\n", g_fb_path);
        return 0;
    }
    size_t nw = fwrite(out, 1, sizeof(out), f);
    int rc = fclose(f);
    return (nw == sizeof(out) && rc == 0) ? 1 : 0;
}

void DG_Init(void) {
    g_t0_ms = now_ms();
    g_audio_last_ms = g_t0_ms;
    g_audio_started = 0;
    g_audio_rem_num = 0;
    os_audio_open();
    atexit(os_audio_close);
}

void DG_DrawFrame(void) {
    if (write_frame_file()) {
        g_frame_drawn = 1;
        g_frame_count++;
    }
}

void DG_SleepMs(uint32_t ms) {
    if (g_fast_mode) { g_sim_ms += ms; return; }
    if (ms > 12) ms = 12;
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

uint32_t DG_GetTicksMs(void) {
    if (g_fast_mode) return g_sim_ms;
    return (uint32_t)(now_ms() - g_t0_ms);
}

int DG_GetKey(int *pressed, unsigned char *doomKey) {
    if (s_kq_read == s_kq_write) return 0;
    unsigned short kd = s_key_queue[s_kq_read];
    s_kq_read = (s_kq_read + 1u) % KEYQUEUE_SIZE;
    *pressed = (kd >> 8) & 1;
    *doomKey = (unsigned char)(kd & 0xFF);
    return 1;
}

void DG_SetWindowTitle(const char *title) {
    if (!title) return;
    size_t n = strlen(title);
    if (n >= sizeof(g_title)) n = sizeof(g_title) - 1;
    for (size_t i = 0; i < n; i++) {
        char c = title[i];
        g_title[i] = (c == '\r' || c == '\n') ? ' ' : c;
    }
    g_title[n] = '\0';
}

/* Inspect WAD magic + lump directory:
 *   0 = not a PWAD (IWAD or invalid)
 *   1 = PWAD targeting Doom I / Freedoom Phase 1 (ExMy or default)
 *   2 = PWAD targeting Doom II / Freedoom Phase 2 (MAPxx lumps present) */
static int inspect_pwad_kind(const char *path) {
    if (!path || !*path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char hdr[12];
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "PWAD", 4) != 0) {
        fclose(f);
        return 0;
    }
    uint32_t nlumps = (uint32_t)hdr[4] | ((uint32_t)hdr[5] << 8)
                    | ((uint32_t)hdr[6] << 16) | ((uint32_t)hdr[7] << 24);
    uint32_t dirofs = (uint32_t)hdr[8] | ((uint32_t)hdr[9] << 8)
                    | ((uint32_t)hdr[10] << 16) | ((uint32_t)hdr[11] << 24);
    int has_mapxx = 0, has_exmy = 0;
    if (nlumps > 0 && nlumps <= 65536u && fseek(f, (long)dirofs, SEEK_SET) == 0) {
        unsigned char ent[16];
        for (uint32_t i = 0; i < nlumps; i++) {
            if (fread(ent, 1, 16, f) != 16) break;
            const char *nm = (const char *)(ent + 8);
            if ((nm[0] == 'M' || nm[0] == 'm') && (nm[1] == 'A' || nm[1] == 'a') &&
                (nm[2] == 'P' || nm[2] == 'p') &&
                nm[3] >= '0' && nm[3] <= '9' && nm[4] >= '0' && nm[4] <= '9' &&
                nm[5] == '\0') {
                has_mapxx = 1;
            } else if ((nm[0] == 'E' || nm[0] == 'e') && nm[1] >= '1' && nm[1] <= '9' &&
                       (nm[2] == 'M' || nm[2] == 'm') && nm[3] >= '1' && nm[3] <= '9' &&
                       nm[4] == '\0') {
                has_exmy = 1;
            }
        }
    }
    fclose(f);
    if (has_mapxx && !has_exmy) return 2;
    return 1;
}

static int str_eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return 0;
    }
    return (*a == '\0' && *b == '\0');
}

int main(int argc, char **argv) {
    int ctrl_fd = DG_DUP(1);
#ifndef _WIN32
    if (ctrl_fd >= 0) fcntl(ctrl_fd, F_SETFD, FD_CLOEXEC);
#endif
    DG_DUP2(2, 1);
    g_ctrl = (ctrl_fd >= 0) ? DG_FDOPEN(ctrl_fd, "w") : stderr;

    char **doom_argv = (char **)calloc((size_t)argc + 10, sizeof(char *));
    if (!doom_argv) return 1;
    int doom_argc = 0;
    doom_argv[doom_argc++] = argv[0];

    const char *user_wad = NULL;
    const char *def_iwad = NULL;
    const char *def_iwad1 = NULL;
    const char *def_iwad2 = NULL;
    int has_explicit_iwad = 0;
    int first_file_idx = -1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--fb") == 0 && i + 1 < argc) {
            g_fb_path = argv[++i];
        } else if (strcmp(argv[i], "--fast") == 0) {
            g_fast_mode = 1;
        } else if (strcmp(argv[i], "--audio") == 0) {
            g_want_audio = 1;
        } else if (strcmp(argv[i], "--wad") == 0 && i + 1 < argc) {
            user_wad = argv[++i];
        } else if (strcmp(argv[i], "--default-iwad") == 0 && i + 1 < argc) {
            def_iwad = argv[++i];
        } else if (strcmp(argv[i], "--default-iwad1") == 0 && i + 1 < argc) {
            def_iwad1 = argv[++i];
        } else if (strcmp(argv[i], "--default-iwad2") == 0 && i + 1 < argc) {
            def_iwad2 = argv[++i];
        } else {
            if (str_eq_ci(argv[i], "-iwad")) has_explicit_iwad = 1;
            if (str_eq_ci(argv[i], "-file") && first_file_idx < 0) first_file_idx = doom_argc;
            doom_argv[doom_argc++] = argv[i];
        }
    }
    if (!def_iwad1) def_iwad1 = def_iwad;
    if (!def_iwad)  def_iwad = def_iwad1 ? def_iwad1 : def_iwad2;

    if (!has_explicit_iwad) {
        int file_pwad_kind = 0;
        if (first_file_idx >= 0) {
            for (int fi = first_file_idx + 1; fi < doom_argc && doom_argv[fi][0] != '-'; fi++) {
                int fk = inspect_pwad_kind(doom_argv[fi]);
                if (fk == 2) { file_pwad_kind = 2; break; }
                if (fk > file_pwad_kind) file_pwad_kind = fk;
            }
        }
        int pwad_kind = user_wad ? inspect_pwad_kind(user_wad) : 0;
        if (pwad_kind > 0 && (def_iwad1 || def_iwad2)) {
            int eff_kind = (pwad_kind == 2 || file_pwad_kind == 2) ? 2 : pwad_kind;
            const char *chosen_iwad = (eff_kind == 2 && def_iwad2) ? def_iwad2 : (def_iwad1 ? def_iwad1 : def_iwad2);
            doom_argv[doom_argc++] = (char *)"-iwad";
            doom_argv[doom_argc++] = (char *)chosen_iwad;
            if (first_file_idx >= 0) {
                /* Merge positional PWAD into the existing -file list (upstream only reads the first -file) */
                int ins = first_file_idx + 1;
                memmove(&doom_argv[ins + 1], &doom_argv[ins], (size_t)(doom_argc - ins) * sizeof(char *));
                doom_argv[ins] = (char *)user_wad;
                doom_argc++;
            } else {
                doom_argv[doom_argc++] = (char *)"-file";
                doom_argv[doom_argc++] = (char *)user_wad;
            }
        } else if (user_wad && *user_wad) {
            doom_argv[doom_argc++] = (char *)"-iwad";
            doom_argv[doom_argc++] = (char *)user_wad;
        } else if (def_iwad && *def_iwad) {
            const char *chosen_iwad = (file_pwad_kind == 2 && def_iwad2) ? def_iwad2 : def_iwad;
            doom_argv[doom_argc++] = (char *)"-iwad";
            doom_argv[doom_argc++] = (char *)chosen_iwad;
        }
    }

    doomgeneric_Create(doom_argc, doom_argv);

    fprintf(g_ctrl, "READY %s\n", g_title);
    fflush(g_ctrl);

    char line[256];
    while (fgets(line, sizeof(line), stdin) != NULL) {
        if (line[0] == 'Q') {
            break;
        } else if (line[0] == 'K') {
            int dn = 0, code = 0;
            if (sscanf(line + 1, "%d %d", &dn, &code) == 2) {
                push_key(dn, (unsigned char)(code & 0xFF));
            }
        } else if (line[0] == 'A') {
            fprintf(g_ctrl, "A %llu %d %llu %s\n",
                    (unsigned long long)g_aud_samples, g_aud_peak,
                    (unsigned long long)g_aud_nonzero, g_aud_backend);
            fflush(g_ctrl);
        } else if (line[0] == 'S') {
            g_frame_drawn = 0;
            if (g_fast_mode) {
                int tries = 0;
                for (; tries < 12 && !g_frame_drawn; tries++) {
                    g_sim_ms += 29;
                    doomgeneric_Tick();
                }
                if (tries < 1) tries = 1;
                audio_mix_and_emit(tries * 1279);
            } else {
                doomgeneric_Tick();
                uint64_t now = now_ms();
                uint64_t dt;
                if (!g_audio_started) {
                    /* Start audio pacing on the first live frame so startup/handshake never creates a 250ms backlog */
                    g_audio_started = 1;
                    g_audio_last_ms = now;
                    dt = 16;
                } else {
                    dt = (now >= g_audio_last_ms) ? (now - g_audio_last_ms) : 16;
                    /* Clamp stall gaps to ~50ms so dragging/pausing drops missing time instead of queuing pipe lag */
                    if (dt > 50) dt = 50;
                    g_audio_last_ms = now;
                }
                if (dt > 0) {
                    uint64_t num = dt * (uint64_t)AUDIO_RATE + g_audio_rem_num;
                    int nf = (int)(num / 1000ULL);
                    g_audio_rem_num = num % 1000ULL;
                    audio_mix_and_emit(nf);
                }
            }
            fprintf(g_ctrl, "F %d %u %d\n", g_frame_drawn, g_frame_count, g_aud_open);
            fflush(g_ctrl);
        }
    }

    os_audio_close();
    free(doom_argv);
    return 0;
}
