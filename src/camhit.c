/* See camhit.h. A map is up to 2.7 million triangles in pieces of about 400 m (wpk_chunk): the few near the camera are kept, each with a grid over the ground. */
#ifndef FURA_LITE
#include "camhit.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "render.h"

#define PIECES 40
#define ROOM (3u << 20)        /* bytes kept at most, but for what is near now */
#define STEP_BYTES (96u << 10) /* read a frame */
#define CELL 100.0f
#define CELLS 64 /* a side at most: a larger piece has larger cells */
#define CARS 80
#define FENCE 0x80000000u
#define CORNER(t) ((t) & ~FENCE)

typedef struct {
  int chunk; /* + 1, 0 none */
  uint32_t nv, nt, next, bytes, seen; /* next: the batch to read (loading); seen: the frame it was last near */
  int ready;
  float *v;
  uint32_t *t; /* three corners each, the first with FENCE where a guard rail or a mesh is: nothing goes through it, but it is seen through */
  float x0, z0, cell;
  int gw, gh;
  uint32_t *first, *list; /* the grid: first[gw * gh + 1] into list, of triangles */
} piece;
typedef struct { float o[3], ax[3][3], h[3]; } box;

static struct {
  char path[1024];
  wpk_scene map;
  int open;
  piece p[PIECES];
  uint32_t frame;
  box car[CARS];
  int n_car;
  uint32_t *hit; /* gather's: piece << 26 | triangle */
  int n_hit, cap_hit;
} H;

static void piece_free(piece *p) { free(p->v), free(p->t), free(p->first), free(p->list), memset(p, 0, sizeof *p); }
void camhit_open(const char *path) {
  if (path ? H.open && !strcmp(path, H.path) : !H.open) return;
  for (int i = 0; i < PIECES; ++i) piece_free(&H.p[i]);
  if (H.open) wpk_free(&H.map);
  H.open = 0;
  if (path && wpk_open(&H.map, path) == 0) H.open = 1, snprintf(H.path, sizeof H.path, "%s", path);
}

static float at_least(float a, float b) { return a > b ? a : b; }
static float at_most(float a, float b) { return a < b ? a : b; }
static int cell_i(float v, float v0, float cell, int n) {
  const int i = (int)floorf((v - v0) / cell);
  return i < 0 ? 0 : i >= n ? n - 1 : i;
}
/* the grid over a piece whose faces are in: counted, then filled */
static int piece_grid(piece *p) {
  float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
  for (uint32_t i = 0; i < p->nv; ++i)
    for (int k = 0; k < 2; ++k) lo[k] = at_most(lo[k], p->v[3 * i + 2 * k]), hi[k] = at_least(hi[k], p->v[3 * i + 2 * k]);
  if (!p->nt) return p->ready = 1;
  p->x0 = lo[0], p->z0 = lo[1];
  p->cell = at_least(CELL, at_least(hi[0] - lo[0], hi[1] - lo[1]) / (CELLS - 1));
  p->gw = (int)((hi[0] - lo[0]) / p->cell) + 1, p->gh = (int)((hi[1] - lo[1]) / p->cell) + 1;
  const int n = p->gw * p->gh;
  p->first = calloc((size_t)n + 2, 4);
  if (!p->first) return 0;
  for (int fill = 0; fill < 2; ++fill) {
    for (uint32_t t = 0; t < p->nt; ++t) {
      const float *a = p->v + 3 * CORNER(p->t[3 * t]), *b = p->v + 3 * p->t[3 * t + 1], *c = p->v + 3 * p->t[3 * t + 2];
      const int x0 = cell_i(at_most(a[0], at_most(b[0], c[0])), p->x0, p->cell, p->gw), x1 = cell_i(at_least(a[0], at_least(b[0], c[0])), p->x0, p->cell, p->gw);
      const int z0 = cell_i(at_most(a[2], at_most(b[2], c[2])), p->z0, p->cell, p->gh), z1 = cell_i(at_least(a[2], at_least(b[2], c[2])), p->z0, p->cell, p->gh);
      for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
          uint32_t *f = &p->first[z * p->gw + x + 1]; /* (one on: filling moves each start to its end, the next one's start) */
          if (fill) p->list[(*f)++] = t;
          else f[1]++;
        }
    }
    if (fill) break;
    for (int i = 1; i <= n + 1; ++i) p->first[i] += p->first[i - 1];
    p->list = malloc((size_t)(p->first[n + 1] ? p->first[n + 1] : 1) * 4);
    if (!p->list) return 0;
    p->bytes += (uint32_t)n * 4 + p->first[n + 1] * 4;
  }
  return p->ready = 1;
}
/* a piece's faces, some of them; the bytes read (0: it is done) */
static uint32_t piece_read(piece *p) {
  const wpk_chunk *c = &H.map.chunks[p->chunk - 1];
  uint32_t nv, nt;
  int fence;
  if (!p->v) { /* its size first */
    uint32_t v = 0, t = 0;
    for (uint32_t b = c->first; b < c->first + c->n; ++b)
      if (wpk_solid(&H.map, b, &nv, &nt, NULL, NULL, &fence) > 0) v += nv, t += nt;
    p->v = malloc((size_t)v * 12 + 12), p->t = malloc((size_t)t * 12 + 12), p->bytes = (v + t) * 12;
  }
  for (; p->v && p->t && p->next < c->n;) {
    const uint32_t b = c->first + p->next++;
    if (wpk_solid(&H.map, b, &nv, &nt, NULL, NULL, &fence) <= 0) continue;
    const int got = wpk_solid(&H.map, b, &nv, &nt, p->v + 3 * p->nv, p->t + 3 * p->nt, &fence);
    if (got <= 0) continue; /* (a face that names a corner it has not: the whole batch is left out) */
    for (uint32_t i = 0; i < 3 * nt; ++i) p->t[3 * p->nt + i] += p->nv;
    for (uint32_t i = 0; fence && i < nt; ++i) p->t[3 * (p->nt + i)] |= FENCE;
    p->nv += nv, p->nt += nt;
    return (uint32_t)got;
  }
  if (!p->v || !p->t || !piece_grid(p)) p->nt = 0, p->ready = 1; /* (no memory: as if it were empty) */
  return 0;
}

static int near_box(const float *lo, const float *hi, const float *q, float r) {
  for (int k = 0; k < 3; ++k)
    if (q[k] < lo[k] - r || q[k] > hi[k] + r) return 0;
  return 1;
}
static piece *piece_of(uint32_t chunk) {
  for (int i = 0; i < PIECES; ++i)
    if (H.p[i].chunk == (int)chunk + 1) return &H.p[i];
  return NULL;
}
void camhit_near(const float *points, int n, float r) {
  if (!H.open) return;
  H.frame++;
  uint32_t used = 0;
  for (int i = 0; i < PIECES; ++i) used += H.p[i].bytes;
  for (int q = 0; q < n; ++q) /* (the first point's come first) */
    for (uint32_t c = 0; c < H.map.n_chunk; ++c) {
      if (!near_box(H.map.chunks[c].lo, H.map.chunks[c].hi, points + 3 * q, r)) continue;
      piece *p = piece_of(c);
      if (!p) { /* a free place, or the one longest unseen */
        piece *old = &H.p[0];
        for (int i = 1; i < PIECES; ++i)
          if (!H.p[i].chunk || (old->chunk && H.p[i].seen < old->seen)) old = &H.p[i];
        if (old->chunk && old->seen == H.frame) return; /* (all near) */
        used -= old->bytes, piece_free(old), p = old, p->chunk = (int)c + 1;
      }
      p->seen = H.frame;
    }
  for (int i = 0; i < PIECES && used > ROOM; ++i)
    if (H.p[i].chunk && H.p[i].seen != H.frame) used -= H.p[i].bytes, piece_free(&H.p[i]);
  uint32_t got = 0;
  for (int q = 0; q < n; ++q)
    for (int i = 0; i < PIECES; ++i) {
      piece *p = &H.p[i];
      if (!p->chunk || p->ready || !near_box(H.map.chunks[p->chunk - 1].lo, H.map.chunks[p->chunk - 1].hi, points + 3 * q, r)) continue;
      while (!p->ready && got < STEP_BYTES) got += piece_read(p);
      if (got >= STEP_BYTES || p->ready) return; /* (one grid a frame at most) */
    }
}
int camhit_ready(const float p[3], float r) {
  if (!H.open) return 0;
  for (uint32_t c = 0; c < H.map.n_chunk; ++c) {
    if (!near_box(H.map.chunks[c].lo, H.map.chunks[c].hi, p, r)) continue;
    const piece *q = piece_of(c);
    if (!q || !q->ready) return 0;
  }
  return 1;
}

void camhit_cars_begin(void) { H.n_car = 0; }
void camhit_car(const float *m, float half_w, float height, float half_len) {
  if (H.n_car == CARS) return;
  box *b = &H.car[H.n_car++];
  b->h[0] = half_w, b->h[1] = 0.5f * height, b->h[2] = half_len;
  for (int k = 0; k < 3; ++k) {
    const float *a = m + 4 * k, l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), s = l > 1e-6f ? 1.0f / l : 0.0f;
    for (int i = 0; i < 3; ++i) b->ax[k][i] = a[i] * s;
  }
  for (int i = 0; i < 3; ++i) b->o[i] = m[12 + i] + b->ax[1][i] * b->h[1];
}

/* ---- triangles ---- */
static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void sub(const float *a, const float *b, float *o) { o[0] = a[0] - b[0], o[1] = a[1] - b[1], o[2] = a[2] - b[2]; }
static void closest(const float *p, const float *a, const float *b, const float *c, float *o) { /* the triangle's point nearest to p (Ericson) */
  float ab[3], ac[3], ap[3], bp[3], cp[3];
  sub(b, a, ab), sub(c, a, ac), sub(p, a, ap);
  const float d1 = dot(ab, ap), d2 = dot(ac, ap);
  float v = 0.0f, w = 0.0f;
  if (d1 <= 0.0f && d2 <= 0.0f) goto done;
  sub(p, b, bp);
  const float d3 = dot(ab, bp), d4 = dot(ac, bp);
  if (d3 >= 0.0f && d4 <= d3) { v = 1.0f; goto done; }
  const float vc = d1 * d4 - d3 * d2;
  if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) { v = d1 - d3 > 0.0f ? d1 / (d1 - d3) : 0.0f; goto done; }
  sub(p, c, cp);
  const float d5 = dot(ab, cp), d6 = dot(ac, cp);
  if (d6 >= 0.0f && d5 <= d6) { w = 1.0f; goto done; }
  const float vb = d5 * d2 - d1 * d6;
  if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) { w = d2 - d6 > 0.0f ? d2 / (d2 - d6) : 0.0f; goto done; }
  const float va = d3 * d6 - d5 * d4;
  if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f) { w = (d4 - d3) + (d5 - d6) > 0.0f ? (d4 - d3) / ((d4 - d3) + (d5 - d6)) : 0.0f, v = 1.0f - w; goto done; }
  if (va + vb + vc > 0.0f) v = vb / (va + vb + vc), w = vc / (va + vb + vc);
done:
  for (int k = 0; k < 3; ++k) o[k] = a[k] + ab[k] * v + ac[k] * w;
}
/* the triangles that reach into a box, into H.hit */
static void gather(const float *lo, const float *hi) {
  H.n_hit = 0;
  for (int i = 0; i < PIECES; ++i) {
    const piece *p = &H.p[i];
    if (!p->ready || !p->nt || hi[0] < p->x0 || hi[2] < p->z0 || lo[0] > p->x0 + p->cell * (float)p->gw || lo[2] > p->z0 + p->cell * (float)p->gh) continue;
    const int x0 = cell_i(lo[0], p->x0, p->cell, p->gw), x1 = cell_i(hi[0], p->x0, p->cell, p->gw), z0 = cell_i(lo[2], p->z0, p->cell, p->gh), z1 = cell_i(hi[2], p->z0, p->cell, p->gh);
    for (int z = z0; z <= z1; ++z)
      for (int x = x0; x <= x1; ++x)
        for (uint32_t j = p->first[z * p->gw + x], e = p->first[z * p->gw + x + 1]; j < e; ++j) {
          const uint32_t t = p->list[j];
          const float *a = p->v + 3 * CORNER(p->t[3 * t]), *b = p->v + 3 * p->t[3 * t + 1], *c = p->v + 3 * p->t[3 * t + 2];
          int in = 1;
          for (int k = 0; k < 3 && in; ++k) in = at_most(a[k], at_most(b[k], c[k])) <= hi[k] && at_least(a[k], at_least(b[k], c[k])) >= lo[k];
          if (!in) continue;
          if (H.n_hit == H.cap_hit) {
            uint32_t *more = realloc(H.hit, (size_t)(H.cap_hit ? H.cap_hit * 2 : 512) * 4);
            if (!more) return;
            H.hit = more, H.cap_hit = H.cap_hit ? H.cap_hit * 2 : 512;
          }
          H.hit[H.n_hit++] = (uint32_t)i << 26 | t;
        }
  }
}
static void corners(uint32_t h, const float **a, const float **b, const float **c) {
  const piece *p = &H.p[h >> 26];
  const uint32_t *t = p->t + 3 * (h & 0x3ffffffu);
  *a = p->v + 3 * CORNER(t[0]), *b = p->v + 3 * t[1], *c = p->v + 3 * t[2];
}

/* p out of a car: 1 and the way out in n, how deep in *deep */
static int in_car(const box *b, const float *p, float r, float n[3], float *deep) {
  float d[3], l[3], o[3] = { 0 }, far2 = 0.0f;
  sub(p, b->o, d);
  for (int k = 0; k < 3; ++k) {
    l[k] = dot(d, b->ax[k]);
    o[k] = l[k] - at_most(b->h[k], at_least(-b->h[k], l[k]));
    far2 += o[k] * o[k];
  }
  if (far2 >= r * r) return 0;
  if (far2 > 1e-8f) {
    const float f = sqrtf(far2);
    *deep = r - f;
    for (int k = 0; k < 3; ++k) o[k] /= f;
  } else { /* (its middle is in the car: by the nearest side or the roof) */
    int m = 1;
    float least = b->h[1] - l[1];
    for (int k = 0; k < 3; k += 2)
      if (b->h[k] - fabsf(l[k]) < least) least = b->h[k] - fabsf(l[k]), m = k;
    o[0] = o[1] = o[2] = 0.0f, o[m] = m == 1 || l[m] > 0.0f ? 1.0f : -1.0f;
    *deep = least + r;
  }
  for (int i = 0; i < 3; ++i) n[i] = b->ax[0][i] * o[0] + b->ax[1][i] * o[1] + b->ax[2][i] * o[2];
  return 1;
}
static int push_out(float *p, float *vel, float r, int *touched) { /* 1: free */
  for (int turn = 0; turn < 5; ++turn) {
    int hit = 0;
    for (int i = 0; i < H.n_hit + H.n_car; ++i) {
      float n[3], deep;
      if (i < H.n_car) {
        if (!in_car(&H.car[i], p, r, n, &deep)) continue;
      } else {
        const float *a, *b, *c;
        float q[3];
        corners(H.hit[i - H.n_car], &a, &b, &c);
        closest(p, a, b, c, q), sub(p, q, n);
        const float d2 = dot(n, n);
        if (d2 >= r * r * 0.999f) continue;
        const float d = sqrtf(d2);
        if (d < 1e-3f) continue; /* (on it to the millimetre: the step before was at least half a radius off, so this is a shape without room) */
        for (int k = 0; k < 3; ++k) n[k] /= d;
        deep = r - d;
      }
      for (int k = 0; k < 3; ++k) p[k] += n[k] * deep;
      if (vel) {
        const float in = dot(vel, n);
        if (in < 0.0f) for (int k = 0; k < 3; ++k) vel[k] -= n[k] * in;
      }
      hit = *touched = 1;
    }
    if (!hit) return 1;
  }
  return 0;
}
int camhit_slide(float p[3], float *vel, const float d[3], float r) {
  const float way = sqrtf(dot(d, d));
  if (!isfinite(way) || !(isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]))) return 0;
  float lo[3], hi[3], back[3];
  for (int k = 0; k < 3; ++k) lo[k] = p[k] + at_most(d[k], 0.0f) - 3.0f * r, hi[k] = p[k] + at_least(d[k], 0.0f) + 3.0f * r;
  gather(lo, hi);
  const int n = 1 + (int)(way / (0.45f * r)); /* (steps under half a radius: no face is jumped over) */
  float left[3] = { d[0], d[1], d[2] };
  int touched = 0;
  for (int i = 0; i < n; ++i) {
    memcpy(back, p, sizeof back);
    for (int k = 0; k < 3; ++k) p[k] += left[k] / (float)n;
    if (!push_out(p, vel, r, &touched)) { /* (a corner with no way out: it stays where it was, if that was free) */
      memcpy(p, back, sizeof back);
      break;
    }
  }
  return touched;
}

static float ray_tri(const float *o, const float *d, const float *a, const float *b, const float *c) { /* both sides; > 1 no */
  float e1[3], e2[3], s[3];
  sub(b, a, e1), sub(c, a, e2);
  const float h[3] = { d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0] }, det = dot(e1, h);
  if (fabsf(det) < 1e-9f) return 2.0f;
  sub(o, a, s);
  const float u = dot(s, h) / det;
  if (u < 0.0f || u > 1.0f) return 2.0f;
  const float q[3] = { s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0] }, v = dot(d, q) / det;
  if (v < 0.0f || u + v > 1.0f) return 2.0f;
  const float t = dot(e2, q) / det;
  return t > 0.0f ? t : 2.0f;
}
static float ray(const float a[3], const float b[3], int fences) {
  float d[3], best = 1.0f;
  sub(b, a, d);
  if (!isfinite(dot(d, d)) || !isfinite(dot(a, a))) return 1.0f;
  for (int i = 0; i < PIECES; ++i) {
    const piece *p = &H.p[i];
    if (!p->ready || !p->nt) continue;
    /* the part of the way over the piece's grid, then from cell to cell along it */
    const float lo[2] = { p->x0, p->z0 }, hi[2] = { p->x0 + p->cell * (float)p->gw, p->z0 + p->cell * (float)p->gh }, o2[2] = { a[0], a[2] }, d2[2] = { d[0], d[2] };
    float t0 = 0.0f, t1 = best;
    for (int k = 0; k < 2; ++k) {
      if (fabsf(d2[k]) < 1e-6f) { if (o2[k] < lo[k] || o2[k] > hi[k]) t1 = -1.0f; continue; }
      const float u = (lo[k] - o2[k]) / d2[k], v = (hi[k] - o2[k]) / d2[k];
      t0 = at_least(t0, at_most(u, v)), t1 = at_most(t1, at_least(u, v));
    }
    if (t0 > t1) continue;
    int c[2] = { cell_i(o2[0] + d2[0] * t0, lo[0], p->cell, p->gw), cell_i(o2[1] + d2[1] * t0, lo[1], p->cell, p->gh) };
    for (int guard = 0; guard < 4 * CELLS; ++guard) {
      const int g = c[1] * p->gw + c[0];
      for (uint32_t j = p->first[g]; j < p->first[g + 1]; ++j) {
        const uint32_t *t = p->t + 3 * p->list[j];
        if (fences || !(t[0] & FENCE)) best = at_most(best, ray_tri(a, d, p->v + 3 * CORNER(t[0]), p->v + 3 * t[1], p->v + 3 * t[2]));
      }
      float out[2] = { 2.0f, 2.0f };
      for (int k = 0; k < 2; ++k)
        if (fabsf(d2[k]) >= 1e-6f) out[k] = (lo[k] + p->cell * (float)(c[k] + (d2[k] > 0.0f)) - o2[k]) / d2[k];
      const int k = out[1] < out[0];
      if (out[k] > at_most(t1, best)) break;
      c[k] += d2[k] > 0.0f ? 1 : -1;
      if (c[k] < 0 || c[k] >= (k ? p->gh : p->gw)) break;
    }
  }
  return best;
}
float camhit_ray(const float a[3], const float b[3]) { return ray(a, b, 0); }
static float way(const float a[3], const float b[3], float r, int fences) {
  float d[3];
  sub(b, a, d);
  const float l = sqrtf(dot(d, d));
  if (!(l > 1e-3f)) return 1.0f;
  const float h = sqrtf(d[0] * d[0] + d[2] * d[2]), s[3] = { h > 1e-3f ? d[2] / h : 1.0f, 0.0f, h > 1e-3f ? -d[0] / h : 0.0f };
  const float u[3] = { (d[1] * s[2] - d[2] * s[1]) / l, (d[2] * s[0] - d[0] * s[2]) / l, (d[0] * s[1] - d[1] * s[0]) / l };
  float t = ray(a, b, fences);
  for (int i = 0; i < 4; ++i) { /* (four more beside it, from the same start: a cone as wide as the ball at its end) */
    const float *o = i < 2 ? s : u, k = i & 1 ? r : -r;
    const float e[3] = { b[0] + o[0] * k, b[1] + o[1] * k, b[2] + o[2] * k };
    t = at_most(t, ray(a, e, fences));
  }
  return t >= 1.0f ? 1.0f : at_least(0.0f, t - r / l);
}
float camhit_way(const float a[3], const float b[3], float r) { return way(a, b, r, 0); }
float camhit_view(const float a[3], const float b[3], float r) { return way(a, b, r, 1); }
float camhit_way_cars(const float a[3], const float b[3], float r) {
  float d[3], best = 1.0f;
  sub(b, a, d);
  for (int i = 1; i < H.n_car; ++i) {
    const box *c = &H.car[i];
    float o[3], t0 = -1e9f, t1 = 1e9f;
    sub(a, c->o, o);
    for (int k = 0; k < 3; ++k) {
      const float p = dot(o, c->ax[k]), v = dot(d, c->ax[k]), h = c->h[k] + r;
      if (fabsf(v) < 1e-6f) { if (fabsf(p) > h) t1 = -1e9f; continue; }
      t0 = at_least(t0, at_most((-h - p) / v, (h - p) / v)), t1 = at_most(t1, at_least((-h - p) / v, (h - p) / v));
    }
    if (t0 < 1.0f && t1 > 1.0f && t0 > 0.0f) best = at_most(best, t0); /* (the end is in it) */
  }
  return best;
}
int camhit_ground(const float p[3], float down, float *y) {
  const float b[3] = { p[0], p[1] - down, p[2] }, t = camhit_ray(p, b);
  if (t >= 1.0f) return 0;
  *y = p[1] - down * t;
  return 1;
}
#endif
