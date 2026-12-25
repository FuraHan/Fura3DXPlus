/* Free Cam (v1.3.2), Full edition only: see freecam.h and docs/features/CAMERA_MODES.md §5.
 * World units are the arcade's: 0.1 m, +y up. Looking along +z at yaw 0; yaw grows toward +x. */
#ifndef FURA_LITE
#include "freecam.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bind.h"
#include "hud.h"

enum { M_DRONE, M_ORBIT, M_FOLLOW, M_DRIVEN, M_TRACK, M_COUNT }; /* (the last two in a replay and a race of several cars: the car's own camera, one by the road) */
static const char *const MODE_NAME[M_COUNT] = { "DRONE", "ORBIT", "FOLLOW", "DRIVEN", "TRACKSIDE" };
static const char *const RSPEED_NAME[3] = { "0.5X", "1X", "2X" };
static const float RSPEED[3] = { 0.5f, 1.0f, 2.0f };
static const char *const SPEED_NAME[3] = { "SLOW", "NORMAL", "FAST" };
static const char *const AUTO_NAME[3] = { "OFF", "PILOT", "CPU" };
static const char *const CPU_NAME[5] = { "EASY", "NORMAL", "HARD", "EXPERT", "ACE" }; /* (the local match's CPU levels) */
static int cpu_diff = 4; /* AUTO: CPU's level, the highest to start with; kept between visits */
static const float SPEED_UPS[3] = { 80.0f, 250.0f, 700.0f }; /* units a second */

enum { PL_MODE, PL_CAR, PL_SCENE, PL_AUTO, PL_CPU, PL_FOV_OUT, PL_FOV, PL_FOV_IN, PL_SPEED, PL_LEVEL, PL_RESET, PL_HIDE, PL_EXIT, PL_COUNT };
enum { PAD_LB = 1, PAD_RB = 2, PAD_LT = 4, PAD_RT = 8, PAD_DL = 16, PAD_DR = 32, PAD_L3 = 64 };

#define FOV_MIN 0.30f
#define FOV_MAX 2.10f
#define PILL_PX 2.4f
#define STICK_R 100.0f /* layout points from the stick's base to full tilt */

static struct {
  int active, mode, moving, auto_mode, allow_auto, speed, hidden, src, exit_req;
  int view_saved, mirror_saved, mode_req, reset_req;
  float pos[3], yaw, pitch, roll, fov, fov0;
  float vel[3];
  float az, el, dist, th;  /* orbit: round the car at this angle, height, distance; the target's height over the car */
  float loc[3], ryaw;      /* follow: the offset in the car's heading frame (right, up, forward) and the yaw against its heading */
  float cp[3], cyaw;       /* the car as the step last saw it */
  unsigned keys, pad;
  float mdx, mdy, wheel;
  void *t_move, *t_look, *t_pill;
  float mx0, my0, mx, my, lx0, ly0, lx, ly; /* the touch sticks: base and knob */
  int pill_held, up_held, dn_held;
  int cap_req, rec;
  int replay, playing, rspeed, bar_held; /* the replay: on, running, its speed 0..2, the timeline held by a finger */
  float rt, rlen;          /* its time and length, seconds */
  float te[3];             /* trackside: where the camera stands (te[1] < -1e8: not yet) */
  float tside;             /* trackside: the side it takes next, +1 / -1 */
  float rec_s, flash;
  float clock, btn_t, last_tap, mt0, lt0; /* seconds: the clock, the SHOW UI button's time left, the last tap, when the stick fingers touched down */
  int cars, car, watch;    /* how many cars can be followed (0: only one's own), the one followed, a spectator */
  float own_view[16], own_pos[3], own_fov, own_near; /* the followed car's own camera, as its last step left it (DRIVEN) */
  float wrote[16];         /* the view written over it */
  char info[80];
  char toast[32];
} F;

typedef struct { int id, dis; float x, y, w, h; char label[28]; } pill;

static float wrap_pi(float a) {
  while (a > 3.14159265f) a -= 6.28318531f;
  while (a < -3.14159265f) a += 6.28318531f;
  return a;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void say(const char *s) { snprintf(F.toast, sizeof F.toast, "%s", s); }
static float shape(float v) { /* the dead zone, then a curve for fine control near the middle */
  float a = fabsf(v);
  if (a < 0.12f) return 0.0f;
  a = (a - 0.12f) / 0.88f;
  return (v < 0 ? -1.0f : 1.0f) * a * (0.35f + 0.65f * a);
}

int freecam_active(void) { return F.active; }
int freecam_car(void) { return F.active ? F.car : 0; }
int freecam_driven(void) { return F.active && !F.replay && F.mode == M_DRIVEN; }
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
const char *freecam_take_toast(void) {
  static char out[32];
  if (!F.toast[0]) return NULL;
  memcpy(out, F.toast, sizeof out);
  F.toast[0] = 0;
  return out;
}
void freecam_request_exit(void) { if (F.active) F.exit_req = 1; }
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
  F.pill_held = -1;
  F.last_tap = -9.0f;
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
  F.mode = M_DRIVEN, F.te[1] = -1e9f, F.tside = 1.0f;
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
  F.te[1] = -1e9f, F.tside = 1.0f;
  if (!watch) return;
  F.moving = 1, F.mode = M_FOLLOW;
  F.loc[0] = 0.0f, F.loc[1] = 18.0f, F.loc[2] = -45.0f, F.pitch = -0.25f; /* (reset_view's) */
  say("SPECTATE");
}

/* ---- the three modes' frames, entered from the pose the last one left ---- */
static void car_frame(const car_state *c, float *cp, float *yaw) {
  cp[0] = c->body[12], cp[1] = c->body[13], cp[2] = c->body[14];
  *yaw = atan2f(c->body[8], c->body[10]);
}
static void enter_mode(int m, const car_state *c) {
  float cp[3], yc;
  car_frame(c, cp, &yc);
  if (F.mode == M_TRACK) F.fov = F.fov0; /* (its long lens stays there) */
  if (m == M_ORBIT) {
    const float d[3] = { F.pos[0] - cp[0], F.pos[1] - (cp[1] + F.th), F.pos[2] - cp[2] };
    F.dist = clampf(sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), 12.0f, 600.0f);
    F.el = asinf(clampf(d[1] / F.dist, -1.0f, 1.0f));
    F.az = atan2f(d[0], d[2]);
  } else if (m == M_FOLLOW) {
    const float d[3] = { F.pos[0] - cp[0], F.pos[1] - cp[1], F.pos[2] - cp[2] };
    const float sy = sinf(yc), cy = cosf(yc);
    F.loc[0] = d[0] * -cy + d[2] * sy; /* along the car's right (the view's x axis: forward x up) */
    F.loc[1] = d[1];
    F.loc[2] = d[0] * sy + d[2] * cy;
    F.ryaw = wrap_pi(F.yaw - yc);
  }
  else if (m == M_TRACK) F.te[1] = -1e9f, F.fov = clampf(0.7f, FOV_MIN, FOV_MAX); /* (a long lens, the camera put by the road at the next frame) */
  F.mode = m;
  F.vel[0] = F.vel[1] = F.vel[2] = 0.0f;
  char s[32];
  snprintf(s, sizeof s, "MODE: %s", MODE_NAME[m]);
  say(s);
}
static void reset_view(const car_state *c) {
  float cp[3], yc;
  car_frame(c, cp, &yc);
  if (F.mode >= M_DRIVEN) { /* (the trackside one stands somewhere new) */
    F.te[1] = -1e9f, F.roll = 0.0f;
    say("CAMERA RESET");
    return;
  }
  F.roll = 0.0f, F.fov = F.fov0;
  F.vel[0] = F.vel[1] = F.vel[2] = 0.0f;
  if (F.mode == M_DRONE) {
    F.pos[0] = cp[0] - sinf(yc) * 45.0f, F.pos[1] = cp[1] + 18.0f, F.pos[2] = cp[2] - cosf(yc) * 45.0f;
    F.yaw = yc, F.pitch = -0.25f;
  } else if (F.mode == M_ORBIT) {
    F.az = yc + 3.14159265f, F.el = 0.35f, F.dist = 48.0f, F.th = 8.0f;
  } else {
    F.loc[0] = 0.0f, F.loc[1] = 18.0f, F.loc[2] = -45.0f, F.ryaw = 0.0f, F.pitch = -0.25f;
  }
  say("CAMERA RESET");
}

void freecam_switch(car_state *from, const car_state *to) {
  from->view = F.view_saved, from->mirror = F.mirror_saved;
  memcpy(from->cam_view, F.own_view, sizeof F.own_view), memcpy(from->cam_pos, F.own_pos, sizeof F.own_pos), from->cam_fov = F.own_fov, from->cam_near = F.own_near;
  F.view_saved = to->view, F.mirror_saved = to->mirror;
  if (F.mode == M_DRONE) { /* (it flies on its own: to the new car; the others hang on the car anyway) */
    const float fov = F.fov;
    reset_view(to);
    F.fov = fov;
  }
  F.te[1] = -1e9f;
  char s[32];
  snprintf(s, sizeof s, "CAR: %dP", F.car + 1);
  say(s);
}

/* ---- the controls ---- */
static void next_car(int d) { F.car = (F.car + d + F.cars) % F.cars; }
static void cycle_auto(void) {
  if (F.replay) { /* (a replay's speed) */
    F.rspeed = (F.rspeed + 1) % 3;
    char s[32];
    snprintf(s, sizeof s, "REPLAY SPEED: %s", RSPEED_NAME[F.rspeed]);
    say(s);
    return;
  }
  if (!F.allow_auto) {
    say("AUTO NEEDS A STOCK ROAD");
    return;
  }
  F.auto_mode = (F.auto_mode + 1) % 3;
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
static void act_pill(int id) {
  switch (id) {
  case PL_MODE: F.mode_req = 1 + (F.mode + 1) % (F.replay || F.cars > 1 ? M_COUNT : M_DRIVEN); break; /* (+1: 0 means none) */
  case PL_CAR: next_car(1); break;
  case PL_SCENE: toggle_scene(); break;
  case PL_AUTO: cycle_auto(); break;
  case PL_CPU: {
    if (F.replay) {
      F.rt = 0.0f, F.playing = 1;
      say("FROM THE START");
      break;
    }
    cpu_diff = (cpu_diff + 1) % 5;
    char s[32];
    snprintf(s, sizeof s, "CPU LEVEL: %s", CPU_NAME[cpu_diff]);
    say(s);
    break;
  }
  case PL_FOV: F.fov = F.fov0; break;
  case PL_SPEED: F.speed = (F.speed + 1) % 3, say(SPEED_NAME[F.speed]); break;
  case PL_LEVEL: F.roll = 0.0f; break;
  case PL_RESET: F.reset_req = 1; break;
  case PL_HIDE:
    F.hidden = !F.hidden, F.btn_t = 0.0f;
    if (F.hidden) say("TAP TWICE TO SHOW UI");
    break;
  case PL_EXIT: F.exit_req = 1; break;
  }
}

void freecam_button(int bp, int down) {
  if (!F.active) return;
  F.src = 1;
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
  if (down && (bit & (PAD_DL | PAD_DR)) && F.cars > 1 && !(F.pad & PAD_L3)) { /* (with L3 held they roll, as they do alone) */
    next_car(bit == PAD_DR ? 1 : -1);
    return;
  }
  if (bit) {
    if (down && (F.pad & bit)) return; /* (a held trigger's axis says so again and again) */
    if (down) F.pad |= bit;
    else F.pad &= ~bit;
    if (F.watch) return; /* (nothing to drive) */
    if (down && (bp == BP_LB || bp == BP_RB) && (F.pad & (PAD_LB | PAD_RB)) == (PAD_LB | PAD_RB)) cycle_auto(); /* (both zoom bumpers: they cancel, so the chord only changes AUTO) */
    if (down && (bp == BP_LT || bp == BP_RT) && (F.pad & (PAD_LT | PAD_RT)) == (PAD_LT | PAD_RT)) { /* (down and up at once: the same, for the CPU pill) */
      if (F.replay || F.allow_auto) act_pill(PL_CPU);
      else say("AUTO NEEDS A STOCK ROAD");
    }
    return;
  }
  if (!down) return;
  switch (bp) {
  case BP_A: toggle_scene(); break;
  case BP_X: act_pill(PL_MODE); break;
  case BP_Y: act_pill(PL_HIDE); break;
  case BP_B: F.exit_req = 1; break;
  case BP_START: F.cap_req |= 1; break;
  case BP_BACK: F.cap_req |= 2; break;
  case BP_RSTICK: F.reset_req = 1; break;
  case BP_DUP: F.speed = F.speed < 2 ? F.speed + 1 : 2, say(SPEED_NAME[F.speed]); break;
  case BP_DDOWN: F.speed = F.speed > 0 ? F.speed - 1 : 0, say(SPEED_NAME[F.speed]); break;
  }
}

void freecam_key(int k, int down) {
  if (!F.active || k < 0 || k >= FC_K_COUNT) return;
  F.src = 0;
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
  case FC_K_MODE: act_pill(PL_MODE); break;
  case FC_K_SCENE: toggle_scene(); break;
  case FC_K_AUTO: if (!F.watch) cycle_auto(); break;
  case FC_K_HIDE: act_pill(PL_HIDE); break;
  case FC_K_RESET: F.reset_req = 1; break;
  case FC_K_EXIT: F.exit_req = 1; break;
  case FC_K_START: if (F.replay) act_pill(PL_CPU); break;
  case FC_K_PHOTO: F.cap_req |= 1; break;
  case FC_K_REC: F.cap_req |= 2; break;
  }
}

void freecam_mouse(float dx, float dy, float wheel) {
  if (!F.active) return;
  F.src = 0;
  F.mdx += dx, F.mdy += dy, F.wheel += wheel;
}

/* ---- the pills (drawn and tapped from one layout) ---- */
static int layout(pill *p) {
  const char *auto_s = !F.allow_auto ? "N/A" : AUTO_NAME[F.auto_mode];
  char lab[PL_COUNT][28];
  snprintf(lab[PL_MODE], 28, "MODE: %s", MODE_NAME[F.mode]);
  snprintf(lab[PL_CAR], 28, "CAR: %dP", F.car + 1);
  snprintf(lab[PL_SCENE], 28, "SCENE: %s", F.moving ? "MOVING" : "FROZEN");
  snprintf(lab[PL_AUTO], 28, "AUTO: %s", auto_s);
  snprintf(lab[PL_CPU], 28, "CPU: %s", CPU_NAME[cpu_diff]);
  if (F.replay) { /* (a replay: the same pills, the timeline's) */
    snprintf(lab[PL_SCENE], 28, "%s", F.playing ? "PLAYING" : "PAUSED");
    snprintf(lab[PL_AUTO], 28, "SPEED: %s", RSPEED_NAME[F.rspeed]);
    snprintf(lab[PL_CPU], 28, "FROM START");
  }
  snprintf(lab[PL_FOV_OUT], 28, "FOV -");
  snprintf(lab[PL_FOV], 28, "FOV %d", (int)(F.fov * 57.29578f + 0.5f));
  snprintf(lab[PL_FOV_IN], 28, "FOV +");
  snprintf(lab[PL_SPEED], 28, "SPEED: %s", SPEED_NAME[F.speed]);
  snprintf(lab[PL_LEVEL], 28, "LEVEL");
  snprintf(lab[PL_RESET], 28, "RESET");
  snprintf(lab[PL_HIDE], 28, "HIDE UI");
  snprintf(lab[PL_EXIT], 28, F.watch ? "PAUSE" : "EXIT");
  float x = 24.0f, y = 16.0f;
  for (int i = 0; i < PL_COUNT; ++i) {
    pill *q = &p[i];
    q->id = i, q->h = 34.0f;
    if (i == PL_CAR ? F.cars < 2 : F.watch && (i == PL_AUTO || i == PL_CPU)) { /* (not there: never hit, drawn off the screen) */
      q->x = q->y = -9999.0f, q->w = 0.0f, q->label[0] = 0, q->dis = 0;
      continue;
    }
    snprintf(q->label, sizeof q->label, "%s", lab[i]);
    q->w = hud_ui_text_width(q->label, PILL_PX) + 28.0f;
    if (x + q->w > 1000.0f) x = 24.0f, y += 42.0f;
    q->x = x, q->y = y;
    x += q->w + 8.0f;
    q->dis = F.replay ? 0 : (i == PL_AUTO && (!F.allow_auto || !F.moving)) || (i == PL_CPU && !F.allow_auto);
  }
  return PL_COUNT;
}
static int in_rect(float px, float py, float x, float y, float w, float h, float slack) {
  return px >= x - slack && px <= x + w + slack && py >= y - slack && py <= y + h + slack;
}
/* a replay's timeline, above the hints */
static void bar_rect(float *x, float *y, float *w, float *h) { *x = 24.0f, *y = 660.0f, *w = 976.0f, *h = 22.0f; }
static void bar_seek(float x) {
  float bx, by, bw, bh;
  bar_rect(&bx, &by, &bw, &bh);
  F.rt = clampf((x - bx) / bw, 0.0f, 1.0f) * F.rlen;
}
static void show_btn(float *x, float *y, float *w, float *h) { *x = 1024.0f - 150.0f, *y = 24.0f, *w = 126.0f, *h = 36.0f; }
/* a short touch with the controls hidden: the side edge, or a second tap in half a second, brings the SHOW UI button up for a while */
static void tapped(float x, float y) {
  if (!F.hidden) return;
  if (x < 48.0f || x > 976.0f) {
    F.btn_t = 3.0f;
  } else if (F.clock - F.last_tap < 0.5f) {
    F.btn_t = 3.0f, F.last_tap = -9.0f;
  } else {
    F.last_tap = F.clock;
  }
}
/* the camera buttons on the right edge, like a phone's: the shutter (round, big) and the record button above it */
static void cap_btn(int rec, float *cx, float *cy, float *r) { *cx = 936.0f, *cy = rec ? 330.0f : 430.0f, *r = rec ? 32.0f : 46.0f; }
static int in_circle(float x, float y, float cx, float cy, float r) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r; }
static void alt_btn(int up, float *x, float *y, float *w, float *h) { *x = 24.0f, *y = up ? 430.0f : 506.0f, *w = 96.0f, *h = 64.0f; }

int freecam_touch(void *id, int phase, float x, float y) {
  if (!F.active) return 0;
  F.src = 2;
  if (phase == TOUCH_BEGAN) {
    float bx, by, bw, bh;
    if (F.hidden) {
      show_btn(&bx, &by, &bw, &bh);
      if (F.btn_t > 0.0f && in_rect(x, y, bx, by, bw, bh, 8.0f)) {
        F.hidden = 0, F.btn_t = 0.0f;
        return 1;
      }
    } else {
      pill p[PL_COUNT];
      int n = layout(p);
      for (int i = 0; i < n; ++i)
        if (in_rect(x, y, p[i].x, p[i].y, p[i].w, p[i].h, 5.0f)) {
          if (p[i].dis) {
            say(!F.allow_auto ? "AUTO NEEDS A STOCK ROAD" : "SET THE SCENE TO MOVING");
            return 1;
          }
          if (i == PL_FOV_OUT || i == PL_FOV_IN) F.pill_held = i, F.t_pill = id;
          else act_pill(i);
          return 1;
        }
      float cx, cy, cr;
      for (int rec = 0; rec < 2; ++rec) {
        cap_btn(rec, &cx, &cy, &cr);
        if (in_circle(x, y, cx, cy, cr + 8.0f)) {
          F.cap_req |= rec ? 2 : 1;
          return 1;
        }
      }
      if (F.replay) {
        bar_rect(&bx, &by, &bw, &bh);
        if (in_rect(x, y, bx, by, bw, bh, 12.0f)) {
          F.bar_held = 1, F.t_pill = id;
          bar_seek(x);
          return 1;
        }
      }
      alt_btn(1, &bx, &by, &bw, &bh);
      if (in_rect(x, y, bx, by, bw, bh, 4.0f)) {
        F.up_held = 1, F.t_pill = id;
        return 1;
      }
      alt_btn(0, &bx, &by, &bw, &bh);
      if (in_rect(x, y, bx, by, bw, bh, 4.0f)) {
        F.dn_held = 1, F.t_pill = id;
        return 1;
      }
    }
    if (x < 512.0f && !F.t_move) F.t_move = id, F.mx0 = F.mx = x, F.my0 = F.my = y, F.mt0 = F.clock;
    else if (x >= 512.0f && !F.t_look) F.t_look = id, F.lx0 = F.lx = x, F.ly0 = F.ly = y, F.lt0 = F.clock;
  } else if (phase == TOUCH_MOVED) {
    if (id == F.t_move) F.mx = x, F.my = y;
    if (id == F.t_look) F.lx = x, F.ly = y;
    if (id == F.t_pill && F.bar_held) bar_seek(x);
  } else {
    if (id == F.t_move) {
      if (fabsf(F.mx - F.mx0) + fabsf(F.my - F.my0) < 24.0f && F.clock - F.mt0 < 0.3f) tapped(F.mx0, F.my0);
      F.t_move = NULL;
    }
    if (id == F.t_look) {
      if (fabsf(F.lx - F.lx0) + fabsf(F.ly - F.ly0) < 24.0f && F.clock - F.lt0 < 0.3f) tapped(F.lx0, F.ly0);
      F.t_look = NULL;
    }
    if (id == F.t_pill) F.t_pill = NULL, F.pill_held = -1, F.up_held = F.dn_held = F.bar_held = 0;
  }
  return 1;
}

/* ---- the step: the controls into the camera's parameters ---- */
static void look_dirs(float yaw, float pitch, float f[3], float s[3]) {
  const float cp = cosf(pitch);
  f[0] = sinf(yaw) * cp, f[1] = sinf(pitch), f[2] = cosf(yaw) * cp;
  s[0] = -cosf(yaw), s[1] = 0.0f, s[2] = sinf(yaw); /* forward x up: the view's x axis */
}

void freecam_step(float dt, const car_state *c, const float *ax) {
  if (!F.active) return;
  if (dt > 0.1f) dt = 0.1f;
  if (dt < 0.0f) dt = 0.0f;
  F.clock += dt;
  if (F.btn_t > 0.0f) F.btn_t -= dt;
  if (F.flash > 0.0f) F.flash -= dt;
  car_frame(c, F.cp, &F.cyaw);
  if (F.replay) { /* the timeline: running at its speed, and the scrub keys and D-pad (8 s a second) */
    const float sk = (float)(((F.keys >> FC_K_SCRUB_FWD) & 1) - ((F.keys >> FC_K_SCRUB_BACK) & 1) + ((F.pad & PAD_DR) ? 1 : 0) - ((F.pad & PAD_DL) ? 1 : 0)) * 8.0f;
    F.rt += dt * ((F.playing ? RSPEED[F.rspeed] : 0.0f) + sk);
    if (F.rt < 0.0f) F.rt = 0.0f;
    if (F.rt >= F.rlen) F.rt = F.rlen, F.playing = 0;
  }
  if (F.mode_req) enter_mode(F.mode_req - 1, c), F.mode_req = 0;
  if (F.reset_req) reset_view(c), F.reset_req = 0;

  /* the controls: move (right, up, forward), look (turn right, up), zoom (in +), roll (right +) */
  float mv[3] = { 0, 0, 0 }, lk[2] = { 0, 0 }, zm = 0.0f, rl = 0.0f;
  const unsigned k = F.keys;
#define KEY(id) ((int)((k >> (id)) & 1u)) /* (an int: an unsigned difference would wrap to a huge positive, both directions going the same way) */
  if (ax) {
    mv[0] += shape(ax[AXIS_LEFTX]);
    mv[2] -= shape(ax[AXIS_LEFTY]);
    lk[0] += shape(ax[AXIS_RIGHTX]);
    lk[1] -= shape(ax[AXIS_RIGHTY]);
    mv[1] += clampf(ax[AXIS_TRIGR], 0.0f, 1.0f) - clampf(ax[AXIS_TRIGL], 0.0f, 1.0f);
  }
  mv[0] += KEY(FC_K_RIGHT) - KEY(FC_K_LEFT);
  mv[2] += KEY(FC_K_FWD) - KEY(FC_K_BACK);
  mv[1] += KEY(FC_K_UP) - KEY(FC_K_DOWN) + ((F.pad & PAD_RT) ? 1 : 0) - ((F.pad & PAD_LT) ? 1 : 0) + F.up_held - F.dn_held;
  lk[0] += (KEY(FC_K_LOOK_R) - KEY(FC_K_LOOK_L)) * 0.7f;
  lk[1] += (KEY(FC_K_LOOK_U) - KEY(FC_K_LOOK_D)) * 0.7f;
  zm += KEY(FC_K_ZOOM_IN) - KEY(FC_K_ZOOM_OUT) + ((F.pad & PAD_RB) ? 1 : 0) - ((F.pad & PAD_LB) ? 1 : 0);
  zm += F.pill_held == PL_FOV_IN ? 1.0f : F.pill_held == PL_FOV_OUT ? -1.0f : 0.0f;
  rl += KEY(FC_K_ROLL_R) - KEY(FC_K_ROLL_L) + (F.replay ? 0 : ((F.pad & PAD_DR) ? 1 : 0) - ((F.pad & PAD_DL) ? 1 : 0)); /* (a replay's D-pad scrubs) */
  if (F.t_move) {
    mv[0] += shape(clampf((F.mx - F.mx0) / STICK_R, -1.0f, 1.0f));
    mv[2] -= shape(clampf((F.my - F.my0) / STICK_R, -1.0f, 1.0f));
  }
  if (F.t_look) {
    lk[0] += shape(clampf((F.lx - F.lx0) / STICK_R, -1.0f, 1.0f));
    lk[1] -= shape(clampf((F.ly - F.ly0) / STICK_R, -1.0f, 1.0f));
  }
  for (int i = 0; i < 3; ++i) mv[i] = clampf(mv[i], -1.0f, 1.0f);
  lk[0] = clampf(lk[0], -1.0f, 1.0f), lk[1] = clampf(lk[1], -1.0f, 1.0f);

  const float zoomk = F.fov / 1.0f; /* a narrow lens turns more slowly */
  const float turn = 1.9f * zoomk * dt;
  float dyaw = -lk[0] * turn - F.mdx * 0.0035f * zoomk; /* (yaw grows to the left: the view's x axis is forward x up) */
  float dpitch = lk[1] * turn - F.mdy * 0.0035f * zoomk;
  F.mdx = F.mdy = 0.0f;
  F.fov = clampf(F.fov * expf(-zm * 1.1f * dt - F.wheel * 0.09f), FOV_MIN, FOV_MAX);
  F.wheel = 0.0f;
  F.roll = clampf(F.roll + rl * 0.8f * dt, -1.2f, 1.2f);
  if (F.mode >= M_DRIVEN) return; /* (nothing moves these two but the zoom) */
  float spd = SPEED_UPS[F.speed] * (KEY(FC_K_FAST) || (F.pad & PAD_L3) ? 2.5f : 1.0f);

  if (F.mode == M_ORBIT) {
    F.az -= dyaw; /* (the look's turn the other way round: right swings the camera to the right of the car) */
    F.az += mv[0] * 1.2f * dt;
    F.el = clampf(F.el + dpitch, -1.2f, 1.45f);
    F.dist = clampf(F.dist * expf(-mv[2] * 1.4f * dt), 12.0f, 600.0f);
    F.th = clampf(F.th + mv[1] * spd * 0.25f * dt, -10.0f, 120.0f);
    return;
  }

  float f[3], s[3];
  const float yaw_now = F.mode == M_FOLLOW ? F.cyaw + F.ryaw : F.yaw;
  look_dirs(yaw_now, F.pitch, f, s);
  float want[3];
  for (int i = 0; i < 3; ++i) want[i] = (f[i] * mv[2] + s[i] * mv[0]) * spd;
  want[1] += mv[1] * spd;
  const float a = 1.0f - expf(-dt * 7.0f);
  for (int i = 0; i < 3; ++i) F.vel[i] += (want[i] - F.vel[i]) * a;
  const float d[3] = { F.vel[0] * dt, F.vel[1] * dt, F.vel[2] * dt };
  if (F.mode == M_DRONE) {
    for (int i = 0; i < 3; ++i) F.pos[i] += d[i];
    F.yaw = wrap_pi(F.yaw + dyaw);
  } else { /* follow: the move in the car's frame */
    const float sy = sinf(F.cyaw), cy = cosf(F.cyaw);
    F.loc[0] += d[0] * -cy + d[2] * sy;
    F.loc[1] += d[1];
    F.loc[2] += d[0] * sy + d[2] * cy;
    F.ryaw = wrap_pi(F.ryaw + dyaw);
  }
  F.pitch = clampf(F.pitch + dpitch, -1.5f, 1.5f);
}

#undef KEY

/* the two cameras of a replay and of a race of several cars. DRIVEN is the followed car's own (a replay's: as recorded); both keep F.pos / yaw / pitch where they are, for a drone that takes over */
static void own_cam(car_state *c) {
  float cp[3], yc;
  car_frame(c, cp, &yc);
  if (F.mode == M_TRACK) {
    const float hf[2] = { sinf(yc), cosf(yc) }, rt[2] = { -cosf(yc), sinf(yc) };
    float *e = F.te;
    const float d[3] = { e[0] - cp[0], e[1] - cp[1], e[2] - cp[2] };
    /* put 55 m ahead and 13 m aside; put again once the car has gone by, or is far (or the replay jumped) */
    if (e[1] < -1e8f || d[0] * hf[0] + d[2] * hf[1] < -80.0f || d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 1100.0f * 1100.0f) {
      e[0] = cp[0] + hf[0] * 550.0f + rt[0] * F.tside * 130.0f, e[1] = cp[1] + 16.0f, e[2] = cp[2] + hf[1] * 550.0f + rt[1] * F.tside * 130.0f;
      F.tside = -F.tside;
    }
    const float at[3] = { cp[0], cp[1] + 6.0f, cp[2] }, up[3] = { 0.0f, 1.0f, 0.0f };
    car_cam_lookat(c->cam_view, c->cam_pos, e, at, up);
    c->cam_fov = F.fov, c->cam_near = 1.5f, c->cam_blur = 0.0f;
    for (int i = 0; i < 9; ++i) c->cam_shake[i] = i % 4 == 0 ? 1.0f : 0.0f;
    c->view = CAR_VIEW_CHASE, c->mirror = 0, c->cinematic = 0;
  }
  memcpy(F.pos, c->cam_pos, sizeof F.pos);
  F.yaw = atan2f(-c->cam_view[2], -c->cam_view[10]);
  F.pitch = asinf(clampf(-c->cam_view[6], -1.0f, 1.0f));
  F.roll = 0.0f;
  if (F.mode == M_DRIVEN) F.fov = clampf(c->cam_fov > 0.1f ? c->cam_fov : 1.0f, FOV_MIN, FOV_MAX);
}

void freecam_apply(car_state *c) {
  if (!F.active) return;
  if (!F.replay) { /* (the car's own camera is there anew after each step only) */
    if (memcmp(c->cam_view, F.wrote, sizeof F.wrote)) memcpy(F.own_view, c->cam_view, sizeof F.own_view), memcpy(F.own_pos, c->cam_pos, sizeof F.own_pos), F.own_fov = c->cam_fov, F.own_near = c->cam_near;
    if (F.mode == M_DRIVEN) memcpy(c->cam_view, F.own_view, sizeof F.own_view), memcpy(c->cam_pos, F.own_pos, sizeof F.own_pos), c->cam_fov = F.own_fov, c->cam_near = F.own_near, c->view = F.view_saved, c->mirror = 0;
  }
  if (F.mode >= M_DRIVEN) {
    own_cam(c);
    memcpy(F.wrote, c->cam_view, sizeof F.wrote);
    return;
  }
  float cp[3], yc;
  car_frame(c, cp, &yc);
  float eye[3], yaw, pitch = F.pitch;
  if (F.mode == M_ORBIT) {
    const float tg[3] = { cp[0], cp[1] + F.th, cp[2] }, ce = cosf(F.el);
    eye[0] = tg[0] + F.dist * sinf(F.az) * ce;
    eye[1] = tg[1] + F.dist * sinf(F.el);
    eye[2] = tg[2] + F.dist * cosf(F.az) * ce;
    yaw = atan2f(tg[0] - eye[0], tg[2] - eye[2]);
    pitch = -F.el;
  } else if (F.mode == M_FOLLOW) {
    const float sy = sinf(yc), cy = cosf(yc);
    eye[0] = cp[0] + F.loc[0] * -cy + F.loc[2] * sy;
    eye[1] = cp[1] + F.loc[1];
    eye[2] = cp[2] + F.loc[0] * sy + F.loc[2] * cy;
    yaw = yc + F.ryaw;
  } else {
    memcpy(eye, F.pos, sizeof eye);
    yaw = F.yaw;
  }
  memcpy(F.pos, eye, sizeof F.pos);
  F.yaw = F.mode == M_FOLLOW ? wrap_pi(yaw) : yaw;
  F.pitch = pitch;

  float f[3], s[3];
  look_dirs(yaw, pitch, f, s);
  /* the up vector: the horizon, turned about the view by the roll */
  const float u0[3] = { s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0] }; /* s x f */
  const float cr = cosf(F.roll), sr = sinf(F.roll);
  const float up[3] = { u0[0] * cr + s[0] * sr, u0[1] * cr + s[1] * sr, u0[2] * cr + s[2] * sr };
  const float at[3] = { eye[0] + f[0] * 100.0f, eye[1] + f[1] * 100.0f, eye[2] + f[2] * 100.0f };
  car_cam_lookat(c->cam_view, c->cam_pos, eye, at, up);
  memcpy(F.wrote, c->cam_view, sizeof F.wrote);
  c->cam_fov = F.fov;
  c->cam_near = 1.5f;
  c->cam_blur = 0.0f;
  for (int i = 0; i < 9; ++i) c->cam_shake[i] = i % 4 == 0 ? 1.0f : 0.0f;
  c->view = CAR_VIEW_CHASE; /* (the own car drawn: not the bumper view's) */
  c->mirror = 0;
  c->cinematic = 0;
}

/* ---- the screen: the port's list style (ui-reference/README.md, docs/dev/UI_REFERENCE.md §3): translucent dark strips, a brown chip with an orange underline
 * for what is on, white outlined text, the footer note in 1.7 px ---- */
static void draw_chip(float x, float y, float w, float h, const char *label, int on, int dis) {
  const float a = dis ? 0.45f : 1.0f;
  if (on) {
    hud_ui_rect(x, y, w, h, 0.35f, 0.15f, 0.0f, 0.9f);
    hud_ui_rect(x, y + h - 2.0f, w, 2.0f, 1.0f, 0.42f, 0.05f, 1.0f);
  } else {
    hud_ui_rect(x, y, w, h, 0.0f, 0.0f, 0.0f, 0.5f * a + 0.1f);
  }
  hud_ui_text(label, x + 0.5f * (w - hud_ui_text_width(label, PILL_PX)), y + 0.5f * (h - 7.0f * PILL_PX), PILL_PX, 1.0f, 1.0f, 1.0f, on ? 1.0f : 0.9f * a);
}
static void draw_pill(const pill *p, int on) { draw_chip(p->x, p->y, p->w, p->h, p->label, on, p->dis); }
static void draw_stick(float x0, float y0, float x, float y) {
  hud_ui_srrect(x0 - STICK_R, y0 - STICK_R, 2.0f * STICK_R, 2.0f * STICK_R, STICK_R, 3.0f, 1.0f, 1.0f, 1.0f, 0.35f);
  float dx = x - x0, dy = y - y0, l = sqrtf(dx * dx + dy * dy);
  if (l > STICK_R) dx *= STICK_R / l, dy *= STICK_R / l;
  hud_ui_rrect(x0 + dx - 32.0f, y0 + dy - 32.0f, 64.0f, 64.0f, 32.0f, 1.0f, 1.0f, 1.0f, 0.45f);
}

void freecam_draw(void) {
  if (!F.active) return;
  hud_ui_begin(1024.0f, 768.0f);
  float bx, by, bw, bh;
  if (F.hidden) { /* (nothing but the sticks: the button is up only for a moment after a summon) */
    if (F.btn_t > 0.0f) {
      show_btn(&bx, &by, &bw, &bh);
      draw_chip(bx, by, bw, bh, "SHOW UI", 1, 0);
    }
  } else {
    pill p[PL_COUNT];
    int n = layout(p);
    for (int i = 0; i < n; ++i)
      draw_pill(&p[i], F.replay ? (i == PL_SCENE && F.playing) || i == F.pill_held
                                : (i == PL_SCENE && F.moving) || (i == PL_AUTO && F.auto_mode && !p[i].dis) || (i == PL_CPU && F.auto_mode == FC_AUTO_CPU && !p[i].dis) || i == F.pill_held);
    if (F.replay) { /* the timeline: the list style's dark strip, the brown fill and the orange head, the time over it */
      float tx, ty, tw, th;
      bar_rect(&tx, &ty, &tw, &th);
      const float f = F.rlen > 0.0f ? clampf(F.rt / F.rlen, 0.0f, 1.0f) : 0.0f;
      hud_ui_rect(tx, ty, tw, th, 0.0f, 0.0f, 0.0f, 0.55f);
      hud_ui_rect(tx, ty, tw * f, th, 0.35f, 0.15f, 0.0f, 0.9f);
      hud_ui_rect(tx + tw * f - 2.0f, ty - 3.0f, 4.0f, th + 6.0f, 1.0f, 0.42f, 0.05f, 1.0f);
      char t[40];
      snprintf(t, sizeof t, "%d:%02d / %d:%02d", (int)F.rt / 60, (int)F.rt % 60, (int)F.rlen / 60, (int)F.rlen % 60);
      hud_ui_text(t, tx + 0.5f * (tw - hud_ui_text_width(t, 2.0f)), ty + 0.5f * (th - 14.0f), 2.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    }
    if (F.src == 2) {
      float ux, uy, uw, uh;
      alt_btn(1, &ux, &uy, &uw, &uh);
      draw_chip(ux, uy, uw, uh, "UP", F.up_held, 0);
      alt_btn(0, &ux, &uy, &uw, &uh);
      draw_chip(ux, uy, uw, uh, "DOWN", F.dn_held, 0);
      if (!F.t_move) draw_stick(210.0f, 560.0f, 210.0f, 560.0f);
      if (!F.t_look) draw_stick(814.0f, 560.0f, 814.0f, 560.0f);
    }
    { /* the camera buttons, like a phone's: record above, the shutter below it */
      float cx, cy, cr;
      cap_btn(1, &cx, &cy, &cr);
      hud_ui_rrect(cx - cr, cy - cr, 2.0f * cr, 2.0f * cr, cr, 0.0f, 0.0f, 0.0f, 0.45f);
      hud_ui_srrect(cx - cr, cy - cr, 2.0f * cr, 2.0f * cr, cr, 3.0f, 1.0f, 1.0f, 1.0f, 0.95f);
      if (F.rec) hud_ui_rrect(cx - 12.0f, cy - 12.0f, 24.0f, 24.0f, 4.0f, 0.95f, 0.12f, 0.1f, 1.0f); /* (recording: the stop square) */
      else hud_ui_rrect(cx - 18.0f, cy - 18.0f, 36.0f, 36.0f, 18.0f, 0.95f, 0.12f, 0.1f, 1.0f);
      cap_btn(0, &cx, &cy, &cr);
      hud_ui_rrect(cx - cr, cy - cr, 2.0f * cr, 2.0f * cr, cr, 0.0f, 0.0f, 0.0f, 0.45f);
      hud_ui_srrect(cx - cr, cy - cr, 2.0f * cr, 2.0f * cr, cr, 4.0f, 1.0f, 1.0f, 1.0f, 0.95f);
      hud_ui_rrect(cx - cr + 8.0f, cy - cr + 8.0f, 2.0f * (cr - 8.0f), 2.0f * (cr - 8.0f), cr - 8.0f, 1.0f, 1.0f, 1.0f, 0.95f);
      if (F.rec) { /* the recording's clock, over the record button */
        char t[16];
        int sec = (int)F.rec_s;
        snprintf(t, sizeof t, "REC %02d:%02d", sec / 60, sec % 60);
        cap_btn(1, &cx, &cy, &cr);
        const float tw = hud_ui_text_width(t, PILL_PX) + 24.0f;
        hud_ui_rect(cx - 0.5f * tw, cy - cr - 42.0f, tw, 32.0f, 0.35f, 0.15f, 0.0f, 0.9f);
        hud_ui_rect(cx - 0.5f * tw, cy - cr - 12.0f, tw, 2.0f, 1.0f, 0.42f, 0.05f, 1.0f);
        hud_ui_text(t, cx - 0.5f * tw + 12.0f, cy - cr - 42.0f + 0.5f * (32.0f - 7.0f * PILL_PX), PILL_PX, 1.0f, 1.0f, 1.0f, 1.0f);
      }
    }
    const char *h1, *h2, *h3 = NULL;
    if (F.replay) {
      if (F.src == 2) h1 = "TAP OR DRAG THE TIMELINE TO SCRUB. LEFT THUMB: MOVE   RIGHT THUMB: LOOK", h2 = "THE CAMERA MOVES IN DRONE, ORBIT AND FOLLOW. ROUND BUTTONS: RECORD AND PHOTO";
      else if (F.src == 1) h1 = "A: PLAY/PAUSE  X: CAMERA  Y: HIDE UI  B: EXIT  DPAD LEFT/RIGHT: SCRUB  LB+RB: SPEED  ZL+ZR: FROM START", h2 = "START: PHOTO  SELECT: RECORD  STICKS, ZL/ZR, LB/RB: MOVE THE CAMERA (DRONE, ORBIT, FOLLOW)";
      else h1 = "SPACE: PLAY/PAUSE  [ ]: SCRUB  G: SPEED  F: CAMERA  HOME: FROM START  H: HIDE UI  TAB: EXIT", h2 = "WASD, Q/E, ARROWS, RIGHT DRAG: MOVE THE CAMERA (DRONE, ORBIT, FOLLOW)  P: PHOTO  R: RECORD";
    } else if (F.cars > 1) { /* (the same controls, the car's added) */
      if (F.src == 2) h1 = "LEFT THUMB: MOVE   RIGHT THUMB: LOOK   TAP CAR: FOLLOW THE NEXT ONE", h2 = "DRAG ANYWHERE ON EACH SIDE. ROUND BUTTONS: RECORD AND PHOTO";
      else if (F.src == 1) h1 = F.watch ? "DPAD LEFT/RIGHT: CAR  X: CAMERA  A: RUN/FREEZE  Y: HIDE UI  B: PAUSE  START: PHOTO  SELECT: RECORD" : "DPAD LEFT/RIGHT: CAR  X: CAMERA  A: RUN/FREEZE  Y: HIDE UI  B: EXIT  START: PHOTO  SELECT: RECORD",
                             h2 = "LB/RB: ZOOM  ZL/ZR: DOWN/UP  DPAD UP/DOWN: SPEED  L3: FAST, WITH DPAD ROLL  R3: RESET", h3 = F.watch ? NULL : "LB+RB: AUTO  ZL+ZR: CPU LEVEL";
      else h1 = "WASD: MOVE  Q/E: DOWN/UP  ARROWS/RIGHT DRAG: LOOK  SHIFT: FAST  Z/C: ROLL  +/-: ZOOM", h2 = F.watch ? "[ ]: CAR  F: CAMERA  SPACE: RUN/FREEZE  H: HIDE UI  BACKSPACE: RESET  TAB: PAUSE" : "[ ]: CAR  F: CAMERA  SPACE: RUN/FREEZE  G: AUTO  H: HIDE UI  BACKSPACE: RESET  TAB: EXIT", h3 = "P: PHOTO  R: RECORD";
    } else if (F.src == 2) h1 = "LEFT THUMB: MOVE   RIGHT THUMB: LOOK", h2 = "DRAG ANYWHERE ON EACH SIDE. ROUND BUTTONS: RECORD AND PHOTO";
    else if (F.src == 1) h1 = "A: RUN/FREEZE  X: MODE  Y: HIDE UI  B: EXIT  START: PHOTO  SELECT: RECORD  R3: RESET", h2 = "LB/RB: ZOOM  LB+RB: AUTO  ZL/ZR: DOWN/UP  ZL+ZR: CPU LEVEL  DPAD: SPEED/ROLL  L3: FAST";
    else h1 = "WASD: MOVE  Q/E: DOWN/UP  ARROWS/RIGHT DRAG: LOOK  SHIFT: FAST  Z/C: ROLL  +/-: ZOOM", h2 = "F: MODE  SPACE: RUN/FREEZE  G: AUTO  H: HIDE UI  BACKSPACE: RESET  TAB: EXIT", h3 = "P: PHOTO  R: RECORD";
    const float px = 1.7f, y = 768.0f - (h3 ? 92.0f : 70.0f);
    hud_ui_rect(24.0f, y - 8.0f, 976.0f, h3 ? 74.0f : 52.0f, 0.0f, 0.0f, 0.0f, 0.38f);
    if (F.cars > 1 && F.info[0]) {
      const float w = hud_ui_text_width(F.info, PILL_PX) + 28.0f;
      hud_ui_rect(512.0f - 0.5f * w, y - 48.0f, w, 34.0f, 0.0f, 0.0f, 0.0f, 0.55f);
      hud_ui_text(F.info, 512.0f - 0.5f * w + 14.0f, y - 48.0f + 0.5f * (34.0f - 7.0f * PILL_PX), PILL_PX, 1.0f, 1.0f, 1.0f, 1.0f);
    }
    hud_ui_text(h1, 512.0f - 0.5f * hud_ui_text_width(h1, px), y, px, 0.85f, 0.85f, 0.85f, 1.0f);
    hud_ui_text(h2, 512.0f - 0.5f * hud_ui_text_width(h2, px), y + 22.0f, px, 0.85f, 0.85f, 0.85f, 1.0f);
    if (h3) hud_ui_text(h3, 512.0f - 0.5f * hud_ui_text_width(h3, px), y + 44.0f, px, 0.85f, 0.85f, 0.85f, 1.0f);
  }
  if (F.flash > 0.0f) hud_ui_rect(-600.0f, 0.0f, 2300.0f, 768.0f, 1.0f, 1.0f, 1.0f, F.flash / 0.18f * 0.7f); /* (the shutter's flash, over the scene only: the photo is taken before it) */
  if (!F.hidden) { /* (hidden: the sticks too are not drawn) */
    if (F.t_move) draw_stick(F.mx0, F.my0, F.mx, F.my);
    if (F.t_look) draw_stick(F.lx0, F.ly0, F.lx, F.ly);
  }
  hud_ui_end();
}
#endif
