/* What a camera must not pass through: the map's solid faces, read from its .wpk near the camera only, and the cars as turned boxes.
 * For the Free Cam (freecam.c) and SHOWCASE (car.c's idle camera). World units (0.1 m, +y up). Full edition only. docs/features/CAMERA_MODES.md §5. */
#ifndef CAMHIT_H
#define CAMHIT_H

#ifndef FURA_LITE
/* The map the calls below ask about; the same path again keeps what is read. NULL: none (its memory is given back). */
void camhit_open(const char *path);
/* Once a frame: the pieces of the map within r of the n points (x y z each) are read, a little at a time; the others go when the room is needed. Never reads more than it must. */
void camhit_near(const float *points, int n, float r);
/* The cars of this frame. body: a car's matrix (x its left, y up, z forward, its place on the road), and its half width, height and half length */
void camhit_cars_begin(void);
void camhit_car(const float *body, float half_w, float height, float half_len);
/* A ball of radius r at p goes by d and slides along what it meets; vel (may be NULL) loses what goes into it. 1: it touched something. */
int camhit_slide(float p[3], float *vel, const float d[3], float r);
/* How much of the way from a to b is free of the map, 0 .. 1 (guard rails and mesh fences are seen through, and are no matter here); and with r of room round it, its end r short of what stops it */
float camhit_ray(const float a[3], const float b[3]);
float camhit_way(const float a[3], const float b[3], float r);
/* The same where a guard rail or a fence is in the way as well (SHOWCASE: nothing is to be in front of the car) */
float camhit_view(const float a[3], const float b[3], float r);
/* The same against the cars, for b's end alone: how far toward b one may go so as not to end in a car (its own is the first given: skipped) */
float camhit_way_cars(const float a[3], const float b[3], float r);
/* The first face straight under p, at most `down` below it: 1 and its height */
int camhit_ground(const float p[3], float down, float *y);
/* Everything within r of p is read */
int camhit_ready(const float p[3], float r);
#endif

#endif
