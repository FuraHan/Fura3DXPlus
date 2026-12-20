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

#define DLC_MAX_PACKS 64
#define DLC_MAX_TRACKS 64
#define DLC_MAX_SPAWNS 16
#define DLC_MAX_GATES 32

enum {
  DLC_TYPE_CARS   = 0,
  DLC_TYPE_STORY  = 1,
  DLC_TYPE_ROUTES = 2,
  DLC_TYPE_MODE   = 3,
  DLC_TYPE_BGM    = 4,
  DLC_TYPE_OTHER  = 5,
  DLC_TYPE_MAP    = 6
};

typedef struct {
  char name[96];
  char file[160];
} dlc_track_entry;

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

typedef struct {
  char id[64];
  char name[64];
  char author[48];
  char version[24];
  char desc[160];
  char dir[512];
  char bgm_race[128]; /* optional single-track relative path for type="bgm" */
  char logo[128];     /* optional custom pack logo relative path (e.g. "logo.png") */
  dlc_track_entry tracks[DLC_MAX_TRACKS];
  int n_tracks;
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
  int type;
  int enabled;
} dlc_pack;

#ifdef FURA_LITE
static inline void dlc_init(const char *r, const char *s) { (void)r; (void)s; }
static inline int dlc_scan(void) { return 0; }
static inline const char *dlc_root_dir(void) { return ""; }
static inline int dlc_count(void) { return 0; }
static inline const dlc_pack *dlc_get(int idx) { (void)idx; return NULL; }
static inline const char *dlc_type_name(int type) { (void)type; return ""; }
static inline int dlc_is_enabled(const char *id) { (void)id; return 0; }
static inline int dlc_set_enabled(int idx, int on) { (void)idx; (void)on; return 0; }
static inline int dlc_uninstall(int idx) { (void)idx; return 0; }
static inline int dlc_import_file(const char *path) { (void)path; return 0; }
static inline int dlc_resolve_path(const char *id, const char *rel, char *out, size_t n) {
  (void)id; (void)rel; (void)out; (void)n; return 0;
}
static inline void dlc_bgm_init(const char *r) { (void)r; }
static inline int dlc_bgm_scan(void) { return 0; }
static inline const char *dlc_bgm_root_dir(void) { return ""; }
static inline int dlc_bgm_source_count(void) { return 0; }
static inline const char *dlc_bgm_source_name(int i) { (void)i; return ""; }
static inline const char *dlc_bgm_source_key(int i) { (void)i; return ""; }
static inline int dlc_bgm_find_source(const char *k) { (void)k; return -1; }
static inline const char *dlc_bgm_source_logo(int i) { (void)i; return ""; }
static inline int dlc_bgm_track_count(int i) { (void)i; return 0; }
static inline const char *dlc_bgm_track_name(int i, int t) { (void)i; (void)t; return ""; }
static inline const char *dlc_bgm_track_path(int i, int t) { (void)i; (void)t; return ""; }
static inline int dlc_freeroam_map_count(void) { return 0; }
static inline const dlc_pack *dlc_freeroam_map_get(int idx) { (void)idx; return NULL; }
static inline int dlc_course_count(void) { return 0; }
static inline const dlc_pack *dlc_course_get(int idx) { (void)idx; return NULL; }
static inline int dlc_race_bgm_path(char *out, size_t n) { (void)out; (void)n; return 0; }
#else
void dlc_init(const char *dlc_root, const char *save_dir);
int dlc_scan(void);
const char *dlc_root_dir(void);
int dlc_count(void);
const dlc_pack *dlc_get(int idx);
const char *dlc_type_name(int type);
int dlc_is_enabled(const char *id);
int dlc_set_enabled(int idx, int on);
int dlc_uninstall(int idx);
int dlc_import_file(const char *path);
int dlc_resolve_path(const char *pack_id, const char *rel, char *out, size_t out_sz);

/* Custom BGM folder (<bgm_root>, .ogg files) + Enabled DLC BGM Music Packs.
 * Source index:
 *   0     = CUSTOM MUSIC (<bgm_root> .ogg files)
 *   1..N  = Enabled DLC BGM packs (single-track or multi-track packs, with optional logo)
 */
void dlc_bgm_init(const char *bgm_root);
int dlc_bgm_scan(void);
const char *dlc_bgm_root_dir(void);
int dlc_bgm_source_count(void);
const char *dlc_bgm_source_name(int src_idx);
const char *dlc_bgm_source_key(int src_idx);
int dlc_bgm_find_source(const char *key);
const char *dlc_bgm_source_logo(int src_idx);
int dlc_bgm_track_count(int src_idx);
const char *dlc_bgm_track_name(int src_idx, int track_idx);
const char *dlc_bgm_track_path(int src_idx, int track_idx);

/* Enabled Open-World Free Roam maps (cap_freeroam && wcl[0]) and DLC Courses (cap_course) */
int dlc_freeroam_map_count(void);
const dlc_pack *dlc_freeroam_map_get(int idx);
int dlc_course_count(void);
const dlc_pack *dlc_course_get(int idx);

/* Legacy helper kept for compatibility */
int dlc_race_bgm_path(char *out, size_t out_sz);
#endif

#endif
