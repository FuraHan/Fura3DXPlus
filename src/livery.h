/* livery.c: the player's own liveries. A livery is a picture of a car's whole paint page (the arcade's body01, LIV_PAGE pixels a side, see-through where
 * the paint shows), made in the game from up to LIV_LAYERS pictures: each lies flat over the car seen from one side, or is a whole page (LIV_FLAT),
 * painted in another program over the template. LIV_SLOTS a car, mods/liveries/<car pack>/<slot>/: manifest.json with the layers, their pictures, and page.png, all of them made into one.
 * One that was exported has only the page, scrambled, and a seal over it and its maker's name (docs/features/MODS.md): it can be worn, not changed. */
#ifndef LIVERY_H
#define LIVERY_H

#include <stdint.h>

#include "s3mod.h"

#define LIV_SLOTS 64
#define LIV_LAYERS 300
#define LIV_PAGE 2048 /* four times the arcade's: about a pixel a pixel for a car as wide as a 1080p screen */
#define LIV_EDIT 99   /* (for a slot: the one in the editor, as it is now) */
enum { LIV_LEFT, LIV_RIGHT, LIV_TOP, LIV_FRONT, LIV_REAR, LIV_FLAT, LIV_SIDES };
extern const char *const LIV_SIDE[LIV_SIDES];

/* a picture on the car: its middle and width as that side sees it (right and up, the model's units, 0.1 m); FLAT: always the whole page */
typedef struct {
  int side, flip;
  float x, y, w, turn, alpha; /* (turn: degrees, anticlockwise) */
  char pic[24];
} liv_layer;
typedef struct {
  s3_info info;
  int locked;
  int fill; /* the whole car in one colour under the layers: 0 none, else 0x1RRGGBB */
  int n;
  liv_layer layer[LIV_LAYERS]; /* the first at the bottom */
} livery;

#ifdef FURA_LITE /* (Lite has no mods) */
static inline uint32_t liv_make(const char *car, int slot, uint32_t base, int what, int small) { (void)car, (void)slot, (void)base, (void)what, (void)small; return 0; }
static inline uint32_t liv_find(const char *car, int slot, uint32_t base, int what, int small) { (void)car, (void)slot, (void)base, (void)what, (void)small; return 0; }
static inline void liv_frame(void) {}
#else
const char *liv_dir(const char *car, int slot); /* slot 1..LIV_SLOTS; 0 the car's own folder */
int liv_read(const char *car, int slot, livery *l); /* 1 there is one */
int liv_write(const char *car, int slot, const livery *l);
int liv_free_slot(const char *car); /* the first empty one, 0 none */
void liv_changed(void);  /* a slot's files changed: what is drawn from them is made again */
/* a picture's file copied into the slot: its name there in out */
int liv_add_picture(const char *car, int slot, const char *path, char out[24]);
int liv_export(const char *car, int slot, const char *to, char *why, size_t n);
/* a sealed one's folder, unpacked: 0 when the seal fits what is in it */
int liv_check(const char *dir, const livery *l);

/* on a car. liv_make (before the frame is drawn): the car's paint page `base` (a GL texture: the paint, and the sticker on it) with the livery over it;
 * liv_find: the one made, 0 none. what: the paint, body and sticker as one number (base alone is a name GL gives again); small: for a car in a tile */
uint32_t liv_make(const char *car, int slot, uint32_t base, int what, int small);
uint32_t liv_find(const char *car, int slot, uint32_t base, int what, int small);
void liv_frame(void); /* a new frame: another livery may be read */

/* ---- the editor's: one at a time ---- */
int liv_edit_open(const char *car_file, const char *car, int slot, const livery *l); /* car_file: the car's .wpk, for its shape; as liv_edit_bake */
void liv_edit_close(void);
int liv_edit_bake(const livery *l); /* the page made again as l has it: 0; 1 when not all its pictures are read yet, to be called again next frame; -1 it cannot be */
int liv_edit_save(const livery *l); /* and written, page.png */
uint32_t liv_pic(const char *pic, float *aspect); /* one of its pictures (its top row last), and its height for a width of 1 */
/* the sheet on the screen (hud_ui_begin's): mid, a place of it, at x, y; k: how much of it a point is; clip: hud_ui_tris' */
void liv_edit_draw(const float mid[2], float k, float x, float y, const float clip[4]);
/* the box round the car, lo and hi; and what of a side that is, right and up (LIV_FLAT: the sheet, 0 to 1) */
const float *liv_box(void);
void liv_side_box(int side, float lo[2], float hi[2]);
/* The sheet is the page itself, v up: all the arcade stores is upside down, so letters read right there. A place of a side on it, and how the side's right (m[0],
 * m[2]) and up (m[1], m[3]) run there; and back: `at` is moved onto the car, out is its place on the side returned */
void liv_to_sheet(int side, float x, float y, float out[2], float m[4]);
int liv_from_sheet(float at[2], float out[2], float m[4]);
void liv_sheet_body(float lo[2], float hi[2]); /* the part of it with the body's large panels */
/* a side's axes: right, up and out to who looks */
void liv_axes(int side, float r[3], float u[3], float e[3]);

/* the page as two pictures to paint over: to, its lines and the sides' names on nothing; to_paint, the car's page (a GL texture), its paint white */
int liv_template(const char *car_file, uint32_t page, const char *to, const char *to_paint);
#endif

#endif
