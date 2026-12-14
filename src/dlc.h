/* dlc.h: Cross-platform DLC / Content Pack loader for Fura3DXPlus (PC / Switch / Android).
 *
 * Scans <dlc_root>/ for:
 *   1. Unpacked folders containing manifest.json (<dlc_root>/<pack_id>/manifest.json)
 *   2. Drop-in .fura-dlc (standard ZIP) archives, auto-extracted via zlib into <dlc_root>/<id>/
 *
 * Enable/disable state persists in <save_dir>/dlc_state.cfg. */
#ifndef WMMT_DLC_H
#define WMMT_DLC_H

#include <stddef.h>

#define DLC_MAX_PACKS 64
#define DLC_MAX_TRACKS 64

enum {
  DLC_TYPE_CARS   = 0,
  DLC_TYPE_STORY  = 1,
  DLC_TYPE_ROUTES = 2,
  DLC_TYPE_MODE   = 3,
  DLC_TYPE_BGM    = 4,
  DLC_TYPE_OTHER  = 5
};

typedef struct {
  char name[96];
  char file[160];
} dlc_track_entry;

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
  int type;
  int enabled;
} dlc_pack;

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

/* Legacy helper kept for compatibility */
int dlc_race_bgm_path(char *out, size_t out_sz);

#endif
