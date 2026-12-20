#include "bgm.h"

#ifdef __ANDROID__
/* Android: no SDL, the same few calls on pthreads (the music decoded whole and wrapped sample-accurately, as the SDL player's: a MediaPlayer's
 * loop leaves a gap) */
#include <pthread.h>
#include <stdlib.h>
typedef pthread_mutex_t SDL_mutex;
typedef pthread_cond_t SDL_cond;
typedef pthread_t SDL_Thread;
static SDL_mutex *SDL_CreateMutex(void) {
  SDL_mutex *m = malloc(sizeof *m);
  pthread_mutex_init(m, NULL);
  return m;
}
static SDL_cond *SDL_CreateCond(void) {
  SDL_cond *c = malloc(sizeof *c);
  pthread_cond_init(c, NULL);
  return c;
}
#define SDL_LockMutex(m) pthread_mutex_lock(m)
#define SDL_UnlockMutex(m) pthread_mutex_unlock(m)
#define SDL_CondWait(c, m) pthread_cond_wait(c, m)
#define SDL_CondSignal(c) pthread_cond_signal(c)
typedef int (*sdl_thread_fn)(void *);
typedef struct { sdl_thread_fn fn; void *arg; } sdl_thread_start;
static void *sdl_thread_main(void *p) {
  sdl_thread_start s = *(sdl_thread_start *)p;
  free(p);
  s.fn(s.arg);
  return NULL;
}
static SDL_Thread *SDL_CreateThread(sdl_thread_fn fn, const char *name, void *arg) {
  (void)name;
  sdl_thread_start *s = malloc(sizeof *s);
  s->fn = fn, s->arg = arg;
  SDL_Thread *t = malloc(sizeof *t);
  pthread_attr_t at;
  pthread_attr_init(&at);
  pthread_attr_setstacksize(&at, 1 << 20);
  if (pthread_create(t, &at, sdl_thread_main, s) != 0) {
    free(s);
    free(t);
    return NULL;
  }
  return t;
}
#define SDL_DetachThread(t) pthread_detach(*(t))
#else
#include <SDL.h>
#endif
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(__SWITCH__) && !defined(__ANDROID__) && !defined(_WIN32)
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.c"

#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_OGG
#include "dr_flac.h"

#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"

#define MAX_BGM_FRAMES (OUT_RATE * 60 * 20) /* 20-minute RAM safety cap (~211 MB max) */

#define OUT_RATE 44100
#define CHUNK 4096        /* source frames decoded at a time */
#define FADE_IN_S 0.3f    /* a new track comes up over this long (bgm_fade_in: the menus' half of it) */
#define XFADE_S 0.6f      /* the 10-in-a-row's next loop: crossfaded over this long, as soon as it is decoded */

/* Everything below `m` is shared by the game thread (play, level), the audio callback (mix) and the decoder. A track is
 * made whole in `buf` (interleaved stereo int16 at OUT_RATE): the decoder appends under the lock and the callback plays
 * what is filled so far; once complete it wraps to the start. */
static struct {
  SDL_mutex *m;
  SDL_cond *cv;
  char dir[1024], want[512];
  char next[96];  /* the track queued to follow this one when it ends (bgm_next) */
  short *nbuf;    /* ...decoded whole ahead, with its length, once ready */
  int nlen, nserial;
  short *obuf;    /* the track going out under a crossfade, its length, place and the frames of the fade done */
  int olen, opos, xf;
  int serial; /* each play request */
  short *buf;
  int len, filled, pos, complete;
  float level, fade, fade_s; /* (fade_s: how long the track playing comes up over, seconds; 0: FADE_IN_S) */
  float gain; /* the tracks are mastered close to full scale: headroom for the effects (MT3DX_BGM_GAIN) */
  volatile int ready;
} B;

static void *xmalloc_frames(int frames) { return malloc((size_t)frames * 4 + 16); }

static int has_ext_ci(const char *path, const char *ext) {
  size_t pl = strlen(path), el = strlen(ext);
  if (pl < el) return 0;
  for (size_t i = 0; i < el; ++i)
    if (tolower((unsigned char)path[pl - el + i]) != tolower((unsigned char)ext[i])) return 0;
  return 1;
}

static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32le(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

/* Native RIFF/WAVE decoder (PCM 8/16/24/32-bit + IEEE float 32-bit, mono/stereo, any rate -> 44.1 kHz stereo). */
static int decode_wav_to_bgm(const char *path, int my) {
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  uint8_t hdr[12];
  if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) || memcmp(hdr + 8, "WAVE", 4)) {
    fclose(f);
    return -1;
  }
  uint16_t fmt_tag = 0, channels = 0, bits = 0;
  uint32_t rate = 0, data_bytes = 0;
  long data_pos = -1;
  uint8_t chdr[8];
  while (fread(chdr, 1, 8, f) == 8) {
    uint32_t sz = rd32le(chdr + 4);
    if (!memcmp(chdr, "fmt ", 4) && sz >= 16) {
      uint8_t fb[16];
      if (fread(fb, 1, 16, f) != 16) { fclose(f); return -1; }
      fmt_tag = rd16le(fb);
      channels = rd16le(fb + 2);
      rate = rd32le(fb + 4);
      bits = rd16le(fb + 14);
      if (sz > 16) fseek(f, (long)(sz - 16), SEEK_CUR);
    } else if (!memcmp(chdr, "data", 4)) {
      data_pos = ftell(f);
      data_bytes = sz;
      break;
    } else {
      fseek(f, (long)(sz + (sz & 1)), SEEK_CUR);
    }
  }
  if (data_pos < 0 || !rate || (channels != 1 && channels != 2) ||
      !((fmt_tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (fmt_tag == 3 && bits == 32))) {
    fclose(f);
    return -1;
  }
  uint32_t bps = bits / 8;
  uint32_t frame_bytes = channels * bps;
  uint32_t total_src = data_bytes / frame_bytes;
  if (total_src == 0) { fclose(f); return -1; }
  double ratio = (double)rate / OUT_RATE;
  int cap = (int)((double)total_src / ratio) + 64;
  short *buf = xmalloc_frames(cap);
  if (!buf) { fclose(f); return -1; }
  SDL_LockMutex(B.m);
  if (B.serial != my) { SDL_UnlockMutex(B.m); free(buf); fclose(f); return 0; }
  free(B.buf);
  B.buf = buf;
  B.len = cap;
  B.filled = B.pos = B.complete = 0;
  B.fade = 0;
  SDL_UnlockMutex(B.m);

  static uint8_t raw[CHUNK * 8];
  static short tmp[CHUNK * 2];
  static short out[(CHUNK * 2 + 64) * 2];
  uint32_t rem = total_src;
  double rpos = 0;
  short prev[2] = { 0, 0 };
  while (rem > 0) {
    uint32_t want = rem > CHUNK ? CHUNK : rem;
    size_t got = fread(raw, frame_bytes, want, f);
    if (got == 0) break;
    rem -= (uint32_t)got;
    for (size_t i = 0; i < got; ++i) {
      for (int c = 0; c < 2; ++c) {
        int sc = (channels == 1) ? 0 : c;
        const uint8_t *p = raw + i * frame_bytes + (size_t)sc * bps;
        int s16 = 0;
        if (fmt_tag == 1 && bits == 8) s16 = ((int)p[0] - 128) << 8;
        else if (fmt_tag == 1 && bits == 16) s16 = (int16_t)rd16le(p);
        else if (fmt_tag == 1 && bits == 24) {
          int32_t v = (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16));
          if (v & 0x800000) v |= ~0xFFFFFF;
          s16 = v >> 8;
        } else if (fmt_tag == 1 && bits == 32) {
          s16 = (int32_t)rd32le(p) >> 16;
        } else {
          float fv;
          memcpy(&fv, p, 4);
          if (fv > 1.0f) fv = 1.0f; else if (fv < -1.0f) fv = -1.0f;
          s16 = (int)(fv * 32767.0f);
        }
        tmp[2 * i + c] = (short)s16;
      }
    }
    int n = (int)got, m = 0;
    if (rate == OUT_RATE) {
      memcpy(out, tmp, (size_t)n * 4);
      m = n;
    } else {
      for (;;) {
        int i = (int)floor(rpos);
        if (i + 1 > n - 1) break;
        float frac = (float)(rpos - i);
        for (int c = 0; c < 2; ++c) {
          float a = i < 0 ? prev[c] : tmp[2 * i + c], b = tmp[2 * (i + 1) + c];
          out[2 * m + c] = (short)(a + (b - a) * frac);
        }
        ++m;
        rpos += ratio;
      }
      rpos -= n;
      prev[0] = tmp[2 * (n - 1)];
      prev[1] = tmp[2 * (n - 1) + 1];
    }
    SDL_LockMutex(B.m);
    int aborted = (B.serial != my);
    if (!aborted) {
      if (m > B.len - B.filled) m = B.len - B.filled;
      memcpy(B.buf + 2 * B.filled, out, (size_t)m * 4);
      B.filled += m;
    }
    SDL_UnlockMutex(B.m);
    if (aborted) break;
  }
  fclose(f);
  SDL_LockMutex(B.m);
  if (B.serial == my) { B.len = B.filled; B.complete = 1; }
  SDL_UnlockMutex(B.m);
  return 0;
}

/* Native FLAC decoder via dr_flac (works on PC, Nintendo Switch, and Android with zero external deps). */
static int decode_flac_to_bgm(const char *path, int my) {
  drflac *fl = drflac_open_file(path, NULL);
  if (!fl) return -1;
  uint32_t rate = fl->sampleRate;
  uint32_t channels = fl->channels;
  if (!rate || channels == 0 || channels > 8) { drflac_close(fl); return -1; }
  double ratio = (double)rate / OUT_RATE;
  uint64_t est = fl->totalPCMFrameCount > 0 ? (uint64_t)((double)fl->totalPCMFrameCount / ratio) + 64 : (uint64_t)(OUT_RATE * 30);
  if (est > MAX_BGM_FRAMES) est = MAX_BGM_FRAMES;
  int cap = (int)est;
  short *buf = xmalloc_frames(cap);
  if (!buf) { drflac_close(fl); return -1; }
  SDL_LockMutex(B.m);
  if (B.serial != my) { SDL_UnlockMutex(B.m); free(buf); drflac_close(fl); return 0; }
  free(B.buf);
  B.buf = buf;
  B.len = cap;
  B.filled = B.pos = B.complete = 0;
  B.fade = 0;
  SDL_UnlockMutex(B.m);

  static drflac_int16 raw[CHUNK * 8];
  static short tmp[CHUNK * 2];
  static short out[(CHUNK * 2 + 64) * 2];
  double rpos = 0;
  short prev[2] = { 0, 0 };
  for (;;) {
    drflac_uint64 got = drflac_read_pcm_frames_s16(fl, CHUNK, raw);
    if (got == 0) break;
    for (drflac_uint64 i = 0; i < got; ++i) {
      tmp[2 * i]     = raw[i * channels];
      tmp[2 * i + 1] = channels > 1 ? raw[i * channels + 1] : raw[i * channels];
    }
    int n = (int)got, m = 0;
    if (rate == OUT_RATE) {
      memcpy(out, tmp, (size_t)n * 4);
      m = n;
    } else {
      for (;;) {
        int i = (int)floor(rpos);
        if (i + 1 > n - 1) break;
        float frac = (float)(rpos - i);
        for (int c = 0; c < 2; ++c) {
          float a = i < 0 ? prev[c] : tmp[2 * i + c], b = tmp[2 * (i + 1) + c];
          out[2 * m + c] = (short)(a + (b - a) * frac);
        }
        ++m;
        rpos += ratio;
      }
      rpos -= n;
      prev[0] = tmp[2 * (n - 1)];
      prev[1] = tmp[2 * (n - 1) + 1];
    }
    SDL_LockMutex(B.m);
    int aborted = (B.serial != my);
    if (!aborted) {
      if (B.filled + m > B.len) {
        int ncap = B.len * 2;
        if (ncap < B.filled + m) ncap = B.filled + m + OUT_RATE * 10;
        if (ncap > MAX_BGM_FRAMES) ncap = MAX_BGM_FRAMES;
        if (ncap > B.len) {
          short *nb = realloc(B.buf, (size_t)ncap * 4 + 16);
          if (nb) { B.buf = nb; B.len = ncap; }
        }
      }
      if (m > B.len - B.filled) m = B.len - B.filled;
      if (m > 0) {
        memcpy(B.buf + 2 * B.filled, out, (size_t)m * 4);
        B.filled += m;
      }
      if (B.filled >= MAX_BGM_FRAMES) aborted = 1;
    }
    SDL_UnlockMutex(B.m);
    if (aborted) break;
  }
  drflac_close(fl);
  SDL_LockMutex(B.m);
  if (B.serial == my) { B.len = B.filled; B.complete = 1; }
  SDL_UnlockMutex(B.m);
  return 0;
}

/* Native MP3 decoder via dr_mp3 (works on PC, Nintendo Switch, and Android with zero external deps). */
static int decode_mp3_to_bgm(const char *path, int my) {
  drmp3 mp3;
  if (!drmp3_init_file(&mp3, path, NULL)) return -1;
  uint32_t rate = mp3.sampleRate;
  uint32_t channels = mp3.channels;
  if (!rate || channels == 0 || channels > 8) { drmp3_uninit(&mp3); return -1; }
  double ratio = (double)rate / OUT_RATE;
  int cap = OUT_RATE * 30;
  short *buf = xmalloc_frames(cap);
  if (!buf) { drmp3_uninit(&mp3); return -1; }
  SDL_LockMutex(B.m);
  if (B.serial != my) { SDL_UnlockMutex(B.m); free(buf); drmp3_uninit(&mp3); return 0; }
  free(B.buf);
  B.buf = buf;
  B.len = cap;
  B.filled = B.pos = B.complete = 0;
  B.fade = 0;
  SDL_UnlockMutex(B.m);

  static drmp3_int16 raw[CHUNK * 8];
  static short tmp[CHUNK * 2];
  static short out[(CHUNK * 2 + 64) * 2];
  double rpos = 0;
  short prev[2] = { 0, 0 };
  for (;;) {
    drmp3_uint64 got = drmp3_read_pcm_frames_s16(&mp3, CHUNK, raw);
    if (got == 0) break;
    for (drmp3_uint64 i = 0; i < got; ++i) {
      tmp[2 * i]     = raw[i * channels];
      tmp[2 * i + 1] = channels > 1 ? raw[i * channels + 1] : raw[i * channels];
    }
    int n = (int)got, m = 0;
    if (rate == OUT_RATE) {
      memcpy(out, tmp, (size_t)n * 4);
      m = n;
    } else {
      for (;;) {
        int i = (int)floor(rpos);
        if (i + 1 > n - 1) break;
        float frac = (float)(rpos - i);
        for (int c = 0; c < 2; ++c) {
          float a = i < 0 ? prev[c] : tmp[2 * i + c], b = tmp[2 * (i + 1) + c];
          out[2 * m + c] = (short)(a + (b - a) * frac);
        }
        ++m;
        rpos += ratio;
      }
      rpos -= n;
      prev[0] = tmp[2 * (n - 1)];
      prev[1] = tmp[2 * (n - 1) + 1];
    }
    SDL_LockMutex(B.m);
    int aborted = (B.serial != my);
    if (!aborted) {
      if (B.filled + m > B.len) {
        int ncap = B.len * 2;
        if (ncap < B.filled + m) ncap = B.filled + m + OUT_RATE * 10;
        if (ncap > MAX_BGM_FRAMES) ncap = MAX_BGM_FRAMES;
        if (ncap > B.len) {
          short *nb = realloc(B.buf, (size_t)ncap * 4 + 16);
          if (nb) { B.buf = nb; B.len = ncap; }
        }
      }
      if (m > B.len - B.filled) m = B.len - B.filled;
      if (m > 0) {
        memcpy(B.buf + 2 * B.filled, out, (size_t)m * 4);
        B.filled += m;
      }
      if (B.filled >= MAX_BGM_FRAMES) aborted = 1;
    }
    SDL_UnlockMutex(B.m);
    if (aborted) break;
  }
  drmp3_uninit(&mp3);
  SDL_LockMutex(B.m);
  if (B.serial == my) { B.len = B.filled; B.complete = 1; }
  SDL_UnlockMutex(B.m);
  return 0;
}

#if !defined(__SWITCH__) && !defined(__ANDROID__)
/* Desktop fallback decoder via ffmpeg pipe for .m4a, .mp3, .flac, .aac, .opus, .wma, etc. */
static int decode_ffmpeg_to_bgm(const char *path, int my) {
  FILE *fp = NULL;
#ifdef _WIN32
  char cmd[1400];
  snprintf(cmd, sizeof cmd, "ffmpeg -v error -i \"%s\" -vn -f s16le -ac 2 -ar 44100 pipe:1", path);
  fp = _popen(cmd, "rb");
  if (!fp) return -1;
#else
  int pfd[2];
  if (pipe(pfd) != 0) return -1;
  pid_t pid = fork();
  if (pid < 0) { close(pfd[0]); close(pfd[1]); return -1; }
  if (pid == 0) {
    close(pfd[0]);
    dup2(pfd[1], STDOUT_FILENO);
    close(pfd[1]);
    char *const argv[] = {
      "ffmpeg", "-v", "error", "-i", (char *)path, "-vn",
      "-f", "s16le", "-ac", "2", "-ar", "44100", "pipe:1", NULL
    };
    execvp("ffmpeg", argv);
    _exit(127);
  }
  close(pfd[1]);
  fp = fdopen(pfd[0], "rb");
  if (!fp) { close(pfd[0]); kill(pid, SIGTERM); waitpid(pid, NULL, 0); return -1; }
#endif

  int cap = OUT_RATE * 30; /* 30 seconds initial, grows dynamically */
  short *buf = xmalloc_frames(cap);
  if (!buf) {
    fclose(fp);
#ifndef _WIN32
    kill(pid, SIGTERM); waitpid(pid, NULL, 0);
#endif
    return -1;
  }
  static short chunk[CHUNK * 2];
  size_t first = fread(chunk, 4, CHUNK, fp);
  if (first == 0) {
    free(buf);
#ifdef _WIN32
    _pclose(fp);
#else
    fclose(fp); waitpid(pid, NULL, 0);
#endif
    return -1;
  }
  SDL_LockMutex(B.m);
  if (B.serial != my) {
    SDL_UnlockMutex(B.m);
    free(buf);
#ifdef _WIN32
    _pclose(fp);
#else
    fclose(fp); kill(pid, SIGTERM); waitpid(pid, NULL, 0);
#endif
    return 0;
  }
  free(B.buf);
  B.buf = buf;
  B.len = cap;
  B.filled = B.pos = B.complete = 0;
  B.fade = 0;
  memcpy(B.buf, chunk, first * 4);
  B.filled = (int)first;
  SDL_UnlockMutex(B.m);

  int aborted = 0;
  for (;;) {
    size_t got = fread(chunk, 4, CHUNK, fp);
    if (got == 0) break;
    SDL_LockMutex(B.m);
    if (B.serial != my) {
      aborted = 1;
    } else {
      if (B.filled + (int)got > B.len) {
        int ncap = B.len * 2;
        if (ncap < B.filled + (int)got) ncap = B.filled + (int)got + OUT_RATE * 10;
        if (ncap > OUT_RATE * 60 * 30) { aborted = 1; } /* 30 min safety cap */
        else {
          short *nb = realloc(B.buf, (size_t)ncap * 4 + 16);
          if (nb) { B.buf = nb; B.len = ncap; }
          else aborted = 1;
        }
      }
      if (!aborted) {
        memcpy(B.buf + 2 * B.filled, chunk, got * 4);
        B.filled += (int)got;
      }
    }
    SDL_UnlockMutex(B.m);
    if (aborted) break;
  }
#ifdef _WIN32
  _pclose(fp);
#else
  fclose(fp);
  if (aborted) kill(pid, SIGTERM);
  waitpid(pid, NULL, 0);
#endif
  SDL_LockMutex(B.m);
  if (B.serial == my) { B.len = B.filled; B.complete = 1; }
  SDL_UnlockMutex(B.m);
  return 0;
}
#endif

static int decoder(void *arg) {
  (void)arg;
  int done = 0;
  static short tmp[CHUNK * 2];
  static short out[(CHUNK * 2 + 64) * 2];
  for (;;) {
    char name[512], path[1200];
    SDL_LockMutex(B.m);
    while (B.serial == done) SDL_CondWait(B.cv, B.m);
    int my = done = B.serial;
    snprintf(name, sizeof name, "%s", B.want);
    SDL_UnlockMutex(B.m);
    if (!name[0]) continue;

    if (name[0] == '/' || strchr(name, '/') || strchr(name, '\\'))
      snprintf(path, sizeof path, "%s", name);
    else
      snprintf(path, sizeof path, "%s/sound/bgm/%s.ogg", B.dir, name);

    if (has_ext_ci(path, ".wav")) {
      if (decode_wav_to_bgm(path, my) != 0)
        fprintf(stderr, "bgm: cannot decode wav %s\n", path);
      continue;
    }
    if (has_ext_ci(path, ".flac")) {
      if (decode_flac_to_bgm(path, my) != 0)
        fprintf(stderr, "bgm: cannot decode flac %s\n", path);
      continue;
    }
    if (has_ext_ci(path, ".mp3")) {
      if (decode_mp3_to_bgm(path, my) != 0)
        fprintf(stderr, "bgm: cannot decode mp3 %s\n", path);
      continue;
    }

    int err = 0;
    stb_vorbis *v = stb_vorbis_open_filename(path, &err, NULL);
    if (!v) {
#if !defined(__SWITCH__) && !defined(__ANDROID__)
      if (decode_ffmpeg_to_bgm(path, my) == 0) continue;
      fprintf(stderr, "bgm: cannot play %s (install ffmpeg for .m4a/.aac/.opus or use .ogg/.flac/.mp3/.wav) [%d]\n", name, err);
#else
      fprintf(stderr, "bgm: cannot play %s (Switch/Android supports .ogg, .flac, .mp3, .wav) [%d]\n", name, err);
#endif
      continue;
    }
    stb_vorbis_info info = stb_vorbis_get_info(v);
    unsigned total_src = stb_vorbis_stream_length_in_samples(v);
    double ratio = (double)info.sample_rate / OUT_RATE; /* source frames per output frame */
    int cap = (int)((double)total_src / ratio) + 64;
    short *buf = xmalloc_frames(cap);
    if (!buf) {
      stb_vorbis_close(v);
      continue;
    }
    SDL_LockMutex(B.m);
    if (B.serial != my) { /* asked for another already */
      SDL_UnlockMutex(B.m);
      free(buf);
      stb_vorbis_close(v);
      continue;
    }
    free(B.buf);
    B.buf = buf;
    B.len = cap;
    B.filled = B.pos = B.complete = 0;
    B.fade = 0;
    SDL_UnlockMutex(B.m);

    double rpos = 0; /* in source frames of the chunk; -1 is the one before it */
    short prev[2] = { 0, 0 };
    int aborted = 0;
    for (;;) {
      int n = stb_vorbis_get_samples_short_interleaved(v, 2, tmp, CHUNK * 2);
      if (n <= 0) break;
      int m = 0;
      if (info.sample_rate == OUT_RATE) {
        memcpy(out, tmp, (size_t)n * 4);
        m = n;
      } else { /* linear interpolation between the source frames either side */
        for (;;) {
          int i = (int)floor(rpos);
          if (i + 1 > n - 1) break;
          float f = (float)(rpos - i);
          for (int c = 0; c < 2; ++c) {
            float a = i < 0 ? prev[c] : tmp[2 * i + c], b = tmp[2 * (i + 1) + c];
            out[2 * m + c] = (short)(a + (b - a) * f);
          }
          ++m;
          rpos += ratio;
        }
        rpos -= n;
        prev[0] = tmp[2 * (n - 1)];
        prev[1] = tmp[2 * (n - 1) + 1];
      }
      SDL_LockMutex(B.m);
      if (B.serial != my) {
        aborted = 1;
      } else {
        if (m > B.len - B.filled) m = B.len - B.filled;
        memcpy(B.buf + 2 * B.filled, out, (size_t)m * 4);
        B.filled += m;
      }
      SDL_UnlockMutex(B.m);
      if (aborted) break;
    }
    stb_vorbis_close(v);
    SDL_LockMutex(B.m);
    if (B.serial == my) {
      B.len = B.filled;
      B.complete = 1;
    }
    SDL_UnlockMutex(B.m);
  }
  return 0;
}

/* A whole track decoded in one go (for the queued next one): interleaved stereo at OUT_RATE, its frames in *len; NULL if it cannot. */
static short *decode_full(const char *name, int *len) {
  char path[1200];
  snprintf(path, sizeof path, "%s/sound/bgm/%s.ogg", B.dir, name);
  int err = 0;
  stb_vorbis *v = stb_vorbis_open_filename(path, &err, NULL);
  if (!v) return NULL;
  stb_vorbis_info info = stb_vorbis_get_info(v);
  double ratio = (double)info.sample_rate / OUT_RATE;
  int cap = (int)((double)stb_vorbis_stream_length_in_samples(v) / ratio) + 64, filled = 0;
  short *buf = xmalloc_frames(cap);
  static short tmp2[CHUNK * 2];
  short out2[(CHUNK * 2 + 64) * 2];
  double rpos = 0;
  short prev[2] = { 0, 0 };
  while (buf) {
    int n = stb_vorbis_get_samples_short_interleaved(v, 2, tmp2, CHUNK * 2);
    if (n <= 0) break;
    int m = 0;
    if (info.sample_rate == OUT_RATE) {
      memcpy(out2, tmp2, (size_t)n * 4);
      m = n;
    } else {
      for (;;) {
        int i = (int)floor(rpos);
        if (i + 1 > n - 1) break;
        float f = (float)(rpos - i);
        for (int c = 0; c < 2; ++c) {
          float a = i < 0 ? prev[c] : tmp2[2 * i + c], b2 = tmp2[2 * (i + 1) + c];
          out2[2 * m + c] = (short)(a + (b2 - a) * f);
        }
        ++m;
        rpos += ratio;
      }
      rpos -= n;
      prev[0] = tmp2[2 * (n - 1)];
      prev[1] = tmp2[2 * (n - 1) + 1];
    }
    if (m > cap - filled) m = cap - filled;
    memcpy(buf + 2 * filled, out2, (size_t)m * 4);
    filled += m;
  }
  stb_vorbis_close(v);
  *len = filled;
  return buf;
}

typedef struct { char name[96]; int serial; } next_job;
static int next_decoder(void *arg) {
  next_job *j = arg;
  static SDL_mutex *one; /* (one at a time: the decode buffers above are shared) */
  (void)one;
  int len = 0;
  short *buf = decode_full(j->name, &len);
  SDL_LockMutex(B.m);
  if (buf && B.nserial == j->serial) {
    free(B.nbuf);
    B.nbuf = buf;
    B.nlen = len;
  } else {
    free(buf);
  }
  SDL_UnlockMutex(B.m);
  free(j);
  return 0;
}

void bgm_next(const char *name) {
  if (!B.ready) return;
  SDL_LockMutex(B.m);
  if (!name || !strcmp(name, B.want)) { /* nothing to follow: the one playing, or none */
    if (B.next[0]) B.nserial++, free(B.nbuf), B.nbuf = NULL;
    B.next[0] = 0;
    SDL_UnlockMutex(B.m);
    return;
  }
  if (!strcmp(name, B.next)) {
    SDL_UnlockMutex(B.m);
    return;
  }
  snprintf(B.next, sizeof B.next, "%s", name);
  B.nserial++;
  free(B.nbuf);
  B.nbuf = NULL;
  next_job *j = malloc(sizeof *j);
  snprintf(j->name, sizeof j->name, "%s", name);
  j->serial = B.nserial;
  SDL_UnlockMutex(B.m);
  SDL_Thread *t = j ? SDL_CreateThread(next_decoder, "bgm next", j) : NULL;
  if (t) SDL_DetachThread(t);
  else free(j);
}

void bgm_init(const char *data_dir) {
  snprintf(B.dir, sizeof B.dir, "%s", data_dir);
  B.m = SDL_CreateMutex();
  B.cv = SDL_CreateCond();
  B.level = 1.0f;
  B.gain = getenv("MT3DX_BGM_GAIN") ? (float)atof(getenv("MT3DX_BGM_GAIN")) : 0.6f;
  SDL_Thread *t = SDL_CreateThread(decoder, "bgm decoder", NULL);
  if (t) SDL_DetachThread(t);
  B.ready = t != NULL;
}

void bgm_play(const char *name) {
  if (!B.ready) return;
  SDL_LockMutex(B.m);
  const char *now = B.want;
  if ((!name && !now[0]) || (name && !strcmp(name, now))) {
    SDL_UnlockMutex(B.m);
    return;
  }
  snprintf(B.want, sizeof B.want, "%s", name ? name : "");
  free(B.obuf);
  B.obuf = NULL;
  B.next[0] = 0;
  B.nserial++;
  free(B.nbuf);
  B.nbuf = NULL;
  B.serial++;
  free(B.buf); /* (the decoder writes only under this lock and for its own serial) */
  B.buf = NULL;
  B.len = B.filled = B.pos = B.complete = 0;
  SDL_CondSignal(B.cv);
  SDL_UnlockMutex(B.m);
}

/* the name of the track playing now (with the queued next one it moves to), into out */
void bgm_current(char *out, int n) {
  if (!B.ready) { out[0] = 0; return; }
  SDL_LockMutex(B.m);
  snprintf(out, (size_t)n, "%s", B.want);
  SDL_UnlockMutex(B.m);
}

void bgm_fade_in(float s) { B.fade_s = s; }

void bgm_level(float level) { B.level = level < 0 ? 0 : level > 1 ? 1 : level; }

void bgm_mix(short *out, int frames) {
  if (!B.ready) return;
  SDL_LockMutex(B.m);
  if (B.next[0] && B.nbuf && B.buf && B.complete) { /* the next loop is ready: from its start, the one playing fading out under it */
    free(B.obuf);
    B.obuf = B.buf;
    B.olen = B.filled;
    B.opos = B.pos;
    B.xf = 0;
    B.buf = B.nbuf;
    B.len = B.filled = B.nlen;
    B.pos = 0;
    B.nbuf = NULL;
    snprintf(B.want, sizeof B.want, "%s", B.next);
    B.next[0] = 0;
    B.fade = 1.0f;
  }
  if (B.buf) {
    const float fade_step = 1.0f / ((B.fade_s > 0.0f ? B.fade_s : FADE_IN_S) * OUT_RATE);
    for (int i = 0; i < frames; ++i) {
      if (B.pos >= B.filled) {
        if (!B.complete || B.len <= 0) break; /* (still being decoded: a gap, not a stall) */
        B.pos = 0;                            /* the loop */
      }
      float g = B.level * B.fade * B.gain, go = 0, xin = 1.0f;
      if (B.fade < 1.0f) B.fade += fade_step;
      if (B.obuf) { /* the crossfade: equal power */
        float x = (float)B.xf / (XFADE_S * OUT_RATE);
        xin = sinf(x * 1.5707963f);
        go = B.level * B.gain * cosf(x * 1.5707963f);
        if (B.opos >= B.olen) B.opos = 0;
        ++B.xf;
      }
      for (int c = 0; c < 2; ++c) {
        float old = B.obuf && B.olen > 0 ? B.obuf[2 * B.opos + c] * go : 0;
        int s = out[2 * i + c] + (int)(B.buf[2 * B.pos + c] * g * xin + old);
        out[2 * i + c] = (short)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
      }
      ++B.pos;
      if (B.obuf) {
        ++B.opos;
        if (B.xf >= (int)(XFADE_S * OUT_RATE)) {
          free(B.obuf);
          B.obuf = NULL;
        }
      }
    }
  }
  SDL_UnlockMutex(B.m);
}
