/* cardlc.c: the car packs' page of the car table (cardlc.h). Full only. */
#include <stddef.h>
#include "cardb.h"
static const cardb_car *stock_page(int maker) { return CARDB_CARS[maker]; }
static int stock_cars(int maker) { return CARDB_NCARS[maker]; }
#include "cardlc.h"
#include "anm.h"
#include "dlc.h"
#include "render.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <zlib.h>

const cardb_car *cardlc_cars[CARDB_ALL];
int cardlc_n[CARDB_ALL];

/* The ids of a car's name pictures: PIC0 + PIC_STEP * its place + one of these. The pack's file has them by these numbers, in the format of
 * menu.bin: "WMN3", u32 how many, then for each {i32 id, u16 w, u16 h, u32 size, that much zlib RGBA}. */
enum { PIC_LOGO = 0, PIC_BGLOGO = 1, PIC_PLATE = 2, PIC_BADGE = 3 /* the manufacturer's */, PIC_CARD = 4 /* two lines */, PIC_SWATCH = 8, PIC_COLOR = 20, PIC_CARD_COLOR = 32, PIC_DIAL = 44 /* CARDLC_DIALS of them: for the race */, PIC_STEP = 64 };
#define PIC0 ANM_ADDED_ID
#define CARD_CAR 105100              /* (menu.c's: a card's car name is CARD_CAR + 2 * card, */
#define CARD_COLOR (118000 - 100002) /* its colour's CARD_COLOR + the colour's name) */

/* (the card's colours of one car must not be another car's pictures) */
typedef char card_colors_apart[(CARD_COLOR + PIC_COLOR) % PIC_STEP >= PIC_CARD_COLOR && (CARD_COLOR + PIC_COLOR) % PIC_STEP + PIC_DIAL - PIC_CARD_COLOR <= PIC_STEP ? 1 : -1];

static cardb_car CARS[CARDLC_MAX];
static struct { int pose; char label[80], name[64], model[700], sound[700], maker[32], livery[32]; unsigned id; unsigned long long source; char file[700]; uint8_t *pictures; dlc_gauge gauge; struct { int w, h; uint32_t at, size; } dial[CARDLC_DIALS]; } PACK[CARDLC_MAX];
static unsigned MADE_FROM; /* (signature: the packs the page was made from) */
static int MAKER[CARDLC_MAX + 1], NMAKERS; /* (each one's first car, and the page's end) */

const char *cardlc_model(int i) { return PACK[i].model; }
unsigned cardlc_id(int i) { return PACK[i].id; }
void cardlc_row_name(int i, char *s, size_t n) {
  snprintf(s, n, "%s", PACK[i].name[0] ? PACK[i].name : "?");
  size_t len = strlen(s);
  if (len == n - 1 && ((unsigned char)PACK[i].name[len] & 0xc0) == 0x80) { /* (cut inside a letter: without it) */
    while (len && ((unsigned char)s[len - 1] & 0xc0) == 0x80) --len;
    s[len ? len - 1 : 0] = 0;
  }
  for (char *c = s; *c; ++c)
    if ((unsigned char)*c < 32) *c = '_';
  if (*s == ' ') *s = '_'; /* (the line's reader skips spaces) */
}
int cardlc_plate(const char *row_name) {
  for (int i = 0; i < CARDLC_COUNT; ++i) {
    char s[33];
    cardlc_row_name(i, s, sizeof s);
    if (!strcmp(s, row_name)) return anm_sprite(CARS[i].plate);
  }
  return -1;
}
int cardlc_key(int i) { return (int)((PACK[i].source ? (unsigned)(PACK[i].source >> 32) : PACK[i].id) & 0x7fffffffu); }
unsigned long long cardlc_source(int i) { return PACK[i].source; }
int cardlc_find(unsigned id, unsigned long long source) {
  int mod = -1, pack = -1;
  for (int i = CARDLC_COUNT - 1; i >= 0; --i) {
    const int same_mod = source && PACK[i].source == source, same_pack = PACK[i].id == id;
    if (same_mod && same_pack) return i;
    if (same_mod) mod = i;
    if (same_pack && (!source || !PACK[i].source)) pack = i;
  }
  return mod >= 0 ? mod : pack;
}

int cardlc_pose(int i) { return PACK[i].pose; }
const char *cardlc_livery(int i) { return PACK[i].livery[0] ? PACK[i].livery : NULL; }
const char *cardlc_sound(int pack) {
  for (int i = 0; i < CARDLC_COUNT; ++i)
    if (CARS[i].colors[0].pack == pack) return PACK[i].sound[0] ? PACK[i].sound : NULL;
  return NULL;
}
const dlc_gauge *cardlc_gauge(int pack, unsigned *id) {
  for (int i = 0; i < CARDLC_COUNT; ++i)
    if (CARS[i].colors[0].pack == pack) {
      if (id) *id = PACK[i].id ^ MADE_FROM;
      return PACK[i].gauge.limiter > 0 || PACK[i].gauge.hidden ? &PACK[i].gauge : NULL;
    }
  return NULL;
}
int cardlc_gears(int pack) {
  for (int i = 0; i < CARDLC_COUNT; ++i)
    if (CARS[i].colors[0].pack == pack) {
      const int n = PACK[i].gauge.hidden ? 0 : PACK[i].gauge.gears;
      return n < 1 || n > 10 || n == CARS[i].colors[0].gears ? 0 : n;
    }
  return 0;
}
unsigned char *cardlc_dial(int pack, int which, int *w, int *h) {
  for (int i = 0; i < CARDLC_COUNT; ++i)
    if (CARS[i].colors[0].pack == pack && which >= 0 && which < CARDLC_DIALS && PACK[i].dial[which].w) {
      uLongf got = *w = PACK[i].dial[which].w;
      got *= 4 * (uLongf)(*h = PACK[i].dial[which].h);
      const uLongf want = got;
      const size_t size = PACK[i].dial[which].size;
      unsigned char *px = malloc(got), *z = malloc(size);
      FILE *f = fopen(PACK[i].file, "rb");
      const int ok = f && px && z && !fseek(f, (long)PACK[i].dial[which].at, SEEK_SET) && fread(z, 1, size, f) == size && uncompress(px, &got, z, size) == Z_OK && got == want;
      if (f) fclose(f);
      free(z);
      if (ok) return px;
      free(px);
      return NULL;
    }
  return NULL;
}

int cardlc_makers(void) { return NMAKERS; }
const char *cardlc_maker(int g) { return PACK[MAKER[g]].maker; }
int cardlc_maker_first(int g) { return MAKER[g]; }
int cardlc_maker_of(int car) {
  int g = 0;
  while (g + 1 < NMAKERS && car >= MAKER[g + 1]) ++g;
  return g;
}
int cardlc_maker_logo(int g) {
  for (int i = MAKER[g]; i < MAKER[g + 1]; ++i)
    if (anm_sprite(PIC0 + PIC_STEP * i + PIC_BADGE) >= 0) return anm_sprite(PIC0 + PIC_STEP * i + PIC_BADGE);
  return -1;
}

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* the pack's name pictures: 0, or -1 for a file that is not one (the car is shown without its names) */
static int pictures(const char *path, int first) {
  enum { MOST = 4 << 20 };
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  uint8_t *d = malloc(MOST);
  const size_t len = d ? fread(d, 1, MOST, f) : 0;
  fclose(f);
  if (len < 8 || len == MOST || memcmp(d, "WMN3", 4) || rd32(d + 4) > PIC_STEP) return free(d), -1;
  size_t at = 8, kept = 0; /* (the names move to its front and stay in memory, anm.c reads them from there; the dials, most of it, stay in the file) */
  struct { int id, w, h; size_t at; uint32_t size; } name[PIC_STEP];
  int names = 0, added = 0;
  static uint8_t px[512 * 128 * 4]; /* (the biggest picture there is) */
  for (uint32_t n = rd32(d + 4); n > 0; --n) {
    if (len - at < 12) break;
    const uint32_t rel = rd32(d + at), size = rd32(d + at + 8);
    const int w = d[at + 4] | d[at + 5] << 8, h = d[at + 6] | d[at + 7] << 8;
    at += 12;
    if (rel >= PIC_STEP || !w || !h || (size_t)w * h * 4 > (rel >= PIC_DIAL ? 512u * 512 * 4 : sizeof px) || !size || size > len - at) break;
    if (rel >= PIC_DIAL) { /* (the HUD takes them from the file: cardlc_dial) */
      if (rel < PIC_DIAL + CARDLC_DIALS) PACK[CARDLC_COUNT].dial[rel - PIC_DIAL].w = w, PACK[CARDLC_COUNT].dial[rel - PIC_DIAL].h = h, PACK[CARDLC_COUNT].dial[rel - PIC_DIAL].at = (uint32_t)at, PACK[CARDLC_COUNT].dial[rel - PIC_DIAL].size = size;
      at += size;
      continue;
    }
    uLongf got = sizeof px;
    if (uncompress(px, &got, d + at, size) == Z_OK && got == (uLongf)w * h * 4) {
      memmove(d + kept, d + at, size);
      name[names].id = rel >= PIC_CARD_COLOR ? CARD_COLOR + first + PIC_COLOR + (int)rel - PIC_CARD_COLOR : first + (int)rel;
      name[names].w = w, name[names].h = h, name[names].at = kept, name[names++].size = size;
      kept += size;
    }
    at += size;
  }
  uint8_t *fit = kept ? realloc(d, kept) : NULL;
  if (fit) d = fit;
  for (int k = 0; k < names; ++k) added += anm_add(name[k].id, name[k].w, name[k].h, d + name[k].at, name[k].size);
  if (!added) return memset(PACK[CARDLC_COUNT].dial, 0, sizeof PACK[0].dial), free(d), -1;
  PACK[CARDLC_COUNT].pictures = d;
  snprintf(PACK[CARDLC_COUNT].file, sizeof PACK[0].file, "%s", path);
  return 0;
}

static int model_ok(const char *path, int *livery) {
  wpk_scene s;
  if (wpk_open(&s, path) != 0) return 0; /* (its tables only: a moment) */
  *livery = wpk_body_page(&s) >= 0;
  wpk_free(&s);
  return 1;
}

static int base_car(const char *model, int *maker, int *car) {
  for (*maker = 0; *maker < CARDB_MAKERS; ++*maker)
    for (*car = 0; *car < CARDB_NCARS[*maker]; ++*car)
      if (!strcmp(CARDB_PACKS[CARDB_CARS[*maker][*car].colors[0].pack], model)) return 1;
  return 0;
}

static const char *maker_of(const dlc_pack *p) { return p->car_maker[0] ? p->car_maker : "CUSTOM"; }
static int before(const void *a, const void *b) { /* by manufacturer, then by name */
  const dlc_pack *p = dlc_get(*(const int *)a), *q = dlc_get(*(const int *)b);
  int d = strcasecmp(maker_of(p), maker_of(q));
  if (!d) d = strcasecmp(p->name, q->name);
  return d ? d : strcmp(p->id, q->id);
}

/* what the page is made from, as one number: the packs in use, and which model file each has */
static unsigned signature(void) {
  unsigned h = 2166136261u;
  for (int k = 0; k < dlc_count(); ++k) {
    const dlc_pack *p = dlc_get(k);
    char path[700] = "", s[1200];
    struct stat st = { 0 };
    if (p->type != DLC_TYPE_CARS || !p->enabled) continue;
    if (dlc_resolve_path(p->id, p->car_model, path, sizeof path)) stat(path, &st);
    snprintf(s, sizeof s, "%s|%llx|%d|%s|%s|%s|%s|%d|%s|%s|%lld|%lld\n", p->id, p->car_source, p->car_pose, p->name, p->version, p->car_base, p->car_maker, p->car_colors, p->car_pictures, p->car_sound, (long long)st.st_size, (long long)st.st_mtime);
    for (const char *c = s; *c; ++c) h = (h ^ (unsigned char)*c) * 16777619u;
    for (size_t q = 0; q < sizeof p->car_gauge; ++q) h = (h ^ ((const unsigned char *)&p->car_gauge)[q]) * 16777619u;
  }
  return h;
}
int cardlc_changed(void) { return signature() != MADE_FROM; }

void cardlc_load(int pack0, const char *owned) {
  anm_drop_added();
  for (int i = 0; i < CARDLC_MAX; ++i) free(PACK[i].pictures), PACK[i].pictures = NULL;
  MADE_FROM = signature();
  for (int mk = 0; mk < CARDB_CUSTOM; ++mk) cardlc_cars[mk] = stock_page(mk), cardlc_n[mk] = stock_cars(mk);
  cardlc_cars[CARDB_CUSTOM] = CARS;
  CARDLC_COUNT = NMAKERS = 0;
  int *order = malloc((size_t)(dlc_count() + 1) * sizeof *order), n = 0;
  for (int k = 0; order && k < dlc_count(); ++k)
    if (dlc_get(k)->type == DLC_TYPE_CARS && dlc_get(k)->enabled) order[n++] = k;
  if (n > 1) qsort(order, (size_t)n, sizeof order[0], before);
  for (int k = n - 1; k >= 0 && n > CARDLC_MAX; --k) { /* more than fit: the last ones nobody owns go */
    char id[200];
    snprintf(id, sizeof id, "\n%s\n", dlc_get(order[k])->id);
    if (owned && strstr(owned, id)) continue;
    fprintf(stderr, "car pack %s left out: too many car packs\n", dlc_get(order[k])->id);
    memmove(order + k, order + k + 1, (size_t)(--n - k) * sizeof *order);
  }
  for (int k = 0; k < n; ++k) {
    const dlc_pack *p = dlc_get(order[k]);
    const int i = CARDLC_COUNT, first = PIC0 + PIC_STEP * i;
    int mk, c, livery = 0;
    char path[700];
    const char *bad = i >= CARDLC_MAX ? "too many car packs" : !dlc_resolve_path(p->id, p->car_model, path, sizeof path) ? "its model is missing"
                      : !model_ok(path, &livery) ? "its model is damaged"
                      : !base_car(p->car_base, &mk, &c) ? "this game does not have the car it drives as" : NULL;
    if (bad) {
      fprintf(stderr, "car pack %s left out: %s\n", p->id, bad);
      continue;
    }
    unsigned id = 2166136261u; /* (FNV-1a) */
    for (const char *s = p->id; *s; ++s) id = (id ^ (unsigned char)*s) * 16777619u;
    PACK[i].id = id, PACK[i].source = p->car_source, PACK[i].pose = p->car_pose > 0 ? p->car_pose - 1 : 0;
    snprintf(PACK[i].model, sizeof PACK[i].model, "%s", path);
    if (!p->car_sound[0] || !dlc_resolve_path(p->id, p->car_sound, PACK[i].sound, sizeof PACK[i].sound)) PACK[i].sound[0] = 0;
    snprintf(PACK[i].label, sizeof PACK[i].label, "CUSTOM %s", p->id); /* (the garage's name for it: by the id, so that a new name keeps the cards) */
    snprintf(PACK[i].name, sizeof PACK[i].name, "%s", p->name);
    snprintf(PACK[i].maker, sizeof PACK[i].maker, "%s", maker_of(p));
    snprintf(PACK[i].livery, sizeof PACK[i].livery, livery ? "dlc_%.27s" : "", p->id); /* (livery.c's names are this long) */
    if (!i || strcasecmp(PACK[i].maker, PACK[MAKER[NMAKERS - 1]].maker)) MAKER[NMAKERS++] = i;
    const cardb_car *base = &CARDB_CARS[mk][c];
    CARS[i] = *base;
    CARS[i].label = PACK[i].label;
    CARS[i].logo = first + PIC_LOGO, CARS[i].bglogo = first + PIC_BGLOGO, CARS[i].plate = first + PIC_PLATE;
    CARS[i].card = (first + PIC_CARD - CARD_CAR) / 2;
    CARS[i].ncustom = 0, CARS[i].rival = 1, CARS[i].base_maker = mk, CARS[i].base_car = c;
    CARS[i].ncolors = p->car_colors;
    for (int j = 0; j < p->car_colors; ++j)
      CARS[i].colors[j] = (cardb_color){ first + PIC_SWATCH + j, first + PIC_COLOR + j, pack0 + i, j, base->colors[0].type, base->colors[0].gears, 0, 0, 0, PACK[i].name };
    memset(PACK[i].dial, 0, sizeof PACK[i].dial);
    PACK[i].gauge = p->car_gauge;
    if (!dlc_resolve_path(p->id, p->car_pictures, path, sizeof path) || pictures(path, first) != 0) fprintf(stderr, "car pack %s: no name pictures\n", p->id);
    for (int q = 0; q < PACK[i].gauge.nparts; ++q)
      if (PACK[i].gauge.part[q].pic < 1 || PACK[i].gauge.part[q].pic >= CARDLC_DIALS || !PACK[i].dial[PACK[i].gauge.part[q].pic].w) PACK[i].gauge.nparts = 0;
    if (!PACK[i].gauge.nparts) PACK[i].gauge.limiter = 0;
    fprintf(stderr, "car pack %s: %s, drives as %s\n", p->id, p->name, base->label);
    MAKER[NMAKERS] = ++CARDLC_COUNT;
  }
  free(order);
}
