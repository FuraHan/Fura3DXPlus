#ifndef OWNGEARS_H
#define OWNGEARS_H
/* A modded car's own number of gears, 1 to 10, on the arcade's gearbox (CTransmission), for src/car.c only.
 *
 * The arcade's gear table has room for 6, but its gearbox only ever reads the ratio of the gear that is in. So the real gear is kept here, and its ratio
 * is put into the table's 5th or 6th place, whichever is free: moving from one to the other is a shift like any other, with the arcade's own clutch
 * and pause. When the automatic shifts is decided here, by the arcade's rule (InitATSpeed 0x89d1140, Drive 0x89d1b90).
 *
 * Fair by the arcade's own rule: its boxes of 4, 5 and 6 gears share their first and last ratio, only the steps between differ. The own gears spread
 * along the same curve (one gear: the last one), and the engine is scaled at every speed so that the gear the automatic would have in pulls as hard as
 * the stock box's there. A wrong gear costs speed as it always does. */
#define OG_MAX 10
#define OG_PLACE 5 /* the table's first place in use: the 5th and the 6th */
#define T_ENG 0x00u    /* SEngineData*: the torque curve's floats, their number +0x84, its scale +0x88, the rev limit +0x8c */
#define T_RAD 0x08u    /* the engine's rad/s, and the last step's */
#define T_WHEEL 0x10u  /* the wheel's data: its radius (mm) */
#define T_SPIN 0x20u   /* the wheel's rad/s */
#define T_TABLE 0x28u  /* SGearData*: six ratios, their number +0x18, the final +0x1c, the automatic's shift points +0x24 (up) and +0x28 (down) */
#define T_AUTO 0x34u
#define T_STATE 0x38u  /* 4: the clutch is in */
#define T_GEAR 0x3cu   /* the gear, and the last step's */
#define T_UP 0x44u     /* the speeds (mm/s) the automatic shifts up at, 1st first; then down (+0x5c) */
#define T_DOWN 0x5cu

typedef struct {
  int n;               /* the gears; 0: the arcade's box, nothing here is used */
  float r[OG_MAX + 1], up[OG_MAX + 1], down[OG_MAX + 1]; /* by gear, 1 the first */
} og_box;

typedef struct {
  og_box own, base;
  int place, in[2];      /* which of the two places the lever is on, the real gear in each */
  int ref_own, ref_base; /* the gears the two automatics have in at this speed */
  uint32_t eng, table;   /* this car's copies */
  float scale;           /* the engine's stock scale */
} og_state;

/* the arcade's automatic: at most one gear a step */
static int og_auto(const og_box *b, int g, float v) {
  if (g < b->n && v > b->up[g]) ++g;
  if (g > 1 && v < b->down[g]) --g;
  return g;
}

/* the gear for a speed (SearchGearPos 0x89d12e4): never the 1st of several */
static int og_pick(const og_box *b, float v) {
  int g = b->n > 1 ? 2 : 1;
  while (g < b->n && v >= b->up[g]) ++g;
  return g;
}

/* the engine's torque at full throttle at these rad/s, before its scale */
static float og_torque(uint32_t eng, float rad) {
  const int n = (int)M32(eng + 0x84u);
  const float limit = MF(eng + 0x8cu), rpm = fminf(fmaxf(rad * (60.0f / 6.2831853f), 0.0f), limit), x = rpm / limit * (float)n;
  const int i = x >= (float)n ? n - 1 : (int)x;
  const float a = MF(eng + 4u * (uint32_t)i), b = MF(eng + 4u * (uint32_t)(i + 1));
  return a + (b - a) * (x - (float)i);
}

/* a gear's ratio into a place */
static void og_fill(og_state *o, int place, int g) {
  o->in[place] = g;
  WF(o->table + 4u * (uint32_t)(OG_PLACE - 1 + place), o->own.r[g]);
}

/* put a gear in without a shift (the start, a restart) */
static void og_put(og_state *o, uint32_t t, int g) {
  g = g < 1 ? 1 : g > o->own.n ? o->own.n : g;
  og_fill(o, o->place, g);
  W32(t + T_GEAR, (uint32_t)(OG_PLACE + o->place)), W32(t + T_GEAR + 4u, (uint32_t)(OG_PLACE + o->place));
  if (M32(t + T_STATE) == 4u) {
    const float rad = MF(t + T_SPIN) * o->own.r[g] * MF(o->table + 0x1cu);
    WF(t + T_RAD, rad), WF(t + T_RAD + 4u, rad);
  }
}

/* the real gear; 0 neutral */
static int og_gear(const og_state *o, uint32_t t) {
  const int g = (int)M32(t + T_GEAR);
  return g < 1 ? 0 : g < OG_PLACE ? o->in[o->place] : o->in[g - OG_PLACE];
}

/* a car's start, its gearbox made and on its start line: n own gears (0: the arcade's box). v: its speed, mm/s */
static void og_start(og_state *o, uint32_t t, int n, float v) {
  memset(o, 0, sizeof *o);
  if (n < 1) return;
  if (n > OG_MAX) n = OG_MAX;
  o->eng = rc_alloc(0xa0), o->table = rc_alloc(0x2c);
  memcpy(VA(o->eng), VA(M32(t + T_ENG)), 0xa0);
  memcpy(VA(o->table), VA(M32(t + T_TABLE)), 0x2c);
  o->scale = MF(o->eng + 0x88u);
  og_box *b = &o->base, *w = &o->own;
  b->n = (int)M32(o->table + 0x18u);
  for (int g = 1; g <= b->n; ++g)
    b->r[g] = MF(o->table + 4u * (uint32_t)(g - 1)), b->up[g] = MF(t + T_UP + 4u * (uint32_t)(g - 1)), b->down[g] = MF(t + T_DOWN + 4u * (uint32_t)(g - 1));
  w->n = n;
  const float metre = MF(o->eng + 0x8cu) * (6.2831853f / 60.0f) * MF(M32(t + T_WHEEL)) / MF(o->table + 0x1cu); /* (mm/s at the rev limit in a gear of 1.0) */
  for (int g = 1; g <= n; ++g) {
    const float x = n > 1 ? 1.0f + (float)((g - 1) * (b->n - 1)) / (float)(n - 1) : (float)b->n;
    const int i = x >= (float)b->n ? b->n - 1 : (int)x;
    w->r[g] = b->r[i] * powf(b->r[i + 1] / b->r[i], x - (float)i);
    w->up[g] = metre * MF(o->table + 0x24u) / w->r[g];
    /* (the arcade keeps a gap below the shift up: 11 km/h for the first two, then 8) */
    w->down[g] = g > 1 ? fminf(metre * MF(o->table + 0x28u) / w->r[g], w->up[g - 1] - (g <= 2 ? 3055.5554f : 2222.2222f)) : -1e9f;
  }
  if (n > 1) w->up[1] = -1e9f; /* (the arcade's automatic leaves 1st at once) */
  w->up[n] = 1e9f;
  W32(t + T_ENG, o->eng), W32(t + T_TABLE, o->table);
  W32(o->table + 0x18u, 6u);
  WF(t + T_UP + 4u, 1e9f); /* (SetFirst always chooses 2nd then, which says that it ran: og_after) */
  o->ref_base = og_pick(b, v);
  o->ref_own = og_pick(w, v);
  og_put(o, t, o->ref_own);
}

/* before the arcade's step: the shift, the engine's pull. Returns the lever for the arcade's box. lever: the driver's, 0 the 1st, -1 neutral; held: the
 * arcade's own pilot has the car (the rolling start, after the goal), with a lever of its own that must not count */
static int og_before(og_state *o, uint32_t t, int manual, int held, int lever, float v) {
  o->ref_base = og_auto(&o->base, o->ref_base, v);
  o->ref_own = og_auto(&o->own, o->ref_own, v);
  const float spin = MF(t + T_SPIN), fin = MF(o->table + 0x1cu), rb = o->base.r[o->ref_base] * fin, rw = o->own.r[o->ref_own] * fin;
  const float pb = og_torque(o->eng, spin * rb) * rb, pw = og_torque(o->eng, spin * rw) * rw;
  WF(o->eng + 0x88u, o->scale * (pw > 0.0f && pb > 0.0f ? fminf(fmaxf(pb / pw, 0.25f), 4.0f) : 1.0f));
  const int by_lever = manual && !held;
  W32(t + T_AUTO, by_lever ? 0u : 1u);
  WF(t + T_UP + 16u, 1e9f), WF(t + T_DOWN + 16u, -1e9f), WF(t + T_DOWN + 20u, -1e9f); /* (the arcade's automatic stays where it is) */
  if (!by_lever && og_gear(o, t) < 1) og_put(o, t, og_pick(&o->own, v)); /* (from the lever's neutral) */
  const int now = og_gear(o, t), want = by_lever ? lever + 1 : manual ? now : og_auto(&o->own, now, v);
  if (want < 1) return -1;
  if (now < 1) og_fill(o, o->place, want);
  else if (want != now) {
    /* up is from the 5th place to the 6th, down from the 6th to the 5th: the arcade's shift sounds go by that */
    const int up = want > now;
    og_fill(o, !up, now), og_fill(o, up, want);
    W32(t + T_GEAR, (uint32_t)(OG_PLACE + !up));
    o->place = up;
    if (!by_lever) WF(up ? t + T_UP + 16u : t + T_DOWN + 20u, up ? -1e9f : 1e9f); /* (its automatic makes the move: five by the lever in a second are taken for a broken one) */
  }
  return by_lever ? OG_PLACE - 1 + o->place : -1;
}

/* after it: a restart on the way (SetFirst) put the arcade's 2nd in */
static void og_after(og_state *o, uint32_t t, float v) {
  const int g = (int)M32(t + T_GEAR);
  if (g < 1 || g >= OG_PLACE) return;
  o->ref_base = og_pick(&o->base, v), o->ref_own = og_pick(&o->own, v);
  og_put(o, t, o->ref_own);
}
#endif
