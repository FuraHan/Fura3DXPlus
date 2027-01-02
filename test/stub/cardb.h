/* a made-up car table of two cars, for the tests that need no game data: the generated src/cardb.h is found before it */
#ifndef CARDB_H
#define CARDB_H
typedef struct { int swatch, name, pack, paint, type, gears, logo, bglogo, plate; const char *trim; } cardb_color;
typedef struct { int swatch, name, paint; } cardb_custom;
typedef struct {
  const char *label;
  int logo, drive, speed, bglogo, plate, hp, ncolors;
  cardb_color colors[12];
  int ncustom;
  cardb_custom custom[10];
  int card, rival, base_maker, base_car;
} cardb_car;
#define CARDB_MAKERS 1
#define CARDB_HIDDEN 1
#define CARDB_ALL 2
static const char *const CARDB_PACKS[2] = { "stub_A", "stub_B" };
static const int CARDB_NCARS[CARDB_ALL] = { 1, 1 };
static const cardb_car CARDB_CARS[CARDB_ALL][1] = {
  { { .label = "STUB A", .hp = 280, .ncolors = 1, .colors = { { .pack = 0, .gears = 6 } } } },
  { { .label = "STUB B", .hp = 120, .ncolors = 1, .colors = { { .pack = 1, .gears = 4 } } } },
};
static inline int cardb_is_rival(int maker, int car) { (void)maker, (void)car; return 0; }
static inline void cardb_base(int *maker, int *car) { (void)maker, (void)car; }
static inline int cardb_base_pack(int pack) { return pack; }
#endif
