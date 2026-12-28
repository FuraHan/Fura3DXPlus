/* Replay (v1.3.2): a compact recording of a race's poses (the cars' and the camera's, 30 a second), watched from the pause menu's REPLAY pill. The playback is the
 * Free Cam's (freecam.c, replay mode): its timeline, its cameras and its capture, over a scene held still while this unpacks the recorded frame into the car state.
 * Full edition only: Lite gets the stubs below. docs/features/REPLAY_SYSTEM.md. */
#ifndef REPLAY_H
#define REPLAY_H

#include "car.h"

#ifdef FURA_LITE
static inline void replay_record(const car_state *c) { (void)c; }
static inline void replay_reset(void) {}
static inline float replay_length(void) { return 0.0f; }
static inline void replay_unpack(float t, car_state *c) { (void)t; (void)c; }
#else
#define REPLAY_HZ 30   /* frames recorded a second */
#define REPLAY_MAX_S 600 /* the most kept (the newest ten minutes) */

/* After every arcade step of a race of one's own (60 a second; every second one is kept). A race starting over (the countdown or the clock back) clears it first. */
void replay_record(const car_state *c);
/* Forget what is recorded (the memory stays for the next race) */
void replay_reset(void);
/* The recording's length in seconds (0: nothing to watch) */
float replay_length(void);
/* The scene at t seconds (0 .. replay_length) put into c: the poses blended between the two frames round t, the lamps, the traffic and the rivals; the camera as it was driven.
 * What the HUD and the sound read is not touched. */
void replay_unpack(float t, car_state *c);
/* Where the player's car was at t (as units, and the way it pointed); held at the recording's two ends. 0: nothing recorded */
int replay_place(float t, float p[3], float *yaw);
#endif

#endif
