/* glcore: the GLES2 subset the game uses (platform/switch/dkgl.h's list), split in two. glcore.c keeps
 * the objects and the state; a backend (ps3/rsxgl.c, psp/gugl.c) stores the pixels and draws. */
#ifndef GLCORE_H
#define GLCORE_H
#define GL_GLEXT_PROTOTYPES
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <stdint.h>

#ifndef GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif

GLuint glc_program(const char *vs, const char *fs, const char **attribs, int n_attribs);
#define eglGetProcAddress(n) ((void *)0) /* no blit, no multisampling: the game goes without */

#define GLC_ATTRS 8
#define GLC_UNITS 8

typedef struct {
  char name[16];
  int type;     /* floats: 1 2 3 4 16; 0 a sampler2D, -1 a samplerCube */
  int unit;     /* a sampler: its place in the fragment shader's order */
  int be_v, be_f; /* the backend's own places for it, -1 none */
  float v[16];
} glc_uni;

typedef struct {
  uint64_t key;
  int n, n_samp;
  glc_uni u[24];
  uint32_t vdirty, fdirty; /* uniforms changed since the backend last sent them */
  void *be;
} glc_prog;

typedef struct {
  GLuint id;
  int w, h, levels, cube, odd; /* odd: a cube with faces of two sizes, black as GL has it (Nagoya's first) */
  GLenum fmt, type; /* GL_RGB... with GL_UNSIGNED_...; a compressed format has type 0 */
  GLenum min, mag, ws, wt;
  int rt;         /* made without pixels: something is drawn or copied into it */
  uint32_t rev;   /* changes with the storage or the parameters */
  struct { void *mem; uint32_t off, size, pitch, aux; } be;
} glc_tex;

typedef struct { uint32_t size; void *mem; uint32_t off; } glc_buf;
typedef struct { GLuint buf; GLint size; GLenum type; uint8_t norm, on; GLsizei stride; const uint8_t *ptr; } glc_attr;
typedef struct { glc_attr a[GLC_ATTRS]; GLuint ebo; } glc_vao;
typedef struct { GLuint color, depth; int color_rb; } glc_fbo; /* names of textures or renderbuffers */

enum { D_FB = 1, D_VIEW = 2, D_SCISSOR = 4, D_BLEND = 8, D_DEPTH = 16, D_CULL = 32, D_STENCIL = 64, D_MASK = 128,
       D_PROG = 256, D_TEX = 512, D_ATTR = 1024, D_ALL = 2047 };

typedef struct {
  uint32_t dirty;
  int view[4], scis[4];
  uint8_t blend, depth, cull, stencil, scissor, zmask, cmask[4];
  GLenum bsrc, bdst, beq, zfunc, cface, front, sfunc, sfail, szfail, szpass;
  GLint sref; GLuint sfmask, swmask;
  float clear[4];
  GLuint tex[GLC_UNITS], cube[GLC_UNITS];
  int unit;
  float cur[GLC_ATTRS][4];
  glc_prog *prog; GLuint prog_id;
  glc_vao *vao; GLuint vao_id, vbo;
  GLuint fb, rb; glc_fbo *fbo; /* fbo NULL: the screen */
  int unpack;
  struct { uint32_t draws, tris, tex_bytes, buf_bytes; } n;
} glc_state;
extern glc_state GLC;

glc_tex *glc_texture(GLuint id);
glc_tex *glc_renderbuffer(GLuint id);
glc_buf *glc_buffer(GLuint id);

/* the backend */
int be_program(glc_prog *p);                     /* fill be, be_v, be_f; 0: no such program */
void be_program_free(glc_prog *p);
void be_tex_alloc(glc_tex *t);                   /* level 0's storage (and its mips' for a power of two) */
void be_tex_free(glc_tex *t);
void be_tex_level(glc_tex *t, int face, int level, int w, int h, GLenum fmt, GLenum type, const void *px, uint32_t bytes);
void be_tex_sub(glc_tex *t, int x, int y, int w, int h, GLenum fmt, GLenum type, const void *px);
void be_tex_copy(glc_tex *t, int dx, int dy, int x, int y, int w, int h); /* from the bound framebuffer */
void be_depth_alloc(glc_tex *t);                 /* a renderbuffer */
void be_buf_alloc(glc_buf *b);
void be_buf_free(glc_buf *b);
void be_buf_write(glc_buf *b, uint32_t off, uint32_t n, const void *p);
void be_draw(GLenum mode, int first, int count, const uint16_t *client_idx, glc_buf *ebo, uint32_t idx_off);
void be_clear(GLbitfield mask);
void be_read(int x, int y, int w, int h, uint8_t *rgba);
void be_finish(void);

/* the frontend's calls */
int glc_create(int w, int h);
void glc_present(void);
void *glc_shot(int *w, int *h);                  /* the last frame as RGBA, bottom row first; free() it */
uint32_t glc_mem_free(void);
extern const float *glc_pack; /* (PSP: gugl.c) */
int glc_out(const float *mvp, const float *pack); /* (the same: all of a packed batch out of view) */
/* (PSP: a map batch's vertices are followed by one of these for every GLC_PART triangles: the ball round them (r: half its radius, a signed short to the vector unit) and their longest edge, in glc_pack[11]s. glc_pack[12]: the batch's vertices, 0: it has none) */
#define GLC_PART 16
typedef struct { int16_t mid[3]; uint16_t r, edge, none; } glc_part;
extern int glc_soft; /* (the same: the next draw's see-through edges are blended, not cut: a painted line thinner than a pixel came out as dots) */
#endif
