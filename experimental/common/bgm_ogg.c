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
typedef struct { stb_vorbis *v; char *pool; float fade, step; int n; } track;
static char DIR_[256], NOW[96];
static track *volatile NEW, *volatile OLD;
static track *PLAYING, NONE;
static volatile float LEVEL = 1;
static float FADE_S = 0.3f;

static void drop(track *t) {
  if (!t || t == &NONE) return;
  if (t->v) stb_vorbis_close(t->v);
  free(t->pool), free(t);
}
void bgm_init(const char *d) { snprintf(DIR_, sizeof DIR_, "%s/sound/bgm", d); }
void bgm_play(const char *name) {
  drop(__sync_lock_test_and_set(&OLD, NULL));
  if (!strcmp(name ? name : "", NOW)) return;
  snprintf(NOW, sizeof NOW, "%s", name ? name : "");
  track *t = &NONE;
  if (NOW[0]) {
    char p[400];
    int err = 0;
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
  drop(__sync_lock_test_and_set(&NEW, t)); /* (one the audio thread had not taken yet) */
}
void bgm_fade_in(float s) { FADE_S = s; }
void bgm_next(const char *n) { if (n && *n) bgm_play(n); }
void bgm_level(float l) { LEVEL = l; }
void bgm_mix(short *o, int n) {
  if (!OLD) { /* (the game thread frees the last one before the next is taken) */
    track *t = __sync_lock_test_and_set(&NEW, NULL);
    if (t) __sync_lock_test_and_set(&OLD, PLAYING), PLAYING = t;
  }
  track *t = PLAYING;
  if (!t || !t->v) return;
  static short b[512];
  while (n > 0) {
    int want = n < 256 ? n : 256, got = stb_vorbis_get_samples_short_interleaved(t->v, 2, b, want * 2);
    if (got <= 0) { if (!stb_vorbis_seek_start(t->v)) return; got = stb_vorbis_get_samples_short_interleaved(t->v, 2, b, want * 2); if (got <= 0) return; }
    for (int i = 0; i < got; ++i) {
      float g = LEVEL * t->fade * 0.6f;
      if (t->fade < 1) t->fade = t->fade + t->step < 1 ? t->fade + t->step : 1;
      for (int c = 0; c < 2; ++c) { int s = o[i * 2 + c] + (int)((float)b[i * 2 + c] * g); o[i * 2 + c] = (short)(s > 32767 ? 32767 : s < -32768 ? -32768 : s); }
    }
    o += got * 2, n -= got;
  }
}
