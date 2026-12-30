/* The benchmark's numbers (docs/features/BENCHMARK.md): what is kept of each frame, and what is made of a scene's frames. No GL and nothing of the
 * game in it: test/bench_test.c. The scenes themselves and the report are in app.c (bench_*). */
#ifndef BENCH_H
#define BENCH_H

#include <stdlib.h>

#define BENCH_VERSION 1 /* the scenes as they are: another car, road or length is another version, its numbers not to be compared */
enum { BENCH_STORY, BENCH_TEAMS, BENCH_SPLIT, BENCH_SCENES, BENCH_RACE = BENCH_SCENES /* (a race that is none of them: the Switch's debug build records any) */ };
static const char *const BENCH_ID[BENCH_SCENES + 1] = { "story_111", "team_battle_12", "4p_wangan_split", "race" };
static const char *const BENCH_TITLE[BENCH_SCENES + 1] = { "STORY 111", "12 CARS", "4 VIEWS", "RACE" };
#define BENCH_WARM 120   /* the race's first steps, not counted */
#define BENCH_STEPS 2700 /* a scene's length in the game's own steps (60 a second), so that a slow device drives the same road */
#define BENCH_GPU_EVERY 120 /* steps between two looks at the GPU */

typedef struct {
  unsigned char scene, late; /* late: a frame the look at the GPU held up: not counted */
  short steps;
  float dt, phys, draw, swap, gpu; /* ms; gpu -1: not looked at */
} bench_sample;

enum { BENCH_BY_CPU, BENCH_BY_GPU, BENCH_BY_SCREEN };
static const char *const BENCH_BY[3] = { "CPU", "GPU", "SCREEN" };
typedef struct {
  int frames, steps, slow; /* the frames counted; the steps of all, late ones too; slow: under 57 a second */
  float fps, low, best;    /* the average, of the slowest frame in a hundred, of the fastest in twenty */
  float dt[4], phys[2], draw[2], step, swap, gpu; /* dt: average, p50, p95, longest; phys, draw: a frame's, average, p95; step: a step's physics; gpu: the wait for it, -1 none */
  float speed;             /* the game's speed, 1 as it should be */
  int by;                  /* what holds the frame rate (BENCH_BY_*) */
} bench_result;

static int bench_cmp(const void *a, const void *b) {
  const float x = *(const float *)a, y = *(const float *)b;
  return (x > y) - (x < y);
}
static float bench_pct(const float *sorted, int n, float p) { return n > 0 ? sorted[(int)(p / 100.0f * (float)(n - 1))] : 0.0f; }

/* a scene's frames; room: space for n floats. uncapped: the frames did not wait for the screen. 0: there are none */
static int bench_stats(const bench_sample *s, int n, int scene, int uncapped, float *room, bench_result *r) {
  *r = (bench_result){ .gpu = -1.0f };
  double gpu = 0.0, cpu = 0.0, sum[4] = { 0 };
  int looks = 0, steps = 0;
  for (int i = 0; i < n; ++i) {
    if (s[i].scene != scene) continue;
    r->steps += s[i].steps;
    if (s[i].gpu >= 0.0f) gpu += s[i].gpu, cpu += s[i].phys + s[i].draw, looks++;
    if (s[i].late) continue;
    sum[0] += s[i].dt, sum[1] += s[i].phys, sum[2] += s[i].draw, sum[3] += s[i].swap;
    r->slow += s[i].dt > 17.5f;
    r->frames++, steps += s[i].steps;
  }
  if (!r->frames || sum[0] <= 0.0) return 0;
  const float k = 1.0f / (float)r->frames;
  for (int f = 0; f < 3; ++f) {
    int m = 0;
    for (int i = 0; i < n; ++i)
      if (s[i].scene == scene && !s[i].late) room[m++] = f == 0 ? s[i].dt : f == 1 ? s[i].phys : s[i].draw;
    qsort(room, (size_t)m, sizeof *room, bench_cmp);
    if (f == 1) r->phys[1] = bench_pct(room, m, 95.0f);
    if (f == 2) r->draw[1] = bench_pct(room, m, 95.0f);
    if (f) continue;
    r->dt[1] = bench_pct(room, m, 50.0f), r->dt[2] = bench_pct(room, m, 95.0f), r->dt[3] = room[m - 1];
    const float p99 = bench_pct(room, m, 99.0f), p5 = bench_pct(room, m, 5.0f);
    r->low = p99 > 0.0f ? 1000.0f / p99 : 0.0f, r->best = p5 > 0.0f ? 1000.0f / p5 : 0.0f;
  }
  r->dt[0] = (float)sum[0] * k, r->phys[0] = (float)sum[1] * k, r->draw[0] = (float)sum[2] * k, r->swap = (float)sum[3] * k;
  r->fps = 1000.0f / r->dt[0];
  r->speed = (float)((double)steps * 1000.0 / 60.0 / sum[0]);
  if (steps) r->step = (float)(sum[1] / steps);
  if (looks) r->gpu = (float)(gpu / looks);
  /* The CPU's work as it is in the frames looked at: in the others its drawing can hold a wait for a GPU that is behind. A frame that waits for nothing is as
   * long as that work, or longer because of the GPU. One that waits for the screen: at the game's 60 and steady it is the screen; under that the GPU if it
   * takes longer than the CPU, or if the CPU has time left in a 60th of a second */
  const float work = looks ? (float)(cpu / looks) : r->phys[0] + r->draw[0];
  if (uncapped) r->by = r->dt[0] > work * 1.2f ? BENCH_BY_GPU : BENCH_BY_CPU;
  else r->by = r->fps >= 57.0f && r->fps >= 0.95f * r->best ? BENCH_BY_SCREEN : r->gpu > work || work < 14.0f ? BENCH_BY_GPU : BENCH_BY_CPU;
  return 1;
}

#endif
