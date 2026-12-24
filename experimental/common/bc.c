/* bc.c: DXT1 / DXT5 blocks from RGBA8, for consoledata.py (host only). End colours along the block's main axis, then one
 * least-squares pass. gcc -O3 -shared -fPIC */
#include <math.h>
#include <stdint.h>
#include <string.h>

static int q(float v, int m) { int i = (int)(v * (float)m / 255.0f + 0.5f); return i < 0 ? 0 : i > m ? m : i; }
static uint16_t pack(const float *c) { return (uint16_t)(q(c[0], 31) << 11 | q(c[1], 63) << 5 | q(c[2], 31)); }
static void unpack(uint16_t c, int *o) {
  int r = c >> 11, g = c >> 5 & 63, b = c & 31;
  o[0] = r << 3 | r >> 2, o[1] = g << 2 | g >> 4, o[2] = b << 3 | b >> 2;
}
/* the best index of each texel for c0, c1 (three = the mode with a clear colour); returns the error */
static int fit(uint8_t (*p)[4], uint16_t c0, uint16_t c1, int three, uint32_t *bits) {
  int c[4][3], err = 0;
  unpack(c0, c[0]), unpack(c1, c[1]);
  for (int k = 0; k < 3; ++k) {
    c[2][k] = three ? (c[0][k] + c[1][k]) / 2 : (2 * c[0][k] + c[1][k]) / 3;
    c[3][k] = three ? 0 : (c[0][k] + 2 * c[1][k]) / 3;
  }
  *bits = 0;
  for (int i = 0; i < 16; ++i) {
    if (three && p[i][3] < 128) { *bits |= 3u << 2 * i; continue; }
    int best = 1 << 30, at = 0;
    for (int j = 0; j < (three ? 3 : 4); ++j) {
      int d = 0;
      for (int k = 0; k < 3; ++k) { int e = p[i][k] - c[j][k]; d += e * e; }
      if (d < best) best = d, at = j;
    }
    err += best, *bits |= (uint32_t)at << 2 * i;
  }
  return err;
}
static void color(uint8_t (*p)[4], int alpha1, uint8_t *out) {
  float m[3] = { 0 }, v[6] = { 0 }, ax[3] = { 1, 1, 1 }, lo = 1e9f, hi = -1e9f, e[2][3];
  int n = 0, three = 0;
  for (int i = 0; i < 16; ++i) {
    if (alpha1 && p[i][3] < 128) { three = 1; continue; }
    for (int k = 0; k < 3; ++k) m[k] += p[i][k];
    ++n;
  }
  if (!n) { memset(out, 0, 4), memset(out + 4, 255, 4); return; }
  for (int k = 0; k < 3; ++k) m[k] /= (float)n;
#define USED(i) (!(three && p[i][3] < 128))
  for (int i = 0; i < 16; ++i) if (USED(i)) {
    float r = p[i][0] - m[0], g = p[i][1] - m[1], b = p[i][2] - m[2];
    v[0] += r * r, v[1] += r * g, v[2] += r * b, v[3] += g * g, v[4] += g * b, v[5] += b * b;
  }
  for (int t = 0; t < 6; ++t) {
    float x = v[0] * ax[0] + v[1] * ax[1] + v[2] * ax[2], y = v[1] * ax[0] + v[3] * ax[1] + v[4] * ax[2], z = v[2] * ax[0] + v[4] * ax[1] + v[5] * ax[2];
    float l = sqrtf(x * x + y * y + z * z);
    if (l < 1e-6f) break;
    ax[0] = x / l, ax[1] = y / l, ax[2] = z / l;
  }
  for (int i = 0; i < 16; ++i) if (USED(i)) {
    float d = (p[i][0] - m[0]) * ax[0] + (p[i][1] - m[1]) * ax[1] + (p[i][2] - m[2]) * ax[2];
    if (d < lo) lo = d;
    if (d > hi) hi = d;
  }
  uint16_t c0 = 0, c1 = 0;
  uint32_t bits = 0;
  int best = 1 << 30;
  for (int k = 0; k < 3; ++k) e[0][k] = m[k] + ax[k] * hi, e[1][k] = m[k] + ax[k] * lo;
  for (int t = 0; t < 3; ++t) {
    uint16_t a = pack(e[0]), b = pack(e[1]);
    if (three ? a > b : a < b) { uint16_t s = a; a = b, b = s; }
    uint32_t w;
    int err = fit(p, a, b, three || a == b, &w);
    if (a == b && !three) w = 0;
    if (err < best) best = err, c0 = a, c1 = b, bits = w;
    if (!err || t == 2) break;
    /* the end colours that suit these indices best */
    static const float W4[4] = { 1, 0, 2.0f / 3, 1.0f / 3 }, W3[4] = { 1, 0, 0.5f, 0 };
    float aa = 0, ab = 0, bb = 0, x[3] = { 0 }, y[3] = { 0 };
    for (int i = 0; i < 16; ++i) if (USED(i)) {
      float f = (three ? W3 : W4)[w >> 2 * i & 3], g = 1 - f;
      aa += f * f, ab += f * g, bb += g * g;
      for (int k = 0; k < 3; ++k) x[k] += f * p[i][k], y[k] += g * p[i][k];
    }
    float det = aa * bb - ab * ab;
    if (fabsf(det) < 1e-4f) break;
    for (int k = 0; k < 3; ++k) e[0][k] = (x[k] * bb - y[k] * ab) / det, e[1][k] = (y[k] * aa - x[k] * ab) / det;
  }
  out[0] = (uint8_t)c0, out[1] = (uint8_t)(c0 >> 8), out[2] = (uint8_t)c1, out[3] = (uint8_t)(c1 >> 8);
  for (int k = 0; k < 4; ++k) out[4 + k] = (uint8_t)(bits >> 8 * k);
}
static void alpha(uint8_t (*p)[4], uint8_t *out) {
  int lo = 255, hi = 0;
  for (int i = 0; i < 16; ++i) { if (p[i][3] < lo) lo = p[i][3]; if (p[i][3] > hi) hi = p[i][3]; }
  uint64_t bits = 0;
  if (hi > lo) for (int i = 0; i < 16; ++i) {
    int s = ((p[i][3] - lo) * 14 + (hi - lo)) / (2 * (hi - lo)); /* 0 lo .. 7 hi */
    bits |= (uint64_t)(s == 7 ? 0 : s == 0 ? 1 : 8 - s) << 3 * i;
  }
  out[0] = (uint8_t)hi, out[1] = (uint8_t)lo;
  for (int k = 0; k < 6; ++k) out[2 + k] = (uint8_t)(bits >> 8 * k);
}
/* kind 0 DXT1, 1 DXT1 with a clear colour, 2 DXT5 */
void bc_encode(const uint8_t *rgba, int w, int h, int kind, uint8_t *out) {
  for (int y = 0; y < h; y += 4) for (int x = 0; x < w; x += 4) {
    uint8_t p[16][4];
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i)
      memcpy(p[j * 4 + i], rgba + ((size_t)(y + j < h ? y + j : h - 1) * (size_t)w + (size_t)(x + i < w ? x + i : w - 1)) * 4, 4);
    if (kind == 2) alpha(p, out), out += 8;
    color(p, kind == 1, out), out += 8;
  }
}
/* the picture back, for the check */
void bc_decode(const uint8_t *in, int w, int h, int kind, uint8_t *rgba) {
  for (int y = 0; y < h; y += 4) for (int x = 0; x < w; x += 4) {
    int a[8] = { 255 }, c[4][3];
    uint64_t ab = 0;
    if (kind == 2) {
      a[0] = in[0], a[1] = in[1];
      for (int i = 2; i < 8; ++i) a[i] = a[0] > a[1] ? ((8 - i) * a[0] + (i - 1) * a[1]) / 7 : i > 5 ? (i - 6) * 255 : ((6 - i) * a[0] + (i - 1) * a[1]) / 5;
      for (int k = 0; k < 6; ++k) ab |= (uint64_t)in[2 + k] << 8 * k;
      in += 8;
    }
    uint16_t c0 = (uint16_t)(in[0] | in[1] << 8), c1 = (uint16_t)(in[2] | in[3] << 8);
    int three = kind != 2 && c0 <= c1;
    uint32_t b = in[4] | in[5] << 8 | in[6] << 16 | (uint32_t)in[7] << 24;
    unpack(c0, c[0]), unpack(c1, c[1]);
    for (int k = 0; k < 3; ++k) c[2][k] = three ? (c[0][k] + c[1][k]) / 2 : (2 * c[0][k] + c[1][k]) / 3, c[3][k] = three ? 0 : (c[0][k] + 2 * c[1][k]) / 3;
    in += 8;
    for (int j = 0; j < 4 && y + j < h; ++j) for (int i = 0; i < 4 && x + i < w; ++i) {
      int s = b >> 2 * (j * 4 + i) & 3;
      uint8_t *o = rgba + ((size_t)(y + j) * (size_t)w + (size_t)(x + i)) * 4;
      for (int k = 0; k < 3; ++k) o[k] = (uint8_t)c[s][k];
      o[3] = (uint8_t)(kind == 2 ? a[ab >> 3 * (j * 4 + i) & 7] : three && s == 3 ? 0 : 255);
    }
  }
}
