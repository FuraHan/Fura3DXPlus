/* main_web.c: the browser's frontend. The page (page.js, on the browser's main thread) sends keys, mouse, touches and pads in through the web_* calls; the
 * game runs on a worker of its own (PROXY_TO_PTHREAD), one call of frame() a screen refresh: it must return each time, or no picture is shown. */
#include "app.h"
#include "bgm.h"
#include "bind.h"
#include "freecam.h"
#include "gl.h"
#include "hud.h"
#include "menu.h"
#include "savedata.h"
#include "sound.h"
#include <emscripten.h>
#include <emscripten/html5.h>
#include <emscripten/heap.h>
#include <emscripten/wasmfs.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define LAYOUT_W 1024
#define LAYOUT_H 768
#define DATA "/opfs/data"
#define SAVE "/opfs/save"
#define CANVAS "#canvas"

/* ---- from the page: one writer (its thread), one reader (the game's) ---- */
enum { EV_TOUCH, EV_KEY, EV_RIGHT, EV_WHEEL, EV_LOOK };
typedef struct { int kind, a, b; float x, y; } event;
#define EVENTS 1024
void room_open(void); /* roomsock.c */
static event EV[EVENTS];
static atomic_uint ev_in, ev_out;
static void push(event e) {
  unsigned i = atomic_load(&ev_in);
  if (i - atomic_load(&ev_out) >= EVENTS) return; /* (the game is loading: nobody reads) */
  EV[i % EVENTS] = e;
  atomic_store(&ev_in, i + 1);
}
static atomic_int WIN_W = 1280, WIN_H = 720;
static struct { atomic_int on; atomic_uint held; _Atomic float axis[AXIS_PAD]; _Atomic float low, high; } PAD[4];

EMSCRIPTEN_KEEPALIVE void web_touch(int id, int phase, float x, float y) { push((event){ EV_TOUCH, id, phase, x, y }); }
EMSCRIPTEN_KEEPALIVE void web_right(int phase, float x, float y) { push((event){ EV_RIGHT, 0, phase, x, y }); }
EMSCRIPTEN_KEEPALIVE void web_look(float dx, float dy) { push((event){ EV_LOOK, 0, 0, dx, dy }); }
EMSCRIPTEN_KEEPALIVE void web_wheel(float v) { push((event){ EV_WHEEL, 0, 0, v, 0 }); }
EMSCRIPTEN_KEEPALIVE void web_key(int sym, int flags) { push((event){ EV_KEY, sym, flags, 0, 0 }); } /* flags: 1 down, 2 repeat, 4 with Ctrl, Alt or the system key */
EMSCRIPTEN_KEEPALIVE void web_size(int w, int h) { WIN_W = w > 1 ? w : 1, WIN_H = h > 1 ? h : 1; }
EMSCRIPTEN_KEEPALIVE void web_pad(int p, int on, unsigned held) { PAD[p & 3].on = on, PAD[p & 3].held = held; }
EMSCRIPTEN_KEEPALIVE void web_axis(int p, int a, float v) { if (a >= 0 && a < AXIS_PAD) PAD[p & 3].axis[a] = v; }
EMSCRIPTEN_KEEPALIVE float web_rumble(int p, int high) { return high ? PAD[p & 3].high : PAD[p & 3].low; }
EMSCRIPTEN_KEEPALIVE int web_fullscreen(void) { return app_fullscreen(); }
EMSCRIPTEN_KEEPALIVE int web_hide_cursor(void) { return app_racing() && !app_panel_open(); }
EMSCRIPTEN_KEEPALIVE int web_screen(void) { return app_screen(); }
EMSCRIPTEN_KEEPALIVE void web_picked(const char *name) { app_savedata_picked(name); }

/* ---- keys and the test script: platform/sdl2/main_sdl.c's own functions, cut out of it by the Makefile ---- */
enum {
  SDLK_LEFT = 0x40000050, SDLK_RIGHT = 0x4000004F, SDLK_UP = 0x40000052, SDLK_DOWN = 0x40000051, SDLK_LSHIFT = 0x400000E1, SDLK_RSHIFT = 0x400000E5,
  SDLK_KP_PLUS = 0x40000057, SDLK_KP_MINUS = 0x40000056, SDLK_HOME = 0x4000004A, SDLK_F3 = 0x4000003C, SDLK_F4, SDLK_F5, SDLK_F9 = 0x40000042,
  SDLK_EQUALS = '=', SDLK_PLUS = '+', SDLK_MINUS = '-', SDLK_SPACE = ' ', SDLK_BACKSPACE = 8, SDLK_TAB = 9, SDLK_LEFTBRACKET = '[', SDLK_RIGHTBRACKET = ']',
  SDLK_a = 'a', SDLK_c = 'c', SDLK_d = 'd', SDLK_e = 'e', SDLK_f = 'f', SDLK_g = 'g', SDLK_h = 'h', SDLK_p = 'p', SDLK_q = 'q', SDLK_r = 'r', SDLK_s = 's', SDLK_w = 'w', SDLK_z = 'z'
};
#include "from_sdl.inc" /* fc_key_of, script_check */

static const char *key_name(int c) {
  static char s[8];
  static const struct { int code; const char *name; } N[] = {
    { SDLK_LEFT, "Left" }, { SDLK_RIGHT, "Right" }, { SDLK_UP, "Up" }, { SDLK_DOWN, "Down" }, { 13, "Return" }, { 27, "Escape" }, { 8, "Backspace" }, { 9, "Tab" }, { 32, "Space" },
    { 127, "Delete" }, { SDLK_LSHIFT, "Left Shift" }, { SDLK_RSHIFT, "Right Shift" }, { 0x400000E0, "Left Ctrl" }, { 0x400000E4, "Right Ctrl" }, { 0x400000E2, "Left Alt" },
    { 0x400000E6, "Right Alt" }, { SDLK_HOME, "Home" }, { 0x4000004D, "End" }, { 0x4000004B, "PageUp" }, { 0x4000004E, "PageDown" }, { 0x40000049, "Insert" }, { 0x40000058, "Keypad Enter" } };
  for (size_t i = 0; i < sizeof N / sizeof *N; ++i) if (N[i].code == c) return N[i].name;
  if (c > 32 && c < 127) return snprintf(s, sizeof s, "%c", c >= 'a' && c <= 'z' ? c - 32 : c), s;
  if (c >= 0x4000003A && c <= 0x40000045) return snprintf(s, sizeof s, "F%d", c - 0x40000039), s;
  return "";
}

static void key(int sym, int flags) {
  int down = flags & 1, first = down && !(flags & 2), plain = first && !(flags & 4), cap = app_bind_capturing(), race = app_racing();
  if (app_freecam_active() && !(flags & 2)) {
    int fk = fc_key_of(sym);
    if (fk >= 0) app_freecam_key(fk, down);
  }
  if (!cap) {
    if (first && sym == SDLK_F3) app_readout(-1);
    if (first && sym == SDLK_F4) app_phys(-1);
    if (first && sym == SDLK_F5) app_tune(-1);
    if (race && plain && sym == 'v') app_cam_dist_cycle();
    if (race && plain && sym == 'b') app_cinematic_toggle();
    if (race && plain && sym == 'r') app_freeroam_reset();
    if (race && first && sym == SDLK_F9) app_freeroam_log_coord();
  }
  app_input_p(0, BIND_KEY, sym, down, flags >> 1 & 1);
}

/* the window's part the game draws in, and a place in the window in the layout's pixels (main_sdl.c fit_window, to_layout_x, to_layout_y) */
static int win_w, win_h, fb_w, fb_h;
static void fit(void) {
  fb_w = win_w, fb_h = win_h;
  if ((long)fb_w * 3 < (long)fb_h * 4) fb_h = fb_w * 3 / 4 > 0 ? fb_w * 3 / 4 : 1;
}
static float lx(float x) {
  float edge = ((float)fb_w * LAYOUT_H / (float)fb_h - LAYOUT_W) * 0.5f;
  if (edge < 1.0f) edge = 0;
  return x * (LAYOUT_W + 2.0f * edge) / (float)fb_w - edge;
}
static float ly(float y) { return (y - (float)(win_h - fb_h)) * LAYOUT_H / (float)fb_h; }

static void events(void) {
  for (unsigned i; (i = atomic_load(&ev_out)) != atomic_load(&ev_in); atomic_store(&ev_out, i + 1)) {
    event e = EV[i % EVENTS];
    switch (e.kind) {
    case EV_TOUCH: app_touch((void *)(intptr_t)(e.a + 1), e.b, lx(e.x), ly(e.y)); break;
    case EV_KEY: key(e.a, e.b); break;
    case EV_LOOK: if (app_freecam_active()) app_freecam_mouse(e.x, e.y, 0); break;
    case EV_WHEEL: if (app_freecam_active()) app_freecam_mouse(0, 0, e.x); else app_mouse_wheel(e.x); break;
    case EV_RIGHT:
      if (e.b == TOUCH_BEGAN && !app_bind_capturing() && !app_racing() && !app_right_click(lx(e.x), ly(e.y))) app_menu_action(BM_BACK);
      if (!app_freecam_active()) app_mouse_right(e.b, lx(e.x), ly(e.y));
      break;
    }
  }
}

/* a pad's state against the last frame's: presses, held repeats (0.4 s, then every 0.12 s), axes (experimental/common/main.c pad_frame). The right stick's directions
 * (bindable) are far up in bind.h: here they follow BP_LT */
#define R_STICK (BP_LT + 1)
static void pads(double t) {
  static unsigned char was[4][R_STICK + 4], had[4];
  static double next[4][R_STICK + 4];
  static float ax_was[4][AXIS_PAD];
  for (int s = 0; s < 4; ++s) {
    int on = PAD[s].on, p = !app_local_active() ? 0 : app_p1_input_mode() == APP_P1_KB_ONLY ? s + 1 : s;
    if (on != had[s]) app_set_pad_info(s, on ? "PAD" : NULL), had[s] = (unsigned char)on;
    PAD[s].low = PAD[s].high = 0;
    if (p > 3) continue;
    unsigned held = on ? PAD[s].held : 0;
    float ax[AXIS_PAD];
    for (int a = 0; a < AXIS_PAD; ++a) {
      ax[a] = on ? PAD[s].axis[a] : 0;
      if (ax[a] != ax_was[s][a]) app_axis_p(p, a, ax_was[s][a] = ax[a]);
    }
    static const struct { int code, axis; float sign, press, let; } S[] = { { BP_STICK_LEFT, AXIS_LEFTX, -1, 0.43f, 0.25f }, { BP_STICK_RIGHT, AXIS_LEFTX, 1, 0.43f, 0.25f },
      { BP_STICK_UP, AXIS_LEFTY, -1, 0.43f, 0.25f }, { BP_STICK_DOWN, AXIS_LEFTY, 1, 0.43f, 0.25f }, { BP_RT, AXIS_TRIGR, 1, 0.49f, 0.25f }, { BP_LT, AXIS_TRIGL, 1, 0.49f, 0.25f },
      { R_STICK, AXIS_RIGHTX, -1, 0.43f, 0.25f }, { R_STICK + 1, AXIS_RIGHTX, 1, 0.43f, 0.25f }, { R_STICK + 2, AXIS_RIGHTY, -1, 0.43f, 0.25f }, { R_STICK + 3, AXIS_RIGHTY, 1, 0.43f, 0.25f } };
    for (int i = 0; i < 10; ++i) if (ax[S[i].axis] * S[i].sign > (was[s][S[i].code] ? S[i].let : S[i].press)) held |= 1u << S[i].code;
    for (int c = 0; c < R_STICK + 4; ++c) {
      int now = held >> c & 1, code = c < R_STICK ? c : BP_RSTICK_LEFT + c - R_STICK;
      if (now != was[s][c]) was[s][c] = (unsigned char)now, next[s][c] = t + 0.4, app_input_p(p, BIND_PAD, code, now, 0);
      else if (now && t >= next[s][c]) next[s][c] = t + 0.12, app_input_p(p, BIND_PAD, code, 1, 1);
    }
    float lo = 0, hi = 0;
    if (on && (app_local_active() || !s)) app_rumble_p(p, &lo, &hi);
    PAD[s].low = lo, PAD[s].high = hi;
  }
}

/* ---- sound: a thread mixes ahead into a ring, audio.js (an AudioWorklet) plays it ---- */
#define RING 8192 /* frames, a power of two */
#define AHEAD 2048 /* 46 ms */
static short MIX[RING * 2];
static atomic_uint mix_in, mix_out;
static atomic_int mix_peak;
EMSCRIPTEN_KEEPALIVE void *web_ring(int what) { return what == 0 ? (void *)MIX : what == 1 ? (void *)&mix_in : (void *)&mix_out; }
EMSCRIPTEN_KEEPALIVE int web_peak(void) { return atomic_exchange(&mix_peak, 0); } /* (tests: the loudest sample since the last call) */
static void *mixer(void *arg) {
  (void)arg;
  for (;;) {
    unsigned in = atomic_load(&mix_in);
    if (in - atomic_load(&mix_out) >= AHEAD) { usleep(3000); continue; }
    short *out = MIX + in % RING * 2; /* (256 divides RING: a piece never wraps) */
    memset(out, 0, 256 * 4);
    snd_mix(out, 256), bgm_mix(out, 256);
    int peak = 0;
    for (int i = 0; i < 512; ++i) if (abs(out[i]) > peak) peak = abs(out[i]);
    if (peak > mix_peak) mix_peak = peak;
    atomic_store(&mix_in, in + 256);
  }
  return NULL;
}

/* ---- files out to the player and back (page.js) ---- */
static void give(const char *path) {
  MAIN_THREAD_ASYNC_EM_ASM({ Page.give(UTF8ToString($0)); _free($0); }, strdup(path));
}
static void pick(const char *dir) {
  MAIN_THREAD_ASYNC_EM_ASM({ Page.pick(UTF8ToString($0)); _free($0); }, strdup(dir));
}
int platform_gallery_photo(const char *path, const unsigned char *rgba, int w, int h) { return (void)rgba, (void)w, (void)h, give(path), 1; }

/* ---- the frame ---- */
static double now_s(void) { return emscripten_get_now() * 1e-3; }
static double T0, hz = 60, quit_at;

/* WEB_STATS=1: every 5 s the frames' times, as experimental/common/main.c stats */
static void stats(double t, double frame, double cpu) {
  static double from, sum, worst, csum, cworst;
  static int n, late;
  ++n, sum += frame, csum += cpu, late += frame > 1.5 / 60;
  worst = fmax(worst, frame), cworst = fmax(cworst, cpu);
  if (t - from < 5) return;
  fprintf(stderr, "[%6.1f] screen %d  frame %.2f ms (worst %.1f, late %d of %d)  cpu %.2f ms (worst %.1f)  memory %u MB\n", t, app_screen(), sum / n * 1e3, worst * 1e3, late, n, csum / n * 1e3, cworst * 1e3,
          (unsigned)(emscripten_get_heap_size() >> 20));
  from = t, sum = worst = csum = cworst = 0, n = late = 0;
}

static void over(const char *why) {
  emscripten_cancel_main_loop();
  MAIN_THREAD_ASYNC_EM_ASM({ Page.over(UTF8ToString($0)); }, why);
}

static void frame(void) {
  static double last, due, start_at = -1;
  static const char *track;
  double now = now_s(), t = now - T0;
  /* menus and races without smooth motion are the 60 Hz game: on a faster screen some refreshes pass without a frame */
  if (!app_smooth() && hz > 64) {
    if (now < due - 0.5 / hz) return;
    due = now - due > 0.1 ? now + 1.0 / 60 : due + 1.0 / 60;
  }
  if (WIN_W != win_w || WIN_H != win_h) {
    win_w = WIN_W, win_h = WIN_H, fit();
    emscripten_set_canvas_element_size(CANVAS, win_w, win_h);
    app_resize(fb_w, fb_h);
    fprintf(stderr, "window %dx%d, drawing %dx%d\n", win_w, win_h, fb_w, fb_h);
  }
  double dt = last > 0 ? now - last : 1.0 / 60;
  last = now;
  events(), pads(t);
  if (getenv("MT3DX_AUTOSTART")) {
    if (start_at < 0) start_at = atof(getenv("MT3DX_AUTOSTART"));
    if (t > start_at) start_at = t + 1, app_press_start();
  }
  static int up;
  if (!up) { /* the maker logos and the notice, 14 s: skipped as by a key (the player has just pressed Play), the page in front till then. A test script does it itself */
    if (app_screen() == MENU_LOGO && !getenv("MT3DX_SCRIPT")) app_menu_action(BM_OK);
    else { up = 1; MAIN_THREAD_ASYNC_EM_ASM({ Page.started(); }); }
  }
  if (getenv("MT3DX_SCRIPT")) script_check(t);
  if (getenv("MT3DX_AUTODRIVE") && app_racing()) app_key(APP_KEY_ACCEL, 1);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  app_frame((float)dt);
  app_net_act(); /* (the network screen's buttons: no network yet) */
  if (app_movie() >= 0) app_movie_done(); /* shortcut: the attract videos are skipped, play the .mp4 in a <video> over the canvas when they are wanted */
  if (app_bgm() != track) track = app_bgm(), fprintf(stderr, "bgm: %s\n", track ? track : "(none)"), bgm_fade_in(app_bgm_fade()), bgm_play(track);
  bgm_next(app_bgm_next()), bgm_level(app_bgm_level());
  double cpu = now_s() - now;
  app_frame_done(fmax(0, (1.0 / 60 - cpu) * 1000)); /* (the browser shows the picture after this returns: the time left stands for the wait) */
  if (getenv("WEB_STATS")) stats(t, dt, cpu);
  if (app_exit_requested()) over(app_exit_for_import() ? "import" : "exit");
  if (quit_at > 0 && t > quit_at) fprintf(stderr, "MT3DX_AUTOQUIT: leaving\n"), over("exit");
}

int main(void) {
  backend_t opfs = wasmfs_create_opfs_backend();
  if (!opfs || wasmfs_create_directory("/opfs", 0777, opfs) != 0) { fprintf(stderr, "no storage\n"); over("storage"); return 1; }
  mkdir(SAVE, 0777);
  savedata_apply_pending(SAVE);

  EmscriptenWebGLContextAttributes at;
  emscripten_webgl_init_context_attributes(&at);
  at.majorVersion = 2, at.alpha = 0, at.depth = 1, at.stencil = 1, at.antialias = 0;
  at.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
  EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context(CANVAS, &at);
  if (ctx <= 0 || emscripten_webgl_make_context_current(ctx) != EMSCRIPTEN_RESULT_SUCCESS) { fprintf(stderr, "no WebGL 2 (%d)\n", (int)ctx); over("webgl"); return 1; }
  fprintf(stderr, "GL: %s, %s\n", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));

  if (getenv("WEB_HZ")) hz = atof(getenv("WEB_HZ"));
  app_display_hz((float)hz);
  win_w = WIN_W, win_h = WIN_H, fit();
  emscripten_set_canvas_element_size(CANVAS, win_w, win_h);
  room_open(); /* (the other players of this web host: the LAN screen) */
  setenv("MT3DX_NO_NET", "1", 1); /* (no internet: the online services stay off) */
  app_save_dir(SAVE);
  app_console();
  hud_set_style(getenv("WEB_TOUCH") ? HUD_STYLE_TOUCH : HUD_STYLE_ARCADE);
  app_resize(fb_w, fb_h);
  double t0 = now_s();
  if (app_init(DATA, fb_w, fb_h, LAYOUT_W, LAYOUT_H)) { fprintf(stderr, "app_init: %s\n", app_error()); over("init"); return 1; }
  fprintf(stderr, "app_init took %.1f s\n", now_s() - t0);
  app_window_row(1); /* WINDOW MODE */
  app_savedata_hooks(give, pick);
  bind_set_key_namer(key_name);
  bgm_init(DATA);
  pthread_t th;
  if (pthread_create(&th, NULL, mixer, NULL) != 0) fprintf(stderr, "no sound thread\n");
  if (getenv("MT3DX_AUTOQUIT")) quit_at = atof(getenv("MT3DX_AUTOQUIT"));
  T0 = now_s();
  emscripten_set_main_loop(frame, 0, 1);
  return 0;
}
