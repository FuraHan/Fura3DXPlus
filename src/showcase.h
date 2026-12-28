/* SHOWCASE: the slow shots that show off the car, for the idle camera (src/car.c) and the Free Cam (src/freecam.c). Full edition only. docs/features/CAMERA_MODES.md §3
 * A shot is a place in the car's own frame (x to its left, y up, z forward; units of 0.1 m), so it goes with a moving car. All of it follows from the time alone: the same moment is
 * always the same picture. */
#ifndef SHOWCASE_H
#define SHOWCASE_H
#include <math.h>

enum { SC_WIDE, SC_GLIDE, SC_RISE, SC_PUSH, SC_WHEEL, SC_ROOF, SC_LONG, SC_TURN, SC_COUNT };
static const float SC_LEN[SC_COUNT] = { 9.0f, 8.0f, 8.0f, 8.0f, 7.0f, 8.0f, 9.0f, 10.0f }; /* s each */
#define SC_ROUND 67.0f  /* all of them */
#define SC_FADE 0.6f    /* s from the picture to black, and back */
#define SC_LEAD 0.6f    /* s: the race's own picture fades out before the first shot */
#define SC_BARS 0.085f  /* a black bar's height, of the picture's */
#define SC_NAME_S 6.0f

typedef struct { float w, zf, zr, top; } sc_car;               /* half the track, the axles, the roof's height */
typedef struct { float eye[3], at[3], wide, fov; } sc_shot;    /* wide: how many units the picture shows across at `at` (0: the lens is fov) */
typedef struct { float p[3], yaw, sx, sz; } sc_frame;           /* the car in the world: its place, where it points (0 along +z, toward +x), how the road rises to its left and ahead */
typedef struct { int k, shot, flip; float t, len; } sc_when;   /* k: the shot's number, t: its seconds so far; flip: on the car's other side */

static inline unsigned sc_hash(unsigned x) { x = (x ^ (x >> 15)) * 0x2C1B3C6Du, x = (x ^ (x >> 12)) * 0x297A2D39u; return x ^ (x >> 15); }
static inline void sc_order(int round, int *o) { /* each round all eight in another order, never one twice running, the wide one first of all */
  int last = -1;
  for (int r = round > 0 ? round - 1 : 0; r <= round; ++r) {
    for (int i = 0; i < SC_COUNT; ++i) o[i] = i;
    for (int i = SC_COUNT - 1; i > 0; --i) {
      const int j = (int)(sc_hash((unsigned)(r * SC_COUNT + i) * 2654435761u + 77u) % (unsigned)(i + 1)), s = o[i];
      o[i] = o[j], o[j] = s;
    }
    if (!r) for (int i = 1; i < SC_COUNT; ++i) if (o[i] == SC_WIDE) o[i] = o[0], o[0] = SC_WIDE;
    if (r == round && last == o[0]) o[0] = o[1], o[1] = last;
    last = o[SC_COUNT - 1];
  }
}
static inline sc_when sc_at_time(float t) {
  int o[SC_COUNT], i = 0;
  if (!(t > 0.0f)) t = 0.0f;
  const int round = (int)(t / SC_ROUND);
  t -= SC_ROUND * (float)round;
  sc_order(round, o);
  while (i < SC_COUNT - 1 && t >= SC_LEN[o[i]]) t -= SC_LEN[o[i++]];
  const int k = round * SC_COUNT + i;
  return (sc_when){ k, o[i], (int)(sc_hash((unsigned)k + 9001u) >> 7) & 1, t, SC_LEN[o[i]] };
}
static inline float sc_mix(float a, float b, float u) { return a + (b - a) * u; }
static inline float sc_smooth(float u) { u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u; return u * u * (3.0f - 2.0f * u); }
/* how black the picture is, 0 .. 1 (t < 0: the lead) */
static inline float sc_black(float t) {
  if (t < 0.0f) return sc_smooth(1.0f + t / SC_LEAD);
  const sc_when s = sc_at_time(t);
  return 1.0f - sc_smooth(fminf(s.t, s.len - s.t) / SC_FADE);
}
/* the car's name, 0 .. 1: in the first shot of each round */
static inline float sc_name(float t) {
  const float r = fmodf(t, SC_ROUND);
  return t < 0.0f ? 0.0f : sc_smooth((r - 1.0f) / 0.8f) * sc_smooth((SC_NAME_S + 1.0f - r) / 0.8f);
}

/* the shot at u (0 .. 1) of its way */
static inline void sc_place(int shot, int flip, float u, const sc_car *c, sc_shot *o) {
  const float s = flip ? -1.0f : 1.0f, tall = c->top > 13.0f ? c->top - 13.0f : 0.0f;
  float a, d;
  float *e = o->eye, *t = o->at;
  t[0] = t[2] = 0.0f, t[1] = 6.0f + 0.5f * tall, o->wide = 0.0f, o->fov = 1.0f;
  switch (shot) {
  case SC_WIDE: /* low and from far, coming a little closer; the car beside the middle */
    a = sc_mix(0.62f, 0.74f, u), d = sc_mix(175.0f, 150.0f, u);
    e[0] = s * sinf(a) * d, e[1] = sc_mix(7.0f, 8.5f, u), e[2] = cosf(a) * d;
    t[0] = s * -14.0f, t[2] = 10.0f, t[1] += 4.0f, o->wide = sc_mix(128.0f, 112.0f, u);
    break;
  case SC_GLIDE: /* along its side, from behind the rear wheel to before the front one */
    e[0] = s * (c->w + 34.0f), e[1] = 7.0f, e[2] = sc_mix(c->zr - 22.0f, c->zf + 22.0f, u);
    t[2] = sc_mix(c->zr + 2.0f, c->zf - 2.0f, u), t[1] -= 0.5f, o->wide = 46.0f;
    break;
  case SC_RISE: /* up from its front lights */
    a = sc_smooth(u);
    e[0] = s * sc_mix(13.0f, 22.0f, u), e[1] = sc_mix(4.0f, 27.0f + tall, a), e[2] = c->zf + sc_mix(27.0f, 44.0f, a);
    t[0] = s * sc_mix(4.5f, 0.0f, a), t[2] = sc_mix(c->zf + 6.0f, 0.0f, a), t[1] = sc_mix(5.5f, 6.0f, a), o->wide = sc_mix(26.0f, 62.0f, a);
    break;
  case SC_PUSH: /* slowly toward its rear */
    e[0] = s * sc_mix(24.0f, 15.0f, u), e[1] = sc_mix(6.0f, 9.0f, u), e[2] = c->zr - sc_mix(80.0f, 42.0f, u);
    t[2] = c->zr, t[1] += 1.0f, o->wide = sc_mix(58.0f, 40.0f, u);
    break;
  case SC_WHEEL: /* a front wheel */
    e[0] = s * (c->w + 20.0f), e[1] = sc_mix(4.0f, 5.5f, u), e[2] = c->zf + sc_mix(17.0f, 7.0f, u);
    t[0] = s * c->w, t[1] = 1.8f, t[2] = c->zf - sc_mix(3.0f, 1.0f, u), o->wide = sc_mix(14.0f, 12.0f, u);
    break;
  case SC_ROOF: /* over its roof to the road ahead */
    e[0] = s * sc_mix(9.0f, 0.0f, u), e[1] = c->top + sc_mix(16.0f, 7.0f, u), e[2] = sc_mix(-58.0f, -27.0f, u);
    t[2] = 150.0f, t[1] = c->top - 2.0f, o->fov = 0.95f;
    break;
  case SC_LONG: /* a long lens from far off, what is behind the car close behind it */
    e[0] = s * sc_mix(120.0f, 175.0f, u), e[1] = 13.0f, e[2] = 370.0f;
    t[0] = s * sc_mix(10.0f, -6.0f, u), t[1] += 2.5f, o->wide = 62.0f;
    break;
  default: /* SC_TURN: half way round it */
    a = 0.5f + 3.14159265f * u, d = 62.0f;
    e[0] = s * sinf(a) * d, e[1] = 12.0f + 4.0f * sinf(3.14159265f * u) + tall, e[2] = cosf(a) * d;
    o->wide = 70.0f;
    break;
  }
}
/* out of the car's frame */
static inline void sc_world(const sc_frame *f, const float *in, float *out) {
  const float sy = sinf(f->yaw), cy = cosf(f->yaw);
  out[0] = f->p[0] + cy * in[0] + sy * in[2], out[1] = f->p[1] + in[1] + f->sx * in[0] + f->sz * in[2], out[2] = f->p[2] - sy * in[0] + cy * in[2];
}
static inline float sc_lens(const sc_shot *o, const float *eye, const float *at) { /* the shot's field of view from where the camera is now */
  if (o->wide <= 0.0f) return o->fov;
  const float x = eye[0] - at[0], y = eye[1] - at[1], z = eye[2] - at[2];
  return 2.0f * atanf(0.5f * o->wide / fmaxf(sqrtf(x * x + y * y + z * z), 1.0f));
}
/* The shot in turn, or the next one with nothing between its whole way and the car. way: how far from a toward b is free (camhit_way), NULL: not known */
static inline void sc_pick(sc_when *s, const sc_frame *fr, const sc_car *c, float (*way)(const float a[3], const float b[3], float r)) {
  static const int NEXT[SC_COUNT] = { SC_TURN, SC_PUSH, SC_GLIDE, SC_RISE, SC_WHEEL, SC_ROOF, SC_WHEEL, SC_ROOF }; /* (then the ones that need little room) */
  const float ends[2][3] = { { 0.0f, 6.0f, c->zf + 4.0f }, { 0.0f, 6.0f, c->zr - 4.0f } }; /* (the whole body is to be seen, not its roof over a barrier) */
  float from[2][3];
  if (!way) return;
  sc_world(fr, ends[0], from[0]), sc_world(fr, ends[1], from[1]);
  for (int n = 0; n <= SC_COUNT; ++n) {
    const int shot = n ? NEXT[n - 1] : s->shot;
    for (int f = 0; f < 2; ++f) {
      int free = 1;
      for (int i = 0; free && i < 6; ++i) {
        sc_shot o;
        float e[3];
        sc_place(shot, s->flip ^ f, 0.5f * (float)(i / 2), c, &o), sc_world(fr, o.eye, e), free = way(from[i & 1], e, 3.0f) >= 1.0f;
      }
      if (free) { s->shot = shot, s->flip ^= f; return; }
    }
  }
}
#endif
