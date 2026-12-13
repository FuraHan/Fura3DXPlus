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

enum {
  DLC_TYPE_CARS   = 0,
  DLC_TYPE_STORY  = 1,
  DLC_TYPE_ROUTES = 2,
  DLC_TYPE_MODE   = 3,
  DLC_TYPE_BGM    = 4,
  DLC_TYPE_OTHER  = 5
};

typedef struct {
  char id[64];
  char name[64];
  char author[48];
  char version[24];
  char desc[160];
  char dir[512];
  char bgm_race[128]; /* optional relative path for type="bgm" race BGM override */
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

/* Phase 1 BGM DLC hook: writes absolute path of first enabled BGM pack's race track into out (returns 1 if active). */
int dlc_race_bgm_path(char *out, size_t out_sz);

#endif
