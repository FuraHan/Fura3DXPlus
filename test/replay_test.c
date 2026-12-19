/* Desktop self-check of the replay's recorder (src/replay.c): poses recorded, unpacked at the frames and between them, come back as they went in (a rotation to
 * 1e-3, a position exactly at a frame), the counts and kinds with them, a restart clears it, and the ring keeps the newest minutes. No window, no physics.
 * cc -DRC_FPT=double -Isrc test/replay_test.c src/replay.c src/pose.c -lm && ./a.out */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/replay.h"

/* a GL column-major matrix: a turn about the axis (ax, ay, az) by ang, and a position */
static void turn(float *m, float ax, float ay, float az, float ang, float x, float y, float z) {
  const float n = sqrtf(ax * ax + ay * ay + az * az), c = cosf(ang), s = sinf(ang), t = 1.0f - c;
  ax /= n, ay /= n, az /= n;
  m[0] = t * ax * ax + c, m[1] = t * ax * ay + s * az, m[2] = t * ax * az - s * ay, m[3] = 0;
  m[4] = t * ax * ay - s * az, m[5] = t * ay * ay + c, m[6] = t * ay * az + s * ax, m[7] = 0;
  m[8] = t * ax * az + s * ay, m[9] = t * ay * az - s * ax, m[10] = t * az * az + c, m[11] = 0;
  m[12] = x, m[13] = y, m[14] = z, m[15] = 1;
}
static float maxdiff(const float *a, const float *b, int rot_only) {
  float d = 0;
  for (int i = 0; i < 16; ++i) {
    if (rot_only && i >= 12) break;
    if (fabsf(a[i] - b[i]) > d) d = fabsf(a[i] - b[i]);
  }
  return d;
}

static car_state *make(int k) {
  static car_state c;
  memset(&c, 0, sizeof c);
  turn(c.body, 0.3f, 1.0f, 0.1f, 0.01f * (float)k, 100.0f + (float)k * 3.0f, 5.0f, 2000.0f - (float)k * 7.0f);
  for (int w = 0; w < 4; ++w) turn(c.tyre[w], 1, 0, 0, 0.2f * (float)w, 8.0f * (w & 1 ? 1 : -1), 3.0f, 12.0f * (w & 2 ? -1 : 1));
  turn(c.cam_view, 0, 1, 0, 0.5f + 0.001f * (float)k, 0, 0, 0);
  c.cam_view[12] = -50.0f, c.cam_view[13] = -30.0f, c.cam_view[14] = -900.0f;
  c.cam_pos[0] = 1, c.cam_pos[1] = 2, c.cam_pos[2] = 3, c.cam_fov = 1.0f, c.cam_near = 1.5f, c.view = CAR_VIEW_BEHIND;
  c.n_traffic = 2, c.traffic[0].model = 1, c.traffic[1].model = 3;
  turn(c.traffic[0].body, 0, 1, 0, 2.0f, 10, 0, 500), turn(c.traffic[1].body, 0, 1, 0, -1.0f, -10, 0, 700);
  c.rival_shown[1] = 1, turn(c.rival_body[1], 0, 1, 0, 0.7f, 400, 0, 1200);
  c.brake = 1, c.race.countdown = k < 3 ? 4.0f - (float)k : 0.0f, c.race.total = (float)k / 60.0f;
  return &c;
}

int main(void) {
  /* a restart: the countdown is up again */
  for (int k = 0; k < 600; ++k) replay_record(make(k));
  assert(replay_length() > 9.0f && replay_length() < 10.1f);
  replay_reset();
  assert(replay_length() == 0.0f);
  for (int k = 0; k < 600; ++k) replay_record(make(k));
  const float len = replay_length();
  printf("recorded %.2f s\n", (double)len);

  car_state out;
  memset(&out, 0, sizeof out);
  out.n_oncomer = 0;
  float worst_rot = 0, worst_pos = 0;
  for (int fr = 0; fr < 20; ++fr) { /* the frames themselves: the recorded step k = 2 * fr + 1 (every second step is kept) */
    const int k = 2 * fr + 1;
    replay_unpack((float)fr / (float)REPLAY_HZ, &out);
    const car_state *ref = make(k);
    float d = maxdiff(out.body, ref->body, 1);
    if (d > worst_rot) worst_rot = d;
    for (int j = 12; j < 15; ++j) worst_pos = fmaxf(worst_pos, fabsf(out.body[j] - ref->body[j]));
    d = maxdiff(out.cam_view, ref->cam_view, 1);
    if (d > worst_rot) worst_rot = d;
    for (int w = 0; w < 4; ++w) {
      d = maxdiff(out.tyre[w], ref->tyre[w], 0);
      if (d > worst_pos) worst_pos = d;
    }
    assert(out.n_traffic == 2 && out.traffic[0].model == 1 && out.traffic[1].model == 3);
    assert(out.rival_shown[1] && !out.rival_shown[0] && out.brake == 1);
    worst_rot = fmaxf(worst_rot, maxdiff(out.rival_body[1], ref->rival_body[1], 1));
  }
  printf("rotation error %.2e, position error %.2e\n", (double)worst_rot, (double)worst_pos);
  assert(worst_rot < 1e-3f && worst_pos < 1e-3f);

  /* between two frames: the middle of the car's path is the middle of the two positions */
  replay_unpack(0.5f / (float)REPLAY_HZ, &out);
  const float mid = 0.5f * (make(1)->body[12] + make(3)->body[12]);
  assert(fabsf(out.body[12] - mid) < 1e-2f);

  /* the ring: more than the ten minutes kept goes on with the newest */
  replay_reset();
  for (int k = 0; k < 2 * REPLAY_HZ * (REPLAY_MAX_S + 60); ++k) {
    car_state *c = make(3 + k % 500);
    c->race.total = (float)k / 60.0f; /* (the clock only goes on: it going back is a restart) */
    replay_record(c);
  }
  assert(replay_length() <= (float)REPLAY_MAX_S + 0.1f && replay_length() >= (float)REPLAY_MAX_S - 0.1f);
  replay_unpack(replay_length(), &out);
  puts("replay_test: ok");
  return 0;
}
