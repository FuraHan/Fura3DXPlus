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
  snprintf(pk->dir, sizeof pk->dir, "%s", dir_path);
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
  fprintf(stderr, "dlc: %d pack(s) found in %s\n", N_PACKS, DLC_ROOT);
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

int dlc_race_bgm_path(char *out, size_t out_sz) {
  if (!out || out_sz == 0) return 0;
  for (int i = 0; i < N_PACKS; ++i) {
    if (PACKS[i].enabled && PACKS[i].type == DLC_TYPE_BGM && PACKS[i].bgm_race[0] && safe_rel_path(PACKS[i].bgm_race)) {
      snprintf(out, out_sz, "%s/%s", PACKS[i].dir, PACKS[i].bgm_race);
      if (path_exists(out)) return 1;
    }
  }
  return 0;
}
