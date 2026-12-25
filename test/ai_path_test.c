/* The CPU drivers (src/ai.c) on made-up roads, in a car that answers as the real one was measured to: no game data, no physics.
 *
 *   gcc -O1 -Isrc test/ai_path_test.c -lm -o /tmp/ai_path_test && /tmp/ai_path_test
 */
#include "../src/ai.c"
#include <stdio.h>
#include <stdlib.h>

#define M 1000.0f
typedef struct { float odo, sx, v, len, half; int rival, chase; } other; /* chase: as fast as the driver and this many m/s more */
typedef struct {
  float lo, hi;                                   /* the road, m */
  float wide_from, wide_to, wide_hi;              /* its right side is further out here */
  float isl_from, isl_to, isl_half;               /* a pillar in its middle */
  float s_from, s_len, s_k;                       /* an S-bend: s_len m to the left at s_k (1/m), the same to the right */
  other car[4];
  int n, jct;
  float wild;                                     /* > 0: the driver's place on the chart, else its level's */
} world;

static float hi_at(const world *w, float d) { return d >= w->wide_from && d < w->wide_to ? w->wide_hi : w->hi; }
static float k_at(const world *w, float d) {
  const float s = d - w->s_from;
  return s < 0.0f || s >= 2.0f * w->s_len ? 0.0f : s < w->s_len ? w->s_k : -w->s_k;
}

static void look(const world *w, float odo, float sx, car_road_info *r) {
  memset(r, 0, sizeof *r);
  r->valid = 1, r->odo = odo * M, r->sx = sx * M, r->sx_min = w->lo * M, r->sx_max = hi_at(w, odo) * M;
  for (int i = 0; i < CAR_ROAD_AHEAD; ++i) {
    const float d = odo + 10.0f * (float)i;
    r->lo[i] = w->lo * M, r->hi[i] = hi_at(w, d) * M, r->k[i] = 0.5f * (k_at(w, d + 2.5f) + k_at(w, d + 7.5f));
    for (int n = 0; n < CAR_ROAD_ISLANDS; ++n) r->isl_lo[n][i] = 1e9f, r->isl_hi[n][i] = -1e9f;
    if (d + 5.0f > w->isl_from && d - 5.0f < w->isl_to) r->isl_lo[0][i] = -w->isl_half * M, r->isl_hi[0][i] = w->isl_half * M;
  }
}

typedef struct { float odo, sx, v, min_v; int wall, hit, brake; float gap; ai_slot a; } result; /* wall, hit, brake: frames; gap: to the nearest car ahead at the end */

static result drive(world w, int diff, float sx, float v, float secs) {
  static ai_slot a;
  static car_state c;
  result r = { 0 };
  float odo = 0.0f, lat = 0.0f, nose = 0.0f, rate = 0.0f, force = 0.0f, asked[3] = { 0 };
  memset(&c, 0, sizeof c);
  ai_reset(&a, 0, diff, 7u + (unsigned)diff);
  if (w.wild > 0.0f) a.wild = w.wild;
  c.race.play_state = 2, c.race.jct_state = w.jct, c.race.remain = 9000.0f;
  a.last_sx = sx * M;
  r.min_v = v;
  for (int f = 0; f < (int)(secs * 60.0f); ++f) {
    car_road_info road;
    car_ai_obs obs[4];
    car_input in;
    look(&w, odo, sx, &road);
    road.nose = nose, road.nose_rate = rate;
    for (int i = 0; i < w.n; ++i) obs[i] = (car_ai_obs){ w.car[i].odo * M, w.car[i].sx * M, w.car[i].v, w.car[i].half * M, w.car[i].len * M, w.car[i].rival, w.car[i].rival ? 1 : -1 };
    const float slip = nose + lat / fmaxf(v, 10.0f);
    c.speed = v * cosf(slip), c.phys.lat = v * sinf(slip); /* (the arcade's speed is along the nose) */
    ai_step(&a, &c, &road, obs, w.n, &in);
    /* the car: the nose TURN_S after the wheel, the slide's force 3 frames and LAG_S after that */
    const float k = k_at(&w, odo), most = fminf(TURN, TURN_V / fmaxf(v, 10.0f));
    rate += (-in.steer * most - rate) / (60.0f * TURN_S);
    nose += (rate - v * k) / 60.0f;
    force += (asked[f % 3] - force) / 7.0f;
    asked[f % 3] = force_of(nose + (lat + 2.0f * rate * clampf(0.1f * (40.0f - v), 0.0f, 1.0f)) / fmaxf(v, 10.0f));
    lat += (v * v * k - force) / 60.0f;
    v = fmaxf(0.0f, v + (in.brake > 0.0f ? -0.25f * in.brake : in.throttle > 0.0f ? 0.07f * in.throttle : -0.05f));
    sx += lat / 60.0f, odo += v / 60.0f;
    r.brake += in.brake > 0.0f;
    r.min_v = fminf(r.min_v, v), r.gap = 1e9f;
    r.wall += sx < w.lo + 0.9f || sx > hi_at(&w, odo) - 0.9f || (odo > w.isl_from - 2.3f && odo < w.isl_to && fabsf(sx) < w.isl_half + 0.9f);
    for (int i = 0; i < w.n; ++i) {
      if (w.car[i].chase) w.car[i].v = v + (float)w.car[i].chase;
      w.car[i].odo += w.car[i].v / 60.0f;
      const float dz = w.car[i].odo - odo, near = 0.5f * (w.car[i].len + 4.6f), dx = w.car[i].sx - sx, wide = w.car[i].half + 0.9f;
      if (dz > 0.0f) r.gap = fminf(r.gap, dz - near);
      if (fabsf(dz) >= near || fabsf(dx) >= wide) continue;
      r.hit++;
      if (near - fabsf(dz) < wide - fabsf(dx)) { if (dz > 0.0f) odo = w.car[i].odo - near, v = fminf(v, w.car[i].v); } /* (it stops there) */
      else sx = w.car[i].sx - copysignf(wide, dx), lat = 0.0f;
    }
  }
  r.odo = odo, r.sx = sx, r.v = v, r.a = a;
  return r;
}

static int bad;
static void check(int ok, const char *what, int diff, result r) {
  if (getenv("SHOW")) printf("%s %s, %s: odo %.0f sx %.1f v %.0f min %.0f wall %d hit %d brake %d gap %.1f blocks %d leans %d\n", ok ? "ok" : "no", what, ai_diff_name(diff), r.odo, r.sx, r.v, r.min_v, r.wall, r.hit, r.brake, r.gap, r.a.blocks, r.a.leans);
  if (ok) return;
  bad++;
  printf("FAILED %s, %s: odo %.0f sx %.1f v %.0f min %.0f wall %d hit %d brake %d gap %.1f\n", what, ai_diff_name(diff), r.odo, r.sx, r.v, r.min_v, r.wall, r.hit, r.brake, r.gap);
}

int main(void) {
  for (int d = 0; d < AI_DIFF_COUNT; ++d) {
    result r, q;
    /* nobody spares the gas: a straight, and a bend the fast ones take flat */
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f }, d, 0, 70, 10);
    check(!r.wall && r.a.gas_ticks >= r.a.ticks - 2, "flat out on a straight", d, r);
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .s_from = 150, .s_len = 200, .s_k = 0.003f }, d, 0, 70, 8);
    check(!r.wall && r.a.gas_ticks > r.a.ticks * 9 / 10, "flat out in a fast bend", d, r);
    /* the road opens at a split and closes behind it again */
    r = drive((world){ .lo = -6, .hi = 6, .wide_from = -50, .wide_to = 220, .wide_hi = 11.5f, .isl_from = 1e9f }, d, 9.5f, 70, 6);
    check(!r.wall && r.odo > 350, "closing wall", d, r);
    r = drive((world){ .lo = -6.5f, .hi = 6.5f, .isl_from = 300, .isl_to = 370, .isl_half = 0.6f }, d, 0, 70, 8);
    check(!r.wall && r.odo > 450, "pillar", d, r);
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .s_from = 250, .s_len = 90, .s_k = 0.011f }, d, 0, 65, 10);
    check((!r.wall || d < AI_ACE) && r.odo > 450, "S-bend", d, r); /* (it takes all the grip there is: below ACE they may run wide) */
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .n = 1, .car = { { 200, 0, 28, 5, 1.02f } } }, d, 0, 75, 8);
    check(!r.wall && r.gap > 1e8f && (!r.hit || d == AI_EASY), "one car in the way", d, r); /* (EASY may touch: it misjudges a gap) */
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .n = 4, .car = { { 250, -4.6f, 28, 5, 1.02f }, { 250, -1.6f, 28, 5, 1.02f }, { 250, 1.6f, 28, 5, 1.02f }, { 250, 4.6f, 28, 5, 1.02f } } }, d, 0, 75, 14);
    check((!r.wall || d == AI_EASY) && (d <= AI_NORMAL ? r.brake > 20 : (!r.hit || d == AI_HARD) && r.v < 40), "every lane blocked", d, r); /* (EASY and NORMAL think they see a gap, HARD sees too late that there is none) */
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .n = 1, .car = { { 5.0f, 0, 60, 5, 1.02f } } }, d, 0, 60, 5);
    check((!r.wall || d <= AI_HARD) && r.gap > 2.0f, "off a pushed car", d, r);
    /* the vote at a split: the leader is on the left, 60 m ahead */
    r = drive((world){ .lo = -8, .hi = 8, .isl_from = 1e9f, .jct = 1, .n = 1, .car = { { 60, -5, 75, 5, 0.94f, 1 } } }, d, 4, 70, 4);
    check(!r.wall && r.sx < -1.5f, "the leader's side", d, r);
    /* the other racers: none of them is braked for */
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .n = 1, .car = { { 40, 0, 55, 4.6f, 0.94f, 1 } } }, d, 0, 62, 10);
    check(!r.wall && !r.brake && r.gap > 1e8f, "past a slower racer", d, r);
    r = drive((world){ .lo = -1.8f, .hi = 1.8f, .isl_from = 1e9f, .wild = 0.1f, .n = 1, .car = { { 20, 0, 55, 4.6f, 0.94f, 1 } } }, d, 0, 57, 10);
    q = drive((world){ .lo = -1.8f, .hi = 1.8f, .isl_from = 1e9f, .wild = 0.9f, .n = 1, .car = { { 20, 0, 55, 4.6f, 0.94f, 1 } } }, d, 0, 57, 10);
    check(!r.brake && r.hit < 20, "no way past, cool: off its bumper", d, r);
    check(!q.brake && q.hit > 200, "no way past, wild: pushes", d, q);
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .n = 1, .car = { { -16, 4, 60, 4.6f, 0.94f, 1, 1 } } }, d, -3, 60, 4);
    check(d == AI_ACE ? r.a.blocks && r.sx > 1.0f : d == AI_EASY ? !r.a.blocks : 1, "one closing from behind", d, r); /* (ACE covers it, EASY does not) */
    r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .n = 1, .car = { { 0, 3.6f, 60, 4.6f, 0.94f, 1 } } }, d, 1, 60, 1.5f);
    check(!r.wall && (d == AI_ACE ? r.a.leans && r.sx > 1.5f : d == AI_EASY ? !r.a.leans && !r.hit : 1), "side by side at a wall", d, r); /* (ACE squeezes it, EASY keeps its lane) */
  }
  /* NPC Versus: tuned after the player; Local Multi: near a full tune */
  for (int base = 0; base <= CAR_TUNE_TOTAL; ++base)
    for (int d = 0; d < AI_DIFF_COUNT; ++d)
      for (unsigned k = 1; k <= 40; ++k) {
        unsigned rng = k * 7919u;
        int mk, ci, col, pw, hd;
        const int want = d > AI_HARD ? CAR_TUNE_TOTAL : base - (d == AI_EASY ? 8 : d == AI_NORMAL ? 3 : 0);
        ai_pick_car(1, d, (int)(k % 22), base, &rng, NULL, &mk, &ci, &col, &pw, &hd);
        if (pw + hd != (want < 0 ? 0 : want) || pw < 0 || hd < 0 || pw > CAR_TUNE_MAX || hd > CAR_TUNE_MAX) bad++, printf("FAILED tune, %s after %d: %d+%d\n", ai_diff_name(d), base, pw, hd);
        ai_pick_car(1, d, (int)(k % 22), -1, &rng, NULL, &mk, &ci, &col, &pw, &hd);
        if (pw < 14 || pw > CAR_TUNE_MAX || hd < 0 || hd > CAR_TUNE_MAX || pw + hd < 28 || pw + hd > CAR_TUNE_TOTAL) bad++, printf("FAILED Local Multi tune, %s: %d+%d\n", ai_diff_name(d), pw, hd);
      }
  int seen_level[AI_DIFF_COUNT] = { 0 };
  for (unsigned s = 1766600000u; s < 1766600000u + 500u; ++s) { unsigned rng = s; seen_level[ai_level(AI_RANDOM, &rng)]++; } /* (seeded with the time) */
  for (int d = 0; d < AI_DIFF_COUNT; ++d) {
    unsigned rng = 1;
    if (seen_level[d] < 50 || ai_level(d, &rng) != d) bad++, printf("FAILED level %d: RANDOM %d of 500\n", d, seen_level[d]);
  }
  printf(bad ? "%d failed\n" : "ai_path_test: all passed\n", bad);
  return bad != 0;
}
