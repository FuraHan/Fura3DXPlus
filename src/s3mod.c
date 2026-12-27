/* The mods folder and .f3mod files: s3mod.h. */
#include "s3mod.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define mkdir_one(p) _mkdir(p)
#else
#include <unistd.h>
#define mkdir_one(p) mkdir(p, 0755)
#endif

const char *const S3_TYPE_NAME[S3_TYPES] = { "livery", "nameplate", "music" };
#define ENTRIES_MAX 64
#define NAME_MAX_ 80

static char mods_dir[1100];

static int fail(char *why, size_t n, const char *s) {
  if (why && n) snprintf(why, n, "%s", s);
  return -1;
}

/* ---- files ---- */

int s3_is_dir(const char *path) {
  struct stat st;
  return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
int s3_exists(const char *path) {
  struct stat st;
  return stat(path, &st) == 0;
}

void s3_mkdirs(const char *dir) {
  char p[1400];
  snprintf(p, sizeof p, "%s", dir);
  for (char *c = p + 1; *c; ++c)
    if (*c == '/' || *c == '\\') {
      const char k = *c;
      *c = 0, mkdir_one(p), *c = k;
    }
  mkdir_one(p);
}

void s3_init(const char *data_dir, const char *game_dir) {
  mods_dir[0] = 0;
  if (getenv("MT3DX_NO_MODS")) return;
  if (game_dir && *game_dir) snprintf(mods_dir, sizeof mods_dir, "%smods", game_dir);
  if (!mods_dir[0] || !s3_is_dir(mods_dir)) snprintf(mods_dir, sizeof mods_dir, "%s/../mods", data_dir);
}
const char *s3_dir(void) { return mods_dir; }
const char *s3_exports(void) {
  static char p[1200];
  snprintf(p, sizeof p, "%s/exports", mods_dir);
  s3_mkdirs(p);
  return p;
}

uint8_t *s3_read(const char *path, size_t *size, size_t max) {
  if (size) *size = 0;
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  const long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
  uint8_t *b = n >= 0 && (size_t)n <= max && fseek(f, 0, SEEK_SET) == 0 ? malloc((size_t)n + 1) : NULL;
  if (b && fread(b, 1, (size_t)n, f) != (size_t)n) free(b), b = NULL;
  fclose(f);
  if (b) b[n] = 0;
  if (b && size) *size = (size_t)n;
  return b;
}

int s3_write(const char *path, const void *bytes, size_t n) {
  char tmp[1400];
  if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return -1;
  FILE *f = fopen(tmp, "wb");
  if (!f) return -1;
  int ok = fwrite(bytes, 1, n, f) == n;
  if (fclose(f) != 0) ok = 0; /* (a full disk shows here) */
#ifdef _WIN32
  if (ok) remove(path);
#endif
  if (ok && rename(tmp, path) == 0) return 0;
  remove(tmp);
  return -1;
}

void s3_remove(const char *path) {
#ifndef _WIN32
  struct stat st;
  if (lstat(path, &st) == 0 && S_ISLNK(st.st_mode)) {
    unlink(path);
    return;
  }
#endif
  DIR *d = s3_is_dir(path) ? opendir(path) : NULL;
  if (!d) {
    remove(path);
    return;
  }
  for (struct dirent *e; (e = readdir(d));) {
    char child[1400];
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    if (snprintf(child, sizeof child, "%s/%s", path, e->d_name) < (int)sizeof child) s3_remove(child);
  }
  closedir(d);
#ifdef _WIN32
  _rmdir(path);
#else
  rmdir(path);
#endif
}

const char *s3_base(const char *path) {
  const char *b = path;
  for (const char *c = path; *c; ++c)
    if (*c == '/' || *c == '\\') b = c + 1;
  return b;
}

int s3_ends(const char *name, const char *ext) {
  const size_t n = strlen(name), e = strlen(ext);
#ifdef _WIN32 /* (a short name, FILE~1.S3M: only three letters are left of its kind) */
  if (e > 4 && n > 4 && strchr(s3_base(name), '~') && name[n - 4] == '.' && !strncasecmp(name + n - 4, ext, 4)) return 1;
#endif
  return n > e && !strcasecmp(name + n - e, ext);
}
int s3_is_mod(const char *name) { return s3_ends(name, S3_EXT) || s3_ends(name, S3_EXT_THEIRS); }

void s3_slug(const char *name, const char *other, char *out, size_t n) {
  size_t o = 0;
  int any = 0;
  for (const unsigned char *c = (const unsigned char *)name; *c && o + 1 < n; ++c) {
    const int an = *c < 0x80 && isalnum(*c);
    any |= an;
    if (an || *c == '-' || *c == '_') out[o++] = (char)*c;
    else if (o && out[o - 1] != '_') out[o++] = '_';
  }
  while (o && out[o - 1] == '_') --o;
  out[o] = 0;
  if (!any) snprintf(out, n, "%s", other);
}

const char *s3_letter(const char *s, unsigned *code) {
  const unsigned char *c = (const unsigned char *)s;
  const int n = *c < 0x80 ? 1 : *c >= 0xC2 && *c < 0xE0 ? 2 : (*c & 0xF0) == 0xE0 ? 3 : *c >= 0xF0 && *c < 0xF5 ? 4 : 0;
  unsigned v = n < 2 ? *c : *c & (0x7Fu >> n);
  *code = 0;
  for (int i = 1; i < n; ++i) {
    if ((c[i] & 0xC0) != 0x80) return s + 1;
    v = v << 6 | (c[i] & 63);
  }
  if (!n || (n == 3 && (v < 0x800 || (v >= 0xD800 && v < 0xE000))) || (n == 4 && (v < 0x10000 || v > 0x10FFFF))) return s + 1;
  *code = v;
  return s + n;
}
int s3_letters(const char *s) {
  int n = 0;
  for (unsigned c; *s; ++n) s = s3_letter(s, &c);
  return n;
}
char *s3_clean(char *s, size_t size) {
  char *o = s;
  int left = S3_LETTERS(size);
  for (const char *p = s, *next; *p && left > 0; p = next) {
    unsigned c;
    next = s3_letter(p, &c);
    const size_t k = (size_t)(next - p);
    if (!c || (c >= 0x7F && c < 0xA0) || c == 0x200E || c == 0x200F || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0xFEFF) continue;
    if ((size_t)(o - s) + k >= size) break;
    if (c < 0x20) *o = ' ';
    else memmove(o, p, k);
    o += k, --left;
  }
  if (size) *o = 0;
  return s;
}
void s3_title(const char *path, char *out, size_t size) {
  char name[1024];
  snprintf(name, sizeof name, "%s", s3_base(path));
#ifdef _WIN32 /* (a path is in the system's code page here, or its short form: main_sdl.c path_ansi) */
  wchar_t w[1024], l[1024];
  char u[3072];
  if (MultiByteToWideChar(CP_ACP, 0, path, -1, w, 1024)) {
    const DWORD n = GetLongPathNameW(w, l, 1024);
    if (WideCharToMultiByte(CP_UTF8, 0, n && n < 1024 ? l : w, -1, u, sizeof u, NULL, NULL)) snprintf(name, sizeof name, "%s", s3_base(u));
  }
#endif
  if (strrchr(name, '.')) *strrchr(name, '.') = 0;
  s3_clean(name, sizeof name);
  snprintf(out, size, "%s", name), s3_clean(out, size);
}

/* a name from a file somebody made: a plain file name of this folder, nothing hidden, none of Windows' signs */
static int name_ok(const char *s) {
  const size_t n = strlen(s);
  if (!n || n >= NAME_MAX_ || s[0] == '.' || s[n - 1] == '.') return 0;
  for (; *s; ++s)
    if (!isalnum((unsigned char)*s) && !strchr("._- ()", *s)) return 0;
  return 1;
}

/* ---- manifest.json ---- */

static const char *json_value(const char *json, const char *key) {
  char pat[64];
  snprintf(pat, sizeof pat, "\"%s\"", key);
  for (const char *p = json; p && (p = strstr(p, pat));) {
    p += strlen(pat);
    while (isspace((unsigned char)*p)) ++p;
    if (*p != ':') continue;
    for (++p; isspace((unsigned char)*p);) ++p;
    return p;
  }
  return NULL;
}
static unsigned hex4(const char *p) {
  unsigned v = 0;
  for (int i = 0; i < 4; ++i) {
    const int c = tolower((unsigned char)p[i]);
    if (!isxdigit(c)) return 0;
    v = v * 16 + (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
  }
  return v;
}
/* the string at p's quote into out, whole letters; the place after it */
static const char *json_string(const char *p, char *out, size_t n) {
  size_t o = 0;
  int full = 0;
  for (++p; *p && *p != '"';) {
    char c[5] = { 0 };
    unsigned code;
    const char *next = s3_letter(p, &code);
    if (*p == '\\' && p[1] == 'u' && (code = hex4(p + 2)) != 0) { /* (one past 0xFFFF is written as two) */
      next = p + 6;
      if (code >= 0xD800 && code < 0xDC00 && next[0] == '\\' && next[1] == 'u' && hex4(next + 2) >= 0xDC00 && hex4(next + 2) < 0xE000)
        code = 0x10000 + ((code - 0xD800) << 10) + (hex4(next + 2) - 0xDC00), next += 6;
      if (code < 0x80) c[0] = (char)code;
      else if (code < 0x800) c[0] = (char)(0xC0 | code >> 6), c[1] = (char)(0x80 | (code & 63));
      else if (code < 0x10000) c[0] = (char)(0xE0 | code >> 12), c[1] = (char)(0x80 | (code >> 6 & 63)), c[2] = (char)(0x80 | (code & 63));
      else c[0] = (char)(0xF0 | code >> 18), c[1] = (char)(0x80 | (code >> 12 & 63)), c[2] = (char)(0x80 | (code >> 6 & 63)), c[3] = (char)(0x80 | (code & 63));
    } else if (*p == '\\' && p[1]) c[0] = p[1] == 'n' || p[1] == 't' ? ' ' : p[1], next = p + 2;
    else memcpy(c, p, (size_t)(next - p));
    if ((unsigned char)c[0] < 0x20) c[0] = ' ';
    const size_t k = strlen(c);
    full |= o + k >= n; /* (no shorter letter after one that had no room) */
    if (!full) memcpy(out + o, c, k), o += k;
    p = next;
  }
  if (n) out[o] = 0;
  return *p ? p + 1 : p;
}
int s3_json_str(const char *json, const char *key, char *out, size_t n) {
  const char *p = json_value(json, key);
  if (!p || *p != '"') return 0;
  json_string(p, out, n);
  return 1;
}
int s3_json_num(const char *json, const char *key, float *out) {
  const char *p = json_value(json, key);
  char *end = NULL;
  const float v = p ? strtof(p, &end) : 0.0f;
  if (!p || end == p || !(v > -1e6f && v < 1e6f)) return 0;
  *out = v;
  return 1;
}
const char *s3_json_list(const char *json, const char *key) {
  const char *p = json_value(json, key);
  return p && *p == '[' ? p + 1 : NULL;
}
int s3_json_next(const char **at, char *out, size_t n) {
  const char *p = *at;
  while (p && *p && *p != ']' && *p != '"') ++p;
  if (!p || *p != '"') return 0;
  *at = json_string(p, out, n);
  return 1;
}
int s3_json_item(const char *json, const char *key, int i, char *out, size_t n) {
  const char *p = s3_json_list(json, key);
  while (s3_json_next(&p, out, n))
    if (i-- == 0) return 1;
  return 0;
}
void s3_json_quote(FILE *f, const char *v) {
  fputc('"', f);
  for (; *v; ++v) {
    if (*v == '"' || *v == '\\') fputc('\\', f);
    fputc((unsigned char)*v < 0x20 ? ' ' : *v, f);
  }
  fputc('"', f);
}
void s3_json_put(FILE *f, const char *key, const char *value, const char *after) {
  fprintf(f, "  \"%s\": ", key);
  s3_json_quote(f, value);
  fputs(after, f);
}
void s3_info_read(const char *json, s3_info *o) {
  char type[16] = "";
  memset(o, 0, sizeof *o);
  o->type = -1;
  if (!json) return;
  s3_json_str(json, "type", type, sizeof type);
  for (int i = 0; i < S3_TYPES; ++i)
    if (!strcmp(type, S3_TYPE_NAME[i])) o->type = i;
  s3_json_str(json, "name", o->name, sizeof o->name), s3_clean(o->name, sizeof o->name);
  s3_json_str(json, "maker", o->maker, sizeof o->maker), s3_clean(o->maker, sizeof o->maker);
  s3_json_str(json, "description", o->note, sizeof o->note), s3_clean(o->note, sizeof o->note);
  s3_json_str(json, "car", o->car, sizeof o->car);
}
void s3_info_write(FILE *f, const s3_info *i) {
  fprintf(f, "  \"s3mod\": 1,\n");
  s3_json_put(f, "type", i->type >= 0 && i->type < S3_TYPES ? S3_TYPE_NAME[i->type] : "", ",\n");
  s3_json_put(f, "name", i->name, ",\n");
  s3_json_put(f, "maker", i->maker, ",\n");
  s3_json_put(f, "description", i->note, "");
  if (i->car[0]) fputs(",\n", f), s3_json_put(f, "car", i->car, "");
}

/* ---- .f3mod: a ZIP, stored or deflated ---- */

static uint32_t rd16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | rd16(p + 2) << 16; }
static void wr16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); }
static void wr32(uint8_t *p, uint32_t v) { wr16(p, v), wr16(p + 2, v >> 16); }

/* `n` bytes deflated without zlib's own head, or NULL when that saves nothing */
static uint8_t *deflated(const uint8_t *b, size_t n, size_t *got) {
  z_stream z;
  memset(&z, 0, sizeof z);
  if (n < 32 || deflateInit2(&z, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) return NULL;
  uint8_t *o = malloc(n);
  z.next_in = (Bytef *)b, z.avail_in = (uInt)n, z.next_out = o, z.avail_out = (uInt)n;
  const int done = o && deflate(&z, Z_FINISH) == Z_STREAM_END;
  *got = z.total_out;
  deflateEnd(&z);
  if (!done) free(o), o = NULL;
  return o;
}

int s3_pack(const char *to, const char *const *paths, const char *const *names, int n, char *why, size_t why_n) {
  char tmp[1400];
  uint8_t dir[ENTRIES_MAX * (46 + NAME_MAX_)], h[46];
  size_t dn = 0;
  if (n < 1 || n > ENTRIES_MAX || snprintf(tmp, sizeof tmp, "%s.tmp", to) >= (int)sizeof tmp) return fail(why, why_n, "Too many files");
  FILE *f = fopen(tmp, "wb");
  if (!f) return fail(why, why_n, "The exports folder cannot be written");
  int ok = 1;
  for (int i = 0; i < n && ok; ++i) {
    size_t size, zn = 0;
    const size_t nl = strlen(names[i]);
    uint8_t *b = s3_read(paths[i], &size, S3_FILE_MAX), *z = b ? deflated(b, size, &zn) : NULL;
    const long at = ftell(f);
    if (!b || !name_ok(names[i]) || at < 0) {
      free(b), free(z);
      fclose(f), remove(tmp);
      return fail(why, why_n, "One of its files is missing or too large");
    }
    memset(h, 0, sizeof h);
    wr32(h, 0x02014b50u), wr16(h + 4, 20), wr16(h + 6, 20), wr16(h + 10, z ? 8 : 0), wr16(h + 14, 0x21 /* 1980-01-01 */);
    wr32(h + 16, (uint32_t)crc32(crc32(0, NULL, 0), b, (uInt)size)), wr32(h + 20, (uint32_t)(z ? zn : size)), wr32(h + 24, (uint32_t)size), wr16(h + 28, (uint32_t)nl);
    wr32(h + 42, (uint32_t)at);
    memcpy(dir + dn, h, 46), memcpy(dir + dn + 46, names[i], nl), dn += 46 + nl;
    uint8_t l[30];
    wr32(l, 0x04034b50u), memcpy(l + 4, h + 6, 26);
    const size_t put = z ? zn : size;
    ok = fwrite(l, 1, 30, f) == 30 && fwrite(names[i], 1, nl, f) == nl && fwrite(z ? z : b, 1, put, f) == put;
    free(b), free(z);
  }
  const long at = ftell(f);
  uint8_t e[22] = { 0 };
  wr32(e, 0x06054b50u), wr16(e + 8, (uint32_t)n), wr16(e + 10, (uint32_t)n), wr32(e + 12, (uint32_t)dn), wr32(e + 16, (uint32_t)at);
  ok = ok && at >= 0 && fwrite(dir, 1, dn, f) == dn && fwrite(e, 1, 22, f) == 22;
  if (fclose(f) != 0) ok = 0;
#ifdef _WIN32
  if (ok) remove(to);
#endif
  if (ok && rename(tmp, to) == 0) return 0;
  remove(tmp);
  return fail(why, why_n, "Not saved: is the disk full?");
}

typedef struct {
  char name[NAME_MAX_];
  uint32_t method, crc, csize, usize;
  uint64_t at; /* its data */
} zentry;

static int same_name(const char *a, const char *b) { /* (as a disk that ignores case has them) */
  for (; *a && tolower((unsigned char)*a) == tolower((unsigned char)*b); ++a) ++b;
  return !*a && !*b;
}

/* the list of files in it, everything about them checked: their count, or -1 and why */
static int zip_list(FILE *f, zentry *z, char *why, size_t why_n) {
  uint8_t *b = NULL;
  int n = -1;
  const long len = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
  const long tail = len > 65557 ? 65557 : len;
  fail(why, why_n, "Damaged, or not a .f3mod file");
  if (len < 22 || !(b = malloc((size_t)tail)) || fseek(f, len - tail, SEEK_SET) != 0 || fread(b, 1, (size_t)tail, f) != (size_t)tail) goto out;
  long e = tail - 22;
  while (e >= 0 && rd32(b + e) != 0x06054b50u) --e;
  if (e < 0) goto out;
  const uint32_t count = rd16(b + e + 10), size = rd32(b + e + 12), off = rd32(b + e + 16);
  if (!count || count > ENTRIES_MAX || size > ENTRIES_MAX * 1024u || (uint64_t)off + size > (uint64_t)len) goto out;
  free(b);
  if (!(b = malloc(size + 1)) || fseek(f, (long)off, SEEK_SET) != 0 || fread(b, 1, size, f) != size) goto out;
  uint32_t p = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t *c = b + p;
    if (size - p < 46 || rd32(c) != 0x02014b50u) goto out;
    const uint32_t nl = rd16(c + 28), whole = 46 + nl + rd16(c + 30) + rd16(c + 32), lh = rd32(c + 42);
    if (whole > size - p) goto out;
    p += whole;
    uint8_t l[30];
    char twin[NAME_MAX_];
    zentry *o = &z[i];
    if (nl >= NAME_MAX_) { fail(why, why_n, "A file name in it is not allowed"); goto out; }
    memcpy(o->name, c + 46, nl), o->name[nl] = 0;
    if (strlen(o->name) != nl || !name_ok(o->name)) { fail(why, why_n, "A file name in it is not allowed"); goto out; }
    for (uint32_t k = 0; k < i; ++k)
      if (same_name(z[k].name, o->name)) { fail(why, why_n, "A file is in it twice"); goto out; }
    o->method = rd16(c + 10), o->crc = rd32(c + 16), o->csize = rd32(c + 20), o->usize = rd32(c + 24);
    if ((rd16(c + 8) & 1) || (o->method != 0 && o->method != 8)) { fail(why, why_n, "Packed in a way the game cannot read"); goto out; }
    if (o->usize > S3_FILE_MAX) { fail(why, why_n, "A file in it is too large"); goto out; }
    if ((uint64_t)lh + 30 > (uint64_t)len || fseek(f, (long)lh, SEEK_SET) != 0 || fread(l, 1, 30, f) != 30 || rd32(l) != 0x04034b50u) goto out;
    if (rd16(l + 26) != nl || fread(twin, 1, nl, f) != nl || memcmp(twin, o->name, nl) != 0) goto out;
    o->at = (uint64_t)lh + 30 + nl + rd16(l + 28);
    if (o->at + o->csize > (uint64_t)len) goto out;
  }
  n = (int)count;
out:
  free(b);
  return n;
}

/* a file of it, whole and as its checksum says (free it), or NULL */
static uint8_t *zip_get(FILE *f, const zentry *z) {
  uint8_t *in = malloc((size_t)z->csize + 1), *out = NULL;
  if (!in || fseek(f, (long)z->at, SEEK_SET) != 0 || fread(in, 1, z->csize, f) != z->csize) {
    free(in);
    return NULL;
  }
  if (z->method == 0) {
    out = in, in = NULL;
    if (z->csize != z->usize) free(out), out = NULL;
  } else if ((uint64_t)z->usize <= (uint64_t)z->csize * 1100 + 64 && (out = malloc((size_t)z->usize + 1))) { /* (deflate's best is about 1030 to 1) */
    z_stream s;
    memset(&s, 0, sizeof s);
    int ok = inflateInit2(&s, -MAX_WBITS) == Z_OK;
    s.next_in = in, s.avail_in = z->csize, s.next_out = out, s.avail_out = z->usize + 1;
    ok = ok && inflate(&s, Z_FINISH) == Z_STREAM_END && s.total_out == z->usize;
    inflateEnd(&s);
    if (!ok) free(out), out = NULL;
  }
  free(in);
  if (out && crc32(crc32(0, NULL, 0), out, z->usize) != z->crc) free(out), out = NULL;
  if (out && z->method == 0) {
    uint8_t *t = realloc(out, (size_t)z->usize + 1);
    if (t) out = t;
  }
  if (out) out[z->usize] = 0;
  return out;
}

int s3_unpack(const char *file, const char *dir, char *why, size_t why_n) {
  zentry z[ENTRIES_MAX];
  char part[1300], path[1400];
  if (s3_exists(dir)) return fail(why, why_n, "Something of that name is there already");
  FILE *f = fopen(file, "rb");
  if (!f) return fail(why, why_n, "The file cannot be opened");
  const int n = zip_list(f, z, why, why_n);
  if (n < 0) {
    fclose(f);
    return -1;
  }
  snprintf(part, sizeof part, "%s.part", dir);
  s3_remove(part); /* (left by a start that was cut off) */
  s3_mkdirs(part);
  int bad = 0;
  for (int i = 0; i < n && !bad; ++i) {
    uint8_t *b = zip_get(f, &z[i]);
    snprintf(path, sizeof path, "%s/%s", part, z[i].name);
    if (!b) bad = fail(why, why_n, "Damaged");
    else if (s3_write(path, b, z[i].usize) != 0) bad = fail(why, why_n, "Not saved: is the disk full?");
    free(b);
  }
  fclose(f);
  if (!bad && rename(part, dir) != 0) bad = fail(why, why_n, "The mods folder cannot be written");
  if (bad) s3_remove(part);
  return bad ? -1 : 0;
}

char *s3_peek(const char *file, char *why, size_t why_n) {
  zentry z[ENTRIES_MAX];
  FILE *f = fopen(file, "rb");
  if (!f) {
    fail(why, why_n, "The file cannot be opened");
    return NULL;
  }
  const int n = zip_list(f, z, why, why_n);
  char *json = NULL;
  for (int i = 0; i < n; ++i)
    if (!strcmp(z[i].name, "manifest.json") && z[i].usize < 1u << 20) {
      json = (char *)zip_get(f, &z[i]);
      if (!json) fail(why, why_n, "Damaged");
      break;
    } else if (i == n - 1) fail(why, why_n, "No manifest.json in it");
  fclose(f);
  return json;
}

/* ---- PNG ---- */

static void be32(uint8_t *o, uint32_t v) { o[0] = (uint8_t)(v >> 24), o[1] = (uint8_t)(v >> 16), o[2] = (uint8_t)(v >> 8), o[3] = (uint8_t)v; }
static uint8_t *png_chunk(uint8_t *o, const char *type, size_t n) { /* (its data is in place already, at o + 8) */
  be32(o, (uint32_t)n), memcpy(o + 4, type, 4);
  be32(o + 8 + n, (uint32_t)crc32(crc32(0, NULL, 0), o + 4, (uInt)n + 4));
  return o + 12 + n;
}

uint8_t *s3_png(const uint8_t *px, int w, int h, int bottom_up, size_t *size) {
  const size_t row = (size_t)w * 4;
  z_stream z;
  memset(&z, 0, sizeof z);
  if (w < 1 || h < 1 || deflateInit(&z, 3) != Z_OK) return NULL;
  const size_t room = deflateBound(&z, (uLong)((row + 1) * (size_t)h));
  uint8_t *o = malloc(room + 100), *line = calloc(1, row + 1);
  int ok = o && line;
  if (ok) z.next_out = o + 8 + 25 + 8, z.avail_out = (uInt)room;
  for (int y = 0; y < h && ok; ++y) { /* (each row as its difference from the one above: flat colours come out small) */
    const uint8_t *s = px + row * (size_t)(bottom_up ? h - 1 - y : y), *up = y ? (bottom_up ? s + row : s - row) : NULL;
    line[0] = 2;
    for (size_t i = 0; i < row; ++i) line[1 + i] = (uint8_t)(s[i] - (up ? up[i] : 0));
    z.next_in = line, z.avail_in = (uInt)row + 1;
    ok = deflate(&z, y == h - 1 ? Z_FINISH : Z_NO_FLUSH) == (y == h - 1 ? Z_STREAM_END : Z_OK);
  }
  if (ok) {
    memcpy(o, "\x89PNG\r\n\x1a\n", 8);
    be32(o + 16, (uint32_t)w), be32(o + 20, (uint32_t)h);
    o[24] = 8, o[25] = 6, o[26] = o[27] = o[28] = 0;
    uint8_t *e = png_chunk(o + 8, "IHDR", 13);
    e = png_chunk(e, "IDAT", z.total_out);
    e = png_chunk(e, "IEND", 0);
    *size = (size_t)(e - o);
  }
  deflateEnd(&z);
  free(line);
  if (!ok) free(o), o = NULL;
  return o;
}
