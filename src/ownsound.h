/* ownsound.h: a car pack's own engine sound (sound.bin, made by the converter from an Assetto Corsa mod's bank) in place of the arcade's sets, for each
 * of the seats. Only for sound.c, which includes it. The file: "F3S1", u16 loops, u16 shots, u32 flags (1: the base car's turbine and blow-off are
 * kept; 2: no engine, gearbox or tyres, a character who runs: the shots are its footsteps, the first half of them soft, the rest hard; 4: and yet the
 * wind, the walls and the hits), f32 idle and limiter; for each loop f32 the revs it was recorded at, f32 x OWN_REVS its level from the idle to the limiter, f32 x OWN_GAS its level
 * from no throttle to full; and, as for each shot (the backfires) after them, u32 rate, u32 n, s16 x n. The car's revs are the base car's: its idle to
 * its limiter is the sound's idle to limiter. */
enum { OWN_LOOPS = 16, OWN_SHOTS = 8, OWN_REVS = 48, OWN_GAS = 9 };
#define OWN_IDLE 1000.0f    /* the arcade's cars' idle, */
#define OWN_LIMITER 8500.0f /* and a limiter until the car has told its own */

typedef struct {
  char path[700];
  int n, shots;
  unsigned flags;
  float idle, limiter;
  struct { float root, revs[OWN_REVS], gas[OWN_GAS]; sample s; } loop[OWN_LOOPS];
  sample shot[OWN_SHOTS];
} own_sound;

static own_sound *OWN[1 + SND_SPLIT_EXTRA];
static voice OWN_VOICE[1 + SND_SPLIT_EXTRA][OWN_LOOPS];
static float own_limit[1 + SND_SPLIT_EXTRA];
static volatile unsigned mixes; /* the audio thread's blocks: what it may still read is freed two of them later */
enum { OWN_OLDS = 2 * (1 + SND_SPLIT_EXTRA) }; /* (every seat's changed twice within two blocks) */
static struct { own_sound *o; unsigned at; } OWN_OLD[OWN_OLDS];

static void own_free(own_sound *o) {
  if (!o) return;
  for (int i = 0; i < OWN_LOOPS; ++i) free(o->loop[i].s.data);
  for (int i = 0; i < OWN_SHOTS; ++i) free(o->shot[i].data);
  free(o);
}

static int own_floats(FILE *f, float *x, int n) {
  if (fread(x, 4, (size_t)n, f) != (size_t)n) return 0;
  for (int i = 0; i < n; ++i)
    if (!isfinite(x[i])) return 0;
  return 1;
}
static int own_sample(FILE *f, sample *s) {
  unsigned h[2];
  if (fread(h, 4, 2, f) != 2 || h[0] < 4000 || h[0] > 96000 || h[1] < 2 || h[1] > 4u << 20) return 0;
  s->data = malloc(h[1] * sizeof(short));
  if (!s->data || fread(s->data, sizeof(short), h[1], f) != h[1]) return 0;
  s->rate = (int)h[0], s->n = (int)h[1];
  return 1;
}
static own_sound *own_read(const char *path) {
  FILE *f = fopen(path, "rb");
  own_sound *o = f ? calloc(1, sizeof *o) : NULL;
  char id[4];
  unsigned short n[2];
  int ok = o && fread(id, 1, 4, f) == 4 && !memcmp(id, "F3S1", 4) && fread(n, 2, 2, f) == 2 && n[0] <= OWN_LOOPS && n[1] <= OWN_SHOTS &&
           fread(&o->flags, 4, 1, f) == 1 && (o->flags & 2 ? n[1] >= 2 : n[0] >= 1) && own_floats(f, &o->idle, 1) && own_floats(f, &o->limiter, 1) && o->idle > 0 && o->limiter > o->idle;
  for (int i = 0; ok && i < n[0]; ++i)
    ok = own_floats(f, &o->loop[i].root, 1) && o->loop[i].root > 0 && own_floats(f, o->loop[i].revs, OWN_REVS) && own_floats(f, o->loop[i].gas, OWN_GAS) && own_sample(f, &o->loop[i].s);
  for (int i = 0; ok && i < n[1]; ++i) ok = own_sample(f, &o->shot[i]);
  if (f) fclose(f);
  if (!ok) {
    fprintf(stderr, "sound: %s is damaged: the base car's engine instead\n", path);
    own_free(o);
    return NULL;
  }
  o->n = n[0], o->shots = n[1];
  snprintf(o->path, sizeof o->path, "%s", path);
  return o;
}

void snd_set_own(int slot, const char *path) {
  if (slot < 0 || slot > SND_SPLIT_EXTRA) return;
  own_sound *was = OWN[slot];
  if (was && path && !strcmp(was->path, path)) return;
  own_sound *o = path ? own_read(path) : NULL;
  OWN[slot] = o, own_limit[slot] = OWN_LIMITER;
  for (int i = 0; i < OWN_LOOPS; ++i) {
    voice *v = &OWN_VOICE[slot][i];
    v->vol = 0, v->pitch = 1, v->s = o && i < o->n ? &o->loop[i].s : NULL;
  }
  if (o) fprintf(stderr, "sound: %dP has its own engine: %d loops, %d backfires, %.0f to %.0f rpm\n", slot + 1, o->n, o->shots, (double)o->idle, (double)o->limiter);
  for (int i = 0; was && i < N_SHOT; ++i)
    for (int k = 0; k < was->shots; ++k)
      if (SHOTS[i].s == &was->shot[k]) SHOTS[i].s = NULL;
  int at = 0; /* (all of them in use: no block was mixed since, so nobody reads the oldest) */
  for (int i = 0; i < OWN_OLDS; ++i)
    if (OWN_OLD[i].o && mixes - OWN_OLD[i].at >= 2) own_free(OWN_OLD[i].o), OWN_OLD[i].o = NULL;
  for (int i = 1; i < OWN_OLDS; ++i)
    if (OWN_OLD[at].o && (!OWN_OLD[i].o || OWN_OLD[i].at - mixes < OWN_OLD[at].at - mixes)) at = i;
  if (was) own_free(OWN_OLD[at].o), OWN_OLD[at].o = was, OWN_OLD[at].at = mixes;
}

static float own_level(const float *t, int n, float x) { /* at x, 0..1 of the table */
  x = (x < 0 ? 0 : x > 1 ? 1 : x) * (float)(n - 1);
  const int i = x >= (float)(n - 1) ? n - 2 : (int)x;
  return t[i] + (t[i + 1] - t[i]) * (x - (float)i);
}

static int own_feet(int slot) { return OWN[slot] && OWN[slot]->flags & 2; }
static int own_only_feet(int slot) { return own_feet(slot) && !(OWN[slot]->flags & 4); } /* nothing but the footsteps */

/* the loops' levels and pitches for a frame: rpm smoothed, gas 0..1; whether the seat has a sound of its own */
static int own_update(int slot, car_state *car, float rpm, float gas, float gain, float pan) {
  const own_sound *o = OWN[slot];
  if (!o) return 0;
  if (own_feet(slot)) {
    static unsigned step;
    const int half = o->shots / 2;
    if (car->foot > 0 && !car_muted) play_shot_sample_pan(&o->shot[(car->foot > 100 ? half : 0) + (int)(step++ % (unsigned)half)], gain * bal_engine * fminf(1.0f, 0.6f + car->foot / 250.0f), 1.0f, pan);
    car->foot = 0;
    return 1;
  }
  if (car->rev_rate > 0.3f && car->rpm > 2000.0f) own_limit[slot] = fmaxf(OWN_IDLE * 2, car->rpm / car->rev_rate);
  const float x = (rpm - OWN_IDLE) / (own_limit[slot] - OWN_IDLE), revs = o->idle + (o->limiter - o->idle) * fmaxf(x, -0.1f);
  for (int i = 0; i < o->n; ++i) {
    voice *v = &OWN_VOICE[slot][i];
    v->vol = gain * bal_engine * own_level(o->loop[i].revs, OWN_REVS, x) * own_level(o->loop[i].gas, OWN_GAS, gas);
    v->pitch = fmaxf(0.25f, fminf(4.0f, revs / o->loop[i].root));
    v->pan = pan;
  }
  return 1;
}
static int own_backfire(int slot, int k, float vol, float pan) {
  const own_sound *o = OWN[slot];
  if (!o || !o->shots) return 0;
  if (own_feet(slot)) return 1; /* (nothing: none has an exhaust) */
  play_shot_sample_pan(&o->shot[k % o->shots], vol, 1.0f, pan);
  return 1;
}
static void own_quiet(int from) {
  for (int s = from; s <= SND_SPLIT_EXTRA; ++s)
    for (int i = 0; i < OWN_LOOPS; ++i) OWN_VOICE[s][i].vol = 0;
}
