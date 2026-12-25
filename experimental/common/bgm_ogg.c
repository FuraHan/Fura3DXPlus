/* bgm.h for the consoles: a track is decoded as it plays (whole, as the PC does it, it would take 30 MB).
 * The game thread opens and closes files; the audio thread takes a new track by swapping a pointer.
 * shortcut: bgm_next's crossfade is a plain change of track, do it properly if the 10-out run sounds wrong */
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_MAX_CHANNELS 2
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define STB_VORBIS_BIG_ENDIAN
#endif
#include "../../third_party/stb/stb_vorbis.c"
#include "bgm.h"

#define POOL (220 << 10) /* a track's own memory: the audio thread never calls malloc */
typedef struct { stb_vorbis *v; char *pool; float fade, step; int n, fd, size, len; } track; /* (fd, size, len: an MP3, its file, its bytes and its samples) */
static char DIR_[256], NOW[96];
static track *volatile NEW, *volatile OLD;
static track *PLAYING, NONE;
static volatile float LEVEL = 1;
static float FADE_S = 0.3f;

#ifdef FURA_PSP
/* The PSP plays NAME.mp3 (consoledata.py makes them) with its second processor: the Oggs took a sixth of the game's. The audio thread alone has the
 * one decoder there is. Whatever goes wrong with it, the Oggs are played as before (ME_OK 0) */
#include <pspiofilemgr.h>
#include <pspmp3.h>
#include <pspkernel.h>
#include <psputility.h>
#include <psputility_modules.h>
#define LATE 1105 /* samples of nothing an encoder and a decoder put before a song: left out, or it would stop at each turn */
static volatile int ME_OK;
static struct { int on, h; short *at; int left, skip, played; } ME;
static uint8_t ME_IN[16 << 10] __attribute__((aligned(64)));
static uint8_t ME_OUT[1152 * 16] __attribute__((aligned(64)));
static int me_bad(const char *what, int r) { fprintf(stderr, "bgm: %s: %08x, the music by the main processor\n", what, (unsigned)r); return ME_OK = 0; }
static int me_feed(const track *t) {
  SceUChar8 *to;
  SceInt32 want, at;
  int r = sceMp3GetInfoToAddStreamData(ME.h, &to, &want, &at);
  if (r < 0) return me_bad("sceMp3GetInfoToAddStreamData", r);
  if (want <= 0) return 1;
  sceIoLseek32(t->fd, at, PSP_SEEK_SET);
  int got = sceIoRead(t->fd, to, (unsigned)want);
  if (got < 0) return me_bad("read", got);
  return (r = sceMp3NotifyAddStreamData(ME.h, got)) < 0 ? me_bad("sceMp3NotifyAddStreamData", r) : 1;
}
static void me_stop(void) { if (ME.on) sceMp3ReleaseMp3Handle(ME.h), ME.on = 0; }
static int me_start(const track *t) {
  SceMp3InitArg a = { .mp3StreamStart = 0, .mp3StreamEnd = t->size, .mp3Buf = ME_IN, .mp3BufSize = sizeof ME_IN, .pcmBuf = ME_OUT, .pcmBufSize = sizeof ME_OUT };
  int r = sceMp3ReserveMp3Handle(&a);
  if (r < 0) return me_bad("sceMp3ReserveMp3Handle", r);
  ME.h = r, ME.on = 1, ME.left = ME.played = 0, ME.skip = LATE;
  if (!me_feed(t)) return 0;
  return (r = sceMp3Init(ME.h)) < 0 ? me_bad("sceMp3Init", r) : 1;
}
/* more samples to have at ME.at, ME.left of them; 0: there are none */
static int me_more(const track *t) {
  for (int turn = 0; ME.left <= 0;) {
    SceShort16 *p = NULL;
    if (ME.played < t->len && sceMp3CheckStreamDataNeeded(ME.h) > 0 && !me_feed(t)) return 0;
    int r = ME.played < t->len ? sceMp3Decode(ME.h, &p) : 0;
    if (r < 0 && r != (int)0x80671402) return me_bad("sceMp3Decode", r);
    if (r <= 0) { /* (its end: from the start again) */
      if (turn++ || (r = sceMp3ResetPlayPosition(ME.h)) < 0) return me_bad("no samples", r);
      ME.played = 0, ME.skip = LATE;
      continue;
    }
    sceKernelDcacheWritebackInvalidateRange(p, (unsigned)r); /* (the other processor wrote them past this one's cache) */
    ME.at = p, ME.left = r / 4;
    int cut = ME.skip < ME.left ? ME.skip : ME.left;
    ME.at += cut * 2, ME.left -= cut, ME.skip -= cut;
    if (ME.left > t->len - ME.played) ME.left = t->len - ME.played;
    ME.played += ME.left;
  }
  return 1;
}
#endif

static void drop(track *t) {
  if (!t || t == &NONE) return;
#ifdef FURA_PSP
  if (t->fd > 0) sceIoClose(t->fd);
#endif
  if (t->v) stb_vorbis_close(t->v);
  free(t->pool), free(t);
}
void bgm_init(const char *d) {
  snprintf(DIR_, sizeof DIR_, "%s/sound/bgm", d);
#ifdef FURA_PSP
  int r;
  if (getenv("BGM_OGG")) return; /* (a test: the Oggs) */
  if ((r = sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC)) < 0) me_bad("PSP_MODULE_AV_AVCODEC", r);
  else if ((r = sceUtilityLoadModule(PSP_MODULE_AV_MP3)) < 0) me_bad("PSP_MODULE_AV_MP3", r);
  else if ((r = sceMp3InitResource()) < 0) me_bad("sceMp3InitResource", r);
  else ME_OK = 1;
#endif
}
void bgm_play(const char *name) {
  drop(__sync_lock_test_and_set(&OLD, NULL));
  if (!strcmp(name ? name : "", NOW)) return;
  snprintf(NOW, sizeof NOW, "%s", name ? name : "");
  track *t = &NONE;
  if (NOW[0]) {
    char p[400];
    int err = 0;
#ifdef FURA_PSP
    snprintf(p, sizeof p, "%s/%s.mp3", DIR_, NOW);
    int fd = ME_OK ? sceIoOpen(p, PSP_O_RDONLY, 0) : -1, end[2] = { 0, 0 };
    if (fd > 0) {
      const int size = (int)sceIoLseek32(fd, -8, PSP_SEEK_END); /* (after the song: "FURA" and its length) */
      if (size > 0 && sceIoRead(fd, end, 8) == 8 && end[0] == 0x41525546 && end[1] > 1152 && (t = calloc(1, sizeof *t))) {
        t->fd = fd, t->size = size, t->len = end[1], t->step = 1.0f / (44100 * (FADE_S > 0 ? FADE_S : 0.3f));
        goto made;
      }
      sceIoClose(fd);
    }
#endif
    snprintf(p, sizeof p, "%s/%s.ogg", DIR_, NOW);
    t = calloc(1, sizeof *t);
    if (t) t->pool = malloc(POOL);
    stb_vorbis_alloc a = { t ? t->pool : NULL, POOL };
    if (t && t->pool) t->v = stb_vorbis_open_filename(p, &err, &a);
    if (!t || !t->v) { fprintf(stderr, "bgm: %s: error %d\n", p, err); drop(t); t = &NONE; }
    else {
      stb_vorbis_info i = stb_vorbis_get_info(t->v);
      if (i.sample_rate != 44100) fprintf(stderr, "bgm: %s is at %u Hz\n", NOW, i.sample_rate);
      t->step = 1.0f / (44100 * (FADE_S > 0 ? FADE_S : 0.3f));
    }
  }
#ifdef FURA_PSP
made:
#endif
  drop(__sync_lock_test_and_set(&NEW, t)); /* (one the audio thread had not taken yet) */
}
void bgm_fade_in(float s) { FADE_S = s; }
void bgm_next(const char *n) { if (n && *n) bgm_play(n); }
void bgm_level(float l) {
  LEVEL = l;
#ifdef FURA_PSP
  static int was;
  if (was && !ME_OK) { /* (it broke down under a song: the same one again, as an Ogg) */
    char n[sizeof NOW];
    snprintf(n, sizeof n, "%s", NOW), NOW[0] = 0, bgm_play(n);
  }
  was = ME_OK;
#endif
}
#ifdef FURA_PSP
/* n samples of b on top of o, in whole numbers: the volume is one value for a piece of a few ms */
static void add(track *t, short *o, const short *b, int n) {
  const int g = (int)(LEVEL * t->fade * 0.6f * 32768);
  if (t->fade < 1) t->fade += t->step * (float)n, t->fade = t->fade < 1 ? t->fade : 1;
  for (const short *e = b + n * 2; b < e; ++b, ++o) { const int s = *o + (*b * g >> 15); *o = (short)(s > 32767 ? 32767 : s < -32768 ? -32768 : s); }
}
#endif
void bgm_mix(short *o, int n) {
  if (!OLD) { /* (the game thread frees the last one before the next is taken) */
    track *t = __sync_lock_test_and_set(&NEW, NULL);
    if (t) __sync_lock_test_and_set(&OLD, PLAYING), PLAYING = t;
  }
  track *t = PLAYING;
#ifdef FURA_PSP
  static const track *has; /* whose the decoder is */
  if (t && t->fd > 0) {
    if (!ME_OK) return; /* (bgm_level brings the Ogg) */
    if (has != t) { me_stop(), has = t; if (!me_start(t)) return; }
    while (n > 0) {
      if (ME.left <= 0 && !me_more(t)) return;
      int got = ME.left < n ? ME.left : n;
      if (got > 256) got = 256;
      add(t, o, ME.at, got), o += got * 2, n -= got, ME.at += got * 2, ME.left -= got;
    }
    return;
  }
  me_stop(), has = NULL;
#endif
  if (!t || !t->v) return;
  static short b[512];
  while (n > 0) {
    int want = n < 256 ? n : 256, got = stb_vorbis_get_samples_short_interleaved(t->v, 2, b, want * 2);
    if (got <= 0) { if (!stb_vorbis_seek_start(t->v)) return; got = stb_vorbis_get_samples_short_interleaved(t->v, 2, b, want * 2); if (got <= 0) return; }
#ifdef FURA_PSP
    add(t, o, b, got);
#else
    for (int i = 0; i < got; ++i) {
      float g = LEVEL * t->fade * 0.6f;
      if (t->fade < 1) t->fade = t->fade + t->step < 1 ? t->fade + t->step : 1;
      for (int c = 0; c < 2; ++c) { int s = o[i * 2 + c] + (int)((float)b[i * 2 + c] * g); o[i * 2 + c] = (short)(s > 32767 ? 32767 : s < -32768 ? -32768 : s); }
    }
#endif
    o += got * 2, n -= got;
  }
}
