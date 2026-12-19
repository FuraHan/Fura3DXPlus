#include "pose.h"

#include <math.h>
#include <string.h>

/* ---- Smooth motion. The arcade's physics step 60 times a second, and a display of another rate (120 Hz, a 59.7 Hz phone, a versus client held to a host's
 * clock) showed the steps unevenly: a frame in 2 with none, now and then one with two. With smooth motion the steps run on the clock's time (an
 * accumulator) and what is drawn is the car's, the camera's and the other cars' pose blended between the last two steps by how far the clock is past
 * the previous one: the picture moves evenly whatever the display does, a frame behind the steps (16 ms). Only the poses are blended (the arrays below);
 * everything else the render reads is the step's own. A pose that jumps (a traffic car's slot taken by another, a view change) is not blended. ---- */

void pose_get(const car_state *c, car_pose *p) {
  memcpy(p->body, c->body, sizeof p->body), memcpy(p->cam_view, c->cam_view, sizeof p->cam_view), memcpy(p->mirror_view, c->mirror_view, sizeof p->mirror_view);
  memcpy(p->pos, c->pos, sizeof p->pos), memcpy(p->cam_pos, c->cam_pos, sizeof p->cam_pos), p->view = c->view;
  p->n_traffic = c->n_traffic < CAR_TRAFFIC ? c->n_traffic : CAR_TRAFFIC;
  for (int i = 0; i < p->n_traffic; ++i) p->traffic[i].model = c->traffic[i].model, memcpy(p->traffic[i].body, c->traffic[i].body, sizeof p->traffic[i].body);
  p->n_oncomer = c->n_oncomer < CAR_ONCOMER ? c->n_oncomer : CAR_ONCOMER;
  memcpy(p->oncomer, c->oncomer, sizeof p->oncomer[0] * (size_t)p->n_oncomer);
  memcpy(p->rival_shown, c->rival_shown, sizeof p->rival_shown), memcpy(p->rival_body, c->rival_body, sizeof p->rival_body);
  memcpy(p->tyre, c->tyre, sizeof p->tyre), memcpy(p->rival_tyre, c->rival_tyre, sizeof p->rival_tyre);
}

void pose_set(car_state *c, const car_pose *p) {
  memcpy(c->body, p->body, sizeof p->body), memcpy(c->cam_view, p->cam_view, sizeof p->cam_view), memcpy(c->mirror_view, p->mirror_view, sizeof p->mirror_view);
  memcpy(c->pos, p->pos, sizeof p->pos), memcpy(c->cam_pos, p->cam_pos, sizeof p->cam_pos);
  for (int i = 0; i < p->n_traffic; ++i) memcpy(c->traffic[i].body, p->traffic[i].body, sizeof p->traffic[i].body);
  for (int i = 0; i < p->n_oncomer && i < c->n_oncomer; ++i) memcpy(c->oncomer[i].body, p->oncomer[i].body, sizeof p->oncomer[i].body);
  memcpy(c->rival_body, p->rival_body, sizeof p->rival_body);
  memcpy(c->tyre, p->tyre, sizeof p->tyre), memcpy(c->rival_tyre, p->rival_tyre, sizeof p->rival_tyre);
}

/* a 4x4 (GL column-major, translation in 12..14) between two steps; a move or a turn no step makes is a jump: the later one as it is */
static void mat_blend(float *out, const float *a, const float *b, float t) {
  float dx = b[12] - a[12], dy = b[13] - a[13], dz = b[14] - a[14], rot = 0.0f;
  for (int i = 0; i < 11; ++i) {
    float d = fabsf(b[i] - a[i]);
    if (d > rot) rot = d;
  }
  if (dx * dx + dy * dy + dz * dz > 6400.0f /* 8 m */ || rot > 0.7f) {
    memcpy(out, b, 16 * sizeof *out);
    return;
  }
  for (int i = 0; i < 16; ++i) out[i] = a[i] + (b[i] - a[i]) * t;
}

/* a view matrix (world to camera: the rotation R and t = -R * eye) between two steps. The translation of a view is large (the eye's place turned by R: tens of thousands of
 * units from the origin) and changes a great deal as the car turns even a little, so it cannot be blended as it is nor tested for a jump: the rotation and the eye are. */
static void view_blend(float *out, const float *a, const float *b, float t) {
  float ea[3], eb[3], rot = 0.0f;
  for (int j = 0; j < 3; ++j) {
    ea[j] = -(a[4 * j] * a[12] + a[4 * j + 1] * a[13] + a[4 * j + 2] * a[14]);
    eb[j] = -(b[4 * j] * b[12] + b[4 * j + 1] * b[13] + b[4 * j + 2] * b[14]);
  }
  for (int c = 0; c < 3; ++c)
    for (int r = 0; r < 3; ++r) {
      float d = fabsf(b[4 * c + r] - a[4 * c + r]);
      if (d > rot) rot = d;
    }
  float dx = eb[0] - ea[0], dy = eb[1] - ea[1], dz = eb[2] - ea[2];
  if (dx * dx + dy * dy + dz * dz > 6400.0f || rot > 0.7f) {
    memcpy(out, b, 16 * sizeof *out);
    return;
  }
  memcpy(out, b, 16 * sizeof *out);
  float e[3];
  for (int j = 0; j < 3; ++j) e[j] = ea[j] + (eb[j] - ea[j]) * t;
  for (int c = 0; c < 3; ++c)
    for (int r = 0; r < 3; ++r) out[4 * c + r] = a[4 * c + r] + (b[4 * c + r] - a[4 * c + r]) * t;
  /* The blend of two rotations is a little short of one (by about the turn between the steps squared over 8: a tight bend's 3 degrees a step is 3e-4, and with the eye
   * tens of thousands of units from the origin, that is a metre where anything reads the eye back from the view as R-transposed times t, so the picture pulsed with
   * the blend): the rows made square and unit again. */
  {
    float r0[3] = { out[0], out[4], out[8] }, r1[3] = { out[1], out[5], out[9] }, r2[3] = { out[2], out[6], out[10] };
    float n2 = sqrtf(r2[0] * r2[0] + r2[1] * r2[1] + r2[2] * r2[2]);
    if (n2 > 1e-6f) {
      for (int k = 0; k < 3; ++k) r2[k] /= n2;
      float d = r0[0] * r2[0] + r0[1] * r2[1] + r0[2] * r2[2];
      for (int k = 0; k < 3; ++k) r0[k] -= d * r2[k];
      float n0 = sqrtf(r0[0] * r0[0] + r0[1] * r0[1] + r0[2] * r0[2]);
      if (n0 > 1e-6f) {
        for (int k = 0; k < 3; ++k) r0[k] /= n0;
        float c1[3] = { r2[1] * r0[2] - r2[2] * r0[1], r2[2] * r0[0] - r2[0] * r0[2], r2[0] * r0[1] - r2[1] * r0[0] };
        float s = c1[0] * r1[0] + c1[1] * r1[1] + c1[2] * r1[2] < 0.0f ? -1.0f : 1.0f;
        for (int k = 0; k < 3; ++k) r1[k] = s * c1[k];
        for (int k = 0; k < 3; ++k) out[4 * k] = r0[k], out[4 * k + 1] = r1[k], out[4 * k + 2] = r2[k];
      }
    }
  }
  for (int i = 0; i < 3; ++i) out[12 + i] = -(out[i] * e[0] + out[4 + i] * e[1] + out[8 + i] * e[2]);
}

static void vec_blend(float *out, const float *a, const float *b, float t) {
  float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
  if (dx * dx + dy * dy + dz * dz > 6400.0f) memcpy(out, b, 3 * sizeof *out);
  else for (int i = 0; i < 3; ++i) out[i] = a[i] + (b[i] - a[i]) * t;
}

/* the pose t of the way from a to b (the same shapes) */
void pose_blend(car_pose *out, const car_pose *a, const car_pose *b, float t) {
  *out = *b;
  mat_blend(out->body, a->body, b->body, t), view_blend(out->cam_view, a->cam_view, b->cam_view, t), view_blend(out->mirror_view, a->mirror_view, b->mirror_view, t);
  vec_blend(out->pos, a->pos, b->pos, t), vec_blend(out->cam_pos, a->cam_pos, b->cam_pos, t);
  if (a->view != b->view) { /* (the roof view to the chase view or back: a cut, all of it as the new step has it: the camera cut and the car left half a step behind it showed as a slide) */
    *out = *b;
    return;
  }
  for (int i = 0; i < b->n_traffic && i < a->n_traffic; ++i)
    if (a->traffic[i].model == b->traffic[i].model) mat_blend(out->traffic[i].body, a->traffic[i].body, b->traffic[i].body, t);
  for (int i = 0; i < b->n_oncomer; ++i) /* (the oncoming lane's by id: the list closes up as a car leaves) */
    for (int j = 0; j < a->n_oncomer; ++j)
      if (a->oncomer[j].id == b->oncomer[i].id && a->oncomer[j].model == b->oncomer[i].model) mat_blend(out->oncomer[i].body, a->oncomer[j].body, b->oncomer[i].body, t);
  for (int k = 0; k < CAR_RIVALS; ++k) {
    if (!a->rival_shown[k] || !b->rival_shown[k]) continue;
    mat_blend(out->rival_body[k], a->rival_body[k], b->rival_body[k], t);
    for (int w = 0; w < 4; ++w) mat_blend(out->rival_tyre[k][w], a->rival_tyre[k][w], b->rival_tyre[k][w], t);
  }
  for (int w = 0; w < 4; ++w) mat_blend(out->tyre[w], a->tyre[w], b->tyre[w], t);
}

void view_eye(const float *v, float *eye) {
  for (int j = 0; j < 3; ++j) eye[j] = -(v[4 * j] * v[12] + v[4 * j + 1] * v[13] + v[4 * j + 2] * v[14]);
}
