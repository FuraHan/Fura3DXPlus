/* The CPU drivers of NPC Versus and of Local Multi's CPU seats: a path searched over the road ahead (walls, splits, traffic where it will be), driven on a
 * real car's physics at the pace of the 3DX+ ghosts, with attack and defence against the other racers. docs/features/AI_NPC.md */
#ifndef AI_H
#define AI_H

#include "car.h"

enum { AI_EASY = 0, AI_NORMAL, AI_HARD, AI_EXPERT, AI_ACE, AI_DIFF_COUNT, AI_RANDOM = AI_DIFF_COUNT /* (a setting only: ai_level) */ };

typedef struct {
  int seat;
  int team;            /* set before each step: its team in a team battle (as car_ai_obs.team), 0: none */
  int diff;            /* AI_EASY .. AI_ACE */
  float behind_m;      /* set before each step: how far the player is ahead (m, < 0 behind); 0: none, or VERSUS BOOST off */
  unsigned rng;
  float slack;         /* how many of its mistakes it makes: 0 none, 1 its own, up to 5 far ahead of the player */
  float rough, wild;   /* its place on the arcade's chart: smooth (0) to rough (1), cool (0) to wild (1) */
  float pref_lane;     /* -0.85..+0.85 preferred open-highway cruising lane */
  int foe, foe_side, foe_turned, foe_t, foe_cd; /* the racer it attacks (its seat + 1), the side it goes for, whether it changed it, how long, the wait before the next */
  int lean, lean_t, lean_cd;                    /* the racer it leans on (seat + 1) */
  int guard_t, guard_cd, threat_f; /* covering one behind: frames left, wait, how long that one has been a threat */
  float guard_x;                   /* ... the place it covers (mm) */
  int let_t;                       /* letting a faster car of its team through: frames left, */
  float let_x;                     /* ... the place it goes to meanwhile (mm) */
  float hold_x, hold_w; /* the pace car's: a place across the road to keep (mm), and how much it gives for it (0: its own choice) */
  int react_timer;     /* frames until the next look at the road ahead */
  int jct_side;        /* -1 left, +1 right, 0 undecided */
#define AI_PATH_ROWS 14
  float path[AI_PATH_ROWS + 1]; /* the way chosen: metres across every path_step m from path_odo (mm) on */
  float path_k[AI_PATH_ROWS + 1], path_v[AI_PATH_ROWS + 1]; /* its bend there (1/m, + left) and the speed it allows (m/s) */
  float path_step, path_odo, path_slope;
  int path_ok;
  float block_gap, block_v; /* a car the path cannot get past: metres to its bumper (1e9: none) and its speed */
  float tight_m;       /* metres to a place the path cannot reach in time (1e9: none) */
  float see_s;         /* how early it notices traffic (s) */
  float misjudge;      /* how far off it takes the traffic's place to be now (mm), and for how long */
  int misjudge_t;
  float over;          /* how much faster than it can steer it goes into a bend now (1: not) */
  int plan_side;       /* the side of the foe the path goes past on */
  float last_sx, lat_mps; /* last frame's place across the road (mm), the speed across (m/s, + right) */
  float force, slide;  /* the side force asked of the car (m/s^2, + left), the angle between where it goes and where it points (rad, + left) */
  float next_x, next_lat, next_k; /* where it is across the road (m), how fast it goes across and round (1/m), when the car has done what it is told now */
  int push_f;          /* frames against a traffic car's bumper */
  int back_off;        /* frames left of falling back from it */
  int stuck_frames;    /* frames without progress */
  int escape_frames;   /* frames left of getting off a wall */
  int escape_side;     /* the side it goes round a pillar on (-1, 1; 0: not against one) */
  float last_odo;      /* previous frame road odometer (mm) for true forward-progress stall check */
  float prog_mps;      /* low-pass filtered true forward road progress (m/s) */
  int hit_cd;          /* cooldown frames for rising-edge impact telemetry */
  /* Telemetry counters for verification */
  int wall_ticks;
  int traffic_hits;    /* sudden losses of speed against a traffic car */
  int rival_hits;      /* ... against a rival */
  int barrier_hits;    /* ... against nothing: a wall */
  int push_ticks;      /* frames against a traffic car's rear bumper: now, the longest, all */
  int push_max;
  int push_total;
  int touches, touch_cd; /* contacts with a rival */
  int mate_touches, lets; /* ... of its own team; how often it let one of those through */
  int passes, was_ahead; /* rivals overtaken; those ahead (bits) */
  int blocks, leans;
  int rival_brake;     /* frames on the brakes for nothing but a rival (0) */
  float prev_v;
  int escape_count;
  float speed_sum;
  float speed_peak;
  float steer_abs_sum;
  int steer_dir;
  int steer_revs;
  int gas_ticks;       /* frames at full throttle */
  int ticks;
} ai_slot;

#ifdef FURA_LITE
static inline const char *ai_diff_name(int diff) { (void)diff; return "OFF"; }
static inline int ai_level(int setting, unsigned *rng) { (void)rng; return setting; }
static inline int ai_level_between(int lowest, int highest, unsigned *rng) { (void)highest; (void)rng; return lowest; }
static inline const char *ai_style_name(const ai_slot *a) { (void)a; return ""; }
static inline void ai_reset(ai_slot *a, int s, int d, unsigned seed) { (void)a; (void)s; (void)d; (void)seed; }
static inline void ai_step(ai_slot *a, const car_state *c, const car_road_info *r,
                           const car_ai_obs *o, int n, car_input *in) {
  (void)a; (void)c; (void)r; (void)o; (void)n; (void)in;
}
static inline void ai_pick_car(int s, int d, int ra, int lm, unsigned *rng,
                               unsigned char *um, int *mk, int *ca, int *cl, int *pw, int *hn) {
  (void)s; (void)d; (void)ra; (void)lm; (void)rng; (void)um;
  if (mk) *mk = 0;
  if (ca) *ca = 0;
  if (cl) *cl = 0;
  if (pw) *pw = 0;
  if (hn) *hn = 0;
}
#else
const char *ai_diff_name(int diff);
/* a CPU's level setting to the level it drives at: AI_RANDOM any of them */
int ai_level(int setting, unsigned *rng);
int ai_level_between(int lowest, int highest, unsigned *rng); /* (more than 3 CPUs: LOWEST / HIGHEST CPU LEVEL) */
const char *ai_style_name(const ai_slot *a);

/* Set a driver up for a race: its place on the chart of styles is drawn from its level's part of it. */
void ai_reset(ai_slot *a, int seat, int difficulty, unsigned seed);

/* One 60 Hz step: wheel, gas and brake for the traffic and the racers in obs (places in the road's own odo, sx). */
void ai_step(ai_slot *a, const car_state *c, const car_road_info *road,
             const car_ai_obs *obs, int n_obs, car_input *in);

/* A driver in a car that is not there: no physics slot, the way the real one goes round (measured), touching nothing. */
typedef struct {
  ai_slot ai;
  float odo, sx, v;                        /* its place on the road (m, m + right), its speed (m/s) */
  float lat, nose, rate, force, asked[3];  /* how it moves across, points, turns; the slide's force on its way */
  int f, jct;                              /* jct: a split's vote (car_race.jct_state) */
} ai_ghost;
void ai_ghost_put(ai_ghost *g, int diff, float odo, float sx, float v, float k); /* k: the road's bend there */
/* One 60 Hz step on the road at its place (nose and nose_rate are filled in here), k: its bend there; up: its engine (m/s a step), want: no faster than this */
void ai_ghost_step(ai_ghost *g, car_road_info *road, float k, const car_ai_obs *obs, int n_obs, float up, float want, car_input *in);

/* The Free Cam's camera car: an ACE that keeps its place by the car it films. */
#define AI_PACE_LINE 24
typedef struct {
  ai_ghost g;
  float k;                                 /* the bend where it is (the road's list starts with the 10 m ahead) */
  int on;                                  /* it drives (0: put at its place at the next step) */
  int back_t, late_t, round_t;             /* steps left behind the car as its own place is not free, how long it is late, how long it waits to go round the car */
  int wide, wide_t;                        /* how far beside the car it goes now (WIDE in ai.c), and for how many steps it stays there */
  float own_sx;                            /* where the car was at the last step */
  float line[AI_PACE_LINE][2], own_odo;    /* where the car went: odo, sx (m), 5 m apart */
  int n_line;
  int walls, hits, starts, over;           /* counted for the tests (over: steps in the car it films) */
} ai_pace;
/* One step. road: at the pace car's place (own_odo + fwd when it is not on yet: ai_pace_at); obs: the traffic, the other racers as traffic too; the car filmed: its place (m), speed (m/s);
 * fwd, left: where the camera car is to be from it (m) */
float ai_pace_at(const ai_pace *p, float own_odo, float fwd, float *sx, float own_sx, float left);
void ai_pace_step(ai_pace *p, car_road_info *road, const car_ai_obs *obs, int n_obs, float own_odo, float own_sx, float own_v, float fwd, float left);

/* Pick a random standard car (excluding hidden/secret cars) and course-meta / difficulty-scaled
 * power/handling tune (used[maker * CARDB_MAX_CARS + car]: no car twice).
 * `ramp` (0..MENU_VS_RAMPS-1, or -1 if unknown) distinguishes New Belt Ariake vs Kiba & Hakone Up vs Down.
 * base: the player's own tune (power + handling), which a rival in NPC Versus is tuned after; -1 in Local Multi, near a full tune for all. */
void ai_pick_car(int seat, int diff, int ramp, int base, unsigned *rng,
                 unsigned char *used,
                 int *out_maker, int *out_car, int *out_color,
                 int *out_power, int *out_handling);
#endif

#endif
