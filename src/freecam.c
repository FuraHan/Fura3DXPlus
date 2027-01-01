/* Free Cam (v1.3.2), Full edition only: see freecam.h and docs/features/CAMERA_MODES.md §5.
 * World units are the arcade's: 0.1 m, +y up. Looking along +z at yaw 0; yaw grows toward +x (the car's left). */
#ifndef FURA_LITE
#include "freecam.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ai.h"
#include "biglobby.h"
#include "bind.h"
#include "camhit.h"
#include "hud.h"
#include "showcase.h"

/* the cameras (new ones at the end: MT3DX_FREECAM, MT3DX_REPLAY and MT3DX_WATCH name them by number) */
enum { M_FREE, M_ORBIT, M_FOLLOW, M_DRIVEN, M_TRACK, M_DRONE, M_FPV, M_MOUNT, M_CHASE, M_HELI, M_TRIPOD, M_PATH, M_DIRECTOR, M_SHOWCASE, M_COUNT };
enum { G_FLY, G_CAR, G_PLACE, G_AUTO, G_COUNT };
enum { C_NONE, C_ARROWS, C_STICKS }; /* what the left thumb has: nothing, arrows (the other thumb drags the view), two floating sticks */
static const struct { const char *name; int group, ctl; float lens; /* its own field of view, 0: the race's */ } CAM[M_COUNT] = {
  [M_FREE] = { "FREE", G_FLY, C_ARROWS, 0 },        [M_DRONE] = { "DRONE", G_FLY, C_STICKS, 0 },         [M_FPV] = { "FPV", G_FLY, C_STICKS, 1.9f },
  [M_ORBIT] = { "ORBIT", G_CAR, C_STICKS, 0 },      [M_FOLLOW] = { "FOLLOW", G_CAR, C_STICKS, 0 },       [M_MOUNT] = { "MOUNT", G_CAR, C_ARROWS, 0 },
  [M_CHASE] = { "CHASE CAR", G_CAR, C_ARROWS, 0 },  [M_HELI] = { "HELICOPTER", G_CAR, C_ARROWS, 0.34f }, [M_TRIPOD] = { "TRIPOD", G_PLACE, C_ARROWS, 0 },
  [M_TRACK] = { "TRACKSIDE", G_PLACE, C_NONE, 0.7f }, [M_PATH] = { "PATH", G_PLACE, C_ARROWS, 0 },       [M_DRIVEN] = { "DRIVEN", G_AUTO, C_NONE, 0 },
  [M_DIRECTOR] = { "DIRECTOR", G_AUTO, C_NONE, 0 },  [M_SHOWCASE] = { "SHOWCASE", G_AUTO, C_NONE, 0.7f },
};
static const char *const GROUP_NAME[G_COUNT] = { "FLY", "CAR", "PLACE", "AUTO" };
static const int ORDER[M_COUNT] = { M_FREE, M_DRONE, M_FPV, M_ORBIT, M_FOLLOW, M_MOUNT, M_CHASE, M_HELI, M_TRIPOD, M_TRACK, M_PATH, M_DRIVEN, M_DIRECTOR, M_SHOWCASE };
static const char *const RSPEED_NAME[3] = { "0.5X", "1X", "2X" };
static const float RSPEED[3] = { 0.5f, 1.0f, 2.0f };
static const char *const SPEED_NAME[3] = { "SLOW", "NORMAL", "FAST" };
static const char *const AUTO_NAME[3] = { "OFF", "PILOT", "CPU" };
static const char *const CPU_NAME[5] = { "EASY", "NORMAL", "HARD", "EXPERT", "ACE" }; /* (the local match's CPU levels) */
static const char *const STICKS_NAME[2] = { "GAME", "REAL" };
static const char *const HAND_NAME[3] = { "OFF", "LIGHT", "STRONG" };
static const char *const INV_NAME[4] = { "OFF", "UP/DOWN", "LEFT/RIGHT", "BOTH" };
static int cpu_diff = 4; /* AUTO: CPU's level, the highest to start with; kept between visits */
static int sticks_real, handheld, invert; /* DRONE STICKS, HANDHELD and INVERT STICK (bit 0 up / down, 1 left / right): saved with the options (freecam_prefs) */
static const char *const FOCUS_NAME[BIG_FOCUS_COUNT] = { "OFF", "FIRST", "LAST", "SEQUENCE", "RANDOM" };
static int focus; /* AUTO FOCUS (BIG_FOCUS_*): saved too */
static int race_hud; /* a watched race opens with the race's own HUD: saved too */
static int through = 1 << M_HELI; /* COLLISION: the cameras (bits) that go through walls: saved too */
int showcase_name = 1; /* SHOWCASE CAR NAME: the options' row and this one's are the same */
static fc_road_fn road_fn;

/* ---- the numbers to tune ---- */
static const float SPEED_UPS[3] = { 80.0f, 250.0f, 700.0f }; /* MOVE SPEED, units a second: FREE's speed, the drones' top speed */
#define FAST_K 2.5f          /* L3 / Shift held */
#define DRONE_LEAN_W 7.0f    /* how quickly the drone leans to the stick, 1/s (twice in a row: a soft start and end) */
#define DRONE_DRAG_T 1.0f    /* s: the air's drag; the longer, the further it drifts */
#define DRONE_CLIMB_T 0.5f   /* s: the same going up and down */
#define DRONE_TURN 1.3f      /* rad/s at full stick */
#define DRONE_TURN_T 0.28f   /* s to get there */
#define DRONE_ROLL 0.12f     /* rad the picture leans at full lean */
#define DRONE_DIP 0.07f      /* rad the nose dips while it picks up speed, and lifts while it brakes */
#define DRONE_NOSE 0.14f     /* rad (8 degrees) the nose turns the way it goes sideways */
#define FPV_BANK 1.05f       /* rad at full stick */
#define FPV_TURN 1.9f        /* rad/s at that bank */
#define FPV_PITCH 1.2f       /* rad at full stick */
#define FPV_GRIP_T 0.35f     /* s till it flies where the nose points */
#define HELI_BACK 850.0f     /* units behind, and up */
#define HELI_UP 420.0f
#define HELI_LOW 125.0f       /* units behind the car, where nothing is free over it */
#define HELI_LAG 0.9f        /* 1/s: how late it follows (smaller: later) */
#define TRIPOD_LAG 5.0f      /* 1/s: how late the tripod turns */
#define CHASE_LAG_T 0.35f    /* s: how late the chase car takes a bend */
#define BALL 4.0f            /* the room a camera needs round it (its near plane is 1.5 off) */
#define ARM_IN 25.0f         /* 1/s: a camera on the car comes closer when a wall is in the way, and goes back out */
#define ARM_OUT 2.0f
#define HELI_WAIT 0.8f       /* s: what hides the car for less than this (a sign, a bridge) is no matter to the helicopter */
#define TRACK_AHEAD 4.6f     /* s the car takes to TRACKSIDE's next place */
#define TRACK_AFTER 2.5f     /* s it is watched after it went by, and what a shot takes at least */
#define TRACK_LEAST 6.0f
#define TRACK_WIDE 170.0f    /* units the picture is wide where the car is: the lens zooms so that it keeps its size */
#define DIR_MIN 4.0f         /* s: DIRECTOR's shortest shot, and what is added at most */
#define DIR_MORE 4.0f
static const float HAND_A[3] = { 0.0f, 0.0035f, 0.010f }; /* rad: HANDHELD's sway */
static const float PATH_S[4] = { 5.0f, 10.0f, 20.0f, 30.0f }; /* PATH LENGTH in a scene (a replay's points have their times) */

/* CHASE CAR's places, in turn round the car: the angle from its nose toward its left, how far, how high */
static const struct { const char *name; float ang, dist, up; } SIDE[4] = { { "LEFT", 1.35f, 36.0f, 11.0f }, { "AHEAD", 0.2f, 62.0f, 10.0f }, { "RIGHT", -1.35f, 36.0f, 11.0f }, { "BEHIND", 2.95f, 56.0f, 12.0f } };
/* MOUNT's places on the body: the eye and what it looks at. x: half tracks (+ left) then units, y: units up, z: from the front or the rear axle */
enum { SP_FRONT, SP_FWHEEL, SP_RWHEEL, SP_SIDE, SP_ROOF, SP_REAR, SP_COUNT };
static const struct { const char *name; float ex, exu, ey, ez; int rear; float ax, axu, ay, az; } SPOT[SP_COUNT] = {
  { "FRONT", 0, 0, 4.5f, 11.0f, 0, 0, 0, 3.0f, 80.0f },       { "FRONT WHEEL", 1, 5.5f, 5.5f, -13.0f, 0, 0.9f, 0, 3.2f, 8.0f },
  { "REAR WHEEL", 1, 5.5f, 5.5f, 14.0f, 1, 0.9f, 0, 3.2f, -8.0f }, { "SIDE", 1, 6.0f, 9.0f, -6.0f, 1, 1, 3.0f, 7.0f, 60.0f },
  { "ROOF", 0, 0, 0 /* (the roof's own) */, -14.0f, 0, 0, 0, -8.0f /* (against the eye) */, 80.0f }, { "REAR", 0, 0, 9.0f, -12.0f, 1, 0, 0, 5.0f, -80.0f },
};

enum { PAD_LB = 1, PAD_RB = 2, PAD_LT = 4, PAD_RT = 8, PAD_DL = 16, PAD_DR = 32, PAD_L3 = 64 };
#define FOV_MIN 0.30f
#define FOV_MAX 2.10f
#define STICK_R 100.0f /* layout points from the stick's base to full tilt */
#define HELP_S 5.0f    /* how long the help line stays */
#define PATH_PTS 16
#define NOWHERE -1e9f
#define TRAIL 64
#define TRAIL_STEP 8.0f
enum { P_NOSE, P_WAY, P_ACE }; /* CHASE CAR placed by the car's own direction, on the car's way, by its driver */

typedef struct { float v[7], t; } path_pt; /* x y z yaw pitch roll fov, and its time in the replay */

static struct {
  int active, mode, moving, auto_mode, allow_auto, speed, hidden, src, exit_req;
  int view_saved, mirror_saved, mode_req, reset_req;
  float pos[3], yaw, pitch, roll, fov, fov0; /* the camera as it was drawn last (yaw, pitch), and the roll set by hand */
  float vel[3];
  float az, el, dist, th;  /* orbit: round the car at this angle, height, distance; the target's height over the car */
  float loc[3], ryaw;      /* follow: the offset in the car's heading frame (right, up, forward) and the yaw against its heading */
  float cp[3], cyaw;       /* the car as the step last saw it */
  float sdt;               /* the step's seconds, for freecam_apply (it has the car as it is drawn) */
  double ct;               /* the drawn car's own clock at the last picture: what follows the car moves by it, or the two drift against each other */
  float arm, hid, seen;    /* how much of the way from the car to its camera is used (walls; the helicopter: 0 at its low place, 1 up), and the seconds the helicopter's car is hidden / in sight again */
  float hd, gp, yr, pr, lean1[2], lean[2], pend[2]; /* the drones: heading, camera pitch, their rates, the lean (forward, right) and its first filter, the mouse's turn still to do */
  float bank, bank1, thr, dive;                     /* FPV: the bank, throttle, dive angle */
  float rroll;             /* the camera's own roll (a drone's lean), on top of roll */
  float lcp[3], cv[3];     /* the car at the last picture, its velocity smoothed */
  float hx[3], ax[3];      /* helicopter: the point it flies over; and what it, or the tripod, aims at */
  float haz, hdist, hup, lyaw; /* helicopter: its angle, distance, height; the car's yaw for its low place */
  float tp[3];             /* the tripod's place */
  int spot, side, snap;    /* MOUNT's and CHASE CAR's place; the car has jumped: no easing at the next picture */
  float mo[3], oy, op;     /* MOUNT's nudge; the framing's turn (MOUNT, CHASE CAR, HELICOPTER, TRIPOD) */
  float cang, cdist, cup, cyl; /* chase car: where it is to be; the car's yaw, late */
  float cw[3];                 /* ... how fast it goes there */
  ai_pace pace;                /* ... its driver (freecam_tick) */
  float pp[2][3], pdy;         /* ... where the last two steps left it (the height: this picture's), how far over the car's its road is */
  int pn, psrc;                /* ... how many of them there are; who places it (P_*) */
  float prel[3], perr[3];      /* ... from the car, at the last picture; and what is left of the way from there when somebody else places it */
  float trail[TRAIL][3];       /* ... where the car went, TRAIL_STEP apart (a DLC map has no road to drive on) */
  int ntrail;
  float rclk;              /* a clock that stands while the scene does (bumps, drifts) */
  path_pt pt[PATH_PTS];
  int npt, path_on, path_fly, path_len; /* its points; it runs (a scene); flown by hand (a replay's pause); PATH_S's choice */
  float path_t, path_rt;
  float sc_t, sc_bar, sc_sx, sc_sz; /* SHOWCASE: its seconds, how far its bars are in, how the road rises (eased) */
  int sc_k, sc_shot, sc_flip;
  float sc_hid;                     /* ... how long something is in its way */
#define SC_KEPT 160
  unsigned char sc_kept[SC_KEPT];   /* ... a replay's shots as they were first chosen (1 + 2 * shot + side; 0: not yet) */
  int shot, shot_k;        /* DIRECTOR: the camera on, and the shot's number */
  float dir_t;
  unsigned keys, pad;
  float mdx, mdy, wheel;
  void *t_move, *t_look, *t_pill;
  int cross, drag;         /* the left thumb is on the arrows; the right one drags the view */
  float mx0, my0, mx, my, lx0, ly0, lx, ly; /* the touch sticks: base and knob */
  int held;                /* the button a finger holds (-1 none) */
  int row, sel, set, srow; /* the open group's row (its group + 1) and the camera lit there; SETTINGS open, its row */
  int cap_req, rec;
  int replay, playing, rspeed, bar_held; /* the replay: on, running, its speed 0..2, the timeline held by a finger */
  float rt, rlen;          /* its time and length, seconds */
  float te[3];             /* trackside: where the camera stands (te[1] < -1e8: not yet) */
  float tside;             /* trackside: the side it takes next, +1 / -1 */
  float tt, tnear, tpast, thid; /* ... how long already, how near the car came, how long since, how long hidden */
  float rec_s, flash;
  float clock, btn_t, last_tap, mt0, lt0, help_t; /* seconds: the clock, the SHOW UI button's time left, the last tap, when the stick fingers touched down, the help line's time left */
  int cars, car, watch;    /* how many cars can be followed (0: only one's own), the one followed, a spectator */
  int hud, hud_cam;        /* a spectator's race HUD in place of the controls (freecam_hud), and the camera from before it (+1; 0: none) */
  float car_t;             /* seconds on this car (AUTO FOCUS) */
  int focus_off;           /* ... it was switched off by hand: the message says so */
  float own_view[16], own_pos[3], own_fov, own_near; /* the followed car's own camera, as its last step left it (DRIVEN) */
  float wrote[16];         /* the view written over it */
  char info[80];
  char toast[48];          /* the message in the lines over the bottom row, and the seconds it stays */
  float toast_t;
} F;

static float wrap_pi(float a) {
  while (a > 3.14159265f) a -= 6.28318531f;
  while (a < -3.14159265f) a += 6.28318531f;
  return a;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float ease(float dt, float k) { return 1.0f - expf(-dt * k); } /* how much of the way in dt, at k a second */
static void say(const char *s) { snprintf(F.toast, sizeof F.toast, "%s", s), F.toast_t = 1.6f; }
void freecam_note(const char *s) { say(s); }
void freecam_road(fc_road_fn f) { road_fn = f; }
static float shape(float v) { /* the dead zone, then a curve for fine control near the middle */
  float a = fabsf(v);
  if (a < 0.12f) return 0.0f;
  a = (a - 0.12f) / 0.88f;
  return (v < 0 ? -1.0f : 1.0f) * a * (0.35f + 0.65f * a);
}
static int cam_now(void) { return F.mode == M_DIRECTOR ? F.shot : F.mode; } /* (DIRECTOR's: the camera it has on) */
static int held_scene(void) { return F.replay ? !F.playing : !F.moving; }
static void from(int src) { /* an input of the keyboard (0), a pad (1) or a finger (2): its help and its keys on the buttons */
  if (F.src != src) F.src = src, F.help_t = HELP_S;
}

int freecam_active(void) { return F.active; }
int freecam_car(void) { return F.active ? F.car : 0; }
int freecam_hud(void) { return F.active && F.hud && !F.hidden; }
int freecam_driven(void) { return F.active && !F.replay && cam_now() == M_DRIVEN; }
const float *freecam_own_view(void) { return F.active && !F.replay ? F.own_view : NULL; }
void freecam_info(const char *s) { snprintf(F.info, sizeof F.info, "%s", s); }
int freecam_take_capture(void) {
  int r = F.cap_req;
  F.cap_req = 0;
  return r;
}
void freecam_capture_state(int rec, float secs) { F.rec = rec, F.rec_s = secs; }
void freecam_flash(void) { F.flash = 0.18f; }
int freecam_cpu_diff(void) { return cpu_diff; }
int freecam_frozen(void) { return F.active && (F.replay || !F.moving); }
int freecam_auto(void) { return F.active && F.moving && F.allow_auto ? F.auto_mode : FC_AUTO_OFF; }
int freecam_take_exit(void) {
  int r = F.exit_req;
  F.exit_req = 0;
  return r;
}
void freecam_request_exit(void) { if (F.active) F.exit_req = 1; }
void freecam_prefs(int *v, int set) {
  if (set) sticks_real = v[0] != 0, handheld = v[1] >= 0 && v[1] < 3 ? v[1] : 0, invert = v[2] & 3, showcase_name = v[3] != 0, through = v[4] >= 0 ? v[4] : through, focus = v[5] > 0 && v[5] < BIG_FOCUS_COUNT ? v[5] : 0, race_hud = v[6] == 1; /* (-1: a line from before it) */
  else v[0] = sticks_real, v[1] = handheld, v[2] = invert, v[3] = showcase_name, v[4] = through, v[5] = focus, v[6] = race_hud;
}
void freecam_test(int mode, int moving, int hidden, int auto_mode) {
  if (!F.active) return;
  if (mode > 0 && mode < M_COUNT) F.mode_req = 1 + mode;
  F.moving = moving != 0, F.hidden = hidden != 0;
  if (auto_mode > 0 && auto_mode < 3 && F.allow_auto) F.auto_mode = auto_mode;
}

void freecam_begin(const car_state *c, int allow_auto, int first_src) {
  memset(&F, 0, sizeof F);
  F.active = 1;
  F.speed = 1;
  F.allow_auto = allow_auto;
  F.src = first_src;
  F.held = -1;
  F.last_tap = -9.0f;
  F.help_t = HELP_S;
  F.path_len = 1;
  F.snap = 1, F.arm = 1.0f;
  F.te[1] = NOWHERE, F.tside = 1.0f;
  F.view_saved = c->view, F.mirror_saved = c->mirror;
  memcpy(F.pos, c->cam_pos, sizeof F.pos);
  /* the view matrix's third row is -forward */
  const float fx = -c->cam_view[2], fy = -c->cam_view[6], fz = -c->cam_view[10];
  F.yaw = atan2f(fx, fz);
  F.pitch = asinf(clampf(fy, -1.0f, 1.0f));
  F.fov = F.fov0 = clampf(c->cam_fov > 0.1f ? c->cam_fov : 1.0f, FOV_MIN, FOV_MAX);
  F.th = 8.0f;
  F.dist = 48.0f;
  F.cp[0] = c->body[12], F.cp[1] = c->body[13], F.cp[2] = c->body[14];
  F.cyaw = atan2f(c->body[8], c->body[10]);
  say("FREE CAM");
}

void freecam_begin_replay(const car_state *c, float length, int first_src) {
  freecam_begin(c, 0, first_src);
  F.replay = 1, F.playing = 1, F.rspeed = 1, F.rlen = length;
  F.mode = M_DRIVEN;
  say("REPLAY");
}
float freecam_replay_t(void) { return F.rt; }
void freecam_replay_seek(float t) {
  if (F.active && F.replay) F.rt = clampf(t, 0.0f, F.rlen), F.playing = 0;
}
int freecam_replay_active(void) { return F.active && F.replay; }

void freecam_end(car_state *c) {
  if (!F.active) return;
  c->view = F.view_saved, c->mirror = F.mirror_saved;
  F.active = 0;
  F.keys = F.pad = 0;
}

void freecam_cars(int n, int watch) {
  F.cars = n, F.watch = watch;
  if (!watch) return;
  F.moving = 1, F.mode = M_FOLLOW;
  F.loc[0] = 0.0f, F.loc[1] = 18.0f, F.loc[2] = -45.0f, F.pitch = -0.25f; /* (reset_view's) */
  if (race_hud) F.hud = 1, F.hud_cam = 1 + M_FOLLOW, F.mode = M_DRIVEN;
  say("SPECTATE");
}

/* ---- the cameras' frames, entered from the pose the last one left ---- */
static void car_frame(const car_state *c, float *cp, float *yaw) {
  cp[0] = c->body[12], cp[1] = c->body[13], cp[2] = c->body[14];
  *yaw = atan2f(c->body[8], c->body[10]);
}
static void aim(const float *eye, const float *at, float *yaw, float *pitch) {
  const float d[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
  *yaw = atan2f(d[0], d[2]), *pitch = atan2f(d[1], sqrtf(d[0] * d[0] + d[2] * d[2]));
}
static void by_the_road(const car_state *c, float secs, float *e);
/* what a camera starts with; from its own place (own 1: RESET, DIRECTOR's shots), or where it can from the picture as it is */
static void place(int m, const car_state *c, int own) {
  float cp[3], yc;
  car_frame(c, cp, &yc);
  F.vel[0] = F.vel[1] = F.vel[2] = 0.0f;
  F.oy = F.op = F.mo[0] = F.mo[1] = F.mo[2] = 0.0f, F.rroll = 0.0f;
  if (own) F.roll = 0.0f;
  switch (m) {
  case M_FREE: case M_DRONE: case M_FPV: case M_PATH:
    if (own) {
      F.pos[0] = cp[0] - sinf(yc) * 45.0f, F.pos[1] = cp[1] + 18.0f, F.pos[2] = cp[2] - cosf(yc) * 45.0f;
      F.yaw = yc, F.pitch = -0.25f;
    }
    F.hd = F.yaw, F.gp = F.pitch, F.dive = 0.0f;
    F.yr = F.pr = F.pend[0] = F.pend[1] = F.lean[0] = F.lean[1] = F.lean1[0] = F.lean1[1] = F.bank = F.bank1 = F.thr = 0.0f;
    if (m == M_DRONE || m == M_FPV) F.roll = 0.0f; /* (they level themselves) */
    if (m == M_PATH) F.path_fly = 1, F.path_on = 0;
    break;
  case M_ORBIT:
    if (own) F.az = yc + 3.14159265f, F.el = 0.35f, F.dist = 48.0f, F.th = 8.0f;
    else {
      const float d[3] = { F.pos[0] - cp[0], F.pos[1] - (cp[1] + F.th), F.pos[2] - cp[2] };
      F.dist = clampf(sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), 12.0f, 1e6f);
      F.el = asinf(clampf(d[1] / F.dist, -1.0f, 1.0f)), F.dist = fminf(F.dist, 250.0f); /* (from a drone far off: nearer) */
      F.az = atan2f(d[0], d[2]);
    }
    break;
  case M_FOLLOW:
    if (own) F.loc[0] = 0.0f, F.loc[1] = 18.0f, F.loc[2] = -45.0f, F.ryaw = 0.0f, F.pitch = -0.25f;
    else {
      const float d[3] = { F.pos[0] - cp[0], F.pos[1] - cp[1], F.pos[2] - cp[2] }, sy = sinf(yc), cy = cosf(yc);
      F.loc[0] = d[0] * -cy + d[2] * sy; /* along the car's right (the view's x axis: forward x up) */
      F.loc[1] = d[1];
      F.loc[2] = d[0] * sy + d[2] * cy;
      F.ryaw = wrap_pi(F.yaw - yc);
    }
    break;
  case M_CHASE: F.cang = SIDE[F.side].ang, F.cdist = SIDE[F.side].dist, F.cup = SIDE[F.side].up, F.snap = 1; break;
  case M_HELI: F.haz = 0.5f, F.hdist = HELI_BACK, F.hup = HELI_UP, F.snap = 1; break;
  case M_TRIPOD:
    memcpy(F.tp, F.pos, sizeof F.tp);
    if (own) by_the_road(c, 2.0f, F.tp); /* (by the road the car is about to take) */
    F.snap = 1;
    break;
  case M_TRACK: F.te[1] = NOWHERE; break; /* (put by the road at the next picture) */
  case M_DIRECTOR: F.shot_k = -1; break;
  case M_SHOWCASE: F.sc_t = 0.0f, F.sc_k = -1, F.snap = 1; break;
  }
}
static void set_lens(int was, int m) { /* (a lens of its own stays with its camera) */
  if (CAM[m].lens > 0.0f) F.fov = CAM[m].lens;
  else if (CAM[was].lens > 0.0f || was == M_DRIVEN) F.fov = F.fov0; /* (DRIVEN's is the car's own: a close-up, at times) */
}
static void enter_mode(int m, const car_state *c) {
  set_lens(cam_now(), m);
  if (m == M_DIRECTOR) F.shot = M_FOLLOW, F.dir_t = 0.0f;
  F.mode = m;
  place(m, c, 0);
  F.help_t = HELP_S;
  char s[32];
  snprintf(s, sizeof s, "CAMERA: %s", CAM[m].name);
  say(s);
}
static void reset_view(const car_state *c) {
  if (F.mode < M_DRIVEN || F.mode > M_TRACK) F.fov = CAM[F.mode].lens > 0.0f ? CAM[F.mode].lens : F.fov0;
  place(F.mode, c, 1);
  say("CAMERA RESET");
}

void freecam_switch(car_state *from_car, const car_state *to) {
  from_car->view = F.view_saved, from_car->mirror = F.mirror_saved;
  memcpy(from_car->cam_view, F.own_view, sizeof F.own_view), memcpy(from_car->cam_pos, F.own_pos, sizeof F.own_pos), from_car->cam_fov = F.own_fov, from_car->cam_near = F.own_near;
  F.view_saved = to->view, F.mirror_saved = to->mirror;
  if (F.mode == M_FREE || F.mode == M_DRONE || F.mode == M_FPV || F.mode == M_TRIPOD) place(F.mode, to, 1); /* (these stand or fly on their own: to the new car; the others hang on the car anyway) */
  F.te[1] = NOWHERE, F.snap = 1;
  char s[32];
  snprintf(s, sizeof s, F.focus_off ? "CAR: %dP, AUTO FOCUS OFF" : "CAR: %dP", F.car + 1), F.focus_off = 0;
  say(s);
}

/* ---- the camera path: places in the world with a smooth curve through them ---- */
static void path_eval(const float *t, int n, float u, float out[7]) { /* at u on the points' times t (rising) */
  float yaw[PATH_PTS];
  for (int i = 0; i < n; ++i) yaw[i] = i ? yaw[i - 1] + wrap_pi(F.pt[i].v[3] - yaw[i - 1]) : F.pt[0].v[3]; /* (the short way round) */
  int s = 0;
  u = clampf(u, t[0], t[n - 1]);
  while (s < n - 2 && u > t[s + 1]) ++s;
  const float h = t[s + 1] - t[s], x = (u - t[s]) / h, x2 = x * x, x3 = x2 * x;
#define V(i, k) ((k) == 3 ? yaw[i] : F.pt[i].v[k])
  for (int k = 0; k < 7; ++k) {
    float m[2] = { 0.0f, 0.0f }; /* the slopes at its two ends: the neighbours', none at the path's own ends (a soft start and stop) */
    for (int e = 0; e < 2; ++e) {
      const int i = s + e;
      if (i == 0 || i == n - 1) continue;
      const float h0 = t[i] - t[i - 1], h1 = t[i + 1] - t[i];
      m[e] = ((V(i, k) - V(i - 1, k)) / h0 * h1 + (V(i + 1, k) - V(i, k)) / h1 * h0) / (h0 + h1);
    }
    out[k] = (2 * x3 - 3 * x2 + 1) * V(s, k) + (x3 - 2 * x2 + x) * h * m[0] + (3 * x2 - 2 * x3) * V(s + 1, k) + (x3 - x2) * h * m[1];
  }
#undef V
}
static void path_times(float *t) { /* a scene's: 0 to 1, by the way between them (a turn counts too) */
  t[0] = 0.0f;
  for (int i = 1; i < F.npt; ++i) {
    const float *a = F.pt[i - 1].v, *b = F.pt[i].v, d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    t[i] = t[i - 1] + 1.0f + sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 40.0f * (fabsf(wrap_pi(b[3] - a[3])) + fabsf(b[4] - a[4]));
  }
  for (int i = 1; i < F.npt; ++i) t[i] /= t[F.npt - 1];
}
static int path_runs(void) { return F.mode == M_PATH && F.npt >= 2 && (F.replay ? !F.path_fly : F.path_on); }
static void path_add(void) {
  int i = F.npt;
  if (F.replay) {
    for (i = 0; i < F.npt && F.pt[i].t < F.rt - 0.15f; ++i) {}
    if (i < F.npt && F.pt[i].t <= F.rt + 0.15f) goto put; /* (one is there: this instead) */
  }
  if (F.npt == PATH_PTS) {
    say("THE PATH IS FULL");
    return;
  }
  memmove(&F.pt[i + 1], &F.pt[i], (size_t)(F.npt - i) * sizeof F.pt[0]);
  F.npt++;
put:
  F.pt[i] = (path_pt){ { F.pos[0], F.pos[1], F.pos[2], F.yaw, F.pitch, F.roll, F.fov }, F.rt };
  char s[32];
  snprintf(s, sizeof s, "POINT %d OF THE PATH", i + 1);
  say(s);
}
static void path_play(void) {
  if (F.npt < 2) say("ADD TWO POINTS FIRST");
  else F.path_on = !F.path_on, F.path_t = 0.0f, say(F.path_on ? "PATH RUNNING" : "PATH STOPPED");
}

/* ---- DIRECTOR: shot k's length, camera and variant come from its number alone, so the same moment of a replay always has the same shot ---- */
static unsigned mix(unsigned x) {
  x = (x ^ 61u) ^ (x >> 16), x *= 9u, x ^= x >> 4, x *= 0x27d4eb2du;
  return x ^ (x >> 15);
}
static int director_shot(float t, int *cam, unsigned *variant) {
  static const int SHOTS[] = { M_FOLLOW, M_TRACK, M_MOUNT, M_CHASE, M_HELI, M_ORBIT, M_DRIVEN };
  enum { N = sizeof SHOTS / sizeof *SHOTS };
  int last = -1;
  for (int k = 0;; ++k) {
    const unsigned h = mix((unsigned)k + 77u);
    int p = (int)(h % N);
    if (p == last) p = (p + 1) % N;
    last = p;
    t -= DIR_MIN + DIR_MORE * (float)((h >> 8) & 255u) / 255.0f;
    if (t < 0.0f || k > 4000) {
      *cam = SHOTS[p], *variant = h >> 16;
      return k;
    }
  }
}
static void director_step(const car_state *c, float dt) {
  if (!held_scene()) F.dir_t += dt;
  int cam;
  unsigned v;
  const int k = director_shot(F.replay ? F.rt : F.dir_t, &cam, &v);
  if (k == F.shot_k) {
    if (cam == M_ORBIT && !held_scene()) F.az += 0.25f * dt;
    return;
  }
  F.shot_k = k;
  set_lens(F.shot, cam);
  F.shot = cam, F.spot = (int)(v % SP_COUNT), F.side = (int)(v % 4), F.tside = v & 8 ? 1.0f : -1.0f;
  place(cam, c, 1);
  F.snap = 1;
}

/* ---- the controls ---- */
static void next_car(int d) { /* (by hand: AUTO FOCUS goes on from there, or, as the first or last car is not the one wanted, is off) */
  F.car = (F.car + d + F.cars) % F.cars, F.car_t = 0.0f;
  if (focus == BIG_FOCUS_FIRST || focus == BIG_FOCUS_LAST) focus = BIG_FOCUS_OFF, F.focus_off = 1;
}
void freecam_focus(float dt, const int *place, const unsigned char *over) {
  static unsigned rng = 20231u;
  if (!F.active || F.replay || !F.moving || F.cars < 2 || !focus) return;
  F.car_t += dt;
  const int car = big_focus(focus, F.car, F.cars, place, over, F.car_t, &rng);
  if (car != F.car) F.car = car, F.car_t = 0.0f;
}
static void cycle_auto(int d) {
  if (F.replay) { /* (a replay's speed) */
    F.rspeed = (F.rspeed + d + 3) % 3;
    char s[32];
    snprintf(s, sizeof s, "REPLAY SPEED: %s", RSPEED_NAME[F.rspeed]);
    say(s);
    return;
  }
  if (!F.allow_auto) {
    say("AUTO NEEDS A STOCK ROAD");
    return;
  }
  F.auto_mode = (F.auto_mode + d + 3) % 3;
  if (F.auto_mode && !F.moving) F.moving = 1, say(F.auto_mode == FC_AUTO_PILOT ? "AUTO: PILOT (SCENE MOVING)" : "AUTO: CPU (SCENE MOVING)");
  else {
    char s[32];
    snprintf(s, sizeof s, "AUTO: %s", AUTO_NAME[F.auto_mode]);
    say(s);
  }
}
static void toggle_scene(void) {
  if (F.replay) {
    if (!F.playing && F.rt >= F.rlen - 0.01f) F.rt = 0.0f; /* (play at the end: again from the start) */
    F.playing = !F.playing;
    say(F.playing ? "PLAYING" : "PAUSED");
    return;
  }
  F.moving = !F.moving;
  say(F.moving ? "SCENE MOVING" : "SCENE FROZEN");
}
static void from_start(void) { F.rt = 0.0f, F.playing = 1, say("FROM THE START"); }
static void set_speed(int v) { F.speed = v < 0 ? 0 : v > 2 ? 2 : v, say(SPEED_NAME[F.speed]); }
static void set_hidden(int on) {
  F.hidden = on, F.btn_t = 0.0f, F.row = F.set = 0;
  if (on) say("TAP TWICE TO SHOW UI");
}
/* a spectator's race HUD, with the car's own camera; back to the controls: the camera from before, unless another was chosen meanwhile */
static void set_hud(int on) {
  if (!F.watch || on == F.hud) return;
  F.hud = race_hud = on, F.hidden = F.row = F.set = 0;
  if (on) F.hud_cam = F.mode == M_DRIVEN ? 0 : 1 + F.mode, F.mode_req = 1 + M_DRIVEN;
  else if (F.hud_cam && F.mode == M_DRIVEN) F.mode_req = F.hud_cam;
}
static void set_open(void) { set_hud(0), F.set = !F.set, F.row = 0, F.srow = 0, F.hidden = 0; }
/* the camera's own button: MOUNT's place, CHASE CAR's side, the tripod to the car, a point of the path */
static void action(void) {
  char s[32];
  switch (F.mode) {
  case M_MOUNT:
    F.spot = (F.spot + 1) % SP_COUNT, F.mo[0] = F.mo[1] = F.mo[2] = F.oy = F.op = 0.0f;
    snprintf(s, sizeof s, "MOUNT: %s", SPOT[F.spot].name), say(s);
    break;
  case M_CHASE:
    F.side = (F.side + 1) % 4, F.oy = F.op = 0.0f; /* (it drives there: freecam_apply eases it) */
    F.cang = SIDE[F.side].ang, F.cdist = SIDE[F.side].dist, F.cup = SIDE[F.side].up;
    if (held_scene()) F.pn = 0; /* (nobody drives now) */
    snprintf(s, sizeof s, "CHASE CAR: %s", SIDE[F.side].name), say(s);
    break;
  case M_TRIPOD: F.reset_req = 1; break;
  case M_PATH: path_add(); break;
  default: say("NOTHING TO SET HERE"); break;
  }
}
static int order_of(int m) {
  for (int i = 0; i < M_COUNT; ++i)
    if (ORDER[i] == m) return i;
  return 0;
}
static int next_mode(int m, int d) { return ORDER[(order_of(m) + d + M_COUNT) % M_COUNT]; }
static int next_group(int m, int d) { /* the first camera of the next group */
  const int g = (CAM[m].group + d + G_COUNT) % G_COUNT;
  for (int i = 0; i < M_COUNT; ++i)
    if (CAM[ORDER[i]].group == g) return ORDER[i];
  return M_FREE;
}

/* ---- SETTINGS: what is seldom changed ---- */
enum { R_START, R_SPEED, R_AUTO, R_CPU, R_PLAY, R_LEN, R_DEL, R_CLEAR, R_WALLS, R_STICKS, R_INVERT, R_HAND, R_NAME, R_LEVEL, R_FOCUS, R_COUNT };
#define WALLED (1 << M_FREE | 1 << M_DRONE | 1 << M_FPV | 1 << M_PATH | 1 << M_ORBIT | 1 << M_FOLLOW | 1 << M_CHASE | 1 << M_HELI | 1 << M_TRIPOD) /* COLLISION is offered with these */
static int solid(void) { return F.mode == M_DIRECTOR || !(through >> F.mode & 1); } /* (DIRECTOR has to show the car, and cuts anyway) */
static int speed_in_set(void) { return F.replay || F.cars > 1; } /* (the left column is full there) */
static int set_rows(int r[R_COUNT]) {
  int n = 0;
  if (F.replay) r[n++] = R_START;
  if (speed_in_set()) r[n++] = R_SPEED;
  if (!F.replay && !F.watch && F.allow_auto) r[n++] = R_AUTO, r[n++] = R_CPU;
  if (!F.replay && F.cars > 1) r[n++] = R_FOCUS;
  if (F.mode == M_PATH) {
    if (!F.replay) r[n++] = R_PLAY, r[n++] = R_LEN;
    r[n++] = R_DEL, r[n++] = R_CLEAR;
  }
  if (F.mode == M_SHOWCASE) r[n++] = R_NAME;
  if (WALLED >> F.mode & 1) r[n++] = R_WALLS;
  r[n++] = R_STICKS, r[n++] = R_INVERT, r[n++] = R_HAND, r[n++] = R_LEVEL;
  return n;
}
static int row_acts(int id) { return id == R_START || id == R_PLAY || id == R_DEL || id == R_CLEAR || id == R_LEVEL; } /* (a button, not a value) */
static void row_change(int id, int d) {
  switch (id) {
  case R_START: from_start(); break;
  case R_SPEED: F.speed = (F.speed + d + 3) % 3; break;
  case R_AUTO: cycle_auto(d); break;
  case R_CPU: cpu_diff = (cpu_diff + d + 5) % 5; break;
  case R_PLAY: path_play(); break;
  case R_LEN: F.path_len = (F.path_len + d + 4) % 4; break;
  case R_DEL: if (F.npt) F.npt--, F.path_on = 0, F.path_fly = 1, say("LAST POINT DELETED"); break;
  case R_CLEAR: F.npt = 0, F.path_on = 0, F.path_fly = 1, say("PATH CLEARED"); break;
  case R_WALLS: through ^= 1 << F.mode; break;
  case R_STICKS: sticks_real = !sticks_real, F.help_t = HELP_S; break;
  case R_INVERT: invert = (invert + d + 4) % 4; break;
  case R_HAND: handheld = (handheld + d + 3) % 3; break;
  case R_NAME: showcase_name = !showcase_name; break;
  case R_LEVEL: F.roll = 0.0f; break;
  case R_FOCUS: focus = (focus + d + BIG_FOCUS_COUNT) % BIG_FOCUS_COUNT; break;
  }
}
static void set_move(int dx, int dy) {
  int r[R_COUNT];
  const int n = set_rows(r);
  F.srow = (F.srow + dy + n) % n;
  if (dx && !row_acts(r[F.srow])) row_change(r[F.srow], dx);
}
static void set_ok(void) {
  int r[R_COUNT];
  const int n = set_rows(r);
  row_change(r[F.srow < n ? F.srow : 0], 1);
}

void freecam_button(int bp, int down) {
  if (!F.active) return;
  from(1);
  unsigned bit = 0;
  switch (bp) {
  case BP_LB: bit = PAD_LB; break;
  case BP_RB: bit = PAD_RB; break;
  case BP_LT: bit = PAD_LT; break;
  case BP_RT: bit = PAD_RT; break;
  case BP_DLEFT: bit = PAD_DL; break;
  case BP_DRIGHT: bit = PAD_DR; break;
  case BP_LSTICK: bit = PAD_L3; break;
  }
  if (down && (F.row || F.set)) { /* the open row or list has the D-pad, A and B */
    const int dx = bp == BP_DRIGHT ? 1 : bp == BP_DLEFT ? -1 : 0, dy = bp == BP_DDOWN ? 1 : bp == BP_DUP ? -1 : 0;
    if (dx || dy) {
      if (F.set) set_move(dx, dy);
      else F.sel = dx ? next_mode(F.sel, dx) : next_group(F.sel, dy), F.row = 1 + CAM[F.sel].group;
      return;
    }
    if (bp == BP_A) {
      if (F.set) set_ok();
      else F.mode_req = 1 + F.sel, F.row = 0;
      return;
    }
    if (bp == BP_B) {
      F.row = F.set = 0;
      return;
    }
  }
  if (down && (bit & (PAD_DL | PAD_DR)) && F.cars > 1 && !(F.pad & PAD_L3)) { /* (with L3 held they roll, as they do alone) */
    next_car(bit == PAD_DR ? 1 : -1);
    return;
  }
  if (bit) {
    if (down && (F.pad & bit)) return; /* (a held trigger's axis says so again and again) */
    if (down) F.pad |= bit;
    else F.pad &= ~bit;
    if (down && (bit & (PAD_LB | PAD_RB)) && (F.pad & (PAD_LB | PAD_RB)) == (PAD_LB | PAD_RB)) set_open(); /* (both zoom bumpers: they cancel, so the chord only opens SETTINGS) */
    if (down && (bit & (PAD_LT | PAD_RT)) && (F.pad & (PAD_LT | PAD_RT)) == (PAD_LT | PAD_RT)) action(); /* (down and up at once: the same) */
    return;
  }
  if (!down) return;
  switch (bp) {
  case BP_A: toggle_scene(); break;
  case BP_X:
    set_hud(0);
    F.row = F.row ? 0 : 1 + CAM[F.mode].group, F.sel = F.mode, F.set = 0;
    if (F.hidden) set_hidden(0), F.row = 1 + CAM[F.mode].group;
    break;
  case BP_Y: set_hidden(!F.hidden); break;
  case BP_B: F.exit_req = 1; break;
  case BP_START: F.cap_req |= 1; break;
  case BP_BACK: F.cap_req |= 2; break;
  case BP_RSTICK: F.reset_req = 1; break;
  case BP_DUP: case BP_DDOWN: {
    if (F.watch) {
      set_hud(!F.hud);
      break;
    }
    const int d = bp == BP_DUP ? 1 : -1;
    if (!F.replay) set_speed(F.speed + d);
    else if (F.rspeed + d >= 0 && F.rspeed + d < 3) cycle_auto(d);
    break;
  }
  }
}

void freecam_next_car(void) { if (F.active && F.cars > 1) next_car(1); }

void freecam_key(int k, int down) {
  if (!F.active || k < 0 || k >= FC_K_COUNT) return;
  from(0);
  if (F.set && down) { /* the open list has the arrows */
    if (k == FC_K_LOOK_L || k == FC_K_LOOK_R || k == FC_K_LOOK_U || k == FC_K_LOOK_D) {
      set_move((k == FC_K_LOOK_R) - (k == FC_K_LOOK_L), (k == FC_K_LOOK_D) - (k == FC_K_LOOK_U));
      return;
    }
    if (k == FC_K_OK) {
      set_ok();
      return;
    }
  }
  if (F.cars > 1 && (k == FC_K_SCRUB_BACK || k == FC_K_SCRUB_FWD)) {
    if (down) next_car(k == FC_K_SCRUB_FWD ? 1 : -1);
    return;
  }
  static const int HELD[] = { FC_K_FWD, FC_K_BACK, FC_K_LEFT, FC_K_RIGHT, FC_K_UP, FC_K_DOWN, FC_K_LOOK_L, FC_K_LOOK_R, FC_K_LOOK_U, FC_K_LOOK_D,
                              FC_K_FAST, FC_K_ROLL_L, FC_K_ROLL_R, FC_K_ZOOM_IN, FC_K_ZOOM_OUT, FC_K_SCRUB_BACK, FC_K_SCRUB_FWD };
  for (unsigned i = 0; i < sizeof HELD / sizeof *HELD; ++i)
    if (HELD[i] == k) {
      if (down) F.keys |= 1u << k;
      else F.keys &= ~(1u << k);
      return;
    }
  if (!down) return;
  switch (k) {
  case FC_K_MODE: F.mode_req = 1 + next_mode(F.mode_req ? F.mode_req - 1 : F.mode, 1); break; /* (+1: 0 means none) */
  case FC_K_GROUP: F.mode_req = 1 + next_group(F.mode_req ? F.mode_req - 1 : F.mode, 1); break;
  case FC_K_SCENE: toggle_scene(); break;
  case FC_K_AUTO: if (F.watch) set_hud(!F.hud); else cycle_auto(1); break;
  case FC_K_HIDE: set_hidden(!F.hidden); break;
  case FC_K_RESET: F.reset_req = 1; break;
  case FC_K_EXIT: F.exit_req = 1; break;
  case FC_K_START: if (F.replay) from_start(); break;
  case FC_K_PHOTO: F.cap_req |= 1; break;
  case FC_K_REC: F.cap_req |= 2; break;
  case FC_K_SETTINGS: set_open(); break;
  case FC_K_ACTION: action(); break;
  }
}

void freecam_mouse(float dx, float dy, float wheel) {
  if (!F.active) return;
  from(0);
  F.mdx += dx, F.mdy += dy, F.wheel += wheel;
}

/* ---- the screen's parts, drawn and tapped from one layout. In 1024 x 768 points, past them to the screen's sides (hud_ui_edge) ---- */
enum { I_EXIT, I_SET, I_HIDE, I_GROUP, I_CAM = I_GROUP + G_COUNT, I_NCAR = I_CAM + M_COUNT, I_PCAR, I_CNAME, I_HUD, I_SCENE, I_AUTO, I_SPEED, I_START, I_ACT, I_ZOUT, I_ZOOM, I_ZIN, I_LEVEL, I_RESET,
       I_UP, I_DOWN, I_TILTL, I_TILTR, I_PHOTO, I_REC, I_ROW, I_COUNT = I_ROW + R_COUNT };
enum { K_BTN, K_GROUP, K_CAM, K_COL, K_ZOOM, K_ARROW, K_ROUND, K_ROW }; /* how it is drawn; those of K_GROUP, K_CAM, K_COL and K_ZOOM share a box */
typedef struct { int id, kind, on, icon; float x, y, w, h; const char *key, *cap; char label[24]; } item;

#define EDGE 24.0f /* from the screen's four sides, and from one part to the next */
#define GAP 10.0f
static struct { float l, r, h, px, bot; } U; /* the screen's sides, a button's height, its letters, the bottom row's top */
static void ui_size(void) {
  const float e = hud_ui_edge();
  U.l = EDGE - e, U.r = 1024.0f - EDGE + e;
  U.h = F.src == 2 ? 56.0f : 40.0f, U.px = F.src == 2 ? 2.7f : 2.4f; /* (a finger's are larger) */
  U.bot = 768.0f - EDGE - U.h;
}
#define COL_PAD 8.0f /* the left column's box round its buttons, and a caption's height over each */
#define COL_CAP 18.0f
static float col_w(void) { return F.src == 2 ? 148.0f : 200.0f; }
static const char *key_name(const char *kb, const char *pad) { return F.src == 0 ? kb : F.src == 1 ? pad : NULL; }
/* the pad's buttons by their names on it (freecam_pad). A Joy-Con held sideways has no names that fit both: its four buttons are a picture of them with one lit (the
 * characters 1 to 4: the right, lower, upper and left one), and it has no L, R, second stick or stick press. */
enum { PK_LBRB = BP_LT + 1, PK_LTRT, PK_COUNT };
static const char *const PAD_KEY[FC_PAD_COUNT][PK_COUNT] = {
  [FC_PAD_XBOX] = { [BP_A] = "A", [BP_B] = "B", [BP_X] = "X", [BP_Y] = "Y", [BP_BACK] = "SELECT", [BP_START] = "START", [BP_LSTICK] = "L3", [BP_RSTICK] = "R3",
                    [BP_LB] = "LB", [BP_RB] = "RB", [BP_LT] = "LT", [BP_RT] = "RT", [PK_LBRB] = "LB+RB", [PK_LTRT] = "LT+RT" },
  [FC_PAD_SWITCH] = { [BP_A] = "A", [BP_B] = "B", [BP_X] = "X", [BP_Y] = "Y", [BP_BACK] = "-", [BP_START] = "+", [BP_LSTICK] = "PRESS L STICK", [BP_RSTICK] = "R STICK",
                      [BP_LB] = "L", [BP_RB] = "R", [BP_LT] = "ZL", [BP_RT] = "ZR", [PK_LBRB] = "L+R", [PK_LTRT] = "ZL+ZR" },
  [FC_PAD_JOYCON_L] = { [BP_A] = "\1", [BP_B] = "\2", [BP_X] = "\3", [BP_Y] = "\4", [BP_BACK] = "STICK", [BP_START] = "-", [BP_LT] = "SL", [BP_RT] = "SR", [PK_LTRT] = "SL+SR" },
  [FC_PAD_JOYCON_R] = { [BP_A] = "\1", [BP_B] = "\2", [BP_X] = "\3", [BP_Y] = "\4", [BP_BACK] = "STICK", [BP_START] = "+", [BP_LT] = "SL", [BP_RT] = "SR", [PK_LTRT] = "SL+SR" },
};
static int pad_kind;
void freecam_pad(int kind) { pad_kind = kind; }
static const char *pk(int key) { return PAD_KEY[pad_kind][key]; }
#define KEY_PX 1.7f
#define DOTS_W 28.0f
static float key_w(const char *k) { return !k ? 0.0f : *k <= 4 ? DOTS_W : hud_ui_text_width(k, KEY_PX) + 12.0f; }
static float btn_w(const char *widest, const char *key) { return hud_ui_text_width(widest, U.px) + 32.0f + (key ? key_w(key) + 8.0f : 0.0f); }
#define BOX 4.0f /* a strip's border past its first and last button: the lit one is not on it */
static item *add(item *it, int *n, int id, int kind, float x, float y, float w, const char *label, const char *key, int on) {
  item *q = &it[(*n)++];
  *q = (item){ .id = id, .kind = kind, .on = on, .x = x, .y = y, .w = w, .h = U.h, .key = key };
  snprintf(q->label, sizeof q->label, "%s", label);
  return q;
}
/* the groups' strip, or an open group's cameras: in the middle of the room between two sides, its letters smaller where it is tight */
static void strip(item *it, int *n, int kind, int group, float y, float lo, float hi) {
  const int cams = kind == K_CAM, sel = F.src == 1 && F.row ? F.sel : F.mode;
  const char *key = cams ? NULL : key_name("F", pk(BP_X));
  float w[M_COUNT], all, px = U.px, pad = 14.0f;
  int id[M_COUNT], k = 0;
  for (int i = 0; i < M_COUNT; ++i)
    if (cams ? CAM[ORDER[i]].group == group : i < G_COUNT) id[k++] = cams ? ORDER[i] : i;
  for (;; px -= 0.1f, pad -= 0.7f) {
    all = key ? key_w(key) + 14.0f : 0.0f;
    for (int i = 0; i < k; ++i) {
      w[i] = hud_ui_text_width(cams ? CAM[id[i]].name : GROUP_NAME[id[i]], px);
      if (!cams) /* (the lit one has its camera's name: room for the longest, so that nothing moves) */
        for (int m = 0; m < M_COUNT; ++m)
          if (CAM[m].group == id[i]) w[i] = fmaxf(w[i], hud_ui_text_width(CAM[m].name, px));
      w[i] += 2.0f * pad, all += w[i];
    }
    if (all <= hi - lo || px < 1.7f) break;
  }
  float x = clampf(512.0f, lo + 0.5f * all, fmaxf(hi - 0.5f * all, lo + 0.5f * all)) - 0.5f * all;
  for (int i = 0; i < k; ++i) {
    const float kw = !i && key ? key_w(key) + 14.0f : 0.0f;
    const int on = cams ? sel == id[i] : CAM[F.mode].group == id[i];
    item *q = add(it, n, (cams ? I_CAM : I_GROUP) + id[i], kind, x, y, w[i] + kw, cams ? CAM[id[i]].name : on ? CAM[F.mode].name : GROUP_NAME[id[i]], i ? NULL : key, on);
    q->icon = F.row == 1 + id[i] && !cams; /* (its row is open) */
    x += w[i] + kw;
  }
}
static int layout(item *it) {
  static const char *const CAR_NAME[12] = { "1P", "2P", "3P", "4P", "5P", "6P", "7P", "8P", "9P", "10P", "11P", "12P" };
  int n = 0;
  ui_size();
  const float top = EDGE, under = top + U.h + GAP;
  const char *kx = key_name("TAB", pk(BP_B)), *kh = key_name("H", pk(BP_Y)), *ks = key_name("O", pk(PK_LBRB)), *ex = F.watch ? "PAUSE" : "EXIT";
  if (F.hud) { /* the race's own HUD has the screen: one row between its shift gate and its dials */
    char who[16];
    snprintf(who, sizeof who, "CPU%d", F.car + 1);
    const char *kl = key_name("[", "<"), *kr = key_name("]", ">"), *kc = key_name("G", "UP");
    const float wp = btn_w(ex, kx), wc = btn_w("CAMERAS", kc), wn = btn_w("CPU12", NULL), wa = F.src == 2 ? U.h + 14.0f : U.h, half = 0.5f * (wp + wc + wn + 2.0f * wa) + 2.0f * GAP;
    float x = fminf(512.0f, U.r - 316.0f - half) - half;
    add(it, &n, I_EXIT, K_BTN, x, U.bot, wp, ex, kx, 0), x += wp + 2.0f * GAP;
    add(it, &n, I_PCAR, K_BTN, x, U.bot, wa, kl ? "" : "<", kl, 0), x += wa;
    add(it, &n, I_CNAME, K_BTN, x, U.bot, wn, who, NULL, 1), x += wn;
    add(it, &n, I_NCAR, K_BTN, x, U.bot, wa, kr ? "" : ">", kr, 0), x += wa + 2.0f * GAP;
    add(it, &n, I_HUD, K_BTN, x, U.bot, wc, "CAMERAS", kc, 0);
    return n;
  }
  const float wx = btn_w(ex, kx), wh = btn_w("HIDE UI", kh), ws = btn_w("SETTINGS", ks);
  /* the open list and row first: they are over the rest */
  if (F.set) {
    int r[R_COUNT];
    const int k = set_rows(r);
    const float w = 500.0f, x = U.r - 150.0f - w, room = U.bot - (F.replay ? 44.0f : 0.0f) - 2.0f * GAP - 32.0f - under, dy = fminf(F.src == 2 ? 52.0f : 42.0f, room / (float)k); /* (a line stays free under it) */
    for (int i = 0; i < k; ++i) {
      static const char *const NAME[R_COUNT] = { "FROM THE START", "MOVE SPEED", "AUTO DRIVE", "CPU LEVEL", "PLAY PATH", "PATH LENGTH", "DELETE LAST POINT", "CLEAR PATH", "COLLISION", "DRONE STICKS", "INVERT STICK", "HANDHELD", "CAR NAME", "LEVEL HORIZON", "AUTO FOCUS" };
      static const char *const LEN[4] = { "5 S", "10 S", "20 S", "30 S" };
      const int id = r[i];
      const char *v = id == R_START ? "START" : id == R_SPEED ? SPEED_NAME[F.speed] : id == R_AUTO ? AUTO_NAME[F.auto_mode] : id == R_CPU ? CPU_NAME[cpu_diff] : id == R_PLAY ? (F.path_on ? "STOP" : "PLAY")
                    : id == R_LEN ? LEN[F.path_len] : id == R_DEL ? "DELETE" : id == R_CLEAR ? "CLEAR" : id == R_WALLS ? (through >> F.mode & 1 ? "OFF" : "ON") : id == R_STICKS ? STICKS_NAME[sticks_real] : id == R_INVERT ? INV_NAME[invert] : id == R_HAND ? HAND_NAME[handheld] : id == R_NAME ? (showcase_name ? "ON" : "OFF") : id == R_FOCUS ? FOCUS_NAME[focus] : "LEVEL";
      item *q = add(it, &n, I_ROW + id, K_ROW, x, under + dy * (float)i, w, v, id == R_START ? key_name("HOME", NULL) : id == R_AUTO ? key_name("G", NULL) : NULL, i == F.srow);
      q->h = dy, q->cap = NAME[id], q->icon = i;
    }
  }
  if (F.row) strip(it, &n, K_CAM, F.row - 1, under, U.l + col_w() + 2.0f * COL_PAD + GAP + BOX, U.r - BOX);
  add(it, &n, I_EXIT, K_BTN, U.l, top, wx, ex, kx, 0);
  add(it, &n, I_HIDE, K_BTN, U.r - wh, top, wh, "HIDE UI", kh, 0);
  add(it, &n, I_SET, K_BTN, U.r - wh - GAP - ws, top, ws, "SETTINGS", ks, F.set);
  strip(it, &n, K_GROUP, 0, top, U.l + wx + GAP + BOX, U.r - wh - ws - 2.0f * GAP - BOX);

  { /* the left column: the scene, and the camera's own button */
    const float w = col_w();
    float y = under + COL_PAD + COL_CAP;
#define COL(id_, cap_, val_, key_, on_) add(it, &n, id_, K_COL, U.l + COL_PAD, y, w, val_, key_, on_)->cap = cap_, y += U.h + COL_CAP + GAP
    if (F.cars > 1) COL(I_NCAR, "CAR", CAR_NAME[F.car % 12], key_name("[ ]", "< >"), 0);
    if (F.replay) {
      COL(I_SCENE, "REPLAY", F.playing ? "PLAYING" : "PAUSED", key_name("SPACE", pk(BP_A)), F.playing);
      COL(I_AUTO, "REPLAY SPEED", RSPEED_NAME[F.rspeed], key_name("G", "UP/DOWN"), 0);
      COL(I_START, "GO TO", "START", key_name("HOME", NULL), 0);
    } else {
      COL(I_SCENE, "SCENE", F.moving ? "MOVING" : "FROZEN", key_name("SPACE", pk(BP_A)), F.moving);
      if (!F.watch && F.allow_auto) COL(I_AUTO, "AUTO DRIVE", AUTO_NAME[F.auto_mode], key_name("G", NULL), F.auto_mode != 0);
      if (F.watch) COL(I_HUD, "VIEW", "RACE HUD", key_name("G", "UP"), 0);
      if (!speed_in_set()) COL(I_SPEED, "MOVE SPEED", SPEED_NAME[F.speed], key_name(NULL, "UP/DOWN"), 0);
    }
    const char *ka = key_name("K", pk(PK_LTRT));
    if (F.mode == M_MOUNT) COL(I_ACT, "PLACE", SPOT[F.spot].name, ka, 0);
    if (F.mode == M_CHASE) COL(I_ACT, "SIDE", SIDE[F.side].name, ka, 0);
    if (F.mode == M_TRIPOD) COL(I_ACT, "TRIPOD", "TO THE CAR", ka, 0);
    if (F.mode == M_PATH) {
      static char cap[24];
      snprintf(cap, sizeof cap, "PATH: %d POINT%s", F.npt, F.npt == 1 ? "" : "S");
      COL(I_ACT, cap, "ADD POINT", ka, 0);
    }
#undef COL
  }
  { /* the lens, LEVEL and RESET */
    const char *km = key_name("-", pk(BP_LB)), *kp = key_name("+", pk(BP_RB)), *kr = key_name("BACKSPACE", pk(BP_RSTICK));
    const float bw = F.src == 2 ? U.h + 6.0f : 26.0f + key_w(km), mid = hud_ui_text_width("ZOOM 0.0X", U.px) + 20.0f, wl = btn_w("LEVEL", NULL), wr = btn_w("RESET", kr);
    float x = 512.0f - 0.5f * (2.0f * bw + mid + wl + wr + 2.0f * GAP + BOX);
    char s[16];
    snprintf(s, sizeof s, "ZOOM %.1fX", (double)(tanf(0.5f * (F.mode == M_TRACK || F.mode == M_SHOWCASE ? CAM[F.mode].lens : F.fov0)) / tanf(0.5f * F.fov))); /* (1X: the race's own lens, or the camera's that zooms by itself; "+" is in on every device) */
    add(it, &n, I_ZOUT, K_ZOOM, x, U.bot, bw, km ? "" : "-", km, F.held == I_ZOUT), x += bw;
    add(it, &n, I_ZOOM, K_ZOOM, x, U.bot, mid, s, NULL, 0), x += mid;
    add(it, &n, I_ZIN, K_ZOOM, x, U.bot, bw, kp ? "" : "+", kp, F.held == I_ZIN), x += bw + BOX + GAP;
    add(it, &n, I_LEVEL, K_BTN, x, U.bot, wl, "LEVEL", NULL, 0), x += wl + GAP;
    add(it, &n, I_RESET, K_BTN, x, U.bot, wr, "RESET", kr, 0);
  }
  for (int rec = 0; rec < 2; ++rec) { /* like a phone's: record above, the shutter below it */
    const float r = rec ? 32.0f : 46.0f;
    item *q = add(it, &n, rec ? I_REC : I_PHOTO, K_ROUND, U.r - 46.0f - r, (rec ? 284.0f : 384.0f) - r, 2.0f * r, "", rec ? key_name("R", pk(BP_BACK)) : key_name("P", pk(BP_START)), 0);
    q->h = 2.0f * r;
  }
  if (F.src == 2 && CAM[F.mode].ctl != C_NONE) { /* the left thumb's: up and down, and with the arrows the tilt */
    const int arrows = CAM[F.mode].ctl == C_ARROWS;
    const float x = arrows ? U.l + 204.0f : U.l;
    for (int down = 0; down < 2; ++down) {
      item *q = add(it, &n, down ? I_DOWN : I_UP, K_ARROW, x, down ? 548.0f : 452.0f, 84.0f, down ? "DOWN" : "UP", NULL, F.held == (down ? I_DOWN : I_UP));
      q->h = 72.0f, q->icon = down ? 1 : -1;
    }
    if (arrows)
      for (int r = 0; r < 2; ++r) add(it, &n, r ? I_TILTR : I_TILTL, K_BTN, U.l + (r ? 100.0f + GAP - 2.0f : 0.0f), U.bot, 100.0f, r ? "TILT >" : "< TILT", NULL, F.held == (r ? I_TILTR : I_TILTL));
  }
  return n;
}
static void rec_clock(const item *q, float *x, float *y, float *w, float *h) { /* the recording's, over its button (and its key) */
  *w = hud_ui_text_width("REC 00:00", 2.4f) + 24.0f, *h = 34.0f, *x = U.r - *w, *y = q->y - *h - GAP - (q->key ? 26.0f : 0.0f);
}
/* what holds a strip, the lens or the left column together, behind them (0: none of them there) */
static int box_of(const item *it, int n, int kind, float *x, float *y, float *w, float *h) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int i = 0; i < n; ++i)
    if (it[i].kind == kind) x0 = fminf(x0, it[i].x), y0 = fminf(y0, it[i].y), x1 = fmaxf(x1, it[i].x + it[i].w), y1 = fmaxf(y1, it[i].y + it[i].h);
  if (x1 < x0) return 0;
  if (kind == K_COL) *x = x0 - COL_PAD, *y = y0 - COL_CAP - COL_PAD, *w = x1 - x0 + 2.0f * COL_PAD, *h = y1 - y0 + COL_CAP + 2.0f * COL_PAD;
  else *x = x0 - BOX, *y = y0, *w = x1 - x0 + 2.0f * BOX, *h = y1 - y0;
  return 1;
}
/* the two sticks' places while no thumb is on them */
static float stick_home(int right) { return right ? U.r - 92.0f - GAP - STICK_R - 10.0f : U.l + 184.0f + STICK_R; }
#define STICK_Y 492.0f
/* the arrows' middle, and how far they reach */
#define CROSS_R 94.0f
static void cross_at(float *cx, float *cy) { *cx = U.l + CROSS_R, *cy = 536.0f; }
static int in_rect(float px, float py, float x, float y, float w, float h, float slack) {
  return px >= x - slack && px <= x + w + slack && py >= y - slack && py <= y + h + slack;
}
/* a replay's timeline, over the bottom row; b: the bar inside it */
static void bar_rect(float *x, float *y, float *w, float *h, float *bx, float *bw) {
  const float t = hud_ui_text_width("00:00", U.px) + 28.0f;
  *x = U.l, *w = U.r - U.l, *h = 34.0f, *y = U.bot - GAP - *h, *bx = *x + t, *bw = *w - 2.0f * t;
}
static void bar_seek(float px) {
  float x, y, w, h, bx, bw;
  bar_rect(&x, &y, &w, &h, &bx, &bw);
  F.rt = clampf((px - bx) / bw, 0.0f, 1.0f) * F.rlen;
}
static void show_btn(float *x, float *y, float *w, float *h) { *w = 136.0f, *x = U.r - *w, *y = EDGE, *h = 48.0f; }
/* a short touch with the controls hidden: the side edge, or a second tap in half a second, brings the SHOW UI button up for a while */
static void tapped(float x, float y) {
  if (!F.hidden) return;
  (void)y;
  if (x < U.l + 46.0f || x > U.r - 46.0f || F.clock - F.last_tap < 0.5f) {
    F.btn_t = 3.0f;
    F.last_tap = -9.0f;
  } else {
    F.last_tap = F.clock;
  }
}
static void press(const item *q, float x) {
  const int id = q->id;
  if (id >= I_ROW) {
    int r[R_COUNT];
    const int n = set_rows(r);
    for (int i = 0; i < n; ++i)
      if (r[i] == id - I_ROW) F.srow = i;
    row_change(id - I_ROW, x > q->x + q->w - 174.0f && x < q->x + q->w - 94.0f ? -1 : 1); /* (the value's left half: back) */
    return;
  }
  if (id >= I_GROUP && id < I_CAM) {
    F.row = F.row == 1 + id - I_GROUP ? 0 : 1 + id - I_GROUP, F.set = 0, F.sel = F.mode;
    return;
  }
  if (id >= I_CAM && id < I_CAM + M_COUNT) {
    F.mode_req = 1 + id - I_CAM, F.row = 0;
    return;
  }
  switch (id) {
  case I_EXIT: F.exit_req = 1; break;
  case I_SET: set_open(); break;
  case I_HIDE: set_hidden(1); break;
  case I_NCAR: next_car(1); break;
  case I_PCAR: next_car(-1); break;
  case I_HUD: set_hud(!F.hud); break;
  case I_SCENE: toggle_scene(); break;
  case I_AUTO: cycle_auto(1); break;
  case I_SPEED: set_speed((F.speed + 1) % 3); break;
  case I_START: from_start(); break;
  case I_ACT: action(); break;
  case I_ZOOM: F.fov = CAM[F.mode].lens > 0.0f ? CAM[F.mode].lens : F.fov0; break;
  case I_LEVEL: F.roll = 0.0f; break;
  case I_RESET: F.reset_req = 1; break;
  case I_PHOTO: F.cap_req |= 1; break;
  case I_REC: F.cap_req |= 2; break;
  }
}

int freecam_touch(void *id, int phase, float x, float y) {
  if (!F.active) return 0;
  from(2);
  ui_size();
  if (phase == TOUCH_BEGAN) {
    float bx, by, bw, bh;
    if (F.hidden) {
      show_btn(&bx, &by, &bw, &bh);
      if (F.btn_t > 0.0f && in_rect(x, y, bx, by, bw, bh, 8.0f)) {
        F.hidden = 0, F.btn_t = 0.0f;
        return 1;
      }
    } else {
      item it[I_COUNT];
      const int n = layout(it);
      for (int i = 0; i < n; ++i) {
        const item *q = &it[i];
        const float slack = q->kind == K_ROUND ? 8.0f : q->kind == K_ROW || q->kind == K_CAM || q->kind == K_GROUP ? 0.0f : 4.0f;
        if (!in_rect(x, y, q->x, q->y, q->w, q->h, slack)) continue;
        if (q->id == I_ZOUT || q->id == I_ZIN || (q->id >= I_UP && q->id <= I_TILTR)) F.held = q->id, F.t_pill = id;
        else press(q, x);
        return 1;
      }
      F.row = 0; /* (beside it: closed) */
      if (F.replay) {
        float ix, iw;
        bar_rect(&bx, &by, &bw, &bh, &ix, &iw);
        if (in_rect(x, y, bx, by, bw, bh, 4.0f)) {
          F.bar_held = 1, F.t_pill = id;
          bar_seek(x);
          return 1;
        }
      }
    }
    const int arrows = CAM[F.mode].ctl == C_ARROWS;
    float cx, cy;
    cross_at(&cx, &cy);
    if (arrows && !F.hidden && !F.t_move && in_rect(x, y, cx - CROSS_R, cy - CROSS_R, 2.0f * CROSS_R, 2.0f * CROSS_R, 6.0f)) F.t_move = id, F.cross = 1, F.mx0 = cx, F.my0 = cy, F.mx = x, F.my = y, F.mt0 = -9.0f;
    else if ((!arrows || F.hidden) && x < 512.0f && !F.t_move) F.t_move = id, F.cross = 0, F.mx0 = F.mx = x, F.my0 = F.my = y, F.mt0 = F.clock;
    else if (!F.t_look && (arrows || x >= 512.0f)) F.t_look = id, F.drag = arrows, F.lx0 = F.lx = x, F.ly0 = F.ly = y, F.lt0 = F.clock;
  } else if (phase == TOUCH_MOVED) {
    if (id == F.t_move) F.mx = x, F.my = y;
    if (id == F.t_look) {
      if (F.drag) F.mdx += (x - F.lx) * 1.2f, F.mdy += (y - F.ly) * 1.2f; /* (as the mouse's drag) */
      F.lx = x, F.ly = y;
    }
    if (id == F.t_pill && F.bar_held) bar_seek(x);
  } else {
    if (id == F.t_move) {
      if (!F.cross && fabsf(F.mx - F.mx0) + fabsf(F.my - F.my0) < 24.0f && F.clock - F.mt0 < 0.3f) tapped(F.mx0, F.my0);
      F.t_move = NULL;
    }
    if (id == F.t_look) {
      if (fabsf(F.lx - F.lx0) + fabsf(F.ly - F.ly0) < 24.0f && F.clock - F.lt0 < 0.3f) tapped(F.lx0, F.ly0);
      F.t_look = NULL;
    }
    if (id == F.t_pill) F.t_pill = NULL, F.held = -1, F.bar_held = 0;
  }
  return 1;
}

/* ---- the step: the controls into the camera's parameters ---- */
static void look_dirs(float yaw, float pitch, float f[3], float s[3]) {
  const float cp = cosf(pitch);
  f[0] = sinf(yaw) * cp, f[1] = sinf(pitch), f[2] = cosf(yaw) * cp;
  s[0] = -cosf(yaw), s[1] = 0.0f, s[2] = sinf(yaw); /* forward x up: the view's x axis */
}
/* the plain camera's flight in dt, into d: the way it looks, a little smoothed */
static void fly(float dt, const float mv[3], float spd, float yaw, float pitch, float d[3]) {
  float f[3], s[3];
  look_dirs(yaw, pitch, f, s);
  const float a = ease(dt, 7.0f);
  for (int i = 0; i < 3; ++i) {
    const float want = (f[i] * mv[2] + s[i] * mv[0] + (i == 1 ? mv[1] : 0.0f)) * spd, was = F.vel[i];
    F.vel[i] += (want - was) * a;
    d[i] = want * dt + (was - want) * a / 7.0f; /* (the smoothed speed's exact way: the same at any frame rate) */
  }
}
/* both drones: small equal steps, so that they fly the same at 30 and at 144 frames a second */
#define DRONE_HZ 240.0f
static void moved(float p[3], float *vel, const float d[3]) { /* p by d, along what is in its way */
  if (solid()) camhit_slide(p, vel, d, BALL);
  else for (int i = 0; i < 3; ++i) p[i] += d[i];
}
static void along_walls(const float was[3]) { /* the way flown since then, again among the walls */
  const float d[3] = { F.pos[0] - was[0], F.pos[1] - was[1], F.pos[2] - was[2] };
  memcpy(F.pos, was, sizeof F.pos);
  moved(F.pos, F.vel, d);
}
static void drone_step(float dt, const float mv[3], const float lk[2], float spd) {
  float was[3];
  memcpy(was, F.pos, sizeof was);
  const int n = (int)ceilf(dt * DRONE_HZ);
  const float h = n ? dt / (float)n : 0.0f;
  for (int i = 0; i < n; ++i) {
    for (int k = 0; k < 2; ++k) { /* the stick sets a lean */
      F.lean1[k] += ((k ? mv[0] : mv[2]) - F.lean1[k]) * ease(h, DRONE_LEAN_W);
      F.lean[k] += (F.lean1[k] - F.lean[k]) * ease(h, DRONE_LEAN_W);
    }
    F.yr += (-lk[0] * DRONE_TURN * F.fov - F.yr) * ease(h, DRONE_TURN_T > 0.0f ? 1.0f / DRONE_TURN_T : 1e3f);
    F.pr += (lk[1] * DRONE_TURN * 0.7f * F.fov - F.pr) * ease(h, 1.0f / DRONE_TURN_T);
    const float mouse = ease(h, 9.0f);
    F.hd += F.yr * h + F.pend[0] * mouse, F.gp += F.pr * h + F.pend[1] * mouse;
    F.pend[0] -= F.pend[0] * mouse, F.pend[1] -= F.pend[1] * mouse;
    F.gp = clampf(F.gp, -1.5f, 1.2f);
    /* the lean pushes, the air holds back: level flight, whatever the camera looks at */
    const float sy = sinf(F.hd), cy = cosf(F.hd), wx = (sy * F.lean[0] - cy * F.lean[1]) * spd, wz = (cy * F.lean[0] + sy * F.lean[1]) * spd;
    F.vel[0] += (wx - F.vel[0]) * ease(h, 1.0f / DRONE_DRAG_T), F.vel[2] += (wz - F.vel[2]) * ease(h, 1.0f / DRONE_DRAG_T);
    F.vel[1] += (mv[1] * spd * 0.5f - F.vel[1]) * ease(h, 1.0f / DRONE_CLIMB_T);
    for (int k = 0; k < 3; ++k) F.pos[k] += F.vel[k] * h;
  }
  along_walls(was);
  F.hd = wrap_pi(F.hd);
  const float going = (F.vel[0] * sinf(F.hd) + F.vel[2] * cosf(F.hd)) / spd;
  F.yaw = wrap_pi(F.hd - F.lean[1] * DRONE_NOSE);
  F.pitch = clampf(F.gp - clampf(F.lean[0] - going, -1.0f, 1.0f) * DRONE_DIP, -1.5f, 1.5f);
  F.rroll = F.lean[1] * DRONE_ROLL;
}
static void fpv_step(float dt, const float mv[3], const float lk[2], float spd) {
  float was[3];
  memcpy(was, F.pos, sizeof was);
  const int n = (int)ceilf(dt * DRONE_HZ);
  const float h = n ? dt / (float)n : 0.0f;
  for (int i = 0; i < n; ++i) {
    F.bank1 += (clampf(lk[0] + F.pend[0], -1.0f, 1.0f) * FPV_BANK - F.bank1) * ease(h, 9.0f);
    F.bank += (F.bank1 - F.bank) * ease(h, 9.0f);
    F.dive += (clampf(lk[1] + F.pend[1], -1.0f, 1.0f) * FPV_PITCH - F.dive) * ease(h, 3.0f); /* (let go: level again) */
    F.thr += (clampf(0.4f + (mv[2] > 0.0f ? 0.6f : 0.3f) * mv[2], 0.1f, 1.0f) - F.thr) * ease(h, 2.5f); /* (never standing) */
    F.hd -= (sinf(F.bank) / sinf(FPV_BANK) * FPV_TURN + mv[0] * 0.8f) * h;
    float f[3], s[3];
    look_dirs(F.hd, F.dive, f, s);
    for (int k = 0; k < 3; ++k) {
      F.vel[k] += ((f[k] * F.thr + (k == 1 ? mv[1] * 0.5f : 0.0f)) * spd - F.vel[k]) * ease(h, 1.0f / FPV_GRIP_T);
      F.pos[k] += F.vel[k] * h;
    }
    F.pend[0] -= F.pend[0] * ease(h, 4.0f), F.pend[1] -= F.pend[1] * ease(h, 4.0f);
  }
  along_walls(was);
  F.hd = wrap_pi(F.hd);
  F.yaw = F.hd, F.pitch = F.dive - 0.12f /* (its camera looks a little down on the road) */, F.rroll = F.bank;
}

void freecam_step(float dt, const car_state *c, const float *ax) {
  if (!F.active) return;
  if (dt > 0.1f) dt = 0.1f;
  if (dt < 0.0f) dt = 0.0f;
  F.clock += dt, F.sdt += dt;
  if (F.btn_t > 0.0f) F.btn_t -= dt;
  if (F.flash > 0.0f) F.flash -= dt;
  if (F.help_t > 0.0f && F.toast_t <= 0.0f) F.help_t -= dt;
  if (F.toast_t > 0.0f) F.toast_t -= dt;
  car_frame(c, F.cp, &F.cyaw);
  if (F.replay) { /* the timeline: running at its speed, and the scrub keys and D-pad (8 s a second) */
    const float sk = (float)(((F.keys >> FC_K_SCRUB_FWD) & 1) - ((F.keys >> FC_K_SCRUB_BACK) & 1) + ((F.pad & PAD_DR) ? 1 : 0) - ((F.pad & PAD_DL) ? 1 : 0)) * 8.0f;
    F.rt += dt * ((F.playing ? RSPEED[F.rspeed] : 0.0f) + sk);
    if (F.rt < 0.0f) F.rt = 0.0f;
    if (F.rt >= F.rlen) F.rt = F.rlen, F.playing = 0;
  }
  if (!held_scene()) F.rclk += dt;
  if (F.mode_req) enter_mode(F.mode_req - 1, c), F.mode_req = 0;
  if (F.reset_req) reset_view(c), F.reset_req = 0;
  if (F.mode == M_DIRECTOR) director_step(c, dt);

  /* the controls: move (right, up, forward), look (turn right, up), zoom (in +), roll (right +) */
  float mv[3] = { 0, 0, 0 }, lk[2] = { 0, 0 }, rs[2] = { 0, 0 }, zm = 0.0f, rl = 0.0f; /* (rs: the right stick, or thumb) */
  const unsigned k = F.keys;
#define KEY(id) ((int)((k >> (id)) & 1u)) /* (an int: an unsigned difference would wrap to a huge positive, both directions going the same way) */
  if (ax) {
    mv[0] += shape(ax[AXIS_LEFTX]);
    mv[2] -= shape(ax[AXIS_LEFTY]);
    rs[0] += shape(ax[AXIS_RIGHTX]);
    rs[1] -= shape(ax[AXIS_RIGHTY]);
    mv[1] += clampf(ax[AXIS_TRIGR], 0.0f, 1.0f) - clampf(ax[AXIS_TRIGL], 0.0f, 1.0f);
  }
  mv[0] += KEY(FC_K_RIGHT) - KEY(FC_K_LEFT);
  mv[2] += KEY(FC_K_FWD) - KEY(FC_K_BACK);
  mv[1] += KEY(FC_K_UP) - KEY(FC_K_DOWN) + ((F.pad & PAD_RT) ? 1 : 0) - ((F.pad & PAD_LT) ? 1 : 0) + (F.held == I_UP) - (F.held == I_DOWN);
  lk[0] += (KEY(FC_K_LOOK_R) - KEY(FC_K_LOOK_L)) * 0.7f;
  lk[1] += (KEY(FC_K_LOOK_U) - KEY(FC_K_LOOK_D)) * 0.7f;
  zm += KEY(FC_K_ZOOM_IN) - KEY(FC_K_ZOOM_OUT) + ((F.pad & PAD_RB) ? 1 : 0) - ((F.pad & PAD_LB) ? 1 : 0) + (F.held == I_ZIN) - (F.held == I_ZOUT);
  if ((F.pad & (PAD_LT | PAD_RT)) == (PAD_LT | PAD_RT)) mv[1] = 0.0f; /* (the chord) */
  rl += KEY(FC_K_ROLL_R) - KEY(FC_K_ROLL_L) + (F.replay ? 0 : ((F.pad & PAD_DR) ? 1 : 0) - ((F.pad & PAD_DL) ? 1 : 0)) + (F.held == I_TILTR) - (F.held == I_TILTL); /* (a replay's D-pad scrubs) */
  if (F.t_move && F.cross) { /* the arrows, eight ways */
    const float dx = F.mx - F.mx0, dy = F.my - F.my0, l = sqrtf(dx * dx + dy * dy);
    if (l > 14.0f) mv[0] += dx > 0.38f * l ? 1.0f : dx < -0.38f * l ? -1.0f : 0.0f, mv[2] -= dy > 0.38f * l ? 1.0f : dy < -0.38f * l ? -1.0f : 0.0f;
  } else if (F.t_move) {
    mv[0] += shape(clampf((F.mx - F.mx0) / STICK_R, -1.0f, 1.0f));
    mv[2] -= shape(clampf((F.my - F.my0) / STICK_R, -1.0f, 1.0f));
  }
  if (F.t_look && !F.drag) {
    rs[0] += shape(clampf((F.lx - F.lx0) / STICK_R, -1.0f, 1.0f));
    rs[1] -= shape(clampf((F.ly - F.ly0) / STICK_R, -1.0f, 1.0f));
  }
  const int inv = F.mode == M_DRONE || F.mode == M_FPV ? invert : 0;
  lk[0] += inv & 2 ? -rs[0] : rs[0], lk[1] += inv & 1 ? -rs[1] : rs[1];
  for (int i = 0; i < 3; ++i) mv[i] = clampf(mv[i], -1.0f, 1.0f);
  lk[0] = clampf(lk[0], -1.0f, 1.0f), lk[1] = clampf(lk[1], -1.0f, 1.0f);

  const float spd = SPEED_UPS[F.speed] * (KEY(FC_K_FAST) || (F.pad & PAD_L3) ? FAST_K : 1.0f), zoomk = F.fov; /* a narrow lens turns more slowly */
  const float turn = 1.9f * zoomk * dt;
  const float drag[2] = { F.mdx * 0.0035f * zoomk, F.mdy * 0.0035f * zoomk };
  const float dyaw = -lk[0] * turn - drag[0]; /* (yaw grows to the left: the view's x axis is forward x up) */
  const float dpitch = lk[1] * turn - drag[1];
  const int touched = mv[0] != 0.0f || mv[1] != 0.0f || mv[2] != 0.0f || dyaw != 0.0f || dpitch != 0.0f || zm != 0.0f || rl != 0.0f || F.wheel != 0.0f;
  F.mdx = F.mdy = 0.0f;
  F.fov = clampf(F.fov * expf(-zm * 1.1f * dt - F.wheel * 0.09f), FOV_MIN, FOV_MAX);
  F.wheel = 0.0f;
#undef KEY

  if (F.mode == M_PATH) {
    if (F.replay) { /* paused, a hand on the controls takes the camera; the time going on puts it back on the path */
      if (F.rt != F.path_rt) F.path_fly = 0;
      else if (touched) F.path_fly = 1;
      F.path_rt = F.rt;
    } else if (F.path_on) {
      if (touched) F.path_on = 0;
      else if ((F.path_t += dt / PATH_S[F.path_len]) >= 1.0f) F.path_t = 1.0f;
    }
    if (path_runs()) {
      float t[PATH_PTS], v[7];
      if (F.replay) for (int i = 0; i < F.npt; ++i) t[i] = F.pt[i].t;
      else path_times(t);
      path_eval(t, F.npt, F.replay ? F.rt : F.path_t, v);
      memcpy(F.pos, v, sizeof F.pos), F.yaw = wrap_pi(v[3]), F.pitch = clampf(v[4], -1.5f, 1.5f), F.roll = v[5], F.fov = clampf(v[6], FOV_MIN, FOV_MAX);
      F.vel[0] = F.vel[1] = F.vel[2] = 0.0f;
      if (!F.replay && F.path_t >= 1.0f) F.path_on = 0, say("END OF THE PATH");
      return;
    }
  }
  const int cam = cam_now();
  if (cam == M_DRIVEN || cam == M_TRACK || F.mode == M_DIRECTOR || cam == M_SHOWCASE) return; /* (nothing moves these but the zoom) */
  F.roll = clampf(F.roll + rl * 0.8f * dt, -1.2f, 1.2f);
  F.oy = clampf(F.oy + dyaw, -3.1f, 3.1f), F.op = clampf(F.op + dpitch, -1.2f, 1.2f);
  float d[3], f[3], s[3];
  switch (cam) {
  case M_FREE: case M_PATH:
    fly(dt, mv, spd, F.yaw, F.pitch, d);
    moved(F.pos, F.vel, d);
    F.yaw = wrap_pi(F.yaw + dyaw), F.pitch = clampf(F.pitch + dpitch, -1.5f, 1.5f);
    break;
  case M_DRONE:
    F.pend[0] -= drag[0], F.pend[1] -= drag[1];
    if (sticks_real) { /* a real controller's: the left stick climbs and turns, the right one flies; down / up tilts the camera */
      const float m[3] = { lk[0], mv[2], lk[1] }, l[2] = { mv[0], mv[1] };
      drone_step(dt, m, l, spd);
    } else drone_step(dt, mv, lk, spd);
    break;
  case M_FPV: {
    F.pend[0] = clampf(F.pend[0] + drag[0] * 2.0f, -1.0f, 1.0f), F.pend[1] = clampf(F.pend[1] - drag[1] * 2.0f, -1.0f, 1.0f);
    const float l[2] = { lk[0], sticks_real ? -lk[1] : lk[1] }; /* (a real one's stick forward: nose down) */
    fpv_step(dt, mv, l, spd);
    break;
  }
  case M_ORBIT:
    F.az += mv[0] * 1.2f * dt - dyaw; /* (the look's turn the other way round: right swings the camera to the right of the car) */
    F.el = clampf(F.el + dpitch, -1.2f, 1.45f);
    F.dist = clampf(F.dist * expf(-mv[2] * 1.4f * dt), 12.0f, 600.0f);
    F.th = clampf(F.th + mv[1] * spd * 0.25f * dt, -10.0f, 120.0f);
    break;
  case M_FOLLOW: { /* the move in the car's frame */
    fly(dt, mv, spd, F.cyaw + F.ryaw, F.pitch, d);
    const float sy = sinf(F.cyaw), cy = cosf(F.cyaw);
    F.loc[0] += d[0] * -cy + d[2] * sy;
    F.loc[1] += d[1];
    F.loc[2] += d[0] * sy + d[2] * cy;
    F.ryaw = wrap_pi(F.ryaw + dyaw), F.pitch = clampf(F.pitch + dpitch, -1.5f, 1.5f);
    break;
  }
  case M_MOUNT:
    for (int i = 0; i < 3; ++i) F.mo[i] = clampf(F.mo[i] + mv[i] * 14.0f * dt, -40.0f, 40.0f);
    break;
  case M_CHASE:
    F.cang -= mv[0] * 0.9f * dt; /* (nudged from its place, which eases back only when another is chosen) */
    F.cdist = clampf(F.cdist * expf(-mv[2] * 1.1f * dt), 24.0f, 300.0f);
    F.cup = clampf(F.cup + mv[1] * 25.0f * dt, 3.0f, 120.0f);
    if (held_scene() && (mv[0] != 0.0f || mv[2] != 0.0f)) F.pn = 0;
    break;
  case M_HELI:
    F.haz -= mv[0] * 0.5f * dt;
    F.hdist = clampf(F.hdist * expf(-mv[2] * 0.8f * dt), 150.0f, 3000.0f);
    F.hup = clampf(F.hup + mv[1] * 200.0f * dt, 60.0f, 2000.0f);
    break;
  case M_TRIPOD:
    look_dirs(F.yaw, 0.0f, f, s);
    for (int i = 0; i < 3; ++i) d[i] = (f[i] * mv[2] + s[i] * mv[0] + (i == 1 ? mv[1] : 0.0f)) * spd * 0.4f * dt;
    moved(F.tp, NULL, d);
    break;
  }
}

/* ---- the picture's camera, with the car as it is drawn ---- */
static void set_view(car_state *c, const float *eye, const float *f, const float *up) {
  const float at[3] = { eye[0] + f[0] * 100.0f, eye[1] + f[1] * 100.0f, eye[2] + f[2] * 100.0f };
  car_cam_lookat(c->cam_view, c->cam_pos, eye, at, up);
  c->cam_fov = F.fov, c->cam_near = 1.5f, c->cam_blur = 0.0f;
  for (int i = 0; i < 9; ++i) c->cam_shake[i] = i % 4 == 0 ? 1.0f : 0.0f;
  c->view = CAR_VIEW_CHASE; /* (the own car drawn: not the bumper view's) */
  c->mirror = 0, c->cinematic = 0;
}
static void turned_up(const float *f, const float *s, float roll, float up[3]) { /* the horizon's up, turned about the view */
  const float u0[3] = { s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0] }, cr = cosf(roll), sr = sinf(roll); /* s x f */
  for (int i = 0; i < 3; ++i) up[i] = u0[i] * cr + s[i] * sr;
}
static void put_angles(car_state *c, const float *eye, float yaw, float pitch) {
  float f[3], s[3], up[3];
  look_dirs(yaw, pitch, f, s);
  turned_up(f, s, F.roll + F.rroll, up);
  set_view(c, eye, f, up);
  memmove(F.pos, eye, sizeof F.pos);
  F.yaw = yaw, F.pitch = pitch;
}
/* the car since the last picture: its speed, smoothed, or a jump (another car, a replay's scrub) */
static void track_car(const float *cp, float dt) {
  float d2 = 0.0f;
  for (int i = 0; i < 3; ++i) d2 += (cp[i] - F.lcp[i]) * (cp[i] - F.lcp[i]);
  const float far = 30.0f + 2500.0f * fabsf(dt);
  if (d2 > far * far) F.snap = 1;
  for (int i = 0; i < 3; ++i) {
    if (F.snap) F.cv[i] = 0.0f;
    else if (dt != 0.0f) F.cv[i] += ((cp[i] - F.lcp[i]) / dt - F.cv[i]) * ease(fabsf(dt), 1.2f);
    F.lcp[i] = cp[i];
  }
}
static void late(float *x, const float *to, float dt, float k) { /* x follows a moving point, late but not left behind */
  for (int i = 0; i < 3; ++i) x[i] = F.snap ? to[i] : x[i] + F.cv[i] * dt + (to[i] - x[i]) * ease(fabsf(dt), k);
}
/* the car's speed, units a second: a replay leaves the speed in c as the race had it, so there it is what the car covers */
static float car_ups(const car_state *c) {
  float a[3], b[3], y;
  if (!F.replay) return fabsf(car_kmh(c)) / 0.36f;
  if (!road_fn || !road_fn(-0.1f, 0.0f, a, &y) || !road_fn(0.1f, 0.0f, b, &y)) return sqrtf(F.cv[0] * F.cv[0] + F.cv[2] * F.cv[2]);
  return hypotf(b[0] - a[0], b[2] - a[2]) / 0.2f;
}
static void over_ground(const float *from, float *eye) {
  float y;
  const float over[3] = { eye[0], fmaxf(eye[1], from[1]), eye[2] };
  if (eye[1] < from[1] && camhit_ray(from, over) >= 1.0f && camhit_ground(over, 400.0f, &y) && eye[1] < y + BALL) eye[1] = y + BALL;
}
/* over the ground, and closer to `from` (a place on the car) where a wall is between them or its end is in another car */
static void kept_free(const float *from, float *eye, float dt) {
  if (!solid()) { F.arm = 1.0f; return; }
  over_ground(from, eye);
  const float want = fminf(camhit_way(from, eye, BALL), camhit_way_cars(from, eye, BALL));
  F.arm = F.snap ? want : F.arm + (want - F.arm) * ease(dt, want < F.arm ? ARM_IN : ARM_OUT);
  if (F.arm > 0.999f) return;
  float d2 = 0.0f;
  for (int i = 0; i < 3; ++i) eye[i] = from[i] + (eye[i] - from[i]) * F.arm, d2 += (eye[i] - from[i]) * (eye[i] - from[i]);
  if (d2 < 26.0f * 26.0f) { /* (too close to the car's side: over its roof instead, if there is room) */
    const float up[3] = { eye[0], eye[1] + (26.0f - sqrtf(d2)) * 0.8f, eye[2] };
    eye[1] += (up[1] - eye[1]) * camhit_way(eye, up, BALL);
  }
}
static void mount_view(car_state *c) {
  const float *B = c->body, *p = B + 12;
  const float w = fabsf(c->tyre[CAR_FL][12]) > 2.0f ? fabsf(c->tyre[CAR_FL][12]) : 7.5f;
  const float zf = c->tyre[CAR_FL][14] > 4.0f ? c->tyre[CAR_FL][14] : 13.0f, zr = c->tyre[CAR_RL][14] < -4.0f ? c->tyre[CAR_RL][14] : -13.0f;
  const int k = F.spot;
  const float axle = SPOT[k].rear ? zr : zf;
  float e[3] = { SPOT[k].ex * w + SPOT[k].exu, SPOT[k].ey, axle + SPOT[k].ez }, a[3] = { SPOT[k].ax * w + SPOT[k].axu, SPOT[k].ay, axle + SPOT[k].az };
  if (k == SP_ROOF) e[1] = car_body_top() + 3.0f, a[1] += e[1];
  e[0] -= F.mo[0], e[1] += F.mo[1], e[2] += F.mo[2]; /* (right is -x) */
  a[0] -= F.mo[0], a[1] += F.mo[1], a[2] += F.mo[2];
  float yaw, pitch, f[3], s[3], u[3], eye[3], wf[3], wu[3];
  aim(e, a, &yaw, &pitch);
  look_dirs(yaw + F.oy, clampf(pitch + F.op, -1.5f, 1.5f), f, s);
  const float buzz = 0.0012f * clampf(car_ups(c) / 556.0f, 0.0f, 1.5f); /* (the road through the body) */
  turned_up(f, s, F.roll + buzz * sinf(F.rclk * 61.0f), u);
  f[1] += buzz * (sinf(F.rclk * 73.0f) + sinf(F.rclk * 47.0f));
  for (int i = 0; i < 3; ++i) { /* out of the body's frame */
    eye[i] = p[i] + B[i] * e[0] + B[4 + i] * e[1] + B[8 + i] * e[2];
    wf[i] = B[i] * f[0] + B[4 + i] * f[1] + B[8 + i] * f[2];
    wu[i] = B[i] * u[0] + B[4 + i] * u[1] + B[8 + i] * u[2];
  }
  set_view(c, eye, wf, wu);
  memcpy(F.pos, eye, sizeof F.pos);
  F.yaw = atan2f(wf[0], wf[2]), F.pitch = asinf(clampf(wf[1], -1.0f, 1.0f));
}
/* where the car will be in t seconds (at its speed now): the road's middle ahead, a replay's own way, or straight on */
static void way_ahead(const float *cp, float yc, float ups, float t, float *p, float *yaw) {
  if (road_fn && road_fn(t, ups * t, p, yaw)) return;
  p[0] = cp[0] + sinf(yc) * ups * t, p[1] = NAN, p[2] = cp[2] + cosf(yc) * ups * t, *yaw = yc;
}
/* A place by the road that the car passes in `secs`: at the barrier, over it or on a pole, on either side, free and with a view of the way to it. The nearer ones are for
 * where the road turns out of sight. */
static void by_the_road(const car_state *c, float secs, float *e) {
  enum { WAY = 12 };
  float cp[3], yc, w[WAY + 1][3], yaw = 0.0f, most = -1.0f;
  car_frame(c, cp, &yc);
  const float ups = fmaxf(car_ups(c), 60.0f);
  for (int near = 0; near < 4 && most < 4.5f; ++near, secs *= 0.72f) {
    memcpy(w[0], cp, sizeof w[0]);
    float at_y = cp[1];
    for (int i = 1; i <= WAY; ++i) {
      way_ahead(cp, yc, ups, secs * (float)i / (float)WAY, w[i], &yaw);
      if (!isfinite(w[i][1])) { /* (the road's height is the map's: from the last one's on) */
        const float over[3] = { w[i][0], at_y + 45.0f, w[i][2] };
        if (!camhit_ground(over, 150.0f, &w[i][1])) w[i][1] = at_y;
      }
      at_y = w[i][1];
    }
    const float *p = w[WAY];
    for (int k = 0; k < 6 && most < 4.5f; ++k) {
      const float side = k & 1 ? -F.tside : F.tside, rx = -cosf(yaw) * side, rz = sinf(yaw) * side, from[3] = { p[0], p[1] + 12.0f, p[2] }, out[3] = { p[0] + rx * 250.0f, p[1] + 12.0f, p[2] + rz * 250.0f };
      const float wall = camhit_ray(from, out) * 250.0f, open = wall >= 249.0f;
      const float x = open ? 90.0f : k < 2 ? wall - 7.0f : k < 4 ? wall + 30.0f : wall - 9.0f, up = k < 2 ? 15.0f : k < 4 ? 42.0f : 55.0f;
      if (x < 12.0f) continue;
      float q[3] = { p[0] + rx * x, p[1] + up, p[2] + rz * x };
      const float was[3] = { q[0], q[1], q[2] }, still[3] = { 0 };
      camhit_slide(q, NULL, still, BALL + 1.0f);
      float score = 0.0f; /* (of 5: the car now, on its way, there) */
      static const int LOOK[5] = { 0, 4, 7, 9, 12 };
      for (int i = 0; i < 5; ++i) {
        const float mid[3] = { w[LOOK[i]][0], w[LOOK[i]][1] + 7.0f, w[LOOK[i]][2] };
        score += camhit_ray(q, mid) >= 1.0f;
      }
      if (fabsf(q[0] - was[0]) + fabsf(q[1] - was[1]) + fabsf(q[2] - was[2]) > 12.0f) score -= 2.0f; /* (it was in something) */
      if (score > most) most = score, memcpy(e, q, sizeof q);
    }
  }
  if (most < 0.0f) e[0] = cp[0] + sinf(yc) * 300.0f, e[1] = cp[1] + 40.0f, e[2] = cp[2] + cosf(yc) * 300.0f;
  F.tside = -F.tside;
}
static float lens_at(float fov, float k) { return 2.0f * atanf(tanf(0.5f * fov) * k); } /* the lens that shows k times as wide a picture */
static void track_cam(car_state *c, float dt) {
  float cp[3], yc, d2 = 0.0f, yaw, pitch, f[3], s[3];
  car_frame(c, cp, &yc);
  const float mid[3] = { cp[0], cp[1] + 6.0f, cp[2] }, up[3] = { 0.0f, 1.0f, 0.0f }, ups = car_ups(c), adt = fabsf(dt);
  float *e = F.te;
  F.tt += adt, F.thid = camhit_ray(e, mid) < 1.0f ? F.thid + adt : 0.0f;
  for (int i = 0; i < 3; ++i) d2 += (e[i] - mid[i]) * (e[i] - mid[i]);
  const float d = sqrtf(d2);
  if (d < F.tnear) F.tnear = d, F.tpast = 0.0f;
  else if (ups > 20.0f) F.tpast += adt;
  if (e[1] < -1e8f || F.snap || (F.tpast >= TRACK_AFTER && F.tt >= TRACK_LEAST) || (F.tpast > 1.0f && F.thid > 1.0f) || F.tt > 5.0f * TRACK_LEAST) {
    by_the_road(c, F.mode == M_DIRECTOR ? 0.55f * TRACK_AHEAD : TRACK_AHEAD, e); /* (DIRECTOR's shot is shorter: the car is to come by in it) */
    F.tt = F.tpast = F.thid = 0.0f, F.tnear = 1e9f, F.snap = 1;
  }
  late(F.ax, mid, dt, TRIPOD_LAG);
  aim(e, F.ax, &yaw, &pitch);
  look_dirs(yaw, pitch, f, s);
  set_view(c, e, f, up);
  const float far = sqrtf((e[0] - mid[0]) * (e[0] - mid[0]) + (e[1] - mid[1]) * (e[1] - mid[1]) + (e[2] - mid[2]) * (e[2] - mid[2]));
  c->cam_fov = clampf(lens_at(F.fov, 0.5f * TRACK_WIDE / fmaxf(far, 1.0f) / tanf(0.5f * CAM[M_TRACK].lens)), 0.05f, 1.3f);
}
/* the car's own camera (a replay's: as recorded) and the one by the road; both keep F.pos / yaw / pitch where they are, for a camera that takes over */
static void own_cam(car_state *c, int m, float dt) {
  if (m == M_TRACK) track_cam(c, dt);
  memcpy(F.pos, c->cam_pos, sizeof F.pos);
  F.yaw = atan2f(-c->cam_view[2], -c->cam_view[10]);
  F.pitch = asinf(clampf(-c->cam_view[6], -1.0f, 1.0f));
  F.roll = F.rroll = 0.0f;
  if (m == M_DRIVEN) F.fov = clampf(c->cam_fov > 0.1f ? c->cam_fov : 1.0f, FOV_MIN, FOV_MAX);
}
static void sway(float V[16], int i, int j, float a) { /* the view turned in its own frame: axis i toward j */
  const float ca = cosf(a), sa = sinf(a);
  for (int k = 0; k < 16; k += 4) {
    const float x = V[k + i], y = V[k + j];
    V[k + i] = x * ca - y * sa, V[k + j] = x * sa + y * ca;
  }
}

/* ---- SHOWCASE (showcase.h) ---- a replay's own clock says which shot, else the seconds it is on. Beside a standing car a shot with a wall in its way is another one; a car that
 * drives takes its walls along, so there the camera comes closer for them. */
static sc_when showcase_when(void) { return sc_at_time(F.replay ? F.rt : F.sc_t); }
int freecam_showcase(float *black, float *bars, float *name) {
  if (!F.active || F.mode != M_SHOWCASE) return 0;
  const float t = F.replay ? F.rt : F.sc_t;
  *black = sc_black(t), *bars = sc_smooth(F.sc_bar), *name = F.hidden && F.btn_t <= 0.0f && F.toast_t <= 0.0f && showcase_name ? sc_name(t) : 0.0f; /* (not over the buttons, nor a message) */
  return 1;
}
static void showcase_cam(car_state *c, float dt, float sdt, const float *cp, float yc, const float *top) {
  static const float UP[3] = { 0.0f, 1.0f, 0.0f };
  const float w = fabsf(c->tyre[CAR_FL][12]), zf = c->tyre[CAR_FL][14], zr = c->tyre[CAR_RL][14];
  const sc_car car = { w > 2.0f ? w : 7.5f, zf > 4.0f ? zf : 13.0f, zr < -4.0f ? zr : -13.0f, car_body_top() };
  F.sc_t += sdt, F.sc_bar = fminf(1.0f, F.sc_bar + sdt / 0.8f);
  const float k = F.snap ? 1.0f : ease(fabsf(dt), 3.0f);
  F.cyl = wrap_pi(F.cyl + wrap_pi(yc - F.cyl) * k), F.sc_sx += (c->body[1] - F.sc_sx) * k, F.sc_sz += (c->body[9] - F.sc_sz) * k;
  const sc_frame fr = { { cp[0], cp[1], cp[2] }, F.cyl, F.sc_sx, F.sc_sz };
  sc_when s = showcase_when();
  sc_shot o;
  float eye[3], at[3], f[3], up[3];
  const int known = F.replay && s.k < SC_KEPT ? F.sc_kept[s.k] : 0;
  if (F.sc_k != s.k || F.sc_hid > 0.3f) { /* (the next one, or this one has a wall in its way: another. A replay keeps what it chose: the same moment, the same shot) */
    if (known && F.sc_k != s.k) s.shot = (known - 1) >> 1, s.flip = (known - 1) & 1;
    else sc_pick(&s, &fr, &car, camhit_view);
    if (F.replay && s.k < SC_KEPT) F.sc_kept[s.k] = (unsigned char)(1 + (s.shot << 1 | s.flip));
    F.sc_k = s.k, F.sc_shot = s.shot, F.sc_flip = s.flip, F.sc_hid = 0.0f, F.snap = 1;
  }
  sc_place(F.sc_shot, F.sc_flip, s.t / s.len, &car, &o);
  sc_world(&fr, o.eye, eye), sc_world(&fr, o.at, at);
  over_ground(top, eye);
  const float want = fminf(camhit_view(top, eye, BALL), camhit_way_cars(top, eye, BALL));
  F.arm = F.snap ? want : F.arm + (want - F.arm) * ease(sdt, want < F.arm ? ARM_IN : ARM_OUT);
  F.sc_hid = want < 0.7f ? F.sc_hid + sdt : 0.0f;
  for (int i = 0; i < 3; ++i) eye[i] = top[i] + (eye[i] - top[i]) * F.arm;
  aim(eye, at, &F.yaw, &F.pitch);
  look_dirs(F.yaw, F.pitch, f, up);
  set_view(c, eye, f, UP);
  memcpy(F.pos, eye, sizeof F.pos);
  c->cam_fov = clampf(lens_at(sc_lens(&o, eye, at), tanf(0.5f * F.fov) / tanf(0.5f * CAM[M_SHOWCASE].lens)), 0.05f, 1.6f);
}

/* ---- CHASE CAR ----
 * An ACE drives it (ai_pace, src/ai.c): a car nobody sees, on the road's own lines, that keeps its place by the filmed one. Where it cannot (a replay, a DLC map, against the
 * traffic's way, nearly standing) it is on the way the car itself takes, or by its nose. */
int freecam_paced(void) { return F.active && !F.replay && cam_now() == M_CHASE; }
void freecam_tick(const car_state *c, const car_ai_obs *obs, int n_obs) {
  float odo, sx, at[3], yaw, at_sx;
  car_road_info road;
  const float v = hypotf(c->speed, c->phys.lat), fwd = 0.1f * cosf(F.cang) * F.cdist, left = 0.1f * sinf(F.cang) * F.cdist;
  const int was = F.pace.starts;
  if (v < 5.0f || !car_road_own(&odo, &sx) || !car_road_place(odo, sx, &at[0], &at[2], &yaw) || sinf(yaw) * c->body[8] + cosf(yaw) * c->body[10] < 0.2f) goto off;
  odo *= 0.001f, sx *= 0.001f;
  const float at_odo = ai_pace_at(&F.pace, odo, fwd, &at_sx, sx, left);
  if (!car_road_from(1000.0f * at_odo, 1000.0f * at_sx, &road)) goto off;
  ai_pace_step(&F.pace, &road, obs, n_obs, odo, sx, v, fwd, left);
  if (F.pace.starts != was) F.pn = 0;
  if (!car_road_place(1000.0f * F.pace.g.odo, 1000.0f * F.pace.g.sx, &at[0], &at[2], &yaw)) goto off;
  memcpy(F.pp[0], F.pp[1], sizeof F.pp[0]), memcpy(F.pp[1], at, sizeof at);
  if (!F.pn) memcpy(F.pp[0], at, sizeof at);
  F.pn = 1;
  return;
off:
  F.pace.on = F.pn = 0;
}
static int trail_at(const float *cp, float back, float *p, float *yaw) { /* the car's way, that far behind it */
  const float *a = cp;
  for (int i = F.ntrail - 1; i >= 0; --i) {
    const float *b = F.trail[i], d = sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2]));
    if (d >= back && d > 0.5f) {
      for (int k = 0; k < 3; ++k) p[k] = a[k] + (b[k] - a[k]) * back / d;
      *yaw = atan2f(a[0] - b[0], a[2] - b[2]);
      return 1;
    }
    back -= d, a = b;
  }
  return 0;
}
static void chase_cam(car_state *c, float dt, float sdt, float alpha, const float *cp, float yc, float *eye) {
  const float ups = car_ups(c), go = clampf(ups / 416.0f, 0.0f, 1.2f), t = F.rclk, top[3] = { cp[0], cp[1] + 8.0f, cp[2] };
  float rel[3], q[3], qy;
  int src = P_NOSE;
  if (F.snap) F.ntrail = 0, F.pace.on = F.pn = 0;
  if (!F.ntrail || hypotf(cp[0] - F.trail[F.ntrail - 1][0], cp[2] - F.trail[F.ntrail - 1][2]) >= TRAIL_STEP) {
    if (F.ntrail == TRAIL) memmove(F.trail, F.trail + 1, sizeof F.trail - sizeof F.trail[0]), F.ntrail--;
    memcpy(F.trail[F.ntrail++], cp, sizeof F.trail[0]);
  }
  if (F.snap || fabsf(wrap_pi(yc - F.cyl)) > 1.2f) F.cyl = yc;
  F.cyl = wrap_pi(F.cyl + wrap_pi(yc - F.cyl) * ease(fabsf(dt), 1.0f / CHASE_LAG_T));
  if (F.snap) F.hx[0] = F.cang, F.hx[1] = F.cdist, F.hx[2] = F.cup, F.cw[0] = F.cw[1] = F.cw[2] = 0.0f;
  const float to[3] = { F.hx[0] + wrap_pi(F.cang - F.hx[0]), F.cdist, F.cup }, h = fminf(sdt, 0.1f);
  for (int i = 0; i < 3; ++i) F.cw[i] += (9.0f * (to[i] - F.hx[i]) - 6.0f * F.cw[i]) * h, F.hx[i] += F.cw[i] * h; /* (a soft start and end) */
  if (F.pn && !F.replay) { /* its driver: the height is the map's under it */
    for (int i = 0; i < 3; i += 2) q[i] = F.pp[0][i] + (F.pp[1][i] - F.pp[0][i]) * clampf(alpha, 0.0f, 1.0f), rel[i] = q[i] - cp[i];
    const float over[3] = { q[0], cp[1] + (F.psrc == P_ACE ? F.pdy : 0.0f) + 20.0f, q[2] };
    const float want = camhit_ground(over, 80.0f, &qy) ? qy - cp[1] : F.psrc == P_ACE ? F.pdy : 0.0f;
    F.pdy = F.psrc == P_ACE ? F.pdy + (want - F.pdy) * ease(fabsf(dt), 8.0f) : want;
    rel[1] = F.pdy, src = P_ACE;
  } else {
    const float ang = F.hx[0] + 0.05f * go * sinf(t * 0.53f), r = F.hx[1] * (1.0f + 0.06f * go * (sinf(t * 0.81f) + 0.7f * sinf(t * 0.37f))), fwd = cosf(ang) * r, left = sinf(ang) * r;
    rel[0] = sinf(F.cyl) * fwd + cosf(F.cyl) * left, rel[1] = 0.0f, rel[2] = cosf(F.cyl) * fwd - sinf(F.cyl) * left;
    if (ups > 50.0f && (F.replay ? road_fn && road_fn(fwd / ups, fwd, q, &qy) && isfinite(q[1]) : fwd < 0.0f && trail_at(cp, -fwd, q, &qy)))
      rel[0] = q[0] + cosf(qy) * left - cp[0], rel[1] = q[1] - cp[1], rel[2] = q[2] - sinf(qy) * left - cp[2], src = P_WAY;
  }
  { /* past the car it goes over the roof, not through it */
    const float *B = c->body, x = rel[0] * B[0] + rel[2] * B[2], z = rel[0] * B[8] + rel[2] * B[10], e = clampf(1.0f - sqrtf(x * x / (24.0f * 24.0f) + z * z / (40.0f * 40.0f)), 0.0f, 1.0f);
    rel[1] += F.hx[2] + 22.0f * e * (2.0f - e);
  }
  for (int i = 0; i < 3; ++i) { /* somebody else places it now: from where it is */
    F.perr[i] = F.snap ? 0.0f : (src != F.psrc ? F.prel[i] - rel[i] : F.perr[i]) * (1.0f - ease(sdt, 2.5f));
    F.prel[i] = rel[i] + F.perr[i], eye[i] = cp[i] + F.prel[i];
  }
  F.psrc = src;
  eye[1] += go * (0.16f * sinf(t * 23.0f) + 0.12f * sinf(t * 31.0f) + 0.25f * sinf(t * 7.0f)); /* (its road's bumps) */
  kept_free(top, eye, sdt);
}

void freecam_apply(car_state *c, double t) {
  if (!F.active) return;
  const int m = cam_now();
  if (!F.replay) { /* (the car's own camera is there anew after each step only) */
    if (memcmp(c->cam_view, F.wrote, sizeof F.wrote)) memcpy(F.own_view, c->cam_view, sizeof F.own_view), memcpy(F.own_pos, c->cam_pos, sizeof F.own_pos), F.own_fov = c->cam_fov, F.own_near = c->cam_near;
    if (m == M_DRIVEN) memcpy(c->cam_view, F.own_view, sizeof F.own_view), memcpy(c->cam_pos, F.own_pos, sizeof F.own_pos), c->cam_fov = F.own_fov, c->cam_near = F.own_near, c->view = F.view_saved, c->mirror = 0;
  }
  const float sdt = F.sdt; /* the picture's seconds, for what a button moves; dt: the car's, for what follows it (it goes back in a replay run back) */
  const float alpha = (float)(t * 60.0 - (double)c->lamp_tick + 1.0); /* (of the way to the newest step) */
  if (F.replay) t = F.rt;
  float dt = (float)(t - F.ct);
  F.sdt = 0.0f, F.ct = t;
  if (F.snap || fabsf(dt) > 0.5f) F.snap = 1, dt = 0.0f;
  float cp[3], yc, eye[3], yaw, pitch;
  car_frame(c, cp, &yc);
  { /* the map round the camera, the car, and TRACKSIDE's next place */
    float at[15], y;
    int n = 2;
    memcpy(at, cp, sizeof cp), memcpy(at + 3, F.pos, sizeof cp);
    if (m == M_TRACK || F.mode == M_DIRECTOR)
      for (; n < 5; ++n) {
        way_ahead(cp, yc, fmaxf(car_ups(c), 60.0f), (float)(n - 1) * TRACK_AHEAD / 3.0f, at + 3 * n, &y);
        if (!isfinite(at[3 * n + 1])) at[3 * n + 1] = cp[1];
      }
    camhit_near(at, n, 250.0f);
  }
  track_car(cp, dt);
  const float mid[3] = { cp[0], cp[1] + 6.0f, cp[2] }, top[3] = { cp[0], cp[1] + 8.0f, cp[2] };
  switch (m) {
  case M_DRIVEN: case M_TRACK: own_cam(c, m, dt); break;
  case M_MOUNT: mount_view(c); break;
  case M_ORBIT: {
    const float tg[3] = { cp[0], cp[1] + F.th, cp[2] }, ce = cosf(F.el);
    eye[0] = tg[0] + F.dist * sinf(F.az) * ce;
    eye[1] = tg[1] + F.dist * sinf(F.el);
    eye[2] = tg[2] + F.dist * cosf(F.az) * ce;
    kept_free(top, eye, sdt);
    aim(eye, tg, &yaw, &pitch);
    put_angles(c, eye, yaw, pitch);
    break;
  }
  case M_FOLLOW: {
    const float sy = sinf(yc), cy = cosf(yc);
    eye[0] = cp[0] + F.loc[0] * -cy + F.loc[2] * sy;
    eye[1] = cp[1] + F.loc[1];
    eye[2] = cp[2] + F.loc[0] * sy + F.loc[2] * cy;
    if (F.loc[0] * F.loc[0] + F.loc[1] * F.loc[1] + F.loc[2] * F.loc[2] < 300.0f * 300.0f) kept_free(top, eye, sdt);
    else moved(eye, NULL, (const float[3]){ 0, 0, 0 }); /* (flown far off: only not in a wall) */
    put_angles(c, eye, wrap_pi(yc + F.ryaw), F.pitch);
    break;
  }
  case M_CHASE:
    chase_cam(c, dt, sdt, alpha, cp, yc, eye);
    aim(eye, mid, &yaw, &pitch);
    put_angles(c, eye, wrap_pi(yaw + F.oy), clampf(pitch + F.op, -1.5f, 1.5f));
    break;
  case M_HELI: {
    late(F.hx, cp, dt, HELI_LAG), late(F.ax, mid, dt, 2.5f);
    if (F.snap) F.cyl = yc;
    F.cyl = wrap_pi(F.cyl + wrap_pi(yc - F.cyl) * ease(fabsf(dt), 0.4f));
    const float a = F.cyl + 3.14159265f + F.haz + 0.18f * sinf(F.rclk * 0.21f);
    eye[0] = F.hx[0] + sinf(a) * F.hdist, eye[1] = F.hx[1] + F.hup + 6.0f * sinf(F.rclk * 0.6f), eye[2] = F.hx[2] + cosf(a) * F.hdist;
    /* What hides the car for a moment is let go by. For longer (a tunnel, a deck over the road) it cuts to a low place behind the car, and rises again when the sky is free. */
    if (F.snap) F.lyaw = yc;
    F.lyaw = wrap_pi(F.lyaw + wrap_pi(yc - F.lyaw) * ease(fabsf(dt), 2.5f));
    float low[3] = { cp[0] - sinf(F.lyaw) * HELI_LOW, cp[1] + 32.0f, cp[2] - cosf(F.lyaw) * HELI_LOW }, x = camhit_way(top, low, BALL);
    for (int i = 0; i < 3; ++i) low[i] = top[i] + (low[i] - top[i]) * x;
    const int hidden = solid() && camhit_way(top, eye, BALL) < 1.0f;
    if (F.snap) F.arm = hidden ? 0.0f : 1.0f, F.hid = F.seen = 0.0f;
    F.hid = hidden ? F.hid + fabsf(dt) : 0.0f, F.seen = !hidden && camhit_ray(low, eye) >= 1.0f ? F.seen + fabsf(dt) : 0.0f;
    if (F.hid > (F.arm >= 0.999f ? HELI_WAIT : 0.0f)) F.arm = 0.0f;
    else if (F.arm > 0.0f || F.seen > 1.2f || !solid()) F.arm = fminf(1.0f, F.arm + 0.3f * fabsf(dt));
    x = F.arm * F.arm * (3.0f - 2.0f * F.arm);
    float at[3];
    for (int i = 0; i < 3; ++i) eye[i] = low[i] + (eye[i] - low[i]) * x, at[i] = mid[i] + (F.ax[i] - mid[i]) * x;
    aim(eye, at, &yaw, &pitch);
    put_angles(c, eye, wrap_pi(yaw + F.oy), clampf(pitch + F.op, -1.5f, 1.5f));
    c->cam_fov = lens_at(F.fov, powf(2.8f, 1.0f - x)); /* (near: wider) */
    break;
  }
  case M_SHOWCASE: showcase_cam(c, dt, sdt, cp, yc, top); break;
  case M_TRIPOD:
    late(F.ax, mid, dt, TRIPOD_LAG);
    aim(F.tp, F.ax, &yaw, &pitch);
    put_angles(c, F.tp, wrap_pi(yaw + F.oy), clampf(pitch + F.op, -1.5f, 1.5f));
    break;
  default: put_angles(c, F.pos, F.yaw, F.pitch); break; /* (the ones that fly) */
  }
  F.snap = 0;
  if (handheld) { /* a hand's sway, over any of them */
    const float t = F.clock, a = HAND_A[handheld] * clampf(F.fov, 0.35f, 1.2f);
    sway(c->cam_view, 0, 2, a * (sinf(t * 1.1f) + 0.6f * sinf(t * 2.7f + 1.0f) + 0.25f * sinf(t * 7.9f)));
    sway(c->cam_view, 1, 2, a * (sinf(t * 1.4f + 2.0f) + 0.5f * sinf(t * 3.3f) + 0.25f * sinf(t * 9.1f + 1.0f)));
    sway(c->cam_view, 0, 1, a * 0.6f * (sinf(t * 0.9f + 4.0f) + 0.4f * sinf(t * 2.2f)));
  }
  memcpy(F.wrote, c->cam_view, sizeof F.wrote);
}

/* ---- the drawing (docs/dev/UI_REFERENCE.md §3, §4C): the port's rounded buttons, orange for what is on, white outlined text ---- */
#define INK 1.0f /* times px: the letters' ink sits so far right in their cells (hud.bin's font: 3 to 14 of an advance of 12) */
static void text_mid(const char *s, float cx, float cy, float px, float a) { hud_ui_text(s, cx - 0.5f * hud_ui_text_width(s, px) - INK * px, cy - 3.5f * px, px, 1.0f, 1.0f, 1.0f, a); }
static void draw_key(const char *k, float x, float cy) { /* a key's name on a small cap */
  const float w = key_w(k);
  if (*k <= 4) {
    static const float AT[4][2] = { { 8, 0 }, { 0, 8 }, { 0, -8 }, { -8, 0 } };
    hud_ui_rrect(x, cy - 0.5f * w, w, w, 0.5f * w, 0.0f, 0.0f, 0.0f, 0.55f);
    for (int i = 0; i < 4; ++i) {
      const int on = *k == 1 + i;
      const float d = on ? 5.0f : 3.0f;
      hud_ui_rrect(x + 0.5f * w + AT[i][0] - d, cy + AT[i][1] - d, 2.0f * d, 2.0f * d, d, 1.0f, 1.0f, 1.0f, on ? 1.0f : 0.5f);
    }
    return;
  }
  hud_ui_rrect(x, cy - 10.0f, w, 20.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.55f);
  hud_ui_srrect(x, cy - 10.0f, w, 20.0f, 5.0f, 1.5f, 1.0f, 1.0f, 1.0f, 0.55f);
  hud_ui_text(k, x + 6.0f - INK * KEY_PX, cy - 6.0f, KEY_PX, 1.0f, 1.0f, 1.0f, 0.95f);
}
static void draw_label(const item *q) { /* the key and the text in the middle, smaller where they do not fit */
  const float kw = q->key ? key_w(q->key) + (q->label[0] ? 8.0f : 0.0f) : 0.0f, room = q->w - kw - 12.0f, cy = q->y + 0.5f * q->h;
  float px = U.px, w = hud_ui_text_width(q->label, px);
  if (w > room) px *= room / w, w = room;
  const float x = q->x + 0.5f * (q->w - kw - w);
  if (q->key) draw_key(q->key, x, cy);
  hud_ui_text(q->label, x + kw - INK * px, cy - 3.5f * px, px, 1.0f, 1.0f, 1.0f, 1.0f);
}
static void draw_row(const item *q) { /* as draw_optlist's (src/menu.c) */
  const float vw = 160.0f, vx = q->x + q->w - vw - 14.0f, cy = q->y + 0.5f * q->h, vh = q->h - 12.0f;
  hud_ui_rect(q->x, q->y, q->w, q->h, 0, 0, 0, q->icon & 1 ? 0.58f : 0.68f);
  if (q->on) {
    hud_ui_rect(q->x, q->y, q->w, q->h, 0.55f, 0.22f, 0.0f, 0.5f);
    hud_ui_rect(q->x, q->y, 6.0f, q->h, 1.0f, 0.42f, 0.05f, 1.0f);
    hud_ui_rect(q->x, q->y + q->h - 2.0f, q->w, 2.0f, 1.0f, 0.42f, 0.05f, 0.85f);
  }
  hud_ui_text(q->cap, q->x + 18.0f, cy - 3.5f * U.px, U.px, 1, 1, 1, 1);
  if (q->key) draw_key(q->key, vx - 10.0f - key_w(q->key), cy);
  if (row_acts(q->id - I_ROW)) hud_ui_button(vx, cy - 0.5f * vh, vw, vh, 0);
  else {
    hud_ui_rect(vx, cy - 0.5f * vh, vw, vh, 0.35f, 0.15f, 0.0f, 0.9f);
    hud_ui_rect(vx, cy + 0.5f * vh - 2.0f, vw, 2.0f, 1.0f, 0.42f, 0.05f, 1.0f);
    for (int d = -1; d < 2; d += 2) {
      const float tx = d < 0 ? vx + 10.0f : vx + vw - 10.0f, bx = tx - (float)d * 9.0f;
      hud_ui_tri(tx, cy, bx, cy - 9.0f, bx, cy + 9.0f, 1.0f, 0.55f, 0.15f, 1.0f);
    }
  }
  text_mid(q->label, vx + 0.5f * vw, cy, U.px - 0.2f, 1.0f);
}
static void draw_round(const item *q) {
  const float r = 0.5f * q->w, cx = q->x + r, cy = q->y + r;
  const int rec = q->id == I_REC;
  hud_ui_rrect(q->x, q->y, q->w, q->w, r, 0.0f, 0.0f, 0.0f, 0.45f);
  hud_ui_srrect(q->x, q->y, q->w, q->w, r, rec ? 3.0f : 4.0f, 1.0f, 1.0f, 1.0f, 0.95f);
  if (!rec) hud_ui_rrect(q->x + 8.0f, q->y + 8.0f, q->w - 16.0f, q->w - 16.0f, r - 8.0f, 1.0f, 1.0f, 1.0f, 0.95f);
  else if (F.rec) hud_ui_rrect(cx - 12.0f, cy - 12.0f, 24.0f, 24.0f, 4.0f, 0.95f, 0.12f, 0.1f, 1.0f); /* (recording: the stop square) */
  else hud_ui_rrect(cx - 18.0f, cy - 18.0f, 36.0f, 36.0f, 18.0f, 0.95f, 0.12f, 0.1f, 1.0f);
  if (q->key) draw_key(q->key, cx - 0.5f * key_w(q->key), rec ? q->y - 16.0f : q->y + q->w + 16.0f);
  if (rec && F.rec) { /* the recording's clock, over its button */
    char t[24];
    const int sec = (int)F.rec_s;
    snprintf(t, sizeof t, "REC %02d:%02d", sec / 60, sec % 60);
    float x, y, w, h;
    rec_clock(q, &x, &y, &w, &h);
    hud_ui_button(x, y, w, h, 1);
    text_mid(t, x + 0.5f * w, y + 0.5f * h, 2.4f, 1.0f);
  }
}
static void draw_item(const item *q) {
  switch (q->kind) {
  case K_ROW: draw_row(q); return;
  case K_ROUND: draw_round(q); return;
  case K_ARROW: {
    const float cx = q->x + 0.5f * q->w, d = (float)q->icon, c = q->y + 0.5f * q->h - d * 8.0f;
    hud_ui_button(q->x, q->y, q->w, q->h, q->on);
    hud_ui_tri(cx - 15.0f, c + d * 6.0f, cx + 15.0f, c + d * 6.0f, cx, c + d * 23.0f, 1, 1, 1, 1);
    text_mid(q->label, cx, c - d * 8.0f, 2.0f, 1.0f);
    return;
  }
  case K_GROUP: case K_CAM: {
    const float kw = q->key ? key_w(q->key) + 14.0f : 0.0f, w = q->w - kw, cx = q->x + kw + 0.5f * w, cy = q->y + 0.5f * q->h;
    if (q->key) draw_key(q->key, q->x + 8.0f, cy);
    if (q->on) hud_ui_button(q->x + kw + 2.0f, q->y + 3.0f, w - 4.0f, q->h - 6.0f, 1);
    float px = U.px;
    if (hud_ui_text_width(q->label, px) > w - 12.0f) px *= (w - 12.0f) / hud_ui_text_width(q->label, px);
    text_mid(q->label, cx, cy, px, q->on ? 1.0f : 0.85f);
    if (q->icon) hud_ui_rect(q->x + kw + 14.0f, q->y + q->h - 9.0f, w - 28.0f, 2.0f, 1, 1, 1, 0.9f); /* (its row is open) */
    return;
  }
  case K_COL: hud_ui_text(q->cap, q->x + 2.0f, q->y - 18.0f, 1.8f, 1, 1, 1, 1); /* fall through */
  default:
    if (q->id != I_ZOOM) hud_ui_button(q->x, q->y, q->w, q->h, q->on);
    draw_label(q);
  }
}
static void draw_box(const item *it, int n, int kind) {
  float x, y, w, h;
  if (!box_of(it, n, kind, &x, &y, &w, &h)) return;
  if (kind == K_COL) hud_ui_rrect(x, y, w, h, 12.0f, 0, 0, 0, 0.38f);
  else hud_ui_button(x, y, w, h, 0);
}
static void draw_stick(float x0, float y0, float x, float y) {
  hud_ui_srrect(x0 - STICK_R, y0 - STICK_R, 2.0f * STICK_R, 2.0f * STICK_R, STICK_R, 3.0f, 1.0f, 1.0f, 1.0f, 0.35f);
  float dx = x - x0, dy = y - y0, l = sqrtf(dx * dx + dy * dy);
  if (l > STICK_R) dx *= STICK_R / l, dy *= STICK_R / l;
  hud_ui_rrect(x0 + dx - 32.0f, y0 + dy - 32.0f, 64.0f, 64.0f, 32.0f, 1.0f, 1.0f, 1.0f, 0.45f);
}
static void draw_cross(void) {
  float cx, cy;
  cross_at(&cx, &cy);
  const float dx = F.mx - cx, dy = F.my - cy, l = F.t_move && F.cross ? sqrtf(dx * dx + dy * dy) : 0.0f, s = 60.0f, o = CROSS_R - s;
  for (int i = 0; i < 4; ++i) {
    const float ux = i == 0 ? -1.0f : i == 1 ? 1.0f : 0.0f, uy = i == 2 ? -1.0f : i == 3 ? 1.0f : 0.0f, x = cx + ux * (o + 0.5f * s), y = cy + uy * (o + 0.5f * s);
    hud_ui_button(x - 0.5f * s, y - 0.5f * s, s, s, l > 14.0f && dx * ux + dy * uy > 0.38f * l);
    hud_ui_tri(x + ux * 16.0f, y + uy * 16.0f, x - ux * 10.0f + uy * 16.0f, y - uy * 10.0f + ux * 16.0f, x - ux * 10.0f - uy * 16.0f, y - uy * 10.0f - ux * 16.0f, 1, 1, 1, 1);
  }
}
static void draw_timeline(void) {
  float x, y, w, h, bx, bw;
  bar_rect(&x, &y, &w, &h, &bx, &bw);
  const float k = F.rlen > 0.0f ? 1.0f / F.rlen : 0.0f, f = clampf(F.rt * k, 0.0f, 1.0f), cy = y + 0.5f * h;
  char t[16];
  hud_ui_rrect(x, y, w, h, 12.0f, 0, 0, 0, 0.5f);
  snprintf(t, sizeof t, "%d:%02d", (int)F.rt / 60, (int)F.rt % 60);
  text_mid(t, 0.5f * (x + bx), cy, U.px, 1.0f);
  snprintf(t, sizeof t, "%d:%02d", (int)F.rlen / 60, (int)F.rlen % 60);
  text_mid(t, x + w - 0.5f * (bx - x), cy, U.px, 1.0f);
  hud_ui_rrect(bx, cy - 5.0f, bw, 10.0f, 5.0f, 1, 1, 1, 0.3f);
  hud_ui_rrect(bx, cy - 5.0f, fmaxf(bw * f, 10.0f), 10.0f, 5.0f, 1.0f, 0.42f, 0.05f, 1.0f);
  if (F.mode == M_PATH)
    for (int i = 0; i < F.npt; ++i) hud_ui_rrect(bx + bw * F.pt[i].t * k - 4.0f, cy - 13.0f, 8.0f, 26.0f, 3.0f, 1.0f, 0.75f, 0.45f, 1.0f); /* (the path's points) */
  hud_ui_rrect(bx + bw * f - 11.0f, cy - 11.0f, 22.0f, 22.0f, 11.0f, 1, 1, 1, 1);
}
/* what no button shows: how this camera moves, by the input in use (keyboard, pad, touch) */
static const char *help_of(void) { /* (its %s: the pad's down and up, fast, reset) */
  static const char *const FLY[3] = { "WASD: MOVE   Q/E: DOWN/UP   ARROWS OR RIGHT DRAG: LOOK   SHIFT: FAST   Z/C: TILT", "STICKS: MOVE, LOOK   %s/%s: DOWN/UP   %s: FAST   %s: RESET", "ARROWS: MOVE   DRAG ANYWHERE: LOOK" };
  static const char *const GAME[3] = { "WASD: FLY   Q/E: DOWN/UP   ARROWS OR RIGHT DRAG: TURN, CAMERA   SHIFT: FAST", "LEFT STICK: FLY   RIGHT STICK: TURN, CAMERA   %s/%s: DOWN/UP   %s: FAST", "LEFT THUMB: FLY   RIGHT THUMB: TURN, CAMERA" };
  static const char *const REAL[3] = { "W/S: UP/DOWN   A/D: TURN   ARROWS: FLY   Q/E: CAMERA DOWN/UP   SHIFT: FAST", "LEFT STICK: UP/DOWN, TURN   RIGHT STICK: FLY   %s/%s: CAMERA DOWN/UP   %s: FAST", "LEFT THUMB: UP/DOWN, TURN   RIGHT THUMB: FLY   UP/DOWN: CAMERA" };
  static const char *const FPV[3] = { "W/S: FASTER/SLOWER   ARROWS OR RIGHT DRAG: TURN, DIVE, CLIMB   A/D: SLIDE THE NOSE", "LEFT STICK: FASTER, SLOWER   RIGHT STICK: TURN, DIVE, CLIMB", "LEFT THUMB: FASTER, SLOWER   RIGHT THUMB: TURN, DIVE, CLIMB" };
  static const char *const ROUND[3] = { "W/S: CLOSER/FURTHER   A/D: ROUND THE CAR   Q/E: DOWN/UP   ARROWS OR RIGHT DRAG: LOOK", "LEFT STICK: CLOSER, ROUND THE CAR   RIGHT STICK: LOOK   %s/%s: DOWN/UP", "UP AND DOWN: CLOSER, FURTHER   LEFT AND RIGHT: ROUND THE CAR" };
  static const char *const STICK[3] = { "WASD: MOVE   Q/E: DOWN/UP   ARROWS OR RIGHT DRAG: LOOK   SHIFT: FAST   Z/C: TILT", "STICKS: MOVE, LOOK   %s/%s: DOWN/UP   %s: FAST   %s: RESET", "LEFT THUMB: MOVE   RIGHT THUMB: LOOK" };
  const int s = F.src;
  switch (F.mode) {
  case M_DRONE: return sticks_real ? REAL[s] : GAME[s];
  case M_FPV: return FPV[s];
  case M_ORBIT: case M_CHASE: case M_HELI: return s == 2 && F.mode == M_ORBIT ? "LEFT THUMB: CLOSER, ROUND THE CAR   RIGHT THUMB: LOOK" : ROUND[s];
  case M_FOLLOW: return STICK[s];
  case M_DRIVEN: case M_TRACK: case M_DIRECTOR: case M_SHOWCASE: return "THIS CAMERA MOVES BY ITSELF";
  case M_PATH: if (F.npt < 2) return "MOVE THE CAMERA, ADD A POINT   MOVE ON, ADD THE NEXT"; break;
  }
  return FLY[s];
}
static const char *help_text(void) {
  static char t[120];
  const char *f = help_of();
  if (!strchr(f, '%')) return f;
  if (pad_kind >= FC_PAD_JOYCON_L) return "SL/SR: DOWN/UP   TO FLY, HOLD BOTH JOY-CONS OR USE A PRO CONTROLLER"; /* (one stick, which has the D-pad's work) */
  snprintf(t, sizeof t, f, pk(BP_LT), pk(BP_RT), pk(BP_LSTICK), pad_kind == FC_PAD_SWITCH ? "PRESS R STICK" : pk(BP_RSTICK));
  return t;
}

/* The lines over the bottom row, upward from it: the help or a message (which takes its place), then the followed car's. Between what is left and right of them, on two
 * lines where one is too long. How many; 0: none. */
typedef struct { char s[2][100]; int n; float px, x, y, w, h, a; } line;
static int lines(line *l) {
  int n = 0;
  float y = U.bot - GAP - (F.replay ? 34.0f + GAP : 0.0f);
  const float side = F.src != 2 || CAM[F.mode].ctl == C_NONE ? 0.0f : CAM[F.mode].ctl == C_ARROWS ? 288.0f + GAP : 84.0f + GAP;
  const float room = 2.0f * (512.0f - U.l - side); /* (as much on the right, so that they stay in the middle) */
  const int note = F.toast_t > 0.0f;
  for (int k = 0; k < 2; ++k) {
    const char *s = k ? F.info : note ? F.toast : help_text();
    if (F.hud && !F.hidden && (k || !note)) continue; /* (the race's HUD says it) */
    if (k ? F.cars < 2 || !F.info[0] || F.set : note ? 0 : F.help_t <= 0.0f || F.set) continue;
    line *q = &l[n++];
    *q = (line){ .n = 1, .px = k ? 2.2f : note ? 2.5f : F.src == 2 ? 2.4f : 1.9f, .a = k ? 1.0f : clampf((note ? F.toast_t : F.help_t) / 0.4f, 0.0f, 1.0f) };
    snprintf(q->s[0], sizeof q->s[0], "%s", s);
    const size_t len = strlen(q->s[0]);
    if (hud_ui_text_width(q->s[0], q->px) + 32.0f > room) { /* parted at the gap next to its middle */
      size_t at = 0;
      for (size_t i = 1; i + 3 < len; ++i)
        if (!strncmp(q->s[0] + i, "   ", 3) && labs((long)i - (long)len / 2) < labs((long)at - (long)len / 2)) at = i;
      if (at) snprintf(q->s[1], sizeof q->s[1], "%s", q->s[0] + at + 3), q->s[0][at] = 0, q->n = 2;
    }
    for (int i = 0; i < q->n; ++i) q->w = fmaxf(q->w, hud_ui_text_width(q->s[i], q->px));
    if (q->w + 32.0f > room) q->px *= (room - 32.0f) / q->w, q->w = room - 32.0f;
    q->w += 32.0f, q->h = 14.0f + (float)q->n * 7.0f * q->px + (q->n > 1 ? 9.0f : 0.0f);
    q->x = 512.0f - 0.5f * q->w, q->y = y - q->h, y = q->y - GAP;
  }
  return n;
}
static void draw_line(const line *l) {
  hud_ui_rrect(l->x, l->y, l->w, l->h, 8.0f, 0, 0, 0, 0.55f * l->a);
  for (int i = 0; i < l->n; ++i) text_mid(l->s[i], 512.0f, l->y + 7.0f + 3.5f * l->px + (float)i * (7.0f * l->px + 9.0f), l->px, 0.95f * l->a);
}

void freecam_draw(void) {
  if (!F.active) return;
  hud_ui_begin(1024.0f, 768.0f);
  ui_size();
  line l[2];
  const int nl = lines(l);
  if (F.hidden) { /* (nothing but the button, up only for a moment after a summon) */
    if (F.btn_t > 0.0f) {
      item q = { .id = I_HIDE, .on = 1, .label = "SHOW UI" };
      show_btn(&q.x, &q.y, &q.w, &q.h);
      draw_item(&q);
    }
    if (F.toast_t > 0.0f) draw_line(&l[0]);
  } else {
    item it[I_COUNT];
    const int n = layout(it);
    draw_box(it, n, K_COL), draw_box(it, n, K_GROUP), draw_box(it, n, K_ZOOM);
    if (F.src == 2 && CAM[F.mode].ctl == C_ARROWS) draw_cross();
    if (F.src == 2 && CAM[F.mode].ctl == C_STICKS) {
      if (F.t_move) draw_stick(F.mx0, F.my0, F.mx, F.my);
      else if (!F.set) draw_stick(stick_home(0), STICK_Y, stick_home(0), STICK_Y);
      if (F.t_look) draw_stick(F.lx0, F.ly0, F.lx, F.ly);
      else if (!F.set) draw_stick(stick_home(1), STICK_Y, stick_home(1), STICK_Y);
    }
    if (F.replay) draw_timeline();
    for (int i = 0; i < nl; ++i) draw_line(&l[i]);
    for (int i = n - 1; i >= 0; --i) { /* (what is first in the layout is over the rest) */
      if (i == n - 1 || it[i].kind != K_CAM || it[i + 1].kind == K_CAM) {
        draw_item(&it[i]);
        continue;
      }
      draw_box(it, n, K_CAM), draw_item(&it[i]);
    }
  }
  if (F.flash > 0.0f) hud_ui_rect(-600.0f, 0.0f, 2300.0f, 768.0f, 1.0f, 1.0f, 1.0f, F.flash / 0.18f * 0.7f); /* (the shutter's flash, over the scene only: the photo is taken before it) */
  hud_ui_end();
}
#endif
