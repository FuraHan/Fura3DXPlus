/* Free Cam (v1.3.2): opened from the race's pause menu. A drone, an orbit round the car and a drone riding with the car (FOLLOW), over a
 * scene that starts frozen and can be set running, with the car optionally driven by the arcade's pilot or the CPU driver (AUTO).
 * Full edition only: Lite gets the stubs below. docs/features/CAMERA_MODES.md §5. */
#ifndef FREECAM_H
#define FREECAM_H

#include "car.h"

/* the keyboard's keys (the platform maps its keys to these: app_freecam_key) */
enum { FC_K_FWD, FC_K_BACK, FC_K_LEFT, FC_K_RIGHT, FC_K_UP, FC_K_DOWN, FC_K_LOOK_L, FC_K_LOOK_R, FC_K_LOOK_U, FC_K_LOOK_D, FC_K_FAST,
       FC_K_ROLL_L, FC_K_ROLL_R, FC_K_ZOOM_IN, FC_K_ZOOM_OUT, FC_K_MODE, FC_K_SCENE, FC_K_AUTO, FC_K_HIDE, FC_K_RESET, FC_K_EXIT, FC_K_PHOTO, FC_K_REC, FC_K_SCRUB_BACK, FC_K_SCRUB_FWD, FC_K_START, FC_K_COUNT };
/* AUTO: who drives the car while the scene runs */
enum { FC_AUTO_OFF, FC_AUTO_PILOT, FC_AUTO_CPU };

#ifdef FURA_LITE
static inline int freecam_active(void) { return 0; }
static inline int freecam_frozen(void) { return 0; }
static inline int freecam_cpu_diff(void) { return 4; }
static inline int freecam_auto(void) { return FC_AUTO_OFF; }
static inline int freecam_take_exit(void) { return 0; }
static inline int freecam_take_capture(void) { return 0; }
static inline void freecam_capture_state(int rec, float secs) { (void)rec; (void)secs; }
static inline void freecam_flash(void) {}
static inline const char *freecam_take_toast(void) { return 0; }
static inline void freecam_begin(const car_state *c, int allow_auto, int first_src) { (void)c; (void)allow_auto; (void)first_src; }
static inline void freecam_begin_replay(const car_state *c, float length, int first_src) { (void)c; (void)length; (void)first_src; }
static inline float freecam_replay_t(void) { return 0.0f; }
static inline int freecam_replay_active(void) { return 0; }
static inline void freecam_replay_seek(float t) { (void)t; }
static inline void freecam_end(car_state *c) { (void)c; }
static inline void freecam_cars(int n, int watch) { (void)n; (void)watch; }
static inline int freecam_car(void) { return 0; }
static inline int freecam_driven(void) { return 0; }
static inline void freecam_switch(car_state *from, const car_state *to) { (void)from; (void)to; }
static inline void freecam_info(const char *s) { (void)s; }
static inline void freecam_step(float dt, const car_state *c, const float *axes) { (void)dt; (void)c; (void)axes; }
static inline void freecam_apply(car_state *c) { (void)c; }
static inline void freecam_draw(void) {}
static inline void freecam_button(int bp, int down) { (void)bp; (void)down; }
static inline void freecam_key(int k, int down) { (void)k; (void)down; }
static inline void freecam_mouse(float dx, float dy, float wheel) { (void)dx; (void)dy; (void)wheel; }
static inline int freecam_touch(void *id, int phase, float x, float y) { (void)id; (void)phase; (void)x; (void)y; return 0; }
static inline void freecam_request_exit(void) {}
static inline void freecam_test(int mode, int moving, int hidden, int auto_mode) { (void)mode; (void)moving; (void)hidden; (void)auto_mode; }
#else
int freecam_active(void);
/* the scene is held (the steps do not run) */
int freecam_frozen(void);
/* AUTO: CPU's level, 0 EASY .. 4 ACE (the local match's levels) */
int freecam_cpu_diff(void);
/* who drives the car this step (FC_AUTO_*; off while frozen) */
int freecam_auto(void);
/* the user asked to leave (1, once) */
int freecam_take_exit(void);
/* what the user asked to capture since the last call: bit 0 a photo, bit 1 start / stop recording */
int freecam_take_capture(void);
/* the recording's state for the controls (on, seconds), and a photo's flash */
void freecam_capture_state(int rec, float secs);
void freecam_flash(void);
/* a one-line notice for the toast, once, or NULL */
const char *freecam_take_toast(void);
/* Start from the camera the race had. allow_auto 0: no road for the pilots (a DLC map). first_src: the hints to show first (0 keyboard, 1 pad, 2 touch). */
void freecam_begin(const car_state *c, int allow_auto, int first_src);
/* The REPLAY: the same Free Cam over a recording (replay.h) that the app unpacks at freecam_replay_t() into the car state each frame. The scene is always held; the
 * timeline (play / pause, 0.5x 1x 2x, scrub, from the start) and two more cameras (DRIVEN: the recorded one; TRACKSIDE) are added. length: the recording's seconds. */
void freecam_begin_replay(const car_state *c, float length, int first_src);
/* test (MT3DX_REPLAY_T): the replay's time set, paused there */
void freecam_replay_seek(float t);
/* a replay is what is open (not the plain Free Cam) */
int freecam_replay_active(void);
/* the replay's time now, seconds */
float freecam_replay_t(void);
/* Leave: the camera fields it changed in c are put back */
void freecam_end(car_state *c);
/* After freecam_begin, a race of n cars: any of them can be followed (the CAR pill), and two more cameras are there (DRIVEN: that car's own; TRACKSIDE).
 * watch: nobody plays, a spectator (SPECTATE of Local Multi): the scene runs, FOLLOW, no AUTO, and leaving is the pause menu. */
void freecam_cars(int n, int watch);
/* the car followed, 0 .. n - 1: the car state all the calls here take. When a freecam_step has changed it: freecam_switch, the old one's state and the new one's */
int freecam_car(void);
void freecam_switch(car_state *from, const car_state *to);
/* the picture is the followed car's own camera */
int freecam_driven(void);
/* a line about the followed car over the hints (its place, its speed) */
void freecam_info(const char *s);
/* Once a frame, frozen or not: dt seconds, the car, and the raw pad axes (bind.h AXIS_*) */
void freecam_step(float dt, const car_state *c, const float *axes);
/* Just before the scene is drawn, after the cars' poses are blended: writes the camera into c */
void freecam_apply(car_state *c);
/* The controls over the scene (hud_ui, 1024 x 768) */
void freecam_draw(void);
void freecam_button(int bp, int down);       /* a pad button (bind.h BP_*) */
void freecam_key(int k, int down);           /* FC_K_* */
void freecam_mouse(float dx, float dy, float wheel); /* a right-drag's look (pixels) and the wheel (notches) */
int freecam_touch(void *id, int phase, float x, float y); /* hud.h TOUCH_*, layout points; 1 when taken */
void freecam_request_exit(void);
/* a test's start: the mode (0 drone, 1 orbit, 2 follow), the scene running, the controls hidden, AUTO's choice (MT3DX_FREECAM, MT3DX_FREECAM_AUTO) */
void freecam_test(int mode, int moving, int hidden, int auto_mode);
#endif

#endif
