/* cardlc.h: cardb.h with the car packs (DLC, "type": "car") as one more page behind the makers and the hidden cars. Include this in place of
 * cardb.h. A pack's car is like a story rival's (cardb_is_rival): it drives as a standard car, its base, and wears no parts. */
#ifndef CARDLC_H
#define CARDLC_H

#include <stddef.h>
#include "cardb.h"

#ifdef FURA_LITE
#define CARDLC_MAX 0
#define CARDLC_COUNT 0
#define cardb_is_custom(maker) ((void)(maker), 0)
#define cardlc_told(maker, car) ((void)(maker), (void)(car))
#define cardlc_id(i) 0u
#define cardlc_source(i) 0ull
#define cardlc_makers() 0
#define cardlc_maker(g) ((void)(g), "")
#define cardlc_maker_logo(g) ((void)(g), -1)
#define cardlc_maker_first(g) ((void)(g), 0)
#define cardlc_maker_of(car) ((void)(car), 0)
#define cardlc_livery(i) ((void)(i), (const char *)0)
#define cardlc_sound(pack) ((void)(pack), (const char *)0)
#define cardlc_gears(pack) ((void)(pack), 0)
#define cardlc_row_name(i, s, n) ((void)(i), (void)(n), (void)((s)[0] = 0))
#define cardlc_plate(s) ((void)(s), -1)
#define cardlc_key(i) ((void)(i), 0)
enum { CARDB_CUSTOM = -1 };
#else
enum { CARDB_CUSTOM = CARDB_ALL }; /* the packs' page */
#define CARDLC_MAX 1000 /* switched on at once. shortcut: some 3 MB of tables are this long, make them grow if anyone has more */
extern const cardb_car *cardlc_cars[CARDB_CUSTOM + 1];
extern int cardlc_n[CARDB_CUSTOM + 1];
#define CARDLC_COUNT cardlc_n[CARDB_CUSTOM]

/* the page filled from the packs that are switched on, their models from number pack0 on: as the game starts, and again after a change of the packs
 * (cardlc_changed), with none of its models in GL and the garage read again after it, as that goes by the page's places */
void cardlc_load(int pack0, const char *owned); /* (owned: the packs' ids that stay when not all fit, a "\n<id>\n" each; NULL none) */
int cardlc_changed(void);
const char *cardlc_model(int i);  /* car i's model file */
unsigned long long cardlc_source(int i); /* the mod's own number (dlc_pack.car_source), 0 none */
unsigned cardlc_id(int i);        /* and the number the versus knows it by: from its pack's id */
void cardlc_row_name(int i, char *s, size_t n); /* the car's name for a line of a records file: one line, cut between letters */
int cardlc_plate(const char *row_name); /* the name plate's picture of the car with that name, -1: it is not installed */
int cardlc_key(int i);            /* the number its records are kept under: from the mod's own ID, or its pack's id where the pack has none */
int cardlc_find(unsigned id, unsigned long long source); /* another player's car here, -1 none: the same mod and pack, else the same mod, else the same pack where one of the two has no mod's number */
const char *cardlc_livery(int i); /* the name its liveries are kept under; NULL when it takes none: its paint is not one page (wpk_body_page) */
const char *cardlc_sound(int pack); /* a car model's own engine sound (snd_set_own), NULL none; any model: only the packs' have one */
/* a car model's own dials: its numbers (dlc_gauge), NULL none, and their pictures (RGBA, to be freed; NULL none) */
enum { CARDLC_DIALS = 20 /* (dlc_dial_part counts them from 1) */ };
struct dlc_gauge;
const struct dlc_gauge *cardlc_gauge(int pack, unsigned *id); /* (id: another number after each change of the packs) */
unsigned char *cardlc_dial(int pack, int which, int *w, int *h);
int cardlc_gears(int pack); /* a car model's own number of gears, 1..10 (car_spec.own_gears); 0: it has none, or as many as its base car */
int cardlc_pose(int i); /* how car i stands on the maker select, 0..999: drawn when its pack was added */
/* the page's manufacturers, by name: each has the cars from its first to the next one's first */
int cardlc_makers(void);
const char *cardlc_maker(int g);
int cardlc_maker_logo(int g);     /* its picture's sprite, -1 none */
int cardlc_maker_first(int g);
int cardlc_maker_of(int car);

static inline int cardb_is_custom(int maker) { return maker == CARDB_CUSTOM; }
/* a car as the online services, the rankings and the ghosts are told it: a pack's as its base */
static inline void cardlc_told(int *maker, int *car) {
  if (!cardb_is_custom(*maker)) return;
  const cardb_car *c = &cardlc_cars[CARDB_CUSTOM][*car];
  *maker = c->base_maker, *car = c->base_car;
}
static inline int cardlc_is_rival(int maker, int car) { return cardb_is_custom(maker) || cardb_is_rival(maker, car); }
static inline void cardlc_base(int *maker, int *car) {
  if (cardb_is_custom(*maker)) cardlc_told(maker, car);
  else cardb_base(maker, car);
}
static inline int cardlc_base_pack(int pack) {
  for (int i = 0; i < CARDLC_COUNT; ++i) {
    const cardb_car *c = &cardlc_cars[CARDB_CUSTOM][i];
    if (c->colors[0].pack == pack) return cardlc_cars[c->base_maker][c->base_car].colors[0].pack;
  }
  return cardb_base_pack(pack);
}

#undef CARDB_ALL
#define CARDB_ALL (CARDB_CUSTOM + 1)
#define CARDB_CARS cardlc_cars
#define CARDB_NCARS cardlc_n
#define cardb_is_rival cardlc_is_rival
#define cardb_base cardlc_base
#define cardb_base_pack cardlc_base_pack
#endif
#endif
