/* Custom maps' native physics (EXPERIMENTAL): see cmapphys.h. Units: the machine's millimetres here are the map's display
 * units x 100 (same axes); the engine's 2D vectors (geo::CVector2) are (z, x). */
#ifndef FURA_LITE
#include "cmapphys.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "phys/rc_runtime.h"

#if defined(RCF_ALL) && RCF_ALL
#define HAVE_HOOKS 1
#else
#define HAVE_HOOKS 0
#endif

#define STEP_DU 3.5f      /* the tallest step a wheel climbs (35 cm): kerbs, medians, stairs; anything taller is a wall */
#define MIN_NY 0.62f      /* ground steeper than about 52 degrees is a wall, not a road */
#define GRAVITY_DU 98.1f  /* 9.81 m/s^2 in display units */
#define WALL_TOP_DU 25.0f /* walls are looked for up to 2.5 m above the ground under the car */
#define DT (1.0f / 60.0f) /* one arcade step */
#define BURIED_DU 10.0f   /* ground up to 1 m above a face's top on the car's side buries it: no wall */
#define STICK_DU 0.3f     /* the suspension takes a drop of 3 cm without the wheel leaving the ground */
#define SOLID_DU 15.0f    /* ground a little more than a step above a wheel is a solid it is against, not a drop under it */
#define TWIST_DU 6.0f     /* the chassis twists 60 cm at most: one wheel off the plane of the other three (a kerb is 35 cm) */
#define ROLL_TAN 0.70f    /* and rolls 35 degrees at most across an axle */
#define PITCH_TAN 0.58f   /* and pitches 30 degrees at most along the car: a lower axle hangs from the other */

static struct {
  int on;
  uint32_t m;            /* yt::CMachine */
  const col_world *w;
  int wheel;             /* which of the four CTouch::SetPlain asks for next */
  int init[4];
  float vh[4];           /* each wheel's ground as the machine is given it: the map's, or falling after a drop (du) */
  float vv[4];           /* its fall speed (du/s, down positive) */
  float gv[4];           /* its climb rate while on the ground (du/s, up positive): the ground's slope along the wheel's
                          * travel, carried into a fall off a ramp's lip; a step's riser adds none (its tread is flat) */
  float lx[4], lz[4];    /* where it was a step ago (du) */
  int air[4];
  int drop[4];           /* off a kerb's or a stair's edge (a fall of no more than a step): the spring pushes it down */
  int layout;            /* the wheels' layout below is known (from their first places, all asked in one step) */
  int lat[4], diag[4], lon[4]; /* each wheel's partner across its axle, across the car, and on its side */
  float dlat[4], dlon[4];      /* the distance to its partner across the axle, and on its side (du) */
  int surf;
  int warned;
} N;

static int override(uint32_t fn);

/* test: MT3DX_CMAP_HITLOG=1 logs each wall face the car is tested against (wseg:) and each push out of one (chit:) */
static int hit_log(void) {
  static int on = -1;
  if (on < 0) on = getenv("MT3DX_CMAP_HITLOG") != NULL;
  return on;
}

int cmapphys_available(void) { return HAVE_HOOKS; }
int cmapphys_active(void) { return N.on; }

int cmapphys_on_ground(void) {
  for (int k = 0; k < 4; ++k)
    if (N.init[k] && !N.air[k]) return 1;
  return 0;
}
int cmapphys_surface(void) { return N.surf; }
float cmapphys_wheel_h(int k) { return (k >= 0 && k < 4) ? N.vh[k] : 0.0f; }

void cmapphys_attach(uint32_t machine, const col_world *w) {
  memset(&N, 0, sizeof N);
  if (!HAVE_HOOKS || !machine || !w || !w->map) return;
  N.m = machine;
  N.w = w;
  N.on = 1;
  rc_on_override = override;
}

void cmapphys_detach(void) {
  N.on = 0;
  if (rc_on_override == override) rc_on_override = NULL;
  cmapphys_roam(0);
}

/* Open Roam on a stock course: the course stays the arcade's, only its reverse limit goes. CSlitAdv::LimitReverse pins a
 * car that drives back past the furthest point it reached a few tens of metres behind it (its wheels spin, it no longer
 * moves); here it never does, for this machine's slit (+0x7b4) */
static uint32_t roam_m;

static int roam_override(uint32_t fn) {
  if (fn != RCF_SLIT_LIMITREVERSE_ADDR || !roam_m) return 0;
  uint32_t sp = esp;
  if (M32(sp + 4) != roam_m + 0x7b4u) return 0;
  uint32_t out = M32(sp + 8);
  WF(out, 0.0f), WF(out + 4, 0.0f), WF(out + 8, 0.0f);
  eax = 0;
  esp = sp + 4;
  return 1;
}

void cmapphys_roam(uint32_t machine) {
  if (!machine || !HAVE_HOOKS) {
    roam_m = 0;
    if (rc_on_override == roam_override) rc_on_override = NULL;
    return;
  }
  if (N.on) return; /* (a custom map's handler answers LimitReverse itself) */
  roam_m = machine;
  rc_on_override = roam_override;
}

/* ------------------------------------------------------------------------------------------------ the map's ground */

static void tri_normal(const col_tri *t, float n[3]) {
  const float *a = t->v, *b = t->v + 3, *c = t->v + 6;
  float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
  n[0] = e1[1] * e2[2] - e1[2] * e2[1];
  n[1] = e1[2] * e2[0] - e1[0] * e2[2];
  n[2] = e1[0] * e2[1] - e1[1] * e2[0];
  float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  if (l < 1e-9f) { n[0] = n[2] = 0.0f; n[1] = 1.0f; return; }
  if (n[1] < 0.0f) l = -l;
  n[0] /= l, n[1] /= l, n[2] /= l;
}

static float g_nrm[3] = { 0.0f, 1.0f, 0.0f }; /* the last ground found's normal */

/* the highest walkable ground at x, z between bot and top (du) */
static int ground_at(float x, float z, float top, float bot, float *y, int *surf) {
  const col_world *w = N.w;
  int cx = (int)floorf((x - w->x0) / w->cell), cz = (int)floorf((z - w->z0) / w->cell);
  if (cx < 0 || cz < 0 || cx >= w->gw || cz >= w->gh) return 0;
  const uint32_t *c = w->cells + 2u * ((size_t)cz * (size_t)w->gw + (size_t)cx);
  const uint32_t *ids = w->list + c[0];
  int found = 0;
  float best = -1e30f;
  for (uint32_t i = 0; i < c[1]; ++i) {
    const col_tri *t = &w->tris[ids[i]];
    if ((t->kind & 0xFFu) != COL_KIND_GROUND) continue;
    const float *a = t->v, *b = t->v + 3, *cc = t->v + 6;
    float d = (b[2] - cc[2]) * (a[0] - cc[0]) + (cc[0] - b[0]) * (a[2] - cc[2]);
    if (fabsf(d) < 1e-6f) continue;
    float l1 = ((b[2] - cc[2]) * (x - cc[0]) + (cc[0] - b[0]) * (z - cc[2])) / d;
    float l2 = ((cc[2] - a[2]) * (x - cc[0]) + (a[0] - cc[0]) * (z - cc[2])) / d;
    float l3 = 1.0f - l1 - l2;
    if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f) continue;
    float h = l1 * a[1] + l2 * b[1] + l3 * cc[1];
    if (h > top || h < bot || h <= best) continue;
    float n[3];
    tri_normal(t, n);
    if (n[1] < MIN_NY) continue; /* (too steep to stand on: a wall, see wall_test) */
    best = h;
    found = 1;
    g_nrm[0] = n[0], g_nrm[1] = n[1], g_nrm[2] = n[2];
    if (surf) *surf = (int)((t->kind >> 8) & 0xFFu);
  }
  if (found) *y = best;
  return found;
}

/* the same, bridging the hairline seams between a map's tiles (a few cm around) */
static int ground_near(float x, float z, float top, float bot, float *y, int *surf) {
  static const float OFF[5][2] = { { 0, 0 }, { 0.6f, 0 }, { -0.6f, 0 }, { 0, 0.6f }, { 0, -0.6f } };
  for (int k = 0; k < 5; ++k)
    if (ground_at(x + OFF[k][0], z + OFF[k][1], top, bot, y, surf)) return 1;
  return 0;
}

int cmapphys_ground_du(float x, float z, float y_ref, float *y) {
  if (!N.w) return 0;
  return ground_near(x, z, y_ref + STEP_DU, -1e30f, y, NULL);
}

/* CSlit::GetY_OfNeighbor for wheel k at x, z (du): the ground the arcade's CTouch makes its plane of. The map's ground
 * when it is no more than a step above the wheel's last: a kerb or a stair is stepped up. A wheel leaves the ground only
 * when it falls away faster than a fall from the wheel's climb rate would (a ramp's lip, a crest, a drop); then it falls
 * at gravity until it meets the ground again. */
static float wheel_ground(int k, float x, float z, float cap) {
  int surf = COL_SURF_ASPHALT;
  float g;
  if (!N.init[k]) {
    float ref = MF(N.m + 0xa9cu) * 0.01f; /* (the machine's height: the first ask, after a placement) */
    /* (up to SOLID_DU above it: a wheel 1.2 m ahead of the centre on a ramp is that much higher, more than a step) */
    if (!ground_near(x, z, ref + SOLID_DU, ref - 1e4f, &g, &surf) && !ground_near(x, z, 1e9f, -1e9f, &g, &surf)) g = ref;
    N.init[k] = 1;
    N.vh[k] = g, N.vv[k] = 0.0f, N.gv[k] = 0.0f, N.air[k] = 0;
    N.lx[k] = x, N.lz[k] = z;
    return g;
  }
  float vx = (x - N.lx[k]) / DT, vz = (z - N.lz[k]) / DT;
  N.lx[k] = x, N.lz[k] = z;
  if (vx * vx + vz * vz > 1e6f) vx = vz = 0.0f; /* (a jump of 17 m in a step: a placement, not travel) */
  float h = N.vh[k];
  int capped = cap < 1e29f; /* (the chassis cannot reach the ground above cap: see chassis_ground) */
  if (capped) N.gv[k] = 0.0f;
  /* (a step, plus the slope's own climb in a step: 3.7 du on a 23 degree ramp at 190 km/h, more than a step) */
  float reach = STEP_DU + fmaxf(N.gv[k], 0.0f) * DT * 1.5f;
  int hit = ground_near(x, z, fminf(h + reach, cap), h - 1e4f, &g, &surf);
  /* the ground's climb rate along the wheel's travel (its normal: -(nx vx + nz vz) / ny) */
  float climb = hit ? -(g_nrm[0] * vx + g_nrm[2] * vz) / fmaxf(g_nrm[1], MIN_NY) : 0.0f;
  int on;
  if (!N.air[k]) /* on the ground: it stays there unless the ground drops away faster than it could fall */
    on = hit && g >= h + N.gv[k] * DT - 0.5f * GRAVITY_DU * DT * DT - STICK_DU;
  else /* in the air: it lands when it meets the ground (or the ground is up a step from it) */
    on = 0;
  if (on) {
    N.gv[k] += (climb - N.gv[k]) * 0.5f;
    N.vh[k] = g, N.vv[k] = 0.0f;
    if (k == 0) N.surf = surf;
    return g;
  }
  /* against something solid (ground just above a step: a ledge, the next stairs with the car pushed onto them):
   * the wheel stays where it is, the walls hold the car off it; it never falls into the solid to the floor beneath */
  if (!N.air[k] && !capped) {
    float above;
    if (ground_near(x, z, h + reach + SOLID_DU - STEP_DU, h + reach, &above, NULL)) {
      N.gv[k] *= 0.5f;
      return h;
    }
  }
  /* the ground falls away (or is gone): fall, from the climb rate it had (a ramp's lip throws the car) */
  if (!N.air[k]) {
    N.vv[k] = -fmaxf(-600.0f, fminf(N.gv[k], 150.0f));
    N.air[k] = 1;
    N.drop[k] = hit && h - g <= STEP_DU && N.gv[k] < 30.0f;
  }
  N.vv[k] += GRAVITY_DU * (N.drop[k] ? 3.0f : 1.0f) * DT;
  if (N.vv[k] > 600.0f) N.vv[k] = 600.0f;
  h -= N.vv[k] * DT;
  if (h > cap) { /* (thrown higher than the chassis lets it: held to it) */
    h = cap;
    if (N.vv[k] < 0.0f) N.vv[k] = 0.0f;
  }
  if (hit && h <= g) { /* landed */
    h = g, N.vv[k] = 0.0f, N.air[k] = 0, N.gv[k] = climb;
    if (k == 0) N.surf = surf;
  }
  N.vh[k] = h;
  return h;
}

/* which wheel is across the axle from which, and across the car: from their places on the first step (nearest is
 * across the axle, the track being shorter than the wheelbase; farthest is across the car) */
static void wheel_layout(void) {
  for (int k = 0; k < 4; ++k) {
    float dn = 1e30f, df = -1.0f;
    for (int j = 0; j < 4; ++j) {
      if (j == k) continue;
      float dx = N.lx[j] - N.lx[k], dz = N.lz[j] - N.lz[k], d = sqrtf(dx * dx + dz * dz);
      if (d < dn) dn = d, N.lat[k] = j, N.dlat[k] = d;
      if (d > df) df = d, N.diag[k] = j;
    }
  }
  int ok = 1;
  for (int k = 0; k < 4; ++k) {
    N.lon[k] = 6 - k - N.lat[k] - N.diag[k]; /* (the one left: 0 + 1 + 2 + 3) */
    if (N.lon[k] < 0 || N.lon[k] > 3 || N.lon[k] == k) { ok = 0; continue; }
    float dx = N.lx[N.lon[k]] - N.lx[k], dz = N.lz[N.lon[k]] - N.lz[k];
    N.dlon[k] = sqrtf(dx * dx + dz * dz);
  }
  for (int k = 0; k < 4; ++k) ok &= N.lat[k] != N.diag[k] && N.lat[N.lat[k]] == k && N.diag[N.diag[k]] == k && N.dlat[k] > 1.0f;
  N.layout = ok ? 1 : -1; /* (-1: not a car's four corners; every wheel goes its own way) */
  if (getenv("MT3DX_CMAP_LOG"))
    fprintf(stderr, "cmapphys: wheels %s: across the axle %d%d%d%d (%.1f du), along %d%d%d%d (%.1f du), across the car %d%d%d%d\n",
            ok ? "a car's" : "not a car's", N.lat[0], N.lat[1], N.lat[2], N.lat[3], (double)N.dlat[0], N.lon[0], N.lon[1], N.lon[2], N.lon[3],
            (double)N.dlon[0], N.diag[0], N.diag[1], N.diag[2], N.diag[3]);
}

/* in flight, a rigid car: no twist, and no more pitch or roll than on the ground (a launch off a ramp's edge, one
 * wheel thrown higher than the rest, would otherwise be kept all the way down). Taken up from the next step */
static void flight_attitude(void) {
  int f = 0, fs = N.lat[0], r = N.lon[0], rs = N.diag[0]; /* (wheel 0, across its axle, behind or ahead of it, across) */
  float *h = N.vh;
  float tw = 0.25f * (h[f] + h[rs] - h[fs] - h[r]);
  h[f] -= tw, h[rs] -= tw, h[fs] += tw, h[r] += tw;
  float pl = PITCH_TAN * N.dlon[0], p = 0.5f * ((h[f] + h[fs]) - (h[r] + h[rs]));
  float dp = p > pl ? p - pl : p < -pl ? p + pl : 0.0f;
  h[f] -= 0.5f * dp, h[fs] -= 0.5f * dp, h[r] += 0.5f * dp, h[rs] += 0.5f * dp;
  float rl = ROLL_TAN * N.dlat[0], q = 0.5f * ((h[f] + h[r]) - (h[fs] + h[rs]));
  float dq = q > rl ? q - rl : q < -rl ? q + rl : 0.0f;
  h[f] -= 0.5f * dq, h[r] -= 0.5f * dq, h[fs] += 0.5f * dq, h[rs] += 0.5f * dq;
}

/* the ground wheel k is given, the car being rigid. The four wheels follow the map's ground each on its own
 * (wheel_ground); then a wheel is held to the chassis, against the wheels on the ground:
 *  - twist: within TWIST_DU of the plane of the other three. Only the odd one out moves: a wheel too high (the only one
 *    up a ramp's edge, the map's mesh having no wall along it) slips off, one too low (the only one over a drop) hangs;
 *  - roll: within ROLL_TAN of its partner across the axle; pitch: within PITCH_TAN of its partner along the car (a low
 *    wheel hangs, a high one is held only in the air: on the ground it is climbing a ramp);
 *  - buried: a wheel pushed sideways under a ramp's slope climbs onto it; in flight the car keeps one attitude.
 * Without this the arcade's CTouch is given a plane no car could stand on (65 degrees on one wheel), slows or speeds as
 * on a cliff, and its body flips over and takes seconds to come back (a test map's tall jump ramps' sides).
 * The wheels are asked one at a time: those asked later this step are judged at last step's heights. */
static float chassis_ground(int k, float x, float z) {
  if (N.layout <= 0 || !(N.init[0] && N.init[1] && N.init[2] && N.init[3])) { /* (or a placement's first step) */
    float y = wheel_ground(k, x, z, 1e30f);
    if (!N.layout && k == 3 && N.init[0] && N.init[1] && N.init[2]) wheel_layout();
    return y;
  }
  /* (the wheel's state, to ask it again with a cap) */
  float s_vh = N.vh[k], s_vv = N.vv[k], s_gv = N.gv[k], s_lx = N.lx[k], s_lz = N.lz[k];
  int s_air = N.air[k], s_drop = N.drop[k], s_surf = N.surf;
  float y = wheel_ground(k, x, z, 1e30f);
  float hs[4] = { N.vh[0], N.vh[1], N.vh[2], N.vh[3] };
  hs[k] = y;
  /* buried: on the ground with walkable ground above it, more than a step up but within the chassis's reach from its
   * partner along the car (on the ground): pushed sideways onto a ramp whose side has no wall, the slope now over the
   * wheel. It is up on that ground. (A ledge's face is a wall: the car's outline, and so its wheels, never get over it) */
  if (!N.air[k]) {
    int lw = N.lon[k];
    float top = -1e30f, g;
    int surf = COL_SURF_ASPHALT;
    if (!N.air[lw]) top = hs[lw] + PITCH_TAN * N.dlon[k];
    if (top > y + STEP_DU && ground_near(x, z, top, y + STEP_DU, &g, &surf)) {
      /* (a step a time over the ramp's own climb: a 1.5 m pop in one would throw the body into a spin) */
      g = fminf(g, y + STEP_DU + fmaxf(N.gv[lw], 0.0f) * DT);
      y = hs[k] = g;
      N.vh[k] = g, N.vv[k] = 0.0f, N.gv[k] = N.gv[lw]; /* (climbing with it) */
    }
  }
  float lo = -1e30f, hi = 1e30f;
  /* twist: off the plane of the other three; only the wheel farthest from the others' middle is moved */
  int d = N.diag[k], a = N.lat[k], b = N.lat[d];
  float off = y - (hs[a] + hs[b] - hs[d]);
  if (fabsf(off) > TWIST_DU && !N.air[a] && !N.air[b] && !N.air[d]) { /* (a wheel in the air holds no plane up) */
    float srt[4] = { hs[0], hs[1], hs[2], hs[3] };
    for (int i = 1; i < 4; ++i)
      for (int j = i; j > 0 && srt[j] < srt[j - 1]; --j) { float t = srt[j]; srt[j] = srt[j - 1], srt[j - 1] = t; }
    float mid = 0.5f * (srt[1] + srt[2]), dk = fabsf(y - mid);
    int outlier = 1;
    for (int j = 0; j < 4; ++j) outlier &= j == k || fabsf(hs[j] - mid) <= dk;
    if (outlier && off > 0.0f && y > mid) hi = y - off + TWIST_DU;
    if (outlier && off < 0.0f && y < mid) lo = y - off - TWIST_DU;
  }
  /* roll: across the axle, against its partner on the ground */
  float rl = ROLL_TAN * N.dlat[k], hp = hs[a];
  if (!N.air[a] && y > hp + rl) hi = fminf(hi, hp + rl);
  if (!N.air[a] && y < hp - rl) lo = fmaxf(lo, hp - rl);
  /* pitch: along the car; a low wheel hangs, a high one only in the air (thrown off a crest while the other axle is
   * still on the ground; one on the ground is a ramp being climbed) */
  float pl = PITCH_TAN * N.dlon[k], hl = hs[N.lon[k]];
  if (!N.air[N.lon[k]] && y < hl - pl) lo = fmaxf(lo, hl - pl);
  if (!N.air[N.lon[k]] && N.air[k] && y > hl + pl) hi = fminf(hi, hl + pl);
  if (y > hi) { /* slips off: asked again, the ground above hi out of its reach */
    N.vh[k] = s_vh, N.vv[k] = s_vv, N.gv[k] = s_gv, N.lx[k] = s_lx, N.lz[k] = s_lz;
    N.air[k] = s_air, N.drop[k] = s_drop, N.surf = s_surf;
    y = wheel_ground(k, x, z, hi);
  } else if (y < lo) { /* hangs: off the ground, held by the other three */
    float g;
    int surf = COL_SURF_ASPHALT;
    if (ground_near(x, z, lo + SOLID_DU, lo, &g, &surf)) { /* (ground just above where it hangs: the car is up on it,
                                                          * the wheel was buried in it, as by a push onto a ramp's side) */
      y = g;
      N.vh[k] = g, N.vv[k] = 0.0f, N.gv[k] = 0.0f, N.air[k] = 0, N.drop[k] = 0;
    } else {
      y = lo;
      N.vh[k] = lo, N.vv[k] = 0.0f, N.gv[k] = 0.0f, N.air[k] = 1, N.drop[k] = 0;
    }
  }
  /* in flight (all four off the ground) the car keeps its attitude: one fall for all of them. Each on its own clock,
   * the front wheels (off the ramp's lip first) would fall ever further below the rear ones and nose the car down */
  if (k == 3 && N.air[0] && N.air[1] && N.air[2] && N.air[3]) {
    float vv = 0.25f * (N.vv[0] + N.vv[1] + N.vv[2] + N.vv[3]);
    for (int j = 0; j < 4; ++j) N.vv[j] = vv, N.drop[j] = 0;
    flight_attitude();
  }
  return y;
}

/* ------------------------------------------------------------------------------------------------ the map's walls */

/* a triangle cut at height y: the segment where it crosses it, in x, z; 0 when it does not. post (may be NULL): for
 * each end, whether the edge it is on stands steeper than 45 degrees (a wall's upright end, a corner) or not (the
 * face's top sloping down into the ground, as a ramp's side does, or a seam inside a wall) */
static int tri_slice_ends(const col_tri *t, float y, float s[4], int post[2]) {
  int n = 0;
  for (int e = 0; e < 3 && n < 2; ++e) {
    const float *p = t->v + 3 * e, *q = t->v + 3 * ((e + 1) % 3);
    float dp = p[1] - y, dq = q[1] - y;
    if ((dp > 0.0f && dq > 0.0f) || (dp < 0.0f && dq < 0.0f) || p[1] == q[1]) continue;
    float u = dp / (dp - dq);
    float px = p[0] + (q[0] - p[0]) * u, pz = p[2] + (q[2] - p[2]) * u;
    if (n == 1 && fabsf(px - s[0]) < 1e-4f && fabsf(pz - s[1]) < 1e-4f) continue;
    s[2 * n] = px, s[2 * n + 1] = pz;
    if (post) {
      float hx = q[0] - p[0], hz = q[2] - p[2];
      post[n] = (q[1] - p[1]) * (q[1] - p[1]) >= hx * hx + hz * hz;
    }
    n++;
  }
  return n == 2;
}

static int tri_slice(const col_tri *t, float y, float s[4]) { return tri_slice_ends(t, y, s, NULL); }

typedef struct {
  float ax, az, bx, bz;
  int post[2]; /* (an end that is a wall's upright edge: see tri_slice_ends) */
} wseg;
#define WSEG_MAX 256

/* The walls near the box x0..x1, z0..z1 (and ground too steep to stand on), as segments in x, z: a face counts when it
 * stands more than a step above the walkable ground in front of it on the car's side (ox, oz: the car's centre a step
 * ago), so a kerb's or a stair's riser is no wall and a ledge's or a building's is, wherever the car's wheels are.
 * floor_lo..roof: the heights the car can touch (its lowest wheel's ground to the top of the car). */
static int gather_walls(float x0, float z0, float x1, float z1, float floor_lo, float roof, float ox, float oz, wseg *out) {
  const col_world *w = N.w;
  int n = 0;
  int cx0 = (int)floorf((x0 - w->x0) / w->cell), cx1 = (int)floorf((x1 - w->x0) / w->cell);
  int cz0 = (int)floorf((z0 - w->z0) / w->cell), cz1 = (int)floorf((z1 - w->z0) / w->cell);
  if (cx0 < 0) cx0 = 0;
  if (cz0 < 0) cz0 = 0;
  if (cx1 >= w->gw) cx1 = w->gw - 1;
  if (cz1 >= w->gh) cz1 = w->gh - 1;
  static uint32_t seen[WSEG_MAX * 4];
  int n_seen = 0;
  for (int cz = cz0; cz <= cz1; ++cz)
    for (int cx = cx0; cx <= cx1; ++cx) {
      const uint32_t *c = w->cells + 2u * ((size_t)cz * (size_t)w->gw + (size_t)cx);
      const uint32_t *ids = w->list + c[0];
      for (uint32_t i = 0; i < c[1] && n < WSEG_MAX; ++i) {
        const col_tri *t = &w->tris[ids[i]];
        int kind = (int)(t->kind & 0xFFu);
        const float *v = t->v;
        float ymin = fminf(v[1], fminf(v[4], v[7])), ymax = fmaxf(v[1], fmaxf(v[4], v[7]));
        if (ymax <= floor_lo + 0.05f || ymin >= roof) continue; /* (below the wheels or above the roof) */
        if (kind == COL_KIND_GROUND) {
          float nn[3];
          tri_normal(t, nn);
          if (nn[1] >= MIN_NY) continue;
        } else if (kind != COL_KIND_WALL) {
          continue;
        }
        float bx0 = fminf(v[0], fminf(v[3], v[6])), bx1 = fmaxf(v[0], fmaxf(v[3], v[6]));
        float bz0 = fminf(v[2], fminf(v[5], v[8])), bz1 = fmaxf(v[2], fmaxf(v[5], v[8]));
        if (bx1 < x0 || bx0 > x1 || bz1 < z0 || bz0 > z1) continue;
        int dup = 0; /* (a triangle in several cells) */
        for (int j = 0; j < n_seen && !dup; ++j) dup = seen[j] == ids[i];
        if (dup) continue;
        if (n_seen < (int)(sizeof seen / sizeof seen[0])) seen[n_seen++] = ids[i];
        /* its line, cut low on the face; then the ground at its foot on the car's side */
        float s[4];
        float y = fmaxf(ymin + 0.01f, fminf(ymax - 0.01f, floor_lo + 1.0f));
        if (!tri_slice(t, y, s)) continue;
        float dx = s[2] - s[0], dz = s[3] - s[1], len = sqrtf(dx * dx + dz * dz);
        if (len < 1e-3f) continue;
        float nx = -dz / len, nz = dx / len, mx = (s[0] + s[2]) * 0.5f, mz = (s[1] + s[3]) * 0.5f;
        if ((ox - mx) * nx + (oz - mz) * nz < 0.0f) nx = -nx, nz = -nz;
        /* (ground level with the face's top, or above it, counts: a face flush with the floor on the car's side or
         * buried under it, such as a stair block's back hidden inside the next one or a ledge's far edge, is no wall) */
        float foot;
        if (!ground_near(mx + nx * 0.8f, mz + nz * 0.8f, ymax + BURIED_DU, -1e30f, &foot, NULL)) foot = floor_lo;
        if (ymax - foot <= STEP_DU) continue; /* (a step: the wheels climb it) */
        y = fmaxf(ymin + 0.01f, fminf(ymax - 0.01f, foot + STEP_DU + 0.1f));
        int post[2];
        if (!tri_slice_ends(t, y, s, post)) continue;
        if ((s[2] - s[0]) * (s[2] - s[0]) + (s[3] - s[1]) * (s[3] - s[1]) < 1e-6f) continue;
        if (hit_log()) fprintf(stderr, "wseg: (%.1f,%.1f)-(%.1f,%.1f) y=%.1f..%.1f foot=%.2f kind=%d posts=%d%d\n", (double)s[0], (double)s[1], (double)s[2], (double)s[3], (double)ymin, (double)ymax, (double)foot, kind, post[0], post[1]);
        out[n].ax = s[0], out[n].az = s[1], out[n].bx = s[2], out[n].bz = s[3];
        out[n].post[0] = post[0], out[n].post[1] = post[1];
        n++;
      }
    }
  return n;
}

#define HIT_PTS_MAX 16

/* CHit::CourseHit (this = the machine's CHit, +0x90): the car's outline (its points at +0x94, (z, x) pairs in mm,
 * [[+0x88] + 0x40] + 1 of them) against the map's walls. It fills SHitPushBack (+0x44) as the arcade's does, so
 * CMachine::WallReaction bounces the car, rubs and sparks as on the course: +0x44 the hit, +0x50 the contact (x, y, z),
 * +0x5c the push out (x, y, z), +0x68 its direction, +0x74 that direction times the speed into the wall (+0x80, mm/s,
 * from the velocity at +0x1b0 (z, x)); the outline and its centre (+0x1a4, x y z) move by the push. */
static void course_hit(uint32_t h) {
  uint32_t shape = M32(h + 0x88u);
  int n = shape ? (int)M32(shape + 0x40u) + 1 : 0;
  if (n < 2 || n > HIT_PTS_MAX) n = 0;
  float px[HIT_PTS_MAX], pz[HIT_PTS_MAX];
  float x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
  for (int i = 0; i < n; ++i) {
    pz[i] = MF(h + 0x94u + 8u * (uint32_t)i) * 0.01f;
    px[i] = MF(h + 0x98u + 8u * (uint32_t)i) * 0.01f;
    x0 = fminf(x0, px[i]), x1 = fmaxf(x1, px[i]), z0 = fminf(z0, pz[i]), z1 = fmaxf(z1, pz[i]);
  }
  float cx = 0.0f, cz = 0.0f;
  for (int i = 0; i < n; ++i) cx += px[i], cz += pz[i];
  if (n) cx /= (float)n, cz /= (float)n;
  /* the side the car was on: its centre a step ago (the machine's last position, mm) */
  float ox = MF(N.m + 0xaa4u) * 0.01f, oz = MF(N.m + 0xaacu) * 0.01f;
  float floor_lo = 1e30f, floor_hi = -1e30f;
  for (int k = 0; k < 4; ++k) {
    float f = N.init[k] ? N.vh[k] : MF(N.m + 0xa9cu) * 0.01f;
    floor_lo = fminf(floor_lo, f), floor_hi = fmaxf(floor_hi, f);
  }

  float push_x = 0.0f, push_z = 0.0f, cont_x = 0.0f, cont_z = 0.0f;
  int hit = 0;
  if (n) {
    float mg = 3.0f;
    wseg seg[WSEG_MAX];
    int ns = gather_walls(fminf(x0, ox) - mg, fminf(z0, oz) - mg, fmaxf(x1, ox) + mg, fmaxf(z1, oz) + mg, floor_lo, floor_hi + WALL_TOP_DU, ox, oz, seg);
    for (int it = 0; it < 4 && ns; ++it) {
      float best = 0.0f, bnx = 0.0f, bnz = 0.0f, bcx = 0.0f, bcz = 0.0f;
      for (int s = 0; s < ns; ++s) {
        float dx = seg[s].bx - seg[s].ax, dz = seg[s].bz - seg[s].az;
        float len = sqrtf(dx * dx + dz * dz);
        if (len < 1e-3f) continue;
        float tx = dx / len, tz = dz / len, nx = -tz, nz = tx;
        float side = (ox - seg[s].ax) * nx + (oz - seg[s].az) * nz;
        if (fabsf(side) < 1e-3f) side = (cx - seg[s].ax) * nx + (cz - seg[s].az) * nz;
        if (side < 0.0f) nx = -nx, nz = -nz;
        /* the outline's points through the wall: the line to them from where the car's centre was crosses it (so a
         * corner's other face, whose line runs on past the corner, never pulls a nose round it into the building) */
        float od = side < 0.0f ? -side : side;
        for (int i = 0; i < n; ++i) {
          float rx = px[i] - seg[s].ax, rz = pz[i] - seg[s].az;
          float d = rx * nx + rz * nz;
          if (d >= 0.0f || -d > 60.0f) continue;
          float u = od / (od - d); /* (where the line from the centre meets the wall's line) */
          float t = ((ox - seg[s].ax) + (px[i] - ox) * u) * tx + ((oz - seg[s].az) + (pz[i] - oz) * u) * tz;
          if (t < 0.0f || t > len) continue;
          if (-d > best) best = -d, bnx = nx, bnz = nz, bcx = px[i], bcz = pz[i];
        }
        /* the wall's ends inside the outline (a post, a corner into the car's side): out along the nearest edge. Only
         * an upright end: where the face slopes into the ground (a ramp's side, its slope under the car) the car drives
         * up the slope there rather than into an end */
        for (int e = 0; e < 2; ++e) {
          if (!seg[s].post[e]) continue;
          float ex = e ? seg[s].bx : seg[s].ax, ez = e ? seg[s].bz : seg[s].az;
          float dmin = 1e30f, enx = 0.0f, enz = 0.0f;
          int inside = 1;
          for (int i = 0; i < n && inside; ++i) {
            int j = (i + 1) % n;
            float qx = px[j] - px[i], qz = pz[j] - pz[i];
            float ql = sqrtf(qx * qx + qz * qz);
            if (ql < 1e-4f) continue;
            float onx = qz / ql, onz = -qx / ql; /* (one of its normals: made the outward one by the centre) */
            if ((cx - px[i]) * onx + (cz - pz[i]) * onz > 0.0f) onx = -onx, onz = -onz;
            float dd = -((ex - px[i]) * onx + (ez - pz[i]) * onz); /* (inside: positive) */
            if (dd < 0.0f) inside = 0;
            else if (dd < dmin) dmin = dd, enx = -onx, enz = -onz;
          }
          if (inside && dmin < 1e29f && dmin > best) best = dmin, bnx = enx, bnz = enz, bcx = ex, bcz = ez;
        }
      }
      if (best <= 0.0f) break;
      if (hit_log()) fprintf(stderr, "chit: it=%d ns=%d best=%.2f n=(%.2f,%.2f) at=(%.1f,%.1f) o=(%.1f,%.1f) c=(%.1f,%.1f) floor=%.1f..%.1f\n", it, ns, (double)best, (double)bnx, (double)bnz, (double)bcx, (double)bcz, (double)ox, (double)oz, (double)cx, (double)cz, (double)floor_lo, (double)floor_hi);
      float d = best + 0.01f;
      if (!hit) cont_x = bcx, cont_z = bcz;
      hit = 1;
      push_x += bnx * d, push_z += bnz * d;
      for (int i = 0; i < n; ++i) px[i] += bnx * d, pz[i] += bnz * d;
      cx += bnx * d, cz += bnz * d;
      ox += bnx * d, oz += bnz * d;
    }
  }
  float pl = sqrtf(push_x * push_x + push_z * push_z);
  if (!hit || pl < 1e-6f) {
    W8(h + 0x44u, 0);
    for (uint32_t o = 0x48u; o <= 0x80u; o += 4) WF(h + o, 0.0f);
    W16(h + 0x84u, 0);
    return;
  }
  float nx = push_x / pl, nz = push_z / pl;
  float vz = MF(h + 0x1b0u), vx = MF(h + 0x1b4u);
  float into = -(vx * nx + vz * nz);
  if (into < 0.0f) into = 0.0f;
  float pxm = push_x * 100.0f, pzm = push_z * 100.0f;
  W8(h + 0x44u, 1);
  WF(h + 0x48u, 0.0f), WF(h + 0x4cu, 0.0f);
  WF(h + 0x50u, cont_x * 100.0f), WF(h + 0x54u, MF(h + 0x1a8u)), WF(h + 0x58u, cont_z * 100.0f);
  WF(h + 0x5cu, pxm), WF(h + 0x60u, 0.0f), WF(h + 0x64u, pzm);
  WF(h + 0x68u, nx), WF(h + 0x6cu, 0.0f), WF(h + 0x70u, nz);
  WF(h + 0x74u, nx * into), WF(h + 0x78u, 0.0f), WF(h + 0x7cu, nz * into);
  WF(h + 0x80u, into);
  W16(h + 0x84u, 0);
  for (int i = 0; i < n; ++i) {
    WF(h + 0x94u + 8u * (uint32_t)i, MF(h + 0x94u + 8u * (uint32_t)i) + pzm);
    WF(h + 0x98u + 8u * (uint32_t)i, MF(h + 0x98u + 8u * (uint32_t)i) + pxm);
  }
  WF(h + 0x1a4u, MF(h + 0x1a4u) + pxm);
  WF(h + 0x1acu, MF(h + 0x1acu) + pzm);
}

/* ------------------------------------------------------------------------------------------------ the overrides */

static int override(uint32_t fn) {
  if (!N.on) return 0;
  uint32_t sp = esp; /* (rc_cpu.esp: the return address; the arguments above it) */
  if (fn == RCF_TOUCH_SETPLAIN_ADDR) { /* (not answered: it counts the wheels for GetY_OfNeighbor) */
    N.wheel = 0;
    return 0;
  }
  if (fn == RCF_SLIT_GETY_ADDR) {
    if (M32(sp + 4) != N.m + 0x7b4u) return 0; /* (another car's slit: none on a custom map) */
    uint32_t v = M32(sp + 8);
    float z = MF(v) * 0.01f, x = MF(v + 4) * 0.01f;
    float y = chassis_ground(N.wheel++ & 3, x, z);
    fpush((fpt)(y * 100.0f));
    esp = sp + 4;
    return 1;
  }
  if (fn == RCF_HIT_COURSEHIT_ADDR) {
    if (M32(sp + 4) != N.m + 0x90u) return 0;
    course_hit(N.m + 0x90u);
    esp = sp + 4;
    return 1;
  }
  if (fn == RCF_MC_ROADDIRECT_ADDR) { /* float RoadDirect(float): no road to turn the car to */
    if (M32(sp + 4) != N.m) return 0;
    fpush(0);
    esp = sp + 4;
    return 1;
  }
  if (fn == RCF_MC_ROADSIDEPUSH_ADDR) { /* CVector3 RoadSidePush() (the result's address first, popped: ret 4) */
    uint32_t res = M32(sp + 4);
    if (M32(sp + 8) != N.m) return 0;
    WF(res, 0.0f), WF(res + 4, 0.0f), WF(res + 8, 0.0f);
    eax = res;
    esp = sp + 8;
    return 1;
  }
  if (fn == RCF_SLIT_LIMITREVERSE_ADDR) { /* bool LimitReverse(CVector3 *out, ...): never over the start */
    if (M32(sp + 4) != N.m + 0x7b4u) {
      if (!N.warned++) fprintf(stderr, "cmapphys: LimitReverse on %#x, not the machine's slit %#x\n", M32(sp + 4), N.m + 0x7b4u);
      return 0;
    }
    uint32_t out = M32(sp + 8);
    WF(out, 0.0f), WF(out + 4, 0.0f), WF(out + 8, 0.0f);
    eax = 0;
    esp = sp + 4;
    return 1;
  }
  if (fn == RCF_SLIT_CONSIST_ADDR) { /* the course tracker stays where the car started: it has no course to follow */
    if (M32(sp + 4) != N.m + 0x7b4u) return 0;
    esp = sp + 4;
    return 1;
  }
  return 0;
}

/* ------------------------------------------------------------------------------------------------ placing the machine */

/* a call into the recompiled code between steps (the emulated stack is free then) */
static uint32_t ncall(uint32_t fn, int n, ...) {
  uint32_t a[8];
  va_list ap;
  va_start(ap, n);
  for (int i = 0; i < n; i++) a[i] = va_arg(ap, uint32_t);
  va_end(ap);
  esp = RC_STACK_TOP - 0x1000 - 4 * (uint32_t)n - 4;
  W32(esp, 0x20200000u);
  for (int i = 0; i < n; i++) W32(esp + 4 + 4 * (uint32_t)i, a[i]);
  rc_dispatch(fn);
  return eax;
}

/* What CMachine::SetFirstPos does with a point on the course, with the map's own: the yaw's matrix (+0xa0c, its
 * transpose +0xa4c, the CAngle +0xa94), the ground's plane (+0x9f0: normal, point), the position (+0xa98, last +0xaa4)
 * at the ride height the machine had, at rest; CBody::SetFirst, SetNextSystem (the wheels' ground: ours), CBody::SetFirst
 * again, CHit::SetFirstPos, CCamEff::SetFirst. The course tracker (+0x7b4) is left where it was. */
int cmapphys_place(const float pos_du[3], float yaw) {
  if (!N.on) return 0;
  uint32_t m = N.m;
  float g;
  if (!ground_near(pos_du[0], pos_du[2], pos_du[1] + 20.0f, -1e9f, &g, NULL) && !ground_near(pos_du[0], pos_du[2], 1e9f, -1e9f, &g, NULL))
    g = pos_du[1];
  float ride = MF(m + 0xa9cu) - MF(m + 0xa00u); /* (mm above the plane's point) */
  if (!isfinite(ride) || ride < 0.0f || ride > 3000.0f) ride = 500.0f;
  float phi = yaw + 3.14159265f; /* (the display's yaw is the machine's turned half round) */
  float c = cosf(phi), s = sinf(phi);
  const float R[3][3] = { { c, 0.0f, -s }, { 0.0f, 1.0f, 0.0f }, { s, 0.0f, c } };
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) {
      WF(m + 0xa0cu + 16u * (uint32_t)i + 4u * (uint32_t)j, R[i][j]);
      WF(m + 0xa4cu + 16u * (uint32_t)i + 4u * (uint32_t)j, R[j][i]);
    }
  for (int i = 0; i < 3; ++i) WF(m + 0xa0cu + 48u + 4u * (uint32_t)i, 0.0f), WF(m + 0xa4cu + 48u + 4u * (uint32_t)i, 0.0f);
  float turns = phi / 6.2831853f;
  turns -= floorf(turns);
  W16(m + 0xa94u, (uint32_t)(int)(turns * 65536.0f) & 0xffffu);
  const float x = pos_du[0] * 100.0f, y = g * 100.0f, z = pos_du[2] * 100.0f;
  WF(m + 0x9f0u, 0.0f), WF(m + 0x9f4u, 1.0f), WF(m + 0x9f8u, 0.0f);
  WF(m + 0x9fcu, x), WF(m + 0xa00u, y), WF(m + 0xa04u, z), W32(m + 0xa08u, 0);
  WF(m + 0xa98u, x), WF(m + 0xa9cu, y + ride), WF(m + 0xaa0u, z);
  WF(m + 0xaa4u, x), WF(m + 0xaa8u, y + ride), WF(m + 0xaacu, z);
  static const uint32_t ZERO[] = { 0xab0u, 0xab4u, 0xab8u, 0xabcu, 0xac0u, 0xac4u, 0xac8u, 0xaccu, 0xad0u, 0xa90u,
                                   0x760u, 0x764u, 0x768u, 0x7a8u, 0x7acu, 0x7b0u };
  for (size_t i = 0; i < sizeof ZERO / sizeof ZERO[0]; ++i) W32(m + ZERO[i], 0);
  for (int k = 0; k < 4; ++k) N.init[k] = 0;
  ncall(RCF_BODY_SETFIRST_ADDR, 3, m + 0x3b8u, m + 0xa0cu, m + 0xa98u);
  ncall(RCF_MC_SETNEXTSYSTEM_ADDR, 1, m);
  ncall(RCF_BODY_SETFIRST_ADDR, 3, m + 0x3b8u, m + 0xa0cu, m + 0xa98u);
  ncall(RCF_HIT_SETFIRSTPOS_ADDR, 3, m + 0x90u, m + 0x3c8u, m + 0x408u);
  ncall(RCF_CAMEFF_SETFIRST_ADDR, 1, m + 0xb60u);
  if (getenv("MT3DX_CMAP_LOG"))
    fprintf(stderr, "cmapphys: placed at (%.1f, %.1f, %.1f) du, yaw %.2f, ground %.2f, ride %.0f mm\n", (double)pos_du[0], (double)pos_du[1],
            (double)pos_du[2], (double)yaw, (double)g, (double)ride);
  return 1;
}
#endif
