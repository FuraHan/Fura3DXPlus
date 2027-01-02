/* Nintendo Switch (Horizon OS / libnx / switch-sdl2 / switch-mesa) frontend for Fura3DXPlus.
 * Lives entirely in platform/switch/ so upstream src/ files stay unmodified.
 *
 * Features:
 * - 8 MB main-thread stack (__nx_main_thread_stack_size) for the recompiled i386 physics.
 * - Single-thread event + GLES2 render loop for safe Horizon OS appletMainLoop() handling
 *   (dock/undock, Home button suspend/resume, clean exit without Atmosphere crash reports).
 * - Official Horizon OS DVFS clock boost via clkrst (1785/768/1600 MHz, sessions closed
 *   immediately for sys-clk compatibility, original clocks restored on exit).
 * - Native Switch HD Rumble across Handheld, Pro Controller, Dual Joy-Con, and Single Joy-Con.
 * - Physical Nintendo Switch button labels (A = East, B = South, X = North, Y = West,
 *   L, R, ZL, ZR, +, -) with linker --wrap for bind_name/bind_axis_name so the in-game
 *   Controls menu shows real Switch button names and rebinds cleanly.
 * - Capacitive touchscreen support (SDL_FINGERDOWN / SDL_FINGERMOTION / SDL_FINGERUP)
 *   with synthetic mouse-event deduplication.
 * - Horizon OS network stack initialized via nifmInitialize + socketInitializeDefault()
 *   for LAN / Online Versus over Wi-Fi.
 */
#include <SDL.h>
#include <SDL_thread.h>
#include <dirent.h>
#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __SWITCH__
#include <switch.h>
/* 8 MB stack on the main thread for the statically recompiled arcade physics */
u32 __nx_main_thread_stack_size = 8 * 1024 * 1024;
#endif

#include "app.h"
#include "bgm.h"
#include "bind.h"
#include "gl.h"
#include "hud.h"
#include "menu.h"
#include "movie.h"
#include "netdiag.h"
#include "sound.h"
#include "ztnx_ipc.h"
#include "wheel.h"

#define LAYOUT_W 1024
#define LAYOUT_H 768
#define SWITCH_W 1280
#define SWITCH_H 720
#define EV_MAX 512

typedef struct {
  int kind, phase;
  float x, y;
  int code, flags;
  int player;
} input_ev;

static struct {
  SDL_Window *win;
  SDL_GLContext ctx;
  SDL_mutex *mx;
  SDL_AudioDeviceID audio;
  input_ev ev[EV_MAX];
  int n_ev, quit, win_w, win_h;
  int hud_touch;
  char log_file[1200];
  volatile int resized;
  char data_dir[1024], save_dir[1024];
  const char *bgm;
  int fail;
  int swap_ab_xy; /* 1 if SDL mapped SDL_CONTROLLER_BUTTON_A to raw button 1 (South/Switch B) instead of raw button 0 (East/Switch A) */
} P;

/* ---- Linker wrappers for bind_name / bind_axis_name / render_screen_env / fopen / rename ---- */
extern const char *__real_bind_name(const bind_slot *s);
extern const char *__real_bind_axis_name(int axis);
extern FILE *__real_fopen(const char *path, const char *mode);
extern int __real_rename(const char *oldpath, const char *newpath);

static int file_exists(const char *path) {
  struct stat st;
  return path && path[0] && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* Horizon OS fsFsRenameFile (like Windows) fails with EEXIST if newpath already exists.
 * Removing newpath first ensures garage_save() and ranking_save() always replace garage<n> / ranking. */
int __wrap_rename(const char *oldpath, const char *newpath) {
  if (oldpath && newpath && strcmp(oldpath, newpath) != 0 && file_exists(oldpath)) {
    if (file_exists(newpath)) remove(newpath);
  }
  return __real_rename(oldpath, newpath);
}

/* Recover any garage<n>.tmp or ranking.tmp left behind from earlier runs where rename() failed with EEXIST */
static int count_file_cars(const char *path, long *out_size) {
  FILE *f = __real_fopen(path, "rb");
  if (!f) {
    if (out_size) *out_size = -1;
    return -1;
  }
  char line[256];
  int cars = 0;
  while (fgets(line, sizeof line, f)) {
    if (!strncmp(line, "own ", 4)) cars++;
  }
  fseek(f, 0, SEEK_END);
  if (out_size) *out_size = ftell(f);
  fclose(f);
  return cars;
}

static void recover_stranded_tmp_saves(const char *save_dir) {
  for (int slot = 1; slot <= 8; ++slot) {
    char path[1100], tmp[1100], bak[1100];
    snprintf(tmp, sizeof tmp, "%s/garage%d.tmp", save_dir, slot);
    if (!file_exists(tmp)) continue;
    snprintf(path, sizeof path, "%s/garage%d", save_dir, slot);
    snprintf(bak, sizeof bak, "%s/garage%d.bak", save_dir, slot);
    long tmp_sz = -1, path_sz = -1;
    int tmp_cars = count_file_cars(tmp, &tmp_sz);
    if (tmp_cars >= 0 && tmp_sz > 0) {
      int path_cars = file_exists(path) ? count_file_cars(path, &path_sz) : -1;
      if (path_cars < 0 || tmp_cars > path_cars || (tmp_cars == path_cars && tmp_sz >= path_sz)) {
        if (path_sz > 0) {
          if (file_exists(bak)) remove(bak);
          __real_rename(path, bak);
        } else if (file_exists(path)) {
          remove(path);
        }
        if (__real_rename(tmp, path) == 0) {
          fprintf(stderr, "recovered stranded %s -> %s (%d car(s), %ld bytes)\n", tmp, path, tmp_cars, tmp_sz);
        }
      }
    }
  }
  {
    char path[1100], tmp[1100];
    snprintf(tmp, sizeof tmp, "%s/ranking.tmp", save_dir);
    if (file_exists(tmp)) {
      snprintf(path, sizeof path, "%s/ranking", save_dir);
      long tmp_sz = -1, path_sz = -1;
      count_file_cars(tmp, &tmp_sz);
      if (file_exists(path)) count_file_cars(path, &path_sz);
      if (tmp_sz > 0 && tmp_sz >= path_sz) {
        if (file_exists(path)) remove(path);
        __real_rename(tmp, path);
      }
    }
  }
}

/* Skip mid-frame 1280x720 backbuffer copy (cars use the static reflection map, like arcade/Pi) */
int __wrap_render_screen_env(int w, int h) {
  (void)w;
  (void)h;
  return 0;
}

/* Prevent per-frame synchronous SD card writes to perf.log during races/menus unless MT3DX_PERF is set,
 * and pre-check read-only opens with stat() so missing optional files don't spam Horizon OS OpenFile(202). */
FILE *__wrap_fopen(const char *path, const char *mode) {
  if (path && !getenv("MT3DX_PERF")) {
    size_t len = strlen(path);
    if (len >= 8 && !strcmp(path + len - 8, "perf.log")) {
      return NULL;
    }
  }
  if (path && mode && mode[0] == 'r' && !strchr(mode, '+')) {
    struct stat st;
    if (stat(path, &st) != 0 && errno == ENOENT) {
      return NULL;
    }
  }
  return __real_fopen(path, mode);
}

#ifdef __SWITCH__
/* Safe Horizon OS official DVFS clock boost via clkrst (8.0.0+ / 23.0.1).
 * Sets Nintendo's official maximum table clocks:
 *   CPU: 1785 MHz (vs 1020 MHz stock)
 *   GPU: 768 MHz  (or 460.8 MHz handheld fallback, vs 307.2 MHz stock)
 *   EMC: 1600 MHz (vs 1331.2 MHz stock)
 * Sessions are closed immediately after setting so sys-clk / NX Overclock overlay can still override at any time. */
static u32 orig_cpu_hz, orig_gpu_hz, orig_emc_hz;

static void nx_set_clock(PcvModuleId mod, u32 hz, u32 fallback_hz, u32 *orig_out) {
  ClkrstSession sess;
  if (R_SUCCEEDED(clkrstOpenSession(&sess, mod, 3))) {
    if (orig_out && *orig_out == 0) clkrstGetClockRate(&sess, orig_out);
    if (R_FAILED(clkrstSetClockRate(&sess, hz)) && fallback_hz > 0) {
      clkrstSetClockRate(&sess, fallback_hz);
    }
    u32 cur = 0;
    clkrstGetClockRate(&sess, &cur);
    fprintf(stderr, "clock module 0x%x: %u MHz\n", (unsigned)mod, (unsigned)(cur / 1000000));
    clkrstCloseSession(&sess);
  }
}

static void nx_boost_clocks_init(void) {
  if (R_SUCCEEDED(clkrstInitialize())) {
    nx_set_clock(PcvModuleId_CpuBus, 1785000000u, 1020000000u, &orig_cpu_hz);
    nx_set_clock(PcvModuleId_GPU, 768000000u, 460800000u, &orig_gpu_hz);
    nx_set_clock(PcvModuleId_EMC, 1600000000u, 1331200000u, &orig_emc_hz);
    clkrstExit();
  }
}

static void nx_boost_clocks_restore(void) {
  if (R_SUCCEEDED(clkrstInitialize())) {
    if (orig_cpu_hz) nx_set_clock(PcvModuleId_CpuBus, orig_cpu_hz, 0, NULL);
    if (orig_gpu_hz) nx_set_clock(PcvModuleId_GPU, orig_gpu_hz, 0, NULL);
    if (orig_emc_hz) nx_set_clock(PcvModuleId_EMC, orig_emc_hz, 0, NULL);
    clkrstExit();
  }
}
#endif

static int pad_kind = APP_PAD_SWITCH; /* the controller 1P used last (pad_kind_now) */

const char *__wrap_bind_name(const bind_slot *s) {
  if (s && s->kind == BIND_PAD && pad_kind >= APP_PAD_JOYCON_L) { /* one held sideways: SDL's Switch driver gives its buttons by their place, here is what stands on them */
    const int l = pad_kind == APP_PAD_JOYCON_L;
    switch (s->code) {
    case BP_A: return l ? "DOWN ARROW" : "X";
    case BP_B: return l ? "LEFT ARROW" : "A";
    case BP_X: return l ? "RIGHT ARROW" : "Y";
    case BP_Y: return l ? "UP ARROW" : "B";
    case BP_BACK: return "STICK PRESS"; /* (these two swapped: nx_code) */
    case BP_START: return l ? "- (MINUS)" : "+ (PLUS)";
    case BP_LT: return "SL";
    case BP_RT: return "SR";
    case BP_DUP: return "STICK UP";
    case BP_DDOWN: return "STICK DOWN";
    case BP_DLEFT: return "STICK LEFT";
    case BP_DRIGHT: return "STICK RIGHT";
    default: break;
    }
  }
  if (s && s->kind == BIND_PAD) {
    switch (s->code) {
    case BP_A: return "A";
    case BP_B: return "B";
    case BP_X: return "X";
    case BP_Y: return "Y";
    case BP_BACK: return "- (MINUS)";
    case BP_START: return "+ (PLUS)";
    case BP_LSTICK: return "L STICK";
    case BP_RSTICK: return "R STICK";
    case BP_LB: return "L";
    case BP_RB: return "R";
    case BP_DUP: return "D-PAD UP";
    case BP_DDOWN: return "D-PAD DOWN";
    case BP_DLEFT: return "D-PAD LEFT";
    case BP_DRIGHT: return "D-PAD RIGHT";
    case BP_STICK_LEFT: return "STICK LEFT";
    case BP_STICK_RIGHT: return "STICK RIGHT";
    case BP_STICK_UP: return "STICK UP";
    case BP_STICK_DOWN: return "STICK DOWN";
    case BP_RT: return "ZR";
    case BP_LT: return "ZL";
    default: break;
    }
  }
  return __real_bind_name(s);
}

const char *__wrap_bind_axis_name(int axis) {
  if (axis == AXIS_TRIGL) return "ZL TRIGGER";
  if (axis == AXIS_TRIGR) return "ZR TRIGGER";
  return __real_bind_axis_name(axis);
}

static double now_s(void) {
  return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
}

static void push_input_p(int player, int bkind, int code, int flags) {
  SDL_LockMutex(P.mx);
  if (P.n_ev < EV_MAX) P.ev[P.n_ev++] = (input_ev){ 2, bkind, 0, 0, code, flags, player };
  SDL_UnlockMutex(P.mx);
}

static void push_ev(int kind, int phase, float x, float y) {
  SDL_LockMutex(P.mx);
  if (P.n_ev < EV_MAX) P.ev[P.n_ev++] = (input_ev){ kind, phase, x, y, 0, 0, 0 };
  SDL_UnlockMutex(P.mx);
}

static void push_touch(int finger_id, int phase, float x, float y) {
  SDL_LockMutex(P.mx);
  if (P.n_ev < EV_MAX) P.ev[P.n_ev++] = (input_ev){ 0, phase, x, y, finger_id + 1, 0, 0 };
  SDL_UnlockMutex(P.mx);
}

static void push_axis_p(int player, int axis, int v) {
  SDL_LockMutex(P.mx);
  if (P.n_ev < EV_MAX) P.ev[P.n_ev++] = (input_ev){ 3, axis, v / 32767.0f, 0, 0, 0, player };
  SDL_UnlockMutex(P.mx);
}

/* ---- Sound: 44.1 kHz stereo int16 ---- */
static void audio_cb(void *user, Uint8 *stream, int len) {
  (void)user;
  snd_mix((short *)stream, len / 4);
  bgm_mix((short *)stream, len / 4);
  movie_mix((short *)stream, len / 4);
}

static void audio_open(void) {
  SDL_AudioSpec want, have;
  SDL_zero(want);
  want.freq = SND_RATE;
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 2048;
  want.callback = audio_cb;
  P.audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
  if (!P.audio) {
    fprintf(stderr, "no audio: %s\n", SDL_GetError());
    return;
  }
  fprintf(stderr, "audio: %d Hz, %d ch, %d frames per buffer\n", have.freq, have.channels, have.samples);
  SDL_PauseAudioDevice(P.audio, 0);
}

static const char *key_name(int code) { return SDL_GetKeyName((SDL_Keycode)code); }

/* ---- Black Level FBO post-processing ---- */
#ifndef GL_DEPTH24_STENCIL8
#define GL_DEPTH24_STENCIL8 0x88F0
#endif

static struct {
  int w, h;
  GLuint fbo, tex, rb, prog, vbo;
  GLint u_k;
} LV;

static GLuint compile_shader(GLenum type, const char *src) {
  GLuint sh = glCreateShader(type);
  glShaderSource(sh, 1, &src, NULL);
  glCompileShader(sh);
  return sh;
}

static void lv_ensure(int w, int h) {
  if (!LV.fbo) {
    glGenTextures(1, &LV.tex);
    glGenRenderbuffers(1, &LV.rb);
    glGenFramebuffers(1, &LV.fbo);
    GLuint vs = compile_shader(GL_VERTEX_SHADER,
      "attribute vec2 p; varying vec2 uv;\n"
      "void main() { uv = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }\n");
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER,
      "precision mediump float; uniform sampler2D t; uniform vec2 k; varying vec2 uv;\n"
      "void main() { gl_FragColor = vec4(clamp((texture2D(t, uv).rgb - k.x) * k.y, 0.0, 1.0), 1.0); }\n");
    LV.prog = glCreateProgram();
    glAttachShader(LV.prog, vs);
    glAttachShader(LV.prog, fs);
    glBindAttribLocation(LV.prog, 0, "p");
    glLinkProgram(LV.prog);
    LV.u_k = glGetUniformLocation(LV.prog, "k");
    static const float quad[8] = { -1, -1, 1, -1, -1, 1, 1, 1 };
    glGenBuffers(1, &LV.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, LV.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
  }
  if (LV.w == w && LV.h == h) return;
  glBindTexture(GL_TEXTURE_2D, LV.tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glBindRenderbuffer(GL_RENDERBUFFER, LV.rb);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
  glBindFramebuffer(GL_FRAMEBUFFER, LV.fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, LV.tex, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, LV.rb);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, LV.rb);
  LV.w = w, LV.h = h;
}

static void lv_present(int level, int w, int h, int win_w, int win_h) {
  GLint prog, abuf, vao, tex, vp[4], act;
  GLboolean blend, depth, stencil, cull, scissor, dither;
  glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &abuf);
  glGetIntegerv(0x85B5 /* GL_VERTEX_ARRAY_BINDING_OES */, &vao);
  glGetIntegerv(GL_ACTIVE_TEXTURE, &act);
  glActiveTexture(GL_TEXTURE0);
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
  glGetIntegerv(GL_VIEWPORT, vp);
  blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST), stencil = glIsEnabled(GL_STENCIL_TEST);
  cull = glIsEnabled(GL_CULL_FACE), scissor = glIsEnabled(GL_SCISSOR_TEST), dither = glIsEnabled(GL_DITHER);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, win_w, win_h);
  glDisable(GL_BLEND), glDisable(GL_DEPTH_TEST), glDisable(GL_STENCIL_TEST), glDisable(GL_CULL_FACE), glDisable(GL_SCISSOR_TEST), glDisable(GL_DITHER);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glViewport(0, 0, w, h);
  float b = (float)level * 0.0125f, white = 1.0f - 1.25f * b;
  glBindVertexArrayOES(0);
  glUseProgram(LV.prog);
  glUniform2f(LV.u_k, b, 1.0f / (white - b));
  glBindTexture(GL_TEXTURE_2D, LV.tex);
  glBindBuffer(GL_ARRAY_BUFFER, LV.vbo);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void *)0);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glDisableVertexAttribArray(0);
  glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
  glActiveTexture((GLenum)act);
  glBindBuffer(GL_ARRAY_BUFFER, (GLuint)abuf);
  glBindVertexArrayOES((GLuint)vao);
  glUseProgram((GLuint)prog);
  glViewport(vp[0], vp[1], vp[2], vp[3]);
  if (blend) glEnable(GL_BLEND);
  if (depth) glEnable(GL_DEPTH_TEST);
  if (stencil) glEnable(GL_STENCIL_TEST);
  if (cull) glEnable(GL_CULL_FACE);
  if (scissor) glEnable(GL_SCISSOR_TEST);
  if (dither) glEnable(GL_DITHER);
}

/* ---- Controllers, Native Switch HD Rumble, Multi-Pad Local Multi & Native Pairing Applet ---- */
static SDL_GameController *PAD[8];
static SDL_JoystickID PAD_ID[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static int PAD_SWAP[8];
static double PAD_NEXT[9][BP_COUNT];
static int PAD_HELD[9][BP_COUNT];

static int pad_slot_by_id(SDL_JoystickID id) {
  for (int i = 0; i < 8; ++i)
    if (PAD[i] && PAD_ID[i] == id) return i;
  return -1;
}

static int pad_slot_to_player(int slot) {
  if (slot < 0 || slot >= 8) return -1;
  if (!app_local_active()) return 0;
  /* Switch / handheld is pad-only (no keyboard): physical controller slot 0..3 maps directly to 1P..4P */
  return slot < 4 ? slot : -1;
}

#ifdef __SWITCH__
static const char *nx_slot_name(int slot) {
  if (slot < 0 || slot >= 4) return NULL;
  if (slot == 0 && (hidGetNpadStyleSet(HidNpadIdType_Handheld) & HidNpadStyleTag_NpadHandheld))
    return "HANDHELD";
  static const HidNpadIdType NPAD_IDS[4] = { HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4 };
  u32 st = hidGetNpadStyleSet(NPAD_IDS[slot]);
  if (st & HidNpadStyleTag_NpadFullKey) return "PRO CONTROLLER";
  if (st & HidNpadStyleTag_NpadJoyDual) return "DUAL JOY-CON";
  if (st & HidNpadStyleTag_NpadJoyLeft) return "JOY-CON (L)";
  if (st & HidNpadStyleTag_NpadJoyRight) return "JOY-CON (R)";
  if (st & HidNpadStyleTag_NpadGc) return "GAMECUBE PAD";
  if (st) return "SWITCH CONTROLLER";
  return NULL;
}
#endif

/* what a slot holds: one Joy-Con held sideways, or a controller with everything on it */
static int pad_slot_kind(int slot) {
#ifdef __SWITCH__
  static const HidNpadIdType IDS[8] = { HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4, HidNpadIdType_No5, HidNpadIdType_No6, HidNpadIdType_No7, HidNpadIdType_No8 };
  const u32 st = hidGetNpadStyleSet(IDS[slot]);
  return st & HidNpadStyleTag_NpadJoyLeft ? APP_PAD_JOYCON_L : st & HidNpadStyleTag_NpadJoyRight ? APP_PAD_JOYCON_R : APP_PAD_SWITCH;
#else
  return pad_kind;
#endif
}
/* one Joy-Con's + or - comes as BACK and its stick press as START (SDL's Switch driver): swapped, so that + or - pauses there too. A button let go
 * of is the one it was pressed as, whatever the slot holds by then */
static int nx_code(int slot, int code, int down) {
  static unsigned char turned[8][2];
  if ((code != BP_BACK && code != BP_START) || slot < 0 || slot >= 8) return code;
  unsigned char *t = &turned[slot][code == BP_START];
  if (down) *t = pad_slot_kind(slot) >= APP_PAD_JOYCON_L;
  return *t ? BP_BACK + BP_START - code : code;
}

/* each frame: the buttons' names follow the controller 1P holds */
static int pad_last;
static void pad_kind_now(void) {
  pad_kind = pad_slot_kind(pad_last);
  app_pad_kind(pad_kind);
}

static void pad_publish_names(void) {
  for (int i = 0; i < 4; ++i) {
#ifdef __SWITCH__
    app_set_pad_info(i, nx_slot_name(i));
#else
    const char *nm = PAD[i] ? SDL_GameControllerName(PAD[i]) : NULL;
    app_set_pad_info(i, nm && *nm ? nm : NULL);
#endif
  }
}

#ifdef __SWITCH__
static HidVibrationDeviceHandle vib_handheld[2];
static HidVibrationDeviceHandle vib_fullkey[4][2];
static HidVibrationDeviceHandle vib_joydual[4][2];
static HidVibrationDeviceHandle vib_joyleft[4];
static HidVibrationDeviceHandle vib_joyright[4];
static int vib_handheld_ok;
static int vib_fullkey_ok[4], vib_joydual_ok[4], vib_joyleft_ok[4], vib_joyright_ok[4];

static void nx_rumble_init(void) {
  static const HidNpadIdType NPAD_IDS[4] = { HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4 };
  vib_handheld_ok = R_SUCCEEDED(hidInitializeVibrationDevices(vib_handheld, 2, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld));
  for (int p = 0; p < 4; ++p) {
    vib_fullkey_ok[p] = R_SUCCEEDED(hidInitializeVibrationDevices(vib_fullkey[p], 2, NPAD_IDS[p], HidNpadStyleTag_NpadFullKey));
    vib_joydual_ok[p] = R_SUCCEEDED(hidInitializeVibrationDevices(vib_joydual[p], 2, NPAD_IDS[p], HidNpadStyleTag_NpadJoyDual));
    vib_joyleft_ok[p] = R_SUCCEEDED(hidInitializeVibrationDevices(&vib_joyleft[p], 1, NPAD_IDS[p], HidNpadStyleTag_NpadJoyLeft));
    vib_joyright_ok[p] = R_SUCCEEDED(hidInitializeVibrationDevices(&vib_joyright[p], 1, NPAD_IDS[p], HidNpadStyleTag_NpadJoyRight));
  }
  fprintf(stderr, "HD Rumble init: handheld=%d p1(fk=%d jd=%d jl=%d jr=%d)\n",
          vib_handheld_ok, vib_fullkey_ok[0], vib_joydual_ok[0], vib_joyleft_ok[0], vib_joyright_ok[0]);
}

static void nx_rumble_send_p(int p, float lo, float hi) {
  if (p < 0 || p >= 4) return;
  if (lo < 0.0f) lo = 0.0f;
  if (lo > 1.0f) lo = 1.0f;
  if (hi < 0.0f) hi = 0.0f;
  if (hi > 1.0f) hi = 1.0f;
  HidVibrationValue v = {
    .amp_low = lo,
    .freq_low = 160.0f,
    .amp_high = hi,
    .freq_high = 320.0f,
  };
  HidVibrationValue vals[2] = { v, v };
  static const HidNpadIdType NPAD_IDS[4] = { HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4 };
  if (p == 0 && vib_handheld_ok && (hidGetNpadStyleSet(HidNpadIdType_Handheld) & HidNpadStyleTag_NpadHandheld)) {
    hidSendVibrationValues(vib_handheld, vals, 2);
  }
  u32 st = hidGetNpadStyleSet(NPAD_IDS[p]);
  if (vib_fullkey_ok[p] && (st & HidNpadStyleTag_NpadFullKey)) {
    hidSendVibrationValues(vib_fullkey[p], vals, 2);
  }
  if (vib_joydual_ok[p] && (st & HidNpadStyleTag_NpadJoyDual)) {
    hidSendVibrationValues(vib_joydual[p], vals, 2);
  }
  if (vib_joyleft_ok[p] && (st & HidNpadStyleTag_NpadJoyLeft)) {
    hidSendVibrationValue(vib_joyleft[p], &v);
  }
  if (vib_joyright_ok[p] && (st & HidNpadStyleTag_NpadJoyRight)) {
    hidSendVibrationValue(vib_joyright[p], &v);
  }
}

static void nx_rumble_stop(void) {
  for (int p = 0; p < 4; ++p) nx_rumble_send_p(p, 0.0f, 0.0f);
}
#endif

static void pad_rumble_frame(void) {
  static Uint16 sent_low[4], sent_high[4];
  static Uint32 sent_at[4];
  Uint32 now = SDL_GetTicks();
  int n_pl = app_local_active() ? 4 : 1;
  for (int p = 0; p < 4; ++p) {
    float lo = 0.0f, hi = 0.0f;
    if (p < n_pl) app_rumble_p(p, &lo, &hi);
    Uint16 l = (Uint16)(lo * 65535.0f), h = (Uint16)(hi * 65535.0f);
    int changed = abs((int)l - (int)sent_low[p]) > 1500 || abs((int)h - (int)sent_high[p]) > 1500
               || ((l == 0) != (sent_low[p] == 0)) || ((h == 0) != (sent_high[p] == 0));
    if (!changed && !((l || h) && now - sent_at[p] >= 80)) continue;
#ifdef __SWITCH__
    nx_rumble_send_p(p, lo, hi);
#else
    if (PAD[p]) SDL_GameControllerRumble(PAD[p], l, h, l || h ? 120 : 0);
#endif
    sent_low[p] = l, sent_high[p] = h, sent_at[p] = now;
  }
}

static void pad_open(int index) {
  if (!SDL_IsGameController(index)) return;
  SDL_JoystickID dev_id = SDL_JoystickGetDeviceInstanceID(index);
  for (int i = 0; i < 8; ++i) {
    if (PAD[i] && PAD_ID[i] == dev_id) return; /* already open */
  }
  for (int i = 0; i < 8; ++i) {
    if (!PAD[i]) {
      PAD[i] = SDL_GameControllerOpen(index);
      if (PAD[i]) {
        PAD_ID[i] = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(PAD[i]));
        /* In switch-sdl2's joystick driver, raw button 0 is always HidNpadButton_A (physical Switch A, East)
         * and raw button 1 is always HidNpadButton_B (physical Switch B, South).
         * Check which raw button SDL_CONTROLLER_BUTTON_A is bound to so physical Switch A is ALWAYS BP_A! */
        PAD_SWAP[i] = 0;
        SDL_GameControllerButtonBind bind_a = SDL_GameControllerGetBindForButton(PAD[i], SDL_CONTROLLER_BUTTON_A);
        if (bind_a.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON && bind_a.value.button == 1) {
          PAD_SWAP[i] = 1;
          P.swap_ab_xy = 1;
        }
        fprintf(stderr, "pad %d: %s (id=%d swap_ab_xy=%d)\n", i, SDL_GameControllerName(PAD[i]), (int)PAD_ID[i], PAD_SWAP[i]);
        pad_publish_names();
      }
      return;
    }
  }
}

static void pad_input_slot(int slot, int code, int down);
static void pad_close(SDL_JoystickID id) {
  for (int i = 0; i < 8; ++i)
    if (PAD[i] && PAD_ID[i] == id) {
      for (int c = 0; c < BP_COUNT; ++c) pad_input_slot(i, c, 0); /* (what it held is let go of) */
      for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX && pad_slot_to_player(i) >= 0; ++a) push_axis_p(pad_slot_to_player(i), a, 0);
      SDL_GameControllerClose(PAD[i]);
      PAD[i] = NULL;
      PAD_ID[i] = -1;
      PAD_SWAP[i] = 0;
      pad_publish_names();
    }
}

static void pad_input_slot(int slot, int code, int down) {
  if (slot < 0 || slot >= 9 || code < 0 || code >= BP_COUNT || PAD_HELD[slot][code] == down) return;
  PAD_HELD[slot][code] = down;
  if (down) PAD_NEXT[slot][code] = now_s() + 0.4;
  int pl = slot == 8 ? 0 : pad_slot_to_player(slot);
  if (pl == 0 && slot < 8 && down) pad_last = slot;
  if (pl >= 0) push_input_p(pl, BIND_PAD, code, down);
}

static void pad_repeat(void) {
  double t = now_s();
  for (int s = 0; s < 9; ++s) {
    if (s < 8 && !PAD[s]) continue;
    int pl = s == 8 ? 0 : pad_slot_to_player(s);
    if (pl < 0) continue;
    for (int c = 0; c < BP_COUNT; ++c)
      if (PAD_HELD[s][c] && t >= PAD_NEXT[s][c]) {
        push_input_p(pl, BIND_PAD, c, 1 | 2);
        PAD_NEXT[s][c] = t + 0.12;
      }
  }
}

static void pad_button_id(SDL_JoystickID id, int button, int down) {
  int slot = pad_slot_by_id(id);
  if (slot < 0) return;
  if (PAD_SWAP[slot]) {
    if (button == SDL_CONTROLLER_BUTTON_A) button = SDL_CONTROLLER_BUTTON_B;
    else if (button == SDL_CONTROLLER_BUTTON_B) button = SDL_CONTROLLER_BUTTON_A;
    else if (button == SDL_CONTROLLER_BUTTON_X) button = SDL_CONTROLLER_BUTTON_Y;
    else if (button == SDL_CONTROLLER_BUTTON_Y) button = SDL_CONTROLLER_BUTTON_X;
  }
  static const signed char CODE[SDL_CONTROLLER_BUTTON_MAX] = {
    [SDL_CONTROLLER_BUTTON_A] = BP_A,
    [SDL_CONTROLLER_BUTTON_B] = BP_B,
    [SDL_CONTROLLER_BUTTON_X] = BP_X,
    [SDL_CONTROLLER_BUTTON_Y] = BP_Y,
    [SDL_CONTROLLER_BUTTON_BACK] = BP_BACK,
    [SDL_CONTROLLER_BUTTON_START] = BP_START,
    [SDL_CONTROLLER_BUTTON_LEFTSTICK] = BP_LSTICK,
    [SDL_CONTROLLER_BUTTON_RIGHTSTICK] = BP_RSTICK,
    [SDL_CONTROLLER_BUTTON_LEFTSHOULDER] = BP_LB,
    [SDL_CONTROLLER_BUTTON_RIGHTSHOULDER] = BP_RB,
    [SDL_CONTROLLER_BUTTON_DPAD_UP] = BP_DUP,
    [SDL_CONTROLLER_BUTTON_DPAD_DOWN] = BP_DDOWN,
    [SDL_CONTROLLER_BUTTON_DPAD_LEFT] = BP_DLEFT,
    [SDL_CONTROLLER_BUTTON_DPAD_RIGHT] = BP_DRIGHT,
  };
  if (button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX || button == SDL_CONTROLLER_BUTTON_GUIDE) return;
  if (CODE[button] == 0 && button != SDL_CONTROLLER_BUTTON_A) return;
  pad_input_slot(slot, nx_code(slot, CODE[button], down), down);
}

static void pad_axis_input(int slot, int code, int v, int on, int off) {
  pad_input_slot(slot, code, PAD_HELD[slot][code] ? v > off : v > on);
}

static void wheel_axis_sink(int axis, int v) { push_axis_p(0, axis, v); }
static void wheel_button_sink(int code, int down) { pad_input_slot(8, code, down); }

static void pad_axis_id(SDL_JoystickID id, int axis, int v) {
  int slot = pad_slot_by_id(id);
  if (slot < 0) return;
  int pl = pad_slot_to_player(slot);
  if (pl >= 0) push_axis_p(pl, axis, v);
  switch (axis) {
  case SDL_CONTROLLER_AXIS_LEFTX:
    pad_axis_input(slot, BP_STICK_LEFT, -v, 14000, 8000);
    pad_axis_input(slot, BP_STICK_RIGHT, v, 14000, 8000);
    return;
  case SDL_CONTROLLER_AXIS_LEFTY:
    pad_axis_input(slot, BP_STICK_UP, -v, 14000, 8000);
    pad_axis_input(slot, BP_STICK_DOWN, v, 14000, 8000);
    return;
  case SDL_CONTROLLER_AXIS_RIGHTX: /* (bindable, as main_sdl.c's) */
    pad_axis_input(slot, BP_RSTICK_LEFT, -v, 14000, 8000);
    pad_axis_input(slot, BP_RSTICK_RIGHT, v, 14000, 8000);
    return;
  case SDL_CONTROLLER_AXIS_RIGHTY:
    pad_axis_input(slot, BP_RSTICK_UP, -v, 14000, 8000);
    pad_axis_input(slot, BP_RSTICK_DOWN, v, 14000, 8000);
    return;
  case SDL_CONTROLLER_AXIS_TRIGGERRIGHT:
    pad_axis_input(slot, BP_RT, v, 16000, 8000);
    return;
  case SDL_CONTROLLER_AXIS_TRIGGERLEFT:
    pad_axis_input(slot, BP_LT, v, 16000, 8000);
    return;
  }
}

#ifdef __SWITCH__
/* after a system page over the game: held buttons and stale events away, but the controllers that came and went meanwhile are taken */
static void nx_events_drop(void) {
  memset(PAD_HELD, 0, sizeof PAD_HELD);
  SDL_LockMutex(P.mx);
  P.n_ev = 0;
  SDL_UnlockMutex(P.mx);
  SDL_PumpEvents();
  SDL_Event drop;
  while (SDL_PollEvent(&drop)) {
    if (drop.type == SDL_CONTROLLERDEVICEADDED) pad_open(drop.cdevice.which);
    else if (drop.type == SDL_CONTROLLERDEVICEREMOVED) pad_close(drop.cdevice.which);
  }
}

/* Launch the official Horizon OS Controller Support applet ("Change Grip/Order") for 1P-4P pairing */
static void nx_show_controller_support(int min_p, int max_p) {
  if (min_p < 1) min_p = 1;
  if (min_p > 4) min_p = 4;
  if (max_p < min_p) max_p = min_p;
  if (max_p < 2) max_p = 4; /* always show the multi-controller grip/order UI so the user can pair pads */
  if (max_p > 4) max_p = 4;

  nx_rumble_stop();
  if (P.audio) SDL_PauseAudioDevice(P.audio, 1);

  HidLaControllerSupportArg arg;
  hidLaCreateControllerSupportArg(&arg);
  arg.hdr.player_count_min = (s8)min_p;
  arg.hdr.player_count_max = (s8)max_p;
  arg.hdr.enable_take_over_connection = 1;
  arg.hdr.enable_left_justify = 1;
  arg.hdr.enable_permit_joy_dual = 1;
  arg.hdr.enable_single_mode = 0;
  arg.hdr.enable_identification_color = 1;
  static const HidLaControllerSupportArgColor COLS[4] = {
    { 255,  89,  89, 255 }, /* 1P Red */
    {  89, 166, 255, 255 }, /* 2P Blue */
    {  89, 230, 115, 255 }, /* 3P Green */
    { 255, 217,  64, 255 }, /* 4P Yellow */
  };
  static const char *const LABS[4] = { "1P", "2P", "3P", "4P" };
  static const HidNpadIdType IDS[4] = { HidNpadIdType_No1, HidNpadIdType_No2, HidNpadIdType_No3, HidNpadIdType_No4 };
  arg.enable_explain_text = 1;
  for (int i = 0; i < 4; ++i) {
    arg.identification_color[i] = COLS[i];
    hidLaSetExplainText(&arg, LABS[i], IDS[i]);
  }

  HidLaControllerSupportResultInfo res;
  memset(&res, 0, sizeof res);
  Result rc = hidLaShowControllerSupport(&res, &arg);
  fprintf(stderr, "controller support applet: rc=0x%08x players=%d selected=0x%x\n",
          (unsigned)rc, (int)res.player_count, (unsigned)res.selected_id);

  nx_events_drop(); /* then refresh SDL gamepads & HD rumble handles */
  for (int i = 0; i < SDL_NumJoysticks(); ++i) pad_open(i);
  nx_rumble_init();
  pad_publish_names();
  if (P.audio) SDL_PauseAudioDevice(P.audio, 0);
}

/* The system's keyboard over the game: 1 and the text in buf, 0 cancelled. most: letters, not bytes */
static int nx_keyboard(const char *title, const char *sub, const char *guide, char *buf, size_t cap, int most) {
  if (!buf || cap < 2) return 0;
  int typed = 0;
  nx_rumble_stop();
  if (P.audio) SDL_PauseAudioDevice(P.audio, 1);

  SwkbdConfig kbd;
  if (R_SUCCEEDED(swkbdCreate(&kbd, 0))) {
    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetType(&kbd, SwkbdType_QWERTY);
    swkbdConfigSetHeaderText(&kbd, title);
    if (sub) swkbdConfigSetSubText(&kbd, sub);
    if (guide) swkbdConfigSetGuideText(&kbd, guide);
    swkbdConfigSetInitialText(&kbd, buf);
    swkbdConfigSetStringLenMax(&kbd, (u32)most);
    swkbdConfigSetOkButtonText(&kbd, "OK");
    char out[1024] = { 0 };
    Result rc = swkbdShow(&kbd, out, sizeof out);
    fprintf(stderr, "swkbd: rc=0x%08x\n", (unsigned)rc);
    if (R_SUCCEEDED(rc)) snprintf(buf, cap, "%s", out), typed = 1;
    swkbdClose(&kbd);
  }

  nx_events_drop();
  if (P.audio) SDL_PauseAudioDevice(P.audio, 0);
  return typed;
}

/* a text of MODS (app_text_hook): asked inside app_frame, so the keyboard waits for the main loop */
static struct { int most; char title[64], text[1024]; } nx_ask;
static void nx_ask_text(const char *title, const char *text, int max) {
  snprintf(nx_ask.title, sizeof nx_ask.title, "%s", title), snprintf(nx_ask.text, sizeof nx_ask.text, "%s", text);
  nx_ask.most = max;
}
#endif

static void fit_window(int ww, int wh, int *fw, int *fh) {
  *fw = ww > 1 ? ww : 1;
  *fh = wh > 1 ? wh : 1;
  if ((long)*fw * 3 < (long)*fh * 4) *fh = *fw * 3 / 4 > 0 ? *fw * 3 / 4 : 1;
}

static float to_layout_x(int x) {
  int fw, fh;
  fit_window(P.win_w, P.win_h, &fw, &fh);
  float width = (float)fw * LAYOUT_H / (float)fh, edge = (width - LAYOUT_W) * 0.5f;
  if (edge < 1.0f) edge = 0;
  return (float)x * (LAYOUT_W + 2.0f * edge) / (float)fw - edge;
}

static float to_layout_y(int y) {
  int fw, fh;
  fit_window(P.win_w, P.win_h, &fw, &fh);
  return (float)(y - (P.win_h - fh)) * LAYOUT_H / (float)fh;
}

static void mkdir_p(const char *path) {
  if (!path || !path[0]) return;
  char buf[1024];
  size_t len = strlen(path);
  if (len >= sizeof buf) return;
  memcpy(buf, path, len + 1);
  while (len > 1 && buf[len - 1] == '/') {
    if (len >= 6 && !strncmp(buf, "sdmc:/", 6) && len == 6) break;
    buf[--len] = '\0';
  }
  size_t i = 0;
  if (!strncmp(buf, "sdmc:/", 6)) i = 6;
  else if (buf[0] == '/') i = 1;
  for (; buf[i]; ++i) {
    if (buf[i] == '/') {
      buf[i] = '\0';
      mkdir(buf, 0755);
      buf[i] = '/';
    }
  }
  mkdir(buf, 0755);
}

static void join_path(char *out, size_t out_sz, const char *base, const char *sub) {
  size_t blen = strlen(base);
  while (blen > 1 && base[blen - 1] == '/') blen--;
  if (blen == 1 && base[0] == '/') snprintf(out, out_sz, "/%s", sub);
  else if (blen == 5 && !strncmp(base, "sdmc:", 5)) snprintf(out, out_sz, "sdmc:/%s", sub);
  else snprintf(out, out_sz, "%.*s/%s", (int)blen, base, sub);
}

static int ends_with_nro_ci(const char *s) {
  if (!s) return 0;
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == '"' || s[n - 1] == '\'' || s[n - 1] == ' ')) n--;
  return n > 4 && s[n - 4] == '.' &&
         (s[n - 3] == 'n' || s[n - 3] == 'N') &&
         (s[n - 2] == 'r' || s[n - 2] == 'R') &&
         (s[n - 1] == 'o' || s[n - 1] == 'O');
}

static void extract_nro_dir(const char *argv0, char *dir_out, size_t dir_sz, char *stem_out, size_t stem_sz) {
  dir_out[0] = '\0';
  stem_out[0] = '\0';
  if (!argv0 || !argv0[0]) return;
  while (*argv0 == ' ' || *argv0 == '"' || *argv0 == '\'') argv0++;
  size_t raw_len = strlen(argv0);
  while (raw_len > 0 && (argv0[raw_len - 1] == ' ' || argv0[raw_len - 1] == '"' || argv0[raw_len - 1] == '\'')) raw_len--;
  if (raw_len == 0) return;
  char norm[1024];
  size_t j = 0;
#ifdef __SWITCH__
  if (argv0[0] == '/') {
    memcpy(norm, "sdmc:", 5);
    j = 5;
  }
#endif
  for (size_t i = 0; i < raw_len && j + 1 < sizeof norm; ++i) {
    char c = argv0[i] == '\\' ? '/' : argv0[i];
    if (c == '/' && j > 0 && norm[j - 1] == '/') continue;
    norm[j++] = c;
  }
  norm[j] = '\0';

  const char *slash = strrchr(norm, '/');
  const char *base = slash ? slash + 1 : norm;
  if (slash && slash > norm) {
    size_t dlen = (size_t)(slash - norm);
    if (dlen == 5 && !strncmp(norm, "sdmc:", 5)) {
      snprintf(dir_out, dir_sz, "sdmc:/");
    } else if (dlen < dir_sz) {
      memcpy(dir_out, norm, dlen);
      dir_out[dlen] = '\0';
    }
  } else if (slash == norm) {
    snprintf(dir_out, dir_sz, "/");
  }

  size_t blen = strlen(base);
  if (blen > 4 &&
      (base[blen - 4] == '.') &&
      (base[blen - 3] == 'n' || base[blen - 3] == 'N') &&
      (base[blen - 2] == 'r' || base[blen - 2] == 'R') &&
      (base[blen - 1] == 'o' || base[blen - 1] == 'O')) {
    blen -= 4;
  }
  if (blen > 0 && blen < stem_sz) {
    memcpy(stem_out, base, blen);
    stem_out[blen] = '\0';
  }
}

static int try_base_dir(const char *base, char *data_out, size_t data_sz, char *save_out, size_t save_sz) {
  if (!base || !base[0]) return 0;
  char cand_data[1024], probe[1100];
  join_path(cand_data, sizeof cand_data, base, "data");
  join_path(probe, sizeof probe, cand_data, "menu.bin");
  if (!file_exists(probe)) return 0;
  snprintf(data_out, data_sz, "%s", cand_data);
  if (save_out && save_sz > 0) join_path(save_out, save_sz, base, "save");
  return 1;
}

static int starts_with_ci(const char *s, const char *prefix) {
  while (*prefix) {
    char a = *s++, b = *prefix++;
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
    if (a != b) return 0;
  }
  return 1;
}

static int is_root_dir(const char *p) {
  return !p || !p[0] || !strcmp(p, "/") || !strcmp(p, "sdmc:/") || !strcmp(p, "sdmc:");
}

static int scan_switch_dir_for_data(char *data_out, size_t data_sz, char *save_out, size_t save_sz) {
  static const char *const preferred[] = {
#ifdef FURA_LITE
    "sdmc:/switch/Fura3DXPlusLite",
    "sdmc:/switch/fura3dxpluslite",
    "sdmc:/switch/Fura3DXPlus",
#else
    "sdmc:/switch/Fura3DXPlus",
    "sdmc:/switch/fura3dxplus",
#endif
  };
  for (size_t i = 0; i < sizeof preferred / sizeof preferred[0]; ++i) {
    if (try_base_dir(preferred[i], data_out, data_sz, save_out, save_sz)) return 1;
  }
  DIR *d = opendir("sdmc:/switch");
  if (!d) return 0;
  struct dirent *ent;
  while ((ent = readdir(d)) != NULL) {
    if (ent->d_name[0] == '.' && (ent->d_name[1] == '\0' || (ent->d_name[1] == '.' && ent->d_name[2] == '\0')))
      continue;
    /* Keep Fura3DXPlus isolated from any old super3dx+nx / super3dxplus install on the same SD card */
    if (starts_with_ci(ent->d_name, "super3dx"))
      continue;
    char cand[1024];
    snprintf(cand, sizeof cand, "sdmc:/switch/%s", ent->d_name);
    if (try_base_dir(cand, data_out, data_sz, save_out, save_sz)) {
      closedir(d);
      return 1;
    }
  }
  closedir(d);
  return 0;
}

#if defined(__SWITCH__) && defined(WMMT_DK)
typedef struct {
  int active;
  u32 id;
  float x, y;
} nx_touch_slot;

static nx_touch_slot nx_touches[16];

static void nx_poll_touch(void) {
  HidTouchScreenState st;
  memset(&st, 0, sizeof st);
  if (hidGetTouchScreenStates(&st, 1) == 0) return;
  int seen[16] = { 0 };
  int cnt = st.count < 0 ? 0 : (st.count > 16 ? 16 : st.count);
  for (int i = 0; i < cnt; ++i) {
    u32 fid = st.touches[i].finger_id;
    float lx = to_layout_x((int)((float)st.touches[i].x * (float)P.win_w / (float)SWITCH_W));
    float ly = to_layout_y((int)((float)st.touches[i].y * (float)P.win_h / (float)SWITCH_H));
    int slot = -1;
    for (int j = 0; j < 16; ++j) {
      if (nx_touches[j].active && nx_touches[j].id == fid) { slot = j; break; }
    }
    if (slot >= 0) {
      seen[slot] = 1;
      nx_touches[slot].x = lx;
      nx_touches[slot].y = ly;
      push_touch((int)(fid & 0x7FFFFFFFu), TOUCH_MOVED, lx, ly);
    } else {
      for (int j = 0; j < 16; ++j) {
        if (!nx_touches[j].active) { slot = j; break; }
      }
      if (slot >= 0) {
        nx_touches[slot] = (nx_touch_slot){ 1, fid, lx, ly };
        seen[slot] = 1;
        push_touch((int)(fid & 0x7FFFFFFFu), TOUCH_BEGAN, lx, ly);
      }
    }
  }
  for (int j = 0; j < 16; ++j) {
    if (nx_touches[j].active && !seen[j]) {
      push_touch((int)(nx_touches[j].id & 0x7FFFFFFFu), TOUCH_ENDED, nx_touches[j].x, nx_touches[j].y);
      nx_touches[j].active = 0;
    }
  }
}
#endif

/* app_busy_hook: a picture while packs are unpacked */
static int busy_begin(int r[4]) {
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  r[0] = r[1] = 0;
  fit_window(P.win_w, P.win_h, &r[2], &r[3]);
  return 1;
}
static void busy_end(void) {
#ifdef WMMT_DK
  dkgl_present();
#else
  SDL_GL_SwapWindow(P.win);
#endif
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void poll_events(int *left_down, int *finger_down) {
#if defined(__SWITCH__) && defined(WMMT_DK)
  nx_poll_touch();
#endif
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
    switch (e.type) {
    case SDL_QUIT:
      P.quit = 1;
      break;
    case SDL_CONTROLLERDEVICEADDED:
      pad_open(e.cdevice.which);
      break;
    case SDL_CONTROLLERDEVICEREMOVED:
      pad_close(e.cdevice.which);
      break;
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
      if (e.cbutton.which != wheel_instance())
        pad_button_id(e.cbutton.which, e.cbutton.button, e.type == SDL_CONTROLLERBUTTONDOWN);
      break;
    case SDL_CONTROLLERAXISMOTION:
      if (e.caxis.which != wheel_instance())
        pad_axis_id(e.caxis.which, e.caxis.axis, e.caxis.value);
      break;
    case SDL_JOYDEVICEADDED:
    case SDL_JOYDEVICEREMOVED:
    case SDL_JOYAXISMOTION:
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP:
    case SDL_JOYHATMOTION:
      wheel_event(&e);
      break;
    case SDL_WINDOWEVENT:
      if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
        SDL_GetWindowSize(P.win, &P.win_w, &P.win_h);
        P.resized = 1;
      }
      break;
    case SDL_FINGERDOWN:
      *finger_down = 1;
      *left_down = 0;
      push_ev(0, TOUCH_BEGAN, to_layout_x((int)(e.tfinger.x * P.win_w)), to_layout_y((int)(e.tfinger.y * P.win_h)));
      break;
    case SDL_FINGERMOTION:
      if (*finger_down)
        push_ev(0, TOUCH_MOVED, to_layout_x((int)(e.tfinger.x * P.win_w)), to_layout_y((int)(e.tfinger.y * P.win_h)));
      break;
    case SDL_FINGERUP:
      if (*finger_down) {
        *finger_down = 0;
        push_ev(0, TOUCH_ENDED, to_layout_x((int)(e.tfinger.x * P.win_w)), to_layout_y((int)(e.tfinger.y * P.win_h)));
      }
      break;
    case SDL_MOUSEBUTTONDOWN:
      if (!*finger_down && e.button.button == SDL_BUTTON_LEFT) {
        *left_down = 1;
        push_ev(0, TOUCH_BEGAN, to_layout_x(e.button.x), to_layout_y(e.button.y));
      }
      break;
    case SDL_MOUSEMOTION:
      if (!*finger_down && *left_down)
        push_ev(0, TOUCH_MOVED, to_layout_x(e.motion.x), to_layout_y(e.motion.y));
      break;
    case SDL_MOUSEBUTTONUP:
      if (!*finger_down && e.button.button == SDL_BUTTON_LEFT && *left_down) {
        *left_down = 0;
        push_ev(0, TOUCH_ENDED, to_layout_x(e.button.x), to_layout_y(e.button.y));
      }
      break;
    case SDL_KEYDOWN:
    case SDL_KEYUP: {
      int down = e.type == SDL_KEYDOWN, sym = (int)e.key.keysym.sym;
      if (down && sym == SDLK_ESCAPE && !app_bind_capturing()) P.quit = 1;
      push_input_p(0, BIND_KEY, sym, down | (e.key.repeat ? 2 : 0));
      break;
    }
    }
  }
}

#ifdef __SWITCH__
/* capture.c's gallery export of a photo: the system Album (capssu takes a 1280x720 RGBA8 picture, top row first). The frame is fitted into it, black bars for another
 * aspect ratio, each album pixel the average of the box of frame pixels it covers. It only works while the game runs as an application; from the album-less applet
 * mode the service refuses and the photo stays in the save folder (0). */
int platform_gallery_photo(const char *png_path, const unsigned char *rgba, int w, int h) {
  (void)png_path;
  enum { AW = 1280, AH = 720 };
  static int up = 0;
  if (!up && R_FAILED(capssuInitialize())) return 0;
  up = 1;
  uint8_t *out = memalign(0x1000, AW * AH * 4);
  if (!out || w < 1 || h < 1) return free(out), 0;
  memset(out, 0, AW * AH * 4);
  for (int i = 3; i < AW * AH * 4; i += 4) out[i] = 255;
  float sc = (float)AW / (float)w < (float)AH / (float)h ? (float)AW / (float)w : (float)AH / (float)h;
  int dw = (int)((float)w * sc), dh = (int)((float)h * sc), ox = (AW - dw) / 2, oy = (AH - dh) / 2;
  for (int y = 0; y < dh; ++y) {
    int sy0 = (int)((float)y / sc), sy1 = (int)((float)(y + 1) / sc);
    if (sy1 <= sy0) sy1 = sy0 + 1;
    if (sy1 > h) sy1 = h;
    for (int x = 0; x < dw; ++x) {
      int sx0 = (int)((float)x / sc), sx1 = (int)((float)(x + 1) / sc), n = 0;
      unsigned sum[3] = { 0, 0, 0 };
      if (sx1 <= sx0) sx1 = sx0 + 1;
      if (sx1 > w) sx1 = w;
      for (int yy = sy0; yy < sy1; ++yy)
        for (int xx = sx0; xx < sx1; ++xx) {
          const unsigned char *p = rgba + ((size_t)(h - 1 - yy) * (size_t)w + (size_t)xx) * 4; /* (the frame is bottom-up) */
          sum[0] += p[0], sum[1] += p[1], sum[2] += p[2], ++n;
        }
      if (!n) continue;
      uint8_t *o = out + ((size_t)(oy + y) * AW + (size_t)(ox + x)) * 4;
      o[0] = (uint8_t)(sum[0] / (unsigned)n), o[1] = (uint8_t)(sum[1] / (unsigned)n), o[2] = (uint8_t)(sum[2] / (unsigned)n);
    }
  }
  CapsApplicationAlbumEntry e;
  Result rc = capssuSaveScreenShot(out, AW * AH * 4, AlbumReportOption_Disable, AlbumImageOrientation_Unknown0, &e);
  free(out);
  if (R_FAILED(rc)) fprintf(stderr, "capture: album refused the photo (0x%x)\n", rc);
  return R_SUCCEEDED(rc);
}
#endif

int main(int argc, char **argv) {
#ifdef __SWITCH__
  /* Initialize nifm (for Switch IP/mask/gateway & LAN status) and BSD sockets with buffers sized
   * for 60 Hz 4-player cross-platform UDP racing + concurrent UPnP/STUN NAT worker thread. */
  Result nifm_rc = nifmInitialize(NifmServiceType_User);
  int nifm_ok = R_SUCCEEDED(nifm_rc);
  SocketInitConfig sock_cfg = *socketGetDefaultInitConfig();
  sock_cfg.udp_tx_buf_size = 0x10000; /* 64 KB */
  sock_cfg.udp_rx_buf_size = 0x20000; /* 128 KB */
  sock_cfg.sb_efficiency = 4;
  sock_cfg.num_bsd_sessions = 8; /* a thread waiting in poll or select (an online request, UPnP) holds one: with none left the game's own receive waits too */
  sock_cfg.bsd_service_type = BsdServiceType_User;
  Result sock_rc = socketInitialize(&sock_cfg);
  int sock_ok = R_SUCCEEDED(sock_rc);
#endif

  int w = SWITCH_W, h = SWITCH_H;
  const char *data = NULL, *save = NULL, *extra_nro = NULL;
  for (int i = 1; i < argc; ++i) {
    if (!argv[i] || !argv[i][0]) continue;
    if (!strcmp(argv[i], "--save") && i + 1 < argc) save = argv[++i];
    else if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &w, &h);
    else if (!strcmp(argv[i], "--hud") && i + 1 < argc) P.hud_touch = !strcmp(argv[++i], "touch");
    else if (ends_with_nro_ci(argv[i])) extra_nro = argv[i];
    else if (argv[i][0] != '-') data = argv[i];
  }
  if (data) {
    char probe[1100];
    join_path(probe, sizeof probe, data, "menu.bin");
    if (!file_exists(probe)) data = NULL;
  }

  static char resolved_data[1024], resolved_save[1024];
  char nro_dir[1024], nro_stem[256], cwd[1024];
  nro_dir[0] = '\0';
  nro_stem[0] = '\0';
  cwd[0] = '\0';
  if (argc > 0 && argv[0]) extract_nro_dir(argv[0], nro_dir, sizeof nro_dir, nro_stem, sizeof nro_stem);
  if (!nro_dir[0] && extra_nro) extract_nro_dir(extra_nro, nro_dir, sizeof nro_dir, nro_stem, sizeof nro_stem);
  if (!getcwd(cwd, sizeof cwd)) cwd[0] = '\0';

  /* Dynamic folder discovery (works from any SD folder name/path, hbmenu, Sphaira, forwarders, and Ryujinx):
   * 1. Directory containing the .nro itself (argv[0] -> <nro_dir>/data)
   * 2. Flat hbmenu layout (<nro_dir>/<nro_stem>/data, e.g. sdmc:/switch/Fura3DXPlus.nro + sdmc:/switch/Fura3DXPlus/data)
   * 3. Non-root current working directory (<cwd>/data)
   * 4. Known defaults (Fura3DXPlus, fura3dxplus) then dynamic scan of sdmc:/switch/<folder>/data (skipping super3dx*)
   * 5. Root cwd or relative data/menu.bin */
  if (!data) {
    char *save_dst = save ? NULL : resolved_save;
    size_t save_sz = save ? 0 : sizeof resolved_save;
    int found = 0;

    if (nro_dir[0] && try_base_dir(nro_dir, resolved_data, sizeof resolved_data, save_dst, save_sz)) {
      found = 1;
    }
    if (!found && nro_dir[0] && nro_stem[0]) {
      char sub[1024];
      join_path(sub, sizeof sub, nro_dir, nro_stem);
      if (try_base_dir(sub, resolved_data, sizeof resolved_data, save_dst, save_sz)) found = 1;
    }
    if (!found && !is_root_dir(cwd) && try_base_dir(cwd, resolved_data, sizeof resolved_data, save_dst, save_sz)) {
      found = 1;
    }
    if (!found && scan_switch_dir_for_data(resolved_data, sizeof resolved_data, save_dst, save_sz)) {
      found = 1;
    }
    if (!found && cwd[0] && try_base_dir(cwd, resolved_data, sizeof resolved_data, save_dst, save_sz)) {
      found = 1;
    }
    if (!found && file_exists("data/menu.bin")) {
      snprintf(resolved_data, sizeof resolved_data, "data");
      if (save_dst) snprintf(resolved_save, sizeof resolved_save, "save");
      found = 1;
    }
    if (!found) {
      /* Put fallback error log beside the .nro if its SD directory is known, else in default folder. */
#ifdef FURA_LITE
      const char *fallback_base = "sdmc:/switch/Fura3DXPlusLite";
#else
      const char *fallback_base = "sdmc:/switch/Fura3DXPlus";
#endif
      if (nro_dir[0] && (!strncmp(nro_dir, "sdmc:/", 6) || nro_dir[0] == '/')) fallback_base = nro_dir;
      join_path(resolved_data, sizeof resolved_data, fallback_base, "data");
      if (save_dst) join_path(resolved_save, sizeof resolved_save, fallback_base, "save");
    }
    data = resolved_data;
    if (!save) save = resolved_save;
  }
#ifndef FURA_LITE
  /* the test version (docs/dev/TEST_VERSION.md): build.py makes the 0 a 1 in its copy of the program (not known by its name: a launcher may give none).
   * It reads the installed game's data, never its save */
  static const volatile char test_mark[] = "fura-test-version:0";
  if (test_mark[sizeof test_mark - 2] == '1') {
    save = "sdmc:/switch/Fura3DXPlus-Test/save";
    setenv("MT3DX_TESTS", "1", 1);
  }
#endif

  snprintf(P.data_dir, sizeof P.data_dir, "%s", data);
  snprintf(P.save_dir, sizeof P.save_dir, "%s", save ? save : data);
  mkdir_p(P.save_dir);

  /* Redirect stderr to <save_dir>/log.txt on Switch with full 64 KB RAM buffering (_IOFBF)
   * so per-frame fprintf(stderr, ...) calls never stall on synchronous SD card writes. */
  {
    static char log_buf[65536];
    char lp[1200], pp[1200];
    snprintf(lp, sizeof lp, "%s/log.txt", P.save_dir);
    snprintf(pp, sizeof pp, "%s/log-prev.txt", P.save_dir);
    if (file_exists(lp)) {
      log_scrub_file(lp);
      if (file_exists(pp)) remove(pp);
      rename(lp, pp);
    }
    snprintf(P.log_file, sizeof P.log_file, "%s", lp);
    if (freopen(lp, "w", stderr)) {
      char sp[1200];
      snprintf(sp, sizeof sp, "%s/synclog.txt", P.save_dir); /* debugging a crash: an empty synclog.txt in the save folder writes every line at once (slow, keeps the last lines) */
      if (file_exists(sp)) setvbuf(stderr, NULL, _IOLBF, 0);
      else setvbuf(stderr, log_buf, _IOFBF, sizeof log_buf);
    }
  }

#ifdef FURA_LITE
  fprintf(stderr, "Fura3DXPlus Lite Nintendo Switch build starting\n");
#else
  fprintf(stderr, "Fura3DXPlus Nintendo Switch build starting\n");
#endif
  fprintf(stderr, "argv[0]:  %s\n", (argc > 0 && argv[0]) ? argv[0] : "(none)");
  fprintf(stderr, "cwd:      %s\n", cwd[0] ? cwd : "(none)");
  fprintf(stderr, "data_dir: %s\n", P.data_dir);
  fprintf(stderr, "save_dir: %s\n", P.save_dir);
  { /* tests: <save>/test.env, KEY=VALUE lines set as environment variables, as on Android (docs/TESTING.md) */
    char tp[1200], ln[200];
    snprintf(tp, sizeof tp, "%s/test.env", P.save_dir);
    FILE *f = fopen(tp, "r");
    while (f && fgets(ln, sizeof ln, f)) {
      char *e = strchr(ln, '=');
      ln[strcspn(ln, "\r\n")] = 0;
      if (e && ln[0] != '#') *e = 0, setenv(ln, e + 1, 1), fprintf(stderr, "test env %s=%s\n", ln, e + 1);
    }
    if (f) fclose(f);
  }
#ifdef __SWITCH__
  if (!nifm_ok) fprintf(stderr, "net: nifmInitialize failed (0x%08x), continuing\n", (unsigned)nifm_rc);
  if (!sock_ok) fprintf(stderr, "net: socketInitialize failed (0x%08x)\n", (unsigned)sock_rc);
  if (nifm_ok) {
    u32 nip = 0, nmask = 0, ngw = 0, ndns1 = 0, ndns2 = 0;
    NifmInternetConnectionType ctype = 0;
    u32 wifi_bars = 0;
    NifmInternetConnectionStatus cstatus = 0;
    Result ic_rc = nifmGetInternetConnectionStatus(&ctype, &wifi_bars, &cstatus);
    Result ip_rc = nifmGetCurrentIpConfigInfo(&nip, &nmask, &ngw, &ndns1, &ndns2);
    if (R_SUCCEEDED(ip_rc)) {
      const unsigned char *a = (const unsigned char *)&nip;
      const unsigned char *m = (const unsigned char *)&nmask;
      const unsigned char *g = (const unsigned char *)&ngw;
      fprintf(stderr, "net: Switch IP %u.%u.%u.%u mask %u.%u.%u.%u gw %u.%u.%u.%u (conn=%d type=%d bars=%u rc=0x%x)\n",
              a[0], a[1], a[2], a[3], m[0], m[1], m[2], m[3], g[0], g[1], g[2], g[3],
              (int)cstatus, (int)ctype, (unsigned)wifi_bars, (unsigned)ic_rc);
    } else {
      fprintf(stderr, "net: nifmGetCurrentIpConfigInfo rc=0x%08x (offline/airplane?)\n", (unsigned)ip_rc);
    }
  }
  {
    char zt_ip[16] = "";
    int zt_up = 0;
    if (ztnx_get_ipv4(NULL, zt_ip, &zt_up))
      fprintf(stderr, "net: zerotier-nx connected ipv4=%s direct_peers=%d\n", zt_ip, zt_up);
    else
      fprintf(stderr, "net: zerotier-nx not active\n");
  }
  fflush(stderr);
#endif
  recover_stranded_tmp_saves(P.save_dir);
#ifdef __SWITCH__
  nx_boost_clocks_init();
#endif

  {
    char probe[1100];
    snprintf(probe, sizeof probe, "%s/menu.bin", P.data_dir);
    if (!file_exists(probe)) {
      fprintf(stderr, "ERROR: Game data not found at %s\n"
                      "Place your converted data/ folder next to the .nro (or in sdmc:/switch/<any_folder>/data/).\n",
              probe);
#ifdef __SWITCH__
      nx_boost_clocks_restore();
      if (sock_ok) socketExit();
      if (nifm_ok) nifmExit();
#endif
      return 2;
    }
  }

  /* Keep physical Nintendo Switch button labels (A = East, B = South, X = North, Y = West)
   * and disable duplicate synthetic mouse events from touch input. */
  SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "1");
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");

#ifdef WMMT_DK
  if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
#else
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
#endif
    fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
#ifdef __SWITCH__
    nx_boost_clocks_restore();
    if (sock_ok) socketExit();
    if (nifm_ok) nifmExit();
#endif
    return 1;
  }
  SDL_InitSubSystem(SDL_INIT_HAPTIC);

  {
    static const wheel_sink sink = { wheel_axis_sink, wheel_button_sink };
    wheel_init(&sink);
    wheel_diag_dir(P.save_dir);
  }
  P.mx = SDL_CreateMutex();

  /* Open any controllers already attached at startup and initialize native Switch HD Rumble */
  for (int i = 0; i < SDL_NumJoysticks(); ++i) {
    pad_open(i);
  }
#ifdef __SWITCH__
  nx_rumble_init();
#ifdef WMMT_DK
  hidInitializeTouchScreen();
#endif
#endif

#ifdef WMMT_DK
  {
    int docked = appletGetOperationMode() == AppletOperationMode_Console;
    P.win_w = docked ? 1920 : 1280;
    P.win_h = docked ? 1080 : 720;
    if (dkgl_create(P.win_w, P.win_h) != 0) {
      fprintf(stderr, "dkgl_create failed\n");
      SDL_Quit();
      nx_boost_clocks_restore();
      if (sock_ok) socketExit();
      if (nifm_ok) nifmExit();
      return 1;
    }
    { /* A/B test (docs/dev/OPTIMIZATION.md R1, R2): lean_barriers.txt beside the .nro (or in the save folder) turns the
       * batched upload and narrow copy barriers on; delete it to go back */
      char lb[1200];
      snprintf(lb, sizeof lb, "%s/../lean_barriers.txt", P.save_dir);
      int on = file_exists(lb);
      if (!on) snprintf(lb, sizeof lb, "%s/lean_barriers.txt", P.save_dir), on = file_exists(lb);
      dkgl_set_lean_barriers(on);
      fprintf(stderr, "dkgl: lean barriers %s\n", on ? "ON (lean_barriers.txt)" : "off");
    }
  }
#else
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

#ifdef FURA_LITE
  P.win = SDL_CreateWindow("Fura3DXPlus Lite", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
#else
  P.win = SDL_CreateWindow("Fura3DXPlus", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
#endif
                           SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN);
  if (!P.win) {
    fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
    SDL_Quit();
#ifdef __SWITCH__
    nx_boost_clocks_restore();
    if (sock_ok) socketExit();
    if (nifm_ok) nifmExit();
#endif
    return 1;
  }

  static const int versions[2][2] = { { 3, 0 }, { 2, 0 } };
  for (int v = 0; v < 2 && !P.ctx; ++v) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, versions[v][0]);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, versions[v][1]);
    P.ctx = SDL_GL_CreateContext(P.win);
  }
  if (!P.ctx) {
    fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
    SDL_DestroyWindow(P.win);
    SDL_Quit();
#ifdef __SWITCH__
    nx_boost_clocks_restore();
    if (sock_ok) socketExit();
    if (nifm_ok) nifmExit();
#endif
    return 1;
  }

  SDL_GL_MakeCurrent(P.win, P.ctx);
  SDL_GL_SetSwapInterval(1);
  SDL_GetWindowSize(P.win, &P.win_w, &P.win_h);
  if (P.win_w <= 0 || P.win_h <= 0) {
    P.win_w = w;
    P.win_h = h;
  }
#endif
  fprintf(stderr, "GL %s | %s | window %dx%d\n", glGetString(GL_RENDERER), glGetString(GL_VERSION), P.win_w, P.win_h);
#ifdef FURA_SWITCH_DEBUG
  setvbuf(stderr, NULL, _IONBF, 0);
#endif

  bind_set_key_namer(key_name);
  app_save_dir(P.save_dir);

  /* Disable heavy desktop multisample/bloom, negative LOD mip bias, sharpen pass, and mid-frame
   * screen reflection copy on Switch. Also call app_init() BEFORE app_console() + app_resize() so
   * the stage draw distance stays at the authentic arcade range (5000/7000/10000) instead of
   * desktop's doubled range (9000/12000/18000), while keeping full-res textures and 16:9 widescreen! */
  int hq = getenv("MT3DX_HQ") ? atoi(getenv("MT3DX_HQ")) != 0 : 0;
  if (!hq) {
    setenv("WMMT_NO_HQ", "1", 0);
    setenv("WMMT_ANISO", "1", 0);
    setenv("WMMT_LODBIAS", "0", 0);
    setenv("WMMT_NO_OVERHEAD", "1", 0);
    setenv("WMMT_NO_SHARPEN", "1", 0);
  }

  int fb_w, fb_h;
  fit_window(P.win_w, P.win_h, &fb_w, &fb_h);
  hud_set_style(P.hud_touch ? HUD_STYLE_TOUCH : HUD_STYLE_ARCADE);
  app_busy_hook(busy_begin, busy_end);
  if (app_init(P.data_dir, LAYOUT_W, LAYOUT_H, LAYOUT_W, LAYOUT_H) != 0) {
    fprintf(stderr, "app_init failed: %s\n", app_error());
    P.fail = 1;
  } else {
    app_console();
    app_pad_only(1);
#ifdef __SWITCH__
    app_pad_pair_row(1);
    app_vs_kbd_row(1);
    app_text_hook(nx_ask_text);
    app_file_list(1);
#endif
    pad_publish_names();
    app_display_hz(60.0f);
    app_resize(fb_w, fb_h);
    bgm_init(P.data_dir);
    audio_open();
#ifdef FURA_SWITCH_DEBUG
    {
      char bp[1200];
      int auto_run = 0;
      float dur = 0.0f; /* (0: the benchmark's own length) */
      const char *found_bp = NULL;
      snprintf(bp, sizeof bp, "%s/../bench.txt", P.save_dir);
      if (file_exists(bp)) found_bp = bp;
      else {
        snprintf(bp, sizeof bp, "%s/bench.txt", P.save_dir);
        if (file_exists(bp)) found_bp = bp;
      }
      if (found_bp) {
        auto_run = 1;
        FILE *bf = fopen(found_bp, "r");
        if (bf) {
          float v = 0.0f;
          if (fscanf(bf, "%f", &v) == 1 && v >= 3.0f && v <= 300.0f) dur = v;
          fclose(bf);
        }
      }
#ifdef WMMT_DK
      app_bench_enable("deko3d", auto_run, dur);
#else
      app_bench_enable("mesa", auto_run, dur);
#endif
    }
#endif
  }

  double last = 0;
  int movie = -1;
  int left_down = 0;
  int finger_down = 0;
  unsigned pad_poll_tick = 0;

  while (!P.quit && !P.fail
#ifdef __SWITCH__
         && appletMainLoop()
#endif
  ) {
    poll_events(&left_down, &finger_down);
    pad_repeat();

    if (app_exit_requested()) {
      P.quit = 1;
      break;
    }

#ifdef WMMT_DK
    {
      int docked = appletGetOperationMode() == AppletOperationMode_Console;
      int nw = docked ? 1920 : 1280, nh = docked ? 1080 : 720;
      if (nw != P.win_w || nh != P.win_h) {
        P.win_w = nw; P.win_h = nh;
        dkgl_resize(P.win_w, P.win_h);
        fit_window(P.win_w, P.win_h, &fb_w, &fb_h);
        app_resize(fb_w, fb_h);
      }
    }
#endif
    if (P.resized) {
      P.resized = 0;
      fit_window(P.win_w, P.win_h, &fb_w, &fb_h);
      app_resize(fb_w, fb_h);
    }

    input_ev ev[EV_MAX];
    int n;
    SDL_LockMutex(P.mx);
    n = P.n_ev;
    memcpy(ev, P.ev, n * sizeof *ev);
    P.n_ev = 0;
    SDL_UnlockMutex(P.mx);

    for (int i = 0; i < n; ++i) {
      if (ev[i].kind == 1) app_press_start();
      else if (ev[i].kind == 3) app_axis_p(ev[i].player, ev[i].phase, ev[i].x);
      else if (ev[i].kind == 4) app_readout(-1);
      else if (ev[i].kind == 5) app_phys(-1);
      else if (ev[i].kind == 6) app_tune(-1);
      else if (ev[i].kind == 2) app_input_p(ev[i].player, ev[i].phase, ev[i].code, ev[i].flags & 1, ev[i].flags >> 1);
      else app_touch((void *)(intptr_t)(ev[i].code ? ev[i].code : 1), ev[i].phase, ev[i].x, ev[i].y);
    }

    /* Periodically refresh live Switch controller names (e.g. handheld <-> detached Joy-Con / Pro) */
    if ((++pad_poll_tick & 31u) == 0u) pad_publish_names();
    /* Flush buffered log.txt periodically while in menus (never during races) so HOME->Close never truncates menu/network logs */
    if ((pad_poll_tick & 127u) == 0u && !app_racing()) fflush(stderr);

    /* Native Switch Controller Pairing & Grip/Order Applet requested from Local Multi Setup or Options */
    {
      int pair_min = 1, pair_max = 4;
      if (app_pad_pair_req(&pair_min, &pair_max)) {
#ifdef __SWITCH__
#ifdef WMMT_DK
        dkgl_wait_idle();
#endif
        nx_show_controller_support(pair_min, pair_max);
        last = now_s();
#endif
      }
    }

    /* Native Switch Software Keyboard requested from ONLINE VERSUS address box */
    {
      char kbd_buf[64] = { 0 };
      if (app_vs_kbd_req(kbd_buf, sizeof kbd_buf)) {
#ifdef __SWITCH__
#ifdef WMMT_DK
        dkgl_wait_idle();
#endif
        nx_keyboard("Online Versus Address / Room Code", "Enter IPv4, host:port, or 15-digit room code", "e.g. 192.168.1.50 or vs.example.com:27015", kbd_buf, sizeof kbd_buf, (int)sizeof kbd_buf - 1);
        app_vs_set_addr(kbd_buf);
        last = now_s();
#endif
      }
#ifdef __SWITCH__
      if (nx_ask.most) {
#ifdef WMMT_DK
        dkgl_wait_idle();
#endif
        const int typed = nx_keyboard(nx_ask.title, NULL, NULL, nx_ask.text, sizeof nx_ask.text, nx_ask.most);
        nx_ask.most = 0;
        app_text_typed(typed ? nx_ask.text : NULL);
        last = now_s();
      }
#endif
    }

    double now = now_s();
    float dt = last > 0 ? (float)(now - last) : 1.0f / 60.0f;
    last = now;

    int level = app_black_level();
#ifndef WMMT_DK
    if (level > 0) lv_ensure(fb_w, fb_h);
    glBindFramebuffer(GL_FRAMEBUFFER, level > 0 ? LV.fbo : 0);
#else
    level = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
#endif

    app_frame(dt);

    pad_kind_now();
    pad_rumble_frame();
    wheel_frame();

    int want = app_movie();
    if (want != movie) {
      movie = want;
      movie_stop();
      if (want >= 0 && movie_start(P.data_dir, want) != 0) {
        app_movie_done();
        movie = -1;
      }
    }
    if (movie >= 0 && movie_finished()) {
      movie_stop();
      app_movie_done();
      movie = -1;
    }

    const char *track = app_bgm();
    if (track != P.bgm) {
      P.bgm = track;
      bgm_play(track);
    }
    bgm_next(app_bgm_next());
    bgm_level(app_bgm_level());

    if (movie_active()) movie_draw(level > 0 ? fb_w : P.win_w, level > 0 ? fb_h : P.win_h);
#ifndef WMMT_DK
    if (level > 0) lv_present(level, fb_w, fb_h, P.win_w, P.win_h);
#endif

    double p0 = now_s();
#ifdef WMMT_DK
    dkgl_present();
#else
    SDL_GL_SwapWindow(P.win);
#endif
    app_frame_done((now_s() - p0) * 1000.0);
  }

  app_bench_flush();
  app_vs_leave();
  wheel_quit();
  movie_stop();
#ifdef __SWITCH__
  nx_rumble_stop();
#endif
  if (P.audio) SDL_CloseAudioDevice(P.audio);
  for (int i = 0; i < 8; ++i) {
    if (PAD[i]) {
      SDL_GameControllerClose(PAD[i]);
      PAD[i] = NULL;
    }
  }
#ifdef WMMT_DK
  dkgl_destroy();
#else
  if (P.ctx) SDL_GL_DeleteContext(P.ctx);
  if (P.win) SDL_DestroyWindow(P.win);
#endif
  SDL_Quit();

  if (P.log_file[0]) {
    fflush(stderr);
    log_scrub_file(P.log_file);
  }
#ifdef __SWITCH__
  nx_boost_clocks_restore();
  if (sock_ok) socketExit();
  if (nifm_ok) nifmExit();
#endif
  return P.fail ? 1 : 0;
}
