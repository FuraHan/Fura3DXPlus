/* track.h: lap / checkpoint / split timer for DLC Tier B tracks (v1.3.3).
 * A track is a custom map (WPK2 + WCL2) plus a manifest "track" route: gates the car crosses in order.
 * Gate 0 is the start / finish line; the timer starts when it is first crossed. laps 0 = point to point
 * (the last gate is the goal). Positions are metres, time seconds (the race clock). Full edition only. */
#ifndef WMMT_TRACK_H
#define WMMT_TRACK_H

#include "dlc.h"

#define TRACK_EV_GATE   1 /* a gate was passed (track_info.last_gate) */
#define TRACK_EV_LAP    2 /* a lap was completed (track_info.last_lap_s) */
#define TRACK_EV_FINISH 4 /* the race is over */

typedef struct {
  int active, finished, started;
  int lap, laps;        /* the lap in progress (1-based), laps to run (0 = point to point) */
  int next, n_gates;    /* the gate to cross next */
  int last_gate;        /* the gate passed last (-1 none) */
  float lap_s;          /* the lap in progress (0 before the start line) */
  float total_s;        /* since the start line */
  float last_lap_s;     /* the lap just done */
  float best_lap_s;     /* the best lap of this session or the stored one (0 none) */
  float split_delta_s;  /* at the last gate: vs the best lap's split there (valid when has_delta) */
  int has_delta;
  int new_record;       /* the finishing total beat the stored one */
  float cur_s;          /* the section in progress: this lap (a circuit) or since the last gate (point to point) */
  int n_done;           /* sections finished: laps (a circuit) or gate to gate stretches */
  float sec_t[DLC_MAX_GATES]; /* each one's time */
} track_info;

#ifdef FURA_LITE
static inline void track_begin(const dlc_gate *g, int n, int laps, float best_total_s, float best_lap_s) { (void)g; (void)n; (void)laps; (void)best_total_s; (void)best_lap_s; }
static inline void track_end(void) {}
static inline int track_step(const float prev[3], const float pos[3], float t) { (void)prev; (void)pos; (void)t; return 0; }
static inline const track_info *track_get(void) { return 0; }
#else
/* g[0..n-1] must outlive the run. best_*: the stored bests (0 none), for the split deltas and the record test */
void track_begin(const dlc_gate *g, int n, int laps, float best_total_s, float best_lap_s);
void track_end(void);
/* one race frame: the car went prev -> pos; t = the race clock. Returns TRACK_EV_* bits */
int track_step(const float prev[3], const float pos[3], float t);
/* NULL when no track is running */
const track_info *track_get(void);
float track_run_best_total(void);
/* a circuit's best lap at each gate, seconds from the start line ([0]: the whole lap): the stored ones, given after track_begin(), or
 * this run's. NULL when there are none */
void track_set_best_splits(const float *s);
const float *track_best_splits(void);
#endif

#endif
