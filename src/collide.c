#include "collide.h"

#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef _WIN32
#include <sys/mman.h>
#endif

typedef struct {
  char magic[4];
  uint32_t n_tri;
  float cell, x0, z0;
  uint32_t gw, gh, cell_off, tri_off, list_off;
} wcl_header;

/* the file in memory: mapped, or (Windows / Switch without mmap) read whole */
static void *map_file(const char *path, size_t *size) {
#if defined(_WIN32) || defined(__SWITCH__)
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  void *p = n > 0 ? malloc((size_t)n) : NULL;
  if (p && fread(p, 1, (size_t)n, f) != (size_t)n) free(p), p = NULL;
  fclose(f);
  *size = p ? (size_t)n : 0;
  return p;
#else
  int fd = open(path, O_RDONLY);
  if (fd < 0) return NULL;
  struct stat st;
  if (fstat(fd, &st) != 0 || st.st_size <= 0) {
    close(fd);
    return NULL;
  }
  void *p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  *size = (size_t)st.st_size;
  return p == MAP_FAILED ? NULL : p;
#endif
}

static void unmap_file(void *p, size_t size) {
#if defined(_WIN32) || defined(__SWITCH__)
  (void)size;
  free(p);
#else
  munmap(p, size);
#endif
}

static int fits(size_t size, uint32_t off, uint64_t n, uint32_t rec) { return off % 4 == 0 && off <= size && n <= (size - off) / rec; }

/* the whole file checked once, so that no query can leave it: a downloaded map may be damaged */
static int wcl_ok(const void *p, size_t size) {
  const wcl_header *h = (const wcl_header *)p;
  if (!(h->cell >= 1.0f && h->cell < 1e7f && fabsf(h->x0) < 1e7f && fabsf(h->z0) < 1e7f) || !h->gw || !h->gh || h->gw > 1u << 20 || h->gh > 1u << 20) return 0;
  const uint64_t n_cell = (uint64_t)h->gw * h->gh;
  if (!fits(size, h->cell_off, n_cell, 8) || !fits(size, h->tri_off, h->n_tri, sizeof(col_tri)) || h->list_off % 4 || h->list_off > size) return 0;
  const uint32_t *cells = (const uint32_t *)((const char *)p + h->cell_off), *list = (const uint32_t *)((const char *)p + h->list_off);
  const uint64_t room = (size - h->list_off) / 4;
  uint64_t end = 0;
  for (uint64_t i = 0; i < n_cell; ++i) {
    const uint64_t e = (uint64_t)cells[2 * i] + cells[2 * i + 1];
    if (e > room) return 0;
    if (cells[2 * i + 1] && e > end) end = e;
  }
  for (uint64_t i = 0; i < end; ++i)
    if (list[i] >= h->n_tri) return 0;
  const col_tri *t = (const col_tri *)((const char *)p + h->tri_off);
  for (uint32_t i = 0; i < h->n_tri; ++i)
    for (int k = 0; k < 9; ++k)
      if (!(fabsf(t[i].v[k]) < 1e8f)) return 0; /* (NaN too) */
  return 1;
}

int col_load(col_world *w, const char *path) {
  memset(w, 0, sizeof *w);
  size_t size;
  void *p = map_file(path, &size);
  if (!p) return -1;
  const wcl_header *h = (const wcl_header *)p;
  int ver = 0;
  if (size >= sizeof *h) {
    if (memcmp(h->magic, "WCL1", 4) == 0) ver = 1;
    else if (memcmp(h->magic, "WCL2", 4) == 0) ver = 2;
  }
  if (!ver || !wcl_ok(p, size)) {
    fprintf(stderr, "%s: not a collision file, or damaged\n", path);
    unmap_file(p, size);
    return -1;
  }
  w->map = p;
  w->map_size = size;
  w->cell = h->cell;
  w->x0 = h->x0;
  w->z0 = h->z0;
  w->gw = (int)h->gw;
  w->gh = (int)h->gh;
  w->n_tri = h->n_tri;
  w->version = ver;
  w->cells = (const uint32_t *)((const char *)p + h->cell_off);
  w->tris = (const col_tri *)((const char *)p + h->tri_off);
  w->list = (const uint32_t *)((const char *)p + h->list_off);
  return 0;
}

void col_free(col_world *w) {
  if (w->map) unmap_file(w->map, w->map_size);
  memset(w, 0, sizeof *w);
}

static int cell_of(const col_world *w, float x, float z, const uint32_t **ids, uint32_t *n) {
  if (!w || !w->map) return 0;
  int cx = (int)floorf((x - w->x0) / w->cell);
  int cz = (int)floorf((z - w->z0) / w->cell);
  if (cx < 0 || cz < 0 || cx >= w->gw || cz >= w->gh) return 0;
  const uint32_t *c = w->cells + 2u * ((size_t)cz * (size_t)w->gw + (size_t)cx);
  *ids = w->list + c[0];
  *n = c[1];
  return 1;
}

int col_ground_ex(const col_world *w, float x, float z, float y_top, float y_bot,
                  float *y, float *n, int *surf) {
  const uint32_t *ids;
  uint32_t cnt;
  if (!cell_of(w, x, z, &ids, &cnt)) return 0;
  int found = 0;
  int best_surf = COL_SURF_ASPHALT;
  float best = -1e30f;
  float best_n[3] = { 0.0f, 1.0f, 0.0f };
  for (uint32_t i = 0; i < cnt; ++i) {
    const col_tri *t = &w->tris[ids[i]];
    if ((t->kind & 0xFFu) != COL_KIND_GROUND) continue;
    const float *a = t->v, *b = t->v + 3, *c = t->v + 6;
    /* barycentric test in XZ */
    float d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
    if (fabsf(d) < 1e-6f) continue;
    float l1 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d;
    float l2 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d;
    float l3 = 1.0f - l1 - l2;
    if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f) continue;
    float h = l1 * a[1] + l2 * b[1] + l3 * c[1];
    if (h > y_top || h < y_bot || h < best) continue;
    best = h;
    found = 1;
    best_surf = (int)((t->kind >> 8) & 0xFFu);
    if (n) {
      float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
      float e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
      float nx = e1[1] * e2[2] - e1[2] * e2[1];
      float ny = e1[2] * e2[0] - e1[0] * e2[2];
      float nz = e1[0] * e2[1] - e1[1] * e2[0];
      float l = sqrtf(nx * nx + ny * ny + nz * nz);
      if (l > 1e-6f) {
        if (ny < 0.0f) l = -l;
        best_n[0] = nx / l; best_n[1] = ny / l; best_n[2] = nz / l;
      }
    }
  }
  if (found) {
    if (y) *y = best;
    if (n) { n[0] = best_n[0]; n[1] = best_n[1]; n[2] = best_n[2]; }
    if (surf) *surf = best_surf;
  }
  return found;
}

int col_ground(const col_world *w, float x, float z, float y_top, float *y, float *n) {
  return col_ground_ex(w, x, z, y_top, -1e30f, y, n, NULL);
}

/* Closest point on segment p-q (XZ) to point x/z. */
static void closest_on_seg(float px, float pz, float qx, float qz, float x, float z,
                           float *ox, float *oz) {
  float dx = qx - px, dz = qz - pz;
  float l2 = dx * dx + dz * dz;
  float t = l2 > 0 ? ((x - px) * dx + (z - pz) * dz) / l2 : 0;
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  *ox = px + t * dx;
  *oz = pz + t * dz;
}

int col_walls(const col_world *w, float *x, float *z, float y0, float y1, float r,
              float *nx, float *nz) {
  *nx = *nz = 0;
  if (!w || !w->map) return 0;
  /* Check the 3x3 cells covering [x-r, x+r] x [z-r, z+r] so walls near cell borders never pop */
  int cx0 = (int)floorf((*x - r - w->x0) / w->cell);
  int cx1 = (int)floorf((*x + r - w->x0) / w->cell);
  int cz0 = (int)floorf((*z - r - w->z0) / w->cell);
  int cz1 = (int)floorf((*z + r - w->z0) / w->cell);
  if (cx0 < 0) cx0 = 0;
  if (cz0 < 0) cz0 = 0;
  if (cx1 >= w->gw) cx1 = w->gw - 1;
  if (cz1 >= w->gh) cz1 = w->gh - 1;
  int hit = 0;
  for (int cz = cz0; cz <= cz1; ++cz) {
    for (int cx = cx0; cx <= cx1; ++cx) {
      const uint32_t *c = w->cells + 2u * ((size_t)cz * (size_t)w->gw + (size_t)cx);
      const uint32_t *ids = w->list + c[0];
      uint32_t cnt = c[1];
      for (uint32_t i = 0; i < cnt; ++i) {
        const col_tri *t = &w->tris[ids[i]];
        if ((t->kind & 0xFFu) != COL_KIND_WALL) continue;
        const float *v = t->v;
        float ymin = fminf(v[1], fminf(v[4], v[7])), ymax = fmaxf(v[1], fmaxf(v[4], v[7]));
        if (ymax < y0 || ymin > y1) continue;
        float best = r, bx = 0, bz = 0;
        for (int e = 0; e < 3; ++e) {
          const float *p = v + 3 * e, *q = v + 3 * ((e + 1) % 3);
          float cxp, czp;
          closest_on_seg(p[0], p[2], q[0], q[2], *x, *z, &cxp, &czp);
          float dx = *x - cxp, dz = *z - czp;
          float d = sqrtf(dx * dx + dz * dz);
          if (d < best && d > 1e-4f) {
            best = d;
            bx = dx / d;
            bz = dz / d;
          }
        }
        if (best < r) {
          *x += bx * (r - best);
          *z += bz * (r - best);
          *nx += bx;
          *nz += bz;
          hit = 1;
        }
      }
    }
  }
  return hit;
}
