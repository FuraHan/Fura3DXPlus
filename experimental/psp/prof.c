/* prof.c: make C=psp PROF=1: milliseconds a frame spent in the parts below, every 5 s (prof_frame). A part inside another counts in both. */
#include "app.h"
#include "car.h"
#include "glcore.h"
#include "hud.h"
#include "render.h"
#include <pspkernel.h>
#include <pspthreadman.h>
#include <stdio.h>
#include <string.h>
enum { CAR, WPK, HUD, DRAW, MIX, BGM, SHADOW, PRESENT, PARTS };
static const char *NAME[PARTS] = { "car_update", "wpk_draw", "hud_draw", "be_draw", "snd_mix", "bgm_mix", "shadows", "present" };
static uint32_t us[PARTS], n[PARTS], frames;
static uint32_t now(void) { return sceKernelGetSystemTimeLow(); }
#define P(id, ret, name, args, call) ret __real_##name args; ret __wrap_##name args { uint32_t t = now(); __real_##name call; us[id] += now() - t, n[id]++; }
P(CAR, void, car_update, (car_state *c, const car_input *in), (c, in))
P(WPK, void, wpk_draw, (const wpk_scene *s, const mat4 *v, const mat4 *m, const float *e, int p, render_params *r), (s, v, m, e, p, r))
P(HUD, void, hud_draw, (const hud_state *h, const car_state *c, const car_input *i, float f), (h, c, i, f))
P(DRAW, void, be_draw, (GLenum m, int f, int c, const uint16_t *x, glc_buf *e, uint32_t o), (m, f, c, x, e, o))
P(MIX, void, snd_mix, (short *o, int f), (o, f))
P(BGM, void, bgm_mix, (short *o, int f), (o, f))
P(SHADOW, void, render_shadows, (const wpk_scene *const *s, const mat4 *m, int k, render_params *p), (s, m, k, p))
P(PRESENT, void, glc_present, (void), ())
void prof_doubles(uint32_t f);
void prof_frame(int last) {
  static uint32_t was[PARTS], long_us[PARTS], long_n[PARTS], n_was[PARTS], since, longest; /* the longest frame's parts: what a stop was */
  const uint32_t t = now(), took = since ? t - since : 0;
  if (took > longest) { longest = took; for (int i = 0; i < PARTS; ++i) long_us[i] = us[i] - was[i], long_n[i] = n[i] - n_was[i]; }
  memcpy(was, us, sizeof was), memcpy(n_was, n, sizeof n_was), since = t;
  ++frames;
  if (!last) return;
  fprintf(stderr, "longest %.1f ms:", longest / 1e3);
  for (int i = 0; i < PARTS; ++i) fprintf(stderr, "  %s %.1f (%u)", NAME[i], long_us[i] / 1e3, (unsigned)long_n[i]);
  fprintf(stderr, "\n"), longest = 0, memset(was, 0, sizeof was), memset(n_was, 0, sizeof n_was);
  fprintf(stderr, "prof (ms a frame, calls):");
  for (int i = 0; i < PARTS; ++i) fprintf(stderr, "  %s %.1f (%.1f)", NAME[i], us[i] / 1000.0 / frames, (double)n[i] / frames), us[i] = n[i] = 0;
#ifdef SAMPLE
  void sample_out(uint32_t);
  sample_out(frames);
#endif
  prof_doubles(frames);
  extern uint32_t gu_gathered;
  fprintf(stderr, "  gathered %.0f vertices\n", (double)gu_gathered / frames), frames = 0, gu_gathered = 0;
}


/* the maths of doubles, calls a frame and their time (libgcc's and libm's: the FPU has none) */
static uint32_t dn[32];
#define D1(i, f) double __real_##f(double); double __wrap_##f(double a) { ++dn[i]; return __real_##f(a); }
#define D2(i, f) double __real_##f(double, double); double __wrap_##f(double a, double b) { ++dn[i]; return __real_##f(a, b); }
D2(0, __muldf3) D2(1, __adddf3) D2(2, __subdf3) D2(3, __divdf3) D1(4, sin) D1(5, cos) D1(6, tan) D1(7, atan) D2(8, atan2) D2(9, pow) D1(10, sqrt) D1(11, exp) D1(12, log) D1(13, floor) D2(14, fmod) D1(15, acos) D1(16, asin)
double __real___extendsfdf2(float); double __wrap___extendsfdf2(float a) { ++dn[17]; return __real___extendsfdf2(a); }
float __real___truncdfsf2(double); float __wrap___truncdfsf2(double a) { ++dn[18]; return __real___truncdfsf2(a); }
void prof_doubles(uint32_t f) {
  static const char *const N[] = { "mul", "add", "sub", "div", "sin", "cos", "tan", "atan", "atan2", "pow", "sqrt", "exp", "log", "floor", "fmod", "acos", "asin", "extend", "trunc" };
  fprintf(stderr, "doubles a frame:");
  for (int i = 0; i < 19; ++i) fprintf(stderr, " %s %.1f", N[i], (double)dn[i] / f), dn[i] = 0;
  fprintf(stderr, "\n");
}
