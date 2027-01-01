/* track_test.c: the Tier B gate / lap logic. cc -Isrc test/track_test.c src/track.c -lm -o /tmp/track_test */
#include "track.h"
#include <assert.h>
#include <stdio.h>

/* a square circuit: gate 0 on the +z side heading +x, then round */
static const dlc_gate G[4] = {
  { { 0, 0, 0 }, 90.0f, 20.0f },     /* start line, travel +x */
  { { 100, 0, 50 }, 0.0f, 20.0f },   /* travel +z */
  { { 50, 0, 100 }, 270.0f, 20.0f }, /* travel -x */
  { { 0, 0, 50 }, 180.0f, 20.0f },   /* travel -z */
};

static int run(const float (*p)[3], int n, float dt, int *evs) {
  int all = 0;
  for (int i = 1; i < n; ++i) { int e = track_step(p[i - 1], p[i], (float)i * dt); evs[i] = e; all |= e; }
  return all;
}

int main(void) {
  /* one lap: -10,0 -> through each gate -> back through the line */
  float lap[][3] = { { -10, 0, 0 }, { 10, 0, 0 }, { 100, 0, 40 }, { 100, 0, 60 }, { 50, 0, 110 }, { 50, 0, 90 }, { 0, 0, 60 }, { 0, 0, 40 }, { -10, 0, 0 }, { 10, 0, 0 } };
  int ev[16] = { 0 };
  track_begin(G, 4, 1, 0.0f, 0.0f);
  assert(track_get() && !track_get()->started);
  /* a wrong-way pass over the line does not start it */
  float back[][3] = { { 10, 0, 0 }, { -10, 0, 0 } };
  track_step(back[0], back[1], 0.0f);
  assert(!track_get()->started);
  int all = run(lap, 10, 1.0f, ev);
  assert(all & TRACK_EV_GATE);
  assert(all & TRACK_EV_LAP);
  assert(all & TRACK_EV_FINISH);
  assert(track_get()->finished && track_get()->new_record);

  /* skipping gate 2 does not count the lap */
  track_begin(G, 4, 1, 0.0f, 0.0f);
  float skip[][3] = { { -10, 0, 0 }, { 10, 0, 0 }, { 100, 0, 40 }, { 100, 0, 60 }, { 0, 0, 60 }, { 0, 0, 40 }, { -10, 0, 0 }, { 10, 0, 0 } };
  all = run(skip, 8, 1.0f, ev);
  assert(!(all & (TRACK_EV_LAP | TRACK_EV_FINISH)));

  /* two laps, the second faster: the lap event comes twice, the second lap's split shows a negative delta, the stored record is beaten */
  track_begin(G, 4, 2, 100.0f, 0.0f);
  int laps_done = 0, fin = 0, neg_delta = 0;
  float t = 0.0f;
  for (int rep = 0; rep < 2; ++rep)
    for (int i = (rep ? 3 : 1); i < 10; ++i) {
      t += rep ? 0.5f : 1.0f;
      int e = track_step(lap[i - 1], lap[i], t);
      laps_done += (e & TRACK_EV_LAP) != 0;
      fin += (e & TRACK_EV_FINISH) != 0;
      if (rep && (e & TRACK_EV_GATE) && track_get()->has_delta && track_get()->split_delta_s < 0.0f) neg_delta = 1;
    }
  assert(laps_done == 2 && fin == 1 && neg_delta);
  assert(track_get()->finished && track_get()->new_record && track_get()->best_lap_s < track_get()->last_lap_s + 1e-3f);

  /* the best lap's gate times, kept and given to the next run: its first lap shows a difference */
  float kept[4];
  assert(track_best_splits());
  for (int i = 0; i < 4; ++i) kept[i] = track_best_splits()[i];
  const float best = track_get()->best_lap_s;
  assert(kept[0] == best && kept[1] > 0.0f && kept[1] < kept[2] && kept[2] < kept[3] && kept[3] < best);
  track_begin(G, 4, 2, 0.0f, best);
  assert(!track_best_splits());
  track_set_best_splits(kept);
  for (int i = 1; i < 4; ++i) track_step(lap[i - 1], lap[i], (float)i);
  assert(track_get()->has_delta && track_get()->lap == 1 && track_get()->split_delta_s > 0.0f);

  /* point to point: the last gate is the goal */
  track_begin(G, 4, 0, 0.0f, 0.0f);
  all = run(lap, 8, 1.0f, ev);
  assert((all & TRACK_EV_FINISH) && !(all & TRACK_EV_LAP));
  printf("track_test: ok\n");
  return 0;
}
