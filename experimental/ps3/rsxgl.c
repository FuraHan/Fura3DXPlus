/* rsxgl.c: glcore's backend on the PS3's RSX. The game draws bottom row first, as in GL, into a picture of its own
 * (SCR); glc_present turns it over into the display buffer. */
#include "../common/glcore.h"
#include <malloc.h>
#include <sys/heap.h>
#include <ppu-types.h>
#include <rsx/rsx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysutil/video.h>
#include <unistd.h>

#define CMD_BYTES (4u << 20)
#define IO_BYTES (32u << 20)
#define RING ((IO_BYTES - CMD_BYTES) / 2)
#define LABEL 64

static gcmContextData *C;
static uint8_t *IO;             /* main memory the RSX can read: commands, then a ring for each frame in flight */
static uint32_t IO_OFF, RING_AT, RING_END;
static uint32_t FRAME = 1;      /* the frame being recorded; the label holds the last one finished */
static glc_tex SCR, SCRZ, NONE; /* the game's picture, its depth, a black texel */
static uint32_t DISP[2], DISP_PITCH;
static int DISP_W, DISP_H, CUR;
static int FB_W, FB_H, TEX_STALE = 1;
static struct { uint32_t fmt, addr; } ARR[16];
static struct { GLuint id; uint32_t rev, off; } UNIT[16];

typedef struct { const rsxVertexProgram *v; const rsxFragmentProgram *f; void *vu, *fu; uint32_t fsize, foff, fframe; } prog;

/* ---- memory ---- */
typedef struct dead { struct dead *next; void *p; uint32_t frame; } dead;
static dead *DEAD;
static volatile uint32_t *label(void) { return (volatile uint32_t *)gcmGetLabelAddress(LABEL); }

static void reap(int all);
static void *vram(uint32_t n, uint32_t align, uint32_t *off) {
  void *p = rsxMemalign(align, n);
  if (!p && DEAD) be_finish(), reap(1), p = rsxMemalign(align, n); /* (what waits for a frame in flight to end) */
  if (p) rsxAddressToOffset(p, off);
  return p;
}
/* 64 MB of main memory for vertices and indices, so that the video memory is left for pictures; offsets there have bit 31 set */
#define MAIN_BYTES (64u << 20)
#define IN_MAIN 0x80000000u
static heap_cntrl MAIN;
static uint8_t *MAIN_MEM;
static uint32_t MAIN_OFF;
int glc_split; /* split-screen: its small map goes to the video memory, and the pool holds the other players' physics (4 x 8 MB did not fit beside it) */
static void *vmain(uint32_t n, uint32_t *off) {
  void *p = MAIN_MEM && !glc_split ? heapAllocateAligned(&MAIN, n, 128) : NULL;
  if (p) *off = (MAIN_OFF + (uint32_t)((uint8_t *)p - MAIN_MEM)) | IN_MAIN;
  return p;
}
static void vfree(void *p) { /* once the frames that may use it are done */
  dead *d = p ? malloc(sizeof *d) : NULL;
  if (d) d->p = p, d->frame = FRAME, d->next = DEAD, DEAD = d;
}
static void reap(int all) {
  for (dead **d = &DEAD; *d;) {
    dead *x = *d;
    if (all || (int32_t)(*label() - x->frame) >= 0) {
      *d = x->next;
      if ((uint8_t *)x->p >= MAIN_MEM && (uint8_t *)x->p < MAIN_MEM + MAIN_BYTES) heapFree(&MAIN, x->p);
      else rsxFree(x->p);
      free(x);
    }
    else d = &x->next;
  }
}
void be_finish(void) {
  static uint32_t v = 1;
  if (!C) return;
  rsxSetWriteBackendLabel(C, LABEL + 1, v);
  rsxFlushBuffer(C);
  while (*(volatile uint32_t *)gcmGetLabelAddress(LABEL + 1) != v) usleep(30);
  ++v;
}
void *rc_block(size_t n) {
  void *p = NULL;
  if (glc_split && MAIN_MEM && !(p = heapAllocate(&MAIN, n))) be_finish(), reap(1), p = heapAllocate(&MAIN, n); /* (the old map's buffers) */
  return p ? memset(p, 0, n) : calloc(1, n);
}
void rc_block_free(void *p) {
  if ((uint8_t *)p >= MAIN_MEM && (uint8_t *)p < MAIN_MEM + MAIN_BYTES) heapFree(&MAIN, p);
  else free(p);
}
static uint8_t *ring(uint32_t n, uint32_t align, uint32_t *off) {
  RING_AT = (RING_AT + align - 1) & ~(align - 1);
  if (RING_AT + n > RING_END) { /* a frame with more than its share: wait, then start its ring again */
    be_finish();
    RING_AT = RING_END - RING;
    for (int i = 0; i < 16; ++i) ARR[i].fmt = ~0u;
    GLC.dirty |= D_ATTR | D_PROG;
    if (n > RING) return NULL;
  }
  uint8_t *p = IO + RING_AT;
  *off = IO_OFF + RING_AT, RING_AT += n;
  return p;
}

/* ---- programs ---- */
extern const uint8_t SHADERS[]; /* shaders.S: u32 count, then { u64 key; u32 vp, fp } and the files, 16-byte aligned */
int be_program(glc_prog *p) {
  const uint32_t *h = (const uint32_t *)SHADERS;
  for (uint32_t i = 0; i < h[0]; ++i) {
    const uint32_t *e = h + 4 + i * 4;
    if (e[0] != (uint32_t)(p->key >> 32) || e[1] != (uint32_t)p->key) continue;
    prog *b = calloc(1, sizeof *b);
    if (!b) return 0;
    b->v = (const void *)(SHADERS + e[2]), b->f = (const void *)(SHADERS + e[3]);
    u32 n;
    rsxVertexProgramGetUCode(b->v, &b->vu, &n);
    rsxFragmentProgramGetUCode(b->f, &b->fu, &b->fsize);
    for (int k = 0; k < p->n; ++k) {
      glc_uni *u = &p->u[k];
      rsxProgramConst *c = rsxVertexProgramGetConst(b->v, u->name);
      if (c && c->res == RSX_SHADER_RES_CONST) u->be_v = c->index;
      s32 at = rsxFragmentProgramGetConstIndex(b->f, u->name);
      if (at < 0) continue;
      c = rsxFragmentProgramGetConsts(b->f) + at;
      if (u->type < 1) u->unit = c->res == RSX_SHADER_RES_TEXUNIT ? c->index : -1;
      else if (c->ucodeOffsetCount) u->be_f = at;
    }
    p->be = b;
    return 1;
  }
  return 0;
}
void be_program_free(glc_prog *p) { free(p->be); }

/* ---- textures ---- */
static uint32_t up(uint32_t n, uint32_t a) { return (n + a - 1) & ~(a - 1); }
static int pot(int n) { return !(n & (n - 1)); }
static int block(GLenum fmt) { return fmt == GL_COMPRESSED_RGB_S3TC_DXT1_EXT ? 8 : 16; }
#define REMAP(a, r, g, b) GCM_TEXTURE_REMAP_MODE(0, a, r, g, b, 2, 2, 2, 2)
#define ARGB REMAP(GCM_TEXTURE_REMAP_COLOR_A, GCM_TEXTURE_REMAP_COLOR_R, GCM_TEXTURE_REMAP_COLOR_G, GCM_TEXTURE_REMAP_COLOR_B)
/* GL's R, G, B, A in the places the hardware calls A, R, G, B */
#define RGBA_ REMAP(GCM_TEXTURE_REMAP_COLOR_B, GCM_TEXTURE_REMAP_COLOR_A, GCM_TEXTURE_REMAP_COLOR_R, GCM_TEXTURE_REMAP_COLOR_G)

static int bpp(const glc_tex *t) { return t->rt ? 4 : t->type != GL_UNSIGNED_BYTE ? 2 : t->fmt == GL_LUMINANCE || t->fmt == GL_ALPHA ? 1 : 4; }
/* a level's bytes when swizzled or compressed */
static uint32_t level_bytes(const glc_tex *t, int w, int h) {
  return t->type ? (uint32_t)(w * h * bpp(t)) : (uint32_t)(((w + 3) / 4) * ((h + 3) / 4) * block(t->fmt));
}
static int linear(const glc_tex *t) { return t->rt || !pot(t->w) || !pot(t->h); }
static uint32_t chain(const glc_tex *t, int level) { /* bytes before `level`; -1: all */
  uint32_t n = 0;
  for (int w = t->w, h = t->h, l = 0; l != level; ++l) {
    n += level_bytes(t, w, h);
    if (w == 1 && h == 1) break;
    w = w > 1 ? w / 2 : 1, h = h > 1 ? h / 2 : 1;
  }
  return n;
}
void be_tex_alloc(glc_tex *t) {
  int code, remap = ARGB;
  if (!t->type) code = t->fmt == GL_COMPRESSED_RGB_S3TC_DXT1_EXT ? GCM_TEXTURE_FORMAT_DXT1 : GCM_TEXTURE_FORMAT_DXT45;
  else if (t->rt) code = GCM_TEXTURE_FORMAT_A8R8G8B8;
  else if (t->type == GL_UNSIGNED_SHORT_5_6_5) code = GCM_TEXTURE_FORMAT_R5G6B5;
  else if (t->type == GL_UNSIGNED_SHORT_4_4_4_4) code = GCM_TEXTURE_FORMAT_A4R4G4B4, remap = RGBA_;
  else if (t->type == GL_UNSIGNED_SHORT_5_5_5_1) code = GCM_TEXTURE_FORMAT_A1R5G5B5;
  else if (bpp(t) == 1) code = GCM_TEXTURE_FORMAT_B8;
  else code = GCM_TEXTURE_FORMAT_A8R8G8B8, remap = RGBA_;
  if (t->fmt == GL_RGB && t->rt) remap = GCM_TEXTURE_REMAP_MODE(0, 0, 1, 2, 3, GCM_TEXTURE_REMAP_TYPE_ONE, 2, 2, 2);
  t->be.aux = (uint32_t)code | (uint32_t)remap << 8;
  if (linear(t)) {
    t->be.pitch = t->type ? up((uint32_t)(t->w * bpp(t)), 64) : (uint32_t)((t->w + 3) / 4 * block(t->fmt));
    t->be.size = t->be.pitch * (uint32_t)(t->type ? t->h : (t->h + 3) / 4);
  } else t->be.pitch = 0, t->be.size = t->cube ? up(level_bytes(t, t->w, t->h), 128) * 6 : up(chain(t, -1), 128); /* (a cube's faces lie close together, one level each) */
  if (!(t->be.mem = vram(t->be.size, 128, &t->be.off))) t->be.size = 0;
  if (t->be.mem && t->rt) memset(t->be.mem, 0, t->be.size);
}
void be_depth_alloc(glc_tex *t) {
  t->be.pitch = up((uint32_t)t->w * 4, 64), t->be.size = t->be.pitch * (uint32_t)t->h;
  t->be.mem = vram(t->be.size, 128, &t->be.off);
}
void be_tex_free(glc_tex *t) { vfree(t->be.mem), t->be.mem = NULL; }

/* where texel (x, y) of a swizzled level is: the bits of x and y interleaved, x first, while both sides have them */
static uint32_t spread(uint32_t v, int other, int first) { /* `other`: the other side's length */
  uint32_t o = 0;
  int l = 31 - __builtin_clz((unsigned)other);
  for (int i = 0; v >> i; ++i) { int k = first ? i : i + 1; o |= (v >> i & 1) << (i + (k < l ? k : l)); }
  return o;
}
static void put(const glc_tex *t, uint8_t *dst, uint32_t pitch, int lw, int lh, int x0, int y0, int w, int h, GLenum fmt, GLenum type, const uint8_t *px) {
  int size = type != GL_UNSIGNED_BYTE ? 2 : fmt == GL_RGBA ? 4 : fmt == GL_RGB ? 3 : fmt == GL_LUMINANCE_ALPHA ? 2 : 1, b = bpp(t);
  uint32_t row = up((uint32_t)(w * size), (uint32_t)GLC.unpack), xs[4096];
  for (int x = 0; x < w; ++x) xs[x] = pitch ? (uint32_t)(x + x0) : spread((uint32_t)(x + x0), lh, 1);
  for (int y = 0; y < h; ++y, px += row) {
    uint32_t ys = pitch ? (uint32_t)(y + y0) * (pitch / (uint32_t)b) : spread((uint32_t)(y + y0), lw, 0);
    if (b == 1) for (int x = 0; x < w; ++x) dst[ys + xs[x]] = px[x];
    else if (b == 2) {
      const uint16_t *s = (const uint16_t *)px;
      uint16_t *d = (uint16_t *)dst;
      if (type == GL_UNSIGNED_SHORT_5_5_5_1) for (int x = 0; x < w; ++x) d[ys + xs[x]] = (uint16_t)(s[x] >> 1 | s[x] << 15);
      else for (int x = 0; x < w; ++x) d[ys + xs[x]] = s[x];
    } else {
      uint32_t *d = (uint32_t *)dst;
      for (int x = 0; x < w; ++x) {
        uint32_t v = size == 4 ? ((const uint32_t *)px)[x] : (uint32_t)px[x * 3] << 24 | (uint32_t)px[x * 3 + 1] << 16 | (uint32_t)px[x * 3 + 2] << 8 | 255;
        d[ys + xs[x]] = t->rt ? v >> 8 | v << 24 : v;
      }
    }
  }
}
void be_tex_level(glc_tex *t, int face, int level, int w, int h, GLenum fmt, GLenum type, const void *px, uint32_t bytes) {
  if (level && linear(t)) return;
  uint8_t *d = (uint8_t *)t->be.mem + face * (t->be.size / 6) + (level ? chain(t, level) : 0);
  if (!t->type) memcpy(d, px, bytes < level_bytes(t, w, h) ? bytes : level_bytes(t, w, h));
  else put(t, d, t->be.pitch, w, h, 0, 0, w, h, fmt, type, px);
  TEX_STALE = 1;
}
void be_tex_sub(glc_tex *t, int x, int y, int w, int h, GLenum fmt, GLenum type, const void *px) {
  if (!t->type) return;
  put(t, t->be.mem, t->be.pitch, t->w, t->h, x, y, w, h, fmt, type, px);
  TEX_STALE = 1;
}

/* ---- buffers ---- */
void be_buf_alloc(glc_buf *b) {
  uint32_t n = b->size ? b->size : 4;
  if (!(b->mem = vmain(n, &b->off))) b->mem = vram(n, 64, &b->off);
}
void be_buf_free(glc_buf *b) { vfree(b->mem); }
void be_buf_write(glc_buf *b, uint32_t off, uint32_t n, const void *p) { memcpy((uint8_t *)b->mem + off, p, n); }

/* ---- drawing ---- */
static const glc_tex *target(const glc_tex **z) {
  if (!GLC.fbo) { *z = &SCRZ; return &SCR; }
  *z = glc_renderbuffer(GLC.fbo->depth);
  return GLC.fbo->color_rb ? glc_renderbuffer(GLC.fbo->color) : glc_texture(GLC.fbo->color);
}
static void surface(uint32_t off, uint32_t pitch, const glc_tex *z, int w, int h) {
  gcmSurface s;
  memset(&s, 0, sizeof s);
  s.type = GCM_SURFACE_TYPE_LINEAR, s.antiAlias = GCM_SURFACE_CENTER_1;
  s.colorFormat = GCM_SURFACE_A8R8G8B8, s.colorTarget = GCM_SURFACE_TARGET_0;
  s.colorOffset[0] = off, s.colorPitch[0] = pitch;
  for (int i = 1; i < 4; ++i) s.colorPitch[i] = 64;
  s.depthFormat = GCM_SURFACE_ZETA_Z24S8;
  s.depthOffset = z && z->be.mem ? z->be.off : 0, s.depthPitch = z && z->be.mem ? z->be.pitch : 64;
  s.width = (u16)w, s.height = (u16)h;
  rsxSetSurface(C, &s);
  rsxSetViewportClip(C, 0, (u16)w, (u16)h);
  FB_W = w, FB_H = h;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void viewport(int x, int y, int w, int h, int flip) {
  float s[4] = { (float)w * 0.5f, (float)h * (flip ? -0.5f : 0.5f), 0.5f, 0 }, o[4] = { (float)x + (float)w * 0.5f, (float)y + (float)h * 0.5f, 0.5f, 0 };
  int x0 = clampi(x, 0, FB_W), y0 = clampi(y, 0, FB_H), x1 = clampi(x + w, 0, FB_W), y1 = clampi(y + h, 0, FB_H);
  rsxSetViewport(C, (u16)x0, (u16)y0, (u16)(x1 - x0), (u16)(y1 - y0), 0, 1, s, o);
}
static int has_depth(void) { const glc_tex *z; target(&z); return z && z->be.mem; }

static void flush_state(void) {
  uint32_t d = GLC.dirty;
  if (d & D_FB) {
    const glc_tex *z, *c = target(&z);
    if (c && c->be.mem) surface(c->be.off, c->be.pitch, z, c->w, c->h);
    TEX_STALE = 1, d |= D_VIEW | D_SCISSOR | D_DEPTH | D_STENCIL;
  }
  if (d & D_VIEW) viewport(GLC.view[0], GLC.view[1], GLC.view[2], GLC.view[3], 0);
  if (d & D_SCISSOR) {
    int x0 = 0, y0 = 0, x1 = FB_W, y1 = FB_H;
    if (GLC.scissor)
      x0 = clampi(GLC.scis[0], 0, FB_W), y0 = clampi(GLC.scis[1], 0, FB_H), x1 = clampi(GLC.scis[0] + GLC.scis[2], x0, FB_W), y1 = clampi(GLC.scis[1] + GLC.scis[3], y0, FB_H);
    rsxSetScissor(C, (u16)x0, (u16)y0, (u16)(x1 - x0), (u16)(y1 - y0));
  }
  if (d & D_BLEND) {
    rsxSetBlendEnable(C, GLC.blend);
    rsxSetBlendFunc(C, (u16)GLC.bsrc, (u16)GLC.bdst, (u16)GLC.bsrc, (u16)GLC.bdst);
    rsxSetBlendEquation(C, (u16)GLC.beq, (u16)GLC.beq);
  }
  if (d & D_DEPTH) {
    int on = GLC.depth && has_depth();
    rsxSetDepthTestEnable(C, on), rsxSetDepthFunc(C, GLC.zfunc), rsxSetDepthWriteEnable(C, on && GLC.zmask);
  }
  if (d & D_CULL) rsxSetCullFaceEnable(C, GLC.cull), rsxSetCullFace(C, GLC.cface), rsxSetFrontFace(C, GLC.front ^ 1); /* the picture is drawn bottom row first: the RSX sees each triangle turned round */
  if (d & D_STENCIL) {
    rsxSetStencilTestEnable(C, GLC.stencil && has_depth());
    rsxSetStencilFunc(C, GLC.sfunc, (u32)GLC.sref & 255, GLC.sfmask & 255);
    rsxSetStencilMask(C, GLC.swmask & 255);
    rsxSetStencilOp(C, GLC.sfail, GLC.szfail, GLC.szpass);
  }
  if (d & D_MASK) rsxSetColorMask(C, (GLC.cmask[0] ? GCM_COLOR_MASK_R : 0) | (GLC.cmask[1] ? GCM_COLOR_MASK_G : 0) | (GLC.cmask[2] ? GCM_COLOR_MASK_B : 0) | (GLC.cmask[3] ? GCM_COLOR_MASK_A : 0));
  GLC.dirty = d & (D_PROG | D_TEX | D_ATTR);
}

static void texture(int unit, const glc_tex *t) {
  if (!t || !t->be.mem) t = &NONE;
  if (UNIT[unit].id == t->id && UNIT[unit].rev == t->rev && UNIT[unit].off == t->be.off) return; /* (the offset: an id is used again) */
  UNIT[unit].id = t->id, UNIT[unit].rev = t->rev, UNIT[unit].off = t->be.off;
  rsxInvalidateTextureCache(C, GCM_INVALIDATE_TEXTURE); /* (with every new texture, as Mesa's driver for this chip) */
  int lin = linear(t), mip = !lin && t->levels > 1 && t->min != GL_LINEAR && t->min != GL_NEAREST;
  int l2 = 32 - __builtin_clz((unsigned)(t->w > t->h ? t->w : t->h));
  gcmTexture g;
  memset(&g, 0, sizeof g);
  g.format = (u8)((t->be.aux & 255) | (lin ? GCM_TEXTURE_FORMAT_LIN : 0));
  g.mipmap = (u8)(mip ? (t->levels < l2 ? t->levels : l2) : 1);
  g.dimension = GCM_TEXTURE_DIMS_2D, g.cubemap = (u8)t->cube, g.remap = t->be.aux >> 8;
  g.width = (u16)t->w, g.height = (u16)t->h, g.depth = 1, g.location = GCM_LOCATION_RSX, g.pitch = t->be.pitch, g.offset = t->be.off;
  rsxLoadTexture(C, (u8)unit, &g);
  rsxTextureControl(C, (u8)unit, GCM_TRUE, 0, (u16)((g.mipmap - 1) << 8), GCM_TEXTURE_MAX_ANISO_1);
  int mn = t->min == GL_NEAREST ? 1 : t->min == GL_LINEAR || !mip ? 2 : (int)(t->min - GL_NEAREST_MIPMAP_NEAREST) + 3;
  rsxTextureFilter(C, (u8)unit, 0, (u8)mn, t->mag == GL_NEAREST ? 1 : 2, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
#define WRAP(w) ((w) == GL_REPEAT && !(lin) ? GCM_TEXTURE_REPEAT : (w) == GL_MIRRORED_REPEAT && !(lin) ? GCM_TEXTURE_MIRRORED_REPEAT : GCM_TEXTURE_CLAMP_TO_EDGE)
  rsxTextureWrapMode(C, (u8)unit, WRAP(t->ws), WRAP(t->wt), GCM_TEXTURE_CLAMP_TO_EDGE, 0, 0, 0);
}

static void flush_prog(void) {
  glc_prog *p = GLC.prog;
  prog *b = p->be;
  int fresh = GLC.dirty & D_PROG;
  if (fresh) rsxLoadVertexProgram(C, b->v, b->vu);
  uint32_t vd = fresh ? ~0u : p->vdirty;
  if (vd) {
    for (int i = 0; i < p->n; ++i) if (vd >> i & 1 && p->u[i].be_v >= 0) rsxLoadVertexProgramParameterBlock(C, (u32)p->u[i].be_v, p->u[i].type == 16 ? 4 : 1, p->u[i].v);
    p->vdirty = 0;
  }
  if (p->fdirty || b->fframe != FRAME) { /* the constants are in the code: each change is a new copy of it */
    uint8_t *m = ring(b->fsize, 128, &b->foff);
    memcpy(m, b->fu, b->fsize);
    rsxProgramConst *cs = rsxFragmentProgramGetConsts(b->f);
    for (int i = 0; i < p->n; ++i) {
      u32 n;
      if (p->u[i].be_f < 0) continue;
      const u32 *at = rsxFragmentProgramGetConstOffsets(b->f, cs + p->u[i].be_f, &n);
      const uint32_t *v = (const uint32_t *)p->u[i].v;
      for (u32 k = 0; k < n; ++k) for (int j = 0; j < 4; ++j) {
        uint32_t x = j < p->u[i].type ? v[j] : 0;
        ((uint32_t *)(m + at[k]))[j] = x << 16 | x >> 16;
      }
    }
    p->fdirty = 0, b->fframe = FRAME;
    rsxLoadFragmentProgramLocation(C, b->f, b->foff, GCM_LOCATION_CELL);
  } else if (fresh) rsxLoadFragmentProgramLocation(C, b->f, b->foff, GCM_LOCATION_CELL);
  if (TEX_STALE) rsxInvalidateTextureCache(C, GCM_INVALIDATE_TEXTURE), TEX_STALE = 0, GLC.dirty |= D_TEX;
  if (GLC.dirty & D_TEX)
    for (int i = 0; i < p->n; ++i) {
      const glc_uni *u = &p->u[i];
      if (u->type > 0 || u->unit < 0) continue;
      int g = (int)u->v[0] & (GLC_UNITS - 1);
      texture(u->unit, glc_texture(u->type ? GLC.cube[g] : GLC.tex[g]));
    }
  GLC.dirty &= ~(uint32_t)(D_PROG | D_TEX);
}

static void array(int i, uint32_t fmt, uint32_t addr) {
  if (ARR[i].fmt == fmt && ARR[i].addr == addr) return;
  ARR[i].fmt = fmt, ARR[i].addr = addr;
  rsxBindVertexArrayAttrib(C, (u8)i, 0, addr & 0x7fffffff, (u8)(fmt >> 8), (u8)(fmt >> 4 & 15), (u8)(fmt & 15), (u8)(addr >> 31));
}
/* the arrays, those in the game's memory copied for this draw: vertices lo to hi - 1, renumbered from 0 when `lo` is taken off */
static void arrays(int lo, int hi) {
  const glc_attr *a = GLC.vao->a;
  uint32_t mask = ((const prog *)GLC.prog->be)->v->program.vertex.inputMask, done = 0;
  for (int i = 0; i < GLC_ATTRS; ++i) {
    if (!(mask >> i & 1) || done >> i & 1) continue;
    if (!a[i].on) { array(i, 2, 0), rsxDrawVertex4f(C, (u8)i, GLC.cur[i]); continue; }
    uint32_t type = a[i].type == GL_FLOAT ? GCM_VERTEX_DATA_TYPE_F32 : a[i].type == GL_UNSIGNED_BYTE ? GCM_VERTEX_DATA_TYPE_U8 : 1, fmt = (uint32_t)a[i].stride << 8 | (uint32_t)a[i].size << 4 | type;
    if (a[i].buf) {
      const glc_buf *b = glc_buffer(a[i].buf);
      if (b && b->mem) array(i, fmt, b->off + (uint32_t)(uintptr_t)a[i].ptr + (uint32_t)(lo * a[i].stride));
      continue;
    }
    const uint8_t *base = a[i].ptr; /* the others in the same struct come along */
    for (int k = i + 1; k < GLC_ATTRS; ++k) if (mask >> k & 1 && a[k].on && !a[k].buf && a[k].stride == a[i].stride && a[k].ptr < base && base - a[k].ptr < a[i].stride) base = a[k].ptr;
    uint32_t off, n = (uint32_t)((hi - lo) * a[i].stride);
    uint8_t *m = ring(n, 16, &off);
    if (!m) return;
    memcpy(m, base + lo * a[i].stride, n);
    for (int k = i; k < GLC_ATTRS; ++k) {
      if (!(mask >> k & 1) || !a[k].on || a[k].buf || a[k].stride != a[i].stride || a[k].ptr < base || a[k].ptr - base >= a[i].stride) continue;
      type = a[k].type == GL_FLOAT ? GCM_VERTEX_DATA_TYPE_F32 : a[k].type == GL_UNSIGNED_BYTE ? GCM_VERTEX_DATA_TYPE_U8 : 1;
      array(k, (uint32_t)a[k].stride << 8 | (uint32_t)a[k].size << 4 | type, (off + (uint32_t)(a[k].ptr - base)) | 1u << 31);
      done |= 1u << k;
    }
  }
}
static int client(void) {
  for (int i = 0; i < GLC_ATTRS; ++i) if (GLC.vao->a[i].on && !GLC.vao->a[i].buf) return 1;
  return 0;
}

void be_draw(GLenum mode, int first, int count, const uint16_t *idx, glc_buf *ebo, uint32_t idx_off) {
  int cl = client();
  if (GLC.dirty & (D_ALL & ~(D_PROG | D_TEX | D_ATTR))) flush_state();
  flush_prog();
  if (!idx && !ebo) {
    if (cl || GLC.dirty & D_ATTR) arrays(cl ? first : 0, first + count);
    GLC.dirty = cl ? D_ATTR : 0;
    rsxDrawVertexArray(C, mode + 1, cl ? 0 : (u32)first, (u32)count);
    return;
  }
  if (cl) {
    const uint16_t *p = idx ? idx : (const uint16_t *)((const uint8_t *)ebo->mem + idx_off);
    int hi = 0;
    for (int i = 0; i < count; ++i) if (p[i] > hi) hi = p[i];
    arrays(0, hi + 1);
  } else if (GLC.dirty & D_ATTR) arrays(0, 0);
  GLC.dirty = cl ? D_ATTR : 0;
  /* A real RSX lets a new texture overtake the draws before it: the city wore its neighbours' textures (RPCS3 draws in step and never shows it).
   * rsxDrawVertexArray sends the pipeline three invalidates, rsxDrawIndexArray one: the rest are sent here */
  rsxInvalidateVertexCache(C);
  if (idx) {
    uint32_t off;
    uint8_t *m = ring((uint32_t)count * 2, 16, &off);
    if (!m) return;
    memcpy(m, idx, (size_t)count * 2);
    rsxDrawIndexArray(C, (u8)(mode + 1), off, (u32)count, GCM_INDEX_TYPE_16B, GCM_LOCATION_CELL);
  } else rsxDrawIndexArray(C, (u8)(mode + 1), (ebo->off & ~IN_MAIN) + idx_off, (u32)count, GCM_INDEX_TYPE_16B, ebo->off & IN_MAIN ? GCM_LOCATION_CELL : GCM_LOCATION_RSX);
}

static uint32_t u8f(float v) { return (uint32_t)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255.0f + 0.5f); }
void be_clear(GLbitfield m) {
  if (GLC.dirty & (D_ALL & ~(D_PROG | D_TEX | D_ATTR))) flush_state();
  u32 k = 0;
  if (m & GL_COLOR_BUFFER_BIT) k |= (GLC.cmask[0] ? GCM_CLEAR_R : 0) | (GLC.cmask[1] ? GCM_CLEAR_G : 0) | (GLC.cmask[2] ? GCM_CLEAR_B : 0) | (GLC.cmask[3] ? GCM_CLEAR_A : 0);
  if (has_depth()) k |= (m & GL_DEPTH_BUFFER_BIT && GLC.zmask ? GCM_CLEAR_Z : 0) | (m & GL_STENCIL_BUFFER_BIT ? GCM_CLEAR_S : 0);
  rsxSetClearColor(C, u8f(GLC.clear[3]) << 24 | u8f(GLC.clear[0]) << 16 | u8f(GLC.clear[1]) << 8 | u8f(GLC.clear[2]));
  rsxSetClearDepthStencil(C, 0xffffff00);
  if (k) rsxClearSurface(C, k);
}
void be_tex_copy(glc_tex *t, int dx, int dy, int x, int y, int w, int h) {
  const glc_tex *z, *s = target(&z);
  if (!t->rt || !s || !s->be.mem) return;
  if (x < 0) w += x, dx -= x, x = 0;
  if (y < 0) h += y, dy -= y, y = 0;
  if (x + w > s->w) w = s->w - x;
  if (y + h > s->h) h = s->h - y;
  if (dx + w > t->w) w = t->w - dx;
  if (dy + h > t->h) h = t->h - dy;
  if (w < 1 || h < 1) return;
  rsxSetTransferImage(C, GCM_TRANSFER_LOCAL_TO_LOCAL, t->be.off, t->be.pitch, (u32)dx, (u32)dy, s->be.off, s->be.pitch, (u32)x, (u32)y, (u32)w, (u32)h, 4);
  TEX_STALE = 1;
}
void be_read(int x, int y, int w, int h, uint8_t *o) {
  const glc_tex *z, *s = target(&z);
  if (!s || !s->be.mem) return;
  uint32_t off;
  const uint8_t *m = ring(s->be.size, 128, &off); /* (the RSX copies it out: the CPU reads its memory slowly, and RPCS3 keeps the picture on the host) */
  if (!m) return;
  rsxSetTransferImage(C, GCM_TRANSFER_LOCAL_TO_MAIN, off, s->be.pitch, 0, 0, s->be.off, s->be.pitch, 0, 0, (u32)s->w, (u32)s->h, 4);
  be_finish();
  for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i, o += 4) {
    int in = x + i >= 0 && x + i < s->w && y + j >= 0 && y + j < s->h;
    uint32_t v = in ? *(const uint32_t *)(m + (uint32_t)(y + j) * s->be.pitch + (uint32_t)(x + i) * 4) : 0;
    o[0] = (uint8_t)(v >> 16), o[1] = (uint8_t)(v >> 8), o[2] = (uint8_t)v, o[3] = (uint8_t)(v >> 24);
  }
}

/* ---- the screen ---- */
extern const uint8_t BLIT_V[], BLIT_F[];
static uint32_t BLIT_OFF;

static void frame_state(void) { /* what no GL call sets, and nothing kept from the frame before */
  rsxInvalidateVertexCache(C);
  rsxSetShadeModel(C, GCM_SHADE_MODEL_SMOOTH);
  rsxSetZMinMaxControl(C, 0, 1, 1);
  rsxSetDitherEnable(C, 0);
  for (int i = 0; i < 16; ++i) ARR[i].fmt = ~0u, UNIT[i].id = ~0u;
  for (int i = 0; i < 16; ++i) array(i, 2, 0);
  TEX_STALE = 1, GLC.dirty = D_ALL;
}

int glc_create(int w, int h) {
  IO = memalign(1u << 20, IO_BYTES);
  s32 e = IO ? rsxInit(&C, CMD_BYTES, IO_BYTES, IO) : -1;
  if (e) { fprintf(stderr, "rsxInit %08x (io %p)\n", (unsigned)e, IO); return -1; }
  rsxAddressToOffset(IO, &IO_OFF);
  MAIN_MEM = memalign(1u << 20, MAIN_BYTES);
  if (!MAIN_MEM || (e = gcmMapMainMemory(MAIN_MEM, MAIN_BYTES, &MAIN_OFF)) || !heapInit(&MAIN, MAIN_MEM, MAIN_BYTES)) fprintf(stderr, "main memory not mapped: %08x\n", (unsigned)e), MAIN_MEM = NULL;
  static const u32 ids[] = { VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_1080, VIDEO_RESOLUTION_480, VIDEO_RESOLUTION_576 };
  videoResolution r = { 0, 0 };
  int id = -1;
  for (int i = 0; i < 4 && id < 0; ++i)
    if (videoGetResolutionAvailability(VIDEO_PRIMARY, ids[i], VIDEO_ASPECT_AUTO, 0) == 1 && !videoGetResolution(ids[i], &r)) id = (int)ids[i];
  fprintf(stderr, "video mode %d: %d x %d\n", id, r.width, r.height);
  if (id < 0) return -1;
  videoConfiguration v;
  memset(&v, 0, sizeof v);
  v.resolution = (u8)id, v.format = VIDEO_BUFFER_FORMAT_XRGB, v.aspect = VIDEO_ASPECT_AUTO, v.pitch = (u32)r.width * 4;
  if ((e = videoConfigure(VIDEO_PRIMARY, &v, NULL, 0))) { fprintf(stderr, "videoConfigure %08x\n", (unsigned)e); return -1; }
  gcmSetFlipMode(GCM_FLIP_VSYNC);
  DISP_W = r.width, DISP_H = r.height, DISP_PITCH = (u32)r.width * 4;
  for (int i = 0; i < 2; ++i) {
    void *m = vram(DISP_PITCH * (u32)DISP_H, 128, &DISP[i]);
    if (!m) return -1;
    memset(m, 0, DISP_PITCH * (u32)DISP_H);
    gcmSetDisplayBuffer((u8)i, DISP[i], DISP_PITCH, (u32)DISP_W, (u32)DISP_H);
  }
  gcmResetFlipStatus();
  SCR.w = w, SCR.h = h, SCR.rt = 1, SCR.levels = 1, SCR.fmt = GL_RGBA, SCR.type = GL_UNSIGNED_BYTE, SCR.min = SCR.mag = GL_LINEAR, SCR.id = ~1u;
  be_tex_alloc(&SCR);
  SCRZ.w = w, SCRZ.h = h, be_depth_alloc(&SCRZ);
  NONE = SCR, NONE.w = NONE.h = 1, NONE.id = ~2u, be_tex_alloc(&NONE);
  if (!SCR.be.mem || !SCRZ.be.mem || !NONE.be.mem) { fprintf(stderr, "no video memory\n"); return -1; }
  *(uint32_t *)NONE.be.mem = 0xff000000;
  void *fu;
  u32 n;
  rsxFragmentProgramGetUCode((const void *)BLIT_F, &fu, &n);
  void *m = vram(n, 128, &BLIT_OFF);
  memcpy(m, fu, n);
  *label() = 0;
  RING_AT = CMD_BYTES, RING_END = CMD_BYTES + RING;
  frame_state();
  return 0;
}

void glc_present(void) {
  void *vu;
  u32 n;
  uint32_t off;
  static const float quad[] = { -1, -1, 0, 0, 1, -1, 1, 0, -1, 1, 0, 1, 1, 1, 1, 1 };
  surface(DISP[CUR], DISP_PITCH, NULL, DISP_W, DISP_H);
  viewport(0, 0, DISP_W, DISP_H, 1);
  rsxSetScissor(C, 0, 0, (u16)DISP_W, (u16)DISP_H);
  rsxSetBlendEnable(C, 0), rsxSetDepthTestEnable(C, 0), rsxSetDepthWriteEnable(C, 0), rsxSetCullFaceEnable(C, 0), rsxSetStencilTestEnable(C, 0);
  rsxSetColorMask(C, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
  rsxVertexProgramGetUCode((const void *)BLIT_V, &vu, &n);
  rsxLoadVertexProgram(C, (const void *)BLIT_V, vu);
  rsxLoadFragmentProgramLocation(C, (const void *)BLIT_F, BLIT_OFF, GCM_LOCATION_RSX);
  rsxInvalidateTextureCache(C, GCM_INVALIDATE_TEXTURE);
  texture(0, &SCR);
  for (int i = 1; i < 16; ++i) array(i, 2, 0);
  memcpy(ring(sizeof quad, 16, &off), quad, sizeof quad);
  array(0, 16 << 8 | 4 << 4 | GCM_VERTEX_DATA_TYPE_F32, off | 1u << 31);
  rsxDrawVertexArray(C, GCM_TYPE_TRIANGLE_STRIP, 0, 4);
  rsxSetWriteBackendLabel(C, LABEL, FRAME);
  gcmSetFlip(C, (u8)CUR);
  rsxFlushBuffer(C);
  gcmSetWaitFlip(C);
  CUR ^= 1;
  while ((int32_t)(*label() - (FRAME - 1)) < 0) usleep(50); /* the ring half about to be used is the last frame but one's */
  ++FRAME;
  RING_AT = CMD_BYTES + (FRAME & 1 ? 0 : RING), RING_END = RING_AT + RING;
  reap(0);
  frame_state();
}
void *glc_shot(int *w, int *h) {
  uint8_t *p = malloc((size_t)SCR.w * (size_t)SCR.h * 4);
  if (!p) return NULL;
  glc_fbo *f = GLC.fbo;
  GLC.fbo = NULL, be_read(0, 0, *w = SCR.w, *h = SCR.h, p), GLC.fbo = f;
  return p;
}
uint32_t glc_mem_free(void) { return 313u * 1048576u - GLC.n.tex_bytes - GLC.n.buf_bytes; }
