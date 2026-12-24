/* glcore.c: see glcore.h. One thread only, like the game's GL calls. */
#include "glcore.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

glc_state GLC;

/* names: slot 0 stays empty */
typedef struct { void **p; GLuint n, cap, hint; size_t size; } pool;
static pool TEX = { .size = sizeof(glc_tex) }, RBO = { .size = sizeof(glc_tex) }, BUF = { .size = sizeof(glc_buf) },
            FBO = { .size = sizeof(glc_fbo) }, VAO = { .size = sizeof(glc_vao) }, PRG = { .size = sizeof(glc_prog) };
static glc_vao VAO0;
static GLenum ERR;

static GLuint pool_new(pool *o) {
  GLuint i = o->hint ? o->hint : 1;
  while (i < o->cap && o->p[i]) ++i;
  if (i >= o->cap) {
    GLuint cap = o->cap ? o->cap * 2 : 64;
    void **p = realloc(o->p, cap * sizeof *p);
    if (!p) return 0;
    memset(p + o->cap, 0, (cap - o->cap) * sizeof *p);
    o->p = p, i = o->cap ? o->cap : 1, o->cap = cap;
  }
  if (!(o->p[i] = calloc(1, o->size))) return 0;
  o->hint = i + 1;
  return i;
}
static void *pool_get(pool *o, GLuint i) { return i && i < o->cap ? o->p[i] : NULL; }
static void pool_del(pool *o, GLuint i) {
  if (!pool_get(o, i)) return;
  free(o->p[i]), o->p[i] = NULL;
  if (i < o->hint) o->hint = i;
}
glc_tex *glc_texture(GLuint id) { return pool_get(&TEX, id); }
glc_tex *glc_renderbuffer(GLuint id) { return pool_get(&RBO, id); }
glc_buf *glc_buffer(GLuint id) { return pool_get(&BUF, id); }

/* ---- programs ---- */
static void fnv(uint64_t *h, const char *s, int n) { for (int i = 0; i < n; ++i) *h = (*h ^ (uint8_t)s[i]) * 0x100000001b3ull; }

/* the declarations "uniform [precision] type a, b;" of one shader */
static void uniforms(glc_prog *p, const char *s, int frag) {
  static const struct { const char *n; int f; } T[] = { { "float", 1 }, { "vec2", 2 }, { "vec3", 3 }, { "vec4", 4 }, { "mat4", 16 }, { "sampler2D", 0 }, { "samplerCube", -1 } };
  while ((s = strstr(s, "uniform "))) {
    char w[16];
    int type = -2, k;
    s += 8;
    while (type == -2 && sscanf(s, " %15[A-Za-z0-9_]%n", w, &k) == 1) {
      s += k;
      for (unsigned i = 0; i < sizeof T / sizeof *T; ++i) if (!strcmp(w, T[i].n)) type = T[i].f;
    }
    while (type > -2 && sscanf(s, " %15[A-Za-z0-9_]%n", w, &k) == 1) {
      int i = 0;
      s += k;
      while (i < p->n && strcmp(p->u[i].name, w)) ++i;
      if (i == p->n && p->n < 24) {
        glc_uni *u = &p->u[p->n++];
        strcpy(u->name, w), u->type = type, u->be_v = u->be_f = -1;
        u->unit = type < 1 && frag ? p->n_samp++ : 0;
      }
      while (*s == ' ' || *s == '\n') ++s;
      if (*s != ',') break;
      ++s;
    }
  }
}

const char *glc_src[2]; /* the sources, while be_program runs */
GLuint glc_program(const char *vs, const char *fs, const char **attribs, int n) {
  uint64_t h = 0xcbf29ce484222325ull;
  fnv(&h, vs, (int)strlen(vs) + 1);
  fnv(&h, fs, (int)strlen(fs) + 1);
  for (int i = 0; i < n; ++i) fnv(&h, " ", i ? 1 : 0), fnv(&h, attribs[i], (int)strlen(attribs[i]));
  GLuint id = pool_new(&PRG);
  glc_prog *p = pool_get(&PRG, id);
  if (!p) return 0;
  p->key = h;
  uniforms(p, vs, 0), uniforms(p, fs, 1);
  glc_src[0] = vs, glc_src[1] = fs;
  if (!be_program(p)) {
    fprintf(stderr, "glcore: no program %08x%08x\n", (unsigned)(h >> 32), (unsigned)h);
    pool_del(&PRG, id);
    return 0;
  }
  p->vdirty = p->fdirty = ~0u;
  return id;
}
void glDeleteProgram(GLuint id) {
  glc_prog *p = pool_get(&PRG, id);
  if (!p) return;
  if (GLC.prog == p) GLC.prog = NULL, GLC.prog_id = 0;
  be_program_free(p), pool_del(&PRG, id);
}
void glUseProgram(GLuint id) {
  if (id == GLC.prog_id) return;
  GLC.prog = pool_get(&PRG, id), GLC.prog_id = id, GLC.dirty |= D_PROG | D_TEX | D_ATTR;
}
GLint glGetUniformLocation(GLuint id, const GLchar *name) {
  glc_prog *p = pool_get(&PRG, id);
  for (int i = 0; p && i < p->n; ++i) if (!strcmp(p->u[i].name, name)) return i;
  return -1;
}
static void uni(GLint loc, const float *v, int n) {
  glc_prog *p = GLC.prog;
  if (!p || loc < 0 || loc >= p->n) return;
  glc_uni *u = &p->u[loc];
  if (!memcmp(u->v, v, (size_t)n * 4)) return;
  memcpy(u->v, v, (size_t)n * 4);
  if (u->type < 1) GLC.dirty |= D_TEX;
  if (u->be_v >= 0) p->vdirty |= 1u << loc;
  if (u->be_f >= 0) p->fdirty |= 1u << loc;
}
void glUniform1i(GLint l, GLint a) { uni(l, (float[]){ (float)a }, 1); }
void glUniform1f(GLint l, GLfloat a) { uni(l, &a, 1); }
void glUniform2f(GLint l, GLfloat a, GLfloat b) { uni(l, (float[]){ a, b }, 2); }
void glUniform3f(GLint l, GLfloat a, GLfloat b, GLfloat c) { uni(l, (float[]){ a, b, c }, 3); }
void glUniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { uni(l, (float[]){ a, b, c, d }, 4); }
void glUniform3fv(GLint l, GLsizei n, const GLfloat *v) { (void)n, uni(l, v, 3); }
void glUniform4fv(GLint l, GLsizei n, const GLfloat *v) { (void)n, uni(l, v, 4); }
void glUniformMatrix4fv(GLint l, GLsizei n, GLboolean t, const GLfloat *v) { (void)n, (void)t, uni(l, v, 16); }

/* ---- textures ---- */
void glGenTextures(GLsizei n, GLuint *o) {
  for (int i = 0; i < n; ++i) {
    glc_tex *t = pool_get(&TEX, o[i] = pool_new(&TEX));
    if (t) t->id = o[i], t->min = GL_NEAREST_MIPMAP_LINEAR, t->mag = GL_LINEAR, t->ws = t->wt = GL_REPEAT;
  }
}
void glDeleteTextures(GLsizei n, const GLuint *o) {
  for (int i = 0; i < n; ++i) {
    glc_tex *t = pool_get(&TEX, o[i]);
    if (!t) continue;
    for (int u = 0; u < GLC_UNITS; ++u) {
      if (GLC.tex[u] == o[i]) GLC.tex[u] = 0, GLC.dirty |= D_TEX;
      if (GLC.cube[u] == o[i]) GLC.cube[u] = 0, GLC.dirty |= D_TEX;
    }
    GLC.n.tex_bytes -= t->be.size;
    be_tex_free(t), pool_del(&TEX, o[i]);
  }
}
void glActiveTexture(GLenum u) { GLC.unit = (int)(u - GL_TEXTURE0) & (GLC_UNITS - 1); }
void glBindTexture(GLenum target, GLuint id) {
  GLuint *b = target == GL_TEXTURE_2D ? &GLC.tex[GLC.unit] : &GLC.cube[GLC.unit];
  if (*b != id) *b = id, GLC.dirty |= D_TEX;
}
static glc_tex *bound(GLenum target) { return pool_get(&TEX, target == GL_TEXTURE_2D ? GLC.tex[GLC.unit] : GLC.cube[GLC.unit]); }
void glTexParameteri(GLenum target, GLenum k, GLint v) {
  glc_tex *t = bound(target);
  GLenum *f = !t ? NULL : k == GL_TEXTURE_MIN_FILTER ? &t->min : k == GL_TEXTURE_MAG_FILTER ? &t->mag : k == GL_TEXTURE_WRAP_S ? &t->ws : k == GL_TEXTURE_WRAP_T ? &t->wt : NULL;
  if (f && *f != (GLenum)v) *f = (GLenum)v, ++t->rev, GLC.dirty |= D_TEX;
}
void glTexParameterf(GLenum target, GLenum k, GLfloat v) { glTexParameteri(target, k, (GLint)v); }
void glPixelStorei(GLenum k, GLint v) { if (k == GL_UNPACK_ALIGNMENT) GLC.unpack = v; }

static void image(GLenum target, int level, int w, int h, GLenum fmt, GLenum type, const void *px, uint32_t bytes) {
  glc_tex *t = bound(target);
  int face = target == GL_TEXTURE_2D ? 0 : (int)(target - GL_TEXTURE_CUBE_MAP_POSITIVE_X);
  if (!t || w < 1 || h < 1) return;
  if (face && t->cube && (t->odd || (t->be.mem && t->w != w))) {
    GLC.n.tex_bytes -= t->be.size, be_tex_free(t), memset(&t->be, 0, sizeof t->be), t->odd = 1, ++t->rev, GLC.dirty |= D_TEX;
    return;
  }
  if (level == 0 && (t->w != w || t->h != h || t->fmt != fmt || t->type != type || t->rt != !px || !t->be.mem)) {
    GLC.n.tex_bytes -= t->be.size;
    be_tex_free(t);
    memset(&t->be, 0, sizeof t->be);
    t->w = w, t->h = h, t->fmt = fmt, t->type = type, t->levels = 1, t->rt = !px, t->cube = target != GL_TEXTURE_2D;
    be_tex_alloc(t);
    GLC.n.tex_bytes += t->be.size;
    if (!t->be.mem) fprintf(stderr, "glcore: no memory for a %dx%d texture (%u KB in use)\n", w, h, (unsigned)(GLC.n.tex_bytes >> 10)), ERR = GL_OUT_OF_MEMORY;
  }
  if (level >= t->levels) t->levels = level + 1;
  ++t->rev, GLC.dirty |= D_TEX;
  if (px && t->be.mem) be_tex_level(t, face, level, w, h, fmt, type, px, bytes);
}
void glTexImage2D(GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type, const void *px) {
  (void)ifmt, (void)border;
  image(target, level, w, h, fmt, type, px, 0);
}
void glCompressedTexImage2D(GLenum target, GLint level, GLenum fmt, GLsizei w, GLsizei h, GLint border, GLsizei n, const void *px) {
  (void)border;
  image(target, level, w, h, fmt, 0, px, (uint32_t)n);
}
void glTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, const void *px) {
  glc_tex *t = bound(target);
  if (t && t->be.mem && level == 0) be_tex_sub(t, x, y, w, h, fmt, type, px);
}
void glCopyTexSubImage2D(GLenum target, GLint level, GLint dx, GLint dy, GLint x, GLint y, GLsizei w, GLsizei h) {
  glc_tex *t = bound(target);
  if (t && t->be.mem && level == 0) be_tex_copy(t, dx, dy, x, y, w, h);
}
void glGenerateMipmap(GLenum target) { /* the game makes its own (render.c mip_down) */
  glc_tex *t = bound(target);
  if (t && t->levels == 1) glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
}

/* ---- framebuffers ---- */
void glGenRenderbuffers(GLsizei n, GLuint *o) { for (int i = 0; i < n; ++i) o[i] = pool_new(&RBO); }
void glDeleteRenderbuffers(GLsizei n, const GLuint *o) {
  for (int i = 0; i < n; ++i) if (pool_get(&RBO, o[i])) be_tex_free(pool_get(&RBO, o[i])), pool_del(&RBO, o[i]);
}
void glBindRenderbuffer(GLenum t, GLuint id) { (void)t, GLC.rb = id; }
void glRenderbufferStorage(GLenum target, GLenum fmt, GLsizei w, GLsizei h) {
  glc_tex *t = pool_get(&RBO, GLC.rb);
  (void)target;
  if (!t || (t->w == w && t->h == h && t->fmt == fmt && t->be.mem)) return;
  be_tex_free(t), memset(&t->be, 0, sizeof t->be);
  t->w = w, t->h = h, t->fmt = fmt, t->levels = 1, t->rt = 1;
  if (fmt == GL_RGB565 || fmt == 0x8058 || fmt == 0x8051 || fmt == GL_RGBA4 || fmt == GL_RGB5_A1) t->type = GL_UNSIGNED_BYTE, be_tex_alloc(t);
  else be_depth_alloc(t);
  GLC.dirty |= D_FB;
}
void glGenFramebuffers(GLsizei n, GLuint *o) { for (int i = 0; i < n; ++i) o[i] = pool_new(&FBO); }
void glDeleteFramebuffers(GLsizei n, const GLuint *o) {
  for (int i = 0; i < n; ++i) { if (GLC.fb == o[i]) glBindFramebuffer(GL_FRAMEBUFFER, 0); pool_del(&FBO, o[i]); }
}
void glBindFramebuffer(GLenum t, GLuint id) {
  (void)t;
  if (GLC.fb != id) GLC.fb = id, GLC.fbo = pool_get(&FBO, id), GLC.dirty |= D_FB | D_VIEW | D_SCISSOR;
}
void glFramebufferTexture2D(GLenum t, GLenum at, GLenum tt, GLuint tex, GLint level) {
  (void)t, (void)tt, (void)level;
  if (GLC.fbo && at == GL_COLOR_ATTACHMENT0) GLC.fbo->color = tex, GLC.fbo->color_rb = 0, GLC.dirty |= D_FB;
}
void glFramebufferRenderbuffer(GLenum t, GLenum at, GLenum rt, GLuint rb) {
  (void)t, (void)rt;
  if (!GLC.fbo) return;
  if (at == GL_COLOR_ATTACHMENT0) GLC.fbo->color = rb, GLC.fbo->color_rb = 1;
  else if (at == GL_DEPTH_ATTACHMENT) GLC.fbo->depth = rb;
  GLC.dirty |= D_FB;
}
GLenum glCheckFramebufferStatus(GLenum t) {
  (void)t;
  if (!GLC.fbo) return GL_FRAMEBUFFER_COMPLETE;
  glc_tex *c = GLC.fbo->color_rb ? glc_renderbuffer(GLC.fbo->color) : glc_texture(GLC.fbo->color);
  return c && c->be.mem && c->rt ? GL_FRAMEBUFFER_COMPLETE : GL_FRAMEBUFFER_UNSUPPORTED;
}
void glDiscardFramebufferEXT(GLenum t, GLsizei n, const GLenum *a) { (void)t, (void)n, (void)a; }

/* ---- buffers and vertex arrays ---- */
void glGenBuffers(GLsizei n, GLuint *o) { for (int i = 0; i < n; ++i) o[i] = pool_new(&BUF); }
void glDeleteBuffers(GLsizei n, const GLuint *o) {
  for (int i = 0; i < n; ++i) {
    glc_buf *b = pool_get(&BUF, o[i]);
    if (!b) continue;
    if (GLC.vbo == o[i]) GLC.vbo = 0;
    if (GLC.vao->ebo == o[i]) GLC.vao->ebo = 0;
    GLC.n.buf_bytes -= b->size;
    be_buf_free(b), pool_del(&BUF, o[i]);
  }
}
void glBindBuffer(GLenum t, GLuint id) { if (t == GL_ARRAY_BUFFER) GLC.vbo = id; else GLC.vao->ebo = id; }
void glBufferData(GLenum t, GLsizeiptr n, const void *p, GLenum use) {
  glc_buf *b = pool_get(&BUF, t == GL_ARRAY_BUFFER ? GLC.vbo : GLC.vao->ebo);
  (void)use;
  if (!b) return;
  GLC.n.buf_bytes += (uint32_t)n - b->size;
  be_buf_free(b);
  b->size = (uint32_t)n, b->mem = NULL;
  be_buf_alloc(b);
  if (!b->mem) fprintf(stderr, "glcore: no memory for a %u KB buffer\n", (unsigned)(n >> 10)), ERR = GL_OUT_OF_MEMORY, GLC.n.buf_bytes -= b->size, b->size = 0;
  else if (p) be_buf_write(b, 0, (uint32_t)n, p);
  GLC.dirty |= D_ATTR;
}
void glBufferSubData(GLenum t, GLintptr off, GLsizeiptr n, const void *p) {
  glc_buf *b = pool_get(&BUF, t == GL_ARRAY_BUFFER ? GLC.vbo : GLC.vao->ebo);
  if (b && b->mem && (uint32_t)(off + n) <= b->size) be_buf_write(b, (uint32_t)off, (uint32_t)n, p);
}
void glGenVertexArraysOES(GLsizei n, GLuint *o) { for (int i = 0; i < n; ++i) o[i] = pool_new(&VAO); }
void glBindVertexArrayOES(GLuint id) {
  if (id == GLC.vao_id) return;
  glc_vao *v = pool_get(&VAO, id);
  GLC.vao = v ? v : &VAO0, GLC.vao_id = v ? id : 0, GLC.dirty |= D_ATTR;
}
void glDeleteVertexArraysOES(GLsizei n, const GLuint *o) {
  for (int i = 0; i < n; ++i) { if (GLC.vao_id == o[i]) glBindVertexArrayOES(0); pool_del(&VAO, o[i]); }
}
void glEnableVertexAttribArray(GLuint i) { if (i < GLC_ATTRS && !GLC.vao->a[i].on) GLC.vao->a[i].on = 1, GLC.dirty |= D_ATTR; }
void glDisableVertexAttribArray(GLuint i) { if (i < GLC_ATTRS && GLC.vao->a[i].on) GLC.vao->a[i].on = 0, GLC.dirty |= D_ATTR; }
void glVertexAttribPointer(GLuint i, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void *p) {
  if (i >= GLC_ATTRS) return;
  glc_attr *a = &GLC.vao->a[i];
  a->buf = GLC.vbo, a->size = size, a->type = type, a->norm = norm, a->ptr = p;
  a->stride = stride ? stride : size * (type == GL_FLOAT ? 4 : 1);
  GLC.dirty |= D_ATTR;
}
void glVertexAttrib4f(GLuint i, GLfloat x, GLfloat y, GLfloat z, GLfloat w) {
  if (i < GLC_ATTRS) GLC.cur[i][0] = x, GLC.cur[i][1] = y, GLC.cur[i][2] = z, GLC.cur[i][3] = w, GLC.dirty |= D_ATTR;
}

/* ---- state ---- */
static void cap(GLenum c, int on) {
  switch (c) {
  case GL_BLEND: if (GLC.blend != on) GLC.blend = on, GLC.dirty |= D_BLEND; break;
  case GL_DEPTH_TEST: if (GLC.depth != on) GLC.depth = on, GLC.dirty |= D_DEPTH; break;
  case GL_CULL_FACE: if (GLC.cull != on) GLC.cull = on, GLC.dirty |= D_CULL; break;
  case GL_STENCIL_TEST: if (GLC.stencil != on) GLC.stencil = on, GLC.dirty |= D_STENCIL; break;
  case GL_SCISSOR_TEST: if (GLC.scissor != on) GLC.scissor = on, GLC.dirty |= D_SCISSOR; break;
  }
}
void glEnable(GLenum c) { cap(c, 1); }
void glDisable(GLenum c) { cap(c, 0); }
GLboolean glIsEnabled(GLenum c) {
  return c == GL_BLEND ? GLC.blend : c == GL_DEPTH_TEST ? GLC.depth : c == GL_CULL_FACE ? GLC.cull : c == GL_STENCIL_TEST ? GLC.stencil : c == GL_SCISSOR_TEST ? GLC.scissor : 0;
}
#define SET(f, v, d) do { if (GLC.f != (v)) GLC.f = (v), GLC.dirty |= (d); } while (0)
void glBlendFunc(GLenum s, GLenum d) { SET(bsrc, s, D_BLEND); SET(bdst, d, D_BLEND); }
void glBlendEquation(GLenum e) { SET(beq, e, D_BLEND); }
void glDepthFunc(GLenum f) { SET(zfunc, f, D_DEPTH); }
void glDepthMask(GLboolean m) { SET(zmask, m, D_DEPTH); }
void glCullFace(GLenum f) { SET(cface, f, D_CULL); }
void glFrontFace(GLenum f) { SET(front, f, D_CULL); }
void glStencilFunc(GLenum f, GLint r, GLuint m) { SET(sfunc, f, D_STENCIL); SET(sref, r, D_STENCIL); SET(sfmask, m, D_STENCIL); }
void glStencilMask(GLuint m) { SET(swmask, m, D_STENCIL); }
void glStencilOp(GLenum a, GLenum b, GLenum c) { SET(sfail, a, D_STENCIL); SET(szfail, b, D_STENCIL); SET(szpass, c, D_STENCIL); }
void glColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { SET(cmask[0], r, D_MASK); SET(cmask[1], g, D_MASK); SET(cmask[2], b, D_MASK); SET(cmask[3], a, D_MASK); }
void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { GLC.clear[0] = r, GLC.clear[1] = g, GLC.clear[2] = b, GLC.clear[3] = a; }
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h) { SET(view[0], x, D_VIEW); SET(view[1], y, D_VIEW); SET(view[2], w, D_VIEW); SET(view[3], h, D_VIEW); }
void glScissor(GLint x, GLint y, GLsizei w, GLsizei h) { SET(scis[0], x, D_SCISSOR); SET(scis[1], y, D_SCISSOR); SET(scis[2], w, D_SCISSOR); SET(scis[3], h, D_SCISSOR); }
void glClear(GLbitfield m) { be_clear(m); }
void glFinish(void) { be_finish(); }
void glFlush(void) {}
GLenum glGetError(void) { GLenum e = ERR; ERR = 0; return e; }
const GLubyte *glGetString(GLenum k) { return (const GLubyte *)(k == GL_EXTENSIONS ? "" : "glcore"); }
void glGetIntegerv(GLenum k, GLint *v) {
  switch (k) {
  case GL_FRAMEBUFFER_BINDING: *v = (GLint)GLC.fb; break;
  case GL_CURRENT_PROGRAM: *v = (GLint)GLC.prog_id; break;
  case GL_VIEWPORT: memcpy(v, GLC.view, 16); break;
  case GL_SCISSOR_BOX: memcpy(v, GLC.scis, 16); break;
  case GL_BLEND_SRC_RGB: *v = (GLint)GLC.bsrc; break;
  case GL_BLEND_DST_RGB: *v = (GLint)GLC.bdst; break;
  case GL_DEPTH_FUNC: *v = (GLint)GLC.zfunc; break;
  case GL_MAX_TEXTURE_SIZE: *v = 4096; break;
  case GL_ARRAY_BUFFER_BINDING: *v = (GLint)GLC.vbo; break;
  default: *v = 0;
  }
}
void glGetFloatv(GLenum k, GLfloat *v) { (void)k, *v = 1; }
void glGetBooleanv(GLenum k, GLboolean *v) { *v = k == GL_DEPTH_WRITEMASK ? GLC.zmask : 0; }
void glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void *px) {
  (void)type;
  if (fmt == GL_RGBA) { be_read(x, y, w, h, px); return; }
  uint8_t *t = malloc((size_t)w * h * 4), *o = px;
  if (!t) return;
  be_read(x, y, w, h, t);
  for (int i = 0; i < w * h; ++i) memcpy(o + i * 3, t + i * 4, 3);
  free(t);
}

/* GLC_TRACE=n: the nth race-sized frame's (over 300 draws) draws in the log; GLC_ONLY=a-b,c-d...: after the first screenshot only those, the next range after each one */
int glc_trace_n, glc_only;
static int trace(GLenum mode, int n, uint32_t at) {
  static int init, want, lo, hi = 1 << 30, at_only = -1;
  if (!init) init = 1, want = getenv("GLC_TRACE") ? atoi(getenv("GLC_TRACE")) : 0;
  if (glc_only != at_only && getenv("GLC_ONLY")) { /* (glc_only counts the screenshots; the first is whole) */
    const char *s = getenv("GLC_ONLY");
    at_only = glc_only, lo = 0, hi = 1 << 30;
    for (int i = 1; i < at_only && s; ++i) s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL;
    if (at_only && s) sscanf(s, "%d-%d", &lo, &hi);
  }
  int k = glc_trace_n++;
  static int frames;
  if (k == 300) ++frames;
  static int on; /* the frame after the one counted */
  if (k == 0) on = want && frames == want;
  if (on) {
    if (k == 0) ++frames;
    const glc_tex *t = pool_get(&TEX, GLC.tex[0]);
    const glc_attr *a = &GLC.vao->a[0];
    const glc_buf *v = a->buf ? pool_get(&BUF, a->buf) : NULL, *e = pool_get(&BUF, GLC.vao->ebo);
    fprintf(stderr, "T%d fb%u p%u m%x n%d at %x v%x e%x", k, GLC.fb, GLC.prog_id, mode, n, (unsigned)at, v ? (unsigned)v->off : 0, e ? (unsigned)e->off : 0);
    if (t) fprintf(stderr, " t%u %dx%d %x/%x l%d", t->id, t->w, t->h, t->fmt, t->type, t->levels);
    fprintf(stderr, " b%d %x,%x z%d,%d,%x c%d", GLC.blend, GLC.bsrc, GLC.bdst, GLC.depth, GLC.zmask, GLC.zfunc, GLC.cull);
    for (int i = 0; i < GLC_ATTRS; ++i) if (GLC.vao->a[i].on) fprintf(stderr, " a%d:%d*%x/%d+%x", i, GLC.vao->a[i].size, GLC.vao->a[i].type, GLC.vao->a[i].stride, (unsigned)(uintptr_t)GLC.vao->a[i].ptr);
    if (v && v->mem && e && e->mem) { const uint16_t *x = (const void *)((const char *)e->mem + at); const float *f = (const void *)((const char *)v->mem + x[0] * a->stride + (uintptr_t)a->ptr); fprintf(stderr, " i%d,%d,%d (%g %g %g)", x[0], x[1], x[2], f[0], f[1], f[2]); }
    fputc('\n', stderr);
  }
  return k >= lo && k <= hi;
}

void glDrawArrays(GLenum mode, GLint first, GLsizei n) {
  if (!GLC.prog || n < 1) return;
  ++GLC.n.draws, GLC.n.tris += (uint32_t)(mode == GL_TRIANGLES ? n / 3 : n - 2);
  if (trace(mode, n, 0)) be_draw(mode, first, n, NULL, NULL, 0);
}
void glDrawElements(GLenum mode, GLsizei n, GLenum type, const void *p) {
  if (!GLC.prog || n < 1 || type != GL_UNSIGNED_SHORT) return;
  ++GLC.n.draws, GLC.n.tris += (uint32_t)(mode == GL_TRIANGLES ? n / 3 : n - 2);
  if (!trace(mode, n, (uint32_t)(uintptr_t)p)) return;
  glc_buf *e = glc_buffer(GLC.vao->ebo);
  if (GLC.vao->ebo) { if (e && e->mem) be_draw(mode, 0, n, NULL, e, (uint32_t)(uintptr_t)p); }
  else be_draw(mode, 0, n, p, NULL, 0);
}

__attribute__((constructor)) static void init(void) {
  GLC.vao = &VAO0, GLC.zmask = 1, GLC.zfunc = GL_LESS, GLC.cface = GL_BACK, GLC.front = GL_CCW, GLC.beq = GL_FUNC_ADD;
  GLC.bsrc = GL_ONE, GLC.bdst = GL_ZERO, GLC.sfunc = GL_ALWAYS, GLC.sfail = GLC.szfail = GLC.szpass = GL_KEEP;
  GLC.sfmask = GLC.swmask = ~0u, GLC.unpack = 4, GLC.dirty = D_ALL;
  memset(GLC.cmask, 1, 4);
  for (int i = 0; i < GLC_ATTRS; ++i) GLC.cur[i][3] = 1;
}
