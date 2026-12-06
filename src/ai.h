/* Tactical Battle AI for NPC Versus (1P vs 1-3 CPUs) and CPU-controlled seats in Local Split-Screen.
 * Drives a real CMachine physics slot via CMcPilot lane targeting + smooth throttle/brake control,
 * combining corner curvature speed planning, 7-lane predictive traffic dodging, WMMT slipstream
 * drafting, defensive blocking, junction decisions, 5 difficulty tiers, and optional Arcade Boost. */
#ifndef AI_H
#define AI_H

#include "car.h"

enum { AI_EASY = 0, AI_NORMAL, AI_HARD, AI_EXPERT, AI_ACE, AI_DIFF_COUNT };

typedef struct {
  int seat;
  int diff;            /* AI_EASY .. AI_ACE */
  int boost_on;        /* 1: authentic WMMT trailing catch-up boost, 0: pure raw pace */
  unsigned rng;
  float target_sx;     /* smoothed lateral target (mm) */
  float desired_sx;    /* decision target before smoothing (mm) */
  int react_timer;     /* frames until next tactical lane re-evaluation */
  int overtake_side;   /* -1 left, +1 right, 0 none */
  int overtake_hold;   /* frames to hold overtake lane */
  int jct_side;        /* -1 left, +1 right, 0 undecided */
  int stuck_frames;    /* consecutive low-speed recovery frames */
  float noise_phase;   /* gentle human-like line drift phase */
  float personality;   /* -1..+1 pace variation */
  float smoothness;    /* 0..1: 0 = rough/snappy/late-braking, 1 = smooth/silky/steady */
  float aggression;    /* 0..1: 0 = calm/patient/wide-margin, 1 = aggressive/tight-slicer/blocker */
  /* Telemetry counters for verification */
  int wall_ticks;
  int traffic_hits;
  int traffic_close;
  float speed_sum;
  float speed_peak;
  int ticks;
} ai_slot;

const char *ai_diff_name(int diff);
const char *ai_style_name(const ai_slot *a);

/* Initialize an AI driver slot for a race (rolls randomized Smooth/Rough & Aggressive/Calm traits per race). */
void ai_reset(ai_slot *a, int seat, int difficulty, int boost_on, unsigned seed);

/* Compute one 60 Hz tactical step using native road-space traffic & rival observations (obs, n_obs):
 * fills car_input (throttle/brake) and outputs CMcPilot target lateral offset (out_sx in mm) & steer_bias. */
void ai_step(ai_slot *a, const car_state *c, const car_road_info *road,
             const car_ai_obs *obs, int n_obs,
             car_input *in, float *out_sx, float *out_bias);

/* Pick a random standard car (excluding hidden/secret cars) and difficulty-scaled
 * power/handling tune (used_mask prevents duplicate models across CPU seats).
 * When local_match != 0, enforces at least 14 power tune (680 HP minimum, like original). */
void ai_pick_car(int seat, int diff, int course, int local_match, unsigned *rng,
                 unsigned long long *used_mask,
                 int *out_maker, int *out_car, int *out_color,
                 int *out_power, int *out_handling);

#endif
