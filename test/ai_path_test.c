/* The CPU drivers (src/ai.c) on made-up roads, in a car that answers as the real one was measured to: no game data, no physics.
 *
 *   gcc -O1 -Isrc test/ai_path_test.c -lm -o /tmp/ai_path_test && /tmp/ai_path_test
 */
#include <stddef.h>
#include "../src/cardb.h"
static const cardb_car *stock_page(int maker) { return CARDB_CARS[maker]; } /* (cardlc.h, in ai.c, changes what these names mean) */
static int stock_cars(int maker) { return CARDB_NCARS[maker]; }
#include "../src/ai.c"
#include <stdio.h>
#include <stdlib.h>

const cardb_car *cardlc_cars[CARDB_CUSTOM + 1]; /* (no car packs) */
int cardlc_n[CARDB_CUSTOM + 1];

#define M 1000.0f
typedef struct { float odo, sx, v, len, half; int rival, chase, mate; float weave; } other; /* chase: as fast as the driver and this many m/s more; mate: of its team; weave: this far to and fro (m), once a second */
typedef struct {
  float lo, hi;                                   /* the road, m */
  float wide_from, wide_to, wide_hi;              /* its right side is further out here */
  float isl_from, isl_to, isl_half;               /* a pillar in its middle */
  float toll;                                     /* five gate posts here, 2 m wide, 25 m long, 6.5 m apart, each a little further on than the last */
  float s_from, s_len, s_k;                       /* an S-bend: s_len m to the left at s_k (1/m), the same to the right */
  other car[4];
  int n, jct;
  int team;                                       /* a team battle: the driver's own is 1, a rival's 2 */
  float behind;                                   /* the player is this far behind (m) */
  unsigned seed;                                  /* > 0: another driver of its level */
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
    for (int n = 0; w->toll > 0.0f && n < 5; ++n)
      if (d + 5.0f > w->toll + 1.5f * (float)n && d - 5.0f < w->toll + 25.0f + 1.5f * (float)n) r->isl_lo[n][i] = (8.5f * (float)n - 18.0f) * M, r->isl_hi[n][i] = (8.5f * (float)n - 16.0f) * M;
  }
}
static int in_post(const world *w, float odo, float sx) {
  for (int n = 0; w->toll > 0.0f && n < 5; ++n)
    if (odo > w->toll - 2.3f + 1.5f * (float)n && odo < w->toll + 25.0f + 1.5f * (float)n && fabsf(sx - 8.5f * (float)n + 17.0f) < 1.9f) return 1;
  return 0;
}

typedef struct { float odo, sx, v, min_v; int wall, hit, brake, turns; float gap; ai_slot a; } result; /* wall, hit, brake: frames; turns: changes of side at a split; gap: to the nearest car ahead at the end */

static result drive(world w, int diff, float sx, float v, float secs) {
  static ai_ghost g;
  result r = { 0 };
  ai_ghost_put(&g, diff, 0.0f, sx, v, 0.0f);
  if (w.seed) ai_reset(&g.ai, 0, diff, w.seed), g.ai.last_sx = 1000.0f * sx;
  if (w.wild > 0.0f) g.ai.wild = w.wild;
  g.jct = w.jct, g.ai.team = w.team, g.ai.behind_m = -w.behind;
  float mid[4];
  for (int i = 0; i < w.n; ++i) mid[i] = w.car[i].sx;
  r.min_v = v;
  for (int f = 0; f < (int)(secs * 60.0f); ++f) {
    car_road_info road;
    car_ai_obs obs[4];
    car_input in;
    const int side = g.ai.jct_side;
    look(&w, g.odo, g.sx, &road);
    for (int i = 0; i < w.n; ++i) w.car[i].sx = mid[i] + w.car[i].weave * sinf((float)f * 6.2832f / 60.0f);
    for (int i = 0; i < w.n; ++i) obs[i] = (car_ai_obs){ w.car[i].odo * M, w.car[i].sx * M, w.car[i].v, w.car[i].half * M, w.car[i].len * M, w.car[i].rival, w.car[i].rival ? 1 : -1, w.car[i].mate ? 1 : 2 };
    ai_ghost_step(&g, &road, k_at(&w, g.odo), obs, w.n, 0.07f, 1e9f, &in);
    r.brake += in.brake > 0.0f, r.turns += side && g.ai.jct_side != side;
    r.min_v = fminf(r.min_v, g.v), r.gap = 1e9f;
    r.wall += g.sx < w.lo + 0.9f || g.sx > hi_at(&w, g.odo) - 0.9f || (g.odo > w.isl_from - 2.3f && g.odo < w.isl_to && fabsf(g.sx) < w.isl_half + 0.9f) || in_post(&w, g.odo, g.sx);
    for (int i = 0; i < w.n; ++i) {
      if (w.car[i].chase) w.car[i].v = g.v + (float)w.car[i].chase;
      w.car[i].odo += w.car[i].v / 60.0f;
      const float dz = w.car[i].odo - g.odo, near = 0.5f * (w.car[i].len + 4.6f), dx = w.car[i].sx - g.sx, wide = w.car[i].half + 0.9f;
      if (dz > 0.0f) r.gap = fminf(r.gap, dz - near);
      if (fabsf(dz) >= near || fabsf(dx) >= wide) continue;
      r.hit++;
      if (near - fabsf(dz) < wide - fabsf(dx)) { if (dz > 0.0f) g.odo = w.car[i].odo - near, g.v = fminf(g.v, w.car[i].v); } /* (it stops there) */
      else g.sx = w.car[i].sx - copysignf(wide, dx), g.lat = 0.0f;
    }
  }
  r.odo = g.odo, r.sx = g.sx, r.v = g.v, r.a = g.ai;
  return r;
}

/* The camera car by a car that goes along at v, weaving by weave m every 6 s. Its place: fwd, left; from sw s on fwd2, left2. */
typedef struct { float dz, left, off, most; int behind; ai_pace p; } paced; /* where it is at the end; the mean and the most it was off its place in the last half; steps in it behind the car */
static paced pace(world w, float v, float weave, float fwd, float left, float sw, float fwd2, float left2, float secs) {
  static ai_pace p;
  paced r = { 0 };
  memset(&p, 0, sizeof p);
  float odo = 0.0f, sx = 0.0f;
  int n = 0;
  for (int f = 0; f < (int)(secs * 60.0f); ++f) {
    const float t = (float)f / 60.0f;
    car_road_info road;
    car_ai_obs obs[4];
    float at_sx;
    if (t >= sw) fwd = fwd2, left = left2;
    const float at = ai_pace_at(&p, odo, fwd, &at_sx, sx, left);
    look(&w, at, at_sx, &road);
    for (int i = 0; i < w.n; ++i) obs[i] = (car_ai_obs){ w.car[i].odo * M, w.car[i].sx * M, w.car[i].v, w.car[i].half * M, w.car[i].len * M, 0, -1 };
    odo += v / 60.0f, sx = weave * sinf(t * 6.2831853f / 6.0f); /* (as in the game: the car first) */
    ai_pace_step(&p, &road, obs, w.n, odo, sx, v, fwd, left);
    for (int i = 0; i < w.n; ++i) w.car[i].odo += w.car[i].v / 60.0f;
    r.dz = p.g.odo - odo, r.left = sx - p.g.sx;
    if (t < 0.5f * secs) continue;
    const float off = hypotf(r.dz - fwd, r.left - left);
    r.off += off, r.most = fmaxf(r.most, off), r.behind += r.dz < -4.5f, n++;
  }
  r.off /= (float)n, r.p = p;
  return r;
}

static int bad;
static void check(int ok, const char *what, int diff, result r) {
  if (getenv("SHOW")) printf("%s %s, %s: odo %.0f sx %.1f v %.0f min %.0f wall %d hit %d brake %d gap %.1f blocks %d leans %d\n", ok ? "ok" : "no", what, ai_diff_name(diff), r.odo, r.sx, r.v, r.min_v, r.wall, r.hit, r.brake, r.gap, r.a.blocks, r.a.leans);
  if (ok) return;
  bad++;
  printf("FAILED %s, %s: odo %.0f sx %.1f v %.0f min %.0f wall %d hit %d brake %d gap %.1f\n", what, ai_diff_name(diff), r.odo, r.sx, r.v, r.min_v, r.wall, r.hit, r.brake, r.gap);
}

static void check_pace(int ok, const char *what, paced r) {
  if (!ok || getenv("SHOW")) printf("%s %s: ahead %.1f left %.1f off %.2f most %.2f behind %d walls %d hits %d starts %d over %d\n", ok ? "ok" : "FAILED", what, r.dz, r.left, r.off, r.most, r.behind, r.p.walls, r.p.hits, r.p.starts, r.p.over);
  bad += !ok;
}
static void test_pace(void) {
  const world road = { .lo = -7, .hi = 7, .isl_from = 1e9f };
  static const float PLACE[4][2] = { { 0.8f, 3.5f }, { 6.1f, 1.2f }, { 0.8f, -3.5f }, { -5.5f, 1.1f } };
  static const char *const NAME[4] = { "LEFT", "AHEAD", "RIGHT", "BEHIND" };
  char what[64];
  paced r;
  world w;
  for (int i = 0; i < 4; ++i)
    for (int v = 10; v <= 90; v += 20) {
      const float f = PLACE[i][0], l = PLACE[i][1];
      r = pace(road, (float)v, 0.0f, f, l, 1e9f, 0, 0, 20);
      snprintf(what, sizeof what, "%s at %d m/s", NAME[i], v), check_pace(r.most < (i == 1 ? 2.0f : 0.8f) && r.p.starts == 1 && !r.p.walls, what, r);
      r = pace(road, (float)v, 1.0f, f, l, 1e9f, 0, 0, 20);
      snprintf(what, sizeof what, "%s at %d m/s, weaving", NAME[i], v), check_pace(r.most < 2.6f && r.p.starts == 1 && !r.p.walls, what, r);
      w = road, w.s_from = 60, w.s_len = 250, w.s_k = v > 60 ? 0.003f : 0.006f;
      r = pace(w, (float)v, 0.0f, f, l, 1e9f, 0, 0, 12);
      snprintf(what, sizeof what, "%s at %d m/s, bends", NAME[i], v), check_pace(r.most < (i == 1 ? 4.2f : 3.0f) && r.p.starts == 1 && !r.p.walls, what, r);
      for (int j = 0; j < 4; ++j) { /* from each place to each other */
        if (i == j) continue;
        r = pace(road, (float)v, 0.0f, f, l, 2, PLACE[j][0], PLACE[j][1], 24);
        snprintf(what, sizeof what, "%s to %s at %d m/s", NAME[i], NAME[j], v), check_pace(r.most < (j == 1 ? 2.0f : 1.2f) && r.p.starts == 1 && !r.p.walls, what, r);
      }
    }
  for (int v = 20; v <= 80; v += 30) { /* the car swerves 2.5 m to and fro: the camera car gives way, never into it */
    r = pace(road, (float)v, 2.5f, 0.8f, 3.5f, 1e9f, 0, 0, 24), check_pace(!r.p.over && r.p.starts == 1, "LEFT, a car that swerves", r);
    r = pace(road, (float)v, 2.5f, 0.8f, -3.5f, 1e9f, 0, 0, 24), check_pace(!r.p.over && r.p.starts == 1, "RIGHT, a car that swerves", r);
  }
  w = road, w.lo = -3;
  r = pace(w, 60, 0, 0.8f, 3.5f, 1e9f, 0, 0, 10);
  check_pace(r.behind > 280 && !r.p.walls, "LEFT with a wall there: behind", r);
  w = road, w.wide_from = 100, w.wide_to = 500, w.wide_hi = 2.5f;
  r = pace(w, 60, 0, 0.8f, -3.5f, 1e9f, 0, 0, 34);
  check_pace(!r.behind && r.most < 0.8f && !r.p.walls, "RIGHT, a wall for a while: back again", r);
  w = road, w.n = 1, w.car[0] = (other){ 200, -3.5f, 25, 5, 1.02f };
  r = pace(w, 60, 0, 0.8f, 3.5f, 1e9f, 0, 0, 24);
  check_pace(!r.p.hits && !r.behind && r.most < 0.8f, "LEFT, a car in its lane", r);
  w.car[0].sx = 0;
  r = pace(w, 60, 0, 6.1f, 1.2f, 1e9f, 0, 0, 24);
  check_pace(!r.p.hits && r.most < 2.0f, "AHEAD, a car in its lane", r);
}

int main(void) {
  for (int mk = 0; mk < CARDB_CUSTOM; ++mk) cardlc_cars[mk] = stock_page(mk), cardlc_n[mk] = stock_cars(mk);
  test_pace();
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
    r = drive((world){ .lo = -8, .hi = 8, .isl_from = 1e9f, .jct = 1, .n = 1, .car = { { 60, 0, 75, 5, 0.94f, 1, .weave = 1.2f } } }, d, 4, 70, 8);
    check(!r.wall && !r.turns, "the leader weaves over the middle", d, r);
    /* a toll, and a split after it */
    for (int jct = 0; jct < 2; ++jct) {
      r = drive((world){ .lo = -20, .hi = 21, .isl_from = 1e9f, .toll = 320, .jct = jct ? 3 : 0 }, d, -3, 80, 6);
      check(!r.wall && r.min_v > 79, "a toll", d, r);
      float lost = 0.0f;
      int in = 0;
      for (int i = 0; i < 96; ++i) {
        world t = { .lo = -20, .hi = 21, .isl_from = 1e9f, .toll = 320, .jct = jct ? 3 : 0, .seed = 100u + (unsigned)i, .n = 4 };
        for (int c = 0; c < 4; ++c) t.car[c] = (other){ 130.0f + 37.0f * (float)((i * 5 + c * 3 + i / 7) % 7), -12.0f + 8.5f * (float)((i + 3 * c) % 4) + 0.4f * (float)(i % 3), 25, 5, 1.02f };
        q = drive(t, d, -5.0f + 0.15f * (float)i, 80, 7);
        lost += 80.0f - fminf(q.min_v, 80.0f), in += q.wall > 0;
      }
      r.min_v = 80.0f - lost / 96.0f, r.wall = in;
      check(in <= 10 && lost / 96.0f < (d == AI_EASY ? 9.0f : 5.0f), jct ? "a toll, a split and traffic" : "a toll and traffic", d, r);
    }
    /* far ahead of the player: more mistakes, but a traffic car's place wrong by a lane at the most */
    float off = 0.0f;
    for (unsigned k = 0; k < 20; ++k) off = fmaxf(off, fabsf(drive((world){ .lo = -7, .hi = 7, .isl_from = 1e9f, .behind = 150, .seed = 100u + k }, d, 0, 75, 2).a.misjudge)); /* (r is the last case's) */
    check(d == AI_ACE ? off == 0.0f : off > 1500.0f && off <= 3600.0f, "far ahead: a lane off at the most", d, r);
    /* stopped right ahead: no waiting behind it (a hit stops a car dead here, so how it gets round is not seen) */
    for (int own = 0; own < 2; ++own) {
      r = drive((world){ .lo = -6, .hi = 6, .isl_from = 1e9f, .wild = 0.05f, .team = 1, .n = 1, .car = { { 7.2f, 0, 0, 4.6f, 0.94f, 1, 0, own } } }, d, 0, 0, 8);
      check(!r.wall && r.a.gas_ticks > r.a.ticks * 9 / 10, own ? "on the gas behind a stopped car of its own" : "on the gas behind a stopped car", d, r);
    }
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
    /* a team battle: the same against another team, never against its own */
    const float cool[2] = { 0.16f, 0.95f };
    for (int i = 0; i < 2; ++i) {
      world t = { .lo = -6, .hi = 6, .isl_from = 1e9f, .wild = cool[i], .team = 1, .n = 1, .car = { { -16, 4, 60, 4.6f, 0.94f, 1, 1 } } };
      r = drive(t, d, -3, 60, 4);
      check(!r.wall && r.a.blocks && !r.a.lets, "covers another team", d, r);
      t.car[0].mate = 1;
      r = drive(t, d, -3, 60, 4);
      check(!r.wall && !r.a.blocks, "does not cover its own", d, r);
      t.car[0].sx = -3;
      r = drive(t, d, -3, 60, 4);
      check(!r.wall && !r.a.blocks && r.a.lets && fabsf(r.sx + 3) > 2.0f, "lets its own through", d, r);
      t.car[0] = (other){ 0, 3.6f, 60, 4.6f, 0.94f, 1, 0, 1 };
      r = drive(t, d, 1, 60, 6);
      check(!r.wall && !r.a.leans && !r.hit, "does not lean on its own", d, r);
      t.car[0] = (other){ 40, 0, 55, 4.6f, 0.94f, 1, 0, 1 };
      r = drive(t, d, 0, 62, 10);
      check(!r.wall && !r.brake && !r.hit && !r.a.foe && r.gap > 1e8f, "past a slower one of its own", d, r);
      t.lo = -1.8f, t.hi = 1.8f, t.car[0] = (other){ 20, 0, 55, 4.6f, 0.94f, 1, 0, 1 };
      r = drive(t, d, 0, 57, 10);
      check(!r.brake && r.hit < 20, "does not push its own", d, r);
    }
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
