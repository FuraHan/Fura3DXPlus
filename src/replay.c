/* Replay (v1.3.2), Full edition only: see replay.h and docs/features/REPLAY_SYSTEM.md.
 * A frame is every matrix the scene draws as a position and a rotation quaternion (20 bytes instead of 64), plus the few other things a picture reads: about 0.9 KB,
 * so the ten minutes kept are about 16 MB. The poses are blended between frames with app.c's smooth-motion code (pose.c). */
#ifndef FURA_LITE
#include "replay.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pose.h"

typedef struct { float p[3]; int16_t q[4]; } rq; /* a position and a rotation (the quaternion's xyzw, 32767 a unit) */
enum { Q_BODY, Q_TYRE = 1, Q_CAM = 5, Q_RIVAL = 6, Q_TRAFFIC = Q_RIVAL + CAR_RIVALS * 5, Q_ONCOMER = Q_TRAFFIC + CAR_TRAFFIC, Q_N = Q_ONCOMER + CAR_ONCOMER };
typedef struct {
  rq m[Q_N];
  float pos[3], cam_pos[3], cam_fov, cam_near, lamp[CAR_ONCOMER];
  int16_t rot[4 + CAR_RIVALS * 4]; /* the tyres' turn about the axle, radians * 10430 */
  int16_t oc_id[CAR_ONCOMER];
  uint8_t n_traffic, n_oncomer, view, shown, brake, spot; /* shown, brake, spot: bit 0 the player, 1.. the rivals */
  uint8_t model[CAR_TRAFFIC], oc_model[CAR_ONCOMER];
} rep_frame;

static struct {
  rep_frame *buf;
  int cap, n, start; /* frames: room, kept, the oldest's slot */
  unsigned steps;
  float last_countdown, last_total;
} R;

#define MAXF (REPLAY_MAX_S * REPLAY_HZ)
static rep_frame *frame(int i) { return &R.buf[(R.start + i) % R.cap]; }

static int16_t qs(float v) { v = v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v; return (int16_t)lrintf(v * 32767.0f); }

/* the rotation in a GL column-major 4 x 4 (columns 0..2: m[0..2], m[4..6], m[8..10]) as a quaternion */
static void rot_pack(const float *m, int16_t q[4]) {
  const float r00 = m[0], r10 = m[1], r20 = m[2], r01 = m[4], r11 = m[5], r21 = m[6], r02 = m[8], r12 = m[9], r22 = m[10];
  float w, x, y, z, s;
  const float t = r00 + r11 + r22;
  if (t > 0.0f) s = sqrtf(t + 1.0f) * 2.0f, w = 0.25f * s, x = (r21 - r12) / s, y = (r02 - r20) / s, z = (r10 - r01) / s;
  else if (r00 > r11 && r00 > r22) s = sqrtf(1.0f + r00 - r11 - r22) * 2.0f, w = (r21 - r12) / s, x = 0.25f * s, y = (r01 + r10) / s, z = (r02 + r20) / s;
  else if (r11 > r22) s = sqrtf(1.0f + r11 - r00 - r22) * 2.0f, w = (r02 - r20) / s, x = (r01 + r10) / s, y = 0.25f * s, z = (r12 + r21) / s;
  else s = sqrtf(1.0f + r22 - r00 - r11) * 2.0f, w = (r10 - r01) / s, x = (r02 + r20) / s, y = (r12 + r21) / s, z = 0.25f * s;
  const float n = sqrtf(w * w + x * x + y * y + z * z);
  if (n < 1e-6f) w = 1.0f, x = y = z = 0.0f, s = 1.0f;
  else s = 1.0f / n;
  q[0] = qs(x * s), q[1] = qs(y * s), q[2] = qs(z * s), q[3] = qs(w * s);
}
static void rot_unpack(const int16_t q[4], float *m) {
  float x = q[0], y = q[1], z = q[2], w = q[3];
  const float n = sqrtf(x * x + y * y + z * z + w * w);
  if (n < 1.0f) x = y = z = 0.0f, w = 1.0f;
  else x /= n, y /= n, z /= n, w /= n;
  m[0] = 1.0f - 2.0f * (y * y + z * z), m[1] = 2.0f * (x * y + w * z), m[2] = 2.0f * (x * z - w * y);
  m[4] = 2.0f * (x * y - w * z), m[5] = 1.0f - 2.0f * (x * x + z * z), m[6] = 2.0f * (y * z + w * x);
  m[8] = 2.0f * (x * z + w * y), m[9] = 2.0f * (y * z - w * x), m[10] = 1.0f - 2.0f * (x * x + y * y);
  m[3] = m[7] = m[11] = 0.0f, m[15] = 1.0f;
}
static void mat_pack(const float *m, rq *o) { o->p[0] = m[12], o->p[1] = m[13], o->p[2] = m[14], rot_pack(m, o->q); }
static void mat_unpack(const rq *o, float *m) { rot_unpack(o->q, m), m[12] = o->p[0], m[13] = o->p[1], m[14] = o->p[2]; }
/* a view matrix by its eye (hence the position): the translation is -R e */
static void view_pack(const float *v, rq *o) { view_eye(v, o->p), rot_pack(v, o->q); }
static void view_unpack(const rq *o, float *v) {
  rot_unpack(o->q, v);
  for (int i = 0; i < 3; ++i) v[12 + i] = -(v[i] * o->p[0] + v[4 + i] * o->p[1] + v[8 + i] * o->p[2]);
}
static int16_t ang_pack(float a) {
  a = fmodf(a, 6.28318531f);
  if (a > 3.14159265f) a -= 6.28318531f;
  if (a < -3.14159265f) a += 6.28318531f;
  return (int16_t)lrintf(a * 10430.0f);
}

void replay_reset(void) { R.n = R.start = 0, R.steps = 0; }
float replay_length(void) { return R.n > 1 ? (float)(R.n - 1) / (float)REPLAY_HZ : 0.0f; }

void replay_record(const car_state *c) {
  /* a race starting over: the countdown is back up, or the clock is back */
  if (c->race.countdown > R.last_countdown + 0.5f || c->race.total < R.last_total - 0.5f) replay_reset();
  R.last_countdown = c->race.countdown, R.last_total = c->race.total;
  if (++R.steps & 1) return;
  if (R.n == R.cap && R.cap < MAXF) { /* (growing: the oldest is slot 0 till it is full) */
    int cap = R.cap ? R.cap * 2 : 1024;
    if (cap > MAXF) cap = MAXF;
    rep_frame *b = realloc(R.buf, (size_t)cap * sizeof *b);
    if (!b) return;
    R.buf = b, R.cap = cap;
  }
  if (!R.cap) return;
  rep_frame *f;
  if (R.n < R.cap) f = frame(R.n++);
  else f = &R.buf[R.start], R.start = (R.start + 1) % R.cap; /* (full: the oldest goes) */
  memset(f, 0, sizeof *f);
  mat_pack(c->body, &f->m[Q_BODY]);
  for (int w = 0; w < 4; ++w) mat_pack(c->tyre[w], &f->m[Q_TYRE + w]), f->rot[w] = ang_pack(c->tyre_rot[w]);
  view_pack(c->cam_view, &f->m[Q_CAM]);
  memcpy(f->pos, c->pos, sizeof f->pos), memcpy(f->cam_pos, c->cam_pos, sizeof f->cam_pos);
  f->cam_fov = c->cam_fov, f->cam_near = c->cam_near, f->view = (uint8_t)c->view;
  f->shown = 1, f->brake = c->brake != 0, f->spot = c->spot != 0;
  for (int k = 0; k < CAR_RIVALS; ++k) {
    mat_pack(c->rival_body[k], &f->m[Q_RIVAL + k * 5]);
    for (int w = 0; w < 4; ++w) mat_pack(c->rival_tyre[k][w], &f->m[Q_RIVAL + k * 5 + 1 + w]), f->rot[4 + k * 4 + w] = ang_pack(c->rival_tyre_rot[k][w]);
    f->shown |= (uint8_t)((c->rival_shown[k] != 0) << (1 + k)), f->brake |= (uint8_t)((c->rival_brake[k] != 0) << (1 + k)), f->spot |= (uint8_t)((c->rival_spot[k] != 0) << (1 + k));
  }
  f->n_traffic = (uint8_t)(c->n_traffic < CAR_TRAFFIC ? c->n_traffic : CAR_TRAFFIC);
  for (int i = 0; i < f->n_traffic; ++i) mat_pack(c->traffic[i].body, &f->m[Q_TRAFFIC + i]), f->model[i] = (uint8_t)c->traffic[i].model;
  f->n_oncomer = (uint8_t)(c->n_oncomer < CAR_ONCOMER ? c->n_oncomer : CAR_ONCOMER);
  for (int i = 0; i < f->n_oncomer; ++i)
    mat_pack(c->oncomer[i].body, &f->m[Q_ONCOMER + i]), f->oc_model[i] = (uint8_t)c->oncomer[i].model, f->oc_id[i] = (int16_t)c->oncomer[i].id, f->lamp[i] = c->oncomer[i].lamp;
}

/* a frame as a pose (what pose_blend takes) */
static void to_pose(const rep_frame *f, car_pose *p) {
  memset(p, 0, sizeof *p);
  mat_unpack(&f->m[Q_BODY], p->body);
  view_unpack(&f->m[Q_CAM], p->cam_view);
  memcpy(p->mirror_view, p->cam_view, sizeof p->mirror_view);
  memcpy(p->pos, f->pos, sizeof p->pos), memcpy(p->cam_pos, f->cam_pos, sizeof p->cam_pos);
  p->view = f->view;
  for (int w = 0; w < 4; ++w) mat_unpack(&f->m[Q_TYRE + w], p->tyre[w]);
  p->n_traffic = f->n_traffic;
  for (int i = 0; i < p->n_traffic; ++i) p->traffic[i].model = f->model[i], mat_unpack(&f->m[Q_TRAFFIC + i], p->traffic[i].body);
  p->n_oncomer = f->n_oncomer;
  for (int i = 0; i < p->n_oncomer; ++i) p->oncomer[i].model = f->oc_model[i], p->oncomer[i].id = f->oc_id[i], p->oncomer[i].lamp = f->lamp[i], mat_unpack(&f->m[Q_ONCOMER + i], p->oncomer[i].body);
  for (int k = 0; k < CAR_RIVALS; ++k) {
    p->rival_shown[k] = (f->shown >> (1 + k)) & 1;
    mat_unpack(&f->m[Q_RIVAL + k * 5], p->rival_body[k]);
    for (int w = 0; w < 4; ++w) mat_unpack(&f->m[Q_RIVAL + k * 5 + 1 + w], p->rival_tyre[k][w]);
  }
}

int replay_place(float t, float p[3], float *yaw) {
  if (R.n < 2) return 0;
  const float u = fminf(fmaxf(t * (float)REPLAY_HZ, 0.0f), (float)(R.n - 1));
  const int i = (int)u < R.n - 1 ? (int)u : R.n - 2;
  const float fr = u - (float)i;
  float a[16], b[16], f[2];
  mat_unpack(&frame(i)->m[Q_BODY], a), mat_unpack(&frame(i + 1)->m[Q_BODY], b);
  for (int k = 0; k < 3; ++k) p[k] = a[12 + k] + (b[12 + k] - a[12 + k]) * fr;
  for (int k = 0; k < 2; ++k) f[k] = a[8 + 2 * k] + (b[8 + 2 * k] - a[8 + 2 * k]) * fr;
  *yaw = atan2f(f[0], f[1]);
  return 1;
}

void replay_unpack(float t, car_state *c) {
  if (R.n < 2) return;
  float u = t * (float)REPLAY_HZ;
  if (u < 0.0f) u = 0.0f;
  if (u > (float)(R.n - 1)) u = (float)(R.n - 1);
  int i = (int)u;
  if (i > R.n - 2) i = R.n - 2;
  const float fr = u - (float)i;
  const rep_frame *a = frame(i), *b = frame(i + 1), *n = fr < 0.5f ? a : b;
  car_pose pa, pb, out;
  to_pose(a, &pa), to_pose(b, &pb);
  pose_blend(&out, &pa, &pb, fr);
  pose_set(c, &out); /* (the matrices; the counts and kinds below) */
  c->view = n->view, c->mirror = 0, c->cinematic = 0;
  c->n_traffic = n->n_traffic;
  for (int k = 0; k < c->n_traffic; ++k) c->traffic[k].model = n->model[k], c->traffic[k].id = 0, c->traffic[k].lamp = 0.0f;
  c->n_oncomer = n->n_oncomer;
  for (int k = 0; k < c->n_oncomer; ++k) c->oncomer[k] = out.oncomer[k];
  for (int k = 0; k < CAR_RIVALS; ++k) {
    c->rival_shown[k] = (n->shown >> (1 + k)) & 1, c->rival_brake[k] = (n->brake >> (1 + k)) & 1, c->rival_spot[k] = (n->spot >> (1 + k)) & 1;
    for (int w = 0; w < 4; ++w) c->rival_tyre_rot[k][w] = (float)n->rot[4 + k * 4 + w] / 10430.0f;
  }
  for (int w = 0; w < 4; ++w) c->tyre_rot[w] = (float)n->rot[w] / 10430.0f;
  c->brake = n->brake & 1, c->spot = n->spot & 1;
  c->cam_fov = a->cam_fov + (b->cam_fov - a->cam_fov) * fr, c->cam_near = n->cam_near, c->cam_blur = 0.0f;
  for (int k = 0; k < 9; ++k) c->cam_shake[k] = k % 4 == 0 ? 1.0f : 0.0f;
  memset(&c->effect, 0, sizeof c->effect), memset(c->rival_effect, 0, sizeof c->rival_effect);
}
#endif
