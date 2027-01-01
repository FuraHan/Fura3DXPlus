/* track.c: the gate / lap / split logic of DLC Tier B tracks (docs/features/CUSTOM_COURSES.md). */
#include "track.h"

#include <math.h>
#include <string.h>

static track_info T;
static const dlc_gate *G;
static float split[DLC_MAX_GATES];      /* this lap's, at each gate */
static float best_split[DLC_MAX_GATES]; /* the best lap's */
static float lap_t0, start_t, stored_total, sec_t0;
static int have_best_split;

void track_begin(const dlc_gate *g, int n, int laps, float best_total_s, float best_lap_s) {
  memset(&T, 0, sizeof T);
  memset(split, 0, sizeof split);
  memset(best_split, 0, sizeof best_split);
  have_best_split = 0;
  G = g;
  T.n_gates = n > DLC_MAX_GATES ? DLC_MAX_GATES : n;
  T.laps = laps;
  T.last_gate = -1;
  T.best_lap_s = best_lap_s;
  stored_total = best_total_s;
  T.active = g && n >= 2;
  T.lap = 1;
}

void track_end(void) { memset(&T, 0, sizeof T); G = NULL; }

const track_info *track_get(void) { return T.active ? &T : NULL; }

/* did the step prev -> pos cross gate k forward, inside its width and height band? */
static int crossed(const dlc_gate *g, const float prev[3], const float pos[3]) {
  float yaw = g->yaw * 0.01745329252f, fx = sinf(yaw), fz = cosf(yaw);
  float p0 = (prev[0] - g->pos[0]) * fx + (prev[2] - g->pos[2]) * fz; /* along the travel direction */
  float p1 = (pos[0] - g->pos[0]) * fx + (pos[2] - g->pos[2]) * fz;
  if (!(p0 < 0.0f && p1 >= 0.0f)) return 0; /* forward crossing only */
  float u = p0 / (p0 - p1);
  float x = prev[0] + u * (pos[0] - prev[0]) - g->pos[0], z = prev[2] + u * (pos[2] - prev[2]) - g->pos[2];
  float y = prev[1] + u * (pos[1] - prev[1]) - g->pos[1];
  float side = x * fz - z * fx; /* across the road */
  return fabsf(side) <= 0.5f * g->width && fabsf(y) <= 6.0f;
}

int track_step(const float prev[3], const float pos[3], float t) {
  if (!T.active || T.finished) return 0;
  int ev = 0;
  if (!T.started) { /* waiting for the start line */
    if (crossed(&G[0], prev, pos)) {
      T.started = 1;
      start_t = lap_t0 = sec_t0 = t;
      T.next = 1;
      T.last_gate = 0;
      ev |= TRACK_EV_GATE;
    }
    return ev;
  }
  T.total_s = t - start_t;
  T.lap_s = t - lap_t0;
  T.cur_s = t - (T.laps > 0 ? lap_t0 : sec_t0);
  int last = T.n_gates - 1;
  int target = T.next;
  int is_finish_line = T.laps > 0 && target >= T.n_gates; /* a circuit: after the last gate, the start line */
  const dlc_gate *g = &G[is_finish_line ? 0 : target];
  if (!crossed(g, prev, pos)) return 0;
  ev |= TRACK_EV_GATE;
  T.last_gate = is_finish_line ? 0 : target;
  if (!is_finish_line) {
    split[target] = t - lap_t0;
    T.has_delta = have_best_split;
    T.split_delta_s = have_best_split ? split[target] - best_split[target] : 0.0f;
    if (T.laps == 0 && T.n_done < DLC_MAX_GATES) T.sec_t[T.n_done++] = t - sec_t0, sec_t0 = t;
    T.next++;
    if (T.laps == 0 && target == last) { /* point to point: the goal */
      T.finished = 1;
      T.total_s = t - start_t;
      T.last_lap_s = T.total_s;
      ev |= TRACK_EV_FINISH;
    } else if (T.laps > 0 && T.next > last) {
      T.next = T.n_gates; /* now the start line */
    }
  } else { /* a lap */
    float lap = t - lap_t0;
    T.last_lap_s = lap;
    split[0] = lap;
    if (T.n_done < DLC_MAX_GATES) T.sec_t[T.n_done++] = lap;
    if (T.best_lap_s <= 0.0f || lap < T.best_lap_s) {
      T.best_lap_s = lap;
      memcpy(best_split, split, sizeof best_split);
      have_best_split = 1;
    }
    ev |= TRACK_EV_LAP;
    if (T.lap >= T.laps) {
      T.finished = 1;
      T.total_s = t - start_t;
      ev |= TRACK_EV_FINISH;
    } else {
      T.lap++;
      lap_t0 = t;
      T.next = 1;
      T.lap_s = 0.0f;
    }
  }
  if (T.finished) T.new_record = stored_total <= 0.0f || T.total_s < stored_total;
  return ev;
}

void track_set_best_splits(const float *s) {
  memcpy(best_split, s, sizeof best_split[0] * (size_t)T.n_gates);
  have_best_split = 1;
}
const float *track_best_splits(void) { return have_best_split ? best_split : NULL; }

float track_run_best_total(void) { return T.finished ? T.total_s : 0.0f; }
