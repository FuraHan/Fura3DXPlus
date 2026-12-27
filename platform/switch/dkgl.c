/* dkgl.c: Nintendo Switch native deko3d (Maxwell GPU) implementation of Fura3DXPlus's GLES2 subset. */
#include "dkgl.h"

#include <deko3d.h>
#include <switch.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FB_N 2
#define MAX_TEX 16384
#define MAX_SAMPLERS 256
#define MAX_BUF 16384
#define MAX_VAO 2048
#define MAX_FBO 64
#define MAX_RBO 64
#define MAX_PROG 128
#define MAX_UNIF 64
#define MAX_ATTR 16
#define MAX_TEX_UNITS 8

#define CMD_MEM_SZ (2 * 1024 * 1024)
#define UBO_MEM_SZ (4 * 1024 * 1024)
#define VTX_MEM_SZ (24 * 1024 * 1024)
#define CODE_MEM_SZ (2 * 1024 * 1024)

#define BUF_SLAB_SZ (16 * 1024 * 1024)
#define BUF_MAX_SLABS 32
#define IMG_SLAB_SZ (32 * 1024 * 1024)
#define IMG_MAX_SLABS 48
#define MAX_FREE_BLKS 16384

#define ALIGN_UP(x, a) (((x) + ((a) - 1)) & ~((a) - 1))

#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_DRAW_FRAMEBUFFER
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef GL_DEPTH24_STENCIL8_OES
#define GL_DEPTH24_STENCIL8_OES 0x88F0
#endif
#ifndef GL_MAX_SAMPLES
#define GL_MAX_SAMPLES 0x8D57
#endif

/* Standard DKSH binary header emitted by devkitPro uam */
typedef struct {
  uint32_t magic;
  uint32_t header_sz;
  uint32_t control_sz;
  uint32_t code_sz;
  uint32_t programs_off;
  uint32_t num_programs;
} dksh_hdr;

typedef struct {
  int slab;
  uint32_t off, sz;
} free_blk;

typedef struct {
  DkMemBlock mem;
  uint8_t *cpu;
  DkGpuAddr gpu;
  uint32_t used, cap;
} mem_slab;

typedef struct {
  int alive;
  int slab;
  uint32_t off, size, cap;
  DkGpuAddr gpu;
  uint8_t *cpu;
} dk_buf;

typedef struct {
  int alive; /* 0 = free, 1 = active, 2 = retiring (waiting for GPU fence) */
  int has_image;
  int is_cube;
  int is_rt;
  int w, h, mips;
  int slab;
  uint32_t off, sz;
  DkImageFormat fmt;
  DkImage img;
  DkImageView view;
  uint16_t samp_id;
  int samp_dirty;
  int desc_dirty;
  GLenum min_f, mag_f, wrap_s, wrap_t;
  float aniso;
} dk_tex;

typedef struct {
  GLenum min_f, mag_f, wrap_s, wrap_t;
  uint8_t aniso_q;
} dk_samp_key;

typedef struct {
  int alive;
  int has_image;
  int w, h;
  int slab;
  uint32_t off, sz;
  DkImageFormat fmt;
  DkImage img;
  DkImageView view;
} dk_rbo;

typedef struct {
  int alive;
  GLuint color_tex;
  GLuint color_rbo;
  GLuint depth_rbo;
  GLuint stencil_rbo;
} dk_fbo;

typedef struct {
  int enabled;
  GLint size;
  GLenum type;
  GLboolean norm;
  GLsizei stride;
  const void *ptr;
  GLuint buf;
} dk_attr;

typedef struct {
  int alive;
  GLuint elem_buf;
  dk_attr a[MAX_ATTR];
} dk_vao;

typedef struct {
  char name[48];
  int code; /* 1..6 UBO types, 7 sampler2D, 8 samplerCube */
  int off;  /* UBO byte offset, or sampler binding (1..6) */
} dk_unif;

typedef struct {
  int alive;
  uint64_t key;
  DkShader vs, fs;
  int ubo_sz;
  uint32_t input_mask;
  int n_unif;
  dk_unif unif[MAX_UNIF];
  uint8_t ubo[512];
  int ubo_dirty;
  int samp_unit[16]; /* binding -> GL texture unit */
  int n_samp;
  int samp_bind[16];
} dk_prog;

/* Dirty flags */
enum {
  DIRTY_RT       = 1u << 0,
  DIRTY_RAST     = 1u << 1,
  DIRTY_DS       = 1u << 2,
  DIRTY_COLOR    = 1u << 3,
  DIRTY_BLEND    = 1u << 4,
  DIRTY_VP       = 1u << 5,
  DIRTY_SCISSOR  = 1u << 6,
  DIRTY_STENCIL  = 1u << 7,
  DIRTY_PROG     = 1u << 8,
  DIRTY_ALL      = 0x1FFu
};

static struct {
  int ready;
  int win_w, win_h;
  DkDevice dev;
  DkQueue queue;
  DkSwapchain swapchain;
  int swap_slot;
  int slot;

  /* Swapchain & default depth images */
  DkMemBlock fb_mem;
  DkImage fb_img[FB_N];
  DkImageView fb_view[FB_N];
  DkMemBlock ds_mem;
  DkImage ds_img;
  DkImageView ds_view;

  /* Per-frame rings & fences */
  DkCmdBuf cmdbuf;
  DkMemBlock cmd_mem[FB_N];
  DkMemBlock cmd_extra[16];
  int n_cmd_extra;
  /* a submitted frame's extra command blocks, freed only once its fence says the GPU is done with them
   * (freeing them at the next frame's start, while the GPU still read them, faulted a frame with big uploads) */
  DkMemBlock cmd_retired[FB_N][16];
  int n_cmd_retired[FB_N];
  DkMemBlock ubo_mem[FB_N];
  uint8_t *ubo_cpu[FB_N];
  DkGpuAddr ubo_gpu[FB_N];
  uint32_t ubo_used;
  DkMemBlock vtx_mem[FB_N];
  uint8_t *vtx_cpu[FB_N];
  DkGpuAddr vtx_gpu[FB_N];
  uint32_t vtx_used;
  DkFence fence[FB_N];
  int fence_armed[FB_N];

  /* Shader code block */
  DkMemBlock code_mem;
  uint8_t *code_cpu;
  uint32_t code_used;

  /* Descriptor heaps (MAX_TEX images, MAX_SAMPLERS deduplicated immutable samplers) */
  DkMemBlock desc_mem;
  DkImageDescriptor *img_desc;
  DkSamplerDescriptor *samp_desc;
  DkGpuAddr img_desc_gpu;
  DkGpuAddr samp_desc_gpu;
  dk_samp_key samplers[MAX_SAMPLERS];
  int n_samplers;
  int desc_dirty;

  /* Resource slabs + coalescing free-lists & 2-frame deferred frees */
  mem_slab buf_slabs[BUF_MAX_SLABS];
  int n_buf_slabs;
  free_blk buf_free[MAX_FREE_BLKS];
  int n_buf_free;
  free_blk buf_defer[FB_N][MAX_FREE_BLKS];
  int n_buf_defer[FB_N];

  mem_slab img_slabs[IMG_MAX_SLABS];
  int n_img_slabs;
  free_blk img_free[MAX_FREE_BLKS];
  int n_img_free;
  free_blk img_defer[FB_N][MAX_FREE_BLKS];
  int n_img_defer[FB_N];
  GLuint tex_defer[FB_N][MAX_FREE_BLKS];
  int n_tex_defer[FB_N];
  int tex_next_id;

  /* GL objects (1-based IDs; 0 = default/none) */
  dk_buf bufs[MAX_BUF];
  dk_tex texs[MAX_TEX];
  dk_rbo rbos[MAX_RBO];
  dk_fbo fbos[MAX_FBO];
  dk_vao vaos[MAX_VAO];
  dk_prog progs[MAX_PROG];

  /* Fallback 1x1 white texture at ID 0 */
  int has_white;

  /* GL pipeline state */
  uint32_t dirty;
  GLuint cur_prog;
  GLuint cur_vao;
  GLuint cur_arr_buf;
  GLuint cur_fbo, cur_read_fbo;
  GLuint cur_rbo;
  int active_unit;
  GLuint tex_2d[MAX_TEX_UNITS];
  GLuint tex_cube[MAX_TEX_UNITS];
  int unpack_align;

  float clear_rgba[4];
  int vp_x, vp_y, vp_w, vp_h;
  int sc_on, sc_x, sc_y, sc_w, sc_h;
  int depth_test, depth_mask;
  GLenum depth_func;
  int cull_on;
  GLenum cull_face, front_face;
  int blend_on;
  GLenum blend_eq, blend_src, blend_dst;
  uint32_t color_mask;
  int stencil_on;
  GLenum stencil_func, stencil_sfail, stencil_dpfail, stencil_dppass;
  GLint stencil_ref;
  GLuint stencil_rmask, stencil_wmask;
  float attr_const[MAX_ATTR][4];

  /* Cached bound shader to avoid redundant binds */
  GLuint bound_prog;
  int bound_fbo;
} D;

static uint64_t prog_key(const char *vs, const char *fs, const char **attribs, int n_attribs) {
  uint64_t h = 0xcbf29ce484222325ULL;
  for (const unsigned char *p = (const unsigned char *)vs; *p; ++p) h = (h ^ *p) * 0x100000001b3ULL;
  h = (h ^ 0u) * 0x100000001b3ULL;
  for (const unsigned char *p = (const unsigned char *)fs; *p; ++p) h = (h ^ *p) * 0x100000001b3ULL;
  h = (h ^ 0u) * 0x100000001b3ULL;
  for (int i = 0; i < n_attribs; ++i) {
    if (i) h = (h ^ (unsigned char)' ') * 0x100000001b3ULL;
    for (const unsigned char *p = (const unsigned char *)attribs[i]; *p; ++p) h = (h ^ *p) * 0x100000001b3ULL;
  }
  return h;
}

static void cmdbuf_add_mem_cb(void *user, DkCmdBuf cmdbuf, size_t minReqSize) {
  (void)user;
  size_t sz = ALIGN_UP(minReqSize < CMD_MEM_SZ ? CMD_MEM_SZ : minReqSize, DK_MEMBLOCK_ALIGNMENT);
  if (D.n_cmd_extra >= 16) {
    fprintf(stderr, "dkgl: cmdbuf overflow\n");
    fflush(stderr);
    return;
  }
  DkMemBlockMaker mm;
  dkMemBlockMakerDefaults(&mm, D.dev, sz);
  mm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
  DkMemBlock mb = dkMemBlockCreate(&mm);
  D.cmd_extra[D.n_cmd_extra++] = mb;
  dkCmdBufAddMemory(cmdbuf, mb, 0, sz);
}

static void free_list_add(free_blk *list, int *n, int slab, uint32_t off, uint32_t sz) {
  if (sz == 0 || slab < 0) return;
  /* Coalesce with any adjacent block in the same slab */
  for (int i = 0; i < *n; ++i) {
    if (list[i].slab != slab) continue;
    if (list[i].off + list[i].sz == off) {
      list[i].sz += sz;
      /* Check if this now touches another block after it */
      for (int j = 0; j < *n; ++j) {
        if (j != i && list[j].slab == slab && list[i].off + list[i].sz == list[j].off) {
          list[i].sz += list[j].sz;
          list[j] = list[--(*n)];
          break;
        }
      }
      return;
    }
    if (off + sz == list[i].off) {
      list[i].off = off;
      list[i].sz += sz;
      for (int j = 0; j < *n; ++j) {
        if (j != i && list[j].slab == slab && list[j].off + list[j].sz == list[i].off) {
          list[j].sz += list[i].sz;
          list[i] = list[--(*n)];
          break;
        }
      }
      return;
    }
  }
  if (*n < MAX_FREE_BLKS) {
    list[*n].slab = slab;
    list[*n].off = off;
    list[*n].sz = sz;
    (*n)++;
  }
}

static int free_list_take(free_blk *list, int *n, uint32_t sz, uint32_t align, int *slab_out, uint32_t *off_out) {
  int best = -1;
  uint32_t best_waste = 0xFFFFFFFFu;
  uint32_t best_off = 0;
  for (int i = 0; i < *n; ++i) {
    uint32_t aoff = ALIGN_UP(list[i].off, align);
    uint32_t end = list[i].off + list[i].sz;
    if (aoff >= list[i].off && aoff + sz <= end) {
      uint32_t waste = list[i].sz - sz;
      if (waste < best_waste) {
        best = i;
        best_waste = waste;
        best_off = aoff;
        if (waste == 0) break;
      }
    }
  }
  if (best < 0) return 0;
  free_blk b = list[best];
  list[best] = list[--(*n)];
  uint32_t head = best_off - b.off;
  uint32_t tail = (b.off + b.sz) - (best_off + sz);
  if (head >= 4096) free_list_add(list, n, b.slab, b.off, head);
  if (tail >= 4096) free_list_add(list, n, b.slab, best_off + sz, tail);
  *slab_out = b.slab;
  *off_out = best_off;
  return 1;
}

static void defer_img_free(int slab, uint32_t off, uint32_t sz) {
  if (sz == 0 || slab < 0) return;
  int s = D.slot;
  if (D.n_img_defer[s] < MAX_FREE_BLKS) {
    D.img_defer[s][D.n_img_defer[s]++] = (free_blk){ slab, off, sz };
  }
}

static void defer_buf_free(int slab, uint32_t off, uint32_t sz) {
  if (sz == 0 || slab < 0) return;
  int s = D.slot;
  if (D.n_buf_defer[s] < MAX_FREE_BLKS) {
    D.buf_defer[s][D.n_buf_defer[s]++] = (free_blk){ slab, off, sz };
  }
}

static void drain_defer_slot(int s) {
  for (int i = 0; i < D.n_img_defer[s]; ++i)
    free_list_add(D.img_free, &D.n_img_free, D.img_defer[s][i].slab, D.img_defer[s][i].off, D.img_defer[s][i].sz);
  D.n_img_defer[s] = 0;
  for (int i = 0; i < D.n_buf_defer[s]; ++i)
    free_list_add(D.buf_free, &D.n_buf_free, D.buf_defer[s][i].slab, D.buf_defer[s][i].off, D.buf_defer[s][i].sz);
  D.n_buf_defer[s] = 0;
  for (int i = 0; i < D.n_tex_defer[s]; ++i) {
    GLuint tid = D.tex_defer[s][i];
    if (tid && tid < MAX_TEX && D.texs[tid].alive == 2) D.texs[tid].alive = 0;
  }
  D.n_tex_defer[s] = 0;
}

/* LEAN BARRIERS (docs/dev/OPTIMIZATION.md): R2, the upload barriers, always on since the big-map hang; R1, the copy
 * barriers, off by default (dkgl_set_lean_barriers, from a lean_barriers.txt beside the .nro).
 *  - texture uploads mark one pending barrier, flushed once before the next draw, blit, copy, mipmap or read-back,
 *    instead of a full GPU drain after every upload (a big DLC map uploads thousands of textures);
 *  - glCopyTexSubImage2D (every frame: the reflections, the side strips) waits only for the fragments before the blit
 *    and only for the primitives after it, instead of two full drains. */
static int lean_barriers, upload_pending;
void dkgl_set_lean_barriers(int on) { lean_barriers = on != 0; }
/* R2 is always on: a full drain + L2 flush after every upload (each mip level of each texture) put about 1250 of them
 * in one command list when a big test map streamed 156 textures in a frame, and the GPU hung till the system closed the
 * game (no deko3d error). The uploads write different images, so one barrier before their first use is enough. */
static void upload_barrier(void) { upload_pending = 1; }
static void flush_uploads(void) {
  if (!upload_pending) return;
  upload_pending = 0;
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors | DkInvalidateFlags_L2Cache);
}

static void flush_midframe(void) {
  if (!D.ready) return;
  DkCmdList list = dkCmdBufFinishList(D.cmdbuf);
  dkQueueSubmitCommands(D.queue, list);
  dkQueueWaitIdle(D.queue);
  for (int s = 0; s < FB_N; ++s) drain_defer_slot(s);
  for (int i = 0; i < D.n_cmd_extra; ++i) dkMemBlockDestroy(D.cmd_extra[i]);
  D.n_cmd_extra = 0;
  for (int s = 0; s < FB_N; ++s) {
    for (int i = 0; i < D.n_cmd_retired[s]; ++i) dkMemBlockDestroy(D.cmd_retired[s][i]);
    D.n_cmd_retired[s] = 0;
  }
  dkCmdBufClear(D.cmdbuf);
  dkCmdBufAddMemory(D.cmdbuf, D.cmd_mem[D.slot], 0, CMD_MEM_SZ);
  D.ubo_used = 0;
  D.vtx_used = 0;
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_None, DkInvalidateFlags_L2Cache | DkInvalidateFlags_Descriptors | DkInvalidateFlags_Image);
  dkCmdBufBindImageDescriptorSet(D.cmdbuf, D.img_desc_gpu, MAX_TEX);
  dkCmdBufBindSamplerDescriptorSet(D.cmdbuf, D.samp_desc_gpu, MAX_SAMPLERS);
  D.bound_prog = 0;
  D.bound_fbo = -1;
  D.dirty = DIRTY_ALL;
}

static uint32_t vtx_alloc(uint32_t sz, uint32_t align, uint8_t **cpu_out, DkGpuAddr *gpu_out) {
  uint32_t off = ALIGN_UP(D.vtx_used, align);
  if (off + sz > VTX_MEM_SZ) {
    flush_midframe();
    off = 0;
  }
  if (sz > VTX_MEM_SZ) { fprintf(stderr, "dkgl: an upload of %u bytes is past the %u-byte staging ring\n", sz, (unsigned)VTX_MEM_SZ); fflush(stderr); }
  D.vtx_used = off + sz;
  *cpu_out = D.vtx_cpu[D.slot] + off;
  *gpu_out = D.vtx_gpu[D.slot] + off;
  return off;
}

static uint32_t ubo_alloc(uint32_t sz, uint8_t **cpu_out, DkGpuAddr *gpu_out) {
  uint32_t asz = ALIGN_UP(sz, DK_UNIFORM_BUF_ALIGNMENT);
  uint32_t off = ALIGN_UP(D.ubo_used, DK_UNIFORM_BUF_ALIGNMENT);
  if (off + asz > UBO_MEM_SZ) {
    flush_midframe();
    off = 0;
  }
  D.ubo_used = off + asz;
  *cpu_out = D.ubo_cpu[D.slot] + off;
  *gpu_out = D.ubo_gpu[D.slot] + off;
  return asz;
}

static int buf_slab_alloc(uint32_t sz, uint32_t align, int *slab_out, uint32_t *off_out) {
  if (free_list_take(D.buf_free, &D.n_buf_free, sz, align, slab_out, off_out)) return 0;
  for (int i = 0; i < D.n_buf_slabs; ++i) {
    uint32_t off = ALIGN_UP(D.buf_slabs[i].used, align);
    if (off + sz <= D.buf_slabs[i].cap) {
      D.buf_slabs[i].used = off + sz;
      *slab_out = i;
      *off_out = off;
      return 0;
    }
  }
  /* Reclaim any pending deleted buffers before allocating a new slab */
  int pending = 0;
  for (int s = 0; s < FB_N; ++s) pending += D.n_buf_defer[s];
  if (pending > 0) {
    flush_midframe();
    if (free_list_take(D.buf_free, &D.n_buf_free, sz, align, slab_out, off_out)) return 0;
  }
  if (D.n_buf_slabs >= BUF_MAX_SLABS) return -1;
  uint32_t cap = ALIGN_UP(sz > BUF_SLAB_SZ ? sz : BUF_SLAB_SZ, DK_MEMBLOCK_ALIGNMENT);
  DkMemBlockMaker mm;
  dkMemBlockMakerDefaults(&mm, D.dev, cap);
  mm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
  mem_slab *s = &D.buf_slabs[D.n_buf_slabs];
  s->mem = dkMemBlockCreate(&mm);
  if (!s->mem) return -1;
  s->cpu = (uint8_t *)dkMemBlockGetCpuAddr(s->mem);
  s->gpu = dkMemBlockGetGpuAddr(s->mem);
  s->used = sz;
  s->cap = cap;
  *slab_out = D.n_buf_slabs++;
  *off_out = 0;
  return 0;
}

static int img_slab_alloc(uint32_t sz, uint32_t align, int *slab_out, DkMemBlock *mem_out, uint32_t *off_out) {
  if (align < DK_IMAGE_LINEAR_STRIDE_ALIGNMENT) align = DK_IMAGE_LINEAR_STRIDE_ALIGNMENT;
  int sl = -1;
  if (free_list_take(D.img_free, &D.n_img_free, sz, align, &sl, off_out)) {
    if (slab_out) *slab_out = sl;
    *mem_out = D.img_slabs[sl].mem;
    return 0;
  }
  for (int i = 0; i < D.n_img_slabs; ++i) {
    uint32_t off = ALIGN_UP(D.img_slabs[i].used, align);
    if (off + sz <= D.img_slabs[i].cap) {
      D.img_slabs[i].used = off + sz;
      if (slab_out) *slab_out = i;
      *mem_out = D.img_slabs[i].mem;
      *off_out = off;
      return 0;
    }
  }
  /* Reclaim pending deleted textures (e.g. track switch in Story mode) before allocating another 32 MB slab */
  int pending = 0;
  for (int s = 0; s < FB_N; ++s) pending += D.n_img_defer[s];
  if (pending > 0) {
    flush_midframe();
    if (free_list_take(D.img_free, &D.n_img_free, sz, align, &sl, off_out)) {
      if (slab_out) *slab_out = sl;
      *mem_out = D.img_slabs[sl].mem;
      return 0;
    }
  }
  if (D.n_img_slabs >= IMG_MAX_SLABS) return -1;
  uint32_t cap = ALIGN_UP(sz > IMG_SLAB_SZ ? sz : IMG_SLAB_SZ, DK_MEMBLOCK_ALIGNMENT);
  DkMemBlockMaker mm;
  dkMemBlockMakerDefaults(&mm, D.dev, cap);
  mm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
  mem_slab *s = &D.img_slabs[D.n_img_slabs];
  s->mem = dkMemBlockCreate(&mm);
  if (!s->mem) return -1;
  s->cpu = NULL;
  s->gpu = dkMemBlockGetGpuAddr(s->mem);
  s->used = sz;
  s->cap = cap;
  sl = D.n_img_slabs++;
  if (slab_out) *slab_out = sl;
  *mem_out = s->mem;
  *off_out = 0;
  return 0;
}

static DkWrapMode gl_wrap(GLenum w) {
  if (w == GL_CLAMP_TO_EDGE) return DkWrapMode_ClampToEdge;
  if (w == GL_MIRRORED_REPEAT) return DkWrapMode_MirroredRepeat;
  return DkWrapMode_Repeat;
}

static uint16_t sampler_intern(GLenum min_f, GLenum mag_f, GLenum wrap_s, GLenum wrap_t, float aniso) {
  int aq = aniso <= 1.0f ? 1 : (aniso >= 16.0f ? 16 : (int)(aniso + 0.5f));
  for (int i = 0; i < D.n_samplers; ++i) {
    const dk_samp_key *k = &D.samplers[i];
    if (k->min_f == min_f && k->mag_f == mag_f && k->wrap_s == wrap_s && k->wrap_t == wrap_t && k->aniso_q == (uint8_t)aq)
      return (uint16_t)i;
  }
  if (D.n_samplers >= MAX_SAMPLERS) return 0;
  int idx = D.n_samplers++;
  D.samplers[idx] = (dk_samp_key){ min_f, mag_f, wrap_s, wrap_t, (uint8_t)aq };
  DkSampler s;
  dkSamplerDefaults(&s);
  s.magFilter = (mag_f == GL_NEAREST) ? DkFilter_Nearest : DkFilter_Linear;
  switch (min_f) {
    case GL_NEAREST:                s.minFilter = DkFilter_Nearest; s.mipFilter = DkMipFilter_None;    break;
    case GL_LINEAR:                 s.minFilter = DkFilter_Linear;  s.mipFilter = DkMipFilter_None;    break;
    case GL_NEAREST_MIPMAP_NEAREST: s.minFilter = DkFilter_Nearest; s.mipFilter = DkMipFilter_Nearest; break;
    case GL_LINEAR_MIPMAP_NEAREST:  s.minFilter = DkFilter_Linear;  s.mipFilter = DkMipFilter_Nearest; break;
    case GL_NEAREST_MIPMAP_LINEAR:  s.minFilter = DkFilter_Nearest; s.mipFilter = DkMipFilter_Linear;  break;
    default:                        s.minFilter = DkFilter_Linear;  s.mipFilter = DkMipFilter_Linear;  break;
  }
  s.wrapMode[0] = gl_wrap(wrap_s);
  s.wrapMode[1] = gl_wrap(wrap_t);
  s.wrapMode[2] = gl_wrap(wrap_t);
  if (aq > 1) s.maxAnisotropy = (float)aq;
  dkSamplerDescriptorInitialize(&D.samp_desc[idx], &s);
  D.desc_dirty = 1;
  return (uint16_t)idx;
}

static void tex_update_sampler(GLuint id) {
  dk_tex *t = &D.texs[id];
  t->samp_id = sampler_intern(t->min_f, t->mag_f, t->wrap_s, t->wrap_t, t->aniso);
  t->samp_dirty = 0;
}

static void tex_init_defaults(GLuint id) {
  dk_tex *t = &D.texs[id];
  memset(t, 0, sizeof *t);
  t->alive = 1;
  t->min_f = GL_NEAREST_MIPMAP_LINEAR;
  t->mag_f = GL_LINEAR;
  t->wrap_s = GL_REPEAT;
  t->wrap_t = GL_REPEAT;
  t->aniso = 1.0f;
  t->samp_dirty = 1;
}

static void make_white_tex(void) {
  if (D.has_white) return;
  tex_init_defaults(0);
  D.texs[0].min_f = GL_NEAREST;
  D.texs[0].mag_f = GL_NEAREST;
  D.texs[0].wrap_s = GL_CLAMP_TO_EDGE;
  D.texs[0].wrap_t = GL_CLAMP_TO_EDGE;
  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, D.dev);
  lm.type = DkImageType_2D;
  lm.format = DkImageFormat_RGBA8_Unorm;
  lm.dimensions[0] = 1;
  lm.dimensions[1] = 1;
  lm.mipLevels = 1;
  DkImageLayout lay;
  dkImageLayoutInitialize(&lay, &lm);
  DkMemBlock mb;
  int sl = -1;
  uint32_t off;
  uint32_t isz = (uint32_t)dkImageLayoutGetSize(&lay);
  if (img_slab_alloc(isz, dkImageLayoutGetAlignment(&lay), &sl, &mb, &off) != 0) return;
  dkImageInitialize(&D.texs[0].img, &lay, mb, off);
  dkImageViewDefaults(&D.texs[0].view, &D.texs[0].img);
  D.texs[0].has_image = 1;
  D.texs[0].slab = sl; D.texs[0].off = off; D.texs[0].sz = isz;
  D.texs[0].w = D.texs[0].h = D.texs[0].mips = 1;
  D.texs[0].fmt = DkImageFormat_RGBA8_Unorm;
  uint8_t *cpu; DkGpuAddr gpu;
  vtx_alloc(4, 16, &cpu, &gpu);
  cpu[0] = cpu[1] = cpu[2] = cpu[3] = 255;
  DkCopyBuf cb = { gpu, 0, 0 };
  DkImageRect rc = { 0, 0, 0, 1, 1, 1 };
  dkCmdBufCopyBufferToImage(D.cmdbuf, &cb, &D.texs[0].view, &rc, 0);
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors | DkInvalidateFlags_L2Cache);
  dkImageDescriptorInitialize(&D.img_desc[0], &D.texs[0].view, false, false);
  tex_update_sampler(0);
  D.has_white = 1;
}

static void dk_debug_cb(void *user, const char *context, DkResult result, const char *message) {
  (void)user;
  fprintf(stderr, "deko3d [%s] rc=%d: %s\n", context ? context : "?", (int)result, message ? message : "");
  fflush(stderr);
}

static void create_swapchain_images(int w, int h) {
  D.win_w = w;
  D.win_h = h;
  NWindow *nwin = nwindowGetDefault();

  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, D.dev);
  lm.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_Usage2DEngine;
  lm.format = DkImageFormat_RGBA8_Unorm;
  lm.dimensions[0] = (uint32_t)w;
  lm.dimensions[1] = (uint32_t)h;
  DkImageLayout fb_lay;
  dkImageLayoutInitialize(&fb_lay, &lm);
  uint32_t fb_sz = ALIGN_UP((uint32_t)dkImageLayoutGetSize(&fb_lay), dkImageLayoutGetAlignment(&fb_lay));

  DkMemBlockMaker mm;
  dkMemBlockMakerDefaults(&mm, D.dev, ALIGN_UP(fb_sz * FB_N, DK_MEMBLOCK_ALIGNMENT));
  mm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
  D.fb_mem = dkMemBlockCreate(&mm);
  if (!D.fb_mem) { fprintf(stderr, "dkgl: fb_mem create failed\n"); fflush(stderr); return; }

  DkImage const *imgs[FB_N];
  for (int i = 0; i < FB_N; ++i) {
    dkImageInitialize(&D.fb_img[i], &fb_lay, D.fb_mem, i * fb_sz);
    dkImageViewDefaults(&D.fb_view[i], &D.fb_img[i]);
    imgs[i] = &D.fb_img[i];
  }

  DkImageLayoutMaker dlm;
  dkImageLayoutMakerDefaults(&dlm, D.dev);
  dlm.flags = DkImageFlags_UsageRender;
  dlm.format = DkImageFormat_Z24S8;
  dlm.dimensions[0] = (uint32_t)w;
  dlm.dimensions[1] = (uint32_t)h;
  DkImageLayout ds_lay;
  dkImageLayoutInitialize(&ds_lay, &dlm);
  DkMemBlockMaker dmm;
  dkMemBlockMakerDefaults(&dmm, D.dev, ALIGN_UP((uint32_t)dkImageLayoutGetSize(&ds_lay), DK_MEMBLOCK_ALIGNMENT));
  dmm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
  D.ds_mem = dkMemBlockCreate(&dmm);
  if (!D.ds_mem) { fprintf(stderr, "dkgl: ds_mem create failed\n"); fflush(stderr); return; }
  dkImageInitialize(&D.ds_img, &ds_lay, D.ds_mem, 0);
  dkImageViewDefaults(&D.ds_view, &D.ds_img);

  DkSwapchainMaker sm;
  dkSwapchainMakerDefaults(&sm, D.dev, nwin, imgs, FB_N);
  D.swapchain = dkSwapchainCreate(&sm);
  if (!D.swapchain) { fprintf(stderr, "dkgl: dkSwapchainCreate failed\n"); fflush(stderr); return; }
  D.swap_slot = dkQueueAcquireImage(D.queue, D.swapchain);
}

static void destroy_swapchain_images(void) {
  if (D.swapchain) { dkSwapchainDestroy(D.swapchain); D.swapchain = NULL; }
  if (D.ds_mem)    { dkMemBlockDestroy(D.ds_mem);     D.ds_mem = NULL; }
  if (D.fb_mem)    { dkMemBlockDestroy(D.fb_mem);     D.fb_mem = NULL; }
}

static void begin_frame_cmdbuf(void) {
  for (int i = 0; i < D.n_cmd_extra; ++i) dkMemBlockDestroy(D.cmd_extra[i]); /* (none after dkgl_present: it retires them) */
  D.n_cmd_extra = 0;
  dkCmdBufClear(D.cmdbuf);
  dkCmdBufAddMemory(D.cmdbuf, D.cmd_mem[D.slot], 0, CMD_MEM_SZ);
  D.ubo_used = 0;
  D.vtx_used = 0;
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_None, DkInvalidateFlags_L2Cache | DkInvalidateFlags_Descriptors | DkInvalidateFlags_Image);
  dkCmdBufBindImageDescriptorSet(D.cmdbuf, D.img_desc_gpu, MAX_TEX);
  dkCmdBufBindSamplerDescriptorSet(D.cmdbuf, D.samp_desc_gpu, MAX_SAMPLERS);
  D.bound_prog = 0;
  D.bound_fbo = -1;
  D.dirty = DIRTY_ALL;
}

int dkgl_create(int w, int h) {
  memset(&D, 0, sizeof D);
  DkDeviceMaker dm;
  dkDeviceMakerDefaults(&dm);
  dm.cbDebug = dk_debug_cb;
  dm.flags = DkDeviceFlags_OriginLowerLeft | DkDeviceFlags_DepthMinusOneToOne;
  D.dev = dkDeviceCreate(&dm);
  if (!D.dev) { fprintf(stderr, "dkgl: dkDeviceCreate failed\n"); fflush(stderr); return -1; }

  DkQueueMaker qm;
  dkQueueMakerDefaults(&qm, D.dev);
  qm.flags = DkQueueFlags_Graphics;
  D.queue = dkQueueCreate(&qm);
  if (!D.queue) { fprintf(stderr, "dkgl: dkQueueCreate failed\n"); fflush(stderr); return -1; }

  DkCmdBufMaker cm;
  dkCmdBufMakerDefaults(&cm, D.dev);
  cm.cbAddMem = cmdbuf_add_mem_cb;
  D.cmdbuf = dkCmdBufCreate(&cm);
  if (!D.cmdbuf) { fprintf(stderr, "dkgl: dkCmdBufCreate failed\n"); fflush(stderr); return -1; }

  for (int i = 0; i < FB_N; ++i) {
    DkMemBlockMaker mm;
    dkMemBlockMakerDefaults(&mm, D.dev, CMD_MEM_SZ);
    mm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    D.cmd_mem[i] = dkMemBlockCreate(&mm);

    dkMemBlockMakerDefaults(&mm, D.dev, UBO_MEM_SZ);
    mm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    D.ubo_mem[i] = dkMemBlockCreate(&mm);
    if (!D.ubo_mem[i]) { fprintf(stderr, "dkgl: ubo_mem[%d] failed\n", i); fflush(stderr); return -1; }
    D.ubo_cpu[i] = (uint8_t *)dkMemBlockGetCpuAddr(D.ubo_mem[i]);
    D.ubo_gpu[i] = dkMemBlockGetGpuAddr(D.ubo_mem[i]);

    dkMemBlockMakerDefaults(&mm, D.dev, VTX_MEM_SZ);
    mm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    D.vtx_mem[i] = dkMemBlockCreate(&mm);
    if (!D.vtx_mem[i]) { fprintf(stderr, "dkgl: vtx_mem[%d] failed\n", i); fflush(stderr); return -1; }
    D.vtx_cpu[i] = (uint8_t *)dkMemBlockGetCpuAddr(D.vtx_mem[i]);
    D.vtx_gpu[i] = dkMemBlockGetGpuAddr(D.vtx_mem[i]);
  }

  DkMemBlockMaker cmm;
  dkMemBlockMakerDefaults(&cmm, D.dev, CODE_MEM_SZ);
  cmm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
  D.code_mem = dkMemBlockCreate(&cmm);
  if (!D.code_mem) { fprintf(stderr, "dkgl: code_mem failed\n"); fflush(stderr); return -1; }
  D.code_cpu = (uint8_t *)dkMemBlockGetCpuAddr(D.code_mem);

  uint32_t img_desc_sz = ALIGN_UP(MAX_TEX * (uint32_t)sizeof(DkImageDescriptor), DK_IMAGE_DESCRIPTOR_ALIGNMENT);
  uint32_t samp_desc_sz = ALIGN_UP(MAX_SAMPLERS * (uint32_t)sizeof(DkSamplerDescriptor), DK_SAMPLER_DESCRIPTOR_ALIGNMENT);
  DkMemBlockMaker dsm;
  dkMemBlockMakerDefaults(&dsm, D.dev, ALIGN_UP(img_desc_sz + samp_desc_sz, DK_MEMBLOCK_ALIGNMENT));
  dsm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuUncached | DkMemBlockFlags_ZeroFillInit;
  D.desc_mem = dkMemBlockCreate(&dsm);
  if (!D.desc_mem) { fprintf(stderr, "dkgl: desc_mem failed\n"); fflush(stderr); return -1; }
  uint8_t *dcpu = (uint8_t *)dkMemBlockGetCpuAddr(D.desc_mem);
  DkGpuAddr dgpu = dkMemBlockGetGpuAddr(D.desc_mem);
  D.img_desc = (DkImageDescriptor *)dcpu;
  D.img_desc_gpu = dgpu;
  D.samp_desc = (DkSamplerDescriptor *)(dcpu + img_desc_sz);
  D.samp_desc_gpu = dgpu + img_desc_sz;

  create_swapchain_images(w, h);
  if (!D.swapchain) return -1;

  /* Default GLES2 state */
  D.vaos[0].alive = 1;
  D.unpack_align = 4;
  D.vp_w = w; D.vp_h = h;
  D.sc_w = w; D.sc_h = h;
  D.depth_mask = 1;
  D.depth_func = GL_LESS;
  D.cull_face = GL_BACK;
  D.front_face = GL_CCW;
  D.blend_eq = GL_FUNC_ADD;
  D.blend_src = GL_ONE;
  D.blend_dst = GL_ZERO;
  D.color_mask = DkColorMask_RGBA;
  D.stencil_func = GL_ALWAYS;
  D.stencil_sfail = D.stencil_dpfail = D.stencil_dppass = GL_KEEP;
  D.stencil_rmask = 0xFF;
  D.stencil_wmask = 0xFF;
  for (int i = 0; i < MAX_ATTR; ++i) {
    D.attr_const[i][0] = D.attr_const[i][1] = D.attr_const[i][2] = 0.0f;
    D.attr_const[i][3] = 1.0f;
  }

  D.ready = 1;
  begin_frame_cmdbuf();
  make_white_tex();
  fprintf(stderr, "dkgl: initialized deko3d (%dx%d, %d precompiled shaders)\n", w, h, DKGL_N_PROGS);
  fflush(stderr);
  return 0;
}

void dkgl_resize(int w, int h) {
  if (!D.ready || (w == D.win_w && h == D.win_h)) return;
  dkgl_wait_idle();
  destroy_swapchain_images();
  create_swapchain_images(w, h);
  D.vp_w = w; D.vp_h = h;
  D.sc_w = w; D.sc_h = h;
  begin_frame_cmdbuf();
}

void dkgl_present(void) {
  if (!D.ready) return;
  DkCmdList list = dkCmdBufFinishList(D.cmdbuf);
  dkQueueSubmitCommands(D.queue, list);
  dkQueueSignalFence(D.queue, &D.fence[D.slot], false);
  D.fence_armed[D.slot] = 1;
  dkQueuePresentImage(D.queue, D.swapchain, D.swap_slot);
  /* this frame's extra command blocks: kept till its fence is waited on */
  for (int i = 0; i < D.n_cmd_extra; ++i) D.cmd_retired[D.slot][i] = D.cmd_extra[i];
  D.n_cmd_retired[D.slot] = D.n_cmd_extra;
  D.n_cmd_extra = 0;

  D.slot = (D.slot + 1) % FB_N;
  if (D.fence_armed[D.slot]) {
    dkFenceWait(&D.fence[D.slot], -1);
    D.fence_armed[D.slot] = 0;
    drain_defer_slot(D.slot);
  }
  for (int i = 0; i < D.n_cmd_retired[D.slot]; ++i) dkMemBlockDestroy(D.cmd_retired[D.slot][i]);
  D.n_cmd_retired[D.slot] = 0;
  D.swap_slot = dkQueueAcquireImage(D.queue, D.swapchain);
  begin_frame_cmdbuf();
}

void dkgl_wait_idle(void) {
  if (!D.ready) return;
  flush_midframe();
}

void dkgl_destroy(void) {
  if (!D.ready) return;
  dkQueueWaitIdle(D.queue);
  destroy_swapchain_images();
  for (int i = 0; i < D.n_cmd_extra; ++i) dkMemBlockDestroy(D.cmd_extra[i]);
  for (int s = 0; s < FB_N; ++s)
    for (int i = 0; i < D.n_cmd_retired[s]; ++i) dkMemBlockDestroy(D.cmd_retired[s][i]);
  for (int i = 0; i < FB_N; ++i) {
    if (D.cmd_mem[i]) dkMemBlockDestroy(D.cmd_mem[i]);
    if (D.ubo_mem[i]) dkMemBlockDestroy(D.ubo_mem[i]);
    if (D.vtx_mem[i]) dkMemBlockDestroy(D.vtx_mem[i]);
  }
  for (int i = 0; i < D.n_buf_slabs; ++i) dkMemBlockDestroy(D.buf_slabs[i].mem);
  for (int i = 0; i < D.n_img_slabs; ++i) dkMemBlockDestroy(D.img_slabs[i].mem);
  if (D.desc_mem) dkMemBlockDestroy(D.desc_mem);
  if (D.code_mem) dkMemBlockDestroy(D.code_mem);
  if (D.cmdbuf)   dkCmdBufDestroy(D.cmdbuf);
  if (D.queue)    dkQueueDestroy(D.queue);
  if (D.dev)      dkDeviceDestroy(D.dev);
  memset(&D, 0, sizeof D);
}

/* ---------- Shader loading & reflection ---------- */
static int load_dksh_stage(const uint8_t *blob, int len, DkShader *out) {
  if (!blob || len < (int)sizeof(dksh_hdr)) return -1;
  const dksh_hdr *h = (const dksh_hdr *)blob;
  uint32_t off = ALIGN_UP(D.code_used, DK_SHADER_CODE_ALIGNMENT);
  if (off + h->code_sz + DK_SHADER_CODE_UNUSABLE_SIZE > CODE_MEM_SZ) {
    fprintf(stderr, "dkgl: shader code mem full\n");
    return -1;
  }
  memcpy(D.code_cpu + off, blob + h->control_sz, h->code_sz);
  D.code_used = off + h->code_sz;
  DkShaderMaker sm;
  dkShaderMakerDefaults(&sm, D.code_mem, off);
  sm.control = blob;
  sm.programId = 0;
  dkShaderInitialize(out, &sm);
  return dkShaderIsValid(out) ? 0 : -1;
}

GLuint dkgl_program(const char *vs, const char *fs, const char **attribs, int n_attribs) {
  uint64_t k = prog_key(vs, fs, attribs, n_attribs);
  const dkgl_prog_bin *bin = NULL;
  for (int i = 0; i < DKGL_N_PROGS; ++i) {
    uint64_t pk = 0;
    if (sscanf(DKGL_PROGS[i].refl, "%llx", (unsigned long long *)&pk) == 1 && pk == k) {
      bin = &DKGL_PROGS[i];
      break;
    }
  }
  if (!bin) {
    fprintf(stderr, "dkgl: missing precompiled shader key %016llx\n", (unsigned long long)k);
    return 0;
  }
  int id = 0;
  for (int i = 1; i < MAX_PROG; ++i) if (!D.progs[i].alive) { id = i; break; }
  if (!id) return 0;
  dk_prog *p = &D.progs[id];
  memset(p, 0, sizeof *p);
  if (load_dksh_stage(bin->vs, bin->n_vs, &p->vs) != 0 || load_dksh_stage(bin->fs, bin->n_fs, &p->fs) != 0) {
    fprintf(stderr, "dkgl: failed to initialize shader %016llx\n", (unsigned long long)k);
    return 0;
  }
  p->alive = 1;
  p->key = k;
  p->ubo_dirty = 1;

  /* Parse refl: "key size inputmask name:code:offset ..." */
  const char *s = bin->refl;
  unsigned long long rk = 0;
  int rsz = 0, rmask = 0, nchars = 0;
  if (sscanf(s, "%llx %d %d%n", &rk, &rsz, &rmask, &nchars) >= 3) {
    p->ubo_sz = rsz;
    p->input_mask = (uint32_t)rmask;
    s += nchars;
    while (*s) {
      while (*s == ' ') s++;
      if (!*s) break;
      char tok[80];
      int ti = 0;
      while (*s && *s != ' ' && ti < (int)sizeof(tok) - 1) tok[ti++] = *s++;
      tok[ti] = 0;
      char *c1 = strchr(tok, ':');
      char *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
      if (c1 && c2 && p->n_unif < MAX_UNIF) {
        *c1 = 0; *c2 = 0;
        dk_unif *u = &p->unif[p->n_unif++];
        snprintf(u->name, sizeof u->name, "%s", tok);
        u->code = atoi(c1 + 1);
        u->off = atoi(c2 + 1);
        if ((u->code == 7 || u->code == 8) && p->n_samp < 16) {
          p->samp_bind[p->n_samp++] = u->off;
        }
      }
    }
  }
  return (GLuint)id;
}

void (*dkgl_get_proc(const char *name))(void) {
  if (!name) return NULL;
  if (!strcmp(name, "glGenVertexArraysOES")) return (void (*)(void))dkgl_glGenVertexArraysOES;
  if (!strcmp(name, "glBindVertexArrayOES")) return (void (*)(void))dkgl_glBindVertexArrayOES;
  if (!strcmp(name, "glDeleteVertexArraysOES")) return (void (*)(void))dkgl_glDeleteVertexArraysOES;
  if (!strcmp(name, "glBlitFramebuffer") || !strcmp(name, "glBlitFramebufferNV")) return (void (*)(void))dkgl_glBlitFramebuffer;
  if (!strcmp(name, "glRenderbufferStorageMultisample") || !strcmp(name, "glRenderbufferStorageMultisampleEXT")) return (void (*)(void))dkgl_glRenderbufferStorageMultisample;
  if (!strcmp(name, "glInvalidateFramebuffer") || !strcmp(name, "glDiscardFramebufferEXT")) return (void (*)(void))dkgl_glDiscardFramebufferEXT;
  return NULL;
}

/* ---------- State translation & binding ---------- */
static DkCompareOp gl_cmp(GLenum f) {
  switch (f) {
    case GL_NEVER:    return DkCompareOp_Never;
    case GL_LESS:     return DkCompareOp_Less;
    case GL_EQUAL:    return DkCompareOp_Equal;
    case GL_LEQUAL:   return DkCompareOp_Lequal;
    case GL_GREATER:  return DkCompareOp_Greater;
    case GL_NOTEQUAL: return DkCompareOp_NotEqual;
    case GL_GEQUAL:   return DkCompareOp_Gequal;
    default:          return DkCompareOp_Always;
  }
}

static DkStencilOp gl_sop(GLenum op) {
  switch (op) {
    case GL_ZERO:      return DkStencilOp_Zero;
    case GL_REPLACE:   return DkStencilOp_Replace;
    case GL_INCR:      return DkStencilOp_Incr;
    case GL_DECR:      return DkStencilOp_Decr;
    case GL_INVERT:    return DkStencilOp_Invert;
    case GL_INCR_WRAP: return DkStencilOp_IncrWrap;
    case GL_DECR_WRAP: return DkStencilOp_DecrWrap;
    default:           return DkStencilOp_Keep;
  }
}

static DkBlendFactor gl_bf(GLenum f) {
  switch (f) {
    case GL_ZERO:                return DkBlendFactor_Zero;
    case GL_ONE:                 return DkBlendFactor_One;
    case GL_SRC_COLOR:           return DkBlendFactor_SrcColor;
    case GL_ONE_MINUS_SRC_COLOR: return DkBlendFactor_InvSrcColor;
    case GL_DST_COLOR:           return DkBlendFactor_DstColor;
    case GL_ONE_MINUS_DST_COLOR: return DkBlendFactor_InvDstColor;
    case GL_SRC_ALPHA:           return DkBlendFactor_SrcAlpha;
    case GL_ONE_MINUS_SRC_ALPHA: return DkBlendFactor_InvSrcAlpha;
    case GL_DST_ALPHA:           return DkBlendFactor_DstAlpha;
    case GL_ONE_MINUS_DST_ALPHA: return DkBlendFactor_InvDstAlpha;
    case GL_SRC_ALPHA_SATURATE:  return DkBlendFactor_SrcAlphaSaturate;
    default:                     return DkBlendFactor_One;
  }
}

static DkBlendOp gl_bo(GLenum eq) {
  if (eq == GL_FUNC_SUBTRACT) return DkBlendOp_Sub;
  if (eq == GL_FUNC_REVERSE_SUBTRACT) return DkBlendOp_RevSub;
  return DkBlendOp_Add;
}

static DkPrimitive gl_prim(GLenum m) {
  switch (m) {
    case GL_POINTS:         return DkPrimitive_Points;
    case GL_LINES:          return DkPrimitive_Lines;
    case GL_LINE_LOOP:      return DkPrimitive_LineLoop;
    case GL_LINE_STRIP:     return DkPrimitive_LineStrip;
    case GL_TRIANGLE_STRIP: return DkPrimitive_TriangleStrip;
    case GL_TRIANGLE_FAN:   return DkPrimitive_TriangleFan;
    default:                return DkPrimitive_Triangles;
  }
}

static void get_fbo_views(GLuint fbo_id, DkImageView const **color_out, DkImageView const **depth_out, int *w_out, int *h_out) {
  if (fbo_id == 0 || fbo_id >= MAX_FBO || !D.fbos[fbo_id].alive) {
    *color_out = &D.fb_view[D.swap_slot];
    *depth_out = &D.ds_view;
    if (w_out) *w_out = D.win_w;
    if (h_out) *h_out = D.win_h;
    return;
  }
  dk_fbo *f = &D.fbos[fbo_id];
  if (f->color_tex && f->color_tex < MAX_TEX && D.texs[f->color_tex].has_image) {
    *color_out = &D.texs[f->color_tex].view;
    if (w_out) *w_out = D.texs[f->color_tex].w;
    if (h_out) *h_out = D.texs[f->color_tex].h;
  } else if (f->color_rbo && f->color_rbo < MAX_RBO && D.rbos[f->color_rbo].has_image) {
    *color_out = &D.rbos[f->color_rbo].view;
    if (w_out) *w_out = D.rbos[f->color_rbo].w;
    if (h_out) *h_out = D.rbos[f->color_rbo].h;
  } else {
    *color_out = NULL;
    if (w_out) *w_out = D.win_w;
    if (h_out) *h_out = D.win_h;
  }
  GLuint dr = f->depth_rbo ? f->depth_rbo : f->stencil_rbo;
  *depth_out = (dr && dr < MAX_RBO && D.rbos[dr].has_image) ? &D.rbos[dr].view : NULL;
}

static void ensure_rt_bound(void) {
  if ((D.dirty & DIRTY_RT) || D.bound_fbo != (int)D.cur_fbo) {
    if (D.bound_fbo >= 0) {
      dkCmdBufBarrier(D.cmdbuf, DkBarrier_Fragments, DkInvalidateFlags_Image | DkInvalidateFlags_Zcull | DkInvalidateFlags_L2Cache);
    }
    DkImageView const *cv = NULL, *dv = NULL;
    get_fbo_views(D.cur_fbo, &cv, &dv, NULL, NULL);
    dkCmdBufBindRenderTarget(D.cmdbuf, cv, dv);
    D.bound_fbo = (int)D.cur_fbo;
    D.dirty &= ~DIRTY_RT;
  }
}

static void sync_state_before_draw(void) {
  flush_uploads();
  ensure_rt_bound();

  dk_prog *p = (D.cur_prog && D.cur_prog < MAX_PROG && D.progs[D.cur_prog].alive) ? &D.progs[D.cur_prog] : NULL;
  if (p) {
    for (int i = 0; i < p->n_samp; ++i) {
      int bind = p->samp_bind[i];
      int unit = p->samp_unit[bind];
      if (unit < 0 || unit >= MAX_TEX_UNITS) unit = 0;
      int is_cube = 0;
      for (int u = 0; u < p->n_unif; ++u)
        if (p->unif[u].off == bind && p->unif[u].code == 8) { is_cube = 1; break; }
      GLuint tid = is_cube ? D.tex_cube[unit] : D.tex_2d[unit];
      if (tid >= MAX_TEX || !D.texs[tid].has_image) tid = 0;
      if (D.texs[tid].samp_dirty) tex_update_sampler(tid);
    }
  }
  if (D.desc_dirty) {
    dkCmdBufBarrier(D.cmdbuf, DkBarrier_Primitives, DkInvalidateFlags_Descriptors | DkInvalidateFlags_Image);
    D.desc_dirty = 0;
  }
  if (D.dirty & DIRTY_RAST) {
    DkRasterizerState rs;
    dkRasterizerStateDefaults(&rs);
    rs.cullMode = !D.cull_on ? DkFace_None : (D.cull_face == GL_FRONT ? DkFace_Front : D.cull_face == GL_FRONT_AND_BACK ? DkFace_FrontAndBack : DkFace_Back);
    rs.frontFace = (D.front_face == GL_CW) ? DkFrontFace_CW : DkFrontFace_CCW;
    dkCmdBufBindRasterizerState(D.cmdbuf, &rs);
  }
  if (D.dirty & DIRTY_DS) {
    DkDepthStencilState ds;
    dkDepthStencilStateDefaults(&ds);
    ds.depthTestEnable = D.depth_test != 0;
    ds.depthWriteEnable = D.depth_mask != 0;
    ds.depthCompareOp = gl_cmp(D.depth_func);
    ds.stencilTestEnable = D.stencil_on != 0;
    ds.stencilFrontCompareOp = ds.stencilBackCompareOp = gl_cmp(D.stencil_func);
    ds.stencilFrontFailOp = ds.stencilBackFailOp = gl_sop(D.stencil_sfail);
    ds.stencilFrontDepthFailOp = ds.stencilBackDepthFailOp = gl_sop(D.stencil_dpfail);
    ds.stencilFrontPassOp = ds.stencilBackPassOp = gl_sop(D.stencil_dppass);
    dkCmdBufBindDepthStencilState(D.cmdbuf, &ds);
  }
  if (D.dirty & DIRTY_STENCIL) {
    dkCmdBufSetStencil(D.cmdbuf, DkFace_FrontAndBack, (uint8_t)D.stencil_wmask, (uint8_t)D.stencil_ref, (uint8_t)D.stencil_rmask);
  }
  if (D.dirty & DIRTY_COLOR) {
    DkColorState cs;
    dkColorStateDefaults(&cs);
    if (D.blend_on) cs.blendEnableMask = 1u;
    dkCmdBufBindColorState(D.cmdbuf, &cs);
    DkColorWriteState cws;
    dkColorWriteStateDefaults(&cws);
    cws.masks = D.color_mask;
    dkCmdBufBindColorWriteState(D.cmdbuf, &cws);
  }
  if (D.dirty & DIRTY_BLEND) {
    DkBlendState bs;
    dkBlendStateDefaults(&bs);
    bs.colorBlendOp = bs.alphaBlendOp = gl_bo(D.blend_eq);
    bs.srcColorBlendFactor = bs.srcAlphaBlendFactor = gl_bf(D.blend_src);
    bs.dstColorBlendFactor = bs.dstAlphaBlendFactor = gl_bf(D.blend_dst);
    dkCmdBufBindBlendState(D.cmdbuf, 0, &bs);
  }
  if (D.dirty & DIRTY_VP) {
    DkViewport vp = { (float)D.vp_x, (float)D.vp_y, (float)D.vp_w, (float)D.vp_h, 0.0f, 1.0f };
    dkCmdBufSetViewports(D.cmdbuf, 0, &vp, 1);
  }
  if (D.dirty & DIRTY_SCISSOR) {
    DkScissor sc;
    if (D.sc_on) {
      sc.x = D.sc_x < 0 ? 0u : (uint32_t)D.sc_x;
      sc.y = D.sc_y < 0 ? 0u : (uint32_t)D.sc_y;
      sc.width = D.sc_w < 0 ? 0u : (uint32_t)D.sc_w;
      sc.height = D.sc_h < 0 ? 0u : (uint32_t)D.sc_h;
    } else {
      sc.x = 0; sc.y = 0; sc.width = 4096; sc.height = 4096;
    }
    dkCmdBufSetScissors(D.cmdbuf, 0, &sc, 1);
  }

  if (p) {
    if ((D.dirty & DIRTY_PROG) || D.bound_prog != D.cur_prog) {
      DkShader const *sh[2] = { &p->vs, &p->fs };
      dkCmdBufBindShaders(D.cmdbuf, DkStageFlag_GraphicsMask, sh, 2);
      D.bound_prog = D.cur_prog;
      p->ubo_dirty = 1;
    }
    if (p->ubo_sz > 0 && p->ubo_dirty) {
      uint8_t *cpu; DkGpuAddr gpu;
      uint32_t asz = ubo_alloc((uint32_t)p->ubo_sz, &cpu, &gpu);
      memcpy(cpu, p->ubo, (size_t)p->ubo_sz);
      dkCmdBufBindUniformBuffer(D.cmdbuf, DkStage_Vertex, 0, gpu, asz);
      dkCmdBufBindUniformBuffer(D.cmdbuf, DkStage_Fragment, 0, gpu, asz);
      p->ubo_dirty = 0;
    }
    for (int i = 0; i < p->n_samp; ++i) {
      int bind = p->samp_bind[i];
      int unit = p->samp_unit[bind];
      if (unit < 0 || unit >= MAX_TEX_UNITS) unit = 0;
      /* Find whether this sampler is cube or 2D */
      int is_cube = 0;
      for (int u = 0; u < p->n_unif; ++u)
        if (p->unif[u].off == bind && p->unif[u].code == 8) { is_cube = 1; break; }
      GLuint tid = is_cube ? D.tex_cube[unit] : D.tex_2d[unit];
      if (tid >= MAX_TEX || !D.texs[tid].has_image) tid = 0;
      DkResHandle h = dkMakeTextureHandle(tid, D.texs[tid].samp_id);
      dkCmdBufBindTexture(D.cmdbuf, DkStage_Fragment, (uint32_t)bind, h);
    }
  }
  D.dirty = 0;
}

static void gl_attr_fmt(GLint size, GLenum type, GLboolean norm, DkVtxAttribSize *sz_out, DkVtxAttribType *ty_out, uint32_t *bytes_out) {
  uint32_t comp_b = 4;
  switch (type) {
    case GL_BYTE:           comp_b = 1; *ty_out = norm ? DkVtxAttribType_Snorm : DkVtxAttribType_Sscaled; break;
    case GL_UNSIGNED_BYTE:  comp_b = 1; *ty_out = norm ? DkVtxAttribType_Unorm : DkVtxAttribType_Uscaled; break;
    case GL_SHORT:          comp_b = 2; *ty_out = norm ? DkVtxAttribType_Snorm : DkVtxAttribType_Sscaled; break;
    case GL_UNSIGNED_SHORT: comp_b = 2; *ty_out = norm ? DkVtxAttribType_Unorm : DkVtxAttribType_Uscaled; break;
    default:                comp_b = 4; *ty_out = DkVtxAttribType_Float; break;
  }
  if (comp_b == 1) {
    *sz_out = size == 1 ? DkVtxAttribSize_1x8 : size == 2 ? DkVtxAttribSize_2x8 : size == 3 ? DkVtxAttribSize_3x8 : DkVtxAttribSize_4x8;
  } else if (comp_b == 2) {
    *sz_out = size == 1 ? DkVtxAttribSize_1x16 : size == 2 ? DkVtxAttribSize_2x16 : size == 3 ? DkVtxAttribSize_3x16 : DkVtxAttribSize_4x16;
  } else {
    *sz_out = size == 1 ? DkVtxAttribSize_1x32 : size == 2 ? DkVtxAttribSize_2x32 : size == 3 ? DkVtxAttribSize_3x32 : DkVtxAttribSize_4x32;
  }
  *bytes_out = comp_b * (uint32_t)size;
}

static void bind_vertex_inputs(uint32_t max_vert) {
  dk_prog *p = (D.cur_prog && D.cur_prog < MAX_PROG && D.progs[D.cur_prog].alive) ? &D.progs[D.cur_prog] : NULL;
  if (!p) return;
  dk_vao *v = &D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0];

  DkVtxAttribState attribs[MAX_ATTR];
  DkVtxBufferState vbs[MAX_ATTR];
  DkBufExtents vb_ext[MAX_ATTR];
  memset(attribs, 0, sizeof attribs);
  memset(vbs, 0, sizeof vbs);
  memset(vb_ext, 0, sizeof vb_ext);

  int max_loc = -1;
  uint32_t mask = p->input_mask;
  for (int i = 0; i < MAX_ATTR; ++i) {
    if (!(mask & (1u << i))) continue;
    max_loc = i;
    dk_attr *a = &v->a[i];
    if (a->enabled) {
      DkVtxAttribSize asz; DkVtxAttribType aty; uint32_t bsz;
      gl_attr_fmt(a->size, a->type, a->norm, &asz, &aty, &bsz);
      uint32_t stride = a->stride ? (uint32_t)a->stride : bsz;
      attribs[i].bufferId = (uint32_t)i;
      attribs[i].size = asz;
      attribs[i].type = aty;
      vbs[i].stride = stride;
      vbs[i].divisor = 0;
      if (a->buf && a->buf < MAX_BUF && D.bufs[a->buf].alive && D.bufs[a->buf].size > 0) {
        uintptr_t boff = (uintptr_t)a->ptr;
        dk_buf *b = &D.bufs[a->buf];
        attribs[i].offset = 0;
        vb_ext[i].addr = b->gpu + boff;
        vb_ext[i].size = boff < b->size ? (b->size - (uint32_t)boff) : 0;
      } else if (a->ptr && max_vert > 0) {
        uint32_t total = (max_vert - 1) * stride + bsz;
        uint8_t *cpu; DkGpuAddr gpu;
        vtx_alloc(total, 16, &cpu, &gpu);
        memcpy(cpu, a->ptr, total);
        attribs[i].offset = 0;
        vb_ext[i].addr = gpu;
        vb_ext[i].size = total;
      }
    } else {
      /* Constant attribute from glVertexAttrib4f (stride 0) */
      uint8_t *cpu; DkGpuAddr gpu;
      vtx_alloc(16, 16, &cpu, &gpu);
      memcpy(cpu, D.attr_const[i], 16);
      attribs[i].bufferId = (uint32_t)i;
      attribs[i].offset = 0;
      attribs[i].size = DkVtxAttribSize_4x32;
      attribs[i].type = DkVtxAttribType_Float;
      vbs[i].stride = 0;
      vbs[i].divisor = 0;
      vb_ext[i].addr = gpu;
      vb_ext[i].size = 16;
    }
  }
  if (max_loc >= 0) {
    uint32_t n = (uint32_t)(max_loc + 1);
    dkCmdBufBindVtxAttribState(D.cmdbuf, attribs, n);
    dkCmdBufBindVtxBufferState(D.cmdbuf, vbs, n);
    dkCmdBufBindVtxBuffers(D.cmdbuf, 0, vb_ext, n);
  }
}

/* ---------- GLES2 API Implementation ---------- */
void dkgl_glActiveTexture(GLenum texture) {
  int u = (int)(texture - GL_TEXTURE0);
  if (u >= 0 && u < MAX_TEX_UNITS) D.active_unit = u;
}

void dkgl_glBindBuffer(GLenum target, GLuint buffer) {
  if (target == GL_ARRAY_BUFFER) D.cur_arr_buf = buffer;
  else if (target == GL_ELEMENT_ARRAY_BUFFER) D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0].elem_buf = buffer;
}

void dkgl_glBindFramebuffer(GLenum target, GLuint framebuffer) {
  if (target == GL_READ_FRAMEBUFFER) { D.cur_read_fbo = framebuffer; return; }
  if (target == GL_DRAW_FRAMEBUFFER) {
    if (D.cur_fbo != framebuffer) { D.cur_fbo = framebuffer; D.dirty |= DIRTY_RT; }
    return;
  }
  D.cur_read_fbo = framebuffer;
  if (D.cur_fbo != framebuffer) { D.cur_fbo = framebuffer; D.dirty |= DIRTY_RT; }
}

void dkgl_glBindRenderbuffer(GLenum target, GLuint renderbuffer) {
  (void)target;
  D.cur_rbo = renderbuffer;
}

void dkgl_glBindTexture(GLenum target, GLuint texture) {
  if (texture >= MAX_TEX) return;
  if (texture && !D.texs[texture].alive) tex_init_defaults(texture);
  if (target == GL_TEXTURE_CUBE_MAP) D.tex_cube[D.active_unit] = texture;
  else D.tex_2d[D.active_unit] = texture;
}

void dkgl_glBlendEquation(GLenum mode) {
  if (D.blend_eq != mode) { D.blend_eq = mode; D.dirty |= DIRTY_BLEND; }
}

void dkgl_glBlendFunc(GLenum sfactor, GLenum dfactor) {
  if (D.blend_src != sfactor || D.blend_dst != dfactor) {
    D.blend_src = sfactor; D.blend_dst = dfactor; D.dirty |= DIRTY_BLEND;
  }
}

void dkgl_glBufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage) {
  (void)usage;
  GLuint id = (target == GL_ELEMENT_ARRAY_BUFFER) ? D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0].elem_buf : D.cur_arr_buf;
  if (!id || id >= MAX_BUF || size <= 0) return;
  dk_buf *b = &D.bufs[id];
  b->alive = 1;
  uint32_t sz = (uint32_t)size;
  if (!b->cpu || sz > b->cap) {
    if (b->cpu && b->cap > 0) defer_buf_free(b->slab, b->off, b->cap);
    int slab; uint32_t off;
    if (buf_slab_alloc(sz, 16, &slab, &off) != 0) return;
    b->slab = slab;
    b->off = off;
    b->cap = sz;
    b->cpu = D.buf_slabs[slab].cpu + off;
    b->gpu = D.buf_slabs[slab].gpu + off;
  }
  b->size = sz;
  if (data) {
    /* Use GPU copy from staging ring if buffer may be in-flight, or direct memcpy on fresh alloc */
    uint8_t *scpu; DkGpuAddr sgpu;
    vtx_alloc(sz, 16, &scpu, &sgpu);
    memcpy(scpu, data, sz);
    dkCmdBufCopyBuffer(D.cmdbuf, sgpu, b->gpu, sz);
    dkCmdBufBarrier(D.cmdbuf, DkBarrier_Primitives, DkInvalidateFlags_L2Cache);
  }
}

void dkgl_glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void *data) {
  GLuint id = (target == GL_ELEMENT_ARRAY_BUFFER) ? D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0].elem_buf : D.cur_arr_buf;
  if (!id || id >= MAX_BUF || !data || size <= 0) return;
  dk_buf *b = &D.bufs[id];
  if (!b->alive || !b->cpu || (uint32_t)(offset + size) > b->cap) return;
  uint8_t *scpu; DkGpuAddr sgpu;
  vtx_alloc((uint32_t)size, 16, &scpu, &sgpu);
  memcpy(scpu, data, (size_t)size);
  dkCmdBufCopyBuffer(D.cmdbuf, sgpu, b->gpu + (uint32_t)offset, (uint32_t)size);
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_Primitives, DkInvalidateFlags_L2Cache);
}

GLenum dkgl_glCheckFramebufferStatus(GLenum target) {
  (void)target;
  return GL_FRAMEBUFFER_COMPLETE;
}

void dkgl_glClear(GLbitfield mask) {
  ensure_rt_bound();
  if (D.dirty & DIRTY_SCISSOR) {
    DkScissor sc;
    if (D.sc_on) {
      sc.x = D.sc_x < 0 ? 0u : (uint32_t)D.sc_x;
      sc.y = D.sc_y < 0 ? 0u : (uint32_t)D.sc_y;
      sc.width = D.sc_w < 0 ? 0u : (uint32_t)D.sc_w;
      sc.height = D.sc_h < 0 ? 0u : (uint32_t)D.sc_h;
    } else {
      sc.x = 0; sc.y = 0; sc.width = 4096; sc.height = 4096;
    }
    dkCmdBufSetScissors(D.cmdbuf, 0, &sc, 1);
    D.dirty &= ~DIRTY_SCISSOR;
  }
  if (mask & GL_COLOR_BUFFER_BIT) {
    dkCmdBufClearColorFloat(D.cmdbuf, 0, D.color_mask, D.clear_rgba[0], D.clear_rgba[1], D.clear_rgba[2], D.clear_rgba[3]);
  }
  if (mask & (GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT)) {
    bool cd = (mask & GL_DEPTH_BUFFER_BIT) != 0 && D.depth_mask != 0;
    uint8_t sm = (mask & GL_STENCIL_BUFFER_BIT) ? (uint8_t)D.stencil_wmask : 0u;
    dkCmdBufClearDepthStencil(D.cmdbuf, cd, 1.0f, sm, 0);
  }
}

void dkgl_glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
  D.clear_rgba[0] = r; D.clear_rgba[1] = g; D.clear_rgba[2] = b; D.clear_rgba[3] = a;
}

void dkgl_glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
  uint32_t m = (r ? DkColorMask_R : 0u) | (g ? DkColorMask_G : 0u) | (b ? DkColorMask_B : 0u) | (a ? DkColorMask_A : 0u);
  if (D.color_mask != m) { D.color_mask = m; D.dirty |= DIRTY_COLOR; }
}

static DkImageFormat gl_compressed_fmt(GLenum fmt) {
  switch (fmt) {
    case 0x83F0: return DkImageFormat_RGB_BC1;          /* GL_COMPRESSED_RGB_S3TC_DXT1_EXT */
    case 0x83F1: return DkImageFormat_RGBA_BC1;         /* GL_COMPRESSED_RGBA_S3TC_DXT1_EXT */
    case 0x83F2: return DkImageFormat_RGBA_BC2;         /* GL_COMPRESSED_RGBA_S3TC_DXT3_EXT */
    case 0x83F3: return DkImageFormat_RGBA_BC3;         /* GL_COMPRESSED_RGBA_S3TC_DXT5_EXT */
    case 0x93B0: return DkImageFormat_RGBA_ASTC_4x4;
    case 0x93B1: return DkImageFormat_RGBA_ASTC_5x4;
    case 0x93B2: return DkImageFormat_RGBA_ASTC_5x5;
    case 0x93B3: return DkImageFormat_RGBA_ASTC_6x5;
    case 0x93B4: return DkImageFormat_RGBA_ASTC_6x6;
    case 0x93B5: return DkImageFormat_RGBA_ASTC_8x5;
    case 0x93B6: return DkImageFormat_RGBA_ASTC_8x6;
    case 0x93B7: return DkImageFormat_RGBA_ASTC_8x8;
    case 0x93B8: return DkImageFormat_RGBA_ASTC_10x5;
    case 0x93B9: return DkImageFormat_RGBA_ASTC_10x6;
    case 0x93BA: return DkImageFormat_RGBA_ASTC_10x8;
    case 0x93BB: return DkImageFormat_RGBA_ASTC_10x10;
    case 0x93BC: return DkImageFormat_RGBA_ASTC_12x10;
    case 0x93BD: return DkImageFormat_RGBA_ASTC_12x12;
    default:     return DkImageFormat_None;
  }
}

static int calc_mips(int w, int h) {
  int m = 1, s = w > h ? w : h;
  while (s > 1) { s >>= 1; m++; }
  return m;
}

static void tex_alloc_image(GLuint id, DkImageFormat fmt, int w, int h, int mips, int is_cube, int is_rt, DkImageSwizzle sw[4]) {
  dk_tex *t = &D.texs[id];
  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, D.dev);
  lm.type = is_cube ? DkImageType_Cubemap : DkImageType_2D;
  lm.format = fmt;
  lm.dimensions[0] = (uint32_t)w;
  lm.dimensions[1] = (uint32_t)h;
  lm.dimensions[2] = is_cube ? 6u : 1u;
  lm.mipLevels = (uint32_t)mips;
  if (is_rt) lm.flags = DkImageFlags_UsageRender | DkImageFlags_Usage2DEngine | DkImageFlags_HwCompression;
  else if (!is_cube && fmt == DkImageFormat_RGBA8_Unorm) lm.flags = DkImageFlags_Usage2DEngine;
  DkImageLayout lay;
  dkImageLayoutInitialize(&lay, &lm);
  if (t->has_image && t->sz > 0) {
    defer_img_free(t->slab, t->off, t->sz);
    t->has_image = 0;
    t->sz = 0;
  }
  DkMemBlock mb; int sl = -1; uint32_t off;
  uint32_t isz = (uint32_t)dkImageLayoutGetSize(&lay);
  if (img_slab_alloc(isz, dkImageLayoutGetAlignment(&lay), &sl, &mb, &off) != 0) {
    fprintf(stderr, "dkgl: out of image slab memory (%dx%d)\n", w, h);
    return;
  }
  dkImageInitialize(&t->img, &lay, mb, off);
  dkImageViewDefaults(&t->view, &t->img);
  if (sw) {
    for (int i = 0; i < 4; ++i) t->view.swizzle[i] = sw[i];
  }
  t->has_image = 1;
  t->slab = sl; t->off = off; t->sz = isz;
  t->is_cube = is_cube;
  t->is_rt = is_rt;
  t->w = w; t->h = h; t->mips = mips; t->fmt = fmt;
  dkImageDescriptorInitialize(&D.img_desc[id], &t->view, false, false);
  if (t->samp_dirty) tex_update_sampler(id);
  D.desc_dirty = 1;
}

void dkgl_glCompressedTexImage2D(GLenum target, GLint level, GLenum internalformat, GLsizei width, GLsizei height, GLint border, GLsizei imageSize, const void *data) {
  (void)border;
  int is_cube = (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z);
  GLuint id = is_cube ? D.tex_cube[D.active_unit] : D.tex_2d[D.active_unit];
  if (!id || id >= MAX_TEX || width <= 0 || height <= 0 || imageSize <= 0) return;
  DkImageFormat fmt = gl_compressed_fmt(internalformat);
  if (fmt == DkImageFormat_None) return;
  dk_tex *t = &D.texs[id];
  if (level == 0 && (!t->has_image || t->w != width || t->h != height || t->fmt != fmt || t->is_cube != is_cube)) {
    tex_alloc_image(id, fmt, width, height, calc_mips(width, height), is_cube, 0, NULL);
  }
  if (!t->has_image || !data || level >= t->mips) return;
  uint8_t *cpu; DkGpuAddr gpu;
  vtx_alloc((uint32_t)imageSize, 16, &cpu, &gpu);
  memcpy(cpu, data, (size_t)imageSize);
  DkImageView v = t->view;
  v.mipLevelOffset = (uint8_t)level;
  v.mipLevelCount = 1;
  DkCopyBuf cb = { gpu, 0, 0 };
  DkImageRect rc = { 0, 0, is_cube ? (uint32_t)(target - GL_TEXTURE_CUBE_MAP_POSITIVE_X) : 0u, (uint32_t)width, (uint32_t)height, 1 };
  dkCmdBufCopyBufferToImage(D.cmdbuf, &cb, &v, &rc, 0);
  upload_barrier();
}

void dkgl_glCopyTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint x, GLint y, GLsizei width, GLsizei height) {
  (void)target;
  GLuint id = D.tex_2d[D.active_unit];
  if (!id || id >= MAX_TEX || !D.texs[id].has_image || width <= 0 || height <= 0) return;
  DkImageView const *cv = NULL, *dv = NULL;
  get_fbo_views(D.cur_fbo, &cv, &dv, NULL, NULL);
  if (!cv) return;
  flush_uploads();
  if (lean_barriers) dkCmdBufBarrier(D.cmdbuf, DkBarrier_Fragments, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
  else dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
  DkImageView dstv = D.texs[id].view;
  dstv.mipLevelOffset = (uint8_t)level;
  dstv.mipLevelCount = 1;
  DkImageRect sr = { (uint32_t)x, (uint32_t)y, 0, (uint32_t)width, (uint32_t)height, 1 };
  DkImageRect dr = { (uint32_t)xoffset, (uint32_t)yoffset, 0, (uint32_t)width, (uint32_t)height, 1 };
  dkCmdBufBlitImage(D.cmdbuf, cv, &sr, &dstv, &dr, DkBlitFlag_FilterNearest, 0);
  if (lean_barriers) dkCmdBufBarrier(D.cmdbuf, DkBarrier_Primitives, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
  else dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
}

void dkgl_glCullFace(GLenum mode) {
  if (D.cull_face != mode) { D.cull_face = mode; D.dirty |= DIRTY_RAST; }
}

void dkgl_glDeleteBuffers(GLsizei n, const GLuint *buffers) {
  for (GLsizei i = 0; i < n; ++i) {
    GLuint id = buffers[i];
    if (id && id < MAX_BUF) {
      if (D.bufs[id].cpu && D.bufs[id].cap > 0) defer_buf_free(D.bufs[id].slab, D.bufs[id].off, D.bufs[id].cap);
      memset(&D.bufs[id], 0, sizeof(dk_buf));
    }
  }
}

void dkgl_glDeleteFramebuffers(GLsizei n, const GLuint *framebuffers) {
  for (GLsizei i = 0; i < n; ++i)
    if (framebuffers[i] && framebuffers[i] < MAX_FBO) D.fbos[framebuffers[i]].alive = 0;
}

void dkgl_glDeleteProgram(GLuint program) {
  if (program && program < MAX_PROG) D.progs[program].alive = 0;
}

void dkgl_glDeleteRenderbuffers(GLsizei n, const GLuint *renderbuffers) {
  for (GLsizei i = 0; i < n; ++i) {
    GLuint id = renderbuffers[i];
    if (id && id < MAX_RBO) {
      if (D.rbos[id].has_image && D.rbos[id].sz > 0) defer_img_free(D.rbos[id].slab, D.rbos[id].off, D.rbos[id].sz);
      memset(&D.rbos[id], 0, sizeof(dk_rbo));
    }
  }
}

void dkgl_glDeleteTextures(GLsizei n, const GLuint *textures) {
  for (GLsizei i = 0; i < n; ++i) {
    GLuint id = textures[i];
    if (id && id < MAX_TEX) {
      if (D.texs[id].has_image && D.texs[id].sz > 0) defer_img_free(D.texs[id].slab, D.texs[id].off, D.texs[id].sz);
      for (int u = 0; u < MAX_TEX_UNITS; ++u) {
        if (D.tex_2d[u] == id) D.tex_2d[u] = 0;
        if (D.tex_cube[u] == id) D.tex_cube[u] = 0;
      }
      D.texs[id].has_image = 0;
      D.texs[id].sz = 0;
      if (D.texs[id].alive == 1) {
        if (D.n_tex_defer[D.slot] < MAX_FREE_BLKS) {
          D.texs[id].alive = 2;
          D.tex_defer[D.slot][D.n_tex_defer[D.slot]++] = id;
        } else {
          D.texs[id].alive = 0;
        }
      }
    }
  }
}

void dkgl_glDepthFunc(GLenum func) {
  if (D.depth_func != func) { D.depth_func = func; D.dirty |= DIRTY_DS; }
}

void dkgl_glDepthMask(GLboolean flag) {
  int f = flag != 0;
  if (D.depth_mask != f) { D.depth_mask = f; D.dirty |= DIRTY_DS; }
}

static void set_cap(GLenum cap, int on) {
  switch (cap) {
    case GL_DEPTH_TEST:   if (D.depth_test != on) { D.depth_test = on; D.dirty |= DIRTY_DS; } break;
    case GL_CULL_FACE:    if (D.cull_on != on)    { D.cull_on = on;    D.dirty |= DIRTY_RAST; } break;
    case GL_BLEND:        if (D.blend_on != on)   { D.blend_on = on;   D.dirty |= DIRTY_COLOR; } break;
    case GL_SCISSOR_TEST: if (D.sc_on != on)      { D.sc_on = on;      D.dirty |= DIRTY_SCISSOR; } break;
    case GL_STENCIL_TEST: if (D.stencil_on != on) { D.stencil_on = on; D.dirty |= DIRTY_DS; } break;
    default: break;
  }
}

void dkgl_glDisable(GLenum cap) { set_cap(cap, 0); }
void dkgl_glEnable(GLenum cap)  { set_cap(cap, 1); }

void dkgl_glDisableVertexAttribArray(GLuint index) {
  if (index < MAX_ATTR) D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0].a[index].enabled = 0;
}

void dkgl_glEnableVertexAttribArray(GLuint index) {
  if (index < MAX_ATTR) D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0].a[index].enabled = 1;
}

void dkgl_glDiscardFramebufferEXT(GLenum target, GLsizei numAttachments, const GLenum *attachments) {
  (void)target; (void)numAttachments; (void)attachments;
}

void dkgl_glInvalidateFramebuffer(GLenum target, GLsizei numAttachments, const GLenum *attachments) {
  (void)target; (void)numAttachments; (void)attachments;
}

void dkgl_glDrawArrays(GLenum mode, GLint first, GLsizei count) {
  if (count <= 0 || !D.cur_prog) return;
  /* Ensure ring buffers have headroom BEFORE binding state so flush_midframe() never fires mid-draw */
  if (D.vtx_used + (1024 * 1024) > VTX_MEM_SZ || D.ubo_used + (64 * 1024) > UBO_MEM_SZ) flush_midframe();
  sync_state_before_draw();
  bind_vertex_inputs((uint32_t)(first + count));
  dkCmdBufDraw(D.cmdbuf, gl_prim(mode), (uint32_t)count, 1, (uint32_t)first, 0);
}

void dkgl_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices) {
  if (count <= 0 || !D.cur_prog) return;
  /* Ensure ring buffers have headroom BEFORE binding state so flush_midframe() never fires mid-draw */
  if (D.vtx_used + (1024 * 1024) > VTX_MEM_SZ || D.ubo_used + (64 * 1024) > UBO_MEM_SZ) flush_midframe();
  sync_state_before_draw();
  dk_vao *v = &D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0];

  DkIdxFormat ifmt = (type == GL_UNSIGNED_BYTE) ? DkIdxFormat_Uint8 : (type == GL_UNSIGNED_INT) ? DkIdxFormat_Uint32 : DkIdxFormat_Uint16;
  uint32_t isz = (type == GL_UNSIGNED_BYTE) ? 1u : (type == GL_UNSIGNED_INT) ? 4u : 2u;

  DkGpuAddr idx_gpu = 0;
  uint32_t max_v = 0;
  int need_max_v = 0;
  dk_prog *p = &D.progs[D.cur_prog];
  for (int i = 0; i < MAX_ATTR; ++i)
    if ((p->input_mask & (1u << i)) && v->a[i].enabled && !v->a[i].buf) need_max_v = 1;

  if (v->elem_buf && v->elem_buf < MAX_BUF && D.bufs[v->elem_buf].alive) {
    dk_buf *eb = &D.bufs[v->elem_buf];
    uintptr_t ioff = (uintptr_t)indices;
    idx_gpu = eb->gpu + ioff;
    if (need_max_v && eb->cpu && ioff + (uint32_t)count * isz <= eb->size) {
      const uint8_t *src = eb->cpu + ioff;
      for (GLsizei i = 0; i < count; ++i) {
        uint32_t val = isz == 1 ? src[i] : isz == 2 ? ((const uint16_t *)src)[i] : ((const uint32_t *)src)[i];
        if (val + 1 > max_v) max_v = val + 1;
      }
    }
  } else if (indices) {
    uint32_t total = (uint32_t)count * isz;
    uint8_t *cpu;
    vtx_alloc(total, 16, &cpu, &idx_gpu);
    memcpy(cpu, indices, total);
    if (need_max_v) {
      for (GLsizei i = 0; i < count; ++i) {
        uint32_t val = isz == 1 ? ((const uint8_t *)indices)[i] : isz == 2 ? ((const uint16_t *)indices)[i] : ((const uint32_t *)indices)[i];
        if (val + 1 > max_v) max_v = val + 1;
      }
    }
  } else {
    return;
  }

  bind_vertex_inputs(max_v);
  dkCmdBufBindIdxBuffer(D.cmdbuf, ifmt, idx_gpu);
  dkCmdBufDrawIndexed(D.cmdbuf, gl_prim(mode), (uint32_t)count, 1, 0, 0, 0);
}

void dkgl_glFinish(void) { flush_midframe(); }
void dkgl_glFlush(void)  {}

void dkgl_glFramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer) {
  (void)target; (void)renderbuffertarget;
  if (!D.cur_fbo || D.cur_fbo >= MAX_FBO) return;
  if (attachment == GL_COLOR_ATTACHMENT0) { D.fbos[D.cur_fbo].color_rbo = renderbuffer; D.fbos[D.cur_fbo].color_tex = 0; }
  else if (attachment == GL_DEPTH_ATTACHMENT) D.fbos[D.cur_fbo].depth_rbo = renderbuffer;
  else if (attachment == GL_STENCIL_ATTACHMENT) D.fbos[D.cur_fbo].stencil_rbo = renderbuffer;
  D.dirty |= DIRTY_RT;
}

void dkgl_glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level) {
  (void)target; (void)textarget; (void)level;
  if (!D.cur_fbo || D.cur_fbo >= MAX_FBO) return;
  if (attachment == GL_COLOR_ATTACHMENT0) {
    D.fbos[D.cur_fbo].color_tex = texture;
    D.fbos[D.cur_fbo].color_rbo = 0;
    if (texture && texture < MAX_TEX && D.texs[texture].has_image && !D.texs[texture].is_rt) {
      /* Upgrade texture to RGBA8 UsageRender + Usage2DEngine with 1 mip level */
      tex_alloc_image(texture, DkImageFormat_RGBA8_Unorm, D.texs[texture].w, D.texs[texture].h, 1, 0, 1, NULL);
    }
    D.dirty |= DIRTY_RT;
  }
}

void dkgl_glFrontFace(GLenum mode) {
  if (D.front_face != mode) { D.front_face = mode; D.dirty |= DIRTY_RAST; }
}

void dkgl_glGenBuffers(GLsizei n, GLuint *buffers) {
  for (GLsizei i = 0; i < n; ++i) {
    buffers[i] = 0;
    for (int id = 1; id < MAX_BUF; ++id)
      if (!D.bufs[id].alive) { memset(&D.bufs[id], 0, sizeof(dk_buf)); D.bufs[id].alive = 1; buffers[i] = (GLuint)id; break; }
  }
}

void dkgl_glGenFramebuffers(GLsizei n, GLuint *framebuffers) {
  for (GLsizei i = 0; i < n; ++i) {
    framebuffers[i] = 0;
    for (int id = 1; id < MAX_FBO; ++id)
      if (!D.fbos[id].alive) { memset(&D.fbos[id], 0, sizeof(dk_fbo)); D.fbos[id].alive = 1; framebuffers[i] = (GLuint)id; break; }
  }
}

void dkgl_glGenRenderbuffers(GLsizei n, GLuint *renderbuffers) {
  for (GLsizei i = 0; i < n; ++i) {
    renderbuffers[i] = 0;
    for (int id = 1; id < MAX_RBO; ++id)
      if (!D.rbos[id].alive) { memset(&D.rbos[id], 0, sizeof(dk_rbo)); D.rbos[id].alive = 1; renderbuffers[i] = (GLuint)id; break; }
  }
}

void dkgl_glGenTextures(GLsizei n, GLuint *textures) {
  for (GLsizei i = 0; i < n; ++i) {
    textures[i] = 0;
    int start = D.tex_next_id;
    if (start < 1 || start >= MAX_TEX) start = 1;
    int found = 0;
    for (int step = 0; step < MAX_TEX - 1; ++step) {
      int id = start + step;
      if (id >= MAX_TEX) id -= (MAX_TEX - 1);
      if (!D.texs[id].alive) {
        tex_init_defaults((GLuint)id);
        textures[i] = (GLuint)id;
        D.tex_next_id = (id + 1 < MAX_TEX) ? (id + 1) : 1;
        found = 1;
        break;
      }
    }
    if (!found) {
      int pending = 0;
      for (int s = 0; s < FB_N; ++s) pending += D.n_tex_defer[s];
      if (pending > 0) {
        flush_midframe();
        for (int id = 1; id < MAX_TEX; ++id) {
          if (!D.texs[id].alive) {
            tex_init_defaults((GLuint)id);
            textures[i] = (GLuint)id;
            D.tex_next_id = (id + 1 < MAX_TEX) ? (id + 1) : 1;
            break;
          }
        }
      }
    }
  }
}

void dkgl_glGenerateMipmap(GLenum target) {
  if (D.ready) flush_uploads();
  int is_cube = (target == GL_TEXTURE_CUBE_MAP);
  GLuint id = is_cube ? D.tex_cube[D.active_unit] : D.tex_2d[D.active_unit];
  if (!id || id >= MAX_TEX || !D.texs[id].has_image || is_cube) return;
  dk_tex *t = &D.texs[id];
  if (t->mips <= 1 && t->is_rt) { /* made to be drawn to, with one level (a livery's page): a new image with all of them, the drawing copied over */
    DkImage from = t->img; /* (its memory is freed only when the GPU is through with this frame) */
    DkImageView fv = t->view;
    fv.pImage = &from;
    tex_alloc_image(id, t->fmt, t->w, t->h, calc_mips(t->w, t->h), 0, 0, NULL);
    if (!t->has_image) return;
    DkImageView tv = t->view;
    tv.mipLevelOffset = 0; tv.mipLevelCount = 1;
    DkImageRect all = { 0, 0, 0, (uint32_t)t->w, (uint32_t)t->h, 1 };
    dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
    dkCmdBufBlitImage(D.cmdbuf, &fv, &all, &tv, &all, DkBlitFlag_FilterNearest, 0);
  }
  if (t->mips <= 1) return;
  int mw = t->w, mh = t->h;
  for (int m = 1; m < t->mips; ++m) {
    int nw = mw > 1 ? mw >> 1 : 1;
    int nh = mh > 1 ? mh >> 1 : 1;
    DkImageView sv = t->view, dv = t->view;
    sv.mipLevelOffset = (uint8_t)(m - 1); sv.mipLevelCount = 1;
    dv.mipLevelOffset = (uint8_t)m;       dv.mipLevelCount = 1;
    DkImageRect sr = { 0, 0, 0, (uint32_t)mw, (uint32_t)mh, 1 };
    DkImageRect dr = { 0, 0, 0, (uint32_t)nw, (uint32_t)nh, 1 };
    dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
    dkCmdBufBlitImage(D.cmdbuf, &sv, &sr, &dv, &dr, DkBlitFlag_FilterLinear, 0);
    mw = nw; mh = nh;
  }
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
}

void dkgl_glGetBooleanv(GLenum pname, GLboolean *data) {
  if (!data) return;
  switch (pname) {
    case GL_DEPTH_TEST: *data = D.depth_test != 0; break;
    case GL_BLEND:      *data = D.blend_on != 0; break;
    case GL_CULL_FACE:  *data = D.cull_on != 0; break;
    case GL_DEPTH_WRITEMASK: *data = D.depth_mask != 0; break;
    default:            *data = GL_FALSE; break;
  }
}

GLenum dkgl_glGetError(void) { return GL_NO_ERROR; }

void dkgl_glGetFloatv(GLenum pname, GLfloat *data) {
  if (!data) return;
  if (pname == GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT) *data = 16.0f;
  else *data = 0.0f;
}

void dkgl_glGetIntegerv(GLenum pname, GLint *data) {
  if (!data) return;
  switch (pname) {
    case GL_CURRENT_PROGRAM:       *data = (GLint)D.cur_prog; break;
    case GL_FRAMEBUFFER_BINDING:   *data = (GLint)D.cur_fbo; break;
    case GL_DEPTH_FUNC:            *data = (GLint)D.depth_func; break;
    case GL_BLEND_SRC_RGB:
    case GL_BLEND_SRC_ALPHA:       *data = (GLint)D.blend_src; break;
    case GL_BLEND_DST_RGB:
    case GL_BLEND_DST_ALPHA:       *data = (GLint)D.blend_dst; break;
    case GL_CULL_FACE_MODE:        *data = (GLint)D.cull_face; break;
    case GL_FRONT_FACE:            *data = (GLint)D.front_face; break;
    case GL_ACTIVE_TEXTURE:        *data = (GLint)(GL_TEXTURE0 + D.active_unit); break;
    case GL_TEXTURE_BINDING_2D:    *data = (GLint)D.tex_2d[D.active_unit]; break;
    case GL_TEXTURE_BINDING_CUBE_MAP: *data = (GLint)D.tex_cube[D.active_unit]; break;
    case GL_ARRAY_BUFFER_BINDING:  *data = (GLint)D.cur_arr_buf; break;
    case GL_ELEMENT_ARRAY_BUFFER_BINDING: *data = (GLint)D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0].elem_buf; break;
    case GL_SCISSOR_BOX:           data[0] = D.sc_x; data[1] = D.sc_y; data[2] = D.sc_w; data[3] = D.sc_h; break;
    case GL_MAX_TEXTURE_SIZE:      *data = 4096; break;
    case GL_MAX_CUBE_MAP_TEXTURE_SIZE: *data = 2048; break;
    case GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS:
    case GL_MAX_TEXTURE_IMAGE_UNITS: *data = MAX_TEX_UNITS; break;
    case GL_MAX_SAMPLES:           *data = 1; break;
    case GL_VIEWPORT:              data[0] = D.vp_x; data[1] = D.vp_y; data[2] = D.vp_w; data[3] = D.vp_h; break;
    case GL_RED_BITS:
    case GL_GREEN_BITS:
    case GL_BLUE_BITS:
    case GL_ALPHA_BITS:            *data = 8; break;
    case GL_DEPTH_BITS:            *data = 24; break;
    case GL_STENCIL_BITS:          *data = 8; break;
    default:                       *data = 0; break;
  }
}

GLboolean dkgl_glIsEnabled(GLenum cap) {
  switch (cap) {
    case GL_DEPTH_TEST:   return D.depth_test != 0;
    case GL_CULL_FACE:    return D.cull_on != 0;
    case GL_BLEND:        return D.blend_on != 0;
    case GL_SCISSOR_TEST: return D.sc_on != 0;
    case GL_STENCIL_TEST: return D.stencil_on != 0;
    default:              return GL_FALSE;
  }
}

const GLubyte *dkgl_glGetString(GLenum name) {
  switch (name) {
    case GL_VENDOR:     return (const GLubyte *)"Fura3DXPlus";
    case GL_RENDERER:   return (const GLubyte *)"deko3d (Tegra X1 Maxwell)";
    case GL_VERSION:    return (const GLubyte *)"OpenGL ES 2.0 dkgl";
    case GL_EXTENSIONS: return (const GLubyte *)"GL_OES_vertex_array_object GL_EXT_texture_filter_anisotropic GL_KHR_texture_compression_astc_ldr GL_EXT_texture_compression_s3tc GL_OES_packed_depth_stencil";
    default:            return (const GLubyte *)"";
  }
}

GLint dkgl_glGetUniformLocation(GLuint program, const GLchar *name) {
  if (!program || program >= MAX_PROG || !D.progs[program].alive || !name) return -1;
  dk_prog *p = &D.progs[program];
  for (int i = 0; i < p->n_unif; ++i)
    if (!strcmp(p->unif[i].name, name)) return (GLint)i;
  return -1;
}

void dkgl_glPixelStorei(GLenum pname, GLint param) {
  if (pname == GL_UNPACK_ALIGNMENT && (param == 1 || param == 2 || param == 4 || param == 8))
    D.unpack_align = param;
}

void dkgl_glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels) {
  if (D.ready) flush_uploads();
  (void)format; (void)type;
  if (!pixels || width <= 0 || height <= 0) return;
  DkImageView const *cv = NULL, *dv = NULL;
  get_fbo_views(D.cur_fbo, &cv, &dv, NULL, NULL);
  if (!cv) return;
  uint32_t sz = (uint32_t)(width * height * 4);
  uint8_t *cpu; DkGpuAddr gpu;
  vtx_alloc(sz, 16, &cpu, &gpu);
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_Fragments, DkInvalidateFlags_Image);
  DkImageRect rc = { (uint32_t)x, (uint32_t)y, 0, (uint32_t)width, (uint32_t)height, 1 };
  DkCopyBuf cb = { gpu, 0, 0 };
  dkCmdBufCopyImageToBuffer(D.cmdbuf, cv, &rc, &cb, 0);
  flush_midframe();
  memcpy(pixels, cpu, sz);
}

void dkgl_glRenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height) {
  (void)target;
  if (!D.cur_rbo || D.cur_rbo >= MAX_RBO || width <= 0 || height <= 0) return;
  dk_rbo *r = &D.rbos[D.cur_rbo];
  DkImageFormat fmt;
  if (internalformat == GL_RGB565) fmt = DkImageFormat_RGB565_Unorm;
  else if (internalformat == GL_RGBA || internalformat == GL_RGBA8_OES || internalformat == GL_RGB || internalformat == GL_RGBA4 || internalformat == GL_RGB5_A1)
    fmt = DkImageFormat_RGBA8_Unorm;
  else fmt = DkImageFormat_Z24S8;
  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, D.dev);
  lm.flags = DkImageFlags_UsageRender;
  lm.format = fmt;
  lm.dimensions[0] = (uint32_t)width;
  lm.dimensions[1] = (uint32_t)height;
  DkImageLayout lay;
  dkImageLayoutInitialize(&lay, &lm);
  if (r->has_image && r->sz > 0) {
    defer_img_free(r->slab, r->off, r->sz);
    r->has_image = 0;
    r->sz = 0;
  }
  DkMemBlock mb; int sl = -1; uint32_t off;
  uint32_t isz = (uint32_t)dkImageLayoutGetSize(&lay);
  if (img_slab_alloc(isz, dkImageLayoutGetAlignment(&lay), &sl, &mb, &off) != 0) return;
  dkImageInitialize(&r->img, &lay, mb, off);
  dkImageViewDefaults(&r->view, &r->img);
  r->has_image = 1;
  r->slab = sl; r->off = off; r->sz = isz;
  r->w = width; r->h = height; r->fmt = fmt;
}

void dkgl_glRenderbufferStorageMultisample(GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height) {
  (void)samples;
  dkgl_glRenderbufferStorage(target, internalformat, width, height);
}

void dkgl_glScissor(GLint x, GLint y, GLsizei width, GLsizei height) {
  if (D.sc_x != x || D.sc_y != y || D.sc_w != width || D.sc_h != height) {
    D.sc_x = x; D.sc_y = y; D.sc_w = width; D.sc_h = height; D.dirty |= DIRTY_SCISSOR;
  }
}

void dkgl_glStencilFunc(GLenum func, GLint ref, GLuint mask) {
  if (D.stencil_func != func) { D.stencil_func = func; D.dirty |= DIRTY_DS; }
  if (D.stencil_ref != ref || D.stencil_rmask != mask) {
    D.stencil_ref = ref; D.stencil_rmask = mask; D.dirty |= DIRTY_STENCIL;
  }
}

void dkgl_glStencilMask(GLuint mask) {
  if (D.stencil_wmask != mask) { D.stencil_wmask = mask; D.dirty |= DIRTY_STENCIL; }
}

void dkgl_glStencilOp(GLenum sfail, GLenum dpfail, GLenum dppass) {
  if (D.stencil_sfail != sfail || D.stencil_dpfail != dpfail || D.stencil_dppass != dppass) {
    D.stencil_sfail = sfail; D.stencil_dpfail = dpfail; D.stencil_dppass = dppass; D.dirty |= DIRTY_DS;
  }
}

void dkgl_glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *data) {
  (void)internalformat; (void)border;
  int is_cube = (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z);
  GLuint id = is_cube ? D.tex_cube[D.active_unit] : D.tex_2d[D.active_unit];
  if (!id || id >= MAX_TEX || width <= 0 || height <= 0) return;

  DkImageFormat fmt = DkImageFormat_RGBA8_Unorm;
  DkImageSwizzle sw[4] = { DkImageSwizzle_Red, DkImageSwizzle_Green, DkImageSwizzle_Blue, DkImageSwizzle_Alpha };
  int dst_bpp = 4;
  int expand = 0; /* 0: direct copy, 1: RGB->RGBA, 2: 4444->RGBA, 3: 5551->RGBA */

  if (type == GL_UNSIGNED_SHORT_5_6_5) {
    fmt = DkImageFormat_RGB565_Unorm; dst_bpp = 2;
    /* OpenGL GL_UNSIGNED_SHORT_5_6_5 has R in bits 15..11 and B in bits 4..0; Maxwell RGB565_Unorm is reversed. */
    sw[0] = DkImageSwizzle_Blue; sw[1] = DkImageSwizzle_Green; sw[2] = DkImageSwizzle_Red; sw[3] = DkImageSwizzle_One;
  } else if (type == GL_UNSIGNED_SHORT_4_4_4_4) {
    fmt = DkImageFormat_RGBA8_Unorm; dst_bpp = 4; expand = 2;
  } else if (type == GL_UNSIGNED_SHORT_5_5_5_1) {
    fmt = DkImageFormat_RGBA8_Unorm; dst_bpp = 4; expand = 3;
  } else if (format == GL_ALPHA) {
    fmt = DkImageFormat_R8_Unorm; dst_bpp = 1;
    sw[0] = DkImageSwizzle_Zero; sw[1] = DkImageSwizzle_Zero; sw[2] = DkImageSwizzle_Zero; sw[3] = DkImageSwizzle_Red;
  } else if (format == GL_LUMINANCE) {
    fmt = DkImageFormat_R8_Unorm; dst_bpp = 1;
    sw[0] = DkImageSwizzle_Red; sw[1] = DkImageSwizzle_Red; sw[2] = DkImageSwizzle_Red; sw[3] = DkImageSwizzle_One;
  } else if (format == GL_LUMINANCE_ALPHA) {
    fmt = DkImageFormat_RG8_Unorm; dst_bpp = 2;
    sw[0] = DkImageSwizzle_Red; sw[1] = DkImageSwizzle_Red; sw[2] = DkImageSwizzle_Red; sw[3] = DkImageSwizzle_Green;
  } else if (format == GL_RGB) {
    fmt = DkImageFormat_RGBA8_Unorm; dst_bpp = 4; expand = 1;
  }

  dk_tex *t = &D.texs[id];
  int is_rt = (!is_cube && data == NULL);
  if (is_rt && fmt == DkImageFormat_RGB565_Unorm) {
    /* Offscreen render targets (e.g. radial blur FBO) use clean RGBA8 with identity swizzle */
    fmt = DkImageFormat_RGBA8_Unorm;
    dst_bpp = 4;
    sw[0] = DkImageSwizzle_Red; sw[1] = DkImageSwizzle_Green; sw[2] = DkImageSwizzle_Blue; sw[3] = DkImageSwizzle_Alpha;
  }
  int mips = is_rt ? 1 : calc_mips(width, height);
  if (level == 0 && (!t->has_image || t->w != width || t->h != height || t->fmt != fmt || t->is_cube != is_cube || t->is_rt != is_rt)) {
    tex_alloc_image(id, fmt, width, height, mips, is_cube, is_rt, sw);
  }
  if (!t->has_image || !data || level >= t->mips) return;

  uint32_t dst_row = (uint32_t)width * (uint32_t)dst_bpp;
  uint32_t total = dst_row * (uint32_t)height;
  uint8_t *cpu; DkGpuAddr gpu;
  vtx_alloc(total, 16, &cpu, &gpu);

  int src_bpp = (expand == 1) ? 3 : (expand == 2 || expand == 3) ? 2 : dst_bpp;
  uint32_t src_stride = ALIGN_UP((uint32_t)width * (uint32_t)src_bpp, (uint32_t)D.unpack_align);
  const uint8_t *src = (const uint8_t *)data;
  for (int y = 0; y < height; ++y) {
    const uint8_t *sr = src + (size_t)y * src_stride;
    uint8_t *dr = cpu + (size_t)y * dst_row;
    if (expand == 0) {
      memcpy(dr, sr, dst_row);
    } else if (expand == 1) {
      for (int x = 0; x < width; ++x) {
        dr[x * 4 + 0] = sr[x * 3 + 0];
        dr[x * 4 + 1] = sr[x * 3 + 1];
        dr[x * 4 + 2] = sr[x * 3 + 2];
        dr[x * 4 + 3] = 255;
      }
    } else if (expand == 2) {
      const uint16_t *p = (const uint16_t *)sr;
      for (int x = 0; x < width; ++x) {
        uint16_t v = p[x];
        dr[x * 4 + 0] = (uint8_t)(((v >> 12) & 0xF) * 17);
        dr[x * 4 + 1] = (uint8_t)(((v >> 8) & 0xF) * 17);
        dr[x * 4 + 2] = (uint8_t)(((v >> 4) & 0xF) * 17);
        dr[x * 4 + 3] = (uint8_t)((v & 0xF) * 17);
      }
    } else {
      const uint16_t *p = (const uint16_t *)sr;
      for (int x = 0; x < width; ++x) {
        uint16_t v = p[x];
        dr[x * 4 + 0] = (uint8_t)(((v >> 11) & 0x1F) * 255 / 31);
        dr[x * 4 + 1] = (uint8_t)(((v >> 6) & 0x1F) * 255 / 31);
        dr[x * 4 + 2] = (uint8_t)(((v >> 1) & 0x1F) * 255 / 31);
        dr[x * 4 + 3] = (v & 1) ? 255 : 0;
      }
    }
  }

  DkImageView v = t->view;
  v.mipLevelOffset = (uint8_t)level;
  v.mipLevelCount = 1;
  DkCopyBuf cb = { gpu, 0, 0 };
  DkImageRect rc = { 0, 0, is_cube ? (uint32_t)(target - GL_TEXTURE_CUBE_MAP_POSITIVE_X) : 0u, (uint32_t)width, (uint32_t)height, 1 };
  dkCmdBufCopyBufferToImage(D.cmdbuf, &cb, &v, &rc, 0);
  upload_barrier();
}

void dkgl_glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *data) {
  (void)target; (void)type;
  GLuint id = D.tex_2d[D.active_unit];
  if (!id || id >= MAX_TEX || !D.texs[id].has_image || !data || width <= 0 || height <= 0) return;
  dk_tex *t = &D.texs[id];
  if (level >= t->mips) return;
  int expand_rgb = (format == GL_RGB && t->fmt == DkImageFormat_RGBA8_Unorm);
  int dst_bpp = (t->fmt == DkImageFormat_R8_Unorm) ? 1 : (t->fmt == DkImageFormat_RG8_Unorm || t->fmt == DkImageFormat_RGB565_Unorm) ? 2 : 4;
  int src_bpp = expand_rgb ? 3 : dst_bpp;
  uint32_t dst_row = (uint32_t)width * (uint32_t)dst_bpp;
  uint32_t src_stride = ALIGN_UP((uint32_t)width * (uint32_t)src_bpp, (uint32_t)D.unpack_align);
  uint32_t total = dst_row * (uint32_t)height;
  uint8_t *cpu; DkGpuAddr gpu;
  vtx_alloc(total, 16, &cpu, &gpu);
  const uint8_t *src = (const uint8_t *)data;
  for (int y = 0; y < height; ++y) {
    const uint8_t *sr = src + (size_t)y * src_stride;
    uint8_t *dr = cpu + (size_t)y * dst_row;
    if (!expand_rgb) memcpy(dr, sr, dst_row);
    else {
      for (int x = 0; x < width; ++x) {
        dr[x * 4 + 0] = sr[x * 3 + 0];
        dr[x * 4 + 1] = sr[x * 3 + 1];
        dr[x * 4 + 2] = sr[x * 3 + 2];
        dr[x * 4 + 3] = 255;
      }
    }
  }
  DkImageView v = t->view;
  v.mipLevelOffset = (uint8_t)level;
  v.mipLevelCount = 1;
  DkCopyBuf cb = { gpu, 0, 0 };
  DkImageRect rc = { (uint32_t)xoffset, (uint32_t)yoffset, 0, (uint32_t)width, (uint32_t)height, 1 };
  dkCmdBufCopyBufferToImage(D.cmdbuf, &cb, &v, &rc, 0);
  upload_barrier();
}

void dkgl_glTexParameterf(GLenum target, GLenum pname, GLfloat param) {
  GLuint id = (target == GL_TEXTURE_CUBE_MAP) ? D.tex_cube[D.active_unit] : D.tex_2d[D.active_unit];
  if (!id || id >= MAX_TEX) return;
  if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT) {
    D.texs[id].aniso = param;
    D.texs[id].samp_dirty = 1;
  } else {
    dkgl_glTexParameteri(target, pname, (GLint)param);
  }
}

void dkgl_glTexParameteri(GLenum target, GLenum pname, GLint param) {
  GLuint id = (target == GL_TEXTURE_CUBE_MAP) ? D.tex_cube[D.active_unit] : D.tex_2d[D.active_unit];
  if (!id || id >= MAX_TEX) return;
  dk_tex *t = &D.texs[id];
  switch (pname) {
    case GL_TEXTURE_MIN_FILTER: t->min_f = (GLenum)param; t->samp_dirty = 1; break;
    case GL_TEXTURE_MAG_FILTER: t->mag_f = (GLenum)param; t->samp_dirty = 1; break;
    case GL_TEXTURE_WRAP_S:     t->wrap_s = (GLenum)param; t->samp_dirty = 1; break;
    case GL_TEXTURE_WRAP_T:     t->wrap_t = (GLenum)param; t->samp_dirty = 1; break;
    default: break;
  }
}

static void unif_write(GLint loc, const void *src, size_t sz) {
  if (loc < 0 || !D.cur_prog || D.cur_prog >= MAX_PROG) return;
  dk_prog *p = &D.progs[D.cur_prog];
  if (!p->alive || loc >= p->n_unif) return;
  dk_unif *u = &p->unif[loc];
  if (u->code >= 7) return;
  if (u->off + (int)sz <= (int)sizeof(p->ubo)) {
    memcpy(p->ubo + u->off, src, sz);
    p->ubo_dirty = 1;
  }
}

void dkgl_glUniform1f(GLint loc, GLfloat v0) { unif_write(loc, &v0, 4); }
void dkgl_glUniform1i(GLint loc, GLint v0) {
  if (loc < 0 || !D.cur_prog || D.cur_prog >= MAX_PROG) return;
  dk_prog *p = &D.progs[D.cur_prog];
  if (!p->alive || loc >= p->n_unif) return;
  dk_unif *u = &p->unif[loc];
  if (u->code == 7 || u->code == 8) {
    if (u->off >= 0 && u->off < 16) p->samp_unit[u->off] = v0;
  } else {
    unif_write(loc, &v0, 4);
  }
}
void dkgl_glUniform2f(GLint loc, GLfloat v0, GLfloat v1) { float v[2] = { v0, v1 }; unif_write(loc, v, 8); }
void dkgl_glUniform3f(GLint loc, GLfloat v0, GLfloat v1, GLfloat v2) { float v[3] = { v0, v1, v2 }; unif_write(loc, v, 12); }
void dkgl_glUniform3fv(GLint loc, GLsizei count, const GLfloat *value) {
  if (count <= 0 || !value) return;
  unif_write(loc, value, 12);
}
void dkgl_glUniform4f(GLint loc, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3) { float v[4] = { v0, v1, v2, v3 }; unif_write(loc, v, 16); }
void dkgl_glUniform4fv(GLint loc, GLsizei count, const GLfloat *value) {
  if (count <= 0 || !value) return;
  unif_write(loc, value, (size_t)count * 16);
}
void dkgl_glUniformMatrix4fv(GLint loc, GLsizei count, GLboolean transpose, const GLfloat *value) {
  (void)transpose;
  if (count <= 0 || !value) return;
  unif_write(loc, value, (size_t)count * 64);
}

void dkgl_glUseProgram(GLuint program) {
  if (D.cur_prog != program) { D.cur_prog = program; D.dirty |= DIRTY_PROG; }
}

void dkgl_glVertexAttrib4f(GLuint index, GLfloat x, GLfloat y, GLfloat z, GLfloat w) {
  if (index < MAX_ATTR) {
    D.attr_const[index][0] = x; D.attr_const[index][1] = y;
    D.attr_const[index][2] = z; D.attr_const[index][3] = w;
  }
}

void dkgl_glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer) {
  if (index >= MAX_ATTR) return;
  dk_attr *a = &D.vaos[D.cur_vao < MAX_VAO ? D.cur_vao : 0].a[index];
  a->size = size; a->type = type; a->norm = normalized; a->stride = stride;
  a->ptr = pointer; a->buf = D.cur_arr_buf;
}

void dkgl_glViewport(GLint x, GLint y, GLsizei width, GLsizei height) {
  if (D.vp_x != x || D.vp_y != y || D.vp_w != width || D.vp_h != height) {
    D.vp_x = x; D.vp_y = y; D.vp_w = width; D.vp_h = height; D.dirty |= DIRTY_VP;
  }
}

void dkgl_glGenVertexArraysOES(GLsizei n, GLuint *arrays) {
  for (GLsizei i = 0; i < n; ++i) {
    arrays[i] = 0;
    for (int id = 1; id < MAX_VAO; ++id)
      if (!D.vaos[id].alive) { memset(&D.vaos[id], 0, sizeof(dk_vao)); D.vaos[id].alive = 1; arrays[i] = (GLuint)id; break; }
  }
}

void dkgl_glBindVertexArrayOES(GLuint array) {
  if (array < MAX_VAO) D.cur_vao = array;
}

void dkgl_glDeleteVertexArraysOES(GLsizei n, const GLuint *arrays) {
  for (GLsizei i = 0; i < n; ++i)
    if (arrays[i] && arrays[i] < MAX_VAO) D.vaos[arrays[i]].alive = 0;
}

void dkgl_glBlitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1, GLbitfield mask, GLenum filter) {
  if (D.ready) flush_uploads();
  if (!(mask & GL_COLOR_BUFFER_BIT)) return;
  DkImageView const *scv = NULL, *sdv = NULL, *dcv = NULL, *ddv = NULL;
  get_fbo_views(D.cur_read_fbo, &scv, &sdv, NULL, NULL);
  get_fbo_views(D.cur_fbo, &dcv, &ddv, NULL, NULL);
  if (!scv || !dcv) return;
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
  DkImageRect sr = { (uint32_t)sx0, (uint32_t)sy0, 0, (uint32_t)(sx1 - sx0), (uint32_t)(sy1 - sy0), 1 };
  DkImageRect dr = { (uint32_t)dx0, (uint32_t)dy0, 0, (uint32_t)(dx1 - dx0), (uint32_t)(dy1 - dy0), 1 };
  uint32_t flags = (filter == GL_LINEAR) ? DkBlitFlag_FilterLinear : DkBlitFlag_FilterNearest;
  dkCmdBufBlitImage(D.cmdbuf, scv, &sr, dcv, &dr, flags, 0);
  dkCmdBufBarrier(D.cmdbuf, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
}

/* Stub unused GLSL runtime compiler symbols (referenced by movie.c attract helper)
 * and unused EGL symbols referenced by libSDL2.a's SDL_egl.o (never called since WMMT_DK
 * does not initialize SDL_INIT_VIDEO), allowing us to omit all ~10 MB of switch-mesa. */
#undef glCreateShader
#undef glShaderSource
#undef glCompileShader
#undef glCreateProgram
#undef glAttachShader
#undef glBindAttribLocation
#undef glLinkProgram
#undef eglGetProcAddress
GLuint glCreateShader(GLenum t) { (void)t; return 0; }
void glShaderSource(GLuint s, GLsizei c, const GLchar *const *str, const GLint *l) { (void)s; (void)c; (void)str; (void)l; }
void glCompileShader(GLuint s) { (void)s; }
GLuint glCreateProgram(void) { return 0; }
void glAttachShader(GLuint p, GLuint s) { (void)p; (void)s; }
void glBindAttribLocation(GLuint p, GLuint i, const GLchar *n) { (void)p; (void)i; (void)n; }
void glLinkProgram(GLuint p) { (void)p; }

void *eglGetDisplay(void *d) { (void)d; return NULL; }
void *eglGetPlatformDisplay(unsigned p, void *d, const intptr_t *a) { (void)p; (void)d; (void)a; return NULL; }
unsigned eglInitialize(void *d, int *ma, int *mi) { (void)d; (void)ma; (void)mi; return 0; }
unsigned eglTerminate(void *d) { (void)d; return 0; }
const char *eglQueryString(void *d, int n) { (void)d; (void)n; return ""; }
int eglGetError(void) { return 0x3000; }
unsigned eglChooseConfig(void *d, const int *a, void **c, int cs, int *nc) { (void)d; (void)a; (void)c; (void)cs; (void)nc; return 0; }
unsigned eglGetConfigAttrib(void *d, void *c, int a, int *v) { (void)d; (void)c; (void)a; (void)v; return 0; }
void *eglCreateWindowSurface(void *d, void *c, void *w, const int *a) { (void)d; (void)c; (void)w; (void)a; return NULL; }
void *eglCreatePbufferSurface(void *d, void *c, const int *a) { (void)d; (void)c; (void)a; return NULL; }
unsigned eglDestroySurface(void *d, void *s) { (void)d; (void)s; return 0; }
void *eglCreateContext(void *d, void *c, void *sh, const int *a) { (void)d; (void)c; (void)sh; (void)a; return NULL; }
unsigned eglDestroyContext(void *d, void *c) { (void)d; (void)c; return 0; }
unsigned eglMakeCurrent(void *d, void *dr, void *rd, void *c) { (void)d; (void)dr; (void)rd; (void)c; return 0; }
unsigned eglSwapBuffers(void *d, void *s) { (void)d; (void)s; return 0; }
unsigned eglSwapInterval(void *d, int i) { (void)d; (void)i; return 0; }
unsigned eglBindAPI(unsigned a) { (void)a; return 0; }
unsigned eglQueryAPI(void) { return 0; }
unsigned eglWaitGL(void) { return 0; }
unsigned eglWaitNative(int e) { (void)e; return 0; }
void (*eglGetProcAddress(const char *n))(void) { return dkgl_get_proc(n); }
