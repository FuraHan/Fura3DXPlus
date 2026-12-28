/* What the cameras must not pass through (src/camhit.c): a ball against made-up walls, and with a map's file named, its reading and its speed. No graphics.
 *
 *   gcc -O2 -Wall -Isrc test/camhit_test.c -lm -o /tmp/camhit_test && /tmp/camhit_test [output/data/tokyo.wpk]
 */
#include <time.h>
#include "../src/camhit.c"

/* ---- a made-up map (path "room"), or a real one: what render.c gives ---- */
static float V[4096][3];
static uint32_t T[4096][3];
static uint32_t nv, nt;
static FILE *file;
typedef struct { uint16_t tex, flags; uint32_t vo, vc, io, ic; } rec;
static rec *recs;
static unsigned char *alpha;
static int fails, checks;
static void ok(int good, const char *what, double got, double want) {
  ++checks;
  if (!good) ++fails, printf("FAIL %s: %g, wanted %g\n", what, got, want);
}
static void quad(const float a[3], const float b[3], const float c[3], const float d[3], int cut) { /* cut x cut squares */
  for (int i = 0; i < cut; ++i)
    for (int j = 0; j < cut; ++j) {
      for (int k = 0; k < 4; ++k) {
        const float u = (float)(i + (k == 1 || k == 2)) / (float)cut, w = (float)(j + (k >= 2)) / (float)cut;
        for (int e = 0; e < 3; ++e) V[nv + (unsigned)k][e] = (a[e] * (1 - u) + b[e] * u) * (1 - w) + (d[e] * (1 - u) + c[e] * u) * w;
      }
      memcpy(T[nt++], (uint32_t[3]){ nv, nv + 1, nv + 2 }, 12), memcpy(T[nt++], (uint32_t[3]){ nv, nv + 2, nv + 3 }, 12);
      nv += 4;
    }
}
int wpk_open(wpk_scene *s, const char *path) {
  memset(s, 0, sizeof *s);
  if (!strcmp(path, "room")) {
    s->n_chunk = s->n_batch = 1, s->chunks = calloc(1, sizeof *s->chunks);
    s->chunks[0] = (wpk_chunk){ .lo = { -2000, -10, -2000 }, .hi = { 2000, 500, 2000 }, .n = 1 };
    return 0;
  }
  struct { char m[4]; uint32_t nt, nc, nb; float cs; uint32_t to, co, bo; } h;
  if (!(file = fopen(path, "rb")) || fread(&h, sizeof h, 1, file) != 1) return -1;
  s->n_chunk = h.nc, s->n_batch = h.nb, s->chunks = calloc(h.nc, sizeof *s->chunks), recs = calloc(h.nb, sizeof *recs), alpha = calloc(h.nt + 1, 1);
  fseek(file, h.co, SEEK_SET);
  for (uint32_t i = 0; i < h.nc; ++i)
    if (fread(&s->chunks[i], 36, 1, file) != 1) return -1;
  fseek(file, h.bo, SEEK_SET);
  if (fread(recs, sizeof *recs, h.nb, file) != h.nb) return -1;
  fseek(file, h.to, SEEK_SET);
  for (uint32_t i = 0; i < h.nt; ++i) {
    uint32_t t[16];
    if (fread(t, 64, 1, file) != 1) return -1;
    alpha[i] = t[13] != 0;
  }
  return 0;
}
void wpk_free(wpk_scene *s) { free(s->chunks), memset(s, 0, sizeof *s); }
int wpk_solid(wpk_scene *s, uint32_t b, uint32_t *n, uint32_t *t, float *xyz, uint32_t *tri, int *fence) {
  (void)s, *fence = 0;
  if (!file) {
    *n = nv, *t = nt;
    if (xyz) memcpy(xyz, V, nv * 12), memcpy(tri, T, nt * 12);
    return 1;
  }
  const rec *r = &recs[b];
  *fence = r->tex != 0xFFFF && alpha[r->tex];
  if ((r->flags & 3) || !r->vc || r->ic < 3) return 0;
  *n = r->vc, *t = r->ic / 3;
  if (!xyz) return 1;
  char *p = malloc(r->vc * 24);
  uint16_t *i16 = malloc(r->ic * 2);
  fseek(file, r->vo, SEEK_SET);
  if (fread(p, 24, r->vc, file) != r->vc) return -1;
  fseek(file, r->io, SEEK_SET);
  if (fread(i16, 2, r->ic, file) != r->ic) return -1;
  for (uint32_t i = 0; i < r->vc; ++i) memcpy(xyz + 3 * i, p + 24 * i, 12);
  for (uint32_t i = 0; i < 3 * *t; ++i) tri[i] = i16[i];
  free(p), free(i16);
  return (int)(r->vc * 24 + r->ic * 2);
}

static float rnd(void) { return (float)rand() / (float)RAND_MAX * 2.0f - 1.0f; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6; }

static void room(void) { /* a floor, a wall across at x = 100 (one face thick, z -300 .. 300), one along z = 200, a roof at 60 */
  quad((float[]){ -900, 0, -900 }, (float[]){ 900, 0, -900 }, (float[]){ 900, 0, 900 }, (float[]){ -900, 0, 900 }, 8);
  quad((float[]){ 100, 0, -300 }, (float[]){ 100, 0, 300 }, (float[]){ 100, 80, 300 }, (float[]){ 100, 80, -300 }, 6);
  quad((float[]){ -900, 0, 200 }, (float[]){ 100, 0, 200 }, (float[]){ 100, 80, 200 }, (float[]){ -900, 80, 200 }, 6);
  quad((float[]){ -900, 60, -300 }, (float[]){ 100, 60, -300 }, (float[]){ 100, 60, 200 }, (float[]){ -900, 60, 200 }, 4);
  camhit_open("room");
  for (int i = 0; i < 4; ++i) camhit_near((float[]){ 0, 10, 0 }, 1, 300);
  ok(camhit_ready((float[]){ 0, 10, 0 }, 100), "the room is read", 0, 1);
  /* wild flights inside it, at the FPV's top speed: never out through a wall, the floor or the roof */
  static const float HZ[3] = { 30, 60, 144 };
  for (int k = 0; k < 3; ++k) {
    srand(7);
    float p[3] = { 0, 20, 0 }, v[3] = { 0 };
    int out = 0, near = 0;
    for (int i = 0; i < 6000; ++i) {
      if (i % 40 == 0) for (int e = 0; e < 3; ++e) v[e] = rnd() * 1750.0f;
      if (p[0] < -600 || p[2] < -250) v[0] = 1200, v[2] = 900;
      const float d[3] = { v[0] / HZ[k], v[1] / HZ[k], v[2] / HZ[k] };
      camhit_slide(p, v, d, 4.0f);
      out += p[1] < 3.9f || p[0] > 96.1f || p[2] > 196.1f || p[1] > 56.1f;
      near += p[0] > 94 || p[2] > 194;
    }
    ok(!out, "never through a wall", out, 0), ok(near > 50, "it did meet them", near, 50);
  }
  /* along a wall: the way along it is kept, the way in is gone */
  float p[3] = { 90, 20, -200 }, v[3] = { 300, 0, 300 };
  for (int i = 0; i < 30; ++i) camhit_slide(p, v, (float[]){ v[0] / 60, 0, v[2] / 60 }, 4.0f);
  ok(fabsf(v[2] - 300) < 1 && fabsf(v[0]) < 1, "it slides on along the wall", v[2], 300), ok(fabsf(p[0] - 96) < 0.1f && fabsf(p[2] + 50) < 2, "off the wall by its size", p[0], 96);
  ok(fabsf(camhit_ray((float[]){ 0, 20, 0 }, (float[]){ 200, 20, 0 }) - 0.5f) < 1e-4f, "a ray's wall", camhit_ray((float[]){ 0, 20, 0 }, (float[]){ 200, 20, 0 }), 0.5);
  ok(fabsf(camhit_ray((float[]){ 200, 20, 0 }, (float[]){ 0, 20, 0 }) - 0.5f) < 1e-4f, "and from its other side", 0, 0.5);
  ok(camhit_ray((float[]){ 0, 20, 0 }, (float[]){ 90, 20, 90 }) >= 1, "a free ray", 0, 1);
  const float w = camhit_way((float[]){ 0, 20, 0 }, (float[]){ 200, 20, 0 }, 4);
  ok(w > 0.45f && w < 0.49f, "the way to a wall", w, 0.48);
  float y = -1;
  ok(camhit_ground((float[]){ 0, 30, 0 }, 100, &y) && fabsf(y) < 1e-3f, "the ground", y, 0);
  /* a car: the ball goes round it, is pushed by it, is not in it */
  float m[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
  camhit_cars_begin(), camhit_car(m, 9, 13, 22);
  float q[3] = { 2, 6, -80 }, u[3] = { 0, 0, 500 };
  int in = 0;
  for (int i = 0; i < 60; ++i) {
    camhit_slide(q, u, (float[]){ u[0] / 60, 0, 500.0f / 60 }, 4.0f);
    in += fabsf(q[0]) < 9 && q[1] < 13 && fabsf(q[2]) < 22;
  }
  ok(!in, "not into a car", in, 0);
  q[0] = 0, q[1] = 6, q[2] = 0;
  camhit_slide(q, NULL, (float[]){ 0, 0, 0 }, 4.0f);
  ok(fabsf(q[0]) >= 12.9f || q[1] >= 16.9f, "out of a car", q[0], 13);
  float m2[16];
  memcpy(m2, m, sizeof m2), m2[12] = 50;
  camhit_car(m2, 9, 13, 22);
  const float cw = camhit_way_cars((float[]){ 0, 6, 0 }, (float[]){ 50, 6, 0 }, 4);
  ok(fabsf(cw - 0.74f) < 0.02f, "the end not in another car", cw, 0.74), ok(camhit_way_cars((float[]){ 0, 6, 0 }, (float[]){ 90, 6, 0 }, 4) >= 1, "one between them is no matter", 0, 1);
  camhit_cars_begin();
  float bad[3] = { NAN, 0, 0 };
  camhit_slide(bad, NULL, (float[]){ 1, 0, 0 }, 4.0f), camhit_ray(bad, m), camhit_slide(p, NULL, (float[]){ INFINITY, 0, 0 }, 4.0f);
}

static void real(const char *path) {
  camhit_open(NULL);
  double t = now();
  camhit_open(path);
  printf("%s: opened in %.1f ms, %u pieces\n", path, now() - t, H.map.n_chunk);
  if (!H.open) { ok(0, "opens", 0, 1); return; }
  double most = 0, sum = 0, ray = 0, slide = 0;
  float free_way = 0;
  int frames = 0, n = 0;
  uint32_t mem = 0;
  srand(3);
  for (int k = 0; k < 120; ++k) {
    const wpk_chunk *c = &H.map.chunks[(unsigned)rand() % H.map.n_chunk];
    if (c->group) continue;
    float p[3] = { 0.5f * (c->lo[0] + c->hi[0]), c->lo[1] + 30, 0.5f * (c->lo[2] + c->hi[2]) };
    int f = 0;
    for (; f < 400 && !camhit_ready(p, 350); ++f) {
      t = now(), camhit_near(p, 1, 350), t = now() - t;
      most = t > most ? t : most, sum += t, ++frames;
    }
    ok(f < 400, "read in the end", f, 40);
    uint32_t used = 0;
    for (int i = 0; i < PIECES; ++i) used += H.p[i].bytes;
    mem = used > mem ? used : mem;
    t = now();
    for (int i = 0; i < 100; ++i) free_way += camhit_ray(p, (float[]){ p[0] + rnd() * 900, p[1] + rnd() * 100, p[2] + rnd() * 900 });
    ray += now() - t, t = now();
    for (int i = 0; i < 100; ++i) camhit_slide(p, NULL, (float[]){ rnd() * 29, rnd() * 9, rnd() * 29 }, 4.0f);
    slide += now() - t, n += 100;
  }
  printf("  reading: %.2f ms a frame, most %.1f; %.1f MB kept at most; a ray %.1f us, a slide of 30 units %.1f us (free: %.0f%%)\n", sum / frames, most, mem / 1048576.0, ray / n * 1e3, slide / n * 1e3, (double)free_way / n * 100);
}

int main(int argc, char **argv) {
  room();
  for (int i = 1; i < argc; ++i) real(argv[i]);
  camhit_open(NULL);
  printf("%d checks, %d failed\n", checks, fails);
  return fails != 0;
}
