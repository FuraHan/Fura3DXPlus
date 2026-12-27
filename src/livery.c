/* The player's own liveries (livery.h) */
#include "livery.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cardkey.h"
#include "gl.h"
#include "hud.h"
#include "render.h"

const char *const LIV_SIDE[LIV_SIDES] = { "LEFT", "RIGHT", "TOP", "FRONT", "REAR", "PAGE" };

/* the page a car is drawn with: a phone's memory gets a quarter of it (22 MB with its mipmaps, or 5), the Lite build an eighth of that again */
#if defined(WMMT_LITE)
#define WORN 512
#elif defined(__ANDROID__) || defined(__SWITCH__)
#define WORN 1024
#else
#define WORN LIV_PAGE
#endif
#define SMALL 512

/* ---- the files ---- */

const char *liv_dir(const char *car, int slot) {
  static char p[1300];
  if (slot > 0) snprintf(p, sizeof p, "%s/liveries/%s/%d", s3_dir(), car, slot);
  else snprintf(p, sizeof p, "%s/liveries/%s", s3_dir(), car);
  return p;
}
static char *file_of(const char *dir, const char *name) {
  static char p[1400];
  snprintf(p, sizeof p, "%s/%s", dir, name);
  return p;
}
static int plain(const char *s) { return *s && *s != '.' && !strpbrk(s, "/\\: "); }

static void layers_read(const char *json, livery *l) {
  float v = 0;
  l->locked = s3_json_num(json, "locked", &v) && v != 0;
  char s[160];
  if (s3_json_str(json, "fill", s, sizeof s)) l->fill = 0x1000000 | (int)(strtol(s, NULL, 16) & 0xFFFFFF);
  for (const char *at = s3_json_list(json, "layers"); l->n < LIV_LAYERS && s3_json_next(&at, s, sizeof s);) {
    liv_layer *q = &l->layer[l->n];
    char side[12];
    memset(q, 0, sizeof *q);
    if (sscanf(s, "%11s %23s %f %f %f %f %d %f", side, q->pic, &q->x, &q->y, &q->w, &q->turn, &q->flip, &q->alpha) != 8 || !plain(q->pic)) continue;
    for (q->side = 0; q->side < LIV_SIDES && strcmp(side, LIV_SIDE[q->side]);) ++q->side;
    if (q->side < LIV_SIDES && isfinite(q->x + q->y + q->w + q->turn + q->alpha) && q->w > 0) ++l->n;
  }
}
int liv_read(const char *car, int slot, livery *l) {
  memset(l, 0, sizeof *l);
  char *json = s3_dir()[0] ? (char *)s3_read(file_of(liv_dir(car, slot), "manifest.json"), NULL, 1u << 20) : NULL;
  if (!json) return 0;
  s3_info_read(json, &l->info);
  const int ok = l->info.type == S3_LIVERY;
  if (ok) layers_read(json, l);
  free(json);
  return ok;
}
int liv_write(const char *car, int slot, const livery *l) {
  char p[1400], tmp[1410];
  s3_mkdirs(liv_dir(car, slot));
  snprintf(p, sizeof p, "%s", file_of(liv_dir(car, slot), "manifest.json")), snprintf(tmp, sizeof tmp, "%s.new", p);
  FILE *f = fopen(tmp, "w");
  if (!f) return -1;
  s3_info o = l->info;
  o.type = S3_LIVERY;
  snprintf(o.car, sizeof o.car, "%s", car);
  fputs("{\n", f);
  s3_info_write(f, &o);
  if (l->fill) fprintf(f, ",\n  \"fill\": \"%06X\"", (unsigned)l->fill & 0xFFFFFF);
  fputs(",\n  \"layers\": [", f);
  for (int i = 0; i < l->n; ++i) {
    const liv_layer *q = &l->layer[i];
    char s[160];
    snprintf(s, sizeof s, "%s %s %.4f %.4f %.4f %.2f %d %.2f", LIV_SIDE[q->side], q->pic, (double)q->x, (double)q->y, (double)q->w, (double)q->turn, q->flip, (double)q->alpha);
    fputs(i ? ",\n    " : "\n    ", f), s3_json_quote(f, s);
  }
  fputs("]\n}\n", f);
  const int bad = ferror(f) | fclose(f);
#ifdef _WIN32
  if (!bad) remove(p);
#endif
  if (bad || rename(tmp, p) != 0) {
    remove(tmp);
    return -1;
  }
  return 0;
}
int liv_free_slot(const char *car) {
  for (int k = 1; k <= LIV_SLOTS; ++k)
    if (!s3_exists(liv_dir(car, k))) return k;
  return 0;
}
int liv_add_picture(const char *car, int slot, const char *path, char out[24]) {
  size_t n;
  int w, h;
  uint8_t *b = s3_read(path, &n, 64u << 20);
  unsigned char *px = b ? hud_picture(b, n, &w, &h) : NULL;
  const char *ext = s3_ends(path, ".png") ? "png" : "jpg";
  int bad = !px;
  free(px);
  s3_mkdirs(liv_dir(car, slot));
  char name[80], base[14];
  snprintf(name, sizeof name, "%s", s3_base(path));
  if (strrchr(name, '.')) *strrchr(name, '.') = 0;
  s3_slug(name, "picture", base, sizeof base); /* (its own name, for the editor's list) */
  if (!strcmp(base, "page")) strcpy(base, "picture"); /* (page.png is the livery's own) */
  for (int k = 1; !bad && k < 10000; ++k) {
    char other[24], num[8] = "";
    if (k > 1) snprintf(num, sizeof num, "_%d", k);
    snprintf(out, 24, "%s%s.%s", base, num, ext), snprintf(other, sizeof other, "%s%s.%s", base, num, *ext == 'p' ? "jpg" : "png");
    if (!s3_exists(file_of(liv_dir(car, slot), out)) && !s3_exists(file_of(liv_dir(car, slot), other))) break;
  }
  bad = bad || s3_write(file_of(liv_dir(car, slot), out), b, n) != 0;
  free(b);
  return bad ? -1 : 0;
}

/* ---- the lock: page.bin is a nonce (16 bytes) and the PNG under a key stream, and the manifest's seal is over all that is shown of it. The key is in
 * this file: it keeps a maker's work from being opened or renamed by hand, not from somebody who builds a game of their own ---- */
static const char KEY[] = "Super3DX+ livery seal, 1";

static void stream(uint8_t *b, size_t n, const uint8_t nonce[16]) {
  uint8_t in[sizeof KEY + 16 + 4], ks[32];
  memcpy(in, KEY, sizeof KEY), memcpy(in + sizeof KEY, nonce, 16);
  for (size_t i = 0; i < n; ++i) {
    if (i % 32 == 0) {
      const uint32_t c = (uint32_t)(i / 32);
      for (int k = 0; k < 4; ++k) in[sizeof KEY + 16 + k] = (uint8_t)(c >> 8 * k);
      sha256(in, sizeof in, ks);
    }
    b[i] ^= ks[i % 32];
  }
}
static void seal_of(const uint8_t *bin, size_t n, const s3_info *i, char hex[65]) {
  uint8_t h[32], mac[32];
  char s[sizeof(s3_info) + 64];
  sha256(bin, n, h);
  int at = snprintf(s, sizeof s, "livery\n%s\n%s\n%s\n%s\n", i->car, i->name, i->maker, i->note);
  memcpy(s + at, h, 32);
  hmac_sha256((const uint8_t *)KEY, sizeof KEY, s, (size_t)at + 32, mac);
  for (int k = 0; k < 32; ++k) snprintf(hex + 2 * k, 3, "%02x", mac[k]);
}
/* a slot's page as its PNG's bytes: page.png's, or page.bin's when its seal is right */
static uint8_t *page_bytes(const char *dir, const livery *l, size_t *n) {
  if (!l->locked) return s3_read(file_of(dir, "page.png"), n, 64u << 20);
  uint8_t *b = s3_read(file_of(dir, "page.bin"), n, 64u << 20);
  char *json = (char *)s3_read(file_of(dir, "manifest.json"), NULL, 1u << 20);
  char want[65], has[65] = "";
  if (b && json && *n > 16) {
    seal_of(b, *n, &l->info, want);
    s3_json_str(json, "seal", has, sizeof has);
  }
  free(json);
  if (!has[0] || strcmp(has, want)) {
    free(b);
    return NULL;
  }
  uint8_t nonce[16];
  memcpy(nonce, b, 16);
  *n -= 16;
  memmove(b, b + 16, *n);
  stream(b, *n, nonce);
  return b;
}
int liv_check(const char *dir, const livery *l) {
  size_t n;
  int w, h;
  uint8_t *b = page_bytes(dir, l, &n);
  unsigned char *px = b ? hud_picture(b, n, &w, &h) : NULL;
  free(b), free(px);
  return px ? 0 : -1;
}
int liv_export(const char *car, int slot, const char *to, char *why, size_t why_n) {
  livery l;
  size_t n = 0;
  if (!liv_read(car, slot, &l) || l.locked) return snprintf(why, why_n, "A locked livery cannot be exported"), -1;
  uint8_t *png = s3_read(file_of(liv_dir(car, slot), "page.png"), &n, 64u << 20);
  uint8_t *bin = png ? malloc(n + 16) : NULL;
  if (!bin || !cardkey_random(bin, 16)) {
    free(png), free(bin);
    return snprintf(why, why_n, "There is nothing on it yet"), -1;
  }
  memcpy(bin + 16, png, n);
  free(png);
  stream(bin + 16, n, bin);
  char seal[65], man[1400], page[1400];
  l.info.type = S3_LIVERY;
  snprintf(l.info.car, sizeof l.info.car, "%s", car);
  seal_of(bin, n + 16, &l.info, seal);
  snprintf(man, sizeof man, "%s/.manifest", s3_exports()), snprintf(page, sizeof page, "%s/.page", s3_exports());
  FILE *f = fopen(man, "w");
  if (f) {
    fputs("{\n", f), s3_info_write(f, &l.info);
    fprintf(f, ",\n  \"locked\": 1,\n  \"seal\": \"%s\"\n}\n", seal);
  }
  int bad = !f || fclose(f) != 0 || s3_write(page, bin, n + 16) != 0;
  free(bin);
  const char *paths[2] = { man, page }, *names[2] = { "manifest.json", "page.bin" };
  if (bad) snprintf(why, why_n, "The mods folder cannot be written");
  else bad = s3_pack(to, paths, names, 2, why, why_n) != 0;
  remove(man), remove(page);
  return bad ? -1 : 0;
}

/* ---- the page as textures ---- */

static uint32_t target(int size, uint32_t *fbo) { /* a texture to paint on */
  GLuint t = 0, f = 0;
  glGenTextures(1, &t), glBindTexture(GL_TEXTURE_2D, t);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &f), glBindFramebuffer(GL_FRAMEBUFFER, f);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    glDeleteFramebuffers(1, &f), glDeleteTextures(1, &t);
    return 0;
  }
  *fbo = f;
  return t;
}
static struct { GLint fbo, view[4]; GLfloat clear[4]; } WAS;
static void paint_begin(void) {
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &WAS.fbo), glGetIntegerv(GL_VIEWPORT, WAS.view), glGetFloatv(GL_COLOR_CLEAR_VALUE, WAS.clear);
  hud_ui_begin(1024, 768); /* (the 2D drawing's state) */
}
static void paint_end(void) {
  hud_ui_end();
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)WAS.fbo);
  glViewport(WAS.view[0], WAS.view[1], WAS.view[2], WAS.view[3]);
  glClearColor(WAS.clear[0], WAS.clear[1], WAS.clear[2], WAS.clear[3]);
}
static const float WHOLE[24] = { 0, 0, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1 };

/* a picture's pixels (its top row first) as a texture with its bottom row first and its colours times its alpha */
static uint32_t picture_tex(unsigned char *px, int w, int h) {
  for (size_t i = 0, n = (size_t)w * h; i < n; ++i)
    for (int c = 0; c < 3; ++c) px[4 * i + c] = (unsigned char)((px[4 * i + c] * px[4 * i + 3] + 127) / 255);
  unsigned char *row = malloc((size_t)w * 4);
  for (int y = 0; row && y < h / 2; ++y) {
    unsigned char *a = px + (size_t)y * w * 4, *b = px + (size_t)(h - 1 - y) * w * 4;
    memcpy(row, a, (size_t)w * 4), memcpy(a, b, (size_t)w * 4), memcpy(b, row, (size_t)w * 4);
  }
  free(row);
  const uint32_t t = hud_picture_tex(px, w, h);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return t;
}
static uint32_t page_load(const char *car, int slot) {
  livery l;
  size_t n;
  int w, h;
  if (!liv_read(car, slot, &l)) return 0;
  char dir[1300];
  snprintf(dir, sizeof dir, "%s", liv_dir(car, slot));
  uint8_t *b = page_bytes(dir, &l, &n);
  unsigned char *px = b ? hud_picture(b, n, &w, &h) : NULL;
  if (!px) fprintf(stderr, "livery: %s slot %d %s\n", car, slot, l.locked ? "is damaged, or was changed after it was made" : "has no page.png: the editor makes it");
  const uint32_t t = px ? picture_tex(px, w, h) : 0;
  free(b), free(px);
  return t;
}

/* ---- the liveries on the cars ---- */

typedef struct { char car[32]; int slot, what, small, gen, used; uint32_t base, tex; } worn;
static worn W[8];
static int gen = 1, edit_gen = 1, clock_, read_this_frame;
static struct {
  int open, slot, n;
  char car[32], dir[1300];
  uint8_t *seen, *on; /* the sides each face can be seen from, a bit each; the one it is on the sheet with (LIV_FLAT none) */
  float *tri; /* the car's shape: n triangles, a corner's place, normal and page place each (24 floats); the first n_own are the car as it is bought */
  float box[6], *line; /* (line: the lines over the sheet, n_line of x, y, x, y: n_rim outlines, the body's edges, and from n_edge on the sides' names) */
  int n_own, n_line, n_rim, n_edge, *of; /* (of: the piece each face is of, by one of its faces; piece: what is known of it, there) */
  struct piece { float area, mid[2], m[4]; } *piece; /* (m: how a side's right and up run on the page there) */
  uint32_t page, view, paint, ink; /* (view: the car's whole paint as liv_make last had it; paint: which of the page is the body's colour, white where it is) */
  struct { char name[24]; uint32_t tex; float aspect, need; int w, h, by; } pic[LIV_LAYERS + 8]; /* (by: how much smaller it is than its file, for how large on the car it was: need) */
  livery l, was; /* (as it is to be, and as the page has it) */
  float all; /* (the pictures' widths there, squared and added up) */
  int read, mid; /* (read: pixels of pictures in this step) */
  uint32_t under, over; /* what lies under and over the layer `mid`, while that alone changes: moving one of 300 costs what moving one of three does */
} E;

void liv_changed(void) { ++gen; }
void liv_frame(void) { read_this_frame = 0; }
static worn *find(const char *car, int slot, uint32_t base, int what, int small) {
  const int g = slot == LIV_EDIT ? edit_gen : gen;
  for (int i = 0; i < 8; ++i)
    if (W[i].used && W[i].slot == slot && W[i].base == base && W[i].what == what && W[i].small == small && W[i].gen == g && !strcmp(W[i].car, car)) return &W[i];
  return NULL;
}
uint32_t liv_find(const char *car, int slot, uint32_t base, int what, int small) {
  const worn *w = slot > 0 && base ? find(car, slot, base, what, small) : NULL;
  return w ? w->tex : 0;
}
uint32_t liv_make(const char *car, int slot, uint32_t base, int what, int small) {
  if (slot <= 0 || !base || !s3_dir()[0]) return 0;
  worn *w = find(car, slot, base, what, small);
  if (w) return w->used = ++clock_, w->tex;
  const int edit = slot == LIV_EDIT;
  if (edit ? !E.page : read_this_frame) return 0;
  /* its place: the editor's own again, else the one longest not drawn; two whole pages at most are kept */
  int big = 0;
  for (int i = 0; i < 8; ++i)
    if (edit && W[i].used && W[i].slot == LIV_EDIT) w = &W[i];
  for (int i = 0; !w && !small && i < 8; ++i) big += W[i].used && !W[i].small && W[i].tex;
  if (!w)
    for (int i = 0; i < 8; ++i)
      if ((big < 2 || (!W[i].small && W[i].tex)) && (!w || W[i].used < w->used)) w = &W[i];
  if (w->tex) glDeleteTextures(1, &w->tex);
  memset(w, 0, sizeof *w);
  snprintf(w->car, sizeof w->car, "%s", car);
  w->slot = slot, w->base = base, w->what = what, w->small = small, w->gen = edit ? edit_gen : gen, w->used = ++clock_;
  const uint32_t page = edit ? E.page : page_load(car, slot);
  if (!edit) read_this_frame = 1;
  if (!page) return 0; /* (known: not tried again until something changes) */
  const int size = small ? SMALL : WORN;
  static const float ONE[4] = { 1, 1, 1, 1 };
  uint32_t fbo;
  paint_begin();
  if ((w->tex = target(size, &fbo))) {
    glViewport(0, 0, size, size);
    hud_page_tris(base, WHOLE, 6, ONE, 0);
    hud_page_tris(page, WHOLE, 6, ONE, 1);
    glDeleteFramebuffers(1, &fbo);
    glBindTexture(GL_TEXTURE_2D, w->tex);
    glGenerateMipmap(GL_TEXTURE_2D);
    render_tex_filter();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  }
  paint_end();
  if (!edit) glDeleteTextures(1, &page);
  if (edit) E.view = w->tex;
  return w->tex;
}

/* ---- laying a picture on the car ---- */

void liv_axes(int side, float r[3], float u[3], float e[3]) {
  /* the car's front is +z, its left +x, up +y */
  static const signed char A[5][3][3] = {
    { { 0, 0, -1 }, { 0, 1, 0 }, { 1, 0, 0 } }, { { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } }, { { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } }, /* (TOP: the front at the left) */
    { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { { -1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } },
  };
  for (int i = 0; i < 3; ++i) r[i] = A[side % 5][0][i], u[i] = A[side % 5][1][i], e[i] = A[side % 5][2][i];
}
const float *liv_box(void) { return E.box; }
void liv_side_box(int side, float lo[2], float hi[2]) {
  float a[3][3];
  if (side >= LIV_FLAT) {
    lo[0] = lo[1] = 0, hi[0] = hi[1] = 1;
    return;
  }
  liv_axes(side, a[0], a[1], a[2]);
  for (int i = 0; i < 2; ++i) {
    lo[i] = hi[i] = 0;
    for (int k = 0; k < 3; ++k) lo[i] += a[i][k] * (a[i][k] > 0 ? E.box[k] : E.box[3 + k]), hi[i] += a[i][k] * (a[i][k] > 0 ? E.box[3 + k] : E.box[k]);
  }
}
/* how much a face looks that way (the cosine): as it stands, not as its corners' normals say, which are rounded for the light; those tell its outside */
static float outward(const float *t, float n[3]) { /* its normal; how long that is, less than 0 when it points in */
  const float a0 = t[8] - t[0], a1 = t[9] - t[1], a2 = t[10] - t[2], b0 = t[16] - t[0], b1 = t[17] - t[1], b2 = t[18] - t[2];
  float out = 0, len = 0;
  n[0] = a1 * b2 - a2 * b1, n[1] = a2 * b0 - a0 * b2, n[2] = a0 * b1 - a1 * b0;
  for (int i = 0; i < 3; ++i) out += n[i] * (t[3 + i] + t[11 + i] + t[19 + i]), len += n[i] * n[i];
  return out < 0 ? -sqrtf(len) : sqrtf(len);
}
static float facing(const float *t, const float e[3]) {
  float n[3];
  const float len = outward(t, n);
  return len != 0 ? (n[0] * e[0] + n[1] * e[1] + n[2] * e[2]) / len : 0;
}
/* a face's corners as a side sees them: right and up */
static void flat_face(const float *t, int side, float p[3][2]) {
  float r[3], u[3], e[3];
  liv_axes(side, r, u, e);
  for (int i = 0; i < 3; ++i) {
    const float *q = t + 8 * i;
    p[i][0] = q[0] * r[0] + q[1] * r[1] + q[2] * r[2], p[i][1] = q[0] * u[0] + q[1] * u[1] + q[2] * u[2];
  }
}

typedef struct { float u, v, s, t; } corner; /* a place on the page, and on the picture */
typedef struct { float *v; int n, cap; } tris;

static void out_poly(tris *o, const corner *p, int n) {
  if (o->n + 3 * n > o->cap) {
    const int cap = o->cap ? o->cap * 2 : 4096;
    float *v = realloc(o->v, (size_t)cap * 16);
    if (!v) return;
    o->v = v, o->cap = cap;
  }
  for (int i = 1; i + 1 < n; ++i) {
    const corner *c[3] = { &p[0], &p[i], &p[i + 1] };
    for (int k = 0; k < 3; ++k) memcpy(o->v + 4 * o->n++, c[k], 16);
  }
}
/* what of a polygon is on the picture */
static void clip_poly(tris *o, const corner *in, int n) {
  corner a[12], b[12];
  memcpy(a, in, sizeof *a * (size_t)n);
  for (int side = 0; side < 4 && n >= 3; ++side) {
    int m = 0;
    for (int i = 0; i < n; ++i) {
      const corner *p = &a[i], *q = &a[(i + 1) % n];
      const float dp = side == 0 ? p->s : side == 1 ? 1 - p->s : side == 2 ? p->t : 1 - p->t, dq = side == 0 ? q->s : side == 1 ? 1 - q->s : side == 2 ? q->t : 1 - q->t;
      if (dp >= 0) b[m++] = *p;
      if ((dp >= 0) != (dq >= 0)) {
        const float k = dp / (dp - dq);
        b[m++] = (corner){ p->u + (q->u - p->u) * k, p->v + (q->v - p->v) * k, p->s + (q->s - p->s) * k, p->t + (q->t - p->t) * k };
      }
    }
    memcpy(a, b, sizeof *a * (size_t)m), n = m;
  }
  if (n >= 3) out_poly(o, a, n);
}

#define FACING 0.35f                    /* a face is painted from a side when it looks that way this much (the cosine) */
#define SKIRT (3.0f / (float)LIV_PAGE)  /* the colours go on this far past a face's edges: no seam where the page's pieces meet on the car */
static void lay(const liv_layer *l, float aspect, tris *o) {
  if (l->side == LIV_FLAT) { /* (a painted page: as it is) */
    static const corner ALL[4] = { { 0, 0, 0, 0 }, { 1, 0, 1, 0 }, { 1, 1, 1, 1 }, { 0, 1, 0, 1 } };
    out_poly(o, ALL, 4);
    return;
  }
  const float c = cosf(l->turn * (float)M_PI / 180.0f), s = sinf(l->turn * (float)M_PI / 180.0f), w = l->w, h = l->w * aspect;
  float r[3], u[3], e[3];
  liv_axes(l->side, r, u, e);
  for (int pass = 0; pass < 2; ++pass) /* (the skirts first, the faces over them) */
    for (int k = 0; k < E.n; ++k) {
      const float *t = E.tri + 24 * k;
      if (!(E.seen[k] >> l->side & 1)) continue;
      corner p[3];
      float f[3][2];
      flat_face(t, l->side, f);
      for (int i = 0; i < 3; ++i) {
        const float x = f[i][0] - l->x, y = f[i][1] - l->y;
        const float a = (c * x + s * y) / w + 0.5f, b = (c * y - s * x) / h + 0.5f;
        p[i] = (corner){ t[8 * i + 6], t[8 * i + 7], l->flip ? 1 - a : a, b };
      }
      if ((p[0].s < 0 && p[1].s < 0 && p[2].s < 0) || (p[0].s > 1 && p[1].s > 1 && p[2].s > 1) || (p[0].t < 0 && p[1].t < 0 && p[2].t < 0) || (p[0].t > 1 && p[1].t > 1 && p[2].t > 1)) continue;
      if (facing(t, e) <= FACING) continue; /* (last: most are out at once) */
      if (pass) {
        clip_poly(o, p, 3);
        continue;
      }
      /* how the picture runs over the page on this face */
      const float u1 = p[1].u - p[0].u, v1 = p[1].v - p[0].v, u2 = p[2].u - p[0].u, v2 = p[2].v - p[0].v, det = u1 * v2 - u2 * v1;
      if (fabsf(det) < 1e-9f) continue;
      const float s1 = p[1].s - p[0].s, s2 = p[2].s - p[0].s, t1 = p[1].t - p[0].t, t2 = p[2].t - p[0].t;
      const float su = (s1 * v2 - s2 * v1) / det, sv = (s2 * u1 - s1 * u2) / det, tu = (t1 * v2 - t2 * v1) / det, tv = (t2 * u1 - t1 * u2) / det;
      for (int i = 0; i < 3; ++i) {
        const corner *a = &p[i], *b = &p[(i + 1) % 3];
        float nu = b->v - a->v, nv = a->u - b->u;
        const float len = sqrtf(nu * nu + nv * nv) * (det > 0 ? 1.0f : -1.0f);
        if (fabsf(len) < 1e-7f) continue;
        nu *= SKIRT / len, nv *= SKIRT / len;
        const float ds = su * nu + sv * nv, dt = tu * nu + tv * nv;
        const corner q[4] = { *a, *b, { b->u + nu, b->v + nv, b->s + ds, b->t + dt }, { a->u + nu, a->v + nv, a->s + ds, a->t + dt } };
        clip_poly(o, q, 4);
      }
    }
}

/* ---- the editor's page ---- */

/* The pictures' memory: all of a livery's have so many pixels between them (with their mipmaps five bytes each), shared out by how large each is on the car.
 * One that is over its share is halved until it is not. A handful are never touched; of 300 the smallest is still finer than the page is there */
#define PICS_ALL ((float)((WORN == LIV_PAGE ? 64 : WORN == 1024 ? 16 : 4) << 20))
#define PICS_STEP (2 << 20) /* read in one go: a livery with many is not there at once (liv_edit_bake) */

static float pic_need(const char *name) { /* how large on the car it is at most (a whole page: longer than any car) */
  float w = 0;
  for (int i = 0; i < E.l.n; ++i)
    if (!strcmp(E.l.layer[i].pic, name)) w = fmaxf(w, E.l.layer[i].side == LIV_FLAT ? 60.0f : E.l.layer[i].w);
  return w;
}
static int pic_at(const char *name) { /* its place in the list; not read yet: that of the first empty one, or the list's end */
  const int most = (int)(sizeof E.pic / sizeof E.pic[0]);
  int k = 0;
  while (k < most && E.pic[k].name[0] && strcmp(E.pic[k].name, name)) ++k;
  return k;
}
static int pic_by(int k, float need) { /* by how much a picture is made smaller */
  int by = WORN < LIV_PAGE && (E.pic[k].w > 2048 || E.pic[k].h > 2048) ? 2 : 1; /* (a phone's memory) */
  float all = 0;
  for (int i = 0; !E.all && i < E.l.n; ++i) { /* (once a step; a copy takes no more) */
    int j = 0;
    while (strcmp(E.l.layer[j].pic, E.l.layer[i].pic)) ++j;
    const float w = j == i ? pic_need(E.l.layer[i].pic) : 0;
    all += w * w;
  }
  if (!E.all) E.all = fmaxf(all, 1);
  while (need > 0 && (float)(E.pic[k].w / by) > 1.4f * need * sqrtf(PICS_ALL / E.all) && by < 64) by *= 2;
  return by;
}
static int pic_find(const char *name) {
  const int most = (int)(sizeof E.pic / sizeof E.pic[0]);
  int k = pic_at(name);
  if (k < most && E.pic[k].name[0]) return k;
  if (k == most) { /* (more pictures than layers were tried: from the start again) */
    for (k = 0; k < most; ++k) glDeleteTextures(1, &E.pic[k].tex);
    memset(E.pic, 0, sizeof E.pic), k = 0;
  }
  size_t n;
  int w = 1, h = 1;
  uint8_t *b = s3_read(file_of(E.dir, name), &n, 64u << 20);
  unsigned char *px = b ? hud_picture(b, n, &w, &h) : NULL;
  E.read += w * h;
  snprintf(E.pic[k].name, sizeof E.pic[k].name, "%s", name);
  E.pic[k].aspect = (float)h / (float)w, E.pic[k].w = w, E.pic[k].h = h, E.pic[k].need = pic_need(name), E.pic[k].by = pic_by(k, E.pic[k].need);
  if (px) hud_picture_shrink(px, &w, &h, E.pic[k].by);
  E.pic[k].tex = px ? picture_tex(px, w, h) : 0;
  if (!px) fprintf(stderr, "livery: %s/%s cannot be read\n", E.dir, name);
  free(b), free(px);
  return k;
}
/* the livery's pictures read, PICS_STEP of them at a time: 1 when all are there. When they are too much together, what is over its share is read again,
 * smaller; so is one that was made smaller and is far larger on the car now */
static int pics_ready(const livery *l) {
  const int most = (int)(sizeof E.pic / sizeof E.pic[0]);
  float sum = 0;
  E.l = *l, E.read = 0, E.all = 0;
  for (int k = 0; k < most; ++k) sum += E.pic[k].tex ? (float)E.pic[k].w * (float)E.pic[k].h / (float)(E.pic[k].by * E.pic[k].by) : 0;
  for (int i = 0; i < l->n; ++i) {
    const int k = pic_at(l->layer[i].pic);
    if (k < most && E.pic[k].tex && ((E.pic[k].by > 1 && pic_need(l->layer[i].pic) > 1.5f * E.pic[k].need) || (sum > PICS_ALL && pic_by(k, pic_need(l->layer[i].pic)) > E.pic[k].by))) {
      int last = k;
      while (last + 1 < most && E.pic[last + 1].name[0]) ++last;
      glDeleteTextures(1, &E.pic[k].tex);
      E.pic[k] = E.pic[last], memset(&E.pic[last], 0, sizeof E.pic[last]);
    } else if (k < most && E.pic[k].name[0]) continue;
    if (E.read >= PICS_STEP) return 0;
    pic_find(l->layer[i].pic);
  }
  return 1;
}
uint32_t liv_pic(const char *pic, float *aspect) {
  *aspect = 1.0f;
  if (!E.open) return 0;
  const int k = pic_find(pic);
  *aspect = E.pic[k].aspect;
  return E.pic[k].tex;
}

/* a page with the layers from the one to before the other: over the body's colour if it starts at the bottom, or between two pages that are there */
static uint32_t bake(const livery *l, int from, int to, int size, uint32_t under, uint32_t over, uint32_t *fbo) {
  static const float ONE[4] = { 1, 1, 1, 1 };
  uint32_t one_fbo = 0, page_fbo = 0;
  paint_begin();
  const uint32_t page = target(size, &page_fbo), one = page ? target(size, &one_fbo) : 0;
  if (!one) {
    if (page) glDeleteTextures(1, &page), glDeleteFramebuffers(1, &page_fbo);
    paint_end();
    return 0;
  }
  glViewport(0, 0, size, size);
  glBindFramebuffer(GL_FRAMEBUFFER, page_fbo);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT);
  if (under) hud_page_tris(under, WHOLE, 6, ONE, 0);
  else if (!from && l->fill && E.paint) {
    const float mul[4] = { (float)(l->fill >> 16 & 255) / 255.0f, (float)(l->fill >> 8 & 255) / 255.0f, (float)(l->fill & 255) / 255.0f, 1.0f };
    hud_page_tris(E.paint, WHOLE, 6, mul, 0);
  }
  for (int i = from; i < to; ++i) {
    const liv_layer *q = &l->layer[i];
    const float mul[4] = { q->alpha, q->alpha, q->alpha, q->alpha };
    const int k = pic_find(q->pic);
    tris o = { 0 };
    if (E.pic[k].tex) lay(q, E.pic[k].aspect, &o);
    if (o.n) {
      float b[4] = { 1, 1, 0, 0 }; /* (the part of the page it is on: a small one costs little) */
      for (int j = 0; j < 4 * o.n; j += 4)
        for (int c = 0; c < 2; ++c) b[c] = fminf(b[c], o.v[j + c]), b[2 + c] = fmaxf(b[2 + c], o.v[j + c]);
      for (int c = 0; c < 4; ++c) b[c] = fminf(fmaxf(b[c] * (float)size + (c < 2 ? -1.0f : 2.0f), 0), (float)size);
      /* by itself first, each face in its place once (a page is shared by faces: over each other a faint picture would be strong there), then onto the page */
      glBindFramebuffer(GL_FRAMEBUFFER, one_fbo);
      glClear(GL_COLOR_BUFFER_BIT); /* (all of it: a phone's GPU need not read it back then) */
      glEnable(GL_SCISSOR_TEST);
      glScissor((int)b[0], (int)b[1], (int)b[2] - (int)b[0], (int)b[3] - (int)b[1]);
      hud_page_tris(E.pic[k].tex, o.v, o.n, ONE, 0);
      glBindFramebuffer(GL_FRAMEBUFFER, page_fbo);
      hud_page_tris(one, WHOLE, 6, mul, 1);
      glDisable(GL_SCISSOR_TEST);
    }
    free(o.v);
  }
  if (over) hud_page_tris(over, WHOLE, 6, ONE, 1);
  glDeleteTextures(1, &one), glDeleteFramebuffers(1, &one_fbo);
  if (fbo) *fbo = page_fbo;
  else glDeleteFramebuffers(1, &page_fbo);
  paint_end();
  return page;
}

static void parts_forget(void) {
  if (E.under) glDeleteTextures(1, &E.under);
  if (E.over) glDeleteTextures(1, &E.over);
  E.under = E.over = 0;
}
void liv_edit_close(void) {
  for (size_t i = 0; i < sizeof E.pic / sizeof E.pic[0]; ++i)
    if (E.pic[i].tex) glDeleteTextures(1, &E.pic[i].tex);
  parts_forget();
  if (E.page) glDeleteTextures(1, &E.page);
  if (E.paint) glDeleteTextures(1, &E.paint);
  if (E.ink) glDeleteTextures(1, &E.ink);
  free(E.tri), free(E.seen), free(E.on), free(E.line), free(E.of), free(E.piece);
  memset(&E, 0, sizeof E);
  for (int i = 0; i < 8; ++i)
    if (W[i].slot == LIV_EDIT) glDeleteTextures(1, &W[i].tex), memset(&W[i], 0, sizeof W[i]);
  ++edit_gen;
}
/* What of the car is in front, looked at from each side: a picture goes on that alone, not on the far door behind the window too (but on the
 * boot under a wing: half a metre is let through). The car's faces (all of them) are drawn into a small depth picture; a face of the page is seen where it is no more than DEEP behind. */
#define SEE_W 460
#define SEE_H 230
#define SEE_K 8.0f /* (its pixels a unit; the car's middle is at half its width and 0.4 of its height) */
#define DEEP 5.0f
static void see_faces(int all) {
  float *z = malloc(sizeof(float) * SEE_W * SEE_H), r[3], u[3], e[3];
  E.seen = calloc((size_t)E.n, 1);
  for (int side = 0; z && E.seen && side < 5; ++side) {
    liv_axes(side, r, u, e);
    for (int i = 0; i < SEE_W * SEE_H; ++i) z[i] = -1e9f;
    for (int pass = 0; pass < 2; ++pass)
      for (int k = 0; k < (pass ? E.n : all); ++k) {
        const float *t = E.tri + 24 * k;
        float p[3][3];
        for (int i = 0; i < 3; ++i) /* (a tenth of a unit, a centimetre, a place) */
          for (int j = 0; j < 3; ++j) {
            const float *a = j == 0 ? r : j == 1 ? u : e;
            p[i][j] = (t[8 * i] * a[0] + t[8 * i + 1] * a[1] + t[8 * i + 2] * a[2]) * (j < 2 ? SEE_K : 1.0f) + (j == 0 ? 0.5f * SEE_W : j == 1 ? 0.4f * SEE_H : 0);
          }
        const float det = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]);
        if (pass) { /* seen: a corner, the middle of an edge or its own middle is in front */
          static const float AT[7][3] = { { 0.8f, 0.1f, 0.1f }, { 0.1f, 0.8f, 0.1f }, { 0.1f, 0.1f, 0.8f }, { 0.45f, 0.45f, 0.1f }, { 0.1f, 0.45f, 0.45f }, { 0.45f, 0.1f, 0.45f }, { 0.34f, 0.33f, 0.33f } };
          for (int i = 0; i < 7; ++i) {
            const float *a = AT[i];
            const int x = (int)(a[0] * p[0][0] + a[1] * p[1][0] + a[2] * p[2][0]), y = (int)(a[0] * p[0][1] + a[1] * p[1][1] + a[2] * p[2][1]);
            const float off = x < 0 || y < 0 || x >= SEE_W || y >= SEE_H ? 0 : z[y * SEE_W + x] - (a[0] * p[0][2] + a[1] * p[1][2] + a[2] * p[2][2]);
            if (off < DEEP) E.seen[k] |= (uint8_t)(1 << side);
          }
          continue;
        }
        if (fabsf(det) < 1e-6f) continue;
        const int x0 = (int)fmaxf(0, floorf(fminf(p[0][0], fminf(p[1][0], p[2][0])))), x1 = (int)fminf(SEE_W - 1, fmaxf(p[0][0], fmaxf(p[1][0], p[2][0])));
        const int y0 = (int)fmaxf(0, floorf(fminf(p[0][1], fminf(p[1][1], p[2][1])))), y1 = (int)fminf(SEE_H - 1, fmaxf(p[0][1], fmaxf(p[1][1], p[2][1])));
        for (int y = y0; y <= y1; ++y)
          for (int x = x0; x <= x1; ++x) {
            const float fx = (float)x + 0.5f - p[0][0], fy = (float)y + 0.5f - p[0][1];
            const float a = (fx * (p[2][1] - p[0][1]) - fy * (p[2][0] - p[0][0])) / det, b = (fy * (p[1][0] - p[0][0]) - fx * (p[1][1] - p[0][1])) / det;
            if (a < 0 || b < 0 || a + b > 1) continue;
            const float d = p[0][2] + a * (p[1][2] - p[0][2]) + b * (p[2][2] - p[0][2]);
            if (d > z[y * SEE_W + x]) z[y * SEE_W + x] = d;
          }
      }
  }
  if (!z && E.seen) memset(E.seen, 31, (size_t)E.n);
  free(z);
}

/* the side each face looks to most, of those it is seen from: the one it is on the sheet with */
static void best_sides(void) {
  float r[3], u[3], e[3];
  E.on = malloc((size_t)E.n);
  for (int i = 0; E.on && i < E.n; ++i) {
    float best = 0.1f;
    E.on[i] = LIV_FLAT;
    for (int k = 0; k < LIV_FLAT; ++k) {
      if (!(E.seen[i] >> k & 1)) continue;
      liv_axes(k, r, u, e);
      const float f = facing(E.tri + 24 * i, e);
      if (f > best) best = f, E.on[i] = (uint8_t)k;
    }
  }
}
/* The number plates are one place on the page for the front and the rear, and a car's black trim (the windows' frames, the wheel arches, the seats) is often
 * one small patch for all of it: a picture laid on one side would show on all of those. The faces where no paint is (m: wpk_page_mask's), and whose place on
 * the page another side's face has too, are left out. (Paint two sides share, the mirrors' on most cars, has a picture on both.) */
static int on_page(const float *t, float u, float v) {
  int pos = 0, neg = 0;
  for (int i = 0; i < 3; ++i) {
    const float *a = t + 8 * i + 6, *b = t + 8 * ((i + 1) % 3) + 6, d = (b[0] - a[0]) * (v - a[1]) - (b[1] - a[1]) * (u - a[0]);
    pos += d > 1e-7f, neg += d < -1e-7f;
  }
  return pos != neg && !(pos && neg); /* (a face that is a mere point or line there covers nothing) */
}
static int painted(const uint8_t *m, int w, int h, float u, float v) {
  const int x = (int)(u * (float)w), y = (int)(v * (float)h);
  return m && x >= 0 && y >= 0 && x < w && y < h && m[y * w + x] > 40;
}
static void leave_shared(const uint8_t *m, int w, int h) {
  uint8_t *out = calloc((size_t)E.n, 1);
  float (*at)[6] = malloc((size_t)E.n * sizeof *at); /* each face's box on the page and its middle there */
  for (int i = 0; at && i < E.n; ++i) {
    const float *t = E.tri + 24 * i;
    for (int k = 0; k < 2; ++k)
      at[i][k] = fminf(t[6 + k], fminf(t[14 + k], t[22 + k])), at[i][2 + k] = fmaxf(t[6 + k], fmaxf(t[14 + k], t[22 + k])), at[i][4 + k] = (t[6 + k] + t[14 + k] + t[22 + k]) / 3.0f;
  }
  for (int i = 0; at && out && i < E.n; ++i) {
    const float *a = at[i];
    if (E.on[i] == LIV_FLAT || painted(m, w, h, a[4], a[5])) continue;
    for (int k = 0; !out[i] && k < E.n; ++k) {
      const float *b = at[k];
      if (E.on[k] == E.on[i] || a[0] > b[2] || b[0] > a[2] || a[1] > b[3] || b[1] > a[3]) continue;
      /* (without a mask what is paint is not known: the plates alone, front and rear) */
      if (!m && !(E.on[i] >= LIV_FRONT && E.on[k] >= LIV_FRONT && E.on[k] < LIV_FLAT)) continue;
      out[i] = (uint8_t)(on_page(E.tri + 24 * k, a[4], a[5]) || on_page(E.tri + 24 * i, b[4], b[5]));
    }
  }
  for (int i = 0; out && i < E.n; ++i)
    if (out[i]) E.seen[i] = 0, E.on[i] = LIV_FLAT;
  free(out), free(at);
}
/* the fill colour goes where the paint is, as strongly as that shows there: the lines, lamps and trim of the page stay */
static void paint_mask(const uint8_t *m, int w, int h) {
  int hist[256] = { 0 }, top = 255;
  uint8_t *px = m ? malloc((size_t)w * h * 4) : NULL;
  for (int i = 0; px && i < w * h; ++i) ++hist[m[i]];
  for (int n = 0, all = px ? w * h - hist[0] : 0; top > 32 && (n += hist[top]) < all / 10;) --top;
  for (int i = 0; px && i < w * h; ++i) memset(px + 4 * i, m[i] >= top ? 255 : m[i] * 255 / top, 4);
  if (px) E.paint = hud_picture_tex(px, w, h);
  free(px);
}
/* ---- the sheet: the page itself, which has each of the car's panels once. Its pieces are the faces of one side that hang together there ---- */
typedef struct { int u, v, side, face; } weld; /* a corner's place on the page */
static int by_weld(const void *x, const void *y) {
  const weld *p = x, *q = y;
  return p->u != q->u ? p->u - q->u : p->v != q->v ? p->v - q->v : p->side - q->side;
}
static int root(int *up, int i) {
  while (up[i] != i) i = up[i] = up[up[i]];
  return i;
}
static void sheet_pieces(void) {
  const int n = E.n * 3;
  weld *c = malloc((size_t)n * sizeof *c);
  int *to = malloc((size_t)E.n * sizeof *to);
  E.of = malloc((size_t)E.n * sizeof *E.of), E.piece = calloc((size_t)E.n, sizeof *E.piece);
  if (!E.piece || !E.of || !c || !to) free(E.piece), E.piece = NULL;
  for (int round = 0; E.piece && round < 3; ++round) {
    for (int i = 0; i < n; ++i) c[i] = (weld){ (int)lrintf(E.tri[8 * i + 6] * LIV_PAGE), (int)lrintf(E.tri[8 * i + 7] * LIV_PAGE), E.on[i / 3], i / 3 };
    qsort(c, (size_t)n, sizeof *c, by_weld);
    for (int i = 0; i < E.n; ++i) E.of[i] = i, to[i] = -1;
    for (int i = 1; i < n; ++i)
      if (!by_weld(&c[i - 1], &c[i])) E.of[root(E.of, c[i].face)] = root(E.of, c[i - 1].face);
    memset(E.piece, 0, (size_t)E.n * sizeof *E.piece);
    for (int i = 0; i < E.n; ++i) { /* (m: how the side runs over the page first, all its faces together) */
      const float *t = E.tri + 24 * i, u1 = t[14] - t[6], v1 = t[15] - t[7], u2 = t[22] - t[6], v2 = t[23] - t[7], half = u1 * v2 - u2 * v1 < 0 ? -0.5f : 0.5f, area = half * (u1 * v2 - u2 * v1);
      struct piece *q = &E.piece[E.of[i] = root(E.of, i)];
      float p[3][2];
      if (E.on[i] >= LIV_FLAT) continue;
      flat_face(t, E.on[i], p), q->area += area;
      for (int k = 0; k < 2; ++k) {
        const float a = p[1][k] - p[0][k], b = p[2][k] - p[0][k];
        q->m[2 * k] += half * (a * v2 - b * v1), q->m[2 * k + 1] += half * (b * u1 - a * u2), q->mid[k] += area * (t[6 + k] + t[14 + k] + t[22 + k]) / 3.0f;
      }
    }
    if (round == 2) break;
    /* a round edge (a fender's, along a side) goes with the much larger piece it hangs on, as far as a picture on that side reaches it */
    for (int i = 0, j; i < n; i = j)
      for (j = i + 1; j < n && c[j].u == c[i].u && c[j].v == c[i].v; ++j)
        for (int k = i; k < j; ++k) {
          const int x = E.of[c[j].face], y = E.of[c[k].face], a = E.piece[x].area < E.piece[y].area ? x : y, b = x + y - a;
          if (E.piece[a].area * 4.0f < E.piece[b].area && (to[a] < 0 || E.piece[to[a]].area < E.piece[b].area)) to[a] = b;
        }
    for (int i = 0; i < E.n; ++i) to[i] = to[i] < 0 ? LIV_FLAT : E.on[to[i]];
    for (int i = 0; i < E.n; ++i) {
      const int side = to[E.of[i]];
      float r[3], u[3], e[3];
      if (side >= LIV_FLAT || E.on[i] >= LIV_FLAT || !(E.seen[i] >> side & 1)) continue;
      liv_axes(side, r, u, e);
      if (facing(E.tri + 24 * i, e) > FACING) E.on[i] = (uint8_t)side;
    }
  }
  for (int i = 0; E.piece && i < E.n; ++i) { /* (and then the page over the side) */
    struct piece *q = &E.piece[i];
    const float a = q->m[0], b = q->m[1], d = q->m[2], e = q->m[3], det = a * e - b * d, k = q->area;
    if (k <= 0) continue;
    q->mid[0] /= k, q->mid[1] /= k;
    if (fabsf(det) < 1e-3f * k * k) q->m[0] = q->m[3] = 0.02f, q->m[1] = q->m[2] = 0; /* (folded over itself: a middling size) */
    else q->m[0] = e * k / det, q->m[1] = -b * k / det, q->m[2] = -d * k / det, q->m[3] = a * k / det;
  }
  free(c), free(to);
}
/* how large a piece is on the car */
static float on_car(const struct piece *q) { return q->area / fmaxf(fabsf(q->m[0] * q->m[3] - q->m[1] * q->m[2]), 1e-9f); }
void liv_sheet_body(float lo[2], float hi[2]) {
  lo[0] = lo[1] = 1, hi[0] = hi[1] = 0;
  for (int i = 0; i < E.n_own * 3; ++i)
    for (int k = 0; k < 2 && E.on[i / 3] < LIV_FLAT && on_car(&E.piece[E.of[i / 3]]) > 50.0f; ++k) /* (half a square metre) */
      lo[k] = fminf(lo[k], E.tri[8 * i + 6 + k]), hi[k] = fmaxf(hi[k], E.tri[8 * i + 6 + k]);
}
/* how far (squared) a face is from a place, and the nearest one of it, as its corners' shares */
static float near_face(const float p[3][2], float x, float y, float w[3]) {
  const float det = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]);
  float least = 1e18f;
  if (fabsf(det) > 1e-12f) {
    w[1] = ((x - p[0][0]) * (p[2][1] - p[0][1]) - (y - p[0][1]) * (p[2][0] - p[0][0])) / det, w[2] = ((y - p[0][1]) * (p[1][0] - p[0][0]) - (x - p[0][0]) * (p[1][1] - p[0][1])) / det;
    w[0] = 1 - w[1] - w[2];
    if (w[0] >= 0 && w[1] >= 0 && w[2] >= 0) return 0;
  }
  for (int i = 0; i < 3; ++i) {
    const float *a = p[i], *b = p[(i + 1) % 3], dx = b[0] - a[0], dy = b[1] - a[1], k = fminf(fmaxf(((x - a[0]) * dx + (y - a[1]) * dy) / fmaxf(dx * dx + dy * dy, 1e-18f), 0), 1);
    const float ex = a[0] + k * dx - x, ey = a[1] + k * dy - y;
    if (ex * ex + ey * ey < least) least = ex * ex + ey * ey, w[i] = 1 - k, w[(i + 1) % 3] = k, w[(i + 2) % 3] = 0;
  }
  return least;
}
/* the sheet's place for one of a side (side LIV_FLAT: the other way round, to the side that is there), by the nearest face; of two there, the larger piece's.
 * from, to: the place asked for, moved onto the car, and the other one */
static int across(int side, float from[2], float to[2], float m[4]) {
  float least = 1e18f, best[2][2] = { { 0 } };
  int at = -1;
  for (int i = 0; i < E.n_own; ++i) {
    const float *t = E.tri + 24 * i, page[3][2] = { { t[6], t[7] }, { t[14], t[15] }, { t[22], t[23] } };
    float p[3][2], w[3];
    if (E.on[i] >= LIV_FLAT || (side < LIV_FLAT && E.on[i] != side)) continue;
    flat_face(t, E.on[i], p);
    const float (*a)[2] = side < LIV_FLAT ? (const float(*)[2])p : page, (*b)[2] = side < LIV_FLAT ? page : (const float(*)[2])p;
    float off[2]; /* (from the box round it: most are out at once) */
    for (int k = 0; k < 2; ++k) off[k] = fmaxf(fmaxf(fminf(a[0][k], fminf(a[1][k], a[2][k])) - from[k], from[k] - fmaxf(a[0][k], fmaxf(a[1][k], a[2][k]))), 0);
    if (off[0] * off[0] + off[1] * off[1] > least) continue;
    const float d = near_face(a, from[0], from[1], w);
    if (d > least || (d == least && E.piece[E.of[i]].area <= E.piece[E.of[at]].area)) continue;
    least = d, at = i;
    for (int k = 0; k < 2; ++k) best[0][k] = w[0] * a[0][k] + w[1] * a[1][k] + w[2] * a[2][k], best[1][k] = w[0] * b[0][k] + w[1] * b[1][k] + w[2] * b[2][k];
  }
  memcpy(from, best[0], sizeof best[0]), memcpy(to, best[1], sizeof best[1]);
  if (m && at >= 0) memcpy(m, E.piece[E.of[at]].m, 4 * sizeof *m);
  return at < 0 ? 0 : E.on[at];
}
void liv_to_sheet(int side, float x, float y, float out[2], float m[4]) {
  float p[2] = { x, y };
  across(side, p, out, m);
}
int liv_from_sheet(float at[2], float out[2], float m[4]) { return across(LIV_FLAT, at, out, m); }

typedef struct { int a[2], b[2], side; float n[3]; } edge;
static int by_edge(const void *x, const void *y) {
  const edge *p = x, *q = y;
  return p->a[0] != q->a[0] ? p->a[0] - q->a[0] : p->a[1] != q->a[1] ? p->a[1] - q->a[1] : p->b[0] != q->b[0] ? p->b[0] - q->b[0] : p->b[1] - q->b[1];
}
#define FINE 4096.0f /* (a corner's place on the page, for the lines) */
#define CREASE 0.9f  /* (the cosine: where the body turns by more than 26 degrees there is a line) */
#define DOT (1.0f / 480.0f) /* (the names' letters: 7 of these high) */
static void sheet_lines(void) {
  edge *ed = malloc((size_t)E.n_own * 3 * sizeof *ed);
  int n = 0;
  E.line = malloc(((size_t)E.n_own * 3 + 5 * 5 * 7 * 5) * 4 * sizeof(float));
  for (int i = 0; ed && E.line && i < E.n_own; ++i) {
    const float *t = E.tri + 24 * i, len = outward(t, ed[n].n);
    int p[3][2];
    for (int k = 0; k < 6; ++k) p[k / 2][k % 2] = (int)lrintf(t[8 * (k / 2) + 6 + k % 2] * FINE);
    if (fabsf(len) < 1e-7f || !((p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]))) continue; /* (what only joins two strips) */
    const float nx = ed[n].n[0] / len, ny = ed[n].n[1] / len, nz = ed[n].n[2] / len;
    for (int k = 0; k < 3; ++k) {
      const int *a = p[k], *b = p[(k + 1) % 3], *c = p[(k + 2) % 3];
      if (a[0] == b[0] && a[1] == b[1]) continue;
      if (a[0] > b[0] || (a[0] == b[0] && a[1] > b[1])) a = b, b = p[k];
      ed[n++] = (edge){ { a[0], a[1] }, { b[0], b[1] }, (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 0, { nx, ny, nz } };
    }
  }
  if (n) qsort(ed, (size_t)n, sizeof *ed, by_edge);
  for (int pass = 0; pass < 2; ++pass) { /* where faces are on one side of it only, then where the body has an edge */
    for (int i = 0, j; i < n; i = j) {
      float most = -1;
      for (j = i + 1; j < n && !by_edge(&ed[i], &ed[j]);) ++j;
      for (int k = i; k < j; ++k)
        for (int q = i; q < j; ++q)
          if (ed[k].side && !ed[q].side) most = fmaxf(most, fabsf(ed[k].n[0] * ed[q].n[0] + ed[k].n[1] * ed[q].n[1] + ed[k].n[2] * ed[q].n[2]));
      if (pass ? most < 0 || most >= CREASE : most >= 0) continue;
      for (int k = 0; k < 2; ++k) E.line[4 * E.n_line + k] = (float)ed[i].a[k] / FINE, E.line[4 * E.n_line + 2 + k] = (float)ed[i].b[k] / FINE;
      ++E.n_line;
    }
    if (!pass) E.n_rim = E.n_line;
  }
  E.n_edge = E.n_line;
  free(ed);
  /* the sides' names, each on its side's largest piece and the way up a picture there is: a letter's dots in a row are a line */
  for (int side = 0; E.line && side < LIV_FLAT; ++side) {
    const struct piece *q = NULL;
    float most = 0;
    for (int i = 0; i < E.n_own; ++i) { /* (the largest on the car: a lamp has much of the page) */
      const struct piece *o = &E.piece[E.of[i]];
      if (E.on[i] == side && on_car(o) > most) most = on_car(o), q = o;
    }
    if (!q) continue;
    const float len = hypotf(q->m[0], q->m[2]), rx = DOT * q->m[0] / len, ry = DOT * q->m[2] / len, x0 = -3.0f * (float)strlen(LIV_SIDE[side]);
    for (int c = 0; LIV_SIDE[side][c]; ++c)
      for (int row = 0; row < 7; ++row)
        for (int k = 0, to, bits = hud_ui_glyph(LIV_SIDE[side][c])[row]; k < 5; k = to + 1) {
          for (to = k; to < 5 && bits >> (4 - to) & 1;) ++to;
          const float x = x0 + (float)(6 * c + k), x1 = x0 + (float)(6 * c + to), y = 3.0f - (float)row;
          if (to == k) continue;
          float *l = E.line + 4 * E.n_line++;
          l[0] = q->mid[0] + x * rx - y * ry, l[1] = q->mid[1] + x * ry + y * rx, l[2] = q->mid[0] + x1 * rx - y * ry, l[3] = q->mid[1] + x1 * ry + y * rx;
        }
  }
}
static int shape_open(const char *car_file) {
  liv_edit_close();
  int all = 0;
  E.n = wpk_page_mesh(car_file, &E.tri, &E.n_own, &all);
  if (E.n_own <= 0) return liv_edit_close(), -1;
  int w = 0, h = 0;
  uint8_t *m = wpk_page_mask(car_file, &w, &h);
  see_faces(all);
  if (E.seen) best_sides();
  if (E.on) leave_shared(m, w, h);
  paint_mask(m, w, h);
  free(m);
  for (int k = 0; k < 3; ++k) E.box[k] = 1e9f, E.box[3 + k] = -1e9f;
  for (int i = 0; i < E.n * 3; ++i)
    for (int k = 0; k < 3; ++k) {
      const float v = E.tri[8 * i + k];
      E.box[k] = v < E.box[k] ? v : E.box[k], E.box[3 + k] = v > E.box[3 + k] ? v : E.box[3 + k];
    }
  if (E.on) sheet_pieces();
  if (E.piece) sheet_lines();
  return E.line ? 0 : (liv_edit_close(), -1);
}
int liv_edit_open(const char *car_file, const char *car, int slot, const livery *l) {
  if (shape_open(car_file) != 0) return -1;
  E.open = 1, E.slot = slot;
  snprintf(E.car, sizeof E.car, "%s", car);
  snprintf(E.dir, sizeof E.dir, "%s", liv_dir(car, slot));
  return liv_edit_bake(l);
}
int liv_edit_bake(const livery *l) {
  if (!E.open) return -1;
  if (!pics_ready(l)) return 1;
  int one = -1, more = !E.page || l->n != E.was.n || l->fill != E.was.fill;
  for (int i = 0; !more && i < l->n; ++i)
    if (memcmp(&l->layer[i], &E.was.layer[i], sizeof l->layer[i])) more = one >= 0, one = i;
  if (more || one < 0 || one != E.mid) parts_forget();
  if (!more && one >= 0 && !E.under) E.mid = one, E.under = bake(l, 0, one, WORN, 0, 0, NULL), E.over = bake(l, one + 1, l->n, WORN, 0, 0, NULL);
  const uint32_t page = E.under && E.over ? bake(l, one, one + 1, WORN, E.under, E.over, NULL) : bake(l, 0, l->n, WORN, 0, 0, NULL);
  if (!page) return -1;
  E.was = *l;
  if (E.page) glDeleteTextures(1, &E.page);
  E.page = page;
  glBindTexture(GL_TEXTURE_2D, page), glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  ++edit_gen;
  return 0;
}
/* the sheet's lines from the i-th on for a drawing where its place (x0, y0) is 0 and k of it is 1, y down; `wide` across, which the ink's soft edges are half
 * of. Six corners a line; free it */
static float *ink_lines(int i, int to, float x0, float y0, float k, float wide) {
  float *out = malloc(sizeof(float) * 24 * (size_t)(1 + to - i)), *v = out;
  for (; out && i < to; ++i) {
    const float *l = E.line + 4 * i, dx = l[2] - l[0], dy = l[3] - l[1], w = 0.5f * wide / fmaxf(hypotf(dx, dy), 1e-6f);
    static const signed char AT[6][2] = { { 0, 1 }, { 1, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { 0, -1 } };
    for (int c = 0; c < 6; ++c, v += 4)
      v[0] = (l[0] + (float)AT[c][0] * dx - (float)AT[c][1] * w * dy - x0) / k, v[1] = (y0 - l[1] - (float)AT[c][0] * dy - (float)AT[c][1] * w * dx) / k, v[2] = 0.5f, v[3] = 0.5f + 0.5f * (float)AT[c][1];
  }
  if (!E.ink) E.ink = hud_picture_tex((const unsigned char[16]){ 0, 0, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 0 }, 1, 4);
  return out;
}
void liv_edit_draw(const float mid[2], float k, float x, float y, const float clip[4]) {
  static const float ONE[4] = { 1, 1, 1, 1 }, INNER[4] = { 0, 0, 0, 0.45f }, RIM[4] = { 0.55f, 0.55f, 0.6f, 1 };
  const float x0 = mid[0] - x * k, y0 = mid[1] + y * k; /* (the screen's top left) */
  float *v = E.view ? malloc(sizeof(float) * 12 * (size_t)E.n_own) : NULL;
  if (!v) return;
  for (int i = 0; i < E.n_own * 3; ++i) {
    const float *t = E.tri + 8 * i + 6;
    v[4 * i] = (t[0] - x0) / k, v[4 * i + 1] = (y0 - t[1]) / k, v[4 * i + 2] = t[0], v[4 * i + 3] = t[1];
  }
  hud_ui_tris(E.view, v, 3 * E.n_own, ONE, clip);
  free(v);
  if ((v = ink_lines(0, E.n_edge, x0, y0, k, 1.8f * k))) hud_ui_tris(E.ink, v + 24 * E.n_rim, 6 * (E.n_edge - E.n_rim), INNER, clip), hud_ui_tris(E.ink, v, 6 * E.n_rim, RIM, clip);
  free(v);
}

/* what the bound framebuffer holds (its colours times its alpha) as a PNG */
static int read_png(int size, const char *to) {
  uint8_t *px = malloc((size_t)size * size * 4);
  if (!px) return -1;
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, px);
  for (size_t i = 0, n = (size_t)size * size; i < n; ++i) {
    uint8_t *p = px + 4 * i;
    for (int c = 0; c < 3 && p[3] && p[3] < 255; ++c) {
      const int v = (p[c] * 255 + p[3] / 2) / p[3];
      p[c] = (uint8_t)(v > 255 ? 255 : v);
    }
  }
  size_t n = 0;
  uint8_t *png = s3_png(px, size, size, 1, &n);
  free(px);
  const int bad = !png || s3_write(to, png, n) != 0;
  free(png);
  return bad ? -1 : 0;
}
int liv_edit_save(const livery *l) {
  uint32_t fbo;
  if (!E.open) return -1;
  while (!pics_ready(l)) continue;
  parts_forget(); /* (room for the whole page) */
  const uint32_t page = bake(l, 0, l->n, LIV_PAGE, 0, 0, &fbo);
  if (!page) return -1;
  paint_begin();
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  const int bad = read_png(LIV_PAGE, file_of(E.dir, "page.png"));
  glDeleteFramebuffers(1, &fbo), glDeleteTextures(1, &page);
  paint_end();
  liv_changed();
  return bad;
}

/* ---- the template: the page as it is, to paint over. Its lines and the sides' names on nothing; and the car's paint, white, with what is not paint on it ---- */
int liv_template(const char *car_file, uint32_t page, const char *to, const char *to_paint) {
  static const float ONE[4] = { 1, 1, 1, 1 }, INK[4] = { 0.08f, 0.08f, 0.11f, 1 };
  uint32_t fbo = 0;
  if (shape_open(car_file) != 0) return -1;
  float *line = ink_lines(0, E.n_edge, 0, 1, 1, 4.0f / LIV_PAGE), *name = ink_lines(E.n_edge, E.n_line, 0, 1, 1, 2.0f * DOT);
  paint_begin();
  const uint32_t t = line && name ? target(LIV_PAGE, &fbo) : 0;
  int bad = !t;
  if (t) {
    glViewport(0, 0, LIV_PAGE, LIV_PAGE);
    glClearColor(0, 0, 0, 1), glClear(GL_COLOR_BUFFER_BIT);
    hud_page_tris(page, WHOLE, 6, ONE, 1);
    if (E.paint) hud_page_tris(E.paint, WHOLE, 6, ONE, 1);
    bad = read_png(LIV_PAGE, to_paint);
    glClearColor(0, 0, 0, 0), glClear(GL_COLOR_BUFFER_BIT);
    for (int i = 0; i < 6 * E.n_line; ++i) { /* (up here) */
      float *v = i < 6 * E.n_edge ? line + 4 * i : name + 4 * (i - 6 * E.n_edge);
      v[1] = 1 - v[1];
    }
    hud_page_tris(E.ink, line, 6 * E.n_edge, INK, 1), hud_page_tris(E.ink, name, 6 * (E.n_line - E.n_edge), INK, 1);
    bad |= read_png(LIV_PAGE, to);
    glDeleteFramebuffers(1, &fbo), glDeleteTextures(1, &t);
  }
  paint_end();
  free(line), free(name);
  liv_edit_close();
  return bad;
}
