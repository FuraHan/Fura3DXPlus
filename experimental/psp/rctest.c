/* rctest.c: the physics over many races, a checksum of all of the arcade's memory every 60 frames (rctest.sh compares two builds of it) */
#include "car.h"
#include "cardb.h"
#include "phys/rc_runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t sum(void) { uint32_t h = 2166136261u; const uint32_t *p = (const uint32_t *)(const void *)rc_mem; for (uint32_t i = 0; i < RC_MEM_SIZE / 4; ++i) h = (h ^ p[i]) * 16777619u; return h; }
static car_spec car_of(int mk, int ci, int power, int handling) {
  const cardb_color *col = &CARDB_CARS[mk][ci].colors[0];
  car_spec sp = CAR_SPEC_FD3S;
  sp.type = (unsigned)col->type, sp.gears = col->gears, sp.spokes = (int)CARDB_TYRES[col->pack][6], sp.power = power, sp.handling = handling;
  for (int i = 0; i < 6; ++i) sp.tyres[i] = CARDB_TYRES[col->pack][i];
  return sp;
}
static car_rival rival(int mk, int ci, int who, int series) {
  car_spec s = car_of(mk, ci, 0, 0);
  car_rival r = { .type = s.type, .spokes = s.spokes, .character = who, .level = who & 1, .series = series };
  memcpy(r.tyres, s.tyres, sizeof r.tyres);
  return r;
}
int main(int argc, char **argv) { /* DATA FRAMES RACE...: race = kind * 100 + course */
  char err[256];
  if (car_init(argv[1], err, sizeof err)) { puts(err); return 1; }
  const int frames = atoi(argv[2]);
  for (int a = 3; a < argc; ++a) {
    const int race = atoi(argv[a]), kind = race / 100, course = race % 100, mk = race % 5;
    car_spec sp = car_of(mk, race % CARDB_NCARS[mk], kind * 5 % 20, 14);
    car_rival r[CAR_TEN_RIVALS];
    for (int i = 0; i < CAR_TEN_RIVALS; ++i) r[i] = rival((i + course) % 5, i % 3, 1 + i % 12, course);
    car_set_rivals(NULL, 0), car_set_ta_traffic(kind == 1);
    if (kind == 2) car_set_rivals(r, 1);
    if (kind == 3) car_set_ten(333 + course % 10, course % 10, r, CAR_TEN_RIVALS);
    car_state c;
    if (car_start(&c, kind == 3 ? 0 : course, kind == 4, &sp)) { printf("%d: start failed\n", race); continue; }
    if (kind == 5) setenv("WMMT_PILOT", "1", 1); else if (kind != 3 && kind != 2) unsetenv("WMMT_PILOT"); else setenv("WMMT_PILOT", "1", 1);
    for (int i = 0; i < frames; ++i) {
      car_input in = { 0 };
      in.throttle = i % 500 < 430, in.brake = i % 700 > 660, in.shift_up = kind == 4 && i % 90 == 89;
      if (kind != 5) in.steer = i % 240 > 200 ? 0.6f : i % 240 > 160 ? -0.6f : 0;
      car_update(&c, &in);
      c.impact = 0;
      if (i % 60 == 59) printf("%d %d %08x %.3f %.0f %.1f %.1f %.1f\n", race, i, sum(), car_kmh(&c), c.rpm, c.pos[0], c.pos[1], c.pos[2]);
    }
  }
}
