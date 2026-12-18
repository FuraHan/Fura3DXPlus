/* Tactical Battle AI for NPC Versus (1P vs 1-3 CPUs) and CPU-controlled seats in Local Split-Screen.
 * Drives a real CMachine physics slot via stabilized CMcPilot lane targeting + smooth throttle/brake control,
 * combining smooth curvature apexing, 11-lane predictive traffic dodging, WMMT slipstream drafting,
 * deliberate human-like blocking/pinching, junction decisions, 5 difficulty tiers, and optional Arcade Boost. */
#ifndef AI_H
#define AI_H

#include "car.h"

enum { AI_EASY = 0, AI_NORMAL, AI_HARD, AI_EXPERT, AI_ACE, AI_DIFF_COUNT };

typedef struct {
  int seat;
  int diff;            /* AI_EASY .. AI_ACE */
  int boost_on;        /* 1: authentic WMMT trailing catch-up boost, 0: pure raw pace */
  unsigned rng;
  float target_sx;     /* velocity-ramped lateral target sent to CMcPilot (mm) */
  float desired_sx;    /* committed tactical lane target (mm) */
  float k_filt;        /* low-pass filtered signed road curvature (1/m) */
  float draft_sx_filt; /* low-pass filtered lead rival lateral position (mm) */
  int draft_valid;     /* 1 once draft_sx_filt is initialized */
  int react_timer;     /* frames until next tactical lane re-evaluation */
  int lane_hold;       /* minimum dwell frames on committed cruise lane */
  int overtake_side;   /* -1 left, +1 right, 0 none */
  int overtake_hold;   /* frames to hold overtake lane */
  int block_hold;      /* frames remaining on committed block/pinch move */
  int block_cd;        /* cooldown frames before next block/pinch move */
  float block_sx;      /* latched target lane during committed block/pinch (mm) */
  int jct_side;        /* -1 left, +1 right, 0 undecided */
  int stuck_frames;    /* consecutive traffic-pin / divider-wedge / low-speed stall frames */
  int escape_frames;   /* active unstuck escape maneuver frames remaining */
  int escape_brake;    /* initial lift/brake pulse frames to unhook from bumper or divider */
  int escape_dir;      /* -1 left, +1 right chosen escape direction */
  int escape_kind;     /* 1 = traffic-car pin, 2 = divider / wall / low-speed wedge */
  int escape_tries;    /* consecutive escapes without sustained clearance (flips side on retry) */
  int escape_cool;     /* cooldown frames since last escape started */
  float escape_sx;     /* latched lateral escape target (mm) */
  float last_odo;      /* previous frame road odometer (mm) for true forward-progress stall check */
  float prog_mps;      /* low-pass filtered true forward road progress (m/s) */
  int hit_cd;          /* cooldown frames for rising-edge impact telemetry */
  float personality;   /* -1..+1 pace variation */
  float corner_flair;  /* -1..+1 cornering grip vs straight-line commitment */
  float pref_lane;     /* -0.85..+0.85 preferred open-highway cruising lane */
  float pass_dist_m;   /* 13..24 m slipstream pull-out distance (impatient vs patient) */
  int overtake_pref;   /* -1 or +1 natural passing-side bias when both sides are open */
  float smoothness;    /* 0..1: 0 = rough/snappy/late-braking, 1 = smooth/silky/steady */
  float aggression;    /* 0..1: 0 = calm/patient/wide-margin, 1 = aggressive/tight-slicer/blocker */
  /* Telemetry counters for verification */
  int wall_ticks;
  int traffic_hits;
  int traffic_close;
  int escape_count;
  float speed_sum;
  float speed_peak;
  float steer_abs_sum;
  float prev_steer;
  int steer_dir;
  int steer_revs;
  int ticks;
} ai_slot;

#ifdef FURA_LITE
static inline const char *ai_diff_name(int diff) { (void)diff; return "OFF"; }
static inline const char *ai_style_name(const ai_slot *a) { (void)a; return ""; }
static inline void ai_reset(ai_slot *a, int s, int d, int b, unsigned seed) { (void)a; (void)s; (void)d; (void)b; (void)seed; }
static inline void ai_step(ai_slot *a, const car_state *c, const car_road_info *r,
                           const car_ai_obs *o, int n, car_input *in,
                           float *sx, float *bi, float *u) {
  (void)a; (void)c; (void)r; (void)o; (void)n; (void)in; (void)sx; (void)bi; (void)u;
}
static inline void ai_pick_car(int s, int d, int co, int ra, int lm, unsigned *rng,
                               unsigned long long *um, int *mk, int *ca, int *cl, int *pw, int *hn) {
  (void)s; (void)d; (void)co; (void)ra; (void)lm; (void)rng; (void)um;
  if (mk) *mk = 0;
  if (ca) *ca = 0;
  if (cl) *cl = 0;
  if (pw) *pw = 0;
  if (hn) *hn = 0;
}
#else
const char *ai_diff_name(int diff);
const char *ai_style_name(const ai_slot *a);

/* Initialize an AI driver slot for a race (rolls randomized Smooth/Rough & Aggressive/Calm traits per race). */
void ai_reset(ai_slot *a, int seat, int difficulty, int boost_on, unsigned seed);

/* Compute one 60 Hz tactical step using native road-space traffic & rival observations (obs, n_obs):
 * fills car_input (throttle/brake) and outputs CMcPilot target lateral offset (out_sx in mm),
 * optional emergency steer_bias, and steering urgency (0 = steady straight, 1 = tight corner / dodge). */
void ai_step(ai_slot *a, const car_state *c, const car_road_info *road,
             const car_ai_obs *obs, int n_obs,
             car_input *in, float *out_sx, float *out_bias, float *out_urgency);

/* Pick a random standard car (excluding hidden/secret cars) and course-meta / difficulty-scaled
 * power/handling tune (used_mask prevents duplicate models across CPU seats).
 * `ramp` (0..MENU_VS_RAMPS-1, or -1 if unknown) distinguishes New Belt Ariake vs Kiba & Hakone Up vs Down.
 * When local_match != 0, enforces at least 14 power tune (680 HP minimum, like original). */
void ai_pick_car(int seat, int diff, int course, int ramp, int local_match, unsigned *rng,
                 unsigned long long *used_mask,
                 int *out_maker, int *out_car, int *out_color,
                 int *out_power, int *out_handling);
#endif

#endif
