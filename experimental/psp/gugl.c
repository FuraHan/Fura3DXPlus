/* gugl.c: glcore.h's backend on the PSP's GE, a fixed-function chip. A program becomes a recipe, read off
 * its uniforms' names: the world (texture x colour, fog, alpha test), the cars (the same, lit by the GE's own
 * three lights), the 2D sprites (moved by the CPU), or nothing (the screen effects, which read the frame back).
 * shortcut: the cars' reflections, the wet road and every render target are left out, see README.md */
#include "glcore.h"
#include <math.h>
#include <pspdisplay.h>
#include <pspdmac.h>
#include <pspge.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <psputils.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SW 480
#define SH 272
#define FB_BYTES (512 * SH * 4)
#define LIST_BYTES (1 << 19)
static uint8_t *SHOT; /* (from the start on, when there will be any: no such piece is left in a race; not to be freed) */
#define TEX_MAX 256 /* the most a side keeps: the GE's own limit is 512 */
static uint32_t *LIST; /* the frame's commands and the CPU's vertices; sent when full and at the frame's end */
static int DRAWN;      /* which of the three buffers is drawn into (the depth is behind them: 1.95 of the 2 MB) */

/* ---- programs ---- */
enum { SKIP, WORLD, LIT, SPRITE };
enum { U_MVP, U_EYE, U_FOG, U_FOGC, U_GRADE, U_OFF, U_REF, U_CUT, U_PROJ, U_VIEW, U_XF, U_MUL, U_ADD, U_L0, U_L1, U_L2, U_D0, U_D1, U_D2, U_AMB, U_SIDE, U_MV, U_POWER, U_LOOK, U_ENV, U_TEX, U_N };
static const char *const NAMES[U_N] = { "uMVP", "uEye", "uFog", "uFogColor", "uGrade", "uUVOff", "uAlphaRef", "uCut", "uProj", "uView", "uXf", "uMul", "uAdd", "uL0", "uL1", "uL2", "uD0", "uD1", "uD2", "uAmb", "uSide", "uMV", "uPower", "uLook", "uEnv", "uTex" };
typedef struct { int kind, cutout, fringe, flat, prog, menu; const float *u[U_N]; } prog;
extern const char *glc_src[2];
int be_program(glc_prog *p) {
  prog *b = calloc(1, sizeof *b);
  if (!b) return 0;
  int other = 0;
  for (int i = 0; i < p->n; ++i) {
    p->u[i].be_v = 0; /* (a change of it is told: be_draw) */
    for (int k = 0; k < U_N; ++k) if (!strcmp(p->u[i].name, NAMES[k])) b->u[k] = p->u[i].v;
    other |= !strcmp(p->u[i].name, "uTexel") || !strcmp(p->u[i].name, "uStep") || !strcmp(p->u[i].name, "uDy");
    other |= p->u[i].type == -1 && !b->u[U_MVP];
  }
  const char *fs = glc_src[1], *d = strstr(fs, "#define PROG ");
  b->prog = d ? atoi(d + 13) : 0, b->menu = strstr(fs, "#define MENU 1") != NULL;
  b->cutout = strstr(fs, "#define CUTOUT 1") || strstr(fs, "uAlphaRef") || b->u[U_CUT] || (!strstr(fs, "CUTOUT") && strstr(fs, "discard"));
  b->fringe = strstr(fs, "c.a >= uAlphaRef) discard") != NULL; /* (the soft part alone, its core is drawn: wpk_draw) */
  for (int i = 0; i < p->n; ++i) if (b->u[U_PROJ] && !strcmp(p->u[i].name, "uColor")) b->u[U_MUL] = p->u[i].v, b->flat = 1; /* (the HUD's plain areas and fades) */
  b->kind = b->u[U_MVP] ? (b->u[U_AMB] ? LIT : WORLD) : other || (!b->u[U_TEX] && !b->flat) ? SKIP : SPRITE;
  p->be = b;
  return 1;
}
void be_program_free(glc_prog *p) { free(p->be); }

/* ---- textures: in main memory, sides powers of two, each level's rows a multiple of 16 bytes ---- */
/* be.pitch: the levels left out at the top; be.aux: the format | the storage's sides as powers of two << 8, << 12 */
static int lg2(int n) { int k = 0; while (1 << k < n) ++k; return k; }
static int dxt(const glc_tex *t) { return !t->type; }
static int psm(const glc_tex *t) {
  if (dxt(t)) return t->fmt == GL_COMPRESSED_RGB_S3TC_DXT1_EXT ? GU_PSM_DXT1 : GU_PSM_DXT5;
  switch (t->type) {
  case GL_UNSIGNED_SHORT_5_6_5: return GU_PSM_5650;
  case GL_UNSIGNED_SHORT_4_4_4_4: return GU_PSM_4444;
  case GL_UNSIGNED_SHORT_5_5_5_1: return GU_PSM_5551;
  }
  return t->fmt == GL_LUMINANCE || t->fmt == GL_ALPHA ? GU_PSM_T8 : GU_PSM_8888;
}
static int bits(int m) { return m == GU_PSM_8888 ? 32 : m == GU_PSM_T8 || m == GU_PSM_DXT5 ? 8 : m == GU_PSM_DXT1 ? 4 : 16; }
/* a level's row in pixels and the level's bytes */
static int row(const glc_tex *t, int l) {
  int w = 1 << (t->be.aux >> 8 & 15) >> l, m = t->be.aux & 255, least = m >= GU_PSM_DXT1 ? 4 : 128 / bits(m);
  return w < least ? least : w;
}
static uint32_t level_bytes(const glc_tex *t, int l) {
  int h = 1 << (t->be.aux >> 12 & 15) >> l, m = t->be.aux & 255;
  if (h < 1) h = 1;
  if (m >= GU_PSM_DXT1) h = (h + 3) & ~3;
  return ((uint32_t)(row(t, l) * h) * (uint32_t)bits(m) / 8 + 15) & ~15u;
}
static uint32_t level_at(const glc_tex *t, int l) { uint32_t n = 0; for (int i = 0; i < l; ++i) n += level_bytes(t, i); return n; }
/* what the GE was last told, so a draw says only what is new (280 draws a frame, each told all of it: a third of the frame). -1: not known */
static struct {
  const glc_tex *t; /* &UNKNOWN: not known */
  uint32_t rev;
  int alpha, fog, lit, ortho, model, view, clip; /* model, view: 1: as recipe leaves them, 0: a packed batch's */
  float fogv[2], mvp[16], light[22];
} HAS;
static const glc_tex UNKNOWN;
static void forget(void) { HAS.t = &UNKNOWN, HAS.alpha = HAS.fog = HAS.lit = HAS.ortho = HAS.clip = -1, HAS.model = HAS.view = 0; }
static uint32_t NOTHING[4]; /* a texture of a drawn picture: none is made here, and what shows it is not drawn */
#define TOLD 192 /* behind a texture's pixels: what the GE is told of it, a list of its own (texture()) */
#define TOLD_OF(t) ((uint32_t *)((uint8_t *)(t)->be.mem + (t)->be.size))
uint32_t plat_mem_free(void);
extern int glc_spare; /* render.c */
void be_tex_alloc(glc_tex *t) {
  HAS.t = &UNKNOWN;
  if (t->rt || t->cube || (t->w == SW && t->h == SH)) { t->be.mem = NOTHING; return; }
  int drop = 0, pot = !(t->w & (t->w - 1)) && !(t->h & (t->h - 1));
  while ((t->w > t->h ? t->w : t->h) >> drop > TEX_MAX && (!dxt(t) || pot)) ++drop;
  if (glc_spare && pot && (t->w > t->h ? t->w : t->h) >> drop > 128 && plat_mem_free() < 10 << 20) ++drop; /* (a ghost battle: what comes last is taken at half size. 4 was too late on a real PSP Go, 5 MB less than PPSSPP has) */
  int lw = lg2((t->w + (1 << drop) - 1) >> drop), lh = lg2((t->h + (1 << drop) - 1) >> drop);
  t->be.pitch = (uint32_t)drop, t->be.aux = (uint32_t)(psm(t) | lw << 8 | lh << 12);
  uint32_t n = pot && t->min != GL_LINEAR && t->min != GL_NEAREST ? level_at(t, (lw > lh ? lw : lh) + 1) : level_bytes(t, 0);
  t->be.mem = memalign(16, n + TOLD), t->be.size = t->be.mem ? n : 0;
  if (t->be.mem) memset(t->be.mem, 0, n + TOLD);
}
/* A real GE draws while the CPU goes on (PPSSPP draws in step): what this frame has drawn is waited for before memory it may read is freed or written */
static int BUSY; /* something was drawn since the GE was last waited for */
static void start(void) { BUSY = 0, sceGuStart(GU_DIRECT, LIST); }
uint32_t gu_wait; /* us the CPU stood waiting for the GE (main.c stats): much of the frame, and the GE is what is too slow */
static void finish(void) {
  const uint32_t t = sceKernelGetSystemTimeLow();
  sceGuFinish(), sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
  gu_wait += sceKernelGetSystemTimeLow() - t;
}
static void kick(void) { finish(), start(); }
static void settle(void) { if (BUSY) kick(); }
void be_tex_free(glc_tex *t) { HAS.t = &UNKNOWN; if (t->be.mem && t->be.mem != NOTHING) settle(); if (t->be.mem != NOTHING) free(t->be.mem); t->be.mem = NULL; }

/* a pixel of GL's as the GE has it (red in the low bits) */
static uint32_t pixel(const uint8_t *s, int x, GLenum fmt, GLenum type) {
  if (type != GL_UNSIGNED_BYTE) {
    uint32_t v = ((const uint16_t *)s)[x];
    if (type == GL_UNSIGNED_SHORT_5_6_5) return v >> 11 | (v & 0x7e0) | (v & 31) << 11;
    if (type == GL_UNSIGNED_SHORT_4_4_4_4) return v >> 12 | (v >> 4 & 0xf0) | (v << 4 & 0xf00) | (v & 15) << 12;
    return v >> 11 | (v >> 1 & 0x3e0) | (v << 9 & 0x7c00) | (v & 1) << 15;
  }
  if (fmt == GL_LUMINANCE || fmt == GL_ALPHA) return s[x];
  if (fmt == GL_LUMINANCE_ALPHA) return s[x * 2] * 0x10101u | (uint32_t)s[x * 2 + 1] << 24;
  if (fmt == GL_RGB) return s[x * 3] | (uint32_t)s[x * 3 + 1] << 8 | (uint32_t)s[x * 3 + 2] << 16 | 0xff000000u;
  return ((const uint32_t *)s)[x];
}
/* the mean of four pixels in the texture's format */
static uint32_t mean(uint32_t a, uint32_t b, uint32_t c, uint32_t d, int m) {
  static const uint8_t W[4][4] = { { 5, 6, 5, 0 }, { 5, 5, 5, 1 }, { 4, 4, 4, 4 }, { 8, 8, 8, 8 } };
  uint32_t o = 0;
  if (m == GU_PSM_T8) return (a + b + c + d + 2) >> 2;
  for (int i = 0, s = 0; i < 4; s += W[m][i++]) {
    uint32_t k = (1u << W[m][i]) - 1;
    o |= (((a >> s & k) + (b >> s & k) + (c >> s & k) + (d >> s & k) + 2) >> 2) << s;
  }
  return o;
}
static int src_bytes(GLenum fmt, GLenum type) { return type != GL_UNSIGNED_BYTE ? 2 : fmt == GL_RGBA ? 4 : fmt == GL_RGB ? 3 : fmt == GL_LUMINANCE_ALPHA ? 2 : 1; }
/* w x h pixels, halved `drop` times, into level l at x, y */
static void put(glc_tex *t, int l, int drop, int x, int y, int w, int h, GLenum fmt, GLenum type, const uint8_t *px) {
  int m = t->be.aux & 255, r = row(t, l), al = GLC.unpack, b = src_bytes(fmt, type), sp = (w * b + al - 1) / al * al, s = 1 << drop;
  uint8_t *o = (uint8_t *)t->be.mem + level_at(t, l);
  int dw = (w + s - 1) >> drop, dh = (h + s - 1) >> drop;
  x >>= drop, y >>= drop;
  for (int j = 0; j < dh; ++j)
    for (int i = 0; i < dw; ++i) {
      uint32_t v;
      const uint8_t *q = px + (size_t)(j << drop) * (size_t)sp;
      if (!drop) v = pixel(q, i, fmt, type);
      else { /* (of the block's corners when it is more than 2 a side) */
        int x0 = i << drop, x1 = x0 + s / 2 < w ? x0 + s / 2 : w - 1;
        const uint8_t *q1 = (j << drop) + s / 2 < h ? q + (size_t)(s / 2) * (size_t)sp : q;
        v = mean(pixel(q, x0, fmt, type), pixel(q, x1, fmt, type), pixel(q1, x0, fmt, type), pixel(q1, x1, fmt, type), m);
      }
      int at = (y + j) * r + x + i;
      if (m == GU_PSM_8888) ((uint32_t *)o)[at] = v;
      else if (m == GU_PSM_T8) o[at] = (uint8_t)v;
      else ((uint16_t *)o)[at] = (uint16_t)v;
    }
}
void be_tex_level(glc_tex *t, int face, int level, int w, int h, GLenum fmt, GLenum type, const void *px, uint32_t bytes) {
  int drop = (int)t->be.pitch, l = level - drop;
  (void)face, HAS.t = &UNKNOWN;
  if (t->be.mem == NOTHING || (l > 0 && level_at(t, l) + level_bytes(t, l) > t->be.size)) return; /* (no room was made for its levels: be_tex_alloc) */
  settle(), TOLD_OF(t)[0] = 0;
  if (dxt(t)) { /* the blocks' halves the other way round */
    if (l < 0) return;
    uint32_t *o = (uint32_t *)((uint8_t *)t->be.mem + level_at(t, l));
    const uint32_t *s = px; /* (from malloc: aligned) */
    int m = t->be.aux & 255, bw = (w + 3) / 4, bh = (h + 3) / 4, n = m == GU_PSM_DXT1 ? 2 : 4, r = row(t, l) / 4;
    if ((uint32_t)(bw * bh * n * 4) > bytes) return;
    for (int j = 0; j < bh; ++j)
      for (int i = 0; i < bw; ++i, s += n) {
        uint32_t *d = o + (j * r + i) * n, v[4];
        memcpy(v, s, (size_t)n * 4);
        if (n == 2) d[0] = v[1], d[1] = v[0];
        else d[0] = v[3], d[1] = v[2], d[2] = v[0] >> 16 | v[1] << 16, d[3] = v[1] >> 16 | v[0] << 16;
      }
  } else if (l >= 0) put(t, l, 0, 0, 0, w, h, fmt, type, px);
  else if (!level) put(t, 0, drop, 0, 0, w, h, fmt, type, px); /* (the right level takes its place when it comes) */
  sceKernelDcacheWritebackRange(t->be.mem, t->be.size);
}
void be_tex_sub(glc_tex *t, int x, int y, int w, int h, GLenum fmt, GLenum type, const void *px) {
  if (dxt(t) || t->be.mem == NOTHING) return;
  HAS.t = &UNKNOWN;
  settle();
  put(t, 0, (int)t->be.pitch, x, y, w, h, fmt, type, px);
  sceKernelDcacheWritebackRange(t->be.mem, t->be.size);
}
void be_tex_copy(glc_tex *t, int dx, int dy, int x, int y, int w, int h) { (void)t, (void)dx, (void)dy, (void)x, (void)y, (void)w, (void)h; }
void be_depth_alloc(glc_tex *t) { (void)t; }

/* ---- buffers ---- */
void be_buf_alloc(glc_buf *b) { b->mem = memalign(16, b->size + 16), b->off = 0; }
void be_buf_free(glc_buf *b) { if (b->mem) settle(); free(b->mem); b->mem = NULL; }
void be_buf_write(glc_buf *b, uint32_t off, uint32_t n, const void *p) {
  settle();
  memcpy((uint8_t *)b->mem + off, p, n);
  sceKernelDcacheWritebackRange((uint8_t *)b->mem + off, n);
}
/* what the packed vertices of the next draw are of (render.c wpk_pack), or null */
const float *glc_pack;
int glc_soft;

/* ---- the command list ---- */
static void *room(uint32_t n) { /* memory in the list, for this draw */
  if ((uint32_t)sceGuCheckList() + n + 4096 > LIST_BYTES) {
    if (n + 8192 > LIST_BYTES) return NULL;
    kick();
  }
  return n ? sceGuGetMemory((int)n) : NULL; /* (it tells the GE with a system call) */
}

static int blend_f(GLenum f, uint32_t *fix) {
  switch (f) {
  case GL_ONE: *fix = 0xffffff; return GU_FIX;
  case GL_ZERO: *fix = 0; return GU_FIX;
  case GL_SRC_COLOR: case GL_DST_COLOR: return GU_SRC_COLOR; /* (the other operand's colour: 0 in either place) */
  case GL_ONE_MINUS_SRC_COLOR: case GL_ONE_MINUS_DST_COLOR: return GU_ONE_MINUS_SRC_COLOR;
  case GL_SRC_ALPHA: return GU_SRC_ALPHA;
  case GL_ONE_MINUS_SRC_ALPHA: return GU_ONE_MINUS_SRC_ALPHA;
  case GL_DST_ALPHA: return GU_DST_ALPHA;
  case GL_ONE_MINUS_DST_ALPHA: return GU_ONE_MINUS_DST_ALPHA;
  }
  *fix = 0xffffff;
  return GU_FIX;
}
static int cmp(GLenum f) { static const uint8_t T[8] = { GU_NEVER, GU_LESS, GU_EQUAL, GU_LEQUAL, GU_GREATER, GU_NOTEQUAL, GU_GEQUAL, GU_ALWAYS }; return T[f & 7]; }
static int op(GLenum f) { return f == GL_KEEP ? GU_KEEP : f == GL_ZERO ? GU_ZERO : f == GL_REPLACE ? GU_REPLACE : f == GL_INVERT ? GU_INVERT : f == GL_INCR || f == GL_INCR_WRAP ? GU_INCR : GU_DECR; }
static void onoff(int s, int on) { if (on) sceGuEnable(s); else sceGuDisable(s); }
static uint32_t rgb(const float *c, float k) {
  uint32_t o = 0;
  for (int i = 0; i < 3; ++i) { float v = c ? c[i] * k : k; o |= (uint32_t)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5f) << (8 * i); }
  return o;
}

static void flush_state(void) {
  uint32_t d = GLC.dirty;
  if (d & D_VIEW) sceGuOffset((unsigned)(2048 - (GLC.view[0] + GLC.view[2] / 2)), (unsigned)(2048 - (SH - GLC.view[1] - GLC.view[3] / 2))), sceGuViewport(2048, 2048, GLC.view[2], GLC.view[3]);
  if (d & D_SCISSOR) {
    if (GLC.scissor) sceGuScissor(GLC.scis[0], SH - GLC.scis[1] - GLC.scis[3], GLC.scis[2], GLC.scis[3]);
    else sceGuScissor(0, 0, SW, SH);
  }
  if (d & D_BLEND) {
    uint32_t a = 0, b = 0;
    int s = blend_f(GLC.bsrc, &a), t = blend_f(GLC.bdst, &b);
    onoff(GU_BLEND, GLC.blend), sceGuBlendFunc(GLC.beq == GL_FUNC_REVERSE_SUBTRACT ? GU_REVERSE_SUBTRACT : GLC.beq == GL_FUNC_SUBTRACT ? GU_SUBTRACT : GU_ADD, s, t, a, b);
  }
  if (d & D_DEPTH) onoff(GU_DEPTH_TEST, GLC.depth), sceGuDepthFunc(cmp(GLC.zfunc)), sceGuDepthMask(GLC.depth && GLC.zmask ? GU_FALSE : GU_TRUE);
  if (d & D_CULL) onoff(GU_CULL_FACE, GLC.cull), sceGuFrontFace((GLC.front == GL_CCW) == (GLC.cface == GL_BACK) ? GU_CCW : GU_CW);
  if (d & D_STENCIL) {
    onoff(GU_STENCIL_TEST, GLC.stencil);
    sceGuStencilFunc(cmp(GLC.sfunc), GLC.sref & 255, (int)(GLC.sfmask & 255)), sceGuStencilOp(op(GLC.sfail), op(GLC.szfail), op(GLC.szpass));
  }
  if (d & (D_MASK | D_STENCIL)) sceGuPixelMask((GLC.cmask[0] ? 0 : 0xff) | (GLC.cmask[1] ? 0 : 0xff00) | (GLC.cmask[2] ? 0 : 0xff0000) | (GLC.stencil ? (~GLC.swmask & 255) << 24 : 0xff000000u));
  GLC.dirty = d & (D_PROG | D_TEX | D_ATTR);
}

static void texture(const glc_tex *t, float *su, float *sv) {
  *su = *sv = 1;
  if (!t || !t->be.mem) { sceGuDisable(GU_TEXTURE_2D); return; }
  *su = (float)t->w / (float)(1 << ((t->be.aux >> 8 & 15) + t->be.pitch)), *sv = (float)t->h / (float)(1 << ((t->be.aux >> 12 & 15) + t->be.pitch));
  sceGuEnable(GU_TEXTURE_2D);
  uint32_t *told = TOLD_OF(t);
  if (told[0] == t->rev + 1) { sceGuCallList(told + 1); return; }
  const int from = sceGuCheckList();
  static uint32_t clut[2][256] __attribute__((aligned(16)));
  if (!clut[0][255]) { for (uint32_t i = 0; i < 256; ++i) clut[0][i] = 0xff000000u | i * 0x10101u, clut[1][i] = 0xffffffu | i << 24; sceKernelDcacheWritebackRange(clut, sizeof clut); }
  int m = t->be.aux & 255, lw = t->be.aux >> 8 & 15, lh = t->be.aux >> 12 & 15, drop = (int)t->be.pitch, have = t->levels - 1 - drop, mips = have > 0 && t->min != GL_LINEAR && t->min != GL_NEAREST ? have > 7 ? 7 : have : 0;
  if (m == GU_PSM_T8) sceGuClutMode(GU_PSM_8888, 0, 255, 0), sceGuClutLoad(32, clut[t->fmt == GL_ALPHA]);
  if (t->be.size == level_bytes(t, 0)) mips = 0;
  while (mips && (1 << lw >> mips < 1 || 1 << lh >> mips < 1)) --mips;
  sceGuTexMode(m, mips, 0, GU_FALSE);
  for (int l = 0; l <= mips; ++l) sceGuTexImage(l, 1 << lw >> l, 1 << lh >> l, row(t, l), (uint8_t *)t->be.mem + level_at(t, l));
  sceGuTexFilter(mips ? GU_LINEAR_MIPMAP_NEAREST : t->min == GL_NEAREST ? GU_NEAREST : GU_LINEAR, t->mag == GL_NEAREST ? GU_NEAREST : GU_LINEAR);
  sceGuTexWrap(t->ws == GL_REPEAT ? GU_REPEAT : GU_CLAMP, t->wt == GL_REPEAT ? GU_REPEAT : GU_CLAMP);
  const int n = (sceGuCheckList() - from) / 4;
  if (n <= 0 || n > TOLD / 4 - 2) return;
  memcpy(told + 1, (const uint32_t *)((uintptr_t)LIST | 0x40000000) + from / 4, (size_t)n * 4);
  told[n + 1] = 0x0b000000, told[0] = t->rev + 1; /* (its end: back to the frame's list) */
  sceKernelDcacheWritebackRange(told, TOLD);
}

/* the one matrix GL has, as the GE's view (axes as the eye has them: its fog wants the depth) and projection.
 * The GE keeps 16 bits of a number: a place on the map, some 100000 from its middle, came out up to 1 (10 cm) off, every batch by another
 * amount and again with every step of the camera. So the places are summed here (from) and the GE gets only what is left: a few metres */
static ScePspFMatrix4 VIEW;
static void from(const float *o) { /* the places drawn next are o further on */
  ScePspFMatrix4 v = VIEW;
  const float *V = (const float *)&VIEW;
  for (int i = 0; i < 3; ++i) ((float *)&v)[12 + i] = V[i] * o[0] + V[4 + i] * o[1] + V[8 + i] * o[2] + V[12 + i];
  sceGuSetMatrix(GU_VIEW, &v);
}
static const float O[3];
static void matrices(const float *m) {
  ScePspFMatrix4 p;
  float w2 = m[3] * m[3] + m[7] * m[7] + m[11] * m[11];
  memset(&p, 0, sizeof p), memset(&VIEW, 0, sizeof VIEW);
  float *V = (float *)&VIEW, *P = (float *)&p;
  V[15] = 1;
  if (w2 < 1e-12f) V[0] = V[5] = V[10] = 1, memcpy(P, m, 64);
  else {
    for (int c = 0; c < 4; ++c) V[4 * c] = m[4 * c], V[4 * c + 1] = m[4 * c + 1], V[4 * c + 2] = -m[4 * c + 3];
    float a = -(m[2] * m[3] + m[6] * m[7] + m[10] * m[11]) / w2;
    float b = m[14] - a * V[14];
    /* (b, twice the near plane, is what two large numbers differ by: a little else in every matrix of one camera, and so was the depth of
     * what lies on the road. The first seen of each camera is taken for all) */
    static float had[8][2];
    static int at;
    int i = 0;
    while (i < 8 && !(fabsf(had[i][0] - a) < 2e-5f && fabsf(had[i][1] - b) < 0.02f - 0.01f * b)) ++i;
    if (i < 8) a = had[i][0], b = had[i][1];
    else had[at][0] = a, had[at][1] = b, at = (at + 1) & 7;
    P[0] = P[5] = 1, P[10] = a, P[14] = b, P[11] = -1;
  }
  sceGuSetMatrix(GU_PROJECTION, &p), from(O);
}
static void identity(void) {
  static const ScePspFMatrix4 I = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
  sceGuSetMatrix(GU_VIEW, &I), sceGuSetMatrix(GU_PROJECTION, &I);
}

typedef struct { float u, v; uint32_t c; float x, y, z; } vtx;
/* attribute a of vertex i as floats */
static void attr(const glc_attr *a, int i, float *o, int n) {
  const uint8_t *s = a->ptr;
  if (a->buf) { const glc_buf *b = glc_buffer(a->buf); if (!b || !b->mem) return; s = (const uint8_t *)b->mem + (uintptr_t)a->ptr; }
  s += (size_t)i * (size_t)a->stride;
  for (int k = 0; k < n && k < a->size; ++k) {
    if (a->type == GL_FLOAT) memcpy(&o[k], s + k * 4, 4);
    else if (a->type == GL_UNSIGNED_BYTE) o[k] = (float)s[k] * (a->norm ? 1 / 255.0f : 1);
    else { int16_t v; memcpy(&v, s + k * 2, 2); o[k] = (float)v * (a->norm ? 1 / 32767.0f : 1); }
  }
}
static uint32_t rgba(const float *c) { return rgb(c, 1) | (uint32_t)(c[3] <= 0 ? 0 : c[3] >= 1 ? 255 : c[3] * 255 + 0.5f) << 24; }
/* vertices lo to hi - 1 as the GE takes them; a sprite's are put in place here */
uint32_t gu_gathered; /* (prof.c) */
static vtx *gather(const prog *b, int lo, int hi, float *org) { /* org: what the places are from */
  gu_gathered += (uint32_t)(hi - lo);
  const glc_attr *a = GLC.vao->a;
  const float *mul = b->u[U_MUL]; /* (such a program has no colours of corners; the GE takes no ambient colour beside them) */
  vtx *o = room((uint32_t)(hi - lo) * sizeof(vtx)), *q = o;
  if (!o) return NULL;
  org[0] = org[1] = org[2] = 0;
  if (b->kind != SPRITE && a[0].on) attr(&a[0], lo, org, 3);
  if (b->u[U_PROJ] && a[0].on && a[0].type == GL_FLOAT && a[0].size == 2 && !a[0].buf && a[1].type == GL_FLOAT && !a[1].buf && (!a[2].on || (a[2].type == GL_UNSIGNED_BYTE && !a[2].buf))) { /* the HUD's */
    const float *m = b->u[U_PROJ], none_uv[2] = { GLC.cur[1][0], GLC.cur[1][1] };
    const uint32_t all = a[2].on ? 0 : rgba(mul ? mul : GLC.cur[2]);
    if (!m[3] && !m[7] && m[15] == 1) {
      for (int i = lo; i < hi; ++i, ++q) {
        const float *p = (const float *)(a[0].ptr + i * a[0].stride), *t = a[1].on ? (const float *)(a[1].ptr + i * a[1].stride) : none_uv;
        q->u = t[0], q->v = t[1], q->c = a[2].on ? *(const uint32_t *)(a[2].ptr + i * a[2].stride) : all;
        q->x = m[0] * p[0] + m[4] * p[1] + m[12], q->y = m[1] * p[0] + m[5] * p[1] + m[13], q->z = 0;
      }
      return o;
    }
  }
  for (int i = lo; i < hi; ++i, ++q) {
    float p[4] = { 0, 0, 0, 1 }, uv[2] = { GLC.cur[1][0], GLC.cur[1][1] }, c[4] = { GLC.cur[2][0], GLC.cur[2][1], GLC.cur[2][2], GLC.cur[2][3] };
    if (a[0].on) attr(&a[0], i, p, 3);
    if (a[1].on) attr(&a[1], i, uv, 2);
    if (a[2].on && a[2].type == GL_UNSIGNED_BYTE && !a[2].buf) memcpy(&q->c, a[2].ptr + (size_t)i * (size_t)a[2].stride, 4);
    else { if (a[2].on) attr(&a[2], i, c, 4); q->c = rgba(mul ? mul : c); }
    if (b->u[U_PROJ]) {
      const float *m = b->u[U_PROJ];
      float w = m[3] * p[0] + m[7] * p[1] + m[15], x = (m[0] * p[0] + m[4] * p[1] + m[12]) / w, y = (m[1] * p[0] + m[5] * p[1] + m[13]) / w;
      p[0] = x, p[1] = y;
    } else if (b->u[U_XF]) {
      const float *x = b->u[U_XF], *v = b->u[U_VIEW];
      p[0] = (p[0] * x[0] + x[1]) * v[0] + v[1], p[1] = 1 - (p[1] * x[0] + x[2]) / 384;
    }
    q->u = uv[0], q->v = uv[1], q->x = p[0] - org[0], q->y = p[1] - org[1], q->z = p[2] - org[2];
  }
  return o;
}

#define PACK_1 (32768 / 32767.0f)
static int none; /* its texture is a drawn picture's */
static float tex_su, tex_sv; /* the texture's part of its power of two sides */
static const ScePspFMatrix4 ONE = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
/* packed: be_draw sets the model matrix, the view's place and the texture's scale itself */
static void recipe(const prog *b, int packed) {
  const glc_tex *t = b->flat ? NULL : glc_texture(GLC.tex[b->u[U_TEX] ? (int)b->u[U_TEX][0] & (GLC_UNITS - 1) : 0]);
  none = t && t->be.mem == NOTHING;
  if (none) t = NULL;
  if (t != HAS.t || (t && t->rev != HAS.rev)) texture(t, &tex_su, &tex_sv), HAS.t = t, HAS.rev = t ? t->rev : 0;
  if (!packed) {
    if (!HAS.model) sceGuSetMatrix(GU_MODEL, &ONE), HAS.model = 1;
    const float *o = b->u[U_OFF];
    sceGuTexScale(tex_su, tex_sv), sceGuTexOffset(o ? o[0] * tex_su : 0, o ? o[1] * tex_sv : 0);
  }
  const float ref = b->u[U_REF] ? *b->u[U_REF] : b->u[U_CUT] ? *b->u[U_CUT] : 0.5f;
  const int alpha = b->cutout ? 1 | b->fringe << 1 | (int)(ref * 255) << 2 : 0;
  if (alpha != HAS.alpha) {
    HAS.alpha = alpha;
    if (b->cutout) sceGuEnable(GU_ALPHA_TEST), sceGuAlphaFunc(b->fringe ? GU_LESS : GU_GEQUAL, (int)(ref * 255), 255);
    else sceGuDisable(GU_ALPHA_TEST);
  }
  const int world = b->kind != SPRITE; /* (a sprite's colours: a plain factor, over 1 is lost) */
  if (HAS.clip != world) HAS.clip = world, onoff(GU_CLIP_PLANES, world);
  if (!world) { if (HAS.ortho != 1) identity(), HAS.ortho = 1; }
  else if (HAS.ortho || memcmp(HAS.mvp, b->u[U_MVP], 64)) memcpy(HAS.mvp, b->u[U_MVP], 64), matrices(HAS.mvp), HAS.ortho = 0, HAS.view = 1;
  else if (!packed && !HAS.view) from(O), HAS.view = 1;
  if (world && b->u[U_FOG] && b->u[U_FOGC] && b->prog == 0) {
    const float *f = b->u[U_FOG];
    const int c = (int)rgb(b->u[U_FOGC], 1);
    if (HAS.fog != c || HAS.fogv[0] != f[0] || HAS.fogv[1] != f[1]) sceGuEnable(GU_FOG), sceGuFog(f[1], f[0], (unsigned)c), HAS.fog = c, HAS.fogv[0] = f[0], HAS.fogv[1] = f[1];
  } else if (HAS.fog != -2) sceGuDisable(GU_FOG), HAS.fog = -2;
  if (b->kind != LIT) { if (HAS.lit) sceGuDisable(GU_LIGHTING), HAS.lit = 0; return; }
  float l[22] = { (float)b->prog };
  for (int i = 0; i < 3; ++i) memcpy(l + 1 + 3 * i, b->u[U_L0 + i], 12), memcpy(l + 10 + 3 * i, b->u[U_D0 + i], 12);
  memcpy(l + 19, b->u[U_AMB], 12);
  if (HAS.lit == 1 && !memcmp(l, HAS.light, sizeof l)) return;
  HAS.lit = 1, memcpy(HAS.light, l, sizeof l);
  sceGuEnable(GU_LIGHTING), sceGuColorMaterial(b->prog == 2 ? 0 : GU_AMBIENT | GU_DIFFUSE);
  if (b->prog == 2) sceGuMaterial(GU_AMBIENT | GU_DIFFUSE, ~0u);
  sceGuAmbient(rgb(b->u[U_AMB], 1) | 0xff000000u);
  for (int i = 0; i < 3; ++i) {
    ScePspFVector3 d;
    memcpy(&d, b->u[U_L0 + i], 12);
    sceGuEnable(GU_LIGHT0 + i), sceGuLight(i, GU_DIRECTIONAL, GU_DIFFUSE, &d), sceGuLightColor(i, GU_DIFFUSE, rgb(b->u[U_D0 + i], 1)), sceGuLightColor(i, GU_AMBIENT, 0);
  }
}

static const glc_tex *unit_of(const float *u) { return u ? glc_texture(GLC.tex[(int)u[0] & (GLC_UNITS - 1)]) : NULL; }
/* the paint's reflection, for a second draw of the same: car.cg's sphere map, its axes the eye's x and y in lights 2 and 3 */
static int shine(const prog *b) {
  const float *m = b->u[U_MV];
  const glc_tex *t = unit_of(b->u[U_ENV]);
  float k = b->u[U_POWER] ? 1 - *b->u[U_POWER] : 0, su, sv, y = b->menu ? 1 : -1;
  if (b->u[U_LOOK]) k *= *b->u[U_LOOK];
  if (b->menu) k *= 0.7f; /* (there the map is weighed by its own brightness) */
  if (!m || !t || !t->be.mem || t->be.mem == NOTHING || k <= 0.02f) return 0;
  if (k > 1) k = 1;
  texture(t, &su, &sv);
  sceGuTexMapMode(GU_ENVIRONMENT_MAP, 2, 3), sceGuTexScale(su, b->menu ? sv : sv * 0.5f), sceGuTexOffset(0, 0);
  ScePspFVector3 x = { m[0], m[4], m[8] }, v = { m[1] * y, m[5] * y, m[9] * y };
  sceGuLight(2, GU_DIRECTIONAL, GU_DIFFUSE, &x), sceGuLightColor(2, GU_DIFFUSE, 0);
  sceGuLight(3, GU_DIRECTIONAL, GU_DIFFUSE, &v);
  for (int i = 0; i < 2; ++i) sceGuLightColor(i, GU_DIFFUSE, rgb(b->u[U_D0 + i], k));
  sceGuAmbient(rgb(b->u[U_AMB], k) | 0xff000000u);
  sceGuEnable(GU_BLEND), sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, 0xffffff, 0xffffff);
  sceGuDepthFunc(GU_LEQUAL), sceGuDepthMask(GU_TRUE), sceGuDisable(GU_FOG), sceGuDisable(GU_ALPHA_TEST);
  GLC.dirty |= D_PROG | D_BLEND | D_DEPTH, forget();
  return 1;
}

/* The GE drops a triangle with a corner outside its 4096 x 4096 pixels: the big ones beside or under the camera left holes. A packed batch
 * that reaches out (a list, or a strip: every other triangle turned, some of no surface) is gone through here, GLC_PART triangles at a time by the
 * ball round them. What is in view and far enough goes into RUN; of the rest each triangle is looked at: what goes out is cut at the edge into
 * CUT, the others' indices go into KEEP. An opaque batch's are in RUN as well, not in KEEP: what the GE does not drop is then there twice, and the
 * same. -1: nothing of it in view. (Every triangle of a batch was looked at before: 9 to 55 ms a frame in PPSSPP) */
#define KEEP_MAX 6144
#define RUN_MAX 256
static struct { uint16_t at, n; } RUN[RUN_MAX]; /* parts */
static int n_run;
#define CUT_MAX 2048
static uint16_t KEEP[KEEP_MAX];
static vtx CUT[CUT_MAX];
static int n_keep, n_cut;
static uint32_t color16(uint32_t c, int is4444) {
  if (is4444) return (c & 15) * 17 | (c >> 4 & 15) * 17 << 8 | (c >> 8 & 15) * 17 << 16 | (c >> 12) * 17u << 24;
  return (c & 31) * 255 / 31 | (c >> 5 & 63) * 255 / 63 << 8 | (c >> 11) * 255 / 31 << 16 | 0xff000000u;
}
/* a corner of what is cut, as the vector unit takes it: a vtx, then how far inside each plane: the top edge; the near one, the right, left and bottom edges */
typedef struct { vtx v; float d4, none; float d[4]; } __attribute__((aligned(16))) cutv;
#define INSIDE(c, e) ((e) < 4 ? (c)->d[e] : (c)->d4)
static void between(cutv *o, const cutv *a, const cutv *b, float t) {
  __asm__ volatile(
    "lv.q C400, 0(%1)\n lv.q C410, 16(%1)\n lv.q C420, 32(%1)\n lv.q C500, 0(%2)\n lv.q C510, 16(%2)\n lv.q C520, 32(%2)\n mtv %3, S430\n"
    "vuc2ifs.s C600, S402\n vi2f.q C600, C600, 23\n vuc2ifs.s C610, S502\n vi2f.q C610, C610, 23\n" /* (the colours) */
    "vsub.q C500, C500, C400\n vsub.q C510, C510, C410\n vsub.q C520, C520, C420\n vsub.q C610, C610, C600\n"
    "vscl.q C500, C500, S430\n vscl.q C510, C510, S430\n vscl.q C520, C520, S430\n vscl.q C610, C610, S430\n"
    "vadd.q C400, C400, C500\n vadd.q C410, C410, C510\n vadd.q C420, C420, C520\n vadd.q C600, C600, C610\n"
    "vf2in.q C600, C600, 23\n vi2uc.q S402, C600\n sv.q C400, 0(%0)\n sv.q C410, 16(%0)\n sv.q C420, 32(%0)\n"
    : : "r"(o), "r"(a), "r"(b), "r"(t) : "memory");
}
static int guard(const float *m, const float *k, const uint8_t *v, int strip, int count, int opaque) {
  enum { stride = 12 };
  /* a unit's worth of w that x and y may be: the space's half over the view's, a little less */
  const float gx = 4000.0f / (float)GLC.view[2], gy = 4000.0f / (float)GLC.view[3], s = 1 / 32767.0f;
  float r[4][4], reach[4]; /* the clip space's x, y, z, w over the packed places, and how far each goes from its middle (r[][3]) in the batch's box */
  for (int c = 0; c < 4; ++c) {
    r[c][3] = m[12 + c], reach[c] = 0;
    for (int i = 0; i < 3; ++i) r[c][3] += m[4 * i + c] * k[3 + i], reach[c] += fabsf(m[4 * i + c] * k[i]), r[c][i] = m[4 * i + c] * k[i] * s;
  }
  const float w1 = r[3][3] + reach[3], w0 = r[3][3] - reach[3];
  if (w1 <= 0 || fabsf(r[0][3]) - reach[0] > w1 || fabsf(r[1][3]) - reach[1] > w1) return -1; /* (all behind, or beyond a side) */
  /* no corner deeper than `deep` can be out: this is all most of them are asked */
  float deep = fmaxf((fabsf(r[0][3]) + reach[0]) / gx, (fabsf(r[1][3]) + reach[1]) / gy);
  deep = fmaxf(deep, 40.0f); /* (4 m: beyond any near plane here) */
  if (w0 > deep || (int)k[12] != count) return 0;
  const float wx = r[3][0], wy = r[3][1], wz = r[3][2], wo = r[3][3];
  n_keep = n_cut = n_run = 0;
  /* A triangle in view is within its longest edge e of a place |x| <= w: its corners have |x| <= w + nx e and a depth of w - nw e or more, inside
   * gx times it from w = e (nx + gx nw) / (gx - 1) on */
#define LEN(c) sqrtf(m[c] * m[c] + m[4 + c] * m[4 + c] + m[8 + c] * m[8 + c])
  const float nx = LEN(0) * k[11], ny = LEN(1) * k[11], nw = LEN(3) * k[11], most = deep;
  const float edges = fmaxf((nx + gx * nw) / (gx - 1), (ny + gy * nw) / (gy - 1));
  const glc_part *part = (const glc_part *)(v + count * stride);
  const int step = strip ? 1 : 3, parts = ((strip ? count - 2 : count / 3) + GLC_PART - 1) / GLC_PART;
  /* The vector unit's: what a packed place (1, x, y, z) is inside of, as numbers below 0 where it is not: cutv's five planes, the view's five, `deep`.
   * M500, C600: the same of a part's four sides, its ball's middle and radius (x, y, z, r); C610, C620, C630: its furthest and nearest depth */
#define ROW(a, X, b, W) { (a) * r[X][3] + (b) * wo, (a) * r[X][0] + (b) * wx, (a) * r[X][1] + (b) * wy, (a) * r[X][2] + (b) * wz }
#define SIDE(a, X, n) { wx + (a) * r[X][0], wy + (a) * r[X][1], wz + (a) * r[X][2], 2 * (nw + n) }
  float __attribute__((aligned(16))) plane[12][4] = { ROW(1, 2, 1, 3), ROW(-1, 0, gx, 3), ROW(1, 0, gx, 3), ROW(-1, 1, gy, 3),
    ROW(1, 1, gy, 3), ROW(0, 0, 1, 3), ROW(-1, 0, 1, 3), ROW(1, 0, 1, 3), ROW(-1, 1, 1, 3), ROW(1, 1, 1, 3), ROW(0, 0, 1, 3) };
  float __attribute__((aligned(16))) ball[8][4] = { SIDE(-1, 0, nx), SIDE(1, 0, nx), SIDE(-1, 1, ny), SIDE(1, 1, ny),
    { wo - r[0][3], wo + r[0][3], wo - r[1][3], wo + r[1][3] }, { wx, wy, wz, 2 * nw }, { wx, wy, wz, -2 * nw }, { wo, wo } };
  /* how far those first five planes reach into a ball of radius 1 */
  const float __attribute__((aligned(16))) touch[8] = { 2 * (LEN(2) * k[11] + nw), 2 * (gx * nw + nx), 2 * (gx * nw + nx), 2 * (gy * nw + ny), 2 * (gy * nw + ny) };
  enum { SIGNS = (int)0x80808080, OUT = SIGNS | 1 << 6, BEYOND = OUT | 1 << 14 | 1 << 22 | 1 << 30 | 1 << 5 | 1 << 13, NEAR = 1 << 21 };
  __asm__ volatile(
    "lv.q C100, 0(%0)\n lv.q C110, 16(%0)\n lv.q C120, 32(%0)\n lv.q C130, 48(%0)\n lv.q C200, 64(%0)\n lv.q C210, 80(%0)\n lv.q C220, 96(%0)\n lv.q C230, 112(%0)\n"
    "lv.q C300, 128(%0)\n lv.q C310, 144(%0)\n vzero.q C330\n" : : "r"(plane), "m"(plane));
  int again = 1; /* (`between` has taken the parts' registers) */
  for (int g = 0; g < parts; ++g, ++part) {
    if (again) again = 0, ({ __asm__ volatile("lv.q C500, 0(%0)\n lv.q C510, 16(%0)\n lv.q C520, 32(%0)\n lv.q C530, 48(%0)\n lv.q C600, 64(%0)\n lv.q C610, 80(%0)\n lv.q C620, 96(%0)\n lv.q C630, 112(%0)\n" : : "r"(ball), "m"(ball)); });
    int off, hi;
    float lo;
    __asm__ volatile(
      "lv.s S700, 0(%3)\n lv.s S701, 4(%3)\n vs2i.p C710, C700\n vi2f.q C710, C710, 16\n vtfm4.q C720, M500, C710\n vadd.q C720, C720, C600\n"
      "vdot.q S730, C610, C710\n vdot.q S731, C620, C710\n vadd.p C730, C730, C630\n vi2c.q S732, C720\n mfv %0, S732\n mfv %1, S730\n mfv %2, S731\n"
      : "=r"(off), "=r"(hi), "=r"(lo) : "r"(part), "m"(*part));
    if (hi <= 0 || off & SIGNS) continue;
    deep = edges * (float)part->edge;
    if (deep < 40) deep = 40;
    if (deep > most) deep = most;
    int near = lo <= deep;
    if (near) { /* wholly inside them: there is nothing to cut */
      int a, b;
      __asm__ volatile(
        "lv.q C400, 0(%2)\n lv.s S410, 16(%2)\n vone.s S010\n vmov.t C011, C710\n vtfm4.q C020, M100, C010\n vdot.q S030, C200, C010\n"
        "vscl.q C400, C400, S713\n vmul.s S410, S410, S713\n vsub.q C020, C020, C400\n vsub.s S030, S030, S410\n vi2c.q S000, C020\n mfv %0, S000\n mfv %1, S030\n"
        : "=r"(a), "=r"(b) : "r"(touch), "m"(touch));
      near = a & SIGNS || b < 0;
    }
    const int whole = !near || opaque || n_keep + GLC_PART * 3 > KEEP_MAX;
    if (whole) {
      if (n_run && (RUN[n_run - 1].at + RUN[n_run - 1].n == g || n_run == RUN_MAX)) RUN[n_run - 1].n = (uint16_t)(g + 1 - RUN[n_run - 1].at);
      else RUN[n_run].at = (uint16_t)g, RUN[n_run++].n = 1;
    }
    if (!near) continue;
    /* each corner of the part once: its signs, 12 in a word */
    static int S[GLC_PART * 3];
    const int i0 = g * GLC_PART * step, most_v = strip ? GLC_PART + 2 : GLC_PART * 3, nv = count - i0 < most_v ? count - i0 : most_v;
    plane[10][0] = wo - deep;
    __asm__ volatile("lv.q C320, 160(%0)\n" : : "r"(plane), "m"(plane));
    const uint8_t *at = v + i0 * stride;
    for (int i = 0; i < nv; ++i, at += stride) {
      int a, b, c;
      __asm__ volatile( /* (colour and x, y and z: 1, x, y, z) */
        "lv.s S000, 4(%3)\n lv.s S001, 8(%3)\n vs2i.p C010, C000\n vi2f.q C010, C010, 16\n vone.s S010\n"
        "vtfm4.q C020, M100, C010\n vtfm4.q C030, M200, C010\n vi2c.q S000, C020\n vi2c.q S001, C030\n vtfm4.q C020, M300, C010\n vi2c.q S002, C020\n"
        "mfv %0, S000\n mfv %1, S001\n mfv %2, S002\n" : "=r"(a), "=r"(b), "=r"(c) : "r"(at), "m"(*(const uint8_t(*)[stride])at));
      S[i] = (a & SIGNS) | (int)((unsigned)(b & SIGNS) >> 1) | (int)((unsigned)(c & SIGNS) >> 2);
    }
    for (int i = 0; i + 2 < nv; i += step) {
      const int any = S[i] | S[i + 1] | S[i + 2];
      if (S[i] & S[i + 1] & S[i + 2] & BEYOND) continue; /* (wholly beyond one edge) */
      const int turn = strip & i, ip[3] = { i0 + i + turn, i0 + i + 1 - turn, i0 + i + 2 };
      if (!(any & OUT) || !(any & NEAR)) { if (!whole) KEEP[n_keep++] = (uint16_t)ip[0], KEEP[n_keep++] = (uint16_t)ip[1], KEEP[n_keep++] = (uint16_t)ip[2]; continue; }
      static cutv pool[3 + 2 * 5];
      cutv *a[2][9], **q = a[0], **o = a[1];
      int n = 3, used = 3;
      for (int j = 0; j < 3; ++j) {
        const uint8_t *b = v + ip[j] * stride;
        const int16_t *t = (const int16_t *)b, *p = (const int16_t *)(b + stride - 6);
        cutv *z = q[j] = &pool[j];
        z->v = (vtx){ (float)t[0] * s * k[6] + k[8], (float)t[1] * s * k[7] + k[9], color16((uint16_t)t[2], k[10] != 0), (float)p[0] * s * k[0], (float)p[1] * s * k[1], (float)p[2] * s * k[2] };
        __asm__ volatile(
          "lv.s S000, 4(%1)\n lv.s S001, 8(%1)\n vs2i.p C010, C000\n vi2f.q C010, C010, 16\n vone.s S010\n vtfm4.q C020, M100, C010\n vdot.q S000, C200, C010\n sv.q C020, 32(%0)\n sv.s S000, 24(%0)\n"
          : : "r"(z), "r"(b) : "memory");
      }
      static const int BIT[5] = { 1 << 7, 1 << 15, 1 << 23, 1 << 31, 1 << 6 };
      for (int e = 0; e < 5 && n; ++e) {
        if (!(any & BIT[e])) continue;
        int c = 0;
        for (int j = 0; j < n; ++j) {
          cutv *x = q[j], *y = q[j + 1 < n ? j + 1 : 0];
          const float dx = INSIDE(x, e), dy = INSIDE(y, e);
          if (dx >= 0) o[c++] = x;
          if ((dx >= 0) != (dy >= 0)) between(&pool[used], x, y, dx / (dx - dy)), o[c++] = &pool[used++], again = 1;
        }
        cutv **z = q; q = o, o = z, n = c;
      }
      for (int j = 2; j < n && n_cut + 3 <= CUT_MAX; ++j) CUT[n_cut++] = q[0]->v, CUT[n_cut++] = q[j - 1]->v, CUT[n_cut++] = q[j]->v;
    }
  }
  return 1;
}

/* wpk_draw: is all of a packed batch out of view? (the test guard starts with, before anything is set for it) */
int glc_out(const float *m, const float *k) {
  float at[4], reach[4];
  for (int c = 0; c < 4; ++c) {
    at[c] = m[12 + c], reach[c] = 0;
    for (int i = 0; i < 3; ++i) at[c] += m[4 * i + c] * k[3 + i], reach[c] += fabsf(m[4 * i + c] * k[i]);
  }
  const float w = at[3] + reach[3];
  return w <= 0 || fabsf(at[0]) - reach[0] > w || fabsf(at[1]) - reach[1] > w;
}
/* sceGuDrawArray tells the GE of each draw with a system call: here only one of 8 is, the rest wait in the list for it */
static void draw(int p, int form, int n, const void *idx, const void *v) {
  static int turn;
  if (!(++turn & 7)) { sceGuDrawArray(p, form, n, idx, v); return; }
  sceGuSendCommandi(18, form);
  if (idx) sceGuSendCommandi(16, (int)((uintptr_t)idx >> 8 & 0xf0000)), sceGuSendCommandi(2, (int)((uintptr_t)idx & 0xffffff));
  sceGuSendCommandi(16, (int)((uintptr_t)v >> 8 & 0xf0000)), sceGuSendCommandi(1, (int)((uintptr_t)v & 0xffffff));
  sceGuSendCommandi(4, p << 16 | n);
}
static int prim(GLenum m) { static const uint8_t P[7] = { GU_POINTS, GU_LINES, GU_LINE_STRIP, GU_LINE_STRIP, GU_TRIANGLES, GU_TRIANGLE_STRIP, GU_TRIANGLE_FAN }; return P[m > 6 ? 4 : m]; }
void be_draw(GLenum mode, int first, int count, const uint16_t *idx, glc_buf *ebo, uint32_t idx_off) {
  const prog *b = GLC.prog->be;
  const float *k = glc_pack;
  const int soft = glc_soft && b->cutout && !GLC.blend;
  glc_pack = NULL, glc_soft = 0;
  if (b->kind == SKIP || GLC.fb) return;
  const glc_attr *a = &GLC.vao->a[0];
  glc_buf *v = a->buf ? glc_buffer(a->buf) : NULL;
  if (!v || !v->mem) k = NULL;
  const uint8_t *at = k ? (const uint8_t *)v->mem + first * a->stride : NULL;
  const int cut = k && b->kind == WORLD && k[12] ? guard(b->u[U_MVP], k, at, mode == GL_TRIANGLE_STRIP, count, !GLC.blend && !soft) : 0;
  if (cut < 0) return;
  room(0);
  BUSY = 1;
  if (GLC.dirty & (D_ALL & ~(D_PROG | D_TEX | D_ATTR))) flush_state();
  if (!k || GLC.dirty & (D_PROG | D_TEX) || GLC.prog->vdirty || GLC.prog->fdirty) recipe(b, k != NULL), GLC.prog->vdirty = GLC.prog->fdirty = 0;
  GLC.dirty = 0;
  if (none) return;
  const uint16_t *ip = idx ? idx : ebo ? (const uint16_t *)((const uint8_t *)ebo->mem + idx_off) : NULL;
  int type = GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D;
  if (k) {
    if (soft) sceGuEnable(GU_BLEND), sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0), sceGuAlphaFunc(GU_GEQUAL, 16, 255), GLC.dirty |= D_BLEND | D_PROG, HAS.alpha = -1;
    ScePspFMatrix4 M = { { k[0] * PACK_1, 0, 0, 0 }, { 0, k[1] * PACK_1, 0, 0 }, { 0, 0, k[2] * PACK_1, 0 }, { 0, 0, 0, 1 } };
    const float *o = b->u[U_OFF];
    sceGuSetMatrix(GU_MODEL, &M), from(k + 3), HAS.model = HAS.view = 0;
    sceGuTexScale(k[6] * PACK_1 * tex_su, k[7] * PACK_1 * tex_sv);
    sceGuTexOffset((k[8] + (o ? o[0] : 0)) * tex_su, (k[9] + (o ? o[1] : 0)) * tex_sv);
    const int form = GU_TEXTURE_16BIT | (k[10] ? GU_COLOR_4444 : GU_COLOR_5650) | (a->stride == 16 ? GU_NORMAL_8BIT : 0) | GU_VERTEX_16BIT | GU_TRANSFORM_3D;
    if (cut) {
      const int strip = mode == GL_TRIANGLE_STRIP, step = strip ? 1 : 3;
      for (int i = 0; i < n_run; ++i) {
        const int from = RUN[i].at * GLC_PART * step, n = RUN[i].n * GLC_PART * step + 2 * strip;
        room(0), draw(prim(mode), form, n < count - from ? n : count - from, NULL, at + from * a->stride);
      }
      if (!n_keep && !n_cut) return;
      const uint32_t kb = (uint32_t)(n_keep * 2 + 3) & ~3u;
      uint8_t *l = room(kb + (uint32_t)n_cut * sizeof(vtx)); /* (in one piece: a second one may start the list again) */
      if (!l) return;
      memcpy(l, KEEP, (size_t)n_keep * 2), memcpy(l + kb, CUT, (size_t)n_cut * sizeof(vtx));
      if (n_keep) draw(GU_TRIANGLES, form | GU_INDEX_16BIT, n_keep, l, at);
      if (!n_cut) return;
      sceGuSetMatrix(GU_MODEL, &ONE), sceGuTexScale(tex_su, tex_sv), sceGuTexOffset(o ? o[0] * tex_su : 0, o ? o[1] * tex_sv : 0);
      draw(GU_TRIANGLES, type, n_cut, NULL, l + kb);
      return;
    }
    draw(prim(mode), form, count, NULL, at);
    if (b->kind == LIT && b->prog == 1 && shine(b)) draw(prim(mode), form, count, NULL, at), sceGuTexMapMode(GU_TEXTURE_COORDS, 0, 1);
    return;
  }
  if (v && v->mem && ebo && a->on && a->size == 3 && a->stride == 24 && a[1].buf == a->buf && a[2].buf == a->buf && (b->kind != SPRITE || b->u[U_PROJ])) {
    /* place, uv, colour as floats (the minimap: 24000 of them): into the GE's order once, uv and colour first */
    if (!v->off) {
      v->off = 1;
      for (uint32_t *w = v->mem, *e = w + v->size / 24 * 6; w < e; w += 6) {
        uint32_t o[6];
        memcpy(o, w, 24), memcpy(w, o + 3, 12), memcpy(w + 3, o, 12);
      }
      sceKernelDcacheWritebackRange(v->mem, v->size);
    }
    if (b->kind == SPRITE) matrices(b->u[U_PROJ]), sceGuEnable(GU_CLIP_PLANES), GLC.dirty |= D_PROG, HAS.ortho = HAS.clip = -1;
    draw(prim(mode), type | GU_INDEX_16BIT, count, ip, (const uint8_t *)v->mem + (uintptr_t)a->ptr);
    return;
  }
  int lo = first, hi = first + count;
  if (ip) { lo = 65535, hi = 0; for (int i = 0; i < count; ++i) { if (ip[i] < lo) lo = ip[i]; if (ip[i] >= hi) hi = ip[i] + 1; } }
  float org[3];
  vtx *q = gather(b, lo, hi, org);
  if (!q) return;
  if (b->kind != SPRITE) from(org), HAS.view = 0;
  if (!ip) { draw(prim(mode), type, count, NULL, q); return; }
  uint16_t *n = room((uint32_t)(count * 2 + 3) & ~3u);
  if (!n) return;
  for (int i = 0; i < count; ++i) n[i] = (uint16_t)(ip[i] - lo);
  draw(prim(mode), type | GU_INDEX_16BIT, count, n, q);
}
void be_clear(GLbitfield m) {
  if (GLC.fb) return;
  room(0);
  if (GLC.dirty & (D_ALL & ~(D_PROG | D_TEX | D_ATTR))) flush_state();
  sceGuClearColor(rgba(GLC.clear)), sceGuClearDepth(65535), sceGuClearStencil(0);
  int k = (m & GL_COLOR_BUFFER_BIT ? GU_COLOR_BUFFER_BIT : 0) | (m & GL_DEPTH_BUFFER_BIT ? GU_DEPTH_BUFFER_BIT : 0) | (m & GL_STENCIL_BUFFER_BIT ? GU_STENCIL_BUFFER_BIT : 0);
  if (k) sceGuPixelMask(0), sceGuClear(k), GLC.dirty |= D_MASK;
}
/* shortcut: the frame's readers get black, the screenshot below reads the finished one */
void be_read(int x, int y, int w, int h, uint8_t *o) { (void)x, (void)y, memset(o, 0, (size_t)w * (size_t)h * 4); }
void be_finish(void) {}

int glc_create(int w, int h) {
  (void)w, (void)h;
  if (getenv("MT3DX_SHOT")) SHOT = malloc(SW * SH * 4);
  LIST = memalign(64, LIST_BYTES); /* (whole lines of the cache: a neighbour's, written back late, would land on it) */
  if (!LIST) return -1;
  sceKernelDcacheWritebackInvalidateRange(LIST, LIST_BYTES); /* (written past the cache from here on: no old line may land on it) */
  sceGuInit();
  start();
  sceGuDrawBuffer(GU_PSM_8888, (void *)0, 512), sceGuDispBuffer(SW, SH, (void *)FB_BYTES, 512), sceGuDepthBuffer((void *)(FB_BYTES * 3), 512);
  sceGuDepthRange(0, 65535), sceGuEnable(GU_SCISSOR_TEST), sceGuShadeModel(GU_SMOOTH);
  ScePspFMatrix4 I = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
  sceGuSetMatrix(GU_MODEL, &I), sceGuSetMatrix(GU_TEXTURE, &I);
  sceGuFinish(), sceGuSync(GU_SYNC_FINISH, GU_SYNC_WHAT_DONE);
  sceGuDisplay(GU_TRUE);
  start();
  sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA), forget();
  GLC.view[2] = SW, GLC.view[3] = SH, GLC.dirty = D_ALL;
  return 0;
}
void glc_present(void) {
  finish();
  /* a frame of a little over 1/60 s came at 1/60 and 1/30 in turns, a stutter: once 7 of 32 are late each is held for 1/30, until
   * about 90 would do in 1/60 (a held one has two steps of physics in it, some 1.5 ms more) */
  static uint32_t late, shown, since;
  static int half, quick;
  const uint32_t work = sceKernelGetSystemTimeLow() - since;
  late = late << 1 | (work > 16600);
  quick = work < 16600 ? quick + 1 : quick > 8 ? quick - 8 : 0;
  if (!half && __builtin_popcount(late) >= 7) half = 1, quick = 0;
  else if (half && quick >= 90) half = 0, late = 0;
  /* Three buffers: this one is shown from the next refresh on, and the next is drawn meanwhile into the one that was shown before the last. Only when
   * that refresh has not come yet (the last one is still waiting for it) must it be waited for: with two each frame waited, some 8 ms */
  while (sceDisplayGetVcount() - shown < (half ? 2u : 1u)) sceDisplayWaitVblankStart();
  sceDisplaySetFrameBuf((uint8_t *)sceGeEdramGetAddr() + DRAWN * FB_BYTES, 512, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
  shown = sceDisplayGetVcount(), since = sceKernelGetSystemTimeLow();
  DRAWN = (DRAWN + 1) % 3;
  start();
  sceGuDrawBuffer(GU_PSM_8888, (void *)(DRAWN * FB_BYTES), 512);
  GLC.dirty = D_ALL, forget();
}
void *glc_shot(int *w, int *h) { /* (sceDmac: PPSSPP hands the GPU's picture back for it) */
  static uint8_t t[512 * 4 * 16] __attribute__((aligned(64)));
  uint8_t *p = SHOT;
  const uint8_t *shown = (uint8_t *)sceGeEdramGetAddr() + (DRAWN + 2) % 3 * FB_BYTES; /* (the last one finished) */
  *w = SW, *h = SH;
  for (int y = 0; p && y < SH; ++y) {
    if (!(y & 15)) sceKernelDcacheWritebackInvalidateRange(t, sizeof t), sceDmacMemcpy(t, (const void *)(((uintptr_t)shown | 0x40000000) + (uintptr_t)y * 2048), sizeof t);
    memcpy(p + (SH - 1 - y) * SW * 4, t + (y & 15) * 2048, SW * 4);
  }
  return p;
}
uint32_t glc_mem_free(void) { return 0; }
