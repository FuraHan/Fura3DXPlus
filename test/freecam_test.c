/* The Free Cam (src/freecam.c) on a made-up car: how its cameras move, its path, DIRECTOR's shots, and that no two of its buttons share a place.
 * No game data, no graphics.
 *
 *   gcc -O1 -Wall -Isrc test/freecam_test.c src/ai.c -lm -o /tmp/freecam_test && /tmp/freecam_test
 */
#include "../src/freecam.c"
#include "../src/camhit.c"
#include "../src/cardlc.h"

/* ---- what it takes from the rest of the game ---- */
static float edge = 170.0f;
const cardb_car *cardlc_cars[CARDB_CUSTOM + 1]; /* (ai.c: no car packs) */
int cardlc_n[CARDB_CUSTOM + 1];
float hud_ui_edge(void) { return edge; }
float hud_ui_text_width(const char *s, float px) { return (float)strlen(s) * 12.0f * 7.0f / 17.0f * px; } /* (the game font's) */
void hud_ui_begin(float w, float h) { (void)w, (void)h; }
void hud_ui_end(void) {}
float hud_ui_text(const char *s, float x, float y, float px, float r, float g, float b, float a) { (void)y, (void)r, (void)g, (void)b, (void)a; return x + hud_ui_text_width(s, px); }
void hud_ui_rect(float x, float y, float w, float h, float r, float g, float b, float a) { (void)x, (void)y, (void)w, (void)h, (void)r, (void)g, (void)b, (void)a; }
void hud_ui_rrect(float x, float y, float w, float h, float rad, float r, float g, float b, float a) { (void)x, (void)y, (void)w, (void)h, (void)rad, (void)r, (void)g, (void)b, (void)a; }
void hud_ui_srrect(float x, float y, float w, float h, float rad, float t, float r, float g, float b, float a) { (void)x, (void)y, (void)w, (void)h, (void)rad, (void)t, (void)r, (void)g, (void)b, (void)a; }
void hud_ui_tri(float x0, float y0, float x1, float y1, float x2, float y2, float r, float g, float b, float a) { (void)x0, (void)y0, (void)x1, (void)y1, (void)x2, (void)y2, (void)r, (void)g, (void)b, (void)a; }
void hud_ui_button(float x, float y, float w, float h, int on) { (void)x, (void)y, (void)w, (void)h, (void)on; }
float car_body_top(void) { return 13.0f; }
/* a straight road along +z, 14 m wide: odo is z, sx is -x (mm); on: there is one */
static int road_on;
static float road_car[2];
int car_road_own(float *odo, float *sx) { *odo = 100.0f * road_car[1], *sx = -100.0f * road_car[0]; return road_on; }
int car_road_place(float odo, float sx, float *x, float *z, float *yaw) { *x = -0.01f * sx, *z = 0.01f * odo, *yaw = 0.0f; return road_on; }
int car_road_from(float odo, float sx, car_road_info *r) {
  memset(r, 0, sizeof *r), r->valid = 1, r->odo = odo, r->sx = sx, r->sx_min = -7000.0f, r->sx_max = 7000.0f;
  for (int i = 0; i < CAR_ROAD_AHEAD; ++i) {
    r->lo[i] = -7000.0f, r->hi[i] = 7000.0f;
    for (int n = 0; n < CAR_ROAD_ISLANDS; ++n) r->isl_lo[n][i] = 1e9f, r->isl_hi[n][i] = -1e9f;
  }
  return road_on;
}
float car_kmh(const car_state *c) { return fabsf(c->speed) * 3.6f; }
void car_cam_lookat(float V[16], float out[3], const float eye[3], const float at[3], const float up[3]) { /* as cam_build_lookat (src/car.c) */
  float f[3], s[3], u[3], l = 0.0f;
  for (int i = 0; i < 3; ++i) f[i] = at[i] - eye[i], l += f[i] * f[i];
  for (int i = 0; i < 3; ++i) f[i] /= sqrtf(l);
  s[0] = f[1] * up[2] - f[2] * up[1], s[1] = f[2] * up[0] - f[0] * up[2], s[2] = f[0] * up[1] - f[1] * up[0];
  l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
  for (int i = 0; i < 3; ++i) s[i] /= l;
  u[0] = s[1] * f[2] - s[2] * f[1], u[1] = s[2] * f[0] - s[0] * f[2], u[2] = s[0] * f[1] - s[1] * f[0];
  memset(V, 0, 16 * sizeof *V);
  for (int i = 0; i < 3; ++i) V[i * 4] = s[i], V[i * 4 + 1] = u[i], V[i * 4 + 2] = -f[i], V[12] -= s[i] * eye[i], V[13] -= u[i] * eye[i], V[14] += f[i] * eye[i], out[i] = eye[i];
  V[15] = 1.0f;
}

/* a map of made-up faces */
static float WV[512][3];
static uint32_t WT[512][3];
static uint32_t wn, wt;
int wpk_open(wpk_scene *s, const char *path) {
  (void)path, memset(s, 0, sizeof *s);
  s->n_chunk = s->n_batch = 1, s->chunks = calloc(1, sizeof *s->chunks);
  s->chunks[0] = (wpk_chunk){ .lo = { -1e6f, -1e6f, -1e6f }, .hi = { 1e6f, 1e6f, 1e6f }, .n = 1 };
  return 0;
}
void wpk_free(wpk_scene *s) { free(s->chunks), memset(s, 0, sizeof *s); }
int wpk_solid(wpk_scene *s, uint32_t b, uint32_t *n, uint32_t *t, float *xyz, uint32_t *tri, int *fence) {
  (void)s, (void)b, *fence = 0, *n = wn, *t = wt;
  if (xyz) memcpy(xyz, WV, wn * 12), memcpy(tri, WT, wt * 12);
  return 1;
}
static void face(float ax, float ay, float az, float bx, float by, float bz, float cx, float cy, float cz) { /* a, b, c and the fourth corner */
  const float v[4][3] = { { ax, ay, az }, { bx, by, bz }, { cx, cy, cz }, { ax + cx - bx, ay + cy - by, az + cz - bz } };
  memcpy(WV[wn], v, sizeof v), memcpy(WT[wt], (uint32_t[2][3]){ { wn, wn + 1, wn + 2 }, { wn, wn + 2, wn + 3 } }, 24), wn += 4, wt += 2;
}
static void walls_done(void) { camhit_open(NULL), camhit_open("made up"); for (int i = 0; i < 3; ++i) camhit_near((float[3]){ 0 }, 1, 100.0f); }
static void walls_none(void) { camhit_open(NULL), camhit_cars_begin(), wn = wt = 0; }

static int fails, checks;
static void ok(int good, const char *what, double got, double want) {
  ++checks;
  if (!good) ++fails, printf("FAIL %s: %g, wanted %g\n", what, got, want);
}
static car_state car;
static void car_at(float x, float z, float yaw, float kmh) {
  float *b = car.body;
  memset(b, 0, 16 * sizeof *b);
  b[0] = cosf(yaw), b[2] = -sinf(yaw), b[5] = 1.0f, b[8] = sinf(yaw), b[10] = cosf(yaw), b[12] = x, b[14] = z, b[15] = 1.0f;
  car.speed = kmh / 3.6f;
}
static void open_at(int mode, int moving) {
  memset(&car, 0, sizeof car);
  car_at(0.0f, 0.0f, 0.0f, 100.0f);
  const float eye[3] = { 0.0f, 20.0f, -50.0f }, at[3] = { 0.0f, 10.0f, 0.0f }, up[3] = { 0.0f, 1.0f, 0.0f };
  car_cam_lookat(car.cam_view, car.cam_pos, eye, at, up);
  car.cam_fov = 1.0f;
  freecam_begin(&car, 1, 0);
  freecam_test(mode, moving, 0, 0);
}
static double car_t; /* the car's clock: with the frame's, unless a test runs it apart */
static void frame(float dt, const float *ax) { freecam_step(dt, &car, ax), car_t += (double)dt, freecam_apply(&car, car_t); }
static float speed(void) { return sqrtf(F.vel[0] * F.vel[0] + F.vel[1] * F.vel[1] + F.vel[2] * F.vel[2]); }
static int finite_view(void) {
  for (int i = 0; i < 16; ++i)
    if (!isfinite(car.cam_view[i])) return 0;
  for (int i = 0; i < 3; ++i)
    if (!isfinite(car.cam_pos[i])) return 0;
  return isfinite(car.cam_fov);
}

/* the same sticks at another frame rate end in the same place */
static void flight(int mode, int hz, float out[4]) {
  float ax[8] = { 0 };
  open_at(mode, 0);
  frame(0.0f, NULL);
  F.yaw = F.hd = 0.0f, F.pitch = F.gp = 0.0f;
  for (int i = 0; i < 6 * hz; ++i) {
    const float t = (float)i / (float)hz;
    ax[AXIS_LEFTY] = t < 3.0f ? -1.0f : 0.0f, ax[AXIS_RIGHTX] = t >= 1.0f && t < 2.0f ? 0.7f : 0.0f;
    frame(1.0f / (float)hz, ax);
  }
  memcpy(out, F.pos, 3 * sizeof *out), out[3] = F.hd;
}
static void test_rates(void) {
  for (int m = M_DRONE; m <= M_FPV; ++m) {
    float a[4], b[4];
    flight(m, 60, a);
    const float way = sqrtf(a[0] * a[0] + (a[2] + 50.0f) * (a[2] + 50.0f));
    for (int k = 0; k < 2; ++k) {
      flight(m, k ? 144 : 30, b);
      const float d = sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
      printf("  %s at %d Hz: %.1f units off after %.0f\n", CAM[m].name, k ? 144 : 30, (double)d, (double)way);
      ok(d < 0.02f * way, "same flight at another rate", d, 0.02 * way);
    }
  }
}
static void test_drone(void) {
  float ax[8] = { 0 };
  open_at(M_DRONE, 0);
  ax[AXIS_LEFTY] = -1.0f;
  frame(1.0f / 60.0f, ax);
  ok(speed() < 5.0f, "drone starts softly", speed(), 0);
  for (int i = 0; i < 480; ++i) frame(1.0f / 60.0f, ax);
  ok(fabsf(speed() - SPEED_UPS[1]) < 3.0f, "drone's top speed", speed(), SPEED_UPS[1]);
  ax[AXIS_LEFTY] = 0.0f;
  for (int i = 0; i < 30; ++i) frame(1.0f / 60.0f, ax);
  ok(speed() > 0.4f * SPEED_UPS[1], "drone drifts on when let go", speed(), 0.4 * SPEED_UPS[1]);
  for (int i = 0; i < 360; ++i) frame(1.0f / 60.0f, ax);
  ok(speed() < 2.0f, "drone stops by itself", speed(), 0);
  const float hd = F.hd;
  ax[AXIS_LEFTX] = 1.0f;
  for (int i = 0; i < 120; ++i) frame(1.0f / 60.0f, ax);
  ok(fabsf(wrap_pi(F.yaw - hd) + DRONE_NOSE) < 0.01f, "nose turned right, flying right", wrap_pi(F.yaw - hd), -DRONE_NOSE);
  ok(F.rroll > 0.1f, "drone leans right", F.rroll, DRONE_ROLL);
  ok(F.vel[0] * -cosf(hd) + F.vel[2] * sinf(hd) > 100.0f, "drone flies right", F.vel[0], -200);
  ax[AXIS_LEFTX] = 0.0f;
  for (int i = 0; i < 180; ++i) frame(1.0f / 60.0f, ax);
  ok(fabsf(wrap_pi(F.yaw - hd)) < 0.005f && fabsf(F.rroll) < 0.005f, "nose back, level again", wrap_pi(F.yaw - hd), 0);
}
static void test_fpv(void) {
  float ax[8] = { 0 };
  open_at(M_FPV, 0);
  ax[AXIS_RIGHTX] = 1.0f;
  for (int i = 0; i < 60; ++i) frame(1.0f / 60.0f, ax);
  ok(F.bank > 0.9f, "FPV banks right", F.bank, FPV_BANK);
  ok(F.hd < -0.8f, "FPV turns right", F.hd, -1.5);
  ax[AXIS_RIGHTX] = 0.0f;
  for (int i = 0; i < 120; ++i) frame(1.0f / 60.0f, ax);
  ok(fabsf(F.bank) < 0.01f && fabsf(F.dive) < 0.02f, "FPV levels itself", F.bank, 0);
  ok(speed() > 0.2f * SPEED_UPS[1], "FPV never stands", speed(), 100);
}
static void test_path(void) {
  static const float P3[4][5] = { { 0, 20, 0, 2.9f, 0 }, { 100, 25, 50, -2.9f, 0.2f }, { 180, 60, 200, -2.0f, -0.1f }, { 300, 30, 220, 3.0f, 0 } };
  open_at(M_PATH, 0);
  frame(0.016f, NULL);
  for (int i = 0; i < 4; ++i) memcpy(F.pos, P3[i], sizeof F.pos), F.yaw = P3[i][3], F.pitch = P3[i][4], action();
  ok(F.npt == 4, "path points", F.npt, 4);
  float t[PATH_PTS], v[7];
  path_times(t);
  for (int i = 0; i < 4; ++i) {
    path_eval(t, 4, t[i], v);
    float d = fabsf(wrap_pi(v[3] - P3[i][3])) + fabsf(v[4] - P3[i][4]);
    for (int k = 0; k < 3; ++k) d += fabsf(v[k] - P3[i][k]);
    ok(d < 0.01f, "path goes through its point", d, 0);
  }
  path_eval(t, 4, 0.5f * (t[0] + t[1]), v); /* 166 to -166 degrees: over 180, not round by 0 */
  ok(fabsf(wrap_pi(v[3])) > 2.8f, "path turns the short way", v[3], 3.14);
  float was[7], most = 0.0f;
  path_eval(t, 4, 0.0f, was);
  for (int i = 1; i <= 1000; ++i) {
    path_eval(t, 4, (float)i * 0.001f, v);
    most = fmaxf(most, sqrtf((v[0] - was[0]) * (v[0] - was[0]) + (v[1] - was[1]) * (v[1] - was[1]) + (v[2] - was[2]) * (v[2] - was[2])));
    memcpy(was, v, sizeof was);
  }
  ok(most < 2.5f, "path without jumps", most, 1);
  path_play();
  int n = 0;
  while (F.path_on && n < 2000) frame(1.0f / 60.0f, NULL), ++n;
  ok(abs(n - (int)(60.0f * PATH_S[F.path_len])) < 5, "path takes its length", n / 60.0, PATH_S[F.path_len]);
  ok(fabsf(F.pos[0] - 300.0f) < 0.1f, "path ends at its last point", F.pos[0], 300);
  /* a replay's: put out of order they are kept in the time's order, and one at the same time is put anew */
  freecam_begin_replay(&car, 60.0f, 0), freecam_test(M_PATH, 0, 0, 0), F.playing = 0;
  frame(0.016f, NULL);
  const float when[4] = { 30.0f, 10.0f, 20.0f, 10.05f };
  for (int i = 0; i < 4; ++i) F.rt = when[i], F.pos[0] = when[i], action();
  ok(F.npt == 3 && F.pt[0].t < F.pt[1].t && F.pt[1].t < F.pt[2].t, "replay's points in order", F.npt, 3);
  F.rt = 20.0f, frame(0.016f, NULL);
  ok(fabsf(car.cam_pos[0] - 20.0f) < 0.01f, "replay's path at its time", car.cam_pos[0], 20);
}
static void test_director(void) {
  int cam[2][60], spot[2][60], seen = 0;
  for (int run = 0; run < 2; ++run) {
    open_at(M_FREE, 0), freecam_begin_replay(&car, 200.0f, 0), freecam_test(M_DIRECTOR, 0, 0, 0), F.playing = 0;
    for (int i = 0; i < 60; ++i) {
      const int j = run ? 59 - i : i; /* (the second time from the end) */
      F.rt = (float)j * 3.3f, frame(0.016f, NULL);
      cam[run][j] = F.shot, spot[run][j] = F.spot * 8 + F.side, seen |= 1 << F.shot;
    }
  }
  int same = 0;
  for (int i = 0; i < 60; ++i) same += cam[0][i] == cam[1][i] && spot[0][i] == spot[1][i];
  ok(same == 60, "DIRECTOR repeats", same, 60);
  int kinds = 0, a, b;
  unsigned v;
  for (int m = 0; m < M_COUNT; ++m) kinds += (seen >> m) & 1;
  ok(kinds >= 6, "DIRECTOR's variety", kinds, 7);
  float last = 0.0f;
  int k0 = director_shot(0.0f, &a, &v);
  for (float t = 0.0f; t < 600.0f; t += 0.05f) {
    const int k = director_shot(t, &b, &v);
    if (k == k0) continue;
    ok(b != a, "never the same camera twice running", b, a), ok(t - last > 3.9f && t - last < 8.1f, "a shot's length", t - last, 6);
    a = b, k0 = k, last = t;
  }
}
/* every camera, with a car that drives, stands, jumps across the map, and no time at all */
static void test_all(void) {
  walls_none();
  for (int m = 0; m < M_COUNT; ++m)
    for (int hand = 0; hand < 3; ++hand) {
      handheld = hand;
      open_at(m, 1);
      float x = 0.0f, was[3] = { 0 }, most = 0.0f;
      for (int i = 0; i < 400; ++i) {
        x += 6.0f; /* 36 m/s */
        car_at(i < 200 ? 0.0f : 50000.0f, x, 0.3f * sinf((float)i * 0.02f), 130.0f);
        frame(i % 50 == 49 ? 0.0f : 1.0f / 60.0f, NULL);
        if (!finite_view()) { ok(0, CAM[m].name, i, 0); break; }
        if (i > 20 && i < 199 && i % 50 != 49 && i % 50 != 0) most = fmaxf(most, fabsf(car.cam_pos[2] - was[2]));
        memcpy(was, car.cam_pos, sizeof was);
      }
      ok(m == M_TRACK || m == M_DIRECTOR || most < 14.0f, "smooth beside the car", most, 6);
      const float d = fabsf(car.cam_pos[0] - 50000.0f);
      if (CAM[m].group == G_CAR) ok(d < 1500.0f, "with the car after its jump", d, 0);
    }
  handheld = 0;
}

/* the flying cameras among walls: a street with a roof, flown wildly at the highest speed */
static void test_walls(void) {
  static const int HZ[3] = { 30, 60, 144 }, MODES[4] = { M_FREE, M_DRONE, M_FPV, M_PATH };
  walls_none();
  face(-300, 0, -900, 300, 0, -900, 300, 0, 900), face(-300, 90, -900, 300, 90, -900, 300, 90, 900);
  face(-300, 0, -900, -300, 90, -900, -300, 90, 900), face(300, 0, -900, 300, 90, -900, 300, 90, 900);
  face(-300, 0, 900, 300, 0, 900, 300, 90, 900), face(-300, 0, -900, 300, 0, -900, 300, 90, -900);
  face(0, 0, 300, 0, 90, 300, 0, 90, 600); /* (a wall in its middle) */
  walls_done();
  for (int m = 0; m < 4; ++m)
    for (int h = 0; h < 3; ++h) {
      float ax[8] = { 0 };
      int out = 0, met = 0;
      open_at(MODES[m], 0);
      frame(0.0f, NULL);
      F.speed = 2, F.pad = PAD_L3, F.path_fly = 1;
      srand(5);
      for (int i = 0; i < 40 * HZ[h]; ++i) {
        if (i % (HZ[h] / 2) == 0) for (int k = 0; k < 4; ++k) ax[k] = (float)rand() / (float)RAND_MAX * 2.4f - 1.2f;
        ax[AXIS_LEFTY] = -1.0f;
        frame(1.0f / (float)HZ[h], ax);
        out += fabsf(F.pos[0]) > 296.2f || fabsf(F.pos[2]) > 896.2f || F.pos[1] < 3.8f || F.pos[1] > 86.2f;
        met += fabsf(F.pos[0]) > 290.0f || fabsf(F.pos[2]) > 890.0f;
      }
      ok(!out, CAM[MODES[m]].name, out, 0), ok(met > 5, "it met the walls", met, 5);
    }
  /* ORBIT comes in from behind a wall and goes back out; it stays over the ground */
  open_at(M_ORBIT, 0);
  car_at(270.0f, 0.0f, 0.0f, 0.0f);
  for (int i = 0; i < 60; ++i) F.az = 1.57f, F.el = 0.1f, F.dist = 60.0f, frame(1.0f / 60.0f, NULL);
  ok(car.cam_pos[0] < 297.0f && car.cam_pos[0] > 280.0f, "ORBIT before the wall", car.cam_pos[0], 296);
  car_at(0.0f, 0.0f, 0.0f, 0.0f), F.az = 1.57f, F.el = -0.6f;
  for (int i = 0; i < 200; ++i) F.az = 1.57f, F.el = -0.6f, frame(1.0f / 60.0f, NULL);
  ok(car.cam_pos[1] > 3.5f && car.cam_pos[0] > 45.0f, "ORBIT over the ground", car.cam_pos[1], 4);
  /* the helicopter under a roof and past it: it stays up, no jump, as it is at first (COLLISION: OFF); so do the others when told to */
  open_at(M_HELI, 1);
  float z = -800.0f, was[3], jump = 0.0f, lowest = 1e9f;
  for (int i = 0; i < 480; ++i) {
    car_at(100.0f, z += 5.0f, 0.0f, 108.0f), frame(1.0f / 60.0f, NULL);
    if (i > 60) jump = fmaxf(jump, hypotf(hypotf(car.cam_pos[0] - was[0], car.cam_pos[1] - was[1]), car.cam_pos[2] - was[2])), lowest = fminf(lowest, car.cam_pos[1]);
    memcpy(was, car.cam_pos, sizeof was);
  }
  ok(jump < 12.0f, "HELICOPTER never jumps", jump, 5), ok(lowest > HELI_UP - 30.0f, "HELICOPTER stays up", lowest, HELI_UP);
  row_change(R_WALLS, 1), ok(!through, "COLLISION for the helicopter", through, 0);
  open_at(M_FREE, 0), row_change(R_WALLS, 1), ok(through == 1 << M_FREE, "COLLISION for one camera only", through, 1);
  for (int i = 0; i < 600; ++i) F.yaw = 1.57f, F.pitch = 0.0f, F.speed = 2, F.keys = 1u << FC_K_FWD, frame(1.0f / 60.0f, NULL);
  ok(F.pos[0] > 400.0f, "FREE goes through the wall", F.pos[0], 400), row_change(R_WALLS, 1);
  /* with COLLISION: after a moment right under it, in the open right up */
  open_at(M_HELI, 1), z = -800.0f;
  for (int i = 0; i < 120; ++i) car_at(100.0f, z += 5.0f, 0.0f, 108.0f), frame(1.0f / 60.0f, NULL);
  ok(car.cam_pos[1] < 88.0f, "HELICOPTER under the roof", car.cam_pos[1], 86);
  walls_none();
  for (int i = 0; i < 480; ++i) car_at(100.0f, z += 5.0f, 0.0f, 108.0f), frame(1.0f / 60.0f, NULL);
  ok(fabsf(car.cam_pos[1] - HELI_UP) < 20.0f, "HELICOPTER back up", car.cam_pos[1], HELI_UP);
  row_change(R_WALLS, 1); /* (off again, as it was) */
}
/* TRACKSIDE: how long a place is kept; what follows a car that the steps move while the screen has its own clock */
static float drv_z, drv_v;
static int straight(float secs, float units, float p[3], float *yaw) { (void)secs, p[0] = 0.0f, p[1] = NAN, p[2] = drv_z + units, *yaw = 0.0f; return 1; }
static void test_track(void) {
  static const float KMH[4] = { 60, 200, 300, 30 };
  freecam_road(straight);
  for (int wall = 0; wall < 2; ++wall)
    for (int s = 0; s < 4; ++s) {
      walls_none();
      if (wall) {
        face(-60, 0, -2e4f, 60, 0, -2e4f, 60, 0, 6e4f), face(-60, 0, -2e4f, -60, 12, -2e4f, -60, 12, 6e4f), face(60, 0, -2e4f, 60, 12, -2e4f, 60, 12, 6e4f);
        walls_done();
      }
      open_at(M_TRACK, 1);
      drv_z = 0.0f, drv_v = KMH[s] / 0.36f;
      float te[3] = { 0 }, since = 0.0f, w0 = 1e9f, w1 = 0.0f;
      int cuts = 0;
      for (int i = 0; i < 60 * 40; ++i) {
        drv_z += drv_v / 60.0f, since += 1.0f / 60.0f;
        car_at(0.0f, drv_z, 0.0f, KMH[s]), frame(1.0f / 60.0f, NULL);
        const float d = sqrtf(car.cam_pos[0] * car.cam_pos[0] + car.cam_pos[1] * car.cam_pos[1] + (car.cam_pos[2] - drv_z) * (car.cam_pos[2] - drv_z)), wide = 2.0f * d * tanf(0.5f * car.cam_fov);
        if (d > 150.0f && d < 3000.0f) w0 = fminf(w0, wide), w1 = fmaxf(w1, wide);
        if (memcmp(te, F.te, sizeof te)) {
          if (cuts++ > 0) ok(since > 5.9f && since < 8.1f, "a trackside shot's length", since, 7);
          memcpy(te, F.te, sizeof te), since = 0.0f;
          ok(!wall || (te[1] > 5.0f && (fabsf(te[0]) < 56.0f || te[1] > 20.0f)), "a place by the road", te[0], 53);
        }
      }
      ok(cuts >= 5, "it moves on", cuts, 6), ok(w0 > 0.8f * TRACK_WIDE && w1 < 1.3f * TRACK_WIDE, "the car keeps its size", w1, TRACK_WIDE);
    }
  walls_none(), freecam_road(NULL);
}
static void test_shake(void) {
  static const int MODES[4] = { M_HELI, M_TRIPOD, M_CHASE, M_TRACK };
  for (int m = 0; m < 4; ++m)
    for (int hz = 60; hz <= 144; hz += 84) {
      double worst[2] = { 0 };
    for (int own = 0; own < 2; ++own) { /* (0: by the wall's clock, as it was before) */
      open_at(MODES[m], 1);
      srand(9);
      double wall = 0.0;
      float sx1 = 0.0f, sx0 = 0.0f;
      int tick = 0;
      for (int i = 0; i < 12 * hz; ++i) {
        const float dt = (1.0f + 0.35f * ((float)rand() / (float)RAND_MAX - 0.5f)) / (float)hz; /* (a screen that is not quite even, and steps that come 0, 1 or 2 at a time) */
        wall += dt;
        while ((tick + 1) / 60.0 < wall) ++tick;
        const double t = tick / 60.0;
        car_at(200.0f * sinf(0.2f * (float)t), 700.0f * (float)t, 0.057f * cosf(0.2f * (float)t), 252.0f);
        freecam_step(dt, &car, NULL), freecam_apply(&car, own ? t : wall);
        const float *V = car.cam_view, *p = car.body + 12, vx = V[0] * p[0] + V[4] * p[1] + V[8] * p[2] + V[12], vz = V[2] * p[0] + V[6] * p[1] + V[10] * p[2] + V[14];
        const float x = vx / -vz / tanf(0.5f * car.cam_fov);
        if (i > 4 * hz && -vz > 300.0f - 280.0f * (MODES[m] == M_CHASE) && (MODES[m] != M_TRACK || F.tt > 0.1f) && fabsf(x - sx1) < 0.2f) worst[own] = fmax(worst[own], fabs((double)(x - 2.0f * sx1 + sx0))); /* (the change of its speed over the screen, half widths) */
        sx0 = sx1, sx1 = x;
      }
    }
      printf("  %s at %d Hz: the car shakes by %.5f of the half screen, %.5f by the wall's clock\n", CAM[MODES[m]].name, hz, worst[1], worst[0]);
      ok(worst[1] < (MODES[m] == M_TRACK ? 0.02 : 0.004), "no shaking", worst[1], 0); /* (TRACKSIDE: it swings round fast as the car goes by) */
    }
}
/* CHASE CAR: driven, by the car's way, by its nose; its places in turn, the car stopping, the scene held: it never jumps, never goes through the car, and gets there */
static void test_chase(void) {
  for (int kind = 0; kind < 2; ++kind) /* 0: a road, 1: none (a DLC map) */
    for (int hz = 60; hz <= 144; hz += 84) {
      float v = 600.0f, z = 0.0f, was[3] = { 0 }, step0[3] = { 0 }, most = 0.0f, near = 1e9f, moved = 0.0f;
      int tick = 0;
      road_on = !kind, freecam_road(NULL);
      open_at(M_CHASE, 1);
      for (int i = 0; i < 40 * hz; ++i) {
        const float t = (float)i / (float)hz;
        const int held = t >= 26.0f && t < 30.0f;
        F.moving = !held;
        while (!held && (float)(tick + 1) / 60.0f < t) {
          v = t > 32.0f ? fmaxf(v - 2.5f, 0.0f) : v, z += v / 60.0f, tick++;
          car_at(0.0f, z, 0.0f, 0.36f * v), car.speed = 0.1f * v;
          road_car[0] = 0.0f, road_car[1] = z;
          if (freecam_paced()) freecam_tick(&car, NULL, 0);
        }
        if (i % (5 * hz) == 0 && t > 4.0f && t < 29.0f) action();
        if (i == 28 * hz) action();
        car.lamp_tick = (unsigned)tick;
        freecam_step(1.0f / (float)hz, &car, NULL), freecam_apply(&car, (double)tick / 60.0);
        const float r[3] = { F.pos[0] - car.body[12], F.pos[1] - car.body[13], F.pos[2] - car.body[14] };
        if (i > hz) {
          float d = 0.0f, a = 0.0f;
          for (int k = 0; k < 3; ++k) d += (r[k] - was[k]) * (r[k] - was[k]), a += (r[k] - was[k] - step0[k]) * (r[k] - was[k] - step0[k]);
          moved = fmaxf(moved, sqrtf(d) * (float)hz), most = fmaxf(most, sqrtf(a) * (float)hz);
          if (fabsf(r[0]) < 11.0f && fabsf(r[2]) < 25.0f) near = fminf(near, r[1]);
        }
        for (int k = 0; k < 3; ++k) step0[k] = r[k] - was[k], was[k] = r[k];
        if ((i + 1) % (5 * hz) == 0 && t > 4.0f && t < 25.0f) {
          const float x = sinf(F.cang) * F.cdist, zz = cosf(F.cang) * F.cdist;
          ok(hypotf(r[0] - x, r[2] - zz) < 16.0f, "CHASE CAR at its place", (double)hypotf(r[0] - x, r[2] - zz), kind * 1000 + hz);
          ok(F.psrc == (kind ? (zz < 0.0f ? P_WAY : P_NOSE) : P_ACE), "who places it", F.psrc, kind);
        }
      }
      printf("  CHASE CAR %s, %d Hz: at most %.0f units/s by the car, its speed changes by %.0f in a picture, %.1f over the car, %d starts\n", kind ? "without a road" : "driven", hz, moved, most, near, F.pace.starts);
      ok(moved < 180.0f, "CHASE CAR does not jump", moved, 180), ok(near > 17.0f, "over the roof", near, 17), ok(F.psrc == P_NOSE, "standing: by its nose", F.psrc, P_NOSE);
    }
  road_on = 0;
}
/* SHOWCASE: the wide shot first, all eight in each round, none twice running, black where one ends; the car in the picture; the same moment the same shot; no wall in the way */
static float no_way(const float a[3], const float b[3], float r) { (void)a, (void)b, (void)r; return 0.5f; }
static void test_showcase(void) {
  int was = -1, seen_round = 0, n = 0, k = -1;
  for (float t = 0.0f; t < 40.0f * SC_ROUND; t += 0.05f) {
    const sc_when w = sc_at_time(t);
    if (w.k == k) continue;
    ok(w.k == k + 1 && w.shot != was, "SHOWCASE: another shot", w.shot, was), ok(w.len >= 7.0f && w.len <= 10.0f, "7 to 10 s", w.len, 8);
    ok(sc_black(t - w.t) > 0.99f && sc_black(t - w.t + 0.5f * w.len) == 0.0f, "black between two", sc_black(t - w.t), 1);
    if (w.k % SC_COUNT == 0) seen_round = 0;
    seen_round |= 1 << w.shot, k = w.k, was = w.shot, n++;
    if (w.k % SC_COUNT == SC_COUNT - 1) ok(seen_round == 255, "all of them in a round", seen_round, 255);
  }
  ok(sc_at_time(0.0f).shot == SC_WIDE && n >= 40 * SC_COUNT, "the wide one first", sc_at_time(0.0f).shot, n);
  ok(sc_black(-SC_LEAD) == 0.0f && sc_black(-0.001f) > 0.99f && sc_name(3.0f) == 1.0f && sc_name(9.0f) == 0.0f && sc_name(SC_ROUND + 3.0f) == 1.0f, "the lead and the name", sc_name(3.0f), 1);
  const sc_car cars[2] = { { 7.5f, 13.0f, -13.0f, 12.0f }, { 8.0f, 14.5f, -14.5f, 19.0f } };
  const sc_frame fr = { { 10.0f, 5.0f, 20.0f }, 0.7f, 0.0f, 0.05f };
  for (int c = 0; c < 2; ++c)
    for (int shot = 0; shot < SC_COUNT; ++shot)
      for (int i = 0; i <= 20; ++i) {
        sc_shot o;
        float eye[3], at[3], d = 0.0f;
        sc_place(shot, i & 1, (float)i / 20.0f, &cars[c], &o), sc_world(&fr, o.eye, eye), sc_world(&fr, o.at, at);
        for (int j = 0; j < 3; ++j) d += (eye[j] - at[j]) * (eye[j] - at[j]);
        const float fov = sc_lens(&o, eye, at);
        ok(o.eye[1] > 3.5f && (fabsf(o.eye[0]) > cars[c].w + 14.0f || fabsf(o.eye[2]) > -cars[c].zr + 12.0f || o.eye[1] > cars[c].top + 5.0f), "not in the car", o.eye[0], shot);
        ok(fov > 0.1f && fov < 1.3f && isfinite(d), "a lens", fov, shot);
      }
  sc_when w = { 0, SC_WIDE, 0, 0, 9 };
  sc_pick(&w, &fr, &cars[0], NULL), ok(w.shot == SC_WIDE, "nothing known: as it comes", w.shot, SC_WIDE);
  sc_pick(&w, &fr, &cars[0], no_way), ok(w.shot == SC_WIDE, "nothing free: as it comes", w.shot, SC_WIDE);
  /* a wall 6 m to the car's left: no shot through it */
  walls_none(), face(60, -50, -900, 60, 200, -900, 60, 200, 900), walls_done();
  open_at(M_SHOWCASE, 0);
  F.hidden = 1;
  car_at(0.0f, 0.0f, 0.0f, 0.0f);
  float same[3] = { 0 };
  for (int i = 0; i < 2 * 67 * 30; ++i) {
    float b = 2.0f, bars = 2.0f, name = 0.0f;
    frame(1.0f / 30.0f, NULL);
    if (i < 3) continue;
    ok(F.pos[0] < 60.0f && finite_view(), "not behind the wall", F.pos[0], 60);
    ok(freecam_showcase(&b, &bars, &name) && b >= 0.0f && b <= 1.0f && bars <= 1.0f, "its bars", b, bars);
    if (i == 90) ok(name == 1.0f, "the name", name, 1), F.hidden = 0, freecam_showcase(&b, &bars, &name), ok(name == 0.0f, "not over the buttons", name, 0), F.hidden = 1;
  }
  walls_none();
  /* a replay: a moment seen twice */
  freecam_begin_replay(&car, 200.0f, 0), freecam_test(M_SHOWCASE, 0, 0, 0);
  for (int i = 0; i < 3; ++i) {
    freecam_replay_seek(i == 1 ? 120.0f : 47.0f);
    frame(0.02f, NULL), frame(0.02f, NULL);
    if (!i) memcpy(same, F.pos, sizeof same);
  }
  ok(fabsf(same[0] - F.pos[0]) + fabsf(same[1] - F.pos[1]) + fabsf(same[2] - F.pos[2]) < 0.01f, "the same moment, the same shot", F.pos[0], same[0]);
  int v[6] = { 1, 2, 3, 0, 1 << M_FREE, BIG_FOCUS_LAST }, got[6];
  freecam_prefs(v, 1), freecam_prefs(got, 0), ok(!memcmp(v, got, sizeof v), "the options kept", got[3], 0), freecam_prefs((int[6]){ 0, 0, 0, 1, 1 << M_HELI, 0 }, 1);
}
static void test_invert(void) {
  for (int v = 0; v < 4; ++v) {
    float ax[8] = { 0 };
    freecam_prefs((int[6]){ 0, 0, v, 1, 1 << M_HELI, 0 }, 1);
    for (int m = M_DRONE; m <= M_FPV; ++m) {
      open_at(m, 0), frame(0.0f, NULL), F.hd = 0.0f;
      ax[AXIS_RIGHTX] = 1.0f, ax[AXIS_RIGHTY] = -1.0f;
      for (int i = 0; i < 30; ++i) frame(1.0f / 60.0f, ax);
      ok((F.hd < 0.0f) == !(v & 2), "INVERT left / right", F.hd, v), ok((m == M_FPV ? F.dive > 0.0f : F.gp > -0.2f) == !(v & 1), "INVERT up / down", F.gp, v);
      F.keys = 1u << FC_K_LOOK_R, F.hd = 0.0f, F.yr = F.bank = F.bank1 = 0.0f;
      for (int i = 0; i < 30; ++i) frame(1.0f / 60.0f, NULL);
      ok(F.hd < 0.0f, "not the keys", F.hd, -1);
    }
    open_at(M_FREE, 0), frame(0.0f, NULL), F.yaw = 0.0f, frame(0.1f, ax);
    ok(F.yaw < 0.0f, "not FREE", F.yaw, -0.2);
  }
  freecam_prefs((int[6]){ 0, 0, 0, 1, 1 << M_HELI, 0 }, 1);
}

/* ---- the screen ---- */
typedef struct { char s[60]; int group; float x, y, w, h; } part; /* group: parts of one kind may touch */
static float apart(const part *a, const part *b) { /* the gap between two parts, less than 0: they overlap */
  const float dx = fmaxf(a->x - b->x - b->w, b->x - a->x - a->w), dy = fmaxf(a->y - b->y - b->h, b->y - a->y - a->h);
  return fmaxf(dx, dy);
}
static void test_layout(void) {
  static const float EDGES[4] = { 0.0f, 56.0f, 170.0f, 230.0f }; /* 4:3, 3:2, 16:9, a long phone */
  static const char *const NOTE[3] = { "", "MOUNT: FRONT WHEEL", "AUTO: PILOT (SCENE MOVING)" };
  for (int e = 0; e < 4; ++e)
    for (int m = 0; m < M_COUNT; ++m)
      for (int v = 0; v < 3 * 4 * 6 * 3; ++v) {
        const int src = v % 3, kind = v / 3 % 4, open = v / 12 % 6, note = v / 72;
        edge = EDGES[e];
        open_at(m, 1);
        if (kind == 1) freecam_begin_replay(&car, 60.0f, src), freecam_test(m, 0, 0, 0);
        if (kind > 1) freecam_cars(4, kind == 3), freecam_test(m, 1, 0, 0), freecam_info("4P CPU   PLACE 4 OF 4   288 KM/H   12.4 KM TO GO");
        F.src = src, F.mode = m, F.row = open < 5 ? open : 0, F.set = open == 5, F.rec = note == 1, F.help_t = 5.0f, F.toast_t = 0.0f;
        if (note) freecam_note(NOTE[note]);
        item it[I_COUNT + 8];
        part p[I_COUNT + 20];
        int np = 0;
        const int n = layout(it);
        ok(n <= I_COUNT, "layout's room", n, I_COUNT);
        for (int i = 0; i < n; ++i) {
          const item *q = &it[i];
          const int group = q->kind == K_GROUP || q->kind == K_CAM || q->kind == K_ZOOM || q->kind == K_ROW ? q->kind : -1;
          p[np] = (part){ .group = group, .x = q->x, .y = q->kind == K_COL ? q->y - COL_CAP : q->y, .w = q->w, .h = q->kind == K_COL ? q->h + COL_CAP : q->h };
          snprintf(p[np++].s, sizeof p->s, "%s/%s", q->cap ? q->cap : "", q->label);
          /* its words fit without being made smaller, with room at both ends */
          if (q->kind == K_BTN || q->kind == K_COL || q->kind == K_ZOOM) {
            const float room = q->w - (q->key ? key_w(q->key) + (q->label[0] ? 8.0f : 0.0f) : 0.0f) - hud_ui_text_width(q->label, U.px);
            ok(room >= 12.0f, q->label, room, 12);
          }
          if (q->kind == K_COL) ok(hud_ui_text_width(q->cap, 1.8f) <= q->w, q->cap, hud_ui_text_width(q->cap, 1.8f), q->w);
          if (q->id == I_REC && F.rec) snprintf(p[np].s, sizeof p->s, "REC clock"), p[np].group = -1, rec_clock(q, &p[np].x, &p[np].y, &p[np].w, &p[np].h), ++np;
        }
        for (int k = 0; k < 3; ++k) { /* the boxes round them */
          static const int KIND[3] = { K_GROUP, K_CAM, K_ZOOM };
          if (box_of(it, n, KIND[k], &p[np].x, &p[np].y, &p[np].w, &p[np].h)) snprintf(p[np].s, sizeof p->s, "box %d", KIND[k]), p[np++].group = KIND[k];
        }
        part col = { .s = "left column", .group = -2 };
        const int has_col = box_of(it, n, K_COL, &col.x, &col.y, &col.w, &col.h);
        if (kind == 1) { float bx, bw; p[np] = (part){ .s = "timeline", .group = -1 }, bar_rect(&p[np].x, &p[np].y, &p[np].w, &p[np].h, &bx, &bw), ++np; }
        if (src == 2 && CAM[m].ctl == C_ARROWS) p[np++] = (part){ .s = "arrows", .group = -1, .x = U.l, .y = 536.0f - CROSS_R, .w = 2.0f * CROSS_R, .h = 2.0f * CROSS_R };
        if (src == 2 && CAM[m].ctl == C_STICKS && !F.set)
          for (int r = 0; r < 2; ++r) p[np++] = (part){ .s = "stick", .group = -1, .x = stick_home(r) - STICK_R, .y = STICK_Y - STICK_R, .w = 2.0f * STICK_R, .h = 2.0f * STICK_R };
        line l[2];
        const int nl = lines(l);
        ok(nl >= (F.toast_t > 0.0f), "the message has its line", nl, 1);
        for (int i = 0; i < nl; ++i) {
          ok(l[i].px >= 1.6f, l[i].s[0], l[i].px, 1.6);
          p[np] = (part){ .group = -1, .x = l[i].x, .y = l[i].y, .w = l[i].w, .h = l[i].h }, snprintf(p[np++].s, sizeof p->s, "line %.40s", l[i].s[0]);
        }
        for (int i = 0; i < np; ++i) {
          char s2[260];
          snprintf(s2, sizeof s2, "%s src %d kind %d open %d edge %.0f: %.60s", CAM[m].name, src, kind, open, (double)edge, p[i].s);
          const float in = fminf(fminf(p[i].x + edge, 1024.0f + edge - p[i].x - p[i].w), fminf(p[i].y, 768.0f - p[i].y - p[i].h));
          ok(in >= EDGE - 0.01f, s2, in, EDGE);
          for (int j = i + 1; j < np; ++j) {
            const float gap = apart(&p[i], &p[j]), least = p[i].group >= 0 && p[i].group == p[j].group ? -1e9f : 7.9f;
            if (gap < least) snprintf(s2 + strlen(s2), sizeof s2 - strlen(s2), " AND %s", p[j].s), ok(0, s2, gap, 8);
          }
          int inside = 0;
          for (int k = 0; k < n; ++k) inside |= it[k].kind == K_COL && i < n + 1 && p[i].x == it[k].x && p[i].w == it[k].w;
          if (has_col && !inside && apart(&p[i], &col) < 7.9f) snprintf(s2 + strlen(s2), sizeof s2 - strlen(s2), " AND the left column's box"), ok(0, s2, apart(&p[i], &col), 8);
        }
        if (has_col) ok(col.x >= U.l - 0.01f, "the left column's box at the edge", col.x, U.l);
        freecam_draw();
      }
  edge = 170.0f;
}
static const item *find(item *it, int id) {
  const int n = layout(it);
  for (int i = 0; i < n; ++i)
    if (it[i].id == id) return &it[i];
  return NULL;
}
static int tap(int id) { /* a finger in the middle of a button (in a list's row: its value's right half) */
  item it[I_COUNT];
  static int finger;
  from(2);
  const item *q = find(it, id);
  if (!q) return 0;
  const float x = q->kind == K_ROW ? q->x + q->w - 40.0f : q->x + 0.5f * q->w, y = q->y + 0.5f * q->h;
  freecam_touch(&finger, TOUCH_BEGAN, x, y);
  freecam_touch(&finger, TOUCH_ENDED, x, y);
  frame(0.016f, NULL);
  return 1;
}
static void test_input(void) {
  int f1, f2;
  open_at(M_FREE, 0);
  for (int i = 0; i < M_COUNT; ++i) { /* every camera by touch */
    ok(tap(I_GROUP + CAM[ORDER[i]].group), "the group's button", i, 0), ok(tap(I_CAM + ORDER[i]), "the camera's button", i, 0);
    ok(F.mode == ORDER[i] && !F.row, "camera by touch", F.mode, ORDER[i]);
  }
  F.mode_req = 1 + M_FREE, frame(0.016f, NULL);
  tap(I_SCENE), ok(F.moving, "SCENE", F.moving, 1), tap(I_SCENE);
  tap(I_SPEED), ok(F.speed == 2, "MOVE SPEED", F.speed, 2);
  tap(I_AUTO), ok(F.auto_mode == 1, "AUTO DRIVE", F.auto_mode, 1);
  tap(I_PHOTO), ok(freecam_take_capture() == 1, "shutter", 0, 1);
  tap(I_REC), ok(freecam_take_capture() == 2, "record", 0, 2);
  tap(I_EXIT), ok(freecam_take_exit(), "EXIT", 0, 1);
  tap(I_SET), ok(F.set, "SETTINGS", F.set, 1);
  tap(I_ROW + R_STICKS), ok(sticks_real == 1, "DRONE STICKS", sticks_real, 1), tap(I_ROW + R_STICKS);
  tap(I_ROW + R_HAND), ok(handheld == 1, "HANDHELD", handheld, 1), handheld = 0;
  tap(I_SET), ok(!F.set, "SETTINGS closed", F.set, 0);
  /* the arrows: right goes right (-x at yaw 0), a drag to the right looks right */
  F.pos[0] = 0.0f, F.yaw = 0.0f, F.pitch = 0.0f;
  float cx, cy;
  layout((item[I_COUNT]){ 0 }), cross_at(&cx, &cy);
  freecam_touch(&f1, TOUCH_BEGAN, cx + 60.0f, cy), frame(0.1f, NULL), freecam_touch(&f1, TOUCH_ENDED, cx + 60.0f, cy);
  ok(F.pos[0] < -10.0f, "right arrow", F.pos[0], -25);
  freecam_touch(&f2, TOUCH_BEGAN, 700.0f, 400.0f), freecam_touch(&f2, TOUCH_MOVED, 800.0f, 400.0f), frame(0.016f, NULL), freecam_touch(&f2, TOUCH_ENDED, 800.0f, 400.0f);
  ok(F.yaw < -0.2f, "drag looks right", F.yaw, -0.4);
  item it[I_COUNT];
  const item *q = find(it, I_ZIN);
  const float fov = F.fov, x = q->x + 0.5f * q->w, y = q->y + 0.5f * q->h;
  freecam_touch(&f1, TOUCH_BEGAN, x, y), frame(0.1f, NULL), freecam_touch(&f1, TOUCH_ENDED, x, y), frame(0.1f, NULL);
  ok(F.fov < fov, "+ zooms in", F.fov, fov);
  const float in = F.fov;
  freecam_button(BP_RB, 1), frame(0.1f, NULL), freecam_button(BP_RB, 0), ok(F.fov < in, "RB zooms in", F.fov, in);
  /* hidden: two quick taps bring SHOW UI, a tap on it the rest */
  tap(I_HIDE), ok(F.hidden, "HIDE UI", F.hidden, 1);
  for (int i = 0; i < 2; ++i) freecam_touch(&f1, TOUCH_BEGAN, 600, 400), freecam_touch(&f1, TOUCH_ENDED, 600, 400), frame(0.05f, NULL);
  ok(F.btn_t > 0.0f, "SHOW UI comes up", F.btn_t, 3);
  float bx, by, bw, bh;
  show_btn(&bx, &by, &bw, &bh), freecam_touch(&f1, TOUCH_BEGAN, bx + 20, by + 20), freecam_touch(&f1, TOUCH_ENDED, bx + 20, by + 20);
  ok(!F.hidden, "SHOW UI", F.hidden, 0);
  /* the pad: X, D-pad, A choose; both chords */
  freecam_button(BP_X, 1), freecam_button(BP_DRIGHT, 1), freecam_button(BP_DRIGHT, 0), freecam_button(BP_A, 1), frame(0.016f, NULL);
  ok(F.mode == M_DRONE, "X, right, A", F.mode, M_DRONE);
  freecam_button(BP_X, 1), freecam_button(BP_DDOWN, 1), freecam_button(BP_A, 1), frame(0.016f, NULL);
  ok(F.mode == M_ORBIT, "X, down, A", F.mode, M_ORBIT);
  freecam_button(BP_LB, 1), freecam_button(BP_RB, 1), ok(F.set, "LB + RB", F.set, 1);
  freecam_button(BP_LB, 0), freecam_button(BP_RB, 0), freecam_button(BP_B, 1), ok(!F.set && !F.exit_req, "B closes SETTINGS", F.set, 0);
  F.mode_req = 1 + M_MOUNT, frame(0.016f, NULL);
  F.spot = 0;
  freecam_button(BP_LT, 1), freecam_button(BP_RT, 1), freecam_button(BP_LT, 0), freecam_button(BP_RT, 0), ok(F.spot == 1, "ZL + ZR", F.spot, 1);
  /* the keyboard: F through all of them, Shift + F by group, O and the arrows */
  F.mode_req = 1 + M_FREE, frame(0.016f, NULL);
  for (int i = 1; i <= M_COUNT; ++i) freecam_key(FC_K_MODE, 1), frame(0.016f, NULL), ok(F.mode == ORDER[i % M_COUNT], "F", F.mode, ORDER[i % M_COUNT]);
  freecam_key(FC_K_GROUP, 1), frame(0.016f, NULL), ok(F.mode == M_ORBIT, "Shift + F", F.mode, M_ORBIT);
  freecam_key(FC_K_SETTINGS, 1);
  const int was = cpu_diff;
  freecam_key(FC_K_LOOK_D, 1), freecam_key(FC_K_LOOK_L, 1), ok(cpu_diff == was - 1, "arrows in SETTINGS", cpu_diff, was - 1);
  frame(0.1f, NULL), ok(F.keys == 0, "and the camera stays", F.keys, 0);
  const int view = car.view;
  freecam_end(&car), ok(!freecam_active() && car.view == 0, "the car's view given back", view, 0);
}

int main(void) {
  test_rates(), test_drone(), test_fpv(), test_path(), test_director(), test_all(), test_walls(), test_track(), test_shake(), test_chase(), test_showcase(), test_invert(), test_layout(), test_input();
  printf("%d checks, %d failed\n", checks, fails);
  return fails != 0;
}
