/* The poses smooth motion blends (app.c) and the replay (replay.c) records: what a frame draws of the cars and the camera. */
#ifndef POSE_H
#define POSE_H

#include "car.h"

typedef struct {
  float body[16], cam_view[16], mirror_view[16], pos[3], cam_pos[3];
  int view; /* (the camera view it was seen from: a change is a cut, not a blend) */
  int n_traffic;
  struct { int model; float body[16]; } traffic[CAR_TRAFFIC];
  int n_oncomer;
  car_traffic oncomer[CAR_ONCOMER]; /* (blended by id) */
  int rival_shown[CAR_RIVALS];
  float rival_body[CAR_RIVALS][16], tyre[4][16], rival_tyre[CAR_RIVALS][4][16];
} car_pose;

void pose_get(const car_state *c, car_pose *p);
void pose_set(car_state *c, const car_pose *p);
/* the pose t of the way from a to b (the same shapes); a move or a turn no step makes is a jump: b as it is */
void pose_blend(car_pose *out, const car_pose *a, const car_pose *b, float t);
/* a view matrix (world to camera) from its eye and rotation (replay.c packs views this way) */
void view_eye(const float *view, float *eye);

#endif
