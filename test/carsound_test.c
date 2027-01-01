/* The other cars' engines and the followed car's place (src/sound.c: snd_from_ear, snd_level_at, snd_around), by the mixer's own output.
 *
 *   cc -O2 -Isrc test/carsound_test.c src/sound.c -lm -o carsound_test && ./carsound_test output/data */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "sound.h"

float car_kmh(const car_state *c) { return c->speed * 3.6f; }

static int failed;
#define CHECK(x) do { if (!(x)) printf("FAILED line %d: %s\n", __LINE__, #x), failed = 1; } while (0)

static car_state car[CAR_VERSUS_MAX];
/* half a second of slot s alone at this pan and gain: each side's level */
static void hear(int s, float pan, float gain, float *l, float *r) {
  static short buf[2 * SND_RATE / 60];
  const car_input in = { .throttle = 1 };
  double sl = 0, sr = 0;
  for (int f = 0; f < 60; ++f) {
    for (int k = 0; k < CAR_VERSUS_MAX; ++k) snd_update_p(k, &car[k], &in, 1.0f / 60.0f, k == s ? pan : 0.0f, k == s ? gain : 0.0f);
    snd_mix(buf, SND_RATE / 60);
    for (int i = 0; f >= 30 && i < SND_RATE / 60; ++i) sl += buf[2 * i] * buf[2 * i], sr += buf[2 * i + 1] * buf[2 * i + 1];
  }
  *l = (float)sqrt(sl / (SND_RATE / 2)), *r = (float)sqrt(sr / (SND_RATE / 2));
}

int main(int argc, char **argv) {
  /* a camera at (100, 0, 0) that looks along -z: right is +x */
  const float view[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -100, 0, 0, 1 }, eye[3] = { 100, 0, 0 };
  float pan, l, r, l2, r2;
  snd_ear(view, eye);
  CHECK(fabsf(snd_from_ear((float[3]){ 400, 0, 0 }, &pan) - 30.0f) < 0.01f && fabsf(pan - 0.7f) < 0.001f);
  CHECK(snd_from_ear((float[3]){ -200, 0, 0 }, &pan) > 29.9f && pan < -0.69f);
  CHECK(snd_from_ear((float[3]){ 100, 0, -500 }, &pan) > 49.9f && pan == 0.0f);
  CHECK(snd_from_ear(eye, &pan) == 0.0f && pan == 0.0f);

  CHECK(snd_level_at(5, 1) == 1.0f && snd_level_at(20, 1) == 0.5f && snd_level_at(2000, 1) == 0.25f);
  CHECK(snd_level_at(0, 0) == snd_level_at(SND_NEAR_M, 0) && snd_level_at(10, 0) > snd_level_at(30, 0) && snd_level_at(30, 0) > 0 && snd_level_at(151, 0) == 0);
  snd_set_others(0);
  CHECK(snd_level_at(0, 0) == 0.0f && snd_level_at(5, 1) == 1.0f);
  snd_set_others(1);

  if (argc > 1) {
    snd_init(argv[1]);
    for (int k = 0; k < CAR_VERSUS_MAX; ++k) snd_set_car_p(k, 5, 24), car[k].rpm = 6000, car[k].se.loop_b = car[k].se.loop_c = -1;
    const int last = CAR_VERSUS_MAX - 1;
    hear(last, 0.7f, 0.5f, &l, &r);
    CHECK(r > 2 * l && l > 1);
    hear(last, -0.7f, 0.5f, &l2, &r2);
    CHECK(l2 > 2 * r2);
    hear(last, 0, 0, &l, &r);
    CHECK(l < 1 && r < 1);
    /* the followed car's tyres, not the first one's */
    for (int k = 0; k < CAR_VERSUS_MAX; ++k) car[k].rpm = 0;
    car[0].se.slip_vol = 1;
    hear(0, 0, 1, &l, &r);
    snd_around(last);
    hear(0, 0, 1, &l2, &r2);
    CHECK(l > 2 * l2);
    car[last].se.slip_vol = 1, car[0].se.slip_vol = 0;
    hear(last, 0, 1, &l2, &r2);
    CHECK(l2 > 0.8f * l);
  }
  puts(failed ? "carsound: FAILED" : "carsound: ok");
  return failed;
}
