/* The stage's moving scenery: see stagefx.h. The arcade's code, as it runs:
 *
 * clStageEffectObjectManager::update (0x860ad64, Export build): while the race runs (play state 2) CSeq::GetInfoMyCarPlace gives the player's
 * area and odometer; each trigger of that area whose stretch (from .. to, m; no end: from on) holds the odometer, and whose time of day is the
 * race's (or both), wakes its object once, and stays spent while the player is in the area (a trigger of another area is made ready again).
 * clStageTraceObjectManager::awake (0x8611814): an object that is not already going starts at its route's first point with its first rotation,
 * and the leg's step: (next point - this) / (frames / (points - 1)), the rotation's the same way.
 * clStageTraceObjectManager::update (0x8611ac8), each frame: the model's matrix R(rotation, degrees) * S(scale) * T(position) (Gap's
 * igMatrix44f::makeRotationRadians, row vectors), then a step on; a leg done, the next from its point; the last done, hidden.
 *
 * The misc objects the same triggers wake (clStageMiscObjectManager::awake 0x8610330): details 0..3 the fireworks (clFireWorkManager,
 * below), 4 and 5 the cherry petals, 6..11 the shooting stars (Time Attack's Hakone), 12..31 the speed cameras' flashes (Time Attack),
 * 32..64 the birds, 65 and 66 clTrain (0x861f20c: its model, standing in its own place, shown from then on). Always there: the factory
 * smoke and Nagoya's billboard. Each is described where it is below. */
#include "stagefx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sound.h"
#include "stagefxdb.h"

static wpk_scene MODEL[STAGEFX_MODELS];
static unsigned char have[STAGEFX_MODELS];
static unsigned char spent[STAGEFX_TRIGGERS];
static int night_now, inited;

typedef struct {
  int on, leg, frame;
  float pos[3], vel[3], rot[3], drot[3]; /* the step's own (the one drawn at this step) and its change a frame */
  float prev_pos[3], prev_rot[3];        /* the last step's, for smooth motion's blend */
} trace_obj;
static trace_obj T[STAGEFX_TRACES];
static int train_on; /* (clTrain: once woken, shown to the race's end) */
static wpk_scene LAMP; /* (the oncoming cars' headlights: car_frontlight2) */
static int have_lamp;

/* ---- the fireworks: clFireWorkManager (ctor 0x860c594 with 8 of them, update 0x860ec60), one manager for the race.
 * Each firework (0xcc bytes): state (0 waiting, 1 launch, 2 the trail rising, 3 the burst, 4 done), its frame, its wait, the burst's
 * fade step, its colour, the burst's four alphas and the trail's seven, its scale, its offset from the place. */
#define FW_N 8
typedef struct {
  int state, frame, wait, sub;
  float rgb[3], a[4], ta[7], scale, off[3];
  int shown_burst, shown_trail;   /* (changeVisible of the two models) */
  float burst_col[4][4];          /* (the burst's colour nodes as last set: setColor) */
  float trail_col[7][4];
  int prev_frame;                 /* (smooth motion: the frame before, the same model) */
} firework;
static struct {
  int shown, repeat, done, launches, bursts;
  float place[3];
  float palette[10][3]; /* set_firerandomcolor (0x860b820) */
  firework f[FW_N];
  unsigned rnd;
  float vol; /* SNDOneshotSetVolPer's */
  wpk_scene tex;
  int have_tex;
} FW;

static int fw_rand(void) { /* (the arcade's rand(): any will do) */
  FW.rnd = FW.rnd * 1103515245u + 12345u;
  return (int)(FW.rnd >> 1 & 0x7fffffff);
}

/* data_init (0x860bd3c), and the restart a done one makes while they repeat: frame 0, wait rand % 200, offset (rand % 1600 - 800,
 * rand % 200, rand % 1600 - 800), waiting, a colour of the ten, the burst's first alpha 1 and the others 0; the trail's alphas 1 (the
 * seventh 0.5), its colour nodes (1, 1, 1, alpha) */
static void fw_init(firework *f) {
  f->frame = 0;
  f->wait = fw_rand() % 200;
  f->off[0] = (float)(fw_rand() % 1600 - 800);
  f->off[1] = (float)(fw_rand() % 200);
  f->off[2] = (float)(fw_rand() % 1600 - 800);
  f->state = 0, f->sub = 0;
  memcpy(f->rgb, FW.palette[fw_rand() % 10], sizeof f->rgb);
  f->a[0] = 1.0f, f->a[1] = f->a[2] = f->a[3] = 0.0f;
  for (int k = 0; k < 7; ++k) {
    f->ta[k] = k == 6 ? 0.5f : 1.0f;
    f->trail_col[k][0] = f->trail_col[k][1] = f->trail_col[k][2] = 1.0f, f->trail_col[k][3] = f->ta[k];
  }
}

static void fw_start(void) {
  memset(&FW.f, 0, sizeof FW.f);
  FW.shown = 0, FW.repeat = 1, FW.done = 0, FW.launches = FW.bursts = 0, FW.vol = 1.0f;
  FW.rnd = 1;
  /* set_firerandomcolor (and the ctor, the same): the ten colours at +0x8, 12 bytes each */
  static const float PAL[10][3] = { { 0.9f, 0.7f, 0.7f }, { 0.7f, 0.9f, 0.7f }, { 0.7f, 0.7f, 0.9f }, { 1.0f, 0.5f, 0.5f }, { 0.5f, 1.0f, 0.5f },
                                    { 0.5f, 0.5f, 1.0f }, { 0.2f, 0.6f, 1.0f }, { 1.0f, 0.2f, 0.6f }, { 0.2f, 1.0f, 0.6f }, { 0.6f, 1.0f, 0.2f } };
  memcpy(FW.palette, PAL, sizeof PAL);
  for (int i = 0; i < FW_N; ++i) {
    firework *f = &FW.f[i];
    fw_init(f);
    f->scale = 0.0f; /* (the burst's matrix before its first launch: nothing to see) */
    for (int k = 0; k < 4; ++k) f->burst_col[k][0] = f->burst_col[k][1] = f->burst_col[k][2] = 0.8f, f->burst_col[k][3] = 1.0f; /* (the IGB's own) */
  }
}

/* showFlg (0x860b9bc): both models shown (or hidden) */
static void fw_show(int on) {
  if (FW.shown == on) return;
  for (int i = 0; i < FW_N; ++i) FW.f[i].shown_burst = FW.f[i].shown_trail = on;
  FW.shown = on;
}

static void fw_burst_colours(firework *f) {
  for (int k = 0; k < 4; ++k) memcpy(f->burst_col[k], f->rgb, sizeof f->rgb), f->burst_col[k][3] = f->a[k];
}

/* clFireWorkManager::update: one arcade frame */
static void fw_step(const float car[3]) {
  if (!FW.shown) return;
  if (FW.done >= FW_N && !FW.repeat) return;
  FW.done = 0;
  for (int i = 0; i < FW_N; ++i) {
    firework *f = &FW.f[i];
    f->prev_frame = f->frame;
    switch (f->state) {
    case 0: /* the wait */
      if (--f->wait < 0) f->state = 1;
      break;
    case 1: /* the launch: the trail shown, hanabi1 every third */
      f->shown_burst = 0, f->shown_trail = 1;
      f->scale = 14.0f;
      f->state = 2;
      if (++FW.launches % 3 == 0) snd_effect("hanabi1", 1.0f * FW.vol);
      break;
    case 2: /* the trail rises: from frame 100 its alphas fade (the seventh firework's slower), past 120 the burst */
      f->frame++;
      if (f->frame >= 100 && f->frame < 120) {
        const float d = i == 6 ? 0.025f : 0.05f;
        for (int k = 0; k < 7; ++k) f->ta[k] -= d, f->trail_col[k][0] = f->trail_col[k][1] = f->trail_col[k][2] = 1.0f, f->trail_col[k][3] = f->ta[k];
      } else if (f->frame > 120) {
        f->shown_burst = 1, f->shown_trail = 0;
        fw_burst_colours(f);
        if (++FW.bursts % 3 == 0) snd_effect("hanabi2", 1.8f * FW.vol);
        f->state = 3, f->frame = 0;
        f->prev_frame = 0;
      }
      break;
    case 3: { /* the burst (fireworks_Animation_updata, 0x860b8c4, inline): the first alpha fades out over 10 frames, the others come
               * up and from frame 40 fade, done past frame 266 */
      const float t = (float)++f->frame;
      if (f->sub == 0) {
        if (t < 10.0f) f->a[0] = f->a[0] > 0.0f ? f->a[0] - 0.1f : 0.0f;
        else if (t == 10.0f) f->sub = 1, f->a[0] = 0.0f, f->a[1] = f->a[2] = f->a[3] = 1.0f;
      } else if (f->sub == 1) {
        if (t >= 40.0f) f->sub = 2;
      } else if (f->sub == 2) {
        f->a[1] = f->a[1] > 0.0f ? f->a[1] - 0.025f : 0.0f;
        f->a[2] = f->a[2] > 0.0f ? f->a[2] - 0.00833333f : 0.0f;
        f->a[3] = f->a[3] > 0.0f ? f->a[3] - 0.0125f : 0.0f;
        if (t >= 160.0f) f->sub = 3;
      }
      fw_burst_colours(f);
      if (f->frame > 266) f->state = 4;
      break;
    }
    case 4: /* done: again while they repeat */
      if (FW.repeat) fw_init(f), f->prev_frame = 0;
      else FW.done++;
      break;
    }
  }
  /* the booms' loudness by the player's distance from the place: (10000 - d) / 8000, kept to 0.4 .. 1, times 1.3 */
  const float dx = FW.place[0] - car[0], dy = FW.place[1] - car[1], dz = FW.place[2] - car[2];
  float v = (10000.0f - sqrtf(dx * dx + dy * dy + dz * dz)) * 0.000125f;
  FW.vol = (v > 1.0f ? 1.0f : v < 0.4f ? 0.4f : v) * 1.3f;
}

/* ---- the birds: clBirdManager (ctor 0x8615cc8, awake 0x8616e64, update 0x8616f90), misc details 32..64 = birds 0..32. Each flock is a
 * model of camera-facing quads (data/effect/bird_hato.igb, the pigeons, or bird_kamome.igb, the gulls) whose texture flips through its
 * frames (the IGB's texture-matrix sequences, looped). awake: shown at its route's first point, its scale the table's, the leg 0, its step
 * (point 1 - point 0) * 0.01. update, each frame: the step added, the posture (the view's rotation turned back) * S(scale) * T(position);
 * a frame on and the scale less its shrink; past 99 frames the next leg (its step (point k+1 - point k) * 0.01, from where it is), at leg 7
 * the shrink set to the scale / 300; past leg 9 hidden. */
typedef struct {
  int leg, frame; /* (leg -1: not flying) */
  float pos[3], vel[3], scale, shrink;
  float drawn, prev_pos[3], prev_scale; /* (the scale the last posture took; the last step's, for smooth motion) */
} bird;
static bird B[STAGEFX_BIRDS];
static wpk_scene BIRD_TEX;
static int have_birds;
static int ta_hakone; /* (Time Attack on a Hakone course: birds 24..29 fly only past data/orvis.lua's hakone1..6 speeds) */
static float player_kmh, car_vel; /* (car_vel: |SInfoCarEffect +0x30|, the cherry petals' pace) */

static void bird_leg(bird *b, const stagefx_bird *d, int k) {
  for (int j = 0; j < 3; ++j) b->vel[j] = (d->pos[k + 1][j] - d->pos[k][j]) * 0.01f;
}

static void bird_awake(int i) {
  const stagefx_bird *d = &STAGEFX_BIRD[i];
  if (d->points < 2) return; /* (no route in the IGB: marunouchi_birdA01) */
  bird *b = &B[i];
  b->leg = 0, b->frame = 0;
  memcpy(b->pos, d->pos[0], sizeof b->pos);
  bird_leg(b, d, 0);
  b->scale = b->drawn = d->scale, b->shrink = 0.0f;
  memcpy(b->prev_pos, b->pos, sizeof b->pos), b->prev_scale = b->scale;
}

static void bird_step(void) {
  for (int i = 0; i < STAGEFX_BIRDS; ++i) {
    bird *b = &B[i];
    if (b->leg < 0) continue;
    const stagefx_bird *d = &STAGEFX_BIRD[i];
    memcpy(b->prev_pos, b->pos, sizeof b->pos), b->prev_scale = b->drawn;
    for (int j = 0; j < 3; ++j) b->pos[j] += b->vel[j];
    b->drawn = b->scale; /* (the posture takes the scale before this frame's shrink) */
    b->scale -= b->shrink;
    if (++b->frame <= 99) continue;
    b->frame = 0;
    if (++b->leg == 7) b->shrink = b->scale * 0.00333333f;
    if (b->leg + 1 > 10 || b->leg + 1 >= d->points) b->leg = -1; /* (the route's end: hidden) */
    else bird_leg(b, d, b->leg);
  }
}

static void extras_init(const char *data_dir);
static void extras_start(void);
static void extras_step(const float car[3]);
static void meteo_awake(int i);
static int meteo_cur = -1, is_ta, nagoya, ta_id = -1;
static void cherry_step(const float car[3]);
static void cherry_wake(void);
static void cherry_reset(void);
static void cherry_draw(const float *V, render_params *rp, const mat4 *proj);
static void cherry_view(const float *V);
static int orvis_fired, orvis_missed, orvis_hits; /* (the speed cameras: a flash to show; one passed under its speed (clWorkSpace::setTaOrvisAllAwake(false)); flashes this race) */
static unsigned steps; /* (the log's clock: the race's steps, 60 a second) */
static double log_t(void) { return steps / 60.0; }

static int log_on(void) {
  static int on = -1;
  if (on < 0) on = getenv("MT3DX_LOG") != NULL || getenv("MT3DX_STAGEFX_LOG") != NULL;
  return on;
}

void stagefx_init(const char *data_dir) {
  if (inited) return;
  inited = 1;
  int n = 0;
  for (int k = 0; k < STAGEFX_MODELS; ++k) {
    char path[1200];
    snprintf(path, sizeof path, "%s/stagefx/%s.wpk", data_dir, STAGEFX_MODEL[k]);
    have[k] = wpk_load(&MODEL[k], path) == 0;
    n += have[k];
  }
  fprintf(stderr, "stagefx: %d of %d models (planes, trains, airships, boats going by)%s\n", n, STAGEFX_MODELS, n ? "" : ": none, python tools/pipeline.py gen makes them");
  char path[1200];
  snprintf(path, sizeof path, "%s/stagefx/fireworks.wpk", data_dir);
  FW.have_tex = STAGEFX_FW_PARTS > 0 && wpk_load(&FW.tex, path) == 0 && FW.tex.n_tex >= STAGEFX_FW_TEXTURES;
  if (!FW.have_tex) fprintf(stderr, "stagefx: no %s, no fireworks\n", path);
  snprintf(path, sizeof path, "%s/stagefx/%s.wpk", data_dir, STAGEFX_LAMP_MODEL);
  have_lamp = STAGEFX_LAMP_MODEL[0] && wpk_load(&LAMP, path) == 0;
  if (!have_lamp) fprintf(stderr, "stagefx: no %s, no headlights on the oncoming cars\n", path);
  snprintf(path, sizeof path, "%s/stagefx/birds.wpk", data_dir);
  have_birds = STAGEFX_BIRD_PARTS > 0 && wpk_load(&BIRD_TEX, path) == 0 && BIRD_TEX.n_tex >= STAGEFX_BIRD_TEXTURES;
  if (!have_birds) fprintf(stderr, "stagefx: no %s, no birds\n", path);
  extras_init(data_dir);
}

void stagefx_player(float kmh, int ta_course, float vel) {
  player_kmh = kmh;
  car_vel = vel;
  ta_hakone = ta_course == 10 || ta_course == 11 || ta_course == 15; /* (clStageMiscObjectManager's ctor: getTaCourseSelect 10 or 11; 15 the port's Hakone Outbound, issue 73) */
  is_ta = ta_course >= 0;
  ta_id = ta_course;
}

const wpk_scene *stagefx_lamp(int model, int side, const float body[16], float size, float m[16]) {
  if (!have_lamp || size <= 0.0f || model < 0 || model > 3 || side < 0 || side > 1) return NULL;
  /* the posture: makeScale(1.2) * makeScale(4 * size) * makeTranslation(the null) * the car's (row vectors) */
  const float k = 1.2f * 4.0f * size, *p = STAGEFX_LAMP_AT[model][side];
  for (int r = 0; r < 3; ++r)
    for (int j = 0; j < 4; ++j) m[4 * r + j] = body[4 * r + j] * k;
  for (int j = 0; j < 4; ++j) m[12 + j] = p[0] * body[j] + p[1] * body[4 + j] + p[2] * body[8 + j] + body[12 + j];
  return &LAMP;
}

void stagefx_start(int night, int in_nagoya) {
  nagoya = in_nagoya;
  memset(T, 0, sizeof T);
  memset(spent, 0, sizeof spent);
  night_now = night != 0;
  train_on = 0;
  steps = 0;
  fw_start();
  for (int i = 0; i < STAGEFX_BIRDS; ++i) B[i].leg = -1;
  extras_start();
  orvis_fired = orvis_missed = orvis_hits = 0;
}

/* clStageMiscObjectManager::awake: the misc details this port has */
static void wake_misc(int detail) {
  if (detail >= 0 && detail <= 3) { /* the fireworks, at that detail's place */
    memcpy(FW.place, STAGEFX_FIREWORK[detail], sizeof FW.place);
    if (log_on() && !FW.shown) fprintf(stderr, "stagefx: fireworks (detail %d) at %.0f %.0f %.0f (t %.1f s)\n", detail, FW.place[0], FW.place[1], FW.place[2], log_t());
    fw_show(1);
  } else if (detail == 4 || detail == 5) { /* the cherry petals: clStageMiscObjectManager::update runs them from now on (+0x21) */
    cherry_wake();
  } else if (detail >= 12 && detail <= 31) { /* the speed cameras (0x8610363): Time Attack only (not detail 18 on course 12, nor 30 on course
                                               * 1); clOrvis::awakeCheck: data/orvis.lua's orvis<n> km/h or over flashes (clOrvis::awake) */
    const int k = detail - 12;
    if (!is_ta || (ta_id == 12 && detail == 18) || (ta_id == 1 && detail == 30)) return;
    static int test = -1; /* (MT3DX_ORVISTEST=1: every camera flashes, whatever the speed) */
    if (test < 0) test = getenv("MT3DX_ORVISTEST") != NULL;
    if (k < STAGEFX_ORVIS && STAGEFX_ORVIS_KMH[k] >= 0.0f && (STAGEFX_ORVIS_KMH[k] <= player_kmh || test)) {
      orvis_fired = 1, orvis_hits++;
      if (log_on()) fprintf(stderr, "stagefx: speed camera %d flashes at %.0f km/h (its %.0f) (t %.1f s, clock %.2f s)\n", k + 1, player_kmh, STAGEFX_ORVIS_KMH[k], log_t(), (double)clock() / CLOCKS_PER_SEC);
    } else {
      orvis_missed = 1;
      if (log_on()) fprintf(stderr, "stagefx: speed camera %d passed at %.0f km/h (under its %.0f) (t %.1f s)\n", k + 1, player_kmh, k < STAGEFX_ORVIS ? STAGEFX_ORVIS_KMH[k] : 0.0f, log_t());
    }
  } else if (detail >= 6 && detail <= 11) { /* the shooting stars (0x86104c8): Time Attack only, at hakone1..6's speed or over */
    const int k = detail - 6;
    const int test = getenv("MT3DX_ORVISTEST") != NULL; /* (the test switch: whatever the speed) */
    if (is_ta && k < STAGEFX_HAKONE && k < STAGEFX_METEO_AREAS && STAGEFX_HAKONE_KMH[k] >= 0.0f && (STAGEFX_HAKONE_KMH[k] <= player_kmh || test)) meteo_awake(k);
    else if (log_on()) fprintf(stderr, "stagefx: shooting stars %d not shown: %.0f km/h under %.0f, or not a Time Attack (t %.1f s)\n", k, player_kmh, k < STAGEFX_HAKONE ? STAGEFX_HAKONE_KMH[k] : 0.0f, log_t());
  } else if (detail >= 32 && detail <= 64) { /* the birds (0x8610378): on Time Attack's Hakone courses birds 24..29 (details 56..61) fly only
                                               * at the speed camera's speed or over (clBirdManager::awakeCheck: hakone1..6) */
    const int k = detail - 56;
    if (ta_hakone && k >= 0 && k < STAGEFX_HAKONE && !(STAGEFX_HAKONE_KMH[k] >= 0.0f && STAGEFX_HAKONE_KMH[k] <= player_kmh)) return;
    if (log_on()) fprintf(stderr, "stagefx: birds %s fly%s (t %.1f s)\n", STAGEFX_BIRD[detail - 32].route, STAGEFX_BIRD[detail - 32].points < 2 ? ": no route in the IGB, none" : "", log_t());
    bird_awake(detail - 32);
  } else if (detail == 65 || detail == 66) { /* clTrain::awake: shown, once */
    if (log_on() && !train_on) fprintf(stderr, "stagefx: the train stands shown (t %.1f s)\n", log_t());
    train_on = 1;
  }
}

/* the leg from point a's to point a + 1's, frames f each */
static void leg(trace_obj *o, const stagefx_trace *d, int a, int f) {
  const float k = 1.0f / (float)(f > 0 ? f : 1);
  for (int j = 0; j < 3; ++j) {
    o->pos[j] = d->pos[a][j], o->rot[j] = d->rot[a][j];
    o->vel[j] = (d->pos[a + 1][j] - d->pos[a][j]) * k;
    o->drot[j] = (d->rot[a + 1][j] - d->rot[a][j]) * k;
  }
}

static void wake_trace(int detail) {
  for (int i = 0; i < STAGEFX_TRACES; ++i) {
    const stagefx_trace *d = &STAGEFX_TRACE[i];
    if (d->detail != detail) continue;
    trace_obj *o = &T[i];
    if (o->on || d->points < 2) return; /* (already going: the arcade's awake leaves it) */
    o->on = 1, o->leg = 0, o->frame = 0;
    leg(o, d, 0, d->frames / (d->points - 1));
    memcpy(o->prev_pos, o->pos, sizeof o->pos), memcpy(o->prev_rot, o->rot, sizeof o->rot);
    if (log_on()) fprintf(stderr, "stagefx: %s (kind %d) goes by, %d frames (t %.1f s)\n", d->route, d->kind, d->frames, log_t());
    return;
  }
}

void stagefx_step(int running, int area, float odo_mm, const float car[3]) {
  static int last_area = -1;
  steps++;
  if (running && area != last_area && log_on()) fprintf(stderr, "stagefx: area %d at %.0f m (t %.1f s)\n", area, odo_mm / 1000.0f, log_t());
  if (running) last_area = area;
  { /* MT3DX_STAGEFX_PIN=<i> (a test): object i always going, and app.c draws it over the player's car */
    static int pin = -2;
    if (pin == -2) pin = getenv("MT3DX_STAGEFX_PIN") ? atoi(getenv("MT3DX_STAGEFX_PIN")) : -1;
    if (pin >= 0 && pin < STAGEFX_TRACES && !T[pin].on) wake_trace(STAGEFX_TRACE[pin].detail);
  }
  if (running) {
    /* (0x860b055) a fireworks trigger the player has gone past the end of (in its area, woken, the odometer at its end) is made ready
     * again, and the fireworks stop starting new ones (setFireWorkRepeat(false)): those under way finish */
    for (int k = 0; k < STAGEFX_TRIGGERS; ++k) {
      const stagefx_trigger *t = &STAGEFX_TRIGGER[k];
      if (t->misc < 0 || t->misc > 3 || t->area != area || !spent[k] || t->to < 0.0f || odo_mm < t->to * 1000.0f) continue;
      spent[k] = 0;
      if (FW.repeat && log_on()) fprintf(stderr, "stagefx: past the fireworks' stretch, no more (t %.1f s)\n", log_t());
      FW.repeat = 0;
    }
    for (int k = 0; k < STAGEFX_TRIGGERS; ++k) {
      const stagefx_trigger *t = &STAGEFX_TRIGGER[k];
      if (t->area != area) {
        spent[k] = 0;
        continue;
      }
      if (spent[k] || odo_mm < t->from * 1000.0f || (t->to >= 0.0f && odo_mm > t->to * 1000.0f)) continue;
      if (t->day != 2 && t->day != night_now) continue;
      spent[k] = 1;
      if (t->trace >= 0) wake_trace(t->trace);
      if (t->misc >= 0) wake_misc(t->misc);
    }
  }
  { /* MT3DX_STAGEFX_FWTEST=1 (a test): the fireworks woken 300 m ahead of the car (the way it is going) once it is going */
    static float last[3];
    static int test = -1;
    if (test < 0) test = getenv("MT3DX_STAGEFX_FWTEST") != NULL;
    const float dx = car[0] - last[0], dz = car[2] - last[2], d = sqrtf(dx * dx + dz * dz);
    if (test && running && d > 1.0f && d < 100.0f) { /* (kept ahead as it goes) */
      const float p[3] = { car[0] + dx / d * 3000.0f, car[1], car[2] + dz / d * 3000.0f };
      memcpy(FW.place, p, sizeof p);
      if (log_on() && !FW.shown) fprintf(stderr, "stagefx: test fireworks at %.0f %.0f %.0f, the car at %.0f %.0f %.0f (t %.1f s)\n", p[0], p[1], p[2], car[0], car[1], car[2], log_t());
      fw_show(1);
    }
    memcpy(last, car, sizeof last);
  }
  fw_step(car);
  bird_step();
  extras_step(car);
  for (int i = 0; i < STAGEFX_TRACES; ++i) {
    trace_obj *o = &T[i];
    if (!o->on) continue;
    const stagefx_trace *d = &STAGEFX_TRACE[i];
    memcpy(o->prev_pos, o->pos, sizeof o->pos), memcpy(o->prev_rot, o->rot, sizeof o->rot);
    const int f = d->frames / (d->points - 1);
    if (++o->frame < f) {
      for (int j = 0; j < 3; ++j) o->pos[j] += o->vel[j], o->rot[j] += o->drot[j];
    } else if (++o->leg >= d->points - 1) {
      o->on = 0; /* (the route's end: hidden) */
    } else {
      leg(o, d, o->leg, f);
      o->frame = 0;
      memcpy(o->prev_pos, o->pos, sizeof o->pos), memcpy(o->prev_rot, o->rot, sizeof o->rot); /* (a new leg starts where the last ended: no blend across) */
    }
  }
}

int stagefx_count(void) { return STAGEFX_TRACES + 1; }

int stagefx_shown(int i, float t, float m[16], const wpk_scene **model) {
  if (i == STAGEFX_TRACES) { /* clTrain's: the IGB's own place */
    const int k = STAGEFX_TRAIN_MODEL[night_now];
    if (!train_on || k < 0 || k >= STAGEFX_MODELS || !have[k]) return 0;
    memset(m, 0, 16 * sizeof *m);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    *model = &MODEL[k];
    return 1;
  }
  if (i < 0 || i >= STAGEFX_TRACES || !T[i].on) return 0;
  const stagefx_trace *d = &STAGEFX_TRACE[i];
  const int k = d->model[night_now];
  if (k < 0 || k >= STAGEFX_MODELS || !have[k]) return 0;
  const trace_obj *o = &T[i];
  float p[3], r[3];
  for (int j = 0; j < 3; ++j) p[j] = o->prev_pos[j] + (o->pos[j] - o->prev_pos[j]) * t, r[j] = o->prev_rot[j] + (o->rot[j] - o->prev_rot[j]) * t;
  /* igMatrix44f::setRotationRadians (0x8c169c0), as stored: rows [cy cz, cy sz, -sy], [sx sy cz - cx sz, sx sy sz + cx cz, sx cy],
   * [cx sy cz + sx sz, cx sy sz - sx cz, cx cy]; then the scale, the translation in the last row */
  const float deg = 3.14159265f / 180.0f;
  const float sx = sinf(r[0] * deg), cx = cosf(r[0] * deg), sy = sinf(r[1] * deg), cy = cosf(r[1] * deg), sz = sinf(r[2] * deg), cz = cosf(r[2] * deg);
  const float s = d->scale;
  m[0] = cy * cz * s, m[1] = cy * sz * s, m[2] = -sy * s, m[3] = 0.0f;
  m[4] = (sx * sy * cz - cx * sz) * s, m[5] = (sx * sy * sz + cx * cz) * s, m[6] = sx * cy * s, m[7] = 0.0f;
  m[8] = (cx * sy * cz + sx * sz) * s, m[9] = (cx * sy * sz - sx * cz) * s, m[10] = cx * cy * s, m[11] = 0.0f;
  m[12] = p[0], m[13] = p[1], m[14] = p[2], m[15] = 1.0f;
  *model = &MODEL[k];
  return 1;
}

/* the fireworks as the arcade's update leaves their models (0x860edb5 on): each one's posture the camera's turn (the view's rotation
 * turned back: the quads face the camera) at the place plus its offset, the trail (state 2) 2 times its size and 70 down at its frame,
 * else the burst its scale and 500 up at its frame; drawn SRC_ALPHA, ONE with its colour nodes' colours. In the view's space that is
 * the place's point plus the part's corners times the scale. */
#define FW_QUADS_MAX (FW_N * 32)
static render_vertex fw_v[STAGEFX_FW_TEXTURES > 0 ? STAGEFX_FW_TEXTURES : 1][4 * FW_QUADS_MAX];

static uint8_t fw_byte(float x) { return (uint8_t)(x <= 0.0f ? 0 : x >= 1.0f ? 255 : x * 255.0f + 0.5f); }

void stagefx_draw_fireworks(const mat4 *proj, const mat4 *view, float t, render_params *rp) {
  if (!FW.have_tex || !FW.shown || getenv("MT3DX_NO_FIREWORKS")) return;
  const float *V = view->m;
  int n[STAGEFX_FW_TEXTURES > 0 ? STAGEFX_FW_TEXTURES : 1] = { 0 };
  for (int i = 0; i < FW_N; ++i) {
    const firework *f = &FW.f[i];
    const int trail = f->state == 2;
    if (trail ? !f->shown_trail : (!f->shown_burst || f->scale == 0.0f)) continue;
    const float s = trail ? 2.0f : f->scale;
    const float at[3] = { FW.place[0] + f->off[0], FW.place[1] + f->off[1] + (trail ? -70.0f : 500.0f), FW.place[2] + f->off[2] };
    float c[3];
    for (int j = 0; j < 3; ++j) c[j] = V[j] * at[0] + V[4 + j] * at[1] + V[8 + j] * at[2] + V[12 + j];
    const int model = trail ? 1 : 0, frames = trail ? STAGEFX_FW_FRAMES1 : STAGEFX_FW_FRAMES0;
    const int fr = f->frame < 0 ? 0 : f->frame >= frames ? frames - 1 : f->frame;
    const int fp = f->prev_frame < 0 || f->prev_frame >= frames ? fr : f->prev_frame;
    int part_in_model = 0;
    for (int p = 0; p < STAGEFX_FW_PARTS; ++p) {
      const stagefx_fwpart *pt = &STAGEFX_FWPART[p];
      if (pt->model != model) continue;
      const int k = part_in_model++;
      const float *col = trail ? f->trail_col[pt->group < 7 ? pt->group : 0] : f->burst_col[pt->group < 4 ? pt->group : 0];
      if (col[3] <= 0.0f || pt->tex >= STAGEFX_FW_TEXTURES) continue;
      const float *m1 = model ? STAGEFX_FWMAT1[k][fr] : STAGEFX_FWMAT0[k][fr], *m0 = model ? STAGEFX_FWMAT1[k][fp] : STAGEFX_FWMAT0[k][fp];
      float m[12];
      for (int j = 0; j < 12; ++j) m[j] = m0[j] + (m1[j] - m0[j]) * t; /* (smooth motion: the frame before to this one) */
      const uint8_t rgba[4] = { fw_byte(col[0]), fw_byte(col[1]), fw_byte(col[2]), fw_byte(col[3]) };
      for (int q = 0; q < pt->n && n[pt->tex] < FW_QUADS_MAX; ++q) {
        const stagefx_fwtri *tri = &STAGEFX_FWTRI[pt->first + q];
        render_vertex *v = fw_v[pt->tex] + 4 * n[pt->tex]++;
        for (int e = 0; e < 4; ++e) {
          const float *src = tri->v[e < 3 ? e : 2]; /* (the triangle as a quad, its last corner twice) */
          for (int j = 0; j < 3; ++j) v[e].pos[j] = c[j] + s * (src[0] * m[j] + src[1] * m[3 + j] + src[2] * m[6 + j] + m[9 + j]);
          v[e].uv[0] = src[3], v[e].uv[1] = src[4];
          memcpy(v[e].rgba, rgba, 4);
        }
      }
    }
  }
  if (log_on()) { /* (every 2 s: what is drawn) */
    static int calls;
    if (calls++ % 240 == 0) {
      fprintf(stderr, "stagefx: fireworks drawn %d %d %d quads; states", n[0], STAGEFX_FW_TEXTURES > 1 ? n[1] : 0, STAGEFX_FW_TEXTURES > 2 ? n[2] : 0);
      for (int i = 0; i < FW_N; ++i) fprintf(stderr, " %d/%d", FW.f[i].state, FW.f[i].frame);
      fprintf(stderr, "\n");
    }
  }
  for (int k = 0; k < STAGEFX_FW_TEXTURES; ++k)
    if (n[k]) render_sprites(proj, fw_v[k], n[k], FW.tex.textures[k], rp);
}

/* the birds as clBirdManager::update leaves their models: the posture the view's rotation turned back (the quads face the camera) * S(scale)
 * * T(position), linked to the sky's view (1); drawn SRC_ALPHA, ONE_MINUS_SRC_ALPHA with the IGB's colour (0.8 grey), unlit, no depth
 * write. Each part's texture offset is its flipbook's frame (the race's frames, looped over the sequence's length). */
#define BIRD_QUADS_MAX (STAGEFX_BIRDS * 16)
static render_vertex bird_v[STAGEFX_BIRD_TEXTURES > 0 ? STAGEFX_BIRD_TEXTURES : 1][4 * BIRD_QUADS_MAX];

void stagefx_draw_birds(const mat4 *proj, const mat4 *view, float t, render_params *rp) {
  if (!have_birds) return;
  const float *V = view->m;
  int n[STAGEFX_BIRD_TEXTURES > 0 ? STAGEFX_BIRD_TEXTURES : 1] = { 0 };
  for (int i = 0; i < STAGEFX_BIRDS; ++i) {
    const bird *b = &B[i];
    if (b->leg < 0) continue;
    const int model = STAGEFX_BIRD[i].model;
    float at[3];
    for (int j = 0; j < 3; ++j) at[j] = b->prev_pos[j] + (b->pos[j] - b->prev_pos[j]) * t;
    /* bird_kamome.igb's gulls hang under a transform (kamome01) that scales them by 0.1, which tools/stage/pack_stagefx.py's quads leave out (it keeps a
     * part's texture transforms only): drawn without it a flock was ten times the size, its birds the size of a truck (issue 75). The pigeons have none. */
    static const float MODEL_SCALE[2] = { 1.0f, 0.1f };
    const float s = (b->prev_scale + (b->drawn - b->prev_scale) * t) * MODEL_SCALE[model > 0 && model < 2 ? model : 0];
    float c[3];
    for (int j = 0; j < 3; ++j) c[j] = V[j] * at[0] + V[4 + j] * at[1] + V[8 + j] * at[2] + V[12 + j];
    for (int p = 0; p < STAGEFX_BIRD_PARTS; ++p) {
      const stagefx_birdpart *pt = &STAGEFX_BIRDPART[p];
      if (pt->model != model || pt->tex >= STAGEFX_BIRD_TEXTURES) continue;
      const float *off = STAGEFX_BIRDUV[pt->off + (int)(steps % (pt->frames ? pt->frames : 1))];
      for (int q = 0; q < pt->n && n[pt->tex] < BIRD_QUADS_MAX; ++q) {
        const stagefx_fwtri *tri = &STAGEFX_BIRDTRI[pt->first + q];
        float du = off[0], dv = off[1]; /* (the texture repeats: the triangle kept within 0..1) */
        float mu = 1e9f, mv = 1e9f;
        for (int e = 0; e < 3; ++e) mu = fminf(mu, tri->v[e][3] + du), mv = fminf(mv, tri->v[e][4] + dv);
        du -= floorf(mu + 1e-4f), dv -= floorf(mv + 1e-4f);
        render_vertex *v = bird_v[pt->tex] + 4 * n[pt->tex]++;
        for (int e = 0; e < 4; ++e) {
          const float *src = tri->v[e < 3 ? e : 2];
          for (int j = 0; j < 3; ++j) v[e].pos[j] = c[j] + s * src[j];
          v[e].uv[0] = src[3] + du, v[e].uv[1] = src[4] + dv;
          v[e].rgba[0] = v[e].rgba[1] = v[e].rgba[2] = 204, v[e].rgba[3] = 255;
        }
      }
    }
  }
  for (int k = 0; k < STAGEFX_BIRD_TEXTURES; ++k)
    if (n[k]) render_sprites_over(proj, bird_v[k], n[k], BIRD_TEX.textures[k], rp);
}

/* ---- the factory smoke (clFactorySmokeManager, ctor 0x8617e44, update 0x8618a24): 16 plumes of data/effect/factory_smoke.igb, always
 * there, each at its place (factory_smoke_position.igb's transform, the translation alone) turned by its yaw, one of three variants
 * (rand() % 3, srand of the clock at the race's start) at the variant's scale: the posture T(place) * R_y(yaw) * S(scale). The planes'
 * texture scrolls (their texture-matrix sequences, looped); view 2's: fogged; SRC_ALPHA, ONE_MINUS_SRC_ALPHA, the vertices' alpha. */
static unsigned char smoke_var[STAGEFX_SMOKES > 0 ? STAGEFX_SMOKES : 1];
static wpk_scene SMOKE_TEX, METEO_TEX, BB_TEX, CHERRY_TEX;
static int have_smoke, have_meteo, have_bb, have_cherry;
/* ---- the shooting stars (clMeteoManager, ctor 0x86207d8, awake 0x862068c, update 0x86206fc): Time Attack on Hakone only (misc details
 * 6..11 = areas 0..5, at data/orvis.lua's hakone1..6 speeds or over); an area shown runs its frames at setAnimFrame(frame * 10 ms), then is
 * hidden; a new one hides the last */
static int meteo_frame;
/* ---- the Nagoya billboard (clDrillerBillboardManager, ctor 0x8622508 (getAreaId 4: Nagoya), update 0x862275c): the logo always, and one
 * of four signs by the player's distance (x, z) from (5800, -9600): (d - 480) / 350, whole, kept to 0..3 */
static int bb_sign;
static float smoke_test[3]; /* (MT3DX_SMOKETEST=1: plume 0 kept 300 m ahead of the car, on the ground) */
static int smoke_test_on;

static void extras_init(const char *data_dir) {
  char path[1200];
  snprintf(path, sizeof path, "%s/stagefx/smoke.wpk", data_dir);
  have_smoke = STAGEFX_SMOKE_PARTS > 0 && wpk_load(&SMOKE_TEX, path) == 0 && SMOKE_TEX.n_tex >= STAGEFX_SMOKE_TEXTURES;
  snprintf(path, sizeof path, "%s/stagefx/meteo.wpk", data_dir);
  have_meteo = STAGEFX_METEO_PARTS > 0 && wpk_load(&METEO_TEX, path) == 0 && METEO_TEX.n_tex >= STAGEFX_METEO_TEXTURES;
  snprintf(path, sizeof path, "%s/stagefx/cherry.wpk", data_dir);
  have_cherry = STAGEFX_CHERRY_TRIS > 0 && wpk_load(&CHERRY_TEX, path) == 0 && CHERRY_TEX.n_tex >= 1;
  snprintf(path, sizeof path, "%s/stagefx/billboard.wpk", data_dir);
  have_bb = STAGEFX_BB_PARTS > 0 && wpk_load(&BB_TEX, path) == 0 && BB_TEX.n_tex >= STAGEFX_BB_TEXTURES;
  if (!have_smoke || !have_meteo || !have_bb)
    fprintf(stderr, "stagefx: missing %s%s%s(python tools/pipeline.py gen makes them)\n", have_smoke ? "" : "smoke.wpk ", have_meteo ? "" : "meteo.wpk ",
            have_bb ? "" : "billboard.wpk ");
}

static void extras_start(void) {
  srand((unsigned)time(NULL));
  for (int i = 0; i < STAGEFX_SMOKES; ++i) smoke_var[i] = (unsigned char)(rand() % 3);
  meteo_cur = -1, meteo_frame = 0;
  bb_sign = 0;
  cherry_reset();
}

static void meteo_awake(int i) {
  meteo_frame = 0, meteo_cur = i;
  if (log_on()) fprintf(stderr, "stagefx: shooting stars, area %d (t %.1f s)\n", i, log_t());
}

static void extras_step(const float car[3]) {
  cherry_step(car);
  if (meteo_cur >= 0 && ++meteo_frame >= STAGEFX_METEO_AREA_FRAMES[meteo_cur]) meteo_cur = -1, meteo_frame = 0;
  const float dx = 5800.0f - car[0], dz = -9600.0f - car[2], f = sqrtf(dx * dx + dz * dz) - 480.0f;
  const int k = f >= 0.0f ? (int)(f * 0.0028571428f) : 0;
  if (nagoya && log_on() && (k > 3 ? 3 : k) != bb_sign) fprintf(stderr, "stagefx: the billboard's sign %d (t %.1f s)\n", k > 3 ? 3 : k, log_t());
  bb_sign = k > 3 ? 3 : k;
  { /* the test switch MT3DX_SMOKETEST=1 (also MT3DX_BBTEST=1: the billboard the same, Nagoya or not) */
    static float last[3];
    static int test = -1;
    if (test < 0) test = getenv("MT3DX_SMOKETEST") != NULL;
    const float mx = car[0] - last[0], mz = car[2] - last[2], d = sqrtf(mx * mx + mz * mz);
    if (test && d > 1.0f && d < 100.0f) smoke_test_on = 1, smoke_test[0] = car[0] + mx / d * 3000.0f, smoke_test[1] = car[1], smoke_test[2] = car[2] + mz / d * 3000.0f;
    memcpy(last, car, sizeof last);
  }
  if (log_on() && steps % 300 == 0) { /* (every 5 s: the nearest plume) */
    float best = 1e30f;
    int bi = 0;
    for (int i = 0; i < STAGEFX_SMOKES; ++i) {
      const float *p = STAGEFX_SMOKE[i].pos, ex = p[0] - car[0], ez = p[2] - car[2], d = ex * ex + ez * ez;
      if (d < best) best = d, bi = i;
    }
    fprintf(stderr, "stagefx: the nearest smoke %s %.0f away; the car at %.0f %.0f %.0f (t %.1f s)\n", STAGEFX_SMOKE[bi].name, sqrtf(best), car[0], car[1], car[2], log_t());
  }
}

#define EXTRA_QUADS 2048
static render_vertex extra_v[EXTRA_QUADS * 4];

/* a triangle (x y z u v r g b a) as a quad (its last corner twice): m (rows x y z t) to the world, V to the view */
static void put_tri(render_vertex *v, const float (*c)[9], const float m[12], const float *V, float du, float dv) {
  for (int e = 0; e < 4; ++e) {
    const float *s = c[e < 3 ? e : 2];
    float w[3];
    for (int j = 0; j < 3; ++j) w[j] = s[0] * m[j] + s[1] * m[3 + j] + s[2] * m[6 + j] + m[9 + j];
    for (int j = 0; j < 3; ++j) v[e].pos[j] = V[j] * w[0] + V[4 + j] * w[1] + V[8 + j] * w[2] + V[12 + j];
    v[e].uv[0] = s[3] + du, v[e].uv[1] = s[4] + dv;
    for (int j = 0; j < 4; ++j) {
      const float x = s[5 + j] * 255.0f + 0.5f;
      v[e].rgba[j] = (uint8_t)(x <= 0.0f ? 0 : x >= 255.0f ? 255 : x);
    }
  }
}

void stagefx_draw_world(const mat4 *proj, const mat4 *view, render_params *rp) {
  const float *V = view->m;
  cherry_view(V);
  cherry_draw(V, rp, proj);
  const float tsec = (float)steps / 60.0f;
  if (have_smoke && !getenv("MT3DX_NO_SMOKE")) {
    for (int tex = 0; tex < STAGEFX_SMOKE_TEXTURES; ++tex) {
      int n = 0;
      for (int i = 0; i < STAGEFX_SMOKES; ++i) {
        const int var = smoke_var[i];
        const float *p = i == 0 && smoke_test_on ? smoke_test : STAGEFX_SMOKE[i].pos;
        if (V[2] * p[0] + V[6] * p[1] + V[10] * p[2] + V[14] < -40000.0f) continue; /* (far behind the fog: not sent) */
        const float s = STAGEFX_SMOKE_SCALE[var], a = STAGEFX_SMOKE[i].yaw * 0.0174533f, c = cosf(a), sn = sinf(a);
        /* R_y in igMatrix44f's rows ([c 0 -s], [0 1 0], [s 0 c]), times the scale, then the place */
        const float m[12] = { c * s, 0.0f, -sn * s, 0.0f, s, 0.0f, sn * s, 0.0f, c * s, p[0], p[1], p[2] };
        for (int k = 0; k < STAGEFX_SMOKE_PARTS; ++k) {
          const stagefx_smokepart *pt = &STAGEFX_SMOKEPART[k];
          if (pt->var != var || pt->tex != tex) continue;
          const float ph = pt->dur > 0.0f ? fmodf(tsec, pt->dur) / pt->dur : 0.0f;
          const float du = pt->off0[0] + (pt->off1[0] - pt->off0[0]) * ph, dv = pt->off0[1] + (pt->off1[1] - pt->off0[1]) * ph;
          for (int q = 0; q < pt->n && n < EXTRA_QUADS; ++q) put_tri(extra_v + 4 * n++, STAGEFX_SMOKETRI[pt->first + q].v, m, V, du, dv);
        }
      }
      if (n) render_sprites_over_fogged(proj, extra_v, n, SMOKE_TEX.textures[tex], rp);
    }
  }
  if (have_bb && nagoya) {
    static const float I[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
    for (int tex = 0; tex < STAGEFX_BB_TEXTURES; ++tex) {
      int n = 0;
      for (int k = 0; k < STAGEFX_BB_PARTS; ++k) {
        const stagefx_bbpart *pt = &STAGEFX_BBPART[k];
        if (pt->tex != tex || (pt->sign >= 0 && pt->sign != bb_sign)) continue;
        for (int q = 0; q < pt->n && n < EXTRA_QUADS; ++q) put_tri(extra_v + 4 * n++, STAGEFX_BBTRI[pt->first + q].v, I, V, 0.0f, 0.0f);
      }
      /* (no blend in the IGB: its colours' alpha is 1; view 2 by day (fogged), its own unfogged view (0x20) at night) */
      if (n) {
        if (night_now) render_sprites_over(proj, extra_v, n, BB_TEX.textures[tex], rp);
        else render_sprites_over_fogged(proj, extra_v, n, BB_TEX.textures[tex], rp);
      }
    }
  }
}

int stagefx_orvis_fired(void) {
  const int f = orvis_fired;
  orvis_fired = 0;
  return f;
}

/* ---- the cherry petals (clCherryblossumManager, init 0x861a978, update 0x861c968; clStageMiscObjectManager::update calls it once misc
 * detail 4 or 5 has woken it: the C1's stretches): 6 petals in front of the camera ("screen": s_cherry1..6) and 55 falling down ahead
 * ("space": cherry1..55), each data/effect/Cherry.igb's one quad turned about its own axis. The init's (80, 90, 90, -8400, -26000, -12600,
 * -26800): the height 80 - 10, the zone 8400 < |x| < 12600, 26000 < |z| < 26800 (the camera point: the car's place, 15 up). In the zone
 * they start (and start again as they end); out of it they fall out and stay ended, and once all have ended (with the screen's on) they
 * are hidden and wait for the zone. The car's speed (SInfoCarEffect's velocity, |v|) sets their pace t and size. rand() is the C one. */
#define CH_SCREEN 6
#define CH_SPACE 55
typedef struct {
  int st, delay, placed;
  float base[3], off[3], v[3], axis[3], w, ang, life;
  float m[12]; /* (its matrix as last set: rows x y z t) */
} petal;
static struct {
  int on, state, active, screen_set;
  float a; /* (the colour node's alpha: setColor(1, 1, 1, a)) */
  petal p[CH_SCREEN + CH_SPACE];
} CH;
static float ch_view8, ch_view10; /* (getView(1)'s view matrix, its elements 8 and 10: the last frame drawn's) */

static void ch_axis(petal *q) {
  for (int j = 0; j < 3; ++j) q->axis[j] = (float)(rand() % 10) * 0.1f;
  if (q->axis[0] * q->axis[0] + q->axis[1] * q->axis[1] + q->axis[2] * q->axis[2] < 1e-4f) q->axis[0] = 1.0f, q->axis[1] = q->axis[2] = 0.0f;
}

/* set_initdate_screen (0x8619f4c) */
static void ch_init_screen(petal *q, const float C[3]) {
  memset(q->off, 0, sizeof q->off);
  q->base[0] = C[0] + 200.0f * ch_view8, q->base[1] = C[1] + 10.0f, q->base[2] = C[2] + (float)(rand() % 100) - 50.0f;
  q->life = 1.0f;
  q->delay = rand() % 15;
  q->v[0] = ch_view8 * (float)(rand() % 8 + 1) * -0.05f;
  q->v[2] = ch_view10 * (float)(rand() % 8 + 1) * 0.05f;
  q->v[1] = (float)(rand() % 10) * 0.2f + 0.05f;
  ch_axis(q);
  q->w = (float)(rand() % 20) * 0.1f;
  q->ang = (float)(rand() % 180);
  (void)(rand() % 240); /* (+0x1c, never read) */
  q->st = 0, q->placed = 0;
}

/* set_initdate_space (0x861a5c0) */
static void ch_init_space(petal *q, const float C[3], int n, float h) {
  if (n < 1) n = 1;
  memset(q->off, 0, sizeof q->off);
  q->base[0] = C[0] + (float)(rand() % n) * ch_view8 + 5.0f * ch_view8 + (float)(rand() % 50) - 100.0f;
  const int hy = (int)(h + C[1]);
  q->base[1] = (float)(hy > 0 ? rand() % hy : 0);
  q->base[2] = C[2] + (float)(-5 - rand() % n) * ch_view10 + (float)(rand() % 50) - 100.0f;
  q->delay = rand() % 30;
  ch_axis(q);
  q->w = (float)(rand() % 20) * 0.1f;
  q->ang = (float)(rand() % 180);
  q->st = 0, q->placed = 0;
}

/* the matrix R(angle about its axis) * S(s), its translation base + off */
static void ch_matrix(petal *q, float s) {
  const float l = sqrtf(q->axis[0] * q->axis[0] + q->axis[1] * q->axis[1] + q->axis[2] * q->axis[2]);
  const float x = q->axis[0] / l, y = q->axis[1] / l, z = q->axis[2] / l, a = q->ang * 0.0174533f, c = cosf(a), sn = sinf(a), t = 1.0f - c;
  const float R[9] = { t * x * x + c, t * x * y + sn * z, t * x * z - sn * y, t * x * y - sn * z, t * y * y + c, t * y * z + sn * x,
                       t * x * z + sn * y, t * y * z - sn * x, t * z * z + c };
  for (int k = 0; k < 9; ++k) q->m[k] = R[k] * s;
  for (int j = 0; j < 3; ++j) q->m[9 + j] = q->base[j] + q->off[j];
  q->placed = 1;
}

static void cherry_step(const float car[3]) {
  if (!CH.on) return;
  const float C[3] = { car[0], car[1] + 15.0f, car[2] }, H = 70.0f;
  const int in_zone = fabsf(C[0]) > 8400.0f && fabsf(C[0]) < 12600.0f && fabsf(C[2]) > 26000.0f && fabsf(C[2]) < 26800.0f;
  if (CH.state == 1) {
    if (!in_zone) return;
    for (int i = 0; i < CH_SCREEN; ++i) ch_init_screen(&CH.p[i], C);
    for (int i = 0; i < CH_SPACE; ++i) ch_init_space(&CH.p[CH_SCREEN + i], C, 400, H);
    CH.active = 1, CH.state = 2;
    if (log_on()) fprintf(stderr, "stagefx: cherry petals (t %.1f s)\n", log_t());
    return;
  }
  if (CH.state == 3) {
    CH.a = 0.0f, CH.active = 0, CH.state = 1;
    for (int i = 0; i < CH_SCREEN + CH_SPACE; ++i) CH.p[i].placed = 0; /* (setColor(0, 0, 0, 0): not seen) */
    return;
  }
  if (!CH.active) return;
  const float k = car_vel * 0.06f;
  float t;
  int screen;
  if (k >= 2200.0f) t = 1.8f, screen = 1;
  else if (k > 500.0f) t = car_vel * 6e-5f, screen = 1, CH.screen_set = 1;
  else {
    t = 0.6f, screen = 0;
    if (CH.screen_set) {
      for (int i = 0; i < CH_SCREEN; ++i) CH.p[i].placed = 0; /* (their matrices made the identity) */
      CH.screen_set = 0;
    }
  }
  if (CH.a < 1.0f) CH.a = fminf(CH.a + 0.01f, 1.0f);
  int screen_done = 0, space_done;
  if (screen) {
    const float s = t >= 1.0f ? 0.33f : t > 0.61f ? 0.1f * t + 0.22f : 0.24f;
    int dead = 0;
    for (int i = 0; i < CH_SCREEN; ++i) {
      petal *q = &CH.p[i];
      switch (q->st) {
      case 0: if (in_zone) ch_init_screen(q, C), q->st = 1; break;
      case 1: if (--q->delay < 0) q->delay = 0, q->st = 2; break;
      case 2:
        q->off[0] += t * q->v[0] * 0.1f, q->off[2] += t * q->v[2] * 0.1f, q->off[1] += t * q->v[1] * 0.2f;
        if ((q->ang += q->w) >= 360.0f) q->ang = 0.0f;
        q->life -= 0.01f;
        ch_matrix(q, s);
        if (fabsf(q->off[1]) > 100.0f || q->life <= 0.0f) q->st = 3;
        break;
      case 3: if (in_zone) q->st = 0; else dead++; break;
      }
    }
    screen_done = dead > 5;
  }
  {
    const float s = t >= 1.0f ? 0.33f : t > 0.61f ? 0.1f * t + 0.22f : 0.22f;
    const int n580 = (int)(t * 580.0f), n400 = (int)(t * 400.0f);
    const float R = 600.0f * t;
    int dead = 0;
    for (int i = 0; i < CH_SPACE; ++i) {
      petal *q = &CH.p[CH_SCREEN + i];
      switch (q->st) {
      case 0: if (in_zone) ch_init_space(q, C, n400, H), q->st = 1; break;
      case 1: {
        if (--q->delay > 0) break;
        q->delay = 0;
        const int n = n580 > 0 ? n580 : 1;
        q->base[0] = C[0] + (float)(rand() % n) * ch_view8 + 5.0f * ch_view8 + (float)(rand() % 50) - 100.0f;
        q->base[1] = C[1] + H - 20.0f;
        q->base[2] = C[2] + (float)(-5 - rand() % n) * ch_view10 + (float)(rand() % 50) - 100.0f;
        q->st = 2;
        break;
      }
      case 2:
        (void)(rand() % 45); /* (its phase, never read) */
        q->off[0] += cosf(0.0174533f) * t * 0.7f, q->off[1] += -0.5f * t, q->off[2] += sinf(0.5235987f) * t * 0.7f; /* (a steady wind) */
        if ((q->ang += 5.0f) >= 360.0f) q->ang = 0.0f;
        ch_matrix(q, s);
        if (fabsf(q->base[0]) + R < fabsf(C[0]) || fabsf(q->base[0]) - R > fabsf(C[0]) || fabsf(q->base[2]) + R < fabsf(C[2]) ||
            fabsf(q->base[2]) - R > fabsf(C[2]) || q->off[1] + q->base[1] < C[1] - 20.0f)
          q->st = 3;
        break;
      case 3: if (in_zone) q->st = 0; else dead++; break;
      }
    }
    space_done = dead > 54;
  }
  if (screen_done && space_done) CH.state = 3;
  if (log_on() && steps % 300 == 0) { /* (every 5 s: how many are shown, and the nearest) */
    int placed = 0;
    float best = 1e30f, at[3] = { 0, 0, 0 };
    for (int i = 0; i < CH_SCREEN + CH_SPACE; ++i) {
      const petal *q = &CH.p[i];
      if (!q->placed) continue;
      placed++;
      const float d[3] = { q->m[9] - C[0], q->m[10] - C[1], q->m[11] - C[2] }, dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
      if (dd < best) best = dd, memcpy(at, d, sizeof at);
    }
    fprintf(stderr, "stagefx: petals %d shown, t %.2f, alpha %.2f, in the zone %d; the nearest %.0f %.0f %.0f from the camera point; view 8 %.2f 10 %.2f\n",
            placed, (double)t, (double)CH.a, in_zone, at[0], at[1], at[2], ch_view8, ch_view10);
  }
}

static void cherry_draw(const float *V, render_params *rp, const mat4 *proj) {
  if (!CH.on || !have_cherry || CH.a <= 0.0f || STAGEFX_CHERRY_TRIS == 0) return;
  int n = 0;
  for (int i = 0; i < CH_SCREEN + CH_SPACE && n + STAGEFX_CHERRY_TRIS <= EXTRA_QUADS; ++i) {
    const petal *q = &CH.p[i];
    if (!q->placed) continue;
    for (int k = 0; k < STAGEFX_CHERRY_TRIS; ++k) {
      render_vertex *v = extra_v + 4 * n++;
      put_tri(v, STAGEFX_CHERRYTRI[k].v, q->m, V, 0.0f, 0.0f);
      for (int e = 0; e < 4; ++e) v[e].rgba[3] = (uint8_t)(v[e].rgba[3] * CH.a); /* (setColor(1, 1, 1, a)) */
    }
  }
  if (n) render_sprites_over(proj, extra_v, n, CHERRY_TEX.textures[0], rp);
}

static void cherry_view(const float *V) { ch_view8 = V[8], ch_view10 = V[10]; }
static void cherry_wake(void) {
  if (!CH.on && log_on()) fprintf(stderr, "stagefx: the cherry petals wait for their zone (t %.1f s)\n", log_t());
  CH.on = 1;
}
static void cherry_reset(void) {
  memset(&CH, 0, sizeof CH);
  CH.state = 1;
}

void stagefx_draw_sky(const mat4 *proj, const mat4 *view, float t, render_params *rp) {
  const float *V = view->m;
  if (have_meteo && meteo_cur >= 0) {
    const int fr = meteo_frame < STAGEFX_METEO_FRAMES ? meteo_frame : STAGEFX_METEO_FRAMES - 1;
    for (int pass = 0; pass < 2; ++pass) { /* (the added ones (dst ONE), then those blended over) */
      int n = 0, tex = 0;
      for (int k = 0; k < STAGEFX_METEO_PARTS; ++k) {
        const stagefx_meteopart *pt = &STAGEFX_METEOPART[k];
        if (pt->area != meteo_cur || (pt->dst == 1) != (pass == 0)) continue;
        const float *o = STAGEFX_METEOMAT[k][fr], *P = pt->parent;
        float m[12]; /* (its own, then its parents': row vectors) */
        for (int r = 0; r < 4; ++r)
          for (int j = 0; j < 3; ++j) m[3 * r + j] = o[3 * r] * P[j] + o[3 * r + 1] * P[3 + j] + o[3 * r + 2] * P[6 + j] + (r == 3 ? P[9 + j] : 0.0f);
        tex = pt->tex;
        for (int q = 0; q < pt->n && n < EXTRA_QUADS; ++q) put_tri(extra_v + 4 * n++, STAGEFX_METEOTRI[pt->first + q].v, m, V, 0.0f, 0.0f);
      }
      if (n && tex < STAGEFX_METEO_TEXTURES) {
        if (pass == 0) render_sprites(proj, extra_v, n, METEO_TEX.textures[tex], rp);
        else render_sprites_over(proj, extra_v, n, METEO_TEX.textures[tex], rp);
      }
    }
  }
  stagefx_draw_birds(proj, view, t, rp);
}
