/* dlc.c: Cross-platform DLC / Content Pack loader, .F3DLC ZIP extractor, and state persistence. */
#include "dlc.h"

int car_area_city(int area);

#include <ctype.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir((p), 0755)
#endif

static char DLC_ROOT[1024];
static char DLC_STATE_PATH[1100];
static dlc_pack PACKS[DLC_MAX_PACKS];
static int N_PACKS = 0;

/* Custom BGM folder (<bgm_root> .ogg files) */
static char BGM_ROOT[1024];
static dlc_track_entry CUSTOM_TRACKS[DLC_MAX_TRACKS];
static int N_CUSTOM_TRACKS = 0;

/* Active BGM sources: [0] = CUSTOM MUSIC, [1..] = indices into PACKS[] of enabled DLC_TYPE_BGM packs */
static int BGM_DLC_IDX[DLC_MAX_PACKS];
static int N_BGM_DLC = 0;
static char BGM_PATH_BUF[1024];
static char BGM_LOGO_BUF[1024];

static int path_exists(const char *p);
static int is_dir(const char *p);
static int safe_rel_path(const char *s);
static int json_get_str(const char *json, const char *key, char *out, size_t out_sz);

static void bgm_rebuild_sources(void) {
  N_BGM_DLC = 0;
  for (int i = 0; i < N_PACKS && N_BGM_DLC < DLC_MAX_PACKS; ++i) {
    if (PACKS[i].enabled && PACKS[i].type == DLC_TYPE_BGM)
      BGM_DLC_IDX[N_BGM_DLC++] = i;
  }
}

static int is_supported_audio(const char *name) {
  if (!name) return 0;
  const char *dot = strrchr(name, '.');
  if (!dot || dot == name) return 0;
  static const char *const EXTS[] = {
    ".ogg", ".wav", ".flac", ".mp3",
#if !defined(__SWITCH__) && !defined(__ANDROID__)
    ".m4a", ".aac", ".opus", ".wma",
#endif
    NULL
  };
  for (int i = 0; EXTS[i]; ++i) {
    const char *a = dot, *b = EXTS[i];
    int eq = 1;
    while (*a || *b) {
      if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) { eq = 0; break; }
      a++; b++;
    }
    if (eq) return 1;
  }
  return 0;
}

static void pretty_track_name(const char *filename, char *out, size_t out_sz) {
  if (!filename || !out || out_sz == 0) return;
  const char *base = strrchr(filename, '/');
  base = base ? base + 1 : filename;
  const char *bs = strrchr(base, '\\');
  if (bs) base = bs + 1;
  size_t len = strlen(base);
  if (is_supported_audio(base)) {
    const char *dot = strrchr(base, '.');
    if (dot && dot > base) len = (size_t)(dot - base);
  }
  if (len >= out_sz) len = out_sz - 1;
  for (size_t i = 0; i < len; ++i) {
    char c = base[i];
    out[i] = (c == '_' || c == '-') ? ' ' : c;
  }
  out[len] = 0;
}

static int cmp_track(const void *a, const void *b) {
  const dlc_track_entry *x = (const dlc_track_entry *)a, *y = (const dlc_track_entry *)b;
  return strcmp(x->name, y->name);
}

static void scan_ogg_dir(const char *dir_path, dlc_track_entry *out, int *out_n, int max_n) {
  *out_n = 0;
  if (!dir_path || !*dir_path || !is_dir(dir_path)) return;
  DIR *d = opendir(dir_path);
  if (!d) return;
  struct dirent *de;
  while ((de = readdir(d)) != NULL && *out_n < max_n) {
    if (de->d_name[0] == '.') continue;
    if (!is_supported_audio(de->d_name)) continue;
    char full[1200];
    snprintf(full, sizeof full, "%s/%s", dir_path, de->d_name);
    if (is_dir(full)) continue;
    dlc_track_entry *tr = &out[*out_n];
    pretty_track_name(de->d_name, tr->name, sizeof tr->name);
    snprintf(tr->file, sizeof tr->file, "%s", de->d_name);
    (*out_n)++;
  }
  closedir(d);
  if (*out_n > 1) qsort(out, (size_t)*out_n, sizeof(dlc_track_entry), cmp_track);
}

/* Parse optional "tracks": [ { "name": "...", "file": "..." }, ... ] array from manifest.json */
static void parse_manifest_tracks(const char *json, const char *dir_path, dlc_pack *pk) {
  pk->n_tracks = 0;
  const char *p = strstr(json, "\"tracks\"");
  if (p) {
    p = strchr(p, '[');
    if (p) {
      p++;
      while (*p && *p != ']' && pk->n_tracks < DLC_MAX_TRACKS) {
        const char *obj = strchr(p, '{');
        const char *end_arr = strchr(p, ']');
        if (!obj || (end_arr && obj > end_arr)) break;
        const char *obj_end = strchr(obj, '}');
        if (!obj_end) break;
        char chunk[512];
        size_t clen = (size_t)(obj_end - obj + 1);
        if (clen >= sizeof chunk) clen = sizeof(chunk) - 1;
        memcpy(chunk, obj, clen);
        chunk[clen] = 0;
        char frel[160] = { 0 }, tname[96] = { 0 };
        if (json_get_str(chunk, "file", frel, sizeof frel) && safe_rel_path(frel)) {
          char full[1200];
          snprintf(full, sizeof full, "%s/%s", dir_path, frel);
          if (path_exists(full) && !is_dir(full)) {
            if (!json_get_str(chunk, "name", tname, sizeof tname) || !tname[0])
              pretty_track_name(frel, tname, sizeof tname);
            snprintf(pk->tracks[pk->n_tracks].name, sizeof pk->tracks[0].name, "%s", tname);
            snprintf(pk->tracks[pk->n_tracks].file, sizeof pk->tracks[0].file, "%s", frel);
            pk->n_tracks++;
          }
        }
        p = obj_end + 1;
      }
    }
  }
  /* Fallback 1: single-track "bgm_race": "race.ogg" */
  if (pk->n_tracks == 0 && pk->bgm_race[0] && safe_rel_path(pk->bgm_race)) {
    char full[1200];
    snprintf(full, sizeof full, "%s/%s", dir_path, pk->bgm_race);
    if (path_exists(full) && !is_dir(full)) {
      char tname[96] = { 0 };
      if (!json_get_str(json, "bgm_name", tname, sizeof tname) || !tname[0])
        snprintf(tname, sizeof tname, "%s", pk->name);
      snprintf(pk->tracks[0].name, sizeof pk->tracks[0].name, "%s", tname);
      snprintf(pk->tracks[0].file, sizeof pk->tracks[0].file, "%s", pk->bgm_race);
      pk->n_tracks = 1;
    }
  }
  /* Fallback 2: auto-scan all .ogg files in the DLC pack directory */
  if (pk->n_tracks == 0 && pk->type == DLC_TYPE_BGM) {
    scan_ogg_dir(dir_path, pk->tracks, &pk->n_tracks, DLC_MAX_TRACKS);
  }
}

typedef struct {
  char id[64];
  int enabled;
} dlc_state_kv;

static dlc_state_kv STATE_KV[DLC_MAX_PACKS * 2];
static int N_STATE_KV = 0;

static int path_exists(const char *p) {
  struct stat st;
  return p && *p && stat(p, &st) == 0;
}

static int is_dir(const char *p) {
  struct stat st;
  return p && *p && stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static void mkdir_p(const char *dir) {
  char tmp[1024];
  snprintf(tmp, sizeof tmp, "%s", dir);
  size_t len = strlen(tmp);
  while (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\')) tmp[--len] = 0;
  for (char *p = tmp + 1; *p; ++p) {
    if (*p == '/' || *p == '\\') {
      char c = *p;
      *p = 0;
      if (!is_dir(tmp)) MKDIR(tmp);
      *p = c;
    }
  }
  if (len > 0 && !is_dir(tmp)) MKDIR(tmp);
}

static int valid_id(const char *s) {
  if (!s || !*s) return 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
    if (!(isalnum(*p) || *p == '_' || *p == '-' || *p == '.')) return 0;
  }
  if (strstr(s, "..")) return 0;
  return 1;
}

static int safe_rel_path(const char *s) {
  if (!s || !*s) return 0;
  if (s[0] == '/' || s[0] == '\\' || (isalpha((unsigned char)s[0]) && s[1] == ':')) return 0;
  if (strstr(s, "..")) return 0;
  return 1;
}

static void rm_rf(const char *path) {
#ifndef _WIN32
  struct stat st;
  if (lstat(path, &st) == 0 && S_ISLNK(st.st_mode)) { /* a link to a folder elsewhere: the link goes, the folder stays */
    unlink(path);
    return;
  }
#endif
  DIR *d = opendir(path);
  if (!d) {
    unlink(path);
    return;
  }
  struct dirent *de;
  char child[1200];
  while ((de = readdir(d)) != NULL) {
    if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
    snprintf(child, sizeof child, "%s/%s", path, de->d_name);
    if (is_dir(child)) rm_rf(child);
    else unlink(child);
  }
  closedir(d);
  rmdir(path);
}

/* ---------- State persistence (save/dlc_state.cfg) ---------- */
static void state_load(void) {
  N_STATE_KV = 0;
  if (!DLC_STATE_PATH[0] || !path_exists(DLC_STATE_PATH)) return;
  FILE *f = fopen(DLC_STATE_PATH, "r");
  if (!f) return;
  char line[160];
  while (fgets(line, sizeof line, f) && N_STATE_KV < (int)(sizeof STATE_KV / sizeof STATE_KV[0])) {
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    char *k = line;
    while (*k && isspace((unsigned char)*k)) k++;
    char *ke = eq - 1;
    while (ke >= k && isspace((unsigned char)*ke)) *ke-- = 0;
    if (!valid_id(k)) continue;
    int val = atoi(eq + 1) != 0;
    snprintf(STATE_KV[N_STATE_KV].id, sizeof STATE_KV[N_STATE_KV].id, "%s", k);
    STATE_KV[N_STATE_KV].enabled = val;
    N_STATE_KV++;
  }
  fclose(f);
}

static int state_lookup(const char *id, int def) {
  for (int i = 0; i < N_STATE_KV; ++i)
    if (!strcmp(STATE_KV[i].id, id)) return STATE_KV[i].enabled;
  return def;
}

static void state_save(void) {
  if (!DLC_STATE_PATH[0]) return;
  char tmp[1120];
  snprintf(tmp, sizeof tmp, "%s.tmp", DLC_STATE_PATH);
  FILE *f = fopen(tmp, "w");
  if (!f) return;
  for (int i = 0; i < N_PACKS; ++i) {
    fprintf(f, "%s=%d\n", PACKS[i].id, PACKS[i].enabled ? 1 : 0);
  }
  fclose(f);
  rename(tmp, DLC_STATE_PATH);
}

/* ---------- Minimal flat JSON string extractor for manifest.json ---------- */
static int json_get_str(const char *json, const char *key, char *out, size_t out_sz) {
  if (!json || !key || !out || out_sz == 0) return 0;
  char pat[80];
  snprintf(pat, sizeof pat, "\"%s\"", key);
  const char *p = json;
  while ((p = strstr(p, pat)) != NULL) {
    p += strlen(pat);
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != ':') continue;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '"') return 0;
    p++;
    size_t i = 0;
    while (*p && *p != '"') {
      if (*p == '\\' && p[1]) {
        p++;
        char c = (*p == 'n') ? ' ' : (*p == 't') ? ' ' : *p;
        if (i + 1 < out_sz) out[i++] = c;
        p++;
      } else {
        if (i + 1 < out_sz) out[i++] = *p;
        p++;
      }
    }
    out[i] = 0;
    return 1;
  }
  return 0;
}

static int json_get_num(const char *json, const char *key, float *out) {
  if (!json || !key || !out) return 0;
  char pat[80];
  snprintf(pat, sizeof pat, "\"%s\"", key);
  const char *p = json;
  while ((p = strstr(p, pat)) != NULL) {
    p += strlen(pat);
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != ':') continue;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    char *end = NULL;
    float v = strtof(p, &end);
    if (end && end != p) {
      *out = v;
      return 1;
    }
  }
  return 0;
}

static int parse_city_name(const char *s) {
  if (!s || !*s) return 0;
  if (!strcmp(s, "osaka") || !strcmp(s, "oosaka")) return 1;
  if (!strcmp(s, "hakone")) return 2;
  if (!strcmp(s, "nagoya")) return 3;
  if (!strcmp(s, "fukuoka")) return 4;
  return 0;
}

static void parse_manifest_map_course(const char *json, const char *dir_path, dlc_pack *pk) {
  pk->kill_y = -20.0f;
  pk->minimap_bounds[0] = -500.0f; pk->minimap_bounds[1] = -500.0f;
  pk->minimap_bounds[2] =  500.0f; pk->minimap_bounds[3] =  500.0f;

  /* Capabilities array: ["freeroam"], ["course"], or ["freeroam", "course"] */
  const char *cap = strstr(json, "\"capabilities\"");
  if (cap) {
    const char *lb = strchr(cap, '[');
    const char *rb = lb ? strchr(lb, ']') : NULL;
    if (lb && rb) {
      size_t len = (size_t)(rb - lb);
      char cbuf[256];
      if (len >= sizeof cbuf) len = sizeof(cbuf) - 1;
      memcpy(cbuf, lb, len);
      cbuf[len] = 0;
      if (strstr(cbuf, "freeroam")) pk->cap_freeroam = 1;
      if (strstr(cbuf, "course") || strstr(cbuf, "route")) pk->cap_course = 1;
    }
  }

  /* Open-world map files */
  json_get_str(json, "wpk_day", pk->wpk_day, sizeof pk->wpk_day);
  if (!pk->wpk_day[0]) json_get_str(json, "wpk", pk->wpk_day, sizeof pk->wpk_day);
  json_get_str(json, "wpk_night", pk->wpk_night, sizeof pk->wpk_night);
  json_get_str(json, "sky_day", pk->sky_day, sizeof pk->sky_day);
  if (!pk->sky_day[0]) json_get_str(json, "sky", pk->sky_day, sizeof pk->sky_day);
  json_get_str(json, "sky_night", pk->sky_night, sizeof pk->sky_night);
  json_get_str(json, "wcl", pk->wcl, sizeof pk->wcl);
  const char *fg = strstr(json, "\"fog\"");
  const char *fo = fg ? strchr(fg, '{') : NULL, *fe = fo ? strchr(fo, '}') : NULL;
  if (fe && fe - fo < 256) {
    char obj[256];
    memcpy(obj, fo, (size_t)(fe - fo));
    obj[fe - fo] = 0;
    const char *cp = strstr(obj, "\"color\""), *lb = cp ? strchr(cp, '[') : NULL;
    pk->has_fog = json_get_num(obj, "near", &pk->fog_near) && json_get_num(obj, "far", &pk->fog_far) && pk->fog_far > pk->fog_near &&
                  lb && sscanf(lb + 1, " %f , %f , %f", &pk->fog_color[0], &pk->fog_color[1], &pk->fog_color[2]) == 3;
  }
  json_get_str(json, "minimap", pk->minimap, sizeof pk->minimap);
  if (!pk->minimap[0]) {
    char mp[1100];
    snprintf(mp, sizeof mp, "%s/minimap.png", dir_path);
    if (path_exists(mp) && !is_dir(mp)) snprintf(pk->minimap, sizeof pk->minimap, "minimap.png");
  }
  float ky = -20.0f;
  if (json_get_num(json, "kill_y", &ky)) pk->kill_y = ky;

  /* minimap_bounds: [min_x, min_z, max_x, max_z] */
  const char *mb = strstr(json, "\"minimap_bounds\"");
  if (mb) {
    const char *lb = strchr(mb, '[');
    if (lb) {
      float b0, b1, b2, b3;
      if (sscanf(lb + 1, " %f , %f , %f , %f", &b0, &b1, &b2, &b3) == 4) {
        pk->minimap_bounds[0] = b0; pk->minimap_bounds[1] = b1;
        pk->minimap_bounds[2] = b2; pk->minimap_bounds[3] = b3;
      }
    }
  }

  /* spawns: [ { "name": "...", "pos": [x, y, z], "yaw": deg }, ... ] */
  const char *sp = strstr(json, "\"spawns\"");
  if (sp) {
    const char *lb = strchr(sp, '[');
    const char *rb = lb ? strchr(lb, ']') : NULL;
    /* Note: pos has nested [...], so scan objects until closing ] at depth 0 */
    if (lb) {
      int depth = 0;
      const char *p = lb;
      while (*p) {
        if (*p == '[') depth++;
        else if (*p == ']') { depth--; if (depth == 0) { rb = p; break; } }
        p++;
      }
    }
    if (lb && rb) {
      const char *p = lb;
      while (p < rb && pk->n_spawns < DLC_MAX_SPAWNS) {
        const char *ob = strchr(p, '{');
        if (!ob || ob >= rb) break;
        const char *oe = strchr(ob, '}');
        if (!oe || oe >= rb) break;
        size_t olen = (size_t)(oe - ob + 1);
        char obj[512];
        if (olen >= sizeof obj) olen = sizeof(obj) - 1;
        memcpy(obj, ob, olen);
        obj[olen] = 0;
        dlc_spawn *s = &pk->spawns[pk->n_spawns];
        memset(s, 0, sizeof *s);
        if (!json_get_str(obj, "name", s->name, sizeof s->name) || !s->name[0])
          snprintf(s->name, sizeof s->name, "Spawn %d", pk->n_spawns + 1);
        const char *pp = strstr(obj, "\"pos\"");
        if (pp) {
          const char *plb = strchr(pp, '[');
          if (plb) sscanf(plb + 1, " %f , %f , %f", &s->pos[0], &s->pos[1], &s->pos[2]);
        }
        float yw = 0.0f;
        if (json_get_num(obj, "yaw", &yw)) s->yaw = yw;
        pk->n_spawns++;
        p = oe + 1;
      }
    }
  }
  if (pk->n_spawns == 0 && pk->wcl[0]) {
    snprintf(pk->spawns[0].name, sizeof pk->spawns[0].name, "Default Start");
    pk->spawns[0].pos[0] = 0.0f; pk->spawns[0].pos[1] = 2.0f; pk->spawns[0].pos[2] = 0.0f;
    pk->spawns[0].yaw = 0.0f;
    pk->n_spawns = 1;
  }

  /* Tier A custom route fields (for existing cities) */
  char city_s[32] = { 0 }, tod_s[16] = { 0 }, traf_s[16] = { 0 };
  if (json_get_str(json, "city", city_s, sizeof city_s)) pk->route_city = parse_city_name(city_s);
  float fval = 0.0f;
  if (json_get_num(json, "area_id", &fval)) pk->route_area = (int)fval;
  if (json_get_num(json, "start_m", &fval)) pk->route_start_m = fval;
  if (json_get_num(json, "length_m", &fval)) pk->route_len_m = fval;
  if (json_get_str(json, "time_of_day", tod_s, sizeof tod_s) && !strcmp(tod_s, "night")) pk->route_tod = 1;
  if (json_get_str(json, "traffic", traf_s, sizeof traf_s) && (!strcmp(traf_s, "on") || !strcmp(traf_s, "1") || !strcmp(traf_s, "true"))) pk->route_traffic = 1;
  if (json_get_num(json, "traffic", &fval) && fval != 0.0f) pk->route_traffic = 1;

  /* Tier B track: "track": { "laps": N, "gates": [ { "pos": [x,y,z], "yaw": deg, "width": m }, ... ] } */
  const char *tk = strstr(json, "\"track\"");
  if (tk) {
    if (json_get_num(tk, "laps", &fval)) pk->track_laps = fval < 0.0f ? 0 : fval > 20.0f ? 20 : (int)fval;
    const char *gs = strstr(tk, "\"gates\"");
    const char *lb = gs ? strchr(gs, '[') : NULL;
    const char *rb = NULL;
    int depth = 0;
    for (const char *p = lb; p && *p; ++p) {
      if (*p == '[') depth++;
      else if (*p == ']' && --depth == 0) { rb = p; break; }
    }
    for (const char *p = lb; rb && p < rb && pk->n_gates < DLC_MAX_GATES;) {
      const char *ob = strchr(p, '{'), *oe = ob ? strchr(ob, '}') : NULL;
      if (!ob || !oe || oe >= rb) break;
      char obj[256];
      size_t olen = (size_t)(oe - ob + 1);
      if (olen >= sizeof obj) olen = sizeof obj - 1;
      memcpy(obj, ob, olen);
      obj[olen] = 0;
      dlc_gate *g = &pk->gates[pk->n_gates];
      memset(g, 0, sizeof *g);
      g->width = 16.0f;
      const char *pp = strstr(obj, "\"pos\"");
      const char *plb = pp ? strchr(pp, '[') : NULL;
      if (!plb || sscanf(plb + 1, " %f , %f , %f", &g->pos[0], &g->pos[1], &g->pos[2]) != 3) { p = oe + 1; continue; }
      json_get_num(obj, "yaw", &g->yaw);
      if (json_get_num(obj, "width", &fval) && fval > 0.5f) g->width = fval;
      pk->n_gates++;
      p = oe + 1;
    }
  }

  /* Default capabilities if omitted */
  if (!pk->cap_freeroam && !pk->cap_course) {
    if (pk->type == DLC_TYPE_MAP && pk->wcl[0]) pk->cap_freeroam = 1;
    else if (pk->type == DLC_TYPE_ROUTES) pk->cap_course = 1;
  }
}

static int parse_type(const char *s) {
  if (!s || !*s) return DLC_TYPE_OTHER;
  if (!strcmp(s, "cars") || !strcmp(s, "car")) return DLC_TYPE_CARS;
  if (!strcmp(s, "story")) return DLC_TYPE_STORY;
  if (!strcmp(s, "routes") || !strcmp(s, "route") || !strcmp(s, "course") || !strcmp(s, "courses") || !strcmp(s, "track") || !strcmp(s, "tracks")) return DLC_TYPE_ROUTES;
  if (!strcmp(s, "map") || !strcmp(s, "maps") || !strcmp(s, "freeroam")) return DLC_TYPE_MAP;
  if (!strcmp(s, "mode") || !strcmp(s, "modes")) return DLC_TYPE_MODE;
  if (!strcmp(s, "bgm") || !strcmp(s, "audio") || !strcmp(s, "music")) return DLC_TYPE_BGM;
  return DLC_TYPE_OTHER;
}

/* ---------- Minimal ZIP (.F3DLC) extractor via zlib ---------- */
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* why an archive was not installed, in the log */
static int zip_fail(const char *zip_path, const char *why, const char *what) {
  fprintf(stderr, "dlc: %s was not installed: %s%s%s\n", zip_path, why, *what ? ": " : "", what);
  return -1;
}

/* one entry's packed bytes from where f stands to `full`; 1 if its size and CRC are what the archive says */
static int unpack_entry(FILE *f, const char *full, int method, uint32_t csize, uint32_t usize, uint32_t crc) {
  enum { IO_CHUNK = 65536 };
  static uint8_t in[IO_CHUNK], out[IO_CHUNK]; /* (one archive at a time) */
  FILE *of = fopen(full, "wb");
  if (!of) return 0;
  z_stream zs;
  memset(&zs, 0, sizeof zs);
  int ok = method == 0 || inflateInit2(&zs, -MAX_WBITS) == Z_OK, rc = method == 0 ? Z_STREAM_END : Z_OK;
  const int zs_open = ok && method != 0;
  uLong sum = crc32(0L, Z_NULL, 0);
  uint64_t total = 0;
  for (uint32_t rem = csize; ok && rem > 0;) {
    const size_t want = rem > IO_CHUNK ? IO_CHUNK : rem;
    if (fread(in, 1, want, f) != want) { ok = 0; break; }
    rem -= (uint32_t)want;
    if (method == 0) {
      total += want;
      sum = crc32(sum, in, (uInt)want);
      ok = total <= usize && fwrite(in, 1, want, of) == want;
      continue;
    }
    zs.next_in = in;
    zs.avail_in = (uInt)want;
    do { /* (till it has nothing more to give: the last of the output can wait after the last of the input) */
      zs.next_out = out;
      zs.avail_out = IO_CHUNK;
      rc = inflate(&zs, Z_NO_FLUSH);
      if (rc == Z_BUF_ERROR) { rc = Z_OK; break; }
      const size_t have = IO_CHUNK - zs.avail_out;
      total += have;
      sum = crc32(sum, out, (uInt)have);
      ok = (rc == Z_OK || rc == Z_STREAM_END) && total <= usize && fwrite(out, 1, have, of) == have;
    } while (ok && rc != Z_STREAM_END && (zs.avail_in > 0 || zs.avail_out == 0));
    if (rc == Z_STREAM_END) break;
  }
  if (zs_open) inflateEnd(&zs);
  if (fclose(of) != 0) ok = 0; /* (a full disk shows here) */
  return ok && rc == Z_STREAM_END && total == usize && (uint32_t)sum == crc;
}

/* every file of the archive into tmp/, a folder in it for each pack (one with the manifest at its root: `folder`). 0, or -1 */
static int unpack_zip(const char *zip_path, const char *tmp, const char *folder) {
  FILE *f = fopen(zip_path, "rb");
  uint8_t *tail = NULL, *cd = NULL;
  const char *why = "DAMAGED, OR NOT A .F3DLC FILE", *what = "";
  char name[256] = { 0 };
  int res = -1;
  if (!f) return zip_fail(zip_path, "CANNOT BE OPENED", "");
  const long flen = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
  if (flen < 22) goto out;
  const long tail_len = flen > 65557 ? 65557 : flen; /* the end of the central directory is in the last 64 KB */
  tail = malloc((size_t)tail_len);
  if (!tail || fseek(f, flen - tail_len, SEEK_SET) != 0 || fread(tail, 1, (size_t)tail_len, f) != (size_t)tail_len) goto out;
  long e = tail_len - 22;
  while (e >= 0 && rd32(tail + e) != 0x06054b50u) e--;
  if (e < 0) goto out;
  const uint32_t n_entries = rd16(tail + e + 10), cd_size = rd32(tail + e + 12), cd_off = rd32(tail + e + 16);
  why = "DAMAGED";
  if (!n_entries || !cd_size || (uint64_t)cd_off + cd_size > (uint64_t)flen) goto out;
  cd = malloc(cd_size);
  if (!cd || fseek(f, (long)cd_off, SEEK_SET) != 0 || fread(cd, 1, cd_size, f) != cd_size) goto out;

  int at_root = 0;
  for (int pass = 0; pass < 2; ++pass) { /* first: is there a manifest.json at the root? */
    uint64_t p = 0;
    for (uint32_t i = 0; i < n_entries; ++i) {
      if (p + 46 > cd_size || rd32(cd + p) != 0x02014b50u) goto out;
      const uint8_t *c = cd + p;
      const uint32_t flags = rd16(c + 8), method = rd16(c + 10), crc = rd32(c + 16), csize = rd32(c + 20), usize = rd32(c + 24), nlen = rd16(c + 28), lhoff = rd32(c + 42);
      p += 46u + nlen + rd16(c + 30) + rd16(c + 32);
      if (p > cd_size) goto out;
      if (pass == 0) {
        at_root |= nlen == 13 && !memcmp(c + 46, "manifest.json", 13);
        continue;
      }
      what = name;
      if (!nlen || nlen >= sizeof name) { why = "A FILE NAME IN IT IS TOO LONG"; goto out; }
      memcpy(name, c + 46, nlen);
      name[nlen] = 0;
      for (char *b = name; *b; ++b)
        if (*b == '\\') *b = '/'; /* (made by an old Windows tool) */
      if (strlen(name) != nlen || !safe_rel_path(name) || strchr(name, ':')) { why = "A FILE NAME IN IT IS NOT ALLOWED"; goto out; }
      char full[1400];
      snprintf(full, sizeof full, "%s/%s%s%s", tmp, at_root ? folder : "", at_root ? "/" : "", name);
      if (name[nlen - 1] == '/') {
        mkdir_p(full);
        continue;
      }
      char *sl = strrchr(full, '/');
      *sl = 0, mkdir_p(full), *sl = '/';
      uint8_t lh[30];
      if ((flags & 1) || (method != 0 && method != 8)) { why = "PACKED IN A WAY THE GAME CANNOT READ"; goto out; }
      if ((uint64_t)lhoff + 30 > (uint64_t)flen || fseek(f, (long)lhoff, SEEK_SET) != 0 || fread(lh, 1, 30, f) != 30 || rd32(lh) != 0x04034b50u) goto out;
      char twin[sizeof name]; /* (the names have no checksum, but each is there twice) */
      if (rd16(lh + 26) != nlen || fread(twin, 1, nlen, f) != nlen || memcmp(twin, c + 46, nlen) != 0) goto out;
      const uint64_t data = (uint64_t)lhoff + 30 + rd16(lh + 26) + rd16(lh + 28);
      if (data + csize > (uint64_t)flen || fseek(f, (long)data, SEEK_SET) != 0) goto out;
      if (!unpack_entry(f, full, (int)method, csize, usize, crc)) { why = "DAMAGED, OR NO SPACE LEFT"; goto out; }
    }
  }
  res = 0;
out:
  free(tail);
  free(cd);
  fclose(f);
  return res == 0 ? 0 : zip_fail(zip_path, why, what);
}

/* the id of the pack in dir, as load_manifest_dir has it (0: no manifest) */
static int pack_id_of(const char *dir, const char *folder, char *id, size_t n) {
  char buf[8192];
  snprintf(buf, sizeof buf, "%s/manifest.json", dir);
  FILE *f = fopen(buf, "rb");
  if (!f) return 0;
  buf[fread(buf, 1, sizeof buf - 1, f)] = 0;
  fclose(f);
  if (!json_get_str(buf, "id", id, n) || !valid_id(id)) snprintf(id, n, "%s", folder);
  return valid_id(id);
}

static const char *base_name(const char *path) {
  const char *a = strrchr(path, '/'), *b = strrchr(path, '\\');
  if (!a || (b && b > a)) a = b;
  return a ? a + 1 : path;
}

/* the folder in root that has the pack `id` now, else the one it gets */
static void pack_home(const char *root, const char *id, char *out, size_t n) {
  snprintf(out, n, "%s/%s", root, id);
  DIR *d = opendir(root);
  if (!d) return;
  for (struct dirent *de; (de = readdir(d)) != NULL;) {
    char dir[1200], have[64];
    if (de->d_name[0] == '.') continue;
    snprintf(dir, sizeof dir, "%s/%s", root, de->d_name);
    if (!is_dir(dir) || !pack_id_of(dir, de->d_name, have, sizeof have) || strcmp(have, id) != 0) continue;
    snprintf(out, n, "%s", dir);
    break;
  }
  closedir(d);
}

/* unpacks the archive beside the packs, then moves its packs in, each over the version there is. An archive that fails changes nothing */
static int install_zip(const char *zip_path, const char *root) {
  char tmp[1100], old[1100], folder[64];
  const char *base = base_name(zip_path);
  snprintf(tmp, sizeof tmp, "%s/.unpacking", root);
  snprintf(old, sizeof old, "%s/.replaced", root);
  snprintf(folder, sizeof folder, "%s", base);
  char *dot = strrchr(folder, '.');
  if (dot) *dot = 0;
  if (!valid_id(folder)) snprintf(folder, sizeof folder, "dlc_pack");
  rm_rf(tmp); /* (left by a start that was cut off) */
  mkdir_p(tmp);
  int n = 0, bad = unpack_zip(zip_path, tmp, folder) != 0;
  DIR *d = bad ? NULL : opendir(tmp);
  for (struct dirent *de; d && !bad && (de = readdir(d)) != NULL;) {
    char from[1200], to[1200], id[64];
    if (de->d_name[0] == '.') continue;
    snprintf(from, sizeof from, "%s/%s", tmp, de->d_name);
    if (!is_dir(from) || !pack_id_of(from, de->d_name, id, sizeof id)) continue;
    pack_home(root, id, to, sizeof to);
    rm_rf(old);
    const int had = is_dir(to);
    char have[64];
    if (had && pack_id_of(to, base_name(to), have, sizeof have) && strcmp(have, id) != 0) {
      bad = zip_fail(zip_path, "ANOTHER FOLDER HAS THIS PACK'S NAME", to) != 0;
      break;
    }
    if (had && rename(to, old) != 0) bad = 1;
    else if (rename(from, to) != 0) {
      bad = 1;
      if (had) rename(old, to);
    } else n++;
    if (bad) zip_fail(zip_path, "ITS FOLDER IS IN USE OR CANNOT BE WRITTEN", to);
    else rm_rf(old);
  }
  if (d) closedir(d);
  rm_rf(tmp);
  if (!bad && !n) bad = zip_fail(zip_path, "NO MANIFEST.JSON IN IT", "") != 0;
  return bad ? -1 : 0;
}

static int ends_with_ci(const char *s, const char *suf) {
  size_t sl = strlen(s), sufl = strlen(suf);
  if (sl < sufl) return 0;
  for (size_t i = 0; i < sufl; ++i)
    if (tolower((unsigned char)s[sl - sufl + i]) != tolower((unsigned char)suf[i])) return 0;
  return 1;
}

static int cmp_pack(const void *a, const void *b) {
  const dlc_pack *x = (const dlc_pack *)a, *y = (const dlc_pack *)b;
  if (x->type != y->type) return x->type - y->type;
  return strcmp(x->name, y->name);
}

static void load_manifest_dir(const char *folder_name, const char *dir_path) {
  if (N_PACKS >= DLC_MAX_PACKS) return;
  char mf[1100];
  snprintf(mf, sizeof mf, "%s/manifest.json", dir_path);
  if (!path_exists(mf)) return;
  FILE *f = fopen(mf, "rb");
  if (!f) return;
  char buf[8192];
  size_t n = fread(buf, 1, sizeof(buf) - 1, f);
  fclose(f);
  buf[n] = 0;

  dlc_pack *pk = &PACKS[N_PACKS];
  memset(pk, 0, sizeof *pk);
  if (!json_get_str(buf, "id", pk->id, sizeof pk->id) || !valid_id(pk->id))
    snprintf(pk->id, sizeof pk->id, "%s", folder_name);
  if (!valid_id(pk->id)) return;
  if (!json_get_str(buf, "name", pk->name, sizeof pk->name) || !pk->name[0])
    snprintf(pk->name, sizeof pk->name, "%s", pk->id);
  if (!json_get_str(buf, "author", pk->author, sizeof pk->author))
    snprintf(pk->author, sizeof pk->author, "Unknown");
  if (!json_get_str(buf, "version", pk->version, sizeof pk->version))
    snprintf(pk->version, sizeof pk->version, "1.0.0");
  json_get_str(buf, "description", pk->desc, sizeof pk->desc);
  char typ[32] = { 0 };
  json_get_str(buf, "type", typ, sizeof typ);
  pk->type = parse_type(typ);
  json_get_str(buf, "bgm_race", pk->bgm_race, sizeof pk->bgm_race);
  json_get_str(buf, "logo", pk->logo, sizeof pk->logo);
  if (!pk->logo[0]) {
    char lp[1100];
    snprintf(lp, sizeof lp, "%s/logo.png", dir_path);
    if (path_exists(lp) && !is_dir(lp)) snprintf(pk->logo, sizeof pk->logo, "logo.png");
  }
  snprintf(pk->dir, sizeof pk->dir, "%s", dir_path);
  parse_manifest_tracks(buf, dir_path, pk);
  parse_manifest_map_course(buf, dir_path, pk);
  pk->enabled = state_lookup(pk->id, 1);
  N_PACKS++;
}

void dlc_init(const char *dlc_root, const char *save_dir) {
  snprintf(DLC_ROOT, sizeof DLC_ROOT, "%s", (dlc_root && *dlc_root) ? dlc_root : "dlc");
  if (save_dir && *save_dir) snprintf(DLC_STATE_PATH, sizeof DLC_STATE_PATH, "%s/dlc_state.cfg", save_dir);
  else DLC_STATE_PATH[0] = 0;
  dlc_scan();
}

int dlc_scan(void) {
  N_PACKS = 0;
  state_load();
  if (!DLC_ROOT[0] || !is_dir(DLC_ROOT)) return 0;

  /* Pass 1: Auto-extract any dropped-in .F3DLC archives, then remove extracted archive so uninstall stays clean */
  DIR *d = opendir(DLC_ROOT);
  if (d) {
    struct dirent *de;
    char full[1200];
    while ((de = readdir(d)) != NULL) {
      if (de->d_name[0] == '.') continue;
      if (ends_with_ci(de->d_name, ".f3dlc")) {
        snprintf(full, sizeof full, "%s/%s", DLC_ROOT, de->d_name);
        if (!is_dir(full) && install_zip(full, DLC_ROOT) == 0) {
          fprintf(stderr, "dlc: auto-extracted %s\n", de->d_name);
          unlink(full);
        }
      }
    }
    closedir(d);
  }

  /* Pass 2: Auto-detect all unpacked subdirectories containing manifest.json */
  d = opendir(DLC_ROOT);
  if (!d) return 0;
  struct dirent *de;
  char full[1200];
  while ((de = readdir(d)) != NULL) {
    if (de->d_name[0] == '.') continue;
    snprintf(full, sizeof full, "%s/%s", DLC_ROOT, de->d_name);
    if (is_dir(full)) load_manifest_dir(de->d_name, full);
  }
  closedir(d);

  if (N_PACKS > 1) qsort(PACKS, (size_t)N_PACKS, sizeof(dlc_pack), cmp_pack);
  bgm_rebuild_sources();
  fprintf(stderr, "dlc: %d pack(s) found in %s (%d bgm pack(s))\n", N_PACKS, DLC_ROOT, N_BGM_DLC);
  return N_PACKS;
}

const char *dlc_root_dir(void) { return DLC_ROOT; }
int dlc_count(void) { return N_PACKS; }
const dlc_pack *dlc_get(int idx) { return (idx >= 0 && idx < N_PACKS) ? &PACKS[idx] : NULL; }

const char *dlc_type_name(int type) {
  switch (type) {
    case DLC_TYPE_CARS:   return "CARS";
    case DLC_TYPE_STORY:  return "STORY";
    case DLC_TYPE_ROUTES: return "COURSE";
    case DLC_TYPE_MAP:    return "MAP";
    case DLC_TYPE_MODE:   return "MODE";
    case DLC_TYPE_BGM:    return "BGM";
    default:              return "PACK";
  }
}

int dlc_is_enabled(const char *id) {
  if (!id || !*id) return 0;
  for (int i = 0; i < N_PACKS; ++i)
    if (!strcmp(PACKS[i].id, id)) return PACKS[i].enabled != 0;
  return 0;
}

int dlc_set_enabled(int idx, int on) {
  if (idx < 0 || idx >= N_PACKS) return -1;
  PACKS[idx].enabled = on != 0;
  bgm_rebuild_sources();
  state_save();
  return 0;
}

int dlc_uninstall(int idx) {
  if (idx < 0 || idx >= N_PACKS) return -1;
  if (!PACKS[idx].dir[0] || !strstr(PACKS[idx].dir, DLC_ROOT)) return -1;
  fprintf(stderr, "dlc: uninstalling %s (%s)\n", PACKS[idx].id, PACKS[idx].dir);
  rm_rf(PACKS[idx].dir);
  for (int i = idx; i + 1 < N_PACKS; ++i) PACKS[i] = PACKS[i + 1];
  N_PACKS--;
  bgm_rebuild_sources();
  state_save();
  return 0;
}

int dlc_import_file(const char *path) {
  if (!path || !*path || !DLC_ROOT[0]) return -1;
  if (!path_exists(path) || is_dir(path)) return -1;
  mkdir_p(DLC_ROOT);
  if (install_zip(path, DLC_ROOT) != 0) {
    fprintf(stderr, "dlc: failed to import %s\n", path);
    return -1;
  }
  fprintf(stderr, "dlc: imported %s into %s\n", path, DLC_ROOT);
  dlc_scan();
  return 0;
}

int dlc_resolve_path(const char *pack_id, const char *rel, char *out, size_t out_sz) {
  if (!pack_id || !rel || !safe_rel_path(rel) || !out || out_sz == 0) return 0;
  for (int i = 0; i < N_PACKS; ++i) {
    if (!strcmp(PACKS[i].id, pack_id) && PACKS[i].enabled) {
      snprintf(out, out_sz, "%s/%s", PACKS[i].dir, rel);
      return path_exists(out);
    }
  }
  return 0;
}

void dlc_bgm_init(const char *bgm_root) {
  snprintf(BGM_ROOT, sizeof BGM_ROOT, "%s", (bgm_root && *bgm_root) ? bgm_root : "bgm");
  dlc_bgm_scan();
}

int dlc_bgm_scan(void) {
  scan_ogg_dir(BGM_ROOT, CUSTOM_TRACKS, &N_CUSTOM_TRACKS, DLC_MAX_TRACKS);
  bgm_rebuild_sources();
  fprintf(stderr, "bgm: %d custom track(s) found in %s\n", N_CUSTOM_TRACKS, BGM_ROOT);
  return N_CUSTOM_TRACKS;
}

const char *dlc_bgm_root_dir(void) { return BGM_ROOT; }
int dlc_bgm_source_count(void) { return 1 + N_BGM_DLC; }

const char *dlc_bgm_source_name(int src_idx) {
  if (src_idx == 0) return "CUSTOM MUSIC";
  if (src_idx >= 1 && src_idx <= N_BGM_DLC) return PACKS[BGM_DLC_IDX[src_idx - 1]].name;
  return "";
}

const char *dlc_bgm_source_key(int src_idx) {
  if (src_idx == 0) return "custom";
  if (src_idx >= 1 && src_idx <= N_BGM_DLC) return PACKS[BGM_DLC_IDX[src_idx - 1]].id;
  return NULL;
}

int dlc_bgm_find_source(const char *key) {
  if (!key || !*key) return -1;
  if (!strcmp(key, "custom")) return 0;
  for (int i = 0; i < N_BGM_DLC; ++i) {
    if (!strcmp(PACKS[BGM_DLC_IDX[i]].id, key)) return 1 + i;
  }
  return -1;
}

const char *dlc_bgm_source_logo(int src_idx) {
  if (src_idx >= 1 && src_idx <= N_BGM_DLC) {
    const dlc_pack *pk = &PACKS[BGM_DLC_IDX[src_idx - 1]];
    if (pk->logo[0] && safe_rel_path(pk->logo)) {
      snprintf(BGM_LOGO_BUF, sizeof BGM_LOGO_BUF, "%s/%s", pk->dir, pk->logo);
      if (path_exists(BGM_LOGO_BUF)) return BGM_LOGO_BUF;
    }
  }
  return NULL;
}

int dlc_bgm_track_count(int src_idx) {
  if (src_idx == 0) return N_CUSTOM_TRACKS;
  if (src_idx >= 1 && src_idx <= N_BGM_DLC) return PACKS[BGM_DLC_IDX[src_idx - 1]].n_tracks;
  return 0;
}

const char *dlc_bgm_track_name(int src_idx, int track_idx) {
  if (src_idx == 0)
    return (track_idx >= 0 && track_idx < N_CUSTOM_TRACKS) ? CUSTOM_TRACKS[track_idx].name : "";
  if (src_idx >= 1 && src_idx <= N_BGM_DLC) {
    const dlc_pack *pk = &PACKS[BGM_DLC_IDX[src_idx - 1]];
    return (track_idx >= 0 && track_idx < pk->n_tracks) ? pk->tracks[track_idx].name : "";
  }
  return "";
}

const char *dlc_bgm_track_path(int src_idx, int track_idx) {
  if (src_idx == 0) {
    if (track_idx < 0 || track_idx >= N_CUSTOM_TRACKS) return NULL;
    snprintf(BGM_PATH_BUF, sizeof BGM_PATH_BUF, "%s/%s", BGM_ROOT, CUSTOM_TRACKS[track_idx].file);
    return BGM_PATH_BUF;
  }
  if (src_idx >= 1 && src_idx <= N_BGM_DLC) {
    const dlc_pack *pk = &PACKS[BGM_DLC_IDX[src_idx - 1]];
    if (track_idx < 0 || track_idx >= pk->n_tracks) return NULL;
    snprintf(BGM_PATH_BUF, sizeof BGM_PATH_BUF, "%s/%s", pk->dir, pk->tracks[track_idx].file);
    return BGM_PATH_BUF;
  }
  return NULL;
}

int dlc_freeroam_map_count(void) {
  int n = 0;
  for (int i = 0; i < N_PACKS; ++i)
    if (PACKS[i].enabled && PACKS[i].cap_freeroam && PACKS[i].wcl[0] && PACKS[i].wpk_day[0]) n++;
  return n;
}

const dlc_pack *dlc_freeroam_map_get(int idx) {
  int n = 0;
  for (int i = 0; i < N_PACKS; ++i) {
    if (PACKS[i].enabled && PACKS[i].cap_freeroam && PACKS[i].wcl[0] && PACKS[i].wpk_day[0]) {
      if (n == idx) return &PACKS[i];
      n++;
    }
  }
  return NULL;
}

/* a DLC course: a Tier A route on a stock city (its area must be in the named city) or a Tier B track (a map with 2+ gates) */
static int course_ok(const dlc_pack *p) {
  if (!p->enabled || !p->cap_course) return 0;
  if (p->wcl[0]) return p->n_gates >= 2;
  return p->route_area > 0 && p->route_area <= 73 && p->route_len_m > 100.0f && car_area_city(p->route_area) == p->route_city;
}

int dlc_course_count(void) {
  int n = 0;
  for (int i = 0; i < N_PACKS; ++i) n += course_ok(&PACKS[i]);
  return n;
}

const dlc_pack *dlc_course_get(int idx) {
  int n = 0;
  for (int i = 0; i < N_PACKS; ++i)
    if (course_ok(&PACKS[i]) && n++ == idx) return &PACKS[i];
  return NULL;
}

int dlc_race_bgm_path(char *out, size_t out_sz) {
  if (!out || out_sz == 0) return 0;
  for (int i = 0; i < N_PACKS; ++i) {
    if (PACKS[i].enabled && PACKS[i].type == DLC_TYPE_BGM && PACKS[i].n_tracks > 0) {
      snprintf(out, out_sz, "%s/%s", PACKS[i].dir, PACKS[i].tracks[0].file);
      if (path_exists(out)) return 1;
    }
  }
  return 0;
}
