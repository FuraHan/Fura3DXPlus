/* Free Cam (v1.3.2): opened from the race's pause menu. Fourteen cameras (CAM in freecam.c), over a
 * scene that starts frozen and can be set running, with the car optionally driven by the arcade's pilot or the CPU driver (AUTO).
 * Full edition only: Lite gets the stubs below. docs/features/CAMERA_MODES.md §5. */
#ifndef FREECAM_H
#define FREECAM_H

#include "car.h"

/* the keyboard's keys (the platform maps its keys to these: app_freecam_key) */
enum { FC_K_FWD, FC_K_BACK, FC_K_LEFT, FC_K_RIGHT, FC_K_UP, FC_K_DOWN, FC_K_LOOK_L, FC_K_LOOK_R, FC_K_LOOK_U, FC_K_LOOK_D, FC_K_FAST,
       FC_K_ROLL_L, FC_K_ROLL_R, FC_K_ZOOM_IN, FC_K_ZOOM_OUT, FC_K_MODE, FC_K_SCENE, FC_K_AUTO, FC_K_HIDE, FC_K_RESET, FC_K_EXIT, FC_K_PHOTO, FC_K_REC, FC_K_SCRUB_BACK, FC_K_SCRUB_FWD, FC_K_START,
       FC_K_GROUP /* the next group of cameras */, FC_K_SETTINGS, FC_K_ACTION /* the camera's own button */, FC_K_OK /* in SETTINGS */, FC_K_COUNT }; /* (at most 32: a bit each) */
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
static inline void freecam_note(const char *s) { (void)s; }
static inline void freecam_begin(const car_state *c, int allow_auto, int first_src) { (void)c; (void)allow_auto; (void)first_src; }
static inline void freecam_begin_replay(const car_state *c, float length, int first_src) { (void)c; (void)length; (void)first_src; }
static inline float freecam_replay_t(void) { return 0.0f; }
static inline int freecam_replay_active(void) { return 0; }
static inline void freecam_replay_seek(float t) { (void)t; }
static inline void freecam_end(car_state *c) { (void)c; }
static inline void freecam_cars(int n, int watch) { (void)n; (void)watch; }
static inline int freecam_car(void) { return 0; }
static inline void freecam_focus(float dt, const int *place, const unsigned char *over) { (void)dt; (void)place; (void)over; }
static inline int freecam_hud(void) { return 0; }
static inline int freecam_driven(void) { return 0; }
static inline const float *freecam_own_view(void) { return NULL; }
static inline void freecam_switch(car_state *from, const car_state *to) { (void)from; (void)to; }
static inline void freecam_info(const char *s) { (void)s; }
static inline void freecam_step(float dt, const car_state *c, const float *axes) { (void)dt; (void)c; (void)axes; }
static inline int freecam_paced(void) { return 0; }
static inline void freecam_apply(car_state *c, double t) { (void)c; (void)t; }
static inline void freecam_draw(void) {}
static inline void freecam_button(int bp, int down) { (void)bp; (void)down; }
static inline void freecam_key(int k, int down) { (void)k; (void)down; }
static inline void freecam_next_car(void) {}
static inline void freecam_pad(int kind) { (void)kind; }
static inline void freecam_mouse(float dx, float dy, float wheel) { (void)dx; (void)dy; (void)wheel; }
static inline int freecam_touch(void *id, int phase, float x, float y) { (void)id; (void)phase; (void)x; (void)y; return 0; }
static inline void freecam_request_exit(void) {}
static inline void freecam_prefs(int *v, int set) { if (!set) v[0] = v[1] = v[2] = v[3] = v[4] = 0; }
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
/* a message in the Free Cam's own line for it, over its bottom row (the app's toasts while it is open) */
void freecam_note(const char *s);
/* Where the road goes: `secs` from now, or `units` along it from the followed car (whichever the source knows: a replay has times, the course has lengths; less than 0: behind).
 * p: the world place (y NAN: not known), yaw: the way it goes there. 0: no road known (a DLC map). Set once by the app. */
typedef int (*fc_road_fn)(float secs, float units, float p[3], float *yaw);
void freecam_road(fc_road_fn f);
/* Start from the camera the race had. allow_auto 0: no road for the pilots (a DLC map). first_src: the hints to show first (0 keyboard, 1 pad, 2 touch). */
void freecam_begin(const car_state *c, int allow_auto, int first_src);
/* The REPLAY: the same Free Cam over a recording (replay.h) that the app unpacks at freecam_replay_t() into the car state each frame. The scene is always held; the
 * timeline (play / pause, 0.5x 1x 2x, scrub, from the start) is added; DRIVEN is the recorded camera. length: the recording's seconds. */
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
/* AUTO FOCUS (SETTINGS): once a frame of a running race, may change it: each car's place (1 ..) and whether it has finished */
void freecam_focus(float dt, const int *place, const unsigned char *over);
void freecam_switch(car_state *from, const car_state *to);
/* the picture is the followed car's own camera */
int freecam_driven(void);
/* the view (world -> camera) the followed car's own camera has, which the Free Cam's has taken the place of since freecam_apply; NULL: not open, or a replay */
const float *freecam_own_view(void);
/* 1: a spectator wants the race's own HUD on the followed car (drawn by the race; freecam_draw adds its row of buttons) */
int freecam_hud(void);
/* a line about the followed car over the hints (its place, its speed) */
void freecam_info(const char *s);
/* Once a frame, frozen or not: dt seconds, the car, and the raw pad axes (bind.h AXIS_*) */
void freecam_step(float dt, const car_state *c, const float *axes);
/* Just before the scene is drawn, after the cars' poses are blended: writes the camera into c. t: the seconds of the car as it is drawn (its steps and the blend, not the
 * clock on the wall; a replay's are its own). The map and the cars of camhit.h are to be set before. */
void freecam_apply(car_state *c, double t);
/* CHASE CAR is on in a running race: after each 60 Hz step of the followed car, with its physics slot the active one, freecam_tick lets the camera car drive its own.
 * obs: what is on the road (car_read_traffic_road, and the other racers as traffic) */
int freecam_paced(void);
void freecam_tick(const car_state *c, const car_ai_obs *obs, int n_obs);
/* The controls over the scene (hud_ui, 1024 x 768) */
void freecam_draw(void);
void freecam_button(int bp, int down);       /* a pad button (bind.h BP_*) */
void freecam_key(int k, int down);           /* FC_K_* */
void freecam_next_car(void);                 /* the next car of a race of several, without an input (tests): the hints stay those of the device in use */
enum { FC_PAD_XBOX, FC_PAD_SWITCH, FC_PAD_JOYCON_L, FC_PAD_JOYCON_R, FC_PAD_COUNT }; /* (app.h's APP_PAD_*) */
void freecam_pad(int kind);                  /* whose names the hints have */
void freecam_mouse(float dx, float dy, float wheel); /* a right-drag's look (pixels) and the wheel (notches) */
int freecam_touch(void *id, int phase, float x, float y); /* hud.h TOUCH_*, layout points; 1 when taken */
void freecam_request_exit(void);
/* SHOWCASE is on: how black the picture is, how far its bars are in, how strong the car's name is (0 .. 1 each); drawn before a photo or a video's frame is taken, under the controls */
int freecam_showcase(float *black, float *bars, float *name);
extern int showcase_name; /* SHOWCASE CAR NAME, the idle camera's too */
/* DRONE STICKS (0 GAME, 1 REAL), HANDHELD (0 .. 2), INVERT STICK (bit 0 up / down, bit 1 left / right), SHOWCASE CAR NAME (0, 1), COLLISION
 * (a bit for each camera that goes through walls; -1: as it is) and AUTO FOCUS (BIG_FOCUS_*), six in all, read, or set from the saved options */
void freecam_prefs(int *v, int set);
/* a test's start: the camera (0 free, 1 orbit, 2 follow, 3 driven, 4 trackside, 5 drone, 6 FPV, 7 mount, 8 chase car, 9 helicopter, 10 tripod, 11 path, 12 director, 13 showcase), the scene running, the controls hidden, AUTO's choice (MT3DX_FREECAM, MT3DX_FREECAM_AUTO) */
void freecam_test(int mode, int moving, int hidden, int auto_mode);
#endif

#endif
