/* Track collision: ground height queries and wall push-out against a .wcl file (WCL1 / WCL2). */
#ifndef COLLIDE_H
#define COLLIDE_H

#include <stdint.h>
#include <stddef.h>

enum {
  COL_KIND_GROUND = 0,
  COL_KIND_WALL   = 1
};

enum {
  COL_SURF_ASPHALT = 0,
  COL_SURF_DIRT    = 1,
  COL_SURF_GRASS   = 2,
  COL_SURF_CURB    = 3,
  COL_SURF_WATER   = 4
};

typedef struct {
  float v[9];
  uint32_t kind; /* low byte: COL_KIND_* (0 ground, 1 wall); bits 8..15: COL_SURF_* */
} col_tri;

typedef struct {
  void *map;
  size_t map_size;
  float cell, x0, z0;
  int gw, gh;
  const uint32_t *cells; /* first, count pairs */
  const col_tri *tris;
  const uint32_t *list;
  uint32_t n_tri;
  int version; /* 1 or 2 */
} col_world;

#ifdef FURA_LITE
static inline int col_load(col_world *w, const char *path) { (void)w; (void)path; return 0; }
static inline void col_free(col_world *w) { (void)w; }
static inline int col_ground(const col_world *w, float x, float z, float yt, float *y, float *n) {
  (void)w; (void)x; (void)z; (void)yt; (void)y; (void)n; return 0;
}
static inline int col_ground_ex(const col_world *w, float x, float z, float yt, float yb, float *y, float *n, int *s) {
  (void)w; (void)x; (void)z; (void)yt; (void)yb; (void)y; (void)n; (void)s; return 0;
}
static inline int col_walls(const col_world *w, float *x, float *z, float y0, float y1, float r, float *nx, float *nz) {
  (void)w; (void)x; (void)z; (void)y0; (void)y1; (void)r; (void)nx; (void)nz; return 0;
}
#else
int col_load(col_world *w, const char *path);
void col_free(col_world *w);

/* Highest ground surface at (x, z) not above y_top. Returns 1 and fills *y
 * (and the surface normal if n != NULL) when found. */
int col_ground(const col_world *w, float x, float z, float y_top, float *y, float *n);

/* Extended ground query with lower bound y_bot and optional surface material output (*surf). */
int col_ground_ex(const col_world *w, float x, float z, float y_top, float y_bot,
                  float *y, float *n, int *surf);

/* Push a vertical cylinder (centre x/z, radius r, spanning y0..y1) out of walls.
 * Returns 1 if it touched a wall; nx/nz get the summed push direction. */
int col_walls(const col_world *w, float *x, float *z, float y0, float y1, float r,
              float *nx, float *nz);
#endif

#endif
