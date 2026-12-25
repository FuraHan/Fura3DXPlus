/* main.c: the PS3's and the PSP's frontend, after platform/switch/main_switch.c. No SDL: plat.h's few calls. */
#include "app.h"
#include "bind.h"
#include "bgm.h"
#include "glcore.h"
#include "hud.h"
#include "plat.h"
#include "phys/rc_runtime.h"
#include "sound.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef FURA_LITE
#define EDITION "Micro"
#else
#define EDITION "Mini"
#endif
#define LAYOUT_W 1024
#define LAYOUT_H 768

static char ROOT[256];

/* env.txt: NAME=value lines for the MT3DX_* hooks (docs/TESTING.md); there is no command line here */
static void read_env(void) {
  char p[300], l[1024];
  snprintf(p, sizeof p, "%s/env.txt", ROOT);
  FILE *f = fopen(p, "r");
  while (f && fgets(l, sizeof l, f)) {
    char *e = strchr(l, '=');
    l[strcspn(l, "\r\n")] = 0;
    if (e && l[0] != '#') *e = 0, setenv(l, e + 1, 1), fprintf(stderr, "env %s=%s\n", l, e + 1);
  }
  if (f) fclose(f);
}

/* ---- the pad ---- */
static void pad_frame(int p, double t) {
  static uint8_t wass[4][BP_LT + 1];
  static double nexts[4][BP_LT + 1];
  static float ax_wass[4][AXIS_PAD];
  uint8_t *was = wass[p];
  double *next = nexts[p];
  float *ax_was = ax_wass[p];
  uint8_t now[BP_LT + 1] = { 0 };
  float ax[AXIS_PAD] = { 0 };
  plat_pad(p, now, ax);
  for (int i = 0; i < AXIS_PAD; ++i) if (ax[i] != ax_was[i]) app_axis_p(p, i, ax_was[i] = ax[i]);
  static const struct { uint8_t code, axis; float sign; } S[] = { { BP_STICK_LEFT, AXIS_LEFTX, -1 }, { BP_STICK_RIGHT, AXIS_LEFTX, 1 }, { BP_STICK_UP, AXIS_LEFTY, -1 }, { BP_STICK_DOWN, AXIS_LEFTY, 1 } };
  for (int i = 0; i < 4; ++i) now[S[i].code] = ax[S[i].axis] * S[i].sign > (was[S[i].code] ? 0.25f : 0.43f);
  for (int c = 0; c <= BP_LT; ++c) {
    if (now[c] != was[c]) was[c] = now[c], next[c] = t + 0.4, app_input_p(p, BIND_PAD, c, now[c], 0);
    else if (now[c] && t >= next[c]) next[c] = t + 0.12, app_input_p(p, BIND_PAD, c, 1, 1);
  }
}

/* PS3's and PSP's rename refuse to replace a file, and every save ends in one (ps3/console.mk, psp/console.mk: --wrap=rename) */
int __real_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to) {
  if (__real_rename(from, to) == 0) return 0;
  if (!strcmp(from, to) || access(from, F_OK) != 0) return -1;
  remove(to);
  return __real_rename(from, to);
}

/* ---- test hooks: MT3DX_SHOT and MT3DX_SCRIPT of platform/sdl2/main_sdl.c ---- */
static int shot_save(const char *path) {
  int w, h;
  uint8_t *px = glc_shot(&w, &h);
  extern int glc_only;
  ++glc_only;
  FILE *f = px ? fopen(path, "wb") : NULL;
  if (f) {
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y) {
      uint8_t *r = px + (size_t)y * (size_t)w * 4;
      for (int x = 1; x < w; ++x) memmove(r + x * 3, r + x * 4, 3);
      fwrite(r, 3, (size_t)w, f);
    }
    fclose(f);
  }
#ifndef FURA_PSP
  free(px);
#endif
  return f != NULL;
}
static void shot_check(double t) {
  static const char *s;
  static int init;
  if (!init) init = 1, s = getenv("MT3DX_SHOT");
  if (!s || !*s || t < atof(s)) return;
  char path[320];
  snprintf(path, sizeof path, "%s/shots", ROOT), mkdir(path, 0777);
  snprintf(path, sizeof path, "%s/shots/shot_%05.1f.ppm", ROOT, atof(s));
  s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL;
  int ok = shot_save(path);
  fprintf(stderr, "shot %s at %.1f s (screen %d)%s\n", path, t, app_screen(), ok ? "" : " FAILED");
}
/* SWEEP=area,metres,metres...: in the time attack, a picture from behind and one from the roof, then the race again from the next place (common/sweep.sh) */
static int SWEPT;
static void sweep_check(double t) {
  static const char *s;
  static int init, step;
  static double at;
  if (!init) init = 1, s = getenv("SWEEP"), s = s ? strchr(s, ',') : NULL;
  if (!s) return;
  if (!step && app_racing()) step = 1, at = t + 10; /* (the title, the countdown, and what is far loads) */
  if (!step || t < at) return;
  char path[320];
  snprintf(path, sizeof path, "%s/shots", ROOT), mkdir(path, 0777);
  snprintf(path, sizeof path, "%s/shots/at_%d-%d.ppm", ROOT, atoi(s + 1), step > 1);
  switch (step++) {
  case 1: shot_save(path), app_key(APP_KEY_CAMERA, 1), app_key(APP_KEY_CAMERA, 0), at = t + 2.5; break;
  case 2:
    shot_save(path), app_key(APP_KEY_CAMERA, 1), app_key(APP_KEY_CAMERA, 0), s = strchr(s + 1, ','), at = t + 0.5;
    if (!s) { SWEPT = 1; return; }
    snprintf(path, sizeof path, "%d,%d000", atoi(getenv("SWEEP")), atoi(s + 1)), setenv("MT3DX_TA_START", path, 1);
    break;
  case 3: app_key(APP_KEY_PAUSE, 1), app_key(APP_KEY_PAUSE, 0), at = t + 1; break;
  case 4: app_menu_action(1), at = t + 0.7; break;
  case 5: app_menu_action(4), step = 1, at = t + 9; break;
  }
}

static void script_check(double t) {
  static const char *s, *const NAMES[] = { "LEFT", "RIGHT", "UP", "DOWN", "OK", "BACK", "VIEW", "PAUSE" };
  static int init, down, sent;
  static float x, y;
  static double last;
  if (!init) init = 1, s = getenv("MT3DX_SCRIPT");
  if (down) { app_touch((void *)1, TOUCH_ENDED, x, y), down = 0; return; }
  if (!s || !*s) return;
  int want = atoi(s), at = app_screen(), act = -1;
  if (want == 99) want = at; /* (any screen, once) */
  const char *c = strchr(s, ':'), *end = strchr(s, ';'), *plus = strchr(s, '+');
  int repeat = plus && (!end || plus < end), wild = want == 0;
  if (!c) { s = NULL; return; }
  if (wild ? at == -1 : sent && at != want) { sent = 0, s = end ? end + 1 : NULL; return; } /* done: the race runs, or the screen changed */
  if ((!wild && at != want) || t - last < (wild ? 0.8 : sent ? 1.5 : 1.0)) return;
  if (c[1] == '@') { for (int k = 0; k < 8; ++k) if (!strncmp(c + 2, NAMES[k], strlen(NAMES[k]))) act = k; }
  else sscanf(c + 1, "%f,%f", &x, &y);
  fprintf(stderr, "script: %.*s on screen %d at %.1f s\n", (int)(end ? end - s : (int)strlen(s)), s, at, t);
  if (act == 7) app_key(APP_KEY_PAUSE, 1), app_key(APP_KEY_PAUSE, 0);
  else if (act >= 0) app_menu_action(act);
  else app_touch((void *)1, TOUCH_BEGAN, x, y), down = 1;
  last = t;
  if (repeat || wild) sent = 1;
  else s = end ? end + 1 : NULL;
}

/* every 5 s: frame times (all, and the CPU's part), what was drawn, and the memory left */
static void stats(double t, double frame, double cpu) {
  static double from, sum, worst, csum;
  static int n, uneven; /* (frames another number of refreshes long than the one before: the stutter an average hides) */
  static double before;
  uneven += fabs(frame - before) > 0.008, before = frame;
  ++n, sum += frame, csum += cpu;
  if (frame > worst) worst = frame;
  if (t - from >= 5) {
#ifdef FURA_PSP
    extern uint32_t gu_wait, stream_missed, stream_waited;
    fprintf(stderr, "ge wait %.1f ms a frame, map pieces in view not there yet %u, waited for %u\n", gu_wait / 1e3 / n, (unsigned)stream_missed, (unsigned)stream_waited), gu_wait = stream_missed = stream_waited = 0;
#endif
    if (rc_heap_next - RC_HEAP_BASE) fprintf(stderr, "physics heap %u KB\n", (unsigned)(rc_heap_next - RC_HEAP_BASE) >> 10);
    fprintf(stderr, "[%6.1f] screen %d  frame %.1f ms (cpu %.1f, worst %.1f, uneven %d of %d)  draws %u  tris %u  tex %u KB  buf %u KB  main free %u KB\n", t, app_screen(), sum / n * 1e3, csum / n * 1e3, worst * 1e3, uneven, n,
            (unsigned)GLC.n.draws / (unsigned)n, (unsigned)GLC.n.tris / (unsigned)n, (unsigned)(GLC.n.tex_bytes >> 10), (unsigned)(GLC.n.buf_bytes >> 10), (unsigned)(plat_mem_free() >> 10));
    from = t, sum = worst = csum = 0, n = uneven = 0, GLC.n.draws = GLC.n.tris = 0;
  }
}

/* AUDIO_DUMP=s: 10 s of the sound from second s on, as audio.raw (s16 of the machine's own order, 44.1 kHz stereo) */
static short *DUMP;
static volatile int DUMP_AT = -1;
#define DUMP_N 441000
static void mix(short *out, int frames) {
  int n = frames * SND_RATE / 44100;
  snd_mix(out, n);
  if (n < frames) /* (half the rate: each frame, and the mean of it and the next) */
    for (int i = n; i--;) for (int c = 0; c < 2; ++c) {
      int a = out[i * 2 + c], b = i + 1 < n ? out[i * 4 + 4 + c] : a;
      out[i * 4 + c] = (short)a, out[i * 4 + 2 + c] = (short)((a + b) / 2);
    }
  bgm_mix(out, frames);
  int at = DUMP_AT;
  if (at >= 0 && at + frames <= DUMP_N) memcpy(DUMP + at * 2, out, (size_t)frames * 4), DUMP_AT = at + frames;
}

int main(int argc, char **argv) {
  char data[256], save[300], path[320];
  if (plat_init(argc > 0 ? argv[0] : NULL, ROOT, data, sizeof ROOT)) return 1;
  snprintf(save, sizeof save, "%s/save", ROOT);
  mkdir(save, 0777);
  snprintf(path, sizeof path, "%s/log.txt", ROOT);
  if (freopen(path, "w", stderr)) setvbuf(stderr, NULL, _IOLBF, 512);
  fprintf(stderr, "Fura3DXPlus " EDITION ", data %s, saves in %s, main free %u KB\n", data, ROOT, (unsigned)(plat_mem_free() >> 10));
  setenv("WMMT_NO_HQ", "1", 0), setenv("WMMT_ANISO", "1", 0), setenv("WMMT_LODBIAS", "0", 0), setenv("WMMT_NO_OVERHEAD", "1", 0), setenv("WMMT_NO_SHARPEN", "1", 0);
  read_env();
  if (getenv("SAVE")) snprintf(save, sizeof save, "%s/%s", ROOT, getenv("SAVE")), mkdir(save, 0777); /* (a test on a console: not the player's own save) */
#ifdef FURA_PSP
  if (getenv("HOLD_KB")) for (int i = atoi(getenv("HOLD_KB")) / 256; i > 0; --i) malloc(256 << 10); /* (a test: a real PSP has less than PPSSPP) */
#endif
  if (glc_create(PLAT_W, PLAT_H_)) { fprintf(stderr, "no video\n"); plat_exit(); return 1; }
  fprintf(stderr, "video up, main free %u KB\n", (unsigned)(plat_mem_free() >> 10));
  glClearColor(0.1f, 0.2f, 0.5f, 1), glClear(GL_COLOR_BUFFER_BIT), glc_present();

  app_save_dir(save);
  hud_set_style(HUD_STYLE_ARCADE);
  double t0 = plat_time();
  if (app_init(data, LAYOUT_W, LAYOUT_H, LAYOUT_W, LAYOUT_H)) { fprintf(stderr, "app_init: %s\n", app_error()); plat_exit(); return 1; }
  fprintf(stderr, "app_init took %.1f s, main free %u KB\n", plat_time() - t0, (unsigned)(plat_mem_free() >> 10));
#ifdef MEMTRACE
  extern void memtrace(void);
  memtrace();
#endif
  app_console();
  app_memory_warning(); /* keep only the car models near the maker on show: all 47 are 80 MB */
  app_pad_only(1);
  app_set_pad_info(0, "PAD");
  app_display_hz(60);
  app_resize(PLAT_W, PLAT_H_);
  bgm_init(data);
  if (plat_audio(mix)) fprintf(stderr, "no sound\n");

  const char *track = NULL, *q = getenv("MT3DX_AUTOQUIT");
  double quit = q ? atof(q) : 0, last = 0, dump = getenv("AUDIO_DUMP") ? atof(getenv("AUDIO_DUMP")) : 0;
  t0 = plat_time();
  while (plat_running() && !app_exit_requested() && !SWEPT) {
    double t = plat_time() - t0, dt = last > 0 ? t - last : 1.0 / 60;
    last = t;
    if (quit > 0 && t > quit) { fprintf(stderr, "autoquit\n"); break; }
    if (dump > 0 && t >= dump && !DUMP) DUMP = malloc(DUMP_N * 4), DUMP_AT = DUMP ? 0 : -1;
    for (int p = 0; p < 4; ++p) pad_frame(p, t);
    script_check(t);
    if (getenv("MT3DX_AUTODRIVE") && app_racing()) app_key(APP_KEY_ACCEL, 1); /* (WMMT_PILOT=1 steers) */
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    app_frame((float)dt);
    if (app_movie() >= 0) app_movie_done(); /* no video player here */
    if (app_bgm() != track) track = app_bgm(), bgm_fade_in(app_bgm_fade()), bgm_play(track);
    bgm_next(app_bgm_next()), bgm_level(app_bgm_level());
    shot_check(t), sweep_check(t);
    double c = plat_time() - t0;
    glc_present();
    extern int glc_trace_n;
    glc_trace_n = 0;
    app_frame_done((plat_time() - t0 - c) * 1000);
    stats(t, dt, c - t);
#ifdef PROF
    extern void prof_frame(int);
    static double pt;
    prof_frame(t - pt >= 5 ? pt = t, 1 : 0);
#endif
  }
  if (DUMP_AT > 0) {
    snprintf(path, sizeof path, "%s/audio.raw", ROOT);
    FILE *f = fopen(path, "wb");
    if (f) fwrite(DUMP, 4, (size_t)DUMP_AT, f), fclose(f);
    fprintf(stderr, "audio.raw: %d frames\n", DUMP_AT);
  }
  fprintf(stderr, "bye\n");
  plat_exit();
  return 0;
}
