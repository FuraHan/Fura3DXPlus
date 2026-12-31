/* A modded car's own number of gears (src/owngears.h) against the arcade's gearbox: the same car, driven flat out by the arcade's own test pilot over
 * a time attack course, with both. One line for each run: the time to the goal, the top speed, the gears used, and a sum of every step (two builds
 * whose sums match drove the same run to the last digit).
 *
 *   cc -O2 -ffp-contract=off -DRC_FPT=double -DWMMT_EGL -Isrc -Isrc/phys test/owngears_test.c src/car.c src/collide.c src/cmapphys.c \
 *      src/phys/rc_runtime.c src/phys/phys_rc.c -lm
 *   owngears_test <data dir> <car pack, e.g. nis_R35> <course> <power> <handling> <own gears, 0: the arcade's> ...
 *
 * With MT3DX_GEARTEST_MT=0.78 the lever is moved by hand: up at that part of the rev limit. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/car.h"
#include "../src/cardb.h"

/* (src/net.c's, which car.c asks) */
int net_log_on(void) { return 0; }
int net_flash_of(int pcb) { return 0; }
void net_set_flash(int on) {}

static float run(const car_spec *sp, int course) {
  car_state c;
  const int mt = getenv("MT3DX_GEARTEST_MT") != NULL;
  const float hold = mt ? (float)atof(getenv("MT3DX_GEARTEST_MT")) : 0.0f;
  if (car_start(&c, course, mt, sp)) return -1.0f;
  unsigned long long sum = 1469598103934665603ull;
  float top = 0, at[3] = { 0 };
  int lo = 99, hi = 0, shifts = 0, n = 0, still = 0;
  const float len = c.race.remain;
  for (; n < 60 * 900 && c.race.section < c.race.sections; ++n) {
    car_input in = { 0 };
    in.throttle = 1.0f;
    if (mt && c.race.countdown <= 0.0f && still++ > 20) { /* (by hand: the lever a gear on or back by the rev counter) */
      in.shift_up = c.rev_rate > hold, in.shift_down = c.rev_rate < 0.32f * hold && c.gear > 1;
      if (in.shift_up || in.shift_down) still = 0;
    }
    const int was = c.gear;
    car_update(&c, &in);
    shifts += c.gear != was;
    if (c.race.countdown <= 0.0f && c.gear > hi) hi = c.gear;
    if (c.race.countdown <= 0.0f && c.gear < lo) lo = c.gear;
    if (car_kmh(&c) > top) top = car_kmh(&c);
    for (int k = 0; k < 3; ++k)
      if (!at[k] && len - c.race.remain > 1000.0f * (float)(1 << k)) at[k] = c.race.total;
    unsigned char b[16];
    memcpy(b, c.pos, 12), memcpy(b + 12, &c.rpm, 4);
    for (int i = 0; i < 16; ++i) sum = (sum ^ b[i]) * 1099511628211ull;
    if (getenv("MT3DX_GEARTEST_LOG") && n % 30 == 0)
      printf("  %6.2f s %6.1f km/h gear %d %5.0f rpm %6.0f m to go\n", (double)c.race.total, (double)car_kmh(&c), c.gear, (double)c.rpm, (double)c.race.remain);
  }
  printf("  own %2d: %8.3f s (1 km %.2f, 2 km %.2f, 4 km %.2f), top %.1f km/h, gears %d to %d, %d shifts, %d steps, sum %016llx\n",
#ifdef BASELINE
         0,
#else
         sp->own_gears,
#endif
         (double)c.race.total, (double)at[0], (double)at[1], (double)at[2], (double)top, lo, hi, shifts, n, sum);
  return c.race.total;
}

int main(int argc, char **argv) {
  if (argc < 7) { fprintf(stderr, "owngears_test <data dir> <pack> <course> <power> <handling> <gears> ...\n"); return 2; }
  setvbuf(stdout, NULL, _IOLBF, 0);
  setenv("WMMT_PILOT", "1", 1);
  car_set_timer_off(1);
  char err[256];
  if (car_init(argv[1], err, sizeof err)) { puts(err); return 1; }
  const cardb_color *col = NULL;
  for (int m = 0; m < CARDB_ALL && !col; ++m)
    for (int i = 0; i < CARDB_NCARS[m] && !col; ++i)
      if (!strcmp(CARDB_PACKS[CARDB_CARS[m][i].colors[0].pack], argv[2])) col = &CARDB_CARS[m][i].colors[0];
  if (!col) { fprintf(stderr, "no car %s\n", argv[2]); return 1; }
  car_spec sp = { 0 };
  sp.type = (unsigned)col->type, sp.gears = col->gears;
  for (int i = 0; i < 6; ++i) sp.tyres[i] = CARDB_TYRES[col->pack][i];
  sp.spokes = (int)CARDB_TYRES[col->pack][6];
  sp.power = atoi(argv[4]), sp.handling = atoi(argv[5]);
  printf("%s (%d gears), course %s, power %d, handling %d\n", argv[2], col->gears, argv[3], sp.power, sp.handling);
  float arcade = 0.0f;
  int bad = 0;
  for (int k = 6; k < argc; ++k) {
#ifndef BASELINE
    sp.own_gears = atoi(argv[k]);
#endif
    const float t = run(&sp, atoi(argv[3]));
    if (atoi(argv[k]) == 0) arcade = t;
    else if (arcade > 0.0f) printf("          %+.2f %%\n", (double)(100.0f * (t - arcade) / arcade)), bad |= fabsf(t - arcade) > 0.01f * arcade;
  }
  return bad;
}
