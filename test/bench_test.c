/* gcc -Wall -Wextra -o /tmp/bench_test test/bench_test.c -lm && /tmp/bench_test */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../src/bench.h"

static bench_sample s[1000];
static float room[1000];
static int near(float a, float b) { return fabsf(a - b) < 0.05f; }
/* 1000 frames of one scene: this long, the CPU's and the GPU's part */
static bench_result run(float dt, int steps, float cpu, float gpu, int uncapped) {
  bench_result r;
  for (int i = 0; i < 1000; ++i) s[i] = (bench_sample){ BENCH_STORY, 0, (short)steps, dt, cpu * 0.25f, cpu * 0.75f, 1.0f, i % 100 ? -1.0f : gpu };
  assert(bench_stats(s, 1000, BENCH_STORY, uncapped, room, &r));
  return r;
}

int main(void) {
  bench_result r = run(1000.0f / 60.0f, 1, 6.0f, 9.0f, 0);
  assert(r.frames == 1000 && r.steps == 1000 && r.slow == 0);
  assert(near(r.fps, 60) && near(r.low, 60) && near(r.speed, 1) && near(r.phys[0], 1.5f) && near(r.step, 1.5f) && near(r.draw[0], 4.5f) && near(r.gpu, 9) && near(r.swap, 1));
  assert(r.by == BENCH_BY_SCREEN);
  assert(run(25.0f, 1, 12.0f, 22.0f, 0).by == BENCH_BY_GPU && run(25.0f, 1, 22.0f, 12.0f, 0).by == BENCH_BY_CPU);
  r = run(1000.0f / 30.0f, 2, 12.0f, 22.0f, 0); /* a steady 30: not the screen's doing, though every frame is as long */
  assert(near(r.speed, 1) && r.slow == 1000 && r.by == BENCH_BY_GPU);
  assert(run(1000.0f / 30.0f, 2, 8.0f, 5.0f, 0).by == BENCH_BY_GPU); /* (the GPU began before the CPU was done: its wait is short, but the CPU has time left) */
  assert(near(run(50.0f, 2, 40.0f, 5.0f, 0).speed, 2.0f / 3.0f)); /* 20 a second, two steps at most: the game is slow */
  assert(run(3.0f, 0, 2.8f, 1.0f, 1).by == BENCH_BY_CPU && run(8.0f, 0, 2.8f, 5.0f, 1).by == BENCH_BY_GPU);

  run(25.0f, 1, 24.0f, 20.0f, 0); /* the drawing waits for the GPU in every frame but the ones looked at */
  for (int i = 0; i < 1000; i += 100) s[i].draw = 2.0f, s[i].late = 1;
  assert(bench_stats(s, 1000, BENCH_STORY, 0, room, &r) && r.by == BENCH_BY_GPU && near(r.speed, 2.0f / 3.0f));

  /* 20 frames of a thousand five times as long: they are the lowest hundredth; the ones the look at the GPU held up are not */
  run(10.0f, 1, 4.0f, 4.0f, 1);
  for (int i = 0; i < 20; ++i) s[i * 50].dt = 50.0f;
  for (int i = 0; i < 20; ++i) s[i * 50 + 1].dt = 90.0f, s[i * 50 + 1].late = 1;
  assert(bench_stats(s, 1000, BENCH_STORY, 1, room, &r));
  assert(r.frames == 980 && r.steps == 1000 && near(r.low, 20) && near(r.dt[1], 10) && near(r.dt[3], 50) && r.slow == 20);

  /* the scenes apart; one with no frames, or none that count, has no result */
  for (int i = 500; i < 1000; ++i) s[i] = (bench_sample){ BENCH_SPLIT, 0, 1, 40.0f, 1, 1, 1, -1.0f };
  assert(bench_stats(s, 1000, BENCH_SPLIT, 0, room, &r) && r.frames == 500 && near(r.fps, 25) && r.gpu < 0.0f);
  assert(!bench_stats(s, 1000, BENCH_TEAMS, 0, room, &r) && !bench_stats(s, 0, BENCH_STORY, 0, room, &r) && r.gpu < 0.0f);
  s[0] = (bench_sample){ BENCH_TEAMS, 1, 1, 5, 1, 1, 1, 1 };
  assert(!bench_stats(s, 1, BENCH_TEAMS, 0, room, &r));
  s[0].late = 0;
  assert(bench_stats(s, 1, BENCH_TEAMS, 0, room, &r) && near(r.low, 200) && near(r.dt[3], 5));
  puts("bench: ok");
  return 0;
}
