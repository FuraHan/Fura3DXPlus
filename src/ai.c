#include "ai.h"
#include "cardlc.h"
#include <math.h>
#include <string.h>

typedef struct {
  float side_g;          /* the side force it takes a bend at (m/s^2; the car gives 46 at the most, fast real drivers use 35 to 45) */
  float hands;           /* the side force it can hold the car at; less than it goes in with: it runs wide */
  float blunder;         /* into a bend faster than it means to: by up to this share, times its roughness */
  float brake_g;         /* how hard, so how late, it brakes for a bend or a car (m/s^2; the brakes give about 15) */
  float traffic_margin;  /* extra lateral clearance around traffic (mm) */
  float wall_margin_mm;  /* the car's middle to a wall, at least (mm; half a car is 940), more in a slide */
  float see_s;           /* traffic is noticed this long before it would be reached (s) */
  float misjudge_mm;     /* how far off it may take a traffic car's place across the road (mm): the one mistake that costs real time, 0.8 % of the pace a hit in 10 km */
  float push_s;          /* against a bumper this long: back off (s) */
  int react_frames;      /* frames between two looks at the road ahead (60 Hz) */
  float dodge_lat_mps;   /* the fastest it moves across the road (m/s) */
  float rough[2];        /* the arcade's chart of driving styles, each driver somewhere in its level's part of it: smooth (0) to rough (1): walls, traffic */
  float wild[2];         /* ... cool (0) to wild (1): the other racers */
} ai_profile;

static const ai_profile PROFILES[AI_DIFF_COUNT] = {
  /* EASY   */ { 34.0f, 33.0f, 4.5f, 12.5f, 500.0f, 1750.0f, 0.75f, 1800.0f, 0.6f, 15, 6.2f, { 0.60f, 1.00f }, { 0.00f, 0.35f } },
  /* NORMAL */ { 38.0f, 36.0f, 3.0f, 14.5f, 500.0f, 1650.0f, 1.2f, 1800.0f, 0.5f, 11, 7.0f, { 0.40f, 0.80f }, { 0.15f, 0.50f } },
  /* HARD   */ { 38.0f, 39.0f, 2.0f, 14.5f, 500.0f, 1550.0f, 2.1f, 1800.0f, 0.4f,  8, 7.8f, { 0.25f, 0.60f }, { 0.35f, 0.75f } },
  /* EXPERT */ { 38.0f, 41.0f, 2.0f, 14.5f, 450.0f, 1450.0f, 2.6f, 1400.0f, 0.3f,  5, 8.6f, { 0.10f, 0.40f }, { 0.50f, 0.90f } },
  /* ACE    */ { 38.0f, 42.6f, 3.0f, 14.5f, 400.0f, 1350.0f, 3.0f,    0.0f, 0.2f,  3, 9.4f, { 0.00f, 0.20f }, { 0.70f, 1.00f } },
};

static const char *const DIFF_NAMES[AI_DIFF_COUNT] = {
  "EASY", "NORMAL", "HARD", "EXPERT", "ACE"
};

const char *ai_diff_name(int diff) {
  if (diff < 0) diff = 0;
  if (diff >= AI_DIFF_COUNT) diff = AI_DIFF_COUNT - 1;
  return DIFF_NAMES[diff];
}

const char *ai_style_name(const ai_slot *a) {
  if (a->wild >= 0.5f) return a->rough >= 0.5f ? "WILD/ROUGH" : "WILD/SMOOTH";
  return a->rough >= 0.5f ? "COOL/ROUGH" : "COOL/SMOOTH";
}

static unsigned xorshift(unsigned *s) {
  unsigned x = *s ? *s : 0x27D4EB2Du;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  *s = x;
  return x;
}

#define MY_HALF_W 940.0f /* mm */
#define MY_LEN 4600.0f
#define LANE 3600.0f   /* mm */
#define TOP_V 120.0f /* m/s: more than any car does, the pedal stays down */

static float clampf(float v, float lo, float hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

static float rand01(unsigned *rng) {
  return (float)(xorshift(rng) & 0xFFFFu) / 65535.0f;
}

int ai_level(int setting, unsigned *rng) {
  return setting == AI_RANDOM ? (int)(xorshift(rng) % AI_DIFF_COUNT) : setting;
}
int ai_level_between(int lowest, int highest, unsigned *rng) { return lowest + (int)(xorshift(rng) % (unsigned)(highest - lowest + 1)); }

void ai_reset(ai_slot *a, int seat, int difficulty, unsigned seed) {
  memset(a, 0, sizeof *a);
  a->seat = seat;
  a->diff = difficulty < 0 ? 0 : difficulty >= AI_DIFF_COUNT ? AI_DIFF_COUNT - 1 : difficulty;
  a->rng = seed ^ (unsigned)(seat * 2654435761u + 0x9E3779B9u);
  /* Mix extra steps so consecutive seeds produce distinct bot personalities */
  xorshift(&a->rng);
  xorshift(&a->rng);
  /* Stagger preferred open-highway lanes across seats so cars fan out instead of forming a conga line */
  static const float SEAT_LANE[12] = { -0.55f, 0.55f, -0.15f, 0.25f, 0.4f, -0.4f, 0.7f, -0.7f, 0.05f, 0.6f, -0.6f, -0.3f };
  a->pref_lane = clampf(SEAT_LANE[(unsigned)seat % 12] + (rand01(&a->rng) - 0.5f) * 0.55f, -0.82f, 0.82f);
  const ai_profile *pr = &PROFILES[a->diff];
  a->rough = pr->rough[0] + (pr->rough[1] - pr->rough[0]) * rand01(&a->rng);
  a->wild = pr->wild[0] + (pr->wild[1] - pr->wild[0]) * rand01(&a->rng);
  a->over = 1.0f;
}

/* is that racer on its team? */
static int mate(const ai_slot *a, const car_ai_obs *o) { return a->team && o->kind == 1 && o->team == a->team; }

/* a car's rear bumper to our nose, m, when it is in our way (else 99; one we are alongside of is not: we go on past it) */
static float bumper_gap(const car_ai_obs *o, float odo, float sx, float extra_mm) {
  const float gap = ((o->odo - odo) - 0.5f * (o->len_mm + MY_LEN)) * 0.001f;
  if (gap < -1.2f || fabsf(o->sx - sx) > MY_HALF_W + o->half_w_mm + extra_mm) return 99.0f;
  return fmaxf(gap, 0.0f);
}

/* counters for the ai_bench log: what each sudden loss of speed was against, and how long traffic is pushed */
static void telemetry(ai_slot *a, float v, float odo, float sx, const car_ai_obs *obs, int n_obs) {
  int near[2] = { 0, 0 }, push = 0, touch = 0, friend = 0;
  for (int i = 0; i < n_obs; ++i) {
    if (obs[i].kind == 1 && obs[i].seat == a->seat) continue;
    if (fabsf(obs[i].odo - odo) < 0.5f * (obs[i].len_mm + MY_LEN) + 1500.0f && fabsf(obs[i].sx - sx) < MY_HALF_W + obs[i].half_w_mm + 700.0f) near[obs[i].kind != 0] = 1;
    if (obs[i].kind == 0 && bumper_gap(&obs[i], odo, sx, -300.0f) < 0.8f) push = 1;
    if (obs[i].kind != 0) {
      const float dz = obs[i].odo - odo;
      const int bit = 1 << (obs[i].seat & 31);
      const int near_it = fabsf(dz) < MY_LEN + 150.0f && fabsf(obs[i].sx - sx) < 2.0f * MY_HALF_W + 120.0f;
      touch |= near_it, friend |= near_it && mate(a, &obs[i]);
      if (dz > 6000.0f) a->was_ahead |= bit;
      else if (dz < -6000.0f && a->was_ahead & bit) a->was_ahead &= ~bit, a->passes++;
    }
  }
  a->push_ticks = push ? a->push_ticks + 1 : 0;
  a->push_total += push;
  if (a->push_ticks > a->push_max) a->push_max = a->push_ticks;
  if (a->hit_cd > 0) a->hit_cd--;
  if (touch && a->touch_cd <= 0) a->touches++, a->mate_touches += friend;
  a->touch_cd = touch ? 30 : a->touch_cd - 1;
  if (a->prev_v - v > 1.5f && a->hit_cd == 0) { /* (the brakes take about 0.25 m/s a frame) */
    if (near[0]) a->traffic_hits++;
    else if (near[1]) a->rival_hits++;
    else a->barrier_hits++;
    a->hit_cd = 30;
  }
  a->prev_v = v;
}

/* ---- how the car goes round ----
 * Measured on the car itself and on the arcade's ghosts: it goes round a bend as hard as it slides (the angle between where it points and where it goes),
 * its nose turns with the wheel, TURN_S late, and a new angle is there about LAG_S after it is asked for. */
#define TURN 1.67f   /* rad/s at full lock ... */
#define TURN_V 65.0f /* ... and no more than this / its speed */
#define TURN_S 0.14f
#define LAG_S 0.16f
#define SLIDES 10
static const float SLIDE_F[SLIDES] = { 0, 7.3f, 14.5f, 18.8f, 22.4f, 26.2f, 31.0f, 35.7f, 40.0f, 46.0f }; /* m/s^2 */
static const float SLIDE_A[SLIDES] = { 0, 0.0349f, 0.0698f, 0.1134f, 0.1658f, 0.2269f, 0.3054f, 0.3927f, 0.4974f, 0.6632f }; /* rad */
static float slide_curve(const float *from, const float *to, float x) {
  const float f = fminf(fabsf(x), from[SLIDES - 1]);
  int i = 0;
  while (i < SLIDES - 2 && f >= from[i + 1]) ++i;
  return copysignf(to[i] + (to[i + 1] - to[i]) * (f - from[i]) / (from[i + 1] - from[i]), x);
}
static float slide_for(float force) { return slide_curve(SLIDE_F, SLIDE_A, force); }
static float force_of(float slide) { return slide_curve(SLIDE_A, SLIDE_F, slide); }

/* ---- the road ahead ---- */
#define ROWS AI_PATH_ROWS
#define COLS 65           /* across: the car is in the middle one */
#define COL_MM 600.0f
#define WALL_COST 1000.0f /* (more than any traffic: a car is hit rather than a wall) */
#define CAR_COST 260.0f
#define EARLY_S 0.7f
#define FAR_COST 400.0f
#define SOFT_COST 30.0f
#define MATE_ROOM 900.0f  /* mm it likes to have beside a car of its own team */
#define HALF_LEN 2.3f    /* m */
#define TOUCH_MM 1100.0f /* the middle of the car this near to a wall: it scrapes it */

/* the narrowest walls between from_m and to_m ahead, wall_mm kept from each (their middle when nothing is left) */
static void corridor(const car_road_info *road, float from_m, float to_m, float wall_mm, float *lo, float *hi) {
  const float step = CAR_ROAD_STEP * 0.001f;
  int a = (int)(fmaxf(from_m, 0.0f) / step), b = (int)ceilf(to_m / step);
  if (a > CAR_ROAD_AHEAD - 1) a = CAR_ROAD_AHEAD - 1;
  if (b > CAR_ROAD_AHEAD - 1) b = CAR_ROAD_AHEAD - 1;
  float l = road->lo[a], h = road->hi[a];
  for (int i = a + 1; i <= b; ++i) l = fmaxf(l, road->lo[i]), h = fminf(h, road->hi[i]);
  l += wall_mm, h -= wall_mm;
  if (l > h) l = h = 0.5f * (l + h);
  *lo = l, *hi = h;
}

/* the island n between from_m and to_m ahead, wall_mm added to each side; 0: none */
static int island(const car_road_info *road, int n, float from_m, float to_m, float wall_mm, float *lo, float *hi) {
  const float step = CAR_ROAD_STEP * 0.001f;
  *lo = 1e9f, *hi = -1e9f;
  for (int i = (int)(fmaxf(from_m, 0.0f) / step); i <= (int)ceilf(to_m / step) && i < CAR_ROAD_AHEAD; ++i)
    *lo = fminf(*lo, road->isl_lo[n][i]), *hi = fmaxf(*hi, road->isl_hi[n][i]);
  if (*lo >= *hi) return 0;
  *lo -= wall_mm, *hi += wall_mm;
  return 1;
}

/* toll gates ahead: two things or more side by side in the road */
static int gates(const car_road_info *road) {
  for (int i = 0; i < CAR_ROAD_AHEAD; ++i) {
    int c = 0;
    for (int n = 0; n < CAR_ROAD_ISLANDS; ++n) c += road->isl_lo[n][i] < road->isl_hi[n][i];
    if (c > 1) return 1;
  }
  return 0;
}

/* the road's bend at d metres ahead, 1/m: the mean of what is up to back before and on after it, the nearer the more */
static float bend(const car_road_info *road, float d, float back, float on) {
  const float step = CAR_ROAD_STEP * 0.001f;
  float sum = 0.0f;
  for (int side = 0; side < 2; ++side)
    for (int i = 0; i < 8; ++i) {
      const float u = ((float)i + 0.5f) / 8.0f, reach = side ? on : -back;
      sum += (1.0f - u) * fabsf(reach) * road->k[(int)clampf((d + u * reach) / step, 0.0f, CAR_ROAD_AHEAD - 2)];
    }
  return sum / (4.0f * (back + on));
}

/* how far to one side the car can get in t seconds, moving that way at v now, top speed across vmax, reached at acc */
static float across_by(float v, float vmax, float acc, float t) {
  const float up = fmaxf(vmax - v, 0.0f) / acc;
  return t < up ? v * t + 0.5f * acc * t * t : v * up + 0.5f * acc * up * up + vmax * (t - up);
}

/* ---- the line: the least bent way through the rows ahead ----
 * x[1..ROWS] (m, + right) so that the sum of (h^2 * its bend)^2 + JERK * (h^2 * the change of its bend)^2 + mu * (x - goal)^2 is the least, each x[r] within
 * lo[r]..hi[r]; x[0] is the car, slope how it moves across, k_now how it goes round. Cutting a bend from its outside over its inside to its outside is what
 * comes of it, and is where real drivers have their speed from; the change costs because a slide takes its time to build. */
static void line(const float *k, const float *lo, const float *hi, const float *goal, float mu, float h, float x0, float slope, float k_now, float *x) {
  float A[ROWS][ROWS] = {{ 0 }}, b[ROWS], M[ROWS][ROWS], q[ROWS];
  float c[ROWS + 1][4] = {{ 0 }}, rhs[ROWS + 1]; /* row i of the bends: the sum of c[i][n] * x[i + 1 - n] is rhs[i] on a straight way */
  int side[ROWS] = { 0 }; /* held at its lo (-1), its hi (1), free (0) */
  for (int i = 0; i < ROWS; ++i) {
    A[i][i] = mu, b[i] = mu * goal[i + 1], rhs[i] = h * h * k[i];
    c[i][0] = 1.0f;
    if (i == 0) c[i][0] = 2.0f, rhs[i] += 2.0f * (x0 + h * slope); /* (it starts with a direction, not with a row before it: half of h^2 k is what it does there) */
    if (i >= 1) c[i][1] = -2.0f;
    if (i == 1) rhs[i] -= x0;
    if (i >= 2) c[i][2] = 1.0f;
  }
  for (int i = 0; i < ROWS; ++i)
    for (int jerk = 0; jerk < 2; ++jerk) {
      float g[4], r = rhs[i];
      for (int n = 0; n < 4; ++n) g[n] = c[i][n] - (jerk && i && n ? c[i - 1][n - 1] : 0.0f);
      if (jerk) r -= i ? rhs[i - 1] : h * h * k_now;
      const float w = jerk ? 4.0f : 1.0f;
      for (int u = 0; u < 4 && u <= i; ++u) {
        b[i - u] += w * g[u] * r;
        for (int n = 0; n < 4 && n <= i; ++n) A[i - u][i - n] += w * g[u] * g[n];
      }
    }
  for (int turn = 0; turn < 10; ++turn) { /* which rows are at a bound: tried until it holds */
    for (int i = 0; i < ROWS; ++i) {
      q[i] = b[i];
      for (int j = 0; j < ROWS; ++j) M[i][j] = A[i][j];
      if (side[i]) {
        for (int j = 0; j < ROWS; ++j) M[i][j] = i == j ? 1.0f : 0.0f;
        q[i] = side[i] < 0 ? lo[i + 1] : hi[i + 1];
      }
    }
    for (int i = 0; i < ROWS; ++i) /* (three off the diagonal at the most) */
      for (int r = i + 1; r < ROWS && r <= i + 3; ++r) {
        const float f = M[r][i] / M[i][i];
        if (f == 0.0f) continue;
        for (int j = i; j < ROWS && j <= i + 3; ++j) M[r][j] -= f * M[i][j];
        q[r] -= f * q[i];
      }
    for (int i = ROWS - 1; i >= 0; --i) {
      for (int j = i + 1; j < ROWS && j <= i + 3; ++j) q[i] -= M[i][j] * q[j];
      q[i] /= M[i][i];
    }
    int same = 1;
    for (int i = 0; i < ROWS; ++i) {
      int s = 0;
      if (!side[i]) s = q[i] < lo[i + 1] - 1e-3f ? -1 : q[i] > hi[i + 1] + 1e-3f ? 1 : 0;
      else {
        float g = -b[i];
        for (int j = 0; j < ROWS; ++j) g += A[i][j] * q[j];
        s = (side[i] < 0 ? g >= 0.0f : g <= 0.0f) ? side[i] : 0;
      }
      if (s != side[i]) side[i] = s, same = 0;
    }
    if (same) break;
  }
  x[0] = x0;
  for (int i = 0; i < ROWS; ++i) x[i + 1] = clampf(q[i], lo[i + 1], hi[i + 1]);
}

/* the bend of a line in each row, 1/m (+ left), and the speed it allows there: side_g to the side, brakes brake_g */
static void line_speeds(const float *k, const float *x, float h, float slope, float side_g, float brake_g, float top, float *kx, float *v) {
  for (int i = 0; i < ROWS; ++i) {
    const float turn = i ? x[i - 1] - 2.0f * x[i] + x[i + 1] : 2.0f * (x[1] - x[0] - h * slope);
    kx[i] = k[i] / fmaxf(1.0f + k[i] * x[i], 0.5f) - turn / (h * h);
  }
  kx[ROWS] = k[ROWS];
  float slide[ROWS + 1];
  for (int i = 0; i <= ROWS; ++i) { /* (the car is not that quick to follow every turn of it: the mean with the rows beside it) */
    const float kk = 0.5f * kx[i] + 0.25f * (kx[i ? i - 1 : 0] + kx[i < ROWS ? i + 1 : i]);
    v[i] = fminf(top, sqrtf(side_g / fmaxf(fabsf(kk), 1e-4f)));
    slide[i] = slide_for(v[i] * v[i] * kk);
  }
  /* from one slide to the next, on a road that turns too: no faster than its nose comes round */
  for (int i = 0; i + 3 <= ROWS; ++i) {
    const float turn_k = ((slide[i + 3] - slide[i]) / h + 0.5f * (kx[i] + kx[i + 3]) + kx[i + 1] + kx[i + 2]) / 3.0f;
    const float most = fmaxf(sqrtf(1.35f * TURN_V / fmaxf(fabsf(turn_k), 1e-4f)), 20.0f); /* (1.35: it starts early and cuts what is left, measured) */
    for (int j = i; j <= i + 3; ++j) v[j] = fminf(v[j], most);
  }
  for (int i = ROWS - 1; i >= 0; --i) v[i] = fminf(v[i], sqrtf(v[i + 1] * v[i + 1] + 2.0f * brake_g * h));
}

/* the path d metres on from where it was planned: place across (m), the way it goes across there, its bend */
static float path_at(const ai_slot *a, float d, float *slope, float *k) {
  const float h = a->path_step, f = clampf(d / h, 0.0f, (float)ROWS - 0.001f);
  const int i = (int)f;
  const float u = f - (float)i, x0 = a->path[i], x1 = a->path[i + 1];
  const float m0 = i ? 0.5f * (x1 - a->path[i - 1]) : a->path_slope * h, m1 = i + 2 <= ROWS ? 0.5f * (a->path[i + 2] - x0) : x1 - x0;
  const float c2 = 3.0f * (x1 - x0) - 2.0f * m0 - m1, c3 = m0 + m1 - 2.0f * (x1 - x0);
  if (slope) *slope = (m0 + u * (2.0f * c2 + 3.0f * u * c3)) / h;
  if (k) *k = a->path_k[i] + u * (a->path_k[i + 1] - a->path_k[i]);
  return x0 + u * (m0 + u * (c2 + u * c3));
}

/* metres to, and speed at, the rows of the path d metres on */
static float path_v(const ai_slot *a, float d) {
  const float f = clampf(d / a->path_step, 0.0f, (float)ROWS - 0.001f);
  const int i = (int)f;
  return a->path_v[i] + (f - (float)i) * (a->path_v[i + 1] - a->path_v[i]);
}

/* Is the car o in the way while we are in row r (d metres on)? The metres to it when we are there (0 and less: beside or in it), 1e9: no */
static float meet(const ai_slot *a, const car_ai_obs *o, float odo, float v, float d, float step, const float *row_t, int r) {
  const float w = 0.6f, dz = (o->odo - odo) * 0.001f, dt = w * (row_t[r] - row_t[r - 1]), len = 0.5f * (o->len_mm + MY_LEN) * 0.001f;
  const float vo = o->kind == 1 && o->seat + 1 == a->foe ? fminf(o->speed_mps, v - 6.0f) : o->speed_mps; /* (the one it attacks: as if it were getting past, so it pulls out) */
  const float d0 = dz + vo * (row_t[r] - dt) - (d - w * step), d1 = dz + vo * (row_t[r] + dt) - (d + w * step);
  const float near = fminf(d0, d1) - len - 2.0f;
  if (near > EARLY_S * fmaxf(v - vo, 0.0f) || fmaxf(d0, d1) < -len - 1.0f) return 1e9f;
  return near;
}

/* does it know of that car? Itself and what is behind it not, traffic from see_s before it would be there on (hardly later than the brakes need) */
static int seen(const ai_slot *a, const car_ai_obs *o, float odo, float v) {
  const float dz = (o->odo - odo) * 0.001f, closing = v - o->speed_mps, len = 0.5f * (o->len_mm + MY_LEN) * 0.001f;
  if (o->kind == 1) return o->seat != a->seat && o->seat + 1 != a->lean && dz >= -len; /* (one it leans on it does not keep clear of) */
  return dz >= -len - 4.0f && (dz <= 25.0f || dz <= closing * fmaxf(a->see_s, closing / 20.0f * (1.0f - 0.9f * a->rough)));
}

/* Look for the cheapest way through the next ROWS steps of road (dynamic programming over a grid of places across the road): between the walls, past
 * the traffic and the rivals where they will be when we get there, no faster sideways than the car can go, as near as that allows to the line the
 * driver wants. Then the least bent line on that way's side of every car and wall is the path: a->path, its bend and the speeds it allows. Also
 * a->block_v / block_gap: the speed of, and the metres to, a traffic car it could not get past (block_gap 1e9: none), and a->tight_m, the metres to a
 * place it cannot reach in time. */
static void plan_path(ai_slot *a, const ai_profile *pr, const car_road_info *road, const car_ai_obs *obs, int n_obs,
                      float v, float odo, float wall_mm, float side_g, float brake_g, float top, const float *lane, float lane_w) {
  static float cost[ROWS + 1][COLS];
  static signed char from[ROWS + 1][COLS];
  static signed char hit[ROWS + 1][COLS];
  float row_t[ROWS + 1], acc_l[ROWS + 1], acc_r[ROWS + 1], k[ROWS + 1], lo_m[ROWS + 1], hi_m[ROWS + 1], goal[ROWS + 1], kx[ROWS + 1], vmax[ROWS + 1], way[ROWS + 1], tail[ROWS + 1];
  const float step = clampf(v * 0.25f, 7.0f, 20.0f), mid_c = (float)(COLS / 2), x0 = a->next_x, sx = 1000.0f * x0, slope = clampf(a->next_lat / fmaxf(v, 10.0f), -0.5f, 0.5f);
  const float d0 = v * LAG_S; /* (the plan starts where the car is by the time it can do something else) */
  const float lat_max = fminf(pr->dodge_lat_mps * (0.90f + 0.20f * a->wild), fmaxf(0.32f * v, 1.5f));
  const float margin = pr->traffic_margin * (1.22f - 0.42f * a->wild);
  const float soft = wall_mm - TOUCH_MM + 500.0f; /* (as near to a wall as it likes to be) */
  const float mu = lane_w * powf(10.0f * step * step / fmaxf(v * v, 400.0f), 2.0f); /* (what it gives for its lane: lane_w for 1 m off it is worth 10 m/s^2 for a row) */
  const int had = a->path_ok;
  const float had_d = (odo - a->path_odo) * 0.001f + d0;

  /* the line on an empty road */
  const float back = 1000.0f * HALF_LEN * fminf(TURN, TURN_V / fmaxf(v, 10.0f)) * step / fmaxf(v, 10.0f);
  float k_sum = 0.0f;
  for (int r = 0; r <= ROWS; ++r) {
    const float d = d0 + step * (float)r, t = step * (float)r / fmaxf(v, 10.0f);
    k[r] = bend(road, d, r ? step : 0.0f, step);
    const float wide = 1000.0f * HALF_LEN * slide_for(fminf(v * v * fabsf(k[r]), side_g)); /* (sideways it needs more room) */
    corridor(road, d - 0.5f * step, d + 0.5f * step, wall_mm + wide, &lo_m[r], &hi_m[r]);
    lo_m[r] *= 0.001f, hi_m[r] *= 0.001f;
    tail[r] = fmaxf(wide, r ? tail[r - 1] - back : 1000.0f * HALF_LEN * fabsf(road->nose)); /* (out of a bend it hangs out until the nose is round again) */
    k_sum += k[r];
    const float hold = v * v * k_sum / (float)(r + 1), sharp = fmaxf(0.9f * side_g, 15.0f); /* (what the bend itself takes of what it can do) */
    acc_l[r] = fmaxf(sharp - hold, 6.0f), acc_r[r] = fmaxf(sharp + hold, 6.0f);
    lo_m[r] = fminf(lo_m[r], x0 + across_by(a->next_lat, 9.0f, acc_r[r], t)), hi_m[r] = fmaxf(hi_m[r], x0 - across_by(-a->next_lat, 9.0f, acc_l[r], t)); /* (already nearer to the wall than it likes) */
    goal[r] = clampf(lane[r] * 0.001f, lo_m[r], hi_m[r]);
  }
  line(k, lo_m, hi_m, goal, mu, step, x0, slope, a->next_k, way);
  for (int r = 0; r <= ROWS; ++r) goal[r] = way[r];
  line_speeds(k, goal, step, slope, side_g * a->over, brake_g, top, kx, vmax);

  row_t[0] = LAG_S;
  float go = v; /* (slow after a crash or behind a car, it is soon faster than now: measured, 8 m/s^2 up to 40 m/s, none at 88) */
  for (int j = 0; j < COLS; ++j) cost[0][j] = j == COLS / 2 ? 0.0f : 1e9f, hit[0][j] = -1;
  for (int r = 1; r <= ROWS; ++r) {
    const float d = d0 + step * (float)r;
    go = sqrtf(go * go + 2.0f * step * clampf(0.165f * (88.0f - go), 0.0f, 8.0f));
    const float dt = step / clampf(vmax[r], 8.0f, fmaxf(go, 12.0f));
    row_t[r] = row_t[r - 1] + dt;
    float lo, hi;
    corridor(road, d - step, d + step, TOUCH_MM, &lo, &hi); /* (it takes the whole step to get across: be there one step early, leave one late) */
    int kmax = (int)(lat_max * dt * 1000.0f / COL_MM);
    if (kmax < 1) kmax = 1;
    if (kmax > 20) kmax = 20;
    const float k_cost = 5.0f * (COL_MM * 0.001f / (lat_max * dt)) * (COL_MM * 0.001f / (lat_max * dt));
    const float k0 = r == 1 ? a->next_lat * dt * 1000.0f / COL_MM : 0.0f;
    const float reach_l = sx - 1000.0f * across_by(-a->next_lat, lat_max, 0.85f * acc_l[r], row_t[r] - LAG_S) - 0.5f * COL_MM, reach_r = sx + 1000.0f * across_by(a->next_lat, lat_max, 0.85f * acc_r[r], row_t[r] - LAG_S) + 0.5f * COL_MM;
    const float keep_x = had ? 1000.0f * path_at(a, had_d + d, NULL, NULL) : 0.0f, want = 1000.0f * goal[r];
    /* (the slope of the line itself costs nothing) */
    const float k_line = (goal[r] - goal[r - 1]) * 1000.0f / COL_MM;

    for (int j = 0; j < COLS; ++j) {
      const float x = sx + ((float)j - mid_c) * COL_MM;
      float c = 1.0f * fabsf(x - want) * 0.001f;
      if (had) c += (0.25f + 0.35f * (1.0f - a->rough)) * fminf(fabsf(x - keep_x) * 0.001f, 3.0f);
      if (x < lo + tail[r]) c += WALL_COST + (lo + tail[r] - x) * 0.1f;
      else if (x > hi - tail[r]) c += WALL_COST + (x - hi + tail[r]) * 0.1f;
      else {
        const float edge = fminf(x - lo, hi - x);
        if (edge < soft) c += SOFT_COST * (1.0f - edge / soft) * (1.0f - edge / soft);
      }
      if (x < reach_l || x > reach_r) c += FAR_COST;
      hit[r][j] = -1;
      cost[r][j] = c;
    }
    for (int n = 0; n < CAR_ROAD_ISLANDS; ++n) {
      if (!island(road, n, d - step, d + step, TOUCH_MM, &lo, &hi)) continue;
      for (int j = 0; j < COLS; ++j) {
        const float x = sx + ((float)j - mid_c) * COL_MM, deep = fminf(x - lo, hi - x);
        if (deep > -tail[r]) cost[r][j] += WALL_COST + 0.1f * (deep + tail[r]);
        else if (deep > -soft) cost[r][j] += SOFT_COST * (1.0f + deep / soft) * (1.0f + deep / soft);
      }
    }
    for (int i = 0; i < n_obs; ++i) {
      const int rival = obs[i].kind == 1, friend = mate(a, &obs[i]);
      if (!seen(a, &obs[i], odo, v)) continue;
      const float near = meet(a, &obs[i], odo, v, d, step, row_t, r);
      if (near >= 1e8f) continue;
      const float now = near > 0.0f ? 0.6f : 1.0f; /* (out of its lane well before: a pass put off is a pass too late) */
      const float ox = obs[i].sx + (rival ? 0.0f : a->misjudge * clampf((v - obs[i].speed_mps) / 15.0f, 0.0f, 1.0f)), body = MY_HALF_W + obs[i].half_w_mm + 120.0f;
      const float wide = body + (friend ? MATE_ROOM : rival ? 350.0f - 200.0f * a->wild : margin);
      for (int j = 0; j < COLS; ++j) {
        const float lat = fabsf(sx + ((float)j - mid_c) * COL_MM - ox);
        if (rival && obs[i].seat + 1 == a->foe && a->foe_side && near <= 0.0f && (sx + ((float)j - mid_c) * COL_MM - ox) * (float)a->foe_side < 0.0f) cost[r][j] += 25.0f; /* (the side it has gone for) */
        if (lat >= wide) continue;
        if (lat < body) {
          cost[r][j] += (rival && !friend ? 0.35f : 1.0f) * now * CAR_COST * (1.0f - 0.5f * lat / body);
          if (near <= 0.0f && !rival) hit[r][j] = (signed char)i;
        } else {
          cost[r][j] += (rival && !friend ? 6.0f : 14.0f) * (1.0f - (lat - body) / (wide - body));
        }
      }
    }
    for (int j = 0; j < COLS; ++j) {
      float best = 1e9f;
      int bk = 0;
      for (int s = -kmax; s <= kmax; ++s) {
        if (j + s < 0 || j + s >= COLS) continue;
        const float turn = r == 1 ? (float)s + k0 : (float)s + k_line; /* (the first step goes on from how the car moves across now) */
        const float c = cost[r - 1][j + s] + (r == 1 ? 3.0f : 1.0f) * k_cost * turn * turn;
        if (c < best) best = c, bk = s;
      }
      cost[r][j] = best >= 1e9f ? 1e9f : best + cost[r][j];
      from[r][j] = (signed char)bk;
    }
  }

  int j = COLS / 2;
  for (int i = 0; i < COLS; ++i)
    if (cost[ROWS][i] < cost[ROWS][j]) j = i;
  a->block_gap = a->tight_m = 1e9f;
  a->plan_side = 0;
  a->block_v = 0.0f;
  for (int r = ROWS; r >= 1; --r) {
    const float x = sx + ((float)j - mid_c) * COL_MM, d = d0 + step * (float)r, xm = x * 0.001f;
    float lo, hi;
    if (hit[r][j] >= 0) {
      const car_ai_obs *o = &obs[(int)hit[r][j]];
      const float gap = ((o->odo - odo) - 0.5f * (o->len_mm + MY_LEN)) * 0.001f;
      if (gap > -1.2f) a->block_gap = fmaxf(gap, 0.0f), a->block_v = o->speed_mps; /* (alongside of it already: on past it) */
    }
    corridor(road, d - step, d + step, TOUCH_MM, &lo, &hi);
    int tight = x < lo - COL_MM || x > hi + COL_MM;
    /* the line may be anywhere on this side of what stands or drives there */
    lo_m[r] = fminf(lo_m[r], xm + 0.0005f * COL_MM), hi_m[r] = fmaxf(hi_m[r], xm - 0.0005f * COL_MM);
    for (int n = 0; n < CAR_ROAD_ISLANDS; ++n) {
      if (!island(road, n, d - step, d + step, TOUCH_MM, &lo, &hi)) continue;
      tight |= x > lo + COL_MM && x < hi - COL_MM;
      if (x > 0.5f * (lo + hi)) lo_m[r] = fmaxf(lo_m[r], fminf(xm, 0.001f * (hi + soft)));
      else hi_m[r] = fminf(hi_m[r], fmaxf(xm, 0.001f * (lo - soft)));
    }
    for (int i = 0; i < n_obs; ++i) {
      if (!seen(a, &obs[i], odo, v) || meet(a, &obs[i], odo, v, d, step, row_t, r) > 0.0f) continue;
      const int rival = obs[i].kind == 1;
      if (rival && obs[i].seat + 1 == a->foe) a->plan_side = x > obs[i].sx ? 1 : -1; /* (the nearest row there is wins) */
      const float ox = obs[i].sx + (rival ? 0.0f : a->misjudge * clampf((v - obs[i].speed_mps) / 15.0f, 0.0f, 1.0f)), body = MY_HALF_W + obs[i].half_w_mm + 120.0f, wide = body + (mate(a, &obs[i]) ? MATE_ROOM : rival ? 350.0f - 200.0f * a->wild : margin);
      if (fabsf(x - ox) < 0.7f * body) continue; /* (through it: no side) */
      if (x > ox) lo_m[r] = fmaxf(lo_m[r], fminf(xm, 0.001f * (ox + wide)));
      else hi_m[r] = fminf(hi_m[r], fmaxf(xm, 0.001f * (ox - wide)));
    }
    if (tight) a->tight_m = d - step;
    j += from[r][j];
  }
  line(k, lo_m, hi_m, goal, fmaxf(mu, 1e-4f), step, x0, slope, a->next_k, a->path);
  line_speeds(k, a->path, step, slope, side_g * a->over, brake_g, top, a->path_k, a->path_v);
  a->path_slope = slope;
  a->path_step = step;
  a->path_odo = odo + 1000.0f * d0;
  a->path_ok = 1;
}

/* the wheel for the path: the side force it asks for LAG_S from now, the slide for that, the turn of the nose for that. -1 .. 1, + right */
static float wheel(ai_slot *a, const car_road_info *road, float v, float along, float force_max) {
  float slope, k;
  const float x = path_at(a, along, &slope, &k);
  v = fmaxf(v, 10.0f);
  a->force = clampf(v * v * k + 3.5f * (a->next_lat - v * slope + 1.6f * (a->next_x - x)), -force_max, force_max); /* (+ to the left, as the angles) */
  const float slide = a->slide, turn = a->force / v + 5.0f * (slide_for(a->force) - slide); /* rad/s */
  return clampf(-(turn + TURN_S * 8.0f * (turn - road->nose_rate)) / fminf(TURN, TURN_V / v), -1.0f, 1.0f);
}

/* ---- the other racers ----
 * None of them makes it brake. It attacks one ahead: the path search takes that one for slower than it is, so it pulls out on the better side and stays
 * there; covered, HARD and up try the other side once; when it does not work it waits before the next try. One closing from behind it covers, a wild one
 * goes on mirroring it and takes the inside of the next bend. Beside one, a wild one leans on it, the sooner when a wall or a traffic car is there to
 * squeeze it into. All of it moves only the lane it would like: walls, splits and traffic are the path search's, before that.
 * In a team battle all of that is for the other teams; a faster car of its own it lets through, and it covers like a wilder driver than it is. */
static void tactics(ai_slot *a, const ai_profile *pr, const car_road_info *road, const car_ai_obs *obs, int n_obs, float v, float odo, float sx,
                    float mid, float half, float *lane_x, float *lane_w) {
  const car_ai_obs *ahead = NULL, *behind = NULL, *beside = NULL, *foe = NULL, *friend = NULL;
  for (int i = 0; i < n_obs; ++i) {
    const car_ai_obs *o = &obs[i];
    const float dz = (o->odo - odo) * 0.001f;
    if (o->kind != 1 || o->seat == a->seat) continue;
    if (mate(a, o)) {
      if (dz < -4.4f && (!friend || o->odo > friend->odo)) friend = o;
      continue;
    }
    if (o->seat + 1 == a->foe) foe = o;
    if (fabsf(dz) < 4.4f) beside = o;
    else if (dz > 0.0f && (!ahead || o->odo < ahead->odo)) ahead = o;
    else if (dz < 0.0f && (!behind || o->odo > behind->odo)) behind = o;
  }
  const float reach = 24.0f + (float)a->diff + 16.0f * a->wild, wait = fminf(260.0f - 170.0f * a->wild, 150.0f);
  if (a->foe_cd > 0) a->foe_cd--;
  if (a->foe) {
    const float dz = foe ? (foe->odo - odo) * 0.001f : 99.0f;
    if (dz < -5.0f) a->foe = 0; /* (past) */
    else if (dz > reach + 15.0f || (++a->foe_t > 200 + (int)(220.0f * fmaxf(a->wild, 0.45f)) && dz > 3.0f)) a->foe = 0, a->foe_cd = (int)wait;
  } else if (ahead && a->foe_cd <= 0 && (ahead->odo - odo) * 0.001f < reach && ahead->speed_mps < v + 6.0f) {
    a->foe = ahead->seat + 1, a->foe_t = a->foe_side = a->foe_turned = 0;
  }

  if (a->lean_cd > 0) a->lean_cd--;
  if (a->lean && (!beside || beside->seat + 1 != a->lean || --a->lean_t <= 0)) a->lean = 0, a->lean_cd = (int)wait;
  if (!a->lean && beside && a->lean_cd <= 0 && a->wild >= 0.5f) {
    const int side = beside->sx > sx ? 1 : -1;
    int trap = (side > 0 ? road->hi[0] - beside->sx : beside->sx - road->lo[0]) < 3500.0f;
    for (int i = 0; i < n_obs; ++i)
      trap |= obs[i].kind == 0 && obs[i].odo > odo && obs[i].odo - odo < 2500.0f * fmaxf(v - obs[i].speed_mps, 0.0f) && fabsf(obs[i].sx - beside->sx) < 1500.0f;
    if (trap || rand01(&a->rng) < 0.02f * a->wild) a->lean = beside->seat + 1, a->lean_t = 30 + (int)(70.0f * a->wild), a->leans++;
  }
  if (a->lean) { /* (its door 20 cm into the other's) */
    *lane_x = beside->sx + (beside->sx > sx ? -1.0f : 1.0f) * (2.0f * MY_HALF_W - 200.0f), *lane_w = 1.2f;
    return;
  }

  const float back = behind ? (odo - behind->odo) * 0.001f : 99.0f;
  if (a->let_t <= 0 && friend && (odo - friend->odo) * 0.001f < fminf(26.0f, back) && friend->speed_mps > v + 0.5f && fabsf(friend->sx - sx) < 2300.0f) {
    const float l = friend->sx - 2800.0f, r = friend->sx + 2800.0f, lo = mid - half, hi = mid + half; /* (to the side it is on already, if there is room) */
    if (l > lo || r < hi) a->let_t = 120, a->let_x = r < hi && (sx >= friend->sx || l < lo) ? r : l, a->lets++;
  }
  if (a->let_t > 0 && --a->let_t && !a->foe) {
    *lane_x = a->let_x, *lane_w = 0.25f;
    return;
  }

  const float cover = a->wild + (a->team ? 0.2f : 0.0f);
  if (a->guard_cd > 0) a->guard_cd--;
  const int threat = back < 8.0f + 18.0f * cover && behind->speed_mps > v - 1.5f;
  a->threat_f = threat ? a->threat_f + 1 : 0;
  if (a->guard_t > 0 && (back > 40.0f || --a->guard_t <= 0)) a->guard_t = 0, a->guard_cd = (int)wait;
  if (a->guard_t <= 0 && a->guard_cd <= 0 && cover >= 0.35f && a->threat_f > 4 * pr->react_frames)
    a->guard_t = cover < 0.65f ? 90 : 240, a->guard_x = behind->sx, a->blocks++;
  if (a->guard_t > 0 && !a->foe) {
    if (cover >= 0.65f) { /* (mirrors it, as quick as it is) */
      const float k = bend(road, 1.5f * v, 0.8f * v, 0.8f * v);
      a->guard_x += ((fabsf(k) > 0.003f ? mid - copysignf(0.85f * half, k) : behind->sx) - a->guard_x) / (float)(3 * pr->react_frames);
    }
    *lane_x = clampf(a->guard_x, mid - half, mid + half), *lane_w = 0.10f + 0.25f * cover;
  }
}

void ai_step(ai_slot *a, const car_state *c, const car_road_info *road, const car_ai_obs *obs, int n_obs, car_input *in) {
  memset(in, 0, sizeof *in);
  const ai_profile *pr = &PROFILES[a->diff];

  if (!road || !road->valid) { /* (no road under it: straight on, gently) */
    in->throttle = 0.4f;
    a->path_ok = 0;
    return;
  }
  const float odo = road->odo, sx = road->sx;
  const float shown = fmaxf(c->speed, 0.0f), v = shown > 0.0f ? hypotf(shown, c->phys.lat) : 0.0f; /* m/s: the arcade's speed is along the nose, in a slide the car goes up to a sixth faster */

  /* before GO the arcade steers */
  if (c->race.play_state != 2 || c->race.countdown > 0.0f) {
    a->path_ok = 0;
    a->last_sx = sx;
    in->throttle = c->race.countdown > 0.0f && c->race.countdown < 1.6f ? 0.95f : 0.0f;
    return;
  }
  const int over = c->race.over;
  if (!over) {
    a->ticks++;
    a->speed_sum += shown;
    if (shown > a->speed_peak) a->speed_peak = shown;
    if (c->effect.spark > 0.1f) a->wall_ticks++;
    telemetry(a, shown, odo, sx, obs, n_obs);
    /* Steering stability telemetry (mean |steer| and left/right reversal count) */
    a->steer_abs_sum += fabsf(c->steer);
    if (fabsf(c->steer) > 0.025f) {
      const int dir = c->steer > 0.0f ? 1 : -1;
      if (a->steer_dir != 0 && dir != a->steer_dir) a->steer_revs++;
      a->steer_dir = dir;
    }
  }

  const float moved = (sx - a->last_sx) * 0.06f; /* m/s across */
  a->last_sx = sx;
  if (fabsf(moved) < 35.0f) a->lat_mps += (moved - a->lat_mps) * 0.7f;
  a->slide = road->nose + (a->lat_mps + 2.0f * road->nose_rate * clampf(0.1f * (40.0f - v), 0.0f, 1.0f)) / fmaxf(v, 10.0f); /* (slow, it is its rear wheels, 2 m back, that go where it points) */
  /* where it is LAG_S from now, going round as it does and a little as it was told to */
  const float ahead = v * LAG_S, now = 0.7f * force_of(a->slide) + 0.3f * a->force;
  const float k0 = bend(road, 0.0f, 0.0f, ahead + 0.1f), k1 = bend(road, ahead, ahead + 0.1f, 0.0f);
  a->next_lat = a->lat_mps + (0.5f * v * v * (k0 + k1) - now) * LAG_S;
  a->next_k = now / fmaxf(v * v, 100.0f);
  a->next_x = 0.001f * sx + (a->lat_mps + 0.5f * (v * v * k0 - now) * LAG_S) * LAG_S;

  const float wall = pr->wall_margin_mm;
  float lo, hi;
  corridor(road, 0.0f, fmaxf(60.0f, v * 2.0f), wall, &lo, &hi);
  const float mid = 0.5f * (lo + hi), half = 0.5f * (hi - lo);
  float lane_x = mid + a->pref_lane * half, lane_w = 0.004f + 0.03f * a->slack * fmaxf(a->rough - 0.2f, 0.0f);

  /* the traffic in our own lane: whether we already push it */
  float gap = 99.0f, gap_v = 0.0f;
  for (int i = 0; i < n_obs; ++i) {
    if (obs[i].kind != 0) continue;
    const float g = bumper_gap(&obs[i], odo, sx, -300.0f); /* (the path keeps clear of more than a car's real width) */
    if (g < gap) gap = g, gap_v = obs[i].speed_mps;
  }

  /* A split: the arcade sends everyone the way of whoever leads at the vote. So the leader chooses, and the others get to the leader's side at once.
   * Decided (state 2 left, 3 right), the walls ahead are that branch's already. */
  if (c->race.jct_state >= 1 && c->race.jct_state <= 3) {
    int side = c->race.jct_state == 2 ? -1 : c->race.jct_state == 3 ? 1 : 0;
    if (!side) {
      float best = odo;
      for (int i = 0; i < n_obs; ++i) {
        if (obs[i].kind != 1 || obs[i].seat == a->seat || obs[i].odo <= best) continue;
        float l, h, d = (obs[i].odo - odo) * 0.001f;
        best = obs[i].odo;
        corridor(road, d, d, 0.0f, &l, &h);
        h = obs[i].sx - 0.5f * (l + h);
        side = a->jct_side && fabsf(h) < 1500.0f ? a->jct_side : h > 0.0f ? 1 : -1; /* (one that weaves over the middle has not changed its mind) */
      }
      if (!side) side = a->jct_side ? a->jct_side : (xorshift(&a->rng) & 1u) ? 1 : -1;
    }
    a->jct_side = side;
    lane_x = mid + (float)side * half * 0.70f;
    lane_w = 0.4f;
    a->foe = a->lean = a->guard_t = 0;
  } else if (a->hold_w > 0.0f) {
    lane_x = clampf(a->hold_x, lo, hi), lane_w = a->hold_w;
  } else {
    a->jct_side = 0;
    tactics(a, pr, road, obs, n_obs, v, odo, sx, mid, half, &lane_x, &lane_w);
  }

  /* ---- the way through ----
   * VERSUS BOOST: far behind the player it makes fewer mistakes, far ahead more */
  const float off = fmaxf(fabsf(a->behind_m) - 20.0f, 0.0f);
  a->slack = a->diff == AI_ACE ? 1.0f : a->behind_m > 0.0f ? fmaxf(1.0f - off / 60.0f, 0.0f) : fminf(1.0f + off / 25.0f, 5.0f);
  a->see_s = fminf(pr->see_s * (1.1f - 0.3f * a->rough) / fmaxf(a->slack, 0.3f), 3.3f);
  if (gates(road)) a->see_s = fmaxf(a->see_s, 3.0f); /* (on an open road a late look leaves room to swerve, between two gate posts it does not) */
  if (--a->misjudge_t <= 0) { /* (a wrong guess lasts a while: it is an error, not a tremble) */
    a->misjudge_t = 70 + (int)(60.0f * rand01(&a->rng));
    a->misjudge = clampf((rand01(&a->rng) * 2.0f - 1.0f) * pr->misjudge_mm * a->slack, -LANE, LANE); /* (by a lane at the most: three lanes off looks blind) */
    a->over = 1.0f + pr->blunder * a->slack * a->rough * a->rough * rand01(&a->rng) * rand01(&a->rng); /* (into a bend faster than it can steer: it runs wide) */
  }
  float along = (odo - a->path_odo) * 0.001f + ahead;
  if (a->path_ok && (along < -1.0f || along > a->path_step * 6.0f || fabsf(path_at(a, along, NULL, NULL) - a->next_x) > 2.5f)) a->path_ok = a->react_timer = 0; /* (knocked off it) */
  if (--a->react_timer <= 0 || !a->path_ok) {
    float lane[ROWS + 1];
    for (int r = 0; r <= ROWS; ++r) lane[r] = lane_x;
    a->react_timer = a->path_ok ? pr->react_frames : pr->react_frames - a->seat % pr->react_frames; /* (not all of them in the same step) */
    plan_path(a, pr, road, obs, n_obs, v, odo, wall, pr->side_g, pr->brake_g, TOP_V, lane, lane_w);
    along = 0.0f;
    if (a->foe && a->plan_side && a->plan_side != a->foe_side) { /* (the side it goes for; the other one now: the first was covered) */
      if (!a->foe_side || (a->diff >= AI_HARD && !a->foe_turned)) a->foe_turned = a->foe_side != 0, a->foe_side = a->plan_side;
      else a->foe = 0, a->foe_cd = 150;
    }
  }

  /* ---- Pushing a traffic car, however fast it goes by now: fall back a little, and the way round it opens ---- */
  a->push_f = gap < 1.0f ? a->push_f + 1 : 0;
  if (a->push_f > (int)(pr->push_s * 60.0f)) a->back_off = 50, a->push_f = 0;
  if (a->back_off > 0 && (--a->back_off == 0 || gap > 7.0f)) a->back_off = 0;

  /* ---- Stuck on a wall or a divider: no way made though the road is fast ---- */
  if (a->last_odo > 1.0f && fabsf(odo - a->last_odo) < 20000.0f) a->prog_mps += (fmaxf(odo - a->last_odo, 0.0f) * 0.06f - a->prog_mps) * 0.25f;
  else a->prog_mps = v;
  a->last_odo = odo;
  if (a->escape_frames <= 0) {
    const int slow = !over && a->hold_w <= 0.0f && a->ticks > 110 && a->back_off <= 0 && gap > 3.0f && a->prog_mps < fminf(12.0f, 0.4f * a->path_v[0]);
    a->stuck_frames = slow ? a->stuck_frames + 1 : 0;
    if (a->stuck_frames >= 30) a->escape_frames = 90, a->escape_count++, a->stuck_frames = 0;
  }
  int round = 0;
  if (a->escape_frames > 0) { /* (its nose against a pillar: past the nearer side, and no change of mind, it stands about on its middle) */
    --a->escape_frames;
    for (int n = 0; n < CAR_ROAD_ISLANDS; ++n)
      if (island(road, n, 0.0f, 10.0f, MY_HALF_W + 400.0f, &lo, &hi) && sx > lo && sx < hi) {
        if (!a->escape_side) a->escape_side = sx - lo < hi - sx ? -1 : 1;
        round = a->escape_side;
      }
    if (!round && a->escape_side) a->escape_side = a->escape_frames = 0; /* (past it) */
  }
  in->steer = round ? 0.9f * (float)round : wheel(a, road, v, along, pr->hands);

  /* ---- the pedals ---- */
  float target_v = fminf(path_v(a, along), path_v(a, along + 0.1f * v)); /* (the brakes take a moment to bite) */
  /* no way past a traffic car, or a place on the path that cannot be reached at this speed: be slow enough by then */
  if (a->block_gap < 1e8f) {
    const float left = a->block_gap - fmaxf(v - a->block_v, 0.0f) * (float)(pr->react_frames - a->react_timer) / 60.0f - 5.0f;
    target_v = fminf(target_v, left > 0.0f ? sqrtf(a->block_v * a->block_v + 2.0f * pr->brake_g * left) : fmaxf(a->block_v + left, 8.0f)); /* (behind it with a gap) */
  }
  if (a->tight_m < 1e8f) target_v = fminf(target_v, fmaxf(0.65f * v, sqrtf(200.0f + 2.0f * pr->brake_g * a->tight_m)));
  if (a->back_off > 0) target_v = fminf(target_v, fmaxf(gap_v - 5.0f, 8.0f));
  if (a->escape_frames > 0) target_v = fminf(target_v, 8.0f); /* (slowly: at speed it could not turn round what it stands against) */
  if (over) target_v = 15.0f;
  const float dv = target_v - v;
  if (dv >= -0.6f) in->throttle = 1.0f;
  else if (dv < -1.4f && (a->force * a->slide >= 0.0f || fabsf(a->slide) < 0.1f)) /* (on the brakes its nose does not come round from one slide to the other) */
    in->brake = clampf((-dv - 1.0f) * (0.35f + 0.5f * a->rough), 0.0f, over ? 0.45f : 1.0f);
  /* right behind another racer with no way past: they push, but the coolest, and nobody one of its own team: off the gas at its bumper */
  for (int i = 0; i < n_obs && v > 5.0f && a->escape_frames <= 0; ++i) { /* (at a walk it needs the gas to get round one that stands) */
    if (obs[i].kind != 1 || obs[i].seat == a->seat) continue;
    const float g = bumper_gap(&obs[i], odo, sx, -150.0f), closing = v - obs[i].speed_mps;
    if (g < 15.0f && in->brake > 0.0f && a->block_gap > 1e8f && a->tight_m > 1e8f && a->back_off <= 0 && !over && path_v(a, along) >= v) a->rival_brake++;
    const int friend = mate(a, &obs[i]); /* (a few metres off: the one ahead needs a moment to let it through) */
    if ((friend || a->wild < 0.25f) && g < (friend ? 2.5f + 0.8f * fmaxf(closing, 0.0f) : 0.5f + 0.2f * fmaxf(closing, 0.0f)) && closing > -0.5f) in->throttle = 0.0f;
  }
  if (!over) a->gas_ticks += in->throttle >= 1.0f;
}

/* ---- a driver without a car ---- */
void ai_ghost_put(ai_ghost *g, int diff, float odo, float sx, float v, float k) {
  memset(g, 0, sizeof *g);
  ai_reset(&g->ai, 0, diff, 7u + (unsigned)diff);
  g->odo = odo, g->sx = sx, g->v = v;
  g->ai.last_sx = 1000.0f * sx;
  g->force = v * v * k, g->nose = slide_for(g->force), g->rate = v * k; /* (going round already) */
  g->asked[0] = g->asked[1] = g->asked[2] = g->force;
}

void ai_ghost_step(ai_ghost *g, car_road_info *road, float k, const car_ai_obs *obs, int n_obs, float up, float want, car_input *in) {
  static car_state c; /* (what ai_step asks of a car: that it races, and how fast) */
  const float slip = g->nose + g->lat / fmaxf(g->v, 10.0f), most = fminf(TURN, TURN_V / fmaxf(g->v, 10.0f));
  road->nose = g->nose, road->nose_rate = g->rate;
  c.race.play_state = 2, c.race.jct_state = g->jct, c.race.remain = 9000.0f;
  c.speed = g->v * cosf(slip), c.phys.lat = g->v * sinf(slip); /* (the arcade's speed is along the nose) */
  ai_step(&g->ai, &c, road, obs, n_obs, in);
  /* the nose TURN_S after the wheel, the slide's force 3 frames and LAG_S after that */
  g->rate += (-in->steer * most - g->rate) / (60.0f * TURN_S);
  g->nose += (g->rate - g->v * k) / 60.0f;
  g->force += (g->asked[g->f % 3] - g->force) / 7.0f;
  g->asked[g->f++ % 3] = force_of(g->nose + (g->lat + 2.0f * g->rate * clampf(0.1f * (40.0f - g->v), 0.0f, 1.0f)) / fmaxf(g->v, 10.0f));
  g->lat += (g->v * g->v * k - g->force) / 60.0f;
  const float v = g->v + (in->brake > 0.0f ? -0.25f * in->brake : in->throttle > 0.0f ? up * in->throttle : -0.05f);
  g->v = fmaxf(0.0f, v > want ? fmaxf(want, g->v - 0.25f) : v);
  g->sx += g->lat / 60.0f, g->odo += g->v / 60.0f;
}

/* ---- the camera car ---- */
#define PACE_CLEAR 2.1f  /* m beside the car it films: past it, not through it */
#define PACE_LONG 5.2f   /* m ahead of or behind it: free of it */
#define PACE_BEHIND -5.6f
#define PACE_DOOR 2.2f   /* m from middle to middle, side by side */
static float pace_line(const ai_pace *p, float odo, float own_sx) { /* where the car was across the road at that odometer */
  for (int i = p->n_line - 1; i > 0; --i) {
    const float *a = p->line[i - 1], *b = p->line[i];
    if (odo >= a[0]) return odo >= b[0] ? own_sx + (b[1] - own_sx) * clampf((p->own_odo - odo) / fmaxf(p->own_odo - b[0], 0.1f), 0.0f, 1.0f) : a[1] + (b[1] - a[1]) * (odo - a[0]) / (b[0] - a[0]);
  }
  return p->n_line ? p->line[0][1] : own_sx;
}
#define PACE_WIDES 6
static const float WIDE[PACE_WIDES] = { 1.0f, 0.83f, 0.68f, 1.22f, 1.48f, 1.75f }; /* of its own distance: the nearest to it first */
/* is there room at sx (m) beside the car: walls, islands and traffic there now or in secs */
static int pace_free(const car_road_info *road, const car_ai_obs *obs, int n_obs, float own_odo, float sx, float own_v, float secs) {
  const int far = (int)clampf(0.1f * own_v * secs, 3.0f, (float)(CAR_ROAD_AHEAD - 1));
  for (int i = 0; i <= far; ++i) {
    if (sx < 0.001f * road->lo[i] + 0.95f || sx > 0.001f * road->hi[i] - 0.95f) return 0;
    for (int n = 0; n < CAR_ROAD_ISLANDS; ++n)
      if (sx > 0.001f * road->isl_lo[n][i] - 0.95f && sx < 0.001f * road->isl_hi[n][i] + 0.95f) return 0;
  }
  for (int i = 0; i < n_obs; ++i) {
    const float d = 0.001f * obs[i].odo - own_odo, closing = secs * (own_v - obs[i].speed_mps), reach = 0.0005f * obs[i].len_mm + 4.5f;
    if (fabsf(0.001f * obs[i].sx - sx) < 1.2f + 0.001f * obs[i].half_w_mm && d > -reach + fminf(closing, 0.0f) && d < reach + fmaxf(closing, 0.0f)) return 0;
  }
  return 1;
}
float ai_pace_at(const ai_pace *p, float own_odo, float fwd, float *sx, float own_sx, float left) {
  *sx = p->on ? p->g.sx : own_sx - left;
  return p->on ? p->g.odo : own_odo + fwd;
}
void ai_pace_step(ai_pace *p, car_road_info *road, const car_ai_obs *obs, int n_obs, float own_odo, float own_sx, float own_v, float fwd, float left) {
  ai_ghost *g = &p->g;
  car_input in;
  if (fabsf(own_odo - p->own_odo) > 20.0f) p->n_line = 0, p->on = 0; /* (put elsewhere) */
  p->own_odo = own_odo;
  if (!p->n_line || own_odo - p->line[p->n_line - 1][0] >= 5.0f) {
    if (p->n_line == AI_PACE_LINE) memmove(p->line, p->line + 1, sizeof p->line - sizeof p->line[0]), p->n_line--;
    p->line[p->n_line][0] = own_odo, p->line[p->n_line++][1] = own_sx;
  }
  const float lo = 0.001f * road->lo[0] + 0.95f, hi = 0.001f * road->hi[0] - 0.95f;
  if (!p->on) {
    float sx;
    const float odo = ai_pace_at(p, own_odo, fwd, &sx, own_sx, left);
    ai_ghost_put(g, AI_ACE, odo, lo < hi ? clampf(sx, lo, hi) : 0.5f * (lo + hi), own_v, road->k[0]);
    p->on = 1, p->own_sx = own_sx, p->k = road->k[0], p->back_t = p->late_t = p->round_t = p->wide = p->wide_t = 0;
    p->starts++;
  }
  /* beside the car: closer or further out where a wall or traffic is in its place; nothing free there: behind the car till there is */
  const int want_side = left > 0.0f ? -1 : 1;
  const float dz = g->odo + g->v / 60.0f - own_odo, rel = g->sx - own_sx; /* (the car has made this step already, it has not) */
  int bad = 0;
  if (fabsf(fwd) < PACE_LONG && fabsf(left) > 0.5f) {
    if (p->wide_t > 0) p->wide_t--;
    if (p->wide_t <= 0 || !pace_free(road, obs, n_obs, own_odo, own_sx - left * WIDE[p->wide], own_v, 1.0f)) {
      int i = 0;
      while (i < PACE_WIDES && !pace_free(road, obs, n_obs, own_odo, own_sx - left * WIDE[i], own_v, 1.8f)) ++i;
      if (i < PACE_WIDES) p->wide = i, p->wide_t = i ? 60 : 0;
      else bad = p->back_t > 0 || !pace_free(road, obs, n_obs, own_odo, own_sx - left * WIDE[p->wide], own_v, 1.0f);
    }
    left *= WIDE[p->wide];
  }
  p->late_t = fwd > 0.0f && dz < fwd - 4.0f && g->ai.block_gap < 1e8f ? p->late_t + 1 : 0; /* (held up by traffic) */
  if (p->back_t > 0) p->back_t--;
  if (bad || p->late_t > 20) p->back_t = p->back_t > 8 ? p->back_t : p->back_t ? 8 : 40;
  if (p->back_t > 0) fwd = PACE_BEHIND, left = 0.0f;
  /* round the car, not through it: aside first, then past, and to its other side behind it; no room for a while: straight on (the camera goes over its roof) */
  float x = fwd < 0.0f && fabsf(left) < PACE_CLEAR && dz < 0.0f ? pace_line(p, g->odo + 0.5f * g->v, own_sx) - left : own_sx - left;
  const float own_lat = 60.0f * (own_sx - p->own_sx), side = rel > 0.0f ? 1.0f : -1.0f;
  const int sided = fabsf(left) > PACE_CLEAR && fabsf(fwd) < PACE_LONG, clear = sided ? rel * (float)want_side > PACE_CLEAR : fabsf(rel) > PACE_CLEAR;
  const int past = (dz < -PACE_LONG + 0.5f && fwd > -PACE_LONG + 0.5f) || (dz > PACE_LONG - 0.5f && fwd < PACE_LONG - 0.5f);
  const int s = fabsf(left) > PACE_CLEAR ? want_side : fabsf(rel) > 0.5f ? (rel > 0.0f ? 1 : -1) : hi - own_sx > own_sx - lo ? 1 : -1;
  float hold = fwd > PACE_LONG ? 0.2f : 0.6f; /* (ahead it takes more of a line of its own) */
  if (past && !clear && p->round_t < 180) p->round_t++, x = own_sx + 3.4f * (float)s, fwd = dz < 0.0f ? -PACE_LONG : PACE_LONG;
  else if (!past) p->round_t = 0;
  if (fabsf(dz) < PACE_LONG - 0.5f && fabsf(rel) > 1.2f) { /* at its side */
    if (sided && !clear && rel * (float)want_side < 0.0f) fwd = PACE_BEHIND; /* (the wrong one) */
    const float least = fabsf(fwd) >= PACE_LONG ? fmaxf(fabsf(rel), 3.2f) : 2.6f;
    if ((x - own_sx) * side < least) x = own_sx + least * side;
    if (own_lat * side > 0.0f) x += 0.5f * own_lat; /* it comes over */
    if (fabsf(rel) < 2.6f) hold = 1.2f;
  }
  if (fabsf(dz) < PACE_LONG - 0.5f && fwd <= PACE_BEHIND) fwd -= 6.0f; /* (out of its way at once) */
  g->ai.hold_x = 1000.0f * x, g->ai.hold_w = hold;
  p->k += (road->k[0] - p->k) * (1.0f - expf(-g->v / 300.0f)); /* (5 m) */
  ai_ghost_step(g, road, p->k, obs, n_obs, 0.25f, fmaxf(own_v + clampf(1.6f * (fwd - dz), -12.0f, 10.0f), 0.0f), &in);
  const float x2 = own_sx + PACE_DOOR * side;
  if (fabsf(dz) < 4.4f && fabsf(rel) > 1.2f && (g->sx - x2) * side < 0.0f && x2 > lo && x2 < hi) { /* too fast for that: pushed aside */
    g->sx += clampf(x2 - g->sx, -0.1f, 0.1f);
    if ((g->lat - own_lat) * side < 0.0f) g->lat = own_lat;
  }
  p->over += fabsf(g->odo - own_odo) < 4.4f && fabsf(g->sx - own_sx) < 1.8f;
  p->own_sx = own_sx;
  if (lo < hi && (g->sx < lo || g->sx > hi)) g->sx = clampf(g->sx, lo, hi), g->lat = 0.0f, p->walls++;
  for (int i = 0; i < n_obs; ++i)
    p->hits += fabsf(0.001f * obs[i].odo - g->odo) < 0.0005f * (obs[i].len_mm + MY_LEN) && fabsf(0.001f * obs[i].sx - g->sx) < 0.001f * (obs[i].half_w_mm + MY_HALF_W);
  if (fabsf(g->odo - own_odo - fwd) > 25.0f) p->on = 0; /* (lost) */
}

/* The power step the fastest fully tuned 3DX+ ghosts of each start drive (ghosts.bin, tools/ghostpace.py prints them), one of the two at random.
 * 14: 680 HP, 15: 700, 16: 720, 17: 740, 18: 760, 19: 780, 20: 800, 21: 810, 22: 815, 23: 820, 24: 825 */
static const unsigned char IDEAL_PW[22][2] = {
  { 16, 17 }, { 16, 17 }, { 17, 19 }, { 16, 16 },                           /* C1 */
  { 17, 17 }, { 23, 23 },                                                   /* New Belt Line: Ariake, Kiba */
  { 23, 23 }, { 23, 23 }, { 23, 23 }, { 23, 23 },                           /* Wangan */
  { 17, 19 }, { 19, 20 }, { 20, 23 }, { 19, 20 },                           /* Yokohane */
  { 18, 20 }, { 18, 18 }, { 18, 18 }, { 19, 20 },                           /* Osaka, Hakone out and home, Nagoya */
  { 17, 18 }, { 18, 18 }, { 16, 18 }, { 20, 20 },                           /* Fukuoka */
};

void ai_pick_car(int seat, int diff, int ramp, int base, unsigned *rng,
                 unsigned char *used,
                 int *out_maker, int *out_car, int *out_color,
                 int *out_power, int *out_handling) {
  /* Build candidate list of standard cars ONLY (exclude CARDB_HIDDEN secret cars!) */
  int mk = 0, ci = 0;
  for (int tries = 0; tries < 40; ++tries) {
    int m = (int)(xorshift(rng) % (unsigned)CARDB_MAKERS);
    if (CARDB_NCARS[m] <= 0) continue;
    int c = (int)(xorshift(rng) % (unsigned)CARDB_NCARS[m]);
    const int at = m * CARDB_MAX_CARS + c;
    if (!used || !used[at] || tries > 25) {
      mk = m;
      ci = c;
      if (used) used[at] = 1;
      break;
    }
  }
  const cardb_car *car = &CARDB_CARS[mk][ci];
  int col = car->ncolors > 0 ? (int)(xorshift(rng) % (unsigned)car->ncolors) : 0;

  /* The tune. Local Multi (base -1): near a full one, 680 HP at least as the arcade's versus. NPC Versus: after the player's (base, power + handling):
   * the lower levels under it, EXPERT and ACE full. The power goes by the start's best, a lower level's a few steps off it either way. */
  static const signed char LOCAL[AI_DIFF_COUNT][2] = { { 28, 31 }, { 29, 33 }, { 31, 34 }, { 33, 34 }, { 34, 34 } }, UNDER[AI_HARD + 1] = { 8, 3, 0 }, OFF[AI_DIFF_COUNT] = { 5, 3, 2, 1, 0 };
  const int d = diff < 0 ? 0 : diff >= AI_DIFF_COUNT ? AI_DIFF_COUNT - 1 : diff, npc = base >= 0;
  const int ideal = IDEAL_PW[ramp >= 0 && ramp < 22 ? ramp : 0][xorshift(rng) & 1u]; /* (-1: before the road is chosen; rolled again then) */
  int total = LOCAL[d][0] + (int)(xorshift(rng) % (unsigned)(LOCAL[d][1] - LOCAL[d][0] + 1)), off = OFF[d];
  if (npc) total = d > AI_HARD ? CAR_TUNE_TOTAL : base - UNDER[d], off /= 2;
  if (total < 0) total = 0;
  if (total > CAR_TUNE_TOTAL) total = CAR_TUNE_TOTAL;
  int pw = (int)lroundf((float)ideal * (float)total / (float)CAR_TUNE_TOTAL) + (int)(xorshift(rng) % (unsigned)(2 * off + 1)) - off;
  if (total - pw > CAR_TUNE_MAX) pw = total - CAR_TUNE_MAX;
  if (!npc && pw < 14) pw = 14;
  if (pw < 0) pw = 0;
  if (pw > CAR_TUNE_MAX) pw = CAR_TUNE_MAX;
  if (pw > total) pw = total;
  const int hd = total - pw;

  *out_maker = mk;
  *out_car = ci;
  *out_color = col;
  *out_power = pw;
  *out_handling = hd;
  (void)seat;
}
