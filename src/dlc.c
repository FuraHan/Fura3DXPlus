/* dlc.c: Cross-platform DLC / Content Pack loader, .fura-dlc ZIP extractor, and state persistence. */
#include "dlc.h"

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

static int parse_type(const char *s) {
  if (!s || !*s) return DLC_TYPE_OTHER;
  if (!strcmp(s, "cars") || !strcmp(s, "car")) return DLC_TYPE_CARS;
  if (!strcmp(s, "story")) return DLC_TYPE_STORY;
  if (!strcmp(s, "routes") || !strcmp(s, "route") || !strcmp(s, "track") || !strcmp(s, "tracks")) return DLC_TYPE_ROUTES;
  if (!strcmp(s, "mode") || !strcmp(s, "modes")) return DLC_TYPE_MODE;
  if (!strcmp(s, "bgm") || !strcmp(s, "audio") || !strcmp(s, "music")) return DLC_TYPE_BGM;
  return DLC_TYPE_OTHER;
}

/* ---------- Minimal ZIP (.fura-dlc) extractor via zlib ---------- */
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int extract_fura_zip(const char *zip_path, const char *dest_root) {
  FILE *f = fopen(zip_path, "rb");
  if (!f) return -1;
  fseek(f, 0, SEEK_END);
  long flen = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (flen < 22 || flen > 64 * 1024 * 1024) { fclose(f); return -1; }
  uint8_t *buf = (uint8_t *)malloc((size_t)flen);
  if (!buf) { fclose(f); return -1; }
  if (fread(buf, 1, (size_t)flen, f) != (size_t)flen) { free(buf); fclose(f); return -1; }
  fclose(f);

  /* Locate End of Central Directory (PK\x05\x06) */
  long eocd = -1;
  long min_off = flen > 65557 ? flen - 65557 : 0;
  for (long i = flen - 22; i >= min_off; --i) {
    if (rd32(buf + i) == 0x06054b50u) { eocd = i; break; }
  }
  if (eocd < 0) { free(buf); return -1; }
  uint16_t n_entries = rd16(buf + eocd + 10);
  uint32_t cd_off = rd32(buf + eocd + 16);

  /* Determine whether entries already share a single top-level folder or sit at zip root */
  char fallback_dir[64] = { 0 };
  const char *base = strrchr(zip_path, '/');
  base = base ? base + 1 : zip_path;
  snprintf(fallback_dir, sizeof fallback_dir, "%s", base);
  char *dot = strrchr(fallback_dir, '.');
  if (dot) *dot = 0;
  if (!valid_id(fallback_dir)) snprintf(fallback_dir, sizeof fallback_dir, "dlc_pack");

  int has_root_manifest = 0;
  uint32_t p = cd_off;
  for (uint16_t i = 0; i < n_entries && p + 46 <= (uint32_t)flen; ++i) {
    if (rd32(buf + p) != 0x02014b50u) break;
    uint16_t nlen = rd16(buf + p + 28), elen = rd16(buf + p + 30), clen = rd16(buf + p + 32);
    if (nlen == 13 && p + 46 + nlen <= (uint32_t)flen && !memcmp(buf + p + 46, "manifest.json", 13))
      has_root_manifest = 1;
    p += 46u + nlen + elen + clen;
  }

  int extracted = 0;
  p = cd_off;
  for (uint16_t i = 0; i < n_entries && p + 46 <= (uint32_t)flen; ++i) {
    if (rd32(buf + p) != 0x02014b50u) break;
    uint16_t method = rd16(buf + p + 10);
    uint32_t csize = rd32(buf + p + 20);
    uint32_t usize = rd32(buf + p + 24);
    uint16_t nlen = rd16(buf + p + 28);
    uint16_t elen = rd16(buf + p + 30);
    uint16_t clen = rd16(buf + p + 32);
    uint32_t lhoff = rd32(buf + p + 42);
    if (p + 46u + nlen > (uint32_t)flen) break;

    char name[256];
    size_t copy_n = nlen < sizeof(name) - 1 ? nlen : sizeof(name) - 1;
    memcpy(name, buf + p + 46, copy_n);
    name[copy_n] = 0;
    p += 46u + nlen + elen + clen;

    if (!safe_rel_path(name)) continue;
    char full[1200];
    if (has_root_manifest) snprintf(full, sizeof full, "%s/%s/%s", dest_root, fallback_dir, name);
    else snprintf(full, sizeof full, "%s/%s", dest_root, name);

    size_t fl = strlen(name);
    if (fl > 0 && name[fl - 1] == '/') {
      mkdir_p(full);
      continue;
    }

    char parent[1200];
    snprintf(parent, sizeof parent, "%s", full);
    char *sl = strrchr(parent, '/');
    if (sl) { *sl = 0; mkdir_p(parent); }

    if (lhoff + 30u > (uint32_t)flen || rd32(buf + lhoff) != 0x04034b50u) continue;
    uint16_t lh_nlen = rd16(buf + lhoff + 26);
    uint16_t lh_elen = rd16(buf + lhoff + 28);
    uint32_t data_off = lhoff + 30u + lh_nlen + lh_elen;
    if (data_off + csize > (uint32_t)flen) continue;

    uint8_t *out_buf = NULL;
    if (method == 0) {
      out_buf = buf + data_off;
      usize = csize;
    } else if (method == 8) {
      out_buf = (uint8_t *)malloc(usize > 0 ? usize : 1);
      if (!out_buf) continue;
      z_stream zs;
      memset(&zs, 0, sizeof zs);
      zs.next_in = buf + data_off;
      zs.avail_in = csize;
      zs.next_out = out_buf;
      zs.avail_out = usize;
      int rc = inflateInit2(&zs, -MAX_WBITS);
      if (rc == Z_OK) rc = inflate(&zs, Z_FINISH);
      inflateEnd(&zs);
      if (rc != Z_STREAM_END) { free(out_buf); continue; }
    } else {
      continue;
    }

    FILE *of = fopen(full, "wb");
    if (of) {
      if (usize > 0) fwrite(out_buf, 1, usize, of);
      fclose(of);
      extracted++;
    }
    if (method == 8) free(out_buf);
  }

  free(buf);
  return extracted > 0 ? 0 : -1;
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

  /* Pass 1: Auto-extract any dropped-in .fura-dlc archives, then remove extracted archive so uninstall stays clean */
  DIR *d = opendir(DLC_ROOT);
  if (d) {
    struct dirent *de;
    char full[1200];
    while ((de = readdir(d)) != NULL) {
      if (de->d_name[0] == '.') continue;
      if (ends_with_ci(de->d_name, ".fura-dlc")) {
        snprintf(full, sizeof full, "%s/%s", DLC_ROOT, de->d_name);
        if (!is_dir(full) && extract_fura_zip(full, DLC_ROOT) == 0) {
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
    case DLC_TYPE_ROUTES: return "ROUTES";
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
  if (extract_fura_zip(path, DLC_ROOT) != 0) {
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
