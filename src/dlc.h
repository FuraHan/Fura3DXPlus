/* dlc.h: Cross-platform DLC / Content Pack loader for Fura3DXPlus (PC / Switch / Android).
 *
 * Scans <dlc_root>/ for:
 *   1. Unpacked folders containing manifest.json (<dlc_root>/<pack_id>/manifest.json)
 *   2. Drop-in .F3DLC (standard ZIP) archives, auto-extracted via zlib into <dlc_root>/<id>/
 *
 * Enable/disable state persists in <save_dir>/dlc_state.cfg. */
#ifndef WMMT_DLC_H
#define WMMT_DLC_H

#include <stddef.h>
#include <stdint.h>

#define DLC_MAX_PACKS 64
#define DLC_MAX_SPAWNS 16
#define DLC_MAX_GATES 32

enum {
  DLC_TYPE_CARS   = 0,
  DLC_TYPE_STORY  = 1,
  DLC_TYPE_ROUTES = 2,
  DLC_TYPE_MODE   = 3,
  DLC_TYPE_BGM    = 4, /* before v1.6.0: listed so that it can be uninstalled, never played (music is a mod now: music.h) */
  DLC_TYPE_OTHER  = 5,
  DLC_TYPE_MAP    = 6
};

typedef struct {
  char name[48];
  float pos[3]; /* meters (x, y, z) */
  float yaw;    /* degrees */
} dlc_spawn;

/* Tier B track gate: a line across the road, crossed in order (gate 0 = start / finish) */
typedef struct {
  float pos[3]; /* meters */
  float yaw;    /* degrees: the direction of travel through the gate */
  float width;  /* meters */
} dlc_gate;

/* a car pack's own dials: the revs of its idle and of its limiter (0: the base car's dials), what it is made of, and how many gears the real car has.
 * More than its base car's: the gears are the base's and only their numbers change, so that the last one has the real car's (of 7 gears, 2 to 7) */
#define DLC_DIAL_PARTS 8
/* one thing of a dial, drawn in this order. kind: p a picture; i, o a lamp lit and unlit (the shift light); s, r, b a needle by the speed, by the revs and by
 * the turbo's boost, a + b * t degrees, t from 0 at `lo` to 1 at `hi` (km/h, revs or bar); l, h a bar by the revs and by the boost, shown up to t in n steps (0:
 * smooth) from the left (a -1: from the right);
 * c the same as a bow from a on, b degrees on, about the point `lo2` below the picture's middle; k, v, g the speed, the revs and the gear in digits: the picture is
 * a row of 0 to 9 and N (v: twice, the second for revs above `lo2`), at most n of them, b apart, x the middle (a 1: the right edge); u the speed's unit: a row of km/h and mph.
 * x, y: its middle on the arcade's 640 x 480 screen behind the car, xi, yi in the first person view */
typedef struct {
  int kind, pic, n;
  float x, y, xi, yi, a, b, lo, hi, lo2;
} dlc_dial_part;
typedef struct dlc_gauge {
  float idle, limiter;
  int gears, nparts;
  int hidden; /* "car_dial": "none": no dials at all, not the base car's either */
  dlc_dial_part part[DLC_DIAL_PARTS];
} dlc_gauge;

typedef struct {
  char id[64];
  char name[64];
  char author[48];
  char version[24];
  char desc[160];
  char dir[512];
  /* Capabilities & Custom Map / Course fields (v1.3.0) */
  int cap_freeroam;
  int cap_course;
  char wpk_day[128];
  char wpk_night[128];
  char sky_day[128];
  char sky_night[128];
  char wcl[128];
  char minimap[128];
  float minimap_bounds[4]; /* min_x, min_z, max_x, max_z (meters) */
  float kill_y;            /* meters */
  int has_fog;             /* "fog": { "near", "far" (meters), "color": [r, g, b] 0..1 } */
  float fog_near, fog_far, fog_color[3];
  dlc_spawn spawns[DLC_MAX_SPAWNS];
  int n_spawns;
  /* Tier A custom route on stock city (cap_course && !wcl[0]) */
  int route_city;          /* 0 Tokyo, 1 Osaka, 2 Hakone, 3 Nagoya, 4 Fukuoka */
  int route_area;          /* EAreaId (1..73) */
  float route_start_m;
  float route_len_m;
  int route_tod;           /* 0 day, 1 night */
  int route_traffic;       /* 0 off, 1 on */
  /* Tier B scratch-built track (cap_course && wcl[0]): gates + laps (0 laps = point to point) */
  int track_laps;
  int n_gates;
  dlc_gate gates[DLC_MAX_GATES];
  /* A car (cardlc.h): its model, its name pictures, the standard car it drives as (by its model's name, cars/<this>.wpk) and its colours, 1 to 12 */
  char car_model[128];
  char car_pictures[128];
  char car_sound[128]; /* ("": the base car's engine) */
  char car_base[48];
  char car_maker[32]; /* the manufacturer's name: the button it is under */
  int car_colors;
  unsigned long long car_source; /* the mod's own number, from its model's file (the converter's car_source, 16 hex digits); 0: a pack from before it */
  dlc_gauge car_gauge;
  int type;
  int car_pose; /* 1..1000, 0 none yet: how it stands on the maker select; drawn when the pack is added */
  int enabled;
} dlc_pack;

/* The packs being installed, for the page that shows it (menu_dlc_page_draw) */
enum { DLC_JOB_WAIT, DLC_JOB_NOW, DLC_JOB_OK, DLC_JOB_BAD };
typedef struct {
  char file[256], name[64]; /* the archive's file name; the pack's own name out of its manifest, else the file's */
  const char *type, *why;   /* dlc_type_name ("" not known); why it failed */
  uint32_t size;
  int state;
} dlc_job;
typedef struct {
  dlc_job job[DLC_MAX_PACKS * 2];
  int n, known;  /* all of them, and those whose file is here (a phone copies them one by one) */
  int at, bad;   /* the one at work, and how many failed */
  uint64_t got;  /* its bytes read so far */
  int ticks, shown; /* how often the work was told of, and whether a picture of it was drawn */
} dlc_jobs;

#ifdef FURA_LITE
static inline void dlc_work_begin(void) {}
static inline void dlc_init(const char *r, const char *s) { (void)r; (void)s; }
static inline int dlc_scan(void) { return 0; }
static inline unsigned dlc_changes(void) { return 0; }
static inline const char *dlc_root_dir(void) { return ""; }
static inline int dlc_count(void) { return 0; }
static inline const dlc_pack *dlc_get(int idx) { (void)idx; return NULL; }
static inline const char *dlc_type_name(int type) { (void)type; return ""; }
static inline int dlc_is_enabled(const char *id) { (void)id; return 0; }
static inline int dlc_set_enabled(int idx, int on) { (void)idx; (void)on; return 0; }
static inline int dlc_uninstall(int idx) { (void)idx; return 0; }
static inline const char *dlc_import_file(const char *path) { (void)path; return NULL; }
static inline int dlc_left_out(void) { return 0; }
static inline int dlc_resolve_path(const char *id, const char *rel, char *out, size_t n) {
  (void)id; (void)rel; (void)out; (void)n; return 0;
}
static inline int dlc_freeroam_map_count(void) { return 0; }
static inline const dlc_pack *dlc_freeroam_map_get(int idx) { (void)idx; return NULL; }
static inline int dlc_course_count(void) { return 0; }
static inline const dlc_pack *dlc_course_get(int idx) { (void)idx; return NULL; }
#else
void dlc_init(const char *dlc_root, const char *save_dir);
int dlc_scan(void);
unsigned dlc_changes(void); /* goes up whenever the packs were read again, or one was switched or uninstalled */
const char *dlc_root_dir(void);
int dlc_count(void);
const dlc_pack *dlc_get(int idx);
const char *dlc_type_name(int type);
int dlc_is_enabled(const char *id);
int dlc_set_enabled(int idx, int on);
int dlc_uninstall(int idx);
const char *dlc_import_file(const char *path); /* installed (NULL), or why not; dlc_scan() after the last one */
void dlc_work_begin(void);                     /* a new list of packs to install: the scans and imports after it add to it */
void dlc_work_add(const char *path, int more); /* an archive that dlc_import_file gets next, and how many come after it */
const dlc_jobs *dlc_work(void);
float dlc_work_done(int all);                  /* 0..1: of the pack at work, or of all */
void dlc_on_work(int (*tick)(void));           /* called again and again while an archive is unpacked; 1 if it drew */
int dlc_left_out(void);                       /* the packs the last scan had no place for (DLC_MAX_PACKS) */
int dlc_resolve_path(const char *pack_id, const char *rel, char *out, size_t out_sz);

/* Enabled Open-World Free Roam maps (cap_freeroam && wcl[0]) and DLC Courses (cap_course) */
int dlc_freeroam_map_count(void);
const dlc_pack *dlc_freeroam_map_get(int idx);
int dlc_course_count(void);
const dlc_pack *dlc_course_get(int idx);
#endif

#endif
